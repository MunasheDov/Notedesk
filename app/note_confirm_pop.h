#pragma once

/* app/note_confirm_pop.h — Unsaved changes & dirty-reload confirmation modal (included by note_popovers.c). */

static b32 note_lang_filter_match(Str label, Str query) {
    if (query.len <= 0) return 1;
    if (query.len > label.len) return 0;
    for (isize i = 0; i + query.len <= label.len; ++i) {
        b32 ok = 1;
        for (isize j = 0; j < query.len; ++j) {
            u8 a = label.data[i + j];
            u8 b = query.data[j];
            if (a >= 'A' && a <= 'Z') a = (u8)(a + ('a' - 'A'));
            if (b >= 'A' && b <= 'Z') b = (u8)(b + ('a' - 'A'));
            if (a != b) {
                ok = 0;
                break;
            }
        }
        if (ok) return 1;
    }
    return 0;
}

static b32 note_doc_convert_indent(NoteApp *app, NoteTab *tab, b32 to_spaces, f64 now_sec) {
    if (!app || !tab || tab->doc.is_binary) return 0;
    i32 w = note_tab_effective_tab_width(app, tab);
    if (w < 1) w = IND_W_4;
    i64 total = tab->doc.total_bytes;
    if (total <= 0) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    u8 *src_buf = arena_push_raw(sc.arena, u8, (isize)total + 1);
    i64 src_len = doc_read_bytes(&tab->doc, 0, src_buf, total);
    Str src = str_make(src_buf, (isize)src_len);
    isize cap = src.len * (to_spaces ? (isize)w : 1) + 1;
    u8 *out = arena_push_raw(sc.arena, u8, cap);
    isize out_len = 0;
    b32 at_bol = 1;
    b32 changed = 0;

    for (isize i = 0; i < src.len; ) {
        u8 ch = src.data[i];
        if (ch == '\n' || ch == '\r') {
            out[out_len++] = ch;
            at_bol = 1;
            ++i;
            continue;
        }
        if (at_bol && (ch == ' ' || ch == '\t')) {
            isize start = i;
            i32 cols = 0;
            while (i < src.len && (src.data[i] == ' ' || src.data[i] == '\t')) {
                if (src.data[i] == '\t') cols += w - (cols % w);
                else ++cols;
                ++i;
            }
            if (to_spaces) {
                for (i32 k = 0; k < cols; ++k) out[out_len++] = ' ';
                if (cols != (i32)(i - start)) changed = 1;
            } else {
                i32 nt = cols / w;
                i32 ns = cols % w;
                for (i32 k = 0; k < nt; ++k) out[out_len++] = '\t';
                for (i32 k = 0; k < ns; ++k) out[out_len++] = ' ';
                if (nt + ns != (i32)(i - start)) changed = 1;
            }
            at_bol = 0;
            continue;
        }
        at_bol = 0;
        out[out_len++] = ch;
        ++i;
    }
    if (changed) {
        (void)doc_replace_range(&tab->doc, 0, total, str_make(out, out_len),
                                i64_min(tab->doc.cursor, out_len), 0, 0, now_sec);
        note_app_set_status_fmt(app, "Converted indentation to %s (%d)", to_spaces ? "Spaces" : "Tabs", w);
    } else {
        note_app_set_status_fmt(app, "Indentation already uses %s (%d)", to_spaces ? "Spaces" : "Tabs", w);
    }
    scratch_end(sc);
    return changed;
}

enum {
    POP_CONF_MODE_SINGLE = 0,
    POP_CONF_MODE_MULTI  = 1,
    POP_CONF_MODE_RELOAD = 2,

    POP_CONF_SINGLE_BTNS = 3,
    POP_CONF_MULTI_BTNS  = 5,
    POP_CONF_RELOAD_BTNS = 2,

    POP_CONF_SINGLE_SAVE = 0,
    POP_CONF_SINGLE_DISC = 1,
    POP_CONF_SINGLE_CANC = 2,

    POP_CONF_MULTI_SAVE     = 0,
    POP_CONF_MULTI_SAVE_ALL = 1,
    POP_CONF_MULTI_DISC     = 2,
    POP_CONF_MULTI_DISC_ALL = 3,
    POP_CONF_MULTI_CANC     = 4,

    POP_CONF_RELOAD_OK   = 0,
    POP_CONF_RELOAD_CANC = 1,
};

static b32 note_confirm_is_target_tab(const NoteApp *app, i32 idx) {
    if (!app || idx < 0 || idx >= app->tab_count) return 0;
    const NoteTab *t = &app->tabs[idx];
    if (!t->doc.dirty || t->is_scratch) return 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (v3 && v3->confirm_close_others_mode) {
        if (v3->confirm_close_others_keep_uid > 0 &&
            (i32)t->tab_uid == v3->confirm_close_others_keep_uid) {
            return 0;
        }
    }
    return 1;
}

static i32 note_confirm_dirty_count(const NoteApp *app) {
    if (!app) return 0;
    i32 n = 0;
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (note_confirm_is_target_tab(app, i)) ++n;
    }
    return n;
}

static void note_confirm_clear_v3(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return;
    v3->confirm_reload_mode = 0;
    v3->confirm_close_others_mode = 0;
    v3->confirm_close_others_keep_uid = 0;
    v3->confirm_focus_btn = 0;
}

static i32 note_confirm_mode(const NoteApp *app, i32 *out_dirty_n) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (v3 && v3->confirm_reload_mode) {
        if (out_dirty_n) *out_dirty_n = 1;
        return POP_CONF_MODE_RELOAD;
    }
    i32 dirty_n = note_confirm_dirty_count(app);
    if (out_dirty_n) *out_dirty_n = dirty_n;
    b32 is_multi_ctx = (app->confirm_quit_after || (v3 && v3->confirm_close_others_mode)) ? 1 : 0;
    if (is_multi_ctx && dirty_n > 1) return POP_CONF_MODE_MULTI;
    return POP_CONF_MODE_SINGLE;
}

static i32 note_confirm_btn_count(i32 mode) {
    if (mode == POP_CONF_MODE_RELOAD) return POP_CONF_RELOAD_BTNS;
    if (mode == POP_CONF_MODE_MULTI) return POP_CONF_MULTI_BTNS;
    return POP_CONF_SINGLE_BTNS;
}

static void note_confirm_continue_close_others(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!app || !v3 || !v3->confirm_close_others_mode) return;
    i32 keep_uid = v3->confirm_close_others_keep_uid;
    for (i32 i = app->tab_count - 1; i >= 0; --i) {
        const NoteTab *t = &app->tabs[i];
        if (keep_uid > 0 && (i32)t->tab_uid == keep_uid) continue;
        if (t->doc.dirty && !t->is_scratch) {
            app->confirm_close_tab = tab_h_from_idx0(i);
            app->popover = POP_CONFIRM_CLOSE;
            v3->confirm_focus_btn = 0;
            return;
        }
        note_app_close_tab(app, i, 1);
    }
    v3->confirm_close_others_mode = 0;
    v3->confirm_close_others_keep_uid = 0;
    v3->confirm_focus_btn = 0;
}

static void note_exec_confirm_reload(NoteApp *app) {
    if (!app) return;
    i32 idx = tab_h_to_idx0(app->confirm_close_tab);
    note_confirm_clear_v3(app);
    note_app_close_popover(app, 0);
    if (idx >= 0 && idx < app->tab_count) {
        if (app->active_tab != idx) app->active_tab = idx;
        (void)note_app_reload_active_tab(app);
    }
}

static void note_exec_confirm_close_all(NoteApp *app, b32 do_save) {
    if (!app) return;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    b32 quit_after = app->confirm_quit_after;
    b32 close_others = (v3 && v3->confirm_close_others_mode) ? 1 : 0;
    i32 keep_uid = close_others ? v3->confirm_close_others_keep_uid : 0;

    if (do_save) {
        for (i32 i = 0; i < app->tab_count; ++i) {
            if (!note_confirm_is_target_tab(app, i)) continue;
            if (!note_app_save_tab(app, i, 0)) {
                note_app_close_popover(app, 0);
                return;
            }
        }
    } else {
        for (i32 i = 0; i < app->tab_count; ++i) {
            if (!note_confirm_is_target_tab(app, i)) continue;
            app->tabs[i].doc.dirty = 0;
        }
    }

    note_app_close_popover(app, 0);
    if (close_others) {
        v3 = note_app_v3_ensure(app);
        if (v3) {
            v3->confirm_close_others_mode = 1;
            v3->confirm_close_others_keep_uid = keep_uid;
        }
        note_confirm_continue_close_others(app);
        return;
    }
    if (quit_after) {
        note_confirm_clear_v3(app);
        note_app_request_quit(app);
    }
}

static void note_exec_confirm_close(NoteApp *app, b32 do_save) {
    if (!app) return;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    i32 idx = tab_h_to_idx0(app->confirm_close_tab);
    b32 quit_after = app->confirm_quit_after;
    b32 close_others = (v3 && v3->confirm_close_others_mode) ? 1 : 0;
    i32 keep_uid = close_others ? v3->confirm_close_others_keep_uid : 0;
    b32 has_replace = (app->confirm_replace_path[0] != 0) ? 1 : 0;
    const char *rpath = has_replace
                            ? str_to_cstr(&app->frame, str_from_cstr(app->confirm_replace_path))
                            : 0;
    b32 rscr = app->confirm_replace_scratch;
    app->confirm_replace_path[0] = 0;
    app->confirm_replace_scratch = 0;
    note_app_close_popover(app, 0);

    if (has_replace && rpath && rpath[0]) {
        if (do_save) {
            if (idx >= 0 && idx < app->tab_count && note_app_save_tab(app, idx, 0)) {
                (void)note_app_open_path_ex(app, rpath, rscr, 1);
            }
        } else {
            if (idx >= 0 && idx < app->tab_count) {
                app->tabs[idx].doc.dirty = 0;
            }
            (void)note_app_open_path_ex(app, rpath, rscr, 1);
        }
        return;
    }

    b32 ok = (idx >= 0 && idx < app->tab_count) && (!do_save || note_app_save_tab(app, idx, 0));
    if (ok) note_app_close_tab(app, idx, 1);
    if (close_others && (!do_save || ok)) {
        v3 = note_app_v3_ensure(app);
        if (v3) {
            v3->confirm_close_others_mode = 1;
            v3->confirm_close_others_keep_uid = keep_uid;
        }
        note_confirm_continue_close_others(app);
        return;
    }
    if (quit_after && (!do_save || ok)) note_app_request_quit(app);
}

static void note_confirm_close_cancel(NoteApp *app, b32 *out_redraw) {
    app->confirm_quit_after = 0;
    app->confirm_replace_path[0] = 0;
    app->confirm_replace_scratch = 0;
    note_confirm_clear_v3(app);
    note_app_close_popover(app, 0);
    if (out_redraw) *out_redraw = 1;
}

static void note_confirm_activate_btn(NoteApp *app, i32 mode, i32 btn, b32 *out_redraw) {
    if (mode == POP_CONF_MODE_RELOAD) {
        if (btn == POP_CONF_RELOAD_OK) note_exec_confirm_reload(app);
        else note_confirm_close_cancel(app, out_redraw);
    } else if (mode == POP_CONF_MODE_MULTI) {
        if (btn == POP_CONF_MULTI_SAVE) note_exec_confirm_close(app, 1);
        else if (btn == POP_CONF_MULTI_SAVE_ALL) note_exec_confirm_close_all(app, 1);
        else if (btn == POP_CONF_MULTI_DISC) note_exec_confirm_close(app, 0);
        else if (btn == POP_CONF_MULTI_DISC_ALL) note_exec_confirm_close_all(app, 0);
        else note_confirm_close_cancel(app, out_redraw);
    } else {
        if (btn == POP_CONF_SINGLE_SAVE) note_exec_confirm_close(app, 1);
        else if (btn == POP_CONF_SINGLE_DISC) note_exec_confirm_close(app, 0);
        else note_confirm_close_cancel(app, out_redraw);
    }
    if (out_redraw) *out_redraw = 1;
}

static b32 note_confirm_pop_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_CONFIRM_CLOSE) return 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    i32 dirty_n = 0;
    i32 mode = note_confirm_mode(app, &dirty_n);
    i32 btn_n = note_confirm_btn_count(mode);
    b32 consumed = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_ESCAPE) {
            note_confirm_close_cancel(app, out_redraw);
            return 1;
        }
        if (k == OS_KEY_TAB || k == OS_KEY_RIGHT || k == OS_KEY_LEFT) {
            i32 dir = (k == OS_KEY_LEFT) ? -1 : 1;
            if (v3) {
                v3->confirm_focus_btn = (v3->confirm_focus_btn + dir + btn_n) % btn_n;
            }
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
            continue;
        }
        if (k == OS_KEY_RETURN || k == OS_KEY_SPACE) {
            i32 foc = v3 ? i32_clamp(0, v3->confirm_focus_btn, btn_n - 1) : 0;
            note_confirm_activate_btn(app, mode, foc, out_redraw);
            return 1;
        }
        if (mode == POP_CONF_MODE_RELOAD) {
            if (k == OS_KEY_R) {
                note_exec_confirm_reload(app);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
        } else {
            if (k == OS_KEY_S) {
                note_exec_confirm_close(app, 1);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if (k == OS_KEY_D || k == OS_KEY_N) {
                note_exec_confirm_close(app, 0);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
        }
    }
    return consumed;
}

static void note_draw_confirm_close_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    i32 dirty_n = 0;
    i32 mode = note_confirm_mode(app, &dirty_n);
    i32 foc = v3 ? v3->confirm_focus_btn : 0;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm14 = os_font_metrics(OS_FONT_BOLD, f14);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, POP_CONF_PAD_DP, POP_CONF_PAD_MIN);
    i32 btn_h = ui_sc(z, POP_CONF_BTN_H_DP, POP_CONF_BTN_MIN_H);
    i32 gap = ui_sc(z, POP_CONF_GAP_DP, POP_CONF_GAP_MIN);
    i32 msg_gap = ui_sc(z, POP_CONF_MSG_GAP_DP, POP_CONF_MSG_GAP_MIN);

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(puf, th, &hdr_r)) {
        note_confirm_close_cancel(app, ui->f.needs_redraw);
        canvas_pop_clip(c);
        return;
    }
    Str hdr_title = (mode == POP_CONF_MODE_RELOAD)
                        ? note_tr(app, STR("Reload from Disk?"))
                        : note_tr(app, STR("Unsaved Changes"));
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, hdr_title);
    Rect body = rect_pad(client, pad);

    const char *tab_title = "document";
    if (tab_h_is_valid(app->confirm_close_tab) && tab_h_to_idx0(app->confirm_close_tab) < app->tab_count) {
        const NoteTab *ct = &app->tabs[tab_h_to_idx0(app->confirm_close_tab)];
        if (ct->display_title[0]) tab_title = ct->display_title;
    }
    Str raw_title = (mode == POP_CONF_MODE_RELOAD)
                        ? note_tr(app, STR("Reload from Disk?"))
                        : note_tr_fmt1(app, I18N_KEY_CONFIRM_SAVE_CHANGES_TO, str_from_cstr(tab_title));
    Str fit_title = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, f14, raw_title, body.w);
    Rect title_r = rect_cut_top(&body, fm14.line_height);
    draw_text(c, OS_FONT_BOLD, f14, title_r.x, title_r.y, fit_title, th->text);

    (void)rect_cut_top(&body, gap);
    Rect sub_r = rect_cut_top(&body, fm12.line_height);
    Str raw_sub = STR_EMPTY;
    if (mode == POP_CONF_MODE_RELOAD) {
        raw_sub = str_fmt(&app->frame, "Discard unsaved edits to %s and reload from disk?", tab_title);
    } else if (mode == POP_CONF_MODE_MULTI) {
        raw_sub = str_fmt(&app->frame, "1 of %d unsaved files \xC2\xB7 Save changes before closing?", dirty_n);
    } else {
        raw_sub = note_tr(app, app->confirm_replace_path[0]
                                   ? STR("Save changes before opening another file, or discard them?")
                                   : STR("Save changes before closing this tab, or discard them?"));
    }
    Str sub_txt = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_sub, sub_r.w);
    draw_text(c, OS_FONT_REGULAR, f12, sub_r.x, sub_r.y, sub_txt, th->muted_text);

    (void)rect_cut_top(&body, msg_gap);
    Rect btn_row = rect_cut_bottom(&body, btn_h);
    i32 bpad = ui_sc(z, POP_CONF_BTN_PAD_DP, POP_CONF_BTN_PAD_MIN);

    UiStyle danger_st = *puf->style;
    danger_st.text = th->danger_fg;
    danger_st.panel_border = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b, POP_CONF_DANGER_BDR);
    danger_st.active_border = th->danger_fg;
    danger_st.hover_bg = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b, POP_CONF_DANGER_HOV);
    danger_st.active_bg = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b, POP_CONF_DANGER_ACT);
    UiFrame danger_f = *puf;
    danger_f.style = &danger_st;

    if (mode == POP_CONF_MODE_RELOAD) {
        Str lbl_rel = STR("Reload [R]");
        Str lbl_canc = STR("Cancel [Esc]");
        i32 w_rel = os_text_width(OS_FONT_BOLD, f12, lbl_rel) + bpad * 2;
        i32 w_canc = os_text_width(OS_FONT_REGULAR, f12, lbl_canc) + bpad * 2;
        Rect r_canc = rect_cut_right(&btn_row, w_canc);
        (void)rect_cut_right(&btn_row, gap);
        Rect r_rel = rect_cut_right(&btn_row, w_rel);
        if (ui_button(&danger_f, r_rel, lbl_rel, f12, 1, (foc == POP_CONF_RELOAD_OK), 1, 0).clicked) {
            note_exec_confirm_reload(app);
            *ui->f.needs_redraw = 1;
        } else if (ui_button(puf, r_canc, lbl_canc, f12, 1, (foc == POP_CONF_RELOAD_CANC), 0, 0).clicked) {
            note_confirm_close_cancel(app, ui->f.needs_redraw);
        }
    } else if (mode == POP_CONF_MODE_MULTI) {
        Str lbls[POP_CONF_MULTI_BTNS] = {
            STR("Save [S]"), STR("Save All"), STR("Discard [D]"), STR("Discard All"), STR("Cancel [Esc]")
        };
        i32 tw_sum = gap * (POP_CONF_MULTI_BTNS - 1);
        i32 tws[POP_CONF_MULTI_BTNS];
        for (i32 i = 0; i < POP_CONF_MULTI_BTNS; ++i) {
            tws[i] = os_text_width((i == 0) ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, lbls[i]);
            tw_sum += tws[i];
        }
        i32 max_bpad = i32_max(POP_ROW_PAD_MIN, (btn_row.w - tw_sum) / (POP_CONF_MULTI_BTNS * 2));
        if (bpad > max_bpad) bpad = max_bpad;
        Rect rects[POP_CONF_MULTI_BTNS];
        for (i32 i = POP_CONF_MULTI_BTNS - 1; i >= 0; --i) {
            rects[i] = rect_cut_right(&btn_row, tws[i] + bpad * 2);
            if (i > 0) (void)rect_cut_right(&btn_row, gap);
        }
        for (i32 i = 0; i < POP_CONF_MULTI_BTNS; ++i) {
            UiFrame *bf = (i == POP_CONF_MULTI_DISC || i == POP_CONF_MULTI_DISC_ALL) ? &danger_f : puf;
            if (ui_button(bf, rects[i], lbls[i], f12, 1, (foc == i), (i == 0), 0).clicked) {
                note_confirm_activate_btn(app, mode, i, ui->f.needs_redraw);
                break;
            }
        }
    } else {
        Str lbl_save = STR("Save [S]");
        Str lbl_disc = STR("Discard [D]");
        Str lbl_canc = STR("Cancel [Esc]");
        i32 tw_save = os_text_width(OS_FONT_BOLD, f12, lbl_save);
        i32 tw_disc = os_text_width(OS_FONT_REGULAR, f12, lbl_disc);
        i32 tw_canc = os_text_width(OS_FONT_REGULAR, f12, lbl_canc);
        i32 total_tw = tw_save + tw_disc + tw_canc + gap * 2;
        i32 max_bpad = i32_max(POP_ROW_PAD_MIN, (btn_row.w - total_tw) / POP_CONF_BTN_SIDES);
        if (bpad > max_bpad) bpad = max_bpad;
        Rect r_canc = rect_cut_right(&btn_row, tw_canc + bpad * 2);
        (void)rect_cut_right(&btn_row, gap);
        Rect r_disc = rect_cut_right(&btn_row, tw_disc + bpad * 2);
        (void)rect_cut_right(&btn_row, gap);
        Rect r_save = rect_cut_right(&btn_row, tw_save + bpad * 2);

        if (ui_button(puf, r_save, lbl_save, f12, 1, (foc == POP_CONF_SINGLE_SAVE), 1, 0).clicked) {
            note_exec_confirm_close(app, 1);
            *ui->f.needs_redraw = 1;
        } else if (ui_button(&danger_f, r_disc, lbl_disc, f12, 1, (foc == POP_CONF_SINGLE_DISC), 0, 0).clicked) {
            note_exec_confirm_close(app, 0);
            *ui->f.needs_redraw = 1;
        } else if (ui_button(puf, r_canc, lbl_canc, f12, 1, (foc == POP_CONF_SINGLE_CANC), 0, 0).clicked) {
            note_confirm_close_cancel(app, ui->f.needs_redraw);
        }
    }
    canvas_pop_clip(c);
}
