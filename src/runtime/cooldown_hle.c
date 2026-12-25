/* Cooldowns of the runes (bombs, Stasis) and champion abilities (Revali, Daruk, Urbosa, Mipha).

   Original values (float, seconds) in Actor/GeneralParamList/Player_Link.bgparamlist: BombReloadTime 6 and 3,
   StopTimerReloadTime 300, Wind 360, Electric 720, Fire 1080, Water 1440.

   They all live in one Link parameter object (constructor f_813b4098, filled from a game file). A hook at the entry of
   that constructor remembers the object's address; config_hle.c calls pero_cooldown_apply every second.

   One parameter in memory: { vtable +0, u32 crc32(name) +8, next +0x10, value +0x18 }. Before writing we match the crc32
   of the name, so if the object is gone or an offset is wrong nothing is touched. */
#include "hos.h"
#include <pthread.h>
#include <string.h>

typedef struct {
    const char *name;
    uint32_t value_at; /* offset of the value in the object */
    int champion;      /* 0 = rune, 1 = champion ability */
} Param;

static const Param params[] = {
    {"BombReloadTime1", 0x50, 0},          {"BombReloadTime2", 0x70, 0},        {"StopTimerReloadTime", 0x90, 0},
    {"WindSupportReuseTime", 0xd90, 1},    {"FireSupportReuseTime", 0xdb0, 1},  {"ElectricSupportReuseTime", 0xdd0, 1},
    {"WaterSupportReuseTime", 0xdf0, 1},
};
#define PARAMS (int)(sizeof params / sizeof params[0])
#define OBJECTS 32

static struct {
    uint64_t at;
    uint32_t base[PARAMS], written[PARAMS]; /* base: the game's original value. 0 = not seen yet */
} objects[OBJECTS];
static int object_count, object_next;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* at the constructor's entry: x0 = object. It is not filled yet, so only keep the address. */
void pero_player_params(Ctx *c) {
    pthread_mutex_lock(&lock);
    int i = 0;
    while (i < object_count && objects[i].at != ARG(0)) i++;
    if (i == object_count) {
        if (object_count < OBJECTS) object_count++;
        else i = object_next, object_next = (object_next + 1) % OBJECTS;
    }
    memset(&objects[i], 0, sizeof objects[i]);
    objects[i].at = ARG(0);
    pthread_mutex_unlock(&lock);
}

static uint32_t crc32_of(const char *s) {
    uint32_t crc = 0xFFFFFFFFu;
    for (; *s; s++) {
        crc ^= (uint8_t)*s;
        for (int i = 0; i < 8; i++) crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

/* rune: 0 = normal, 1 = instant. champion: 0 = normal, 1 = 4x faster, 2 = instant. */
void pero_cooldown_apply(int rune, int champion) {
    pthread_mutex_lock(&lock);
    for (int o = 0; o < object_count; o++) {
        for (int p = 0; p < PARAMS; p++) {
            const uint64_t at = objects[o].at + params[p].value_at;
            if (!hos_guest_range(at - 0x10, 0x14) || G32(at - 0x10) != crc32_of(params[p].name)) continue;
            const uint32_t now = G32(at);
            /* the game loaded a new value (or the first one): that is the original. 0 = not filled yet */
            if (!objects[o].base[p] || now != objects[o].written[p]) {
                if (!now || now >> 31) continue;
                objects[o].base[p] = objects[o].written[p] = now;
                static int logged;
                if (logged < 40) {
                    logged++;
                    float f;
                    memcpy(&f, &now, 4);
                    hos_log("wild2: param %s = %.1f", params[p].name, f);
                }
            }
            const uint32_t base = objects[o].base[p];
            const int mode = params[p].champion ? champion : rune ? 2 : 0;
            uint32_t want = base;
            if (mode) {
                float f;
                memcpy(&f, &base, 4);
                f = mode == 2 ? 1.0f : f / 4.0f;
                if (f < 1.0f) f = 1.0f;
                memcpy(&want, &f, 4);
            }
            if (now != want) G32(at) = want;
            objects[o].written[p] = want;
        }
    }
    pthread_mutex_unlock(&lock);
}
