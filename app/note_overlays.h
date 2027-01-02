#pragma once

/*
 * app/note_overlays.h — Agent Diagnostic/Review Overlays, Tufte Side-by-Side Margin Cards
 *                       & Sticky Offset-Tracked Inlays (Pure C11).
 *
 * Included by app/note_views.c right before app/note_editor_view.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

enum {
    OVL_FILL_ALPHA         = 44,
    OVL_FILL_CUR_ALPHA     = 84,
    OVL_PILL_ALPHA         = 52,
    OVL_PILL_CUR_ALPHA     = 96,
    OVL_EDGE_ALPHA         = 170,
    OVL_WARN_R             = 229,
    OVL_WARN_G             = 169,
    OVL_WARN_B             = 59,
    OVL_BAR_W              = 3,
    OVL_BAR_W_MIN          = 2,
    OVL_UNDER_H            = 2,
    OVL_PILL_GAP_X         = 10,
    OVL_PILL_GAP_MIN       = 6,
    OVL_PILL_PAD_X         = 5,
    OVL_PILL_PAD_X_MIN     = 3,
    OVL_PILL_PAD_Y         = 1,
    OVL_PILL_FONT_SUB      = 2,
    OVL_PILL_MIN_W         = 18,
    OVL_PILL_NEXT_GAP      = 6,
    OVL_PILL_NEXT_MIN      = 4,
    OVL_TUFTE_MIN_W_DP     = 180,
    OVL_TUFTE_MIN_W_MIN    = 140,
    OVL_TUFTE_MAX_W_DP     = 320,
    OVL_TUFTE_MAX_W_MIN    = 220,
    OVL_TUFTE_GUTTER_DP    = 12,
    OVL_TUFTE_GUTTER_MIN   = 8,
    OVL_TUFTE_PAD_R_DP     = 10,
    OVL_TUFTE_PAD_R_MIN    = 6,
    OVL_TUFTE_CARD_PAD_X   = 8,
    OVL_TUFTE_CARD_PAD_MIN = 5,
    OVL_TUFTE_CARD_PAD_Y   = 5,
    OVL_TUFTE_CARD_PY_MIN  = 3,
    OVL_TUFTE_CARD_GAP_Y   = 6,
    OVL_TUFTE_CARD_GAP_MIN = 4,
    OVL_TUFTE_LINE_GAP     = 2,
    OVL_TUFTE_MAX_LINES    = 4,
    OVL_TUFTE_FILL_A       = 24,
    OVL_TUFTE_FILL_CUR_A   = 46,
    OVL_TUFTE_LEADER_A     = 115,
    OVL_TUFTE_LEADER_CUR_A = 205,
    OVL_HOVER_MAX_LINES    = 8,
    OVL_HOVER_MAX_W_DP     = 360,
    OVL_HOVER_MAX_W_MIN    = 240,
    OVL_HOVER_GAP_DP       = 6,
    OVL_HOVER_GAP_MIN      = 4,
    OVL_HOVER_SHAD_LAYERS  = 3,
    OVL_HOVER_SHAD_A       = 56,
    OVL_CLOSE_SZ_DP        = 16,
    OVL_CLOSE_SZ_MIN       = 12,
    OVL_CLOSE_INSET_DP     = 3,
    OVL_CLOSE_INSET_MIN    = 2,
    OVL_CLOSE_GAP_DP       = 4,
    OVL_CLOSE_GAP_MIN      = 2,
    OVL_CLOSE_MUTED_A      = 160,
    OVL_AUTHOR_DOT_DP      = 5,
    OVL_AUTHOR_DOT_MIN     = 4,
    OVL_AUTHOR_DOT_GAP     = 5,
    OVL_AUTHOR_DOT_GAP_MIN = 3,
    OVL_AUTHOR_GAP_Y       = 3,
    OVL_AUTHOR_GAP_MIN     = 2,
    OVL_AUTHOR_BG_A        = 20,
    OVL_AUTHOR_SEP_A       = 56,
    OVL_ELLIPSIZE_EXTRA    = 8,
};

BASE_STATIC_ASSERT(sizeof(NoteOverlay) <= 344, "NoteOverlay compact");

typedef struct {
    OverlayH ov_idx;
    i32      anchor_y;
    i32      row_top;
    i32      row_bot;
} OvlMarginItem;

typedef struct {
    b32      active;
    OverlayH ov_idx;
    OverlayH rclick_ov;
    Rect     anchor;
} OvlHoverTip;

static inline Color ovl_kind_color(const ThemePalette *th, NoteOverlayKind kind) {
    if (kind == OVL_WARN) return rgba(OVL_WARN_R, OVL_WARN_G, OVL_WARN_B, RGBA_MAX);
    if (kind == OVL_ERR) return th->danger_fg;
    if (kind == OVL_HINT) return th->success_fg;
    return th->accent_bg;
}

static inline Str ovl_kind_badge(NoteOverlayKind kind) {
    if (kind == OVL_WARN) return STR("!");
    if (kind == OVL_ERR) return STR("x");
    if (kind == OVL_HINT) return STR("*");
    return STR("i");
}

static inline Color ovl_with_alpha(Color col, u8 alpha) {
    return rgba(col.r, col.g, col.b, alpha);
}

static inline void ovl_draw_span_box(SwCanvas *c, i32 x0, i32 x1, i32 y, i32 h,
                                     Color base_c, b32 is_cur) {
    if (!c || h <= 0) return;
    Color fill_c = ovl_with_alpha(base_c, is_cur ? OVL_FILL_CUR_ALPHA : OVL_FILL_ALPHA);
    Color edge_c = ovl_with_alpha(base_c, is_cur ? RGBA_MAX : OVL_EDGE_ALPHA);
    i32 rw = i32_max(2, x1 - x0);
    i32 uh = is_cur ? OVL_UNDER_H : 1;
    draw_rect_fill(c, rect_make(x0, y, rw, h), fill_c);
    draw_rect_fill(c, rect_make(x0, y + i32_max(0, h - uh), rw, uh), edge_c);
}

static inline void ovl_draw_row_tint(SwCanvas *c, Rect r, i32 bar_w,
                                     Color base_c, b32 is_cur) {
    if (!c || r.w <= 0 || r.h <= 0) return;
    Color fill_c = ovl_with_alpha(base_c, is_cur ? OVL_FILL_CUR_ALPHA : OVL_FILL_ALPHA);
    Color edge_c = ovl_with_alpha(base_c, is_cur ? RGBA_MAX : OVL_EDGE_ALPHA);
    draw_rect_fill(c, r, fill_c);
    if (bar_w > 0) {
        draw_rect_fill(c, rect_make(r.x, r.y, i32_min(bar_w, r.w), r.h), edge_c);
    }
}

static b32 ovl_draw_line_tint_rect(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                   i64 line_idx, Rect r, f32 dpi, b32 *out_any_cur, Color *out_top_col) {
    if (out_any_cur) *out_any_cur = 0;
    if (!app || !app->overlays || app->overlay_count <= 0) return 0;
    b32 drew = 0;
    i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
        if (ov->line != line_idx) continue;
        b32 is_cur = (oi == overlay_h_to_idx0(app->overlay_cur)) ? 1 : 0;
        Color base_c = ovl_kind_color(th, ov->kind);
        ovl_draw_row_tint(c, r, bar_w, base_c, is_cur);
        if ((!drew || is_cur) && out_top_col) *out_top_col = base_c;
        if (is_cur && out_any_cur) *out_any_cur = 1;
        drew = 1;
    }
    return drew;
}

void note_overlays_clear(NoteApp *app) {
    if (!app) return;
    app->overlay_count = 0;
    app->overlay_cur = overlay_h_nil();
    app->fast_paint.valid = 0;
}

b32 note_overlays_remove(NoteApp *app, i32 idx) {
    if (!app || !app->overlays || idx < 0 || idx >= app->overlay_count) return 0;
    for (i32 j = idx; j + 1 < app->overlay_count; ++j) {
        app->overlays[j] = app->overlays[j + 1];
    }
    app->overlay_count--;
    i32 cur = overlay_h_to_idx0(app->overlay_cur);
    if (cur == idx) {
        app->overlay_cur = (app->overlay_count > 0)
                               ? overlay_h_from_idx0(i32_min(idx, app->overlay_count - 1))
                               : overlay_h_nil();
    } else if (cur > idx) {
        app->overlay_cur = overlay_h_from_idx0(cur - 1);
    }
    app->fast_paint.valid = 0;
    return 1;
}

i32 note_overlays_remove_by_author(NoteApp *app, Str author) {
    if (!app || !app->overlays || app->overlay_count <= 0 || author.len <= 0) return 0;
    i32 removed = 0;
    for (i32 i = app->overlay_count - 1; i >= 0; --i) {
        if (str_eq(str_from_cstr(app->overlays[i].author), author)) {
            if (note_overlays_remove(app, i)) removed++;
        }
    }
    return removed;
}

void note_overlays_sync_offsets(const NoteApp *app, NoteOverlay *ov) {
    if (!app || !ov || !app->tabs || app->tab_count <= 0) return;
    i32 ov_ti = tab_h_to_idx0(ov->tab);
    i32 ti = (ov_ti >= 0 && ov_ti < app->tab_count) ? ov_ti : app->active_tab;
    if (ti < 0 || ti >= app->tab_count) return;
    const NoteTab *tab = &app->tabs[ti];
    i64 total_ln = doc_total_lines(&tab->doc);
    if (total_ln <= 0) return;

    i64 ln = i64_clamp(0, ov->line, total_ln - 1);
    ov->line = ln;
    i64 ls = 0;
    i64 le = 0;
    i64 next_ls = 0;
    doc_line_bounds(&tab->doc, ln, &ls, &le, &next_ls);

    i64 c0 = (ov->col_start > 0) ? (i64)ov->col_start : 0;
    ov->start_off = i64_clamp(ls, ls + c0, le);
    if (ov->col_end > ov->col_start) {
        ov->end_off = i64_clamp(ov->start_off, ls + (i64)ov->col_end, le);
    } else {
        ov->end_off = le;
    }
    ov->anchored = 1;
}

void note_overlays_sync_line_cols(const NoteApp *app, NoteOverlay *ov) {
    if (!app || !ov || !app->tabs || app->tab_count <= 0) return;
    i32 ov_ti = tab_h_to_idx0(ov->tab);
    i32 ti = (ov_ti >= 0 && ov_ti < app->tab_count) ? ov_ti : app->active_tab;
    if (ti < 0 || ti >= app->tab_count) return;
    const NoteTab *tab = &app->tabs[ti];

    i64 max_b = i64_max(0, tab->doc.total_bytes);
    ov->start_off = i64_clamp(0, ov->start_off, max_b);
    ov->end_off = i64_clamp(ov->start_off, ov->end_off, max_b);
    ov->line = doc_line_from_offset(&tab->doc, ov->start_off);

    i64 ls = 0;
    i64 le = 0;
    doc_line_bounds(&tab->doc, ov->line, &ls, &le, 0);

    b32 whole_line = (ov->col_start == 0 && ov->col_end == 0);
    if (whole_line) {
        ov->col_start = 0;
        ov->col_end = 0;
        ov->start_off = ls;
        ov->end_off = le;
    } else {
        i32 c0 = (i32)i64_clamp(0, ov->start_off - ls, (i64)I32_MAX);
        i32 c1 = (i32)i64_clamp((i64)c0, i64_min(ov->end_off, le) - ls, (i64)I32_MAX);
        ov->col_start = c0;
        ov->col_end = c1;
    }
}

void note_overlays_doc_edit_cb(void *ctx, const NoteDoc *doc, i64 off, i64 del_len, i64 ins_len) {
    NoteApp *app = (NoteApp *)ctx;
    if (!app || !doc || !app->overlays || app->overlay_count <= 0) return;
    if (del_len == 0 && ins_len == 0) return;

    i32 tab_idx = IDX_NONE;
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        if (&app->tabs[ti].doc == doc) {
            tab_idx = ti;
            break;
        }
    }
    if (tab_idx < 0) return;

    i64 del_end = off + del_len;
    i64 delta = ins_len - del_len;
    i64 edit_ln = doc_line_from_offset(doc, off);
    b32 changed = 0;
    /* Iterate ascending so doc_line_from_offset's forward piece cache hits on every overlay */
    for (i32 i = 0; i < app->overlay_count;) {
        NoteOverlay *ov = &app->overlays[i];
        i32 ov_ti = tab_h_is_valid(ov->tab) ? tab_h_to_idx0(ov->tab) : app->active_tab;
        if (ov_ti != tab_idx || !ov->anchored || ov->end_off < off) {
            i++;
            continue;
        }
        b32 swallowed = (del_len > 0 && off <= ov->start_off && del_end >= ov->end_off &&
                         (ov->end_off > ov->start_off || off < ov->start_off || del_end > ov->end_off));
        if (swallowed) {
            (void)note_overlays_remove(app, i);
            changed = 1;
            continue;
        }
        if (del_end <= ov->start_off) ov->start_off += delta;
        else if (off < ov->start_off) ov->start_off = off + ins_len;
        if (del_end < ov->end_off || (del_end == ov->end_off && (del_len > 0 || off <= ov->start_off))) {
            ov->end_off += delta;
        } else if (off < ov->end_off) {
            ov->end_off = off + ins_len;
        }
        if (ov->end_off < ov->start_off) ov->end_off = ov->start_off;
        if (ov->line <= edit_ln || doc_line_from_offset(doc, ov->start_off) != ov->line) {
            note_overlays_sync_line_cols(app, ov);
        }
        changed = 1;
        i++;
    }

    if (changed) {
        app->fast_paint.valid = 0;
    }
}

void note_bookmarks_on_swap(NoteTab *tab, const NoteDoc *doc, i64 a_s, i64 a_e, i64 b_s, i64 b_e);

void note_overlays_doc_swap_cb(void *ctx, const NoteDoc *doc, i64 a_s, i64 a_e, i64 b_s, i64 b_e) {
    NoteApp *app = (NoteApp *)ctx;
    if (!app || !doc) return;
    if (a_e < a_s || b_s < a_e || b_e < b_s) return;

    i32 tab_idx = IDX_NONE;
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        if (&app->tabs[ti].doc == doc) {
            tab_idx = ti;
            break;
        }
    }
    if (tab_idx < 0) return;
    note_bookmarks_on_swap(&app->tabs[tab_idx], doc, a_s, a_e, b_s, b_e);
    if (!app->overlays || app->overlay_count <= 0) return;

    i64 a_shift = (b_e - b_s) + (b_s - a_e);
    i64 b_shift = -((a_e - a_s) + (b_s - a_e));
    b32 changed = 0;

    for (i32 i = 0; i < app->overlay_count; ++i) {
        NoteOverlay *ov = &app->overlays[i];
        i32 ov_ti = tab_h_is_valid(ov->tab) ? tab_h_to_idx0(ov->tab) : app->active_tab;
        if (ov_ti != tab_idx || !ov->anchored) continue;

        if (ov->start_off >= a_s && ov->end_off <= a_e) {
            ov->start_off += a_shift;
            ov->end_off += a_shift;
            note_overlays_sync_line_cols(app, ov);
            changed = 1;
        } else if (ov->start_off >= b_s && ov->end_off <= b_e) {
            ov->start_off += b_shift;
            ov->end_off += b_shift;
            note_overlays_sync_line_cols(app, ov);
            changed = 1;
        } else if (ov->start_off < b_e && ov->end_off > a_s) {
            i64 s_new = ov->start_off;
            if (s_new >= a_s && s_new <= a_e) s_new += a_shift;
            else if (s_new >= b_s && s_new <= b_e) s_new += b_shift;
            i64 span = ov->end_off - ov->start_off;
            ov->start_off = s_new;
            ov->end_off = s_new + i64_max(0, span);
            note_overlays_sync_line_cols(app, ov);
            changed = 1;
        } else if (ov->start_off >= b_e) {
            note_overlays_sync_line_cols(app, ov);
        }
    }

    if (changed) {
        app->fast_paint.valid = 0;
    }
}

b32 note_overlays_goto(NoteApp *app, i32 idx) {
    if (!app || !app->overlays || app->overlay_count <= 0) return 0;
    if (idx < 0 || idx >= app->overlay_count) return 0;
    const NoteOverlay *ov = &app->overlays[idx];
    i32 ov_ti = tab_h_to_idx0(ov->tab);
    if (ov_ti >= 0 && ov_ti < app->tab_count && ov_ti != app->active_tab) {
        app->active_tab = ov_ti;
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
    app->overlay_cur = overlay_h_from_idx0(idx);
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
    i32 cur = overlay_h_to_idx0(app->overlay_cur);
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

static Str ovl_fit_label_style(Arena *a, OS_FontStyle style, i32 px, Str s, i32 max_w) {
    if (!a || s.len <= 0 || max_w <= 0) return STR_EMPTY;
    isize cap = s.len + OVL_ELLIPSIZE_EXTRA;
    char *buf = arena_push_raw(a, char, (usize)cap);
    return ui_ellipsize_text(s, style, px, max_w, buf, cap);
}

static Str ovl_fit_label(Arena *a, i32 px, Str s, i32 max_w) {
    return ovl_fit_label_style(a, OS_FONT_REGULAR, px, s, max_w);
}

static i32 ovl_wrap_label_ex(Arena *a, i32 px, Str s, i32 first_w, i32 rest_w,
                             Str *out_lines, i32 max_lines, b32 *out_truncated) {
    if (out_truncated) *out_truncated = 0;
    if (s.len <= 0 || first_w <= 0 || rest_w <= 0 || max_lines <= 0) return 0;

    const OS_FontPage *pg = os_font_page(OS_FONT_REGULAR, px);
    i32 tab_w = ui_font_tab_w_26_6(pg, OS_FONT_REGULAR, px);
    i32 count = 0;
    isize pos = 0;
    while (pos < s.len && count < max_lines) {
        while (pos < s.len && (s.data[pos] == ' ' || s.data[pos] == '\t')) pos++;
        if (pos >= s.len) break;

        i32 lim_w = (count == 0) ? first_w : rest_w;
        if (count == max_lines - 1) {
            Str rem = str_slice(s, pos, s.len);
            Str fitted = ovl_fit_label(a, px, rem, lim_w);
            if (fitted.len > 0) out_lines[count++] = fitted;
            if (out_truncated && (fitted.len != rem.len || !str_eq(fitted, rem))) {
                *out_truncated = 1;
            }
            break;
        }

        const u8 *p = s.data + pos;
        const u8 *end = s.data + s.len;
        i32 w_26_6 = 0;
        u32 prev_cp = 0u;
        isize last_ws = IDX_NONE;
        isize fit_end = pos;
        b32 all_fit = 1;
        while (p < end) {
            isize cur = (isize)(p - s.data);
            u32 cp = utf8_next(&p, end);
            w_26_6 += ui_advance_cp_26_6(pg, OS_FONT_REGULAR, px, prev_cp, cp, tab_w);
            prev_cp = (cp == '\n' || cp == '\r' || cp == '\t') ? 0u : cp;
            if (((w_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT) > lim_w) {
                all_fit = 0;
                break;
            }
            fit_end = (isize)(p - s.data);
            if (cp == ' ' || cp == '\t') last_ws = cur;
        }
        if (all_fit) {
            out_lines[count++] = str_slice(s, pos, s.len);
            break;
        }
        if (fit_end <= pos) {
            const u8 *p1 = s.data + pos;
            (void)utf8_next(&p1, end);
            fit_end = (isize)(p1 - s.data);
        }

        isize line_end = (last_ws > pos) ? last_ws : fit_end;
        while (line_end > pos && (s.data[line_end - 1] == ' ' || s.data[line_end - 1] == '\t')) {
            line_end--;
        }
        if (line_end <= pos) line_end = fit_end;
        out_lines[count++] = str_slice(s, pos, line_end);
        pos = (last_ws > pos) ? (last_ws + 1) : fit_end;
    }
    return count;
}

static i32 ovl_wrap_label(Arena *a, i32 px, Str s, i32 max_w,
                          Str *out_lines, i32 max_lines, b32 *out_truncated) {
    return ovl_wrap_label_ex(a, px, s, max_w, max_w, out_lines, max_lines, out_truncated);
}

static b32 editor_draw_row_overlay_bg_style(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                            Str lstr, i64 line_idx, i32 seg_start, i32 seg_end,
                                            i32 row_y, i32 row_h, Rect text_r, i32 base_x,
                                            OS_FontStyle font_style, i32 fpx, f32 dpi, i32 eff_tab_w) {
    if (!app || !app->overlays || app->overlay_count <= 0) return 0;
    b32 drew = 0;
    i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
        if (ov->line != line_idx) continue;

        b32 is_cur = (oi == overlay_h_to_idx0(app->overlay_cur)) ? 1 : 0;
        Color base_c = ovl_kind_color(th, ov->kind);

        if (ov->col_end > ov->col_start) {
            if (ov->col_start >= seg_end || ov->col_end <= seg_start) continue;
            i32 c0 = i32_clamp(seg_start, ov->col_start, seg_end);
            i32 c1 = i32_clamp(seg_start, ov->col_end, seg_end);
            if (c1 <= c0) continue;
            i32 x0 = base_x + note_measure_span_px(lstr, seg_start, c0, 0, font_style, fpx, eff_tab_w);
            i32 x1 = base_x + note_measure_span_px(lstr, seg_start, c1, 0, font_style, fpx, eff_tab_w);
            ovl_draw_span_box(c, x0, x1, row_y, row_h, base_c, is_cur);
            drew = 1;
        } else {
            ovl_draw_row_tint(c, rect_make(text_r.x, row_y, text_r.w, row_h), bar_w, base_c, is_cur);
            drew = 1;
        }
    }
    return drew;
}

static b32 editor_draw_row_overlay_bg(const NoteApp *app, const NoteTab *tab, SwCanvas *c, const ThemePalette *th,
                                      Str lstr, i64 line_idx, i32 seg_start, i32 seg_end,
                                      i32 row_y, i32 row_h, Rect text_r, i32 base_x,
                                      i32 fpx, f32 dpi, i32 eff_tab_w) {
    return editor_draw_row_overlay_bg_style(app, c, th, lstr, line_idx, seg_start, seg_end,
                                            row_y, row_h, text_r, base_x,
                                            editor_tab_font_style(tab), fpx, dpi, eff_tab_w);
}

static void ovl_collect_margin_items(const NoteApp *app, i64 line_idx, i32 content_y, i32 content_h,
                                     OvlMarginItem *items, i32 *io_count, i32 cap) {
    if (!app || !app->overlays || !items || !io_count || cap <= 0) return;
    for (i32 oi = 0; oi < app->overlay_count && *io_count < cap; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
        if (ov->line != line_idx || !ov->label[0]) continue;

        b32 seen = 0;
        for (i32 k = 0; k < *io_count; ++k) {
            if (overlay_h_to_idx0(items[k].ov_idx) == oi) {
                seen = 1;
                break;
            }
        }
        if (seen) continue;

        OvlMarginItem *it = &items[(*io_count)++];
        it->ov_idx = overlay_h_from_idx0(oi);
        it->row_top = content_y;
        it->row_bot = content_y + content_h;
        it->anchor_y = content_y + content_h / 2;
    }
}

static void ovl_draw_tufte_margin(NoteUi *ui, Rect right_m, const OvlMarginItem *items,
                                  i32 count, i32 fpx, f32 dpi, b32 hot, OvlHoverTip *out_tip) {
    (void)fpx;
    NoteApp *app = ui->app;
    if (!app || !app->overlays || count <= 0 || right_m.w <= 0 || right_m.h <= 0) return;

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;

    i32 gutter_gap = ui_sc(dpi, (f32)OVL_TUFTE_GUTTER_DP, OVL_TUFTE_GUTTER_MIN);
    i32 pad_r = ui_sc(dpi, (f32)OVL_TUFTE_PAD_R_DP, OVL_TUFTE_PAD_R_MIN);
    i32 max_cw = ui_sc(dpi, (f32)OVL_TUFTE_MAX_W_DP, OVL_TUFTE_MAX_W_MIN);
    i32 card_w = i32_min(max_cw, right_m.w - gutter_gap - pad_r);
    if (card_w <= OVL_PILL_MIN_W * 2) return;

    i32 card_x = right_m.x + gutter_gap;
    i32 accent_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
    i32 pad_x = ui_sc(dpi, (f32)OVL_TUFTE_CARD_PAD_X, OVL_TUFTE_CARD_PAD_MIN);
    i32 pad_y = ui_sc(dpi, (f32)OVL_TUFTE_CARD_PAD_Y, OVL_TUFTE_CARD_PY_MIN);
    i32 gap_y = ui_sc(dpi, (f32)OVL_TUFTE_CARD_GAP_Y, OVL_TUFTE_CARD_GAP_MIN);
    i32 cpx = i32_max(UI_FONT_PX_MIN, ui_font_px(ui->f.scale, app->tw.font_ui_sm));
    OS_FontMetrics cfm = os_font_metrics(OS_FONT_REGULAR, cpx);
    i32 line_h = cfm.line_height + ui_sc(dpi, (f32)OVL_TUFTE_LINE_GAP, 1);
    i32 f11 = i32_max(UI_FONT_PX_MIN, ui_font_px(ui->f.scale, app->tw.font_ui_xs));
    OS_FontMetrics afm = os_font_metrics(OS_FONT_BOLD, f11);
    i32 close_sz = ui_sc(dpi, (f32)OVL_CLOSE_SZ_DP, OVL_CLOSE_SZ_MIN);
    i32 close_ins = ui_sc(dpi, (f32)OVL_CLOSE_INSET_DP, OVL_CLOSE_INSET_MIN);
    i32 close_gap = ui_sc(dpi, (f32)OVL_CLOSE_GAP_DP, OVL_CLOSE_GAP_MIN);
    i32 dot_sz = ui_sc(dpi, (f32)OVL_AUTHOR_DOT_DP, OVL_AUTHOR_DOT_MIN);
    i32 dot_gap = ui_sc(dpi, (f32)OVL_AUTHOR_DOT_GAP, OVL_AUTHOR_DOT_GAP_MIN);
    i32 hdr_gap = ui_sc(dpi, (f32)OVL_AUTHOR_GAP_Y, OVL_AUTHOR_GAP_MIN);
    i32 hdr_h = i32_max(afm.line_height, close_sz) + hdr_gap * 2;
    i32 text_w = i32_max(1, card_w - accent_w - pad_x * 2);
    i32 top_text_w = i32_max(1, card_w - accent_w - pad_x - close_ins - close_sz - close_gap);
    i32 auth_max_w = i32_max(1, top_text_w - dot_sz - dot_gap);

    i32 margin_next_y = right_m.y + gap_y;
    i32 clicked_ov = IDX_NONE;
    i32 remove_ov = IDX_NONE;
    OverlayH rclick_ov = overlay_h_nil();

    canvas_push_clip(c, right_m);
    for (i32 i = 0; i < count; ++i) {
        const OvlMarginItem *mi = &items[i];
        i32 mi_idx = overlay_h_to_idx0(mi->ov_idx);
        if (mi_idx < 0 || mi_idx >= app->overlay_count) continue;
        const NoteOverlay *ov = &app->overlays[mi_idx];
        if (!ov->label[0]) continue;

        b32 has_author = (ov->author[0] != 0) ? 1 : 0;
        Str wlines[OVL_TUFTE_MAX_LINES];
        b32 truncated = 0;
        i32 first_w = has_author ? text_w : top_text_w;
        i32 nlines = ovl_wrap_label_ex(&app->frame, cpx, str_from_cstr(ov->label), first_w, text_w,
                                       wlines, OVL_TUFTE_MAX_LINES, &truncated);
        if (nlines <= 0) continue;

        i32 card_h = nlines * line_h + pad_y * 2 + (has_author ? (hdr_h + 1) : 0);
        i32 cy = mi->anchor_y - card_h / 2;
        if (cy < margin_next_y) cy = margin_next_y;
        if (cy >= right_m.y + right_m.h) break;

        Rect card_r = rect_make(card_x, cy, card_w, card_h);
        margin_next_y = cy + card_h + gap_y;

        b32 is_cur = overlay_h_eq(mi->ov_idx, app->overlay_cur) ? 1 : 0;
        b32 card_hot = hot && ui_region_contains(card_r, inp->mouse_x, inp->mouse_y);
        Color base_c = ovl_kind_color(th, ov->kind);
        Color lead_c = ovl_with_alpha(base_c, is_cur ? OVL_TUFTE_LEADER_CUR_A : OVL_TUFTE_LEADER_A);

        /* Subtle 1px leader tick / stepped elbow connecting target row to margin card */
        i32 ly0 = mi->anchor_y;
        i32 ly1 = i32_clamp(card_r.y + pad_y, ly0, card_r.y + i32_max(pad_y, card_r.h - pad_y));
        if (ly0 == ly1) {
            draw_rect_fill(c, rect_make(right_m.x, ly0, gutter_gap, 1), lead_c);
        } else {
            i32 mid_x = right_m.x + gutter_gap / 2;
            i32 y_lo = i32_min(ly0, ly1);
            i32 y_hi = i32_max(ly0, ly1);
            draw_rect_fill(c, rect_make(right_m.x, ly0, i32_max(1, mid_x - right_m.x + 1), 1), lead_c);
            draw_rect_fill(c, rect_make(mid_x, y_lo, 1, i32_max(1, y_hi - y_lo + 1)), lead_c);
            draw_rect_fill(c, rect_make(mid_x, ly1, i32_max(1, card_r.x - mid_x), 1), lead_c);
        }

        Color tint_c = ovl_with_alpha(base_c, is_cur ? OVL_TUFTE_FILL_CUR_A : OVL_TUFTE_FILL_A);
        Color bd_c = is_cur ? base_c : (card_hot ? ovl_with_alpha(base_c, OVL_EDGE_ALPHA) : th->bar_border);
        draw_rect_fill(c, card_r, th->bar_bg);
        draw_rect_fill(c, card_r, tint_c);
        draw_rect_outline(c, card_r, bd_c, 1);
        draw_rect_fill(c, rect_make(card_r.x, card_r.y, accent_w, card_r.h), base_c);

        i32 tx = card_r.x + accent_w + pad_x;
        i32 close_x = card_r.x + card_r.w - close_ins - close_sz;
        Rect close_r = rect_make(close_x,
                                 has_author ? (card_r.y + 1 + (hdr_h - close_sz) / 2) : (card_r.y + close_ins),
                                 close_sz, close_sz);
        b32 close_hot = card_hot && ui_region_contains(close_r, inp->mouse_x, inp->mouse_y);

        canvas_push_clip(c, rect_intersect(right_m, card_r));
        i32 ty = card_r.y + pad_y;
        if (has_author) {
            Rect hdr_r = rect_make(card_r.x + accent_w, card_r.y + 1,
                                   i32_max(1, card_r.w - accent_w - 1), hdr_h);
            draw_rect_fill(c, hdr_r, ovl_with_alpha(base_c, OVL_AUTHOR_BG_A));
            draw_rect_fill(c, rect_make(hdr_r.x, hdr_r.y + hdr_r.h - 1, hdr_r.w, 1),
                           ovl_with_alpha(base_c, OVL_AUTHOR_SEP_A));
            draw_rect_fill(c, rect_make(tx, hdr_r.y + (hdr_r.h - dot_sz) / 2, dot_sz, dot_sz), base_c);
            Str auth_s = ovl_fit_label_style(&app->frame, OS_FONT_BOLD, f11,
                                             str_from_cstr(ov->author), auth_max_w);
            if (auth_s.len > 0) {
                Color auth_c = is_cur ? base_c : th->muted_text;
                draw_text(c, OS_FONT_BOLD, f11, tx + dot_sz + dot_gap,
                          hdr_r.y + (hdr_r.h - afm.line_height) / 2, auth_s, auth_c);
            }
            ty = hdr_r.y + hdr_r.h + pad_y;
        }
        for (i32 li = 0; li < nlines; ++li) {
            draw_text(c, OS_FONT_REGULAR, cpx, tx, ty + (line_h - cfm.line_height) / 2, wlines[li], th->text);
            ty += line_h;
        }
        if (card_hot || is_cur) {
            if (close_hot) draw_rect_fill(c, close_r, th->hover_bg);
            Color x_col = close_hot ? th->danger_fg : ovl_with_alpha(th->muted_text, OVL_CLOSE_MUTED_A);
            ui_draw_icon_centered(c, close_r, DRAW_ICON_CLOSE, x_col, UI_ICON_RATIO);
        }
        canvas_pop_clip(c);

        if (card_hot) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            if (truncated && out_tip && !close_hot) {
                out_tip->active = 1;
                out_tip->ov_idx = mi->ov_idx;
                out_tip->anchor = card_r;
            }
            if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                rclick_ov = mi->ov_idx;
            } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (close_hot) remove_ov = mi_idx;
                else clicked_ov = mi_idx;
            }
        }
    }
    canvas_pop_clip(c);

    if (remove_ov >= 0) {
        (void)note_overlays_remove(app, remove_ov);
        *ui->f.needs_redraw = 1;
    } else if (overlay_h_is_valid(rclick_ov)) {
        note_app_open_overlay_menu(app, overlay_h_to_idx0(rclick_ov), inp->mouse_x, inp->mouse_y);
        *ui->f.needs_redraw = 1;
    } else if (clicked_ov >= 0) {
        (void)note_overlays_goto(app, clicked_ov);
        *ui->f.needs_redraw = 1;
    }
}

static b32 ovl_draw_compact_badge(NoteUi *ui, i32 oi, const NoteOverlay *ov,
                                  i32 py, i32 ph, i32 ppx, i32 line_h, i32 pad_x, i32 next_gap,
                                  Rect clip_r, i32 *io_badge_r, b32 hot, OvlHoverTip *out_tip) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    b32 is_cur = (oi == overlay_h_to_idx0(ui->app->overlay_cur)) ? 1 : 0;
    Color base_c = ovl_kind_color(th, ov->kind);
    Color bg_c = ovl_with_alpha(base_c, is_cur ? OVL_PILL_CUR_ALPHA : OVL_PILL_ALPHA);
    Color bd_c = ovl_with_alpha(base_c, is_cur ? RGBA_MAX : OVL_EDGE_ALPHA);
    Str btxt = ovl_kind_badge(ov->kind);
    i32 btw = os_text_width(OS_FONT_BOLD, ppx, btxt);
    i32 bw = i32_max(ph, btw + pad_x * 2);
    if (*io_badge_r - bw < clip_r.x + pad_x) return 0;
    Rect br = rect_make(*io_badge_r - bw, py, bw, ph);
    *io_badge_r = br.x - next_gap;

    draw_rect_fill(c, br, th->bar_bg);
    draw_rect_fill(c, br, bg_c);
    draw_rect_outline(c, br, bd_c, 1);
    canvas_push_clip(c, rect_intersect(clip_r, br));
    draw_text(c, OS_FONT_BOLD, ppx, br.x + (br.w - btw) / 2, br.y + (br.h - line_h) / 2, btxt, th->text);
    canvas_pop_clip(c);

    if (hot && out_tip && ui_region_contains(br, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
        out_tip->active = 1;
        out_tip->ov_idx = overlay_h_from_idx0(oi);
        out_tip->anchor = br;
        if (ui->f.inp->btn_pressed[OS_MBTN_RIGHT]) {
            out_tip->rclick_ov = overlay_h_from_idx0(oi);
        }
    }
    return 1;
}

static void editor_draw_row_overlays(NoteUi *ui, i64 line_idx, i32 content_y, i32 content_h,
                                     b32 is_last_subrow, Rect text_r, i32 end_x,
                                     i32 fpx, f32 dpi, b32 hot, OvlHoverTip *out_tip) {
    NoteApp *app = ui->app;
    if (!app || !app->overlays || app->overlay_count <= 0 || !is_last_subrow) return;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;

    i32 ppx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)OVL_PILL_FONT_SUB, OVL_PILL_FONT_SUB));
    OS_FontMetrics pfm = os_font_metrics(OS_FONT_REGULAR, ppx);
    i32 pad_x = ui_sc(dpi, (f32)OVL_PILL_PAD_X, OVL_PILL_PAD_X_MIN);
    i32 pad_y = ui_sc(dpi, (f32)OVL_PILL_PAD_Y, OVL_PILL_PAD_Y);
    i32 gap_x = ui_sc(dpi, (f32)OVL_PILL_GAP_X, OVL_PILL_GAP_MIN);
    i32 next_gap = ui_sc(dpi, (f32)OVL_PILL_NEXT_GAP, OVL_PILL_NEXT_MIN);
    i32 min_w = ui_sc(dpi, (f32)OVL_PILL_MIN_W, OVL_PILL_MIN_W);

    i32 pill_x = i32_max(text_r.x + pad_x, end_x + gap_x);
    i32 max_r = text_r.x + text_r.w - pad_x;
    i32 badge_r_edge = max_r;

    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
        if (ov->line != line_idx || !ov->label[0]) continue;

        Str full_lbl = ov->author[0]
                           ? str_fmt(&app->frame, "%s \xC2\xB7 %s", ov->author, ov->label)
                           : str_from_cstr(ov->label);
        b32 is_cur = (oi == overlay_h_to_idx0(app->overlay_cur)) ? 1 : 0;
        Color base_c = ovl_kind_color(th, ov->kind);
        Color bg_c = ovl_with_alpha(base_c, is_cur ? OVL_PILL_CUR_ALPHA : OVL_PILL_ALPHA);
        Color bd_c = ovl_with_alpha(base_c, is_cur ? RGBA_MAX : OVL_EDGE_ALPHA);

        i32 ph = i32_min(i32_max(1, content_h - 2), pfm.line_height + pad_y * 2);
        i32 py = content_y + (content_h - ph) / 2;
        i32 avail_tw = max_r - pill_x - pad_x * 2;

        if (avail_tw >= min_w) {
            Str lbl = ovl_fit_label(&app->frame, ppx, full_lbl, avail_tw);
            if (lbl.len > 0) {
                b32 was_trunc = (lbl.len != full_lbl.len || !str_eq(lbl, full_lbl));
                i32 tw = os_text_width(OS_FONT_REGULAR, ppx, lbl);
                i32 pw = i32_min(max_r - pill_x, tw + pad_x * 2);
                Rect pr = rect_make(pill_x, py, pw, ph);

                draw_rect_fill(c, pr, bg_c);
                draw_rect_outline(c, pr, bd_c, 1);
                canvas_push_clip(c, rect_intersect(text_r, pr));
                draw_text(c, OS_FONT_REGULAR, ppx, pr.x + pad_x, pr.y + (pr.h - pfm.line_height) / 2, lbl, th->text);
                canvas_pop_clip(c);

                if (hot && out_tip && ui_region_contains(pr, inp->mouse_x, inp->mouse_y)) {
                    if (was_trunc) {
                        out_tip->active = 1;
                        out_tip->ov_idx = overlay_h_from_idx0(oi);
                        out_tip->anchor = pr;
                    }
                    if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                        out_tip->rclick_ov = overlay_h_from_idx0(oi);
                    }
                }
                pill_x += pw + next_gap;
                continue;
            }
        }

        /* Compact right-edge indicator badge with opaque card bg + full label on hover */
        if (!ovl_draw_compact_badge(ui, oi, ov, py, ph, ppx, pfm.line_height, pad_x, next_gap,
                                    text_r, &badge_r_edge, hot, out_tip)) {
            break;
        }
    }
}

static void ovl_draw_hover_card(NoteUi *ui, Rect bounds, const OvlHoverTip *tip, i32 fpx, f32 dpi) {
    (void)fpx;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (!app || !app->overlays || !tip || !tip->active) return;
    i32 tip_idx = overlay_h_to_idx0(tip->ov_idx);
    if (tip_idx < 0 || tip_idx >= app->overlay_count) return;
    if (inp->btn_down[OS_MBTN_LEFT] || inp->btn_down[OS_MBTN_RIGHT] || inp->btn_down[OS_MBTN_MIDDLE]) return;

    const NoteOverlay *ov = &app->overlays[tip_idx];
    if (!ov->label[0]) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 cpx = i32_max(UI_FONT_PX_MIN, ui_font_px(ui->f.scale, app->tw.font_ui_sm));
    OS_FontMetrics cfm = os_font_metrics(OS_FONT_REGULAR, cpx);
    i32 line_h = cfm.line_height + ui_sc(dpi, (f32)OVL_TUFTE_LINE_GAP, 1);
    i32 accent_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
    i32 pad_x = ui_sc(dpi, (f32)OVL_TUFTE_CARD_PAD_X, OVL_TUFTE_CARD_PAD_MIN);
    i32 pad_y = ui_sc(dpi, (f32)OVL_TUFTE_CARD_PAD_Y, OVL_TUFTE_CARD_PY_MIN);
    i32 gap = ui_sc(dpi, (f32)OVL_HOVER_GAP_DP, OVL_HOVER_GAP_MIN);

    i32 max_card_w = i32_min(ui_sc(dpi, (f32)OVL_HOVER_MAX_W_DP, OVL_HOVER_MAX_W_MIN),
                             i32_max(OVL_PILL_MIN_W * 2, bounds.w - gap * 2));
    i32 max_tw = i32_max(1, max_card_w - accent_w - pad_x * 2);

    Str wlines[OVL_HOVER_MAX_LINES];
    i32 nlines = ovl_wrap_label(&app->frame, cpx, str_from_cstr(ov->label), max_tw,
                                wlines, OVL_HOVER_MAX_LINES, 0);
    if (nlines <= 0) return;

    i32 widest = 0;
    for (i32 i = 0; i < nlines; ++i) {
        i32 lw = os_text_width(OS_FONT_REGULAR, cpx, wlines[i]);
        if (lw > widest) widest = lw;
    }
    i32 f11 = i32_max(UI_FONT_PX_MIN, ui_font_px(ui->f.scale, app->tw.font_ui_xs));
    OS_FontMetrics afm = os_font_metrics(OS_FONT_BOLD, f11);
    i32 auth_gap = ui_sc(dpi, (f32)OVL_AUTHOR_GAP_Y, OVL_AUTHOR_GAP_MIN);
    Str auth_s = ov->author[0]
                     ? ovl_fit_label_style(&app->frame, OS_FONT_BOLD, f11, str_from_cstr(ov->author), max_tw)
                     : STR_EMPTY;
    i32 auth_h = 0;
    if (auth_s.len > 0) {
        i32 aw = os_text_width(OS_FONT_BOLD, f11, auth_s);
        if (aw > widest) widest = aw;
        auth_h = afm.line_height + auth_gap;
    }
    i32 card_w = i32_min(max_card_w, widest + accent_w + pad_x * 2);
    i32 card_h = auth_h + nlines * line_h + pad_y * 2;
    i32 cx = tip->anchor.x + tip->anchor.w - card_w;
    i32 cy = tip->anchor.y - card_h - gap;
    if (cy < bounds.y + gap) cy = tip->anchor.y + tip->anchor.h + gap;
    Rect r = rect_clamp_in(rect_make(cx, cy, card_w, card_h), bounds, gap);

    Color base_c = ovl_kind_color(th, ov->kind);
    canvas_push_clip(c, bounds);
    draw_soft_shadow(c, r, OVL_HOVER_SHAD_LAYERS, OVL_HOVER_SHAD_A);
    draw_rect_fill(c, r, th->bar_bg);
    draw_rect_fill(c, r, ovl_with_alpha(base_c, OVL_TUFTE_FILL_A));
    draw_rect_outline(c, r, ovl_with_alpha(base_c, OVL_EDGE_ALPHA), 1);
    draw_rect_fill(c, rect_make(r.x, r.y, accent_w, r.h), base_c);

    i32 tx = r.x + accent_w + pad_x;
    i32 ty = r.y + pad_y;
    canvas_push_clip(c, r);
    if (auth_s.len > 0) {
        draw_text(c, OS_FONT_BOLD, f11, tx, ty, auth_s, base_c);
        ty += auth_h;
    }
    for (i32 i = 0; i < nlines; ++i) {
        draw_text(c, OS_FONT_REGULAR, cpx, tx, ty + (line_h - cfm.line_height) / 2, wlines[i], th->text);
        ty += line_h;
    }
    canvas_pop_clip(c);
    canvas_pop_clip(c);
}

static void note_tab_h_on_close(TabH *h, i32 closed_idx) {
    if (!h || !tab_h_is_valid(*h)) return;
    i32 ti = tab_h_to_idx0(*h);
    if (ti == closed_idx) *h = tab_h_nil();
    else if (ti > closed_idx) *h = tab_h_from_idx0(ti - 1);
}

static void note_tab_h_on_reorder(TabH *h, i32 from_idx, i32 to_idx) {
    if (!h || !tab_h_is_valid(*h)) return;
    i32 ti = tab_h_to_idx0(*h);
    if (ti == from_idx) *h = tab_h_from_idx0(to_idx);
    else if (from_idx < ti && ti <= to_idx) *h = tab_h_from_idx0(ti - 1);
    else if (to_idx <= ti && ti < from_idx) *h = tab_h_from_idx0(ti + 1);
}

void note_overlays_clear_tab(NoteApp *app, i32 tab_idx) {
    if (!app || !app->overlays || app->overlay_count <= 0) return;
    i32 dst = 0;
    for (i32 i = 0; i < app->overlay_count; ++i) {
        if (tab_h_is_valid(app->overlays[i].tab) && tab_h_to_idx0(app->overlays[i].tab) == tab_idx) {
            continue;
        }
        if (dst != i) app->overlays[dst] = app->overlays[i];
        dst++;
    }
    app->overlay_count = dst;
}

void note_overlays_on_tab_closed(NoteApp *app, i32 closed_idx) {
    if (!app) return;
    note_tab_h_on_close(&app->ctx_tab, closed_idx);
    note_tab_h_on_close(&app->tab_hover, closed_idx);
    note_tab_h_on_close(&app->autoscroll.tab, closed_idx);
    note_tab_h_on_close(&app->save_toast.tab, closed_idx);
    if (!app->overlays || app->overlay_count <= 0) return;
    i32 dst = 0;
    for (i32 i = 0; i < app->overlay_count; ++i) {
        TabH h = app->overlays[i].tab;
        if (tab_h_is_valid(h)) {
            i32 ti = tab_h_to_idx0(h);
            if (ti == closed_idx) continue;
            if (ti > closed_idx) app->overlays[i].tab = tab_h_from_idx0(ti - 1);
        }
        if (dst != i) app->overlays[dst] = app->overlays[i];
        dst++;
    }
    app->overlay_count = dst;
}

void note_overlays_on_tab_reordered(NoteApp *app, i32 from_idx, i32 to_idx) {
    if (!app || from_idx == to_idx) return;
    note_tab_h_on_reorder(&app->ctx_tab, from_idx, to_idx);
    note_tab_h_on_reorder(&app->tab_hover, from_idx, to_idx);
    note_tab_h_on_reorder(&app->autoscroll.tab, from_idx, to_idx);
    note_tab_h_on_reorder(&app->save_toast.tab, from_idx, to_idx);
    if (!app->overlays || app->overlay_count <= 0) return;
    for (i32 i = 0; i < app->overlay_count; ++i) {
        note_tab_h_on_reorder(&app->overlays[i].tab, from_idx, to_idx);
    }
}
