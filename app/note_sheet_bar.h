#pragma once

/*
 * app/note_sheet_bar.h — Spreadsheet Formula & Formatting Bar, Color Swatch Popovers,
 * Basic Formula Evaluator & Multi-Sheet Bar (Pure C11).
 * Included by app/note_table_view.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_sheet_eval.h"
#include "app/note_sheet_undo.h"

static void note_sheet_cond_draw_popover(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                         NoteSheetStyles *st, Rect ed_r, i64 r0, i32 c0, i64 r1, i32 c1);

enum {
    NSH_FILL_COUNT = 12, NSH_FG_COUNT = 8, NSH_BAR_H_DP = 28, NSH_BAR_MIN_H = 24,
    NSH_BAR_MIN_ED_H = 240, NSH_BAR_GAP_DP = 4, NSH_BAR_GAP_MIN = 2, NSH_BAR_PAD_DP = 6,
    NSH_BAR_PAD_MIN = 4, NSH_BAR_INSET_Y = 3, NSH_BTN_PAD_DP = 10, NSH_BTN_PAD_MIN = 6,
    NSH_SEP_W_DP = 7, NSH_SEP_MIN_W = 5, NSH_BADGE_MIN_W_DP = 44, NSH_BADGE_MAX_W_DP = 104,
    NSH_BADGE_PAD_DP = 12, NSH_SWATCH_STRIPE_H = 3, NSH_SWATCH_CELL_DP = 22,
    NSH_SWATCH_CELL_MIN = 18, NSH_SWATCH_GAP_DP = 4, NSH_SWATCH_COLS = 4,
    NSH_POP_PAD_DP = 8, NSH_POP_PAD_MIN = 6, NSH_POP_CLR_H_DP = 22, NSH_POP_CLR_MIN_H = 18,
    NSH_POP_SHAD_LAY = 4, NSH_POP_SHAD_A = 44, NSH_FX_MIN_W_DP = 60, NSH_SUM_MIN_REM_DP = 140,
    NSH_SUM_MAX_CELLS = 2048, NSH_SHEET_ADD_W_DP = 24, NSH_SHEET_ADD_MIN_W = 20,
    NSH_BADGE_CAP = 40, NSH_FX_TEXT_CAP = 256, NSH_ICON_BTN_MIN_W = 20,
    NSH_TAB_MENU_W_DP = 132, NSH_TAB_MENU_MIN_W = 112, NSH_TAB_MENU_ROW_DP = 24,
    NSH_TAB_MENU_ROW_MIN = 20, NSH_TAB_RENAME_W_DP = 116, NSH_TAB_RENAME_MIN_W = 84,
};

/* Per-table extended UX state (row filter, freeze Col A, find sync, sheet tab context menu). */
typedef struct NoteTblUxExt {
    const NoteTableState *owner;
    b32                   freeze_col0;
    b32                   filter_focused;
    TextBox               filter_box;
    u64                   filter_doc_gen;
    i64                   filter_doc_bytes;
    u64                   filter_q_hash;
    b32                   filter_has_header;
    u8                    filter_delim;
    i64                  *vis_rows;
    i64                   vis_count;
    i64                   vis_cap;
    i64                   last_find_cursor;
    b32                   last_find_has_sel;
    b32                   sheet_ctx_open;
    i32                   sheet_ctx_idx;
    Rect                  sheet_ctx_anchor;
    b32                   sheet_renaming;
    i32                   sheet_rename_idx;
    TextBox               sheet_rename_box;
    struct NoteTblUxExt  *next;
} NoteTblUxExt;

static NoteTblUxExt *g_ntbl_ux_ext_head = 0;

static inline NoteTblUxExt *note_tbl_ux_ext_get(const NoteTableState *ts) {
    if (!ts) return 0;
    for (NoteTblUxExt *it = g_ntbl_ux_ext_head; it; it = it->next) {
        if (it->owner == ts) return it;
    }
    return 0;
}

static inline NoteTblUxExt *note_tbl_ux_ext_ensure(const NoteTableState *ts) {
    if (!ts) return 0;
    NoteTblUxExt *it = note_tbl_ux_ext_get(ts);
    if (it) return it;
    it = (NoteTblUxExt *)os_mem_calloc(1, sizeof(NoteTblUxExt));
    if (!it) return 0;
    it->owner = ts;
    it->last_find_cursor = IDX_NONE;
    it->sheet_ctx_idx = IDX_NONE;
    it->sheet_rename_idx = IDX_NONE;
    it->next = g_ntbl_ux_ext_head;
    g_ntbl_ux_ext_head = it;
    return it;
}

static void note_tbl_ux_ext_free(const NoteTableState *ts) {
    if (!ts) return;
    NoteTblUxExt **pp = &g_ntbl_ux_ext_head;
    while (*pp) {
        NoteTblUxExt *cur = *pp;
        if (cur->owner == ts) {
            *pp = cur->next;
            os_mem_free(cur->vis_rows);
            os_mem_free(cur);
            return;
        }
        pp = &cur->next;
    }
}

static inline void note_tbl_ux_blur_ext(const NoteTableState *ts) {
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
    if (ux) {
        ux->filter_focused = 0;
        ux->sheet_ctx_open = 0;
    }
}

static i32 note_tbl_cell_text_x(const NoteTableState *ts, i32 col, u8 cell_align, OS_FontStyle fst,
                                Str cs, Str fit, i32 fpx, Rect cr, i32 pad_x) {
    NoteColAlign al = (cell_align != (u8)NCELL_ALIGN_AUTO) ? (NoteColAlign)cell_align : (NoteColAlign)ts->col_align[col];
    if (al == COL_ALIGN_AUTO) {
        NoteColFmt fmt = (NoteColFmt)ts->col_fmt[col];
        if (fmt == COL_FMT_NUMBER || fmt == COL_FMT_CURRENCY ||
            fmt == COL_FMT_PERCENT || fmt == COL_FMT_DATE) al = COL_ALIGN_RIGHT;
        else if (fmt == COL_FMT_AUTO && cs.len > 0 &&
                 (note_tbl_str_is_numeric(cs, 0) || note_sheet_is_date(cs))) al = COL_ALIGN_RIGHT;
        else al = COL_ALIGN_LEFT;
    }
    return note_table_align_text_x((u8)al, fst, fpx, fit, cr, pad_x);
}

static const f32 NSH_ICON_BTN_W_DP = 24.0f;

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
    if (st && st->color_menu != NSH_MENU_NONE && st->hover_swatch > 0 &&
        row >= r0 && row <= r1 && col >= c0 && col <= c1) {
        i32 sw = st->hover_swatch - 1;
        if (st->color_menu == NSH_MENU_FILL && sw < NSH_FILL_COUNT) {
            out->bg_rgb = kNshFillRgb[sw];
            out->flags |= (u16)NCELL_F_HAS_BG;
            has_cs = 1;
        } else if (st->color_menu == NSH_MENU_FG && sw < NSH_FG_COUNT) {
            out->fg_rgb = kNshFgRgb[sw];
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
    i64 total_cells = (rb - ra + 1) * (i64)(cb - ca + 1);
    i32 rec_cap = (i32)i64_min(total_cells, (i64)NSH_RANGE_MAX_CELLS);
    NoteSheetUndoCell *rec = (rec_cap > 0) ? (NoteSheetUndoCell *)os_mem_alloc((usize)rec_cap * sizeof(NoteSheetUndoCell)) : 0;
    i32 rec_cnt = 0;
    i32 applied = 0;
    for (i64 r = ra; r <= rb && applied < NSH_RANGE_MAX_CELLS; ++r) {
        for (i32 c = ca; c <= cb && applied < NSH_RANGE_MAX_CELLS; ++c) {
            NoteCellStyle before_cs;
            (void)note_sheet_styles_get(st, r, c, &before_cs);
            NoteCellStyle cs = before_cs;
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
            if (!note_cell_style_eq(&before_cs, &cs)) {
                u16 before_sid = note_sheet_styles_intern(st, before_cs);
                u16 after_sid = note_sheet_styles_intern(st, cs);
                note_sheet_styles_set_cell_id(st, r, c, after_sid);
                if (rec && rec_cnt < rec_cap) {
                    rec[rec_cnt++] = (NoteSheetUndoCell){ (u32)r, sheet_style_h_make(before_sid),
                                                          sheet_style_h_make(after_sid), (u8)c, { 0u, 0u, 0u } };
                }
            }
            applied++;
        }
    }
    if (rec_cnt > 0) note_sheet_undo_push_cells(tab, st, rec, rec_cnt);
    os_mem_free(rec);
    tab->doc.dirty = 1;
    if (app) {
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
    }
    return 1;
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

static Str nsh_calc_sel_summary(Arena *a, const NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1,
                                Str *out_tip) {
    static const NoteDoc *s_doc = 0;
    static u64 s_gen = 0;
    static i64 s_bytes = -1, s_r0 = -1, s_r1 = -1;
    static i32 s_c0 = -1, s_c1 = -1;
    static u8 s_delim = 0;
    static NshScanStats s_st;
    if (out_tip) *out_tip = STR_EMPTY;
    if (!doc || (r0 == r1 && c0 == c1)) return STR_EMPTY;
    if (s_doc != doc || s_gen != doc->edit_gen || s_bytes != doc->total_bytes || s_delim != delim ||
        s_r0 != r0 || s_c0 != c0 || s_r1 != r1 || s_c1 != c1) {
        ArenaTemp scratch = scratch_begin(&a, 1);
        u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
        u8 *tbuf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        mem_zero(&s_st, sizeof(s_st));
        nsh_scan_rect(scratch.arena, doc, delim, r0, c0, r1, c1, NSH_SUM_MAX_CELLS, 0, lbuf, cells, tbuf, &s_st, 0);
        scratch_end(scratch);
        s_doc = doc;
        s_gen = doc->edit_gen;
        s_bytes = doc->total_bytes;
        s_delim = delim;
        s_r0 = r0;
        s_c0 = c0;
        s_r1 = r1;
        s_c1 = c1;
    }
    if (s_st.num_cnt > 0) {
        char sbuf[NSH_EVAL_BUF_CAP], abuf[NSH_EVAL_BUF_CAP], mnbuf[NSH_EVAL_BUF_CAP], mxbuf[NSH_EVAL_BUF_CAP];
        Str ss = nsh_fmt_f64(s_st.sum, sbuf, (isize)sizeof(sbuf));
        Str as = nsh_fmt_f64(s_st.sum / (f64)s_st.num_cnt, abuf, (isize)sizeof(abuf));
        Str mns = nsh_fmt_f64(s_st.mn, mnbuf, (isize)sizeof(mnbuf));
        Str mxs = nsh_fmt_f64(s_st.mx, mxbuf, (isize)sizeof(mxbuf));
        if (out_tip) {
            *out_tip = str_fmt(a, "Sum: %.*s \xC2\xB7 Avg: %.*s \xC2\xB7 Min: %.*s \xC2\xB7 Max: %.*s \xC2\xB7 Count: %d",
                               (i32)ss.len, ss.cdata, (i32)as.len, as.cdata,
                               (i32)mns.len, mns.cdata, (i32)mxs.len, mxs.cdata, s_st.num_cnt);
        }
        return str_fmt(a, "Sum: %.*s \xC2\xB7 Avg: %.*s \xC2\xB7 Count: %d", (i32)ss.len, ss.cdata, (i32)as.len, as.cdata, s_st.num_cnt);
    }
    return (s_st.non_empty > 0) ? str_fmt(a, "Count: %d", s_st.non_empty) : STR_EMPTY;
}

static const NoteSheetFnSpec *nsh_active_fn_hint(Str expr, isize cursor) {
    if (expr.len < 2 || expr.data[0] != '=') return 0;
    isize p = isize_clamp(1, cursor, expr.len);
    i32 depth = 0;
    b32 in_q = 0;
    while (p > 1) {
        p--;
        u8 ch = expr.data[p];
        if (ch == '"') {
            in_q = !in_q;
            continue;
        }
        if (in_q) continue;
        if (ch == ')') depth++;
        else if (ch == '(') {
            if (depth == 0) {
                isize e = p;
                while (e > 1 && ascii_is_space(expr.data[e - 1])) e--;
                isize s = e;
                while (s > 1 && (ascii_is_alpha(expr.data[s - 1]) || expr.data[s - 1] == '.' || expr.data[s - 1] == '_')) s--;
                if (e > s) return note_sheet_fn_find(str_slice(expr, s, e));
                return 0;
            }
            depth--;
        }
    }
    return 0;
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

static b32 nsh_bar_icon_btn(NoteUi *ui, Rect *row, i32 gap, DrawIconId icon, Str tip, b32 active) {
    i32 bw = i32_max(row->h, ui_sc(ui->f.scale, NSH_ICON_BTN_W_DP, NSH_ICON_BTN_MIN_W));
    if (row->w < bw) return 0;
    Rect r = rect_cut_left(row, bw);
    UiBtnResult res = ui_icon_button(&ui->f, r, icon, 1, active, 0, 1);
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
            st->hover_swatch = 0;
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
    i32 px_tb = ui_font_px(z, UI_TB_FONT_PX);
    i32 pad_tb = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
    Str src = textbox_str(&ts->edit_box);
    if (ts->editing_in_fx) {
        i32 inner_w = i32_max(1, row.w - pad_tb * 2);
        i32 cw_tb = i32_max(1, (i32)(z + UI_CARET_ROUND));
        i32 full_w = os_text_width(OS_FONT_REGULAR, px_tb, src);
        i32 max_sx = i32_max(0, full_w - inner_w + cw_tb);
        ts->edit_box.scroll_x = i32_clamp(0, ts->edit_box.scroll_x, max_sx);
    } else {
        ts->edit_box.scroll_x = 0;
    }
    b32 ime_act = (fx_focused && ui->f.inp && ui->f.inp->ime_active && ui->f.inp->ime_len > 0) ? 1 : 0;
    b32 do_syn = (app->syntax_highlight && src.len > 0 && !ime_act &&
                  (note_sheet_str_is_formula(src) || note_sheet_str_is_error(src))) ? 1 : 0;
    b32 clicked = 0;
    if (do_syn) {
        UiStyle trans_st = *ui->f.style;
        trans_st.text = rgba(0, 0, 0, 0);
        UiFrame tb_f = ui->f;
        tb_f.style = &trans_st;
        clicked = ui_textbox(&tb_f, row, &ts->edit_box, STR_EMPTY, fx_focused);
    } else {
        clicked = ui_textbox(&ui->f, row, &ts->edit_box, STR_EMPTY, fx_focused);
    }
    if (do_syn) {
        i32 clip_x = ui_sc(z, UI_TB_CLIP_X, UI_CHECK_INS_MIN);
        Rect inner_clip = rect_make(row.x + clip_x, row.y + 1, i32_max(0, row.w - clip_x * 2), i32_max(0, row.h - 2));
        if (inner_clip.w > 0 && inner_clip.h > 0) {
            OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, px_tb);
            i32 ty = row.y + (row.h - fm.line_height) / 2;
            i32 tx = row.x + pad_tb - ts->edit_box.scroll_x;
            canvas_push_clip(ui->f.c, inner_clip);
            (void)note_sheet_draw_syn_text(ui->f.c, ui->th, OS_FONT_REGULAR, px_tb, tx, ty, textbox_str(&ts->edit_box), ui->th->text);
            canvas_pop_clip(ui->f.c);
        }
    }
    if (clicked) {
        note_tbl_ux_blur_ext(ts);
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

    static const DrawIconId kAlIcons[] = { DRAW_ICON_ALIGN_LEFT, DRAW_ICON_ALIGN_CENTER, DRAW_ICON_ALIGN_RIGHT };
    static const char *const kAlTips[] = { "Align left", "Align center", "Align right" };
    static const u8 kAlVals[] = { (u8)NCELL_ALIGN_LEFT, (u8)NCELL_ALIGN_CENTER, (u8)NCELL_ALIGN_RIGHT };
    for (i32 ai = 0; ai < (i32)countof(kAlVals); ++ai) {
        if (nsh_bar_icon_btn(ui, &row, gap, kAlIcons[ai], str_from_cstr(kAlTips[ai]),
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
        ts->ctx_col = table_col_h_from_idx0(ts->cur_col);
        ts->editing_in_fx = 0;
        (void)note_table_exec_cmd(app, CMD_TABLE_INSERT_COL_RIGHT, ui->now_sec);
    }
    nsh_bar_sep(c, th, &row, sep_w);

    const NoteDoc *doc = note_tbl_doc_const(tab);
    u8 delim = note_tbl_delim(tab->lang);
    b32 sheet_help_open = (note_help_float_is_open(app) && app->help_sheet_tab) ? 1 : 0;
    {
        i32 qbw = os_text_width(OS_FONT_BOLD, f11, STR("?")) + ui_sc(z, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN);
        if (row.w >= qbw + ui_sc(z, (f32)NSH_FX_MIN_W_DP, NSH_FX_MIN_W_DP)) {
            Rect qr = rect_cut_right(&row, qbw);
            UiBtnResult qres = ui_button(&ui->f, qr, STR("?"), f11, 1, sheet_help_open, 0, 1);
            if (sheet_help_open && qr.w > 2) draw_rect_fill(c, rect_get_bottom(qr, NTBL_STRIPE_H), th->accent_bg);
            if (qres.hovered) {
                Str qs = note_cmd_fmt_tip(app, "Spreadsheet & Formula Cheatsheet", CMD_OPEN_HELP);
                chrome_set_tooltip(ui, &app->anchors, qr, qs, 1);
            }
            if (qres.clicked) {
                (void)note_cmd_exec(app, CMD_SPREADSHEET_HELP, ui->now_sec);
                *ui->f.needs_redraw = 1;
                app->immediate_redraw = 1;
            }
            if (row.w >= gap) (void)rect_cut_right(&row, gap);
        }
    }

    if (ts->editing) {
        const NoteSheetFnSpec *hint = nsh_active_fn_hint(textbox_str(&ts->edit_box), ts->edit_box.cursor);
        if (hint && row.w >= ui_sc(z, (f32)NSH_SUM_MIN_REM_DP, NSH_SUM_MIN_REM_DP)) {
            Str hs = str_fmt(&app->frame, "%s \xE2\x80\x94 %s", hint->syntax, hint->desc);
            i32 max_hw = i32_max(0, row.w / 2);
            Str hfit = note_tbl_common_fit_cell(&app->frame, OS_FONT_REGULAR, f11, hs, max_hw);
            i32 hw = (hfit.len > 0) ? (os_text_width(OS_FONT_REGULAR, f11, hfit) + pad) : 0;
            if (hw > 0 && row.w - hw >= ui_sc(z, (f32)NSH_FX_MIN_W_DP, NSH_FX_MIN_W_DP)) {
                Rect hr = rect_cut_right(&row, hw);
                OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, f11);
                canvas_push_clip(c, hr);
                draw_text(c, OS_FONT_REGULAR, f11, hr.x + pad / 2, hr.y + (hr.h - fm_reg.line_height) / 2, hfit, th->muted_text);
                canvas_pop_clip(c);
                if (row.w >= gap) (void)rect_cut_right(&row, gap);
            }
        }
    } else if ((r1 > r0 || c1 > c0) && row.w >= ui_sc(z, (f32)NSH_SUM_MIN_REM_DP, NSH_SUM_MIN_REM_DP)) {
        Str sum_tip = STR_EMPTY;
        Str sum_s = nsh_calc_sel_summary(&app->frame, doc, delim, r0, c0, r1, c1, &sum_tip);
        i32 sw = (sum_s.len > 0) ? (os_text_width(OS_FONT_REGULAR, f11, sum_s) + pad) : 0;
        if (sw > 0 && sw < row.w - ui_sc(z, (f32)NSH_FX_MIN_W_DP, NSH_FX_MIN_W_DP)) {
            Rect sr = rect_cut_right(&row, sw);
            OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, f11);
            canvas_push_clip(c, sr);
            draw_text(c, OS_FONT_REGULAR, f11, sr.x + pad / 2, sr.y + (sr.h - fm_reg.line_height) / 2, sum_s, th->muted_text);
            canvas_pop_clip(c);
            if (sum_tip.len > 0 && ui_region_contains(sr, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
                chrome_set_tooltip(ui, &app->anchors, sr, sum_tip, 1);
            }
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
            if (doc && note_sheet_str_is_formula(raw_val)) {
                char ev_buf[NSH_EVAL_BUF_CAP];
                Str ev = note_sheet_eval_cell_at_pub(doc, delim, note_sheet_trim_lead(raw_val),
                                                     ts->cur_row, ts->cur_col, ts->has_header,
                                                     ev_buf, (isize)sizeof(ev_buf));
                if (ev.len > 0) {
                    if (ts->cur_col >= 0 && ts->cur_col < NOTE_TBL_MAX_COLS && !(ts->has_header && ts->cur_row == 0)) {
                        ev = note_sheet_format_eval_pub(ev, ts->col_fmt[ts->cur_col], ev_buf, (isize)sizeof(ev_buf));
                    }
                    eval_rhs = str_fmt(&app->frame, "= %.*s", (i32)ev.len, ev.cdata);
                }
            }
            draw_rect_fill(c, row, th->input_bg);
            draw_rect_outline(c, row, th->input_border, 1);
            i32 rhs_w = (eval_rhs.len > 0) ? (os_text_width(OS_FONT_REGULAR, f11, eval_rhs) + pad * 2) : 0;
            Str fx_fit = note_tbl_common_fit_cell(&app->frame, OS_FONT_REGULAR, f11, raw_val, i32_max(0, row.w - pad * 2 - rhs_w));
            b32 fx_syn = (app->syntax_highlight && fx_fit.len > 0 &&
                          (note_sheet_str_is_formula(raw_val) || note_sheet_str_is_error(raw_val))) ? 1 : 0;
            UiBtnResult fx_res = ui_list_row(&ui->f, row, fx_syn ? STR_EMPTY : fx_fit, eval_rhs, f11, 0, 1);
            if (fx_syn) {
                OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
                i32 lx = row.x + ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
                i32 ly = row.y + (row.h - fm11.line_height) / 2;
                Rect lclip = rect_make(row.x + 1, row.y + 1, i32_max(0, row.w - rhs_w - 2), i32_max(0, row.h - 2));
                if (lclip.w > 0 && lclip.h > 0) {
                    canvas_push_clip(c, lclip);
                    (void)note_sheet_draw_syn_text(c, th, OS_FONT_REGULAR, f11, lx, ly, fx_fit, th->text);
                    canvas_pop_clip(c);
                }
            }
            if (fx_res.clicked) {
                note_tbl_ux_blur_ext(ts);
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
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || st->color_menu == NSH_MENU_NONE) return;
    if (st->color_menu == NSH_MENU_COND) {
        note_sheet_cond_draw_popover(ui, tab, ts, st, ed_r, r0, c0, r1, c1);
        return;
    }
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
            new_hover = i + 1;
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
        st->hover_swatch = 0;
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
    if (tab->table) tab->table->layout_gen = 0, tab->table->col_selected = tab->table->sort_col = table_col_h_nil();
    if (app) {
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
    }
    return 1;
}

static b32 note_sheet_bar_delete_sheet(NoteApp *app, NoteTab *tab, i32 del_idx) {
    if (!tab || !tab->sheets || tab->sheets->count <= 1 || del_idx < 0 || del_idx >= tab->sheets->count) return 0;
    NoteSheetBook *b = tab->sheets;
    i32 act = sheet_h_to_idx0(b->active_sheet);
    if (del_idx == act) {
        i32 next_idx = (del_idx > 0) ? (del_idx - 1) : 1;
        if (!note_sheet_book_switch(app, tab, next_idx)) return 0;
        act = next_idx;
    }
    os_mem_free(b->sheets[del_idx].csv_bytes);
    if (b->sheets[del_idx].styles && b->sheets[del_idx].free_styles) {
        b->sheets[del_idx].free_styles(b->sheets[del_idx].styles);
    }
    if (del_idx + 1 < b->count) {
        mem_move(&b->sheets[del_idx], &b->sheets[del_idx + 1],
                 (usize)(b->count - 1 - del_idx) * sizeof(NoteSheetEntry));
    }
    b->count--;
    if (act > del_idx) act--;
    b->active_sheet = sheet_h_from_idx0(i32_clamp(0, act, b->count - 1));
    tab->doc.dirty = 1;
    if (tab->table) {
        tab->table->layout_gen = 0;
        tab->table->col_selected = table_col_h_nil();
        tab->table->sort_col = table_col_h_nil();
    }
    if (app) {
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
        note_app_set_status(app, "Deleted sheet");
    }
    return 1;
}

static b32 note_sheet_bar_commit_rename(NoteApp *app, NoteTab *tab, NoteTblUxExt *ux) {
    if (!tab || !tab->sheets || !ux || !ux->sheet_renaming) return 0;
    i32 idx = ux->sheet_rename_idx;
    ux->sheet_renaming = 0;
    ux->sheet_rename_idx = IDX_NONE;
    if (idx < 0 || idx >= tab->sheets->count) return 0;
    Str nm = str_trim(textbox_str(&ux->sheet_rename_box));
    if (nm.len <= 0) return 0;
    cstr_copy(tab->sheets->sheets[idx].name, NOTE_SHEET_NAME_CAP, nm);
    tab->doc.dirty = 1;
    if (app) {
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
        note_app_set_status_fmt(app, "Renamed sheet to %s", tab->sheets->sheets[idx].name);
    }
    return 1;
}

static void note_sheet_draw_tab_ctx_menu(NoteUi *ui, NoteTab *tab, NoteTableState *ts, Rect ed_r) {
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
    if (!ux || !ux->sheet_ctx_open || !tab || !tab->sheets ||
        ux->sheet_ctx_idx < 0 || ux->sheet_ctx_idx >= tab->sheets->count) {
        return;
    }
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad = ui_sc(z, (f32)NSH_BAR_PAD_DP, NSH_BAR_PAD_MIN);
    i32 row_h = ui_sc(z, (f32)NSH_TAB_MENU_ROW_DP, NSH_TAB_MENU_ROW_MIN);
    i32 pop_w = ui_sc(z, (f32)NSH_TAB_MENU_W_DP, NSH_TAB_MENU_MIN_W);
    b32 can_del = (tab->sheets->count > 1) ? 1 : 0;
    i32 rows = can_del ? 2 : 1;
    i32 pop_h = pad * 2 + rows * row_h + (can_del ? NSH_BAR_GAP_MIN : 0);
    i32 px = i32_clamp(ed_r.x + NSH_BAR_GAP_MIN, ux->sheet_ctx_anchor.x,
                       i32_max(ed_r.x + NSH_BAR_GAP_MIN, ed_r.x + ed_r.w - pop_w - NSH_BAR_GAP_MIN));
    i32 py = i32_clamp(ed_r.y + NSH_BAR_GAP_MIN, ux->sheet_ctx_anchor.y - pop_h - NSH_BAR_GAP_MIN,
                       i32_max(ed_r.y + NSH_BAR_GAP_MIN, ed_r.y + ed_r.h - pop_h - NSH_BAR_GAP_MIN));
    Rect pop_r = rect_make(px, py, pop_w, pop_h);
    b32 close_menu = ((inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) &&
                      !ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y) &&
                      !ui_region_contains(ux->sheet_ctx_anchor, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
    for (isize ki = 0; ki < inp->key_count; ++ki) if (inp->keys[ki].key == OS_KEY_ESCAPE) close_menu = 1;

    i32 target = ux->sheet_ctx_idx;
    b32 do_rename = 0, do_delete = 0;
    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("sheet_tab_menu"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, NSH_POP_SHAD_LAY, NSH_POP_SHAD_A);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);
    Rect r1 = rect_make(pop_r.x + pad, pop_r.y + pad, pop_r.w - pad * 2, row_h);
    if (ui_button(&ui->f, r1, STR("Rename Sheet"), f11, 1, 0, 0, 1).clicked) do_rename = 1;
    if (can_del) {
        Rect r2 = rect_make(pop_r.x + pad, r1.y + r1.h + NSH_BAR_GAP_MIN, pop_r.w - pad * 2, row_h);
        if (ui_button(&ui->f, r2, STR("Delete Sheet"), f11, 1, 0, 0, 1).clicked) do_delete = 1;
    }
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    if (do_rename) {
        ux->sheet_ctx_open = 0;
        ux->sheet_renaming = 1;
        ux->sheet_rename_idx = target;
        ux->filter_focused = 0;
        ts->editing = 0;
        ts->editing_in_fx = 0;
        Str cur_nm = str_from_cstr(tab->sheets->sheets[target].name);
        textbox_set(&ux->sheet_rename_box, cur_nm);
        ux->sheet_rename_box.sel_anchor = 0;
        ux->sheet_rename_box.cursor = ux->sheet_rename_box.len;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    } else if (do_delete) {
        ux->sheet_ctx_open = 0;
        ux->sheet_ctx_idx = IDX_NONE;
        (void)note_sheet_bar_delete_sheet(app, tab, target);
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    } else if (close_menu) {
        ux->sheet_ctx_open = 0;
        *ui->f.needs_redraw = 1;
    }
}

static void note_tbl_draw_sheet_bar(NoteUi *ui, NoteTab *tab, Rect bar_r) {
    if (!tab || !tab->sheets || tab->sheets->count <= 0) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs), pad = ui_sc(z, (f32)NTBL_SHEET_TAB_PAD_DP, NTBL_COL_BTN_PAD_MIN);
    i32 add_w = ui_sc(z, (f32)NSH_SHEET_ADD_W_DP, NSH_SHEET_ADD_MIN_W), switch_to = IDX_NONE;
    b32 add_clicked = 0;
    NoteTableState *ts = tab->table;
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);

    note_surface_begin(c, NOTE_WT_SHEET_BAR, STR("sheet_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->tab_bg);
    draw_rect_fill(c, rect_get_top(bar_r, 1), th->bar_border);
    Rect row = rect_make(bar_r.x, bar_r.y + 1, bar_r.w, i32_max(1, bar_r.h - 1));
    for (i32 i = 0; i < tab->sheets->count; ++i) {
        if (ux && ux->sheet_renaming && ux->sheet_rename_idx == i) {
            i32 rw = ui_sc(z, (f32)NSH_TAB_RENAME_W_DP, NSH_TAB_RENAME_MIN_W);
            if (row.w < rw + add_w) break;
            Rect tr = rect_cut_left(&row, rw);
            (void)ui_textbox(&ui->f, tr, &ux->sheet_rename_box, STR("Sheet name"), 1);
            if (ui->f.allow_input && inp->btn_pressed[OS_MBTN_LEFT] &&
                !ui_region_contains(tr, inp->mouse_x, inp->mouse_y)) {
                (void)note_sheet_bar_commit_rename(ui->app, tab, ux);
                *ui->f.needs_redraw = 1;
            }
            draw_rect_fill(c, rect_get_right(tr, 1), th->bar_border);
            continue;
        }
        Str lbl = str_from_cstr(tab->sheets->sheets[i].name[0] ? tab->sheets->sheets[i].name : "Sheet");
        i32 tw = os_text_width(OS_FONT_BOLD, f11, lbl) + pad;
        if (row.w < tw + add_w) break;
        Rect tr = rect_cut_left(&row, tw);
        b32 act = (i == sheet_h_to_idx0(tab->sheets->active_sheet)) ? 1 : 0;
        UiBtnResult res = ui_button(&ui->f, tr, lbl, f11, 1, act, 0, 1);
        if (act && tr.w > 2) draw_rect_fill(c, rect_get_bottom(tr, NTBL_STRIPE_H), th->accent_bg);
        draw_rect_fill(c, rect_get_right(tr, 1), th->bar_border);
        if (res.clicked && !act) switch_to = i;
        if (ui->f.allow_input && inp->btn_pressed[OS_MBTN_RIGHT] &&
            ui_region_contains(tr, inp->mouse_x, inp->mouse_y) && ts) {
            NoteTblUxExt *eux = note_tbl_ux_ext_ensure(ts);
            if (eux) {
                eux->sheet_ctx_open = 1;
                eux->sheet_ctx_idx = i;
                eux->sheet_ctx_anchor = tr;
                eux->sheet_renaming = 0;
                *ui->f.needs_redraw = 1;
                ui->app->immediate_redraw = 1;
            }
        }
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
        if (ux) ux->sheet_ctx_open = 0;
        if (tab->table) tab->table->layout_gen = 0, tab->table->col_selected = tab->table->sort_col = table_col_h_nil();
        *ui->f.needs_redraw = 1;
    } else if (add_clicked && note_sheet_bar_add_sheet(ui->app, tab)) *ui->f.needs_redraw = 1;
    note_surface_end(c);
}
