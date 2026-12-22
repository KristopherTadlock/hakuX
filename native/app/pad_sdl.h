/*
 * hakuX native core, app front end — an SDL gamepad as an Xbox controller:
 * the default layout, by position (Android's legacy input, "padinput=sdl",
 * and Linux's; data/Controllers.kt's defaults are the same).
 */
#ifndef NATIVE_APP_PAD_SDL_H
#define NATIVE_APP_PAD_SDL_H

#include "native/dev/usb.h"

#include <SDL3/SDL.h>

/* p's state added to s: buttons either, each stick the one pushed furthest. */
void nc_pad_read_sdl(SDL_Gamepad *p, NcPadState *s);

#endif
