#pragma once

/*
 * app/verify_ui_extra.h — Extended Headless UI Verifier Scenarios (Pure C11).
 * Included by app/verify_ui.c after VuiSession and vui_reset_app.
 */

static b32 vui_rect_eq(Rect a, Rect b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void vui_send_key(VuiSession *s, OS_Key key, u32 mods) {
    s->inp.keys[0].key = key;
    s->inp.keys[0].mods = mods;
    s->inp.key_count = 1;
}

static i32 vui_click(VuiSession *s, const char *name, i32 x, i32 y, OS_MouseBtn btn) {
    i32 viols = 0;
    s->inp.mouse_x = x;
    s->inp.mouse_y = y;
    s->inp.btn_down[btn] = 1;
    s->inp.btn_pressed[btn] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[btn] = 0;
    s->inp.btn_released[btn] = 1;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_click_widget(VuiSession *s, const char *name, Str label) {
    i32 bx = 0;
    i32 by = 0;
    if (!ui_verify_find_widget(s->verify, label, &bx, &by, 0)) {
        vui_printf(1, "ASSERT_FAIL %s could not locate widget '%.*s'\n",
                   name, (i32)label.len, label.cdata);
        return 1;
    }
    return vui_click(s, name, bx, by, OS_MBTN_LEFT);
}

static i32 vui_send_text(VuiSession *s, const char *name, Str text) {
    isize n = isize_min(text.len, (isize)OS_INPUT_TEXT_CAP);
    if (n > 0) mem_copy(s->inp.text_utf8, text.data, (usize)n);
    s->inp.text_len = n;
    return vui_step_frame(s, name);
}

static i32 vui_expect_line(const NoteDoc *doc, i64 line_idx, Str want,
                           const char *name, const char *tag) {
    u8 buf[256];
    i64 got = doc_read_line(doc, line_idx, buf, (i64)sizeof(buf), 0, 0);
    if (!str_eq(str_make(buf, (isize)got), want)) {
        vui_printf(1, "ASSERT_FAIL %s (%s) line %lld got '%.*s' want '%.*s'\n",
                   name, tag, line_idx, (i32)got, (const char *)buf,
                   (i32)want.len, want.cdata);
        return 1;
    }
    return 0;
}

static i32 vui_ed_gutter_w(const NoteApp *app, const NoteTab *tab) {
    if (!app || !app->show_line_numbers || !tab) return 0;
    i32 digs = 1;
    for (i64 v = doc_total_lines(&tab->doc); v >= 10; v /= 10) digs++;
    if (digs < 4) digs = 4;
    i32 dw = i32_max(6, os_text_width(OS_FONT_MONO, app->editor_font_size, STR("0")));
    return digs * dw + 20;
}

static i32 vui_assert_chrome_state(const NoteApp *app, b32 expect_hidden,
                                   const char *name, const char *stage) {
    b32 is_hidden = (app->anchors.tabs_h == 0 && app->anchors.tool_h == 0 && app->anchors.status_h == 0);
    b32 is_shown = (app->anchors.tabs_h > 0 && app->anchors.tool_h > 0 && app->anchors.status_h > 0);
    if (expect_hidden ? (!app->distraction_free || !is_hidden)
                      : (app->distraction_free || !is_shown)) {
        vui_printf(1, "ASSERT_FAIL %s (%s): df=%d tabs=%d tool=%d status=%d\n",
                   name, stage, app->distraction_free, app->anchors.tabs_h,
                   app->anchors.tool_h, app->anchors.status_h);
        return 1;
    }
    return 0;
}

static b32 vui_scan_margin_borders(const VuiSession *s, i32 *out_left, i32 *out_gutter, i32 *out_right) {
    const NoteApp *app = s->app;
    const ThemePalette *th = note_app_theme(app);
    Rect er = app->anchors.editor_rect;
    if (!s->fb || er.w < 400 || er.h < 40) return 0;
    i32 row = er.y + er.h - 16;
    if (row < 0 || row >= s->h) return 0;
    const u32 *line = s->fb + (isize)row * (isize)s->w;
    u32 col_margin = color_pack_xrgb(th->gutter_bg);
    u32 col_border = color_pack_xrgb(th->gutter_border);
    u32 col_bg = color_pack_xrgb(th->bg);
    if (line[er.x + 4] != col_margin || line[er.x + er.w / 2] != col_bg) return 0;

    i32 left_b = -1;
    i32 gutter_b = -1;
    i32 right_b = -1;
    for (i32 x = er.x + 1; x < er.x + er.w - 32; ++x) {
        if (line[x] != col_border) continue;
        if (left_b < 0) left_b = x;
        else if (gutter_b < 0 && x > left_b + 8) gutter_b = x;
        else if (gutter_b >= 0) right_b = x;
    }
    if (left_b <= 0 || gutter_b <= left_b + 8 || right_b <= gutter_b + 100) return 0;
    if (out_left) *out_left = left_b;
    if (out_gutter) *out_gutter = gutter_b;
    if (out_right) *out_right = right_b;
    return 1;
}

static i32 vui_scen_wide_margin_ultrawide(VuiSession *s, const char *name) {
    i32 viols = 0;
    vui_ensure_fb(s, 2560, 1080);
    i32 auto_l = 0;
    i32 auto_r = 0;
    i32 cmp_l = 0;
    i32 cmp_r = 0;
    s->app->wide_margin = NOTE_MARGIN_AUTO;
    viols += vui_step_frame(s, name);
    if (!vui_scan_margin_borders(s, &auto_l, 0, &auto_r)) viols++;
    s->app->wide_margin = NOTE_MARGIN_COMPACT;
    viols += vui_step_frame(s, name);
    if (!vui_scan_margin_borders(s, &cmp_l, 0, &cmp_r)) viols++;
    if (auto_l > 0 && cmp_l > 0 && !(cmp_l > auto_l && cmp_r < auto_r)) {
        vui_printf(1, "ASSERT_FAIL %s COMPACT not narrower than AUTO\n", name);
        viols++;
    }
    return viols;
}

static i32 vui_scen_hidpi_2x(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    g_vui_dpi_scale = 2.0f;
    app->dpi_scale = os_detect_dpi_scale();
    vui_ensure_fb(s, 2560, 1440);
    viols += vui_step_frame(s, name);
    if (app->dpi_scale < 1.99f || note_app_effective_scale(app) < 1.99f) viols++;
    viols += vui_assert_chrome_state(app, 0, name, "hidpi_2x");
    app->active_tab = 1;
    viols += vui_step_frame(s, name);
    g_vui_dpi_scale = 1.0f;
    return viols;
}

static i32 vui_scen_distraction_free(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 0, name, "before");

    note_app_toggle_distraction_free(app);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 1, name, "on");

    vui_send_key(s, OS_KEY_F, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    if (!app->find_open || app->anchors.find_h <= 0) viols++;
    textbox_set(&app->find_box, STR("NoteDesk"));
    app->find_query_hash = 0;
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->find_open || !app->distraction_free) viols++;

    note_app_toggle_distraction_free(app);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 0, name, "off");
    return viols;
}

static i32 vui_scen_settings_margin_pin(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    viols += vui_step_frame(s, name);

    note_app_toggle_popover(app, POP_SETTINGS);
    app->settings_sub_open = SETTINGS_SUB_MARGIN;
    app->preview_kind = PREVIEW_MARGIN;
    app->preview_orig_margin = app->wide_margin;
    viols += vui_step_frame(s, name);
    if (app->pop_pinned != 1 || app->pop_pin_rect.w <= 0 || app->pop_sub_pin_rect.w <= 0) return viols + 1;

    Rect pinned_pop = app->pop_pin_rect;
    Rect pinned_sub = app->pop_sub_pin_rect;
    static const struct { const char *label; NoteMarginMode mode; } kOpts[] = {
        { "Off",                      NOTE_MARGIN_OFF },
        { "Auto (10 in / 25 cm)",     NOTE_MARGIN_AUTO },
        { "Compact (7.5 in / 19 cm)", NOTE_MARGIN_COMPACT },
        { "Wide (12 in / 30 cm)",     NOTE_MARGIN_WIDE },
    };
    for (isize k = 0; k < countof(kOpts); ++k) {
        i32 mx = 0;
        i32 my = 0;
        if (!ui_verify_find_widget(s->verify, str_from_cstr(kOpts[k].label), &mx, &my, 0) ||
            !ui_region_contains(pinned_sub, mx, my)) {
            viols++;
            continue;
        }
        s->inp.mouse_x = mx;
        s->inp.mouse_y = my;
        viols += vui_step_frame(s, name);
        if (app->pop_pinned != 1 || !vui_rect_eq(app->pop_pin_rect, pinned_pop) ||
            !vui_rect_eq(app->pop_sub_pin_rect, pinned_sub) || app->wide_margin != kOpts[k].mode) {
            vui_printf(1, "ASSERT_FAIL %s pin/preview failed on '%s'\n", name, kOpts[k].label);
            viols++;
        }
    }

    note_app_close_popover(app, 1);
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    viols += vui_step_frame(s, name);

    /* Alt+Enter distraction-free toggle */
    vui_send_key(s, OS_KEY_RETURN, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 1, name, "alt_enter_on");
    vui_send_key(s, OS_KEY_RETURN, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 0, name, "alt_enter_off");
    return viols;
}

static i32 vui_scen_binary_file(VuiSession *s, const char *name) {
    static const u8 kBin[] = {
        0x7Fu, 'E', 'L', 'F', 0x00u, 0x01u, 0x1Fu, 0x7Fu, 0x80u, 0xC0u, 0xAFu, 0xFEu, 0xFFu,
        ' ', 'A', 'S', 'C', 'I', 'I', '\t', 0xE6u, 0x97u, 0xA5u, 0xE6u, 0x9Cu, 0xACu, '\n',
        't', 'a', 'i', 'l', 0x00u, 0xFFu, '\n',
    };
    NoteApp *app = s->app;
    i32 viols = 0;
    NoteTab *t = note_app_active_tab(app);
    if (t) {
        doc_set_text_mem(&t->doc, str_make(kBin, (isize)sizeof(kBin)));
        t->lang = SYN_LANG_PLAIN;
        doc_move_cursor(&t->doc, 0, 0);
    }
    app->show_whitespace = 1;
    app->syntax_highlight = 0;
    viols += vui_step_frame(s, name);
    if (t) t->lang = SYN_LANG_C;
    app->syntax_highlight = 1;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_scen_fitts_scroll_find_caret(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    app->word_wrap = 0;
    app->scroll_smooth = 1;
    app->editor_font_size = 14;
    viols += vui_step_frame(s, name);

    /* 1. No top-level Light/Dark toggle; Fitts-flush File/New/Settings/Tab0 */
    if (ui_verify_find_widget(s->verify, STR("Light"), 0, 0, 0) ||
        ui_verify_find_widget(s->verify, STR("Dark"), 0, 0, 0)) viols++;
    UiVRect file_r = {0};
    if (!ui_verify_find_widget(s->verify, STR("File"), 0, 0, &file_r) ||
        file_r.x != 0 || file_r.y != app->anchors.tabs_h || file_r.h != app->anchors.tool_h - 1) viols++;

    app->classic_menus = 0;
    viols += vui_step_frame(s, name);
    UiVRect new_r = {0};
    if (!ui_verify_find_widget(s->verify, STR("New"), 0, 0, &new_r) ||
        new_r.x != 0 || new_r.y != app->anchors.tabs_h || new_r.h != app->anchors.tool_h - 1) viols++;

    app->classic_menus = 1;
    viols += vui_step_frame(s, name);
    Rect set_r = app->anchors.settings_btn;
    if (set_r.x + set_r.w != s->w || set_r.y != app->anchors.tabs_h || set_r.h != app->anchors.tool_h - 1) viols++;

    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || v3->session_btn_rect.x != 0 || v3->session_btn_rect.y != 0 ||
        v3->session_btn_rect.w <= 0 || v3->session_btn_rect.h != app->anchors.tabs_h) viols++;
    UiVRect tab0_r = {0};
    if (ui_verify_find_widget(s->verify, str_from_cstr(app->tabs[0].display_title), 0, 0, &tab0_r)) {
        i32 want_x = v3 ? (v3->session_btn_rect.x + v3->session_btn_rect.w) : 0;
        if (tab0_r.x != want_x || tab0_r.y != 0 || tab0_r.h != app->anchors.tabs_h) viols++;
    }

    /* 2. Smooth scroll glide + settle + Ctrl+F vertical centering */
    NoteTab *tab = note_app_active_tab(app);
    if (tab) {
        ArenaTemp tmp = scratch_begin(0, 0);
        char *big = arena_push_raw(tmp.arena, char, 16384);
        StrBuf sb = sb_from_buf(big, 16384);
        for (i32 li = 0; li < 120; ++li) {
            if (li == 60) sb_cstr(&sb, "TARGET_NEEDLE_LINE_60 alpha beta gamma\n");
            else sb_fmt(&sb, "line %03d regular content for smooth scroll & find test\n", li);
        }
        doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
        scratch_end(tmp);
        tab->top_line = 0;
        tab->scroll_px_off = 0.0f;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;

        s->inp.mouse_x = app->anchors.editor_rect.x + 120;
        s->inp.mouse_y = app->anchors.editor_rect.y + 120;
        s->inp.scroll_y = 2.0f;
        viols += vui_step_frame(s, name);
        if (f32_abs(tab->scroll_rem_px) <= 1.0f && f32_abs(tab->scroll_vel_px) <= 1.0f) viols++;
        for (i32 f = 0; f < 45; ++f) {
            viols += vui_step_frame(s, name);
            if (f32_abs(tab->scroll_rem_px) < 0.05f && f32_abs(tab->scroll_vel_px) < 0.05f) break;
        }
        if (tab->top_line <= 0) viols++;

        tab->top_line = 0;
        tab->scroll_px_off = 0.0f;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        doc_move_cursor(&tab->doc, 0, 0);
        app->scroll_smooth = 0;
        note_app_open_find(app, 0);
        textbox_set(&app->find_box, STR("TARGET_NEEDLE_LINE_60"));
        vui_send_key(s, OS_KEY_RETURN, 0);
        viols += vui_step_frame(s, name);
        if (doc_line_from_offset(&tab->doc, tab->doc.cursor) != 60 || tab->top_line < 30 || tab->top_line > 58) {
            vui_printf(1, "ASSERT_FAIL %s Ctrl+F did not center line 60\n", name);
            viols++;
        }
    }
    return viols;
}

static i32 vui_scen_polish_popovers_and_hscroll(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    app->word_wrap = 0;
    doc_set_text_mem(&tab->doc, STR(
        "int very_long_identifier_for_horizontal_scrollbar_testing_0123456789"
        "_abcdefghijklmnopqrstuvwxyz_ABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789 = 42;\nshort line\n"));
    viols += vui_step_frame(s, name);

    /* Right-click editor -> CTX_EDITOR + Down + Esc */
    viols += vui_click(s, name, app->anchors.editor_rect.x + 120, app->anchors.editor_rect.y + 40, OS_MBTN_RIGHT);
    if (app->popover != POP_CONTEXT || app->ctx_kind != CTX_EDITOR) viols++;
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);

    /* Click status-bar indent pill -> POP_INDENT */
    if (app->anchors.indent_btn.w > 0) {
        viols += vui_click(s, name, app->anchors.indent_btn.x + app->anchors.indent_btn.w / 2,
                           app->anchors.indent_btn.y + app->anchors.indent_btn.h / 2, OS_MBTN_LEFT);
        if (app->popover != POP_INDENT) viols++;
        vui_send_key(s, OS_KEY_ESCAPE, 0);
        viols += vui_step_frame(s, name);
    }

    /* F1 -> POP_HELP, Esc, then Find/Replace Tab focus cycle */
    vui_send_key(s, OS_KEY_F1, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_HELP) viols++;
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);

    note_app_open_find(app, 1);
    textbox_set(&app->find_box, STR("very_long"));
    textbox_set(&app->replace_box, STR("short_id"));
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_TAB, 0);
    viols += vui_step_frame(s, name);
    if (app->focus != FOCUS_REPLACE) viols++;
    return viols;
}

static i32 vui_scen_command_palette_and_drop(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_P, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_PALETTE || app->focus != FOCUS_PALETTE) viols++;

    NoteTab *t_wrap = note_app_active_tab(app);
    b32 orig_wrap = note_tab_effective_word_wrap(app, t_wrap);
    textbox_set(&app->palette_box, STR("tww"));
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE || note_tab_effective_word_wrap(app, t_wrap) == orig_wrap) viols++;

    vui_send_key(s, OS_KEY_P, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) viols++;

    s->inp.drag_hovering = 1;
    viols += vui_step_frame(s, name);
    s->inp.drag_hovering = 0;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_scen_markdown_raw_and_wysiwyg(VuiSession *s, const char *name) {
    static const char kMdDoc[] =
        "- [ ] Unchecked task item\n"
        "```c\n"
        "int main(void) {\n"
        "    return 42;\n"
        "}\n"
        "```\n"
        "# NoteDesk Markdown\n"
        "## Live Preview & Code\n"
        "Prose with **bold**, *italic*, ~~strike~~, `inline()`, and [Docs](https://example.com).\n"
        "> Quoted block line\n"
        "---\n"
        "- Bullet item one\n"
        "- [x] Completed task item\n"
        "```\nimport os\ndef greet():\n    return True\n```\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    app->wide_margin = NOTE_MARGIN_OFF;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    doc_set_text_mem(&tab->doc, str_from_cstr(kMdDoc));
    cstr_copy_cstr(tab->path, PATH_CAP, "/docs/notes.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "notes.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 0;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    viols += vui_step_frame(s, name);
    if (!ui_verify_find_widget(s->verify, STR("WYSIWYG"), 0, 0, 0)) {
        vui_printf(1, "ASSERT_FAIL %s missing toolbar WYSIWYG toggle\n", name);
        viols++;
    }

    /* Ctrl+Shift+M -> WYSIWYG */
    vui_send_key(s, OS_KEY_M, OS_MOD_CTRL | OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (!tab->md_wysiwyg) viols++;

    /* Direct 1-click task checkbox on line 0 + Ctrl+Z undo */
    Rect er = app->anchors.editor_rect;
    f32 dpi = (app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + 4;
    i32 base_x = er.x + vui_ed_gutter_w(app, tab) + 8;
    i32 row0_cy = er.y + 6 + lh / 2;
    viols += vui_click(s, name, base_x + 6, row0_cy, OS_MBTN_LEFT);
    viols += vui_expect_line(&tab->doc, 0, STR("- [x] Unchecked task item"), name, "wy_chk");
    vui_send_key(s, OS_KEY_Z, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 0, STR("- [ ] Unchecked task item"), name, "wy_chk_undo");

    /* Direct 1-click Copy button on line 1 fenced code card header */
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    g_vui_clip[0] = 0;
    i32 code_top_pad = ui_sc(dpi, 6.0f, 4);
    i32 hdr_h = i32_max(lh, ui_sc(dpi, 24.0f, 20));
    i32 copy_x = er.x + er.w - ui_sc(dpi, 48.0f, 36);
    i32 copy_y = er.y + 6 + lh + code_top_pad + hdr_h / 2;
    viols += vui_click(s, name, copy_x, copy_y, OS_MBTN_LEFT);
    if (str_find_nocase_from(str_from_cstr(g_vui_clip), STR("return 42;"), 0) < 0) {
        vui_printf(1, "ASSERT_FAIL %s clicking fenced code Copy button failed (clip='%s')\n", name, g_vui_clip);
        viols++;
    }

    /* Active-line raw reveal on H1 + toggle WYSIWYG back off */
    doc_move_cursor(&tab->doc, 65, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_M, OS_MOD_CTRL | OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (tab->md_wysiwyg != 0) viols++;
    return viols;
}

static i32 vui_scen_previews_and_click_open(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    char p1[PATH_CAP];
    char p2[PATH_CAP];
    cstr_fmt(p1, PATH_CAP, "%s/vui_recent_a.txt", app->config_dir);
    cstr_fmt(p2, PATH_CAP, "%s/vui_recent_b.c", app->config_dir);
    os_fs_mkdir_p(app->config_dir);
    (void)os_fs_write_file_atomic(p1, (const u8 *)"Scratch preview line 1\nSecond line\n", 35);
    (void)os_fs_write_file_atomic(p2, (const u8 *)"#include <stdint.h>\nint add(int a, int b) { return a + b; }\n", 60);

    app->recent_count = 0;
    note_app_record_recent(app, p2, "vui_recent_b.c", 0);
    note_app_record_recent(app, p1, "Scratch preview line 1", 1);

    /* Hover Recent row 0 -> floating preview card + middle-click opens new tab */
    note_app_toggle_popover(app, POP_RECENT);
    viols += vui_step_frame(s, name);
    i32 rx = 0;
    i32 ry = 0;
    if (ui_verify_find_widget(s->verify, STR("Scratch preview line 1"), &rx, &ry, 0)) {
        s->inp.mouse_x = rx;
        s->inp.mouse_y = ry;
        viols += vui_step_frame(s, name);
        s->now_sec += 0.30;
        viols += vui_step_frame(s, name);
        if (recent_h_to_idx0(app->recent_hover) != 0) viols++;
        i32 tabs_before = app->tab_count;
        viols += vui_click(s, name, rx, ry, OS_MBTN_MIDDLE);
        if (app->tab_count != tabs_before + 1) viols++;
    }

    /* Left-click Recent row 1 -> replaces active tab */
    note_app_toggle_popover(app, POP_RECENT);
    viols += vui_step_frame(s, name);
    if (ui_verify_find_widget(s->verify, STR("vui_recent_b.c"), &rx, &ry, 0)) {
        i32 tabs_before = app->tab_count;
        viols += vui_click(s, name, rx, ry, OS_MBTN_LEFT);
        NoteTab *act = note_app_active_tab(app);
        if (app->tab_count != tabs_before || !act || !cstr_eq(act->path, p2)) viols++;
    }

    /* Hover tab 0 past 0.45s dwell -> window preview tooltip */
    UiVRect tab0_r = {0};
    if (ui_verify_find_widget(s->verify, str_from_cstr(app->tabs[0].display_title), 0, 0, &tab0_r)) {
        s->inp.mouse_x = tab0_r.x + 12;
        s->inp.mouse_y = tab0_r.y + tab0_r.h / 2;
        viols += vui_step_frame(s, name);
        s->now_sec += 0.55;
        viols += vui_step_frame(s, name);
        if (tab_h_to_idx0(app->tab_hover) != 0) viols++;
    }
    (void)os_fs_remove(p1);
    (void)os_fs_remove(p2);
    return viols;
}

static i32 vui_scen_visual_nav_and_scroll_clamp(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->word_wrap = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    app->scroll_smooth = 1;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    doc_set_text_mem(&tab->doc, STR(
        "alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma "
        "tau upsilon phi chi psi omega one two three four five six seven eight nine ten eleven twelve "
        "thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty twenty-one twenty-two\n"
        "second short line\n"));
    tab->preferred_x_px = IDX_NONE;
    doc_move_cursor(&tab->doc, 5, 0);
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    i64 c1 = tab->doc.cursor;
    if (doc_line_from_offset(&tab->doc, c1) != 0 || c1 <= 20) viols++;
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    if (tab->doc.cursor <= c1) viols++;
    vui_send_key(s, OS_KEY_UP, 0);
    viols += vui_step_frame(s, name);
    if (tab->doc.cursor != c1) viols++;
    vui_send_key(s, OS_KEY_UP, 0);
    viols += vui_step_frame(s, name);
    if (tab->doc.cursor > 10) viols++;

    /* Short-file & bottom-of-long-file overscroll clamp */
    doc_set_text_mem(&tab->doc, STR("line 1\nline 2\nline 3\nline 4\nline 5\n"));
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    viols += vui_step_frame(s, name);

    s->inp.mouse_x = app->anchors.editor_rect.x + 120;
    s->inp.mouse_y = app->anchors.editor_rect.y + 120;
    for (i32 f = 0; f < 4; ++f) {
        s->inp.scroll_y = 3.0f;
        viols += vui_step_frame(s, name);
        if (tab->top_line != 0 || f32_abs(tab->scroll_px_off) > 0.001f || app->animating) {
            viols++;
            break;
        }
    }
    return viols;
}

/* ---- Verifier Self-Tests, Classic Menus & Fuzzer ---- */

static b32 vui_has_viol(const UiVerify *v, UiViolCode code) {
    if (!v) return 0;
    for (i32 i = 0; i < v->violation_count; ++i) {
        if (v->violations[i].code == code) return 1;
    }
    return 0;
}

static void vui_st_begin(SwCanvas *c, UiVerify *v, u32 *px, i32 w, i32 h,
                         const OS_Input *inp, UiVerifyLayer layer) {
    canvas_init(c, px, w, h);
    c->verify = v;
    ui_verify_begin_frame(v, w, h, inp->mouse_x, inp->mouse_y, 1);
    UI_VERIFY_LAYER(c, layer);
}

static i32 vui_st_expect(UiVerify *v, UiViolCode code, const char *name) {
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, code)) {
        vui_printf(1, "SELF_TEST_FAIL %s did not trigger %s\n", name, ui_viol_code_name(code));
        return 1;
    }
    return 0;
}

static i32 vui_run_self_tests(void) {
    enum { W = 320, H = 200 };
    u32 *px = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    UiVerify *v = ui_verify_create();
    if (!px || !v) {
        os_mem_free(px);
        ui_verify_destroy(v);
        return 1;
    }
    note_ui_verify_register_app(v);
    UiStyle st = note_make_ui_style(note_theme_get(THEME_DARK));
    OS_Input inp = { .mouse_x = 5, .mouse_y = 5 };
    SwCanvas c = {0};
    UiFrame uf = { .c = &c, .inp = &inp, .style = &st, .scale = 1.0f, .allow_input = 1 };
    Rect full = rect_make(0, 0, W, H);
    i32 fails = 0;

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    draw_rect_fill(&c, full, rgb_hex(0x16191F));
    (void)ui_button(&uf, rect_make(10, 10, 80, 26), STR("Alpha"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(100, 10, 80, 26), STR("Beta"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    UI_VERIFY_LAYER(&c, UI_LAYER_POPOVER);
    ui_surface_begin(&c, STR("pop"), rect_make(10, 10, 120, 40), UI_WF_NONE);
    draw_rect_fill(&c, rect_make(10, 10, 120, 40), rgb_hex(0x1B1F27));
    ui_surface_end(&c);
    if (ui_verify_end_frame(v) != 0) fails++;
    i32 fx = 0;
    i32 fy = 0;
    if (!ui_verify_find_widget(v, STR("Beta"), &fx, &fy, 0) || fx != 140 || fy != 23) fails++;

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    (void)rect_contains(rect_make(20, 20, 60, 24), inp.mouse_x, inp.mouse_y);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_UNOFFICIAL_WIDGET, "raw_hit");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    draw_rect_fill(&c, rect_make(20, 20, 40, 20), rgb_hex(0xFF0000));
    fails += vui_st_expect(v, UI_VIOL_UNOFFICIAL_WIDGET, "unowned_draw");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    UI_VERIFY_SCOPE_BEGIN(&c, UI_WT_BUTTON, UI_WK_INTERACTIVE, STR("rogue"), rect_make(10, 10, 50, 24),
                          UI_WF_ENABLED, __FILE__, __FILE__, __LINE__);
    draw_rect_fill(&c, rect_make(10, 10, 50, 24), rgb_hex(0x333333));
    UI_VERIFY_SCOPE_END(&c);
    fails += vui_st_expect(v, UI_VIOL_UNREGISTERED_SITE, "rogue_site");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    (void)ui_button(&uf, rect_make(10, 10, 80, 26), STR("One"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(50, 10, 80, 26), STR("Two"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_ILLEGAL_OVERLAP, "sibling_overlap");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    (void)ui_button(&uf, rect_make(20, 20, 50, 22), STR("Buried"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(10, 10, 90, 40), STR("Cover"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_HIDDEN_WIDGET, "same_layer_occlude");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CHROME);
    ui_surface_begin(&c, STR("bar"), rect_make(0, 0, W, 30), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(W - 20, 2, 80, 24), STR("Offscreen"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_VIEWPORT_OVERFLOW, "offscreen_btn");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CHROME);
    ui_surface_begin(&c, STR("bar"), rect_make(0, 0, W, 30), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(10, 2, 24, 24), STR("WayTooWideLabel"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_TEXT_OVERFLOW, "clipped_text");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    static const char kBadUtf8[4] = { 'A', (char)0xFF, 'B', 0 };
    draw_text(&c, OS_FONT_REGULAR, 12, 10, 10, str_make(kBadUtf8, 3), st.text);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_CORRUPT_TEXT, "bad_utf8");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    for (i32 k = 0; k < 24; ++k) draw_rect_fill(&c, rect_make(10, 10, 20, 20), rgb_hex(0x222222));
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_EXCESSIVE_OVERDRAW, "overdraw");

    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    canvas_push_clip(&c, full);
    fails += vui_st_expect(v, UI_VIOL_STACK_IMBALANCE, "clip_leak");

    os_mem_free(px);
    ui_verify_destroy(v);
    if (fails == 0) vui_printf(0, "UI_VERIFY_SELFTEST 11/11 PASS\n");
    return fails;
}

static i32 vui_scen_classic_menus_and_autofold(VuiSession *s, const char *name, i32 w) {
    NoteApp *app = s->app;
    i32 viols = 0;
    app->classic_menus = 1;
    viols += vui_step_frame(s, name);
    static const NotePopoverKind kMenus[] = {
        POP_MENU_FILE, POP_MENU_EDIT, POP_MENU_VIEW, POP_TOOLS, POP_MENU_HELP
    };
    for (isize mi = 0; mi < countof(kMenus); ++mi) {
        note_app_toggle_popover(app, kMenus[mi]);
        app->menu_kb_active = 1;
        app->menu_sel_idx = 0;
        viols += vui_step_frame(s, name);
        if (kMenus[mi] == POP_MENU_FILE) {
            i32 nav_bot = app->anchors.tabs_h + app->anchors.tool_h;
            b32 found_pop = 0;
            for (i32 ni = 1; ni <= s->verify->node_count; ++ni) {
                const UiWidgetNode *nd = &s->verify->nodes[ni];
                if (nd->type_id != NOTE_WT_POPOVER) continue;
                found_pop = 1;
                if (nd->rect.y != i32_max(0, nav_bot - 1) ||
                    nd->rect.x != app->anchors.menu_file_btn.x) viols++;
                s->inp.mouse_x = nd->rect.x + 24;
                s->inp.mouse_y = nd->rect.y + 14;
                viols += vui_step_frame(s, name);
                s->inp.mouse_y = nd->rect.y + 38;
                viols += vui_step_frame(s, name);
                if (app->menu_kb_active || app->menu_sel_idx != 1) viols++;
                s->inp.mouse_x = -1;
                s->inp.mouse_y = -1;
                break;
            }
            if (!found_pop) viols++;
        }
    }
    note_app_toggle_popover(app, POP_HELP);
    viols += vui_step_frame(s, name);
    i32 close_i = IDX_NONE;
    i32 cl_i = IDX_NONE;
    i32 kb_i = IDX_NONE;
    for (i32 ni = 1; ni <= s->verify->node_count; ++ni) {
        const UiWidgetNode *nd = &s->verify->nodes[ni];
        Str nid = str_from_cstr(nd->id);
        if (nd->type_id == NOTE_WT_WIN_BTN && str_contains_nocase(nid, STR("close")) &&
            nd->rect.y > app->anchors.tabs_h) close_i = ni;
        else if (nd->type_id == UI_WT_BUTTON && str_contains_nocase(nid, STR("Changelog"))) cl_i = ni;
        else if (nd->type_id == UI_WT_BUTTON && str_contains_nocase(nid, STR("Keybindings"))) kb_i = ni;
    }
    if (close_i < 0 || cl_i < 0 || kb_i < 0) {
        viols++;
    } else {
        UiVRect cr = s->verify->nodes[close_i].rect;
        UiVRect lr = s->verify->nodes[cl_i].rect;
        UiVRect kr = s->verify->nodes[kb_i].rect;
        if (lr.y != cr.y || lr.h != cr.h || lr.x + lr.w != cr.x ||
            kr.y != cr.y || kr.h != cr.h || kr.x + kr.w != lr.x) viols++;
    }
    note_app_toggle_popover(app, POP_CHANGELOG);
    viols += vui_step_frame(s, name);
    note_app_close_popover(app, 0);
    app->classic_menus = 0;
    viols += vui_step_frame(s, name);
    if (w <= 560 && !app->toolbar_auto_folded) viols++;
    return viols;
}

static b32 vui_fuzz_skip_widget(const char *id) {
    Str s = str_from_cstr(id);
    return str_contains_nocase(s, STR("win_btn:close")) || str_contains_nocase(s, STR("Open")) ||
           str_contains_nocase(s, STR("Save")) || str_contains_nocase(s, STR("Restart"));
}

static i32 vui_run_fuzz(VuiSession *s, i32 steps, u64 seed, i32 *out_hits) {
    if (out_hits) *out_hits = 0;
    if (steps <= 0) return 0;
    if (steps > 2000) steps = 2000;
    vui_reset_app(s, 1280, 720, 1.0f);
    i32 total_viols = vui_step_frame(s, "fuzz_init");
    total_viols += vui_step_frame(s, "fuzz_init");
    u64 rng = seed ? seed : 0xDBCA5E123456789AuLL;
    i32 widgets_hit = 0;

    for (i32 st = 0; st < steps; ++st) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        i32 pick = (i32)(rng % 10u);

        if (pick < 6 && s->verify->node_count > 0) {
            i32 slots[512];
            i32 n_inter = 0;
            for (i32 i = 1; i <= s->verify->node_count && n_inter < 512; ++i) {
                const UiWidgetNode *nd = &s->verify->nodes[i];
                if (nd->kind != UI_WK_INTERACTIVE || nd->clipped_rect.w <= 2 || nd->clipped_rect.h <= 2) continue;
                if (vui_fuzz_skip_widget(nd->id)) continue;
                slots[n_inter++] = i;
            }
            if (n_inter > 0) {
                const UiWidgetNode *nd = &s->verify->nodes[slots[(rng >> 8) % (u64)n_inter]];
                s->inp.mouse_x = nd->clipped_rect.x + nd->clipped_rect.w / 2;
                s->inp.mouse_y = nd->clipped_rect.y + nd->clipped_rect.h / 2;
                if (pick < 4) {
                    s->inp.btn_down[OS_MBTN_LEFT] = 1;
                    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
                    widgets_hit++;
                    i32 v1 = vui_step_frame(s, "fuzz");
                    s->inp.btn_down[OS_MBTN_LEFT] = 0;
                    s->inp.btn_released[OS_MBTN_LEFT] = 1;
                    if (v1 > 0) {
                        vui_printf(1, "FUZZ_FAIL seed=%llu step=%d widget=%s violations=%d\n",
                                   (u64)seed, st, nd->id, v1);
                        return total_viols + v1;
                    }
                }
            }
        } else if (pick < 8) {
            s->inp.scroll_y = (f32)((i32)((rng >> 12) % 5u) - 2);
        } else if (pick == 8) {
            static const OS_Key kKeys[] = { OS_KEY_ESCAPE, OS_KEY_F, OS_KEY_H, OS_KEY_G, OS_KEY_Z, OS_KEY_PAGE_DOWN };
            static const u32 kMods[] = { 0, OS_MOD_CTRL, OS_MOD_CTRL, OS_MOD_CTRL, OS_MOD_ALT, 0 };
            i32 ki = (i32)((rng >> 16) % (u64)countof(kKeys));
            vui_send_key(s, kKeys[ki], kMods[ki]);
        } else {
            static const i32 kW[] = { 800, 1280, 1920 };
            static const i32 kH[] = { 600, 720, 1080 };
            i32 ri = (i32)((rng >> 16) % (u64)countof(kW));
            vui_ensure_fb(s, kW[ri], kH[ri]);
        }

        i32 fv = vui_step_frame(s, "fuzz");
        if (fv > 0) {
            vui_printf(1, "FUZZ_FAIL seed=%llu step=%d violations=%d\n", (u64)seed, st, fv);
            return total_viols + fv;
        }
    }
    if (out_hits) *out_hits = widgets_hit;
    return total_viols;
}

#include "app/verify_ui_md.h"

static i32 vui_run_extra_scenario(VuiSession *s, const char *name, b32 *out_matched) {
    *out_matched = 1;
    if (cstr_eq(name, "wide_margin_ultrawide"))                return vui_scen_wide_margin_ultrawide(s, name);
    if (cstr_eq(name, "hidpi_2x"))                             return vui_scen_hidpi_2x(s, name);
    if (cstr_eq(name, "distraction_free"))                     return vui_scen_distraction_free(s, name);
    if (cstr_eq(name, "settings_margin_pin"))                  return vui_scen_settings_margin_pin(s, name);
    if (cstr_eq(name, "binary_file"))                          return vui_scen_binary_file(s, name);
    if (cstr_eq(name, "fitts_scroll_find_caret"))              return vui_scen_fitts_scroll_find_caret(s, name);
    if (cstr_eq(name, "polish_popovers_and_hscroll"))          return vui_scen_polish_popovers_and_hscroll(s, name);
    if (cstr_eq(name, "command_palette_and_drop"))             return vui_scen_command_palette_and_drop(s, name);
    if (cstr_eq(name, "markdown_raw_and_wysiwyg"))             return vui_scen_markdown_raw_and_wysiwyg(s, name);
    if (cstr_eq(name, "previews_and_click_open"))              return vui_scen_previews_and_click_open(s, name);
    if (cstr_eq(name, "visual_nav_and_scroll_clamp"))          return vui_scen_visual_nav_and_scroll_clamp(s, name);
    if (cstr_eq(name, "md_codeblock_images_and_checkbox"))     return vui_scen_md_codeblock_images_and_checkbox(s, name);
    if (cstr_eq(name, "drag_text_and_keep_in_view"))           return vui_scen_drag_text_and_keep_in_view(s, name);
    if (cstr_eq(name, "md_click_hscroll_and_overlays"))        return vui_scen_md_click_hscroll_and_overlays(s, name);
    if (cstr_eq(name, "tufte_margin_inlays_ultrawide"))        return vui_scen_tufte_margin_inlays_ultrawide(s, name);
    if (cstr_eq(name, "inlays_narrow_inline_and_badge"))       return vui_scen_inlays_narrow_inline_and_badge(s, name);
    if (cstr_eq(name, "dirty_tab_dot_all_themes"))             return vui_scen_dirty_tab_dot_all_themes(s, name);
    if (cstr_eq(name, "keybindings_modal_normal_and_conflict")) return vui_scen_keybindings_modal_normal_and_conflict(s, name);
    if (cstr_eq(name, "csv_table_wysiwyg_and_sort"))           return vui_scen_csv_table_wysiwyg_and_sort(s, name);
    if (cstr_eq(name, "spreadsheet_parity"))                   return vui_scen_spreadsheet_parity(s, name);
    if (cstr_eq(name, "tsv_wide_hscroll_and_raw_rainbow"))     return vui_scen_tsv_wide_hscroll_and_raw_rainbow(s, name);
    if (cstr_eq(name, "md_table_and_centered_image"))          return vui_scen_md_table_and_centered_image(s, name);
    if (cstr_eq(name, "file_links_hover_and_ctrl_click"))      return vui_scen_file_links_hover_and_ctrl_click(s, name);
    if (cstr_eq(name, "odin_and_toml_views"))                  return vui_scen_odin_and_toml_views(s, name);
    if (cstr_eq(name, "wysiwyg_and_csv_highlights"))           return vui_scen_wysiwyg_and_csv_highlights(s, name);
    if (cstr_eq(name, "diff_split_unified_and_compare"))       return vui_scen_diff_split_unified_and_compare(s, name);
    if (cstr_eq(name, "dirty_close_recent_and_author_ovl"))    return vui_scen_dirty_close_recent_and_author_ovl(s, name);
    if (cstr_eq(name, "multisheet_split_and_json"))            return vui_scen_multisheet_split_and_json(s, name);
    if (cstr_eq(name, "w10_w13_surfaces"))                     return vui_scen_w10_w13_surfaces(s, name);
    *out_matched = 0;
    return 0;
}
