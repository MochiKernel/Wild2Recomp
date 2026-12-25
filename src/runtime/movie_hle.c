/* Cutscene video (crash at Sheikah Towers).

   The game's video library (subsdk0) needs nn::movie and a VP9 decoder version that the kit does not have: those
   functions answered 0 without doing anything, and the game exited while preparing the decoder. The game has its own
   "no video" path (the byte at [object+0x628] is 0): the video is not started and the cutscene counts as finished after
   120 frames. Clear that byte at the start of every function that reads it (inserted by scripts/splice.py). */
#include <unistd.h>
#include "hos.h"

int pero_video_on(void);                  /* config_hle.c */

void pero_skip_movie(Ctx *c) {
    if (pero_video_on()) return;
    if (!hos_guest_range(ARG(0) + 0x628, 8)) return;
    const uint64_t flag = G64(ARG(0) + 0x628);
    if (!flag || !hos_guest_range(flag, 64) || !*(const char *)GP(flag)) return;
    /* log the video name first: this catches videos not started through Demo_CallDemo */
    hos_log("movie: clearing name \"%.63s\"", (const char *)GP(flag));
    *(uint8_t *)GP(flag) = 0;
}

/* Without video the game only counts the 120 closing frames ([object+0x72c]) after ALL timed events (sound, subtitles)
   are finished. An event that missed its time never finishes, so the tower cutscene hangs. Count every update as well, so it
   always ends. The event state is logged (temporary) in case it still hangs. */
void pero_movie_update(Ctx *c) {
    const uint64_t obj = ARG(0);
    if (pero_video_on()) return;
    pero_skip_movie(c);
    if (!hos_guest_range(obj + 0x628, 0x108)) return;
    const uint64_t flag = G64(obj + 0x628);
    if (!flag || !hos_guest_range(flag, 1) || *(const uint8_t *)GP(flag)) return;
    G32(obj + 0x72c) += 1;

    static unsigned calls;
    if (calls++ % 30 || calls > 30 * 40) return;
    float seconds;
    memcpy(&seconds, GP(obj + 0x728), 4);
    unsigned n[3] = {0, 0, 0};
    for (unsigned k = 0; k < 5; k++) {
        const uint32_t count = G32(obj + 0x678 + k * 16);
        const uint64_t items = G64(obj + 0x680 + k * 16);
        for (uint32_t i = 0; items && i < count && i < 256 && hos_guest_range(items + i * 16, 4); i++) {
            const uint32_t state = G32(items + i * 16);
            n[state < 2 ? state : 2]++;
        }
    }
    hos_log("movie: time %.1f counter %u events pending %u running %u done %u", seconds, G32(obj + 0x72c), n[0], n[1], n[2]);
}

/* DIAGNOSTIC: 0 = success. If a step fails the game does not check and keeps using an empty object -> crash. */
/* The game asks for 8 frames of 1920x1080 (3 MB each), but its video heap only fits 5: the 6th fails (0x11), the game does
   not check, and it crashes. We lower the count in the decoder object before it allocates. Our video is copied one frame
   at a time, so 4 are enough. */
void pero_vd_frames(Ctx *c) {
    const uint64_t at = c->x[0];
    if (!hos_guest_range(at, 0x1cc) || G32(at + 0xc4) != 1) return; /* 1 = frames in CPU memory */
    const uint32_t wanted = G32(at + 0x1c8);
    if (wanted <= 4) return;
    G32(at + 0x1c8) = 4;
    hos_log("wild2: video frame output %u -> 4", wanted);
}

/* Crash during Impa's video: the game reads its "thread number" from TLS (slot @ 0x81f41798, value - 1; if 0 it uses the
   core number) and uses it as a draw buffer index. On the thread that plays video that slot holds something else (it looks
   like a pointer), so the index becomes 414 million and functions below f_80d308dc read / write empty addresses. Here the
   index (argument w6) is replaced with the core number, the same as the game's own fallback. Why the slot is broken is not
   certain, so the log records the slot numbers: if the two are equal, two things share one slot. */
void imp__ZN2nn2os20GetCurrentCoreNumberEv(Ctx *c);
void pero_draw_index(Ctx *c) {
    static int told;
    const uint64_t manager = G64(0x81eaaa30) ? G64(0x81f446a8) : 0;
    if (!manager) return;
    const uint32_t want = (uint32_t)c->x[6];
    if (want < 16 && G64(manager + 0x40 + 0x58 * (uint64_t)want)) return; /* normal: change nothing */
    const uint64_t x0 = c->x[0];
    imp__ZN2nn2os20GetCurrentCoreNumberEv(c);
    uint32_t core = (uint32_t)c->x[0];
    c->x[0] = x0;
    if (core > 2) core = 0;
    c->x[6] = core;
    if (told < 4) {
        const uint64_t owner = G64(0x81f415b8);
        told++;
        hos_log("wild2: draw: bad index %u -> %u (index slot %u, thread slot %u)", want, core, G32(0x81f41798),
                owner ? G32(owner + 0x88) : 0xffffffffu);
    }
}
