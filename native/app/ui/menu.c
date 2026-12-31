/*
 * hakuX native core, Linux's in-game menu — what it shows and does (menu.h).
 */
#include "native/app/ui/menu.h"

#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* native/hle/hle_native.h NC_FATAL_*'s (this file is without the core) */
enum { FATAL_DRIVER = 1, FATAL_TITLE, FATAL_STATE, FATAL_GPU_LOST, FATAL_BOOT };

/* the menu's items */
enum { M_PLAYERS, M_SAVE, M_LOAD, M_CHEATS, M_EXIT, M_EDIT, M_SHOW };
/* a player's: a controller's place in the host's list, or these */
enum { P_AUTO = -1, P_OFF = -2 };

static const char k_cancel[] = "Cancel", k_ok[] = "OK";

void ui_menu_init(UiMenu *m, const UiHost *host, UiRun *run)
{
    memset(m, 0, sizeof(*m));
    m->host = host;
    m->run = run;
}

/* ---- boxes ---- */

static void __attribute__((format(printf, 2, 3))) say(char to[static 160], const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(to, 160, fmt, ap);
    va_end(ap);
}

static UiItem *add(UiMenu *m, int id)
{
    UiItem *it = &m->item[m->box.n < UI_ITEMS ? m->box.n++ : UI_ITEMS - 1];
    memset(it, 0, sizeof(*it));
    it->id = id;
    it->check = -1;
    return it;
}

/* A new box: the game stands still from the first to the last. */
static void box(UiMenu *m, UiBoxKind kind, const char *title)
{
    const bool was = ui_menu_open(m);
    memset(&m->box, 0, sizeof(m->box));
    m->box.kind = kind;
    snprintf(m->box.title, sizeof(m->box.title), "%s", title);
    m->serial++;
    if (!was) {
        m->host->pause(m->host->user, true);
    }
}

static void button(UiMenu *m, const char *s)
{
    m->box.button[m->box.nbutton++] = s;
}

/* The box is whole: its first item in focus, or its main button. */
static void ready(UiMenu *m)
{
    UiBox *b = &m->box;
    b->focus = b->n ? 0 : b->nbutton ? b->nbutton - 1 : -1;
}

static void show_twin(UiMenu *m)
{
    box(m, UI_BOX_TWIN, "Two consoles with one identity");
    snprintf(m->box.text, sizeof(m->box.text),
             "The console at %s has this console's identity, the same serial number and network address: the hard "
             "disk was copied from one device to the other. Neither can see the other's system link games.\n\n"
             "Give this console an identity of its own? Its saves stay as they are, and the game starts again.",
             m->twin);
    m->twin[0] = 0;
    button(m, "Not now");
    button(m, "New identity");
    ready(m);
}

static void close_box(UiMenu *m)
{
    memset(&m->box, 0, sizeof(m->box));
    m->serial++;
    if (m->twin[0]) {
        show_twin(m);
    } else {
        m->host->pause(m->host->user, false);
    }
}

static void show_menu(UiMenu *m)
{
    const UiHost *h = m->host;
    box(m, UI_BOX_MENU, "");
    if (h->controls_shown) {
        say(add(m, M_EDIT)->text, "Edit on-screen controls");
        say(add(m, M_SHOW)->text, h->controls_shown(h->user) ? "Hide on-screen controls" : "Show on-screen controls");
    }
    say(add(m, M_PLAYERS)->text, "Controllers");
    if (m->run->states[0] && h->states(h->user)) {
        say(add(m, M_SAVE)->text, "Save state");
        say(add(m, M_LOAD)->text, "Load state");
    }
    if (h->cheats(h->user) > 0) {
        say(add(m, M_CHEATS)->text, "Cheats");
    }
    say(add(m, M_EXIT)->text, "%s", m->run->library ? "Exit to library" : "Exit");
    button(m, "Resume");
    ready(m);
}

static void message(UiMenu *m, const char *title, const char *text)
{
    box(m, UI_BOX_MESSAGE, title);
    snprintf(m->box.text, sizeof(m->box.text), "%s", text);
    button(m, k_ok);
    ready(m);
}

static void toast(UiMenu *m, const char *s)
{
    snprintf(m->toast, sizeof(m->toast), "%s", s);
    m->toasts++;
    m->serial++;
}

/* ---- the controllers ---- */

static void show_players(UiMenu *m)
{
    const UiHost *h = m->host;
    box(m, UI_BOX_PLAYERS, "Controllers");
    for (int p = 0; p < PAD_SLOTS; p++) {
        const PadChoice *c = &m->run->player[p];
        const char *dev = NULL;
        for (int i = 0; i < h->pads(h->user); i++) {
            const char *key;
            int player;
            const char *name = h->pad(h->user, i, &key, &player);
            dev = player == p ? name : dev;
        }
        char *t = add(m, p)->text;
        if (c->mode == PAD_OFF) {
            say(t, "Player %d: Off: no controller plugged in", p + 1);
        } else if (c->mode == PAD_DEVICE) {
            say(t, dev ? "Player %d: %s" : "Player %d: %s (not connected)", p + 1, dev ? dev : c->name);
        } else if (dev) {
            say(t, "Player %d: Automatic: %s", p + 1, dev);
        } else {
            say(t, "Player %d: Automatic: the next controller connected", p + 1);
        }
    }
    button(m, k_cancel);
    ready(m);
}

static void show_player(UiMenu *m, int player)
{
    const UiHost *h = m->host;
    char title[96];
    snprintf(title, sizeof(title), "Player %d", player + 1);
    box(m, UI_BOX_PLAYER, title);
    m->arg = player;
    say(add(m, P_AUTO)->text, "Automatic: the next controller connected");
    for (int i = 0; i < h->pads(h->user) && i < 32; i++) {
        const char *key;
        int is;
        say(add(m, i)->text, "%s", h->pad(h->user, i, &key, &is));
    }
    if (player > 0) {
        say(add(m, P_OFF)->text, "Off: no controller plugged in");
    }
    button(m, k_cancel);
    ready(m);
}

static void choose_player(UiMenu *m, int id)
{
    const UiHost *h = m->host;
    PadChoice c = { PAD_AUTO, "", "" };
    if (id == P_OFF) {
        c.mode = PAD_OFF;
    } else if (id >= 0 && id < h->pads(h->user)) {      /* (else it went meanwhile) */
        const char *key;
        int is;
        const char *name = h->pad(h->user, id, &key, &is);
        c.mode = PAD_DEVICE;
        snprintf(c.key, sizeof(c.key), "%s", key);
        snprintf(c.name, sizeof(c.name), "%s", name);
        /* chosen for this player, it leaves any other it played as */
        for (int p = 0; p < PAD_SLOTS; p++) {
            PadChoice *o = &m->run->player[p];
            if (p != m->arg && o->mode == PAD_DEVICE && !strcmp(o->key, c.key)) {
                *o = (PadChoice){ PAD_AUTO, "", "" };
            }
        }
    }
    m->run->player[m->arg] = c;
    close_box(m);
    h->players(h->user);
}

/* ---- the savestates ---- */

/* save: every slot; else the saved ones. false: there are none. */
static bool show_states(UiMenu *m, bool save, int focus)
{
    const UiHost *h = m->host;
    int64_t when;
    bool any = save;
    for (int s = 1; s <= UI_STATES && !any; s++) {
        any = h->state(h->user, s, &when);
    }
    if (!any) {
        return false;
    }
    box(m, save ? UI_BOX_SAVE : UI_BOX_LOAD, save ? "Save state" : "Load state");
    for (int s = 1; s <= UI_STATES; s++) {
        const bool have = h->state(h->user, s, &when);
        if (have || save) {
            UiItem *it = add(m, s);
            it->slot = s;
            it->when = have ? when : 0;
            say(it->text, "Slot %d", s);
        }
    }
    button(m, k_cancel);
    ready(m);
    m->box.focus = focus < m->box.n ? focus : m->box.n - 1;
    return true;
}

static void save_state(UiMenu *m, int slot)
{
    box(m, UI_BOX_BUSY, "");
    snprintf(m->box.text, sizeof(m->box.text), "Saving to slot %d…", slot);
    ready(m);
    m->host->save(m->host->user, slot);
}

void ui_menu_saved(UiMenu *m, int slot, const char *err)
{
    if (m->box.kind == UI_BOX_FATAL) {
        return;
    }
    if (err) {
        message(m, "The state couldn't be saved", err);
        return;
    }
    char s[96];
    snprintf(s, sizeof(s), "Saved to slot %d", slot);
    if (m->box.kind == UI_BOX_BUSY) {
        close_box(m);
    }
    toast(m, s);
}

static void load_state(UiMenu *m, int slot)
{
    const char *err = m->host->load(m->host->user, slot);
    if (err) {
        message(m, "The state can't be loaded", err);
        return;
    }
    memset(&m->box, 0, sizeof(m->box)); /* the game stays still until it is another */
    m->serial++;
}

static void ask_delete(UiMenu *m, int slot)
{
    box(m, UI_BOX_DELETE, "Delete this state?");
    m->arg = slot;
    snprintf(m->box.text, sizeof(m->box.text), "The state in slot %d will be deleted.", slot);
    button(m, k_cancel);
    button(m, "Delete");
    ready(m);
}

/* Load state's list again, by the slot it was left from. */
static void back_to_states(UiMenu *m)
{
    int64_t when;
    int before = 0;
    for (int s = 1; s < m->arg; s++) {
        before += m->host->state(m->host->user, s, &when);
    }
    if (!show_states(m, false, before)) {
        close_box(m);
    }
}

/* ---- the cheats ---- */

static void show_cheats(UiMenu *m)
{
    const UiHost *h = m->host;
    box(m, UI_BOX_CHEATS, "Cheats");
    for (int i = 0; i < h->cheats(h->user) && i < UI_ITEMS; i++) {
        bool on = false;
        const char *name = h->cheat(h->user, i, &on);
        UiItem *it = add(m, i);
        say(it->text, "%s", name);
        it->check = on;
    }
    button(m, k_ok);
    ready(m);
}

/* ---- what the game says ---- */

void ui_menu_twin(UiMenu *m, const char *addr)
{
    if (m->twin_told || m->box.kind == UI_BOX_FATAL) {
        return;
    }
    m->twin_told = true;
    snprintf(m->twin, sizeof(m->twin), "%s", addr);
    if (!ui_menu_open(m)) {
        show_twin(m);
    }
}

void ui_menu_fatal(UiMenu *m, int kind, const char *why)
{
    static const char *const k_title[] = {
        [FATAL_DRIVER] = "This game can't run with this GPU driver",
        [FATAL_TITLE] = "This game isn't compatible yet",
        [FATAL_STATE] = "The state can't be loaded",
        [FATAL_GPU_LOST] = "The GPU driver stopped",
        [FATAL_BOOT] = "This game can't start" };
    kind = kind >= FATAL_DRIVER && kind <= FATAL_BOOT ? kind : FATAL_TITLE;
    box(m, UI_BOX_FATAL, k_title[kind]);
    char *t = m->box.text;
    const size_t n = sizeof(m->box.text);
    switch (kind) {
    case FATAL_DRIVER:
        snprintf(t, n, "The graphics driver %s, which hakuX's Xbox GPU needs.\n\nA system update may bring a newer "
                 "driver.", why);
        break;
    case FATAL_STATE:
        snprintf(t, n, "%s", why);
        break;
    case FATAL_GPU_LOST:
        snprintf(t, n, "The graphics driver %s, so the game can't go on.\n\nStart the game again.", why);
        break;
    case FATAL_BOOT:
        snprintf(t, n, "%s\n\nSettings → Export logs saves the details, to report it.", why);
        break;
    default:
        snprintf(t, n, "hakuX doesn't support this game yet, so it can't run.");
        break;
    }
    m->loading[0] = m->toast[0] = 0;
    button(m, k_ok);
    ready(m);
}

void ui_menu_loading(UiMenu *m, const char *line)
{
    if (strcmp(m->loading, line ? line : "")) {
        snprintf(m->loading, sizeof(m->loading), "%s", line ? line : "");
        m->serial++;
    }
}

void ui_menu_loading_state(char *line, size_t n, const char *path)
{
    const char *f = strrchr(path, '/');
    int slot, len = 0;
    if (sscanf(f ? f + 1 : path, "slot%d.hxs%n", &slot, &len) == 1 && len && !(f ? f + 1 : path)[len]) {
        snprintf(line, n, "Loading slot %d…", slot);
    } else {
        snprintf(line, n, "Loading…");
    }
}

/* ---- keys ---- */

static void chosen(UiMenu *m, UiItem *it)
{
    const UiHost *h = m->host;
    switch (m->box.kind) {
    case UI_BOX_MENU:
        switch (it->id) {
        case M_EDIT:
            close_box(m);
            m->host->controls_edit(m->host->user);
            break;
        case M_SHOW:
            close_box(m);
            m->host->controls_toggle(m->host->user);
            break;
        case M_PLAYERS:
            show_players(m);
            break;
        case M_SAVE:
            show_states(m, true, 0);
            break;
        case M_LOAD:
            if (!show_states(m, false, 0)) {
                close_box(m);
                toast(m, "No saved states for this game yet.");
            }
            break;
        case M_CHEATS:
            show_cheats(m);
            break;
        default:
            h->exit(h->user);
            break;
        }
        break;
    case UI_BOX_PLAYERS:
        show_player(m, it->id);
        break;
    case UI_BOX_PLAYER:
        choose_player(m, it->id);
        break;
    case UI_BOX_SAVE:
        save_state(m, it->slot);
        break;
    case UI_BOX_LOAD:
        load_state(m, it->slot);
        break;
    case UI_BOX_CHEATS:                 /* on or off at once, the box stays */
        it->check = !it->check;
        m->serial++;
        h->set_cheat(h->user, it->id, it->check);
        break;
    default:
        break;
    }
}

/* main: the box's main button (the last), else its Cancel. */
static void pressed(UiMenu *m, bool main)
{
    const UiHost *h = m->host;
    switch (m->box.kind) {
    case UI_BOX_DELETE:
        if (main) {
            h->forget(h->user, m->arg);
        }
        back_to_states(m);
        break;
    case UI_BOX_TWIN:
        if (main && !h->renew(h->user)) {
            toast(m, "The new identity couldn't be saved.");
        }
        close_box(m);
        break;
    case UI_BOX_FATAL:
        h->exit(h->user);
        break;
    default:
        close_box(m);
        break;
    }
}

static void move(UiMenu *m, int to, bool ok)
{
    if (ok && to != m->box.focus) {
        m->box.focus = to;
        m->serial++;
    }
}

/* A hotkey, over the game. */
static void hot(UiMenu *m, UiKey k)
{
    const UiHost *h = m->host;
    int64_t when;
    if (k == UI_FAST) {
        toast(m, h->fast(h->user) ? "Fast forward on" : "Fast forward off");
    } else if (!m->run->states[0] || !h->states(h->user)) {
        toast(m, "This game's state can't be saved now.");
    } else if (k == UI_SAVE) {
        save_state(m, UI_HOT_SLOT);
    } else if (h->state(h->user, UI_HOT_SLOT, &when)) {
        const char *err = h->load(h->user, UI_HOT_SLOT);
        if (err) {
            message(m, "The state can't be loaded", err);
        }
    } else {
        char s[96];
        snprintf(s, sizeof(s), "No state in slot %d yet.", UI_HOT_SLOT);
        toast(m, s);
    }
}

void ui_menu_key(UiMenu *m, UiKey k)
{
    UiBox *b = &m->box;
    if (!ui_menu_open(m)) {
        if (k == UI_MENU) {
            show_menu(m);
        } else if (k == UI_SAVE || k == UI_LOAD || k == UI_FAST) {
            hot(m, k);
        }
        return;
    }
    if (b->focus < 0) {
        return;                         /* busy: nothing to choose */
    }
    const bool on_item = b->focus < b->n;
    switch (k) {
    case UI_UP:
        move(m, on_item ? b->focus - 1 : b->n - 1, on_item ? b->focus > 0 : b->n > 0);
        break;
    case UI_DOWN:
        move(m, b->focus + 1, on_item && b->focus + 1 < b->n + b->nbutton);
        break;
    case UI_LEFT:
        move(m, b->focus - 1, !on_item && b->focus > b->n);
        break;
    case UI_RIGHT:
        move(m, b->focus + 1, !on_item && b->focus + 1 < b->n + b->nbutton);
        break;
    case UI_OK:
        if (on_item) {
            chosen(m, &m->item[b->focus]);
        } else {
            pressed(m, b->focus == b->n + b->nbutton - 1);
        }
        break;
    case UI_BACK:
    case UI_MENU:
        if (b->kind != UI_BOX_FATAL) {
            pressed(m, false);
        }
        break;
    case UI_DELETE:
        if (b->kind == UI_BOX_LOAD && on_item) {
            ask_delete(m, m->item[b->focus].slot);
        }
        break;
    default:                            /* a hotkey */
        break;
    }
}

/* ---- touch ---- */

/* A row (< n), a button (n and up), -1: the box, no target; -2: outside it. */
static int hit(const UiMenu *m, const UiHits *h, float x, float y)
{
    if (x < 0 || y < 0 || x >= h->w || y >= h->h) {
        return -2;
    }
    if (h->row_h > 0 && y >= h->rows_y && y < h->rows_y + (float)h->fit * h->row_h) {
        const int i = h->first + (int)((y - h->rows_y) / h->row_h);
        return i < m->box.n ? i : -1;
    }
    for (int i = 0; i < m->box.nbutton && i < 2; i++) {
        if (y >= h->button_y && y < h->button_y + h->button_h && x >= h->button_x[i] &&
            x < h->button_x[i] + h->button_w[i]) {
            return m->box.n + i;
        }
    }
    return -1;
}

void ui_menu_touch(UiMenu *m, const UiHits *h, UiTouch t, float x, float y)
{
    UiBox *b = &m->box;
    if (t == UI_TOUCH_DOWN) {
        m->touch.down = ui_menu_open(m) && b->focus >= 0 && h->kind == b->kind;
        if (m->touch.down) {
            m->touch.dragged = false;
            m->touch.x0 = x;
            m->touch.y0 = y;
            m->touch.target = hit(m, h, x, y);
            m->touch.first = h->first;
            m->touch.kind = b->kind;
            move(m, m->touch.target, m->touch.target >= 0);
        }
        return;
    }
    if (!m->touch.down || b->kind != m->touch.kind) {   /* another box since */
        m->touch.down = false;
        return;
    }
    const float slop = h->row_h / 3;
    if (fabsf(x - m->touch.x0) > slop || fabsf(y - m->touch.y0) > slop) {
        m->touch.dragged = true;
    }
    if (m->touch.dragged && h->fit < b->n && h->row_h > 0 && m->touch.target != -2) {
        int first = m->touch.first + (int)lroundf((m->touch.y0 - y) / h->row_h);
        first = first > b->n - h->fit ? b->n - h->fit : first;
        first = first < 0 ? 0 : first;
        move(m, first + h->fit / 2, true);              /* draw.c's first_row */
    }
    if (t != UI_TOUCH_UP) {
        return;
    }
    m->touch.down = false;
    if (m->touch.dragged || hit(m, h, x, y) != m->touch.target || m->touch.target == -1) {
        return;
    }
    if (m->touch.target == -2) {
        ui_menu_key(m, UI_BACK);
        return;
    }
    move(m, m->touch.target, true);
    const bool del = b->kind == UI_BOX_LOAD && m->touch.target < b->n && x >= h->w - h->delete_w &&
                     m->item[m->touch.target].when;
    ui_menu_key(m, del ? UI_DELETE : UI_OK);
}

unsigned ui_touch_quarters(unsigned turn, bool screen_wide, bool picture_wide)
{
    return screen_wide == picture_wide ? 0 : turn;
}

void ui_touch_turn(unsigned turn, float *x, float *y)
{
    const float px = *x, py = *y;
    switch (turn & 3) {
    case 1:
        *x = py;
        *y = 1 - px;
        break;
    case 2:
        *x = 1 - px;
        *y = 1 - py;
        break;
    case 3:
        *x = 1 - py;
        *y = px;
        break;
    default:
        break;
    }
}
