/*
 * hakuX native core, Linux's in-game menu — the menu's boxes and the lines
 * over the game, drawn (draw.h). They look like the Android app's dialogs:
 * Material's light or dark surface, hakuX's green.
 */
#include "native/app/ui/draw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct Look {
    uint32_t surface, text, sub, focus, accent, empty;
} Look;

static const Look k_dark = { 0xFF2B2D2B, 0xFFF1F1F1, 0xB3FFFFFF, 0x3381C784, 0xFF81C784, 0xFF444444 };
static const Look k_light = { 0xFFFFFFFF, 0xFF1C1C1C, 0x99000000, 0x332E7D32, 0xFF2E7D32, 0xFF444444 };

float ui_scale(int w, int h)
{
    const float s = fminf((float)h, (float)w * 0.75f) / 400.0f;
    return s < 1.0f ? 1.0f : s;
}

typedef struct Lines {
    float h;                    /* all of it */
    int n;
} Lines;

/* s in lines no wider than max, from y: drawn, or (c NULL) only measured. */
static Lines text_lines(Canvas *c, float x, float y, const char *s, float px, float max, uint32_t col)
{
    Lines l = { 0, 0 };
    while (s) {
        const char *next;
        const size_t n = cv_break(s, px, max, &next);
        if (c) {
            cv_text(c, x, y + l.h, s, n, px, 0, col);
        }
        l.h += cv_line(px);
        l.n++;
        s = next;
    }
    return l;
}

/* The first row shown, for the one in focus to be in view with its neighbours. */
static int first_row(int focus, int n, int fit)
{
    int first = focus - fit / 2;
    first = first > n - fit ? n - fit : first;
    return first < 0 ? 0 : first;
}

static void row(Canvas *c, const Look *k, const UiMenu *m, const UiItem *it, bool focus, float x, float y, float w,
                float h, float s, const UiPicture *pic, float del)
{
    if (focus) {
        cv_fill(c, x, y, w, h, 0, k->focus);
        cv_fill(c, x, y, 4 * s, h, 0, k->accent);
    }
    float tx = x + 24 * s;
    const float px = 16 * s;
    if (it->slot) {
        const float pw = 96 * s, ph = 72 * s, py = y + (h - ph) / 2;
        tx = x + 16 * s;
        cv_fill(c, tx, py, pw, ph, 0, k->empty);
        const UiPicture *p = &pic[it->slot - 1];
        if (it->when && p->px) {
            cv_picture(c, (int)tx, (int)py, (int)pw, (int)ph, p->px, p->w, p->h);
        }
        tx += pw + 16 * s;
        char when[64] = "Empty";
        const time_t t = (time_t)it->when;
        struct tm tm;
        if (it->when && localtime_r(&t, &tm)) {
            strftime(when, sizeof(when), "%b %-d, %Y %H:%M", &tm);
        }
        if (del > 0 && it->when) {      /* Android's row's delete button */
            cv_text(c, x + w - del / 2 - cv_width("×", strlen("×"), px) / 2, y + (h - cv_line(px)) / 2, "×",
                    strlen("×"), px, 0, k->sub);
        }
        const float ty = y + (h - 2 * cv_line(px)) / 2, max = x + w - del - tx - 16 * s;
        cv_text(c, tx, ty, it->text, strlen(it->text), px, max, k->text);
        cv_text(c, tx, ty + cv_line(px), when, strlen(when), px, max, k->sub);
        return;
    }
    if (it->check >= 0) {
        const float b = 18 * s, by = y + (h - b) / 2;
        cv_fill(c, tx, by, b, b, 2 * s, it->check ? k->accent : k->sub);
        cv_fill(c, tx + 2 * s, by + 2 * s, b - 4 * s, b - 4 * s, 1 * s, k->surface);
        if (it->check) {
            cv_fill(c, tx + 5 * s, by + 5 * s, b - 10 * s, b - 10 * s, 1 * s, k->accent);
        }
        tx += b + 20 * s;
    }
    cv_text(c, tx, y + (h - cv_line(px)) / 2, it->text, strlen(it->text), px, x + w - tx - 16 * s, k->text);
}

static void buttons(Canvas *c, const Look *k, const UiBox *b, float right, float y, float h, float s, UiHits *hits)
{
    const float px = 14 * s;
    float x = right;
    for (int i = b->nbutton - 1; i >= 0; i--) {
        const float w = cv_width(b->button[i], strlen(b->button[i]), px) + 24 * s;
        x -= w;
        if (hits && i < 2) {
            hits->button_x[i] = x;
            hits->button_w[i] = w;
        }
        if (b->focus == b->n + i) {
            cv_fill(c, x, y, w, h, 6 * s, k->focus);
            cv_fill(c, x + 6 * s, y + h - 3 * s, w - 12 * s, 2 * s, 0, k->accent);
        }
        cv_text(c, x + 12 * s, y + (h - cv_line(px)) / 2, b->button[i], strlen(b->button[i]), px, 0, k->accent);
        x -= 8 * s;
    }
}

bool ui_draw_box(Canvas *c, const UiMenu *m, const UiPicture pic[UI_STATES], int win_w, int win_h,
                 UiHits *hits)
{
    if (hits) {
        *hits = (UiHits){ .kind = UI_BOX_NONE };
    }
    const Look *k = m->run->light ? &k_light : &k_dark;
    const float s = ui_scale(win_w, win_h), margin = 16 * s, pad = 24 * s;
    UiBox line = { 0 };
    const UiBox *b = &m->box;
    if (!ui_menu_open(m)) {
        if (!m->loading[0]) {
            return false;
        }
        line.kind = UI_BOX_BUSY;
        line.focus = -1;
        snprintf(line.text, sizeof(line.text), "%s", m->loading);
        b = &line;
    }
    const bool states = b->kind == UI_BOX_SAVE || b->kind == UI_BOX_LOAD;
    const float w = fminf((states || b->text[0] ? 420 : 340) * s, (float)win_w - 2 * margin), in = w - 2 * pad;
    const float title_px = 20 * s, text_px = 15 * s;
    const float title_h = b->title[0] ? text_lines(NULL, 0, 0, b->title, title_px, in, 0).h + 12 * s : 0;
    const float text_h = b->text[0] ? text_lines(NULL, 0, 0, b->text, text_px, in, 0).h + 12 * s : 0;
    const float top = b->title[0] || b->text[0] ? 20 * s : 8 * s;
    const float bar = b->nbutton ? 52 * s : 12 * s, row_h = (states ? 88 : 48) * s;
    /* Load state's X, named under its list */
    const char *hint = b->kind == UI_BOX_LOAD ? "X: Delete" : NULL;
    const float room = (float)win_h - 2 * margin - top - title_h - text_h - bar;
    int fit = (int)(room / row_h);
    fit = fit < 1 ? 1 : fit > b->n ? b->n : fit;
    const float h = top + title_h + text_h + (float)fit * row_h + bar;
    const float x = 0;
    float y = 0;
    if (!cv_size(c, (int)ceilf(w), (int)ceilf(h))) {
        return false;
    }
    cv_fill(c, x, y, w, h, 12 * s, k->surface);
    const float bottom = y + h;
    y += top;
    if (b->title[0]) {
        text_lines(c, x + pad, y, b->title, title_px, in, k->text);
        y += title_h;
    }
    if (b->text[0]) {
        text_lines(c, x + pad, y, b->text, text_px, in, k->text);
        y += text_h;
    }
    const int first = first_row(b->focus < b->n ? b->focus : b->n - 1, b->n, fit);
    if (hits) {
        *hits = (UiHits){ .kind = b->kind, .w = w, .h = h, .first = first, .fit = fit, .rows_y = y, .row_h = row_h,
                          .delete_w = b->kind == UI_BOX_LOAD ? 56 * s : 0,
                          .button_y = bottom - 8 * s - 36 * s, .button_h = 36 * s };
    }
    for (int i = 0; i < fit; i++) {
        row(c, k, m, &m->item[first + i], b->focus == first + i, x, y, w, row_h, s, pic,
            b->kind == UI_BOX_LOAD ? 56 * s : 0);
        y += row_h;
    }
    if (fit < b->n) {                   /* where the rows shown are among them all */
        const float th = (float)fit * row_h, bh = th * (float)fit / (float)b->n;
        cv_fill(c, x + w - 5 * s, y - th + (th - bh) * (float)first / (float)(b->n - fit), 3 * s, bh, 1.5f * s, k->sub);
    }
    const float bh = 36 * s;
    if (hint) {
        cv_text(c, x + pad, bottom - 8 * s - bh + (bh - cv_line(13 * s)) / 2, hint, strlen(hint), 13 * s, 0, k->sub);
    }
    buttons(c, k, b, x + w - 12 * s, bottom - 8 * s - bh, bh, s, hits);
    return true;
}

void ui_draw_line(Canvas *c, UiLine kind, const char *str, int win_w, int win_h)
{
    const float s = ui_scale(win_w, win_h);
    const float px = (kind == UI_LINE_FPS ? 11 : 14) * s, ph = (kind == UI_LINE_FPS ? 6 : 12) * s;
    const float pv = (kind == UI_LINE_FPS ? 3 : kind == UI_LINE_BUILD ? 6 : 10) * s;
    const float max = (float)win_w - 2 * ph;
    const float tw = fminf(cv_width(str, strlen(str), px), max);
    if (!cv_size(c, (int)ceilf(tw + 2 * ph), (int)ceilf(cv_line(px) + 2 * pv))) {
        return;
    }
    cv_fill(c, 0, 0, (float)c->w, (float)c->h, kind == UI_LINE_TOAST ? (float)c->h / 2 : 0,
            kind == UI_LINE_FPS ? 0x64000000 : kind == UI_LINE_BUILD ? 0x8C000000 : 0xE6303030);
    cv_text(c, ph + s, pv + s, str, strlen(str), px, max, 0xC0000000);     /* its shadow */
    cv_text(c, ph, pv, str, strlen(str), px, max, 0xFFFFFFFF);
}
