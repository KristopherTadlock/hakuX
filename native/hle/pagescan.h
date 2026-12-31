/*
 * Runs in a byte-per-page table (dirty.c), eight pages a step: the decoder
 * asks about every texture and vertex range it draws from, nearly always
 * finds nothing changed, and byte by byte that was 12 % of it in OutRun 2 on
 * a Cortex-A55. Plain 64-bit loads: any CPU's.
 */
#ifndef NATIVE_HLE_PAGESCAN_H
#define NATIVE_HLE_PAGESCAN_H

#include <stdint.h>

/* The first of pages [p, end) whose byte is not v; end if all are, p if it is
 * past end. Every byte is loaded with acquire order, as one at a time. */
static inline uint64_t nc_page_skip(const uint8_t *t, uint64_t p, uint64_t end, uint8_t v)
{
    const uint64_t all = v * 0x0101010101010101ull;
    while (p < end && ((uintptr_t)(t + p) & 7)) {
        if (__atomic_load_n(t + p, __ATOMIC_ACQUIRE) != v) {
            return p;
        }
        p++;
    }
    while (p + 8 <= end && __atomic_load_n((const uint64_t *)(const void *)(t + p), __ATOMIC_ACQUIRE) == all) {
        p += 8;
    }
    while (p < end && __atomic_load_n(t + p, __ATOMIC_ACQUIRE) == v) {
        p++;
    }
    return p;
}

#endif
