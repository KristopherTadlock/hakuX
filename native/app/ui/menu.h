/*
 * hakuX native core, Linux's in-game menu — what it shows and does (menu.c).
 *
 * The dialogs NativeCoreActivity and SaveStates show on Android, with their
 * texts: the menu, Controllers, Save state and Load state, Cheats, a console
 * with this one's identity, and why a game can't go on. The on-screen
 * controller's entries are Android's only. The game stands still while one
 * is open.
 *
 * A model: keys in, a box to draw out (draw.c), the game behind UiHost. Pure:
 * tests/hle/test_linux_ui.c. One thread's.
 */
#ifndef NATIVE_APP_UI_MENU_H
#define NATIVE_APP_UI_MENU_H

#include "native/app/ui/runfile.h"

#include <stdbool.h>
#include <stdint.h>

#define UI_STATES 10            /* a game's savestates (SaveStateStore.SLOTS) */
#define UI_ITEMS 256            /* NC_CHEATS_MAX */

/* UI_SAVE, UI_LOAD, UI_FAST: the hotkeys, over the game alone (a box open, they do nothing) */
typedef enum UiKey {
    UI_UP, UI_DOWN, UI_LEFT, UI_RIGHT, UI_OK, UI_BACK, UI_DELETE, UI_MENU, UI_SAVE, UI_LOAD, UI_FAST
} UiKey;
/* The slot the hotkeys save to and load from: the last one, away from the
 * ones the menu offers first (NativeCoreActivity.HOT_SLOT). */
#define UI_HOT_SLOT UI_STATES

typedef struct UiHost {
    void *user;
    void (*pause)(void *user, bool on);
    /* savestates: they work now; one is there, saved at *when */
    bool (*states)(void *user);
    bool (*state)(void *user, int slot, int64_t *when);
    /* starts saving; ui_menu_saved says how it went */
    void (*save)(void *user, int slot);
    /* why it can't load, or NULL: the game starts again into it */
    const char *(*load)(void *user, int slot);
    void (*forget)(void *user, int slot);
    /* fast forward, the other way: whether it is on now */
    bool (*fast)(void *user);
    /* cheats, in the manifest's order */
    int (*cheats)(void *user);
    const char *(*cheat)(void *user, int i, bool *on);
    void (*set_cheat)(void *user, int i, bool on);
    /* the connected controllers: how many; one's name, unit key and player (-1: none) */
    int (*pads)(void *user);
    const char *(*pad)(void *user, int i, const char **key, int *player);
    /* run->player changed */
    void (*players)(void *user);
    /* a new identity for this console, the game from its start again; false: not saved */
    bool (*renew)(void *user);
    void (*exit)(void *user);
    /* the on-screen controls (NULL: none): whether they show, the other way,
     * and their editor */
    bool (*controls_shown)(void *user);
    void (*controls_toggle)(void *user);
    void (*controls_edit)(void *user);
} UiHost;

typedef enum UiBoxKind {
    UI_BOX_NONE, UI_BOX_MENU, UI_BOX_PLAYERS, UI_BOX_PLAYER, UI_BOX_SAVE, UI_BOX_LOAD, UI_BOX_DELETE,
    UI_BOX_CHEATS, UI_BOX_TWIN, UI_BOX_MESSAGE, UI_BOX_BUSY, UI_BOX_FATAL
} UiBoxKind;

typedef struct UiItem {
    char text[160];
    int id;                     /* what it is, by the box's kind */
    int slot;                   /* a savestate's row: its picture and when; else 0 */
    int64_t when;               /* 0: empty */
    int check;                  /* a check box: 0 or 1; -1: none */
} UiItem;

typedef struct UiBox {
    UiBoxKind kind;
    char title[96];
    char text[700];
    int n;                      /* items */
    int nbutton;                /* the buttons under them, the last one the main one */
    const char *button[2];
    int focus;                  /* an item, or n and up: a button; -1: nothing to choose */
} UiBox;

/* Where the open box's rows and buttons were drawn (draw.c), in its own
 * pixels, for touch. */
typedef struct UiHits {
    UiBoxKind kind;             /* the box drawn; UI_BOX_NONE: none */
    float w, h;
    int first, fit;             /* the rows shown */
    float rows_y, row_h;
    float button_x[2], button_w[2], button_y, button_h;
    float delete_w;             /* a saved state's delete button, at its row's end; 0: none */
} UiHits;

typedef enum UiTouch { UI_TOUCH_DOWN, UI_TOUCH_MOVE, UI_TOUCH_UP } UiTouch;

typedef struct UiMenu {
    const UiHost *host;
    UiRun *run;
    UiBox box;
    UiItem item[UI_ITEMS];
    int arg;                    /* the player or slot the box is about */
    char twin[64];              /* a console to tell of once no box is open */
    bool twin_told;
    char loading[64];           /* a savestate's load: a line over the starting game */
    char toast[96];             /* a line for a moment; toasts: how many so far */
    unsigned toasts;
    unsigned serial;            /* changes with anything above */
    struct {                    /* the finger down */
        bool down, dragged;
        float x0, y0;
        int target, first;
        UiBoxKind kind;
    } touch;
} UiMenu;

void ui_menu_init(UiMenu *m, const UiHost *host, UiRun *run);
static inline bool ui_menu_open(const UiMenu *m)
{
    return m->box.kind != UI_BOX_NONE;
}
/* A key; UI_MENU opens the menu, or goes back like UI_BACK. */
void ui_menu_key(UiMenu *m, UiKey k);
/* A finger at x, y of the drawn box (hits), as Android's dialogs take it: a
 * tap on a row or a button chooses it, on a saved state's delete button asks
 * to delete it, one outside the box goes back, a drag scrolls a long list. It
 * acts when the finger is lifted. */
void ui_menu_touch(UiMenu *m, const UiHits *hits, UiTouch t, float x, float y);
/* A place on the panel (0..1) as one on the picture, `turn` quarters
 * clockwise from the picture to the panel (kms_rules.h). */
void ui_touch_turn(unsigned turn, float *x, float *y);
/* The quarters to turn a touch by. A touchscreen may report the picture's own
 * axes (Thimsy's kernels do, CU-APPS-TURN-3) or the panel's: the panel's only
 * where its long side lies across the picture's. */
unsigned ui_touch_quarters(unsigned turn, bool screen_wide, bool picture_wide);
/* host->save's end: err is why not, or NULL. */
void ui_menu_saved(UiMenu *m, int slot, const char *err);
/* The console at addr has this one's identity: said once a run. */
void ui_menu_twin(UiMenu *m, const char *addr);
/* The game can't go on (NC_FATAL_*), in place of any other box. */
void ui_menu_fatal(UiMenu *m, int kind, const char *why);
/* "Loading slot n…" for the savestate at path, or another line; NULL: over. */
void ui_menu_loading(UiMenu *m, const char *line);
void ui_menu_loading_state(char *line, size_t n, const char *path);

#endif
