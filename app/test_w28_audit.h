#pragma once

/*
 * app/test_w28_audit.h — Toolbar/Hotkey Audit, All-Command Smoke Suite, History Dropdown & File Edge Cases.
 * Included by app/test_core.c. Pure C11, zero libc.
 */

static void test_w28_keybind_and_command_invariants(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    /* 1. Every command 1..CMD_COUNT-1 has a unique INI slug and zero default hotkey conflicts. */
    for (i32 id = 1; id < CMD_COUNT; ++id) {
        const char *slug = note_cmd_id_name((u32)id);
        CHECK(slug && slug[0] != 0);
        u32 back = note_cmd_id_from_name(str_from_cstr(slug));
        CHECK(back == (u32)id);
        CHECK(note_keybinds_conflict_count(app, (u32)id, 0) == 0);
    }

    /* 2. Verify newly fixed advertised bindings: Ctrl+, (Settings) and Ctrl+\ (Clear Formatting) */
    char sbuf[64];
    Str set_sc = note_cmd_shortcut_label(app, CMD_OPEN_SETTINGS, sbuf, (isize)sizeof(sbuf));
    CHECK(str_eq(set_sc, STR("Ctrl+,")));
    Str clr_sc = note_cmd_shortcut_label(app, CMD_CLEAR_FORMATTING, sbuf, (isize)sizeof(sbuf));
    CHECK(str_eq(clr_sc, STR("Ctrl+\\")));

    /* 3. Verify key name round-trips for F10, F12, comma, period, backslash */
    OS_Key k = OS_KEY_NONE;
    u32 mods = 0;
    b32 unb = 0;
    CHECK(note_keybinds_parse(STR("Ctrl+,"), &k, &mods, &unb) && !unb && k == OS_KEY_COMMA && mods == OS_MOD_CTRL);
    CHECK(note_keybinds_parse(STR("Ctrl+\\"), &k, &mods, &unb) && !unb && k == OS_KEY_BACKSLASH && mods == OS_MOD_CTRL);
    CHECK(note_keybinds_parse(STR("F10"), &k, &mods, &unb) && !unb && k == OS_KEY_F10 && mods == 0u);
    CHECK(note_keybinds_parse(STR("F12"), &k, &mods, &unb) && !unb && k == OS_KEY_F12 && mods == 0u);
    CHECK(note_keybinds_parse(STR("Ctrl+."), &k, &mods, &unb) && !unb && k == OS_KEY_PERIOD && mods == OS_MOD_CTRL);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w28_all_commands_nominal(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    /* Prepare a realistic Markdown/prose document so every command executes against valid content */
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    tab->lang = SYN_LANG_MARKDOWN;
    doc_set_text_mem(&tab->doc, STR("# Title\nHello **world** line 2\n- [ ] task item\nfoo bar\n"));
    doc_move_cursor(&tab->doc, 8, 0);
    doc_move_cursor(&tab->doc, 13, 1);

    /* Execute EVERY SINGLE command 0..CMD_COUNT-1 at least nominally (skipping modal OS file/print dialogs) */
    for (i32 id = 0; id < CMD_COUNT; ++id) {
        if (id == CMD_CLOSE_TAB || id == CMD_OPEN_FILE ||
            id == CMD_SAVE_AS || id == CMD_EXPORT_PDF || id == CMD_EXPORT_RTF ||
            id == CMD_EXPORT_HTML || id == CMD_EXPORT_DOCX || id == CMD_EXPORT_ODT ||
            id == CMD_PRINT) {
            continue;
        }
        (void)note_cmd_exec(app, (NoteCmdId)id, 10.0 + (f64)id * 0.01);
        note_app_close_popover(app, 0);
        if (app->tab_count <= 0) (void)note_app_new_scratch_tab(app, 1);
    }

    /* Verify Ctrl+, matches CMD_OPEN_SETTINGS and opens Settings popover */
    note_app_close_popover(app, 0);
    NoteCmdId matched = note_cmd_match_key_app(app, OS_KEY_COMMA, OS_MOD_CTRL, FOCUS_EDITOR);
    CHECK(matched == CMD_OPEN_SETTINGS);
    CHECK(note_cmd_exec(app, matched, 50.0));
    CHECK(app->popover == POP_SETTINGS);
    note_app_close_popover(app, 0);

    /* Verify Ctrl+\ matches CMD_CLEAR_FORMATTING */
    CHECK(note_cmd_match_key_app(app, OS_KEY_BACKSLASH, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_CLEAR_FORMATTING);

    /* Verify Ctrl+B does NOT insert Markdown into a C source code file */
    NoteTab *ctab = note_app_active_tab(app);
    ctab->lang = SYN_LANG_C;
    ctab->word_mode = 0;
    doc_set_text_mem(&ctab->doc, STR("int main(void) { return 0; }\n"));
    doc_move_cursor(&ctab->doc, 4, 0);
    doc_move_cursor(&ctab->doc, 8, 1);
    u64 gen_before = ctab->doc.edit_gen;
    CHECK(note_cmd_exec(app, CMD_WORD_BOLD, 51.0));
    CHECK(ctab->doc.edit_gen == gen_before);
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("markdown")));

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w28_history_dropdown_and_search(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    /* Seed 12 file history entries on the active tab (> NHP_SEARCH_THRESHOLD = 8) */
    for (i32 i = 0; i < 12; ++i) {
        char path[PATH_CAP];
        char body[64];
        cstr_fmt(path, (isize)sizeof(path), "/mock/hist_%02d.txt", i);
        cstr_fmt(body, (isize)sizeof(body), "File %02d line 1\nSecond line\n", i);
        CHECK(mock_vfs_put(path, (const u8 *)body, cstr_len(body)));
        CHECK(note_app_open_path_ex(app, path, 0, 1) >= 0);
    }

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    i32 cur = IDX_NONE;
    i32 cnt = note_tab_hist_count(tab, &cur);
    CHECK(cnt >= 12);
    CHECK(cur == cnt - 1);

    /* Open Back History dropdown directly and jump straight to entry #2 (multi-step jump) */
    note_nav_hist_pop_open(app, -1, 0);
    CHECK(app->popover == POP_NAV_HIST);

    NoteTabHistItem item = {0};
    CHECK(note_tab_hist_get(tab, 2, &item));
    CHECK(str_contains_nocase(str_from_cstr(item.uri), STR("hist_02.txt")));

    note_app_close_popover(app, 0);
    CHECK(note_tab_hist_go_idx(app, tab, 2));
    tab = note_app_active_tab(app);
    CHECK(str_contains_nocase(str_from_cstr(tab->path), STR("hist_02.txt")));

    /* Now Forward History should be available */
    CHECK(note_tab_hist_can_forward(tab));
    note_nav_hist_pop_open(app, 1, 1);
    CHECK(app->popover == POP_NAV_HIST);
    note_app_close_popover(app, 0);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w28_external_file_edge_cases(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    /* 1. Open file and establish baseline stat (including file_id, size, mtime_nsec) */
    const char *p1 = "/mock/dir/notes.txt";
    const char *p2 = "/mock/dir/notes_renamed.txt";
    CHECK(mock_vfs_put(p1, (const u8 *)"alpha\n", 6));
    i32 ti = note_app_open_path(app, p1, 0);
    CHECK(ti >= 0);
    NoteTab *tab = &app->tabs[ti];
    note_app_check_external_changes(app, 1.0);
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    CHECK(ext && ext->disk_stat_init && ext->disk_file_id != 0);

    /* 2. Same-second edit (mtime_sec unchanged, mtime_nsec/size changed) -> auto-reloads clean tab */
    MockVfsFile *mf = mock_vfs_find(p1);
    CHECK(mf != 0);
    u64 orig_id = mf->file_id;
    CHECK(mock_vfs_put_ex(p1, (const u8 *)"alpha\nbeta\n", 11, mf->mtime_sec, 0));
    mf = mock_vfs_find(p1);
    mf->mtime_nsec = 500000;
    mf->file_id = orig_id;
    note_app_check_external_changes(app, 3.0);
    CHECK(tab->doc.total_bytes == 11);

    /* 3. Read-only transition on disk -> flagged cleanly with status message */
    mf->is_readonly = 1;
    note_app_check_external_changes(app, 5.0);
    CHECK(ext->disk_readonly == 1);
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("read-only")));
    mf->is_readonly = 0;
    note_app_check_external_changes(app, 7.0);
    CHECK(ext->disk_readonly == 0);

    /* 4. External rename (same file_id moved to p2, p1 removed) -> detected as rename, NOT deleted! */
    CHECK(mock_vfs_put_ex(p2, (const u8 *)"alpha\nbeta\n", 11, mf->mtime_sec, 0));
    MockVfsFile *mf2 = mock_vfs_find(p2);
    CHECK(mf2 != 0);
    mf2->file_id = orig_id;
    CHECK(os_fs_remove(p1));
    note_app_check_external_changes(app, 9.0);
    CHECK(ext->disk_renamed == 1);
    CHECK(ext->disk_deleted == 0);
    CHECK(cstr_eq(ext->disk_renamed_path, p2));

    /* 5. Follow renamed path seamlessly updates tab path & clears banner */
    CHECK(note_tab_follow_rename(app, tab));
    CHECK(cstr_eq(tab->path, p2));
    CHECK(ext->disk_renamed == 0);

    /* 6. Rich OS error string coverage */
    CHECK(str_contains_nocase(str_from_cstr(os_fs_err_str(OS_FS_DISK_FULL)), STR("full")));
    CHECK(str_contains_nocase(str_from_cstr(os_fs_err_str(OS_FS_READONLY)), STR("read-only")));
    CHECK(str_contains_nocase(str_from_cstr(os_fs_err_str(OS_FS_ACCESS_DENIED)), STR("permission")));
    CHECK(str_contains_nocase(str_from_cstr(os_fs_err_str(OS_FS_IS_DIR)), STR("directory")));

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w28_ram_profiler_and_ipc(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    NoteMemSnapshot s0 = {0};
    note_mem_snapshot(app, &s0);
    CHECK(s0.core_bytes >= (u64)sizeof(NoteApp));
    CHECK(s0.os_rss_bytes > 0);
    CHECK(s0.os_peak_rss_bytes > 0);
    CHECK(s0.tab_count == 1);

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    for (i32 i = 0; i < 40; ++i) {
        note_undo_break_coalesce(&tab->doc);
        (void)doc_insert_text(&tab->doc, STR("ram_test_line\n"), 1.0 + (f64)i, 0);
    }
    NoteMemSnapshot s1 = {0};
    note_mem_snapshot(app, &s1);
    CHECK(s1.undo_bytes > s0.undo_bytes);
    CHECK(s1.doc_edit_bytes > s0.doc_edit_bytes);
    CHECK(s1.total_doc_bytes >= 40 * 14);

    char kv_buf[2048];
    StrBuf sb = sb_from_buf(kv_buf, (isize)sizeof(kv_buf));
    note_mem_format_kv(&s1, &sb);
    Str kv = str_make(sb.buf, sb.len);
    CHECK(str_contains_nocase(kv, STR("rss_bytes=")));
    CHECK(str_contains_nocase(kv, STR("peak_rss_bytes=")));
    CHECK(str_contains_nocase(kv, STR("undo_bytes=")));
    CHECK(str_contains_nocase(kv, STR("accounted_bytes=")));

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w28_audit_tests(void) {
    test_w28_keybind_and_command_invariants();
    test_w28_all_commands_nominal();
    test_w28_history_dropdown_and_search();
    test_w28_external_file_edge_cases();
    test_w28_ram_profiler_and_ipc();
}
