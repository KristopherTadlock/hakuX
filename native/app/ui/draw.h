/*
 * hakuX native core, Linux's in-game menu — the menu's boxes and the lines
 * over the game, drawn (draw.c). Pure: tests/hle/ui_shots.c draws them all.
 */
#ifndef NATIVE_APP_UI_DRAW_H
#define NATIVE_APP_UI_DRAW_H

#include "native/app/ui/canvas.h"
#include "native/app/ui/menu.h"

/* A savestate's picture, RGB; px NULL: none. */
typedef struct UiPicture {
    uint8_t *px;
    int w, h;
} UiPicture;

/* An Android dp or sp in pixels for a window that size. */
float ui_scale(int w, int h);

/* What a box dims the game under it with (0xAARRGGBB). */
#define UI_DIM 0x99000000u
/* The open box (or the loading line's), c just its size: in the window's
 * middle, win_w x win_h. pic: the slots' pictures, by slot number - 1.
 * false: there is none. hits (NULL: not wanted): where touch finds it. */
bool ui_draw_box(Canvas *c, const UiMenu *m, const UiPicture pic[UI_STATES], int win_w, int win_h,
                 UiHits *hits);
/* A line in a dark box, c just its size: the frame rate, the shader build,
 * a toast. */
typedef enum UiLine { UI_LINE_FPS, UI_LINE_BUILD, UI_LINE_TOAST } UiLine;
void ui_draw_line(Canvas *c, UiLine kind, const char *s, int win_w, int win_h);

#endif
