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
    DOS_PNG_MIN_LEN = 33, DOS_PNG_CHUNK_HDR = 8, DOS_PNG_CHUNK_CRC = 4,
    DOS_PNG_CT_GRAY = 0, DOS_PNG_CT_RGB = 2, DOS_PNG_CT_PLTE = 3, DOS_PNG_CT_GA = 4, DOS_PNG_CT_RGBA = 6,
    DOS_PNG_FILT_SUB = 1, DOS_PNG_FILT_UP = 2, DOS_PNG_FILT_AVG = 3, DOS_PNG_FILT_PAETH = 4,
    DOS_PNG_PAL_MAX = 256, DOS_PNG_ALPHA_SHIFT = 24, DOS_PNG_R_SHIFT = 16, DOS_PNG_G_SHIFT = 8,
    DOS_PNG_CH_3 = 3, DOS_PNG_CH_4 = 4, DOS_PNG_MAX_MB = 64, DOS_GIF_SIG_LEN = 4,
};

static const u32 DOS_PNG_ALPHA_OPAQUE = 0xFF000000u;

static inline u32 dos_png_be32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[DOS_PNG_CH_3];
}

static inline u8 dos_png_paeth(u8 a, u8 b, u8 c) {
    i32 p = (i32)a + (i32)b - (i32)c;
    i32 pa = i32_abs(p - (i32)a);
    i32 pb = i32_abs(p - (i32)b);
    i32 pc = i32_abs(p - (i32)c);
    if (pa <= pb && pa <= pc) return a;
    return (pb <= pc) ? b : c;
}

static inline b32 dos_decode_png_mem(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    static const u8 kSig[PNG_SIG_BYTES] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    if (!data || len < DOS_PNG_MIN_LEN || !mem_eq(data, kSig, PNG_SIG_BYTES)) return 0;

    i32 w = 0;
    i32 h = 0;
    i32 ct = 0;
    u32 pal[DOS_PNG_PAL_MAX];
    i32 pal_cnt = 0;
    u8 *idat = 0;
    isize idat_len = 0;
    isize idat_cap = 0;

    isize pos = PNG_SIG_BYTES;
    while (pos + DOS_PNG_CHUNK_HDR + DOS_PNG_CHUNK_CRC <= len) {
        u32 clen = dos_png_be32(data + pos);
        const u8 *tag = data + pos + PNG_LEN_BYTES;
        isize dstart = pos + DOS_PNG_CHUNK_HDR;
        if ((u64)dstart + (u64)clen + (u64)DOS_PNG_CHUNK_CRC > (u64)len) break;
        const u8 *cd = data + dstart;
        if (mem_eq(tag, "IHDR", PNG_TAG_LEN) && clen >= PNG_IHDR_DATA_LEN) {
            w = (i32)dos_png_be32(cd);
            h = (i32)dos_png_be32(cd + PNG_IHDR_H_OFF);
            ct = (i32)cd[PNG_IHDR_COLOR_OFF];
            if (!base_img_dims_valid(w, h) || cd[PNG_IHDR_DEPTH_OFF] != PNG_BIT_DEPTH_8 ||
                cd[PNG_IHDR_INTER_OFF] != 0u) {
                os_mem_free(idat);
                return 0;
            }
        } else if (mem_eq(tag, "PLTE", PNG_TAG_LEN)) {
            pal_cnt = i32_min((i32)(clen / DOS_PNG_CH_3), DOS_PNG_PAL_MAX);
            for (i32 i = 0; i < pal_cnt; ++i) {
                const u8 *c = cd + i * DOS_PNG_CH_3;
                pal[i] = DOS_PNG_ALPHA_OPAQUE | ((u32)c[0] << DOS_PNG_R_SHIFT) | ((u32)c[1] << DOS_PNG_G_SHIFT) | (u32)c[2];
            }
        } else if (mem_eq(tag, "tRNS", PNG_TAG_LEN) && ct == DOS_PNG_CT_PLTE) {
            i32 tn = i32_min((i32)clen, pal_cnt);
            for (i32 i = 0; i < tn; ++i) pal[i] = (pal[i] & ~DOS_PNG_ALPHA_OPAQUE) | ((u32)cd[i] << DOS_PNG_ALPHA_SHIFT);
        } else if (mem_eq(tag, "IDAT", PNG_TAG_LEN) && clen > 0u) {
            isize need = idat_len + (isize)clen;
            if (need > MB(DOS_PNG_MAX_MB)) {
                os_mem_free(idat);
                return 0;
            }
            if (need > idat_cap) {
                isize ncap = isize_max(need, idat_cap * 2);
                u8 *nb = (u8 *)os_mem_realloc(idat, (usize)ncap);
                if (!nb) {
                    os_mem_free(idat);
                    return 0;
                }
                idat = nb;
                idat_cap = ncap;
            }
            mem_copy(idat + idat_len, cd, (usize)clen);
            idat_len += (isize)clen;
        } else if (mem_eq(tag, "IEND", PNG_TAG_LEN)) {
            break;
        }
        pos = dstart + (isize)clen + DOS_PNG_CHUNK_CRC;
    }

    i32 bpp = (ct == DOS_PNG_CT_GRAY || ct == DOS_PNG_CT_PLTE) ? 1 :
              (ct == DOS_PNG_CT_GA) ? 2 :
              (ct == DOS_PNG_CT_RGB) ? DOS_PNG_CH_3 :
              (ct == DOS_PNG_CT_RGBA) ? DOS_PNG_CH_4 : 0;
    if (w <= 0 || h <= 0 || bpp == 0 || !idat || idat_len <= 0) {
        os_mem_free(idat);
        return 0;
    }

    isize stride = (isize)w * (isize)bpp;
    isize raw_need = (stride + 1) * (isize)h;
    u8 *raw = (u8 *)os_mem_alloc((usize)raw_need);
    if (!raw) {
        os_mem_free(idat);
        return 0;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    isize got = zlib_decompress(idat, idat_len, raw, raw_need, sc.arena);
    scratch_end(sc);
    os_mem_free(idat);
    if (got < raw_need) {
        os_mem_free(raw);
        return 0;
    }

    u32 *px = (u32 *)os_mem_alloc((usize)w * (usize)h * sizeof(u32));
    if (!px) {
        os_mem_free(raw);
        return 0;
    }
    for (i32 y = 0; y < h; ++y) {
        u8 *cur = raw + (usize)y * (usize)(stride + 1) + 1u;
        const u8 *prev = (y > 0) ? (cur - (stride + 1)) : 0;
        u8 filt = cur[IDX_NONE];
        for (isize i = 0; i < stride; ++i) {
            u8 a = (i >= bpp) ? cur[i - bpp] : 0u;
            u8 b = prev ? prev[i] : 0u;
            u8 c = (prev && i >= bpp) ? prev[i - bpp] : 0u;
            if (filt == DOS_PNG_FILT_SUB) cur[i] = (u8)(cur[i] + a);
            else if (filt == DOS_PNG_FILT_UP) cur[i] = (u8)(cur[i] + b);
            else if (filt == DOS_PNG_FILT_AVG) cur[i] = (u8)(cur[i] + (((u32)a + (u32)b) >> 1));
            else if (filt == DOS_PNG_FILT_PAETH) cur[i] = (u8)(cur[i] + dos_png_paeth(a, b, c));
        }
        u32 *dr = px + (usize)y * (usize)w;
        for (i32 x = 0; x < w; ++x) {
            const u8 *s = cur + (usize)x * (usize)bpp;
            if (ct == DOS_PNG_CT_GRAY) {
                u32 v = s[0];
                dr[x] = DOS_PNG_ALPHA_OPAQUE | (v << DOS_PNG_R_SHIFT) | (v << DOS_PNG_G_SHIFT) | v;
            } else if (ct == DOS_PNG_CT_GA) {
                u32 v = s[0];
                dr[x] = ((u32)s[1] << DOS_PNG_ALPHA_SHIFT) | (v << DOS_PNG_R_SHIFT) | (v << DOS_PNG_G_SHIFT) | v;
            } else if (ct == DOS_PNG_CT_RGB) {
                dr[x] = DOS_PNG_ALPHA_OPAQUE | ((u32)s[0] << DOS_PNG_R_SHIFT) | ((u32)s[1] << DOS_PNG_G_SHIFT) | (u32)s[2];
            } else if (ct == DOS_PNG_CT_RGBA) {
                dr[x] = ((u32)s[DOS_PNG_CH_3] << DOS_PNG_ALPHA_SHIFT) | ((u32)s[0] << DOS_PNG_R_SHIFT) |
                        ((u32)s[1] << DOS_PNG_G_SHIFT) | (u32)s[2];
            } else {
                dr[x] = (s[0] < (u8)pal_cnt) ? pal[s[0]] : DOS_PNG_ALPHA_OPAQUE;
            }
        }
    }
    os_mem_free(raw);
    out->pixels = px;
    out->delays_ms = 0;
    out->w = w;
    out->h = h;
    out->frame_count = 1;
    base_downscale_image_if_needed(out, max_w, max_h);
    return 1;
}

static inline b32 dos_encode_png_mem(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!pixels || w <= 0 || h <= 0 || !out_data || !out_len) return 0;
    usize raw_len = (1u + (usize)w * (usize)PNG_RGB_CHANNELS) * (usize)h;
    usize n_blk = (raw_len + (usize)PNG_STORED_BLK_MAX - 1u) / (usize)PNG_STORED_BLK_MAX;
    if (n_blk == 0u) n_blk = 1u;
    usize zlen = (usize)PNG_ZLIB_HDR_BYTES + raw_len + n_blk * (usize)PNG_STORED_BLK_HDR + (usize)PNG_ZLIB_ADLER_LEN;
    usize total = (usize)PNG_SIG_BYTES + ((usize)PNG_CHUNK_OVERHEAD + (usize)PNG_IHDR_DATA_LEN) +
                  ((usize)PNG_CHUNK_OVERHEAD + zlen) + (usize)PNG_CHUNK_OVERHEAD;
    u8 *out = (u8 *)os_mem_alloc(total);
    u8 *zbuf = (u8 *)os_mem_alloc(zlen);
    u8 *raw = (u8 *)os_mem_alloc(raw_len);
    if (!out || !zbuf || !raw) {
        os_mem_free(raw);
        os_mem_free(zbuf);
        os_mem_free(out);
        return 0;
    }
    u32 a1 = 1u;
    u32 a2 = 0u;
    u8 *rp = raw;
    for (i32 y = 0; y < h; ++y) {
        *rp++ = 0u;
        png_adler_step(&a1, &a2, 0u);
        const u32 *src = pixels + (usize)y * (usize)w;
        for (i32 x = 0; x < w; ++x) {
            u32 p = src[x];
            rp[0] = (u8)((p >> PNG_SHIFT_16) & BYTE_MASK);
            rp[1] = (u8)((p >> PNG_SHIFT_8) & BYTE_MASK);
            rp[2] = (u8)(p & BYTE_MASK);
            png_adler_step(&a1, &a2, rp[0]);
            png_adler_step(&a1, &a2, rp[1]);
            png_adler_step(&a1, &a2, rp[2]);
            rp += PNG_RGB_CHANNELS;
        }
    }
    usize zp = 0u;
    zbuf[zp++] = (u8)PNG_ZLIB_CMF;
    zbuf[zp++] = (u8)PNG_ZLIB_FLG;
    for (usize off = 0u; off < raw_len; ) {
        usize blk = usize_min(raw_len - off, (usize)PNG_STORED_BLK_MAX);
        u16 l16 = (u16)blk;
        u16 nl16 = (u16)(~l16 & PNG_U16_MASK);
        zbuf[zp++] = (off + blk >= raw_len) ? 1u : 0u;
        zbuf[zp++] = (u8)(l16 & BYTE_MASK);
        zbuf[zp++] = (u8)((l16 >> PNG_SHIFT_8) & BYTE_MASK);
        zbuf[zp++] = (u8)(nl16 & BYTE_MASK);
        zbuf[zp++] = (u8)((nl16 >> PNG_SHIFT_8) & BYTE_MASK);
        mem_copy(zbuf + zp, raw + off, blk);
        zp += blk;
        off += blk;
    }
    png_put_be32(zbuf + zp, (a2 << PNG_SHIFT_16) | a1);
    zp += (usize)PNG_ZLIB_ADLER_LEN;

    static const u8 kPngSig[PNG_SIG_BYTES] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    usize pos = PNG_SIG_BYTES;
    mem_copy(out, kPngSig, PNG_SIG_BYTES);
    u8 ihdr[PNG_IHDR_DATA_LEN];
    mem_zero(ihdr, sizeof(ihdr));
    png_put_be32(ihdr, (u32)w);
    png_put_be32(ihdr + PNG_IHDR_H_OFF, (u32)h);
    ihdr[PNG_IHDR_DEPTH_OFF] = (u8)PNG_BIT_DEPTH_8;
    ihdr[PNG_IHDR_COLOR_OFF] = (u8)PNG_COLOR_TYPE_RGB;
    pos += png_write_chunk(out + pos, "IHDR", ihdr, PNG_IHDR_DATA_LEN);
    pos += png_write_chunk(out + pos, "IDAT", zbuf, zp);
    pos += png_write_chunk(out + pos, "IEND", 0, 0u);
    os_mem_free(raw);
    os_mem_free(zbuf);
    *out_data = out;
    *out_len = (isize)pos;
    return 1;
}
#endif /* OS_DOS_NEED_IMG_CODEC */
