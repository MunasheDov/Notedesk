#pragma once

/*
 * app/note_keybinds_pop.h — Editable Keybindings Modal Popover with Live Conflict
 * Highlighting (Pure C11, zero libc, zero OS headers, Win64 stack safe).
 * Included by app/note_popovers.c after app/note_commands.h and app/note_ctx_pop.h.
 */

enum {
    KBPOP_MIN_W         = 320,
    KBPOP_MIN_H         = 220,
    KBPOP_PAD_MIN       = 6,
    KBPOP_HDR_MIN       = 20,
    KBPOP_CLOSE_MIN     = 18,
    KBPOP_SEARCH_MIN_H  = 20,
    KBPOP_FTR_MIN_H     = 16,
    KBPOP_ROW_MIN_H     = 22,
    KBPOP_CTRL_MIN_H    = 18,
    KBPOP_GAP_MIN       = 4,
    KBPOP_ROW_INSET     = 2,
    KBPOP_BTN_PAD_MIN   = 6,
    KBPOP_PILL_MIN_W    = 96,
    KBPOP_PILL_TINY_W   = 68,
    KBPOP_PILL_MAX_DIV  = 3,
    KBPOP_UNB_MIN_W     = 20,
    KBPOP_RST_MIN_W     = 42,
    KBPOP_WARN_MIN_W    = 16,
    KBPOP_TITLE_MIN_W   = 60,
    KBPOP_CAT_MIN_GAP   = 28,
    KBPOP_CONFLICT_BG_A = 34,
    KBPOP_FMT_CAP       = 64,
    KBPOP_TIP_HASH_SH   = 32,
};

static const f32 KBPOP_W_DP        = 560.0f;
static const f32 KBPOP_H_DP        = 480.0f;
static const f32 KBPOP_PAD_DP      = 10.0f;
static const f32 KBPOP_HDR_DP      = 26.0f;
static const f32 KBPOP_CLOSE_DP    = 22.0f;
static const f32 KBPOP_SEARCH_DP   = 26.0f;
static const f32 KBPOP_FTR_DP      = 20.0f;
static const f32 KBPOP_ROW_H_DP    = 28.0f;
static const f32 KBPOP_GAP_DP      = 6.0f;
static const f32 KBPOP_BTN_PAD_DP  = 8.0f;
static const f32 KBPOP_PILL_W_DP   = 134.0f;
static const f32 KBPOP_UNB_W_DP    = 24.0f;
static const f32 KBPOP_RST_W_DP    = 48.0f;
static const f32 KBPOP_WARN_W_DP   = 18.0f;

static Rect note_keybinds_calc_rect(i32 win_w, i32 win_h, f32 z) {
    i32 pw = note_pop_fit_dim(z, KBPOP_W_DP, KBPOP_MIN_W, win_w - POP_EDGE_PAD);
    i32 ph = note_pop_fit_dim(z, KBPOP_H_DP, KBPOP_MIN_H, win_h - POP_EDGE_PAD);
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static const NoteCmdDef *note_kb_find_cmd_def(u32 cmd_id) {
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    for (isize i = 0; i < cmd_count; ++i) {
        if (table[i].id == cmd_id) return &table[i];
    }
    return 0;
}

static void note_keybinds_handle_text_input(NoteApp *app, const OS_Input *inp,
                                            b32 *out_needs_redraw) {
    if (!app || !inp || app->keybind_rec_cmd != 0) return;
    if (textbox_handle_input(&app->keybind_search_box, inp, &app->frame, 0)) {
        mem_zero(&app->keybind_scroll, sizeof(app->keybind_scroll));
        if (out_needs_redraw) *out_needs_redraw = 1;
    } else if ((inp->key_count > 0 || inp->text_len > 0) && out_needs_redraw) {
        *out_needs_redraw = 1;
    }
}

static b32 note_keybinds_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec,
                                     b32 *out_redraw) {
    (void)now_sec;
    if (!app || !inp || app->popover != POP_KEYBINDS) return 0;

    if (app->keybind_rec_cmd != 0) {
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            u32 m = inp->keys[i].mods & (u32)NCMD_MOD_MASK;
            if (k == OS_KEY_NONE) continue;
            if (k == OS_KEY_ESCAPE && m == 0) {
                app->keybind_rec_cmd = 0;
                note_app_set_status(app, "Keybind recording cancelled");
                if (out_redraw) *out_redraw = 1;
                return 1;
            }

            u32 cid = app->keybind_rec_cmd;
            const NoteCmdDef *def = note_kb_find_cmd_def(cid);
            if (def && def->key != OS_KEY_NONE &&
                def->key == k && (def->mods & (u32)NCMD_MOD_MASK) == m) {
                note_keybinds_reset(app, cid);
            } else {
                note_keybinds_set(app, cid, k, m, 0);
            }
            app->keybind_rec_cmd = 0;

            char kbuf[KBPOP_FMT_CAP];
            Str fstr = note_keybinds_format(k, m, 0, kbuf, (isize)sizeof(kbuf));
            u32 other_id = CMD_NONE;
            i32 ccnt = note_keybinds_conflict_count(app, cid, &other_id);
            const NoteCmdDef *odef = (ccnt > 0) ? note_kb_find_cmd_def(other_id) : 0;
            if (odef) {
                note_app_set_status_fmt(app, "Bound %.*s (conflicts with %s)",
                                        (i32)fstr.len, fstr.cdata, odef->label);
            } else {
                note_app_set_status_fmt(app, "Bound %.*s", (i32)fstr.len, fstr.cdata);
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        return (inp->text_len > 0 || inp->key_count > 0) ? 1 : 0;
    }

    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}

static b32 note_kb_matches_filter(const NoteApp *app, const NoteCmdDef *cmd, Str q) {
    if (q.len <= 0) return 1;
    if (str_contains_nocase(str_from_cstr(cmd->label), q)) return 1;
    if (str_contains_nocase(str_from_cstr(cmd->category), q)) return 1;
    char kbuf[KBPOP_FMT_CAP];
    Str sc = note_cmd_shortcut_label(app, cmd->id, kbuf, (isize)sizeof(kbuf));
    if (sc.len > 0 && str_contains_nocase(sc, q)) return 1;
    return 0;
}

static void note_kb_set_conflict_tip(NoteUi *ui, ChromeAnchors *ca, Rect anchor,
                                     u32 other_id, i32 conflicts) {
    NoteApp *app = ui->app;
    const NoteCmdDef *odef = note_kb_find_cmd_def(other_id);
    const char *olbl = odef ? odef->label : "another command";
    Str tip = (conflicts > 1)
                  ? str_fmt(&app->frame, "Conflicts with: %s (+%d more)", olbl, conflicts - 1)
                  : str_fmt(&app->frame, "Conflicts with: %s", olbl);
    u64 h = hash64_bytes(tip.data, tip.len) ^
            ((u64)(u32)anchor.x << KBPOP_TIP_HASH_SH) ^ (u64)(u32)anchor.y;
    if (h != app->hover_tooltip.hover_hash) {
        app->hover_tooltip.hover_hash = h;
        app->hover_tooltip.hover_since_sec = ui->now_sec;
    }
    app->hover_tooltip.active = 1;
    app->hover_tooltip.anchor_x = anchor.x + anchor.w / 2;
    app->hover_tooltip.anchor_y = anchor.y;
    app->hover_tooltip.place_below = 0;
    cstr_copy(app->hover_tooltip.text, (isize)sizeof(app->hover_tooltip.text), tip);
    ca->hit_tooltip = 1;
}

static void note_draw_keybinds_popover(NoteUi *ui, UiFrame *puf, ChromeAnchors *ca,
                                       Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    OS_FontMetrics fm14 = os_font_metrics(OS_FONT_BOLD, f14);

    i32 pad = ui_sc(z, KBPOP_PAD_DP, KBPOP_PAD_MIN);
    i32 hdr_h = ui_sc(z, KBPOP_HDR_DP, KBPOP_HDR_MIN);
    i32 close_sz = ui_sc(z, KBPOP_CLOSE_DP, KBPOP_CLOSE_MIN);
    i32 search_h = ui_sc(z, KBPOP_SEARCH_DP, KBPOP_SEARCH_MIN_H);
    i32 ftr_h = ui_sc(z, KBPOP_FTR_DP, KBPOP_FTR_MIN_H);
    i32 row_h = ui_sc(z, KBPOP_ROW_H_DP, KBPOP_ROW_MIN_H);
    i32 gap = ui_sc(z, KBPOP_GAP_DP, KBPOP_GAP_MIN);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 btn_pad = ui_sc(z, KBPOP_BTN_PAD_DP, KBPOP_BTN_PAD_MIN);
    i32 text_pad = ui_sc(z, POP_ROW_PAD_DP, POP_ROW_PAD_MIN);

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect inner = rect_pad(pop_rect, pad);

    /* Header: Title + Reset All + Close */
    Rect hdr_r = rect_cut_top(&inner, hdr_h);
    Rect close_r = rect_center_y(rect_cut_right(&hdr_r, close_sz), close_sz);
    (void)rect_cut_right(&hdr_r, gap);

    Str rst_all_lbl = STR("Reset All");
    i32 rst_all_w = os_text_width(OS_FONT_REGULAR, f11, rst_all_lbl) + btn_pad * 2;
    if (hdr_r.w > rst_all_w + KBPOP_TITLE_MIN_W) {
        Rect rst_all_r = rect_center_y(rect_cut_right(&hdr_r, rst_all_w), close_sz);
        (void)rect_cut_right(&hdr_r, gap);
        if (ui_button(puf, rst_all_r, rst_all_lbl, f11, app->keybind_count > 0, 0, 0, 0).clicked) {
            note_keybinds_reset_all(app);
            app->keybind_rec_cmd = 0;
            note_app_set_status(app, "Reset all keybindings to defaults");
            *ui->f.needs_redraw = 1;
        }
    }

    Str raw_hdr = (app->keybind_count > 0)
                      ? str_fmt(&app->frame, "Keybindings (%d custom)", app->keybind_count)
                      : STR("Keybindings");
    Str fit_hdr = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, f14, raw_hdr, i32_max(1, hdr_r.w));
    draw_text(c, OS_FONT_BOLD, f14, hdr_r.x, hdr_r.y + (hdr_r.h - fm14.line_height) / 2,
              fit_hdr, th->text);
    if (ui_icon_button(puf, close_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }

    (void)rect_cut_top(&inner, gap);
    draw_rect_fill(c, rect_cut_top(&inner, 1), th->bar_border);
    (void)rect_cut_top(&inner, gap);

    /* Search box */
    Rect search_r = rect_cut_top(&inner, search_h);
    Rect clr_r = rect_make(0, 0, 0, 0);
    if (app->keybind_search_box.len > 0 && search_r.w > search_r.h * 2) {
        clr_r = rect_cut_right(&search_r, search_r.h);
        (void)rect_cut_right(&search_r, 2);
    }
    if (ui_textbox(puf, search_r, &app->keybind_search_box, STR("Filter commands…"),
                   app->focus == FOCUS_KEYBIND_SEARCH && app->keybind_rec_cmd == 0)) {
        app->keybind_rec_cmd = 0;
        app->focus = FOCUS_KEYBIND_SEARCH;
        ca->textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }
    if (clr_r.w > 0 && ui_icon_button(puf, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        textbox_clear(&app->keybind_search_box);
        mem_zero(&app->keybind_scroll, sizeof(app->keybind_scroll));
        app->keybind_rec_cmd = 0;
        app->focus = FOCUS_KEYBIND_SEARCH;
        ca->textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_top(&inner, gap);

    /* Footer hint */
    if (inner.h > row_h * 2 + ftr_h + gap) {
        Rect ftr_r = rect_cut_bottom(&inner, ftr_h);
        draw_rect_fill(c, rect_cut_bottom(&inner, 1), th->bar_border);
        (void)rect_cut_bottom(&inner, POP_PAD_MIN);
        Str ftr_raw = (app->keybind_rec_cmd != 0)
                          ? STR("Press a key combination to bind · Esc to cancel")
                          : STR("Click a shortcut to rebind · × to unbind · Esc to close");
        Str ftr_fit = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11, ftr_raw,
                                         i32_max(1, ftr_r.w));
        draw_text(c, OS_FONT_REGULAR, f11, ftr_r.x, ftr_r.y + (ftr_r.h - fm11.line_height) / 2,
                  ftr_fit, (app->keybind_rec_cmd != 0) ? th->text : th->muted_text);
    }

    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    i32 *matched = arena_push_raw(&app->frame, i32, cmd_count);
    Str q = str_trim(textbox_str(&app->keybind_search_box));
    i32 match_count = 0;
    for (isize i = 0; i < cmd_count; ++i) {
        if (note_kb_matches_filter(app, &table[i], q)) {
            matched[match_count++] = (i32)i;
        }
    }

    if (match_count <= 0) {
        draw_text(c, OS_FONT_REGULAR, f12, inner.x + text_pad,
                  inner.y + (row_h - fm12.line_height) / 2,
                  STR("No matching commands"), th->muted_text);
        canvas_pop_clip(c);
        return;
    }

    f32 tot_h = (f32)(match_count * row_h);
    Rect list_sb = {0};
    b32 need_sb = note_pop_split_sb(&inner, tot_h, sb_w, &list_sb);
    Rect list_r = inner;
    if (list_r.w < 1 || list_r.h < 1) {
        canvas_pop_clip(c);
        return;
    }

    note_pop_step_scroll(ui, list_r, tot_h, &app->keybind_scroll);
    UiFrame list_f = *puf;
    list_f.allow_input = pop_allow_click && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);

    i32 rst_w = i32_max(ui_sc(z, KBPOP_RST_W_DP, KBPOP_RST_MIN_W),
                        os_text_width(OS_FONT_REGULAR, f11, STR("Reset")) + btn_pad * 2);
    i32 unb_w = i32_max(ui_sc(z, KBPOP_UNB_W_DP, KBPOP_UNB_MIN_W),
                        os_text_width(OS_FONT_REGULAR, f11, STR("×")) + btn_pad * 2);
    i32 pill_w = i32_min(ui_sc(z, KBPOP_PILL_W_DP, KBPOP_PILL_MIN_W),
                         i32_max(KBPOP_PILL_TINY_W, list_r.w / KBPOP_PILL_MAX_DIV));
    i32 warn_w = ui_sc(z, KBPOP_WARN_W_DP, KBPOP_WARN_MIN_W);
    i32 ctrl_h = i32_max(KBPOP_CTRL_MIN_H, row_h - KBPOP_ROW_INSET * 2);
    i32 ctrl_gap = KBPOP_GAP_MIN;

    u32 act_rec_cmd = CMD_NONE;
    u32 act_unbind_cmd = CMD_NONE;
    u32 act_reset_cmd = CMD_NONE;

    canvas_push_clip(c, list_r);
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->keybind_scroll.cur_y,
                             list_r.w, (i32)tot_h);
    for (i32 mi = 0; mi < match_count; ++mi) {
        Rect rr = rect_cut_top(&row_rem, row_h);
        if (rr.y + rr.h <= list_r.y || rr.y >= list_r.y + list_r.h) continue;

        const NoteCmdDef *cmd = &table[matched[mi]];
        OS_Key ek = cmd->key;
        u32 em = cmd->mods;
        b32 unb = 0;
        b32 has_ovr = note_keybinds_get(app, cmd->id, &ek, &em, &unb);
        b32 is_rec = (app->keybind_rec_cmd == cmd->id);
        u32 other_id = CMD_NONE;
        i32 conflicts = note_keybinds_conflict_count(app, cmd->id, &other_id);
        b32 has_conflict = (conflicts > 0);

        if (has_conflict) {
            Color bg_t = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b, KBPOP_CONFLICT_BG_A);
            draw_rect_fill(c, rr, bg_t);
        }

        Rect rb = rr;
        (void)rect_cut_right(&rb, KBPOP_ROW_INSET);
        Rect rst_slot = rect_cut_right(&rb, rst_w);
        (void)rect_cut_right(&rb, ctrl_gap);
        Rect unb_slot = rect_cut_right(&rb, unb_w);
        (void)rect_cut_right(&rb, ctrl_gap);
        Rect pill_slot = rect_cut_right(&rb, pill_w);
        (void)rect_cut_right(&rb, ctrl_gap);
        Rect warn_slot = rect_cut_right(&rb, warn_w);
        (void)rect_cut_right(&rb, ctrl_gap);

        if (has_ovr) {
            Rect rst_r = rect_center_y(rst_slot, ctrl_h);
            if (ui_button(&list_f, rst_r, STR("Reset"), f11, 1, 0, 0, 0).clicked) {
                act_reset_cmd = cmd->id;
            }
        }
        if (!unb && ek != OS_KEY_NONE) {
            Rect unb_r = rect_center_y(unb_slot, ctrl_h);
            if (ui_button(&list_f, unb_r, STR("×"), f11, 1, 0, 0, 0).clicked) {
                act_unbind_cmd = cmd->id;
            }
        }

        char kb_buf[KBPOP_FMT_CAP];
        Str pill_raw = STR("Unbound");
        if (is_rec) {
            pill_raw = STR("Press keys…");
        } else if (!unb && ek != OS_KEY_NONE) {
            pill_raw = note_keybinds_format(ek, em, 0, kb_buf, (isize)sizeof(kb_buf));
        }
        Rect pill_r = rect_center_y(pill_slot, ctrl_h);
        i32 pill_txt_max = i32_max(1, pill_r.w - UI_BTN_PAD_X_MIN * 2 - 2);
        Str pill_txt = note_pop_ellipsize(&app->frame, (is_rec || has_ovr) ? OS_FONT_BOLD : OS_FONT_REGULAR,
                                          f11, pill_raw, pill_txt_max);

        UiFrame pill_f = list_f;
        UiStyle pill_st = *list_f.style;
        if (has_conflict && !is_rec) {
            pill_st.panel_border = th->danger_fg;
            pill_st.text = th->danger_fg;
            pill_f.style = &pill_st;
        } else if ((unb || ek == OS_KEY_NONE) && !is_rec) {
            pill_st.text = th->muted_text;
            pill_f.style = &pill_st;
        }
        UiBtnResult pill_res = ui_button(&pill_f, pill_r, pill_txt, f11, 1,
                                         is_rec || has_ovr, is_rec, 0);
        if (pill_res.clicked) {
            act_rec_cmd = cmd->id;
        }

        if (has_conflict) {
            i32 bsz = i32_min(ctrl_h, warn_w);
            Rect warn_r = rect_center_y(warn_slot, bsz);
            draw_rect_fill(c, warn_r, th->danger_fg);
            Str bang = STR("!");
            i32 bw = os_text_width(OS_FONT_BOLD, f11, bang);
            draw_text(c, OS_FONT_BOLD, f11, warn_r.x + (warn_r.w - bw) / 2,
                      warn_r.y + (warn_r.h - fm11.line_height) / 2, bang, th->accent_fg);
            if (list_f.allow_input &&
                (pill_res.hovered || ui_region_contains(warn_r, inp->mouse_x, inp->mouse_y)) &&
                !inp->btn_down[OS_MBTN_LEFT]) {
                note_kb_set_conflict_tip(ui, ca, pill_res.hovered ? pill_r : warn_r,
                                         other_id, conflicts);
            }
        }

        /* Left: muted category tag + command label */
        (void)rect_cut_left(&rb, KBPOP_ROW_INSET);
        if (rb.w > 0) {
            Str cat_s = str_from_cstr(cmd->category);
            i32 cat_w = os_text_width(OS_FONT_REGULAR, f11, cat_s);
            i32 ty11 = rb.y + (rb.h - fm11.line_height) / 2;
            i32 ty12 = rb.y + (rb.h - fm12.line_height) / 2;
            if (rb.w > cat_w + KBPOP_CAT_MIN_GAP) {
                draw_text(c, OS_FONT_REGULAR, f11, rb.x, ty11, cat_s, th->muted_text);
                (void)rect_cut_left(&rb, cat_w + gap);
            }
            Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12,
                                             str_from_cstr(cmd->label), i32_max(1, rb.w));
            draw_text(c, OS_FONT_REGULAR, f12, rb.x, ty12, fit_lbl, th->text);
        }
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->keybind_scroll);
    canvas_pop_clip(c);

    if (act_reset_cmd != CMD_NONE) {
        note_keybinds_reset(app, act_reset_cmd);
        if (app->keybind_rec_cmd == act_reset_cmd) app->keybind_rec_cmd = 0;
        *ui->f.needs_redraw = 1;
    } else if (act_unbind_cmd != CMD_NONE) {
        note_keybinds_set(app, act_unbind_cmd, OS_KEY_NONE, 0, 1);
        if (app->keybind_rec_cmd == act_unbind_cmd) app->keybind_rec_cmd = 0;
        *ui->f.needs_redraw = 1;
    } else if (act_rec_cmd != CMD_NONE) {
        app->keybind_rec_cmd = (app->keybind_rec_cmd == act_rec_cmd) ? CMD_NONE : act_rec_cmd;
        *ui->f.needs_redraw = 1;
    }
}
