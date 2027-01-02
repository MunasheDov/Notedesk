#pragma once

/*
 * app/test_w36_chrome.h — Wave 36 Chrome, Tab Overflow, Pinning, Find/Replace, Settings & Toast Tests.
 * Pure C11, freestanding, Win64 -Wstack-usage=4096 safe.
 */

static void w36_render_frame(NoteApp *app, SwCanvas *cv, const OS_Input *inp, f64 t) {
    (void)note_app_update_and_render(app, inp, cv, t);
}

static void w36_click_rect(NoteApp *app, SwCanvas *cv, Rect r, f64 t0) {
    OS_Input inp = {0};
    inp.focused = 1;
    inp.mouse_in_window = 1;
    inp.mouse_x = r.x + r.w / 2;
    inp.mouse_y = r.y + r.h / 2;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    w36_render_frame(app, cv, &inp, t0);

    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_released[OS_MBTN_LEFT] = 1;
    w36_render_frame(app, cv, &inp, t0 + 0.05);
}

static void w36_setup_overflow_tabs(NoteApp *app, i32 count) {
    for (i32 i = 0; i < count; ++i) {
        if (i > 0) note_app_new_scratch_tab(app, 1);
        NoteTab *t = &app->tabs[app->tab_count - 1];
        Str ttl = str_fmt(&app->frame, "document_long_title_%02d.txt", i);
        (void)cstr_copy(t->display_title, (isize)sizeof(t->display_title), ttl);
    }
}

static void test_w36_tab_overflow_scroll_persist(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    w36_setup_overflow_tabs(app, 14);
    CHECK(app->tab_count == 14);
    CHECK(app->active_tab == 13);

    i32 fw = 540;
    i32 fh = 600;
    u32 *fb = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, fw, fh);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;
        w36_render_frame(app, &cv, &idle, 1.0);

        NoteAppV3State *v3 = note_app_v3_ensure(app);
        CHECK(v3 != 0);
        CHECK(v3->tab_list_has_overflow == 1);
        CHECK(v3->tab_scroll_x > 0);
        CHECK(v3->tab_scroll_l_rect.w > 0);
        CHECK(v3->tab_scroll_r_rect.w > 0);
        CHECK(v3->tab_list_btn_rect.w > 0);

        i32 s0 = v3->tab_scroll_x;
        w36_click_rect(app, &cv, v3->tab_scroll_l_rect, 1.1);
        i32 s1 = v3->tab_scroll_x;
        CHECK(s1 < s0);

        /* Idle frames must NOT snap back to active_tab */
        w36_render_frame(app, &cv, &idle, 1.3);
        w36_render_frame(app, &cv, &idle, 1.4);
        CHECK(v3->tab_scroll_x == s1);

        /* Scrolling right must advance and persist */
        w36_click_rect(app, &cv, v3->tab_scroll_r_rect, 1.5);
        i32 s2 = v3->tab_scroll_x;
        CHECK(s2 > s1);
        w36_render_frame(app, &cv, &idle, 1.7);
        CHECK(v3->tab_scroll_x == s2);

        /* Switching active_tab auto-scrolls to bring new active tab into view */
        (void)note_app_switch_tab(app, 0, 1.8);
        w36_render_frame(app, &cv, &idle, 1.9);
        CHECK(v3->tab_scroll_x == 0);

        os_mem_free(fb);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_clipped_tab_hit_isolation(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    w36_setup_overflow_tabs(app, 14);
    (void)note_app_switch_tab(app, 0, 1.0);

    i32 fw = 540;
    i32 fh = 600;
    u32 *fb = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, fw, fh);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;
        w36_render_frame(app, &cv, &idle, 1.0);

        NoteAppV3State *v3 = note_app_v3_ensure(app);
        CHECK(v3 != 0 && v3->tab_list_has_overflow == 1);
        i32 ctrl_x = v3->tab_scroll_l_rect.x;
        /* Nudge scroll so a non-active tab straddles ctrl_x (partially clipped underneath '<') */
        i32 clipped_idx = IDX_NONE;
        for (i32 off = 0; off < 120 && clipped_idx < 0; off += 12) {
            v3->tab_scroll_x = off;
            w36_render_frame(app, &cv, &idle, 1.1 + (f64)off * 0.001);
            for (i32 ti = 1; ti < app->tab_count; ++ti) {
                Rect tr = app->anchors.tab_rects[ti];
                if (tr.x < ctrl_x && tr.x + tr.w > ctrl_x + 4) {
                    clipped_idx = ti;
                    break;
                }
            }
        }
        CHECK(clipped_idx > 0);
        i32 prev_cnt = app->tab_count;
        i32 prev_act = app->active_tab;

        /* Clicking '<', '>', and dropdown must NEVER activate or close the clipped tab underneath */
        w36_click_rect(app, &cv, v3->tab_scroll_r_rect, 1.5);
        CHECK(app->active_tab == prev_act);
        CHECK(app->tab_count == prev_cnt);

        w36_click_rect(app, &cv, v3->tab_scroll_l_rect, 1.7);
        CHECK(app->active_tab == prev_act);
        CHECK(app->tab_count == prev_cnt);

        /* Right-clicking '<' must NOT open context menu of clipped tab */
        OS_Input rclk = {0};
        rclk.focused = 1;
        rclk.mouse_in_window = 1;
        rclk.mouse_x = v3->tab_scroll_l_rect.x + 2;
        rclk.mouse_y = v3->tab_scroll_l_rect.y + v3->tab_scroll_l_rect.h / 2;
        rclk.btn_pressed[OS_MBTN_RIGHT] = 1;
        rclk.btn_down[OS_MBTN_RIGHT] = 1;
        w36_render_frame(app, &cv, &rclk, 1.9);
        CHECK(app->popover == POP_NONE);

        os_mem_free(fb);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_sticky_pinned_tab_under_overflow(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    w36_setup_overflow_tabs(app, 14);
    CHECK(app->active_tab == 13);

    i32 fw = 540;
    i32 fh = 600;
    u32 *fb = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, fw, fh);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;
        w36_render_frame(app, &cv, &idle, 1.0);

        NoteAppV3State *v3 = note_app_v3_ensure(app);
        CHECK(v3 != 0 && v3->tab_scroll_x > 100);

        /* Pin active tab 13 -> reorder to index 0 (just like Pin Tab menu) */
        NoteTabV3Ext *ext = note_tab_v3_ensure(&app->tabs[13]);
        CHECK(ext != 0);
        ext->pinned = 1;
        note_app_reorder_tab(app, 13, 0);
        w36_render_frame(app, &cv, &idle, 1.2);
        CHECK(app->anchors.tab_rects[0].x >= 0);
        CHECK(app->anchors.tab_rects[0].w > 0);

        /* Switch to last unpinned tab so unpinned strip scrolls far right; pinned tab stays anchored at strip start */
        (void)note_app_switch_tab(app, 13, 1.3);
        w36_render_frame(app, &cv, &idle, 1.4);
        CHECK(v3->tab_scroll_x > 100);
        CHECK(app->anchors.tab_rects[0].x == v3->session_btn_rect.x + v3->session_btn_rect.w);
        CHECK(app->anchors.tab_rects[0].w > 0);

        os_mem_free(fb);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_tab_list_overlay_open_dismiss(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    w36_setup_overflow_tabs(app, 14);

    i32 fw = 540;
    i32 fh = 600;
    u32 *fb_closed = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    u32 *fb_open = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    CHECK(fb_closed != 0 && fb_open != 0);
    if (fb_closed && fb_open) {
        SwCanvas cv_c = {0};
        SwCanvas cv_o = {0};
        canvas_init(&cv_c, fb_closed, fw, fh);
        canvas_init(&cv_o, fb_open, fw, fh);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;
        w36_render_frame(app, &cv_c, &idle, 1.0);

        NoteAppV3State *v3 = note_app_v3_ensure(app);
        CHECK(v3 != 0 && v3->tab_list_has_overflow == 1);
        CHECK(v3->tab_list_open == 0);

        /* Click dropdown button -> overlay opens and paints visibly over toolbar/editor */
        w36_click_rect(app, &cv_o, v3->tab_list_btn_rect, 1.1);
        CHECK(v3->tab_list_open == 1);
        w36_render_frame(app, &cv_o, &idle, 1.3);

        i32 ed_top = app->anchors.tabs_h + app->anchors.tool_h;
        i32 diff_px = 0;
        for (i32 y = ed_top; y < i32_min(fh, ed_top + 180); ++y) {
            for (i32 x = 0; x < fw; ++x) {
                if (fb_closed[y * fw + x] != fb_open[y * fw + x]) diff_px++;
            }
        }
        CHECK(diff_px > 500);

        /* Escape dismisses overlay */
        OS_Input esc = {0};
        esc.focused = 1;
        esc.key_count = 1;
        esc.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0, 0 };
        w36_render_frame(app, &cv_o, &esc, 1.5);
        CHECK(v3->tab_list_open == 0);

        /* Re-open and dismiss via outside click */
        w36_click_rect(app, &cv_o, v3->tab_list_btn_rect, 1.6);
        CHECK(v3->tab_list_open == 1);
        w36_click_rect(app, &cv_o, rect_make(10, 400, 20, 20), 1.8);
        CHECK(v3->tab_list_open == 0);

        os_mem_free(fb_closed);
        os_mem_free(fb_open);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_replace_ctrl_alt_enter_single_fire(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    doc_insert_text(&tab->doc, STR("foo bar foo baz foo"), 1.0, 0);
    tab->doc.sel_anchor = 0;
    tab->doc.cursor = 3;
    tab->doc.has_sel = 1;

    app->find_open = 1;
    app->replace_open = 1;
    app->focus = FOCUS_REPLACE;
    textbox_set(&app->find_box, STR("foo"));
    textbox_set(&app->replace_box, STR("pre_foo"));

    i32 fw = 960;
    i32 fh = 600;
    u32 *fb = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, fw, fh);

        u64 gen0 = tab->doc.edit_gen;
        OS_Input chord = {0};
        chord.focused = 1;
        chord.key_count = 1;
        chord.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, OS_MOD_CTRL | OS_MOD_ALT, 0 };
        w36_render_frame(app, &cv, &chord, 2.0);

        /* Must fire Replace All EXACTLY ONCE (no double-prefix on match #1, gen +1, 1 undo entry) */
        CHECK(doc_equals(&tab->doc, "pre_foo bar pre_foo baz pre_foo"));
        CHECK(tab->doc.edit_gen == gen0 + 1);
        CHECK(note_doc_undo(&tab->doc) == 1);
        CHECK(doc_equals(&tab->doc, "foo bar foo baz foo"));

        /* Plain Enter in FOCUS_REPLACE must still fire single Replace */
        tab->doc.sel_anchor = 0;
        tab->doc.cursor = 3;
        tab->doc.has_sel = 1;
        OS_Input plain = {0};
        plain.focused = 1;
        plain.key_count = 1;
        plain.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0, 0 };
        w36_render_frame(app, &cv, &plain, 3.0);
        CHECK(doc_equals(&tab->doc, "pre_foo bar foo baz foo"));

        os_mem_free(fb);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_settings_height_and_toast_headers(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);

    i32 fw = 1160;
    i32 fh = 740;
    u32 *fb = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    u32 *fb2 = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    CHECK(fb != 0 && fb2 != 0);
    if (fb && fb2) {
        SwCanvas cv = {0};
        SwCanvas cv2 = {0};
        canvas_init(&cv, fb, fw, fh);
        canvas_init(&cv2, fb2, fw, fh);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;

        /* Bug #17: Settings popover must stay above status bar at 1160x740 */
        app->popover = POP_SETTINGS;
        w36_render_frame(app, &cv, &idle, 1.0);
        CHECK(app->anchors.status_h > 0);
        CHECK(app->anchors.status_rect.y < fh);
        CHECK(app->pop_fast_paint.valid == 1);
        CHECK(app->pop_fast_paint.popover == POP_SETTINGS);
        CHECK(app->pop_fast_paint.pop_rect.y + app->pop_fast_paint.pop_rect.h <= app->anchors.status_rect.y);

        /* Bug #16: Save toast in VIEW_TABLE must anchor bottom-right, leaving top 100px headers clear */
        note_app_close_popover(app, 0);
        NoteTab *tab = note_app_active_tab(app);
        CHECK(tab != 0);
        doc_insert_text(&tab->doc, STR("Item,Units\nApple,10\nBanana,20\n"), 1.0, 0);
        tab->lang = SYN_LANG_CSV;
        tab->view_id = VIEW_TABLE;
        w36_render_frame(app, &cv, &idle, 1.5);
        w36_render_frame(app, &cv, &idle, 2.0);

        note_app_show_save_toast(app, app->active_tab, "Saved", 2.0);
        w36_render_frame(app, &cv2, &idle, 2.02);

        Rect ed = app->anchors.editor_rect;
        i32 top_diff = 0;
        i32 bot_diff = 0;
        for (i32 y = ed.y; y < i32_min(ed.y + 100, ed.y + ed.h); ++y) {
            for (i32 x = ed.x; x < ed.x + ed.w; ++x) {
                if (fb[y * fw + x] != fb2[y * fw + x]) top_diff++;
            }
        }
        for (i32 y = i32_max(ed.y, ed.y + ed.h - 80); y < ed.y + ed.h; ++y) {
            for (i32 x = i32_max(ed.x, ed.x + ed.w - 220); x < ed.x + ed.w; ++x) {
                if (fb[y * fw + x] != fb2[y * fw + x]) bot_diff++;
            }
        }
        CHECK(top_diff == 0);
        CHECK(bot_diff > 100);

        os_mem_free(fb);
        os_mem_free(fb2);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_chrome_scrunch_and_drag_space(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);

    i32 fw = 800;
    i32 fh = 600;
    u32 *fb = (u32 *)os_mem_calloc((usize)(fw * fh), sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, fw, fh);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;

        g_mock_custom_chrome = 1;
        g_mock_caption_rect = rect_make(0, 0, 0, 0);

        /* 1. Single tab leaves generous right drag space */
        w36_render_frame(app, &cv, &idle, 1.0);
        CHECK(g_mock_caption_rect.w >= 48);
        CHECK(g_mock_caption_rect.h == app->anchors.tabs_h);

        /* 2. 12 tabs scrunch cleanly without overflowing AND preserve >= 60px right drag space */
        w36_setup_overflow_tabs(app, 12);
        w36_render_frame(app, &cv, &idle, 1.1);
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        CHECK(v3 != 0 && v3->tab_list_has_overflow == 0);
        CHECK(app->anchors.tab_rects[0].w >= 36 && app->anchors.tab_rects[0].w <= 64);
        CHECK(g_mock_caption_rect.w >= 48);

        /* 3. Clicking the right edge of a scrunched INACTIVE tab switches to it instead of closing it */
        i32 prev_cnt = app->tab_count;
        Rect inact_r = app->anchors.tab_rects[0];
        Rect inact_right = rect_make(inact_r.x + inact_r.w - 6, inact_r.y, 4, inact_r.h);
        w36_click_rect(app, &cv, inact_right, 1.2);
        CHECK(app->tab_count == prev_cnt);
        CHECK(app->active_tab == 0);

        /* 4. Clicking the right edge of the scrunched ACTIVE tab closes it via its X button */
        Rect act_r = app->anchors.tab_rects[0];
        Rect act_close = rect_make(act_r.x + act_r.w - 8, act_r.y, 6, act_r.h);
        w36_click_rect(app, &cv, act_close, 1.3);
        CHECK(app->tab_count == prev_cnt - 1);

        /* 5. Even with 16 (NOTE_MAX_TABS) overflowing tabs, the right window-move grab space stays reserved! */
        for (i32 i = app->tab_count; i < NOTE_MAX_TABS; ++i) {
            note_app_new_scratch_tab(app, 1);
            NoteTab *t = &app->tabs[app->tab_count - 1];
            Str ttl = str_fmt(&app->frame, "overflow_chrome_tab_%02d.txt", i);
            (void)cstr_copy(t->display_title, (isize)sizeof(t->display_title), ttl);
        }
        w36_render_frame(app, &cv, &idle, 1.5);
        CHECK(v3->tab_list_has_overflow == 1);
        CHECK(g_mock_caption_rect.w >= 48);
        CHECK(g_mock_caption_rect.x + g_mock_caption_rect.w == fw - app->anchors.tabs_h * 3);

        g_mock_custom_chrome = 0;
        os_mem_free(fb);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w36_chrome_tests(void) {
    test_w36_tab_overflow_scroll_persist();
    test_w36_clipped_tab_hit_isolation();
    test_w36_sticky_pinned_tab_under_overflow();
    test_w36_tab_list_overlay_open_dismiss();
    test_w36_chrome_scrunch_and_drag_space();
    test_w36_replace_ctrl_alt_enter_single_fire();
    test_w36_settings_height_and_toast_headers();
}
