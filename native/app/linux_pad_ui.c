/*
 * hakuX native core, Linux's on-screen controls (linux_pad_ui.h). Each
 * control has a layer of its own, drawn again only when it looks different:
 * a game's CPU and GPU time are the game's.
 */
#include "native/app/linux_pad_ui.h"
#include "native/app/linux_pads.h"
#include "native/app/session.h"
#include "native/app/touch_pad.h"
#include "native/app/ui/canvas.h"
#include "native/app/ui/draw.h"
#include "native/app/ui/runfile.h"
#include "native/core/nc.h"
#include "hw/xbox/hle/vk/layers.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* the presenter's layers (linux_ui.c's order) */
#define L_PAD 1                         /* TP_COUNT of them */
#define L_BAR (L_PAD + TP_COUNT + 2)

#define ACCENT 0xFF8BC34Au

enum { E_SMALLER, E_LARGER, E_SHOW, E_DIMMER, E_CLEARER, E_RESET, E_CANCEL, E_DONE, E_COUNT };

typedef struct Look {
    bool on, pressed, selected;
    float cx, cy, r, opacity, kx, ky;
    unsigned dpad;
} Look;

static struct {
    TouchPad pad;
    Canvas c[TP_COUNT], bar;
    Look look[TP_COUNT];
    char file[600];
    int shown;                          /* the menu's choice; -1: by the gamepads */
    bool ready, bar_on, bar_dirty;
    struct { float x, y, w, h; } button[E_COUNT];
    float bar_x, bar_y, bar_w, bar_h;
    int bar_finger;
    NcPadState sent;
} g;

static void send(void)
{
    NcPadState s;
    tp_state(&g.pad, &s);
    if (memcmp(&s, &g.sent, sizeof(s))) {
        g.sent = s;
        nc_session_set_overlay(&s);
    }
}

static void load(void)
{
    char text[4096];
    FILE *f = fopen(g.file, "re");
    if (!f) {
        return;
    }
    const size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = 0;
    tp_load_json(&g.pad, text);
}

static void save(void)
{
    char text[2048];
    if (tp_save_json(&g.pad, text, sizeof(text)) && !ui_file_write(g.file, text, strlen(text))) {
        nc_log("hakuX-app", "controls: %s can't be written", g.file);
    }
}

void nc_padui_start(uint32_t w, uint32_t h, const char *hdd)
{
    const char *slash = strrchr(hdd, '/');
    snprintf(g.file, sizeof(g.file), "%.*s/overlay_layout.json", slash ? (int)(slash - hdd) : 1,
             slash ? hdd : ".");
    const float s = ui_scale((int)w, (int)h);
    tp_init(&g.pad);
    tp_size(&g.pad, (float)w, (float)h, s, 8 * s);
    load();
    g.shown = -1;
    g.bar_finger = -1;
    g.ready = w && h;
}

bool nc_padui_shown(void)
{
    return g.shown >= 0 ? g.shown : nc_pads_count() == 0;
}

void nc_padui_toggle(void)
{
    g.shown = !nc_padui_shown();
}

/* All the controls while no gamepad is attached; with one, none, unless the
 * menu says otherwise (NativeCoreActivity.updateControllerVisibility). */
static void mode(void)
{
    const bool shown = nc_padui_shown() || g.pad.editing;
    tp_mode(&g.pad, !shown, nc_pads_count() > 0 && !shown, g.pad.editing);
    send();
}

bool nc_padui_editing(void)
{
    return g.pad.editing;
}

static void editor(bool on)
{
    g.pad.minimal = g.pad.jewel_hidden = false;
    tp_release(&g.pad);
    g.pad.selected = TP_NONE;
    g.pad.editing = on;
    g.bar_finger = -1;
    g.bar_dirty = true;
    mode();
}

void nc_padui_edit(void)
{
    if (g.ready) {
        editor(true);
    }
}

void nc_padui_cancel(void)
{
    if (g.pad.editing) {
        tp_reset(&g.pad);
        load();
        editor(false);
    }
}

void nc_padui_release(void)
{
    tp_release(&g.pad);
    g.bar_finger = -1;
    send();
}

static void edit_button(int b)
{
    switch (b) {
    case E_SMALLER: tp_resize(&g.pad, 1 / 1.1f); break;
    case E_LARGER: tp_resize(&g.pad, 1.1f); break;
    case E_SHOW: tp_toggle_visible(&g.pad); break;
    case E_DIMMER: tp_change_opacity(&g.pad, -0.1f); break;
    case E_CLEARER: tp_change_opacity(&g.pad, 0.1f); break;
    case E_RESET: tp_reset(&g.pad); break;
    case E_CANCEL: nc_padui_cancel(); break;
    case E_DONE: save(); editor(false); break;
    }
    g.bar_dirty = true;
}

static int bar_hit(float x, float y)
{
    for (int i = 0; i < E_COUNT; i++) {
        if (x >= g.button[i].x && x < g.button[i].x + g.button[i].w && y >= g.button[i].y &&
            y < g.button[i].y + g.button[i].h) {
            return i;
        }
    }
    return -1;
}

bool nc_padui_touch(int finger, int phase, float x, float y)
{
    if (!g.ready) {
        return false;
    }
    if (g.pad.editing) {                /* the bar's buttons are its own */
        const bool on_bar = x >= g.bar_x && x < g.bar_x + g.bar_w && y >= g.bar_y && y < g.bar_y + g.bar_h;
        if (phase == 0 && on_bar && g.bar_finger < 0) {
            g.bar_finger = finger;
            return false;
        }
        if (finger == g.bar_finger) {
            if (phase == 2) {
                g.bar_finger = -1;
                const int b = bar_hit(x, y);
                if (b >= 0) {
                    edit_button(b);
                }
            }
            return false;
        }
    }
    const unsigned did = phase == 0 ? tp_down(&g.pad, finger, x, y)
                       : phase == 1 ? tp_move(&g.pad, finger, x, y)
                                    : tp_up(&g.pad, finger);
    g.bar_dirty |= (did & TP_EDITED) != 0;
    send();
    return (did & TP_OPEN_MENU) != 0;
}

/* ---- drawing ---- */

static void disc(Canvas *c, float cx, float cy, float r, uint32_t argb)
{
    cv_fill(c, cx - r, cy - r, 2 * r, 2 * r, r, argb);
}

static void label(Canvas *c, float cx, float cy, const char *s, float px, uint32_t argb)
{
    const size_t n = strlen(s);
    cv_text(c, cx - cv_width(s, n, px) / 2, cy - cv_line(px) / 2, s, n, px, 0, argb);
}

static void draw_control(Canvas *c, TpId id, const Look *l, float cx, float cy)
{
    static const uint32_t k_face[6] = { 0xFF3E9F32, 0xFFD12A22, 0xFF1F6FD0, 0xFFF2BE12, 0xFFDADADA, 0xFF262626 };
    const float r = l->r;
    const uint32_t lit = l->pressed ? 0x40FFFFFF : 0;
    switch (tp_kind(id)) {
    case TP_FACE:
    case TP_GEM:
        disc(c, cx, cy, r * 1.15f, 0x960A0A0A);
        disc(c, cx, cy, l->pressed ? r * 0.94f : r, k_face[id]);
        disc(c, cx, cy, r, lit);
        label(c, cx, cy, tp_label(id), r * 1.1f, 0xD7101010);
        break;
    case TP_CLICK:
        disc(c, cx, cy, r * 1.15f, 0x960A0A0A);
        disc(c, cx, cy, r, 0xFF2E2E2E);
        disc(c, cx, cy, r, lit);
        label(c, cx, cy, tp_label(id), r * 0.85f, 0xDCE6E6E6);
        break;
    case TP_PILL: {
        const float hw = r * 1.5f, hh = r * 0.68f;
        cv_fill(c, cx - hw - r * 0.15f, cy - hh - r * 0.15f, 2 * hw + r * 0.3f, 2 * hh + r * 0.3f, hh + r * 0.15f,
                0x960A0A0A);
        cv_fill(c, cx - hw, cy - hh, 2 * hw, 2 * hh, hh, l->pressed ? 0xFF2A2A2A : 0xFF404040);
        label(c, cx, cy, tp_label(id), r * 0.65f, 0xE6E1E1E1);
        break;
    }
    case TP_TRIGGER:
        cv_fill(c, cx - r * 1.05f, cy - r * 0.82f, r * 2.1f, r * 1.64f, r * 0.5f,
                l->pressed ? 0xFF6A6A6A : 0xFF383838);
        label(c, cx, cy, tp_label(id), r, 0xE1EBEBEB);
        break;
    case TP_STICK: {
        disc(c, cx, cy, r, 0x2D0A0A0A);
        const float kr = r * 0.58f, travel = r - kr * 0.75f;
        const float x = cx + l->kx * travel, y = cy + l->ky * travel;
        disc(c, x, y, kr * 1.15f, 0x6E000000);
        disc(c, x, y, kr, 0xFF3C3C3C);
        disc(c, x, y, kr * 0.74f, 0xFF262626);
        disc(c, x, y, kr, lit);
        break;
    }
    case TP_CROSS: {
        disc(c, cx, cy, r, 0x2D0A0A0A);
        const float aw = r * 0.29f, al = r * 0.84f, round = aw * 0.85f;
        cv_fill(c, cx - aw, cy - al, 2 * aw, 2 * al, round, 0xFF3A3A3A);
        cv_fill(c, cx - al, cy - aw, 2 * al, 2 * aw, round, 0xFF3A3A3A);
        static const struct { unsigned bit; float dx, dy; } k_arm[4] = {
            { TP_UP, 0, -1 }, { TP_DOWN, 0, 1 }, { TP_LEFT, -1, 0 }, { TP_RIGHT, 1, 0 } };
        for (int i = 0; i < 4; i++) {
            if (l->dpad & k_arm[i].bit) {
                disc(c, cx + k_arm[i].dx * (al - aw), cy + k_arm[i].dy * (al - aw), aw * 0.8f, 0xC0000000);
            }
        }
        disc(c, cx, cy, aw * 0.75f, 0xFF262626);
        break;
    }
    case TP_JEWEL:
        disc(c, cx, cy, r * 1.1f, 0x960A0A0A);
        disc(c, cx, cy, r, 0xFF101010);
        disc(c, cx, cy, r * 0.38f, 0xFF6CC23C);
        disc(c, cx, cy, r, lit);
        break;
    }
}

static void draw_one(TpId id, const Look *l)
{
    Canvas *c = &g.c[id];
    const float b = l->r * tp_reach(tp_kind(id)), handle = tp_handle_radius(&g.pad);
    const float half = ceilf(b * 1.3f + (l->selected ? handle : 0));
    if (!cv_size(c, (int)half * 2, (int)half * 2)) {
        return;
    }
    memset(c->px, 0, (size_t)c->w * (size_t)c->h * 4);
    draw_control(c, id, l, half, half);
    if (l->opacity < 1) {               /* the whole control at once, premultiplied */
        const unsigned o = (unsigned)(l->opacity * 256);
        for (size_t i = 0; i < (size_t)c->w * (size_t)c->h * 4; i++) {
            c->px[i] = (uint8_t)((c->px[i] * o) >> 8);
        }
    }
    if (l->selected) {                  /* its box and the resize handle */
        const float t = fmaxf(2, 2 * g.pad.density);
        cv_fill(c, half - b, half - b, 2 * b, t, 0, ACCENT);
        cv_fill(c, half - b, half + b - t, 2 * b, t, 0, ACCENT);
        cv_fill(c, half - b, half - b, t, 2 * b, 0, ACCENT);
        cv_fill(c, half + b - t, half - b, t, 2 * b, 0, ACCENT);
        disc(c, half + b, half + b, handle, 0xFFFFFFFF);
        disc(c, half + b, half + b, handle - t, ACCENT);
    }
    hle_present_layer(L_PAD + (unsigned)id, c->px, (uint32_t)c->w, (uint32_t)c->h, (int)lroundf(l->cx - half),
                      (int)lroundf(l->cy - half), (uint32_t)c->w, (uint32_t)c->h);
}

/* OverlayEditorBar, at the top: the selected control's name, size and
 * opacity (or all of theirs), and the buttons in two rows. */
static void draw_bar(void)
{
    const float s = ui_scale((int)g.pad.w, (int)g.pad.h), px = 14 * s, bh = 34 * s, pad = 6 * s;
    const float w = fminf(g.pad.w - 2 * pad, 420 * s), line = cv_line(px);
    const float h = pad * 4 + line + bh * 2;
    if (!cv_size(&g.bar, (int)w, (int)h)) {
        return;
    }
    g.bar_w = (float)g.bar.w;
    g.bar_h = (float)g.bar.h;
    g.bar_x = floorf((g.pad.w - g.bar_w) / 2);
    g.bar_y = pad;
    memset(g.bar.px, 0, (size_t)g.bar.w * (size_t)g.bar.h * 4);
    cv_fill(&g.bar, 0, 0, g.bar_w, g.bar_h, 14 * s, 0xE0181818);

    const TpId sel = g.pad.selected;
    const int size = tp_scale_percent(&g.pad), opacity = tp_opacity_percent(&g.pad);
    char a[16] = "mixed", b[16] = "mixed", text[128];
    if (size >= 0) {
        snprintf(a, sizeof(a), "%d%%", size);
    }
    if (opacity >= 0) {
        snprintf(b, sizeof(b), "%d%%", opacity);
    }
    snprintf(text, sizeof(text), "%s · size %s · opacity %s",
             sel != TP_NONE ? tp_title(sel) : "All controls: tap one to move it", a, b);
    label(&g.bar, g.bar_w / 2, pad + line / 2, text, px, 0xFFFFFFFF);

    const char *const name[E_COUNT] = {
        "Smaller", "Larger", sel != TP_NONE && !g.pad.c[sel].visible ? "Show" : "Hide", "Fainter", "Clearer",
        "Reset", "Cancel", "Done" };
    const float bw = (g.bar_w - pad * 5) / 4;
    for (int i = 0; i < E_COUNT; i++) {
        const float x = pad + (float)(i % 4) * (bw + pad), y = pad * 2 + line + (float)(i / 4) * (bh + pad);
        const bool off = i == E_SHOW && (sel == TP_NONE || sel == TP_MENU);
        cv_fill(&g.bar, x, y, bw, bh, bh / 2, 0x40FFFFFF);
        label(&g.bar, x + bw / 2, y + bh / 2, name[i], px,
              off ? 0x60FFFFFF : i == E_DONE ? ACCENT : 0xFFFFFFFF);
        g.button[i].x = g.bar_x + x;
        g.button[i].y = g.bar_y + y;
        g.button[i].w = bw;
        g.button[i].h = bh;
    }
    hle_present_layer(L_BAR, g.bar.px, (uint32_t)g.bar.w, (uint32_t)g.bar.h, (int)g.bar_x, (int)g.bar_y,
                      (uint32_t)g.bar.w, (uint32_t)g.bar.h);
}

void nc_padui_tick(bool hidden)
{
    if (!g.ready) {
        return;
    }
    mode();                             /* a gamepad come or gone */
    for (int i = 0; i < TP_COUNT; i++) {
        const TpControl *c = &g.pad.c[i];
        Look l;
        memset(&l, 0, sizeof(l));       /* compared byte by byte */
        l.on = !hidden && (g.pad.editing || !tp_off(&g.pad, (TpId)i));
        if (l.on) {
            const int stick = i == TP_RIGHT_STICK;
            l.pressed = tp_pressed(&g.pad, (TpId)i);
            l.selected = g.pad.editing && g.pad.selected == i;
            l.cx = c->cx;
            l.cy = c->cy;
            l.r = c->r;
            l.opacity = c->visible ? c->opacity : 0.25f;
            if (i == TP_LEFT_STICK || i == TP_RIGHT_STICK) {
                l.kx = g.pad.stick[stick][0];
                l.ky = g.pad.stick[stick][1];
            }
            l.dpad = i == TP_DPAD ? g.pad.dpad : 0;
        }
        if (!memcmp(&l, &g.look[i], sizeof(l))) {
            continue;
        }
        g.look[i] = l;
        if (l.on) {
            draw_one((TpId)i, &l);
        } else {
            hle_present_layer(L_PAD + (unsigned)i, NULL, 0, 0, 0, 0, 0, 0);
        }
    }
    const bool bar = g.pad.editing && !hidden;
    if (bar && (g.bar_dirty || !g.bar_on)) {
        draw_bar();
        g.bar_dirty = false;
    } else if (!bar && g.bar_on) {
        hle_present_layer(L_BAR, NULL, 0, 0, 0, 0, 0, 0);
    }
    g.bar_on = bar;
}
