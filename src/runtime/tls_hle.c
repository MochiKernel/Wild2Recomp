/* TLS slot 0 is kept empty.
   The game keeps its "thread number" in the first TLS slot it asks for (it got slot 0), but some other code writes something
   else to slot 0 on the video thread, so the buffer index becomes garbage and crashes. The kit hands out slots from 0; here
   slot 0 is taken and left unused, so the game gets slot 1 and stray writes to slot 0 do no harm.
   SetTlsValue records who writes slot 0, so the cause can be confirmed from the log. */
#include "hos.h"

void pero_kit_AllocateTlsSlot(Ctx *c); /* originals from host/hos_thread.c, renamed by runtime_patch.py */
void pero_kit_SetTlsValue(Ctx *c);

void imp__ZN2nn2os15AllocateTlsSlotEPNS0_7TlsSlotEPFvmE(Ctx *c) {
    const uint64_t out = c->x[0], destructor = c->x[1];
    pero_kit_AllocateTlsSlot(c);
    if ((uint32_t)c->x[0] != 0 || G32(out) != 0) return;
    hos_log("wild2: tls: slot 0 kept empty");
    c->x[0] = out;
    c->x[1] = destructor;
    pero_kit_AllocateTlsSlot(c);
}

void imp__ZN2nn2os11SetTlsValueENS0_7TlsSlotEm(Ctx *c) {
    static int told;
    if ((uint32_t)c->x[0] == 0 && told < 6) {
        told++;
        hos_log("wild2: tls: some code wrote slot 0 = %#llx (from %#llx)", (unsigned long long)c->x[1],
                (unsigned long long)c->x[30]);
    }
    pero_kit_SetTlsValue(c);
}
