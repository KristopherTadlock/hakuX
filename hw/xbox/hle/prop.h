/*
 * hakuX HLE — the debug properties (debug.hakux.*): every read goes through
 * hle_prop_get, and the on-demand ones that act on a new value through
 * hle_prop_new. For the latter, the value seen at the first poll is the
 * baseline, an empty one included (a property reset to '' before a run);
 * afterwards each change to a non-empty value triggers once.
 *
 * Android's are system properties (setprop debug.hakux.x v). Elsewhere each
 * is a file of its name in the directory HAKUX_PROP_DIR (echo v >
 * $HAKUX_PROP_DIR/debug.hakux.x), read at each get; without the variable
 * every one is unset, at the cost of a test.
 */
#ifndef HW_XBOX_HLE_PROP_H
#define HW_XBOX_HLE_PROP_H

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifdef __ANDROID__
#include <sys/system_properties.h>

static inline int hle_prop_read(const char *name, char v[PROP_VALUE_MAX])
{
    return __system_property_get(name, v);
}
#else
#include <stdio.h>

#define PROP_VALUE_MAX 92               /* bionic's, the terminator included */

static inline int hle_prop_read(const char *name, char v[PROP_VALUE_MAX])
{
    const char *dir = getenv("HAKUX_PROP_DIR");
    char path[512];
    if (!dir || !dir[0] || snprintf(path, sizeof(path), "%s/%s", dir, name) >= (int)sizeof(path)) {
        return 0;
    }
    FILE *f = fopen(path, "re");
    if (!f) {
        return 0;
    }
    size_t n = fread(v, 1, PROP_VALUE_MAX - 1, f);
    fclose(f);
    while (n && (v[n - 1] == '\n' || v[n - 1] == '\r')) {
        n--;
    }
    v[n] = 0;
    return (int)n;
}
#endif

/* A debug property's value in v (empty when unset) and its length. With
 * HAKUX_NO_PROPS=1 none is read, each as if unset: a run that mustn't depend
 * on what was left set on the device (they persist across runs). */
static inline int hle_prop_get(const char *name, char v[PROP_VALUE_MAX])
{
    static int off = -1;
    if (off < 0) {
        const char *e = getenv("HAKUX_NO_PROPS");
        off = e && e[0] == '1';
    }
    v[0] = 0;
    return off ? 0 : hle_prop_read(name, v);
}

typedef struct HleProp {
    char last[PROP_VALUE_MAX];
    bool polled;
} HleProp;

/* True when name holds a new, non-empty value (returned in v). */
static inline bool hle_prop_new(HleProp *p, const char *name, char v[PROP_VALUE_MAX])
{
    hle_prop_get(name, v);
    bool first = !p->polled;
    p->polled = true;
    if (!strcmp(v, p->last)) {
        return false;
    }
    strcpy(p->last, v);
    return !first && v[0];
}

#endif
