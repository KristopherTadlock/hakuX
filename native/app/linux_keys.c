/*
 * hakuX native core, Linux's program — keyboards, for the in-game menu
 * (linux_keys.h), from evdev.
 */
#include "native/app/linux_keys.h"
#include "native/app/touch_pad.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define DIR_INPUT "/dev/input"
#define KEYBOARDS 16

static struct {
    int fd;
    char name[32];
} g_kb[KEYBOARDS];
static int g_n, g_watch = -1;

#define SCREENS 2

static struct {
    int fd;
    char name[32];
    struct input_absinfo ax, ay;
    int slot;
    struct {
        int x, y;
        bool down, was;         /* as the last report said, and the one before */
    } f[TP_FINGERS];
} g_ts[SCREENS];
static int g_nts;

static bool has(const unsigned char *bits, unsigned code)
{
    return bits[code / 8] >> (code % 8) & 1;
}

/* fd is a touchscreen: kept. */
static bool open_screen(int fd, const char *name)
{
    unsigned char prop[INPUT_PROP_MAX / 8 + 1] = { 0 }, abs[ABS_MAX / 8 + 1] = { 0 };
    for (int i = 0; i < g_nts; i++) {
        if (!strcmp(g_ts[i].name, name)) {
            return false;
        }
    }
    if (g_nts == SCREENS || ioctl(fd, EVIOCGPROP(sizeof(prop)), prop) < 0 || !has(prop, INPUT_PROP_DIRECT) ||
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs) < 0 || !has(abs, ABS_MT_POSITION_X) ||
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &g_ts[g_nts].ax) < 0 ||
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &g_ts[g_nts].ay) < 0 ||
        g_ts[g_nts].ax.maximum <= g_ts[g_nts].ax.minimum || g_ts[g_nts].ay.maximum <= g_ts[g_nts].ay.minimum) {
        return false;
    }
    g_ts[g_nts].fd = fd;
    strcpy(g_ts[g_nts].name, name);
    g_ts[g_nts].slot = 0;
    memset(g_ts[g_nts].f, 0, sizeof(g_ts[g_nts].f));
    g_nts++;
    return true;
}

static void open_one(const char *name)
{
    if (strncmp(name, "event", 5) || strlen(name) >= sizeof(g_kb[0].name)) {
        return;
    }
    for (int i = 0; i < g_n; i++) {
        if (!strcmp(g_kb[i].name, name)) {
            return;
        }
    }
    char path[64];
    snprintf(path, sizeof(path), DIR_INPUT "/%s", name);
    const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return;                         /* not ours to read (yet: its attributes' change comes) */
    }
    if (open_screen(fd, name)) {
        return;
    }
    unsigned char bits[KEY_MAX / 8 + 1] = { 0 };
    if (g_n == KEYBOARDS || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0 ||
        !(has(bits, KEY_ESC) || has(bits, KEY_BACK) || has(bits, KEY_MENU))) {
        close(fd);
        return;
    }
    g_kb[g_n].fd = fd;
    strcpy(g_kb[g_n++].name, name);
}

void nc_keys_start(void)
{
    g_watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (g_watch >= 0) {
        inotify_add_watch(g_watch, DIR_INPUT, IN_CREATE | IN_ATTRIB);
    }
    DIR *d = opendir(DIR_INPUT);
    for (struct dirent *e; d && (e = readdir(d));) {
        open_one(e->d_name);
    }
    if (d) {
        closedir(d);
    }
}

static int key_of(unsigned code)
{
    switch (code) {
    case KEY_ESC:
    case KEY_BACK:
    case KEY_MENU:
        return UI_MENU;
    case KEY_UP:
        return UI_UP;
    case KEY_DOWN:
        return UI_DOWN;
    case KEY_LEFT:
        return UI_LEFT;
    case KEY_RIGHT:
        return UI_RIGHT;
    case KEY_ENTER:
    case KEY_KPENTER:
    case KEY_SPACE:
        return UI_OK;
    case KEY_DELETE:
    case KEY_BACKSPACE:
        return UI_DELETE;
    default:
        return -1;
    }
}

/* The hotkeys, by the keys Thimsy sends every emulator (NativeCoreActivity's
 * on Android). */
static int hotkey_of(unsigned code)
{
    return code == KEY_F2 ? UI_SAVE : code == KEY_F4 ? UI_LOAD : code == KEY_F6 ? UI_FAST : -1;
}

bool nc_keys_touch_wide(void)
{
    return g_nts && g_ts[0].ax.maximum - g_ts[0].ax.minimum > g_ts[0].ay.maximum - g_ts[0].ay.minimum;
}

static float part(int v, const struct input_absinfo *a)
{
    const float f = (float)(v - a->minimum) / (float)(a->maximum - a->minimum);
    return f < 0 ? 0 : f > 1 ? 1 : f;
}

static void read_screens(void (*touch)(int finger, UiTouch t, float x, float y))
{
    for (int i = 0; i < g_nts; i++) {
        struct input_event ev[32];
        ssize_t n;
        while ((n = read(g_ts[i].fd, ev, sizeof(ev))) > 0) {
            for (size_t k = 0; k < (size_t)n / sizeof(ev[0]); k++) {
                const struct input_event *e = &ev[k];
                const int s = g_ts[i].slot;
                if (e->type == EV_ABS && e->code == ABS_MT_SLOT) {
                    g_ts[i].slot = e->value;
                } else if (e->type == EV_ABS && s >= 0 && s < TP_FINGERS) {
                    if (e->code == ABS_MT_TRACKING_ID) {
                        g_ts[i].f[s].down = e->value >= 0;
                    } else if (e->code == ABS_MT_POSITION_X) {
                        g_ts[i].f[s].x = e->value;
                    } else if (e->code == ABS_MT_POSITION_Y) {
                        g_ts[i].f[s].y = e->value;
                    }
                } else if (e->type == EV_SYN && e->code == SYN_REPORT) {
                    for (int f = 0; f < TP_FINGERS; f++) {
                        const bool down = g_ts[i].f[f].down, was = g_ts[i].f[f].was;
                        if (down || was) {
                            touch(f, !was ? UI_TOUCH_DOWN : down ? UI_TOUCH_MOVE : UI_TOUCH_UP,
                                  part(g_ts[i].f[f].x, &g_ts[i].ax), part(g_ts[i].f[f].y, &g_ts[i].ay));
                            g_ts[i].f[f].was = down;
                        }
                    }
                }
            }
        }
        if (n < 0 && errno == ENODEV) {
            close(g_ts[i].fd);
            g_ts[i--] = g_ts[--g_nts];
        }
    }
}

void nc_keys_read(void (*key)(UiKey k), void (*touch)(int finger, UiTouch t, float x, float y))
{
    _Alignas(struct inotify_event) char buf[2048];
    ssize_t n = g_watch >= 0 ? read(g_watch, buf, sizeof(buf)) : 0;
    for (const char *p = buf; n > 0 && p < buf + n;) {
        const struct inotify_event *e = (const void *)p;
        if (e->len) {
            open_one(e->name);
        }
        p += sizeof(*e) + e->len;
    }
    read_screens(touch);
    for (int i = 0; i < g_n; i++) {
        struct input_event ev[32];
        while ((n = read(g_kb[i].fd, ev, sizeof(ev))) > 0) {
            for (size_t k = 0; k < (size_t)n / sizeof(ev[0]); k++) {
                const int c = ev[k].type == EV_KEY && ev[k].value ? key_of(ev[k].code) : -1;
                if (c >= 0 && (ev[k].value == 1 || c <= UI_RIGHT)) {
                    key((UiKey)c);
                }
                const int h = ev[k].type == EV_KEY && ev[k].value == 0 ? hotkey_of(ev[k].code) : -1;
                if (h >= 0) {           /* let go */
                    key((UiKey)h);
                }
            }
        }
        if (n < 0 && errno == ENODEV) { /* unplugged */
            close(g_kb[i].fd);
            g_kb[i--] = g_kb[--g_n];
        }
    }
}
