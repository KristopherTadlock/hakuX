/*
 * hakuX native core — the APU's sound device on Linux: SDL3's default one
 * (out_dev.h), through ALSA or PipeWire as the system has it. SDL moves the
 * stream itself when the default device changes or goes, so apu_out_lost is
 * never called here.
 */
#include "native/dev/apu/out_dev.h"

#include <SDL3/SDL.h>
#include <stdio.h>

struct ApuOutDev {
    SDL_AudioStream *stream;
    int chunk;                  /* bytes a fill: the callback's size asked for */
};

static void SDLCALL on_need(void *user, SDL_AudioStream *stream, int need, int total)
{
    ApuOutDev *d = user;
    uint8_t buf[16384];
    while (need > 0) {
        const int n = SDL_min(SDL_min(need, d->chunk), (int)sizeof(buf)) & ~(OUT_FRAME_BYTES - 1);
        if (n <= 0) {
            break;
        }
        apu_out_fill(buf, n);
        SDL_PutAudioStreamData(stream, buf, n);
        need -= n;
    }
}

ApuOutDev *apu_outdev_open(int samples, const char **why)
{
    ApuOutDev *d = SDL_calloc(1, sizeof(*d));
    char n[16];
    snprintf(n, sizeof(n), "%d", samples);
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, n);
    if (d && SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, OUT_RATE };
        d->chunk = samples * OUT_FRAME_BYTES;
        d->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, on_need, d);
        if (d->stream) {
            *why = "open";
            return d;                   /* paused until apu_outdev_start */
        }
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    *why = SDL_GetError();
    SDL_free(d);
    return NULL;
}

bool apu_outdev_start(ApuOutDev *d, const char **why)
{
    const bool ok = SDL_ResumeAudioStreamDevice(d->stream);
    *why = ok ? "started" : SDL_GetError();
    return ok;
}

void apu_outdev_pause(ApuOutDev *d)
{
    SDL_PauseAudioStreamDevice(d->stream);
}

void apu_outdev_close(ApuOutDev *d)
{
    SDL_DestroyAudioStream(d->stream);  /* closes its device too */
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    SDL_free(d);
}
