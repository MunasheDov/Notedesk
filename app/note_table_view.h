#pragma once

/* app/note_table_view.h — CSV/TSV WYSIWYG Virtualized Spreadsheet Grid UI (Pure C11).
 * Privileged header (sort chevron, col select, rename, CTX_TABLE_COL), 26dp Col Action Strip,
 * multi-sheet bar, col auto-format/rules & rect clipboard. Zero libc, Win64 stack safe. */

#include "app/note_table.h"
#include "app/note_table_ops.h"
#include "app/note_table_common.h"
#include "app/note_sheet_style.h"

extern void doc_begin_frame_budget(i32 max_pieces);
static NoteDoc       *note_tbl_log_doc(NoteTab *tab, NoteTableState *ts);
static const NoteDoc *note_tbl_log_doc_const(const NoteTab *tab);
static void           note_tbl_log_free(NoteTab *tab);
static void           nsh_cache_release_for_doc(const NoteDoc *doc);
static void           note_tbl_autofit_col(const NoteDoc *doc, u8 delim, NoteTableState *ts, i32 col, i32 fpx, f32 dpi);
static void           note_tbl_begin_edit(NoteApp *app, NoteTab *tab, NoteTableState *ts, i64 row, i32 col, Str replace_text, b32 use_replace);
static b32            note_tbl_commit_edit(NoteApp *app, NoteTab *tab, NoteTableState *ts, f64 now_sec);
static void           note_tbl_ensure_layout(const NoteApp *app, NoteTab *tab, NoteTableState *ts);
static void           note_tbl_ux_ext_free(const NoteTableState *ts);
static b32            note_tbl_ux_filter_active(const NoteTab *tab, const NoteTableState *ts);
static inline u8      note_log_get_sev_mask(const NoteTab *tab);
static i64            note_log_doc_row_to_vis(const NoteTab *tab, const NoteTableState *ts, i64 doc_row);
static b32            note_log_sync_find_cursor(NoteTab *tab, NoteTableState *ts, i64 raw_off, Str query, b32 case_sens, b32 whole_word);
static NoteTblSortStatus note_log_sort_by_col(NoteDoc *doc, u8 delim, i32 col, b32 desc, b32 has_header, f64 now_sec);
static i32            note_log_detail_strip_h(const NoteApp *app, i32 row_h);
i64                   note_table_visible_data_rows(const NoteTab *tab);

static inline b32 note_tbl_is_log(const NoteTab *tab) { return (tab && tab->lang == SYN_LANG_LOG) ? 1 : 0; }
static inline NoteDoc *note_tbl_doc(NoteTab *tab, NoteTableState *ts) { return note_tbl_is_log(tab) ? note_tbl_log_doc(tab, ts) : (tab ? &tab->doc : 0); }
static inline const NoteDoc *note_tbl_doc_const(const NoteTab *tab) { return note_tbl_is_log(tab) ? note_tbl_log_doc_const(tab) : (tab ? &tab->doc : 0); }
static inline b32 note_tbl_block_log_edit(NoteApp *app, const NoteTab *tab) {
    if (!note_tbl_is_log(tab)) return 0;
    if (app) note_app_set_status(app, "Log table is read-only \xE2\x80\x94 edit in Raw Text or Export CSV");
    return 1;
}

enum {
    NTBL_MIN_COL_W_DP = 48, NTBL_MAX_COL_W_DP = 600, NTBL_DEF_COL_W_DP = 120,
    NTBL_GUTTER_W_DP = 46, NTBL_GUTTER_MIN_W = 34, NTBL_GUTTER_PAD_X_DP = 8,
    NTBL_GUTTER_PAD_MIN = 4, NTBL_GUTTER_MIN_DIGS = 3, NTBL_HDR_EXTRA_DP = 4,
    NTBL_HDR_EXTRA_MIN = 2, NTBL_CELL_PAD_X_DP = 8, NTBL_CELL_PAD_MIN = 4,
    NTBL_RESIZE_HIT_PX = 4, NTBL_SORT_IND_W_DP = 14, NTBL_SORT_IND_MIN = 10,
    NTBL_SORT_ZONE_DP = 18, NTBL_SORT_ZONE_MIN = 14, NTBL_SORT_ZONE_DIV = 4, NTBL_COL_BAR_H_DP = 26,
    NTBL_COL_BAR_MIN_H = 22, NTBL_COL_LBL_MAX_DP = 112, NTBL_COL_BTN_PAD_DP = 12,
    NTBL_COL_BTN_PAD_MIN = 8, NTBL_COL_SEP_W_DP = 7, NTBL_COL_SEP_MIN_W = 5,
    NTBL_SHEET_BAR_H_DP = 24, NTBL_SHEET_BAR_MIN_H = 20, NTBL_SHEET_TAB_PAD_DP = 16,
    NTBL_ZEBRA_ALPHA = 14, NTBL_SEL_ALPHA = 56, NTBL_HDR_HL_ALPHA = 26,
    NTBL_GUT_SEL_ALPHA = 36, NTBL_COL_TINT_ALPHA = 20, NTBL_MIN_PAGE_ROWS = 4,
    NTBL_WHEEL_ROWS = 3, NTBL_HSCROLL_STEP_MIN = 24, NTBL_AFIT_HEAD_ROWS = 64,
    NTBL_AFIT_WIN_ROWS = 192, NTBL_DBLCLK_DIV_ROW = -2, NTBL_FRAME_LAZY_PCS = 4,
    NTBL_STRIPE_H = 2, NTBL_BAR_GAP_DP = 4, NTBL_BAR_GAP_MIN = 2,
    NTBL_ADD_COL_W_DP = 28, NTBL_ADD_COL_MIN_W = 24,
};

typedef struct {
    NoteTableLayout lay;
    Rect            formula_bar_r, col_bar_r, sheet_bar_r, log_detail_r;
    i32             fpx, row_h, hdr_h, gutter_w, cell_pad_x, sb_w, total_cols_w, add_col_w;
    i64             total_rows, data_rows, scroll_rows;
    b32             show_formula_bar, show_col_bar, show_sheet_bar, show_log_detail, has_add_row;
} NoteTblGeom;

void note_tab_free_table_state(NoteTab *tab) {
    note_tab_free_md_tbl_edit(tab);
    note_tab_free_md_caches(tab);
    note_tab_free_json_tree(tab);
    note_tbl_log_free(tab);
    if (tab && (tab->table || tab->sheets || syn_lang_is_table(tab->lang))) nsh_cache_release_for_doc(0);
    if (!tab || !tab->table) return;
    if (tab->table->local_styles && tab->table->free_local_styles) {
        tab->table->free_local_styles(tab->table->local_styles);
        tab->table->local_styles = 0;
    }
    note_tbl_ux_ext_free(tab->table);
    os_mem_free(tab->table);
    tab->table = 0;
}
NoteTableState *note_tab_ensure_table_state(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->table) {
        NoteTableState *ts = (NoteTableState *)os_mem_calloc(1, sizeof(NoteTableState));
        if (!ts) return 0;
        ts->has_header = 1;
        ts->last_click_col = IDX_NONE;
        ts->sort_col = ts->resize_col = ts->ctx_col = ts->col_selected = table_col_h_nil();
        ts->last_click_row = ts->ctx_row = IDX_NONE;
        tab->table = ts;
    }
    return tab->table;
}
static inline i32 note_tbl_read_parse(const NoteDoc *doc, i64 row, u8 delim, u8 *lbuf, NoteTblCell *cells, u8 *tbuf) { return md_hl_csv_read_parse(doc, row, delim, lbuf, cells, tbuf, 0); }
static void note_tbl_sel_bounds(const NoteTableState *ts, i64 total_rows,
                                i64 *out_r0, i32 *out_c0, i64 *out_r1, i32 *out_c1) {
    note_table_sel_bounds(ts->sel_anchor_row, ts->sel_anchor_col, ts->cur_row, ts->cur_col,
                          total_rows, ts->col_count, out_r0, out_c0, out_r1, out_c1);
}
#include "app/note_sheet_bar.h"
static void note_log_refresh_filter(const NoteTab *tab, const NoteTableState *ts, NoteTblUxExt *ux);
#include "app/note_sheet_cond.h"
static void note_tbl_set_cursor(NoteTableState *ts, i64 row, i32 col, b32 extend_sel) {
    ts->cur_row = row;
    ts->cur_col = col;
    if (!extend_sel) {
        ts->sel_anchor_row = row;
        ts->sel_anchor_col = col;
    }
}
static void note_tbl_ensure_layout(const NoteApp *app, NoteTab *tab, NoteTableState *ts) {
    i32 fpx = editor_font_px(app);
    f32 dpi = editor_dpi(app);
    NoteDoc *doc = note_tbl_doc(tab, ts);
    if (!doc) return;
    if (ts->layout_gen != doc->edit_gen || ts->layout_fpx != fpx || ts->col_count <= 0) {
        if (ts->editing && ts->layout_gen != 0 && ts->layout_gen != doc->edit_gen) ts->editing = 0;
        note_tbl_measure_layout(doc, note_tbl_delim(tab->lang), ts, fpx, dpi);
        if (ts->col_count < 1) {
            ts->col_count = 1;
            ts->col_widths[0] = ui_sc(dpi, (f32)NTBL_DEF_COL_W_DP, NTBL_MIN_COL_W_DP);
        }
        ts->col_count = i32_clamp(1, ts->col_count, NOTE_TBL_MAX_COLS);
        const NoteSheetStyles *st = note_sheet_styles_active(tab);
        for (i32 c = 0; st && c < ts->col_count && c < NOTE_TBL_MAX_COLS; ++c) {
            if (!ts->col_manual[c] && st->col_width_px[c] > 0) ts->col_widths[c] = ui_sc(dpi, (f32)st->col_width_px[c], NTBL_MIN_COL_W_DP);
        }
    }
    i32 max_r_i = i32_max(0, ts->col_count - 1);
    i64 max_r = i64_max(0, doc_total_lines(doc) - 1);
    ts->cur_row = i64_clamp(0, ts->cur_row, max_r);
    ts->cur_col = i32_clamp(0, ts->cur_col, max_r_i);
    ts->sel_anchor_row = i64_clamp(0, ts->sel_anchor_row, max_r);
    ts->sel_anchor_col = i32_clamp(0, ts->sel_anchor_col, max_r_i);
    if (table_col_h_to_idx0(ts->sort_col) >= ts->col_count) ts->sort_col = table_col_h_nil();
    if (table_col_h_to_idx0(ts->col_selected) >= ts->col_count) ts->col_selected = table_col_h_nil();
}
static NoteTblGeom note_tbl_calc_geom(const NoteApp *app, const NoteTab *tab, const NoteTableState *ts, Rect ed_r) {
    NoteTblGeom g;
    mem_zero(&g, sizeof(g));
    f32 dpi = editor_dpi(app), z = note_app_effective_scale(app);
    g.fpx = editor_font_px(app);
    g.row_h = i32_max(1, editor_line_height(app));
    g.hdr_h = g.row_h + ui_sc(dpi, (f32)NTBL_HDR_EXTRA_DP, NTBL_HDR_EXTRA_MIN);
    g.cell_pad_x = ui_sc(dpi, (f32)NTBL_CELL_PAD_X_DP, NTBL_CELL_PAD_MIN);
    g.sb_w = ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W);
    const NoteDoc *doc = note_tbl_doc_const(tab);
    g.total_rows = i64_max(1, doc ? doc_total_lines(doc) : 1);
    b32 flt_on = note_tbl_ux_filter_active(tab, ts);
    g.data_rows = flt_on ? note_table_visible_data_rows(tab) : (ts->has_header ? i64_max(0, g.total_rows - 1) : g.total_rows);
    g.gutter_w = note_table_calc_gutter_w(g.total_rows, g.fpx, dpi, NTBL_GUTTER_W_DP, NTBL_GUTTER_MIN_W,
                                          NTBL_GUTTER_PAD_X_DP, NTBL_GUTTER_PAD_MIN, NTBL_GUTTER_MIN_DIGS);
    i32 min_cw = ui_sc(dpi, (f32)NTBL_MIN_COL_W_DP, NTBL_MIN_COL_W_DP);
    for (i32 c = 0; c < ts->col_count && c < NOTE_TBL_MAX_COLS; ++c) g.total_cols_w += (ts->col_widths[c] > 0) ? ts->col_widths[c] : min_cw;
    g.has_add_row = (!flt_on && tab && !note_tbl_is_log(tab) && !tab->is_diff && !tab->doc.is_binary) ? 1 : 0;
    g.add_col_w = (g.has_add_row && ts->col_count < NOTE_TBL_MAX_COLS)
                      ? ui_sc(dpi, (f32)NTBL_ADD_COL_W_DP, NTBL_ADD_COL_MIN_W) : 0;
    g.total_cols_w += g.add_col_w;
    g.scroll_rows = g.data_rows + (g.has_add_row ? 1 : 0);
    Rect rem = ed_r;
    i32 fbar_h = ui_sc(z, (f32)NSH_BAR_H_DP, NSH_BAR_MIN_H);
    if (note_tbl_show_formula_bar(tab, rem)) {
        g.show_formula_bar = 1;
        g.formula_bar_r = rect_cut_top(&rem, fbar_h);
    }
    i32 cbar_h = ui_sc(z, (f32)NTBL_COL_BAR_H_DP, NTBL_COL_BAR_MIN_H);
    i32 sbar_h = ui_sc(z, (f32)NTBL_SHEET_BAR_H_DP, NTBL_SHEET_BAR_MIN_H);
    if ((g.show_formula_bar || note_tbl_is_log(tab)) && rem.h > cbar_h + g.hdr_h + g.row_h) {
        g.show_col_bar = 1;
        g.col_bar_r = rect_cut_top(&rem, cbar_h);
    }
    if (note_tbl_is_log(tab)) {
        i32 det_h = note_log_detail_strip_h(app, g.row_h);
        if (rem.h > det_h + g.hdr_h + g.row_h * 2) {
            g.show_log_detail = 1;
            g.log_detail_r = rect_cut_bottom(&rem, det_h);
        }
    } else if (tab->sheets && tab->sheets->count > 0 && rem.h > sbar_h + g.hdr_h + g.row_h) {
        g.show_sheet_bar = 1;
        g.sheet_bar_r = rect_cut_bottom(&rem, sbar_h);
    }
    g.lay = note_table_compute_layout(rem, g.sb_w, g.hdr_h, g.row_h, g.gutter_w, g.total_cols_w, ts->scroll_x, g.scroll_rows);
    return g;
}
static i32 note_tbl_col_x(const NoteTableState *ts, i32 col) { return note_table_col_x(ts->col_widths, ts->col_count, col); }
static i32 note_tbl_hit_col(const NoteTableState *ts, const NoteTblGeom *g, i32 mx) {
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
    if (ux && ux->freeze_col0 && ts->col_count > 1 && ts->scroll_x > 0 && mx >= g->lay.body_r.x && mx < g->lay.body_r.x + ts->col_widths[0]) return 0;
    return note_tbl_common_hit_col(ts->col_widths, i32_min(ts->col_count, NOTE_TBL_MAX_COLS), g->lay.body_r.x - ts->scroll_x, mx, 0);
}
static void note_table_ensure_cell_visible(NoteApp *app, NoteTab *tab, NoteTableState *ts) {
    if (!app || !tab || !ts || app->anchors.editor_rect.w <= 0) return;
    NoteTblGeom g = note_tbl_calc_geom(app, tab, ts, app->anchors.editor_rect);
    b32 adj_r = !(ts->has_header && ts->cur_row == 0);
    i64 brow = note_log_doc_row_to_vis(tab, ts, ts->cur_row);
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
    i32 eff_col = (ux && ux->freeze_col0 && ts->col_count > 1 && ts->cur_col == 0) ? IDX_NONE : ts->cur_col;
    note_table_ensure_visible(brow, adj_r, g.lay.vis_body_rows, g.lay.max_scroll_row,
                              &ts->scroll_row, &ts->scroll_rem_px, ts->col_widths,
                              ts->col_count, eff_col, g.lay.body_r.w, g.lay.max_scroll_x, &ts->scroll_x);
    if (ux && ux->freeze_col0 && ts->col_count > 1 && ts->cur_col > 0) {
        i32 cx0 = note_tbl_col_x(ts, ts->cur_col);
        if (cx0 < ts->scroll_x + ts->col_widths[0]) ts->scroll_x = i32_max(0, cx0 - ts->col_widths[0]);
    }
}
static void note_tbl_after_mut(NoteApp *app, NoteTab *tab, NoteTableState *ts, b32 clear_sort, b32 ensure_vis, f64 now_sec) {
    ts->layout_gen = 0;
    if (clear_sort) ts->sort_col = table_col_h_nil();
    nsh_undo_prune_stale_redo(tab);
    if (app) {
        if (note_tbl_is_log(tab)) app->fast_paint.valid = 0;
        else note_tbl_common_after_mut_chrome(app, tab, now_sec);
    }
    if (app && ensure_vis) note_table_ensure_cell_visible(app, tab, ts);
}
static void note_tbl_begin_edit(NoteApp *app, NoteTab *tab, NoteTableState *ts,
                                i64 row, i32 col, Str replace_text, b32 use_replace) {
    if (note_tbl_block_log_edit(app, tab)) return;
    if (!use_replace) {
        ArenaTemp scratch = scratch_begin(0, 0);
        u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP), *tbuf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        i64 full_len = 0, got = doc_read_line(&tab->doc, row, lbuf, NOTE_LINE_READ_CAP, 0, &full_len);
        i32 nc = note_tbl_parse_row(str_make(lbuf, (isize)got), note_tbl_delim(tab->lang), cells, NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
        b32 clipped = (full_len > (i64)NOTE_LINE_READ_CAP && (col >= nc - 1 || cells[col].raw_e >= NOTE_LINE_READ_CAP - 1));
        if ((col >= 0 && col < nc && cells[col].text_len >= (i32)BASE_TEXTBOX_CAP) || clipped) {
            scratch_end(scratch);
            note_app_set_status(app, "Cell >511 bytes \xE2\x80\x94 edit in Raw Text mode");
            return;
        }
        textbox_set(&ts->edit_box, (col >= 0 && col < nc) ? str_make(tbuf + cells[col].text_off, cells[col].text_len) : STR_EMPTY);
        scratch_end(scratch);
    } else textbox_set(&ts->edit_box, replace_text);
    ts->editing = 1;
    ts->editing_in_fx = 0;
    ts->edit_box.dragging = 0;
    ts->edit_box.click_count = 0;
    ts->edit_row = row;
    ts->edit_col = col;
    if (row != ts->cur_row || col != ts->cur_col) note_tbl_set_cursor(ts, row, col, 0);
    ts->selecting = 0;
    app->caret_blink_epoch = app->last_time_sec;
    app->caret_visible = 1;
}
static b32 note_tbl_commit_edit(NoteApp *app, NoteTab *tab, NoteTableState *ts, f64 now_sec) {
    if (!ts || !ts->editing) return 0;
    if (note_tbl_block_log_edit(app, tab)) {
        ts->editing = 0;
        ts->editing_in_fx = 0;
        return 0;
    }
    Str val = textbox_str(&ts->edit_box);
    i64 erow = ts->edit_row;
    i32 ecol = ts->edit_col;
    ts->editing = 0;
    ts->editing_in_fx = 0;
    u8 delim = note_tbl_delim(tab->lang);
    ArenaTemp scratch = scratch_begin(0, 0);
    Str old_hdr = STR_EMPTY;
    if (ts->has_header && erow == 0) {
        u8 *lb = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
        u8 *tb = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        NoteTblCell *cs = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        i32 nc = note_tbl_read_parse(&tab->doc, 0, delim, lb, cs, tb);
        if (ecol >= 0 && ecol < nc && cs[ecol].text_len > 0) {
            old_hdr = str_trim(str_make(tb + cs[ecol].text_off, cs[ecol].text_len));
        }
    }
    val = note_tbl_format_committed_val(scratch.arena, ts, erow, ecol, val);
    b32 changed = note_tbl_set_cell(&tab->doc, delim, erow, ecol, val, now_sec);
    i32 renamed = 0;
    if (changed && ts->has_header && erow == 0 && old_hdr.len > 0) {
        Str new_hdr = str_trim(val);
        if (new_hdr.len > 0 && !str_eq(old_hdr, new_hdr)) {
            renamed = note_sheet_rename_header_refs_pub(&tab->doc, delim, ecol, old_hdr, new_hdr, now_sec);
        }
    }
    scratch_end(scratch);
    if (changed) {
        note_tbl_after_mut(app, tab, ts, 1, 0, now_sec);
        if (renamed > 0 && app) {
            note_app_set_status_fmt(app, "Updated %d formula%s for renamed header", renamed, renamed == 1 ? "" : "s");
        }
    }
    return changed;
}

/* ---- Exported Column Auto-Format, Alignment & Rules API (declared in app/note_ui.h) ---- */

static b32 note_tbl_exec_col_xform(NoteApp *app, NoteTab *tab, NoteTableState *ts, i32 col,
                                   b32 is_fmt, u32 mode, f64 now_sec, i32 *out_affected) {
    if (tab->doc.total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) {
        if (app) note_app_set_status(app, is_fmt ? "Column format disabled for files larger than 16 MiB" : "Column rules disabled for files larger than 16 MiB");
        return 0;
    }
    b32 ml_q = 0;
    if (!note_tbl_transform_col_doc(&tab->doc, note_tbl_delim(tab->lang), col, is_fmt, mode, ts->has_header, now_sec, out_affected, &ml_q)) {
        if (app) note_app_set_status(app, ml_q ? "Skipped: multi-line quoted CSV fields detected" : "Column operation failed");
        return 0;
    }
    if (*out_affected > 0) note_tbl_after_mut(app, tab, ts, 1, 0, now_sec);
    else if (app) app->fast_paint.valid = 0;
    return 1;
}
b32 note_tbl_apply_col_fmt(NoteApp *app, NoteTab *tab, i32 col, NoteColFmt fmt, f64 now_sec) {
    if (!tab || tab->is_diff || tab->doc.is_binary || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    if (note_tbl_block_log_edit(app, tab)) return 0;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 0;
    static const char *const kFmtNames[] = { "Auto", "Text", "Number", "Currency", "Percent", "Date" };
    const char *fname = (fmt <= COL_FMT_DATE) ? kFmtNames[fmt] : "Auto";
    ts->col_fmt[col] = fmt;
    ts->layout_gen = 0;
    i32 changed = 0;
    if (fmt != COL_FMT_AUTO && fmt != COL_FMT_TEXT && tab->doc.total_bytes > 0 &&
        !note_tbl_exec_col_xform(app, tab, ts, col, 1, (u32)fmt, now_sec, &changed)) return 0;
    if (app) {
        app->fast_paint.valid = 0;
        if (changed > 0) note_app_set_status_fmt(app, "Formatted column %d as %s (%d cells)", col + 1, fname, changed);
        else note_app_set_status_fmt(app, "Column %d format: %s", col + 1, fname);
    }
    return 1;
}
b32 note_tbl_apply_col_align(NoteTab *tab, i32 col, NoteColAlign align) {
    NoteTableState *ts = (tab && col >= 0 && col < NOTE_TBL_MAX_COLS) ? note_tab_ensure_table_state(tab) : 0;
    if (!ts) return 0;
    ts->col_align[col] = align;
    const NoteDoc *doc = note_tbl_doc_const(tab);
    i64 total_rows = i64_max(1, doc ? doc_total_lines(doc) : 1);
    u32 ca = (align == COL_ALIGN_LEFT) ? (u32)NCELL_ALIGN_LEFT
             : ((align == COL_ALIGN_CENTER) ? (u32)NCELL_ALIGN_CENTER
                : ((align == COL_ALIGN_RIGHT) ? (u32)NCELL_ALIGN_RIGHT : (u32)NCELL_ALIGN_AUTO));
    (void)note_sheet_apply_style_range(0, tab, 0, col, total_rows - 1, col, NSH_OP_SET_ALIGN, ca);
    return 1;
}
b32 note_tbl_apply_col_rule(NoteApp *app, NoteTab *tab, i32 col, u32 rule_kind, f64 now_sec) {
    if (!tab || tab->is_diff || tab->doc.is_binary || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    if (note_tbl_block_log_edit(app, tab)) return 0;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    i32 affected = 0;
    if (!ts || !note_tbl_exec_col_xform(app, tab, ts, col, 0, rule_kind, now_sec, &affected)) return 0;
    if (app) {
        static const char *const kRuleNames[] = { "Trimmed", "Uppercased", "Lowercased", "Title-cased", "Filled down", "Removed duplicates in", "Dropped empty rows in" };
        const char *rn = (rule_kind <= TBL_COL_RULE_DROP_EMPTY) ? kRuleNames[rule_kind] : "Updated", *unit = (rule_kind >= TBL_COL_RULE_DEDUPE_ROW) ? "rows" : "cells";
        if (affected > 0) note_app_set_status_fmt(app, "%s column %d (%d %s)", rn, col + 1, affected, unit);
        else note_app_set_status_fmt(app, "Column %d: no changes", col + 1);
    }
    return 1;
}

/* ---- Command Execution (Palette, Toolbar & CTX_TABLE / CTX_TABLE_COL) ---- */

b32 note_table_exec_cmd(NoteApp *app, u32 cmd_id, f64 now_sec) {
    if (!app) return 0;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || (!syn_lang_is_table(tab->lang) && !tab->sheets) || tab->doc.is_binary) {
        note_app_set_status(app, "Table commands require a CSV or TSV file");
        return 0;
    }
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 0;
    note_tbl_ensure_layout(app, tab, ts);
    NoteDoc *doc = note_tbl_doc(tab, ts);
    if (!doc) return 0;
    i64 total_rows = i64_max(1, doc_total_lines(doc));
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
    b32 has_ctx_r = (ts->ctx_row >= 0) ? 1 : 0;
    i64 row = has_ctx_r ? i64_clamp(0, ts->ctx_row, total_rows - 1) : ts->cur_row;
    i32 col = table_col_h_is_valid(ts->ctx_col) ? i32_clamp(0, table_col_h_to_idx0(ts->ctx_col), i32_max(0, ts->col_count - 1)) : ts->cur_col;
    ts->ctx_row = IDX_NONE;
    ts->ctx_col = table_col_h_nil();
    if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, now_sec);
    u8 delim = note_tbl_delim(tab->lang);

    if (cmd_id == CMD_TABLE_TOGGLE_HEADER) {
        ts->has_header = !ts->has_header;
        ts->layout_gen = 0;
        ts->scroll_row = 0;
        ts->scroll_rem_px = 0.0f;
        app->fast_paint.valid = 0;
        note_app_set_status(app, ts->has_header ? "Sticky header row: On" : "Sticky header row: Off");
        return 1;
    }
    if (cmd_id == CMD_TABLE_SORT_ASC || cmd_id == CMD_TABLE_SORT_DESC) {
        b32 desc = (cmd_id == CMD_TABLE_SORT_DESC) ? 1 : 0;
        isize *perm = 0, s_cnt = 0, s_row = 0;
        NoteTblSortStatus st = note_tbl_is_log(tab)
                                   ? note_log_sort_by_col(doc, delim, col, desc, ts->has_header, now_sec)
                                   : note_tbl_sort_by_col_perm(doc, delim, col, desc, ts->has_header, now_sec, &perm, &s_cnt, &s_row);
        if (st == NOTE_TBL_SORT_CHANGED || st == NOTE_TBL_SORT_UNCHANGED) {
            ts->sort_col = table_col_h_from_idx0(col);
            ts->sort_desc = desc;
            if (st == NOTE_TBL_SORT_CHANGED) {
                if (!note_tbl_is_log(tab) && perm) note_sheet_undo_exec_sort_perm(tab, s_row, perm, s_cnt);
                note_tbl_after_mut(app, tab, ts, 0, 0, now_sec);
                note_app_set_status_fmt(app, "Sorted column %d %s", col + 1, desc ? "(descending)" : "(ascending)");
            } else note_app_set_status_fmt(app, "Column %d already sorted", col + 1);
        } else note_app_set_status(app, st == NOTE_TBL_SORT_ML_QUOTES ? "Sort skipped: multi-line quoted CSV fields detected" : "Sort failed (limit 16 MiB / 1M rows or multi-line quotes)");
        os_mem_free(perm);
        return 1;
    }
    if (note_tbl_block_log_edit(app, tab)) return 1;
    if (cmd_id == CMD_TABLE_INSERT_ROW_ABOVE || cmd_id == CMD_TABLE_INSERT_ROW_BELOW) {
        i64 at_r = (cmd_id == CMD_TABLE_INSERT_ROW_ABOVE) ? (has_ctx_r ? row : r0) : ((has_ctx_r ? row : r1) + 1);
        if (note_tbl_insert_row(&tab->doc, delim, at_r, i32_max(1, ts->col_count), now_sec)) {
            note_sheet_undo_exec_shift_rows(tab, at_r, 1);
            ts->cur_row = ts->sel_anchor_row = at_r;
            note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
            note_app_set_status_fmt(app, "Inserted row at %lld", at_r + 1);
        }
        return 1;
    }
    if (cmd_id == CMD_TABLE_DELETE_ROW) {
        i64 del_r0 = (!has_ctx_r || (row >= r0 && row <= r1)) ? r0 : row;
        i64 del_r1 = (!has_ctx_r || (row >= r0 && row <= r1)) ? r1 : row;
        i64 span = del_r1 - del_r0 + 1;
        if (note_tbl_delete_rows(&tab->doc, del_r0, del_r1, now_sec)) {
            note_sheet_undo_exec_shift_rows(tab, del_r0, -span);
            ts->cur_row = ts->sel_anchor_row = i64_clamp(0, del_r0, i64_max(0, doc_total_lines(&tab->doc) - 1));
            note_tbl_after_mut(app, tab, ts, 0, 1, now_sec);
            if (span > 1) note_app_set_status_fmt(app, "Deleted %lld rows", span);
            else note_app_set_status_fmt(app, "Deleted row %lld", del_r0 + 1);
        }
        return 1;
    }
    if (cmd_id == CMD_TABLE_INSERT_COL_LEFT || cmd_id == CMD_TABLE_INSERT_COL_RIGHT || cmd_id == CMD_TABLE_DELETE_COL) {
        if (tab->doc.total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) {
            note_app_set_status(app, "Column edit disabled for files larger than 16 MiB");
            return 1;
        }
        b32 is_ins = (cmd_id != CMD_TABLE_DELETE_COL) ? 1 : 0, ml_q = 0;
        i32 at_c = (cmd_id == CMD_TABLE_INSERT_COL_RIGHT) ? (col + 1) : col;
        if (is_ins && at_c >= NOTE_TBL_MAX_COLS) {
            note_app_set_status(app, "Maximum column limit reached");
            return 1;
        }
        b32 col_ok = (is_ins && tab->doc.total_bytes == 0)
                         ? note_tbl_append_col_empty_doc(&tab->doc, delim, i32_max(1, ts->col_count), now_sec)
                         : note_tbl_edit_col_ex(&tab->doc, delim, at_c, is_ins, now_sec, &ml_q);
        if (col_ok) {
            note_tbl_shift_cols(ts, at_c, is_ins);
            note_sheet_undo_exec_shift_cols(tab, at_c, is_ins ? 1 : -1);
            ts->cur_col = is_ins ? at_c : ((ts->cur_col > 0 && ts->cur_col >= ts->col_count - 1) ? (ts->cur_col - 1) : ts->cur_col);
            ts->sel_anchor_col = ts->cur_col;
            note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
            note_app_set_status_fmt(app, is_ins ? "Inserted column %d" : "Deleted column %d", at_c + 1);
        } else if (ml_q) note_app_set_status(app, "Column edit skipped: multi-line quoted CSV fields detected");
        return 1;
    }
    return 0;
}

#include "app/note_table_ux.h"
#define NOTE_LOG_TABLE_UI
#include "app/note_log_table.h"
#undef NOTE_LOG_TABLE_UI

/* ---- Keyboard Handling ---- */

static void note_table_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !tab || !inp) return;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return;
    note_tbl_ensure_layout(app, tab, ts);
    NoteDoc *doc = note_tbl_doc(tab, ts);
    if (!doc) return;
    i64 total_rows = i64_max(1, doc_total_lines(doc));
    i32 max_col = i32_max(0, ts->col_count - 1);
    u8 delim = note_tbl_delim(tab->lang);
    NoteSheetStyles *st_k = note_sheet_styles_active(tab);
    if (note_tbl_ux_handle_ext_keys(app, tab, ts, inp, out_redraw)) return;
    if (st_k && st_k->color_menu == NSH_MENU_COND) {
        note_sheet_cond_handle_keys(app, tab, ts, st_k, inp, total_rows, out_redraw);
        return;
    }
    if (st_k && st_k->color_menu != NSH_MENU_NONE) {
        for (isize ki = 0; ki < inp->key_count; ++ki) {
            if (inp->keys[ki].key == OS_KEY_ESCAPE) {
                st_k->color_menu = NSH_MENU_NONE;
                st_k->hover_swatch = 0;
                *out_redraw = 1;
                return;
            }
        }
    }
    if (ts->editing) {
        b32 shift = 0, ctrl_ent = 0;
        for (isize ki = 0; !inp->ime_active && ki < inp->key_count; ++ki) {
            if (inp->keys[ki].key == OS_KEY_RETURN && (inp->keys[ki].mods & OS_MOD_CTRL) != 0) ctrl_ent = 1;
        }
        NoteTblEditAction act = note_tbl_common_handle_edit_keys(app, &ts->edit_box, inp, now_sec, &shift, out_redraw);
        if (act == NTBL_EDIT_CANCEL) {
            ts->editing = 0;
            ts->editing_in_fx = 0;
        } else if (act == NTBL_EDIT_COMMIT_ENTER || act == NTBL_EDIT_COMMIT_TAB) {
            note_tbl_ux_commit_edit_move(app, tab, ts, act, shift, ctrl_ent, max_col, now_sec);
            *out_redraw = 1;
        }
        return;
    }
    b32 shift_space = 0;
    for (isize ki = 0; !inp->ime_active && ki < inp->key_count; ++ki) {
        if (inp->keys[ki].key == OS_KEY_SPACE && (inp->keys[ki].mods & OS_MOD_SHIFT) != 0 &&
            (inp->keys[ki].mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0) shift_space = 1;
    }
    Str typed = shift_space ? STR_EMPTY : note_tbl_common_filter_typed_text(&app->frame, inp);
    if (typed.len > 0) {
        ts->col_selected = table_col_h_nil();
        note_tbl_begin_edit(app, tab, ts, ts->cur_row, ts->cur_col, typed, 1);
        note_table_ensure_cell_visible(app, tab, ts);
        *out_redraw = 1;
        return;
    }
    NoteTblGeom g = note_tbl_calc_geom(app, tab, ts, app->anchors.editor_rect);
    i64 page_step = (i64)i32_max(NTBL_MIN_PAGE_ROWS, g.lay.vis_body_rows - 1), r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    b32 moved = 0, edited = 0;
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0, alt = (m & OS_MOD_ALT) != 0;
        i64 nr = 0;
        i32 nc = 0;
        b32 ext = 0, clr_sel = 0;
        if (note_tbl_ux_handle_special_key(app, tab, ts, k, m, total_rows, max_col, now_sec, &moved, &edited)) {
            if (edited) break;
        } else if (note_table_nav_key(k, m, ts->cur_row, ts->cur_col, total_rows - 1, max_col, page_step, 0, &nr, &nc, &ext, &clr_sel)) {
            if (clr_sel) ts->col_selected = table_col_h_nil();
            ts->tab_run_active = 0;
            note_tbl_set_cursor(ts, nr, nc, ext);
            moved = 1;
        } else if ((k == OS_KEY_RETURN || k == OS_KEY_F2) && !ctrl && !alt) {
            note_tbl_begin_edit(app, tab, ts, ts->cur_row, ts->cur_col, STR_EMPTY, 0);
            moved = 1;
            break;
        } else if (k == OS_KEY_DELETE || k == OS_KEY_BACKSPACE) {
            if (!note_tbl_block_log_edit(app, tab)) {
                b32 too_big = 0;
                note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
                if (note_tbl_clear_range_ex(&tab->doc, delim, r0, c0, r1, c1, now_sec, &too_big)) edited = 1;
                else if (too_big) note_app_set_status(app, "Selection too large to clear (>16 MiB / 1M rows)");
            }
        } else if (ctrl && k == OS_KEY_A) {
            ts->col_selected = table_col_h_nil();
            ts->sel_anchor_row = ts->sel_anchor_col = 0;
            ts->cur_row = total_rows - 1;
            ts->cur_col = max_col;
            moved = 1;
        } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X || k == OS_KEY_V)) {
            note_tbl_ux_handle_clip_key(app, tab, ts, doc, k, total_rows, now_sec, &moved, &edited);
        }
    }
    if (edited || moved) {
        ts->ctx_row = IDX_NONE;
        ts->ctx_col = table_col_h_nil();
        if (edited) note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
        else {
            i64 sync_r = note_tbl_is_log(tab) ? i64_max(0, ts->cur_row - (ts->has_header ? 1 : 0)) : ts->cur_row;
            note_tbl_common_sync_doc_cursor(tab, sync_r);
            note_table_ensure_cell_visible(app, tab, ts);
        }
        *out_redraw = 1;
    }
}

/* ---- Scrollbar Compatibility Wrapper ---- */

static void note_tbl_draw_sbar(NoteUi *ui, Rect sr, b32 horiz, i32 corner_h, f64 vis_ratio, f64 cur_frac,
                               b32 enabled, b32 *dragging, i32 *grab_off, b32 *out_dragged, f64 *out_frac) { note_tbl_common_draw_sbar(ui, sr, horiz, corner_h, vis_ratio, cur_frac, enabled, dragging, grab_off, out_dragged, out_frac); }

/* ---- Hit-Testing & Mouse Interactions ---- */

static void note_tbl_select_rows_all_cols(NoteApp *app, NoteTab *tab, NoteTableState *ts, i64 r0, i64 r1, f64 now_sec) {
    if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, now_sec);
    app->focus = FOCUS_EDITOR;
    ts->col_selected = table_col_h_nil();
    ts->tab_run_active = 0;
    ts->sel_anchor_row = r0;
    ts->cur_row = r1;
    ts->sel_anchor_col = 0;
    ts->cur_col = i32_max(0, ts->col_count - 1);
}
static void note_tbl_open_ctx(NoteUi *ui, NoteTab *tab, NoteTableState *ts, i64 row, i32 col, NoteContextKind kind) {
    if (ts->editing) (void)note_tbl_commit_edit(ui->app, tab, ts, ui->now_sec);
    ts->ctx_row = row;
    ts->ctx_col = table_col_h_from_idx0(col);
    if (kind == CTX_TABLE_COL) ts->col_selected = table_col_h_from_idx0(ts->cur_col = col);
    ui->app->focus = FOCUS_EDITOR;
    note_app_open_context_menu(ui->app, kind, ui->f.inp->mouse_x, ui->f.inp->mouse_y, ui->app->active_tab);
    *ui->f.needs_redraw = 1;
}
static void note_tbl_handle_mouse(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                  const NoteTblGeom *g, b32 hot, i32 *out_hover_div, i32 *out_hover_hdr) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 dpi = editor_dpi(app);
    i32 mx = inp->mouse_x, my = inp->mouse_y, hover_div = IDX_NONE, hover_hdr = IDX_NONE;
    i64 first_data = ts->has_header ? 1 : 0;
    i32 data_cols_w = i32_max(0, g->total_cols_w - g->add_col_w);
    ts->hover_add_row = ts->hover_add_col = 0;
    i32 rc_tmp = table_col_h_to_idx0(ts->resize_col), rc_drag = note_table_handle_resize_drag(ui, ts->col_count, ts->col_widths, &rc_tmp, ts->resize_start_x, ts->resize_start_w, NTBL_MIN_COL_W_DP, NTBL_MAX_COL_W_DP, dpi, out_hover_div);
    ts->resize_col = table_col_h_from_idx0(rc_tmp);
    if (rc_drag >= 0) {
        ts->col_manual[rc_drag] = 1;
        return;
    }
    if (note_tbl_ux_handle_fill_mouse(ui, tab, ts, g, hot, dpi)) return;
    if (hot && (ui_wheel_has_y(inp) || ui_wheel_has_x(inp))) {
        if ((inp->mods & OS_MOD_CTRL) != 0 && ui_wheel_has_y(inp)) {
            note_app_set_editor_font_size(app, app->editor_font_size + ui_wheel_zoom_step(inp));
        } else {
            note_table_wheel_scroll(app, inp, dpi, NE_SCROLL_SMOOTH_STEP, g->row_h, NTBL_WHEEL_ROWS,
                                    NE_HSCROLL_STEP_PX, NTBL_HSCROLL_STEP_MIN, g->lay.max_scroll_row,
                                    g->lay.max_scroll_x, &ts->scroll_row, &ts->scroll_rem_px, &ts->scroll_x);
        }
        *ui->f.needs_redraw = 1;
    }
    if (hot && ui_region_contains(g->lay.corner_r, mx, my)) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            note_tbl_select_rows_all_cols(app, tab, ts, 0, g->total_rows - 1, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    } else if (hot && ui_region_contains(g->lay.hdr_r, mx, my)) {
        i32 div_c = note_table_hit_divider(ts->col_widths, ts->col_count, g->lay.hdr_r.x - ts->scroll_x, mx, dpi, NTBL_RESIZE_HIT_PX);
        if (note_tbl_ux_try_add_col_hdr(ui, tab, ts, g, data_cols_w, div_c)) {
        } else if (div_c >= 0) {
            hover_div = div_c;
            i32 da = note_table_divider_click(ui, div_c, mx, NTBL_DBLCLK_DIV_ROW, NE_DBLCLK_SEC, ts->col_widths, &rc_tmp, &ts->resize_start_x, &ts->resize_start_w, &ts->last_click_row, &ts->last_click_col, &ts->last_click_t);
            ts->resize_col = table_col_h_from_idx0(rc_tmp);
            if (da == 1) note_tbl_autofit_col(note_tbl_doc_const(tab), note_tbl_delim(tab->lang), ts, div_c, g->fpx, dpi);
            if (da > 0) *ui->f.needs_redraw = 1;
        } else {
            i32 hc = note_tbl_hit_col(ts, g, mx);
            if (hc >= 0) {
                i32 col_x = g->lay.hdr_r.x - ts->scroll_x + note_tbl_col_x(ts, hc), col_w = ts->col_widths[hc];
                b32 ed_hdr = (ts->has_header && ts->editing && ts->edit_row == 0 && ts->edit_col == hc) ? 1 : 0;
                hover_hdr = ed_hdr ? IDX_NONE : hc;
                if (ui->f.cursor) *ui->f.cursor = ed_hdr ? OS_CURSOR_IBEAM : OS_CURSOR_HAND;
                if (inp->btn_pressed[OS_MBTN_LEFT]) {
                    if (inp->ime_active) os_window_ime_commit();
                    note_app_close_popover(app, 1);
                    app->focus = FOCUS_EDITOR;
                    ts->tab_run_active = 0;
                    ts->editing_in_fx = 0;
                    if (ed_hdr) {
                        note_table_edit_box_click(app, &ts->edit_box, col_x, mx, g->fpx, dpi, (inp->mods & OS_MOD_SHIFT) != 0, ui->now_sec);
                    } else {
                        if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
                        i32 sort_zone = i32_min(ui_sc(dpi, (f32)NTBL_SORT_ZONE_DP, NTBL_SORT_ZONE_MIN), col_w / NTBL_SORT_ZONE_DIV);
                        if (mx >= col_x + col_w - sort_zone) {
                            b32 desc = (table_col_h_to_idx0(ts->sort_col) == hc) ? !ts->sort_desc : 0;
                            ts->cur_col = ts->sel_anchor_col = hc;
                            ts->ctx_col = table_col_h_from_idx0(hc);
                            ts->ctx_row = 0;
                            (void)note_table_exec_cmd(app, desc ? CMD_TABLE_SORT_DESC : CMD_TABLE_SORT_ASC, ui->now_sec);
                        } else if (ts->has_header && note_table_is_dblclk(ts->last_click_row, ts->last_click_col, ts->last_click_t, 0, hc, ui->now_sec, NE_DBLCLK_SEC)) {
                            ts->col_selected = table_col_h_nil();
                            note_tbl_begin_edit(app, tab, ts, 0, hc, STR_EMPTY, 0);
                            note_table_edit_box_click(app, &ts->edit_box, col_x, mx, g->fpx, dpi, 0, ui->now_sec);
                            ts->edit_box.dragging = 0;
                            ts->last_click_row = IDX_NONE;
                        } else {
                            if ((inp->mods & OS_MOD_SHIFT) == 0) ts->sel_anchor_col = hc;
                            ts->col_selected = table_col_h_from_idx0(ts->cur_col = ts->last_click_col = hc);
                            ts->sel_anchor_row = i64_min(first_data, g->total_rows - 1);
                            ts->cur_row = i64_max(0, g->total_rows - 1);
                            ts->selecting_cols = 1;
                            ts->last_click_row = 0;
                            ts->last_click_t = ui->now_sec;
                        }
                    }
                    *ui->f.needs_redraw = 1;
                } else if (inp->btn_pressed[OS_MBTN_RIGHT]) note_tbl_open_ctx(ui, tab, ts, 0, hc, CTX_TABLE_COL);
            } else if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                note_tbl_open_ctx(ui, tab, ts, 0, i32_max(0, ts->col_count - 1), CTX_TABLE_COL);
            }
        }
    } else if (hot && ui_region_contains(g->lay.gutter_r, mx, my)) {
        i64 hr = note_tbl_ux_vis_to_doc_row(tab, ts, ts->scroll_row + (i64)((my - g->lay.body_r.y) / g->row_h), g->total_rows);
        if (hr >= first_data && hr < g->total_rows) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                note_tbl_ux_blur_ext(ts);
                i64 anc = ((inp->mods & OS_MOD_SHIFT) != 0) ? ts->sel_anchor_row : hr;
                note_tbl_select_rows_all_cols(app, tab, ts, anc, hr, ui->now_sec);
                ts->selecting_rows = 1;
                *ui->f.needs_redraw = 1;
            } else if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                i64 r0 = 0, r1 = 0;
                note_tbl_sel_bounds(ts, g->total_rows, &r0, 0, &r1, 0);
                if (hr < r0 || hr > r1) note_tbl_select_rows_all_cols(app, tab, ts, hr, hr, ui->now_sec);
                note_tbl_open_ctx(ui, tab, ts, hr, ts->cur_col, CTX_TABLE);
            }
        } else if (g->has_add_row && hr == g->total_rows) {
            ts->hover_add_row = 1;
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            chrome_set_tooltip(ui, &app->anchors, rect_make(g->lay.gutter_r.x, my - g->row_h / 2, g->lay.gutter_r.w, g->row_h), STR("Add row"), 1);
            if (inp->btn_pressed[OS_MBTN_LEFT]) note_tbl_ux_click_add_row(ui, tab, ts, 0, 0);
            else if (inp->btn_pressed[OS_MBTN_RIGHT]) note_tbl_open_ctx(ui, tab, ts, g->total_rows - 1, ts->cur_col, CTX_TABLE);
        } else if (inp->btn_pressed[OS_MBTN_RIGHT]) {
            note_tbl_open_ctx(ui, tab, ts, g->total_rows - 1, ts->cur_col, CTX_TABLE);
        }
    } else if (hot && ui_region_contains(g->lay.body_r, mx, my)) {
        i64 hr = note_tbl_ux_vis_to_doc_row(tab, ts, ts->scroll_row + (i64)((my - g->lay.body_r.y) / g->row_h), g->total_rows);
        i32 hc = note_tbl_hit_col(ts, g, mx);
        b32 ok = (hr >= first_data && hr < g->total_rows && hc >= 0 && hc < ts->col_count);
        b32 on_add_row = (g->has_add_row && hr == g->total_rows && mx >= g->lay.body_r.x &&
                          mx < g->lay.body_r.x - ts->scroll_x + data_cols_w) ? 1 : 0;
        if (ok && ts->editing && hr == ts->edit_row && hc == ts->edit_col && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
        if (on_add_row) {
            ts->hover_add_row = 1;
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) note_tbl_ux_click_add_row(ui, tab, ts, (hc >= 0) ? hc : 0, 1);
            else if (inp->btn_pressed[OS_MBTN_RIGHT]) note_tbl_open_ctx(ui, tab, ts, g->total_rows - 1, (hc >= 0) ? hc : ts->cur_col, CTX_TABLE);
        } else if (ok && inp->btn_pressed[OS_MBTN_LEFT]) {
            if (inp->ime_active) os_window_ime_commit();
            note_app_close_popover(app, 1);
            note_tbl_ux_blur_ext(ts);
            app->focus = FOCUS_EDITOR;
            if (ts->editing && !(hr == ts->edit_row && hc == ts->edit_col) &&
                note_tbl_ux_try_insert_cell_ref(app, ts, hr, hc, ui->now_sec)) {
                *ui->f.needs_redraw = 1;
                return;
            }
            ts->col_selected = table_col_h_nil();
            ts->tab_run_active = 0;
            ts->editing_in_fx = 0;
            i32 cell_x = (hc == 0 && note_tbl_ux_freeze_active(ts, g)) ? g->lay.body_r.x : (g->lay.body_r.x - ts->scroll_x + note_tbl_col_x(ts, hc));
            if (ts->editing && hr == ts->edit_row && hc == ts->edit_col) {
                note_table_edit_box_click(app, &ts->edit_box, cell_x, mx, g->fpx, dpi, (inp->mods & OS_MOD_SHIFT) != 0, ui->now_sec);
            } else {
                if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
                if (note_table_is_dblclk(ts->last_click_row, ts->last_click_col, ts->last_click_t, hr, hc, ui->now_sec, NE_DBLCLK_SEC)) {
                    note_tbl_begin_edit(app, tab, ts, hr, hc, STR_EMPTY, 0);
                    note_table_edit_box_click(app, &ts->edit_box, cell_x, mx, g->fpx, dpi, 0, ui->now_sec);
                    ts->edit_box.dragging = 0;
                    ts->last_click_row = IDX_NONE;
                } else {
                    note_tbl_set_cursor(ts, hr, hc, (inp->mods & OS_MOD_SHIFT) != 0);
                    ts->selecting = 1;
                    ts->last_click_row = hr;
                    ts->last_click_col = hc;
                    ts->last_click_t = ui->now_sec;
                    ts->ctx_row = IDX_NONE;
        ts->ctx_col = table_col_h_nil();
                    note_tbl_common_sync_doc_cursor(tab, note_tbl_is_log(tab) ? i64_max(0, hr - (ts->has_header ? 1 : 0)) : hr);
                }
            }
            *ui->f.needs_redraw = 1;
        } else if (inp->btn_pressed[OS_MBTN_RIGHT]) {
            if (ok) {
                i64 r0 = 0, r1 = 0;
                i32 c0 = 0, c1 = 0;
                note_tbl_sel_bounds(ts, g->total_rows, &r0, &c0, &r1, &c1);
                if (hr < r0 || hr > r1 || hc < c0 || hc > c1) note_tbl_set_cursor(ts, hr, hc, 0);
                ts->col_selected = table_col_h_nil();
                note_tbl_open_ctx(ui, tab, ts, hr, hc, CTX_TABLE);
            } else {
                note_tbl_open_ctx(ui, tab, ts, g->total_rows - 1, (hc >= 0) ? hc : ts->cur_col, CTX_TABLE);
            }
        }
    }
    note_tbl_ux_handle_active_drags(ui, tab, ts, g);
    if (out_hover_div) *out_hover_div = hover_div;
    if (out_hover_hdr) *out_hover_hdr = hover_hdr;
}

static void note_table_draw_viewport(NoteUi *ui, NoteTab *tab, Rect ed_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 dpi = editor_dpi(app);
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return;
    doc_begin_frame_budget(NTBL_FRAME_LAZY_PCS);
    note_tbl_ensure_layout(app, tab, ts);
    note_log_fit_msg_col(app, tab, ts, ed_r);
    note_tbl_ux_sync_find_viewport(app, tab, ts);
    NoteTblGeom g = note_tbl_calc_geom(app, tab, ts, ed_r), g_pre = g;
    ts->scroll_row = i64_clamp(0, ts->scroll_row, g.lay.max_scroll_row);
    ts->scroll_x = i32_clamp(0, ts->scroll_x, g.lay.max_scroll_x);
    b32 drew_col_bar = g.show_col_bar;
    if (g.show_formula_bar) note_sheet_draw_formula_bar(ui, tab, ts, g.formula_bar_r, g.total_rows);
    if (g.show_col_bar && note_tbl_is_log(tab)) note_log_draw_toolbar(ui, tab, ts, g.col_bar_r, g.data_rows, ts->has_header ? i64_max(0, g.total_rows - 1) : g.total_rows);
    else if (g.show_col_bar) note_sheet_draw_col_bar(ui, tab, ts, g.col_bar_r);
    if (g.show_sheet_bar) note_tbl_draw_sheet_bar(ui, tab, g.sheet_bar_r);
    if (g.show_log_detail) note_log_draw_detail_strip(ui, tab, ts, g.log_detail_r, g.total_rows);
    (void)note_table_draw_sbars(ui, &g.lay, g.sb_w, g.scroll_rows, g.total_cols_w,
                                &ts->scroll_row, &ts->scroll_rem_px, &ts->scroll_x,
                                &ts->dragging_vbar, &ts->vbar_grab_y,
                                &ts->dragging_hbar, &ts->hbar_grab_x);
    const NoteSheetStyles *st = note_sheet_styles_active(tab);
    NoteTblUxExt *ux_v = note_tbl_ux_ext_get(ts);
    b32 grid_allow = (ui->f.allow_input && (!st || st->color_menu == NSH_MENU_NONE) && (!ux_v || !ux_v->sheet_ctx_open)) ? 1 : 0;
    b32 hot = note_editor_canvas_begin(c, ui->f.inp, grid_allow, g.lay.grid_r);
    i32 hover_div = IDX_NONE, hover_hdr = IDX_NONE;
    note_tbl_handle_mouse(ui, tab, ts, &g, hot, &hover_div, &hover_hdr);
    note_tbl_ensure_layout(app, tab, ts);
    g = note_tbl_calc_geom(app, tab, ts, ed_r);
    if (drew_col_bar != g.show_col_bar) {
        g = g_pre;
        app->immediate_redraw = 1;
    }
    ts->scroll_row = i64_clamp(0, ts->scroll_row, g.lay.max_scroll_row);
    ts->scroll_x = i32_clamp(0, ts->scroll_x, g.lay.max_scroll_x);
    draw_rect_fill(c, g.lay.grid_r, th->bg);
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, g.total_rows, &r0, &c0, &r1, &c1);
    st = note_sheet_styles_active(tab);
    Color zebra_col = rgba(th->text.r, th->text.g, th->text.b, NTBL_ZEBRA_ALPHA), sel_col = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_SEL_ALPHA);
    Color hdr_hl_col = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_HDR_HL_ALPHA), gut_sel_col = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_GUT_SEL_ALPHA);
    Color col_tint = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_COL_TINT_ALPHA);
    u8 delim = note_tbl_delim(tab->lang), *lbuf = arena_push_raw(&app->frame, u8, NOTE_LINE_READ_CAP), *tbuf = arena_push_raw(&app->frame, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(&app->frame, NoteTblCell, NOTE_TBL_MAX_COLS);
    OS_FontMetrics fm_bold = os_font_metrics(OS_FONT_BOLD, g.fpx), fm_mono = os_font_metrics(OS_FONT_MONO, g.fpx);
    i32 sort_w = ui_sc(dpi, (f32)NTBL_SORT_IND_W_DP, NTBL_SORT_IND_MIN), gpad = ui_sc(dpi, (f32)NTBL_GUTTER_PAD_X_DP, NTBL_GUTTER_PAD_MIN);
    note_table_draw_corner(c, th, g.lay.corner_r, g.fpx, fm_bold.line_height);
    Str find_q = app->find_open ? textbox_str(&app->find_box) : STR_EMPTY, hdr_line = STR_EMPTY;
    OvlHoverTip ovl_tip = {0};
    i32 data_cols_w = i32_max(0, g.total_cols_w - g.add_col_w);
    i32 band_w = i32_min(g.lay.body_r.w, i32_max(0, data_cols_w - ts->scroll_x));
    b32 freeze_a = note_tbl_ux_freeze_active(ts, &g);
    draw_rect_fill(c, g.lay.hdr_r, th->bar_bg);
    const NoteDoc *doc = note_tbl_doc_const(tab);
    i32 hdr_ncells = (ts->has_header && doc) ? md_hl_csv_read_parse(doc, 0, delim, lbuf, cells, tbuf, &hdr_line) : 0;
    canvas_push_clip(c, g.lay.hdr_r);
    if (ts->has_header && band_w > 0) md_hl_csv_row_tint(app, c, th, 0, rect_make(g.lay.hdr_r.x, g.lay.hdr_r.y, band_w, g.lay.hdr_r.h), dpi);
    i32 n_draw_cols = i32_min(ts->col_count, NOTE_TBL_MAX_COLS);
    for (i32 ci = 0; ci < n_draw_cols; ++ci) {
        i32 col = freeze_a ? ((ci + 1 < n_draw_cols) ? (ci + 1) : 0) : ci;
        i32 col_w = ts->col_widths[col];
        b32 pinned = (freeze_a && col == 0) ? 1 : 0;
        i32 hx = pinned ? g.lay.hdr_r.x : (g.lay.hdr_r.x - ts->scroll_x + note_tbl_col_x(ts, col));
        Rect hr = rect_make(hx, g.lay.hdr_r.y, col_w, g.lay.hdr_r.h);
        if (!pinned && (hr.x + hr.w <= g.lay.hdr_r.x || hr.x >= g.lay.hdr_r.x + g.lay.hdr_r.w)) continue;
        if (pinned) draw_rect_fill(c, hr, th->bar_bg);
        char alpha_buf[NOTE_TBL_ALPHA_BUF_CAP];
        char hev_buf[NSH_EVAL_BUF_CAP];
        b32 ed_hdr = (ts->has_header && ts->editing && ts->edit_row == 0 && ts->edit_col == col) ? 1 : 0;
        Str lbl = (ts->has_header && col < hdr_ncells) ? str_make(tbuf + cells[col].text_off, cells[col].text_len) : note_tbl_col_alpha_label(col, alpha_buf, (isize)sizeof(alpha_buf));
        Str h_raw = lbl;
        if (!ed_hdr && ts->has_header && doc && note_sheet_str_is_formula(lbl)) {
            Str ev = note_sheet_eval_cell_at_pub(doc, delim, note_sheet_trim_lead(lbl), 0, col, ts->has_header, hev_buf, (isize)sizeof(hev_buf));
            if (ev.len > 0) {
                h_raw = ev;
                lbl = ev;
            }
        }
        NoteCellStyle hcs;
        b32 has_hcs = ts->has_header ? note_sheet_resolve_cell_style(st, 0, col, r0, c0, r1, c1, &hcs) : 0;
        if (ts->has_header && !ed_hdr) (void)note_sheet_cond_eval_cell_ex(doc, delim, ts->has_header, st, 0, col, h_raw, lbl, &hcs, &has_hcs);
        b32 h_has_bg = 0;
        Color h_bg = th->bar_bg, h_fg = th->text;
        if (has_hcs) {
            note_sheet_cell_colors(th, &hcs, &h_has_bg, &h_bg, &h_fg);
            if (h_has_bg) draw_rect_fill(c, hr, h_bg);
        }
        b32 col_sel = (col >= c0 && col <= c1) ? 1 : 0, is_col_act = (col == table_col_h_to_idx0(ts->col_selected)) ? 1 : 0;
        if ((ts->has_header && r0 == 0 && col_sel) || is_col_act) draw_rect_fill(c, hr, sel_col);
        else if (col_sel || col == table_col_h_to_idx0(ts->sort_col)) draw_rect_fill(c, hr, hdr_hl_col);
        if (is_col_act) draw_rect_fill(c, rect_get_top(hr, NTBL_STRIPE_H), th->accent_bg);
        if (ts->has_header && ts->cur_row == 0 && ts->cur_col == col) note_tbl_common_set_caret_anchor(app, g.lay.hdr_r, hr);
        if (ed_hdr)
            note_tbl_common_draw_cell_editor(app, c, th, ui->f.inp, &ts->edit_box, hr, g.lay.hdr_r, OS_FONT_MONO, g.fpx, dpi);
        else {
            OS_FontStyle hfst = note_sheet_cell_font(has_hcs ? &hcs : 0, 1);
            OS_FontMetrics hfm = (hfst == OS_FONT_BOLD) ? fm_bold : os_font_metrics(hfst, g.fpx);
            b32 show_tri = (col == table_col_h_to_idx0(ts->sort_col) || col == hover_hdr || is_col_act) ? 1 : 0;
            i32 hmax_w = i32_max(0, hr.w - g.cell_pad_x * 2 - (show_tri ? sort_w : 0));
            Str fit = note_tbl_common_fit_cell(&app->frame, hfst, g.fpx, lbl, hmax_w);
            Rect htext_r = rect_make(hr.x, hr.y, i32_max(0, hr.w - (show_tri ? sort_w : 0)), hr.h);
            i32 htx = (has_hcs && hcs.align != (u8)NCELL_ALIGN_AUTO)
                      ? note_table_align_text_x(hcs.align, hfst, g.fpx, fit, htext_r, g.cell_pad_x)
                      : (hr.x + g.cell_pad_x);
            if (ts->has_header) md_hl_csv_cell_hl(app, c, th, 0, hdr_line, cells, hdr_ncells, ts->col_count, col, lbl, fit, hfst, g.fpx, htx, hr, g.lay.hdr_r, find_q, ts->cur_row == 0 && ts->cur_col == col);
            if (fit.len > 0) {
                canvas_push_clip(c, hr);
                draw_text_deco(c, hfst, g.fpx, htx, hr.y + (hr.h - hfm.line_height) / 2, fit, h_fg, note_sheet_cell_deco(has_hcs ? &hcs : 0));
                canvas_pop_clip(c);
            }
            if (show_tri && hr.w > sort_w + g.cell_pad_x) note_tbl_common_draw_sort_tri(c, hr.x + hr.w - sort_w / 2 - g.cell_pad_x / 2, hr.y + hr.h / 2, (col == table_col_h_to_idx0(ts->sort_col)) ? ts->sort_desc : 0, (col == table_col_h_to_idx0(ts->sort_col)) ? th->accent_bg : th->muted_text);
            if (has_hcs) note_sheet_draw_cell_borders(c, hr, th, hcs.flags);
            if (ts->has_header && ts->cur_row == 0 && ts->cur_col == col) draw_rect_outline(c, hr, th->accent_bg, NTBL_CMN_SEL_BORDER_W);
        }
        draw_rect_fill(c, rect_make(hr.x + hr.w - (pinned ? 2 : 1), hr.y, (pinned || col == hover_div) ? 2 : 1, hr.h), (col == hover_div) ? th->accent_bg : (pinned ? th->gutter_border : th->bar_border));
    }
    note_tbl_ux_draw_add_col_hdr(ui, ts, &g, g.lay.hdr_r.x - ts->scroll_x + data_cols_w, fm_bold.line_height);
    if (ts->has_header) md_hl_csv_row_badges(ui, 0, g.lay.hdr_r.y, g.lay.hdr_r.h, g.lay.hdr_r, g.fpx, dpi, hot, &ovl_tip);
    draw_rect_fill(c, rect_get_bottom(g.lay.hdr_r, 1), th->gutter_border);
    canvas_pop_clip(c);
    draw_rect_fill(c, g.lay.gutter_r, th->gutter_bg);
    draw_rect_fill(c, rect_get_right(g.lay.gutter_r, 1), th->gutter_border);
    i64 first_doc = (ts->has_header ? 1 : 0) + ts->scroll_row, last_drawn = first_doc;
    for (i64 vi = 0; vi <= (i64)g.lay.vis_body_rows; ++vi) {
        i64 row_idx = note_tbl_ux_vis_to_doc_row(tab, ts, ts->scroll_row + vi, g.total_rows);
        if (row_idx < 0 || row_idx >= g.total_rows) break;
        i32 ry = g.lay.body_r.y + (i32)vi * g.row_h;
        if (ry >= g.lay.body_r.y + g.lay.body_r.h) break;
        last_drawn = row_idx;
        Rect gr = rect_make(g.lay.gutter_r.x, ry, g.lay.gutter_r.w, g.row_h);
        note_table_draw_gutter_row(app, c, th, g.lay.gutter_r, gr, row_idx, r0, r1, ts->cur_row,
                                   g.fpx, fm_mono.line_height, gpad, gut_sel_col);
        Str row_line = STR_EMPTY;
        i32 nc = doc ? md_hl_csv_read_parse(doc, row_idx, delim, lbuf, cells, tbuf, &row_line) : 0;
        b32 odd_row = (((ts->scroll_row + vi) & 1) != 0) ? 1 : 0;
        canvas_push_clip(c, g.lay.body_r);
        if (odd_row && band_w > 0) draw_rect_fill(c, rect_make(g.lay.body_r.x, ry, band_w, g.row_h), zebra_col);
        if (band_w > 0) md_hl_csv_row_tint(app, c, th, row_idx, rect_make(g.lay.body_r.x, ry, band_w, g.row_h), dpi);
        for (i32 ci = 0; ci < n_draw_cols; ++ci) {
            i32 col = freeze_a ? ((ci + 1 < n_draw_cols) ? (ci + 1) : 0) : ci;
            i32 col_w = ts->col_widths[col];
            b32 pinned = (freeze_a && col == 0) ? 1 : 0;
            i32 cx = pinned ? g.lay.body_r.x : (g.lay.body_r.x - ts->scroll_x + note_tbl_col_x(ts, col));
            Rect cr = rect_make(cx, ry, col_w, g.row_h);
            if (!pinned && (cr.x + cr.w <= g.lay.body_r.x || cr.x >= g.lay.body_r.x + g.lay.body_r.w)) continue;
            if (pinned) {
                draw_rect_fill(c, cr, th->bg);
                if (odd_row) draw_rect_fill(c, cr, zebra_col);
            }
            char raw_ev_buf[NSH_EVAL_BUF_CAP];
            char ev_buf[NSH_EVAL_BUF_CAP];
            b32 is_ed_cell = (ts->editing && ts->edit_row == row_idx && ts->edit_col == col) ? 1 : 0;
            Str cs = (!is_ed_cell && col < nc && cells[col].text_len > 0) ? str_make(tbuf + cells[col].text_off, cells[col].text_len) : STR_EMPTY;
            Str raw_eval = cs;
            if (!is_ed_cell && doc && note_sheet_str_is_formula(cs)) {
                Str ev = note_sheet_eval_cell_at_pub(doc, delim, note_sheet_trim_lead(cs), row_idx, col, ts->has_header, raw_ev_buf, (isize)sizeof(raw_ev_buf));
                if (ev.len > 0) {
                    raw_eval = ev;
                    cs = note_sheet_format_eval_pub(ev, ts->col_fmt[col], ev_buf, (isize)sizeof(ev_buf));
                }
            } else if (!is_ed_cell && cs.len > 0 && ts->col_fmt[col] != COL_FMT_AUTO && ts->col_fmt[col] != COL_FMT_TEXT) {
                cs = note_sheet_format_eval_pub(cs, ts->col_fmt[col], ev_buf, (isize)sizeof(ev_buf));
            }
            NoteCellStyle cstyle;
            b32 has_cs = note_sheet_resolve_cell_style(st, row_idx, col, r0, c0, r1, c1, &cstyle);
            if (!is_ed_cell) (void)note_sheet_cond_eval_cell_ex(doc, delim, ts->has_header, st, row_idx, col, raw_eval, cs, &cstyle, &has_cs);
            b32 c_has_bg = 0, log_lvl_bold = 0;
            Color c_bg = th->bg, c_fg = th->text;
            if (has_cs) note_sheet_cell_colors(th, &cstyle, &c_has_bg, &c_bg, &c_fg);
            if (!is_ed_cell && note_tbl_is_log(tab) && col == LOG_UI_COL_LEVEL && cs.len > 0) {
                note_log_style_level_cell(th, cs, &c_has_bg, &c_bg, &c_fg, &log_lvl_bold);
            }
            if (c_has_bg) draw_rect_fill(c, cr, c_bg);
            if (col == table_col_h_to_idx0(ts->col_selected)) draw_rect_fill(c, cr, col_tint);
            if (row_idx >= r0 && row_idx <= r1 && col >= c0 && col <= c1) draw_rect_fill(c, cr, sel_col);
            note_table_draw_br_borders(c, cr, th->bar_border, pinned ? th->gutter_border : th->bar_border);
            if (pinned) draw_rect_fill(c, rect_make(cr.x + cr.w - 2, cr.y, 2, cr.h), th->gutter_border);
            if (has_cs) note_sheet_draw_cell_borders(c, cr, th, cstyle.flags);
            if (row_idx == ts->cur_row && col == ts->cur_col) note_tbl_common_set_caret_anchor(app, g.lay.body_r, cr);
            if (is_ed_cell)
                note_tbl_common_draw_cell_editor(app, c, th, ui->f.inp, &ts->edit_box, cr, g.lay.body_r, OS_FONT_MONO, g.fpx, dpi);
            else {
                OS_FontStyle cfst = log_lvl_bold ? OS_FONT_BOLD : note_sheet_cell_font(has_cs ? &cstyle : 0, 0);
                OS_FontMetrics cfm = (cfst == OS_FONT_MONO) ? fm_mono : os_font_metrics(cfst, g.fpx);
                Str fit = (cs.len > 0) ? note_tbl_common_fit_cell(&app->frame, cfst, g.fpx, cs, i32_max(0, cr.w - g.cell_pad_x * 2)) : STR_EMPTY;
                i32 tx = note_tbl_cell_text_x(ts, col, has_cs ? cstyle.align : (u8)NCELL_ALIGN_AUTO, cfst, cs, fit, g.fpx, cr, g.cell_pad_x);
                md_hl_csv_cell_hl(app, c, th, row_idx, row_line, cells, nc, ts->col_count, col, cs, fit, cfst, g.fpx, tx, cr, g.lay.body_r, find_q, row_idx == ts->cur_row && col == ts->cur_col);
                if (fit.len > 0) {
                    canvas_push_clip(c, cr);
                    i32 cty = cr.y + (cr.h - cfm.line_height) / 2;
                    TextDeco cdeco = note_sheet_cell_deco(has_cs ? &cstyle : 0);
                    b32 custom_fg = (has_cs && (cstyle.flags & NCELL_F_HAS_FG) != 0u) ? 1 : 0;
                    if (app->syntax_highlight && !custom_fg && (note_sheet_str_is_formula(fit) || note_sheet_str_is_error(fit))) {
                        (void)note_sheet_draw_syn_text_deco(c, th, cfst, g.fpx, tx, cty, fit, c_fg, cdeco);
                    } else {
                        draw_text_deco(c, cfst, g.fpx, tx, cty, fit, c_fg, cdeco);
                    }
                    canvas_pop_clip(c);
                }
                if (row_idx == ts->cur_row && col == ts->cur_col) draw_rect_outline(c, cr, th->accent_bg, NTBL_CMN_SEL_BORDER_W);
            }
        }
        md_hl_csv_row_badges(ui, row_idx, ry, g.row_h, g.lay.body_r, g.fpx, dpi, hot, &ovl_tip);
        canvas_pop_clip(c);
    }
    if (g.has_add_row && g.total_rows >= first_doc) {
        i32 add_ry = g.lay.body_r.y + (i32)(g.total_rows - first_doc) * g.row_h;
        note_tbl_ux_draw_add_row(ui, ts, &g, add_ry, fm_mono.line_height);
    }
    note_tbl_ux_draw_fill_overlay(ui, tab, ts, &g, r0, c0, r1, c1, dpi);
    if (ovl_tip.active) ovl_draw_hover_card(ui, g.lay.grid_r, &ovl_tip, g.fpx, dpi);
    app->last_vis_start_line = first_doc;
    app->last_vis_end_line = last_drawn;
    app->fast_paint.valid = 0;
    note_editor_canvas_end(c);
    note_sheet_draw_color_menu(ui, tab, ts, ed_r, r0, c0, r1, c1);
    note_sheet_draw_tab_ctx_menu(ui, tab, ts, ed_r);
    doc_begin_frame_budget(0);
}
