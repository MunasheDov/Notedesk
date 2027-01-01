#pragma once

/* app/note_find_bar.h — Inline Find, Replace & Go to Line bar (included by note_chrome.h). */

static void chrome_find_reset_cache(NoteApp *app) {
    app->find_query_hash = 0;
    app->find_count_gen = 0;
    app->find_count_tab_uid = 0;
    app->find_count_capped = 0;
    app->find_regex_err = 0;
    app->find_wrap_locked = 0;
    app->find_wrap_lock_dir = 0;
}
static void chrome_find_step_ex(NoteApp *app, NoteTab *tab, b32 backward, b32 is_repeat) {
    if (!app || !tab || tab->is_diff || app->find_box.len <= 0) return;
    Str q = textbox_str(&app->find_box);
    i64 sel_lo = tab->doc.cursor, sel_hi = tab->doc.cursor;
    (void)doc_sel_range(&tab->doc, &sel_lo, &sel_hi);
    i64 start_from = backward ? sel_lo : sel_hi, lo = 0, hi = 0;
    b32 bad = 0;
    b32 found = app->find_regex
        ? doc_find_next_regex(&tab->doc, q, start_from, app->find_case_sensitive, backward, &lo, &hi, &bad)
        : doc_find_next_ex(&tab->doc, q, start_from, app->find_case_sensitive, app->find_whole_word, backward, &lo, &hi);
    app->find_regex_err = app->find_regex ? bad : 0;
    if (!found) {
        app->find_wrap_locked = 0;
        app->find_wrap_lock_dir = 0;
        note_app_set_status(app, note_tr_c(app, bad ? "Invalid regular expression" : "No matches found"));
        return;
    }
    b32 wrapped = backward ? (lo >= start_from) : (lo < start_from);
    if (is_repeat && wrapped) {
        app->find_wrap_locked = 1;
        app->find_wrap_lock_dir = backward ? -1 : 1;
        note_app_set_status(app, note_tr_c(app, backward ? "Start of file \xE2\x80\x94 press again to wrap"
                                                         : "End of file \xE2\x80\x94 press again to wrap"));
        return;
    }
    app->find_wrap_locked = 0;
    app->find_wrap_lock_dir = 0;
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = (hi != lo) ? 1 : 0;
    note_app_center_cursor(app, tab);
}
static void chrome_find_step(NoteApp *app, NoteTab *tab, b32 backward) { chrome_find_step_ex(app, tab, backward, 0); }
static void chrome_goto_submit(NoteApp *app, NoteTab *tab) {
    if (!tab) return;
    Str s = str_trim(textbox_str(&app->goto_box));
    if (s.len <= 0) return;
    Cut parts = str_cut(s, ':');
    i64 line_no = 1, col_no = 1;
    if (!str_parse_i64(str_trim(parts.head), &line_no)) return;
    if (parts.ok) (void)str_parse_i64(str_trim(parts.tail), &col_no);
    i64 tot = doc_total_lines(&tab->doc), ls = 0, le = 0;
    line_no = i64_clamp(1, line_no, i64_max(1, tot));
    doc_line_bounds(&tab->doc, line_no - 1, &ls, &le, 0);
    i64 off = ls;
    for (i64 c_i = 1; c_i < col_no && off < le; ++c_i) off = doc_step_right(&tab->doc, off);
    i64 prev_cur = tab->doc.cursor, prev_top = tab->top_line;
    doc_move_cursor(&tab->doc, off, 0);
    note_app_center_cursor(app, tab);
    note_tab_hist_record_jump(tab, prev_cur, prev_top, tab->doc.cursor, tab->top_line);
    app->goto_open = 0;
    app->focus = FOCUS_EDITOR;
}
static void chrome_draw_clearable_box(NoteUi *ui, ChromeAnchors *ca, Rect slot, TextBox *tb,
                                      Str placeholder, NoteFocusKind focus_kind) {
    NoteApp *app = ui->app;
    Rect clr_r = (tb->len > 0 && slot.w > slot.h * 2) ? rect_cut_right(&slot, slot.h) : rect_make(0, 0, 0, 0);
    if (ui_textbox(&ui->f, slot, tb, placeholder, app->focus == focus_kind)) {
        ca->textbox_clicked = 1;
        app->focus = focus_kind;
        *ui->f.needs_redraw = 1;
    }
    if (clr_r.w > 0) {
        UiBtnResult cr = ui_icon_button(&ui->f, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
        if (cr.clicked) {
            textbox_clear(tb);
            chrome_find_reset_cache(app);
            app->focus = focus_kind;
            ca->textbox_clicked = 1;
            *ui->f.needs_redraw = 1;
        }
        if (cr.hovered) chrome_set_tooltip(ui, ca, clr_r, note_tr(app, STR("Clear")), 1);
    }
}
static void chrome_find_toggle(NoteUi *ui, ChromeAnchors *ca, Rect *row, i32 gap_s,
                               i32 f12, Str lbl, Str tip, b32 *flag) {
    Rect r = rect_cut_left(row, chrome_btn_w(ui->f.scale, f12, lbl));
    UiBtnResult res = ui_button(&ui->f, r, lbl, f12, 1, *flag, 1, 0);
    if (res.clicked) {
        *flag = !*flag;
        chrome_find_reset_cache(ui->app);
        *ui->f.needs_redraw = 1;
    }
    if (res.hovered) chrome_set_tooltip(ui, ca, r, tip, 1);
    (void)rect_cut_left(row, gap_s);
}
static void draw_find_goto_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    if (!app->find_open && !app->goto_open) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 gap_s = ui_sc(z, (f32)NC_GAP_S, NC_GAP_XS), gap_m = ui_sc(z, (f32)NC_GAP_M, NC_GAP_S);
    i32 pad_y = gap_s, row_h = ui_sc(z, app->tw.find_bar_h, NC_MIN_BTN_H + NC_GAP_M);

    Rect bar = rect_make(0, ca->tabs_h + ca->tool_h, c->w, ca->find_h);
    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("find_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);

    if (app->goto_open) {
        Rect row = rect_pad_xy(bar, gap_m, pad_y);
        Str lbl = note_tr(app, STR("Go to line:")), go_l = note_tr(app, STR("Go"));
        Rect lr = rect_cut_left(&row, os_text_width(OS_FONT_BOLD, f12, lbl));
        draw_text(c, OS_FONT_BOLD, f12, lr.x, lr.y + (lr.h - fm12.line_height) / 2, lbl, th->text);
        (void)rect_cut_left(&row, gap_m);
        i32 bw = i32_min(ui_sc(z, NC_GOTO_BOX_DP, NC_GOTO_BOX_MIN_W), i32_max(NC_GOTO_BOX_MIN_W, row.w / NC_BOX_W_DIV));
        if (ui_textbox(&ui->f, rect_cut_left(&row, bw), &app->goto_box, note_tr(app, STR("line or line:col")), app->focus == FOCUS_GOTO)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_GOTO;
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&row, gap_s);
        if (ui_button(&ui->f, rect_cut_left(&row, chrome_btn_w(z, f12, go_l)), go_l, f12, 1, 1, 1, 0).clicked) {
            chrome_goto_submit(app, tab);
            *ui->f.needs_redraw = 1;
        }
        if (ui_icon_button(&ui->f, rect_cut_right(&row, row.h), DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
            app->goto_open = 0;
            app->focus = FOCUS_EDITOR;
            *ui->f.needs_redraw = 1;
        }
        note_surface_end(c);
        return;
    }

    b32 draw_replace = app->replace_open;
    Rect r1 = rect_pad_xy(rect_get_top(bar, row_h), gap_m, pad_y);
    i32 box_w = i32_min(ui_sc(z, NC_FIND_BOX_DP, NC_FIND_BOX_MIN_W), i32_max(NC_FIND_BOX_MIN_W, r1.w / NC_BOX_W_DIV));
    chrome_draw_clearable_box(ui, ca, rect_cut_left(&r1, box_w), &app->find_box, note_tr(app, STR("Find\xE2\x80\xA6")), FOCUS_FIND);
    (void)rect_cut_left(&r1, gap_s);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR("Aa"), note_tr(app, STR("Match Case")), &app->find_case_sensitive);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR("W"), note_tr(app, STR("Match Whole Word")), &app->find_whole_word);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR(".*"), note_tr(app, STR("Regular Expression")), &app->find_regex);
    Str prev_l = note_tr(app, STR("Prev")), next_l = note_tr(app, STR("Next")), rep_l = note_tr(app, STR("Replace"));
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, prev_l)), prev_l, f12, app->find_box.len > 0, 0, 0, 0).clicked) {
        chrome_find_step(app, tab, 1);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&r1, gap_s);
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, next_l)), next_l, f12, app->find_box.len > 0, 0, 0, 0).clicked) {
        chrome_find_step(app, tab, 0);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&r1, gap_s);
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, rep_l)), rep_l, f12, 1, app->replace_open, 1, 0).clicked) {
        app->replace_open = !app->replace_open;
        if (app->replace_open) app->focus = FOCUS_REPLACE;
        *ui->f.needs_redraw = 1;
    }
    if (ui_icon_button(&ui->f, rect_cut_right(&r1, r1.h), DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        app->find_open = 0;
        app->replace_open = 0;
        app->find_wrap_locked = 0;
        app->find_wrap_lock_dir = 0;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    }

    /* Match counter, Async Searching… or Bad regex badge */
    note_v3_draw_find_match_badge(ui, tab, &r1, f12, fm12.line_height, gap_m);

    /* Row 2: Replace controls */
    if (draw_replace) {
        Rect r2 = rect_pad_xy(rect_make(bar.x, bar.y + row_h, bar.w, row_h), gap_m, pad_y);
        Rect rbox_r = rect_cut_left(&r2, box_w);
        chrome_draw_clearable_box(ui, ca, rbox_r, &app->replace_box, note_tr(app, STR("Replace with\xE2\x80\xA6")), FOCUS_REPLACE);
        (void)rect_cut_left(&r2, gap_s);

        Str fq = textbox_str(&app->find_box), rq = textbox_str(&app->replace_box);
        Rect one_r = rect_cut_left(&r2, chrome_btn_w(z, f12, rep_l));
        if (ui_button(&ui->f, one_r, rep_l, f12, tab && app->find_box.len > 0, 0, 0, 0).clicked && tab) {
            b32 bad = 0;
            b32 ok = app->find_regex
                ? doc_replace_current_regex(&tab->doc, fq, rq, app->find_case_sensitive, ui->now_sec, &bad)
                : doc_replace_current_ex(&tab->doc, fq, rq, app->find_case_sensitive, app->find_whole_word, ui->now_sec);
            app->find_regex_err = app->find_regex ? bad : 0;
            if (ok) {
                chrome_find_step(app, tab, 0);
                note_app_refresh_tab_meta(app, tab);
            } else if (bad) {
                note_app_set_status(app, note_tr_c(app, "Invalid regular expression"));
            }
            if (ok || bad) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&r2, gap_s);

        Str rep_all_l = note_tr(app, STR("Replace All"));
        Rect all_r = rect_cut_left(&r2, chrome_btn_w(z, f12, rep_all_l));
        if (ui_button(&ui->f, all_r, rep_all_l, f12, tab && app->find_box.len > 0, 0, 0, 0).clicked && tab) {
            b32 bad = 0;
            i32 n = app->find_regex
                ? doc_replace_all_regex(&tab->doc, fq, rq, app->find_case_sensitive, ui->now_sec, &bad)
                : doc_replace_all_ex(&tab->doc, fq, rq, app->find_case_sensitive, app->find_whole_word, ui->now_sec);
            app->find_regex_err = app->find_regex ? bad : 0;
            if (bad) note_app_set_status(app, note_tr_c(app, "Invalid regular expression"));
            else {
                Str rs = note_tr_plural(app, I18N_KEY_FIND_REPLACED_ONE, I18N_KEY_FIND_REPLACED_FEW, I18N_KEY_FIND_REPLACED_MANY, n);
                note_app_set_status_fmt(app, "%.*s", (i32)rs.len, rs.cdata);
            }
            note_app_refresh_tab_meta(app, tab);
            *ui->f.needs_redraw = 1;
        }
    }

    note_surface_end(c);
}
