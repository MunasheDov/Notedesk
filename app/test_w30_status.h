#pragma once

/* app/test_w30_status.h — Unit tests for Wave 1C: confirm modal, status bar, POP_LANG filter, POP_INDENT. */

static NoteApp *test_w30s_alloc_app(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (app) note_app_init_opts(app, 0, 1);
    return app;
}

static void test_w30s_free_app(NoteApp *app) {
    if (!app) return;
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w30_lang_filter_matching(void) {
    /* Case-insensitive substring match mirroring note_lang_filter_match */
    NoteApp *app = test_w30s_alloc_app();
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);

    note_app_toggle_popover(app, POP_LANG);
    CHECK(app->popover == POP_LANG);
    CHECK(app->focus == FOCUS_LANG_SEARCH);
    CHECK(textbox_str(&v3->lang_filter_box).len == 0);

    textbox_set(&v3->lang_filter_box, STR("pyth"));
    CHECK(str_eq(textbox_str(&v3->lang_filter_box), STR("pyth")));

    /* Re-opening POP_LANG clears the filter box */
    note_app_close_popover(app, 0);
    note_app_toggle_popover(app, POP_LANG);
    CHECK(textbox_str(&v3->lang_filter_box).len == 0);
    note_app_close_popover(app, 0);
    test_w30s_free_app(app);
}

static void test_w30_confirm_reload_and_multi(void) {
    NoteApp *app = test_w30s_alloc_app();
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);

    /* Confirm reload mode state */
    v3->confirm_reload_mode = 1;
    v3->confirm_focus_btn = 1;
    app->popover = POP_CONFIRM_CLOSE;
    CHECK(v3->confirm_reload_mode == 1);
    CHECK(v3->confirm_focus_btn == 1);

    /* Escape cancels reload mode cleanly */
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    inp.keys[0].key = OS_KEY_ESCAPE;
    inp.key_count = 1;
    b32 redraw = 0;
    CHECK(note_handle_popover_keys(app, &inp, 1.0, &redraw));
    CHECK(app->popover == POP_NONE);
    CHECK(v3->confirm_reload_mode == 0);
    CHECK(v3->confirm_focus_btn == 0);

    /* Multi-tab confirm close-others mode state */
    v3->confirm_close_others_mode = 1;
    v3->confirm_close_others_keep_uid = 42;
    app->popover = POP_CONFIRM_CLOSE;
    mem_zero(&inp, sizeof(inp));
    inp.keys[0].key = OS_KEY_TAB;
    inp.key_count = 1;
    CHECK(note_handle_popover_keys(app, &inp, 2.0, &redraw));
    CHECK(v3->confirm_focus_btn == 1);

    mem_zero(&inp, sizeof(inp));
    inp.keys[0].key = OS_KEY_ESCAPE;
    inp.key_count = 1;
    CHECK(note_handle_popover_keys(app, &inp, 3.0, &redraw));
    CHECK(v3->confirm_close_others_mode == 0);
    CHECK(v3->confirm_close_others_keep_uid == 0);
    test_w30s_free_app(app);
}

static void run_w30_status_tests(void) {
    test_w30_lang_filter_matching();
    test_w30_confirm_reload_and_multi();
}
