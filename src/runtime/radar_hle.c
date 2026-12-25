/* Shrine/Korok radar: read Link's position and the save flags straight from game memory (read only, nothing is written).

   - Link: the constructor uking::act::Player (f_8098846c) is hooked; the object starts with vtable 0x81db0698. Position =
     4th column of the actor matrix (mMtx @ +0x398): X @ +0x3A4, Y @ +0x3B4, Z @ +0x3C4. The 3rd column (+0x3A0, +0x3C0) =
     the direction Link faces; the radar arrow follows it.
   - Flags: ksys::gdt::Manager* M = **(0x81eaaa30), TriggerParam* P = **(M + 0xbe0); bool array: s32 count @ P+0x08,
     pointer @ P+0x10; each FlagBool: u8 value @ +0x0B, CRC32 of the name @ +0x0C.
   - Numbers: s32 array (P + 0x18/0x20); FlagS32: value @ +0x18, CRC32 of the name @ +0x1C.
   - Coordinates, Shrine names and flag lists: radar_data.h, generated at build time from work/radar.json (scripts/radar_data.py).
   Shrine/dungeon interiors use other coordinates, so the radar is only right in the overworld. */
#include "hos.h"
#include "radar.h"
#include "notes_text.h"
#include "radar_data.h" /* radar_points[] sorted by hash, RADAR_POINTS */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PLAYER_VTABLE = 0x81db0698, CANDIDATES = 8 };
static uint64_t candidates[CANDIDATES];
static unsigned candidate_next;

/* at the entry of the Player constructor: x0 = object (the vtable is not written yet, so it is checked when reading) */
void pero_link_made(Ctx *c) {
    const unsigned i = __atomic_fetch_add(&candidate_next, 1, __ATOMIC_SEQ_CST);
    __atomic_store_n(&candidates[i % CANDIDATES], ARG(0), __ATOMIC_SEQ_CST);
    hos_log("wild2: radar: Link created @ %#llx", (unsigned long long)ARG(0));
}

static int peek(uint64_t at, void *out, size_t n) {
    const void *p = at ? hos_guest_range(at, n) : NULL;
    if (p) memcpy(out, p, n);
    return p != NULL;
}
static uint64_t peek64(uint64_t at) { uint64_t v = 0; peek(at, &v, 8); return v; }
static uint32_t peek32(uint64_t at) { uint32_t v = 0; peek(at, &v, 4); return v; }

static int link_position(float *x, float *z) {
    for (unsigned back = 1; back <= CANDIDATES; back++) { /* newest first */
        const unsigned i = (__atomic_load_n(&candidate_next, __ATOMIC_SEQ_CST) - back) % CANDIDATES;
        const uint64_t link = __atomic_load_n(&candidates[i], __ATOMIC_SEQ_CST);
        if (!link || peek64(link) != PLAYER_VTABLE) continue;
        if (!peek(link + 0x3a4, x, 4) || !peek(link + 0x3c4, z, 4)) continue;
        if (fabsf(*x) < 6000.0f && fabsf(*z) < 5000.0f) return 1; /* NaN fails here too */
    }
    return 0;
}

/* The direction Link faces. The matrix's 3rd column should be "forward", but its sign is verified here: while Link moves,
   compare the movement with that column and vote. If most votes say reversed, we flip it. */
static float link_heading(float x, float z) {
    static float from_x, from_z, heading;
    static int vote, told;
    float fx = 0, fz = 0;
    for (unsigned back = 1; back <= CANDIDATES; back++) {
        const unsigned i = (__atomic_load_n(&candidate_next, __ATOMIC_SEQ_CST) - back) % CANDIDATES;
        const uint64_t link = __atomic_load_n(&candidates[i], __ATOMIC_SEQ_CST);
        if (!link || peek64(link) != PLAYER_VTABLE) continue;
        peek(link + 0x3a0, &fx, 4), peek(link + 0x3c0, &fz, 4);
        break;
    }
    const float facing = sqrtf(fx * fx + fz * fz), mx = x - from_x, mz = z - from_z, moved = sqrtf(mx * mx + mz * mz);
    if (!(facing > 0.1f && facing < 2.0f)) return heading; /* NaN or looking straight up: keep the old value */
    if (moved > 1.0f) {
        if (moved < 20.0f) { /* further than this = teleport/load, ignore */
            const float dot = (mx * fx + mz * fz) / (moved * facing);
            if (dot > 0.8f && vote < 8) vote++;
            if (dot < -0.8f && vote > -8) vote--;
            if (!told && (vote >= 3 || vote <= -3))
                told = 1, hos_log("wild2: radar: Link's front is %s the matrix column", vote > 0 ? "same as" : "opposite to");
        }
        from_x = x, from_z = z;
    }
    const float sign = vote < 0 ? -1.0f : 1.0f;
    return heading = atan2f(sign * fx, -sign * fz);
}

/* ---- flag index: all bool and s32 flags sorted by the CRC32 of their name, built once, then searched directly ---- */
enum { BOOLS = 1 << 16, INTS = 1 << 14 };
typedef struct {
    uint32_t hash;
    uint64_t at;
} Flag;
static Flag bools[BOOLS], ints[INTS];
static uint32_t bool_count, int_count;
static uint64_t indexed_param, indexed_bools, indexed_ints;

static int by_hash(const void *a, const void *b) {
    const uint32_t x = ((const Flag *)a)->hash, y = ((const Flag *)b)->hash;
    return x < y ? -1 : x > y;
}

static uint32_t index_array(uint64_t param, int type, uint32_t hash_at, Flag *into, uint32_t cap) {
    uint32_t num = peek32(param + 0x08 + 0x10 * type), count = 0;
    const uint64_t list = peek64(param + 0x10 + 0x10 * type);
    if (!list || num > 200000) return 0;
    for (uint32_t i = 0; i < num && count < cap; i++) {
        const uint64_t at = peek64(list + 8 * (uint64_t)i);
        if (at) into[count].hash = peek32(at + hash_at), into[count].at = at, count++;
    }
    qsort(into, count, sizeof *into, by_hash);
    return count;
}

static int index_flags(void) {
    const uint64_t manager = peek64(peek64(0x81eaaa30));
    const uint64_t param = manager ? peek64(peek64(manager + 0xbe0)) : 0;
    if (!param) return 0;
    const uint64_t b = peek64(param + 0x10), i = peek64(param + 0x20);
    if (param == indexed_param && b == indexed_bools && i == indexed_ints) return 1;
    bool_count = index_array(param, 0, 0x0c, bools, BOOLS);
    int_count = index_array(param, 1, 0x1c, ints, INTS);
    hos_log("wild2: radar: %u bool flag, %u s32 flag", bool_count, int_count);
    if (!bool_count || !int_count) return 0;
    indexed_param = param, indexed_bools = b, indexed_ints = i;
    return 1;
}

/* flag value by hash; -1 = missing. The hash is checked again: if the memory was reused, build the index again */
static int flag_value(const Flag *table, uint32_t count, uint32_t hash, uint32_t hash_at, uint32_t value_at, size_t size) {
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (table[mid].hash < hash) lo = mid + 1;
        else hi = mid;
    }
    if (lo >= count || table[lo].hash != hash) return -1;
    int32_t value = 0;
    if (peek32(table[lo].at + hash_at) != hash || !peek(table[lo].at + value_at, &value, size)) {
        indexed_param = 0;
        return -1;
    }
    return size == 1 ? value & 1 : value;
}
static int bool_flag(uint32_t hash) { return flag_value(bools, bool_count, hash, 0x0c, 0x0b, 1); }
static int int_flag(uint32_t hash) { return flag_value(ints, int_count, hash, 0x1c, 0x18, 4); }

static uint32_t crc32_of(const char *s) {
    uint32_t c = 0xffffffffu;
    for (; *s; s++) {
        c ^= (uint8_t)*s;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}

/* keep the PERO_RADAR_NEAR nearest, sorted */
static void keep(PeroRadarItem *list, int *count, PeroRadarItem item) {
    int i = *count < PERO_RADAR_NEAR ? (*count)++ : PERO_RADAR_NEAR;
    while (i > 0 && list[i - 1].metres > item.metres) {
        if (i < PERO_RADAR_NEAR) list[i] = list[i - 1];
        i--;
    }
    if (i < PERO_RADAR_NEAR) list[i] = item;
}

int pero_radar_read(PeroRadar *out) {
    memset(out, 0, sizeof *out);
    if (!RADAR_POINTS) return -3;
    if (!link_position(&out->x, &out->z)) return -1;
    if (!index_flags()) return -2;
    const float heading = link_heading(out->x, out->z);
    for (int i = 0; i < RADAR_POINTS; i++) {
        const int shrine = radar_points[i].shrine, done = bool_flag(radar_points[i].hash);
        if (done < 0) continue;
        if (shrine >= 0) out->shrine_total++, out->shrine_done += done;
        else out->korok_total++, out->korok_done += done;
        if (done) continue;
        const float dx = radar_points[i].x - out->x, dz = radar_points[i].z - out->z;
        float bearing = atan2f(dx, -dz) - heading; /* +X = east, +Z = south; minus Link's direction */
        while (bearing < 0) bearing += 6.2831853f;
        const PeroRadarItem item = {sqrtf(dx * dx + dz * dz), bearing, shrine, shrine >= 0 ? shrine_names[shrine] : NULL};
        if (shrine >= 0) keep(out->shrine, &out->shrines, item);
        else keep(out->korok, &out->koroks, item);
    }
    return 1;
}

/* ---- stats ---- */
static int int_named(const char *name) { return int_flag(crc32_of(name)); }
static int bool_named(const char *name) { return bool_flag(crc32_of(name)); }

int pero_stats_read(PeroStats *out) {
    memset(out, 0, sizeof *out);
    if (!index_flags()) return -2;
    out->playtime = int_named("PlayReport_PlayTime");
    out->mon = int_named("CurrentMamo");
    out->hinox = int_named("DefeatedForestGiantNum");
    out->talus = int_named("DefeatedGolemNum");
    out->molduga = int_named("DefeatedSandwormNum");

    static const char *const champion[4] = {"Gerudo", "Goron", "Rito", "Zora"};
    for (int i = 0; i < 4; i++) {
        char base[48], dlc[48];
        snprintf(base, sizeof base, "IsGet_Obj_HeroSoul_%s", champion[i]);
        snprintf(dlc, sizeof dlc, "IsGet_Obj_DLC_HeroSoul_%s", champion[i]);
        out->relic[i] = bool_named(dlc) == 1 ? 2 : bool_named(base) == 1 ? 1 : 0;
    }

    float score = 0;
    int counted = 0;
    for (int i = 0; i < LEVELS; i++) {
        const int kills = int_flag(level_points[i].hash);
        if (kills < 0) continue;
        score += level_points[i].point * (kills < 10 ? kills : 10);
        counted++;
    }
    out->score = counted ? (int)(score + 0.5f) : -1;

    for (int i = 0; i < PLACES; i++) {
        const int value = int_flag(place_hash[i]);
        if (value >= 0) out->places++, out->visited += value > 0;
    }
    for (int i = 0; i < PICTURES; i++) {
        const int value = bool_flag(picture_hash[i]);
        if (value >= 0) out->picture_total++, out->pictures += value;
    }
    for (int i = 0; i < RADAR_POINTS; i++) {
        const int done = bool_flag(radar_points[i].hash);
        if (done < 0) continue;
        if (radar_points[i].shrine >= 0) out->shrine_total++, out->shrine_done += done;
        else out->korok_total++, out->korok_done += done;
    }
    for (int i = 0; i < PERO_NOTES; i++)
        if (int_named(pero_notes[i].flag) > 0) out->notes |= 1u << i;
    return 1;
}
