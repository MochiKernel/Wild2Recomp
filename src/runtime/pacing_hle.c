/* Frame pacing: the kit sleeps in nvnWindowAcquireTexture to hold the rate (30/60). BotW calls acquire while holding the
   display's sead::CriticalSection (f_80b6cddc), and the main thread needs the same lock to finish a frame. The sleep then
   counts as "work time" in the game's own measurement, so it thinks 60 is too much and drops to 30/20. Here the sleep happens
   on entry to f_80b6cddc, before the lock is taken (inserted by scripts/splice.py). */
#include "hos.h"

void pero_kit_vi_native_acquire(int active);

/* Both functions run only on the present thread, so no lock is needed. */
static int last_active; /* number of active textures at the previous acquire */
static int paced;       /* 1 = already slept before the lock, the next acquire must not sleep again */

void pero_present_pace(Ctx *c) {
    const uint64_t at = c->x[0] + 0x22b; /* the game leaves early if this byte is 0: no acquire */
    if (!hos_guest_range(at, 1) || !*(const uint8_t *)GP(at)) return;
    pero_kit_vi_native_acquire(last_active);
    paced = 1;
}

void hos_vi_native_acquire(int active) {
    last_active = active;
    if (paced) {
        paced = 0;
        return;
    }
    pero_kit_vi_native_acquire(active); /* acquire from elsewhere (boot, loading): as usual */
}
