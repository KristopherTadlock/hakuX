/*
 * hakuX native core, Linux's in-game menu — drawing in memory (canvas.h),
 * the glyphs by stb_truetype (public domain).
 */
#include "native/app/ui/canvas.h"

#include "stb_truetype.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    uint8_t *file;
    stbtt_fontinfo info;
    int ascent, descent, gap;
    bool ok;
} g_font;

bool cv_size(Canvas *c, int w, int h)
{
    if (c->w != w || c->h != h || !c->px) {
        free(c->px);
        c->px = w > 0 && h > 0 ? malloc((size_t)w * (size_t)h * 4) : NULL;
        c->w = c->px ? w : 0;
        c->h = c->px ? h : 0;
    }
    if (c->px) {
        memset(c->px, 0, (size_t)w * (size_t)h * 4);
    }
    return c->px != NULL;
}

void cv_free(Canvas *c)
{
    free(c->px);
    memset(c, 0, sizeof(*c));
}

/* argb over the pixel, as much of it as cover (0-255) */
static void blend(uint8_t *p, uint32_t argb, unsigned cover)
{
    const unsigned a = ((argb >> 24) * cover + 127) / 255;
    if (!a) {
        return;
    }
    const unsigned c[4] = { argb >> 16 & 0xFF, argb >> 8 & 0xFF, argb & 0xFF, 255 };
    for (unsigned i = 0; i < 4; i++) {
        p[i] = (uint8_t)((c[i] * a + p[i] * (255 - a) + 127) / 255);
    }
}

/* n pixels wholly covered */
static void span(uint8_t *p, uint32_t argb, int n)
{
    if (argb >> 24 != 255) {
        for (int i = 0; i < n; i++) {
            blend(p + i * 4, argb, 255);
        }
        return;
    }
    const uint8_t c[4] = { (uint8_t)(argb >> 16), (uint8_t)(argb >> 8), (uint8_t)argb, 255 };
    for (int i = 0; i < n; i++) {
        memcpy(p + i * 4, c, 4);
    }
}

/* How much of a pixel at distance d from an edge is inside it (d < 0: in). */
static float inside(float d)
{
    return d <= -0.5f ? 1.0f : d >= 0.5f ? 0.0f : 0.5f - d;
}

void cv_fill(Canvas *c, float x, float y, float w, float h, float r, uint32_t argb)
{
    r = fminf(r, fminf(w, h) / 2);
    const int x0 = (int)fmaxf(floorf(x), 0), y0 = (int)fmaxf(floorf(y), 0);
    const int x1 = (int)fminf(ceilf(x + w), (float)c->w), y1 = (int)fminf(ceilf(y + h), (float)c->h);
    const float cx = x + w / 2, cy = y + h / 2;
    /* the columns all inside, on the rows between the corners */
    const int in0 = (int)fmaxf(ceilf(x), (float)x0), in1 = (int)fminf(floorf(x + w), (float)x1);
    for (int py = y0; py < y1; py++) {
        const float dy = fabsf((float)py + 0.5f - cy) - (h / 2 - r);
        const bool plain = dy <= -0.5f || (r <= 0 && dy <= 0);
        for (int px = x0; px < x1; px++) {
            if (plain && px == in0 && in1 > in0) {
                span(c->px + ((size_t)py * (size_t)c->w + (size_t)px) * 4, argb, in1 - in0);
                px = in1 - 1;
                continue;
            }
            const float dx = fabsf((float)px + 0.5f - cx) - (w / 2 - r);
            const float ox = fmaxf(dx, 0), oy = fmaxf(dy, 0);
            const float d = (r > 0 ? sqrtf(ox * ox + oy * oy) : fmaxf(ox, oy)) + fminf(fmaxf(dx, dy), 0) - r;
            blend(c->px + ((size_t)py * (size_t)c->w + (size_t)px) * 4, argb, (unsigned)(inside(d) * 255.0f + 0.5f));
        }
    }
}

void cv_picture(Canvas *c, int x, int y, int w, int h, const uint8_t *rgb, int iw, int ih)
{
    if (w <= 0 || h <= 0 || iw <= 0 || ih <= 0) {
        return;
    }
    /* the picture's part shown: as wide as it goes, or as high */
    const float k = fminf((float)iw / (float)w, (float)ih / (float)h);
    const float sx = ((float)iw - k * (float)w) / 2, sy = ((float)ih - k * (float)h) / 2;
    for (int py = y < 0 ? -y : 0; py < h && y + py < c->h; py++) {
        const int ya = (int)(sy + k * (float)py), yb = (int)(sy + k * (float)(py + 1));
        for (int px = x < 0 ? -x : 0; px < w && x + px < c->w; px++) {
            const int xa = (int)(sx + k * (float)px), xb = (int)(sx + k * (float)(px + 1));
            /* made smaller: the mean of (up to 4 x 4 of) the pixels under it */
            const int ny = yb - ya < 1 ? 1 : yb - ya > 4 ? 4 : yb - ya, nx = xb - xa < 1 ? 1 : xb - xa > 4 ? 4 : xb - xa;
            unsigned sum[3] = { 0 };
            for (int j = 0; j < ny; j++) {
                const int yy = ya + j * (yb - ya) / ny;
                for (int i = 0; i < nx; i++) {
                    const int xx = xa + i * (xb - xa) / nx;
                    const uint8_t *s = rgb + ((size_t)(yy < ih ? yy : ih - 1) * (size_t)iw + (size_t)(xx < iw ? xx : iw - 1)) * 3;
                    sum[0] += s[0];
                    sum[1] += s[1];
                    sum[2] += s[2];
                }
            }
            uint8_t *p = c->px + ((size_t)(y + py) * (size_t)c->w + (size_t)(x + px)) * 4;
            for (int i = 0; i < 3; i++) {
                p[i] = (uint8_t)(sum[i] / (unsigned)(nx * ny));
            }
            p[3] = 255;
        }
    }
}

/* ---- text ---- */

bool cv_font_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    rewind(f);
    free(g_font.file);
    g_font.file = n > 0 ? malloc((size_t)n) : NULL;
    g_font.ok = g_font.file && fread(g_font.file, 1, (size_t)n, f) == (size_t)n &&
                stbtt_GetFontOffsetForIndex(g_font.file, 0) >= 0 &&
                stbtt_InitFont(&g_font.info, g_font.file, stbtt_GetFontOffsetForIndex(g_font.file, 0));
    fclose(f);
    if (g_font.ok) {
        stbtt_GetFontVMetrics(&g_font.info, &g_font.ascent, &g_font.descent, &g_font.gap);
    }
    return g_font.ok;
}

/* The character at *s, *s past it; broken UTF-8 is U+FFFD. */
static int next_char(const char **s, const char *end)
{
    const uint8_t *p = (const uint8_t *)*s;
    const int len = *p < 0x80 ? 1 : *p >= 0xF0 && *p < 0xF8 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC0 ? 2 : 0;
    static const uint8_t k_mask[5] = { 0, 0x7F, 0x1F, 0x0F, 0x07 };
    if (!len || *p >= 0xF8 || end - *s < len) {
        (*s)++;
        return 0xFFFD;
    }
    int cp = p[0] & k_mask[len];
    for (int i = 1; i < len; i++) {
        if ((p[i] & 0xC0) != 0x80) {
            (*s)++;
            return 0xFFFD;
        }
        cp = cp << 6 | (p[i] & 0x3F);
    }
    *s += len;
    return cp;
}

static float scale_of(float px)
{
    return stbtt_ScaleForMappingEmToPixels(&g_font.info, px);
}

float cv_line(float px)
{
    return g_font.ok ? ceilf((float)(g_font.ascent - g_font.descent + g_font.gap) * scale_of(px)) : px;
}

float cv_width(const char *s, size_t n, float px)
{
    if (!g_font.ok) {
        return 0;
    }
    float w = 0;
    for (const char *end = s + n; s < end;) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&g_font.info, next_char(&s, end), &adv, &lsb);
        w += (float)adv * scale_of(px);
    }
    return w;
}

static float glyph(Canvas *c, float x, float base, int cp, float k, uint32_t argb)
{
    const int g = stbtt_FindGlyphIndex(&g_font.info, cp);
    int adv, lsb, gw, gh, gx, gy;
    stbtt_GetGlyphHMetrics(&g_font.info, g, &adv, &lsb);
    const float fx = x - floorf(x);
    uint8_t *b = stbtt_GetGlyphBitmapSubpixel(&g_font.info, k, k, fx, 0, g, &gw, &gh, &gx, &gy);
    for (int j = 0; b && j < gh; j++) {
        const int y = (int)base + gy + j;
        for (int i = 0; y >= 0 && y < c->h && i < gw; i++) {
            const int xx = (int)floorf(x) + gx + i;
            if (xx >= 0 && xx < c->w) {
                blend(c->px + ((size_t)y * (size_t)c->w + (size_t)xx) * 4, argb, b[j * gw + i]);
            }
        }
    }
    stbtt_FreeBitmap(b, NULL);
    return (float)adv * k;
}

void cv_text(Canvas *c, float x, float y, const char *s, size_t n, float px, float max, uint32_t argb)
{
    if (!g_font.ok) {
        return;
    }
    const float k = scale_of(px), base = roundf(y + (float)g_font.ascent * k), from = x;
    const bool cut = max > 0 && cv_width(s, n, px) > max;
    const float dots = cut ? cv_width("…", strlen("…"), px) : 0;
    for (const char *end = s + n; s < end;) {
        const char *at = s;
        const int cp = next_char(&s, end);
        if (cut && x + cv_width(at, (size_t)(s - at), px) + dots > from + max) {
            glyph(c, x, base, 0x2026, k, argb);
            return;
        }
        x += glyph(c, x, base, cp, k, argb);
    }
}

size_t cv_break(const char *s, float px, float max, const char **next)
{
    const size_t whole = strcspn(s, "\n");
    size_t fit = 0;                     /* the line up to its last space that fits */
    float w = 0;
    for (const char *p = s, *end = s + whole; p < end;) {
        const char *at = p;
        next_char(&p, end);
        w += cv_width(at, (size_t)(p - at), px);
        if (*at == ' ') {
            fit = (size_t)(at - s);
        }
        if (w > max && at > s) {
            if (fit) {
                *next = s + fit + 1;
                return fit;
            }
            *next = at;                 /* one long word: broken where it ends */
            return (size_t)(at - s);
        }
    }
    *next = s[whole] ? s + whole + 1 : NULL;
    return whole;
}
