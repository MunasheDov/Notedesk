#pragma once

/*
 * base_inflate.h — Freestanding Pure-C11 RFC 1951 Deflate & RFC 1950 Zlib Inflater.
 *
 * Zero libc headers, zero OS headers, zero heap calls (all Huffman tables live in
 * caller-supplied Arena *scratch to stay strictly Win64 -Wstack-usage=4096 safe).
 */

#include "base/base.h"

enum {
    INF_MAX_BITS          = 15,
    INF_FAST_BITS         = 9,
    INF_FAST_SIZE         = 1 << INF_FAST_BITS,
    INF_FAST_MASK         = INF_FAST_SIZE - 1,
    INF_FAST_SYM_SHIFT    = 4,
    INF_FAST_LEN_MASK     = 0x0Fu,
    INF_LITLEN_MAX        = 288,
    INF_LITLEN_VALID_MAX  = 286,
    INF_DIST_MAX          = 32,
    INF_DIST_VALID_MAX    = 30,
    INF_CLEN_MAX          = 19,
    INF_ALL_LENS_MAX      = INF_LITLEN_MAX + INF_DIST_MAX,
    INF_EOB_SYM           = 256,
    INF_LEN_SYM_BASE      = 257,
    INF_LEN_SYM_MAX       = 285,
    INF_LEN_TABLE_COUNT   = 29,
    INF_BITS_PER_BYTE     = 8,
    INF_BYTE_BIT_MASK     = 7,
    INF_BITBUF_REFILL_LIM = 56,
    INF_BTYPE_BITS        = 2,
    INF_BTYPE_STORED      = 0,
    INF_BTYPE_FIXED       = 1,
    INF_BTYPE_DYNAMIC     = 2,
    INF_STORED_HDR_BYTES  = 4,
    INF_STORED_MASK16     = 0xFFFFu,
    INF_HLIT_BITS         = 5,
    INF_HLIT_BASE         = 257,
    INF_HDIST_BITS        = 5,
    INF_HDIST_BASE        = 1,
    INF_HCLEN_BITS        = 4,
    INF_HCLEN_BASE        = 4,
    INF_CLEN_ELEM_BITS    = 3,
    INF_REP_PREV_SYM      = 16,
    INF_REP_PREV_BITS     = 2,
    INF_REP_PREV_BASE     = 3,
    INF_REP_ZERO_S_SYM    = 17,
    INF_REP_ZERO_S_BITS   = 3,
    INF_REP_ZERO_S_BASE   = 3,
    INF_REP_ZERO_L_SYM    = 18,
    INF_REP_ZERO_L_BITS   = 7,
    INF_REP_ZERO_L_BASE   = 11,
    INF_FIXED_LIT0_END    = 144,
    INF_FIXED_LIT1_END    = 256,
    INF_FIXED_LIT2_END    = 280,
    INF_FIXED_LEN_8       = 8,
    INF_FIXED_LEN_9       = 9,
    INF_FIXED_LEN_7       = 7,
    INF_FIXED_DIST_LEN    = 5,
    INF_ZLIB_HDR_BYTES    = 2,
    INF_ZLIB_TRAIL_BYTES  = 4,
    INF_ZLIB_MIN_BYTES    = INF_ZLIB_HDR_BYTES + INF_ZLIB_TRAIL_BYTES,
    INF_ZLIB_CM_MASK      = 0x0Fu,
    INF_ZLIB_CM_DEFLATE   = 8u,
    INF_ZLIB_CINFO_SHIFT  = 4u,
    INF_ZLIB_CINFO_MAX    = 7u,
    INF_ZLIB_FDICT_MASK   = 0x20u,
    INF_ZLIB_FCHECK_MOD   = 31u,
    INF_ADLER_MOD         = 65521u,
    INF_ADLER_NMAX        = 5552,
    INF_SHIFT_8           = 8u,
    INF_SHIFT_16          = 16u,
    INF_SHIFT_24          = 24u,
};

typedef struct {
    const u8 *src;
    isize     len;
    isize     pos;
    u64       buf;
    i32       cnt;
} InfBits;

typedef struct {
    i32 max_bits;
    u16 counts[INF_MAX_BITS + 1];
    u16 first_code[INF_MAX_BITS + 1];
    u16 offsets[INF_MAX_BITS + 1];
    u16 symbols[INF_LITLEN_MAX];
    u16 fast[INF_FAST_SIZE];
} InfHuff;

typedef struct {
    InfHuff litlen;
    InfHuff dist;
    u8      lens[INF_ALL_LENS_MAX];
} InfState;

static inline void inf_refill(InfBits *b) {
    while (b->cnt <= INF_BITBUF_REFILL_LIM && b->pos < b->len) {
        b->buf |= (u64)b->src[b->pos++] << (u32)b->cnt;
        b->cnt += INF_BITS_PER_BYTE;
    }
}

static inline b32 inf_read_bits(InfBits *b, i32 n, u32 *out) {
    if (n == 0) {
        *out = 0u;
        return 1;
    }
    if (b->cnt < n) inf_refill(b);
    if (b->cnt < n) return 0;
    *out = (u32)(b->buf & ((1ull << (u32)n) - 1ull));
    b->buf >>= (u32)n;
    b->cnt -= n;
    return 1;
}

static inline void inf_align_byte(InfBits *b) {
    i32 drop = b->cnt & INF_BYTE_BIT_MASK;
    b->buf >>= (u32)drop;
    b->cnt -= drop;
    isize back = (isize)(b->cnt / INF_BITS_PER_BYTE);
    b->pos -= back;
    b->buf = 0u;
    b->cnt = 0;
}

static inline b32 inf_huff_build(InfHuff *h, const u8 *lens, i32 num_syms, b32 allow_empty) {
    mem_zero(h->counts, sizeof(h->counts));
    mem_zero(h->first_code, sizeof(h->first_code));
    mem_zero(h->offsets, sizeof(h->offsets));
    mem_zero(h->fast, sizeof(h->fast));
    h->max_bits = 0;

    for (i32 i = 0; i < num_syms; ++i) {
        i32 bl = (i32)lens[i];
        if (bl > INF_MAX_BITS) return 0;
        if (bl > 0) {
            h->counts[bl]++;
            if (bl > h->max_bits) h->max_bits = bl;
        }
    }
    if (h->max_bits == 0) return allow_empty ? 1 : 0;

    i32 left = 1;
    u32 code = 0u;
    u16 off = 0u;
    for (i32 bits = 1; bits <= INF_MAX_BITS; ++bits) {
        left <<= 1;
        left -= (i32)h->counts[bits];
        if (left < 0) return 0;
        h->first_code[bits] = (u16)code;
        h->offsets[bits] = off;
        code = (code + (u32)h->counts[bits]) << 1;
        off = (u16)(off + h->counts[bits]);
    }
    if (left > 0 && !(h->max_bits == 1 && h->counts[1] == 1)) return 0;

    u16 next_off[INF_MAX_BITS + 1];
    u32 next_code[INF_MAX_BITS + 1];
    for (i32 bits = 0; bits <= INF_MAX_BITS; ++bits) {
        next_off[bits] = h->offsets[bits];
        next_code[bits] = (u32)h->first_code[bits];
    }
    for (i32 sym = 0; sym < num_syms; ++sym) {
        i32 bits = (i32)lens[sym];
        if (bits == 0) continue;
        h->symbols[next_off[bits]++] = (u16)sym;
        u32 c = next_code[bits]++;
        if (bits <= INF_FAST_BITS) {
            u32 rev = 0u;
            u32 tmp = c;
            for (i32 bit = 0; bit < bits; ++bit) {
                rev = (rev << 1) | (tmp & 1u);
                tmp >>= 1;
            }
            u32 step = 1u << (u32)bits;
            u16 entry = (u16)(((u32)sym << INF_FAST_SYM_SHIFT) | (u32)bits);
            for (u32 idx = rev; idx < (u32)INF_FAST_SIZE; idx += step) {
                h->fast[idx] = entry;
            }
        }
    }
    return 1;
}

static inline b32 inf_huff_decode(InfBits *b, const InfHuff *h, u32 *out_sym) {
    if (h->max_bits == 0) return 0;
    if (b->cnt < INF_MAX_BITS) inf_refill(b);
    if (b->cnt > 0) {
        u16 entry = h->fast[b->buf & (u64)INF_FAST_MASK];
        i32 bits = (i32)(entry & INF_FAST_LEN_MASK);
        if (bits > 0 && bits <= b->cnt) {
            b->buf >>= (u32)bits;
            b->cnt -= bits;
            *out_sym = (u32)(entry >> INF_FAST_SYM_SHIFT);
            return 1;
        }
    }
    u32 code = 0u;
    for (i32 bits = 1; bits <= h->max_bits; ++bits) {
        if (b->cnt == 0) {
            inf_refill(b);
            if (b->cnt == 0) return 0;
        }
        code = (code << 1) | (u32)(b->buf & 1ull);
        b->buf >>= 1;
        b->cnt--;
        u32 cnt = (u32)h->counts[bits];
        u32 first = (u32)h->first_code[bits];
        if (cnt > 0u && code >= first && code - first < cnt) {
            *out_sym = (u32)h->symbols[(u32)h->offsets[bits] + (code - first)];
            return 1;
        }
    }
    return 0;
}

static inline b32 inf_build_fixed(InfState *st) {
    i32 i = 0;
    for (; i < INF_FIXED_LIT0_END; ++i) st->lens[i] = INF_FIXED_LEN_8;
    for (; i < INF_FIXED_LIT1_END; ++i) st->lens[i] = INF_FIXED_LEN_9;
    for (; i < INF_FIXED_LIT2_END; ++i) st->lens[i] = INF_FIXED_LEN_7;
    for (; i < INF_LITLEN_MAX; ++i) st->lens[i] = INF_FIXED_LEN_8;
    if (!inf_huff_build(&st->litlen, st->lens, INF_LITLEN_MAX, 0)) return 0;
    for (i = 0; i < INF_DIST_MAX; ++i) st->lens[i] = INF_FIXED_DIST_LEN;
    return inf_huff_build(&st->dist, st->lens, INF_DIST_MAX, 0);
}

static inline b32 inf_build_dynamic(InfBits *b, InfState *st) {
    static const u8 kClenOrder[INF_CLEN_MAX] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
    };
    u32 hlit_r = 0u;
    u32 hdist_r = 0u;
    u32 hclen_r = 0u;
    if (!inf_read_bits(b, INF_HLIT_BITS, &hlit_r) ||
        !inf_read_bits(b, INF_HDIST_BITS, &hdist_r) ||
        !inf_read_bits(b, INF_HCLEN_BITS, &hclen_r)) {
        return 0;
    }
    i32 hlit = (i32)hlit_r + INF_HLIT_BASE;
    i32 hdist = (i32)hdist_r + INF_HDIST_BASE;
    i32 hclen = (i32)hclen_r + INF_HCLEN_BASE;
    if (hlit > INF_LITLEN_VALID_MAX || hdist > INF_DIST_MAX) return 0;

    u8 clen_lens[INF_CLEN_MAX];
    mem_zero(clen_lens, sizeof(clen_lens));
    for (i32 i = 0; i < hclen; ++i) {
        u32 v = 0u;
        if (!inf_read_bits(b, INF_CLEN_ELEM_BITS, &v)) return 0;
        clen_lens[kClenOrder[i]] = (u8)v;
    }
    if (!inf_huff_build(&st->litlen, clen_lens, INF_CLEN_MAX, 0)) return 0;

    i32 total = hlit + hdist;
    i32 idx = 0;
    while (idx < total) {
        u32 sym = 0u;
        if (!inf_huff_decode(b, &st->litlen, &sym)) return 0;
        if (sym < (u32)INF_REP_PREV_SYM) {
            st->lens[idx++] = (u8)sym;
        } else if (sym == (u32)INF_REP_PREV_SYM) {
            u32 extra = 0u;
            if (idx == 0 || !inf_read_bits(b, INF_REP_PREV_BITS, &extra)) return 0;
            i32 rep = (i32)extra + INF_REP_PREV_BASE;
            if (idx + rep > total) return 0;
            u8 prev = st->lens[idx - 1];
            for (i32 r = 0; r < rep; ++r) st->lens[idx++] = prev;
        } else if (sym == (u32)INF_REP_ZERO_S_SYM) {
            u32 extra = 0u;
            if (!inf_read_bits(b, INF_REP_ZERO_S_BITS, &extra)) return 0;
            i32 rep = (i32)extra + INF_REP_ZERO_S_BASE;
            if (idx + rep > total) return 0;
            for (i32 r = 0; r < rep; ++r) st->lens[idx++] = 0u;
        } else if (sym == (u32)INF_REP_ZERO_L_SYM) {
            u32 extra = 0u;
            if (!inf_read_bits(b, INF_REP_ZERO_L_BITS, &extra)) return 0;
            i32 rep = (i32)extra + INF_REP_ZERO_L_BASE;
            if (idx + rep > total) return 0;
            for (i32 r = 0; r < rep; ++r) st->lens[idx++] = 0u;
        } else {
            return 0;
        }
    }
    if (st->lens[INF_EOB_SYM] == 0u) return 0;
    if (!inf_huff_build(&st->litlen, st->lens, hlit, 0)) return 0;
    return inf_huff_build(&st->dist, st->lens + hlit, hdist, 1);
}

typedef struct {
    u16 len_base[INF_LEN_TABLE_COUNT];
    u8  len_extra[INF_LEN_TABLE_COUNT];
    u16 dist_base[INF_DIST_VALID_MAX];
    u8  dist_extra[INF_DIST_VALID_MAX];
} InfDeflateTables;

static inline const InfDeflateTables *inf_deflate_tables(void) {
    static const InfDeflateTables kTbl = {
        {
            3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
            35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258,
        },
        {
            0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
            3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
        },
        {
            1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
            257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
        },
        {
            0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
            7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13,
        },
    };
    return &kTbl;
}

static inline b32 inf_decode_block(InfBits *b, const InfState *st, u8 *dst, isize dst_cap, isize *out_pos) {
    const InfDeflateTables *tbl = inf_deflate_tables();

    isize pos = *out_pos;
    for (;;) {
        u32 sym = 0u;
        if (!inf_huff_decode(b, &st->litlen, &sym)) return 0;
        if (sym < (u32)INF_EOB_SYM) {
            if (pos >= dst_cap) return 0;
            dst[pos++] = (u8)sym;
        } else if (sym == (u32)INF_EOB_SYM) {
            *out_pos = pos;
            return 1;
        } else {
            if (sym > (u32)INF_LEN_SYM_MAX) return 0;
            u32 lidx = sym - (u32)INF_LEN_SYM_BASE;
            u32 lextra = 0u;
            if (!inf_read_bits(b, (i32)tbl->len_extra[lidx], &lextra)) return 0;
            u32 mlen = (u32)tbl->len_base[lidx] + lextra;

            u32 dsym = 0u;
            if (!inf_huff_decode(b, &st->dist, &dsym)) return 0;
            if (dsym >= (u32)INF_DIST_VALID_MAX) return 0;
            u32 dextra = 0u;
            if (!inf_read_bits(b, (i32)tbl->dist_extra[dsym], &dextra)) return 0;
            u32 dist = (u32)tbl->dist_base[dsym] + dextra;

            if (dist == 0u || (isize)dist > pos || (isize)mlen > dst_cap - pos) return 0;
            for (u32 i = 0u; i < mlen; ++i) {
                dst[pos] = dst[pos - (isize)dist];
                pos++;
            }
        }
    }
}

static inline isize deflate_decompress_ex(const u8 *src, isize src_len, u8 *dst, isize dst_cap,
                                          Arena *scratch, isize *out_consumed) {
    if (!scratch || (!src && src_len > 0) || src_len < 0 || (!dst && dst_cap > 0) || dst_cap < 0) {
        return IDX_NONE;
    }
    ArenaTemp tmp = arena_temp_begin(scratch);
    InfState *st = arena_new(scratch, InfState);
    InfBits b = { src, src_len, 0, 0u, 0 };
    isize out_pos = 0;

    for (;;) {
        u32 bfinal = 0u;
        u32 btype = 0u;
        if (!inf_read_bits(&b, 1, &bfinal) || !inf_read_bits(&b, INF_BTYPE_BITS, &btype)) {
            arena_temp_end(tmp);
            return IDX_NONE;
        }
        if (btype == (u32)INF_BTYPE_STORED) {
            inf_align_byte(&b);
            if (b.len - b.pos < INF_STORED_HDR_BYTES) {
                arena_temp_end(tmp);
                return IDX_NONE;
            }
            static const isize kB3 = 3;
            u32 slen = (u32)b.src[b.pos] | ((u32)b.src[b.pos + 1] << INF_SHIFT_8);
            u32 nlen = (u32)b.src[b.pos + 2] | ((u32)b.src[b.pos + kB3] << INF_SHIFT_8);
            b.pos += INF_STORED_HDR_BYTES;
            if (((slen ^ nlen) & INF_STORED_MASK16) != INF_STORED_MASK16) {
                arena_temp_end(tmp);
                return IDX_NONE;
            }
            if ((isize)slen > b.len - b.pos || (isize)slen > dst_cap - out_pos) {
                arena_temp_end(tmp);
                return IDX_NONE;
            }
            if (slen > 0u) {
                mem_copy(dst + out_pos, b.src + b.pos, (usize)slen);
                b.pos += (isize)slen;
                out_pos += (isize)slen;
            }
        } else if (btype == (u32)INF_BTYPE_FIXED) {
            if (!inf_build_fixed(st) || !inf_decode_block(&b, st, dst, dst_cap, &out_pos)) {
                arena_temp_end(tmp);
                return IDX_NONE;
            }
        } else if (btype == (u32)INF_BTYPE_DYNAMIC) {
            if (!inf_build_dynamic(&b, st) || !inf_decode_block(&b, st, dst, dst_cap, &out_pos)) {
                arena_temp_end(tmp);
                return IDX_NONE;
            }
        } else {
            arena_temp_end(tmp);
            return IDX_NONE;
        }
        if (bfinal) break;
    }

    inf_align_byte(&b);
    if (out_consumed) *out_consumed = b.pos;
    arena_temp_end(tmp);
    return out_pos;
}

static inline isize deflate_decompress(const u8 *src, isize src_len, u8 *dst, isize dst_cap, Arena *scratch) {
    return deflate_decompress_ex(src, src_len, dst, dst_cap, scratch, 0);
}

static inline u32 inf_adler32(const u8 *data, isize len) {
    u32 s1 = 1u;
    u32 s2 = 0u;
    isize i = 0;
    while (i < len) {
        isize chunk = isize_min(len - i, INF_ADLER_NMAX);
        for (isize j = 0; j < chunk; ++j) {
            s1 += (u32)data[i + j];
            s2 += s1;
        }
        s1 %= INF_ADLER_MOD;
        s2 %= INF_ADLER_MOD;
        i += chunk;
    }
    return (s2 << INF_SHIFT_16) | s1;
}

static inline b32 zlib_is_header(const u8 *src, isize src_len) {
    if (!src || src_len < INF_ZLIB_MIN_BYTES) return 0;
    u8 cmf = src[0];
    u8 flg = src[1];
    if ((cmf & INF_ZLIB_CM_MASK) != INF_ZLIB_CM_DEFLATE) return 0;
    if ((cmf >> INF_ZLIB_CINFO_SHIFT) > INF_ZLIB_CINFO_MAX) return 0;
    if ((flg & INF_ZLIB_FDICT_MASK) != 0u) return 0;
    u32 hdr16 = ((u32)cmf << INF_SHIFT_8) | (u32)flg;
    return (hdr16 % INF_ZLIB_FCHECK_MOD) == 0u;
}

static inline isize zlib_decompress(const u8 *src, isize src_len, u8 *dst, isize dst_cap, Arena *scratch) {
    if (!zlib_is_header(src, src_len)) return IDX_NONE;
    isize consumed = 0;
    isize body_len = src_len - INF_ZLIB_HDR_BYTES;
    isize out_len = deflate_decompress_ex(src + INF_ZLIB_HDR_BYTES, body_len, dst, dst_cap, scratch, &consumed);
    if (out_len < 0) return IDX_NONE;
    if (body_len - consumed < INF_ZLIB_TRAIL_BYTES) return IDX_NONE;
    const u8 *tr = src + INF_ZLIB_HDR_BYTES + consumed;
    static const isize kB3 = 3;
    u32 expected = ((u32)tr[0] << INF_SHIFT_24) | ((u32)tr[1] << INF_SHIFT_16) |
                   ((u32)tr[2] << INF_SHIFT_8) | (u32)tr[kB3];
    if (inf_adler32(dst, out_len) != expected) return IDX_NONE;
    return out_len;
}

static const u32 BASE_CRC32_POLY = 0xEDB88320u;
static const u32 BASE_CRC32_INIT = 0xFFFFFFFFu;

static inline u32 base_crc32_update(u32 crc, const u8 *data, usize len) {
    for (usize i = 0; i < len; ++i) {
        crc ^= (u32)data[i];
        for (i32 b = 0; b < INF_BITS_PER_BYTE; ++b) {
            u32 mask = 0u - (crc & 1u);
            crc = (crc >> 1) ^ (BASE_CRC32_POLY & mask);
        }
    }
    return crc;
}

static inline u32 base_crc32(const u8 *data, usize len) {
    return base_crc32_update(BASE_CRC32_INIT, data, len) ^ BASE_CRC32_INIT;
}
