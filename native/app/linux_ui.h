/*
 * hakuX native core, Linux's program — the in-game menu and the lines over
 * the game (linux_ui.c), on screen: NativeCoreActivity's and SaveStates'
 * part on Android. The main thread's.
 */
#ifndef NATIVE_APP_LINUX_UI_H
#define NATIVE_APP_LINUX_UI_H

#include "native/app/ui/menu.h"

struct HleWindow;

/* What the menu asks of the program; nc_ui_wants says it once it is time. */
typedef enum NcUiWant {
    NC_UI_NOTHING,
    NC_UI_EXIT,                 /* the game ends */
    NC_UI_LOAD,                 /* the program again, into nc_ui_state() */
    NC_UI_RESTART,              /* the program again, the game from its start */
} NcUiWant;

/* runfile: "ui="'s, or NULL. hdd: the hard disk's folder. state: the
 * savestate this run loads, or NULL. pause: the emulation held for the menu,
 * or going on. The window is open, and the presenter not started yet. */
void nc_ui_start(struct HleWindow *win, const char *runfile, const char *hdd, const char *state,
                 void (*pause)(bool on));
const UiRun *nc_ui_run(void);
bool nc_ui_open(void);
void nc_ui_key(UiKey k);
/* A finger (its slot) at x, y of the panel (0..1). */
void nc_ui_touch(int finger, UiTouch t, float x, float y);
/* Each pass of the main loop: what changed is drawn. */
void nc_ui_tick(void);
NcUiWant nc_ui_wants(void);
const char *nc_ui_state(void);

/* Why the game can't go on, on screen until it is acknowledged: poll is
 * called meanwhile (it reads the keys), false ends it. The presenter has
 * stopped. false: it can't be shown. */
bool nc_ui_fatal(int kind, const char *why, bool (*poll)(void));

#endif
