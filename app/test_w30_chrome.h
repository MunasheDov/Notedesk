#pragma once

/* app/test_w30_chrome.h — Wave 1B tests: scrollable menus, tab overflow/pinning, tab ctx menu. */

static void test_w30_menu_scroll_kb(void) {
    NoteApp *app = (NoteApp *)os_mem_alloc(sizeof(NoteApp));
    CHECK(app != 0);
    mem_zero(app, sizeof(*app));
    note_app_init_opts(app, 0, 1);
    app->last_win_h = 400;
    app->zoom = 1.0f;
    app->popover = POP_TOOLS;
    app->menu_sel_idx = 0;
    app->menu_kb_active = 1;

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    v3->menu_scroll_pop = POP_TOOLS;
    v3->menu_scroll_y = 0;

    b32 redraw = 0;
    (void)note_menu_handle_key(app, OS_KEY_END, 0, 1.0, &redraw);
    CHECK(v3->menu_scroll_y >= 0);

    (void)note_menu_handle_key(app, OS_KEY_HOME, 0, 1.1, &redraw);
    CHECK(v3->menu_scroll_y == 0);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w30_tab_pin_and_ctx(void) {
    NoteApp *app = (NoteApp *)os_mem_alloc(sizeof(NoteApp));
    CHECK(app != 0);
    mem_zero(app, sizeof(*app));
    note_app_init_opts(app, 0, 1);

    for (i32 i = 0; i < 4 && app->tab_count < 4; ++i) {
        note_app_new_scratch_tab(app, 1);
    }
    CHECK(app->tab_count == 4);

    /* Pin tab 2 -> should be marked pinned and move left */
    NoteTabV3Ext *ext = note_tab_v3_ensure(&app->tabs[2]);
    CHECK(ext != 0);
    ext->pinned = 1;
    note_app_reorder_tab(app, 2, 0);
    CHECK(app->tabs[0].v3_ext != 0);
    CHECK(((NoteTabV3Ext *)app->tabs[0].v3_ext)->pinned == 1);

    /* Unpinned tabs are still closable while pinned tab 0 stays */
    for (i32 i = app->tab_count - 1; i > 0; --i) {
        NoteTab *t = &app->tabs[i];
        if (!t->v3_ext || !((NoteTabV3Ext *)t->v3_ext)->pinned) {
            note_app_close_tab(app, i, 1);
        }
    }
    CHECK(app->tab_count == 1);
    CHECK(app->tabs[0].v3_ext != 0);
    CHECK(((NoteTabV3Ext *)app->tabs[0].v3_ext)->pinned == 1);

    /* Clipboard copy path/name helpers */
    cstr_copy_cstr(app->tabs[0].path, (isize)sizeof(app->tabs[0].path), "/tmp/demo_w30.txt");
    app->tabs[0].is_scratch = 0;
    os_clipboard_set(str_from_cstr(app->tabs[0].path));
    ArenaTemp sc = scratch_begin(0, 0);
    Str clip = os_clipboard_get(sc.arena);
    CHECK(str_eq(clip, STR("/tmp/demo_w30.txt")));
    scratch_end(sc);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w30_menu_hover_switch_regression(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    app->classic_menus = 1;
    u32 *fb = (u32 *)os_mem_calloc((usize)(960 * 600), sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, 960, 600);
        OS_Input inp = {0};
        inp.focused = 1;
        inp.mouse_in_window = 1;
        (void)note_app_update_and_render(app, &inp, &cv, 1.0);

        /* Click File menu button to open POP_MENU_FILE (arms pop_fast_paint) */
        Rect r_file = app->anchors.menu_file_btn;
        Rect r_edit = app->anchors.menu_edit_btn;
        CHECK(r_file.w > 0 && r_edit.w > 0);
        inp.mouse_x = r_file.x + r_file.w / 2;
        inp.mouse_y = r_file.y + r_file.h / 2;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        inp.btn_down[OS_MBTN_LEFT] = 1;
        (void)note_app_update_and_render(app, &inp, &cv, 1.1);
        CHECK(app->popover == POP_MENU_FILE);

        /* Release mouse, then move horizontally onto Edit menu button (must switch even with pop_fast_paint valid) */
        inp.btn_pressed[OS_MBTN_LEFT] = 0;
        inp.btn_down[OS_MBTN_LEFT] = 0;
        inp.btn_released[OS_MBTN_LEFT] = 1;
        (void)note_app_update_and_render(app, &inp, &cv, 1.2);
        inp.btn_released[OS_MBTN_LEFT] = 0;
        inp.mouse_x = r_edit.x + r_edit.w / 2;
        inp.mouse_y = r_edit.y + r_edit.h / 2;
        (void)note_app_update_and_render(app, &inp, &cv, 1.3);
        CHECK(app->popover == POP_MENU_EDIT);
        os_mem_free(fb);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w30_chrome_tests(void) {
    test_w30_menu_scroll_kb();
    test_w30_tab_pin_and_ctx();
    test_w30_menu_hover_switch_regression();
}
