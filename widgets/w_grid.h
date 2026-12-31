#pragma once
/* widgets/w_grid.h — Standalone Reusable Virtualized Data Grid Widget (Pure C11).
 * Built solely on base/base_ui.h (zero libc, zero app/ refs, Win64 -Wstack-usage=4096 safe).
 * Sticky headers, PK indicator, sort chevrons, column resize & auto-fit, zebra stripes,
 * NULL badge, dirty-cell accent highlight, inline TextBox edit, and V/H scrollbars. */
#include "base/base_ui.h"
enum { WGRID_MAX_COLS = 128 };
typedef u8 WGridAlign;
enum { WGRID_ALIGN_AUTO = 0, WGRID_ALIGN_LEFT = 1, WGRID_ALIGN_CENTER = 2, WGRID_ALIGN_RIGHT = 3 };
typedef struct {
    void *ctx;
    i64  (*row_count)(void *ctx);
    i32  (*col_count)(void *ctx);
    Str  (*col_name)(void *ctx, i32 col, Arena *a);
    u8   (*col_align)(void *ctx, i32 col);
    b32  (*col_is_pk)(void *ctx, i32 col);
    Str  (*cell_text)(void *ctx, i64 row, i32 col, Arena *a, b32 *out_is_null, b32 *out_is_dirty);
    b32  (*can_edit)(void *ctx, i64 row, i32 col);
    b32  (*on_commit_edit)(void *ctx, i64 row, i32 col, Str new_val);
    void (*on_sort_col)(void *ctx, i32 col, b32 desc);
    void (*on_cell_click)(void *ctx, i64 row, i32 col, b32 right_click);
} WGridModel;
typedef struct {
    i32 col_widths[WGRID_MAX_COLS];
    i32 col_width_count, scroll_x, cur_col, sel_col, sort_col, edit_col, resize_col, resize_start_x, resize_start_w, vbar_grab_y, hbar_grab_x, last_vis_rows, last_click_col;
    i64 scroll_row, cur_row, sel_row, edit_row, last_click_row;
    b32 sort_desc, editing, selecting, dragging_vbar, dragging_hbar, initialized;
    f64 last_click_t;
    f32 font_px;
    TextBox edit_box;
} WGridState;
enum {
    WGRID_MIN_COL = 52, WGRID_MAX_COL = 480, WGRID_DEF_COL = 116, WGRID_AFIT_MAX = 280,
    WGRID_AFIT_N = 48, WGRID_GUT_DP = 44, WGRID_GUT_MIN = 32, WGRID_GUT_DIG = 3,
    WGRID_PAD_MIN = 4, WGRID_RESIZE_PX = 4, WGRID_SORT_MIN = 12, WGRID_DIRTY_W = 3,
    WGRID_SEL_BDR = 2, WGRID_SB_MIN = 10, WGRID_SB_PAD = 2, WGRID_THUMB_MIN = 20,
    WGRID_ZEBRA_A = 12, WGRID_SEL_A = 52, WGRID_HDR_A = 24, WGRID_DIRTY_A = 34,
    WGRID_NULL_A = 26, WGRID_WHEEL_N = 3, WGRID_HSCR_MIN = 32, WGRID_PAGE_MIN = 4,
    WGRID_DEC = 10, WGRID_ALPHA = 26, WGRID_ACAP = 16, WGRID_ECAP = 256,
    WGRID_DIV_ROW = -2, WGRID_TRI_PX = 4,
};
static const f32 WGRID_FONT_DP = 13.0f, WGRID_LPAD_DP = 6.0f, WGRID_HPAD_DP = 4.0f;
static const f32 WGRID_PAD_DP = 8.0f, WGRID_SORT_DP = 14.0f, WGRID_SB_DP = 12.0f, WGRID_HSCR_DP = 48.0f;
static const f64 WGRID_DBL_SEC = 0.42;

static inline Color wgrid_a(Color c, u8 a) { return rgba(c.r, c.g, c.b, a); }
static inline i64 wgrid_rows(const WGridModel *m) { return (m && m->row_count) ? i64_max(0, m->row_count(m->ctx)) : 0; }
static inline i32 wgrid_cols(const WGridModel *m) { return (m && m->col_count) ? i32_clamp(0, m->col_count(m->ctx), WGRID_MAX_COLS) : 0; }
static inline void wgrid_br_bdr(SwCanvas *c, Rect r, Color col) {
    draw_rect_fill(c, rect_get_bottom(r, 1), col);
    draw_rect_fill(c, rect_get_right(r, 1), col);
}
static inline Str wgrid_col_label(const WGridModel *m, i32 col, Arena *a, char *fb, isize cap) {
    Str s = (m && m->col_name && a) ? m->col_name(m->ctx, col, a) : STR_EMPTY;
    if (s.len > 0 || !fb || cap < 2) return s;
    char tmp[WGRID_ACAP];
    i32 n = 0, v = i32_max(0, col);
    for (; n < WGRID_ACAP - 1 && v >= 0; v = v / WGRID_ALPHA - 1) tmp[n++] = (char)('A' + (v % WGRID_ALPHA));
    i32 on = i32_min(n, (i32)cap - 1);
    for (i32 i = 0; i < on; ++i) fb[i] = tmp[n - 1 - i];
    fb[on] = 0;
    return str_make(fb, on);
}
static inline b32 wgrid_is_num(Str s) {
    s = str_trim(s);
    if (s.len <= 0) return 0;
    b32 any = 0, dot = 0;
    for (isize i = (s.data[0] == '-' || s.data[0] == '+') ? 1 : 0; i < s.len; ++i) {
        if (ascii_is_digit(s.data[i])) any = 1;
        else if (s.data[i] == '.' && !dot) dot = 1;
        else return 0;
    }
    return any;
}
static inline i32 wgrid_hit_col(const WGridState *gs, i32 ncols, i32 x0, i32 mx, b32 div) {
    i32 x = x0, lim = i32_min(ncols, gs->col_width_count);
    for (i32 c = 0; c < lim; ++c) {
        i32 w = gs->col_widths[c];
        if (div ? (i32_abs(mx - (x + w)) <= WGRID_RESIZE_PX) : (mx >= x && mx < x + w)) return c;
        x += w;
    }
    return IDX_NONE;
}
static void w_grid_state_init(WGridState *gs) {
    if (!gs) return;
    mem_zero(gs, sizeof(*gs));
    gs->sort_col = gs->resize_col = gs->last_click_col = IDX_NONE;
    gs->last_click_row = IDX_NONE;
    gs->initialized = 1;
}
static i32 wgrid_measure_col(const WGridModel *m, const WGridState *gs, Arena *a, i32 col, i32 fpx, f32 z, i32 max_w) {
    i32 pad_x = ui_sc(z, WGRID_PAD_DP, WGRID_PAD_MIN), min_w = ui_sc(z, (f32)WGRID_MIN_COL, WGRID_MIN_COL), best = min_w;
    ArenaTemp t0 = arena_temp_begin(a);
    char ab[WGRID_ACAP];
    i32 hw = os_text_width(OS_FONT_BOLD, fpx, wgrid_col_label(m, col, a, ab, (isize)sizeof(ab))) + pad_x * 2 + ui_sc(z, WGRID_SORT_DP, WGRID_SORT_MIN);
    if (m->col_is_pk && m->col_is_pk(m->ctx, col)) hw += os_text_width(OS_FONT_BOLD, fpx, STR("* "));
    best = i32_max(best, hw);
    arena_temp_end(t0);
    i64 total = wgrid_rows(m), sr = (total > 0) ? i64_clamp(0, gs->scroll_row, total - 1) : 0;
    for (i64 r = sr; r < i64_min(total, sr + (i64)WGRID_AFIT_N) && best < max_w; ++r) {
        ArenaTemp rt = arena_temp_begin(a);
        b32 is_n = 0, is_d = 0;
        Str txt = m->cell_text ? m->cell_text(m->ctx, r, col, a, &is_n, &is_d) : STR_EMPTY;
        best = i32_max(best, os_text_width(is_n ? OS_FONT_ITALIC : OS_FONT_MONO, fpx, is_n ? STR("NULL") : txt) + pad_x * 2);
        arena_temp_end(rt);
    }
    return i32_clamp(min_w, best, max_w);
}
static void w_grid_auto_fit(WGridState *gs, const WGridModel *m, Arena *scratch, i32 fpx, f32 scale) {
    if (!gs || !m) return;
    f32 z = (scale > 0.0f) ? scale : 1.0f;
    gs->col_width_count = wgrid_cols(m);
    i32 max_w = ui_sc(z, (f32)WGRID_AFIT_MAX, WGRID_AFIT_MAX);
    ArenaTemp tmp = scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
    for (i32 c = 0; c < gs->col_width_count; ++c) gs->col_widths[c] = wgrid_measure_col(m, gs, scratch ? scratch : tmp.arena, c, fpx, z, max_w);
    if (!scratch) scratch_end(tmp);
}
static inline b32 wgrid_begin_edit(const WGridModel *m, WGridState *gs, i64 row, i32 col, Arena *scratch) {
    if (!m || !m->on_commit_edit || row < 0 || col < 0 || (m->can_edit && !m->can_edit(m->ctx, row, col))) return 0;
    ArenaTemp tmp = scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
    b32 is_n = 0, is_d = 0;
    Str cur = m->cell_text ? m->cell_text(m->ctx, row, col, scratch ? scratch : tmp.arena, &is_n, &is_d) : STR_EMPTY;
    textbox_set(&gs->edit_box, is_n ? STR_EMPTY : cur);
    textbox_select_all(&gs->edit_box);
    if (!scratch) scratch_end(tmp);
    gs->editing = 1;
    gs->edit_row = row;
    gs->edit_col = col;
    return 1;
}
static inline b32 wgrid_commit_edit(const WGridModel *m, WGridState *gs) {
    if (!gs || !gs->editing) return 0;
    gs->editing = 0;
    return (m && m->on_commit_edit) ? m->on_commit_edit(m->ctx, gs->edit_row, gs->edit_col, textbox_str(&gs->edit_box)) : 0;
}
static b32 wgrid_draw_sbar(const UiFrame *uf, Rect bar, b32 horiz, f64 ratio, f64 pos,
                           b32 active, b32 *dragging, i32 *grab, f64 *out_frac) {
    b32 moved = 0;
    if (bar.w <= 0 || bar.h <= 0) return 0;
    UI_VERIFY_SCOPE_BEGIN(uf->c, UI_WT_SCROLLBAR, UI_WK_INTERACTIVE, horiz ? STR("grid_hbar") : STR("grid_vbar"), bar, UI_WF_ENABLED, "base/base_ui.h", __FILE__, __LINE__);
    draw_rect_fill(uf->c, bar, uf->style->scroll_track);
    if (active) {
        i32 span = horiz ? bar.w : bar.h, th = i32_clamp(i32_min(span, WGRID_THUMB_MIN), (i32)((f64)span * f64_clamp(0.0, ratio, 1.0) + 0.5), span);
        i32 trv = i32_max(1, span - th), tp = (i32)(f64_clamp(0.0, pos, 1.0) * (f64)trv + 0.5);
        b32 over = uf->allow_input && ui_region_contains(bar, uf->inp->mouse_x, uf->inp->mouse_y);
        i32 mpos = horiz ? (uf->inp->mouse_x - bar.x) : (uf->inp->mouse_y - bar.y);
        if (over && uf->inp->btn_pressed[OS_MBTN_LEFT]) {
            *dragging = 1;
            *grab = (mpos >= tp && mpos < tp + th) ? (mpos - tp) : (th / 2);
        }
        if (!uf->inp->btn_down[OS_MBTN_LEFT]) *dragging = 0;
        else if (*dragging) {
            tp = i32_clamp(0, mpos - *grab, trv);
            moved = 1;
            *out_frac = (f64)tp / (f64)trv;
        }
        if ((over || *dragging) && uf->cursor) *uf->cursor = OS_CURSOR_HAND;
        Color tc = *dragging ? uf->style->accent_bg : (over ? uf->style->scroll_thumb_hot : uf->style->scroll_thumb);
        draw_rect_fill(uf->c, horiz ? rect_make(bar.x + tp, bar.y + WGRID_SB_PAD, th, i32_max(2, bar.h - WGRID_SB_PAD * 2))
                                    : rect_make(bar.x + WGRID_SB_PAD, bar.y + tp, i32_max(2, bar.w - WGRID_SB_PAD * 2), th), tc);
    } else *dragging = 0;
    UI_VERIFY_SCOPE_END(uf->c);
    return moved;
}

static void wgrid_set_sel(WGridState *gs, i64 r, i32 c, b32 keep_anchor) {
    gs->cur_row = r;
    gs->cur_col = c;
    if (!keep_anchor) {
        gs->sel_row = r;
        gs->sel_col = c;
    }
}
static b32 w_grid_handle_keys(const WGridModel *m, WGridState *gs, const OS_Input *inp, Arena *scratch, b32 *out_redraw) {
    if (!m || !gs || !inp || inp->ime_active) return 0;
    i64 rows = wgrid_rows(m);
    i32 cols = wgrid_cols(m);
    if (rows <= 0 || cols <= 0) return 0;
    if (gs->editing) {
        for (isize i = 0; i < inp->key_count; ++i) {
            if (inp->keys[i].key == OS_KEY_ESCAPE) {
                gs->editing = 0;
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
        }
        b32 sub = 0;
        ArenaTemp tmp = scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
        b32 ch = textbox_handle_input(&gs->edit_box, inp, scratch ? scratch : tmp.arena, &sub);
        if (!scratch) scratch_end(tmp);
        if (sub) (void)wgrid_commit_edit(m, gs);
        if ((ch || sub) && out_redraw) *out_redraw = 1;
        return (ch || sub) ? 1 : 0;
    }
    i32 vis = i32_max(WGRID_PAGE_MIN, gs->last_vis_rows);
    b32 changed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        b32 sh = (inp->keys[i].mods & OS_MOD_SHIFT) != 0u, ct = (inp->keys[i].mods & OS_MOD_CTRL) != 0u;
        if (k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) {
            i64 step = (k == OS_KEY_UP) ? -1 : (k == OS_KEY_DOWN) ? 1 : (k == OS_KEY_PAGE_UP) ? -(i64)vis : (i64)vis;
            wgrid_set_sel(gs, i64_clamp(0, gs->cur_row + step, rows - 1), gs->cur_col, sh);
            if (gs->cur_row < gs->scroll_row) gs->scroll_row = gs->cur_row;
            else if (gs->cur_row >= gs->scroll_row + (i64)vis) gs->scroll_row = gs->cur_row - (i64)vis + 1;
            changed = 1;
        } else if (k == OS_KEY_LEFT || k == OS_KEY_RIGHT || k == OS_KEY_TAB) {
            i32 nc = i32_clamp(0, gs->cur_col + ((k == OS_KEY_LEFT || (k == OS_KEY_TAB && sh)) ? -1 : 1), cols - 1);
            wgrid_set_sel(gs, gs->cur_row, nc, sh && k != OS_KEY_TAB);
            changed = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            wgrid_set_sel(gs, ct ? ((k == OS_KEY_HOME) ? 0 : (rows - 1)) : gs->cur_row, (k == OS_KEY_HOME) ? 0 : (cols - 1), sh);
            changed = 1;
        } else if (k == OS_KEY_F2 || k == OS_KEY_RETURN) {
            changed |= wgrid_begin_edit(m, gs, gs->cur_row, gs->cur_col, scratch);
        } else if (ct && k == OS_KEY_C && m->cell_text) {
            ArenaTemp tmp = scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
            b32 is_n = 0, is_d = 0;
            Str txt = m->cell_text(m->ctx, gs->cur_row, gs->cur_col, scratch ? scratch : tmp.arena, &is_n, &is_d);
            os_clipboard_set(is_n ? STR("NULL") : txt);
            if (!scratch) scratch_end(tmp);
            changed = 1;
        }
    }
    if (changed && out_redraw) *out_redraw = 1;
    return changed;
}

static void w_grid_draw(UiFrame *f, const UiStyle *st, const WGridModel *m, WGridState *gs, Rect r, Arena *scratch) {
    if (!f || !f->c || !m || !gs || r.w <= 0 || r.h <= 0) return;
    if (!gs->initialized) w_grid_state_init(gs);
    UiFrame uf = *f;
    if (st) uf.style = st;
    const UiStyle *us = uf.style;
    f32 z = (uf.scale > 0.0f) ? uf.scale : 1.0f;
    i32 fpx = ui_font_px(z, (gs->font_px > 0.0f) ? gs->font_px : WGRID_FONT_DP);
    if (gs->col_width_count != wgrid_cols(m)) w_grid_auto_fit(gs, m, scratch, fpx, z);
    ArenaTemp tmp = scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
    Arena *a = scratch ? scratch : tmp.arena;

    OS_FontMetrics fmb = os_font_metrics(OS_FONT_BOLD, fpx), fmm = os_font_metrics(OS_FONT_MONO, fpx);
    i32 row_h = i32_max(1, fmm.line_height + ui_sc(z, WGRID_LPAD_DP, WGRID_PAD_MIN)), hdr_h = row_h + ui_sc(z, WGRID_HPAD_DP, 2);
    i32 pad_x = ui_sc(z, WGRID_PAD_DP, WGRID_PAD_MIN), sb_w = ui_sc(z, WGRID_SB_DP, WGRID_SB_MIN), ncols = wgrid_cols(m);
    i64 total_rows = wgrid_rows(m);
    i32 digs = 1, total_cols_w = 0, def_w = ui_sc(z, (f32)WGRID_DEF_COL, WGRID_MIN_COL);
    for (i64 v = i64_max(1, total_rows); v >= WGRID_DEC; v /= WGRID_DEC) digs++;
    i32 gutter_w = i32_max(ui_sc(z, (f32)WGRID_GUT_DP, WGRID_GUT_MIN), i32_max(digs, WGRID_GUT_DIG) * i32_max(WGRID_PAD_MIN, os_text_width(OS_FONT_MONO, fpx, STR("0"))) + pad_x * 2);
    for (i32 c = 0; c < ncols; ++c) total_cols_w += (c < gs->col_width_count && gs->col_widths[c] > 0) ? gs->col_widths[c] : def_w;

    Rect rem = r, vbar_r = rect_cut_right(&rem, sb_w), hbar_r = rect_make(0, 0, 0, 0);
    b32 show_hbar = (rem.h > hdr_h + sb_w * 2 && (gs->scroll_x > 0 || total_cols_w > i32_max(1, rem.w - gutter_w))) ? 1 : 0;
    if (show_hbar) hbar_r = rect_cut_bottom(&rem, sb_w);
    Rect grid_r = rem, top_r = rect_cut_top(&rem, hdr_h), corner_r = rect_cut_left(&top_r, gutter_w), hdr_r = top_r;
    Rect gutter_r = rect_cut_left(&rem, gutter_w), body_r = rem;
    i32 vis_rows = i32_max(1, body_r.h / row_h), max_sx = i32_max(0, total_cols_w - body_r.w);
    i64 max_sr = i64_max(0, total_rows - (i64)vis_rows);
    gs->last_vis_rows = vis_rows;
    gs->scroll_row = i64_clamp(0, gs->scroll_row, max_sr);
    gs->scroll_x = i32_clamp(0, gs->scroll_x, max_sx);
    ui_surface_begin(uf.c, STR("w_grid"), r, UI_WF_NONE);
    f64 vf = 0.0, hf = 0.0;
    b32 redraw = wgrid_draw_sbar(&uf, vbar_r, 0, (f64)vis_rows / (f64)i64_max(1, total_rows), max_sr > 0 ? ((f64)gs->scroll_row / (f64)max_sr) : 0.0, max_sr > 0, &gs->dragging_vbar, &gs->vbar_grab_y, &vf);
    if (redraw) gs->scroll_row = i64_clamp(0, (i64)(vf * (f64)max_sr + 0.5), max_sr);
    if (show_hbar) {
        if (wgrid_draw_sbar(&uf, hbar_r, 1, (f64)i32_max(1, body_r.w) / (f64)i32_max(1, total_cols_w), max_sx > 0 ? ((f64)gs->scroll_x / (f64)max_sx) : 0.0, max_sx > 0, &gs->dragging_hbar, &gs->hbar_grab_x, &hf)) {
            gs->scroll_x = i32_clamp(0, (i32)(hf * (f64)max_sx + 0.5), max_sx);
            redraw = 1;
        }
    } else gs->dragging_hbar = 0;
    UI_VERIFY_SCOPE_BEGIN(uf.c, UI_WT_LIST_ROW, UI_WK_INTERACTIVE, STR("grid_body"), grid_r, UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, "base/base_ui.h", __FILE__, __LINE__);
    const OS_Input *inp = uf.inp;
    i32 mx = inp->mouse_x, my = inp->mouse_y, hover_div = IDX_NONE;
    b32 hot = uf.allow_input && ui_region_contains(grid_r, mx, my);
    if (hot && f32_abs(inp->scroll_y) > OS_SCROLL_EPS && max_sr > 0) {
        i64 d = (i64)(-inp->scroll_y * (f32)WGRID_WHEEL_N);
        gs->scroll_row = i64_clamp(0, gs->scroll_row + ((d != 0) ? d : ((inp->scroll_y > 0.0f) ? -1 : 1)), max_sr);
        redraw = 1;
    }
    if (hot && f32_abs(inp->scroll_x) > OS_SCROLL_EPS && max_sx > 0) {
        gs->scroll_x = i32_clamp(0, gs->scroll_x + (i32)(-inp->scroll_x * (f32)ui_sc(z, WGRID_HSCR_DP, WGRID_HSCR_MIN)), max_sx);
        redraw = 1;
    }
    if (gs->resize_col >= 0) {
        hover_div = gs->resize_col;
        if (uf.cursor) *uf.cursor = OS_CURSOR_EW;
        if (!inp->btn_down[OS_MBTN_LEFT]) gs->resize_col = IDX_NONE;
        else {
            gs->col_widths[gs->resize_col] = i32_clamp(ui_sc(z, (f32)WGRID_MIN_COL, WGRID_MIN_COL), gs->resize_start_w + (mx - gs->resize_start_x), ui_sc(z, (f32)WGRID_MAX_COL, WGRID_MAX_COL));
            redraw = 1;
        }
    } else if (hot && ui_region_contains(hdr_r, mx, my)) {
        hover_div = wgrid_hit_col(gs, ncols, hdr_r.x - gs->scroll_x, mx, 1);
        i32 hc = (hover_div < 0) ? wgrid_hit_col(gs, ncols, hdr_r.x - gs->scroll_x, mx, 0) : IDX_NONE;
        if (hover_div >= 0 && uf.cursor) *uf.cursor = OS_CURSOR_EW;
        else if (hc >= 0 && m->on_sort_col && uf.cursor) *uf.cursor = OS_CURSOR_HAND;
        if (hover_div >= 0 && inp->btn_pressed[OS_MBTN_LEFT]) {
            f64 now = os_now_sec();
            if (gs->last_click_row == WGRID_DIV_ROW && gs->last_click_col == hover_div && (now - gs->last_click_t) <= WGRID_DBL_SEC) {
                gs->col_widths[hover_div] = wgrid_measure_col(m, gs, a, hover_div, fpx, z, ui_sc(z, (f32)WGRID_AFIT_MAX, WGRID_AFIT_MAX));
                gs->last_click_row = IDX_NONE;
            } else {
                gs->resize_col = gs->last_click_col = hover_div;
                gs->resize_start_x = mx;
                gs->resize_start_w = gs->col_widths[hover_div];
                gs->last_click_row = WGRID_DIV_ROW;
                gs->last_click_t = now;
            }
            redraw = 1;
        } else if (hc >= 0 && m->on_sort_col && inp->btn_pressed[OS_MBTN_LEFT]) {
            gs->sort_desc = (gs->sort_col == hc) ? !gs->sort_desc : 0;
            gs->sort_col = hc;
            m->on_sort_col(m->ctx, hc, gs->sort_desc);
            redraw = 1;
        }
    } else if (hot && ui_region_contains(body_r, mx, my) && total_rows > 0 && ncols > 0) {
        i64 hr = gs->scroll_row + (i64)((my - body_r.y) / row_h);
        i32 hc = wgrid_hit_col(gs, ncols, body_r.x - gs->scroll_x, mx, 0);
        if (hr >= 0 && hr < total_rows && hc >= 0 && hc < ncols) {
            if (inp->btn_pressed[OS_MBTN_LEFT] && !(gs->editing && hr == gs->edit_row && hc == gs->edit_col)) {
                (void)wgrid_commit_edit(m, gs);
                f64 now = os_now_sec();
                if (gs->last_click_row == hr && gs->last_click_col == hc && (now - gs->last_click_t) <= WGRID_DBL_SEC && wgrid_begin_edit(m, gs, hr, hc, a)) gs->last_click_row = IDX_NONE;
                else {
                    wgrid_set_sel(gs, hr, hc, (inp->mods & OS_MOD_SHIFT) != 0u);
                    gs->selecting = 1;
                    gs->last_click_row = hr;
                    gs->last_click_col = hc;
                    gs->last_click_t = now;
                }
                if (m->on_cell_click) m->on_cell_click(m->ctx, hr, hc, 0);
                redraw = 1;
            } else if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                (void)wgrid_commit_edit(m, gs);
                wgrid_set_sel(gs, hr, hc, 0);
                if (m->on_cell_click) m->on_cell_click(m->ctx, hr, hc, 1);
                redraw = 1;
            }
        }
    }
    if (gs->selecting) {
        if (!inp->btn_down[OS_MBTN_LEFT]) gs->selecting = 0;
        else if (total_rows > 0 && ncols > 0) {
            gs->cur_row = i64_clamp(0, gs->scroll_row + (i64)((i32_clamp(body_r.y, my, body_r.y + i32_max(0, body_r.h - 1)) - body_r.y) / row_h), total_rows - 1);
            i32 dc = wgrid_hit_col(gs, ncols, body_r.x - gs->scroll_x, i32_clamp(body_r.x, mx, body_r.x + i32_max(0, body_r.w - 1)), 0);
            if (dc >= 0) gs->cur_col = dc;
            redraw = 1;
        }
    }
    draw_rect_fill(uf.c, grid_r, us->input_bg);
    draw_rect_fill(uf.c, corner_r, us->panel_bg);
    draw_text(uf.c, OS_FONT_BOLD, fpx, corner_r.x + (corner_r.w - os_text_width(OS_FONT_BOLD, fpx, STR("#"))) / 2, corner_r.y + (corner_r.h - fmb.line_height) / 2, STR("#"), us->muted);
    wgrid_br_bdr(uf.c, corner_r, us->panel_border);
    i64 mr = i64_max(0, total_rows - 1), r0 = i64_min(i64_clamp(0, gs->sel_row, mr), i64_clamp(0, gs->cur_row, mr)), r1 = i64_max(i64_clamp(0, gs->sel_row, mr), i64_clamp(0, gs->cur_row, mr));
    i32 mc = i32_max(0, ncols - 1), c0 = i32_min(i32_clamp(0, gs->sel_col, mc), i32_clamp(0, gs->cur_col, mc)), c1 = i32_max(i32_clamp(0, gs->sel_col, mc), i32_clamp(0, gs->cur_col, mc));
    draw_rect_fill(uf.c, hdr_r, us->panel_bg);
    canvas_push_clip(uf.c, hdr_r);
    i32 hx = hdr_r.x - gs->scroll_x, sort_w = ui_sc(z, WGRID_SORT_DP, WGRID_SORT_MIN);
    for (i32 col = 0; col < ncols && col < gs->col_width_count; ++col) {
        Rect hr = rect_make(hx, hdr_r.y, gs->col_widths[col], hdr_r.h);
        hx += hr.w;
        if (hr.x + hr.w <= hdr_r.x) continue;
        if (hr.x >= hdr_r.x + hdr_r.w) break;
        if (col == gs->sort_col || (total_rows > 0 && col >= c0 && col <= c1)) draw_rect_fill(uf.c, hr, wgrid_a(us->accent_bg, WGRID_HDR_A));
        b32 is_pk = (m->col_is_pk && m->col_is_pk(m->ctx, col)) ? 1 : 0, sh_s = (col == gs->sort_col && m->on_sort_col) ? 1 : 0;
        i32 tx = hr.x + pad_x, ty = hr.y + (hr.h - fmb.line_height) / 2, av = i32_max(0, hr.w - pad_x * 2 - (sh_s ? sort_w : 0));
        canvas_push_clip(uf.c, hr);
        if (is_pk && av > 0) {
            i32 pkw = os_text_width(OS_FONT_BOLD, fpx, STR("* "));
            draw_text(uf.c, OS_FONT_BOLD, fpx, tx, ty, STR("*"), us->accent_bg);
            tx += pkw;
            av = i32_max(0, av - pkw);
        }
        char ab[WGRID_ACAP], eb[WGRID_ECAP];
        Str fit = ui_ellipsize_text(wgrid_col_label(m, col, a, ab, (isize)sizeof(ab)), OS_FONT_BOLD, fpx, av, eb, (isize)sizeof(eb));
        if (fit.len > 0) draw_text(uf.c, OS_FONT_BOLD, fpx, tx, ty, fit, us->text);
        canvas_pop_clip(uf.c);
        if (sh_s) {
            f32 scx = (f32)(hr.x + hr.w - sort_w / 2 - pad_x / 2), scy = (f32)(hr.y + hr.h / 2), hs = (f32)WGRID_TRI_PX;
            if (gs->sort_desc) draw_tri_aa(uf.c, scx - hs, scy - hs * 0.5f, scx + hs, scy - hs * 0.5f, scx, scy + hs * 0.5f, us->accent_bg);
            else draw_tri_aa(uf.c, scx - hs, scy + hs * 0.5f, scx + hs, scy + hs * 0.5f, scx, scy - hs * 0.5f, us->accent_bg);
        }
        draw_rect_fill(uf.c, rect_make(hr.x + hr.w - 1, hr.y, (col == hover_div) ? WGRID_SEL_BDR : 1, hr.h), (col == hover_div) ? us->accent_bg : us->panel_border);
    }
    draw_rect_fill(uf.c, rect_get_bottom(hdr_r, 1), us->panel_border);
    canvas_pop_clip(uf.c);
    draw_rect_fill(uf.c, gutter_r, us->panel_bg);
    draw_rect_fill(uf.c, rect_get_right(gutter_r, 1), us->panel_border);
    Color zc = wgrid_a(us->text, WGRID_ZEBRA_A), sc = wgrid_a(us->accent_bg, WGRID_SEL_A), dc = wgrid_a(us->accent_bg, WGRID_DIRTY_A), nc = wgrid_a(us->muted, WGRID_NULL_A);
    for (i64 vi = 0; vi <= (i64)vis_rows && gs->scroll_row + vi < total_rows; ++vi) {
        i64 ri = gs->scroll_row + vi;
        i32 ry = body_r.y + (i32)vi * row_h;
        if (ry >= body_r.y + body_r.h) break;
        Rect gr = rect_make(gutter_r.x, ry, gutter_r.w, row_h);
        canvas_push_clip(uf.c, gutter_r);
        if (ri >= r0 && ri <= r1) draw_rect_fill(uf.c, gr, wgrid_a(us->accent_bg, WGRID_HDR_A));
        Str ns = str_fmt(a, "%lld", ri + 1);
        draw_text(uf.c, OS_FONT_MONO, fpx, gr.x + gr.w - pad_x - os_text_width(OS_FONT_MONO, fpx, ns), gr.y + (gr.h - fmm.line_height) / 2, ns, (ri == gs->cur_row) ? us->text : us->muted);
        wgrid_br_bdr(uf.c, gr, us->panel_border);
        canvas_pop_clip(uf.c);
        canvas_push_clip(uf.c, body_r);
        if ((ri & 1) != 0) draw_rect_fill(uf.c, rect_make(body_r.x, ry, body_r.w, row_h), zc);
        i32 cx = body_r.x - gs->scroll_x;
        for (i32 col = 0; col < ncols && col < gs->col_width_count; ++col) {
            Rect cr = rect_make(cx, ry, gs->col_widths[col], row_h);
            cx += cr.w;
            if (cr.x + cr.w <= body_r.x) continue;
            if (cr.x >= body_r.x + body_r.w) break;
            ArenaTemp ct = arena_temp_begin(a);
            b32 is_n = 0, is_d = 0;
            Str cs = m->cell_text ? m->cell_text(m->ctx, ri, col, a, &is_n, &is_d) : STR_EMPTY;
            if (is_d) {
                draw_rect_fill(uf.c, cr, dc);
                draw_rect_fill(uf.c, rect_get_left(cr, WGRID_DIRTY_W), us->accent_bg);
            }
            if (ri >= r0 && ri <= r1 && col >= c0 && col <= c1) draw_rect_fill(uf.c, cr, sc);
            wgrid_br_bdr(uf.c, cr, us->panel_border);
            if (gs->editing && gs->edit_row == ri && gs->edit_col == col) (void)ui_textbox(&uf, cr, &gs->edit_box, STR_EMPTY, 1);
            else {
                OS_FontStyle fst = is_n ? OS_FONT_ITALIC : OS_FONT_MONO;
                char eb[WGRID_ECAP];
                Str fit = ui_ellipsize_text(is_n ? STR("NULL") : cs, fst, fpx, i32_max(0, cr.w - pad_x * 2), eb, (isize)sizeof(eb));
                if (fit.len > 0) {
                    u8 al = m->col_align ? m->col_align(m->ctx, col) : WGRID_ALIGN_AUTO;
                    if (al == WGRID_ALIGN_AUTO) al = (!is_n && wgrid_is_num(cs)) ? WGRID_ALIGN_RIGHT : WGRID_ALIGN_LEFT;
                    i32 tw = os_text_width(fst, fpx, fit);
                    i32 tx = (al == WGRID_ALIGN_RIGHT) ? i32_max(cr.x + pad_x, cr.x + cr.w - pad_x - tw)
                           : (al == WGRID_ALIGN_CENTER) ? i32_max(cr.x + pad_x, cr.x + (cr.w - tw) / 2) : (cr.x + pad_x);
                    canvas_push_clip(uf.c, cr);
                    if (is_n) draw_rect_fill(uf.c, rect_make(i32_max(cr.x + 1, tx - WGRID_PAD_MIN), cr.y + WGRID_SB_PAD, i32_min(cr.w - 2, tw + WGRID_PAD_MIN * 2), i32_max(1, cr.h - WGRID_SB_PAD * 2)), nc);
                    draw_text(uf.c, fst, fpx, tx, cr.y + (cr.h - fmm.line_height) / 2, fit, is_n ? us->muted : us->text);
                    canvas_pop_clip(uf.c);
                }
                if (ri == gs->cur_row && col == gs->cur_col) draw_rect_outline(uf.c, cr, us->accent_bg, WGRID_SEL_BDR);
            }
            arena_temp_end(ct);
        }
        canvas_pop_clip(uf.c);
    }
    draw_rect_outline(uf.c, grid_r, us->panel_border, 1);
    UI_VERIFY_SCOPE_END(uf.c);
    ui_surface_end(uf.c);
    if (!scratch) scratch_end(tmp);
    if (redraw && uf.needs_redraw) *uf.needs_redraw = 1;
}
