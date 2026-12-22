/*
 * hakuX native core, app front end — a controller's mapping onto the Xbox
 * controller (pad_map.c): data/Controllers.kt's PadProfile and PadState in C,
 * with SDL's gamepad buttons and axes for Android's keys and axes. Pure:
 * tests/hle/test_linux_ui.c.
 */
#ifndef NATIVE_APP_PAD_MAP_H
#define NATIVE_APP_PAD_MAP_H

#include "native/dev/usb.h"

#include <stdbool.h>

#define PAD_KEYS 32             /* SDL_GamepadButton's, and room */
#define PAD_AXES 8              /* SDL_GamepadAxis's, and room */
#define PAD_BINDS 4             /* bindings of one input */

/* The Duke's inputs, in XInput's order (Controllers.kt) and by its names. */
typedef enum PadIn {
    PI_A, PI_B, PI_X, PI_Y, PI_BLACK, PI_WHITE, PI_START, PI_BACK, PI_LTHUMB, PI_RTHUMB,
    PI_DPAD_UP, PI_DPAD_DOWN, PI_DPAD_LEFT, PI_DPAD_RIGHT, PI_LT, PI_RT,
    PI_LS_X, PI_LS_Y, PI_RS_X, PI_RS_Y, PI_COUNT
} PadIn;

/* A key, or one half of an axis (dir 1 / -1; a stick input's direction). */
typedef struct PadBind {
    int8_t dir;                 /* 0: a key */
    uint8_t code;
} PadBind;

typedef struct PadMap {
    PadBind bind[PI_COUNT][PAD_BINDS];
    uint8_t n[PI_COUNT];
    float deadzone_l, deadzone_r;
    float threshold;            /* an axis pressed that far is a digital button's press */
} PadMap;

/* A controller's live state: axes -1..1, triggers 0..1. */
typedef struct PadRaw {
    bool key[PAD_KEYS];
    float axis[PAD_AXES];
} PadRaw;

/* No binding, the settings' defaults. */
void pad_map_init(PadMap *m);
/* "A", "LS_X", ... ; -1: none of them. */
int pad_map_input(const char *name);
/* "k<code>", "a<axis>+", "a<axis>-" added to an input's; false: not one, or no room. */
bool pad_map_add(PadMap *m, int input, const char *binding);
bool pad_map_binds_key(const PadMap *m, int key);
/* The Duke's state (*s cleared first). */
void pad_map_compute(const PadMap *m, const PadRaw *raw, NcPadState *s);

#endif
