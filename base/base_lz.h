#pragma once

/*
 * base/base_lz.h — Freestanding Pure-C11 Fast LZ4-Style Block Codec.
 *
 * Zero libc, zero OS headers, zero app-domain refs, zero large stack frames
 * (Win64 -Wstack-usage=4096 safe: hash table is allocated from caller's Arena).
 *
 * Format: sequence of tokens. Each token byte encodes:
 *   high nibble (0..15): literal length (15 => add extra bytes while == 255)
 *   low  nibble (0..15): match length - 4 (15 => add extra bytes while == 255)
 * Followed by literals, then (except final literal-only sequence) a 16-bit LE
 * match offset (1..65535) and any extended match-length bytes.
 */

#include "base/base.h"

enum {
    LZ_HASH_BITS     = 12,
    LZ_HASH_SIZE     = 1 << LZ_HASH_BITS,
    LZ_HASH_SHIFT    = 32 - LZ_HASH_BITS,
    LZ_MIN_MATCH     = 4,
    LZ_LAST_LITERALS = 5,
    LZ_MFLIMIT       = 12,
    LZ_MAX_DIST      = 65535,
    LZ_NIBBLE_MAX    = 15,
    LZ_NIBBLE_SHIFT  = 4,
    LZ_LEN_EXT_MAX   = 255,
    LZ_SHIFT_1         = 8,
    LZ_BOUND_PAD       = 16,
    LZ_STEP_SHIFT      = 6,
    LZ_OFF_BYTES       = 2,
    LZ_BACK_STEP       = 2,
    LZ_U64_BYTES       = 8,
    LZ_BYTE_SHIFT_BITS = 3,
};

static const u32 LZ_HASH_PRIME = 2654435761u;

static inline u32 lz_read_u32(const u8 *p) {
    u32 v = 0;
    mem_copy(&v, p, sizeof(v));
    return v;
}

static inline u64 lz_read_u64(const u8 *p) {
    u64 v = 0;
    mem_copy(&v, p, sizeof(v));
    return v;
}

static inline u32 lz_ctz64(u64 x) {
#if defined(__GNUC__) || defined(__clang__)
    return (u32)__builtin_ctzll(x);
#else
    u32 n = 0u;
    while ((x & 1ull) == 0ull) {
        x >>= 1u;
        n++;
    }
    return n;
#endif
}

static inline u32 lz_hash4(const u8 *p) {
    return (lz_read_u32(p) * LZ_HASH_PRIME) >> (u32)LZ_HASH_SHIFT;
}

static inline b32 lz_write_ext_len(u8 *dst, isize *io_op, isize dst_cap, isize extra) {
    isize op = *io_op;
    while (extra >= (isize)LZ_LEN_EXT_MAX) {
        if (op >= dst_cap) return 0;
        dst[op++] = (u8)LZ_LEN_EXT_MAX;
        extra -= (isize)LZ_LEN_EXT_MAX;
    }
    if (op >= dst_cap) return 0;
    dst[op++] = (u8)extra;
    *io_op = op;
    return 1;
}

static inline b32 lz_read_ext_len(const u8 *src, isize src_len, isize *io_ip, isize *io_len) {
    isize ip = *io_ip;
    isize total = *io_len;
    for (;;) {
        if (ip >= src_len) return 0;
        u8 b = src[ip++];
        if (total > ISIZE_MAX - (isize)b) return 0;
        total += (isize)b;
        if (b != (u8)LZ_LEN_EXT_MAX) break;
    }
    *io_ip = ip;
    *io_len = total;
    return 1;
}

static inline isize lz_compress_bound(isize src_len) {
    if (src_len <= 0) return 0;
    isize overhead = (src_len / (isize)LZ_LEN_EXT_MAX) + (isize)LZ_BOUND_PAD;
    if (src_len > ISIZE_MAX - overhead) return 0;
    return src_len + overhead;
}

static inline b32 lz_emit_literals(u8 *dst, isize *io_op, isize dst_cap,
                                   const u8 *lit, isize lit_len, isize *out_tok_pos) {
    isize op = *io_op;
    if (op >= dst_cap) return 0;
    isize tok_pos = op++;
    if (lit_len >= (isize)LZ_NIBBLE_MAX) {
        dst[tok_pos] = (u8)((u32)LZ_NIBBLE_MAX << (u32)LZ_NIBBLE_SHIFT);
        if (!lz_write_ext_len(dst, &op, dst_cap, lit_len - (isize)LZ_NIBBLE_MAX)) return 0;
    } else {
        dst[tok_pos] = (u8)((u32)lit_len << (u32)LZ_NIBBLE_SHIFT);
    }
    if (lit_len > dst_cap - op) return 0;
    if (lit_len > 0) mem_copy(dst + op, lit, (usize)lit_len);
    op += lit_len;
    *io_op = op;
    if (out_tok_pos) *out_tok_pos = tok_pos;
    return 1;
}

static inline isize lz_compress(const u8 *src, isize src_len, u8 *dst, isize dst_cap, Arena *scratch) {
    if (src_len <= 0 || !src || !dst || dst_cap <= 0) return 0;

    isize ip = 0;
    isize anchor = 0;
    isize op = 0;

    if (scratch && src_len >= (isize)LZ_MFLIMIT) {
        ArenaTemp tmp = arena_temp_begin(scratch);
        i32 *ht = arena_push_raw(scratch, i32, LZ_HASH_SIZE);
        for (isize i = 0; i < (isize)LZ_HASH_SIZE; ++i) ht[i] = IDX_NONE;

        isize match_limit = src_len - (isize)LZ_LAST_LITERALS;
        isize mflimit = src_len - (isize)LZ_MFLIMIT;
        ht[lz_hash4(src)] = 0;
        ip = 1;

        for (;;) {
            isize ref = IDX_NONE;
            for (;;) {
                if (ip > mflimit) goto emit_last;
                u32 h = lz_hash4(src + ip);
                ref = (isize)ht[h];
                if (ip <= (isize)I32_MAX) ht[h] = (i32)ip;
                if (ref >= 0 && (ip - ref) <= (isize)LZ_MAX_DIST &&
                    lz_read_u32(src + ref) == lz_read_u32(src + ip)) {
                    break;
                }
                ip += 1 + ((ip - anchor) >> LZ_STEP_SHIFT);
            }

            while (ip > anchor && ref > 0 && src[ip - 1] == src[ref - 1]) {
                ip--;
                ref--;
            }

            isize tok_pos = 0;
            if (!lz_emit_literals(dst, &op, dst_cap, src + anchor, ip - anchor, &tok_pos)) {
                arena_temp_end(tmp);
                return 0;
            }

            u32 dist = (u32)(ip - ref);
            if (op > dst_cap - (isize)LZ_OFF_BYTES) {
                arena_temp_end(tmp);
                return 0;
            }
            dst[op++] = (u8)(dist & (u32)BYTE_MASK);
            dst[op++] = (u8)((dist >> (u32)LZ_SHIFT_1) & (u32)BYTE_MASK);

            isize mlen = (isize)LZ_MIN_MATCH;
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
            while (ip + mlen + (isize)LZ_U64_BYTES <= match_limit) {
                u64 diff = lz_read_u64(src + ref + mlen) ^ lz_read_u64(src + ip + mlen);
                if (diff != 0ull) {
                    mlen += (isize)(lz_ctz64(diff) >> (u32)LZ_BYTE_SHIFT_BITS);
                    break;
                }
                mlen += (isize)LZ_U64_BYTES;
            }
#endif
            while (ip + mlen < match_limit && src[ref + mlen] == src[ip + mlen]) mlen++;

            isize ml_code = mlen - (isize)LZ_MIN_MATCH;
            if (ml_code >= (isize)LZ_NIBBLE_MAX) {
                dst[tok_pos] |= (u8)LZ_NIBBLE_MAX;
                if (!lz_write_ext_len(dst, &op, dst_cap, ml_code - (isize)LZ_NIBBLE_MAX)) {
                    arena_temp_end(tmp);
                    return 0;
                }
            } else {
                dst[tok_pos] |= (u8)ml_code;
            }

            ip += mlen;
            anchor = ip;
            if (ip <= mflimit && ip >= (isize)LZ_BACK_STEP && ip - (isize)LZ_BACK_STEP <= (isize)I32_MAX) {
                ht[lz_hash4(src + ip - (isize)LZ_BACK_STEP)] = (i32)(ip - (isize)LZ_BACK_STEP);
            }
        }

emit_last:
        arena_temp_end(tmp);
    }

    if (!lz_emit_literals(dst, &op, dst_cap, src + anchor, src_len - anchor, 0)) return 0;
    return op;
}

static inline isize lz_decompress(const u8 *src, isize src_len, u8 *dst, isize dst_cap) {
    if (src_len < 0 || dst_cap < 0) return IDX_NONE;
    if (src_len == 0) return 0;
    if (!src || (dst_cap > 0 && !dst)) return IDX_NONE;

    isize ip = 0;
    isize op = 0;
    while (ip < src_len) {
        u8 tok = src[ip++];
        isize lit_len = (isize)(tok >> (u32)LZ_NIBBLE_SHIFT);
        if (lit_len == (isize)LZ_NIBBLE_MAX && !lz_read_ext_len(src, src_len, &ip, &lit_len)) {
            return IDX_NONE;
        }
        if (lit_len > src_len - ip || lit_len > dst_cap - op) return IDX_NONE;
        if (lit_len > 0) mem_copy(dst + op, src + ip, (usize)lit_len);
        ip += lit_len;
        op += lit_len;

        if (ip >= src_len) {
            return ((tok & (u8)LZ_NIBBLE_MAX) == 0u) ? op : (isize)IDX_NONE;
        }

        if (src_len - ip < (isize)LZ_OFF_BYTES) return IDX_NONE;
        isize offset = (isize)((u32)src[ip] | ((u32)src[ip + 1] << (u32)LZ_SHIFT_1));
        ip += (isize)LZ_OFF_BYTES;
        if (offset <= 0 || offset > op) return IDX_NONE;

        isize mlen = (isize)(tok & (u8)LZ_NIBBLE_MAX);
        if (mlen == (isize)LZ_NIBBLE_MAX && !lz_read_ext_len(src, src_len, &ip, &mlen)) {
            return IDX_NONE;
        }
        if (mlen > ISIZE_MAX - (isize)LZ_MIN_MATCH) return IDX_NONE;
        mlen += (isize)LZ_MIN_MATCH;
        if (mlen > dst_cap - op) return IDX_NONE;

        isize ref = op - offset;
        if (offset >= mlen) {
            mem_copy(dst + op, dst + ref, (usize)mlen);
        } else {
            for (isize i = 0; i < mlen; ++i) dst[op + i] = dst[ref + i];
        }
        op += mlen;
    }
    return op;
}
