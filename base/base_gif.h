#pragma once

/*
 * Reusable Hardened Image Utilities (Pure C11, Zero Libc, Zero OS Headers):
 *   - Strict bounds-checked animated GIF87a/89a LZW decoder
 *   - Box/bilinear image downscaler
 *   - 24-bit BMP encoder (for clipboard bridges)
 */

#include "base_os.h"

#if defined(__GNUC__) && !defined(__clang__) && defined(__OPTIMIZE_SIZE__)
#define BASE_GIF_HOT __attribute__((hot, optimize("O3")))
#else
#define BASE_GIF_HOT
#endif

enum {
    IMG_MAX_DIM          = 16384,
    IMG_MAX_PIXELS       = 128 * 1024 * 1024,
    IMG_MAX_SRC_DIM      = 32768,
    IMG_MAX_SRC_PIXELS   = 256 * 1024 * 1024,
    GIF_MAX_DIM          = 4096,
    GIF_MAX_PIXELS       = 8 * 1024 * 1024,
    GIF_MAX_FRAMES       = 180,
    GIF_MAX_BYTES        = 12 * 1024 * 1024,
    GIF_ARGB_ALPHA_MASK  = 0xFF000000u,
    GIF_BOX_FP_ONE       = 65536u,
    GIF_BOX_FP_HALF      = 32768u,
    BMP_HDR_BYTES        = 54u,
    BMP_DIB_BYTES        = 40u,
    BMP_MAX_BYTES        = 15u * 1024u * 1024u,
    BMP_BPP_24           = 24u,
    BMP_PPM_96DPI        = 2835u,
    BMP_OFF_SIZE         = 2,
    BMP_OFF_PIXELS       = 10,
    BMP_OFF_DIB          = 14,
    BMP_OFF_W            = 18,
    BMP_OFF_H            = 22,
    BMP_OFF_PLANES       = 26,
    BMP_OFF_BPP          = 28,
    BMP_OFF_COMP         = 30,
    BMP_OFF_IMG_BYTES    = 34,
    BMP_OFF_XPPM         = 38,
    BMP_OFF_YPPM         = 42,
    BMP_BYTE_3           = 3,
    BMP_ROW_ALIGN_MASK   = 3u,
    GIF_HDR_MIN_LEN      = 14,
    GIF_SIG_LEN          = 6,
    GIF_HDR_W_LO         = 6,
    GIF_HDR_W_HI         = 7,
    GIF_HDR_H_LO         = 8,
    GIF_HDR_H_HI         = 9,
    GIF_HDR_PACKED_POS   = 10,
    GIF_GCT_START        = 13,
    GIF_PAL_MAX          = 256,
    GIF_LZW_TABLE_CAP    = 4096,
    GIF_LZW_MIN_CODE     = 2,
    GIF_LZW_MAX_CODE     = 11,
    GIF_LZW_MAX_BITS     = 12,
    GIF_DEF_DELAY_MS     = 100,
    GIF_MIN_DELAY_MS     = 80,
    GIF_CS_TO_MS         = 10,
    GIF_TRAILER          = 0x3B,
    GIF_INTRO_EXT        = 0x21,
    GIF_INTRO_IMG        = 0x2C,
    GIF_GCE_LABEL        = 0xF9,
    GIF_GCE_MIN_BSZ      = 4,
    GIF_GCE_TR_OFF       = 3,
    GIF_FLAG_CT          = 0x80u,
    GIF_FLAG_INTERLACE   = 0x40u,
    GIF_CT_SIZE_MASK     = 7u,
    GIF_DISP_MASK        = 7,
    GIF_DISP_BG          = 2,
    GIF_DISP_PREV        = 3,
    GIF_IMG_DESC_LEN     = 9,
    GIF_IMG_FH_HI        = 7,
    GIF_IMG_PACKED_OFF   = 8,
    GIF_IMG_FW_LO        = 4,
    GIF_IMG_FW_HI        = 5,
    GIF_IMG_FH_LO        = 6,
    GIF_IMG_FY_HI        = 3,
    GIF_IL_PASS_MAX      = 3,
    GIF_INIT_FRAME_CAP   = 4,
    GIF_PIXEL_BYTES      = 4,
    GIF_RGB_BYTES        = 3,
    GIF_DOWNSCALE_MAX_MB = 128,
    BYTE_BITS            = 8,
};

static inline b32 base_img_dims_valid(i32 w, i32 h) {
    return w > 0 && h > 0 && w <= IMG_MAX_DIM && h <= IMG_MAX_DIM &&
           (u64)w * (u64)h <= (u64)IMG_MAX_PIXELS;
}

static inline b32 base_img_src_dims_valid(i32 w, i32 h) {
    return w > 0 && h > 0 && w <= IMG_MAX_SRC_DIM && h <= IMG_MAX_SRC_DIM &&
           (u64)w * (u64)h <= (u64)IMG_MAX_SRC_PIXELS;
}

static inline void base_img_fit_size(i32 sw, i32 sh, i32 max_w, i32 max_h, i32 *out_w, i32 *out_h) {
    i32 nw = sw;
    i32 nh = sh;
    if (max_w > 0 && max_h > 0 && (sw > max_w || sh > max_h)) {
        f32 sc = f32_min((f32)max_w / (f32)sw, (f32)max_h / (f32)sh);
        nw = i32_max(1, (i32)((f32)sw * sc + 0.5f));
        nh = i32_max(1, (i32)((f32)sh * sc + 0.5f));
    }
    if (out_w) *out_w = nw;
    if (out_h) *out_h = nh;
}

static inline BASE_GIF_HOT void base_downscale_frame_box(const u32 *src_f, i32 sw, i32 sh,
                                                         u32 *dst_f, i32 nw, i32 nh) {
    ArenaTemp scratch = scratch_begin(0, 0);
    f32 sx = (f32)sw / (f32)nw;
    f32 sy = (f32)sh / (f32)nh;
    i32 *xs0 = arena_push_raw(scratch.arena, i32, nw);
    i32 *xs1 = arena_push_raw(scratch.arena, i32, nw);
    for (i32 x = 0; x < nw; ++x) {
        i32 x0 = i32_clamp(0, (i32)((f32)x * sx), sw - 1);
        i32 x1 = i32_clamp(x0 + 1, (i32)((f32)(x + 1) * sx), sw);
        xs0[x] = x0;
        xs1[x] = x1;
    }
    for (i32 y = 0; y < nh; ++y) {
        i32 sy0 = i32_clamp(0, (i32)((f32)y * sy), sh - 1);
        i32 sy1 = i32_clamp(sy0 + 1, (i32)((f32)(y + 1) * sy), sh);
        u32 row_cnt = (u32)(sy1 - sy0);
        u32 *drow = dst_f + (usize)y * (usize)nw;
        for (i32 x = 0; x < nw; ++x) {
            i32 sx0 = xs0[x];
            i32 sx1 = xs1[x];
            u32 cnt = row_cnt * (u32)(sx1 - sx0);
            u32 ra = 0, rr = 0, rg = 0, rb = 0;
            for (i32 yy = sy0; yy < sy1; ++yy) {
                const u32 *row = src_f + (usize)yy * (usize)sw;
                for (i32 xx = sx0; xx < sx1; ++xx) {
                    u32 p = row[xx];
                    ra += p >> 24;
                    rr += (p >> 16) & BYTE_MASK;
                    rg += (p >> 8)  & BYTE_MASK;
                    rb += p & BYTE_MASK;
                }
            }
            if (cnt == 1u) {
                drow[x] = (ra << 24) | (rr << 16) | (rg << 8) | rb;
            } else if (cnt > 1u) {
                u32 inv = (GIF_BOX_FP_ONE + (cnt >> 1)) / cnt;
                u32 oa = (ra * inv + GIF_BOX_FP_HALF) >> 16;
                u32 or_c = (rr * inv + GIF_BOX_FP_HALF) >> 16;
                u32 og = (rg * inv + GIF_BOX_FP_HALF) >> 16;
                u32 ob = (rb * inv + GIF_BOX_FP_HALF) >> 16;
                if (oa > RGBA_MAX) oa = RGBA_MAX;
                if (or_c > RGBA_MAX) or_c = RGBA_MAX;
                if (og > RGBA_MAX) og = RGBA_MAX;
                if (ob > RGBA_MAX) ob = RGBA_MAX;
                drow[x] = (oa << 24) | (or_c << 16) | (og << 8) | ob;
            }
        }
    }
    scratch_end(scratch);
}

static inline void bmp_put16(u8 *p, u16 v) {
    p[0] = (u8)(v & BYTE_MASK);
    p[1] = (u8)((v >> 8) & BYTE_MASK);
}

static inline void bmp_put32(u8 *p, u32 v) {
    p[0] = (u8)(v & BYTE_MASK);
    p[1] = (u8)((v >> 8) & BYTE_MASK);
    p[2] = (u8)((v >> 16) & BYTE_MASK);
    p[BMP_BYTE_3] = (u8)((v >> 24) & BYTE_MASK);
}

static inline b32 base_encode_bmp_bgra(const u32 *pixels, i32 w, i32 h, u8 **out_bytes, isize *out_len) {
    *out_bytes = 0;
    *out_len = 0;
    if (!pixels || !base_img_dims_valid(w, h)) return 0;
    usize row_bytes = (((usize)w * (usize)GIF_RGB_BYTES) + (usize)BMP_ROW_ALIGN_MASK) & ~(usize)BMP_ROW_ALIGN_MASK;
    usize img_bytes = row_bytes * (usize)h;
    usize total = BMP_HDR_BYTES + img_bytes;
    if (total > BMP_MAX_BYTES) return 0;

    u8 *b = (u8 *)os_mem_calloc(1, total);
    if (!b) return 0;
    b[0] = 'B';
    b[1] = 'M';
    bmp_put32(b + BMP_OFF_SIZE,      (u32)total);
    bmp_put32(b + BMP_OFF_PIXELS,    BMP_HDR_BYTES);
    bmp_put32(b + BMP_OFF_DIB,       BMP_DIB_BYTES);
    bmp_put32(b + BMP_OFF_W,         (u32)w);
    bmp_put32(b + BMP_OFF_H,         (u32)h);
    bmp_put16(b + BMP_OFF_PLANES,    1u);
    bmp_put16(b + BMP_OFF_BPP,       BMP_BPP_24);
    bmp_put32(b + BMP_OFF_COMP,      0u);
    bmp_put32(b + BMP_OFF_IMG_BYTES, (u32)img_bytes);
    bmp_put32(b + BMP_OFF_XPPM,      BMP_PPM_96DPI);
    bmp_put32(b + BMP_OFF_YPPM,      BMP_PPM_96DPI);

    for (i32 y = 0; y < h; ++y) {
        const u32 *src = pixels + (usize)(h - 1 - y) * (usize)w;
        u8 *dst = b + BMP_HDR_BYTES + (usize)y * row_bytes;
        for (i32 x = 0; x < w; ++x) {
            u32 p = src[x];
            u32 a = (p >> 24) & BYTE_MASK;
            u32 r = (p >> 16) & BYTE_MASK;
            u32 g = (p >> 8)  & BYTE_MASK;
            u32 bl = p & BYTE_MASK;
            if (a < RGBA_MAX) {
                r  = (r  * a + RGBA_MAX * (RGBA_MAX - a)) / RGBA_MAX;
                g  = (g  * a + RGBA_MAX * (RGBA_MAX - a)) / RGBA_MAX;
                bl = (bl * a + RGBA_MAX * (RGBA_MAX - a)) / RGBA_MAX;
            }
            dst[x * GIF_RGB_BYTES + 0] = (u8)bl;
            dst[x * GIF_RGB_BYTES + 1] = (u8)g;
            dst[x * GIF_RGB_BYTES + 2] = (u8)r;
        }
    }
    *out_bytes = b;
    *out_len = (isize)total;
    return 1;
}

typedef struct {
    u32       *canvas;
    const u32 *pal;
    i32        gw, gh;
    i32        fx, fy, fw, fh;
    i32        px, py;
    i32        transp_idx;
    b32        interlaced;
    i32        il_pass;
} GifRasterCtx;

static inline void gif_emit_pixel(GifRasterCtx *g, u8 idx_val) {
    static const i32 il_start[4] = { 0, 4, 2, 1 };
    static const i32 il_step[4]  = { 8, 8, 4, 2 };
    if (g->py < g->fh) {
        i32 dx = g->fx + g->px;
        i32 dy = g->fy + g->py;
        if (dx >= 0 && dx < g->gw && dy >= 0 && dy < g->gh && (i32)idx_val != g->transp_idx) {
            g->canvas[(usize)dy * (usize)g->gw + (usize)dx] = g->pal[idx_val];
        }
        g->px++;
        if (g->px >= g->fw) {
            g->px = 0;
            if (g->interlaced) {
                g->py += il_step[g->il_pass];
                while (g->py >= g->fh && g->il_pass < GIF_IL_PASS_MAX) {
                    g->il_pass++;
                    g->py = il_start[g->il_pass];
                }
            } else {
                g->py++;
            }
        }
    }
}

static inline b32 base_decode_gif(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (len < GIF_HDR_MIN_LEN) return 0;
    if (!mem_eq(data, "GIF87a", GIF_SIG_LEN) && !mem_eq(data, "GIF89a", GIF_SIG_LEN)) return 0;
    i32 gw = (i32)data[GIF_HDR_W_LO] | ((i32)data[GIF_HDR_W_HI] << 8);
    i32 gh = (i32)data[GIF_HDR_H_LO] | ((i32)data[GIF_HDR_H_HI] << 8);
    if (gw <= 0 || gh <= 0 || gw > GIF_MAX_DIM || gh > GIF_MAX_DIM ||
        (u64)gw * (u64)gh > (u64)GIF_MAX_PIXELS) {
        return 0;
    }

    i32 ow = gw;
    i32 oh = gh;
    b32 scale_on_fly = 0;
    if (max_w > 0 && max_h > 0 && (gw > max_w || gh > max_h)) {
        f32 sc = f32_min((f32)max_w / (f32)gw, (f32)max_h / (f32)gh);
        ow = i32_max(1, (i32)((f32)gw * sc + 0.5f));
        oh = i32_max(1, (i32)((f32)gh * sc + 0.5f));
        scale_on_fly = (ow != gw || oh != gh);
    }
    u64 frame_bytes = (u64)ow * (u64)oh * (u64)GIF_PIXEL_BYTES;
    if (frame_bytes == 0 || frame_bytes > GIF_MAX_BYTES) return 0;

    u8 packed = data[GIF_HDR_PACKED_POS];
    b32 has_gct = (packed & GIF_FLAG_CT) != 0;
    i32 gct_size = has_gct ? (1 << ((packed & GIF_CT_SIZE_MASK) + 1)) : 0;
    isize pos = GIF_GCT_START;
    ArenaTemp scratch = scratch_begin(0, 0);
    u32 *gct = arena_push(scratch.arena, u32, GIF_PAL_MAX);
    if (has_gct) {
        if (pos + gct_size * GIF_RGB_BYTES > len) {
            scratch_end(scratch);
            return 0;
        }
        for (i32 i = 0; i < gct_size; ++i) {
            gct[i] = GIF_ARGB_ALPHA_MASK | ((u32)data[pos] << 16) | ((u32)data[pos + 1] << 8) | (u32)data[pos + 2];
            pos += GIF_RGB_BYTES;
        }
    }

    i32 max_frames = (i32)u64_min((u64)GIF_MAX_FRAMES, (u64)GIF_MAX_BYTES / frame_bytes);
    if (max_frames < 1) max_frames = 1;

    u32 *canvas = (u32 *)os_mem_calloc((usize)gw * (usize)gh, sizeof(u32));
    u32 *prev_canvas = 0;
    u32 *frames = 0;
    i32 *delays = 0;
    i32 fcount = 0;
    i32 fcap = 0;
    if (!canvas) {
        scratch_end(scratch);
        return 0;
    }

    i32 delay_ms = GIF_DEF_DELAY_MS;
    i32 transp_idx = -1;
    i32 disposal = 0;

    u16 *prefix = arena_push_raw(scratch.arena, u16, GIF_LZW_TABLE_CAP);
    u8  *suffix = arena_push_raw(scratch.arena, u8, GIF_LZW_TABLE_CAP);
    u8  *stack  = arena_push_raw(scratch.arena, u8, GIF_LZW_TABLE_CAP);

    while (pos < len) {
        u8 intro = data[pos++];
        if (intro == GIF_TRAILER) break;
        if (intro == GIF_INTRO_EXT) {
            if (pos >= len) break;
            u8 label = data[pos++];
            if (label == GIF_GCE_LABEL && pos < len) {
                u8 bsz = data[pos++];
                if (bsz >= GIF_GCE_MIN_BSZ && pos + bsz <= len) {
                    u8 gp = data[pos];
                    disposal = (gp >> 2) & GIF_DISP_MASK;
                    b32 has_tr = (gp & 1) != 0;
                    i32 d_cs = (i32)data[pos + 1] | ((i32)data[pos + 2] << 8);
                    delay_ms = (d_cs <= 1) ? GIF_MIN_DELAY_MS : (d_cs * GIF_CS_TO_MS);
                    transp_idx = has_tr ? (i32)data[pos + GIF_GCE_TR_OFF] : -1;
                }
                pos = isize_min(len, pos + (isize)bsz);
                while (pos < len && data[pos] > 0) pos = isize_min(len, pos + 1 + (isize)data[pos]);
                if (pos < len) pos++;
            } else {
                while (pos < len && data[pos] > 0) pos = isize_min(len, pos + 1 + (isize)data[pos]);
                if (pos < len) pos++;
            }
            continue;
        }
        if (intro != GIF_INTRO_IMG) continue;
        if (pos + GIF_IMG_DESC_LEN > len) break;

        i32 fx = (i32)data[pos] | ((i32)data[pos + 1] << 8);
        i32 fy = (i32)data[pos + 2] | ((i32)data[pos + GIF_IMG_FY_HI] << 8);
        i32 fw = (i32)data[pos + GIF_IMG_FW_LO] | ((i32)data[pos + GIF_IMG_FW_HI] << 8);
        i32 fh = (i32)data[pos + GIF_IMG_FH_LO] | ((i32)data[pos + GIF_IMG_FH_HI] << 8);
        u8 ip = data[pos + GIF_IMG_PACKED_OFF];
        pos += GIF_IMG_DESC_LEN;

        b32 has_lct = (ip & GIF_FLAG_CT) != 0;
        b32 interlaced = (ip & GIF_FLAG_INTERLACE) != 0;
        u32 lct[GIF_PAL_MAX];
        mem_zero(lct, sizeof(lct));
        const u32 *pal = gct;
        if (has_lct) {
            i32 lct_sz = 1 << ((ip & GIF_CT_SIZE_MASK) + 1);
            if (pos + lct_sz * GIF_RGB_BYTES > len) break;
            for (i32 i = 0; i < lct_sz; ++i) {
                lct[i] = GIF_ARGB_ALPHA_MASK | ((u32)data[pos] << 16) | ((u32)data[pos + 1] << 8) | (u32)data[pos + 2];
                pos += GIF_RGB_BYTES;
            }
            pal = lct;
        }
        if (pos >= len) break;
        i32 min_code_size = data[pos++];
        if (min_code_size < GIF_LZW_MIN_CODE || min_code_size > GIF_LZW_MAX_CODE) break;

        isize sb_start = pos;
        isize total_lzw = 0;
        isize scan = pos;
        while (scan < len && data[scan] > 0) {
            u8 bsz = data[scan];
            if (scan + 1 + bsz > len) {
                scan = len;
                break;
            }
            total_lzw += bsz;
            scan += 1 + bsz;
        }
        if (scan < len) scan++;
        pos = scan;

        if (fcount >= max_frames || fw <= 0 || fh <= 0 || total_lzw <= 0) {
            delay_ms = GIF_DEF_DELAY_MS;
            transp_idx = -1;
            disposal = 0;
            continue;
        }

        if (disposal == GIF_DISP_PREV) {
            if (!prev_canvas) {
                prev_canvas = (u32 *)os_mem_calloc((usize)gw * (usize)gh, sizeof(u32));
            }
            if (prev_canvas) {
                mem_copy(prev_canvas, canvas, (usize)gw * (usize)gh * sizeof(u32));
            }
        }

        i32 clear_code = 1 << min_code_size;
        i32 eoi_code   = clear_code + 1;
        i32 code_size  = min_code_size + 1;
        i32 next_code  = eoi_code + 1;
        i32 old_code   = -1;
        u8  first_char = 0;

        u32 bit_buf = 0;
        i32 bit_cnt = 0;
        isize sb_p = sb_start;
        i32 sb_rem = 0;

        GifRasterCtx gctx = {
            .canvas = canvas, .pal = pal,
            .gw = gw, .gh = gh, .fx = fx, .fy = fy, .fw = fw, .fh = fh,
            .px = 0, .py = 0, .transp_idx = transp_idx,
            .interlaced = interlaced, .il_pass = 0,
        };

        for (;;) {
            while (bit_cnt < code_size) {
                if (sb_rem == 0) {
                    if (sb_p >= len || data[sb_p] == 0) goto frame_done;
                    sb_rem = data[sb_p++];
                    if (sb_p + sb_rem > len) goto frame_done;
                }
                bit_buf |= ((u32)data[sb_p++]) << bit_cnt;
                bit_cnt += BYTE_BITS;
                sb_rem--;
            }
            i32 code = (i32)(bit_buf & ((1u << code_size) - 1u));
            bit_buf >>= code_size;
            bit_cnt -= code_size;

            if (code == clear_code) {
                code_size = min_code_size + 1;
                next_code = eoi_code + 1;
                old_code = -1;
                continue;
            }
            if (code == eoi_code) break;
            if (old_code < 0) {
                if (code < clear_code) {
                    gif_emit_pixel(&gctx, (u8)code);
                    old_code = code;
                    first_char = (u8)code;
                }
                continue;
            }

            i32 in_code = code;
            i32 top = 0;
            if (code >= next_code) {
                if (code > next_code) break;
                stack[top++] = first_char;
                code = old_code;
            }
            i32 guard = 0;
            while (code >= clear_code && top < GIF_LZW_TABLE_CAP && guard++ < GIF_LZW_TABLE_CAP) {
                stack[top++] = suffix[code];
                code = prefix[code];
            }
            if (code >= clear_code || top >= GIF_LZW_TABLE_CAP) break;
            first_char = (u8)code;
            stack[top++] = first_char;
            while (top > 0) gif_emit_pixel(&gctx, stack[--top]);

            if (next_code < GIF_LZW_TABLE_CAP) {
                prefix[next_code] = (u16)old_code;
                suffix[next_code] = first_char;
                next_code++;
                if (next_code == (1 << code_size) && code_size < GIF_LZW_MAX_BITS) code_size++;
            }
            old_code = in_code;
        }

    frame_done:
        if (fcount >= fcap) {
            i32 ncap = fcap == 0 ? GIF_INIT_FRAME_CAP : i32_min(max_frames, fcap * 2);
            u32 *nf = (u32 *)os_mem_realloc(frames, (usize)ncap * (usize)ow * (usize)oh * sizeof(u32));
            i32 *nd = (i32 *)os_mem_realloc(delays, (usize)ncap * sizeof(i32));
            if (!nf || !nd) {
                os_mem_free(nf ? nf : frames);
                os_mem_free(nd ? nd : delays);
                frames = 0;
                delays = 0;
                fcount = 0;
                break;
            }
            frames = nf;
            delays = nd;
            fcap = ncap;
        }
        u32 *dst_frame = frames + (usize)fcount * (usize)ow * (usize)oh;
        if (scale_on_fly) {
            base_downscale_frame_box(canvas, gw, gh, dst_frame, ow, oh);
        } else {
            mem_copy(dst_frame, canvas, (usize)ow * (usize)oh * sizeof(u32));
        }
        delays[fcount] = delay_ms;
        fcount++;

        if (disposal == GIF_DISP_BG) {
            i32 x0 = i32_clamp(0, fx, gw);
            i32 x1 = i32_clamp(x0, fx + fw, gw);
            i32 y0 = i32_clamp(0, fy, gh);
            i32 y1 = i32_clamp(y0, fy + fh, gh);
            for (i32 y = y0; y < y1; ++y) {
                mem_zero(canvas + (usize)y * (usize)gw + x0, (usize)(x1 - x0) * sizeof(u32));
            }
        } else if (disposal == GIF_DISP_PREV && prev_canvas) {
            mem_copy(canvas, prev_canvas, (usize)gw * (usize)gh * sizeof(u32));
        }
        delay_ms = GIF_DEF_DELAY_MS;
        transp_idx = -1;
        disposal = 0;
    }

    os_mem_free(canvas);
    os_mem_free(prev_canvas);
    scratch_end(scratch);
    if (fcount <= 0) {
        os_mem_free(frames);
        os_mem_free(delays);
        return 0;
    }
    out->pixels = frames;
    out->delays_ms = delays;
    out->frame_count = fcount;
    out->w = ow;
    out->h = oh;
    return 1;
}

static inline void base_downscale_image_if_needed(OS_DecodedImage *img, i32 max_w, i32 max_h) {
    if (!img || !img->pixels || img->frame_count <= 0 || !base_img_dims_valid(img->w, img->h)) return;
    i32 nw = 0;
    i32 nh = 0;
    base_img_fit_size(img->w, img->h, max_w, max_h, &nw, &nh);
    if (nw == img->w && nh == img->h) return;
    u64 bytes = (u64)img->frame_count * (u64)nw * (u64)nh * (u64)GIF_PIXEL_BYTES;
    if (bytes == 0 || bytes > (u64)MB(GIF_DOWNSCALE_MAX_MB)) return;
    u32 *dst = (u32 *)os_mem_alloc((usize)bytes);
    if (!dst) return;

    for (i32 f = 0; f < img->frame_count; ++f) {
        const u32 *src_f = img->pixels + (usize)f * (usize)img->w * (usize)img->h;
        u32 *dst_f = dst + (usize)f * (usize)nw * (usize)nh;
        base_downscale_frame_box(src_f, img->w, img->h, dst_f, nw, nh);
    }
    os_mem_free(img->pixels);
    img->pixels = dst;
    img->w = nw;
    img->h = nh;
}
