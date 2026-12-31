/*
 * hakuX native core, Linux's program — the on-screen controls (touch_pad.c,
 * shared with Android) drawn over the game, and their editor:
 * OnScreenController's and OverlayEditorBar's part on Android. The main
 * thread's.
 */
#ifndef NATIVE_APP_LINUX_PAD_UI_H
#define NATIVE_APP_LINUX_PAD_UI_H

#include <stdbool.h>
#include <stdint.h>

/* The window w x h; hdd: the hard disk's folder (the arrangement is kept
 * beside it, as the Android app keeps its own). */
void nc_padui_start(uint32_t w, uint32_t h, const char *hdd);
/* A finger (0 to TP_FINGERS - 1), phase 0 down, 1 moved, 2 up, at x, y of
 * the picture. true: the menu is asked for. */
bool nc_padui_touch(int finger, int phase, float x, float y);
/* Nothing held (a box opened over the game). */
void nc_padui_release(void);
/* The menu's: whether the controls show, the other way, and the editor. */
bool nc_padui_shown(void);
void nc_padui_toggle(void);
void nc_padui_edit(void);
bool nc_padui_editing(void);
void nc_padui_cancel(void);     /* the editor, its changes dropped */
/* Each pass of the main loop: what changed is drawn. hidden: a frame without
 * any of it. */
void nc_padui_tick(bool hidden);

#endif
