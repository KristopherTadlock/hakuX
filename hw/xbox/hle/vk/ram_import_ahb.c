/*
 * hakuX HLE GPU — guest RAM's AHardwareBuffer imported (ram_import.h).
 */
#include "hw/xbox/hle/base.h"
#include "hw/xbox/hle/uma/uma_ahb.h"
#include "hw/xbox/hle/vk/ram_import.h"

#include <android/hardware_buffer.h>
#include <vulkan/vulkan_android.h>

int hle_ram_import_exts(const VkExtensionProperties *have, uint32_t n, uint32_t api, const char **out)
{
    if (!hle_vk_has_ext(have, n, VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME) ||
        !hle_vk_has_ext(have, n, VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME)) {
        return -1;
    }
    out[0] = VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME;
    out[1] = VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME;
    return 2;
}

bool hle_ram_import_have(void)
{
    return hle_uma_ahb() != NULL;
}

bool hle_ram_import_begin(HleRamImport *r)
{
    static VkImportAndroidHardwareBufferInfoANDROID imp;
    static PFN_vkGetAndroidHardwareBufferPropertiesANDROID get_props;
    AHardwareBuffer *ahb = hle_uma_ahb();
    if (!g_hvk.caps.ram_import || !ahb) {
        return false;
    }
    if (!get_props) {
        get_props = (PFN_vkGetAndroidHardwareBufferPropertiesANDROID)
            vkGetDeviceProcAddr(g_hvk.dev, "vkGetAndroidHardwareBufferPropertiesANDROID");
    }
    VkAndroidHardwareBufferPropertiesANDROID props = {
        .sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID };
    if (!get_props || get_props(g_hvk.dev, ahb, &props) != VK_SUCCESS) {
        return false;
    }
    imp = (VkImportAndroidHardwareBufferInfoANDROID){
        .sType = VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID, .buffer = ahb };
    *r = (HleRamImport){ .handle = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID,
                         .type_bits = props.memoryTypeBits, .size = props.allocationSize,
                         .info = (VkBaseOutStructure *)&imp };
    return true;
}

void hle_ram_import_end(HleRamImport *r, bool ok)
{
    /* an import takes a reference of its own on the buffer: nothing to give back */
}
