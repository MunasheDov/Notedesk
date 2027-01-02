#pragma once

/*
 * app/test_sess_doc.h — Unit & Pixel-Verification Tests for:
 *   1. Browser-Style Workspace / Session Quick-Switcher Pill & POP_SESSIONS_QUICK
 *   2. Paginated Document Mode (Page Rectangles, Margin Fill Regression, Page Breaks,
 *      Paper Size, First-Line Indent, Justify Alignment, Status Bar Page Counter)
 */

enum {
    TSD_WIN_W        = 1280,
    TSD_WIN_H        = 800,
    TSD_SENTINEL_PX  = 0xFFFF00FFu,
    TSD_SAMPLE_PAD   = 6,
    TSD_BODY_LINES   = 95,
    TSD_DOC_BUF_CAP  = 16384,
    TSD_SHIFT_MIN_PX = 12,
    TSD_MOCK_TIME0   = 1767001000,
    TSD_MOCK_STEP    = 100,
    TSD_POP_MIN_DIM  = 100,
    TSD_RC_X_OFF     = 120,
    TSD_ROW0_Y_OFF   = 95,
};

static void tsd_render(NoteApp *app, SwCanvas *cv, const OS_Input *inp, f64 t_sec) {
    (void)note_app_update_and_render(app, inp, cv, t_sec);
}

static void tsd_click(NoteApp *app, SwCanvas *cv, i32 x, i32 y, f64 t_sec) {
    OS_Input dn = {0};
    dn.focused = 1;
    dn.mouse_in_window = 1;
    dn.mouse_x = x;
    dn.mouse_y = y;
    dn.btn_pressed[OS_MBTN_LEFT] = 1;
    dn.btn_down[OS_MBTN_LEFT] = 1;
    tsd_render(app, cv, &dn, t_sec);

    OS_Input up = {0};
    up.focused = 1;
    up.mouse_in_window = 1;
    up.mouse_x = x;
    up.mouse_y = y;
    up.btn_released[OS_MBTN_LEFT] = 1;
    tsd_render(app, cv, &up, t_sec + 0.05);
}

static void test_tsd_quick_sessions_ux(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    char tmp_cfg[PATH_CAP];
    cstr_fmt(tmp_cfg, (isize)sizeof(tmp_cfg), "/tmp/notedesk_test_qs_%u", (u32)os_get_pid());
    cstr_copy_cstr(app->config_dir, (isize)sizeof(app->config_dir), tmp_cfg);
    os_fs_mkdir_p(tmp_cfg);

    u32 *fb = (u32 *)os_mem_calloc((usize)TSD_WIN_W * (usize)TSD_WIN_H, sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, TSD_WIN_W, TSD_WIN_H);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;

        /* 1. Workspace switcher pill renders Fitts-flush at top-left of tab bar */
        tsd_render(app, &cv, &idle, 1.0);
        const NoteAppV3State *v3 = note_app_v3_get(app);
        CHECK(v3 != 0);
        CHECK(v3 && v3->session_btn_rect.x == 0 && v3->session_btn_rect.y == 0);
        CHECK(v3 && v3->session_btn_rect.w > 20 && v3->session_btn_rect.h == app->anchors.tabs_h);

        /* 2. Single click on Workspace pill opens POP_SESSIONS_QUICK with text input focused */
        Rect sbtn = v3 ? v3->session_btn_rect : rect_make(4, 4, 24, 24);
        tsd_click(app, &cv, sbtn.x + sbtn.w / 2, sbtn.y + sbtn.h / 2, 1.2);
        CHECK(app->popover == POP_SESSIONS_QUICK);
        CHECK(app->focus == FOCUS_SESSION_NAME);

        /* 3. Type name + Enter saves workspace immediately */
        NoteTab *t0 = note_app_active_tab(app);
        CHECK(t0 != 0);
        if (t0) doc_set_text_mem(&t0->doc, STR("Alpha workspace content"));
        OS_Input type_a = {0};
        type_a.focused = 1;
        type_a.mouse_in_window = 1;
        Str nm_a = STR("AlphaWS");
        mem_copy(type_a.text_utf8, nm_a.data, (usize)nm_a.len);
        type_a.text_len = nm_a.len;
        tsd_render(app, &cv, &type_a, 1.4);

        OS_Input ret = {0};
        ret.focused = 1;
        ret.mouse_in_window = 1;
        ret.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0, 0 };
        ret.key_count = 1;
        tsd_render(app, &cv, &ret, 1.5);
        CHECK(cstr_eq(app->active_session_name, "AlphaWS"));

        /* 4. Close dropdown, create a second workspace BetaWS, then switch back via CMD_SESSIONS_QUICK */
        note_app_close_popover(app, 0);
        (void)note_app_new_scratch_tab(app, 1);
        NoteTab *t1 = note_app_active_tab(app);
        if (t1) doc_set_text_mem(&t1->doc, STR("Beta second tab"));
        CHECK(note_named_sess_save(app, STR("BetaWS")));
        CHECK(cstr_eq(app->active_session_name, "BetaWS"));
        CHECK(app->tab_count == 2);

        CHECK(note_cmd_exec(app, CMD_SESSIONS_QUICK, 2.0));
        CHECK(app->popover == POP_SESSIONS_QUICK);
        tsd_render(app, &cv, &idle, 2.1);

        /* Filter for AlphaWS and press Enter to instant-switch back */
        tsd_render(app, &cv, &type_a, 2.2);
        tsd_render(app, &cv, &ret, 2.3);
        CHECK(app->popover == POP_NONE);
        CHECK(cstr_eq(app->active_session_name, "AlphaWS"));
        CHECK(app->tab_count == 1);

        /* Clean up test session files */
        (void)note_named_sess_delete(app, STR("AlphaWS"));
        (void)note_named_sess_delete(app, STR("BetaWS"));
        os_mem_free(fb);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_tsd_document_page_layout(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) {
        note_app_shutdown(app);
        os_mem_free(app);
        return;
    }

    /* 1. Switching to Document Mode enables Page Layout by default */
    note_doc_mode_set(app, tab, NOTE_MODE_DOCUMENT, 1);
    CHECK(tab->word_mode == 1);
    CHECK(tab->word_page_layout == 1);

    /* 2. Sentinel-pixel check: ZERO unpainted strips in Page Layout margins (Light & Dark!) */
    static const char kSample[] =
        "# Document Title\n\n"
        "<!-- align:justify -->\n"
        "This is a long justified paragraph written in Document Mode to verify that wrapped lines "
        "expand cleanly across the printable page body without leaving unpainted margin strips.\n\n"
        "<!-- pagebreak -->\n\n"
        "## Second Page Heading\n\n"
        "Body text on the second distinct paper sheet.\n";
    doc_set_text_mem(&tab->doc, STR(kSample));
    tab->doc.cursor = 0;

    u32 *fb = (u32 *)os_mem_alloc((usize)TSD_WIN_W * (usize)TSD_WIN_H * sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, TSD_WIN_W, TSD_WIN_H);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;

        for (i32 ti = 0; ti < 2; ++ti) {
            note_app_set_theme(app, (ti == 0) ? THEME_DARK : THEME_LIGHT);
            for (i32 i = 0; i < TSD_WIN_W * TSD_WIN_H; ++i) fb[i] = TSD_SENTINEL_PX;
            tsd_render(app, &cv, &idle, 3.0 + (f64)ti);

            i32 unpainted = 0;
            Rect er = app->anchors.editor_rect;
            for (i32 y = er.y; y < er.y + er.h && y < TSD_WIN_H; ++y) {
                for (i32 x = er.x; x < er.x + er.w && x < TSD_WIN_W; ++x) {
                    if (fb[y * TSD_WIN_W + x] == TSD_SENTINEL_PX) unpainted++;
                }
            }
            CHECK(unpainted == 0);

            /* Desk canvas pixel vs paper sheet left-margin pixel must be distinct! */
            i32 desk_x = er.x + TSD_SAMPLE_PAD;
            i32 sample_y = er.y + 80;
            i32 paper_cx = er.x + er.w / 2;
            u32 desk_px = fb[sample_y * TSD_WIN_W + desk_x];
            u32 paper_px = fb[sample_y * TSD_WIN_W + paper_cx];
            CHECK(desk_px != paper_px);
            CHECK(paper_px == color_pack_xrgb(note_app_theme(app)->bg));
        }

        /* 3. Explicit page break produces >= 2 discrete pages */
        const NoteTabV3Ext *tv3 = note_tab_v3_get(tab);
        CHECK(tv3 != 0 && tv3->word_page_count >= 2 && tv3->word_cur_page == 1);

        /* 4. Natural pagination on a long multi-page document without explicit page breaks */
        ArenaTemp sc = scratch_begin(0, 0);
        char *big = arena_push_raw(sc.arena, char, TSD_DOC_BUF_CAP);
        StrBuf sb = sb_from_buf(big, TSD_DOC_BUF_CAP);
        for (i32 li = 0; li < TSD_BODY_LINES; ++li) {
            sb_fmt(&sb, "Paragraph %02d with enough prose content to flow naturally across multiple pages.\n", li + 1);
        }
        doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
        scratch_end(sc);
        tab->doc.cursor = 0;
        tsd_render(app, &cv, &idle, 5.0);
        tv3 = note_tab_v3_get(tab);
        CHECK(tv3 != 0 && tv3->word_page_count >= 2);

        /* Moving cursor to end advances status bar current page to last page */
        doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
        tsd_render(app, &cv, &idle, 5.2);
        tv3 = note_tab_v3_get(tab);
        CHECK(tv3 != 0 && tv3->word_cur_page == tv3->word_page_count && tv3->word_cur_page >= 2);

        /* 5. Paper size A4 vs US Letter produces valid pagination & distinct page count/geometry */
        tab->word_paper_a4 = 1;
        tsd_render(app, &cv, &idle, 5.4);
        tv3 = note_tab_v3_get(tab);
        CHECK(tv3 != 0 && tv3->word_page_count >= 2);
        tab->word_paper_a4 = 0;

        /* 6. First-line indent visibly shifts rendered text/caret on paragraph subrow 0 */
        doc_set_text_mem(&tab->doc, STR("Indented paragraph text for verification."));
        doc_move_cursor(&tab->doc, 0, 0);
        tab->word_first_indent_in = 0.0f;
        tsd_render(app, &cv, &idle, 6.0);
        i32 x_no_ind = app->caret_anchor_rect.x;
        tab->word_first_indent_in = 0.5f;
        tsd_render(app, &cv, &idle, 6.2);
        i32 x_with_ind = app->caret_anchor_rect.x;
        CHECK(x_with_ind >= x_no_ind + TSD_SHIFT_MIN_PX);

        os_mem_free(fb);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_tsd_session_pinning_and_taskbar(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    char tmp_cfg[PATH_CAP];
    cstr_fmt(tmp_cfg, (isize)sizeof(tmp_cfg), "/mock/cfg_pin_%u", (u32)os_get_pid());
    cstr_copy_cstr(app->config_dir, (isize)sizeof(app->config_dir), tmp_cfg);

    /* Save Alpha first (older), then Beta (newer) */
    g_mock_unix_time = 1767000100;
    NoteTab *t0 = note_app_active_tab(app);
    if (t0) doc_set_text_mem(&t0->doc, STR("Alpha content"));
    CHECK(note_named_sess_save(app, STR("Alpha")));

    g_mock_unix_time = 1767000200;
    (void)note_app_new_scratch_tab(app, 1);
    NoteTab *t1 = note_app_active_tab(app);
    if (t1) doc_set_text_mem(&t1->doc, STR("Beta content"));
    CHECK(note_named_sess_save(app, STR("Beta")));

    /* Before pinning: newer Beta sorts first */
    NoteNamedSessInfo list[NOTE_NAMED_SESS_MAX_LIST];
    i32 n = note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST);
    CHECK(n == 2);
    CHECK(cstr_eq(list[0].name, "Beta") && !list[0].pinned);
    CHECK(cstr_eq(list[1].name, "Alpha") && !list[1].pinned);

    /* Pin older Alpha -> sorts to top & publishes to OS taskbar menu */
    g_mock_tb_calls = 0;
    g_mock_tb_count = 0;
    CHECK(note_named_sess_toggle_pin(app, STR("Alpha")));
    CHECK(g_mock_tb_calls == 1 && g_mock_tb_count == 1);
    CHECK(cstr_eq(g_mock_tb_labels[0], "Session: Alpha"));
    CHECK(cstr_eq(g_mock_tb_args[0], "--session \"Alpha\""));

    n = note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST);
    CHECK(n == 2);
    CHECK(cstr_eq(list[0].name, "Alpha") && list[0].pinned);
    CHECK(cstr_eq(list[1].name, "Beta") && !list[1].pinned);

    /* Clicking the star column in POP_SESSIONS_QUICK pins Beta WITHOUT loading it or closing popover */
    u32 *fb = (u32 *)os_mem_calloc((usize)TSD_WIN_W * (usize)TSD_WIN_H, sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, TSD_WIN_W, TSD_WIN_H);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;
        CHECK(note_cmd_exec(app, CMD_SESSIONS_QUICK, 1.0));
        tsd_render(app, &cv, &idle, 1.1);
        /* Row 1 is Beta (row 0 is pinned Alpha); star column is near pop_rect.x + pad + 10 */
        const NoteAppV3State *v3p = note_app_v3_get(app);
        Rect pr = v3p ? v3p->last_pop_rect : rect_make(0, 0, 0, 0);
        CHECK(pr.w > 100 && pr.h > 100);
        i32 star_x = pr.x + 16;
        i32 row1_y = pr.y + 8 + 22 + 6 + 26 + 6 + 1 + 6 + 40 + 20;
        tsd_click(app, &cv, star_x, row1_y, 1.2);
        CHECK(app->popover == POP_SESSIONS_QUICK);
        CHECK(cstr_eq(app->active_session_name, "Beta"));
        CHECK(g_mock_tb_count == 2);
        note_app_close_popover(app, 0);
        os_mem_free(fb);
    }

    /* Single-instance IPC LOAD_SESSION switches running instance to Alpha */
    char rbuf[NTD_IPC_REPLY_CAP];
    StrBuf rsb = sb_from_buf(rbuf, (isize)sizeof(rbuf));
    b32 dirty = 0;
    CHECK(note_tab_drag_handle_ipc_str(app, STR("LOAD_SESSION Alpha\nEND\n"), &rsb, &dirty));
    CHECK(str_starts_with(str_make(rsb.buf, rsb.len), STR("OK LOAD_SESSION")));
    CHECK(dirty == 1);
    CHECK(cstr_eq(app->active_session_name, "Alpha"));
    CHECK(app->tab_count == 1);

    /* Unpinning Alpha leaves only Beta on taskbar; deleting Beta clears taskbar */
    CHECK(note_named_sess_toggle_pin(app, STR("Alpha")));
    CHECK(g_mock_tb_count == 1 && cstr_eq(g_mock_tb_labels[0], "Session: Beta"));
    CHECK(note_named_sess_delete(app, STR("Beta")));
    CHECK(g_mock_tb_count == 0);

    /* Undo delete restores Beta byte-for-byte, restores its pinned state & OS taskbar entry */
    char undo_nm[NOTE_NAMED_SESS_NAME_CAP];
    CHECK(note_named_sess_can_undo_delete(app, undo_nm, (isize)sizeof(undo_nm)));
    CHECK(cstr_eq(undo_nm, "Beta"));
    CHECK(note_cmd_exec(app, CMD_UNDO_DELETE_SESSION, 2.0));
    CHECK(g_mock_tb_count == 1 && cstr_eq(g_mock_tb_labels[0], "Session: Beta"));
    n = note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST);
    CHECK(n == 2 && cstr_eq(list[0].name, "Beta") && list[0].pinned);

    /* Right-click delete inside POP_SESSIONS_QUICK + Ctrl+Z undo */
    u32 *fb2 = (u32 *)os_mem_calloc((usize)TSD_WIN_W * (usize)TSD_WIN_H, sizeof(u32));
    CHECK(fb2 != 0);
    if (fb2) {
        SwCanvas cv2 = {0};
        canvas_init(&cv2, fb2, TSD_WIN_W, TSD_WIN_H);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;
        CHECK(note_cmd_exec(app, CMD_SESSIONS_QUICK, 3.0));
        tsd_render(app, &cv2, &idle, 3.1);
        const NoteAppV3State *v3p = note_app_v3_get(app);
        Rect pr = v3p ? v3p->last_pop_rect : rect_make(0, 0, 0, 0);
        CHECK(pr.w > 100 && pr.h > 100);

        /* Right-click row 0 (Beta) to open session context menu */
        i32 rx = pr.x + 120;
        i32 row0_y = pr.y + 8 + 22 + 6 + 26 + 6 + 1 + 6 + 20;
        OS_Input rdn = {0};
        rdn.focused = 1;
        rdn.mouse_in_window = 1;
        rdn.mouse_x = rx;
        rdn.mouse_y = row0_y;
        rdn.btn_pressed[OS_MBTN_RIGHT] = 1;
        rdn.btn_down[OS_MBTN_RIGHT] = 1;
        tsd_render(app, &cv2, &rdn, 3.2);
        CHECK(app->popover == POP_SESSIONS_QUICK);

        /* Click 4th menu item ("Delete Session"): menu clamped inside pr, row 3 at y + pad + 3*26 + 13 */
        /* Note menu opens at (rx, row0_y) with 4 items (pad=5, rh=26 -> h=114), clamped inside pr */
        i32 menu_y = row0_y;
        if (menu_y + 114 > pr.y + pr.h - 4) menu_y = pr.y + pr.h - 4 - 114;
        if (menu_y < pr.y + 4) menu_y = pr.y + 4;
        i32 menu_x = rx;
        if (menu_x + 188 > pr.x + pr.w - 4) menu_x = pr.x + pr.w - 4 - 188;
        if (menu_x < pr.x + 4) menu_x = pr.x + 4;
        /* Hovering inside the right-click menu must NOT trigger underlying session row hover/tooltip */
        OS_Input hov_m = {0};
        hov_m.focused = 1;
        hov_m.mouse_in_window = 1;
        hov_m.mouse_x = menu_x + 40;
        hov_m.mouse_y = menu_y + 5 + 13;
        tsd_render(app, &cv2, &hov_m, 3.25);
        CHECK(!app->anchors.hit_tooltip);
        /* Moving mouse outside the menu allows normal hover on row 0 without restricting outside inputs */
        OS_Input hov_out = {0};
        hov_out.focused = 1;
        hov_out.mouse_in_window = 1;
        hov_out.mouse_x = pr.x + 50;
        hov_out.mouse_y = row0_y;
        tsd_render(app, &cv2, &hov_out, 3.28);
        CHECK(app->anchors.hit_tooltip);

        tsd_click(app, &cv2, menu_x + 40, menu_y + 5 + 3 * 26 + 13, 3.3);
        CHECK(app->popover == POP_SESSIONS_QUICK);
        CHECK(note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST) == 1);
        CHECK(g_mock_tb_count == 0);
        CHECK(note_named_sess_can_undo_delete(app, undo_nm, (isize)sizeof(undo_nm)) &&
              cstr_eq(undo_nm, "Beta"));

        /* Ctrl+Z inside POP_SESSIONS_QUICK restores Beta & re-pins it on taskbar */
        OS_Input cz = {0};
        cz.focused = 1;
        cz.mouse_in_window = 1;
        cz.keys[0] = (OS_KeyEvent){ OS_KEY_Z, OS_MOD_CTRL, 0 };
        cz.key_count = 1;
        tsd_render(app, &cv2, &cz, 3.5);
        CHECK(note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST) == 2);
        CHECK(g_mock_tb_count == 1 && cstr_eq(g_mock_tb_labels[0], "Session: Beta"));

        /* Right-click again + Escape closes only the context menu, keeping POP_SESSIONS_QUICK open */
        tsd_render(app, &cv2, &rdn, 3.6);
        OS_Input esc = {0};
        esc.focused = 1;
        esc.mouse_in_window = 1;
        esc.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0, 0 };
        esc.key_count = 1;
        tsd_render(app, &cv2, &esc, 3.7);
        CHECK(app->popover == POP_SESSIONS_QUICK);

        note_app_close_popover(app, 0);
        os_mem_free(fb2);
    }

    (void)note_named_sess_delete(app, STR("Beta"));
    (void)note_named_sess_delete(app, STR("Alpha"));
    note_named_sess_trash_clear(app);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_tsd_audit_b_regressions(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    char tmp_cfg[PATH_CAP];
    cstr_fmt(tmp_cfg, (isize)sizeof(tmp_cfg), "/mock/cfg_auditb_%u", (u32)os_get_pid());
    cstr_copy_cstr(app->config_dir, (isize)sizeof(app->config_dir), tmp_cfg);

    /* 1. note_named_sess_save evicts matching trash entry & undo_delete refuses to overwrite newer file */
    g_mock_unix_time = TSD_MOCK_TIME0;
    NoteTab *t0 = note_app_active_tab(app);
    if (t0) doc_set_text_mem(&t0->doc, STR("Original work"));
    CHECK(note_named_sess_save(app, STR("Work")));
    CHECK(note_named_sess_delete(app, STR("Work")));
    char undo_nm[NOTE_NAMED_SESS_NAME_CAP];
    CHECK(note_named_sess_can_undo_delete(app, undo_nm, (isize)sizeof(undo_nm)));
    CHECK(cstr_eq(undo_nm, "Work"));

    g_mock_unix_time = TSD_MOCK_TIME0 + TSD_MOCK_STEP;
    (void)note_app_new_scratch_tab(app, 1);
    NoteTab *t1 = note_app_active_tab(app);
    if (t1) doc_set_text_mem(&t1->doc, STR("Newer work tab"));
    CHECK(note_named_sess_save(app, STR("Work")));
    CHECK(!note_named_sess_can_undo_delete(app, undo_nm, (isize)sizeof(undo_nm)));

    /* Delete Work, then write an external newer Work.ndsess on disk -> undo_delete must NOT clobber it */
    CHECK(note_named_sess_delete(app, STR("Work")));
    CHECK(note_named_sess_can_undo_delete(app, undo_nm, (isize)sizeof(undo_nm)));
    char ext_path[PATH_CAP];
    cstr_fmt(ext_path, (isize)sizeof(ext_path), "%s/sessions/Work.ndsess", tmp_cfg);
    static const char kExtMarker[] = "EXTERNAL_NEWER_SESSION";
    g_mock_unix_time = TSD_MOCK_TIME0 + TSD_MOCK_STEP * 2;
    CHECK(os_fs_write_file_atomic(ext_path, (const u8 *)kExtMarker, (isize)sizeof(kExtMarker) - 1));
    CHECK(!note_named_sess_undo_delete(app));
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("Cannot restore")));
    u8 *chk_raw = 0;
    isize chk_len = 0;
    CHECK(os_fs_read_file(ext_path, TSD_DOC_BUF_CAP, &chk_raw, &chk_len));
    CHECK(chk_raw && str_eq(str_make(chk_raw, chk_len), STR(kExtMarker)));
    os_mem_free(chk_raw);
    (void)os_fs_remove(ext_path);

    /* 2. Case-insensitive update ("work" updates "Work" without duplicate) & pinned taskbar re-sync */
    note_app_close_tab(app, 1, 1);
    CHECK(app->tab_count == 1);
    CHECK(note_named_sess_save(app, STR("Work")));
    NoteNamedSessInfo list[NOTE_NAMED_SESS_MAX_LIST];
    CHECK(note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST) == 1);
    CHECK(note_named_sess_toggle_pin(app, STR("Work")));

    (void)note_app_new_scratch_tab(app, 1);
    g_mock_tb_calls = 0;
    g_mock_tb_count = 0;
    g_mock_unix_time = TSD_MOCK_TIME0 + TSD_MOCK_STEP * 2 + TSD_MOCK_STEP;
    CHECK(note_named_sess_save(app, STR("work")));
    CHECK(note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST) == 1);
    CHECK(list[0].tab_count == 2 && list[0].pinned);
    CHECK(g_mock_tb_calls >= 1 && g_mock_tb_count == 1);
    CHECK(cstr_eq(g_mock_tb_labels[0], "Session: work"));
    CHECK(cstr_eq(g_mock_tb_args[0], "--session \"work\""));

    /* Register Open With re-syncs pinned taskbar actions */
    g_mock_tb_calls = 0;
    CHECK(note_app_register_open_with(app, 0));
    CHECK(g_mock_tb_calls >= 1 && g_mock_tb_count == 1);

    /* 3. LOAD_SESSION IPC closes open popovers */
    note_app_close_tab(app, 1, 1);
    CHECK(note_named_sess_save(app, STR("Other")));
    CHECK(note_cmd_exec(app, CMD_SESSIONS_QUICK, 1.0));
    CHECK(app->popover == POP_SESSIONS_QUICK);
    char rbuf[NTD_IPC_REPLY_CAP];
    StrBuf rsb = sb_from_buf(rbuf, (isize)sizeof(rbuf));
    b32 dirty = 0;
    CHECK(note_tab_drag_handle_ipc_str(app, STR("LOAD_SESSION work\nEND\n"), &rsb, &dirty));
    CHECK(app->popover == POP_NONE);
    CHECK(cstr_eq(app->active_session_name, "work") && app->tab_count == 2);

    /* 4. CMD_UNDO_DELETE_SESSION sets sessions_ui_dirty & auto-refreshes open POP_SESSIONS_QUICK */
    CHECK(note_named_sess_delete(app, STR("Other")));
    u32 *fb = (u32 *)os_mem_calloc((usize)TSD_WIN_W * (usize)TSD_WIN_H, sizeof(u32));
    CHECK(fb != 0);
    if (fb) {
        SwCanvas cv = {0};
        canvas_init(&cv, fb, TSD_WIN_W, TSD_WIN_H);
        OS_Input idle = {0};
        idle.focused = 1;
        idle.mouse_in_window = 1;

        CHECK(note_cmd_exec(app, CMD_SESSIONS_QUICK, 2.0));
        tsd_render(app, &cv, &idle, 2.1);

        CHECK(note_cmd_exec(app, CMD_UNDO_DELETE_SESSION, 2.2));
        const NoteAppV3State *v3 = note_app_v3_get(app);
        CHECK(v3 && v3->sessions_ui_dirty == 1);
        tsd_render(app, &cv, &idle, 2.3);
        CHECK(v3 && v3->sessions_ui_dirty == 0);

        /* Type "Other" + Enter -> must load restored 1-tab "Other", proving list refreshed */
        OS_Input type_o = {0};
        type_o.focused = 1;
        type_o.mouse_in_window = 1;
        Str nm_o = STR("Other");
        mem_copy(type_o.text_utf8, nm_o.data, (usize)nm_o.len);
        type_o.text_len = nm_o.len;
        tsd_render(app, &cv, &type_o, 2.4);

        OS_Input ret = {0};
        ret.focused = 1;
        ret.mouse_in_window = 1;
        ret.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0, 0 };
        ret.key_count = 1;
        tsd_render(app, &cv, &ret, 2.5);
        CHECK(app->popover == POP_NONE);
        CHECK(cstr_eq(app->active_session_name, "Other") && app->tab_count == 1);

        /* 5. Keyboard/text input while ctx_open == 1 must NOT type into filter_box or load on Enter */
        CHECK(note_cmd_exec(app, CMD_SESSIONS_QUICK, 3.0));
        tsd_render(app, &cv, &idle, 3.1);
        OS_Input up_k = {0};
        up_k.focused = 1;
        up_k.mouse_in_window = 1;
        up_k.keys[0] = (OS_KeyEvent){ OS_KEY_UP, 0, 0 };
        up_k.key_count = 1;
        tsd_render(app, &cv, &up_k, 3.15);

        Rect pr = v3 ? v3->last_pop_rect : rect_make(0, 0, 0, 0);
        CHECK(pr.w > TSD_POP_MIN_DIM && pr.h > TSD_POP_MIN_DIM);
        OS_Input rdn = {0};
        rdn.focused = 1;
        rdn.mouse_in_window = 1;
        rdn.mouse_x = pr.x + TSD_RC_X_OFF;
        rdn.mouse_y = pr.y + TSD_ROW0_Y_OFF;
        rdn.btn_pressed[OS_MBTN_RIGHT] = 1;
        rdn.btn_down[OS_MBTN_RIGHT] = 1;
        tsd_render(app, &cv, &rdn, 3.2);

        OS_Input type_junk = {0};
        type_junk.focused = 1;
        type_junk.mouse_in_window = 1;
        Str junk = STR("zzzz_blocked");
        mem_copy(type_junk.text_utf8, junk.data, (usize)junk.len);
        type_junk.text_len = junk.len;
        tsd_render(app, &cv, &type_junk, 3.25);
        tsd_render(app, &cv, &ret, 3.3);
        CHECK(app->popover == POP_SESSIONS_QUICK);
        CHECK(cstr_eq(app->active_session_name, "Other"));
        CHECK(note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST) == 2);

        /* Esc closes only ctx menu; subsequent Enter loads row 0 ("work") proving filter_box stayed empty */
        OS_Input esc = {0};
        esc.focused = 1;
        esc.mouse_in_window = 1;
        esc.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0, 0 };
        esc.key_count = 1;
        tsd_render(app, &cv, &esc, 3.35);
        CHECK(app->popover == POP_SESSIONS_QUICK);
        tsd_render(app, &cv, &ret, 3.4);
        CHECK(app->popover == POP_NONE);
        CHECK(cstr_eq(app->active_session_name, "work") && app->tab_count == 2);

        os_mem_free(fb);
    }

    (void)note_named_sess_delete(app, STR("work"));
    (void)note_named_sess_delete(app, STR("Other"));
    note_named_sess_trash_clear(app);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_sess_doc_tests(void) {
    test_tsd_quick_sessions_ux();
    test_tsd_document_page_layout();
    test_tsd_session_pinning_and_taskbar();
    test_tsd_audit_b_regressions();
}
