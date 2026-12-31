#pragma once

/*
 * app/note_doc_simd.h — SSE2-Accelerated Line-Break Counting & Scanning (Pure C11).
 *
 * Included by app/note_doc.c right after doc_is_break_at.
 * Bit-exact with doc_is_break_at across LF, CRLF, CR, mixed, and 16-byte/piece boundaries.
 * Zero libc/POSIX headers; Win64 -nostdlib safe (no __popcountsi2 dependency).
 */

#if defined(__SSE2__)
#include <emmintrin.h>

enum {
    DOC_SIMD_LANE     = 16,
    DOC_SIMD_HALF     = 8,
    DOC_SIMD_UNROLL4  = 64,
    DOC_SIMD_OFF1     = 16,
    DOC_SIMD_OFF2     = 32,
    DOC_SIMD_OFF3     = 48,
    DOC_SIMD_LAST_IDX = 15,
    DOC_SIMD_TOP_MASK = 0x8000u,
    DOC_U32_TOP_BIT   = 31u,
    DOC_SWAR_M1       = 0x5555u,
    DOC_SWAR_M2       = 0x3333u,
    DOC_SWAR_M4       = 0x0F0Fu,
    DOC_SWAR_S2       = 2u,
    DOC_SWAR_S4       = 4u,
    DOC_SWAR_S8       = 8u,
    DOC_SWAR_LOW      = 0x3Fu,
};

static inline i32 doc_simd_popcnt16(u32 m) {
#if defined(__POPCNT__) && (defined(__GNUC__) || defined(__clang__))
    return (i32)__builtin_popcount(m);
#else
    m = m - ((m >> 1u) & (u32)DOC_SWAR_M1);
    m = (m & (u32)DOC_SWAR_M2) + ((m >> (u32)DOC_SWAR_S2) & (u32)DOC_SWAR_M2);
    m = (m + (m >> (u32)DOC_SWAR_S4)) & (u32)DOC_SWAR_M4;
    return (i32)((m + (m >> (u32)DOC_SWAR_S8)) & (u32)DOC_SWAR_LOW);
#endif
}

static inline i32 doc_simd_ctz16(u32 m) {
#if defined(__GNUC__) || defined(__clang__)
    return (i32)__builtin_ctz(m);
#else
    i32 n = 0;
    while ((m & 1u) == 0u) {
        m >>= 1u;
        n++;
    }
    return n;
#endif
}

static inline i32 doc_simd_msb16(u32 m) {
#if defined(__GNUC__) || defined(__clang__)
    return (i32)((u32)DOC_U32_TOP_BIT - (u32)__builtin_clz(m));
#else
    i32 n = 0;
    while (m > 1u) {
        m >>= 1u;
        n++;
    }
    return n;
#endif
}

static inline u32 doc_simd_break_mask16(const u8 *buf, i64 len, i64 k, b32 next_is_lf,
                                        __m128i v_lf, __m128i v_cr) {
    __m128i v = _mm_loadu_si128((const __m128i *)(buf + k));
    u32 lf_m = (u32)_mm_movemask_epi8(_mm_cmpeq_epi8(v, v_lf));
    u32 cr_m = (u32)_mm_movemask_epi8(_mm_cmpeq_epi8(v, v_cr));
    if (cr_m == 0u) return lf_m;
    b32 after_lf = (k + DOC_SIMD_LANE < len) ? (buf[k + DOC_SIMD_LANE] == '\n') : next_is_lf;
    u32 fol_lf = (lf_m >> 1u) | (after_lf ? (u32)DOC_SIMD_TOP_MASK : 0u);
    return lf_m | (cr_m & ~fol_lf);
}
#endif

static i64 doc_count_breaks_simd(const u8 *buf, i64 len, b32 next_is_lf) {
    i64 cnt = 0;
    i64 i = 0;
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    __m128i v_zero = _mm_setzero_si128();

    for (; i + DOC_SIMD_UNROLL4 <= len; i += DOC_SIMD_UNROLL4) {
        __m128i v0 = _mm_loadu_si128((const __m128i *)(buf + i));
        __m128i v1 = _mm_loadu_si128((const __m128i *)(buf + i + DOC_SIMD_OFF1));
        __m128i v2 = _mm_loadu_si128((const __m128i *)(buf + i + DOC_SIMD_OFF2));
        __m128i v3 = _mm_loadu_si128((const __m128i *)(buf + i + DOC_SIMD_OFF3));
        __m128i cr_any = _mm_or_si128(
            _mm_or_si128(_mm_cmpeq_epi8(v0, v_cr), _mm_cmpeq_epi8(v1, v_cr)),
            _mm_or_si128(_mm_cmpeq_epi8(v2, v_cr), _mm_cmpeq_epi8(v3, v_cr)));
        if (_mm_movemask_epi8(cr_any) == 0) {
            __m128i s = _mm_sub_epi8(v_zero, _mm_cmpeq_epi8(v0, v_lf));
            s = _mm_sub_epi8(s, _mm_cmpeq_epi8(v1, v_lf));
            s = _mm_sub_epi8(s, _mm_cmpeq_epi8(v2, v_lf));
            s = _mm_sub_epi8(s, _mm_cmpeq_epi8(v3, v_lf));
            __m128i sad = _mm_sad_epu8(s, v_zero);
            cnt += (i64)_mm_cvtsi128_si32(sad) +
                   (i64)_mm_cvtsi128_si32(_mm_srli_si128(sad, DOC_SIMD_HALF));
        } else {
            cnt += (i64)doc_simd_popcnt16(doc_simd_break_mask16(buf, len, i, next_is_lf, v_lf, v_cr));
            cnt += (i64)doc_simd_popcnt16(doc_simd_break_mask16(buf, len, i + DOC_SIMD_OFF1, next_is_lf, v_lf, v_cr));
            cnt += (i64)doc_simd_popcnt16(doc_simd_break_mask16(buf, len, i + DOC_SIMD_OFF2, next_is_lf, v_lf, v_cr));
            cnt += (i64)doc_simd_popcnt16(doc_simd_break_mask16(buf, len, i + DOC_SIMD_OFF3, next_is_lf, v_lf, v_cr));
        }
    }
    for (; i + DOC_SIMD_LANE <= len; i += DOC_SIMD_LANE) {
        u32 br_m = doc_simd_break_mask16(buf, len, i, next_is_lf, v_lf, v_cr);
        if (br_m != 0u) cnt += (i64)doc_simd_popcnt16(br_m);
    }
#endif
    for (; i < len; ++i) {
        if (doc_is_break_at(buf, len, i, next_is_lf)) cnt++;
    }
    return cnt;
}

static i64 doc_scan_fwd_lines_simd(const u8 *ptr, i64 len, i64 local, i64 need,
                                   b32 next_is_lf, i64 *out_seen) {
    i64 seen = 0;
    if (need <= 0 || local >= len) {
        if (out_seen) *out_seen = 0;
        return IDX_NONE;
    }
    i64 k = (local > 0) ? local : 0;
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    for (; k + DOC_SIMD_LANE <= len; k += DOC_SIMD_LANE) {
        u32 br_m = doc_simd_break_mask16(ptr, len, k, next_is_lf, v_lf, v_cr);
        if (br_m == 0u) continue;
        i64 c = (i64)doc_simd_popcnt16(br_m);
        if (seen + c < need) {
            seen += c;
            continue;
        }
        while (br_m != 0u) {
            i32 bit = doc_simd_ctz16(br_m);
            seen++;
            if (seen == need) {
                if (out_seen) *out_seen = seen;
                return k + (i64)bit;
            }
            br_m &= br_m - 1u;
        }
    }
#endif
    for (; k < len; ++k) {
        if (doc_is_break_at(ptr, len, k, next_is_lf)) {
            seen++;
            if (seen == need) {
                if (out_seen) *out_seen = seen;
                return k;
            }
        }
    }
    if (out_seen) *out_seen = seen;
    return IDX_NONE;
}

static i64 doc_scan_bwd_lines_simd(const u8 *ptr, i64 len, i64 start_k, i64 need,
                                   b32 next_is_lf, i64 *out_rem) {
    i64 rem = need;
    if (start_k >= len) start_k = len - 1;
    if (rem <= 0 || start_k < 0) {
        if (out_rem) *out_rem = rem;
        return IDX_NONE;
    }
    i64 k = start_k;
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    while (k >= DOC_SIMD_LAST_IDX) {
        i64 base = k - DOC_SIMD_LAST_IDX;
        u32 br_m = doc_simd_break_mask16(ptr, len, base, next_is_lf, v_lf, v_cr);
        if (br_m == 0u) {
            k -= DOC_SIMD_LANE;
            continue;
        }
        i64 c = (i64)doc_simd_popcnt16(br_m);
        if (c < rem) {
            rem -= c;
            k -= DOC_SIMD_LANE;
            continue;
        }
        while (br_m != 0u) {
            i32 bit = doc_simd_msb16(br_m);
            rem--;
            if (rem == 0) {
                if (out_rem) *out_rem = 0;
                return base + (i64)bit;
            }
            br_m ^= (1u << (u32)bit);
        }
    }
#endif
    for (; k >= 0; --k) {
        if (doc_is_break_at(ptr, len, k, next_is_lf)) {
            rem--;
            if (rem == 0) {
                if (out_rem) *out_rem = 0;
                return k;
            }
        }
    }
    if (out_rem) *out_rem = rem;
    return IDX_NONE;
}
