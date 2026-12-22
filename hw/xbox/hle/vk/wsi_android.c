/*
 * hakuX HLE GPU — the window's images on Android (wsi.h): a swapchain of
 * the activity's ANativeWindow. The surface follows the window: a new
 * ANativeWindow (the activity's surface made again) gets a new surface and
 * swapchain, none drops them (swapchain.c).
 */
#include "hw/xbox/hle/base.h"
#include "hw/xbox/hle/hle.h"
#include "hw/xbox/hle/vk/quirks.h"
#include "hw/xbox/hle/vk/wsi.h"

#include <android/native_window.h>
#include <vulkan/vulkan_android.h>

static struct {
    struct VolkDeviceTable *t;
    VkSurfaceKHR surf;
    VkSwapchainKHR sc;
} g_wa;

#define T (*g_wa.t)

int hle_wsi_instance_exts(const VkExtensionProperties *have, uint32_t n, const char **out)
{
    if (!hle_vk_has_ext(have, n, VK_KHR_SURFACE_EXTENSION_NAME) || !hle_vk_has_ext(have, n, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME)) {
        return -1;
    }
    out[0] = VK_KHR_SURFACE_EXTENSION_NAME;
    out[1] = VK_KHR_ANDROID_SURFACE_EXTENSION_NAME;
    return 2;
}

int hle_wsi_device_exts(const VkExtensionProperties *have, uint32_t n, uint32_t api, const char **out)
{
    if (!hle_vk_has_ext(have, n, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
        return -1;
    }
    out[0] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    return 1;
}

bool hle_wsi_waits(void)
{
    return true;
}

void hle_wsi_size(struct HleWindow *win, uint32_t *w, uint32_t *h)
{
    ANativeWindow *nw = (ANativeWindow *)win;
    *w = (uint32_t)ANativeWindow_getWidth(nw);
    *h = (uint32_t)ANativeWindow_getHeight(nw);
}

bool hle_wsi_open(struct VolkDeviceTable *t, struct HleWindow *win)
{
    g_wa.t = t;
    VkAndroidSurfaceCreateInfoKHR sci = { .sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR,
                                          .window = (ANativeWindow *)win };
    if (vkCreateAndroidSurfaceKHR(g_hvk.inst, &sci, NULL, &g_wa.surf) != VK_SUCCESS) {
        g_wa.surf = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

void hle_wsi_close(void)
{
    if (g_wa.sc) {
        T.vkDestroySwapchainKHR(g_hvk.dev, g_wa.sc, NULL);
        g_wa.sc = VK_NULL_HANDLE;
    }
    if (g_wa.surf) {
        vkDestroySurfaceKHR(g_hvk.inst, g_wa.surf, NULL);
        g_wa.surf = VK_NULL_HANDLE;
    }
}

static void drop_old(void)
{
    if (g_wa.sc) {
        T.vkDestroySwapchainKHR(g_hvk.dev, g_wa.sc, NULL);
        g_wa.sc = VK_NULL_HANDLE;
    }
}

bool hle_wsi_make(uint32_t w, uint32_t h, HleWsiImages *out)
{
    VkSurfaceCapabilitiesKHR caps;
    VkBool32 ok = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(g_hvk.phys, g_hvk.qfam, g_wa.surf, &ok);
    if (!ok || vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_hvk.phys, g_wa.surf, &caps) != VK_SUCCESS) {
        hle_log("hakuX-hle-back", "present: the window's surface can't be presented to");
        drop_old();
        return false;
    }
    VkSurfaceFormatKHR fmts[32];
    uint32_t nf = 32;
    vkGetPhysicalDeviceSurfaceFormatsKHR(g_hvk.phys, g_wa.surf, &nf, fmts);
    /* plain 8-bit UNORM: the frame's values go out as they are (an sRGB
     * format would encode them again) */
    VkSurfaceFormatKHR fmt = nf ? fmts[0] : (VkSurfaceFormatKHR){ VK_FORMAT_R8G8B8A8_UNORM, 0 };
    for (int pass = 0; pass < 2; pass++) {
        const VkFormat want = pass ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R8G8B8A8_UNORM;
        for (uint32_t i = 0; i < nf; i++) {
            if (fmts[i].format == want && fmts[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                fmt = fmts[i];
                pass = 2;
                break;
            }
        }
    }
    /* Android may make more images than asked for (10 for 6 on a Dimensity
     * 8300), so the arrays are sized from what the swapchain reports. */
    uint32_t n = MAX(caps.minImageCount, 3u);
    if (caps.maxImageCount) {
        n = MIN(n, caps.maxImageCount);
    }
    /* Pre-rotated: the images in the panel's own orientation (its transform
     * now), the picture turned into them as it's drawn. An image in the
     * window's orientation the compositor turns itself, with the GPU at every
     * refresh (Odin 3 and RP5 panels are portrait): that composition took GPU
     * time from the game, and the Odin 3 fell to its 60 Hz mode with it.
     * Qualcomm's EGL had pre-rotated GL's buffers. */
    static const VkSurfaceTransformFlagBitsKHR k_turns[4] = {
        VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR,
        VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR, VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR };
    unsigned turn = 0;
    for (unsigned i = 0; i < 4; i++) {
        if (caps.currentTransform == k_turns[i] && (caps.supportedTransforms & k_turns[i])) {
            turn = i;
        }
    }
    const VkSurfaceTransformFlagBitsKHR tf = k_turns[turn];
    if (turn & 1) {
        const uint32_t t = w;   /* a quarter turn: the panel's width is the window's height */
        w = h;
        h = t;
    }
    w = MIN(MAX(w, caps.minImageExtent.width), caps.maxImageExtent.width);
    h = MIN(MAX(h, caps.minImageExtent.height), caps.maxImageExtent.height);
    if (hle_quirk(HLE_QUIRK_SWAP_W32) && (w & ~31u) >= MAX(caps.minImageExtent.width, 32u)) {
        w &= ~31u;                      /* older PowerVR drivers (quirks.h) */
    }
    VkCompositeAlphaFlagBitsKHR ca = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                                         ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                                         : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    VkSwapchainCreateInfoKHR ci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = g_wa.surf,
        .minImageCount = n, .imageFormat = fmt.format, .imageColorSpace = fmt.colorSpace,
        .imageExtent = { w, h }, .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = tf, .compositeAlpha = ca,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE, .oldSwapchain = g_wa.sc };
    VkSwapchainKHR sc = VK_NULL_HANDLE;
    VkResult r = T.vkCreateSwapchainKHR(g_hvk.dev, &ci, NULL, &sc);
    drop_old();
    if (r != VK_SUCCESS) {
        hle_log("hakuX-hle-back", "present: vkCreateSwapchainKHR %ux%u: %d", w, h, r);
        return false;
    }
    g_wa.sc = sc;
    uint32_t ni = 0;
    VkResult ri = T.vkGetSwapchainImagesKHR(g_hvk.dev, sc, &ni, NULL);
    VkImage *imgs = ri == VK_SUCCESS && ni ? g_new0(VkImage, ni) : NULL;
    if (imgs) {
        ri = T.vkGetSwapchainImagesKHR(g_hvk.dev, sc, &ni, imgs);
    }
    if (!imgs || ri != VK_SUCCESS) {
        hle_log("hakuX-hle-back", "present: the swapchain's %u images: %d", ni, ri);
        g_free(imgs);
        drop_old();
        return false;
    }
    *out = (HleWsiImages){ .n = ni, .img = imgs, .fmt = fmt.format, .ext = { w, h }, .turn = turn,
                           .follows = tf == caps.currentTransform, .layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                           .qfam = VK_QUEUE_FAMILY_IGNORED };
    return true;
}

VkResult hle_wsi_acquire(uint64_t timeout_ns, VkSemaphore sem, uint32_t *idx, bool *signals)
{
    *signals = true;
    return T.vkAcquireNextImageKHR(g_hvk.dev, g_wa.sc, timeout_ns, sem, VK_NULL_HANDLE, idx);
}

VkResult hle_wsi_present(uint32_t idx, VkSemaphore drawn, int64_t *held_ns)
{
    VkPresentInfoKHR pi = { .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = drawn ? 1 : 0,
                            .pWaitSemaphores = &drawn, .swapchainCount = 1, .pSwapchains = &g_wa.sc,
                            .pImageIndices = &idx };
    hle_vk_queue_lock();
    const int64_t t0 = hle_now_ns();
    const VkResult r = T.vkQueuePresentKHR(g_hvk.queue, &pi);
    *held_ns += hle_now_ns() - t0;
    hle_vk_queue_unlock();
    return r;
}
