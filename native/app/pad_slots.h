/*
 * hakuX native core, app front end — which player each gamepad is, on Linux
 * (linux_main.c). Pure: tests/hle/test_linux_rules.c.
 *
 * Thimsy's own pad is always player 1. Another pad has the number Thimsy
 * gave it (its mirror's name in the system, "thimsy-padd/p2/..."), when that
 * is free; else the first free one, player 1's only where there is no
 * built-in pad. A pad keeps its number until it goes.
 */
#ifndef NATIVE_APP_PAD_SLOTS_H
#define NATIVE_APP_PAD_SLOTS_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define PAD_SLOTS 4

typedef struct PadSlots {
    uint32_t id[PAD_SLOTS];     /* the gamepad's SDL id, 0: none */
    bool builtin;               /* player 1's is Thimsy's own */
} PadSlots;

/* The player number in a pad's physical path, 1 and up; 0: none. */
static inline unsigned pad_phys_player(const char *phys)
{
    static const char k_pre[] = "thimsy-padd/p";
    if (!phys || strncmp(phys, k_pre, sizeof(k_pre) - 1)) {
        return 0;
    }
    unsigned n = 0;
    const char *p = phys + sizeof(k_pre) - 1;
    for (; *p >= '0' && *p <= '9' && n < 100; p++) {
        n = n * 10 + (unsigned)(*p - '0');
    }
    return *p == '/' || !*p ? n : 0;
}

/* The slot a pad with that id has, or -1. */
static inline int pad_slot_of(const PadSlots *s, uint32_t id)
{
    for (int i = 0; id && i < PAD_SLOTS; i++) {
        if (s->id[i] == id) {
            return i;
        }
    }
    return -1;
}

/* A pad came: its slot, or -1 (all taken). number: Thimsy's (1 and up), or
 * 0. *moved: the slot that player 1's pad before went to, as the built-in
 * one took its place (-1: none moved; it is out when none was free). */
static inline int pad_slot_add(PadSlots *s, uint32_t id, bool builtin, unsigned number, int *moved)
{
    *moved = -1;
    const int have = pad_slot_of(s, id);
    if (have >= 0) {
        return have;
    }
    if (builtin && !s->builtin) {
        const uint32_t was = s->id[0];
        s->id[0] = id;
        s->builtin = true;
        for (int i = 1; was && i < PAD_SLOTS; i++) {
            if (!s->id[i]) {
                s->id[i] = was;
                *moved = i;
                break;
            }
        }
        return 0;
    }
    if (number >= 1 && number <= PAD_SLOTS && !s->id[number - 1]) {
        s->id[number - 1] = id;
        return (int)number - 1;
    }
    for (int i = s->builtin ? 1 : 0; i < PAD_SLOTS; i++) {
        if (!s->id[i]) {
            s->id[i] = id;
            return i;
        }
    }
    return -1;
}

/* A pad went: the slot it had, or -1. */
static inline int pad_slot_remove(PadSlots *s, uint32_t id)
{
    const int i = pad_slot_of(s, id);
    if (i >= 0) {
        s->id[i] = 0;
        if (i == 0) {
            s->builtin = false;
        }
    }
    return i;
}

/* The players with a controller plugged in: player 1 always (as on
 * Android: Controllers.padMask). */
static inline unsigned pad_slots_mask(const PadSlots *s)
{
    unsigned m = 1;
    for (int i = 0; i < PAD_SLOTS; i++) {
        m |= s->id[i] ? 1u << i : 0;
    }
    return m;
}

#endif
