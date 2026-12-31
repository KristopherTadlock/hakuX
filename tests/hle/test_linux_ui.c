/* The Linux program's in-game menu without a game or a screen: what each
 * choice does (native/app/ui/menu.c), the files it shares with the app
 * (runfile.c), and a controller's mapping (native/app/pad_map.c). */
#include "hle_test.h"
#include "native/app/ui/menu.h"

#include <stdlib.h>

/* ---- a game to have a menu over ---- */

static struct {
    bool states, there[UI_STATES + 1], fast, paused, exited, renewed, renew_ok;
    int saved, loaded, ncheat, pads, told_players;
    bool cheat[2];
    const char *load_err;
} g;
static UiRun g_run;
static UiMenu m;

static void f_pause(void *u, bool on) { g.paused = on; }
static bool f_states(void *u) { return g.states; }
static bool f_state(void *u, int s, int64_t *when)
{
    *when = g.there[s] ? 1000 + s : 0;
    return g.there[s];
}
static void f_save(void *u, int s) { g.saved = s; }
static const char *f_load(void *u, int s)
{
    g.loaded = s;
    return g.load_err;
}
static void f_forget(void *u, int s) { g.there[s] = false; }
static bool f_fast(void *u) { return g.fast = !g.fast; }
static int f_cheats(void *u) { return g.ncheat; }
static const char *f_cheat(void *u, int i, bool *on)
{
    *on = g.cheat[i];
    return i ? "Ammo" : "Health";
}
static void f_set_cheat(void *u, int i, bool on) { g.cheat[i] = on; }
static int f_pads(void *u) { return g.pads; }
static const char *f_pad(void *u, int i, const char **key, int *player)
{
    *key = i ? "u:b" : "u:a";
    *player = i;
    return i ? "Pad B" : "Pad A";
}
static void f_players(void *u) { g.told_players++; }
static bool f_renew(void *u) { return g.renewed = true, g.renew_ok; }
static void f_exit(void *u) { g.exited = true; }

static const UiHost k_host = {
    .pause = f_pause, .states = f_states, .state = f_state, .save = f_save, .load = f_load, .forget = f_forget,
    .fast = f_fast, .cheats = f_cheats, .cheat = f_cheat, .set_cheat = f_set_cheat, .pads = f_pads, .pad = f_pad,
    .players = f_players, .renew = f_renew, .exit = f_exit };

static void game(void)
{
    memset(&g, 0, sizeof(g));
    g.states = true;
    g.pads = 2;
    ui_run_init(&g_run);
    strcpy(g_run.states, "/states");
    ui_menu_init(&m, &k_host, &g_run);
}

/* The menu, down to the entry with that text. false: it has none. */
static bool open_at(const char *text)
{
    ui_menu_key(&m, UI_MENU);
    for (int i = 0; i < m.box.n; i++) {
        if (!strcmp(m.item[i].text, text)) {
            m.box.focus = i;
            return true;
        }
    }
    return false;
}

/* Save state, load state and fast forward without the menu */
static void hotkeys(void)
{
    game();
    ui_menu_key(&m, UI_LOAD);                              /* nothing saved yet */
    HT_CHECK(!g.loaded && !ui_menu_open(&m) && !strcmp(m.toast, "No state in slot 10 yet."));
    ui_menu_key(&m, UI_SAVE);
    HT_CHECK(g.saved == UI_HOT_SLOT && g.paused && m.box.kind == UI_BOX_BUSY);
    g.saved = 0;
    ui_menu_key(&m, UI_SAVE);                              /* again while it saves */
    ui_menu_key(&m, UI_LOAD);
    HT_CHECK(!g.saved && !g.loaded);
    ui_menu_saved(&m, UI_HOT_SLOT, NULL);
    HT_CHECK(!ui_menu_open(&m) && !g.paused && !strcmp(m.toast, "Saved to slot 10"));
    g.there[UI_HOT_SLOT] = true;
    ui_menu_key(&m, UI_LOAD);
    HT_CHECK(g.loaded == UI_HOT_SLOT && !ui_menu_open(&m));
    g.load_err = "Another game's.";
    ui_menu_key(&m, UI_LOAD);
    HT_CHECK(m.box.kind == UI_BOX_MESSAGE && !strcmp(m.box.text, "Another game's."));
    ui_menu_key(&m, UI_BACK);
    ui_menu_key(&m, UI_FAST);
    HT_CHECK(g.fast && !strcmp(m.toast, "Fast forward on"));
    ui_menu_key(&m, UI_FAST);
    HT_CHECK(!g.fast && !strcmp(m.toast, "Fast forward off"));
    ui_menu_key(&m, UI_MENU);                              /* over the menu they do nothing */
    ui_menu_key(&m, UI_FAST);
    ui_menu_key(&m, UI_SAVE);
    HT_CHECK(!g.fast && !g.saved && m.box.kind == UI_BOX_MENU);
    ui_menu_key(&m, UI_BACK);
    g.states = false;                                      /* a title whose state can't be saved */
    ui_menu_key(&m, UI_SAVE);
    HT_CHECK(!g.saved && !ui_menu_open(&m) && !strcmp(m.toast, "This game's state can't be saved now."));
}

/* A box 400 x 400 with rows of 50 from y = 100 and two buttons at the bottom,
 * as draw.c would say it. */
static UiHits hits(int first, int fit)
{
    return (UiHits){ .kind = m.box.kind, .w = 400, .h = 400, .first = first, .fit = fit, .rows_y = 100, .row_h = 50,
                     .button_x = { 200, 300 }, .button_w = { 80, 80 }, .button_y = 350, .button_h = 36 };
}

static void press(const UiHits *h, float x, float y)
{
    ui_menu_touch(&m, h, UI_TOUCH_DOWN, x, y);
    ui_menu_touch(&m, h, UI_TOUCH_UP, x, y);
}

static void touch(void)
{
    game();
    UiHits h = hits(0, 4);
    press(&h, 20, 110);                                 /* nothing open */
    HT_CHECK(!ui_menu_open(&m));
    ui_menu_key(&m, UI_MENU);
    h = hits(0, m.box.n);
    press(&h, 20, 20);                                  /* the title: nothing */
    HT_CHECK(m.box.kind == UI_BOX_MENU);
    press(&h, -5, 20);                                  /* outside: back */
    HT_CHECK(!ui_menu_open(&m) && !g.paused);
    ui_menu_key(&m, UI_MENU);
    h = hits(0, m.box.n);
    press(&h, 20, 100 + 50 * 1 + 10);                   /* the second row: Save state */
    HT_CHECK(m.box.kind == UI_BOX_SAVE);
    h = hits(0, 4);
    ui_menu_touch(&m, &h, UI_TOUCH_DOWN, 20, 260);      /* a drag up two rows scrolls, saving nothing */
    ui_menu_touch(&m, &h, UI_TOUCH_MOVE, 20, 160);
    ui_menu_touch(&m, &h, UI_TOUCH_UP, 20, 160);
    HT_CHECK(!g.saved && m.box.kind == UI_BOX_SAVE && m.box.focus == 2 + 4 / 2);
    ui_menu_touch(&m, &h, UI_TOUCH_DOWN, 20, 110);      /* off the row before lifting */
    ui_menu_touch(&m, &h, UI_TOUCH_UP, 20, 170);
    HT_CHECK(!g.saved);
    h = hits(2, 4);
    press(&h, 20, 110);                                  /* the first row shown */
    HT_CHECK(g.saved == 3);

    game();
    g.there[1] = true;
    HT_CHECK(open_at("Load state"));
    ui_menu_key(&m, UI_OK);
    h = hits(0, 4);
    h.delete_w = 60;
    press(&h, 370, 110);                                /* its delete button */
    HT_CHECK(m.box.kind == UI_BOX_DELETE && !g.loaded);
    h = hits(0, 0);
    press(&h, 320, 360);                                /* the main button */
    HT_CHECK(!g.there[1]);

    HT_CHECK(ui_touch_quarters(1, true, true) == 0);       /* the RG ARC-D: already the picture's */
    HT_CHECK(ui_touch_quarters(1, false, true) == 1);      /* the panel's: turned */

    float x = 0.25f, y = 0.1f;
    ui_touch_turn(1, &x, &y);
    HT_CHECK(x == 0.1f && y == 0.75f);
    x = 0.25f, y = 0.1f;
    ui_touch_turn(3, &x, &y);
    HT_CHECK(x == 0.9f && y == 0.25f);
}

static bool g_shown, g_edited;
static bool f_controls_shown(void *u) { return g_shown; }
static void f_controls_toggle(void *u) { g_shown = !g_shown; }
static void f_controls_edit(void *u) { g_edited = true; }

/* The on-screen controls' entries, when there are any. */
static void controls_entries(void)
{
    UiHost host = k_host;
    host.controls_shown = f_controls_shown;
    host.controls_toggle = f_controls_toggle;
    host.controls_edit = f_controls_edit;
    game();
    ui_menu_init(&m, &host, &g_run);
    HT_CHECK(open_at("Show on-screen controls"));
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g_shown && !ui_menu_open(&m) && !g.paused);
    HT_CHECK(open_at("Edit on-screen controls"));
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g_edited && !ui_menu_open(&m));
}

static void menu_entries(void)
{
    game();
    HT_CHECK(open_at("Exit") && g.paused && m.box.n == 4);
    HT_CHECK(!open_at("Cheats"));                          /* (UI_MENU closed it) */
    HT_CHECK(!ui_menu_open(&m) && !g.paused);
    g_run.library = true;
    g.ncheat = 1;
    g.states = false;                                      /* a title that isn't push-buffer's */
    HT_CHECK(open_at("Cheats") && m.box.n == 3);
    ui_menu_key(&m, UI_BACK);
    HT_CHECK(open_at("Exit to library"));
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.exited);
    game();
    g_run.states[0] = 0;                                   /* started without the app: none kept */
    HT_CHECK(!open_at("Save state"));
}

static void focus_moves(void)
{
    game();
    ui_menu_key(&m, UI_DOWN);                              /* no menu: the game's */
    HT_CHECK(!ui_menu_open(&m));
    ui_menu_key(&m, UI_MENU);
    HT_CHECK(m.box.focus == 0);
    ui_menu_key(&m, UI_UP);
    HT_CHECK(m.box.focus == 0);
    for (int i = 0; i < 9; i++) {
        ui_menu_key(&m, UI_DOWN);
    }
    HT_CHECK(m.box.focus == m.box.n);                      /* Resume, under the entries */
    ui_menu_key(&m, UI_UP);
    HT_CHECK(m.box.focus == m.box.n - 1);
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(!ui_menu_open(&m) && !g.paused);
}

static void saving(void)
{
    game();
    open_at("Save state");
    ui_menu_key(&m, UI_OK);
    HT_CHECK(m.box.kind == UI_BOX_SAVE && m.box.n == UI_STATES && m.item[0].when == 0);
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.saved == 2 && m.box.kind == UI_BOX_BUSY && g.paused);
    ui_menu_key(&m, UI_BACK);                              /* not to be left half way */
    HT_CHECK(m.box.kind == UI_BOX_BUSY);
    ui_menu_saved(&m, 2, NULL);
    HT_CHECK(!ui_menu_open(&m) && !g.paused && m.toasts == 1);
    HT_EQ_STR(m.toast, "Saved to slot 2");
    open_at("Save state");
    ui_menu_key(&m, UI_OK);
    ui_menu_key(&m, UI_OK);
    ui_menu_saved(&m, 1, "no space");
    HT_CHECK(m.box.kind == UI_BOX_MESSAGE && g.paused && m.toasts == 1);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(!g.paused);
}

static void loading(void)
{
    game();
    open_at("Load state");
    ui_menu_key(&m, UI_OK);
    HT_CHECK(!ui_menu_open(&m) && m.toasts == 1);          /* none saved yet */
    g.there[3] = g.there[7] = true;
    open_at("Load state");
    ui_menu_key(&m, UI_OK);
    HT_CHECK(m.box.n == 2 && m.item[1].slot == 7);
    g.load_err = "another game's";
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.loaded == 3 && m.box.kind == UI_BOX_MESSAGE);
    ui_menu_key(&m, UI_OK);
    g.load_err = NULL;
    open_at("Load state");
    ui_menu_key(&m, UI_OK);
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.loaded == 7 && !ui_menu_open(&m) && g.paused); /* still until the new one starts */
}

static void deleting(void)
{
    game();
    g.there[3] = g.there[7] = true;
    open_at("Load state");
    ui_menu_key(&m, UI_OK);
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_DELETE);
    HT_CHECK(m.box.kind == UI_BOX_DELETE);
    ui_menu_key(&m, UI_BACK);
    HT_CHECK(g.there[7] && m.box.kind == UI_BOX_LOAD && m.box.focus == 1);
    ui_menu_key(&m, UI_DELETE);
    ui_menu_key(&m, UI_LEFT);                              /* Cancel, as it says */
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.there[7]);
    ui_menu_key(&m, UI_DELETE);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(!g.there[7] && m.box.kind == UI_BOX_LOAD && m.box.n == 1 && m.box.focus == 0);
    ui_menu_key(&m, UI_DELETE);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(!g.there[3] && !ui_menu_open(&m) && !g.paused); /* the last one gone */
}

static void cheats(void)
{
    game();
    g.ncheat = 2;
    g.cheat[1] = true;
    open_at("Cheats");
    ui_menu_key(&m, UI_OK);
    HT_CHECK(m.item[0].check == 0 && m.item[1].check == 1);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.cheat[0] && m.item[0].check == 1 && m.box.kind == UI_BOX_CHEATS);
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(!g.cheat[1]);
}

static void players(void)
{
    game();
    g_run.player[2].mode = PAD_OFF;
    g_run.player[1] = (PadChoice){ PAD_DEVICE, "u:b", "Pad B" };
    g_run.player[3] = (PadChoice){ PAD_DEVICE, "u:c", "Pad C" };
    open_at("Controllers");
    ui_menu_key(&m, UI_OK);
    HT_EQ_STR(m.item[0].text, "Player 1: Automatic: Pad A");
    HT_EQ_STR(m.item[1].text, "Player 2: Pad B");
    HT_EQ_STR(m.item[2].text, "Player 3: Off: no controller plugged in");
    HT_EQ_STR(m.item[3].text, "Player 4: Pad C (not connected)");
    ui_menu_key(&m, UI_OK);
    HT_CHECK(m.box.kind == UI_BOX_PLAYER && m.box.n == 3); /* player 1 has no Off */
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.told_players == 1 && !g.paused);
    HT_EQ_STR(g_run.player[0].key, "u:b");
    HT_CHECK(g_run.player[1].mode == PAD_AUTO);            /* chosen for player 1, it left player 2 */
    open_at("Controllers");
    ui_menu_key(&m, UI_OK);
    ui_menu_key(&m, UI_DOWN);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(m.box.n == 4);
    m.box.focus = 3;
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g_run.player[1].mode == PAD_OFF);
}

static void twin(void)
{
    game();
    g.renew_ok = true;
    ui_menu_key(&m, UI_MENU);
    ui_menu_twin(&m, "10.0.0.7");
    HT_CHECK(m.box.kind == UI_BOX_MENU);                   /* after what is open */
    ui_menu_key(&m, UI_BACK);
    HT_CHECK(m.box.kind == UI_BOX_TWIN && g.paused && strstr(m.box.text, "10.0.0.7"));
    ui_menu_key(&m, UI_BACK);
    HT_CHECK(!g.renewed && !g.paused);
    ui_menu_twin(&m, "10.0.0.7");
    HT_CHECK(!ui_menu_open(&m));                           /* once a run */
    game();
    ui_menu_twin(&m, "10.0.0.7");
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.renewed && m.toasts == 1);                  /* the marker could not be written */
}

static void fatal(void)
{
    game();
    open_at("Exit");
    ui_menu_fatal(&m, 5, "No disc.");
    HT_EQ_STR(m.box.title, "This game can't start");
    HT_CHECK(strstr(m.box.text, "No disc.\n\n") == m.box.text);
    ui_menu_key(&m, UI_BACK);
    ui_menu_key(&m, UI_MENU);
    HT_CHECK(m.box.kind == UI_BOX_FATAL && !g.exited);
    ui_menu_key(&m, UI_OK);
    HT_CHECK(g.exited);
}

static void loading_lines(void)
{
    char s[64];
    ui_menu_loading_state(s, sizeof(s), "/a/slot12/slot7.hxs");
    HT_EQ_STR(s, "Loading slot 7…");
    ui_menu_loading_state(s, sizeof(s), "/a/slot7.hxs.bak");
    HT_EQ_STR(s, "Loading…");
}

/* ---- the files ---- */

static void run_file(void)
{
    char text[] = "exit\tlibrary\ntheme\tlight\nfps\t1\r\nnew\tline\nstates\t/s/4D530004.1\n"
                  "player\t2\tdevice\tu:1:2:x y\tMy pad\nplayer\t3\toff\t\t\nplayer\t9\toff\nplayer\n"
                  "bind\tA\tk1\n"                       /* of no profile */
                  "profile\tu:1:2:x y\t0.1\t0.2\t0.7\nbind\tA\tk1\ta4+\nbind\tNONE\tk1\nbind\tLS_X\ta0-\n"
                  "profile\tm:1:2:x\t5\t\t\n"
                  "changes\t/c";                        /* and no line end */
    UiRun r;
    ui_run_init(&r);
    HT_CHECK(!r.library && !r.light && !r.fps);
    ui_run_parse(&r, text);
    HT_CHECK(r.library && r.light && r.fps);
    HT_EQ_STR(r.states, "/s/4D530004.1");
    HT_EQ_STR(r.changes, "/c");
    HT_CHECK(r.player[0].mode == PAD_AUTO && r.player[1].mode == PAD_DEVICE && r.player[2].mode == PAD_OFF);
    HT_EQ_STR(r.player[1].key, "u:1:2:x y");
    HT_EQ_STR(r.player[1].name, "My pad");
    HT_EQ_INT(r.nprofile, 2);
    const PadMap *p = ui_run_map(&r, "u:1:2:x y", "m:1:2:x");
    HT_CHECK(p == &r.profile[0].map && p->n[PI_A] == 2 && p->n[PI_LS_X] == 1 && p->threshold == 0.7f);
    HT_CHECK(ui_run_map(&r, "u:other", "m:1:2:x") == &r.profile[1].map);
    HT_CHECK(r.profile[1].map.deadzone_l == 0.0f && r.profile[1].map.threshold == 0.5f); /* 5: not one */
    HT_CHECK(ui_run_map(&r, "u:other", "m:other") == NULL);
    free(r.profile);
}

static void changes_file(void)
{
    PadChoice c[PAD_SLOTS] = { { PAD_AUTO, "", "" }, { PAD_DEVICE, "u:k", "Pad" }, { PAD_OFF, "u:old", "" },
                               { PAD_AUTO, "", "" } };
    const UiCheat ch[2] = { { "Health", true }, { "Ammo", false } };
    char s[512];
    HT_EQ_INT(ui_changes_text(c, ch, 2, s, sizeof(s)), strlen(s));
    HT_EQ_STR(s, "cheat\t1\tHealth\ncheat\t0\tAmmo\nplayer\t1\tauto\t\t\nplayer\t2\tdevice\tu:k\tPad\n"
                 "player\t3\toff\t\t\nplayer\t4\tauto\t\t\n");
    UiRun r;                                               /* the next run reads its players the same */
    ui_run_init(&r);
    ui_run_parse(&r, s);
    HT_CHECK(r.player[1].mode == PAD_DEVICE && !strcmp(r.player[1].key, "u:k") && r.player[2].mode == PAD_OFF);
    HT_EQ_INT(ui_changes_text(c, ch, 2, s, 20), 15);       /* whole lines only */
    HT_EQ_STR(s, "cheat\t1\tHealth\n");
}

/* ---- the mapping ---- */

static void bindings(void)
{
    PadMap p;
    pad_map_init(&p);
    HT_CHECK(pad_map_add(&p, PI_A, "k3") && pad_map_add(&p, PI_A, "a5+") && pad_map_binds_key(&p, 3));
    static const char *const k_bad[] = { "", "k", "k-1", "k99", "k3x", "a1", "a9+", "a1*", "a1+x", "x1" };
    for (unsigned i = 0; i < sizeof(k_bad) / sizeof(k_bad[0]); i++) {
        HT_CHECK(!pad_map_add(&p, PI_A, k_bad[i]));
    }
    HT_CHECK(p.n[PI_A] == 2 && !pad_map_binds_key(&p, 5));
    HT_CHECK(pad_map_input("RS_Y") == PI_RS_Y && pad_map_input("RS") == -1);
}

static void computed(void)
{
    PadMap p;
    PadRaw r = { 0 };
    NcPadState s;
    pad_map_init(&p);
    p.deadzone_l = 0.2f;
    pad_map_add(&p, PI_A, "k1");                           /* A on another button */
    pad_map_add(&p, PI_X, "a5+");                          /* a trigger on X: its pressure */
    pad_map_add(&p, PI_START, "a4+");                      /* a trigger on Start: past the threshold */
    pad_map_add(&p, PI_LS_Y, "a1-");                       /* SDL's Y points down, the Duke's up */
    pad_map_add(&p, PI_RS_X, "k7");
    r.key[1] = true;
    r.axis[5] = 0.5f;
    r.axis[4] = 0.4f;
    r.axis[1] = -0.6f;
    pad_map_compute(&p, &r, &s);
    HT_CHECK(s.analog[0] == 255 && s.analog[1] == 0 && s.analog[2] == 127 && s.buttons == 0);
    HT_CHECK(s.ly > 16000 && s.ly < 16500);                /* (0.6 - 0.2) / 0.8 */
    r.axis[4] = 0.5f;
    r.axis[1] = 0.15f;
    r.key[7] = true;
    pad_map_compute(&p, &r, &s);
    HT_CHECK(s.buttons == NC_PAD_START && s.ly == 0 && s.rx == 32767);
}

int main(void)
{
    HT_RUN(menu_entries);
    HT_RUN(touch);
    HT_RUN(controls_entries);
    HT_RUN(hotkeys);
    HT_RUN(focus_moves);
    HT_RUN(saving);
    HT_RUN(loading);
    HT_RUN(deleting);
    HT_RUN(cheats);
    HT_RUN(players);
    HT_RUN(twin);
    HT_RUN(fatal);
    HT_RUN(loading_lines);
    HT_RUN(run_file);
    HT_RUN(changes_file);
    HT_RUN(bindings);
    HT_RUN(computed);
    HT_DONE();
}
