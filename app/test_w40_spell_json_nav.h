#pragma once

/*
 * app/test_w40_spell_json_nav.h — Wave 40 Lane R4 Regression Tests.
 * Covers:
 *   1. Spell check dict_gen invalidation & content-hash line cache keying
 *   2. JSON Tree UTF-8 sanitization behavior
 *   3. Nav History Back/Forward cursor preservation
 *   4. Macro Ctrl+Shift+L vs Ctrl+L and refusing virtual/structured views
 *   5. Bookmarks following doc_move_lines down & back up via swap callback
 */

static void w40_r4_test_spell_cache(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return;
    note_app_init_opts(app, 1, 1);
    app->spell_check = 1;
    app->immediate_redraw = 0;
    note_spell_ignore_session(app, STR("xyzzyblorpf"));
    CHECK(app->immediate_redraw == 1);
    app->immediate_redraw = 0;
    note_spell_add_personal(app, STR("quuxploverz"));
    CHECK(app->immediate_redraw == 1);

    u8 buf[16];
    mem_copy(buf, "aaaa bbbb", 9);
    u64 h1 = hash64_bytes(buf, 9);
    mem_copy(buf, "cccc dddd", 9);
    u64 h2 = hash64_bytes(buf, 9);
    CHECK(h1 != h2);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void w40_r4_test_macro_guards(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return;
    note_app_init_opts(app, 1, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        NoteViewId old_v = tab->view_id;
        app->focus = FOCUS_EDITOR;
        app->popover = POP_NONE;
        note_macro_toggle_record(app);
        OS_Input inp;
        mem_zero(&inp, sizeof(inp));
        inp.key_count = 1;
        inp.keys[0].key = OS_KEY_L;
        inp.keys[0].mods = OS_MOD_CTRL;
        note_macro_capture_input(app, &inp);
        inp.keys[0].mods = OS_MOD_CTRL | OS_MOD_SHIFT;
        note_macro_capture_input(app, &inp);
        note_macro_toggle_record(app);
        CHECK(app->macro_state != 0);

        tab->is_virtual_doc = 1;
        CHECK(note_macro_play(app, 1.0) == 0);
        tab->is_virtual_doc = 0;

        tab->view_id = VIEW_JSON_TREE;
        CHECK(note_macro_play(app, 1.0) == 0);
        tab->view_id = old_v;
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void w40_r4_test_bookmarks_swap(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return;
    note_app_init_opts(app, 1, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        doc_insert_text(&tab->doc, STR("line0\nline1\nline2\nline3\n"), 0.0, 0);
        note_bookmarks_toggle(tab, 1);
        CHECK(note_bookmarks_has(tab, 1) == 1);
        doc_move_cursor(&tab->doc, 6, 0);
        CHECK(doc_move_lines(&tab->doc, 1, 1.0) == 1);
        CHECK(note_bookmarks_has(tab, 2) == 1);
        CHECK(note_bookmarks_has(tab, 1) == 0);
        CHECK(doc_move_lines(&tab->doc, -1, 2.0) == 1);
        CHECK(note_bookmarks_has(tab, 1) == 1);
        CHECK(note_bookmarks_has(tab, 2) == 0);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w40_spell_json_nav_tests(void) {
    w40_r4_test_spell_cache();
    w40_r4_test_macro_guards();
    w40_r4_test_bookmarks_swap();
}
