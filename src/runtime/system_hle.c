/* System calls BotW uses that the kit's runtime does not have. Without replacements the original SDK code tries to talk to a
   Switch system that does not exist and the game stops itself (CommitSaveData during the first autosave). */
#include "hos.h"
#include <time.h>

/* Saves: the kit writes files directly, so there is nothing to commit or extend. */
HLE(_ZN2nn2fs14CommitSaveDataEPKc) { RET(0); }
HLE(_ZN2nn2fs14ExtendSaveDataERKNS_7account3UidEll) { RET(0); }

#define SAVE_SIZE (64LL << 20)
HLE(_ZN2nn2fs15GetSaveDataSizeEPlS1_RKNS_7account3UidE) { G64(ARG(0)) = SAVE_SIZE; G64(ARG(1)) = SAVE_SIZE; RET(0); }
HLE(_ZN2nn2fs18GetSaveDataSizeMaxEPlS1_) { G64(ARG(0)) = SAVE_SIZE; G64(ARG(1)) = SAVE_SIZE; RET(0); }

/* Clock: SteadyClockTimePoint = { s64 seconds; u8 source[16] }. */
HLE(_ZN2nn4time19StandardSteadyClock19GetCurrentTimePointEPNS0_20SteadyClockTimePointE) {
    G64(ARG(0)) = (uint64_t)(hos_now_ns() / 1000000000LL);
    G64(ARG(0) + 8) = 1;
    G64(ARG(0) + 16) = 0;
    RET(0);
}
HLE(_ZN2nn4time26StandardNetworkSystemClock3nowEv) { RET((uint64_t)time(NULL)); }

/* AllocateMemoryBlock in the kit only moves forward, so freed blocks are simply left alone. */
HLE(_ZN2nn2os15FreeMemoryBlockEmm) {}
