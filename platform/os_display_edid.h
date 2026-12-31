#ifndef OS_DISPLAY_EDID_H
#define OS_DISPLAY_EDID_H

/* Freestanding EDID parser and screen font render-mode classifier.
 * Zero OS/libc dependencies; safe to include on any platform. */

#include "../base/base_os.h"

typedef u32 OS_OsSubpxPref;
enum {
    OS_SUBPX_PREF_UNKNOWN  = 0,
    OS_SUBPX_PREF_RGB      = 1,
    OS_SUBPX_PREF_BGR      = 2,
    OS_SUBPX_PREF_VERTICAL = 3,
    OS_SUBPX_PREF_NONE     = 4,
};

enum {
    OS_EDID_NAME_CAP        = 16,
    OS_EDID_MIN_LEN         = 128,
    OS_EDID_MAGIC_LEN       = 8,
    OS_EDID_OFF_WIDTH_CM    = 21,
    OS_EDID_OFF_HEIGHT_CM   = 22,
    OS_EDID_MM_PER_CM       = 10,
    OS_EDID_DESC_OFF_0      = 54,
    OS_EDID_DESC_OFF_1      = 72,
    OS_EDID_DESC_OFF_2      = 90,
    OS_EDID_DESC_OFF_3      = 108,
    OS_EDID_DESC_COUNT      = 4,
    OS_EDID_DESC_STR_START  = 5,
    OS_EDID_DESC_STR_END    = 18,
    OS_EDID_DESC_NAME_TAG   = 0xFC,
    OS_EDID_DESC_TEXT_TAG   = 0xFE,
    OS_EDID_DESC_TAG_OFF    = 3,
    OS_EDID_DTD_H_LO        = 12,
    OS_EDID_DTD_V_LO        = 13,
    OS_EDID_DTD_HV_HI       = 14,
    OS_EDID_HI_NIBBLE_MASK  = 0xF0,
    OS_EDID_LO_NIBBLE_MASK  = 0x0F,
    OS_EDID_HI_NIBBLE_SHIFT = 4,
    OS_EDID_LO_NIBBLE_SHIFT = 8,
    OS_EDID_DTD_MIN_W_MM    = 100,
    OS_EDID_DTD_MIN_H_MM    = 60,
    OS_EDID_PPI_MIN_MM      = 50,
    OS_EDID_PPI_NUM_SCALE   = 254,
    OS_EDID_PPI_ROUND_MUL   = 5,
    OS_EDID_PPI_DEN_SCALE   = 10,
    OS_EDID_ROT_FULL        = 360,
    OS_EDID_ROT_90          = 90,
    OS_EDID_ROT_180         = 180,
    OS_EDID_ROT_270         = 270,
    OS_EDID_HIDPI_PPI       = 145,
};

static const f32 OS_EDID_HIDPI_SCALE = 1.45f;

typedef struct {
    i32  width_mm;
    i32  height_mm;
    b32  is_oled;
    char name[OS_EDID_NAME_CAP];
} OS_EdidInfo;

static inline u8 os_edid_ascii_lower(u8 c) {
    if (c >= 'A' && c <= 'Z') {
        return (u8)(c + ('a' - 'A'));
    }
    return c;
}

static inline b32 os_edid_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || needle[0] == '\0') {
        return 0;
    }
    for (isize i = 0; hay[i] != '\0'; ++i) {
        isize j = 0;
        while (needle[j] != '\0' && hay[i + j] != '\0' &&
               os_edid_ascii_lower((u8)hay[i + j]) == os_edid_ascii_lower((u8)needle[j])) {
            ++j;
        }
        if (needle[j] == '\0') {
            return 1;
        }
    }
    return 0;
}

static inline b32 os_screen_name_is_oled(const char *name) {
    static const char *const k_oled_tokens[] = {
        /* Generic OLED panel keywords */
        "oled",
        "amoled",
        "qd-oled",
        "qdoled",
        "woled",
        /* Well-known desktop OLED monitor EDID strings */
        "aw3423",
        "aw3225",
        "aw2725df",
        "fo32u",
        "fo27q",
        "pg32ucdm",
        "pg27aqdm",
        "pg42uq",
        "pg48uq",
        "27gr95qe",
        "32gs95ue",
        "45gr95qe",
        "g85sb",
        "g80sd",
        "g60sd",
        "321urx",
        "321upx",
        "271qpx",
        "xg27aqdmg",
        "lg tv",
    };
    enum { K_OLED_TOKEN_COUNT = (i32)(sizeof(k_oled_tokens) / sizeof(k_oled_tokens[0])) };

    if (!name || name[0] == '\0') {
        return 0;
    }
    for (i32 i = 0; i < K_OLED_TOKEN_COUNT; ++i) {
        if (os_edid_contains_ci(name, k_oled_tokens[i])) {
            return 1;
        }
    }
    return 0;
}

static inline void os_edid_extract_desc_str(const u8 *d, char out[OS_EDID_NAME_CAP]) {
    i32 n = 0;
    for (i32 i = OS_EDID_DESC_STR_START; i < OS_EDID_DESC_STR_END && n < OS_EDID_NAME_CAP - 1; ++i) {
        u8 ch = d[i];
        if (ch == '\n' || ch == '\0') {
            break;
        }
        out[n++] = (char)ch;
    }
    while (n > 0 && out[n - 1] == ' ') {
        --n;
    }
    out[n] = '\0';
}

static inline b32 os_edid_parse(const u8 *edid, isize len, OS_EdidInfo *out) {
    static const u8 k_magic[OS_EDID_MAGIC_LEN] = {
        0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00,
    };
    static const isize k_desc_offsets[OS_EDID_DESC_COUNT] = {
        OS_EDID_DESC_OFF_0,
        OS_EDID_DESC_OFF_1,
        OS_EDID_DESC_OFF_2,
        OS_EDID_DESC_OFF_3,
    };

    if (!out) {
        return 0;
    }
    out->width_mm  = 0;
    out->height_mm = 0;
    out->is_oled   = 0;
    out->name[0]   = '\0';

    if (!edid || len < OS_EDID_MIN_LEN) {
        return 0;
    }
    for (isize i = 0; i < OS_EDID_MAGIC_LEN; ++i) {
        if (edid[i] != k_magic[i]) {
            return 0;
        }
    }

    u8 w_cm = edid[OS_EDID_OFF_WIDTH_CM];
    u8 h_cm = edid[OS_EDID_OFF_HEIGHT_CM];
    if (w_cm > 0 && h_cm > 0) {
        out->width_mm  = (i32)w_cm * OS_EDID_MM_PER_CM;
        out->height_mm = (i32)h_cm * OS_EDID_MM_PER_CM;
    }

    b32 got_dtd_size = 0;
    for (i32 i = 0; i < OS_EDID_DESC_COUNT; ++i) {
        const u8 *d = edid + k_desc_offsets[i];
        if (d[0] != 0 || d[1] != 0) {
            if (!got_dtd_size) {
                i32 h_mm = (i32)d[OS_EDID_DTD_H_LO] | (((i32)d[OS_EDID_DTD_HV_HI] & OS_EDID_HI_NIBBLE_MASK) << OS_EDID_HI_NIBBLE_SHIFT);
                i32 v_mm = (i32)d[OS_EDID_DTD_V_LO] | (((i32)d[OS_EDID_DTD_HV_HI] & OS_EDID_LO_NIBBLE_MASK) << OS_EDID_LO_NIBBLE_SHIFT);
                if (h_mm >= OS_EDID_DTD_MIN_W_MM && v_mm >= OS_EDID_DTD_MIN_H_MM) {
                    out->width_mm  = h_mm;
                    out->height_mm = v_mm;
                    got_dtd_size   = 1;
                }
            }
        } else if (d[2] == 0 && (d[OS_EDID_DESC_TAG_OFF] == OS_EDID_DESC_NAME_TAG || d[OS_EDID_DESC_TAG_OFF] == OS_EDID_DESC_TEXT_TAG)) {
            char tmp[OS_EDID_NAME_CAP];
            os_edid_extract_desc_str(d, tmp);
            if (os_screen_name_is_oled(tmp)) {
                out->is_oled = 1;
            }
            if (d[OS_EDID_DESC_TAG_OFF] == OS_EDID_DESC_NAME_TAG && out->name[0] == '\0') {
                for (i32 j = 0; j < OS_EDID_NAME_CAP; ++j) {
                    out->name[j] = tmp[j];
                    if (tmp[j] == '\0') {
                        break;
                    }
                }
            }
        }
    }

    return 1;
}

static inline i32 os_screen_compute_ppi(i32 pix_w, i32 pix_h, i32 width_mm, i32 height_mm) {
    if (pix_w <= 0 || pix_h <= 0 || width_mm < OS_EDID_PPI_MIN_MM || height_mm < OS_EDID_PPI_MIN_MM) {
        return 0;
    }
    i32 p_maj = (pix_w >= pix_h) ? pix_w : pix_h;
    i32 p_min = (pix_w >= pix_h) ? pix_h : pix_w;
    i32 m_maj = (width_mm >= height_mm) ? width_mm : height_mm;
    i32 m_min = (width_mm >= height_mm) ? height_mm : width_mm;

    i32 ppi_maj = (p_maj * OS_EDID_PPI_NUM_SCALE + m_maj * OS_EDID_PPI_ROUND_MUL) /
                  (m_maj * OS_EDID_PPI_DEN_SCALE);
    i32 ppi_min = (p_min * OS_EDID_PPI_NUM_SCALE + m_min * OS_EDID_PPI_ROUND_MUL) /
                  (m_min * OS_EDID_PPI_DEN_SCALE);
    return (ppi_maj >= ppi_min) ? ppi_maj : ppi_min;
}

static inline OS_ScreenFontInfo os_screen_decide_render_mode(
    f32 dpi_scale,
    i32 pix_w,
    i32 pix_h,
    i32 rotation_deg,
    OS_OsSubpxPref os_pref,
    const u8 *edid,
    isize edid_len,
    const char *dev_name) {
    OS_EdidInfo edid_info;
    os_edid_parse(edid, edid_len, &edid_info);

    b32 is_oled = edid_info.is_oled || os_screen_name_is_oled(dev_name);
    i32 rot     = ((rotation_deg % OS_EDID_ROT_FULL) + OS_EDID_ROT_FULL) % OS_EDID_ROT_FULL;
    b32 is_rot90  = (rot == OS_EDID_ROT_90 || rot == OS_EDID_ROT_270);
    b32 is_rot180 = (rot == OS_EDID_ROT_180);
    i32 ppi       = os_screen_compute_ppi(pix_w, pix_h, edid_info.width_mm, edid_info.height_mm);

    OS_ScreenFontInfo info;
    info.detected_mode = OS_FONT_RENDER_GRAYSCALE;
    info.reason        = OS_SCREEN_REASON_DEFAULT;
    info.ppi           = ppi;
    info.is_oled       = is_oled;
    info.is_rotated    = is_rot90;

    if (is_rot90) {
        info.detected_mode = OS_FONT_RENDER_GRAYSCALE;
        info.reason        = OS_SCREEN_REASON_ROTATED;
    } else if (is_oled) {
        info.detected_mode = OS_FONT_RENDER_GRAYSCALE;
        info.reason        = OS_SCREEN_REASON_OLED;
    } else if (dpi_scale >= OS_EDID_HIDPI_SCALE || ppi >= OS_EDID_HIDPI_PPI) {
        info.detected_mode = OS_FONT_RENDER_GRAYSCALE;
        info.reason        = OS_SCREEN_REASON_HIDPI;
    } else if (os_pref == OS_SUBPX_PREF_VERTICAL) {
        info.detected_mode = OS_FONT_RENDER_GRAYSCALE;
        info.reason        = OS_SCREEN_REASON_VERTICAL;
    } else if (os_pref == OS_SUBPX_PREF_NONE) {
        info.detected_mode = OS_FONT_RENDER_GRAYSCALE;
        info.reason        = OS_SCREEN_REASON_FLAT;
    } else if (os_pref == OS_SUBPX_PREF_RGB) {
        info.detected_mode = is_rot180 ? OS_FONT_RENDER_BGR : OS_FONT_RENDER_RGB;
        info.reason        = OS_SCREEN_REASON_OS_PREF;
    } else if (os_pref == OS_SUBPX_PREF_BGR) {
        info.detected_mode = is_rot180 ? OS_FONT_RENDER_RGB : OS_FONT_RENDER_BGR;
        info.reason        = OS_SCREEN_REASON_OS_PREF;
    } else {
        info.detected_mode = is_rot180 ? OS_FONT_RENDER_BGR : OS_FONT_RENDER_RGB;
        info.reason        = OS_SCREEN_REASON_DEFAULT;
    }

    return info;
}

#endif /* OS_DISPLAY_EDID_H */
