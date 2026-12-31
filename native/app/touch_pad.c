/*
 * hakuX native core — the on-screen controller (touch_pad.h).
 */
#include "native/app/touch_pad.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STICK_DEAD_ZONE 0.15f

enum { DRAG_NONE, DRAG_MOVE, DRAG_RESIZE, DRAG_PINCH };

static const struct {
    TpKind kind;
    const char *key, *label, *title;
} k_ctl[TP_COUNT] = {
    [TP_A] = { TP_FACE, "A", "A", "A button" },
    [TP_B] = { TP_FACE, "B", "B", "B button" },
    [TP_X] = { TP_FACE, "X", "X", "X button" },
    [TP_Y] = { TP_FACE, "Y", "Y", "Y button" },
    [TP_WHITE] = { TP_GEM, "WHITE", "", "White button" },
    [TP_BLACK] = { TP_GEM, "BLACK", "", "Black button" },
    [TP_BACK] = { TP_PILL, "BACK", "BACK", "Back" },
    [TP_START] = { TP_PILL, "START", "START", "Start" },
    [TP_LEFT_TRIGGER] = { TP_TRIGGER, "LEFT_TRIGGER", "L", "Left trigger" },
    [TP_RIGHT_TRIGGER] = { TP_TRIGGER, "RIGHT_TRIGGER", "R", "Right trigger" },
    [TP_LEFT_STICK] = { TP_STICK, "LEFT_STICK", "", "Left stick" },
    [TP_RIGHT_STICK] = { TP_STICK, "RIGHT_STICK", "", "Right stick" },
    [TP_LEFT_CLICK] = { TP_CLICK, "LEFT_STICK_CLICK", "LS", "Left stick click" },
    [TP_RIGHT_CLICK] = { TP_CLICK, "RIGHT_STICK_CLICK", "RS", "Right stick click" },
    [TP_DPAD] = { TP_CROSS, "DPAD", "", "D-pad" },
    [TP_MENU] = { TP_JEWEL, "MENU", "", "Menu" },
};

TpKind tp_kind(TpId id) { return k_ctl[id].kind; }
const char *tp_label(TpId id) { return k_ctl[id].label; }
const char *tp_title(TpId id) { return k_ctl[id].title; }
const char *tp_key(TpId id) { return k_ctl[id].key; }

float tp_reach(TpKind kind)
{
    static const float k[] = {
        [TP_FACE] = 1.15f, [TP_GEM] = 1.25f, [TP_PILL] = 1.6f, [TP_STICK] = 1.05f,
        [TP_CROSS] = 1.1f, [TP_TRIGGER] = 1.3f, [TP_CLICK] = 1.3f, [TP_JEWEL] = 1.2f,
    };
    return k[kind];
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static float min_r(float h) { return h * 0.025f; }
static float max_r(float h) { return h * 0.35f; }

/* The Duke's arrangement on a landscape screen: left stick up and left with
 * the D-pad below and inside it; the face buttons in two offset columns
 * (Y over X, B over A, the right column half a row lower) with white and
 * black above them; the right stick below and inside them; back, the jewel
 * (the menu) and start at the bottom centre; the triggers in the top corners. */
void tp_defaults(float w, float h, TpControl out[TP_COUNT])
{
#define PUT(id, x, y, radius) out[id] = (TpControl){ (x), (y), (radius), TP_OPACITY, true }
    const float face = h * 0.072f, sx = face * 2.15f, sy = face * 2.3f, fx = w - h * 0.27f, fy = h * 0.47f;
    PUT(TP_Y, fx - sx / 2, fy - sy * 0.75f, face);
    PUT(TP_X, fx - sx / 2, fy + sy * 0.25f, face);
    PUT(TP_B, fx + sx / 2, fy - sy * 0.25f, face);
    PUT(TP_A, fx + sx / 2, fy + sy * 0.75f, face);
    const float gem = h * 0.05f;
    PUT(TP_WHITE, fx - sx * 0.05f, fy - sy * 1.55f, gem);
    PUT(TP_BLACK, fx + sx * 0.95f, fy - sy * 1.15f, gem);
    PUT(TP_LEFT_STICK, h * 0.27f, h * 0.43f, h * 0.135f);
    PUT(TP_DPAD, h * 0.58f, h * 0.78f, h * 0.125f);
    PUT(TP_RIGHT_STICK, w - h * 0.58f, h * 0.78f, h * 0.125f);
    PUT(TP_LEFT_CLICK, h * 0.10f, h * 0.72f, h * 0.045f);
    PUT(TP_RIGHT_CLICK, w - h * 0.33f, h * 0.92f, h * 0.045f);
    const float pill = h * 0.05f;
    PUT(TP_MENU, w / 2, h * 0.86f, h * 0.06f);
    PUT(TP_BACK, w / 2 - h * 0.2f, h * 0.9f, pill);
    PUT(TP_START, w / 2 + h * 0.2f, h * 0.9f, pill);
    PUT(TP_LEFT_TRIGGER, h * 0.12f, h * 0.12f, h * 0.075f);
    PUT(TP_RIGHT_TRIGGER, w - h * 0.12f, h * 0.12f, h * 0.075f);
#undef PUT
}

void tp_release(TouchPad *p)
{
    memset(p->finger, 0, sizeof(p->finger));
    for (int i = 0; i < TP_COUNT; i++) {
        p->held[i] = -1;
    }
    p->stick_finger[0] = p->stick_finger[1] = p->dpad_finger = p->menu_finger = p->drag_finger = -1;
    memset(p->stick, 0, sizeof(p->stick));
    p->dpad = 0;
    p->menu_pressed = false;
    memset(&p->swipe, 0, sizeof(p->swipe));
    p->drag = DRAG_NONE;
}

void tp_init(TouchPad *p)
{
    memset(p, 0, sizeof(*p));
    p->selected = TP_NONE;
    tp_release(p);
}

void tp_size(TouchPad *p, float w, float h, float density, float slop)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    if (p->w <= 0) {
        tp_defaults(w, h, p->c);
    } else {
        const float sx = w / p->w, sy = h / p->h;
        for (int i = 0; i < TP_COUNT; i++) {
            p->c[i].cx *= sx;
            p->c[i].cy *= sy;
            p->c[i].r *= sy;
        }
    }
    p->w = w;
    p->h = h;
    p->density = density;
    p->slop = slop;
}

void tp_set(TouchPad *p, TpId id, float x, float y, float r, bool visible, float opacity)
{
    TpControl *c = &p->c[id];
    c->cx = clampf(x * p->w, 0, p->w);
    c->cy = clampf(y * p->h, 0, p->h);
    c->r = clampf(r * p->h, min_r(p->h), max_r(p->h));
    c->visible = id == TP_MENU || visible;
    c->opacity = clampf(opacity, TP_MIN_OPACITY, 1);
}

/* ---- the saved file ---- */

/* The value of "name" in [from, to): after its colon; NULL: not there. */
static const char *value(const char *from, const char *to, const char *name)
{
    const size_t n = strlen(name);
    for (const char *s = from; s + n + 2 < to; s++) {
        if (*s != '"' || strncmp(s + 1, name, n) || s[n + 1] != '"') {
            continue;
        }
        s += n + 2;
        while (s < to && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) {
            s++;
        }
        if (s < to && *s == ':') {
            s++;
            while (s < to && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) {
                s++;
            }
            return s;
        }
        return NULL;
    }
    return NULL;
}

static float number(const char *from, const char *to, const char *name, float or)
{
    const char *s = value(from, to, name);
    if (!s) {
        return or;
    }
    char *end;
    const float v = strtof(s, &end);
    return end != s && isfinite(v) ? v : or;
}

bool tp_load_json(TouchPad *p, const char *json)
{
    if (p->w <= 0 || !strstr(json, "\"controls\"")) {
        return false;
    }
    const char *all = strstr(json, "\"controls\""), *end = all + strlen(all);
    for (int i = 0; i < TP_COUNT; i++) {
        const char *o = value(all, end, k_ctl[i].key);
        const char *close = o && *o == '{' ? strchr(o, '}') : NULL;
        if (!close) {
            continue;
        }
        const TpControl c = p->c[i];
        const char *v = value(o, close, "v");
        tp_set(p, (TpId)i, number(o, close, "x", c.cx / p->w), number(o, close, "y", c.cy / p->h),
               number(o, close, "r", c.r / p->h), !v || strncmp(v, "false", 5),
               number(o, close, "o", TP_OPACITY));
    }
    return true;
}

bool tp_save_json(const TouchPad *p, char *out, size_t n)
{
    if (p->w <= 0) {
        return false;
    }
    size_t at = (size_t)snprintf(out, n, "{\"version\":2,\"controls\":{");
    for (int i = 0; i < TP_COUNT && at < n; i++) {
        const TpControl *c = &p->c[i];
        at += (size_t)snprintf(out + at, n - at, "%s\"%s\":{\"x\":%.6f,\"y\":%.6f,\"r\":%.6f,\"v\":%s,\"o\":%.3f}",
                               i ? "," : "", k_ctl[i].key, (double)(c->cx / p->w), (double)(c->cy / p->h),
                               (double)(c->r / p->h), c->visible ? "true" : "false", (double)c->opacity);
    }
    if (at < n) {
        at += (size_t)snprintf(out + at, n - at, "}}");
    }
    return at < n;
}

/* ---- playing ---- */

bool tp_off(const TouchPad *p, TpId id)
{
    return !p->c[id].visible || (p->minimal && (id != TP_MENU || p->jewel_hidden));
}

bool tp_pressed(const TouchPad *p, TpId id)
{
    switch (k_ctl[id].kind) {
    case TP_STICK:
        return p->stick_finger[id == TP_LEFT_STICK ? 0 : 1] >= 0;
    case TP_CROSS:
        return p->dpad != 0;
    case TP_JEWEL:
        return p->menu_pressed;
    default:
        return p->held[id] >= 0;
    }
}

static float dist(const TpControl *c, float x, float y)
{
    return hypotf(x - c->cx, y - c->cy);
}

static bool in_reach(const TouchPad *p, TpId id, float x, float y)
{
    return dist(&p->c[id], x, y) <= p->c[id].r * tp_reach(k_ctl[id].kind);
}

/* The control a touch lands on: the nearest in reach, by the share of its reach. */
static TpId hit(const TouchPad *p, float x, float y)
{
    TpId best = TP_NONE;
    float score = 1.0f;
    for (int i = 0; i < TP_COUNT; i++) {
        if (tp_off(p, (TpId)i)) {
            continue;
        }
        const float s = dist(&p->c[i], x, y) / (p->c[i].r * tp_reach(k_ctl[i].kind));
        if (s <= score && (s < score || best == TP_NONE)) {
            best = (TpId)i;
            score = s;
        }
    }
    return best;
}

static void move_stick(TouchPad *p, int i, float x, float y)
{
    const TpControl *c = &p->c[i ? TP_RIGHT_STICK : TP_LEFT_STICK];
    float dx = (x - c->cx) / c->r, dy = (y - c->cy) / c->r;
    const float m = hypotf(dx, dy);
    if (m > 1) {
        dx /= m;
        dy /= m;
    }
    if (m < STICK_DEAD_ZONE) {
        dx = dy = 0;
    }
    p->stick[i][0] = dx;
    p->stick[i][1] = dy;
}

/* Eight ways: 45-degree sectors around the axes; the middle is neutral. */
static void move_dpad(TouchPad *p, float x, float y)
{
    static const unsigned char k_sector[8] = { TP_RIGHT, TP_RIGHT | TP_DOWN, TP_DOWN, TP_DOWN | TP_LEFT,
                                               TP_LEFT, TP_LEFT | TP_UP, TP_UP, TP_UP | TP_RIGHT };
    const TpControl *c = &p->c[TP_DPAD];
    const float dx = x - c->cx, dy = y - c->cy;
    p->dpad = 0;
    if (hypotf(dx, dy) > c->r * 0.22f) {
        const float deg = atan2f(dy, dx) * (180.0f / 3.14159265f);   /* 0 right, 90 down */
        p->dpad = k_sector[(int)(fmodf(deg + 360 + 22.5f, 360) / 45) & 7];
    }
}

static unsigned play_down(TouchPad *p, int id, float x, float y)
{
    const TpId c = hit(p, x, y);
    if (c == TP_NONE) {
        return 0;
    }
    switch (k_ctl[c].kind) {
    case TP_JEWEL:
        if (p->menu_finger < 0) {
            p->menu_finger = id;
            p->menu_pressed = true;
            return TP_REDRAW;
        }
        break;
    case TP_STICK: {
        const int i = c == TP_LEFT_STICK ? 0 : 1;
        if (p->stick_finger[i] < 0) {
            p->stick_finger[i] = id;
            move_stick(p, i, x, y);
            return TP_REDRAW;
        }
        break;
    }
    case TP_CROSS:
        if (p->dpad_finger < 0) {
            p->dpad_finger = id;
            move_dpad(p, x, y);
            return TP_REDRAW;
        }
        break;
    default:
        if (p->held[c] < 0) {
            p->held[c] = id;
            return TP_REDRAW;
        }
        break;
    }
    return 0;
}

static unsigned play_move(TouchPad *p, int id, float x, float y)
{
    if (id == p->menu_finger) {
        const bool on = in_reach(p, TP_MENU, x, y);
        const bool was = p->menu_pressed;
        p->menu_pressed = on;
        return on != was ? TP_REDRAW : 0;
    }
    for (int i = 0; i < 2; i++) {
        if (p->stick_finger[i] == id) {
            const float ox = p->stick[i][0], oy = p->stick[i][1];
            move_stick(p, i, x, y);
            return ox != p->stick[i][0] || oy != p->stick[i][1] ? TP_REDRAW : 0;
        }
    }
    if (id == p->dpad_finger) {
        const unsigned was = p->dpad;
        move_dpad(p, x, y);
        return was != p->dpad ? TP_REDRAW : 0;
    }
    for (int c = 0; c < TP_COUNT; c++) {
        if (p->held[c] != id) {
            continue;
        }
        if (in_reach(p, (TpId)c, x, y)) {
            return 0;
        }
        /* sliding off a button releases it; onto another free one presses that */
        p->held[c] = -1;
        const TpId n = hit(p, x, y);
        if (n != TP_NONE && k_ctl[n].kind != TP_STICK && k_ctl[n].kind != TP_CROSS && k_ctl[n].kind != TP_JEWEL &&
            p->held[n] < 0) {
            p->held[n] = id;
        }
        return TP_REDRAW;
    }
    return 0;
}

static unsigned play_up(TouchPad *p, int id)
{
    unsigned did = 0;
    if (id == p->menu_finger) {
        did |= p->menu_pressed ? TP_OPEN_MENU | TP_REDRAW : 0;
        p->menu_pressed = false;
        p->menu_finger = -1;
    }
    for (int i = 0; i < 2; i++) {
        if (p->stick_finger[i] == id) {
            p->stick_finger[i] = -1;
            p->stick[i][0] = p->stick[i][1] = 0;
            did |= TP_REDRAW;
        }
    }
    if (id == p->dpad_finger) {
        p->dpad_finger = -1;
        p->dpad = 0;
        did |= TP_REDRAW;
    }
    for (int c = 0; c < TP_COUNT; c++) {
        if (p->held[c] == id) {
            p->held[c] = -1;
            did |= TP_REDRAW;
        }
    }
    return did;
}

/* ---- the swipe up ---- */

/* It starts on an empty part of the lower screen, with one finger. */
static void swipe_down(TouchPad *p, int id, float x, float y, int fingers)
{
    p->swipe.tracking = fingers == 1 && y >= p->h * 0.35f && hit(p, x, y) == TP_NONE;
    p->swipe.finger = id;
    p->swipe.x = x;
    p->swipe.y = y;
}

static unsigned swipe_move(TouchPad *p, int id, float x, float y)
{
    if (!p->swipe.tracking || id != p->swipe.finger) {
        return 0;
    }
    const float dx = fabsf(x - p->swipe.x), dy = y - p->swipe.y, up = -dy;
    if (dy > p->slop || dx > fmaxf(p->slop * 5, up * 0.9f + p->slop)) {
        p->swipe.tracking = false;
        return 0;
    }
    if (up < fmaxf(p->h * 0.14f, p->slop * 8) || up < dx * 1.35f) {
        return 0;
    }
    tp_release(p);
    p->swipe.triggered = true;          /* the rest of this finger is the swipe's */
    p->swipe.finger = id;
    p->finger[id].down = true;
    return TP_OPEN_MENU | TP_REDRAW;
}

/* ---- editing ---- */

float tp_handle_radius(const TouchPad *p)
{
    return fmaxf(14 * p->density, p->h * 0.03f);
}

static bool on_handle(const TouchPad *p, TpId id, float x, float y)
{
    const TpControl *c = &p->c[id];
    const float b = c->r * tp_reach(k_ctl[id].kind);
    return hypotf(x - (c->cx + b), y - (c->cy + b)) <= tp_handle_radius(p) * 1.6f;
}

/* Editing reaches hidden controls too, so they can be shown again. */
static TpId edit_hit(const TouchPad *p, float x, float y)
{
    TpId best = TP_NONE;
    float score = 1.0f;
    for (int i = 0; i < TP_COUNT; i++) {
        const float s = fmaxf(fabsf(x - p->c[i].cx), fabsf(y - p->c[i].cy)) / (p->c[i].r * tp_reach(k_ctl[i].kind));
        if (s <= score && (s < score || best == TP_NONE)) {
            best = (TpId)i;
            score = s;
        }
    }
    return best;
}

static void set_radius(TouchPad *p, TpControl *c, float r)
{
    c->r = clampf(r, min_r(p->h), max_r(p->h));
}

/* The two fingers down, apart; 0: not two. */
static float pinch(const TouchPad *p)
{
    int a = -1;
    for (int i = 0; i < TP_FINGERS; i++) {
        if (!p->finger[i].down) {
            continue;
        }
        if (a >= 0) {
            return hypotf(p->finger[a].x - p->finger[i].x, p->finger[a].y - p->finger[i].y);
        }
        a = i;
    }
    return 0;
}

static unsigned edit_down(TouchPad *p, int id, float x, float y, int fingers)
{
    if (fingers == 2 && p->selected != TP_NONE) {
        p->pinch_from = pinch(p);
        p->pinch_r = p->c[p->selected].r;
        p->drag = DRAG_PINCH;
        return 0;
    }
    if (fingers != 1) {
        return 0;
    }
    p->drag_finger = id;
    if (p->selected != TP_NONE && on_handle(p, p->selected, x, y)) {
        p->drag = DRAG_RESIZE;
        return 0;
    }
    const TpId c = edit_hit(p, x, y);
    const bool other = c != p->selected;
    p->selected = c;
    p->drag = c != TP_NONE ? DRAG_MOVE : DRAG_NONE;
    if (c != TP_NONE) {
        p->drag_dx = p->c[c].cx - x;
        p->drag_dy = p->c[c].cy - y;
    }
    return other ? TP_EDITED | TP_REDRAW : 0;
}

static unsigned edit_move(TouchPad *p, int id, float x, float y)
{
    if (p->selected == TP_NONE) {
        return 0;
    }
    TpControl *c = &p->c[p->selected];
    if (p->drag == DRAG_MOVE && id == p->drag_finger) {
        c->cx = clampf(x + p->drag_dx, 0, p->w);
        c->cy = clampf(y + p->drag_dy, 0, p->h);
    } else if (p->drag == DRAG_RESIZE && id == p->drag_finger) {
        set_radius(p, c, fmaxf(fabsf(x - c->cx), fabsf(y - c->cy)) / tp_reach(k_ctl[p->selected].kind));
    } else if (p->drag == DRAG_PINCH && p->pinch_from > 0 && pinch(p) > 0) {
        set_radius(p, c, p->pinch_r * pinch(p) / p->pinch_from);
    } else {
        return 0;
    }
    return TP_EDITED | TP_REDRAW;
}

/* ---- fingers ---- */

static int fingers_down(const TouchPad *p)
{
    int n = 0;
    for (int i = 0; i < TP_FINGERS; i++) {
        n += p->finger[i].down;
    }
    return n;
}

unsigned tp_down(TouchPad *p, int id, float x, float y)
{
    if (id < 0 || id >= TP_FINGERS || p->w <= 0) {
        return 0;
    }
    p->finger[id].down = true;
    p->finger[id].x = x;
    p->finger[id].y = y;
    if (p->editing) {
        return edit_down(p, id, x, y, fingers_down(p));
    }
    if (p->swipe.triggered) {
        return 0;
    }
    swipe_down(p, id, x, y, fingers_down(p));
    return play_down(p, id, x, y);
}

unsigned tp_move(TouchPad *p, int id, float x, float y)
{
    if (id < 0 || id >= TP_FINGERS || !p->finger[id].down) {
        return 0;
    }
    p->finger[id].x = x;
    p->finger[id].y = y;
    if (p->editing) {
        return edit_move(p, id, x, y);
    }
    if (p->swipe.triggered) {
        return 0;
    }
    const unsigned did = swipe_move(p, id, x, y);
    return did ? did : play_move(p, id, x, y);
}

unsigned tp_up(TouchPad *p, int id)
{
    if (id < 0 || id >= TP_FINGERS || !p->finger[id].down) {
        return 0;
    }
    p->finger[id].down = false;
    if (p->editing) {
        if (p->drag == DRAG_PINCH || id == p->drag_finger) {
            p->drag = DRAG_NONE;
        }
        return 0;
    }
    if (id == p->swipe.finger) {
        p->swipe.tracking = p->swipe.triggered = false;
    }
    const unsigned did = play_up(p, id);
    return did;
}

void tp_mode(TouchPad *p, bool minimal, bool jewel_hidden, bool editing)
{
    if (p->minimal == minimal && p->jewel_hidden == jewel_hidden && p->editing == editing) {
        return;
    }
    if (p->editing != editing) {
        p->selected = TP_NONE;
    }
    p->minimal = minimal;
    p->jewel_hidden = jewel_hidden;
    p->editing = editing;
    tp_release(p);
}

void tp_state(const TouchPad *p, NcPadState *s)
{
    static const TpId k_analog[6] = { TP_A, TP_B, TP_X, TP_Y, TP_BLACK, TP_WHITE };
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < 6; i++) {
        s->analog[i] = p->held[k_analog[i]] >= 0 ? 0xFF : 0;
    }
    s->analog[6] = p->held[TP_LEFT_TRIGGER] >= 0 ? 0xFF : 0;
    s->analog[7] = p->held[TP_RIGHT_TRIGGER] >= 0 ? 0xFF : 0;
    s->buttons = (uint16_t)((p->dpad & TP_UP ? NC_PAD_DPAD_UP : 0) | (p->dpad & TP_DOWN ? NC_PAD_DPAD_DOWN : 0) |
                            (p->dpad & TP_LEFT ? NC_PAD_DPAD_LEFT : 0) |
                            (p->dpad & TP_RIGHT ? NC_PAD_DPAD_RIGHT : 0) |
                            (p->held[TP_START] >= 0 ? NC_PAD_START : 0) | (p->held[TP_BACK] >= 0 ? NC_PAD_BACK : 0) |
                            (p->held[TP_LEFT_CLICK] >= 0 ? NC_PAD_LTHUMB : 0) |
                            (p->held[TP_RIGHT_CLICK] >= 0 ? NC_PAD_RTHUMB : 0));
    s->lx = (int16_t)(p->stick[0][0] * 32767.0f);
    s->ly = (int16_t)(-p->stick[0][1] * 32767.0f);    /* screen down is stick down */
    s->rx = (int16_t)(p->stick[1][0] * 32767.0f);
    s->ry = (int16_t)(-p->stick[1][1] * 32767.0f);
}

/* ---- the editor's buttons ---- */

void tp_resize(TouchPad *p, float factor)
{
    for (int i = 0; i < TP_COUNT; i++) {
        if (p->selected == TP_NONE || p->selected == i) {
            set_radius(p, &p->c[i], p->c[i].r * factor);
        }
    }
}

void tp_toggle_visible(TouchPad *p)
{
    /* the jewel always stays: it opens the menu */
    if (p->selected != TP_NONE && p->selected != TP_MENU) {
        p->c[p->selected].visible = !p->c[p->selected].visible;
    }
}

void tp_change_opacity(TouchPad *p, float delta)
{
    for (int i = 0; i < TP_COUNT; i++) {
        if (p->selected == TP_NONE || p->selected == i) {
            /* in whole steps, so those changed together stay equal */
            p->c[i].opacity = clampf(roundf((p->c[i].opacity + delta) * 10) / 10, TP_MIN_OPACITY, 1);
        }
    }
}

void tp_reset(TouchPad *p)
{
    tp_defaults(p->w, p->h, p->c);
    p->selected = TP_NONE;
}

static int percent_of(const TouchPad *p, bool opacity)
{
    TpControl d[TP_COUNT];
    tp_defaults(p->w, p->h, d);
    int all = -1;
    for (int i = 0; i < TP_COUNT; i++) {
        if (p->selected != TP_NONE && p->selected != i) {
            continue;
        }
        const int v = (int)lroundf((opacity ? p->c[i].opacity : p->c[i].r / d[i].r) * 100);
        if (all >= 0 && v != all) {
            return -1;
        }
        all = v;
    }
    return all;
}

int tp_scale_percent(const TouchPad *p) { return percent_of(p, false); }
int tp_opacity_percent(const TouchPad *p) { return percent_of(p, true); }
