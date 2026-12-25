/* Reduce fog/haze: when the game reads Pack/TitleBG.pack we edit WorldMgr/normal.bwinfo in memory.
   FogStart/FogEnd are pushed further away. Values in this AAMP file are shared by many parameters (bloom, temperature,
   wind), so the numbers themselves must NOT be changed; we only point FogStart/FogEnd at other numbers already in the file.
   The file is read during boot, so changing the option in the menu needs a game restart. */
#include "hos.h"
#include <stdint.h>
#include <string.h>

static uint32_t get32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
static float getf(const uint8_t *p) {
    float v;
    memcpy(&v, p, 4);
    return v;
}
static uint32_t crc32_of(const char *s) {
    uint32_t c = ~0u;
    for (; *s; s++) {
        c ^= (uint8_t)*s;
        for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xedb88320u & -(c & 1));
    }
    return ~c;
}

#define MAX_FLOATS 8192
#define MAX_FOG 1024
/* FogStart/FogEnd = distance fog. SfParam ("scatter fog") and the afParam ...ForGrd values (aerial fog over ground) =
   the bluish haze on far mountains; the meaning of those two is a guess from their names. ForSky is left alone. */
enum { FOG_START, FOG_END, HAZE, KINDS };
static const char *const fog_params[] = {"FogStart", "FogEnd", "SfParam_attenuation", "afParam_attenuationForGrd"};
static const uint8_t fog_kind[] = {FOG_START, FOG_END, HAZE, HAZE};
typedef struct {
    uint8_t *file;
    size_t size;
    uint32_t hashes[4];
    uint32_t floats[MAX_FLOATS]; /* data offsets of all float parameters */
    int float_count;
    struct {
        uint32_t entry;
        int kind;
    } fog[MAX_FOG];
    int fog_count;
} Walk;

static void walk(Walk *w, size_t at, int depth) {
    if (depth > 8 || at + 12 > w->size) return;
    const uint32_t lists = get32(w->file + at + 4), objects = get32(w->file + at + 8);
    for (uint32_t i = 0; i < objects >> 16; i++) {
        const size_t object = at + (objects & 0xffff) * 4 + 8 * i;
        if (object + 8 > w->size) return;
        const uint32_t info = get32(w->file + object + 4);
        for (uint32_t j = 0; j < info >> 16; j++) {
            const size_t entry = object + (info & 0xffff) * 4 + 8 * j;
            if (entry + 8 > w->size) return;
            const uint32_t name = get32(w->file + entry), param = get32(w->file + entry + 4);
            const size_t data = entry + (param & 0xffffff) * 4;
            if (param >> 24 != 1 || data + 4 > w->size) continue; /* type 1 = float */
            if (w->float_count < MAX_FLOATS) w->floats[w->float_count++] = (uint32_t)data;
            for (int k = 0; k < 4 && w->fog_count < MAX_FOG; k++)
                if (name == w->hashes[k]) {
                    w->fog[w->fog_count].entry = (uint32_t)entry;
                    w->fog[w->fog_count++].kind = fog_kind[k];
                }
        }
    }
    for (uint32_t i = 0; i < lists >> 16; i++) walk(w, at + (lists & 0xffff) * 4 + 12 * i, depth + 1);
}

/* point this parameter at the existing float closest to the target (AAMP offsets can only go forward) */
static int point_at(Walk *w, uint32_t entry, float target) {
    float best = 0;
    uint32_t found = 0;
    for (int i = 0; i < w->float_count; i++) {
        const uint32_t data = w->floats[i];
        if (data <= entry || (data - entry) % 4 || (data - entry) / 4 > 0xffffff) continue;
        const float v = getf(w->file + data);
        if (!(v > -1e7f && v < 1e7f)) continue;
        const float miss = v > target ? v - target : target - v, old = best > target ? best - target : target - best;
        if (!found || miss < old) best = v, found = data;
    }
    if (!found) return 0;
    const uint32_t param = (get32(w->file + entry + 4) & 0xff000000u) | (found - entry) / 4;
    memcpy(w->file + entry + 4, &param, 4);
    return 1;
}

/* level 1 = light fog, 2 = off. Returns the number of parameters changed. */
static int fog_patch(uint8_t *file, size_t size, int level) {
    static Walk w;
    if (size < 0x40 || memcmp(file, "AAMP", 4) || level < 1) return 0;
    w.file = file, w.size = size, w.float_count = w.fog_count = 0;
    for (int k = 0; k < 4; k++) w.hashes[k] = crc32_of(fog_params[k]);
    walk(&w, 0x30 + get32(file + 0x14), 0);
    int changed = 0;
    for (int i = 0; i < w.fog_count; i++) {
        const uint32_t entry = w.fog[i].entry;
        const float now = getf(file + entry + (get32(file + entry + 4) & 0xffffff) * 4);
        float want;
        if (w.fog[i].kind == FOG_END) want = level == 2 ? 1e6f : now * 6.0f;
        else if (w.fog[i].kind == FOG_START) want = level == 2 ? 2000.0f : now > 0 ? now * 6.0f : now;
        else want = level == 2 ? 0.0f : now * 0.15f;
        if (want != now) changed += point_at(&w, entry, want);
    }
    return changed;
}

/* find WorldMgr/normal.bwinfo in the SARC that was just read */
static void sarc_patch(uint8_t *pack, size_t size, int level) {
    if (size < 0x40 || memcmp(pack, "SARC", 4) || pack[6] != 0xff || pack[7] != 0xfe) return;
    const uint32_t data_at = get32(pack + 0x0c), count = get32(pack + 0x18) >> 16;
    const size_t names = 0x20 + 16 * (size_t)count + 8;
    if (names >= size) return;
    static const char want[] = "WorldMgr/normal.bwinfo";
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = pack + 0x20 + 16 * (size_t)i;
        const size_t name = names + (get32(e + 4) & 0xffffff) * 4;
        if (name + sizeof want > size || memcmp(pack + name, want, sizeof want)) continue;
        const size_t from = (size_t)data_at + get32(e + 8), to = (size_t)data_at + get32(e + 12);
        if (to > size || to <= from) {
            hos_log("wild2: fog not changed, the pack was read in pieces (%zu bytes)", size);
            return;
        }
        const int changed = fog_patch(pack + from, to - from, level);
        hos_log("wild2: fog level %d, %d values changed", level, changed);
        return;
    }
}

#ifndef FOG_TEST
int pero_fog_level(void); /* config_hle.c: 0 original, 1 light, 2 off */

static void after_read(uint64_t buf, uint64_t size) {
    if (size < 0x100000 || !hos_guest_range(buf, size) || memcmp(GP(buf), "SARC", 4)) return;
    const int level = pero_fog_level();
    if (level) sarc_patch((uint8_t *)GP(buf), (size_t)size, level);
}

/* replace the kit's three ReadFile functions (original = pero_kit_*, see scripts/runtime_patch.py) */
void pero_kit_ReadFile(Ctx *c);
void pero_kit_ReadFileOut(Ctx *c);
void pero_kit_ReadFileOpt(Ctx *c);
void imp__ZN2nn2fs8ReadFileENS0_10FileHandleElPvm(Ctx *c) { /* (handle, off, buf, size) */
    const uint64_t buf = ARG(2), size = ARG(3);
    pero_kit_ReadFile(c);
    after_read(buf, size);
}
void imp__ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvm(Ctx *c) { /* (read*, handle, off, buf, size) */
    const uint64_t buf = ARG(3), size = ARG(4);
    pero_kit_ReadFileOut(c);
    after_read(buf, size);
}
void imp__ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvmRKNS0_10ReadOptionE(Ctx *c) {
    const uint64_t buf = ARG(3), size = ARG(4);
    pero_kit_ReadFileOpt(c);
    after_read(buf, size);
}
#endif
