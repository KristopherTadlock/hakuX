/*
 * hakuX native core, app front end — Linux's: the hakux-game program, one game a
 * run, started by the session or the hakuX app with session.c's arguments:
 *
 *   hakux-game <disc path | none> <hdd folder> [option...] [ui=<file>]
 *
 * (docs/linux/design/01-run-contract.md). The threads: this one reads the
 * gamepads (SDL3), has the in-game menu (linux_ui.c) and watches the run;
 * another presents on the display (hw/xbox/hle/vk/wsi_kms.c); the core has
 * its own (session.c). Under Thimsy, the plane hook is preloaded: while the
 * Quick Menu holds the game, the emulation and its sound pause, as Android's
 * activity does behind a menu.
 *
 * SIGTERM ends the run. A title's reboot into another of its XBEs executes
 * the program again in this process, its last image left on screen; so does
 * a savestate's load.
 *
 * Exit status: 0 the run ended (SIGTERM, the menu's Exit, or the title left),
 * 1 it could not start or go on, which it says on screen, and as "fatal
 * <kind> <why>" on stdout (native/hle/hle_native.h NC_FATAL_*).
 */
#include "native/app/app.h"
#include "native/app/linux_app.h"
#include "native/app/linux_keys.h"
#include "native/app/linux_pads.h"
#include "native/app/linux_ui.h"
#include "native/app/session.h"
#include "native/hle/hle_native.h"
#include "hw/xbox/hle/vk/wsi_kms.h"

#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define INPUT_MS 4              /* the gamepads are read this often */

static struct HleWindow *g_win;
static volatile sig_atomic_t g_term;
/* the presenter: asked to stop, stopped */
static bool g_stop, g_stopped;

struct HleWindow *nc_linux_window(void)
{
    return g_win;
}

static void on_term(int sig)
{
    g_term = 1;
}

/* ---- the display ---- */

static void *present_thread(void *arg)
{
    if (!nc_session_start()) {
        nc_hle_set_fatal(NC_FATAL_BOOT, "The display can't be used.");
    } else {
        while (!__atomic_load_n(&g_stop, __ATOMIC_ACQUIRE)) {
            if (!nc_present_frame(g_win)) {
                SDL_Delay(8);           /* nothing to wait for the panel on */
            }
        }
    }
    __atomic_store_n(&g_stopped, true, __ATOMIC_RELEASE);
    return NULL;
}

/* No more frames: the presenter stopped, or held by the Quick Menu's gate
 * (then false: the program ends around it). */
static bool stop_presenting(void)
{
    __atomic_store_n(&g_stop, true, __ATOMIC_RELEASE);
    for (unsigned i = 0; i < 125; i++) {
        if (__atomic_load_n(&g_stopped, __ATOMIC_ACQUIRE)) {
            return true;
        }
        SDL_Delay(4);
    }
    return false;
}

/* ---- the emulation's pause: the in-game menu, or Nano's Quick Menu
 * (libthimsy-plane, thimsy/plane.h: the gate, on the hook's thread) ---- */

enum { HOLD_MENU = 1, HOLD_GATE = 2 };

static void hold(unsigned who, bool on)
{
    static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
    static unsigned s_held;
    pthread_mutex_lock(&s_lock);
    const unsigned was = s_held;
    s_held = on ? s_held | who : s_held & ~who;
    if (!was != !s_held) {
        nc_session_set_paused(s_held != 0);
    }
    pthread_mutex_unlock(&s_lock);
}

static void on_menu(bool on)
{
    hold(HOLD_MENU, on);
}

static void on_gate(int held, void *user)
{
    hold(HOLD_GATE, held != 0);
}

static void watch_gate(void)
{
    void (*listen)(void (*)(int, void *), void *);
    *(void **)&listen = dlsym(RTLD_DEFAULT, "thimsy_plane_gate_listener");
    if (listen) {
        listen(on_gate, NULL);
    }
}

/* ---- the run ---- */

/* The program again, for the title's reboot into another XBE ("relaunch"),
 * a savestate ("loadstate=<path>") or the game from its start (NULL). */
static void again(int argc, char *argv[], char *how)
{
    char **args = calloc((size_t)argc + 2, sizeof(*args));
    int n = 0;
    for (int i = 0; args && i < argc; i++) {
        if (strncmp(argv[i], "loadstate=", 10) && strcmp(argv[i], "relaunch")) {
            args[n++] = argv[i];
        }
    }
    if (args) {
        args[n] = how;
        nc_log("hakuX-app", "starting the core again: %s", how ? how : "from the start");
        if (stop_presenting()) {
            hle_kms_hand_over(g_win);
        }
        execv("/proc/self/exe", args);
    }
    nc_hle_set_fatal(NC_FATAL_BOOT, "The game could not start its next part.");
}

static void read_input(void)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        nc_pads_event(&ev);
    }
    nc_keys_read(nc_ui_key, nc_ui_touch);
    nc_pads_read(nc_ui_open(), nc_ui_key);
}

static void nap(void)
{
    const struct timespec ts = { 0, INPUT_MS * 1000000 };
    nanosleep(&ts, NULL);
}

/* While the reason a game can't go on is on screen. */
static bool fatal_poll(void)
{
    read_input();
    nap();
    return !g_term;
}

/* The value of the option "name=" among the arguments, or NULL. */
static const char *option(int argc, char *argv[], const char *name)
{
    for (int i = 3; i < argc; i++) {
        if (!strncmp(argv[i], name, strlen(name))) {
            return argv[i] + strlen(name);
        }
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    struct sigaction sa = {0};
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigset_t open_set;                  /* a blocked mask outlives an exec */
    sigemptyset(&open_set);
    sigprocmask(SIG_SETMASK, &open_set, NULL);

    if (!nc_session_setup(argc, argv)) {
        return 1;
    }
    /* no window: the display is wsi_kms.c's, and SDL reads the pads without one */
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        nc_log("hakuX-app", "SDL_Init: %s", SDL_GetError());    /* no pads; the game runs */
    }
    /* here, on SDL's main thread; without a device, out.c tries again itself */
    SDL_InitSubSystem(SDL_INIT_AUDIO);
    nc_keys_start();

    pthread_t t;
    g_win = hle_kms_open();
    nc_ui_start(g_win, option(argc, argv, "ui="), argv[2], option(argc, argv, "loadstate="), on_menu);
    nc_pads_start(nc_ui_run());         /* plugged in from the boot on */
    if (!g_win) {
        nc_hle_set_fatal(NC_FATAL_BOOT, "No display to show the game on.");
    } else if (pthread_create(&t, NULL, present_thread, NULL) != 0) {
        nc_hle_set_fatal(NC_FATAL_BOOT, "The game could not start.");
    } else {
        pthread_detach(t);
        watch_gate();
    }

    int status = 0;
    for (;;) {
        read_input();
        nc_ui_tick();
        if (g_term) {
            nc_log("hakuX-app", "asked to end");
            break;
        }
        const char *why = nc_hle_fatal();
        if (why) {
            printf("fatal %d %s\n", nc_hle_fatal_kind(), why);
            fflush(stdout);
            stop_presenting();
            nc_ui_fatal(nc_hle_fatal_kind(), why, fatal_poll);
            status = 1;
            break;
        }
        if (nc_session_relaunch()) {
            again(argc, argv, "relaunch"); /* back only when it failed: said above */
            continue;
        }
        if (nc_session_quit()) {
            nc_log("hakuX-app", "the title left: closing the game");
            break;
        }
        const NcUiWant want = nc_ui_wants();
        if (want == NC_UI_EXIT) {
            nc_log("hakuX-app", "menu: exit");
            break;
        }
        if (want != NC_UI_NOTHING) {
            char state[640];
            snprintf(state, sizeof(state), "loadstate=%s", nc_ui_state());
            again(argc, argv, want == NC_UI_LOAD ? state : NULL);
            continue;
        }
        nap();
    }
    nc_pads_stop();
    stop_presenting();
    nc_log("hakuX-app", "native core: leaving");
    _exit(status); /* the core thread has no stop yet; the process ends with it */
}
