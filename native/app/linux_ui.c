/*
 * hakuX native core, Linux's program — the in-game menu and the lines over
 * the game, on screen (linux_ui.h).
 *
 * The main thread owns the menu (ui/menu.c) and draws it into the
 * presenter's layers (vk/layers.h) when something changed. A second thread
 * does what takes long: saving a state and its picture, and reading the
 * slots' pictures.
 */
#include "native/app/linux_ui.h"
#include "native/app/app.h"
#include "native/app/linux_keys.h"
#include "native/app/linux_pad_ui.h"
#include "native/app/linux_pads.h"
#include "native/app/session.h"
#include "native/app/touch_pad.h"
#include "native/app/ui/draw.h"
#include "native/core/cheats.h"
#include "native/hle/hle_native.h"
#include "native/net/net.h"
#include "native/state/save.h"
#include "hw/xbox/hle/vk/kms_rules.h"
#include "hw/xbox/hle/vk/layers.h"
#include "hw/xbox/hle/vk/wsi.h"
#include "hw/xbox/hle/vk/wsi_kms.h"

#include "stb_image.h"
#include "stb_image_write.h"

#include <SDL3/SDL.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FPS_MS 500              /* NativeCoreActivity's times */
#define BUILD_MS 200
#define BUILD_WAIT_MS 30000
#define HELD_MAX_MS 20000
#define TOAST_MS 2000
#define CLEAN_MAX_MS 1000       /* a frame without the menu takes no longer */
#define JPEG_QUALITY 90

/* the presenter's layers, from the lowest */
/* (linux_pad_ui.c's controls after L_HELD, its editor's bar after L_BUILD) */
enum { L_HELD, L_FPS = 1 + TP_COUNT, L_BUILD, L_DIM = L_BUILD + 2, L_BOX, L_TOAST };
_Static_assert(L_TOAST + 1 == HLE_LAYERS, "the presenter's layers");

/* A state being saved, one step after another. */
typedef enum SaveStep { S_NONE, S_SAVING, S_SAVED, S_CLEAN, S_SHOT, S_DONE } SaveStep;

static struct {
    struct HleWindow *win;
    UiRun run;
    UiMenu menu;
    char hdd[512];
    void (*pause)(bool on);
    bool font;
    uint32_t w, h;              /* the window's */
    Canvas box, fps, build, toast;
    UiHits hits;                /* of the box on screen */
    uint32_t drawn_serial;
    unsigned drawn_pics, drawn_toasts;
    uint64_t toast_until, fps_at, build_at, started, build_from;
    bool build_over, held;
    int build_done, build_total;
    NcUiWant want;
    char state[600];            /* NC_UI_LOAD's */
    bool layers_off;            /* a frame without the menu, for a state's picture */
    uint32_t clean_seq;
    uint64_t clean_until;
} g_ui;

/* ---- the second thread ---- */

static struct {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    bool started;
    SaveStep step;
    int slot;
    const char *err;
    bool want_pics;
    UiPicture pic[UI_STATES];
    int64_t pic_of[UI_STATES];  /* the state it is of: when that was saved */
    unsigned pics;              /* changes with them */
    int pw, ph;                 /* a picture's size on screen */
} g_job = { .lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER };

static void slot_file(int slot, const char *ext, char *out, size_t n)
{
    snprintf(out, n, "%s/slot%d.%s", g_ui.run.states, slot, ext);
}

/* Seconds and nanoseconds in one, to tell two saves apart; 0: no file. */
static int64_t saved_at(int slot)
{
    char p[600];
    struct stat st;
    slot_file(slot, "hxs", p, sizeof(p));
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) ? (int64_t)st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec
                                                    : 0;
}

/* The picture of a slot's state, made small. px NULL: it has none. */
static UiPicture read_picture(int slot, int w, int h)
{
    char p[600];
    slot_file(slot, "jpg", p, sizeof(p));
    UiPicture out = { 0 };
    int iw, ih, comp;
    uint8_t *px = stbi_load(p, &iw, &ih, &comp, 3);
    Canvas c = { 0 };
    if (px && cv_size(&c, w, h) && (out.px = malloc((size_t)w * (size_t)h * 3))) {
        cv_picture(&c, 0, 0, w, h, px, iw, ih);
        for (int i = 0; i < w * h; i++) {
            memcpy(out.px + i * 3, c.px + i * 4, 3);
        }
        out.w = w;
        out.h = h;
    }
    cv_free(&c);
    stbi_image_free(px);
    return out;
}

/* One picture not read yet; false: they all are. Under the lock, let go
 * while it reads. */
static bool one_picture(void)
{
    for (int i = 0; i < UI_STATES; i++) {
        const int64_t at = saved_at(i + 1);
        if (!at || at == g_job.pic_of[i]) {
            continue;
        }
        const int w = g_job.pw, h = g_job.ph;
        pthread_mutex_unlock(&g_job.lock);
        const UiPicture p = read_picture(i + 1, w, h);
        pthread_mutex_lock(&g_job.lock);
        free(g_job.pic[i].px);
        g_job.pic[i] = p;
        g_job.pic_of[i] = at;
        g_job.pics++;
        return true;
    }
    return false;
}

/* The screen's picture, the state's: the frame alone is on it. */
static void take_picture(int slot)
{
    char p[600], tmp[620];
    slot_file(slot, "jpg", p, sizeof(p));
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    uint32_t w, h;
    uint8_t *px = hle_kms_read(g_ui.win, &w, &h);
    if (!px || !stbi_write_jpg(tmp, (int)w, (int)h, 3, px, JPEG_QUALITY) || rename(tmp, p) != 0) {
        nc_log("hakuX-app", "savestate: no picture of slot %d", slot);
        unlink(tmp);
        unlink(p);                      /* the state before's */
    }
    free(px);
}

static void *work(void *arg)
{
    pthread_mutex_lock(&g_job.lock);
    for (;;) {
        if (g_job.step == S_SAVING || g_job.step == S_SHOT) {
            const SaveStep s = g_job.step;
            const int slot = g_job.slot;
            pthread_mutex_unlock(&g_job.lock);
            const char *err = NULL;
            if (s == S_SAVING) {
                char p[600];
                slot_file(slot, "hxs", p, sizeof(p));
                err = nc_session_save(p);
            } else {
                take_picture(slot);
            }
            pthread_mutex_lock(&g_job.lock);
            g_job.err = err;
            g_job.step = s == S_SAVING ? S_SAVED : S_DONE;
        } else if (g_job.want_pics && g_job.step == S_NONE) {
            g_job.want_pics = one_picture();
        } else {
            pthread_cond_wait(&g_job.wake, &g_job.lock);
        }
    }
    return NULL;
}

/* Under the lock: something for the second thread. */
static void wake_worker(void)
{
    if (!g_job.started) {
        pthread_t t;
        g_job.started = pthread_create(&t, NULL, work, NULL) == 0;
        if (g_job.started) {
            pthread_detach(t);
        }
    }
    pthread_cond_signal(&g_job.wake);
}

static void set_step(SaveStep s)
{
    pthread_mutex_lock(&g_job.lock);
    g_job.step = s;
    wake_worker();
    pthread_mutex_unlock(&g_job.lock);
}

/* ---- what the menu asks (UiHost) ---- */

static void h_pause(void *u, bool on)
{
    g_ui.pause(on);
}

static bool h_states(void *u)
{
    return nc_session_states_available();
}

static bool h_state(void *u, int slot, int64_t *when)
{
    const int64_t at = saved_at(slot);
    *when = at / 1000000000;
    pthread_mutex_lock(&g_job.lock);
    if (at && at != g_job.pic_of[slot - 1] && !g_job.want_pics) {
        const float s = ui_scale((int)g_ui.w, (int)g_ui.h);
        g_job.pw = (int)(96 * s);
        g_job.ph = (int)(72 * s);
        g_job.want_pics = true;
        wake_worker();
    }
    pthread_mutex_unlock(&g_job.lock);
    return at != 0;
}

/* Every folder of path there. */
static void make_dirs(const char *path)
{
    char p[600];
    snprintf(p, sizeof(p), "%s", path);
    for (char *s = p + 1; (s = strchr(s, '/')); s++) {
        *s = 0;
        mkdir(p, 0775);
        *s = '/';
    }
    mkdir(p, 0775);
}

static void h_save(void *u, int slot)
{
    make_dirs(g_ui.run.states);
    g_job.slot = slot;                  /* (no step runs: the worker isn't reading it) */
    set_step(S_SAVING);
}

static void draw_held(const uint8_t *rgb, int iw, int ih);

static const char *h_load(void *u, int slot)
{
    char p[600];
    slot_file(slot, "hxs", p, sizeof(p));
    const char *err = nc_state_compat(p);
    if (err) {
        return err;
    }
    /* the state's frame, and "Loading slot n…", stay on screen while the
     * program starts again */
    snprintf(g_ui.state, sizeof(g_ui.state), "%s", p);
    char line[64];
    ui_menu_loading_state(line, sizeof(line), p);
    ui_menu_loading(&g_ui.menu, line);
    slot_file(slot, "jpg", p, sizeof(p));
    int w, h, comp;
    uint8_t *px = stbi_load(p, &w, &h, &comp, 3);
    draw_held(px, w, h);
    stbi_image_free(px);
    g_ui.want = NC_UI_LOAD;
    return NULL;
}

/* A slot's files go; with the last state, the copies of the game's cache the
 * states shared (blobs/) too. */
static void h_forget(void *u, int slot)
{
    char p[900];
    slot_file(slot, "hxs", p, sizeof(p));
    unlink(p);
    slot_file(slot, "jpg", p, sizeof(p));
    unlink(p);
    for (int s = 1; s <= UI_STATES; s++) {
        if (saved_at(s)) {
            return;
        }
    }
    char dir[600];
    snprintf(dir, sizeof(dir), "%s/blobs", g_ui.run.states);
    DIR *d = opendir(dir);
    for (struct dirent *e; d && (e = readdir(d));) {
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) {
            snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
            unlink(p);
        }
    }
    if (d) {
        closedir(d);
        rmdir(dir);
    }
}

static bool h_fast(void *u)
{
    return nc_session_fast_forward(!nc_session_fast());
}

static int h_cheats(void *u)
{
    return (int)nc_cheat_count();
}

static const char *h_cheat(void *u, int i, bool *on)
{
    *on = nc_cheat_on(i);
    return nc_cheat_name(i);
}

/* What the menu changed, for the app to keep (01-run-contract.md). */
static void write_changes(void)
{
    if (!g_ui.run.changes[0]) {
        return;
    }
    static char text[64 << 10];
    static UiCheat cheat[NC_CHEATS_MAX];
    const int n = (int)nc_cheat_count();
    for (int i = 0; i < n; i++) {
        cheat[i] = (UiCheat){ nc_cheat_name(i), nc_cheat_on(i) };
    }
    const size_t len = ui_changes_text(g_ui.run.player, cheat, n, text, sizeof(text));
    if (!ui_file_write(g_ui.run.changes, text, len)) {
        nc_log("hakuX-app", "menu: %s can't be written: %s", g_ui.run.changes, strerror(errno));
    }
}

/* This run starts again after another (a title's reboot, a savestate): what
 * that one's menu changed holds, though the app's files are from before. */
static char *g_kept_cheats;

static void read_changes(void)
{
    FILE *f = g_ui.run.changes[0] ? fopen(g_ui.run.changes, "rbe") : NULL;
    char *text = f ? calloc(1, 64 << 10) : NULL;
    if (text && fread(text, 1, (64 << 10) - 1, f) > 0) {
        g_kept_cheats = strdup(text);
        ui_run_parse(&g_ui.run, text);  /* its player lines */
    }
    free(text);
    if (f) {
        fclose(f);
    }
}

static void keep_cheats(void)
{
    char *save = NULL;
    for (char *l = strtok_r(g_kept_cheats, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
        if (strncmp(l, "cheat\t", 6) || (l[6] != '0' && l[6] != '1') || l[7] != '\t') {
            continue;
        }
        for (int i = 0; i < (int)nc_cheat_count(); i++) {
            const bool on = l[6] == '1';
            if (!strcmp(nc_cheat_name(i), l + 8) && nc_cheat_on(i) != on) {
                nc_cheat_set(i, on);
            }
        }
    }
    free(g_kept_cheats);
    g_kept_cheats = NULL;
}

static void h_set_cheat(void *u, int i, bool on)
{
    nc_cheat_set(i, on);
    write_changes();
}

static int h_pads(void *u)
{
    return nc_pads_count();
}

static const char *h_pad(void *u, int i, const char **key, int *player)
{
    return nc_pads_info(i, key, player);
}

static void h_players(void *u)
{
    nc_pads_assign();
    write_changes();
}

static bool h_renew(void *u)
{
    char p[600];
    snprintf(p, sizeof(p), "%s/eeprom.renew", g_ui.hdd);
    FILE *f = fopen(p, "we");
    if (!f || fclose(f) != 0) {
        return false;
    }
    nc_log("hakuX-app", "network: a new identity asked; the game starts again");
    g_ui.want = NC_UI_RESTART;
    return true;
}

static void h_exit(void *u)
{
    g_ui.want = NC_UI_EXIT;
}

static bool h_controls_shown(void *u)
{
    return nc_padui_shown();
}

static void h_controls_toggle(void *u)
{
    nc_padui_toggle();
}

static void h_controls_edit(void *u)
{
    nc_padui_edit();
}

static const UiHost k_host = {
    .controls_shown = h_controls_shown, .controls_toggle = h_controls_toggle, .controls_edit = h_controls_edit,
    .pause = h_pause, .states = h_states, .state = h_state, .save = h_save, .load = h_load, .forget = h_forget,
    .fast = h_fast, .cheats = h_cheats, .cheat = h_cheat, .set_cheat = h_set_cheat, .pads = h_pads, .pad = h_pad,
    .players = h_players, .renew = h_renew, .exit = h_exit };

/* ---- drawing ---- */

static void put(unsigned layer, const Canvas *c, int x, int y)
{
    hle_present_layer(layer, c->px, (uint32_t)c->w, (uint32_t)c->h, x, y, (uint32_t)c->w, (uint32_t)c->h);
}

static void off(unsigned layer)
{
    hle_present_layer(layer, NULL, 0, 0, 0, 0, 0, 0);
}

/* The frame held over the whole window until the game shows its own: on
 * black, or (rgb NULL) black alone. */
static void draw_held(const uint8_t *rgb, int iw, int ih)
{
    static const uint8_t k_black[4] = { 0, 0, 0, 255 };
    uint8_t *px = rgb ? malloc((size_t)iw * (size_t)ih * 4) : NULL;
    for (int i = 0; px && i < iw * ih; i++) {
        memcpy(px + i * 4, rgb + i * 3, 3);
        px[i * 4 + 3] = 255;
    }
    if (px) {
        hle_present_layer(L_HELD, px, (uint32_t)iw, (uint32_t)ih, 0, 0, g_ui.w, g_ui.h);
    } else {
        hle_present_layer(L_HELD, k_black, 1, 1, 0, 0, g_ui.w, g_ui.h);
    }
    free(px);
    g_ui.held = true;
}

static void draw_menu(void)
{
    static const uint8_t k_dim[4] = { 0, 0, 0, UI_DIM >> 24 };
    UiPicture pic[UI_STATES];
    pthread_mutex_lock(&g_job.lock);    /* the pictures stay while they are drawn */
    memcpy(pic, g_job.pic, sizeof(pic));
    g_ui.drawn_pics = g_job.pics;
    const bool any = !g_ui.layers_off && ui_draw_box(&g_ui.box, &g_ui.menu, pic, (int)g_ui.w, (int)g_ui.h,
                                                   &g_ui.hits);
    pthread_mutex_unlock(&g_job.lock);
    g_ui.drawn_serial = g_ui.menu.serial;
    if (!any) {
        off(L_DIM);
        off(L_BOX);
        return;
    }
    hle_present_layer(L_DIM, k_dim, 1, 1, 0, 0, g_ui.w, g_ui.h);
    put(L_BOX, &g_ui.box, ((int)g_ui.w - g_ui.box.w) / 2, ((int)g_ui.h - g_ui.box.h) / 2);
}

static void fps_line(void)
{
    static char s_was[96];
    char line[96];
    float fps, avg, last;
    nc_present_stats(&fps, &avg, &last);
    if (!nc_present_shown()) {
        snprintf(line, sizeof(line), "FPS: --");
    } else {
        snprintf(line, sizeof(line), "FPS: %.0f  |  %.1fms avg  /  %.1fms last%s", fps, avg, last,
                 avg > 0 && last > 2 * avg ? " *" : "");
    }
    if (strcmp(line, s_was)) {
        snprintf(s_was, sizeof(s_was), "%s", line);
        ui_draw_line(&g_ui.fps, UI_LINE_FPS, line, (int)g_ui.w, (int)g_ui.h);
        put(L_FPS, &g_ui.fps, 0, 0);
    }
}

/* "Building shaders n / N" while the core builds the game's cached ones,
 * in the loading box when there is one. */
static void build_line(uint64_t now)
{
    uint32_t done, total;
    nc_hle_pipeline_progress(&done, &total);
    if ((int)done == g_ui.build_done && (int)total == g_ui.build_total) {
        g_ui.build_over = !total && now - g_ui.started > BUILD_WAIT_MS;
        return;
    }
    g_ui.build_over = !total;           /* it was on, and is done */
    g_ui.build_done = (int)done;
    g_ui.build_total = (int)total;
    char line[64];
    snprintf(line, sizeof(line), "Building shaders %u / %u", done, total);
    if (g_ui.menu.loading[0]) {
        if (!total) {
            ui_menu_loading_state(line, sizeof(line), g_ui.state);
        }
        ui_menu_loading(&g_ui.menu, line);
        off(L_BUILD);
    } else if (total) {
        ui_draw_line(&g_ui.build, UI_LINE_BUILD, line, (int)g_ui.w, (int)g_ui.h);
        put(L_BUILD, &g_ui.build, ((int)g_ui.w - g_ui.build.w) / 2, ((int)g_ui.h - g_ui.build.h) / 2);
    } else {
        off(L_BUILD);
    }
}

/* ---- saving, a step at a time ---- */

static void save_step(uint64_t now)
{
    pthread_mutex_lock(&g_job.lock);
    const SaveStep s = g_job.step;
    const char *err = g_job.err;
    const int slot = g_job.slot;
    pthread_mutex_unlock(&g_job.lock);
    if (s == S_SAVED && err) {
        set_step(S_NONE);
        ui_menu_saved(&g_ui.menu, slot, err);
    } else if (s == S_SAVED) {          /* the frame the state shows, with nothing over it */
        g_ui.layers_off = true;
        draw_menu();
        off(L_FPS);
        off(L_TOAST);
        g_ui.clean_seq = hle_present_layers_set();
        g_ui.clean_until = now + CLEAN_MAX_MS;
        set_step(S_CLEAN);
    } else if (s == S_CLEAN && (hle_present_layers_shown() == g_ui.clean_seq || now >= g_ui.clean_until)) {
        set_step(S_SHOT);
    } else if (s == S_DONE) {
        set_step(S_NONE);
        g_ui.layers_off = false;
        if (g_ui.fps.px) {
            put(L_FPS, &g_ui.fps, 0, 0);
        }
        ui_menu_saved(&g_ui.menu, slot, NULL);
    }
}

/* ---- the program's side ---- */

static bool load_font(void)
{
    const char *env = getenv("HAKUX_FONT");
    if (env && *env) {
        return cv_font_load(env);
    }
    char p[600];
    const ssize_t n = readlink("/proc/self/exe", p, sizeof(p) - 64);
    if (n <= 0) {
        return false;
    }
    p[n] = 0;
    char *cut = strrchr(p, '/');        /* <top>/lib/hakux-game */
    *cut = 0;
    cut = strrchr(p, '/');
    strcpy(cut ? cut : p, "/share/hakux/fonts/ui.ttf");
    return cv_font_load(p);
}

void nc_ui_start(struct HleWindow *win, const char *runfile, const char *hdd, const char *state,
                 void (*pause)(bool on))
{
    g_ui.win = win;
    g_ui.pause = pause;
    g_ui.started = SDL_GetTicks();
    snprintf(g_ui.hdd, sizeof(g_ui.hdd), "%s", hdd);
    ui_run_init(&g_ui.run);
    if (runfile && !ui_run_load(&g_ui.run, runfile)) {
        nc_log("hakuX-app", "menu: %s can't be read: %s", runfile, strerror(errno));
    }
    read_changes();
    ui_menu_init(&g_ui.menu, &k_host, &g_ui.run);
    g_ui.font = load_font();
    if (!g_ui.font) {
        nc_log("hakuX-app", "menu: no font (HAKUX_FONT, or share/hakux/fonts/ui.ttf): no menu");
    }
    if (!win) {
        return;
    }
    hle_wsi_size(win, &g_ui.w, &g_ui.h);
    nc_padui_start(g_ui.w, g_ui.h, hdd);
    if (state) {
        char p[600], line[64];
        snprintf(g_ui.state, sizeof(g_ui.state), "%s", state);
        ui_menu_loading_state(line, sizeof(line), state);
        ui_menu_loading(&g_ui.menu, line);
        snprintf(p, sizeof(p), "%s", state);
        char *dot = strrchr(p, '.');
        if (dot && !strcmp(dot, ".hxs")) {
            strcpy(dot, ".jpg");
        }
        int w = 0, h = 0, comp;
        uint8_t *px = stbi_load(p, &w, &h, &comp, 3);
        draw_held(px, w, h);
        stbi_image_free(px);
    } else if (hle_kms_held(win)) {     /* the title's reboot: the frame it left */
        uint32_t w, h;
        uint8_t *px = hle_kms_read(win, &w, &h);
        if (px) {
            draw_held(px, (int)w, (int)h);
        }
        free(px);
    }
}

const UiRun *nc_ui_run(void)
{
    return &g_ui.run;
}

bool nc_ui_open(void)
{
    return ui_menu_open(&g_ui.menu);
}

void nc_ui_key(UiKey k)
{
    if (nc_padui_editing()) {           /* as Android's back: the editor, dropped */
        if (k == UI_BACK || k == UI_MENU) {
            nc_padui_cancel();
        }
        return;
    }
    if (g_ui.font && g_ui.want == NC_UI_NOTHING) {
        ui_menu_key(&g_ui.menu, k);
    }
}

void nc_ui_touch(int finger, UiTouch t, float x, float y)
{
    if (!g_ui.font || g_ui.want != NC_UI_NOTHING || !g_ui.w) {
        return;
    }
    const float raw_x = x, raw_y = y;
    ui_touch_turn(ui_touch_quarters(kms_turn(getenv("THIMSY_PANEL_ROTATION")), nc_keys_touch_wide(),
                                    g_ui.w > g_ui.h),
                  &x, &y);
    x *= (float)g_ui.w;
    y *= (float)g_ui.h;
    static bool s_logged;
    if (!s_logged) {                    /* a wrong turn shows here */
        s_logged = true;
        nc_log("hakuX-app", "touch: the first at %.2f %.2f of the screen, %.0f %.0f of the picture", raw_x, raw_y, x,
               y);
    }
    if (!nc_ui_open()) {                /* the on-screen controls, and the swipe up */
        if (nc_padui_touch(finger, (int)t, x, y)) {
            nc_ui_key(UI_MENU);
        }
    } else if (finger == 0) {
        ui_menu_touch(&g_ui.menu, &g_ui.hits, t, x - (float)(((int)g_ui.w - g_ui.box.w) / 2),
                      y - (float)(((int)g_ui.h - g_ui.box.h) / 2));
    }
}

void nc_ui_tick(void)
{
    if (g_kept_cheats && nc_session_state() == NC_SESSION_RUNNING) {
        keep_cheats();
    }
    if (nc_ui_open()) {
        nc_padui_release();
    }
    nc_padui_tick(g_ui.layers_off);
    if (!g_ui.font) {
        return;
    }
    const uint64_t now = SDL_GetTicks();
    save_step(now);
    if (now >= g_ui.fps_at) {
        g_ui.fps_at = now + FPS_MS;
        if (g_ui.run.fps && !g_ui.layers_off) {
            fps_line();
        }
        char v[64];
        if (nc_net_take_twin(v, sizeof(v))) {
            nc_log("hakuX-app", "network: the console at %s has this one's identity", v);
            ui_menu_twin(&g_ui.menu, v);
        }
        int slot, n = 0;                /* debug: as the menu's, for scripted runs */
        if (nc_session_take_state_request(v, sizeof(v)) && !nc_ui_open() && g_ui.run.states[0] &&
            nc_session_states_available()) {
            if (sscanf(v, "save:%d%n", &slot, &n) == 1 && !v[n] && slot >= 1 && slot <= UI_STATES) {
                h_save(NULL, slot);
            } else if (sscanf(v, "load:%d%n", &slot, &n) == 1 && !v[n] && slot >= 1 && slot <= UI_STATES &&
                       saved_at(slot)) {
                h_load(NULL, slot);
            }
        }
    }
    if (!g_ui.build_over && now >= g_ui.build_at) {
        g_ui.build_at = now + BUILD_MS;
        build_line(now);
    }
    if (g_ui.held && g_ui.want == NC_UI_NOTHING && (nc_present_shown() || now - g_ui.started > HELD_MAX_MS)) {
        g_ui.held = false;
        off(L_HELD);
        ui_menu_loading(&g_ui.menu, NULL);
    }
    if (g_ui.menu.toasts != g_ui.drawn_toasts && !g_ui.layers_off) {
        g_ui.drawn_toasts = g_ui.menu.toasts;
        g_ui.toast_until = now + TOAST_MS;
        ui_draw_line(&g_ui.toast, UI_LINE_TOAST, g_ui.menu.toast, (int)g_ui.w, (int)g_ui.h);
        put(L_TOAST, &g_ui.toast, ((int)g_ui.w - g_ui.toast.w) / 2,
            (int)g_ui.h - g_ui.toast.h - (int)(32 * ui_scale((int)g_ui.w, (int)g_ui.h)));
    } else if (g_ui.toast_until && now >= g_ui.toast_until) {
        g_ui.toast_until = 0;
        off(L_TOAST);
    }
    pthread_mutex_lock(&g_job.lock);
    const bool pics = g_job.pics != g_ui.drawn_pics;
    pthread_mutex_unlock(&g_job.lock);
    if (g_ui.menu.serial != g_ui.drawn_serial || (pics && nc_ui_open())) {
        draw_menu();
        if (g_ui.want == NC_UI_LOAD) {
            g_ui.clean_seq = hle_present_layers_set();
            g_ui.clean_until = now + CLEAN_MAX_MS;
        }
    }
}

NcUiWant nc_ui_wants(void)
{
    if (g_ui.want == NC_UI_LOAD &&      /* once its picture is on screen */
        (g_ui.menu.serial != g_ui.drawn_serial ||
         (hle_present_layers_shown() != g_ui.clean_seq && SDL_GetTicks() < g_ui.clean_until))) {
        return NC_UI_NOTHING;
    }
    return g_ui.want;
}

const char *nc_ui_state(void)
{
    return g_ui.state;
}

bool nc_ui_fatal(int kind, const char *why, bool (*poll)(void))
{
    Canvas all = { 0 };
    if (!g_ui.font || !g_ui.win || !cv_size(&all, (int)g_ui.w, (int)g_ui.h)) {
        return false;
    }
    const UiPicture none[UI_STATES] = { 0 };
    g_ui.want = NC_UI_NOTHING;
    ui_menu_fatal(&g_ui.menu, kind, why);
    bool ok = true;
    g_ui.drawn_serial = g_ui.menu.serial - 1;
    while (ok && g_ui.want == NC_UI_NOTHING) {
        if (g_ui.drawn_serial != g_ui.menu.serial) {
            g_ui.drawn_serial = g_ui.menu.serial;
            const Canvas *b = &g_ui.box;
            ui_draw_box(&g_ui.box, &g_ui.menu, none, all.w, all.h, &g_ui.hits);
            const int x = (all.w - b->w) / 2, y = (all.h - b->h) / 2;
            for (int i = 0; i < b->h; i++) {
                memcpy(all.px + ((size_t)(y + i) * (size_t)all.w + (size_t)x) * 4,
                       b->px + (size_t)i * (size_t)b->w * 4, (size_t)b->w * 4);
            }
            ok = hle_kms_show(g_ui.win, all.px);
        }
        if (!poll()) {
            break;
        }
    }
    cv_free(&all);
    return ok;
}
