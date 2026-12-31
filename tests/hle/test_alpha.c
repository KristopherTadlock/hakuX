#include "hw/xbox/hle/shader/alpha.h"
#include "hw/xbox/hle/shader/ff.h"
#include "hw/xbox/hle/shader/ffhw.h"
#include "hw/xbox/hle/tex/xdk.h"
#include "hle_test.h"
#include <math.h>
#include <string.h>

/* register-combiner encodings (XDK PS_* macros) */
#define IN4(a, b, c, d) (((uint32_t)(a) << 24) | ((b) << 16) | ((c) << 8) | (d))
enum { R_ZERO = 0, R_C0 = 1, R_V0 = 4, R_T0 = 8, R_T1 = 9, R_R0 = 12, A = 0x10, INVERT = 0x20,
       NEGATE = 0xE0 };

static const uint32_t k_psc[18];

static float amin(const uint32_t *rs, float t0, float v0, const uint32_t *psc)
{
    HlePshKey k;
    hle_psh_key(rs, &k);
    const HleAlphaIn in = { { t0, 0, 0, 0 }, v0 };
    return hle_psh_alpha_min(&k, &in, psc ? psc : k_psc);
}

/* JSRF's walls: r0.a = t0.a * v0.a, the final alpha r0.a, tested > 0 */
static void modulate(uint32_t *rs)
{
    memset(rs, 0, HLE_PS_REGS * 4);
    rs[HLE_PS_RGB_IN] = IN4(R_T0, R_V0, 0, 0);
    rs[HLE_PS_ALPHA_IN] = IN4(R_T0 | A, R_V0 | A, 0, 0);
    rs[HLE_PS_RGB_OUT] = rs[HLE_PS_ALPHA_OUT] = R_R0 << 8;
    rs[HLE_PS_COUNT] = 1;
    rs[HLE_PS_TEXMODES] = 1;
    rs[HLE_PS_FINAL_ABCD] = 0x0000000C;
    rs[HLE_PS_FINAL_EFG] = 0x00001C80;
}

static void test_modulate(void)
{
    uint32_t rs[HLE_PS_REGS];
    modulate(rs);
    HT_CHECK(amin(rs, 1.0f, 1.0f, NULL) == 1.0f);
    HT_CHECK(amin(rs, 0.0f, 1.0f, NULL) == 0.0f);       /* a fence's cut-out texture */
    HT_CHECK(amin(rs, 1.0f, 0.0f, NULL) == 0.0f);       /* a vertex faded out */
    const float h = amin(rs, 0.5f, 0.5f, NULL);
    HT_CHECK(h > 0.2499f && h < 0.2501f);
    rs[HLE_PS_FINAL_ABCD] = rs[HLE_PS_FINAL_EFG] = 0;   /* no final combiner: r0 */
    HT_CHECK(amin(rs, 1.0f, 1.0f, NULL) == 1.0f);
}

/* OutRun 2's road: t0.a * v0.a, then twice r0.a * (1 - 0) */
static void test_stages(void)
{
    uint32_t rs[HLE_PS_REGS];
    modulate(rs);
    for (unsigned s = 1; s < 3; s++) {
        rs[HLE_PS_ALPHA_IN + s] = IN4(R_R0 | A, R_ZERO | A | INVERT, A, A);
        rs[HLE_PS_ALPHA_OUT + s] = R_R0 << 4;
    }
    rs[HLE_PS_COUNT] = 3;
    HT_CHECK(amin(rs, 1.0f, 1.0f, NULL) == 1.0f);
    HT_CHECK(amin(rs, 0.0f, 1.0f, NULL) == 0.0f);
}

/* the constant's alpha (ARGB), a stage's own with PS_COMBINERCOUNT_UNIQUE_C0 */
static void test_constant(void)
{
    uint32_t rs[HLE_PS_REGS], psc[18] = { 0 };
    modulate(rs);
    rs[HLE_PS_ALPHA_IN] = IN4(R_C0 | A, R_ZERO | INVERT, 0, 0);
    psc[0] = 0x80FFFFFFu;
    const float c = amin(rs, 0.0f, 0.0f, psc);
    HT_CHECK(c > 0.5019f && c < 0.5020f);
    rs[HLE_PS_COUNT] = 0x1002;
    rs[HLE_PS_ALPHA_IN + 1] = rs[HLE_PS_ALPHA_IN];
    rs[HLE_PS_ALPHA_OUT + 1] = rs[HLE_PS_ALPHA_OUT];
    psc[1] = 0xFF000000u;
    HT_CHECK(amin(rs, 0.0f, 0.0f, psc) == 1.0f);
}

/* 1 - x, a sum with a negative term, a MUX: never above what they can give */
static void test_bounds(void)
{
    uint32_t rs[HLE_PS_REGS];
    modulate(rs);
    rs[HLE_PS_ALPHA_IN] = IN4(R_T0 | A | INVERT, INVERT, 0, 0);
    HT_CHECK(amin(rs, 1.0f, 1.0f, NULL) == 0.0f);       /* 1 - 1 */
    HT_CHECK(amin(rs, 0.5f, 1.0f, NULL) == 0.0f);       /* t0.a may be 1 */
    rs[HLE_PS_ALPHA_IN] = IN4(R_T0 | A, INVERT, R_T1 | A | NEGATE, INVERT);
    HT_CHECK(amin(rs, 1.0f, 1.0f, NULL) == 0.0f);       /* t0.a - t1.a; t1 has no texture mode: 1 */
    rs[HLE_PS_ALPHA_IN] = IN4(R_T0 | A, INVERT, R_V0 | A, INVERT);
    rs[HLE_PS_ALPHA_OUT] = R_R0 << 8 | 0x4000;          /* AB or CD */
    const float m = amin(rs, 1.0f, 0.25f, NULL);
    HT_CHECK(m == 0.25f);
}

/* a stage without a texture gives alpha 1; a surface, a coordinate: not known */
static void test_modes(void)
{
    uint32_t rs[HLE_PS_REGS];
    modulate(rs);
    rs[HLE_PS_TEXMODES] = 0;
    HT_CHECK(amin(rs, 0.0f, 1.0f, NULL) == 1.0f);
    rs[HLE_PS_TEXMODES] = HLE_PST_PASSTHRU;
    HT_CHECK(amin(rs, 1.0f, 1.0f, NULL) == 0.0f);
    rs[HLE_PS_TEXMODES] = 1;
    HlePshKey k;
    hle_psh_key(rs, &k);
    k.fbfetch = 1;
    const HleAlphaIn in = { { 1, 1, 1, 1 }, 1 };
    HT_CHECK(hle_psh_alpha_min(&k, &in, k_psc) == 0.0f);
}

/* D3DTSS_ALPHAKILL on a texture without a texel of alpha 0, with one, and
 * on a shadow buffer (its result is the alpha) */
static void test_kills(void)
{
    uint32_t rs[HLE_PS_REGS];
    modulate(rs);
    rs[HLE_PS_TEXMODES] = 1 | 1 << 5;
    HlePshKey k;
    hle_psh_key(rs, &k);
    k.alpha_kill = 3;
    const HleAlphaIn in = { { 1.0f / 255.0f, 0, 0, 0 }, 1 };
    HT_EQ_U32(hle_psh_kills(&k, &in), 2);
    k.shadow = 1;
    HT_EQ_U32(hle_psh_kills(&k, &in), 3);
}

static void test_always(void)
{
    HT_CHECK(hle_alpha_always(4, 0.0f, 1.0f));          /* > 0 */
    HT_CHECK(!hle_alpha_always(4, 0.0f, 0.0f));
    HT_CHECK(!hle_alpha_always(4, 0.0f, 0.001f));       /* less than half a step above */
    HT_CHECK(hle_alpha_always(6, 128 / 255.0f, 1.0f));  /* >= 0x80: OutRun 2 */
    HT_CHECK(!hle_alpha_always(6, 1.0f, 1.0f));         /* >= 0xFF: a rounding error off */
    HT_CHECK(hle_alpha_always(6, 0.0f, 0.0f));          /* >= 0: any */
    HT_CHECK(!hle_alpha_always(6, 1 / 255.0f, 0.0f));
    HT_CHECK(!hle_alpha_always(1, 1.0f, 1.0f));         /* < */
    HT_CHECK(!hle_alpha_always(0, 0.0f, 1.0f));         /* never */
    HT_CHECK(hle_alpha_always(7, 1.0f, 0.0f));          /* always */
}

static void test_texels(void)
{
    uint8_t t[64];
    memset(t, 0xFF, sizeof(t));
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_A8R8G8B8, t, 64, NULL, 0), 255);
    t[4 * 3] = 0;                                       /* a blue byte */
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_A8R8G8B8, t, 64, NULL, 0), 255);
    t[63] = 7;                                          /* the last alpha */
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_A8R8G8B8, t, 64, NULL, 0), 7);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_X8R8G8B8, t, 64, NULL, 0), 255);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_R5G6B5, t, 64, NULL, 0), 255);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_A4R4G4B4, t, 64, NULL, 0), 0);
    t[63] = 0x7F;
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_A1R5G5B5, t, 64, NULL, 0), 0);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_A4R4G4B4, t, 64, NULL, 0), 0x77);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_B8G8R8A8, t, 64, NULL, 0), 0);      /* not looked into */
    const uint32_t pal[2] = { 0xFF000000u, 0x20FFFFFFu };
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_P8, t, 64, pal, 1), 255);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_P8, t, 64, pal, 2), 0x20);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_P8, t, 64, pal, 0), 0);
}

static void test_dxt(void)
{
    /* DXT1: c0 > c1, four colours; c0 <= c1, the index 3 is transparent */
    uint8_t b[16] = { 2, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 1, 0, 2, 0, 0xAA, 0xAA, 0xAA, 0xAA };
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT1, b, 16, NULL, 0), 255);
    b[15] = 0xEA;
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT1, b, 16, NULL, 0), 0);
    uint8_t c[16];
    memset(c, 0xFF, 16);
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT3, c, 16, NULL, 0), 255);
    c[7] = 0x3F;
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT3, c, 16, NULL, 0), 0x33);
    /* DXT5: eight steps between the ends; six and 0, 255 */
    uint8_t d[16] = { 200, 100, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24 };
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT5, d, 16, NULL, 0), 100);
    memset(d + 2, 0, 6);                                /* all the first end */
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT5, d, 16, NULL, 0), 200);
    d[0] = 100, d[1] = 200;
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT5, d, 16, NULL, 0), 100);
    d[7] = 6 << 5;                                      /* the last texel: 0 */
    HT_EQ_U32(hle_texels_alpha_min(HLE_XFMT_DXT5, d, 16, NULL, 0), 0);
}

/* the fixed-function key: v3 unlit; lit, the material's alpha or a colour's */
static void test_d0a_ff(void)
{
    HleFfhwKey k;
    memset(&k, 0, sizeof(k));
    k.magic = HLE_FFHW_MAGIC;
    HleD0a a = hle_vsh_d0a((const uint32_t *)&k, HLE_FFHW_SLOTS, NULL);
    HT_CHECK(a.kind == HLE_D0A_INPUT && a.reg == 3 && a.comp == 3);
    k.lighting = 1;
    a = hle_vsh_d0a((const uint32_t *)&k, HLE_FFHW_SLOTS, NULL);
    HT_CHECK(a.kind == HLE_D0A_CONST && a.reg == HLE_FFHW_C_AMBIENT && a.comp == 3);
    k.src[2] = 2;
    a = hle_vsh_d0a((const uint32_t *)&k, HLE_FFHW_SLOTS, NULL);
    HT_CHECK(a.kind == HLE_D0A_INPUT && a.reg == 4);
}

/* programs (instructions of test_vsh.c's) */
static void test_d0a_program(void)
{
    uint32_t p[3][4] = {
        { 0x00000000, 0x0420061B, 0x083613FC, 0x5011F818 },     /* MOV oD0, v3 + RCP R1.w, R1.w */
        { 0x00000000, 0x0240081B, 0x1436186C, 0x2F20F824 },     /* MUL R2, R1, c[0] + MOV oD1, v4 */
        { 0x00000000, 0x0087601B, 0xC400286C, 0x3070E801 },     /* MAD oPos.xyz, ... (final) */
    };
    HleD0a a = hle_vsh_d0a(p[0], 3, NULL);
    HT_CHECK(a.kind == HLE_D0A_INPUT && a.reg == 3 && a.comp == 3);
    HT_CHECK(hle_vsh_d0a(p[1], 2, NULL).kind == HLE_D0A_ONE);         /* never written */
    HT_CHECK(hle_vsh_d0a(p[0], 2, NULL).kind == HLE_D0A_UNKNOWN);     /* no final instruction */
    p[1][3] = 0x2F20F81C;                                       /* MOV oD0, v4 after it */
    a = hle_vsh_d0a(p[0], 3, NULL);
    HT_CHECK(a.kind == HLE_D0A_INPUT && a.reg == 4 && a.comp == 3);
    const uint32_t rcp[4] = { 0x00000000, 0x0400001B, 0x083613FC, 0x2070F81C };
    memcpy(p[1], rcp, 16);                                      /* RCP oD0, v0.w */
    HT_CHECK(hle_vsh_d0a(p[0], 3, NULL).kind == HLE_D0A_UNKNOWN);
}

/* OutRun 2's lighting (its road and walls): oD0 = max(n.l, c96) * c114 *
 * c117 + ((n.l * c122 + c123) * c115 + c116) * c112, with its constants */
static void test_d0a_math(void)
{
    static const uint32_t p[][4] = {
        { 0x00000000, 0x00B0A51A, 0x2834B800, 0x28500000 },
        { 0x00000000, 0x022E721B, 0x3C00106E, 0x6F80F84C },
        { 0x00000000, 0x004F4000, 0x54375800, 0x2FB00000 },
        { 0x00000000, 0x006F601B, 0xB400106E, 0xFFB00000 },
        { 0x00000000, 0x00F4601B, 0x08367800, 0x20A01800 },
        { 0x00000000, 0x002E401B, 0x2C001000, 0x2F900000 },
        { 0x00000000, 0x008E801B, 0xB437086D, 0x3FB00000 },
        { 0x00000000, 0x06F4001B, 0x08361BFF, 0x10B88800 },
        { 0x00000000, 0x00F4201B, 0x08363800, 0x20B04800 },
        { 0x00000000, 0x00F4401B, 0x08365800, 0x20B02800 },
        { 0x00000000, 0x024EA01B, 0x9436BBFF, 0x1F20882C },
        { 0x00000000, 0x014C0000, 0x54361800, 0x2F000000 },
        { 0x00000000, 0x004E001B, 0xB4361800, 0x2FB00000 },
        { 0x00000000, 0x0047401A, 0xC4355800, 0x20A0E800 },
        { 0x00000000, 0x0080001B, 0x0436486E, 0xD0A0F818 },
        { 0x00000000, 0x0080001B, 0x0436486E, 0xD0B0F838 },
        { 0x00000000, 0x00F6001B, 0x08361800, 0x20B08860 },
        { 0x00000000, 0x00F6201B, 0x08363800, 0x20B04860 },
        { 0x00000000, 0x00F6401B, 0x08365800, 0x20A02860 },
        { 0x00000000, 0x00F6601B, 0x08367800, 0x20A01860 },
        { 0x00000000, 0x0087601A, 0xC400286A, 0xF0B0E801 },
    };
    HleD0aMath m;
    const HleD0a a = hle_vsh_d0a(p[0], (unsigned)(sizeof(p) / sizeof(p[0])), &m);
    HT_CHECK(a.kind == HLE_D0A_MATH && m.n && m.n <= 8 && m.in.kind == HLE_D0A_UNKNOWN);
    float c[192][4];
    memset(c, 0, sizeof(c));
    c[96][3] = c[112][3] = c[114][3] = c[117][3] = 1.0f;
    HT_CHECK(hle_d0a_math_min(&m, (const uint32_t (*)[4])c, -INFINITY, INFINITY) == 1.0f);
    c[114][3] = 0.5f;                                   /* a fading car */
    HT_CHECK(hle_d0a_math_min(&m, (const uint32_t (*)[4])c, -INFINITY, INFINITY) == 0.5f);
    c[122][3] = c[115][3] = 1.0f;                       /* the light in the alpha: unbounded */
    HT_CHECK(hle_d0a_math_min(&m, (const uint32_t (*)[4])c, -INFINITY, INFINITY) == -INFINITY);
    c[122][3] = 0.0f;
    c[96][3] = 0.0f;                                    /* max(n.l, 0) */
    HT_CHECK(hle_d0a_math_min(&m, (const uint32_t (*)[4])c, -INFINITY, INFINITY) == 0.0f);
    c[117][3] = NAN;
    HT_CHECK(hle_d0a_math_min(&m, (const uint32_t (*)[4])c, -INFINITY, INFINITY) == -INFINITY);
}

/* arithmetic on one input: MUL oD0, v3, c[106] */
static void test_d0a_math_input(void)
{
    uint32_t p[2][4] = {
        { 0x00000000, 0x0240081B, 0x1436186C, 0x2F20F824 },     /* test_vsh.c's MUL + MOV oD1, v4 */
        { 0x00000000, 0x0087601B, 0xC400286C, 0x3070E801 },
    };
    HleD0aMath m;
    HT_CHECK(hle_vsh_d0a(p[0], 2, &m).kind == HLE_D0A_ONE);
    m = (HleD0aMath){ .n = 2, .in = { HLE_D0A_INPUT, 3, 3, false } };
    m.op[0].op = 2;                                     /* v3.w * c[1].x */
    m.op[0].a[0] = m.in;
    m.op[0].a[1] = (HleD0a){ HLE_D0A_CONST, 1, 0, false };
    m.op[1].op = 3;                                     /* 1 - that */
    m.op[1].a[0] = (HleD0a){ HLE_D0A_ONE, 0, 0, false };
    m.op[1].a[1] = (HleD0a){ HLE_D0A_OP, 0, 0, true };
    float c[2][4] = { { 0 }, { 0.5f } };
    HT_CHECK(hle_d0a_math_min(&m, (const uint32_t (*)[4])c, 0.0f, 1.0f) == 0.5f);
    HT_CHECK(hle_d0a_math_min(&m, (const uint32_t (*)[4])c, 0.0f, 0.5f) == 0.75f);
}

/* where the coordinates' q comes from */
static void test_texq(void)
{
    HleFfhwKey k;
    HleD0a q[4];
    memset(&k, 0, sizeof(k));
    k.magic = HLE_FFHW_MAGIC;
    k.texmat = 2;                                       /* stage 1 through its matrix */
    k.texgen[2][3] = HLE_FFHW_TG_EYE;                   /* stage 2's generated */
    hle_vsh_texq((const uint32_t *)&k, HLE_FFHW_SLOTS, q);
    HT_CHECK(q[0].kind == HLE_D0A_INPUT && q[0].reg == 9 && q[0].comp == 3);
    HT_CHECK(q[1].kind == HLE_D0A_UNKNOWN && q[2].kind == HLE_D0A_UNKNOWN);
    HT_CHECK(q[3].kind == HLE_D0A_INPUT && q[3].reg == 12);
    uint32_t p[2][4] = {
        { 0x00000000, 0x0240081B, 0x1436186C, 0x2F20F824 },     /* writes oD0, oD1 only */
        { 0x00000000, 0x0087601B, 0xC400286C, 0x3070E801 },
    };
    hle_vsh_texq(p[0], 2, q);
    HT_CHECK(q[0].kind == HLE_D0A_ONE && q[3].kind == HLE_D0A_ONE);
    hle_vsh_texq(p[0], 1, q);                           /* no final instruction */
    HT_CHECK(q[0].kind == HLE_D0A_UNKNOWN);
}

int main(void)
{
    HT_RUN(test_modulate);
    HT_RUN(test_stages);
    HT_RUN(test_constant);
    HT_RUN(test_bounds);
    HT_RUN(test_modes);
    HT_RUN(test_kills);
    HT_RUN(test_always);
    HT_RUN(test_texels);
    HT_RUN(test_dxt);
    HT_RUN(test_d0a_ff);
    HT_RUN(test_d0a_program);
    HT_RUN(test_d0a_math);
    HT_RUN(test_d0a_math_input);
    HT_RUN(test_texq);
    HT_DONE();
}
