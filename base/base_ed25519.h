#pragma once

/*
 * base_ed25519.h — Freestanding Pure-C11 SHA-512 & Ed25519 Signature Verifier (RFC 8032).
 *
 * Zero libc headers, zero OS headers, zero heap allocations, Win64 -Wstack-usage=4096 safe.
 * Implements strict canonical S < L check, canonical y < p decoding, and extended
 * twisted Edwards complete point addition over GF(2^255 - 19).
 */

#include "base/base.h"

enum {
    ED_PK_BYTES           = 32,
    ED_SIG_BYTES          = 64,
    ED_SHA512_BYTES       = 64,
    ED_SHA512_BLOCK_BYTES = 128,
    ED_SHA512_PAD_LIMIT   = 112,
    ED_SHA512_STATE_N     = 8,
    ED_SHA512_ROUNDS      = 80,
    ED_SHA512_WIN         = 16,
    ED_SHA512_WIN_MASK    = 15,
    ED_FE_LIMBS           = 16,
    ED_FE_PROD_LIMBS      = 31,
    ED_FE_LIMB_BITS       = 16,
    ED_FE_LIMB_RADIX      = 65536,
    ED_FE_LIMB_MASK       = 65535,
    ED_FE_FOLD_MUL        = 38,
    ED_FE_P0_LIMB         = 0xFFED,
    ED_FE_P_MID_LIMB      = 0xFFFF,
    ED_FE_P15_LIMB        = 0x7FFF,
    ED_FE_INV_TOP_BIT     = 253,
    ED_FE_INV_SKIP_BIT    = 4,
    ED_FE_POW2523_TOP_BIT = 250,
    ED_SC_BYTES           = 32,
    ED_SC_EXT_BYTES       = 64,
    ED_SC_BITS            = 256,
    ED_SC_REDUCE_SPAN     = 20,
    ED_SC_SHIFT4          = 4,
    ED_SC_MUL16           = 16,
    ED_SC_HALF_BYTE       = 128,
    ED_BITS_PER_BYTE      = 8,
    ED_SIGN_BIT_SHIFT     = 7,
    ED_SIGN_MASK          = 0x7Fu,
    ED_HEX_NIBBLE_SH      = 4,
    ED_HEX_ALPHA_BASE     = 10,
    ED_PAD_BYTE           = 0x80u,
    ED_BYTE_LEN_SHIFT     = 3,
    ED_HI_LEN_SHIFT       = 61,
};

typedef struct {
    i32 v[ED_FE_LIMBS];
} EdFe;

typedef struct {
    EdFe x;
    EdFe y;
    EdFe z;
    EdFe t;
} EdPt;

typedef struct {
    u64   st[ED_SHA512_STATE_N];
    u8    buf[ED_SHA512_BLOCK_BYTES];
    isize buf_len;
    u64   total_lo;
    u64   total_hi;
} EdSha512;

/* ---- Hex Utility ---- */

static inline i32 ed_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + ED_HEX_ALPHA_BASE;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + ED_HEX_ALPHA_BASE;
    return IDX_NONE;
}

static inline b32 ed25519_hex_to_bytes(const char *hex, isize hex_len, u8 *out, isize out_len) {
    if (!hex || !out || out_len < 0 || hex_len != out_len * 2) return 0;
    for (isize i = 0; i < out_len; ++i) {
        i32 hi = ed_hex_nibble(hex[i * 2]);
        i32 lo = ed_hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return 0;
        out[i] = (u8)(((u32)hi << ED_HEX_NIBBLE_SH) | (u32)lo);
    }
    return 1;
}

/* ---- Pure Freestanding SHA-512 (FIPS 180-4, rolling 16-word schedule) ---- */

static inline u64 ed_rotr64(u64 x, u32 n) {
    static const u32 kWordBits = 64u;
    return (x >> n) | (x << (kWordBits - n));
}

static inline void ed_sha512_compress(u64 st[ED_SHA512_STATE_N], const u8 blk[ED_SHA512_BLOCK_BYTES]) {
    static const u64 kK[ED_SHA512_ROUNDS] = {
        0x428a2f98d728ae22ull, 0x7137449123ef65cdull, 0xb5c0fbcfec4d3b2full, 0xe9b5dba58189dbbcull,
        0x3956c25bf348b538ull, 0x59f111f1b605d019ull, 0x923f82a4af194f9bull, 0xab1c5ed5da6d8118ull,
        0xd807aa98a3030242ull, 0x12835b0145706fbeull, 0x243185be4ee4b28cull, 0x550c7dc3d5ffb4e2ull,
        0x72be5d74f27b896full, 0x80deb1fe3b1696b1ull, 0x9bdc06a725c71235ull, 0xc19bf174cf692694ull,
        0xe49b69c19ef14ad2ull, 0xefbe4786384f25e3ull, 0x0fc19dc68b8cd5b5ull, 0x240ca1cc77ac9c65ull,
        0x2de92c6f592b0275ull, 0x4a7484aa6ea6e483ull, 0x5cb0a9dcbd41fbd4ull, 0x76f988da831153b5ull,
        0x983e5152ee66dfabull, 0xa831c66d2db43210ull, 0xb00327c898fb213full, 0xbf597fc7beef0ee4ull,
        0xc6e00bf33da88fc2ull, 0xd5a79147930aa725ull, 0x06ca6351e003826full, 0x142929670a0e6e70ull,
        0x27b70a8546d22ffcull, 0x2e1b21385c26c926ull, 0x4d2c6dfc5ac42aedull, 0x53380d139d95b3dfull,
        0x650a73548baf63deull, 0x766a0abb3c77b2a8ull, 0x81c2c92e47edaee6ull, 0x92722c851482353bull,
        0xa2bfe8a14cf10364ull, 0xa81a664bbc423001ull, 0xc24b8b70d0f89791ull, 0xc76c51a30654be30ull,
        0xd192e819d6ef5218ull, 0xd69906245565a910ull, 0xf40e35855771202aull, 0x106aa07032bbd1b8ull,
        0x19a4c116b8d2d0c8ull, 0x1e376c085141ab53ull, 0x2748774cdf8eeb99ull, 0x34b0bcb5e19b48a8ull,
        0x391c0cb3c5c95a63ull, 0x4ed8aa4ae3418acbull, 0x5b9cca4f7763e373ull, 0x682e6ff3d6b2b8a3ull,
        0x748f82ee5defb2fcull, 0x78a5636f43172f60ull, 0x84c87814a1f0ab72ull, 0x8cc702081a6439ecull,
        0x90befffa23631e28ull, 0xa4506cebde82bde9ull, 0xbef9a3f7b2c67915ull, 0xc67178f2e372532bull,
        0xca273eceea26619cull, 0xd186b8c721c0c207ull, 0xeada7dd6cde0eb1eull, 0xf57d4f7fee6ed178ull,
        0x06f067aa72176fbaull, 0x0a637dc5a2c898a6ull, 0x113f9804bef90daeull, 0x1b710b35131c471bull,
        0x28db77f523047d84ull, 0x32caab7b40c72493ull, 0x3c9ebe0a15c9bebcull, 0x431d67c49c100d4cull,
        0x4cc5d4becb3e42b6ull, 0x597f299cfc657e2aull, 0x5fcb6fab3ad6faecull, 0x6c44198c4a475817ull,
    };
    static const u32 kS0R1 = 1u,  kS0R2 = 8u,  kS0Sh = 7u;
    static const u32 kS1R1 = 19u, kS1R2 = 61u, kS1Sh = 6u;
    static const u32 kE0R1 = 28u, kE0R2 = 34u, kE0R3 = 39u;
    static const u32 kE1R1 = 14u, kE1R2 = 18u, kE1R3 = 41u;
    static const i32 kOff15 = 15, kOff7 = 7, kOff2 = 2;
    static const i32 kWBytes = 8;
    static const i32 kS3 = 3, kS4 = 4, kS5 = 5, kS6 = 6, kS7 = 7;

    u64 w[ED_SHA512_WIN];
    for (i32 i = 0; i < ED_SHA512_WIN; ++i) {
        u64 val = 0u;
        for (i32 b = 0; b < kWBytes; ++b) {
            val = (val << ED_BITS_PER_BYTE) | (u64)blk[i * kWBytes + b];
        }
        w[i] = val;
    }

    u64 a = st[0], b = st[1], c = st[2], d = st[kS3];
    u64 e = st[kS4], f = st[kS5], g = st[kS6], h = st[kS7];
    for (i32 i = 0; i < ED_SHA512_ROUNDS; ++i) {
        u64 wi = w[i & ED_SHA512_WIN_MASK];
        if (i >= ED_SHA512_WIN) {
            u64 w15 = w[(i - kOff15) & ED_SHA512_WIN_MASK];
            u64 w2  = w[(i - kOff2) & ED_SHA512_WIN_MASK];
            u64 s0 = ed_rotr64(w15, kS0R1) ^ ed_rotr64(w15, kS0R2) ^ (w15 >> kS0Sh);
            u64 s1 = ed_rotr64(w2, kS1R1) ^ ed_rotr64(w2, kS1R2) ^ (w2 >> kS1Sh);
            wi = wi + s0 + w[(i - kOff7) & ED_SHA512_WIN_MASK] + s1;
            w[i & ED_SHA512_WIN_MASK] = wi;
        }
        u64 e1 = ed_rotr64(e, kE1R1) ^ ed_rotr64(e, kE1R2) ^ ed_rotr64(e, kE1R3);
        u64 ch = (e & f) ^ ((~e) & g);
        u64 t1 = h + e1 + ch + kK[i] + wi;
        u64 e0 = ed_rotr64(a, kE0R1) ^ ed_rotr64(a, kE0R2) ^ ed_rotr64(a, kE0R3);
        u64 maj = (a & b) ^ (a & c) ^ (b & c);
        u64 t2 = e0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    st[0] += a;
    st[1] += b;
    st[2] += c;
    st[kS3] += d;
    st[kS4] += e;
    st[kS5] += f;
    st[kS6] += g;
    st[kS7] += h;
}

static inline void ed_sha512_init(EdSha512 *ctx) {
    static const u64 kInit[ED_SHA512_STATE_N] = {
        0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull, 0x3c6ef372fe94f82bull, 0xa54ff53a5f1d36f1ull,
        0x510e527fade682d1ull, 0x9b05688c2b3e6c1full, 0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull,
    };
    mem_copy(ctx->st, kInit, sizeof(ctx->st));
    ctx->buf_len = 0;
    ctx->total_lo = 0u;
    ctx->total_hi = 0u;
}

static inline void ed_sha512_update(EdSha512 *ctx, const u8 *data, usize len) {
    if (!data || len == 0u) return;
    u64 prev_lo = ctx->total_lo;
    ctx->total_lo += (u64)len;
    if (ctx->total_lo < prev_lo) ctx->total_hi++;

    usize off = 0u;
    if (ctx->buf_len > 0) {
        usize need = (usize)(ED_SHA512_BLOCK_BYTES - ctx->buf_len);
        usize take = usize_min(len, need);
        mem_copy(ctx->buf + ctx->buf_len, data, take);
        ctx->buf_len += (isize)take;
        off += take;
        if (ctx->buf_len == ED_SHA512_BLOCK_BYTES) {
            ed_sha512_compress(ctx->st, ctx->buf);
            ctx->buf_len = 0;
        }
    }
    while (len - off >= (usize)ED_SHA512_BLOCK_BYTES) {
        ed_sha512_compress(ctx->st, data + off);
        off += (usize)ED_SHA512_BLOCK_BYTES;
    }
    usize rem = len - off;
    if (rem > 0u) {
        mem_copy(ctx->buf, data + off, rem);
        ctx->buf_len = (isize)rem;
    }
}

static inline void ed_sha512_final(EdSha512 *ctx, u8 out[ED_SHA512_BYTES]) {
    static const i32 kWBytes = 8;
    u64 bits_lo = ctx->total_lo << ED_BYTE_LEN_SHIFT;
    u64 bits_hi = (ctx->total_hi << ED_BYTE_LEN_SHIFT) | (ctx->total_lo >> ED_HI_LEN_SHIFT);

    ctx->buf[ctx->buf_len++] = ED_PAD_BYTE;
    if (ctx->buf_len > ED_SHA512_PAD_LIMIT) {
        mem_zero(ctx->buf + ctx->buf_len, (usize)(ED_SHA512_BLOCK_BYTES - ctx->buf_len));
        ed_sha512_compress(ctx->st, ctx->buf);
        ctx->buf_len = 0;
    }
    mem_zero(ctx->buf + ctx->buf_len, (usize)(ED_SHA512_PAD_LIMIT - ctx->buf_len));
    for (i32 i = 0; i < kWBytes; ++i) {
        u32 sh = (u32)((kWBytes - 1 - i) * ED_BITS_PER_BYTE);
        ctx->buf[ED_SHA512_PAD_LIMIT + i] = (u8)((bits_hi >> sh) & BYTE_MASK);
        ctx->buf[ED_SHA512_PAD_LIMIT + kWBytes + i] = (u8)((bits_lo >> sh) & BYTE_MASK);
    }
    ed_sha512_compress(ctx->st, ctx->buf);

    for (i32 i = 0; i < ED_SHA512_STATE_N; ++i) {
        for (i32 b = 0; b < kWBytes; ++b) {
            u32 sh = (u32)((kWBytes - 1 - b) * ED_BITS_PER_BYTE);
            out[i * kWBytes + b] = (u8)((ctx->st[i] >> sh) & BYTE_MASK);
        }
    }
}

/* ---- Field Arithmetic over GF(2^255 - 19) using compact i32[16] limbs ---- */

static inline i64 ed_floor_div_pow2(i64 x, i32 shift) {
    i64 mask = ((i64)1 << (u32)shift) - 1;
    return (x >= 0) ? (x >> (u32)shift) : -(((-x) + mask) >> (u32)shift);
}

static inline void ed_fe_zero(EdFe *o) {
    mem_zero(o, sizeof(*o));
}

static inline void ed_fe_one(EdFe *o) {
    mem_zero(o, sizeof(*o));
    o->v[0] = 1;
}

static inline void ed_fe_add(EdFe *o, const EdFe *a, const EdFe *b) {
    for (i32 i = 0; i < ED_FE_LIMBS; ++i) o->v[i] = a->v[i] + b->v[i];
}

static inline void ed_fe_sub(EdFe *o, const EdFe *a, const EdFe *b) {
    for (i32 i = 0; i < ED_FE_LIMBS; ++i) o->v[i] = a->v[i] - b->v[i];
}

static inline void ed_fe_neg(EdFe *o, const EdFe *a) {
    for (i32 i = 0; i < ED_FE_LIMBS; ++i) o->v[i] = -a->v[i];
}

static inline void ed_fe_carry(i64 t[ED_FE_LIMBS]) {
    for (i32 i = 0; i < ED_FE_LIMBS - 1; ++i) {
        i64 c = ed_floor_div_pow2(t[i], ED_FE_LIMB_BITS);
        t[i] -= c * ED_FE_LIMB_RADIX;
        t[i + 1] += c;
    }
    i64 c15 = ed_floor_div_pow2(t[ED_FE_LIMBS - 1], ED_FE_LIMB_BITS);
    t[ED_FE_LIMBS - 1] -= c15 * ED_FE_LIMB_RADIX;
    t[0] += c15 * ED_FE_FOLD_MUL;
}

static inline void ed_fe_mul(EdFe *o, const EdFe *a, const EdFe *b) {
    i64 t[ED_FE_PROD_LIMBS];
    mem_zero(t, sizeof(t));
    for (i32 i = 0; i < ED_FE_LIMBS; ++i) {
        i64 ai = (i64)a->v[i];
        for (i32 j = 0; j < ED_FE_LIMBS; ++j) {
            t[i + j] += ai * (i64)b->v[j];
        }
    }
    for (i32 i = 0; i < ED_FE_LIMBS - 1; ++i) {
        t[i] += (i64)ED_FE_FOLD_MUL * t[i + ED_FE_LIMBS];
    }
    ed_fe_carry(t);
    ed_fe_carry(t);
    for (i32 i = 0; i < ED_FE_LIMBS; ++i) o->v[i] = (i32)t[i];
}

static inline void ed_fe_sq(EdFe *o, const EdFe *a) {
    ed_fe_mul(o, a, a);
}

static inline void ed_fe_pow2523(EdFe *o, const EdFe *z) {
    EdFe t = *z;
    for (i32 i = ED_FE_POW2523_TOP_BIT; i >= 0; --i) {
        ed_fe_sq(&t, &t);
        if (i != 1) ed_fe_mul(&t, &t, z);
    }
    *o = t;
}

static inline void ed_fe_inv(EdFe *o, const EdFe *z) {
    EdFe c = *z;
    for (i32 i = ED_FE_INV_TOP_BIT; i >= 0; --i) {
        ed_fe_sq(&c, &c);
        if (i != 2 && i != ED_FE_INV_SKIP_BIT) ed_fe_mul(&c, &c, z);
    }
    *o = c;
}

static inline void ed_fe_pack(u8 out[ED_PK_BYTES], const EdFe *in) {
    static const i32 kCarryPasses = 3;
    i64 t[ED_FE_LIMBS];
    for (i32 i = 0; i < ED_FE_LIMBS; ++i) t[i] = (i64)in->v[i];
    for (i32 p = 0; p < kCarryPasses; ++p) ed_fe_carry(t);

    for (i32 sub = 0; sub < 2; ++sub) {
        i64 m[ED_FE_LIMBS];
        i64 borrow = 0;
        m[0] = t[0] - ED_FE_P0_LIMB;
        if (m[0] < 0) {
            m[0] += ED_FE_LIMB_RADIX;
            borrow = 1;
        }
        for (i32 i = 1; i < ED_FE_LIMBS - 1; ++i) {
            m[i] = t[i] - ED_FE_P_MID_LIMB - borrow;
            if (m[i] < 0) {
                m[i] += ED_FE_LIMB_RADIX;
                borrow = 1;
            } else {
                borrow = 0;
            }
        }
        m[ED_FE_LIMBS - 1] = t[ED_FE_LIMBS - 1] - ED_FE_P15_LIMB - borrow;
        if (m[ED_FE_LIMBS - 1] >= 0) {
            for (i32 i = 0; i < ED_FE_LIMBS; ++i) t[i] = m[i];
        }
    }
    for (i32 i = 0; i < ED_FE_LIMBS; ++i) {
        out[i * 2] = (u8)(t[i] & BYTE_MASK);
        out[i * 2 + 1] = (u8)((t[i] >> ED_BITS_PER_BYTE) & BYTE_MASK);
    }
}

static inline b32 ed_fe_is_zero(const EdFe *a) {
    u8 b[ED_PK_BYTES];
    ed_fe_pack(b, a);
    u8 acc = 0u;
    for (i32 i = 0; i < ED_PK_BYTES; ++i) acc |= b[i];
    return acc == 0u;
}

/* ---- Curve25519 / Ed25519 Point Operations & Scalar Reduction ---- */

static inline void ed_pt_add(EdPt *out, const EdPt *p, const EdPt *q) {
    static const EdFe kD2 = {{
        0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
        0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406,
    }};
    EdFe a, b, c, d, e, f, g, h;
    ed_fe_sub(&e, &p->y, &p->x);
    ed_fe_sub(&f, &q->y, &q->x);
    ed_fe_mul(&a, &e, &f);
    ed_fe_add(&e, &p->y, &p->x);
    ed_fe_add(&f, &q->y, &q->x);
    ed_fe_mul(&b, &e, &f);
    ed_fe_mul(&c, &p->t, &q->t);
    ed_fe_mul(&c, &c, &kD2);
    ed_fe_mul(&d, &p->z, &q->z);
    ed_fe_add(&d, &d, &d);
    ed_fe_sub(&e, &b, &a);
    ed_fe_sub(&f, &d, &c);
    ed_fe_add(&g, &d, &c);
    ed_fe_add(&h, &b, &a);
    ed_fe_mul(&out->x, &e, &f);
    ed_fe_mul(&out->y, &g, &h);
    ed_fe_mul(&out->t, &e, &h);
    ed_fe_mul(&out->z, &f, &g);
}

static inline b32 ed_bytes_lt(const u8 a[ED_PK_BYTES], const u8 b[ED_PK_BYTES]) {
    for (i32 i = ED_PK_BYTES - 1; i >= 0; --i) {
        if (a[i] != b[i]) return a[i] < b[i];
    }
    return 0;
}

static inline b32 ed_pt_unpack(EdPt *out, const u8 enc[ED_PK_BYTES]) {
    static const u8 kPBytes[ED_PK_BYTES] = {
        0xed, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f,
    };
    static const EdFe kD = {{
        0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
        0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203,
    }};
    static const EdFe kSqrtM1 = {{
        0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
        0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83,
    }};

    u8 y_clean[ED_PK_BYTES];
    mem_copy(y_clean, enc, ED_PK_BYTES);
    u8 sign = (u8)(y_clean[ED_PK_BYTES - 1] >> ED_SIGN_BIT_SHIFT);
    y_clean[ED_PK_BYTES - 1] &= ED_SIGN_MASK;
    if (!ed_bytes_lt(y_clean, kPBytes)) return 0;

    for (i32 i = 0; i < ED_FE_LIMBS; ++i) {
        out->y.v[i] = (i32)y_clean[i * 2] | ((i32)y_clean[i * 2 + 1] << ED_BITS_PER_BYTE);
    }
    EdFe one, y2, u, v, v3, v7, uv7, x, chk, neg_u;
    ed_fe_one(&one);
    ed_fe_sq(&y2, &out->y);
    ed_fe_sub(&u, &y2, &one);
    ed_fe_mul(&v, &y2, &kD);
    ed_fe_add(&v, &v, &one);

    ed_fe_sq(&v3, &v);
    ed_fe_mul(&v3, &v3, &v);
    ed_fe_sq(&v7, &v3);
    ed_fe_mul(&v7, &v7, &v);
    ed_fe_mul(&uv7, &u, &v7);
    ed_fe_pow2523(&x, &uv7);
    ed_fe_mul(&x, &x, &v3);
    ed_fe_mul(&x, &x, &u);

    ed_fe_sq(&chk, &x);
    ed_fe_mul(&chk, &chk, &v);
    ed_fe_sub(&neg_u, &chk, &u);
    if (!ed_fe_is_zero(&neg_u)) {
        ed_fe_add(&neg_u, &chk, &u);
        if (!ed_fe_is_zero(&neg_u)) return 0;
        ed_fe_mul(&x, &x, &kSqrtM1);
    }

    u8 x_bytes[ED_PK_BYTES];
    ed_fe_pack(x_bytes, &x);
    if (ed_fe_is_zero(&x)) {
        if (sign) return 0;
    } else if ((x_bytes[0] & 1u) != sign) {
        ed_fe_neg(&x, &x);
    }
    out->x = x;
    out->z = one;
    ed_fe_mul(&out->t, &out->x, &out->y);
    return 1;
}

static inline void ed_pt_pack(u8 out[ED_PK_BYTES], const EdPt *p) {
    EdFe zi, tx, ty;
    ed_fe_inv(&zi, &p->z);
    ed_fe_mul(&tx, &p->x, &zi);
    ed_fe_mul(&ty, &p->y, &zi);
    u8 xb[ED_PK_BYTES];
    ed_fe_pack(xb, &tx);
    ed_fe_pack(out, &ty);
    out[ED_PK_BYTES - 1] |= (u8)((xb[0] & 1u) << ED_SIGN_BIT_SHIFT);
}

static inline void ed_sc_reduce(u8 out[ED_SC_BYTES], const u8 h[ED_SC_EXT_BYTES]) {
    static const i64 kL[ED_SC_BYTES] = {
        0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
    };
    i64 x[ED_SC_EXT_BYTES];
    for (i32 i = 0; i < ED_SC_EXT_BYTES; ++i) x[i] = (i64)h[i];

    for (i32 i = ED_SC_EXT_BYTES - 1; i >= ED_SC_BYTES; --i) {
        i64 carry = 0;
        i32 j = i - ED_SC_BYTES;
        for (; j < i - ED_SC_BYTES + ED_SC_REDUCE_SPAN; ++j) {
            x[j] += carry - (i64)ED_SC_MUL16 * x[i] * kL[j - (i - ED_SC_BYTES)];
            carry = ed_floor_div_pow2(x[j] + ED_SC_HALF_BYTE, ED_BITS_PER_BYTE);
            x[j] -= carry * (i64)(BYTE_MASK + 1);
        }
        x[j] += carry;
        x[i] = 0;
    }
    i64 q = ed_floor_div_pow2(x[ED_SC_BYTES - 1], ED_SC_SHIFT4);
    i64 carry = 0;
    for (i32 j = 0; j < ED_SC_BYTES; ++j) {
        x[j] += carry - q * kL[j];
        carry = ed_floor_div_pow2(x[j], ED_BITS_PER_BYTE);
        x[j] -= carry * (i64)(BYTE_MASK + 1);
    }
    for (i32 j = 0; j < ED_SC_BYTES; ++j) x[j] -= carry * kL[j];
    for (i32 i = 0; i < ED_SC_BYTES - 1; ++i) {
        i64 c = ed_floor_div_pow2(x[i], ED_BITS_PER_BYTE);
        x[i] -= c * (i64)(BYTE_MASK + 1);
        x[i + 1] += c;
    }
    for (i32 i = 0; i < ED_SC_BYTES; ++i) out[i] = (u8)(x[i] & BYTE_MASK);
}

static inline void ed_hash_r_pk_msg(const u8 r[ED_PK_BYTES], const u8 pk[ED_PK_BYTES],
                                    const u8 *msg, usize msg_len, u8 k_out[ED_SC_BYTES]) {
    EdSha512 sha;
    ed_sha512_init(&sha);
    ed_sha512_update(&sha, r, ED_PK_BYTES);
    ed_sha512_update(&sha, pk, ED_PK_BYTES);
    ed_sha512_update(&sha, msg, msg_len);
    u8 digest[ED_SHA512_BYTES];
    ed_sha512_final(&sha, digest);
    ed_sc_reduce(k_out, digest);
}

static inline b32 ed25519_verify(const u8 sig[ED_SIG_BYTES], const u8 pk[ED_PK_BYTES],
                                 const u8 *msg, usize msg_len) {
    static const u8 kLBytes[ED_SC_BYTES] = {
        0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
    };
    static const EdFe kBx = {{
        0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
        0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169,
    }};
    static const EdFe kBy = {{
        0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
        0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
    }};

    if (!sig || !pk || (!msg && msg_len > 0u)) return 0;
    const u8 *r_bytes = sig;
    const u8 *s_bytes = sig + ED_PK_BYTES;
    if (!ed_bytes_lt(s_bytes, kLBytes)) return 0;

    EdPt neg_a;
    if (!ed_pt_unpack(&neg_a, pk)) return 0;
    ed_fe_neg(&neg_a.x, &neg_a.x);
    ed_fe_neg(&neg_a.t, &neg_a.t);

    u8 k_bytes[ED_SC_BYTES];
    ed_hash_r_pk_msg(r_bytes, pk, msg, msg_len, k_bytes);

    EdPt base_pt;
    base_pt.x = kBx;
    base_pt.y = kBy;
    ed_fe_one(&base_pt.z);
    ed_fe_mul(&base_pt.t, &base_pt.x, &base_pt.y);

    EdPt acc;
    ed_fe_zero(&acc.x);
    ed_fe_one(&acc.y);
    ed_fe_one(&acc.z);
    ed_fe_zero(&acc.t);

    for (i32 bit = ED_SC_BITS - 1; bit >= 0; --bit) {
        ed_pt_add(&acc, &acc, &acc);
        i32 byte_i = bit >> ED_BYTE_LEN_SHIFT;
        u32 mask = 1u << (u32)(bit & (ED_BITS_PER_BYTE - 1));
        if (s_bytes[byte_i] & mask) ed_pt_add(&acc, &acc, &base_pt);
        if (k_bytes[byte_i] & mask) ed_pt_add(&acc, &acc, &neg_a);
    }

    u8 check_r[ED_PK_BYTES];
    ed_pt_pack(check_r, &acc);
    return mem_eq(check_r, r_bytes, ED_PK_BYTES);
}
