#pragma once

/*
 * app/note_sqlite_btree.h — Freestanding Pure-C11 SQLite3 Read-Only B-Tree Reader.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, cycle-safe B-tree/overflow reader.
 */

#include "base/base_str.h"

enum {
    SQLBT_MAX_OBJS  = 256,
    SQLBT_MAX_COLS  = 128,
    SQLBT_NAME_CAP  = 128,
    SQLBT_TYPE_CAP  = 16,
    SQLBT_DDL_CAP   = 2048,
};

enum {
    SQLBT_COL_NAME_CAP = 64,   SQLBT_MAGIC_LEN = 16,        SQLBT_FILE_HDR_LEN = 100,   SQLBT_OFF_PAGE_SIZE = 16,
    SQLBT_OFF_RESERVED = 20,   SQLBT_OFF_TEXT_ENC = 56,     SQLBT_PAGE_MIN = 512,       SQLBT_PAGE_MAX = 65536,
    SQLBT_USABLE_MIN = 480,    SQLBT_ENC_UTF8 = 1,          SQLBT_ENC_UTF16LE = 2,      SQLBT_ENC_UTF16BE = 3,
    SQLBT_PTYPE_INT_TBL = 5,   SQLBT_PTYPE_LEAF_TBL = 13,   SQLBT_BTREE_LEAF_HDR = 8,   SQLBT_BTREE_INT_HDR = 12,
    SQLBT_OFF_CELL_CNT = 3,    SQLBT_OFF_RIGHT_CHILD = 8,   SQLBT_OVF_NEXT_BYTES = 4,   SQLBT_LEAF_X_SUB = 35,
    SQLBT_LEAF_M_SUB1 = 12,    SQLBT_LEAF_M_MUL = 32,       SQLBT_LEAF_M_DIV = 255,     SQLBT_LEAF_M_SUB2 = 23,
    SQLBT_VARINT_MAX = 9,      SQLBT_VARINT_LAST = 8,       SQLBT_VARINT_BITS = 7,      SQLBT_VARINT_MASK = 0x7F,
    SQLBT_VARINT_CONT = 0x80,  SQLBT_ST_I32 = 4,            SQLBT_ST_I48 = 5,           SQLBT_ST_I64 = 6,
    SQLBT_ST_F64 = 7,          SQLBT_ST_ZERO = 8,           SQLBT_ST_ONE = 9,           SQLBT_ST_RES1 = 10,
    SQLBT_ST_RES2 = 11,        SQLBT_ST_BLOB_MIN = 12,      SQLBT_ST_TEXT_MIN = 13,     SQLBT_LEN_I48 = 6,
    SQLBT_LEN_I64 = 8,         SQLBT_MASTER_COLS = 5,       SQLBT_MASTER_COL_ROOT = 3,  SQLBT_MASTER_COL_SQL = 4,
    SQLBT_MAX_DEPTH = 64,      SQLBT_MAX_PAYLOAD = 16 * 1024 * 1024,                    SQLBT_DEFAULT_MAX_ROWS = 2000,
    SQLBT_HARD_MAX_ROWS = 100000, SQLBT_INIT_ROW_CAP = 64,  SQLBT_EST_MAX_PAGES = 2048, SQLBT_MASTER_ARENA_KB = 32,
    SQLBT_BIT_SHIFT = 3,       SQLBT_BIT_MASK = 7,          SQLBT_BYTE_3 = 3,           SQLBT_U32_BYTES = 4,
    SQLBT_BITS_PER_BYTE = 8,   SQLBT_F64_EXP_SHIFT = 52,    SQLBT_F64_SIGN_SHIFT = 63,  SQLBT_F64_EXP_INF = 0x7FF,
    SQLBT_F64_EXP_MAX = 309,   SQLBT_F64_EXP_MIN = -325,    SQLBT_UTF16_HI_LO = 0xD800, SQLBT_UTF16_HI_HI = 0xDBFF,
    SQLBT_UTF16_LO_LO = 0xDC00, SQLBT_UTF16_LO_HI = 0xDFFF, SQLBT_UTF16_SURR_SHIFT = 10, SQLBT_UTF16_SURR_BASE = 0x10000,
    SQLBT_UTF16_SURR_MASK = 0x3FF, SQLBT_UTF8_EXP_MUL = 3,  SQLBT_UTF16_PAIR_BYTES = 4,
    SQLBT_MODE_TABLE = 0,      SQLBT_MODE_MASTER = 1,       SQLBT_MODE_COUNT = 2,
};

static const u64 SQLBT_F64_FRAC_MASK = 0x000FFFFFFFFFFFFFull;
static const f64 SQLBT_F64_SCI_HI = 1.0e14, SQLBT_F64_SCI_LO = 1.0e-6, SQLBT_F64_TEN = 10.0, SQLBT_F64_TENTH = 0.1;

typedef struct {
    char type[SQLBT_TYPE_CAP]; /* "table", "view", "index", "trigger" */
    char name[SQLBT_NAME_CAP];
    char tbl_name[SQLBT_NAME_CAP];
    u32  root_page;
    char ddl[SQLBT_DDL_CAP];
    i32  col_count;
    char col_names[SQLBT_MAX_COLS][SQLBT_COL_NAME_CAP];
    u8   col_pk[SQLBT_MAX_COLS];
    i64  est_rows;
} SqlBtObject;

typedef struct {
    const u8    *data;
    isize        len;
    u32          page_size;
    u32          page_count;
    u32          usable_size;
    u32          text_enc; /* 1=UTF8, 2=UTF16LE, 3=UTF16BE */
    SqlBtObject *objs;
    i32          obj_count;
} SqlBtDb;

typedef struct {
    i32  col_count;
    Str *col_names;
    u8  *col_pk;
    i64  row_count;
    i64 *rowids;      /* row_count */
    Str *cells;       /* row_count * col_count */
    u8  *cell_null;   /* row_count * col_count (1 if SQL NULL) */
} SqlBtResult;

/* ---- Low-Level Big-Endian, Varint & Page Helpers ---- */

static inline u16 sqlbt_rd16(const u8 *p) { return (u16)(((u32)p[0] << 8) | (u32)p[1]); }
static inline u32 sqlbt_rd32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[SQLBT_BYTE_3];
}
static inline u64 sqlbt_rd64(const u8 *p) {
    return ((u64)sqlbt_rd32(p) << 32) | (u64)sqlbt_rd32(p + SQLBT_U32_BYTES);
}
static inline u16 sqlbt_rd_u16_end(const u8 *p, b32 be) {
    return be ? sqlbt_rd16(p) : (u16)((u32)p[0] | ((u32)p[1] << 8));
}

static isize sqlbt_varint(const u8 *p, isize avail, u64 *out) {
    u64 v = 0;
    for (isize i = 0; i < SQLBT_VARINT_MAX && i < avail; ++i) {
        u8 b = p[i];
        if (i == SQLBT_VARINT_LAST) {
            *out = (v << 8) | (u64)b;
            return i + 1;
        }
        v = (v << SQLBT_VARINT_BITS) | (u64)(b & SQLBT_VARINT_MASK);
        if ((b & SQLBT_VARINT_CONT) == 0) {
            *out = v;
            return i + 1;
        }
    }
    *out = 0;
    return 0;
}

static inline b32 sqlbt_vis_mark(u8 *vis, u32 page_no) {
    usize idx = (usize)(page_no >> SQLBT_BIT_SHIFT);
    u8 bit = (u8)(1u << (page_no & SQLBT_BIT_MASK));
    if (vis[idx] & bit) return 0;
    vis[idx] |= bit;
    return 1;
}

static inline const u8 *sqlbt_page_ptr(const SqlBtDb *db, u32 page_no) {
    if (page_no < 1 || page_no > db->page_count) return 0;
    isize off = (isize)(page_no - 1u) * (isize)db->page_size;
    return (off >= 0 && off + (isize)db->usable_size <= db->len) ? (db->data + off) : 0;
}

/* ---- Record Value Decoding (UTF-16, Signed Ints, IEEE-754 f64, BLOB) ---- */

static Str sqlbt_decode_utf16(Arena *a, const u8 *src, isize len, b32 be) {
    if (len < 2) return STR_EMPTY;
    isize cap = (len / 2) * SQLBT_UTF8_EXP_MUL + 1, out_n = 0;
    u8 *dst = arena_push_raw(a, u8, cap);
    for (isize i = 0; i + 1 < len; i += 2) {
        u16 u0 = sqlbt_rd_u16_end(src + i, be);
        u32 cp = u0;
        if (u0 >= SQLBT_UTF16_HI_LO && u0 <= SQLBT_UTF16_HI_HI && i + SQLBT_UTF16_PAIR_BYTES <= len) {
            u16 u1 = sqlbt_rd_u16_end(src + i + 2, be);
            if (u1 >= SQLBT_UTF16_LO_LO && u1 <= SQLBT_UTF16_LO_HI) {
                cp = SQLBT_UTF16_SURR_BASE + (((u32)(u0 - SQLBT_UTF16_HI_LO) << SQLBT_UTF16_SURR_SHIFT) |
                                              ((u32)(u1 - SQLBT_UTF16_LO_LO) & SQLBT_UTF16_SURR_MASK));
                i += 2;
            }
        }
        u8 enc[UTF8_LEN_4];
        isize elen = utf8_encode(cp, enc);
        if (out_n + elen < cap) {
            mem_copy(dst + out_n, enc, (usize)elen);
            out_n += elen;
        }
    }
    dst[out_n] = 0;
    return str_make(dst, out_n);
}

static i64 sqlbt_rd_signed(const u8 *p, isize nbytes) {
    u64 u = 0;
    for (isize i = 0; i < nbytes; ++i) u = (u << 8) | (u64)p[i];
    if (nbytes < SQLBT_LEN_I64) {
        u32 bits = (u32)(nbytes * SQLBT_BITS_PER_BYTE);
        if (u & (1ull << (bits - 1u))) u |= ~((1ull << bits) - 1ull);
    }
    return (i64)u;
}

static Str sqlbt_fmt_f64(Arena *a, u64 bits) {
    u32 exp = (u32)((bits >> SQLBT_F64_EXP_SHIFT) & SQLBT_F64_EXP_INF);
    b32 neg = (bits >> SQLBT_F64_SIGN_SHIFT) != 0;
    if (exp == SQLBT_F64_EXP_INF) {
        return str_clone(a, (bits & SQLBT_F64_FRAC_MASK) ? STR("NaN") : (neg ? STR("-Inf") : STR("Inf")));
    }
    f64 d = 0.0;
    mem_copy(&d, &bits, sizeof(d));
    if (d == 0.0) return str_clone(a, neg ? STR("-0") : STR("0"));
    f64 mag = f64_abs(d);
    if (mag >= SQLBT_F64_SCI_HI || mag < SQLBT_F64_SCI_LO) {
        i32 e10 = 0;
        for (; mag >= SQLBT_F64_TEN && e10 < SQLBT_F64_EXP_MAX; ++e10) mag *= SQLBT_F64_TENTH;
        for (; mag < 1.0 && e10 > SQLBT_F64_EXP_MIN; --e10) mag *= SQLBT_F64_TEN;
        return str_fmt(a, "%s%.6ge%+d", neg ? "-" : "", mag, e10);
    }
    return str_fmt(a, "%.9g", d);
}

static u64 sqlbt_st_len(u64 st) {
    if (st == 0 || (st >= SQLBT_ST_ZERO && st <= SQLBT_ST_RES2)) return 0;
    if (st <= SQLBT_ST_I32) return st;
    if (st == SQLBT_ST_I48) return SQLBT_LEN_I48;
    if (st == SQLBT_ST_I64 || st == SQLBT_ST_F64) return SQLBT_LEN_I64;
    return (st - ((st & 1ull) ? (u64)SQLBT_ST_TEXT_MIN : (u64)SQLBT_ST_BLOB_MIN)) >> 1;
}

static Str sqlbt_decode_val(const SqlBtDb *db, Arena *a, u64 st, const u8 *p, isize vlen, u8 *is_null) {
    *is_null = 0;
    if (st == 0 || st == SQLBT_ST_RES1 || st == SQLBT_ST_RES2) {
        *is_null = 1;
        return STR_EMPTY;
    }
    if (st == SQLBT_ST_ZERO) return str_clone(a, STR("0"));
    if (st == SQLBT_ST_ONE) return str_clone(a, STR("1"));
    if (st >= 1 && st <= SQLBT_ST_I64) return str_fmt(a, "%lld", sqlbt_rd_signed(p, vlen));
    if (st == SQLBT_ST_F64) return sqlbt_fmt_f64(a, sqlbt_rd64(p));
    if ((st & 1ull) == 0) return str_fmt(a, "<BLOB %lld bytes>", (i64)vlen);
    if (db->text_enc == SQLBT_ENC_UTF16LE) return sqlbt_decode_utf16(a, p, vlen, 0);
    if (db->text_enc == SQLBT_ENC_UTF16BE) return sqlbt_decode_utf16(a, p, vlen, 1);
    return str_clone(a, str_make(p, vlen));
}

/* ---- CREATE TABLE DDL Lexer & Column / Primary Key Parser ---- */

typedef struct { const u8 *s; isize len, pos; } SqlBtLex;
typedef struct { Str text; b32 quoted; u8 qchar, punct; } SqlBtTok;

static inline b32 sqlbt_tok_kw(const SqlBtTok *t, Str kw) {
    return !t->quoted && !t->punct && str_eq_nocase(t->text, kw);
}

static b32 sqlbt_lex_next(SqlBtLex *lx, SqlBtTok *tok) {
    while (lx->pos < lx->len) {
        if (ascii_is_space(lx->s[lx->pos])) {
            lx->pos++;
        } else if (lx->pos + 1 < lx->len && lx->s[lx->pos] == '-' && lx->s[lx->pos + 1] == '-') {
            for (lx->pos += 2; lx->pos < lx->len && lx->s[lx->pos] != '\n'; ++lx->pos) {}
        } else if (lx->pos + 1 < lx->len && lx->s[lx->pos] == '/' && lx->s[lx->pos + 1] == '*') {
            for (lx->pos += 2; lx->pos + 1 < lx->len && !(lx->s[lx->pos] == '*' && lx->s[lx->pos + 1] == '/'); ++lx->pos) {}
            lx->pos = isize_min(lx->len, lx->pos + 2);
        } else {
            break;
        }
    }
    if (lx->pos >= lx->len) return 0;
    u8 c = lx->s[lx->pos];
    mem_zero(tok, sizeof(*tok));
    if (c == '"' || c == '`' || c == '\'' || c == '[') {
        u8 cl = (c == '[') ? (u8)']' : c;
        isize start = ++lx->pos;
        for (; lx->pos < lx->len; ++lx->pos) {
            if (lx->s[lx->pos] != cl) continue;
            if (c != '[' && lx->pos + 1 < lx->len && lx->s[lx->pos + 1] == cl) {
                lx->pos++;
                continue;
            }
            break;
        }
        tok->text = str_make(lx->s + start, lx->pos - start);
        if (lx->pos < lx->len && lx->s[lx->pos] == cl) lx->pos++;
        tok->quoted = 1;
        tok->qchar = c;
        return 1;
    }
    if (ascii_is_alnum(c) || c == '_' || c >= (u8)UTF8_ASCII_LIMIT) {
        isize start = lx->pos;
        while (lx->pos < lx->len && (ascii_is_alnum(lx->s[lx->pos]) || lx->s[lx->pos] == '_' ||
               lx->s[lx->pos] == '$' || lx->s[lx->pos] >= (u8)UTF8_ASCII_LIMIT)) lx->pos++;
        tok->text = str_make(lx->s + start, lx->pos - start);
        return 1;
    }
    tok->text = str_make(lx->s + lx->pos++, 1);
    tok->punct = c;
    return 1;
}

static isize sqlbt_unquote_ident(const SqlBtTok *tok, char *dst, isize cap) {
    isize n = 0;
    for (isize i = 0; i < tok->text.len && n + 1 < cap; ++i) {
        u8 ch = tok->text.data[i];
        dst[n++] = (char)ch;
        if (tok->quoted && tok->qchar != '[' && ch == tok->qchar &&
            i + 1 < tok->text.len && tok->text.data[i + 1] == tok->qchar) i++;
    }
    if (cap > 0) dst[n] = 0;
    return n;
}

static void sqlbt_mark_pk_list(SqlBtLex *lx, i32 col_count,
                               const char col_names[SQLBT_MAX_COLS][SQLBT_COL_NAME_CAP],
                               u8 *pk_flags, i32 *depth) {
    SqlBtTok t = {0};
    if (!sqlbt_lex_next(lx, &t) || t.punct != '(') return;
    i32 base_d = (*depth)++;
    b32 exp_col = 1;
    char cname[SQLBT_COL_NAME_CAP];
    while (*depth > base_d && sqlbt_lex_next(lx, &t)) {
        if (t.punct == '(' || t.punct == ')') *depth += (t.punct == '(') ? 1 : -1;
        else if (*depth == base_d + 1 && t.punct == ',') exp_col = 1;
        else if (*depth == base_d + 1 && exp_col && !t.punct) {
            Str cs = str_make(cname, sqlbt_unquote_ident(&t, cname, SQLBT_COL_NAME_CAP));
            for (i32 k = 0; k < col_count; ++k) {
                if (str_eq_nocase(str_from_cstr(col_names[k]), cs)) pk_flags[k] = 1;
            }
            exp_col = 0;
        }
    }
}

static void sqlbt_parse_ddl(Str ddl, SqlBtObject *out_obj, const SqlBtObject *ref_obj, i32 *out_ipk) {
    if (out_ipk) *out_ipk = IDX_NONE;
    if (ddl.len <= 0) return;
    SqlBtLex lx = { ddl.data, ddl.len, 0 };
    SqlBtTok t = {0};
    while (sqlbt_lex_next(&lx, &t) && t.punct != '(') {}
    if (t.punct != '(') return;
    u8 is_int[SQLBT_MAX_COLS] = {0}, pk_flags[SQLBT_MAX_COLS] = {0};
    i32 col_cnt = 0, depth = 1, cur_col = IDX_NONE;
    b32 at_start = 1, skip = 0, exp_type = 0, saw_pri = 0;
    while (depth > 0 && sqlbt_lex_next(&lx, &t)) {
        if (t.punct == '(' || t.punct == ')') {
            depth += (t.punct == '(') ? 1 : -1;
            saw_pri = 0;
        } else if (depth == 1 && t.punct == ',') {
            at_start = 1;
            skip = exp_type = saw_pri = 0;
            cur_col = IDX_NONE;
        } else if (depth == 1 && !skip && at_start) {
            at_start = 0;
            if (sqlbt_tok_kw(&t, STR("CONSTRAINT"))) {
                SqlBtTok tmp = {0};
                if (!sqlbt_lex_next(&lx, &tmp) || !sqlbt_lex_next(&lx, &t)) break;
            }
            if (sqlbt_tok_kw(&t, STR("PRIMARY"))) {
                SqlBtTok ktok = {0};
                const SqlBtObject *so = out_obj ? out_obj : ref_obj;
                if (sqlbt_lex_next(&lx, &ktok) && sqlbt_tok_kw(&ktok, STR("KEY")) && so) {
                    sqlbt_mark_pk_list(&lx, out_obj ? col_cnt : so->col_count, so->col_names, pk_flags, &depth);
                }
                skip = 1;
            } else if (sqlbt_tok_kw(&t, STR("UNIQUE")) || sqlbt_tok_kw(&t, STR("CHECK")) ||
                       sqlbt_tok_kw(&t, STR("FOREIGN")) || t.punct || col_cnt >= SQLBT_MAX_COLS) {
                skip = 1;
            } else {
                cur_col = col_cnt++;
                if (out_obj) sqlbt_unquote_ident(&t, out_obj->col_names[cur_col], SQLBT_COL_NAME_CAP);
                exp_type = 1;
            }
        } else if (depth == 1 && !skip && cur_col >= 0) {
            if (exp_type) {
                exp_type = 0;
                if (sqlbt_tok_kw(&t, STR("INTEGER"))) is_int[cur_col] = 1;
            }
            if (sqlbt_tok_kw(&t, STR("PRIMARY"))) saw_pri = 1;
            else {
                if (saw_pri && sqlbt_tok_kw(&t, STR("KEY"))) pk_flags[cur_col] = 1;
                saw_pri = 0;
            }
        }
    }
    i32 pk_count = 0, pk_idx = IDX_NONE;
    for (i32 i = 0; i < col_cnt; ++i) {
        if (out_obj) out_obj->col_pk[i] = pk_flags[i];
        if (pk_flags[i]) {
            pk_count++;
            pk_idx = i;
        }
    }
    if (out_obj) out_obj->col_count = col_cnt;
    if (out_ipk && pk_count == 1 && pk_idx >= 0 && is_int[pk_idx]) *out_ipk = pk_idx;
}

/* ---- Table B-Tree Traversal & Payload Assembly ---- */

typedef struct {
    u64      stypes[SQLBT_MAX_COLS];
    isize    voffs[SQLBT_MAX_COLS], vlens[SQLBT_MAX_COLS], ovf_cap;
    Str      row_cells[SQLBT_MAX_COLS], *cells, filter;
    u8       row_nulls[SQLBT_MAX_COLS], *ovf_buf, *visited, *cell_null;
    usize    vis_bytes;
    i64     *rowids, row_count, row_cap, max_rows;
    i32      col_count, ipk_col, mode, pages_seen;
    Arena   *arena;
    SqlBtDb *master_db;
} SqlBtScanCtx;

static SqlBtScanCtx *sqlbt_ctx_alloc(const SqlBtDb *db) {
    usize vb = (usize)((db->page_count >> SQLBT_BIT_SHIFT) + 2u);
    SqlBtScanCtx *ctx = (SqlBtScanCtx *)os_mem_calloc(1, sizeof(SqlBtScanCtx));
    u8 *vis = ctx ? (u8 *)os_mem_calloc(vb, 1) : 0;
    if (!ctx || !vis) {
        os_mem_free(ctx);
        os_mem_free(vis);
        return 0;
    }
    ctx->visited = vis;
    ctx->vis_bytes = vb;
    ctx->ipk_col = IDX_NONE;
    return ctx;
}

static void sqlbt_ctx_free(SqlBtScanCtx *ctx) {
    if (!ctx) return;
    os_mem_free(ctx->rowids);
    os_mem_free(ctx->cells);
    os_mem_free(ctx->cell_null);
    os_mem_free(ctx->ovf_buf);
    os_mem_free(ctx->visited);
    os_mem_free(ctx);
}

static const u8 *sqlbt_assemble_payload(const SqlBtDb *db, const u8 *page, isize local_off,
                                        isize local_len, isize total_len, SqlBtScanCtx *ctx) {
    if (local_len == total_len) return page + local_off;
    if (local_off + local_len + SQLBT_OVF_NEXT_BYTES > (isize)db->usable_size) return 0;
    if (total_len > ctx->ovf_cap) {
        u8 *nb = (u8 *)os_mem_realloc(ctx->ovf_buf, (usize)total_len);
        if (!nb) return 0;
        ctx->ovf_buf = nb;
        ctx->ovf_cap = total_len;
    }
    mem_copy(ctx->ovf_buf, page + local_off, (usize)local_len);
    u32 ovf_pg = sqlbt_rd32(page + local_off + local_len);
    isize copied = local_len, chunk_cap = (isize)db->usable_size - SQLBT_OVF_NEXT_BYTES;
    for (u32 hops = 0; copied < total_len; ++hops) {
        const u8 *op = (ovf_pg != 0 && hops < db->page_count) ? sqlbt_page_ptr(db, ovf_pg) : 0;
        if (!op) return 0;
        isize take = isize_min(total_len - copied, chunk_cap);
        mem_copy(ctx->ovf_buf + copied, op + SQLBT_OVF_NEXT_BYTES, (usize)take);
        copied += take;
        ovf_pg = sqlbt_rd32(op);
    }
    return ctx->ovf_buf;
}

static b32 sqlbt_parse_record_hdr(const u8 *pay, isize pay_len, SqlBtScanCtx *ctx, i32 *out_ncols) {
    u64 hdr_sz = 0;
    isize pos = sqlbt_varint(pay, pay_len, &hdr_sz);
    if (pos <= 0 || hdr_sz < (u64)pos || hdr_sz > (u64)pay_len) return 0;
    isize hdr_end = (isize)hdr_sz, val_off = hdr_end;
    i32 ncols = 0;
    while (pos < hdr_end && ncols < SQLBT_MAX_COLS) {
        u64 st = 0;
        isize vn = sqlbt_varint(pay + pos, hdr_end - pos, &st);
        u64 vlen = (vn > 0) ? sqlbt_st_len(st) : 0;
        if (vn <= 0 || vlen > (u64)(pay_len - val_off)) return 0;
        pos += vn;
        ctx->stypes[ncols] = st;
        ctx->voffs[ncols] = val_off;
        ctx->vlens[ncols++] = (isize)vlen;
        val_off += (isize)vlen;
    }
    *out_ncols = ncols;
    return 1;
}

static b32 sqlbt_grow_rows(SqlBtScanCtx *ctx) {
    b32 need_cells = (ctx->col_count > 0 && (!ctx->cells || !ctx->cell_null)) ? 1 : 0;
    if (ctx->row_count < ctx->row_cap && !need_cells) return 1;
    i64 next_cap = (ctx->row_count < ctx->row_cap) ? ctx->row_cap
                 : i64_min(ctx->max_rows, ctx->row_cap > 0 ? ctx->row_cap * 2 : SQLBT_INIT_ROW_CAP);
    if (ctx->row_count >= ctx->row_cap) {
        i64 *nr = (i64 *)os_mem_realloc(ctx->rowids, (usize)next_cap * sizeof(i64));
        if (!nr) return 0;
        ctx->rowids = nr;
    }
    if (ctx->col_count > 0) {
        b32 was_empty = (!ctx->cells || !ctx->cell_null) ? 1 : 0;
        usize cnt = (usize)next_cap * (usize)ctx->col_count;
        Str *nc = (Str *)os_mem_realloc(ctx->cells, cnt * sizeof(Str));
        u8 *nn = nc ? (u8 *)os_mem_realloc(ctx->cell_null, cnt) : 0;
        if (nc) ctx->cells = nc;
        if (!nc || !nn) return 0;
        ctx->cell_null = nn;
        if (was_empty && ctx->row_count > 0) {
            usize prior = (usize)ctx->row_count * (usize)ctx->col_count;
            mem_zero(ctx->cells, prior * sizeof(Str));
            mem_zero(ctx->cell_null, prior);
        }
    }
    ctx->row_cap = next_cap;
    return 1;
}

static void sqlbt_handle_master_row(const SqlBtDb *db, const u8 *pay, i32 ncols, SqlBtScanCtx *ctx) {
    if (ncols < SQLBT_MASTER_COLS || ctx->master_db->obj_count >= SQLBT_MAX_OBJS) return;
    ArenaTemp mt = arena_temp_begin(ctx->arena);
    Str cols[SQLBT_MASTER_COLS];
    for (i32 i = 0; i < SQLBT_MASTER_COLS; ++i) {
        u8 nul = 0;
        cols[i] = sqlbt_decode_val(db, ctx->arena, ctx->stypes[i], pay + ctx->voffs[i], ctx->vlens[i], &nul);
    }
    if (cols[0].len > 0 && cols[1].len > 0) {
        SqlBtObject *obj = &ctx->master_db->objs[ctx->master_db->obj_count++];
        cstr_copy(obj->type, SQLBT_TYPE_CAP, cols[0]);
        cstr_copy(obj->name, SQLBT_NAME_CAP, cols[1]);
        cstr_copy(obj->tbl_name, SQLBT_NAME_CAP, cols[2]);
        i64 rp = 0;
        if (str_parse_i64(cols[SQLBT_MASTER_COL_ROOT], &rp) && rp > 0 && rp <= (i64)db->page_count) {
            obj->root_page = (u32)rp;
        }
        if (cols[SQLBT_MASTER_COL_SQL].len > 0) {
            cstr_copy(obj->ddl, SQLBT_DDL_CAP, cols[SQLBT_MASTER_COL_SQL]);
            if (str_eq_nocase(cols[0], STR("table"))) sqlbt_parse_ddl(cols[SQLBT_MASTER_COL_SQL], obj, 0, 0);
        }
    }
    arena_temp_end(mt);
}

static void sqlbt_handle_table_row(const SqlBtDb *db, i64 rowid, const u8 *pay, i32 ncols, SqlBtScanCtx *ctx) {
    if (ctx->row_count >= ctx->max_rows) return;
    if (ctx->col_count == 0 && ncols > 0) ctx->col_count = i32_min(ncols, SQLBT_MAX_COLS);
    ArenaTemp rt = arena_temp_begin(ctx->arena);
    b32 matched = (ctx->filter.len <= 0);
    for (i32 c = 0; c < ctx->col_count; ++c) {
        u8 is_null = 1;
        Str v = (c < ncols)
            ? sqlbt_decode_val(db, ctx->arena, ctx->stypes[c], pay + ctx->voffs[c], ctx->vlens[c], &is_null)
            : STR_EMPTY;
        if (is_null && c == ctx->ipk_col) {
            v = str_fmt(ctx->arena, "%lld", rowid);
            is_null = 0;
        }
        ctx->row_cells[c] = v;
        ctx->row_nulls[c] = is_null;
        if (!matched && !is_null && str_contains_nocase(v, ctx->filter)) matched = 1;
    }
    if (!matched || !sqlbt_grow_rows(ctx)) {
        arena_temp_end(rt);
        return;
    }
    i64 r = ctx->row_count++;
    ctx->rowids[r] = rowid;
    if (ctx->col_count > 0) {
        isize base = (isize)r * (isize)ctx->col_count;
        mem_copy(ctx->cells + base, ctx->row_cells, (usize)ctx->col_count * sizeof(Str));
        mem_copy(ctx->cell_null + base, ctx->row_nulls, (usize)ctx->col_count);
    }
}

static b32 sqlbt_scan_done(const SqlBtScanCtx *ctx) {
    if (ctx->mode == SQLBT_MODE_MASTER) return ctx->master_db->obj_count >= SQLBT_MAX_OBJS;
    return (ctx->mode == SQLBT_MODE_COUNT) ? (ctx->pages_seen >= SQLBT_EST_MAX_PAGES) : (ctx->row_count >= ctx->max_rows);
}

static inline isize sqlbt_cell_off(const u8 *page, isize ptr_off, i32 idx, isize usable) {
    isize coff = (isize)sqlbt_rd16(page + ptr_off + (isize)idx * 2);
    return (coff >= ptr_off && coff < usable) ? coff : IDX_NONE;
}

static void sqlbt_walk_page(const SqlBtDb *db, u32 page_no, i32 depth, SqlBtScanCtx *ctx) {
    if (depth >= SQLBT_MAX_DEPTH || sqlbt_scan_done(ctx)) return;
    const u8 *page = sqlbt_page_ptr(db, page_no);
    if (!page || !sqlbt_vis_mark(ctx->visited, page_no)) return;
    ctx->pages_seen++;

    isize hdr_off = (page_no == 1u) ? SQLBT_FILE_HDR_LEN : 0, usable = (isize)db->usable_size;
    if (hdr_off + SQLBT_BTREE_LEAF_HDR > usable) return;
    u8 ptype = page[hdr_off];
    if (ptype != SQLBT_PTYPE_INT_TBL && ptype != SQLBT_PTYPE_LEAF_TBL) return;
    i32 cell_cnt = (i32)sqlbt_rd16(page + hdr_off + SQLBT_OFF_CELL_CNT);
    isize ptr_off = hdr_off + ((ptype == SQLBT_PTYPE_INT_TBL) ? SQLBT_BTREE_INT_HDR : SQLBT_BTREE_LEAF_HDR);
    if (ptr_off + (isize)cell_cnt * 2 > usable) return;
    if (ptype == SQLBT_PTYPE_INT_TBL) {
        for (i32 i = 0; i < cell_cnt && !sqlbt_scan_done(ctx); ++i) {
            isize coff = sqlbt_cell_off(page, ptr_off, i, usable - SQLBT_U32_BYTES + 1);
            if (coff >= 0) sqlbt_walk_page(db, sqlbt_rd32(page + coff), depth + 1, ctx);
        }
        sqlbt_walk_page(db, sqlbt_rd32(page + hdr_off + SQLBT_OFF_RIGHT_CHILD), depth + 1, ctx);
        return;
    }
    if (ctx->mode == SQLBT_MODE_COUNT) {
        ctx->row_count += (i64)cell_cnt;
        return;
    }
    isize x_lim = usable - SQLBT_LEAF_X_SUB, ovf_span = usable - SQLBT_OVF_NEXT_BYTES;
    isize m_lim = ((usable - SQLBT_LEAF_M_SUB1) * SQLBT_LEAF_M_MUL / SQLBT_LEAF_M_DIV) - SQLBT_LEAF_M_SUB2;
    if (x_lim <= 0 || m_lim <= 0 || ovf_span <= 0) return;
    for (i32 i = 0; i < cell_cnt && !sqlbt_scan_done(ctx); ++i) {
        isize coff = sqlbt_cell_off(page, ptr_off, i, usable);
        if (coff < 0) continue;
        u64 plen_u = 0, rowid_u = 0;
        isize n1 = sqlbt_varint(page + coff, usable - coff, &plen_u);
        if (n1 <= 0 || plen_u == 0 || plen_u > (u64)SQLBT_MAX_PAYLOAD || plen_u > (u64)db->len) continue;
        isize n2 = sqlbt_varint(page + coff + n1, usable - (coff + n1), &rowid_u);
        if (n2 <= 0) continue;
        isize plen = (isize)plen_u, local_off = coff + n1 + n2, local_len = plen;
        if (plen > x_lim) {
            isize k_lim = m_lim + ((plen - m_lim) % ovf_span);
            local_len = (k_lim <= x_lim) ? k_lim : m_lim;
        }
        if (local_len < 0 || local_off + local_len > usable) continue;
        const u8 *pay = sqlbt_assemble_payload(db, page, local_off, local_len, plen, ctx);
        i32 ncols = 0;
        if (!pay || !sqlbt_parse_record_hdr(pay, plen, ctx, &ncols)) continue;
        if (ctx->mode == SQLBT_MODE_MASTER) sqlbt_handle_master_row(db, pay, ncols, ctx);
        else sqlbt_handle_table_row(db, (i64)rowid_u, pay, ncols, ctx);
    }
}

/* ---- Numeric-Aware Stable Merge Sort ---- */

static b32 sqlbt_is_strict_num(Str s) {
    s = str_trim(s);
    if (s.len <= 0) return 0;
    isize i = (s.data[0] == '-' || s.data[0] == '+') ? 1 : 0;
    b32 any = 0;
    for (; i < s.len && ascii_is_digit(s.data[i]); ++i) any = 1;
    if (i < s.len && s.data[i] == '.') for (i++; i < s.len && ascii_is_digit(s.data[i]); ++i) any = 1;
    if (!any) return 0;
    if (i < s.len && (s.data[i] == 'e' || s.data[i] == 'E')) {
        if (++i < s.len && (s.data[i] == '-' || s.data[i] == '+')) i++;
        if (i >= s.len || !ascii_is_digit(s.data[i])) return 0;
        while (i < s.len && ascii_is_digit(s.data[i])) i++;
    }
    return i == s.len;
}

static i32 sqlbt_cmp_cells(const SqlBtScanCtx *ctx, i64 ra, i64 rb, i32 sort_col, b32 desc) {
    isize ia = (isize)ra * (isize)ctx->col_count + (isize)sort_col;
    isize ib = (isize)rb * (isize)ctx->col_count + (isize)sort_col;
    u8 na = ctx->cell_null[ia], nb = ctx->cell_null[ib];
    i32 cmp = 0;
    if (na || nb) cmp = (na == nb) ? 0 : (na ? -1 : 1);
    else {
        Str sa = ctx->cells[ia], sb = ctx->cells[ib];
        i64 ia_v = 0, ib_v = 0;
        f64 fa_v = 0.0, fb_v = 0.0;
        if (str_parse_i64(sa, &ia_v) && str_parse_i64(sb, &ib_v)) cmp = (ia_v > ib_v) - (ia_v < ib_v);
        else if (sqlbt_is_strict_num(sa) && sqlbt_is_strict_num(sb) &&
                 str_parse_f64(sa, &fa_v) && str_parse_f64(sb, &fb_v)) cmp = (fa_v > fb_v) - (fa_v < fb_v);
        else {
            isize mn = isize_min(sa.len, sb.len);
            for (isize k = 0; k < mn && cmp == 0; ++k) cmp = (i32)ascii_lower(sa.data[k]) - (i32)ascii_lower(sb.data[k]);
            if (cmp == 0 && sa.len != sb.len) cmp = (sa.len < sb.len) ? -1 : 1;
            if (cmp == 0) cmp = mem_cmp(sa.data, sb.data, (usize)mn);
        }
    }
    return desc ? -cmp : cmp;
}

static void sqlbt_merge_sort(const SqlBtScanCtx *ctx, i64 *ord, i64 *tmp, i64 n, i32 sort_col, b32 desc) {
    for (i64 width = 1; width < n; width *= 2) {
        for (i64 lo = 0; lo < n; lo += width * 2) {
            i64 mid = i64_min(lo + width, n), hi = i64_min(lo + width * 2, n), i = lo, j = mid, k = lo;
            while (i < mid && j < hi) tmp[k++] = (sqlbt_cmp_cells(ctx, ord[i], ord[j], sort_col, desc) <= 0) ? ord[i++] : ord[j++];
            while (i < mid) tmp[k++] = ord[i++];
            while (j < hi) tmp[k++] = ord[j++];
        }
        mem_copy(ord, tmp, (usize)n * sizeof(i64));
    }
}

/* ---- Public API ---- */

static b32 sqlbt_probe_magic(Str head) {
    static const char kMagic[SQLBT_MAGIC_LEN] = "SQLite format 3";
    return head.data && head.len >= SQLBT_MAGIC_LEN && mem_eq(head.data, kMagic, SQLBT_MAGIC_LEN);
}

static void sqlbt_free(SqlBtDb *db) {
    if (!db) return;
    os_mem_free(db->objs);
    mem_zero(db, sizeof(*db));
}

static b32 sqlbt_open(SqlBtDb *db, const u8 *bytes, isize len) {
    if (!db) return 0;
    mem_zero(db, sizeof(*db));
    if (!bytes || len < SQLBT_FILE_HDR_LEN || !sqlbt_probe_magic(str_make(bytes, len))) return 0;
    u32 ps = (u32)sqlbt_rd16(bytes + SQLBT_OFF_PAGE_SIZE);
    if (ps == 1u) ps = SQLBT_PAGE_MAX;
    if (ps < SQLBT_PAGE_MIN || ps > SQLBT_PAGE_MAX || (ps & (ps - 1u)) != 0u || len < (isize)ps) return 0;
    u32 res = (u32)bytes[SQLBT_OFF_RESERVED], enc = sqlbt_rd32(bytes + SQLBT_OFF_TEXT_ENC);
    if (enc == 0u) enc = SQLBT_ENC_UTF8;
    if (res >= ps || (ps - res) < SQLBT_USABLE_MIN || enc > SQLBT_ENC_UTF16BE) return 0;

    db->data = bytes;
    db->len = len;
    db->page_size = ps;
    db->page_count = (u32)((usize)len / (usize)ps);
    db->usable_size = ps - res;
    db->text_enc = enc;
    db->objs = (SqlBtObject *)os_mem_calloc(SQLBT_MAX_OBJS, sizeof(SqlBtObject));
    SqlBtScanCtx *ctx = db->objs ? sqlbt_ctx_alloc(db) : 0;
    if (!ctx) {
        sqlbt_free(db);
        return 0;
    }
    Arena ma = arena_create(KB(SQLBT_MASTER_ARENA_KB));
    ctx->arena = &ma;
    ctx->mode = SQLBT_MODE_MASTER;
    ctx->master_db = db;
    ctx->col_count = SQLBT_MASTER_COLS;
    sqlbt_walk_page(db, 1u, 0, ctx);

    ctx->mode = SQLBT_MODE_COUNT;
    for (i32 i = 0; i < db->obj_count; ++i) {
        SqlBtObject *obj = &db->objs[i];
        if (obj->root_page >= 1u && obj->root_page <= db->page_count &&
            str_eq_nocase(str_from_cstr(obj->type), STR("table"))) {
            mem_zero(ctx->visited, ctx->vis_bytes);
            ctx->pages_seen = 0;
            ctx->row_count = 0;
            sqlbt_walk_page(db, obj->root_page, 0, ctx);
            obj->est_rows = ctx->row_count;
        }
    }
    arena_destroy(&ma);
    sqlbt_ctx_free(ctx);
    return 1;
}

static b32 sqlbt_read_table(const SqlBtDb *db, i32 obj_idx, Arena *a,
                            i64 max_rows, Str filter_substr,
                            i32 sort_col, b32 sort_desc, SqlBtResult *out) {
    if (!db || !a || !out || obj_idx < 0 || obj_idx >= db->obj_count) return 0;
    mem_zero(out, sizeof(*out));
    const SqlBtObject *obj = &db->objs[obj_idx];
    const u8 *rpage = sqlbt_page_ptr(db, obj->root_page);
    isize rhdr = (obj->root_page == 1u) ? SQLBT_FILE_HDR_LEN : 0;
    if (!rpage || rhdr + SQLBT_BTREE_LEAF_HDR > (isize)db->usable_size) return 0;
    if (rpage[rhdr] != SQLBT_PTYPE_INT_TBL && rpage[rhdr] != SQLBT_PTYPE_LEAF_TBL) return 0;
    SqlBtScanCtx *ctx = sqlbt_ctx_alloc(db);
    if (!ctx) return 0;
    if (obj->ddl[0]) sqlbt_parse_ddl(str_from_cstr(obj->ddl), 0, obj, &ctx->ipk_col);
    ctx->arena = a;
    ctx->mode = SQLBT_MODE_TABLE;
    ctx->max_rows = (max_rows <= 0) ? SQLBT_DEFAULT_MAX_ROWS : i64_min(max_rows, SQLBT_HARD_MAX_ROWS);
    ctx->col_count = i32_clamp(0, obj->col_count, SQLBT_MAX_COLS);
    ctx->filter = filter_substr;
    sqlbt_walk_page(db, obj->root_page, 0, ctx);

    i32 ncol = ctx->col_count;
    i64 nrow = ctx->row_count;
    out->col_count = ncol;
    out->row_count = nrow;
    if (ncol > 0) {
        out->col_names = arena_push(a, Str, ncol);
        out->col_pk = arena_push(a, u8, ncol);
        for (i32 c = 0; c < ncol; ++c) {
            b32 has = (c < obj->col_count && obj->col_names[c][0] != 0);
            out->col_names[c] = has ? str_clone(a, str_from_cstr(obj->col_names[c])) : str_fmt(a, "col%d", c);
            out->col_pk[c] = has ? obj->col_pk[c] : 0;
        }
    }
    if (nrow > 0) {
        out->rowids = arena_push_raw(a, i64, nrow);
        if (ncol > 0) {
            out->cells = arena_push_raw(a, Str, (isize)nrow * (isize)ncol);
            out->cell_null = arena_push_raw(a, u8, (isize)nrow * (isize)ncol);
        }
        b32 do_sort = (sort_col >= 0 && sort_col < ncol && nrow > 1);
        i64 *ord = do_sort ? (i64 *)os_mem_alloc((usize)nrow * sizeof(i64)) : 0;
        i64 *tmp = (do_sort && ord) ? (i64 *)os_mem_alloc((usize)nrow * sizeof(i64)) : 0;
        b32 sorted = (do_sort && ord && tmp);
        if (sorted) {
            for (i64 r = 0; r < nrow; ++r) ord[r] = r;
            sqlbt_merge_sort(ctx, ord, tmp, nrow, sort_col, sort_desc);
        }
        for (i64 r = 0; r < nrow; ++r) {
            i64 src = sorted ? ord[r] : r;
            out->rowids[r] = ctx->rowids[src];
            if (ncol > 0) {
                isize doff = (isize)r * (isize)ncol, soff = (isize)src * (isize)ncol;
                mem_copy(out->cells + doff, ctx->cells + soff, (usize)ncol * sizeof(Str));
                mem_copy(out->cell_null + doff, ctx->cell_null + soff, (usize)ncol);
            }
        }
        os_mem_free(ord);
        os_mem_free(tmp);
    }
    sqlbt_ctx_free(ctx);
    return 1;
}
