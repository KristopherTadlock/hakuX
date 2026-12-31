/*
 * hakuX native core, app front end — Android's: SDL_main for
 * NativeCoreActivity, and the activity's JNI. The run itself is session.c's
 * (its arguments too).
 *
 * This thread owns the window: the controllers' states come from the
 * activity (by player; the on-screen controls added to player 1), and it
 * presents the HLE GPU's frames once per display refresh. "padinput=sdl" is
 * the legacy input: the first SDL gamepad as player 1.
 */
#include "native/app/app.h"
#include "native/app/pad_sdl.h"
#include "native/app/session.h"
#include "native/app/touch_pad.h"
#include "native/core/cheats.h"
#include "native/dev/usb.h"
#include "native/net/net.h"
#include "native/state/save.h"
#include "native/hle/hle_native.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <jni.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "hw/xbox/hle/prop.h"

#define EXPORT __attribute__((visibility("default")))

/* The on-screen controller (touch_pad.c; overlay/NativePad.kt), on the UI
 * thread: what its fingers hold goes to player 1. */
static TouchPad g_touch;

__attribute__((constructor)) static void touch_start(void)
{
    tp_init(&g_touch);
}

static void touch_send(void)
{
    static NcPadState s_was;
    NcPadState s;
    tp_state(&g_touch, &s);
    if (memcmp(&s, &s_was, sizeof(s))) {
        s_was = s;
        nc_session_set_overlay(&s);
    }
}

static jint touch_did(unsigned did)
{
    touch_send();
    return (jint)did;
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_size(JNIEnv *env, jclass cls, jfloat w, jfloat h, jfloat density, jfloat slop)
{
    tp_size(&g_touch, w, h, density, slop);
}

EXPORT JNIEXPORT jboolean JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_load(JNIEnv *env, jclass cls, jstring json)
{
    const char *s = (*env)->GetStringUTFChars(env, json, NULL);
    const bool ok = s && tp_load_json(&g_touch, s);
    if (s) {
        (*env)->ReleaseStringUTFChars(env, json, s);
    }
    return ok;
}

EXPORT JNIEXPORT jstring JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_save(JNIEnv *env, jclass cls)
{
    char s[2048];
    return tp_save_json(&g_touch, s, sizeof(s)) ? (*env)->NewStringUTF(env, s) : NULL;
}

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_down(JNIEnv *env, jclass cls, jint finger, jfloat x, jfloat y)
{
    return touch_did(tp_down(&g_touch, finger, x, y));
}

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_move(JNIEnv *env, jclass cls, jint finger, jfloat x, jfloat y)
{
    return touch_did(tp_move(&g_touch, finger, x, y));
}

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_up(JNIEnv *env, jclass cls, jint finger)
{
    return touch_did(tp_up(&g_touch, finger));
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_release(JNIEnv *env, jclass cls)
{
    tp_release(&g_touch);
    touch_send();
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_mode(JNIEnv *env, jclass cls, jboolean minimal, jboolean jewel_hidden, jboolean editing)
{
    tp_mode(&g_touch, minimal, jewel_hidden, editing);
    touch_send();
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_look(JNIEnv *env, jclass cls, jfloatArray out)
{
    jfloat v[TP_COUNT * 10];
    for (int i = 0; i < TP_COUNT; i++) {
        const TpControl *c = &g_touch.c[i];
        const int stick = i == TP_RIGHT_STICK;
        const bool is_stick = i == TP_LEFT_STICK || i == TP_RIGHT_STICK;
        jfloat *o = &v[i * 10];
        o[0] = c->cx;
        o[1] = c->cy;
        o[2] = c->r;
        o[3] = c->visible;
        o[4] = c->opacity;
        o[5] = tp_pressed(&g_touch, (TpId)i);
        o[6] = is_stick ? g_touch.stick[stick][0] : 0;
        o[7] = is_stick ? g_touch.stick[stick][1] : 0;
        o[8] = i == TP_DPAD ? (jfloat)g_touch.dpad : 0;
        o[9] = tp_off(&g_touch, (TpId)i);
    }
    (*env)->SetFloatArrayRegion(env, out, 0, TP_COUNT * 10, v);
}

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_selected(JNIEnv *env, jclass cls)
{
    return g_touch.selected;
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_resize(JNIEnv *env, jclass cls, jfloat factor)
{
    tp_resize(&g_touch, factor);
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_toggleVisible(JNIEnv *env, jclass cls)
{
    tp_toggle_visible(&g_touch);
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_changeOpacity(JNIEnv *env, jclass cls, jfloat delta)
{
    tp_change_opacity(&g_touch, delta);
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_reset(JNIEnv *env, jclass cls)
{
    tp_reset(&g_touch);
}

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_scalePercent(JNIEnv *env, jclass cls)
{
    return tp_scale_percent(&g_touch);
}

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_overlay_NativePad_opacityPercent(JNIEnv *env, jclass cls)
{
    return tp_opacity_percent(&g_touch);
}

/* The players with a controller (bit n: player n + 1): plugged in and pulled
 * out as the activity's controllers come and go (native/dev/ohci.c). */
EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeSetPads(JNIEnv *env, jclass cls,
                                                                                       jint mask)
{
    nc_dev_ohci_set_pads((unsigned)mask & 0xF);
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeSetPad(
    JNIEnv *env, jclass cls, jint player, jint buttons, jlong analog, jint lx, jint ly, jint rx, jint ry)
{
    if (player < 0 || player >= 4) {
        return;
    }
    NcPadState s = {0};
    s.buttons = (uint16_t)buttons;
    for (unsigned i = 0; i < 8; i++) {
        s.analog[i] = (uint8_t)((uint64_t)analog >> (8 * i));
    }
    s.lx = (int16_t)lx;
    s.ly = (int16_t)ly;
    s.rx = (int16_t)rx;
    s.ry = (int16_t)ry;
    nc_session_set_pad((unsigned)player, &s);
}

/* NativeCoreActivity: the emulation pauses while the activity is paused (the
 * device suspends, another app in front) or its menu is open, and resumes
 * where it stopped, its sound output with it. */
EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeSetPaused(JNIEnv *env,
                                                                                         jclass cls, jboolean on)
{
    nc_session_set_paused(on != JNI_FALSE);
}

/* Savestates (native/state): the running game saved to path, on the
 * caller's thread (not the UI's: a frame and the write). Null: saved; else
 * why not. */
EXPORT JNIEXPORT jstring JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeSaveState(JNIEnv *env,
                                                                                         jclass cls, jstring jpath)
{
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    const char *err = nc_session_save(path);
    (*env)->ReleaseStringUTFChars(env, jpath, path);
    return err ? (*env)->NewStringUTF(env, err) : NULL;
}

/* debug: a savestate asked for by debug.hakux.state (session.h). Null: none. */
EXPORT JNIEXPORT jstring JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeTakeStateRequest(JNIEnv *env,
                                                                                                jclass cls)
{
    char v[PROP_VALUE_MAX];
    if (!nc_session_take_state_request(v, sizeof(v))) {
        return NULL;
    }
    return (*env)->NewStringUTF(env, v);
}

/* The fast forward hotkey: the other way; whether it is on now. */
EXPORT JNIEXPORT jboolean JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeFastForward(JNIEnv *env,
                                                                                            jclass cls)
{
    return nc_session_fast_forward(!nc_session_fast());
}

/* Savestates work for the running game: push-buffer mode only. */
EXPORT JNIEXPORT jboolean JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeStatesAvailable(JNIEnv *env,
                                                                                                jclass cls)
{
    return nc_session_states_available();
}

/* Whether this core can load the state at path into the running game:
 * null, or why not (another game, another disc, a section this core can't
 * read: the state's own core named). */
EXPORT JNIEXPORT jstring JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeStateCheck(JNIEnv *env,
                                                                                          jclass cls, jstring jpath)
{
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    const char *err = nc_state_compat(path);
    (*env)->ReleaseStringUTFChars(env, jpath, path);
    return err ? (*env)->NewStringUTF(env, err) : NULL;
}

/* A cheat of the run's manifest (its index there) turned on or off: from the
 * next vblank (native/core/cheats.h). */
EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeSetCheat(JNIEnv *env, jclass cls,
                                                                                        jint index, jboolean on)
{
    nc_cheat_set(index, on);
}

/* The rumble the title last sent to that player: left << 16 | right. */
EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetRumble(JNIEnv *env,
                                                                                         jclass cls, jint player)
{
    uint16_t l = 0, r = 0;
    if (player >= 0 && player < 4) {
        nc_pad_rumble((unsigned)player, &l, &r);
    }
    return (jint)((uint32_t)l << 16 | r);
}

/* A title frame has been on screen: the relaunch's held frame can go (NativeCoreActivity). */
EXPORT JNIEXPORT jboolean JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetFrameShown(JNIEnv *env,
                                                                                                jclass cls)
{
    return nc_present_shown() ? JNI_TRUE : JNI_FALSE;
}

/* The FPS overlay (NativeCoreActivity): the title's frame rate and pacing,
 * and 1 when it renders by push-buffer decoding (else 0: D3D's hooks). */
EXPORT JNIEXPORT jfloatArray JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetFrameStats(JNIEnv *env,
                                                                                                    jclass cls)
{
    float v[4];
    nc_present_stats(&v[0], &v[1], &v[2]);
    v[3] = nc_hle_pb_active() ? 1.0f : 0.0f;
    jfloatArray a = (*env)->NewFloatArray(env, 4);
    if (a) {
        (*env)->SetFloatArrayRegion(env, a, 0, 4, v);
    }
    return a;
}

/* NativeCoreActivity: why the game can't run here (the GPU driver lacks
 * what the HLE GPU needs), or null. */
const char *nc_hle_fatal(void);

EXPORT JNIEXPORT jstring JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetFatal(JNIEnv *env,
                                                                                         jclass cls)
{
    const char *why = nc_hle_fatal();
    return why ? (*env)->NewStringUTF(env, why) : NULL;
}

/* Whose fault that is: 1 the GPU driver's, 2 the game's (the HLE GPU does
 * not support it), 3 a savestate's, 4 the GPU driver lost the device while
 * the game ran, 0 none (native/hle/hle_native.h NC_FATAL_*). */
int nc_hle_fatal_kind(void);

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetFatalKind(JNIEnv *env,
                                                                                          jclass cls)
{
    return nc_hle_fatal_kind();
}

/* The HLE GPU's stutter and hang monitor for the overlay, under the FPS line
 * (as the xemu-based app shows it): counts, the ongoing or last hang, the
 * last stutter; "" with nothing to show. */
bool hle_hitch_overlay(char *buf, size_t n);

EXPORT JNIEXPORT jstring JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetHleHitches(JNIEnv *env,
                                                                                              jclass cls)
{
    char buf[512] = "";
    if (!hle_hitch_overlay(buf, sizeof(buf))) {
        buf[0] = 0;
    }
    return (*env)->NewStringUTF(env, buf);
}

/* The window's overlays and the game's GPU work (NativeCoreActivity's
 * OverlayPacer): how long the GPU has been on the game's work without
 * running out of it, in ms (0: it's out now), and a moment of idle GPU for a
 * frame of the window waiting on the GPU queue below the game's. Only where
 * the game's queue is above the window's (the driver's kgsl contexts raised
 * above the default 8: Turnip, vkdriver.c); elsewhere the window's frames
 * take turns with the game's, never busy, never a gap. */
int64_t hle_tl_busy_ns(void);
void hle_tl_gap(void);

static bool above_window(void)
{
    const int prio = nc_vk_driver_kgsl_priority();
    return prio > 0 && prio < 8;
}

EXPORT JNIEXPORT jint JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGpuBusyMs(JNIEnv *env, jclass cls)
{
    if (!above_window()) {
        return 0;
    }
    const int64_t ms = hle_tl_busy_ns() / 1000000;
    return (jint)(ms > INT32_MAX ? INT32_MAX : ms);
}

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGpuGap(JNIEnv *env, jclass cls)
{
    if (above_window()) {
        hle_tl_gap();
    }
}

/* The start screen's "Building shaders n / N" line: the pipeline prebuild's
 * progress, {built, to build} ({0, 0} when none runs). */
EXPORT JNIEXPORT jintArray JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetShaderBuild(JNIEnv *env,
                                                                                                jclass cls)
{
    uint32_t done, total;
    nc_hle_pipeline_progress(&done, &total);
    jint v[2] = { (jint)done, (jint)total };
    jintArray a = (*env)->NewIntArray(env, 2);
    if (a) {
        (*env)->SetIntArrayRegion(env, a, 0, 2, v);
    }
    return a;
}

/* NativeCoreActivity: the core stopped for a quick reboot into another XBE
 * (XLaunchNewImage); the activity starts it again with "relaunch". */
EXPORT JNIEXPORT jboolean JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetRelaunch(JNIEnv *env,
                                                                                            jclass cls)
{
    return nc_session_relaunch();
}

/* NativeCoreActivity: a console on the network with this one's identity (the
 * hard disk copied from device to device), its address; once each, null when
 * no new one (native/net/net.h nc_net_take_twin). */
EXPORT JNIEXPORT jstring JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeTakeTwinConsole(JNIEnv *env,
                                                                                               jclass cls)
{
    char addr[64];
    return nc_net_take_twin(addr, sizeof(addr)) ? (*env)->NewStringUTF(env, addr) : NULL;
}

/* NativeCoreActivity: the core stopped as the title left (to the dashboard, a
 * reboot, a shutdown); the activity closes the game. */
EXPORT JNIEXPORT jboolean JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeGetQuit(JNIEnv *env,
                                                                                        jclass cls)
{
    return nc_session_quit();
}

EXPORT int SDL_main(int argc, char *argv[])
{
    if (!nc_session_setup(argc, argv)) {
        return 1;
    }
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    /* the gamepads are the activity's (its controller router), unless the
     * legacy SDL input was asked for: SDL then doesn't open them either */
    if (!SDL_Init(SDL_INIT_VIDEO | (nc_session_sdl_pads() ? SDL_INIT_GAMEPAD : 0))) {
        nc_log("hakuX-app", "SDL_Init: %s", SDL_GetError());
        return 1;
    }
    /* no GL or Vulkan flag: the HLE GPU makes its own Vulkan surface of the
     * window's ANativeWindow (hw/xbox/hle/vk/wsi_android.c) */
    SDL_Window *win = SDL_CreateWindow("hakuX", 0, 0, SDL_WINDOW_FULLSCREEN);
    if (!win) {
        nc_log("hakuX-app", "window: %s", SDL_GetError());
        return 1;
    }
    if (!nc_session_start()) {
        return 1;
    }

    SDL_Gamepad *pad = NULL;
    uint16_t rumble_l = 0, rumble_r = 0;
    bool quit = false;
    while (!quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
            case SDL_EVENT_QUIT:
                quit = true;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (ev.key.key == SDLK_AC_BACK) {
                    quit = true;
                }
                break;
            case SDL_EVENT_GAMEPAD_ADDED:
                if (!pad) {
                    pad = SDL_OpenGamepad(ev.gdevice.which);
                    nc_log("hakuX-app", "gamepad: %s", pad ? SDL_GetGamepadName(pad) : SDL_GetError());
                }
                break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                if (pad && SDL_GetGamepadID(pad) == ev.gdevice.which) {
                    SDL_CloseGamepad(pad);
                    pad = NULL;
                }
                break;
            default:
                break;
            }
        }

        if (nc_session_sdl_pads()) {
            NcPadState s;
            nc_session_get_overlay(&s);
            if (pad) {
                nc_pad_read_sdl(pad, &s);
            }
            nc_pad_set(0, &s);
            uint16_t l = 0, r = 0;
            nc_pad_rumble(0, &l, &r);
            if (pad && (l != rumble_l || r != rumble_r)) {
                SDL_RumbleGamepad(pad, l, r, l || r ? 1000 : 0);
                rumble_l = l;
                rumble_r = r;
            }
        }
        /* else the activity's router sets each player's pad as its input
         * comes (nc_session_set_pad), and takes rumble back (nativeGetRumble) */

        /* the activity's surface: replaced when it is made again, NULL while
         * it's gone */
        struct HleWindow *nw =
            SDL_GetPointerProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, NULL);
        if (!nc_present_frame(nw)) {
            SDL_Delay(8);               /* nothing to wait for the panel on */
        }
        if (nc_session_state() == NC_SESSION_STOPPED) {
            SDL_Delay(16);
        }
    }
    nc_log("hakuX-app", "native core: leaving");
    _exit(0); /* the core thread has no stop yet; the activity's process ends with it */
}
