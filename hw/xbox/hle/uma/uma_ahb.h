/*
 * hakuX HLE GPU — guest RAM's AHardwareBuffer on Android (uma_ahb.c), for
 * the Vulkan import (vk/ram_import_ahb.c).
 */
#ifndef HW_XBOX_HLE_UMA_UMA_AHB_H
#define HW_XBOX_HLE_UMA_UMA_AHB_H

struct AHardwareBuffer;

/* The buffer behind guest RAM (uma.h hle_uma_ram_fd), or NULL. */
struct AHardwareBuffer *hle_uma_ahb(void);

#endif
