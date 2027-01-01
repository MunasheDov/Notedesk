#pragma once

/*
 * app/test_w33_md.h — Unit Tests for Wave 4A: Smart Markdown Lists/Quotes/Tasks,
 * Markdown Table Ops & Sanitized Paste, Outline Stripping/Sync & Symmetric Word Mode (Pure C11).
 *
 * Wired into app/test_waves_ext.h in Gather 4.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern b32  md_edit_enter_pub(NoteApp *app, NoteTab *tab, b32 shift, b32 ctrl, f64 now_sec);
extern b32  md_edit_tab_pub(NoteApp *app, NoteTab *tab, b32 shift, f64 now_sec);
extern b32  md_edit_backspace_pub(NoteApp *app, NoteTab *tab, u32 mods, f64 now_sec);
extern b32  md_tbl_activate_cell_pub(NoteApp *app, NoteTab *tab, i64 row, i32 col, b32 start_edit);
extern void md_tbl_handle_keys_pub(NoteApp *app, NoteTab *tab, const OS_Input *inp, f64 now_sec, b32 *out_redraw);
extern b32  md_tbl_insert_row_pub(NoteDoc *doc, i64 cur_row, f64 now_sec, i64 *out_new_row);
extern b32  md_tbl_delete_row_pub(NoteDoc *doc, i64 cur_row, f64 now_sec, i64 *out_next_row);
extern b32  md_tbl_insert_col_pub(NoteDoc *doc, i64 cur_row, i32 after_col, f64 now_sec);
extern b32  md_tbl_delete_col_pub(NoteDoc *doc, i64 cur_row, i32 del_col, f64 now_sec);
extern b32  md_tbl_toggle_align_pub(NoteDoc *doc, i64 cur_row, i32 col, f64 now_sec, u8 *out_new_align);
extern Str  word_outline_strip_md_pub(Str raw, char *out, isize out_cap);
extern i32  word_outline_sync_query_pub(const NoteApp *app, const NoteTab *tab, i32 idx,
                                        char *out_label, isize cap, i64 *out_line);

enum {
    W33_LABEL_CAP   = 128,
    W33_OUTLINE_CNT = 30,
    W33_WIN_W       = 800,
    W33_WIN_H       = 320,
    W33_ALIGN_LEFT  = 1,
    W33_ALIGN_CTR   = 2,
    W33_ALIGN_RIGHT = 3,
    W33_DOC_BUF_CAP = 4096,
};

static b32 w33_doc_eq(const NoteDoc *doc, Str want) {
    if (!doc || doc->total_bytes != (i64)want.len) return 0;
    if (want.len == 0) return 1;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(sc.arena, u8, (usize)want.len);
    b32 ok = 0;
    if (buf) {
        i64 got = doc_read_bytes(doc, 0, buf, (i64)want.len);
        ok = (got == (i64)want.len && str_eq(str_make(buf, (isize)got), want)) ? 1 : 0;
    }
    scratch_end(sc);
    return ok;
}

static OS_Input w33_key_inp(OS_Key key, u32 mods) {
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    inp.focused = 1;
    inp.keys[0].key = key;
    inp.keys[0].mods = mods;
    inp.key_count = 1;
    return inp;
}

static NoteApp *w33_app_new_md(NoteTab **out_tab, Str text) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return 0;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) {
        note_app_shutdown(app);
        os_mem_free(app);
        return 0;
    }
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    doc_set_text_mem(&tab->doc, text);
    if (out_tab) *out_tab = tab;
    return app;
}

static void w33_app_free(NoteApp *app) {
    if (!app) return;
    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 1. Blockquote Enter Continuation & Empty Exit ---- */

static void test_w33_blockquote_enter(void) {
    NoteTab *tab = 0;
    NoteApp *app = w33_app_new_md(&tab, STR("> hello"));
    CHECK(app != 0 && tab != 0);
    if (!app || !tab) return;

    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 1.0));
    CHECK(w33_doc_eq(&tab->doc, STR("> hello\n> ")));

    /* Pressing Enter on empty "> " exits blockquote cleanly */
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 2.0));
    CHECK(w33_doc_eq(&tab->doc, STR("> hello\n")));

    /* Nested blockquote empty line drops one level first, then exits */
    doc_set_text_mem(&tab->doc, STR("> > "));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 3.0));
    CHECK(w33_doc_eq(&tab->doc, STR("> ")));
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 4.0));
    CHECK(w33_doc_eq(&tab->doc, STR("")));

    w33_app_free(app);
}

/* ---- 2. Nested List Enter Outdent & Ordered List Auto-Renumbering ---- */

static void test_w33_nested_outdent_and_renumber(void) {
    NoteTab *tab = 0;
    NoteApp *app = w33_app_new_md(&tab, STR("    - "));
    CHECK(app != 0 && tab != 0);
    if (!app || !tab) return;

    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 1.0));
    CHECK(w33_doc_eq(&tab->doc, STR("  - ")));
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 2.0));
    CHECK(w33_doc_eq(&tab->doc, STR("- ")));
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 3.0));
    CHECK(w33_doc_eq(&tab->doc, STR("")));

    /* Empty indented ordered list outdents step-by-step */
    doc_set_text_mem(&tab->doc, STR("    1. "));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 4.0));
    CHECK(w33_doc_eq(&tab->doc, STR("  1. ")));
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 5.0));
    CHECK(w33_doc_eq(&tab->doc, STR("1. ")));
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 6.0));
    CHECK(w33_doc_eq(&tab->doc, STR("")));

    /* Ordered list auto-renumbering mid-list in one atomic undo group */
    doc_set_text_mem(&tab->doc, STR("1. a\n2. b\n3. c"));
    doc_move_cursor(&tab->doc, 4, 0);
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 7.0));
    CHECK(w33_doc_eq(&tab->doc, STR("1. a\n2. \n3. b\n4. c")));
    CHECK(tab->doc.cursor == 8);

    /* Single undo reverts both inserted line and renumbered items */
    CHECK(note_doc_undo(&tab->doc));
    CHECK(w33_doc_eq(&tab->doc, STR("1. a\n2. b\n3. c")));
    CHECK(tab->doc.cursor == 4);

    /* Single redo restores both inserted line and renumbered items */
    CHECK(note_doc_redo(&tab->doc));
    CHECK(w33_doc_eq(&tab->doc, STR("1. a\n2. \n3. b\n4. c")));
    CHECK(tab->doc.cursor == 8);

    w33_app_free(app);
}

/* ---- 3. Smart Enter With Selection, List Tab/Shift+Tab & Backspace Prefix Unwrap ---- */

static void test_w33_selection_tab_backspace(void) {
    NoteTab *tab = 0;
    NoteApp *app = w33_app_new_md(&tab, STR("- hello world"));
    CHECK(app != 0 && tab != 0);
    if (!app || !tab) return;

    /* Select "world" inside bullet item and press Enter */
    tab->doc.sel_anchor = 8;
    tab->doc.cursor = 13;
    tab->doc.has_sel = 1;
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 1.0));
    CHECK(w33_doc_eq(&tab->doc, STR("- hello \n- ")));

    /* Select inside blockquote line and press Enter */
    doc_set_text_mem(&tab->doc, STR("> alpha beta"));
    tab->doc.sel_anchor = 8;
    tab->doc.cursor = 12;
    tab->doc.has_sel = 1;
    CHECK(md_edit_enter_pub(app, tab, 0, 0, 2.0));
    CHECK(w33_doc_eq(&tab->doc, STR("> alpha \n> ")));

    /* List-aware Tab / Shift+Tab from middle of line */
    doc_set_text_mem(&tab->doc, STR("- [ ] task item"));
    doc_move_cursor(&tab->doc, 10, 0);
    CHECK(md_edit_tab_pub(app, tab, 0, 3.0));
    CHECK(w33_doc_eq(&tab->doc, STR("  - [ ] task item")));
    CHECK(tab->doc.cursor == 12);
    CHECK(md_edit_tab_pub(app, tab, 1, 4.0));
    CHECK(w33_doc_eq(&tab->doc, STR("- [ ] task item")));
    CHECK(tab->doc.cursor == 10);

    /* Backspace prefix unwrap on "- [ ] ", "- [x] ", "> ", "1. ", "- " */
    doc_set_text_mem(&tab->doc, STR("- [ ] clean task"));
    doc_move_cursor(&tab->doc, 6, 0);
    CHECK(md_edit_backspace_pub(app, tab, 0, 5.0));
    CHECK(w33_doc_eq(&tab->doc, STR("clean task")));
    CHECK(tab->doc.cursor == 0);
    CHECK(note_doc_undo(&tab->doc));
    CHECK(w33_doc_eq(&tab->doc, STR("- [ ] clean task")));

    doc_set_text_mem(&tab->doc, STR("  - [x] nested"));
    doc_move_cursor(&tab->doc, 8, 0);
    CHECK(md_edit_backspace_pub(app, tab, 0, 6.0));
    CHECK(w33_doc_eq(&tab->doc, STR("- [x] nested")));
    CHECK(tab->doc.cursor == 6);
    CHECK(md_edit_backspace_pub(app, tab, 0, 7.0));
    CHECK(w33_doc_eq(&tab->doc, STR("nested")));
    CHECK(tab->doc.cursor == 0);

    doc_set_text_mem(&tab->doc, STR("> quoted"));
    doc_move_cursor(&tab->doc, 2, 0);
    CHECK(md_edit_backspace_pub(app, tab, 0, 8.0));
    CHECK(w33_doc_eq(&tab->doc, STR("quoted")));

    doc_set_text_mem(&tab->doc, STR("1. ordered"));
    doc_move_cursor(&tab->doc, 3, 0);
    CHECK(md_edit_backspace_pub(app, tab, 0, 9.0));
    CHECK(w33_doc_eq(&tab->doc, STR("ordered")));

    w33_app_free(app);
}

/* ---- 4. Markdown Table Ctrl+V Paste, Insert/Delete Row & Col, Alignment Toggle ---- */

static void test_w33_md_table_ops_and_paste(void) {
    NoteTab *tab = 0;
    NoteApp *app = w33_app_new_md(&tab, STR("| A | B |\n| --- | --- |\n| 1 | 2 |"));
    CHECK(app != 0 && tab != 0);
    if (!app || !tab) return;

    /* Ctrl+V paste in selected cell sanitizes newlines & escapes pipe */
    CHECK(md_tbl_activate_cell_pub(app, tab, 2, 0, 0));
    os_clipboard_set(STR("x|y\nz\r\nw"));
    OS_Input k_cv = w33_key_inp(OS_KEY_V, OS_MOD_CTRL);
    b32 redraw = 0;
    md_tbl_handle_keys_pub(app, tab, &k_cv, 1.0, &redraw);
    CHECK(redraw == 1);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| x\\|y z w | 2 |")));

    /* Ctrl+V paste inside active edit textbox + Enter commit */
    CHECK(md_tbl_activate_cell_pub(app, tab, 2, 1, 1));
    os_clipboard_set(STR("p|q\nr"));
    redraw = 0;
    md_tbl_handle_keys_pub(app, tab, &k_cv, 2.0, &redraw);
    OS_Input k_ret = w33_key_inp(OS_KEY_RETURN, 0);
    md_tbl_handle_keys_pub(app, tab, &k_ret, 2.1, &redraw);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| x\\|y z w | 2p\\|q r |")));

    /* Insert row & delete row */
    doc_set_text_mem(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |"));
    i64 new_row = -1;
    CHECK(md_tbl_insert_row_pub(&tab->doc, 2, 3.0, &new_row));
    CHECK(new_row == 3);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |\n|  |  |")));

    /* Header row delete is rejected */
    i64 next_row = -1;
    CHECK(!md_tbl_delete_row_pub(&tab->doc, 0, 3.5, &next_row));
    CHECK(md_tbl_delete_row_pub(&tab->doc, 3, 4.0, &next_row));
    CHECK(next_row == 2);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |")));

    /* Insert column & delete column */
    CHECK(md_tbl_insert_col_pub(&tab->doc, 0, 0, 5.0));
    CHECK(w33_doc_eq(&tab->doc, STR("| A |  | B |\n| --- | --- | --- |\n| 1 |  | 2 |")));
    CHECK(md_tbl_delete_col_pub(&tab->doc, 0, 1, 6.0));
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |")));

    /* Column alignment toggle cycles :--- -> :---: -> ---: -> :--- */
    u8 al = 0;
    CHECK(md_tbl_toggle_align_pub(&tab->doc, 0, 0, 7.0, &al) && al == W33_ALIGN_LEFT);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| :--- | --- |\n| 1 | 2 |")));
    CHECK(md_tbl_toggle_align_pub(&tab->doc, 0, 0, 7.1, &al) && al == W33_ALIGN_CTR);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| :---: | --- |\n| 1 | 2 |")));
    CHECK(md_tbl_toggle_align_pub(&tab->doc, 0, 0, 7.2, &al) && al == W33_ALIGN_RIGHT);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| ---: | --- |\n| 1 | 2 |")));

    /* Keyboard shortcuts via md_tbl_handle_keys_pub */
    doc_set_text_mem(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |"));
    CHECK(md_tbl_activate_cell_pub(app, tab, 2, 0, 0));
    OS_Input k_ins_r = w33_key_inp(OS_KEY_DOWN, OS_MOD_CTRL | OS_MOD_SHIFT);
    md_tbl_handle_keys_pub(app, tab, &k_ins_r, 8.0, &redraw);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |\n|  |  |")));
    OS_Input k_del_r = w33_key_inp(OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT);
    md_tbl_handle_keys_pub(app, tab, &k_del_r, 8.1, &redraw);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |")));
    OS_Input k_ins_c = w33_key_inp(OS_KEY_RIGHT, OS_MOD_ALT | OS_MOD_SHIFT);
    md_tbl_handle_keys_pub(app, tab, &k_ins_c, 8.2, &redraw);
    CHECK(w33_doc_eq(&tab->doc, STR("| A |  | B |\n| --- | --- | --- |\n| 1 |  | 2 |")));
    OS_Input k_del_c = w33_key_inp(OS_KEY_LEFT, OS_MOD_ALT | OS_MOD_SHIFT);
    md_tbl_handle_keys_pub(app, tab, &k_del_c, 8.3, &redraw);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | --- |\n| 1 | 2 |")));
    OS_Input k_al = w33_key_inp(OS_KEY_A, OS_MOD_ALT | OS_MOD_SHIFT);
    md_tbl_handle_keys_pub(app, tab, &k_al, 8.4, &redraw);
    CHECK(w33_doc_eq(&tab->doc, STR("| A | B |\n| --- | :--- |\n| 1 | 2 |")));

    w33_app_free(app);
}

/* ---- 5. Outline Stripped Markdown Headings, Auto-Scroll Sync & Symmetric Word Mode ---- */

static void test_w33_outline_and_word_mode(void) {
    char out[W33_LABEL_CAP];
    Str s1 = word_outline_strip_md_pub(STR("**Bold** *Italic* __Under__ `my_fn` [Docs](https://a.b)"),
                                       out, (isize)sizeof(out));
    CHECK(str_eq(s1, STR("Bold Italic Under my_fn Docs")));

    Str s2 = word_outline_strip_md_pub(STR("Keep snake_case and [**Rich** Link](https://x.y)"),
                                       out, (isize)sizeof(out));
    CHECK(str_eq(s2, STR("Keep snake_case and Rich Link")));

    /* Verify word_outline_sync strips Markdown inline syntax on synced headings */
    NoteTab *tab = 0;
    NoteApp *app = w33_app_new_md(&tab, STR("# **Intro** `v1`\nbody\n## [Section *Two*](https://x.y)\n"));
    CHECK(app != 0 && tab != 0);
    if (!app || !tab) return;

    char lbl[W33_LABEL_CAP];
    i64 ln = -1;
    i32 cnt = word_outline_sync_query_pub(app, tab, 0, lbl, (isize)sizeof(lbl), &ln);
    CHECK(cnt == 2 && ln == 0 && cstr_eq(lbl, "Intro v1"));
    (void)word_outline_sync_query_pub(app, tab, 1, lbl, (isize)sizeof(lbl), &ln);
    CHECK(ln == 2 && cstr_eq(lbl, "Section Two"));

    /* Outline auto-scroll sync when cursor jumps to a far heading */
    ArenaTemp sc = scratch_begin(0, 0);
    StrBuf sb = sb_from_buf(arena_push_raw(sc.arena, char, W33_DOC_BUF_CAP), W33_DOC_BUF_CAP);
    for (i32 i = 0; i < W33_OUTLINE_CNT; ++i) sb_fmt(&sb, "# Heading %d\nline\n", i + 1);
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(sc);

    app->show_outline = 1;
    app->outline_scroll.cur_y = 0.0f;
    app->outline_scroll.target_y = 0.0f;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    u32 *px = (u32 *)os_mem_calloc((usize)W33_WIN_W * (usize)W33_WIN_H, sizeof(u32));
    CHECK(px != 0);
    if (px) {
        SwCanvas cv;
        canvas_init(&cv, px, W33_WIN_W, W33_WIN_H);
        OS_Input inp;
        mem_zero(&inp, sizeof(inp));
        inp.focused = 1;
        (void)note_app_update_and_render(app, &inp, &cv, 10.0);
        CHECK(app->outline_scroll.cur_y > 0.0f);
        os_mem_free(px);
    }

    /* Symmetric Word Mode toggle restores pre-Word md_wysiwyg and word_page_layout */
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
    tab->word_page_layout = 0;
    note_word_toggle_mode(app);
    CHECK(tab->word_mode == 1 && tab->md_wysiwyg == 1);
    tab->word_page_layout = 1;
    note_word_toggle_mode(app);
    CHECK(tab->word_mode == 0 && tab->md_wysiwyg == 0 && tab->word_page_layout == 0);

    w33_app_free(app);
}

static void run_w33_md_tests(void) {
    test_w33_blockquote_enter();
    test_w33_nested_outdent_and_renumber();
    test_w33_selection_tab_backspace();
    test_w33_md_table_ops_and_paste();
    test_w33_outline_and_word_mode();
}
