/* Show a still picture without the GPU: the CPU writes it into display memory.

   The order of the VideoOut calls, the pixel format and the layout of the 64 KiB tiles were learned from two open-source PS5
   projects: reUndr2-ps5 (MIT) and PSXS5 (GPL-3.0). */
#include "platform/screen.h"

#include <stddef.h>
#include <string.h>

size_t sceKernelGetDirectMemorySize(void);
int sceKernelAllocateDirectMemory(int64_t start, int64_t end, size_t size, size_t align, int type, int64_t *physical);
int sceKernelMapDirectMemory(void **address, size_t size, int protection, int flags, int64_t physical, size_t align);
int sceVideoOutOpen(int user, int bus, int index, const void *option);
int sceVideoOutSetFlipRate(int video, int rate);
int sceVideoOutSubmitFlip(int video, int buffer, uint32_t mode, int64_t argument);
int sceVideoOutIsFlipPending(int video);
int sceVideoOutWaitVblank(int video);
int sceSystemServiceHideSplashScreen(void);

typedef struct {
    void *data, *metadata, *reserved[2];
} VideoBuffer;
typedef struct {
    uint8_t reserved[80];
} VideoAttribute;
void sceVideoOutSetBufferAttribute2(VideoAttribute *attribute, uint64_t format, uint32_t tiling, uint32_t width, uint32_t height,
                                    uint64_t option, uint32_t dcc, uint64_t dcc_clear);
int sceVideoOutRegisterBuffers2(int video, int set, int first, VideoBuffer *buffers, int count, VideoAttribute *attribute,
                                int category, void *option);

enum {
    BUFFERS = 3,
    TILE = 128,                                        /* pixels: a tile is 128 x 128 and 64 KiB */
    TILES_X = (SCREEN_WIDTH + TILE - 1) / TILE,
    TILES_Y = (SCREEN_HEIGHT + TILE - 1) / TILE,
    FRAME_BYTES = 0x1000000,                           /* TILES_X * TILES_Y * 64 KiB, rounded up */
    ALIGN = 0x200000,
    WRITE_COMBINED = 3,                                /* memory type */
    CPU_AND_GPU = 0x33,                                /* both may read and write */
};
#define RGBA8_SRGB 0x8000000022000000ull

_Static_assert(TILES_X * TILES_Y * TILE * TILE * 4 <= FRAME_BYTES, "a frame has to fit");

static int video = -1, current;
static int64_t flips;
static uint32_t *frames[BUFFERS];

/* Byte offset of a pixel inside its tile. */
static uint32_t tile_offset(uint32_t x, uint32_t y) {
    return ((y << 4 & 0x70) ^ (y << 5 & 0xf00) ^ (y << 9 & 0x1000) ^ (y << 8 & 0x4000)) ^
           ((x << 2 & 0xc) ^ (x << 5 & 0x380) ^ (x << 4 & 0x400) ^ (x << 6 & 0x800) ^ (x << 9 & 0xa000));
}

int screen_open(const char **step) {
    *step = "sceVideoOutOpen";
    video = sceVideoOutOpen(255, 0, 0, NULL);
    if (video < 0) return video;

    int64_t physical = 0;
    void *memory = NULL;
    const size_t size = (size_t)FRAME_BYTES * BUFFERS;
    *step = "sceKernelAllocateDirectMemory";
    int error = sceKernelAllocateDirectMemory(0, (int64_t)sceKernelGetDirectMemorySize(), size, ALIGN, WRITE_COMBINED, &physical);
    if (error < 0) return error;
    *step = "sceKernelMapDirectMemory";
    error = sceKernelMapDirectMemory(&memory, size, CPU_AND_GPU, 0, physical, ALIGN);
    if (error < 0) return error;
    memset(memory, 0, size);

    VideoBuffer buffers[BUFFERS] = {{0}};
    for (int i = 0; i < BUFFERS; i++) {
        frames[i] = (uint32_t *)((char *)memory + (size_t)i * FRAME_BYTES);
        buffers[i].data = frames[i];
    }
    VideoAttribute attribute = {{0}};
    sceVideoOutSetFlipRate(video, 0);
    sceVideoOutSetBufferAttribute2(&attribute, RGBA8_SRGB, 0, SCREEN_WIDTH, SCREEN_HEIGHT, 0, 0, 0);
    *step = "sceVideoOutRegisterBuffers2";
    error = sceVideoOutRegisterBuffers2(video, 0, 0, buffers, BUFFERS, &attribute, 0, NULL);
    if (error < 0) return error;
    sceSystemServiceHideSplashScreen();
    return 0;
}

int screen_show(const uint32_t *pixels) {
    const int next = (current + 1) % BUFFERS;
    for (uint32_t y = 0; y < SCREEN_HEIGHT; y++) {
        for (uint32_t x = 0; x < SCREEN_WIDTH; x++) {
            const size_t tile = (size_t)(y / TILE) * TILES_X + x / TILE;
            frames[next][tile * TILE * TILE + tile_offset(x % TILE, y % TILE) / 4] = pixels[(size_t)y * SCREEN_WIDTH + x];
        }
    }
    __asm__ volatile("sfence" ::: "memory");
    for (int i = 0; i < 4 && sceVideoOutIsFlipPending(video) > 0; i++) sceVideoOutWaitVblank(video);
    const int error = sceVideoOutSubmitFlip(video, next, 1, ++flips);
    if (error >= 0) current = next;
    return error;
}
