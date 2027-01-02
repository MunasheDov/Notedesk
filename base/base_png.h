#pragma once

/*
 * Freestanding Pure-C11 PNG Encoder (Stored DEFLATE) & RFC 2083 PNG Decoder
 * (Zero Libc, Zero external zlib).
 * - Streaming stored-DEFLATE RGB/RGBA encoder (in-flight Adler-32 + in-place CRC-32).
 * - Full RFC 2083 decoder (gray/RGB/indexed/gray+alpha/RGBA, 1/2/4/8/16-bit, tRNS, Adam7).
 */

#include "base/base_os.h"
#include "base/base_gif.h"
#include "base/base_inflate.h"

enum {
    PNG_SIG_BYTES         = 8,
    PNG_IHDR_DATA_LEN     = 13,
    PNG_TAG_LEN           = 4,
    PNG_LEN_BYTES         = 4,
    PNG_CHUNK_HDR_BYTES   = 8,
    PNG_CHUNK_OVERHEAD    = 12,
    PNG_ZLIB_HDR_BYTES    = 2,
    PNG_ZLIB_ADLER_LEN    = 4,
    PNG_STORED_BLK_HDR    = 5,
    PNG_STORED_BLK_MAX    = 65535,
    PNG_RGB_CHANNELS      = 3,
    PNG_RGBA_CHANNELS     = 4,
    PNG_BIT_DEPTH_1       = 1,
    PNG_BIT_DEPTH_2       = 2,
    PNG_BIT_DEPTH_4       = 4,
    PNG_BIT_DEPTH_8       = 8,
    PNG_BIT_DEPTH_16      = 16,
    PNG_COLOR_TYPE_GRAY   = 0,
    PNG_COLOR_TYPE_RGB    = 2,
    PNG_COLOR_TYPE_INDEX  = 3,
    PNG_COLOR_TYPE_GA     = 4,
    PNG_COLOR_TYPE_RGBA   = 6,
    PNG_FLT_NONE          = 0,
    PNG_FLT_SUB           = 1,
    PNG_FLT_UP            = 2,
    PNG_FLT_AVG           = 3,
    PNG_FLT_PAETH         = 4,
    PNG_PAL_MAX           = 256,
    PNG_TRNS_RGB_LEN      = 6,
    PNG_TRNS_RGB_B_OFF    = 4,
    PNG_ADAM7_PASSES      = 7,
    PNG_ZLIB_CMF          = 0x78u,
    PNG_ZLIB_FLG          = 0x01u,
    PNG_ADLER_MOD         = 65521u,
    PNG_SHIFT_24          = 24,
    PNG_SHIFT_16          = 16,
    PNG_SHIFT_8           = 8,
    PNG_U16_MASK          = 0xFFFFu,
    PNG_RGB_MASK          = 0x00FFFFFFu,
    PNG_BE_BYTE3          = 3,
    PNG_IHDR_H_OFF        = 4,
    PNG_IHDR_DEPTH_OFF    = 8,
    PNG_IHDR_COLOR_OFF    = 9,
    PNG_IHDR_COMP_OFF     = 10,
    PNG_IHDR_FILT_OFF     = 11,
    PNG_IHDR_INTER_OFF    = 12,
};

static inline const u8 *base_png_sig(void) {
    static const u8 kSig[PNG_SIG_BYTES] = {
        0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au,
    };
    return kSig;
}

static inline u32 png_get_be32(const u8 *p) {
    return ((u32)p[0] << PNG_SHIFT_24) | ((u32)p[1] << PNG_SHIFT_16) |
           ((u32)p[2] << PNG_SHIFT_8)  | (u32)p[PNG_BE_BYTE3];
}

static inline void png_put_be32(u8 *dst, u32 v) {
    dst[0] = (u8)((v >> PNG_SHIFT_24) & BYTE_MASK);
    dst[1] = (u8)((v >> PNG_SHIFT_16) & BYTE_MASK);
    dst[2] = (u8)((v >> PNG_SHIFT_8)  & BYTE_MASK);
    dst[PNG_BE_BYTE3] = (u8)(v & BYTE_MASK);
}

static inline void png_adler_step(u32 *a1, u32 *a2, u32 b) {
    *a1 += b;
    if (*a1 >= PNG_ADLER_MOD) *a1 -= PNG_ADLER_MOD;
    *a2 += *a1;
    if (*a2 >= PNG_ADLER_MOD) *a2 -= PNG_ADLER_MOD;
}

static inline u32 png_crc32_update(u32 crc, const u8 *data, usize len) {
    return base_crc32_update(crc, data, len);
}

static inline usize png_write_chunk(u8 *dst, const char tag[PNG_TAG_LEN], const u8 *data, usize data_len) {
    png_put_be32(dst, (u32)data_len);
    for (i32 i = 0; i < PNG_TAG_LEN; ++i) {
        dst[PNG_LEN_BYTES + i] = (u8)tag[i];
    }
    if (data_len > 0 && data) {
        mem_copy(dst + PNG_CHUNK_HDR_BYTES, data, data_len);
    }
    u32 crc = base_crc32(dst + PNG_LEN_BYTES, (usize)PNG_TAG_LEN + data_len);
    png_put_be32(dst + PNG_CHUNK_HDR_BYTES + data_len, crc);
    return (usize)PNG_CHUNK_OVERHEAD + data_len;
}

/* ---- Streaming Stored-DEFLATE PNG Encoder ---- */

typedef struct {
    u8    *out;
    usize  pos;
    usize  raw_rem;
    usize  blk_rem;
    u32    a1;
    u32    a2;
} BasePngStoredStream;

static inline void png_stored_emit_byte(BasePngStoredStream *st, u8 b) {
    if (st->blk_rem == 0u) {
        usize blk = st->raw_rem > (usize)PNG_STORED_BLK_MAX ? (usize)PNG_STORED_BLK_MAX : st->raw_rem;
        u16 len16 = (u16)blk;
        u16 nlen16 = (u16)(~len16 & PNG_U16_MASK);
        st->out[st->pos++] = (blk >= st->raw_rem) ? 1u : 0u;
        st->out[st->pos++] = (u8)(len16 & BYTE_MASK);
        st->out[st->pos++] = (u8)((len16 >> PNG_SHIFT_8) & BYTE_MASK);
        st->out[st->pos++] = (u8)(nlen16 & BYTE_MASK);
        st->out[st->pos++] = (u8)((nlen16 >> PNG_SHIFT_8) & BYTE_MASK);
        st->blk_rem = blk;
    }
    st->out[st->pos++] = b;
    st->blk_rem--;
    st->raw_rem--;
    png_adler_step(&st->a1, &st->a2, b);
}

static inline usize png_encode_stored_size(i32 w, i32 h, b32 include_alpha) {
    if (w <= 0 || h <= 0) return 0u;
    usize ch = include_alpha ? (usize)PNG_RGBA_CHANNELS : (usize)PNG_RGB_CHANNELS;
    usize row_bytes = 1u + (usize)w * ch;
    usize raw_len = row_bytes * (usize)h;
    usize n_blocks = (raw_len + (usize)PNG_STORED_BLK_MAX - 1u) / (usize)PNG_STORED_BLK_MAX;
    if (n_blocks == 0u) n_blocks = 1u;
    usize zlib_len = (usize)PNG_ZLIB_HDR_BYTES + raw_len + n_blocks * (usize)PNG_STORED_BLK_HDR +
                     (usize)PNG_ZLIB_ADLER_LEN;
    return (usize)PNG_SIG_BYTES +
           ((usize)PNG_CHUNK_OVERHEAD + (usize)PNG_IHDR_DATA_LEN) +
           ((usize)PNG_CHUNK_OVERHEAD + zlib_len) +
           (usize)PNG_CHUNK_OVERHEAD;
}

static inline b32 png_encode_stored_buf(u8 *out, usize out_cap, const u32 *pixels,
                                        i32 stride, i32 x0, i32 y0, i32 w, i32 h,
                                        b32 include_alpha, usize *out_len) {
    if (!out || !pixels || stride <= 0 || x0 < 0 || y0 < 0 || w <= 0 || h <= 0 || x0 + w > stride) {
        return 0;
    }
    usize total = png_encode_stored_size(w, h, include_alpha);
    if (total == 0u || out_cap < total) return 0;

    usize ch = include_alpha ? (usize)PNG_RGBA_CHANNELS : (usize)PNG_RGB_CHANNELS;
    usize raw_len = (1u + (usize)w * ch) * (usize)h;
    usize n_blocks = (raw_len + (usize)PNG_STORED_BLK_MAX - 1u) / (usize)PNG_STORED_BLK_MAX;
    if (n_blocks == 0u) n_blocks = 1u;
    usize zlib_len = (usize)PNG_ZLIB_HDR_BYTES + raw_len + n_blocks * (usize)PNG_STORED_BLK_HDR +
                     (usize)PNG_ZLIB_ADLER_LEN;

    usize pos = 0u;
    mem_copy(out, base_png_sig(), (usize)PNG_SIG_BYTES);
    pos += (usize)PNG_SIG_BYTES;

    u8 ihdr[PNG_IHDR_DATA_LEN];
    mem_zero(ihdr, sizeof(ihdr));
    png_put_be32(ihdr, (u32)w);
    png_put_be32(ihdr + PNG_IHDR_H_OFF, (u32)h);
    ihdr[PNG_IHDR_DEPTH_OFF] = (u8)PNG_BIT_DEPTH_8;
    ihdr[PNG_IHDR_COLOR_OFF] = (u8)(include_alpha ? PNG_COLOR_TYPE_RGBA : PNG_COLOR_TYPE_RGB);
    pos += png_write_chunk(out + pos, "IHDR", ihdr, (usize)PNG_IHDR_DATA_LEN);

    png_put_be32(out + pos, (u32)zlib_len);
    usize idat_tag_pos = pos + (usize)PNG_LEN_BYTES;
    mem_copy(out + idat_tag_pos, "IDAT", (usize)PNG_TAG_LEN);
    pos += (usize)PNG_CHUNK_HDR_BYTES;

    out[pos++] = (u8)PNG_ZLIB_CMF;
    out[pos++] = (u8)PNG_ZLIB_FLG;
    BasePngStoredStream st = { out, pos, raw_len, 0u, 1u, 0u };
    for (i32 y = 0; y < h; ++y) {
        png_stored_emit_byte(&st, 0u);
        const u32 *src = pixels + (usize)(y0 + y) * (usize)stride + (usize)x0;
        for (i32 x = 0; x < w; ++x) {
            u32 p = src[x];
            png_stored_emit_byte(&st, (u8)((p >> PNG_SHIFT_16) & BYTE_MASK));
            png_stored_emit_byte(&st, (u8)((p >> PNG_SHIFT_8)  & BYTE_MASK));
            png_stored_emit_byte(&st, (u8)(p & BYTE_MASK));
            if (include_alpha) {
                png_stored_emit_byte(&st, (u8)((p >> PNG_SHIFT_24) & BYTE_MASK));
            }
        }
    }
    pos = st.pos;
    png_put_be32(out + pos, (st.a2 << PNG_SHIFT_16) | st.a1);
    pos += (usize)PNG_ZLIB_ADLER_LEN;

    u32 crc = base_crc32(out + idat_tag_pos, (usize)PNG_TAG_LEN + zlib_len);
    png_put_be32(out + pos, crc);
    pos += (usize)PNG_LEN_BYTES;
    pos += png_write_chunk(out + pos, "IEND", 0, 0u);

    if (out_len) *out_len = pos;
    return 1;
}

static inline b32 png_encode_stored_alloc(const u32 *pixels, i32 w, i32 h, b32 include_alpha,
                                          u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!pixels || w <= 0 || h <= 0 || !out_data || !out_len) return 0;
    usize total = png_encode_stored_size(w, h, include_alpha);
    if (total == 0u) return 0;
    u8 *out = (u8 *)os_mem_alloc(total);
    if (!out) return 0;
    usize written = 0u;
    if (!png_encode_stored_buf(out, total, pixels, w, 0, 0, w, h, include_alpha, &written)) {
        os_mem_free(out);
        return 0;
    }
    *out_data = out;
    *out_len = (isize)written;
    return 1;
}

static inline b32 png_write_xrgb_file(const char *path, const u32 *pixels, i32 w, i32 h) {
    if (!path || !path[0] || !pixels || w <= 0 || h <= 0) return 0;
    u8 *out = 0;
    isize len = 0;
    if (!png_encode_stored_alloc(pixels, w, h, 0, &out, &len)) return 0;
    b32 ok = os_fs_write_file_atomic(path, out, len);
    os_mem_free(out);
    return ok;
}

/* ---- Pure-C RFC 2083 PNG Decoder ---- */

typedef struct {
    u32 pal[PNG_PAL_MAX];
    i32 pal_len;
    b32 has_trns;
    u16 trns_r;
    u16 trns_g;
    u16 trns_b;
    i32 depth;
    i32 ct;
} BasePngMeta;

static inline u8 base_png_paeth(u8 a, u8 b, u8 c) {
    i32 p = (i32)a + (i32)b - (i32)c;
    i32 pa = i32_abs(p - (i32)a);
    i32 pb = i32_abs(p - (i32)b);
    i32 pc = i32_abs(p - (i32)c);
    if (pa <= pb && pa <= pc) return a;
    return (pb <= pc) ? b : c;
}

static inline b32 base_png_unfilter(u8 *raw, i32 h, usize row_bytes, usize bpp) {
    usize stride = 1u + row_bytes;
    for (i32 y = 0; y < h; ++y) {
        u8 *line = raw + (usize)y * stride;
        u8 flt = line[0];
        u8 *cur = line + 1;
        const u8 *prev = (y > 0) ? (raw + (usize)(y - 1) * stride + 1) : 0;
        if (flt == PNG_FLT_NONE) {
            continue;
        } else if (flt == PNG_FLT_SUB) {
            for (usize i = bpp; i < row_bytes; ++i) {
                cur[i] = (u8)(cur[i] + cur[i - bpp]);
            }
        } else if (flt == PNG_FLT_UP) {
            if (prev) {
                for (usize i = 0; i < row_bytes; ++i) {
                    cur[i] = (u8)(cur[i] + prev[i]);
                }
            }
        } else if (flt == PNG_FLT_AVG) {
            for (usize i = 0; i < row_bytes; ++i) {
                u32 a = (i >= bpp) ? (u32)cur[i - bpp] : 0u;
                u32 b = prev ? (u32)prev[i] : 0u;
                cur[i] = (u8)((u32)cur[i] + ((a + b) >> 1));
            }
        } else if (flt == PNG_FLT_PAETH) {
            for (usize i = 0; i < row_bytes; ++i) {
                u8 a = (i >= bpp) ? cur[i - bpp] : 0u;
                u8 b = prev ? prev[i] : 0u;
                u8 c = (prev && i >= bpp) ? prev[i - bpp] : 0u;
                cur[i] = (u8)(cur[i] + base_png_paeth(a, b, c));
            }
        } else {
            return 0;
        }
    }
    return 1;
}

static inline u8 base_png_sample_subbyte(const u8 *row, i32 x, i32 depth) {
    i32 ppb = PNG_BIT_DEPTH_8 / depth;
    u8 byte = row[x / ppb];
    i32 shift = (ppb - 1 - (x % ppb)) * depth;
    u32 mask = (1u << (u32)depth) - 1u;
    return (u8)((byte >> (u32)shift) & mask);
}

static inline u32 base_png_decode_pixel(const BasePngMeta *m, const u8 *row, i32 x) {
    u8 r = 0;
    u8 g = 0;
    u8 b = 0;
    u8 a = RGBA_MAX;
    if (m->ct == PNG_COLOR_TYPE_INDEX) {
        u8 idx = (m->depth == PNG_BIT_DEPTH_8) ? row[x] : base_png_sample_subbyte(row, x, m->depth);
        return ((i32)idx < m->pal_len) ? m->pal[idx] : (u32)((u32)RGBA_MAX << PNG_SHIFT_24);
    } else if (m->ct == PNG_COLOR_TYPE_GRAY) {
        u16 v16 = 0;
        if (m->depth == PNG_BIT_DEPTH_16) {
            v16 = (u16)(((u32)row[x * 2] << PNG_SHIFT_8) | (u32)row[x * 2 + 1]);
            r = row[x * 2];
        } else if (m->depth == PNG_BIT_DEPTH_8) {
            v16 = row[x];
            r = row[x];
        } else {
            u32 maxv = (1u << (u32)m->depth) - 1u;
            u32 sv = base_png_sample_subbyte(row, x, m->depth);
            v16 = (u16)sv;
            r = (u8)((sv * (u32)RGBA_MAX) / maxv);
        }
        g = r;
        b = r;
        if (m->has_trns && v16 == m->trns_r) a = 0;
    } else if (m->ct == PNG_COLOR_TYPE_GA) {
        if (m->depth == PNG_BIT_DEPTH_16) {
            r = row[x * PNG_RGBA_CHANNELS];
            a = row[x * PNG_RGBA_CHANNELS + 2];
        } else {
            r = row[x * 2];
            a = row[x * 2 + 1];
        }
        g = r;
        b = r;
    } else if (m->ct == PNG_COLOR_TYPE_RGB) {
        if (m->depth == PNG_BIT_DEPTH_16) {
            const u8 *p = row + (usize)x * PNG_TRNS_RGB_LEN;
            u16 rv = (u16)(((u32)p[0] << PNG_SHIFT_8) | (u32)p[1]);
            u16 gv = (u16)(((u32)p[2] << PNG_SHIFT_8) | (u32)p[PNG_BE_BYTE3]);
            u16 bv = (u16)(((u32)p[PNG_TRNS_RGB_B_OFF] << PNG_SHIFT_8) | (u32)p[PNG_STORED_BLK_HDR]);
            r = p[0];
            g = p[2];
            b = p[PNG_TRNS_RGB_B_OFF];
            if (m->has_trns && rv == m->trns_r && gv == m->trns_g && bv == m->trns_b) a = 0;
        } else {
            const u8 *p = row + (usize)x * PNG_RGB_CHANNELS;
            r = p[0];
            g = p[1];
            b = p[2];
            if (m->has_trns && (u16)r == m->trns_r && (u16)g == m->trns_g && (u16)b == m->trns_b) a = 0;
        }
    } else if (m->ct == PNG_COLOR_TYPE_RGBA) {
        if (m->depth == PNG_BIT_DEPTH_16) {
            const u8 *p = row + (usize)x * PNG_CHUNK_HDR_BYTES;
            r = p[0];
            g = p[2];
            b = p[PNG_TRNS_RGB_B_OFF];
            a = p[PNG_TRNS_RGB_LEN];
        } else {
            const u8 *p = row + (usize)x * PNG_RGBA_CHANNELS;
            r = p[0];
            g = p[1];
            b = p[2];
            a = p[PNG_BE_BYTE3];
        }
    }
    return ((u32)a << PNG_SHIFT_24) | ((u32)r << PNG_SHIFT_16) | ((u32)g << PNG_SHIFT_8) | (u32)b;
}

static inline i32 base_png_channels(i32 ct) {
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_INDEX) return 1;
    if (ct == PNG_COLOR_TYPE_GA) return 2;
    if (ct == PNG_COLOR_TYPE_RGB) return PNG_RGB_CHANNELS;
    if (ct == PNG_COLOR_TYPE_RGBA) return PNG_RGBA_CHANNELS;
    return 0;
}

static inline b32 base_png_valid_depth(i32 ct, i32 d) {
    if (ct == PNG_COLOR_TYPE_GRAY) {
        return d == PNG_BIT_DEPTH_1 || d == PNG_BIT_DEPTH_2 || d == PNG_BIT_DEPTH_4 ||
               d == PNG_BIT_DEPTH_8 || d == PNG_BIT_DEPTH_16;
    }
    if (ct == PNG_COLOR_TYPE_INDEX) {
        return d == PNG_BIT_DEPTH_1 || d == PNG_BIT_DEPTH_2 || d == PNG_BIT_DEPTH_4 || d == PNG_BIT_DEPTH_8;
    }
    return d == PNG_BIT_DEPTH_8 || d == PNG_BIT_DEPTH_16;
}

static inline b32 base_decode_png(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    static const u64 kU32Max = 0xFFFFFFFFu;
    if (!out || !data || len < PNG_SIG_BYTES + PNG_CHUNK_OVERHEAD + PNG_IHDR_DATA_LEN) return 0;
    if (!mem_eq(data, base_png_sig(), PNG_SIG_BYTES)) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    BasePngMeta *meta = arena_push(sc.arena, BasePngMeta, 1);
    if (!meta) {
        scratch_end(sc);
        return 0;
    }
    for (i32 i = 0; i < PNG_PAL_MAX; ++i) {
        meta->pal[i] = (u32)((u32)RGBA_MAX << PNG_SHIFT_24);
    }

    u8 *idat = (u8 *)os_mem_alloc((usize)len);
    if (!idat) {
        scratch_end(sc);
        return 0;
    }

    i32 w = 0;
    i32 h = 0;
    i32 interlace = 0;
    b32 got_ihdr = 0;
    isize idat_len = 0;
    isize pos = PNG_SIG_BYTES;
    b32 bad = 0;
    while (pos + PNG_CHUNK_OVERHEAD <= len) {
        u32 clen = png_get_be32(data + pos);
        const u8 *tag = data + pos + PNG_LEN_BYTES;
        if ((u64)clen > (u64)(len - pos - PNG_CHUNK_OVERHEAD)) {
            bad = 1;
            break;
        }
        const u8 *cdata = data + pos + PNG_CHUNK_HDR_BYTES;
        pos += (isize)PNG_CHUNK_OVERHEAD + (isize)clen;

        if (mem_eq(tag, "IHDR", PNG_TAG_LEN)) {
            if (got_ihdr || clen != (u32)PNG_IHDR_DATA_LEN) {
                bad = 1;
                break;
            }
            w = (i32)png_get_be32(cdata);
            h = (i32)png_get_be32(cdata + PNG_IHDR_H_OFF);
            meta->depth = (i32)cdata[PNG_IHDR_DEPTH_OFF];
            meta->ct = (i32)cdata[PNG_IHDR_COLOR_OFF];
            i32 comp = (i32)cdata[PNG_IHDR_COMP_OFF];
            i32 filt = (i32)cdata[PNG_IHDR_FILT_OFF];
            interlace = (i32)cdata[PNG_IHDR_INTER_OFF];
            if (!base_img_src_dims_valid(w, h) || comp != 0 || filt != 0 ||
                (interlace != 0 && interlace != 1) ||
                base_png_channels(meta->ct) == 0 || !base_png_valid_depth(meta->ct, meta->depth)) {
                bad = 1;
                break;
            }
            got_ihdr = 1;
        } else if (mem_eq(tag, "PLTE", PNG_TAG_LEN)) {
            if (clen % (u32)PNG_RGB_CHANNELS != 0u) {
                bad = 1;
                break;
            }
            i32 n = i32_min((i32)(clen / (u32)PNG_RGB_CHANNELS), PNG_PAL_MAX);
            for (i32 i = 0; i < n; ++i) {
                u32 a = (meta->pal[i] >> PNG_SHIFT_24) & BYTE_MASK;
                u32 r = cdata[i * PNG_RGB_CHANNELS];
                u32 g = cdata[i * PNG_RGB_CHANNELS + 1];
                u32 b = cdata[i * PNG_RGB_CHANNELS + 2];
                meta->pal[i] = (a << PNG_SHIFT_24) | (r << PNG_SHIFT_16) | (g << PNG_SHIFT_8) | b;
            }
            meta->pal_len = n;
        } else if (mem_eq(tag, "tRNS", PNG_TAG_LEN)) {
            if (meta->ct == PNG_COLOR_TYPE_INDEX) {
                i32 n = i32_min((i32)clen, PNG_PAL_MAX);
                for (i32 i = 0; i < n; ++i) {
                    meta->pal[i] = (meta->pal[i] & (u32)PNG_RGB_MASK) | ((u32)cdata[i] << PNG_SHIFT_24);
                }
            } else if (meta->ct == PNG_COLOR_TYPE_GRAY && clen >= 2u) {
                meta->trns_r = (u16)(((u32)cdata[0] << PNG_SHIFT_8) | (u32)cdata[1]);
                meta->has_trns = 1;
            } else if (meta->ct == PNG_COLOR_TYPE_RGB && clen >= (u32)PNG_TRNS_RGB_LEN) {
                meta->trns_r = (u16)(((u32)cdata[0] << PNG_SHIFT_8) | (u32)cdata[1]);
                meta->trns_g = (u16)(((u32)cdata[2] << PNG_SHIFT_8) | (u32)cdata[PNG_BE_BYTE3]);
                meta->trns_b = (u16)(((u32)cdata[PNG_TRNS_RGB_B_OFF] << PNG_SHIFT_8) |
                                     (u32)cdata[PNG_STORED_BLK_HDR]);
                meta->has_trns = 1;
            }
        } else if (mem_eq(tag, "IDAT", PNG_TAG_LEN)) {
            if (clen > 0u) {
                mem_copy(idat + idat_len, cdata, (usize)clen);
                idat_len += (isize)clen;
            }
        } else if (mem_eq(tag, "IEND", PNG_TAG_LEN)) {
            break;
        }
    }

    if (bad || !got_ihdr || idat_len <= 0 || !base_img_dims_valid(w, h)) {
        os_mem_free(idat);
        scratch_end(sc);
        return 0;
    }

    static const i32 kA7X0[PNG_ADAM7_PASSES] = { 0, 4, 0, 2, 0, 1, 0 };
    static const i32 kA7Y0[PNG_ADAM7_PASSES] = { 0, 0, 4, 0, 2, 0, 1 };
    static const i32 kA7DX[PNG_ADAM7_PASSES] = { 8, 8, 4, 4, 2, 2, 1 };
    static const i32 kA7DY[PNG_ADAM7_PASSES] = { 8, 8, 8, 4, 4, 2, 2 };

    usize bits_per_px = (usize)base_png_channels(meta->ct) * (usize)meta->depth;
    usize bpp = (bits_per_px + (usize)(PNG_BIT_DEPTH_8 - 1)) / (usize)PNG_BIT_DEPTH_8;
    u64 expected_raw = 0u;
    if (interlace == 0) {
        usize row_bytes = ((usize)w * bits_per_px + (usize)(PNG_BIT_DEPTH_8 - 1)) / (usize)PNG_BIT_DEPTH_8;
        expected_raw = (u64)h * (u64)(1u + row_bytes);
    } else {
        for (i32 p = 0; p < PNG_ADAM7_PASSES; ++p) {
            if (w <= kA7X0[p] || h <= kA7Y0[p]) continue;
            i32 pw = (w - kA7X0[p] + kA7DX[p] - 1) / kA7DX[p];
            i32 ph = (h - kA7Y0[p] + kA7DY[p] - 1) / kA7DY[p];
            usize row_bytes = ((usize)pw * bits_per_px + (usize)(PNG_BIT_DEPTH_8 - 1)) / (usize)PNG_BIT_DEPTH_8;
            expected_raw += (u64)ph * (u64)(1u + row_bytes);
        }
    }
    if (expected_raw == 0u || expected_raw > kU32Max) {
        os_mem_free(idat);
        scratch_end(sc);
        return 0;
    }

    u8 *raw = (u8 *)os_mem_alloc((usize)expected_raw);
    if (!raw) {
        os_mem_free(idat);
        scratch_end(sc);
        return 0;
    }
    isize dec_len = zlib_decompress(idat, idat_len, raw, (isize)expected_raw, sc.arena);
    os_mem_free(idat);
    if (dec_len != (isize)expected_raw) {
        os_mem_free(raw);
        scratch_end(sc);
        return 0;
    }

    u64 px_bytes = (u64)w * (u64)h * (u64)PNG_RGBA_CHANNELS;
    if (px_bytes > kU32Max) {
        os_mem_free(raw);
        scratch_end(sc);
        return 0;
    }
    u32 *pixels = (u32 *)os_mem_alloc((usize)px_bytes);
    if (!pixels) {
        os_mem_free(raw);
        scratch_end(sc);
        return 0;
    }

    b32 ok = 1;
    if (interlace == 0) {
        usize row_bytes = ((usize)w * bits_per_px + (usize)(PNG_BIT_DEPTH_8 - 1)) / (usize)PNG_BIT_DEPTH_8;
        if (!base_png_unfilter(raw, h, row_bytes, bpp)) {
            ok = 0;
        } else {
            usize stride = 1u + row_bytes;
            for (i32 y = 0; y < h; ++y) {
                const u8 *row = raw + (usize)y * stride + 1;
                u32 *dst = pixels + (usize)y * (usize)w;
                for (i32 x = 0; x < w; ++x) {
                    dst[x] = base_png_decode_pixel(meta, row, x);
                }
            }
        }
    } else {
        usize off = 0u;
        for (i32 p = 0; p < PNG_ADAM7_PASSES && ok; ++p) {
            if (w <= kA7X0[p] || h <= kA7Y0[p]) continue;
            i32 pw = (w - kA7X0[p] + kA7DX[p] - 1) / kA7DX[p];
            i32 ph = (h - kA7Y0[p] + kA7DY[p] - 1) / kA7DY[p];
            usize row_bytes = ((usize)pw * bits_per_px + (usize)(PNG_BIT_DEPTH_8 - 1)) / (usize)PNG_BIT_DEPTH_8;
            if (!base_png_unfilter(raw + off, ph, row_bytes, bpp)) {
                ok = 0;
                break;
            }
            usize stride = 1u + row_bytes;
            for (i32 py = 0; py < ph; ++py) {
                const u8 *row = raw + off + (usize)py * stride + 1;
                i32 dy = kA7Y0[p] + py * kA7DY[p];
                u32 *dst = pixels + (usize)dy * (usize)w;
                for (i32 px = 0; px < pw; ++px) {
                    dst[kA7X0[p] + px * kA7DX[p]] = base_png_decode_pixel(meta, row, px);
                }
            }
            off += (usize)ph * stride;
        }
    }

    os_mem_free(raw);
    scratch_end(sc);
    if (!ok) {
        os_mem_free(pixels);
        return 0;
    }
    out->pixels = pixels;
    out->delays_ms = 0;
    out->frame_count = 1;
    out->w = w;
    out->h = h;
    base_downscale_image_if_needed(out, max_w, max_h);
    return 1;
}
