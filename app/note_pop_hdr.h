#pragma once

/*
 * app/note_pop_hdr.h — Window-Chrome-Style Full-Bleed Popup Header Bar (Pure C11).
 * Included by app/note_popovers.c before modal/popover headers.
 * Zero libc headers, zero OS headers, Win64 stack safe.
 */

enum {
    POP_HDR_MIN_H       = 22,
    POP_HDR_CLOSE_MIN_W = 24,
    POP_HDR_BTN_PAD_MIN = 8,
    POP_HDR_TITLE_PAD_M = 8,
    POP_HDR_ICON_MIN    = 8,
    POP_HDR_CLOSE_HEX   = 0xE81123u,
    POP_HDR_CLOSE_DN    = 0xC4101Eu,
    POP_HDR_CLOSE_FG    = 0xFFFFFFu,
    POP_NAV_NONE        = 0,
    POP_NAV_MOVED       = 1,
    POP_NAV_COMMIT      = 2,
    POP_NAV_ESCAPE      = 3,
};

static const f32 POP_HDR_H_DP        = 28.0f;
static const f32 POP_HDR_CLOSE_W_DP  = 32.0f;
static const f32 POP_HDR_BTN_PAD_DP  = 10.0f;
static const f32 POP_HDR_TITLE_PAD_D = 12.0f;
static const f32 POP_HDR_ICON_DP     = 10.0f;
static const f32 POP_HDR_STROKE_BIAS = 0.25f;
static const f32 POP_HDR_CLOSE_THICK = 1.25f;
static const f32 POP_HDR_HALF        = 0.5f;

static i32 note_pop_hdr_height(f32 z) {
    return ui_sc(z, POP_HDR_H_DP, POP_HDR_MIN_H);
}

static i32 note_pop_clamp_above_status(i32 h, const ChromeAnchors *ca, i32 pop_top,
                                       i32 win_h, i32 bot_pad) {
    i32 bot_y = (ca && ca->status_h > 0 && ca->status_rect.y > 0)
                    ? ca->status_rect.y
                    : (win_h - (ca ? ca->status_h : 0));
    i32 lim = bot_y - pop_top - bot_pad;
    if (lim <= 0) return h;
    return i32_min(h, i32_max(POP_MIN_CLAMP_H, lim));
}

static void note_pop_step_scroll_ex(NoteUi *ui, Rect hit_r, f32 tot_h, f32 view_h,
                                    f32 wheel_dp, b32 allow_wheel, ScrollState *sc) {
    NoteApp *app = ui->app;
    f32 max_s = f32_max(0.0f, tot_h - view_h);
    (void)ui_scroll_wheel_step(sc, ui->f.inp, hit_r, max_s, wheel_dp * ui->f.scale,
                               note_effective_scroll_speed(app), ui->f.dt, app->scroll_smooth,
                               allow_wheel, &app->animating, ui->f.needs_redraw);
}

static void note_pop_step_scroll(NoteUi *ui, Rect list_r, f32 tot_h, ScrollState *sc) {
    note_pop_step_scroll_ex(ui, list_r, tot_h, (f32)list_r.h, POP_WHEEL_STEP_DP, 1, sc);
}

static i32 note_pop_step_kbd_idx(i32 cur, i32 delta, i32 count) {
    if (count <= 0) return IDX_NONE;
    if (cur < 0 || cur >= count) return (delta > 0) ? 0 : (count - 1);
    return (cur + delta + count) % count;
}

static void note_pop_scroll_to_idx(ScrollState *sc, i32 idx, i32 total_rows,
                                   i32 row_h, i32 view_h, b32 smooth) {
    if (!sc || idx < 0 || total_rows <= 0 || row_h <= 0 || view_h <= 0) return;
    f32 tot_h = (f32)(total_rows * row_h);
    f32 max_s = f32_max(0.0f, tot_h - (f32)view_h);
    f32 row_top = (f32)(idx * row_h);
    f32 row_bot = row_top + (f32)row_h;
    f32 cur = sc->target_y;
    if (row_top < cur) {
        smooth_scroll_jump(sc, row_top, max_s, smooth);
    } else if (row_bot > cur + (f32)view_h) {
        smooth_scroll_jump(sc, row_bot - (f32)view_h, max_s, smooth);
    }
}

static b32 note_pop_split_sb(Rect *inner, f32 tot_h, i32 sb_w, Rect *out_sb) {
    mem_zero(out_sb, sizeof(*out_sb));
    if (tot_h <= (f32)inner->h + 1.0f) return 0;
    *out_sb = rect_cut_right(inner, sb_w);
    (void)rect_cut_right(inner, 2);
    return 1;
}

static b32 note_pop_begin_scroll_list(NoteUi *ui, const UiFrame *puf, Rect *io_inner, f32 tot_h,
                                      i32 sb_w, b32 pop_allow_click, ScrollState *sc,
                                      Rect *out_sb, b32 *out_need_sb, UiFrame *out_list_f) {
    Rect wheel_r = *io_inner;
    *out_need_sb = note_pop_split_sb(io_inner, tot_h, sb_w, out_sb);
    if (io_inner->w < 1 || io_inner->h < 1) return 0;
    note_pop_step_scroll_ex(ui, wheel_r, tot_h, (f32)io_inner->h, POP_WHEEL_STEP_DP, pop_allow_click, sc);
    *out_list_f = *puf;
    out_list_f->allow_input = pop_allow_click &&
                              ui_region_contains(*io_inner, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
    return 1;
}

typedef struct {
    b32 focused_click;
    b32 cleared;
} NotePopSearchRes;

static NotePopSearchRes note_pop_draw_search_box(NoteUi *ui, UiFrame *puf, ChromeAnchors *ca,
                                                 Rect search_r, TextBox *tb, Str placeholder,
                                                 NoteFocusKind focus_kind, b32 is_focused,
                                                 i32 clear_gap, b32 flat_clear,
                                                 ScrollState *reset_scroll) {
    NotePopSearchRes res = {0};
    NoteApp *app = ui->app;
    Rect clr_r = {0};
    if (tb->len > 0 && search_r.w > search_r.h * 2) {
        clr_r = rect_cut_right(&search_r, search_r.h);
        if (clear_gap > 0) (void)rect_cut_right(&search_r, clear_gap);
    }
    if (ui_textbox(puf, search_r, tb, placeholder, is_focused)) {
        app->focus = focus_kind;
        if (ca) ca->textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
        res.focused_click = 1;
    }
    if (clr_r.w > 0 && ui_icon_button(puf, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, flat_clear).clicked) {
        textbox_clear(tb);
        if (reset_scroll) mem_zero(reset_scroll, sizeof(*reset_scroll));
        app->focus = focus_kind;
        if (ca) ca->textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
        res.cleared = 1;
    }
    return res;
}

static i32 note_pop_list_nav_key(NoteApp *app, OS_Key k, i32 count, ScrollState *sc,
                                 i32 row_h, i32 view_h, b32 handle_esc, b32 *out_redraw) {
    if (handle_esc && k == OS_KEY_ESCAPE) {
        if (out_redraw) *out_redraw = 1;
        return POP_NAV_ESCAPE;
    }
    if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
        if (count > 0) {
            app->pop_kbd_idx = note_pop_step_kbd_idx(app->pop_kbd_idx,
                                                     (k == OS_KEY_DOWN) ? 1 : -1, count);
            if (sc && row_h > 0 && view_h > 0) {
                note_pop_scroll_to_idx(sc, app->pop_kbd_idx, count,
                                       row_h, view_h, app->scroll_smooth);
            }
            if (out_redraw) *out_redraw = 1;
        }
        return POP_NAV_MOVED;
    }
    if (k == OS_KEY_RETURN) return POP_NAV_COMMIT;
    return POP_NAV_NONE;
}

static void note_pop_draw_divider(SwCanvas *c, const ThemePalette *th, Rect *inner) {
    Rect div_r = rect_cut_top(inner, CPOP_DIV_H);
    draw_rect_fill(c, rect_make(div_r.x + CPOP_DIV_PAD, div_r.y + CPOP_DIV_PAD,
                                i32_max(0, div_r.w - CPOP_DIV_PAD * 2), 1), th->bar_border);
}

static inline UiBtnResult note_pop_check_row(const UiFrame *puf, const ThemePalette *th, Rect rr,
                                             Str lbl, i32 f12, i32 tpad, i32 chk_sz,
                                             b32 is_cur, b32 is_sel, b32 allow_click) {
    UiBtnResult rres = ui_list_row(puf, rr, lbl, STR_EMPTY, f12, is_sel, allow_click);
    if (is_cur) {
        Rect ck_r = rect_make(rr.x + rr.w - tpad - chk_sz,
                              rr.y + (rr.h - chk_sz) / 2, chk_sz, chk_sz);
        Color ck_col = (is_sel && !rres.hovered) ? th->accent_fg : th->text;
        draw_icon_aa(puf->c, ck_r, DRAW_ICON_CHECK, ck_col);
    }
    return rres;
}

static inline b32 note_pop_scroll_key(OS_Key k, ScrollState *sc, f32 step, f32 page,
                                      f32 max_s, b32 smooth) {
    if (!sc) return 0;
    f32 tgt = sc->target_y;
    switch (k) {
        case OS_KEY_UP:        tgt -= step; break;
        case OS_KEY_DOWN:      tgt += step; break;
        case OS_KEY_PAGE_UP:   tgt -= page; break;
        case OS_KEY_PAGE_DOWN: tgt += page; break;
        case OS_KEY_HOME:      tgt = 0.0f;  break;
        case OS_KEY_END:       tgt = max_s; break;
        default:               return 0;
    }
    smooth_scroll_jump(sc, tgt, max_s, smooth);
    return 1;
}

static inline void note_pop_fast_paint_finish(NoteApp *app, Rect pop_rect,
                                              b32 invalidate, b32 *needs_redraw) {
    if (!app) return;
    if (invalidate) {
        app->pop_fast_paint.valid = 0;
        app->present_rect_count = 0;
        if (needs_redraw) *needs_redraw = 1;
    } else {
        app->hover_tooltip.hover_hash = 0;
        app->hover_tooltip.hover_since_sec = 0.0;
        app->hover_tooltip.visible_now = 0;
        app->present_rects[0] = (OS_Rect){ pop_rect.x, pop_rect.y, pop_rect.w, pop_rect.h };
        app->present_rect_count = 1;
    }
}

static Rect note_pop_hdr_begin(SwCanvas *c, const ThemePalette *th, Rect pop_rect,
                               f32 z, Rect *out_body) {
    Rect client = rect_pad(pop_rect, 1);
    i32 hdr_h = note_pop_hdr_height(z);
    Rect hdr = rect_cut_top(&client, hdr_h);
    draw_rect_fill(c, hdr, th->tab_bg);
    draw_rect_fill(c, rect_cut_top(&client, 1), th->bar_border);
    if (out_body) *out_body = client;
    return hdr;
}

static b32 note_pop_hdr_close(const UiFrame *puf, const ThemePalette *th, Rect *hdr) {
    i32 cw = i32_max(hdr->h, ui_sc(puf->scale, POP_HDR_CLOSE_W_DP, POP_HDR_CLOSE_MIN_W));
    if (hdr->w < cw) return 0;
    Rect cr = rect_cut_right(hdr, cw);
    b32 hot = note_win_btn_begin(puf->c, puf->inp, puf->allow_input, STR("close"), cr);
    b32 pressed = (hot && puf->inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    b32 clicked = 0;

    if (hot) {
        if (puf->cursor) *puf->cursor = OS_CURSOR_HAND;
        draw_rect_fill(puf->c, cr, rgb_hex(pressed ? POP_HDR_CLOSE_DN : POP_HDR_CLOSE_HEX));
        if (puf->inp->btn_pressed[OS_MBTN_LEFT]) clicked = 1;
    } else {
        draw_rect_fill(puf->c, rect_make(cr.x, cr.y, 1, cr.h), th->bar_border);
    }

    Color fg = hot ? rgb_hex(POP_HDR_CLOSE_FG) : th->text;
    f32 z = puf->scale;
    i32 icon_sz = ui_sc(z, POP_HDR_ICON_DP, POP_HDR_ICON_MIN);
    i32 stroke = i32_max(1, (i32)(z + POP_HDR_STROKE_BIAS));
    i32 cx = cr.x + cr.w / 2;
    i32 cy = cr.y + cr.h / 2;
    i32 half = icon_sz / 2;
    f32 x0 = (f32)(cx - half) + POP_HDR_HALF;
    f32 y0 = (f32)(cy - half) + POP_HDR_HALF;
    f32 x1 = (f32)(cx - half + icon_sz - 1) + POP_HDR_HALF;
    f32 y1 = (f32)(cy - half + icon_sz - 1) + POP_HDR_HALF;
    f32 lth = f32_max(POP_HDR_CLOSE_THICK, (f32)stroke);
    draw_line_aa(puf->c, x0, y0, x1, y1, lth, fg);
    draw_line_aa(puf->c, x1, y0, x0, y1, lth, fg);

    note_win_btn_end(puf->c);
    return clicked;
}

static b32 note_pop_hdr_btn(const UiFrame *puf, const ThemePalette *th, Rect *hdr,
                            Str lbl, i32 font_px, b32 enabled, i32 min_title_w) {
    i32 pad_x = ui_sc(puf->scale, POP_HDR_BTN_PAD_DP, POP_HDR_BTN_PAD_MIN);
    i32 bw = os_text_width(OS_FONT_REGULAR, font_px, lbl) + pad_x * 2;
    if (hdr->w < bw + min_title_w) return 0;
    Rect br = rect_cut_right(hdr, bw);
    UiBtnResult res = ui_button(puf, br, lbl, font_px, enabled, 0, 0, 1);
    if (!res.hovered) {
        draw_rect_fill(puf->c, rect_make(br.x, br.y, 1, br.h), th->bar_border);
    }
    return res.clicked;
}

static void note_pop_hdr_title(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                               Rect hdr, f32 z, i32 font_px, Str title) {
    i32 pad_x = ui_sc(z, POP_HDR_TITLE_PAD_D, POP_HDR_TITLE_PAD_M);
    Rect tr = rect_pad_xy(hdr, pad_x, 0);
    if (tr.w <= 0) return;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, font_px);
    Str fit = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, font_px, title, tr.w);
    draw_text(c, OS_FONT_BOLD, font_px, tr.x, tr.y + (tr.h - fm.line_height) / 2, fit, th->text);
}

static b32 note_pop_fast_paint_supported(NotePopoverKind kind) {
    if (kind == POP_KEYBINDS || kind == POP_CHANGELOG || kind == POP_HELP ||
        kind == POP_SETTINGS || kind == POP_PALETTE || kind == POP_THEME_STUDIO ||
        kind == POP_UPDATER || kind == POP_COMPARE || kind == POP_LANG ||
        kind == POP_EOL || kind == POP_INDENT || kind == POP_MODE ||
        kind == POP_MARGIN || kind == POP_CONTEXT) return 1;
    return (kind == POP_MENU_FILE || kind == POP_MENU_EDIT || kind == POP_MENU_VIEW ||
            kind == POP_TOOLS || kind == POP_MENU_HELP) ? 1 : 0;
}

static b32 note_pop_fast_paint_allows_keys(NotePopoverKind kind) {
    return (kind == POP_PALETTE || kind == POP_KEYBINDS || kind == POP_THEME_STUDIO ||
            kind == POP_SETTINGS || kind == POP_UPDATER || kind == POP_CHANGELOG) ? 1 : 0;
}

static void note_pop_fast_paint_capture_kind(NoteApp *app, const OS_Input *inp, const SwCanvas *c,
                                             NotePopoverKind kind, Rect pop_rect, b32 hit_tooltip) {
    if (!app) return;
    NotePopFastPaint *pfp = &app->pop_fast_paint;
    mem_zero(pfp, sizeof(*pfp));
    if (!inp || !c || hit_tooltip || inp->drag_hovering || note_kbd_assign_is_open(app)) return;
    if (!note_pop_fast_paint_supported(kind)) return;
    if (kind == POP_SETTINGS && (app->settings_sub_open != SETTINGS_SUB_NONE ||
                                 app->preview_kind != PREVIEW_NONE ||
                                 app->font_preview_due_sec > 0.0 || app->settings_show_diag)) return;
    if (pop_rect.w <= 0 || pop_rect.h <= 0) return;
    pfp->valid            = 1;
    pfp->popover          = kind;
    pfp->win_w            = c->w;
    pfp->win_h            = c->h;
    pfp->theme_id         = app->theme_id;
    pfp->dpi_scale        = app->dpi_scale;
    pfp->zoom             = app->zoom;
    pfp->font_render_mode = app->font_render_mode;
    pfp->focused          = inp->focused;
    pfp->had_status_msg   = app->status_msg[0] ? 1 : 0;
    pfp->updater_stage    = app->updater.stage;
    pfp->had_save_toast   = app->save_toast.active ? 1 : 0;
    pfp->pop_rect         = pop_rect;
}

static void note_pop_fast_paint_capture(NoteApp *app, const OS_Input *inp, const SwCanvas *c,
                                        Rect pop_rect, b32 hit_tooltip) {
    if (!app) return;
    if (!note_pop_fast_paint_supported(app->popover) || app->popover == POP_HELP) {
        mem_zero(&app->pop_fast_paint, sizeof(app->pop_fast_paint));
        return;
    }
    note_pop_fast_paint_capture_kind(app, inp, c, app->popover, pop_rect, hit_tooltip);
}

static b32 note_pop_fast_paint_match(const NoteApp *app, const OS_Input *inp,
                                     const SwCanvas *c, NotePopoverKind expected, Rect pop_rect) {
#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
    if (c && c->verify) return 0;
#endif
    const NotePopFastPaint *pfp = &app->pop_fast_paint;
    if (!pfp->valid || !os_window_fb_preserved() || inp->exposed || note_kbd_assign_is_open(app)) return 0;
    if (inp->ime_active || inp->ime_changed || inp->drag_hovering) return 0;
    if (pfp->popover != expected) return 0;
    if (c->w != pfp->win_w || c->h != pfp->win_h) return 0;
    if (app->theme_id != pfp->theme_id || app->dpi_scale != pfp->dpi_scale ||
        app->zoom != pfp->zoom || app->font_render_mode != pfp->font_render_mode) return 0;
    if (inp->focused != pfp->focused || app->updater.stage != pfp->updater_stage) return 0;
    if (app->save_toast.active || pfp->had_save_toast != (app->save_toast.active ? 1 : 0)) return 0;
    if (app->status_msg[0] || pfp->had_status_msg || app->hover_tooltip.visible_now) return 0;
    if (!note_pop_fast_paint_allows_keys(expected)) {
        if (inp->key_count > 0 || inp->text_len > 0) return 0;
    } else {
        for (isize ki = 0; ki < inp->key_count; ++ki) {
            if (inp->keys[ki].key == OS_KEY_ESCAPE || inp->keys[ki].key == OS_KEY_RETURN) return 0;
        }
    }
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        if (inp->btn_pressed[i] || inp->btn_released[i]) return 0;
    }
    if (pop_rect.x != pfp->pop_rect.x || pop_rect.y != pfp->pop_rect.y ||
        pop_rect.w != pfp->pop_rect.w || pop_rect.h != pfp->pop_rect.h) return 0;
    return 1;
}

static b32 note_pop_fast_paint_eligible(const NoteApp *app, const OS_Input *inp,
                                        const SwCanvas *c, Rect pop_rect) {
    if (!app || note_kbd_assign_is_open(app)) return 0;
    if (!note_pop_fast_paint_supported(app->popover) || app->popover == POP_HELP) return 0;
    if ((app->popover == POP_MENU_FILE || app->popover == POP_MENU_EDIT ||
         app->popover == POP_MENU_VIEW || app->popover == POP_TOOLS ||
         app->popover == POP_MENU_HELP) &&
        inp && !ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y)) {
        return 0;
    }
    if (app->popover == POP_SETTINGS && (app->settings_sub_open != SETTINGS_SUB_NONE ||
                                         app->preview_kind != PREVIEW_NONE ||
                                         app->font_preview_due_sec > 0.0 || app->settings_show_diag)) return 0;
    return note_pop_fast_paint_match(app, inp, c, app->popover, pop_rect);
}
