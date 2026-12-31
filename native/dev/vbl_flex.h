/*
 * hakuX native core: vblanks that come early for a late frame.
 *
 * A title flips at a vblank: a frame that takes 20 ms waits for the second
 * one, and the rate drops from 60 to 30 at once. With this, the next vblank
 * comes as soon as such a frame is done, in place of the one due after it:
 * the title still gets 60 a second (one can be ahead, never more), and the
 * frame rate follows the frames.
 *
 * Only for a frame that took longer than a vblank's period: one that is in
 * time waits for it as ever. A title that lets two pass on purpose (30 a second) is seen still
 * waiting after one, and is left alone.
 */
#ifndef NATIVE_DEV_VBL_FLEX_H
#define NATIVE_DEV_VBL_FLEX_H

#include <stdbool.h>
#include <stdint.h>

#define VBL_FLEX_GAP_NS  1000000ull             /* after a vblank, at least */
#define VBL_FLEX_MAX_NS  200000000ull           /* a longer frame is no frame: loading */
#define VBL_FLEX_OFF_NS  5000000000ull          /* left alone, first ... */
#define VBL_FLEX_OFF_MAX 80000000000ull         /* ... and at most */

typedef struct VblFlex {
    uint64_t tick;              /* the last vblank's place in the 60 a second */
    uint64_t last;              /* when it came */
    int64_t wait;               /* the wait for a flip it came into, 0: none */
    uint64_t flip;              /* when the last one into a wait came: the frame's start */
    uint64_t period;
    uint64_t off_until, off_ns;
} VblFlex;

/* Whether a late frame may still ask for the next vblank. */
static inline bool vbl_flex_armed(const VblFlex *f, uint64_t t)
{
    return f->period && t >= f->off_until && t - f->flip > f->period &&
           t - f->flip < VBL_FLEX_MAX_NS;
}

/* The next vblank now? wait: since when the title has waited for a flip (0:
 * it doesn't). */
static inline bool vbl_flex_early(const VblFlex *f, uint64_t t, int64_t wait)
{
    return wait && vbl_flex_armed(f, t) && (uint64_t)wait > f->flip + f->period && t >= f->tick &&
           t - f->last >= VBL_FLEX_GAP_NS;
}

/* A vblank came at t, in the place of the one due at tick. */
static inline void vbl_flex_came(VblFlex *f, uint64_t t, uint64_t tick, int64_t wait)
{
    if (wait && wait == f->wait) {              /* the last one didn't end it */
        f->off_ns = f->off_ns ? f->off_ns * 2 : VBL_FLEX_OFF_NS;
        f->off_ns = f->off_ns < VBL_FLEX_OFF_MAX ? f->off_ns : VBL_FLEX_OFF_MAX;
        f->off_until = t + f->off_ns;
    }
    f->flip = wait ? t : f->flip;
    f->period = tick - f->tick;
    f->wait = wait;
    f->tick = tick;
    f->last = t;
}

#endif
