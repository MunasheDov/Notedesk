/*
 * Windows Hardened Image Decoders (WIC for JPEG/PNG/WebP + base/base_gif.h for GIF +
 * Pure-C Freestanding PNG Decode/Encode Fallback for WinXP/2000/98/95 without WIC).
 *
 * Pure C11 (-DCOBJMACROS), 100% CRT-free, zero app-domain types.
 */

#include "os_win32_internal.h"
#include "base/base_gif.h"
#include "base/base_inflate.h"

#include <objbase.h>
#include <wincodec.h>

/* ---- Local WIC GUID constants (avoids linking extra static GUID archives) ---- */

static const GUID kCLSID_WICImagingFactory = {
    0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a }
};
static const GUID kIID_IWICImagingFactory = {
    0xec5ec8a9, 0xc395, 0x4314, { 0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70 }
};
static const GUID kGUID_WICPixelFormat32bppBGRA = {
    0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f }
};
static const GUID kGUID_ContainerFormatPng = {
    0x1b7cfaf4, 0x713f, 0x473c, { 0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf }
};

enum {
    WIN_IMG_MIN_BYTES     = 8,
    WIN_GIF_MAGIC_LEN     = 4,
    WIN_PX_BYTES          = 4,
    WIN_PNG_SIG_LEN       = 8,
    WIN_PNG_CHUNK_HDR     = 8,
    WIN_PNG_CHUNK_CRC     = 4,
    WIN_PNG_CHUNK_OVER    = 12,
    WIN_PNG_IHDR_LEN      = 13,
    WIN_PNG_IHDR_H_OFF    = 4,
    WIN_PNG_IHDR_DEP_OFF  = 8,
    WIN_PNG_IHDR_CT_OFF   = 9,
    WIN_PNG_IHDR_CMP_OFF  = 10,
    WIN_PNG_IHDR_FLT_OFF  = 11,
    WIN_PNG_IHDR_INT_OFF  = 12,
    WIN_PNG_CT_GRAY       = 0,
    WIN_PNG_CT_RGB        = 2,
    WIN_PNG_CT_INDEXED    = 3,
    WIN_PNG_CT_GRAY_ALPHA = 4,
    WIN_PNG_CT_RGBA       = 6,
    WIN_PNG_DEPTH_1       = 1,
    WIN_PNG_DEPTH_2       = 2,
    WIN_PNG_DEPTH_4       = 4,
    WIN_PNG_DEPTH_8       = 8,
    WIN_PNG_DEPTH_16      = 16,
    WIN_PNG_FLT_NONE      = 0,
    WIN_PNG_FLT_SUB       = 1,
    WIN_PNG_FLT_UP        = 2,
    WIN_PNG_FLT_AVG       = 3,
    WIN_PNG_FLT_PAETH     = 4,
    WIN_PNG_PAL_MAX       = 256,
    WIN_PNG_RGB_CH        = 3,
    WIN_PNG_RGBA_CH       = 4,
    WIN_PNG_SH8           = 8,
    WIN_PNG_SH16          = 16,
    WIN_PNG_SH24          = 24,
    WIN_PNG_BYTE3         = 3,
    WIN_PNG_TRNS_RGB_LEN  = 6,
    WIN_PNG_TRNS_RGB_B    = 4,
    WIN_PNG_ADAM7_PASSES  = 7,
    WIN_PNG_ZLIB_HDR      = 2,
    WIN_PNG_ZLIB_ADLER    = 4,
    WIN_PNG_STORED_HDR    = 5,
    WIN_PNG_STORED_MAX    = 65535,
    WIN_PNG_ZLIB_CMF      = 0x78u,
    WIN_PNG_ZLIB_FLG      = 0x01u,
    WIN_PNG_ADLER_MOD     = 65521u,
    WIN_PNG_U16_MASK      = 0xFFFFu,
};

static const u64 kWinWicU32Max = 0xFFFFFFFFu;
static const u32 kWinPngRgbMask = 0x00FFFFFFu;
static const u8  kWinPngSig[WIN_PNG_SIG_LEN] = {
    0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au,
};

/* ============================================================================
 * Pure-C Freestanding PNG Decoder & Encoder Fallback (WinXP/2000/98/95)
 * ============================================================================ */

static u32 win_png_be32(const u8 *p) {
    return ((u32)p[0] << WIN_PNG_SH24) | ((u32)p[1] << WIN_PNG_SH16) |
           ((u32)p[2] << WIN_PNG_SH8)  | (u32)p[WIN_PNG_BYTE3];
}

static void win_png_put_be32(u8 *p, u32 v) {
    p[0] = (u8)((v >> WIN_PNG_SH24) & BYTE_MASK);
    p[1] = (u8)((v >> WIN_PNG_SH16) & BYTE_MASK);
    p[2] = (u8)((v >> WIN_PNG_SH8)  & BYTE_MASK);
    p[WIN_PNG_BYTE3] = (u8)(v & BYTE_MASK);
}

static u8 win_png_paeth(u8 a, u8 b, u8 c) {
    i32 p = (i32)a + (i32)b - (i32)c;
    i32 pa = p - (i32)a;
    i32 pb = p - (i32)b;
    i32 pc = p - (i32)c;
    if (pa < 0) pa = -pa;
    if (pb < 0) pb = -pb;
    if (pc < 0) pc = -pc;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

static b32 win_png_unfilter(u8 *raw, i32 h, usize row_bytes, usize bpp) {
    usize stride = 1u + row_bytes;
    for (i32 y = 0; y < h; ++y) {
        u8 *line = raw + (usize)y * stride;
        u8 flt = line[0];
        u8 *cur = line + 1;
        const u8 *prev = (y > 0) ? (raw + (usize)(y - 1) * stride + 1) : 0;
        if (flt == WIN_PNG_FLT_NONE) {
            continue;
        } else if (flt == WIN_PNG_FLT_SUB) {
            for (usize i = bpp; i < row_bytes; ++i) {
                cur[i] = (u8)(cur[i] + cur[i - bpp]);
            }
        } else if (flt == WIN_PNG_FLT_UP) {
            if (prev) {
                for (usize i = 0; i < row_bytes; ++i) {
                    cur[i] = (u8)(cur[i] + prev[i]);
                }
            }
        } else if (flt == WIN_PNG_FLT_AVG) {
            for (usize i = 0; i < row_bytes; ++i) {
                u32 a = (i >= bpp) ? (u32)cur[i - bpp] : 0u;
                u32 b = prev ? (u32)prev[i] : 0u;
                cur[i] = (u8)((u32)cur[i] + ((a + b) >> 1));
            }
        } else if (flt == WIN_PNG_FLT_PAETH) {
            for (usize i = 0; i < row_bytes; ++i) {
                u8 a = (i >= bpp) ? cur[i - bpp] : 0u;
                u8 b = prev ? prev[i] : 0u;
                u8 c = (prev && i >= bpp) ? prev[i - bpp] : 0u;
                cur[i] = (u8)(cur[i] + win_png_paeth(a, b, c));
            }
        } else {
            return 0;
        }
    }
    return 1;
}

typedef struct {
    u32  pal[WIN_PNG_PAL_MAX];
    i32  pal_len;
    b32  has_trns;
    u16  trns_r;
    u16  trns_g;
    u16  trns_b;
    i32  depth;
    i32  ct;
} WinPngMeta;

static u8 win_png_sample_subbyte(const u8 *row, i32 x, i32 depth) {
    i32 ppb = WIN_PNG_DEPTH_8 / depth;
    u8 byte = row[x / ppb];
    i32 shift = (ppb - 1 - (x % ppb)) * depth;
    u32 mask = (1u << (u32)depth) - 1u;
    return (u8)((byte >> (u32)shift) & mask);
}

static u32 win_png_decode_pixel(const WinPngMeta *m, const u8 *row, i32 x) {
    u8 r = 0;
    u8 g = 0;
    u8 b = 0;
    u8 a = RGBA_MAX;
    if (m->ct == WIN_PNG_CT_INDEXED) {
        u8 idx = (m->depth == WIN_PNG_DEPTH_8) ? row[x] : win_png_sample_subbyte(row, x, m->depth);
        return ((i32)idx < m->pal_len) ? m->pal[idx] : (u32)((u32)RGBA_MAX << WIN_PNG_SH24);
    } else if (m->ct == WIN_PNG_CT_GRAY) {
        u16 v16 = 0;
        if (m->depth == WIN_PNG_DEPTH_16) {
            v16 = (u16)(((u32)row[x * 2] << WIN_PNG_SH8) | (u32)row[x * 2 + 1]);
            r = row[x * 2];
        } else if (m->depth == WIN_PNG_DEPTH_8) {
            v16 = row[x];
            r = row[x];
        } else {
            u32 maxv = (1u << (u32)m->depth) - 1u;
            u32 sv = win_png_sample_subbyte(row, x, m->depth);
            v16 = (u16)sv;
            r = (u8)((sv * (u32)RGBA_MAX) / maxv);
        }
        g = r;
        b = r;
        if (m->has_trns && v16 == m->trns_r) a = 0;
    } else if (m->ct == WIN_PNG_CT_GRAY_ALPHA) {
        if (m->depth == WIN_PNG_DEPTH_16) {
            r = row[x * WIN_PNG_RGBA_CH];
            a = row[x * WIN_PNG_RGBA_CH + 2];
        } else {
            r = row[x * 2];
            a = row[x * 2 + 1];
        }
        g = r;
        b = r;
    } else if (m->ct == WIN_PNG_CT_RGB) {
        if (m->depth == WIN_PNG_DEPTH_16) {
            const u8 *p = row + (usize)x * WIN_PNG_TRNS_RGB_LEN;
            u16 rv = (u16)(((u32)p[0] << WIN_PNG_SH8) | (u32)p[1]);
            u16 gv = (u16)(((u32)p[2] << WIN_PNG_SH8) | (u32)p[WIN_PNG_BYTE3]);
            u16 bv = (u16)(((u32)p[WIN_PNG_TRNS_RGB_B] << WIN_PNG_SH8) | (u32)p[WIN_PNG_STORED_HDR]);
            r = p[0];
            g = p[2];
            b = p[WIN_PNG_TRNS_RGB_B];
            if (m->has_trns && rv == m->trns_r && gv == m->trns_g && bv == m->trns_b) a = 0;
        } else {
            const u8 *p = row + (usize)x * WIN_PNG_RGB_CH;
            r = p[0];
            g = p[1];
            b = p[2];
            if (m->has_trns && (u16)r == m->trns_r && (u16)g == m->trns_g && (u16)b == m->trns_b) a = 0;
        }
    } else if (m->ct == WIN_PNG_CT_RGBA) {
        if (m->depth == WIN_PNG_DEPTH_16) {
            const u8 *p = row + (usize)x * WIN_PNG_SIG_LEN;
            r = p[0];
            g = p[2];
            b = p[WIN_PNG_TRNS_RGB_B];
            a = p[WIN_PNG_TRNS_RGB_LEN];
        } else {
            const u8 *p = row + (usize)x * WIN_PNG_RGBA_CH;
            r = p[0];
            g = p[1];
            b = p[2];
            a = p[WIN_PNG_BYTE3];
        }
    }
    return ((u32)a << WIN_PNG_SH24) | ((u32)r << WIN_PNG_SH16) | ((u32)g << WIN_PNG_SH8) | (u32)b;
}

static i32 win_png_channels(i32 ct) {
    if (ct == WIN_PNG_CT_GRAY) return 1;
    if (ct == WIN_PNG_CT_RGB) return WIN_PNG_RGB_CH;
    if (ct == WIN_PNG_CT_INDEXED) return 1;
    if (ct == WIN_PNG_CT_GRAY_ALPHA) return 2;
    if (ct == WIN_PNG_CT_RGBA) return WIN_PNG_RGBA_CH;
    return 0;
}

static b32 win_png_valid_depth(i32 ct, i32 d) {
    if (ct == WIN_PNG_CT_GRAY) {
        return d == WIN_PNG_DEPTH_1 || d == WIN_PNG_DEPTH_2 || d == WIN_PNG_DEPTH_4 ||
               d == WIN_PNG_DEPTH_8 || d == WIN_PNG_DEPTH_16;
    }
    if (ct == WIN_PNG_CT_INDEXED) {
        return d == WIN_PNG_DEPTH_1 || d == WIN_PNG_DEPTH_2 || d == WIN_PNG_DEPTH_4 || d == WIN_PNG_DEPTH_8;
    }
    return d == WIN_PNG_DEPTH_8 || d == WIN_PNG_DEPTH_16;
}

static b32 decode_png_pure(const u8 *data, isize len, OS_DecodedImage *out) {
    if (!data || len < WIN_PNG_SIG_LEN + WIN_PNG_CHUNK_OVER + WIN_PNG_IHDR_LEN) return 0;
    if (!mem_eq(data, kWinPngSig, WIN_PNG_SIG_LEN)) return 0;

    i32 w = 0;
    i32 h = 0;
    i32 interlace = 0;
    b32 got_ihdr = 0;
    WinPngMeta meta;
    mem_zero(&meta, sizeof(meta));
    for (i32 i = 0; i < WIN_PNG_PAL_MAX; ++i) {
        meta.pal[i] = (u32)((u32)RGBA_MAX << WIN_PNG_SH24);
    }

    u8 *idat = (u8 *)os_mem_alloc((usize)len);
    if (!idat) return 0;
    isize idat_len = 0;

    isize pos = WIN_PNG_SIG_LEN;
    b32 bad = 0;
    while (pos + WIN_PNG_CHUNK_OVER <= len) {
        u32 clen = win_png_be32(data + pos);
        const u8 *tag = data + pos + WIN_PNG_CHUNK_CRC;
        if ((u64)clen > (u64)(len - pos - WIN_PNG_CHUNK_OVER)) {
            bad = 1;
            break;
        }
        const u8 *cdata = data + pos + WIN_PNG_CHUNK_HDR;
        pos += (isize)WIN_PNG_CHUNK_OVER + (isize)clen;

        if (mem_eq(tag, "IHDR", WIN_PNG_CHUNK_CRC)) {
            if (got_ihdr || clen != WIN_PNG_IHDR_LEN) {
                bad = 1;
                break;
            }
            w = (i32)win_png_be32(cdata);
            h = (i32)win_png_be32(cdata + WIN_PNG_IHDR_H_OFF);
            meta.depth = (i32)cdata[WIN_PNG_IHDR_DEP_OFF];
            meta.ct = (i32)cdata[WIN_PNG_IHDR_CT_OFF];
            i32 comp = (i32)cdata[WIN_PNG_IHDR_CMP_OFF];
            i32 filt = (i32)cdata[WIN_PNG_IHDR_FLT_OFF];
            interlace = (i32)cdata[WIN_PNG_IHDR_INT_OFF];
            if (!base_img_src_dims_valid(w, h) || comp != 0 || filt != 0 ||
                (interlace != 0 && interlace != 1) ||
                win_png_channels(meta.ct) == 0 || !win_png_valid_depth(meta.ct, meta.depth)) {
                bad = 1;
                break;
            }
            got_ihdr = 1;
        } else if (mem_eq(tag, "PLTE", WIN_PNG_CHUNK_CRC)) {
            if (clen % (u32)WIN_PNG_RGB_CH != 0u) {
                bad = 1;
                break;
            }
            i32 n = (i32)(clen / (u32)WIN_PNG_RGB_CH);
            if (n > WIN_PNG_PAL_MAX) n = WIN_PNG_PAL_MAX;
            for (i32 i = 0; i < n; ++i) {
                u32 a = (meta.pal[i] >> WIN_PNG_SH24) & BYTE_MASK;
                u32 r = cdata[i * WIN_PNG_RGB_CH];
                u32 g = cdata[i * WIN_PNG_RGB_CH + 1];
                u32 b = cdata[i * WIN_PNG_RGB_CH + 2];
                meta.pal[i] = (a << WIN_PNG_SH24) | (r << WIN_PNG_SH16) | (g << WIN_PNG_SH8) | b;
            }
            meta.pal_len = n;
        } else if (mem_eq(tag, "tRNS", WIN_PNG_CHUNK_CRC)) {
            if (meta.ct == WIN_PNG_CT_INDEXED) {
                i32 n = (i32)clen;
                if (n > WIN_PNG_PAL_MAX) n = WIN_PNG_PAL_MAX;
                for (i32 i = 0; i < n; ++i) {
                    meta.pal[i] = (meta.pal[i] & kWinPngRgbMask) | ((u32)cdata[i] << WIN_PNG_SH24);
                }
            } else if (meta.ct == WIN_PNG_CT_GRAY && clen >= 2u) {
                meta.trns_r = (u16)(((u32)cdata[0] << WIN_PNG_SH8) | (u32)cdata[1]);
                meta.has_trns = 1;
            } else if (meta.ct == WIN_PNG_CT_RGB && clen >= (u32)WIN_PNG_TRNS_RGB_LEN) {
                meta.trns_r = (u16)(((u32)cdata[0] << WIN_PNG_SH8) | (u32)cdata[1]);
                meta.trns_g = (u16)(((u32)cdata[2] << WIN_PNG_SH8) | (u32)cdata[WIN_PNG_BYTE3]);
                meta.trns_b = (u16)(((u32)cdata[WIN_PNG_TRNS_RGB_B] << WIN_PNG_SH8) |
                                    (u32)cdata[WIN_PNG_STORED_HDR]);
                meta.has_trns = 1;
            }
        } else if (mem_eq(tag, "IDAT", WIN_PNG_CHUNK_CRC)) {
            if (clen > 0u) {
                mem_copy(idat + idat_len, cdata, (usize)clen);
                idat_len += (isize)clen;
            }
        } else if (mem_eq(tag, "IEND", WIN_PNG_CHUNK_CRC)) {
            break;
        }
    }

    if (bad || !got_ihdr || idat_len <= 0 || !base_img_dims_valid(w, h)) {
        os_mem_free(idat);
        return 0;
    }

    static const i32 kA7X0[WIN_PNG_ADAM7_PASSES] = { 0, 4, 0, 2, 0, 1, 0 };
    static const i32 kA7Y0[WIN_PNG_ADAM7_PASSES] = { 0, 0, 4, 0, 2, 0, 1 };
    static const i32 kA7DX[WIN_PNG_ADAM7_PASSES] = { 8, 8, 4, 4, 2, 2, 1 };
    static const i32 kA7DY[WIN_PNG_ADAM7_PASSES] = { 8, 8, 8, 4, 4, 2, 2 };

    i32 ch = win_png_channels(meta.ct);
    usize bits_per_px = (usize)ch * (usize)meta.depth;
    usize bpp = (bits_per_px + (usize)(WIN_PNG_DEPTH_8 - 1)) / (usize)WIN_PNG_DEPTH_8;
    u64 expected_raw = 0u;
    if (interlace == 0) {
        usize row_bytes = ((usize)w * bits_per_px + (usize)(WIN_PNG_DEPTH_8 - 1)) / (usize)WIN_PNG_DEPTH_8;
        expected_raw = (u64)h * (u64)(1u + row_bytes);
    } else {
        for (i32 p = 0; p < WIN_PNG_ADAM7_PASSES; ++p) {
            if (w <= kA7X0[p] || h <= kA7Y0[p]) continue;
            i32 pw = (w - kA7X0[p] + kA7DX[p] - 1) / kA7DX[p];
            i32 ph = (h - kA7Y0[p] + kA7DY[p] - 1) / kA7DY[p];
            usize row_bytes = ((usize)pw * bits_per_px + (usize)(WIN_PNG_DEPTH_8 - 1)) / (usize)WIN_PNG_DEPTH_8;
            expected_raw += (u64)ph * (u64)(1u + row_bytes);
        }
    }
    if (expected_raw == 0u || expected_raw > kWinWicU32Max) {
        os_mem_free(idat);
        return 0;
    }

    u8 *raw = (u8 *)os_mem_alloc((usize)expected_raw);
    if (!raw) {
        os_mem_free(idat);
        return 0;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    isize dec_len = zlib_decompress(idat, idat_len, raw, (isize)expected_raw, sc.arena);
    scratch_end(sc);
    os_mem_free(idat);
    if (dec_len != (isize)expected_raw) {
        os_mem_free(raw);
        return 0;
    }

    u64 px_bytes = (u64)w * (u64)h * (u64)WIN_PX_BYTES;
    if (px_bytes > kWinWicU32Max) {
        os_mem_free(raw);
        return 0;
    }
    u32 *pixels = (u32 *)os_mem_alloc((usize)px_bytes);
    if (!pixels) {
        os_mem_free(raw);
        return 0;
    }

    b32 ok = 1;
    if (interlace == 0) {
        usize row_bytes = ((usize)w * bits_per_px + (usize)(WIN_PNG_DEPTH_8 - 1)) / (usize)WIN_PNG_DEPTH_8;
        if (!win_png_unfilter(raw, h, row_bytes, bpp)) {
            ok = 0;
        } else {
            usize stride = 1u + row_bytes;
            for (i32 y = 0; y < h; ++y) {
                const u8 *row = raw + (usize)y * stride + 1;
                u32 *dst = pixels + (usize)y * (usize)w;
                for (i32 x = 0; x < w; ++x) {
                    dst[x] = win_png_decode_pixel(&meta, row, x);
                }
            }
        }
    } else {
        usize off = 0;
        for (i32 p = 0; p < WIN_PNG_ADAM7_PASSES && ok; ++p) {
            if (w <= kA7X0[p] || h <= kA7Y0[p]) continue;
            i32 pw = (w - kA7X0[p] + kA7DX[p] - 1) / kA7DX[p];
            i32 ph = (h - kA7Y0[p] + kA7DY[p] - 1) / kA7DY[p];
            usize row_bytes = ((usize)pw * bits_per_px + (usize)(WIN_PNG_DEPTH_8 - 1)) / (usize)WIN_PNG_DEPTH_8;
            if (!win_png_unfilter(raw + off, ph, row_bytes, bpp)) {
                ok = 0;
                break;
            }
            usize stride = 1u + row_bytes;
            for (i32 py = 0; py < ph; ++py) {
                const u8 *row = raw + off + (usize)py * stride + 1;
                i32 dy = kA7Y0[p] + py * kA7DY[p];
                u32 *dst = pixels + (usize)dy * (usize)w;
                for (i32 px = 0; px < pw; ++px) {
                    dst[kA7X0[p] + px * kA7DX[p]] = win_png_decode_pixel(&meta, row, px);
                }
            }
            off += (usize)ph * stride;
        }
    }

    os_mem_free(raw);
    if (!ok) {
        os_mem_free(pixels);
        return 0;
    }
    out->pixels = pixels;
    out->delays_ms = 0;
    out->frame_count = 1;
    out->w = w;
    out->h = h;
    return 1;
}

static usize win_png_emit_chunk(u8 *dst, const char tag[WIN_PNG_CHUNK_CRC], const u8 *data, usize len) {
    win_png_put_be32(dst, (u32)len);
    mem_copy(dst + WIN_PNG_CHUNK_CRC, tag, WIN_PNG_CHUNK_CRC);
    if (len > 0 && data) {
        mem_copy(dst + WIN_PNG_CHUNK_HDR, data, len);
    }
    u32 crc = base_crc32(dst + WIN_PNG_CHUNK_CRC, (usize)WIN_PNG_CHUNK_CRC + len);
    win_png_put_be32(dst + WIN_PNG_CHUNK_HDR + len, crc);
    return (usize)WIN_PNG_CHUNK_OVER + len;
}

static b32 encode_png_pure(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    usize row_bytes = 1u + (usize)w * (usize)WIN_PNG_RGBA_CH;
    usize raw_len = row_bytes * (usize)h;
    usize n_blk = (raw_len + (usize)WIN_PNG_STORED_MAX - 1u) / (usize)WIN_PNG_STORED_MAX;
    if (n_blk == 0u) n_blk = 1u;
    usize zlen = (usize)WIN_PNG_ZLIB_HDR + raw_len + n_blk * (usize)WIN_PNG_STORED_HDR + (usize)WIN_PNG_ZLIB_ADLER;
    usize total = (usize)WIN_PNG_SIG_LEN + ((usize)WIN_PNG_CHUNK_OVER + (usize)WIN_PNG_IHDR_LEN) +
                  ((usize)WIN_PNG_CHUNK_OVER + zlen) + (usize)WIN_PNG_CHUNK_OVER;

    u8 *out = (u8 *)os_mem_alloc(total);
    u8 *zbuf = (u8 *)os_mem_alloc(zlen);
    u8 *raw = (u8 *)os_mem_alloc(raw_len);
    if (!out || !zbuf || !raw) {
        os_mem_free(raw);
        os_mem_free(zbuf);
        os_mem_free(out);
        return 0;
    }

    u8 *rp = raw;
    for (i32 y = 0; y < h; ++y) {
        *rp++ = 0u;
        const u32 *src = pixels + (usize)y * (usize)w;
        for (i32 x = 0; x < w; ++x) {
            u32 p = src[x];
            rp[0] = (u8)((p >> WIN_PNG_SH16) & BYTE_MASK);
            rp[1] = (u8)((p >> WIN_PNG_SH8)  & BYTE_MASK);
            rp[2] = (u8)(p & BYTE_MASK);
            rp[WIN_PNG_BYTE3] = (u8)((p >> WIN_PNG_SH24) & BYTE_MASK);
            rp += WIN_PNG_RGBA_CH;
        }
    }

    u32 adler = inf_adler32(raw, (isize)raw_len);
    usize zp = 0u;
    zbuf[zp++] = (u8)WIN_PNG_ZLIB_CMF;
    zbuf[zp++] = (u8)WIN_PNG_ZLIB_FLG;
    usize off = 0u;
    while (off < raw_len) {
        usize rem = raw_len - off;
        usize blk = rem > (usize)WIN_PNG_STORED_MAX ? (usize)WIN_PNG_STORED_MAX : rem;
        u16 l16 = (u16)blk;
        u16 nl16 = (u16)(~l16 & WIN_PNG_U16_MASK);
        zbuf[zp++] = (off + blk >= raw_len) ? 1u : 0u;
        zbuf[zp++] = (u8)(l16 & BYTE_MASK);
        zbuf[zp++] = (u8)((l16 >> WIN_PNG_SH8) & BYTE_MASK);
        zbuf[zp++] = (u8)(nl16 & BYTE_MASK);
        zbuf[zp++] = (u8)((nl16 >> WIN_PNG_SH8) & BYTE_MASK);
        mem_copy(zbuf + zp, raw + off, blk);
        zp += blk;
        off += blk;
    }
    win_png_put_be32(zbuf + zp, adler);
    zp += (usize)WIN_PNG_ZLIB_ADLER;

    usize pos = 0u;
    mem_copy(out, kWinPngSig, WIN_PNG_SIG_LEN);
    pos += WIN_PNG_SIG_LEN;
    u8 ihdr[WIN_PNG_IHDR_LEN];
    mem_zero(ihdr, sizeof(ihdr));
    win_png_put_be32(ihdr, (u32)w);
    win_png_put_be32(ihdr + WIN_PNG_IHDR_H_OFF, (u32)h);
    ihdr[WIN_PNG_IHDR_DEP_OFF] = (u8)WIN_PNG_DEPTH_8;
    ihdr[WIN_PNG_IHDR_CT_OFF] = (u8)WIN_PNG_CT_RGBA;
    pos += win_png_emit_chunk(out + pos, "IHDR", ihdr, WIN_PNG_IHDR_LEN);
    pos += win_png_emit_chunk(out + pos, "IDAT", zbuf, zp);
    pos += win_png_emit_chunk(out + pos, "IEND", 0, 0u);

    os_mem_free(raw);
    os_mem_free(zbuf);
    *out_data = out;
    *out_len = (isize)pos;
    return 1;
}

/* ============================================================================
 * Hardened WIC Image Decoder & PNG Encoder
 * ============================================================================ */

static HRESULT win32_create_wic_factory(IWICImagingFactory **out_fac, b32 *out_did_com_init) {
    *out_fac = 0;
    *out_did_com_init = 0;
    HRESULT hr = CoCreateInstance(&kCLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER,
                                  &kIID_IWICImagingFactory, (void **)out_fac);
    if (hr == CO_E_NOTINITIALIZED) {
        if (SUCCEEDED(win32_co_init(COINIT_MULTITHREADED))) {
            *out_did_com_init = 1;
            hr = CoCreateInstance(&kCLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER,
                                  &kIID_IWICImagingFactory, (void **)out_fac);
        }
    }
    return hr;
}

static b32 win32_wic_init_scaler(IWICImagingFactory *fac, IWICBitmapSource *src,
                                 UINT dst_w, UINT dst_h, IWICBitmapScaler **out_scaler) {
    *out_scaler = 0;
    IWICBitmapScaler *sc = 0;
    if (FAILED(IWICImagingFactory_CreateBitmapScaler(fac, &sc)) || !sc) return 0;
    HRESULT hr = IWICBitmapScaler_Initialize(sc, src, dst_w, dst_h, WICBitmapInterpolationModeFant);
    if (FAILED(hr)) {
        hr = IWICBitmapScaler_Initialize(sc, src, dst_w, dst_h, WICBitmapInterpolationModeLinear);
    }
    if (FAILED(hr)) {
        IWICBitmapScaler_Release(sc);
        return 0;
    }
    *out_scaler = sc;
    return 1;
}

static b32 win32_wic_init_bgra_conv(IWICImagingFactory *fac, IWICBitmapSource *src,
                                    IWICFormatConverter **out_conv) {
    *out_conv = 0;
    IWICFormatConverter *cv = 0;
    if (FAILED(IWICImagingFactory_CreateFormatConverter(fac, &cv)) || !cv) return 0;
    if (FAILED(IWICFormatConverter_Initialize(cv, src, &kGUID_WICPixelFormat32bppBGRA,
                                              WICBitmapDitherTypeNone, 0, 0.0,
                                              WICBitmapPaletteTypeCustom))) {
        IWICFormatConverter_Release(cv);
        return 0;
    }
    *out_conv = cv;
    return 1;
}

static b32 decode_wic(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!data || len < WIN_IMG_MIN_BYTES) return 0;
    IWICImagingFactory *fac = 0;
    b32 did_com = 0;
    if (FAILED(win32_create_wic_factory(&fac, &did_com)) || !fac) {
        if (did_com) CoUninitialize();
        return 0;
    }

    b32 ok = 0;
    IWICStream *stream = 0;
    IWICBitmapDecoder *dec = 0;
    IWICBitmapFrameDecode *frame = 0;
    IWICFormatConverter *conv = 0;
    IWICBitmapScaler *scaler = 0;

    if (SUCCEEDED(IWICImagingFactory_CreateStream(fac, &stream)) && stream &&
        SUCCEEDED(IWICStream_InitializeFromMemory(stream, (BYTE *)data, (DWORD)len)) &&
        SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(fac, (IStream *)stream, 0,
                                                             WICDecodeMetadataCacheOnDemand, &dec)) &&
        dec &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frame)) && frame) {
        UINT w = 0;
        UINT h = 0;
        if (SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame, &w, &h)) && base_img_src_dims_valid((i32)w, (i32)h)) {
            i32 dst_w = 0;
            i32 dst_h = 0;
            base_img_fit_size((i32)w, (i32)h, max_w, max_h, &dst_w, &dst_h);
            u64 stride64 = (u64)dst_w * (u64)WIN_PX_BYTES;
            u64 bytes64 = stride64 * (u64)dst_h;
            if (base_img_dims_valid(dst_w, dst_h) && stride64 <= kWinWicU32Max && bytes64 <= kWinWicU32Max) {
                IWICBitmapSource *src = 0;
                if (dst_w < (i32)w || dst_h < (i32)h) {
                    if (win32_wic_init_scaler(fac, (IWICBitmapSource *)frame, (UINT)dst_w, (UINT)dst_h, &scaler) &&
                        win32_wic_init_bgra_conv(fac, (IWICBitmapSource *)scaler, &conv)) {
                        src = (IWICBitmapSource *)conv;
                    } else {
                        if (conv) {
                            IWICFormatConverter_Release(conv);
                            conv = 0;
                        }
                        if (scaler) {
                            IWICBitmapScaler_Release(scaler);
                            scaler = 0;
                        }
                        if (win32_wic_init_bgra_conv(fac, (IWICBitmapSource *)frame, &conv) &&
                            win32_wic_init_scaler(fac, (IWICBitmapSource *)conv, (UINT)dst_w, (UINT)dst_h, &scaler)) {
                            src = (IWICBitmapSource *)scaler;
                        }
                    }
                } else if (win32_wic_init_bgra_conv(fac, (IWICBitmapSource *)frame, &conv)) {
                    src = (IWICBitmapSource *)conv;
                }

                if (src) {
                    u32 *pixels = (u32 *)os_mem_alloc((usize)bytes64);
                    if (pixels) {
                        if (SUCCEEDED(IWICBitmapSource_CopyPixels(src, 0, (UINT)stride64,
                                                                  (UINT)bytes64, (BYTE *)pixels))) {
                            out->pixels = pixels;
                            out->delays_ms = 0;
                            out->frame_count = 1;
                            out->w = dst_w;
                            out->h = dst_h;
                            ok = 1;
                        } else {
                            os_mem_free(pixels);
                        }
                    }
                }
            }
        }
    }

    if (scaler) IWICBitmapScaler_Release(scaler);
    if (conv) IWICFormatConverter_Release(conv);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (dec) IWICBitmapDecoder_Release(dec);
    if (stream) IWICStream_Release(stream);
    IWICImagingFactory_Release(fac);
    if (did_com) CoUninitialize();
    return ok;
}

b32 os_decode_image(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!data || len < WIN_IMG_MIN_BYTES) return 0;
    b32 ok = 0;
    if (mem_eq(data, "GIF8", WIN_GIF_MAGIC_LEN)) {
        ok = base_decode_gif(data, len, max_w, max_h, out);
    } else {
        ok = decode_wic(data, len, max_w, max_h, out);
        if (!ok && len >= WIN_PNG_SIG_LEN && mem_eq(data, kWinPngSig, WIN_PNG_SIG_LEN)) {
            ok = decode_png_pure(data, len, out);
        }
    }
    if (ok) base_downscale_image_if_needed(out, max_w, max_h);
    return ok;
}

void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    os_mem_free(img->pixels);
    os_mem_free(img->delays_ms);
    mem_zero(img, sizeof(*img));
}

b32 os_encode_png(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!pixels || !base_img_dims_valid(w, h) || !out_data || !out_len) return 0;

    IWICImagingFactory *fac = 0;
    b32 did_com = 0;
    if (FAILED(win32_create_wic_factory(&fac, &did_com)) || !fac) {
        if (did_com) CoUninitialize();
        return encode_png_pure(pixels, w, h, out_data, out_len);
    }

    b32 ok = 0;
    IStream *mem_stream = 0;
    IWICBitmapEncoder *enc = 0;
    IWICBitmapFrameEncode *frame = 0;

    if (SUCCEEDED(CreateStreamOnHGlobal(0, TRUE, &mem_stream)) && mem_stream &&
        SUCCEEDED(IWICImagingFactory_CreateEncoder(fac, &kGUID_ContainerFormatPng, 0, &enc)) && enc &&
        SUCCEEDED(IWICBitmapEncoder_Initialize(enc, mem_stream, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(enc, &frame, 0)) && frame &&
        SUCCEEDED(IWICBitmapFrameEncode_Initialize(frame, 0)) &&
        SUCCEEDED(IWICBitmapFrameEncode_SetSize(frame, (UINT)w, (UINT)h))) {
        WICPixelFormatGUID pf = kGUID_WICPixelFormat32bppBGRA;
        if (SUCCEEDED(IWICBitmapFrameEncode_SetPixelFormat(frame, &pf)) &&
            SUCCEEDED(IWICBitmapFrameEncode_WritePixels(frame, (UINT)h, (UINT)w * WIN_PX_BYTES,
                                                        (UINT)w * (UINT)h * WIN_PX_BYTES, (BYTE *)pixels)) &&
            SUCCEEDED(IWICBitmapFrameEncode_Commit(frame)) &&
            SUCCEEDED(IWICBitmapEncoder_Commit(enc))) {
            HGLOBAL hg = 0;
            STATSTG st = {0};
            if (SUCCEEDED(GetHGlobalFromStream(mem_stream, &hg)) && hg &&
                SUCCEEDED(IStream_Stat(mem_stream, &st, STATFLAG_NONAME)) && st.cbSize.QuadPart > 0) {
                isize sz = (isize)st.cbSize.QuadPart;
                void *src = GlobalLock(hg);
                if (src) {
                    u8 *copy = (u8 *)os_mem_alloc((usize)sz);
                    if (copy) {
                        mem_copy(copy, src, (usize)sz);
                        *out_data = copy;
                        *out_len = sz;
                        ok = 1;
                    }
                    GlobalUnlock(hg);
                }
            }
        }
    }

    if (frame) IWICBitmapFrameEncode_Release(frame);
    if (enc) IWICBitmapEncoder_Release(enc);
    if (mem_stream) IStream_Release(mem_stream);
    IWICImagingFactory_Release(fac);
    if (did_com) CoUninitialize();
    if (!ok) return encode_png_pure(pixels, w, h, out_data, out_len);
    return ok;
}
