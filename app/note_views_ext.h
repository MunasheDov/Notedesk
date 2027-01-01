#pragma once

/*
 * app/note_views_ext.h — Wave 16/17 Viewport Extensions, Log-Table Shadow Cache,
 * Directory Browser Sidebar, Binary Inspector, Visual Side-by-Side Preview,
 * First-Run Setup Trigger & Overlay/PNG Helpers (Pure C11).
 *
 * Included by app/note_views.c right after app/note_views_dock.h.
 * Zero libc headers, zero OS headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_dir_browser.h"
#include "app/note_bin_view.h"
#include "app/note_vis_preview.h"

enum {
    NVE_LOG_TBL_MAGIC   = 0x4C4F4754u,
    NVE_LOG_ARENA_KB    = 64,
    NVE_LOG_MAX_BYTES   = 16 * 1024 * 1024,
    NVE_VIS_SPLIT_MIN_W = 640,
    NVE_TIP_PAD_X       = 8,
    NVE_TIP_PAD_Y       = 4,
    NVE_TIP_GAP         = 6,
    NVE_TIP_MARGIN      = 6,
    NVE_TIP_PAD_X_MIN   = 4,
    NVE_TIP_PAD_Y_MIN   = 2,
    NVE_TIP_GAP_MIN     = 4,
    NVE_TIP_MARGIN_MIN  = 4,
    NVE_TIP_SHAD_LAYERS = 3,
    NVE_TIP_SHAD_ALPHA  = 48,
    NVE_DROP_SCRIM_A    = 128,
    NVE_DROP_SHAD_LAY   = 4,
    NVE_DROP_SHAD_A     = 64,
    NVE_DROP_MIN_W      = 240,
    NVE_DROP_MIN_H      = 78,
    NVE_DROP_PAD_MIN    = 12,
    NVE_DROP_GAP_MIN    = 4,
    NVE_DROP_EDGE_PAD   = 24,
    NVE_CAPTURE_DEF_W   = 1280,
    NVE_CAPTURE_DEF_H   = 720,
    NVE_CAPTURE_MIN_W   = 320,
    NVE_CAPTURE_MIN_H   = 200,
    NVE_CAPTURE_MAX_DIM = 4096,
};

static const f32 NVE_VIS_SPLIT_MIN_DP = 640.0f;
static const f32 NVE_DROP_W_DP        = 380.0f;
static const f32 NVE_DROP_H_DP        = 104.0f;
static const f32 NVE_DROP_PAD_DP      = 18.0f;
static const f32 NVE_DROP_GAP_DP      = 8.0f;
static const f64 NVE_TIP_DELAY_SEC    = 0.35;
static const f64 NVE_TIP_WARM_SEC     = 0.35;

/* ---- Structured .log Table Shadow CSV Cache ---- */

typedef struct {
    u32     magic;
    u64     src_gen;
    i64     src_bytes;
    b32     built;
    NoteDoc csv_doc;
} NoteLogTblCache;

static void note_tbl_log_free(NoteTab *tab) {
    if (!tab || !tab->view_state) return;
    NoteLogTblCache *lc = (NoteLogTblCache *)tab->view_state;
    if (lc->magic != NVE_LOG_TBL_MAGIC) return;
    doc_free(&lc->csv_doc);
    os_mem_free(lc);
    tab->view_state = 0;
}

static const NoteDoc *note_tbl_log_doc_const(const NoteTab *tab) {
    if (!tab) return 0;
    if (tab->view_state) {
        const NoteLogTblCache *lc = (const NoteLogTblCache *)tab->view_state;
        if (lc->magic == NVE_LOG_TBL_MAGIC && lc->built) return &lc->csv_doc;
    }
    return &tab->doc;
}

static NoteDoc *note_tbl_log_doc(NoteTab *tab, NoteTableState *ts) {
    if (!tab) return 0;
    NoteLogTblCache *lc = (tab->view_state &&
                           ((NoteLogTblCache *)tab->view_state)->magic == NVE_LOG_TBL_MAGIC)
                              ? (NoteLogTblCache *)tab->view_state
                              : 0;
    if (!lc) {
        lc = (NoteLogTblCache *)os_mem_calloc(1, sizeof(NoteLogTblCache));
        if (!lc) return &tab->doc;
        lc->magic = NVE_LOG_TBL_MAGIC;
        doc_init(&lc->csv_doc);
        tab->view_state = lc;
    }
    if (!lc->built || lc->src_gen != tab->doc.edit_gen || lc->src_bytes != tab->doc.total_bytes) {
        i64 take = i64_clamp(0, tab->doc.total_bytes, (i64)NVE_LOG_MAX_BYTES);
        u8 *raw = (take > 0) ? (u8 *)os_mem_alloc((usize)take) : 0;
        i64 got = (raw && take > 0) ? doc_read_bytes(&tab->doc, 0, raw, take) : 0;
        Arena tmp = arena_create(KB(NVE_LOG_ARENA_KB));
        Str csv = STR_EMPTY;
        (void)note_log_to_csv(&tmp, str_make(raw, (isize)got), &csv);
        os_mem_free(raw);
        while (csv.len > 0 && (csv.data[csv.len - 1] == '\n' || csv.data[csv.len - 1] == '\r')) {
            csv.len--;
        }
        doc_set_text_mem(&lc->csv_doc, csv);
        arena_destroy(&tmp);
        lc->src_gen = tab->doc.edit_gen;
        lc->src_bytes = tab->doc.total_bytes;
        lc->built = 1;
        if (ts) {
            ts->layout_gen = 0;
            ts->sort_col = IDX_NONE;
            ts->has_header = 1;
        }
    }
    return &lc->csv_doc;
}

static void note_tbl_autofit_col(const NoteDoc *doc, u8 delim, NoteTableState *ts, i32 col, i32 fpx, f32 dpi) {
    if (!doc || !ts || col < 0 || col >= ts->col_count || col >= NOTE_TBL_MAX_COLS) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u8 *tbuf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i32 pad_x = ui_sc(dpi, (f32)NTBL_CELL_PAD_X_DP, NTBL_CELL_PAD_MIN);
    i32 sort_w = ui_sc(dpi, (f32)NTBL_SORT_ZONE_DP, NTBL_SORT_ZONE_MIN);
    i32 min_w = ui_sc(dpi, (f32)NTBL_MIN_COL_W_DP, NTBL_MIN_COL_W_DP);
    i32 max_w = ui_sc(dpi, (f32)NTBL_MAX_COL_W_DP, NTBL_MAX_COL_W_DP);
    i32 best_w = min_w;
    i64 total = doc_total_lines(doc);
    i64 head_e = i64_min(total, (i64)NTBL_AFIT_HEAD_ROWS);
    i64 win_s = i64_max(head_e, ts->scroll_row - (i64)NTBL_AFIT_HEAD_ROWS);
    i64 seg_s[2] = { 0, win_s };
    i64 seg_e[2] = { head_e, i64_min(total, win_s + (i64)NTBL_AFIT_WIN_ROWS) };
    for (i32 seg = 0; seg < 2; ++seg) {
        for (i64 r = seg_s[seg]; r < seg_e[seg]; ++r) {
            i32 nc = note_tbl_read_parse(doc, r, delim, lbuf, cells, tbuf);
            if (col < nc && cells[col].text_len > 0) {
                b32 is_hdr = (r == 0 && ts->has_header) ? 1 : 0;
                Str cs = str_make(tbuf + cells[col].text_off, cells[col].text_len);
                i32 w = os_text_width(is_hdr ? OS_FONT_BOLD : OS_FONT_MONO, fpx, cs) + pad_x * 2 + (is_hdr ? sort_w : 0);
                if (w > best_w) best_w = w;
            }
        }
    }
    ts->col_widths[col] = i32_clamp(min_w, best_w, max_w);
    ts->col_manual[col] = 0;
    scratch_end(scratch);
}

static void note_tbl_draw_sheet_bar(NoteUi *ui, NoteTab *tab, Rect bar_r) {
    if (!tab || !tab->sheets || tab->sheets->count <= 1) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs);
    i32 pad = ui_sc(z, (f32)NTBL_SHEET_TAB_PAD_DP, NTBL_COL_BTN_PAD_MIN);
    i32 switch_to = IDX_NONE;
    note_surface_begin(c, NOTE_WT_SHEET_BAR, STR("sheet_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->tab_bg);
    draw_rect_fill(c, rect_get_top(bar_r, 1), th->bar_border);
    Rect row = rect_make(bar_r.x, bar_r.y + 1, bar_r.w, i32_max(1, bar_r.h - 1));
    for (i32 i = 0; i < tab->sheets->count; ++i) {
        Str lbl = str_from_cstr(tab->sheets->sheets[i].name[0] ? tab->sheets->sheets[i].name : "Sheet");
        i32 tw = os_text_width(OS_FONT_BOLD, f11, lbl) + pad;
        if (row.w < tw) break;
        Rect tr = rect_cut_left(&row, tw);
        b32 act = (i == tab->sheets->active_idx) ? 1 : 0;
        UiBtnResult res = ui_button(&ui->f, tr, lbl, f11, 1, act, 0, 1);
        if (act && tr.w > 2) draw_rect_fill(c, rect_get_bottom(tr, NTBL_STRIPE_H), th->accent_bg);
        draw_rect_fill(c, rect_get_right(tr, 1), th->bar_border);
        if (res.clicked && !act) switch_to = i;
    }
    if (switch_to >= 0 && note_sheet_book_switch(ui->app, tab, switch_to)) {
        if (tab->table) {
            tab->table->layout_gen = 0;
            tab->table->col_selected = IDX_NONE;
            tab->table->sort_col = IDX_NONE;
        }
        *ui->f.needs_redraw = 1;
    }
    note_surface_end(c);
}

/* ---- Wave 16/17 Viewport Dispatch & Left Directory Browser ---- */

static void note_views_ext_draw_single_pane(NoteUi *ui, Rect pane_r) {
    NoteTab *tab = note_app_active_tab(ui->app);
    if (tab && tab->view_id == VIEW_BIN_INFO && !tab->is_diff) {
        note_bin_draw_viewport(ui, tab, pane_r);
        ui->app->fast_paint.valid = 0;
        return;
    }
    if (tab && tab->view_id == VIEW_VISUAL_PREVIEW && !tab->is_diff && !tab->doc.is_binary) {
        i32 min_split_w = ui_sc(ui->f.scale, NVE_VIS_SPLIT_MIN_DP, NVE_VIS_SPLIT_MIN_W);
        if (pane_r.w < min_split_w) {
            note_vis_preview_draw_pane(ui, tab, pane_r);
        } else {
            Rect rem = pane_r;
            i32 left_w = (pane_r.w - 1) / 2;
            Rect left_r = rect_cut_left(&rem, left_w);
            Rect div_r = rect_cut_left(&rem, 1);
            Rect right_r = rem;
            draw_editor_viewport(ui, tab, left_r);
            draw_rect_fill(ui->f.c, div_r, ui->th->bar_border);
            note_vis_preview_draw_pane(ui, tab, right_r);
        }
        ui->app->fast_paint.valid = 0;
        return;
    }
    note_views_draw_single_pane(ui, pane_r);
}

static void note_views_ext_render_editor_area(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    (void)note_views_render_editor_area;
    (void)tab;
    Rect ed_r = ca->editor_rect;
    if (!ui->app->distraction_free) {
        i32 db_w = note_dir_browser_width(ui, ed_r);
        if (db_w > 0) {
            Rect db_r = rect_cut_left(&ed_r, db_w);
            note_dir_browser_draw(ui, db_r);
        }
    }
    note_views_layout_and_draw_docks(ui, &ed_r);
    ca->editor_rect = ed_r;
    NoteUi pane_ui = *ui;
    if (note_addr_bar_dropdown_hit(ui->app, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
        pane_ui.f.allow_input = 0;
    }
    (void)note_split_render_panes(&pane_ui, ed_r, note_views_ext_draw_single_pane);
    note_addr_bar_draw_overlay(ui);
}

/* ---- Interactive First-Run Setup Session Trigger ---- */

static const NoteApp *g_nve_first_run_app   = 0;
static f64            g_nve_first_run_start = 0.0;

static void note_views_ext_maybe_open_first_run(NoteApp *app) {
    if (!app || app->first_run_done || app->no_config || app->is_secondary_instance) return;
    if (!app->deferred_init_done || app->popover != POP_NONE) return;
    if (g_nve_first_run_app == app && g_nve_first_run_start == app->app_start_sec) return;
    g_nve_first_run_app = app;
    g_nve_first_run_start = app->app_start_sec;
    note_app_toggle_popover(app, POP_FIRST_RUN);
    app->fast_paint.valid = 0;
}

/* ---- Hover Tooltip, Drag-Drop Overlay & Headless PNG Frame Capture ---- */

static void note_draw_hover_tooltip(NoteUi *ui) {
    NoteApp *app = ui->app;
    if (!app->hover_tooltip.active || !app->hover_tooltip.text[0]) return;
    f64 now = ui->now_sec;
    f64 held = now - app->hover_tooltip.hover_since_sec;
    f64 warm_dt = now - app->hover_tooltip.last_shown_sec;
    b32 ready = (held >= NVE_TIP_DELAY_SEC) ||
                (app->hover_tooltip.last_shown_sec > 0.0 && warm_dt >= 0.0 && warm_dt <= NVE_TIP_WARM_SEC);
    if (!ready) return;

    app->hover_tooltip.visible_now = 1;
    app->hover_tooltip.last_shown_sec = now;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad_x = ui_sc(z, (f32)NVE_TIP_PAD_X, NVE_TIP_PAD_X_MIN);
    i32 pad_y = ui_sc(z, (f32)NVE_TIP_PAD_Y, NVE_TIP_PAD_Y_MIN);
    i32 gap = ui_sc(z, (f32)NVE_TIP_GAP, NVE_TIP_GAP_MIN);
    i32 margin = ui_sc(z, (f32)NVE_TIP_MARGIN, NVE_TIP_MARGIN_MIN);
    i32 max_w = i32_max(pad_x * 2 + 1, c->w - margin * 2);
    char *tip_buf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
    Str tip = ui_ellipsize_text(str_from_cstr(app->hover_tooltip.text), OS_FONT_REGULAR, f11,
                                i32_max(1, max_w - pad_x * 2), tip_buf, NOTE_TIP_CAP);
    if (tip.len <= 0) return;
    i32 tw = i32_min(max_w, os_text_width(OS_FONT_REGULAR, f11, tip) + pad_x * 2);
    i32 th_px = fm11.line_height + pad_y * 2;
    i32 tx = app->hover_tooltip.anchor_x - tw / 2;
    i32 ty = app->hover_tooltip.place_below
                 ? (app->hover_tooltip.anchor_y + gap)
                 : (app->hover_tooltip.anchor_y - th_px - gap);
    Rect r = rect_clamp_in(rect_make(tx, ty, tw, th_px), rect_make(0, 0, c->w, c->h), margin);
    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 2);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("tooltip"), r, UI_WF_NONE);
    draw_soft_shadow(c, r, NVE_TIP_SHAD_LAYERS, NVE_TIP_SHAD_ALPHA);
    draw_rect_fill(c, r, th->bar_bg);
    draw_rect_outline(c, r, th->bar_border, 1);
    draw_text(c, OS_FONT_REGULAR, f11, r.x + pad_x, r.y + pad_y, tip, th->text);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
}

static void note_draw_drop_overlay(NoteUi *ui) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm14 = os_font_metrics(OS_FONT_BOLD, f14);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, NVE_DROP_PAD_DP, NVE_DROP_PAD_MIN);
    i32 gap = ui_sc(z, NVE_DROP_GAP_DP, NVE_DROP_GAP_MIN);
    i32 avail_w = i32_max(NVE_DROP_MIN_W, c->w - NVE_DROP_EDGE_PAD);
    i32 avail_h = i32_max(NVE_DROP_MIN_H, c->h - NVE_DROP_EDGE_PAD);
    i32 cw = i32_min(ui_sc(z, NVE_DROP_W_DP, NVE_DROP_MIN_W), avail_w);
    i32 ch = i32_min(ui_sc(z, NVE_DROP_H_DP, NVE_DROP_MIN_H), avail_h);

    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect card = rect_clamp_in(rect_make((c->w - cw) / 2, (c->h - ch) / 2, cw, ch),
                              bounds, NVE_TIP_MARGIN);

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 2);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("drop_overlay"), bounds, UI_WF_NONE);
    draw_rect_fill(c, bounds, rgba(0, 0, 0, NVE_DROP_SCRIM_A));
    draw_soft_shadow(c, card, NVE_DROP_SHAD_LAY, NVE_DROP_SHAD_A);
    draw_rect_fill(c, card, th->bar_bg);
    draw_rect_outline(c, card, th->accent_bg, 2);

    NoteTab *tab = note_app_active_tab(app);
    b32 is_md = (tab && tab->lang == SYN_LANG_MARKDOWN) ? 1 : 0;
    Str sub_txt = is_md
                      ? STR("Files open in tabs \xC2\xB7 Images embed at cursor")
                      : STR("Files open in new tabs");
    i32 inner_w = i32_max(1, card.w - pad * 2);
    char *tbuf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
    char *sbuf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
    Str title = ui_ellipsize_text(STR("Drop files to open in NoteDesk"), OS_FONT_BOLD, f14, inner_w, tbuf, NOTE_TIP_CAP);
    Str sub = ui_ellipsize_text(sub_txt, OS_FONT_REGULAR, f12, inner_w, sbuf, NOTE_TIP_CAP);
    i32 tw = os_text_width(OS_FONT_BOLD, f14, title);
    i32 sw = os_text_width(OS_FONT_REGULAR, f12, sub);
    i32 tot_h = fm14.line_height + gap + fm12.line_height;
    i32 y0 = card.y + (card.h - tot_h) / 2;
    canvas_push_clip(c, card);
    draw_text(c, OS_FONT_BOLD, f14, card.x + (card.w - tw) / 2, y0, title, th->text);
    draw_text(c, OS_FONT_REGULAR, f12, card.x + (card.w - sw) / 2,
              y0 + fm14.line_height + gap, sub, th->muted_text);
    canvas_pop_clip(c);

    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
}

b32 note_app_save_frame_png_rect(NoteApp *app, const u32 *live_px, i32 live_w, i32 live_h,
                                 const Rect *crop_rect, const char *png_path,
                                 i32 *out_w, i32 *out_h, isize *out_bytes) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (out_bytes) *out_bytes = 0;
    if (!app || !png_path || !png_path[0]) return 0;

    i32 w = live_w;
    i32 h = live_h;
    const u32 *px = live_px;
    u32 *tmp_px = 0;
    if (!px || w <= 0 || h <= 0) {
        w = i32_clamp(NVE_CAPTURE_MIN_W, (app->saved_win.w >= NVE_CAPTURE_MIN_W) ? app->saved_win.w : NVE_CAPTURE_DEF_W, NVE_CAPTURE_MAX_DIM);
        h = i32_clamp(NVE_CAPTURE_MIN_H, (app->saved_win.h >= NVE_CAPTURE_MIN_H) ? app->saved_win.h : NVE_CAPTURE_DEF_H, NVE_CAPTURE_MAX_DIM);
        tmp_px = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
        if (!tmp_px) return 0;
        SwCanvas cv;
        canvas_init(&cv, tmp_px, w, h);
        OS_Input inp = { .win_w = w, .win_h = h, .visible = 1, .focused = 1,
                         .mouse_x = IDX_NONE, .mouse_y = IDX_NONE, .exposed = 1, .refresh_hz = OS_HZ_DEFAULT };
        b32 prev_skip = app->skip_bg_in_render;
        app->skip_bg_in_render = 1;
        app->fast_paint.valid = 0;
        app->pop_fast_paint.valid = 0;
        f64 now = (app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec();
        (void)note_app_update_and_render(app, &inp, &cv, now);
        app->skip_bg_in_render = prev_skip;
        px = tmp_px;
    }

    const u32 *enc_px = px;
    i32 enc_w = w;
    i32 enc_h = h;
    u32 *crop_px = 0;
    if (crop_rect) {
        i32 x0 = i32_clamp(0, crop_rect->x, w);
        i32 y0 = i32_clamp(0, crop_rect->y, h);
        enc_w = i32_clamp(x0, crop_rect->x + crop_rect->w, w) - x0;
        enc_h = i32_clamp(y0, crop_rect->y + crop_rect->h, h) - y0;
        crop_px = (enc_w > 0 && enc_h > 0) ? (u32 *)os_mem_alloc((usize)enc_w * (usize)enc_h * sizeof(u32)) : 0;
        if (!crop_px) {
            os_mem_free(tmp_px);
            return 0;
        }
        for (i32 row = 0; row < enc_h; ++row) {
            mem_copy(crop_px + (usize)row * (usize)enc_w,
                     px + (usize)(y0 + row) * (usize)w + (usize)x0, (usize)enc_w * sizeof(u32));
        }
        enc_px = crop_px;
    }

    u8 *png = 0;
    isize png_len = 0;
    b32 enc_ok = os_encode_png(enc_px, enc_w, enc_h, &png, &png_len);
    os_mem_free(crop_px);
    os_mem_free(tmp_px);
    if (!enc_ok || !png || png_len <= 0) {
        os_mem_free(png);
        return 0;
    }
    b32 wrote = os_fs_write_file_atomic(png_path, png, png_len);
    os_mem_free(png);
    if (!wrote) return 0;
    if (out_w) *out_w = enc_w;
    if (out_h) *out_h = enc_h;
    if (out_bytes) *out_bytes = png_len;
    return 1;
}

b32 note_app_save_frame_png(NoteApp *app, const u32 *live_px, i32 live_w, i32 live_h,
                            const char *png_path, i32 *out_w, i32 *out_h, isize *out_bytes) {
    return note_app_save_frame_png_rect(app, live_px, live_w, live_h, 0, png_path, out_w, out_h, out_bytes);
}
