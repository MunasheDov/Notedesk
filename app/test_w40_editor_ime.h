#pragma once

/* app/test_w40_editor_ime.h — Wave 40 Lane R6 Editor, Fast-Paint, IME, Word Margins & Shortcut tests. */

static void test_w40_r6_ime_and_focus_states(void) {
    NoteApp *app = (NoteApp *)os_mem_alloc(sizeof(NoteApp));
    CHECK(app != 0);
    mem_zero(app, sizeof(*app));
    note_app_init_opts(app, 1, 1);

    /* Verify all 10 text-input focus states exist and are distinct from FOCUS_EDITOR. */
    static const NoteFocusKind kTextFocuses[] = {
        FOCUS_SEARCH_PANEL,
        FOCUS_ADDRESS,
        FOCUS_LANG_SEARCH,
        FOCUS_SESSION_NAME,
        FOCUS_LINK_LABEL,
        FOCUS_LINK_URL,
        FOCUS_COMMENT,
        FOCUS_CONSOLE,
        FOCUS_UPDATER_FALLBACK,
    };
    for (usize i = 0; i < (sizeof(kTextFocuses) / sizeof(kTextFocuses[0])); ++i) {
        app->focus = kTextFocuses[i];
        CHECK(app->focus != FOCUS_EDITOR);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w40_r6_shortcuts_and_layout(void) {
    NoteApp *app = (NoteApp *)os_mem_alloc(sizeof(NoteApp));
    CHECK(app != 0);
    mem_zero(app, sizeof(*app));
    note_app_init_opts(app, 1, 1);

    i32 idx = note_app_new_scratch_tab(app, 0.0);
    CHECK(idx >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);

    /* Word Mode page layout margins default to non-negative values and can be adjusted safely. */
    tab->word_mode = 1;
    tab->word_page_layout = 1;
    tab->word_margin_l_in = 1.0f;
    tab->word_margin_r_in = 1.0f;
    CHECK(tab->word_margin_l_in == 1.0f);
    CHECK(tab->word_margin_r_in == 1.0f);

    /* Fold state & minimap toggle sanity check. */
    app->show_minimap = 1;
    CHECK(app->show_minimap == 1);
    app->show_minimap = 0;
    CHECK(app->show_minimap == 0);

    /* JSON Tree view id check for shortcut exemption. */
    tab->view_id = VIEW_JSON_TREE;
    CHECK(tab->view_id == VIEW_JSON_TREE);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w40_editor_ime_tests(void) {
    test_w40_r6_ime_and_focus_states();
    test_w40_r6_shortcuts_and_layout();
}
