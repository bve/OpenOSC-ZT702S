// memcpy, memmove's forward case and memset by words: newlib-nano's go byte by byte, and drawing spends much of its time in them.
#include <stddef.h>
#include <stdint.h>
#pragma GCC optimize("O2", "no-tree-loop-distribute-patterns")
typedef uint32_t __attribute__((may_alias)) word_t;

void *memset(void *to, int value, size_t n) {
    uint8_t *p = to;
    if (n >= 8) {
        while ((uintptr_t)p & 3) { *p++ = (uint8_t)value; --n; }
        const uint32_t v = (uint8_t)value * 0x01010101u;
        word_t *w = (word_t *)p;
        for (; n >= 16; n -= 16, w += 4) { w[0] = v; w[1] = v; w[2] = v; w[3] = v; }
        for (; n >= 4; n -= 4) *w++ = v;
        p = (uint8_t *)w;
    }
    while (n--) *p++ = (uint8_t)value;
    return to;
}

void *memcpy(void *restrict to, const void *restrict from, size_t n) {
    uint8_t *p = to;
    const uint8_t *q = from;
    if (n >= 8) {
        while ((uintptr_t)p & 3) { *p++ = *q++; --n; }
        word_t *w = (word_t *)p;
        const word_t *r = (const word_t *)q;            // Unaligned reads by single words are fine on the M4.
        for (; n >= 16; n -= 16, w += 4, r += 4) {
            uint32_t a, b, c, d;
            __asm__("ldr %0, [%4]\n ldr %1, [%4, #4]\n ldr %2, [%4, #8]\n ldr %3, [%4, #12]" : "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(d) : "r"(r) : "memory");
            w[0] = a; w[1] = b; w[2] = c; w[3] = d;
        }
        for (; n >= 4; n -= 4) {
            uint32_t a;
            __asm__("ldr %0, [%1], #4" : "=&r"(a), "+r"(r) : : "memory");
            *w++ = a;
        }
        p = (uint8_t *)w;
        q = (const uint8_t *)r;
    }
    while (n--) *p++ = *q++;
    return to;
}
