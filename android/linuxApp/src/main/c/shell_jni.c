/*
 * hakuX for Linux — libhakuxshell.so: the app's window, its input and its
 * waiting, on SDL2 (Sdl.kt has the Java side). From Joey64's shell_jni.c and
 * evdev_input.c (GPL-3.0-or-later).
 *
 * SDL2 is the system's: Thimsy's has the plane hook linked in (the Quick Menu
 * over the app), turns the picture for a portrait panel, also for OpenGL ES,
 * and shows Nano's keyboard for a text field. OpenGL ES itself is used by Skia
 * alone; there is no GL call here.
 *
 * All of it is called on the shell's thread, wake() excepted.
 */
#define _GNU_SOURCE
#include <SDL.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <jni.h>
#include <linux/input.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define FN(name) Java_com_rfandango_haku_1x_linux_shell_Sdl_##name
#define INPUT_DIR "/dev/input"
#define NODES 256               /* /dev/input/event0.. */
#define HOTPLUG_MS 3500         /* SDL finds a new device within this (by udev, or its own search) */

/* The events' kinds, as ShellEvent has them. */
enum { OUT_QUIT = 1, OUT_SIZE, OUT_BUTTON, OUT_AXIS, OUT_PAD, OUT_KEY, OUT_TEXT, OUT_FINGER, OUT_REDRAW };

static SDL_Window *g_window;
static SDL_GLContext g_context;
static bool g_typing;                   /* a text field has the input */

static int g_epoll = -1, g_wake = -1, g_inotify = -1;
static int g_nodes[NODES];
static int64_t g_hotplug_until;

static int (*g_hook_rotation)(void);    /* the plane hook's: a turn changed while the app runs */
static bool g_sdl_turns;                /* Thimsy's SDL turns the picture itself */
static int g_turn;                      /* the picture's turn on the panel, counter-clockwise */
static int g_touch_wide = -1;           /* the touchscreen's own axes: wider than high; -1: none */

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static jlong fail(JNIEnv *env, const char *what)
{
    char msg[512];
    snprintf(msg, sizeof(msg), "%s: %s", what, SDL_GetError());
    jclass c = (*env)->FindClass(env, "java/lang/IllegalStateException");
    if (c) {
        (*env)->ThrowNew(env, c, msg);
    }
    return 0;
}

/* ---- the libraries Skia's asks for ---- */

static void *load_stub(const char *dir, const char *name)
{
    char path[4096];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        fprintf(stderr, "hakux: %s\n", dlerror());
    }
    return h;
}

/*
 * Before Skia's library is loaded: a library it needs is then found by its
 * name among those loaded already. libGL's stand-in always, as a real one
 * would look for an X server's context; X11's and fontconfig's where the
 * system has none.
 */
JNIEXPORT void JNICALL FN(loadStubs)(JNIEnv *env, jobject thiz, jstring dir)
{
    const char *d = (*env)->GetStringUTFChars(env, dir, NULL);
    if (!d) {
        return;
    }
    load_stub(d, "libGL.so.1");
    if (!dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL)) {
        load_stub(d, "libX11.so.6");
    }
    if (!dlopen("libfontconfig.so.1", RTLD_LAZY | RTLD_LOCAL)) {
        load_stub(d, "libfontconfig.so.1");
    }
    (*env)->ReleaseStringUTFChars(env, dir, d);
}

/* ---- waiting without polling ---- */

/*
 * SDL's own wait on KMSDRM looks for input a thousand times a second. So the
 * wait is on the devices themselves, opened here a second time (the kernel
 * gives every reader all events, and none is grabbed): when one has something,
 * SDL reads its own copy. Motion sensors are left out, as they never rest.
 */
static void node_open(const char *name)
{
    int n;
    char path[64], end;
    if (sscanf(name, "event%d%c", &n, &end) != 1 || n < 0 || n >= NODES || g_nodes[n] >= 0) {
        return;
    }
    snprintf(path, sizeof(path), INPUT_DIR "/event%d", n);
    const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return;                         /* its rights come a moment later: IN_ATTRIB */
    }
    unsigned char props[INPUT_PROP_CNT / 8 + 1] = {0};
    ioctl(fd, EVIOCGPROP(sizeof(props)), props);
    if (props[INPUT_PROP_ACCELEROMETER / 8] & (1 << (INPUT_PROP_ACCELEROMETER % 8))) {
        close(fd);
        return;
    }
    struct epoll_event ev = { .events = EPOLLIN, .data.fd = fd };
    epoll_ctl(g_epoll, EPOLL_CTL_ADD, fd, &ev);
    g_nodes[n] = fd;
}

static void node_close(int fd)
{
    for (int i = 0; i < NODES; i++) {
        if (g_nodes[i] == fd) {
            g_nodes[i] = -1;
        }
    }
    close(fd);
}

static void wait_open(void)
{
    for (int i = 0; i < NODES; i++) {
        g_nodes[i] = -1;
    }
    g_epoll = epoll_create1(EPOLL_CLOEXEC);
    g_wake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    g_inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    struct epoll_event ev = { .events = EPOLLIN, .data.fd = g_wake };
    epoll_ctl(g_epoll, EPOLL_CTL_ADD, g_wake, &ev);
    if (g_inotify >= 0) {
        inotify_add_watch(g_inotify, INPUT_DIR, IN_CREATE | IN_ATTRIB | IN_DELETE);
        ev.data.fd = g_inotify;
        epoll_ctl(g_epoll, EPOLL_CTL_ADD, g_inotify, &ev);
    }
    DIR *d = opendir(INPUT_DIR);
    for (struct dirent *e; d && (e = readdir(d));) {
        node_open(e->d_name);
    }
    if (d) {
        closedir(d);
    }
}

static void read_hotplug(void)
{
    char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
    ssize_t n;
    while ((n = read(g_inotify, buf, sizeof(buf))) > 0) {
        for (char *p = buf; p < buf + n;) {
            const struct inotify_event *e = (const struct inotify_event *)p;
            if (e->len && !(e->mask & IN_DELETE)) {
                node_open(e->name);
            }
            p += sizeof(*e) + e->len;
        }
    }
    g_hotplug_until = now_ms() + HOTPLUG_MS;
}

/* Waits for input, wake() or timeout ms (-1: for ever); true: wake() was called. */
static bool wait_input(int timeout)
{
    struct epoll_event ev[16];
    bool woken = false;
    const int n = epoll_wait(g_epoll, ev, 16, timeout);
    for (int i = 0; i < n; i++) {
        const int fd = ev[i].data.fd;
        if (fd == g_wake) {
            uint64_t v;
            woken = read(g_wake, &v, sizeof(v)) == sizeof(v);
        } else if (fd == g_inotify) {
            read_hotplug();
        } else {
            struct input_event in[64];
            ssize_t r;
            while ((r = read(fd, in, sizeof(in))) > 0) {}
            if (r == 0 || errno != EAGAIN) {
                node_close(fd);         /* unplugged */
            }
        }
    }
    return woken;
}

/* ---- the window ---- */

/* The turn the panel needs, from the environment; -1: it names none. */
static int env_turn(const char *name)
{
    const char *v = getenv(name);
    return v && *v ? ((atoi(v) % 360 + 360) % 360) / 90 * 90 : -1;
}

/*
 * Who turns the picture on a portrait panel: Thimsy's SDL does, by
 * THIMSY_PANEL_ROTATION and by the hook when the user turns it (the window it
 * gives is the turned one). With another SDL the app draws turned.
 * HAKUX_ROTATION: the app turns by that much, on top of whatever SDL does.
 */
static void find_turn(void)
{
    void *hook = dlopen("libthimsy-plane.so", RTLD_NOW | RTLD_NOLOAD);
    const char *off = getenv("THIMSY_SDL_ROTATE");
    g_sdl_turns = hook && !(off && !strcmp(off, "0"));
    if (g_sdl_turns) {
        *(void **)&g_hook_rotation = dlsym(hook, "thimsy_plane_rotation");
    }
    const int panel = env_turn("THIMSY_PANEL_ROTATION"), own = env_turn("HAKUX_ROTATION");
    g_turn = own >= 0 ? own : panel >= 0 && !g_sdl_turns ? panel : 0;
}

JNIEXPORT void JNICALL FN(open)(JNIEnv *env, jobject thiz, jint width, jint height)
{
    /* SIGTERM is the program's, and SIGSEGV Java's own business */
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    /* buttons by position, on every maker's pad */
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fail(env, "no display");
        return;
    }
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "hakux: no gamepads: %s\n", SDL_GetError());
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);        /* Skia clips with it */
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    const Uint32 full = width > 0 && height > 0 ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP;
    g_window = SDL_CreateWindow("hakuX", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                full ? 640 : width, full ? 480 : height, SDL_WINDOW_OPENGL | full);
    if (!g_window) {
        fail(env, "no window");
        return;
    }
    g_context = SDL_GL_CreateContext(g_window);
    if (!g_context) {
        fail(env, "no OpenGL ES 3");
        return;
    }
    SDL_GL_SetSwapInterval(1);
    SDL_ShowCursor(SDL_DISABLE);
    SDL_StopTextInput();                /* on from the start, in SDL2 */
    find_turn();
    g_touch_wide = touch_wide();
    const char *driver = SDL_GetCurrentVideoDriver();
    if (driver && (!strcmp(driver, "KMSDRM") || !strcmp(driver, "kmsdrm") || !strcmp(driver, "offscreen"))) {
        wait_open();                    /* no window system: input is the devices' alone */
    }
}

JNIEXPORT void JNICALL FN(close)(JNIEnv *env, jobject thiz)
{
    if (g_context) {
        SDL_GL_DeleteContext(g_context);
        g_context = NULL;
    }
    if (g_window) {
        SDL_DestroyWindow(g_window);
        g_window = NULL;
    }
    SDL_Quit();                         /* the display as it was, for the game */
    for (int i = 0; g_epoll >= 0 && i < NODES; i++) {
        if (g_nodes[i] >= 0) {
            close(g_nodes[i]);
        }
    }
}

JNIEXPORT jstring JNICALL FN(driver)(JNIEnv *env, jobject thiz)
{
    const char *d = SDL_GetCurrentVideoDriver();
    return (*env)->NewStringUTF(env, d ? d : "");
}

/* The window's pixels, the refresh rate (0: not known), and the app's own turn. */
JNIEXPORT jintArray JNICALL FN(screen)(JNIEnv *env, jobject thiz)
{
    int w = 0, h = 0;
    SDL_DisplayMode mode = {0};
    SDL_GL_GetDrawableSize(g_window, &w, &h);
    SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(g_window), &mode);
    const jint v[4] = { w, h, mode.refresh_rate, g_turn };
    jintArray a = (*env)->NewIntArray(env, 4);
    if (a) {
        (*env)->SetIntArrayRegion(env, a, 0, 4, v);
    }
    return a;
}

JNIEXPORT void JNICALL FN(swap)(JNIEnv *env, jobject thiz)
{
    SDL_GL_SwapWindow(g_window);
}

/* A text field has the input (Nano's keyboard, under Thimsy), or no longer. */
JNIEXPORT void JNICALL FN(setTyping)(JNIEnv *env, jobject thiz, jboolean on)
{
    g_typing = on;
    if (on) {
        SDL_StartTextInput();
    } else {
        SDL_StopTextInput();
    }
}

/* ---- the gamepads ---- */

/* The /dev/input node of the pad with SDL's id, "" for one without; null: it went. */
JNIEXPORT jstring JNICALL FN(padNode)(JNIEnv *env, jobject thiz, jint id)
{
    SDL_GameController *p = SDL_GameControllerFromInstanceID(id);
    const char *path = p ? SDL_GameControllerPath(p) : NULL;
    return p ? (*env)->NewStringUTF(env, path ? path : "") : NULL;
}

/* A pad that isn't there, for scripted runs (Script.kt): its button down or up. */
JNIEXPORT jboolean JNICALL FN(scriptButton)(JNIEnv *env, jobject thiz, jint button, jboolean down)
{
    static SDL_Joystick *pad;
    if (!pad) {
        const int i = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                                SDL_CONTROLLER_BUTTON_MAX, 0);
        pad = i < 0 ? NULL : SDL_JoystickOpen(i);
    }
    return pad && SDL_JoystickSetVirtualButton(pad, button, down ? 1 : 0) == 0;
}

/* ---- events ---- */

typedef struct Out {
    int32_t *v;
    int n, max;
} Out;

static void put(Out *o, int kind, int a, int b, int c)
{
    if (o->n < o->max) {
        int32_t *r = o->v + 4 * o->n++;
        r[0] = kind;
        r[1] = a;
        r[2] = b;
        r[3] = c;
    }
}

static void put_text(Out *o, const char *s)
{
    while (*s) {
        const unsigned char c = (unsigned char)*s++;
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        int32_t code = more ? c & (0x3F >> more) : c;
        while (more-- && (*s & 0xC0) == 0x80) {
            code = code << 6 | (*s++ & 0x3F);
        }
        put(o, OUT_TEXT, code, 0, 0);
    }
}

/* A touchscreen may report the picture's own axes (Thimsy's kernels do,
 * CU-APPS-TURN-3) or the panel's: its long side says which. */
static int touch_wide(void)
{
    for (int i = 0; i < 32; i++) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/input/event%d", i);
        const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        unsigned char prop[INPUT_PROP_MAX / 8 + 1] = { 0 };
        struct input_absinfo x, y;
        const int screen = ioctl(fd, EVIOCGPROP(sizeof(prop)), prop) >= 0 &&
                           (prop[INPUT_PROP_DIRECT / 8] >> (INPUT_PROP_DIRECT % 8) & 1) &&
                           ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &x) >= 0 &&
                           ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &y) >= 0 && x.maximum > x.minimum &&
                           y.maximum > y.minimum;
        close(fd);
        if (screen) {
            return x.maximum - x.minimum > y.maximum - y.minimum;
        }
    }
    return -1;
}

/* A finger's place on the picture (16 bits each), from its place on the screen. */
static void put_finger(Out *o, const SDL_TouchFingerEvent *f, int action)
{
    int turn = g_turn;
    if (g_sdl_turns) {
        const int live = g_hook_rotation ? g_hook_rotation() : -1;
        const int panel = live >= 0 ? live : env_turn("THIMSY_PANEL_ROTATION");
        turn = (turn + (panel > 0 ? panel : 0)) % 360;
    }
    if (turn % 180) {                   /* a quarter turn: not if the touchscreen already matches */
        int w = 0, h = 0;
        SDL_GetWindowSize(g_window, &w, &h);
        const int picture_wide = (w > h) != (g_turn % 180 != 0);
        if (g_touch_wide == picture_wide) {
            const int own = env_turn("HAKUX_ROTATION");
            turn = own > 0 ? own : 0;
        }
    }
    const float x = SDL_clamp(f->x, 0.f, 1.f), y = SDL_clamp(f->y, 0.f, 1.f);
    const float px = turn == 90 ? 1 - y : turn == 180 ? 1 - x : turn == 270 ? y : x;
    const float py = turn == 90 ? x : turn == 180 ? 1 - y : turn == 270 ? 1 - x : y;
    put(o, OUT_FINGER, (int)f->fingerId, action, (int)(px * 65535) << 16 | (int)(py * 65535));
}

static void put_event(Out *o, const SDL_Event *e)
{
    switch (e->type) {
    case SDL_QUIT:
        put(o, OUT_QUIT, 0, 0, 0);
        break;
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
            put(o, OUT_SIZE, 0, 0, 0);
        } else if (e->window.event == SDL_WINDOWEVENT_EXPOSED) {
            put(o, OUT_REDRAW, 0, 0, 0);
        }
        break;
    case SDL_CONTROLLERDEVICEADDED: {
        SDL_GameController *p = SDL_GameControllerOpen(e->cdevice.which);
        if (p) {
            put(o, OUT_PAD, SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p)), 0, 1);
        }
        break;
    }
    case SDL_CONTROLLERDEVICEREMOVED: {
        SDL_GameController *p = SDL_GameControllerFromInstanceID(e->cdevice.which);
        if (p) {
            SDL_GameControllerClose(p);
        }
        put(o, OUT_PAD, e->cdevice.which, 0, 0);
        break;
    }
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
        put(o, OUT_BUTTON, e->cbutton.which, e->cbutton.button, e->cbutton.state == SDL_PRESSED);
        break;
    case SDL_CONTROLLERAXISMOTION:
        put(o, OUT_AXIS, e->caxis.which, e->caxis.axis, e->caxis.value);
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        put(o, OUT_KEY, e->key.keysym.sym, e->key.keysym.mod, e->key.state == SDL_PRESSED);
        break;
    case SDL_TEXTINPUT:
        put_text(o, e->text.text);
        break;
    case SDL_FINGERDOWN:
        put_finger(o, &e->tfinger, 0);
        break;
    case SDL_FINGERMOTION:
        put_finger(o, &e->tfinger, 1);
        break;
    case SDL_FINGERUP:
        put_finger(o, &e->tfinger, 2);
        break;
    default:
        break;
    }
}

static void poll_events(Out *o)
{
    SDL_Event e;
    /* room for one event's most records (a text's 32 bytes) */
    while (o->n + SDL_TEXTINPUTEVENT_TEXT_SIZE < o->max && SDL_PollEvent(&e)) {
        put_event(o, &e);
    }
}

/* Waits up to timeout ms (-1: until something is there) and writes the events
 * into the direct buffer out, four ints each; how many. Also back, with none,
 * after wake(). */
JNIEXPORT jint JNICALL FN(waitEvents)(JNIEnv *env, jobject thiz, jint timeout, jobject out)
{
    static int turned = -2;             /* the hook's rotation as last seen */
    Out o = { (*env)->GetDirectBufferAddress(env, out), 0, (int)((*env)->GetDirectBufferCapacity(env, out) / 16) };
    if (!o.v) {
        return 0;
    }
    if (g_epoll < 0) {                  /* a window system's window: its events come through SDL */
        SDL_Event e;
        if (timeout < 0 ? SDL_WaitEvent(&e) : SDL_WaitEventTimeout(&e, timeout)) {
            put_event(&o, &e);
            poll_events(&o);
        }
        return o.n;
    }
    const int64_t end = now_ms() + timeout;
    for (;;) {
        poll_events(&o);
        if (g_hook_rotation) {          /* SDL turns the window at its next swap: there must be one */
            const int r = g_hook_rotation();
            if (turned != -2 && r != turned) {
                put(&o, OUT_REDRAW, 0, 0, 0);
            }
            turned = r;
        }
        const int64_t now = now_ms();
        if (o.n || (timeout >= 0 && now >= end)) {
            return o.n;
        }
        /* what doesn't come from a device is looked for now and then, while it can come */
        int slice = g_typing || now < g_hotplug_until ? 50 : g_hook_rotation ? 500 : -1;
        if (timeout >= 0 && (slice < 0 || end - now < slice)) {
            slice = (int)(end - now);
        }
        if (wait_input(slice)) {
            poll_events(&o);
            return o.n;
        }
    }
}

/* From any thread: waitEvents returns. */
JNIEXPORT void JNICALL FN(wake)(JNIEnv *env, jobject thiz)
{
    if (g_wake >= 0) {
        const uint64_t one = 1;
        (void)!write(g_wake, &one, sizeof(one));
    } else {
        SDL_Event e = { .type = SDL_USEREVENT };
        SDL_PushEvent(&e);
    }
}
