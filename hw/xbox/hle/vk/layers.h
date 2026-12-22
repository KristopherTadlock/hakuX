/*
 * hakuX HLE GPU — pictures over the presented frame (vk/swapchain.c): the
 * Linux program's in-game menu and its lines, which on Android are views of
 * the activity's own. None set: the presenter does nothing for them.
 */
#ifndef HW_XBOX_HLE_VK_LAYERS_H
#define HW_XBOX_HLE_VK_LAYERS_H

#include <stdbool.h>
#include <stdint.h>

#define HLE_LAYERS 6            /* drawn in order, 0 the lowest */

/* Any thread: layer n is this picture (iw x ih, RGBA, premultiplied, copied
 * here) over the window's rectangle, from the next refresh on. rgba NULL:
 * nothing. The gamma ramp is the game's, not theirs. */
void hle_present_layer(unsigned n, const uint8_t *rgba, uint32_t iw, uint32_t ih, int x, int y, uint32_t w,
                       uint32_t h);
/* Changes with every layer set; and what the last present that went through
 * showed: with both the same, the screen has the layers as they are. */
uint32_t hle_present_layers_set(void);
uint32_t hle_present_layers_shown(void);

#endif
