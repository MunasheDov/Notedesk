#pragma once

/*
 * app/note_table_ux.h — Standard Spreadsheet Interactions: Ghost '+' Row, '+' Column Header,
 * Fill Handle Auto-Fill, Row/Col Drag Selection, Edge Auto-Scroll & Keyboard Parity (Pure C11).
 * Included by app/note_table_view.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NTBL_UX_ADD_COL_W_DP = 28, NTBL_UX_ADD_COL_MIN_W = 24, NTBL_UX_FILL_SZ_DP = 7, NTBL_UX_FILL_MIN_SZ = 6,
    NTBL_UX_FILL_HIT_PAD = 4, NTBL_UX_FILL_TINT_ALPHA = 34, NTBL_UX_ADD_HOVER_ALPHA = 22, NTBL_UX_DASH_LEN = 4,
    NTBL_UX_DASH_STEP = 8, NTBL_UX_HSCROLL_EDGE = 28, NTBL_UX_FILTER_W_DP = 118, NTBL_UX_FILTER_MIN_W = 72,
    NTBL_UX_VIS_INIT_CAP = 64, NTBL_UX_REF_BUF_CAP = 32,
};

static inline b32 note_tbl_can_edit(const NoteTab *tab) {
    return (tab && !note_tbl_is_log(tab) && !tab->is_diff && !tab->doc.is_binary) ? 1 : 0;
}

/* ---- Append Row & Append Column Helpers ---- */

static b32 note_tbl_ux_append_row(NoteApp *app, NoteTab *tab, NoteTableState *ts,
                                  i32 target_col, b32 start_edit, f64 now_sec) {
    if (!app || !tab || !ts || !note_tbl_can_edit(tab)) return 0;
    u8 delim = note_tbl_delim(tab->lang);
    i64 total = i64_max(1, doc_total_lines(&tab->doc));
    if (!note_tbl_insert_row(&tab->doc, delim, total, i32_max(1, ts->col_count), now_sec)) return 0;
    i64 new_row = i64_max(0, doc_total_lines(&tab->doc) - 1);
    i32 col = i32_clamp(0, target_col, i32_max(0, ts->col_count - 1));
    ts->col_selected = table_col_h_nil();
    note_tbl_set_cursor(ts, new_row, col, 0);
    note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
    note_tbl_common_sync_doc_cursor(tab, new_row);
    if (start_edit) note_tbl_begin_edit(app, tab, ts, new_row, col, STR_EMPTY, 0);
    note_app_set_status_fmt(app, "Added row %lld", new_row + 1);
    return 1;
}

static b32 note_tbl_ux_append_col(NoteApp *app, NoteTab *tab, NoteTableState *ts, f64 now_sec) {
    if (!app || !tab || !ts || !note_tbl_can_edit(tab)) return 0;
    if (ts->col_count >= NOTE_TBL_MAX_COLS) {
        note_app_set_status(app, "Maximum column limit reached");
        return 0;
    }
    if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, now_sec);
    i32 prev_cols = i32_max(1, ts->col_count);
    ts->ctx_col = table_col_h_from_idx0(prev_cols - 1);
    ts->ctx_row = ts->has_header ? 0 : ts->cur_row;
    if (!note_table_exec_cmd(app, CMD_TABLE_INSERT_COL_RIGHT, now_sec)) return 0;
    note_tbl_ensure_layout(app, tab, ts);
    i32 new_col = i32_clamp(0, prev_cols, i32_max(0, ts->col_count - 1));
    ts->col_selected = table_col_h_nil();
    if (ts->has_header) {
        note_tbl_set_cursor(ts, 0, new_col, 0);
        note_table_ensure_cell_visible(app, tab, ts);
        note_tbl_begin_edit(app, tab, ts, 0, new_col, STR_EMPTY, 0);
    } else {
        note_tbl_set_cursor(ts, ts->cur_row, new_col, 0);
        note_table_ensure_cell_visible(app, tab, ts);
    }
    return 1;
}

/* ---- Fill Handle Geometry, Rendering & Drag Interaction ---- */

static b32 note_tbl_ux_fill_handle_rect(const NoteTab *tab, const NoteTableState *ts,
                                        const NoteTblGeom *g, i64 r1, i32 c1,
                                        f32 dpi, Rect *out_draw_r, Rect *out_hit_r) {
    if (!note_tbl_can_edit(tab) || !ts || ts->editing) return 0;
    if (c1 < 0 || c1 >= ts->col_count || r1 < 0 || r1 >= g->total_rows) return 0;
    i64 first_doc = (ts->has_header ? 1 : 0) + ts->scroll_row;
    i32 fx = g->lay.body_r.x - ts->scroll_x + note_tbl_col_x(ts, c1) + ts->col_widths[c1];
    i32 fy = 0;
    if (ts->has_header && r1 == 0) {
        fy = g->lay.hdr_r.y + g->lay.hdr_r.h;
    } else {
        if (r1 < first_doc) return 0;
        fy = g->lay.body_r.y + (i32)(r1 - first_doc + 1) * g->row_h;
        if (fy < g->lay.body_r.y || fy > g->lay.body_r.y + g->lay.body_r.h + g->row_h / 2) return 0;
    }
    if (fx < g->lay.body_r.x || fx > g->lay.body_r.x + g->lay.body_r.w + NTBL_UX_FILL_HIT_PAD) return 0;
    i32 sz = ui_sc(dpi, (f32)NTBL_UX_FILL_SZ_DP, NTBL_UX_FILL_MIN_SZ);
    Rect dr = rect_make(fx - sz / 2 - 1, fy - sz / 2 - 1, sz, sz);
    Rect hr = rect_make(dr.x - NTBL_UX_FILL_HIT_PAD, dr.y - NTBL_UX_FILL_HIT_PAD,
                        dr.w + NTBL_UX_FILL_HIT_PAD * 2, dr.h + NTBL_UX_FILL_HIT_PAD * 2);
    if (out_draw_r) *out_draw_r = dr;
    if (out_hit_r) *out_hit_r = hr;
    return 1;
}

static void note_tbl_ux_fill_target_bounds(i64 r0, i32 c0, i64 r1, i32 c1,
                                           i64 end_r, i32 end_c,
                                           i64 *out_r0, i32 *out_c0, i64 *out_r1, i32 *out_c1) {
    i64 dr = (end_r > r1) ? (end_r - r1) : ((end_r < r0) ? (r0 - end_r) : 0);
    i64 dc = (end_c > c1) ? (i64)(end_c - c1) : ((end_c < c0) ? (i64)(c0 - end_c) : 0);
    *out_r0 = (dr >= dc && dr > 0) ? i64_min(r0, end_r) : r0;
    *out_r1 = (dr >= dc && dr > 0) ? i64_max(r1, end_r) : r1;
    *out_c0 = (dc > dr && dc > 0) ? i32_min(c0, end_c) : c0;
    *out_c1 = (dc > dr && dc > 0) ? i32_max(c1, end_c) : c1;
}

static void note_tbl_ux_draw_dashed_rect(SwCanvas *c, Rect r, Color col) {
    if (r.w <= 1 || r.h <= 1) return;
    for (i32 x = r.x; x < r.x + r.w; x += NTBL_UX_DASH_STEP) {
        i32 w = i32_min(NTBL_UX_DASH_LEN, r.x + r.w - x);
        draw_rect_fill(c, rect_make(x, r.y, w, NTBL_CMN_SEL_BORDER_W), col);
        draw_rect_fill(c, rect_make(x, r.y + r.h - NTBL_CMN_SEL_BORDER_W, w, NTBL_CMN_SEL_BORDER_W), col);
    }
    for (i32 y = r.y; y < r.y + r.h; y += NTBL_UX_DASH_STEP) {
        i32 h = i32_min(NTBL_UX_DASH_LEN, r.y + r.h - y);
        draw_rect_fill(c, rect_make(r.x, y, NTBL_CMN_SEL_BORDER_W, h), col);
        draw_rect_fill(c, rect_make(r.x + r.w - NTBL_CMN_SEL_BORDER_W, y, NTBL_CMN_SEL_BORDER_W, h), col);
    }
}

static void note_tbl_ux_draw_fill_overlay(NoteUi *ui, const NoteTab *tab, const NoteTableState *ts,
                                          const NoteTblGeom *g, i64 r0, i32 c0, i64 r1, i32 c1, f32 dpi) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i64 first_doc = (ts->has_header ? 1 : 0) + ts->scroll_row;
    if (ts->fill_dragging) {
        i64 fr0 = r0, fr1 = r1;
        i32 fc0 = c0, fc1 = c1;
        note_tbl_ux_fill_target_bounds(r0, c0, r1, c1, ts->fill_end_row, ts->fill_end_col, &fr0, &fc0, &fr1, &fc1);
        if (fr0 != r0 || fr1 != r1 || fc0 != c0 || fc1 != c1) {
            i32 x0 = g->lay.body_r.x - ts->scroll_x + note_tbl_col_x(ts, fc0);
            i32 x1 = g->lay.body_r.x - ts->scroll_x + note_tbl_col_x(ts, fc1) + ts->col_widths[fc1];
            i32 y0 = (ts->has_header && fr0 == 0) ? g->lay.hdr_r.y : (g->lay.body_r.y + (i32)(fr0 - first_doc) * g->row_h);
            i32 y1 = (ts->has_header && fr1 == 0) ? (g->lay.hdr_r.y + g->lay.hdr_r.h) : (g->lay.body_r.y + (i32)(fr1 - first_doc + 1) * g->row_h);
            Rect pr = rect_make(x0, y0, i32_max(1, x1 - x0), i32_max(1, y1 - y0));
            canvas_push_clip(c, g->lay.grid_r);
            draw_rect_fill(c, pr, rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_UX_FILL_TINT_ALPHA));
            note_tbl_ux_draw_dashed_rect(c, pr, th->accent_bg);
            canvas_pop_clip(c);
        }
    }
    Rect fh_r = {0};
    if (note_tbl_ux_fill_handle_rect(tab, ts, g, r1, c1, dpi, &fh_r, 0)) {
        if (ts->hover_fill_handle || ts->fill_dragging) fh_r = rect_make(fh_r.x - 1, fh_r.y - 1, fh_r.w + 2, fh_r.h + 2);
        canvas_push_clip(c, g->lay.grid_r);
        draw_rect_fill(c, rect_make(fh_r.x - 1, fh_r.y - 1, fh_r.w + 2, fh_r.h + 2), th->bg);
        draw_rect_fill(c, fh_r, th->accent_bg);
        canvas_pop_clip(c);
    }
}

/* ---- Ghost '+' Row & '+' Column Header Rendering ---- */

static void note_tbl_ux_draw_add_col_hdr(NoteUi *ui, const NoteTableState *ts, const NoteTblGeom *g,
                                         i32 hx, i32 fm_line_h) {
    if (g->add_col_w <= 0) return;
    Rect ar = rect_make(hx, g->lay.hdr_r.y, g->add_col_w, g->lay.hdr_r.h);
    if (ar.x + ar.w <= g->lay.hdr_r.x || ar.x >= g->lay.hdr_r.x + g->lay.hdr_r.w) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    if (ts->hover_add_col) {
        draw_rect_fill(c, ar, rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_HDR_HL_ALPHA));
    }
    Str plus = STR("+");
    i32 pw = os_text_width(OS_FONT_BOLD, g->fpx, plus);
    canvas_push_clip(c, ar);
    draw_text(c, OS_FONT_BOLD, g->fpx, ar.x + (ar.w - pw) / 2, ar.y + (ar.h - fm_line_h) / 2,
              plus, ts->hover_add_col ? th->accent_bg : th->muted_text);
    canvas_pop_clip(c);
    draw_rect_fill(c, rect_make(ar.x + ar.w - 1, ar.y, 1, ar.h), th->bar_border);
}

static void note_tbl_ux_draw_add_row(NoteUi *ui, const NoteTableState *ts, const NoteTblGeom *g,
                                     i32 ry, i32 fm_line_h) {
    if (!g->has_add_row || ry >= g->lay.body_r.y + g->lay.body_r.h) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 data_cols_w = i32_max(0, g->total_cols_w - g->add_col_w);
    i32 band_w = i32_min(g->lay.body_r.w, i32_max(0, data_cols_w - ts->scroll_x));
    Rect gr = rect_make(g->lay.gutter_r.x, ry, g->lay.gutter_r.w, g->row_h);
    Color hv_bg = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTBL_UX_ADD_HOVER_ALPHA);
    canvas_push_clip(c, g->lay.gutter_r);
    if (ts->hover_add_row) draw_rect_fill(c, gr, hv_bg);
    Str plus = STR("+");
    i32 pw = os_text_width(OS_FONT_BOLD, g->fpx, plus);
    draw_text(c, OS_FONT_BOLD, g->fpx, gr.x + (gr.w - pw) / 2, gr.y + (gr.h - fm_line_h) / 2,
              plus, ts->hover_add_row ? th->accent_bg : th->gutter_fg);
    note_table_draw_br_borders(c, gr, th->bar_border, th->gutter_border);
    canvas_pop_clip(c);

    if (band_w <= 0) return;
    Rect br = rect_make(g->lay.body_r.x, ry, band_w, g->row_h);
    canvas_push_clip(c, g->lay.body_r);
    if (ts->hover_add_row) draw_rect_fill(c, br, hv_bg);
    i32 cx = g->lay.body_r.x - ts->scroll_x;
    for (i32 col = 0; col < ts->col_count && col < NOTE_TBL_MAX_COLS; ++col) {
        i32 col_w = ts->col_widths[col];
        Rect cr = rect_make(cx, ry, col_w, g->row_h);
        cx += col_w;
        if (cr.x + cr.w <= g->lay.body_r.x) continue;
        if (cr.x >= g->lay.body_r.x + g->lay.body_r.w) break;
        note_table_draw_br_borders(c, cr, th->bar_border, th->bar_border);
    }
    if (ts->hover_add_row || g->data_rows == 0) {
        Str hint = STR("+ Add row");
        i32 tx = g->lay.body_r.x - ts->scroll_x + g->cell_pad_x;
        if (tx < g->lay.body_r.x + g->lay.body_r.w) {
            draw_text(c, OS_FONT_REGULAR, g->fpx, tx, ry + (g->row_h - fm_line_h) / 2,
                      hint, ts->hover_add_row ? th->text : th->muted_text);
        }
    }
    canvas_pop_clip(c);
}

/* ---- Drag Edge Auto-Scroll & Mouse Helpers ---- */

static void note_tbl_ux_edge_autoscroll(NoteApp *app, NoteTableState *ts, const NoteTblGeom *g,
                                        i32 mx, i32 my, b32 allow_horiz) {
    b32 scrolled = 0;
    if (my < g->lay.body_r.y && ts->scroll_row > 0) {
        ts->scroll_row--;
        scrolled = 1;
    } else if (my >= g->lay.body_r.y + g->lay.body_r.h && ts->scroll_row < g->lay.max_scroll_row) {
        ts->scroll_row++;
        scrolled = 1;
    }
    if (allow_horiz) {
        if (mx < g->lay.body_r.x && ts->scroll_x > 0) {
            ts->scroll_x = i32_max(0, ts->scroll_x - NTBL_UX_HSCROLL_EDGE);
            scrolled = 1;
        } else if (mx >= g->lay.body_r.x + g->lay.body_r.w && ts->scroll_x < g->lay.max_scroll_x) {
            ts->scroll_x = i32_min(g->lay.max_scroll_x, ts->scroll_x + NTBL_UX_HSCROLL_EDGE);
            scrolled = 1;
        }
    }
    if (scrolled && app) app->animating = 1;
}

static b32 note_tbl_ux_handle_fill_mouse(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                         const NoteTblGeom *g, b32 hot, f32 dpi) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    i32 mx = inp->mouse_x, my = inp->mouse_y;
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, g->total_rows, &r0, &c0, &r1, &c1);
    i64 first_data = ts->has_header ? 1 : 0;
    ts->hover_fill_handle = 0;

    if (ts->fill_dragging) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (!inp->btn_down[OS_MBTN_LEFT]) {
            ts->fill_dragging = 0;
            i64 fr0 = r0, fr1 = r1;
            i32 fc0 = c0, fc1 = c1;
            note_tbl_ux_fill_target_bounds(r0, c0, r1, c1, ts->fill_end_row, ts->fill_end_col, &fr0, &fc0, &fr1, &fc1);
            if (fr0 != r0 || fr1 != r1 || fc0 != c0 || fc1 != c1) {
                NoteTblFillMode mode = ((inp->mods & OS_MOD_CTRL) != 0) ? NTBL_FILL_SERIES : NTBL_FILL_SMART;
                if (note_tbl_autofill_range_ts(&tab->doc, note_tbl_delim(tab->lang), ts,
                                               r0, c0, r1, c1, fr0, fc0, fr1, fc1, mode, ui->now_sec)) {
                    ts->sel_anchor_row = fr0;
                    ts->sel_anchor_col = fc0;
                    ts->cur_row = fr1;
                    ts->cur_col = fc1;
                    note_tbl_after_mut(app, tab, ts, 1, 1, ui->now_sec);
                    note_app_set_status_fmt(app, "Auto-filled %lld cells",
                                            (fr1 - fr0 + 1) * (i64)(fc1 - fc0 + 1));
                }
            }
            *ui->f.needs_redraw = 1;
            return 1;
        }
        note_tbl_ux_edge_autoscroll(app, ts, g, mx, my, 1);
        i64 hr = first_data + ts->scroll_row + (i64)((my - g->lay.body_r.y) / g->row_h);
        if (my < g->lay.body_r.y) hr = i64_max(ts->has_header ? 0 : 0, first_data + ts->scroll_row - 1);
        i64 max_fill_r = i64_min(g->total_rows + (i64)g->lay.vis_body_rows, (i64)NOTE_TBL_SORT_MAX_ROWS - 1);
        hr = i64_clamp(first_data, hr, i64_max(first_data, max_fill_r));
        i32 hc = note_tbl_hit_col(ts, g, mx);
        if (hc < 0) hc = (mx <= g->lay.body_r.x) ? 0 : i32_max(0, ts->col_count - 1);
        if (hr != ts->fill_end_row || hc != ts->fill_end_col) {
            ts->fill_end_row = hr;
            ts->fill_end_col = hc;
            *ui->f.needs_redraw = 1;
        }
        return 1;
    }

    Rect fh_draw = {0}, fh_hit = {0};
    if (hot && note_tbl_ux_fill_handle_rect(tab, ts, g, r1, c1, dpi, &fh_draw, &fh_hit) &&
        ui_region_contains(fh_hit, mx, my)) {
        ts->hover_fill_handle = 1;
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        chrome_set_tooltip(ui, &app->anchors, fh_draw, STR("Drag to auto-fill (double-click to fill down)"), 1);
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            app->focus = FOCUS_EDITOR;
            f64 dt = ui->now_sec - ts->fill_click_t;
            if (dt >= 0.0 && dt <= NE_DBLCLK_SEC) {
                ts->fill_click_t = 0.0;
                i64 tgt = note_tbl_autofill_dblclick_target(&tab->doc, note_tbl_delim(tab->lang),
                                                            r0, c0, r1, c1, g->total_rows);
                if (tgt > r1 && note_tbl_autofill_range_ts(&tab->doc, note_tbl_delim(tab->lang), ts,
                                                           r0, c0, r1, c1, r0, c0, tgt, c1, NTBL_FILL_SMART, ui->now_sec)) {
                    ts->sel_anchor_row = r0;
                    ts->sel_anchor_col = c0;
                    ts->cur_row = tgt;
                    ts->cur_col = c1;
                    note_tbl_after_mut(app, tab, ts, 1, 1, ui->now_sec);
                    note_app_set_status_fmt(app, "Filled down to row %lld", tgt + 1);
                }
            } else {
                ts->fill_click_t = ui->now_sec;
                ts->fill_dragging = 1;
                ts->fill_end_row = r1;
                ts->fill_end_col = c1;
            }
            *ui->f.needs_redraw = 1;
            return 1;
        }
    }
    return 0;
}

static b32 note_tbl_ux_try_add_col_hdr(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                       const NoteTblGeom *g, i32 data_cols_w, i32 div_c) {
    if (g->add_col_w <= 0 || div_c >= 0) return 0;
    const OS_Input *inp = ui->f.inp;
    Rect add_r = rect_make(g->lay.hdr_r.x - ts->scroll_x + data_cols_w, g->lay.hdr_r.y, g->add_col_w, g->lay.hdr_r.h);
    if (!ui_region_contains(add_r, inp->mouse_x, inp->mouse_y)) return 0;
    ts->hover_add_col = 1;
    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    chrome_set_tooltip(ui, &ui->app->anchors, add_r, STR("Add column"), 1);
    if (inp->btn_pressed[OS_MBTN_LEFT]) {
        ui->app->focus = FOCUS_EDITOR;
        (void)note_tbl_ux_append_col(ui->app, tab, ts, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    return 1;
}

static void note_tbl_ux_click_add_row(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                      i32 target_col, b32 start_edit) {
    NoteApp *app = ui->app;
    if (ui->f.inp->ime_active) os_window_ime_commit();
    note_app_close_popover(app, 1);
    if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
    app->focus = FOCUS_EDITOR;
    (void)note_tbl_ux_append_row(app, tab, ts, target_col, start_edit, ui->now_sec);
    *ui->f.needs_redraw = 1;
}

static void note_tbl_ux_handle_active_drags(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                            const NoteTblGeom *g) {
    const OS_Input *inp = ui->f.inp;
    i32 mx = inp->mouse_x, my = inp->mouse_y;
    i64 first_data = ts->has_header ? 1 : 0;
    if (ts->editing && !ts->editing_in_fx && ts->edit_box.dragging) {
        i32 cell_x = g->lay.body_r.x - ts->scroll_x + note_tbl_col_x(ts, ts->edit_col);
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
        if (note_table_edit_box_drag(ui->app, &ts->edit_box, cell_x, inp, g->fpx, editor_dpi(ui->app), ui->now_sec)) {
            *ui->f.needs_redraw = 1;
        }
        return;
    }
    if (ts->selecting) {
        if (!inp->btn_down[OS_MBTN_LEFT]) ts->selecting = 0;
        else if (g->data_rows > 0) {
            note_tbl_ux_edge_autoscroll(ui->app, ts, g, mx, my, 1);
            if (note_table_handle_drag_select(g->lay.body_r, mx, my, g->row_h, first_data,
                                              ts->scroll_row, g->total_rows, ts->col_widths,
                                              ts->col_count, ts->scroll_x, &ts->cur_row, &ts->cur_col)) {
                *ui->f.needs_redraw = 1;
            }
        }
    }
    if (ts->selecting_rows) {
        if (!inp->btn_down[OS_MBTN_LEFT]) ts->selecting_rows = 0;
        else if (g->data_rows > 0) {
            note_tbl_ux_edge_autoscroll(ui->app, ts, g, mx, my, 0);
            i32 cy = i32_clamp(g->lay.body_r.y, my, g->lay.body_r.y + i32_max(0, g->lay.body_r.h - 1));
            i64 hr = i64_clamp(first_data, first_data + ts->scroll_row + (i64)((cy - g->lay.body_r.y) / g->row_h),
                               g->total_rows - 1);
            if (hr != ts->cur_row) {
                ts->cur_row = hr;
                ts->sel_anchor_col = 0;
                ts->cur_col = i32_max(0, ts->col_count - 1);
                *ui->f.needs_redraw = 1;
            }
        }
    }
    if (ts->selecting_cols) {
        if (!inp->btn_down[OS_MBTN_LEFT]) ts->selecting_cols = 0;
        else {
            note_tbl_ux_edge_autoscroll(ui->app, ts, g, mx, my, 1);
            i32 hc = note_tbl_hit_col(ts, g, i32_clamp(g->lay.hdr_r.x, mx, g->lay.hdr_r.x + i32_max(0, g->lay.hdr_r.w - 1)));
            if (hc < 0) hc = (mx <= g->lay.hdr_r.x) ? 0 : i32_max(0, ts->col_count - 1);
            if (hc != ts->cur_col) {
                ts->cur_col = hc;
                ts->col_selected = table_col_h_from_idx0(hc);
                ts->sel_anchor_row = first_data;
                ts->cur_row = i64_max(first_data, g->total_rows - 1);
                *ui->f.needs_redraw = 1;
            }
        }
    }
    (void)tab;
}

/* ---- Keyboard Edit-Commit & Spreadsheet Shortcuts Parity ---- */

static void note_tbl_ux_commit_edit_move(NoteApp *app, NoteTab *tab, NoteTableState *ts,
                                         NoteTblEditAction act, b32 shift, b32 ctrl,
                                         i32 max_col, f64 now_sec) {
    u8 delim = note_tbl_delim(tab->lang);
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, i64_max(1, doc_total_lines(&tab->doc)), &r0, &c0, &r1, &c1);
    if (act == NTBL_EDIT_COMMIT_ENTER && ctrl) {
        Str val = textbox_str(&ts->edit_box);
        i64 erow = ts->edit_row;
        i32 ecol = ts->edit_col;
        ts->editing = 0;
        ts->editing_in_fx = 0;
        ArenaTemp sc = scratch_begin(0, 0);
        if (r1 > r0 || c1 > c0) {
            if (note_tbl_fill_batch_value_ts(&tab->doc, delim, ts, r0, c0, r1, c1, val, now_sec)) {
                note_tbl_after_mut(app, tab, ts, 1, 0, now_sec);
            }
        } else {
            Str fval = note_tbl_format_committed_val(sc.arena, ts, erow, ecol, val);
            if (note_tbl_set_cell(&tab->doc, delim, erow, ecol, fval, now_sec)) {
                note_tbl_after_mut(app, tab, ts, 1, 0, now_sec);
            }
        }
        scratch_end(sc);
        note_table_ensure_cell_visible(app, tab, ts);
        return;
    }
    (void)note_tbl_commit_edit(app, tab, ts, now_sec);
    i64 total = i64_max(1, doc_total_lines(&tab->doc));
    i64 min_r = ts->has_header ? 0 : 0;
    if (act == NTBL_EDIT_COMMIT_ENTER) {
        i32 dest_c = (!shift && ts->tab_run_active) ? i32_clamp(0, ts->tab_start_col, max_col) : ts->cur_col;
        ts->tab_run_active = 0;
        if (!shift && ts->cur_row == total - 1 && note_tbl_can_edit(tab)) {
            b32 should_add = (ts->has_header && ts->cur_row == 0) || !note_tbl_row_is_empty(&tab->doc, delim, ts->cur_row);
            if (should_add && note_tbl_ux_append_row(app, tab, ts, dest_c, 0, now_sec)) return;
        }
        i64 nr = i64_clamp(min_r, ts->cur_row + (shift ? -1 : 1), total - 1);
        note_tbl_set_cursor(ts, nr, dest_c, 0);
    } else if (act == NTBL_EDIT_COMMIT_TAB) {
        if (!ts->tab_run_active) {
            ts->tab_start_col = ts->cur_col;
            ts->tab_run_active = 1;
        }
        if (!shift) {
            if (ts->cur_col < max_col) note_tbl_set_cursor(ts, ts->cur_row, ts->cur_col + 1, 0);
            else if (ts->cur_row + 1 < total) note_tbl_set_cursor(ts, ts->cur_row + 1, 0, 0);
            else if (note_tbl_can_edit(tab) && note_tbl_ux_append_row(app, tab, ts, 0, 0, now_sec)) return;
            else note_tbl_set_cursor(ts, ts->cur_row, max_col, 0);
        } else {
            if (ts->cur_col > 0) note_tbl_set_cursor(ts, ts->cur_row, ts->cur_col - 1, 0);
            else if (ts->cur_row > min_r) note_tbl_set_cursor(ts, ts->cur_row - 1, max_col, 0);
        }
    }
    note_table_ensure_cell_visible(app, tab, ts);
}

static b32 note_tbl_ux_handle_special_key(NoteApp *app, NoteTab *tab, NoteTableState *ts,
                                          OS_Key k, u32 m, i64 total_rows, i32 max_col,
                                          f64 now_sec, b32 *out_moved, b32 *out_edited) {
    b32 ctrl = (m & OS_MOD_CTRL) != 0, shift = (m & OS_MOD_SHIFT) != 0, alt = (m & OS_MOD_ALT) != 0;
    u8 delim = note_tbl_delim(tab->lang);
    i64 first_data = (ts->has_header && total_rows > 1) ? 1 : 0;
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);

    /* Ctrl+Arrow / Ctrl+Shift+Arrow: jump to contiguous data block edge */
    if (ctrl && !alt && (k == OS_KEY_LEFT || k == OS_KEY_RIGHT || k == OS_KEY_UP || k == OS_KEY_DOWN)) {
        i32 dr = (k == OS_KEY_DOWN) ? 1 : ((k == OS_KEY_UP) ? -1 : 0);
        i32 dc = (k == OS_KEY_RIGHT) ? 1 : ((k == OS_KEY_LEFT) ? -1 : 0);
        i64 nr = ts->cur_row;
        i32 nc = ts->cur_col;
        note_tbl_ctrl_jump(note_tbl_doc_const(tab), delim, ts->cur_row, ts->cur_col,
                           0, total_rows - 1, max_col, dr, dc, &nr, &nc);
        ts->col_selected = table_col_h_nil();
        ts->tab_run_active = 0;
        note_tbl_set_cursor(ts, nr, nc, shift);
        *out_moved = 1;
        return 1;
    }
    /* Down on a header-only sheet creates the first data row */
    if (k == OS_KEY_DOWN && !ctrl && !alt && !shift && ts->has_header && total_rows == 1 && note_tbl_can_edit(tab)) {
        if (note_tbl_ux_append_row(app, tab, ts, ts->cur_col, 0, now_sec)) *out_edited = 1;
        return 1;
    }
    /* Tab / Shift+Tab row-wrapping & bottom-right auto-append */
    if (k == OS_KEY_TAB && !ctrl && !alt) {
        ts->col_selected = table_col_h_nil();
        if (!ts->tab_run_active) {
            ts->tab_start_col = ts->cur_col;
            ts->tab_run_active = 1;
        }
        if (!shift) {
            if (ts->cur_col < max_col) note_tbl_set_cursor(ts, ts->cur_row, ts->cur_col + 1, 0);
            else if (ts->cur_row + 1 < total_rows) note_tbl_set_cursor(ts, ts->cur_row + 1, 0, 0);
            else if (note_tbl_can_edit(tab) &&
                     ((ts->has_header && total_rows == 1) || !note_tbl_row_is_empty(&tab->doc, delim, ts->cur_row))) {
                if (note_tbl_ux_append_row(app, tab, ts, 0, 0, now_sec)) *out_edited = 1;
                return 1;
            }
        } else {
            if (ts->cur_col > 0) note_tbl_set_cursor(ts, ts->cur_row, ts->cur_col - 1, 0);
            else if (ts->cur_row > 0) note_tbl_set_cursor(ts, ts->cur_row - 1, max_col, 0);
        }
        *out_moved = 1;
        return 1;
    }
    /* Ctrl+Space = select column, Shift+Space = select row */
    if (k == OS_KEY_SPACE && ctrl && !alt && !shift) {
        ts->sel_anchor_row = first_data;
        ts->cur_row = i64_max(first_data, total_rows - 1);
        ts->sel_anchor_col = ts->cur_col;
        ts->col_selected = table_col_h_from_idx0(ts->cur_col);
        *out_moved = 1;
        return 1;
    }
    if (k == OS_KEY_SPACE && shift && !ctrl && !alt) {
        ts->col_selected = table_col_h_nil();
        ts->sel_anchor_col = 0;
        ts->cur_col = max_col;
        *out_moved = 1;
        return 1;
    }
    /* Ctrl+B / Ctrl+I / Ctrl+U: cell formatting */
    if (ctrl && !alt && !shift && (k == OS_KEY_B || k == OS_KEY_I || k == OS_KEY_U)) {
        u32 flag = (k == OS_KEY_B) ? (u32)NCELL_F_BOLD : ((k == OS_KEY_I) ? (u32)NCELL_F_ITALIC : (u32)NCELL_F_UNDERLINE);
        if (note_sheet_apply_style_range(app, tab, r0, c0, r1, c1, NSH_OP_TOGGLE_FLAG, flag)) *out_moved = 1;
        return 1;
    }
    /* Ctrl+D (Fill Down) & Ctrl+R (Fill Right) */
    if (ctrl && !alt && !shift && (k == OS_KEY_D || k == OS_KEY_R)) {
        if (!note_tbl_block_log_edit(app, tab)) {
            b32 is_r = (k == OS_KEY_R) ? 1 : 0;
            if (note_tbl_fill_dir(&tab->doc, delim, r0, c0, r1, c1, ts->has_header ? 1 : 0, is_r, now_sec)) {
                *out_edited = 1;
                note_app_set_status(app, is_r ? "Filled right" : "Filled down");
            }
        }
        return 1;
    }
    /* Alt+Up / Alt+Down: Move selected row(s) up/down */
    if (alt && !ctrl && !shift && (k == OS_KEY_UP || k == OS_KEY_DOWN)) {
        if (!note_tbl_block_log_edit(app, tab)) {
            i64 dir = (k == OS_KEY_UP) ? -1 : 1;
            i64 min_r = ts->has_header ? 1 : 0;
            if (note_tbl_move_rows(&tab->doc, r0, r1, min_r, dir, now_sec)) {
                note_sheet_undo_exec_move_rows(tab, r0, r1, dir);
                ts->sel_anchor_row += dir;
                ts->cur_row += dir;
                *out_edited = 1;
            }
        }
        return 1;
    }
    /* Alt+Shift+Down: Duplicate selected row(s) below */
    if (alt && shift && !ctrl && k == OS_KEY_DOWN) {
        if (!note_tbl_block_log_edit(app, tab)) {
            if (note_tbl_duplicate_rows(&tab->doc, r0, r1, now_sec)) {
                note_sheet_undo_exec_dup_rows(tab, r0, r1);
                i64 span = r1 - r0 + 1;
                ts->sel_anchor_row = r1 + 1;
                ts->cur_row = r1 + span;
                *out_edited = 1;
                note_app_set_status_fmt(app, "Duplicated %lld row%s", span, span == 1 ? "" : "s");
            }
        }
        return 1;
    }
    /* Ctrl+Shift+K: Delete selected row(s) */
    if (ctrl && shift && !alt && k == OS_KEY_K) {
        if (!note_tbl_block_log_edit(app, tab)) {
            i64 span = r1 - r0 + 1;
            if (note_tbl_delete_rows(&tab->doc, r0, r1, now_sec)) {
                note_sheet_undo_exec_shift_rows(tab, r0, -span);
                i64 nr = i64_clamp(0, r0, i64_max(0, doc_total_lines(&tab->doc) - 1));
                ts->cur_row = ts->sel_anchor_row = nr;
                *out_edited = 1;
                note_app_set_status_fmt(app, "Deleted %lld row%s", span, span == 1 ? "" : "s");
            }
        }
        return 1;
    }
    return 0;
}

/* ---- Cell-Aware Find, CSV-Safe Replace, Range Paste & Formula Click-Ref ---- */

b32 note_table_sync_find_cursor(NoteTab *tab, i64 match_off) {
    if (!tab) return 0;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (ts && note_tbl_is_log(tab)) return note_log_sync_find_cursor(tab, ts, match_off, STR_EMPTY, 0, 0);
    const NoteDoc *doc = note_tbl_doc_const(tab);
    i64 row = 0;
    i32 col = 0;
    if (!ts || !doc || !note_tbl_ops_offset_to_rc(doc, note_tbl_delim(tab->lang), match_off, &row, &col)) return 0;
    if (ts->col_count <= col) ts->col_count = i32_clamp(1, col + 1, NOTE_TBL_MAX_COLS);
    ts->col_selected = table_col_h_nil();
    note_tbl_set_cursor(ts, row, col, 0);
    return 1;
}

static void note_tbl_ux_sync_find_viewport(NoteApp *app, NoteTab *tab, NoteTableState *ts) {
    if (!app || !tab || !ts || !app->find_open) return;
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
    if (!ux) return;
    if (tab->doc.has_sel && (ux->last_find_cursor != tab->doc.cursor || !ux->last_find_has_sel)) {
        i64 moff = i64_min(tab->doc.sel_anchor, tab->doc.cursor);
        b32 ok = note_tbl_is_log(tab)
                     ? note_log_sync_find_cursor(tab, ts, moff, textbox_str(&app->find_box), app->find_case_sensitive, app->find_whole_word)
                     : note_table_sync_find_cursor(tab, moff);
        if (ok) note_table_ensure_cell_visible(app, tab, ts);
    }
    ux->last_find_cursor = tab->doc.cursor;
    ux->last_find_has_sel = tab->doc.has_sel;
}

b32 note_table_replace_cell_safe(NoteTab *tab, i64 row, i32 col, Str new_val, f64 now_sec) {
    if (!tab || !note_tbl_can_edit(tab) || row < 0 || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    if (!note_tbl_set_cell(&tab->doc, note_tbl_delim(tab->lang), row, col, new_val, now_sec)) return 0;
    if (tab->table) {
        tab->table->layout_gen = 0;
        tab->table->sort_col = table_col_h_nil();
    }
    nsh_undo_prune_stale_redo(tab);
    return 1;
}

b32 note_table_paste_clipboard_sel(NoteApp *app, NoteTab *tab, NoteTableState *ts, Str clip, f64 now_sec) {
    if (!tab || !ts || clip.len <= 0 || note_tbl_block_log_edit(app, tab)) return 0;
    i64 total_rows = i64_max(1, doc_total_lines(&tab->doc)), r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
    b32 too_big = 0;
    if (note_tbl_ops_paste_sel(&tab->doc, note_tbl_delim(tab->lang), ts, r0, c0, r1, c1, clip, now_sec, &too_big)) return 1;
    if (too_big && app) note_app_set_status(app, "Paste too large (>16 MiB / 1M rows)");
    return 0;
}

static void note_tbl_ux_handle_clip_key(NoteApp *app, NoteTab *tab, NoteTableState *ts, const NoteDoc *doc,
                                        OS_Key k, i64 total_rows, f64 now_sec, b32 *out_moved, b32 *out_edited) {
    if (k == OS_KEY_V) {
        if (note_table_paste_clipboard_sel(app, tab, ts, os_clipboard_get(&app->frame), now_sec)) *out_edited = 1;
        return;
    }
    b32 trunc = 0, too_big = 0;
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    u8 delim = note_tbl_delim(tab->lang);
    note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
    Str clip = note_tbl_copy_range_ex(&app->frame, doc, delim, r0, c0, r1, c1, &trunc);
    if (trunc) note_app_set_status(app, "Selection too large to copy (>32 MiB)");
    else {
        os_clipboard_set(clip);
        if (k == OS_KEY_X && !note_tbl_block_log_edit(app, tab)) {
            if (note_tbl_clear_range_ex(&tab->doc, delim, r0, c0, r1, c1, now_sec, &too_big)) *out_edited = 1;
            else if (too_big) note_app_set_status(app, "Selection too large to cut (>16 MiB / 1M rows)");
        }
    }
    *out_moved = 1;
}

b32 note_tbl_ux_try_insert_cell_ref(NoteApp *app, NoteTableState *ts, i64 row, i32 col, f64 now_sec) {
    if (!ts || !ts->editing || row < 0 || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    isize slo = ts->edit_box.cursor, shi = ts->edit_box.cursor;
    (void)textbox_sel_range(&ts->edit_box, &slo, &shi);
    if (!note_tbl_ops_can_insert_ref(textbox_str(&ts->edit_box), slo)) return 0;
    char abuf[NOTE_TBL_ALPHA_BUF_CAP], rbuf[NTBL_UX_REF_BUF_CAP];
    Str clbl = note_tbl_col_alpha_label(col, abuf, (isize)sizeof(abuf));
    cstr_fmt(rbuf, (isize)sizeof(rbuf), "%.*s%lld", (i32)clbl.len, clbl.cdata, row + 1);
    Str ref = str_from_cstr(rbuf);
    if (!textbox_insert(&ts->edit_box, ref.data, ref.len)) return 0;
    if (app) {
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        app->focus = FOCUS_EDITOR;
        app->immediate_redraw = 1;
    }
    return 1;
}

/* ---- Row Filter & Freeze Col A Helpers ---- */

static inline b32 note_tbl_ux_filter_active(const NoteTab *tab, const NoteTableState *ts) {
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
    return ((ux && ux->filter_box.len > 0) || note_log_get_sev_mask(tab) != 0) ? 1 : 0;
}
b32 note_table_row_matches_filter(const NoteDoc *doc, i64 row, u8 delim, Str query) { return note_tbl_ops_row_matches_filter(doc, row, delim, query); }
static void note_tbl_ux_refresh_filter(const NoteTab *tab, const NoteTableState *ts, NoteTblUxExt *ux) {
    if (!tab || !ts || !ux) return;
    if (note_tbl_is_log(tab)) {
        note_log_refresh_filter(tab, ts, ux);
        return;
    }
    if (ux->filter_box.len <= 0) return;
    const NoteDoc *doc = note_tbl_doc_const(tab);
    if (!doc) return;
    Str q = textbox_str(&ux->filter_box);
    u64 qh = hash64_str(q);
    u8 delim = note_tbl_delim(tab->lang);
    if (ux->filter_doc_gen == doc->edit_gen && ux->filter_doc_bytes == doc->total_bytes &&
        ux->filter_q_hash == qh && ux->filter_has_header == ts->has_header && ux->filter_delim == delim) return;
    ux->vis_count = 0;
    i64 lim = i64_min(doc_total_lines(doc), (i64)NOTE_TBL_SORT_MAX_ROWS);
    for (i64 r = ts->has_header ? 1 : 0; r < lim; ++r) {
        if (!note_tbl_ops_row_matches_filter(doc, r, delim, q)) continue;
        if (ux->vis_count >= ux->vis_cap) {
            i64 ncap = (ux->vis_cap > 0) ? (ux->vis_cap * 2) : (i64)NTBL_UX_VIS_INIT_CAP;
            i64 *nr = (i64 *)os_mem_realloc(ux->vis_rows, (usize)ncap * sizeof(i64));
            if (!nr) break;
            ux->vis_rows = nr;
            ux->vis_cap = ncap;
        }
        ux->vis_rows[ux->vis_count++] = r;
    }
    ux->filter_doc_gen = doc->edit_gen;
    ux->filter_doc_bytes = doc->total_bytes;
    ux->filter_q_hash = qh;
    ux->filter_has_header = ts->has_header;
    ux->filter_delim = delim;
}
void note_table_set_row_filter(NoteTab *tab, Str query) {
    if (!tab) return;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
    if (!ux) return;
    textbox_set(&ux->filter_box, query);
    ux->filter_q_hash = 0;
    ux->filter_doc_gen = 0;
    ts->scroll_row = 0;
    ts->scroll_rem_px = 0.0f;
}
i64 note_table_visible_data_rows(const NoteTab *tab) {
    if (!tab) return 0;
    const NoteDoc *doc = note_tbl_doc_const(tab);
    i64 total = i64_max(1, doc ? doc_total_lines(doc) : 1);
    const NoteTableState *ts = tab->table;
    if (!note_tbl_ux_filter_active(tab, ts)) return (ts ? ts->has_header : 1) ? i64_max(0, total - 1) : total;
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
    if (!ux) return 0;
    note_tbl_ux_refresh_filter(tab, ts, ux);
    return ux->vis_count;
}
static i64 note_tbl_ux_vis_to_doc_row(const NoteTab *tab, const NoteTableState *ts, i64 vis_idx, i64 total_rows) {
    (void)total_rows;
    if (vis_idx < 0) return IDX_NONE;
    if (!note_tbl_ux_filter_active(tab, ts)) return (ts->has_header ? 1 : 0) + vis_idx;
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
    if (!ux) return IDX_NONE;
    note_tbl_ux_refresh_filter(tab, ts, ux);
    return (vis_idx < ux->vis_count) ? ux->vis_rows[vis_idx] : IDX_NONE;
}

static inline b32 note_tbl_ux_freeze_active(const NoteTableState *ts, const NoteTblGeom *g) {
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
    return (ux && ux->freeze_col0 && ts->col_count > 1 && ts->scroll_x > 0 &&
            ts->col_widths[0] > 0 && ts->col_widths[0] < g->lay.body_r.w - NTBL_MIN_COL_W_DP) ? 1 : 0;
}

void note_table_set_freeze_col0(NoteTab *tab, b32 freeze) {
    if (!tab) return;
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(note_tab_ensure_table_state(tab));
    if (ux) ux->freeze_col0 = freeze ? 1 : 0;
}

b32 note_table_get_freeze_col0(const NoteTab *tab) {
    NoteTblUxExt *ux = (tab && tab->table) ? note_tbl_ux_ext_get(tab->table) : 0;
    return (ux && ux->freeze_col0) ? 1 : 0;
}

static b32 note_tbl_ux_handle_ext_keys(NoteApp *app, NoteTab *tab, NoteTableState *ts,
                                       const OS_Input *inp, b32 *out_redraw) {
    NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
    if (!ux) return 0;
    if (ux->sheet_ctx_open) {
        for (isize ki = 0; ki < inp->key_count; ++ki) {
            if (inp->keys[ki].key == OS_KEY_ESCAPE) {
                ux->sheet_ctx_open = 0;
                *out_redraw = 1;
                return 1;
            }
        }
    }
    if (!ux->sheet_renaming && !ux->filter_focused) return 0;
    TextBox *tb = ux->sheet_renaming ? &ux->sheet_rename_box : &ux->filter_box;
    for (isize ki = 0; !inp->ime_active && ki < inp->key_count; ++ki) {
        OS_Key k = inp->keys[ki].key;
        if (k == OS_KEY_ESCAPE || k == OS_KEY_RETURN) {
            if (ux->sheet_renaming) {
                if (k == OS_KEY_RETURN) (void)note_sheet_bar_commit_rename(app, tab, ux);
                else {
                    ux->sheet_renaming = 0;
                    ux->sheet_rename_idx = IDX_NONE;
                }
            } else if (k == OS_KEY_ESCAPE && ux->filter_box.len > 0) {
                textbox_clear(&ux->filter_box);
                ts->scroll_row = 0;
            } else ux->filter_focused = 0;
            *out_redraw = 1;
            return 1;
        }
    }
    (void)textbox_handle_input(tb, inp, &app->frame, 0);
    if (inp->key_count > 0 || inp->text_len > 0) {
        if (ux->filter_focused) {
            ts->scroll_row = 0;
            ts->scroll_rem_px = 0.0f;
        }
        *out_redraw = 1;
    }
    return 1;
}

b32 note_table_insert_datetime(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!app || !tab || tab->is_diff || tab->doc.is_binary || note_tbl_block_log_edit(app, tab)) return 0;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 0;
    note_tbl_ensure_layout(app, tab, ts);
    i64 target_r = ts->editing ? ts->edit_row : ts->cur_row;
    i32 target_c = ts->editing ? ts->edit_col : ts->cur_col;
    b32 is_date_col = (!(target_r == 0 && ts->has_header) && target_c >= 0 && target_c < NOTE_TBL_MAX_COLS &&
                       (NoteColFmt)ts->col_fmt[target_c] == COL_FMT_DATE) ? 1 : 0;
    char dt_buf[NOTE_TBL_NUM_BUF_CAP];
    Str dts = note_tbl_ops_fmt_now_datetime(is_date_col, dt_buf, (isize)sizeof(dt_buf));
    if (dts.len <= 0) return 0;
    if (ts->editing) {
        if (!textbox_insert(&ts->edit_box, dts.data, dts.len)) return 0;
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
        return 1;
    }
    if (!note_tbl_set_cell(&tab->doc, note_tbl_delim(tab->lang), target_r, target_c, dts, now_sec)) return 0;
    note_tbl_after_mut(app, tab, ts, 1, 1, now_sec);
    return 1;
}

static void note_tbl_draw_col_bar(NoteUi *ui, NoteTab *tab, NoteTableState *ts, Rect bar_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    b32 col_explicit = (table_col_h_is_valid(ts->col_selected) && table_col_h_to_idx0(ts->col_selected) < ts->col_count) ? 1 : 0;
    i32 col = col_explicit ? table_col_h_to_idx0(ts->col_selected) : i32_clamp(0, ts->cur_col, i32_max(0, ts->col_count - 1));
    if (col < 0 || col >= ts->col_count) return;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 gap = ui_sc(z, (f32)NTBL_BAR_GAP_DP, NTBL_BAR_GAP_MIN);
    i32 sep_w = ui_sc(z, (f32)NTBL_COL_SEP_W_DP, NTBL_COL_SEP_MIN_W);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("col_action_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar_r, 1), th->bar_border);
    Rect row = rect_make(bar_r.x + gap, bar_r.y, i32_max(0, bar_r.w - gap * 2), i32_max(1, bar_r.h - 1));
    if (col_explicit && row.w >= row.h) {
        Rect cls_r = rect_cut_right(&row, row.h);
        UiBtnResult cr = ui_icon_button(&ui->f, cls_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
        if (cr.clicked) {
            ts->col_selected = table_col_h_nil();
            *ui->f.needs_redraw = 1;
        }
        if (cr.hovered) chrome_set_tooltip(ui, &app->anchors, cls_r, STR("Clear column selection"), 1);
    }
    {
        NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
        if (ux) {
            i32 frz_w = os_text_width(OS_FONT_BOLD, f11, STR("Freeze A")) + ui_sc(z, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN);
            if (row.w >= frz_w + gap) {
                Rect fr = rect_cut_right(&row, frz_w);
                UiBtnResult fres = ui_button(&ui->f, fr, STR("Freeze A"), f11, 1, ux->freeze_col0, 0, 1);
                if (ux->freeze_col0 && fr.w > 2) draw_rect_fill(c, rect_get_bottom(fr, NTBL_STRIPE_H), th->accent_bg);
                if (fres.hovered) chrome_set_tooltip(ui, &app->anchors, fr, STR("Pin Column A while scrolling horizontally"), 1);
                if (fres.clicked) {
                    ux->freeze_col0 = !ux->freeze_col0;
                    *ui->f.needs_redraw = 1;
                    app->immediate_redraw = 1;
                }
                if (row.w >= gap) (void)rect_cut_right(&row, gap);
            }
            if (ux->filter_box.len > 0 && row.w >= row.h) {
                Rect fx_r = rect_cut_right(&row, row.h);
                UiBtnResult fxres = ui_icon_button(&ui->f, fx_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
                if (fxres.hovered) chrome_set_tooltip(ui, &app->anchors, fx_r, STR("Clear row filter"), 1);
                if (fxres.clicked) {
                    textbox_clear(&ux->filter_box);
                    ts->scroll_row = 0;
                    *ui->f.needs_redraw = 1;
                }
            }
            i32 fw = ui_sc(z, (f32)NTBL_UX_FILTER_W_DP, NTBL_UX_FILTER_MIN_W);
            if (row.w >= fw + gap) {
                Rect flt_r = rect_cut_right(&row, fw);
                b32 f_foc = (ux->filter_focused && app->focus == FOCUS_EDITOR && app->popover == POP_NONE) ? 1 : 0;
                if (ui_textbox(&ui->f, flt_r, &ux->filter_box, STR("Filter\xE2\x80\xA6"), f_foc)) {
                    ux->filter_focused = 1;
                    ts->editing = 0;
                    ts->editing_in_fx = 0;
                    app->focus = FOCUS_EDITOR;
                    *ui->f.needs_redraw = 1;
                }
                if (row.w >= gap) (void)rect_cut_right(&row, gap);
            }
        }
    }
    char abuf[NOTE_TBL_ALPHA_BUF_CAP];
    Str hname = note_tbl_col_alpha_label(col, abuf, (isize)sizeof(abuf));
    if (ts->has_header) {
        ArenaTemp st = scratch_begin(0, 0);
        u8 *lb = arena_push_raw(st.arena, u8, NOTE_LINE_READ_CAP);
        u8 *tb = arena_push_raw(st.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        NoteTblCell *cs = arena_push_raw(st.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        const NoteDoc *hdoc = note_tbl_doc_const(tab);
        i32 nc = hdoc ? note_tbl_read_parse(hdoc, 0, note_tbl_delim(tab->lang), lb, cs, tb) : 0;
        if (col < nc && cs[col].text_len > 0) hname = str_clone(&app->frame, str_make(tb + cs[col].text_off, cs[col].text_len));
        scratch_end(st);
    }
    Str fit_lbl = note_tbl_common_fit_cell(&app->frame, OS_FONT_BOLD, f11,
                                           str_fmt(&app->frame, "Col: %.*s", (i32)hname.len, hname.cdata),
                                           i32_min(ui_sc(z, (f32)NTBL_COL_LBL_MAX_DP, NTBL_MIN_COL_W_DP), row.w));
    i32 lw = os_text_width(OS_FONT_BOLD, f11, fit_lbl);
    if (fit_lbl.len > 0 && row.w >= lw + gap) {
        Rect lr = rect_cut_left(&row, lw + gap);
        draw_text(c, OS_FONT_BOLD, f11, lr.x, lr.y + (lr.h - fm11.line_height) / 2,
                  fit_lbl, col_explicit ? th->accent_bg : th->muted_text);
        nsh_bar_sep(c, th, &row, sep_w);
    }
    static const char *const kSortLbls[] = { "Sort \xE2\x86\x91", "Sort \xE2\x86\x93" };
    static const u32 kSortCmds[] = { CMD_TABLE_SORT_ASC, CMD_TABLE_SORT_DESC };
    for (i32 si = 0; si < (i32)countof(kSortCmds); ++si) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kSortLbls[si]), STR("Sort column"),
                        table_col_h_to_idx0(ts->sort_col) == col && ts->sort_desc == si)) {
            ts->ctx_col = table_col_h_from_idx0(col);
            (void)note_table_exec_cmd(app, kSortCmds[si], ui->now_sec);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);
    static const char *const kFmtLbls[] = { "Auto", "Text", "Num", "$", "%", "Date" };
    for (u32 fi = 0; fi <= COL_FMT_DATE; ++fi) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kFmtLbls[fi]),
                        str_fmt(&app->frame, "Format column as %s", kFmtLbls[fi]),
                        ts->col_fmt[col] == (u8)fi)) {
            (void)note_tbl_apply_col_fmt(app, tab, col, (NoteColFmt)fi, ui->now_sec);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);
    static const char *const kRuleLbls[] = { "Trim", "Fill \xE2\x86\x93", "Dedupe" };
    static const u32 kRuleIds[] = { TBL_COL_RULE_TRIM, TBL_COL_RULE_FILL_DOWN, TBL_COL_RULE_DEDUPE_ROW };
    for (i32 ri = 0; ri < (i32)countof(kRuleIds); ++ri) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kRuleLbls[ri]), STR("Apply rule to column"), 0)) {
            (void)note_tbl_apply_col_rule(app, tab, col, kRuleIds[ri], ui->now_sec);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);
    {
        NoteSheetStyles *cst = note_sheet_styles_active(tab);
        i32 ccnt = note_sheet_cond_count_for_col(cst, col);
        Str clbl = (ccnt > 0) ? str_fmt(&app->frame, "Cond (%d)", ccnt) : STR("Cond");
        i32 cbw = os_text_width(OS_FONT_BOLD, f11, clbl) + ui_sc(z, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN);
        if (row.w >= cbw) {
            Rect cr = rect_cut_left(&row, cbw);
            b32 copen = (cst && cst->color_menu == NSH_MENU_COND) ? 1 : 0;
            b32 cact = (copen || ccnt > 0) ? 1 : 0;
            UiBtnResult cres = ui_button(&ui->f, cr, clbl, f11, 1, copen, 0, 1);
            if (cact && cr.w > 2) draw_rect_fill(c, rect_get_bottom(cr, NTBL_STRIPE_H), th->accent_bg);
            if (cres.hovered) chrome_set_tooltip(ui, &app->anchors, cr, STR("Conditional cell & column coloring"), 1);
            if (cres.clicked) {
                if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, ui->now_sec);
                cst = note_sheet_styles_ensure(tab);
                if (cst) {
                    if (cst->color_menu == NSH_MENU_COND) {
                        cst->color_menu = NSH_MENU_NONE;
                    } else {
                        cst->color_menu = NSH_MENU_COND;
                        cst->hover_swatch = 0;
                        note_sheet_cond_sync_open(cst, tab, ts, col);
                    }
                    app->focus = FOCUS_EDITOR;
                }
                *ui->f.needs_redraw = 1;
                app->immediate_redraw = 1;
            }
            if (cst) cst->cond_btn_r = cr;
        }
    }
    note_surface_end(c);
}
