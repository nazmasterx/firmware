#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sanitizer/asan_interface.h>
#define __xdata
#include "copy.inc"

static uint8_t src[65552], out[65552], expected[65552];

int main(void)
{
    for (unsigned i = 0; i < sizeof src; ++i)
        src[i] = (uint8_t)(i * 37 + (i >> 8) + 1);
    for (unsigned n = 0; n <= UINT16_MAX; ++n) {
        unsigned dst = 1 + n % 7;
        memset(out, 0xa5, n + 16);
        memset(expected, 0xa5, n + 16);
        memcpy(expected + dst, src, n);
        __asan_poison_memory_region(src + n, sizeof src - n);
        __asan_poison_memory_region(out + dst + n, sizeof out - dst - n);
        xcopy(out + dst, src, n);
        __asan_unpoison_memory_region(out, sizeof out);
        __asan_unpoison_memory_region(src, sizeof src);
        assert(memcmp(out, expected, n + 16) == 0);
    }
    puts("PASS 65536 copy lengths with variable alignment, red zones and both sentinels");
}
