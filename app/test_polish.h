#pragma once

/*
 * app/test_polish.h — Unit Tests for External Reload, Reopen Closed Tab, Whole-Word Find,
 * Bracket Matching, Word/Char Status Counts, and OS Open-With Registration (Pure C11).
 * Included by app/test_core.c.
 */

static void test_polish_whole_word_and_brackets(void) {
    mock_vfs_reset();
    NoteDoc d;
    doc_init(&d);
    doc_set_text_mem(&d, STR("int print(uint32_t x) {\n    int y = (x + [1, 2][0]);\n    return int_val + int;\n}\n"));

    /* Whole-word find skips "print", "uint32_t", and "int_val" */
    CHECK(doc_count_matches_ex(&d, STR("int"), 1, 0, 100) == 6);
    CHECK(doc_count_matches_ex(&d, STR("int"), 1, 1, 100) == 3);

    i64 lo = 0;
    i64 hi = 0;
    CHECK(doc_find_next_ex(&d, STR("int"), 3, 1, 1, 0, &lo, &hi));
    CHECK(lo == 28 && hi == 31);
    CHECK(doc_find_next_ex(&d, STR("int"), hi, 1, 1, 0, &lo, &hi));
    CHECK(lo == 74 && hi == 77);

    /* Whole-word replace-all leaves "print", "uint32_t", "int_val" untouched */
    i32 rep_n = doc_replace_all_ex(&d, STR("int"), STR("i32"), 1, 1, 1.0);
    CHECK(rep_n == 3);
    CHECK(doc_equals(&d, "i32 print(uint32_t x) {\n    i32 y = (x + [1, 2][0]);\n    return int_val + i32;\n}\n"));

    /* Bracket matching: (), [], {}, nested, unmatched */
    i64 ba = 0;
    i64 bb = 0;
    CHECK(note_find_matching_bracket(&d, 9, &ba, &bb) && ba == 9 && bb == 20);
    CHECK(note_find_matching_bracket(&d, 21, &ba, &bb) && ba == 9 && bb == 20);
    CHECK(note_find_matching_bracket(&d, 22, &ba, &bb) && ba == 22 && bb == 79);
    CHECK(note_find_matching_bracket(&d, 36, &ba, &bb) && ba == 36 && bb == 50);
    CHECK(note_find_matching_bracket(&d, 41, &ba, &bb) && ba == 41 && bb == 46);
    CHECK(!note_find_matching_bracket(&d, 0, &ba, &bb));

    doc_set_text_mem(&d, STR("(unmatched [text)"));
    CHECK(!note_find_matching_bracket(&d, 11, &ba, &bb));

    doc_free(&d);
}

static void test_polish_reload_reopen_stats_and_assoc(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    const i32 fb_w = 960;
    const i32 fb_h = 540;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(fb_px != 0);
    note_app_init(app);

    /* Open file, modify externally on disk while clean -> auto-reload on focus-in */
    CHECK(os_fs_write_file_atomic("/work/watch.c", (const u8 *)"int a = 1;\nint b = 2;\n", 22));
    i32 ti = note_app_open_path_ex(app, "/work/watch.c", 0, 1);
    CHECK(ti >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->disk_mtime_sec > 0);
    doc_move_cursor(&t->doc, 11, 0);

    g_mock_unix_time += 5;
    CHECK(os_fs_write_file_atomic("/work/watch.c", (const u8 *)"int a = 1;\nint b = 99;\n", 23));
    note_app_check_external_changes(app, 10.0);
    CHECK(doc_equals(&t->doc, "int a = 1;\nint b = 99;\n"));
    CHECK(t->doc.cursor == 11);
    CHECK(str_find_nocase_from(str_from_cstr(app->status_msg), STR("Reloaded"), 0) >= 0);

    /* Dirty tab: external change warns without overwriting; explicit Ctrl+R reloads */
    CHECK(doc_insert_text(&t->doc, STR("// local\n"), 11.0, 0));
    CHECK(t->doc.dirty == 1);
    g_mock_unix_time += 5;
    CHECK(os_fs_write_file_atomic("/work/watch.c", (const u8 *)"int external = 7;\n", 18));
    note_app_check_external_changes(app, 12.0);
    CHECK(t->doc.dirty == 1 && t->disk_changed_warned == 1);
    CHECK(str_find_nocase_from(str_from_cstr(app->status_msg), STR("Ctrl+R"), 0) >= 0);
    CHECK(note_cmd_exec(app, CMD_RELOAD_FILE, 13.0));
    CHECK(doc_equals(&t->doc, "int external = 7;\n"));
    CHECK(t->doc.dirty == 0 && t->disk_changed_warned == 0);

    /* Reopen closed tab (Ctrl+Shift+T) restores path & cursor */
    doc_move_cursor(&t->doc, 14, 0);
    i32 s_tab = note_app_new_scratch_tab(app, 0);
    CHECK(s_tab >= 0);
    note_app_close_tab(app, app->active_tab, 1);
    CHECK(app->closed_tab_count == 1);
    CHECK(note_cmd_match_key(OS_KEY_T, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_REOPEN_CLOSED_TAB);
    CHECK(note_cmd_exec(app, CMD_REOPEN_CLOSED_TAB, 14.0));
    t = note_app_active_tab(app);
    CHECK(t != 0 && cstr_eq(t->path, "/work/watch.c") && t->doc.cursor == 14);

    /* Selection word/char count renders cleanly without crashes */
    t->doc.sel_anchor = 0;
    t->doc.cursor = 12;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 15.0);

    /* OS Open-With registration command */
    CHECK(g_mock_open_with_registered == 0);
    CHECK(note_cmd_exec(app, CMD_REGISTER_OPEN_WITH, 16.0));
    CHECK(g_mock_open_with_registered == 1);
    CHECK(note_app_register_open_with(app, 1));
    CHECK(g_mock_open_with_registered == 0);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void run_polish_tests(void) {
    test_polish_whole_word_and_brackets();
    test_polish_reload_reopen_stats_and_assoc();
}
