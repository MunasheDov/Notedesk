#pragma once

/*
 * Internal contracts, VBE structures, pixel format blitters, and software cursor
 * compositor shared across 32-bit Protected-Mode DOS (DJGPP / DPMI) translation units:
 *   os_dos_video.c, os_dos_font.c, os_dos_sys.c
 *
 * Pure freestanding C11, zero app-domain types, zero libc headers.
 */

#ifdef __DJGPP__
#undef __STRICT_ANSI__
#endif

#include "base/base_os.h"

enum {
    DOS_VBE_INFO_SIZE       = 512,
    DOS_VBE_MODE_INFO_SIZE  = 256,
    DOS_VBE_SIG_LEN         = 4,
    DOS_VBE_RSVD_LEN        = 222,
    DOS_VBE_OEM_DATA_LEN    = 256,
    DOS_VBE_MODE_PAD_LEN    = 190,
    DOS_VBE_OK_AX           = 0x004Fu,
    DOS_VBE_FN_GET_INFO     = 0x4F00u,
    DOS_VBE_FN_GET_MODE     = 0x4F01u,
    DOS_VBE_FN_SET_MODE     = 0x4F02u,
    DOS_VBE_MODE_LFB_BIT    = 0x4000u,
    DOS_VBE_MODE_END        = 0xFFFFu,
    DOS_VBE_ATTR_SUPPORTED  = 0x0001u,
    DOS_VBE_ATTR_GRAPHICS   = 0x0010u,
    DOS_VBE_ATTR_LFB        = 0x0080u,
    DOS_VBE_ATTR_REQUIRED   = DOS_VBE_ATTR_SUPPORTED | DOS_VBE_ATTR_GRAPHICS | DOS_VBE_ATTR_LFB,
    DOS_VBE_MEM_DIRECT      = 6u,
    DOS_VGA_TEXT_MODE_03    = 0x0003u,
    DOS_INT_VIDEO           = 0x10,
    DOS_INT_KEYBOARD        = 0x16,
    DOS_INT_MOUSE           = 0x33,

    DOS_BPP_32              = 32,
    DOS_BPP_24              = 24,
    DOS_BPP_16              = 16,
    DOS_BYTES_PER_PX_32     = 4,
    DOS_BYTES_PER_PX_24     = 3,
    DOS_BYTES_PER_PX_16     = 2,

    DOS_RGB565_R_SHIFT_IN   = 19,
    DOS_RGB565_G_SHIFT_IN   = 10,
    DOS_RGB565_B_SHIFT_IN   = 3,
    DOS_RGB565_R_SHIFT_OUT  = 11,
    DOS_RGB565_G_SHIFT_OUT  = 5,
    DOS_RGB565_R_MASK       = 0x1Fu,
    DOS_RGB565_G_MASK       = 0x3Fu,
    DOS_RGB565_B_MASK       = 0x1Fu,

    DOS_CURSOR_W            = 16,
    DOS_CURSOR_H            = 16,
    DOS_CURSOR_PIXELS       = DOS_CURSOR_W * DOS_CURSOR_H,
    DOS_CURSOR_HOT_CENTER   = 7,
    DOS_CURSOR_HOT_IBEAM_X  = 4,
    DOS_CURSOR_HOT_HAND_X   = 4,

    DOS_DEFAULT_W           = 1024,
    DOS_DEFAULT_H           = 768,
    DOS_MID_W               = 800,
    DOS_MID_H               = 600,
    DOS_MIN_W               = 640,
    DOS_MIN_H               = 480,
    DOS_TITLE_CAP           = 256,
    DOS_PATH_CAP            = 512,
};

static const u32 DOS_COLOR_BLACK  = 0xFF000000u;
static const u32 DOS_COLOR_WHITE  = 0xFFFFFFFFu;
static const f32 DOS_REFRESH_HZ   = 60.0f;

typedef struct __attribute__((packed)) {
    u8  signature[DOS_VBE_SIG_LEN];
    u16 version;
    u32 oem_string_ptr;
    u32 capabilities;
    u32 video_mode_ptr;
    u16 total_memory;
    u16 oem_software_rev;
    u32 oem_vendor_name_ptr;
    u32 oem_product_name_ptr;
    u32 oem_product_rev_ptr;
    u8  reserved[DOS_VBE_RSVD_LEN];
    u8  oem_data[DOS_VBE_OEM_DATA_LEN];
} DosVbeInfo;

typedef struct __attribute__((packed)) {
    u16 attributes;
    u8  win_a;
    u8  win_b;
    u16 granularity;
    u16 win_size;
    u16 seg_a;
    u16 seg_b;
    u32 win_func_ptr;
    u16 pitch;
    u16 width;
    u16 height;
    u8  w_char;
    u8  y_char;
    u8  planes;
    u8  bpp;
    u8  banks;
    u8  memory_model;
    u8  bank_size;
    u8  image_pages;
    u8  reserved0;
    u8  red_mask;
    u8  red_pos;
    u8  green_mask;
    u8  green_pos;
    u8  blue_mask;
    u8  blue_pos;
    u8  rsvd_mask;
    u8  rsvd_pos;
    u8  direct_color_attrs;
    u32 phys_base_ptr;
    u32 offscreen_mem_off;
    u16 offscreen_mem_size;
    u16 lin_pitch;
    u8  bnk_image_pages;
    u8  lin_image_pages;
    u8  lin_red_mask;
    u8  lin_red_pos;
    u8  lin_green_mask;
    u8  lin_green_pos;
    u8  lin_blue_mask;
    u8  lin_blue_pos;
    u8  lin_rsvd_mask;
    u8  lin_rsvd_pos;
    u32 max_pixel_clock;
    u8  reserved1[DOS_VBE_MODE_PAD_LEN];
} DosVbeModeInfo;

BASE_STATIC_ASSERT(sizeof(DosVbeInfo) == DOS_VBE_INFO_SIZE, "DosVbeInfo must be 512 bytes");
BASE_STATIC_ASSERT(sizeof(DosVbeModeInfo) == DOS_VBE_MODE_INFO_SIZE, "DosVbeModeInfo must be 256 bytes");

typedef struct {
    i32 w;
    i32 h;
    i32 pitch;
    i32 bpp;
    u32 phys_base;
    u16 mode_num;
    u8  red_mask;
    u8  red_pos;
    u8  green_mask;
    u8  green_pos;
    u8  blue_mask;
    u8  blue_pos;
} DosVideoMode;

/* ---- Pure Freestanding XRGB8888 -> LFB Pixel Format Blitters ---- */

static inline void os_dos_blit_xrgb_to_xrgb32(u8 *dst, i32 dst_pitch, const u32 *src,
                                              i32 src_w, i32 x, i32 y, i32 w, i32 h) {
    if (!dst || !src || src_w <= 0 || w <= 0 || h <= 0 || x < 0 || y < 0 || dst_pitch <= 0) return;
    usize row_bytes = (usize)w * (usize)DOS_BYTES_PER_PX_32;
    for (i32 row = 0; row < h; ++row) {
        const u32 *sr = src + (usize)(y + row) * (usize)src_w + (usize)x;
        u8 *dr = dst + (usize)(y + row) * (usize)dst_pitch + (usize)x * (usize)DOS_BYTES_PER_PX_32;
        mem_copy(dr, sr, row_bytes);
    }
}

static inline void os_dos_blit_xrgb_to_bgr24(u8 *dst, i32 dst_pitch, const u32 *src,
                                             i32 src_w, i32 x, i32 y, i32 w, i32 h) {
    if (!dst || !src || src_w <= 0 || w <= 0 || h <= 0 || x < 0 || y < 0 || dst_pitch <= 0) return;
    for (i32 row = 0; row < h; ++row) {
        const u32 *sr = src + (usize)(y + row) * (usize)src_w + (usize)x;
        u8 *dr = dst + (usize)(y + row) * (usize)dst_pitch + (usize)x * (usize)DOS_BYTES_PER_PX_24;
        for (i32 col = 0; col < w; ++col) {
            u32 px = sr[col];
            dr[0] = (u8)(px & BYTE_MASK);
            dr[1] = (u8)((px >> 8) & BYTE_MASK);
            dr[2] = (u8)((px >> 16) & BYTE_MASK);
            dr += DOS_BYTES_PER_PX_24;
        }
    }
}

static inline u16 os_dos_xrgb_to_rgb565_px(u32 px) {
    u32 r5 = (px >> DOS_RGB565_R_SHIFT_IN) & DOS_RGB565_R_MASK;
    u32 g6 = (px >> DOS_RGB565_G_SHIFT_IN) & DOS_RGB565_G_MASK;
    u32 b5 = (px >> DOS_RGB565_B_SHIFT_IN) & DOS_RGB565_B_MASK;
    return (u16)((r5 << DOS_RGB565_R_SHIFT_OUT) | (g6 << DOS_RGB565_G_SHIFT_OUT) | b5);
}

static inline void os_dos_blit_xrgb_to_rgb565(u8 *dst, i32 dst_pitch, const u32 *src,
                                              i32 src_w, i32 x, i32 y, i32 w, i32 h) {
    if (!dst || !src || src_w <= 0 || w <= 0 || h <= 0 || x < 0 || y < 0 || dst_pitch <= 0) return;
    for (i32 row = 0; row < h; ++row) {
        const u32 *sr = src + (usize)(y + row) * (usize)src_w + (usize)x;
        u8 *dr = dst + (usize)(y + row) * (usize)dst_pitch + (usize)x * (usize)DOS_BYTES_PER_PX_16;
        for (i32 col = 0; col < w; ++col) {
            u16 c16 = os_dos_xrgb_to_rgb565_px(sr[col]);
            dr[0] = (u8)(c16 & BYTE_MASK);
            dr[1] = (u8)((c16 >> 8) & BYTE_MASK);
            dr += DOS_BYTES_PER_PX_16;
        }
    }
}

/* ---- Pure Freestanding Software Cursor Sprite Compositor ---- */

static inline void os_dos_cursor_hotspot(OS_Cursor kind, i32 *out_hx, i32 *out_hy) {
    i32 hx = 0;
    i32 hy = 0;
    switch (kind) {
        case OS_CURSOR_IBEAM:
            hx = DOS_CURSOR_HOT_IBEAM_X;
            hy = DOS_CURSOR_HOT_CENTER;
            break;
        case OS_CURSOR_HAND:
            hx = DOS_CURSOR_HOT_HAND_X;
            hy = 0;
            break;
        case OS_CURSOR_NS:
        case OS_CURSOR_EW:
        case OS_CURSOR_SCROLL_UP:
        case OS_CURSOR_SCROLL_DOWN:
            hx = DOS_CURSOR_HOT_CENTER;
            hy = DOS_CURSOR_HOT_CENTER;
            break;
        default:
            hx = 0;
            hy = 0;
            break;
    }
    if (out_hx) *out_hx = hx;
    if (out_hy) *out_hy = hy;
}

static inline const char *const *os_dos_cursor_sprite(OS_Cursor kind) {
    static const char *const kArrow[DOS_CURSOR_H] = {
        "B...............",
        "BB..............",
        "BWB.............",
        "BWWB............",
        "BWWWB...........",
        "BWWWWB..........",
        "BWWWWWB.........",
        "BWWWWWWB........",
        "BWWWWWWWB.......",
        "BWWWWWWWWB......",
        "BWWWWWBBBB......",
        "BWWBWWB.........",
        "BWB.BWWB........",
        "BB..BWWB........",
        ".....BWWB.......",
        "......BB........",
    };
    static const char *const kIbeam[DOS_CURSOR_H] = {
        ".BBB.BBB........",
        ".BWWBWWB........",
        "..BBWBB.........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "...BWB..........",
        "..BBWBB.........",
        ".BWWBWWB........",
        ".BBB.BBB........",
    };
    static const char *const kHand[DOS_CURSOR_H] = {
        "...BB...........",
        "..BWWB..........",
        "..BWWB..........",
        "..BWWB..........",
        "..BWWBBB........",
        "..BWWBWWBB......",
        "BBBWWBWWBWB.....",
        "BWWBWWBWWBWB....",
        "BWWBWWWWWWWB....",
        ".BWWWWWWWWWB....",
        ".BWWWWWWWWWB....",
        "..BWWWWWWWB.....",
        "..BWWWWWWWB.....",
        "...BWWWWWB......",
        "...BWWWWWB......",
        "...BBBBBBB......",
    };
    static const char *const kResizeNs[DOS_CURSOR_H] = {
        ".......B........",
        "......BWB.......",
        ".....BWWWB......",
        "....BWWWWWB.....",
        "...BBBW.WBBB....",
        "......BWB.......",
        "......BWB.......",
        "......BWB.......",
        "......BWB.......",
        "......BWB.......",
        "......BWB.......",
        "...BBBW.WBBB....",
        "....BWWWWWB.....",
        ".....BWWWB......",
        "......BWB.......",
        ".......B........",
    };
    static const char *const kResizeEw[DOS_CURSOR_H] = {
        "................",
        "................",
        "................",
        "....B......B....",
        "...BB......BB...",
        "..BWB......BWB..",
        ".BWWBBBBBBBBWWB.",
        "BWWWWWWWWWWWWWWB",
        ".BWWBBBBBBBBWWB.",
        "..BWB......BWB..",
        "...BB......BB...",
        "....B......B....",
        "................",
        "................",
        "................",
        "................",
    };
    switch (kind) {
        case OS_CURSOR_IBEAM:       return kIbeam;
        case OS_CURSOR_HAND:        return kHand;
        case OS_CURSOR_NS:
        case OS_CURSOR_SCROLL_UP:
        case OS_CURSOR_SCROLL_DOWN: return kResizeNs;
        case OS_CURSOR_EW:          return kResizeEw;
        default:                    return kArrow;
    }
}

static inline void os_dos_draw_cursor(u32 *fb, i32 fb_w, i32 fb_h, i32 cx, i32 cy, OS_Cursor kind) {
    if (!fb || fb_w <= 0 || fb_h <= 0) return;
    i32 hx = 0;
    i32 hy = 0;
    os_dos_cursor_hotspot(kind, &hx, &hy);
    const char *const *spr = os_dos_cursor_sprite(kind);
    i32 ox = cx - hx;
    i32 oy = cy - hy;
    for (i32 row = 0; row < DOS_CURSOR_H; ++row) {
        i32 py = oy + row;
        if (py < 0 || py >= fb_h) continue;
        u32 *dst = fb + (usize)py * (usize)fb_w;
        const char *line = spr[row];
        for (i32 col = 0; col < DOS_CURSOR_W; ++col) {
            i32 px = ox + col;
            if (px < 0 || px >= fb_w) continue;
            char ch = line[col];
            if (ch == 'B') dst[px] = DOS_COLOR_BLACK;
            else if (ch == 'W') dst[px] = DOS_COLOR_WHITE;
        }
    }
}

/* ---- Cross-TU Internal DOS Backend Hooks ---- */

void dos_video_emergency_text_mode(void);
void dos_video_get_cursor_pos(i32 *out_x, i32 *out_y);
void dos_fs_set_err(OS_FsErr err);
void dos_fs_set_errno(i32 err_no);

#ifdef OS_DOS_NEED_IMG_CODEC
#include "base/base_gif.h"
#include "base/base_png.h"

enum {
    DOS_GIF_SIG_LEN = 4,
};

static inline b32 dos_decode_png_mem(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    return base_decode_png(data, len, max_w, max_h, out);
}

static inline b32 dos_encode_png_mem(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    return png_encode_stored_alloc(pixels, w, h, 0, out_data, out_len);
}
#endif /* OS_DOS_NEED_IMG_CODEC */
