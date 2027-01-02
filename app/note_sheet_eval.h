#pragma once

/*
 * app/note_sheet_eval.h — Spreadsheet Recursive-Descent Formula Evaluator, Range Scanner
 * & Single-Source-of-Truth Formula Catalog (Pure C11).
 *
 * Included by app/note_sheet_bar.h (compiled via app/note_views.c).
 * kNoteSheetFnSpecs[] is parsed by tools/gen_help.c to auto-generate help://spreadsheet
 * and exposed at runtime via note_sheet_fn_specs() / note_sheet_fn_find() for the
 * Spreadsheet Cheatsheet Card and live formula-bar hints.
 * Zero libc/POSIX/libm, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_sheet_style.h"
#include "app/note_sheet_math.h"
#include "app/note_sheet_cache.h"
#include "app/note_sheet_refs.h"

enum {
    NSH_EVAL_MAX_CELLS = 4096, NSH_EVAL_MAX_DEPTH = 16, NSH_EVAL_MAX_CDEPTH = 8,
    NSH_EVAL_MAX_SCALAR_ARGS = 3, NSH_EVAL_CRIT_EQ = 0, NSH_EVAL_CRIT_NE = 1,
    NSH_EVAL_CRIT_LT = 2, NSH_EVAL_CRIT_LE = 3, NSH_EVAL_CRIT_GT = 4, NSH_EVAL_CRIT_GE = 5,
    NSH_EVAL_CRIT_CAP = 64, NSH_EVAL_CV_CIRC = 6, NSH_EVAL_VISIT_MAX = 24, NSH_EVAL_ROW_SHIFT = 32,
};

typedef u8 NoteSheetFnKind;
enum {
    NSH_FN_NONE = 0, NSH_FN_SUM = 1, NSH_FN_AVG = 2, NSH_FN_MIN = 3, NSH_FN_MAX = 4,
    NSH_FN_COUNT = 5, NSH_FN_COUNTA = 6, NSH_FN_PRODUCT = 7, NSH_FN_MEDIAN = 8,
    NSH_FN_STDEV = 9, NSH_FN_VAR = 10, NSH_FN_SUMSQ = 11, NSH_FN_ABS = 12, NSH_FN_ROUND = 13,
    NSH_FN_FLOOR = 14, NSH_FN_CEIL = 15, NSH_FN_SQRT = 16, NSH_FN_MOD = 17, NSH_FN_POW = 18,
    NSH_FN_CLAMP = 19, NSH_FN_IF = 20, NSH_FN_IFERROR = 21, NSH_FN_AND = 22, NSH_FN_OR = 23,
    NSH_FN_NOT = 24, NSH_FN_COUNTIF = 25, NSH_FN_SUMIF = 26,
};

/* Single source of truth for formula lookup, live cheatsheet card, fx hints, and gen_help.c. */
static const NoteSheetFnSpec kNoteSheetFnSpecs[] = {
    { NSH_FN_SUM,     "SUM",     "",        "Aggregate", "SUM(A1:A10)",           "=SUM(B2:B10)",           "Sum of numbers in cells or ranges" },
    { NSH_FN_AVG,     "AVERAGE", "AVG",     "Aggregate", "AVERAGE(A1:A10)",       "=AVERAGE(B2:B10)",       "Arithmetic mean of numeric values" },
    { NSH_FN_MIN,     "MIN",     "",        "Aggregate", "MIN(A1:A10)",           "=MIN(B2:B10)",           "Smallest numeric value" },
    { NSH_FN_MAX,     "MAX",     "",        "Aggregate", "MAX(A1:A10)",           "=MAX(B2:B10)",           "Largest numeric value" },
    { NSH_FN_COUNT,   "COUNT",   "",        "Aggregate", "COUNT(A1:A10)",         "=COUNT(B2:B10)",         "Count of numeric cells or values" },
    { NSH_FN_COUNTA,  "COUNTA",  "",        "Aggregate", "COUNTA(A1:A10)",        "=COUNTA(A2:A10)",        "Count of non-empty cells or values" },
    { NSH_FN_PRODUCT, "PRODUCT", "",        "Aggregate", "PRODUCT(A1:A10)",       "=PRODUCT(B2:B5)",        "Product of numeric values" },
    { NSH_FN_MEDIAN,  "MEDIAN",  "",        "Statistics", "MEDIAN(A1:A10)",       "=MEDIAN(B2:B10)",        "Middle numeric value (median)" },
    { NSH_FN_STDEV,   "STDEV",   "STDEV.S", "Statistics", "STDEV(A1:A10)",        "=STDEV(B2:B10)",         "Sample standard deviation" },
    { NSH_FN_VAR,     "VAR",     "VAR.S",   "Statistics", "VAR(A1:A10)",          "=VAR(B2:B10)",           "Sample variance" },
    { NSH_FN_SUMSQ,   "SUMSQ",   "",        "Statistics", "SUMSQ(A1:A10)",        "=SUMSQ(B2:B5)",          "Sum of squares of numeric values" },
    { NSH_FN_ABS,     "ABS",     "",        "Math",       "ABS(x)",               "=ABS(A1-B1)",            "Absolute value" },
    { NSH_FN_ROUND,   "ROUND",   "",        "Math",       "ROUND(x, [digits])",   "=ROUND(A1/3, 2)",        "Round to N decimal places (default 0)" },
    { NSH_FN_FLOOR,   "FLOOR",   "",        "Math",       "FLOOR(x)",             "=FLOOR(A1)",             "Round down to nearest integer" },
    { NSH_FN_CEIL,    "CEIL",    "CEILING", "Math",       "CEIL(x)",              "=CEIL(A1)",              "Round up to nearest integer" },
    { NSH_FN_SQRT,    "SQRT",    "",        "Math",       "SQRT(x)",              "=SQRT(A1)",              "Square root (x >= 0)" },
    { NSH_FN_MOD,     "MOD",     "",        "Math",       "MOD(x, y)",            "=MOD(A1, 10)",           "Remainder of x divided by y" },
    { NSH_FN_POW,     "POW",     "POWER",   "Math",       "POW(x, y)",            "=POW(2, 8)",             "Raise x to power y (same as x^y)" },
    { NSH_FN_CLAMP,   "CLAMP",   "",        "Math",       "CLAMP(x, lo, hi)",     "=CLAMP(A1, 0, 100)",     "Constrain x between lo and hi" },
    { NSH_FN_IF,      "IF",      "",        "Logic",      "IF(cond, yes, [no])",   "=IF(A1>=10, B1*0.9, B1)", "Conditional branch (comparisons: = <> < <= > >=)" },
    { NSH_FN_IFERROR, "IFERROR", "",        "Logic",      "IFERROR(expr, fb)",     "=IFERROR(A1/B1, 0)",      "Return fallback if expr errors (#DIV/0!)" },
    { NSH_FN_AND,     "AND",     "",        "Logic",      "AND(a, b, ...)",        "=AND(A1>0, B1<100)",      "1 if all arguments are non-zero, else 0" },
    { NSH_FN_OR,      "OR",      "",        "Logic",      "OR(a, b, ...)",         "=OR(A1=0, B1=0)",         "1 if any argument is non-zero, else 0" },
    { NSH_FN_NOT,     "NOT",     "",        "Logic",      "NOT(x)",                "=NOT(A1=0)",              "1 if x is 0, else 0" },
    { NSH_FN_COUNTIF, "COUNTIF", "",        "Logic",      "COUNTIF(rng, crit)",    "=COUNTIF(B2:B10, \">0\")", "Count cells matching criteria (\">10\" or text)" },
    { NSH_FN_SUMIF,   "SUMIF",   "",        "Logic",      "SUMIF(rng, crit, [s])", "=SUMIF(A2:A10, \">0\", B2:B10)", "Sum cells matching criteria (optional sum range)" },
};

const NoteSheetFnSpec *note_sheet_fn_specs(isize *out_count) {
    if (out_count) *out_count = (isize)countof(kNoteSheetFnSpecs);
    return kNoteSheetFnSpecs;
}

static const NoteSheetFnSpec *nsh_ext_fn_find(Str name);

static const NoteSheetFnSpec *nsh_fn_find_in(const NoteSheetFnSpec *specs, isize count, Str name) {
    if (name.len <= 0) return 0;
    for (isize i = 0; i < count; ++i) {
        const NoteSheetFnSpec *sp = &specs[i];
        if (str_eq_nocase(name, str_from_cstr(sp->name))) return sp;
        if (sp->alias[0] && str_eq_nocase(name, str_from_cstr(sp->alias))) return sp;
    }
    return 0;
}

const NoteSheetFnSpec *note_sheet_fn_find(Str name) {
    const NoteSheetFnSpec *sp = nsh_fn_find_in(kNoteSheetFnSpecs, (isize)countof(kNoteSheetFnSpecs), name);
    return sp ? sp : nsh_ext_fn_find(name);
}

typedef struct {
    f64  sum, sum_sq, prod, mn, mx;
    i32  num_cnt, non_empty, scanned;
    b32  all_nz, any_nz;
    f64 *vals;
    i32  vals_cap;
} NshScanStats;

typedef struct {
    u64 keys[NSH_EVAL_VISIT_MAX];
    i32 len;
} NshVisitStack;

static inline u64 nsh_visit_key(i64 row, i32 col) { return ((u64)(u32)row << NSH_EVAL_ROW_SHIFT) | (u64)(u32)col; }
static inline b32 nsh_visit_has(const NshVisitStack *vs, i64 row, i32 col) {
    if (!vs || row < 0 || col < 0) return 0;
    u64 k = nsh_visit_key(row, col);
    for (i32 i = 0; i < vs->len; ++i) if (vs->keys[i] == k) return 1;
    return 0;
}

typedef struct {
    const NoteDoc *doc;
    Arena         *arena;
    NshVisitStack *vis;
    Str            expr;
    isize          pos;
    u8            *lbuf, *tbuf;
    NoteTblCell   *cells;
    u8             delim;
    i64            cur_row;
    i32            cur_col, depth, cell_depth;
    b32            has_header, div0, name_err, circ, err, text_ref;
} NshEvalCtx;

static inline b32 nsh_ctx_fail(const NshEvalCtx *ctx) { return (ctx->err || ctx->div0 || ctx->circ) ? 1 : 0; }

static void nsh_accum_val(NshScanStats *st, f64 v) {
    st->sum += v;
    st->sum_sq += v * v;
    b32 nz = (f64_abs(v) > NSH_EVAL_ZERO_EPS) ? 1 : 0;
    if (st->num_cnt == 0) {
        st->prod = v;
        st->mn = v;
        st->mx = v;
        st->all_nz = nz;
        st->any_nz = nz;
    } else {
        st->prod *= v;
        if (v < st->mn) st->mn = v;
        if (v > st->mx) st->mx = v;
        if (!nz) st->all_nz = 0;
        if (nz) st->any_nz = 1;
    }
    if (st->vals && st->num_cnt < st->vals_cap) st->vals[st->num_cnt] = v;
    st->num_cnt++;
}

static b32 nsh_eval_formula_f64_v(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                  i64 cur_row, i32 cur_col, b32 has_header, i32 cell_depth,
                                  NshVisitStack *vis, f64 *out_v, b32 *out_div0, b32 *out_name_err, b32 *out_circ);
static b32 nsh_eval_formula_f64(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                i64 cur_row, i32 cur_col, b32 has_header, i32 cell_depth,
                                f64 *out_v, b32 *out_div0, b32 *out_name_err);

static void nsh_scan_rect_ex(Arena *arena, const NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1,
                             i64 skip_row, i32 skip_col, b32 has_header, i32 max_cells, i32 cell_depth,
                             NshVisitStack *vis, u8 *lbuf, NoteTblCell *cells, u8 *tbuf,
                             NshScanStats *st, b32 *io_div0, b32 *io_circ) {
    i64 ra = i64_max(0, i64_min(r0, r1));
    i64 rb = i64_min(i64_max(r0, r1), doc_total_lines(doc) - 1);
    i32 ca = i32_clamp(0, i32_min(c0, c1), NOTE_TBL_MAX_COLS - 1);
    i32 cb = i32_clamp(ca, i32_max(c0, c1), NOTE_TBL_MAX_COLS - 1);
    for (i64 r = ra; r <= rb && st->scanned < max_cells; ++r) {
        i64 got = doc_read_line(doc, r, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nc = (got > 0) ? note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells,
                                                NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0) : 0;
        for (i32 c = ca; c <= cb && st->scanned < max_cells; ++c) {
            if (skip_row >= 0 && r == skip_row && c == skip_col) continue;
            if (nsh_visit_has(vis, r, c)) {
                if (io_circ) *io_circ = 1;
                return;
            }
            st->scanned++;
            if (c >= nc || cells[c].text_len <= 0) continue;
            Str cell = str_trim(str_make(tbuf + cells[c].text_off, cells[c].text_len));
            if (cell.len <= 0) continue;
            st->non_empty++;
            f64 v = 0.0;
            if (cell.data[0] != '=') {
                if (note_tbl_str_to_sheet_num(cell, &v)) nsh_accum_val(st, v);
            } else if (arena && cell_depth < NSH_EVAL_MAX_CDEPTH) {
                b32 cdiv0 = 0, ccirc = 0;
                if (nsh_eval_formula_f64_v(arena, doc, delim, cell, r, c, has_header, cell_depth + 1,
                                           vis, &v, &cdiv0, 0, &ccirc)) {
                    nsh_accum_val(st, v);
                } else if (ccirc) {
                    if (io_circ) *io_circ = 1;
                    return;
                } else if (cdiv0 && io_div0) {
                    *io_div0 = 1;
                }
            }
        }
    }
}

static void nsh_scan_rect(Arena *arena, const NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1,
                          i32 max_cells, i32 cell_depth, u8 *lbuf, NoteTblCell *cells, u8 *tbuf,
                          NshScanStats *st, b32 *io_div0) {
    nsh_scan_rect_ex(arena, doc, delim, r0, c0, r1, c1, IDX_NONE, IDX_NONE, 1,
                     max_cells, cell_depth, 0, lbuf, cells, tbuf, st, io_div0, 0);
}

static b32 nsh_consume_sep(NshEvalCtx *ctx) {
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos < ctx->expr.len && (ctx->expr.data[ctx->pos] == ',' || ctx->expr.data[ctx->pos] == ';')) {
        ctx->pos++;
        return 1;
    }
    return 0;
}

static b32 nsh_expect_rparen(NshEvalCtx *ctx) {
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos >= ctx->expr.len || ctx->expr.data[ctx->pos] != ')') {
        ctx->err = 1;
        return 0;
    }
    ctx->pos++;
    return 1;
}

static void nsh_skip_arg(NshEvalCtx *ctx) {
    i32 depth = 0;
    b32 in_q = 0;
    while (ctx->pos < ctx->expr.len) {
        u8 ch = ctx->expr.data[ctx->pos];
        if (ch == '"') {
            in_q = !in_q;
            ctx->pos++;
            continue;
        }
        if (!in_q) {
            if (ch == '(') depth++;
            else if (ch == ')') {
                if (depth == 0) return;
                depth--;
            } else if (depth == 0 && (ch == ',' || ch == ';')) {
                return;
            }
        }
        ctx->pos++;
    }
}

static void nsh_skip_to_rparen(NshEvalCtx *ctx) {
    i32 depth = 0;
    b32 in_q = 0;
    while (ctx->pos < ctx->expr.len) {
        u8 ch = ctx->expr.data[ctx->pos++];
        if (ch == '"') {
            in_q = !in_q;
            continue;
        }
        if (!in_q) {
            if (ch == '(') depth++;
            else if (ch == ')') {
                if (depth == 0) return;
                depth--;
            }
        }
    }
}

static f64 nsh_eval_expr(NshEvalCtx *ctx);

static const struct { const char *pfx; i32 op; } kNshCritOps[] = {
    { ">=", NSH_EVAL_CRIT_GE }, { "<=", NSH_EVAL_CRIT_LE }, { "<>", NSH_EVAL_CRIT_NE },
    { "!=", NSH_EVAL_CRIT_NE }, { "==", NSH_EVAL_CRIT_EQ }, { ">", NSH_EVAL_CRIT_GT },
    { "<", NSH_EVAL_CRIT_LT }, { "=", NSH_EVAL_CRIT_EQ },
};

static b32 nsh_parse_criteria(NshEvalCtx *ctx, i32 *out_op, b32 *out_is_num, f64 *out_num,
                              char *txt_buf, isize txt_cap, Str *out_txt) {
    nsh_skip_ws(ctx->expr, &ctx->pos);
    *out_op = NSH_EVAL_CRIT_EQ;
    *out_is_num = 0;
    *out_num = 0.0;
    *out_txt = STR_EMPTY;
    if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] == '"') {
        ctx->pos++;
        isize start = ctx->pos;
        while (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] != '"') ctx->pos++;
        if (ctx->pos >= ctx->expr.len) {
            ctx->err = 1;
            return 0;
        }
    Str raw = str_trim(str_slice(ctx->expr, start, ctx->pos));
    ctx->pos++;
    for (isize oi = 0; oi < (isize)countof(kNshCritOps); ++oi) {
        Str pfx = str_from_cstr(kNshCritOps[oi].pfx);
        if (str_starts_with(raw, pfx)) {
            *out_op = kNshCritOps[oi].op;
            raw = str_trim(str_slice(raw, pfx.len, raw.len));
            break;
        }
    }
        f64 nv = 0.0;
        if (raw.len > 0 && note_tbl_str_is_numeric(raw, &nv)) {
            *out_is_num = 1;
            *out_num = nv;
        } else {
            cstr_copy(txt_buf, txt_cap, raw);
            *out_txt = str_from_cstr(txt_buf);
        }
        return 1;
    }
    f64 nv = nsh_eval_expr(ctx);
    if (nsh_ctx_fail(ctx)) return 0;
    *out_is_num = 1;
    *out_num = nv;
    return 1;
}

static b32 nsh_criteria_match(Str cell, b32 has_num, f64 num_v, i32 op, b32 crit_is_num, f64 crit_num, Str crit_txt) {
    if (crit_is_num) {
        if (!has_num) return 0;
        if (op == NSH_EVAL_CRIT_EQ) return f64_abs(num_v - crit_num) <= NSH_EVAL_ZERO_EPS;
        if (op == NSH_EVAL_CRIT_NE) return f64_abs(num_v - crit_num) > NSH_EVAL_ZERO_EPS;
        if (op == NSH_EVAL_CRIT_LT) return num_v < crit_num - NSH_EVAL_ZERO_EPS;
        if (op == NSH_EVAL_CRIT_LE) return num_v <= crit_num + NSH_EVAL_ZERO_EPS;
        if (op == NSH_EVAL_CRIT_GT) return num_v > crit_num + NSH_EVAL_ZERO_EPS;
        return num_v >= crit_num - NSH_EVAL_ZERO_EPS;
    }
    b32 eq = str_eq_nocase(cell, crit_txt);
    return (op == NSH_EVAL_CRIT_NE) ? !eq : eq;
}

static f64 nsh_eval_cond_agg(NshEvalCtx *ctx, b32 is_sum) {
    NshRangeRef crng = {0};
    if (!nsh_parse_range_ref(ctx->arena, ctx->doc, ctx->delim, ctx->expr, &ctx->pos,
                             ctx->has_header, 1, 1, &crng, &ctx->name_err, &ctx->err) ||
        !nsh_consume_sep(ctx)) {
        ctx->err = 1;
        nsh_skip_to_rparen(ctx);
        return 0.0;
    }
    i32 op = NSH_EVAL_CRIT_EQ;
    b32 crit_num_ok = 0;
    f64 crit_num = 0.0;
    char crit_buf[NSH_EVAL_CRIT_CAP];
    Str crit_txt = STR_EMPTY;
    if (!nsh_parse_criteria(ctx, &op, &crit_num_ok, &crit_num, crit_buf, (isize)sizeof(crit_buf), &crit_txt)) {
        nsh_skip_to_rparen(ctx);
        return 0.0;
    }
    b32 has_sum_rng = 0;
    NshRangeRef srng = crng;
    if (is_sum && nsh_consume_sep(ctx)) {
        if (!nsh_parse_range_ref(ctx->arena, ctx->doc, ctx->delim, ctx->expr, &ctx->pos,
                                 ctx->has_header, 1, 1, &srng, &ctx->name_err, &ctx->err)) {
            ctx->err = 1;
            nsh_skip_to_rparen(ctx);
            return 0.0;
        }
        has_sum_rng = 1;
    }
    if (!nsh_expect_rparen(ctx)) return 0.0;
    if (crng.empty || (has_sum_rng && srng.empty)) return 0.0;

    i64 ra = i64_max(0, i64_min(crng.r0, crng.r1));
    i64 rb = i64_min(i64_max(crng.r0, crng.r1), doc_total_lines(ctx->doc) - 1);
    i32 ca = i32_clamp(0, i32_min(crng.c0, crng.c1), NOTE_TBL_MAX_COLS - 1);
    i32 cb = i32_clamp(ca, i32_max(crng.c0, crng.c1), NOTE_TBL_MAX_COLS - 1);
    i64 sra = i64_max(0, i64_min(srng.r0, srng.r1));
    i32 sca = i32_clamp(0, i32_min(srng.c0, srng.c1), NOTE_TBL_MAX_COLS - 1);
    i64 total_ln = doc_total_lines(ctx->doc);

    ArenaTemp tmp = arena_temp_begin(ctx->arena);
    u8 *slb = has_sum_rng ? arena_push_raw(ctx->arena, u8, NOTE_LINE_READ_CAP) : 0;
    u8 *stb = has_sum_rng ? arena_push_raw(ctx->arena, u8, NOTE_TBL_CELL_TEXT_CAP) : 0;
    NoteTblCell *scs = has_sum_rng ? arena_push_raw(ctx->arena, NoteTblCell, NOTE_TBL_MAX_COLS) : 0;

    f64 accum = 0.0;
    i32 scanned = 0;
    for (i64 r = ra; r <= rb && scanned < NSH_EVAL_MAX_CELLS; ++r) {
        i64 got = doc_read_line(ctx->doc, r, ctx->lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nc = (got > 0) ? note_tbl_parse_row(str_make(ctx->lbuf, (isize)got), ctx->delim, ctx->cells,
                                                NOTE_TBL_MAX_COLS, ctx->tbuf, NOTE_TBL_CELL_TEXT_CAP, 0) : 0;
        i32 snc = 0;
        i64 sr = sra + (r - ra);
        if (has_sum_rng && sr >= 0 && sr < total_ln) {
            i64 sgot = doc_read_line(ctx->doc, sr, slb, NOTE_LINE_READ_CAP, 0, 0);
            if (sgot > 0) {
                snc = note_tbl_parse_row(str_make(slb, (isize)sgot), ctx->delim, scs,
                                         NOTE_TBL_MAX_COLS, stb, NOTE_TBL_CELL_TEXT_CAP, 0);
            }
        }
        for (i32 c = ca; c <= cb && scanned < NSH_EVAL_MAX_CELLS && !ctx->circ; ++c) {
            i32 sc = sca + (c - ca);
            if ((crng.skip_self && ctx->cur_row >= 0 && r == ctx->cur_row && c == ctx->cur_col) ||
                (has_sum_rng && srng.skip_self && ctx->cur_row >= 0 && sr == ctx->cur_row && sc == ctx->cur_col)) {
                continue;
            }
            if (nsh_visit_has(ctx->vis, r, c) || (has_sum_rng && nsh_visit_has(ctx->vis, sr, sc))) {
                ctx->circ = 1;
                break;
            }
            scanned++;
            Str cell = (c < nc && ctx->cells[c].text_len > 0)
                           ? str_trim(str_make(ctx->tbuf + ctx->cells[c].text_off, ctx->cells[c].text_len))
                           : STR_EMPTY;
            b32 has_num = 0;
            f64 num_v = 0.0;
            if (cell.len > 0) {
                if (cell.data[0] != '=') has_num = note_tbl_str_to_sheet_num(cell, &num_v);
                else if (ctx->cell_depth < NSH_EVAL_MAX_CDEPTH) {
                    b32 cd0 = 0, cc = 0;
                    has_num = nsh_eval_formula_f64_v(ctx->arena, ctx->doc, ctx->delim, cell,
                                                     r, c, ctx->has_header, ctx->cell_depth + 1,
                                                     ctx->vis, &num_v, &cd0, 0, &cc);
                    if (cc) {
                        ctx->circ = 1;
                        break;
                    }
                }
            }
            if (!nsh_criteria_match(cell, has_num, num_v, op, crit_num_ok, crit_num, crit_txt)) continue;
            if (!is_sum) {
                accum += 1.0;
            } else if (!has_sum_rng) {
                if (has_num) accum += num_v;
            } else if (sc >= 0 && sc < snc && scs[sc].text_len > 0) {
                Str scell = str_trim(str_make(stb + scs[sc].text_off, scs[sc].text_len));
                f64 sv = 0.0;
                if (scell.len > 0) {
                    if (scell.data[0] != '=' && note_tbl_str_to_sheet_num(scell, &sv)) accum += sv;
                    else if (scell.data[0] == '=' && ctx->cell_depth < NSH_EVAL_MAX_CDEPTH) {
                        b32 cd0 = 0, cc = 0;
                        if (nsh_eval_formula_f64_v(ctx->arena, ctx->doc, ctx->delim, scell,
                                                   sr, sc, ctx->has_header, ctx->cell_depth + 1,
                                                   ctx->vis, &sv, &cd0, 0, &cc)) {
                            accum += sv;
                        } else if (cc) {
                            ctx->circ = 1;
                            break;
                        }
                    }
                }
            }
        }
        if (ctx->circ) break;
    }
    arena_temp_end(tmp);
    return accum;
}

static f64 nsh_eval_special_fn(NshEvalCtx *ctx, NoteSheetFnKind fn) {
    if (fn == NSH_FN_IF) {
        f64 cond = nsh_eval_expr(ctx);
        ctx->text_ref = 0;
        if (nsh_ctx_fail(ctx) || !nsh_consume_sep(ctx)) {
            if (!ctx->circ) ctx->err = 1;
            nsh_skip_to_rparen(ctx);
            return 0.0;
        }
        b32 truthy = (f64_abs(cond) > NSH_EVAL_ZERO_EPS) ? 1 : 0;
        f64 res = 0.0;
        if (truthy) {
            res = nsh_eval_expr(ctx);
            if (nsh_ctx_fail(ctx)) {
                nsh_skip_to_rparen(ctx);
                return 0.0;
            }
            if (nsh_consume_sep(ctx)) nsh_skip_arg(ctx);
        } else {
            nsh_skip_arg(ctx);
            if (nsh_consume_sep(ctx)) {
                res = nsh_eval_expr(ctx);
                if (nsh_ctx_fail(ctx)) {
                    nsh_skip_to_rparen(ctx);
                    return 0.0;
                }
            }
        }
        return nsh_expect_rparen(ctx) ? res : 0.0;
    }
    if (fn == NSH_FN_IFERROR) {
        f64 primary = nsh_eval_expr(ctx);
        if (ctx->circ) {
            nsh_skip_to_rparen(ctx);
            return 0.0;
        }
        b32 failed = (ctx->err || ctx->div0 || ctx->name_err) ? 1 : 0;
        ctx->err = 0;
        ctx->div0 = 0;
        ctx->name_err = 0;
        if (failed) nsh_skip_arg(ctx);
        if (!nsh_consume_sep(ctx)) {
            ctx->err = 1;
            nsh_skip_to_rparen(ctx);
            return 0.0;
        }
        f64 res = primary;
        if (failed) {
            ctx->text_ref = 0;
            res = nsh_eval_expr(ctx);
            if (nsh_ctx_fail(ctx)) {
                nsh_skip_to_rparen(ctx);
                return 0.0;
            }
        } else {
            nsh_skip_arg(ctx);
        }
        return nsh_expect_rparen(ctx) ? res : 0.0;
    }
    if (fn == NSH_FN_COUNTIF || fn == NSH_FN_SUMIF) {
        return nsh_eval_cond_agg(ctx, fn == NSH_FN_SUMIF);
    }
    /* Scalar math / logic functions (1 to 3 numeric args) */
    f64 args[NSH_EVAL_MAX_SCALAR_ARGS] = { 0.0, 0.0, 0.0 };
    i32 argc = 0;
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] != ')') {
        while (argc < NSH_EVAL_MAX_SCALAR_ARGS) {
            args[argc++] = nsh_eval_expr(ctx);
            if (nsh_ctx_fail(ctx)) {
                nsh_skip_to_rparen(ctx);
                return 0.0;
            }
            if (!nsh_consume_sep(ctx)) break;
        }
    }
    if (!nsh_expect_rparen(ctx)) return 0.0;
    ctx->text_ref = 0;
    if (fn == NSH_FN_ABS && argc == 1) return f64_abs(args[0]);
    if (fn == NSH_FN_FLOOR && argc == 1) return nsh_f64_floor(args[0]);
    if (fn == NSH_FN_CEIL && argc == 1) return nsh_f64_ceil(args[0]);
    if (fn == NSH_FN_NOT && argc == 1) return (f64_abs(args[0]) <= NSH_EVAL_ZERO_EPS) ? 1.0 : 0.0;
    if (fn == NSH_FN_SQRT && argc == 1) {
        if (args[0] < 0.0) {
            ctx->err = 1;
            return 0.0;
        }
        return nsh_f64_sqrt(args[0]);
    }
    if (fn == NSH_FN_ROUND && (argc == 1 || argc == 2)) {
        return nsh_f64_round_digits(args[0], (argc == 2) ? (i32)nsh_f64_floor(args[1] + NSH_EVAL_ROUND) : 0);
    }
    if (fn == NSH_FN_MOD && argc == 2) {
        if (f64_abs(args[1]) < NSH_EVAL_ZERO_EPS) {
            ctx->div0 = 1;
            return 0.0;
        }
        return args[0] - args[1] * nsh_f64_floor(args[0] / args[1]);
    }
    if (fn == NSH_FN_POW && argc == 2) return nsh_f64_pow(args[0], args[1], &ctx->div0, &ctx->err);
    if (fn == NSH_FN_CLAMP && argc == NSH_EVAL_MAX_SCALAR_ARGS) {
        f64 lo = (args[1] <= args[2]) ? args[1] : args[2];
        f64 hi = (args[1] <= args[2]) ? args[2] : args[1];
        if (args[0] < lo) return lo;
        if (args[0] > hi) return hi;
        return args[0];
    }
    ctx->err = 1;
    return 0.0;
}

static f64 nsh_ext_eval_num_fn(NshEvalCtx *ctx, NoteSheetFnKind fn);

static f64 nsh_eval_fn_call(NshEvalCtx *ctx, NoteSheetFnKind fn) {
    if (fn > NSH_FN_SUMIF) return nsh_ext_eval_num_fn(ctx, fn);
    if (fn >= NSH_FN_ABS && fn != NSH_FN_AND && fn != NSH_FN_OR) {
        return nsh_eval_special_fn(ctx, fn);
    }
    ArenaTemp fn_tmp = arena_temp_begin(ctx->arena);
    NshScanStats st = {0};
    if (fn == NSH_FN_MEDIAN) {
        st.vals = arena_push_raw(ctx->arena, f64, NSH_EVAL_MAX_CELLS);
        st.vals_cap = NSH_EVAL_MAX_CELLS;
    }
    f64 out = 0.0;
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] != ')') {
        while (!nsh_ctx_fail(ctx)) {
            nsh_skip_ws(ctx->expr, &ctx->pos);
            if (ctx->pos >= ctx->expr.len) {
                ctx->err = 1;
                break;
            }
            NshRangeRef rng = {0};
            b32 handled_ref = nsh_parse_range_ref(ctx->arena, ctx->doc, ctx->delim, ctx->expr, &ctx->pos,
                                                  ctx->has_header, 1, 0, &rng, &ctx->name_err, &ctx->err);
            if (nsh_ctx_fail(ctx)) break;
            if (handled_ref) {
                if (!rng.empty) {
                    nsh_scan_rect_ex(ctx->arena, ctx->doc, ctx->delim, rng.r0, rng.c0, rng.r1, rng.c1,
                                     rng.skip_self ? ctx->cur_row : IDX_NONE,
                                     rng.skip_self ? ctx->cur_col : IDX_NONE,
                                     ctx->has_header, NSH_EVAL_MAX_CELLS, ctx->cell_depth,
                                     ctx->vis, ctx->lbuf, ctx->cells, ctx->tbuf, &st, &ctx->div0, &ctx->circ);
                    if (nsh_ctx_fail(ctx)) break;
                }
            } else {
                f64 v = nsh_eval_expr(ctx);
                if (nsh_ctx_fail(ctx)) break;
                if (st.scanned < NSH_EVAL_MAX_CELLS) {
                    st.scanned++;
                    st.non_empty++;
                    nsh_accum_val(&st, v);
                }
            }
            if (nsh_consume_sep(ctx)) {
                nsh_skip_ws(ctx->expr, &ctx->pos);
                if (ctx->pos >= ctx->expr.len || ctx->expr.data[ctx->pos] == ')') {
                    ctx->err = 1;
                    break;
                }
            } else break;
        }
    }
    if (nsh_ctx_fail(ctx)) {
        nsh_skip_to_rparen(ctx);
    } else if (nsh_expect_rparen(ctx)) {
        ctx->text_ref = 0;
        if (fn == NSH_FN_SUM) out = st.sum;
        else if (fn == NSH_FN_AVG) out = (st.num_cnt > 0) ? (st.sum / (f64)st.num_cnt) : 0.0;
        else if (fn == NSH_FN_MIN) out = (st.num_cnt > 0) ? st.mn : 0.0;
        else if (fn == NSH_FN_MAX) out = (st.num_cnt > 0) ? st.mx : 0.0;
        else if (fn == NSH_FN_COUNT) out = (f64)st.num_cnt;
        else if (fn == NSH_FN_COUNTA) out = (f64)st.non_empty;
        else if (fn == NSH_FN_PRODUCT) out = (st.num_cnt > 0) ? st.prod : 0.0;
        else if (fn == NSH_FN_MEDIAN) out = nsh_calc_median(st.vals, st.num_cnt);
        else if (fn == NSH_FN_SUMSQ) out = st.sum_sq;
        else if (fn == NSH_FN_VAR || fn == NSH_FN_STDEV) {
            if (st.num_cnt < 2) {
                out = 0.0;
            } else {
                f64 mean = st.sum / (f64)st.num_cnt;
                f64 var = (st.sum_sq - (f64)st.num_cnt * mean * mean) / (f64)(st.num_cnt - 1);
                if (var < 0.0) var = 0.0;
                out = (fn == NSH_FN_STDEV) ? nsh_f64_sqrt(var) : var;
            }
        } else if (fn == NSH_FN_AND) out = (st.num_cnt > 0 && st.all_nz) ? 1.0 : 0.0;
        else if (fn == NSH_FN_OR) out = (st.num_cnt > 0 && st.any_nz) ? 1.0 : 0.0;
        else ctx->err = 1;
    } else {
        nsh_skip_to_rparen(ctx);
    }
    arena_temp_end(fn_tmp);
    return out;
}

static f64 nsh_eval_scalar_cell(NshEvalCtx *ctx, i64 rr, i32 rc) {
    NshScanStats st = {0};
    nsh_scan_rect_ex(ctx->arena, ctx->doc, ctx->delim, rr, rc, rr, rc, IDX_NONE, IDX_NONE,
                     ctx->has_header, 1, ctx->cell_depth, ctx->vis, ctx->lbuf, ctx->cells, ctx->tbuf,
                     &st, &ctx->div0, &ctx->circ);
    if (st.non_empty > 0 && st.num_cnt == 0 && !ctx->div0 && !ctx->circ) ctx->text_ref = 1;
    return (st.num_cnt > 0) ? st.sum : 0.0;
}

static f64 nsh_eval_header_cell(NshEvalCtx *ctx, Str name) {
    i32 hcol = nsh_find_header_col(ctx->arena, ctx->doc, ctx->delim, name);
    if (hcol < 0) {
        ctx->name_err = 1;
        ctx->err = 1;
        return 0.0;
    }
    if (ctx->cur_row < 0) {
        ctx->err = 1;
        return 0.0;
    }
    return nsh_eval_scalar_cell(ctx, ctx->cur_row, hcol);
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
        if (nsh_ctx_fail(ctx) || !nsh_expect_rparen(ctx)) return 0.0;
        return v;
    }
    if (ctx->expr.data[ctx->pos] == '[' &&
        !(ctx->pos + 1 < ctx->expr.len && ctx->expr.data[ctx->pos + 1] == '.')) {
        isize bp = ctx->pos;
        Str hname = STR_EMPTY;
        if (!nsh_parse_bracket_hdr(ctx->expr, &bp, &hname)) {
            ctx->err = 1;
            return 0.0;
        }
        f64 hv = nsh_eval_header_cell(ctx, hname);
        if (!ctx->err) ctx->pos = bp;
        return hv;
    }
    isize p0 = ctx->pos;
    isize p1 = p0;
    if (ascii_is_alpha(ctx->expr.data[p0]) || ctx->expr.data[p0] == '_') {
        while (p1 < ctx->expr.len && (ascii_is_alnum(ctx->expr.data[p1]) ||
                                      ctx->expr.data[p1] == '.' || ctx->expr.data[p1] == '_')) {
            p1++;
        }
        isize p2 = p1;
        nsh_skip_ws(ctx->expr, &p2);
        if (p2 < ctx->expr.len && ctx->expr.data[p2] == '(') {
            const NoteSheetFnSpec *sp = note_sheet_fn_find(str_slice(ctx->expr, p0, p1));
            if (!sp) {
                ctx->name_err = 1;
                ctx->err = 1;
                return 0.0;
            }
            ctx->pos = p2 + 1;
            return nsh_eval_fn_call(ctx, (NoteSheetFnKind)sp->id);
        }
        Str kw = str_slice(ctx->expr, p0, p1);
        if (str_eq_nocase(kw, STR("TRUE"))) {
            ctx->pos = p1;
            return 1.0;
        }
        if (str_eq_nocase(kw, STR("FALSE"))) {
            ctx->pos = p1;
            return 0.0;
        }
    }
    i64 rr = 0;
    i32 rc = 0;
    isize ref_p = ctx->pos;
    if (nsh_parse_a1_ref(ctx->expr, &ref_p, &rr, &rc)) {
        ctx->pos = ref_p;
        return nsh_eval_scalar_cell(ctx, rr, rc);
    }
    {
        isize cp = ctx->pos;
        i32 scol = 0;
        b32 had_dollar = 0;
        if (nsh_parse_col_letters(ctx->expr, &cp, &scol, &had_dollar) && had_dollar) {
            if (ctx->cur_row < 0) {
                ctx->err = 1;
                return 0.0;
            }
            ctx->pos = cp;
            f64 sv = nsh_eval_scalar_cell(ctx, ctx->cur_row, scol);
            ctx->text_ref = 0;
            return sv;
        }
    }
    if (p1 > p0) {
        f64 hv = nsh_eval_header_cell(ctx, str_slice(ctx->expr, p0, p1));
        if (!ctx->err) ctx->pos = p1;
        return hv;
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

static f64 nsh_eval_postfix(NshEvalCtx *ctx) {
    f64 v = nsh_eval_primary(ctx);
    while (!nsh_ctx_fail(ctx)) {
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] == '%') {
            ctx->pos++;
            ctx->text_ref = 0;
            v *= NSH_EVAL_PCT_MUL;
        } else break;
    }
    return v;
}

static f64 nsh_eval_pow(NshEvalCtx *ctx);
static f64 nsh_eval_unary(NshEvalCtx *ctx) {
    b32 neg = 0, had_sign = 0;
    while (!nsh_ctx_fail(ctx)) {
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] == '+') {
            ctx->pos++;
            had_sign = 1;
        } else if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] == '-') {
            ctx->pos++;
            neg = !neg;
            had_sign = 1;
        } else break;
    }
    f64 v = nsh_eval_pow(ctx);
    if (had_sign) ctx->text_ref = 0;
    return neg ? -v : v;
}

static f64 nsh_eval_pow(NshEvalCtx *ctx) {
    f64 lhs = nsh_eval_postfix(ctx);
    if (nsh_ctx_fail(ctx)) return 0.0;
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos < ctx->expr.len && ctx->expr.data[ctx->pos] == '^') {
        ctx->pos++;
        f64 rhs = nsh_eval_unary(ctx);
        ctx->text_ref = 0;
        if (nsh_ctx_fail(ctx)) return 0.0;
        return nsh_f64_pow(lhs, rhs, &ctx->div0, &ctx->err);
    }
    return lhs;
}

static f64 nsh_eval_mul(NshEvalCtx *ctx) {
    f64 lhs = nsh_eval_unary(ctx);
    while (!nsh_ctx_fail(ctx)) {
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos >= ctx->expr.len) break;
        u8 op = ctx->expr.data[ctx->pos];
        if (op != '*' && op != '/') break;
        ctx->pos++;
        f64 rhs = nsh_eval_unary(ctx);
        ctx->text_ref = 0;
        if (nsh_ctx_fail(ctx)) return 0.0;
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
    while (!nsh_ctx_fail(ctx)) {
        nsh_skip_ws(ctx->expr, &ctx->pos);
        if (ctx->pos >= ctx->expr.len) break;
        u8 op = ctx->expr.data[ctx->pos];
        if (op != '+' && op != '-') break;
        ctx->pos++;
        f64 rhs = nsh_eval_mul(ctx);
        ctx->text_ref = 0;
        if (nsh_ctx_fail(ctx)) return 0.0;
        lhs = (op == '+') ? (lhs + rhs) : (lhs - rhs);
    }
    return lhs;
}

static f64 nsh_eval_cmp(NshEvalCtx *ctx) {
    f64 lhs = nsh_eval_add(ctx);
    if (nsh_ctx_fail(ctx)) return 0.0;
    nsh_skip_ws(ctx->expr, &ctx->pos);
    if (ctx->pos >= ctx->expr.len) return lhs;
    Str rem = str_slice(ctx->expr, ctx->pos, ctx->expr.len);
    i32 op = IDX_NONE;
    for (isize oi = 0; oi < (isize)countof(kNshCritOps); ++oi) {
        Str pfx = str_from_cstr(kNshCritOps[oi].pfx);
        if (str_starts_with(rem, pfx)) {
            op = kNshCritOps[oi].op;
            ctx->pos += pfx.len;
            break;
        }
    }
    if (op == IDX_NONE) return lhs;
    f64 rhs = nsh_eval_add(ctx);
    ctx->text_ref = 0;
    if (nsh_ctx_fail(ctx)) return 0.0;
    return nsh_criteria_match(STR_EMPTY, 1, lhs, op, 1, rhs, STR_EMPTY) ? 1.0 : 0.0;
}

static f64 nsh_eval_expr(NshEvalCtx *ctx) {
    if (ctx->depth >= NSH_EVAL_MAX_DEPTH) {
        ctx->err = 1;
        return 0.0;
    }
    ctx->depth++;
    f64 v = nsh_eval_cmp(ctx);
    ctx->depth--;
    return v;
}

static b32 nsh_eval_formula_f64_v(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                  i64 cur_row, i32 cur_col, b32 has_header, i32 cell_depth,
                                  NshVisitStack *vis, f64 *out_v, b32 *out_div0, b32 *out_name_err, b32 *out_circ) {
    if (out_div0) *out_div0 = 0;
    if (out_name_err) *out_name_err = 0;
    if (out_circ) *out_circ = 0;
    if (!arena || !doc) return 0;
    if (cur_row >= 0 && cur_col >= 0 && nsh_visit_has(vis, cur_row, cur_col)) {
        if (out_circ) *out_circ = 1;
        return 0;
    }
    if (cell_depth > NSH_EVAL_MAX_CDEPTH) return 0;
    Str s = str_trim(raw_text);
    if (s.len < 2 || s.data[0] != '=') return 0;
    const NshMemoSlot *ms = nsh_memo_lookup(doc, delim, has_header, cur_row, cur_col, s);
    if (ms) {
        if (ms->status == NSH_CV_NUM) {
            if (out_v) *out_v = ms->val;
            return 1;
        }
        if (ms->status == NSH_EVAL_CV_CIRC && out_circ) *out_circ = 1;
        if (ms->status == NSH_CV_DIV0 && out_div0) *out_div0 = 1;
        if (ms->status == NSH_CV_NAME && out_name_err) *out_name_err = 1;
        return 0;
    }
    Str expr = str_trim(str_slice(s, 1, s.len));
    if (expr.len <= 0) return 0;
    b32 pushed = 0;
    if (vis && cur_row >= 0 && cur_col >= 0 && vis->len < NSH_EVAL_VISIT_MAX) {
        vis->keys[vis->len++] = nsh_visit_key(cur_row, cur_col);
        pushed = 1;
    }
    ArenaTemp tmp = arena_temp_begin(arena);
    NshEvalCtx ctx = {
        doc, arena, vis, str_clone(arena, expr), 0,
        arena_push_raw(arena, u8, NOTE_LINE_READ_CAP), arena_push_raw(arena, u8, NOTE_TBL_CELL_TEXT_CAP),
        arena_push_raw(arena, NoteTblCell, NOTE_TBL_MAX_COLS), delim, cur_row, cur_col, 0, cell_depth,
        has_header, 0, 0, 0, 0, 0,
    };
    f64 res_v = nsh_eval_expr(&ctx);
    nsh_skip_ws(ctx.expr, &ctx.pos);
    b32 div0 = ctx.div0, name_err = ctx.name_err, circ = ctx.circ;
    b32 ok = (!circ && !div0 && !name_err && !ctx.err && !ctx.text_ref && ctx.pos == ctx.expr.len) ? 1 : 0;
    arena_temp_end(tmp);
    if (pushed) vis->len--;
    if (circ) {
        if (cell_depth == 0) nsh_memo_store(doc, delim, has_header, cur_row, cur_col, s, NSH_EVAL_CV_CIRC, 0.0, STR_EMPTY);
    } else {
        nsh_memo_store_f64(doc, delim, has_header, cur_row, cur_col, s, ok, div0, name_err, res_v);
    }
    if (out_div0) *out_div0 = div0;
    if (out_name_err) *out_name_err = name_err;
    if (out_circ) *out_circ = circ;
    if (ok && out_v) *out_v = res_v;
    return ok;
}

static b32 nsh_eval_formula_f64(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                i64 cur_row, i32 cur_col, b32 has_header, i32 cell_depth,
                                f64 *out_v, b32 *out_div0, b32 *out_name_err) {
    NshVisitStack vis;
    mem_zero(&vis, sizeof(vis));
    return nsh_eval_formula_f64_v(arena, doc, delim, raw_text, cur_row, cur_col,
                                  has_header, cell_depth, &vis, out_v, out_div0, out_name_err, 0);
}

#include "app/note_sheet_eval_ext.h"

Str note_sheet_eval_cell_at_pub(const NoteDoc *doc, u8 delim, Str raw_text, i64 cur_row, i32 cur_col,
                                b32 has_header, char *out_buf, isize out_cap) {
    if (!doc || !out_buf || out_cap <= 2) return STR_EMPTY;
    const NshMemoSlot *ms = nsh_memo_lookup(doc, delim, has_header, cur_row, cur_col, str_trim(raw_text));
    if (ms && ms->status == NSH_EVAL_CV_CIRC) {
        cstr_copy(out_buf, out_cap, STR("#CIRC!"));
        return str_from_cstr(out_buf);
    }
    Str cached = STR_EMPTY;
    if (nsh_memo_try_fmt(doc, delim, has_header, cur_row, cur_col, raw_text, out_buf, out_cap, &cached)) return cached;
    ArenaTemp scratch = scratch_begin(0, 0);
    NshVisitStack vis;
    mem_zero(&vis, sizeof(vis));
    f64 res_v = 0.0;
    b32 div0 = 0, name_err = 0, circ = 0, str_ok = 0;
    b32 ok = nsh_eval_formula_f64_v(scratch.arena, doc, delim, raw_text, cur_row, cur_col,
                                    has_header, 0, &vis, &res_v, &div0, &name_err, &circ);
    Str str_res = STR_EMPTY;
    if (!ok && !div0 && !name_err && !circ) {
        b32 sd0 = 0, sne = 0, scirc = 0;
        str_ok = nsh_eval_string_formula_ex(scratch.arena, doc, delim, raw_text, cur_row, cur_col,
                                            has_header, 0, &vis, &str_res, &sd0, &sne, &scirc);
        if (str_ok) {
            cstr_copy(out_buf, out_cap, str_res);
            str_res = str_from_cstr(out_buf);
        }
        if (scirc) circ = 1;
        if (sd0) div0 = 1;
        if (sne) name_err = 1;
        if (str_ok && str_res.len < NSH_MEMO_STR_CAP) {
            nsh_memo_store(doc, delim, has_header, cur_row, cur_col, str_trim(raw_text),
                           (str_res.len > 0) ? NSH_CV_STR : NSH_CV_EMPTY, 0.0, str_res);
        }
    }
    scratch_end(scratch);
    if (circ || div0 || name_err) {
        cstr_copy(out_buf, out_cap, circ ? STR("#CIRC!") : (div0 ? STR("#DIV/0!") : STR("#NAME?")));
        return str_from_cstr(out_buf);
    }
    if (ok) return nsh_fmt_f64(res_v, out_buf, out_cap);
    return str_ok ? str_res : STR_EMPTY;
}

static Str note_sheet_eval_cell(const NoteDoc *doc, u8 delim, Str raw_text, char *out_buf, isize out_cap) {
    return note_sheet_eval_cell_at_pub(doc, delim, raw_text, IDX_NONE, IDX_NONE, 1, out_buf, out_cap);
}
Str note_sheet_eval_cell_pub(const NoteDoc *doc, u8 delim, Str raw_text, char *out_buf, isize out_cap) {
    return note_sheet_eval_cell_at_pub(doc, delim, raw_text, IDX_NONE, IDX_NONE, 1, out_buf, out_cap);
}
