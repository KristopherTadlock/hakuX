/*
 * hakuX HLE GPU — the window's images on Linux (wsi.h): the display's own
 * scanout buffers, drawn to by Vulkan and flipped here through libdrm.
 *
 * Not VK_KHR_display: a driver's own swapchain sends its frames to the
 * kernel itself, out of sight of Thimsy's plane hook, which puts the Quick
 * Menu over a game, pauses it and gives it its half of a Dual Screen
 * (libthimsy-plane, preloaded). The hook works on libdrm's calls, the
 * legacy page flip among them, so the frames are shown with those.
 *
 * Two dumb buffers (linear, XRGB8888: any display takes them), imported as
 * the presenter's images. A frame is drawn after the last one's flip came
 * through, so what it shows is picked up just after a vblank, and flipped at
 * the next. Mali's driver gives no fence for the kernel to wait for, so the
 * presenter waits for the GPU before each flip (hle_wsi_waits).
 *
 * The buffers are the panel's size and way up; the presenter turns the
 * picture into them (HleWsiImages.turn), at no cost of its own.
 */
#include "hw/xbox/hle/base.h"
#include "hw/xbox/hle/hle.h"
#include "hw/xbox/hle/util/thread.h"
#include "hw/xbox/hle/vk/kms_rules.h"
#include "hw/xbox/hle/vk/wsi.h"
#include "hw/xbox/hle/vk/wsi_kms.h"

#include <drm_fourcc.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define KMS_BUFS 2
#define FLIP_LOST_NS 1000000000ll       /* a flip whose event never came: the mode set again */

typedef struct KmsBuf {
    uint32_t handle, fb, pitch;
    VkImage img;
    VkDeviceMemory mem;
} KmsBuf;

struct HleWindow {
    int fd;
    uint32_t conn, crtc;
    unsigned pipe;              /* the CRTC's place in the card's list (vblank waits) */
    drmModeModeInfo mode;
    unsigned turn;
    KmsBuf buf[KMS_BUFS];
    bool made;
    bool lit;                   /* the mode is set, with one of our buffers */
    int front;                  /* on screen: a buffer, or -1 */
    int next;                   /* flipped to, its event not come yet, or -1 */
    int64_t next_ns;            /* when that flip was asked for */
    /* the image the run before this one left on screen (hle_kms_hand_over) */
    uint32_t held_fb, held_handle, held_pitch;
};

static struct {
    struct VolkDeviceTable *t;
    struct HleWindow *win;
} g_wk;

#define T (*g_wk.t)
#define KMS_LOG(...) hle_log("hakuX-hle-back", __VA_ARGS__)

/* ---- the output ---- */

/* The CRTC lighting the connector now, or the first it can use. */
static bool pick_crtc(struct HleWindow *w, const drmModeRes *res, const drmModeConnector *c)
{
    drmModeEncoder *e = c->encoder_id ? drmModeGetEncoder(w->fd, c->encoder_id) : NULL;
    w->crtc = e ? e->crtc_id : 0;
    drmModeFreeEncoder(e);
    for (int i = 0; !w->crtc && i < c->count_encoders; i++) {
        e = drmModeGetEncoder(w->fd, c->encoders[i]);
        for (int k = 0; e && !w->crtc && k < res->count_crtcs; k++) {
            if (e->possible_crtcs & (1u << k)) {
                w->crtc = res->crtcs[k];
            }
        }
        drmModeFreeEncoder(e);
    }
    for (int k = 0; w->crtc && k < res->count_crtcs; k++) {
        if (res->crtcs[k] == w->crtc) {
            w->pipe = (unsigned)k;
            return true;
        }
    }
    return false;
}

/* The mode the output shows (Nano's choice), else the one it prefers. */
static void pick_mode(struct HleWindow *w, const drmModeConnector *c)
{
    w->mode = c->modes[0];
    for (int i = 0; i < c->count_modes; i++) {
        if (c->modes[i].type & DRM_MODE_TYPE_PREFERRED) {
            w->mode = c->modes[i];
            break;
        }
    }
    drmModeCrtc *now = c->encoder_id ? drmModeGetCrtc(w->fd, w->crtc) : NULL;
    for (int i = 0; now && now->mode_valid && i < c->count_modes; i++) {
        const drmModeModeInfo *m = &c->modes[i];
        if (m->hdisplay == now->mode.hdisplay && m->vdisplay == now->mode.vdisplay &&
            m->clock == now->mode.clock && m->htotal == now->mode.htotal && m->vtotal == now->mode.vtotal) {
            w->mode = *m;
            break;
        }
    }
    drmModeFreeCrtc(now);
}

static bool find_output(struct HleWindow *w)
{
    drmModeRes *res = drmModeGetResources(w->fd);
    if (!res) {
        KMS_LOG("display: no outputs on the card: %s", strerror(errno));
        return false;
    }
    const char *want = getenv("THIMSY_OUTPUT");
    drmModeConnector *c = NULL;
    for (int pass = want && *want ? 0 : 1; !c && pass < 2; pass++) {
        for (int i = 0; !c && i < res->count_connectors; i++) {
            c = drmModeGetConnector(w->fd, res->connectors[i]);
            if (c && (c->connection != DRM_MODE_CONNECTED || !c->count_modes ||
                      (!pass && !kms_connector_is(want, c->connector_type, c->connector_type_id)))) {
                drmModeFreeConnector(c);
                c = NULL;
            }
        }
        if (!c && !pass) {
            KMS_LOG("display: %s is not connected: the first output that is", want);
        }
    }
    bool ok = false;
    if (!c) {
        KMS_LOG("display: no output is connected");
    } else if (!pick_crtc(w, res, c)) {
        KMS_LOG("display: nothing can light the output");
    } else {
        w->conn = c->connector_id;
        pick_mode(w, c);
        const char *type = kms_connector_type(c->connector_type);
        KMS_LOG("display: %s-%u, %ux%u at %u Hz, the picture turned %u degrees", type ? type : "output",
                c->connector_type_id, w->mode.hdisplay, w->mode.vdisplay, w->mode.vrefresh, w->turn * 90);
        ok = true;
    }
    drmModeFreeConnector(c);
    drmModeFreeResources(res);
    return ok;
}

struct HleWindow *hle_kms_open(void)
{
    struct HleWindow *w = g_new0(struct HleWindow, 1);
    w->front = w->next = -1;
    w->fd = -1;
    /* a title's reboot: the card as the run before had it, its last image up */
    const char *kept = getenv("HAKUX_KMS_KEPT");
    unsigned fb, handle, pitch;
    if (kept && sscanf(kept, "%d:%u:%u:%u", &w->fd, &fb, &handle, &pitch) == 4 && fcntl(w->fd, F_SETFD, FD_CLOEXEC) == 0) {
        w->held_fb = fb;
        w->held_handle = handle;
        w->held_pitch = pitch;
    } else {
        /* open(), as the hook's: it gives the game its screen's lease here */
        const char *card = getenv("HAKUX_DRM_CARD");
        w->fd = open(card && *card ? card : "/dev/dri/card0", O_RDWR | O_CLOEXEC);
    }
    unsetenv("HAKUX_KMS_KEPT");
    w->turn = kms_turn(getenv("THIMSY_PANEL_ROTATION"));
    if (w->fd < 0) {
        KMS_LOG("display: the card can't be opened: %s", strerror(errno));
    } else if (find_output(w)) {
        return w;
    }
    if (w->fd >= 0) {
        close(w->fd);
    }
    g_free(w);
    return NULL;
}

void hle_kms_hand_over(struct HleWindow *w)
{
    if (!w || !w->lit || w->front < 0) {
        return;
    }
    const int up = w->next >= 0 ? w->next : w->front;
    const KmsBuf *b = &w->buf[up];
    for (int i = 0; i < KMS_BUFS; i++) {        /* the others would outlive this run */
        if (i != up && w->buf[i].fb) {
            drmModeRmFB(w->fd, w->buf[i].fb);
            drmModeDestroyDumbBuffer(w->fd, w->buf[i].handle);
        }
    }
    char v[64];
    snprintf(v, sizeof(v), "%d:%u:%u:%u", w->fd, b->fb, b->handle, b->pitch);
    if (fcntl(w->fd, F_SETFD, 0) == 0) {
        setenv("HAKUX_KMS_KEPT", v, 1);
    }
}

bool hle_kms_wait_vblank(struct HleWindow *w, uint64_t *ns)
{
    drmVBlank vb = { .request = { .type = DRM_VBLANK_RELATIVE | (drmVBlankSeqType)((w->pipe <<
                                          DRM_VBLANK_HIGH_CRTC_SHIFT) & DRM_VBLANK_HIGH_CRTC_MASK),
                                  .sequence = 1 } };
    if (drmWaitVBlank(w->fd, &vb) != 0) {
        return false;
    }
    *ns = (uint64_t)vb.reply.tval_sec * 1000000000ull + (uint64_t)vb.reply.tval_usec * 1000ull;
    return true;
}

bool hle_kms_held(const struct HleWindow *w)
{
    return w && w->held_fb != 0;
}

/* A dumb buffer in this process's memory; NULL: it can't be. */
static void *map_dumb(struct HleWindow *w, uint32_t handle, size_t size, int prot)
{
    uint64_t at;
    if (drmModeMapDumbBuffer(w->fd, handle, &at) != 0) {
        return NULL;
    }
    void *p = mmap(NULL, size, prot, MAP_SHARED, w->fd, (off_t)at);
    return p == MAP_FAILED ? NULL : p;
}

uint8_t *hle_kms_read(struct HleWindow *w, uint32_t *pw, uint32_t *ph)
{
    uint32_t handle = w->held_handle, pitch = w->held_fb ? w->held_pitch : 0;
    if (w->lit && w->front >= 0) {
        const KmsBuf *b = &w->buf[w->next >= 0 ? w->next : w->front];
        handle = b->handle;
        pitch = b->pitch;
    }
    if (!pitch) {
        return NULL;
    }
    const size_t size = (size_t)pitch * w->mode.vdisplay;
    const uint8_t *px = map_dumb(w, handle, size, PROT_READ);
    uint32_t pwid, phei;
    hle_wsi_size(w, &pwid, &phei);
    uint8_t *out = px ? malloc((size_t)pwid * phei * 3) : NULL;
    uint8_t *line = out ? malloc(pitch) : NULL;
    if (line) {
        /* by the buffer's lines, each copied out at once: uncached memory */
        for (uint32_t by = 0; by < w->mode.vdisplay; by++) {
            memcpy(line, px + (size_t)by * pitch, (size_t)w->mode.hdisplay * 4);
            for (uint32_t bx = 0; bx < w->mode.hdisplay; bx++) {
                uint32_t x, y;          /* (the turn back is the other way round) */
                kms_pixel(4 - w->turn, w->mode.hdisplay, w->mode.vdisplay, bx, by, &x, &y);
                uint8_t *o = out + ((size_t)y * pwid + x) * 3;
                const uint8_t *s = line + bx * 4;
                o[0] = s[2];
                o[1] = s[1];
                o[2] = s[0];
            }
        }
        *pw = pwid;
        *ph = phei;
    } else {
        free(out);
        out = NULL;
    }
    free(line);
    if (px) {
        munmap((void *)px, size);
    }
    return out;
}

bool hle_kms_show(struct HleWindow *w, const uint8_t *rgba)
{
    static uint32_t s_fb, s_handle;     /* the picture before this one */
    uint32_t handle, pitch, fb = 0, ww, wh;
    uint64_t size;
    if (drmModeCreateDumbBuffer(w->fd, w->mode.hdisplay, w->mode.vdisplay, 32, 0, &handle, &pitch, &size) != 0) {
        return false;
    }
    const uint32_t handles[4] = { handle }, pitches[4] = { pitch }, offsets[4] = { 0 };
    uint8_t *px = map_dumb(w, handle, (size_t)size, PROT_WRITE);
    hle_wsi_size(w, &ww, &wh);
    for (uint32_t y = 0; px && y < wh; y++) {
        for (uint32_t x = 0; x < ww; x++) {
            uint32_t bx, by;
            kms_pixel(w->turn, ww, wh, x, y, &bx, &by);
            const uint8_t *s = rgba + ((size_t)y * ww + x) * 4;
            const uint8_t v[4] = { s[2], s[1], s[0], 0 };
            memcpy(px + (size_t)by * pitch + bx * 4, v, 4);
        }
    }
    bool ok = px && drmModeAddFB2(w->fd, w->mode.hdisplay, w->mode.vdisplay, DRM_FORMAT_XRGB8888, handles, pitches,
                                  offsets, &fb, 0) == 0;
    if (px) {
        munmap(px, (size_t)size);
    }
    ok = ok && drmModeSetCrtc(w->fd, w->crtc, fb, 0, 0, &w->conn, 1, &w->mode) == 0;
    if (!ok) {
        KMS_LOG("display: no picture without the GPU: %s", strerror(errno));
        if (fb) {
            drmModeRmFB(w->fd, fb);
        }
        drmModeDestroyDumbBuffer(w->fd, handle);
        return false;
    }
    if (s_fb) {
        drmModeRmFB(w->fd, s_fb);
        drmModeDestroyDumbBuffer(w->fd, s_handle);
    }
    s_fb = fb;
    s_handle = handle;
    return true;
}

/* ---- its images (wsi.h) ---- */

int hle_wsi_instance_exts(const VkExtensionProperties *have, uint32_t n, const char **out)
{
    return 0;
}

int hle_wsi_device_exts(const VkExtensionProperties *have, uint32_t n, uint32_t api, const char **out)
{
    static const char *const k_need[] = {
        VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
        VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME, VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME,
        VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME /* Vulkan 1.2's own */ };
    const int need = api >= VK_API_VERSION_1_2 ? 4 : 5;
    for (int i = 0; i < need; i++) {
        if (!hle_vk_has_ext(have, n, k_need[i])) {
            KMS_LOG("display: the driver has no %s", k_need[i]);
            return -1;
        }
        out[i] = k_need[i];
    }
    return need;
}

bool hle_wsi_waits(void)
{
    return false;
}

void hle_wsi_size(struct HleWindow *win, uint32_t *w, uint32_t *h)
{
    *w = win->turn & 1 ? win->mode.vdisplay : win->mode.hdisplay;
    *h = win->turn & 1 ? win->mode.hdisplay : win->mode.vdisplay;
}

bool hle_wsi_open(struct VolkDeviceTable *t, struct HleWindow *win)
{
    g_wk.t = t;
    g_wk.win = win;
    return true;
}

static void drop_buf(struct HleWindow *w, KmsBuf *b)
{
    if (b->img) {
        T.vkDestroyImage(g_hvk.dev, b->img, NULL);
    }
    if (b->mem) {
        T.vkFreeMemory(g_hvk.dev, b->mem, NULL);
    }
    if (b->fb) {
        drmModeRmFB(w->fd, b->fb);
    }
    if (b->handle) {
        drmModeDestroyDumbBuffer(w->fd, b->handle);
    }
    memset(b, 0, sizeof(*b));
}

static void drop_bufs(struct HleWindow *w)
{
    for (unsigned i = 0; i < KMS_BUFS; i++) {
        drop_buf(w, &w->buf[i]);
    }
    w->made = w->lit = false;
    w->front = w->next = -1;
}

/* The image the run before this one left, off the screen now. */
static void drop_held(struct HleWindow *w)
{
    if (w->held_fb) {
        drmModeRmFB(w->fd, w->held_fb);
        drmModeDestroyDumbBuffer(w->fd, w->held_handle);
        w->held_fb = w->held_handle = 0;
    }
}

static void on_flip(int fd, unsigned seq, unsigned sec, unsigned usec, unsigned crtc, void *user)
{
    struct HleWindow *w = user;
    if (w != g_wk.win) {
        return;         /* the run's before this one (hle_kms_hand_over): its pointer */
    }
    if (w->next >= 0) {
        w->front = w->next;
        w->next = -1;
    }
    drop_held(w);
}

/* The flip asked for came through, or the time ran out (false). */
static bool wait_flip(struct HleWindow *w, uint64_t timeout_ns)
{
    const int64_t until = hle_now_ns() + (int64_t)timeout_ns;
    while (w->next >= 0) {
        /* what came is read first: after a still scene it came long ago */
        const int64_t left = until - hle_now_ns();
        struct pollfd p = { .fd = w->fd, .events = POLLIN };
        if (poll(&p, 1, left > 0 ? (int)((left + 999999) / 1000000) : 0) > 0) {
            drmEventContext ev = { .version = 3, .page_flip_handler2 = on_flip };
            drmHandleEvent(w->fd, &ev);
            continue;
        }
        const int64_t now = hle_now_ns();
        if (now - w->next_ns > FLIP_LOST_NS) {
            KMS_LOG("display: a flip never came through: the mode is set again");
            w->front = w->next;
            w->next = -1;
            w->lit = false;
        } else if (now >= until) {
            return false;
        }
    }
    return true;
}

void hle_wsi_close(void)
{
    struct HleWindow *w = g_wk.win;
    if (w) {
        wait_flip(w, 200000000ull);
        drop_bufs(w);
    }
    g_wk.win = NULL;
}

/* One scanout buffer, w x h, and the image that draws to it. */
static bool make_buf(struct HleWindow *win, KmsBuf *b, uint32_t w, uint32_t h, VkFormat fmt)
{
    uint32_t pitch;
    uint64_t size;
    if (drmModeCreateDumbBuffer(win->fd, kms_buffer_width(w), h, 32, 0, &b->handle, &pitch, &size) != 0) {
        KMS_LOG("display: no %ux%u buffer: %s", w, h, strerror(errno));
        return false;
    }
    b->pitch = pitch;
    const uint32_t handles[4] = { b->handle }, pitches[4] = { pitch }, offsets[4] = { 0 };
    if (drmModeAddFB2(win->fd, w, h, DRM_FORMAT_XRGB8888, handles, pitches, offsets, &b->fb, 0) != 0) {
        KMS_LOG("display: the buffer can't be shown: %s", strerror(errno));
        return false;
    }
    int fd = -1;
    if (drmPrimeHandleToFD(win->fd, b->handle, DRM_CLOEXEC | DRM_RDWR, &fd) != 0) {
        KMS_LOG("display: the buffer can't be shared: %s", strerror(errno));
        return false;
    }
    const VkSubresourceLayout plane = { .offset = 0, .rowPitch = pitch };
    const VkImageDrmFormatModifierExplicitCreateInfoEXT mod = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT,
        .drmFormatModifier = DRM_FORMAT_MOD_LINEAR, .drmFormatModifierPlaneCount = 1, .pPlaneLayouts = &plane };
    const VkExternalMemoryImageCreateInfo ext = {
        .sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, .pNext = &mod,
        .handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT };
    const VkImageCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = &ext, .imageType = VK_IMAGE_TYPE_2D, .format = fmt,
        .extent = { w, h, 1 }, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED };
    VkResult r = T.vkCreateImage(g_hvk.dev, &ici, NULL, &b->img);
    VkMemoryFdPropertiesKHR props = { .sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR };
    if (r == VK_SUCCESS) {
        r = T.vkGetMemoryFdPropertiesKHR(g_hvk.dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd, &props);
    } else {
        b->img = VK_NULL_HANDLE;
    }
    if (r == VK_SUCCESS) {
        VkMemoryRequirements req;
        T.vkGetImageMemoryRequirements(g_hvk.dev, b->img, &req);
        const int mt = hle_vk_memtype(req.memoryTypeBits & props.memoryTypeBits, 0, 0);
        const VkMemoryDedicatedAllocateInfo ded = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, .image = b->img };
        const VkImportMemoryFdInfoKHR imp = {
            .sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, .pNext = &ded,
            .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, .fd = fd };
        const VkMemoryAllocateInfo mai = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &imp,
            .allocationSize = MAX(req.size, (VkDeviceSize)size), .memoryTypeIndex = (uint32_t)MAX(mt, 0) };
        r = mt < 0 ? VK_ERROR_INVALID_EXTERNAL_HANDLE : T.vkAllocateMemory(g_hvk.dev, &mai, NULL, &b->mem);
        if (r == VK_SUCCESS) {
            fd = -1;                    /* the memory's now */
            r = T.vkBindImageMemory(g_hvk.dev, b->img, b->mem, 0);
        } else {
            b->mem = VK_NULL_HANDLE;
        }
    }
    if (fd >= 0) {
        close(fd);
    }
    if (r != VK_SUCCESS) {
        KMS_LOG("display: the GPU can't draw to a %ux%u buffer (pitch %u): %d", w, h, pitch, r);
    }
    return r == VK_SUCCESS;
}

bool hle_wsi_make(uint32_t w, uint32_t h, HleWsiImages *out)
{
    struct HleWindow *win = g_wk.win;
    /* the picture's size (hle_wsi_size) is the mode's: the buffers are too */
    const uint32_t bw = win->mode.hdisplay, bh = win->mode.vdisplay;
    const VkFormat fmt = VK_FORMAT_B8G8R8A8_UNORM;      /* XRGB8888 */
    wait_flip(win, 200000000ull);
    drop_bufs(win);
    for (unsigned i = 0; i < KMS_BUFS; i++) {
        if (!make_buf(win, &win->buf[i], bw, bh, fmt)) {
            drop_bufs(win);
            return false;
        }
    }
    win->made = true;
    VkImage *imgs = g_new0(VkImage, KMS_BUFS);
    for (unsigned i = 0; i < KMS_BUFS; i++) {
        imgs[i] = win->buf[i].img;
    }
    *out = (HleWsiImages){ .n = KMS_BUFS, .img = imgs, .fmt = fmt, .ext = { bw, bh }, .turn = win->turn,
                           .layout = VK_IMAGE_LAYOUT_GENERAL, .qfam = VK_QUEUE_FAMILY_FOREIGN_EXT };
    return true;
}

VkResult hle_wsi_acquire(uint64_t timeout_ns, VkSemaphore sem, uint32_t *idx, bool *signals)
{
    struct HleWindow *w = g_wk.win;
    *signals = false;
    if (!wait_flip(w, timeout_ns)) {
        return VK_TIMEOUT;
    }
    *idx = w->front == 0 ? 1 : 0;
    return VK_SUCCESS;
}

VkResult hle_wsi_present(uint32_t idx, VkSemaphore drawn, int64_t *held_ns)
{
    struct HleWindow *w = g_wk.win;
    KmsBuf *b = &w->buf[idx];
    if (w->lit) {
        /* the hook holds the game here while the Quick Menu is up */
        if (drmModePageFlip(w->fd, w->crtc, b->fb, DRM_MODE_PAGE_FLIP_EVENT, w) == 0) {
            w->next = (int)idx;
            w->next_ns = hle_now_ns();
            return VK_SUCCESS;
        }
        KMS_LOG("display: flip: %s; the mode is set again", strerror(errno));
        w->lit = false;
    }
    if (drmModeSetCrtc(w->fd, w->crtc, b->fb, 0, 0, &w->conn, 1, &w->mode) != 0) {
        static int64_t s_said;
        if (hle_now_ns() - s_said > 5000000000ll) {
            s_said = hle_now_ns();
            KMS_LOG("display: the mode can't be set: %s", strerror(errno));
        }
        return VK_ERROR_SURFACE_LOST_KHR;       /* swapchain.c tries again in a while */
    }
    w->lit = true;
    w->front = (int)idx;
    w->next = -1;
    drop_held(w);
    return VK_SUCCESS;
}
