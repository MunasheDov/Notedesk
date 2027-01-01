#pragma once

/*
 * app/note_chrome.h — Draggable Tab Strip, Custom Window Chrome, Toolbar, Find/GoTo & Status Bar.
 * Included by app/note_views.c (Pure C11, zero libc, zero OS headers).
 */

#define NOTE_VIEW_DRV_IMPL
#include "app/note_view_drv.h"

extern void doc_begin_frame_budget(i32 max_pieces);
static i32  note_chrome_menus_min_w(f32 z, i32 f12);
static Rect note_chrome_menu_mid_rect(const NoteTab *tab, const ChromeAnchors *ca, Rect row, f32 z, i32 f12);
static void note_chrome_draw_nav_addr(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect mid, i32 f12);
static void note_chrome_draw_mode_pill(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect *row, i32 min_rem_w, i32 f12);

enum {
    NC_WIN_BTN_COUNT = 3, NC_WIN_CLOSE_HEX = 0xE81123u, NC_WIN_CLOSE_FG_HEX = 0xFFFFFFu,
    NC_WIN_UNFOCUSED_A = 145, NC_WIN_RESTORE_OFF = 2, NC_MIN_WIN_ICON = 8,
    NC_GAP_XS = 2, NC_GAP_S = 4, NC_GAP_M = 6, NC_GAP_L = 8,
    NC_MIN_TAB_W = 72, NC_MIN_TAB_CAP = 170, NC_MIN_TAB_XW = 16, NC_MIN_TAB_TOP_PAD = 2,
    NC_MIN_NEW_TAB_W = 24, NC_MIN_NEW_TAB_H = 18, NC_MIN_BTN_H = 18, NC_MIN_BTN_PAD = 10,
    NC_DRAG_THRESH = 6, NC_DRAG_SHADOW_A = 90, NC_DRAG_GHOST_A = 225, NC_DRAG_DIM_A = 100,
    NC_TAB_IND_W = 3, NC_TAB_IND_CAP_W = 7, NC_TAB_IND_CAP_H = 3, NC_TAB_STRIPE_H = 2,
    NC_FIND_BOX_MIN_W = 120, NC_GOTO_BOX_MIN_W = 100, NC_STAT_PILL_PAD = 10,
    NC_STAT_MIN_LEFT_W = 80, NC_FIND_ROW_GAP = 4, NC_TAB_PAD_MULT = 3,
    NC_BOX_W_DIV = 3, NC_DIRTY_DOT_MIN_D = 6, NC_BADGE_BG_A = 36, NC_FIND_HASH_REGEX = 4,
    NC_FRAME_LAZY_PCS = 4,
};

static const f32 NC_WIN_ICON_DP = 10.0f, NC_WIN_STROKE_BIAS = 0.25f, NC_WIN_CLOSE_THICK = 1.25f;
static const f32 NC_WIN_DRAG_MIN_DP = 36.0f, NC_TAB_CAP_DP = 210.0f, NC_TAB_MIN_W_DP = 88.0f;
static const f32 NC_TAB_XW_DP = 22.0f, NC_NEW_TAB_W_DP = 28.0f, NC_BTN_PAD_DP = 18.0f;
static const f32 NC_GROUP_SEP_DP = 7.0f, NC_FIND_BOX_DP = 230.0f, NC_GOTO_BOX_DP = 140.0f;
static const f32 NC_DIRTY_DOT_R_DP = 3.5f, NC_DIRTY_DOT_R_MIN = 3.0f, NC_HALF_F32 = 0.5f;

static inline void chrome_set_tooltip(NoteUi *ui, ChromeAnchors *ca, Rect r, Str tip, b32 below) { note_chrome_set_tooltip(ui, ca, r, tip, below); }

static inline void chrome_toggle_pop(NoteUi *ui, ChromeAnchors *ca, NotePopoverKind kind) {
    note_app_toggle_popover(ui->app, kind);
    ca->clicked_chrome_toggle = 1;
    *ui->f.needs_redraw = 1;
}
static void chrome_kbd_rclick(NoteUi *ui, Rect r, NoteCmdId cid) {
    if (cid == CMD_NONE || !ui->f.allow_input || !ui->f.inp->btn_pressed[OS_MBTN_RIGHT]) return;
    if (!ui_region_contains(r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) return;
    note_kbd_assign_open(ui->app, cid, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
    *ui->f.needs_redraw = 1;
}

static void draw_window_controls(NoteUi *ui, ChromeAnchors *ca, i32 x0, i32 bar_h, i32 btn_w, b32 is_restorable, b32 allow_input) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 icon_sz = ui_sc(z, NC_WIN_ICON_DP, NC_MIN_WIN_ICON);
    i32 stroke = i32_max(1, (i32)(z + NC_WIN_STROKE_BIAS));
    i32 draw_h = i32_max(1, bar_h - 1);
    b32 in_win = allow_input && inp->mouse_in_window;

    Color base_fg = th->text;
    if (!inp->focused) base_fg.a = NC_WIN_UNFOCUSED_A;

    static const char *const kWinBtnNames[NC_WIN_BTN_COUNT] = { "min", "max", "close" };
    Rect ctrl = rect_make(x0, 0, i32_max(btn_w * NC_WIN_BTN_COUNT, c->w - x0), bar_h);
    for (i32 bi = 0; bi < NC_WIN_BTN_COUNT; ++bi) {
        Rect hit_r = rect_cut_left(&ctrl, bi == NC_WIN_BTN_COUNT - 1 ? ctrl.w : btn_w);
        Rect vis_r = rect_get_top(hit_r, draw_h);
        b32 hot = note_win_btn_begin(c, inp, in_win, str_from_cstr(kWinBtnNames[bi]), hit_r);
        b32 is_close = (bi == NC_WIN_BTN_COUNT - 1);

        if (hot) {
            draw_rect_fill(c, vis_r, is_close ? rgb_hex(NC_WIN_CLOSE_HEX) : th->hover_bg);
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (bi == 0) os_window_minimize();
                else if (bi == 1) os_window_toggle_maximize();
                else {
                    note_app_request_quit(ui->app);
                    if (ui->app->popover != POP_NONE) ca->clicked_chrome_toggle = 1;
                }
                *ui->f.needs_redraw = 1;
            }
        }

        Color fg = (hot && is_close) ? rgb_hex(NC_WIN_CLOSE_FG_HEX) : base_fg;
        i32 cx = vis_r.x + vis_r.w / 2;
        i32 cy = vis_r.y + vis_r.h / 2;
        i32 half = icon_sz / 2;
        if (bi == 0) {
            draw_rect_fill(c, rect_make(cx - half, cy, icon_sz, stroke), fg);
        } else if (bi == 1) {
            if (is_restorable) {
                i32 off = ui_sc(z, (f32)NC_WIN_RESTORE_OFF, NC_WIN_RESTORE_OFF);
                i32 sq = i32_max(NC_MIN_WIN_ICON - NC_WIN_RESTORE_OFF, icon_sz - off);
                i32 fx = cx - half;
                i32 fy = cy - half + off;
                draw_rect_outline(c, rect_make(fx, fy, sq, sq), fg, stroke);
                draw_rect_fill(c, rect_make(fx + off, fy - off, sq, stroke), fg);
                draw_rect_fill(c, rect_make(fx + off + sq - stroke, fy - off, stroke, sq), fg);
                draw_rect_fill(c, rect_make(fx + off, fy - off, stroke, off), fg);
                draw_rect_fill(c, rect_make(fx + sq, fy + sq - off - stroke, off, stroke), fg);
            } else {
                draw_rect_outline(c, rect_make(cx - half, cy - half, icon_sz, icon_sz), fg, stroke);
            }
        } else {
            f32 x0_f = (f32)(cx - half) + NC_HALF_F32, y0_f = (f32)(cy - half) + NC_HALF_F32;
            f32 x1_f = (f32)(cx - half + icon_sz - 1) + NC_HALF_F32, y1_f = (f32)(cy - half + icon_sz - 1) + NC_HALF_F32;
            f32 lth = f32_max(NC_WIN_CLOSE_THICK, (f32)stroke);
            draw_line_aa(c, x0_f, y0_f, x1_f, y1_f, lth, fg);
            draw_line_aa(c, x1_f, y0_f, x0_f, y1_f, lth, fg);
        }
        note_win_btn_end(c);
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

    b32 drag_vis = (app->tab_drag_state == TAB_DRAG_ACTIVE && app->tab_count > 1 &&
                    app->dragging_tab_idx >= 0 && app->dragging_tab_idx < app->tab_count &&
                    inp->btn_down[OS_MBTN_LEFT]);

    f32 dot_r = f32_max(NC_DIRTY_DOT_R_MIN, NC_DIRTY_DOT_R_DP * z);
    i32 dot_d = i32_max(NC_DIRTY_DOT_MIN_D, (i32)(dot_r + dot_r + NC_HALF_F32));
    Color dirty_dot_col = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);

    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const NoteTab *nt = &app->tabs[ti];
        const char *base_t = nt->display_title[0] ? nt->display_title : (nt->is_diff ? note_tr_c(app, "Diff") : note_tr_c(app, "Scratch"));
        b32 is_dirty = (!nt->is_diff && !nt->is_scratch && nt->doc.dirty) ? 1 : 0;
        b32 has_dot = (is_dirty || nt->is_diff) ? 1 : 0;
        Str tlabel = str_from_cstr(base_t);
        tab_labels[ti] = tlabel;

        i32 dot_lead = has_dot ? (dot_d + gap_m) : 0;
        i32 tw = i32_clamp(tab_min_w,
                           os_text_width(OS_FONT_BOLD, f12, tlabel) + dot_lead + tab_x_w + gap_m * NC_TAB_PAD_MULT,
                           tab_max_w);
        Rect tr = rect_cut_left(&strip, tw);
        if (tr.w <= 0) break;
        ca->tab_rects[ti] = tr;

        b32 is_act = (ti == app->active_tab);
        b32 is_drag_src = (drag_vis && ti == app->dragging_tab_idx);

        Rect xr = rect_make(tr.x + tr.w - tab_x_w, tr.y, tab_x_w, i32_max(1, tr.h - 1));
        b32 show_close = (tr.w >= tab_x_w * 2);

        b32 thot = note_tab_begin(c, inp, ui->f.allow_input, tlabel, tr);
        b32 xhot = show_close && ui->f.allow_input && ui_region_contains(xr, inp->mouse_x, inp->mouse_y);
        if (thot && !xhot && app->tab_drag_state == TAB_DRAG_IDLE && app->popover == POP_NONE) {
            if (nt->is_diff) {
                chrome_set_tooltip(ui, ca, tr, tlabel, 1);
            } else {
                app->tab_hover_hit_frame = 1;
                app->tab_hover_rect = tr;
                if (app->tab_hover_idx != ti) {
                    app->tab_hover_idx = ti;
                    app->tab_hover_since_sec = ui->now_sec;
                }
            }
        }

        Rect vis_tr = rect_get_top(tr, i32_max(1, tr.h - 1));
        draw_rect_fill(c, vis_tr, is_drag_src ? th->input_bg : (is_act ? th->bar_bg : th->tab_bg));
        if (thot && !is_act && !is_drag_src) draw_rect_fill(c, vis_tr, th->hover_bg);
        draw_rect_fill(c, rect_get_right(tr, 1), th->bar_border);
        if (is_act && !is_drag_src) {
            draw_rect_fill(c, rect_make(tr.x, tabs_h - 1, i32_max(1, tr.w - 1), 1), th->bar_bg);
            draw_rect_fill(c, rect_make(tr.x, 0, i32_max(1, tr.w - 1), NC_TAB_STRIPE_H), th->accent_bg);
        }

        if (xhot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) close_tab_idx = ti;
        } else if (thot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_MIDDLE]) close_tab_idx = ti;
            else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                switch_tab_idx = ti;
                app->dragging_tab_idx = ti;
                app->drag_tab_start_x = inp->mouse_x;
                app->tab_drag_state = TAB_DRAG_PRESSED;
                app->drag_tab_target_idx = ti;
            }
        }
        if (ui_region_contains(tr, inp->mouse_x, inp->mouse_y) && ui->f.allow_input &&
            inp->btn_pressed[OS_MBTN_RIGHT]) {
            note_app_open_context_menu(app, CTX_TAB, inp->mouse_x, inp->mouse_y, ti);
            ca->clicked_chrome_toggle = 1;
            *ui->f.needs_redraw = 1;
        }

        i32 tab_ty = tr.y + (tr.h - fm12.line_height) / 2;
        i32 content_r = tr.x + tr.w - (show_close ? (tab_x_w + gap_m) : gap_m);
        i32 text_x = tr.x + gap_m;
        if (has_dot && text_x + dot_d <= content_r) {
            Color dcol = nt->is_diff ? th->accent_bg : dirty_dot_col;
            if (is_drag_src) dcol.a = NC_DRAG_DIM_A;
            else if (nt->is_diff && !is_act) dcol.a = NC_WIN_UNFOCUSED_A;
            canvas_push_clip(c, rect_make(text_x, tr.y, i32_max(0, content_r - text_x), i32_max(1, tr.h - 1)));
            draw_circle_aa(c, (f32)text_x + dot_r, (f32)tr.y + (f32)(tr.h - 1) * NC_HALF_F32,
                           dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
            canvas_pop_clip(c);
            text_x += dot_d + gap_m;
        }
        i32 clip_w = i32_max(0, content_r - text_x);
        if (clip_w > 0) {
            canvas_push_clip(c, rect_make(text_x, tr.y, clip_w, tr.h));
            Color title_col = is_act ? th->text : th->muted_text;
            if (is_drag_src) title_col.a = NC_DRAG_DIM_A;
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
        app->tab_hover_idx = IDX_NONE;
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

    if (app->tab_drag_state != TAB_DRAG_IDLE) {
        if (app->tab_count <= 1 || !inp->btn_down[OS_MBTN_LEFT]) {
            if (app->tab_count > 1 && app->tab_drag_state == TAB_DRAG_ACTIVE &&
                app->drag_tab_target_idx >= 0 && app->drag_tab_target_idx != app->dragging_tab_idx) {
                note_app_reorder_tab(app, app->dragging_tab_idx, app->drag_tab_target_idx);
                *ui->f.needs_redraw = 1;
            }
            app->tab_drag_state = TAB_DRAG_IDLE;
            app->dragging_tab_idx = IDX_NONE;
            app->drag_tab_target_idx = IDX_NONE;
        } else {
            if (i32_abs(inp->mouse_x - app->drag_tab_start_x) >= NC_DRAG_THRESH) app->tab_drag_state = TAB_DRAG_ACTIVE;
            if (app->tab_drag_state == TAB_DRAG_ACTIVE &&
                app->dragging_tab_idx >= 0 && app->dragging_tab_idx < app->tab_count) {
                i32 gap = app->tab_count;
                for (i32 ti = 0; ti < app->tab_count; ++ti) {
                    if (ca->tab_rects[ti].w <= 0 || inp->mouse_x < ca->tab_rects[ti].x + ca->tab_rects[ti].w / 2) {
                        gap = ti;
                        break;
                    }
                }
                i32 from = app->dragging_tab_idx;
                i32 target = (gap < from) ? gap : ((gap > from + 1) ? (gap - 1) : from);
                app->drag_tab_target_idx = target;

                Rect src_r = ca->tab_rects[from];
                if (src_r.w > 0 && src_r.h > 0) {
                    i32 max_gx = i32_max(0, win_ctrl_x0 - src_r.w);
                    i32 gx = i32_clamp(0, src_r.x + (inp->mouse_x - app->drag_tab_start_x), max_gx);
                    Rect gr = rect_make(gx, 0, src_r.w, src_r.h);
                    draw_rect_fill(c, rect_make(gr.x + 2, gr.y + 2, gr.w, gr.h), rgba(0, 0, 0, NC_DRAG_SHADOW_A));
                    Color gbg = th->bar_bg;
                    gbg.a = NC_DRAG_GHOST_A;
                    draw_rect_fill(c, gr, gbg);
                    draw_rect_outline(c, gr, th->accent_bg, 1);

                    i32 gty = gr.y + (gr.h - fm12.line_height) / 2;
                    i32 gtx = gr.x + gap_m;
                    canvas_push_clip(c, rect_pad_xy(gr, gap_m, 0));
                    if (app->tabs[from].is_diff || (!app->tabs[from].is_scratch && app->tabs[from].doc.dirty)) {
                        draw_circle_aa(c, (f32)gtx + dot_r, (f32)gr.y + (f32)gr.h * NC_HALF_F32,
                                       dot_r, app->tabs[from].is_diff ? th->accent_bg : dirty_dot_col, rgba(0, 0, 0, 0), 0.0f);
                        gtx += dot_d + gap_m;
                    }
                    draw_text(c, OS_FONT_BOLD, f12, gtx, gty, tab_labels[from], th->text);
                    canvas_pop_clip(c);
                }

                if (target != from && (gap <= 0 || (gap <= app->tab_count && ca->tab_rects[gap - 1].w > 0))) {
                    i32 ind_x = 0;
                    if (gap <= 0) ind_x = 0;
                    else if (gap >= app->tab_count || ca->tab_rects[gap].w <= 0) {
                        Rect lr = ca->tab_rects[gap - 1];
                        ind_x = lr.x + lr.w - NC_TAB_IND_W / 2;
                    } else ind_x = ca->tab_rects[gap].x - NC_TAB_IND_W / 2;
                    draw_rect_fill(c, rect_make(ind_x, 0, NC_TAB_IND_W, tabs_h), th->accent_bg);
                    draw_rect_fill(c, rect_make(i32_max(0, ind_x - (NC_TAB_IND_CAP_W - NC_TAB_IND_W) / 2),
                                                0, NC_TAB_IND_CAP_W, NC_TAB_IND_CAP_H), th->accent_bg);
                }
                *ui->f.cursor = OS_CURSOR_HAND;
                *ui->f.needs_redraw = 1;
            }
        }
    }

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
        NoteTab *prev_t = note_app_active_tab(app);
        if (prev_t && !prev_t->is_diff && prev_t->is_scratch && prev_t->doc.dirty &&
            (prev_t->doc.total_bytes > 0 || prev_t->scratch_has_file)) {
            note_app_flush_scratches_and_undo(app, ui->now_sec, 1);
        }
        app->active_tab = switch_tab_idx;
        if (app->tabs[switch_tab_idx].is_diff) {
            app->find_open = 0;
            app->replace_open = 0;
            app->goto_open = 0;
        } else note_app_apply_file_prefs(app, &app->tabs[switch_tab_idx]);
        app->fast_paint.valid = 0;
        note_app_sync_window_title(app);
        *ui->f.needs_redraw = 1;
    }
    note_surface_end(c);
}

static i32 chrome_btn_w(f32 z, i32 fpx, Str lbl) { return os_text_width(OS_FONT_BOLD, fpx, lbl) + ui_sc(z, NC_BTN_PAD_DP, NC_MIN_BTN_PAD); }
static void chrome_draw_group_sep(SwCanvas *c, const ThemePalette *th, Rect sep_r) {
    i32 pad = i32_max(NC_GAP_S, sep_r.h / NC_GAP_S);
    draw_rect_fill(c, rect_make(sep_r.x + sep_r.w / 2, sep_r.y + pad, 1, i32_max(2, sep_r.h - pad * 2)), th->bar_border);
}

static UiBtnResult chrome_toolbar_btn(NoteUi *ui, Rect r, Str lbl, i32 fpx, b32 enabled, b32 active) {
    UiBtnResult res = ui_button(&ui->f, r, lbl, fpx, enabled, active, 0, 1);
    if (active && r.w > 2) draw_rect_fill(ui->f.c, rect_get_bottom(r, NC_TAB_STRIPE_H), ui->th->accent_bg);
    return res;
}

static b32 chrome_tool_slot(NoteUi *ui, ChromeAnchors *ca, Rect *row, b32 right, i32 f12,
                            Str lbl, Str tip, b32 enabled, b32 active, Rect *out_r, NoteCmdId cid) {
    i32 w = chrome_btn_w(ui->f.scale, f12, lbl);
    if (out_r) *out_r = rect_make(0, 0, 0, 0);
    if (row->w < w) return 0;
    Rect r = right ? rect_cut_right(row, w) : rect_cut_left(row, w);
    if (out_r) *out_r = r;
    UiBtnResult res = chrome_toolbar_btn(ui, r, lbl, f12, enabled, active);
    if (res.hovered) chrome_set_tooltip(ui, ca, r, tip, 1);
    chrome_kbd_rclick(ui, r, cid);
    return res.clicked;
}
static void draw_tool_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    Rect bar = rect_make(0, ca->tabs_h, c->w, ca->tool_h);
    ca->toolbar_rect = bar;
    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("tool_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);
    /* Fitts' law toolbar: full height (0 vertical inset), flush outer edges, contiguous groups */
    Rect row = rect_make(bar.x, bar.y, bar.w, i32_max(NC_MIN_BTN_H, bar.h - 1));
    i32 sep_w = ui_sc(z, NC_GROUP_SEP_DP, NC_GAP_S + 1);
    i32 gear_w = i32_max(row.h + ui_sc(z, (f32)NC_GAP_M, NC_GAP_S), row.h);
    Rect z_r = rect_make(0, 0, 0, 0);
    ca->menu_file_btn = ca->menu_edit_btn = ca->menu_view_btn = z_r;
    ca->menu_help_btn = ca->tools_btn = ca->recent_btn = z_r;
    i32 expanded_min_w = note_menu_expanded_toolbar_min_w(app, z, f12, gear_w, sep_w, tab);
    app->toolbar_auto_folded = (!app->classic_menus && row.w < expanded_min_w) ? 1 : 0;
    b32 use_menus = (app->classic_menus || app->toolbar_auto_folded) ? 1 : 0;
    /* Right controls first (cut right so left buttons never collide) */
    ca->settings_btn = rect_cut_right(&row, gear_w);
    b32 set_open = (app->popover == POP_SETTINGS);
    UiBtnResult set_r = ui_icon_button(&ui->f, ca->settings_btn, DRAW_ICON_GEAR, 1, set_open, 0, 1);
    if (set_open) draw_rect_fill(c, rect_get_bottom(ca->settings_btn, NC_TAB_STRIPE_H), th->accent_bg);
    if (set_r.clicked) chrome_toggle_pop(ui, ca, POP_SETTINGS);
    if (set_r.hovered) chrome_set_tooltip(ui, ca, ca->settings_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Open Settings"), CMD_OPEN_SETTINGS), 1);
    chrome_kbd_rclick(ui, ca->settings_btn, CMD_OPEN_SETTINGS);
    if (use_menus) {
        note_chrome_draw_mode_pill(ui, tab, ca, &row, note_chrome_menus_min_w(z, f12), f12);
        note_menu_draw_bar(ui, tab, ca, row, f12);
        note_chrome_draw_nav_addr(ui, tab, ca, note_chrome_menu_mid_rect(tab, ca, row, z, f12), f12);
        note_surface_end(c);
        return;
    }
    note_chrome_draw_mode_pill(ui, tab, ca, &row, 0, f12);
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr_ctx(app, STR("menu"), STR("Help")), note_tr(app, STR("Help, Keybindings, Changelog & Updates (Alt+H)")), 1, app->popover == POP_MENU_HELP, &ca->menu_help_btn, CMD_OPEN_HELP)) chrome_toggle_pop(ui, ca, POP_MENU_HELP);
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr_ctx(app, STR("menu"), STR("Tools")), note_tr(app, STR("Tools & Utilities (Alt+T)")), 1, app->popover == POP_TOOLS, &ca->tools_btn, CMD_OPEN_TOOLS)) chrome_toggle_pop(ui, ca, POP_TOOLS);
    b32 has_text = (tab && !tab->is_diff) ? 1 : 0;
    Str sp_lbl = note_tr(app, STR("Space"));
    if (row.w >= chrome_btn_w(z, f12, sp_lbl) + sep_w) {
        chrome_draw_group_sep(c, th, rect_cut_right(&row, sep_w));
        if (chrome_tool_slot(ui, ca, &row, 1, f12, sp_lbl, note_tr(app, STR("Toggle Whitespace")), 1, app->show_whitespace, 0, CMD_TOGGLE_WHITESPACE)) {
            app->show_whitespace = !app->show_whitespace;
            if (has_text && tab->path[0]) note_app_save_file_pref(app, tab, FPREF_WHITESPACE);
            note_app_mark_config_dirty(app, 0, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, STR("Wrap")), note_cmd_fmt_tip(app, note_tr_c(app, "Toggle Word Wrap"), CMD_TOGGLE_WORD_WRAP), 1, app->word_wrap, 0, CMD_TOGGLE_WORD_WRAP)) {
        app->word_wrap = !app->word_wrap;
        if (has_text) {
            tab->top_subrow = 0;
            tab->scroll_px_off = 0.0f;
            tab->scroll_rem_px = 0.0f;
            tab->scroll_vel_px = 0.0f;
            tab->scroll_x = 0;
            if (tab->path[0]) note_app_save_file_pref(app, tab, FPREF_WRAP);
        }
        note_app_mark_config_dirty(app, 0, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, STR("Lines")), note_tr(app, STR("Toggle Line Numbers")), 1, app->show_line_numbers, 0, CMD_TOGGLE_LINE_NUMBERS)) {
        app->show_line_numbers = !app->show_line_numbers;
        if (has_text && tab->path[0]) note_app_save_file_pref(app, tab, FPREF_LINE_NUMS);
        note_app_mark_config_dirty(app, 0, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (has_text && syn_lang_has_wysiwyg(tab->lang)) {
        b32 is_tbl = syn_lang_is_table(tab->lang), is_html = (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML) ? 1 : 0;
        b32 can_wy = !tab->doc.is_binary, wy_on = is_html ? (tab->view_id == VIEW_HTML_WYSIWYG) : tab->md_wysiwyg;
        Str wy_tip = can_wy ? note_cmd_fmt_tip(app, note_tr_c(app, is_tbl ? "Toggle Table Grid" : (is_html ? "Toggle HTML WYSIWYG" : "Toggle Markdown WYSIWYG")), CMD_TOGGLE_MD_WYSIWYG)
                            : note_tr(app, STR("Table view unavailable for binary file"));
        if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, is_tbl ? STR("Table") : STR("WYSIWYG")),
                             wy_tip, can_wy, can_wy && wy_on, 0, CMD_TOGGLE_MD_WYSIWYG) && can_wy) {
            note_app_toggle_md_wysiwyg(app);
            note_tab_sync_view_id(tab);
            *ui->f.needs_redraw = 1;
        }
        if (is_tbl && can_wy && tab->md_wysiwyg &&
            chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, STR("Header")), note_tr(app, STR("Toggle Sticky Header Row")), 1, tab->table ? tab->table->has_header : 1, 0, CMD_TABLE_TOGGLE_HEADER)) {
            (void)note_table_exec_cmd(app, CMD_TABLE_TOGGLE_HEADER, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }
    /* Left file group (flush to left edge, zero dead gap within group) */
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("New")), note_cmd_fmt_tip(app, note_tr_c(app, "New Scratch"), CMD_NEW_SCRATCH), 1, 0, 0, CMD_NEW_SCRATCH)) {
        note_app_new_scratch_tab(app, 1);
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
        *ui->f.needs_redraw = 1;
    }
    Str open_lbl = note_tr(app, STR("Open"));
    i32 open_w = chrome_btn_w(z, f12, open_lbl);
    if (row.w >= open_w) {
        Rect r = rect_cut_left(&row, open_w);
        UiBtnResult open_r = chrome_toolbar_btn(ui, r, open_lbl, f12, 1, 0);
        if (open_r.clicked) {
            (void)note_app_open_dialog_ex(app, 1);
            *ui->f.needs_redraw = 1;
        } else if (open_r.hovered && ui->f.allow_input && inp->btn_pressed[OS_MBTN_MIDDLE]) {
            (void)note_app_open_dialog_ex(app, 0);
            *ui->f.needs_redraw = 1;
        }
        chrome_kbd_rclick(ui, r, CMD_OPEN_FILE);
        if (open_r.hovered) {
            chrome_set_tooltip(ui, ca, r, note_cmd_fmt_tip(app, note_tr_c(app, "Open File\xE2\x80\xA6"), CMD_OPEN_FILE), 1);
        }
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Save")), note_cmd_fmt_tip(app, note_tr_c(app, "Save"), CMD_SAVE), has_text, 0, 0, CMD_SAVE) && has_text) {
        (void)note_app_save_tab(app, app->active_tab, 0);
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Save As")), note_cmd_fmt_tip(app, note_tr_c(app, "Save As"), CMD_SAVE_AS), has_text, 0, 0, CMD_SAVE_AS) && has_text) {
        (void)note_app_save_tab(app, app->active_tab, 1);
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Recent")), note_tr(app, STR("Recent Files & Scratches")),
                         1, app->popover == POP_RECENT, &ca->recent_btn, CMD_OPEN_RECENT)) {
        chrome_toggle_pop(ui, ca, POP_RECENT);
    }
    /* Semantic group break between File and Edit controls */
    b32 can_undo = has_text && note_doc_can_undo(&tab->doc);
    b32 can_redo = has_text && note_doc_can_redo(&tab->doc);
    Str undo_lbl = note_tr(app, STR("Undo"));
    if (row.w >= chrome_btn_w(z, f12, undo_lbl) + sep_w) {
        chrome_draw_group_sep(c, th, rect_cut_left(&row, sep_w));
        if (chrome_tool_slot(ui, ca, &row, 0, f12, undo_lbl, note_cmd_fmt_tip(app, note_tr_c(app, "Undo"), CMD_UNDO), can_undo, 0, 0, CMD_UNDO) &&
            has_text && note_doc_undo(&tab->doc)) {
            note_app_ensure_cursor_visible(app, tab);
            note_app_refresh_tab_meta(app, tab);
            *ui->f.needs_redraw = 1;
        }
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Redo")), note_cmd_fmt_tip(app, note_tr_c(app, "Redo"), CMD_REDO), can_redo, 0, 0, CMD_REDO) &&
        has_text && note_doc_redo(&tab->doc)) {
        note_app_ensure_cursor_visible(app, tab);
        note_app_refresh_tab_meta(app, tab);
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Find")),
                         note_cmd_fmt_tip2(app, note_tr_c(app, "Find & Replace"), CMD_FIND, CMD_FIND_REPLACE), has_text, app->find_open, 0, CMD_FIND) && has_text) {
        if (app->find_open) {
            app->find_open = 0;
            app->replace_open = 0;
            app->focus = FOCUS_EDITOR;
        } else {
            note_app_open_find(app, 0);
        }
        *ui->f.needs_redraw = 1;
    }
    note_chrome_draw_nav_addr(ui, tab, ca, row, f12);
    note_surface_end(c);
}

static void chrome_find_reset_cache(NoteApp *app) {
    app->find_query_hash = 0;
    app->find_count_gen = 0;
    app->find_count_tab_uid = 0;
    app->find_count_capped = 0;
    app->find_regex_err = 0;
    app->find_wrap_locked = 0;
    app->find_wrap_lock_dir = 0;
}
static void chrome_find_step_ex(NoteApp *app, NoteTab *tab, b32 backward, b32 is_repeat) {
    if (!app || !tab || tab->is_diff || app->find_box.len <= 0) return;
    Str q = textbox_str(&app->find_box);
    i64 sel_lo = tab->doc.cursor, sel_hi = tab->doc.cursor;
    (void)doc_sel_range(&tab->doc, &sel_lo, &sel_hi);
    i64 start_from = backward ? sel_lo : sel_hi, lo = 0, hi = 0;
    b32 bad = 0;
    b32 found = app->find_regex
        ? doc_find_next_regex(&tab->doc, q, start_from, app->find_case_sensitive, backward, &lo, &hi, &bad)
        : doc_find_next_ex(&tab->doc, q, start_from, app->find_case_sensitive, app->find_whole_word, backward, &lo, &hi);
    app->find_regex_err = app->find_regex ? bad : 0;
    if (!found) {
        app->find_wrap_locked = 0;
        app->find_wrap_lock_dir = 0;
        note_app_set_status(app, note_tr_c(app, bad ? "Invalid regular expression" : "No matches found"));
        return;
    }
    b32 wrapped = backward ? (lo >= start_from) : (lo < start_from);
    if (is_repeat && wrapped) {
        app->find_wrap_locked = 1;
        app->find_wrap_lock_dir = backward ? -1 : 1;
        note_app_set_status(app, note_tr_c(app, backward ? "Start of file \xE2\x80\x94 press again to wrap"
                                                         : "End of file \xE2\x80\x94 press again to wrap"));
        return;
    }
    app->find_wrap_locked = 0;
    app->find_wrap_lock_dir = 0;
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = (hi != lo) ? 1 : 0;
    note_app_center_cursor(app, tab);
}
static void chrome_find_step(NoteApp *app, NoteTab *tab, b32 backward) { chrome_find_step_ex(app, tab, backward, 0); }
static void chrome_goto_submit(NoteApp *app, NoteTab *tab) {
    if (!tab) return;
    Str s = str_trim(textbox_str(&app->goto_box));
    if (s.len <= 0) return;
    Cut parts = str_cut(s, ':');
    i64 line_no = 1, col_no = 1;
    if (!str_parse_i64(str_trim(parts.head), &line_no)) return;
    if (parts.ok) (void)str_parse_i64(str_trim(parts.tail), &col_no);
    i64 tot = doc_total_lines(&tab->doc), ls = 0, le = 0;
    line_no = i64_clamp(1, line_no, i64_max(1, tot));
    doc_line_bounds(&tab->doc, line_no - 1, &ls, &le, 0);
    i64 off = ls;
    for (i64 c_i = 1; c_i < col_no && off < le; ++c_i) off = doc_step_right(&tab->doc, off);
    doc_move_cursor(&tab->doc, off, 0);
    note_app_center_cursor(app, tab);
    app->goto_open = 0;
    app->focus = FOCUS_EDITOR;
}
static void chrome_draw_clearable_box(NoteUi *ui, ChromeAnchors *ca, Rect slot, TextBox *tb,
                                      Str placeholder, NoteFocusKind focus_kind) {
    NoteApp *app = ui->app;
    Rect clr_r = (tb->len > 0 && slot.w > slot.h * 2) ? rect_cut_right(&slot, slot.h) : rect_make(0, 0, 0, 0);
    if (ui_textbox(&ui->f, slot, tb, placeholder, app->focus == focus_kind)) {
        ca->textbox_clicked = 1;
        app->focus = focus_kind;
        *ui->f.needs_redraw = 1;
    }
    if (clr_r.w > 0) {
        UiBtnResult cr = ui_icon_button(&ui->f, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
        if (cr.clicked) {
            textbox_clear(tb);
            chrome_find_reset_cache(app);
            app->focus = focus_kind;
            ca->textbox_clicked = 1;
            *ui->f.needs_redraw = 1;
        }
        if (cr.hovered) chrome_set_tooltip(ui, ca, clr_r, note_tr(app, STR("Clear")), 1);
    }
}
static void chrome_find_toggle(NoteUi *ui, ChromeAnchors *ca, Rect *row, i32 gap_s,
                               i32 f12, Str lbl, Str tip, b32 *flag) {
    Rect r = rect_cut_left(row, chrome_btn_w(ui->f.scale, f12, lbl));
    UiBtnResult res = ui_button(&ui->f, r, lbl, f12, 1, *flag, 1, 0);
    if (res.clicked) {
        *flag = !*flag;
        chrome_find_reset_cache(ui->app);
        *ui->f.needs_redraw = 1;
    }
    if (res.hovered) chrome_set_tooltip(ui, ca, r, tip, 1);
    (void)rect_cut_left(row, gap_s);
}
static void draw_find_goto_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    if (!app->find_open && !app->goto_open) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 gap_s = ui_sc(z, (f32)NC_GAP_S, NC_GAP_XS), gap_m = ui_sc(z, (f32)NC_GAP_M, NC_GAP_S);
    i32 pad_y = gap_s, row_h = ui_sc(z, app->tw.find_bar_h, NC_MIN_BTN_H + NC_GAP_M);

    Rect bar = rect_make(0, ca->tabs_h + ca->tool_h, c->w, ca->find_h);
    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("find_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);

    if (app->goto_open) {
        Rect row = rect_pad_xy(bar, gap_m, pad_y);
        Str lbl = note_tr(app, STR("Go to line:")), go_l = note_tr(app, STR("Go"));
        Rect lr = rect_cut_left(&row, os_text_width(OS_FONT_BOLD, f12, lbl));
        draw_text(c, OS_FONT_BOLD, f12, lr.x, lr.y + (lr.h - fm12.line_height) / 2, lbl, th->text);
        (void)rect_cut_left(&row, gap_m);
        i32 bw = i32_min(ui_sc(z, NC_GOTO_BOX_DP, NC_GOTO_BOX_MIN_W), i32_max(NC_GOTO_BOX_MIN_W, row.w / NC_BOX_W_DIV));
        if (ui_textbox(&ui->f, rect_cut_left(&row, bw), &app->goto_box, note_tr(app, STR("line or line:col")), app->focus == FOCUS_GOTO)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_GOTO;
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&row, gap_s);
        if (ui_button(&ui->f, rect_cut_left(&row, chrome_btn_w(z, f12, go_l)), go_l, f12, 1, 1, 1, 0).clicked) {
            chrome_goto_submit(app, tab);
            *ui->f.needs_redraw = 1;
        }
        if (ui_icon_button(&ui->f, rect_cut_right(&row, row.h), DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
            app->goto_open = 0;
            app->focus = FOCUS_EDITOR;
            *ui->f.needs_redraw = 1;
        }
        note_surface_end(c);
        return;
    }

    b32 draw_replace = app->replace_open;
    Rect r1 = rect_pad_xy(rect_get_top(bar, row_h), gap_m, pad_y);
    i32 box_w = i32_min(ui_sc(z, NC_FIND_BOX_DP, NC_FIND_BOX_MIN_W), i32_max(NC_FIND_BOX_MIN_W, r1.w / NC_BOX_W_DIV));
    chrome_draw_clearable_box(ui, ca, rect_cut_left(&r1, box_w), &app->find_box, note_tr(app, STR("Find\xE2\x80\xA6")), FOCUS_FIND);
    (void)rect_cut_left(&r1, gap_s);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR("Aa"), note_tr(app, STR("Match Case")), &app->find_case_sensitive);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR("W"), note_tr(app, STR("Match Whole Word")), &app->find_whole_word);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR(".*"), note_tr(app, STR("Regular Expression")), &app->find_regex);
    Str prev_l = note_tr(app, STR("Prev")), next_l = note_tr(app, STR("Next")), rep_l = note_tr(app, STR("Replace"));
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, prev_l)), prev_l, f12, app->find_box.len > 0, 0, 0, 0).clicked) {
        chrome_find_step(app, tab, 1);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&r1, gap_s);
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, next_l)), next_l, f12, app->find_box.len > 0, 0, 0, 0).clicked) {
        chrome_find_step(app, tab, 0);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&r1, gap_s);
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, rep_l)), rep_l, f12, 1, app->replace_open, 1, 0).clicked) {
        app->replace_open = !app->replace_open;
        if (app->replace_open) app->focus = FOCUS_REPLACE;
        *ui->f.needs_redraw = 1;
    }
    if (ui_icon_button(&ui->f, rect_cut_right(&r1, r1.h), DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        app->find_open = 0;
        app->replace_open = 0;
        app->find_wrap_locked = 0;
        app->find_wrap_lock_dir = 0;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    }

    /* Match counter, Async Searching… or Bad regex badge */
    note_v3_draw_find_match_badge(ui, tab, &r1, f12, fm12.line_height, gap_m);

    /* Row 2: Replace controls */
    if (draw_replace) {
        Rect r2 = rect_pad_xy(rect_make(bar.x, bar.y + row_h, bar.w, row_h), gap_m, pad_y);
        Rect rbox_r = rect_cut_left(&r2, box_w);
        chrome_draw_clearable_box(ui, ca, rbox_r, &app->replace_box, note_tr(app, STR("Replace with\xE2\x80\xA6")), FOCUS_REPLACE);
        (void)rect_cut_left(&r2, gap_s);

        Str fq = textbox_str(&app->find_box), rq = textbox_str(&app->replace_box);
        Rect one_r = rect_cut_left(&r2, chrome_btn_w(z, f12, rep_l));
        if (ui_button(&ui->f, one_r, rep_l, f12, tab && app->find_box.len > 0, 0, 0, 0).clicked && tab) {
            b32 bad = 0;
            b32 ok = app->find_regex
                ? doc_replace_current_regex(&tab->doc, fq, rq, app->find_case_sensitive, ui->now_sec, &bad)
                : doc_replace_current_ex(&tab->doc, fq, rq, app->find_case_sensitive, app->find_whole_word, ui->now_sec);
            app->find_regex_err = app->find_regex ? bad : 0;
            if (ok) {
                chrome_find_step(app, tab, 0);
                note_app_refresh_tab_meta(app, tab);
            } else if (bad) {
                note_app_set_status(app, note_tr_c(app, "Invalid regular expression"));
            }
            if (ok || bad) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&r2, gap_s);

        Str rep_all_l = note_tr(app, STR("Replace All"));
        Rect all_r = rect_cut_left(&r2, chrome_btn_w(z, f12, rep_all_l));
        if (ui_button(&ui->f, all_r, rep_all_l, f12, tab && app->find_box.len > 0, 0, 0, 0).clicked && tab) {
            b32 bad = 0;
            i32 n = app->find_regex
                ? doc_replace_all_regex(&tab->doc, fq, rq, app->find_case_sensitive, ui->now_sec, &bad)
                : doc_replace_all_ex(&tab->doc, fq, rq, app->find_case_sensitive, app->find_whole_word, ui->now_sec);
            app->find_regex_err = app->find_regex ? bad : 0;
            if (bad) note_app_set_status(app, note_tr_c(app, "Invalid regular expression"));
            else {
                Str rs = note_tr_plural(app, I18N_KEY_FIND_REPLACED_ONE, I18N_KEY_FIND_REPLACED_FEW, I18N_KEY_FIND_REPLACED_MANY, n);
                note_app_set_status_fmt(app, "%.*s", (i32)rs.len, rs.cdata);
            }
            note_app_refresh_tab_meta(app, tab);
            *ui->f.needs_redraw = 1;
        }
    }

    note_surface_end(c);
}
static void chrome_status_pop_pill(NoteUi *ui, ChromeAnchors *ca, Rect *row, i32 gap_s, i32 f11,
                                   Str lbl, NotePopoverKind kind, Str tip, b32 emph, Rect *out_btn) {
    NoteApp *app = ui->app;
    i32 pw = os_text_width(OS_FONT_BOLD, f11, lbl) + NC_STAT_PILL_PAD;
    if (row->w > pw + NC_STAT_MIN_LEFT_W) {
        (void)rect_cut_right(row, gap_s);
        *out_btn = rect_cut_right(row, pw);
        b32 act = (app->popover == kind || emph) ? 1 : 0;
        UiBtnResult res = ui_button(&ui->f, *out_btn, lbl, f11, 1, act, 0, 1);
        if (emph && out_btn->w > 2) draw_rect_fill(ui->f.c, rect_get_bottom(*out_btn, 1), ui->th->accent_bg);
        if (res.clicked) chrome_toggle_pop(ui, ca, kind);
        if (res.hovered) chrome_set_tooltip(ui, ca, *out_btn, tip, 0);
    } else {
        *out_btn = rect_make(0, 0, 0, 0);
    }
}

static void chrome_draw_status_pill(SwCanvas *c, Rect *row, i32 gap_s, i32 f11, i32 lh11, Str lbl, Color col) {
    i32 pw = os_text_width(OS_FONT_BOLD, f11, lbl) + NC_STAT_PILL_PAD;
    if (row->w <= pw + NC_STAT_MIN_LEFT_W) return;
    (void)rect_cut_right(row, gap_s);
    Rect pr = rect_cut_right(row, pw);
    draw_rect_fill(c, pr, rgba(col.r, col.g, col.b, NC_BADGE_BG_A));
    draw_rect_outline(c, pr, col, 1);
    draw_text(c, OS_FONT_BOLD, f11, pr.x + NC_STAT_PILL_PAD / 2, pr.y + (pr.h - lh11) / 2, lbl, col);
}
static void chrome_draw_overlay_controls(NoteUi *ui, ChromeAnchors *ca, Rect *row,
                                         i32 gap_s, i32 f11, i32 lh11) {
    NoteApp *app = ui->app;
    ca->overlay_prev_btn = ca->overlay_next_btn = ca->overlay_clear_btn = rect_make(0, 0, 0, 0);
    if (app->overlay_count <= 0) return;

    i32 cur_n = (app->overlay_cur >= 0 && app->overlay_cur < app->overlay_count) ? (app->overlay_cur + 1) : 0;
    Str lbl = note_tr_fmt2(app, I18N_KEY_STATUS_HINTS, str_fmt(&app->frame, "%d", cur_n), str_fmt(&app->frame, "%d", app->overlay_count));
    i32 nav_w = os_text_width(OS_FONT_BOLD, f11, STR(">")) + NC_STAT_PILL_PAD;
    i32 clr_w = i32_max(row->h, nav_w), lbl_w = os_text_width(OS_FONT_BOLD, f11, lbl) + gap_s;
    if (row->w <= lbl_w + nav_w * 2 + clr_w + gap_s + NC_STAT_MIN_LEFT_W) return;

    (void)rect_cut_right(row, gap_s);
    ca->overlay_clear_btn = rect_cut_right(row, clr_w);
    ca->overlay_next_btn = rect_cut_right(row, nav_w);
    ca->overlay_prev_btn = rect_cut_right(row, nav_w);
    Rect lr = rect_cut_right(row, lbl_w);

    draw_text(ui->f.c, OS_FONT_BOLD, f11, lr.x, lr.y + (lr.h - lh11) / 2, lbl, ui->th->text);
    UiBtnResult pr = ui_button(&ui->f, ca->overlay_prev_btn, STR("<"), f11, 1, 0, 0, 1);
    if (pr.clicked) {
        (void)note_overlays_step(app, -1);
        *ui->f.needs_redraw = 1;
    }
    if (pr.hovered) chrome_set_tooltip(ui, ca, ca->overlay_prev_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Previous hint"), CMD_OVERLAY_PREV), 0);

    UiBtnResult nr = ui_button(&ui->f, ca->overlay_next_btn, STR(">"), f11, 1, 0, 0, 1);
    if (nr.clicked) {
        (void)note_overlays_step(app, 1);
        *ui->f.needs_redraw = 1;
    }
    if (nr.hovered) chrome_set_tooltip(ui, ca, ca->overlay_next_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Next hint"), CMD_OVERLAY_NEXT), 0);

    UiBtnResult cr = ui_icon_button(&ui->f, ca->overlay_clear_btn, DRAW_ICON_CLOSE, 1, 0, 0, 1);
    if (cr.clicked) {
        note_overlays_clear(app);
        *ui->f.needs_redraw = 1;
    }
    if (cr.hovered) chrome_set_tooltip(ui, ca, ca->overlay_clear_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Clear hints"), CMD_OVERLAY_CLEAR), 0);
}

static Str chrome_cached_word_count_lbl(NoteApp *app, const NoteTab *tab) {
    Arena *a = &app->frame;
    static u64 s_wc_uid = 0, s_wc_gen = 0;
    static i64 s_wc_bytes = -1, s_wc_words = 0;
    static b32 s_wc_approx = 0;
    if (!tab || tab->is_diff || tab->doc.is_binary) return STR_EMPTY;
    if (s_wc_uid != tab->tab_uid || s_wc_gen != tab->doc.edit_gen || s_wc_bytes != tab->doc.total_bytes) {
        note_count_utf8_words_chars(&tab->doc, 0, tab->doc.total_bytes, 0, &s_wc_words, &s_wc_approx);
        s_wc_uid = tab->tab_uid;
        s_wc_gen = tab->doc.edit_gen;
        s_wc_bytes = tab->doc.total_bytes;
    }
    if (s_wc_approx) {
        Str sz = note_fmt_bytes_compact(a, tab->doc.total_bytes);
        return str_fmt(a, "~%.*s", (i32)sz.len, sz.cdata);
    }
    Str ws = note_fmt_commas_i64(a, s_wc_words);
    return note_tr_plural_str(app, I18N_KEY_N_WORD_ONE, I18N_KEY_N_WORD_FEW, I18N_KEY_N_WORD_MANY, s_wc_words, ws);
}

static Str chrome_status_pos(NoteApp *app, const NoteTab *tab) {
    if (app->ui_lang_idx <= 0) return note_format_status_pos(&app->frame, tab);
    if (syn_lang_is_table(tab->lang) && tab->md_wysiwyg && tab->table) {
        i64 r_cnt = i64_abs(tab->table->cur_row - tab->table->sel_anchor_row) + 1;
        i32 c_cnt = i32_abs(tab->table->cur_col - tab->table->sel_anchor_col) + 1;
        return (r_cnt > 1 || c_cnt > 1)
                   ? note_tr_fmt2(app, I18N_KEY_STATUS_TBL_SEL, str_fmt(&app->frame, "%lld", r_cnt), str_fmt(&app->frame, "%d", c_cnt))
                   : note_tr_fmt2(app, I18N_KEY_STATUS_ROW_COL, str_fmt(&app->frame, "%lld", tab->table->cur_row + 1), str_fmt(&app->frame, "%d", tab->table->cur_col + 1));
    }
    return note_tr_fmt2(app, I18N_KEY_STATUS_LN_COL,
                        str_fmt(&app->frame, "%lld", doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1),
                        str_fmt(&app->frame, "%lld", doc_col_from_offset(&tab->doc, tab->doc.cursor) + 1));
}
static Str chrome_status_sel(NoteApp *app, NoteTab *tab) {
    if (app->ui_lang_idx <= 0) return note_format_sel_status(&app->frame, tab);
    if (!tab || (syn_lang_is_table(tab->lang) && tab->md_wysiwyg && tab->table)) return STR_EMPTY;
    i64 lo = 0, hi = 0, chars = 0, words = 0;
    if (!doc_sel_range(&tab->doc, &lo, &hi) || hi <= lo) return STR_EMPTY;
    b32 approx = 0;
    note_count_utf8_words_chars(&tab->doc, lo, hi, &chars, &words, &approx);
    if (approx) return note_tr_fmt1(app, I18N_KEY_STATUS_SEL_APPROX, note_fmt_bytes_compact(&app->frame, hi - lo));
    Str cs = note_tr_plural_str(app, I18N_KEY_N_CHAR_ONE, I18N_KEY_N_CHAR_FEW, I18N_KEY_N_CHAR_MANY, chars, note_fmt_commas_i64(&app->frame, chars));
    Str ws = note_tr_plural_str(app, I18N_KEY_N_WORD_ONE, I18N_KEY_N_WORD_FEW, I18N_KEY_N_WORD_MANY, words, note_fmt_commas_i64(&app->frame, words));
    return note_tr_fmt2(app, I18N_KEY_STATUS_SEL_CHARS_WORDS, cs, ws);
}
static Str chrome_doc_stats_tip(NoteApp *app, const NoteTab *tab) {
    if (app->ui_lang_idx <= 0) return note_format_doc_stats_tooltip(&app->frame, tab);
    i64 lines = doc_total_lines(&tab->doc), chars = 0, words = 0;
    b32 approx = 0;
    Str ls = note_tr_plural_str(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, lines, note_fmt_commas_i64(&app->frame, lines));
    note_count_utf8_words_chars(&tab->doc, 0, tab->doc.total_bytes, &chars, &words, &approx);
    if (approx || tab->doc.is_binary) {
        Str sz = note_fmt_bytes_compact(&app->frame, tab->doc.total_bytes);
        return str_fmt(&app->frame, "%.*s \xC2\xB7 %.*s", (i32)ls.len, ls.cdata, (i32)sz.len, sz.cdata);
    }
    Str ws = note_tr_plural_str(app, I18N_KEY_N_WORD_ONE, I18N_KEY_N_WORD_FEW, I18N_KEY_N_WORD_MANY, words, note_fmt_commas_i64(&app->frame, words));
    Str cs = note_tr_plural_str(app, I18N_KEY_N_CHAR_ONE, I18N_KEY_N_CHAR_FEW, I18N_KEY_N_CHAR_MANY, chars, note_fmt_commas_i64(&app->frame, chars));
    return str_fmt(&app->frame, "%.*s \xC2\xB7 %.*s \xC2\xB7 %.*s", (i32)ls.len, ls.cdata, (i32)ws.len, ws.cdata, (i32)cs.len, cs.cdata);
}

static void draw_status_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), gap_s = ui_sc(z, (f32)NC_GAP_S, NC_GAP_XS), gap_m = ui_sc(z, (f32)NC_GAP_M, NC_GAP_S);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    Rect bar = rect_make(0, c->h - ca->status_h, c->w, ca->status_h);
    ca->status_rect = bar;
    note_surface_begin(c, NOTE_WT_STATUS_BAR, STR("status_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_top(bar, 1), th->bar_border);
    Rect row = rect_pad_xy(bar, gap_m, 1);

    Str upd_lbl = (app->updater.stage == UPD_STAGE_AVAILABLE) ? note_tr_fmt1(app, I18N_KEY_UPD_AVAILABLE_BADGE, str_from_cstr(app->updater.available_version))
                : (app->updater.stage == UPD_STAGE_READY_RESTART) ? note_tr(app, STR("Restart to Update"))
                : str_fmt(&app->frame, "v%s", NOTE_VERSION_STR);
    b32 upd_hi = (app->updater.stage == UPD_STAGE_AVAILABLE || app->updater.stage == UPD_STAGE_READY_RESTART);
    ca->updater_btn = rect_cut_right(&row, os_text_width(OS_FONT_BOLD, f11, upd_lbl) + NC_STAT_PILL_PAD);
    UiBtnResult ures = ui_button(&ui->f, ca->updater_btn, upd_lbl, f11, 1, upd_hi || app->popover == POP_UPDATER, upd_hi, !upd_hi);
    if (ures.clicked) chrome_toggle_pop(ui, ca, POP_UPDATER);
    if (ures.hovered) chrome_set_tooltip(ui, ca, ca->updater_btn, note_tr(app, STR("Check for NoteDesk updates")), 0);

    if (tab && !tab->is_diff) {
        note_tab_sync_view_id(tab);
        Str enc_lbl = tab->doc.is_binary ? note_tr(app, STR("Binary")) : (tab->doc.has_bom ? STR("UTF-8 BOM") : STR("UTF-8"));
        note_draw_status_muted(c, th, &row, gap_s, f11, fm11.line_height, NC_STAT_PILL_PAD, NC_STAT_MIN_LEFT_W, enc_lbl);
        Str lang_lbl = (tab->lang == SYN_LANG_PLAIN) ? note_tr(app, syn_lang_label(tab->lang)) : syn_lang_label(tab->lang);
        Str lang_tip = tab->lang_manual ? note_tr_fmt1(app, I18N_KEY_TIP_LANG_MANUAL, lang_lbl)
                                        : note_tr(app, STR("Select Syntax Language"));
        chrome_status_pop_pill(ui, ca, &row, gap_s, f11, lang_lbl, POP_LANG, lang_tip, tab->lang_manual, &ca->lang_btn);
        Str ind_lbl = note_tr_fmt1(app, note_tab_effective_use_spaces(app, tab) ? I18N_KEY_STATUS_SPACES : I18N_KEY_STATUS_TABS,
                                   str_fmt(&app->frame, "%d", note_tab_effective_tab_width(app, tab)));
        chrome_status_pop_pill(ui, ca, &row, gap_s, f11, ind_lbl, POP_INDENT, note_tr(app, STR("Indentation Settings")), 0, &ca->indent_btn);
        chrome_status_pop_pill(ui, ca, &row, gap_s, f11, doc_eol_label(tab->doc.eol), POP_EOL, note_tr(app, STR("Convert line endings (LF / CRLF / CR)")), 0, &ca->eol_btn);

        Str pos_lbl = chrome_status_pos(app, tab);
        i32 pw = os_text_width(OS_FONT_BOLD, f11, pos_lbl) + NC_STAT_PILL_PAD;
        if (row.w > pw + NC_STAT_MIN_LEFT_W) {
            (void)rect_cut_right(&row, gap_s);
            Rect pr = rect_cut_right(&row, pw);
            UiBtnResult pres = ui_button(&ui->f, pr, pos_lbl, f11, 1, app->goto_open, 0, 1);
            if (pres.clicked) {
                note_app_open_goto(app);
                *ui->f.needs_redraw = 1;
            }
            if (pres.hovered) chrome_set_tooltip(ui, ca, pr, chrome_doc_stats_tip(app, tab), 0);
        }
        if ((app->show_word_count || tab->word_mode) && !tab->doc.is_binary) {
            Str wc_lbl = chrome_cached_word_count_lbl(app, tab);
            i32 ww = os_text_width(OS_FONT_BOLD, f11, wc_lbl) + NC_STAT_PILL_PAD;
            if (wc_lbl.len > 0 && row.w > ww + NC_STAT_MIN_LEFT_W) {
                (void)rect_cut_right(&row, gap_s);
                Rect wr = rect_cut_right(&row, ww);
                UiBtnResult wres = ui_button(&ui->f, wr, wc_lbl, f11, 1, 0, 0, 1);
                if (wres.clicked) {
                    Str stats = chrome_doc_stats_tip(app, tab);
                    note_app_set_status_fmt(app, "%.*s", (i32)stats.len, stats.cdata);
                    *ui->f.needs_redraw = 1;
                }
                if (wres.hovered) chrome_set_tooltip(ui, ca, wr, chrome_doc_stats_tip(app, tab), 0);
            }
        }
        note_draw_status_muted(c, th, &row, gap_s, f11, fm11.line_height, NC_STAT_PILL_PAD, NC_STAT_MIN_LEFT_W, chrome_status_sel(app, tab));
        if (tab->codec_id != CODEC_ID_RAW_TEXT) {
            const char *cn = note_codec_short_name(tab->codec_id);
            if (cn && cn[0]) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, str_from_cstr(cn), th->accent_bg);
        }
        if (tab->word_mode) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, note_tr_ctx(app, STR("status"), STR("Word")), th->accent_bg);
        i32 mc_n = note_mc_count(tab);
        if (mc_n > 1) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, note_tr_plural(app, I18N_KEY_N_CURSOR_ONE, I18N_KEY_N_CURSOR_FEW, I18N_KEY_N_CURSOR_MANY, mc_n), th->accent_bg);
    }
    if (app->split_active) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, note_tr(app, STR("Split")), th->accent_bg);
    if (app->macro_recording) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, note_tr(app, STR("REC")), th->danger_fg);
    chrome_draw_overlay_controls(ui, ca, &row, gap_s, f11, fm11.line_height);

    Str left_s = note_format_status_left(app, tab, ui->now_sec);
    if (app->ui_lang_idx > 0 && tab && tab->is_scratch && (!app->status_msg[0] || (app->status_until_sec > 0.0 && ui->now_sec > app->status_until_sec))) {
        left_s = note_tr(app, left_s);
    }
    if (left_s.len > 0 && row.w > NC_GAP_L) {
        canvas_push_clip(c, row);
        draw_text(c, OS_FONT_REGULAR, f11, row.x, row.y + (row.h - fm11.line_height) / 2, left_s, th->muted_text);
        canvas_pop_clip(c);
    }
    note_surface_end(c);
    doc_begin_frame_budget(0);
}
