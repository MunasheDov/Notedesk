#pragma once

/*
 * app/test_w34_console.h — Wave 34 Per-Tab Output Console Channels Unit Tests.
 *
 * Tests multi-tab channel isolation, smart auto-follow, pinning, inactive snap cap,
 * per-tab "task" overlay scoping, pop-out output://task/<tab_uid>, clear+undo/redo
 * ANSI color preservation, and zero-leak tab-close reclamation.
 */

extern void         note_console_set_pinned(NoteApp *app, b32 pinned);
extern b32          note_console_is_pinned(const NoteApp *app);
extern i32          note_console_chan_count(const NoteApp *app);
extern ConsoleChanH note_console_active_chan_h(const NoteApp *app);
extern b32          note_console_active_meta(const NoteApp *app, u64 *out_uid,
                                             i32 *out_exit_code, char *out_cmd, isize cmd_cap);
extern i32          note_console_snap_count_for_uid(const NoteApp *app, u64 tab_uid);

static void run_w34_console_tests(NoteApp *app) {
    b32 own_app = (app == 0) ? 1 : 0;
    if (own_app) app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    note_console_free(app);
    app->overlay_count = 0;

    /* Create Tab A (a.c), Tab B (b.py), and Tab C (util.h — never runs a task) */
    i32 ti_a = note_app_new_scratch_tab(app, 1);
    CHECK(ti_a >= 0);
    NoteTab *tab_a = &app->tabs[ti_a];
    tab_a->is_scratch = 0;
    cstr_copy_cstr(tab_a->path, PATH_CAP, "/proj/a.c");
    cstr_copy_cstr(tab_a->display_title, NOTE_TITLE_CAP, "a.c");
    doc_set_text_mem(&tab_a->doc, STR("int bad_a = missing_fn();\nreturn bad_a;\n"));
    u64 uid_a = tab_a->tab_uid;

    i32 ti_b = note_app_new_scratch_tab(app, 1);
    CHECK(ti_b >= 0);
    NoteTab *tab_b = &app->tabs[ti_b];
    tab_b->is_scratch = 0;
    cstr_copy_cstr(tab_b->path, PATH_CAP, "/proj/b.py");
    cstr_copy_cstr(tab_b->display_title, NOTE_TITLE_CAP, "b.py");
    doc_set_text_mem(&tab_b->doc, STR("print(bad_b)\n"));
    u64 uid_b = tab_b->tab_uid;

    i32 ti_c = note_app_new_scratch_tab(app, 1);
    CHECK(ti_c >= 0);
    NoteTab *tab_c = &app->tabs[ti_c];
    tab_c->is_scratch = 0;
    cstr_copy_cstr(tab_c->path, PATH_CAP, "/proj/util.h");
    cstr_copy_cstr(tab_c->display_title, NOTE_TITLE_CAP, "util.h");
    doc_set_text_mem(&tab_c->doc, STR("#pragma once\nint util_ok(void);\n"));
    u64 uid_c = tab_c->tab_uid;

    /* Lazy allocation: opening drawer without any runs allocates 0 channels */
    note_console_set_open(app, 1, 0);
    CHECK(note_console_chan_count(app) == 0);
    CHECK(console_chan_h_is_nil(note_console_active_chan_h(app)));
    NoteMemSnapshot snap_empty = {0};
    note_mem_snapshot(app, &snap_empty);

    /* 1) Multi-tab isolation & auto-follow */
    ArenaTemp sc = scratch_begin(0, 0);
    CHECK(note_app_switch_tab(app, ti_a, 1.0));
    note_console_record_run(app, STR("cc a.c"), STR("/proj"),
                            STR("\x1b[1;31mERR_A\x1b[0m: failure in a.c\n"),
                            1, 0, 15, 1, 1, 1.1);
    i32 spans_a = note_console_span_count(app);
    CHECK(spans_a >= 2);
    CHECK(note_console_chan_count(app) == 1);

    /* Run several updates on Tab A to generate > 4 snapshots before switching away */
    for (i32 r = 0; r < 6; ++r) {
        note_console_record_run(app, STR("cc a.c"), STR("/proj"),
                                STR("\x1b[1;31mERR_A\x1b[0m: failure in a.c\n"),
                                1, 0, 15 + r, 1, 1, 1.2 + (f64)r * 0.1);
    }
    spans_a = note_console_span_count(app);

    CHECK(note_app_switch_tab(app, ti_b, 2.0));
    note_console_record_run(app, STR("python3 b.py"), STR("/proj"),
                            STR("\x1b[32mOK_B\x1b[0m: passed\n"),
                            0, 0, 7, 0, 1, 2.1);
    CHECK(note_console_chan_count(app) == 2);
    /* Switching away from Tab A must trim its inactive snapshots to <= 4 */
    CHECK(note_console_snap_count_for_uid(app, uid_a) <= 4);

    u64 got_uid = 0u;
    i32 got_exit = -99;
    char got_cmd[128];
    CHECK(note_console_active_meta(app, &got_uid, &got_exit, got_cmd, (isize)sizeof(got_cmd)));
    CHECK(got_uid == uid_b && got_exit == 0 && cstr_eq(got_cmd, "python3 b.py"));
    Str txt_b = note_console_get_text(app, sc.arena);
    CHECK(str_contains_nocase(txt_b, STR("OK_B")));
    CHECK(!str_contains_nocase(txt_b, STR("ERR_A")));

    /* Switch back to Tab A -> auto-follows Tab A's channel */
    CHECK(note_app_switch_tab(app, ti_a, 2.2));
    CHECK(note_console_active_meta(app, &got_uid, &got_exit, got_cmd, (isize)sizeof(got_cmd)));
    CHECK(got_uid == uid_a && got_exit == 1 && cstr_eq(got_cmd, "cc a.c"));
    Str txt_a = note_console_get_text(app, sc.arena);
    CHECK(str_contains_nocase(txt_a, STR("ERR_A")));
    CHECK(!str_contains_nocase(txt_a, STR("OK_B")));
    CHECK(note_console_span_count(app) == spans_a);

    /* 2) Smart auto-follow on jump to Tab C (no channel): keeps Tab A visible! */
    CHECK(note_app_switch_tab(app, ti_c, 3.0));
    CHECK(note_console_is_open(app));
    CHECK(note_console_chan_count(app) == 2);
    CHECK(note_console_active_meta(app, &got_uid, &got_exit, 0, 0));
    CHECK(got_uid == uid_a && got_exit == 1);
    CHECK(str_contains_nocase(note_console_get_text(app, sc.arena), STR("ERR_A")));
    (void)uid_c;

    /* 3) Pinning: pin Tab A's channel, switch to Tab B -> Tab A stays displayed until unpinned */
    CHECK(note_app_switch_tab(app, ti_a, 3.5));
    note_console_set_pinned(app, 1);
    CHECK(note_console_is_pinned(app) == 1);
    CHECK(note_app_switch_tab(app, ti_b, 3.6));
    CHECK(note_console_active_meta(app, &got_uid, 0, 0, 0) && got_uid == uid_a);
    CHECK(str_contains_nocase(note_console_get_text(app, sc.arena), STR("ERR_A")));

    note_console_set_pinned(app, 0);
    CHECK(note_console_is_pinned(app) == 0);
    CHECK(note_app_switch_tab(app, ti_a, 3.7));
    CHECK(note_app_switch_tab(app, ti_b, 3.8));
    CHECK(note_console_active_meta(app, &got_uid, 0, 0, 0) && got_uid == uid_b);
    CHECK(str_contains_nocase(note_console_get_text(app, sc.arena), STR("OK_B")));

    /* 4) Per-tab "task" diagnostic overlay isolation */
    CHECK(note_app_switch_tab(app, ti_a, 4.0));
    CHECK(note_tasks_parse_errors_to_overlays(app,
                                              STR("/proj/a.c:1:5: error: undeclared 'missing_fn'\n"),
                                              STR("/proj"), STR_EMPTY) == 1);
    CHECK(app->overlay_count == 1);
    CHECK(tab_h_to_idx0(app->overlays[0].tab) == ti_a && cstr_eq(app->overlays[0].author, "task"));

    CHECK(note_app_switch_tab(app, ti_b, 4.1));
    CHECK(note_tasks_parse_errors_to_overlays(app,
                                              STR("/proj/b.py:1:7: error: name 'bad_b' is not defined\n"),
                                              STR("/proj"), STR_EMPTY) == 1);
    CHECK(app->overlay_count == 2);
    CHECK(tab_h_to_idx0(app->overlays[0].tab) == ti_a && cstr_eq(app->overlays[0].author, "task"));
    CHECK(tab_h_to_idx0(app->overlays[1].tab) == ti_b && cstr_eq(app->overlays[1].author, "task"));

    /* Re-running clean on Tab B clears Tab B's overlay while preserving Tab A's overlay */
    CHECK(note_tasks_parse_errors_to_overlays(app, STR("all good\n"), STR("/proj"), STR_EMPTY) == 0);
    CHECK(app->overlay_count == 1);
    CHECK(tab_h_to_idx0(app->overlays[0].tab) == ti_a && cstr_eq(app->overlays[0].author, "task"));

    /* 5) Pop-out output://task/<tab_uid> reads directly from chan->doc */
    CHECK(note_app_switch_tab(app, ti_a, 5.0));
    CHECK(note_tasks_open_output(app));
    i32 pop_a_idx = app->active_tab;
    NoteTab *pop_a = note_app_active_tab(app);
    CHECK(pop_a && pop_a->is_virtual_doc);
    char want_uri_a[64];
    cstr_fmt(want_uri_a, (isize)sizeof(want_uri_a), "output://task/%llu", uid_a);
    CHECK(cstr_eq(pop_a->virtual_uri, want_uri_a));
    CHECK(tc_doc_contains(&pop_a->doc, STR("ERR_A")));
    CHECK(!tc_doc_contains(&pop_a->doc, STR("OK_B")));

    CHECK(note_app_switch_tab(app, note_app_find_tab_by_uid(app, uid_b), 5.1));
    CHECK(note_tasks_open_output(app));
    i32 pop_b_idx = app->active_tab;
    NoteTab *pop_b = note_app_active_tab(app);
    CHECK(pop_b && pop_b->is_virtual_doc && pop_b_idx != pop_a_idx);
    char want_uri_b[64];
    cstr_fmt(want_uri_b, (isize)sizeof(want_uri_b), "output://task/%llu", uid_b);
    CHECK(cstr_eq(pop_b->virtual_uri, want_uri_b));
    CHECK(tc_doc_contains(&pop_b->doc, STR("OK_B")));
    CHECK(!tc_doc_contains(&pop_b->doc, STR("ERR_A")));

    /* Close virtual pop-out tabs */
    note_app_close_tab(app, pop_b_idx, 1);
    note_app_close_tab(app, note_app_find_tab_by_uid(app, pop_a->tab_uid), 1);

    /* 6) note_console_clear + undo/redo preserves per-channel ANSI colors */
    CHECK(note_app_switch_tab(app, note_app_find_tab_by_uid(app, uid_a), 6.0));
    i32 pre_clr_spans = note_console_span_count(app);
    CHECK(pre_clr_spans >= 2);
    CHECK(note_console_clear(app, 6.1));
    CHECK(note_console_get_text(app, sc.arena).len == 0);
    CHECK(note_console_span_count(app) == 0);

    note_console_set_open(app, 1, 1);
    b32 redraw = 0;
    OS_Input k_undo = {0};
    k_undo.focused = 1;
    k_undo.key_count = 1;
    k_undo.keys[0].key = OS_KEY_Z;
    k_undo.keys[0].mods = OS_MOD_CTRL;
    CHECK(note_console_handle_input(app, &k_undo, 6.2, &redraw));
    CHECK(str_contains_nocase(note_console_get_text(app, sc.arena), STR("ERR_A")));
    CHECK(note_console_span_count(app) == pre_clr_spans);

    OS_Input k_redo = {0};
    k_redo.focused = 1;
    k_redo.key_count = 1;
    k_redo.keys[0].key = OS_KEY_Y;
    k_redo.keys[0].mods = OS_MOD_CTRL;
    CHECK(note_console_handle_input(app, &k_redo, 6.3, &redraw));
    CHECK(note_console_get_text(app, sc.arena).len == 0);
    CHECK(note_console_span_count(app) == 0);

    CHECK(note_console_handle_input(app, &k_undo, 6.4, &redraw));
    CHECK(note_console_span_count(app) == pre_clr_spans);

    /* Render smoke test with 2 channels + header chip + Pin button */
    {
        u32 *fb = (u32 *)os_mem_calloc((usize)(960 * 640), sizeof(u32));
        CHECK(fb != 0);
        if (fb) {
            SwCanvas cv = {0};
            canvas_init(&cv, fb, 960, 640);
            OS_Input inp = {0};
            inp.focused = 1;
            (void)note_app_update_and_render(app, &inp, &cv, 6.5);
            os_mem_free(fb);
        }
    }

    /* 7) Tab close cleanup: closing Tab A frees its channel (0 leaked bytes), Tab B intact */
    NoteMemSnapshot snap_two = {0};
    note_mem_snapshot(app, &snap_two);
    CHECK(snap_two.views_bytes > snap_empty.views_bytes);

    i32 idx_a_now = note_app_find_tab_by_uid(app, uid_a);
    CHECK(idx_a_now >= 0);
    note_app_close_tab(app, idx_a_now, 1);
    CHECK(note_console_chan_count(app) == 1);
    CHECK(note_console_active_meta(app, &got_uid, 0, 0, 0) && got_uid == uid_b);
    CHECK(str_contains_nocase(note_console_get_text(app, sc.arena), STR("OK_B")));

    NoteMemSnapshot snap_one = {0};
    note_mem_snapshot(app, &snap_one);
    CHECK(snap_one.views_bytes < snap_two.views_bytes);

    i32 idx_b_now = note_app_find_tab_by_uid(app, uid_b);
    CHECK(idx_b_now >= 0);
    note_app_close_tab(app, idx_b_now, 1);
    CHECK(note_console_chan_count(app) == 0);
    CHECK(console_chan_h_is_nil(note_console_active_chan_h(app)));

    NoteMemSnapshot snap_zero = {0};
    note_mem_snapshot(app, &snap_zero);
    CHECK(snap_zero.views_bytes == snap_empty.views_bytes);

    scratch_end(sc);
    if (own_app) w15_app_free(app);
}
