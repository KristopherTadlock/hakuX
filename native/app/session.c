/*
 * hakuX native core, app front end — one run of a game (session.h).
 *
 *   argv[1]  the disc image: a path, or "fd:<n>" for a descriptor already
 *            open, or "none"
 *   argv[2]  the hard disk folder (Partition0-5 and the raw sector files)
 *   argv[3+] options: the core's (native/core/options.h: "uncap",
 *            "loadstate=", "scale=", "video=", "asyncpipe=", "mods=", ...),
 *            and the window's: "aspect=auto|4:3|16:9|stretch" the picture's
 *            shape, "fxaa=0|1" FXAA over each frame and
 *            "upscale=bilinear|sgsr" how a frame smaller than its place on
 *            screen is scaled up; "padinput=sdl" the legacy input (the first
 *            SDL gamepad as player 1); "vkdriver=" the custom Vulkan driver
 *            (vkdriver.c)
 *
 * The core boots and runs on its own thread (FEX keeps per-thread state, so
 * boot and run share it).
 */
#include "native/app/app.h"
#include "native/app/session.h"
#include "native/core/core.h"
#include "native/core/mods.h"
#include "native/core/options.h"
#include "native/dev/dev.h"
#include "native/kernel/kernel.h"
#include "native/state/save.h"
#include "native/hle/hle_native.h"
#include "hw/xbox/hle/prop.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* native/dev/apu/out.c: the output stream paused with the emulation */
void nc_audio_set_paused(bool on);
/* hw/xbox/hle/pb/pbmode.h: the title runs in push-buffer mode */
bool hle_pb_active(void);
/* native/hle: why the game can't run here, or NULL */
const char *nc_hle_fatal(void);

static NcCore g_core;
static int g_disc_fd = -1;
static int g_state;             /* NC_SESSION_* */

/* The on-screen controller's state (nc_session_set_overlay). */
static pthread_mutex_t g_overlay_lock = PTHREAD_MUTEX_INITIALIZER;
static NcPadState g_overlay;

/* The physical controllers' states, by player (the front end's
 * controller router: each device's events through its mapping); the
 * overlay adds to player 1's. "padinput=sdl" (the app's legacy input): the
 * entry point reads the first SDL gamepad into player 1 instead. */
static NcPadState g_phys[4];
static bool g_sdl_pads;

/* The overlay o over the controller state s: buttons and analog buttons
 * either, each stick the one pushed furthest. */
static void merge_pad(NcPadState *s, const NcPadState *o)
{
    s->buttons |= o->buttons;
    for (unsigned i = 0; i < 8; i++) {
        if (o->analog[i] > s->analog[i]) {
            s->analog[i] = o->analog[i];
        }
    }
    if (abs(o->lx) + abs(o->ly) > abs(s->lx) + abs(s->ly)) {
        s->lx = o->lx;
        s->ly = o->ly;
    }
    if (abs(o->rx) + abs(o->ry) > abs(s->rx) + abs(s->ry)) {
        s->rx = o->rx;
        s->ry = o->ry;
    }
}

/* Router input goes to the pad as it comes, not at the SDL loop's next pass
 * (a refresh later). Under g_overlay_lock: two setters publish in the order
 * they stored. */
static void publish_pad(unsigned player)
{
    NcPadState s = g_phys[player];
    if (player == 0) {
        merge_pad(&s, &g_overlay);
    }
    nc_pad_set(player, &s);
}

void nc_session_set_pad(unsigned player, const NcPadState *s)
{
    if (player >= 4) {
        return;
    }
    pthread_mutex_lock(&g_overlay_lock);
    g_phys[player] = *s;
    if (!g_sdl_pads) {
        publish_pad(player);
    }
    pthread_mutex_unlock(&g_overlay_lock);
}

void nc_session_set_overlay(const NcPadState *s)
{
    pthread_mutex_lock(&g_overlay_lock);
    g_overlay = *s;
    if (!g_sdl_pads) {
        publish_pad(0);
    }
    pthread_mutex_unlock(&g_overlay_lock);
}

void nc_session_get_overlay(NcPadState *s)
{
    pthread_mutex_lock(&g_overlay_lock);
    *s = g_overlay;
    pthread_mutex_unlock(&g_overlay_lock);
}

bool nc_session_sdl_pads(void)
{
    return g_sdl_pads;
}

int nc_session_state(void)
{
    return __atomic_load_n(&g_state, __ATOMIC_SEQ_CST);
}

static void set_state(int s)
{
    __atomic_store_n(&g_state, s, __ATOMIC_SEQ_CST);
}

bool nc_session_relaunch(void)
{
    return nc_session_state() == NC_SESSION_STOPPED && g_core.kernel.relaunch;
}

bool nc_session_quit(void)
{
    return nc_session_state() == NC_SESSION_STOPPED && g_core.kernel.quit;
}

void nc_session_set_paused(bool on)
{
    nc_kernel_set_paused(&g_core.kernel, on);
    nc_audio_set_paused(on);
}

const char *nc_session_save(const char *path)
{
    if (nc_session_state() != NC_SESSION_RUNNING) {
        return "the game isn't running";
    }
    return nc_state_save(path);
}

bool nc_session_states_available(void)
{
    return nc_session_state() == NC_SESSION_RUNNING && hle_pb_active();
}

static bool g_fast;

bool nc_session_fast(void)
{
    return g_fast;
}

bool nc_session_fast_forward(bool on)
{
    g_fast = on && nc_session_states_available();
    nc_dev_nv2a_fast(g_fast);
    nc_log("hakuX-app", "fast forward %s", g_fast ? "on" : "off");
    return g_fast;
}

bool nc_session_take_state_request(char *v, size_t n)
{
    static char last[PROP_VALUE_MAX];
    static bool primed;
    char now[PROP_VALUE_MAX] = "";
    hle_prop_get("debug.hakux.state", now);
    const bool first = !primed;
    primed = true;
    if (first || !strcmp(now, last)) {
        snprintf(last, sizeof(last), "%s", now);
        return false;
    }
    snprintf(last, sizeof(last), "%s", now);
    if (!now[0] || !strcmp(now, "none")) {
        return false;
    }
    nc_log("hakuX-app", "debug.hakux.state: %s", now);
    snprintf(v, n, "%s", now);
    return true;
}

/* SIGSEGV/SIGBUS: the core's own faults first (MMIO, dirty tracking, the
 * call-ret stack, a title's pager), anything else to whoever handled them
 * before (ART's handlers, then the crash reporter).
 *
 * The handler goes to the kernel directly (rt_sigaction), in front of ART's
 * signal chain, which would take every guest device-register access first
 * and add two sigprocmask calls to each (a tenth of the guest thread with
 * DirectSound at work). Faults that aren't the core's go to the handler the
 * kernel had, ART's chain, as the kernel would have called it. */
struct k_sigaction {
    void (*handler)(int, siginfo_t *, void *);
    unsigned long flags;
    void (*restorer)(void);
    uint64_t mask;
};
static struct k_sigaction g_old_segv, g_old_bus;

static void on_fault(int sig, siginfo_t *info, void *ctx)
{
    if (nc_core_fault(&g_core, sig, info, ctx)) {
        return;
    }
    struct k_sigaction *old = sig == SIGBUS ? &g_old_bus : &g_old_segv;
    void (*h)(int, siginfo_t *, void *) = old->handler;
    if (h == (void *)SIG_DFL || h == (void *)SIG_IGN) {
        struct k_sigaction dfl = {0};
        syscall(__NR_rt_sigaction, sig, &dfl, NULL, sizeof(uint64_t)); /* the fault repeats: default action */
        return;
    }
    if (old->flags & SA_SIGINFO) {
        h(sig, info, ctx);
    } else {
        ((void (*)(int))(void *)h)(sig);
    }
}

static void install_fault_handler(void)
{
    struct k_sigaction sa = {0};
    sa.handler = on_fault;
    sa.flags = SA_SIGINFO | SA_ONSTACK;
    syscall(__NR_rt_sigaction, SIGSEGV, &sa, &g_old_segv, sizeof(uint64_t));
    syscall(__NR_rt_sigaction, SIGBUS, &sa, &g_old_bus, sizeof(uint64_t));
}

static void *core_thread(void *arg)
{
    if (!nc_core_boot(&g_core, g_disc_fd)) {
        nc_log("hakuX-app", "core: boot failed");
        if (!nc_hle_fatal()) {
            nc_hle_set_fatal(NC_FATAL_BOOT, "The game stopped while starting.");
        }
        set_state(NC_SESSION_STOPPED);
        return NULL;
    }
    set_state(NC_SESSION_RUNNING);
    nc_core_run(&g_core);
    nc_log("hakuX-app", "core: stopped");
    set_state(NC_SESSION_STOPPED);
    return NULL;
}

static void make_hdd(const char *root)
{
    char p[512];
    mkdir(root, 0775);
    for (int i = 0; i <= 5; i++) {
        snprintf(p, sizeof(p), "%s/Partition%d", root, i);
        mkdir(p, 0775);
    }
}

bool nc_session_setup(int argc, char *argv[])
{
    if (argc < 3) {
        nc_log("hakuX-app", "usage: <disc path | fd:N> <hdd folder>");
        return false;
    }
    const char *disc = argv[1];
    /* "none": no disc (the dashboard, option dash) */
    g_disc_fd = !strcmp(disc, "none")       ? -1
                : !strncmp(disc, "fd:", 3) ? atoi(disc + 3)
                                           : open(disc, O_RDONLY | O_CLOEXEC);
    if (g_disc_fd < 0 && strcmp(disc, "none")) {
        /* the boot says so (NC_FATAL_BOOT), and the activity goes back */
        nc_log("hakuX-app", "can't open the disc %s", disc);
    }
    /* debug: debug.hakux.hdd=NAME runs on the hard disk <hdd>-NAME instead,
     * made empty the first time: a title's first boot (its cache partition
     * formatted and filled) without touching the usual disk. Unset or
     * "none": the usual one. */
    char hdd[512];
    snprintf(hdd, sizeof(hdd), "%s", argv[2]);
    {
        char name[PROP_VALUE_MAX] = "";
        if (hle_prop_get("debug.hakux.hdd", name) > 0 && strcmp(name, "none") && !strchr(name, '/') &&
            name[0] != '.') {
            snprintf(hdd, sizeof(hdd), "%s-%s", argv[2], name);
            nc_log("hakuX-app", "debug.hakux.hdd: the hard disk is %s", hdd);
        }
    }
    make_hdd(hdd);
    nc_io_set_hdd_root(hdd);
    setenv("HAKUX_HLE_MODE", "replace", 0);
    /* The HLE GPU's shader and pipeline caches beside the hard disk, in the
     * app's own storage: the default (/data/local/tmp, xboxrun's) is the
     * shell's, where the app can't keep its SPIR-V cache, and every run
     * compiled every shader again (half-second hitches in new places). */
    {
        char base[512];
        snprintf(base, sizeof(base), "%s/../hle", argv[2]);
        setenv("HAKUX_NATIVE_BASE", base, 1);
    }
    /* debug: debug.hakux.env="NAME=value;NAME=value" sets the runner's
     * environment switches (NC_TRACE_*, HAKUX_HLE_*) for the next game, and
     * debug.hakux.env2 more of them (a property holds 91 characters) */
    for (unsigned p = 0; p < 2; p++) {
        char env[PROP_VALUE_MAX] = "";
        if (hle_prop_get(p ? "debug.hakux.env2" : "debug.hakux.env", env) > 0) {
            for (char *save = NULL, *t = strtok_r(env, ";", &save); t; t = strtok_r(NULL, ";", &save)) {
                char *eq = strchr(t, '=');
                if (eq && eq != t) {
                    *eq = 0;
                    setenv(t, eq + 1, 1);
                    nc_log("hakuX-app", "debug.hakux.env: %s=%s", t, eq + 1);
                }
            }
        }
    }
    NcOptions opt;
    nc_options_init(&opt);
    for (int i = 3; i < argc; i++) {
        if (nc_option(&opt, argv[i])) {
            continue;                           /* the core's (native/core/options.h) */
        }
        if (!strcmp(argv[i], "padinput=sdl")) {
            g_sdl_pads = true;
        }
        if (!strncmp(argv[i], "aspect=", 7)) {
            const char *a = argv[i] + 7;
            nc_present_set_aspect(!strcmp(a, "4:3")       ? NC_ASPECT_4_3
                                  : !strcmp(a, "16:9")    ? NC_ASPECT_16_9
                                  : !strcmp(a, "stretch") ? NC_ASPECT_STRETCH
                                                          : NC_ASPECT_AUTO);
            nc_log("hakuX-app", "aspect ratio %s", a);
        }
        if (!strncmp(argv[i], "fxaa=", 5)) {
            nc_present_set_fxaa(atoi(argv[i] + 5) != 0);
        }
        if (!strncmp(argv[i], "upscale=", 8)) {
            nc_present_set_upscale(!strcmp(argv[i] + 8, "sgsr") ? NC_UPSCALE_SGSR : NC_UPSCALE_BILINEAR);
        }
        /* vkdriver=<driver dir>|<library>|<hook library dir>: the custom
         * Vulkan driver chosen in the settings (Turnip), via adrenotools. */
        if (!strncmp(argv[i], "vkdriver=", 9)) {
            nc_vk_driver_load(argv[i] + 9);
        }
    }
    nc_options_apply(&opt);
    nc_present_set_widescreen(opt.video >= 0 && (opt.video & NC_VIDEO_WIDESCREEN));
    nc_log("hakuX-app", "native core: disc %s, hdd %s%s", disc, argv[2], opt.uncap ? ", frame rate uncapped" : "");
    return true;
}

bool nc_session_start(void)
{
    if (!nc_present_init()) {
        return false;
    }
    nc_vsync_start();

    install_fault_handler();
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 16u << 20);
    pthread_t core;
    pthread_create(&core, &attr, core_thread, NULL);
    pthread_attr_destroy(&attr);
    return true;
}
