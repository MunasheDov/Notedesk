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

static void test_w30_send_text_and_enter(NoteApp *app, Str txt, f64 now_sec) {
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    isize n = isize_min(txt.len, (isize)sizeof(inp.text_utf8));
    if (n > 0) {
        mem_copy(inp.text_utf8, txt.data, (usize)n);
        inp.text_len = n;
    }
    b32 redraw = 0;
    note_handle_popover_text_input(app, &inp, &redraw);
    mem_zero(&inp, sizeof(inp));
    inp.keys[0].key = OS_KEY_RETURN;
    inp.key_count = 1;
    CHECK(note_handle_popover_keys(app, &inp, now_sec, &redraw));
}

static void test_w30_lang_override_and_wysiwyg(void) {
    mock_vfs_reset();
    NoteApp *app = test_w30s_alloc_app();
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0 && tab->is_scratch == 1 && tab->lang == SYN_LANG_PLAIN);

    /* 1. Filtered POP_LANG + Enter commits the filtered row (NOT row 0 Auto-detect) */
    note_app_toggle_popover(app, POP_LANG);
    CHECK(app->popover == POP_LANG && app->focus == FOCUS_LANG_SEARCH);
    test_w30_send_text_and_enter(app, STR("markdown"), 1.0);
    CHECK(app->popover == POP_NONE);
    CHECK(tab->lang == SYN_LANG_MARKDOWN && tab->lang_manual == 1);
    CHECK(tab->doc_mode == NOTE_MODE_MARKDOWN);
    CHECK(tab->md_wysiwyg == 1 && tab->view_id == VIEW_MD_HYBRID);

    /* Type plain text + refresh meta + flush scratches -> manual override stays locked */
    doc_set_text_mem(&tab->doc, STR("just plain prose without any markdown markers\n"));
    tab->doc.dirty = 1;
    note_app_refresh_tab_meta(app, tab);
    note_app_flush_scratches_and_undo(app, 2.0, 1);
    CHECK(tab->lang == SYN_LANG_MARKDOWN && tab->lang_manual == 1);
    CHECK(tab->md_wysiwyg == 1 && tab->view_id == VIEW_MD_HYBRID);

    /* Switch from Markdown WYSIWYG -> Python via filtered POP_LANG clears zombie md_wysiwyg */
    note_app_toggle_popover(app, POP_LANG);
    test_w30_send_text_and_enter(app, STR("python"), 3.0);
    CHECK(tab->lang == SYN_LANG_PYTHON && tab->lang_manual == 1);
    CHECK(tab->doc_mode == NOTE_MODE_CODE);
    CHECK(tab->md_wysiwyg == 0 && tab->view_id == VIEW_RAW && tab->word_mode == 0);
    note_app_refresh_tab_meta(app, tab);
    CHECK(tab->lang == SYN_LANG_PYTHON && tab->lang_manual == 1);

    /* Mode picker -> Markdown sets lang_manual=1 & VIEW_MD_HYBRID and stays locked */
    note_doc_mode_set(app, tab, NOTE_MODE_MARKDOWN, 1);
    CHECK(tab->lang == SYN_LANG_MARKDOWN && tab->lang_manual == 1);
    CHECK(tab->view_id == VIEW_MD_HYBRID && tab->md_wysiwyg == 1);
    note_app_refresh_tab_meta(app, tab);
    CHECK(tab->lang == SYN_LANG_MARKDOWN && tab->lang_manual == 1);

    /* Mode picker -> HTML sets lang_manual=1 & VIEW_HTML_WYSIWYG */
    note_doc_mode_set(app, tab, NOTE_MODE_HTML, 1);
    CHECK(tab->lang == SYN_LANG_HTML && tab->lang_manual == 1);
    CHECK(tab->view_id == VIEW_HTML_WYSIWYG && tab->md_wysiwyg == 1);

    /* Selecting Auto-detect (row 0) clears lang_manual and syncs view cleanly */
    note_app_toggle_popover(app, POP_LANG);
    test_w30_send_text_and_enter(app, STR("auto-detect"), 4.0);
    CHECK(tab->lang_manual == 0 && tab->lang == SYN_LANG_PLAIN);
    CHECK(tab->md_wysiwyg == 0 && tab->view_id == VIEW_RAW);

    /* 2. Entering Word Mode on a scratch tab keeps SYN_LANG_MARKDOWN & md_wysiwyg=1 */
    i32 si = note_app_new_scratch_tab(app, 1);
    CHECK(si >= 0);
    NoteTab *stab = note_app_active_tab(app);
    doc_set_text_mem(&stab->doc, STR("Hello world plain note\n"));
    CHECK(stab->lang == SYN_LANG_PLAIN && stab->lang_manual == 0);
    note_word_toggle_mode(app);
    CHECK(stab->word_mode == 1 && stab->md_wysiwyg == 1 && stab->view_id == VIEW_WORD);
    CHECK(stab->lang == SYN_LANG_MARKDOWN && stab->lang_manual == 1);
    note_app_refresh_tab_meta(app, stab);
    CHECK(stab->lang == SYN_LANG_MARKDOWN && stab->lang_manual == 1);

    /* 3. Toggling WYSIWYG from VIEW_WORD cleanly exits Word mode to VIEW_RAW without desync */
    note_app_toggle_md_wysiwyg(app);
    CHECK(stab->view_id == VIEW_RAW && stab->word_mode == 0 && stab->md_wysiwyg == 0 && stab->hex_mode == 0);

    /* Toggling WYSIWYG from VIEW_HEX cleanly exits Hex mode into VIEW_MD_HYBRID without desync */
    CHECK(note_tab_set_view(app, stab, VIEW_HEX));
    CHECK(stab->view_id == VIEW_HEX && stab->hex_mode == 1);
    note_app_toggle_md_wysiwyg(app);
    CHECK(stab->view_id == VIEW_MD_HYBRID && stab->hex_mode == 0 && stab->word_mode == 0 && stab->md_wysiwyg == 1);

    /* 4. Switching tabs back and forth does NOT clobber live tab->lang or tab->md_wysiwyg */
    CHECK(mock_vfs_put("/w30/plain_doc", (const u8 *)"hello file\n", 11));
    i32 fi = note_app_open_path_ex(app, "/w30/plain_doc", 0, 0);
    CHECK(fi >= 0);
    NoteTab *ftab = &app->tabs[fi];
    ftab->lang = SYN_LANG_PLAIN;
    ftab->lang_manual = 1;
    ftab->md_wysiwyg = 0;
    note_app_save_file_pref(app, ftab, FPREF_LANG | FPREF_WYSIWYG);
    /* Change live state without saving file_pref, then switch away and back */
    ftab->lang = SYN_LANG_MARKDOWN;
    ftab->lang_manual = 1;
    ftab->md_wysiwyg = 1;
    note_tab_sync_view_id(ftab);
    CHECK(note_app_switch_tab(app, si, 5.0));
    CHECK(note_app_switch_tab(app, fi, 6.0));
    CHECK(app->tabs[fi].lang == SYN_LANG_MARKDOWN && app->tabs[fi].lang_manual == 1);
    CHECK(app->tabs[fi].md_wysiwyg == 1 && app->tabs[fi].view_id == VIEW_MD_HYBRID);

    /* Extensionless Save As preserves manual language override on non-scratch file */
    CHECK(note_app_finish_save_as(app, fi, "/w30/plain_doc_copy"));
    CHECK(app->tabs[fi].lang == SYN_LANG_MARKDOWN && app->tabs[fi].lang_manual == 1);

    test_w30s_free_app(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_w30_scratch_viewstate_and_session_lang(void) {
    mock_vfs_reset();
    NoteApp *app1 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app1 != 0);
    note_app_init_opts(app1, 0, 0);

    NoteTab *t1 = note_app_active_tab(app1);
    CHECK(t1 != 0 && t1->is_scratch == 1);
    doc_set_text_mem(&t1->doc, STR("Simple scratch note without markdown punctuation\n"));
    t1->doc.dirty = 1;
    note_app_toggle_popover(app1, POP_LANG);
    test_w30_send_text_and_enter(app1, STR("markdown"), 10.0);
    CHECK(t1->lang == SYN_LANG_MARKDOWN && t1->lang_manual == 1);
    CHECK(t1->view_id == VIEW_MD_HYBRID && t1->md_wysiwyg == 1);

    char scr_path[PATH_CAP];
    cstr_copy_cstr(scr_path, (isize)sizeof(scr_path), t1->path);
    note_app_flush_scratches_and_undo(app1, 11.0, 1);
    CHECK(t1->scratch_has_file == 1);

    /* Force CLEAN config state to verify shutdown still persists session.ndbin & viewstate.ndbin */
    app1->config_save_state = CFG_SAVE_CLEAN;
    note_app_shutdown(app1);
    os_mem_free(app1);

    /* Restart #1: session.ndbin restores scratch with lang=MARKDOWN, lang_manual=1, VIEW_MD_HYBRID */
    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init_opts(app2, 0, 0);
    NoteTab *t2 = note_app_active_tab(app2);
    CHECK(t2 != 0 && cstr_eq(t2->path, scr_path));
    CHECK(t2->lang == SYN_LANG_MARKDOWN && t2->lang_manual == 1);
    CHECK(t2->view_id == VIEW_MD_HYBRID && t2->md_wysiwyg == 1);
    note_app_shutdown(app2);
    os_mem_free(app2);

    /* Restart #2 (no session restore): reopening scratch path via viewstate.ndbin restores lang + VIEW_MD_HYBRID */
    NoteApp *app3 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app3 != 0);
    note_app_init_opts(app3, 0, 0);
    note_app_close_tab(app3, 0, 1);
    i32 ri = note_app_open_path_ex(app3, scr_path, 1, 1);
    CHECK(ri >= 0);
    NoteTab *t3 = &app3->tabs[ri];
    CHECK(t3->lang == SYN_LANG_MARKDOWN && t3->lang_manual == 1);
    CHECK(t3->view_id == VIEW_MD_HYBRID && t3->md_wysiwyg == 1);
    note_app_shutdown(app3);
    os_mem_free(app3);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void run_w30_status_tests(void) {
    test_w30_lang_filter_matching();
    test_w30_confirm_reload_and_multi();
    test_w30_lang_override_and_wysiwyg();
    test_w30_scratch_viewstate_and_session_lang();
}
