/* Gameplay vibration is too faint on the DualSense motors (PS5 log: at most 0.15 of 1), so small values are raised along a
   square root curve: 0.02 becomes 0.14, 0.15 becomes 0.39, 1 stays 1. */
#include "hos.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

void pero_kit_pad_rumble(void *pad, uint16_t low, uint16_t high, uint32_t ms);

static uint16_t boost(uint16_t v) {
    if (v < 328) return v; /* below 0.005: leave it, so the controller does not hum when the game should be quiet */
    return (uint16_t)(sqrtf(v / 65535.0f) * 65535.0f);
}

/* replaces the kit function (the original is renamed to pero_kit_pad_rumble by scripts/runtime_patch.py) */
int pero_haptic_rumble(uint16_t low, uint16_t high); /* haptic_hle.c */

void hos_sdl_pad_rumble(void *pad, uint16_t low, uint16_t high, uint32_t ms) {
    if (!pero_haptic_rumble(boost(low), boost(high))) pero_kit_pad_rumble(pad, boost(low), boost(high), ms);
}

/* ---- R2 trigger (ZR, drawing the bow) feels heavy ---- */
int sceUserServiceGetInitialUser(int32_t *user);
int scePadGetHandle(int32_t user, int32_t type, int32_t index);
int scePadSetProcessPrivilege(int privilege);
int scePadSetTriggerEffect(int32_t handle, const void *param);

/* Layout from the community's reverse-engineered headers (120 bytes): a mask, then one command for L2 and one for R2 */
typedef struct {
    uint32_t mode; /* 0 off, 1 constant resistance */
    uint8_t padding[4];
    uint8_t data[48];
} TriggerCommand;
typedef struct {
    uint8_t mask; /* 1 = L2, 2 = R2 */
    uint8_t padding[7];
    TriggerCommand command[2];
} TriggerParam;
_Static_assert(sizeof(TriggerParam) == 120, "trigger param size");

/* called once a second by the config thread: the PS5 may reset the effect when going to the home screen, so send it again */
void pero_trigger_tick(void) {
    static int said;
    int32_t user = -1;
    if (sceUserServiceGetInitialUser(&user)) return;
    const int32_t handle = scePadGetHandle(user, 0, 0);
    if (handle < 0) return;

    TriggerParam p;
    memset(&p, 0, sizeof p);
    p.mask = 2;
    p.command[1].mode = 1; /* constant resistance (slope mode is refused by the PS5: 0x80920001) */
    memcpy(p.command[1].data, (const uint8_t[]){1, 8}, 2); /* start position 1 (0..9), strength 8 (maximum) */
    int r = scePadSetTriggerEffect(handle, &p);
    if (r && said < 2) { /* some firmware wants a privilege first */
        const int got = scePadSetProcessPrivilege(1);
        const int again = scePadSetTriggerEffect(handle, &p);
        hos_log("wild2: trigger refused (%#x); privilege %#x, retry %#x", (unsigned)r, (unsigned)got, (unsigned)again);
        r = again;
    }
    if (said < 2) hos_log("wild2: trigger R2 %s (%#x)", r ? "failed" : "set", (unsigned)r), said++;
}
