#pragma once

/*
 * app/note_sess_ctx.h — Session Row Right-Click Context Menu & Inline Undo-Delete Bar (Pure C11).
 *
 * Included by app/note_sessions_pop.h and shared by both POP_SESSIONS and POP_SESSIONS_QUICK.
 * Provides:
 *   1. Right-click context menu on any session row (Open / Pin|Unpin / Update / Delete)
 *   2. Inline "Deleted '<name>' [Undo] [x]" banner with 1-click & Ctrl+Z restore
 * Zero libc/POSIX headers, registered base_ui widgets only, Win64 -Wstack-usage=4096 safe.
 */

enum {
    SCTX_PAD_MIN        = 4,
    SCTX_ROW_MIN_H      = 22,
    SCTX_MIN_W          = 164,
    SCTX_MAX_ITEMS      = 4,
    SCTX_ITEMS_NO_UPD   = 3,
    SCTX_ACT_OPEN       = 0,
    SCTX_ACT_PIN        = 1,
    SCTX_ACT_UPDATE     = 2,
    SCTX_ACT_DELETE     = 3,
    SCTX_MARGIN_PX      = 4,
    SCTX_UNDO_BAR_MIN_H = 26,
    SCTX_UNDO_BG_A      = 28,
    SCTX_UNDO_PAD_MIN   = 6,
    SCTX_UNDO_GAP_MIN   = 6,
    SCTX_UNDO_BTN_PAD_M = 8,
    SCTX_UNDO_X_MIN     = 18,
};

static const f32 SCTX_PAD_DP        = 5.0f;
static const f32 SCTX_ROW_H_DP      = 26.0f;
static const f32 SCTX_W_DP          = 188.0f;
static const f32 SCTX_UNDO_BAR_DP   = 28.0f;
static const f32 SCTX_UNDO_PAD_DP   = 8.0f;
static const f32 SCTX_UNDO_GAP_DP   = 6.0f;
static const f32 SCTX_UNDO_BPAD_DP  = 10.0f;
static const f32 SCTX_UNDO_X_DP     = 20.0f;

static void note_sess_ctx_close(NoteSessionsUi *s) {
    if (!s) return;
    s->ctx_open = 0;
    s->ctx_just_opened = 0;
    s->ctx_name[0] = 0;
}

static void note_sessions_sync_dirty(NoteApp *app, NoteSessionsUi *s) {
    if (!app || !s) return;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3 && v3->sessions_ui_dirty) {
        s->dirty = 1;
        v3->sessions_ui_dirty = 0;
    }
    if (s->dirty) note_sessions_refresh(app, s);
}

static b32 note_sess_ctx_handle_keys(NoteSessionsUi *s, const OS_Input *inp, b32 *out_redraw) {
    if (!s || !s->ctx_open) return 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) {
            note_sess_ctx_close(s);
            if (out_redraw) *out_redraw = 1;
            break;
        }
    }
    return 1;
}

static void note_sess_ctx_open(NoteSessionsUi *s, i32 mx, i32 my, const NoteNamedSessInfo *it) {
    if (!s || !it || !it->name[0]) return;
    s->ctx_open = 1;
    s->ctx_just_opened = 1;
    s->ctx_x = mx;
    s->ctx_y = my;
    s->ctx_pinned = it->pinned ? 1 : 0;
    cstr_copy_cstr(s->ctx_name, (isize)sizeof(s->ctx_name), it->name);
}

static b32 note_sess_do_undo_delete(NoteApp *app, NoteSessionsUi *s) {
    if (!app || !s) return 0;
    if (!note_named_sess_undo_delete(app)) return 0;
    note_sess_ctx_close(s);
    s->dirty = 1;
    note_sessions_refresh(app, s);
    return 1;
}

static void note_sess_draw_undo_bar(NoteUi *ui, UiFrame *puf, NoteSessionsUi *s,
                                    Rect *io_area, const NotePopFonts *pf, b32 allow_click) {
    if (!ui || !ui->app || !puf || !s || !io_area) return;
    NoteApp *app = ui->app;
    char uname[NOTE_NAMED_SESS_NAME_CAP];
    if (!note_named_sess_can_undo_delete(app, uname, (isize)sizeof(uname))) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;
    i32 bar_h = ui_sc(z, SCTX_UNDO_BAR_DP, SCTX_UNDO_BAR_MIN_H);
    i32 pad = ui_sc(z, SCTX_UNDO_PAD_DP, SCTX_UNDO_PAD_MIN);
    i32 gap = ui_sc(z, SCTX_UNDO_GAP_DP, SCTX_UNDO_GAP_MIN);
    i32 bpad = ui_sc(z, SCTX_UNDO_BPAD_DP, SCTX_UNDO_BTN_PAD_M);
    i32 xsz = ui_sc(z, SCTX_UNDO_X_DP, SCTX_UNDO_X_MIN);
    if (io_area->h < bar_h + gap) return;

    Rect bar = rect_cut_bottom(io_area, bar_h);
    (void)rect_cut_bottom(io_area, gap);

    Color tint = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, SCTX_UNDO_BG_A);
    draw_rect_fill(c, bar, tint);
    draw_rect_outline(c, bar, th->accent_bg, 1);

    Rect inner = rect_pad(bar, SCTX_MARGIN_PX);
    Rect xr = rect_cut_right(&inner, xsz);
    (void)rect_cut_right(&inner, SCTX_MARGIN_PX);

    Str ulbl = note_tr(app, STR("Undo"));
    i32 uw = os_text_width(OS_FONT_BOLD, pf->f11, ulbl) + bpad * 2;
    Rect ur = rect_cut_right(&inner, i32_min(uw, i32_max(1, inner.w)));
    (void)rect_cut_right(&inner, gap);

    b32 do_undo = 0;
    b32 do_dismiss = 0;
    if (ui_button(puf, ur, ulbl, pf->f11, 1, 1, 1, 0).clicked && allow_click) do_undo = 1;
    UiBtnResult xres = ui_icon_button(puf, xr, DRAW_ICON_CLOSE, 1, 0, 0, 1);
    if (xres.hovered) {
        note_chrome_set_tooltip(ui, &app->anchors, xr, note_tr(app, STR("Dismiss")), 1);
    }
    if (xres.clicked && allow_click) do_dismiss = 1;

    if (inner.w > pad) {
        Str msg = str_fmt(&app->frame, "Deleted '%s'", uname);
        Str fit = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf->f11,
                                     msg, i32_max(1, inner.w - pad));
        canvas_push_clip(c, inner);
        draw_text(c, OS_FONT_REGULAR, pf->f11, inner.x + pad / 2,
                  inner.y + (inner.h - pf->fm11.line_height) / 2, fit, th->text);
        canvas_pop_clip(c);
    }

    if (do_undo) {
        if (note_sess_do_undo_delete(app, s)) *ui->f.needs_redraw = 1;
    } else if (do_dismiss) {
        note_named_sess_trash_clear(app);
        *ui->f.needs_redraw = 1;
    }
}

static Rect note_sess_ctx_calc_rect(const NoteSessionsUi *s, Rect parent_r,
                                    i32 win_w, i32 win_h, f32 z, i32 item_cnt) {
    i32 pad = ui_sc(z, SCTX_PAD_DP, SCTX_PAD_MIN);
    i32 rh = ui_sc(z, SCTX_ROW_H_DP, SCTX_ROW_MIN_H);
    i32 mw = ui_sc(z, SCTX_W_DP, SCTX_MIN_W);
    i32 mh = pad * 2 + rh * item_cnt;
    Rect clamp_r = (parent_r.w >= mw + SCTX_MARGIN_PX * 2 && parent_r.h >= mh + SCTX_MARGIN_PX * 2)
                       ? rect_pad(parent_r, SCTX_MARGIN_PX)
                       : rect_make(SCTX_MARGIN_PX, SCTX_MARGIN_PX,
                                   i32_max(mw, win_w - SCTX_MARGIN_PX * 2),
                                   i32_max(mh, win_h - SCTX_MARGIN_PX * 2));
    return rect_clamp_in(rect_make(s->ctx_x, s->ctx_y, mw, mh), clamp_r, 0);
}

static b32 note_sess_ctx_mouse_over(const NoteApp *app, const NoteSessionsUi *s, Rect parent_r,
                                    i32 win_w, i32 win_h, f32 z, i32 mx, i32 my) {
    if (!app || !s || !s->ctx_open || !s->ctx_name[0]) return 0;
    i32 cnt = (note_sessions_open_tab_count(app) > 0) ? (i32)SCTX_MAX_ITEMS : (i32)SCTX_ITEMS_NO_UPD;
    Rect menu_r = note_sess_ctx_calc_rect(s, parent_r, win_w, win_h, z, cnt);
    return ui_region_contains(menu_r, mx, my);
}

static void note_sess_ctx_draw_and_handle(NoteUi *ui, UiFrame *puf, NoteSessionsUi *s,
                                          Rect parent_r, i32 f12, b32 allow_click) {
    if (!ui || !ui->app || !puf || !s || !s->ctx_open || !s->ctx_name[0]) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;

    b32 can_update = (note_sessions_open_tab_count(app) > 0) ? 1 : 0;
    const char *labels[SCTX_MAX_ITEMS];
    i32 act_map[SCTX_MAX_ITEMS];
    i32 cnt = 0;
    labels[cnt] = note_tr_c(app, "Open Session");
    act_map[cnt++] = SCTX_ACT_OPEN;
    labels[cnt] = note_tr_c(app, s->ctx_pinned ? "Unpin Session" : "Pin Session");
    act_map[cnt++] = SCTX_ACT_PIN;
    if (can_update) {
        labels[cnt] = note_tr_c(app, "Update with Current Tabs");
        act_map[cnt++] = SCTX_ACT_UPDATE;
    }
    labels[cnt] = note_tr_c(app, "Delete Session");
    act_map[cnt++] = SCTX_ACT_DELETE;

    i32 pad = ui_sc(z, SCTX_PAD_DP, SCTX_PAD_MIN);
    i32 rh = ui_sc(z, SCTX_ROW_H_DP, SCTX_ROW_MIN_H);
    Rect menu_r = note_sess_ctx_calc_rect(s, parent_r, c->w, c->h, z, cnt);
    s->ctx_rect = menu_r;

    draw_soft_shadow(c, menu_r, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, menu_r, th->bar_bg);
    draw_rect_outline(c, menu_r, th->bar_border, 1);

    b32 menu_click = (allow_click && !s->ctx_just_opened) ? 1 : 0;
    UiMenuResult mr = ui_menu_list(puf, menu_r, pad, rh, f12, labels, cnt, IDX_NONE, menu_click);

    if (mr.clicked_idx >= 0 && mr.clicked_idx < cnt) {
        char target[NOTE_NAMED_SESS_NAME_CAP];
        cstr_copy_cstr(target, (isize)sizeof(target), s->ctx_name);
        i32 act = act_map[mr.clicked_idx];
        note_sess_ctx_close(s);
        if (act == SCTX_ACT_OPEN) {
            NoteNamedSessInfo tmp;
            mem_zero(&tmp, sizeof(tmp));
            cstr_copy_cstr(tmp.name, (isize)sizeof(tmp.name), target);
            note_sessions_do_load(app, &tmp);
        } else if (act == SCTX_ACT_PIN) {
            note_sessions_do_toggle_pin(app, s, target);
        } else if (act == SCTX_ACT_UPDATE) {
            note_sessions_do_save_str(app, s, str_from_cstr(target), 0);
        } else if (act == SCTX_ACT_DELETE) {
            note_sessions_do_delete(app, s, target);
        }
        *ui->f.needs_redraw = 1;
        return;
    }

    if (menu_click && !ui_region_contains(menu_r, inp->mouse_x, inp->mouse_y) &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_sess_ctx_close(s);
        *ui->f.needs_redraw = 1;
        return;
    }
    s->ctx_just_opened = 0;
}
