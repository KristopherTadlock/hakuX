/*
 * hakuX native core — the APU's sound device on Android: an AAudio stream
 * (out_dev.h). An ApuOutDev is the AAudioStream itself.
 */
#include "native/dev/apu/out_dev.h"

#include <aaudio/AAudio.h>

static aaudio_data_callback_result_t on_data(AAudioStream *s, void *user, void *data, int32_t frames)
{
    apu_out_fill(data, frames * OUT_FRAME_BYTES);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

/* AAudio's own thread, after the stream is lost (disconnected). */
static void on_error(AAudioStream *s, void *user, aaudio_result_t error)
{
    apu_out_lost((ApuOutDev *)s, AAudio_convertResultToText(error));
}

ApuOutDev *apu_outdev_open(int samples, const char **why)
{
    AAudioStreamBuilder *b = NULL;
    AAudioStream *s = NULL;
    aaudio_result_t r = AAudio_createStreamBuilder(&b);
    if (r == AAUDIO_OK) {
        AAudioStreamBuilder_setSampleRate(b, OUT_RATE);
        AAudioStreamBuilder_setChannelCount(b, 2);
        AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
        AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setFramesPerDataCallback(b, samples);
        AAudioStreamBuilder_setDataCallback(b, on_data, NULL);
        AAudioStreamBuilder_setErrorCallback(b, on_error, NULL);
        r = AAudioStreamBuilder_openStream(b, &s);
        AAudioStreamBuilder_delete(b);
        if (r != AAUDIO_OK) {
            s = NULL;
        }
    }
    *why = AAudio_convertResultToText(r);
    return (ApuOutDev *)s;
}

bool apu_outdev_start(ApuOutDev *d, const char **why)
{
    const aaudio_result_t r = AAudioStream_requestStart((AAudioStream *)d);
    *why = AAudio_convertResultToText(r);
    return r == AAUDIO_OK;
}

void apu_outdev_pause(ApuOutDev *d)
{
    AAudioStream_requestPause((AAudioStream *)d);
}

void apu_outdev_close(ApuOutDev *d)
{
    AAudioStream_requestStop((AAudioStream *)d);
    AAudioStream_close((AAudioStream *)d);
}
