/*
 * hakuX HLE GPU — the display on Linux (wsi_kms.c): struct HleWindow is one
 * output of the DRM card, which this program is master of (there is no
 * window system).
 */
#ifndef HW_XBOX_HLE_VK_WSI_KMS_H
#define HW_XBOX_HLE_VK_WSI_KMS_H

#include <stdbool.h>
#include <stdint.h>

struct HleWindow;

/* The output THIMSY_OUTPUT names when it's connected, else the first
 * connected one, at the mode it shows now (or its preferred one). NULL:
 * none (logged). HAKUX_DRM_CARD: another card than /dev/dri/card0. */
struct HleWindow *hle_kms_open(void);

/* Any thread: waits for the output's next vblank, its time (CLOCK_MONOTONIC)
 * in *ns; false when it can't be waited for (the output is off). */
bool hle_kms_wait_vblank(struct HleWindow *win, uint64_t *ns);

/* Before the program executes itself again (a title's reboot): the image on
 * screen stays there until the new run's first. The presenter has stopped
 * for good: only the exec may follow. */
void hle_kms_hand_over(struct HleWindow *win);

#endif
