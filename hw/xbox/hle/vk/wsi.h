/*
 * hakuX HLE GPU — the window's images (the presenter's platform part,
 * vk/swapchain.c): where they come from and how one gets on the screen.
 * One file per platform, chosen by the build (native/cmake/hle.cmake):
 *   wsi_android.c  a Vulkan swapchain of the activity's window
 *   wsi_kms.c      Linux: scanout buffers of the display itself, flipped by
 *                  the program (no window system)
 * What a frame looks like in them (its place, scaling, anti-aliasing, gamma
 * ramp, the turn to the panel) is swapchain.c's on every platform.
 *
 * All on the window's thread, but for the extension lists (hle_vk_init).
 */
#ifndef HW_XBOX_HLE_VK_WSI_H
#define HW_XBOX_HLE_VK_WSI_H

#include "hw/xbox/hle/vk/vkdev.h"

/* The platform's window: an ANativeWindow, or wsi_kms.h's output. */
struct HleWindow;

/* The most extensions either list adds. */
#define HLE_WSI_EXTS 6

/* The extensions the window's images need, of the n there are in have, put
 * in out: how many, or -1 when one is missing (nothing can be presented:
 * HleCaps.swapchain false). 0 when none is needed. */
int hle_wsi_instance_exts(const VkExtensionProperties *have, uint32_t n, const char **out);
int hle_wsi_device_exts(const VkExtensionProperties *have, uint32_t n, uint32_t api, const char **out);

/* The images made for a window (hle_wsi_make). */
typedef struct HleWsiImages {
    uint32_t n;
    VkImage *img;               /* n; the caller's array (g_free), the images the platform's */
    VkFormat fmt;
    VkExtent2D ext;             /* the images' size, in the panel's orientation */
    unsigned turn;              /* quarter turns clockwise from the window's picture to theirs */
    bool follows;               /* the turn is the panel's now: VK_SUBOPTIMAL_KHR says it turned */
    /* a drawn image's barrier before its present */
    VkImageLayout layout;
    uint32_t qfam;              /* the queue family it is released to, or VK_QUEUE_FAMILY_IGNORED */
} HleWsiImages;

/* The window's size now, as the picture is seen (not the panel's). */
void hle_wsi_size(struct HleWindow *win, uint32_t *w, uint32_t *h);

/* win becomes the one presented to; false: it can't be. t: the presenter's
 * device table, kept until hle_wsi_close. */
bool hle_wsi_open(struct VolkDeviceTable *t, struct HleWindow *win);
/* Its images and the hold on it go: nothing on the GPU uses them any more.
 * Nothing open: does nothing. */
void hle_wsi_close(void);
/* Images for the window at w x h, in place of the ones before (nothing on
 * the GPU uses them any more); false: none, the ones before gone too. */
bool hle_wsi_make(uint32_t w, uint32_t h, HleWsiImages *out);

/* The next image to draw, *idx, waiting timeout_ns for one: the panel's pace.
 * *signals: sem gets signalled when it's ready (else it is ready now, and
 * sem is untouched). The results are vkAcquireNextImageKHR's. */
VkResult hle_wsi_acquire(uint64_t timeout_ns, VkSemaphore sem, uint32_t *idx, bool *signals);
/* Image idx, drawn, on the screen at the next refresh. drawn: a semaphore
 * the present waits for on the GPU, or VK_NULL_HANDLE (the caller waited for
 * the GPU). The results are vkQueuePresentKHR's. *held_ns: added the time
 * the queue's lock was held. */
VkResult hle_wsi_present(uint32_t idx, VkSemaphore drawn, int64_t *held_ns);
/* Whether a present here can wait for the GPU itself (false: the caller
 * waits before every present, whatever the driver). */
bool hle_wsi_waits(void);

#endif
