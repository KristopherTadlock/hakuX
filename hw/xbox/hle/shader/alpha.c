/*
 * hakuX HLE GPU — whether a draw's alpha test can reject anything (alpha.h).
 */
#include <math.h>
#include <string.h>

#include "hw/xbox/hle/shader/alpha.h"
#include "hw/xbox/hle/shader/ffhw.h"
#include "hw/xbox/hle/tex/xdk.h"
#include "subprojects/nv2a_vsh_cpu/src/nv2a_vsh_disassembler.h"

/* ---- the combiners on intervals (psh.c's GLSL, term by term) ---- */

typedef struct Iv {
    float lo, hi;
} Iv;
typedef struct Reg {
    Iv c, a;                            /* any of red, green and blue; alpha */
} Reg;

static const Iv k_unit = { 0.0f, 1.0f }, k_zero = { 0.0f, 0.0f }, k_one = { 1.0f, 1.0f };

static Iv iv_clamp(Iv x, float lo, float hi)
{
    return (Iv){ fminf(fmaxf(x.lo, lo), hi), fminf(fmaxf(x.hi, lo), hi) };
}

static Iv iv_add(Iv x, Iv y)
{
    return (Iv){ x.lo + y.lo, x.hi + y.hi };
}

/* x times s, plus o */
static Iv iv_line(Iv x, float s, float o)
{
    return s < 0.0f ? (Iv){ x.hi * s + o, x.lo * s + o } : (Iv){ x.lo * s + o, x.hi * s + o };
}

static Iv iv_mul(Iv x, Iv y)
{
    const float a = x.lo * y.lo, b = x.lo * y.hi, c = x.hi * y.lo, d = x.hi * y.hi;
    return (Iv){ fminf(fminf(a, b), fminf(c, d)), fmaxf(fmaxf(a, b), fmaxf(c, d)) };
}

static Iv iv_join(Iv x, Iv y)
{
    return (Iv){ fminf(x.lo, y.lo), fmaxf(x.hi, y.hi) };
}

/* the biases' half: 0.5 or 128 / 255 (psh.c Buf.half) */
static Iv iv_half(Iv x, float sign)
{
    return iv_add(x, sign < 0.0f ? (Iv){ -128.0f / 255.0f, -0.5f } : (Iv){ 0.5f, 128.0f / 255.0f });
}

static Iv byte_iv(uint32_t v)
{
    const float f = (float)(v & 0xFF) / 255.0f;
    return (Iv){ f, f };
}

static Reg constant(uint32_t argb)
{
    return (Reg){ iv_join(iv_join(byte_iv(argb), byte_iv(argb >> 8)), byte_iv(argb >> 16)),
                  byte_iv(argb >> 24) };
}

/* A combiner's input: alpha: the alpha portion (its other source is blue) */
static Iv input(const Reg r[16], uint8_t in, bool alpha, bool final)
{
    const unsigned n = in & 15;
    const Reg z = { k_zero, k_zero };
    const Reg *g = !final && n >= 14 ? &z : &r[n];
    const Iv x = (in & 0x10) ? g->a : g->c;
    const Iv p = { fmaxf(x.lo, 0.0f), fmaxf(x.hi, 0.0f) };
    (void)alpha;
    switch ((in >> 5) & 7) {
    case 0:  return p;
    case 1:  return iv_line(iv_clamp(x, 0.0f, 1.0f), -1.0f, 1.0f);
    case 2:  return iv_line(p, 2.0f, -1.0f);
    case 3:  return iv_line(p, -2.0f, 1.0f);
    case 4:  return iv_half(p, -1.0f);
    case 5:  return iv_half(iv_line(p, -1.0f, 0.0f), 1.0f);
    case 6:  return x;
    default: return iv_line(x, -1.0f, 0.0f);
    }
}

static Iv output(Iv v, uint32_t out)
{
    switch ((out >> 15) & 7) {
    case 1:  v = iv_half(v, -1.0f); break;
    case 2:  v = iv_line(v, 2.0f, 0.0f); break;
    case 3:  v = iv_line(iv_half(v, -1.0f), 2.0f, 0.0f); break;
    case 4:  v = iv_line(v, 4.0f, 0.0f); break;
    case 6:  v = iv_line(v, 0.5f, 0.0f); break;
    default: break;
    }
    return iv_clamp(v, -1.0f, 1.0f);
}

/* a combiner's writable registers, else NULL */
static Reg *dest(Reg r[16], unsigned n)
{
    n &= 15;
    return n == 4 || n == 5 || (n >= 8 && n <= 13) ? &r[n] : NULL;
}

/* A texture mode whose result is the stage's texture as sampled */
static bool plain_sample(unsigned m)
{
    return m == HLE_PST_PROJECT2D || m == HLE_PST_PROJECT3D || m == HLE_PST_CUBEMAP ||
           m == HLE_PST_BUMPENVMAP || m == HLE_PST_BUMPENVMAP_LUM;
}

uint8_t hle_psh_kills(const HlePshKey *k, const HleAlphaIn *in)
{
    uint8_t kill = k->alpha_kill;
    for (unsigned s = 0; s < 4; s++) {
        if (plain_sample((k->tex_modes >> (5 * s)) & 0x1F) && !(((k->shadow | k->fbfetch) >> s) & 1) &&
            in->tex[s] >= 1.0f / 255.0f) {
            kill &= (uint8_t)~(1u << s);
        }
    }
    return kill;
}

float hle_psh_alpha_min(const HlePshKey *k, const HleAlphaIn *in, const uint32_t *psc)
{
    Reg r[16];
    memset(r, 0, sizeof(r));
    r[3] = (Reg){ k_unit, k_unit };     /* fog */
    r[4] = (Reg){ k_unit, { in->diffuse, 1.0f } };
    r[5] = (Reg){ k_unit, k_unit };
    for (unsigned s = 0; s < 4; s++) {
        const unsigned m = (k->tex_modes >> (5 * s)) & 0x1F;
        r[8 + s] = (Reg){ k_unit, k_unit };
        if (((k->shadow | k->fbfetch) >> s) & 1) {
            continue;
        }
        if (m == HLE_PST_NONE) {
            r[8 + s] = (Reg){ k_zero, k_one };
        } else if (plain_sample(m)) {   /* else coordinates, dot products, dependent reads */
            r[8 + s].a.lo = in->tex[s];
        }
    }
    r[12] = (Reg){ k_zero, r[8].a };
    const unsigned n = k->count & 0xFF;
    for (unsigned s = 0; s < n && s < 8; s++) {
        const uint32_t ri = k->rgb_in[s], ro = k->rgb_out[s], ai = k->alpha_in[s],
                       ao = k->alpha_out[s];
        r[1] = constant(psc[(k->count & 0x1000) ? s : 0]);
        r[2] = constant(psc[8 + ((k->count & 0x10000) ? s : 0)]);
        Iv c[4], a[4];
        for (unsigned i = 0; i < 4; i++) {
            c[i] = input(r, (ri >> (24 - 8 * i)) & 0xFF, false, false);
            a[i] = input(r, (ai >> (24 - 8 * i)) & 0xFF, true, false);
        }
        Iv ab = iv_mul(c[0], c[1]), cd = iv_mul(c[2], c[3]);
        ab = (ro & 0x2000) ? iv_line(ab, 3.0f, 0.0f) : ab;      /* a dot product */
        cd = (ro & 0x1000) ? iv_line(cd, 3.0f, 0.0f) : cd;
        const Iv aab = iv_mul(a[0], a[1]), acd = iv_mul(a[2], a[3]);
        const Iv vc[3] = { output(ab, ro), output(cd, ro),
                           output((ro & 0x4000) ? iv_join(ab, cd) : iv_add(ab, cd), ro) };
        const Iv va[3] = { output(aab, ao), output(acd, ao),
                           output((ao & 0x4000) ? iv_join(aab, acd) : iv_add(aab, acd), ao) };
        static const unsigned k_shift[3] = { 4, 0, 8 };
        Reg *d;
        for (unsigned i = 0; i < 3; i++) {
            if ((d = dest(r, ro >> k_shift[i]))) {
                d->c = vc[i];
            }
        }
        for (unsigned i = 0; i < 3; i++) {
            if ((d = dest(r, ao >> k_shift[i]))) {
                d->a = va[i];
            }
        }
        if ((ro & 0x80000) && (d = dest(r, ro >> 4))) {         /* AB_BLUE_TO_ALPHA */
            d->a = vc[0];
        }
        if ((ro & 0x40000) && (d = dest(r, ro))) {              /* CD_BLUE_TO_ALPHA */
            d->a = vc[1];
        }
    }
    if (!k->final_abcd && !k->final_efg) {
        return iv_clamp(r[12].a, 0.0f, 1.0f).lo;
    }
    r[1] = constant(psc[16]);
    r[2] = constant(psc[17]);
    r[14] = r[15] = (Reg){ { 0.0f, 2.0f }, k_zero };            /* v1 + r0, E * F */
    r[14].c.lo = -1.0f;
    return iv_clamp(input(r, (k->final_efg >> 8) & 0xFF, true, true), 0.0f, 1.0f).lo;
}

bool hle_alpha_always(unsigned func, float ref, float lo)
{
    const float spare = 0.5f / 255.0f;
    switch (func) {
    case 6:                                                     /* GREATEREQUAL */
        if (ref <= 0.0f) {
            return true;
        }
        /* fall through */
    case 4:                                                     /* GREATER */
    case 5:  return lo > ref + spare;                           /* NOTEQUAL */
    case 7:  return true;                                       /* ALWAYS */
    default: return false;
    }
}

/* ---- textures ---- */

/* the lowest of the bytes at p + off, one every step */
static uint8_t bytes_min(const uint8_t *p, size_t n, unsigned step, unsigned off)
{
    uint8_t m = 255;
    for (size_t i = off; i < n && m;) {
        const size_t e = i + 4096 * step < n ? i + 4096 * step : n;     /* stops at a 0 */
        uint8_t b = 255;
        for (; i < e; i += step) {
            b = p[i] < b ? p[i] : b;
        }
        m = b < m ? b : m;
    }
    return m;
}

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

/* DXT1: 255 unless a block of three colours (c0 <= c1) uses the fourth */
static uint8_t dxt1_min(const uint8_t *p, size_t n)
{
    for (size_t i = 0; i + 8 <= n; i += 8) {
        if (rd16(p + i) <= rd16(p + i + 2)) {
            const uint32_t x = rd16(p + i + 4) | (uint32_t)rd16(p + i + 6) << 16;
            if (x & (x >> 1) & 0x55555555u) {
                return 0;
            }
        }
    }
    return 255;
}

/* DXT3's 4-bit alphas; DXT5's two ends, and 0 where a block of six uses it */
static uint8_t dxt35_min(const uint8_t *p, size_t n, bool dxt5)
{
    uint8_t m = 255;
    for (size_t i = 0; i + 16 <= n && m; i += 16) {
        const uint8_t *b = p + i;
        if (!dxt5) {
            for (unsigned j = 0; j < 8; j++) {
                const uint8_t l = (b[j] & 15) * 17, h = (b[j] >> 4) * 17;
                m = l < m ? l : m;
                m = h < m ? h : m;
            }
            continue;
        }
        uint8_t lo = b[0] < b[1] ? b[0] : b[1];
        uint64_t x = 0;
        for (unsigned j = 0; j < 6; j++) {
            x |= (uint64_t)b[2 + j] << (8 * j);
        }
        if (b[0] > b[1] && !x) {
            lo = b[0];                  /* every texel is the first end */
        }
        for (unsigned j = 0; b[0] <= b[1] && j < 16; j++) {
            lo = ((x >> (3 * j)) & 7) == 6 ? 0 : lo;
        }
        m = lo < m ? lo : m;
    }
    return m;
}

uint8_t hle_texels_alpha_min(uint32_t xfmt, const uint8_t *p, size_t n, const uint32_t *pal,
                             uint32_t npal)
{
    uint8_t m = 255;
    switch (xfmt) {
    case HLE_XFMT_X8R8G8B8: case HLE_XFMT_LIN_X8R8G8B8: case HLE_XFMT_R5G6B5:
    case HLE_XFMT_LIN_R5G6B5: case HLE_XFMT_X1R5G5B5: case HLE_XFMT_LIN_X1R5G5B5:
    case HLE_XFMT_L8: case HLE_XFMT_LIN_L8:
        return 255;
    case HLE_XFMT_A8R8G8B8: case HLE_XFMT_LIN_A8R8G8B8:
    case HLE_XFMT_A8B8G8R8: case HLE_XFMT_LIN_A8B8G8R8:
        return bytes_min(p, n, 4, 3);
    case HLE_XFMT_A8L8: case HLE_XFMT_LIN_A8L8:
        return bytes_min(p, n, 2, 1);
    case HLE_XFMT_A8: case HLE_XFMT_LIN_A8: case HLE_XFMT_AL8: case HLE_XFMT_LIN_AL8:
        return bytes_min(p, n, 1, 0);
    case HLE_XFMT_A1R5G5B5: case HLE_XFMT_LIN_A1R5G5B5:
        for (size_t i = 1; i < n; i += 2) {
            if (!(p[i] & 0x80)) {
                return 0;
            }
        }
        return 255;
    case HLE_XFMT_A4R4G4B4: case HLE_XFMT_LIN_A4R4G4B4:
        for (size_t i = 1; i < n && m; i += 2) {
            const uint8_t a = (p[i] >> 4) * 17;
            m = a < m ? a : m;
        }
        return m;
    case HLE_XFMT_P8:
        for (uint32_t i = 0; i < npal; i++) {
            const uint8_t a = (uint8_t)(pal[i] >> 24);
            m = a < m ? a : m;
        }
        return npal ? m : 0;
    case HLE_XFMT_DXT1:
        return dxt1_min(p, n);
    case HLE_XFMT_DXT3: case HLE_XFMT_DXT5:
        return dxt35_min(p, n, xfmt == HLE_XFMT_DXT5);
    default:
        return 0;
    }
}

/* ---- vertex programs ---- */

/* (the parser sets is_relative for constants only) */
static HleD0a source(HleD0a t[13][4], const Nv2aVshInput *in, unsigned comp)
{
    const HleD0a none = { HLE_D0A_UNKNOWN, 0, 0, false };
    const uint8_t c = in->swizzle[comp] & 3;
    HleD0a r = none;
    if (in->type == NV2ART_TEMPORARY && in->index <= 12) {
        r = t[in->index][c];
    } else if (in->type == NV2ART_INPUT) {
        r = (HleD0a){ HLE_D0A_INPUT, in->index & 15, c, false };
    } else if (in->type == NV2ART_CONTEXT && !in->is_relative && in->index < 192) {
        r = (HleD0a){ HLE_D0A_CONST, (uint8_t)in->index, c, false };
    }
    r.neg = r.neg != in->is_negated;
    return r;
}

/* Every operation followed (a whole program's: 2 a slot, 4 components) */
#define MAX_NODES (136 * 2 * 4)
typedef struct Nodes {
    unsigned n;
    struct {
        uint8_t op;
        bool used;
        uint16_t a[3];                  /* node of an OP operand */
        HleD0a r[3];
    } v[MAX_NODES];
} Nodes;

/* One component of an operation's result. A temporary holds a node as OP
 * with its number over reg and comp (HleD0a.reg is a byte). */
static HleD0a result(Nodes *g, HleD0a t[13][4], const Nv2aVshOperation *o, unsigned c)
{
    const HleD0a none = { HLE_D0A_UNKNOWN, 0, 0, false };
    unsigned n;
    switch (o->opcode) {
    case NV2AOP_MOV: return source(t, &o->inputs[0], c);
    case NV2AOP_LIT: return c == 0 || c == 3 ? (HleD0a){ HLE_D0A_ONE, 0, 0, false } : none;
    case NV2AOP_MUL: case NV2AOP_ADD: case NV2AOP_MIN: case NV2AOP_MAX:
    case NV2AOP_SGE: case NV2AOP_SLT: n = 2; break;
    case NV2AOP_MAD: n = 3; break;
    default: return none;
    }
    if (g->n >= MAX_NODES) {
        return none;
    }
    const unsigned i = g->n++;
    g->v[i].op = (uint8_t)o->opcode;
    g->v[i].used = false;
    for (unsigned k = 0; k < 3; k++) {
        g->v[i].r[k] = k < n ? source(t, &o->inputs[k], c) : none;
        g->v[i].a[k] = (uint16_t)(g->v[i].r[k].reg | g->v[i].r[k].comp << 8);
    }
    return (HleD0a){ HLE_D0A_OP, (uint8_t)i, (uint8_t)(i >> 8), false };
}

/* The nodes root takes, in order, as m; false: too many */
static bool gather(Nodes *g, unsigned root, HleD0aMath *m)
{
    uint8_t at[MAX_NODES];
    memset(m, 0, sizeof(*m));
    g->v[root].used = true;
    for (unsigned i = root + 1; i-- > 0;) {
        for (unsigned k = 0; g->v[i].used && k < 3; k++) {
            if (g->v[i].r[k].kind == HLE_D0A_OP) {
                g->v[g->v[i].a[k]].used = true;     /* always an earlier one */
            }
        }
    }
    for (unsigned i = 0; i <= root; i++) {
        if (!g->v[i].used) {
            continue;
        }
        if (m->n == HLE_D0A_MAX_OPS) {
            return false;
        }
        m->op[m->n].op = g->v[i].op;
        for (unsigned k = 0; k < 3; k++) {
            HleD0a r = g->v[i].r[k];
            if (r.kind == HLE_D0A_OP) {
                r.reg = at[g->v[i].a[k]];
                r.comp = 0;
            } else if (r.kind == HLE_D0A_INPUT) {
                if (m->in.kind == HLE_D0A_UNKNOWN) {
                    m->in = (HleD0a){ HLE_D0A_INPUT, r.reg, r.comp, false };
                } else if (m->in.reg != r.reg || m->in.comp != r.comp) {
                    r.kind = HLE_D0A_UNKNOWN;       /* one is followed */
                }
            }
            m->op[m->n].a[k] = r;
        }
        at[i] = m->n++;
    }
    return true;
}

HleD0a hle_vsh_d0a(const uint32_t *tokens, unsigned nslots, HleD0aMath *m)
{
    const HleD0a none = { HLE_D0A_UNKNOWN, 0, 0, false };
    if (nslots == HLE_FFHW_SLOTS && tokens[0] == HLE_FFHW_MAGIC) {      /* ffhw.c lighting() */
        HleFfhwKey k;
        memcpy(&k, tokens, sizeof(k));
        if (!k.lighting || k.src[2] == 1) {
            return (HleD0a){ HLE_D0A_INPUT, 3, 3, false };
        }
        return k.src[2] == 2 ? (HleD0a){ HLE_D0A_INPUT, 4, 3, false }
                             : (HleD0a){ HLE_D0A_CONST, HLE_FFHW_C_AMBIENT, 3, false };
    }
    HleD0a t[13][4], d0 = { HLE_D0A_ONE, 0, 0, false }; /* not written: 1 (vsh.c head()) */
    Nodes g;
    g.n = 0;
    memset(t, 0, sizeof(t));
    for (unsigned s = 0; s < nslots; s++) {
        Nv2aVshStep st;
        memset(&st, 0, sizeof(st));
        if (nv2a_vsh_parse_step(&st, tokens + 4 * s) != NV2AVPR_SUCCESS) {
            return none;
        }
        const Nv2aVshOperation *op[2] = { &st.mac, &st.ilu };
        HleD0a v[2][4];
        for (unsigned u = 0; u < 2; u++) {              /* both read before either writes */
            for (unsigned c = 0; c < 4; c++) {
                v[u][c] = result(&g, t, op[u], c);
            }
        }
        for (unsigned u = 0; u < 2; u++) {
            for (unsigned o = 0; op[u]->opcode != NV2AOP_NOP && o < 2; o++) {
                const Nv2aVshOutput *out = &op[u]->outputs[o];
                for (unsigned c = 0; c < 4; c++) {
                    if (!(((unsigned)out->writemask >> (3 - c)) & 1)) {
                        continue;
                    }
                    if (out->type == NV2ART_TEMPORARY && out->index <= 12) {
                        t[out->index][c] = v[u][c];
                    } else if (out->type == NV2ART_OUTPUT && (out->index & 15) == 0) {
                        t[12][c] = v[u][c];             /* oPos reads as R12 */
                    } else if (out->type == NV2ART_OUTPUT && (out->index & 15) == 3 && c == 3) {
                        d0 = v[u][c];
                    }
                }
            }
        }
        if (!st.is_final) {
            continue;
        }
        if (d0.neg) {
            return none;                /* a negated copy: 0 or less, as a rule */
        }
        if (d0.kind == HLE_D0A_OP) {
            return gather(&g, d0.reg | (unsigned)d0.comp << 8, m) ?
                   (HleD0a){ HLE_D0A_MATH, 0, 0, false } : none;
        }
        return d0;
    }
    return none;
}

void hle_vsh_texq(const uint32_t *tokens, unsigned nslots, HleD0a q[4])
{
    const HleD0a none = { HLE_D0A_UNKNOWN, 0, 0, false };
    if (nslots == HLE_FFHW_SLOTS && tokens[0] == HLE_FFHW_MAGIC) {
        HleFfhwKey k;
        memcpy(&k, tokens, sizeof(k));
        for (unsigned s = 0; s < 4; s++) {
            q[s] = k.texgen[s][3] == HLE_FFHW_TG_OFF && !((k.texmat >> s) & 1) ?
                   (HleD0a){ HLE_D0A_INPUT, (uint8_t)(9 + s), 3, false } : none;
        }
        return;
    }
    HleD0a t[13][4], o[4];
    memset(t, 0, sizeof(t));
    for (unsigned s = 0; s < 4; s++) {
        q[s] = none;
        o[s] = (HleD0a){ HLE_D0A_ONE, 0, 0, false };    /* not written: 1 (vsh.c head()) */
    }
    for (unsigned s = 0; s < nslots; s++) {
        Nv2aVshStep st;
        memset(&st, 0, sizeof(st));
        if (nv2a_vsh_parse_step(&st, tokens + 4 * s) != NV2AVPR_SUCCESS) {
            return;
        }
        const Nv2aVshOperation *op[2] = { &st.mac, &st.ilu };
        HleD0a v[2][4];
        for (unsigned u = 0; u < 2; u++) {              /* both read before either writes */
            for (unsigned c = 0; c < 4; c++) {
                v[u][c] = op[u]->opcode == NV2AOP_MOV ? source(t, &op[u]->inputs[0], c) :
                          op[u]->opcode == NV2AOP_LIT && c == 3 ? (HleD0a){ HLE_D0A_ONE, 0, 0, false } : none;
            }
        }
        for (unsigned u = 0; u < 2; u++) {
            for (unsigned i = 0; op[u]->opcode != NV2AOP_NOP && i < 2; i++) {
                const Nv2aVshOutput *out = &op[u]->outputs[i];
                const unsigned n = out->index & 15;
                for (unsigned c = 0; c < 4; c++) {
                    if (!(((unsigned)out->writemask >> (3 - c)) & 1)) {
                        continue;
                    }
                    if (out->type == NV2ART_TEMPORARY && out->index <= 12) {
                        t[out->index][c] = v[u][c];
                    } else if (out->type == NV2ART_OUTPUT && n == 0) {
                        t[12][c] = v[u][c];             /* oPos reads as R12 */
                    } else if (out->type == NV2ART_OUTPUT && n >= 9 && n <= 12 && c == 3) {
                        o[n - 9] = v[u][c].neg ? none : v[u][c];
                    }
                }
            }
        }
        if (st.is_final) {
            memcpy(q, o, sizeof(o));
            return;
        }
    }
}

/* the NV2A's product: 0 times anything is 0 (vsh.c mulz) */
static float mulz(float x, float y)
{
    return x == 0.0f || y == 0.0f ? 0.0f : x * y;
}

static Iv operand(const HleD0a *r, const Iv *v, const uint32_t (*c)[4], Iv in)
{
    Iv x = { -INFINITY, INFINITY };
    float f;
    switch (r->kind) {
    case HLE_D0A_ONE:   x = k_one; break;
    case HLE_D0A_INPUT: x = in; break;
    case HLE_D0A_OP:    x = v[r->reg]; break;
    case HLE_D0A_CONST:
        memcpy(&f, &c[r->reg][r->comp], 4);
        if (isfinite(f)) {
            x = (Iv){ f, f };
        }
        break;
    default: break;
    }
    return r->neg ? (Iv){ -x.hi, -x.lo } : x;
}

float hle_d0a_math_min(const HleD0aMath *m, const uint32_t (*c)[4], float in_lo, float in_hi)
{
    Iv v[HLE_D0A_MAX_OPS] = { { 0.0f, 0.0f } };
    for (unsigned i = 0; i < m->n; i++) {
        const Iv in = { in_lo, in_hi };
        const Iv a = operand(&m->op[i].a[0], v, c, in), b = operand(&m->op[i].a[1], v, c, in);
        const unsigned op = m->op[i].op;
        if (op == NV2AOP_MUL || op == NV2AOP_MAD) {
            const float p = mulz(a.lo, b.lo), q = mulz(a.lo, b.hi), r = mulz(a.hi, b.lo), s = mulz(a.hi, b.hi);
            v[i] = (Iv){ fminf(fminf(p, q), fminf(r, s)), fmaxf(fmaxf(p, q), fmaxf(r, s)) };
            if (op == NV2AOP_MAD) {
                v[i] = iv_add(v[i], operand(&m->op[i].a[2], v, c, in));
            }
        } else if (op == NV2AOP_ADD) {
            v[i] = iv_add(a, b);
        } else if (op == NV2AOP_MIN) {
            v[i] = (Iv){ fminf(a.lo, b.lo), fminf(a.hi, b.hi) };
        } else if (op == NV2AOP_MAX) {
            v[i] = (Iv){ fmaxf(a.lo, b.lo), fmaxf(a.hi, b.hi) };
        } else {
            v[i] = k_unit;                              /* SGE, SLT */
        }
    }
    return m->n ? v[m->n - 1].lo : -INFINITY;
}
