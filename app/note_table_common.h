#pragma once

/*
 * app/note_table_common.h — Shared Grid/Table Layout, Scrolling, Selection & Chrome Helpers (Pure C11).
 * Included by app/note_grid_model.h and app/note_table_view.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_tbl_common.h"

enum { NTBL_GUT_DEC_BASE = 10, NTBL_GUT_MIN_DIGIT_W = 6 };

typedef struct {
    Rect vbar_r, hbar_r, grid_r, corner_r, hdr_r, gutter_r, body_r;
    i32  vis_body_rows, max_scroll_x;
    i64  max_scroll_row;
    b32  show_hbar;
} NoteTableLayout;

static inline NoteTableLayout note_table_compute_layout(Rect rem, i32 sb_w, i32 hdr_h, i32 row_h,
                                                        i32 gutter_w, i32 total_cols_w,
                                                        i32 scroll_x, i64 data_rows) {
    NoteTableLayout l;
    mem_zero(&l, sizeof(l));
    l.vbar_r = rect_cut_right(&rem, sb_w);
    l.show_hbar = (rem.h > hdr_h + sb_w * 2 &&
                   (scroll_x > 0 || total_cols_w > i32_max(1, rem.w - gutter_w))) ? 1 : 0;
    if (l.show_hbar) l.hbar_r = rect_cut_bottom(&rem, sb_w);
    l.grid_r = rem;
    Rect top_s = rect_cut_top(&rem, hdr_h);
    l.corner_r = rect_cut_left(&top_s, gutter_w);
    l.hdr_r = top_s;
    l.gutter_r = rect_cut_left(&rem, gutter_w);
    l.body_r = rem;
    l.vis_body_rows = i32_max(1, l.body_r.h / i32_max(1, row_h));
    l.max_scroll_row = i64_max(0, data_rows - (i64)l.vis_body_rows);
    l.max_scroll_x = i32_max(0, total_cols_w - l.body_r.w);
    return l;
}

static inline i32 note_table_calc_gutter_w(i64 total_rows, i32 fpx, f32 dpi, i32 min_w_dp,
                                           i32 min_w, i32 pad_x_dp, i32 pad_min, i32 min_digs) {
    i32 digs = 1;
    for (i64 v = i64_max(1, total_rows); v >= NTBL_GUT_DEC_BASE; v /= NTBL_GUT_DEC_BASE) digs++;
    i32 dw = i32_max(NTBL_GUT_MIN_DIGIT_W, os_text_width(OS_FONT_MONO, fpx, STR("0")));
    return i32_max(ui_sc(dpi, (f32)min_w_dp, min_w),
                   i32_max(digs, min_digs) * dw + ui_sc(dpi, (f32)pad_x_dp, pad_min) * 2);
}

static inline i32 note_table_col_x(const i32 *col_widths, i32 ncols, i32 col) {
    i32 x = 0, lim = i32_min(col, i32_min(ncols, NOTE_TBL_MAX_COLS));
    for (i32 i = 0; i < lim; ++i) x += col_widths[i];
    return x;
}

static inline void note_table_sel_bounds(i64 sel_row, i32 sel_col, i64 cur_row, i32 cur_col,
                                         i64 total_rows, i32 ncols,
                                         i64 *out_r0, i32 *out_c0, i64 *out_r1, i32 *out_c1) {
    i64 max_r = i64_max(0, total_rows - 1), ra = i64_clamp(0, sel_row, max_r), rb = i64_clamp(0, cur_row, max_r);
    i32 max_c = i32_max(0, ncols - 1), ca = i32_clamp(0, sel_col, max_c), cb = i32_clamp(0, cur_col, max_c);
    if (out_r0) *out_r0 = i64_min(ra, rb);
    if (out_r1) *out_r1 = i64_max(ra, rb);
    if (out_c0) *out_c0 = i32_min(ca, cb);
    if (out_c1) *out_c1 = i32_max(ca, cb);
}

static inline void note_table_ensure_visible(i64 target_row, b32 adjust_row, i32 vis_body_rows,
                                             i64 max_scroll_row, i64 *io_scroll_row,
                                             f32 *io_scroll_rem_px, const i32 *col_widths,
                                             i32 ncols, i32 cur_col, i32 body_w,
                                             i32 max_scroll_x, i32 *io_scroll_x) {
    if (adjust_row) {
        if (target_row < *io_scroll_row) *io_scroll_row = target_row;
        else if (target_row >= *io_scroll_row + (i64)vis_body_rows) *io_scroll_row = target_row - (i64)vis_body_rows + 1;
        *io_scroll_row = i64_clamp(0, *io_scroll_row, max_scroll_row);
        *io_scroll_rem_px = 0.0f;
    }
    if (cur_col >= 0 && cur_col < ncols) {
        i32 cx0 = note_table_col_x(col_widths, ncols, cur_col), cx1 = cx0 + col_widths[cur_col];
        if (cx0 < *io_scroll_x) *io_scroll_x = cx0;
        else if (cx1 > *io_scroll_x + body_w) *io_scroll_x = i32_max(0, cx1 - body_w);
        *io_scroll_x = i32_clamp(0, *io_scroll_x, max_scroll_x);
    }
}

static inline b32 note_table_is_dblclk(i64 last_row, i32 last_col, f64 last_t,
                                       i64 row, i32 col, f64 now_sec, f64 dblclk_sec) {
    f64 dt = now_sec - last_t;
    return (last_row == row && last_col == col && dt >= 0.0 && dt <= dblclk_sec) ? 1 : 0;
}

static inline i32 note_table_hit_divider(const i32 *col_widths, i32 ncols, i32 base_x,
                                         i32 mx, f32 dpi, i32 hit_px) {
    i32 hit = ui_sc(dpi, (f32)hit_px, hit_px), acc = base_x, lim = i32_min(ncols, NOTE_TBL_MAX_COLS);
    for (i32 c = 0; c < lim; ++c) {
        acc += col_widths[c];
        if (i32_abs(mx - acc) <= hit) return c;
    }
    return IDX_NONE;
}

static inline void note_table_wheel_scroll(const NoteApp *app, const OS_Input *inp, f32 dpi,
                                           f32 smooth_dp, i32 row_h, i32 wheel_rows,
                                           i32 hstep_dp, i32 hstep_min, i64 max_scroll_row,
                                           i32 max_scroll_x, i64 *io_scroll_row,
                                           f32 *io_scroll_rem_px, i32 *io_scroll_x) {
    f32 speed = note_effective_scroll_speed(app);
    f32 h_axis = ui_wheel_horiz_axis(inp);
    if (f32_abs(h_axis) > OS_SCROLL_EPS) {
        i32 hstep = ui_sc(dpi, (f32)hstep_dp, hstep_min);
        (void)ui_wheel_scroll_i32(io_scroll_x, max_scroll_x, h_axis, (f32)hstep, speed);
        return;
    }
    f32 step = inp->scroll_is_smooth ? (smooth_dp * dpi) : (f32)(row_h * wheel_rows);
    *io_scroll_rem_px += ui_wheel_step_px(inp->scroll_y, step, speed);
    i64 drows = (i64)(*io_scroll_rem_px / (f32)row_h);
    if (drows != 0) {
        i64 prev = *io_scroll_row;
        *io_scroll_row = i64_clamp(0, *io_scroll_row + drows, max_scroll_row);
        *io_scroll_rem_px -= (f32)drows * (f32)row_h;
        if (*io_scroll_row == prev) *io_scroll_rem_px = 0.0f;
    }
    if ((*io_scroll_row <= 0 && *io_scroll_rem_px < 0.0f) ||
        (*io_scroll_row >= max_scroll_row && *io_scroll_rem_px > 0.0f)) *io_scroll_rem_px = 0.0f;
}

static inline b32 note_table_draw_sbars(NoteUi *ui, const NoteTableLayout *l, i32 sb_w,
                                        i64 data_rows, i32 total_cols_w,
                                        i64 *io_scroll_row, f32 *io_scroll_rem_px,
                                        i32 *io_scroll_x, b32 *io_drag_v, i32 *io_grab_v,
                                        b32 *io_drag_h, i32 *io_grab_h) {
    b32 vdrag = 0, hdrag = 0;
    f64 vf = 0.0, hf = 0.0;
    f64 v_vis = (f64)l->vis_body_rows / (f64)i64_max(1, data_rows);
    f64 v_cur = (l->max_scroll_row > 0) ? ((f64)(*io_scroll_row) / (f64)l->max_scroll_row) : 0.0;
    note_tbl_common_draw_sbar(ui, l->vbar_r, 0, l->show_hbar ? sb_w : 0, v_vis, v_cur,
                              l->max_scroll_row > 0, io_drag_v, io_grab_v, &vdrag, &vf);
    if (vdrag) {
        *io_scroll_row = i64_clamp(0, (i64)(vf * (f64)l->max_scroll_row + NTBL_CMN_HALF_F64), l->max_scroll_row);
        *io_scroll_rem_px = 0.0f;
    }
    if (l->show_hbar) {
        i32 eff_tot = i32_max(total_cols_w, *io_scroll_x + l->body_r.w);
        f64 h_vis = (f64)i32_max(1, l->body_r.w) / (f64)i32_max(1, eff_tot);
        f64 h_cur = (l->max_scroll_x > 0) ? ((f64)(*io_scroll_x) / (f64)l->max_scroll_x) : 0.0;
        note_tbl_common_draw_sbar(ui, l->hbar_r, 1, 0, h_vis, h_cur, l->max_scroll_x > 0,
                                  io_drag_h, io_grab_h, &hdrag, &hf);
        if (hdrag) *io_scroll_x = i32_clamp(0, (i32)(hf * (f64)l->max_scroll_x + NTBL_CMN_HALF_F64), l->max_scroll_x);
    } else *io_drag_h = 0;
    return (vdrag || hdrag) ? 1 : 0;
}

static inline i32 note_table_handle_resize_drag(NoteUi *ui, i32 ncols, i32 *col_widths,
                                                i32 *io_resize_col, i32 start_x, i32 start_w,
                                                i32 min_w_dp, i32 max_w_dp, f32 dpi,
                                                i32 *out_hover_div) {
    if (*io_resize_col < 0 || *io_resize_col >= ncols) return IDX_NONE;
    const OS_Input *inp = ui->f.inp;
    if (inp->btn_down[OS_MBTN_LEFT]) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
        i32 rc = *io_resize_col;
        col_widths[rc] = i32_clamp(ui_sc(dpi, (f32)min_w_dp, min_w_dp),
                                   start_w + (inp->mouse_x - start_x),
                                   ui_sc(dpi, (f32)max_w_dp, max_w_dp));
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        if (out_hover_div) *out_hover_div = rc;
        return rc;
    }
    *io_resize_col = IDX_NONE;
    return IDX_NONE;
}

static inline i32 note_table_divider_click(NoteUi *ui, i32 div_c, i32 mx, i32 div_row_tag,
                                           f64 dblclk_sec, const i32 *col_widths,
                                           i32 *io_resize_col, i32 *io_start_x, i32 *io_start_w,
                                           i64 *io_last_row, i32 *io_last_col, f64 *io_last_t) {
    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
    if (!ui->f.inp->btn_pressed[OS_MBTN_LEFT]) return 0;
    if (note_table_is_dblclk(*io_last_row, *io_last_col, *io_last_t,
                             (i64)div_row_tag, div_c, ui->now_sec, dblclk_sec)) {
        *io_last_row = IDX_NONE;
        return 1;
    }
    *io_resize_col = div_c;
    *io_start_x = mx;
    *io_start_w = col_widths[div_c];
    *io_last_row = (i64)div_row_tag;
    *io_last_col = div_c;
    *io_last_t = ui->now_sec;
    return 2;
}

static inline b32 note_table_handle_drag_select(Rect body_r, i32 mx, i32 my, i32 row_h,
                                                i64 first_data, i64 scroll_row, i64 total_rows,
                                                const i32 *col_widths, i32 ncols, i32 scroll_x,
                                                i64 *io_cur_row, i32 *io_cur_col) {
    i32 cy = i32_clamp(body_r.y, my, body_r.y + i32_max(0, body_r.h - 1));
    i32 cx = i32_clamp(body_r.x, mx, body_r.x + i32_max(0, body_r.w - 1));
    i64 dr = i64_clamp(first_data, first_data + scroll_row + (i64)((cy - body_r.y) / row_h), total_rows - 1);
    i32 dc = note_tbl_common_hit_col(col_widths, i32_min(ncols, NOTE_TBL_MAX_COLS), body_r.x - scroll_x, cx, 0);
    if (dc < 0) dc = (cx <= body_r.x) ? 0 : i32_max(0, ncols - 1);
    if (dr != *io_cur_row || dc != *io_cur_col) {
        *io_cur_row = dr;
        *io_cur_col = dc;
        return 1;
    }
    return 0;
}

static inline void note_table_edit_box_click(NoteApp *app, TextBox *tb, i32 cell_x, i32 mx,
                                             i32 fpx, f32 dpi, b32 shift, f64 now_sec) {
    i32 pad_x = ui_sc(dpi, (f32)NTBL_CMN_EDIT_PAD_X_DP, NTBL_CMN_EDIT_PAD_MIN);
    isize hit_pos = textbox_pos_from_x_style(textbox_str(tb), mx - (cell_x + pad_x) + tb->scroll_x, OS_FONT_MONO, fpx);
    b32 same_spot = (i32_abs(mx - tb->last_click_x) <= UI_TB_DBLCLK_DIST) ? 1 : 0;
    if (!shift && tb->click_count > 0 && same_spot &&
        (now_sec - tb->last_click_t) >= 0.0 && (now_sec - tb->last_click_t) <= UI_TB_DBLCLK_SEC) {
        tb->click_count = (tb->click_count >= UI_TB_CLICK_ALL) ? 1 : (tb->click_count + 1);
    } else {
        tb->click_count = 1;
    }
    tb->last_click_t = now_sec;
    tb->last_click_x = mx;
    tb->last_click_y = 0;

    if (shift) {
        textbox_move_cursor(tb, hit_pos, 1);
        tb->anchor_lo = tb->sel_anchor;
        tb->anchor_hi = tb->sel_anchor;
    } else if (tb->click_count == UI_TB_CLICK_WORD) {
        isize w0 = 0, w1 = 0;
        str_expand_word_at(textbox_str(tb), hit_pos, &w0, &w1);
        tb->anchor_lo = w0;
        tb->anchor_hi = w1;
        tb->sel_anchor = w0;
        tb->cursor = w1;
        tb->has_sel = (w1 > w0);
    } else if (tb->click_count >= UI_TB_CLICK_ALL) {
        tb->anchor_lo = 0;
        tb->anchor_hi = tb->len;
        textbox_select_all(tb);
    } else {
        tb->anchor_lo = hit_pos;
        tb->anchor_hi = hit_pos;
        tb->cursor = hit_pos;
        tb->sel_anchor = hit_pos;
        tb->has_sel = 0;
    }
    tb->dragging = 1;
    app->caret_blink_epoch = now_sec;
    app->caret_visible = 1;
}

static inline b32 note_table_edit_box_drag(NoteApp *app, TextBox *tb, i32 cell_x, const OS_Input *inp,
                                           i32 fpx, f32 dpi, f64 now_sec) {
    if (!tb || !tb->dragging) return 0;
    if (!inp->btn_down[OS_MBTN_LEFT]) {
        tb->dragging = 0;
        return 0;
    }
    i32 pad_x = ui_sc(dpi, (f32)NTBL_CMN_EDIT_PAD_X_DP, NTBL_CMN_EDIT_PAD_MIN);
    isize drag_pos = textbox_pos_from_x_style(textbox_str(tb), inp->mouse_x - (cell_x + pad_x) + tb->scroll_x, OS_FONT_MONO, fpx);
    isize new_anc = tb->sel_anchor;
    isize new_cur = drag_pos;
    if (tb->click_count == UI_TB_CLICK_WORD) {
        isize w0 = 0, w1 = 0;
        str_expand_word_at(textbox_str(tb), drag_pos, &w0, &w1);
        if (w0 < tb->anchor_lo) {
            new_anc = tb->anchor_hi;
            new_cur = w0;
        } else if (w1 > tb->anchor_hi) {
            new_anc = tb->anchor_lo;
            new_cur = w1;
        } else {
            new_anc = tb->anchor_lo;
            new_cur = tb->anchor_hi;
        }
    } else if (tb->click_count >= UI_TB_CLICK_ALL) {
        new_anc = 0;
        new_cur = tb->len;
    }
    if (new_cur != tb->cursor || new_anc != tb->sel_anchor) {
        tb->sel_anchor = new_anc;
        tb->cursor = new_cur;
        tb->has_sel = (tb->cursor != tb->sel_anchor);
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        return 1;
    }
    return 0;
}

static inline b32 note_table_nav_key(OS_Key k, u32 mods, i64 cur_row, i32 cur_col,
                                     i64 max_row, i32 max_col, i64 page_step,
                                     b32 clear_sel_on_page, i64 *out_row, i32 *out_col,
                                     b32 *out_extend, b32 *out_clear_col_sel) {
    b32 ctrl = (mods & OS_MOD_CTRL) != 0, shift = (mods & OS_MOD_SHIFT) != 0, alt = (mods & OS_MOD_ALT) != 0;
    *out_clear_col_sel = 1;
    if (!alt && (k == OS_KEY_LEFT || k == OS_KEY_RIGHT || k == OS_KEY_UP || k == OS_KEY_DOWN)) {
        *out_row = i64_clamp(0, cur_row + (k == OS_KEY_DOWN ? 1 : (k == OS_KEY_UP ? -1 : 0)), max_row);
        *out_col = i32_clamp(0, cur_col + (k == OS_KEY_RIGHT ? 1 : (k == OS_KEY_LEFT ? -1 : 0)), max_col);
        *out_extend = shift;
        return 1;
    }
    if ((k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) && (!clear_sel_on_page || !alt)) {
        *out_row = i64_clamp(0, cur_row + (k == OS_KEY_PAGE_DOWN ? page_step : -page_step), max_row);
        *out_col = cur_col;
        *out_extend = shift;
        *out_clear_col_sel = clear_sel_on_page;
        return 1;
    }
    if (k == OS_KEY_TAB && !ctrl && !alt) {
        *out_row = cur_row;
        *out_col = i32_clamp(0, cur_col + (shift ? -1 : 1), max_col);
        *out_extend = 0;
        return 1;
    }
    if (k == OS_KEY_HOME || k == OS_KEY_END) {
        b32 is_end = (k == OS_KEY_END) ? 1 : 0;
        *out_row = ctrl ? (is_end ? max_row : 0) : cur_row;
        *out_col = is_end ? max_col : 0;
        *out_extend = shift;
        return 1;
    }
    if (k == OS_KEY_ESCAPE) {
        *out_row = cur_row;
        *out_col = cur_col;
        *out_extend = 0;
        return 1;
    }
    return 0;
}

static inline void note_table_draw_br_borders(SwCanvas *c, Rect r, Color bot_c, Color right_c) {
    draw_rect_fill(c, rect_get_bottom(r, 1), bot_c);
    draw_rect_fill(c, rect_get_right(r, 1), right_c);
}

static inline void note_table_draw_corner(SwCanvas *c, const ThemePalette *th, Rect corner_r,
                                          i32 fpx, i32 line_h) {
    draw_rect_fill(c, corner_r, th->bar_bg);
    canvas_push_clip(c, corner_r);
    draw_text(c, OS_FONT_BOLD, fpx, corner_r.x + (corner_r.w - os_text_width(OS_FONT_BOLD, fpx, STR("#"))) / 2,
              corner_r.y + (corner_r.h - line_h) / 2, STR("#"), th->gutter_fg);
    canvas_pop_clip(c);
    note_table_draw_br_borders(c, corner_r, th->gutter_border, th->gutter_border);
}

static inline void note_table_draw_gutter_row(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                              Rect gutter_r, Rect gr, i64 row_idx, i64 r0, i64 r1,
                                              i64 cur_row, i32 fpx, i32 line_h, i32 gpad,
                                              Color gut_sel_col) {
    canvas_push_clip(c, gutter_r);
    if (row_idx >= r0 && row_idx <= r1) draw_rect_fill(c, gr, gut_sel_col);
    Str num_s = str_fmt(&app->frame, "%lld", row_idx + 1);
    draw_text(c, OS_FONT_MONO, fpx, gr.x + gr.w - gpad - os_text_width(OS_FONT_MONO, fpx, num_s),
              gr.y + (gr.h - line_h) / 2, num_s, (row_idx == cur_row) ? th->gutter_cur_fg : th->gutter_fg);
    note_table_draw_br_borders(c, gr, th->bar_border, th->gutter_border);
    canvas_pop_clip(c);
}

static inline i32 note_table_align_text_x(u8 align, OS_FontStyle fst, i32 fpx, Str fit,
                                          Rect cr, i32 pad_x) {
    if (fit.len <= 0 || align == (u8)COL_ALIGN_LEFT) return cr.x + pad_x;
    i32 tw = os_text_width(fst, fpx, fit);
    return i32_max(cr.x + pad_x,
                   (align == (u8)COL_ALIGN_CENTER) ? (cr.x + (cr.w - tw) / 2) : (cr.x + cr.w - pad_x - tw));
}
