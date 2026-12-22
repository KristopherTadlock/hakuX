/*
 * hakuX HLE GPU — guest RAM's dma-buf imported (ram_import.h).
 */
#include "hw/xbox/hle/base.h"
#include "hw/xbox/hle/uma/uma_dmabuf.h"
#include "hw/xbox/hle/vk/ram_import.h"

#include <fcntl.h>
#include <unistd.h>

int hle_ram_import_exts(const VkExtensionProperties *have, uint32_t n, uint32_t api, const char **out)
{
    if (!hle_vk_has_ext(have, n, VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME) ||
        !hle_vk_has_ext(have, n, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME)) {
        return -1;
    }
    out[0] = VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
    out[1] = VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME;
    return 2;
}

bool hle_ram_import_have(void)
{
    return hle_uma_dmabuf() >= 0;
}

static VkImportMemoryFdInfoKHR g_imp;

bool hle_ram_import_begin(HleRamImport *r)
{
    if (!g_hvk.caps.ram_import || hle_uma_dmabuf() < 0) {
        return false;
    }
    const int fd = fcntl(hle_uma_dmabuf(), F_DUPFD_CLOEXEC, 0); /* the memory's, once allocated */
    if (fd < 0) {
        return false;
    }
    VkMemoryFdPropertiesKHR props = { .sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR };
    if (g_hvk.t.vkGetMemoryFdPropertiesKHR(g_hvk.dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd,
                                           &props) != VK_SUCCESS) {
        close(fd);
        return false;
    }
    g_imp = (VkImportMemoryFdInfoKHR){ .sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,
                                       .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, .fd = fd };
    *r = (HleRamImport){ .handle = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
                         .type_bits = props.memoryTypeBits, .info = (VkBaseOutStructure *)&g_imp };
    return true;
}

void hle_ram_import_end(HleRamImport *r, bool ok)
{
    if (!ok) {
        close(g_imp.fd);                /* not taken over */
    }
    g_imp.fd = -1;
}
