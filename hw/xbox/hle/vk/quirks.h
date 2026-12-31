/*
 * hakuX HLE GPU — Vulkan driver quirks: what a driver gets wrong that the
 * back end works around. Each quirk is a bit with a name and the drivers it
 * is on for by default, picked from the driver's identity at device
 * creation (quirks.c). A new one is a row in that table and a test of
 * hle_quirk() where the back end works around it.
 *
 * A/B on any driver: HAKUX_HLE_QUIRKS at start, or the live property
 * debug.hakux.quirks: names separated by commas or spaces, "+name" (or the
 * bare name) on and "-name" off on top of the driver's defaults, "+all" /
 * "-all" every quirk. Empty: the driver's defaults.
 */
#ifndef HW_XBOX_HLE_VK_QUIRKS_H
#define HW_XBOX_HLE_VK_QUIRKS_H

#include "hw/xbox/hle/vk/vkdev.h"

#include <stdbool.h>
#include <stdint.h>

enum {
    /* Binding a pipeline drops the dynamic vertex input: a draw whose input
     * equals the last one's (so the back end does not record it again)
     * fetches another layout's attributes. */
    HLE_QUIRK_VI_AFTER_PIPELINE = 1u << 0,
    /* Every dynamic state recorded again after a pipeline bind: the broad
     * form of the one above, for telling which state a driver loses. */
    HLE_QUIRK_STATE_AFTER_PIPELINE = 1u << 1,
    /* Two programs with the same invariant position math come out a depth
     * step apart when they run in different command buffers: an EQUAL pass
     * that does not write misses whole triangles. Such passes test a step
     * toward the eye and discard in the shader what is further in front
     * (vk/draw.c eq_tol, hle_draw_zeq). */
    HLE_QUIRK_EQ_DEPTH_STEP = 1u << 2,
    /* A depth clear by the pass's loadOp (an LRZ fast clear the driver keeps
     * on chip) is lost when the pass's first draws run without LRZ (the
     * depth test off: a backdrop): the depth-tested draws after them read
     * the LRZ state stored at the last pass's end and are rejected in blocks
     * of 128 x 32 pixels against the previous frame's depth. Such a pass is
     * preceded by an empty one of one pixel that clears depth, whose end
     * stores the cleared state (back.c open_pass). */
    HLE_QUIRK_LRZ_CLEAR = 1u << 3,
    /* A pipeline without a colour attachment sets the blend constants to
     * zero but keeps the ones set last as current: set again unchanged they
     * record nothing, and draws blending by them use zero. The first colour
     * draw after such a pipeline sets other constants before its own
     * (vk/draw.c). */
    HLE_QUIRK_BLEND_CONST_RESET = 1u << 4,
    /* From ARMSX2 (pcsx2/GS/Renderers/Vulkan GSDeviceVK, VKSwapChain), most of
     * them PPSSPP's first, for the drivers other than Adreno's. */
    /* vkCmdPushDescriptorSetKHR crashes even where the extension is listed
     * (Arm's driver): fbfetch's set 2 comes from a pool (vk/draw.c). Read
     * when the back end starts. */
    HLE_QUIRK_NO_PUSH_DESC = 1u << 5,
    /* A packed depth/stencil attachment whose depth and stencil load ops
     * differ corrupts (Mali): such a pass loads both and clears the other
     * aspect in it (back.c open_pass). */
    HLE_QUIRK_DS_SAME_LOAD = 1u << 6,
    /* A clip-space z equal to w corrupts the depth buffer (Mali): the vertex
     * shaders move such a vertex a hair inside (shader/ff.h). Read when the
     * back end starts: it changes the shaders. */
    HLE_QUIRK_Z_EQ_W = 1u << 7,
    /* A colour target's first pass loads its undefined contents (no clear
     * pending): zeros on Adreno, anything on GPUs that compress their
     * attachments (Mali's AFBC, Xclipse's DCC): it clears to zero there. */
    HLE_QUIRK_FRESH_CLEAR = 1u << 8,
    /* Older PowerVR drivers corrupt the output unless the swapchain is a
     * multiple of 32 pixels wide: its width is rounded down to one. */
    HLE_QUIRK_SWAP_W32 = 1u << 9,
    /* Timestamp queries never resolve (Mali-G615, and the Mali-G52 under
     * Arm's r34p0): the GPU time profile (debug) is off. */
    HLE_QUIRK_NO_TIMESTAMPS = 1u << 10,
    /* A present with a semaphore to wait on waits for it on the CPU, the
     * queue held (Qualcomm's: Android's present asks the driver for a fence
     * over it): the presenter waits for its pass itself, unlocked, and
     * presents with nothing to wait for (vk/swapchain.c). On for every
     * driver but Turnip, whose present hands the compositor a fence, and the
     * Mali-G52 under Arm's driver, whose present returns at once (measured). */
    HLE_QUIRK_PRESENT_CPU_WAIT = 1u << 11,
    /* A vertex attribute whose address its component size doesn't divide
     * (Vulkan's rule: a float at a 2-byte boundary, as an Xbox vertex of 18
     * bytes puts every other one) is read wrong, and the meshes explode
     * (Mali-G57): such a binding's vertices are copied to the arena with each
     * attribute moved to an offset its components divide (pb/pbdraw.c). */
    HLE_QUIRK_VB_ALIGN = 1u << 12,
    /* A pixel shader that writes gl_FragDepth from vW (W-buffering) hangs
     * the fragment job until the kernel hard-stops it (Mali-G57, Arm's r40p0:
     * VK_ERROR_DEVICE_LOST, "Job Hard-Stopped", GPU fault 0x4002 on job slot
     * 0): W-buffered draws test and store the rasterizer's z instead
     * (vk/draw.c), as HAKUX_HLE_DBGFLAGS bit 8 does. Read per draw. */
    HLE_QUIRK_NO_WBUF = 1u << 13,
    /* The host wait on a timeline semaphore (vkWaitSemaphores) returns
     * VK_ERROR_DEVICE_LOST and takes the session down, while the counter
     * query (vkGetSemaphoreCounterValue) keeps working: the waits poll the
     * counter in userspace instead (hle_tl_sem_wait, vk/timeline.c). On for
     * Arm's driver before r40, whose r34p0 lost the device this way on a
     * Mali-G52 (mid-game, across titles) and on a Mali-G57 (JSRF). */
    HLE_QUIRK_NO_SEM_WAIT = 1u << 14,
    /* A vertex shader that writes gl_PointSize costs the GPU's index-driven
     * shading: Mali's Bifrost can't write it there, so PanVK then runs the
     * whole shader for every vertex between a draw's lowest and highest index,
     * used or not, before any culling. Programs write it for point lists
     * only (vk/draw.c, shader/vsh.c). */
    HLE_QUIRK_NO_PSIZE = 1u << 15,
    /* A pixel shader that may discard makes the draws over the same pixels
     * wait for each other, and nothing covered is dropped before shading:
     * the alpha test is left out where it can't reject a pixel, and a blend
     * that keeps the target's colour becomes a colour mask of 0
     * (shader/alpha.h, vk/draw.c). */
    HLE_QUIRK_ALPHA_PROOF = 1u << 16,
    /* A submission ends the open pass, and the next one loads the colour and
     * depth it stored: on a slow tile-based GPU a title's many small fences
     * cost whole screens of that. They wait while the GPU is still busy with
     * what it has (back.c hold_ns). */
    HLE_QUIRK_HOLD_BUSY = 1u << 17,
    /* Every pass on a tile-based GPU reads its targets into the tiles and
     * writes them back, whatever it draws. The commands already queued tell
     * what the pass about to open needs (back.c pass_look): the render
     * targets its draws sample are made readable before it rather than by
     * splitting it, a depth buffer it doesn't use stays out of it and one it
     * only tests is not written back, and a clear followed by a change of
     * target waits for the target's return instead of making a pass. */
    HLE_QUIRK_PASS_LOOK = 1u << 18,
    /* A pixel shader that leaves out what its key settles (shader/psh.h
     * HlePshKey.lean): divisions by a q of 1, texture sizes nothing needs,
     * clamps of values already in range; shadow buffers are compared by the
     * sampler, and the combiners compute in 16-bit floats where the driver
     * takes the hint. For small GPUs: Mali-G52's one core did ten
     * arithmetic instructions for each pixel's texture read. */
    HLE_QUIRK_LEAN_PS = 1u << 19,
    /* The driver must know a draw's lowest and highest index, and reads all
     * its indices for them, from memory the CPU doesn't cache: a tenth of
     * the drawing thread in OutRun 2. The decoder knows them, and leaves
     * them in the 8 bytes before the indices (pb/pbdraw.c idx_hint) for a
     * PanVK that is told to look there (PANVK_DEBUG=index_hint). */
    HLE_QUIRK_INDEX_HINT = 1u << 20,
    /* Indexed draws with nothing recorded between them become one
     * (vk/batch.h hle_batch_join_indexed), and small draws' vertices are
     * copied side by side so that more of them can (pb/pbdraw.c arena_vtx).
     * OutRun 2's text and scores: ~250 quads a frame, a draw each. */
    HLE_QUIRK_JOIN_DRAWS = 1u << 21,
};

extern uint32_t g_hle_quirks;

static inline bool hle_quirk(uint32_t q)
{
    return (g_hle_quirks & q) != 0;
}

/* The driver's quirks (the device is created), and HAKUX_HLE_QUIRKS. */
void hle_quirks_init(VkPhysicalDevice phys);

/* Once a frame: debug.hakux.quirks changed. */
void hle_quirks_poll(void);

#endif
