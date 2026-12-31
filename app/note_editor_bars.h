#pragma once

/*
 * app/note_editor_bars.h — Editor Scrollbars, Smooth Scroll Physics, Edge Auto-Scroll
 * & Empty-State Renderer (Pure C11, zero libc/OS headers).
 *
 * Included by app/note_editor_view.h.
 */

enum {
    NE_EMPTY_PAD_X         = 16,
    NE_EMPTY_PAD_MIN       = 8,
    NE_DRAG_TEXT_THRESH_PX = 4,
    NE_SEL_DRAG_THRESH_PX  = 3,
    NE_DRAG_OUT_MAX_BYTES  = 4 * 1024 * 1024,
};

static const f32 NE_AUTOSCROLL_BASE_PX = 180.0f;
static const f32 NE_AUTOSCROLL_GAIN    = 6.0f;
static const f32 NE_AUTOSCROLL_MAX_PX  = 2400.0f;

static inline Color editor_sbar_thumb_color(const ThemePalette *th, b32 dragging, b32 hot) {
    if (dragging) return th->accent_bg;
    return hot ? th->scroll_thumb_hot : th->scroll_thumb;
}

static inline f32 editor_autoscroll_speed(f32 over, f32 dpi) {
    return f32_min(NE_AUTOSCROLL_MAX_PX * dpi,
                   NE_AUTOSCROLL_BASE_PX * dpi + over * NE_AUTOSCROLL_GAIN);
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
    Str hint = STR("No open tabs \xE2\x80\x94 Ctrl+N for new scratch, Ctrl+O to open file");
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

static inline b32 editor_at_top(i64 top_line, i32 top_sub) {
    return (top_line <= 0 && top_sub <= 0) ? 1 : 0;
}

static inline b32 editor_at_bottom(i64 top_line, i32 top_sub, i64 max_line, i32 max_sub) {
    return (top_line > max_line || (top_line == max_line && top_sub >= max_sub)) ? 1 : 0;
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

static b32 editor_sbar_drag_1d(const NoteUi *ui, b32 hot, i32 trk_pos, i32 trk_len,
                               i32 thumb_len, i32 *thumb_pos, b32 *dragging, i32 *grab_off,
                               i32 mouse_axis, f64 *out_frac) {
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

static void editor_draw_vscrollbar(NoteUi *ui, NoteTab *tab, Rect sr, i64 total_lines,
                                   i64 max_top_line, i32 max_top_sub, i32 vis_rows, i32 lh,
                                   i32 corner_h) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    b32 hot = note_vscrollbar_begin(c, inp, ui->f.allow_input, sr);

    draw_rect_fill(c, sr, th->scroll_track);
    Rect trk = rect_make(sr.x, sr.y, sr.w, i32_max(0, sr.h - corner_h));
    b32 hot_trk = hot && ui_region_contains(trk, inp->mouse_x, inp->mouse_y);
    b32 sub_only = (max_top_line <= 0 && max_top_sub > 0) ? 1 : 0;
    if ((max_top_line <= 0 && max_top_sub <= 0) || trk.h <= NE_VBAR_MIN_H) {
        tab->dragging_vbar = 0;
        note_vscrollbar_end(c);
        return;
    }

    i32 thumb_min = i32_min(trk.h, ui_sc(z, (f32)NE_VBAR_THUMB_MIN, UI_SCROLL_THUMB_MIN));
    i32 inset = ui_sc(z, (f32)NE_VBAR_INSET, 1);
    i32 thumb_w = i32_max(2, trk.w - inset * 2);
    i32 thumb_x = trk.x + (trk.w - thumb_w) / 2;

    f64 denom_vis = sub_only ? (f64)(vis_rows + max_top_sub) : (f64)(total_lines + 1);
    f64 ratio_vis = (f64)vis_rows / (denom_vis > 0.0 ? denom_vis : 1.0);
    i32 thumb_h = i32_clamp(thumb_min, (i32)((f64)trk.h * ratio_vis + 0.5), trk.h);
    i32 travel = i32_max(1, trk.h - thumb_h);
    f64 sub_frac = (lh > 0) ? ((f64)tab->scroll_px_off / (f64)lh) : 0.0;
    f64 pos_frac = sub_only
                       ? f64_clamp(0.0, ((f64)tab->top_subrow + sub_frac) / (f64)max_top_sub, 1.0)
                       : f64_clamp(0.0, ((f64)tab->top_line + sub_frac) / (f64)max_top_line, 1.0);
    i32 thumb_y = trk.y + (i32)(pos_frac * (f64)travel + 0.5);

    f64 drag_frac = 0.0;
    if (editor_sbar_drag_1d(ui, hot_trk, trk.y, trk.h, thumb_h, &thumb_y,
                            &tab->dragging_vbar, &tab->vbar_grab_y, inp->mouse_y, &drag_frac)) {
        if (sub_only) {
            tab->top_line = 0;
            tab->top_subrow = i32_clamp(0, (i32)(drag_frac * (f64)max_top_sub + 0.5), max_top_sub);
            pos_frac = f64_clamp(0.0, (f64)tab->top_subrow / (f64)max_top_sub, 1.0);
        } else {
            tab->top_line = i64_clamp(0, (i64)(drag_frac * (f64)max_top_line + 0.5), max_top_line);
            tab->top_subrow = (tab->top_line == max_top_line && drag_frac >= 1.0) ? max_top_sub : 0;
            pos_frac = f64_clamp(0.0, (f64)tab->top_line / (f64)max_top_line, 1.0);
        }
        tab->scroll_px_off = 0.0f;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        thumb_y = trk.y + (i32)(pos_frac * (f64)travel + 0.5);
    }

    draw_rect_fill(c, rect_make(thumb_x, thumb_y, thumb_w, thumb_h),
                   editor_sbar_thumb_color(th, tab->dragging_vbar, hot_trk));
    note_vscrollbar_end(c);
}

static void editor_draw_hscrollbar(NoteUi *ui, NoteTab *tab, Rect sr, i32 content_w, i32 view_w) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    b32 hot = note_vscrollbar_begin(c, inp, ui->f.allow_input, sr);

    draw_rect_fill(c, sr, th->scroll_track);
    i32 eff_content = i32_max(content_w, tab->scroll_x + view_w);
    i32 max_sx = i32_max(0, eff_content - view_w);
    if (max_sx <= 0 || sr.w <= NE_VBAR_MIN_H) {
        tab->dragging_hbar = 0;
        note_vscrollbar_end(c);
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

    f64 drag_frac = 0.0;
    if (editor_sbar_drag_1d(ui, hot, sr.x, sr.w, thumb_w, &thumb_x,
                            &tab->dragging_hbar, &tab->hbar_grab_x, inp->mouse_x, &drag_frac)) {
        tab->scroll_x = i32_clamp(0, (i32)(drag_frac * (f64)max_sx + 0.5), max_sx);
        pos_frac = f64_clamp(0.0, (f64)tab->scroll_x / (f64)max_sx, 1.0);
        thumb_x = sr.x + (i32)(pos_frac * (f64)travel + 0.5);
    }

    draw_rect_fill(c, rect_make(thumb_x, thumb_y, thumb_w, thumb_h),
                   editor_sbar_thumb_color(th, tab->dragging_hbar, hot));
    note_vscrollbar_end(c);
}

static i32 editor_line_subrow_count(const NoteApp *app, const NoteTab *tab, i64 line_idx,
                                    i32 fpx, i32 wrap_w, i32 tab_w) {
    if (!app->word_wrap) return 1;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(scratch.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i64 lread = doc_read_line(&tab->doc, line_idx, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    i32 nseg = note_wrap_line(str_make(lbuf, (isize)lread), OS_FONT_MONO, fpx, tab_w,
                              wrap_w, segs, NOTE_WRAP_MAX_SEGS);
    scratch_end(scratch);
    return i32_max(1, nseg);
}

static void editor_walk_back_subrows(const NoteApp *app, const NoteTab *tab,
                                     i64 start_ln, i32 start_sub, i32 back_rows,
                                     i32 fpx, i32 wrap_w, i32 tab_w,
                                     i64 *out_ln, i32 *out_sub) {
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
            ln--;
            i32 nseg = editor_line_subrow_count(app, tab, ln, fpx, wrap_w, tab_w);
            sub = i32_max(0, nseg - 1);
            back--;
        }
    }
    if (out_ln) *out_ln = ln;
    if (out_sub) *out_sub = sub;
}

static void editor_calc_max_scroll(const NoteApp *app, const NoteTab *tab, i64 total_lines,
                                   i32 vis_rows, i32 fpx, i32 wrap_w, i32 tab_w,
                                   i64 *out_max_line, i32 *out_max_sub) {
    if (!app || !tab || total_lines <= 0) {
        if (out_max_line) *out_max_line = 0;
        if (out_max_sub) *out_max_sub = 0;
        return;
    }
    i32 vr = i32_max(1, vis_rows);
    if (!app->word_wrap) {
        i64 max_ln = (vr >= 2) ? i64_max(0, total_lines - (i64)vr + 1) : i64_max(0, total_lines - 1);
        if (out_max_line) *out_max_line = max_ln;
        if (out_max_sub) *out_max_sub = 0;
        return;
    }
    i64 last_ln = total_lines - 1;
    i32 last_sub = i32_max(0, editor_line_subrow_count(app, tab, last_ln, fpx, wrap_w, tab_w) - 1);
    i32 back = (vr >= 2) ? (vr - 2) : 0;
    editor_walk_back_subrows(app, tab, last_ln, last_sub, back,
                             fpx, wrap_w, tab_w, out_max_line, out_max_sub);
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

static b32 editor_scroll_shift_px(const NoteApp *app, NoteTab *tab, f32 delta_px, i32 lh,
                                  i64 max_top_line, i32 max_top_sub, i32 fpx, i32 wrap_w, i32 tab_w) {
    if (lh <= 0) return 0;
    f32 flh = (f32)lh;
    tab->scroll_px_off += delta_px;
    b32 hit_bound = 0;

    while (tab->scroll_px_off >= flh) {
        if (editor_clamp_bottom_overscroll(tab, max_top_line, max_top_sub)) {
            hit_bound = 1;
            break;
        }
        i32 nseg = editor_line_subrow_count(app, tab, tab->top_line, fpx, wrap_w, tab_w);
        if (tab->top_subrow + 1 < nseg &&
            (tab->top_line < max_top_line || tab->top_subrow + 1 <= max_top_sub)) {
            tab->top_subrow++;
            tab->scroll_px_off -= flh;
        } else if (tab->top_line < max_top_line) {
            tab->top_line++;
            tab->top_subrow = 0;
            tab->scroll_px_off -= flh;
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
        if (tab->top_subrow > 0) {
            tab->top_subrow--;
            tab->scroll_px_off += flh;
        } else if (tab->top_line > 0) {
            tab->top_line--;
            i32 nseg = editor_line_subrow_count(app, tab, tab->top_line, fpx, wrap_w, tab_w);
            tab->top_subrow = i32_max(0, nseg - 1);
            tab->scroll_px_off += flh;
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

static b32 editor_smooth_scroll_step(const NoteApp *app, NoteTab *tab, f32 dt, i32 lh,
                                     i64 max_top_line, i32 max_top_sub, i32 fpx,
                                     i32 wrap_w, i32 tab_w) {
    f32 x0 = -tab->scroll_rem_px;
    if (!app->scroll_smooth ||
        (f32_abs(x0) < UI_SCROLL_SETTLE_PX && f32_abs(tab->scroll_vel_px) < UI_SCROLL_SETTLE_VEL)) {
        b32 moved = (f32_abs(tab->scroll_rem_px) >= UI_SCROLL_SETTLE_PX);
        if (moved) {
            (void)editor_scroll_shift_px(app, tab, tab->scroll_rem_px, lh,
                                         max_top_line, max_top_sub, fpx, wrap_w, tab_w);
        }
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        return 0;
    }

    f32 step_dt = f32_clamp(UI_SCROLL_DT_MIN, dt > 0.0f ? dt : UI_SCROLL_DT_DEF, UI_SCROLL_DT_MAX);
    f32 wt = UI_SCROLL_SPRING_W * step_dt;
    f32 decay = 1.0f / (1.0f + wt + NE_HALF_ROUND * wt * wt + UI_SCROLL_EXP_C3 * wt * wt * wt);
    f32 b = tab->scroll_vel_px + UI_SCROLL_SPRING_W * x0;
    f32 next_x = (x0 + b * step_dt) * decay;
    f32 next_v = (tab->scroll_vel_px - UI_SCROLL_SPRING_W * b * step_dt) * decay;
    f32 move_px = next_x - x0;

    b32 hit = editor_scroll_shift_px(app, tab, move_px, lh, max_top_line, max_top_sub,
                                     fpx, wrap_w, tab_w);
    if (hit) {
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        return 0;
    }
    tab->scroll_rem_px = -next_x;
    tab->scroll_vel_px = next_v;
    if (f32_abs(tab->scroll_rem_px) < UI_SCROLL_SETTLE_PX &&
        f32_abs(tab->scroll_vel_px) < UI_SCROLL_SETTLE_VEL) {
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        return 0;
    }
    return 1;
}

static b32 editor_edge_autoscroll(const NoteUi *ui, NoteTab *tab, Rect text_r, i32 lh,
                                  i64 max_top_line, i32 max_top_sub, i32 fpx,
                                  i32 wrap_w, i32 eff_tab_w) {
    const NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 dpi = editor_dpi(app);
    f32 step_dt = f32_clamp(UI_SCROLL_DT_MIN,
                            ui->f.dt > 0.0f ? ui->f.dt : UI_SCROLL_DT_DEF,
                            UI_SCROLL_DT_MAX);
    b32 moved = 0;

    if (inp->mouse_y < text_r.y || inp->mouse_y >= text_r.y + text_r.h) {
        f32 dir = (inp->mouse_y < text_r.y) ? -1.0f : 1.0f;
        f32 over = (inp->mouse_y < text_r.y)
                       ? (f32)(text_r.y - inp->mouse_y)
                       : (f32)(inp->mouse_y - (text_r.y + text_r.h) + 1);
        f32 delta_px = dir * editor_autoscroll_speed(over, dpi) * step_dt;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        if (!editor_scroll_shift_px(app, tab, delta_px, lh, max_top_line, max_top_sub,
                                    fpx, wrap_w, eff_tab_w)) {
            moved = 1;
        }
    }

    if (!app->word_wrap) {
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
            (p[2] & UTF8_CONT_MASK) != UTF8_CONT_TAG) {
            return 0;
        }
        u32 cp = ((u32)(b0 & UTF8_LEAD3_VAL) << UTF8_SHIFT_2) |
                 ((u32)(p[1] & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(p[2] & UTF8_CONT_VAL);
        if (cp < UTF8_MIN_3 || (cp >= NE_UTF8_SURR_LO && cp <= NE_UTF8_SURR_HI)) return 0;
        if (out_cp) *out_cp = cp;
        return UTF8_LEN_3;
    }
    if ((b0 & UTF8_LEAD4_MASK) == UTF8_LEAD4_TAG) {
        if (p + UTF8_LEN_3 >= end || (p[1] & UTF8_CONT_MASK) != UTF8_CONT_TAG ||
            (p[2] & UTF8_CONT_MASK) != UTF8_CONT_TAG ||
            (p[UTF8_LEN_3] & UTF8_CONT_MASK) != UTF8_CONT_TAG) {
            return 0;
        }
        u32 cp = ((u32)(b0 & UTF8_LEAD4_VAL) << UTF8_SHIFT_3) |
                 ((u32)(p[1] & UTF8_CONT_VAL) << UTF8_SHIFT_2) |
                 ((u32)(p[2] & UTF8_CONT_VAL) << UTF8_SHIFT_1) |
                 (u32)(p[UTF8_LEN_3] & UTF8_CONT_VAL);
        if (cp < UTF8_MIN_4 || cp > UTF8_MAX_CP) return 0;
        if (out_cp) *out_cp = cp;
        return UTF8_LEN_4;
    }
    return 0;
}

static b32 editor_highlight_find_on_row(SwCanvas *c, const ThemePalette *th, Str line,
                                        i32 seg_start, i32 seg_end, i64 line_doc_start,
                                        Str query, b32 case_sens, i64 sel_lo, i64 sel_hi,
                                        b32 has_sel, i32 base_x, i32 row_y, i32 lh,
                                        i32 fpx, i32 tab_w) {
    if (query.len <= 0 || query.len > seg_end - seg_start) return 0;
    b32 hit = 0;
    i32 lim = seg_end - (i32)query.len;
    for (i32 p = seg_start; p <= lim; ) {
        b32 ok = 1;
        for (isize k = 0; k < query.len; ++k) {
            u8 a = (u8)line.data[p + k];
            u8 b = (u8)query.data[k];
            if (!case_sens) {
                a = ascii_lower(a);
                b = ascii_lower(b);
            }
            if (a != b) {
                ok = 0;
                break;
            }
        }
        if (ok) {
            i32 x0 = base_x + note_measure_span_px(line, seg_start, p, 0, OS_FONT_MONO, fpx, tab_w);
            i32 x1 = base_x + note_measure_span_px(line, seg_start, p + (i32)query.len, 0, OS_FONT_MONO, fpx, tab_w);
            i64 doc_lo = line_doc_start + p;
            i64 doc_hi = doc_lo + query.len;
            b32 is_cur = has_sel && doc_lo == sel_lo && doc_hi == sel_hi;
            draw_rect_fill(c, rect_make(x0, row_y, i32_max(2, x1 - x0), lh),
                           is_cur ? th->find_cur_bg : th->find_match_bg);
            hit = 1;
            p += (i32)query.len;
        } else {
            p++;
        }
    }
    return hit;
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
        if (mouse_y < rows[ri].y + rows[ri].row_h) return ri;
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
                                             mouse_x - hc->base_x, OS_FONT_MONO, hc->fpx, hc->eff_tab_w);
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

static void editor_drag_text_hover_cursor(const NoteUi *ui, const NoteTab *tab,
                                          const VisRowInfo *rows, const Str *row_lines,
                                          i32 row_count, b32 has_sel, i64 sel_lo, i64 sel_hi,
                                          const EditorHitCtx *hc) {
    if (!ui->f.cursor || !has_sel || tab->drag_text_state != DRAG_TEXT_IDLE ||
        tab->selecting_text || row_count <= 0) {
        return;
    }
    i64 hover_off = editor_hit_doc_offset(rows, row_lines, row_count, ui->f.inp->mouse_x,
                                          ui->f.inp->mouse_y, hc, 0);
    if (hover_off >= sel_lo && hover_off < sel_hi) {
        *ui->f.cursor = OS_CURSOR_ARROW;
    }
}

static b32 editor_drag_text_try_begin(NoteTab *tab, const OS_Input *inp, b32 has_sel,
                                      b32 shift, b32 rapid_multi, i64 sel_lo, i64 sel_hi,
                                      i64 hit_off) {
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
                        if (got > 0) {
                            (void)os_window_begin_drag_text(str_make(dbuf, (isize)got));
                        }
                        os_mem_free(dbuf);
                    }
                }
                tab->drag_text_state = DRAG_TEXT_IDLE;
                *ui->f.needs_redraw = 1;
                return;
            }
            if (row_count > 0) {
                tab->drag_text_drop_off = editor_hit_doc_offset(rows, row_lines, row_count,
                                                                inp->mouse_x, inp->mouse_y, hc, 0);
            }
        }
        return;
    }

    if (tab->drag_text_state == DRAG_TEXT_ACTIVE) {
        if (inp->btn_released[OS_MBTN_LEFT] && app->focus == FOCUS_EDITOR) {
            if (row_count > 0) {
                tab->drag_text_drop_off = editor_hit_doc_offset(rows, row_lines, row_count,
                                                                inp->mouse_x, inp->mouse_y, hc, 0);
            }
            b32 copy_only = (inp->mods & OS_MOD_CTRL) != 0;
            if (doc_move_range(&tab->doc, tab->drag_text_lo, tab->drag_text_hi,
                               tab->drag_text_drop_off, copy_only, ui->now_sec)) {
                if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) {
                    tab->scratch_dirty_since = ui->now_sec;
                }
                note_app_refresh_tab_meta(app, tab);
                note_app_sync_window_title(app);
                *ui->f.needs_redraw = 1;
            } else if (!copy_only) {
                doc_move_cursor(&tab->doc, tab->drag_text_drop_off, 0);
                *ui->f.needs_redraw = 1;
            }
        }
    } else if (tab->drag_text_state == DRAG_TEXT_PRESSED) {
        if (inp->btn_released[OS_MBTN_LEFT] && app->focus == FOCUS_EDITOR) {
            doc_move_cursor(&tab->doc, tab->drag_text_drop_off, 0);
            *ui->f.needs_redraw = 1;
        }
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
            i32_abs(inp->mouse_y - tab->sel_press_y) < NE_SEL_DRAG_THRESH_PX) {
            return;
        }
        tab->selecting_dragged = 1;
    }
    tab->preferred_x_px = IDX_NONE;
    if (tab->click_count >= NE_CLICK_LINE) {
        i32 hit_r = editor_row_from_y(rows, row_count, inp->mouse_y);
        i64 ls = 0;
        i64 le = 0;
        i64 lnext = 0;
        doc_line_bounds(&tab->doc, rows[hit_r].line_idx, &ls, &le, &lnext);
        editor_apply_anchor_range(tab, ls, lnext);
    } else {
        i64 drag_off = editor_hit_doc_offset(rows, row_lines, row_count, inp->mouse_x,
                                             inp->mouse_y, hc, 0);
        if (tab->click_count == NE_CLICK_WORD) {
            i64 w0 = 0;
            i64 w1 = 0;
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
    if (!app->word_wrap && inp->mouse_x >= hc->text_r.x && inp->mouse_x < hc->text_r.x + hc->text_r.w) {
        i32 prev_sx = tab->scroll_x;
        note_sync_cursor_horiz(app, tab, doc_line_from_offset(&tab->doc, tab->doc.cursor), 0);
        if (tab->scroll_x != prev_sx) *ui->f.needs_redraw = 1;
    }
}

static void editor_draw_drop_caret(SwCanvas *c, const ThemePalette *th, const NoteTab *tab,
                                   const VisRowInfo *vr, Str lstr, i32 base_x,
                                   i32 fpx, i32 eff_tab_w, i32 caret_w) {
    if (tab->drag_text_state != DRAG_TEXT_ACTIVE) return;
    i64 rel_drop = tab->drag_text_drop_off - vr->line_doc_start;
    b32 on_seg = (rel_drop >= vr->seg_start && rel_drop < vr->seg_end) ||
                 (vr->is_last_subrow && rel_drop == vr->seg_end);
    if (!on_seg) return;
    i32 dx = base_x + note_measure_span_px(lstr, vr->seg_start, (i32)rel_drop, 0,
                                           OS_FONT_MONO, fpx, eff_tab_w);
    draw_rect_fill(c, rect_make(dx, vr->y + 1, caret_w + 1,
                                i32_max(NE_CARET_MIN_H, vr->row_h - 2)),
                   th->accent_bg);
}
