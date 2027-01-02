#pragma once

/*
 * app/test_w36_ipc_ram.h — Unit Tests for Lane 3:
 *   - Peak RSS / MEM_TRIM core_bytes retention
 *   - IPC SAVE / SAVE_AS disk stat sync (no spurious reload, overlays preserved)
 *   - Diff hunk index anchoring on DIFF_APPLY + persistent Diff status summary
 *   - GET_WIDGET_TREE complete focus/popover enum names + pinned/v3 rects
 *   - GET_STATE extended fields (view, word_mode, outline, reveal_codes, cursors)
 *
 * Included by app/test_core.c. Pure C11, zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    W36R_OUT_CAP      = 65536,
    W36R_PEAK_MAX_MB  = 1024,
    W36R_RECT_X       = 12,
    W36R_RECT_Y       = 24,
    W36R_RECT_W       = 80,
    W36R_RECT_H       = 28,
    W36R_DIFF_T1      = 10,
    W36R_DIFF_T2      = 20,
    W36R_DIFF_T3      = 30,
};

static b32 w36_run_agent(NoteApp *app, const char *cmds, char *buf, isize cap, f64 now_sec) {
    StrBuf sb = sb_from_buf(buf, cap);
    b32 quit = 0;
    return note_agent_exec_batch(app, str_from_cstr(cmds), &sb, &quit, now_sec);
}

static void test_w36_mem_peak_and_diff_trim(void) {
    OS_MemInfo mi = {0};
    CHECK(os_mem_info(&mi));
    CHECK(mi.rss_bytes > 0);
    CHECK(mi.peak_rss_bytes >= mi.rss_bytes);
    CHECK(mi.peak_rss_bytes < (u64)MB(W36R_PEAK_MAX_MB));

    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W36R_OUT_CAP);
    CHECK(app != 0 && out != 0);
    note_app_init_opts(app, 0, 1);

    const char *pa = "/mock/w36_a.ini";
    const char *pb = "/mock/w36_b.ini";
    const char *a_txt = "[cfg]\nalpha=1\nbeta=2\ngamma=3\n";
    const char *b_txt = "[cfg]\nalpha=1\nbeta=20\ngamma=3\ndelta=4\n";
    CHECK(mock_vfs_put(pa, (const u8 *)a_txt, cstr_len(a_txt)));
    CHECK(mock_vfs_put(pb, (const u8 *)b_txt, cstr_len(b_txt)));

    CHECK(w36_run_agent(app, "OPEN /mock/w36_a.ini; OPEN_NEW /mock/w36_b.ini; END", out, W36R_OUT_CAP, 1.0));
    NoteMemSnapshot s_before = {0};
    note_mem_snapshot(app, &s_before);
    CHECK(s_before.os_peak_rss_bytes >= s_before.os_rss_bytes);

    CHECK(w36_run_agent(app, "DIFF_TABS 0 1; END", out, W36R_OUT_CAP, 2.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK DIFF_TABS")));
    (void)arena_push_raw(&app->frame, u8, KB(128));
    CHECK(w36_run_agent(app, "DIFF_CLOSE; MEM_TRIM; END", out, W36R_OUT_CAP, 3.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK MEM_TRIM")));

    NoteMemSnapshot s_after = {0};
    note_mem_snapshot(app, &s_after);
    CHECK(arena_used(&app->frame) == 0);
    CHECK(s_after.views_bytes == 0);
    CHECK(s_after.core_bytes <= s_before.core_bytes + (u64)KB(8));

    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_ipc_save_preserves_stat_and_overlays(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W36R_OUT_CAP);
    CHECK(app != 0 && out != 0);
    note_app_init_opts(app, 0, 1);

    const char *p = "/mock/w36_main.c";
    const char *src0 = "int main(void) { return 0; }\n";
    CHECK(mock_vfs_put(p, (const u8 *)src0, cstr_len(src0)));

    CHECK(w36_run_agent(app, "OPEN /mock/w36_main.c; END", out, W36R_OUT_CAP, 1.0));
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    note_app_check_external_changes(app, 2.0);
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    CHECK(ext != 0 && ext->disk_stat_init == 1);

    /* Edit via IPC, attach diagnostic overlay, and SAVE via IPC */
    CHECK(w36_run_agent(app,
                        "PUT_TEXT \"int main(void) {\\n    int x = missing_sym;\\n    return x;\\n}\\n\";"
                        "SAVE;"
                        "OVERLAY_ADD 2 12 23 err \"undeclared identifier\" author=\"task\";"
                        "END",
                        out, W36R_OUT_CAP, 3.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK SAVE")));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK OVERLAY_ADD")));
    CHECK(app->overlay_count == 1);

    /* Verify disk stat in NoteTabV3Ext matches the saved file on disk */
    OS_FileInfo fi = {0};
    CHECK(os_fs_stat_ex(p, &fi));
    CHECK(tab->disk_mtime_sec == fi.mtime_sec);
    CHECK(ext->disk_size == fi.size);
    CHECK(ext->disk_mtime_nsec == fi.mtime_nsec);
    CHECK(ext->disk_file_id == fi.file_id);

    /* External change poll must NOT falsely reload or wipe overlays */
    note_app_set_status(app, "Task exit 1 (1 diagnostic)");
    note_app_check_external_changes(app, 4.0);
    CHECK(app->overlay_count == 1);
    CHECK(!str_contains_nocase(str_from_cstr(app->status_msg), STR("Reloaded")));

    CHECK(w36_run_agent(app, "GET_OVERLAYS; END", out, W36R_OUT_CAP, 5.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK GET_OVERLAYS count=1")));

    /* Also verify SAVE_AS refreshes disk stat cleanly */
    CHECK(w36_run_agent(app, "SAVE_AS /mock/w36_main_copy.c; END", out, W36R_OUT_CAP, 6.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK SAVE_AS")));
    OS_FileInfo fi2 = {0};
    CHECK(os_fs_stat_ex("/mock/w36_main_copy.c", &fi2));
    CHECK(ext->disk_size == fi2.size && ext->disk_file_id == fi2.file_id);
    note_app_set_status(app, "Clean copy");
    note_app_check_external_changes(app, 7.0);
    CHECK(!str_contains_nocase(str_from_cstr(app->status_msg), STR("Reloaded")));

    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_diff_hunk_anchor_and_status(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W36R_OUT_CAP);
    CHECK(app != 0 && out != 0);
    note_app_init_opts(app, 0, 1);

    const char *la = "L1\nL2\nL3\nL4\nL5\nL6\nL7\nL8\nL9\n";
    const char *rb = "L1_mod\nL2\nL3\nL4\nL5_mod\nL6\nL7\nL8\nL9_mod\n";
    CHECK(mock_vfs_put("/mock/d_left.txt", (const u8 *)la, cstr_len(la)));
    CHECK(mock_vfs_put("/mock/d_right.txt", (const u8 *)rb, cstr_len(rb)));

    CHECK(w36_run_agent(app, "OPEN /mock/d_left.txt; OPEN_NEW /mock/d_right.txt; DIFF_TABS 0 1; END",
                        out, W36R_OUT_CAP, (f64)W36R_DIFF_T1));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK DIFF_TABS hunks=3")));
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("Diff: +3 -3 (3 hunks)")));
    CHECK(app->status_until_sec == 0.0);

    /* Step to hunk 2 (third hunk), verify DIFF_NEXT/PREV/SET keep persistent Diff status */
    CHECK(w36_run_agent(app, "DIFF_NEXT; DIFF_NEXT; DIFF_PREV; DIFF_NEXT; DIFF_SET unified=1; END",
                        out, W36R_OUT_CAP, (f64)W36R_DIFF_T2));
    const NoteDiffView *dv = note_diff_get(app);
    CHECK(dv != 0 && diff_hunk_h_to_idx0(dv->cur_hunk) == 2);
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("Diff: +3 -3 (3 hunks)")));
    CHECK(app->status_until_sec == 0.0);

    /* Apply hunk 0 (before cur_hunk == 2): cur_hunk must shift down to 1 (same logical hunk!) */
    CHECK(w36_run_agent(app, "DIFF_APPLY 0 ltr; GET_DIFF_VIEW; END",
                        out, W36R_OUT_CAP, (f64)W36R_DIFF_T3));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK DIFF_APPLY hunk=0 dir=ltr hunks=2")));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("cur_hunk=1")));
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("Diff: +2 -2 (2 hunks)")));
    CHECK(app->status_until_sec == 0.0);

    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w36_widget_tree_and_get_state_observability(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W36R_OUT_CAP);
    CHECK(app != 0 && out != 0);
    note_app_init_opts(app, 0, 1);

    /* 1. Every NoteFocusKind (0..FOCUS_CONSOLE) and NotePopoverKind (0..POP_ENCODING) must be named */
    for (NoteFocusKind fk = FOCUS_EDITOR; fk <= FOCUS_CONSOLE; ++fk) {
        app->focus = fk;
        app->popover = POP_NONE;
        CHECK(w36_run_agent(app, "GET_WIDGET_TREE; END", out, W36R_OUT_CAP, 1.0));
        CHECK(!str_contains_nocase(str_from_cstr(out), STR("focus=unknown")));
    }
    app->focus = FOCUS_EDITOR;
    for (NotePopoverKind pk = POP_NONE; pk <= POP_ENCODING; ++pk) {
        app->popover = pk;
        CHECK(w36_run_agent(app, "GET_WIDGET_TREE; END", out, W36R_OUT_CAP, 1.0));
        CHECK(!str_contains_nocase(str_from_cstr(out), STR("popover=unknown")));
    }
    app->popover = POP_NONE;

    /* 2. Verify pinned, tab_list_open, and non-empty v3 rects in GET_WIDGET_TREE */
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    NoteTabV3Ext *tv3 = note_tab_v3_ensure(tab);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(tv3 != 0 && v3 != 0);
    tv3->pinned = 1;
    v3->tab_list_open = 1;
    Rect r = rect_make(W36R_RECT_X, W36R_RECT_Y, W36R_RECT_W, W36R_RECT_H);
    v3->tab_scroll_l_rect = r;
    v3->tab_scroll_r_rect = r;
    v3->tab_list_btn_rect = r;
    v3->encoding_btn_rect = r;
    v3->preview_btn_rect = r;
    v3->console_rect = r;
    v3->outline_rect = r;

    CHECK(w36_run_agent(app, "GET_WIDGET_TREE; END", out, W36R_OUT_CAP, 2.0));
    Str tree = str_from_cstr(out);
    CHECK(str_contains_nocase(tree, STR("pinned=1")));
    CHECK(str_contains_nocase(tree, STR("tab_list_open=1")));
    CHECK(str_contains_nocase(tree, STR("tab_scroll_l rect=(12,24,80,28)")));
    CHECK(str_contains_nocase(tree, STR("tab_scroll_r rect=(12,24,80,28)")));
    CHECK(str_contains_nocase(tree, STR("tab_list_btn rect=(12,24,80,28)")));
    CHECK(str_contains_nocase(tree, STR("encoding_btn rect=(12,24,80,28)")));
    CHECK(str_contains_nocase(tree, STR("preview_btn rect=(12,24,80,28)")));
    CHECK(str_contains_nocase(tree, STR("console rect=(12,24,80,28)")));
    CHECK(str_contains_nocase(tree, STR("outline rect=(12,24,80,28)")));

    /* 3. Verify GET_STATE emits view=, word_mode=, outline=, reveal_codes=, cursors= */
    tab->word_mode = 1;
    app->show_outline = 1;
    app->show_reveal_codes = 1;
    (void)doc_insert_text(&tab->doc, STR("alpha\nbeta\ngamma\n"), 2.0, 0);
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_vertical(app, tab, 1));
    CHECK(w36_run_agent(app, "GET_STATE; END", out, W36R_OUT_CAP, 3.0));
    Str st = str_from_cstr(out);
    CHECK(str_contains_nocase(st, STR("view=word")));
    CHECK(str_contains_nocase(st, STR("word_mode=1")));
    CHECK(str_contains_nocase(st, STR("outline=1")));
    CHECK(str_contains_nocase(st, STR("reveal_codes=1")));
    CHECK(str_contains_nocase(st, STR("cursors=2")));

    /* 4. Verify --agent usage text documents END batch framing */
    Str usage = note_agent_usage_text();
    CHECK(str_contains_nocase(usage, STR("send END on its own line to flush a batch")));

    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w36_ipc_ram_tests(void) {
    test_w36_mem_peak_and_diff_trim();
    test_w36_ipc_save_preserves_stat_and_overlays();
    test_w36_diff_hunk_anchor_and_status();
    test_w36_widget_tree_and_get_state_observability();
}
