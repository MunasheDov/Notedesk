#pragma once

/*
 * Freestanding Pure-C11 Uncompressed 24-bit RGB PNG Encoder (Zero Libc, Zero zlib).
 * Emits valid RFC 2083 PNG files using stored DEFLATE blocks (RFC 1951) + CRC-32 + Adler-32.
 * Ideal for headless UI verification snapshots and G-buffer debug maps.
 */

#include "base/base_os.h"

enum {
    PNG_SIG_BYTES       = 8,
    PNG_IHDR_DATA_LEN   = 13,
    PNG_TAG_LEN         = 4,
    PNG_LEN_BYTES       = 4,
    PNG_CHUNK_OVERHEAD  = 12,
    PNG_ZLIB_HDR_BYTES  = 2,
    PNG_ZLIB_ADLER_LEN  = 4,
    PNG_STORED_BLK_HDR  = 5,
    PNG_STORED_BLK_MAX  = 65535,
    PNG_RGB_CHANNELS    = 3,
    PNG_BIT_DEPTH_8     = 8,
    PNG_COLOR_TYPE_RGB  = 2,
    PNG_ZLIB_CMF        = 0x78u,
    PNG_ZLIB_FLG        = 0x01u,
    PNG_CRC_POLY        = 0xEDB88320u,
    PNG_CRC_INIT        = 0xFFFFFFFFu,
    PNG_ADLER_MOD       = 65521u,
    PNG_SHIFT_24        = 24,
    PNG_SHIFT_16        = 16,
    PNG_SHIFT_8         = 8,
    PNG_CRC_BITS        = 8,
    PNG_U16_MASK        = 0xFFFFu,
    PNG_BE_BYTE3        = 3,
    PNG_IHDR_H_OFF      = 4,
    PNG_IHDR_DEPTH_OFF  = 8,
    PNG_IHDR_COLOR_OFF  = 9,
    PNG_IHDR_COMP_OFF   = 10,
    PNG_IHDR_FILT_OFF   = 11,
    PNG_IHDR_INTER_OFF  = 12,
};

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
    for (usize i = 0; i < len; ++i) {
        crc ^= (u32)data[i];
        for (i32 b = 0; b < PNG_CRC_BITS; ++b) {
            u32 mask = (u32)(-(i32)(crc & 1u));
            crc = (crc >> 1) ^ (PNG_CRC_POLY & mask);
        }
    }
    return crc;
}

static inline usize png_write_chunk(u8 *dst, const char tag[PNG_TAG_LEN], const u8 *data, usize data_len) {
    png_put_be32(dst, (u32)data_len);
    for (i32 i = 0; i < PNG_TAG_LEN; ++i) {
        dst[PNG_LEN_BYTES + i] = (u8)tag[i];
    }
    if (data_len > 0 && data) {
        mem_copy(dst + PNG_SIG_BYTES, data, data_len);
    }
    u32 crc = png_crc32_update(PNG_CRC_INIT, dst + PNG_LEN_BYTES, (usize)PNG_TAG_LEN + data_len) ^ PNG_CRC_INIT;
    png_put_be32(dst + PNG_SIG_BYTES + data_len, crc);
    return (usize)PNG_CHUNK_OVERHEAD + data_len;
}

static inline b32 png_write_xrgb_file(const char *path, const u32 *pixels, i32 w, i32 h) {
    if (!path || !path[0] || !pixels || w <= 0 || h <= 0) return 0;

    usize row_bytes = 1u + (usize)w * (usize)PNG_RGB_CHANNELS;
    usize raw_len = row_bytes * (usize)h;
    usize n_blocks = (raw_len + (usize)PNG_STORED_BLK_MAX - 1u) / (usize)PNG_STORED_BLK_MAX;
    if (n_blocks == 0u) n_blocks = 1u;
    usize zlib_len = (usize)PNG_ZLIB_HDR_BYTES + raw_len + n_blocks * (usize)PNG_STORED_BLK_HDR +
                     (usize)PNG_ZLIB_ADLER_LEN;

    usize total_cap = (usize)PNG_SIG_BYTES +
                      ((usize)PNG_CHUNK_OVERHEAD + (usize)PNG_IHDR_DATA_LEN) +
                      ((usize)PNG_CHUNK_OVERHEAD + zlib_len) +
                      (usize)PNG_CHUNK_OVERHEAD;

    u8 *out = (u8 *)os_mem_alloc(total_cap);
    u8 *zbuf = (u8 *)os_mem_alloc(zlib_len);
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
            u8 r = (u8)((p >> PNG_SHIFT_16) & BYTE_MASK);
            u8 g = (u8)((p >> PNG_SHIFT_8)  & BYTE_MASK);
            u8 b = (u8)(p & BYTE_MASK);
            rp[0] = r;
            rp[1] = g;
            rp[2] = b;
            rp += PNG_RGB_CHANNELS;
            png_adler_step(&a1, &a2, r);
            png_adler_step(&a1, &a2, g);
            png_adler_step(&a1, &a2, b);
        }
    }

    usize zp = 0u;
    zbuf[zp++] = (u8)PNG_ZLIB_CMF;
    zbuf[zp++] = (u8)PNG_ZLIB_FLG;
    usize off = 0u;
    while (off < raw_len) {
        usize rem = raw_len - off;
        usize blk = rem > (usize)PNG_STORED_BLK_MAX ? (usize)PNG_STORED_BLK_MAX : rem;
        u8 final_flag = (off + blk >= raw_len) ? 1u : 0u;
        u16 len16 = (u16)blk;
        u16 nlen16 = (u16)(~len16 & PNG_U16_MASK);
        zbuf[zp++] = final_flag;
        zbuf[zp++] = (u8)(len16 & BYTE_MASK);
        zbuf[zp++] = (u8)((len16 >> PNG_SHIFT_8) & BYTE_MASK);
        zbuf[zp++] = (u8)(nlen16 & BYTE_MASK);
        zbuf[zp++] = (u8)((nlen16 >> PNG_SHIFT_8) & BYTE_MASK);
        mem_copy(zbuf + zp, raw + off, blk);
        zp += blk;
        off += blk;
    }
    png_put_be32(zbuf + zp, (a2 << PNG_SHIFT_16) | a1);
    zp += (usize)PNG_ZLIB_ADLER_LEN;

    static const u8 kPngSig[PNG_SIG_BYTES] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    usize pos = 0u;
    mem_copy(out, kPngSig, (usize)PNG_SIG_BYTES);
    pos += (usize)PNG_SIG_BYTES;

    u8 ihdr[PNG_IHDR_DATA_LEN];
    png_put_be32(ihdr, (u32)w);
    png_put_be32(ihdr + PNG_IHDR_H_OFF, (u32)h);
    ihdr[PNG_IHDR_DEPTH_OFF] = (u8)PNG_BIT_DEPTH_8;
    ihdr[PNG_IHDR_COLOR_OFF] = (u8)PNG_COLOR_TYPE_RGB;
    ihdr[PNG_IHDR_COMP_OFF]  = 0u;
    ihdr[PNG_IHDR_FILT_OFF]  = 0u;
    ihdr[PNG_IHDR_INTER_OFF] = 0u;

    pos += png_write_chunk(out + pos, "IHDR", ihdr, (usize)PNG_IHDR_DATA_LEN);
    pos += png_write_chunk(out + pos, "IDAT", zbuf, zp);
    pos += png_write_chunk(out + pos, "IEND", 0, 0u);

    b32 ok = os_fs_write_file_atomic(path, out, (isize)pos);
    os_mem_free(raw);
    os_mem_free(zbuf);
    os_mem_free(out);
    return ok;
}
