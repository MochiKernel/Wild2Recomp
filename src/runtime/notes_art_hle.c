/* Frame pictures of the Zelda Notes menu, embedded in the binary. scripts/runtime_patch.py makes notes_art.rgba (raw RGBA)
   from the templates; if they are missing the file is empty and the old menu is used. */
#include "hos.h"
#include <stdint.h>

#define ART_W 2068 /* 2x2 atlas, 1034x725 cells: Stats, Radar, Notes, Settings */
#define ART_H 1450

__asm__(".pushsection .rodata\n"
        ".balign 16\n"
        "pero_art_start:\n"
        ".incbin \"notes_art.rgba\"\n"
        "pero_art_end:\n"
        ".popsection\n");
extern const uint8_t pero_art_start[] __attribute__((visibility("hidden")));
extern const uint8_t pero_art_end[] __attribute__((visibility("hidden")));

const uint8_t *pero_notes_art(int *w, int *h) {
    const long size = pero_art_end - pero_art_start;
    hos_log("wild2: menu pictures %ld bytes (%s)", size, size == (long)ART_W * ART_H * 4 ? "in use" : "none, old menu");
    if (size != (long)ART_W * ART_H * 4) return 0;
    *w = ART_W, *h = ART_H;
    return pero_art_start;
}
