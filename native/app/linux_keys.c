/*
 * hakuX native core, Linux's program — keyboards, for the in-game menu
 * (linux_keys.h), from evdev.
 */
#include "native/app/linux_keys.h"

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

static bool has(const unsigned char *bits, unsigned code)
{
    return bits[code / 8] >> (code % 8) & 1;
}

static void open_one(const char *name)
{
    if (strncmp(name, "event", 5) || strlen(name) >= sizeof(g_kb[0].name) || g_n == KEYBOARDS) {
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
    unsigned char bits[KEY_MAX / 8 + 1] = { 0 };
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0 ||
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

void nc_keys_read(void (*key)(UiKey k))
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
