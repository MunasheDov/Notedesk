#pragma once

/*
 * app/note_sheet_eval.h — Spreadsheet Recursive-Descent Formula Evaluator & Range Scanner (Pure C11).
 *
 * Included by app/note_sheet_bar.h (compiled via app/note_views.c). Exposes note_sheet_eval_cell_pub()
 * declared in app/note_ui.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_sheet_style.h"

enum {
    NSH_EVAL_MAX_CELLS  = 4096,
    NSH_EVAL_MAX_DEPTH  = 16,
    NSH_EVAL_MAX_CDEPTH = 8,
    NSH_EVAL_DEC_SCALE  = 10000,
    NSH_EVAL_DEC_DIGS   = 4,
    NSH_EVAL_DEC_BASE   = 10,
    NSH_EVAL_BUF_CAP    = 64,
    NSH_EVAL_MAX_COL_CH = 2,
};

static const f64 NSH_EVAL_MAX_ABS  = 1.0e13;
static const f64 NSH_EVAL_ROUND    = 0.5;
static const f64 NSH_EVAL_ZERO_EPS = 1.0e-12;

typedef u8 NoteSheetFnKind;
enum {
    NSH_FN_NONE    = 0,
    NSH_FN_SUM     = 1,
    NSH_FN_AVG     = 2,
    NSH_FN_MIN     = 3,
    NSH_FN_MAX     = 4,
    NSH_FN_COUNT   = 5,
    NSH_FN_COUNTA  = 6,
    NSH_FN_PRODUCT = 7,
};

typedef struct {
    f64 sum, prod, mn, mx;
    i32 num_cnt, non_empty, scanned;
} NshScanStats;

typedef struct {
    const NoteDoc *doc;
    Arena         *arena;
    Str            expr;
    isize          pos;
    u8            *lbuf;
    NoteTblCell   *cells;
    u8            *tbuf;
    u8             delim;
    i32            depth;
    i32            cell_depth;
    b32            div0;
    b32            err;
} NshEvalCtx;

static Str nsh_fmt_f64(f64 v, char *buf, isize cap) {
    if (!buf || cap <= 2 || v != v) return STR_EMPTY;
    b32 neg = (v < 0.0) ? 1 : 0;
    f64 av = neg ? -v : v;
    if (av >= NSH_EVAL_MAX_ABS) return STR_EMPTY;
    u64 scaled = (u64)(av * (f64)NSH_EVAL_DEC_SCALE + NSH_EVAL_ROUND);
    if (scaled == 0u) neg = 0;
    u64 ipart = scaled / (u64)NSH_EVAL_DEC_SCALE, fpart = scaled % (u64)NSH_EVAL_DEC_SCALE;
    char rev[NSH_EVAL_BUF_CAP];
    isize rlen = 0, p = 0;
    do {
        if (rlen + 1 < (isize)NSH_EVAL_BUF_CAP) rev[rlen++] = (char)('0' + (ipart % (u64)NSH_EVAL_DEC_BASE));
        ipart /= (u64)NSH_EVAL_DEC_BASE;
    } while (ipart > 0u);
    if (neg && p + 1 < cap) buf[p++] = '-';
    for (isize i = 0; i < rlen && p + 1 < cap; ++i) buf[p++] = rev[rlen - 1 - i];
    if (fpart > 0u && p + 2 < cap) {
        char fdigs[NSH_EVAL_DEC_DIGS];
        for (i32 d = NSH_EVAL_DEC_DIGS - 1; d >= 0; --d) {
            fdigs[d] = (char)('0' + (fpart % (u64)NSH_EVAL_DEC_BASE));
            fpart /= (u64)NSH_EVAL_DEC_BASE;
        }
        i32 flen = NSH_EVAL_DEC_DIGS;
        while (flen > 0 && fdigs[flen - 1] == '0') flen--;
        if (flen > 0) {
            buf[p++] = '.';
            for (i32 d = 0; d < flen && p + 1 < cap; ++d) buf[p++] = fdigs[d];
        }
    }
    buf[p] = 0;
    return str_make(buf, p);
}

static inline void nsh_skip_ws(Str s, isize *io_pos) { while (*io_pos < s.len && ascii_is_space(s.data[*io_pos])) (*io_pos)++; }

static void nsh_accum_val(NshScanStats *st, f64 v) {
    st->sum += v;
    if (st->num_cnt == 0) {
        st->prod = v;
        st->mn = v;
        st->mx = v;
    } else {
        st->prod *= v;
        if (v < st->mn) st->mn = v;
        if (v > st->mx) st->mx = v;
    }
    st->num_cnt++;
}

static b32 nsh_eval_formula_f64(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                i32 cell_depth, f64 *out_v, b32 *out_div0);

static void nsh_scan_rect(Arena *arena, const NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1,
                          i32 max_cells, i32 cell_depth, u8 *lbuf, NoteTblCell *cells, u8 *tbuf,
                          NshScanStats *st, b32 *io_div0) {
    i64 ra = i64_max(0, i64_min(r0, r1)), rb = i64_min(i64_max(r0, r1), doc_total_lines(doc) - 1);
    i32 ca = i32_clamp(0, i32_min(c0, c1), NOTE_TBL_MAX_COLS - 1), cb = i32_clamp(ca, i32_max(c0, c1), NOTE_TBL_MAX_COLS - 1);
    for (i64 r = ra; r <= rb && st->scanned < max_cells; ++r) {
        i64 got = doc_read_line(doc, r, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nc = (got > 0) ? note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells,
                                                NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0) : 0;
        for (i32 c = ca; c <= cb && st->scanned < max_cells; ++c) {
            st->scanned++;
            if (c >= nc || cells[c].text_len <= 0) continue;
            Str cell = str_trim(str_make(tbuf + cells[c].text_off, cells[c].text_len));
            if (cell.len <= 0) continue;
            st->non_empty++;
            f64 v = 0.0;
            if (cell.data[0] != '=') {
                if (note_tbl_str_is_numeric(cell, &v)) nsh_accum_val(st, v);
            } else if (arena && cell_depth < NSH_EVAL_MAX_CDEPTH) {
                b32 cdiv0 = 0;
                if (nsh_eval_formula_f64(arena, doc, delim, cell, cell_depth + 1, &v, &cdiv0)) {
                    nsh_accum_val(st, v);
                } else if (cdiv0 && io_div0) {
                    *io_div0 = 1;
                }
            }
        }
    }
}

static b32 nsh_parse_a1_ref(Str s, isize *io_pos, i64 *out_row, i32 *out_col) {
    isize p = *io_pos;
    nsh_skip_ws(s, &p);
    if (p < s.len && s.data[p] == '[') p++;
    if (p < s.len && s.data[p] == '.') p++;
    if (p < s.len && s.data[p] == '$') p++;
    i32 col = 0, letters = 0;
    while (p < s.len && ascii_is_alpha(s.data[p]) && letters < NSH_EVAL_MAX_COL_CH) {
        col = col * NOTE_TBL_ALPHA_BASE + (i32)(ascii_upper(s.data[p++]) - 'A' + 1);
        letters++;
    }
    if (letters <= 0 || (p < s.len && ascii_is_alpha(s.data[p]))) return 0;
    if (p < s.len && s.data[p] == '$') p++;
    isize d0 = p;
    i64 row1 = 0;
    while (p < s.len && ascii_is_digit(s.data[p])) {
        if (row1 < (i64)NOTE_TBL_SORT_MAX_ROWS) row1 = row1 * NSH_EVAL_DEC_BASE + (i64)(s.data[p] - '0');
        p++;
    }
    col -= 1;
    if (p == d0 || row1 <= 0 || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    if (p < s.len && s.data[p] == ']') p++;
    *io_pos = p;
    *out_row = row1 - 1;
    *out_col = col;
    return 1;
}

static NoteSheetFnKind nsh_match_fn(Str name) {
    if (str_eq_nocase(name, STR("SUM"))) return NSH_FN_SUM;
    if (str_eq_nocase(name, STR("AVG")) || str_eq_nocase(name, STR("AVERAGE"))) return NSH_FN_AVG;
    if (str_eq_nocase(name, STR("MIN"))) return NSH_FN_MIN;
    if (str_eq_nocase(name, STR("MAX"))) return NSH_FN_MAX;
    if (str_eq_nocase(name, STR("COUNT"))) return NSH_FN_COUNT;
    if (str_eq_nocase(name, STR("COUNTA"))) return NSH_FN_COUNTA;
    if (str_eq_nocase(name, STR("PRODUCT"))) return NSH_FN_PRODUCT;
    return NSH_FN_NONE;
}

static f64 nsh_eval_expr(NshEvalCtx *ctx);

static f64 nsh_eval_fn_call(NshEvalCtx *ctx, NoteSheetFnKind fn) {
    NshScanStats st = {0};
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] != ')') {
        while (!ctx->err && !ctx->div0) {
            nsh_skip_ws(ctx->expr, &ctx->pos);
            if (ctx->pos >= ctx->expr.len) {
                ctx->err = 1;
                return 0.0;
            }
            i64 r0 = 0, r1 = 0;
            i32 c0 = 0, c1 = 0;
            isize p1 = ctx->pos;
            b32 handled_ref = 0;
            if (nsh_parse_a1_ref(ctx->expr, &p1, &r0, &c0)) {
                nsh_skip_ws(ctx->expr, &p1);
                if (p1 < ctx->expr.len && ctx->expr.data[p1] == ':') {
                    p1++;
                    if (!nsh_parse_a1_ref(ctx->expr, &p1, &r1, &c1)) {
                        ctx->err = 1;
                        return 0.0;
                    }
                    ctx->pos = p1;
                    nsh_scan_rect(ctx->arena, ctx->doc, ctx->delim, r0, c0, r1, c1, NSH_EVAL_MAX_CELLS,
                                  ctx->cell_depth, ctx->lbuf, ctx->cells, ctx->tbuf, &st, &ctx->div0);
                    handled_ref = 1;
                } else if (p1 < ctx->expr.len &&
                           (ctx->expr.data[p1] == ',' || ctx->expr.data[p1] == ';' || ctx->expr.data[p1] == ')')) {
                    ctx->pos = p1;
                    nsh_scan_rect(ctx->arena, ctx->doc, ctx->delim, r0, c0, r0, c0, NSH_EVAL_MAX_CELLS,
                                  ctx->cell_depth, ctx->lbuf, ctx->cells, ctx->tbuf, &st, &ctx->div0);
                    handled_ref = 1;
                }
            }
            if (!handled_ref) {
                f64 v = nsh_eval_expr(ctx);
                if (ctx->err || ctx->div0) return 0.0;
                if (st.scanned < NSH_EVAL_MAX_CELLS) {
                    st.scanned++;
                    st.non_empty++;
                    nsh_accum_val(&st, v);
                }
            }
            nsh_skip_ws(ctx->expr, &ctx->pos);
            if (ctx->pos < ctx->expr.len && (ctx->expr.data[ctx->pos] == ',' || ctx->expr.data[ctx->pos] == ';')) {
                ctx->pos++;
                nsh_skip_ws(ctx->expr, &ctx->pos);
                if (ctx->pos >= ctx->expr.len || ctx->expr.data[ctx->pos] == ')') {
                    ctx->err = 1;
                    return 0.0;
                }
            } else break;
        }
    }
    if (ctx->err || ctx->div0) return 0.0;
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos >= ctx->expr.len || ctx->expr.data[ctx->pos] != ')') {
        ctx->err = 1;
        return 0.0;
    }
    ctx->pos++;
    if (fn == NSH_FN_SUM) return st.sum;
    if (fn == NSH_FN_AVG) return (st.num_cnt > 0) ? (st.sum / (f64)st.num_cnt) : 0.0;
    if (fn == NSH_FN_MIN) return (st.num_cnt > 0) ? st.mn : 0.0;
    if (fn == NSH_FN_MAX) return (st.num_cnt > 0) ? st.mx : 0.0;
    if (fn == NSH_FN_COUNT) return (f64)st.num_cnt;
    if (fn == NSH_FN_COUNTA) return (f64)st.non_empty;
    if (fn == NSH_FN_PRODUCT) return (st.num_cnt > 0) ? st.prod : 0.0;
    ctx->err = 1;
    return 0.0;
}

static f64 nsh_eval_primary(NshEvalCtx *ctx) {
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos >= ctx->expr.len) {
        ctx->err = 1;
        return 0.0;
    }
    if (ctx->expr.data[ctx->pos] == '(') {
        ctx->pos++;
        f64 v = nsh_eval_expr(ctx);
        if (ctx->err || ctx->div0) return 0.0;
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos >= ctx->expr.len || ctx->expr.data[ctx->pos] != ')') {
            ctx->err = 1;
            return 0.0;
        }
        ctx->pos++;
        return v;
    }
    isize p0 = ctx->pos;
    isize p1 = p0;
    while (p1 < ctx->expr.len && ascii_is_alpha(ctx->expr.data[p1])) p1++;
    if (p1 > p0) {
        isize p2 = p1;
        nsh_skip_ws(ctx->expr, &p2);
        if (p2 < ctx->expr.len && ctx->expr.data[p2] == '(') {
            NoteSheetFnKind fn = nsh_match_fn(str_slice(ctx->expr, p0, p1));
            if (fn == NSH_FN_NONE) {
                ctx->err = 1;
                return 0.0;
            }
            ctx->pos = p2 + 1;
            return nsh_eval_fn_call(ctx, fn);
        }
    }
    i64 rr = 0;
    i32 rc = 0;
    isize ref_p = ctx->pos;
    if (nsh_parse_a1_ref(ctx->expr, &ref_p, &rr, &rc)) {
        ctx->pos = ref_p;
        NshScanStats st = {0};
        nsh_scan_rect(ctx->arena, ctx->doc, ctx->delim, rr, rc, rr, rc, 1,
                      ctx->cell_depth, ctx->lbuf, ctx->cells, ctx->tbuf, &st, &ctx->div0);
        return (st.num_cnt > 0) ? st.sum : 0.0;
    }
    isize n0 = ctx->pos;
    isize p = n0;
    b32 any = 0;
    while (p < ctx->expr.len && ascii_is_digit(ctx->expr.data[p])) {
        p++;
        any = 1;
    }
    if (p < ctx->expr.len && ctx->expr.data[p] == '.') {
        p++;
        while (p < ctx->expr.len && ascii_is_digit(ctx->expr.data[p])) {
            p++;
            any = 1;
        }
    }
    f64 v = 0.0;
    if (!any || !str_parse_f64(str_slice(ctx->expr, n0, p), &v)) {
        ctx->err = 1;
        return 0.0;
    }
    ctx->pos = p;
    return v;
}

static f64 nsh_eval_unary(NshEvalCtx *ctx) {
    b32 neg = 0;
    while (!ctx->err && !ctx->div0) {
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] == '+') ctx->pos++;
        else if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] == '-') {
            ctx->pos++;
            neg = !neg;
        } else break;
    }
    f64 v = nsh_eval_primary(ctx);
    return neg ? -v : v;
}

static f64 nsh_eval_mul(NshEvalCtx *ctx) {
    f64 lhs = nsh_eval_unary(ctx);
    while (!ctx->err && !ctx->div0) {
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos >= ctx->expr.len) break;
        u8 op = ctx->expr.data[ctx->pos];
        if (op != '*' && op != '/') break;
        ctx->pos++;
        f64 rhs = nsh_eval_unary(ctx);
        if (ctx->err || ctx->div0) return 0.0;
        if (op == '*') lhs *= rhs;
        else if (rhs > -NSH_EVAL_ZERO_EPS && rhs < NSH_EVAL_ZERO_EPS) {
            ctx->div0 = 1;
            return 0.0;
        } else lhs /= rhs;
    }
    return lhs;
}

static f64 nsh_eval_add(NshEvalCtx *ctx) {
    f64 lhs = nsh_eval_mul(ctx);
    while (!ctx->err && !ctx->div0) {
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos >= ctx->expr.len) break;
        u8 op = ctx->expr.data[ctx->pos];
        if (op != '+' && op != '-') break;
        ctx->pos++;
        f64 rhs = nsh_eval_mul(ctx);
        if (ctx->err || ctx->div0) return 0.0;
        lhs = (op == '+') ? (lhs + rhs) : (lhs - rhs);
    }
    return lhs;
}

static f64 nsh_eval_expr(NshEvalCtx *ctx) {
    if (ctx->depth >= NSH_EVAL_MAX_DEPTH) {
        ctx->err = 1;
        return 0.0;
    }
    ctx->depth++;
    f64 v = nsh_eval_add(ctx);
    ctx->depth--;
    return v;
}

static b32 nsh_eval_formula_f64(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                i32 cell_depth, f64 *out_v, b32 *out_div0) {
    if (out_div0) *out_div0 = 0;
    if (!arena || !doc || cell_depth > NSH_EVAL_MAX_CDEPTH) return 0;
    Str s = str_trim(raw_text);
    if (s.len < 2 || s.data[0] != '=') return 0;
    Str expr = str_trim(str_slice(s, 1, s.len));
    if (expr.len <= 0) return 0;
    ArenaTemp tmp = arena_temp_begin(arena);
    NshEvalCtx ctx;
    mem_zero(&ctx, sizeof(ctx));
    ctx.doc = doc;
    ctx.arena = arena;
    ctx.expr = str_clone(arena, expr);
    ctx.delim = delim;
    ctx.cell_depth = cell_depth;
    ctx.lbuf = arena_push_raw(arena, u8, NOTE_LINE_READ_CAP);
    ctx.tbuf = arena_push_raw(arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    ctx.cells = arena_push_raw(arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    f64 res_v = nsh_eval_expr(&ctx);
    nsh_skip_ws(ctx.expr, &ctx.pos);
    b32 div0 = ctx.div0;
    b32 ok = (!div0 && !ctx.err && ctx.pos == ctx.expr.len) ? 1 : 0;
    arena_temp_end(tmp);
    if (out_div0) *out_div0 = div0;
    if (ok && out_v) *out_v = res_v;
    return ok;
}

static Str note_sheet_eval_cell(const NoteDoc *doc, u8 delim, Str raw_text, char *out_buf, isize out_cap) {
    if (!doc || !out_buf || out_cap <= 2) return STR_EMPTY;
    ArenaTemp scratch = scratch_begin(0, 0);
    f64 res_v = 0.0;
    b32 div0 = 0;
    b32 ok = nsh_eval_formula_f64(scratch.arena, doc, delim, raw_text, 0, &res_v, &div0);
    scratch_end(scratch);
    if (div0) {
        cstr_copy(out_buf, out_cap, STR("#DIV/0!"));
        return str_from_cstr(out_buf);
    }
    return ok ? nsh_fmt_f64(res_v, out_buf, out_cap) : STR_EMPTY;
}

Str note_sheet_eval_cell_pub(const NoteDoc *doc, u8 delim, Str raw_text, char *out_buf, isize out_cap) {
    return note_sheet_eval_cell(doc, delim, raw_text, out_buf, out_cap);
}
