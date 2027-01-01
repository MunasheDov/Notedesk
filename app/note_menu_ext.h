#pragma once

/* app/note_menu_ext.h — Dropdown menu geometry, scrolling, drawing & key nav (included by note_menu.h). */

static Rect note_menu_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                i32 win_w, i32 win_h, f32 z) {
    ArenaTemp sc = scratch_begin(0, 0);
    NoteMenuItem *items = arena_push(sc.arena, NoteMenuItem, NMENU_MAX_ITEMS);
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) {
        scratch_end(sc);
        return rect_make(0, 0, 0, 0);
    }

    i32 nav_bot = ca->tabs_h + ca->tool_h;
    NoteMenuMetrics m = note_menu_metrics(app, z);
    i32 widest = 0;
    i32 want_h = m.pad * 2;
    for (i32 i = 0; i < count; ++i) {
        if (items[i].is_sep) {
            want_h += NMENU_DIV_H;
            continue;
        }
        want_h += m.row_h;
        i32 lw = os_text_width(OS_FONT_REGULAR, m.f12, items[i].label);
        char sc_buf[NMENU_SC_CAP];
        Str sc_s = note_menu_item_shortcut(app, &items[i], sc_buf, (isize)sizeof(sc_buf));
        i32 kw = (sc_s.len > 0) ? os_text_width(OS_FONT_REGULAR, m.f12, sc_s) : 0;
        i32 rw = m.chk_col + lw + (kw > 0 ? (m.key_gap + kw) : 0) + m.text_pad;
        if (rw > widest) widest = rw;
    }
    scratch_end(sc);

    i32 avail_w = i32_max(1, win_w);
    i32 min_w = ui_sc(z, NMENU_W_DP, NMENU_MIN_W);
    i32 pw = i32_min(i32_max(min_w, widest + m.pad * 2), avail_w);
    i32 pop_top = i32_max(0, nav_bot - 1);
    i32 avail_h = i32_max(1, win_h - pop_top);
    i32 max_h = i32_min(avail_h, i32_max(POP_MIN_CLAMP_H, avail_h - POP_EDGE_PAD));
    i32 ph = i32_min(want_h, max_h);
    Rect anc = note_menu_anchor_rect(ca, app->popover);
    b32 right_align = (!app->classic_menus && !app->toolbar_auto_folded &&
                       (app->popover == POP_TOOLS || app->popover == POP_MENU_HELP)) ? 1 : 0;
    return note_pop_anchor_below(anc, right_align, pw, ph, nav_bot, win_w, win_h);
}

enum {
    NMENU_SCROLL_W_MIN     = 6,
    NMENU_SCROLL_STEP_ROWS = 3,
    NMENU_THUMB_MIN_H      = 18,
    NMENU_DEFAULT_WIN_H    = 740,
    NMENU_FALLBACK_NAV_H   = 60,
};

static const f32 NMENU_SCROLL_W_DP = 6.0f;

static i32 note_menu_total_height(const NoteMenuItem *items, i32 count, NoteMenuMetrics m) {
    i32 total_h = 0;
    for (i32 i = 0; i < count; ++i) {
        total_h += items[i].is_sep ? NMENU_DIV_H : m.row_h;
    }
    return total_h;
}

static void note_menu_ensure_sel_visible(NoteApp *app, const NoteMenuItem *items, i32 count, i32 sel_idx) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return;
    if (v3->menu_scroll_pop != app->popover) {
        v3->menu_scroll_y = 0;
        v3->menu_scroll_pop = app->popover;
    }
    if (sel_idx < 0 || sel_idx >= count) return;
    f32 z = app->zoom > 0.0f ? app->zoom : 1.0f;
    NoteMenuMetrics m = note_menu_metrics(app, z);
    i32 total_h = note_menu_total_height(items, count, m);
    i32 win_h = app->last_win_h > 0 ? app->last_win_h : NMENU_DEFAULT_WIN_H;
    i32 avail_h = i32_max(1, win_h - NMENU_FALLBACK_NAV_H);
    i32 max_h = i32_min(avail_h, i32_max(POP_MIN_CLAMP_H, avail_h - POP_EDGE_PAD));
    i32 view_h = i32_max(m.row_h, max_h - m.pad * 2);
    i32 max_scroll = i32_max(0, total_h - view_h);
    i32 sel_y = 0;
    for (i32 i = 0; i < sel_idx; ++i) {
        sel_y += items[i].is_sep ? NMENU_DIV_H : m.row_h;
    }
    i32 sel_h = items[sel_idx].is_sep ? NMENU_DIV_H : m.row_h;
    i32 scroll_y = i32_clamp(0, v3->menu_scroll_y, max_scroll);
    if (sel_y < scroll_y) {
        scroll_y = sel_y;
    } else if (sel_y + sel_h > scroll_y + view_h) {
        scroll_y = sel_y + sel_h - view_h;
    }
    v3->menu_scroll_y = i32_clamp(0, scroll_y, max_scroll);
}

static void note_menu_draw(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;

    ArenaTemp sc = scratch_begin(0, 0);
    NoteMenuItem *items = arena_push(sc.arena, NoteMenuItem, NMENU_MAX_ITEMS);
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) {
        scratch_end(sc);
        return;
    }

    NoteMenuMetrics m = note_menu_metrics(app, puf->scale);
    Rect inner = rect_pad(pop_rect, m.pad);
    i32 total_h = note_menu_total_height(items, count, m);
    b32 need_scroll = (total_h > inner.h) ? 1 : 0;
    i32 max_scroll = need_scroll ? (total_h - inner.h) : 0;

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    i32 scroll_y = 0;
    if (v3) {
        if (v3->menu_scroll_pop != app->popover) {
            v3->menu_scroll_y = 0;
            v3->menu_scroll_pop = app->popover;
        }
        if (need_scroll && puf->allow_input &&
            ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y) && ui_wheel_has_y(inp)) {
            v3->menu_scroll_y += (i32)(inp->scroll_y * (f32)(m.row_h * NMENU_SCROLL_STEP_ROWS));
            *ui->f.needs_redraw = 1;
        }
        v3->menu_scroll_y = i32_clamp(0, v3->menu_scroll_y, max_scroll);
        scroll_y = v3->menu_scroll_y;
    }

    i32 sb_w = need_scroll ? ui_sc(puf->scale, NMENU_SCROLL_W_DP, NMENU_SCROLL_W_MIN) : 0;
    Rect list_r = rect_make(inner.x, inner.y, i32_max(1, inner.w - sb_w), inner.h);

    Rect *row_rects = arena_push(sc.arena, Rect, NMENU_MAX_ITEMS);
    i32 cur_y = list_r.y - scroll_y;
    for (i32 i = 0; i < count; ++i) {
        i32 rh = items[i].is_sep ? NMENU_DIV_H : m.row_h;
        row_rects[i] = rect_make(list_r.x, cur_y, list_r.w, rh);
        cur_y += rh;
    }

    i32 hov_idx = IDX_NONE;
    if (puf->allow_input && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y)) {
        for (i32 i = 0; i < count; ++i) {
            if (!items[i].is_sep && items[i].enabled &&
                ui_region_contains(row_rects[i], inp->mouse_x, inp->mouse_y)) {
                hov_idx = i;
                break;
            }
        }
    }

    b32 mouse_moved = (!app->menu_prev_valid ||
                       inp->mouse_x != app->menu_prev_mx ||
                       inp->mouse_y != app->menu_prev_my) ? 1 : 0;
    app->menu_prev_mx = inp->mouse_x;
    app->menu_prev_my = inp->mouse_y;
    app->menu_prev_valid = 1;

    if (mouse_moved) {
        if (hov_idx >= 0) {
            app->menu_sel_idx = hov_idx;
            app->menu_kb_active = 0;
        } else if (!app->menu_kb_active) {
            app->menu_sel_idx = IDX_NONE;
        }
    }

    i32 hi_idx = IDX_NONE;
    if (app->menu_kb_active) {
        if (app->menu_sel_idx >= 0 && app->menu_sel_idx < count &&
            !items[app->menu_sel_idx].is_sep && items[app->menu_sel_idx].enabled) {
            hi_idx = app->menu_sel_idx;
        }
    } else {
        hi_idx = hov_idx;
    }

    b32 show_mnem = (app->menu_kb_active || (inp->mods & OS_MOD_ALT) != 0) ? 1 : 0;

    UiStyle hidden_st = *puf->style;
    hidden_st.text = rgba(0, 0, 0, 0);
    hidden_st.accent_fg = rgba(0, 0, 0, 0);
    hidden_st.muted = rgba(0, 0, 0, 0);

    OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, m.f12);
    i32 exec_idx = IDX_NONE;
    u32 rclick_cmd = CMD_NONE;

    canvas_push_clip(c, list_r);
    for (i32 i = 0; i < count; ++i) {
        const NoteMenuItem *it = &items[i];
        Rect rr = row_rects[i];
        if (rr.y + rr.h <= list_r.y || rr.y >= list_r.y + list_r.h) continue;
        if (it->is_sep) {
            draw_rect_fill(c, rect_make(rr.x + NMENU_DIV_PAD_X, rr.y + rr.h / 2,
                                        i32_max(0, rr.w - NMENU_DIV_PAD_X * 2), 1),
                           th->bar_border);
            continue;
        }

        UiStyle row_st = hidden_st;
        b32 is_sel = 0;
        if (i != hi_idx) {
            row_st.hover_bg = rgba(0, 0, 0, 0);
        } else if (app->menu_kb_active) {
            is_sel = 1;
            row_st.hover_bg = th->accent_bg;
        }

        UiFrame row_f = *puf;
        row_f.style = &row_st;
        row_f.allow_input = (puf->allow_input && it->enabled) ? 1 : 0;

        Str lbl = it->label;
        UiBtnResult rres = ui_list_row(&row_f, rr, lbl, STR_EMPTY, m.f12, is_sel, pop_allow_click);
        if (rres.clicked) exec_idx = i;
        if (pop_allow_click && puf->allow_input && it->cmd_id != CMD_NONE &&
            inp->btn_pressed[OS_MBTN_RIGHT] && ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) {
            rclick_cmd = it->cmd_id;
        }

        b32 kb_hi = (i == hi_idx && app->menu_kb_active) ? 1 : 0;
        Color fg = kb_hi ? th->accent_fg : th->text;
        Color sc_col = kb_hi ? th->accent_fg : th->muted_text;
        if (!it->enabled) {
            fg.a = UI_BTN_DISABLED_A;
            sc_col.a = UI_BTN_DISABLED_A;
        }

        if (it->is_toggle && it->checked) {
            Rect ck_r = rect_make(rr.x + (m.chk_col - m.chk_sz) / 2,
                                  rr.y + (rr.h - m.chk_sz) / 2, m.chk_sz, m.chk_sz);
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, fg);
        }

        char sc_buf[NMENU_SC_CAP];
        Str sc = note_menu_item_shortcut(app, it, sc_buf, (isize)sizeof(sc_buf));
        i32 sc_w = (sc.len > 0) ? os_text_width(OS_FONT_REGULAR, m.f12, sc) : 0;

        i32 ty = rr.y + (rr.h - fm_reg.line_height) / 2;
        i32 lbl_x = rr.x + m.chk_col;
        i32 lbl_max_w = i32_max(1, rr.w - m.chk_col - m.text_pad - (sc_w > 0 ? (sc_w + m.key_gap) : 0));
        Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, m.f12, lbl, lbl_max_w);

        canvas_push_clip(c, rr);
        draw_text(c, OS_FONT_REGULAR, m.f12, lbl_x, ty, fit_lbl, fg);
        if (show_mnem && it->enabled && it->mnemonic != 0) {
            note_menu_draw_mnemonic_ul(c, OS_FONT_REGULAR, m.f12, lbl_x, ty,
                                       rr.y + rr.h - NMENU_UNDER_PAD_BOT, fit_lbl,
                                       it->mnemonic, fg);
        }
        if (sc.len > 0 && rr.w > m.chk_col + sc_w + m.text_pad * 2) {
            draw_text(c, OS_FONT_REGULAR, m.f12, rr.x + rr.w - m.text_pad - sc_w, ty, sc, sc_col);
        }
        canvas_pop_clip(c);
    }
    canvas_pop_clip(c);

    if (need_scroll && sb_w > 1) {
        Rect track = rect_make(list_r.x + list_r.w + 1, inner.y, i32_max(1, sb_w - 1), inner.h);
        i32 thumb_h = i32_max(NMENU_THUMB_MIN_H, (i32)((i64)track.h * (i64)inner.h / i32_max(1, total_h)));
        thumb_h = i32_min(thumb_h, track.h);
        i32 travel = i32_max(0, track.h - thumb_h);
        i32 thumb_y = track.y + (max_scroll > 0 ? (i32)((i64)travel * (i64)scroll_y / max_scroll) : 0);
        Color sb_col = rgba(th->muted_text.r, th->muted_text.g, th->muted_text.b, UI_BTN_DISABLED_A);
        draw_rect_fill(c, rect_make(track.x, thumb_y, track.w, thumb_h), sb_col);
        if (scroll_y > 0) {
            draw_rect_fill(c, rect_make(list_r.x, list_r.y, list_r.w, 1), th->bar_border);
        }
        if (scroll_y < max_scroll) {
            draw_rect_fill(c, rect_make(list_r.x, list_r.y + list_r.h - 1, list_r.w, 1), th->bar_border);
        }
    }

    if (rclick_cmd != CMD_NONE) {
        scratch_end(sc);
        note_kbd_assign_open(app, rclick_cmd, inp->mouse_x, inp->mouse_y);
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
        return;
    }
    if (exec_idx >= 0 && exec_idx < count) {
        NoteMenuItem chosen = items[exec_idx];
        scratch_end(sc);
        note_menu_exec_item(app, &chosen, ui->now_sec);
        *ui->f.needs_redraw = 1;
        return;
    }
    scratch_end(sc);
}

/* ---- Windows Menu Hotkeys & Keyboard Navigation ---- */

b32 note_menu_try_hotkey(NoteApp *app, OS_Key k, u32 mods, b32 *out_redraw) {
    if (!app) return 0;
    u32 m = mods & (u32)NMENU_MOD_MASK;
    if (k == OS_KEY_F10 && m == 0) {
        if (note_is_menu_popover(app->popover)) {
            note_app_close_popover(app, 1);
            app->focus = FOCUS_EDITOR;
        } else {
            note_menu_open(app, POP_MENU_FILE, 1);
        }
        if (out_redraw) *out_redraw = 1;
        return 1;
    }
    if (m == OS_MOD_ALT) {
        static const OS_Key kBarKeys[NMENU_BAR_COUNT] = { OS_KEY_F, OS_KEY_E, OS_KEY_V, OS_KEY_T, OS_KEY_H };
        for (i32 i = 0; i < NMENU_BAR_COUNT; ++i) {
            if (k != kBarKeys[i]) continue;
            NotePopoverKind target = kNoteMenuCycle[i];
            if (app->popover == target) {
                note_app_close_popover(app, 1);
                app->focus = FOCUS_EDITOR;
            } else {
                note_menu_open(app, target, 1);
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}

b32 note_menu_handle_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw) {
    if (!app || !note_is_menu_popover(app->popover)) return 0;
    b32 ctrl = (mods & OS_MOD_CTRL) != 0;
    b32 alt = (mods & OS_MOD_ALT) != 0;

    if (k == OS_KEY_ESCAPE) {
        note_app_close_popover(app, 1);
        app->focus = FOCUS_EDITOR;
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    if (!ctrl && !alt && (k == OS_KEY_LEFT || k == OS_KEY_RIGHT)) {
        i32 cur_idx = 0;
        for (i32 i = 0; i < NMENU_BAR_COUNT; ++i) {
            if (kNoteMenuCycle[i] == app->popover) {
                cur_idx = i;
                break;
            }
        }
        i32 step = (k == OS_KEY_RIGHT) ? 1 : (NMENU_BAR_COUNT - 1);
        note_menu_open(app, kNoteMenuCycle[(cur_idx + step) % NMENU_BAR_COUNT], 1);
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    NoteMenuItem *items = arena_push(sc.arena, NoteMenuItem, NMENU_MAX_ITEMS);
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) {
        scratch_end(sc);
        return 0;
    }

    if (!ctrl && !alt && (k == OS_KEY_DOWN || k == OS_KEY_UP)) {
        app->menu_sel_idx = note_menu_step_enabled(items, count, app->menu_sel_idx,
                                                   (k == OS_KEY_DOWN) ? 1 : -1);
        app->menu_kb_active = 1;
        note_menu_ensure_sel_visible(app, items, count, app->menu_sel_idx);
        if (out_redraw) *out_redraw = 1;
        scratch_end(sc);
        return 1;
    }
    if (!ctrl && !alt && (k == OS_KEY_HOME || k == OS_KEY_END)) {
        app->menu_sel_idx = (k == OS_KEY_HOME) ? note_menu_first_enabled(items, count)
                                               : note_menu_last_enabled(items, count);
        app->menu_kb_active = 1;
        note_menu_ensure_sel_visible(app, items, count, app->menu_sel_idx);
        if (out_redraw) *out_redraw = 1;
        scratch_end(sc);
        return 1;
    }
    if (!ctrl && !alt && k == OS_KEY_RETURN) {
        if (app->menu_sel_idx >= 0 && app->menu_sel_idx < count) {
            NoteMenuItem chosen = items[app->menu_sel_idx];
            scratch_end(sc);
            note_menu_exec_item(app, &chosen, now_sec);
        } else {
            scratch_end(sc);
        }
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    if (!ctrl) {
        u8 ch = 0;
        if (k >= OS_KEY_A && k <= OS_KEY_Z) ch = (u8)('A' + (k - OS_KEY_A));
        else if (k >= OS_KEY_1 && k <= OS_KEY_9) ch = (u8)('1' + (k - OS_KEY_1));
        else if (k == OS_KEY_ZERO)          ch = '0';
        if (ch != 0) {
            for (i32 i = 0; i < count; ++i) {
                if (!items[i].is_sep && items[i].enabled && items[i].mnemonic == ch) {
                    NoteMenuItem chosen = items[i];
                    scratch_end(sc);
                    note_menu_exec_item(app, &chosen, now_sec);
                    if (out_redraw) *out_redraw = 1;
                    return 1;
                }
            }
        }
    }
    scratch_end(sc);
    return 0;
}

b32 note_menu_process_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw) {
    if (note_kbd_assign_is_open(app)) {
        OS_Input *kinp = arena_push(&app->frame, OS_Input, 1);
        if (!kinp) return 0;
        kinp->keys[0].key = k;
        kinp->keys[0].mods = mods;
        kinp->key_count = 1;
        return note_kbd_assign_handle_key(app, kinp, out_redraw);
    }
    if (note_menu_try_hotkey(app, k, mods, out_redraw)) return 1;
    if (note_is_menu_popover(app->popover)) {
        return note_menu_handle_key(app, k, mods, now_sec, out_redraw);
    }
    return 0;
}

static b32 note_menu_handle_inp(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || !note_is_menu_popover(app->popover)) return 0;
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        if (note_menu_process_key(app, inp->keys[i].key, inp->keys[i].mods, now_sec, out_redraw)) {
            consumed = 1;
            if (!note_is_menu_popover(app->popover)) break;
        }
    }
    return consumed;
}
