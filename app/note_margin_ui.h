#pragma once

/*
 * app/note_margin_ui.h — Top-Level Margin Split-Button, POP_MARGIN Dropdown with
 * Live Hover Preview, and Draggable Left/Right Page Margin Rails (Pure C11).
 *
 * Included with #define NOTE_MARGIN_VIEW_IMPL by app/note_chrome.h (via app/note_views.c)
 * and without NOTE_MARGIN_VIEW_IMPL by app/note_popovers.c for POP_MARGIN dispatch.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

#include "app/note_ui.h"

enum {
    NMG_SPLIT_DROP_MIN    = 14,
    NMG_SPLIT_TOG_MIN     = 22,
    NMG_STRIPE_H          = 2,
    NMG_DIV_PAD_MIN       = 4,
    NMG_DIV_PAD_DIV       = 4,

    NMG_POP_MIN_W         = 216,
    NMG_POP_PAD_MIN       = 4,
    NMG_POP_ROW_MIN_H     = 18,
    NMG_POP_FTR_MIN_H     = 18,
    NMG_POP_DIV_H         = 5,
    NMG_POP_CHK_MIN       = 8,
    NMG_POP_EDGE_PAD      = 12,
    NMG_POP_EXTRA_PAD     = 14,

    NMG_RAIL_HIT_MIN      = 5,
    NMG_RAIL_HOT_W        = 2,
    NMG_HUD_TOP_MIN       = 10,
    NMG_HUD_PAD_X_MIN     = 10,
    NMG_HUD_PAD_Y_MIN     = 4,
    NMG_HUD_SHADOW_LAYERS = 3,
    NMG_HUD_SHADOW_ALPHA  = 48,
    NMG_HUD_MIN_DIM       = 4,
    NMG_MOD_MASK          = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
};

static const f32 NMG_SPLIT_DROP_DP = 16.0f;
static const f32 NMG_SPLIT_TOG_DP  = 26.0f;

static const f32 NMG_POP_W_DP      = 248.0f;
static const f32 NMG_POP_PAD_DP    = 4.0f;
static const f32 NMG_POP_ROW_H_DP  = 24.0f;
static const f32 NMG_POP_FTR_H_DP  = 22.0f;
static const f32 NMG_POP_CHK_DP    = 10.0f;

static const f32 NMG_RAIL_HIT_DP   = 6.0f;
static const f32 NMG_HUD_TOP_DP    = 12.0f;
static const f32 NMG_HUD_PAD_X_DP  = 12.0f;
static const f32 NMG_HUD_PAD_Y_DP  = 5.0f;

static const f32 NMG_IN_AUTO       = 10.0f;
static const f32 NMG_IN_COMPACT    = 7.5f;
static const f32 NMG_IN_BALANCED   = 9.5f;
static const f32 NMG_IN_WIDE       = 12.0f;
static const f32 NMG_IN_MIN        = 4.5f;
static const f32 NMG_IN_MAX        = 24.0f;
static const f32 NMG_IN_TO_CM      = 2.54f;
static const f32 NMG_SNAP_NORMAL   = 0.1f;
static const f32 NMG_SNAP_SHIFT    = 0.25f;
static const f32 NMG_HALF_F32      = 0.5f;
static const f32 NMG_DEF_PPI       = 96.0f;
static const f64 NMG_DBLCLK_SEC    = 0.40;

static f32 note_margin_effective_custom_in(const NoteApp *app) {
    f32 v = (app && app->margin_custom_in >= NMG_IN_MIN) ? app->margin_custom_in : NMG_IN_AUTO;
    return f32_clamp(NMG_IN_MIN, v, NMG_IN_MAX);
}

static f32 note_margin_mode_inches(const NoteApp *app, NoteMarginMode mode) {
    if (mode == NOTE_MARGIN_COMPACT) return NMG_IN_COMPACT;
    if (mode == NOTE_MARGIN_BALANCED) return NMG_IN_BALANCED;
    if (mode == NOTE_MARGIN_WIDE) return NMG_IN_WIDE;
    if (mode == NOTE_MARGIN_CUSTOM) return note_margin_effective_custom_in(app);
    if (mode == NOTE_MARGIN_AUTO) return NMG_IN_AUTO;
    return 0.0f;
}

static void note_margin_invalidate(NoteApp *app) {
    if (!app) return;
    app->fast_paint.valid = 0;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        app->tabs[i].max_scroll_valid = 0;
    }
}

static void note_margin_set_mode_status(NoteApp *app, NoteMarginMode mode) {
    if (!app) return;
    if (mode == NOTE_MARGIN_OFF) {
        note_app_set_status(app, "Margins: Off (Full Width)");
        return;
    }
    Str lbl = note_margin_mode_label(mode);
    f32 inches = note_margin_mode_inches(app, mode);
    note_app_set_status_fmt(app, "Margins: %.*s (%.1f in)", (i32)lbl.len, lbl.cdata, (f64)inches);
}

#ifdef NOTE_MARGIN_VIEW_IMPL

static f32 note_margin_physical_ppi(const NoteApp *app) {
    OS_ScreenFontInfo si = os_font_screen_info();
    if (si.ppi >= NOTE_MARGIN_PPI_MIN && si.ppi <= NOTE_MARGIN_PPI_MAX) return (f32)si.ppi;
    f32 dpi = (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    return NMG_DEF_PPI * dpi;
}

static f32 note_margin_snap_in(f32 raw_in, b32 shift_held) {
    f32 step = shift_held ? NMG_SNAP_SHIFT : NMG_SNAP_NORMAL;
    f32 steps = raw_in / step;
    i32 n = (steps >= 0.0f) ? (i32)(steps + NMG_HALF_F32) : (i32)(steps - NMG_HALF_F32);
    return (f32)n * step;
}

static i32 note_margin_split_w(f32 z, i32 bar_h) {
    i32 drop_w = ui_sc(z, NMG_SPLIT_DROP_DP, NMG_SPLIT_DROP_MIN);
    i32 tog_w = i32_max(bar_h, ui_sc(z, NMG_SPLIT_TOG_DP, NMG_SPLIT_TOG_MIN));
    return tog_w + drop_w;
}

/* ---- Top-Level Toolbar Margin Split-Button ([ Icon ] [ v ]) ---- */

static void note_chrome_draw_margin_split(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca,
                                          Rect *row, i32 min_rem_w) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    ca->margin_btn = rect_make(0, 0, 0, 0);
    i32 drop_w = ui_sc(z, NMG_SPLIT_DROP_DP, NMG_SPLIT_DROP_MIN);
    i32 tog_w = i32_max(row->h, ui_sc(z, NMG_SPLIT_TOG_DP, NMG_SPLIT_TOG_MIN));
    i32 tot_w = tog_w + drop_w;
    if (row->w < tot_w + min_rem_w) return;

    Rect drop_r = rect_cut_right(row, drop_w);
    Rect tog_r = rect_cut_right(row, tog_w);
    ca->margin_btn = rect_make(tog_r.x, tog_r.y, tot_w, tog_r.h);

    b32 mg_on = (app->wide_margin != NOTE_MARGIN_OFF) ? 1 : 0;
    b32 pop_open = (app->popover == POP_MARGIN) ? 1 : 0;

    UiBtnResult tog_res = ui_icon_button(&ui->f, tog_r, DRAW_ICON_MARGINS, 1, mg_on, 0, 1);
    if (mg_on && tog_r.w > NMG_STRIPE_H) {
        draw_rect_fill(c, rect_get_bottom(tog_r, NMG_STRIPE_H), th->accent_bg);
    }

    UiBtnResult drop_res = ui_icon_button(&ui->f, drop_r, DRAW_ICON_CHEVRON_DOWN, 1, pop_open, 0, 1);
    if (pop_open && drop_r.w > NMG_STRIPE_H) {
        draw_rect_fill(c, rect_get_bottom(drop_r, NMG_STRIPE_H), th->accent_bg);
    }

    i32 div_pad = i32_max(NMG_DIV_PAD_MIN, tog_r.h / NMG_DIV_PAD_DIV);
    i32 div_h = i32_max(NMG_STRIPE_H, tog_r.h - div_pad * 2);
    draw_rect_fill(c, rect_make(drop_r.x, drop_r.y + div_pad, 1, div_h), th->bar_border);

    if (tog_res.clicked) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (app->popover == POP_MARGIN) {
            note_app_close_popover(app, 1);
            ca->clicked_chrome_toggle = 1;
        }
        if (app->wide_margin != NOTE_MARGIN_OFF) {
            if (v3) v3->last_active_margin = app->wide_margin;
            app->wide_margin = NOTE_MARGIN_OFF;
        } else {
            NoteMarginMode prev = (v3 && v3->last_active_margin != NOTE_MARGIN_OFF &&
                                   v3->last_active_margin < NOTE_MARGIN_COUNT)
                                      ? v3->last_active_margin
                                      : NOTE_MARGIN_AUTO;
            app->wide_margin = prev;
        }
        note_margin_invalidate(app);
        if (tab) tab->max_scroll_valid = 0;
        note_margin_set_mode_status(app, app->wide_margin);
        note_app_mark_config_dirty(app, 0, ui->now_sec);
        *ui->f.needs_redraw = 1;
    } else if (drop_res.clicked) {
        note_app_toggle_popover(app, POP_MARGIN);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    if (tog_res.hovered) {
        Str tip = STR_EMPTY;
        if (app->wide_margin == NOTE_MARGIN_OFF) {
            tip = note_tr(app, STR("Margins: Off \xE2\x80\x94 Click to enable"));
        } else {
            Str lbl = note_tr(app, note_margin_mode_label(app->wide_margin));
            f32 inches = note_margin_mode_inches(app, app->wide_margin);
            tip = str_fmt(&app->frame, "Margins: %.*s (%.1f in) \xE2\x80\x94 Click to toggle",
                          (i32)lbl.len, lbl.cdata, (f64)inches);
        }
        note_chrome_set_tooltip(ui, ca, tog_r, tip, 1);
    } else if (drop_res.hovered) {
        note_chrome_set_tooltip(ui, ca, drop_r, note_tr(app, STR("Choose Margin Preset")), 1);
    }
}

/* ---- Draggable Left & Right Editor Margin Rails + Floating HUD Pill ---- */

static void note_editor_margin_rails_step(NoteUi *ui, NoteTab *tab, Rect er,
                                          i32 gutter_w, i32 text_pad_x, f32 dpi,
                                          i32 *io_margin_x, b32 *out_consumed, b32 *out_hot) {
    *out_consumed = 0;
    *out_hot = 0;
    if (!ui || !ui->app || !tab || !io_margin_x) return;

    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    b32 can_drag = !(tab->word_mode && tab->word_page_layout) ? 1 : 0;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    b32 is_active_pane = (!app->split_active || tab == note_app_active_tab(app)) ? 1 : 0;

    if (!can_drag) {
        if (v3 && v3->margin_dragging && is_active_pane) v3->margin_dragging = 0;
        return;
    }

    b32 busy = (tab->selecting_text || tab->dragging_vbar || tab->dragging_hbar ||
                tab->drag_text_state != DRAG_TEXT_IDLE) ? 1 : 0;
    b32 just_pressed = 0;

    if (!(v3 && v3->margin_dragging) && *io_margin_x > 0 && ui->f.allow_input && !busy) {
        i32 hit_r = ui_sc(dpi, NMG_RAIL_HIT_DP, NMG_RAIL_HIT_MIN);
        i32 lx = er.x + *io_margin_x;
        i32 rx = er.x + er.w - *io_margin_x;
        Rect lhit = rect_make(lx - hit_r, er.y, hit_r * 2 + 1, er.h);
        Rect rhit = rect_make(rx - hit_r, er.y, hit_r * 2 + 1, er.h);
        i32 hit_side = ui_region_contains(lhit, inp->mouse_x, inp->mouse_y)
                           ? -1
                           : (ui_region_contains(rhit, inp->mouse_x, inp->mouse_y) ? 1 : 0);
        if (hit_side != 0) {
            *out_hot = 1;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                v3 = note_app_v3_ensure(app);
                if (app->popover != POP_NONE) note_app_close_popover(app, 1);
                if (v3 && v3->margin_last_click_t > 0.0 &&
                    v3->margin_drag_side == hit_side &&
                    (ui->now_sec - v3->margin_last_click_t) >= 0.0 &&
                    (ui->now_sec - v3->margin_last_click_t) <= NMG_DBLCLK_SEC) {
                    app->wide_margin = NOTE_MARGIN_AUTO;
                    app->margin_custom_in = NMG_IN_AUTO;
                    v3->last_active_margin = NOTE_MARGIN_AUTO;
                    v3->margin_dragging = 0;
                    v3->margin_last_click_t = 0.0;
                    note_margin_invalidate(app);
                    note_app_mark_config_dirty(app, 0, ui->now_sec);
                    note_app_set_status(app, "Margins reset to Auto (10.0 in)");
                    *io_margin_x = note_app_wide_margin_px(app, er.w, gutter_w, text_pad_x);
                    *out_consumed = 1;
                    *ui->f.needs_redraw = 1;
                    return;
                }
                if (v3) {
                    v3->margin_dragging = 1;
                    v3->margin_drag_side = hit_side;
                    v3->margin_last_click_t = ui->now_sec;
                }
                just_pressed = 1;
                *out_consumed = 1;
                *ui->f.needs_redraw = 1;
            }
        }
    }

    if (v3 && v3->margin_dragging && is_active_pane) {
        if (!inp->btn_down[OS_MBTN_LEFT]) {
            v3->margin_dragging = 0;
            if (app->wide_margin == NOTE_MARGIN_CUSTOM) {
                f32 fin = note_margin_effective_custom_in(app);
                f32 fcm = fin * NMG_IN_TO_CM;
                note_app_mark_config_dirty(app, 0, ui->now_sec);
                note_app_set_status_fmt(app, "Custom margin width: %.1f in (%.1f cm)", (f64)fin, (f64)fcm);
            }
            *out_consumed = 1;
            *ui->f.needs_redraw = 1;
            return;
        }
        *out_hot = 1;
        *out_consumed = 1;
        if (!just_pressed) {
            i32 new_mx = (v3->margin_drag_side < 0)
                             ? i32_max(0, inp->mouse_x - er.x)
                             : i32_max(0, (er.x + er.w) - inp->mouse_x);
            i32 content_px = er.w - new_mx * 2 - gutter_w - text_pad_x * 2;
            i32 max_avail_px = i32_max(1, er.w - gutter_w - text_pad_x * 2);
            f32 ppi = note_margin_physical_ppi(app);
            f32 raw_in = (f32)content_px / ppi;
            f32 max_avail_in = (f32)max_avail_px / ppi;
            b32 shift_held = (inp->mods & OS_MOD_SHIFT) ? 1 : 0;
            f32 hi_in = f32_max(NMG_IN_MIN, f32_min(NMG_IN_MAX, max_avail_in));
            f32 snapped_in = f32_clamp(NMG_IN_MIN, note_margin_snap_in(raw_in, shift_held), hi_in);
            if (app->wide_margin != NOTE_MARGIN_CUSTOM || app->margin_custom_in != snapped_in) {
                app->margin_custom_in = snapped_in;
                app->wide_margin = NOTE_MARGIN_CUSTOM;
                v3->last_active_margin = NOTE_MARGIN_CUSTOM;
                note_margin_invalidate(app);
                *ui->f.needs_redraw = 1;
            }
            *io_margin_x = note_app_wide_margin_px(app, er.w, gutter_w, text_pad_x);
        }
    }
}

static void note_editor_margin_draw_rails(SwCanvas *c, const ThemePalette *th,
                                          Rect left_m, Rect right_m, b32 hot) {
    if (hot) {
        i32 lw = i32_min(NMG_RAIL_HOT_W, left_m.w);
        i32 rw = i32_min(NMG_RAIL_HOT_W, right_m.w);
        if (lw > 0) draw_rect_fill(c, rect_get_right(left_m, lw), th->accent_bg);
        if (rw > 0) draw_rect_fill(c, rect_get_left(right_m, rw), th->accent_bg);
    } else {
        draw_rect_fill(c, rect_get_right(left_m, 1), th->gutter_border);
        draw_rect_fill(c, rect_get_left(right_m, 1), th->gutter_border);
    }
}

static void note_editor_margin_draw_hud(NoteUi *ui, Rect er, f32 dpi) {
    if (!ui || !ui->app) return;
    NoteApp *app = ui->app;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->margin_dragging) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 cur_in = note_margin_mode_inches(app, app->wide_margin);
    if (cur_in <= 0.0f) cur_in = note_margin_effective_custom_in(app);
    f32 cur_cm = cur_in * NMG_IN_TO_CM;

    Str label = str_fmt(&app->frame, "%.1f in \xC2\xB7 %.1f cm", (f64)cur_in, (f64)cur_cm);
    i32 fpx = ui_font_px(dpi, app->tw.font_ui_sm);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, fpx);
    i32 tw = os_text_width(OS_FONT_BOLD, fpx, label);
    i32 pad_x = ui_sc(dpi, NMG_HUD_PAD_X_DP, NMG_HUD_PAD_X_MIN);
    i32 pad_y = ui_sc(dpi, NMG_HUD_PAD_Y_DP, NMG_HUD_PAD_Y_MIN);
    i32 top_off = ui_sc(dpi, NMG_HUD_TOP_DP, NMG_HUD_TOP_MIN);

    i32 max_pw = i32_max(NMG_HUD_MIN_DIM, er.w - pad_x * 2);
    i32 pw = i32_min(max_pw, tw + pad_x * 2);
    i32 ph = fm.line_height + pad_y * 2;
    Rect pill_r = rect_make(er.x + (er.w - pw) / 2, er.y + top_off, pw, ph);
    if (pill_r.w <= NMG_HUD_MIN_DIM || pill_r.h <= NMG_HUD_MIN_DIM ||
        pill_r.y + pill_r.h > er.y + er.h) {
        return;
    }

    draw_soft_shadow(c, pill_r, NMG_HUD_SHADOW_LAYERS, NMG_HUD_SHADOW_ALPHA);
    draw_rect_fill(c, pill_r, th->bar_bg);
    draw_rect_outline(c, pill_r, th->accent_bg, 1);
    canvas_push_clip(c, pill_r);
    draw_text(c, OS_FONT_BOLD, fpx,
              pill_r.x + i32_max(pad_x / 2, (pill_r.w - tw) / 2),
              pill_r.y + (pill_r.h - fm.line_height) / 2, label, th->text);
    canvas_pop_clip(c);
}

#else /* POP_MARGIN Dropdown Implementation (included by app/note_popovers.c) */

static Str note_margin_pop_option_label(const NoteApp *app, Arena *a, NoteMarginMode mode) {
    if (mode == NOTE_MARGIN_OFF) return note_tr(app, STR("Off (Full Width)"));
    if (mode == NOTE_MARGIN_AUTO) return note_tr(app, STR("Auto (10.0 in / 25 cm)"));
    if (mode == NOTE_MARGIN_COMPACT) return note_tr(app, STR("Compact (7.5 in / 19 cm)"));
    if (mode == NOTE_MARGIN_BALANCED) return note_tr(app, STR("Balanced (9.5 in / 24 cm)"));
    if (mode == NOTE_MARGIN_WIDE) return note_tr(app, STR("Wide (12.0 in / 30 cm)"));
    f32 cin = note_margin_effective_custom_in(app);
    i32 cm = (i32)(cin * NMG_IN_TO_CM + NMG_HALF_F32);
    return str_fmt(a, "Custom (%.1f in / %d cm)", (f64)cin, cm);
}

static void note_margin_pop_on_close(NoteApp *app, b32 revert_preview) {
    NoteAppV3State *v3 = app ? (NoteAppV3State *)app->v3_app : 0;
    if (!v3 || !v3->margin_pop_preview_active) return;
    if (revert_preview && v3->margin_pop_saved_mode < NOTE_MARGIN_COUNT &&
        app->wide_margin != v3->margin_pop_saved_mode) {
        app->wide_margin = v3->margin_pop_saved_mode;
        note_margin_invalidate(app);
    }
    v3->margin_pop_preview_active = 0;
}

static void note_margin_pop_preview(NoteApp *app, NoteMarginMode mode, b32 *out_redraw) {
    if (!app || mode >= NOTE_MARGIN_COUNT) return;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3 && !v3->margin_pop_preview_active) {
        v3->margin_pop_saved_mode = app->wide_margin;
        v3->margin_pop_preview_active = 1;
    }
    if (app->wide_margin != mode) {
        app->wide_margin = mode;
        note_margin_invalidate(app);
        if (out_redraw) *out_redraw = 1;
    }
}

static void note_margin_pop_commit(NoteApp *app, NoteMarginMode mode, f64 now_sec) {
    if (!app || mode >= NOTE_MARGIN_COUNT) return;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) {
        v3->margin_pop_preview_active = 0;
        if (mode != NOTE_MARGIN_OFF) v3->last_active_margin = mode;
    }
    app->wide_margin = mode;
    note_margin_invalidate(app);
    note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_MARGIN);
    note_margin_set_mode_status(app, mode);
    note_app_mark_config_dirty(app, 0, now_sec);
    note_app_close_popover(app, 0);
}

static Rect note_margin_pop_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                      i32 win_w, i32 win_h, f32 z) {
    if (!app || !ca) return rect_make(0, 0, 0, 0);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad = ui_sc(z, NMG_POP_PAD_DP, NMG_POP_PAD_MIN);
    i32 row_h = ui_sc(z, NMG_POP_ROW_H_DP, NMG_POP_ROW_MIN_H);
    i32 ftr_h = ui_sc(z, NMG_POP_FTR_H_DP, NMG_POP_FTR_MIN_H);
    i32 chk_sz = ui_sc(z, NMG_POP_CHK_DP, NMG_POP_CHK_MIN);
    i32 tpad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    ArenaTemp scratch = scratch_begin(0, 0);
    i32 widest = 0;
    for (i32 i = 0; i < NOTE_MARGIN_COUNT; ++i) {
        Str lbl = note_margin_pop_option_label(app, scratch.arena, (NoteMarginMode)i);
        i32 tw = os_text_width(OS_FONT_BOLD, f12, lbl) + chk_sz + tpad * 2 + NMG_POP_EXTRA_PAD;
        if (tw > widest) widest = tw;
    }
    Str hint = note_tr(app, STR("Drag page edges to set custom width"));
    i32 hw = os_text_width(OS_FONT_REGULAR, f11, hint) + tpad * 2;
    if (hw > widest) widest = hw;
    scratch_end(scratch);

    i32 base_w = ui_sc(z, NMG_POP_W_DP, NMG_POP_MIN_W);
    i32 avail_w = i32_max(NMG_POP_MIN_W, win_w - NMG_POP_EDGE_PAD);
    i32 pw = i32_min(i32_max(base_w, widest + pad * 2), avail_w);
    i32 ph = NOTE_MARGIN_COUNT * row_h + NMG_POP_DIV_H + ftr_h + pad * 2;
    i32 nav_bot = ca->tabs_h + ca->tool_h;
    Rect anc = (ca->margin_btn.w > 0) ? ca->margin_btn : ca->settings_btn;
    return note_pop_anchor_below(anc, 1, pw, ph, nav_bot, win_w, win_h);
}

static void note_draw_margin_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    if (!ui || !ui->app || !puf) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;

    if (!app->menu_prev_valid) {
        app->menu_prev_mx = inp->mouse_x;
        app->menu_prev_my = inp->mouse_y;
        app->menu_prev_valid = 1;
    } else if (inp->mouse_x != app->menu_prev_mx || inp->mouse_y != app->menu_prev_my) {
        app->menu_prev_mx = inp->mouse_x;
        app->menu_prev_my = inp->mouse_y;
        app->pop_kbd_idx = IDX_NONE;
    }

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad = ui_sc(z, NMG_POP_PAD_DP, NMG_POP_PAD_MIN);
    i32 row_h = ui_sc(z, NMG_POP_ROW_H_DP, NMG_POP_ROW_MIN_H);
    i32 chk_sz = ui_sc(z, NMG_POP_CHK_DP, NMG_POP_CHK_MIN);
    i32 tpad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    NoteMarginMode committed = (v3 && v3->margin_pop_preview_active)
                                   ? v3->margin_pop_saved_mode
                                   : app->wide_margin;

    Rect inner = rect_pad(pop_rect, pad);
    i32 hovered_idx = IDX_NONE;
    i32 chosen = IDX_NONE;

    canvas_push_clip(c, inner);
    for (i32 i = 0; i < NOTE_MARGIN_COUNT; ++i) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        Str lbl = note_margin_pop_option_label(app, &app->frame, (NoteMarginMode)i);
        b32 is_cur = (committed == (NoteMarginMode)i) ? 1 : 0;
        b32 is_sel = (app->pop_kbd_idx >= 0) ? (app->pop_kbd_idx == i) : is_cur;
        UiBtnResult rres = ui_list_row(puf, rr, lbl, STR_EMPTY, f12, is_sel, pop_allow_click);
        if (is_cur) {
            Rect ck_r = rect_make(rr.x + rr.w - tpad - chk_sz,
                                  rr.y + (rr.h - chk_sz) / 2, chk_sz, chk_sz);
            Color ck_col = (is_sel && !rres.hovered) ? th->accent_fg : th->text;
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, ck_col);
        }
        if (rres.hovered) hovered_idx = i;
        if (rres.clicked) chosen = i;
    }

    note_pop_draw_divider(c, th, &inner);
    if (inner.h > 0 && inner.w > tpad * 2) {
        Str hint = note_tr(app, STR("Drag page edges to set custom width"));
        Str fit_hint = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11, hint, inner.w - tpad * 2);
        canvas_push_clip(c, inner);
        draw_text(c, OS_FONT_REGULAR, f11, inner.x + tpad,
                  inner.y + (inner.h - fm11.line_height) / 2, fit_hint, th->muted_text);
        canvas_pop_clip(c);
    }
    canvas_pop_clip(c);

    if (chosen >= 0 && chosen < NOTE_MARGIN_COUNT) {
        note_margin_pop_commit(app, (NoteMarginMode)chosen, ui->now_sec);
        *ui->f.needs_redraw = 1;
    } else if (hovered_idx >= 0 && app->pop_kbd_idx < 0) {
        note_margin_pop_preview(app, (NoteMarginMode)hovered_idx, ui->f.needs_redraw);
    } else if (app->pop_kbd_idx < 0 && v3 && v3->margin_pop_preview_active) {
        if (v3->margin_pop_saved_mode < NOTE_MARGIN_COUNT &&
            app->wide_margin != v3->margin_pop_saved_mode) {
            app->wide_margin = v3->margin_pop_saved_mode;
            note_margin_invalidate(app);
            *ui->f.needs_redraw = 1;
        }
        v3->margin_pop_preview_active = 0;
    }
}

static b32 note_margin_pop_handle_keys(NoteApp *app, const OS_Input *inp,
                                       f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_MARGIN) return 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    b32 consumed = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods & (u32)NMG_MOD_MASK;
        if (k == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 1);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (m != 0u) continue;
        if (k == OS_KEY_DOWN || k == OS_KEY_UP || k == OS_KEY_HOME || k == OS_KEY_END) {
            NoteMarginMode base = (v3 && v3->margin_pop_preview_active)
                                      ? v3->margin_pop_saved_mode
                                      : app->wide_margin;
            i32 cur = (app->pop_kbd_idx >= 0) ? app->pop_kbd_idx : (i32)base;
            i32 next = cur;
            if (k == OS_KEY_DOWN) next = (cur + 1) % NOTE_MARGIN_COUNT;
            else if (k == OS_KEY_UP) next = (cur + NOTE_MARGIN_COUNT - 1) % NOTE_MARGIN_COUNT;
            else if (k == OS_KEY_HOME) next = 0;
            else next = NOTE_MARGIN_COUNT - 1;
            app->pop_kbd_idx = next;
            app->menu_prev_mx = inp->mouse_x;
            app->menu_prev_my = inp->mouse_y;
            app->menu_prev_valid = 1;
            note_margin_pop_preview(app, (NoteMarginMode)next, out_redraw);
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
            NoteMarginMode committed = (v3 && v3->margin_pop_preview_active)
                                           ? v3->margin_pop_saved_mode
                                           : app->wide_margin;
            i32 pick = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < NOTE_MARGIN_COUNT)
                           ? app->pop_kbd_idx
                           : (i32)committed;
            note_margin_pop_commit(app, (NoteMarginMode)pick, now_sec);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return consumed;
}

#endif
