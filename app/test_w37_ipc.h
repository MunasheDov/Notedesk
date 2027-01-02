#pragma once

/*
 * app/test_w37_ipc.h — Unit Tests for Wave 37 Lane 4:
 *   - IPC GOTO viewport scroll (top_line updated, top_subrow=0, immediate_redraw=1)
 *   - IPC OPEN / OPEN_NEW / NEW / TAB / CLOSE / CMD redraw invalidation & fresh GET_FRAME
 *   - IPC OPEN on dirty real tab returns accurate unsaved-changes error
 *   - IPC HELP INPUT_SCROLL positive-down sign documentation
 *
 * Included by app/test_waves_ext.h. Pure C11, zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    W37I_OUT_CAP      = 65536,
    W37I_DOC_LINES    = 200,
    W37I_DOC_BUF_CAP  = 8192,
    W37I_GOTO_LINE    = 100,
    W37I_FB_W         = 640,
    W37I_FB_H         = 400,
    W37I_STALE_PIXEL  = 0xFF112233u,
    W37I_CMD_BUF_CAP  = 128,
};

static b32 w37_run_agent(NoteApp *app, const char *cmds, char *buf, isize cap, f64 now_sec) {
    StrBuf sb = sb_from_buf(buf, cap);
    b32 quit = 0;
    return note_agent_exec_batch(app, str_from_cstr(cmds), &sb, &quit, now_sec);
}

static void test_w37_ipc_goto_scrolls_viewport(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W37I_OUT_CAP);
    char *doc_buf = (char *)os_mem_alloc(W37I_DOC_BUF_CAP);
    CHECK(app != 0 && out != 0 && doc_buf != 0);
    note_app_init_opts(app, 0, 1);

    StrBuf dsb = sb_from_buf(doc_buf, W37I_DOC_BUF_CAP);
    for (i32 i = 1; i <= W37I_DOC_LINES; ++i) {
        sb_fmt(&dsb, "line %d content\n", i);
    }
    const char *p = "/mock/w37_long.txt";
    CHECK(mock_vfs_put(p, (const u8 *)dsb.buf, dsb.len));
    CHECK(w37_run_agent(app, "OPEN /mock/w37_long.txt; END", out, W37I_OUT_CAP, 1.0));

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    CHECK(tab->top_line == 0);

    /* Smooth scroll enabled must not delay synchronous top_line update on IPC GOTO */
    app->scroll_smooth = 1;
    app->fast_paint.valid = 1;
    app->pop_fast_paint.valid = 1;
    app->immediate_redraw = 0;
    tab->top_subrow = 2;

    CHECK(w37_run_agent(app, "GOTO 100 1; GET_SCROLL; END", out, W37I_OUT_CAP, 2.0));
    Str resp = str_from_cstr(out);
    CHECK(str_contains_nocase(resp, STR("OK GOTO line=100 col=1")));
    CHECK(tab->top_line > 0 && tab->top_line < (i64)W37I_GOTO_LINE);
    CHECK(tab->top_subrow == 0);
    CHECK(app->fast_paint.valid == 0);
    CHECK(app->pop_fast_paint.valid == 0);
    CHECK(app->immediate_redraw == 1);
    CHECK(str_contains_nocase(resp, STR("top_subrow=0")));
    CHECK(!str_contains_nocase(resp, STR("top_line=0\n")));

    /* GOTO back to line 1 returns viewport to top */
    CHECK(w37_run_agent(app, "GOTO 1 1; END", out, W37I_OUT_CAP, 3.0));
    CHECK(tab->top_line == 0 && tab->top_subrow == 0);

    os_mem_free(doc_buf);
    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w37_ipc_redraw_and_get_frame_fresh(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W37I_OUT_CAP);
    u32 *live_px = (u32 *)os_mem_alloc((usize)W37I_FB_W * (usize)W37I_FB_H * sizeof(u32));
    CHECK(app != 0 && out != 0 && live_px != 0);
    note_app_init_opts(app, 0, 1);

    const char *p1 = "/mock/w37_hex.txt";
    const char *p2 = "/mock/w37_plain.txt";
    const char *s1 = "hex view sample payload 0123456789\n";
    const char *s2 = "plain text second tab\n";
    CHECK(mock_vfs_put(p1, (const u8 *)s1, cstr_len(s1)));
    CHECK(mock_vfs_put(p2, (const u8 *)s2, cstr_len(s2)));

    /* OPEN sets immediate_redraw + invalidates fast_paint & pop_fast_paint */
    app->fast_paint.valid = 1;
    app->pop_fast_paint.valid = 1;
    app->immediate_redraw = 0;
    CHECK(w37_run_agent(app, "OPEN /mock/w37_hex.txt; END", out, W37I_OUT_CAP, 1.0));
    CHECK(app->immediate_redraw == 1 && app->fast_paint.valid == 0 && app->pop_fast_paint.valid == 0);

    /* CMD (toggle Hex View) sets immediate_redraw + invalidates fast_paint & pop_fast_paint */
    app->fast_paint.valid = 1;
    app->pop_fast_paint.valid = 1;
    app->immediate_redraw = 0;
    char cmd_buf[W37I_CMD_BUF_CAP];
    cstr_fmt(cmd_buf, (isize)sizeof(cmd_buf), "CMD %u; END", (u32)CMD_TOGGLE_HEX_VIEW);
    CHECK(w37_run_agent(app, cmd_buf, out, W37I_OUT_CAP, 2.0));
    CHECK(app->immediate_redraw == 1 && app->fast_paint.valid == 0 && app->pop_fast_paint.valid == 0);
    CHECK(note_app_active_tab(app)->hex_mode == 1);

    /* Fill simulated live framebuffer with a stale sentinel frame */
    usize px_n = (usize)W37I_FB_W * (usize)W37I_FB_H;
    for (usize i = 0; i < px_n; ++i) live_px[i] = (u32)W37I_STALE_PIXEL;

    /* OPEN_NEW after Hex View invalidates caches and triggers immediate_redraw */
    app->fast_paint.valid = 1;
    app->pop_fast_paint.valid = 1;
    app->immediate_redraw = 0;
    CHECK(w37_run_agent(app, "OPEN_NEW /mock/w37_plain.txt; END", out, W37I_OUT_CAP, 3.0));
    CHECK(app->immediate_redraw == 1 && app->fast_paint.valid == 0 && app->pop_fast_paint.valid == 0);
    CHECK(note_app_active_tab(app)->hex_mode == 0);

    /* GET_FRAME while immediate_redraw=1 must render fresh instead of dumping stale live_px */
    app->last_render_sec = 0.0;
    app->anchors.editor_rect = rect_make(0, 0, 0, 0);
    StrBuf sb = sb_from_buf(out, W37I_OUT_CAP);
    b32 quit = 0;
    CHECK(note_agent_exec_batch_ex(app, STR("GET_FRAME /mock/w37_fresh.png; END"),
                                   &sb, &quit, 4.0, live_px, W37I_FB_W, W37I_FB_H));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK GET_FRAME")));
    CHECK(mock_vfs_exists("/mock/w37_fresh.png"));
    CHECK(app->last_render_sec == 4.0);
    CHECK(app->anchors.editor_rect.w == W37I_FB_W && app->anchors.editor_rect.h > 0);
    CHECK(app->immediate_redraw == 1 && app->fast_paint.valid == 0 && app->pop_fast_paint.valid == 0);

    /* GET_FRAME when immediate_redraw=0 uses clean live_px directly without redundant render */
    app->immediate_redraw = 0;
    sb = sb_from_buf(out, W37I_OUT_CAP);
    CHECK(note_agent_exec_batch_ex(app, STR("GET_FRAME /mock/w37_clean.png; END"),
                                   &sb, &quit, 5.0, live_px, W37I_FB_W, W37I_FB_H));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK GET_FRAME")));
    CHECK(mock_vfs_exists("/mock/w37_clean.png"));
    CHECK(app->last_render_sec == 4.0);

    /* NEW, TAB, and CLOSE also invalidate caches and request immediate_redraw */
    app->fast_paint.valid = 1;
    app->pop_fast_paint.valid = 1;
    app->immediate_redraw = 0;
    CHECK(w37_run_agent(app, "NEW; END", out, W37I_OUT_CAP, 5.0));
    CHECK(app->immediate_redraw == 1 && app->fast_paint.valid == 0 && app->pop_fast_paint.valid == 0);

    app->fast_paint.valid = 1;
    app->pop_fast_paint.valid = 1;
    app->immediate_redraw = 0;
    CHECK(w37_run_agent(app, "TAB 0; END", out, W37I_OUT_CAP, 6.0));
    CHECK(app->immediate_redraw == 1 && app->fast_paint.valid == 0 && app->pop_fast_paint.valid == 0);

    app->fast_paint.valid = 1;
    app->pop_fast_paint.valid = 1;
    app->immediate_redraw = 0;
    CHECK(w37_run_agent(app, "CLOSE 2; END", out, W37I_OUT_CAP, 7.0));
    CHECK(app->immediate_redraw == 1 && app->fast_paint.valid == 0 && app->pop_fast_paint.valid == 0);

    os_mem_free(live_px);
    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w37_ipc_dirty_tab_open_error(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W37I_OUT_CAP);
    CHECK(app != 0 && out != 0);
    note_app_init_opts(app, 0, 1);

    const char *pa = "/mock/w37_a.txt";
    const char *pb = "/mock/w37_b.txt";
    CHECK(mock_vfs_put(pa, (const u8 *)"file A\n", 7));
    CHECK(mock_vfs_put(pb, (const u8 *)"file B\n", 7));

    CHECK(w37_run_agent(app, "OPEN /mock/w37_a.txt; INSERT \"edit \"; END", out, W37I_OUT_CAP, 1.0));
    NoteTab *t0 = note_app_active_tab(app);
    CHECK(t0 != 0 && !t0->is_scratch && t0->doc.dirty);

    /* OPEN another file on a dirty real tab gives an accurate error and leaves no modal popover */
    CHECK(!w37_run_agent(app, "OPEN /mock/w37_b.txt; END", out, W37I_OUT_CAP, 2.0));
    CHECK(str_contains_nocase(str_from_cstr(out),
                              STR("ERR OPEN active tab has unsaved changes (save, undo, or use OPEN_NEW)")));
    CHECK(app->popover == POP_NONE);
    CHECK(app->active_tab == 0 && cstr_eq(app->tabs[0].path, pa));

    /* OPEN on an already-open path still switches cleanly even if active tab is dirty */
    CHECK(w37_run_agent(app, "OPEN /mock/w37_a.txt; END", out, W37I_OUT_CAP, 3.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK OPEN tab=0")));

    /* OPEN_NEW still opens the second file in a new tab */
    CHECK(w37_run_agent(app, "OPEN_NEW /mock/w37_b.txt; END", out, W37I_OUT_CAP, 4.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("OK OPEN_NEW tab=1")));
    CHECK(app->active_tab == 1 && !app->tabs[1].doc.dirty);

    /* Missing file on a clean tab still reports failed to open path */
    CHECK(!w37_run_agent(app, "OPEN /mock/w37_missing.txt; END", out, W37I_OUT_CAP, 5.0));
    CHECK(str_contains_nocase(str_from_cstr(out), STR("ERR OPEN failed to open path")));

    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w37_ipc_help_input_scroll_sign(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *out = (char *)os_mem_alloc(W37I_OUT_CAP);
    CHECK(app != 0 && out != 0);
    note_app_init_opts(app, 0, 1);

    CHECK(w37_run_agent(app, "HELP INPUT_SCROLL; END", out, W37I_OUT_CAP, 1.0));
    Str resp = str_from_cstr(out);
    CHECK(str_contains_nocase(resp, STR("dy > 0 scrolls down")));
    CHECK(str_contains_nocase(resp, STR("dy < 0 scrolls up")));
    CHECK(str_contains_nocase(resp, STR("INPUT_SCROLL 0 3")));
    CHECK(!str_contains_nocase(resp, STR("INPUT_SCROLL 0 -3")));

    os_mem_free(out);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w37_ipc_tests(void) {
    test_w37_ipc_goto_scrolls_viewport();
    test_w37_ipc_redraw_and_get_frame_fresh();
    test_w37_ipc_dirty_tab_open_error();
    test_w37_ipc_help_input_scroll_sign();
}
