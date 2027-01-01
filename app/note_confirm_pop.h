#pragma once

/* app/note_confirm_pop.h — Unsaved changes & dirty-reload confirmation modal (included by note_popovers.c). */

/* ---- Unsaved Changes Confirm-Close Modal ---- */

static void note_exec_confirm_close(NoteApp *app, b32 do_save) {
    if (!app) return;
    i32 idx = tab_h_to_idx0(app->confirm_close_tab);
    b32 quit_after = app->confirm_quit_after;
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
    if (quit_after && (!do_save || ok)) note_app_request_quit(app);
}

static void note_confirm_close_cancel(NoteApp *app, b32 *out_redraw) {
    app->confirm_quit_after = 0;
    app->confirm_replace_path[0] = 0;
    app->confirm_replace_scratch = 0;
    note_app_close_popover(app, 0);
    if (out_redraw) *out_redraw = 1;
}

static void note_draw_confirm_close_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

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
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, note_tr(app, STR("Unsaved Changes")));
    Rect body = rect_pad(client, pad);

    const char *tab_title = "document";
    if (tab_h_is_valid(app->confirm_close_tab) && tab_h_to_idx0(app->confirm_close_tab) < app->tab_count) {
        const NoteTab *ct = &app->tabs[tab_h_to_idx0(app->confirm_close_tab)];
        if (ct->display_title[0]) tab_title = ct->display_title;
    }
    Str raw_title = note_tr_fmt1(app, I18N_KEY_CONFIRM_SAVE_CHANGES_TO, str_from_cstr(tab_title));
    Str fit_title = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, f14, raw_title, body.w);
    Rect title_r = rect_cut_top(&body, fm14.line_height);
    draw_text(c, OS_FONT_BOLD, f14, title_r.x, title_r.y, fit_title, th->text);

    (void)rect_cut_top(&body, gap);
    Rect sub_r = rect_cut_top(&body, fm12.line_height);
    Str raw_sub = note_tr(app, app->confirm_replace_path[0]
                                   ? STR("Save changes before opening another file, or discard them?")
                                   : STR("Save changes before closing this tab, or discard them?"));
    Str sub_txt = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_sub, sub_r.w);
    draw_text(c, OS_FONT_REGULAR, f12, sub_r.x, sub_r.y, sub_txt, th->muted_text);

    (void)rect_cut_top(&body, msg_gap);
    Rect btn_row = rect_cut_bottom(&body, btn_h);

    Str lbl_save = note_tr(app, STR("Save"));
    Str lbl_discard = note_tr(app, STR("Discard Changes"));
    Str lbl_cancel = note_tr(app, STR("Cancel"));
    i32 bpad = ui_sc(z, POP_CONF_BTN_PAD_DP, POP_CONF_BTN_PAD_MIN);
    i32 tw_save = os_text_width(OS_FONT_BOLD, f12, lbl_save);
    i32 tw_discard = os_text_width(OS_FONT_REGULAR, f12, lbl_discard);
    i32 tw_cancel = os_text_width(OS_FONT_REGULAR, f12, lbl_cancel);
    i32 total_tw = tw_save + tw_discard + tw_cancel + gap * 2;
    i32 max_bpad = i32_max(POP_ROW_PAD_MIN, (btn_row.w - total_tw) / POP_CONF_BTN_SIDES);
    if (bpad > max_bpad) bpad = max_bpad;
    i32 w_save = tw_save + bpad * 2;
    i32 w_discard = tw_discard + bpad * 2;
    i32 w_cancel = tw_cancel + bpad * 2;

    Rect r_cancel = rect_cut_right(&btn_row, w_cancel);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_discard = rect_cut_right(&btn_row, w_discard);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_save = rect_cut_right(&btn_row, w_save);

    UiStyle danger_st = *puf->style;
    danger_st.text = th->danger_fg;
    danger_st.panel_border = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b,
                                  POP_CONF_DANGER_BDR);
    danger_st.active_border = th->danger_fg;
    danger_st.hover_bg = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b,
                              POP_CONF_DANGER_HOV);
    danger_st.active_bg = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b,
                               POP_CONF_DANGER_ACT);
    UiFrame danger_f = *puf;
    danger_f.style = &danger_st;

    b32 hit_save = ui_button(puf, r_save, lbl_save, f12, 1, 1, 1, 0).clicked;
    b32 hit_discard = ui_button(&danger_f, r_discard, lbl_discard, f12, 1, 0, 0, 0).clicked;
    b32 hit_cancel = ui_button(puf, r_cancel, lbl_cancel, f12, 1, 0, 0, 0).clicked;
    if (hit_save || hit_discard) {
        note_exec_confirm_close(app, hit_save);
        *ui->f.needs_redraw = 1;
    } else if (hit_cancel) {
        note_confirm_close_cancel(app, ui->f.needs_redraw);
    }
    canvas_pop_clip(c);
}
