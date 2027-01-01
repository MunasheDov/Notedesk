#pragma once

/*
 * app/test_w32_split.h — Unit tests for Wave 3B: Split tab picker, sync scroll,
 * divider ratio config dirty marking & drag-to-split activation.
 */

static void test_w32_split_secondary_picker(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);

    while (app->tab_count < 3) note_app_new_scratch_tab(app, 1);
    CHECK(app->tab_count == 3);
    (void)doc_insert_text(&app->tabs[0].doc, STR("a\nb\nc\nd\ne\n"), 1.0, 0);
    (void)doc_insert_text(&app->tabs[1].doc, STR("1\n2\n3\n4\n5\n"), 1.0, 0);
    (void)doc_insert_text(&app->tabs[2].doc, STR("x\ny\nz\nw\nv\n"), 1.0, 0);

    app->active_tab = 0;
    note_split_toggle(app, 0);
    CHECK(app->split_active == 1);
    CHECK(tab_h_to_idx0(app->split_tab) == 1);

    /* Pick arbitrary tab 2 while active is tab 0 */
    note_split_set_secondary_tab(app, 2);
    CHECK(app->split_active == 1);
    CHECK(tab_h_to_idx0(app->split_tab) == 2);
    CHECK(app->active_tab == 0);

    note_split_close(app);
    CHECK(app->split_active == 0);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w32_split_sync_scroll(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);

    while (app->tab_count < 2) note_app_new_scratch_tab(app, 1);
    (void)doc_insert_text(&app->tabs[0].doc, STR("L0\nL1\nL2\nL3\nL4\nL5\nL6\nL7\nL8\nL9\n"), 1.0, 0);
    (void)doc_insert_text(&app->tabs[1].doc, STR("R0\nR1\nR2\nR3\nR4\n"), 1.0, 0);
    app->active_tab = 0;
    note_split_set_secondary_tab(app, 1);

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    v3->split_sync_scroll = 1;

    app->tabs[0].top_line = 0;
    app->tabs[1].top_line = 0;
    note_split_apply_sync_scroll(app);

    app->tabs[0].top_line = 3;
    note_split_apply_sync_scroll(app);
    CHECK(app->tabs[1].top_line == 3);

    /* Clamps to secondary doc line count */
    app->tabs[0].top_line = 9;
    note_split_apply_sync_scroll(app);
    CHECK(app->tabs[1].top_line <= doc_total_lines(&app->tabs[1].doc) - 1);

    note_split_close(app);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w32_split_tests(void) {
    test_w32_split_secondary_picker();
    test_w32_split_sync_scroll();
}
