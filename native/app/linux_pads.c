/*
 * hakuX native core, Linux's program — the gamepads (linux_pads.h).
 */
#include "native/app/linux_pads.h"
#include "native/app/app.h"
#include "native/app/pad_map.h"
#include "native/app/pad_sdl.h"
#include "native/app/pad_slots.h"
#include "native/app/session.h"

#include <stdio.h>
#include <string.h>

#define PADS 16
#define THIMSY_VENDOR 0x5448    /* thimsy-padd's pad for the built-in controls */
#define THIMSY_PAD 0x0001
#define RUMBLE_AGAIN_MS 900     /* a rumble is asked for a second at a time */
#define REPEAT_FIRST_MS 400
#define REPEAT_MS 110

typedef struct Pad {
    SDL_JoystickID id;
    SDL_Gamepad *sdl;
    char name[96];
    char unit[PAD_KEY_MAX], model[PAD_KEY_MAX];
    bool builtin;
    unsigned number;            /* the player Thimsy made it; 0: none */
    int player;                 /* -1: none */
    const PadMap *map;          /* NULL: the default */
    NcPadState last;            /* sent to the core */
    bool muted;                 /* until all on it is let go: a press the menu took */
    bool was[UI_MENU + 1];      /* the menu's keys as last read */
    uint64_t repeat_at;
    uint16_t rumble[2];
    uint64_t rumble_ms;
} Pad;

static Pad g_pad[PADS];
static int g_n;
static const UiRun *g_run;

/* ---- who is who ---- */

/* A line of /sys/class/input/eventN/device/<file>, "" when there is none. */
static void sys_line(const char *event, const char *file, char *out, size_t n)
{
    char path[160];
    out[0] = 0;
    if (snprintf(path, sizeof(path), "/sys/class/input/%s/device/%s", event, file) >= (int)sizeof(path)) {
        return;
    }
    FILE *f = fopen(path, "re");
    if (!f) {
        return;
    }
    if (!fgets(out, (int)n, f)) {
        out[0] = 0;
    }
    fclose(f);
    out[strcspn(out, "\n")] = 0;
    for (char *p = out; (p = strchr(p, '\t'));) {
        *p = ' ';                       /* a field's end in the app's files */
    }
}

/* The pad's keys as the app makes them (01-run-contract.md). */
static void identify(Pad *p)
{
    const char *dev = SDL_GetGamepadPath(p->sdl);
    const char *event = dev && strrchr(dev, '/') ? strrchr(dev, '/') + 1 : "";
    char vendor[8] = "", product[8] = "", uniq[64] = "", phys[128] = "";
    if (event[0]) {
        sys_line(event, "id/vendor", vendor, sizeof(vendor));
        sys_line(event, "id/product", product, sizeof(product));
        sys_line(event, "name", p->name, sizeof(p->name));
        sys_line(event, "uniq", uniq, sizeof(uniq));
        sys_line(event, "phys", phys, sizeof(phys));
    }
    if (!vendor[0]) {
        snprintf(vendor, sizeof(vendor), "%04x", SDL_GetGamepadVendor(p->sdl));
        snprintf(product, sizeof(product), "%04x", SDL_GetGamepadProduct(p->sdl));
    }
    if (!p->name[0]) {
        const char *name = SDL_GetGamepadName(p->sdl);
        snprintf(p->name, sizeof(p->name), "%s", name ? name : "?");
    }
    snprintf(p->model, sizeof(p->model), "m:%s:%s:%s", vendor, product, p->name);
    snprintf(p->unit, sizeof(p->unit), "u:%s:%s:%s", vendor, product, uniq[0] ? uniq : p->name);
    p->builtin = SDL_GetGamepadVendor(p->sdl) == THIMSY_VENDOR && SDL_GetGamepadProduct(p->sdl) == THIMSY_PAD;
    p->number = pad_phys_player(phys);
}

void nc_pads_assign(void)
{
    PadDev dev[PADS];
    for (int i = 0; i < g_n; i++) {
        dev[i] = (PadDev){ g_pad[i].unit, g_pad[i].builtin, g_pad[i].number, g_pad[i].player };
    }
    pad_assign(g_run->player, dev, g_n);
    for (int i = 0; i < g_n; i++) {
        Pad *p = &g_pad[i];
        if (dev[i].player != p->player) {
            nc_log("hakuX-app", "gamepad: %s is player %d", p->name, dev[i].player + 1);
            p->player = dev[i].player;
            memset(&p->last, 0, sizeof(p->last));
        }
    }
    /* nothing stays held by a player left without a pad, or given another */
    const NcPadState none = { 0 };
    for (unsigned k = 0; k < PAD_SLOTS; k++) {
        nc_session_set_pad(k, &none);
    }
    for (int i = 0; i < g_n; i++) {
        if (g_pad[i].player >= 0) {
            nc_session_set_pad((unsigned)g_pad[i].player, &g_pad[i].last);
        }
    }
    nc_dev_ohci_set_pads(pad_mask(dev, g_n));
}

static int place_of(SDL_JoystickID id)
{
    for (int i = 0; i < g_n; i++) {
        if (g_pad[i].id == id) {
            return i;
        }
    }
    return -1;
}

static bool added(SDL_JoystickID id)
{
    if (place_of(id) >= 0 || g_n == PADS) {
        return false;
    }
    Pad p = { .id = id, .player = -1, .sdl = SDL_OpenGamepad(id) };
    if (!p.sdl) {
        nc_log("hakuX-app", "gamepad: %s", SDL_GetError());
        return false;
    }
    identify(&p);
    p.map = ui_run_map(g_run, p.unit, p.model);
    nc_log("hakuX-app", "gamepad: %s, %s%s", p.unit, p.map ? "its own mapping" : "the default mapping",
           p.builtin ? ", the built-in controls" : "");
    g_pad[g_n++] = p;
    return true;
}

void nc_pads_start(const UiRun *run)
{
    g_run = run;
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) {
        added(ids[i]);
    }
    SDL_free(ids);
    nc_pads_assign();
}

void nc_pads_event(const SDL_Event *ev)
{
    if (ev->type == SDL_EVENT_GAMEPAD_ADDED) {
        if (added(ev->gdevice.which)) {
            nc_pads_assign();
        }
    } else if (ev->type == SDL_EVENT_GAMEPAD_REMOVED) {
        const int i = place_of(ev->gdevice.which);
        if (i >= 0) {
            nc_log("hakuX-app", "gamepad: %s went", g_pad[i].name);
            SDL_CloseGamepad(g_pad[i].sdl);
            g_n--;
            memmove(&g_pad[i], &g_pad[i + 1], (size_t)(g_n - i) * sizeof(g_pad[0]));
            nc_pads_assign();
        }
    }
}

int nc_pads_count(void)
{
    return g_n;
}

const char *nc_pads_info(int i, const char **key, int *player)
{
    *key = g_pad[i].unit;
    *player = g_pad[i].player;
    return g_pad[i].name;
}

/* ---- each read ---- */

static void raw(SDL_Gamepad *g, PadRaw *r)
{
    memset(r, 0, sizeof(*r));
    for (int i = 0; i < PAD_KEYS && i < SDL_GAMEPAD_BUTTON_COUNT; i++) {
        r->key[i] = SDL_GetGamepadButton(g, (SDL_GamepadButton)i);
    }
    for (int i = 0; i < PAD_AXES && i < SDL_GAMEPAD_AXIS_COUNT; i++) {
        const float v = (float)SDL_GetGamepadAxis(g, (SDL_GamepadAxis)i) / 32767.0f;
        r->axis[i] = v < -1.0f ? -1.0f : v;
    }
}

/* Nothing on it is pressed or pushed far. */
static bool let_go(const PadRaw *r)
{
    for (int i = 0; i < PAD_KEYS; i++) {
        if (r->key[i]) {
            return false;
        }
    }
    for (int i = 0; i < PAD_AXES; i++) {
        if (r->axis[i] > 0.5f || r->axis[i] < -0.5f) {
            return false;
        }
    }
    return true;
}

/* The menu's keys, by position: the d-pad or the left stick, south, east,
 * west; the guide button opens and closes it, unless the game has it. */
static void menu_keys(Pad *p, const PadRaw *r, bool menu, void (*key)(UiKey k))
{
    const float x = r->axis[SDL_GAMEPAD_AXIS_LEFTX], y = r->axis[SDL_GAMEPAD_AXIS_LEFTY];
    const bool now[UI_MENU + 1] = {
        [UI_UP] = r->key[SDL_GAMEPAD_BUTTON_DPAD_UP] || y < -0.6f,
        [UI_DOWN] = r->key[SDL_GAMEPAD_BUTTON_DPAD_DOWN] || y > 0.6f,
        [UI_LEFT] = r->key[SDL_GAMEPAD_BUTTON_DPAD_LEFT] || x < -0.6f,
        [UI_RIGHT] = r->key[SDL_GAMEPAD_BUTTON_DPAD_RIGHT] || x > 0.6f,
        [UI_OK] = r->key[SDL_GAMEPAD_BUTTON_SOUTH],
        [UI_BACK] = r->key[SDL_GAMEPAD_BUTTON_EAST],
        [UI_DELETE] = r->key[SDL_GAMEPAD_BUTTON_WEST],
        [UI_MENU] = r->key[SDL_GAMEPAD_BUTTON_GUIDE] && !(p->map && pad_map_binds_key(p->map, SDL_GAMEPAD_BUTTON_GUIDE)),
    };
    const uint64_t t = SDL_GetTicks();
    for (int k = 0; k <= UI_MENU; k++) {
        const bool press = now[k] && !p->was[k], release = !now[k] && p->was[k];
        p->was[k] = now[k];
        if (k == UI_MENU) {
            if (release) {              /* as Android's: when it comes up */
                key(UI_MENU);
            }
        } else if (menu && press) {
            p->repeat_at = t + REPEAT_FIRST_MS;
            key((UiKey)k);
        } else if (menu && now[k] && k <= UI_RIGHT && t >= p->repeat_at) {
            p->repeat_at = t + REPEAT_MS;
            key((UiKey)k);
        }
    }
}

static void rumble(Pad *p)
{
    uint16_t l = 0, r = 0;
    if (p->player >= 0 && nc_session_state() == NC_SESSION_RUNNING) {
        nc_pad_rumble((unsigned)p->player, &l, &r);
    }
    const uint64_t t = SDL_GetTicks();
    if (l == p->rumble[0] && r == p->rumble[1] && (!(l || r) || t - p->rumble_ms < RUMBLE_AGAIN_MS)) {
        return;
    }
    SDL_RumbleGamepad(p->sdl, l, r, l || r ? 1000 : 0);
    p->rumble[0] = l;
    p->rumble[1] = r;
    p->rumble_ms = t;
}

void nc_pads_read(bool menu, void (*key)(UiKey k))
{
    static bool s_menu;
    const bool left = s_menu && !menu;
    s_menu = menu;
    for (int i = 0; i < g_n; i++) {
        Pad *p = &g_pad[i];
        PadRaw r;
        raw(p->sdl, &r);
        menu_keys(p, &r, menu, key);
        p->muted = menu || ((p->muted || left) && !let_go(&r));
        NcPadState s;
        memset(&s, 0, sizeof(s));       /* its padding compared too */
        if (!p->muted && p->map) {
            pad_map_compute(p->map, &r, &s);
        } else if (!p->muted) {
            nc_pad_read_sdl(p->sdl, &s);
        }
        if (memcmp(&s, &p->last, sizeof(s))) {
            p->last = s;
            if (p->player >= 0) {
                nc_session_set_pad((unsigned)p->player, &s);
            }
        }
        rumble(p);
    }
}

void nc_pads_stop(void)
{
    for (int i = 0; i < g_n; i++) {
        SDL_RumbleGamepad(g_pad[i].sdl, 0, 0, 0);
    }
}
