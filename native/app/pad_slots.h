/*
 * hakuX native core, app front end — which player each gamepad is, on Linux
 * (linux_main.c). Pure: tests/hle/test_linux_rules.c.
 *
 * As Android's (data/Controllers.kt assign): a controller chosen for a
 * player first, then the automatic players take the others. Where Android
 * goes by the order the controllers came in, here Thimsy's own pad comes
 * first (player 1), then each pad keeps the player it was, then the number
 * Thimsy gave it (its mirror's name in the system, "thimsy-padd/p2/..."),
 * then the order they came in.
 */
#ifndef NATIVE_APP_PAD_SLOTS_H
#define NATIVE_APP_PAD_SLOTS_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define PAD_SLOTS 4
#define PAD_KEY_MAX 160         /* a controller's key (01-run-contract.md) */

typedef enum PadMode { PAD_AUTO, PAD_DEVICE, PAD_OFF } PadMode;

/* A player's controller: the next one, a chosen one, or none. */
typedef struct PadChoice {
    PadMode mode;
    char key[PAD_KEY_MAX];      /* PAD_DEVICE: its unit key */
    char name[96];
} PadChoice;

typedef struct PadDev {
    const char *key;            /* its unit key */
    bool builtin;               /* Thimsy's own */
    unsigned number;            /* the player Thimsy made it, 1 and up; 0: none */
    int player;                 /* in: the player it was, -1 none; out: the one it is */
} PadDev;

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

/* Each of the n devices' player, in dev[].player (-1: it plays as none). */
static inline void pad_assign(const PadChoice choice[PAD_SLOTS], PadDev *dev, int n)
{
    int was[32];
    bool taken[PAD_SLOTS];
    n = n > 32 ? 32 : n;
    for (int i = 0; i < n; i++) {
        was[i] = dev[i].player;
        dev[i].player = -1;
    }
    for (int p = 0; p < PAD_SLOTS; p++) {
        taken[p] = choice[p].mode != PAD_AUTO;
        for (int i = 0; choice[p].mode == PAD_DEVICE && i < n; i++) {
            if (dev[i].player < 0 && !strcmp(dev[i].key, choice[p].key)) {
                dev[i].player = p;
                break;
            }
        }
    }
    /* the built-in pad, the player each was, Thimsy's number, the rest */
    for (int pass = 0; pass < 4; pass++) {
        for (int i = 0; i < n; i++) {
            if (dev[i].player >= 0 || (pass == 0 && !dev[i].builtin)) {
                continue;
            }
            int p = pass == 1 ? was[i] : pass == 2 ? (int)dev[i].number - 1 : 0;
            if (pass == 0 || pass == 3) {
                while (p < PAD_SLOTS && taken[p]) {
                    p++;
                }
            }
            if (p >= 0 && p < PAD_SLOTS && !taken[p]) {
                dev[i].player = p;
                taken[p] = true;
            }
        }
    }
}

/* The players with a controller plugged in: player 1 always (as on
 * Android: Controllers.padMask). */
static inline unsigned pad_mask(const PadDev *dev, int n)
{
    unsigned m = 1;
    for (int i = 0; i < n; i++) {
        m |= dev[i].player >= 0 ? 1u << dev[i].player : 0;
    }
    return m;
}

#endif
