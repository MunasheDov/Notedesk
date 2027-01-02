#pragma once

/*
 * Unified Freestanding C11 Base Layer (Chris Wellons / Casey Muratori / FastC style).
 * Zero libc headers (only compiler <stdarg.h>), zero OS headers, zero app-domain types.
 * Portable across Linux LP64 and Win64 LLP64 (never uses `long` outside base.h typedefs).
 */

#include <stdarg.h>

#if defined(__MINGW32__) && !defined(__clang__)
#define BASE_PRINTF(fmt_idx, arg_idx) __attribute__((format(gnu_printf, fmt_idx, arg_idx)))
#elif defined(__clang__) || defined(__GNUC__)
#define BASE_PRINTF(fmt_idx, arg_idx) __attribute__((format(printf, fmt_idx, arg_idx)))
#else
#define BASE_PRINTF(fmt_idx, arg_idx)
#endif

#define BASE_TRAP()               __builtin_trap()
#define BASE_ASSERT(cond)         do { if (!(cond)) BASE_TRAP(); } while (0)
#define BASE_STATIC_ASSERT(c, m)  _Static_assert((c), m)

typedef signed char        i8;
typedef signed short       i16;
typedef signed int         i32;
typedef signed long long   i64;
typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef float              f32;
typedef double             f64;
typedef i32                b32;

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
typedef i32                isize;
typedef u32                usize;
typedef u32                uptr;
#elif defined(__LP64__)
typedef signed long        isize;
typedef unsigned long      usize;
typedef unsigned long      uptr;
#else
typedef signed long long   isize;
typedef unsigned long long usize;
typedef unsigned long long uptr;
#endif

BASE_STATIC_ASSERT(sizeof(i8)  == 1 && sizeof(u8)  == 1, "8-bit integer size mismatch");
BASE_STATIC_ASSERT(sizeof(i16) == 2 && sizeof(u16) == 2, "16-bit integer size mismatch");
BASE_STATIC_ASSERT(sizeof(i32) == 4 && sizeof(u32) == 4, "32-bit integer size mismatch");
BASE_STATIC_ASSERT(sizeof(i64) == 8 && sizeof(u64) == 8, "64-bit integer size mismatch");
BASE_STATIC_ASSERT(sizeof(usize) == sizeof(void *),      "usize must match pointer width");
BASE_STATIC_ASSERT(sizeof(isize) == sizeof(void *),      "isize must match pointer width");

static const i32   I32_MAX   = 0x7fffffff;
static const i32   I32_MIN   = (-0x7fffffff - 1);
static const i64   I64_MAX   = 0x7fffffffffffffffll;
static const i64   I64_MIN   = (-0x7fffffffffffffffll - 1);
static const u64   U64_MAX   = 0xffffffffffffffffull;
static const isize ISIZE_MAX = (isize)(~((usize)0) >> 1);
static const usize USIZE_MAX = ~(usize)0;

#define countof(a) ((isize)(sizeof(a) / sizeof(*(a))))
#define KB(n)      ((isize)(n) << 10)
#define MB(n)      ((isize)(n) << 20)
#define GB(n)      ((isize)(n) << 30)

/* ---- Universal Named Sentinels & Shared Protocol/Buffer Constants ---- */
enum {
    IDX_NIL           = 0,    /* 1-based / slot-0-is-nil pool or handle sentinel */
    IDX_NONE          = -1,   /* 0-based invalid / not-found array index sentinel */
    HANDLE_NIL        = 0,
    BYTE_MASK         = 0xFF,
    RGBA_MAX          = 255,
    ASCII_SPACE       = 0x20,
    ASCII_DEL         = 0x7F,
    HTTP_OK                  = 200,
    HTTP_PARTIAL_CONTENT     = 206,
    HTTP_NOT_MODIFIED        = 304,
    HTTP_BAD_REQUEST       = 400,
    HTTP_NOT_FOUND         = 404,
    HTTP_TOO_MANY_REQUESTS   = 429,
    HTTP_SERVICE_UNAVAILABLE = 503,
    URL_CAP           = 512,
    PATH_CAP          = 512,
    LM_CAP            = 96,
    ERR_CAP           = 128,
};

/* ---- Platform Memory Boundary (implemented in platform/ or tool entry point) ---- */

void *os_mem_alloc(usize size);
void *os_mem_calloc(usize count, usize elem_size);
void *os_mem_realloc(void *ptr, usize size);
void  os_mem_free(void *ptr);

/* ---- Typed Scalar Math (zero macro double-evaluation bugs) ---- */

static inline i32   i32_min(i32 a, i32 b) { return a < b ? a : b; }
static inline i32   i32_max(i32 a, i32 b) { return a > b ? a : b; }
static inline i32   i32_clamp(i32 lo, i32 x, i32 hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline i32   i32_abs(i32 x) { return x < 0 ? -x : x; }

static inline i64   i64_min(i64 a, i64 b) { return a < b ? a : b; }
static inline i64   i64_max(i64 a, i64 b) { return a > b ? a : b; }
static inline i64   i64_clamp(i64 lo, i64 x, i64 hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline i64   i64_abs(i64 x) { return x < 0 ? -x : x; }

static inline isize isize_min(isize a, isize b) { return a < b ? a : b; }
static inline isize isize_max(isize a, isize b) { return a > b ? a : b; }
static inline isize isize_clamp(isize lo, isize x, isize hi) { return x < lo ? lo : (x > hi ? hi : x); }

static inline u32   u32_min(u32 a, u32 b) { return a < b ? a : b; }
static inline u32   u32_max(u32 a, u32 b) { return a > b ? a : b; }
static inline u64   u64_min(u64 a, u64 b) { return a < b ? a : b; }
static inline u64   u64_max(u64 a, u64 b) { return a > b ? a : b; }
static inline usize usize_min(usize a, usize b) { return a < b ? a : b; }
static inline usize usize_max(usize a, usize b) { return a > b ? a : b; }

static inline f32   f32_min(f32 a, f32 b) { return a < b ? a : b; }
static inline f32   f32_max(f32 a, f32 b) { return a > b ? a : b; }
static inline f32   f32_clamp(f32 lo, f32 x, f32 hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline f32   f32_abs(f32 x) { return x < 0.0f ? -x : x; }

static inline f64   f64_min(f64 a, f64 b) { return a < b ? a : b; }
static inline f64   f64_max(f64 a, f64 b) { return a > b ? a : b; }
static inline f64   f64_clamp(f64 lo, f64 x, f64 hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline f64   f64_abs(f64 x) { return x < 0.0 ? -x : x; }

static const f32 F32_INT_LIMIT = 8388608.0f; /* 2^23: all f32 with |x| >= 2^23 are exact integers */

static inline f32 f32_floor(f32 x) {
    if (!(x > -F32_INT_LIMIT && x < F32_INT_LIMIT)) return x;
    i64 i = (i64)x;
    return (x < (f32)i) ? (f32)(i - 1) : (f32)i;
}

static inline f32 f32_ceil(f32 x) {
    if (!(x > -F32_INT_LIMIT && x < F32_INT_LIMIT)) return x;
    i64 i = (i64)x;
    return (x > (f32)i) ? (f32)(i + 1) : (f32)i;
}

/* ---- Freestanding Memory Primitives ---- */

static inline void mem_zero(void *dst, usize n) {
    u8 *p = (u8 *)dst;
    for (usize i = 0; i < n; ++i) p[i] = 0;
}

static inline void mem_set(void *dst, u8 val, usize n) {
    u8 *p = (u8 *)dst;
    for (usize i = 0; i < n; ++i) p[i] = val;
}

static inline void mem_copy(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (usize i = 0; i < n; ++i) d[i] = s[i];
}

static inline void mem_move(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d < s) {
        for (usize i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (usize i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
}

static inline b32 mem_eq(const void *a, const void *b, usize n) {
    const u8 *pa = (const u8 *)a;
    const u8 *pb = (const u8 *)b;
    for (usize i = 0; i < n; ++i) {
        if (pa[i] != pb[i]) return 0;
    }
    return 1;
}

static inline i32 mem_cmp(const void *a, const void *b, usize n) {
    const u8 *pa = (const u8 *)a;
    const u8 *pb = (const u8 *)b;
    for (usize i = 0; i < n; ++i) {
        if (pa[i] != pb[i]) return (i32)pa[i] - (i32)pb[i];
    }
    return 0;
}

/* ---- Chunked Bump Arena (bulk / scoped lifetimes, zero fragmentation, auto-grows) ---- */

typedef struct ArenaChunk ArenaChunk;
struct ArenaChunk {
    ArenaChunk *prev;
    isize       cap;
    isize       used;
    u8         *data;
};

typedef struct {
    u8         *base;
    u8         *beg;
    u8         *end;
    ArenaChunk *cur;
    isize       default_chunk;
    b32         owns_mem;
    i32         temp_count;
} Arena;

typedef struct {
    Arena      *arena;
    ArenaChunk *saved_cur;
    u8         *saved_beg;
} ArenaTemp;

enum {
    ARENA_ALIGN_MASK   = 15u,
    ARENA_MIN_CHUNK_KB = 64,
    ARENA_CHUNK_PAD    = 64,
};

static inline ArenaChunk *arena_chunk_new(isize cap) {
    isize hdr = (isize)((sizeof(ArenaChunk) + ARENA_ALIGN_MASK) & ~(usize)ARENA_ALIGN_MASK);
    if (cap <= 0 || cap > ISIZE_MAX - hdr) BASE_TRAP();
    u8 *mem = (u8 *)os_mem_alloc((usize)(hdr + cap));
    if (!mem) BASE_TRAP();
    ArenaChunk *ch = (ArenaChunk *)mem;
    ch->prev = 0;
    ch->cap  = cap;
    ch->used = 0;
    ch->data = mem + hdr;
    return ch;
}

static inline Arena arena_create(isize capacity) {
    Arena a = {0};
    if (capacity <= 0) return a;
    ArenaChunk *ch = arena_chunk_new(capacity);
    a.base = ch->data;
    a.beg  = ch->data;
    a.end  = ch->data + capacity;
    a.cur  = ch;
    a.default_chunk = capacity;
    a.owns_mem = 1;
    return a;
}

static inline Arena arena_from_buffer(void *buf, isize capacity) {
    Arena a = {0};
    a.base = (u8 *)buf;
    a.beg  = (u8 *)buf;
    a.end  = (u8 *)buf + capacity;
    a.cur  = 0;
    a.default_chunk = capacity;
    a.owns_mem = 0;
    return a;
}

static inline void arena_destroy(Arena *a) {
    if (a && a->owns_mem) {
        ArenaChunk *ch = a->cur;
        while (ch) {
            ArenaChunk *prev = ch->prev;
            os_mem_free(ch);
            ch = prev;
        }
    }
    if (a) {
        Arena z = {0};
        *a = z;
    }
}

static inline void arena_reset(Arena *a) {
    if (!a) return;
    if (a->owns_mem && a->cur) {
        while (a->cur->prev) {
            ArenaChunk *prev = a->cur->prev;
            os_mem_free(a->cur);
            a->cur = prev;
        }
        a->base = a->cur->data;
        a->beg  = a->cur->data;
        a->end  = a->cur->data + a->cur->cap;
        a->cur->used = 0;
    } else {
        a->beg = a->base;
    }
}

static inline isize arena_used(const Arena *a) {
    if (!a) return 0;
    isize total = (isize)(a->beg - a->base);
    if (a->owns_mem && a->cur) {
        for (ArenaChunk *ch = a->cur->prev; ch; ch = ch->prev) total += ch->used;
    }
    return total;
}

static inline isize arena_capacity(const Arena *a) {
    if (!a) return 0;
    if (a->owns_mem && a->cur) {
        isize total = 0;
        for (ArenaChunk *ch = a->cur; ch; ch = ch->prev) total += ch->cap;
        return total;
    }
    return (isize)(a->end - a->base);
}

static inline isize arena_avail(const Arena *a) {
    return a ? (isize)(a->end - a->beg) : 0;
}

static inline void *arena_alloc_aligned(Arena *a, isize elem_size, isize count, isize align, b32 zero) {
    BASE_ASSERT(a && elem_size > 0 && count >= 0 && align > 0 && (align & (align - 1)) == 0);
    if (count == 0) return 0;
    if (count > ISIZE_MAX / elem_size) BASE_TRAP();
    isize bytes = count * elem_size;
    isize pad = (isize)((-(uptr)a->beg) & (uptr)(align - 1));
    isize avail = (isize)(a->end - a->beg);
    if (avail < pad || bytes > avail - pad) {
        if (!a->owns_mem) BASE_TRAP();
        if (align > ISIZE_MAX - ARENA_CHUNK_PAD ||
            bytes > ISIZE_MAX - (align + ARENA_CHUNK_PAD)) {
            BASE_TRAP();
        }
        isize next_cap = isize_max(a->default_chunk > 0 ? a->default_chunk : KB(ARENA_MIN_CHUNK_KB),
                                   bytes + align + ARENA_CHUNK_PAD);
        if (a->cur) a->cur->used = (isize)(a->beg - a->base);
        ArenaChunk *ch = arena_chunk_new(next_cap);
        ch->prev = a->cur;
        a->cur  = ch;
        a->base = ch->data;
        a->beg  = ch->data;
        a->end  = ch->data + ch->cap;
        pad = (isize)((-(uptr)a->beg) & (uptr)(align - 1));
    }
    void *r = a->beg + pad;
    a->beg += pad + bytes;
    if (zero) mem_zero(r, (usize)bytes);
    return r;
}

#define arena_push(a, T, n)     ((T *)arena_alloc_aligned((a), (isize)sizeof(T), (isize)(n), (isize)_Alignof(T), 1))
#define arena_push_raw(a, T, n) ((T *)arena_alloc_aligned((a), (isize)sizeof(T), (isize)(n), (isize)_Alignof(T), 0))
#define arena_new(a, T)         arena_push((a), T, 1)

static inline ArenaTemp arena_temp_begin(Arena *a) {
    a->temp_count++;
    ArenaTemp t = { a, a->cur, a->beg };
    return t;
}

static inline void arena_temp_end(ArenaTemp t) {
    Arena *a = t.arena;
    if (a->temp_count > 0) a->temp_count--;
    if (a->owns_mem) {
        while (a->cur && a->cur != t.saved_cur) {
            ArenaChunk *prev = a->cur->prev;
            os_mem_free(a->cur);
            a->cur = prev;
        }
        if (a->cur) {
            a->base = a->cur->data;
            a->end  = a->cur->data + a->cur->cap;
        }
    }
    a->beg = t.saved_beg;
}

static inline void arena_temp_commit(ArenaTemp t) {
    if (t.arena && t.arena->temp_count > 0) t.arena->temp_count--;
}

/* ---- Thread-Local Alternating Scratch Arena Pair (Eliminates Arena Coloring & Large Stacks) ---- */

enum {
    BASE_SCRATCH_COUNT    = 2,
    BASE_SCRATCH_ARENA_KB = 64,
};

Arena *os_scratch_pool(void);    /* Returns this thread's Arena[BASE_SCRATCH_COUNT] pair */
void   os_scratch_release(void); /* Frees this thread's scratch arenas (thread exit / shutdown) */

static inline ArenaTemp scratch_begin(Arena *const *conflicts, isize conflict_count) {
    Arena *pool = os_scratch_pool();
    if (!pool) BASE_TRAP();
    Arena *chosen = 0;
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) {
        b32 clash = 0;
        for (isize c = 0; c < conflict_count; ++c) {
            if (conflicts && conflicts[c] == &pool[i]) {
                clash = 1;
                break;
            }
        }
        if (!clash) {
            chosen = &pool[i];
            break;
        }
    }
    if (!chosen) BASE_TRAP();
    if (!chosen->cur) *chosen = arena_create(KB(BASE_SCRATCH_ARENA_KB));
    return arena_temp_begin(chosen);
}

static inline void scratch_end(ArenaTemp scratch) {
    arena_temp_end(scratch);
}

static inline void scratch_trim_idle(void) {
    Arena *pool = os_scratch_pool();
    if (!pool) return;
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) {
        if (pool[i].cur && pool[i].temp_count == 0) {
            arena_destroy(&pool[i]);
        }
    }
}

/* ---- Fast Non-Cryptographic Hashes (FNV-1a / SplitMix64) ---- */

static const u64 FNV1A_64_OFFSET     = 0xcbf29ce484222325ull;
static const u64 FNV1A_64_PRIME      = 0x100000001b3ull;
static const u64 MURMUR3_MIX1        = 0xff51afd7ed558ccdull;
static const u64 MURMUR3_MIX2        = 0xc4ceb9fe1a85ec53ull;
static const i32 MURMUR3_SHIFT       = 33;
static const u64 SPLITMIX64_INC      = 0x9e3779b97f4a7c15ull;
static const u64 SPLITMIX64_MIX1     = 0xbf58476d1ce4e5b9ull;
static const u64 SPLITMIX64_MIX2     = 0x94d049bb133111ebull;
static const i32 SPLITMIX64_SHIFT1   = 30;
static const i32 SPLITMIX64_SHIFT2   = 27;
static const i32 SPLITMIX64_SHIFT3   = 31;

static inline u64 hash64_bytes_seed(const void *ptr, isize len, u64 seed) {
    const u8 *p = (const u8 *)ptr;
    u64 h = seed;
    for (isize i = 0; i < len; ++i) {
        h ^= (u64)p[i];
        h *= FNV1A_64_PRIME;
    }
    h ^= h >> MURMUR3_SHIFT;
    h *= MURMUR3_MIX1;
    h ^= h >> MURMUR3_SHIFT;
    h *= MURMUR3_MIX2;
    h ^= h >> MURMUR3_SHIFT;
    return h;
}

static inline u64 hash64_bytes(const void *ptr, isize len) {
    return hash64_bytes_seed(ptr, len, FNV1A_64_OFFSET);
}

static inline u64 hash64_u64(u64 x) {
    x += SPLITMIX64_INC;
    x = (x ^ (x >> SPLITMIX64_SHIFT1)) * SPLITMIX64_MIX1;
    x = (x ^ (x >> SPLITMIX64_SHIFT2)) * SPLITMIX64_MIX2;
    return x ^ (x >> SPLITMIX64_SHIFT3);
}

/* ---- UTF-8 Decoding & Encoding ---- */

enum {
    UTF8_ASCII_LIMIT  = 0x80u,
    UTF8_CONT_MASK    = 0xC0u,
    UTF8_CONT_TAG     = 0x80u,
    UTF8_CONT_VAL     = 0x3Fu,
    UTF8_LEAD2_MASK   = 0xE0u,
    UTF8_LEAD2_TAG    = 0xC0u,
    UTF8_LEAD2_VAL    = 0x1Fu,
    UTF8_LEAD3_MASK   = 0xF0u,
    UTF8_LEAD3_TAG    = 0xE0u,
    UTF8_LEAD3_VAL    = 0x0Fu,
    UTF8_LEAD4_MASK   = 0xF8u,
    UTF8_LEAD4_TAG    = 0xF0u,
    UTF8_LEAD4_VAL    = 0x07u,
    UTF8_SHIFT_1      = 6,
    UTF8_SHIFT_2      = 12,
    UTF8_SHIFT_3      = 18,
    UTF8_LEN_2        = 2,
    UTF8_LEN_3        = 3,
    UTF8_LEN_4        = 4,
    UTF8_MIN_2        = 0x80u,
    UTF8_MIN_3        = 0x800u,
    UTF8_MIN_4        = 0x10000u,
    UTF8_SURR_LO      = 0xD800u,
    UTF8_SURR_HI      = 0xDFFFu,
    UTF8_MAX_CP       = 0x10FFFFu,
    UTF8_REPLACEMENT  = 0xFFFDu,
};

static inline u32 utf8_next(const u8 **pp, const u8 *end) {
    const u8 *p = *pp;
    if (p >= end) return 0;
    u8 c = *p++;
    if (c < UTF8_ASCII_LIMIT) {
        *pp = p;
        return c;
    }
    if ((c & UTF8_LEAD2_MASK) == UTF8_LEAD2_TAG && p < end && (p[0] & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
        u32 cp = ((u32)(c & UTF8_LEAD2_VAL) << UTF8_SHIFT_1) | (u32)(p[0] & UTF8_CONT_VAL);
        *pp = p + 1;
        return cp >= UTF8_MIN_2 ? cp : UTF8_REPLACEMENT;
    }
    if ((c & UTF8_LEAD3_MASK) == UTF8_LEAD3_TAG && p + 1 < end &&
        (p[0] & UTF8_CONT_MASK) == UTF8_CONT_TAG && (p[1] & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
        u32 cp = ((u32)(c & UTF8_LEAD3_VAL) << UTF8_SHIFT_2) |
                 ((u32)(p[0] & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(p[1] & UTF8_CONT_VAL);
        *pp = p + 2;
        return (cp >= UTF8_MIN_3 && (cp < UTF8_SURR_LO || cp > UTF8_SURR_HI)) ? cp : UTF8_REPLACEMENT;
    }
    if ((c & UTF8_LEAD4_MASK) == UTF8_LEAD4_TAG && p + 2 < end &&
        (p[0] & UTF8_CONT_MASK) == UTF8_CONT_TAG && (p[1] & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
        (p[2] & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
        u32 cp = ((u32)(c & UTF8_LEAD4_VAL) << UTF8_SHIFT_3) |
                 ((u32)(p[0] & UTF8_CONT_VAL) << UTF8_SHIFT_2) |
                 ((u32)(p[1] & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(p[2] & UTF8_CONT_VAL);
        *pp = p + UTF8_LEN_3;
        return (cp >= UTF8_MIN_4 && cp <= UTF8_MAX_CP) ? cp : UTF8_REPLACEMENT;
    }
    *pp = p;
    return UTF8_REPLACEMENT;
}

static inline isize utf8_encode(u32 cp, u8 out[UTF8_LEN_4]) {
    if ((cp >= UTF8_SURR_LO && cp <= UTF8_SURR_HI) || cp > UTF8_MAX_CP) {
        cp = UTF8_REPLACEMENT;
    }
    if (cp < UTF8_ASCII_LIMIT) {
        out[0] = (u8)cp;
        return 1;
    }
    if (cp < UTF8_MIN_3) {
        out[0] = (u8)(UTF8_LEAD2_TAG | (cp >> UTF8_SHIFT_1));
        out[1] = (u8)(UTF8_CONT_TAG | (cp & UTF8_CONT_VAL));
        return UTF8_LEN_2;
    }
    if (cp < UTF8_MIN_4) {
        out[0] = (u8)(UTF8_LEAD3_TAG | (cp >> UTF8_SHIFT_2));
        out[1] = (u8)(UTF8_CONT_TAG | ((cp >> UTF8_SHIFT_1) & UTF8_CONT_VAL));
        out[2] = (u8)(UTF8_CONT_TAG | (cp & UTF8_CONT_VAL));
        return UTF8_LEN_3;
    }
    out[0] = (u8)(UTF8_LEAD4_TAG | (cp >> UTF8_SHIFT_3));
    out[1] = (u8)(UTF8_CONT_TAG | ((cp >> UTF8_SHIFT_2) & UTF8_CONT_VAL));
    out[2] = (u8)(UTF8_CONT_TAG | ((cp >> UTF8_SHIFT_1) & UTF8_CONT_VAL));
    out[UTF8_LEN_3] = (u8)(UTF8_CONT_TAG | (cp & UTF8_CONT_VAL));
    return UTF8_LEN_4;
}

#include "base_handle.h"
