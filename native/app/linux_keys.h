/*
 * hakuX native core, Linux's program — keyboards, for the in-game menu
 * (linux_keys.c): Escape, or a handheld's Back or Menu key, opens it, as
 * Android's Back; Thimsy sends Escape for its "hakuX Menu", and for its
 * hotkeys F2 (save state), F4 (load state) and F6 (fast forward), which act
 * once they are let go. SDL reads
 * keyboards only with a window, and there is none here.
 */
#ifndef NATIVE_APP_LINUX_KEYS_H
#define NATIVE_APP_LINUX_KEYS_H

#include "native/app/ui/menu.h"

#include <stdbool.h>

void nc_keys_start(void);
/* The touchscreen's own axes: wider than high. */
bool nc_keys_touch_wide(void);
/* Each press (and repeat) since the last read, and each finger on a
 * touchscreen (its slot), at x, y of the panel (0..1). */
void nc_keys_read(void (*key)(UiKey k), void (*touch)(int finger, UiTouch t, float x, float y));

#endif
