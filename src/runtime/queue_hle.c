/* nn::os::MessageQueue "peek" (look at a message without taking it). The kit only has the LightMessageQueue version; the
   normal one is not hooked, so the original SDK code reads a queue that the runtime really owns and always sees it empty.
   BotW peeks before sending a wake message to its worker threads; without this the loader threads wait for each other
   forever. Both kinds of queue are the same object in the runtime, so calls are passed straight on. */
#include "hos.h"

void imp__ZN2nn2os24TryPeekLightMessageQueueEPmPKNS0_21LightMessageQueueTypeE(Ctx *c);
void imp__ZN2nn2os26TimedPeekLightMessageQueueEPmPKNS0_21LightMessageQueueTypeENS_8TimeSpanE(Ctx *c);

/* bool TryPeekMessageQueue(u64 *out, MessageQueueType const*) */
HLE(_ZN2nn2os19TryPeekMessageQueueEPmPKNS0_16MessageQueueTypeE) {
    imp__ZN2nn2os24TryPeekLightMessageQueueEPmPKNS0_21LightMessageQueueTypeE(c);
}

/* bool TimedPeekMessageQueue(u64 *out, MessageQueueType const*, TimeSpan) */
HLE(_ZN2nn2os21TimedPeekMessageQueueEPmPKNS0_16MessageQueueTypeENS_8TimeSpanE) {
    imp__ZN2nn2os26TimedPeekLightMessageQueueEPmPKNS0_21LightMessageQueueTypeENS_8TimeSpanE(c);
}

/* void PeekMessageQueue(u64 *out, MessageQueueType const*): wait until there is a message */
HLE(_ZN2nn2os16PeekMessageQueueEPmPKNS0_16MessageQueueTypeE) {
    const uint64_t out = ARG(0), queue = ARG(1);
    do {
        c->x[0] = out;
        c->x[1] = queue;
        c->x[2] = 1000000000ULL;   /* 1 s per round */
        imp__ZN2nn2os26TimedPeekLightMessageQueueEPmPKNS0_21LightMessageQueueTypeENS_8TimeSpanE(c);
    } while (!(c->x[0] & 1));
}
