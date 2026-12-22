/*
 * hakuX native core, Linux's in-game menu — the files it shares with the app
 * (runfile.h).
 */
#include "native/app/ui/runfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FIELDS 8

void ui_run_init(UiRun *r)
{
    memset(r, 0, sizeof(*r));
}

static void copy(char *to, size_t n, const char *s)
{
    snprintf(to, n, "%s", s);
}

static float unit_float(const char *s)
{
    const float v = strtof(s, NULL);
    return v > 0.0f && v < 1.0f ? v : 0.0f;
}

static void player_line(UiRun *r, char *f[FIELDS], int n)
{
    const int p = atoi(f[1]) - 1;
    if (n < 3 || p < 0 || p >= PAD_SLOTS) {
        return;
    }
    PadChoice c = { PAD_AUTO, "", "" };
    if (!strcmp(f[2], "off")) {
        c.mode = PAD_OFF;
    } else if (!strcmp(f[2], "device") && n >= 4) {
        c.mode = PAD_DEVICE;
        copy(c.key, sizeof(c.key), f[3]);
        copy(c.name, sizeof(c.name), n >= 5 ? f[4] : "");
    }
    r->player[p] = c;
}

static UiProfile *profile_line(UiRun *r, char *f[FIELDS], int n)
{
    UiProfile *p = n >= 2 ? realloc(r->profile, (size_t)(r->nprofile + 1) * sizeof(*p)) : NULL;
    if (!p) {
        return NULL;
    }
    r->profile = p;
    p += r->nprofile++;
    copy(p->key, sizeof(p->key), f[1]);
    pad_map_init(&p->map);
    p->map.deadzone_l = n >= 3 ? unit_float(f[2]) : 0.0f;
    p->map.deadzone_r = n >= 4 ? unit_float(f[3]) : 0.0f;
    const float th = n >= 5 ? unit_float(f[4]) : 0.0f;
    p->map.threshold = th > 0.0f ? th : p->map.threshold;
    return p;
}

void ui_run_parse(UiRun *r, char *text)
{
    UiProfile *prof = NULL;             /* the one the bind lines are of */
    char *next;
    for (char *line = text; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) {
            *next++ = 0;
        }
        line[strcspn(line, "\r")] = 0;
        char *f[FIELDS] = { line };
        int n = 1;
        for (char *p = line; n < FIELDS && (p = strchr(p, '\t')); n++) {
            *p++ = 0;
            f[n] = p;
        }
        const char *v = n >= 2 ? f[1] : "";
        if (!strcmp(f[0], "exit")) {
            r->library = !strcmp(v, "library");
        } else if (!strcmp(f[0], "theme")) {
            r->light = !strcmp(v, "light");
        } else if (!strcmp(f[0], "fps")) {
            r->fps = !strcmp(v, "1");
        } else if (!strcmp(f[0], "states")) {
            copy(r->states, sizeof(r->states), v);
        } else if (!strcmp(f[0], "changes")) {
            copy(r->changes, sizeof(r->changes), v);
        } else if (!strcmp(f[0], "player") && n >= 2) {
            player_line(r, f, n);
        } else if (!strcmp(f[0], "profile")) {
            prof = profile_line(r, f, n);
        } else if (!strcmp(f[0], "bind") && prof && n >= 2) {
            const int in = pad_map_input(v);
            for (int i = 2; i < n; i++) {
                pad_map_add(&prof->map, in, f[i]);
            }
        }
    }
}

bool ui_run_load(UiRun *r, const char *path)
{
    FILE *f = fopen(path, "rbe");
    if (!f) {
        return false;
    }
    char *text = NULL;
    size_t n = 0, cap = 0, got = 1;
    while (got) {
        if (n + 4096 >= cap) {
            char *t = realloc(text, cap = cap * 2 + 8192);
            if (!t) {
                break;
            }
            text = t;
        }
        got = fread(text + n, 1, cap - n - 1, f);
        n += got;
    }
    const bool ok = !ferror(f) && !got;
    fclose(f);
    if (ok) {
        text[n] = 0;
        ui_run_parse(r, text);
    }
    free(text);
    return ok;
}

const PadMap *ui_run_map(const UiRun *r, const char *unit_key, const char *model_key)
{
    const PadMap *model = NULL;
    for (int i = 0; i < r->nprofile; i++) {
        if (!strcmp(r->profile[i].key, unit_key)) {
            return &r->profile[i].map;
        }
        if (!strcmp(r->profile[i].key, model_key)) {
            model = &r->profile[i].map;
        }
    }
    return model;
}

size_t ui_changes_text(const PadChoice player[PAD_SLOTS], const UiCheat *cheat, int ncheat, char *out, size_t n)
{
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < ncheat + PAD_SLOTS; i++) {
        int w;
        if (i < ncheat) {
            w = snprintf(out + at, n - at, "cheat\t%d\t%s\n", cheat[i].on, cheat[i].name);
        } else {
            const PadChoice *c = &player[i - ncheat];
            static const char *const k_mode[] = { "auto", "device", "off" };
            w = snprintf(out + at, n - at, "player\t%d\t%s\t%s\t%s\n", i - ncheat + 1, k_mode[c->mode],
                         c->mode == PAD_DEVICE ? c->key : "", c->mode == PAD_DEVICE ? c->name : "");
        }
        if (w < 0 || (size_t)w >= n - at) {
            out[at] = 0;                /* a line whole or not at all */
            break;
        }
        at += (size_t)w;
    }
    return at;
}

bool ui_file_write(const char *path, const void *data, size_t n)
{
    char tmp[600];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        return false;
    }
    FILE *f = fopen(tmp, "wbe");
    if (!f) {
        return false;
    }
    bool ok = fwrite(data, 1, n, f) == n && fflush(f) == 0;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}
