/*
 * Native Deterministic NoteDesk Icon Generator (Pure C11, zero external deps).
 *
 * Emits:
 *   - assets/notedesk.ico   (multi-res ICO: 16/20/24/32/40/48/64/96/128 32-bit DIB + 256 PNG)
 *   - assets/notedesk.png   (256x256 RGBA PNG for Linux .desktop / preview)
 *   - gen/icon_data.h       (embedded 16/32/48 0xAARRGGBB arrays for X11 _NET_WM_ICON)
 */

#include "base/nob.h"
#include "tools/tool_zlib.h"
#include <math.h>

enum {
    ICON_PATH_CAP     = 1024,
    ICON_MAX_SIZE     = 256,
    ICON_RAW_CAP      = ICON_MAX_SIZE * ICON_MAX_SIZE * 4 + ICON_MAX_SIZE,
    ICON_PNG_CAP      = 512 * 1024,
    ICON_ICO_CAP      = 1024 * 1024,
    ICON_HDR_CAP      = 256 * 1024,
    ICON_MAX_PAYLOAD  = 512 * 1024,
    ICON_ENTRY_COUNT  = 10,
    ICON_HEADER_SIZE  = 6,
    ICON_ENTRY_SIZE   = 16,
};

static const i32 kIconSizes[ICON_ENTRY_COUNT] = { 16, 20, 24, 32, 40, 48, 64, 96, 128, 256 };

typedef struct {
    f64 r;
    f64 g;
    f64 b;
    f64 a;
} IconRgba;

typedef struct {
    u8   *data;
    usize len;
    i32   size;
} IconPayload;

/* ---- Analytical 2D SDF Primitives & Clover Design ---- */

static f64 ic_clamp(f64 v, f64 lo, f64 hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static f64 ic_min(f64 a, f64 b) {
    return a < b ? a : b;
}

static f64 ic_smoothstep(f64 e0, f64 e1, f64 x) {
    f64 t = ic_clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

static f64 ic_blend(f64 dst, f64 src, f64 a) {
    if (a <= 0.0) return dst;
    return dst * (1.0 - a) + src * a;
}

static f64 ic_sd_round_box(f64 px, f64 py, f64 bx, f64 by, f64 r) {
    f64 qx = fabs(px) - bx + r;
    f64 qy = fabs(py) - by + r;
    f64 m = qx > qy ? qx : qy;
    if (m > 0.0) m = 0.0;
    return hypot(qx > 0.0 ? qx : 0.0, qy > 0.0 ? qy : 0.0) + m - r;
}

static f64 ic_sd_triangle(f64 px, f64 py,
                          f64 ax, f64 ay,
                          f64 bx, f64 by,
                          f64 cx, f64 cy) {
    f64 e0x = bx - ax, e0y = by - ay;
    f64 e1x = cx - bx, e1y = cy - by;
    f64 e2x = ax - cx, e2y = ay - cy;
    f64 v0x = px - ax, v0y = py - ay;
    f64 v1x = px - bx, v1y = py - by;
    f64 v2x = px - cx, v2y = py - cy;
    f64 h0 = ic_clamp((v0x * e0x + v0y * e0y) / (e0x * e0x + e0y * e0y), 0.0, 1.0);
    f64 h1 = ic_clamp((v1x * e1x + v1y * e1y) / (e1x * e1x + e1y * e1y), 0.0, 1.0);
    f64 h2 = ic_clamp((v2x * e2x + v2y * e2y) / (e2x * e2x + e2y * e2y), 0.0, 1.0);
    f64 pq0x = v0x - e0x * h0, pq0y = v0y - e0y * h0;
    f64 pq1x = v1x - e1x * h1, pq1y = v1y - e1y * h1;
    f64 pq2x = v2x - e2x * h2, pq2y = v2y - e2y * h2;
    f64 s = (e0x * e2y - e0y * e2x) >= 0.0 ? 1.0 : -1.0;
    f64 d0sq = pq0x * pq0x + pq0y * pq0y;
    f64 d1sq = pq1x * pq1x + pq1y * pq1y;
    f64 d2sq = pq2x * pq2x + pq2y * pq2y;
    f64 d0sg = s * (v0x * e0y - v0y * e0x);
    f64 d1sg = s * (v1x * e1y - v1y * e1x);
    f64 d2sg = s * (v2x * e2y - v2y * e2x);
    f64 d_sq = ic_min(d0sq, ic_min(d1sq, d2sq));
    f64 d_sgn = ic_min(d0sg, ic_min(d1sg, d2sg));
    f64 root = sqrt(d_sq);
    return d_sgn > 0.0 ? -root : root;
}

static f64 ic_sd_page(f64 u, f64 v) {
    f64 base = ic_sd_round_box(u, v, 0.48, 0.62, 0.08);
    /* Cut top-right dog-ear corner (u + v > 0.56 with u > 0.14 && v < -0.26) */
    f64 cut_plane = (u - v - 0.72) * 0.70710678;
    return base > cut_plane ? base : cut_plane;
}

static IconRgba icon_sample_pixel(f64 u, f64 v, f64 px_size) {
    IconRgba out;
    mem_zero(&out, sizeof(out));
    f64 aa = 1.5 / px_size;

    /* 1. Rounded-square deep slate-indigo tile */
    f64 tile_d = ic_sd_round_box(u, v, 0.90, 0.90, 0.25);
    f64 tile_a = 1.0 - ic_smoothstep(-aa, aa, tile_d);
    if (tile_a <= 0.0) return out;

    f64 grad = ic_clamp((v + 0.90) / 1.80, 0.0, 1.0);
    f64 bg_r = 0.12 - 0.04 * grad;
    f64 bg_g = 0.16 - 0.05 * grad;
    f64 bg_b = 0.24 - 0.06 * grad;

    f64 glow = exp(-((u * u) + (v * v)) * 2.2);
    bg_r = ic_blend(bg_r, 0.18, glow * 0.30);
    bg_g = ic_blend(bg_g, 0.42, glow * 0.30);
    bg_b = ic_blend(bg_b, 0.78, glow * 0.30);

    f64 rim_w = 2.2 / px_size;
    if (rim_w < 0.042) rim_w = 0.042;
    f64 rim_d = fabs(tile_d + rim_w * 0.5) - rim_w * 0.5;
    f64 rim_a = (1.0 - ic_smoothstep(-aa, aa, rim_d)) * 0.85;
    f64 rim_hi = 1.0 - 0.30 * grad;
    f64 col_r = ic_blend(bg_r, 0.34 * rim_hi, rim_a);
    f64 col_g = ic_blend(bg_g, 0.48 * rim_hi, rim_a);
    f64 col_b = ic_blend(bg_b, 0.68 * rim_hi, rim_a);

    /* 2. Soft drop shadow under paper sheet */
    f64 sh_d = ic_sd_page(u - 0.03, v - 0.05);
    f64 sh_a = (1.0 - ic_smoothstep(-0.04, 0.14, sh_d)) * 0.46;
    col_r = ic_blend(col_r, 0.02, sh_a);
    col_g = ic_blend(col_g, 0.03, sh_a);
    col_b = ic_blend(col_b, 0.06, sh_a);

    /* 3. Crisp paper sheet */
    f64 page_d = ic_sd_page(u, v);
    f64 page_a = 1.0 - ic_smoothstep(-aa, aa, page_d);
    if (page_a > 0.0) {
        f64 pg = ic_clamp((v + 0.62) / 1.24, 0.0, 1.0);
        f64 pr = 0.96 - 0.06 * pg;
        f64 pgr = 0.97 - 0.05 * pg;
        f64 pb = 0.99 - 0.03 * pg;
        col_r = ic_blend(col_r, pr, page_a);
        col_g = ic_blend(col_g, pgr, page_a);
        col_b = ic_blend(col_b, pb, page_a);
    }

    /* 4. Folded top-right dog-ear flap */
    f64 fold_d = ic_sd_triangle(u, v, 0.10, -0.62, 0.48, -0.24, 0.10, -0.24);
    f64 fold_a = 1.0 - ic_smoothstep(-aa, aa, fold_d);
    if (fold_a > 0.0) {
        col_r = ic_blend(col_r, 0.72, fold_a);
        col_g = ic_blend(col_g, 0.80, fold_a);
        col_b = ic_blend(col_b, 0.92, fold_a);
    }

    /* 5. Crisp text lines + accent caret on sheet */
    static const f64 kLineY[4] = { -0.14, 0.06, 0.26, 0.44 };
    static const f64 kLineW[4] = {  0.22, 0.30, 0.30, 0.18 };
    static const f64 kLineX[4] = { -0.10, -0.02, -0.02, -0.14 };
    for (i32 li = 0; li < 4; ++li) {
        f64 ld = ic_sd_round_box(u - kLineX[li], v - kLineY[li], kLineW[li], 0.042, 0.022);
        f64 la = (1.0 - ic_smoothstep(-aa, aa, ld)) * page_a;
        if (la > 0.0) {
            f64 lr = (li == 0) ? 0.24 : 0.36;
            f64 lg = (li == 0) ? 0.52 : 0.44;
            f64 lb = (li == 0) ? 0.92 : 0.56;
            col_r = ic_blend(col_r, lr, la);
            col_g = ic_blend(col_g, lg, la);
            col_b = ic_blend(col_b, lb, la);
        }
    }
    f64 caret_d = ic_sd_round_box(u - 0.10, v - 0.44, 0.032, 0.085, 0.015);
    f64 caret_a = (1.0 - ic_smoothstep(-aa, aa, caret_d)) * page_a;
    if (caret_a > 0.0) {
        col_r = ic_blend(col_r, 0.20, caret_a);
        col_g = ic_blend(col_g, 0.54, caret_a);
        col_b = ic_blend(col_b, 0.96, caret_a);
    }

    out.r = col_r;
    out.g = col_g;
    out.b = col_b;
    out.a = tile_a;
    return out;
}

static u8 icon_quant(f64 v) {
    f64 c = ic_clamp(v, 0.0, 1.0) * 255.0 + 0.5;
    i32 n = (i32)c;
    if (n < 0) n = 0;
    if (n > 255) n = 255;
    return (u8)n;
}

static f64 icon_sample_coord(i32 pixel, f64 off, f64 px_size) {
    return (((f64)pixel + 0.5 + off) / px_size) * 2.0 - 1.0;
}

/* 4x4 supersampled rasterizer -> RGBA8 (straight alpha) */
static void icon_render_rgba(i32 size, u8 *out) {
    static const f64 OFFS[4] = { -0.375, -0.125, 0.125, 0.375 };
    usize idx = 0u;
    f64 px_size = (f64)size;
    for (i32 y = 0; y < size; ++y) {
        for (i32 x = 0; x < size; ++x) {
            f64 sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
            for (i32 oi = 0; oi < 4; ++oi) {
                f64 v = icon_sample_coord(y, OFFS[oi], px_size);
                for (i32 oj = 0; oj < 4; ++oj) {
                    f64 u = icon_sample_coord(x, OFFS[oj], px_size);
                    IconRgba c = icon_sample_pixel(u, v, px_size);
                    sr += c.r * c.a;
                    sg += c.g * c.a;
                    sb += c.b * c.a;
                    sa += c.a;
                }
            }
            f64 a_avg = sa / 16.0;
            f64 r_avg = 0.0, g_avg = 0.0, b_avg = 0.0;
            if (a_avg > 1e-5) {
                r_avg = sr / sa;
                g_avg = sg / sa;
                b_avg = sb / sa;
            }
            u8 qa = icon_quant(a_avg);
            out[idx + 0u] = qa ? icon_quant(r_avg) : 0u;
            out[idx + 1u] = qa ? icon_quant(g_avg) : 0u;
            out[idx + 2u] = qa ? icon_quant(b_avg) : 0u;
            out[idx + 3u] = qa;
            idx += 4u;
        }
    }
}

/* ---- Minimal Self-Contained PNG (Fixed-Huffman Deflate) & ICO Encoder ---- */

static void ic_put_u16_le(u8 *dst, u16 v) {
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8) & 0xFFu);
}

static void ic_put_u32_le(u8 *dst, u32 v) {
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8) & 0xFFu);
    dst[2] = (u8)((v >> 16) & 0xFFu);
    dst[3] = (u8)((v >> 24) & 0xFFu);
}

static void ic_put_u32_be(u8 *dst, u32 v) {
    dst[0] = (u8)((v >> 24) & 0xFFu);
    dst[1] = (u8)((v >> 16) & 0xFFu);
    dst[2] = (u8)((v >> 8) & 0xFFu);
    dst[3] = (u8)(v & 0xFFu);
}

static u16 ic_get_u16_le(const u8 *src) {
    return (u16)((u32)src[0] | ((u32)src[1] << 8));
}

static u32 ic_get_u32_le(const u8 *src) {
    return (u32)src[0] | ((u32)src[1] << 8) | ((u32)src[2] << 16) | ((u32)src[3] << 24);
}

static b32 ic_png_chunk_append(u8 *out, usize cap, usize *pos, const char *tag,
                               const u8 *data, usize len) {
    if (*pos + 12u + len > cap) return 0;
    ic_put_u32_be(out + *pos, (u32)len);
    *pos += 4u;
    usize tag_pos = *pos;
    out[*pos + 0u] = (u8)tag[0];
    out[*pos + 1u] = (u8)tag[1];
    out[*pos + 2u] = (u8)tag[2];
    out[*pos + 3u] = (u8)tag[3];
    *pos += 4u;
    if (len > 0u) {
        mem_copy(out + *pos, data, len);
        *pos += len;
    }
    ic_put_u32_be(out + *pos, base_crc32(out + tag_pos, 4u + len));
    *pos += 4u;
    return 1;
}

static b32 ic_encode_png_rgba(i32 w, i32 h, const u8 *rgba, u8 *out, usize cap, usize *out_len) {
    if (w <= 0 || h <= 0 || w * 4 > 4096) return 0;
    usize stride = (usize)w * 4u;
    usize raw_len = (usize)h * (stride + 1u);
    if (raw_len > (usize)ICON_RAW_CAP) return 0;
    u8 *raw = (u8 *)os_mem_alloc(raw_len);
    if (!raw) return 0;
    usize rp = 0u;
    for (i32 y = 0; y < h; ++y) {
        raw[rp++] = 0u;
        mem_copy(raw + rp, rgba + (usize)y * stride, stride);
        rp += stride;
    }
    isize zlen = 0;
    u8 *zlib = tool_zlib_encode_and_verify(raw, (isize)raw_len, &zlen);
    os_mem_free(raw);
    b32 ok = (zlib && zlen > 0) ? 1 : 0;
    static const u8 kPngSig[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    usize pos = 0u;
    if (ok && cap >= 8u) {
        mem_copy(out, kPngSig, 8u);
        pos = 8u;
    } else {
        ok = 0;
    }
    u8 ihdr[13];
    mem_zero(ihdr, sizeof(ihdr));
    ic_put_u32_be(ihdr, (u32)w);
    ic_put_u32_be(ihdr + 4u, (u32)h);
    ihdr[8] = 8u;
    ihdr[9] = 6u;
    if (ok && !ic_png_chunk_append(out, cap, &pos, "IHDR", ihdr, sizeof(ihdr))) ok = 0;
    if (ok && !ic_png_chunk_append(out, cap, &pos, "IDAT", zlib, (usize)zlen)) ok = 0;
    if (ok && !ic_png_chunk_append(out, cap, &pos, "IEND", 0, 0u)) ok = 0;
    os_mem_free(zlib);
    if (!ok) return 0;
    *out_len = pos;
    return 1;
}

static b32 ic_encode_dib(i32 w, i32 h, const u8 *rgba, u8 *out, usize cap, usize *out_len) {
    usize xor_len = (usize)w * (usize)h * 4u;
    usize and_stride = (((usize)w + 31u) / 32u) * 4u;
    usize and_len = and_stride * (usize)h;
    usize total = 40u + xor_len + and_len;
    if (total > cap) return 0;
    mem_zero(out, total);
    ic_put_u32_le(out + 0u, 40u);
    ic_put_u32_le(out + 4u, (u32)w);
    ic_put_u32_le(out + 8u, (u32)(h * 2));
    ic_put_u16_le(out + 12u, 1u);
    ic_put_u16_le(out + 14u, 32u);
    ic_put_u32_le(out + 16u, 0u);
    ic_put_u32_le(out + 20u, 0u);
    usize dst = 40u;
    for (i32 y = h - 1; y >= 0; --y) {
        usize row_off = (usize)y * (usize)w * 4u;
        for (i32 x = 0; x < w; ++x) {
            usize p = row_off + (usize)x * 4u;
            u8 a = rgba[p + 3u];
            out[dst++] = a ? rgba[p + 2u] : 0u;
            out[dst++] = a ? rgba[p + 1u] : 0u;
            out[dst++] = a ? rgba[p + 0u] : 0u;
            out[dst++] = a;
        }
    }
    usize and_off = 40u + xor_len;
    for (i32 y = 0; y < h; ++y) {
        i32 src_y = h - 1 - y;
        usize row_off = (usize)src_y * (usize)w * 4u;
        usize and_row = and_off + (usize)y * and_stride;
        for (i32 x = 0; x < w; ++x) {
            if (rgba[row_off + (usize)x * 4u + 3u] < 16u) {
                out[and_row + ((usize)x >> 3)] |= (u8)(0x80u >> ((usize)x & 7u));
            }
        }
    }
    *out_len = total;
    return 1;
}

static b32 ic_validate_ico(const u8 *ico, usize ico_len) {
    static const u8 kPngSig[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    usize hdr_end = (usize)ICON_HEADER_SIZE + (usize)ICON_ENTRY_SIZE * (usize)ICON_ENTRY_COUNT;
    if (!ico || ico_len < hdr_end) return 0;
    if (ic_get_u16_le(ico) != 0u || ic_get_u16_le(ico + 2u) != 1u ||
        ic_get_u16_le(ico + 4u) != (u16)ICON_ENTRY_COUNT) {
        return 0;
    }
    for (i32 i = 0; i < ICON_ENTRY_COUNT; ++i) {
        const u8 *ent = ico + ICON_HEADER_SIZE + i * ICON_ENTRY_SIZE;
        i32 sz = kIconSizes[i];
        u8 expect_dim = sz >= 256 ? 0u : (u8)sz;
        if (ent[0] != expect_dim || ent[1] != expect_dim) return 0;
        if (ic_get_u16_le(ent + 4u) != 1u || ic_get_u16_le(ent + 6u) != 32u) return 0;
        u32 plen = ic_get_u32_le(ent + 8u);
        u32 poff = ic_get_u32_le(ent + 12u);
        if ((usize)poff < hdr_end || (usize)plen == 0u || (usize)poff + (usize)plen > ico_len) {
            return 0;
        }
        const u8 *p = ico + poff;
        if (sz >= 48) {
            if (plen < 8u || !mem_eq(p, kPngSig, 8u)) return 0;
        } else {
            u32 xor_len = (u32)(sz * sz * 4);
            if (plen < 40u + xor_len) return 0;
            if (ic_get_u32_le(p + 0u) != 40u) return 0;
            if (ic_get_u32_le(p + 4u) != (u32)sz) return 0;
            if (ic_get_u32_le(p + 8u) != (u32)(sz * 2)) return 0;
            if (ic_get_u16_le(p + 12u) != 1u || ic_get_u16_le(p + 14u) != 32u) return 0;
            if (ic_get_u32_le(p + 16u) != 0u || ic_get_u32_le(p + 20u) != 0u) return 0;
        }
    }
    return 1;
}

static void ic_pack_argb_le(u8 *dst, i32 sz, const u8 *rgba) {
    i32 count = sz * sz;
    for (i32 i = 0; i < count; ++i) {
        usize p = (usize)i * 4u;
        u32 argb = ((u32)rgba[p + 3u] << 24) | ((u32)rgba[p + 0u] << 16) |
                   ((u32)rgba[p + 1u] << 8) | (u32)rgba[p + 2u];
        ic_put_u32_le(dst + p, argb);
    }
}

static b32 ic_build_all(u8 *ico, usize *ico_len,
                        u8 *png256, usize *png256_len,
                        char *hdr, isize *hdr_len) {
    IconPayload payloads[ICON_ENTRY_COUNT];
    mem_zero(payloads, sizeof(payloads));

    u8 *rgba = (u8 *)os_mem_alloc((usize)ICON_MAX_SIZE * (usize)ICON_MAX_SIZE * 4u);
    u8 *rgba16 = (u8 *)os_mem_alloc(16u * 16u * 4u);
    u8 *rgba32 = (u8 *)os_mem_alloc(32u * 32u * 4u);
    u8 *rgba48 = (u8 *)os_mem_alloc(48u * 48u * 4u);
    if (!rgba || !rgba16 || !rgba32 || !rgba48) {
        os_mem_free(rgba);
        os_mem_free(rgba16);
        os_mem_free(rgba32);
        os_mem_free(rgba48);
        return 0;
    }

    b32 ok = 1;
    for (i32 i = 0; i < ICON_ENTRY_COUNT && ok; ++i) {
        i32 sz = kIconSizes[i];
        icon_render_rgba(sz, rgba);
        if (sz == 16) mem_copy(rgba16, rgba, 16u * 16u * 4u);
        if (sz == 32) mem_copy(rgba32, rgba, 32u * 32u * 4u);
        if (sz == 48) mem_copy(rgba48, rgba, 48u * 48u * 4u);

        u8 *payload = (u8 *)os_mem_alloc((usize)ICON_MAX_PAYLOAD);
        if (!payload) {
            ok = 0;
            break;
        }
        usize plen = 0u;
        if (sz >= 48) {
            ok = ic_encode_png_rgba(sz, sz, rgba, payload, ICON_MAX_PAYLOAD, &plen);
            if (sz == 256 && ok && plen <= ICON_PNG_CAP) {
                mem_copy(png256, payload, plen);
                *png256_len = plen;
            }
        } else {
            ok = ic_encode_dib(sz, sz, rgba, payload, ICON_MAX_PAYLOAD, &plen);
        }
        payloads[i].data = payload;
        payloads[i].len = plen;
        payloads[i].size = sz;
    }

    if (ok) {
        usize pos = (usize)ICON_HEADER_SIZE + (usize)ICON_ENTRY_SIZE * (usize)ICON_ENTRY_COUNT;
        if (pos > ICON_ICO_CAP) ok = 0;
        for (i32 i = 0; i < ICON_ENTRY_COUNT && ok; ++i) {
            if (pos + payloads[i].len > ICON_ICO_CAP) ok = 0;
            else pos += payloads[i].len;
        }
        if (ok) {
            mem_zero(ico, pos);
            ic_put_u16_le(ico + 0u, 0u);
            ic_put_u16_le(ico + 2u, 1u);
            ic_put_u16_le(ico + 4u, (u16)ICON_ENTRY_COUNT);
            u32 offset = (u32)(ICON_HEADER_SIZE + ICON_ENTRY_SIZE * ICON_ENTRY_COUNT);
            for (i32 i = 0; i < ICON_ENTRY_COUNT; ++i) {
                u8 *ent = ico + ICON_HEADER_SIZE + i * ICON_ENTRY_SIZE;
                u8 dim = payloads[i].size >= 256 ? 0u : (u8)payloads[i].size;
                ent[0] = dim;
                ent[1] = dim;
                ent[2] = 0u;
                ent[3] = 0u;
                ic_put_u16_le(ent + 4u, 1u);
                ic_put_u16_le(ent + 6u, 32u);
                ic_put_u32_le(ent + 8u, (u32)payloads[i].len);
                ic_put_u32_le(ent + 12u, offset);
                mem_copy(ico + offset, payloads[i].data, payloads[i].len);
                offset += (u32)payloads[i].len;
            }
            *ico_len = pos;
        }
    }

    if (ok) {
        isize raw_bytes = (isize)((16u * 16u + 32u * 32u + 48u * 48u) * 4u);
        u8 *packed = (u8 *)os_mem_alloc((usize)raw_bytes);
        isize zlen = 0;
        u8 *zbuf = 0;
        if (packed) {
            ic_pack_argb_le(packed, 16, rgba16);
            ic_pack_argb_le(packed + 16u * 16u * 4u, 32, rgba32);
            ic_pack_argb_le(packed + (16u * 16u + 32u * 32u) * 4u, 48, rgba48);
            zbuf = tool_zlib_encode_and_verify(packed, raw_bytes, &zlen);
            os_mem_free(packed);
        }
        if (!zbuf || zlen <= 0) {
            ok = 0;
        } else {
            StrBuf sb = sb_from_buf(hdr, ICON_HDR_CAP);
            sb_cstr(&sb, "#pragma once\n\n");
            sb_cstr(&sb, "/* AUTO-GENERATED by tools/gen_icon.c — DO NOT EDIT BY HAND. */\n\n");
            sb_cstr(&sb, "#include \"base/base.h\"\n\n");
            sb_fmt(&sb, "enum {\n    NOTE_ICONS_ZLIB_LEN = %lld,\n    NOTE_ICONS_RAW_LEN  = %lld,\n};\n\n",
                   (i64)zlen, (i64)raw_bytes);
            tool_emit_u8_array(&sb, "kNoteIconsZlib", zbuf, zlen);
            *hdr_len = sb.len;
            if (sb.len <= 0 || sb.len >= ICON_HDR_CAP - 1) ok = 0;
            os_mem_free(zbuf);
        }
    }

    for (i32 i = 0; i < ICON_ENTRY_COUNT; ++i) os_mem_free(payloads[i].data);
    os_mem_free(rgba);
    os_mem_free(rgba16);
    os_mem_free(rgba32);
    os_mem_free(rgba48);
    return ok && *ico_len > 0u && *png256_len > 0u;
}

static b32 ic_write_or_check(const char *path, const void *data, isize len, b32 check_only) {
    if (!check_only) {
        if (!nob_write_file(path, data, len)) {
            nob_err("gen_icon: failed to write %s\n", path);
            return 0;
        }
        return 1;
    }
    isize have_len = 0;
    char *have = nob_read_file(path, &have_len);
    b32 ok = have && have_len == len && mem_eq(have, data, (usize)len);
    if (!ok) nob_err("gen_icon: asset differs: %s (run ./nob gen)\n", path);
    os_mem_free(have);
    return ok;
}

int main(int argc, char **argv) {
    char ico_path[ICON_PATH_CAP] = "assets/notedesk.ico";
    char png_path[ICON_PATH_CAP] = "assets/notedesk.png";
    char hdr_path[ICON_PATH_CAP] = "gen/icon_data.h";
    b32 check_only = 0;

    for (i32 i = 1; i < argc; ++i) {
        if (cstr_eq(argv[i], "--check")) {
            check_only = 1;
        } else if (cstr_eq(argv[i], "--ico") && i + 1 < argc) {
            cstr_copy_cstr(ico_path, (isize)sizeof(ico_path), argv[++i]);
        } else if (cstr_eq(argv[i], "--png") && i + 1 < argc) {
            cstr_copy_cstr(png_path, (isize)sizeof(png_path), argv[++i]);
        } else if (cstr_eq(argv[i], "--hdr") && i + 1 < argc) {
            cstr_copy_cstr(hdr_path, (isize)sizeof(hdr_path), argv[++i]);
        } else {
            nob_err("Usage: %s [--check] [--ico PATH] [--png PATH] [--hdr PATH]\n", argv[0]);
            return 2;
        }
    }

    u8 *ico = (u8 *)os_mem_alloc(ICON_ICO_CAP);
    u8 *png256 = (u8 *)os_mem_alloc(ICON_PNG_CAP);
    char *hdr = (char *)os_mem_alloc(ICON_HDR_CAP);
    if (!ico || !png256 || !hdr) {
        os_mem_free(ico);
        os_mem_free(png256);
        os_mem_free(hdr);
        nob_err("gen_icon: out of memory\n");
        return 1;
    }

    usize ico_len = 0u;
    usize png_len = 0u;
    isize hdr_len = 0;
    b32 ok = ic_build_all(ico, &ico_len, png256, &png_len, hdr, &hdr_len) &&
             ic_validate_ico(ico, ico_len);
    if (ok) {
        ok = ic_write_or_check(ico_path, ico, (isize)ico_len, check_only) &&
             ic_write_or_check(png_path, png256, (isize)png_len, check_only) &&
             ic_write_or_check(hdr_path, hdr, hdr_len, check_only);
    }

    if (ok && check_only) {
        nob_print("[ICON] OK: %s, %s, %s\n", ico_path, png_path, hdr_path);
    } else if (ok) {
        nob_print("[GEN] %s (%u B), %s (%u B), %s\n",
                  ico_path, (u32)ico_len, png_path, (u32)png_len, hdr_path);
    } else if (!check_only) {
        nob_err("gen_icon: generation failed\n");
    }

    os_mem_free(ico);
    os_mem_free(png256);
    os_mem_free(hdr);
    return ok ? 0 : 1;
}
