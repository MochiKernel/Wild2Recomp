/* Switch 1 texture layout for the kit's renderer.

   The kit tiles/untiles textures the Switch 2 way (within a 512-byte block: x bits 0x14F, y bits 0xB0). BotW's files are laid
   out the Switch 1 way (0x12F / 0xD0), so every picture and letter looked scrambled. The only difference is that address bits
   5 and 6 are swapped: in every 128 bytes, the second and third 32-byte chunks trade places. We swap those chunks
   before/after the kit's original function, without changing game memory.

   runtime_patch.py renames the original functions to pero_kit_*, so the definitions below take their place. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *data; size_t size; } Span;   /* std::span<unsigned char>: two registers, the same as this struct */
typedef void Kit(Span out, Span in, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);

Kit pero_kit_UnswizzleTexture, pero_kit_SwizzleTexture;

/* position of a 32-byte chunk in the other layout */
static size_t other(size_t at) {
    const size_t part = at & 0x60;
    return part == 0x20 ? at + 0x20 : part == 0x40 ? at - 0x20 : at;
}

/* a copy of the tiled data with the chunks swapped; NULL if out of memory */
static uint8_t *swapped(Span tiled) {
    uint8_t *copy = malloc(tiled.size ? tiled.size : 1);
    if (!copy) {
        fprintf(stderr, "[wild2] texture %zu bytes: no memory to swap the layout\n", tiled.size);
        return NULL;
    }
    const size_t whole = tiled.size & ~(size_t)0x7F;
    for (size_t at = 0; at < whole; at += 32) memcpy(copy + at, tiled.data + other(at), 32);
    memcpy(copy + whole, tiled.data + whole, tiled.size - whole);
    return copy;
}

/* JPEG pictures (memory album and compendium) are decoded and tiled by the game itself at run time, in the Switch 2 layout.
   Swapping them too makes them blocky, so these sizes (all RGBA) are passed straight through:
   854x480 memory pictures, 214x120 their thumbnails, 280x280 compendium pictures, 140x140 their cells,
   512x288 save pictures (caption.jpg), 256x144 save pictures of the Switch 1 version. */
static int runtime_picture(uint32_t bytes, uint32_t width, uint32_t height) {
    static const uint16_t size[][2] = { { 854, 480 }, { 214, 120 }, { 280, 280 }, { 140, 140 }, { 512, 288 }, { 256, 144 } };
    enum { SIZES = sizeof size / sizeof *size };
    static int said[SIZES];
    if (bytes != 4) return 0;
    for (int i = 0; i < SIZES; i++) {
        if (width != size[i][0] || height != size[i][1]) continue;
        if (!said[i]++) fprintf(stderr, "[wild2] texture %ux%u: Switch 2 layout, not swapped\n", width, height);
        return 1;
    }
    return 0;
}

void _ZN5Tegra7Texture16UnswizzleTextureENSt3__14spanIhLm18446744073709551615EEENS2_IKhLm18446744073709551615EEEjjjjjjj(
        Span out, Span in, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, uint32_t g) {
    if (runtime_picture(a, b, c)) { pero_kit_UnswizzleTexture(out, in, a, b, c, d, e, f, g); return; }
    uint8_t *copy = swapped(in);
    pero_kit_UnswizzleTexture(out, copy ? (Span){copy, in.size} : in, a, b, c, d, e, f, g);
    free(copy);
}

void _ZN5Tegra7Texture14SwizzleTextureENSt3__14spanIhLm18446744073709551615EEENS2_IKhLm18446744073709551615EEEjjjjjjj(
        Span out, Span in, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, uint32_t g) {
    if (runtime_picture(a, b, c)) { pero_kit_SwizzleTexture(out, in, a, b, c, d, e, f, g); return; }
    uint8_t *copy = swapped(out);
    if (!copy) {
        pero_kit_SwizzleTexture(out, in, a, b, c, d, e, f, g);
        return;
    }
    pero_kit_SwizzleTexture((Span){copy, out.size}, in, a, b, c, d, e, f, g);
    const size_t whole = out.size & ~(size_t)0x7F;
    /* Write only the chunks that changed, so other parts the game is writing are not overwritten. */
    for (size_t at = 0; at < whole; at += 32)
        if (memcmp(out.data + other(at), copy + at, 32)) memcpy(out.data + other(at), copy + at, 32);
    if (memcmp(out.data + whole, copy + whole, out.size - whole)) memcpy(out.data + whole, copy + whole, out.size - whole);
    free(copy);
}
