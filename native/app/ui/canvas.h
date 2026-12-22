/*
 * hakuX native core, Linux's in-game menu — drawing in memory (canvas.c):
 * flat shapes, pictures and text over premultiplied RGBA. Drawn only when
 * something changed, on the CPU: a game's GPU time is the game's.
 */
#ifndef NATIVE_APP_UI_CANVAS_H
#define NATIVE_APP_UI_CANVAS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Canvas {
    int w, h;
    uint8_t *px;                /* w * h * 4 */
} Canvas;

/* w x h, clear; the memory is kept when the size is. false: no memory. */
bool cv_size(Canvas *c, int w, int h);
void cv_free(Canvas *c);

/* Colours are 0xAARRGGBB, not premultiplied. */
void cv_fill(Canvas *c, float x, float y, float w, float h, float radius, uint32_t argb);
/* An RGB picture over the rectangle, its middle where the shapes differ. */
void cv_picture(Canvas *c, int x, int y, int w, int h, const uint8_t *rgb, int iw, int ih);

/* The font for all text (a TrueType file); false: none, and no text. */
bool cv_font_load(const char *path);
/* Text of UTF-8 at pixel size px: a line's height, its width (n bytes), and
 * drawn from x with its line's top at y; wider than max: cut with "…" (0: never). */
float cv_line(float px);
float cv_width(const char *s, size_t n, float px);
void cv_text(Canvas *c, float x, float y, const char *s, size_t n, float px, float max, uint32_t argb);
/* The bytes of s that fit in max, broken at a space or line end; *next: where
 * the line after begins (NULL: none). */
size_t cv_break(const char *s, float px, float max, const char **next);

#endif
