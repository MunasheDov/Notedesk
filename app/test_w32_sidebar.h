#pragma once

/*
 * app/test_w32_sidebar.h — Wave 3A Folder Sidebar CRUD, Filter, Keyboard Nav
 * & Workspace-Root Reveal Unit Tests (Pure C11).
 *
 * Covers:
 *  1. Noise-dir & dotfile filtering (.git / node_modules / build / dist hidden by default)
 *  2. Quick filter case-insensitive substring matching & visible row rebuilding
 *  3. sync_root preserving workspace root for nested files & auto-expanding path + reveal_active
 *  4. New File, New Folder, Rename (os_fs_rename + open-tab path sync) & Delete (os_fs_remove)
 */

extern b32         note_dir_browser_reveal_active(NoteApp *app);
extern b32         note_dir_browser_is_noise_name(const char *name, b32 is_dir);
extern void        note_dir_browser_set_show_hidden(NoteApp *app, b32 show_hidden);
extern void        note_dir_browser_set_filter(NoteApp *app, Str query);
extern i32         note_dir_browser_vis_count(NoteApp *app);
extern b32         note_dir_browser_vis_name(NoteApp *app, i32 row, char *out, isize out_cap);
extern const char *note_dir_browser_root_dir(const NoteApp *app);
extern i32         note_dir_browser_selected_row(const NoteApp *app);
extern b32         note_dir_browser_op_create_file(NoteApp *app, const char *parent_dir, const char *name);
extern b32         note_dir_browser_op_create_folder(NoteApp *app, const char *parent_dir, const char *name);
extern b32         note_dir_browser_op_rename(NoteApp *app, const char *old_path, const char *new_name);
extern b32         note_dir_browser_op_delete(NoteApp *app, const char *target_path);

static NoteApp *w32_sb_make_app(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return 0;
    app->no_config = 1;
    note_app_init(app);
    app->skip_bg_in_render = 1;
    return app;
}

static void w32_sb_destroy_app(NoteApp *app) {
    if (!app) return;
    note_app_shutdown(app);
    os_mem_free(app);
}

static b32 w32_sb_vis_contains(NoteApp *app, const char *want) {
    i32 n = note_dir_browser_vis_count(app);
    char nbuf[OS_DIR_NAME_CAP];
    for (i32 i = 0; i < n; ++i) {
        if (note_dir_browser_vis_name(app, i, nbuf, (isize)sizeof(nbuf)) && cstr_eq(nbuf, want)) {
            return 1;
        }
    }
    return 0;
}

static void w32_test_noise_filter(void) {
    /* Noise directory and dotfile predicate checks */
    CHECK(note_dir_browser_is_noise_name(".git", 1) == 1);
    CHECK(note_dir_browser_is_noise_name("node_modules", 1) == 1);
    CHECK(note_dir_browser_is_noise_name("build", 1) == 1);
    CHECK(note_dir_browser_is_noise_name("dist", 1) == 1);
    CHECK(note_dir_browser_is_noise_name("__pycache__", 1) == 1);
    CHECK(note_dir_browser_is_noise_name(".env", 0) == 1);
    CHECK(note_dir_browser_is_noise_name(".gitignore", 0) == 1);
    CHECK(note_dir_browser_is_noise_name("src", 1) == 0);
    CHECK(note_dir_browser_is_noise_name("main.c", 0) == 0);
    CHECK(note_dir_browser_is_noise_name("build", 0) == 0);

    /* Default tree load hides dotfiles; toggling show_hidden reveals them */
    mock_vfs_reset();
    CHECK(mock_vfs_put("/ws/alpha.c", (const u8 *)"int a;\n", 7));
    CHECK(mock_vfs_put("/ws/.env", (const u8 *)"K=1\n", 4));
    CHECK(mock_vfs_put("/ws/.gitignore", (const u8 *)"build/\n", 7));

    NoteApp *app = w32_sb_make_app();
    CHECK(app != 0);
    if (!app) return;

    CHECK(note_app_open_path_ex(app, "/ws/alpha.c", 0, 1) >= 0);
    note_dir_browser_sync_root(app);
    CHECK(cstr_eq(note_dir_browser_root_dir(app), "/ws"));
    CHECK(w32_sb_vis_contains(app, "alpha.c") == 1);
    CHECK(w32_sb_vis_contains(app, ".env") == 0);
    CHECK(w32_sb_vis_contains(app, ".gitignore") == 0);

    note_dir_browser_set_show_hidden(app, 1);
    CHECK(w32_sb_vis_contains(app, "alpha.c") == 1);
    CHECK(w32_sb_vis_contains(app, ".env") == 1);
    CHECK(w32_sb_vis_contains(app, ".gitignore") == 1);

    note_dir_browser_set_show_hidden(app, 0);
    CHECK(w32_sb_vis_contains(app, ".env") == 0);
    CHECK(w32_sb_vis_contains(app, "alpha.c") == 1);

    w32_sb_destroy_app(app);
}

static void w32_test_quick_filter(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/qf/EditorView.c", (const u8 *)"/* e */\n", 8));
    CHECK(mock_vfs_put("/qf/sheet_eval.h", (const u8 *)"/* s */\n", 8));
    CHECK(mock_vfs_put("/qf/README.md", (const u8 *)"# doc\n", 6));

    NoteApp *app = w32_sb_make_app();
    CHECK(app != 0);
    if (!app) return;

    CHECK(note_app_open_path_ex(app, "/qf/README.md", 0, 1) >= 0);
    note_dir_browser_sync_root(app);
    CHECK(note_dir_browser_vis_count(app) == 3);

    /* Case-insensitive substring match */
    note_dir_browser_set_filter(app, STR("VIEW"));
    CHECK(note_dir_browser_vis_count(app) == 1);
    CHECK(w32_sb_vis_contains(app, "EditorView.c") == 1);

    note_dir_browser_set_filter(app, STR(".h"));
    CHECK(note_dir_browser_vis_count(app) == 1);
    CHECK(w32_sb_vis_contains(app, "sheet_eval.h") == 1);

    note_dir_browser_set_filter(app, STR("no_such_match_xyz"));
    CHECK(note_dir_browser_vis_count(app) == 0);

    /* Clearing filter restores all rows */
    note_dir_browser_set_filter(app, STR_EMPTY);
    CHECK(note_dir_browser_vis_count(app) == 3);

    w32_sb_destroy_app(app);
}

static void w32_test_sync_root_and_reveal(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/proj/README.md", (const u8 *)"# root\n", 7));
    CHECK(mock_vfs_put("/proj/src/sub/deep.c", (const u8 *)"int deep(void) { return 1; }\n", 29));
    CHECK(mock_vfs_put("/other/outside.txt", (const u8 *)"outside\n", 8));

    NoteApp *app = w32_sb_make_app();
    CHECK(app != 0);
    if (!app) return;

    /* Establish workspace root at /proj */
    CHECK(note_app_open_path_ex(app, "/proj/README.md", 0, 1) >= 0);
    note_dir_browser_sync_root(app);
    CHECK(cstr_eq(note_dir_browser_root_dir(app), "/proj"));

    /* Open a nested descendant file: sync_root MUST preserve /proj and auto-expand src/sub */
    CHECK(note_app_open_path_ex(app, "/proj/src/sub/deep.c", 0, 0) >= 0);
    note_dir_browser_sync_root(app);
    CHECK(cstr_eq(note_dir_browser_root_dir(app), "/proj"));
    CHECK(w32_sb_vis_contains(app, "src") == 1);
    CHECK(w32_sb_vis_contains(app, "sub") == 1);
    CHECK(w32_sb_vis_contains(app, "deep.c") == 1);

    i32 sel = note_dir_browser_selected_row(app);
    char sel_name[OS_DIR_NAME_CAP];
    CHECK(sel >= 0);
    CHECK(note_dir_browser_vis_name(app, sel, sel_name, (isize)sizeof(sel_name)) == 1);
    CHECK(cstr_eq(sel_name, "deep.c"));

    /* Reveal active clears non-matching filter and re-selects deep.c */
    note_dir_browser_set_filter(app, STR("README"));
    CHECK(w32_sb_vis_contains(app, "deep.c") == 0);
    CHECK(note_dir_browser_reveal_active(app) == 1);
    CHECK(cstr_eq(note_dir_browser_root_dir(app), "/proj"));
    CHECK(w32_sb_vis_contains(app, "deep.c") == 1);
    sel = note_dir_browser_selected_row(app);
    CHECK(note_dir_browser_vis_name(app, sel, sel_name, (isize)sizeof(sel_name)) == 1);
    CHECK(cstr_eq(sel_name, "deep.c"));

    /* Opening a file outside /proj updates root to /other */
    CHECK(note_app_open_path_ex(app, "/other/outside.txt", 0, 0) >= 0);
    note_dir_browser_sync_root(app);
    CHECK(cstr_eq(note_dir_browser_root_dir(app), "/other"));
    CHECK(w32_sb_vis_contains(app, "outside.txt") == 1);

    w32_sb_destroy_app(app);
}

static void w32_test_crud_helpers(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/crud/init.txt", (const u8 *)"hi\n", 3));

    NoteApp *app = w32_sb_make_app();
    CHECK(app != 0);
    if (!app) return;

    CHECK(note_app_open_path_ex(app, "/crud/init.txt", 0, 1) >= 0);
    note_dir_browser_sync_root(app);
    CHECK(cstr_eq(note_dir_browser_root_dir(app), "/crud"));

    /* Invalid names rejected */
    CHECK(note_dir_browser_op_create_file(app, "/crud", "") == 0);
    CHECK(note_dir_browser_op_create_file(app, "/crud", "..") == 0);
    CHECK(note_dir_browser_op_create_file(app, "/crud", "bad/name.txt") == 0);

    /* Create new file: writes via os_fs_write_file_atomic, refreshes tree, opens in tab */
    CHECK(note_dir_browser_op_create_file(app, "/crud", "notes.md") == 1);
    CHECK(mock_vfs_exists("/crud/notes.md") == 1);
    CHECK(w32_sb_vis_contains(app, "notes.md") == 1);
    const NoteTab *act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/crud/notes.md"));

    /* Duplicate create fails safely without clobbering */
    CHECK(note_dir_browser_op_create_file(app, "/crud", "notes.md") == 0);

    /* Create folder helper executes cleanly */
    CHECK(note_dir_browser_op_create_folder(app, "/crud", "docs") == 1);

    /* Rename file via os_fs_rename: updates open tab path & refreshes tree */
    CHECK(note_dir_browser_op_rename(app, "/crud/notes.md", "renamed.c") == 1);
    CHECK(mock_vfs_exists("/crud/notes.md") == 0);
    CHECK(mock_vfs_exists("/crud/renamed.c") == 1);
    CHECK(w32_sb_vis_contains(app, "renamed.c") == 1);
    CHECK(w32_sb_vis_contains(app, "notes.md") == 0);
    act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/crud/renamed.c"));
    CHECK(act->lang == SYN_LANG_C);

    /* Delete file via os_fs_remove & refreshes tree */
    CHECK(note_dir_browser_op_delete(app, "/crud/renamed.c") == 1);
    CHECK(mock_vfs_exists("/crud/renamed.c") == 0);
    CHECK(w32_sb_vis_contains(app, "renamed.c") == 0);

    w32_sb_destroy_app(app);
}

static void w32_test_keyboard_and_render(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/kb/a_first.txt", (const u8 *)"first\n", 6));
    CHECK(mock_vfs_put("/kb/b_second.txt", (const u8 *)"second\n", 7));
    CHECK(mock_vfs_put("/kb/c_third.txt", (const u8 *)"third\n", 6));

    NoteApp *app = w32_sb_make_app();
    CHECK(app != 0);
    if (!app) return;

    CHECK(note_app_open_path_ex(app, "/kb/a_first.txt", 0, 1) >= 0);
    app->show_dir_browser = 1;
    note_dir_browser_sync_root(app);

    const i32 fw = 960;
    const i32 fh = 540;
    u32 *px = (u32 *)os_mem_calloc((usize)fw * (usize)fh, sizeof(u32));
    CHECK(px != 0);
    if (!px) {
        w32_sb_destroy_app(app);
        return;
    }

    SwCanvas cv = {0};
    canvas_init(&cv, px, fw, fh);
    OS_Input inp = { .win_w = fw, .win_h = fh, .visible = 1, .focused = 1,
                     .mouse_x = 12, .mouse_y = 12, .exposed = 1, .refresh_hz = OS_HZ_DEFAULT };
    (void)note_app_update_and_render(app, &inp, &cv, 1.0);

    /* Right-click row 0 in sidebar to claim tree focus & open context overlay */
    i32 tree_y0 = app->anchors.tabs_h + app->anchors.tool_h + 90;
    inp.mouse_x = 40;
    inp.mouse_y = tree_y0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    (void)note_app_update_and_render(app, &inp, &cv, 1.05);
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    inp.btn_down[OS_MBTN_RIGHT] = 0;
    CHECK(note_dir_browser_selected_row(app) == 0);

    /* Escape closes context overlay while keeping tree focus */
    inp.key_count = 1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0, 0 };
    (void)note_app_update_and_render(app, &inp, &cv, 1.10);

    /* Down arrow navigates via w_tree_handle_keys from row 0 -> row 1 */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_DOWN, 0, 0 };
    (void)note_app_update_and_render(app, &inp, &cv, 1.15);
    CHECK(note_dir_browser_selected_row(app) == 1);

    /* Delete key opens inline confirmation strip (never silent!) */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_DELETE, 0, 0 };
    (void)note_app_update_and_render(app, &inp, &cv, 1.20);
    CHECK(mock_vfs_exists("/kb/b_second.txt") == 1);

    /* Escape cancels delete confirmation */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0, 0 };
    (void)note_app_update_and_render(app, &inp, &cv, 1.25);
    CHECK(mock_vfs_exists("/kb/b_second.txt") == 1);

    /* Delete + Return confirms delete via os_fs_remove */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_DELETE, 0, 0 };
    (void)note_app_update_and_render(app, &inp, &cv, 1.30);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0, 0 };
    (void)note_app_update_and_render(app, &inp, &cv, 1.35);
    CHECK(mock_vfs_exists("/kb/b_second.txt") == 0);
    CHECK(note_dir_browser_vis_count(app) == 2);

    os_mem_free(px);
    w32_sb_destroy_app(app);
}

static void run_w32_sidebar_tests(void) {
    w32_test_noise_filter();
    w32_test_quick_filter();
    w32_test_sync_root_and_reveal();
    w32_test_crud_helpers();
    w32_test_keyboard_and_render();
}
