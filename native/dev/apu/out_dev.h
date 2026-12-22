/*
 * hakuX native core — the sound device under the APU's output (out.c): it
 * pulls 48 kHz 16-bit stereo through a callback. One file per platform,
 * chosen by the build:
 *   out_aaudio.c  Android
 *   out_sdl.c     Linux
 * out.c has the rest: the ring, a device lost and opened again, the pause.
 */
#ifndef NATIVE_DEV_APU_OUT_DEV_H
#define NATIVE_DEV_APU_OUT_DEV_H

#include <stdbool.h>
#include <stdint.h>

#define OUT_RATE 48000
#define OUT_FRAME_BYTES 4   /* a stereo sample: two 16-bit channels */

typedef struct ApuOutDev ApuOutDev;

/* The default device, taking samples frames a callback, not started; NULL
 * when none opens (*why: a word on it, static or the platform's). */
ApuOutDev *apu_outdev_open(int samples, const char **why);
/* Its callbacks run; false: it would not (*why). Also after a pause. */
bool apu_outdev_start(ApuOutDev *d, const char **why);
/* Its callbacks stop until the next start. */
void apu_outdev_pause(ApuOutDev *d);
/* No callback comes from it any more once this returns. */
void apu_outdev_close(ApuOutDev *d);

/* out.c's, called by the device: */
/* One callback's worth, on the device's thread; never waits. */
void apu_out_fill(uint8_t *stream, int bytes);
/* The device was lost (unplugged, a route change): any thread, the
 * callback's too. Its closing and another's opening happen elsewhere. */
void apu_out_lost(ApuOutDev *d, const char *why);

#endif
