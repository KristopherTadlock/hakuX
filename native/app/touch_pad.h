/*
 * hakuX native core — the on-screen controller, shared by Android
 * (NativeCoreActivity, through app_main.c's JNI) and Linux (linux_ui.c):
 * where each control is, what every finger presses, the swipe up that opens
 * the menu and editing the arrangement. Each platform draws it its own way.
 * Laid out like the original Xbox controller (the "Duke").
 *
 * Coordinates are pixels of the overlay. One thread.
 */
#ifndef NATIVE_APP_TOUCH_PAD_H
#define NATIVE_APP_TOUCH_PAD_H

#include "native/dev/usb.h"

#include <stdbool.h>
#include <stddef.h>

/* In the order of Android's ControlId. */
typedef enum TpId {
    TP_A, TP_B, TP_X, TP_Y, TP_WHITE, TP_BLACK, TP_BACK, TP_START, TP_LEFT_TRIGGER, TP_RIGHT_TRIGGER,
    TP_LEFT_STICK, TP_RIGHT_STICK, TP_LEFT_CLICK, TP_RIGHT_CLICK, TP_DPAD, TP_MENU, TP_COUNT, TP_NONE = -1
} TpId;

typedef enum TpKind { TP_FACE, TP_GEM, TP_PILL, TP_STICK, TP_CROSS, TP_TRIGGER, TP_CLICK, TP_JEWEL } TpKind;

#define TP_FINGERS 10
#define TP_OPACITY 0.5f
#define TP_MIN_OPACITY 0.1f

/* dpad bits */
#define TP_UP 1u
#define TP_DOWN 2u
#define TP_LEFT 4u
#define TP_RIGHT 8u

typedef struct TpControl {
    float cx, cy, r, opacity;
    bool visible;
} TpControl;

typedef struct TouchPad {
    float w, h;
    float density, slop;        /* pixels a dp, and a finger's wobble */
    TpControl c[TP_COUNT];
    bool minimal;               /* only the menu jewel shows */
    bool jewel_hidden;          /* minimal, not even the jewel */
    bool editing;

    struct { bool down; float x, y; } finger[TP_FINGERS];
    /* playing: the finger on each, -1: none */
    int held[TP_COUNT];         /* buttons */
    int stick_finger[2];
    float stick[2][2];
    int dpad_finger;
    unsigned dpad;
    int menu_finger;
    bool menu_pressed;
    struct { bool tracking, triggered; int finger; float x, y; } swipe;
    /* editing */
    TpId selected;
    int drag, drag_finger;
    float drag_dx, drag_dy, pinch_from, pinch_r;
} TouchPad;

/* What a touch did. */
#define TP_REDRAW 1u            /* something looks different */
#define TP_OPEN_MENU 2u         /* the jewel was tapped, or swiped up */
#define TP_EDITED 4u            /* the arrangement or the selection changed */

TpKind tp_kind(TpId id);
const char *tp_label(TpId id);  /* drawn on it */
const char *tp_title(TpId id);  /* its name, editing */
const char *tp_key(TpId id);    /* its name in the saved file */
/* How far from a control's centre its touches and edit box reach, in radii. */
float tp_reach(TpKind kind);

/* Nothing set yet: size it first. */
void tp_init(TouchPad *p);
/* The overlay's size: the first one sets the defaults, a later one scales
 * the arrangement as it is. */
void tp_size(TouchPad *p, float w, float h, float density, float slop);
void tp_defaults(float w, float h, TpControl out[TP_COUNT]);
/* One control from a saved file: x, y as parts of the width and height, r of
 * the height. Out of range: clamped. */
void tp_set(TouchPad *p, TpId id, float x, float y, float r, bool visible, float opacity);
/* The saved file (overlay_layout.json): read over the arrangement (false: not
 * one; it stays), and written (false: out too small). */
bool tp_load_json(TouchPad *p, const char *json);
bool tp_save_json(const TouchPad *p, char *out, size_t n);

/* Fingers: id 0 to TP_FINGERS - 1. */
unsigned tp_down(TouchPad *p, int id, float x, float y);
unsigned tp_move(TouchPad *p, int id, float x, float y);
unsigned tp_up(TouchPad *p, int id);
/* Every finger gone, nothing held. */
void tp_release(TouchPad *p);
/* Changing any of these releases everything. */
void tp_mode(TouchPad *p, bool minimal, bool jewel_hidden, bool editing);

/* Not drawn and not touchable while playing. */
bool tp_off(const TouchPad *p, TpId id);
bool tp_pressed(const TouchPad *p, TpId id);
/* What the fingers hold, as an Xbox controller's state. */
void tp_state(const TouchPad *p, NcPadState *s);

/* Editing: the selected control, or every one when none is. */
void tp_resize(TouchPad *p, float factor);
void tp_toggle_visible(TouchPad *p);
void tp_change_opacity(TouchPad *p, float delta);
void tp_reset(TouchPad *p);
/* In percent; -1: they differ. */
int tp_scale_percent(const TouchPad *p);
int tp_opacity_percent(const TouchPad *p);
/* The corner handle that resizes the selected control: its radius. */
float tp_handle_radius(const TouchPad *p);

#endif
