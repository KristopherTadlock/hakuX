/*
 * hakuX HLE GPU — guest RAM's dma-buf on Linux (uma_dmabuf.c), for the
 * Vulkan import (vk/ram_import_dmabuf.c).
 */
#ifndef HW_XBOX_HLE_UMA_UMA_DMABUF_H
#define HW_XBOX_HLE_UMA_UMA_DMABUF_H

/* The dma-buf behind guest RAM (uma.h hle_uma_ram_fd), or -1. */
int hle_uma_dmabuf(void);

#endif
