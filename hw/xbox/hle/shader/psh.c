/*
 * hakuX HLE GPU — Xbox pixel shaders -> GLSL (pure). See psh.h.
 *
 * Register combiners (D3DPIXELSHADERDEF, NV_register_combiners on NV2A):
 * - input byte: bits 0-3 register, bit 4 alpha channel (RGB portion: .aaa;
 *   alpha portion: .a, else .b), bits 5-7 input mapping;
 * - output word: bits 0-3 CD, 4-7 AB, 8-11 SUM/MUX register, bit 12 CD dot,
 *   13 AB dot, 14 MUX, 15-17 output mapping, 18 CD blue-to-alpha, 19 AB;
 * - every input of a stage is read before any output is written; stage
 *   results are clamped to [-1, 1]; r0.a starts as t0.a;
 * - PSCombinerCount: bits 0-7 stages, bit 8 MUX on r0.a's MSB (else LSB),
 *   bit 12 a C0 per stage (else stage 0's), bit 16 the same for C1;
 * - final combiner: rgb = A*B + (1-A)*C + D, alpha = G, inputs clamped to
 *   [0, 1]; EF_PROD = E*F, V1R0_SUM = v1 + r0 (EFG flags: 0x80 clamp,
 *   0x40 complement v1, 0x20 complement r0). Without one, the output is r0.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hw/xbox/hle/shader/ff.h"
#include "hw/xbox/hle/shader/psh.h"

typedef struct Rg {                     /* a value's range */
    float lo, hi;
} Rg;

typedef struct Buf {
    char *p;
    size_t cap, len;
    bool overflow;
    const char *half;                   /* the bias mappings' 0.5 (hle_psh_glsl) */
    /* the lean program: what each register can hold (rgb, alpha), so that no
     * clamp is spent on a value already inside it, and its precision */
    bool lean;
    const char *lp;                     /* "mediump " or "" */
    Rg reg[16][2];
} Buf;

static void put(Buf *b, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b->p + b->len, b->len < b->cap ? b->cap - b->len : 0, fmt, ap);
    va_end(ap);
    if (n < 0 || b->len + (size_t)n >= b->cap) {
        b->overflow = true;
        b->len = b->cap;
        return;
    }
    b->len += (size_t)n;
}

void hle_psh_key(const uint32_t *rs, HlePshKey *k)
{
    memset(k, 0, sizeof(*k));
    unsigned n = rs[HLE_PS_COUNT] & 0xFF;
    n = n > 8 ? 8 : n;
    for (unsigned s = 0; s < n; s++) {      /* stages past the count do not split keys */
        k->rgb_in[s] = rs[HLE_PS_RGB_IN + s];
        k->rgb_out[s] = rs[HLE_PS_RGB_OUT + s];
        k->alpha_in[s] = rs[HLE_PS_ALPHA_IN + s];
        k->alpha_out[s] = rs[HLE_PS_ALPHA_OUT + s];
    }
    k->final_abcd = rs[HLE_PS_FINAL_ABCD];
    k->final_efg = rs[HLE_PS_FINAL_EFG];
    k->count = rs[HLE_PS_COUNT] & 0x111FF;
    k->tex_modes = rs[HLE_PS_TEXMODES] & 0xFFFFF;
    k->dot_map = rs[HLE_PS_DOTMAP] & 0xFFF;
    k->input_tex = rs[HLE_PS_INPUTTEX] & 0x310000;
    k->compare = rs[HLE_PS_COMPARE] & 0xFFFF;
}

/* Register as a vec4 expression; final = the final combiner. */
static const char *reg(unsigned r, bool final)
{
    static const char *const k_reg[16] = {
        "vec4(0.0)", "C0", "C1", "fogr", "v0", "v1", "vec4(0.0)", "vec4(0.0)",
        "t0", "t1", "t2", "t3", "r0", "r1", "v1r0", "efp",
    };
    if (!final && r >= 14) {
        return "vec4(0.0)";
    }
    return k_reg[r & 15];
}

static Rg rg_mul(Rg x, Rg y)
{
    const float p[4] = { x.lo * y.lo, x.lo * y.hi, x.hi * y.lo, x.hi * y.hi };
    Rg r = { p[0], p[0] };
    for (unsigned i = 1; i < 4; i++) {
        r.lo = p[i] < r.lo ? p[i] : r.lo;
        r.hi = p[i] > r.hi ? p[i] : r.hi;
    }
    return r;
}

static Rg rg_add(Rg x, Rg y)
{
    return (Rg){ x.lo + y.lo, x.hi + y.hi };
}

static Rg rg_join(Rg x, Rg y)
{
    return (Rg){ x.lo < y.lo ? x.lo : y.lo, x.hi > y.hi ? x.hi : y.hi };
}

/* s x + o, s of either sign */
static Rg rg_line(Rg x, float s, float o)
{
    return s < 0 ? (Rg){ x.hi * s + o, x.lo * s + o } : (Rg){ x.lo * s + o, x.hi * s + o };
}

/* in_expr of the lean program: the clamps a value in range x can need, and
 * the result's range */
static Rg lean_in(Buf *b, unsigned map, const char *e, Rg x)
{
    const char *l = x.lo < 0 ? "max(" : "", *r = x.lo < 0 ? ", 0.0)" : "";
    const Rg p = { x.lo < 0 ? 0 : x.lo, x.hi < 0 ? 0 : x.hi };
    switch (map) {
    case 0: put(b, "%s%s%s", l, e, r); return p;
    case 1:
        put(b, x.lo < 0 || x.hi > 1 ? "(1.0 - clamp(%s, 0.0, 1.0))" : "(1.0 - %s)", e);
        return rg_line((Rg){ p.lo, p.hi > 1 ? 1 : p.hi }, -1, 1);
    case 2: put(b, "(2.0 * %s%s%s - 1.0)", l, e, r); return rg_line(p, 2, -1);
    case 3: put(b, "(-2.0 * %s%s%s + 1.0)", l, e, r); return rg_line(p, -2, 1);
    case 4: put(b, "(%s%s%s - %s)", l, e, r, b->half); return rg_line(p, 1, -0.5f);
    case 5: put(b, "(-%s%s%s + %s)", l, e, r, b->half); return rg_line(p, -1, 0.51f);
    case 6: put(b, "(%s)", e); return x;
    default: put(b, "(-(%s))", e); return rg_line(x, -1, 0);
    }
}

/* Input of a combiner: alpha = the alpha portion (float), else vec3. */
static Rg in_expr(Buf *b, uint8_t in, bool alpha, bool final)
{
    char x[48];
    const char *r = reg(in & 0xF, final);
    bool a = (in & 0x10) != 0;
    if (alpha) {
        snprintf(x, sizeof(x), "%s.%c", r, a ? 'a' : 'b');
    } else {
        snprintf(x, sizeof(x), a ? "%s.aaa" : "%s.rgb", r);
    }
    if (b->lean) {
        const unsigned n = !final && (in & 15) >= 14 ? 0 : in & 15;
        return lean_in(b, (in >> 5) & 7, x, b->reg[n][a]);
    }
    switch ((in >> 5) & 7) {
    case 0: put(b, "max(%s, 0.0)", x); break;                    /* UNSIGNED_IDENTITY */
    case 1: put(b, "(1.0 - clamp(%s, 0.0, 1.0))", x); break;     /* UNSIGNED_INVERT */
    case 2: put(b, "(2.0 * max(%s, 0.0) - 1.0)", x); break;      /* EXPAND_NORMAL */
    case 3: put(b, "(-2.0 * max(%s, 0.0) + 1.0)", x); break;     /* EXPAND_NEGATE */
    case 4: put(b, "(max(%s, 0.0) - %s)", x, b->half); break;    /* HALFBIAS_NORMAL */
    case 5: put(b, "(-max(%s, 0.0) + %s)", x, b->half); break;   /* HALFBIAS_NEGATE */
    case 6: put(b, "(%s)", x); break;                            /* SIGNED_IDENTITY */
    default: put(b, "(-(%s))", x); break;                        /* SIGNED_NEGATE */
    }
    return (Rg){ -1, 1 };
}

/* out_expr's range */
static Rg out_range(uint32_t out, Rg x)
{
    static const float k_s[8] = { 1, 1, 2, 2, 4, 1, 0.5f, 1 };
    const unsigned m = (out >> 15) & 7;
    return rg_line(x, k_s[m], m == 1 ? -0.5f : m == 3 ? -1 : 0);
}

/* v = e kept to [-1, 1]; x: e's range, v's after */
static void out_clamp(Buf *b, const char *v, const char *e, Rg *x)
{
    if (!b->lean || x->lo < -1) {
        put(b, "    %s = clamp(%s, -1.0, 1.0);\n", v, e);
    } else if (x->hi > 1) {             /* a saturation costs nothing on most GPUs */
        put(b, x->lo < 0 ? "    %s = clamp(%s, -1.0, 1.0);\n" : "    %s = clamp(%s, 0.0, 1.0);\n", v, e);
    } else {
        put(b, "    %s = %s;\n", v, e);
    }
    x->lo = x->lo < -1 ? -1 : x->lo;
    x->hi = x->hi > 1 ? 1 : x->hi;
}

/* A stage's result v through its output mapping (half: the bias's 0.5). */
static void out_expr(char *e, size_t n, uint32_t out, const char *v, const char *half)
{
    switch ((out >> 15) & 7) {
    case 1: snprintf(e, n, "(%s - %s)", v, half); break;            /* BIAS */
    case 2: snprintf(e, n, "(%s * 2.0)", v); break;                 /* SHIFTLEFT_1 */
    case 3: snprintf(e, n, "((%s - %s) * 2.0)", v, half); break;    /* SHIFTLEFT_1_BIAS */
    case 4: snprintf(e, n, "(%s * 4.0)", v); break;                 /* SHIFTLEFT_2 */
    case 6: snprintf(e, n, "(%s * 0.5)", v); break;                 /* SHIFTRIGHT_1 */
    default: snprintf(e, n, "(%s)", v); break;
    }
}

/* Writable combiner outputs. */
static const char *dst(unsigned r)
{
    switch (r & 15) {
    case 4: return "v0";
    case 5: return "v1";
    case 8: return "t0";
    case 9: return "t1";
    case 10: return "t2";
    case 11: return "t3";
    case 12: return "r0";
    case 13: return "r1";
    default: return NULL;                               /* DISCARD and read-only */
    }
}

static void stage(Buf *b, const HlePshKey *k, unsigned s)
{
    uint32_t ri = k->rgb_in[s], ro = k->rgb_out[s], ai = k->alpha_in[s], ao = k->alpha_out[s];
    unsigned c0 = (k->count & 0x1000) ? s : 0, c1 = 8 + ((k->count & 0x10000) ? s : 0);
    put(b, "  { /* combiner stage %u */\n"
           "    %svec4 C0 = col(pc.psc[%u]), C1 = col(pc.psc[%u]);\n", s, b->lp, c0, c1);
    const char *lp = b->lp;
    Rg v3[4], v1[4];                    /* A..D's ranges, rgb and alpha */
    static const char k_v[4] = { 'A', 'B', 'C', 'D' };
    for (unsigned i = 0; i < 4; i++) {
        put(b, "    %svec3 %c = ", lp, k_v[i]);
        v3[i] = in_expr(b, (ri >> (24 - 8 * i)) & 0xFF, false, false);
        put(b, ";\n    %sfloat %ca = ", lp, k_v[i]);
        v1[i] = in_expr(b, (ai >> (24 - 8 * i)) & 0xFF, true, false);
        put(b, ";\n");
    }
    /* MSB: bit 7 of the 8-bit value (D3D cnd: r0.a > 0.5); 1.0 * 0.5 is
     * 0xFF >> 1 = 0x7F, clear, and a bias's 0.5 is 0x80, set (b->half) */
    put(b, "    bool mx = %s;\n", (k->count & 0x100) ? "r0.a > 0.5"
                                                   : "(uint(r0.a * 255.0) & 1u) == 1u");
    put(b, "    %svec3 ab = %s, cd = %s;\n", lp, (ro & 0x2000) ? "vec3(dot(A, B))" : "A * B",
        (ro & 0x1000) ? "vec3(dot(C, D))" : "C * D");
    put(b, "    %svec3 ms = %s;\n", lp, (ro & 0x4000) ? "mx ? cd : ab" : "ab + cd");
    put(b, "    %sfloat aab = Aa * Ba, acd = Ca * Da, ams = %s;\n", lp,
        (ao & 0x4000) ? "mx ? acd : aab" : "aab + acd");
    char e[64];
    static const char *const k_rv[3] = { "ab", "cd", "ms" };
    static const char *const k_av[3] = { "aab", "acd", "ams" };
    Rg cr[3], ca[3];                    /* AB's, CD's and the sum's, rgb and alpha */
    for (unsigned i = 0; i < 2; i++) {
        cr[i] = rg_mul(v3[2 * i], v3[2 * i + 1]);
        if (ro & (i ? 0x1000 : 0x2000)) {
            cr[i] = rg_line(cr[i], 3, 0);
        }
        ca[i] = rg_mul(v1[2 * i], v1[2 * i + 1]);
    }
    cr[2] = ro & 0x4000 ? rg_join(cr[0], cr[1]) : rg_add(cr[0], cr[1]);
    ca[2] = ao & 0x4000 ? rg_join(ca[0], ca[1]) : rg_add(ca[0], ca[1]);
    for (unsigned i = 0; i < 3; i++) {
        cr[i] = out_range(ro, cr[i]);
        ca[i] = out_range(ao, ca[i]);
        out_expr(e, sizeof(e), ro, k_rv[i], b->half);
        out_clamp(b, k_rv[i], e, &cr[i]);
        out_expr(e, sizeof(e), ao, k_av[i], b->half);
        out_clamp(b, k_av[i], e, &ca[i]);
    }
    /* outputs: AB bits 4-7, CD bits 0-3, SUM bits 8-11 */
    static const unsigned k_shift[3] = { 4, 0, 8 };
    for (unsigned i = 0; i < 3; i++) {
        const char *d = dst(ro >> k_shift[i]);
        if (d) {
            put(b, "    %s.rgb = %s;\n", d, k_rv[i]);
            b->reg[(ro >> k_shift[i]) & 15][0] = cr[i];
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        const char *d = dst(ao >> k_shift[i]);
        if (d) {
            put(b, "    %s.a = %s;\n", d, k_av[i]);
            b->reg[(ao >> k_shift[i]) & 15][1] = ca[i];
        }
    }
    if (ro & 0x80000) {                                 /* AB_BLUE_TO_ALPHA */
        const char *d = dst(ro >> 4);
        if (d) {
            put(b, "    %s.a = ab.b;\n", d);
            b->reg[(ro >> 4) & 15][1] = cr[0];
        }
    }
    if (ro & 0x40000) {                                 /* CD_BLUE_TO_ALPHA */
        const char *d = dst(ro);
        if (d) {
            put(b, "    %s.a = cd.b;\n", d);
            b->reg[ro & 15][1] = cr[1];
        }
    }
    put(b, "  }\n");
}

/* e in [0, 1] as the final combiner takes it: "", or a clamp around it */
static Rg final_in(Buf *b, uint8_t in, bool alpha)
{
    if (!b->lean) {
        put(b, "clamp(");
        in_expr(b, in, alpha, true);
        put(b, ", 0.0, 1.0)");
        return (Rg){ 0, 1 };
    }
    const size_t at = b->len;
    Rg x = in_expr(b, in, alpha, true);
    if (b->overflow || (x.lo >= 0 && x.hi <= 1)) {
        return x;
    }
    b->len = at;
    put(b, "clamp(");
    in_expr(b, in, alpha, true);
    put(b, ", 0.0, 1.0)");
    return (Rg){ x.lo < 0 ? 0 : x.lo > 1 ? 1 : x.lo, x.hi > 1 ? 1 : x.hi < 0 ? 0 : x.hi };
}

/* outc's range */
static Rg final_combiner(Buf *b, const HlePshKey *k)
{
    uint32_t abcd = k->final_abcd, efg = k->final_efg;
    const char *lp = b->lp;
    put(b, "  %svec4 outc;\n", lp);
    if (!abcd && !efg) {
        /* No final combiner in the shader: the one D3D's fog setters push
         * (Otogi 0xfc362 / 0xfc3ce): A = fog.a, B = r0 or, with
         * SPECULARENABLE, v1 + r0 (clamped), C = fog.rgb, G = r0.a; without
         * fog, D = B (fogf is 1 then) */
        put(b, "  outc = vec4(mix(fogr.rgb, clamp(%s, 0.0, 1.0), fogf), clamp(r0.a, 0.0, 1.0));\n",
            k->specular ? "v1.rgb + r0.rgb" : "r0.rgb");
        return (Rg){ 0, 1 };
    }
    put(b, "  {\n    %svec4 C0 = col(pc.psc[16]), C1 = col(pc.psc[17]);\n", lp);
    put(b, "    %svec3 E = ", lp);
    Rg e = final_in(b, (efg >> 24) & 0xFF, false);
    put(b, ";\n    %svec3 F = ", lp);
    Rg f = final_in(b, (efg >> 16) & 0xFF, false);
    put(b, ";\n    %svec4 efp = vec4(E * F, 0.0);\n", lp);
    put(b, "    %svec4 v1r0 = vec4(%s + %s, 0.0);\n", lp,
        (efg & 0x40) ? "(1.0 - v1.rgb)" : "v1.rgb", (efg & 0x20) ? "(1.0 - r0.rgb)" : "r0.rgb");
    b->reg[15][0] = rg_mul(e, f);
    b->reg[15][1] = b->reg[14][1] = (Rg){ 0, 0 };
    Rg sum = rg_add((efg & 0x40) ? rg_line(b->reg[5][0], -1, 1) : b->reg[5][0],
                    (efg & 0x20) ? rg_line(b->reg[12][0], -1, 1) : b->reg[12][0]);
    if (efg & 0x80) {
        put(b, "    v1r0 = clamp(v1r0, 0.0, 1.0);\n");
        sum = (Rg){ 0, 1 };
    }
    b->reg[14][0] = sum;
    static const char k_v[4] = { 'A', 'B', 'C', 'D' };
    Rg v[4];
    for (unsigned i = 0; i < 4; i++) {
        put(b, "    %svec3 %c = ", lp, k_v[i]);
        v[i] = final_in(b, (abcd >> (24 - 8 * i)) & 0xFF, false);
        put(b, ";\n");
    }
    put(b, "    %sfloat G = ", lp);
    final_in(b, (efg >> 8) & 0xFF, true);
    put(b, ";\n"
           "    outc = vec4(A * B + (1.0 - A) * C + D, G);\n  }\n");
    return rg_add(rg_join(v[1], v[2]), v[3]);
}

static const char *k_cmp[8] = {
    "false", "a < r", "a == r", "a <= r", "a > r", "a != r", "a >= r", "true",
};

/* Shadow buffer at stage s: the stored depth compared with the r coordinate
 * (depth FUNC r, both in the format's range; PROJECT2D compares with 0),
 * the four results bilinearly weighted (percentage-closer filtering). */
static void shadow_sample(Buf *b, const HlePshKey *k, unsigned s, bool project3d)
{
    static const char *const k_max[4] = { "1.0", "16777215.0", "65535.0", "511.9375" };
    static const char *const k_op[8] = { "", "lessThan", "equal", "lessThanEqual", "greaterThan",
                                         "notEqual", "greaterThanEqual", "" };
    unsigned func = (k->shadow >> 4) & 7, fmt = (k->shadow_fmt >> (2 * s)) & 3;
    if (func == 0 || func == 7) {
        put(b, "  vec4 t%u = vec4(%s);\n", s, func ? "1.0" : "0.0");
        return;
    }
    const char *r = project3d ? "clamp(pq.z, 0.0, m)" : "0.0";
    if (k->lean) {
        /* the same comparison and weighting by the sampler, which carries
         * the function (hle_psh_shadow_op): four reads, compares and three
         * mixes written out were a third of OutRun 2's usual pixel shader */
        put(b, "  vec4 t%u;\n  { vec3 pq = nvproj(vTex%u);\n    vec2 uv = pq.xy;\n", s, s);
        if ((k->lin >> s) & 1) {
            put(b, "    uv /= vec2(textureSize(sampler2D(uTex2D[%u], uSmp[0]), 0));\n", s);
        }
        put(b, "    const float m = %s;\n"
               "    t%u = vec4(texture(sampler2DShadow(uTex2D[%u], uSmpS[%u]), vec3(uv, %s / m))); }\n",
            k_max[fmt], s, s, s + 1, r);
        return;
    }
    put(b, "  vec4 t%u;\n  { uint ti = pc.tex[%u] & 0xFFFFu, si = pc.tex[%u] >> 16;\n"
           "    vec3 pq = nvproj(vTex%u);\n"
           "    vec2 uv = pq.xy;\n"
           "    vec2 sz = vec2(textureSize(sampler2D(uTex2D[nonuniformEXT(ti)], uSmp[0]), 0));\n"
           "    if ((pc.flags & (1u << %uu)) != 0u)\n"
           /* a scaled surface's texel coordinates: sz / the resolution scale */
           "      uv /= sz / ((pc.flags & (256u << %uu)) != 0u ? float(pc.flags >> 24) : 1.0);\n"
           "    float m = %s, r = %s;\n"
           "    vec4 d = textureGather(sampler2D(uTex2D[nonuniformEXT(ti)], "
           "uSmp[nonuniformEXT(si)]), uv) * m;\n"
           "    vec4 p = vec4(%s(d, vec4(r)));\n"
           "    vec2 f = fract(uv * sz - 0.5);\n"
           "    t%u = vec4(mix(mix(p.w, p.z, f.x), mix(p.x, p.y, f.x), f.y));\n",
        s, s, s, s, s, s, k_max[fmt], r, k_op[func], s);
    if (k->debug == 17) {               /* debug view 17: stored depth, r, result */
        put(b, "    shdbg = vec4(d.x / m, r / m, t%u.x, 1.0);\n", s);
    }
    put(b, "  }\n");
}

unsigned hle_psh_shadow_op(unsigned func)
{
    /* the stored depth FUNC r here, r OP the stored depth in Vulkan */
    static const uint8_t k_op[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
    return k_op[func & 7];
}

/* The lean program's last step over its text: what the key settles is put
 * in. The stages' places (g_hle_glsl_fixed: stage s's image s, sampler
 * 1 + s), so a texture read is one instruction with the coordinates taken
 * straight from the vertices'; which stages take texel coordinates; a q of
 * 1, which saves a division; and the texture registers' precision. */
static size_t lean_text(char *src, size_t cap, const HlePshKey *k, const char *lp)
{
    const size_t n = strlen(src);
    size_t o = 0;
    char *out = malloc(cap);
    if (!out) {
        return 0;
    }
    for (size_t i = 0; i < n;) {
        const char *p = src + i;
        char rep[48];
        size_t used = 0;
        unsigned a;
        int len = 0;
        if (!strncmp(p, "pc.tex[", 7) && p[7] && p[8] == ']') {
            const char c = p[7], *u = c == 's' ? "" : "u";
            if (!strncmp(p + 9, " & 0xFFFFu", 10)) {
                len = snprintf(rep, sizeof(rep), "%c%s", c, u);
                used = 19;
            } else if (!strncmp(p + 9, " >> 16", 6)) {
                len = snprintf(rep, sizeof(rep), "1u + %c%s", c, u);
                used = 15;
            }
        } else if (!strncmp(p, "pc.flags & (", 12)) {
            len = snprintf(rep, sizeof(rep), "%uu & (", k->lin);
            used = 12;
        } else if (!strncmp(p, "nvproj(vTex", 11) && (a = (unsigned)(p[11] - '0')) < 4 && p[12] == ')' &&
                   ((k->tw1 >> a) & 1)) {
            len = snprintf(rep, sizeof(rep), "vTex%u.xyz", a);
            used = 13;
        } else if (*lp && !strncmp(p, "  vec4 t", 8) && p[8] >= '0' && p[8] <= '3') {
            len = snprintf(rep, sizeof(rep), "  %svec4 t", lp);
            used = 8;
        }
        if (!used) {
            rep[0] = *p;
            len = 1;
            used = 1;
        }
        if (o + (size_t)len >= cap) {
            free(out);
            return 0;
        }
        memcpy(out + o, rep, (size_t)len);
        o += (size_t)len;
        i += used;
    }
    out[o] = 0;
    memcpy(src, out, o + 1);
    free(out);
    return o;
}

/* The lean program's precision. The combiners are 9-bit fixed point: 16-bit
 * floats hold every value they can have, and their products to a tenth of an
 * 8-bit step. Not where a stage picks by r0.a's lowest bit (MUX on the LSB). */
static const char *lean_precision(const HlePshKey *k)
{
    for (unsigned s = 0; s < (k->count & 0xFF) && s < 8; s++) {
        if (((k->rgb_out[s] | k->alpha_out[s]) & 0x4000) && !(k->count & 0x100)) {
            return "";
        }
    }
    return "mediump ";
}

/* Whether a stage's texel is another's coordinates (16-bit data in it) */
static bool texel_coords(const HlePshKey *k)
{
    for (unsigned s = 1; s < 4; s++) {
        const unsigned m = (k->tex_modes >> (5 * s)) & 0x1F;
        if (m >= HLE_PST_BUMPENVMAP && m <= HLE_PST_DOT_RFLCT_SPEC_CONST) {
            return true;
        }
    }
    return false;
}

/* D3DTSS_ALPHAKILL: a fetched texel with alpha 0 discards the fragment. A
 * shadow-buffer stage's result is its alpha too: projected shadow receivers
 * (PGR2's car shadow) draw only where the compare passed. */
static void alpha_kill(Buf *b, const HlePshKey *k, unsigned s, unsigned m)
{
    if (((k->alpha_kill >> s) & 1) && m != HLE_PST_NONE && m != HLE_PST_PASSTHRU &&
        m != HLE_PST_CLIPPLANE && m != HLE_PST_DOTPRODUCT) {
        put(b, "  if (t%u.a == 0.0) discard;\n", s);
    }
}

size_t hle_psh_glsl(const HlePshKey *k, char *buf, size_t cap, unsigned *unsupported)
{
    Buf b = { .p = buf, .cap = cap, .half = "0.5", .lean = k->lean,
              .lp = k->lean ? lean_precision(k) : "" };
    for (unsigned r = 0; r < 16; r++) { /* 0, 6, 7 and r1: zero; r0.a is t0's */
        const bool unit = r && r != 6 && r != 7 && r != 13;
        b.reg[r][0].hi = unit && r != 12;
        b.reg[r][1].hi = unit;
    }
    const char *interp = k->flat ? "flat " : "";
    /* The combiners compute in signed fixed point, 1.0 = 0xFF: the bias
     * mappings' 0.5 is 0x80, its MSB set, while a halving of 1.0 is 0x7F,
     * clear; both are 0.5 in float. A MUX on r0.a's MSB tells them apart:
     * Halo 2's scope mask sets r0.a = 0.5 - t0.b (HALFBIAS_NEGATE) to pick
     * its black where t0.b is 0 (a dimmed view around the scope, black
     * lines) and a light blue elsewhere, and read as 0.5 it painted the
     * whole view light blue; PGR2's road halves t0.a (SHIFTRIGHT_1) and must
     * not pick at 1.0. Shaders with such a MUX take 0x80 / 0xFF for the
     * bias; the others keep 0.5 and their text (a colour moves by half an
     * 8-bit step only). A MUX on the LSB keeps 0.5 too: its test truncates
     * r0.a * 255, which lands a 0x80 bias's sums just under their integer
     * (no title is known to depend on its parity at a bias). */
    if (k->count & 0x100) {
        for (unsigned s = 0; s < (k->count & 0xFF) && s < 8; s++) {
            if ((k->rgb_out[s] | k->alpha_out[s]) & 0x4000) {
                b.half = "(128.0 / 255.0)";
                break;
            }
        }
    }
    unsigned unsup = 0;
    /* PSDotMapping HILO_1 (4) in a stage's field: dmap reads the 32-bit texel
     * as two 16-bit halves, hi A:R and lo G:B, over 65535 (as xemu). Read as
     * its R and G bytes mapped to -1..1, the depth buffer Halo 2's fog pass reads as
     * A8R8G8B8 (its top 16 bits in A:R) gave its fog-table lookup depth bits
     * 8-15, which wrap every 256 steps: stripes of fog and none across the
     * scenery, moving with the camera. */
    bool hilo1 = false;
    for (unsigned s = 0; s < 3; s++) {
        hilo1 |= ((k->dot_map >> (4 * s)) & 7) == 4;
    }
    put(&b, "#version 450\n#extension GL_EXT_nonuniform_qualifier : require\n%s",
        hle_push_glsl());
    put(&b, "layout(set = 0, binding = 0) uniform texture2D uTex2D[];\n"
            "layout(set = 0, binding = 1) uniform sampler uSmp[];\n"
            "layout(set = 0, binding = 2) uniform textureCube uTexCube[];\n"
            "layout(set = 0, binding = 3) uniform texture3D uTex3D[];\n"
            "layout(location = 0) %sin vec4 vDiffuse;\n"
            "layout(location = 1) %sin vec4 vSpecular;\n"
            "layout(location = 2) in vec4 vTex0;\n"
            "layout(location = 3) in vec4 vTex1;\n"
            "layout(location = 4) in vec4 vTex2;\n"
            "layout(location = 5) in vec4 vTex3i;\n"
            "layout(location = 6) in float vFog;\n"
            "%s%s%s"
            "layout(location = 0) out vec4 oColor;\n"
            "%svec4 col(uint c) { return unpackUnorm4x8(c).zyxw; }\n"
            "%s"
            "%s"
            /* Xbox linear (non-swizzled) textures use texel coordinates */
            "vec4 samp(uint s, vec2 uv) {\n"
            "  uint ti = pc.tex[s] & 0xFFFFu, si = pc.tex[s] >> 16;\n"
            "%s"
            "  if ((pc.flags & (1u << s)) != 0u)\n"
            "    uv /= vec2(textureSize(sampler2D(uTex2D[nonuniformEXT(ti)], uSmp[0]), 0)) /\n"
            "          ((pc.flags & (256u << s)) != 0u ? float(pc.flags >> 24) : 1.0);\n"
            "  return texture(sampler2D(uTex2D[nonuniformEXT(ti)], uSmp[nonuniformEXT(si)]), uv);\n"
            "}\n"
            "vec4 samp3(uint s, vec3 uvw) {\n"
            "  uint ti = pc.tex[s] & 0xFFFFu, si = pc.tex[s] >> 16;\n"
            "  return texture(sampler3D(uTex3D[nonuniformEXT(ti)], uSmp[nonuniformEXT(si)]), "
            "uvw);\n"
            "}\n"
            "vec4 sampc(uint s, vec3 dir) {\n"
            "  uint ti = pc.tex[s] & 0xFFFFu, si = pc.tex[s] >> 16;\n"
            "  return texture(samplerCube(uTexCube[nonuniformEXT(ti)], uSmp[nonuniformEXT(si)]), "
            "dir);\n"
            "}\n"
            /* PSDotMapping of a texture color to a vector */
            "vec3 dmap(uint m, vec4 c) {\n"
            "  if (m == 0u) return c.rgb;\n"
            "%s"
            "  if (m == 3u) { vec3 v = floor(c.rgb * 255.0 + 0.5);\n"
            "    return mix(v, v - 256.0, greaterThanEqual(v, vec3(128.0))) / 127.0; }\n"
            "  if (m >= 4u) { vec2 h = c.rg * 2.0 - 1.0;\n"
            "    return vec3(h, m == 4u ? 1.0 : sqrt(max(1.0 - dot(h, h), 0.0))); }\n"
            "  return c.rgb * 2.0 - 1.0;\n"
            "}\n"
            /* bytes as two's complement over 127 (bump offsets) */
            "vec2 sgn8(vec2 c) {\n"
            "  vec2 v = floor(c * 255.0 + 0.5);\n"
            "  return mix(v, v - 256.0, greaterThanEqual(v, vec2(128.0))) / 127.0;\n"
            "}\n"
            "void main() {\n"
            "  %svec4 v0 = vDiffuse, v1 = vSpecular;\n"
            "  vec4 vTex3 = %s;\n", interp, interp, k->wbuf ? HLE_WBUF_IN_GLSL : "",
        (k->fbfetch & ~HLE_FB_ZEQ) || k->sblend ?
            "layout(input_attachment_index = 0, set = 2, binding = 0) "
            "uniform subpassInput uFb;\n" : "",
        k->fbfetch & HLE_FB_ZEQ ? HLE_ZEQ_DECL_GLSL : k->lean && (k->shadow & 15) ?
            "layout(set = 0, binding = 1) uniform samplerShadow uSmpS[5];\n" : "", b.lp,
        /* (without the last clamp: it only shortens what no texture holds) */
        k->lean ? "vec3 nvproj(vec4 t) { return t.xyz * (abs(t.w) > 1.0e-30 ? 1.0 / t.w : 3.0e38); }\n" :
                  HLE_NVPROJ_GLSL,
        /* a linear texture kept to its own size (ff.h HLE_NVRECT_GLSL): the stage fog.w names */
        k->vol & HLE_PSH_RECT ? HLE_NVRECT_GLSL : "",
        k->vol & HLE_PSH_RECT ?
            "  { uint r = floatBitsToUint(pc.fog.w);\n"
            "    if (r != 0u && s == ((r >> 28 & 1u) | (r >> 30 & 2u)))\n"
            "      uv = nvrect(uv, (pc.flags & (256u << s)) != 0u ? 0.5 / float(pc.flags >> 24) : 0.5); }\n"
            : "",
        /* HILO_1: the texel's two 16-bit halves, unsigned, and 1 (only where a
         * stage maps so: other shaders' text, and their cached SPIR-V, stay) */
        hilo1 ? "  if (m == 4u) { uvec4 i = uvec4(c * 255.0 + 0.5);\n"
                "    return vec3(float(i.a << 8 | i.r), float(i.g << 8 | i.b), 65535.0) / 65535.0; }\n" : "",
        b.lp, k->point_sprite ? "vec4(gl_PointCoord, 1.0, 1.0)" : "vTex3i");
    if (k->wbuf) {
        put(&b, HLE_WBUF_CALC_GLSL);
    }
    /* the table modes' distance: signed, as D3D's fog modes (LTCG 5849
     * 0x5421d0: 0x2601 linear, 0x800 / 0x801 exp, never the _ABS ones);
     * Conker's menu room fogs by a program's oFog that is negative */
    const char *fd = k->fog_abs ? "abs(vFog)" : "vFog";
    switch (k->fog) {
    case 0:  put(&b, "  float fogf = 1.0;\n"); break;
    /* vertex fog: a NaN factor (D3D's linear scale / bias are -inf, NaN when
     * FOGSTART == FOGEND: Otogi's characters) is 1, unfogged, as the NV2A
     * shows them (its min / max keep the number) */
    case 1:  put(&b, "  float fogf = isnan(vFog) ? 1.0 : clamp(vFog, 0.0, 1.0);\n"); break;
    /* the table modes too: the NV2A's linear mode is the same hardware
     * (push-buffer mode decodes D3D's vertex fog as linear, p0 1 / p1 1), so
     * Otogi 2's NaN fog coordinates turned every surface the fog colour */
    case 2:  put(&b, "  float fogf = exp(-%s * pc.fog.z);\n", fd); break;
    case 3:  put(&b, "  float fd = %s * pc.fog.z;\n"
                     "  float fogf = exp(-fd * fd);\n", fd); break;
    default: put(&b, "  float fogf = (pc.fog.y - %s) / (pc.fog.y - pc.fog.x);\n", fd); break;
    }
    if (k->fog >= 2) {
        put(&b, "  fogf = isnan(fogf) ? 1.0 : clamp(fogf, 0.0, 1.0);\n");
    }
    put(&b, "  %svec4 fogr = vec4(col(pc.fog_color).rgb, fogf);\n"
            "  float dot1 = 0.0, dot2 = 0.0, dot3 = 0.0;\n%s", b.lp,
        k->debug == 17 ? "  vec4 shdbg = vec4(0.0, 0.0, 0.0, 1.0);\n" : "");
    for (unsigned s = 0; s < 4; s++) {
        unsigned m = (k->tex_modes >> (5 * s)) & 0x1F;
        /* dot-product stages: the texture coordinates dotted with the
         * stage's input texture (PSInputTexture) through PSDotMapping */
        unsigned in = s == 3 ? (k->input_tex >> 20) & 3 : s == 2 ? (k->input_tex >> 16) & 1 : 0;
        unsigned dm = s ? (k->dot_map >> (4 * (s - 1))) & 7 : 0;
        bool dotmode = s && (m == HLE_PST_DOTPRODUCT || (m >= HLE_PST_DOT_ST &&
                                                         m <= HLE_PST_DOT_STR_CUBE) ||
                             m == HLE_PST_DOT_RFLCT_SPEC_CONST);
        if (dotmode) {
            put(&b, "  dot%u = dot(vTex%u.xyz, dmap(%uu, t%u));\n", s, s, dm, in);
        }
        if (s == 2 && m == HLE_PST_DOT_RFLCT_DIFF) {
            /* the diffuse lookup needs stage 3's dot, computed here first */
            unsigned in3 = (k->input_tex >> 20) & 3, dm3 = (k->dot_map >> 8) & 7;
            put(&b, "  dot3 = dot(vTex3.xyz, dmap(%uu, t%u));\n", dm3, in3);
        }
        if ((k->fbfetch >> s) & 1) {
            /* the target drawn into: this pixel as the earlier draws left it
             * (an 8-bit target holds blue: back to its colour) */
            put(&b, "  vec4 t%u = subpassLoad(uFb)%s;\n", s, k->out_bgra ? ".bgra" : "");
            alpha_kill(&b, k, s, m);
            continue;
        }
        if (((k->shadow >> s) & 1) && (m == HLE_PST_PROJECT2D || m == HLE_PST_PROJECT3D)) {
            shadow_sample(&b, k, s, m == HLE_PST_PROJECT3D);
            alpha_kill(&b, k, s, m);
            continue;
        }
        switch (m) {
        case HLE_PST_NONE:
            /* a stage with no texture reads opaque black, as an unbound D3D
             * texture samples: Voodoo Vince draws its cutscene letterbox
             * as t0 * v0 (black diffuse, SRCALPHA blending) with nothing on
             * stage 0; with t0.a 0 the bars blended to nothing */
            put(&b, "  vec4 t%u = vec4(0.0, 0.0, 0.0, 1.0);\n", s);
            break;
        case HLE_PST_PASSTHRU:
            put(&b, "  vec4 t%u = clamp(vTex%u, 0.0, 1.0);\n", s, s);
            break;
        case HLE_PST_CLIPPLANE:
            put(&b, "  vec4 t%u = vec4(0.0);\n", s);
            for (unsigned c = 0; c < 4; c++) {
                put(&b, "  if (vTex%u.%c %s 0.0) discard;\n", s, "xyzw"[c],
                    ((k->compare >> (4 * s + c)) & 1) ? ">=" : "<");
            }
            break;
        case HLE_PST_PROJECT2D:
            put(&b, (k->vol >> s) & 1 ? "  vec4 t%u = samp3(%uu, vec3(nvproj(vTex%u).xy, 0.0));\n"
                                      : "  vec4 t%u = samp(%uu, nvproj(vTex%u).xy);\n", s, s, s);
            break;
        case HLE_PST_PROJECT3D:
            put(&b, "  vec4 t%u = samp3(%uu, nvproj(vTex%u));\n", s, s, s);
            break;
        case HLE_PST_CUBEMAP:
            put(&b, "  vec4 t%u = sampc(%uu, vTex%u.xyz);\n", s, s, s);
            break;
        case HLE_PST_BUMPENVMAP:
        case HLE_PST_BUMPENVMAP_LUM: {
            /* offset texture: the input stage's (b, g) as signed bytes (du,
             * dv) through the bump matrix (column-major, as the NV2A takes
             * BUMPENVMAT 00, 01, 10, 11) move this stage's coordinates; LUM
             * scales the RGB by LSCALE * the input's r + LOFFSET */
            unsigned in = s == 3 ? (k->input_tex >> 20) & 3 : s == 2 ? (k->input_tex >> 16) & 1 : 0;
            if (!s) {
                unsup |= 1u << m;
                put(&b, "  vec4 t0 = samp(0u, nvproj(vTex0).xy);\n");
                break;
            }
            static const char *const mat[4][2] = {
                { "", "" }, { "pc.bump.x", "pc.bump.y" }, { "pc.bump.z", "pc.bump.w" },
                { "pc.bump3.x", "pc.bump3.y" } };
            put(&b, "  vec4 t%u;\n"
                    "  { vec2 d = mat2(unpackHalf2x16(%s), unpackHalf2x16(%s)) * "
                    "sgn8(t%u.bg);\n", s, mat[s][0], mat[s][1], in);
            if ((k->vol >> s) & 1) {            /* a volume: r passes through (Conker's
                                                 * electricity, animated along r) */
                put(&b, "    t%u = samp3(%uu, vec3(nvproj(vTex%u).xy + d, vTex%u.z));\n",
                    s, s, s, s);
            } else {
                put(&b, "    t%u = samp(%uu, nvproj(vTex%u).xy + d);\n", s, s, s);
            }
            if (m == HLE_PST_BUMPENVMAP_LUM) {
                put(&b, "    vec2 l = unpackHalf2x16(pc.bumpl[%u]);\n"
                        "    t%u.rgb *= clamp(l.x * t%u.r + l.y, 0.0, 1.0);\n", s - 1, s, in);
            }
            put(&b, "  }\n");
            break;
        }
        case HLE_PST_DPNDNT_AR:
        case HLE_PST_DPNDNT_GB: {
            /* dependent read: the input stage's (a, r) or (g, b), colours in
             * 0..1, are this stage's 2D coordinates, normalised whatever the
             * texture's layout. Mercenaries' sky dome looks its fade up by
             * the scene depth's top bytes (the depth read as A8R8G8B8): at
             * its own coordinates (none written) the fade was 0 and the sky
             * black. */
            unsigned in = s == 3 ? (k->input_tex >> 20) & 3 : s == 2 ? (k->input_tex >> 16) & 1 : 0;
            if (!s) {
                unsup |= 1u << m;
                put(&b, "  vec4 t0 = samp(0u, nvproj(vTex0).xy);\n");
                break;
            }
            put(&b, "  vec4 t%u;\n"
                    "  { uint ti = pc.tex[%u] & 0xFFFFu, si = pc.tex[%u] >> 16;\n"
                    "    t%u = texture(sampler2D(uTex2D[nonuniformEXT(ti)], "
                    "uSmp[nonuniformEXT(si)]), t%u.%s); }\n",
                s, s, s, s, in, m == HLE_PST_DPNDNT_AR ? "ar" : "gb");
            break;
        }
        case HLE_PST_DOT_STR_3D:                    /* stage 3: (dot1, dot2, dot3) */
            put(&b, "  vec4 t%u = samp3(%uu, vec3(dot1, dot2, dot3));\n", s, s);
            break;
        case HLE_PST_DOTPRODUCT:
            put(&b, "  vec4 t%u = vec4(0.0);\n", s);
            break;
        case HLE_PST_DOT_ST:
            /* the previous stage's dot and this one's: (dot1, dot2) on stage
             * 2, (dot2, dot3) on stage 3 (texm3x2pad / texm3x2tex on stages 2
             * and 3). Read at (dot1, dot2) on stage 3, Splinter Cell Chaos
             * Theory's thermal vision (stage 2 DOTPRODUCT, stage 3 DOT_ST over
             * the heat image, a shimmer by a noise map) took one column of
             * the image at a height set by one dot: vertical stripes */
            put(&b, "  vec4 t%u = samp(%uu, vec2(dot%u, dot%u));\n", s, s, s - 1, s);
            break;
        case HLE_PST_DOT_STR_CUBE:                  /* stage 3: N */
            put(&b, "  vec4 t%u = sampc(%uu, vec3(dot1, dot2, dot3));\n", s, s);
            break;
        case HLE_PST_DOT_RFLCT_DIFF:                /* stage 2: N */
            put(&b, "  vec4 t%u = sampc(%uu, vec3(dot1, dot2, dot3));\n", s, s);
            break;
        case HLE_PST_DOT_RFLCT_SPEC:                /* stage 3: N reflected about E */
        case HLE_PST_DOT_RFLCT_SPEC_CONST:          /* (E = the eye vector: q coordinates) */
            put(&b, "  vec4 t%u;\n  { vec3 n = vec3(dot1, dot2, dot3), "
                    "e = vec3(vTex1.w, vTex2.w, vTex3.w);\n"
                    "    t%u = sampc(%uu, 2.0 * n * dot(n, e) / max(dot(n, n), 1e-8) - e); }\n",
                s, s, s);
            if (m == HLE_PST_DOT_RFLCT_SPEC_CONST) {
                unsup |= 1u << m;
            }
            break;
        default:                        /* volume, BRDF, DOT_ZW, dependent AR/GB */
            unsup |= 1u << m;
            put(&b, "  vec4 t%u = samp(%uu, nvproj(vTex%u).xy); /* mode %u */\n",
                s, s, s, m);
            break;
        }
        alpha_kill(&b, k, s, m);
    }
    put(&b, "  %svec4 r0 = vec4(0.0, 0.0, 0.0, t0.a), r1 = vec4(0.0);\n"
            "  vec4 t0s = t0, t3s = t3;\n", b.lp);      /* as sampled (debug views 15, 16) */
    unsigned n = k->count & 0xFF;
    for (unsigned s = 0; s < n && s < 8; s++) {
        stage(&b, k, s);
    }
    const Rg last = final_combiner(&b, k);
    if (!k->lean || last.hi > 1) {
        put(&b, "  outc = clamp(outc, 0.0, 1.0);\n");
    }
    if (k->alpha_test && k->alpha_func < 8) {
        put(&b, "  { %sfloat a = outc.a, r = pc.alpha_ref; if (!(%s)) discard; }\n", b.lp,
            k_cmp[k->alpha_func]);
    }
    if (k->fbfetch & HLE_FB_ZEQ) {
        put(&b, "%s", HLE_ZEQ_TEST_GLSL(k->fbfetch));
    }
    static const char *const k_dbg[17] = {
        "outc", "t0", "v0", "r0", "vec4(vec3(fogf), 1.0)", "v1", "t3", "vec4(vec3(r0.a), 1.0)",
        "t2",
        /* 16-pixel bands: stage 1 (a shadow compare), its r / 65535 */
        ("((int(gl_FragCoord.y) & 16) == 0 ? t1 : "
         "vec4(vec3(clamp(vTex1.z / vTex1.w / 65535.0, 0.0, 1.0)), 1.0))"),
        "vec4(vec3(vSpecular.a), 1.0)", "vec4(vec3(t0.a), 1.0)", "vec4(vec3(t3.a), 1.0)",
        "vec4(fract(vTex3.xy / vTex3.w), 0.0, 1.0)", "vec4(clamp(abs(vTex3.xyz) * 0.25, 0.0, 1.0), 1.0)",
        "t3s", "t0s" };
    /* 17: shadow-buffer draws show (stored depth, r, result) / range, others as is */
    const char *dbg = k->debug < 17 ? k_dbg[k->debug] :
                      k->debug == 17 && (k->shadow & 15) ? "shdbg" :
                      k->debug == 18 ? "vec4(1.0, 0.0, 1.0, 1.0)" :
                      k->debug == 19 ? "t1" : k->debug == 20 ? "r1" :
                      /* stage 2's coordinates: |str| / 4, direction, NaN / Inf, and
                       * its cube sampled along a fixed direction */
                      k->debug == 21 ? "vec4(clamp(abs(vTex2.xyz) * 0.25, 0.0, 1.0), 1.0)" :
                      k->debug == 22 ? "vec4(normalize(vTex2.xyz) * 0.5 + 0.5, 1.0)" :
                      k->debug == 23 ? "vec4(any(isnan(vTex2)) ? 1.0 : 0.0, "
                                       "any(isinf(vTex2)) ? 1.0 : 0.0, 0.0, 1.0)" :
                      k->debug == 24 ? "sampc(2u, vec3(0.3, 0.5, 0.8))" : "outc";
    put(&b, "  oColor = %s;\n%s", dbg, k->out_bgra ? "  oColor = oColor.bgra;\n" : "");
    if (k->sblend) {
        put(&b, "  { ivec4 sv = ivec4(floor(clamp(%s, 0.0, 1.0) * 255.0 + 0.5));\n"
        "    ivec4 dv = ivec4(floor(clamp(subpassLoad(uFb), 0.0, 1.0) * 255.0 + 0.5));\n"
        "    sv -= 256 * (sv >> 7); dv -= 256 * (dv >> 7);\n"
        "    ivec4 r = clamp(dv %s sv, ivec4(-128), ivec4(127));\n"
        "    oColor = vec4(r & 255) / 255.0; }\n", "oColor", k->sblend == 1 ? "+" : "-");
    }
    put(&b, "%s}\n", k->wbuf ? HLE_WBUF_STORE_GLSL : "");
    if (unsupported) {
        *unsupported = unsup;
    }
    if (k->lean && !b.overflow) {
        return lean_text(buf, cap, k, texel_coords(k) ? "" : b.lp);
    }
    return b.overflow ? 0 : b.len;
}
