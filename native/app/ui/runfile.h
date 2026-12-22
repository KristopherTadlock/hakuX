/*
 * hakuX native core, Linux's in-game menu — the files it shares with the app
 * (docs/linux/design/01-run-contract.md): "ui=", what this game's menu shows,
 * and the changes file, what the menu changed.
 */
#ifndef NATIVE_APP_UI_RUNFILE_H
#define NATIVE_APP_UI_RUNFILE_H

#include "native/app/pad_map.h"
#include "native/app/pad_slots.h"

#include <stdbool.h>
#include <stddef.h>

typedef struct UiProfile {
    char key[PAD_KEY_MAX];      /* a unit's or a model's */
    PadMap map;
} UiProfile;

typedef struct UiRun {
    bool library;               /* the app comes after the game, not a frontend */
    bool light;                 /* the dialogs' look */
    bool fps;                   /* the frame rate line */
    char states[512];           /* the game's savestates' folder; "": none kept */
    char changes[512];          /* "": the menu's changes last this run only */
    PadChoice player[PAD_SLOTS];
    UiProfile *profile;
    int nprofile;
} UiRun;

/* A run with no file: every default. */
void ui_run_init(UiRun *r);
/* The file's text, changed in place. Lines it doesn't know are skipped. */
void ui_run_parse(UiRun *r, char *text);
/* ui_run_parse of a file; false: it can't be read (the defaults stay). */
bool ui_run_load(UiRun *r, const char *path);
/* A controller's mapping: its own, else its model's, else NULL (the default). */
const PadMap *ui_run_map(const UiRun *r, const char *unit_key, const char *model_key);

/* The changes file's text for these cheats and players, cut to n - 1 bytes
 * at a line's end; its length. */
typedef struct UiCheat {
    const char *name;
    bool on;
} UiCheat;
size_t ui_changes_text(const PadChoice player[PAD_SLOTS], const UiCheat *cheat, int ncheat, char *out, size_t n);
/* path written whole, then renamed into place. */
bool ui_file_write(const char *path, const void *data, size_t n);

#endif
