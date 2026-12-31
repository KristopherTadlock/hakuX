/*
 * hakuX HLE GPU — whether a draw's alpha test can reject anything (pure).
 *
 * Titles leave ALPHATESTENABLE on for their solid walls as well (Jet Set
 * Radio Future: alpha > 0 on every draw; OutRun 2: most). A pixel shader
 * that may discard keeps the GPU from writing depth before it runs and from
 * dropping pixels a nearer draw covers: on Mali's Bifrost each such draw
 * waits for the ones under it. So the test is left out of the shader where
 * the lowest alpha the combiners can give passes it, worked out as intervals
 * from the textures' lowest alpha and the vertex colour's. What isn't known
 * is 0..1; a test that isn't proven stays.
 */
#ifndef HW_XBOX_HLE_SHADER_ALPHA_H
#define HW_XBOX_HLE_SHADER_ALPHA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hw/xbox/hle/shader/psh.h"

/* What a draw feeds its combiners: the lowest alpha (0..1; 0 = not known) */
typedef struct HleAlphaIn {
    float tex[4];                       /* the stages' textures as sampled */
    float diffuse;                      /* the interpolated diffuse (both faces) */
} HleAlphaIn;

/* The lowest alpha the program leaves for the alpha test, 0..1. psc: the
 * constants as HleFfPush.psc (C0 of 0..7, C1 of 0..7, final C0, C1), ARGB. */
float hle_psh_alpha_min(const HlePshKey *k, const HleAlphaIn *in, const uint32_t *psc);

/* The stages (bits 0-3) whose D3DTSS_ALPHAKILL can discard: not one whose
 * texture has no texel of alpha 0. */
uint8_t hle_psh_kills(const HlePshKey *k, const HleAlphaIn *in);

/* Whether a test of func (D3DCMP_* - 0x200) against ref (0..1) passes for
 * every alpha from lo to 1: with half a step to spare, the interpolated
 * colours being a little off. */
bool hle_alpha_always(unsigned func, float ref, float lo);

/* The lowest alpha (0..255) in n bytes of texels of format xfmt
 * (HLE_XFMT_*, pal: P8's palette, npal entries), 0 when the format isn't
 * looked into; 255 where the format has none. */
uint8_t hle_texels_alpha_min(uint32_t xfmt, const uint8_t *p, size_t n, const uint32_t *pal,
                             uint32_t npal);

/* Where a vertex program's oD0.w comes from: a plain copy, or arithmetic
 * (MATH: the few operations it takes, HleD0aMath). */
typedef enum {
    HLE_D0A_UNKNOWN, HLE_D0A_ONE, HLE_D0A_CONST, HLE_D0A_INPUT, HLE_D0A_MATH,
    HLE_D0A_OP                          /* an operand: the result of op[reg] */
} HleD0aKind;
typedef struct HleD0a {
    uint8_t kind;                       /* HleD0aKind */
    uint8_t reg, comp;                  /* c[reg] or v[reg], .xyzw */
    bool neg;                           /* an operand's sign */
} HleD0a;
#define HLE_D0A_MAX_OPS 24
typedef struct HleD0aMath {
    uint8_t n;                          /* the last one's result is oD0.w */
    HleD0a in;                          /* the one input it reads, or UNKNOWN */
    struct {
        uint8_t op;                     /* Nv2aVshOpcode */
        HleD0a a[3];
    } op[HLE_D0A_MAX_OPS];
} HleD0aMath;
/* tokens: nslots 4-dword instructions, or a fixed-function key (ffhw.h).
 * OutRun 2 lights every draw in its programs, alpha with it: max(n.l, 1) *
 * c[114] * c[117] + ..., 1 whatever the light. */
HleD0a hle_vsh_d0a(const uint32_t *tokens, unsigned nslots, HleD0aMath *m);

/* Where oT0.w .. oT3.w, the texture coordinates' q, come from: ONE, INPUT or
 * CONST for a plain copy, else UNKNOWN. */
void hle_vsh_texq(const uint32_t *tokens, unsigned nslots, HleD0a q[4]);

/* The lowest value MATH m gives with the constants c, its input between
 * in_lo and in_hi (-INFINITY, INFINITY: not known); -INFINITY if unbounded. */
float hle_d0a_math_min(const HleD0aMath *m, const uint32_t (*c)[4], float in_lo, float in_hi);

#endif
