#pragma once

/* app/note_grid_model.h — Reusable Virtualized Data Grid Primitive (Pure C11).
 * Vtable-driven O(visible_rows) virtual data grid sharing app/note_tbl_common.h for CSV/TSV,
 * SQLite Workbench (VIEW_SQLITE), and plugin tabular views. Zero libc/POSIX, Win64 stack safe. */

#include "app/note_ui.h"
#include "app/note_tbl_common.h"

enum {
    NGRID_MIN_COL_W_DP = 52, NGRID_MAX_COL_W_DP = 520, NGRID_DEF_COL_W_DP = 120,
    NGRID_AFIT_MAX_W_DP = 320, NGRID_AFIT_SAMPLE_ROWS = 64, NGRID_GUTTER_W_DP = 46,
    NGRID_GUTTER_MIN_W = 34, NGRID_GUTTER_PAD_X_DP = 8, NGRID_GUTTER_PAD_MIN = 4,
    NGRID_GUTTER_MIN_DIGS = 3, NGRID_HDR_EXTRA_DP = 4, NGRID_HDR_EXTRA_MIN = 2,
    NGRID_CELL_PAD_X_DP = 8, NGRID_CELL_PAD_MIN = 4, NGRID_RESIZE_HIT_PX = 4,
    NGRID_SORT_IND_W_DP = 14, NGRID_SORT_IND_MIN = 10, NGRID_SORT_ZONE_DP = 22,
    NGRID_SORT_ZONE_MIN = 18, NGRID_PK_GAP_DP = 4, NGRID_PK_GAP_MIN = 2,
    NGRID_NULL_PAD_X_DP = 4, NGRID_NULL_PAD_Y_DP = 2, NGRID_NULL_PAD_MIN = 2,
    NGRID_DIRTY_BAR_W = 3, NGRID_STRIPE_H = 2, NGRID_DIV_HOVER_W = 2,
    NGRID_ZEBRA_ALPHA = 14, NGRID_SEL_ALPHA = 56, NGRID_HDR_HL_ALPHA = 26,
    NGRID_GUT_SEL_ALPHA = 36, NGRID_COL_TINT_ALPHA = 20, NGRID_DIRTY_BG_ALPHA = 36,
    NGRID_NULL_BG_ALPHA = 24, NGRID_MIN_PAGE_ROWS = 4, NGRID_WHEEL_ROWS = 3,
    NGRID_HSCROLL_STEP_DP = 48, NGRID_HSCROLL_STEP_MIN = 24, NGRID_FONT_PX_MIN = 8,
    NGRID_FONT_PX_MAX = 72, NGRID_LINE_PAD_Y = 4, NGRID_SBAR_MIN_W = 8,
    NGRID_DEC_BASE = 10, NGRID_MIN_DIGIT_W = 6, NGRID_DBLCLK_DIV_ROW = -2,
    NGRID_CSV_MAX_BYTES = 64 * 1024 * 1024, NGRID_COPY_MAX_BYTES = 16 * 1024 * 1024,
};

static const f32 NGRID_HALF_ROUND = 0.5f, NGRID_MIN_DPI = 0.5f, NGRID_SMOOTH_SCROLL_DP = 44.0f;
static const f64 NGRID_DBLCLK_SEC = 0.45, NGRID_HALF_F64 = 0.5;

typedef struct NoteGridModel NoteGridModel;
struct NoteGridModel {
    void *ctx;
    i64  (*row_count)(void *ctx);
    i32  (*col_count)(void *ctx);
    Str  (*col_name)(void *ctx, i32 col, Arena *a);
    u8   (*col_align)(void *ctx, i32 col); /* 0=auto, 1=left, 2=center, 3=right */
    b32  (*col_is_pk)(void *ctx, i32 col);
    Str  (*cell_text)(void *ctx, i64 row, i32 col, Arena *a, b32 *out_is_null, b32 *out_is_dirty);
    b32  (*can_edit)(void *ctx, i64 row, i32 col);
    b32  (*on_commit_edit)(void *ctx, i64 row, i32 col, Str new_val);
    void (*on_sort_col)(void *ctx, i32 col, b32 desc);
    void (*on_header_click)(void *ctx, i32 col, b32 right_click, i32 mx, i32 my);
    void (*on_cell_rclick)(void *ctx, i64 row, i32 col, i32 mx, i32 my);
};

typedef struct {
    i32     col_widths[NOTE_TBL_MAX_COLS];
    u8      col_manual[NOTE_TBL_MAX_COLS];
    i32     col_width_count, scroll_x, cur_col, sel_col, sort_col, col_selected, edit_col;
    i32     resize_col, resize_start_x, resize_start_w, vbar_grab_y, hbar_grab_x, last_click_col, last_vis_rows;
    i64     scroll_row, cur_row, sel_row, edit_row, last_click_row;
    b32     selecting, sort_desc, editing, dragging_vbar, dragging_hbar;
    f32     scroll_rem_px;
    f64     last_click_t;
    u64     layout_gen;
    Rect    last_area;
    TextBox edit_box;
} NoteGridState;

typedef struct {
    Rect vbar_r, hbar_r, grid_r, corner_r, hdr_r, gutter_r, body_r;
    i32  fpx, row_h, hdr_h, gutter_w, cell_pad_x, sb_w, ncols, total_cols_w, vis_body_rows, max_scroll_x;
    i64  total_rows, max_scroll_row;
    b32  show_hbar;
} NoteGridGeom;

/* ---- Core Accessors, State & Column Auto-Fit ---- */

static inline Color ngrid_alpha(Color c, u8 a) { return rgba(c.r, c.g, c.b, a); }
static inline i64 note_grid_rows(const NoteGridModel *m) { return (m && m->row_count) ? i64_max(0, m->row_count(m->ctx)) : 0; }
static inline i32 note_grid_cols(const NoteGridModel *m) { return (m && m->col_count) ? i32_clamp(0, m->col_count(m->ctx), NOTE_TBL_MAX_COLS) : 0; }
static inline b32 note_grid_can_edit_cell(const NoteGridModel *m, i64 r, i32 c) { return (m && m->on_commit_edit && r >= 0 && c >= 0) ? (m->can_edit ? m->can_edit(m->ctx, r, c) : 1) : 0; }
static inline f32 note_grid_dpi(const NoteApp *app) { return (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f; }
static inline i32 note_grid_font_px(const NoteApp *app) {
    i32 base = app ? i32_clamp(NOTE_FONT_SIZE_MIN, app->editor_font_size, NOTE_FONT_SIZE_MAX) : NOTE_FONT_SIZE_DEF;
    return i32_clamp(NGRID_FONT_PX_MIN, (i32)((f32)base * note_grid_dpi(app) + NGRID_HALF_ROUND), NGRID_FONT_PX_MAX);
}
static inline Str note_grid_col_label(const NoteGridModel *m, i32 col, Arena *a, char *fb, isize cap) {
    Str s = (m && m->col_name && a) ? m->col_name(m->ctx, col, a) : STR_EMPTY;
    return (s.len > 0) ? s : note_tbl_common_alpha_label(col, fb, cap);
}
static inline Str note_grid_query_cell(const NoteGridModel *m, i64 r, i32 c, Arena *a, b32 *is_null, b32 *is_dirty) {
    *is_null = *is_dirty = 0;
    return (m && m->cell_text) ? m->cell_text(m->ctx, r, c, a, is_null, is_dirty) : STR_EMPTY;
}
static inline void note_grid_state_init(NoteGridState *gs) {
    if (!gs) return;
    mem_zero(gs, sizeof(*gs));
    gs->sort_col = gs->col_selected = gs->resize_col = gs->last_click_col = IDX_NONE;
    gs->last_click_row = IDX_NONE;
}
static inline void note_grid_set_cursor(NoteGridState *gs, i64 row, i32 col, b32 extend_sel) {
    gs->cur_row = row;
    gs->cur_col = col;
    if (!extend_sel) {
        gs->sel_row = row;
        gs->sel_col = col;
    }
}
static inline void note_grid_select_all(NoteGridState *gs, i64 rows, i32 cols) {
    gs->col_selected = IDX_NONE;
    gs->sel_row = gs->sel_col = 0;
    gs->cur_row = i64_max(0, rows - 1);
    gs->cur_col = i32_max(0, cols - 1);
}
static inline void note_grid_sel_bounds(const NoteGridState *gs, i64 rows, i32 cols, i64 *r0, i32 *c0, i64 *r1, i32 *c1) {
    i64 mr = i64_max(0, rows - 1), ra = i64_clamp(0, gs->sel_row, mr), rb = i64_clamp(0, gs->cur_row, mr);
    i32 mc = i32_max(0, cols - 1), ca = i32_clamp(0, gs->sel_col, mc), cb = i32_clamp(0, gs->cur_col, mc);
    if (r0) *r0 = i64_min(ra, rb);
    if (r1) *r1 = i64_max(ra, rb);
    if (c0) *c0 = i32_min(ca, cb);
    if (c1) *c1 = i32_max(ca, cb);
}
static inline i32 note_grid_col_x(const NoteGridState *gs, i32 col) {
    i32 x = 0, lim = i32_min(col, i32_min(gs->col_width_count, NOTE_TBL_MAX_COLS));
    for (i32 i = 0; i < lim; ++i) x += gs->col_widths[i];
    return x;
}
static inline void note_grid_draw_br_borders(SwCanvas *c, Rect r, Color bot_c, Color right_c) {
    draw_rect_fill(c, rect_get_bottom(r, 1), bot_c);
    draw_rect_fill(c, rect_get_right(r, 1), right_c);
}
static inline void note_grid_mark_click(NoteGridState *gs, i64 row, i32 col, f64 t) {
    gs->last_click_row = row;
    gs->last_click_col = col;
    gs->last_click_t = t;
}
static inline void note_grid_clamp_state(NoteGridState *gs, i64 rows, i32 cols) {
    if (rows <= 0 || cols <= 0) {
        gs->cur_row = gs->sel_row = gs->scroll_row = 0;
        gs->cur_col = gs->sel_col = gs->scroll_x = gs->editing = 0;
    } else {
        i64 mr = rows - 1;
        i32 mc = cols - 1;
        gs->cur_row = i64_clamp(0, gs->cur_row, mr);
        gs->sel_row = i64_clamp(0, gs->sel_row, mr);
        gs->cur_col = i32_clamp(0, gs->cur_col, mc);
        gs->sel_col = i32_clamp(0, gs->sel_col, mc);
        if (gs->editing && (gs->edit_row < 0 || gs->edit_row > mr || gs->edit_col < 0 || gs->edit_col > mc)) gs->editing = 0;
    }
    if (gs->sort_col >= cols) gs->sort_col = IDX_NONE;
    if (gs->col_selected >= cols) gs->col_selected = IDX_NONE;
    if (gs->resize_col >= cols) gs->resize_col = IDX_NONE;
}
static i32 note_grid_measure_col(const NoteGridModel *m, const NoteGridState *gs, Arena *a, i32 col, i32 fpx, f32 dpi, i32 max_w) {
    f32 sc = (dpi > NGRID_MIN_DPI) ? dpi : 1.0f;
    i32 pad_x = ui_sc(sc, (f32)NGRID_CELL_PAD_X_DP, NGRID_CELL_PAD_MIN), sort_w = ui_sc(sc, (f32)NGRID_SORT_ZONE_DP, NGRID_SORT_ZONE_MIN);
    i32 min_w = ui_sc(sc, (f32)NGRID_MIN_COL_W_DP, NGRID_MIN_COL_W_DP), best_w = min_w;
    ArenaTemp tmp = arena_temp_begin(a);
    char abuf[NTBL_CMN_ALPHA_CAP];
    Str hlbl = note_grid_col_label(m, col, a, abuf, (isize)sizeof(abuf));
    i32 pk_w = (m->col_is_pk && m->col_is_pk(m->ctx, col)) ? (os_text_width(OS_FONT_BOLD, fpx, STR("*")) + ui_sc(sc, (f32)NGRID_PK_GAP_DP, NGRID_PK_GAP_MIN)) : 0;
    best_w = i32_max(best_w, ((fpx > 0 && hlbl.len > 0) ? os_text_width(OS_FONT_BOLD, fpx, hlbl) : 0) + pad_x * 2 + sort_w + pk_w);
    arena_temp_end(tmp);
    i64 total = note_grid_rows(m), start_r = (total > 0) ? i64_clamp(0, gs->scroll_row, total - 1) : 0, end_r = i64_min(total, start_r + (i64)NGRID_AFIT_SAMPLE_ROWS);
    for (i64 r = start_r; r < end_r && best_w < max_w; ++r) {
        ArenaTemp rt = arena_temp_begin(a);
        b32 is_null = 0, is_dirty = 0;
        Str txt = note_grid_query_cell(m, r, col, a, &is_null, &is_dirty), meas = is_null ? STR("NULL") : txt;
        if (fpx > 0 && meas.len > 0) {
            i32 cw = os_text_width(is_null ? OS_FONT_ITALIC : OS_FONT_MONO, fpx, meas) + pad_x * 2 + (is_null ? ui_sc(sc, (f32)NGRID_NULL_PAD_X_DP, NGRID_NULL_PAD_MIN) * 2 : 0);
            if (cw > best_w) best_w = cw;
        }
        arena_temp_end(rt);
    }
    return i32_clamp(min_w, best_w, max_w);
}
static void note_grid_auto_fit(NoteGridState *gs, const NoteGridModel *m, Arena *a, i32 fpx, f32 dpi) {
    if (!gs || !m) return;
    i32 ncols = note_grid_cols(m);
    gs->col_width_count = ncols;
    if (ncols <= 0) return;
    f32 sc = (dpi > NGRID_MIN_DPI) ? dpi : 1.0f;
    i32 max_w = ui_sc(sc, (f32)NGRID_AFIT_MAX_W_DP, NGRID_AFIT_MAX_W_DP);
    ArenaTemp scratch = a ? (ArenaTemp){0} : scratch_begin(0, 0);
    for (i32 c = 0; c < ncols; ++c) {
        gs->col_widths[c] = note_grid_measure_col(m, gs, a ? a : scratch.arena, c, fpx, sc, max_w);
        gs->col_manual[c] = 0;
    }
    gs->layout_gen++;
    if (!a) scratch_end(scratch);
}

/* ---- Geometry, Scrolling, Inline Edit & RFC-4180 CSV / TSV Export ---- */

static NoteGridGeom note_grid_calc_geom(const NoteApp *app, const NoteGridModel *m, const NoteGridState *gs, Rect area) {
    NoteGridGeom g;
    mem_zero(&g, sizeof(g));
    f32 dpi = note_grid_dpi(app), z = app ? note_app_effective_scale(app) : dpi;
    g.fpx = note_grid_font_px(app);
    g.row_h = i32_max(1, os_font_metrics(OS_FONT_MONO, g.fpx).line_height + ui_sc(dpi, (f32)NGRID_LINE_PAD_Y, NGRID_LINE_PAD_Y));
    g.hdr_h = g.row_h + ui_sc(dpi, (f32)NGRID_HDR_EXTRA_DP, NGRID_HDR_EXTRA_MIN);
    g.cell_pad_x = ui_sc(dpi, (f32)NGRID_CELL_PAD_X_DP, NGRID_CELL_PAD_MIN);
    g.sb_w = ui_sc(z, app ? app->tw.sbar_w : (f32)NGRID_SBAR_MIN_W, NGRID_SBAR_MIN_W);
    g.total_rows = note_grid_rows(m);
    g.ncols = note_grid_cols(m);
    i32 digs = 1;
    for (i64 v = i64_max(1, g.total_rows); v >= NGRID_DEC_BASE; v /= NGRID_DEC_BASE) digs++;
    i32 dw = i32_max(NGRID_MIN_DIGIT_W, os_text_width(OS_FONT_MONO, g.fpx, STR("0")));
    g.gutter_w = i32_max(ui_sc(dpi, (f32)NGRID_GUTTER_W_DP, NGRID_GUTTER_MIN_W),
                         i32_max(digs, NGRID_GUTTER_MIN_DIGS) * dw + ui_sc(dpi, (f32)NGRID_GUTTER_PAD_X_DP, NGRID_GUTTER_PAD_MIN) * 2);
    i32 def_w = ui_sc(dpi, (f32)NGRID_DEF_COL_W_DP, NGRID_MIN_COL_W_DP);
    for (i32 c = 0; c < g.ncols; ++c) g.total_cols_w += (c < gs->col_width_count && gs->col_widths[c] > 0) ? gs->col_widths[c] : def_w;
    Rect rem = area;
    g.vbar_r = rect_cut_right(&rem, g.sb_w);
    g.show_hbar = (rem.h > g.hdr_h + g.sb_w * 2 && (gs->scroll_x > 0 || g.total_cols_w > i32_max(1, rem.w - g.gutter_w))) ? 1 : 0;
    if (g.show_hbar) g.hbar_r = rect_cut_bottom(&rem, g.sb_w);
    g.grid_r = rem;
    Rect top_s = rect_cut_top(&rem, g.hdr_h);
    g.corner_r = rect_cut_left(&top_s, g.gutter_w);
    g.hdr_r = top_s;
    g.gutter_r = rect_cut_left(&rem, g.gutter_w);
    g.body_r = rem;
    g.vis_body_rows = i32_max(1, g.body_r.h / g.row_h);
    g.max_scroll_row = i64_max(0, g.total_rows - (i64)g.vis_body_rows);
    g.max_scroll_x = i32_max(0, g.total_cols_w - g.body_r.w);
    return g;
}

static NoteGridGeom note_grid_sync_geom(const NoteApp *app, const NoteGridModel *m, NoteGridState *gs, Rect area) {
    note_grid_clamp_state(gs, note_grid_rows(m), note_grid_cols(m));
    NoteGridGeom g = note_grid_calc_geom(app, m, gs, area);
    gs->last_vis_rows = g.vis_body_rows;
    gs->scroll_row = i64_clamp(0, gs->scroll_row, g.max_scroll_row);
    gs->scroll_x = i32_clamp(0, gs->scroll_x, g.max_scroll_x);
    return g;
}

static void note_grid_ensure_cell_visible(const NoteApp *app, const NoteGridModel *m, NoteGridState *gs) {
    Rect area = (gs->last_area.w > 0 && gs->last_area.h > 0) ? gs->last_area : (app ? app->anchors.editor_rect : rect_make(0, 0, 0, 0));
    if (area.w <= 0 || area.h <= 0) return;
    NoteGridGeom g = note_grid_calc_geom(app, m, gs, area);
    if (gs->cur_row < gs->scroll_row) gs->scroll_row = gs->cur_row;
    else if (gs->cur_row >= gs->scroll_row + (i64)g.vis_body_rows) gs->scroll_row = gs->cur_row - (i64)g.vis_body_rows + 1;
    gs->scroll_row = i64_clamp(0, gs->scroll_row, g.max_scroll_row);
    gs->scroll_rem_px = 0.0f;
    if (gs->cur_col >= 0 && gs->cur_col < g.ncols && gs->cur_col < gs->col_width_count) {
        i32 cx0 = note_grid_col_x(gs, gs->cur_col), cx1 = cx0 + gs->col_widths[gs->cur_col];
        if (cx0 < gs->scroll_x) gs->scroll_x = cx0;
        else if (cx1 > gs->scroll_x + g.body_r.w) gs->scroll_x = i32_max(0, cx1 - g.body_r.w);
        gs->scroll_x = i32_clamp(0, gs->scroll_x, g.max_scroll_x);
    }
}

static b32 note_grid_begin_edit(NoteApp *app, const NoteGridModel *m, NoteGridState *gs, i64 row, i32 col, Str replace_text, b32 use_replace) {
    if (!note_grid_can_edit_cell(m, row, col)) return 0;
    if (!use_replace) {
        ArenaTemp scratch = scratch_begin(0, 0);
        b32 is_null = 0, is_dirty = 0;
        Str cur = note_grid_query_cell(m, row, col, scratch.arena, &is_null, &is_dirty);
        if (!is_null && cur.len >= (isize)BASE_TEXTBOX_CAP) {
            scratch_end(scratch);
            if (app) note_app_set_status(app, "Cell >511 bytes \xE2\x80\x94 inline edit unavailable");
            return 0;
        }
        textbox_set(&gs->edit_box, is_null ? STR_EMPTY : cur);
        scratch_end(scratch);
    } else textbox_set(&gs->edit_box, replace_text);
    gs->editing = 1;
    gs->edit_row = row;
    gs->edit_col = col;
    gs->selecting = 0;
    gs->col_selected = IDX_NONE;
    note_grid_set_cursor(gs, row, col, 0);
    if (app) {
        app->caret_blink_epoch = app->last_time_sec;
        app->caret_visible = 1;
    }
    return 1;
}
static b32 note_grid_commit_edit(const NoteGridModel *m, NoteGridState *gs) {
    if (!gs || !gs->editing) return 0;
    i64 erow = gs->edit_row;
    i32 ecol = gs->edit_col;
    gs->editing = 0;
    return (m && m->on_commit_edit) ? m->on_commit_edit(m->ctx, erow, ecol, textbox_str(&gs->edit_box)) : 0;
}
static void note_grid_serialize_range(const NoteGridModel *m, i64 r0, i64 r1, i32 c0, i32 c1, b32 is_csv, NoteTblDynBuf *buf) {
    ArenaTemp scratch = scratch_begin(0, 0);
    if (is_csv) {
        for (i32 c = c0; c <= c1 && !buf->failed; ++c) {
            if (c > c0) note_tbl_common_buf_byte(buf, ',');
            ArenaTemp ct = arena_temp_begin(scratch.arena);
            char abuf[NTBL_CMN_ALPHA_CAP];
            note_tbl_common_buf_csv_field(buf, note_grid_col_label(m, c, scratch.arena, abuf, (isize)sizeof(abuf)));
            arena_temp_end(ct);
        }
        note_tbl_common_buf_push(buf, (const u8 *)"\r\n", 2);
    }
    for (i64 r = r0; r <= r1 && !buf->failed; ++r) {
        if (!is_csv && r > r0) note_tbl_common_buf_byte(buf, '\n');
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        for (i32 c = c0; c <= c1 && !buf->failed; ++c) {
            if (c > c0) note_tbl_common_buf_byte(buf, is_csv ? (u8)',' : (u8)'\t');
            b32 is_null = 0, is_dirty = 0;
            Str val = note_grid_query_cell(m, r, c, scratch.arena, &is_null, &is_dirty);
            if (!is_null && val.len > 0) {
                if (is_csv) note_tbl_common_buf_csv_field(buf, val);
                else note_tbl_common_buf_push(buf, val.data, val.len);
            }
        }
        if (is_csv) note_tbl_common_buf_push(buf, (const u8 *)"\r\n", 2);
        arena_temp_end(rt);
    }
    scratch_end(scratch);
}

static b32 note_grid_export_csv(const NoteGridModel *m, Arena *a, u8 **out_bytes, isize *out_len) {
    if (!m || !a || !out_bytes || !out_len) return 0;
    *out_bytes = 0;
    *out_len = 0;
    i32 ncols = note_grid_cols(m);
    NoteTblDynBuf buf = { 0, 0, 0, (isize)NGRID_CSV_MAX_BYTES, 0 };
    if (ncols > 0) note_grid_serialize_range(m, 0, note_grid_rows(m) - 1, 0, ncols - 1, 1, &buf);
    if (buf.failed) {
        os_mem_free(buf.data);
        return 0;
    }
    u8 *dst = arena_push_raw(a, u8, buf.len + 1);
    if (buf.len > 0) mem_copy(dst, buf.data, (usize)buf.len);
    dst[buf.len] = 0;
    os_mem_free(buf.data);
    *out_bytes = dst;
    *out_len = buf.len;
    return 1;
}

/* ---- Keyboard Navigation & Inline Editing Controller ---- */

static void note_grid_handle_keys(NoteApp *app, const NoteGridModel *m, NoteGridState *gs,
                                  const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !m || !gs || !inp) return;
    i64 total_rows = note_grid_rows(m), max_row = total_rows - 1;
    i32 ncols = note_grid_cols(m), max_col = ncols - 1;
    note_grid_clamp_state(gs, total_rows, ncols);
    if (total_rows <= 0 || ncols <= 0) return;
    if (gs->editing) {
        b32 shift = 0, dummy_rd = 0;
        b32 *rd = out_redraw ? out_redraw : &dummy_rd;
        NoteTblEditAction act = note_tbl_common_handle_edit_keys(app, &gs->edit_box, inp, now_sec, &shift, rd);
        if (act == NTBL_EDIT_CANCEL) gs->editing = 0;
        else if (act == NTBL_EDIT_COMMIT_ENTER || act == NTBL_EDIT_COMMIT_TAB) {
            (void)note_grid_commit_edit(m, gs);
            i64 nr = (act == NTBL_EDIT_COMMIT_ENTER) ? i64_clamp(0, gs->cur_row + (shift ? -1 : 1), i64_max(0, note_grid_rows(m) - 1)) : gs->cur_row;
            i32 nc = (act == NTBL_EDIT_COMMIT_TAB) ? i32_clamp(0, gs->cur_col + (shift ? -1 : 1), max_col) : gs->cur_col;
            note_grid_set_cursor(gs, nr, nc, 0);
            note_grid_ensure_cell_visible(app, m, gs);
        }
        if (act != NTBL_EDIT_CONTINUE) *rd = 1;
        return;
    }
    Str typed = note_tbl_common_filter_typed_text(&app->frame, inp);
    if (typed.len > 0 && note_grid_begin_edit(app, m, gs, gs->cur_row, gs->cur_col, typed, 1)) {
        note_grid_ensure_cell_visible(app, m, gs);
        if (out_redraw) *out_redraw = 1;
        return;
    }
    i64 page_step = (i64)i32_max(NGRID_MIN_PAGE_ROWS, gs->last_vis_rows - 1);
    b32 moved = 0;
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 md = inp->keys[i].mods;
        b32 ctrl = (md & OS_MOD_CTRL) != 0, shift = (md & OS_MOD_SHIFT) != 0, alt = (md & OS_MOD_ALT) != 0;
        if (!alt && (k == OS_KEY_LEFT || k == OS_KEY_RIGHT || k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN)) {
            i64 dr = (k == OS_KEY_DOWN) ? 1 : (k == OS_KEY_UP ? -1 : (k == OS_KEY_PAGE_DOWN ? page_step : (k == OS_KEY_PAGE_UP ? -page_step : 0)));
            i32 dc = (k == OS_KEY_RIGHT) ? 1 : (k == OS_KEY_LEFT ? -1 : 0);
            gs->col_selected = IDX_NONE;
            note_grid_set_cursor(gs, i64_clamp(0, gs->cur_row + dr, max_row), i32_clamp(0, gs->cur_col + dc, max_col), shift);
            moved = 1;
        } else if (k == OS_KEY_TAB && !ctrl && !alt) {
            gs->col_selected = IDX_NONE;
            note_grid_set_cursor(gs, gs->cur_row, i32_clamp(0, gs->cur_col + (shift ? -1 : 1), max_col), 0);
            moved = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            b32 is_end = (k == OS_KEY_END) ? 1 : 0;
            gs->col_selected = IDX_NONE;
            note_grid_set_cursor(gs, ctrl ? (is_end ? max_row : 0) : gs->cur_row, is_end ? max_col : 0, shift);
            moved = 1;
        } else if ((k == OS_KEY_RETURN || k == OS_KEY_F2) && !ctrl && !alt && note_grid_begin_edit(app, m, gs, gs->cur_row, gs->cur_col, STR_EMPTY, 0)) {
            moved = 1;
            break;
        } else if (ctrl && k == OS_KEY_A) {
            note_grid_select_all(gs, total_rows, ncols);
            moved = 1;
        } else if (ctrl && k == OS_KEY_C) {
            i64 r0 = 0, r1 = 0;
            i32 c0 = 0, c1 = 0;
            note_grid_sel_bounds(gs, total_rows, ncols, &r0, &c0, &r1, &c1);
            NoteTblDynBuf buf = { 0, 0, 0, (isize)NGRID_COPY_MAX_BYTES, 0 };
            note_grid_serialize_range(m, r0, r1, c0, c1, 0, &buf);
            if (buf.failed) note_app_set_status(app, "Selection too large to copy");
            else os_clipboard_set(buf.len > 0 ? str_make(buf.data, buf.len) : STR_EMPTY);
            os_mem_free(buf.data);
            moved = 1;
        } else if (k == OS_KEY_ESCAPE) {
            gs->col_selected = IDX_NONE;
            note_grid_set_cursor(gs, gs->cur_row, gs->cur_col, 0);
            moved = 1;
        }
    }
    if (moved) {
        note_grid_ensure_cell_visible(app, m, gs);
        if (out_redraw) *out_redraw = 1;
    }
}

/* ---- Mouse Hit-Testing & Interaction ---- */

static inline b32 note_grid_is_dblclk(const NoteGridState *gs, i64 row, i32 col, f64 now_sec) {
    return (gs->last_click_row == row && gs->last_click_col == col && now_sec - gs->last_click_t >= 0.0 && now_sec - gs->last_click_t <= NGRID_DBLCLK_SEC) ? 1 : 0;
}
static i32 note_grid_hit_divider(const NoteGridState *gs, const NoteGridGeom *g, i32 mx, f32 dpi) {
    i32 hit = ui_sc(dpi, (f32)NGRID_RESIZE_HIT_PX, NGRID_RESIZE_HIT_PX), acc = g->hdr_r.x - gs->scroll_x;
    for (i32 c = 0; c < g->ncols && c < gs->col_width_count; ++c) {
        acc += gs->col_widths[c];
        if (i32_abs(mx - acc) <= hit) return c;
    }
    return IDX_NONE;
}
static void note_grid_handle_wheel(NoteApp *app, NoteGridState *gs, const NoteGridGeom *g, const OS_Input *inp, f32 dpi) {
    if ((inp->mods & OS_MOD_SHIFT) != 0 || f32_abs(inp->scroll_x) > OS_SCROLL_EPS) {
        f32 dx = (f32_abs(inp->scroll_x) > OS_SCROLL_EPS) ? inp->scroll_x : inp->scroll_y;
        i32 hstep = ui_sc(dpi, (f32)NGRID_HSCROLL_STEP_DP, NGRID_HSCROLL_STEP_MIN);
        gs->scroll_x = i32_clamp(0, gs->scroll_x + (i32)(dx * (f32)hstep * note_effective_scroll_speed(app)), g->max_scroll_x);
        return;
    }
    f32 step = inp->scroll_is_smooth ? (NGRID_SMOOTH_SCROLL_DP * dpi) : (f32)(g->row_h * NGRID_WHEEL_ROWS);
    gs->scroll_rem_px += inp->scroll_y * step * note_effective_scroll_speed(app);
    i64 drows = (i64)(gs->scroll_rem_px / (f32)g->row_h);
    if (drows != 0) {
        i64 prev = gs->scroll_row;
        gs->scroll_row = i64_clamp(0, gs->scroll_row + drows, g->max_scroll_row);
        gs->scroll_rem_px -= (f32)drows * (f32)g->row_h;
        if (gs->scroll_row == prev) gs->scroll_rem_px = 0.0f;
    }
    if ((gs->scroll_row <= 0 && gs->scroll_rem_px < 0.0f) || (gs->scroll_row >= g->max_scroll_row && gs->scroll_rem_px > 0.0f)) gs->scroll_rem_px = 0.0f;
}

static void note_grid_handle_mouse(NoteUi *ui, const NoteGridModel *m, NoteGridState *gs,
                                   const NoteGridGeom *g, b32 hot, i32 *out_hover_div, i32 *out_hover_hdr) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 dpi = note_grid_dpi(app);
    i32 mx = inp->mouse_x, my = inp->mouse_y, hover_div = IDX_NONE, hover_hdr = IDX_NONE, nlim = i32_min(g->ncols, gs->col_width_count);
    b32 redraw = 0;
    if (gs->resize_col >= 0 && gs->resize_col < g->ncols) {
        if (inp->btn_down[OS_MBTN_LEFT]) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
            gs->col_widths[gs->resize_col] = i32_clamp(ui_sc(dpi, (f32)NGRID_MIN_COL_W_DP, NGRID_MIN_COL_W_DP), gs->resize_start_w + (mx - gs->resize_start_x), ui_sc(dpi, (f32)NGRID_MAX_COL_W_DP, NGRID_MAX_COL_W_DP));
            gs->col_manual[gs->resize_col] = 1;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            if (out_hover_div) *out_hover_div = gs->resize_col;
            return;
        }
        gs->resize_col = IDX_NONE;
    }
    if (hot && (f32_abs(inp->scroll_y) > OS_SCROLL_EPS || f32_abs(inp->scroll_x) > OS_SCROLL_EPS)) {
        note_grid_handle_wheel(app, gs, g, inp, dpi);
        redraw = 1;
    }
    if (hot && ui_region_contains(g->corner_r, mx, my)) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT] && g->total_rows > 0 && g->ncols > 0) {
            (void)note_grid_commit_edit(m, gs);
            app->focus = FOCUS_EDITOR;
            note_grid_select_all(gs, g->total_rows, g->ncols);
            redraw = 1;
        }
    } else if (hot && ui_region_contains(g->hdr_r, mx, my)) {
        i32 div_c = note_grid_hit_divider(gs, g, mx, dpi);
        if (div_c >= 0) {
            hover_div = div_c;
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (note_grid_is_dblclk(gs, NGRID_DBLCLK_DIV_ROW, div_c, ui->now_sec)) {
                    gs->col_widths[div_c] = note_grid_measure_col(m, gs, &app->frame, div_c, g->fpx, dpi, ui_sc(dpi, (f32)NGRID_MAX_COL_W_DP, NGRID_MAX_COL_W_DP));
                    gs->col_manual[div_c] = 0;
                    gs->last_click_row = IDX_NONE;
                } else {
                    gs->resize_col = div_c;
                    gs->resize_start_x = mx;
                    gs->resize_start_w = gs->col_widths[div_c];
                    note_grid_mark_click(gs, NGRID_DBLCLK_DIV_ROW, div_c, ui->now_sec);
                }
                redraw = 1;
            }
        } else {
            i32 hc = note_tbl_common_hit_col(gs->col_widths, nlim, g->hdr_r.x - gs->scroll_x, mx, 0);
            if (hc >= 0) {
                hover_hdr = hc;
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) {
                    b32 rc = inp->btn_pressed[OS_MBTN_RIGHT] ? 1 : 0;
                    (void)note_grid_commit_edit(m, gs);
                    app->focus = FOCUS_EDITOR;
                    i32 cx = g->hdr_r.x - gs->scroll_x + note_grid_col_x(gs, hc), cw = gs->col_widths[hc];
                    i32 sz = i32_min(ui_sc(dpi, (f32)NGRID_SORT_ZONE_DP, NGRID_SORT_ZONE_MIN), cw / 2);
                    if (!rc && m->on_sort_col && mx >= cx + cw - sz) {
                        gs->sort_desc = (gs->sort_col == hc) ? !gs->sort_desc : 0;
                        gs->sort_col = hc;
                        m->on_sort_col(m->ctx, hc, gs->sort_desc);
                    } else {
                        gs->col_selected = gs->cur_col = gs->sel_col = hc;
                        if (m->on_header_click) m->on_header_click(m->ctx, hc, rc, mx, my);
                    }
                    redraw = 1;
                }
            }
        }
    } else if (hot && ui_region_contains(g->gutter_r, mx, my) && g->total_rows > 0) {
        i64 hr = gs->scroll_row + (i64)((my - g->body_r.y) / g->row_h);
        if (hr >= 0 && hr < g->total_rows) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                (void)note_grid_commit_edit(m, gs);
                app->focus = FOCUS_EDITOR;
                gs->col_selected = IDX_NONE;
                gs->cur_row = gs->sel_row = hr;
                gs->sel_col = 0;
                gs->cur_col = i32_max(0, g->ncols - 1);
                redraw = 1;
            }
        }
    } else if (hot && ui_region_contains(g->body_r, mx, my) && g->total_rows > 0 && g->ncols > 0) {
        i64 hr = gs->scroll_row + (i64)((my - g->body_r.y) / g->row_h);
        i32 hc = note_tbl_common_hit_col(gs->col_widths, nlim, g->body_r.x - gs->scroll_x, mx, 0);
        b32 ok = (hr >= 0 && hr < g->total_rows && hc >= 0 && hc < g->ncols) ? 1 : 0;
        if (ok && gs->editing && hr == gs->edit_row && hc == gs->edit_col && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
        if (ok && inp->btn_pressed[OS_MBTN_LEFT]) {
            if (inp->ime_active) os_window_ime_commit();
            app->focus = FOCUS_EDITOR;
            gs->col_selected = IDX_NONE;
            if (gs->editing && hr == gs->edit_row && hc == gs->edit_col) {
                i32 cx = g->body_r.x - gs->scroll_x + note_grid_col_x(gs, hc), px = ui_sc(dpi, (f32)NTBL_CMN_EDIT_PAD_X_DP, NTBL_CMN_EDIT_PAD_MIN);
                textbox_move_cursor(&gs->edit_box, textbox_pos_from_x_style(textbox_str(&gs->edit_box), mx - (cx + px) + gs->edit_box.scroll_x, OS_FONT_MONO, g->fpx), (inp->mods & OS_MOD_SHIFT) != 0);
                app->caret_blink_epoch = ui->now_sec;
                app->caret_visible = 1;
            } else {
                (void)note_grid_commit_edit(m, gs);
                if (note_grid_is_dblclk(gs, hr, hc, ui->now_sec) && note_grid_begin_edit(app, m, gs, hr, hc, STR_EMPTY, 0)) gs->last_click_row = IDX_NONE;
                else {
                    note_grid_set_cursor(gs, hr, hc, (inp->mods & OS_MOD_SHIFT) != 0);
                    gs->selecting = 1;
                    note_grid_mark_click(gs, hr, hc, ui->now_sec);
                }
            }
            redraw = 1;
        } else if (ok && inp->btn_pressed[OS_MBTN_RIGHT]) {
            (void)note_grid_commit_edit(m, gs);
            i64 r0 = 0, r1 = 0;
            i32 c0 = 0, c1 = 0;
            note_grid_sel_bounds(gs, g->total_rows, g->ncols, &r0, &c0, &r1, &c1);
            if (hr < r0 || hr > r1 || hc < c0 || hc > c1) note_grid_set_cursor(gs, hr, hc, 0);
            gs->col_selected = IDX_NONE;
            if (m->on_cell_rclick) m->on_cell_rclick(m->ctx, hr, hc, mx, my);
            redraw = 1;
        }
    }
    if (gs->selecting) {
        if (!inp->btn_down[OS_MBTN_LEFT]) gs->selecting = 0;
        else if (g->total_rows > 0 && g->ncols > 0) {
            i32 cy = i32_clamp(g->body_r.y, my, g->body_r.y + i32_max(0, g->body_r.h - 1));
            i32 cx = i32_clamp(g->body_r.x, mx, g->body_r.x + i32_max(0, g->body_r.w - 1));
            i64 dr = i64_clamp(0, gs->scroll_row + (i64)((cy - g->body_r.y) / g->row_h), g->total_rows - 1);
            i32 dc = note_tbl_common_hit_col(gs->col_widths, nlim, g->body_r.x - gs->scroll_x, cx, 0);
            if (dc < 0) dc = (cx <= g->body_r.x) ? 0 : (g->ncols - 1);
            if (dr != gs->cur_row || dc != gs->cur_col) {
                gs->cur_row = dr;
                gs->cur_col = dc;
                redraw = 1;
            }
        }
    }
    if (redraw && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    if (out_hover_div) *out_hover_div = hover_div;
    if (out_hover_hdr) *out_hover_hdr = hover_hdr;
}

/* ---- Virtualized Grid Renderer ---- */

static i32 note_grid_cell_text_x(const NoteGridModel *m, i32 col, Str raw, Str fit, b32 is_null, OS_FontStyle fst, i32 fpx, Rect cr, i32 pad_x) {
    if (fit.len <= 0) return cr.x + pad_x;
    u8 al = m->col_align ? m->col_align(m->ctx, col) : (u8)COL_ALIGN_AUTO;
    if (al == (u8)COL_ALIGN_AUTO) al = (!is_null && note_tbl_common_is_numeric(raw)) ? (u8)COL_ALIGN_RIGHT : (u8)COL_ALIGN_LEFT;
    if (al == (u8)COL_ALIGN_LEFT) return cr.x + pad_x;
    i32 tw = os_text_width(fst, fpx, fit);
    return i32_max(cr.x + pad_x, (al == (u8)COL_ALIGN_CENTER) ? (cr.x + (cr.w - tw) / 2) : (cr.x + cr.w - pad_x - tw));
}

static void note_grid_draw_headers(NoteUi *ui, const NoteGridModel *m, const NoteGridState *gs,
                                   const NoteGridGeom *g, i32 c0, i32 c1, i32 hover_div, i32 hover_hdr) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 dpi = note_grid_dpi(ui->app);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, g->fpx);
    i32 sort_w = ui_sc(dpi, (f32)NGRID_SORT_IND_W_DP, NGRID_SORT_IND_MIN), pk_gap = ui_sc(dpi, (f32)NGRID_PK_GAP_DP, NGRID_PK_GAP_MIN);
    Color sel_c = ngrid_alpha(th->accent_bg, NGRID_SEL_ALPHA), hdr_hl = ngrid_alpha(th->accent_bg, NGRID_HDR_HL_ALPHA);
    draw_rect_fill(c, g->corner_r, th->bar_bg);
    canvas_push_clip(c, g->corner_r);
    draw_text(c, OS_FONT_BOLD, g->fpx, g->corner_r.x + (g->corner_r.w - os_text_width(OS_FONT_BOLD, g->fpx, STR("#"))) / 2, g->corner_r.y + (g->corner_r.h - fm.line_height) / 2, STR("#"), th->gutter_fg);
    canvas_pop_clip(c);
    note_grid_draw_br_borders(c, g->corner_r, th->gutter_border, th->gutter_border);
    draw_rect_fill(c, g->hdr_r, th->bar_bg);
    canvas_push_clip(c, g->hdr_r);
    i32 hx = g->hdr_r.x - gs->scroll_x;
    for (i32 col = 0; col < g->ncols && col < gs->col_width_count; ++col) {
        Rect hr = rect_make(hx, g->hdr_r.y, gs->col_widths[col], g->hdr_r.h);
        hx += hr.w;
        if (hr.x + hr.w <= g->hdr_r.x) continue;
        if (hr.x >= g->hdr_r.x + g->hdr_r.w) break;
        b32 is_act = (col == gs->col_selected) ? 1 : 0, col_sel = (g->total_rows > 0 && col >= c0 && col <= c1) ? 1 : 0;
        if (is_act) {
            draw_rect_fill(c, hr, sel_c);
            draw_rect_fill(c, rect_get_top(hr, NGRID_STRIPE_H), th->accent_bg);
        } else if (col_sel || col == gs->sort_col) draw_rect_fill(c, hr, hdr_hl);
        b32 is_pk = (m->col_is_pk && m->col_is_pk(m->ctx, col)) ? 1 : 0;
        b32 show_tri = (m->on_sort_col && (col == gs->sort_col || col == hover_hdr || is_act)) ? 1 : 0;
        i32 tx = hr.x + g->cell_pad_x, ty = hr.y + (hr.h - fm.line_height) / 2, avail = i32_max(0, hr.w - g->cell_pad_x * 2 - (show_tri ? sort_w : 0));
        canvas_push_clip(c, hr);
        if (is_pk && avail > 0) {
            i32 sw = os_text_width(OS_FONT_BOLD, g->fpx, STR("*"));
            draw_text(c, OS_FONT_BOLD, g->fpx, tx, ty, STR("*"), th->syn[SYN_TYPE]);
            tx += sw + pk_gap;
            avail = i32_max(0, avail - sw - pk_gap);
        }
        char abuf[NTBL_CMN_ALPHA_CAP];
        Str fit = note_tbl_common_fit_cell(&ui->app->frame, OS_FONT_BOLD, g->fpx, note_grid_col_label(m, col, &ui->app->frame, abuf, (isize)sizeof(abuf)), avail);
        if (fit.len > 0) draw_text(c, OS_FONT_BOLD, g->fpx, tx, ty, fit, th->text);
        canvas_pop_clip(c);
        if (show_tri && hr.w > sort_w + g->cell_pad_x) note_tbl_common_draw_sort_tri(c, hr.x + hr.w - sort_w / 2 - g->cell_pad_x / 2, hr.y + hr.h / 2, (col == gs->sort_col) ? gs->sort_desc : 0, (col == gs->sort_col) ? th->accent_bg : th->muted_text);
        draw_rect_fill(c, rect_make(hr.x + hr.w - 1, hr.y, (col == hover_div) ? NGRID_DIV_HOVER_W : 1, hr.h), (col == hover_div) ? th->accent_bg : th->bar_border);
    }
    draw_rect_fill(c, rect_get_bottom(g->hdr_r, 1), th->gutter_border);
    canvas_pop_clip(c);
}

static void note_grid_draw_body(NoteUi *ui, const NoteGridModel *m, NoteGridState *gs,
                                const NoteGridGeom *g, i64 r0, i32 c0, i64 r1, i32 c1) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 dpi = note_grid_dpi(app);
    OS_FontMetrics fm_m = os_font_metrics(OS_FONT_MONO, g->fpx), fm_i = os_font_metrics(OS_FONT_ITALIC, g->fpx);
    i32 gpad = ui_sc(dpi, (f32)NGRID_GUTTER_PAD_X_DP, NGRID_GUTTER_PAD_MIN), npx = ui_sc(dpi, (f32)NGRID_NULL_PAD_X_DP, NGRID_NULL_PAD_MIN), npy = ui_sc(dpi, (f32)NGRID_NULL_PAD_Y_DP, 1);
    Color zebra = ngrid_alpha(th->text, NGRID_ZEBRA_ALPHA), sel_c = ngrid_alpha(th->accent_bg, NGRID_SEL_ALPHA);
    Color gut_s = ngrid_alpha(th->accent_bg, NGRID_GUT_SEL_ALPHA), col_t = ngrid_alpha(th->accent_bg, NGRID_COL_TINT_ALPHA);
    Color dirty = ngrid_alpha(th->syn[SYN_TYPE], NGRID_DIRTY_BG_ALPHA), nullc = ngrid_alpha(th->muted_text, NGRID_NULL_BG_ALPHA);
    draw_rect_fill(c, g->gutter_r, th->gutter_bg);
    draw_rect_fill(c, rect_get_right(g->gutter_r, 1), th->gutter_border);
    if (g->total_rows <= 0 || g->ncols <= 0) {
        Str es = (g->ncols <= 0) ? STR("No columns") : STR("0 rows");
        canvas_push_clip(c, g->body_r);
        draw_text(c, OS_FONT_ITALIC, g->fpx, g->body_r.x + i32_max(g->cell_pad_x, (g->body_r.w - os_text_width(OS_FONT_ITALIC, g->fpx, es)) / 2), g->body_r.y + (g->body_r.h - fm_i.line_height) / 2, es, th->muted_text);
        canvas_pop_clip(c);
        return;
    }
    i32 band_w = i32_min(g->body_r.w, i32_max(0, g->total_cols_w - gs->scroll_x));
    for (i64 vi = 0; vi <= (i64)g->vis_body_rows && gs->scroll_row + vi < g->total_rows; ++vi) {
        i64 row_idx = gs->scroll_row + vi;
        i32 ry = g->body_r.y + (i32)vi * g->row_h;
        if (ry >= g->body_r.y + g->body_r.h) break;
        Rect gr = rect_make(g->gutter_r.x, ry, g->gutter_r.w, g->row_h);
        canvas_push_clip(c, g->gutter_r);
        if (row_idx >= r0 && row_idx <= r1) draw_rect_fill(c, gr, gut_s);
        Str num_s = str_fmt(&app->frame, "%lld", row_idx + 1);
        draw_text(c, OS_FONT_MONO, g->fpx, gr.x + gr.w - gpad - os_text_width(OS_FONT_MONO, g->fpx, num_s), gr.y + (gr.h - fm_m.line_height) / 2, num_s, (row_idx == gs->cur_row) ? th->gutter_cur_fg : th->gutter_fg);
        note_grid_draw_br_borders(c, gr, th->bar_border, th->gutter_border);
        canvas_pop_clip(c);
        canvas_push_clip(c, g->body_r);
        if ((row_idx & 1) != 0 && band_w > 0) draw_rect_fill(c, rect_make(g->body_r.x, ry, band_w, g->row_h), zebra);
        i32 cx = g->body_r.x - gs->scroll_x;
        for (i32 col = 0; col < g->ncols && col < gs->col_width_count; ++col) {
            Rect cr = rect_make(cx, ry, gs->col_widths[col], g->row_h);
            cx += cr.w;
            if (cr.x + cr.w <= g->body_r.x) continue;
            if (cr.x >= g->body_r.x + g->body_r.w) break;
            b32 is_null = 0, is_dirty = 0;
            Str cs = note_grid_query_cell(m, row_idx, col, &app->frame, &is_null, &is_dirty);
            if (is_dirty) {
                draw_rect_fill(c, cr, dirty);
                draw_rect_fill(c, rect_get_left(cr, NGRID_DIRTY_BAR_W), th->syn[SYN_TYPE]);
            }
            if (col == gs->col_selected) draw_rect_fill(c, cr, col_t);
            if (row_idx >= r0 && row_idx <= r1 && col >= c0 && col <= c1) draw_rect_fill(c, cr, sel_c);
            note_grid_draw_br_borders(c, cr, th->bar_border, th->bar_border);
            if (row_idx == gs->cur_row && col == gs->cur_col) note_tbl_common_set_caret_anchor(app, g->body_r, cr);
            if (gs->editing && gs->edit_row == row_idx && gs->edit_col == col) {
                note_tbl_common_draw_cell_editor(app, c, th, ui->f.inp, &gs->edit_box, cr, g->body_r, OS_FONT_MONO, g->fpx, dpi);
            } else {
                OS_FontStyle fst = is_null ? OS_FONT_ITALIC : OS_FONT_MONO;
                Str raw = is_null ? STR("NULL") : cs;
                Str fit = (raw.len > 0) ? note_tbl_common_fit_cell(&app->frame, fst, g->fpx, raw, i32_max(0, cr.w - g->cell_pad_x * 2)) : STR_EMPTY;
                if (fit.len > 0) {
                    i32 tx = note_grid_cell_text_x(m, col, is_null ? STR_EMPTY : cs, fit, is_null, fst, g->fpx, cr, g->cell_pad_x);
                    i32 lh = is_null ? fm_i.line_height : fm_m.line_height, ty = cr.y + (cr.h - lh) / 2;
                    canvas_push_clip(c, cr);
                    if (is_null) {
                        i32 nw = os_text_width(OS_FONT_ITALIC, g->fpx, fit);
                        draw_rect_fill(c, rect_make(i32_max(cr.x + 1, tx - npx), i32_max(cr.y + 1, ty - npy), i32_min(cr.w - 2, nw + npx * 2), i32_min(cr.h - 2, lh + npy * 2)), nullc);
                    }
                    draw_text(c, fst, g->fpx, tx, ty, fit, is_null ? th->muted_text : th->text);
                    canvas_pop_clip(c);
                }
                if (row_idx == gs->cur_row && col == gs->cur_col) draw_rect_outline(c, cr, th->accent_bg, NTBL_CMN_SEL_BORDER_W);
            }
        }
        canvas_pop_clip(c);
    }
}

static void note_grid_draw(NoteUi *ui, const NoteGridModel *m, NoteGridState *gs, Rect area) {
    if (!ui || !ui->app || !ui->f.c || !m || !gs || area.w <= 0 || area.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    if (gs->col_width_count != note_grid_cols(m)) note_grid_auto_fit(gs, m, &app->frame, note_grid_font_px(app), note_grid_dpi(app));
    gs->last_area = area;
    NoteGridGeom g = note_grid_sync_geom(app, m, gs, area);
    b32 vdrag = 0, hdrag = 0;
    f64 vf = 0.0, hf = 0.0;
    note_tbl_common_draw_sbar(ui, g.vbar_r, 0, g.show_hbar ? g.sb_w : 0, (f64)g.vis_body_rows / (f64)i64_max(1, g.total_rows), g.max_scroll_row > 0 ? ((f64)gs->scroll_row / (f64)g.max_scroll_row) : 0.0, g.max_scroll_row > 0, &gs->dragging_vbar, &gs->vbar_grab_y, &vdrag, &vf);
    if (vdrag) {
        gs->scroll_row = i64_clamp(0, (i64)(vf * (f64)g.max_scroll_row + NGRID_HALF_F64), g.max_scroll_row);
        gs->scroll_rem_px = 0.0f;
    }
    if (g.show_hbar) {
        note_tbl_common_draw_sbar(ui, g.hbar_r, 1, 0, (f64)i32_max(1, g.body_r.w) / (f64)i32_max(1, i32_max(g.total_cols_w, gs->scroll_x + g.body_r.w)), g.max_scroll_x > 0 ? ((f64)gs->scroll_x / (f64)g.max_scroll_x) : 0.0, g.max_scroll_x > 0, &gs->dragging_hbar, &gs->hbar_grab_x, &hdrag, &hf);
        if (hdrag) gs->scroll_x = i32_clamp(0, (i32)(hf * (f64)g.max_scroll_x + NGRID_HALF_F64), g.max_scroll_x);
    } else gs->dragging_hbar = 0;
    if ((vdrag || hdrag) && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    b32 hot = note_editor_canvas_begin(c, ui->f.inp, ui->f.allow_input, g.grid_r);
    i32 hover_div = IDX_NONE, hover_hdr = IDX_NONE;
    NoteGridGeom g_pre = g;
    note_grid_handle_mouse(ui, m, gs, &g, hot, &hover_div, &hover_hdr);
    g = note_grid_sync_geom(app, m, gs, area);
    if (g.show_hbar != g_pre.show_hbar) {
        g = g_pre;
        app->immediate_redraw = 1;
    }
    draw_rect_fill(c, g.grid_r, ui->th->bg);
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_grid_sel_bounds(gs, g.total_rows, g.ncols, &r0, &c0, &r1, &c1);
    note_grid_draw_headers(ui, m, gs, &g, c0, c1, hover_div, hover_hdr);
    note_grid_draw_body(ui, m, gs, &g, r0, c0, r1, c1);
    app->fast_paint.valid = 0;
    note_editor_canvas_end(c);
}
