/* Small Yaz0 compressor (hash chain). Usage: yaz0 <input> <output> [alignment]
   The game's layout archives are stored as Yaz0, so they must be compressed again after changing a texture. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define WINDOW 0x1000
#define MAX_LEN 0x111
#define BITS 16

int main(int argc, char **argv) {
    if (argc < 3) return fprintf(stderr, "usage: yaz0 <input> <output> [alignment]\n"), 1;
    FILE *in = fopen(argv[1], "rb"), *out = fopen(argv[2], "wb");
    if (!in || !out) return fprintf(stderr, "yaz0: cannot open file\n"), 1;
    fseek(in, 0, SEEK_END);
    const long n = ftell(in);
    rewind(in);
    uint8_t *src = malloc(n), *dst = malloc(16 + n + n / 8 + 16);
    static long head[1 << BITS], prev[WINDOW];
    if (!src || !dst || fread(src, 1, n, in) != (size_t)n) return 1;
    for (long i = 0; i < 1 << BITS; i++) head[i] = -1;
    const uint32_t align = argc > 3 ? (uint32_t)strtoul(argv[3], 0, 0) : 0;
    const uint8_t header[16] = {'Y', 'a', 'z', '0', n >> 24, n >> 16, n >> 8, n, align >> 24, align >> 16, align >> 8, align};
    for (int i = 0; i < 16; i++) dst[i] = header[i];
    long at = 0, o = 16, code_at = 0;
    int bit = 0;
    while (at < n) {
        if (!bit) code_at = o++, dst[code_at] = 0, bit = 0x80;
        long best = 0, dist = 0;
        if (at + 2 < n) {
            const uint32_t h = ((uint32_t)(src[at] << 16 | src[at + 1] << 8 | src[at + 2]) * 2654435761u) >> (32 - BITS);
            const long max = n - at < MAX_LEN ? n - at : MAX_LEN;
            long p = head[h];
            for (int tries = 0; p >= 0 && at - p <= WINDOW && tries < 64; tries++) {
                long l = 0;
                while (l < max && src[p + l] == src[at + l]) l++;
                if (l > best) best = l, dist = at - p;
                if (l == max) break;
                const long next = prev[p % WINDOW];
                if (next >= p) break;
                p = next;
            }
        }
        const long step = best >= 3 ? best : 1;
        if (best >= 3) {
            const long d = dist - 1;
            if (best >= 0x12) dst[o++] = d >> 8, dst[o++] = d, dst[o++] = best - 0x12;
            else dst[o++] = (best - 2) << 4 | d >> 8, dst[o++] = d;
        } else
            dst[code_at] |= bit, dst[o++] = src[at];
        for (long i = 0; i < step; i++, at++) {
            if (at + 2 >= n) continue;
            const uint32_t h = ((uint32_t)(src[at] << 16 | src[at + 1] << 8 | src[at + 2]) * 2654435761u) >> (32 - BITS);
            prev[at % WINDOW] = head[h];
            head[h] = at;
        }
        bit >>= 1;
    }
    return fwrite(dst, 1, o, out) != (size_t)o;
}
