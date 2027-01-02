#pragma once

/*
 * app/note_tab_drag_ui.h — Browser-Grade Tab Drag Interaction, Live Animated Reorder,
 * 1-Tab Live Window Move, OS Floating Preview Card & Target Drop Indicator (Pure C11).
 *
 * Included by app/note_chrome.h right after app/note_tab_drag.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NTDU_DRAG_THRESH        = 6,
    NTDU_DETACH_PAD_Y       = 22,
    NTDU_DETACH_MIN_Y       = 44,
    NTDU_DETACH_TOP_Y       = 14,
    NTDU_DETACH_SIDE_X      = 18,
    NTDU_REATTACH_PAD_Y     = 8,
    NTDU_GHOST_SHADOW_OFF   = 2,
    NTDU_GHOST_SHADOW_A     = 95,
    NTDU_GHOST_BG_A         = 242,
    NTDU_TAB_IND_W          = 3,
    NTDU_TAB_IND_CAP_W      = 9,
    NTDU_TAB_IND_CAP_H      = 3,
    NTDU_STRIPE_H           = 3,
    NTDU_GAP_M_MIN          = 4,
    NTDU_GAP_M_DEF          = 6,
    NTDU_DIRTY_DOT_MIN_D    = 6,
    NTDU_PREV_W_MIN         = 200,
    NTDU_PREV_W_MAX         = 400,
    NTDU_PREV_H_MIN         = 104,
    NTDU_PREV_H_MAX         = 220,
    NTDU_PREV_PAD_MIN       = 6,
    NTDU_PREV_ALPHA         = 236u,
    NTDU_PREV_ALPHA_SHIFT   = 24u,
    NTDU_PREV_RGB_MASK      = 0x00FFFFFFu,
    NTDU_PREV_LINES         = 4,
    NTDU_PREV_LINE_CAP      = 96,
    NTDU_PREV_HDR_MIN_H     = 24,
    NTDU_PREV_FOOT_MIN_H    = 20,
    NTDU_INCOMING_TINT_A    = 26,
    NTDU_INCOMING_PILL_MAX  = 180,
    NTDU_INCOMING_PILL_MIN  = 64,
    NTDU_INCOMING_PILL_PAD  = 8,
    NTDU_INCOMING_PILL_BG_A = 238,
    NTDU_CTRL_MIN_CHAR      = 0x20u,
    NTDU_ASCII_DEL          = 0x7Fu,
    NTDU_UTF8_LEAD_MIN      = 0x80u,
    NTDU_INCOMING_INSET     = 4,
    NTDU_SPLIT_ZONE_A       = 42,
    NTDU_SPLIT_LABEL_BG_A   = 230,
    NTDU_SPLIT_LABEL_PAD    = 12,
};

static const f32 NTDU_SPLIT_ZONE_FRAC = 0.22f;
static const f32 NTDU_SPLIT_RATIO_EPS = 0.10f;

static const f64 NTDU_SIBS_STALE_SEC = -10.0;

static const f32 NTDU_DETACH_Y_DP    = 46.0f;
static const f32 NTDU_PREV_W_DP      = 264.0f;
static const f32 NTDU_PREV_H_DP      = 134.0f;
static const f32 NTDU_PREV_HDR_DP    = 28.0f;
static const f32 NTDU_PREV_FOOT_DP   = 22.0f;
static const f32 NTDU_DIRTY_DOT_R_DP = 3.5f;
static const f32 NTDU_DIRTY_DOT_MIN  = 3.0f;
static const f32 NTDU_HALF_F32       = 0.5f;
static const f32 NTDU_ANIM_SPEED     = 18.0f;
static const f32 NTDU_ANIM_MIN_K     = 0.08f;
static const f32 NTDU_ANIM_MAX_K     = 0.85f;
static const f32 NTDU_ANIM_EPS       = 0.5f;
static const f32 NTDU_DEF_DT         = 0.016f;
static const f32 NTDU_MAX_DT         = 0.050f;
static const f32 NTDU_MAX_RESTORE_X  = 0.35f;

/* ---- Lifecycle & Smooth Slide Animation ---- */

static i32 g_drag_prev_active = IDX_NONE;

static b32 ntdu_tab_is_pinned(const NoteTab *tab) {
    if (!tab || !tab->v3_ext) return 0;
    return ((const NoteTabV3Ext *)tab->v3_ext)->pinned ? 1 : 0;
}

static inline void note_tab_drag_begin(NoteApp *app, i32 ti, i32 mx, i32 my, i32 tab_x) {
    if (!app) return;
    g_drag_prev_active = app->active_tab;
    app->dragging_tab = tab_h_from_idx0(ti);
    app->drag_tab_start_x = mx;
    app->tab_drag_state = TAB_DRAG_PRESSED;
    app->drag_tab_target = tab_h_from_idx0(ti);
    app->fast_paint.valid = 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) {
        v3->tab_drag_start_y = my;
        v3->tab_drag_orig = tab_h_from_idx0(ti);
        v3->tab_drag_grab_x = i32_max(0, mx - tab_x);
        v3->tab_drag_grab_y = i32_max(0, my);
        v3->tab_drag_win_grab_x = i32_max(0, mx);
        v3->tab_drag_win_grab_y = i32_max(0, my);
        v3->tab_drag_detached = 0;
        v3->tab_drag_win_move = 0;
        v3->tab_drag_over_window = 0;
        v3->tab_drag_preview_shown = 0;
        v3->tab_drag_preview_over = 0;
        v3->tab_drag_hover_sib = drag_sib_h_nil();
        v3->tab_drag_hover_rel_x = IDX_NONE;
        v3->tab_drag_hover_sent_sec = 0.0;
        v3->tab_drag_sibs_sec = NTDU_SIBS_STALE_SEC;
    }
}

static inline void note_tab_drag_end_visuals(NoteAppV3State *v3) {
    if (!v3) return;
    if (v3->tab_drag_preview_shown) {
        os_drag_preview_hide();
        v3->tab_drag_preview_shown = 0;
    }
    note_tab_drag_clear_hover(v3);
    v3->tab_drag_detached = 0;
    v3->tab_drag_win_move = 0;
    v3->tab_drag_over_window = 0;
    v3->tab_drag_preview_over = 0;
}

static inline void note_tab_drag_cancel(NoteApp *app, NoteAppV3State *v3) {
    if (!app) return;
    if (v3) {
        i32 cur = tab_h_to_idx0(app->dragging_tab);
        i32 orig = tab_h_to_idx0(v3->tab_drag_orig);
        if (cur >= 0 && cur < app->tab_count && orig >= 0 && orig < app->tab_count && cur != orig) {
            note_app_reorder_tab(app, cur, orig);
        }
        note_tab_drag_end_visuals(v3);
        mem_zero(v3->tab_anim_off_x, sizeof(v3->tab_anim_off_x));
    }
    app->tab_drag_state = TAB_DRAG_IDLE;
    app->dragging_tab = tab_h_nil();
    app->drag_tab_target = tab_h_nil();
    app->fast_paint.valid = 0;
}

static inline void note_tab_drag_tick_anim(NoteApp *app, NoteAppV3State *v3, f64 now_sec) {
    if (!app || !v3) return;
    f32 dt = (app->last_render_sec > 0.0 && now_sec > app->last_render_sec)
                 ? (f32)(now_sec - app->last_render_sec)
                 : NTDU_DEF_DT;
    if (dt <= 0.0f || dt > NTDU_MAX_DT) dt = NTDU_DEF_DT;
    f32 k = f32_clamp(NTDU_ANIM_MIN_K, dt * NTDU_ANIM_SPEED, NTDU_ANIM_MAX_K);
    b32 any = 0;
    for (i32 i = 0; i < NOTE_MAX_TABS; ++i) {
        f32 v = v3->tab_anim_off_x[i];
        if (v == 0.0f) continue;
        v *= (1.0f - k);
        if (f32_abs(v) < NTDU_ANIM_EPS) v = 0.0f;
        else any = 1;
        v3->tab_anim_off_x[i] = v;
    }
    if (any) {
        app->animating = 1;
        app->fast_paint.valid = 0;
    }
}

/* ---- OS-Level Floating Translucent Preview Card Renderer ---- */

static inline void ntdu_sanitize_preview_line(const u8 *src, i64 src_len, char *dst, isize cap) {
    isize out = 0;
    for (i64 i = 0; i < src_len && out < cap - 1; ++i) {
        u8 ch = src[i];
        if (ch == '\r' || ch == '\n') break;
        if (ch == '\t') {
            dst[out++] = ' ';
            if (out < cap - 1) dst[out++] = ' ';
        } else if (ch >= NTDU_CTRL_MIN_CHAR && ch != NTDU_ASCII_DEL) {
            dst[out++] = (char)ch;
        } else if (ch >= (u8)NTDU_UTF8_LEAD_MIN) {
            dst[out++] = (char)ch;
        } else {
            dst[out++] = ' ';
        }
    }
    dst[out] = 0;
}

static inline b32 note_tab_drag_show_os_preview(NoteUi *ui, const NoteTab *tab, b32 over_win,
                                                i32 sx, i32 sy, i32 grab_x, i32 grab_y) {
    if (!ui || !ui->app || !tab) return 0;
    NoteApp *app = ui->app;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 card_w = i32_clamp(NTDU_PREV_W_MIN, ui_sc(z, NTDU_PREV_W_DP, NTDU_PREV_W_MIN), NTDU_PREV_W_MAX);
    i32 card_h = i32_clamp(NTDU_PREV_H_MIN, ui_sc(z, NTDU_PREV_H_DP, NTDU_PREV_H_MIN), NTDU_PREV_H_MAX);
    u32 *px = (u32 *)os_mem_calloc((usize)card_w * (usize)card_h, sizeof(u32));
    if (!px) return 0;

    SwCanvas pc;
    canvas_init(&pc, px, card_w, card_h);
    Rect card = rect_make(0, 0, card_w, card_h);
    draw_rect_fill(&pc, card, th->bg);

    i32 hdr_h = i32_max(NTDU_PREV_HDR_MIN_H, ui_sc(z, NTDU_PREV_HDR_DP, NTDU_PREV_HDR_MIN_H));
    i32 foot_h = i32_max(NTDU_PREV_FOOT_MIN_H, ui_sc(z, NTDU_PREV_FOOT_DP, NTDU_PREV_FOOT_MIN_H));
    Rect hdr = rect_get_top(card, hdr_h);
    Rect foot = rect_get_bottom(card, foot_h);
    Rect body = rect_make(card.x, hdr.y + hdr.h, card.w, i32_max(0, foot.y - (hdr.y + hdr.h)));

    draw_rect_fill(&pc, hdr, th->bar_bg);
    draw_rect_fill(&pc, rect_get_top(hdr, NTDU_STRIPE_H), th->accent_bg);
    draw_rect_fill(&pc, rect_get_bottom(hdr, 1), th->bar_border);

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f10 = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    OS_FontMetrics fm10 = os_font_metrics(OS_FONT_MONO, f10);
    i32 pad = i32_max(NTDU_PREV_PAD_MIN, ui_sc(z, (f32)NTDU_GAP_M_DEF, NTDU_PREV_PAD_MIN));

    const char *base_t = tab->display_title[0] ? tab->display_title : "Scratch";
    Str tlabel = str_from_cstr(base_t);
    i32 tx = hdr.x + pad;
    i32 ty = hdr.y + (hdr.h - fm12.line_height) / 2;
    b32 is_dirty = (!tab->is_diff && !tab->is_scratch && tab->doc.dirty) ? 1 : 0;
    if (is_dirty) {
        f32 dot_r = f32_max(NTDU_DIRTY_DOT_MIN, NTDU_DIRTY_DOT_R_DP * z);
        i32 dot_d = i32_max(NTDU_DIRTY_DOT_MIN_D, (i32)(dot_r + dot_r + NTDU_HALF_F32));
        Color dcol = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);
        draw_circle_aa(&pc, (f32)tx + dot_r, (f32)hdr.y + (f32)hdr.h * NTDU_HALF_F32,
                       dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
        tx += dot_d + pad;
    }
    canvas_push_clip(&pc, rect_make(tx, hdr.y, i32_max(0, hdr.x + hdr.w - tx - pad), hdr.h));
    draw_text(&pc, OS_FONT_BOLD, f12, tx, ty, tlabel, th->text);
    canvas_pop_clip(&pc);

    if (body.h > fm10.line_height) {
        i64 total_ln = doc_total_lines(&tab->doc);
        i64 start_ln = i64_clamp(0, tab->top_line, i64_max(0, total_ln - 1));
        u8 raw_line[NTDU_PREV_LINE_CAP];
        char clean_line[NTDU_PREV_LINE_CAP];
        i32 ly = body.y + pad / 2;
        i32 lh = i32_max(1, fm10.line_height + 1);
        canvas_push_clip(&pc, rect_pad_xy(body, pad, 2));
        if (tab->doc.is_binary) {
            draw_text(&pc, OS_FONT_REGULAR, f10, body.x + pad, ly, STR("[Binary file]"), th->muted_text);
        } else if (!note_prev_draw_tab_drag_wy_body(app, &pc, th, tab, body, pad, f10, lh)) {
            for (i32 li = 0; li < NTDU_PREV_LINES && start_ln + li < total_ln && ly + lh <= body.y + body.h; ++li) {
                i64 got = doc_read_line(&tab->doc, start_ln + li, raw_line,
                                        (i64)sizeof(raw_line) - 1, 0, 0);
                if (got > 0) {
                    ntdu_sanitize_preview_line(raw_line, got, clean_line, (isize)sizeof(clean_line));
                    draw_text(&pc, OS_FONT_MONO, f10, body.x + pad, ly,
                              str_from_cstr(clean_line), th->muted_text);
                }
                ly += lh;
            }
        }
        canvas_pop_clip(&pc);
    }

    draw_rect_fill(&pc, foot, over_win ? th->accent_bg : th->bar_bg);
    draw_rect_fill(&pc, rect_get_top(foot, 1), over_win ? th->accent_bg : th->bar_border);
    Str hint = over_win ? STR("Move into window") : STR("Drop to open new window");
    OS_FontMetrics fm_f = os_font_metrics(OS_FONT_BOLD, f10);
    i32 hw = os_text_width(OS_FONT_BOLD, f10, hint);
    draw_text(&pc, OS_FONT_BOLD, f10, foot.x + (foot.w - hw) / 2,
              foot.y + (foot.h - fm_f.line_height) / 2, hint,
              over_win ? th->accent_fg : th->muted_text);

    draw_rect_outline(&pc, card, over_win ? th->accent_bg : th->bar_border, over_win ? 2 : 1);

    u32 a_hi = (u32)NTDU_PREV_ALPHA << NTDU_PREV_ALPHA_SHIFT;
    i32 n_px = card_w * card_h;
    for (i32 i = 0; i < n_px; ++i) px[i] = (px[i] & (u32)NTDU_PREV_RGB_MASK) | a_hi;

    i32 px_x = sx - i32_clamp(0, grab_x, card_w);
    i32 px_y = sy - i32_clamp(0, grab_y, hdr_h);
    b32 ok = os_drag_preview_show(px_x, px_y, card_w, card_h, px);
    os_mem_free(px);
    return ok;
}

/* ---- Target Window Live Incoming Drop Indicator ---- */

static inline void note_tab_drag_draw_incoming(NoteUi *ui, const ChromeAnchors *ca,
                                               i32 tabs_h, i32 win_ctrl_x0) {
    if (!ui || !ui->app || !ca || !ui->f.c) return;
    NoteApp *app = ui->app;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3 || !v3->incoming_tab_active) return;

    if (ui->now_sec > v3->incoming_tab_until_sec) {
        v3->incoming_tab_active = 0;
        *ui->f.needs_redraw = 1;
        return;
    }

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);

    Color tint = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTDU_INCOMING_TINT_A);
    draw_rect_fill(c, rect_make(0, 0, i32_max(1, win_ctrl_x0), tabs_h), tint);
    draw_rect_fill(c, rect_make(0, i32_max(0, tabs_h - 2), i32_max(1, win_ctrl_x0), 2), th->accent_bg);

    i32 gap = app->tab_count;
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        Rect tr = ca->tab_rects[ti];
        if (tr.w <= 0 || v3->incoming_tab_rel_x < tr.x + tr.w / 2) {
            gap = ti;
            break;
        }
    }
    i32 ind_x = 0;
    if (gap <= 0) ind_x = 0;
    else if (gap >= app->tab_count || ca->tab_rects[gap].w <= 0) {
        Rect lr = ca->tab_rects[gap - 1];
        ind_x = (lr.w > 0) ? (lr.x + lr.w) : 0;
    } else {
        ind_x = ca->tab_rects[gap].x;
    }
    ind_x = i32_clamp(0, ind_x, i32_max(0, win_ctrl_x0 - NTDU_TAB_IND_W));

    draw_rect_fill(c, rect_make(ind_x, 0, NTDU_TAB_IND_W, tabs_h), th->accent_bg);
    draw_rect_fill(c, rect_make(i32_max(0, ind_x - (NTDU_TAB_IND_CAP_W - NTDU_TAB_IND_W) / 2),
                                0, NTDU_TAB_IND_CAP_W, NTDU_TAB_IND_CAP_H), th->accent_bg);

    Str lbl = v3->incoming_tab_title[0] ? str_from_cstr(v3->incoming_tab_title) : STR("Tab");
    i32 pad = ui_sc(z, (f32)NTDU_INCOMING_PILL_PAD, NTDU_PREV_PAD_MIN);
    i32 max_pw = i32_min(i32_max(NTDU_INCOMING_PILL_MIN, win_ctrl_x0 - NTDU_INCOMING_INSET), NTDU_INCOMING_PILL_MAX);
    i32 pw = i32_clamp(i32_min(NTDU_INCOMING_PILL_MIN, max_pw),
                       os_text_width(OS_FONT_BOLD, f12, lbl) + pad * 2, max_pw);
    i32 ph = i32_max(1, tabs_h - NTDU_INCOMING_INSET);
    i32 px = i32_clamp(2, ind_x + NTDU_TAB_IND_W + 2, i32_max(2, win_ctrl_x0 - pw - 2));
    Rect pr = rect_make(px, 2, pw, ph);
    Color pbg = rgba(th->bar_bg.r, th->bar_bg.g, th->bar_bg.b, NTDU_INCOMING_PILL_BG_A);
    draw_rect_fill(c, pr, pbg);
    draw_rect_outline(c, pr, th->accent_bg, 2);
    canvas_push_clip(c, rect_pad_xy(pr, pad, 0));
    draw_text(c, OS_FONT_BOLD, f12, pr.x + pad, pr.y + (pr.h - fm12.line_height) / 2, lbl, th->text);
    canvas_pop_clip(c);
}

/* ---- Main Tab Drag Update, Live Reorder, 1-Tab Window Move & Preview ---- */

static inline b32 ntdu_cancel_requested(const OS_Input *inp) {
    if (!inp) return 0;
    if (inp->btn_pressed[OS_MBTN_RIGHT]) return 1;
    for (isize k = 0; k < inp->key_count; ++k) {
        if (inp->keys[k].key == OS_KEY_ESCAPE) return 1;
    }
    return 0;
}

static inline Rect note_tab_drag_split_drop_zone(const NoteApp *app, i32 tabs_h) {
    if (!app) return rect_make(0, 0, 0, 0);
    Rect ed = app->anchors.editor_rect;
    if (ed.w <= 0 || ed.h <= 0) return rect_make(0, 0, 0, 0);
    i32 top = i32_max(ed.y, tabs_h);
    i32 dh = (ed.y + ed.h) - top;
    if (dh <= 0) return rect_make(0, 0, 0, 0);
    i32 dw = i32_max(1, (i32)((f32)ed.w * NTDU_SPLIT_ZONE_FRAC + NTDU_HALF_F32));
    return rect_make(ed.x + ed.w - dw, top, dw, dh);
}

static inline void note_tab_drag_update_and_draw(NoteUi *ui, ChromeAnchors *ca, i32 tabs_h,
                                                 i32 win_ctrl_x0, const Str *tab_labels) {
    if (!ui || !ui->app || !ca) return;
    NoteApp *app = ui->app;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    note_tab_drag_tick_anim(app, v3, ui->now_sec);

    if (app->tab_drag_state == TAB_DRAG_IDLE) return;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 from = tab_h_to_idx0(app->dragging_tab);

    if (from < 0 || from >= app->tab_count || ntdu_cancel_requested(inp)) {
        note_tab_drag_cancel(app, v3);
        *ui->f.needs_redraw = 1;
        return;
    }

    if (!inp->btn_down[OS_MBTN_LEFT]) {
        b32 was_active = (app->tab_drag_state == TAB_DRAG_ACTIVE) ? 1 : 0;
        b32 was_detached = (v3 && v3->tab_drag_detached) ? 1 : 0;
        b32 was_win_move = (v3 && v3->tab_drag_win_move) ? 1 : 0;
        Rect split_dz = note_tab_drag_split_drop_zone(app, tabs_h);
        b32 dropped_split = (was_active && app->tab_count >= 2 && inp->mouse_in_window &&
                             split_dz.w > 0 && ui_region_contains(split_dz, inp->mouse_x, inp->mouse_y))
                                ? 1
                                : 0;
        if (v3 && v3->tab_drag_preview_shown) {
            os_drag_preview_hide();
            v3->tab_drag_preview_shown = 0;
        }
        app->tab_drag_state = TAB_DRAG_IDLE;
        app->dragging_tab = tab_h_nil();
        app->drag_tab_target = tab_h_nil();
        if (dropped_split) {
            i32 prev = g_drag_prev_active;
            g_drag_prev_active = IDX_NONE;
            if (prev >= 0 && prev < app->tab_count && prev != from) {
                app->active_tab = prev;
            }
            note_split_set_secondary_tab(app, from);
            app->split_focus_right = 1;
            *ui->f.needs_redraw = 1;
        } else if (was_active && !app->tabs[from].is_diff && (was_detached || was_win_move)) {
            note_tab_drag_complete_detached(app, v3, from, was_win_move ? 1 : 0);
            *ui->f.needs_redraw = 1;
        }
        if (v3) note_tab_drag_end_visuals(v3);
        return;
    }

    i32 dx = i32_abs(inp->mouse_x - app->drag_tab_start_x);
    i32 dy = v3 ? i32_abs(inp->mouse_y - v3->tab_drag_start_y) : 0;
    if (dx >= NTDU_DRAG_THRESH || dy >= NTDU_DRAG_THRESH) {
        app->tab_drag_state = TAB_DRAG_ACTIVE;
    }
    if (app->tab_drag_state != TAB_DRAG_ACTIVE) return;

    app->fast_paint.valid = 0;
    const NoteTab *src_tab = &app->tabs[from];
    const char *src_title = src_tab->display_title[0] ? src_tab->display_title : "Scratch";
    b32 can_detach = !src_tab->is_diff ? 1 : 0;

    /* 1-Tab Window Live Move + Dock-Into-Sibling Tab Bar */
    if (app->tab_count == 1 && v3 && can_detach) {
        if (!v3->tab_drag_win_move) {
            v3->tab_drag_win_move = 1;
            if (os_window_is_maximized()) {
                os_window_toggle_maximize();
                i32 nw = 0;
                i32 nh = 0;
                if (os_window_get_screen_rect(0, 0, &nw, &nh) && nw > 0) {
                    v3->tab_drag_win_grab_x = i32_clamp(NTDU_PREV_PAD_MIN,
                                                        (i32)((f32)nw * NTDU_MAX_RESTORE_X),
                                                        i32_max(NTDU_PREV_PAD_MIN, nw - NTDU_PREV_PAD_MIN));
                }
            }
        }
        note_tab_drag_refresh_sibs(app, v3, ui->now_sec);
        i32 sx = 0;
        i32 sy = 0;
        if (os_cursor_screen_pos(&sx, &sy)) {
            os_window_set_pos(sx - v3->tab_drag_win_grab_x, sy - v3->tab_drag_win_grab_y);
            i32 rel_x = IDX_NONE;
            i32 sib = note_tab_drag_hit_sib(v3, sx, sy, 1, &rel_x);
            note_tab_drag_sync_hover(v3, sib, rel_x, src_title, ui->now_sec);
        }
        if (v3->tab_drag_over_window) {
            draw_rect_outline(c, rect_make(0, 0, i32_max(1, win_ctrl_x0), tabs_h), th->accent_bg, 2);
        }
        *ui->f.cursor = OS_CURSOR_HAND;
        *ui->f.needs_redraw = 1;
        return;
    }

    /* Multi-Tab Detach Hysteresis & Drag-to-Split Right Drop Zone */
    Rect split_dz = note_tab_drag_split_drop_zone(app, tabs_h);
    b32 over_split_dz = (app->tab_count >= 2 && inp->mouse_in_window && split_dz.w > 0 &&
                         ui_region_contains(split_dz, inp->mouse_x, inp->mouse_y))
                            ? 1
                            : 0;
    if (over_split_dz) {
        if (v3) v3->tab_drag_detached = 0;
        Color dz_bg = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NTDU_SPLIT_ZONE_A);
        draw_rect_fill(c, split_dz, dz_bg);
        draw_rect_outline(c, split_dz, th->accent_bg, 2);
        Str lbl = STR("Drop to Split Right");
        i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
        i32 lw = os_text_width(OS_FONT_BOLD, f12, lbl);
        i32 pw = i32_min(split_dz.w - NTDU_INCOMING_INSET * 2, lw + NTDU_SPLIT_LABEL_PAD * 2);
        i32 ph = fm12.line_height + NTDU_SPLIT_LABEL_PAD;
        Rect pill = rect_make(split_dz.x + (split_dz.w - pw) / 2,
                              split_dz.y + (split_dz.h - ph) / 2, pw, ph);
        draw_rect_fill(c, pill, rgba(th->bar_bg.r, th->bar_bg.g, th->bar_bg.b, NTDU_SPLIT_LABEL_BG_A));
        draw_rect_outline(c, pill, th->accent_bg, 1);
        draw_text(c, OS_FONT_BOLD, f12, pill.x + (pill.w - lw) / 2,
                  pill.y + (pill.h - fm12.line_height) / 2, lbl, th->text);
        *ui->f.cursor = OS_CURSOR_HAND;
        *ui->f.needs_redraw = 1;
        return;
    }

    if (v3 && can_detach) {
        i32 detach_y = i32_max(tabs_h + NTDU_DETACH_PAD_Y, ui_sc(z, NTDU_DETACH_Y_DP, NTDU_DETACH_MIN_Y));
        b32 outside_win = (!inp->mouse_in_window || inp->mouse_y > detach_y ||
                           inp->mouse_y < -NTDU_DETACH_TOP_Y ||
                           inp->mouse_x < -NTDU_DETACH_SIDE_X ||
                           inp->mouse_x > c->w + NTDU_DETACH_SIDE_X) ? 1 : 0;
        b32 back_in_bar = (inp->mouse_in_window && inp->mouse_y >= 0 &&
                           inp->mouse_y <= tabs_h + NTDU_REATTACH_PAD_Y &&
                           inp->mouse_x >= 0 && inp->mouse_x < c->w) ? 1 : 0;
        if (outside_win) v3->tab_drag_detached = 1;
        else if (back_in_bar) v3->tab_drag_detached = 0;
    } else if (v3) {
        v3->tab_drag_detached = 0;
    }

    /* Detached Multi-Tab: OS-Level Floating Preview Card + Live Sibling Drop Preview */
    if (v3 && v3->tab_drag_detached) {
        note_tab_drag_refresh_sibs(app, v3, ui->now_sec);
        i32 sx = 0;
        i32 sy = 0;
        if (os_cursor_screen_pos(&sx, &sy)) {
            i32 rel_x = IDX_NONE;
            i32 sib = note_tab_drag_hit_sib(v3, sx, sy, 0, &rel_x);
            note_tab_drag_sync_hover(v3, sib, rel_x, src_title, ui->now_sec);
            b32 over_w = v3->tab_drag_over_window ? 1 : 0;
            if (!v3->tab_drag_preview_shown || v3->tab_drag_preview_over != over_w) {
                if (note_tab_drag_show_os_preview(ui, src_tab, over_w, sx, sy,
                                                  v3->tab_drag_grab_x, v3->tab_drag_grab_y)) {
                    v3->tab_drag_preview_shown = 1;
                    v3->tab_drag_preview_over = over_w;
                }
            } else {
                i32 card_w = i32_clamp(NTDU_PREV_W_MIN, ui_sc(z, NTDU_PREV_W_DP, NTDU_PREV_W_MIN), NTDU_PREV_W_MAX);
                i32 hdr_h = i32_max(NTDU_PREV_HDR_MIN_H, ui_sc(z, NTDU_PREV_HDR_DP, NTDU_PREV_HDR_MIN_H));
                i32 px_x = sx - i32_clamp(0, v3->tab_drag_grab_x, card_w);
                i32 px_y = sy - i32_clamp(0, v3->tab_drag_grab_y, hdr_h);
                os_drag_preview_move(px_x, px_y);
            }
        }
        *ui->f.cursor = OS_CURSOR_HAND;
        *ui->f.needs_redraw = 1;
        return;
    }

    /* Re-attached to tab bar: hide floating preview & clear sibling hover */
    if (v3) {
        if (v3->tab_drag_preview_shown) {
            os_drag_preview_hide();
            v3->tab_drag_preview_shown = 0;
        }
        if (drag_sib_h_is_valid(v3->tab_drag_hover_sib)) note_tab_drag_clear_hover(v3);
    }

    if (app->tab_count <= 1) {
        *ui->f.cursor = OS_CURSOR_HAND;
        *ui->f.needs_redraw = 1;
        return;
    }

    /* Live In-Bar Chrome-Style Reorder + Smooth Neighbor Slide */
    Rect src_r = ca->tab_rects[from];
    if (src_r.w > 0 && src_r.h > 0) {
        i32 max_gx = i32_max(0, win_ctrl_x0 - src_r.w);
        i32 gx = i32_clamp(0, inp->mouse_x - (v3 ? v3->tab_drag_grab_x : src_r.w / 2), max_gx);
        i32 cx = gx + src_r.w / 2;

        if (from > 0 && ca->tab_rects[from - 1].w > 0 &&
            ntdu_tab_is_pinned(&app->tabs[from]) == ntdu_tab_is_pinned(&app->tabs[from - 1]) &&
            cx < ca->tab_rects[from - 1].x + ca->tab_rects[from - 1].w / 2) {
            note_app_reorder_tab(app, from, from - 1);
            if (v3) v3->tab_anim_off_x[from] -= (f32)src_r.w;
            app->dragging_tab = tab_h_from_idx0(from - 1);
            app->drag_tab_target = tab_h_from_idx0(from - 1);
            app->active_tab = from - 1;
            from = from - 1;
            app->animating = 1;
        } else if (from + 1 < app->tab_count && ca->tab_rects[from + 1].w > 0 &&
                   ntdu_tab_is_pinned(&app->tabs[from]) == ntdu_tab_is_pinned(&app->tabs[from + 1]) &&
                   cx > ca->tab_rects[from + 1].x + ca->tab_rects[from + 1].w / 2) {
            note_app_reorder_tab(app, from, from + 1);
            if (v3) v3->tab_anim_off_x[from] += (f32)src_r.w;
            app->dragging_tab = tab_h_from_idx0(from + 1);
            app->drag_tab_target = tab_h_from_idx0(from + 1);
            app->active_tab = from + 1;
            from = from + 1;
            app->animating = 1;
        }

        i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
        i32 gap_m = ui_sc(z, (f32)NTDU_GAP_M_DEF, NTDU_GAP_M_MIN);
        f32 dot_r = f32_max(NTDU_DIRTY_DOT_MIN, NTDU_DIRTY_DOT_R_DP * z);
        i32 dot_d = i32_max(NTDU_DIRTY_DOT_MIN_D, (i32)(dot_r + dot_r + NTDU_HALF_F32));
        Color dirty_dot_col = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);

        Rect gr = rect_make(gx, 0, src_r.w, src_r.h);
        draw_rect_fill(c, rect_make(gr.x + NTDU_GHOST_SHADOW_OFF, gr.y + NTDU_GHOST_SHADOW_OFF, gr.w, gr.h),
                       rgba(0, 0, 0, NTDU_GHOST_SHADOW_A));
        Color gbg = rgba(th->bar_bg.r, th->bar_bg.g, th->bar_bg.b, NTDU_GHOST_BG_A);
        draw_rect_fill(c, gr, gbg);
        draw_rect_fill(c, rect_get_top(gr, NTDU_STRIPE_H), th->accent_bg);
        draw_rect_outline(c, gr, th->accent_bg, 1);

        i32 gty = gr.y + (gr.h - fm12.line_height) / 2;
        i32 gtx = gr.x + gap_m;
        const NoteTab *dt = &app->tabs[from];
        Str dlabel = dt->display_title[0] ? str_from_cstr(dt->display_title) : tab_labels[from];
        canvas_push_clip(c, rect_pad_xy(gr, gap_m, 0));
        if (dt->is_diff || (!dt->is_scratch && dt->doc.dirty)) {
            Color dcol = dt->is_diff ? th->accent_bg : dirty_dot_col;
            draw_circle_aa(c, (f32)gtx + dot_r, (f32)gr.y + (f32)gr.h * NTDU_HALF_F32,
                           dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
            gtx += dot_d + gap_m;
        }
        draw_text(c, OS_FONT_BOLD, f12, gtx, gty, dlabel, th->text);
        canvas_pop_clip(c);
    }

    *ui->f.cursor = OS_CURSOR_HAND;
    *ui->f.needs_redraw = 1;
}
