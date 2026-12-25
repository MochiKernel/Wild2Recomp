/* Wild2Recomp, Phase 1: empty skeleton. There is no game code here. */
#include "platform/log.h"

int sceKernelUsleep(unsigned int microseconds);

int main(void) {
    po_log("Phase 1 started");
    po_notify("Wild2Recomp: skeleton is running");

    /* Do not exit on our own: close with the PS button > Close Game. */
    for (unsigned beat = 1;; ++beat) {
        sceKernelUsleep(5 * 1000 * 1000);
        po_log("heartbeat %u", beat);
    }
}
