/*
 * hakuX HLE GPU: parts of a title's picture left out for speed.
 *
 * For devices that can't draw everything a title asks for. Off unless asked
 * for: the option "cut=reflections,shadows,lights,glow" (HAKUX_HLE_CUT), or
 * the property debug.hakux.cut, live. A title doesn't say what its draws are
 * for; they are told by how they are drawn (pb/pbdraw.c cut_draw), so a cut
 * may find nothing in one title and too much in another.
 *
 *   reflections  a small square target the scene is drawn into (an
 *                environment map's face) is drawn again every eighth time only
 *   shadows      shadow maps aren't drawn and everything is lit where they
 *                are compared; shadow volumes aren't drawn
 *   lights       fixed-function point and spot lights are off (the
 *                directional ones stay)
 *   glow         full-target filter passes into small targets, and their
 *                blend over the picture, are left out
 */
#ifndef HW_XBOX_HLE_CUTS_H
#define HW_XBOX_HLE_CUTS_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { HLE_CUT_REFLECTIONS = 1, HLE_CUT_SHADOWS = 2, HLE_CUT_LIGHTS = 4, HLE_CUT_GLOW = 8 };

extern unsigned g_hle_cuts;             /* the decoder's to write (cuts_poll) */

static inline unsigned hle_cuts(void)
{
    return __atomic_load_n(&g_hle_cuts, __ATOMIC_RELAXED);
}

/* The parts a list names (commas between, unknown names ignored). */
static inline unsigned hle_cuts_parse(const char *s)
{
    static const char *const k_name[] = { "reflections", "shadows", "lights", "glow" };
    unsigned cuts = 0;
    while (s && *s) {
        const size_t n = strcspn(s, ",");
        for (unsigned i = 0; i < 4; i++) {
            cuts |= n == strlen(k_name[i]) && !strncmp(s, k_name[i], n) ? 1u << i : 0;
        }
        s += n + (s[n] == ',');
    }
    return cuts;
}

/* An environment map's face: whether this frame's drawing of it is left out.
 * Its first two are drawn (it has a picture then), after them each eighth. */
typedef struct HleCutEnv {
    uint64_t swap;                      /* the frame it was last asked about */
    uint32_t seen;
    bool out;
} HleCutEnv;

#define HLE_CUT_ENV_EVERY 8

static inline bool hle_cut_env(HleCutEnv *e, uint64_t swap)
{
    if (!e->seen || e->swap != swap) {
        e->swap = swap;
        e->seen++;
        e->out = e->seen > 2 && e->seen % HLE_CUT_ENV_EVERY;
    }
    return e->out;
}

#endif
