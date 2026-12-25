/* Save thumbnails (crash when opening the inventory).

   f_80b9b7b0 builds an nvnBuffer on a memory pool: x1 = {pool, position}, x2+0x40 = size. The game asks for 0xC0000 bytes
   but its pool is 0x90000 (512x288 RGBA8). The kit refuses a buffer larger than its pool, the game does not check the
   result, and it crashes on the empty buffer. Limit the size to what is in the pool before the buffer is built.
   Inserted at the start of that function by scripts/splice.py. */
#include "hos.h"

#define NVN_POOL_MAGIC 0x4c4f4f50u   /* "POOL": the kit's pool object = {magic, flags, memory, size} */

void pero_thumb_size(Ctx *c) {
    const uint64_t pool = G64(ARG(1));
    if (!pool || G32(pool) != NVN_POOL_MAGIC) return;
    const uint64_t offset = G32(ARG(1) + 8), size = G64(pool + 16);
    if (offset < size && G32(ARG(2) + 0x40) > size - offset) G32(ARG(2) + 0x40) = (uint32_t)(size - offset);
}
