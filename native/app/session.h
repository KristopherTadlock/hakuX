/*
 * hakuX native core, app front end — one run of a game (session.c): its
 * arguments, the core on its own thread, the players' pads, the pause,
 * savestates and why it ended. The platform's entry point drives it:
 *   app_main.c    Android: NativeCoreActivity's SDL_main and its JNI
 *   linux_main.c  Linux: the hakux program
 */
#ifndef NATIVE_APP_SESSION_H
#define NATIVE_APP_SESSION_H

#include "native/core/nc.h"
#include "native/dev/usb.h"

#include <stddef.h>

/* The run's arguments (session.c's header has them); false: too few. The
 * disc is opened, the hard disk's folders made, the options applied. */
bool nc_session_setup(int argc, char *argv[]);
/* The presenter set up, on the window's thread; then the core boots and runs
 * on a thread of its own. false: no presenter (its log says why). */
bool nc_session_start(void);

enum { NC_SESSION_STOPPED = -1, NC_SESSION_BOOTING, NC_SESSION_RUNNING };
int nc_session_state(void);
/* It stopped for a quick reboot into another XBE (XLaunchNewImage): start
 * again with "relaunch". */
bool nc_session_relaunch(void);
/* It stopped as the title left (to the dashboard, a reboot, a shutdown). */
bool nc_session_quit(void);

/* The emulation and its sound stopped where they are, or going on. */
void nc_session_set_paused(bool on);

/* ---- pads: each input goes to the core as it comes, from any thread */
/* Player n's (0-3) controller. */
void nc_session_set_pad(unsigned player, const NcPadState *s);
/* The on-screen controller's, added to player 1's. */
void nc_session_set_overlay(const NcPadState *s);
/* "padinput=sdl": the entry point reads the pads itself (nc_pad_set), and
 * the two above only store. */
bool nc_session_sdl_pads(void);
void nc_session_get_overlay(NcPadState *s);

/* ---- savestates */
/* The running game saved to path, on the caller's thread (a frame and the
 * write). NULL: saved; else why not. */
const char *nc_session_save(const char *path);
/* They work for the running game: push-buffer mode only. */
bool nc_session_states_available(void);
/* Fast forward (nc_dev_nv2a_fast), on or off: whether it is on now. It works
 * in push-buffer mode only, as savestates; off it stays elsewhere. */
bool nc_session_fast_forward(bool on);
bool nc_session_fast(void);
/* debug: a new value of debug.hakux.state ("save:<slot>", "load:<slot>"), to
 * act on as the menu would (scripted runs); the value found at the first
 * call, "none" and "" do nothing. false: none. */
bool nc_session_take_state_request(char *v, size_t n);

#endif
