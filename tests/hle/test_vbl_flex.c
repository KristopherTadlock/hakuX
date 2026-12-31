#include "native/dev/vbl_flex.h"
#include "hle_test.h"

#define TICK 16666667ull

/* A title whose frames take `frame` ns and flip at the interval-th vblank at
 * the earliest, over 10 s: its flips, and the vblanks it got. */
static void play(uint64_t frame, unsigned interval, bool flex, unsigned *flips, unsigned *vblanks,
                 uint64_t *longest)
{
    VblFlex f = { 0 };
    uint64_t begun = 0, flipped = 0;
    unsigned since = 0;
    f.tick = f.last = 0;
    *flips = *vblanks = 0;
    *longest = 0;
    for (uint64_t t = 0; t < 10000000000ull; t += 100000) {
        const uint64_t done = begun + frame;
        const int64_t wait = t >= done ? (int64_t)done : 0;
        const uint64_t due = f.tick + TICK;
        if (t < due && !(flex && vbl_flex_early(&f, t, wait))) {
            continue;
        }
        vbl_flex_came(&f, t, due, wait);
        ++*vblanks;
        since++;
        if (wait && since >= interval) {        /* the title's vblank handler flips */
            ++*flips;
            *longest = t - flipped > *longest ? t - flipped : *longest;
            flipped = begun = t;
            since = 0;
        }
    }
}

static void test_late(void)
{
    unsigned n, v;
    uint64_t l;
    play(20000000, 1, false, &n, &v, &l);
    HT_CHECK(n >= 298 && n <= 300);             /* two ticks a frame */
    play(20000000, 1, true, &n, &v, &l);
    HT_CHECK(n >= 490 && n <= 500);             /* as fast as its frames */
    HT_CHECK(v >= 598 && v <= 601);             /* and 60 vblanks a second still */
    play(28000000, 1, true, &n, &v, &l);
    HT_CHECK(n >= 350 && n <= 358);
    HT_CHECK(v >= 598 && v <= 601);
    play(45000000, 1, true, &n, &v, &l);
    HT_CHECK(n >= 218 && n <= 223);
    HT_CHECK(v >= 598 && v <= 601);
}

/* A frame that is in time waits for its vblank, to the tick. */
static void test_in_time(void)
{
    unsigned n, v;
    uint64_t l;
    play(10000000, 1, true, &n, &v, &l);
    HT_CHECK(n >= 598 && n <= 600 && v >= 598 && v <= 600);
    HT_CHECK(l <= TICK + 200000);
}

/* 30 a second on purpose: never faster, vblanks as they were. */
static void test_every_other(void)
{
    for (uint64_t frame = 8000000; frame <= 32000000; frame += 4000000) {
        unsigned n, v;
        uint64_t l;
        play(frame, 2, true, &n, &v, &l);
        HT_CHECK(n >= 296 && n <= 301);
        HT_CHECK(v >= 598 && v <= 601);
    }
}

int main(void)
{
    HT_RUN(test_late);
    HT_RUN(test_in_time);
    HT_RUN(test_every_other);
    HT_DONE();
}
