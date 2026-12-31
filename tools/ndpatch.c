/*
 * NoteDesk Binary Delta Patch Tool ('NDPT' v1 format).
 *
 * Host CLI tool (links -lz) producing bsdiff-class binary deltas matching base/base_patch.h:
 *   ndpatch diff   <old_file> <new_file> <out.ndpatch>
 *   ndpatch apply  <old_file> <in.ndpatch> <out_file>
 *   ndpatch verify <old_file> <new_file> <in.ndpatch>
 */

#include "base/nob.h"
#include "base/base_updater.h"
#include <stdio.h>
#include <zlib.h>

enum {
    NDPT_MAGIC         = 0x5450444Eu,
    NDPT_VERSION       = 1u,
    NDPT_FLAG_ZLIB     = 1u,
    NDPT_HDR_SIZE      = 104,
    NDPT_OP_COPY       = 0x01,
    NDPT_OP_ADD        = 0x02,
    NDPT_OP_LIT        = 0x03,
    NDPT_ANCHOR_LEN    = 16,
    NDPT_MIN_COPY_RUN  = 24,
    NDPT_HASH_BITS     = 19,
    NDPT_HASH_SIZE     = 1 << NDPT_HASH_BITS,
    NDPT_HASH_MASK     = NDPT_HASH_SIZE - 1,
    NDPT_MAX_BUCKET    = 16,
    NDPT_PROBE_FWD     = 64,
    NDPT_PROBE_BACK    = 32,
    NDPT_MATCH_BONUS   = 3,
    NDPT_MISMATCH_PEN  = 1,
    NDPT_EXTEND_DROP   = 64,
    NDPT_STRIDE_SMALL  = 4,
    NDPT_STRIDE_MED    = 8,
    NDPT_STRIDE_LARGE  = 16,
    NDPT_SMALL_LIMIT   = 8 * 1024 * 1024,
    NDPT_MED_LIMIT     = 32 * 1024 * 1024,
    NDPT_MAX_FILE_SIZE = 64 * 1024 * 1024,
};

typedef struct {
    u8   *data;
    isize len;
    isize cap;
} ByteBuf;

typedef struct {
    u32 flags;
    i64 src_size;
    u8  src_sha256[UPD_SHA256_BYTES];
    i64 dst_size;
    u8  dst_sha256[UPD_SHA256_BYTES];
    i64 raw_ops_len;
} NdptHeader;

/* ---- Serialization & SHA-256 Helpers ---- */

static void put_u32_le(u8 *p, u32 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8) & 0xFFu);
    p[2] = (u8)((v >> 16) & 0xFFu);
    p[3] = (u8)((v >> 24) & 0xFFu);
}

static void put_i64_le(u8 *p, i64 v) {
    u64 u = (u64)v;
    for (i32 i = 0; i < 8; ++i) {
        p[i] = (u8)((u >> (u32)(i * 8)) & 0xFFu);
    }
}

static u32 get_u32_le(const u8 *p) {
    return (u32)p[0] |
           ((u32)p[1] << 8) |
           ((u32)p[2] << 16) |
           ((u32)p[3] << 24);
}

static i64 get_i64_le(const u8 *p) {
    u64 u = 0;
    for (i32 i = 0; i < 8; ++i) {
        u |= (u64)p[i] << (u32)(i * 8);
    }
    return (i64)u;
}

static u8 hex_nibble(char c) {
    if (c >= '0' && c <= '9') return (u8)(c - '0');
    if (c >= 'a' && c <= 'f') return (u8)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (u8)(c - 'A' + 10);
    return 0;
}

static void sha256_raw(const u8 *data, usize len, u8 out[UPD_SHA256_BYTES]) {
    char hex[UPD_SHA256_HEX_CAP];
    upd_sha256_hex(data, len, hex);
    for (i32 i = 0; i < UPD_SHA256_BYTES; ++i) {
        out[i] = (u8)((hex_nibble(hex[i * 2]) << 4) | hex_nibble(hex[i * 2 + 1]));
    }
}

static b32 write_file_atomic(const char *path, const u8 *data, isize len) {
    char tmp[1024];
    cstr_fmt(tmp, (isize)sizeof(tmp), "%s.tmp", path);
    if (!nob_write_file(tmp, (const char *)data, len)) return 0;
#ifdef _WIN32
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileA(tmp);
        return 0;
    }
#else
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return 0;
    }
#endif
    return 1;
}

/* ---- Growable Buffer & LEB128 / ZigZag Varints ---- */

static void bbuf_reserve(ByteBuf *b, isize extra) {
    if (b->len + extra <= b->cap) return;
    isize ncap = b->cap ? b->cap * 2 : 4096;
    while (ncap < b->len + extra) ncap *= 2;
    b->data = (u8 *)nob_xrealloc(b->data, (usize)ncap);
    b->cap = ncap;
}

static void bbuf_push(ByteBuf *b, u8 v) {
    bbuf_reserve(b, 1);
    b->data[b->len++] = v;
}

static void bbuf_append(ByteBuf *b, const u8 *p, isize n) {
    if (n <= 0) return;
    bbuf_reserve(b, n);
    mem_copy(b->data + b->len, p, (usize)n);
    b->len += n;
}

static void bbuf_uvarint(ByteBuf *b, u64 v) {
    bbuf_reserve(b, 10);
    while (v >= 0x80u) {
        b->data[b->len++] = (u8)((v & 0x7Fu) | 0x80u);
        v >>= 7;
    }
    b->data[b->len++] = (u8)v;
}

static void bbuf_zigzag(ByteBuf *b, i64 v) {
    u64 mask = (v < 0) ? ~(u64)0u : (u64)0u;
    u64 zz = ((u64)v << 1) ^ mask;
    bbuf_uvarint(b, zz);
}

static b32 read_uvarint(const u8 *buf, isize len, isize *off, u64 *out) {
    u64 val = 0;
    u32 shift = 0;
    while (*off < len) {
        u8 byte = buf[(*off)++];
        if (shift == 63u && byte > 1u) return 0;
        val |= (u64)(byte & 0x7Fu) << shift;
        if ((byte & 0x80u) == 0u) {
            *out = val;
            return 1;
        }
        shift += 7u;
        if (shift > 63u) return 0;
    }
    return 0;
}

static b32 read_zigzag(const u8 *buf, isize len, isize *off, i64 *out) {
    u64 zz = 0;
    if (!read_uvarint(buf, len, off, &zz)) return 0;
    *out = (i64)((zz >> 1) ^ (0u - (zz & 1u)));
    return 1;
}

/* ---- Op Stream Emission ---- */

static void emit_copy(ByteBuf *ops, i64 target_src, i64 len, i64 *src_pos) {
    if (len <= 0) return;
    bbuf_push(ops, NDPT_OP_COPY);
    bbuf_zigzag(ops, target_src - *src_pos);
    bbuf_uvarint(ops, (u64)len);
    *src_pos = target_src + len;
}

static void emit_add(ByteBuf *ops, const u8 *src, const u8 *dst,
                     i64 target_src, i64 dst_off, i64 len, i64 *src_pos) {
    if (len <= 0) return;
    bbuf_push(ops, NDPT_OP_ADD);
    bbuf_zigzag(ops, target_src - *src_pos);
    bbuf_uvarint(ops, (u64)len);
    bbuf_reserve(ops, len);
    u8 *out = ops->data + ops->len;
    const u8 *sp = src + target_src;
    const u8 *dp = dst + dst_off;
    for (i64 i = 0; i < len; ++i) {
        out[i] = (u8)(dp[i] - sp[i]);
    }
    ops->len += len;
    *src_pos = target_src + len;
}

static void emit_lit(ByteBuf *ops, const u8 *dst, i64 dst_off, i64 len) {
    if (len <= 0) return;
    bbuf_push(ops, NDPT_OP_LIT);
    bbuf_uvarint(ops, (u64)len);
    bbuf_append(ops, dst + dst_off, len);
}

static void emit_matched_region(ByteBuf *ops, const u8 *src, const u8 *dst,
                                i64 reg_s, i64 reg_d, i64 reg_len, i64 *src_pos) {
    i64 pos = 0;
    i64 add_start = 0;
    while (pos < reg_len) {
        if (src[reg_s + pos] == dst[reg_d + pos]) {
            i64 run_start = pos;
            while (pos < reg_len && src[reg_s + pos] == dst[reg_d + pos]) pos++;
            i64 run_len = pos - run_start;
            if (run_len >= NDPT_MIN_COPY_RUN) {
                if (run_start > add_start) {
                    emit_add(ops, src, dst, reg_s + add_start, reg_d + add_start,
                             run_start - add_start, src_pos);
                }
                emit_copy(ops, reg_s + run_start, run_len, src_pos);
                add_start = pos;
            }
        } else {
            pos++;
        }
    }
    if (reg_len > add_start) {
        emit_add(ops, src, dst, reg_s + add_start, reg_d + add_start,
                 reg_len - add_start, src_pos);
    }
}

/* ---- Anchor Index & Fast Fuzzy Binary Diff ---- */

static u32 hash_block16(const u8 *p) {
    u64 a = 0;
    u64 b = 0;
    mem_copy(&a, p, 8);
    mem_copy(&b, p + 8, 8);
    u64 h = (a ^ 0x9E3779B97F4A7C15ULL) * 0xBF58476D1CE4E5B9ULL;
    h ^= (b ^ 0x94D049BB133111EBULL) * 0x94D049BB133111EBULL;
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27;
    return (u32)(h & (u64)NDPT_HASH_MASK);
}

static i32 score_anchor(const u8 *src, i64 src_size, const u8 *dst, i64 dst_size,
                        i64 s, i64 d, i64 last_d) {
    i32 score = NDPT_ANCHOR_LEN;
    i64 fwd_lim = NDPT_PROBE_FWD;
    if (src_size - (s + NDPT_ANCHOR_LEN) < fwd_lim) fwd_lim = src_size - (s + NDPT_ANCHOR_LEN);
    if (dst_size - (d + NDPT_ANCHOR_LEN) < fwd_lim) fwd_lim = dst_size - (d + NDPT_ANCHOR_LEN);
    for (i64 k = 0; k < fwd_lim; ++k) {
        if (src[s + NDPT_ANCHOR_LEN + k] == dst[d + NDPT_ANCHOR_LEN + k]) score++;
    }
    i64 back_lim = NDPT_PROBE_BACK;
    if (s < back_lim) back_lim = s;
    if (d - last_d < back_lim) back_lim = d - last_d;
    for (i64 k = 1; k <= back_lim; ++k) {
        if (src[s - k] == dst[d - k]) score++;
    }
    return score;
}

static i64 abs_i64(i64 v) {
    return (v < 0) ? -v : v;
}

static b32 build_diff_ops(const u8 *src, i64 src_size, const u8 *dst, i64 dst_size, ByteBuf *ops) {
    if (dst_size <= 0) return 1;
    if (src_size < NDPT_ANCHOR_LEN || dst_size < NDPT_ANCHOR_LEN) {
        emit_lit(ops, dst, 0, dst_size);
        return 1;
    }

    i64 stride = NDPT_STRIDE_SMALL;
    if (src_size > NDPT_MED_LIMIT) stride = NDPT_STRIDE_LARGE;
    else if (src_size > NDPT_SMALL_LIMIT) stride = NDPT_STRIDE_MED;

    i64 n_blocks = (src_size - NDPT_ANCHOR_LEN) / stride + 1;
    i32 *head = (i32 *)os_mem_alloc((usize)NDPT_HASH_SIZE * sizeof(i32));
    u8 *bcnt = (u8 *)os_mem_calloc((usize)NDPT_HASH_SIZE, 1);
    i32 *next = (i32 *)os_mem_alloc((usize)n_blocks * sizeof(i32));
    if (!head || !bcnt || !next) {
        os_mem_free(head);
        os_mem_free(bcnt);
        os_mem_free(next);
        return 0;
    }
    for (i32 i = 0; i < NDPT_HASH_SIZE; ++i) head[i] = -1;

    for (i64 bi = 0; bi < n_blocks; ++bi) {
        u32 h = hash_block16(src + bi * stride);
        if (bcnt[h] < NDPT_MAX_BUCKET) {
            next[bi] = head[h];
            head[h] = (i32)bi;
            bcnt[h]++;
        }
    }

    i64 src_pos = 0;
    i64 last_d = 0;
    i64 last_s = 0;
    i64 d = 0;
    i64 d_limit = dst_size - NDPT_ANCHOR_LEN;

    while (d <= d_limit) {
        i64 expected_s = last_s + (d - last_d);
        i64 best_s = -1;
        i32 best_sc = -1;
        i64 best_dist = 0;

        if (expected_s >= 0 && expected_s <= src_size - NDPT_ANCHOR_LEN &&
            mem_eq(src + expected_s, dst + d, NDPT_ANCHOR_LEN)) {
            best_s = expected_s;
            best_sc = score_anchor(src, src_size, dst, dst_size, expected_s, d, last_d);
            best_dist = 0;
        }

        if (best_sc < NDPT_ANCHOR_LEN + NDPT_PROBE_FWD) {
            u32 h = hash_block16(dst + d);
            for (i32 bi = head[h]; bi >= 0; bi = next[bi]) {
                i64 cand_s = (i64)bi * stride;
                if (cand_s == best_s) continue;
                if (!mem_eq(src + cand_s, dst + d, NDPT_ANCHOR_LEN)) continue;
                i32 sc = score_anchor(src, src_size, dst, dst_size, cand_s, d, last_d);
                i64 dist = abs_i64(cand_s - expected_s);
                if (sc > best_sc || (sc == best_sc && dist < best_dist)) {
                    best_s = cand_s;
                    best_sc = sc;
                    best_dist = dist;
                }
            }
        }

        if (best_s < 0) {
            d++;
            continue;
        }

        i64 max_back = (best_s < d - last_d) ? best_s : (d - last_d);
        i64 b_score = 0;
        i64 b_best = 0;
        i64 back_k = 0;
        for (i64 k = 1; k <= max_back; ++k) {
            if (src[best_s - k] == dst[d - k]) {
                b_score += NDPT_MATCH_BONUS;
                if (b_score >= b_best) {
                    b_best = b_score;
                    back_k = k;
                }
            } else {
                b_score -= NDPT_MISMATCH_PEN;
                if (b_score < b_best - NDPT_EXTEND_DROP) break;
            }
        }

        i64 max_fwd = (src_size - best_s < dst_size - d) ? (src_size - best_s) : (dst_size - d);
        i64 f_score = 0;
        i64 f_best = 0;
        i64 fwd_k = 0;
        for (i64 k = 0; k < max_fwd; ++k) {
            if (src[best_s + k] == dst[d + k]) {
                f_score += NDPT_MATCH_BONUS;
                if (f_score >= f_best) {
                    f_best = f_score;
                    fwd_k = k + 1;
                }
            } else {
                f_score -= NDPT_MISMATCH_PEN;
                if (f_score < f_best - NDPT_EXTEND_DROP) break;
            }
        }

        i64 reg_s = best_s - back_k;
        i64 reg_d = d - back_k;
        i64 reg_len = back_k + fwd_k;

        if (reg_d > last_d) {
            emit_lit(ops, dst, last_d, reg_d - last_d);
        }
        emit_matched_region(ops, src, dst, reg_s, reg_d, reg_len, &src_pos);

        last_d = reg_d + reg_len;
        last_s = reg_s + reg_len;
        d = last_d;
    }

    if (last_d < dst_size) {
        emit_lit(ops, dst, last_d, dst_size - last_d);
    }

    os_mem_free(head);
    os_mem_free(bcnt);
    os_mem_free(next);
    return 1;
}

/* ---- Header Parse & In-Memory Patch Apply ---- */

static b32 parse_header(const u8 *patch, isize patch_len, NdptHeader *hdr) {
    if (patch_len < NDPT_HDR_SIZE) return 0;
    u32 magic = get_u32_le(patch + 0);
    u32 version = get_u32_le(patch + 4);
    u32 flags = get_u32_le(patch + 8);
    u32 reserved = get_u32_le(patch + 12);
    if (magic != NDPT_MAGIC || version != NDPT_VERSION) return 0;
    if ((flags & ~NDPT_FLAG_ZLIB) != 0u || reserved != 0u) return 0;
    hdr->flags = flags;
    hdr->src_size = get_i64_le(patch + 16);
    mem_copy(hdr->src_sha256, patch + 24, UPD_SHA256_BYTES);
    hdr->dst_size = get_i64_le(patch + 56);
    mem_copy(hdr->dst_sha256, patch + 64, UPD_SHA256_BYTES);
    hdr->raw_ops_len = get_i64_le(patch + 96);
    if (hdr->src_size < 0 || hdr->src_size > NDPT_MAX_FILE_SIZE) return 0;
    if (hdr->dst_size < 0 || hdr->dst_size > NDPT_MAX_FILE_SIZE) return 0;
    if (hdr->raw_ops_len < 0 || hdr->raw_ops_len > NDPT_MAX_FILE_SIZE * 2) return 0;
    return 1;
}

static b32 apply_patch_mem(const u8 *src, isize src_len,
                           const u8 *patch, isize patch_len,
                           u8 **out_dst, isize *out_len) {
    NdptHeader hdr;
    mem_zero(&hdr, sizeof(hdr));
    if (!parse_header(patch, patch_len, &hdr)) {
        nob_err("ndpatch: invalid or unsupported patch header\n");
        return 0;
    }
    if ((i64)src_len != hdr.src_size) {
        nob_err("ndpatch: source size mismatch (got %lld, expected %lld)\n",
                (i64)src_len, hdr.src_size);
        return 0;
    }

    u8 src_sha[UPD_SHA256_BYTES];
    sha256_raw(src, (usize)src_len, src_sha);
    if (!mem_eq(src_sha, hdr.src_sha256, UPD_SHA256_BYTES)) {
        nob_err("ndpatch: source SHA-256 mismatch\n");
        return 0;
    }

    const u8 *payload = patch + NDPT_HDR_SIZE;
    isize payload_len = patch_len - NDPT_HDR_SIZE;
    u8 *ops_alloc = 0;
    const u8 *ops = 0;

    if ((hdr.flags & NDPT_FLAG_ZLIB) != 0u) {
        ops_alloc = (u8 *)os_mem_alloc((usize)hdr.raw_ops_len + 1u);
        if (!ops_alloc) {
            nob_err("ndpatch: out of memory allocating op stream\n");
            return 0;
        }
        uLongf dest_len = (uLongf)hdr.raw_ops_len;
        i32 zrc = (i32)uncompress(ops_alloc, &dest_len, payload, (uLong)payload_len);
        if (zrc != Z_OK || (i64)dest_len != hdr.raw_ops_len) {
            nob_err("ndpatch: zlib uncompress failed (rc=%d)\n", zrc);
            os_mem_free(ops_alloc);
            return 0;
        }
        ops = ops_alloc;
    } else {
        if ((i64)payload_len != hdr.raw_ops_len) {
            nob_err("ndpatch: raw payload length mismatch\n");
            return 0;
        }
        ops = payload;
    }

    u8 *dst = (u8 *)os_mem_alloc((usize)hdr.dst_size + 1u);
    if (!dst) {
        os_mem_free(ops_alloc);
        nob_err("ndpatch: out of memory allocating destination\n");
        return 0;
    }

    i64 src_pos = 0;
    i64 dst_pos = 0;
    isize off = 0;
    isize ops_len = (isize)hdr.raw_ops_len;
    b32 ok = 1;

    while (off < ops_len) {
        u8 op = ops[off++];
        if (op == NDPT_OP_COPY || op == NDPT_OP_ADD) {
            i64 delta = 0;
            u64 ulen = 0;
            if (!read_zigzag(ops, ops_len, &off, &delta) ||
                !read_uvarint(ops, ops_len, &off, &ulen)) {
                ok = 0;
                break;
            }
            if (ulen > (u64)NDPT_MAX_FILE_SIZE) {
                ok = 0;
                break;
            }
            i64 len = (i64)ulen;
            if ((delta > 0 && src_pos > I64_MAX - delta) ||
                (delta < 0 && src_pos < I64_MIN - delta)) {
                ok = 0;
                break;
            }
            i64 target_src = src_pos + delta;
            if (target_src < 0 || target_src > hdr.src_size || len > hdr.src_size - target_src) {
                ok = 0;
                break;
            }
            if (len > hdr.dst_size - dst_pos) {
                ok = 0;
                break;
            }
            if (op == NDPT_OP_COPY) {
                if (len > 0) mem_copy(dst + dst_pos, src + target_src, (usize)len);
            } else {
                if (len > (i64)(ops_len - off)) {
                    ok = 0;
                    break;
                }
                for (i64 i = 0; i < len; ++i) {
                    dst[dst_pos + i] = (u8)(src[target_src + i] + ops[off + i]);
                }
                off += (isize)len;
            }
            src_pos = target_src + len;
            dst_pos += len;
        } else if (op == NDPT_OP_LIT) {
            u64 ulen = 0;
            if (!read_uvarint(ops, ops_len, &off, &ulen) || ulen > (u64)NDPT_MAX_FILE_SIZE) {
                ok = 0;
                break;
            }
            i64 len = (i64)ulen;
            if (len > hdr.dst_size - dst_pos || len > (i64)(ops_len - off)) {
                ok = 0;
                break;
            }
            if (len > 0) mem_copy(dst + dst_pos, ops + off, (usize)len);
            off += (isize)len;
            dst_pos += len;
        } else {
            ok = 0;
            break;
        }
    }

    os_mem_free(ops_alloc);
    if (!ok || dst_pos != hdr.dst_size) {
        nob_err("ndpatch: corrupt op stream (dst_pos=%lld, expected=%lld)\n",
                dst_pos, hdr.dst_size);
        os_mem_free(dst);
        return 0;
    }

    u8 dst_sha[UPD_SHA256_BYTES];
    sha256_raw(dst, (usize)hdr.dst_size, dst_sha);
    if (!mem_eq(dst_sha, hdr.dst_sha256, UPD_SHA256_BYTES)) {
        nob_err("ndpatch: output SHA-256 verification failed\n");
        os_mem_free(dst);
        return 0;
    }

    *out_dst = dst;
    *out_len = (isize)hdr.dst_size;
    return 1;
}

/* ---- CLI Commands ---- */

static char *read_input_file(const char *path, isize *out_len) {
    char *data = nob_read_file(path, out_len);
    if (!data) nob_err("ndpatch: failed to read %s\n", path);
    return data;
}

static b32 apply_files_mem(const char *old_path, const char *patch_path,
                           u8 **out_dst, isize *out_len) {
    isize old_len = 0;
    isize patch_len = 0;
    char *old_data = read_input_file(old_path, &old_len);
    char *patch_data = old_data ? read_input_file(patch_path, &patch_len) : 0;
    if (!old_data || !patch_data) {
        os_mem_free(old_data);
        os_mem_free(patch_data);
        return 0;
    }
    b32 ok = apply_patch_mem((const u8 *)old_data, old_len,
                             (const u8 *)patch_data, patch_len, out_dst, out_len);
    os_mem_free(old_data);
    os_mem_free(patch_data);
    return ok;
}

static i32 cmd_diff(const char *old_path, const char *new_path, const char *out_path) {
    isize old_len = 0;
    isize new_len = 0;
    char *old_data = read_input_file(old_path, &old_len);
    char *new_data = old_data ? read_input_file(new_path, &new_len) : 0;
    if (!old_data || !new_data) {
        os_mem_free(old_data);
        os_mem_free(new_data);
        return 1;
    }

    ByteBuf ops = {0};
    if (!build_diff_ops((const u8 *)old_data, (i64)old_len,
                        (const u8 *)new_data, (i64)new_len, &ops)) {
        nob_err("ndpatch: diff generation failed\n");
        os_mem_free(ops.data);
        os_mem_free(old_data);
        os_mem_free(new_data);
        return 1;
    }

    u8 src_sha[UPD_SHA256_BYTES];
    u8 dst_sha[UPD_SHA256_BYTES];
    sha256_raw((const u8 *)old_data, (usize)old_len, src_sha);
    sha256_raw((const u8 *)new_data, (usize)new_len, dst_sha);
    os_mem_free(old_data);
    os_mem_free(new_data);

    u32 flags = 0u;
    const u8 *payload = ops.data;
    isize payload_len = ops.len;
    u8 *zbuf = 0;

    if (ops.len > 0) {
        uLongf zbound = compressBound((uLong)ops.len);
        zbuf = (u8 *)os_mem_alloc((usize)zbound);
        if (zbuf) {
            uLongf zlen = zbound;
            i32 zrc = (i32)compress2(zbuf, &zlen, ops.data, (uLong)ops.len, Z_BEST_COMPRESSION);
            if (zrc == Z_OK && (isize)zlen < ops.len) {
                flags = NDPT_FLAG_ZLIB;
                payload = zbuf;
                payload_len = (isize)zlen;
            }
        }
    }

    isize total_len = NDPT_HDR_SIZE + payload_len;
    u8 *out = (u8 *)os_mem_alloc((usize)total_len);
    if (!out) {
        os_mem_free(zbuf);
        os_mem_free(ops.data);
        nob_err("ndpatch: out of memory allocating output buffer\n");
        return 1;
    }

    put_u32_le(out + 0, NDPT_MAGIC);
    put_u32_le(out + 4, NDPT_VERSION);
    put_u32_le(out + 8, flags);
    put_u32_le(out + 12, 0u);
    put_i64_le(out + 16, (i64)old_len);
    mem_copy(out + 24, src_sha, UPD_SHA256_BYTES);
    put_i64_le(out + 56, (i64)new_len);
    mem_copy(out + 64, dst_sha, UPD_SHA256_BYTES);
    put_i64_le(out + 96, (i64)ops.len);
    if (payload_len > 0) mem_copy(out + NDPT_HDR_SIZE, payload, (usize)payload_len);

    b32 wrote = write_file_atomic(out_path, out, total_len);
    os_mem_free(out);
    os_mem_free(zbuf);
    os_mem_free(ops.data);

    if (!wrote) {
        nob_err("ndpatch: failed to write %s\n", out_path);
        return 1;
    }

    f64 ratio = (new_len > 0) ? (100.0 * (f64)total_len / (f64)new_len) : 0.0;
    nob_print("[NDPATCH] old=%lld new=%lld patch=%lld (%.2f%%, %s)\n",
              (i64)old_len, (i64)new_len, (i64)total_len, ratio,
              (flags & NDPT_FLAG_ZLIB) ? "zlib" : "raw");
    return 0;
}

static i32 cmd_apply(const char *old_path, const char *patch_path, const char *out_path) {
    u8 *dst = 0;
    isize dst_len = 0;
    if (!apply_files_mem(old_path, patch_path, &dst, &dst_len)) return 1;

    b32 wrote = write_file_atomic(out_path, dst, dst_len);
    os_mem_free(dst);
    if (!wrote) {
        nob_err("ndpatch: failed to write %s\n", out_path);
        return 1;
    }
    nob_print("[NDPATCH] applied -> %s (%lld bytes, SHA-256 OK)\n", out_path, (i64)dst_len);
    return 0;
}

static i32 cmd_verify(const char *old_path, const char *new_path, const char *patch_path) {
    u8 *dst = 0;
    isize dst_len = 0;
    if (!apply_files_mem(old_path, patch_path, &dst, &dst_len)) return 1;

    isize new_len = 0;
    char *new_data = read_input_file(new_path, &new_len);
    if (!new_data) {
        os_mem_free(dst);
        return 1;
    }
    if (dst_len != new_len || (new_len > 0 && !mem_eq(dst, new_data, (usize)new_len))) {
        nob_err("ndpatch: verify failed (byte mismatch vs %s)\n", new_path);
        os_mem_free(dst);
        os_mem_free(new_data);
        return 1;
    }

    os_mem_free(dst);
    os_mem_free(new_data);
    nob_print("[NDPATCH] verify OK (%lld bytes byte-exact)\n", (i64)new_len);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 5 && cstr_eq(argv[1], "diff")) {
        return cmd_diff(argv[2], argv[3], argv[4]);
    }
    if (argc == 5 && cstr_eq(argv[1], "apply")) {
        return cmd_apply(argv[2], argv[3], argv[4]);
    }
    if (argc == 5 && cstr_eq(argv[1], "verify")) {
        return cmd_verify(argv[2], argv[3], argv[4]);
    }
    nob_err("Usage:\n"
            "  %s diff   <old_file> <new_file> <out.ndpatch>\n"
            "  %s apply  <old_file> <in.ndpatch> <out_file>\n"
            "  %s verify <old_file> <new_file> <in.ndpatch>\n",
            argv[0], argv[0], argv[0]);
    return 1;
}
