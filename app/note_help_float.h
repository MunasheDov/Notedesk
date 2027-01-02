#pragma once

/*
 * app/note_help_float.h — Floating, Draggable, Resizable, Non-Modal Help Subwindow (Pure C11).
 *
 * Included by app/note_popovers.c right after app/note_ctx_pop.h.
 * Zero dark scrim, zero click-outside auto-close, persistent across editor/menu interactions.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

enum {
    HFLT_EDGE_NONE     = 0,
    HFLT_EDGE_L        = 1,
    HFLT_EDGE_R        = 2,
    HFLT_EDGE_T        = 4,
    HFLT_EDGE_B        = 8,
    HFLT_EDGE_HIT_MIN  = 5,
    HFLT_EDGE_TOP_SLIM = 2,
    HFLT_MIN_W_PX      = 340,
    HFLT_MIN_H_PX      = 220,
    HFLT_WIN_EDGE_PAD  = 16,
    HFLT_GRIP_MIN_PX   = 10,
    HFLT_GRIP_LINES    = 3,
    HFLT_GRIP_STEP_PX  = 3,
    HFLT_GRIP_INSET    = 3,
};

static const f32 HFLT_EDGE_HIT_DP = 6.0f;
static const f32 HFLT_MIN_W_DP    = 420.0f;
static const f32 HFLT_MIN_H_DP    = 260.0f;
static const f32 HFLT_GRIP_DP     = 12.0f;
static const f32 HFLT_GRIP_THICK  = 1.0f;
static const f32 HFLT_HALF        = 0.5f;

static void note_help_float_min_max(i32 win_w, i32 win_h, f32 z,
                                    i32 *out_min_w, i32 *out_max_w,
                                    i32 *out_min_h, i32 *out_max_h) {
    i32 max_w = i32_max(1, win_w - HFLT_WIN_EDGE_PAD);
    i32 max_h = i32_max(1, win_h - HFLT_WIN_EDGE_PAD);
    i32 min_w = i32_min(ui_sc(z, HFLT_MIN_W_DP, HFLT_MIN_W_PX), max_w);
    i32 min_h = i32_min(ui_sc(z, HFLT_MIN_H_DP, HFLT_MIN_H_PX), max_h);
    *out_min_w = min_w;
    *out_max_w = max_w;
    *out_min_h = min_h;
    *out_max_h = max_h;
}

static Rect note_help_float_clamp_rect(Rect r, i32 win_w, i32 win_h, f32 z) {
    i32 min_w = 1, max_w = 1, min_h = 1, max_h = 1;
    note_help_float_min_max(win_w, win_h, z, &min_w, &max_w, &min_h, &max_h);
    r.w = i32_clamp(min_w, r.w, max_w);
    r.h = i32_clamp(min_h, r.h, max_h);
    return rect_clamp_in(r, rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static Rect note_help_float_calc_rect(const NoteApp *app, const NoteHelpFloatWin *hw,
                                      i32 win_w, i32 win_h, f32 z) {
    if (hw && hw->has_rect && hw->rect.w > 0 && hw->rect.h > 0) {
        return note_help_float_clamp_rect(hw->rect, win_w, win_h, z);
    }
    return app->help_sheet_tab ? note_sheet_help_calc_rect(win_w, win_h, z)
                               : note_help_calc_rect(win_w, win_h, z);
}

static b32 note_help_float_other_modal(const NoteApp *app) {
    if (!app) return 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (v3 && v3->had_modal_popover_frame) return 1;
    return (app->popover != POP_NONE && app->popover != POP_HELP) ? 1 : 0;
}

static u8 note_help_float_hit_edges(Rect r, f32 z, i32 mx, i32 my) {
    if (!ui_region_contains(r, mx, my)) return (u8)HFLT_EDGE_NONE;
    i32 m = ui_sc(z, HFLT_EDGE_HIT_DP, HFLT_EDGE_HIT_MIN);
    i32 grip = ui_sc(z, HFLT_GRIP_DP, HFLT_GRIP_MIN_PX);
    i32 hdr_h = note_pop_hdr_height(z);
    i32 hdr_bot = r.y + 1 + hdr_h;
    i32 close_w = i32_max(hdr_h, ui_sc(z, POP_HDR_CLOSE_W_DP, POP_HDR_CLOSE_MIN_W));

    if (mx >= r.x + r.w - grip && my >= r.y + r.h - grip) {
        return (u8)(HFLT_EDGE_R | HFLT_EDGE_B);
    }
    u8 edges = (u8)HFLT_EDGE_NONE;
    if (mx < r.x + m) {
        edges |= (u8)HFLT_EDGE_L;
    } else if (mx >= r.x + r.w - m) {
        if (my >= hdr_bot || mx >= r.x + r.w - HFLT_EDGE_TOP_SLIM) edges |= (u8)HFLT_EDGE_R;
    }
    if (my < r.y + m) {
        b32 over_close = (mx >= r.x + r.w - close_w) ? 1 : 0;
        if (!over_close || my < r.y + HFLT_EDGE_TOP_SLIM) edges |= (u8)HFLT_EDGE_T;
    } else if (my >= r.y + r.h - m) {
        edges |= (u8)HFLT_EDGE_B;
    }
    return edges;
}

static void note_help_float_set_cursor(UiFrame *f, u8 edges) {
    if (!f || !f->cursor || edges == (u8)HFLT_EDGE_NONE) return;
    if ((edges & (u8)(HFLT_EDGE_L | HFLT_EDGE_R)) != 0u) *f->cursor = OS_CURSOR_EW;
    else if ((edges & (u8)(HFLT_EDGE_T | HFLT_EDGE_B)) != 0u) *f->cursor = OS_CURSOR_NS;
}

static void note_help_float_apply_resize(NoteHelpFloatWin *hw, i32 mx, i32 my,
                                         i32 win_w, i32 win_h, f32 z) {
    i32 min_w = 1, max_w = 1, min_h = 1, max_h = 1;
    note_help_float_min_max(win_w, win_h, z, &min_w, &max_w, &min_h, &max_h);
    Rect sr = hw->res_start_rect;
    i32 dx = mx - hw->res_start_x;
    i32 dy = my - hw->res_start_y;
    i32 x0 = sr.x;
    i32 y0 = sr.y;
    i32 x1 = sr.x + sr.w;
    i32 y1 = sr.y + sr.h;
    u8 e = hw->resize_edges;

    if ((e & (u8)HFLT_EDGE_L) != 0u) {
        i32 lo_x = i32_max(POP_CLAMP_MARGIN, x1 - max_w);
        i32 hi_x = i32_max(lo_x, x1 - min_w);
        x0 = i32_clamp(lo_x, sr.x + dx, hi_x);
    } else if ((e & (u8)HFLT_EDGE_R) != 0u) {
        i32 hi_x = i32_min(win_w - POP_CLAMP_MARGIN, x0 + max_w);
        i32 lo_x = i32_min(hi_x, x0 + min_w);
        x1 = i32_clamp(lo_x, sr.x + sr.w + dx, hi_x);
    }
    if ((e & (u8)HFLT_EDGE_T) != 0u) {
        i32 lo_y = i32_max(POP_CLAMP_MARGIN, y1 - max_h);
        i32 hi_y = i32_max(lo_y, y1 - min_h);
        y0 = i32_clamp(lo_y, sr.y + dy, hi_y);
    } else if ((e & (u8)HFLT_EDGE_B) != 0u) {
        i32 hi_y = i32_min(win_h - POP_CLAMP_MARGIN, y0 + max_h);
        i32 lo_y = i32_min(hi_y, y0 + min_h);
        y1 = i32_clamp(lo_y, sr.y + sr.h + dy, hi_y);
    }
    hw->rect = rect_make(x0, y0, i32_max(1, x1 - x0), i32_max(1, y1 - y0));
    hw->has_rect = 1;
}

static void note_help_float_draw_grip(SwCanvas *c, const ThemePalette *th, Rect r, f32 z, b32 hot) {
    i32 step = ui_sc(z, (f32)HFLT_GRIP_STEP_PX, HFLT_GRIP_STEP_PX);
    i32 inset = ui_sc(z, (f32)HFLT_GRIP_INSET, HFLT_GRIP_INSET);
    i32 rx = r.x + r.w - inset;
    i32 by = r.y + r.h - inset;
    Color col = hot ? th->accent_bg : th->muted_text;
    for (i32 i = 1; i <= HFLT_GRIP_LINES; ++i) {
        i32 d = i * step;
        draw_line_aa(c, (f32)(rx - d) + HFLT_HALF, (f32)by + HFLT_HALF,
                     (f32)rx + HFLT_HALF, (f32)(by - d) + HFLT_HALF,
                     HFLT_GRIP_THICK, col);
    }
}

b32 note_help_float_is_open(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    return (v3 && v3->help_win.open) ? 1 : 0;
}

b32 note_help_float_blocks_point(const NoteApp *app, i32 win_w, i32 win_h, f32 z, i32 mx, i32 my) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->help_win.open) return 0;
    if (app->popover != POP_NONE && app->popover != POP_HELP) return 0;
    if (v3->help_win.dragging || v3->help_win.resize_edges != (u8)HFLT_EDGE_NONE) return 1;
    Rect r = note_help_float_calc_rect(app, &v3->help_win, win_w, win_h, z);
    return ui_region_contains(r, mx, my);
}

void note_help_float_set_open(NoteApp *app, b32 open, b32 sheet_tab) {
    if (!app) return;
    NoteAppV3State *v3 = open ? note_app_v3_ensure(app) : (NoteAppV3State *)app->v3_app;
    if (open) {
        if (!v3) return;
        v3->help_win.open = 1;
        v3->help_win.dragging = 0;
        v3->help_win.resize_edges = (u8)HFLT_EDGE_NONE;
        v3->had_modal_popover_frame = 0;
        app->help_sheet_tab = sheet_tab ? 1 : 0;
        if (app->popover == POP_NONE) app->popover = POP_HELP;
    } else {
        if (v3) {
            v3->help_win.open = 0;
            v3->help_win.dragging = 0;
            v3->help_win.resize_edges = (u8)HFLT_EDGE_NONE;
            if (app->popover == POP_HELP) v3->last_pop_rect = rect_make(0, 0, 0, 0);
        }
        if (app->popover == POP_HELP) app->popover = POP_NONE;
    }
    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
}

void note_help_float_draw(NoteUi *ui, ChromeAnchors *ca) {
    if (!ui || !ui->app || !ui->f.c) return;
    NoteApp *app = ui->app;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    if (!v3 || !v3->help_win.open) return;
    b32 had_modal = v3->had_modal_popover_frame;
    v3->had_modal_popover_frame = 0;
    if (had_modal || note_help_float_other_modal(app)) {
        if (had_modal && (app->popover == POP_NONE || app->popover == POP_HELP) && ui->f.needs_redraw) {
            *ui->f.needs_redraw = 1;
        }
        return;
    }

    NoteHelpFloatWin *hw = &v3->help_win;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    b32 other_pop = (app->popover != POP_NONE && app->popover != POP_HELP) ? 1 : 0;
    b32 allow_act = (!other_pop && (!ca || !ca->clicked_chrome_toggle)) ? 1 : 0;

    if (!allow_act || !inp->btn_down[OS_MBTN_LEFT]) {
        if (hw->dragging || hw->resize_edges != (u8)HFLT_EDGE_NONE) {
            hw->dragging = 0;
            hw->resize_edges = (u8)HFLT_EDGE_NONE;
            *ui->f.needs_redraw = 1;
        }
    } else if (hw->dragging) {
        hw->rect.x = inp->mouse_x - hw->drag_dx;
        hw->rect.y = inp->mouse_y - hw->drag_dy;
        hw->rect = note_help_float_clamp_rect(hw->rect, c->w, c->h, z);
        hw->has_rect = 1;
        *ui->f.needs_redraw = 1;
    } else if (hw->resize_edges != (u8)HFLT_EDGE_NONE) {
        note_help_float_apply_resize(hw, inp->mouse_x, inp->mouse_y, c->w, c->h, z);
        *ui->f.needs_redraw = 1;
    }

    Rect pop_rect = note_help_float_calc_rect(app, hw, c->w, c->h, z);
    if (pop_rect.w <= 0 || pop_rect.h <= 0) return;
    if (app->popover == POP_HELP) v3->last_pop_rect = pop_rect;

    u8 hover_edges = (allow_act && !hw->dragging && hw->resize_edges == (u8)HFLT_EDGE_NONE)
                         ? note_help_float_hit_edges(pop_rect, z, inp->mouse_x, inp->mouse_y)
                         : (u8)HFLT_EDGE_NONE;
    if (hover_edges != (u8)HFLT_EDGE_NONE && inp->btn_pressed[OS_MBTN_LEFT]) {
        hw->resize_edges = hover_edges;
        hw->res_start_x = inp->mouse_x;
        hw->res_start_y = inp->mouse_y;
        hw->res_start_rect = pop_rect;
        hw->rect = pop_rect;
        hw->has_rect = 1;
        *ui->f.needs_redraw = 1;
    }

    UiFrame puf = ui->f;
    puf.allow_input = (allow_act && !hw->dragging && hw->resize_edges == (u8)HFLT_EDGE_NONE) ? 1 : 0;

    UI_VERIFY_LAYER(c, other_pop ? (UI_LAYER_POPOVER + 1) : UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("help_float"), pop_rect, UI_WF_NONE);
    draw_soft_shadow(c, pop_rect, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, pop_rect, ui->th->bar_bg);
    draw_rect_outline(c, pop_rect, ui->th->bar_border, 1);

    g_help_float_hdr_r = rect_make(0, 0, 0, 0);
    note_draw_help_popover(ui, &puf, pop_rect);

    if (hw->open) {
        if (puf.allow_input && hover_edges == (u8)HFLT_EDGE_NONE &&
            g_help_float_hdr_r.w > 0 && g_help_float_hdr_r.h > 0 &&
            ui_region_contains(g_help_float_hdr_r, inp->mouse_x, inp->mouse_y) &&
            inp->btn_pressed[OS_MBTN_LEFT]) {
            hw->dragging = 1;
            hw->drag_dx = inp->mouse_x - pop_rect.x;
            hw->drag_dy = inp->mouse_y - pop_rect.y;
            hw->rect = pop_rect;
            hw->has_rect = 1;
            *ui->f.needs_redraw = 1;
        }
        u8 active_e = (hw->resize_edges != (u8)HFLT_EDGE_NONE) ? hw->resize_edges : hover_edges;
        note_help_float_set_cursor(&ui->f, active_e);
        b32 grip_hot = (active_e == (u8)(HFLT_EDGE_R | HFLT_EDGE_B)) ? 1 : 0;
        note_help_float_draw_grip(c, ui->th, pop_rect, z, grip_hot);
    }

    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    b32 hit_tip = (ca && ca->hit_tooltip) ? 1 : 0;
    b32 tab_card = (!app->distraction_free && app->popover == POP_NONE && tab_h_is_valid(app->tab_hover)) ? 1 : 0;
    b32 mouse_in = ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y);
    b32 scroll_busy = (app->sheet_help_scroll.dragging_bar ||
                       app->sheet_help_scroll.cur_y != app->sheet_help_scroll.target_y ||
                       app->sheet_help_scroll.vel_y != 0.0f) ? 1 : 0;
    if (hw->open && app->help_sheet_tab && !other_pop && !hw->dragging &&
        hw->resize_edges == (u8)HFLT_EDGE_NONE && !tab_card && (mouse_in || scroll_busy)) {
        note_pop_fast_paint_capture_kind(app, inp, c, POP_HELP, pop_rect, hit_tip);
    } else {
        app->pop_fast_paint.valid = 0;
    }
}

b32 note_try_help_float_fast_paint(NoteUi *ui, ChromeAnchors *ca) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp || !ca) return 0;
#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
    if (ui->f.c->verify) return 0;
#endif
    NoteApp *app = ui->app;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->help_win.open || !app->help_sheet_tab) return 0;
    const NoteHelpFloatWin *hw = &v3->help_win;
    if (hw->dragging || hw->resize_edges != (u8)HFLT_EDGE_NONE) return 0;
    if (note_help_float_other_modal(app) || note_kbd_assign_is_open(app)) return 0;
    if (app->popover != POP_NONE && app->popover != POP_HELP) return 0;
    if (ca->clicked_chrome_toggle || app->autoscroll.mode != NOTE_AUTOSCROLL_IDLE) return 0;
    if (!app->distraction_free && app->popover == POP_NONE && tab_h_is_valid(app->tab_hover)) return 0;

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    Rect pop_rect = note_help_float_calc_rect(app, hw, c->w, c->h, z);
    if (pop_rect.w <= 0 || pop_rect.h <= 0) return 0;
    if (!note_pop_fast_paint_match(app, inp, c, POP_HELP, pop_rect)) return 0;

    b32 mouse_in = ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y);
    b32 sb_drag = (app->sheet_help_scroll.dragging_bar && inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    b32 any_btn_down = (inp->btn_down[OS_MBTN_LEFT] || inp->btn_down[OS_MBTN_RIGHT] ||
                        inp->btn_down[OS_MBTN_MIDDLE]) ? 1 : 0;
    if (any_btn_down && !sb_drag) return 0;
    b32 animating = (app->sheet_help_scroll.cur_y != app->sheet_help_scroll.target_y ||
                     app->sheet_help_scroll.vel_y != 0.0f) ? 1 : 0;
    if (!mouse_in && !sb_drag) {
        if (!animating || ui_wheel_has_y(inp) || ui_wheel_has_x(inp)) return 0;
    }

    UiFrame puf = ui->f;
    puf.allow_input = 1;
    draw_rect_fill(c, pop_rect, ui->th->bar_bg);
    draw_rect_outline(c, pop_rect, ui->th->bar_border, 1);
    g_help_float_hdr_r = rect_make(0, 0, 0, 0);
    note_draw_sheet_help_popover(ui, &puf, pop_rect);

    u8 hover_edges = sb_drag ? (u8)HFLT_EDGE_NONE
                             : note_help_float_hit_edges(pop_rect, z, inp->mouse_x, inp->mouse_y);
    note_help_float_set_cursor(&ui->f, hover_edges);
    b32 grip_hot = (hover_edges == (u8)(HFLT_EDGE_R | HFLT_EDGE_B)) ? 1 : 0;
    note_help_float_draw_grip(c, ui->th, pop_rect, z, grip_hot);

    if (ca->hit_tooltip) {
        app->pop_fast_paint.valid = 0;
        app->present_rect_count = 0;
    } else {
        app->hover_tooltip.hover_hash = 0;
        app->hover_tooltip.hover_since_sec = 0.0;
        app->hover_tooltip.visible_now = 0;
        app->present_rects[0] = (OS_Rect){ pop_rect.x, pop_rect.y, pop_rect.w, pop_rect.h };
        app->present_rect_count = 1;
    }
    return 1;
}
