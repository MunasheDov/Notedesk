#pragma once

/*
 * app/test_w38_search_ipc.h — Wave 38 Lane 4 Unit Tests (Pure C11).
 *
 * Covers:
 *   1. Project Search root scoping (closed sidebar -> active file's folder)
 *   2. note_proj_search_trim_ram() / MEM_TRIM freeing views_bytes to 0
 *   3. Keybindings & blocking modal dialogs suppressing Ctrl+S / Ctrl+W leaks
 *   4. Back-to-back INPUT_TEXT + INPUT_KEY + INPUT_TEXT IPC ring queueing
 *   5. Fold-aware GET_VISIBLE skipping collapsed fold bodies
 *   6. GET_WIDGET_TREE sidebar, dock, popover_rect & accurate EDITOR rect
 *   7. Intuitive CMD aliases (Toggle Word Mode, Toggle Minimap, Toggle Table View)
 *
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

void note_proj_search_trim_ram(NoteApp *app);

enum {
    W38_OUT_CAP      = 65536,
    W38_FB_W         = 1024,
    W38_FB_H         = 640,
    W38_RECT_SIDE_W  = 220,
    W38_RECT_SIDE_Y  = 64,
    W38_RECT_SIDE_H  = 540,
    W38_RECT_POP_X   = 320,
    W38_RECT_POP_Y   = 110,
    W38_RECT_POP_W   = 420,
    W38_RECT_POP_H   = 340,
    W38_RECT_DOCK_Y  = 440,
    W38_RECT_DOCK_H  = 170,
    W38_STEP_T0      = 10,
    W38_CLICK_X      = 240,
    W38_CLICK_Y      = 180,
};

static b32 w38_agent(NoteApp *app, const char *cmds, char *buf, isize cap, f64 now_sec) {
    StrBuf sb = sb_from_buf(buf, cap);
    b32 quit = 0;
    return note_agent_exec_batch(app, str_from_cstr(cmds), &sb, &quit, now_sec);
}

static void w38_step_key(NoteApp *app, u32 *px, i32 w, i32 h, OS_Key key, u32 mods, f64 now_sec) {
    SwCanvas cv;
    canvas_init(&cv, px, w, h);
    OS_Input *inp = (OS_Input *)os_mem_calloc(1, sizeof(OS_Input));
    if (!inp) return;
    inp->win_w = w;
    inp->win_h = h;
    inp->visible = 1;
    inp->focused = 1;
    inp->mouse_x = IDX_NONE;
    inp->mouse_y = IDX_NONE;
    inp->exposed = 1;
    inp->refresh_hz = OS_HZ_DEFAULT;
    if (key != OS_KEY_NONE) {
        inp->keys[0].key = key;
        inp->keys[0].mods = mods;
        inp->key_count = 1;
        inp->mods = mods;
    }
    (void)note_app_update_and_render(app, inp, &cv, now_sec);
    os_mem_free(inp);
}

static void test_w38_proj_search_root_and_trim(void) {
    mock_vfs_reset();
    const char *old_txt = "int old_only = W38_ROOT_TOKEN;\n";
    const char *new_txt = "int proj_hit = W38_ROOT_TOKEN;\n";
    CHECK(mock_vfs_put("/stale_dir/old.c", (const u8 *)old_txt, cstr_len(old_txt)));
    CHECK(mock_vfs_put("/proj/main.c", (const u8 *)new_txt, cstr_len(new_txt)));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W38_OUT_CAP);
    u32 *px = (u32 *)os_mem_calloc((usize)W38_FB_W * (usize)W38_FB_H, sizeof(u32));
    CHECK(app != 0 && out != 0 && px != 0);
    note_app_init_opts(app, 0, 1);

    /* Open /stale_dir/old.c with Folder Sidebar open, then close sidebar so dir_browser stays rooted at /stale_dir */
    CHECK(note_app_open_path(app, "/stale_dir/old.c", 0) >= 0);
    app->show_dir_browser = 1;
    note_dir_browser_sync_root(app);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, (f64)W38_STEP_T0);
    CHECK(app->dir_browser != 0);
    app->show_dir_browser = 0;

    /* Open /proj/main.c while Folder Sidebar is closed -> Find in Folder must scope to /proj */
    CHECK(note_app_open_path(app, "/proj/main.c", 0) >= 0);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 10.5);

    note_proj_search_open(app);
    CHECK(app->show_search_panel == 1);
    CHECK(app->focus == FOCUS_SEARCH_PANEL);

    /* Run a search via synthetic text input to allocate hits/files and draw dock rect */
    CHECK(w38_agent(app, "INPUT_TEXT \"W38_ROOT_TOKEN\"; END", out, W38_OUT_CAP, 11.0));
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 11.1);
    (void)note_proj_search_poll(app);

    /* Verify active search allocated views_bytes > 0 and recorded last_dock_rect */
    NoteMemSnapshot ms_open = {0};
    note_mem_snapshot(app, &ms_open);
    CHECK(ms_open.views_bytes > 0);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->last_dock_rect.w > 0 && v3->last_dock_rect.h > 0);

    /* Enter jumps to /proj/main.c (NOT /stale_dir/old.c!) */
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_RETURN, 0, 11.2);
    NoteTab *act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/proj/main.c"));

    /* Close search panel via Escape (with panel focused) -> RAM trimmed & last_dock_rect cleared */
    app->focus = FOCUS_SEARCH_PANEL;
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_ESCAPE, 0, 11.3);
    CHECK(app->show_search_panel == 0);
    CHECK(v3->last_dock_rect.w == 0 && v3->last_dock_rect.h == 0);
    NoteMemSnapshot ms_esc = {0};
    note_mem_snapshot(app, &ms_esc);
    CHECK(ms_esc.views_bytes == 0);

    /* Also verify explicit note_proj_search_trim_ram + MEM_TRIM drops views_bytes to 0 */
    note_proj_search_open(app);
    CHECK(w38_agent(app, "INPUT_TEXT \"W38_ROOT_TOKEN\"; END", out, W38_OUT_CAP, 12.0));
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 12.1);
    app->show_search_panel = 0;
    note_proj_search_trim_ram(app);
    NoteMemSnapshot ms_trim = {0};
    note_mem_snapshot(app, &ms_trim);
    CHECK(ms_trim.views_bytes == 0);

    /* Reopen and test MEM_TRIM IPC path */
    note_proj_search_open(app);
    CHECK(w38_agent(app, "INPUT_TEXT \"W38_ROOT_TOKEN\"; END", out, W38_OUT_CAP, 12.5));
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 12.6);
    app->show_search_panel = 0;
    CHECK(w38_agent(app, "MEM_TRIM; END", out, W38_OUT_CAP, 12.7));
    note_mem_snapshot(app, &ms_trim);
    CHECK(ms_trim.views_bytes == 0);

    os_mem_free(px);
    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w38_keybinds_modal_blocks_global_shortcuts(void) {
    mock_vfs_reset();
    const char *orig = "original disk text\n";
    CHECK(mock_vfs_put("/mock/w38_modal.txt", (const u8 *)orig, cstr_len(orig)));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    u32 *px = (u32 *)os_mem_calloc((usize)W38_FB_W * (usize)W38_FB_H, sizeof(u32));
    CHECK(app != 0 && px != 0);
    note_app_init_opts(app, 0, 1);

    CHECK(note_app_open_path(app, "/mock/w38_modal.txt", 0) >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    CHECK(doc_insert_text(&tab->doc, STR("unsaved edit\n"), 20.0, 0));
    CHECK(tab->doc.dirty == 1);
    i32 tabs_before = app->tab_count;

    /* Open Keybindings modal (NOT recording: keybind_rec_cmd == 0) */
    note_app_toggle_popover(app, POP_KEYBINDS);
    CHECK(app->popover == POP_KEYBINDS && app->keybind_rec_cmd == 0);

    /* Ctrl+S and Ctrl+W must NOT leak to background editor behind POP_KEYBINDS */
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_S, OS_MOD_CTRL, 20.1);
    CHECK(tab->doc.dirty == 1);
    CHECK(app->popover == POP_KEYBINDS);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_W, OS_MOD_CTRL, 20.2);
    CHECK(app->tab_count == tabs_before);
    CHECK(app->popover == POP_KEYBINDS);

    /* Escape must still close the Keybindings modal cleanly */
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_ESCAPE, 0, 20.3);
    CHECK(app->popover == POP_NONE);

    /* Same guard for another blocking modal (POP_ABOUT) */
    note_app_toggle_popover(app, POP_ABOUT);
    CHECK(app->popover == POP_ABOUT);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_S, OS_MOD_CTRL, 20.4);
    CHECK(tab->doc.dirty == 1);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_ESCAPE, 0, 20.5);
    CHECK(app->popover == POP_NONE);

    /* Once modal is closed, Ctrl+S saves normally */
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_S, OS_MOD_CTRL, 20.6);
    CHECK(tab->doc.dirty == 0);

    os_mem_free(px);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w38_ipc_synth_input_queue(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W38_OUT_CAP);
    u32 *px = (u32 *)os_mem_calloc((usize)W38_FB_W * (usize)W38_FB_H, sizeof(u32));
    CHECK(app != 0 && out != 0 && px != 0);
    note_app_init_opts(app, 0, 1);

    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 30.0);

    /* Back-to-back INPUT_TEXT + INPUT_KEY + INPUT_TEXT before next frame must queue in FIFO order */
    CHECK(w38_agent(app, "INPUT_TEXT @5\nhello; END", out, W38_OUT_CAP, 30.1));
    CHECK(w38_agent(app, "INPUT_KEY enter; END", out, W38_OUT_CAP, 30.2));
    CHECK(w38_agent(app, "INPUT_TEXT @5\nworld; END", out, W38_OUT_CAP, 30.3));

    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(app->has_synth_inp == 1);
    CHECK(v3 != 0 && v3->synth_q_count == 2);

    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);

    /* Frame 1 consumes "hello" and pops Enter */
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 30.4);
    CHECK(doc_equals(&t->doc, "hello"));
    CHECK(app->has_synth_inp == 1 && app->immediate_redraw == 1);
    CHECK(v3->synth_q_count == 1);

    /* Frame 2 consumes Enter and pops "world" */
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 30.5);
    CHECK(doc_equals(&t->doc, "hello\n"));
    CHECK(app->has_synth_inp == 1 && app->immediate_redraw == 1);
    CHECK(v3->synth_q_count == 0);

    /* Frame 3 consumes "world" and drains queue */
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 30.6);
    CHECK(doc_equals(&t->doc, "hello\nworld"));
    CHECK(app->has_synth_inp == 0);

    /* Queued INPUT_CLICK followed by INPUT_TEXT preserves press -> release -> text ordering */
    CHECK(w38_agent(app, "INPUT_CLICK 240 180 left; INPUT_TEXT @1\n!; END", out, W38_OUT_CAP, 30.7));
    CHECK(app->has_synth_inp == 1 && v3->synth_q_count == 1);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 30.8);
    CHECK(app->synth_click_release_pending == 1);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 30.9);
    CHECK(app->synth_click_release_pending == 0 && app->has_synth_inp == 1);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 31.0);
    CHECK(app->has_synth_inp == 0);
    CHECK(app->last_mouse_x == W38_CLICK_X && app->last_mouse_y == W38_CLICK_Y);

    os_mem_free(px);
    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w38_fold_visible_widget_tree_and_aliases(void) {
    mock_vfs_reset();
    const char *c_src =
        "void foo(void) {\n"
        "    int hidden_alpha = 1;\n"
        "    int hidden_beta = 2;\n"
        "}\n"
        "int main(void) {\n"
        "    return 0;\n"
        "}\n";
    CHECK(mock_vfs_put("/mock/w38_fold.c", (const u8 *)c_src, cstr_len(c_src)));
    const char *md_src = "# Heading\n\nBody text\n";
    CHECK(mock_vfs_put("/mock/w38_doc.md", (const u8 *)md_src, cstr_len(md_src)));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W38_OUT_CAP);
    u32 *px = (u32 *)os_mem_calloc((usize)W38_FB_W * (usize)W38_FB_H, sizeof(u32));
    CHECK(app != 0 && out != 0 && px != 0);
    note_app_init_opts(app, 0, 1);

    /* 1. Fold-aware GET_VISIBLE skips collapsed lines */
    CHECK(note_app_open_path(app, "/mock/w38_fold.c", 0) >= 0);
    NoteTab *ctab = note_app_active_tab(app);
    CHECK(ctab != 0);
    doc_move_cursor(&ctab->doc, 0, 0);
    note_fold_toggle_cur(app, ctab);
    CHECK(note_fold_line_is_hidden(ctab, 1) == 1);
    CHECK(note_fold_line_is_hidden(ctab, 2) == 1);
    w38_step_key(app, px, W38_FB_W, W38_FB_H, OS_KEY_NONE, 0, 40.0);

    CHECK(w38_agent(app, "GET_VISIBLE; END", out, W38_OUT_CAP, 40.1));
    Str vis = str_from_cstr(out);
    CHECK(str_contains_nocase(vis, STR("void foo(void) {")));
    CHECK(str_contains_nocase(vis, STR("int main(void) {")));
    CHECK(!str_contains_nocase(vis, STR("hidden_alpha")));
    CHECK(!str_contains_nocase(vis, STR("hidden_beta")));

    /* Unfolding restores hidden lines in GET_VISIBLE */
    note_fold_all(app, ctab, 0);
    CHECK(w38_agent(app, "GET_VISIBLE; END", out, W38_OUT_CAP, 40.2));
    vis = str_from_cstr(out);
    CHECK(str_contains_nocase(vis, STR("hidden_alpha")));
    CHECK(str_contains_nocase(vis, STR("hidden_beta")));

    /* 2. GET_WIDGET_TREE reports sidebar, dock, popover_rect and prefers last_editor_rect */
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    CHECK(v3->last_editor_rect.w > 0 && v3->last_editor_rect.h > 0);
    app->show_dir_browser = 1;
    app->show_search_panel = 1;
    app->popover = POP_SETTINGS;
    v3->last_sidebar_rect = rect_make(0, W38_RECT_SIDE_Y, W38_RECT_SIDE_W, W38_RECT_SIDE_H);
    v3->last_dock_rect = rect_make(W38_RECT_SIDE_W, W38_RECT_DOCK_Y, W38_FB_W - W38_RECT_SIDE_W, W38_RECT_DOCK_H);
    v3->last_pop_rect = rect_make(W38_RECT_POP_X, W38_RECT_POP_Y, W38_RECT_POP_W, W38_RECT_POP_H);
    v3->last_editor_rect = rect_make(W38_RECT_SIDE_W, W38_RECT_SIDE_Y, W38_FB_W - W38_RECT_SIDE_W, W38_RECT_DOCK_Y - W38_RECT_SIDE_Y);
    /* Simulate stale x=0 in ca->editor_rect while popover is open over sidebar */
    app->anchors.editor_rect = rect_make(0, W38_RECT_SIDE_Y, W38_FB_W, W38_RECT_SIDE_H);

    CHECK(w38_agent(app, "GET_WIDGET_TREE; END", out, W38_OUT_CAP, 40.3));
    Str tree = str_from_cstr(out);
    CHECK(str_contains_nocase(tree, STR("EDITOR rect=(220,64,804,376)")));
    CHECK(str_contains_nocase(tree, STR("sidebar rect=(0,64,220,540)")));
    CHECK(str_contains_nocase(tree, STR("dock rect=(220,440,804,170)")));
    CHECK(str_contains_nocase(tree, STR("popover_rect rect=(320,110,420,340)")));

    app->show_dir_browser = 0;
    app->show_search_panel = 0;
    app->popover = POP_NONE;

    /* 3. Intuitive CMD aliases + canonical command names */
    CHECK(note_app_open_path(app, "/mock/w38_doc.md", 0) >= 0);
    NoteTab *mdtab = note_app_active_tab(app);
    CHECK(mdtab != 0);
    b32 wm0 = mdtab->word_mode;
    b32 mm0 = app->show_minimap;
    b32 wy0 = mdtab->md_wysiwyg;

    CHECK(w38_agent(app, "CMD \"Toggle Word Mode\"; END", out, W38_OUT_CAP, 41.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK CMD")));
    CHECK(mdtab->word_mode != wm0);

    CHECK(w38_agent(app, "CMD \"Toggle Minimap\"; END", out, W38_OUT_CAP, 41.1));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK CMD")));
    CHECK(app->show_minimap != mm0);

    CHECK(w38_agent(app, "CMD \"Toggle Log Table View\"; END", out, W38_OUT_CAP, 41.2));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK CMD")));
    CHECK(mdtab->md_wysiwyg != wy0);

    CHECK(w38_agent(app, "CMD \"Toggle Table View\"; END", out, W38_OUT_CAP, 41.3));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK CMD")));
    CHECK(mdtab->md_wysiwyg == wy0);

    /* Unquoted alias and canonical label both work */
    CHECK(w38_agent(app, "CMD Toggle Minimap; END", out, W38_OUT_CAP, 41.4));
    CHECK(app->show_minimap == mm0);
    CHECK(w38_agent(app, "CMD \"Word Processing Mode\"; END", out, W38_OUT_CAP, 41.5));
    CHECK(mdtab->word_mode == wm0);

    os_mem_free(px);
    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w38_search_ipc_tests(void) {
    test_w38_proj_search_root_and_trim();
    test_w38_keybinds_modal_blocks_global_shortcuts();
    test_w38_ipc_synth_input_queue();
    test_w38_fold_visible_widget_tree_and_aliases();
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}
