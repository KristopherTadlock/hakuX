/*
 * hakuX native core, app front end — Linux's: the hakux-game program, one game a
 * run, started by the session or the hakuX app with session.c's arguments:
 *
 *   hakux-game <disc path | none> <hdd folder> [option...]
 *
 * The threads: this one reads the gamepads (SDL3) and watches the run;
 * another presents on the display (hw/xbox/hle/vk/wsi_kms.c); the core has
 * its own (session.c). Under Thimsy, the plane hook is preloaded: while the
 * Quick Menu holds the game, the emulation and its sound pause, as Android's
 * activity does behind a menu.
 *
 * SIGTERM ends the run. A title's reboot into another of its XBEs executes
 * the program again in this process, its last image left on screen.
 *
 * Exit status: 0 the run ended (SIGTERM, or the title left), 1 it could not
 * start or go on: the last line on stdout is "fatal <kind> <why>"
 * (native/hle/hle_native.h NC_FATAL_*).
 */
#include "native/app/app.h"
#include "native/app/linux_app.h"
#include "native/app/pad_sdl.h"
#include "native/app/pad_slots.h"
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
#define THIMSY_VENDOR 0x5448    /* thimsy-padd's pad for the built-in controls */
#define THIMSY_PAD 0x0001

static struct HleWindow *g_win;
static volatile sig_atomic_t g_term;
/* the presenter: asked to stop, stopped */
static bool g_stop, g_stopped;

static PadSlots g_slots;
static SDL_Gamepad *g_pads[PAD_SLOTS];
static uint16_t g_rumble[PAD_SLOTS][2];

struct HleWindow *nc_linux_window(void)
{
    return g_win;
}

static void on_term(int sig)
{
    g_term = 1;
}

/* ---- the gamepads ---- */

/* The number Thimsy gave the pad behind /dev/input/eventN, or 0. */
static unsigned thimsy_player(SDL_JoystickID id)
{
    const char *dev = SDL_GetGamepadPathForID(id);
    const char *name = dev ? strrchr(dev, '/') : NULL;
    char path[128], phys[128] = "";
    if (!name || snprintf(path, sizeof(path), "/sys/class/input%s/device/phys", name) >= (int)sizeof(path)) {
        return 0;
    }
    FILE *f = fopen(path, "re");
    if (f) {
        if (fgets(phys, sizeof(phys), f)) {
            phys[strcspn(phys, "\n")] = 0;
        }
        fclose(f);
    }
    return pad_phys_player(phys);
}

static void pad_added(SDL_JoystickID id)
{
    if (pad_slot_of(&g_slots, id) >= 0) {
        return;
    }
    SDL_Gamepad *p = SDL_OpenGamepad(id);
    if (!p) {
        nc_log("hakuX-app", "gamepad: %s", SDL_GetError());
        return;
    }
    const bool builtin = SDL_GetGamepadVendor(p) == THIMSY_VENDOR && SDL_GetGamepadProduct(p) == THIMSY_PAD;
    SDL_Gamepad *first = g_pads[0];
    int moved;
    const int slot = pad_slot_add(&g_slots, id, builtin, thimsy_player(id), &moved);
    if (slot < 0) {
        nc_log("hakuX-app", "gamepad: %s: four are playing already", SDL_GetGamepadName(p));
        SDL_CloseGamepad(p);
        return;
    }
    if (slot == 0 && first) {           /* the built-in one is player 1 */
        if (moved > 0) {
            g_pads[moved] = first;
        } else {
            SDL_CloseGamepad(first);
        }
    }
    g_pads[slot] = p;
    memset(g_rumble, 0, sizeof(g_rumble));
    nc_log("hakuX-app", "gamepad: %s is player %d", SDL_GetGamepadName(p), slot + 1);
    nc_dev_ohci_set_pads(pad_slots_mask(&g_slots));
}

static void pad_removed(SDL_JoystickID id)
{
    const int slot = pad_slot_remove(&g_slots, id);
    if (slot < 0) {
        return;
    }
    SDL_CloseGamepad(g_pads[slot]);
    g_pads[slot] = NULL;
    const NcPadState none = {0};
    nc_session_set_pad((unsigned)slot, &none);  /* nothing stays held */
    nc_log("hakuX-app", "gamepad: player %d's went", slot + 1);
    nc_dev_ohci_set_pads(pad_slots_mask(&g_slots));
}

static void read_pads(void)
{
    static NcPadState last[PAD_SLOTS];
    for (unsigned i = 0; i < PAD_SLOTS; i++) {
        if (!g_pads[i]) {
            memset(&last[i], 0, sizeof(last[i]));
            continue;
        }
        NcPadState s;
        memset(&s, 0, sizeof(s));               /* its padding compared too */
        nc_pad_read_sdl(g_pads[i], &s);
        if (memcmp(&s, &last[i], sizeof(s))) {
            last[i] = s;
            nc_session_set_pad(i, &s);
        }
        uint16_t l = 0, r = 0;
        if (nc_session_state() == NC_SESSION_RUNNING) {
            nc_pad_rumble(i, &l, &r);
        }
        if (l != g_rumble[i][0] || r != g_rumble[i][1]) {
            SDL_RumbleGamepad(g_pads[i], l, r, l || r ? 1000 : 0);
            g_rumble[i][0] = l;
            g_rumble[i][1] = r;
        }
    }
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

/* ---- the Quick Menu's hold (libthimsy-plane, thimsy/plane.h) ---- */

static void on_gate(int held, void *user)
{
    nc_session_set_paused(held != 0);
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

/* The title reboots into another XBE: the program again, with "relaunch"
 * for what it was started with (a savestate is not loaded twice). */
static void relaunch(int argc, char *argv[])
{
    char **args = calloc((size_t)argc + 2, sizeof(*args));
    int n = 0;
    for (int i = 0; args && i < argc; i++) {
        if (strncmp(argv[i], "loadstate=", 10) && strcmp(argv[i], "relaunch")) {
            args[n++] = argv[i];
        }
    }
    if (args) {
        args[n] = "relaunch";
        nc_log("hakuX-app", "the title launched another XBE: starting the core again");
        if (stop_presenting()) {
            hle_kms_hand_over(g_win);
        }
        execv("/proc/self/exe", args);
    }
    nc_hle_set_fatal(NC_FATAL_BOOT, "The game could not start its next part.");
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
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) {
        pad_added(ids[i]);              /* plugged in from the boot on */
    }
    SDL_free(ids);

    pthread_t t;
    g_win = hle_kms_open();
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
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
                pad_added(ev.gdevice.which);
            } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
                pad_removed(ev.gdevice.which);
            }
        }
        read_pads();
        if (g_term) {
            nc_log("hakuX-app", "asked to end");
            break;
        }
        const char *why = nc_hle_fatal();
        if (why) {
            printf("fatal %d %s\n", nc_hle_fatal_kind(), why);
            fflush(stdout);
            status = 1;
            break;
        }
        if (nc_session_relaunch()) {
            relaunch(argc, argv);       /* back only when it failed: said above */
            continue;
        }
        if (nc_session_quit()) {
            nc_log("hakuX-app", "the title left: closing the game");
            break;
        }
        const struct timespec ts = { 0, INPUT_MS * 1000000 };
        nanosleep(&ts, NULL);
    }
    for (unsigned i = 0; i < PAD_SLOTS; i++) {
        if (g_pads[i]) {
            SDL_RumbleGamepad(g_pads[i], 0, 0, 0);
        }
    }
    stop_presenting();
    nc_log("hakuX-app", "native core: leaving");
    _exit(status); /* the core thread has no stop yet; the process ends with it */
}
