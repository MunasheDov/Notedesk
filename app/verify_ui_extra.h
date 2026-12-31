#pragma once

/*
 * app/verify_ui_extra.h — Extended Headless UI Verifier Scenarios (Pure C11).
 * Included by app/verify_ui.c after VuiSession and vui_reset_app.
 * Covers ultrawide centered margins, 2x HiDPI scaling, distraction-free mode,
 * settings popover pin stability during live hover preview, and binary file rendering.
 */

static b32 vui_rect_eq(Rect a, Rect b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void vui_send_key(VuiSession *s, OS_Key key, u32 mods) {
    s->inp.keys[0].key = key;
    s->inp.keys[0].mods = mods;
    s->inp.key_count = 1;
}

static i32 vui_assert_chrome_state(const NoteApp *app, b32 expect_hidden,
                                   const char *name, const char *stage) {
    b32 is_hidden = (app->anchors.tabs_h == 0 &&
                     app->anchors.tool_h == 0 &&
                     app->anchors.status_h == 0);
    b32 is_shown = (app->anchors.tabs_h > 0 &&
                    app->anchors.tool_h > 0 &&
                    app->anchors.status_h > 0);
    if (expect_hidden ? (!app->distraction_free || !is_hidden)
                      : (app->distraction_free || !is_shown)) {
        vui_printf(1, "ASSERT_FAIL %s (%s): df=%d tabs=%d tool=%d status=%d\n",
                   name, stage, app->distraction_free, app->anchors.tabs_h,
                   app->anchors.tool_h, app->anchors.status_h);
        return 1;
    }
    return 0;
}

static i32 vui_assert_rect_pinned(Rect cur, Rect want, const char *name,
                                  const char *field, const char *opt) {
    if (vui_rect_eq(cur, want)) return 0;
    vui_printf(1, "ASSERT_FAIL %s %s shifted on '%s': (%d,%d,%d,%d) vs (%d,%d,%d,%d)\n",
               name, field, opt,
               cur.x, cur.y, cur.w, cur.h,
               want.x, want.y, want.w, want.h);
    return 1;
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
    i32 scan_end = er.x + er.w - 32;
    for (i32 x = er.x + 1; x < scan_end; ++x) {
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

static i32 vui_check_margin_mode(VuiSession *s, const char *name, NoteMarginMode mode,
                                 const char *mode_lbl, i32 *out_l, i32 *out_r) {
    s->app->wide_margin = mode;
    i32 viols = vui_step_frame(s, name);
    i32 gutter_b = 0;
    if (!vui_scan_margin_borders(s, out_l, &gutter_b, out_r)) {
        vui_printf(1, "ASSERT_FAIL %s %s missing centered column/margin borders/gutter\n",
                   name, mode_lbl);
        viols++;
    }
    return viols;
}

static i32 vui_scen_wide_margin_ultrawide(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    vui_ensure_fb(s, 2560, 1080);
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->active_tab = 0;

    i32 auto_l = 0;
    i32 auto_r = 0;
    i32 cmp_l = 0;
    i32 cmp_r = 0;
    viols += vui_check_margin_mode(s, name, NOTE_MARGIN_AUTO, "NOTE_MARGIN_AUTO", &auto_l, &auto_r);
    viols += vui_check_margin_mode(s, name, NOTE_MARGIN_COMPACT, "NOTE_MARGIN_COMPACT", &cmp_l, &cmp_r);
    if (auto_l > 0 && cmp_l > 0 && !(cmp_l > auto_l && cmp_r < auto_r)) {
        vui_printf(1, "ASSERT_FAIL %s NOTE_MARGIN_COMPACT (%d..%d) not narrower than AUTO (%d..%d)\n",
                   name, cmp_l, cmp_r, auto_l, auto_r);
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
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->active_tab = 0;

    viols += vui_step_frame(s, name);
    if (app->dpi_scale < 1.99f || note_app_effective_scale(app) < 1.99f) {
        vui_printf(1, "ASSERT_FAIL %s expected 2x DPI scale, got %.2f\n", name, (f64)app->dpi_scale);
        viols++;
    }
    viols += vui_assert_chrome_state(app, 0, name, "hidpi_2x");

    app->active_tab = 1;
    viols += vui_step_frame(s, name);

    g_vui_dpi_scale = 1.0f;
    return viols;
}

static i32 vui_scen_distraction_free(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    app->active_tab = 0;
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 0, name, "before_toggle");

    note_app_toggle_distraction_free(app);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 1, name, "after_toggle_on");

    vui_send_key(s, OS_KEY_F, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    if (!app->find_open || app->anchors.find_h <= 0) {
        vui_printf(1, "ASSERT_FAIL %s Ctrl+F failed inside distraction-free (find=%d fh=%d)\n",
                   name, app->find_open, app->anchors.find_h);
        viols++;
    }
    viols += vui_assert_chrome_state(app, 1, name, "find_in_df");

    textbox_set(&app->find_box, STR("NoteDesk"));
    app->find_query_hash = 0;
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->find_open || !app->distraction_free) {
        vui_printf(1, "ASSERT_FAIL %s Escape should close find bar while keeping distraction-free\n", name);
        viols++;
    }

    note_app_toggle_distraction_free(app);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 0, name, "after_toggle_off");
    return viols;
}

static i32 vui_scen_settings_margin_pin(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    app->active_tab = 0;
    viols += vui_step_frame(s, name);

    note_app_toggle_popover(app, POP_SETTINGS);
    app->settings_sub_open = SETTINGS_SUB_MARGIN;
    app->preview_kind = PREVIEW_MARGIN;
    app->preview_orig_margin = app->wide_margin;
    viols += vui_step_frame(s, name);

    if (app->pop_pinned != 1 || app->pop_pin_rect.w <= 0 || app->pop_sub_pin_rect.w <= 0) {
        vui_printf(1, "ASSERT_FAIL %s popover pin not established (pinned=%d pop_w=%d sub_w=%d)\n",
                   name, app->pop_pinned, app->pop_pin_rect.w, app->pop_sub_pin_rect.w);
        return viols + 1;
    }

    Rect pinned_pop = app->pop_pin_rect;
    Rect pinned_sub = app->pop_sub_pin_rect;

    static const struct { const char *label; NoteMarginMode mode; } kMarginOpts[] = {
        { "Off",                      NOTE_MARGIN_OFF },
        { "Auto (10 in / 25 cm)",     NOTE_MARGIN_AUTO },
        { "Compact (7.5 in / 19 cm)", NOTE_MARGIN_COMPACT },
        { "Wide (12 in / 30 cm)",     NOTE_MARGIN_WIDE },
    };

    for (isize k = 0; k < countof(kMarginOpts); ++k) {
        i32 mx = 0;
        i32 my = 0;
        if (!ui_verify_find_widget(s->verify, str_from_cstr(kMarginOpts[k].label), &mx, &my, 0) ||
            !ui_region_contains(pinned_sub, mx, my)) {
            vui_printf(1, "ASSERT_FAIL %s could not locate margin option '%s' inside submenu\n",
                       name, kMarginOpts[k].label);
            viols++;
            continue;
        }
        s->inp.mouse_x = mx;
        s->inp.mouse_y = my;
        viols += vui_step_frame(s, name);

        if (app->pop_pinned != 1) {
            vui_printf(1, "ASSERT_FAIL %s pop_pinned cleared while hovering '%s'\n",
                       name, kMarginOpts[k].label);
            viols++;
        }
        viols += vui_assert_rect_pinned(app->pop_pin_rect, pinned_pop, name,
                                        "pop_pin_rect", kMarginOpts[k].label);
        viols += vui_assert_rect_pinned(app->pop_sub_pin_rect, pinned_sub, name,
                                        "pop_sub_pin_rect", kMarginOpts[k].label);
        if (app->wide_margin != kMarginOpts[k].mode) {
            vui_printf(1, "ASSERT_FAIL %s hover preview on '%s' expected mode %u got %u\n",
                       name, kMarginOpts[k].label, (u32)kMarginOpts[k].mode, (u32)app->wide_margin);
            viols++;
        }
    }

    note_app_close_popover(app, 1);
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    viols += vui_step_frame(s, name);

    /* Test Alt+Enter toggling distraction-free mode via real OS_KeyEvent */
    vui_send_key(s, OS_KEY_RETURN, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 1, name, "alt_enter_on");

    vui_send_key(s, OS_KEY_RETURN, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    viols += vui_assert_chrome_state(app, 0, name, "alt_enter_off");
    return viols;
}

static i32 vui_scen_binary_file(VuiSession *s, const char *name) {
    static const u8 kBinPayload[] = {
        0x7Fu, 'E', 'L', 'F', 0x00u, 0x01u, 0x02u, 0x1Fu,
        0x7Fu, 0x80u, 0xC0u, 0xAFu, 0xFEu, 0xFFu, ' ', 'A',
        'S', 'C', 'I', 'I', '\t',
        0xE6u, 0x97u, 0xA5u, 0xE6u, 0x9Cu, 0xACu, 0xE8u, 0xAAu, 0x9Eu,
        0xE3u, 0x83u, 0x86u, 0xE3u, 0x82u, 0xB9u, 0xE3u, 0x83u, 0x88u,
        '\n',
        'E', 'L', 'F', ' ', 0x00u, 0x1Fu, 0x7Fu, 0x80u, 0xC0u, 0xAFu, 0xFEu, 0xFFu,
        ' ', 't', 'a', 'i', 'l', '\n',
    };

    NoteApp *app = s->app;
    i32 viols = 0;
    app->active_tab = 0;
    NoteTab *t = note_app_active_tab(app);
    if (t) {
        doc_set_text_mem(&t->doc, str_make(kBinPayload, (isize)sizeof(kBinPayload)));
        t->lang = SYN_LANG_PLAIN;
        doc_move_cursor(&t->doc, 0, 0);
    }
    app->show_whitespace = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 0;
    viols += vui_step_frame(s, name);
    if (vui_has_viol(s->verify, UI_VIOL_CORRUPT_TEXT)) {
        vui_printf(1, "ASSERT_FAIL %s triggered CORRUPT_TEXT in plain mode\n", name);
        viols++;
    }

    if (t) t->lang = SYN_LANG_C;
    app->syntax_highlight = 1;
    viols += vui_step_frame(s, name);
    if (vui_has_viol(s->verify, UI_VIOL_CORRUPT_TEXT)) {
        vui_printf(1, "ASSERT_FAIL %s triggered CORRUPT_TEXT in syntax mode\n", name);
        viols++;
    }
    return viols;
}

static i32 vui_scen_fitts_scroll_find_caret(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    app->active_tab = 0;
    app->word_wrap = 0;
    app->scroll_smooth = 1;
    app->editor_font_size = 14; /* Fractional 26.6 advance (~8.40625 px/char) */
    viols += vui_step_frame(s, name);

    /* 1. Top-level theme toggle button must be gone */
    i32 tx = 0;
    i32 ty = 0;
    if (ui_verify_find_widget(s->verify, STR("Light"), &tx, &ty, 0) ||
        ui_verify_find_widget(s->verify, STR("Dark"), &tx, &ty, 0)) {
        vui_printf(1, "ASSERT_FAIL %s top-level theme toggle button still present\n", name);
        viols++;
    }

    /* 2. Fitts' law toolbar: full height and flush outer edges (default classic menus + expanded) */
    UiVRect file_r = {0};
    Rect set_r = app->anchors.settings_btn;
    if (!ui_verify_find_widget(s->verify, STR("File"), 0, 0, &file_r)) {
        vui_printf(1, "ASSERT_FAIL %s missing default 'File' menu button\n", name);
        viols++;
    } else if (file_r.x != 0 || file_r.y != app->anchors.tabs_h ||
               file_r.h != app->anchors.tool_h - 1) {
        vui_printf(1, "ASSERT_FAIL %s 'File' button not Fitts flush/full-h: (%d,%d,%d,%d) tabs_h=%d tool_h=%d\n",
                   name, file_r.x, file_r.y, file_r.w, file_r.h, app->anchors.tabs_h, app->anchors.tool_h);
        viols++;
    }
    app->classic_menus = 0;
    viols += vui_step_frame(s, name);
    UiVRect new_r = {0};
    if (!ui_verify_find_widget(s->verify, STR("New"), 0, 0, &new_r)) {
        vui_printf(1, "ASSERT_FAIL %s missing expanded 'New' toolbar button\n", name);
        viols++;
    } else if (new_r.x != 0 || new_r.y != app->anchors.tabs_h ||
               new_r.h != app->anchors.tool_h - 1) {
        vui_printf(1, "ASSERT_FAIL %s 'New' button not Fitts flush/full-h: (%d,%d,%d,%d) tabs_h=%d tool_h=%d\n",
                   name, new_r.x, new_r.y, new_r.w, new_r.h, app->anchors.tabs_h, app->anchors.tool_h);
        viols++;
    }
    app->classic_menus = 1;
    viols += vui_step_frame(s, name);
    set_r = app->anchors.settings_btn;
    if (set_r.x + set_r.w != s->w || set_r.y != app->anchors.tabs_h ||
        set_r.h != app->anchors.tool_h - 1) {
        vui_printf(1, "ASSERT_FAIL %s settings gear not Fitts right-flush/full-h: (%d,%d,%d,%d) w=%d\n",
                   name, set_r.x, set_r.y, set_r.w, set_r.h, s->w);
        viols++;
    }

    /* 3. Fitts' law tabs: flush at (0,0) and full tab bar height */
    NoteTab *t0 = &app->tabs[0];
    UiVRect tab0_r = {0};
    if (ui_verify_find_widget(s->verify, str_from_cstr(t0->display_title), 0, 0, &tab0_r)) {
        if (tab0_r.x != 0 || tab0_r.y != 0 || tab0_r.h != app->anchors.tabs_h) {
            vui_printf(1, "ASSERT_FAIL %s tab0 not Fitts flush/full-h: (%d,%d,%d,%d) tabs_h=%d\n",
                       name, tab0_r.x, tab0_r.y, tab0_r.w, tab0_r.h, app->anchors.tabs_h);
            viols++;
        }
    }

    /* 4. Exact 26.6 cursor tracking on fractional-advance 14px monospace line */
    Str sample = STR("static i32 editor_track_test_identifier(const NoteApp *app, i32 col_index);");
    i32 span_px = note_measure_span_px(sample, 0, sample.len, 0, OS_FONT_MONO, 14, 4);
    i32 draw_px = os_text_width(OS_FONT_MONO, 14, sample);
    if (i32_abs(span_px - draw_px) > 0) {
        vui_printf(1, "ASSERT_FAIL %s cursor measurement drift at 14px: span=%d vs draw=%d\n",
                   name, span_px, draw_px);
        viols++;
    }
    for (isize bi = 0; bi <= sample.len; bi += 5) {
        i32 px = note_measure_span_px(sample, 0, bi, 0, OS_FONT_MONO, 14, 4);
        isize hit = note_byte_from_x_px(sample, 0, sample.len, px, OS_FONT_MONO, 14, 4);
        if (hit != bi) {
            vui_printf(1, "ASSERT_FAIL %s hit-test mismatch at byte %lld: px=%d -> hit=%lld\n",
                       name, (i64)bi, px, (i64)hit);
            viols++;
            break;
        }
    }

    /* 5. Smooth scrolling glides over multiple frames and settles */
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
        b32 was_gliding = (f32_abs(tab->scroll_rem_px) > 1.0f || f32_abs(tab->scroll_vel_px) > 1.0f);
        if (!was_gliding) {
            vui_printf(1, "ASSERT_FAIL %s smooth scroll did not start gliding on wheel\n", name);
            viols++;
        }
        i32 glide_frames = 0;
        for (i32 f = 0; f < 90; ++f) {
            viols += vui_step_frame(s, name);
            glide_frames++;
            if (f32_abs(tab->scroll_rem_px) < 0.01f && f32_abs(tab->scroll_vel_px) < 0.01f) break;
        }
        if (tab->top_line <= 0 || glide_frames < 3 ||
            f32_abs(tab->scroll_rem_px) > 0.5f) {
            vui_printf(1, "ASSERT_FAIL %s smooth scroll did not glide+settle cleanly (top=%lld frames=%d rem=%.2f)\n",
                       name, tab->top_line, glide_frames, (f64)tab->scroll_rem_px);
            viols++;
        }

        /* 6. Ctrl+F centers match vertically in the viewport */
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
        i64 match_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        i32 vis_est = i32_max(1, app->anchors.editor_rect.h / 24);
        if (match_ln != 60 || tab->top_line < 30 || tab->top_line > 58) {
            vui_printf(1, "ASSERT_FAIL %s Ctrl+F did not center line 60 (match=%lld top=%lld vis~%d)\n",
                       name, match_ln, tab->top_line, vis_est);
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

    /* 1. Unwrapped long line exercises horizontal scrollbar without overlap */
    app->word_wrap = 0;
    doc_set_text_mem(&tab->doc, STR(
        "int very_long_identifier_for_horizontal_scrollbar_testing_0123456789"
        "_abcdefghijklmnopqrstuvwxyz_ABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789"
        "_abcdefghijklmnopqrstuvwxyz_ABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789 = 42;\n"
        "short line\n"
    ));
    viols += vui_step_frame(s, name);
    viols += vui_step_frame(s, name);

    /* 2. Right-click editor canvas opens CTX_EDITOR context menu + arrow nav + Esc */
    s->inp.mouse_x = app->anchors.editor_rect.x + 120;
    s->inp.mouse_y = app->anchors.editor_rect.y + 40;
    s->inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    viols += vui_step_frame(s, name);
    if (app->popover != POP_CONTEXT || app->ctx_kind != CTX_EDITOR) {
        vui_printf(1, "ASSERT_FAIL %s right-click editor did not open CTX_EDITOR\n", name);
        viols++;
    }
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);

    /* 3. Click status-bar Spaces/Tabs pill opens POP_INDENT */
    if (app->anchors.indent_btn.w > 0) {
        s->inp.mouse_x = app->anchors.indent_btn.x + app->anchors.indent_btn.w / 2;
        s->inp.mouse_y = app->anchors.indent_btn.y + app->anchors.indent_btn.h / 2;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
        if (app->popover != POP_INDENT) {
            vui_printf(1, "ASSERT_FAIL %s clicking indent pill did not open POP_INDENT\n", name);
            viols++;
        }
        vui_send_key(s, OS_KEY_DOWN, 0);
        viols += vui_step_frame(s, name);
        vui_send_key(s, OS_KEY_ESCAPE, 0);
        viols += vui_step_frame(s, name);
    }

    /* 4. F1 toggles POP_HELP shortcut cheatsheet modal */
    vui_send_key(s, OS_KEY_F1, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_HELP) {
        vui_printf(1, "ASSERT_FAIL %s F1 did not open POP_HELP\n", name);
        viols++;
    }
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);

    /* 5. Find & Replace inline clear button + Tab focus cycling */
    note_app_open_find(app, 1);
    textbox_set(&app->find_box, STR("very_long"));
    textbox_set(&app->replace_box, STR("short_id"));
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_TAB, 0);
    viols += vui_step_frame(s, name);
    if (app->focus != FOCUS_REPLACE) {
        vui_printf(1, "ASSERT_FAIL %s Tab did not cycle focus from Find to Replace\n", name);
        viols++;
    }
    return viols;
}

static i32 vui_scen_command_palette_and_drop(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    viols += vui_step_frame(s, name);

    /* 1. Ctrl+P opens fuzzy Command Palette */
    vui_send_key(s, OS_KEY_P, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_PALETTE || app->focus != FOCUS_PALETTE) {
        vui_printf(1, "ASSERT_FAIL %s Ctrl+P did not open POP_PALETTE (pop=%u focus=%u)\n",
                   name, (u32)app->popover, (u32)app->focus);
        viols++;
    }

    /* 2. Fuzzy filter query + arrow navigation + Enter executes command */
    b32 orig_wrap = app->word_wrap;
    textbox_set(&app->palette_box, STR("tww"));
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) {
        vui_printf(1, "ASSERT_FAIL %s Enter in palette did not close POP_PALETTE\n", name);
        viols++;
    }
    if (app->word_wrap == orig_wrap) {
        vui_printf(1, "ASSERT_FAIL %s fuzzy query 'tww' + Enter did not toggle word wrap\n", name);
        viols++;
    }

    /* 3. Re-open Ctrl+P, exercise Down/Up navigation + Escape dismiss */
    vui_send_key(s, OS_KEY_P, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_UP, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) {
        vui_printf(1, "ASSERT_FAIL %s Escape did not close POP_PALETTE\n", name);
        viols++;
    }

    /* 4. OS file drag-hover drop-target overlay renders cleanly with 0 violations */
    s->inp.drag_hovering = 1;
    viols += vui_step_frame(s, name);
    s->inp.drag_hovering = 0;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_scen_markdown_raw_and_wysiwyg(VuiSession *s, const char *name) {
    static const char kMdDoc[] =
        "# NoteDesk Markdown\n"
        "## Live Preview & Code\n"
        "Prose with **bold**, *italic*, ~~strike~~, `inline()`, and [Docs](https://example.com).\n"
        "> Quoted block line\n"
        "---\n"
        "- Bullet item one\n"
        "- [ ] Unchecked task item\n"
        "- [x] Completed task item\n"
        "```c\n"
        "int main(void) {\n"
        "    return 42;\n"
        "}\n"
        "```\n"
        "```\n"
        "import os\n"
        "def greet():\n"
        "    return True\n"
        "```\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    doc_set_text_mem(&tab->doc, str_from_cstr(kMdDoc));
    cstr_copy_cstr(tab->path, PATH_CAP, "/docs/notes.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "notes.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 0;
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_x = 0;
    /* Place cursor on last line so H1..fences render formatted in WYSIWYG */
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    /* 1. Raw Markdown mode (default for .md files) + toolbar WYSIWYG button */
    viols += vui_step_frame(s, name);
    UiVRect wys_btn = {0};
    if (!ui_verify_find_widget(s->verify, STR("WYSIWYG"), 0, 0, &wys_btn)) {
        vui_printf(1, "ASSERT_FAIL %s missing toolbar 'WYSIWYG' toggle button for Markdown tab\n", name);
        viols++;
    }

    /* 2. Ctrl+Shift+M switches into Obsidian-style hybrid WYSIWYG mode */
    vui_send_key(s, OS_KEY_M, OS_MOD_CTRL | OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (!tab->md_wysiwyg) {
        vui_printf(1, "ASSERT_FAIL %s Ctrl+Shift+M did not enable md_wysiwyg\n", name);
        viols++;
    }
    viols += vui_step_frame(s, name);

    /* 3. Click interactive Copy button on the C fenced code block header */
    g_vui_clip[0] = 0;
    Rect er = app->anchors.editor_rect;
    f32 sc = (app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    i32 copy_x = er.x + er.w - (i32)(50.0f * sc);
    i32 y_step = i32_max(8, (i32)(12.0f * sc));
    b32 copied = 0;
    for (i32 y = er.y + (i32)(120.0f * sc); y < er.y + er.h - 20 && !copied; y += y_step) {
        doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
        s->inp.mouse_x = copy_x;
        s->inp.mouse_y = y;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        if (str_find_nocase_from(str_from_cstr(g_vui_clip), STR("return 42;"), 0) >= 0) copied = 1;
    }
    if (!copied) {
        vui_printf(1, "ASSERT_FAIL %s clicking fenced code card Copy button did not copy block (clip='%s')\n",
                   name, g_vui_clip);
        viols++;
    }

    /* 4. Click interactive task checkbox '- [ ]' -> toggles to '- [x]' and Ctrl+Z undoes it */
    b32 toggled = 0;
    i32 x_start = er.x + (i32)(48.0f * sc);
    i32 x_end = er.x + (i32)(84.0f * sc);
    i32 x_step = i32_max(6, (i32)(8.0f * sc));
    for (i32 y = er.y + (i32)(120.0f * sc); y < er.y + er.h - 20 && !toggled; y += y_step) {
        for (i32 x = x_start; x <= x_end && !toggled; x += x_step) {
            doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
            s->inp.mouse_x = x;
            s->inp.mouse_y = y;
            s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
            viols += vui_step_frame(s, name);
            u8 probe[64];
            i64 got = doc_read_line(&tab->doc, 6, probe, (i64)sizeof(probe), 0, 0);
            if (str_starts_with(str_make(probe, (isize)got), STR("- [x] Unchecked"))) toggled = 1;
        }
    }
    if (!toggled) {
        vui_printf(1, "ASSERT_FAIL %s clicking WYSIWYG task checkbox did not toggle '- [ ]' to '- [x]'\n", name);
        viols++;
    } else {
        vui_send_key(s, OS_KEY_Z, OS_MOD_CTRL);
        viols += vui_step_frame(s, name);
        u8 probe[64];
        i64 got = doc_read_line(&tab->doc, 6, probe, (i64)sizeof(probe), 0, 0);
        if (!str_starts_with(str_make(probe, (isize)got), STR("- [ ] Unchecked"))) {
            vui_printf(1, "ASSERT_FAIL %s Ctrl+Z did not undo task checkbox toggle\n", name);
            viols++;
        }
    }

    /* 5. Active-line raw reveal: move cursor onto H1 line and render */
    doc_move_cursor(&tab->doc, 2, 0);
    viols += vui_step_frame(s, name);

    /* 6. Toggle WYSIWYG back off via Ctrl+Shift+M */
    vui_send_key(s, OS_KEY_M, OS_MOD_CTRL | OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (tab->md_wysiwyg != 0) {
        vui_printf(1, "ASSERT_FAIL %s second Ctrl+Shift+M did not disable md_wysiwyg\n", name);
        viols++;
    }
    return viols;
}

static i32 vui_scen_previews_and_click_open(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    viols += vui_step_frame(s, name);

    /* Create two real temporary files so Recent metadata + hover preview exercise real I/O */
    char p1[PATH_CAP];
    char p2[PATH_CAP];
    cstr_fmt(p1, PATH_CAP, "%s/vui_recent_a.txt", app->config_dir);
    cstr_fmt(p2, PATH_CAP, "%s/vui_recent_b.c", app->config_dir);
    os_fs_mkdir_p(app->config_dir);
    (void)os_fs_write_file_atomic(p1, (const u8 *)"Scratch preview line 1\nSecond line of draft\nThird line\n", 55);
    (void)os_fs_write_file_atomic(p2, (const u8 *)"#include <stdint.h>\nint add(int a, int b) { return a + b; }\n", 60);

    app->recent_count = 0;
    note_app_record_recent(app, p2, "vui_recent_b.c", 0);
    note_app_record_recent(app, p1, "Scratch preview line 1", 1);

    /* 1. Open Recent popover, hover row 0 past dwell time -> verify floating preview card */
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
        if (app->recent_hover_idx != 0) {
            vui_printf(1, "ASSERT_FAIL %s expected recent_hover_idx=0 got %d\n", name, app->recent_hover_idx);
            viols++;
        }
        /* Middle-click Recent row -> opens in NEW tab */
        i32 tabs_before = app->tab_count;
        s->inp.btn_pressed[OS_MBTN_MIDDLE] = 1;
        viols += vui_step_frame(s, name);
        if (app->tab_count != tabs_before + 1) {
            vui_printf(1, "ASSERT_FAIL %s middle-click Recent did not open new tab (%d -> %d)\n",
                       name, tabs_before, app->tab_count);
            viols++;
        }
    }

    /* 2. Re-open Recent, left-click row 1 -> REPLACES current tab (tab_count unchanged) */
    note_app_toggle_popover(app, POP_RECENT);
    viols += vui_step_frame(s, name);
    if (ui_verify_find_widget(s->verify, STR("vui_recent_b.c"), &rx, &ry, 0)) {
        i32 tabs_before = app->tab_count;
        s->inp.mouse_x = rx;
        s->inp.mouse_y = ry;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        NoteTab *act = note_app_active_tab(app);
        if (app->tab_count != tabs_before || !act || !cstr_eq(act->path, p2)) {
            vui_printf(1, "ASSERT_FAIL %s left-click Recent did not replace current tab (cnt %d->%d)\n",
                       name, tabs_before, app->tab_count);
            viols++;
        }
    }

    /* 3. Hover top tab 0 past 0.45s dwell -> verify miniature window preview tooltip renders cleanly */
    UiVRect tab0_r = {0};
    if (ui_verify_find_widget(s->verify, str_from_cstr(app->tabs[0].display_title), 0, 0, &tab0_r)) {
        s->inp.mouse_x = tab0_r.x + 12;
        s->inp.mouse_y = tab0_r.y + tab0_r.h / 2;
        viols += vui_step_frame(s, name);
        s->now_sec += 0.55;
        viols += vui_step_frame(s, name);
        if (app->tab_hover_idx != 0) {
            vui_printf(1, "ASSERT_FAIL %s expected tab_hover_idx=0 got %d\n", name, app->tab_hover_idx);
            viols++;
        }
    }

    /* 4. Settings popover contains "Restore open tabs on startup" checkbox with 0 violations */
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    note_app_toggle_popover(app, POP_SETTINGS);
    viols += vui_step_frame(s, name);
    if (!ui_verify_find_widget(s->verify, STR("Restore open tabs on startup"), 0, 0, 0)) {
        vui_printf(1, "ASSERT_FAIL %s missing 'Restore open tabs on startup' checkbox in Settings\n", name);
        viols++;
    }
    note_app_close_popover(app, 1);
    (void)os_fs_remove(p1);
    (void)os_fs_remove(p2);
    return viols;
}

static i32 vui_scen_visual_nav_and_scroll_clamp(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->word_wrap = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    app->scroll_smooth = 1;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    /* 1. Visual-line Up/Down navigation across wrapped subrows of a single long logical line */
    doc_set_text_mem(&tab->doc, STR(
        "alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma "
        "tau upsilon phi chi psi omega one two three four five six seven eight nine ten eleven twelve "
        "thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty twenty-one twenty-two\n"
        "second short line\n"
    ));
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    tab->preferred_x_px = IDX_NONE;
    doc_move_cursor(&tab->doc, 5, 0);
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    i64 c1 = tab->doc.cursor;
    if (doc_line_from_offset(&tab->doc, c1) != 0 || c1 <= 20) {
        vui_printf(1, "ASSERT_FAIL %s Down did not move to wrapped subrow 1 on line 0 (cur=%lld ln=%lld)\n",
                   name, c1, doc_line_from_offset(&tab->doc, c1));
        viols++;
    }

    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    i64 c2 = tab->doc.cursor;
    if (c2 <= c1) {
        vui_printf(1, "ASSERT_FAIL %s second Down did not advance further (%lld -> %lld)\n", name, c1, c2);
        viols++;
    }

    vui_send_key(s, OS_KEY_UP, 0);
    viols += vui_step_frame(s, name);
    if (tab->doc.cursor != c1) {
        vui_printf(1, "ASSERT_FAIL %s Up did not return to subrow 1 (%lld vs expected %lld)\n",
                   name, tab->doc.cursor, c1);
        viols++;
    }

    vui_send_key(s, OS_KEY_UP, 0);
    viols += vui_step_frame(s, name);
    if (tab->doc.cursor > 10) {
        vui_printf(1, "ASSERT_FAIL %s second Up did not return near byte 5 (got %lld)\n",
                   name, tab->doc.cursor);
        viols++;
    }

    /* 2. Zero bottom/top overscroll jitter on short file & bottom of long file */
    doc_set_text_mem(&tab->doc, STR("line 1\nline 2\nline 3\nline 4\nline 5\n"));
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    viols += vui_step_frame(s, name);

    s->inp.mouse_x = app->anchors.editor_rect.x + 120;
    s->inp.mouse_y = app->anchors.editor_rect.y + 120;
    for (i32 f = 0; f < 6; ++f) {
        s->inp.scroll_y = 3.0f;
        viols += vui_step_frame(s, name);
        if (tab->top_line != 0 || f32_abs(tab->scroll_px_off) > 0.001f || app->animating) {
            vui_printf(1, "ASSERT_FAIL %s short-file downward overscroll jittered (top=%lld off=%.2f anim=%d)\n",
                       name, tab->top_line, (f64)tab->scroll_px_off, app->animating);
            viols++;
            break;
        }
    }

    /* Long 80-line file scrolled to bottom: repeated downward wheel must stay rock-steady */
    app->word_wrap = 0;
    ArenaTemp tmp = scratch_begin(0, 0);
    char *buf = arena_push_raw(tmp.arena, char, 4096);
    StrBuf sb = sb_from_buf(buf, 4096);
    for (i32 li = 0; li < 80; ++li) sb_fmt(&sb, "row %02d steady bottom clamp test\n", li);
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(tmp);
    tab->top_line = 79;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    viols += vui_step_frame(s, name);
    i64 clamped_bot = tab->top_line;

    for (i32 f = 0; f < 8; ++f) {
        s->inp.scroll_y = 2.0f;
        viols += vui_step_frame(s, name);
        if (tab->top_line != clamped_bot || f32_abs(tab->scroll_px_off) > 0.001f || app->animating) {
            vui_printf(1, "ASSERT_FAIL %s bottom overscroll jittered (top=%lld vs %lld off=%.2f anim=%d)\n",
                       name, tab->top_line, clamped_bot, (f64)tab->scroll_px_off, app->animating);
            viols++;
            break;
        }
    }
    return viols;
}

#include "app/verify_ui_md.h"

static i32 vui_run_extra_scenario(VuiSession *s, const char *name, b32 *out_matched) {
    *out_matched = 1;
    if (cstr_eq(name, "wide_margin_ultrawide"))           return vui_scen_wide_margin_ultrawide(s, name);
    if (cstr_eq(name, "hidpi_2x"))                        return vui_scen_hidpi_2x(s, name);
    if (cstr_eq(name, "distraction_free"))                return vui_scen_distraction_free(s, name);
    if (cstr_eq(name, "settings_margin_pin"))             return vui_scen_settings_margin_pin(s, name);
    if (cstr_eq(name, "binary_file"))                     return vui_scen_binary_file(s, name);
    if (cstr_eq(name, "fitts_scroll_find_caret"))         return vui_scen_fitts_scroll_find_caret(s, name);
    if (cstr_eq(name, "polish_popovers_and_hscroll"))     return vui_scen_polish_popovers_and_hscroll(s, name);
    if (cstr_eq(name, "command_palette_and_drop"))        return vui_scen_command_palette_and_drop(s, name);
    if (cstr_eq(name, "markdown_raw_and_wysiwyg"))        return vui_scen_markdown_raw_and_wysiwyg(s, name);
    if (cstr_eq(name, "previews_and_click_open"))         return vui_scen_previews_and_click_open(s, name);
    if (cstr_eq(name, "visual_nav_and_scroll_clamp"))     return vui_scen_visual_nav_and_scroll_clamp(s, name);
    if (cstr_eq(name, "md_codeblock_images_and_checkbox")) return vui_scen_md_codeblock_images_and_checkbox(s, name);
    if (cstr_eq(name, "drag_text_and_keep_in_view"))      return vui_scen_drag_text_and_keep_in_view(s, name);
    if (cstr_eq(name, "md_wrap_click_hscroll_and_overlays")) return vui_scen_md_wrap_click_hscroll_and_overlays(s, name);
    *out_matched = 0;
    return 0;
}
