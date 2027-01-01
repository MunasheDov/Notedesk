#pragma once

/*
 * app/note_sheet_bar.h — Spreadsheet Formula & Formatting Bar, Color Swatch Popovers,
 * Basic Formula Evaluator & Multi-Sheet Bar (Pure C11).
 * Included by app/note_table_view.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_sheet_style.h"

enum {
    NSH_FILL_COUNT = 12, NSH_FG_COUNT = 8, NSH_BAR_H_DP = 28, NSH_BAR_MIN_H = 24,
    NSH_BAR_MIN_ED_H = 240, NSH_BAR_GAP_DP = 4, NSH_BAR_GAP_MIN = 2, NSH_BAR_PAD_DP = 6,
    NSH_BAR_PAD_MIN = 4, NSH_BAR_INSET_Y = 3, NSH_BTN_PAD_DP = 10, NSH_BTN_PAD_MIN = 6,
    NSH_SEP_W_DP = 7, NSH_SEP_MIN_W = 5, NSH_BADGE_MIN_W_DP = 44, NSH_BADGE_MAX_W_DP = 104,
    NSH_BADGE_PAD_DP = 12, NSH_SWATCH_STRIPE_H = 3, NSH_SWATCH_CELL_DP = 22,
    NSH_SWATCH_CELL_MIN = 18, NSH_SWATCH_GAP_DP = 4, NSH_SWATCH_COLS = 4,
    NSH_POP_PAD_DP = 8, NSH_POP_PAD_MIN = 6, NSH_POP_CLR_H_DP = 22, NSH_POP_CLR_MIN_H = 18,
    NSH_POP_SHAD_LAY = 4, NSH_POP_SHAD_A = 44, NSH_FX_MIN_W_DP = 60, NSH_SUM_MIN_REM_DP = 140,
    NSH_EVAL_MAX_CELLS = 4096, NSH_EVAL_MAX_DEPTH = 16, NSH_EVAL_MAX_CDEPTH = 8,
    NSH_EVAL_DEC_SCALE = 10000,
    NSH_EVAL_DEC_DIGS = 4, NSH_EVAL_DEC_BASE = 10, NSH_EVAL_BUF_CAP = 64, NSH_EVAL_MAX_COL_CH = 2,
    NSH_SUM_MAX_CELLS = 2048, NSH_SHEET_ADD_W_DP = 24, NSH_SHEET_ADD_MIN_W = 20,
    NSH_BADGE_CAP = 40, NSH_FX_TEXT_CAP = 256,
};

static const f64 NSH_EVAL_MAX_ABS  = 1.0e13, NSH_EVAL_ROUND = 0.5, NSH_EVAL_ZERO_EPS = 1.0e-12;

static const u32 kNshFillRgb[NSH_FILL_COUNT] = {
    0xFFF2CCu, 0xD9EAD3u, 0xCFE2F3u, 0xF4CCCCu, 0xD9D2E9u, 0xFCE5CDu,
    0xD0E0E3u, 0xE8EAEDu, 0xF6B26Bu, 0x6AA84Fu, 0x3D85C6u, 0xE06666u,
};
static const char *const kNshFillNames[NSH_FILL_COUNT] = {
    "Soft Yellow", "Soft Green", "Soft Blue", "Soft Red", "Soft Purple", "Soft Orange",
    "Soft Teal", "Soft Gray", "Vivid Amber", "Vivid Green", "Vivid Blue", "Vivid Red",
};
static const u32 kNshFgRgb[NSH_FG_COUNT] = {
    0xCC2222u, 0xC86400u, 0x1E7E34u, 0x0D7377u, 0x1A65C7u, 0x6F42C1u, 0x181A1Fu, 0xF2F4F8u,
};
static const char *const kNshFgNames[NSH_FG_COUNT] = {
    "Red", "Orange", "Green", "Teal", "Blue", "Purple", "Dark Ink", "Light Ink",
};

typedef u8 NoteSheetStyleOp;
enum { NSH_OP_TOGGLE_FLAG = 0, NSH_OP_SET_ALIGN = 1, NSH_OP_SET_BG = 2, NSH_OP_CLEAR_BG = 3, NSH_OP_SET_FG = 4, NSH_OP_CLEAR_FG = 5 };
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
typedef struct { f64 sum, prod, mn, mx; i32 num_cnt, non_empty, scanned; } NshScanStats;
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

/* ---- Visibility & Cell Style Helpers ---- */

static inline b32 note_tbl_show_formula_bar(const NoteTab *tab, Rect ed_r) {
    if (!tab || note_tbl_is_log(tab)) return 0;
    b32 is_sheet = (tab->codec_id == CODEC_ID_ODS || tab->codec_id == CODEC_ID_XLSX ||
                    tab->sheets != 0 || syn_lang_is_table(tab->lang)) ? 1 : 0;
    return (is_sheet && ed_r.h >= NSH_BAR_MIN_ED_H) ? 1 : 0;
}

static inline b32 note_sheet_resolve_cell_style(const NoteSheetStyles *st, i64 row, i32 col,
                                                i64 r0, i32 c0, i64 r1, i32 c1, NoteCellStyle *out) {
    b32 has_cs = note_sheet_styles_get(st, row, col, out);
    if (st && st->color_menu != NSH_MENU_NONE && st->hover_swatch >= 0 &&
        row >= r0 && row <= r1 && col >= c0 && col <= c1) {
        if (st->color_menu == NSH_MENU_FILL && st->hover_swatch < NSH_FILL_COUNT) {
            out->bg_rgb = kNshFillRgb[st->hover_swatch];
            out->flags |= (u16)NCELL_F_HAS_BG;
            has_cs = 1;
        } else if (st->color_menu == NSH_MENU_FG && st->hover_swatch < NSH_FG_COUNT) {
            out->fg_rgb = kNshFgRgb[st->hover_swatch];
            out->flags |= (u16)NCELL_F_HAS_FG;
            has_cs = 1;
        }
    }
    return has_cs;
}

static inline OS_FontStyle note_sheet_cell_font(const NoteCellStyle *cs, b32 is_hdr) {
    if (cs) {
        b32 b = (cs->flags & (u16)NCELL_F_BOLD) != 0u, it = (cs->flags & (u16)NCELL_F_ITALIC) != 0u;
        if (b && it) return OS_FONT_BOLD_ITALIC;
        if (b) return OS_FONT_BOLD;
        if (it) return OS_FONT_ITALIC;
    }
    return is_hdr ? OS_FONT_BOLD : OS_FONT_MONO;
}

static inline TextDeco note_sheet_cell_deco(const NoteCellStyle *cs) {
    TextDeco d = DECO_NONE;
    if (!cs) return d;
    if ((cs->flags & (u16)NCELL_F_UNDERLINE) != 0u) d |= DECO_UNDERLINE;
    if ((cs->flags & (u16)NCELL_F_STRIKE) != 0u) d |= DECO_STRIKETHROUGH;
    return d;
}

static inline void note_sheet_draw_cell_borders(SwCanvas *c, Rect cr, const ThemePalette *th, u16 flags) {
    if ((flags & (u16)NCELL_F_BORDER_ALL) == 0u) return;
    Color bc = th->muted_text;
    if ((flags & (u16)NCELL_F_BORDER_T) != 0u) draw_rect_fill(c, rect_get_top(cr, 1), bc);
    if ((flags & (u16)NCELL_F_BORDER_B) != 0u) draw_rect_fill(c, rect_get_bottom(cr, 1), bc);
    if ((flags & (u16)NCELL_F_BORDER_L) != 0u) draw_rect_fill(c, rect_get_left(cr, 1), bc);
    if ((flags & (u16)NCELL_F_BORDER_R) != 0u) draw_rect_fill(c, rect_get_right(cr, 1), bc);
}

/* ---- Range Style Mutation Helper ---- */

static b32 note_sheet_apply_style_range(NoteApp *app, NoteTab *tab, i64 r0, i32 c0, i64 r1, i32 c1,
                                        NoteSheetStyleOp op, u32 arg) {
    if (!tab || note_tbl_block_log_edit(app, tab)) return 0;
    NoteSheetStyles *st = note_sheet_styles_ensure(tab);
    if (!st) return 0;
    i64 ra = i64_max(0, i64_min(r0, r1)), rb = i64_max(ra, i64_max(r0, r1));
    i32 ca = i32_clamp(0, i32_min(c0, c1), NOTE_TBL_MAX_COLS - 1), cb = i32_clamp(ca, i32_max(c0, c1), NOTE_TBL_MAX_COLS - 1);
    NoteCellStyle first_cs;
    (void)note_sheet_styles_get(st, ra, ca, &first_cs);
    b32 turn_on = (op == NSH_OP_TOGGLE_FLAG && (first_cs.flags & (u16)arg) == 0u) ? 1 : 0;
    u8 target_align = (op == NSH_OP_SET_ALIGN)
                      ? ((first_cs.align == (u8)arg) ? (u8)NCELL_ALIGN_AUTO : (u8)arg) : (u8)NCELL_ALIGN_AUTO;
    i32 applied = 0;
    for (i64 r = ra; r <= rb && applied < NSH_RANGE_MAX_CELLS; ++r) {
        for (i32 c = ca; c <= cb && applied < NSH_RANGE_MAX_CELLS; ++c) {
            NoteCellStyle cs;
            (void)note_sheet_styles_get(st, r, c, &cs);
            if (op == NSH_OP_TOGGLE_FLAG) cs.flags = turn_on ? (u16)(cs.flags | (u16)arg) : (u16)(cs.flags & ~((u16)arg));
            else if (op == NSH_OP_SET_ALIGN) cs.align = target_align;
            else if (op == NSH_OP_SET_BG) {
                cs.bg_rgb = arg & (u32)NSH_RGB_MASK;
                cs.flags |= (u16)NCELL_F_HAS_BG;
            } else if (op == NSH_OP_CLEAR_BG) {
                cs.bg_rgb = 0u;
                cs.flags &= (u16)~((u16)NCELL_F_HAS_BG);
            } else if (op == NSH_OP_SET_FG) {
                cs.fg_rgb = arg & (u32)NSH_RGB_MASK;
                cs.flags |= (u16)NCELL_F_HAS_FG;
            } else if (op == NSH_OP_CLEAR_FG) {
                cs.fg_rgb = 0u;
                cs.flags &= (u16)~((u16)NCELL_F_HAS_FG);
            }
            note_sheet_styles_set_cell(st, r, c, cs);
            applied++;
        }
    }
    tab->doc.dirty = 1;
    if (app) {
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
    }
    return 1;
}

/* ---- Recursive-Descent Formula Evaluator & Range Scanner ---- */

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

/* ---- Selection Summary & Bar Primitives ---- */

static Str nsh_format_sel_badge(i64 r0, i32 c0, i64 r1, i32 c1, char *buf, isize cap) {
    char a0[NOTE_TBL_ALPHA_BUF_CAP], a1[NOTE_TBL_ALPHA_BUF_CAP];
    Str ca0 = note_tbl_col_alpha_label(c0, a0, (isize)sizeof(a0));
    if (r0 == r1 && c0 == c1) cstr_fmt(buf, cap, "%.*s%lld", (i32)ca0.len, ca0.cdata, r0 + 1);
    else {
        Str ca1 = note_tbl_col_alpha_label(c1, a1, (isize)sizeof(a1));
        cstr_fmt(buf, cap, "%.*s%lld:%.*s%lld", (i32)ca0.len, ca0.cdata, r0 + 1, (i32)ca1.len, ca1.cdata, r1 + 1);
    }
    return str_from_cstr(buf);
}

static Str nsh_calc_sel_summary(Arena *a, const NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1) {
    if (!doc || (r0 == r1 && c0 == c1)) return STR_EMPTY;
    ArenaTemp scratch = scratch_begin(&a, 1);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP), *tbuf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    NshScanStats st = {0};
    nsh_scan_rect(scratch.arena, doc, delim, r0, c0, r1, c1, NSH_SUM_MAX_CELLS, 0, lbuf, cells, tbuf, &st, 0);
    scratch_end(scratch);
    if (st.num_cnt > 0) {
        char sbuf[NSH_EVAL_BUF_CAP], abuf[NSH_EVAL_BUF_CAP];
        Str ss = nsh_fmt_f64(st.sum, sbuf, (isize)sizeof(sbuf)), as = nsh_fmt_f64(st.sum / (f64)st.num_cnt, abuf, (isize)sizeof(abuf));
        return str_fmt(a, "Sum: %.*s \xC2\xB7 Avg: %.*s \xC2\xB7 Count: %d", (i32)ss.len, ss.cdata, (i32)as.len, as.cdata, st.num_cnt);
    }
    return (st.non_empty > 0) ? str_fmt(a, "Count: %d", st.non_empty) : STR_EMPTY;
}

static b32 nsh_bar_btn(NoteUi *ui, Rect *row, i32 gap, i32 f11, Str lbl, Str tip, b32 active) {
    i32 bw = os_text_width(OS_FONT_BOLD, f11, lbl) + ui_sc(ui->f.scale, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN);
    if (row->w < bw) return 0;
    Rect r = rect_cut_left(row, bw);
    UiBtnResult res = ui_button(&ui->f, r, lbl, f11, 1, active, 0, 1);
    if (active && r.w > 2) draw_rect_fill(ui->f.c, rect_get_bottom(r, NTBL_STRIPE_H), ui->th->accent_bg);
    if (res.hovered && tip.len > 0) chrome_set_tooltip(ui, &ui->app->anchors, r, tip, 1);
    if (row->w >= gap) (void)rect_cut_left(row, gap);
    if (res.clicked) {
        *ui->f.needs_redraw = 1;
        ui->app->immediate_redraw = 1;
    }
    return res.clicked;
}

static void nsh_bar_sep(SwCanvas *c, const ThemePalette *th, Rect *row, i32 sep_w) {
    if (row->w < sep_w) return;
    Rect sr = rect_cut_left(row, sep_w);
    i32 pad = i32_max(NSH_BAR_GAP_MIN, sr.h / NSH_BAR_GAP_DP);
    draw_rect_fill(c, rect_make(sr.x + sr.w / 2, sr.y + pad, 1, i32_max(2, sr.h - pad * 2)), th->bar_border);
}

static void nsh_toggle_swatch_btn(NoteUi *ui, NoteTab *tab, NoteSheetStyles **io_st, Rect *row, i32 gap, i32 f11,
                                  Str lbl, Str tip, u8 menu_id, b32 has_col, u32 rgb) {
    i32 bw = os_text_width(OS_FONT_BOLD, f11, lbl) + ui_sc(ui->f.scale, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN);
    if (row->w < bw) return;
    Rect r = rect_cut_left(row, bw);
    NoteSheetStyles *st = *io_st;
    b32 active = (st && st->color_menu == menu_id) ? 1 : 0;
    UiBtnResult res = ui_button(&ui->f, r, lbl, f11, 1, active, 0, 1);
    if (r.w > NSH_BAR_GAP_DP) {
        Rect stripe = rect_make(r.x + 2, r.y + r.h - NSH_SWATCH_STRIPE_H, r.w - NSH_BAR_GAP_DP, NSH_SWATCH_STRIPE_H);
        if (has_col) draw_rect_fill(ui->f.c, stripe, rgb_hex(rgb));
        else draw_rect_outline(ui->f.c, stripe, ui->th->muted_text, 1);
    }
    if (res.hovered && tip.len > 0) chrome_set_tooltip(ui, &ui->app->anchors, r, tip, 1);
    if (row->w >= gap) (void)rect_cut_left(row, gap);
    if (res.clicked) {
        st = note_sheet_styles_ensure(tab);
        *io_st = st;
        if (st) {
            st->color_menu = (st->color_menu == menu_id) ? (u8)NSH_MENU_NONE : menu_id;
            st->hover_swatch = IDX_NONE;
        }
        *ui->f.needs_redraw = 1;
        ui->app->immediate_redraw = 1;
    }
    if (st) {
        if (menu_id == NSH_MENU_FILL) st->fill_btn_r = r;
        else st->fg_btn_r = r;
    }
}

static void nsh_draw_fx_editor(NoteUi *ui, NoteTableState *ts, Rect row) {
    NoteApp *app = ui->app;
    f32 z = ui->f.scale;
    b32 fx_focused = (ts->editing_in_fx && app->focus == FOCUS_EDITOR && app->popover == POP_NONE) ? 1 : 0;
    i32 saved_sx = ts->edit_box.scroll_x;
    if (ts->editing_in_fx) {
        i32 px_tb = ui_font_px(z, UI_TB_FONT_PX);
        i32 pad_tb = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
        i32 inner_w = i32_max(1, row.w - pad_tb * 2);
        i32 cw_tb = i32_max(1, (i32)(z + UI_CARET_ROUND));
        i32 full_w = os_text_width(OS_FONT_REGULAR, px_tb, textbox_str(&ts->edit_box));
        i32 max_sx = i32_max(0, full_w - inner_w + cw_tb);
        ts->edit_box.scroll_x = i32_clamp(0, ts->edit_box.scroll_x, max_sx);
    } else {
        ts->edit_box.scroll_x = 0;
    }
    b32 clicked = ui_textbox(&ui->f, row, &ts->edit_box, STR_EMPTY, fx_focused);
    if (clicked) {
        ts->editing_in_fx = 1;
        app->focus = FOCUS_EDITOR;
        app->caret_blink_epoch = ui->now_sec;
        app->caret_visible = 1;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    } else if (!ts->editing_in_fx) {
        ts->edit_box.scroll_x = saved_sx;
    }
}

/* ---- Formula & Formatting Bar ---- */

static void note_sheet_draw_formula_bar(NoteUi *ui, NoteTab *tab, NoteTableState *ts, Rect bar_r, i64 total_rows) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), gap = ui_sc(z, (f32)NSH_BAR_GAP_DP, NSH_BAR_GAP_MIN);
    i32 pad = ui_sc(z, (f32)NSH_BAR_PAD_DP, NSH_BAR_PAD_MIN), sep_w = ui_sc(z, (f32)NSH_SEP_W_DP, NSH_SEP_MIN_W);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    NoteCellStyle act_cs;
    (void)note_sheet_styles_get(st, ts->cur_row, ts->cur_col, &act_cs);

    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("sheet_formula_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar_r, 1), th->bar_border);
    Rect row = rect_make(bar_r.x + pad, bar_r.y + NSH_BAR_INSET_Y,
                         i32_max(0, bar_r.w - pad * 2), i32_max(1, bar_r.h - NSH_BAR_INSET_Y * 2 - 1));

    char badge_buf[NSH_BADGE_CAP];
    Str badge = nsh_format_sel_badge(r0, c0, r1, c1, badge_buf, (isize)sizeof(badge_buf));
    i32 badge_w = i32_clamp(ui_sc(z, (f32)NSH_BADGE_MIN_W_DP, NSH_BADGE_MIN_W_DP),
                            os_text_width(OS_FONT_BOLD, f11, badge) + ui_sc(z, (f32)NSH_BADGE_PAD_DP, NSH_BTN_PAD_MIN),
                            ui_sc(z, (f32)NSH_BADGE_MAX_W_DP, NSH_BADGE_MIN_W_DP));
    if (row.w >= badge_w) {
        Rect br = rect_cut_left(&row, badge_w);
        draw_rect_fill(c, br, th->input_bg);
        draw_rect_outline(c, br, th->input_border, 1);
        Str bfit = note_tbl_common_fit_cell(&app->frame, OS_FONT_BOLD, f11, badge, i32_max(0, br.w - NSH_BAR_GAP_DP));
        canvas_push_clip(c, br);
        draw_text(c, OS_FONT_BOLD, f11, br.x + (br.w - os_text_width(OS_FONT_BOLD, f11, bfit)) / 2,
                  br.y + (br.h - fm11.line_height) / 2, bfit, th->text);
        canvas_pop_clip(c);
        if (row.w >= gap) (void)rect_cut_left(&row, gap);
        nsh_bar_sep(c, th, &row, sep_w);
    }

    static const char *const kFmtBtns[] = { "B", "I", "U" };
    static const char *const kFmtTips[] = { "Bold cells", "Italic cells", "Underline cells" };
    static const u16 kFmtFlags[] = { (u16)NCELL_F_BOLD, (u16)NCELL_F_ITALIC, (u16)NCELL_F_UNDERLINE };
    for (i32 fi = 0; fi < (i32)countof(kFmtFlags); ++fi) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kFmtBtns[fi]), str_from_cstr(kFmtTips[fi]),
                        (act_cs.flags & kFmtFlags[fi]) != 0u)) {
            (void)note_sheet_apply_style_range(app, tab, r0, c0, r1, c1, NSH_OP_TOGGLE_FLAG, (u32)kFmtFlags[fi]);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);

    static const char *const kAlBtns[] = { "L", "C", "R" };
    static const char *const kAlTips[] = { "Align left", "Align center", "Align right" };
    static const u8 kAlVals[] = { (u8)NCELL_ALIGN_LEFT, (u8)NCELL_ALIGN_CENTER, (u8)NCELL_ALIGN_RIGHT };
    for (i32 ai = 0; ai < (i32)countof(kAlVals); ++ai) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kAlBtns[ai]), str_from_cstr(kAlTips[ai]),
                        act_cs.align == kAlVals[ai])) {
            (void)note_sheet_apply_style_range(app, tab, r0, c0, r1, c1, NSH_OP_SET_ALIGN, (u32)kAlVals[ai]);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);

    nsh_toggle_swatch_btn(ui, tab, &st, &row, gap, f11, STR("Fill"), STR("Cell fill color"),
                          (u8)NSH_MENU_FILL, (act_cs.flags & (u16)NCELL_F_HAS_BG) != 0u, act_cs.bg_rgb);
    nsh_toggle_swatch_btn(ui, tab, &st, &row, gap, f11, STR("A"), STR("Cell text color"),
                          (u8)NSH_MENU_FG, (act_cs.flags & (u16)NCELL_F_HAS_FG) != 0u, act_cs.fg_rgb);
    nsh_bar_sep(c, th, &row, sep_w);

    if (nsh_bar_btn(ui, &row, gap, f11, STR("+Row"), STR("Insert row below"), 0)) {
        ts->ctx_row = ts->cur_row;
        ts->editing_in_fx = 0;
        (void)note_table_exec_cmd(app, CMD_TABLE_INSERT_ROW_BELOW, ui->now_sec);
    }
    if (nsh_bar_btn(ui, &row, gap, f11, STR("+Col"), STR("Insert column right"), 0)) {
        ts->ctx_col = ts->cur_col;
        ts->editing_in_fx = 0;
        (void)note_table_exec_cmd(app, CMD_TABLE_INSERT_COL_RIGHT, ui->now_sec);
    }
    nsh_bar_sep(c, th, &row, sep_w);

    const NoteDoc *doc = note_tbl_doc_const(tab);
    u8 delim = note_tbl_delim(tab->lang);
    if ((r1 > r0 || c1 > c0) && row.w >= ui_sc(z, (f32)NSH_SUM_MIN_REM_DP, NSH_SUM_MIN_REM_DP)) {
        Str sum_s = nsh_calc_sel_summary(&app->frame, doc, delim, r0, c0, r1, c1);
        i32 sw = (sum_s.len > 0) ? (os_text_width(OS_FONT_REGULAR, f11, sum_s) + pad) : 0;
        if (sw > 0 && sw < row.w - ui_sc(z, (f32)NSH_FX_MIN_W_DP, NSH_FX_MIN_W_DP)) {
            Rect sr = rect_cut_right(&row, sw);
            OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, f11);
            canvas_push_clip(c, sr);
            draw_text(c, OS_FONT_REGULAR, f11, sr.x + pad / 2, sr.y + (sr.h - fm_reg.line_height) / 2, sum_s, th->muted_text);
            canvas_pop_clip(c);
            if (row.w >= gap) (void)rect_cut_right(&row, gap);
        }
    }

    i32 fx_lbl_w = os_text_width(OS_FONT_ITALIC, f11, STR("fx")) + gap;
    if (!ts->editing) ts->editing_in_fx = 0;
    if (row.w >= fx_lbl_w + ui_sc(z, (f32)NSH_FX_MIN_W_DP, NSH_FX_MIN_W_DP)) {
        Rect flr = rect_cut_left(&row, fx_lbl_w);
        OS_FontMetrics fm_it = os_font_metrics(OS_FONT_ITALIC, f11);
        draw_text(c, OS_FONT_ITALIC, f11, flr.x, flr.y + (flr.h - fm_it.line_height) / 2, STR("fx"), th->muted_text);
        if (ts->editing) {
            nsh_draw_fx_editor(ui, ts, row);
        } else {
            Str raw_val = STR_EMPTY;
            if (doc) {
                ArenaTemp scratch = scratch_begin(0, 0);
                u8 *lb = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
                u8 *tb = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
                NoteTblCell *cs_arr = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
                i32 nc = note_tbl_read_parse(doc, ts->cur_row, delim, lb, cs_arr, tb);
                if (ts->cur_col >= 0 && ts->cur_col < nc && cs_arr[ts->cur_col].text_len > 0) {
                    raw_val = str_clone(&app->frame, str_make(tb + cs_arr[ts->cur_col].text_off,
                                                              isize_min((isize)cs_arr[ts->cur_col].text_len, (isize)NSH_FX_TEXT_CAP)));
                }
                scratch_end(scratch);
            }
            Str eval_rhs = STR_EMPTY;
            if (doc && raw_val.len >= 2 && raw_val.data[0] == '=') {
                char ev_buf[NSH_EVAL_BUF_CAP];
                Str ev = note_sheet_eval_cell(doc, delim, raw_val, ev_buf, (isize)sizeof(ev_buf));
                if (ev.len > 0) eval_rhs = str_fmt(&app->frame, "= %.*s", (i32)ev.len, ev.cdata);
            }
            draw_rect_fill(c, row, th->input_bg);
            draw_rect_outline(c, row, th->input_border, 1);
            i32 rhs_w = (eval_rhs.len > 0) ? (os_text_width(OS_FONT_REGULAR, f11, eval_rhs) + pad * 2) : 0;
            Str fx_fit = note_tbl_common_fit_cell(&app->frame, OS_FONT_REGULAR, f11, raw_val, i32_max(0, row.w - pad * 2 - rhs_w));
            if (ui_list_row(&ui->f, row, fx_fit, eval_rhs, f11, 0, 1).clicked) {
                note_tbl_begin_edit(app, tab, ts, ts->cur_row, ts->cur_col, STR_EMPTY, 0);
                if (ts->editing) {
                    ts->editing_in_fx = 1;
                    app->focus = FOCUS_EDITOR;
                }
                *ui->f.needs_redraw = 1;
                app->immediate_redraw = 1;
            }
        }
    }
    note_surface_end(c);
}

/* ---- Floating Color Swatch Picker Popover ---- */

static void note_sheet_draw_color_menu(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                       Rect ed_r, i64 r0, i32 c0, i64 r1, i32 c1) {
    (void)ts;
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || st->color_menu == NSH_MENU_NONE) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    b32 is_fill = (st->color_menu == NSH_MENU_FILL) ? 1 : 0;
    i32 count = is_fill ? NSH_FILL_COUNT : NSH_FG_COUNT, rows = (count + NSH_SWATCH_COLS - 1) / NSH_SWATCH_COLS;
    const u32 *pal = is_fill ? kNshFillRgb : kNshFgRgb;
    const char *const *names = is_fill ? kNshFillNames : kNshFgNames;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), pad = ui_sc(z, (f32)NSH_POP_PAD_DP, NSH_POP_PAD_MIN);
    i32 csz = ui_sc(z, (f32)NSH_SWATCH_CELL_DP, NSH_SWATCH_CELL_MIN), sgap = ui_sc(z, (f32)NSH_SWATCH_GAP_DP, NSH_BAR_GAP_MIN);
    i32 clr_h = ui_sc(z, (f32)NSH_POP_CLR_H_DP, NSH_POP_CLR_MIN_H);
    i32 pop_w = pad * 2 + NSH_SWATCH_COLS * csz + (NSH_SWATCH_COLS - 1) * sgap;
    i32 pop_h = pad * 2 + rows * csz + (rows - 1) * sgap + sgap + clr_h;
    Rect anc = is_fill ? st->fill_btn_r : st->fg_btn_r;
    i32 px = i32_clamp(ed_r.x + NSH_BAR_GAP_MIN, anc.x, i32_max(ed_r.x + NSH_BAR_GAP_MIN, ed_r.x + ed_r.w - pop_w - NSH_BAR_GAP_MIN));
    i32 py = i32_clamp(ed_r.y + NSH_BAR_GAP_MIN, anc.y + anc.h + NSH_BAR_GAP_MIN,
                       i32_max(ed_r.y + NSH_BAR_GAP_MIN, ed_r.y + ed_r.h - pop_h - NSH_BAR_GAP_MIN));
    Rect pop_r = rect_make(px, py, pop_w, pop_h);

    b32 close_menu = ((inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) &&
                      !ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y) &&
                      !ui_region_contains(anc, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
    for (isize ki = 0; ki < inp->key_count; ++ki) if (inp->keys[ki].key == OS_KEY_ESCAPE) close_menu = 1;

    NoteCellStyle cur_cs;
    (void)note_sheet_styles_get(st, r0, c0, &cur_cs);
    i32 new_hover = IDX_NONE, picked = IDX_NONE;
    b32 do_clear = 0;

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("sheet_color_menu"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, NSH_POP_SHAD_LAY, NSH_POP_SHAD_A);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);

    for (i32 i = 0; i < count; ++i) {
        Rect sr = rect_make(pop_r.x + pad + (i % NSH_SWATCH_COLS) * (csz + sgap),
                            pop_r.y + pad + (i / NSH_SWATCH_COLS) * (csz + sgap), csz, csz);
        b32 is_cur = is_fill ? ((cur_cs.flags & (u16)NCELL_F_HAS_BG) != 0u && cur_cs.bg_rgb == pal[i])
                             : ((cur_cs.flags & (u16)NCELL_F_HAS_FG) != 0u && cur_cs.fg_rgb == pal[i]);
        UiBtnResult res = ui_button(&ui->f, sr, STR_EMPTY, f11, 1, is_cur, 0, 1);
        Rect sw = rect_pad(sr, NSH_BAR_GAP_MIN);
        draw_rect_fill(c, sw, rgb_hex(pal[i]));
        draw_rect_outline(c, sw, (res.hovered || is_cur) ? th->accent_bg : th->bar_border, 1);
        if (res.hovered) {
            new_hover = i;
            chrome_set_tooltip(ui, &app->anchors, sr, str_from_cstr(names[i]), 1);
        }
        if (res.clicked) picked = i;
    }
    Rect clr_r = rect_make(pop_r.x + pad, pop_r.y + pop_r.h - pad - clr_h, pop_r.w - pad * 2, clr_h);
    if (ui_button(&ui->f, clr_r, STR("Clear"), f11, 1, 0, 0, 0).clicked) do_clear = 1;
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    if (new_hover != st->hover_swatch) {
        st->hover_swatch = new_hover;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    if (picked >= 0 && picked < count) {
        (void)note_sheet_apply_style_range(app, tab, r0, c0, r1, c1, is_fill ? NSH_OP_SET_BG : NSH_OP_SET_FG, pal[picked]);
        close_menu = 1;
    } else if (do_clear) {
        (void)note_sheet_apply_style_range(app, tab, r0, c0, r1, c1, is_fill ? NSH_OP_CLEAR_BG : NSH_OP_CLEAR_FG, 0u);
        close_menu = 1;
    }
    if (close_menu) {
        st->color_menu = NSH_MENU_NONE;
        st->hover_swatch = IDX_NONE;
        *ui->f.needs_redraw = 1;
    }
}

/* ---- Add Sheet Helper & Multi-Sheet Bar ---- */

static b32 note_sheet_bar_add_sheet(NoteApp *app, NoteTab *tab) {
    if (!tab || !tab->sheets || tab->sheets->count >= NOTE_SHEET_MAX_COUNT) return 0;
    NoteSheetBook *b = tab->sheets;
    NoteSheetEntry *ns = (NoteSheetEntry *)os_mem_realloc(b->sheets, (usize)(b->count + 1) * sizeof(NoteSheetEntry));
    if (!ns) return 0;
    b->sheets = ns;
    i32 new_idx = b->count, num = new_idx + 1;
    NoteSheetEntry *se = &b->sheets[new_idx];
    mem_zero(se, sizeof(*se));
    for (i32 tries = 0; tries < NOTE_SHEET_MAX_COUNT; ++tries) {
        cstr_fmt(se->name, NOTE_SHEET_NAME_CAP, "Sheet%d", num);
        b32 clash = 0;
        for (i32 i = 0; i < b->count; ++i) if (cstr_eq(b->sheets[i].name, se->name)) clash = 1;
        if (!clash) break;
        num++;
    }
    b->count++;
    if (!note_sheet_book_switch(app, tab, new_idx)) return 0;
    tab->doc.dirty = 1;
    if (tab->table) tab->table->layout_gen = 0, tab->table->col_selected = tab->table->sort_col = IDX_NONE;
    if (app) {
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
    }
    return 1;
}

static void note_tbl_draw_sheet_bar(NoteUi *ui, NoteTab *tab, Rect bar_r) {
    if (!tab || !tab->sheets || tab->sheets->count <= 0) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs), pad = ui_sc(z, (f32)NTBL_SHEET_TAB_PAD_DP, NTBL_COL_BTN_PAD_MIN);
    i32 add_w = ui_sc(z, (f32)NSH_SHEET_ADD_W_DP, NSH_SHEET_ADD_MIN_W), switch_to = IDX_NONE;
    b32 add_clicked = 0;

    note_surface_begin(c, NOTE_WT_SHEET_BAR, STR("sheet_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->tab_bg);
    draw_rect_fill(c, rect_get_top(bar_r, 1), th->bar_border);
    Rect row = rect_make(bar_r.x, bar_r.y + 1, bar_r.w, i32_max(1, bar_r.h - 1));
    for (i32 i = 0; i < tab->sheets->count; ++i) {
        Str lbl = str_from_cstr(tab->sheets->sheets[i].name[0] ? tab->sheets->sheets[i].name : "Sheet");
        i32 tw = os_text_width(OS_FONT_BOLD, f11, lbl) + pad;
        if (row.w < tw + add_w) break;
        Rect tr = rect_cut_left(&row, tw);
        b32 act = (i == tab->sheets->active_idx) ? 1 : 0;
        UiBtnResult res = ui_button(&ui->f, tr, lbl, f11, 1, act, 0, 1);
        if (act && tr.w > 2) draw_rect_fill(c, rect_get_bottom(tr, NTBL_STRIPE_H), th->accent_bg);
        draw_rect_fill(c, rect_get_right(tr, 1), th->bar_border);
        if (res.clicked && !act) switch_to = i;
    }
    if (row.w >= add_w) {
        Rect ar = rect_cut_left(&row, add_w);
        b32 can_add = (tab->sheets->count < NOTE_SHEET_MAX_COUNT) ? 1 : 0;
        UiBtnResult ares = ui_button(&ui->f, ar, STR("+"), f11, can_add, 0, 0, 1);
        draw_rect_fill(c, rect_get_right(ar, 1), th->bar_border);
        if (ares.hovered) chrome_set_tooltip(ui, &ui->app->anchors, ar, STR("Add sheet"), 1);
        if (ares.clicked && can_add) add_clicked = 1;
    }
    if (switch_to >= 0 && note_sheet_book_switch(ui->app, tab, switch_to)) {
        if (tab->table) tab->table->layout_gen = 0, tab->table->col_selected = tab->table->sort_col = IDX_NONE;
        *ui->f.needs_redraw = 1;
    } else if (add_clicked && note_sheet_bar_add_sheet(ui->app, tab)) *ui->f.needs_redraw = 1;
    note_surface_end(c);
}
