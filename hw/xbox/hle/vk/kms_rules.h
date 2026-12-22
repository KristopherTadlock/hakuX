/*
 * hakuX HLE GPU — the Linux display's rules that need no display
 * (wsi_kms.c; tested on the host, tests/hle/test_linux_rules.c).
 */
#ifndef HW_XBOX_HLE_VK_KMS_RULES_H
#define HW_XBOX_HLE_VK_KMS_RULES_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The kernel's name for a connector type (drm_connector_enum_list), or NULL. */
static inline const char *kms_connector_type(uint32_t type)
{
    static const char *const k_names[] = {
        "Unknown", "VGA", "DVI-I", "DVI-D", "DVI-A", "Composite", "SVIDEO", "LVDS", "Component", "DIN", "DP",
        "HDMI-A", "HDMI-B", "TV", "eDP", "Virtual", "DSI", "DPI", "Writeback", "SPI", "USB" };
    return type < sizeof(k_names) / sizeof(k_names[0]) ? k_names[type] : NULL;
}

/* Whether name ("HDMI-A-1", as in /sys/class/drm/card0-HDMI-A-1) is that
 * connector. */
static inline bool kms_connector_is(const char *name, uint32_t type, uint32_t type_id)
{
    const char *t = kms_connector_type(type);
    const size_t n = t ? strlen(t) : 0;
    if (!name || !t || strncmp(name, t, n) || name[n] != '-' || name[n + 1] < '0' || name[n + 1] > '9') {
        return false;
    }
    char *end;
    const unsigned long id = strtoul(name + n + 1, &end, 10);
    return !*end && id == type_id;
}

/* The quarter turns clockwise from the picture to the panel's scanout, from
 * THIMSY_PANEL_ROTATION: degrees the picture is turned counter-clockwise
 * (RetroArch's video_rotation x 90). Anything else: none. */
static inline unsigned kms_turn(const char *rotation)
{
    if (!rotation || !*rotation) {
        return 0;
    }
    char *end;
    const long v = strtol(rotation, &end, 10);
    if (*end || v % 90) {
        return 0;
    }
    return (unsigned)(((360 - v % 360) % 360) / 90);
}

/* Where the picture's pixel x, y (w x h, as it is seen) is in the scanout
 * buffer, turned `turn` quarters clockwise. */
static inline void kms_pixel(unsigned turn, uint32_t w, uint32_t h, uint32_t x, uint32_t y, uint32_t *bx,
                             uint32_t *by)
{
    switch (turn & 3) {
    case 1:
        *bx = h - 1 - y;
        *by = x;
        break;
    case 2:
        *bx = w - 1 - x;
        *by = h - 1 - y;
        break;
    case 3:
        *bx = y;
        *by = w - 1 - x;
        break;
    default:
        *bx = x;
        *by = y;
        break;
    }
}

/* A scanout buffer's width in pixels, for a pitch the GPU can draw to
 * (a multiple of 64 bytes at 4 bytes a pixel: Mali's linear images). */
static inline uint32_t kms_buffer_width(uint32_t w)
{
    return (w + 15u) & ~15u;
}

#endif
