/* Camera (rune) crash: f_80ab72a0 asks f_807e03b0 "what is the camera's target?", gets a pointer P, then uses *P as an
   object. In this recomp *P is garbage (for example 0x0aab57557ca483a5), so the game crashes. If *P is not valid we return
   "no target" (the game handles NULL on the next lines). This is a guard; why P holds garbage is not known yet.
   Inserted by scripts/splice.py after the call to f_807e03b0. */
#include "hos.h"

void pero_target_check(Ctx *c) {
    static int said;
    const uint64_t at = c->x[0];
    if (!at) return;
    const uint64_t actor = hos_guest_range(at, 8) ? G64(at) : ~0ull;
    if (!actor || hos_guest_range(actor, 0x578)) return;
    if (said < 6) {
        said++;
        const uint64_t owner = hos_guest_range(c->x[24], 8) ? G64(c->x[24]) : 0;
        hos_log("wild2: cam: invalid target, P %#llx value %#llx, owner %#llx vtable %#llx field250 %#llx %#llx",
                (unsigned long long)at, (unsigned long long)actor, (unsigned long long)owner,
                (unsigned long long)(hos_guest_range(owner, 8) ? G64(owner) : 0),
                (unsigned long long)(hos_guest_range(owner, 0x260) ? G64(owner + 0x250) : 0),
                (unsigned long long)(hos_guest_range(owner, 0x260) ? G64(owner + 0x258) : 0));
        if (hos_guest_range(owner, 0x2a8)) {   /* the whole target structure, +0x250 to +0x2a8 */
            char line[240];
            int n = 0;
            for (unsigned o = 0x250; o < 0x2a8; o += 8)
                n += snprintf(line + n, sizeof line - n, " %llx", (unsigned long long)G64(owner + o));
            hos_log("wild2: cam: struct%s", line);
        }
    }
    c->x[0] = 0;
}

/* TEMPORARY: entry of f_80ab72a0 (camera update). Every 1 s, record what is in the target structure, even if empty,
   because object names do not appear. The owner object is in the global variable 0x81f15968. */
void pero_camera_watch(Ctx *c) {
    (void)c;
    static int64_t last;
    static int said;
    const int64_t now = hos_now_ns();
    if (said >= 90 || now - last < 1000000000) return;
    last = now, said++;
    const uint64_t owner = G64(0x81f15968);
    if (!hos_guest_range(owner, 0x2a8)) { hos_log("wild2: cam: watch, owner %#llx", (unsigned long long)owner); return; }
    const uint64_t at = G64(owner + 0x258), actor = at && hos_guest_range(at, 8) ? G64(at) : 0;
    char line[240];
    int n = 0;
    for (unsigned o = 0x250; o < 0x2a8; o += 8)
        n += snprintf(line + n, sizeof line - n, " %llx", (unsigned long long)G64(owner + o));
    hos_log("wild2: cam: watch actor %#llx struct%s", (unsigned long long)actor, line);
}
