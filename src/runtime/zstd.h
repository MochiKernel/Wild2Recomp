/* The zstd prototypes nup_romfs.c uses; the kit ships libzstd.a without headers. */
#pragma once
#include <stddef.h>
size_t ZSTD_decompress(void *dst, size_t dstCapacity, const void *src, size_t compressedSize);
unsigned ZSTD_isError(size_t code);
const char *ZSTD_getErrorName(size_t code);
