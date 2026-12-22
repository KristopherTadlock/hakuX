/*
 * hakuX native core, app front end — the panel's vsync on Linux, for the
 * emulated display (vsync_android.c has the why): a thread waits for each of
 * the output's vblanks, and hands its time to the NV2A's vblank clock.
 */
#include "native/app/app.h"
#include "native/app/linux_app.h"
#include "native/core/irq.h"
#include "native/dev/dev.h"
#include "hw/xbox/hle/vk/wsi_kms.h"

#include <pthread.h>
#include <time.h>

static void *vsync_thread(void *arg)
{
    struct HleWindow *win = arg;
    bool said = false;
    for (;;) {
        uint64_t ns;
        const bool ok = hle_kms_wait_vblank(win, &ns);
        if (ok) {
            nc_dev_nv2a_display_vsync(ns);
            said = false;
        } else if (!said) {
            said = true;
            nc_log("hakuX-app", "vsync: none from the output; the vblank runs free");
        }
        if (!ok || nc_paused()) {
            /* off (no mode set yet), or the emulation paused: a look now and then */
            const struct timespec ts = { 0, ok ? 200000000 : 50000000 };
            nanosleep(&ts, NULL);
        }
    }
    return NULL;
}

void nc_vsync_start(void)
{
    pthread_t t;
    struct HleWindow *win = nc_linux_window();
    if (win && pthread_create(&t, NULL, vsync_thread, win) == 0) {
        pthread_detach(t);
    }
}
