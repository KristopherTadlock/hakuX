/* The on-screen controller (native/app/touch_pad.c): what Android and Linux share. */
#include "tests/hle/hle_test.h"
#include "native/app/touch_pad.h"

#include <string.h>

static TouchPad p;

static void start(void)
{
    tp_init(&p);
    tp_size(&p, 1280, 720, 2, 16);
}

static unsigned down_on(int id, TpId c, float dx, float dy)
{
    return tp_down(&p, id, p.c[c].cx + dx, p.c[c].cy + dy);
}

static void buttons(void)
{
    NcPadState s;
    start();
    HT_CHECK(down_on(0, TP_A, 0, 0) == TP_REDRAW);
    down_on(1, TP_LEFT_TRIGGER, 0, 0);
    tp_state(&p, &s);
    HT_CHECK(s.analog[0] == 0xFF && s.analog[6] == 0xFF && !s.analog[1]);
    tp_move(&p, 0, p.c[TP_B].cx, p.c[TP_B].cy);            /* slid from A onto B */
    tp_state(&p, &s);
    HT_CHECK(!s.analog[0] && s.analog[1] == 0xFF);
    tp_up(&p, 0);
    tp_up(&p, 1);
    tp_state(&p, &s);
    HT_CHECK(!s.analog[1] && !s.analog[6]);
}

static void sticks_and_dpad(void)
{
    NcPadState s;
    start();
    down_on(0, TP_LEFT_STICK, p.c[TP_LEFT_STICK].r * 0.5f, 0);
    down_on(1, TP_DPAD, p.c[TP_DPAD].r * 0.5f, -p.c[TP_DPAD].r * 0.5f);
    tp_state(&p, &s);
    HT_CHECK(s.lx > 16000 && !s.ly && s.buttons == (NC_PAD_DPAD_UP | NC_PAD_DPAD_RIGHT));
    tp_move(&p, 0, p.c[TP_LEFT_STICK].cx, p.c[TP_LEFT_STICK].cy + 900);   /* held beyond its rim */
    tp_state(&p, &s);
    HT_CHECK(s.ly == -32767 && !s.lx);
    tp_release(&p);
    tp_state(&p, &s);
    HT_CHECK(!s.ly && !s.buttons);
}

static void menu_and_swipe(void)
{
    start();
    down_on(0, TP_MENU, 0, 0);
    HT_CHECK(tp_up(&p, 0) & TP_OPEN_MENU);
    tp_down(&p, 0, 640, 500);                              /* an empty place, swiped up */
    HT_CHECK(!(tp_move(&p, 0, 640, 450) & TP_OPEN_MENU));
    HT_CHECK(tp_move(&p, 0, 640, 350) & TP_OPEN_MENU);
    HT_CHECK(!tp_move(&p, 0, 640, 100));
    tp_up(&p, 0);
    tp_down(&p, 0, 640, 500);                              /* sideways: not one */
    HT_CHECK(!tp_move(&p, 0, 900, 480));
    HT_CHECK(!tp_move(&p, 0, 900, 200));
    tp_up(&p, 0);
    tp_mode(&p, true, true, false);                        /* a gamepad: only the swipe */
    HT_CHECK(!down_on(0, TP_MENU, 0, 0) && !down_on(1, TP_A, 0, 0));
    tp_release(&p);
    tp_down(&p, 0, 640, 700);
    HT_CHECK(tp_move(&p, 0, 640, 300) & TP_OPEN_MENU);
}

static void editing(void)
{
    start();
    tp_mode(&p, false, false, true);
    HT_CHECK(tp_scale_percent(&p) == 100 && tp_opacity_percent(&p) == 50);
    const float x = p.c[TP_A].cx, r = p.c[TP_A].r;
    HT_CHECK(down_on(0, TP_A, 0, 0) & TP_EDITED);
    tp_move(&p, 0, x - 100, p.c[TP_A].cy);
    tp_up(&p, 0);
    HT_CHECK(p.selected == TP_A && p.c[TP_A].cx == x - 100);
    tp_resize(&p, 2);
    tp_change_opacity(&p, 0.2f);
    HT_CHECK(p.c[TP_A].r == r * 2 && tp_scale_percent(&p) == 200 && tp_opacity_percent(&p) == 70);
    tp_toggle_visible(&p);
    HT_CHECK(!p.c[TP_A].visible);
    const float b = r * 2 * tp_reach(TP_FACE);             /* the corner handle */
    tp_down(&p, 0, p.c[TP_A].cx + b, p.c[TP_A].cy + b);
    tp_move(&p, 0, p.c[TP_A].cx + b / 2, p.c[TP_A].cy);
    tp_up(&p, 0);
    HT_CHECK(p.c[TP_A].r > r * 0.99f && p.c[TP_A].r < r * 1.01f);

    char json[2048];
    HT_CHECK(tp_save_json(&p, json, sizeof(json)));
    TouchPad q;
    tp_init(&q);
    tp_size(&q, 1280, 720, 2, 16);
    HT_CHECK(tp_load_json(&q, json));
    HT_CHECK(!q.c[TP_A].visible && q.c[TP_A].cx > x - 101 && q.c[TP_A].cx < x - 99 && q.c[TP_B].visible);
    HT_CHECK(!tp_load_json(&q, "nonsense"));
    tp_reset(&p);
    HT_CHECK(p.c[TP_A].cx == x && p.c[TP_A].visible && p.selected == TP_NONE);
}

int main(void)
{
    HT_RUN(buttons);
    HT_RUN(sticks_and_dpad);
    HT_RUN(menu_and_swipe);
    HT_RUN(editing);
    HT_DONE();
}
