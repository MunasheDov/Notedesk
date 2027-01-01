#pragma once

/* app/note_tab_bar.h — Tab strip rendering, overflow & drag chrome (included by note_chrome.h). */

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
    i32 tab_area_max = i32_max(0, bar.w - new_tab_w), avail_tabs_w = i32_max(NC_MIN_TAB_W, bar.w - (drag_min_w + new_tab_w));
    i32 tab_slot_cap = i32_max(NC_MIN_TAB_W, avail_tabs_w / i32_max(1, app->tab_count));
    i32 per_tab_fit = (app->tab_count > 0) ? (tab_area_max / app->tab_count) : tab_area_max;
    if (per_tab_fit < tab_slot_cap) tab_slot_cap = i32_max(tab_x_w + gap_m, per_tab_fit);
    i32 tab_max_w = i32_min(ui_sc(z, NC_TAB_CAP_DP, NC_MIN_TAB_CAP), tab_slot_cap);
    i32 tab_min_w = i32_min(ui_sc(z, NC_TAB_MIN_W_DP, NC_MIN_TAB_W), tab_max_w);

    /* Fitts' law tab strip: flush at (0, 0), full bar height, zero dead gaps between tabs */
    Rect strip = bar;
    strip.w = i32_min(strip.w, tab_area_max);
    i32 close_tab_idx = IDX_NONE, switch_tab_idx = IDX_NONE;
    mem_zero(ca->tab_rects, sizeof(ca->tab_rects));
    Str tab_labels[NOTE_MAX_TABS];
    mem_zero(tab_labels, sizeof(tab_labels));

    b32 drag_vis = (app->tab_drag_state == TAB_DRAG_ACTIVE && app->tab_count >= 1 &&
                    tab_h_is_valid(app->dragging_tab) && tab_h_to_idx0(app->dragging_tab) < app->tab_count &&
                    inp->btn_down[OS_MBTN_LEFT]);

    f32 dot_r = f32_max(NC_DIRTY_DOT_R_MIN, NC_DIRTY_DOT_R_DP * z);
    i32 dot_d = i32_max(NC_DIRTY_DOT_MIN_D, (i32)(dot_r + dot_r + NC_HALF_F32));
    Color dirty_dot_col = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);
    Color warn_col = chrome_warn_amber(th);

    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const NoteTab *nt = &app->tabs[ti];
        const char *base_t = nt->display_title[0] ? nt->display_title : (nt->is_diff ? note_tr_c(app, "Diff") : note_tr_c(app, "Scratch"));
        b32 is_miss = (!nt->is_diff && nt->missing_file) ? 1 : 0;
        b32 is_dirty = (!nt->is_diff && !nt->is_scratch && nt->doc.dirty) ? 1 : 0;
        b32 has_dot = (is_dirty || nt->is_diff || is_miss) ? 1 : 0;
        Str tlabel = str_from_cstr(base_t);
        tab_labels[ti] = tlabel;

        i32 dot_lead = has_dot ? (dot_d + gap_m) : 0;
        i32 tw = i32_clamp(tab_min_w,
                           os_text_width(OS_FONT_BOLD, f12, tlabel) + dot_lead + tab_x_w + gap_m * NC_TAB_PAD_MULT,
                           tab_max_w);
        Rect tr = rect_cut_left(&strip, tw);
        if (tr.w <= 0) break;
        ca->tab_rects[ti] = tr;

        const NoteAppV3State *v3_anim = note_app_v3_get(app);
        i32 anim_dx = v3_anim ? (i32)v3_anim->tab_anim_off_x[ti] : 0;
        Rect dtr = rect_make(tr.x + anim_dx, tr.y, tr.w, tr.h);

        b32 is_act = (ti == app->active_tab);
        b32 is_drag_src = (drag_vis && ti == tab_h_to_idx0(app->dragging_tab));

        Rect xr = rect_make(dtr.x + dtr.w - tab_x_w, dtr.y, tab_x_w, i32_max(1, dtr.h - 1));
        b32 show_close = (dtr.w >= tab_x_w * 2);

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
    if (!app->tab_hover_hit_frame) {
        app->tab_hover = tab_h_nil();
        app->tab_hover_since_sec = 0.0;
    }

    i32 plus_x = i32_min(strip.x, i32_max(0, win_ctrl_x0 - new_tab_w));
    i32 plus_h = i32_max(NC_MIN_NEW_TAB_H, tabs_h - 1);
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
    note_surface_end(c);
}
