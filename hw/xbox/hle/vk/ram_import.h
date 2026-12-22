/*
 * hakuX HLE GPU — guest RAM's memory handed to Vulkan (vk/guest_ram.c's
 * platform part): the buffer uma/uma.h allocated, imported so that the GPU
 * uses the guest's RAM in place. One file per platform, chosen by the build:
 *   ram_import_ahb.c     Android: an AHardwareBuffer
 *   ram_import_dmabuf.c  Linux: a dma-buf
 */
#ifndef HW_XBOX_HLE_VK_RAM_IMPORT_H
#define HW_XBOX_HLE_VK_RAM_IMPORT_H

#include "hw/xbox/hle/vk/vkdev.h"

/* The most extensions it adds. */
#define HLE_RAM_IMPORT_EXTS 3

/* The device extensions an import needs, of the n there are in have, put in
 * out: how many, or -1 when one is missing (HleCaps.ram_import false: guest
 * RAM is copied). */
int hle_ram_import_exts(const VkExtensionProperties *have, uint32_t n, uint32_t api, const char **out);

/* One import (each vkAllocateMemory takes its own). */
typedef struct HleRamImport {
    VkExternalMemoryHandleTypeFlagBits handle;
    uint32_t type_bits;         /* the memory types it can be imported as */
    VkDeviceSize size;          /* the allocation's; 0: the buffer's requirement (then the types
                                 * are the buffer's too, among type_bits) */
    VkBaseOutStructure *info;   /* the import's struct, for VkMemoryAllocateInfo's chain */
} HleRamImport;

/* Whether guest RAM is in memory of the kind imported here. */
bool hle_ram_import_have(void);
/* An import of it begun; false: the driver refuses it. */
bool hle_ram_import_begin(HleRamImport *r);
/* It ended: ok, the memory was allocated from it (or it is given up). */
void hle_ram_import_end(HleRamImport *r, bool ok);

#endif
