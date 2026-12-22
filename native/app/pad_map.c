/*
 * hakuX native core, app front end — a controller's mapping onto the Xbox
 * controller (pad_map.h).
 */
#include "native/app/pad_map.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void pad_map_init(PadMap *m)
{
    memset(m, 0, sizeof(*m));
    m->threshold = 0.5f;
}

int pad_map_input(const char *name)
{
    static const char *const k_names[PI_COUNT] = {
        "A", "B", "X", "Y", "BLACK", "WHITE", "START", "BACK", "LTHUMB", "RTHUMB",
        "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "LT", "RT", "LS_X", "LS_Y", "RS_X", "RS_Y" };
    for (int i = 0; i < PI_COUNT; i++) {
        if (!strcmp(name, k_names[i])) {
            return i;
        }
    }
    return -1;
}

bool pad_map_add(PadMap *m, int input, const char *b)
{
    if (input < 0 || input >= PI_COUNT || m->n[input] >= PAD_BINDS || (b[0] != 'k' && b[0] != 'a') ||
        b[1] < '0' || b[1] > '9') {
        return false;
    }
    char *end;
    const long code = strtol(b + 1, &end, 10);
    PadBind v = { 0, (uint8_t)code };
    if (b[0] == 'a') {
        if ((*end != '+' && *end != '-') || end[1] || code >= PAD_AXES) {
            return false;
        }
        v.dir = *end == '-' ? -1 : 1;
    } else if (*end || code >= PAD_KEYS) {
        return false;
    }
    m->bind[input][m->n[input]++] = v;
    return true;
}

bool pad_map_binds_key(const PadMap *m, int key)
{
    for (int i = 0; i < PI_COUNT; i++) {
        for (int k = 0; k < m->n[i]; k++) {
            if (!m->bind[i][k].dir && m->bind[i][k].code == key) {
                return true;
            }
        }
    }
    return false;
}

static float value(const PadRaw *r, PadBind b)
{
    return b.dir ? r->axis[b.code] * (float)b.dir : r->key[b.code] ? 1.0f : 0.0f;
}

static float clamp(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int16_t stick(const PadMap *m, const PadRaw *r, int input)
{
    float v = 0.0f;
    for (int k = 0; k < m->n[input]; k++) {
        const float x = value(r, m->bind[input][k]);
        if (fabsf(x) > fabsf(v)) {
            v = x;
        }
    }
    const float dz = input == PI_LS_X || input == PI_LS_Y ? m->deadzone_l : m->deadzone_r;
    const float a = fabsf(v);
    v = a <= dz ? 0.0f : copysignf((a - dz) / (1.0f - dz), v);
    return (int16_t)(clamp(v, -1.0f, 1.0f) * 32767.0f);
}

void pad_map_compute(const PadMap *m, const PadRaw *r, NcPadState *s)
{
    static const struct {
        uint8_t in;
        uint16_t bit;
    } k_digital[] = {
        { PI_START, NC_PAD_START }, { PI_BACK, NC_PAD_BACK }, { PI_LTHUMB, NC_PAD_LTHUMB },
        { PI_RTHUMB, NC_PAD_RTHUMB }, { PI_DPAD_UP, NC_PAD_DPAD_UP }, { PI_DPAD_DOWN, NC_PAD_DPAD_DOWN },
        { PI_DPAD_LEFT, NC_PAD_DPAD_LEFT }, { PI_DPAD_RIGHT, NC_PAD_DPAD_RIGHT } };
    static const uint8_t k_analog[8] = { PI_A, PI_B, PI_X, PI_Y, PI_BLACK, PI_WHITE, PI_LT, PI_RT };
    float v[PI_COUNT] = { 0 };
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < PI_LS_X; i++) {
        for (int k = 0; k < m->n[i]; k++) {
            v[i] = fmaxf(v[i], value(r, m->bind[i][k]));
        }
    }
    for (unsigned i = 0; i < sizeof(k_digital) / sizeof(k_digital[0]); i++) {
        if (m->n[k_digital[i].in] && v[k_digital[i].in] >= m->threshold) {
            s->buttons |= k_digital[i].bit;
        }
    }
    for (unsigned i = 0; i < 8; i++) {      /* a key fully pressed; an axis, its pressure */
        s->analog[i] = (uint8_t)(clamp(v[k_analog[i]], 0.0f, 1.0f) * 255.0f);
    }
    s->lx = stick(m, r, PI_LS_X);
    s->ly = stick(m, r, PI_LS_Y);
    s->rx = stick(m, r, PI_RS_X);
    s->ry = stick(m, r, PI_RS_Y);
}
