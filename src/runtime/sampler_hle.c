/* nvnSamplerCompare: the kit does not have this function and answers 0 ("not equal"). The game uses it to find an equal
   sampler in its cache before making a new one (f_80b9aa68: a non-zero answer = equal), so without it every request registers
   a new sampler. Called in place of the original calls by scripts/splice.py.
   The kit's sampler object: {magic 'SMP', 48 bytes of parameters}; BuilderSetDefaults zeroes the parameters. */
#include "hos.h"

#define SAMPLER_BYTES 52u

void pero_sampler_compare(Ctx *c) {
    const uint64_t a = ARG(0), b = ARG(1);
    RET(hos_guest_range(a, SAMPLER_BYTES) && hos_guest_range(b, SAMPLER_BYTES) && !memcmp(GP(a), GP(b), SAMPLER_BYTES));
}
