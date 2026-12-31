#pragma once

/*
 * base_patch.h — Freestanding Pure-C11 'NDPT' Binary Delta Patch Applier.
 *
 * Wire format matches tools/ndpatch.c byte-for-byte. Zero libc, zero OS headers,
 * zero heap calls (callers allocate dst and ops_buf cleanly from parsed header).
 */

#include "base/base_inflate.h"
#include "base/base_updater.h"

enum {
    NDPATCH_MAGIC          = 0x5450444Eu,
    NDPATCH_VERSION        = 1u,
    NDPATCH_FLAG_ZLIB      = 1u,
    NDPATCH_HDR_SIZE       = 104,
    NDPATCH_OP_COPY        = 0x01u,
    NDPATCH_OP_ADD         = 0x02u,
    NDPATCH_OP_LIT         = 0x03u,
    NDPATCH_OFF_MAGIC      = 0,
    NDPATCH_OFF_VERSION    = 4,
    NDPATCH_OFF_FLAGS      = 8,
    NDPATCH_OFF_RESERVED   = 12,
    NDPATCH_OFF_SRC_SIZE   = 16,
    NDPATCH_OFF_SRC_SHA256 = 24,
    NDPATCH_OFF_DST_SIZE   = 56,
    NDPATCH_OFF_DST_SHA256 = 64,
    NDPATCH_OFF_RAW_OPS    = 96,
    NDPATCH_VARINT_CONT    = 0x80u,
    NDPATCH_VARINT_MASK    = 0x7Fu,
    NDPATCH_VARINT_STEP    = 7u,
    NDPATCH_VARINT_MAX_SH  = 63u,
    NDPATCH_U32_BYTES      = 4,
    NDPATCH_U64_BYTES      = 8,
    NDPATCH_BITS_PER_BYTE  = 8u,
};

typedef struct {
    u32 magic;
    u32 version;
    u32 flags;
    u32 reserved;
    i64 src_size;
    u8  src_sha256[UPD_SHA256_BYTES];
    i64 dst_size;
    u8  dst_sha256[UPD_SHA256_BYTES];
    i64 raw_ops_len;
} NdPatchHeader;

static inline u32 ndpatch_read_le32(const u8 *p) {
    u32 v = 0u;
    for (i32 i = 0; i < NDPATCH_U32_BYTES; ++i) {
        v |= (u32)p[i] << ((u32)i * NDPATCH_BITS_PER_BYTE);
    }
    return v;
}

static inline u64 ndpatch_read_le64(const u8 *p) {
    u64 v = 0u;
    for (i32 i = 0; i < NDPATCH_U64_BYTES; ++i) {
        v |= (u64)p[i] << ((u32)i * NDPATCH_BITS_PER_BYTE);
    }
    return v;
}

static inline b32 ndpatch_read_uvarint(const u8 *buf, isize len, isize *pos, u64 *out) {
    u64 val = 0u;
    u32 shift = 0u;
    while (*pos < len) {
        u8 b = buf[(*pos)++];
        if (shift == NDPATCH_VARINT_MAX_SH && b > 1u) return 0;
        val |= (u64)(b & NDPATCH_VARINT_MASK) << shift;
        if ((b & NDPATCH_VARINT_CONT) == 0u) {
            *out = val;
            return 1;
        }
        if (shift >= NDPATCH_VARINT_MAX_SH) return 0;
        shift += NDPATCH_VARINT_STEP;
    }
    return 0;
}

static inline b32 ndpatch_read_svarint(const u8 *buf, isize len, isize *pos, i64 *out) {
    u64 zz = 0u;
    if (!ndpatch_read_uvarint(buf, len, pos, &zz)) return 0;
    *out = (i64)((zz >> 1) ^ (0ull - (zz & 1ull)));
    return 1;
}

static inline b32 ndpatch_read_header(const u8 *patch, isize patch_len, NdPatchHeader *out) {
    if (!patch || !out || patch_len < NDPATCH_HDR_SIZE) return 0;
    mem_zero(out, sizeof(*out));
    out->magic = ndpatch_read_le32(patch + NDPATCH_OFF_MAGIC);
    out->version = ndpatch_read_le32(patch + NDPATCH_OFF_VERSION);
    out->flags = ndpatch_read_le32(patch + NDPATCH_OFF_FLAGS);
    out->reserved = ndpatch_read_le32(patch + NDPATCH_OFF_RESERVED);
    out->src_size = (i64)ndpatch_read_le64(patch + NDPATCH_OFF_SRC_SIZE);
    mem_copy(out->src_sha256, patch + NDPATCH_OFF_SRC_SHA256, UPD_SHA256_BYTES);
    out->dst_size = (i64)ndpatch_read_le64(patch + NDPATCH_OFF_DST_SIZE);
    mem_copy(out->dst_sha256, patch + NDPATCH_OFF_DST_SHA256, UPD_SHA256_BYTES);
    out->raw_ops_len = (i64)ndpatch_read_le64(patch + NDPATCH_OFF_RAW_OPS);

    if (out->magic != NDPATCH_MAGIC || out->version != NDPATCH_VERSION) return 0;
    if ((out->flags & ~(u32)NDPATCH_FLAG_ZLIB) != 0u || out->reserved != 0u) return 0;
    if (out->src_size < 0 || out->dst_size < 0 || out->raw_ops_len < 0) return 0;
    return 1;
}

static inline b32 ndpatch_set_err(char *err, isize err_cap, const char *msg) {
    if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, msg);
    return 0;
}

static inline b32 ndpatch_add_src_delta(i64 *src_pos, i64 delta, i64 src_size) {
    if (delta > 0 && *src_pos > I64_MAX - delta) return 0;
    if (delta < 0 && *src_pos < I64_MIN - delta) return 0;
    i64 next = *src_pos + delta;
    if (next < 0 || next > src_size) return 0;
    *src_pos = next;
    return 1;
}

static inline b32 ndpatch_apply_into(const u8 *src, isize src_len,
                                     const u8 *patch, isize patch_len,
                                     u8 *dst, isize dst_cap,
                                     u8 *ops_buf, isize ops_cap,
                                     Arena *scratch, char *err, isize err_cap) {
    if (err && err_cap > 0) err[0] = 0;
    NdPatchHeader hdr;
    if (!ndpatch_read_header(patch, patch_len, &hdr)) {
        return ndpatch_set_err(err, err_cap, "Invalid delta patch header");
    }
    if (src_len < 0 || (i64)src_len != hdr.src_size || (src_len > 0 && !src)) {
        return ndpatch_set_err(err, err_cap, "Delta source size mismatch");
    }
    if (dst_cap < 0 || (i64)dst_cap < hdr.dst_size || (hdr.dst_size > 0 && !dst)) {
        return ndpatch_set_err(err, err_cap, "Delta output buffer too small");
    }

    u8 digest[UPD_SHA256_BYTES];
    upd_sha256_bytes(src, (usize)src_len, digest);
    if (!mem_eq(digest, hdr.src_sha256, UPD_SHA256_BYTES)) {
        return ndpatch_set_err(err, err_cap, "Delta source SHA-256 mismatch");
    }

    const u8 *payload = patch + NDPATCH_HDR_SIZE;
    isize payload_len = patch_len - NDPATCH_HDR_SIZE;
    const u8 *ops = 0;
    isize ops_len = 0;
    if (hdr.flags & NDPATCH_FLAG_ZLIB) {
        if (ops_cap < 0 || (i64)ops_cap < hdr.raw_ops_len || (hdr.raw_ops_len > 0 && !ops_buf)) {
            return ndpatch_set_err(err, err_cap, "Delta ops buffer too small");
        }
        isize got = zlib_decompress(payload, payload_len, ops_buf, (isize)hdr.raw_ops_len, scratch);
        if (got < 0 || (i64)got != hdr.raw_ops_len) {
            return ndpatch_set_err(err, err_cap, "Delta patch decompression failed");
        }
        ops = ops_buf;
        ops_len = got;
    } else {
        if ((i64)payload_len != hdr.raw_ops_len) {
            return ndpatch_set_err(err, err_cap, "Delta patch payload size mismatch");
        }
        ops = payload;
        ops_len = payload_len;
    }

    i64 src_pos = 0;
    i64 dst_pos = 0;
    isize op_pos = 0;
    while (op_pos < ops_len) {
        u8 op = ops[op_pos++];
        if (op == (u8)NDPATCH_OP_COPY) {
            i64 delta = 0;
            u64 ulen = 0u;
            if (!ndpatch_read_svarint(ops, ops_len, &op_pos, &delta) ||
                !ndpatch_read_uvarint(ops, ops_len, &op_pos, &ulen)) {
                return ndpatch_set_err(err, err_cap, "Truncated COPY op in delta patch");
            }
            if (!ndpatch_add_src_delta(&src_pos, delta, hdr.src_size) ||
                ulen > (u64)(hdr.src_size - src_pos) ||
                ulen > (u64)(hdr.dst_size - dst_pos)) {
                return ndpatch_set_err(err, err_cap, "Out-of-bounds COPY op in delta patch");
            }
            if (ulen > 0u) mem_copy(dst + (isize)dst_pos, src + (isize)src_pos, (usize)ulen);
            src_pos += (i64)ulen;
            dst_pos += (i64)ulen;
        } else if (op == (u8)NDPATCH_OP_ADD) {
            i64 delta = 0;
            u64 ulen = 0u;
            if (!ndpatch_read_svarint(ops, ops_len, &op_pos, &delta) ||
                !ndpatch_read_uvarint(ops, ops_len, &op_pos, &ulen)) {
                return ndpatch_set_err(err, err_cap, "Truncated ADD op in delta patch");
            }
            if (!ndpatch_add_src_delta(&src_pos, delta, hdr.src_size) ||
                ulen > (u64)(hdr.src_size - src_pos) ||
                ulen > (u64)(hdr.dst_size - dst_pos) ||
                ulen > (u64)(ops_len - op_pos)) {
                return ndpatch_set_err(err, err_cap, "Out-of-bounds ADD op in delta patch");
            }
            for (u64 i = 0u; i < ulen; ++i) {
                dst[(isize)dst_pos + (isize)i] = (u8)(src[(isize)src_pos + (isize)i] + ops[op_pos + (isize)i]);
            }
            op_pos += (isize)ulen;
            src_pos += (i64)ulen;
            dst_pos += (i64)ulen;
        } else if (op == (u8)NDPATCH_OP_LIT) {
            u64 ulen = 0u;
            if (!ndpatch_read_uvarint(ops, ops_len, &op_pos, &ulen)) {
                return ndpatch_set_err(err, err_cap, "Truncated LIT op in delta patch");
            }
            if (ulen > (u64)(hdr.dst_size - dst_pos) || ulen > (u64)(ops_len - op_pos)) {
                return ndpatch_set_err(err, err_cap, "Out-of-bounds LIT op in delta patch");
            }
            if (ulen > 0u) mem_copy(dst + (isize)dst_pos, ops + op_pos, (usize)ulen);
            op_pos += (isize)ulen;
            dst_pos += (i64)ulen;
        } else {
            return ndpatch_set_err(err, err_cap, "Unknown delta patch opcode");
        }
    }

    if (dst_pos != hdr.dst_size) {
        return ndpatch_set_err(err, err_cap, "Delta output size mismatch");
    }
    upd_sha256_bytes(dst, (usize)hdr.dst_size, digest);
    if (!mem_eq(digest, hdr.dst_sha256, UPD_SHA256_BYTES)) {
        return ndpatch_set_err(err, err_cap, "Delta output SHA-256 mismatch");
    }
    return 1;
}
