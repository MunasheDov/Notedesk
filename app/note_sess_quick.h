#pragma once

/*
 * app/note_sess_quick.h — Browser-Style Instant Workspace / Session Switcher Dropdown (Pure C11).
 *
 * Included by app/note_popovers.c right after app/note_sessions_pop.h.
 * Anchored directly below the top-left tab-bar Workspace pill (Vivaldi / Edge Workspaces UX):
 * 1-click session switching, live filter + instant Save As, 1-click Update Active, and
 * direct jump to the full Master-Detail Sessions Manager. Zero libc/POSIX, Win64 stack safe.
 */

enum {
    SQ_MIN_W         = 250,
    SQ_MAX_VIS_ROWS  = 8,
    SQ_PAD_MIN       = 6,
    SQ_GAP_MIN       = 4,
    SQ_INP_MIN_H     = 22,
    SQ_HDR_MIN_H     = 20,
    SQ_ROW_MIN_H     = 34,
    SQ_FTR_MIN_H     = 24,
    SQ_BTN_PAD_MIN   = 8,
    SQ_SB_MIN_W      = 6,
    SQ_CHK_MIN       = 9,
    SQ_DOT_MIN_D     = 6,
    SQ_TEXT_PAD_MIN  = 6,
    SQ_PILL_PAD_MIN  = 4,
    SQ_EDGE_PAD      = 12,
    SQ_ALT_ROW_A     = 8,
    SQ_BADGE_BG_A    = 36,
    SQ_SEL_BADGE_A   = 56,
    SQ_MIN_REM_MUL   = 4,
};

static const f32 SQ_W_DP        = 324.0f;
static const f32 SQ_PAD_DP      = 8.0f;
static const f32 SQ_GAP_DP      = 6.0f;
static const f32 SQ_INP_H_DP    = 26.0f;
static const f32 SQ_HDR_H_DP    = 22.0f;
static const f32 SQ_ROW_H_DP    = 40.0f;
static const f32 SQ_FTR_H_DP    = 26.0f;
static const f32 SQ_BTN_PAD_DP  = 10.0f;
static const f32 SQ_SB_W_DP     = 8.0f;
static const f32 SQ_CHK_DP      = 11.0f;
static const f32 SQ_DOT_R_DP    = 3.0f;
static const f32 SQ_DOT_R_MIN   = 2.5f;
static const f32 SQ_HALF        = 0.5f;

static void note_sess_quick_on_open(NoteApp *app) {
    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s) return;
    s->dirty = 1;
    s->filter_focused = 1;
    note_sess_ctx_close(s);
    mem_zero(&s->scroll, sizeof(s->scroll));
    textbox_clear(&s->filter_box);
    textbox_clear(&s->name_box);
    note_sessions_sync_dirty(app, s);
    app->focus = FOCUS_SESSION_NAME;
    app->pop_kbd_idx = (s->filtered_count > 0) ? 0 : IDX_NONE;
    if (app->active_session_name[0]) {
        for (i32 fi = 0; fi < s->filtered_count; ++fi) {
            if (cstr_eq(s->items[s->filtered[fi]].name, app->active_session_name)) {
                app->pop_kbd_idx = fi;
                break;
            }
        }
    }
}

static void note_sess_quick_handle_text_input(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s || !inp || s->ctx_open) return;
    note_sessions_sync_dirty(app, s);
    b32 changed = textbox_handle_input(&s->filter_box, inp, &app->frame, 0);
    if (changed) {
        note_sessions_rebuild_filter(app, s);
        mem_zero(&s->scroll, sizeof(s->scroll));
        app->pop_kbd_idx = (s->filtered_count > 0) ? 0 : IDX_NONE;
    }
    if ((changed || inp->key_count > 0 || inp->text_len > 0) && out_redraw) {
        *out_redraw = 1;
    }
}

static b32 note_sess_quick_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_SESSIONS_QUICK || inp->key_count <= 0) return 0;
    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s) return 0;
    note_sessions_sync_dirty(app, s);
    if (note_sess_ctx_handle_keys(s, inp, out_redraw)) return 1;

    f32 z = note_app_effective_scale(app);
    i32 row_h = ui_sc(z, SQ_ROW_H_DP, SQ_ROW_MIN_H);
    i32 view_h = row_h * SQ_MAX_VIS_ROWS;
    b32 consumed = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 mods = inp->keys[i].mods;
        if (k == OS_KEY_Z && (mods & OS_MOD_CTRL) != 0u &&
            textbox_str(&s->filter_box).len == 0 && note_sess_do_undo_delete(app, s)) {
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_RETURN && (mods & OS_MOD_CTRL) != 0u) {
            Str nm = str_trim(textbox_str(&s->filter_box));
            if (nm.len > 0 && note_sessions_open_tab_count(app) > 0) {
                if (note_named_sess_save(app, nm)) {
                    textbox_clear(&s->filter_box);
                    s->dirty = 1;
                    note_sessions_refresh(app, s);
                }
                if (out_redraw) *out_redraw = 1;
            }
            return 1;
        }
        i32 nav = note_pop_list_nav_key(app, k, s->filtered_count, &s->scroll,
                                        row_h, view_h, 1, out_redraw);
        if (nav == POP_NAV_ESCAPE) {
            note_app_close_popover(app, 0);
            app->focus = FOCUS_EDITOR;
            return 1;
        }
        if (nav == POP_NAV_MOVED) {
            consumed = 1;
        } else if (nav == POP_NAV_COMMIT) {
            Str q = str_trim(textbox_str(&s->filter_box));
            if (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < s->filtered_count) {
                note_sessions_do_load(app, &s->items[s->filtered[app->pop_kbd_idx]]);
                if (out_redraw) *out_redraw = 1;
            } else if (q.len > 0 && note_sessions_open_tab_count(app) > 0) {
                if (note_named_sess_save(app, q)) {
                    textbox_clear(&s->filter_box);
                    s->dirty = 1;
                    note_sessions_refresh(app, s);
                    app->pop_kbd_idx = (s->filtered_count > 0) ? 0 : IDX_NONE;
                }
                if (out_redraw) *out_redraw = 1;
            }
            return 1;
        }
    }
    return consumed;
}

static Rect note_sess_quick_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                      i32 win_w, i32 win_h, f32 z) {
    if (!app || !ca) return rect_make(0, 0, 0, 0);
    const NoteSessionsUi *s = (const NoteSessionsUi *)app->sessions_ui;
    i32 pad = ui_sc(z, SQ_PAD_DP, SQ_PAD_MIN);
    i32 gap = ui_sc(z, SQ_GAP_DP, SQ_GAP_MIN);
    i32 hdr_h = ui_sc(z, SQ_HDR_H_DP, SQ_HDR_MIN_H);
    i32 inp_h = ui_sc(z, SQ_INP_H_DP, SQ_INP_MIN_H);
    i32 row_h = ui_sc(z, SQ_ROW_H_DP, SQ_ROW_MIN_H);
    i32 ftr_h = ui_sc(z, SQ_FTR_H_DP, SQ_FTR_MIN_H);

    i32 list_rows = (s && s->filtered_count > 0) ? i32_min(s->filtered_count, SQ_MAX_VIS_ROWS) : 1;
    i32 list_h = (s && s->filtered_count > 0) ? (list_rows * row_h) : (row_h + gap);

    i32 undo_h = note_named_sess_can_undo_delete(app, 0, 0)
                     ? (ui_sc(z, SCTX_UNDO_BAR_DP, SCTX_UNDO_BAR_MIN_H) + gap)
                     : 0;
    i32 avail_w = i32_max(SQ_MIN_W, win_w - SQ_EDGE_PAD);
    i32 pw = i32_min(ui_sc(z, SQ_W_DP, SQ_MIN_W), avail_w);
    i32 want_h = pad * 2 + hdr_h + gap + inp_h + gap + 1 + gap + list_h + undo_h + gap + 1 + gap + ftr_h;
    i32 max_h = i32_max(hdr_h + inp_h + row_h + ftr_h + pad * 2,
                        win_h - ca->tabs_h - ca->status_h - SQ_EDGE_PAD);
    i32 ph = i32_min(want_h, max_h);

    const NoteAppV3State *v3 = note_app_v3_get(app);
    Rect anc = (v3 && v3->session_btn_rect.w > 0)
                   ? v3->session_btn_rect
                   : rect_make(0, 0, pw, ca->tabs_h);
    return note_pop_anchor_below(anc, 0, pw, ph, ca->tabs_h, win_w, win_h);
}

static void note_draw_sess_quick_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    if (!ui || !ui->app || !puf) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;

    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s) return;
    note_sessions_sync_dirty(app, s);

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    i32 pad = ui_sc(z, SQ_PAD_DP, SQ_PAD_MIN);
    i32 gap = ui_sc(z, SQ_GAP_DP, SQ_GAP_MIN);
    i32 hdr_h = ui_sc(z, SQ_HDR_H_DP, SQ_HDR_MIN_H);
    i32 inp_h = ui_sc(z, SQ_INP_H_DP, SQ_INP_MIN_H);
    i32 row_h = ui_sc(z, SQ_ROW_H_DP, SQ_ROW_MIN_H);
    i32 ftr_h = ui_sc(z, SQ_FTR_H_DP, SQ_FTR_MIN_H);
    i32 bpad = ui_sc(z, SQ_BTN_PAD_DP, SQ_BTN_PAD_MIN);
    i32 sb_w = ui_sc(z, SQ_SB_W_DP, SQ_SB_MIN_W);
    i32 chk_sz = ui_sc(z, SQ_CHK_DP, SQ_CHK_MIN);
    i32 tpad = ui_sc(z, (f32)SQ_TEXT_PAD_MIN, SQ_TEXT_PAD_MIN);
    i32 pill_px = ui_sc(z, (f32)SQ_PILL_PAD_MIN, SQ_PILL_PAD_MIN);
    f32 dot_r = f32_max(SQ_DOT_R_MIN, SQ_DOT_R_DP * z);
    i32 dot_d = i32_max(SQ_DOT_MIN_D, (i32)(dot_r + dot_r + SQ_HALF));
    Color warn_col = note_sessions_warn_color(th);

    Rect inner = rect_pad(pop_rect, pad);
    if (inner.w <= 0 || inner.h <= 0) return;

    i32 open_cnt = note_sessions_open_tab_count(app);
    b32 upd_active = 0;
    b32 save_clicked = 0;
    b32 open_mgr = 0;
    i32 load_idx = IDX_NONE;
    i32 pin_idx = IDX_NONE;
    i32 rclick_idx = IDX_NONE;
    i32 star_w = ui_sc(z, REC_STAR_COL_W_DP, REC_STAR_COL_W_MIN);
    b32 over_ctx = note_sess_ctx_mouse_over(app, s, pop_rect, c->w, c->h, z,
                                            ui->f.inp->mouse_x, ui->f.inp->mouse_y);
    UiFrame bg_f = *puf;
    if (over_ctx) bg_f.allow_input = 0;
    b32 row_allow = (pop_allow_click && !s->ctx_open && !over_ctx) ? 1 : 0;

    /* 1. Active workspace header + 1-click Update Active */
    Rect hdr_r = rect_cut_top(&inner, hdr_h);
    if (app->active_session_name[0] && open_cnt > 0) {
        Str ulbl = note_tr(app, STR("Update"));
        i32 uw = os_text_width(OS_FONT_BOLD, pf.f11, ulbl) + bpad * 2;
        if (hdr_r.w > uw + SQ_TEXT_PAD_MIN * SQ_MIN_REM_MUL) {
            Rect ur = rect_cut_right(&hdr_r, uw);
            (void)rect_cut_right(&hdr_r, gap);
            UiBtnResult ures = ui_button(&bg_f, ur, ulbl, pf.f11, 1, 0, 0, 0);
            if (ures.hovered) {
                Str tip = str_fmt(&app->frame, "Save current tabs into '%s'", app->active_session_name);
                note_chrome_set_tooltip(ui, &app->anchors, ur, tip, 1);
            }
            if (ures.clicked && row_allow) upd_active = 1;
        }
    }
    canvas_push_clip(c, hdr_r);
    i32 hx = hdr_r.x;
    if (app->active_session_name[0]) {
        draw_circle_aa(c, (f32)hx + dot_r, (f32)hdr_r.y + (f32)hdr_r.h * SQ_HALF,
                       dot_r, th->accent_bg, rgba(0, 0, 0, 0), 0.0f);
        hx += dot_d + gap;
    }
    Str htxt = app->active_session_name[0]
                   ? str_fmt(&app->frame, "%s \xC2\xB7 %d %s", app->active_session_name,
                             open_cnt, (open_cnt == 1) ? "tab" : "tabs")
                   : str_fmt(&app->frame, "Workspace \xC2\xB7 %d %s open",
                             open_cnt, (open_cnt == 1) ? "tab" : "tabs");
    OS_FontStyle hst = app->active_session_name[0] ? OS_FONT_BOLD : OS_FONT_REGULAR;
    draw_text(c, hst, pf.f11, hx, hdr_r.y + (hdr_r.h - pf.fm11.line_height) / 2,
              note_pop_ellipsize(&app->frame, hst, pf.f11, htxt, i32_max(1, hdr_r.x + hdr_r.w - hx)),
              app->active_session_name[0] ? th->text : th->muted_text);
    canvas_pop_clip(c);
    (void)rect_cut_top(&inner, gap);

    /* 2. Inline Filter / Quick Save-As Box + Save button */
    Rect inp_row = rect_cut_top(&inner, inp_h);
    Str q_str = str_trim(textbox_str(&s->filter_box));
    b32 exists = note_sessions_name_exists(s, q_str);
    Str slbl = note_tr(app, exists ? STR("Update") : STR("+ Save"));
    i32 sw = os_text_width(OS_FONT_BOLD, pf.f11, slbl) + bpad * 2;
    Rect sr = rect_cut_right(&inp_row, sw);
    (void)rect_cut_right(&inp_row, gap);
    b32 can_save = (q_str.len > 0 && open_cnt > 0) ? 1 : 0;
    if (ui_textbox(&bg_f, inp_row, &s->filter_box,
                   note_tr(app, STR("Switch or save workspace as\xE2\x80\xA6")),
                   app->focus == FOCUS_SESSION_NAME)) {
        app->focus = FOCUS_SESSION_NAME;
        s->filter_focused = 1;
        app->anchors.textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }
    UiBtnResult sres = ui_button(&bg_f, sr, slbl, pf.f11, can_save, can_save, 1, 0);
    if (sres.hovered) {
        Str stip = can_save
                       ? str_fmt(&app->frame, "%s '%.*s' (Ctrl+Enter)",
                                 exists ? "Update session" : "Save current tabs as",
                                 (i32)q_str.len, q_str.cdata)
                       : note_tr(app, STR("Type a workspace name to save current tabs"));
        note_chrome_set_tooltip(ui, &app->anchors, sr, stip, 1);
    }
    if (sres.clicked && row_allow && can_save) save_clicked = 1;

    (void)rect_cut_top(&inner, gap);
    draw_rect_fill(c, rect_cut_top(&inner, 1), th->bar_border);
    (void)rect_cut_top(&inner, gap);

    /* 3. Bottom Footer: Manage Sessions... + Keyboard Hint */
    if (inner.h > ftr_h + gap + 2) {
        Rect ftr_r = rect_cut_bottom(&inner, ftr_h);
        (void)rect_cut_bottom(&inner, gap);
        draw_rect_fill(c, rect_cut_bottom(&inner, 1), th->bar_border);
        (void)rect_cut_bottom(&inner, gap);

        Str mlbl = note_tr(app, STR("Manage Sessions\xE2\x80\xA6"));
        i32 mw = os_text_width(OS_FONT_BOLD, pf.f11, mlbl) + bpad * 2;
        Rect mr = rect_cut_left(&ftr_r, i32_min(mw, ftr_r.w));
        UiBtnResult mres = ui_button(&bg_f, mr, mlbl, pf.f11, 1, 0, 0, 1);
        if (mres.hovered) {
            note_chrome_set_tooltip(ui, &app->anchors, mr,
                                    note_tr(app, STR("Open full Sessions inspector & manager")), 0);
        }
        if (mres.clicked && row_allow) open_mgr = 1;

        if (ftr_r.w > SQ_TEXT_PAD_MIN * SQ_MIN_REM_MUL) {
            Str kh = STR("\xE2\x86\x91\xE2\x86\x93 Enter");
            i32 kw = os_text_width(OS_FONT_REGULAR, pf.f11, kh);
            if (kw + gap <= ftr_r.w) {
                canvas_push_clip(c, ftr_r);
                draw_text(c, OS_FONT_REGULAR, pf.f11, ftr_r.x + ftr_r.w - kw,
                          ftr_r.y + (ftr_r.h - pf.fm11.line_height) / 2, kh, th->muted_text);
                canvas_pop_clip(c);
            }
        }
    }
    note_sess_draw_undo_bar(ui, &bg_f, s, &inner, &pf, row_allow);

    /* 4. 1-Click Saved Sessions List */
    if (s->count <= 0) {
        Str msg = note_tr(app, STR("No saved sessions yet. Type a name above and press Enter."));
        canvas_push_clip(c, inner);
        draw_text(c, OS_FONT_REGULAR, pf.f11, inner.x + tpad, inner.y + gap,
                  note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11, msg, i32_max(1, inner.w - tpad * 2)),
                  th->muted_text);
        canvas_pop_clip(c);
    } else if (s->filtered_count <= 0) {
        Str msg = note_tr(app, STR("No matching sessions \xE2\x80\x94 press Enter to save as new."));
        canvas_push_clip(c, inner);
        draw_text(c, OS_FONT_REGULAR, pf.f11, inner.x + tpad, inner.y + gap,
                  note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11, msg, i32_max(1, inner.w - tpad * 2)),
                  th->muted_text);
        canvas_pop_clip(c);
    } else {
        f32 tot_h = (f32)(s->filtered_count * row_h);
        Rect sb_r = {0};
        b32 need_sb = 0;
        UiFrame list_f = {0};
        if (note_pop_begin_scroll_list(ui, &bg_f, &inner, tot_h, sb_w, bg_f.allow_input,
                                       &s->scroll, &sb_r, &need_sb, &list_f)) {
            Rect list_r = inner;
            Color alt_bg = rgba(th->text.r, th->text.g, th->text.b, SQ_ALT_ROW_A);
            canvas_push_clip(c, list_r);
            Rect rem = rect_make(list_r.x, list_r.y - (i32)s->scroll.cur_y, list_r.w, (i32)tot_h);
            for (i32 fi = 0; fi < s->filtered_count; ++fi) {
                Rect rr = rect_cut_top(&rem, row_h);
                if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
                i32 idx = s->filtered[fi];
                const NoteNamedSessInfo *it = &s->items[idx];
                if ((fi & 1) != 0) draw_rect_fill(c, rr, alt_bg);

                Rect full_rr = rr;
                b32 can_rc = (puf->allow_input && pop_allow_click && !over_ctx &&
                              ui_region_contains(list_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) ? 1 : 0;
                if (can_rc && ui->f.inp->btn_pressed[OS_MBTN_RIGHT] &&
                    ui_region_contains(full_rr, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
                    rclick_idx = idx;
                }

                Rect star_r = rect_cut_left(&rr, star_w);
                b32 is_kbd = (fi == app->pop_kbd_idx) ? 1 : 0;
                b32 is_act = (app->active_session_name[0] &&
                              cstr_eq(app->active_session_name, it->name)) ? 1 : 0;
                UiBtnResult rres = ui_list_row(&list_f, rr, STR_EMPTY, STR_EMPTY,
                                               pf.f12, is_kbd, row_allow);
                if (rres.hovered && it->preview[0]) {
                    note_chrome_set_tooltip(ui, &app->anchors, rr, str_from_cstr(it->preview), 1);
                }
                if (rres.clicked && row_allow) load_idx = idx;

                b32 on_acc = (is_kbd && !rres.hovered) ? 1 : 0;
                if (note_sessions_draw_pin_star(ui, star_r, it->pinned,
                                                list_f.allow_input,
                                                rres.hovered, on_acc) && row_allow) {
                    pin_idx = idx;
                }
                Color fg_main = on_acc ? th->accent_fg : th->text;
                Color fg_sub = on_acc ? th->accent_fg : th->muted_text;
                i32 lh1 = pf.fm12.line_height;
                i32 lh2 = pf.fm11.line_height;
                i32 ty = rr.y + i32_max(1, (rr.h - (lh1 + lh2 + 1)) / 2);
                i32 lx = rr.x + tpad;
                i32 rx = rr.x + rr.w - tpad;

                canvas_push_clip(c, rr);
                if (is_act) {
                    Rect ck_r = rect_make(lx, ty + i32_max(0, (lh1 - chk_sz) / 2), chk_sz, chk_sz);
                    draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, on_acc ? th->accent_fg : th->accent_bg);
                    lx += chk_sz + gap;
                }
                Str cnt_s = str_fmt(&app->frame, "%d %s", it->tab_count,
                                    (it->tab_count == 1) ? "tab" : "tabs");
                i32 cnt_w = os_text_width(OS_FONT_BOLD, pf.f11, cnt_s) + pill_px * 2;
                if (rx - cnt_w > lx + SQ_TEXT_PAD_MIN * SQ_MIN_REM_MUL) {
                    rx -= cnt_w;
                    Color pbg = on_acc ? rgba(th->accent_fg.r, th->accent_fg.g, th->accent_fg.b, SQ_SEL_BADGE_A)
                                       : rgba(th->text.r, th->text.g, th->text.b, SQ_BADGE_BG_A / 2);
                    (void)note_sessions_draw_pill(c, rx, ty, lh1, pf.f11, pf.fm11, pill_px,
                                                  cnt_s, pbg, on_acc ? th->accent_fg : th->bar_border, fg_sub);
                    rx -= gap;
                }
                if (it->missing_count > 0 && rx - dot_d > lx + SQ_TEXT_PAD_MIN * 2) {
                    rx -= dot_d;
                    draw_circle_aa(c, (f32)rx + dot_r, (f32)ty + (f32)lh1 * SQ_HALF,
                                   dot_r, on_acc ? th->accent_fg : warn_col, rgba(0, 0, 0, 0), 0.0f);
                    rx -= gap;
                }
                OS_FontStyle nst = (is_act || is_kbd) ? OS_FONT_BOLD : OS_FONT_REGULAR;
                draw_text(c, nst, pf.f12, lx, ty,
                          note_pop_ellipsize(&app->frame, nst, pf.f12, str_from_cstr(it->name),
                                             i32_max(1, rx - lx)),
                          fg_main);

                Str prev_s = it->preview[0] ? str_from_cstr(it->preview) : note_tr(app, STR("Saved session"));
                draw_text(c, OS_FONT_REGULAR, pf.f11, rr.x + tpad + (is_act ? (chk_sz + gap) : 0),
                          ty + lh1 + 1,
                          note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11, prev_s,
                                             i32_max(1, rr.x + rr.w - tpad - (rr.x + tpad + (is_act ? (chk_sz + gap) : 0)))),
                          fg_sub);
                canvas_pop_clip(c);
            }
            canvas_pop_clip(c);
            if (need_sb) ui_scrollbar(&bg_f, sb_r, tot_h, (f32)list_r.h, &s->scroll);
        }
    }

    if (rclick_idx >= 0 && rclick_idx < s->count) {
        note_sess_ctx_open(s, ui->f.inp->mouse_x, ui->f.inp->mouse_y, &s->items[rclick_idx]);
        *ui->f.needs_redraw = 1;
    }
    note_sess_ctx_draw_and_handle(ui, puf, s, pop_rect, pf.f12, pop_allow_click);

    if (upd_active && app->active_session_name[0]) {
        note_sessions_do_save_str(app, s, str_from_cstr(app->active_session_name), 0);
        *ui->f.needs_redraw = 1;
    } else if (save_clicked) {
        if (note_named_sess_save(app, q_str)) {
            textbox_clear(&s->filter_box);
            s->dirty = 1;
            note_sessions_refresh(app, s);
            app->pop_kbd_idx = (s->filtered_count > 0) ? 0 : IDX_NONE;
        }
        *ui->f.needs_redraw = 1;
    } else if (pin_idx >= 0 && pin_idx < s->count) {
        note_sessions_do_toggle_pin(app, s, s->items[pin_idx].name);
        *ui->f.needs_redraw = 1;
    } else if (load_idx >= 0 && load_idx < s->count) {
        note_sessions_do_load(app, &s->items[load_idx]);
        *ui->f.needs_redraw = 1;
    } else if (open_mgr) {
        note_app_toggle_popover(app, POP_SESSIONS);
        *ui->f.needs_redraw = 1;
    }
}
