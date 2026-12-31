/*
 * hakuX HLE GPU: a joined draw's indices (batch.c; no Vulkan here).
 */
#ifndef HW_XBOX_HLE_VK_BATCH_IDX_H
#define HW_XBOX_HLE_VK_BATCH_IDX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HLE_BATCH_RESTART 0xFFFFFFFFu
/* Indexed draws up to this many indices join: copying more costs what the
 * draw saved would have. */
#define HLE_BATCH_MAX_INDEXED 1024u
/* ... and only where their vertices start at most this many past the run's
 * last: a driver may make room for, or work on, all that lie between. */
#define HLE_BATCH_MAX_GAP 512u

/* HLE_QUIRK_INDEX_HINT for a joined draw: two words before its indices, the
 * mark XOR their number, and the highest (the lowest counts as 0). */
#define HLE_BATCH_HINT_WORDS 2u
#define HLE_BATCH_HINT_MARK  0x58444E49u

/* Is a run of this topology (VkPrimitiveTopology) kept apart by restarts?
 * Lists follow one another. */
static inline bool hle_batch_restarts(uint32_t topology)
{
    return topology == 2 || topology == 4 || topology == 5;     /* line strip, triangle strip, fan */
}

/* A draw's `count` indices, 0 .. count - 1 or idx's, each plus `base`, to
 * `out` (NULL: only counted); after another draw's (`next`) with a restart
 * between where the topology needs one. How many words; *max raised to the
 * highest index. */
static inline uint32_t hle_batch_put(uint32_t *out, const uint16_t *idx, uint32_t base, uint32_t count,
                                     bool next, uint32_t topology, uint32_t *max)
{
    const uint32_t r = next && hle_batch_restarts(topology);
    if (out) {
        if (r) {
            *out++ = HLE_BATCH_RESTART;
        }
        uint32_t hi = 0;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t v = idx ? idx[i] : i;
            hi = v > hi ? v : hi;
            out[i] = base + v;
        }
        *max = base + hi > *max ? base + hi : *max;
    }
    return count + r;
}

#endif
