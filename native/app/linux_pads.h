/*
 * hakuX native core, Linux's program — the gamepads (linux_pads.c): each
 * one's player and mapping, its state to the core or its presses to the
 * in-game menu, and the title's rumble. On Android this is PadRouter's.
 * The main thread's.
 */
#ifndef NATIVE_APP_LINUX_PADS_H
#define NATIVE_APP_LINUX_PADS_H

#include "native/app/ui/menu.h"

#include <SDL3/SDL.h>

/* SDL's gamepads are up: those connected now, for the run's choices (kept,
 * and read again at nc_pads_assign). */
void nc_pads_start(const UiRun *run);
void nc_pads_event(const SDL_Event *ev);
/* Every pad read. menu: its presses go to key(), and the game sees nothing
 * held; back in the game, a pad plays again once everything on it is let go. */
void nc_pads_read(bool menu, void (*key)(UiKey k));
/* The run's choices changed: who plays as whom, again. */
void nc_pads_assign(void);
void nc_pads_stop(void);        /* no rumble */

/* The pads connected (UiHost.pads, UiHost.pad). */
int nc_pads_count(void);
const char *nc_pads_info(int i, const char **key, int *player);

#endif
