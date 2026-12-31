#pragma once

/*
 * app/note_table_view.h — CSV/TSV WYSIWYG Virtualized Spreadsheet Grid UI (Pure C11).
 *
 * Included by app/note_views.c right after app/note_editor_nav.h.
 * Renders ONLY visible rows from the piece-table document (O(visible_rows) RAM/CPU),
 * with sticky header row, column sort & drag-resize + double-click auto-fit,
 * rectangular selection, in-cell editing, clipboard range copy/paste, and CTX_TABLE menu.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_table.h"

enum {
    NTBL_MIN_COL_W_DP     = 48,   NTBL_MAX_COL_W_DP     = 600,  NTBL_DEF_COL_W_DP     = 120,
    NTBL_GUTTER_W_DP      = 46,   NTBL_GUTTER_MIN_W     = 34,   NTBL_GUTTER_PAD_X_DP  = 8,
    NTBL_GUTTER_PAD_MIN   = 4,    NTBL_GUTTER_MIN_DIGS  = 3,    NTBL_HDR_EXTRA_DP     = 4,
    NTBL_HDR_EXTRA_MIN    = 2,    NTBL_CELL_PAD_X_DP    = 8,    NTBL_CELL_PAD_MIN     = 4,
    NTBL_RESIZE_HIT_PX    = 4,    NTBL_SORT_IND_W_DP    = 14,   NTBL_SORT_IND_MIN     = 10,
    NTBL_BORDER_SEL_W     = 2,    NTBL_ZEBRA_ALPHA      = 14,   NTBL_SEL_ALPHA        = 56,
    NTBL_HDR_HL_ALPHA     = 26,   NTBL_GUT_SEL_ALPHA    = 36,   NTBL_MIN_PAGE_ROWS    = 4,
    NTBL_WHEEL_ROWS       = 3,    NTBL_HSCROLL_STEP_MIN = 24,   NTBL_EDIT_PAD_X_DP    = 6,
    NTBL_EDIT_PAD_MIN     = 3,    NTBL_AUTO_FIT_SAMPLE  = 256,  NTBL_DBLCLK_DIV_ROW   = -2,
};

typedef struct {
    Rect vbar_r, hbar_r, grid_r, corner_r, hdr_r, gutter_r, body_r;
    i32  fpx, row_h, hdr_h, gutter_w, cell_pad_x, sb_w;
    i32  total_cols_w, vis_body_rows, max_scroll_x;
    i64  total_rows, data_rows, max_scroll_row;
    b32  show_hbar;
} NoteTblGeom;

void note_tab_free_table_state(NoteTab *tab) {
    note_tab_free_md_tbl_edit(tab);
    if (!tab || !tab->table) return;
    os_mem_free(tab->table);
    tab->table = 0;
}
NoteTableState *note_tab_ensure_table_state(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->table) {
        NoteTableState *ts = (NoteTableState *)os_mem_calloc(1, sizeof(NoteTableState));
        if (!ts) return 0;
        ts->has_header = 1;
        ts->sort_col = IDX_NONE;
        ts->resize_col = IDX_NONE;
        ts->last_click_row = IDX_NONE;
        ts->last_click_col = IDX_NONE;
        ts->ctx_row = IDX_NONE;
        ts->ctx_col = IDX_NONE;
        tab->table = ts;
    }
    return tab->table;
}
static inline i32 note_tbl_read_parse(const NoteDoc *doc, i64 row, u8 delim,
                                      u8 *lbuf, NoteTblCell *cells, u8 *tbuf) {
    return md_hl_csv_read_parse(doc, row, delim, lbuf, cells, tbuf, 0);
}
static void note_tbl_sync_doc_cursor(NoteTab *tab, i64 row) {
    tab->doc.cursor = doc_offset_from_line(&tab->doc, row);
    tab->doc.sel_anchor = tab->doc.cursor;
    tab->doc.has_sel = 0;
}

static void note_tbl_sel_bounds(const NoteTableState *ts, i64 total_rows,
                                i64 *out_r0, i32 *out_c0, i64 *out_r1, i32 *out_c1) {
    i64 max_r = i64_max(0, total_rows - 1);
    i32 max_c = i32_max(0, ts->col_count - 1);
    i64 ra = i64_clamp(0, ts->sel_anchor_row, max_r);
    i64 rb = i64_clamp(0, ts->cur_row, max_r);
    i32 ca = i32_clamp(0, ts->sel_anchor_col, max_c);
    i32 cb = i32_clamp(0, ts->cur_col, max_c);
    if (out_r0) *out_r0 = i64_min(ra, rb);
    if (out_r1) *out_r1 = i64_max(ra, rb);
    if (out_c0) *out_c0 = i32_min(ca, cb);
    if (out_c1) *out_c1 = i32_max(ca, cb);
}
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
    if (ts->layout_gen != tab->doc.edit_gen || ts->layout_fpx != fpx || ts->col_count <= 0) {
        if (ts->editing && ts->layout_gen != 0 && ts->layout_gen != tab->doc.edit_gen) ts->editing = 0;
        note_tbl_measure_layout(&tab->doc, note_tbl_delim(tab->lang), ts, fpx, dpi);
        if (ts->col_count < 1) {
            ts->col_count = 1;
            ts->col_widths[0] = ui_sc(dpi, (f32)NTBL_DEF_COL_W_DP, NTBL_MIN_COL_W_DP);
        }
        ts->col_count = i32_clamp(1, ts->col_count, NOTE_TBL_MAX_COLS);
    }
    i64 max_r = i64_max(0, doc_total_lines(&tab->doc) - 1);
    i32 max_c = i32_max(0, ts->col_count - 1);
    ts->cur_row = i64_clamp(0, ts->cur_row, max_r);
    ts->cur_col = i32_clamp(0, ts->cur_col, max_c);
    ts->sel_anchor_row = i64_clamp(0, ts->sel_anchor_row, max_r);
    ts->sel_anchor_col = i32_clamp(0, ts->sel_anchor_col, max_c);
    if (ts->sort_col >= ts->col_count) ts->sort_col = IDX_NONE;
}

static NoteTblGeom note_tbl_calc_geom(const NoteApp *app, const NoteTab *tab,
                                      const NoteTableState *ts, Rect ed_r) {
    NoteTblGeom g;
    mem_zero(&g, sizeof(g));
    f32 dpi = editor_dpi(app);
    f32 z = note_app_effective_scale(app);
    g.fpx = editor_font_px(app);
    g.row_h = i32_max(1, editor_line_height(app));
    g.hdr_h = g.row_h + ui_sc(dpi, (f32)NTBL_HDR_EXTRA_DP, NTBL_HDR_EXTRA_MIN);
    g.cell_pad_x = ui_sc(dpi, (f32)NTBL_CELL_PAD_X_DP, NTBL_CELL_PAD_MIN);
    g.sb_w = ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W);
    g.total_rows = i64_max(1, doc_total_lines(&tab->doc));
    g.data_rows = ts->has_header ? i64_max(0, g.total_rows - 1) : g.total_rows;

    i32 digs = 1;
    for (i64 v = g.total_rows; v >= NE_DEC_BASE; v /= NE_DEC_BASE) digs++;
    if (digs < NTBL_GUTTER_MIN_DIGS) digs = NTBL_GUTTER_MIN_DIGS;
    i32 dw = i32_max(NE_MIN_DIGIT_W, os_text_width(OS_FONT_MONO, g.fpx, STR("0")));
    i32 gpad = ui_sc(dpi, (f32)NTBL_GUTTER_PAD_X_DP, NTBL_GUTTER_PAD_MIN);
    g.gutter_w = i32_max(ui_sc(dpi, (f32)NTBL_GUTTER_W_DP, NTBL_GUTTER_MIN_W), digs * dw + gpad * 2);

    i32 min_cw = ui_sc(dpi, (f32)NTBL_MIN_COL_W_DP, NTBL_MIN_COL_W_DP);
    for (i32 c = 0; c < ts->col_count && c < NOTE_TBL_MAX_COLS; ++c) {
        g.total_cols_w += (ts->col_widths[c] > 0) ? ts->col_widths[c] : min_cw;
    }

    Rect rem = ed_r;
    g.vbar_r = rect_cut_right(&rem, g.sb_w);
    i32 est_bw = i32_max(1, rem.w - g.gutter_w);
    g.show_hbar = (rem.h > g.hdr_h + g.sb_w * 2 && (ts->scroll_x > 0 || g.total_cols_w > est_bw)) ? 1 : 0;
    if (g.show_hbar) g.hbar_r = rect_cut_bottom(&rem, g.sb_w);
    g.grid_r = rem;
    Rect top_s = rect_cut_top(&rem, g.hdr_h);
    g.corner_r = rect_cut_left(&top_s, g.gutter_w);
    g.hdr_r = top_s;
    g.gutter_r = rect_cut_left(&rem, g.gutter_w);
    g.body_r = rem;
    g.vis_body_rows = i32_max(1, g.body_r.h / g.row_h);
    g.max_scroll_row = i64_max(0, g.data_rows - (i64)g.vis_body_rows);
    g.max_scroll_x = i32_max(0, g.total_cols_w - g.body_r.w);
    return g;
}

static i32 note_tbl_col_x(const NoteTableState *ts, i32 col) {
    i32 x = 0;
    for (i32 i = 0; i < col && i < ts->col_count && i < NOTE_TBL_MAX_COLS; ++i) x += ts->col_widths[i];
    return x;
}
static void note_table_ensure_cell_visible(NoteApp *app, NoteTab *tab, NoteTableState *ts) {
    if (!app || !tab || !ts || app->anchors.editor_rect.w <= 0) return;
    NoteTblGeom g = note_tbl_calc_geom(app, tab, ts, app->anchors.editor_rect);
    if (!(ts->has_header && ts->cur_row == 0)) {
        i64 brow = i64_max(0, ts->cur_row - (ts->has_header ? 1 : 0));
        if (brow < ts->scroll_row) ts->scroll_row = brow;
        else if (brow >= ts->scroll_row + (i64)g.vis_body_rows) ts->scroll_row = brow - (i64)g.vis_body_rows + 1;
        ts->scroll_row = i64_clamp(0, ts->scroll_row, g.max_scroll_row);
        ts->scroll_rem_px = 0.0f;
    }
    if (ts->cur_col >= 0 && ts->cur_col < ts->col_count) {
        i32 cx0 = note_tbl_col_x(ts, ts->cur_col);
        i32 cx1 = cx0 + ts->col_widths[ts->cur_col];
        if (cx0 < ts->scroll_x) ts->scroll_x = cx0;
        else if (cx1 > ts->scroll_x + g.body_r.w) ts->scroll_x = i32_max(0, cx1 - g.body_r.w);
        ts->scroll_x = i32_clamp(0, ts->scroll_x, g.max_scroll_x);
    }
}
static void note_tbl_after_mut(NoteApp *app, NoteTab *tab, NoteTableState *ts,
                               b32 clear_sort, b32 ensure_vis, f64 now_sec) {
    ts->layout_gen = 0;
    if (clear_sort) ts->sort_col = IDX_NONE;
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    app->fast_paint.valid = 0;
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
    if (ensure_vis) note_table_ensure_cell_visible(app, tab, ts);
}
static void note_tbl_begin_edit(NoteApp *app, NoteTab *tab, NoteTableState *ts,
                                i64 row, i32 col, Str replace_text, b32 use_replace) {
    ts->editing = 1;
    ts->edit_row = row;
    ts->edit_col = col;
    note_tbl_set_cursor(ts, row, col, 0);
    ts->selecting = 0;
    if (use_replace) {
        textbox_set(&ts->edit_box, replace_text);
    } else {
        ArenaTemp scratch = scratch_begin(0, 0);
        u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
        NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        u8 *tbuf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        i32 nc = note_tbl_read_parse(&tab->doc, row, note_tbl_delim(tab->lang), lbuf, cells, tbuf);
        Str val = (col >= 0 && col < nc) ? str_make(tbuf + cells[col].text_off, cells[col].text_len) : STR_EMPTY;
        textbox_set(&ts->edit_box, val);
        scratch_end(scratch);
    }
    app->caret_blink_epoch = app->last_time_sec;
    app->caret_visible = 1;
}
static b32 note_tbl_commit_edit(NoteApp *app, NoteTab *tab, NoteTableState *ts, f64 now_sec) {
    if (!ts || !ts->editing) return 0;
    Str val = textbox_str(&ts->edit_box);
    i64 erow = ts->edit_row;
    i32 ecol = ts->edit_col;
    ts->editing = 0;
    b32 changed = note_tbl_set_cell(&tab->doc, note_tbl_delim(tab->lang), erow, ecol, val, now_sec);
    if (changed) note_tbl_after_mut(app, tab, ts, 1, 0, now_sec);
    return changed;
}
static void note_tbl_autofit_col(const NoteDoc *doc, u8 delim, NoteTableState *ts,
                                 i32 col, i32 fpx, f32 dpi) {
    if (!doc || !ts || col < 0 || col >= ts->col_count || col >= NOTE_TBL_MAX_COLS) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    u8 *tbuf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    i32 pad_x = ui_sc(dpi, (f32)NTBL_CELL_PAD_X_DP, NTBL_CELL_PAD_MIN);
    i32 sort_w = ui_sc(dpi, (f32)NTBL_SORT_IND_W_DP, NTBL_SORT_IND_MIN);
    i32 min_w = ui_sc(dpi, (f32)NTBL_MIN_COL_W_DP, NTBL_MIN_COL_W_DP);
    i32 max_w = ui_sc(dpi, (f32)NTBL_MAX_COL_W_DP, NTBL_MAX_COL_W_DP);
    i32 best_w = min_w;
    i64 limit = i64_min(doc_total_lines(doc), (i64)NTBL_AUTO_FIT_SAMPLE);
    for (i64 r = 0; r < limit; ++r) {
        i32 nc = note_tbl_read_parse(doc, r, delim, lbuf, cells, tbuf);
        if (col < nc && cells[col].text_len > 0) {
            Str s = str_make(tbuf + cells[col].text_off, cells[col].text_len);
            b32 is_hdr = (r == 0 && ts->has_header) ? 1 : 0;
            i32 w = os_text_width(is_hdr ? OS_FONT_BOLD : OS_FONT_MONO, fpx, s) + pad_x * 2 + (is_hdr ? sort_w : 0);
            if (w > best_w) best_w = w;
        }
    }
    ts->col_widths[col] = i32_clamp(min_w, best_w, max_w);
    ts->col_manual[col] = 0;
    scratch_end(scratch);
}
static Str note_tbl_ellipsize(Arena *a, OS_FontStyle style, i32 fpx, Str s, i32 max_w) {
    return md_tbl_fit_cell(a, style, fpx, s, max_w);
}
static void note_tbl_shift_cols(NoteTableState *ts, i32 at_col, b32 is_ins) {
    if (at_col < 0 || at_col >= NOTE_TBL_MAX_COLS) return;
    if (is_ins) {
        for (i32 i = i32_min(ts->col_count, NOTE_TBL_MAX_COLS - 1); i > at_col; --i) {
            ts->col_widths[i] = ts->col_widths[i - 1];
            ts->col_manual[i] = ts->col_manual[i - 1];
        }
        ts->col_widths[at_col] = 0;
        ts->col_manual[at_col] = 0;
    } else {
        for (i32 i = at_col; i + 1 < NOTE_TBL_MAX_COLS; ++i) {
            ts->col_widths[i] = ts->col_widths[i + 1];
            ts->col_manual[i] = ts->col_manual[i + 1];
        }
        ts->col_widths[NOTE_TBL_MAX_COLS - 1] = 0;
        ts->col_manual[NOTE_TBL_MAX_COLS - 1] = 0;
    }
}

/* ---- Command Execution (Palette, Toolbar & CTX_TABLE) ---- */

b32 note_table_exec_cmd(NoteApp *app, u32 cmd_id, f64 now_sec) {
    if (!app) return 0;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || !syn_lang_is_table(tab->lang) || tab->doc.is_binary) {
        note_app_set_status(app, "Table commands require a CSV or TSV file");
        return 0;
    }
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 0;
    note_tbl_ensure_layout(app, tab, ts);

    i64 total_rows = i64_max(1, doc_total_lines(&tab->doc));
    i64 row = (ts->ctx_row >= 0) ? i64_clamp(0, ts->ctx_row, total_rows - 1) : ts->cur_row;
    i32 col = (ts->ctx_col >= 0) ? i32_clamp(0, ts->ctx_col, i32_max(0, ts->col_count - 1)) : ts->cur_col;
    ts->ctx_row = IDX_NONE;
    ts->ctx_col = IDX_NONE;
    if (ts->editing) ts->editing = 0;

    u8 delim = note_tbl_delim(tab->lang);
    b32 too_big = (tab->doc.total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) ? 1 : 0;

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
        if (too_big) {
            note_app_set_status(app, "Sort disabled for files larger than 16 MiB");
            return 1;
        }
        b32 desc = (cmd_id == CMD_TABLE_SORT_DESC) ? 1 : 0;
        b32 chg = note_tbl_sort_by_col(&tab->doc, delim, col, desc, ts->has_header, now_sec);
        ts->sort_col = col;
        ts->sort_desc = desc;
        if (chg) note_tbl_after_mut(app, tab, ts, 0, 0, now_sec);
        note_app_set_status_fmt(app, chg ? "Sorted column %d %s" : "Column %d already sorted%s",
                                col + 1, chg ? (desc ? "(descending)" : "(ascending)") : "");
        return 1;
    }
    if (cmd_id == CMD_TABLE_INSERT_ROW_ABOVE || cmd_id == CMD_TABLE_INSERT_ROW_BELOW) {
        i64 at_r = (cmd_id == CMD_TABLE_INSERT_ROW_ABOVE) ? row : (row + 1);
        if (note_tbl_insert_row(&tab->doc, delim, at_r, i32_max(1, ts->col_count), now_sec)) {
            ts->cur_row = at_r;
            ts->sel_anchor_row = at_r;
            note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
            note_app_set_status_fmt(app, "Inserted row at %lld", at_r + 1);
        }
        return 1;
    }
    if (cmd_id == CMD_TABLE_DELETE_ROW) {
        if (note_tbl_delete_row(&tab->doc, row, now_sec)) {
            ts->cur_row = i64_clamp(0, row, i64_max(0, doc_total_lines(&tab->doc) - 1));
            ts->sel_anchor_row = ts->cur_row;
            note_tbl_after_mut(app, tab, ts, 0, 1, now_sec);
            note_app_set_status_fmt(app, "Deleted row %lld", row + 1);
        }
        return 1;
    }
    if (cmd_id == CMD_TABLE_INSERT_COL_LEFT || cmd_id == CMD_TABLE_INSERT_COL_RIGHT || cmd_id == CMD_TABLE_DELETE_COL) {
        if (too_big) {
            note_app_set_status(app, "Column edit disabled for files larger than 16 MiB");
            return 1;
        }
        if (cmd_id == CMD_TABLE_DELETE_COL) {
            if (note_tbl_delete_col(&tab->doc, delim, col, now_sec)) {
                note_tbl_shift_cols(ts, col, 0);
                if (ts->cur_col > 0 && ts->cur_col >= ts->col_count - 1) ts->cur_col--;
                ts->sel_anchor_col = ts->cur_col;
                note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
                note_app_set_status_fmt(app, "Deleted column %d", col + 1);
            }
            return 1;
        }
        i32 at_c = (cmd_id == CMD_TABLE_INSERT_COL_LEFT) ? col : (col + 1);
        if (at_c >= NOTE_TBL_MAX_COLS) {
            note_app_set_status(app, "Maximum column limit reached");
            return 1;
        }
        if (note_tbl_insert_col(&tab->doc, delim, at_c, now_sec)) {
            note_tbl_shift_cols(ts, at_c, 1);
            ts->cur_col = at_c;
            ts->sel_anchor_col = at_c;
            note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
            note_app_set_status_fmt(app, "Inserted column %d", at_c + 1);
        }
        return 1;
    }
    return 0;
}

/* ---- Keyboard Handling ---- */

static void note_table_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                                   f64 now_sec, b32 *out_redraw) {
    if (!app || !tab || !inp) return;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return;
    note_tbl_ensure_layout(app, tab, ts);

    i64 total_rows = i64_max(1, doc_total_lines(&tab->doc));
    i32 max_col = i32_max(0, ts->col_count - 1);
    u8 delim = note_tbl_delim(tab->lang);

    if (ts->editing) {
        for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            u32 m = inp->keys[i].mods;
            b32 shift = (m & OS_MOD_SHIFT) != 0;
            if (k == OS_KEY_ESCAPE) {
                ts->editing = 0;
                textbox_clear(&ts->edit_box);
                *out_redraw = 1;
                return;
            }
            if ((k == OS_KEY_RETURN && (m & OS_MOD_ALT) == 0) ||
                (k == OS_KEY_TAB && (m & (OS_MOD_CTRL | OS_MOD_ALT)) == 0)) {
                (void)note_tbl_commit_edit(app, tab, ts, now_sec);
                if (k == OS_KEY_RETURN) {
                    i64 nr = i64_clamp(0, ts->cur_row + (shift ? -1 : 1), i64_max(1, doc_total_lines(&tab->doc)) - 1);
                    note_tbl_set_cursor(ts, nr, ts->cur_col, 0);
                } else {
                    note_tbl_set_cursor(ts, ts->cur_row, i32_clamp(0, ts->cur_col + (shift ? -1 : 1), max_col), 0);
                }
                note_table_ensure_cell_visible(app, tab, ts);
                *out_redraw = 1;
                return;
            }
        }
        (void)textbox_handle_input(&ts->edit_box, inp, &app->frame, 0);
        if (inp->key_count > 0 || inp->text_len > 0) {
            app->caret_blink_epoch = now_sec;
            app->caret_visible = 1;
            *out_redraw = 1;
        }
        return;
    }

    if (inp->text_len > 0 && (inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0) {
        u8 *clean = arena_push_raw(&app->frame, u8, (usize)inp->text_len + 1);
        isize clen = 0;
        for (isize i = 0; i < inp->text_len; ++i) {
            u8 b = inp->text_utf8[i];
            if (b >= NE_ASCII_CTRL_MAX && b != NE_ASCII_DEL) clean[clen++] = b;
        }
        if (clen > 0) {
            note_tbl_begin_edit(app, tab, ts, ts->cur_row, ts->cur_col, str_make(clean, clen), 1);
            note_table_ensure_cell_visible(app, tab, ts);
            *out_redraw = 1;
            return;
        }
    }

    NoteTblGeom g = note_tbl_calc_geom(app, tab, ts, app->anchors.editor_rect);
    i64 page_step = (i64)i32_max(NTBL_MIN_PAGE_ROWS, g.vis_body_rows - 1);
    b32 moved = 0;
    b32 edited = 0;
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        b32 alt = (m & OS_MOD_ALT) != 0;

        if ((k == OS_KEY_LEFT || k == OS_KEY_RIGHT || k == OS_KEY_UP || k == OS_KEY_DOWN) && !alt) {
            i64 nr = ts->cur_row + (k == OS_KEY_DOWN ? 1 : (k == OS_KEY_UP ? -1 : 0));
            i32 nc = ts->cur_col + (k == OS_KEY_RIGHT ? 1 : (k == OS_KEY_LEFT ? -1 : 0));
            note_tbl_set_cursor(ts, i64_clamp(0, nr, total_rows - 1), i32_clamp(0, nc, max_col), shift);
            moved = 1;
        } else if (k == OS_KEY_TAB && !ctrl && !alt) {
            note_tbl_set_cursor(ts, ts->cur_row, i32_clamp(0, ts->cur_col + (shift ? -1 : 1), max_col), 0);
            moved = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            b32 is_end = (k == OS_KEY_END) ? 1 : 0;
            note_tbl_set_cursor(ts, ctrl ? (is_end ? (total_rows - 1) : 0) : ts->cur_row, is_end ? max_col : 0, shift);
            moved = 1;
        } else if (k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) {
            i64 nr = i64_clamp(0, ts->cur_row + (k == OS_KEY_PAGE_DOWN ? page_step : -page_step), total_rows - 1);
            note_tbl_set_cursor(ts, nr, ts->cur_col, shift);
            moved = 1;
        } else if ((k == OS_KEY_RETURN || k == OS_KEY_F2) && !ctrl && !alt) {
            note_tbl_begin_edit(app, tab, ts, ts->cur_row, ts->cur_col, STR_EMPTY, 0);
            moved = 1;
            break;
        } else if (k == OS_KEY_DELETE || k == OS_KEY_BACKSPACE) {
            note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
            if (note_tbl_clear_range(&tab->doc, delim, r0, c0, r1, c1, now_sec)) edited = 1;
        } else if (ctrl && k == OS_KEY_A) {
            ts->sel_anchor_row = 0;
            ts->sel_anchor_col = 0;
            ts->cur_row = total_rows - 1;
            ts->cur_col = max_col;
            moved = 1;
        } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X)) {
            note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
            os_clipboard_set(note_tbl_copy_range(&app->frame, &tab->doc, delim, r0, c0, r1, c1));
            if (k == OS_KEY_X && note_tbl_clear_range(&tab->doc, delim, r0, c0, r1, c1, now_sec)) edited = 1;
            moved = 1;
        } else if (ctrl && k == OS_KEY_V) {
            note_tbl_sel_bounds(ts, total_rows, &r0, &c0, 0, 0);
            Str clip = os_clipboard_get(&app->frame);
            if (clip.len > 0 && note_tbl_paste_range(&tab->doc, delim, r0, c0, clip, now_sec)) edited = 1;
        } else if (k == OS_KEY_ESCAPE) {
            note_tbl_set_cursor(ts, ts->cur_row, ts->cur_col, 0);
            moved = 1;
        }
    }

    if (edited || moved) {
        ts->ctx_row = IDX_NONE;
        ts->ctx_col = IDX_NONE;
        if (edited) note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
        else {
            note_tbl_sync_doc_cursor(tab, ts->cur_row);
            note_table_ensure_cell_visible(app, tab, ts);
        }
        *out_redraw = 1;
    }
}

/* ---- Scrollbar & Cell Drawing Helpers ---- */

static void note_tbl_draw_sbar(NoteUi *ui, Rect sr, b32 horiz, i32 corner_h,
                               f64 vis_ratio, f64 cur_frac, b32 enabled,
                               b32 *dragging, i32 *grab_off, b32 *out_dragged, f64 *out_frac) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    *out_dragged = 0;
    b32 hot = note_vscrollbar_begin(c, inp, ui->f.allow_input, sr);
    draw_rect_fill(c, sr, ui->th->scroll_track);
    Rect trk = horiz ? sr : rect_make(sr.x, sr.y, sr.w, i32_max(0, sr.h - corner_h));
    b32 hot_trk = hot && ui_region_contains(trk, inp->mouse_x, inp->mouse_y);
    i32 trk_len = horiz ? trk.w : trk.h;
    if (!enabled || trk_len <= NE_VBAR_MIN_H) {
        *dragging = 0;
        note_vscrollbar_end(c);
        return;
    }
    i32 thumb_min = i32_min(trk_len, ui_sc(z, (f32)NE_VBAR_THUMB_MIN, UI_SCROLL_THUMB_MIN));
    i32 inset = ui_sc(z, (f32)NE_VBAR_INSET, 1);
    i32 thumb_len = i32_clamp(thumb_min, (i32)((f64)trk_len * vis_ratio + 0.5), trk_len);
    i32 travel = i32_max(1, trk_len - thumb_len);
    i32 trk_pos = horiz ? trk.x : trk.y;
    i32 thumb_pos = trk_pos + (i32)(f64_clamp(0.0, cur_frac, 1.0) * (f64)travel + 0.5);
    f64 drag_f = 0.0;
    if (editor_sbar_drag_1d(ui, hot_trk, trk_pos, trk_len, thumb_len, &thumb_pos,
                            dragging, grab_off, horiz ? inp->mouse_x : inp->mouse_y, &drag_f)) {
        *out_dragged = 1;
        *out_frac = drag_f;
    }
    Rect th_r = horiz ? rect_make(thumb_pos, trk.y + inset, thumb_len, i32_max(2, trk.h - inset * 2))
                      : rect_make(trk.x + inset, thumb_pos, i32_max(2, trk.w - inset * 2), thumb_len);
    draw_rect_fill(c, th_r, editor_sbar_thumb_color(ui->th, *dragging, hot_trk));
    note_vscrollbar_end(c);
}
static void note_tbl_draw_sort_arrow(SwCanvas *c, i32 cx, i32 cy, b32 desc, Color col) {
    md_tbl_draw_sort_tri(c, cx, cy, desc, col);
}
static isize note_tbl_edit_pos_from_x(const TextBox *tb, i32 fpx, i32 rel_x) {
    if (rel_x <= 0 || tb->len <= 0) return 0;
    isize pos = 0;
    i32 prev_w = 0;
    while (pos < tb->len) {
        isize nxt = textbox_step_right(tb, pos);
        i32 cw = os_text_width(OS_FONT_MONO, fpx, str_make(tb->buf, nxt));
        if (rel_x < (prev_w + cw) / 2) return pos;
        prev_w = cw;
        pos = nxt;
    }
    return tb->len;
}
static void note_tbl_draw_cell_editor(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                      const OS_Input *inp, TextBox *tb, Rect cr, i32 fpx, f32 dpi) {
    draw_rect_fill(c, cr, th->input_bg);
    draw_rect_outline(c, cr, th->accent_bg, NTBL_BORDER_SEL_W);
    i32 pad_x = ui_sc(dpi, (f32)NTBL_EDIT_PAD_X_DP, NTBL_EDIT_PAD_MIN);
    i32 caret_w = ui_sc(dpi, (f32)NE_CARET_W_MIN, NE_CARET_W_MIN);
    Rect inner = rect_pad_xy(cr, pad_x, NTBL_BORDER_SEL_W);
    if (inner.w <= 2 || inner.h <= 2) return;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, fpx);
    i32 ty = inner.y + (inner.h - fm.line_height) / 2;
    i32 cur_x = os_text_width(OS_FONT_MONO, fpx, str_make(tb->buf, tb->cursor));
    if (cur_x - tb->scroll_x > inner.w - caret_w) tb->scroll_x = i32_max(0, cur_x - (inner.w - caret_w));
    else if (cur_x < tb->scroll_x) tb->scroll_x = cur_x;
    i32 tx = inner.x - tb->scroll_x;
    canvas_push_clip(c, inner);
    isize slo = 0, shi = 0;
    if (textbox_sel_range(tb, &slo, &shi)) {
        i32 sx0 = tx + os_text_width(OS_FONT_MONO, fpx, str_make(tb->buf, slo));
        i32 sx1 = tx + os_text_width(OS_FONT_MONO, fpx, str_make(tb->buf, shi));
        draw_rect_fill(c, rect_make(sx0, inner.y, i32_max(2, sx1 - sx0), inner.h), th->sel_bg);
    }
    if (tb->len > 0) draw_text(c, OS_FONT_MONO, fpx, tx, ty, textbox_str(tb), th->text);
    if (app->focus == FOCUS_EDITOR && app->popover == POP_NONE && inp->focused) {
        note_ime_draw_and_spot(app, c, th, inp, OS_FONT_MONO, fpx, tx + cur_x, inner.y, inner.h, inner, caret_w, th->input_bg);
    }
    canvas_pop_clip(c);
}

/* ---- Hit-Testing & Mouse Interactions ---- */

static i32 note_tbl_hit_col(const NoteTableState *ts, const NoteTblGeom *g, i32 mx) {
    i32 rel_x = mx - g->body_r.x + ts->scroll_x;
    if (rel_x < 0) return IDX_NONE;
    i32 acc = 0;
    for (i32 c = 0; c < ts->col_count && c < NOTE_TBL_MAX_COLS; ++c) {
        if (rel_x >= acc && rel_x < acc + ts->col_widths[c]) return c;
        acc += ts->col_widths[c];
    }
    return IDX_NONE;
}
static i32 note_tbl_hit_divider(const NoteTableState *ts, const NoteTblGeom *g, i32 mx, f32 dpi) {
    i32 hit = ui_sc(dpi, (f32)NTBL_RESIZE_HIT_PX, NTBL_RESIZE_HIT_PX);
    i32 acc = g->hdr_r.x - ts->scroll_x;
    for (i32 c = 0; c < ts->col_count && c < NOTE_TBL_MAX_COLS; ++c) {
        acc += ts->col_widths[c];
        if (i32_abs(mx - acc) <= hit) return c;
    }
    return IDX_NONE;
}
static b32 note_tbl_is_dblclk(const NoteTableState *ts, i64 row, i32 col, f64 now_sec) {
    f64 dt = now_sec - ts->last_click_t;
    return (ts->last_click_row == row && ts->last_click_col == col && dt >= 0.0 && dt <= NE_DBLCLK_SEC) ? 1 : 0;
}
static void note_tbl_open_ctx(NoteUi *ui, NoteTab *tab, NoteTableState *ts, i64 row, i32 col) {
    if (ts->editing) (void)note_tbl_commit_edit(ui->app, tab, ts, ui->now_sec);
    ts->ctx_row = row;
    ts->ctx_col = col;
    ui->app->focus = FOCUS_EDITOR;
    note_app_open_context_menu(ui->app, CTX_TABLE, ui->f.inp->mouse_x, ui->f.inp->mouse_y, ui->app->active_tab);
    *ui->f.needs_redraw = 1;
}
static void note_tbl_handle_wheel(NoteApp *app, NoteTableState *ts, const NoteTblGeom *g,
                                  const OS_Input *inp, f32 dpi) {
    b32 shift = (inp->mods & OS_MOD_SHIFT) != 0;
    b32 ctrl = (inp->mods & OS_MOD_CTRL) != 0;
    if (ctrl && f32_abs(inp->scroll_y) > OS_SCROLL_EPS) {
        note_app_set_editor_font_size(app, app->editor_font_size + (inp->scroll_y < 0.0f ? 1 : -1));
    } else if (shift || f32_abs(inp->scroll_x) > OS_SCROLL_EPS) {
        f32 dx = (f32_abs(inp->scroll_x) > OS_SCROLL_EPS) ? inp->scroll_x : inp->scroll_y;
        i32 hstep = ui_sc(dpi, (f32)NE_HSCROLL_STEP_PX, NTBL_HSCROLL_STEP_MIN);
        ts->scroll_x = i32_clamp(0, ts->scroll_x + (i32)(dx * (f32)hstep * note_effective_scroll_speed(app)), g->max_scroll_x);
    } else {
        f32 step = inp->scroll_is_smooth ? (NE_SCROLL_SMOOTH_STEP * dpi) : (f32)(g->row_h * NTBL_WHEEL_ROWS);
        ts->scroll_rem_px += inp->scroll_y * step * note_effective_scroll_speed(app);
        i64 drows = (i64)(ts->scroll_rem_px / (f32)g->row_h);
        if (drows != 0) {
            i64 prev = ts->scroll_row;
            ts->scroll_row = i64_clamp(0, ts->scroll_row + drows, g->max_scroll_row);
            ts->scroll_rem_px -= (f32)drows * (f32)g->row_h;
            if (ts->scroll_row == prev) ts->scroll_rem_px = 0.0f;
        }
        if ((ts->scroll_row <= 0 && ts->scroll_rem_px < 0.0f) ||
            (ts->scroll_row >= g->max_scroll_row && ts->scroll_rem_px > 0.0f)) {
            ts->scroll_rem_px = 0.0f;
        }
    }
}

static void note_tbl_handle_mouse(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                  const NoteTblGeom *g, b32 hot, i32 *out_hover_div) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 dpi = editor_dpi(app);
    i32 mx = inp->mouse_x;
    i32 my = inp->mouse_y;
    i32 hover_div = IDX_NONE;
    i64 first_data = ts->has_header ? 1 : 0;

    if (ts->resize_col >= 0 && ts->resize_col < ts->col_count) {
        if (inp->btn_down[OS_MBTN_LEFT]) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
            i32 min_w = ui_sc(dpi, (f32)NTBL_MIN_COL_W_DP, NTBL_MIN_COL_W_DP);
            i32 max_w = ui_sc(dpi, (f32)NTBL_MAX_COL_W_DP, NTBL_MAX_COL_W_DP);
            ts->col_widths[ts->resize_col] = i32_clamp(min_w, ts->resize_start_w + (mx - ts->resize_start_x), max_w);
            ts->col_manual[ts->resize_col] = 1;
            *ui->f.needs_redraw = 1;
            if (out_hover_div) *out_hover_div = ts->resize_col;
            return;
        }
        ts->resize_col = IDX_NONE;
    }

    if (hot && (f32_abs(inp->scroll_y) > OS_SCROLL_EPS || f32_abs(inp->scroll_x) > OS_SCROLL_EPS)) {
        note_tbl_handle_wheel(app, ts, g, inp, dpi);
        *ui->f.needs_redraw = 1;
    }

    if (hot && ui_region_contains(g->corner_r, mx, my)) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
            app->focus = FOCUS_EDITOR;
            ts->sel_anchor_row = 0;
            ts->sel_anchor_col = 0;
            ts->cur_row = g->total_rows - 1;
            ts->cur_col = i32_max(0, ts->col_count - 1);
            *ui->f.needs_redraw = 1;
        }
    } else if (hot && ui_region_contains(g->hdr_r, mx, my)) {
        i32 div_c = note_tbl_hit_divider(ts, g, mx, dpi);
        if (div_c >= 0) {
            hover_div = div_c;
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (note_tbl_is_dblclk(ts, NTBL_DBLCLK_DIV_ROW, div_c, ui->now_sec)) {
                    note_tbl_autofit_col(&tab->doc, note_tbl_delim(tab->lang), ts, div_c, g->fpx, dpi);
                    ts->last_click_row = IDX_NONE;
                } else {
                    ts->resize_col = div_c;
                    ts->resize_start_x = mx;
                    ts->resize_start_w = ts->col_widths[div_c];
                    ts->last_click_row = NTBL_DBLCLK_DIV_ROW;
                    ts->last_click_col = div_c;
                    ts->last_click_t = ui->now_sec;
                }
                *ui->f.needs_redraw = 1;
            }
        } else {
            i32 hc = note_tbl_hit_col(ts, g, mx);
            if (hc >= 0) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (inp->btn_pressed[OS_MBTN_LEFT]) {
                    if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
                    app->focus = FOCUS_EDITOR;
                    b32 desc = (ts->sort_col == hc) ? !ts->sort_desc : 0;
                    ts->cur_col = hc;
                    ts->sel_anchor_col = hc;
                    ts->ctx_row = 0;
                    ts->ctx_col = hc;
                    (void)note_table_exec_cmd(app, desc ? CMD_TABLE_SORT_DESC : CMD_TABLE_SORT_ASC, ui->now_sec);
                    *ui->f.needs_redraw = 1;
                } else if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                    note_tbl_open_ctx(ui, tab, ts, 0, hc);
                }
            }
        }
    } else if (hot && ui_region_contains(g->gutter_r, mx, my)) {
        i64 hr = first_data + ts->scroll_row + (i64)((my - g->body_r.y) / g->row_h);
        if (hr >= first_data && hr < g->total_rows) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
                app->focus = FOCUS_EDITOR;
                ts->cur_row = hr;
                ts->sel_anchor_row = hr;
                ts->sel_anchor_col = 0;
                ts->cur_col = i32_max(0, ts->col_count - 1);
                *ui->f.needs_redraw = 1;
            } else if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                note_tbl_open_ctx(ui, tab, ts, hr, ts->cur_col);
            }
        }
    } else if (hot && ui_region_contains(g->body_r, mx, my)) {
        i64 hr = first_data + ts->scroll_row + (i64)((my - g->body_r.y) / g->row_h);
        i32 hc = note_tbl_hit_col(ts, g, mx);
        b32 ok = (hr >= first_data && hr < g->total_rows && hc >= 0 && hc < ts->col_count);
        if (ok && ts->editing && hr == ts->edit_row && hc == ts->edit_col && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
        if (ok && inp->btn_pressed[OS_MBTN_LEFT]) {
            if (inp->ime_active) os_window_ime_commit();
            note_app_close_popover(app, 1);
            app->focus = FOCUS_EDITOR;
            if (ts->editing && hr == ts->edit_row && hc == ts->edit_col) {
                i32 cell_x = g->body_r.x - ts->scroll_x + note_tbl_col_x(ts, hc);
                i32 pad_x = ui_sc(dpi, (f32)NTBL_EDIT_PAD_X_DP, NTBL_EDIT_PAD_MIN);
                isize pos = note_tbl_edit_pos_from_x(&ts->edit_box, g->fpx,
                                                     mx - (cell_x + pad_x) + ts->edit_box.scroll_x);
                textbox_move_cursor(&ts->edit_box, pos, (inp->mods & OS_MOD_SHIFT) != 0);
                app->caret_blink_epoch = ui->now_sec;
                app->caret_visible = 1;
            } else {
                if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
                if (note_tbl_is_dblclk(ts, hr, hc, ui->now_sec)) {
                    note_tbl_begin_edit(app, tab, ts, hr, hc, STR_EMPTY, 0);
                    ts->last_click_row = IDX_NONE;
                } else {
                    note_tbl_set_cursor(ts, hr, hc, (inp->mods & OS_MOD_SHIFT) != 0);
                    ts->selecting = 1;
                    ts->last_click_row = hr;
                    ts->last_click_col = hc;
                    ts->last_click_t = ui->now_sec;
                    ts->ctx_row = IDX_NONE;
                    ts->ctx_col = IDX_NONE;
                    note_tbl_sync_doc_cursor(tab, hr);
                }
            }
            *ui->f.needs_redraw = 1;
        } else if (ok && inp->btn_pressed[OS_MBTN_RIGHT]) {
            i64 r0 = 0, r1 = 0;
            i32 c0 = 0, c1 = 0;
            note_tbl_sel_bounds(ts, g->total_rows, &r0, &c0, &r1, &c1);
            if (hr < r0 || hr > r1 || hc < c0 || hc > c1) note_tbl_set_cursor(ts, hr, hc, 0);
            note_tbl_open_ctx(ui, tab, ts, hr, hc);
        }
    }
    if (ts->selecting) {
        if (!inp->btn_down[OS_MBTN_LEFT]) {
            ts->selecting = 0;
        } else if (g->data_rows > 0) {
            i32 cy = i32_clamp(g->body_r.y, my, g->body_r.y + i32_max(0, g->body_r.h - 1));
            i32 cx = i32_clamp(g->body_r.x, mx, g->body_r.x + i32_max(0, g->body_r.w - 1));
            i64 dr = i64_clamp(first_data, first_data + ts->scroll_row + (i64)((cy - g->body_r.y) / g->row_h), g->total_rows - 1);
            i32 dc = note_tbl_hit_col(ts, g, cx);
            if (dc < 0) dc = (cx <= g->body_r.x) ? 0 : i32_max(0, ts->col_count - 1);
            if (dr != ts->cur_row || dc != ts->cur_col) {
                ts->cur_row = dr;
                ts->cur_col = dc;
                *ui->f.needs_redraw = 1;
            }
        }
    }
    if (out_hover_div) *out_hover_div = hover_div;
}

static void note_table_draw_viewport(NoteUi *ui, NoteTab *tab, Rect ed_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 dpi = editor_dpi(app);
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return;
    note_tbl_ensure_layout(app, tab, ts);
    NoteTblGeom g = note_tbl_calc_geom(app, tab, ts, ed_r);
    ts->scroll_row = i64_clamp(0, ts->scroll_row, g.max_scroll_row);
    ts->scroll_x = i32_clamp(0, ts->scroll_x, g.max_scroll_x);

    b32 vdrag = 0;
    f64 vfrac = 0.0;
    note_tbl_draw_sbar(ui, g.vbar_r, 0, g.show_hbar ? g.sb_w : 0,
                       (f64)g.vis_body_rows / (f64)i64_max(1, g.data_rows),
                       g.max_scroll_row > 0 ? ((f64)ts->scroll_row / (f64)g.max_scroll_row) : 0.0,
                       g.max_scroll_row > 0, &ts->dragging_vbar, &ts->vbar_grab_y, &vdrag, &vfrac);
    if (vdrag) {
        ts->scroll_row = i64_clamp(0, (i64)(vfrac * (f64)g.max_scroll_row + 0.5), g.max_scroll_row);
        ts->scroll_rem_px = 0.0f;
    }
    if (g.show_hbar) {
        b32 hdrag = 0;
        f64 hfrac = 0.0;
        i32 eff_tot = i32_max(g.total_cols_w, ts->scroll_x + g.body_r.w);
        note_tbl_draw_sbar(ui, g.hbar_r, 1, 0,
                           (f64)i32_max(1, g.body_r.w) / (f64)i32_max(1, eff_tot),
                           g.max_scroll_x > 0 ? ((f64)ts->scroll_x / (f64)g.max_scroll_x) : 0.0,
                           g.max_scroll_x > 0, &ts->dragging_hbar, &ts->hbar_grab_x, &hdrag, &hfrac);
        if (hdrag) ts->scroll_x = i32_clamp(0, (i32)(hfrac * (f64)g.max_scroll_x + 0.5), g.max_scroll_x);
    } else {
        ts->dragging_hbar = 0;
    }

    b32 hot = note_editor_canvas_begin(c, ui->f.inp, ui->f.allow_input, g.grid_r);
    i32 hover_div = IDX_NONE;
    note_tbl_handle_mouse(ui, tab, ts, &g, hot, &hover_div);
    note_tbl_ensure_layout(app, tab, ts);
    g = note_tbl_calc_geom(app, tab, ts, ed_r);
    ts->scroll_row = i64_clamp(0, ts->scroll_row, g.max_scroll_row);
    ts->scroll_x = i32_clamp(0, ts->scroll_x, g.max_scroll_x);
    draw_rect_fill(c, g.grid_r, th->bg);

    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, g.total_rows, &r0, &c0, &r1, &c1);
    Color zebra_col = rgba(th->text.r, th->text.g, th->text.b, NTBL_ZEBRA_ALPHA);
    Color sel_col = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_SEL_ALPHA);
    Color hdr_hl_col = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_HDR_HL_ALPHA);
    Color gut_sel_col = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_GUT_SEL_ALPHA);
    u8 delim = note_tbl_delim(tab->lang);
    u8 *lbuf = arena_push_raw(&app->frame, u8, NOTE_LINE_READ_CAP);
    NoteTblCell *cells = arena_push_raw(&app->frame, NoteTblCell, NOTE_TBL_MAX_COLS);
    u8 *tbuf = arena_push_raw(&app->frame, u8, NOTE_TBL_CELL_TEXT_CAP);
    OS_FontMetrics fm_bold = os_font_metrics(OS_FONT_BOLD, g.fpx);
    OS_FontMetrics fm_mono = os_font_metrics(OS_FONT_MONO, g.fpx);
    i32 sort_w = ui_sc(dpi, (f32)NTBL_SORT_IND_W_DP, NTBL_SORT_IND_MIN);
    i32 gpad = ui_sc(dpi, (f32)NTBL_GUTTER_PAD_X_DP, NTBL_GUTTER_PAD_MIN);

    draw_rect_fill(c, g.corner_r, th->bar_bg);
    canvas_push_clip(c, g.corner_r);
    draw_text(c, OS_FONT_BOLD, g.fpx, g.corner_r.x + (g.corner_r.w - os_text_width(OS_FONT_BOLD, g.fpx, STR("#"))) / 2,
              g.corner_r.y + (g.corner_r.h - fm_bold.line_height) / 2, STR("#"), th->gutter_fg);
    canvas_pop_clip(c);
    draw_rect_fill(c, rect_get_right(g.corner_r, 1), th->gutter_border);
    draw_rect_fill(c, rect_get_bottom(g.corner_r, 1), th->gutter_border);

    Str find_q = app->find_open ? textbox_str(&app->find_box) : STR_EMPTY;
    OvlHoverTip ovl_tip = {0};
    i32 band_w = i32_min(g.body_r.w, i32_max(0, g.total_cols_w - ts->scroll_x));

    draw_rect_fill(c, g.hdr_r, th->bar_bg);
    Str hdr_line = STR_EMPTY;
    i32 hdr_ncells = ts->has_header ? md_hl_csv_read_parse(&tab->doc, 0, delim, lbuf, cells, tbuf, &hdr_line) : 0;
    canvas_push_clip(c, g.hdr_r);
    if (ts->has_header && band_w > 0) {
        md_hl_csv_row_tint(app, c, th, 0, rect_make(g.hdr_r.x, g.hdr_r.y, band_w, g.hdr_r.h), dpi);
    }
    i32 hx = g.hdr_r.x - ts->scroll_x;
    for (i32 col = 0; col < ts->col_count && col < NOTE_TBL_MAX_COLS; ++col) {
        i32 col_w = ts->col_widths[col];
        Rect hr = rect_make(hx, g.hdr_r.y, col_w, g.hdr_r.h);
        hx += col_w;
        if (hr.x + hr.w <= g.hdr_r.x) continue;
        if (hr.x >= g.hdr_r.x + g.hdr_r.w) break;
        b32 col_sel = (col >= c0 && col <= c1) ? 1 : 0;
        if (ts->has_header && r0 == 0 && col_sel) draw_rect_fill(c, hr, sel_col);
        else if (col_sel || col == ts->sort_col) draw_rect_fill(c, hr, hdr_hl_col);
        if (ts->has_header && ts->editing && ts->edit_row == 0 && ts->edit_col == col) {
            note_tbl_draw_cell_editor(app, c, th, ui->f.inp, &ts->edit_box, hr, g.fpx, dpi);
        } else {
            char alpha_buf[NOTE_TBL_ALPHA_BUF_CAP];
            Str lbl = (ts->has_header && col < hdr_ncells)
                          ? str_make(tbuf + cells[col].text_off, cells[col].text_len)
                          : note_tbl_col_alpha_label(col, alpha_buf, (isize)sizeof(alpha_buf));
            Str fit = note_tbl_ellipsize(&app->frame, OS_FONT_BOLD, g.fpx, lbl,
                                         i32_max(0, hr.w - g.cell_pad_x * 2 - (col == ts->sort_col ? sort_w : 0)));
            if (ts->has_header) {
                md_hl_csv_cell_hl(app, c, th, 0, hdr_line, cells, hdr_ncells, ts->col_count, col,
                                  lbl, fit, OS_FONT_BOLD, g.fpx, hr.x + g.cell_pad_x, hr, g.hdr_r,
                                  find_q, ts->cur_row == 0 && ts->cur_col == col);
            }
            if (fit.len > 0) {
                canvas_push_clip(c, hr);
                draw_text(c, OS_FONT_BOLD, g.fpx, hr.x + g.cell_pad_x,
                          hr.y + (hr.h - fm_bold.line_height) / 2, fit, th->text);
                canvas_pop_clip(c);
            }
            if (col == ts->sort_col && hr.w > sort_w + g.cell_pad_x) {
                note_tbl_draw_sort_arrow(c, hr.x + hr.w - sort_w / 2 - g.cell_pad_x / 2,
                                         hr.y + hr.h / 2, ts->sort_desc, th->accent_bg);
            }
            if (ts->has_header && ts->cur_row == 0 && ts->cur_col == col) {
                draw_rect_outline(c, hr, th->accent_bg, NTBL_BORDER_SEL_W);
            }
        }
        draw_rect_fill(c, rect_make(hr.x + hr.w - 1, hr.y, (col == hover_div) ? 2 : 1, hr.h),
                       (col == hover_div) ? th->accent_bg : th->bar_border);
    }
    if (ts->has_header) md_hl_csv_row_badges(ui, 0, g.hdr_r.y, g.hdr_r.h, g.hdr_r, g.fpx, dpi, hot, &ovl_tip);
    draw_rect_fill(c, rect_get_bottom(g.hdr_r, 1), th->gutter_border);
    canvas_pop_clip(c);

    draw_rect_fill(c, g.gutter_r, th->gutter_bg);
    draw_rect_fill(c, rect_get_right(g.gutter_r, 1), th->gutter_border);
    i64 first_doc = (ts->has_header ? 1 : 0) + ts->scroll_row;
    i64 last_drawn = first_doc;
    for (i64 vi = 0; vi <= (i64)g.vis_body_rows && first_doc + vi < g.total_rows; ++vi) {
        i64 row_idx = first_doc + vi;
        i32 ry = g.body_r.y + (i32)vi * g.row_h;
        if (ry >= g.body_r.y + g.body_r.h) break;
        last_drawn = row_idx;
        Rect gr = rect_make(g.gutter_r.x, ry, g.gutter_r.w, g.row_h);
        canvas_push_clip(c, g.gutter_r);
        if (row_idx >= r0 && row_idx <= r1) draw_rect_fill(c, gr, gut_sel_col);
        Str num_s = str_fmt(&app->frame, "%lld", row_idx + 1);
        draw_text(c, OS_FONT_MONO, g.fpx, gr.x + gr.w - gpad - os_text_width(OS_FONT_MONO, g.fpx, num_s),
                  gr.y + (gr.h - fm_mono.line_height) / 2, num_s,
                  (row_idx == ts->cur_row) ? th->gutter_cur_fg : th->gutter_fg);
        draw_rect_fill(c, rect_get_bottom(gr, 1), th->bar_border);
        draw_rect_fill(c, rect_get_right(gr, 1), th->gutter_border);
        canvas_pop_clip(c);

        Str row_line = STR_EMPTY;
        i32 nc = md_hl_csv_read_parse(&tab->doc, row_idx, delim, lbuf, cells, tbuf, &row_line);
        canvas_push_clip(c, g.body_r);
        if (((ts->scroll_row + vi) & 1) != 0 && band_w > 0) {
            draw_rect_fill(c, rect_make(g.body_r.x, ry, band_w, g.row_h), zebra_col);
        }
        if (band_w > 0) md_hl_csv_row_tint(app, c, th, row_idx, rect_make(g.body_r.x, ry, band_w, g.row_h), dpi);
        i32 cx = g.body_r.x - ts->scroll_x;
        for (i32 col = 0; col < ts->col_count && col < NOTE_TBL_MAX_COLS; ++col) {
            i32 col_w = ts->col_widths[col];
            Rect cr = rect_make(cx, ry, col_w, g.row_h);
            cx += col_w;
            if (cr.x + cr.w <= g.body_r.x) continue;
            if (cr.x >= g.body_r.x + g.body_r.w) break;
            if (row_idx >= r0 && row_idx <= r1 && col >= c0 && col <= c1) draw_rect_fill(c, cr, sel_col);
            draw_rect_fill(c, rect_get_bottom(cr, 1), th->bar_border);
            draw_rect_fill(c, rect_get_right(cr, 1), th->bar_border);
            if (ts->editing && ts->edit_row == row_idx && ts->edit_col == col) {
                note_tbl_draw_cell_editor(app, c, th, ui->f.inp, &ts->edit_box, cr, g.fpx, dpi);
            } else {
                Str cs = (col < nc && cells[col].text_len > 0)
                             ? str_make(tbuf + cells[col].text_off, cells[col].text_len) : STR_EMPTY;
                b32 is_num = (cs.len > 0) && note_tbl_str_is_numeric(cs, 0);
                Str fit = (cs.len > 0) ? note_tbl_ellipsize(&app->frame, OS_FONT_MONO, g.fpx, cs,
                                                            i32_max(0, cr.w - g.cell_pad_x * 2)) : STR_EMPTY;
                i32 tx = (fit.len > 0 && is_num) ? (cr.x + cr.w - g.cell_pad_x - os_text_width(OS_FONT_MONO, g.fpx, fit))
                                                 : (cr.x + g.cell_pad_x);
                md_hl_csv_cell_hl(app, c, th, row_idx, row_line, cells, nc, ts->col_count, col, cs, fit,
                                  OS_FONT_MONO, g.fpx, tx, cr, g.body_r, find_q,
                                  row_idx == ts->cur_row && col == ts->cur_col);
                if (fit.len > 0) {
                    canvas_push_clip(c, cr);
                    draw_text(c, OS_FONT_MONO, g.fpx, tx, cr.y + (cr.h - fm_mono.line_height) / 2, fit, th->text);
                    canvas_pop_clip(c);
                }
                if (row_idx == ts->cur_row && col == ts->cur_col) draw_rect_outline(c, cr, th->accent_bg, NTBL_BORDER_SEL_W);
            }
        }
        md_hl_csv_row_badges(ui, row_idx, ry, g.row_h, g.body_r, g.fpx, dpi, hot, &ovl_tip);
        canvas_pop_clip(c);
    }
    if (ovl_tip.active) ovl_draw_hover_card(ui, g.grid_r, &ovl_tip, g.fpx, dpi);
    app->last_vis_start_line = first_doc;
    app->last_vis_end_line = last_drawn;
    app->fast_paint.valid = 0;
    note_editor_canvas_end(c);
}
