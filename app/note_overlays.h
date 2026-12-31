#pragma once

/*
 * app/note_overlays.h — Agent Diagnostic/Review Overlays & Inlay Hint Pills (Pure C11).
 *
 * Included by app/note_views.c right before app/note_editor_view.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

enum {
    OVL_FILL_ALPHA      = 44,
    OVL_FILL_CUR_ALPHA  = 84,
    OVL_PILL_ALPHA      = 52,
    OVL_PILL_CUR_ALPHA  = 96,
    OVL_EDGE_ALPHA      = 170,
    OVL_WARN_R          = 229,
    OVL_WARN_G          = 169,
    OVL_WARN_B          = 59,
    OVL_BAR_W           = 3,
    OVL_BAR_W_MIN       = 2,
    OVL_UNDER_H         = 2,
    OVL_PILL_GAP_X      = 10,
    OVL_PILL_GAP_MIN    = 6,
    OVL_PILL_PAD_X      = 5,
    OVL_PILL_PAD_X_MIN  = 3,
    OVL_PILL_PAD_Y      = 1,
    OVL_PILL_FONT_SUB   = 2,
    OVL_PILL_MIN_W      = 18,
    OVL_PILL_NEXT_GAP   = 6,
    OVL_PILL_NEXT_MIN   = 4,
};

static inline Color ovl_kind_color(const ThemePalette *th, NoteOverlayKind kind) {
    if (kind == OVL_WARN) return rgba(OVL_WARN_R, OVL_WARN_G, OVL_WARN_B, RGBA_MAX);
    if (kind == OVL_ERR) return th->danger_fg;
    if (kind == OVL_HINT) return th->success_fg;
    return th->accent_bg;
}

static inline Color ovl_with_alpha(Color col, u8 alpha) {
    return rgba(col.r, col.g, col.b, alpha);
}

void note_overlays_clear(NoteApp *app) {
    if (!app) return;
    app->overlay_count = 0;
    app->overlay_cur = IDX_NONE;
    app->fast_paint.valid = 0;
}

b32 note_overlays_goto(NoteApp *app, i32 idx) {
    if (!app || !app->overlays || app->overlay_count <= 0) return 0;
    if (idx < 0 || idx >= app->overlay_count) return 0;
    const NoteOverlay *ov = &app->overlays[idx];
    if (ov->tab_idx >= 0 && ov->tab_idx < app->tab_count && ov->tab_idx != app->active_tab) {
        app->active_tab = ov->tab_idx;
        note_app_sync_window_title(app);
    }
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 0;
    i64 total_ln = doc_total_lines(&tab->doc);
    if (total_ln <= 0) return 0;

    i64 ln = i64_clamp(0, ov->line, total_ln - 1);
    i64 ls = 0;
    i64 le = 0;
    doc_line_bounds(&tab->doc, ln, &ls, &le, 0);
    i64 col = i64_clamp(0, (i64)ov->col_start, i64_max(0, le - ls));
    doc_move_cursor(&tab->doc, ls + col, 0);
    tab->preferred_x_px = IDX_NONE;
    app->overlay_cur = idx;
    app->focus = FOCUS_EDITOR;
    note_app_center_cursor(app, tab);
    if (ov->label[0]) {
        note_app_set_status_fmt(app, "Overlay %d/%d: %s", idx + 1, app->overlay_count, ov->label);
    } else {
        note_app_set_status_fmt(app, "Overlay %d/%d (Ln %lld, Col %lld)",
                                idx + 1, app->overlay_count, ln + 1, col + 1);
    }
    app->fast_paint.valid = 0;
    return 1;
}

b32 note_overlays_step(NoteApp *app, i32 delta) {
    if (!app || !app->overlays || app->overlay_count <= 0) return 0;
    i32 n = app->overlay_count;
    i32 cur = app->overlay_cur;
    i32 next = 0;
    if (cur < 0 || cur >= n) {
        next = (delta < 0) ? (n - 1) : 0;
    } else {
        i32 step = (delta == 0) ? 1 : delta;
        next = (cur + step) % n;
        if (next < 0) next += n;
    }
    return note_overlays_goto(app, next);
}

static Str ovl_fit_label(Arena *a, i32 px, Str s, i32 max_w) {
    if (s.len <= 0 || max_w <= 0) return STR_EMPTY;
    if (os_text_width(OS_FONT_REGULAR, px, s) <= max_w) return s;
    i32 ell_w = os_text_width(OS_FONT_REGULAR, px, STR("..."));
    if (ell_w >= max_w) return STR_EMPTY;
    isize keep = 0;
    for (isize i = 0; i < s.len;) {
        isize nxt = i + 1;
        while (nxt < s.len && (s.data[nxt] & UTF8_CONT_MASK) == UTF8_CONT_TAG) nxt++;
        if (os_text_width(OS_FONT_REGULAR, px, str_slice(s, 0, nxt)) + ell_w > max_w) break;
        keep = nxt;
        i = nxt;
    }
    return (keep > 0) ? str_fmt(a, "%.*s...", (i32)keep, s.cdata) : STR_EMPTY;
}

static b32 editor_draw_row_overlay_bg(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                      Str lstr, i64 line_idx, i32 seg_start, i32 seg_end,
                                      i32 row_y, i32 row_h, Rect text_r, i32 base_x,
                                      i32 fpx, f32 dpi, i32 eff_tab_w) {
    if (!app || !app->overlays || app->overlay_count <= 0) return 0;
    b32 drew = 0;
    i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (ov->tab_idx >= 0 && ov->tab_idx != app->active_tab) continue;
        if (ov->line != line_idx) continue;

        b32 is_cur = (oi == app->overlay_cur) ? 1 : 0;
        Color base_c = ovl_kind_color(th, ov->kind);
        Color fill_c = ovl_with_alpha(base_c, is_cur ? OVL_FILL_CUR_ALPHA : OVL_FILL_ALPHA);
        Color edge_c = ovl_with_alpha(base_c, is_cur ? RGBA_MAX : OVL_EDGE_ALPHA);

        if (ov->col_end > ov->col_start) {
            if (ov->col_start >= seg_end || ov->col_end <= seg_start) continue;
            i32 c0 = i32_clamp(seg_start, ov->col_start, seg_end);
            i32 c1 = i32_clamp(seg_start, ov->col_end, seg_end);
            if (c1 <= c0) continue;
            i32 x0 = base_x + note_measure_span_px(lstr, seg_start, c0, 0, OS_FONT_MONO, fpx, eff_tab_w);
            i32 x1 = base_x + note_measure_span_px(lstr, seg_start, c1, 0, OS_FONT_MONO, fpx, eff_tab_w);
            i32 rw = i32_max(2, x1 - x0);
            draw_rect_fill(c, rect_make(x0, row_y, rw, row_h), fill_c);
            i32 uh = is_cur ? OVL_UNDER_H : 1;
            draw_rect_fill(c, rect_make(x0, row_y + i32_max(0, row_h - uh), rw, uh), edge_c);
            drew = 1;
        } else {
            draw_rect_fill(c, rect_make(text_r.x, row_y, text_r.w, row_h), fill_c);
            draw_rect_fill(c, rect_make(text_r.x, row_y, bar_w, row_h), edge_c);
            drew = 1;
        }
    }
    return drew;
}

static void editor_draw_row_overlays(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                     Str lstr, i64 line_idx, i32 seg_start, i32 seg_end,
                                     i32 row_y, i32 row_h, b32 is_last_subrow, Rect text_r,
                                     i32 base_x, i32 fpx, f32 dpi, i32 eff_tab_w) {
    if (!app || !app->overlays || app->overlay_count <= 0 || !is_last_subrow) return;
    i32 ppx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)OVL_PILL_FONT_SUB, OVL_PILL_FONT_SUB));
    OS_FontMetrics pfm = os_font_metrics(OS_FONT_REGULAR, ppx);
    i32 pad_x = ui_sc(dpi, (f32)OVL_PILL_PAD_X, OVL_PILL_PAD_X_MIN);
    i32 pad_y = ui_sc(dpi, (f32)OVL_PILL_PAD_Y, OVL_PILL_PAD_Y);
    i32 gap_x = ui_sc(dpi, (f32)OVL_PILL_GAP_X, OVL_PILL_GAP_MIN);
    i32 next_gap = ui_sc(dpi, (f32)OVL_PILL_NEXT_GAP, OVL_PILL_NEXT_MIN);
    i32 min_w = ui_sc(dpi, (f32)OVL_PILL_MIN_W, OVL_PILL_MIN_W);

    i32 end_x = base_x + note_measure_span_px(lstr, seg_start, seg_end, 0, OS_FONT_MONO, fpx, eff_tab_w);
    i32 pill_x = i32_max(text_r.x + pad_x, end_x + gap_x);
    i32 max_r = text_r.x + text_r.w - pad_x;

    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (ov->tab_idx >= 0 && ov->tab_idx != app->active_tab) continue;
        if (ov->line != line_idx || !ov->label[0]) continue;

        i32 avail_tw = max_r - pill_x - pad_x * 2;
        if (avail_tw < min_w) break;

        Str lbl = ovl_fit_label(&app->frame, ppx, str_from_cstr(ov->label), avail_tw);
        if (lbl.len <= 0) break;

        b32 is_cur = (oi == app->overlay_cur) ? 1 : 0;
        Color base_c = ovl_kind_color(th, ov->kind);
        Color bg_c = ovl_with_alpha(base_c, is_cur ? OVL_PILL_CUR_ALPHA : OVL_PILL_ALPHA);
        Color bd_c = ovl_with_alpha(base_c, is_cur ? RGBA_MAX : OVL_EDGE_ALPHA);

        i32 tw = os_text_width(OS_FONT_REGULAR, ppx, lbl);
        i32 pw = i32_min(max_r - pill_x, tw + pad_x * 2);
        i32 ph = i32_min(i32_max(1, row_h - 2), pfm.line_height + pad_y * 2);
        i32 py = row_y + (row_h - ph) / 2;
        Rect pr = rect_make(pill_x, py, pw, ph);

        draw_rect_fill(c, pr, bg_c);
        draw_rect_outline(c, pr, bd_c, 1);
        canvas_push_clip(c, rect_intersect(text_r, pr));
        draw_text(c, OS_FONT_REGULAR, ppx, pr.x + pad_x, pr.y + (pr.h - pfm.line_height) / 2, lbl, th->text);
        canvas_pop_clip(c);

        pill_x += pw + next_gap;
    }
}
