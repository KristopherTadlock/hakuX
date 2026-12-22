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
#include "native/app/session.h"
#include "native/core/cheats.h"
#include "native/dev/usb.h"
#include "native/net/net.h"
#include "native/state/save.h"
#include "native/hle/hle_native.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <jni.h>
#include <stdlib.h>
#include <unistd.h>
#include "hw/xbox/hle/prop.h"

#define EXPORT __attribute__((visibility("default")))

EXPORT JNIEXPORT void JNICALL Java_com_rfandango_haku_1x_NativeCoreActivity_nativeSetOverlayPad(
    JNIEnv *env, jclass cls, jint buttons, jint analog_mask, jfloat lx, jfloat ly, jfloat rx, jfloat ry,
    jfloat lt, jfloat rt)
{
    NcPadState s = {0};
    s.buttons = (uint16_t)buttons;
    for (unsigned i = 0; i < 6; i++) {
        s.analog[i] = analog_mask & (1 << i) ? 0xFF : 0;
    }
    s.analog[6] = (uint8_t)(lt * 255.0f);
    s.analog[7] = (uint8_t)(rt * 255.0f);
    s.lx = (int16_t)(lx * 32767.0f);
    s.ly = (int16_t)(-ly * 32767.0f); /* screen down is stick down */
    s.rx = (int16_t)(rx * 32767.0f);
    s.ry = (int16_t)(-ry * 32767.0f);
    nc_session_set_overlay(&s);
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

static int16_t clamp16(int v)
{
    return (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
}

/* The Duke from a modern gamepad: face buttons and black/white (the shoulder
 * buttons) are analog on the Xbox, fully pressed here; stick Y points up. */
static void read_gamepad(SDL_Gamepad *p, NcPadState *s)
{
    static const SDL_GamepadButton k_analog[6] = {
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
        SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    };
    static const struct {
        SDL_GamepadButton b;
        uint16_t bit;
    } k_digital[] = {
        {SDL_GAMEPAD_BUTTON_DPAD_UP, NC_PAD_DPAD_UP},     {SDL_GAMEPAD_BUTTON_DPAD_DOWN, NC_PAD_DPAD_DOWN},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, NC_PAD_DPAD_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, NC_PAD_DPAD_RIGHT},
        {SDL_GAMEPAD_BUTTON_START, NC_PAD_START},         {SDL_GAMEPAD_BUTTON_BACK, NC_PAD_BACK},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, NC_PAD_LTHUMB},   {SDL_GAMEPAD_BUTTON_RIGHT_STICK, NC_PAD_RTHUMB},
    };
    for (unsigned i = 0; i < 6; i++) {
        if (SDL_GetGamepadButton(p, k_analog[i])) {
            s->analog[i] = 0xFF;
        }
    }
    for (unsigned i = 0; i < sizeof(k_digital) / sizeof(k_digital[0]); i++) {
        if (SDL_GetGamepadButton(p, k_digital[i].b)) {
            s->buttons |= k_digital[i].bit;
        }
    }
    const int lt = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) >> 7;
    const int rt = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) >> 7;
    if (lt > s->analog[6]) {
        s->analog[6] = (uint8_t)lt;
    }
    if (rt > s->analog[7]) {
        s->analog[7] = (uint8_t)rt;
    }
    const int lx = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTX), ly = -SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTY);
    const int rx = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_RIGHTX), ry = -SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_RIGHTY);
    /* The stick pushed furthest wins between the pad and the overlay. */
    if (abs(lx) + abs(ly) > abs(s->lx) + abs(s->ly)) {
        s->lx = clamp16(lx);
        s->ly = clamp16(ly);
    }
    if (abs(rx) + abs(ry) > abs(s->rx) + abs(s->ry)) {
        s->rx = clamp16(rx);
        s->ry = clamp16(ry);
    }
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
                read_gamepad(pad, &s);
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
