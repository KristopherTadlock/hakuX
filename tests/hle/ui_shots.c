/* Pictures of the Linux program's in-game menu, to look at: every box and
 * line, at a handheld's size and a television's.
 *   ui_shots <font.ttf> <folder> */
#include "native/app/ui/draw.h"

#include "stb_image_write.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static UiRun g_run;
static UiMenu m;
static const char *g_dir;

static void none(void *u) {}
static void pause_it(void *u, bool on) {}
static bool yes(void *u) { return true; }
static bool state(void *u, int s, int64_t *when)
{
    *when = 1790000000 + s * 86400;
    return s != 2 && s != 5;
}
static void slot(void *u, int s) {}
static const char *load(void *u, int s) { return NULL; }
static int cheats(void *u) { return 12; }
static const char *cheat(void *u, int i, bool *on)
{
    *on = i % 3 == 0;
    return i == 1 ? "A cheat with a name that is much longer than the box it has to fit in" : "Infinite health";
}
static void set_cheat(void *u, int i, bool on) {}
static int pads(void *u) { return 2; }
static const char *pad(void *u, int i, const char **key, int *player)
{
    *key = i ? "u:b" : "u:a";
    *player = i;
    return i ? "Xbox Wireless Controller" : "Thimsy Gamepad";
}
static const UiHost k_host = { NULL, pause_it, yes, state, slot, load, slot, yes, cheats, cheat, set_cheat, pads, pad,
                               none, yes, none, NULL, NULL, NULL };

/* The box or line over a made-up game frame. */
static void shot(const char *name, int w, int h, const Canvas *c, int x, int y, bool dim)
{
    uint8_t *px = malloc((size_t)w * (size_t)h * 3);
    for (int i = 0; i < w * h; i++) {
        const int gx = i % w, gy = i / w;
        const uint8_t bg[3] = { (uint8_t)(gx * 200 / w), (uint8_t)(90 + gy * 100 / h), (uint8_t)(160 - gx * 90 / w) };
        const int cx = gx - x, cy = gy - y;
        const uint8_t *s = cx >= 0 && cy >= 0 && cx < c->w && cy < c->h ? c->px + (cy * c->w + cx) * 4 : NULL;
        for (int k = 0; k < 3; k++) {
            const int under = dim ? bg[k] * (255 - (int)(UI_DIM >> 24)) / 255 : bg[k];
            px[i * 3 + k] = (uint8_t)(s ? s[k] + under * (255 - s[3]) / 255 : under);
        }
    }
    char p[512];
    snprintf(p, sizeof(p), "%s/%s-%dx%d.png", g_dir, name, w, h);
    stbi_write_png(p, w, h, 3, px, w * 3);
    free(px);
}

static void box(const char *name, int w, int h)
{
    static uint8_t red[160 * 120 * 3];
    for (unsigned i = 0; i < sizeof(red); i++) {
        red[i] = i % 3 ? (uint8_t)(i / 480) : 200;
    }
    UiPicture pic[UI_STATES] = { { red, 160, 120 }, { NULL, 0, 0 }, { red, 160, 120 } };
    Canvas c = { 0 };
    ui_draw_box(&c, &m, pic, w, h, NULL);
    shot(name, w, h, &c, (w - c.w) / 2, (h - c.h) / 2, true);
    cv_free(&c);
}

static void line(const char *name, UiLine kind, const char *s, int w, int h)
{
    Canvas c = { 0 };
    ui_draw_line(&c, kind, s, w, h);
    shot(name, w, h, &c, kind == UI_LINE_FPS ? 0 : (w - c.w) / 2, kind == UI_LINE_FPS ? 0 : (h - c.h) / 2, false);
    cv_free(&c);
}

static void fresh(void)
{
    ui_menu_init(&m, &k_host, &g_run);
}

/* The menu's entry n. */
static void entry(int n)
{
    fresh();
    ui_menu_key(&m, UI_MENU);
    m.box.focus = n;
    ui_menu_key(&m, UI_OK);
}

int main(int argc, char *argv[])
{
    if (argc != 3 || !cv_font_load(argv[1])) {
        fprintf(stderr, "ui_shots <font.ttf> <folder>\n");
        return 1;
    }
    g_dir = argv[2];
    static const int k_size[][2] = { { 640, 480 }, { 1920, 1080 }, { 720, 720 } };
    for (unsigned i = 0; i < 3; i++) {
        const int w = k_size[i][0], h = k_size[i][1];
        ui_run_init(&g_run);
        strcpy(g_run.states, "/s");
        g_run.library = true;
        g_run.light = i == 1;
        fresh();
        ui_menu_key(&m, UI_MENU);
        box("menu", w, h);
        entry(0);
        box("controllers", w, h);
        entry(1);
        ui_menu_key(&m, UI_DOWN);
        box("save", w, h);
        entry(2);
        m.box.focus = 7;
        box("load", w, h);
        ui_menu_key(&m, UI_DELETE);
        box("delete", w, h);
        entry(3);
        m.box.focus = 1;
        box("cheats", w, h);
        fresh();
        ui_menu_twin(&m, "192.168.1.20");
        box("twin", w, h);
        fresh();
        ui_menu_fatal(&m, 1, "has no VK_EXT_descriptor_indexing");
        box("fatal", w, h);
        fresh();
        ui_menu_loading(&m, "Loading slot 3…");
        box("loading", w, h);
        line("fps", UI_LINE_FPS, "FPS: 30  |  33.3ms avg  /  71.2ms last *", w, h);
        line("build", UI_LINE_BUILD, "Building shaders 120 / 431", w, h);
        line("toast", UI_LINE_TOAST, "Saved to slot 3", w, h);
    }
    return 0;
}
