#pragma once

/* app/note_tab_bar.h — Tab strip rendering, overflow & drag chrome (included by note_chrome.h). */

static b32 note_tab_is_pinned(const NoteTab *nt) {
    if (!nt || !nt->v3_ext) return 0;
    return ((const NoteTabV3Ext *)nt->v3_ext)->pinned ? 1 : 0;
}

typedef struct {
    const char *base_title;
    b32         is_pin;
    b32         is_miss;
    b32         is_dirty;
    b32         has_dot;
} NoteTabChromeMeta;

static NoteTabChromeMeta note_tab_chrome_meta(const NoteApp *app, const NoteTab *nt) {
    NoteTabChromeMeta m;
    m.base_title = nt->display_title[0]
                       ? nt->display_title
                       : (nt->is_diff ? note_tr_c(app, "Diff") : note_tr_c(app, "Scratch"));
    m.is_pin = note_tab_is_pinned(nt);
    m.is_miss = (!nt->is_diff && nt->missing_file) ? 1 : 0;
    m.is_dirty = (!nt->is_diff && !nt->is_scratch &&
                  (nt->doc.dirty || note_sqlite_pending_count(nt) > 0)) ? 1 : 0;
    m.has_dot = (m.is_dirty || nt->is_diff || m.is_miss) ? 1 : 0;
    return m;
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
        TLIST_SHAD_LAY   = 3,
        TLIST_SHAD_A     = 48,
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
    i32 bot_lim = (ca && ca->status_h > 0 && ca->status_rect.y > 0) ? ca->status_rect.y : c->h;
    i32 pop_h = i32_min(pad * 2 + i32_max(1, vis_rows) * row_h, i32_max(row_h + pad * 2, bot_lim - (anchor_r.y + anchor_r.h) - pad));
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
    b32 allow_click = (ui->f.allow_input && (!ca || !ca->clicked_chrome_toggle)) ? 1 : 0;
    if (allow_click && (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) &&
        !ui_region_contains(pr, inp->mouse_x, inp->mouse_y)) {
        v3->tab_list_open = 0;
        *ui->f.needs_redraw = 1;
        return;
    }

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("tab_list_popup"), pr, UI_WF_NONE);
    draw_soft_shadow(c, pr, TLIST_SHAD_LAY, TLIST_SHAD_A);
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
        NoteTabChromeMeta meta = note_tab_chrome_meta(app, nt);
        b32 is_act = (ti == app->active_tab);

        Rect xr = rect_make(rr.x + rr.w - close_w, rr.y, close_w, rr.h);
        b32 show_x = (!meta.is_pin && rr.w > close_w * 2) ? 1 : 0;
        b32 rhot = ui->f.allow_input && ui_region_contains(rr, inp->mouse_x, inp->mouse_y);
        b32 xhot = show_x && ui->f.allow_input && ui_region_contains(xr, inp->mouse_x, inp->mouse_y);

        if (is_act) draw_rect_fill(c, rr, th->accent_bg);
        else if (rhot) draw_rect_fill(c, rr, th->hover_bg);

        if (xhot && allow_click && inp->btn_pressed[OS_MBTN_LEFT]) {
            close_idx = ti;
        } else if (rhot && allow_click && inp->btn_pressed[OS_MBTN_LEFT]) {
            switch_idx = ti;
        }

        Color fg = is_act ? th->accent_fg : (meta.is_miss ? chrome_warn_amber(th) : th->text);
        i32 tx = rr.x + pad;
        i32 ty = rr.y + (rr.h - fm12.line_height) / 2;
        if (meta.is_pin) {
            draw_text(c, OS_FONT_BOLD, f12, tx, ty, STR("* "), fg);
            tx += os_text_width(OS_FONT_BOLD, f12, STR("* "));
        } else if (meta.is_dirty) {
            draw_text(c, OS_FONT_BOLD, f12, tx, ty, STR("\xE2\x80\xA2 "), fg);
            tx += os_text_width(OS_FONT_BOLD, f12, STR("\xE2\x80\xA2 "));
        }
        draw_text(c, is_act ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, tx, ty, str_from_cstr(meta.base_title), fg);
        if (show_x) {
            Color xcol = xhot ? th->danger_fg : (is_act ? th->accent_fg : th->muted_text);
            ui_draw_icon_centered(c, xr, DRAW_ICON_CLOSE, xcol, UI_ICON_RATIO);
        }
    }
    canvas_pop_clip(c);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    if (close_idx >= 0) {
        note_app_close_tab(app, close_idx, 0);
        *ui->f.needs_redraw = 1;
    } else if (switch_idx >= 0) {
        if (note_app_switch_tab(app, switch_idx, ui->now_sec)) *ui->f.needs_redraw = 1;
        v3->tab_list_open = 0;
        *ui->f.needs_redraw = 1;
    }
}

typedef struct {
    i32   tabs_h;
    i32   f12;
    i32   lh12;
    i32   gap_s;
    i32   gap_m;
    i32   tab_x_w;
    i32   close_always_w;
    f32   dot_r;
    i32   dot_d;
    Color dirty_dot_col;
    Color warn_col;
    b32   drag_vis;
} TabDrawCtx;

static void draw_tab_bar_item(NoteUi *ui, ChromeAnchors *ca, const TabDrawCtx *tc,
                              i32 ti, Str tlabel, Rect tr, Rect clip_r,
                              i32 *io_close_idx, i32 *io_switch_idx) {
    enum { NC_PIN_MARK_W = 2, NC_PIN_MARK_H = 6, NC_PIN_MARK_HALF = 3, NC_MISS_ACT_A = 44, NC_MISS_INACT_A = 28 };
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    const NoteTab *nt = &app->tabs[ti];
    NoteTabChromeMeta meta = note_tab_chrome_meta(app, nt);
    const char *base_t = meta.base_title;
    b32 is_miss = meta.is_miss;
    b32 has_dot = meta.has_dot;
    b32 is_pin = meta.is_pin;

    if (tr.x + tr.w <= clip_r.x || tr.x >= clip_r.x + clip_r.w) return;

    const NoteAppV3State *v3_anim = note_app_v3_get(app);
    i32 anim_dx = v3_anim ? (i32)v3_anim->tab_anim_off_x[ti] : 0;
    Rect dtr = rect_make(tr.x + anim_dx, tr.y, tr.w, tr.h);
    Rect hit_tr = rect_intersect(dtr, clip_r);
    if (hit_tr.w <= 0 || hit_tr.h <= 0) return;

    b32 is_act = (ti == app->active_tab);
    b32 is_drag_src = (tc->drag_vis && ti == tab_h_to_idx0(app->dragging_tab));

    b32 compact = (dtr.w < tc->close_always_w) ? 1 : 0;
    i32 pad_x = compact ? tc->gap_s : tc->gap_m;
    i32 close_w = compact ? i32_min(tc->tab_x_w, dtr.w / 2) : tc->tab_x_w;
    Rect xr = rect_make(dtr.x + dtr.w - close_w, dtr.y, close_w, i32_max(1, dtr.h - 1));
    b32 show_close = 0;
    if (!is_pin) {
        if (!compact && dtr.w >= tc->tab_x_w * 2) show_close = 1;
        else if (is_act && dtr.w >= close_w + pad_x * 2) show_close = 1;
    }
    Rect hit_xr = show_close ? rect_intersect(xr, clip_r) : rect_make(0, 0, 0, 0);
    b32 close_vis = (show_close && hit_xr.w >= NC_MIN_TAB_XW / 2 && hit_xr.h > 0) ? 1 : 0;

    b32 thot = note_tab_begin(c, inp, ui->f.allow_input, tlabel, hit_tr);
    b32 xhot = close_vis && ui->f.allow_input && ui_region_contains(hit_xr, inp->mouse_x, inp->mouse_y);
    if (thot && !xhot && app->tab_drag_state == TAB_DRAG_IDLE && app->popover == POP_NONE) {
        if (is_miss) {
            Str mtip = str_fmt(&app->frame, "Missing file: %s (auto-reloads when restored)",
                               nt->path[0] ? nt->path : base_t);
            chrome_set_tooltip(ui, ca, hit_tr, mtip, 1);
        } else if (nt->is_diff) {
            chrome_set_tooltip(ui, ca, hit_tr, tlabel, 1);
        } else {
            app->tab_hover_hit_frame = 1;
            app->tab_hover_rect = hit_tr;
            if (tab_h_to_idx0(app->tab_hover) != ti) {
                app->tab_hover = tab_h_from_idx0(ti);
                app->tab_hover_since_sec = ui->now_sec;
            }
        }
    }

    Rect vis_tr = rect_get_top(dtr, i32_max(1, dtr.h - 1));
    draw_rect_fill(c, vis_tr, is_drag_src ? th->input_bg : (is_act ? th->bar_bg : th->tab_bg));
    if (is_miss && !is_drag_src) {
        draw_rect_fill(c, vis_tr, rgba(tc->warn_col.r, tc->warn_col.g, tc->warn_col.b,
                                       is_act ? (u8)NC_MISS_ACT_A : (u8)NC_MISS_INACT_A));
    }
    if (thot && !is_act && !is_drag_src) draw_rect_fill(c, vis_tr, th->hover_bg);
    draw_rect_fill(c, rect_get_right(dtr, 1), th->bar_border);
    if (is_act && !is_drag_src) {
        draw_rect_fill(c, rect_make(dtr.x, tc->tabs_h - 1, i32_max(1, dtr.w - 1), 1), th->bar_bg);
        draw_rect_fill(c, rect_make(dtr.x, 0, i32_max(1, dtr.w - 1), NC_TAB_STRIPE_H),
                       is_miss ? tc->warn_col : th->accent_bg);
    } else if (is_miss && !is_drag_src) {
        draw_rect_fill(c, rect_make(dtr.x, 0, i32_max(1, dtr.w - 1), NC_TAB_STRIPE_H), tc->warn_col);
    }

    if (xhot) {
        *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) *io_close_idx = ti;
    } else if (thot) {
        *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_MIDDLE]) *io_close_idx = ti;
        else if (inp->btn_pressed[OS_MBTN_LEFT]) {
            *io_switch_idx = ti;
            note_tab_drag_begin(app, ti, inp->mouse_x, inp->mouse_y, tr.x);
        }
    }
    if (ui_region_contains(hit_tr, inp->mouse_x, inp->mouse_y) && ui->f.allow_input &&
        inp->btn_pressed[OS_MBTN_RIGHT] && app->tab_drag_state == TAB_DRAG_IDLE) {
        note_app_open_context_menu(app, CTX_TAB, inp->mouse_x, inp->mouse_y, ti);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 tab_ty = dtr.y + (dtr.h - tc->lh12) / 2;
    i32 close_pad = compact ? 0 : pad_x;
    i32 content_r = dtr.x + dtr.w - (show_close ? (close_w + close_pad) : pad_x);
    i32 text_x = dtr.x + pad_x;
    if (has_dot && text_x + tc->dot_d <= content_r) {
        Color dcol = is_miss ? tc->warn_col : (nt->is_diff ? th->accent_bg : tc->dirty_dot_col);
        if (is_drag_src) dcol.a = NC_DRAG_DIM_A;
        else if (nt->is_diff && !is_act) dcol.a = NC_WIN_UNFOCUSED_A;
        canvas_push_clip(c, rect_make(text_x, dtr.y, i32_max(0, content_r - text_x), i32_max(1, dtr.h - 1)));
        draw_circle_aa(c, (f32)text_x + tc->dot_r, (f32)dtr.y + (f32)(dtr.h - 1) * NC_HALF_F32,
                       tc->dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
        canvas_pop_clip(c);
        text_x += tc->dot_d + pad_x;
    }
    if (is_pin && text_x + tc->gap_m <= content_r) {
        draw_rect_fill(c, rect_make(dtr.x + NC_PIN_MARK_W, dtr.y + dtr.h / 2 - NC_PIN_MARK_HALF,
                                    NC_PIN_MARK_W, NC_PIN_MARK_H), th->accent_bg);
        text_x += NC_PIN_MARK_W;
    }
    i32 clip_w = i32_max(0, content_r - text_x);
    if (clip_w > 0) {
        canvas_push_clip(c, rect_make(text_x, dtr.y, clip_w, dtr.h));
        Color title_col = is_miss ? tc->warn_col : (is_act ? th->text : th->muted_text);
        if (is_drag_src) title_col.a = NC_DRAG_DIM_A;
        else if (is_miss && !is_act) title_col.a = NC_WIN_UNFOCUSED_A;
        draw_text(c, is_act ? OS_FONT_BOLD : OS_FONT_REGULAR, tc->f12, text_x, tab_ty, tlabel, title_col);
        canvas_pop_clip(c);
    }

    if (close_vis) {
        Color x_col = xhot ? th->danger_fg : th->muted_text;
        if (is_drag_src) x_col.a = NC_DRAG_DIM_A;
        (void)note_tab_close_hit(c, inp, ui->f.allow_input, hit_xr);
        Rect xvis = rect_make(xr.x, xr.y, i32_max(1, xr.w - 1), xr.h);
        if (xhot && !is_drag_src) draw_rect_fill(c, xvis, th->hover_bg);
        ui_draw_icon_centered(c, xvis, DRAW_ICON_CLOSE, x_col, UI_ICON_RATIO);
        note_tab_close_end(c);
    }
    note_tab_end(c);
}

static void draw_tab_bar_strip(NoteUi *ui, ChromeAnchors *ca, const TabDrawCtx *tc,
                               Rect strip, i32 scroll_x, b32 want_pinned,
                               const i32 *tab_widths, const Str *tab_labels,
                               i32 *io_close_idx, i32 *io_switch_idx) {
    if (strip.w <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    i32 cur_x = strip.x - scroll_x;
    canvas_push_clip(c, strip);
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        if (note_tab_is_pinned(&app->tabs[ti]) != want_pinned) continue;
        i32 tw = tab_widths[ti];
        Rect tr = rect_make(cur_x, strip.y, tw, strip.h);
        cur_x += tw;
        ca->tab_rects[ti] = tr;
        draw_tab_bar_item(ui, ca, tc, ti, tab_labels[ti], tr, strip, io_close_idx, io_switch_idx);
    }
    canvas_pop_clip(c);
}

static void draw_tab_bar_workspace_btn(NoteUi *ui, ChromeAnchors *ca, NoteAppV3State *v3,
                                       Rect *io_bar, i32 tabs_h, i32 f12, i32 lh12, f32 z,
                                       f32 dot_r, i32 dot_d) {
    enum {
        NC_WS_MIN_BAR_W   = 260,
        NC_WS_LBL_BAR_W   = 880,
        NC_WS_LBL_MAX_TAB = 6,
        NC_WS_MAX_NAME_DP = 132,
        NC_WS_MAX_DIV     = 4,
        NC_WS_CHEV_MIN    = 8,
        NC_WS_GRID_MIN    = 9,
        NC_WS_PAD_MIN     = 5,
        NC_WS_GAP_MIN     = 3,
    };
    static const f32 NC_WS_CHEV_DP = 9.0f;
    static const f32 NC_WS_GRID_DP = 10.0f;
    static const f32 NC_WS_PAD_DP  = 6.0f;
    static const f32 NC_WS_GAP_DP  = 4.0f;

    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    if (v3) v3->session_btn_rect = rect_make(0, 0, 0, 0);
    if (!io_bar || io_bar->w < NC_WS_MIN_BAR_W) return;

    i32 pad_x = ui_sc(z, NC_WS_PAD_DP, NC_WS_PAD_MIN);
    i32 gap_x = ui_sc(z, NC_WS_GAP_DP, NC_WS_GAP_MIN);
    i32 chev_sz = ui_sc(z, NC_WS_CHEV_DP, NC_WS_CHEV_MIN);
    i32 grid_sz = ui_sc(z, NC_WS_GRID_DP, NC_WS_GRID_MIN);

    b32 has_active = (app->active_session_name[0] != 0) ? 1 : 0;
    b32 show_lbl = (has_active ||
                    (app->tab_count <= NC_WS_LBL_MAX_TAB &&
                     c->w >= ui_sc(z, (f32)NC_WS_LBL_BAR_W, NC_WS_LBL_BAR_W))) ? 1 : 0;
    Str raw_lbl = has_active ? str_from_cstr(app->active_session_name) : note_tr(app, STR("Sessions"));
    OS_FontStyle fst = has_active ? OS_FONT_BOLD : OS_FONT_REGULAR;

    i32 lead_w = has_active ? dot_d : grid_sz;
    i32 max_w = i32_min(ui_sc(z, (f32)NC_WS_MAX_NAME_DP, NC_WS_MAX_NAME_DP),
                        i32_max(pad_x * 2 + lead_w + gap_x + chev_sz, io_bar->w / NC_WS_MAX_DIV));
    i32 lbl_w = show_lbl ? os_text_width(fst, f12, raw_lbl) : 0;
    i32 want_w = pad_x * 2 + lead_w + (show_lbl ? (gap_x + lbl_w) : 0) + gap_x + chev_sz;
    i32 btn_w = i32_clamp(pad_x * 2 + lead_w + gap_x + chev_sz, want_w, i32_max(pad_x * 2 + lead_w + gap_x + chev_sz, max_w));
    if (btn_w >= io_bar->w) return;

    Rect slot = rect_cut_left(io_bar, btn_w);
    Rect vis_r = rect_make(slot.x, slot.y, i32_max(1, slot.w - 1), i32_max(1, tabs_h - 1));
    if (v3) v3->session_btn_rect = slot;

    b32 is_open = (app->popover == POP_SESSIONS_QUICK || app->popover == POP_SESSIONS) ? 1 : 0;
    UiBtnResult res = ui_button(&ui->f, vis_r, STR_EMPTY, f12, 1, is_open, 0, 1);
    draw_rect_fill(c, rect_get_right(slot, 1), th->bar_border);
    if (is_open && vis_r.w > 2) {
        draw_rect_fill(c, rect_get_bottom(vis_r, NC_TAB_STRIPE_H), th->accent_bg);
    }

    Color fg = (is_open || has_active) ? th->text : th->muted_text;
    i32 lx = vis_r.x + pad_x;
    i32 rx = vis_r.x + vis_r.w - pad_x;

    canvas_push_clip(c, vis_r);
    if (has_active) {
        Color dcol = th->accent_bg;
        draw_circle_aa(c, (f32)lx + dot_r, (f32)vis_r.y + (f32)vis_r.h * NC_HALF_F32,
                       dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
        lx += dot_d + gap_x;
    } else {
        i32 gsq = i32_max(2, (grid_sz - 2) / 2);
        i32 gtot = gsq * 2 + 2;
        i32 gx = lx;
        i32 gy = vis_r.y + (vis_r.h - gtot) / 2;
        draw_rect_fill(c, rect_make(gx, gy, gsq, gsq), fg);
        draw_rect_fill(c, rect_make(gx + gsq + 2, gy, gsq, gsq), fg);
        draw_rect_fill(c, rect_make(gx, gy + gsq + 2, gsq, gsq), fg);
        draw_rect_fill(c, rect_make(gx + gsq + 2, gy + gsq + 2, gsq, gsq), fg);
        lx += gtot + gap_x;
    }

    Rect chev_r = rect_make(rx - chev_sz, vis_r.y + (vis_r.h - chev_sz) / 2, chev_sz, chev_sz);
    draw_icon_aa(c, chev_r, DRAW_ICON_CHEVRON_DOWN, fg);
    i32 text_max = i32_max(0, chev_r.x - gap_x - lx);
    if (show_lbl && text_max > 0) {
        char ebuf[NOTE_TITLE_CAP];
        Str fit_lbl = ui_ellipsize_text(raw_lbl, fst, f12, text_max, ebuf, (isize)sizeof(ebuf));
        draw_text(c, fst, f12, lx, vis_r.y + (vis_r.h - lh12) / 2, fit_lbl, fg);
    }
    canvas_pop_clip(c);

    if (res.clicked) {
        chrome_toggle_pop(ui, ca, POP_SESSIONS_QUICK);
    } else if (res.hovered && ui->f.allow_input && ui->f.inp->btn_pressed[OS_MBTN_MIDDLE]) {
        chrome_toggle_pop(ui, ca, POP_SESSIONS);
    }
    if (res.hovered) {
        Str base_tip = has_active
                           ? str_fmt(&app->frame, "Workspace: %s \xC2\xB7 Click to switch", app->active_session_name)
                           : note_tr(app, STR("Workspaces & Sessions \xC2\xB7 Click to switch or save"));
        chrome_set_tooltip(ui, ca, vis_r, note_cmd_fmt_tip(app, str_to_cstr(&app->frame, base_tip), CMD_SESSIONS_QUICK), 1);
    }
    chrome_kbd_rclick(ui, vis_r, CMD_SESSIONS_QUICK);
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

    i32 gap_s = ui_sc(z, (f32)NC_GAP_S, NC_GAP_XS);
    i32 gap_m = ui_sc(z, (f32)NC_GAP_M, NC_GAP_S);
    i32 win_btn_w = tabs_h;
    i32 win_ctrl_w = custom_chrome ? (win_btn_w * NC_WIN_BTN_COUNT) : 0;
    Rect win_ctrl_r = rect_cut_right(&bar, win_ctrl_w);
    i32 win_ctrl_x0 = win_ctrl_r.x;

    f32 dot_r = f32_max(NC_DIRTY_DOT_R_MIN, NC_DIRTY_DOT_R_DP * z);
    i32 dot_d = i32_max(NC_DIRTY_DOT_MIN_D, (i32)(dot_r + dot_r + NC_HALF_F32));
    NoteAppV3State *v3_st = note_app_v3_ensure(app);
    draw_tab_bar_workspace_btn(ui, ca, v3_st, &bar, tabs_h, f12, fm12.line_height, z, dot_r, dot_d);

    i32 drag_min_w = custom_chrome
                         ? i32_min(ui_sc(z, NC_WIN_DRAG_MIN_DP, NC_MIN_WIN_DRAG_W),
                                   i32_max(0, bar.w / NC_WIN_DRAG_MAX_DIV))
                         : 0;
    i32 new_tab_w = i32_max(tabs_h, ui_sc(z, NC_NEW_TAB_W_DP, NC_MIN_NEW_TAB_W));
    i32 tab_x_w = ui_sc(z, NC_TAB_XW_DP, NC_MIN_TAB_XW);
    i32 scroll_btn_w = ui_sc(z, (f32)NC_TAB_XW_DP, NC_MIN_TAB_XW);
    i32 tab_max_w = ui_sc(z, NC_TAB_CAP_DP, NC_MIN_TAB_CAP);
    i32 pref_min_w = ui_sc(z, NC_TAB_PREF_MIN_DP, NC_MIN_TAB_PREF_W);
    i32 scrunch_min_w = ui_sc(z, NC_TAB_MIN_W_DP, NC_MIN_TAB_W);
    i32 close_always_w = ui_sc(z, NC_TAB_CLOSE_MIN_DP, NC_MIN_TAB_CLOSE_W);
    i32 pin_min_w = i32_max(tab_x_w + gap_s, ui_sc(z, NC_TAB_PIN_MIN_DP, NC_MIN_TAB_PIN_W));
    i32 pin_max_w = i32_max(pin_min_w, pref_min_w);

    Color dirty_dot_col = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);
    Color warn_col = chrome_warn_amber(th);

    i32 tab_widths[NOTE_MAX_TABS];
    mem_zero(tab_widths, sizeof(tab_widths));
    Str tab_labels[NOTE_MAX_TABS];
    mem_zero(tab_labels, sizeof(tab_labels));
    i32 pinned_total_w = 0;
    i32 unpinned_total_w = 0;
    i32 unpin_cnt = 0;

    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        NoteTabChromeMeta meta = note_tab_chrome_meta(app, &app->tabs[ti]);
        Str tlabel = str_from_cstr(meta.base_title);
        tab_labels[ti] = tlabel;
        i32 dot_lead = meta.has_dot ? (dot_d + gap_m) : 0;
        i32 want_w = os_text_width(OS_FONT_BOLD, f12, tlabel) + dot_lead +
                     (meta.is_pin ? gap_m : tab_x_w) + gap_m * NC_TAB_PAD_MULT;
        i32 min_w = meta.is_pin ? pin_min_w : pref_min_w;
        i32 max_w = meta.is_pin ? pin_max_w : tab_max_w;
        tab_widths[ti] = i32_clamp(min_w, want_w, i32_max(min_w, max_w));
        if (meta.is_pin) {
            pinned_total_w += tab_widths[ti];
        } else {
            unpinned_total_w += tab_widths[ti];
            unpin_cnt++;
        }
    }

    i32 tab_area_max = i32_max(0, bar.w - new_tab_w - drag_min_w);
    /* Chrome-style water-filling scrunch: shrink wide unpinned tabs first, down to scrunch_min_w */
    if (unpin_cnt > 0 && pinned_total_w + unpinned_total_w > tab_area_max) {
        i32 avail_unpin = i32_max(0, tab_area_max - pinned_total_w);
        if (unpin_cnt * scrunch_min_w >= avail_unpin) {
            unpinned_total_w = 0;
            for (i32 ti = 0; ti < app->tab_count; ++ti) {
                if (!note_tab_is_pinned(&app->tabs[ti])) {
                    tab_widths[ti] = scrunch_min_w;
                    unpinned_total_w += scrunch_min_w;
                }
            }
        } else {
            i32 lo = scrunch_min_w;
            i32 hi = tab_max_w;
            while (lo < hi) {
                i32 mid = lo + (hi - lo + 1) / 2;
                i32 sum = 0;
                for (i32 ti = 0; ti < app->tab_count; ++ti) {
                    if (!note_tab_is_pinned(&app->tabs[ti])) sum += i32_min(tab_widths[ti], mid);
                }
                if (sum <= avail_unpin) lo = mid;
                else hi = mid - 1;
            }
            i32 rem = avail_unpin;
            unpinned_total_w = 0;
            for (i32 ti = 0; ti < app->tab_count; ++ti) {
                if (!note_tab_is_pinned(&app->tabs[ti])) {
                    i32 nw = i32_min(tab_widths[ti], lo);
                    tab_widths[ti] = nw;
                    unpinned_total_w += nw;
                    rem -= nw;
                }
            }
            for (i32 ti = 0; ti < app->tab_count && rem > 0; ++ti) {
                if (!note_tab_is_pinned(&app->tabs[ti]) && tab_widths[ti] == lo && lo < tab_max_w) {
                    tab_widths[ti]++;
                    unpinned_total_w++;
                    rem--;
                }
            }
        }
    }

    i32 total_tabs_w = pinned_total_w + unpinned_total_w;
    enum { NC_TAB_CTRL_CNT = 3 };
    b32 has_overflow = (total_tabs_w > tab_area_max && app->tab_count > 1) ? 1 : 0;
    i32 ctrl_w = has_overflow ? (scroll_btn_w * NC_TAB_CTRL_CNT) : 0;
    i32 strip_w = i32_max(0, bar.w - new_tab_w - ctrl_w - drag_min_w);
    if (!has_overflow) strip_w = i32_min(strip_w, total_tabs_w);

    /* Fitts' law tab strip: sticky pinned tabs at left, scrollable unpinned tabs to the right */
    Rect strip = rect_make(bar.x, bar.y, strip_w, bar.h);
    i32 pinned_w = i32_min(pinned_total_w, strip.w);
    Rect pin_strip = rect_make(strip.x, strip.y, pinned_w, strip.h);
    Rect unpin_strip = rect_make(strip.x + pinned_w, strip.y, i32_max(0, strip.w - pinned_w), strip.h);

    i32 max_scroll_x = has_overflow ? i32_max(0, unpinned_total_w - unpin_strip.w) : 0;
    i32 scroll_x = 0;
    if (v3_st) {
        if (!has_overflow || max_scroll_x <= 0) {
            v3_st->tab_scroll_x = 0;
        } else {
            b32 need_auto = (app->active_tab != v3_st->tab_scroll_last_active ||
                             app->tab_count != v3_st->tab_scroll_last_count) ? 1 : 0;
            if (need_auto && app->active_tab >= 0 && app->active_tab < app->tab_count &&
                !note_tab_is_pinned(&app->tabs[app->active_tab])) {
                i32 act_x = 0;
                for (i32 ti = 0; ti < app->active_tab; ++ti) {
                    if (!note_tab_is_pinned(&app->tabs[ti])) act_x += tab_widths[ti];
                }
                i32 act_w = tab_widths[app->active_tab];
                if (act_x < v3_st->tab_scroll_x) v3_st->tab_scroll_x = act_x;
                else if (act_x + act_w > v3_st->tab_scroll_x + unpin_strip.w) {
                    v3_st->tab_scroll_x = act_x + act_w - unpin_strip.w;
                }
            }
            v3_st->tab_scroll_x = i32_clamp(0, v3_st->tab_scroll_x, max_scroll_x);
        }
        v3_st->tab_scroll_last_active = app->active_tab;
        v3_st->tab_scroll_last_count = app->tab_count;
        scroll_x = v3_st->tab_scroll_x;
    }

    i32 close_tab_idx = IDX_NONE;
    i32 switch_tab_idx = IDX_NONE;
    mem_zero(ca->tab_rects, sizeof(ca->tab_rects));

    b32 drag_vis = (app->tab_drag_state == TAB_DRAG_ACTIVE && app->tab_count >= 1 &&
                    tab_h_is_valid(app->dragging_tab) && tab_h_to_idx0(app->dragging_tab) < app->tab_count &&
                    inp->btn_down[OS_MBTN_LEFT]);
    TabDrawCtx tc = {
        tabs_h, f12, fm12.line_height, gap_s, gap_m, tab_x_w, close_always_w,
        dot_r, dot_d, dirty_dot_col, warn_col, drag_vis,
    };

    draw_tab_bar_strip(ui, ca, &tc, pin_strip, 0, 1, tab_widths, tab_labels, &close_tab_idx, &switch_tab_idx);
    draw_tab_bar_strip(ui, ca, &tc, unpin_strip, scroll_x, 0, tab_widths, tab_labels, &close_tab_idx, &switch_tab_idx);

    if (!app->tab_hover_hit_frame) {
        app->tab_hover = tab_h_nil();
        app->tab_hover_since_sec = 0.0;
    }

    i32 ctrl_x = strip.x + strip.w;
    i32 plus_h = i32_max(NC_MIN_NEW_TAB_H, tabs_h - 1);
    Rect prev_r = rect_make(0, 0, 0, 0);
    Rect next_r = rect_make(0, 0, 0, 0);
    Rect list_btn_r = rect_make(0, 0, 0, 0);
    if (has_overflow && v3_st) {
        enum { NC_TAB_SCROLL_STEP_MIN = 80 };
        i32 step = i32_max(NC_TAB_SCROLL_STEP_MIN, pref_min_w);
        if (ui->f.allow_input && (ui_wheel_has_y(inp) || ui_wheel_has_x(inp)) &&
            ui_region_contains(unpin_strip, inp->mouse_x, inp->mouse_y)) {
            f32 axis = ui_wheel_has_x(inp) ? inp->scroll_x : inp->scroll_y;
            i32 dir = (axis > 0.0f) ? 1 : -1;
            v3_st->tab_scroll_x = i32_clamp(0, v3_st->tab_scroll_x + dir * step, max_scroll_x);
            *ui->f.needs_redraw = 1;
        }
        prev_r = rect_make(ctrl_x, 0, scroll_btn_w, plus_h);
        next_r = rect_make(ctrl_x + scroll_btn_w, 0, scroll_btn_w, plus_h);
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
    if (v3_st) {
        v3_st->tab_list_has_overflow = has_overflow;
        v3_st->tab_list_btn_rect = list_btn_r;
        v3_st->tab_scroll_l_rect = prev_r;
        v3_st->tab_scroll_r_rect = next_r;
        if (!has_overflow) v3_st->tab_list_open = 0;
    }

    i32 plus_x = i32_min(ctrl_x, i32_max(0, win_ctrl_x0 - drag_min_w - new_tab_w));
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
