/* Wave 1A unit tests: Data Safety, Focus Traps, Fold Navigation, Per-Tab Overrides & Keybind Hygiene. */
#pragma once

i32 note_keybinds_cmd_name_dup_count(void);

enum {
    W30_FB_W   = 800,
    W30_FB_H   = 600,
    W30_ADDR_X = 200,
    W30_ADDR_Y = 30,
    W30_ADDR_W = 240,
    W30_ADDR_H = 24,
};

static void w30_send_key_frame(NoteApp *app, SwCanvas *canvas, OS_Key key, u32 mods, f64 now_sec) {
    OS_Input *inp = (OS_Input *)os_mem_calloc(1, sizeof(OS_Input));
    if (!inp) return;
    inp->win_w = canvas->w;
    inp->win_h = canvas->h;
    inp->focused = 1;
    inp->visible = 1;
    inp->key_count = 1;
    inp->keys[0].key = key;
    inp->keys[0].mods = mods;
    (void)note_app_update_and_render(app, inp, canvas, now_sec);
    os_mem_free(inp);
}

/* ---- 1. Dirty Ctrl+R Confirmation, Undoable Reload & Close-Other-Tabs Modal State ---- */

static void test_w30_dirty_reload_and_close_others(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    CHECK(os_fs_write_file_atomic("/w30/notes.txt", (const u8 *)"disk v1\n", 8));
    i32 ti = note_app_open_path_ex(app, "/w30/notes.txt", 0, 1);
    CHECK(ti >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->doc.dirty == 0);

    /* Clean tab: Ctrl+R reloads immediately without confirmation modal */
    CHECK(os_fs_write_file_atomic("/w30/notes.txt", (const u8 *)"disk v2\n", 8));
    CHECK(note_cmd_exec(app, CMD_RELOAD_FILE, 10.0));
    CHECK(app->popover == POP_NONE);
    CHECK(doc_equals(&t->doc, "disk v2\n"));
    CHECK(t->doc.dirty == 0);

    /* Dirty tab: Ctrl+R opens POP_CONFIRM_CLOSE with confirm_reload_mode instead of wiping edits */
    CHECK(doc_insert_text(&t->doc, STR("LOCAL "), 11.0, 0));
    CHECK(t->doc.dirty == 1);
    CHECK(os_fs_write_file_atomic("/w30/notes.txt", (const u8 *)"disk v3\n", 8));
    CHECK(note_cmd_exec(app, CMD_RELOAD_FILE, 12.0));
    CHECK(app->popover == POP_CONFIRM_CLOSE);
    CHECK(app->focus == FOCUS_EDITOR);
    CHECK(tab_h_to_idx0(app->confirm_close_tab) == app->active_tab);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->confirm_reload_mode == 1);
    CHECK(doc_equals(&t->doc, "LOCAL disk v2\n"));
    CHECK(t->doc.dirty == 1);

    /* Confirmed reload reloads cleanly AND remains Ctrl+Z undoable on small/medium text files */
    note_app_close_popover(app, 0);
    CHECK(note_app_reload_active_tab(app));
    CHECK(doc_equals(&t->doc, "disk v3\n"));
    CHECK(t->doc.dirty == 0);
    CHECK(note_tab_undo(t));
    CHECK(doc_equals(&t->doc, "LOCAL disk v2\n"));
    CHECK(t->doc.dirty == 1);

    /* CMD_CLOSE_OTHER_TABS sets confirm_close_others_mode & keep_uid on dirty sibling */
    CHECK(os_fs_write_file_atomic("/w30/keep.txt", (const u8 *)"keep\n", 5));
    i32 ki = note_app_open_path_ex(app, "/w30/keep.txt", 0, 0);
    CHECK(ki >= 0);
    u64 keep_uid = app->tabs[ki].tab_uid;
    CHECK(note_cmd_exec(app, CMD_CLOSE_OTHER_TABS, 15.0));
    CHECK(app->popover == POP_CONFIRM_CLOSE);
    v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->confirm_close_others_mode == 1);
    CHECK(v3 != 0 && v3->confirm_close_others_keep_uid == (i32)keep_uid);

    note_app_shutdown(app);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 2. Mode & Focus Traps (Ctrl+K in C file, Ctrl+L in Distraction-Free) ---- */

static void test_w30_mode_and_focus_traps(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    /* Ctrl+K blocked in C code file */
    CHECK(mock_vfs_put("/w30/main.c", (const u8 *)"int main(void) { return 0; }\n", 29));
    CHECK(note_app_open_path_ex(app, "/w30/main.c", 0, 1) >= 0);
    NoteTab *tc = note_app_active_tab(app);
    CHECK(tc != 0 && tc->lang == SYN_LANG_C);
    CHECK(note_cmd_exec(app, CMD_INSERT_LINK, 20.0));
    CHECK(app->popover == POP_NONE);
    CHECK(str_find_nocase_from(str_from_cstr(app->status_msg), STR("Markdown"), 0) >= 0);

    /* Ctrl+K allowed in Markdown file */
    CHECK(mock_vfs_put("/w30/readme.md", (const u8 *)"# Hello\n", 8));
    CHECK(note_app_open_path_ex(app, "/w30/readme.md", 0, 0) >= 0);
    CHECK(note_cmd_exec(app, CMD_INSERT_LINK, 21.0));
    CHECK(app->popover == POP_LINK);
    note_app_close_popover(app, 0);

    /* Ctrl+L blocked in Distraction-Free mode */
    app->focus = FOCUS_EDITOR;
    app->distraction_free = 1;
    CHECK(note_cmd_exec(app, CMD_FOCUS_ADDRESS, 22.0));
    CHECK(app->focus == FOCUS_EDITOR);
    CHECK(str_find_nocase_from(str_from_cstr(app->status_msg), STR("Distraction-Free"), 0) >= 0);

    /* Ctrl+L blocked when Address Bar is unrendered (addr_bar_rect.w <= 0) */
    app->distraction_free = 0;
    app->addr_bar_rect = rect_make(0, 0, 0, 0);
    CHECK(note_cmd_exec(app, CMD_FOCUS_ADDRESS, 22.5));
    CHECK(app->focus == FOCUS_EDITOR);
    CHECK(str_find_nocase_from(str_from_cstr(app->status_msg), STR("Address bar"), 0) >= 0);

    /* Ctrl+L works normally when Distraction-Free is off and Address Bar is rendered */
    app->addr_bar_rect = rect_make(W30_ADDR_X, W30_ADDR_Y, W30_ADDR_W, W30_ADDR_H);
    CHECK(note_cmd_exec(app, CMD_FOCUS_ADDRESS, 23.0));
    CHECK(app->focus == FOCUS_ADDRESS);

    note_app_shutdown(app);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 3. Fold-Aware Vertical Navigation (Down / Up Skips Collapsed Fold) ---- */

static void test_w30_fold_aware_nav(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(W30_FB_W * W30_FB_H), sizeof(u32));
    CHECK(app != 0 && fb_px != 0);
    if (!app || !fb_px) {
        os_mem_free(fb_px);
        os_mem_free(app);
        return;
    }
    note_app_init_opts(app, 0, 1);
    app->skip_bg_in_render = 1;

    static const char kCode[] =
        "int foo(void) {\n"
        "    int a = 1;\n"
        "    int b = 2;\n"
        "}\n"
        "int after = 3;\n";
    CHECK(mock_vfs_put("/w30/fold.c", (const u8 *)kCode, (isize)sizeof(kCode) - 1));
    CHECK(note_app_open_path_ex(app, "/w30/fold.c", 0, 1) >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->lang == SYN_LANG_C);

    /* Collapse fold at line 0..3 */
    doc_move_cursor(&t->doc, 0, 0);
    note_fold_toggle_cur(app, t);
    CHECK(note_fold_line_is_hidden(t, 1) == 1);
    CHECK(note_fold_line_is_hidden(t, 3) == 1);
    CHECK(note_fold_line_is_hidden(t, 4) == 0);

    SwCanvas canvas = {0};
    canvas_init(&canvas, fb_px, W30_FB_W, W30_FB_H);
    app->focus = FOCUS_EDITOR;

    /* Non-wrap mode: Down from line 0 jumps directly to line 4 without unfolding */
    app->word_wrap = 0;
    w30_send_key_frame(app, &canvas, OS_KEY_DOWN, 0, 30.0);
    CHECK(doc_line_from_offset(&t->doc, t->doc.cursor) == 4);
    CHECK(note_fold_line_is_hidden(t, 1) == 1);

    /* Non-wrap mode: Up from line 4 jumps directly back to line 0 without unfolding */
    w30_send_key_frame(app, &canvas, OS_KEY_UP, 0, 31.0);
    CHECK(doc_line_from_offset(&t->doc, t->doc.cursor) == 0);
    CHECK(note_fold_line_is_hidden(t, 1) == 1);

    /* Wrap mode: Down from line 0 jumps directly to line 4 without unfolding */
    app->word_wrap = 1;
    w30_send_key_frame(app, &canvas, OS_KEY_DOWN, 0, 32.0);
    CHECK(doc_line_from_offset(&t->doc, t->doc.cursor) == 4);
    CHECK(note_fold_line_is_hidden(t, 1) == 1);

    /* Wrap mode: Up from line 4 jumps directly back to line 0 without unfolding */
    w30_send_key_frame(app, &canvas, OS_KEY_UP, 0, 33.0);
    CHECK(doc_line_from_offset(&t->doc, t->doc.cursor) == 0);
    CHECK(note_fold_line_is_hidden(t, 1) == 1);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 4. Per-Tab Wrap Override & Scratch file_prefs Guard ---- */

static void test_w30_per_tab_wrap_and_scratch_prefs(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    app->word_wrap = 1;
    NoteTab *scratch_tab = note_app_active_tab(app);
    CHECK(scratch_tab != 0 && scratch_tab->is_scratch == 1);
    CHECK(app->file_pref_count == 0);

    /* Toggling word wrap on a scratch tab must NOT pollute app->word_wrap or file_prefs */
    CHECK(note_cmd_exec(app, CMD_TOGGLE_WORD_WRAP, 40.0));
    CHECK(app->word_wrap == 1);
    CHECK(note_tab_effective_word_wrap(app, scratch_tab) == 0);
    CHECK(app->file_pref_count == 0);
    CHECK(cstr_eq(app->status_msg, "Word Wrap: Off"));

    /* Open two real files: toggling wrap on A saves per-file pref without mutating global or B */
    CHECK(mock_vfs_put("/w30/a.txt", (const u8 *)"file A\n", 7));
    CHECK(mock_vfs_put("/w30/b.txt", (const u8 *)"file B\n", 7));
    i32 ia = note_app_open_path_ex(app, "/w30/a.txt", 0, 0);
    i32 ib = note_app_open_path_ex(app, "/w30/b.txt", 0, 0);
    CHECK(ia >= 0 && ib >= 0);

    CHECK(note_app_switch_tab(app, ia, 41.0));
    CHECK(note_tab_effective_word_wrap(app, &app->tabs[ia]) == 1);
    CHECK(note_cmd_exec(app, CMD_TOGGLE_WORD_WRAP, 42.0));
    CHECK(app->word_wrap == 1);
    CHECK(note_tab_effective_word_wrap(app, &app->tabs[ia]) == 0);
    CHECK(note_tab_effective_word_wrap(app, &app->tabs[ib]) == 1);
    CHECK(app->file_pref_count == 1);

    /* Switching away and back preserves global app->word_wrap == 1 and tab A's override == 0 */
    CHECK(note_app_switch_tab(app, ib, 43.0));
    CHECK(app->word_wrap == 1);
    CHECK(note_tab_effective_word_wrap(app, &app->tabs[ib]) == 1);
    CHECK(note_app_switch_tab(app, ia, 44.0));
    CHECK(app->word_wrap == 1);
    CHECK(note_tab_effective_word_wrap(app, &app->tabs[ia]) == 0);

    /* Toggle wrap back on for tab A */
    CHECK(note_cmd_exec(app, CMD_TOGGLE_WORD_WRAP, 45.0));
    CHECK(note_tab_effective_word_wrap(app, &app->tabs[ia]) == 1);
    CHECK(cstr_eq(app->status_msg, "Word Wrap: On"));

    note_app_shutdown(app);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 5. Keybind Registry Hygiene & Editor Override Respect ---- */

static void test_w30_keybind_hygiene(void) {
    /* Zero duplicate entries in kNoteCmdNames[] */
    CHECK(note_keybinds_cmd_name_dup_count() == 0);
    isize cmd_cnt = 0;
    const NoteCmdDef *tbl = note_commands_table(&cmd_cnt);
    CHECK(tbl != 0 && cmd_cnt > 0);
    for (isize i = 0; i < cmd_cnt; ++i) {
        const char *nm = note_cmd_id_name(tbl[i].id);
        CHECK(nm != 0 && nm[0] != 0);
        if (nm) CHECK(note_cmd_id_from_name(str_from_cstr(nm)) == tbl[i].id);
    }

    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(W30_FB_W * W30_FB_H), sizeof(u32));
    CHECK(app != 0 && fb_px != 0);
    if (!app || !fb_px) {
        os_mem_free(fb_px);
        os_mem_free(app);
        return;
    }
    note_app_init_opts(app, 0, 1);
    app->skip_bg_in_render = 1;
    app->focus = FOCUS_EDITOR;

    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->lang == SYN_LANG_PLAIN);
    t->lang_manual = 1;
    doc_set_text_mem(&t->doc, STR("hello plain\nsecond line\n"));
    doc_move_cursor(&t->doc, 0, 0);

    SwCanvas canvas = {0};
    canvas_init(&canvas, fb_px, W30_FB_W, W30_FB_H);

    /* Ctrl+/ comments plain text using the same prefix as Command Palette */
    w30_send_key_frame(app, &canvas, OS_KEY_SLASH, OS_MOD_CTRL, 50.0);
    CHECK(doc_equals(&t->doc, "# hello plain\nsecond line\n"));

    /* Unbinding CMD_TOGGLE_COMMENT stops hardcoded Ctrl+/ from firing */
    note_keybinds_set(app, CMD_TOGGLE_COMMENT, OS_KEY_NONE, 0, 1);
    w30_send_key_frame(app, &canvas, OS_KEY_SLASH, OS_MOD_CTRL, 51.0);
    CHECK(doc_equals(&t->doc, "# hello plain\nsecond line\n"));

    /* Rebinding CMD_TOGGLE_COMMENT to Ctrl+M fires on Ctrl+M and stays ignored on Ctrl+/ */
    note_keybinds_set(app, CMD_TOGGLE_COMMENT, OS_KEY_M, OS_MOD_CTRL, 0);
    w30_send_key_frame(app, &canvas, OS_KEY_SLASH, OS_MOD_CTRL, 51.5);
    CHECK(doc_equals(&t->doc, "# hello plain\nsecond line\n"));
    w30_send_key_frame(app, &canvas, OS_KEY_M, OS_MOD_CTRL, 51.8);
    CHECK(doc_equals(&t->doc, "hello plain\nsecond line\n"));

    /* Unbinding CMD_DELETE_LINE stops hardcoded Ctrl+Shift+K from firing */
    note_keybinds_set(app, CMD_DELETE_LINE, OS_KEY_NONE, 0, 1);
    w30_send_key_frame(app, &canvas, OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT, 52.0);
    CHECK(doc_equals(&t->doc, "hello plain\nsecond line\n"));

    /* Unbinding CMD_MOVE_LINE_DOWN stops hardcoded Alt+Down from firing */
    note_keybinds_set(app, CMD_MOVE_LINE_DOWN, OS_KEY_NONE, 0, 1);
    w30_send_key_frame(app, &canvas, OS_KEY_DOWN, OS_MOD_ALT, 53.0);
    CHECK(doc_equals(&t->doc, "hello plain\nsecond line\n"));

    /* Unbinding CMD_SELECT_LINE stops hardcoded Ctrl+Shift+L from firing */
    note_keybinds_set(app, CMD_SELECT_LINE, OS_KEY_NONE, 0, 1);
    doc_clear_sel(&t->doc);
    w30_send_key_frame(app, &canvas, OS_KEY_L, OS_MOD_CTRL | OS_MOD_SHIFT, 54.0);
    CHECK(t->doc.has_sel == 0);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void run_w30_safety_tests(void) {
    test_w30_dirty_reload_and_close_others();
    test_w30_mode_and_focus_traps();
    test_w30_fold_aware_nav();
    test_w30_per_tab_wrap_and_scratch_prefs();
    test_w30_keybind_hygiene();
}
