#pragma once

/* app/note_tab_bar.h — Tab strip rendering, overflow & drag chrome (included by note_chrome.h). */

static b32 note_tab_is_pinned(const NoteTab *nt) {
    if (!nt || !nt->v3_ext) return 0;
    return ((const NoteTabV3Ext *)nt->v3_ext)->pinned ? 1 : 0;
}

static void draw_tab_list_overlay(NoteUi *ui, ChromeAnchors *ca, Rect anchor_r, i32 f12, f32 z) {
    NoteApp *app = ui->app;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3 || !v3->tab_list_open) return;

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;

    enum {
        TLIST_MIN_W      = 220,
        TLIST_ROW_MIN_H  = 24,
        TLIST_PAD_MIN    = 6,
        TLIST_CLOSE_MIN  = 20,
        TLIST_CLOSE_PAD  = 4,
        TLIST_MAX_ROWS   = 16,
        NC_TAB_CTRL_CNT  = 3,
        NC_PIN_MARK_W    = 2,
        NC_PIN_MARK_H    = 6,
        NC_PIN_MARK_HALF = 3,
    };
    static const f32 TLIST_W_DP     = 260.0f;
    static const f32 TLIST_ROW_H_DP = 26.0f;
    static const f32 TLIST_PAD_DP   = 6.0f;

    i32 row_h = ui_sc(z, TLIST_ROW_H_DP, TLIST_ROW_MIN_H);
    i32 pad = ui_sc(z, TLIST_PAD_DP, TLIST_PAD_MIN);
    i32 pop_w = i32_min(i32_max(TLIST_MIN_W, ui_sc(z, TLIST_W_DP, TLIST_MIN_W)), i32_max(1, c->w - pad * 2));
    i32 vis_rows = i32_min(app->tab_count, TLIST_MAX_ROWS);
    i32 pop_h = i32_min(pad * 2 + i32_max(1, vis_rows) * row_h, i32_max(row_h + pad * 2, c->h - (anchor_r.y + anchor_r.h) - pad));
    i32 px = i32_clamp(pad, anchor_r.x + anchor_r.w - pop_w, i32_max(pad, c->w - pop_w - pad));
    i32 py = anchor_r.y + anchor_r.h + 2;
    Rect pr = rect_make(px, py, pop_w, pop_h);

    for (isize ki = 0; ki < inp->key_count; ++ki) {
        if (inp->keys[ki].key == OS_KEY_ESCAPE) {
            v3->tab_list_open = 0;
            *ui->f.needs_redraw = 1;
            return;
        }
    }
    if (ui->f.allow_input && inp->btn_pressed[OS_MBTN_LEFT] &&
        !ui_region_contains(pr, inp->mouse_x, inp->mouse_y) &&
        !ui_region_contains(anchor_r, inp->mouse_x, inp->mouse_y)) {
        v3->tab_list_open = 0;
        *ui->f.needs_redraw = 1;
        return;
    }

    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("tab_list_popup"), pr, UI_WF_NONE);
    draw_rect_fill(c, pr, th->bar_bg);
    draw_rect_fill(c, rect_get_top(pr, 1), th->bar_border);
    draw_rect_fill(c, rect_get_bottom(pr, 1), th->bar_border);
    draw_rect_fill(c, rect_get_left(pr, 1), th->bar_border);
    draw_rect_fill(c, rect_get_right(pr, 1), th->bar_border);

    Rect inner = rect_pad(pr, pad);
    i32 close_w = i32_max(TLIST_CLOSE_MIN, row_h - TLIST_CLOSE_PAD);
    i32 switch_idx = IDX_NONE;
    i32 close_idx = IDX_NONE;
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    canvas_push_clip(c, inner);
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        Rect rr = rect_make(inner.x, inner.y + ti * row_h, inner.w, row_h);
        if (rr.y >= inner.y + inner.h) break;
        const NoteTab *nt = &app->tabs[ti];
        b32 is_act = (ti == app->active_tab);
        b32 is_pin = note_tab_is_pinned(nt);
        b32 is_dirty = (!nt->is_diff && !nt->is_scratch && nt->doc.dirty) ? 1 : 0;
        b32 is_miss = (!nt->is_diff && nt->missing_file) ? 1 : 0;
        const char *base_t = nt->display_title[0] ? nt->display_title : (nt->is_diff ? note_tr_c(app, "Diff") : note_tr_c(app, "Scratch"));

        Rect xr = rect_make(rr.x + rr.w - close_w, rr.y, close_w, rr.h);
        b32 show_x = (!is_pin && rr.w > close_w * 2) ? 1 : 0;
        b32 rhot = ui->f.allow_input && ui_region_contains(rr, inp->mouse_x, inp->mouse_y);
        b32 xhot = show_x && ui->f.allow_input && ui_region_contains(xr, inp->mouse_x, inp->mouse_y);

        if (is_act) draw_rect_fill(c, rr, th->accent_bg);
        else if (rhot) draw_rect_fill(c, rr, th->hover_bg);

        if (xhot && inp->btn_pressed[OS_MBTN_LEFT]) {
            close_idx = ti;
        } else if (rhot && inp->btn_pressed[OS_MBTN_LEFT]) {
            switch_idx = ti;
        }

        Color fg = is_act ? th->accent_fg : (is_miss ? chrome_warn_amber(th) : th->text);
        i32 tx = rr.x + pad;
        i32 ty = rr.y + (rr.h - fm12.line_height) / 2;
        if (is_pin) {
            draw_text(c, OS_FONT_BOLD, f12, tx, ty, STR("* "), fg);
            tx += os_text_width(OS_FONT_BOLD, f12, STR("* "));
        } else if (is_dirty) {
            draw_text(c, OS_FONT_BOLD, f12, tx, ty, STR("\xE2\x80\xA2 "), fg);
            tx += os_text_width(OS_FONT_BOLD, f12, STR("\xE2\x80\xA2 "));
        }
        draw_text(c, is_act ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, tx, ty, str_from_cstr(base_t), fg);
        if (show_x) {
            Color xcol = xhot ? th->danger_fg : (is_act ? th->accent_fg : th->muted_text);
            ui_draw_icon_centered(c, xr, DRAW_ICON_CLOSE, xcol, UI_ICON_RATIO);
        }
    }
    canvas_pop_clip(c);
    note_surface_end(c);
    (void)ca;

    if (close_idx >= 0) {
        note_app_close_tab(app, close_idx, 0);
        *ui->f.needs_redraw = 1;
    } else if (switch_idx >= 0) {
        if (note_app_switch_tab(app, switch_idx, ui->now_sec)) *ui->f.needs_redraw = 1;
        v3->tab_list_open = 0;
        *ui->f.needs_redraw = 1;
    }
}

static void draw_tab_bar(NoteUi *ui, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 tabs_h = ca->tabs_h;
    app->tab_hover_hit_frame = 0;
    doc_begin_frame_budget(NC_FRAME_LAZY_PCS);

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    b32 custom_chrome = os_window_has_custom_chrome();
    b32 is_max = os_window_is_maximized();
    b32 is_fs = os_window_is_fullscreen();

    Rect bar = rect_make(0, 0, c->w, tabs_h);
    ca->tabs_rect = bar;
    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("tab_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->tab_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);

    i32 gap_m = ui_sc(z, (f32)NC_GAP_M, NC_GAP_S), win_btn_w = tabs_h;
    i32 win_ctrl_w = custom_chrome ? (win_btn_w * NC_WIN_BTN_COUNT) : 0;
    Rect win_ctrl_r = rect_cut_right(&bar, win_ctrl_w);
    i32 win_ctrl_x0 = win_ctrl_r.x;
    i32 drag_min_w = custom_chrome ? ui_sc(z, NC_WIN_DRAG_MIN_DP, NC_MIN_NEW_TAB_W) : 0;
    i32 new_tab_w = i32_max(tabs_h, ui_sc(z, NC_NEW_TAB_W_DP, NC_MIN_NEW_TAB_W));
    i32 tab_x_w = ui_sc(z, NC_TAB_XW_DP, NC_MIN_TAB_XW);
    i32 scroll_btn_w = ui_sc(z, (f32)NC_TAB_XW_DP, NC_MIN_TAB_XW);
    i32 tab_max_w = ui_sc(z, NC_TAB_CAP_DP, NC_MIN_TAB_CAP);
    i32 norm_min_w = ui_sc(z, NC_TAB_MIN_W_DP, NC_MIN_TAB_W);
    i32 pin_min_w = i32_max(tab_x_w, ui_sc(z, NC_TAB_MIN_W_DP * NC_HALF_F32, NC_MIN_TAB_XW));

    f32 dot_r = f32_max(NC_DIRTY_DOT_R_MIN, NC_DIRTY_DOT_R_DP * z);
    i32 dot_d = i32_max(NC_DIRTY_DOT_MIN_D, (i32)(dot_r + dot_r + NC_HALF_F32));
    Color dirty_dot_col = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);
    Color warn_col = chrome_warn_amber(th);

    i32 tab_widths[NOTE_MAX_TABS];
    mem_zero(tab_widths, sizeof(tab_widths));
    Str tab_labels[NOTE_MAX_TABS];
    mem_zero(tab_labels, sizeof(tab_labels));
    i32 total_tabs_w = 0;

    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const NoteTab *nt = &app->tabs[ti];
        const char *base_t = nt->display_title[0] ? nt->display_title : (nt->is_diff ? note_tr_c(app, "Diff") : note_tr_c(app, "Scratch"));
        b32 is_miss = (!nt->is_diff && nt->missing_file) ? 1 : 0;
        b32 is_dirty = (!nt->is_diff && !nt->is_scratch && nt->doc.dirty) ? 1 : 0;
        b32 has_dot = (is_dirty || nt->is_diff || is_miss) ? 1 : 0;
        b32 is_pin = note_tab_is_pinned(nt);
        Str tlabel = str_from_cstr(base_t);
        tab_labels[ti] = tlabel;
        i32 dot_lead = has_dot ? (dot_d + gap_m) : 0;
        i32 want_w = os_text_width(OS_FONT_BOLD, f12, tlabel) + dot_lead +
                     (is_pin ? gap_m : tab_x_w) + gap_m * NC_TAB_PAD_MULT;
        i32 min_w = is_pin ? pin_min_w : norm_min_w;
        i32 max_w = is_pin ? i32_min(tab_max_w, norm_min_w) : tab_max_w;
        tab_widths[ti] = i32_clamp(min_w, want_w, i32_max(min_w, max_w));
        total_tabs_w += tab_widths[ti];
    }

    i32 tab_area_max = i32_max(0, bar.w - new_tab_w - drag_min_w);
    enum { NC_TAB_CTRL_CNT = 3, NC_PIN_MARK_W = 2, NC_PIN_MARK_H = 6, NC_PIN_MARK_HALF = 3 };
    b32 has_overflow = (total_tabs_w > tab_area_max && app->tab_count > 1) ? 1 : 0;
    i32 ctrl_w = has_overflow ? (scroll_btn_w * NC_TAB_CTRL_CNT) : 0;
    i32 strip_w = i32_max(0, bar.w - new_tab_w - ctrl_w);
    if (!has_overflow) strip_w = i32_min(strip_w, total_tabs_w);

    NoteAppV3State *v3_st = note_app_v3_ensure(app);
    i32 max_scroll_x = has_overflow ? i32_max(0, total_tabs_w - strip_w) : 0;
    i32 scroll_x = 0;
    if (v3_st) {
        if (!has_overflow) {
            v3_st->tab_scroll_x = 0;
        } else {
            i32 act_x = 0;
            for (i32 ti = 0; ti < app->active_tab && ti < app->tab_count; ++ti) act_x += tab_widths[ti];
            i32 act_w = (app->active_tab >= 0 && app->active_tab < app->tab_count) ? tab_widths[app->active_tab] : 0;
            if (act_x < v3_st->tab_scroll_x) v3_st->tab_scroll_x = act_x;
            else if (act_x + act_w > v3_st->tab_scroll_x + strip_w) v3_st->tab_scroll_x = act_x + act_w - strip_w;
            v3_st->tab_scroll_x = i32_clamp(0, v3_st->tab_scroll_x, max_scroll_x);
        }
        scroll_x = v3_st->tab_scroll_x;
    }

    /* Fitts' law tab strip: flush at (0, 0), full bar height, zero dead gaps between tabs */
    Rect strip = rect_make(bar.x, bar.y, strip_w, bar.h);
    i32 close_tab_idx = IDX_NONE, switch_tab_idx = IDX_NONE;
    mem_zero(ca->tab_rects, sizeof(ca->tab_rects));

    b32 drag_vis = (app->tab_drag_state == TAB_DRAG_ACTIVE && app->tab_count >= 1 &&
                    tab_h_is_valid(app->dragging_tab) && tab_h_to_idx0(app->dragging_tab) < app->tab_count &&
                    inp->btn_down[OS_MBTN_LEFT]);

    i32 cur_x = strip.x - scroll_x;
    canvas_push_clip(c, strip);
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const NoteTab *nt = &app->tabs[ti];
        const char *base_t = nt->display_title[0] ? nt->display_title : (nt->is_diff ? note_tr_c(app, "Diff") : note_tr_c(app, "Scratch"));
        b32 is_miss = (!nt->is_diff && nt->missing_file) ? 1 : 0;
        b32 is_dirty = (!nt->is_diff && !nt->is_scratch && nt->doc.dirty) ? 1 : 0;
        b32 has_dot = (is_dirty || nt->is_diff || is_miss) ? 1 : 0;
        b32 is_pin = note_tab_is_pinned(nt);
        Str tlabel = tab_labels[ti];

        i32 tw = tab_widths[ti];
        Rect tr = rect_make(cur_x, strip.y, tw, strip.h);
        cur_x += tw;
        ca->tab_rects[ti] = tr;
        if (tr.x + tr.w <= strip.x || tr.x >= strip.x + strip.w) continue;

        const NoteAppV3State *v3_anim = note_app_v3_get(app);
        i32 anim_dx = v3_anim ? (i32)v3_anim->tab_anim_off_x[ti] : 0;
        Rect dtr = rect_make(tr.x + anim_dx, tr.y, tr.w, tr.h);

        b32 is_act = (ti == app->active_tab);
        b32 is_drag_src = (drag_vis && ti == tab_h_to_idx0(app->dragging_tab));

        Rect xr = rect_make(dtr.x + dtr.w - tab_x_w, dtr.y, tab_x_w, i32_max(1, dtr.h - 1));
        b32 show_close = (!is_pin && dtr.w >= tab_x_w * 2) ? 1 : 0;

        b32 thot = note_tab_begin(c, inp, ui->f.allow_input, tlabel, dtr);
        b32 xhot = show_close && ui->f.allow_input && ui_region_contains(xr, inp->mouse_x, inp->mouse_y);
        if (thot && !xhot && app->tab_drag_state == TAB_DRAG_IDLE && app->popover == POP_NONE) {
            if (is_miss) {
                Str mtip = str_fmt(&app->frame, "Missing file: %s (auto-reloads when restored)",
                                   nt->path[0] ? nt->path : base_t);
                chrome_set_tooltip(ui, ca, dtr, mtip, 1);
            } else if (nt->is_diff) {
                chrome_set_tooltip(ui, ca, dtr, tlabel, 1);
            } else {
                app->tab_hover_hit_frame = 1;
                app->tab_hover_rect = dtr;
                if (tab_h_to_idx0(app->tab_hover) != ti) {
                    app->tab_hover = tab_h_from_idx0(ti);
                    app->tab_hover_since_sec = ui->now_sec;
                }
            }
        }

        Rect vis_tr = rect_get_top(dtr, i32_max(1, dtr.h - 1));
        draw_rect_fill(c, vis_tr, is_drag_src ? th->input_bg : (is_act ? th->bar_bg : th->tab_bg));
        if (is_miss && !is_drag_src) {
            enum { NC_MISS_ACT_A = 44, NC_MISS_INACT_A = 28 };
            draw_rect_fill(c, vis_tr, rgba(warn_col.r, warn_col.g, warn_col.b,
                                           is_act ? (u8)NC_MISS_ACT_A : (u8)NC_MISS_INACT_A));
        }
        if (thot && !is_act && !is_drag_src) draw_rect_fill(c, vis_tr, th->hover_bg);
        draw_rect_fill(c, rect_get_right(dtr, 1), th->bar_border);
        if (is_act && !is_drag_src) {
            draw_rect_fill(c, rect_make(dtr.x, tabs_h - 1, i32_max(1, dtr.w - 1), 1), th->bar_bg);
            draw_rect_fill(c, rect_make(dtr.x, 0, i32_max(1, dtr.w - 1), NC_TAB_STRIPE_H),
                           is_miss ? warn_col : th->accent_bg);
        } else if (is_miss && !is_drag_src) {
            draw_rect_fill(c, rect_make(dtr.x, 0, i32_max(1, dtr.w - 1), NC_TAB_STRIPE_H), warn_col);
        }

        if (xhot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) close_tab_idx = ti;
        } else if (thot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_MIDDLE]) close_tab_idx = ti;
            else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                switch_tab_idx = ti;
                note_tab_drag_begin(app, ti, inp->mouse_x, inp->mouse_y, tr.x);
            }
        }
        if (ui_region_contains(dtr, inp->mouse_x, inp->mouse_y) && ui->f.allow_input &&
            inp->btn_pressed[OS_MBTN_RIGHT] && app->tab_drag_state == TAB_DRAG_IDLE) {
            note_app_open_context_menu(app, CTX_TAB, inp->mouse_x, inp->mouse_y, ti);
            ca->clicked_chrome_toggle = 1;
            *ui->f.needs_redraw = 1;
        }

        i32 tab_ty = dtr.y + (dtr.h - fm12.line_height) / 2;
        i32 content_r = dtr.x + dtr.w - (show_close ? (tab_x_w + gap_m) : gap_m);
        i32 text_x = dtr.x + gap_m;
        if (has_dot && text_x + dot_d <= content_r) {
            Color dcol = is_miss ? warn_col : (nt->is_diff ? th->accent_bg : dirty_dot_col);
            if (is_drag_src) dcol.a = NC_DRAG_DIM_A;
            else if (nt->is_diff && !is_act) dcol.a = NC_WIN_UNFOCUSED_A;
            canvas_push_clip(c, rect_make(text_x, dtr.y, i32_max(0, content_r - text_x), i32_max(1, dtr.h - 1)));
            draw_circle_aa(c, (f32)text_x + dot_r, (f32)dtr.y + (f32)(dtr.h - 1) * NC_HALF_F32,
                           dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
            canvas_pop_clip(c);
            text_x += dot_d + gap_m;
        }
        if (is_pin && text_x + gap_m <= content_r) {
            draw_rect_fill(c, rect_make(dtr.x + NC_PIN_MARK_W, dtr.y + dtr.h / 2 - NC_PIN_MARK_HALF,
                                        NC_PIN_MARK_W, NC_PIN_MARK_H), th->accent_bg);
            text_x += NC_PIN_MARK_W;
        }
        i32 clip_w = i32_max(0, content_r - text_x);
        if (clip_w > 0) {
            canvas_push_clip(c, rect_make(text_x, dtr.y, clip_w, dtr.h));
            Color title_col = is_miss ? warn_col : (is_act ? th->text : th->muted_text);
            if (is_drag_src) title_col.a = NC_DRAG_DIM_A;
            else if (is_miss && !is_act) title_col.a = NC_WIN_UNFOCUSED_A;
            draw_text(c, is_act ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, text_x, tab_ty, tlabel, title_col);
            canvas_pop_clip(c);
        }

        if (show_close) {
            Color x_col = xhot ? th->danger_fg : th->muted_text;
            if (is_drag_src) x_col.a = NC_DRAG_DIM_A;
            (void)note_tab_close_hit(c, inp, ui->f.allow_input, xr);
            Rect xvis = rect_make(xr.x, xr.y, i32_max(1, xr.w - 1), xr.h);
            if (xhot && !is_drag_src) draw_rect_fill(c, xvis, th->hover_bg);
            ui_draw_icon_centered(c, xvis, DRAW_ICON_CLOSE, x_col, UI_ICON_RATIO);
            note_tab_close_end(c);
        }
        note_tab_end(c);
    }
    canvas_pop_clip(c);
    if (!app->tab_hover_hit_frame) {
        app->tab_hover = tab_h_nil();
        app->tab_hover_since_sec = 0.0;
    }

    i32 ctrl_x = strip.x + strip.w;
    i32 plus_h = i32_max(NC_MIN_NEW_TAB_H, tabs_h - 1);
    Rect list_btn_r = rect_make(0, 0, 0, 0);
    if (has_overflow && v3_st) {
        enum { NC_TAB_SCROLL_STEP_MIN = 80 };
        i32 step = i32_max(NC_TAB_SCROLL_STEP_MIN, norm_min_w);
        Rect prev_r = rect_make(ctrl_x, 0, scroll_btn_w, plus_h);
        Rect next_r = rect_make(ctrl_x + scroll_btn_w, 0, scroll_btn_w, plus_h);
        list_btn_r = rect_make(ctrl_x + scroll_btn_w * 2, 0, scroll_btn_w, plus_h);
        UiBtnResult pres = ui_button(&ui->f, prev_r, STR("<"), f12, (v3_st->tab_scroll_x > 0), 0, 0, 1);
        UiBtnResult nres = ui_button(&ui->f, next_r, STR(">"), f12, (v3_st->tab_scroll_x < max_scroll_x), 0, 0, 1);
        UiBtnResult lres = ui_button(&ui->f, list_btn_r, STR("\xE2\x96\xBE"), f12, 1, v3_st->tab_list_open, 0, 1);
        if (pres.clicked) {
            v3_st->tab_scroll_x = i32_clamp(0, v3_st->tab_scroll_x - step, max_scroll_x);
            *ui->f.needs_redraw = 1;
        }
        if (nres.clicked) {
            v3_st->tab_scroll_x = i32_clamp(0, v3_st->tab_scroll_x + step, max_scroll_x);
            *ui->f.needs_redraw = 1;
        }
        if (lres.clicked) {
            v3_st->tab_list_open = !v3_st->tab_list_open;
            ca->clicked_chrome_toggle = 1;
            *ui->f.needs_redraw = 1;
        }
        ctrl_x += scroll_btn_w * NC_TAB_CTRL_CNT;
    }

    i32 plus_x = i32_min(ctrl_x, i32_max(0, win_ctrl_x0 - new_tab_w));
    Rect new_tab_r = rect_make(plus_x, 0, new_tab_w, plus_h);
    UiBtnResult plus_res = ui_button(&ui->f, new_tab_r, STR("+"), f14, 1, 0, 0, 1);
    if (plus_res.clicked) {
        note_app_new_scratch_tab(app, 1);
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
        *ui->f.needs_redraw = 1;
    }
    if (plus_res.hovered) chrome_set_tooltip(ui, ca, new_tab_r, note_cmd_fmt_tip(app, note_tr_c(app, "New Scratch Tab"), CMD_NEW_SCRATCH), 1);
    chrome_kbd_rclick(ui, new_tab_r, CMD_NEW_SCRATCH);

    if (custom_chrome) {
        draw_window_controls(ui, ca, win_ctrl_x0, tabs_h, win_btn_w, is_max || is_fs,
                             app->tab_drag_state != TAB_DRAG_ACTIVE);
    }

    note_tab_drag_update_and_draw(ui, ca, tabs_h, win_ctrl_x0, tab_labels);
    note_tab_drag_draw_incoming(ui, ca, tabs_h, win_ctrl_x0);

    if (custom_chrome) {
        i32 cap_x0 = new_tab_r.x + new_tab_r.w;
        i32 cap_w = i32_max(0, win_ctrl_x0 - cap_x0);
        if (app->popover == POP_NONE && app->tab_drag_state == TAB_DRAG_IDLE && cap_w > 0) os_window_set_caption_rect(cap_x0, 0, cap_w, tabs_h);
        else os_window_set_caption_rect(0, 0, 0, 0);
    }

    if (close_tab_idx >= 0) {
        note_app_close_tab(app, close_tab_idx, 0);
        if (app->popover != POP_NONE) ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    } else if (switch_tab_idx >= 0 && switch_tab_idx != app->active_tab) {
        if (note_app_switch_tab(app, switch_tab_idx, ui->now_sec)) *ui->f.needs_redraw = 1;
    }
    if (has_overflow && v3_st && v3_st->tab_list_open) {
        draw_tab_list_overlay(ui, ca, list_btn_r, f12, z);
    }
    note_surface_end(c);
}
