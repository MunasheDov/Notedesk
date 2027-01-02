#pragma once

/*
 * app/note_editor_bars.h — Editor Scrollbars, Smooth Scroll Physics, Edge Auto-Scroll
 * & Empty-State Renderer (Pure C11, zero libc/OS headers).
 *
 * Included by app/note_editor_view.h.
 */

enum {
    NE_EMPTY_PAD_X = 16, NE_EMPTY_PAD_MIN = 8, NE_DRAG_TEXT_THRESH_PX = 4, NE_SEL_DRAG_THRESH_PX = 3,
    NE_DRAG_OUT_MAX_BYTES = 4 * 1024 * 1024, NE_MAX_SCROLL_MARGIN = 4, NE_MAX_SCROLL_DEL_LIM = 16,
};

static const f32 NE_AUTOSCROLL_BASE_PX = 220.0f;
static const f32 NE_AUTOSCROLL_LIN     = 18.0f;
static const f32 NE_AUTOSCROLL_QUAD    = 0.45f;
static const f32 NE_AUTOSCROLL_MAX_PX  = 14000.0f;
static const f32 NE_AUTOSCROLL_MIN_DPI = 0.5f;
static const f32 NE_SCROLL_TAIL_PX     = 0.5f;
static const f32 NE_SCROLL_TAIL_VEL    = 20.0f;

static inline Color editor_sbar_thumb_color(const ThemePalette *th, b32 dragging, b32 hot) {
    return dragging ? th->accent_bg : (hot ? th->scroll_thumb_hot : th->scroll_thumb);
}
static inline f32 editor_autoscroll_speed(f32 over, f32 dpi) {
    f32 eff_dpi = f32_max(NE_AUTOSCROLL_MIN_DPI, dpi), d = f32_max(0.0f, over / eff_dpi);
    return f32_min(NE_AUTOSCROLL_MAX_PX * eff_dpi, (NE_AUTOSCROLL_BASE_PX + d * NE_AUTOSCROLL_LIN + d * d * NE_AUTOSCROLL_QUAD) * eff_dpi);
}
static void editor_draw_empty_state(NoteUi *ui, Rect er, Rect vbar_r) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    (void)note_vscrollbar_begin(c, inp, 0, vbar_r);
    draw_rect_fill(c, vbar_r, th->scroll_track);
    note_vscrollbar_end(c);
    (void)note_editor_canvas_begin(c, inp, 0, er);
    draw_rect_fill(c, er, th->bg);
    char k1[NOTE_TITLE_CAP], k2[NOTE_TITLE_CAP];
    Str s1 = note_cmd_shortcut_label(ui->app, CMD_NEW_SCRATCH, k1, (isize)sizeof(k1));
    Str s2 = note_cmd_shortcut_label(ui->app, CMD_OPEN_FILE, k2, (isize)sizeof(k2));
    Str hint = (s1.len > 0 && s2.len > 0)
                   ? str_fmt(&ui->app->frame, "No open tabs \xE2\x80\x94 %.*s for new scratch, %.*s to open file", (i32)s1.len, s1.cdata, (i32)s2.len, s2.cdata)
                   : STR("No open tabs \xE2\x80\x94 use File menu or + to open a tab");
    i32 hpx = ui_font_px(z, ui->app->tw.font_ui_lg);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, hpx);
    i32 tw = os_text_width(OS_FONT_REGULAR, hpx, hint);
    i32 pad = ui_sc(z, (f32)NE_EMPTY_PAD_X, NE_EMPTY_PAD_MIN);
    i32 tx = (tw + pad * 2 <= er.w) ? (er.x + (er.w - tw) / 2) : (er.x + pad);
    i32 ty = er.y + (er.h - fm.line_height) / 2;
    canvas_push_clip(c, er);
    draw_text(c, OS_FONT_REGULAR, hpx, tx, ty, hint, th->muted_text);
    canvas_pop_clip(c);
    note_editor_canvas_end(c);
}

static inline b32 editor_at_top(i64 top_line, i32 top_sub) { return (top_line <= 0 && top_sub <= 0) ? 1 : 0; }
static inline b32 editor_at_bottom(i64 top_line, i32 top_sub, i64 max_line, i32 max_sub) {
    return (top_line > max_line || (top_line == max_line && top_sub >= max_sub)) ? 1 : 0;
}
static inline i32 editor_subrow_h(i32 base_h, i32 pad_top, i32 pad_bot, i32 sub, i32 nseg) {
    i32 pt = (sub == 0) ? pad_top : 0;
    i32 pb = (sub == nseg - 1) ? pad_bot : 0;
    return i32_max(1, base_h + pt + pb);
}

static void editor_clamp_scroll_pos(NoteTab *tab, i64 max_top_line, i32 max_top_sub) {
    if (tab->top_line < 0 || (tab->top_line == 0 && tab->top_subrow < 0)) {
        tab->top_line = 0;
        tab->top_subrow = 0;
        tab->scroll_px_off = 0.0f;
    } else if (editor_at_bottom(tab->top_line, tab->top_subrow, max_top_line, max_top_sub)) {
        tab->top_line = max_top_line;
        tab->top_subrow = max_top_sub;
        if (tab->scroll_px_off > 0.0f) tab->scroll_px_off = 0.0f;
    }
    if (tab->top_subrow < 0) tab->top_subrow = 0;
    if (tab->scroll_px_off < 0.0f) tab->scroll_px_off = 0.0f;
}

static b32 editor_sbar_drag_1d(const NoteUi *ui, b32 hot, i32 trk_pos, i32 trk_len, i32 thumb_len,
                               i32 *thumb_pos, b32 *dragging, i32 *grab_off, i32 mouse_axis, f64 *out_frac) {
    const OS_Input *inp = ui->f.inp;
    i32 travel = i32_max(1, trk_len - thumb_len);
    if (hot) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            *dragging = 1;
            b32 on_thumb = (mouse_axis >= *thumb_pos && mouse_axis < *thumb_pos + thumb_len);
            *grab_off = on_thumb ? (mouse_axis - *thumb_pos) : (thumb_len / 2);
        }
    }
    if (!inp->btn_down[OS_MBTN_LEFT]) {
        *dragging = 0;
        return 0;
    }
    if (!*dragging) return 0;
    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    i32 np = i32_clamp(trk_pos, mouse_axis - *grab_off, trk_pos + travel);
    *thumb_pos = np;
    *out_frac = (f64)(np - trk_pos) / (f64)travel;
    return 1;
}

typedef struct {
    Rect sr;
    i64  total_lines, max_top_line, cur_line;
    i32  max_top_sub, vis_rows, lh, fpx, wrap_w, eff_tab_w, corner_h;
    f32  dpi;
    b32  md_wy;
} EditorVbarCtx;

static void editor_vbar_step(NoteUi *ui, NoteTab *tab, const EditorVbarCtx *vc, b32 is_draw) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    Rect sr = vc->sr;
    b32 hot = is_draw ? note_vscrollbar_begin(c, inp, ui->f.allow_input, sr)
                      : (ui->f.allow_input && ui_region_contains(sr, inp->mouse_x, inp->mouse_y));
    if (is_draw) draw_rect_fill(c, sr, ui->th->scroll_track);

    Rect trk = rect_make(sr.x, sr.y, sr.w, i32_max(0, sr.h - vc->corner_h));
    b32 hot_trk = hot && ui_region_contains(trk, inp->mouse_x, inp->mouse_y);
    b32 sub_only = (vc->max_top_line <= 0 && vc->max_top_sub > 0) ? 1 : 0;
    if ((vc->max_top_line <= 0 && vc->max_top_sub <= 0) || trk.h <= NE_VBAR_MIN_H) {
        tab->dragging_vbar = 0;
        if (is_draw) note_vscrollbar_end(c);
        return;
    }

    f64 denom_vis = sub_only ? (f64)(vc->vis_rows + vc->max_top_sub) : (f64)(vc->total_lines + 1);
    f64 ratio_vis = (f64)vc->vis_rows / (denom_vis > 0.0 ? denom_vis : 1.0);

    i32 top_nseg = 1;
    i32 cur_sub = 0;
    i32 cur_row_h = i32_max(1, vc->lh);
    if (note_tab_effective_word_wrap(app, tab) || vc->md_wy) {
        i32 base_h = vc->lh, pad_top = 0, pad_bot = 0;
        editor_line_visual_metrics(app, tab, tab->top_line, vc->cur_line, vc->lh, vc->fpx,
                                   vc->dpi, vc->wrap_w, vc->eff_tab_w, &top_nseg,
                                   &base_h, &pad_top, &pad_bot);
        cur_sub = note_tab_effective_word_wrap(app, tab) ? i32_clamp(0, tab->top_subrow, i32_max(0, top_nseg - 1)) : 0;
        cur_row_h = vc->md_wy ? editor_subrow_h(base_h, pad_top, pad_bot, cur_sub, top_nseg)
                              : i32_max(1, vc->lh);
    }
    f64 sub_off = f64_clamp(0.0, (f64)tab->scroll_px_off / (f64)i32_max(1, cur_row_h), 1.0);
    f64 max_pos = (f64)vc->max_top_sub;
    f64 pos_frac = 0.0;
    if (sub_only) {
        pos_frac = f64_clamp(0.0, ((f64)cur_sub + sub_off) / (max_pos > 0.0 ? max_pos : 1.0), 1.0);
    } else {
        i32 max_last_nseg = 1;
        if (vc->max_top_sub > 0) {
            if (vc->max_top_line == tab->top_line) max_last_nseg = top_nseg;
            else editor_line_visual_metrics(app, tab, vc->max_top_line, vc->cur_line, vc->lh, vc->fpx,
                                            vc->dpi, vc->wrap_w, vc->eff_tab_w, &max_last_nseg, 0, 0, 0);
        }
        f64 line_frac = ((f64)cur_sub + sub_off) / (f64)i32_max(1, top_nseg);
        max_pos = (f64)vc->max_top_line +
                  ((vc->max_top_sub > 0) ? ((f64)vc->max_top_sub / (f64)i32_max(1, max_last_nseg)) : 0.0);
        pos_frac = f64_clamp(0.0, ((f64)tab->top_line + line_frac) / (max_pos > 0.0 ? max_pos : 1.0), 1.0);
    }
    NoteVbarGeom vg = note_vbar_thumb_geom(trk, z, ratio_vis, pos_frac);

    if (!is_draw) {
        f64 drag_frac = 0.0;
        if (editor_sbar_drag_1d(ui, hot_trk, trk.y, trk.h, vg.thumb_r.h, &vg.thumb_r.y,
                                &tab->dragging_vbar, &tab->vbar_grab_y, inp->mouse_y, &drag_frac)) {
            if (sub_only) {
                tab->top_line = 0;
                tab->top_subrow = i32_clamp(0, (i32)(drag_frac * (f64)vc->max_top_sub + 0.5), vc->max_top_sub);
            } else if (!note_tab_effective_word_wrap(app, tab)) {
                tab->top_line = i64_clamp(0, (i64)(drag_frac * (f64)vc->max_top_line + 0.5), vc->max_top_line);
                tab->top_subrow = 0;
            } else if (drag_frac >= 1.0) {
                tab->top_line = vc->max_top_line;
                tab->top_subrow = vc->max_top_sub;
            } else {
                f64 tpos = drag_frac * max_pos;
                i64 tl = i64_clamp(0, (i64)tpos, vc->max_top_line);
                i32 tn = 1;
                editor_line_visual_metrics(app, tab, tl, vc->cur_line, vc->lh, vc->fpx,
                                           vc->dpi, vc->wrap_w, vc->eff_tab_w, &tn, 0, 0, 0);
                f64 rem = f64_clamp(0.0, tpos - (f64)tl, 1.0);
                i32 ts = 0;
                if (tn <= 1 && tl < vc->max_top_line && rem >= 0.5) tl++;
                else ts = i32_clamp(0, (i32)(rem * (f64)i32_max(1, tn)), i32_max(0, tn - 1));
                if (tl == vc->max_top_line && ts > vc->max_top_sub) ts = vc->max_top_sub;
                tab->top_line = tl;
                tab->top_subrow = ts;
            }
            tab->scroll_px_off = 0.0f;
            tab->scroll_rem_px = 0.0f;
            tab->scroll_vel_px = 0.0f;
        }
        return;
    }

    if ((hot_trk || tab->dragging_vbar) && ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    draw_rect_fill(c, vg.thumb_r, editor_sbar_thumb_color(ui->th, tab->dragging_vbar, hot_trk));
    note_vscrollbar_end(c);
}

static void editor_hbar_step(NoteUi *ui, NoteTab *tab, Rect sr, i32 content_w, i32 view_w, i32 text_pad_x, b32 is_draw) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    b32 hot = is_draw ? note_vscrollbar_begin(c, inp, ui->f.allow_input, sr)
                      : (ui->f.allow_input && ui_region_contains(sr, inp->mouse_x, inp->mouse_y));
    if (is_draw) draw_rect_fill(c, sr, ui->th->scroll_track);
    i32 eff_content = i32_max(content_w, tab->scroll_x + view_w);
    i32 max_sx = i32_max(0, eff_content - view_w);
    if (max_sx <= 0 || sr.w <= NE_VBAR_MIN_H) {
        tab->dragging_hbar = 0;
        if (is_draw) note_vscrollbar_end(c);
        return;
    }
    i32 thumb_min = i32_min(sr.w, ui_sc(z, (f32)NE_VBAR_THUMB_MIN, UI_SCROLL_THUMB_MIN));
    i32 inset = ui_sc(z, (f32)NE_VBAR_INSET, 1);
    i32 thumb_h = i32_max(2, sr.h - inset * 2);
    i32 thumb_y = sr.y + (sr.h - thumb_h) / 2;
    f64 ratio_vis = (f64)i32_max(1, view_w) / (f64)i32_max(1, eff_content);
    i32 thumb_w = i32_clamp(thumb_min, (i32)((f64)sr.w * ratio_vis + 0.5), sr.w);
    i32 travel = i32_max(1, sr.w - thumb_w);
    f64 pos_frac = f64_clamp(0.0, (f64)tab->scroll_x / (f64)max_sx, 1.0);
    i32 thumb_x = sr.x + (i32)(pos_frac * (f64)travel + 0.5);
    if (!is_draw) {
        b32 was_drag = tab->dragging_hbar;
        f64 drag_frac = 0.0;
        if (editor_sbar_drag_1d(ui, hot, sr.x, sr.w, thumb_w, &thumb_x,
                                &tab->dragging_hbar, &tab->hbar_grab_x, inp->mouse_x, &drag_frac)) {
            if (!was_drag) {
                tab->max_vis_line_px = i32_max(tab->max_vis_line_px, i32_max(0, eff_content - text_pad_x));
            }
            tab->scroll_x = i32_clamp(0, (i32)(drag_frac * (f64)max_sx + 0.5), max_sx);
        }
        return;
    }
    if ((hot || tab->dragging_hbar) && ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    draw_rect_fill(c, rect_make(thumb_x, thumb_y, thumb_w, thumb_h),
                   editor_sbar_thumb_color(ui->th, tab->dragging_hbar, hot));
    note_vscrollbar_end(c);
}

static i32 editor_line_subrow_count(const NoteApp *app, const NoteTab *tab, i64 line_idx,
                                    i32 fpx, i32 wrap_w, i32 tab_w) {
    if (!note_tab_effective_word_wrap(app, tab)) return 1;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(scratch.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i64 lread = doc_read_line(&tab->doc, line_idx, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    i32 nseg = note_wrap_line(str_make(lbuf, (isize)lread), editor_tab_font_style(tab), fpx, tab_w, wrap_w, segs, NOTE_WRAP_MAX_SEGS);
    scratch_end(scratch);
    return i32_max(1, nseg);
}

static void editor_walk_back_subrows(const NoteApp *app, const NoteTab *tab, i64 start_ln, i32 start_sub,
                                     i32 back_rows, i32 fpx, i32 wrap_w, i32 tab_w, i64 *out_ln, i32 *out_sub) {
    i64 ln = start_ln;
    i32 sub = i32_max(0, start_sub);
    i32 back = i32_max(0, back_rows);
    while (back > 0) {
        if (sub >= back) {
            sub -= back;
            back = 0;
        } else {
            back -= sub;
            if (ln <= 0) {
                sub = 0;
                break;
            }
            ln = note_fold_next_visible_line(tab, ln - 1, -1);
            sub = i32_max(0, editor_line_subrow_count(app, tab, ln, fpx, wrap_w, tab_w) - 1);
            back--;
        }
    }
    if (out_ln) *out_ln = ln;
    if (out_sub) *out_sub = sub;
}

static void editor_calc_max_scroll(const NoteApp *app, const NoteTab *tab, i64 total_lines, i32 vis_rows,
                                   i32 fpx, i32 wrap_w, i32 tab_w, i64 *out_max_line, i32 *out_max_sub) {
    if (!app || !tab || total_lines <= 0) {
        if (out_max_line) *out_max_line = 0;
        if (out_max_sub) *out_max_sub = 0;
        return;
    }
    i32 vr = i32_max(1, vis_rows);
    if (!note_tab_effective_word_wrap(app, tab)) {
        i64 ln = total_lines - 1;
        if (note_fold_line_is_hidden(tab, ln)) ln = note_fold_next_visible_line(tab, ln, -1);
        for (i32 r = (vr >= 2) ? (vr - 2) : 0; r > 0 && ln > 0; --r) ln = note_fold_next_visible_line(tab, ln - 1, -1);
        if (out_max_line) *out_max_line = ln;
        if (out_max_sub) *out_max_sub = 0;
        return;
    }
    i64 last_ln = total_lines - 1;
    if (note_fold_line_is_hidden(tab, last_ln)) last_ln = note_fold_next_visible_line(tab, last_ln, -1);
    i32 last_sub = i32_max(0, editor_line_subrow_count(app, tab, last_ln, fpx, wrap_w, tab_w) - 1);
    editor_walk_back_subrows(app, tab, last_ln, last_sub, (vr >= 2) ? (vr - 2) : 0,
                             fpx, wrap_w, tab_w, out_max_line, out_max_sub);
}

static void editor_get_max_scroll(NoteApp *app, NoteTab *tab, i64 total_lines, i64 cur_ln, i32 view_h,
                                  i32 vis_rows, i32 lh, i32 fpx, f32 dpi, i32 wrap_w, i32 eff_tw,
                                  b32 md_wy, i64 *out_max_line, i32 *out_max_sub) {
    b32 lay_ok = tab->max_scroll_valid && tab->max_scroll_wrap_w == wrap_w &&
                 tab->max_scroll_view_h == view_h && tab->max_scroll_fpx == fpx &&
                 tab->max_scroll_tw == eff_tw && tab->max_scroll_dpi == dpi &&
                 tab->max_scroll_wrap == note_tab_effective_word_wrap(app, tab) && tab->max_scroll_wy == md_wy;
    b32 hit = lay_ok && tab->max_scroll_gen == tab->doc.edit_gen &&
              tab->max_scroll_total_lines == total_lines;
    if (!hit && lay_ok && tab->doc.edit_gen > tab->max_scroll_gen) {
        i64 prev_tot = tab->max_scroll_total_lines;
        i64 delta = total_lines - prev_tot;
        i64 guard = (i64)vis_rows + NE_MAX_SCROLL_MARGIN;
        if (prev_tot > 0 && total_lines >= guard &&
            cur_ln < total_lines - guard && cur_ln < prev_tot - guard &&
            delta >= -NE_MAX_SCROLL_DEL_LIM) {
            tab->cached_max_line = i64_max(0, tab->cached_max_line + delta);
            tab->max_scroll_gen = tab->doc.edit_gen;
            tab->max_scroll_total_lines = total_lines;
            tab->max_scroll_cur_ln = cur_ln;
            hit = 1;
        }
    }
    if (!hit) {
        i64 ml = 0;
        i32 ms = 0;
        if (md_wy) editor_calc_max_scroll_md(app, tab, total_lines, view_h, lh, fpx, dpi, wrap_w, eff_tw, &ml, &ms);
        else editor_calc_max_scroll(app, tab, total_lines, vis_rows, fpx, wrap_w, eff_tw, &ml, &ms);
        tab->max_scroll_valid = 1;
        tab->max_scroll_gen = tab->doc.edit_gen;
        tab->max_scroll_cur_ln = cur_ln;
        tab->max_scroll_wrap_w = wrap_w;
        tab->max_scroll_view_h = view_h;
        tab->max_scroll_fpx = fpx;
        tab->max_scroll_tw = eff_tw;
        tab->max_scroll_dpi = dpi;
        tab->max_scroll_wrap = note_tab_effective_word_wrap(app, tab);
        tab->max_scroll_wy = md_wy;
        tab->max_scroll_total_lines = total_lines;
        tab->cached_max_line = ml;
        tab->cached_max_sub = ms;
    }
    if (out_max_line) *out_max_line = tab->cached_max_line;
    if (out_max_sub) *out_max_sub = tab->cached_max_sub;
}

static b32 editor_clamp_bottom_overscroll(NoteTab *tab, i64 max_top_line, i32 max_top_sub) {
    if (editor_at_bottom(tab->top_line, tab->top_subrow, max_top_line, max_top_sub) &&
        tab->scroll_px_off > 0.0f) {
        tab->top_line = max_top_line;
        tab->top_subrow = max_top_sub;
        tab->scroll_px_off = 0.0f;
        return 1;
    }
    return 0;
}

typedef struct {
    i64 ln;
    i32 nseg, base_h, pad_top, pad_bot;
} EditorScrollMetricsCache;

static void editor_scroll_cache_fetch(NoteApp *app, const NoteTab *tab, i64 line_idx,
                                      i64 active_ln, i32 lh, i32 fpx, f32 dpi,
                                      i32 wrap_w, i32 tab_w, b32 md_wy,
                                      EditorScrollMetricsCache *mc) {
    if (mc->ln == line_idx) return;
    mc->ln = line_idx;
    if (md_wy) {
        editor_line_visual_metrics(app, tab, line_idx, active_ln, lh, fpx, dpi, wrap_w, tab_w,
                                   &mc->nseg, &mc->base_h, &mc->pad_top, &mc->pad_bot);
    } else {
        mc->nseg = note_tab_effective_word_wrap(app, tab) ? editor_line_subrow_count(app, tab, line_idx, fpx, wrap_w, tab_w) : 1;
        mc->base_h = lh;
        mc->pad_top = 0;
        mc->pad_bot = 0;
    }
}

static b32 editor_scroll_shift_px(NoteApp *app, NoteTab *tab, f32 delta_px, i32 lh,
                                  i64 max_top_line, i32 max_top_sub, i32 fpx, i32 wrap_w, i32 tab_w) {
    if (lh <= 0) return 0;
    b32 md_wy = (tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg) ? 1 : 0;
    i64 active_ln = md_wy ? doc_line_from_offset(&tab->doc, tab->doc.cursor) : IDX_NONE;
    f32 dpi = editor_dpi(app);
    f32 flh = (f32)lh;
    EditorScrollMetricsCache mc = { IDX_NONE, 1, lh, 0, 0 };
    tab->scroll_px_off += delta_px;
    b32 hit_bound = 0;

    while (tab->scroll_px_off > 0.0f) {
        if (!md_wy && tab->scroll_px_off < flh) break;
        if (editor_clamp_bottom_overscroll(tab, max_top_line, max_top_sub)) {
            hit_bound = 1;
            break;
        }
        editor_scroll_cache_fetch(app, tab, tab->top_line, active_ln, lh, fpx, dpi,
                                  wrap_w, tab_w, md_wy, &mc);
        i32 cur_sub = note_tab_effective_word_wrap(app, tab) ? i32_clamp(0, tab->top_subrow, i32_max(0, mc.nseg - 1)) : 0;
        f32 step_h = md_wy ? (f32)editor_subrow_h(mc.base_h, mc.pad_top, mc.pad_bot, cur_sub, mc.nseg) : flh;
        if (tab->scroll_px_off < step_h) break;
        if (note_tab_effective_word_wrap(app, tab) && tab->top_subrow + 1 < mc.nseg &&
            (tab->top_line < max_top_line || tab->top_subrow + 1 <= max_top_sub)) {
            tab->top_subrow++;
            tab->scroll_px_off -= step_h;
        } else if (tab->top_line < max_top_line) {
            tab->top_line++;
            tab->top_subrow = 0;
            tab->scroll_px_off -= step_h;
        } else {
            tab->top_line = max_top_line;
            tab->top_subrow = max_top_sub;
            tab->scroll_px_off = 0.0f;
            hit_bound = 1;
            break;
        }
    }
    if (editor_clamp_bottom_overscroll(tab, max_top_line, max_top_sub)) hit_bound = 1;
    while (tab->scroll_px_off < 0.0f) {
        if (note_tab_effective_word_wrap(app, tab) && tab->top_subrow > 0) {
            tab->top_subrow--;
            f32 prev_h = flh;
            if (md_wy) {
                editor_scroll_cache_fetch(app, tab, tab->top_line, active_ln, lh, fpx, dpi,
                                          wrap_w, tab_w, md_wy, &mc);
                i32 ps = i32_clamp(0, tab->top_subrow, i32_max(0, mc.nseg - 1));
                prev_h = (f32)editor_subrow_h(mc.base_h, mc.pad_top, mc.pad_bot, ps, mc.nseg);
            }
            tab->scroll_px_off += prev_h;
        } else if (tab->top_line > 0) {
            tab->top_line--;
            editor_scroll_cache_fetch(app, tab, tab->top_line, active_ln, lh, fpx, dpi,
                                      wrap_w, tab_w, md_wy, &mc);
            tab->top_subrow = note_tab_effective_word_wrap(app, tab) ? i32_max(0, mc.nseg - 1) : 0;
            f32 prev_h = md_wy ? (f32)editor_subrow_h(mc.base_h, mc.pad_top, mc.pad_bot,
                                                      tab->top_subrow, mc.nseg) : flh;
            tab->scroll_px_off += prev_h;
        } else {
            tab->top_line = 0;
            tab->top_subrow = 0;
            tab->scroll_px_off = 0.0f;
            hit_bound = 1;
            break;
        }
    }
    if (editor_clamp_bottom_overscroll(tab, max_top_line, max_top_sub)) hit_bound = 1;
    return hit_bound;
}

static b32 editor_smooth_scroll_step(NoteApp *app, NoteTab *tab, f32 dt, i32 lh,
                                     i64 max_top_line, i32 max_top_sub, i32 fpx,
                                     i32 wrap_w, i32 tab_w) {
    b32 settled = !app->scroll_smooth ||
                  (f32_abs(tab->scroll_rem_px) < NE_SCROLL_TAIL_PX && f32_abs(tab->scroll_vel_px) < NE_SCROLL_TAIL_VEL);
    b32 active = 0;
    if (settled) {
        if (f32_abs(tab->scroll_rem_px) >= UI_SCROLL_SETTLE_PX) {
            (void)editor_scroll_shift_px(app, tab, tab->scroll_rem_px, lh, max_top_line, max_top_sub, fpx, wrap_w, tab_w);
        }
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
    } else {
        f32 rem = tab->scroll_rem_px;
        f32 vel = tab->scroll_vel_px;
        f32 move_px = smooth_scroll_spring_delta(&rem, &vel, dt);
        b32 hit = editor_scroll_shift_px(app, tab, move_px, lh, max_top_line, max_top_sub, fpx, wrap_w, tab_w);
        if (hit || (f32_abs(rem) < NE_SCROLL_TAIL_PX && f32_abs(vel) < NE_SCROLL_TAIL_VEL)) {
            if (!hit && f32_abs(rem) > 0.0f) {
                (void)editor_scroll_shift_px(app, tab, rem, lh, max_top_line, max_top_sub, fpx, wrap_w, tab_w);
            }
            tab->scroll_rem_px = 0.0f;
            tab->scroll_vel_px = 0.0f;
        } else {
            tab->scroll_rem_px = rem;
            tab->scroll_vel_px = vel;
            active = 1;
        }
    }
    tab->last_scroll_top_line = tab->top_line;
    tab->last_scroll_top_sub = tab->top_subrow;
    tab->last_scroll_px_int = (i32)(tab->scroll_px_off + NE_HALF_ROUND);
    return active;
}

static b32 editor_edge_autoscroll(const NoteUi *ui, NoteTab *tab, Rect text_r, i32 lh,
                                  i64 max_top_line, i32 max_top_sub, i32 fpx,
                                  i32 wrap_w, i32 eff_tab_w) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 dpi = editor_dpi(app);
    f32 step_dt = f32_clamp(UI_SCROLL_DT_MIN, ui->f.dt > 0.0f ? ui->f.dt : UI_SCROLL_DT_DEF, UI_SCROLL_DT_MAX);
    b32 moved = 0;

    if (inp->mouse_y < text_r.y || inp->mouse_y >= text_r.y + text_r.h) {
        f32 dir = (inp->mouse_y < text_r.y) ? -1.0f : 1.0f;
        f32 over = (inp->mouse_y < text_r.y) ? (f32)(text_r.y - inp->mouse_y)
                                             : (f32)(inp->mouse_y - (text_r.y + text_r.h) + 1);
        f32 delta_px = dir * editor_autoscroll_speed(over, dpi) * step_dt;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        if (!editor_scroll_shift_px(app, tab, delta_px, lh, max_top_line, max_top_sub, fpx, wrap_w, eff_tab_w)) {
            moved = 1;
        }
    }

    if (!note_tab_effective_word_wrap(app, tab)) {
        i32 max_sx = i32_max(0, tab->max_vis_line_px + editor_text_pad_x(app) - wrap_w);
        if (inp->mouse_x < text_r.x && tab->scroll_x > 0) {
            f32 over = (f32)(text_r.x - inp->mouse_x);
            i32 step_x = i32_max(1, (i32)(editor_autoscroll_speed(over, dpi) * step_dt + NE_HALF_ROUND));
            tab->scroll_x = i32_max(0, tab->scroll_x - step_x);
            moved = 1;
        } else if (inp->mouse_x >= text_r.x + text_r.w && tab->scroll_x < max_sx) {
            f32 over = (f32)(inp->mouse_x - (text_r.x + text_r.w) + 1);
            i32 step_x = i32_max(1, (i32)(editor_autoscroll_speed(over, dpi) * step_dt + NE_HALF_ROUND));
            tab->scroll_x = i32_min(max_sx, tab->scroll_x + step_x);
            moved = 1;
        }
    }
    return moved;
}

static i32 editor_utf8_strict_len(const u8 *p, const u8 *end, u32 *out_cp) {
    if (p >= end) return 0;
    u8 b0 = p[0];
    if (b0 < UTF8_ASCII_LIMIT) {
        if (out_cp) *out_cp = (u32)b0;
        return 1;
    }
    if ((b0 & UTF8_LEAD2_MASK) == UTF8_LEAD2_TAG) {
        if (p + 1 >= end || (p[1] & UTF8_CONT_MASK) != UTF8_CONT_TAG) return 0;
        u32 cp = ((u32)(b0 & UTF8_LEAD2_VAL) << UTF8_SHIFT_1) | (u32)(p[1] & UTF8_CONT_VAL);
        if (cp < UTF8_MIN_2) return 0;
        if (out_cp) *out_cp = cp;
        return UTF8_LEN_2;
    }
    if ((b0 & UTF8_LEAD3_MASK) == UTF8_LEAD3_TAG) {
        if (p + 2 >= end || (p[1] & UTF8_CONT_MASK) != UTF8_CONT_TAG ||
            (p[2] & UTF8_CONT_MASK) != UTF8_CONT_TAG) return 0;
        u32 cp = ((u32)(b0 & UTF8_LEAD3_VAL) << UTF8_SHIFT_2) |
                 ((u32)(p[1] & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(p[2] & UTF8_CONT_VAL);
        if (cp < UTF8_MIN_3 || (cp >= NE_UTF8_SURR_LO && cp <= NE_UTF8_SURR_HI)) return 0;
        if (out_cp) *out_cp = cp;
        return UTF8_LEN_3;
    }
    if ((b0 & UTF8_LEAD4_MASK) == UTF8_LEAD4_TAG) {
        if (p + UTF8_LEN_3 >= end || (p[1] & UTF8_CONT_MASK) != UTF8_CONT_TAG ||
            (p[2] & UTF8_CONT_MASK) != UTF8_CONT_TAG ||
            (p[UTF8_LEN_3] & UTF8_CONT_MASK) != UTF8_CONT_TAG) return 0;
        u32 cp = ((u32)(b0 & UTF8_LEAD4_VAL) << UTF8_SHIFT_3) |
                 ((u32)(p[1] & UTF8_CONT_VAL) << UTF8_SHIFT_2) |
                 ((u32)(p[2] & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(p[UTF8_LEN_3] & UTF8_CONT_VAL);
        if (cp < UTF8_MIN_4 || cp > UTF8_MAX_CP) return 0;
        if (out_cp) *out_cp = cp;
        return UTF8_LEN_4;
    }
    return 0;
}

static b32 editor_highlight_find_on_row_ex(SwCanvas *c, const ThemePalette *th, Str line, i32 seg_start,
                                           i32 seg_end, i64 line_doc_start, Str query, b32 case_sens,
                                           b32 whole_word, i64 sel_lo, i64 sel_hi, b32 has_sel,
                                           i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 tab_w, OS_FontStyle font_style) {
    if (query.len <= 0 || query.len > seg_end - seg_start) return 0;
    b32 hit = 0;
    i32 qlen = (i32)query.len;
    i32 lim = seg_end - qlen;
    i32 pen_byte = seg_start;
    i32 pen_26_6 = 0;
    for (i32 p = seg_start; p <= lim; ) {
        b32 ok = 1;
        for (isize k = 0; k < query.len; ++k) {
            u8 a = case_sens ? (u8)line.data[p + k] : ascii_lower((u8)line.data[p + k]);
            u8 b = case_sens ? (u8)query.data[k] : ascii_lower((u8)query.data[k]);
            if (a != b) {
                ok = 0;
                break;
            }
        }
        if (ok && whole_word) {
            b32 left_ok = (p == 0) || !note_polish_is_word_byte((u8)line.data[p - 1]);
            b32 right_ok = (p + qlen >= line.len) || !note_polish_is_word_byte((u8)line.data[p + qlen]);
            if (!left_ok || !right_ok) ok = 0;
        }
        if (ok) {
            if (p > pen_byte) {
                pen_26_6 += note_measure_span_26_6(line, pen_byte, p, pen_26_6, font_style, fpx, tab_w);
                pen_byte = p;
            }
            i32 x0 = base_x + ((pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT);
            pen_26_6 += note_measure_span_26_6(line, pen_byte, p + qlen, pen_26_6, font_style, fpx, tab_w);
            pen_byte = p + qlen;
            i32 x1 = base_x + ((pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT);
            i64 doc_lo = line_doc_start + p;
            b32 is_cur = has_sel && doc_lo == sel_lo && (doc_lo + query.len) == sel_hi;
            draw_rect_fill(c, rect_make(x0, row_y, i32_max(2, x1 - x0), lh), is_cur ? th->find_cur_bg : th->find_match_bg);
            hit = 1;
            p += qlen;
        } else {
            p++;
        }
    }
    return hit;
}

static b32 editor_highlight_find_on_row(SwCanvas *c, const ThemePalette *th, Str line, i32 seg_start, i32 seg_end,
                                        i64 line_doc_start, Str query, b32 case_sens, i64 sel_lo, i64 sel_hi,
                                        b32 has_sel, i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 tab_w) {
    return editor_highlight_find_on_row_ex(c, th, line, seg_start, seg_end, line_doc_start, query, case_sens,
                                           0, sel_lo, sel_hi, has_sel, base_x, row_y, lh, fpx, tab_w, OS_FONT_MONO);
}

static void editor_draw_ws_space(SwCanvas *c, i32 x, i32 y, i32 adv, i32 lh, f32 dpi, Color col) {
    i32 min_dot = ui_sc(dpi, (f32)NE_WS_DOT_MIN, NE_WS_DOT_MIN);
    i32 sz = i32_max(min_dot, lh / NE_WS_DOT_DIV);
    i32 cx = x + (adv - sz) / 2;
    i32 cy = y + (lh - sz) / 2;
    draw_rect_fill(c, rect_make(cx, cy, sz, sz), col);
}

static void editor_draw_ws_tab(SwCanvas *c, i32 x, i32 y, i32 adv, i32 lh, f32 dpi, Color col) {
    i32 thk = i32_max(1, (i32)(dpi + NE_STROKE_BIAS));
    i32 in_l = ui_sc(dpi, (f32)NE_WS_TAB_IN_L, NE_WS_TAB_IN_L);
    i32 in_r = ui_sc(dpi, (f32)NE_WS_TAB_IN_R, NE_WS_TAB_IN_R);
    i32 min_adv = ui_sc(dpi, (f32)NE_WS_TAB_MIN_ADV, NE_WS_TAB_MIN_ADV);
    i32 tip = ui_sc(dpi, (f32)NE_WS_TAB_TIP, NE_WS_TAB_TIP);
    i32 tip_w = i32_max(2, thk * 2);
    i32 my = y + (lh - thk) / 2;
    i32 x0 = x + in_l;
    i32 x1 = x + i32_max(min_adv, adv - in_r);
    if (x1 <= x0 + tip_w) return;
    draw_rect_fill(c, rect_make(x0, my, x1 - x0, thk), col);
    draw_rect_fill(c, rect_make(x1 - tip, my - thk * 2, tip_w, thk), col);
    draw_rect_fill(c, rect_make(x1 - tip_w, my - thk, tip_w, thk), col);
    draw_rect_fill(c, rect_make(x1 - tip_w, my + thk, tip_w, thk), col);
    draw_rect_fill(c, rect_make(x1 - tip, my + thk * 2, tip_w, thk), col);
}

static void editor_draw_ws_ideo(SwCanvas *c, i32 x, i32 y, i32 adv, i32 lh, f32 dpi, Color col) {
    i32 thk = i32_max(1, (i32)(dpi + NE_STROKE_BIAS));
    i32 min_pad = ui_sc(dpi, (f32)NE_WS_DOT_MIN, NE_WS_DOT_MIN);
    i32 min_sz = ui_sc(dpi, (f32)NE_WS_IDEO_MIN, NE_WS_IDEO_MIN);
    i32 pad = i32_max(min_pad, lh / NE_WS_IDEO_DIV);
    i32 bw = i32_max(min_sz, adv - pad * 2);
    i32 bh = i32_max(min_sz, lh - pad * 2);
    draw_rect_outline(c, rect_make(x + pad, y + pad, bw, bh), col, thk);
}

static i32 editor_row_from_y(const VisRowInfo *rows, i32 row_count, i32 mouse_y) {
    for (i32 ri = 0; ri < row_count; ++ri) {
        if (mouse_y < rows[ri].y + rows[ri].row_h) {
            if (ri > 0 && mouse_y < rows[ri].y) {
                i32 mid = (rows[ri - 1].y + rows[ri - 1].row_h + rows[ri].y) / 2;
                return (mouse_y < mid) ? (ri - 1) : ri;
            }
            return ri;
        }
    }
    return row_count - 1;
}

static i64 editor_hit_doc_offset(const VisRowInfo *rows, const Str *row_lines, i32 row_count,
                                 i32 mouse_x, i32 mouse_y, const EditorHitCtx *hc, i32 *out_row) {
    i32 hit_r = editor_row_from_y(rows, row_count, mouse_y);
    if (out_row) *out_row = hit_r;
    const VisRowInfo *vr = &rows[hit_r];
    if (hc->md_wy && vr->md_kind != 0) {
        return md_hit_doc_offset(vr, row_lines[hit_r], mouse_x, hc);
    }
    isize byte_in_line = note_byte_from_x_px(row_lines[hit_r], vr->seg_start, vr->seg_end,
                                             mouse_x - hc->base_x, hc->font_style, hc->fpx, hc->eff_tab_w);
    return vr->line_doc_start + (i64)byte_in_line;
}

static void editor_apply_anchor_range(NoteTab *tab, i64 lo, i64 hi) {
    if (lo < tab->click_anchor_lo) {
        tab->doc.sel_anchor = tab->click_anchor_hi;
        tab->doc.cursor = lo;
    } else if (hi > tab->click_anchor_hi) {
        tab->doc.sel_anchor = tab->click_anchor_lo;
        tab->doc.cursor = hi;
    } else {
        tab->doc.sel_anchor = tab->click_anchor_lo;
        tab->doc.cursor = tab->click_anchor_hi;
    }
    tab->doc.has_sel = (tab->doc.cursor != tab->doc.sel_anchor);
}

static void editor_drag_text_hover_cursor(const NoteUi *ui, const NoteTab *tab, const VisRowInfo *rows,
                                          const Str *row_lines, i32 row_count, b32 has_sel, i64 sel_lo,
                                          i64 sel_hi, const EditorHitCtx *hc) {
    if (!ui->f.cursor || !has_sel || tab->drag_text_state != DRAG_TEXT_IDLE || tab->selecting_text || row_count <= 0) return;
    i64 hover_off = editor_hit_doc_offset(rows, row_lines, row_count, ui->f.inp->mouse_x, ui->f.inp->mouse_y, hc, 0);
    if (hover_off >= sel_lo && hover_off < sel_hi) *ui->f.cursor = OS_CURSOR_ARROW;
}

static b32 editor_drag_text_try_begin(NoteTab *tab, const OS_Input *inp, b32 has_sel, b32 shift,
                                      b32 rapid_multi, i64 sel_lo, i64 sel_hi, i64 hit_off) {
    if (!has_sel || shift || rapid_multi || hit_off < sel_lo || hit_off >= sel_hi) {
        tab->drag_text_state = DRAG_TEXT_IDLE;
        return 0;
    }
    tab->drag_text_state = DRAG_TEXT_PRESSED;
    tab->drag_text_start_x = inp->mouse_x;
    tab->drag_text_start_y = inp->mouse_y;
    tab->drag_text_lo = sel_lo;
    tab->drag_text_hi = sel_hi;
    tab->drag_text_drop_off = hit_off;
    tab->selecting_text = 0;
    tab->selecting_dragged = 0;
    return 1;
}

static void editor_drag_text_update(NoteUi *ui, NoteTab *tab, const VisRowInfo *rows,
                                    const Str *row_lines, i32 row_count,
                                    const EditorHitCtx *hc) {
    if (tab->drag_text_state == DRAG_TEXT_IDLE) return;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;

    if (inp->btn_down[OS_MBTN_LEFT] && app->focus == FOCUS_EDITOR) {
        if (tab->drag_text_state == DRAG_TEXT_PRESSED) {
            i32 thresh = ui_sc(hc->dpi, (f32)NE_DRAG_TEXT_THRESH_PX, NE_DRAG_TEXT_THRESH_PX);
            i32 dx = i32_abs(inp->mouse_x - tab->drag_text_start_x);
            i32 dy = i32_abs(inp->mouse_y - tab->drag_text_start_y);
            if (dx + dy >= thresh) {
                tab->drag_text_state = DRAG_TEXT_ACTIVE;
                *ui->f.needs_redraw = 1;
            }
        }
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_ARROW;
        if (tab->drag_text_state == DRAG_TEXT_ACTIVE) {
            SwCanvas *c = ui->f.c;
            if (!inp->mouse_in_window || inp->mouse_x < 0 || inp->mouse_y < 0 ||
                inp->mouse_x >= c->w || inp->mouse_y >= c->h) {
                i64 dlen = i64_clamp(0, tab->drag_text_hi - tab->drag_text_lo, (i64)NE_DRAG_OUT_MAX_BYTES);
                if (dlen > 0) {
                    u8 *dbuf = (u8 *)os_mem_alloc((usize)dlen);
                    if (dbuf) {
                        i64 got = doc_read_bytes(&tab->doc, tab->drag_text_lo, dbuf, dlen);
                        if (got > 0) (void)os_window_begin_drag_text(str_make(dbuf, (isize)got));
                        os_mem_free(dbuf);
                    }
                }
                tab->drag_text_state = DRAG_TEXT_IDLE;
                *ui->f.needs_redraw = 1;
                return;
            }
            if (row_count > 0) {
                tab->drag_text_drop_off = editor_hit_doc_offset(rows, row_lines, row_count, inp->mouse_x, inp->mouse_y, hc, 0);
            }
        }
        return;
    }

    if (tab->drag_text_state == DRAG_TEXT_ACTIVE) {
        if (inp->btn_released[OS_MBTN_LEFT] && app->focus == FOCUS_EDITOR) {
            if (row_count > 0) {
                tab->drag_text_drop_off = editor_hit_doc_offset(rows, row_lines, row_count, inp->mouse_x, inp->mouse_y, hc, 0);
            }
            b32 copy_only = (inp->mods & OS_MOD_CTRL) != 0;
            if (doc_move_range(&tab->doc, tab->drag_text_lo, tab->drag_text_hi,
                               tab->drag_text_drop_off, copy_only, ui->now_sec)) {
                if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = ui->now_sec;
                note_app_refresh_tab_meta(app, tab);
                note_app_sync_window_title(app);
                *ui->f.needs_redraw = 1;
            } else if (!copy_only) {
                doc_move_cursor(&tab->doc, tab->drag_text_drop_off, 0);
                *ui->f.needs_redraw = 1;
            }
        }
    } else if (tab->drag_text_state == DRAG_TEXT_PRESSED && inp->btn_released[OS_MBTN_LEFT] &&
               app->focus == FOCUS_EDITOR) {
        doc_move_cursor(&tab->doc, tab->drag_text_drop_off, 0);
        *ui->f.needs_redraw = 1;
    }
    tab->drag_text_state = DRAG_TEXT_IDLE;
}

static void editor_drag_img_update(NoteUi *ui, NoteTab *tab, const VisRowInfo *rows,
                                   i32 row_count, f32 dpi) {
    if (!tab->drag_img_pending) return;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (!inp->btn_down[OS_MBTN_LEFT] || app->focus != FOCUS_EDITOR) {
        if (inp->btn_released[OS_MBTN_LEFT] && row_count > 0) {
            i32 hit_r = editor_row_from_y(rows, row_count, tab->drag_img_start_y);
            doc_move_cursor(&tab->doc, rows[hit_r].line_doc_start, 0);
            tab->preferred_x_px = IDX_NONE;
            app->caret_blink_epoch = ui->now_sec;
            app->caret_visible = 1;
            *ui->f.needs_redraw = 1;
        }
        tab->drag_img_pending = 0;
        return;
    }
    i32 thresh = ui_sc(dpi, (f32)NE_DRAG_TEXT_THRESH_PX, NE_DRAG_TEXT_THRESH_PX);
    i32 dx = i32_abs(inp->mouse_x - tab->drag_img_start_x);
    i32 dy = i32_abs(inp->mouse_y - tab->drag_img_start_y);
    if (dx >= thresh || dy >= thresh) {
        (void)os_window_begin_drag_file(tab->drag_img_path);
        tab->drag_img_pending = 0;
        *ui->f.needs_redraw = 1;
    } else if (ui->f.cursor) {
        *ui->f.cursor = OS_CURSOR_HAND;
    }
}

static void editor_sel_drag_update(NoteUi *ui, NoteTab *tab, const VisRowInfo *rows,
                                   const Str *row_lines, i32 row_count, const EditorHitCtx *hc) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (!inp->btn_down[OS_MBTN_LEFT] || app->focus != FOCUS_EDITOR) {
        tab->selecting_text = 0;
        tab->selecting_dragged = 0;
        return;
    }
    if (!tab->selecting_text || row_count <= 0) return;
    if (!tab->selecting_dragged) {
        if (i32_abs(inp->mouse_x - tab->sel_press_x) < NE_SEL_DRAG_THRESH_PX &&
            i32_abs(inp->mouse_y - tab->sel_press_y) < NE_SEL_DRAG_THRESH_PX) return;
        tab->selecting_dragged = 1;
    }
    tab->preferred_x_px = IDX_NONE;
    if (tab->click_count >= NE_CLICK_LINE) {
        i32 hit_r = editor_row_from_y(rows, row_count, inp->mouse_y);
        i64 ls = 0, le = 0, lnext = 0;
        doc_line_bounds(&tab->doc, rows[hit_r].line_idx, &ls, &le, &lnext);
        editor_apply_anchor_range(tab, ls, lnext);
    } else {
        i64 drag_off = editor_hit_doc_offset(rows, row_lines, row_count, inp->mouse_x, inp->mouse_y, hc, 0);
        if (tab->click_count == NE_CLICK_WORD) {
            i64 w0 = 0, w1 = 0;
            doc_expand_word_at(&tab->doc, drag_off, &w0, &w1);
            editor_apply_anchor_range(tab, w0, w1);
        } else {
            if (!tab->doc.has_sel) {
                tab->doc.sel_anchor = tab->doc.cursor;
                tab->doc.has_sel = 1;
            }
            tab->doc.cursor = drag_off;
            if (tab->doc.cursor == tab->doc.sel_anchor) tab->doc.has_sel = 0;
        }
    }
}

static void editor_draw_drop_caret(SwCanvas *c, const ThemePalette *th, const NoteTab *tab,
                                   const VisRowInfo *vr, Str lstr, i32 base_x,
                                   i32 fpx, i32 eff_tab_w, i32 caret_w) {
    if (tab->drag_text_state != DRAG_TEXT_ACTIVE) return;
    i64 rel_drop = tab->drag_text_drop_off - vr->line_doc_start;
    if (!((rel_drop >= vr->seg_start && rel_drop < vr->seg_end) ||
          (vr->is_last_subrow && rel_drop == vr->seg_end))) return;
    i32 dx = base_x + note_measure_span_px(lstr, vr->seg_start, (i32)rel_drop, 0, editor_tab_font_style(tab), fpx, eff_tab_w);
    draw_rect_fill(c, rect_make(dx, vr->y + 1, caret_w + 1, i32_max(NE_CARET_MIN_H, vr->row_h - 2)), th->accent_bg);
}

static void editor_draw_text_row_style(SwCanvas *c, const ThemePalette *th, Str line,
                                       i32 seg_start, i32 seg_end, i32 base_x, i32 text_y, i32 row_y,
                                       i32 lh, i32 fpx, f32 dpi, i32 tab_w, b32 show_ws,
                                       const SynSpan *spans, i32 span_count, i32 syn_base_off,
                                       b32 is_last_subrow, NoteEol eol, b32 has_bg, u32 bg_px, OS_FontStyle font_style) {
    const OS_FontPage *pg = os_font_page(font_style, fpx);
    i32 space_adv_26_6 = note_space_adv_26_6(pg, font_style, fpx);

    i32 span_i = 0, sp_hi = span_count;
    i32 abs_seg_start = syn_base_off + seg_start;
    while (span_i < sp_hi) {
        i32 mid = span_i + (sp_hi - span_i) / 2;
        if (spans[mid].end <= abs_seg_start) span_i = mid + 1;
        else sp_hi = mid;
    }
    i32 clip_r = c->clip.x + c->clip.w;
    i32 base_26_6 = base_x * (1 << OS_FONT_ADV_SHIFT), pen_26_6 = base_26_6;
    u32 prev_cp = 0u;
    i32 pos = seg_start;
    while (pos < seg_end) {
        if (((pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT) >= clip_r) break;
        u8 b = (u8)line.data[pos];
        if (b == '\t') {
            i32 adv_26_6 = note_tab_advance_26_6(pen_26_6 - base_26_6, space_adv_26_6, tab_w);
            i32 px0 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            pen_26_6 += adv_26_6;
            i32 px1 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            if (show_ws) editor_draw_ws_tab(c, px0, row_y, i32_max(1, px1 - px0), lh, dpi, th->ws_glyph);
            prev_cp = 0u;
            pos++;
            continue;
        }
        if (b < NE_ASCII_CTRL_MAX || b == NE_ASCII_DEL) {
            prev_cp = 0u;
            (void)draw_text_pen_26_6(c, font_style, fpx, &pen_26_6, &prev_cp, text_y,
                                     STR("\xC2\xB7"), th->ws_glyph, DECO_NONE, has_bg, bg_px);
            prev_cp = 0u;
            pos++;
            continue;
        }
        if (b >= UTF8_ASCII_LIMIT) {
            u32 cp = 0;
            i32 ulen = editor_utf8_strict_len(line.data + pos, line.data + seg_end, &cp);
            if (ulen <= 0) {
                prev_cp = 0u;
                (void)draw_text_pen_26_6(c, font_style, fpx, &pen_26_6, &prev_cp, text_y,
                                         STR("\xEF\xBF\xBD"), th->ws_glyph, DECO_NONE, has_bg, bg_px);
                prev_cp = 0u;
                pos++;
                continue;
            }
            if (show_ws && cp == NE_WS_IDEO_SPACE) {
                if (prev_cp != 0u) pen_26_6 += os_font_kerning_26_6(font_style, fpx, prev_cp, cp);
                OS_Glyph g = os_font_glyph(font_style, fpx, cp);
                i32 adv_26_6 = (g.adv_26_6 > 0) ? g.adv_26_6
                             : (g.advance > 0 ? (g.advance << OS_FONT_ADV_SHIFT) : (space_adv_26_6 * 2));
                i32 px0 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
                pen_26_6 += adv_26_6;
                i32 px1 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
                editor_draw_ws_ideo(c, px0, row_y, i32_max(1, px1 - px0), lh, dpi, th->ws_glyph);
                prev_cp = cp;
                pos += ulen;
                continue;
            }
        }
        if (show_ws && b == ' ') {
            if (pg && prev_cp >= (u32)ASCII_SPACE && prev_cp < (u32)ASCII_END) {
                pen_26_6 += (i32)pg->ascii_kern_26_6[prev_cp - (u32)ASCII_SPACE][0];
            } else if (prev_cp != 0u) {
                pen_26_6 += os_font_kerning_26_6(font_style, fpx, prev_cp, (u32)ASCII_SPACE);
            }
            i32 px0 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            pen_26_6 += space_adv_26_6;
            i32 px1 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            editor_draw_ws_space(c, px0, row_y, i32_max(1, px1 - px0), lh, dpi, th->ws_glyph);
            prev_cp = (u32)ASCII_SPACE;
            pos++;
            continue;
        }

        i32 abs_pos = syn_base_off + pos;
        while (span_i < span_count && spans[span_i].end <= abs_pos) span_i++;
        Color col = th->text;
        i32 run_limit = seg_end;
        if (span_i < span_count) {
            if (abs_pos >= spans[span_i].start && abs_pos < spans[span_i].end) {
                SynTokKind k = spans[span_i].kind;
                col = (k < SYN_KIND_COUNT) ? th->syn[k] : th->text;
                i32 sp_rel_end = spans[span_i].end - syn_base_off;
                if (sp_rel_end < run_limit) run_limit = sp_rel_end;
            } else if (spans[span_i].start > abs_pos) {
                i32 sp_rel_start = spans[span_i].start - syn_base_off;
                if (sp_rel_start < run_limit) run_limit = sp_rel_start;
            }
        }

        i32 run_start = pos;
        while (pos < run_limit) {
            u8 ch = (u8)line.data[pos];
            if (ch < NE_ASCII_CTRL_MAX || ch == NE_ASCII_DEL) break;
            if (show_ws && ch == ' ') break;
            if (ch >= UTF8_ASCII_LIMIT) {
                u32 cp = 0;
                i32 ulen = editor_utf8_strict_len(line.data + pos, line.data + seg_end, &cp);
                if (ulen <= 0) break;
                if (show_ws && cp == NE_WS_IDEO_SPACE) break;
                if (pos + ulen > run_limit) {
                    if (pos > run_start) break;
                    pos += ulen;
                    break;
                }
                pos += ulen;
            } else {
                pos++;
            }
        }
        if (pos > run_start) {
            Str run = str_slice(line, run_start, pos);
            (void)draw_text_pen_26_6(c, font_style, fpx, &pen_26_6, &prev_cp,
                                     text_y, run, col, DECO_NONE, has_bg, bg_px);
        }
    }

    if (show_ws && is_last_subrow) {
        Str eol_mark = (eol == NOTE_EOL_CRLF) ? STR("CRLF") : ((eol == NOTE_EOL_CR) ? STR("CR") : STR("LF"));
        i32 epx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)NE_EOL_FONT_SUB, NE_EOL_FONT_SUB));
        OS_FontMetrics efm = os_font_metrics(OS_FONT_REGULAR, epx);
        i32 end_x = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        draw_text(c, OS_FONT_REGULAR, epx, end_x + ui_sc(dpi, (f32)NE_EOL_GAP_X, NE_EOL_GAP_X),
                  row_y + (lh - efm.line_height) / 2, eol_mark, th->ws_glyph);
    }
}

static void editor_draw_text_row(SwCanvas *c, const ThemePalette *th, Str line, i32 seg_start, i32 seg_end, i32 base_x, i32 text_y, i32 row_y, i32 lh, i32 fpx, f32 dpi, i32 tab_w, b32 show_ws, const SynSpan *spans, i32 span_count, i32 syn_base_off, b32 is_last_subrow, NoteEol eol, b32 has_bg, u32 bg_px) {
    editor_draw_text_row_style(c, th, line, seg_start, seg_end, base_x, text_y, row_y, lh, fpx, dpi, tab_w, show_ws, spans, span_count, syn_base_off, is_last_subrow, eol, has_bg, bg_px, OS_FONT_MONO);
}
