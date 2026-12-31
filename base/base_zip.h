#pragma once

/*
 * base_zip.h — Freestanding Pure-C11 ZIP Reader & Writer (ZIP32 + basic ZIP64).
 *
 * Zero libc headers, zero OS headers, zero app-domain refs, Win64 -Wstack-usage=4096 safe.
 * Reader parses EOCD + Central Directory with zero decompression on open, rejects path
 * traversal, verifies IEEE 802.3 CRC-32, and enforces caller-supplied max_uncomp zip-bomb cap.
 * Writer emits UTF-8 ZIP archives supporting Method 0 (Store) and compact RFC 1951 Fixed-Huffman
 * Method 8 (Deflate) with automatic Store fallback when compression does not shrink payload.
 */

#include "base/base_inflate.h"
#include "base/base_str.h"

enum {
    ZIP_METHOD_STORE          = 0,
    ZIP_METHOD_DEFLATE        = 8,
    ZIP_VERSION_20            = 20,
    ZIP_FLAG_UTF8             = 0x0800u,
    ZIP_MAX_ENTRIES           = 65536,
    ZIP_MAX_COMMENT           = 65535,
    ZIP_EOCD_MIN_LEN          = 22,
    ZIP_CD_MIN_LEN            = 46,
    ZIP_LOCAL_MIN_LEN         = 30,
    ZIP_Z64_LOC_LEN           = 20,
    ZIP_Z64_EOCD_MIN_LEN      = 56,
    ZIP_EXTRA_HDR_LEN         = 4,
    ZIP_EXTRA_Z64_ID          = 0x0001u,
    ZIP_U16_MAX               = 0xFFFFu,
    ZIP_U64_BYTES             = 8,
    ZIP_SHIFT_8               = 8,
    ZIP_SHIFT_16              = 16,
    ZIP_SHIFT_24              = 24,
    ZIP_SHIFT_32              = 32,
    ZIP_BYTE_2                = 2,
    ZIP_BYTE_3                = 3,
    ZIP_EOCD_DISK_OFF         = 4,
    ZIP_EOCD_CD_DISK_OFF      = 6,
    ZIP_EOCD_DISK_ENT_OFF     = 8,
    ZIP_EOCD_TOTAL_ENT_OFF    = 10,
    ZIP_EOCD_CD_SIZE_OFF      = 12,
    ZIP_EOCD_CD_OFF_OFF       = 16,
    ZIP_EOCD_CMT_LEN_OFF      = 20,
    ZIP_Z64_LOC_EOCD_OFF      = 8,
    ZIP_Z64_EOCD_DISK_OFF     = 16,
    ZIP_Z64_EOCD_CD_DISK_OFF  = 20,
    ZIP_Z64_EOCD_DISK_ENT_OFF = 24,
    ZIP_Z64_EOCD_TOT_ENT_OFF  = 32,
    ZIP_Z64_EOCD_CD_SIZE_OFF  = 40,
    ZIP_Z64_EOCD_CD_OFF_OFF   = 48,
    ZIP_CD_VER_MADE_OFF       = 4,
    ZIP_CD_VER_NEED_OFF       = 6,
    ZIP_CD_FLAGS_OFF          = 8,
    ZIP_CD_METHOD_OFF         = 10,
    ZIP_CD_CRC_OFF            = 16,
    ZIP_CD_COMP_OFF           = 20,
    ZIP_CD_UNCOMP_OFF         = 24,
    ZIP_CD_NAME_LEN_OFF       = 28,
    ZIP_CD_EXTRA_LEN_OFF      = 30,
    ZIP_CD_CMT_LEN_OFF        = 32,
    ZIP_CD_LOCAL_OFF_OFF      = 42,
    ZIP_LH_VER_NEED_OFF       = 4,
    ZIP_LH_FLAGS_OFF          = 6,
    ZIP_LH_METHOD_OFF         = 8,
    ZIP_LH_CRC_OFF            = 14,
    ZIP_LH_COMP_OFF           = 18,
    ZIP_LH_UNCOMP_OFF         = 22,
    ZIP_LH_NAME_LEN_OFF       = 26,
    ZIP_LH_EXTRA_LEN_OFF      = 28,
    ZIP_DEF_HASH_BITS         = 12,
    ZIP_DEF_HASH_SIZE         = 1 << ZIP_DEF_HASH_BITS,
    ZIP_DEF_HASH_SHIFT        = 32 - ZIP_DEF_HASH_BITS,
    ZIP_DEF_MIN_MATCH         = 3,
    ZIP_DEF_MAX_MATCH         = 258,
    ZIP_DEF_MAX_DIST          = 32768,
    ZIP_DEF_MIN_INPUT         = 8,
    ZIP_DEF_BLK_HDR_BITS      = 3,
    ZIP_DEF_BLK_FIXED_FINAL   = 3,
    ZIP_DEF_LIT0_BASE         = 0x030u,
    ZIP_DEF_LIT1_BASE         = 0x190u,
    ZIP_DEF_LIT2_BASE         = 0x000u,
    ZIP_DEF_LIT3_BASE         = 0x0C0u,
    ZIP_DEF_DIST_BITS         = 5,
    ZIP_WR_INIT_BUF_CAP       = 4096,
    ZIP_WR_INIT_ENT_CAP       = 16,
};

static const u32 ZIP_SIG_LOCAL    = 0x04034B50u;
static const u32 ZIP_SIG_CD       = 0x02014B50u;
static const u32 ZIP_SIG_EOCD     = 0x06054B50u;
static const u32 ZIP_SIG_Z64_LOC  = 0x07064B50u;
static const u32 ZIP_SIG_Z64_EOCD = 0x06064B50u;
static const u32 ZIP_U32_MAX      = 0xFFFFFFFFu;
static const u32 ZIP_DEF_HASH_MUL = 2654435761u;

typedef struct {
    Str name;
    u16 method;
    u32 crc32;
    u64 comp_size;
    u64 uncomp_size;
    u64 local_hdr_off;
} ZipEntry;

typedef struct {
    const u8 *data;
    isize     len;
    ZipEntry *entries;
    i32       count;
} ZipArchive;

typedef struct {
    u8 *name;
    u16 name_len;
    u16 method;
    u32 crc32;
    u32 comp_size;
    u32 uncomp_size;
    u32 local_off;
} ZipWriteEntry;

typedef struct {
    u8            *buf;
    isize          len;
    isize          cap;
    ZipWriteEntry *entries;
    i32            count;
    i32            cap_entries;
    b32            failed;
} ZipWriter;

/* ---- Little-Endian & Path Validation Helpers ---- */

static inline u16 zip_rd16(const u8 *p) {
    return (u16)((u32)p[0] | ((u32)p[1] << ZIP_SHIFT_8));
}

static inline u32 zip_rd32(const u8 *p) {
    return (u32)p[0] |
           ((u32)p[1] << ZIP_SHIFT_8) |
           ((u32)p[ZIP_BYTE_2] << ZIP_SHIFT_16) |
           ((u32)p[ZIP_BYTE_3] << ZIP_SHIFT_24);
}

static inline u64 zip_rd64(const u8 *p) {
    u64 lo = (u64)zip_rd32(p);
    u64 hi = (u64)zip_rd32(p + ZIP_EXTRA_HDR_LEN);
    return lo | (hi << ZIP_SHIFT_32);
}

static inline void zip_wr16(u8 *p, u16 v) {
    p[0] = (u8)(v & (u16)BYTE_MASK);
    p[1] = (u8)((v >> ZIP_SHIFT_8) & (u16)BYTE_MASK);
}

static inline void zip_wr32(u8 *p, u32 v) {
    p[0] = (u8)(v & (u32)BYTE_MASK);
    p[1] = (u8)((v >> ZIP_SHIFT_8) & (u32)BYTE_MASK);
    p[ZIP_BYTE_2] = (u8)((v >> ZIP_SHIFT_16) & (u32)BYTE_MASK);
    p[ZIP_BYTE_3] = (u8)((v >> ZIP_SHIFT_24) & (u32)BYTE_MASK);
}

static inline b32 zip_path_is_safe(Str name) {
    if (name.len <= 0 || !name.data) return 0;
    if (name.data[0] == '/' || name.data[0] == '\\') return 0;
    if (name.len >= ZIP_BYTE_2 && ascii_is_alpha(name.data[0]) && name.data[1] == ':') return 0;
    isize seg_start = 0;
    for (isize i = 0; i <= name.len; ++i) {
        if (i < name.len && name.data[i] == 0u) return 0;
        if (i == name.len || name.data[i] == '/' || name.data[i] == '\\') {
            isize seg_len = i - seg_start;
            if (seg_len == ZIP_BYTE_2 && name.data[seg_start] == '.' && name.data[seg_start + 1] == '.') {
                return 0;
            }
            seg_start = i + 1;
        }
    }
    return 1;
}

/* ---- ZIP Reader ---- */

static inline b32 zip_parse_z64_extra(const u8 *extra, isize extra_len, ZipEntry *ent) {
    isize pos = 0;
    while (pos + ZIP_EXTRA_HDR_LEN <= extra_len) {
        u16 hid = zip_rd16(extra + pos);
        u16 hsz = zip_rd16(extra + pos + ZIP_BYTE_2);
        pos += ZIP_EXTRA_HDR_LEN;
        if ((isize)hsz > extra_len - pos) return 0;
        if (hid == (u16)ZIP_EXTRA_Z64_ID) {
            isize zp = pos;
            isize zend = pos + (isize)hsz;
            if (ent->uncomp_size == (u64)ZIP_U32_MAX) {
                if (zend - zp < ZIP_U64_BYTES) return 0;
                ent->uncomp_size = zip_rd64(extra + zp);
                zp += ZIP_U64_BYTES;
            }
            if (ent->comp_size == (u64)ZIP_U32_MAX) {
                if (zend - zp < ZIP_U64_BYTES) return 0;
                ent->comp_size = zip_rd64(extra + zp);
                zp += ZIP_U64_BYTES;
            }
            if (ent->local_hdr_off == (u64)ZIP_U32_MAX) {
                if (zend - zp < ZIP_U64_BYTES) return 0;
                ent->local_hdr_off = zip_rd64(extra + zp);
                zp += ZIP_U64_BYTES;
            }
            return 1;
        }
        pos += (isize)hsz;
    }
    return 1;
}

static inline b32 zip_open(const u8 *data, isize len, Arena *a, ZipArchive *out) {
    if (out) mem_zero(out, sizeof(*out));
    if (!data || len < ZIP_EOCD_MIN_LEN || !a || !out) return 0;

    isize min_off = len - (isize)(ZIP_EOCD_MIN_LEN + ZIP_MAX_COMMENT);
    if (min_off < 0) min_off = 0;
    isize eocd_off = IDX_NONE;
    for (isize pos = len - ZIP_EOCD_MIN_LEN; pos >= min_off; --pos) {
        if (zip_rd32(data + pos) == ZIP_SIG_EOCD) {
            u16 cmt_len = zip_rd16(data + pos + ZIP_EOCD_CMT_LEN_OFF);
            if (pos + ZIP_EOCD_MIN_LEN + (isize)cmt_len == len) {
                eocd_off = pos;
                break;
            }
        }
    }
    if (eocd_off < 0) return 0;

    u32 disk_num      = (u32)zip_rd16(data + eocd_off + ZIP_EOCD_DISK_OFF);
    u32 cd_disk       = (u32)zip_rd16(data + eocd_off + ZIP_EOCD_CD_DISK_OFF);
    u64 entries_disk  = (u64)zip_rd16(data + eocd_off + ZIP_EOCD_DISK_ENT_OFF);
    u64 entries_total = (u64)zip_rd16(data + eocd_off + ZIP_EOCD_TOTAL_ENT_OFF);
    u64 cd_size       = (u64)zip_rd32(data + eocd_off + ZIP_EOCD_CD_SIZE_OFF);
    u64 cd_off        = (u64)zip_rd32(data + eocd_off + ZIP_EOCD_CD_OFF_OFF);

    b32 need_z64 = (entries_disk == (u64)ZIP_U16_MAX || entries_total == (u64)ZIP_U16_MAX ||
                    cd_size == (u64)ZIP_U32_MAX || cd_off == (u64)ZIP_U32_MAX);
    if (need_z64) {
        if (eocd_off < ZIP_Z64_LOC_LEN) return 0;
        isize loc_off = eocd_off - ZIP_Z64_LOC_LEN;
        if (zip_rd32(data + loc_off) != ZIP_SIG_Z64_LOC) return 0;
        u64 z64_off = zip_rd64(data + loc_off + ZIP_Z64_LOC_EOCD_OFF);
        if (z64_off > (u64)loc_off || (u64)loc_off - z64_off < (u64)ZIP_Z64_EOCD_MIN_LEN) return 0;
        const u8 *z64 = data + (isize)z64_off;
        if (zip_rd32(z64) != ZIP_SIG_Z64_EOCD) return 0;
        disk_num      = zip_rd32(z64 + ZIP_Z64_EOCD_DISK_OFF);
        cd_disk       = zip_rd32(z64 + ZIP_Z64_EOCD_CD_DISK_OFF);
        entries_disk  = zip_rd64(z64 + ZIP_Z64_EOCD_DISK_ENT_OFF);
        entries_total = zip_rd64(z64 + ZIP_Z64_EOCD_TOT_ENT_OFF);
        cd_size       = zip_rd64(z64 + ZIP_Z64_EOCD_CD_SIZE_OFF);
        cd_off        = zip_rd64(z64 + ZIP_Z64_EOCD_CD_OFF_OFF);
    }

    if (disk_num != 0u || cd_disk != 0u || entries_disk != entries_total) return 0;
    if (entries_total > (u64)ZIP_MAX_ENTRIES) return 0;
    if (cd_off > (u64)eocd_off || cd_size > (u64)eocd_off - cd_off) return 0;

    i32 count = (i32)entries_total;
    ArenaTemp tmp = arena_temp_begin(a);
    ZipEntry *entries = count > 0 ? arena_push(a, ZipEntry, count) : 0;

    isize pos = (isize)cd_off;
    isize cd_end = (isize)(cd_off + cd_size);
    for (i32 i = 0; i < count; ++i) {
        if (cd_end - pos < ZIP_CD_MIN_LEN) {
            arena_temp_end(tmp);
            return 0;
        }
        const u8 *h = data + pos;
        if (zip_rd32(h) != ZIP_SIG_CD) {
            arena_temp_end(tmp);
            return 0;
        }
        u16 name_len  = zip_rd16(h + ZIP_CD_NAME_LEN_OFF);
        u16 extra_len = zip_rd16(h + ZIP_CD_EXTRA_LEN_OFF);
        u16 cmt_len   = zip_rd16(h + ZIP_CD_CMT_LEN_OFF);
        isize tail_len = (isize)name_len + (isize)extra_len + (isize)cmt_len;
        if (cd_end - pos - ZIP_CD_MIN_LEN < tail_len) {
            arena_temp_end(tmp);
            return 0;
        }

        ZipEntry *e = &entries[i];
        e->name          = str_make(h + ZIP_CD_MIN_LEN, (isize)name_len);
        e->method        = zip_rd16(h + ZIP_CD_METHOD_OFF);
        e->crc32         = zip_rd32(h + ZIP_CD_CRC_OFF);
        e->comp_size     = (u64)zip_rd32(h + ZIP_CD_COMP_OFF);
        e->uncomp_size   = (u64)zip_rd32(h + ZIP_CD_UNCOMP_OFF);
        e->local_hdr_off = (u64)zip_rd32(h + ZIP_CD_LOCAL_OFF_OFF);

        if (!zip_path_is_safe(e->name)) {
            arena_temp_end(tmp);
            return 0;
        }
        if (extra_len > 0u &&
            (e->comp_size == (u64)ZIP_U32_MAX || e->uncomp_size == (u64)ZIP_U32_MAX ||
             e->local_hdr_off == (u64)ZIP_U32_MAX)) {
            if (!zip_parse_z64_extra(h + ZIP_CD_MIN_LEN + (isize)name_len, (isize)extra_len, e)) {
                arena_temp_end(tmp);
                return 0;
            }
        }
        pos += ZIP_CD_MIN_LEN + tail_len;
    }

    out->data    = data;
    out->len     = len;
    out->entries = entries;
    out->count   = count;
    return 1;
}

static inline const ZipEntry *zip_find(const ZipArchive *z, Str name) {
    if (!z || !z->entries || z->count <= 0) return 0;
    for (i32 i = 0; i < z->count; ++i) {
        if (str_eq(z->entries[i].name, name)) return &z->entries[i];
    }
    for (i32 i = 0; i < z->count; ++i) {
        if (str_eq_nocase(z->entries[i].name, name)) return &z->entries[i];
    }
    return 0;
}

static inline b32 zip_extract(const ZipArchive *z, const ZipEntry *e, Arena *out_a,
                              Arena *scratch, isize max_uncomp, Str *out_bytes) {
    if (out_bytes) *out_bytes = STR_EMPTY;
    if (!z || !z->data || !e || !out_a || !out_bytes || max_uncomp < 0) return 0;
    if (e->uncomp_size > (u64)max_uncomp || e->uncomp_size > (u64)(ISIZE_MAX - 1)) return 0;
    if (e->local_hdr_off > (u64)z->len || (u64)z->len - e->local_hdr_off < (u64)ZIP_LOCAL_MIN_LEN) {
        return 0;
    }

    const u8 *lh = z->data + (isize)e->local_hdr_off;
    if (zip_rd32(lh) != ZIP_SIG_LOCAL) return 0;
    u16 lf_name_len  = zip_rd16(lh + ZIP_LH_NAME_LEN_OFF);
    u16 lf_extra_len = zip_rd16(lh + ZIP_LH_EXTRA_LEN_OFF);
    u64 payload_off  = e->local_hdr_off + (u64)ZIP_LOCAL_MIN_LEN + (u64)lf_name_len + (u64)lf_extra_len;
    if (payload_off > (u64)z->len || e->comp_size > (u64)z->len - payload_off) return 0;

    isize uncomp = (isize)e->uncomp_size;
    ArenaTemp out_tmp = arena_temp_begin(out_a);
    u8 *dst = arena_push_raw(out_a, u8, uncomp + 1);

    if (e->method == (u16)ZIP_METHOD_STORE) {
        if (e->comp_size != e->uncomp_size) {
            arena_temp_end(out_tmp);
            return 0;
        }
        if (uncomp > 0) mem_copy(dst, z->data + (isize)payload_off, (usize)uncomp);
    } else if (e->method == (u16)ZIP_METHOD_DEFLATE) {
        if (!scratch || e->comp_size > (u64)ISIZE_MAX) {
            arena_temp_end(out_tmp);
            return 0;
        }
        isize got = deflate_decompress_ex(z->data + (isize)payload_off, (isize)e->comp_size,
                                          dst, uncomp, scratch, 0);
        if (got != uncomp) {
            arena_temp_end(out_tmp);
            return 0;
        }
    } else {
        arena_temp_end(out_tmp);
        return 0;
    }

    if (base_crc32(dst, (usize)uncomp) != e->crc32) {
        arena_temp_end(out_tmp);
        return 0;
    }

    dst[uncomp] = 0u;
    *out_bytes = str_make(dst, uncomp);
    return 1;
}

/* ---- Compact Fixed-Huffman RFC 1951 Deflate Compressor ---- */

typedef struct {
    u8   *dst;
    isize cap;
    isize pos;
    u64   buf;
    i32   cnt;
} ZipBitWriter;

static inline u32 zip_bitrev(u32 v, i32 n) {
    u32 r = 0u;
    for (i32 i = 0; i < n; ++i) {
        r = (r << 1) | (v & 1u);
        v >>= 1;
    }
    return r;
}

static inline b32 zip_bw_put(ZipBitWriter *bw, u32 bits, i32 n) {
    bw->buf |= ((u64)bits << (u32)bw->cnt);
    bw->cnt += n;
    while (bw->cnt >= INF_BITS_PER_BYTE) {
        if (bw->pos >= bw->cap) return 0;
        bw->dst[bw->pos++] = (u8)(bw->buf & (u64)BYTE_MASK);
        bw->buf >>= INF_BITS_PER_BYTE;
        bw->cnt -= INF_BITS_PER_BYTE;
    }
    return 1;
}

static inline b32 zip_bw_put_litlen(ZipBitWriter *bw, u32 sym) {
    if (sym < (u32)INF_FIXED_LIT0_END) {
        return zip_bw_put(bw, zip_bitrev((u32)ZIP_DEF_LIT0_BASE + sym, INF_FIXED_LEN_8), INF_FIXED_LEN_8);
    }
    if (sym < (u32)INF_FIXED_LIT1_END) {
        u32 code = (u32)ZIP_DEF_LIT1_BASE + (sym - (u32)INF_FIXED_LIT0_END);
        return zip_bw_put(bw, zip_bitrev(code, INF_FIXED_LEN_9), INF_FIXED_LEN_9);
    }
    if (sym < (u32)INF_FIXED_LIT2_END) {
        u32 code = (u32)ZIP_DEF_LIT2_BASE + (sym - (u32)INF_FIXED_LIT1_END);
        return zip_bw_put(bw, zip_bitrev(code, INF_FIXED_LEN_7), INF_FIXED_LEN_7);
    }
    u32 code = (u32)ZIP_DEF_LIT3_BASE + (sym - (u32)INF_FIXED_LIT2_END);
    return zip_bw_put(bw, zip_bitrev(code, INF_FIXED_LEN_8), INF_FIXED_LEN_8);
}

static inline u32 zip_def_hash3(const u8 *p) {
    u32 v = (u32)p[0] | ((u32)p[1] << ZIP_SHIFT_8) | ((u32)p[ZIP_BYTE_2] << ZIP_SHIFT_16);
    return (v * ZIP_DEF_HASH_MUL) >> (u32)ZIP_DEF_HASH_SHIFT;
}

static inline isize zip_deflate_fixed(const u8 *src, isize src_len, u8 *dst, isize dst_cap) {
    static const u16 kLenBase[INF_LEN_TABLE_COUNT] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258,
    };
    static const u8 kLenExtra[INF_LEN_TABLE_COUNT] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
    };
    static const u16 kDistBase[INF_DIST_VALID_MAX] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
    };
    static const u8 kDistExtra[INF_DIST_VALID_MAX] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13,
    };

    if (!src || !dst || src_len < ZIP_DEF_MIN_INPUT || dst_cap <= 0) return IDX_NONE;
    i32 *ht = (i32 *)os_mem_alloc((usize)ZIP_DEF_HASH_SIZE * sizeof(i32));
    if (!ht) return IDX_NONE;
    for (i32 i = 0; i < ZIP_DEF_HASH_SIZE; ++i) ht[i] = IDX_NONE;

    ZipBitWriter bw = { dst, dst_cap, 0, 0u, 0 };
    if (!zip_bw_put(&bw, (u32)ZIP_DEF_BLK_FIXED_FINAL, ZIP_DEF_BLK_HDR_BITS)) {
        os_mem_free(ht);
        return IDX_NONE;
    }

    isize ip = 0;
    while (ip < src_len) {
        isize best_len = 0;
        isize best_dist = 0;
        if (ip + ZIP_DEF_MIN_MATCH <= src_len) {
            u32 h = zip_def_hash3(src + ip);
            isize ref = (isize)ht[h];
            if (ip <= (isize)I32_MAX) ht[h] = (i32)ip;
            if (ref >= 0 && ip - ref <= ZIP_DEF_MAX_DIST &&
                src[ref] == src[ip] && src[ref + 1] == src[ip + 1] &&
                src[ref + ZIP_BYTE_2] == src[ip + ZIP_BYTE_2]) {
                isize max_l = isize_min((isize)ZIP_DEF_MAX_MATCH, src_len - ip);
                isize ml = ZIP_DEF_MIN_MATCH;
                while (ml < max_l && src[ref + ml] == src[ip + ml]) ml++;
                best_len = ml;
                best_dist = ip - ref;
            }
        }

        if (best_len >= ZIP_DEF_MIN_MATCH) {
            i32 lidx = 0;
            while (lidx + 1 < INF_LEN_TABLE_COUNT && (isize)kLenBase[lidx + 1] <= best_len) lidx++;
            if (!zip_bw_put_litlen(&bw, (u32)(INF_LEN_SYM_BASE + lidx))) {
                os_mem_free(ht);
                return IDX_NONE;
            }
            if (kLenExtra[lidx] > 0u &&
                !zip_bw_put(&bw, (u32)(best_len - (isize)kLenBase[lidx]), (i32)kLenExtra[lidx])) {
                os_mem_free(ht);
                return IDX_NONE;
            }

            i32 didx = 0;
            while (didx + 1 < INF_DIST_VALID_MAX && (isize)kDistBase[didx + 1] <= best_dist) didx++;
            if (!zip_bw_put(&bw, zip_bitrev((u32)didx, ZIP_DEF_DIST_BITS), ZIP_DEF_DIST_BITS)) {
                os_mem_free(ht);
                return IDX_NONE;
            }
            if (kDistExtra[didx] > 0u &&
                !zip_bw_put(&bw, (u32)(best_dist - (isize)kDistBase[didx]), (i32)kDistExtra[didx])) {
                os_mem_free(ht);
                return IDX_NONE;
            }

            isize end_m = ip + best_len;
            isize lim = src_len - ZIP_DEF_MIN_MATCH;
            for (isize k = ip + 1; k < end_m && k <= lim; ++k) {
                if (k <= (isize)I32_MAX) ht[zip_def_hash3(src + k)] = (i32)k;
            }
            ip = end_m;
        } else {
            if (!zip_bw_put_litlen(&bw, (u32)src[ip])) {
                os_mem_free(ht);
                return IDX_NONE;
            }
            ip++;
        }
    }

    if (!zip_bw_put_litlen(&bw, (u32)INF_EOB_SYM)) {
        os_mem_free(ht);
        return IDX_NONE;
    }
    if (bw.cnt > 0) {
        if (bw.pos >= bw.cap) {
            os_mem_free(ht);
            return IDX_NONE;
        }
        bw.dst[bw.pos++] = (u8)(bw.buf & (u64)BYTE_MASK);
    }

    os_mem_free(ht);
    return bw.pos;
}

/* ---- ZIP Writer ---- */

static inline void zip_writer_init(ZipWriter *w) {
    if (w) mem_zero(w, sizeof(*w));
}

static inline void zip_writer_free(ZipWriter *w) {
    if (!w) return;
    if (w->entries) {
        for (i32 i = 0; i < w->count; ++i) os_mem_free(w->entries[i].name);
        os_mem_free(w->entries);
    }
    os_mem_free(w->buf);
    mem_zero(w, sizeof(*w));
}

static inline b32 zip_writer_reserve(ZipWriter *w, isize extra) {
    if (!w || w->failed || extra < 0 || w->len > ISIZE_MAX - extra) return 0;
    isize need = w->len + extra;
    if (need <= w->cap) return 1;
    isize next = w->cap > 0 ? w->cap : ZIP_WR_INIT_BUF_CAP;
    while (next < need) {
        if (next > ISIZE_MAX / ZIP_BYTE_2) {
            next = need;
            break;
        }
        next *= ZIP_BYTE_2;
    }
    u8 *nb = (u8 *)os_mem_realloc(w->buf, (usize)next);
    if (!nb) {
        w->failed = 1;
        return 0;
    }
    w->buf = nb;
    w->cap = next;
    return 1;
}

static inline b32 zip_writer_add(ZipWriter *w, Str name, Str data, b32 compress) {
    if (!w || w->failed) return 0;
    if (!zip_path_is_safe(name) || name.len > ZIP_U16_MAX) {
        w->failed = 1;
        return 0;
    }
    if (data.len < 0 || (u64)data.len > (u64)ZIP_U32_MAX || (u64)w->len > (u64)ZIP_U32_MAX) {
        w->failed = 1;
        return 0;
    }
    if (w->count >= ZIP_MAX_ENTRIES) {
        w->failed = 1;
        return 0;
    }

    if (w->count >= w->cap_entries) {
        i32 next_cap = w->cap_entries > 0 ? w->cap_entries * ZIP_BYTE_2 : ZIP_WR_INIT_ENT_CAP;
        ZipWriteEntry *ne = (ZipWriteEntry *)os_mem_realloc(
            w->entries, (usize)next_cap * sizeof(ZipWriteEntry));
        if (!ne) {
            w->failed = 1;
            return 0;
        }
        w->entries = ne;
        w->cap_entries = next_cap;
    }

    u32 crc = base_crc32(data.data, (usize)data.len);
    u16 method = (u16)ZIP_METHOD_STORE;
    const u8 *payload = data.data;
    isize payload_len = data.len;
    u8 *comp_tmp = 0;

    if (compress && data.len >= ZIP_DEF_MIN_INPUT) {
        comp_tmp = (u8 *)os_mem_alloc((usize)data.len);
        if (comp_tmp) {
            isize clen = zip_deflate_fixed(data.data, data.len, comp_tmp, data.len - 1);
            if (clen >= 0 && clen < data.len) {
                method = (u16)ZIP_METHOD_DEFLATE;
                payload = comp_tmp;
                payload_len = clen;
            }
        }
    }

    u8 *name_copy = (u8 *)os_mem_alloc((usize)name.len);
    if (!name_copy) {
        os_mem_free(comp_tmp);
        w->failed = 1;
        return 0;
    }
    mem_copy(name_copy, name.data, (usize)name.len);

    isize need = ZIP_LOCAL_MIN_LEN + name.len + payload_len;
    if (!zip_writer_reserve(w, need)) {
        os_mem_free(name_copy);
        os_mem_free(comp_tmp);
        return 0;
    }

    u32 local_off = (u32)w->len;
    u8 *lh = w->buf + w->len;
    mem_zero(lh, (usize)ZIP_LOCAL_MIN_LEN);
    zip_wr32(lh, ZIP_SIG_LOCAL);
    zip_wr16(lh + ZIP_LH_VER_NEED_OFF, (u16)ZIP_VERSION_20);
    zip_wr16(lh + ZIP_LH_FLAGS_OFF, (u16)ZIP_FLAG_UTF8);
    zip_wr16(lh + ZIP_LH_METHOD_OFF, method);
    zip_wr32(lh + ZIP_LH_CRC_OFF, crc);
    zip_wr32(lh + ZIP_LH_COMP_OFF, (u32)payload_len);
    zip_wr32(lh + ZIP_LH_UNCOMP_OFF, (u32)data.len);
    zip_wr16(lh + ZIP_LH_NAME_LEN_OFF, (u16)name.len);
    mem_copy(lh + ZIP_LOCAL_MIN_LEN, name.data, (usize)name.len);
    if (payload_len > 0 && payload) {
        mem_copy(lh + ZIP_LOCAL_MIN_LEN + name.len, payload, (usize)payload_len);
    }
    w->len += need;
    os_mem_free(comp_tmp);

    ZipWriteEntry *ent = &w->entries[w->count++];
    ent->name        = name_copy;
    ent->name_len    = (u16)name.len;
    ent->method      = method;
    ent->crc32       = crc;
    ent->comp_size   = (u32)payload_len;
    ent->uncomp_size = (u32)data.len;
    ent->local_off   = local_off;
    return 1;
}

/*
 * Finalizes Central Directory + EOCD. On success, transfers ownership of the
 * heap buffer to *out_bytes (caller frees via os_mem_free(*out_bytes)); caller
 * should still call zip_writer_free(w) to release entry directory metadata.
 */
static inline b32 zip_writer_finish(ZipWriter *w, u8 **out_bytes, isize *out_len) {
    if (out_bytes) *out_bytes = 0;
    if (out_len) *out_len = 0;
    if (!w || w->failed || !out_bytes || !out_len) return 0;
    if ((u64)w->len > (u64)ZIP_U32_MAX || w->count > ZIP_U16_MAX) {
        w->failed = 1;
        return 0;
    }

    isize cd_start = w->len;
    for (i32 i = 0; i < w->count; ++i) {
        const ZipWriteEntry *e = &w->entries[i];
        isize need = ZIP_CD_MIN_LEN + (isize)e->name_len;
        if (!zip_writer_reserve(w, need)) return 0;
        u8 *ch = w->buf + w->len;
        mem_zero(ch, (usize)ZIP_CD_MIN_LEN);
        zip_wr32(ch, ZIP_SIG_CD);
        zip_wr16(ch + ZIP_CD_VER_MADE_OFF, (u16)ZIP_VERSION_20);
        zip_wr16(ch + ZIP_CD_VER_NEED_OFF, (u16)ZIP_VERSION_20);
        zip_wr16(ch + ZIP_CD_FLAGS_OFF, (u16)ZIP_FLAG_UTF8);
        zip_wr16(ch + ZIP_CD_METHOD_OFF, e->method);
        zip_wr32(ch + ZIP_CD_CRC_OFF, e->crc32);
        zip_wr32(ch + ZIP_CD_COMP_OFF, e->comp_size);
        zip_wr32(ch + ZIP_CD_UNCOMP_OFF, e->uncomp_size);
        zip_wr16(ch + ZIP_CD_NAME_LEN_OFF, e->name_len);
        zip_wr32(ch + ZIP_CD_LOCAL_OFF_OFF, e->local_off);
        mem_copy(ch + ZIP_CD_MIN_LEN, e->name, (usize)e->name_len);
        w->len += need;
    }

    isize cd_size = w->len - cd_start;
    if ((u64)cd_size > (u64)ZIP_U32_MAX) {
        w->failed = 1;
        return 0;
    }
    if (!zip_writer_reserve(w, ZIP_EOCD_MIN_LEN)) return 0;
    u8 *eo = w->buf + w->len;
    mem_zero(eo, (usize)ZIP_EOCD_MIN_LEN);
    zip_wr32(eo, ZIP_SIG_EOCD);
    zip_wr16(eo + ZIP_EOCD_DISK_ENT_OFF, (u16)w->count);
    zip_wr16(eo + ZIP_EOCD_TOTAL_ENT_OFF, (u16)w->count);
    zip_wr32(eo + ZIP_EOCD_CD_SIZE_OFF, (u32)cd_size);
    zip_wr32(eo + ZIP_EOCD_CD_OFF_OFF, (u32)cd_start);
    w->len += ZIP_EOCD_MIN_LEN;

    *out_bytes = w->buf;
    *out_len   = w->len;
    w->buf     = 0;
    w->len     = 0;
    w->cap     = 0;
    return 1;
}
