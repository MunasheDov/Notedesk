#pragma once

/* app/test_w31_ergo.h — Unit tests for Wave 2C (auto-pair, save hygiene, sort_ex, ident case). */

b32 doc_sort_lines_ex(NoteDoc *d, b32 desc, b32 ignore_case, b32 numeric, f64 now_sec);
b32 doc_transform_ident_case(NoteDoc *d, i32 mode, f64 now_sec);

static void test_w31_autopair_and_backspace(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    NoteTab *tab = (NoteTab *)os_mem_calloc(1, sizeof(NoteTab));
    assert_true(app && tab);
    doc_init_empty(&tab->doc);

    /* Default ON even when v3 is NULL (zero-overhead startup). */
    assert_true(note_v3_auto_close_pairs(app) == 1);

    b32 moved = 0;
    assert_true(note_autopair_handle_text(app, tab, STR("("), 1.0, &moved));
    assert_true(!moved && tab->doc.total_bytes == 2 && tab->doc.cursor == 1);
    u8 buf[32];
    assert_true(doc_read_bytes(&tab->doc, 0, buf, 2) == 2 && mem_cmp(buf, "()", 2) == 0);

    /* Skip-over closing ')'. */
    moved = 0;
    assert_true(note_autopair_handle_text(app, tab, STR(")"), 1.1, &moved));
    assert_true(moved && tab->doc.total_bytes == 2 && tab->doc.cursor == 2);

    /* Paired backspace on empty '()'. */
    doc_move_cursor(&tab->doc, 1, 0);
    assert_true(note_autopair_handle_backspace(app, tab, 0, 1.2));
    assert_true(tab->doc.total_bytes == 0 && tab->doc.cursor == 0);

    /* Auto-close '[', '{', '"'. */
    assert_true(note_autopair_handle_text(app, tab, STR("["), 2.0, &moved));
    assert_true(doc_read_bytes(&tab->doc, 0, buf, 2) == 2 && mem_cmp(buf, "[]", 2) == 0);
    assert_true(note_autopair_handle_backspace(app, tab, 0, 2.1));
    assert_true(note_autopair_handle_text(app, tab, STR("{"), 2.2, &moved));
    assert_true(doc_read_bytes(&tab->doc, 0, buf, 2) == 2 && mem_cmp(buf, "{}", 2) == 0);
    assert_true(note_autopair_handle_backspace(app, tab, 0, 2.3));
    assert_true(note_autopair_handle_text(app, tab, STR("\""), 2.4, &moved));
    assert_true(doc_read_bytes(&tab->doc, 0, buf, 2) == 2 && mem_cmp(buf, "\"\"", 2) == 0);
    assert_true(note_autopair_handle_backspace(app, tab, 0, 2.5));

    /* Apostrophe guard: don't must NOT auto-close quote after alphanumeric. */
    assert_true(doc_insert_text(&tab->doc, STR("don"), 3.0, 0));
    moved = 0;
    assert_true(!note_autopair_handle_text(app, tab, STR("'"), 3.1, &moved));

    doc_free(&tab->doc);
    os_mem_free(tab);
    os_mem_free(app);
}

static void test_w31_save_hygiene(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    NoteTab *tab = (NoteTab *)os_mem_calloc(1, sizeof(NoteTab));
    assert_true(app && tab);
    doc_init_empty(&tab->doc);
    assert_true(doc_insert_text(&tab->doc, STR("foo   \nbar\t"), 1.0, 0));

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    assert_true(v3 != 0);
    v3->trim_ws_on_save = 1;
    v3->insert_final_newline = 1;
    tab->is_scratch = 0;
    tab->is_diff = 0;

    note_doc_apply_save_hygiene(app, tab, 2.0);
    u8 buf[32];
    i64 n = doc_read_bytes(&tab->doc, 0, buf, tab->doc.total_bytes);
    assert_true(n == 8 && mem_cmp(buf, "foo\nbar\n", 8) == 0);

    doc_free(&tab->doc);
    os_mem_free(app->v3_app);
    os_mem_free(tab);
    os_mem_free(app);
}

static void test_w31_sort_ex_and_ident_case(void) {
    NoteDoc d;
    doc_init_empty(&d);
    assert_true(doc_insert_text(&d, STR("item10\nitem2\nItem1"), 1.0, 0));
    assert_true(doc_sort_lines_ex(&d, 0, 1, 1, 2.0));
    u8 buf[64];
    i64 n = doc_read_bytes(&d, 0, buf, d.total_bytes);
    assert_true(n == 18 && mem_cmp(buf, "Item1\nitem2\nitem10", 18) == 0);
    doc_free(&d);

    /* Ident case transforms: snake -> camel -> kebab -> snake */
    doc_init_empty(&d);
    assert_true(doc_insert_text(&d, STR("my_var_name"), 1.0, 0));
    doc_move_cursor(&d, 2, 0);
    assert_true(doc_transform_ident_case(&d, 0, 2.0));
    n = doc_read_bytes(&d, 0, buf, d.total_bytes);
    assert_true(n == 9 && mem_cmp(buf, "myVarName", 9) == 0);
    assert_true(doc_transform_ident_case(&d, 2, 3.0));
    n = doc_read_bytes(&d, 0, buf, d.total_bytes);
    assert_true(n == 11 && mem_cmp(buf, "my-var-name", 11) == 0);
    assert_true(doc_transform_ident_case(&d, 1, 4.0));
    n = doc_read_bytes(&d, 0, buf, d.total_bytes);
    assert_true(n == 11 && mem_cmp(buf, "my_var_name", 11) == 0);
    doc_free(&d);
}

static void run_w31_ergo_tests(void) {
    test_w31_autopair_and_backspace();
    test_w31_save_hygiene();
    test_w31_sort_ex_and_ident_case();
}
