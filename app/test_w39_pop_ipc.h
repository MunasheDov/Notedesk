#ifndef APP_TEST_W39_POP_IPC_H
#define APP_TEST_W39_POP_IPC_H

/* Unit tests for Lane 5B (Popovers, Theme Studio, V3 Defaults, Menus/Settings,
 * Find F3, Quick Open, and Agent IPC fixes). */

static void w39_test_theme_studio_slug_sanitization(void) {
    char buf[64];
    note_ts_sanitize_slug(STR("../config"), buf, (isize)sizeof(buf));
    CHECK(cstr_eq(buf, "config"));
    note_ts_sanitize_slug(STR("..\\..\\evil/name"), buf, (isize)sizeof(buf));
    CHECK(cstr_eq(buf, "evilname"));
    note_ts_sanitize_slug(STR("...///"), buf, (isize)sizeof(buf));
    CHECK(cstr_eq(buf, "imported_theme"));
    note_ts_sanitize_slug(STR("My_Dark-Theme_2"), buf, (isize)sizeof(buf));
    CHECK(cstr_eq(buf, "my_dark-theme_2"));
}

static void w39_test_v3_auto_close_pairs_default(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) {
        CHECK(0);
        return;
    }
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    if (v3) CHECK(v3->auto_close_pairs == 1);
    os_mem_free(app->v3_app);
    os_mem_free(app);
}

static void w39_test_confirm_close_clears_v3_modes(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) {
        CHECK(0);
        return;
    }
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    if (v3) {
        app->popover = POP_CONFIRM_CLOSE;
        v3->confirm_reload_mode = 1;
        v3->confirm_close_others_mode = 1;
        v3->confirm_close_others_keep_uid = 42;
        v3->confirm_focus_btn = 2;
        note_app_close_popover(app, 1);
        CHECK(app->popover == POP_NONE);
        CHECK(v3->confirm_reload_mode == 0);
        CHECK(v3->confirm_close_others_mode == 0);
        CHECK(v3->confirm_close_others_keep_uid == 0);
        CHECK(v3->confirm_focus_btn == 0);
    }
    os_mem_free(app->v3_app);
    os_mem_free(app);
}

static void w39_test_quick_open_reset_on_palette(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) {
        CHECK(0);
        return;
    }
    note_app_open_quick_open(app);
    CHECK(app->popover == POP_PALETTE);
    note_app_close_popover(app, 1);
    CHECK(app->popover == POP_NONE);
    note_app_open_palette(app);
    CHECK(app->popover == POP_PALETTE);
    CHECK(app->focus == FOCUS_PALETTE);
    note_app_close_popover(app, 1);
    os_mem_free(app->v3_app);
    os_mem_free(app);
}

static void w39_test_find_f3_selection_and_regex_word(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) {
        CHECK(0);
        return;
    }
    note_app_init_opts(app, 1, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        doc_set_text_mem(&tab->doc, STR("foo foobar foo bar foo"));
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        CHECK(v3 != 0);
        if (v3) {
            app->find_regex = 1;
            app->find_whole_word = 1;
            textbox_set(&app->find_box, STR("foo"));
            v3->find_in_sel = 1;
            v3->find_sel_lo = 4;
            v3->find_sel_hi = 15;
            tab->doc.cursor = 4;
            tab->doc.sel_anchor = 4;
            tab->doc.has_sel = 0;
            b32 ok = note_cmd_exec(app, CMD_FIND_NEXT, 1.0);
            CHECK(ok == 1);
            i64 lo = 0, hi = 0;
            CHECK(doc_sel_range(&tab->doc, &lo, &hi) == 1);
            CHECK(lo == 11 && hi == 14);
        }
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w39_pop_ipc_tests(void) {
    w39_test_theme_studio_slug_sanitization();
    w39_test_v3_auto_close_pairs_default();
    w39_test_confirm_close_clears_v3_modes();
    w39_test_quick_open_reset_on_palette();
    w39_test_find_f3_selection_and_regex_word();
}

#endif /* APP_TEST_W39_POP_IPC_H */
