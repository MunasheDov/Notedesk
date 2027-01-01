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
    NVE_FOLD_GUT_MIN    = 10,
    NVE_FOLD_CHEV_MIN   = 3,
    NVE_FOLD_PILL_GAP   = 4,
    NVE_FOLD_PILL_PAD   = 6,
    NVE_FOLD_PILL_MIN_H = 12,
    NVE_FOLD_PILL_BG_A  = 40,
    NVE_SEARCH_TAB_MIN  = 22,
    NVE_SEARCH_BODY_MIN = 48,
};

static const f32 NVE_VIS_SPLIT_MIN_DP = 640.0f;
static const f32 NVE_DROP_W_DP        = 380.0f;
static const f32 NVE_DROP_H_DP        = 104.0f;
static const f32 NVE_DROP_PAD_DP      = 18.0f;
static const f32 NVE_DROP_GAP_DP      = 8.0f;
static const f32 NVE_FOLD_GUT_DP      = 12.0f;
static const f32 NVE_FOLD_CHEV_DP     = 3.5f;
static const f32 NVE_FOLD_PILL_G_DP   = 6.0f;
static const f32 NVE_SEARCH_TAB_DP    = 26.0f;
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

/* ---- Wave 24/25: v3 Cleanup, Async Find Badge, Code Folding, Multi-Cursor & Search Dock ---- */

void note_tab_free_v3_ext(NoteTab *tab) {
    if (!tab || !tab->v3_ext) return;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    note_fold_free(ext);
    os_mem_free(ext);
    tab->v3_ext = 0;
}

void note_app_free_v3_app(NoteApp *app) {
    if (!app || !app->v3_app) return;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    note_async_find_free(app);
    note_spell_free(v3);
    note_proj_search_free(v3);
    os_mem_free(v3);
    app->v3_app = 0;
}

b32 note_proj_search_is_busy(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->proj_search) return 0;
    NoteProjSearch *ps = (NoteProjSearch *)v3->proj_search;
    os_mutex_lock(ps->lock);
    b32 busy = (ps->searching || ps->req_pending) ? 1 : 0;
    os_mutex_unlock(ps->lock);
    return busy;
}

static void note_v3_draw_find_match_badge(NoteUi *ui, NoteTab *tab, Rect *io_r1,
                                          i32 f12, i32 lh12, i32 gap_m) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    if (!tab || app->find_box.len <= 0) {
        app->find_regex_err = 0;
        if (note_async_find_is_busy(app)) {
            note_async_find_request(app, tab, STR_EMPTY, 0, 0, 0);
        }
        return;
    }

    Str q = textbox_str(&app->find_box);
    u64 qh = naf_query_hash(q, app->find_case_sensitive, app->find_whole_word, app->find_regex);
    if (app->find_count_gen != tab->doc.edit_gen || app->find_query_hash != qh ||
        app->find_count_tab_uid != tab->tab_uid) {
        if (tab->doc.total_bytes > (i64)NAF_LARGE_FILE_BYTES) {
            note_async_find_request(app, tab, q, app->find_case_sensitive,
                                    app->find_whole_word, app->find_regex);
        } else {
            b32 bad = 0;
            b32 capped = 0;
            if (app->find_regex) {
                app->find_match_count = doc_count_matches_regex(
                    &tab->doc, q, app->find_case_sensitive, NOTE_MAX_FIND_COUNT, &bad);
                capped = (!bad && app->find_match_count >= NOTE_MAX_FIND_COUNT) ? 1 : 0;
            } else {
                app->find_match_count = doc_count_matches_ex2(
                    &tab->doc, q, app->find_case_sensitive, app->find_whole_word,
                    NOTE_MAX_FIND_COUNT, &capped);
            }
            app->find_regex_err = app->find_regex ? bad : 0;
            app->find_count_gen = tab->doc.edit_gen;
            app->find_count_tab_uid = tab->tab_uid;
            app->find_query_hash = qh;
            app->find_count_capped = capped;
        }
    }

    b32 busy = note_async_find_is_busy(app);
    b32 is_err = (!busy && app->find_regex_err) ? 1 : 0;
    Str cnt_s = busy
        ? note_tr(app, STR("Searching\xE2\x80\xA6"))
        : (is_err
               ? note_tr(app, STR("Bad regex"))
               : (app->find_count_capped
                      ? note_tr_fmt1(app, I18N_KEY_FIND_MATCH_CAPPED,
                                     str_fmt(&app->frame, "%d", app->find_match_count))
                      : note_tr_plural(app, I18N_KEY_FIND_MATCH_ONE,
                                       I18N_KEY_FIND_MATCH_FEW,
                                       I18N_KEY_FIND_MATCH_MANY, app->find_match_count)));
    i32 cw = os_text_width(is_err ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, cnt_s);
    i32 need_w = is_err ? (cw + NC_STAT_PILL_PAD + gap_m) : (cw + gap_m * 2);
    if (io_r1->w < need_w) return;

    (void)rect_cut_left(io_r1, gap_m);
    if (is_err) {
        Rect br = rect_cut_left(io_r1, cw + NC_STAT_PILL_PAD);
        draw_rect_fill(c, br, rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b, NC_BADGE_BG_A));
        draw_rect_outline(c, br, th->danger_fg, 1);
        draw_text(c, OS_FONT_BOLD, f12, br.x + NC_STAT_PILL_PAD / 2,
                  br.y + (br.h - lh12) / 2, cnt_s, th->danger_fg);
    } else {
        Color tcol = (busy || app->find_match_count > 0) ? th->muted_text : th->danger_fg;
        draw_text(c, OS_FONT_REGULAR, f12, io_r1->x, io_r1->y + (io_r1->h - lh12) / 2, cnt_s, tcol);
    }
}

static i32 note_v3_fold_gutter_extra(const NoteApp *app, const NoteTab *tab) {
    if (!tab || tab->md_wysiwyg || tab->word_mode) return 0;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->fold.count <= 0) return 0;
    return ui_sc(editor_dpi(app), NVE_FOLD_GUT_DP, NVE_FOLD_GUT_MIN);
}

static Rect note_v3_fold_chevron_rect(Rect gutter_r, i32 row_y, i32 row_h, f32 dpi) {
    i32 fw = i32_min(gutter_r.w, ui_sc(dpi, NVE_FOLD_GUT_DP, NVE_FOLD_GUT_MIN));
    return rect_make(gutter_r.x + gutter_r.w - fw - 1, row_y, fw, i32_max(1, row_h));
}

static Rect note_v3_fold_pill_rect_at(i32 end_x, i32 row_y, i32 lh, i32 fpx, f32 dpi) {
    i32 gap = ui_sc(dpi, NVE_FOLD_PILL_G_DP, NVE_FOLD_PILL_GAP);
    i32 pad = ui_sc(dpi, (f32)NVE_FOLD_PILL_PAD, NVE_FOLD_PILL_GAP);
    i32 ew = os_text_width(OS_FONT_BOLD, fpx, STR("\xE2\x80\xA6"));
    i32 ph = i32_max(NVE_FOLD_PILL_MIN_H, lh - 2);
    return rect_make(end_x + gap, row_y + (lh - ph) / 2, ew + pad * 2, ph);
}

static Rect note_v3_fold_pill_rect(Str lstr, i32 seg_start, i32 seg_end, i32 base_x,
                                   i32 row_y, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w) {
    i32 end_x = base_x + note_measure_span_px(lstr, seg_start, seg_end, 0,
                                              OS_FONT_MONO, fpx, eff_tab_w);
    return note_v3_fold_pill_rect_at(end_x, row_y, lh, fpx, dpi);
}

static b32 note_v3_fold_interact(NoteUi *ui, NoteTab *tab, const void *rows_v,
                                 const Str *row_lines, i32 row_count, Rect gutter_r,
                                 Rect text_r, i32 base_x, i32 lh, i32 fpx,
                                 f32 dpi, i32 eff_tab_w) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->fold.count <= 0 || !rows_v || row_count <= 0) return 0;
    const VisRowInfo *rows = (const VisRowInfo *)rows_v;
    const OS_Input *inp = ui->f.inp;

    for (i32 ri = 0; ri < row_count; ++ri) {
        const VisRowInfo *vr = &rows[ri];
        if (gutter_r.w > 0 && vr->subrow == 0 && note_fold_region_at_line(tab, vr->line_idx) >= 0) {
            i32 ch = i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot);
            Rect cr = note_v3_fold_chevron_rect(gutter_r, vr->y + vr->md_pad_top, ch, dpi);
            if (ui_region_contains(cr, inp->mouse_x, inp->mouse_y)) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (inp->btn_pressed[OS_MBTN_LEFT]) {
                    (void)note_fold_toggle_at_line(ui->app, tab, vr->line_idx);
                    tab->max_scroll_valid = 0;
                    ui->app->fast_paint.valid = 0;
                    *ui->f.needs_redraw = 1;
                    return 1;
                }
            }
        }
        if (vr->is_last_subrow && note_fold_is_collapsed(tab, vr->line_idx)) {
            i32 py = vr->y + vr->md_pad_top;
            i32 ph = (vr->md_kind != MD_ROW_RAW)
                ? i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot)
                : lh;
            Rect pr = note_v3_fold_pill_rect(row_lines[ri], vr->seg_start, vr->seg_end,
                                             base_x, py, ph, fpx, dpi, eff_tab_w);
            Rect cpr = rect_intersect(pr, text_r);
            if (cpr.w > 0 && cpr.h > 0 && ui_region_contains(cpr, inp->mouse_x, inp->mouse_y)) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (inp->btn_pressed[OS_MBTN_LEFT]) {
                    (void)note_fold_toggle_at_line(ui->app, tab, vr->line_idx);
                    tab->max_scroll_valid = 0;
                    ui->app->fast_paint.valid = 0;
                    *ui->f.needs_redraw = 1;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static void note_v3_draw_fold_gutter(SwCanvas *c, const ThemePalette *th, const OS_Input *inp,
                                     b32 hot, const NoteTab *tab, i64 line_idx,
                                     Rect gutter_r, i32 row_y, i32 row_h, f32 dpi) {
    if (note_fold_region_at_line(tab, line_idx) < 0) return;
    b32 collapsed = note_fold_is_collapsed(tab, line_idx);
    Rect cr = note_v3_fold_chevron_rect(gutter_r, row_y, row_h, dpi);
    b32 hov = hot && ui_region_contains(cr, inp->mouse_x, inp->mouse_y);
    Color fg = hov ? th->text : (collapsed ? th->accent_bg : th->gutter_fg);
    i32 r = ui_sc(dpi, NVE_FOLD_CHEV_DP, NVE_FOLD_CHEV_MIN);
    i32 cx = cr.x + cr.w / 2;
    i32 cy = cr.y + cr.h / 2;
    if (collapsed) {
        for (i32 dx = 0; dx <= r; ++dx) {
            i32 hh = r - dx;
            draw_rect_fill(c, rect_make(cx - r / 2 + dx, cy - hh, 1, hh * 2 + 1), fg);
        }
    } else {
        for (i32 dy = 0; dy <= r; ++dy) {
            i32 hw = r - dy;
            draw_rect_fill(c, rect_make(cx - hw, cy - r / 2 + dy, hw * 2 + 1, 1), fg);
        }
    }
}

static void note_v3_draw_fold_pill_at(SwCanvas *c, const ThemePalette *th, const OS_Input *inp,
                                      b32 hot, const NoteTab *tab, i64 line_idx,
                                      i32 end_x, i32 row_y, i32 lh, i32 fpx, f32 dpi) {
    if (!note_fold_is_collapsed(tab, line_idx)) return;
    Rect pr = note_v3_fold_pill_rect_at(end_x, row_y, lh, fpx, dpi);
    b32 hov = hot && ui_region_contains(pr, inp->mouse_x, inp->mouse_y);
    Color bg = hov ? th->hover_bg
                   : rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NVE_FOLD_PILL_BG_A);
    Color fg = hov ? th->text : th->muted_text;
    draw_rect_fill(c, pr, bg);
    draw_rect_outline(c, pr, hov ? th->accent_bg : th->bar_border, 1);
    OS_FontMetrics pfm = os_font_metrics(OS_FONT_BOLD, fpx);
    Str ell = STR("\xE2\x80\xA6");
    i32 ew = os_text_width(OS_FONT_BOLD, fpx, ell);
    draw_text(c, OS_FONT_BOLD, fpx, pr.x + (pr.w - ew) / 2,
              pr.y + (pr.h - pfm.line_height) / 2, ell, fg);
}

static b32 note_v3_draw_sel_span(SwCanvas *c, const ThemePalette *th, Str lstr,
                                 i64 line_doc_start, i32 seg_start, i32 seg_end,
                                 b32 is_last_subrow, i64 slo, i64 shi,
                                 i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 eff_tab_w) {
    if (shi <= slo) return 0;
    i64 row_lo = line_doc_start + (i64)seg_start;
    i64 row_hi = line_doc_start + (i64)seg_end;
    i64 ov_lo = i64_max(slo, row_lo);
    i64 ov_hi = i64_min(shi, row_hi);
    b32 past_eol = is_last_subrow && slo <= row_hi && shi > row_hi;
    if (ov_hi <= ov_lo && !past_eol) return 0;
    i32 bx0 = (ov_hi > ov_lo) ? (i32)(ov_lo - line_doc_start) : seg_end;
    i32 bx1 = (ov_hi > ov_lo) ? (i32)(ov_hi - line_doc_start) : seg_end;
    i32 sx0 = base_x + note_measure_span_px(lstr, seg_start, bx0, 0, OS_FONT_MONO, fpx, eff_tab_w);
    i32 sx1 = base_x + note_measure_span_px(lstr, seg_start, bx1, 0, OS_FONT_MONO, fpx, eff_tab_w);
    if (past_eol) sx1 += i32_max(NE_SEL_EOL_MIN_W, fpx / 2);
    draw_rect_fill(c, rect_make(sx0, row_y, i32_max(2, sx1 - sx0), lh), th->sel_bg);
    return 1;
}

static b32 note_v3_draw_sel_row(SwCanvas *c, const ThemePalette *th, const NoteTab *tab,
                                Str lstr, i64 line_doc_start, i32 seg_start, i32 seg_end,
                                b32 is_last_subrow, b32 has_sel, i64 sel_lo, i64 sel_hi,
                                i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 eff_tab_w) {
    b32 hit = 0;
    if (has_sel && note_v3_draw_sel_span(c, th, lstr, line_doc_start, seg_start, seg_end,
                                         is_last_subrow, sel_lo, sel_hi,
                                         base_x, row_y, lh, fpx, eff_tab_w)) {
        hit = 1;
    }
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return hit;
    i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
    for (i32 k = 0; k < cnt; ++k) {
        NoteSubCursor sc = ext->mc.curs[k];
        if (!sc.has_sel || sc.cur == sc.anc) continue;
        if (note_v3_draw_sel_span(c, th, lstr, line_doc_start, seg_start, seg_end,
                                  is_last_subrow, i64_min(sc.cur, sc.anc), i64_max(sc.cur, sc.anc),
                                  base_x, row_y, lh, fpx, eff_tab_w)) {
            hit = 1;
        }
    }
    return hit;
}

static void note_v3_draw_row_decor(NoteApp *app, const NoteTab *tab, SwCanvas *c,
                                   const ThemePalette *th, const OS_Input *inp, b32 hot,
                                   i64 line_idx, Str lstr, i64 line_doc_start,
                                   i32 seg_start, i32 seg_end, b32 is_last_subrow,
                                   i32 base_x, i32 row_y, i32 text_dy, i32 ascent,
                                   i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w, i32 caret_w) {
    if (app->spell_check) {
        note_spell_draw_line_waves(c, app, tab, lstr, seg_start, seg_end,
                                   OS_FONT_MONO, fpx, eff_tab_w, base_x,
                                   row_y + text_dy + ascent, th->danger_fg);
    }
    if (is_last_subrow && note_fold_is_collapsed(tab, line_idx)) {
        i32 end_x = base_x + note_measure_span_px(lstr, seg_start, seg_end, 0,
                                                  OS_FONT_MONO, fpx, eff_tab_w);
        note_v3_draw_fold_pill_at(c, th, inp, hot, tab, line_idx, end_x, row_y, lh, fpx, dpi);
    }
    if (app->focus != FOCUS_EDITOR || app->popover != POP_NONE || !inp->focused || !app->caret_visible) {
        return;
    }
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return;
    i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
    for (i32 k = 0; k < cnt; ++k) {
        i64 rel = ext->mc.curs[k].cur - line_doc_start;
        b32 on_seg = (rel >= (i64)seg_start && rel < (i64)seg_end) ||
                     (is_last_subrow && rel == (i64)seg_end);
        if (!on_seg) continue;
        i32 cx = base_x + note_measure_span_px(lstr, seg_start, (i32)rel, 0,
                                               OS_FONT_MONO, fpx, eff_tab_w);
        draw_rect_fill(c, rect_make(cx, row_y + 1, caret_w, i32_max(NE_CARET_MIN_H, lh - 2)),
                       th->caret);
    }
}

static void note_v3_box_sel_begin(NoteApp *app, NoteTab *tab, i64 hit_off) {
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return;
    i64 sln = doc_line_from_offset(&tab->doc, hit_off);
    i32 scol = (i32)doc_col_from_offset(&tab->doc, hit_off);
    ext->mc.box_dragging = 1;
    ext->mc.box_start_line = sln;
    ext->mc.box_start_col = scol;
    note_mc_set_box_sel(app, tab, sln, scol, sln, scol);
    tab->selecting_text = 0;
    tab->selecting_dragged = 0;
    tab->drag_text_state = DRAG_TEXT_IDLE;
}

static void note_v3_editor_lclick(NoteUi *ui, NoteTab *tab, f32 dpi,
                                  b32 has_sel, i64 sel_lo, i64 sel_hi,
                                  i64 hit_off, i64 hit_line) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f64 now_t = ui->now_sec;
    i32 dbl_dist = ui_sc(dpi, (f32)NE_DBLCLK_DIST, NE_DBLCLK_DIST);
    b32 same_spot = (i32_abs(inp->mouse_x - tab->last_click_x) <= dbl_dist &&
                     i32_abs(inp->mouse_y - tab->last_click_y) <= dbl_dist);
    b32 rapid_multi = (tab->click_count > 0 && same_spot &&
                       (now_t - tab->last_click_t) >= 0.0 &&
                       (now_t - tab->last_click_t) <= NE_DBLCLK_SEC);
    tab->click_count = rapid_multi
        ? ((tab->click_count >= NE_CLICK_LINE) ? 1 : (tab->click_count + 1))
        : 1;
    tab->last_click_t = now_t;
    tab->last_click_x = inp->mouse_x;
    tab->last_click_y = inp->mouse_y;

    b32 alt = (inp->mods & OS_MOD_ALT) != 0;
    b32 shift = (inp->mods & OS_MOD_SHIFT) != 0;
    if (alt) {
        note_v3_box_sel_begin(app, tab, hit_off);
        return;
    }
    note_mc_clear(tab);
    if (editor_drag_text_try_begin(tab, inp, has_sel, shift, rapid_multi, sel_lo, sel_hi, hit_off)) {
        return;
    }
    if (tab->click_count == NE_CLICK_WORD) {
        i64 w0 = 0;
        i64 w1 = 0;
        doc_expand_word_at(&tab->doc, hit_off, &w0, &w1);
        tab->click_anchor_lo = w0;
        tab->click_anchor_hi = w1;
        tab->doc.sel_anchor = w0;
        tab->doc.cursor = w1;
        tab->doc.has_sel = (w1 > w0);
    } else if (tab->click_count >= NE_CLICK_LINE) {
        i64 ls = 0;
        i64 le = 0;
        i64 lnext = 0;
        doc_line_bounds(&tab->doc, hit_line, &ls, &le, &lnext);
        tab->click_anchor_lo = ls;
        tab->click_anchor_hi = lnext;
        tab->doc.sel_anchor = ls;
        tab->doc.cursor = lnext;
        tab->doc.has_sel = (lnext > ls);
    } else {
        doc_move_cursor(&tab->doc, hit_off, shift);
        tab->click_anchor_lo = hit_off;
        tab->click_anchor_hi = hit_off;
    }
    tab->selecting_text = 1;
    tab->selecting_dragged = 0;
    tab->sel_press_x = inp->mouse_x;
    tab->sel_press_y = inp->mouse_y;
}

static void note_v3_box_sel_drag(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                                 i64 drag_off, b32 has_rows) {
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (!ext || !ext->mc.box_dragging) return;
    if (!inp->btn_down[OS_MBTN_LEFT] || app->focus != FOCUS_EDITOR) {
        ext->mc.box_dragging = 0;
        return;
    }
    if (!has_rows) return;
    i64 cln = doc_line_from_offset(&tab->doc, drag_off);
    i32 ccol = (i32)doc_col_from_offset(&tab->doc, drag_off);
    note_mc_set_box_sel(app, tab, ext->mc.box_start_line, ext->mc.box_start_col, cln, ccol);
}

static b32 note_v3_mc_handle_key(NoteApp *app, NoteTab *tab, OS_Key k, u32 m,
                                 f64 now_sec, b32 *io_edited, b32 *io_moved) {
    if (note_mc_count(tab) <= 1) return 0;
    b32 ctrl  = (m & OS_MOD_CTRL) != 0;
    b32 shift = (m & OS_MOD_SHIFT) != 0;
    b32 alt   = (m & OS_MOD_ALT) != 0;
    if (k == OS_KEY_ESCAPE) {
        note_mc_clear(tab);
        doc_clear_sel(&tab->doc);
        tab->preferred_x_px = IDX_NONE;
        app->fast_paint.valid = 0;
        *io_moved = 1;
        return 1;
    }
    if (ctrl && k == OS_KEY_C) {
        note_mc_copy(app, tab);
        return 1;
    }
    if (ctrl && k == OS_KEY_V) {
        Str clip = os_clipboard_get(&app->frame);
        if (clip.len > 0 && note_mc_insert_text(app, tab, clip, now_sec)) *io_edited = 1;
        return 1;
    }
    if (k == OS_KEY_RETURN && !alt) {
        if (note_mc_insert_text(app, tab, STR("\n"), now_sec)) *io_edited = 1;
        return 1;
    }
    if (k == OS_KEY_BACKSPACE) {
        if (note_mc_backspace(app, tab, now_sec)) *io_edited = 1;
        return 1;
    }
    if (k == OS_KEY_DELETE) {
        if (note_mc_delete(app, tab, now_sec)) *io_edited = 1;
        return 1;
    }
    if (!ctrl && !alt) {
        i32 mk = IDX_NONE;
        if (k == OS_KEY_LEFT) mk = NOTE_MC_MOVE_LEFT;
        else if (k == OS_KEY_RIGHT) mk = NOTE_MC_MOVE_RIGHT;
        else if (k == OS_KEY_HOME) mk = NOTE_MC_MOVE_HOME;
        else if (k == OS_KEY_END) mk = NOTE_MC_MOVE_END;
        if (mk >= 0) {
            note_mc_move(tab, mk, shift);
            tab->preferred_x_px = IDX_NONE;
            *io_moved = 1;
            return 1;
        }
    }
    return 0;
}

static b32 note_views_ext_escape_dock(NoteApp *app, OS_Key k, b32 *out_redraw) {
    if (k == OS_KEY_ESCAPE && app->show_search_panel && app->focus == FOCUS_SEARCH_PANEL &&
        note_proj_search_is_folder_mode(app)) {
        NoteProjSearch *ps = nps_ensure_state(app);
        if (ps) nps_close_panel(app, ps, out_redraw);
        return 1;
    }
    return note_views_w4_escape_dock(app, k, out_redraw);
}

static void note_views_ext_draw_search_dock(NoteUi *ui, Rect dock_r) {
    NoteApp *app = ui->app;
    if (note_proj_search_is_folder_mode(app)) {
        note_proj_search_draw(ui, dock_r);
        return;
    }
    SwCanvas *c = ui->f.c;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 strip_h = ui_sc(z, NVE_SEARCH_TAB_DP, NVE_SEARCH_TAB_MIN);
    if (dock_r.h > strip_h + NVE_SEARCH_BODY_MIN) {
        Rect strip = rect_cut_top(&dock_r, strip_h);
        note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("search_mode_bar"), strip, UI_WF_NONE);
        draw_rect_fill(c, strip, ui->th->bar_bg);
        draw_rect_fill(c, rect_get_top(strip, 1), ui->th->bar_border);
        i32 gap_m = ui_sc(z, (f32)NPS_GAP_M, NPS_GAP_S);
        i32 pad_y = ui_sc(z, (f32)NPS_PAD_Y, NPS_GAP_XS);
        Rect row = rect_pad_xy(rect_make(strip.x, strip.y + 1, strip.w, i32_max(1, strip.h - 1)),
                               gap_m, pad_y);
        Rect tp = rect_cut_left(&row, nps_btn_w(z, f12, STR("Open Tabs")));
        (void)ui_button(&ui->f, tp, STR("Open Tabs"), f12, 1, 1, 1, 0);
        (void)rect_cut_left(&row, NPS_GAP_XS);
        Rect fp = rect_cut_left(&row, nps_btn_w(z, f12, STR("Folder")));
        if (ui_button(&ui->f, fp, STR("Folder"), f12, 1, 0, 0, 0).clicked) {
            Str prev_q = textbox_str(&app->search_panel_box);
            note_proj_search_open(app);
            if (prev_q.len > 0) {
                NoteProjSearch *ps = nps_ensure_state(app);
                if (ps) {
                    textbox_set(&ps->query_box, prev_q);
                    nps_start_scan(app, ps);
                }
            }
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        note_surface_end(c);
    }
    note_search_panel_draw(ui, dock_r);
}

static void note_views_ext_layout_docks(NoteUi *ui, Rect *io_ed_r) {
    (void)note_views_layout_and_draw_docks;
    if (!ui || !ui->app || !io_ed_r || io_ed_r->w <= 0 || io_ed_r->h <= 0) return;
    NoteApp *app = ui->app;
    NoteTab *tab = note_app_active_tab(app);
    f32 z = ui->f.scale;

    if (tab && tab->word_mode && !app->distraction_free && !tab->is_diff && !tab->hex_mode) {
        i32 bar_h = ui_sc(z, NVD_WBAR_H_DP, NVD_WBAR_MIN_H);
        if (io_ed_r->h > bar_h + NVD_MIN_EDITOR_H) {
            note_word_draw_format_bar(ui, rect_cut_top(io_ed_r, bar_h));
        }
    }
    if (app->show_outline && io_ed_r->w >= NVD_OUTLINE_MIN_EDW) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        Rect side_r = {0};
        b32 committed = 0;
        if (v3 && note_sidebar_cut_with_resize(ui, io_ed_r, &v3->outline_resize, STR("outline_resize"),
                                               NVD_OUTLINE_W_DP, NVD_OUTLINE_MIN_DP, NVD_OUTLINE_MAX_DP,
                                               NVD_OUTLINE_MIN_W, NVD_OUTLINE_REM_W, &side_r, &committed)) {
            if (committed) note_app_mark_config_dirty(app, 0, ui->now_sec);
            NoteUi side_ui = *ui;
            if (v3->outline_resize.dragging || committed) side_ui.f.allow_input = 0;
            note_word_draw_outline(&side_ui, side_r);
        }
    }
    b32 show_search = (app->show_search_panel && io_ed_r->h >= NVD_SEARCH_MIN_EDH) ? 1 : 0;
    b32 show_codes = (app->show_reveal_codes && io_ed_r->h >= NVD_CODES_MIN_EDH) ? 1 : 0;
    b32 pick_search = (show_search && (app->focus == FOCUS_SEARCH_PANEL || !show_codes)) ? 1 : 0;
    if (pick_search || show_codes) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        Rect dock_r = {0};
        b32 dcommit = 0;
        if (v3 && note_bottom_dock_cut_with_resize(ui, io_ed_r,
                                                   pick_search ? &v3->search_dock_resize : &v3->codes_dock_resize,
                                                   pick_search ? STR("search_dock_resize") : STR("codes_dock_resize"),
                                                   pick_search ? NVD_SEARCH_H_DP : NVD_CODES_H_DP,
                                                   pick_search ? NVD_SEARCH_MIN_H_DP : NVD_CODES_MIN_H_DP,
                                                   pick_search ? NVD_SEARCH_MAX_H_DP : NVD_CODES_MAX_H_DP,
                                                   pick_search ? NVD_SEARCH_MIN_H : NVD_CODES_MIN_H,
                                                   NVD_DOCK_REM_MIN_H, &dock_r, &dcommit)) {
            NoteUi dock_ui = *ui;
            if ((pick_search ? v3->search_dock_resize.dragging : v3->codes_dock_resize.dragging) || dcommit) dock_ui.f.allow_input = 0;
            if (pick_search) note_views_ext_draw_search_dock(&dock_ui, dock_r);
            else note_word_draw_reveal_codes(&dock_ui, dock_r);
        }
    }
    tab = note_app_active_tab(app);
    if (tab && tab->word_mode && !tab->is_diff && !tab->hex_mode) {
        i32 ruler_h = ui_sc(z, NVD_RULER_H_DP, NVD_RULER_MIN_H);
        if (io_ed_r->h > ruler_h + NVD_MIN_EDITOR_H) {
            Rect ruler_r = rect_cut_top(io_ed_r, ruler_h);
            i32 sb_w = ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W);
            i32 avail_w = i32_max(1, io_ed_r->w - sb_w);
            i32 gutter_w = editor_gutter_width(app, tab);
            i32 margin_x = editor_margin_px(app, tab, avail_w, editor_font_px(app), gutter_w);
            i32 page_x = io_ed_r->x + margin_x + gutter_w;
            i32 page_w = i32_max(1, avail_w - margin_x * 2 - gutter_w);
            note_word_draw_ruler(ui, ruler_r, page_x, page_w);
        }
    }
}

/* ---- Wave 16/17 Viewport Dispatch & Left Directory Browser ---- */

static void note_views_ext_draw_single_pane(NoteUi *ui, Rect pane_r) {
    NoteTab *tab = note_app_active_tab(ui->app);
    if (tab && !tab->is_diff) note_draw_file_banner(ui, tab, &pane_r);
    if (tab && tab->view_id == VIEW_BIN_INFO && !tab->is_diff) {
        note_bin_draw_viewport(ui, tab, pane_r);
        ui->app->fast_paint.valid = 0;
        return;
    }
    if (tab && tab->view_id == VIEW_VISUAL_PREVIEW && !tab->is_diff) {
        i32 min_split_w = ui_sc(ui->f.scale, NVE_VIS_SPLIT_MIN_DP, NVE_VIS_SPLIT_MIN_W);
        if (tab->doc.is_binary || pane_r.w < min_split_w) {
            note_vis_preview_draw_pane(ui, tab, pane_r);
        } else {
            NoteAppV3State *v3 = note_app_v3_ensure(ui->app);
            Rect left_r = {0};
            Rect right_r = {0};
            b32 committed = 0;
            b32 dragging = v3 ? note_ratio_split_h(ui, pane_r, &v3->vis_preview_split,
                                                   STR("vis_preview_split"),
                                                   NSPLIT_RATIO_DEF, NSPLIT_RATIO_MIN, NSPLIT_RATIO_MAX,
                                                   NSPLIT_MIN_PANE_W, &left_r, &right_r, &committed) : 0;
            if (committed) note_app_mark_config_dirty(ui->app, 0, ui->now_sec);
            NoteUi sub_ui = *ui;
            if (dragging) sub_ui.f.allow_input = 0;
            draw_editor_viewport(&sub_ui, tab, left_r);
            note_vis_preview_draw_pane(&sub_ui, tab, right_r);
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
    b32 resizing_side = note_dir_browser_layout_and_draw(ui, &ed_r);
    note_views_ext_layout_docks(ui, &ed_r);
    const NoteAppV3State *v3 = note_app_v3_get(ui->app);
    if (v3 && (v3->outline_resize.dragging || v3->search_dock_resize.dragging || v3->codes_dock_resize.dragging)) {
        resizing_side = 1;
    }
    ca->editor_rect = ed_r;
    NoteUi pane_ui = *ui;
    if (resizing_side || note_addr_bar_dropdown_hit(ui->app, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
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
