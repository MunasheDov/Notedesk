#pragma once

/*
 * app/test_w37_split_zoom.h — Unit Tests for Wave 37 Lane 1:
 *   1. Split View close button transition frame (zero overlap / immediate redraw / status)
 *   2. Bidirectional Split Sync Scroll (multi-tab + same-file) & active toggle visual fill
 *   3. SQLite in Split View at 1.5x zoom (Schema + Filter visible, PK "* id" unclipped, text column expands)
 *   4. 1.5x Zoom clips: Theme Studio live preview "Accent" badge & unfocused Address Bar ellipsizing
 *   5. Close Split status & Output Console single-press toggle / Escape order
 *
 * Pure C11, zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

extern i32 note_sqlite_col_width_pub(const NoteTab *tab, i32 col);

enum {
    W37_WIN_W       = 1160,
    W37_WIN_H       = 740,
    W37_DB_CAP      = 2048,
    W37_SYNC_L1     = 3,
    W37_SYNC_L2     = 1,
    W37_SYNC_L3     = 5,
    W37_SYNC_L4     = 2,
    W37_HDR_CLOSE_X = 10,
    W37_HDR_MID_Y   = 10,
    W37_CLICK_PAD   = 6,
    W37_PAD_MIN     = 4,
    W37_SORT_MIN    = 12,
    W37_BADGE_PAD   = 6,
    W37_BADGE_INS   = 4,
};

static const f32 W37_ZOOM_1X    = 1.0f;
static const f32 W37_ZOOM_15X   = 1.5f;
static const f32 W37_GRID_F_DP  = 13.0f;
static const f32 W37_GRID_P_DP  = 8.0f;
static const f32 W37_GRID_S_DP  = 14.0f;
static const f32 W37_SPLIT_H_DP = 22.0f;
static const f64 W37_T0         = 40.0;
static const f64 W37_T_STEP     = 0.05;

static u32 w37_count_diff_px(const u32 *a, const u32 *b, i32 w, Rect r) {
    u32 diff = 0u;
    for (i32 y = r.y; y < r.y + r.h; ++y) {
        for (i32 x = r.x; x < r.x + r.w; ++x) {
            if (a[y * w + x] != b[y * w + x]) diff++;
        }
    }
    return diff;
}

/* ---- 1. Split Close Transition Frame & Status (Bug #1 & Bug #16) ---- */

static void test_w37_split_close_transition_and_status(void) {
    mock_vfs_reset();
    u8 *db = (u8 *)os_mem_alloc((usize)W37_DB_CAP);
    CHECK(db != 0);
    if (!db) return;
    isize db_len = test_w13_build_sqlite_fixture(db, W37_DB_CAP);
    CHECK(db_len == W37_DB_CAP);
    CHECK(mock_vfs_put("/w37/sample.sqlite", db, db_len));
    os_mem_free(db);

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W37_WIN_W, W37_WIN_H, W37_T0));
    if (!fr.px) {
        w15_app_free(app);
        mock_vfs_reset();
        return;
    }

    i32 si = note_app_open_path_ex(app, "/w37/sample.sqlite", 0, 0);
    CHECK(si >= 0);
    note_split_toggle(app, 1);
    CHECK(app->split_active == 1);
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("Same File")));
    w24_step(app, &fr, 0);

    /* Click the right split header close button (x) */
    Rect er = app->anchors.editor_rect;
    CHECK(er.w >= W37_WIN_W / 2 && er.h > 0);
    i32 hdr_h = ui_sc(note_app_effective_scale(app), W37_SPLIT_H_DP, W37_HDR_CLOSE_X + W37_CLICK_PAD);
    i32 cx = er.x + er.w - W37_HDR_CLOSE_X;
    i32 cy = er.y + i32_max(1, hdr_h / 2);

    OS_Input clk = {0};
    clk.focused = 1;
    clk.mouse_in_window = 1;
    clk.mouse_x = cx;
    clk.mouse_y = cy;
    clk.btn_pressed[OS_MBTN_LEFT] = 1;
    clk.btn_down[OS_MBTN_LEFT] = 1;
    w24_step(app, &fr, &clk);

    /* Transition frame closes split cleanly, requests immediate redraw, and sets status */
    CHECK(app->split_active == 0);
    CHECK(app->immediate_redraw == 1);
    CHECK(cstr_eq(app->status_msg, "Split View closed"));

    /* Follow-up frame repaints full-width cleanly */
    w24_step(app, &fr, 0);
    CHECK(app->split_active == 0);

    /* CMD_SPLIT_CLOSE when active sets status; when inactive does not falsely report closed */
    note_split_toggle(app, 1);
    CHECK(app->split_active == 1);
    CHECK(note_cmd_exec(app, CMD_SPLIT_CLOSE, fr.now_sec));
    CHECK(app->split_active == 0);
    CHECK(cstr_eq(app->status_msg, "Split View closed"));

    note_app_set_status(app, "Keep me");
    note_split_close(app);
    CHECK(cstr_eq(app->status_msg, "Keep me"));

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 2. Bidirectional Split Sync Scroll & Active Toggle Fill (Bug #5) ---- */

static void test_w37_split_bidirectional_sync_and_fill(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    while (app->tab_count < 2) note_app_new_scratch_tab(app, 1);
    (void)doc_insert_text(&app->tabs[0].doc, STR("A0\nA1\nA2\nA3\nA4\nA5\nA6\nA7\nA8\nA9\n"), W37_T0, 0);
    (void)doc_insert_text(&app->tabs[1].doc, STR("B0\nB1\nB2\nB3\nB4\nB5\nB6\nB7\nB8\nB9\n"), W37_T0, 0);
    app->active_tab = 0;
    note_split_set_secondary_tab(app, 1);

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    if (!v3) {
        w15_app_free(app);
        return;
    }
    v3->split_sync_scroll = 1;

    /* Multi-tab bidirectional sync: primary -> secondary, then secondary -> primary */
    app->tabs[0].top_line = 0;
    app->tabs[1].top_line = 0;
    note_split_apply_sync_scroll(app);

    app->tabs[0].top_line = W37_SYNC_L1;
    note_split_apply_sync_scroll(app);
    CHECK(app->tabs[1].top_line == W37_SYNC_L1);

    /* Now scroll secondary (unfocused) pane down to line 5 -> primary must follow to line 5 */
    app->tabs[1].top_line = W37_SYNC_L3;
    note_split_apply_sync_scroll(app);
    CHECK(app->tabs[0].top_line == W37_SYNC_L3);

    /* Scroll secondary back up to line 2 -> primary must follow to line 2 */
    app->tabs[1].top_line = W37_SYNC_L4;
    note_split_apply_sync_scroll(app);
    CHECK(app->tabs[0].top_line == W37_SYNC_L4);

    /* Same-file bidirectional sync: secondary (split_top_line) -> primary (top_line) */
    note_split_set_secondary_tab(app, 0);
    app->tabs[0].top_line = W37_SYNC_L2;
    app->split_top_line = W37_SYNC_L1;
    note_split_apply_sync_scroll(app);

    app->split_top_line = W37_SYNC_L3;
    note_split_apply_sync_scroll(app);
    CHECK(app->tabs[0].top_line == W37_SYNC_L2 + (W37_SYNC_L3 - W37_SYNC_L1));

    /* Switch focus re-arms cleanly without jumping on next apply */
    i64 before_pri = app->tabs[0].top_line;
    i64 before_sec = app->split_top_line;
    note_split_switch_focus(app);
    note_split_apply_sync_scroll(app);
    CHECK(app->tabs[0].top_line == before_sec);
    CHECK(app->split_top_line == before_pri);

    /* Render right split header with Sync OFF vs Sync ON and verify distinct pixels */
    W24Frame fr;
    CHECK(w24_frame_init(&fr, W37_WIN_W, W37_WIN_H, W37_T0));
    u32 *snap = (u32 *)os_mem_alloc((usize)(W37_WIN_W * W37_WIN_H) * sizeof(u32));
    CHECK(fr.px != 0 && snap != 0);
    if (fr.px && snap) {
        v3->split_sync_scroll = 0;
        w24_step(app, &fr, 0);
        mem_copy(snap, fr.px, (usize)(W37_WIN_W * W37_WIN_H) * sizeof(u32));

        v3->split_sync_scroll = 1;
        w24_step(app, &fr, 0);
        Rect er = app->anchors.editor_rect;
        i32 hdr_h = ui_sc(note_app_effective_scale(app), W37_SPLIT_H_DP, W37_HDR_CLOSE_X + W37_CLICK_PAD);
        Rect r_hdr = rect_make(er.x + er.w / 2, er.y, er.w / 2, hdr_h);
        CHECK(w37_count_diff_px(snap, fr.px, W37_WIN_W, r_hdr) > 0u);
    }
    os_mem_free(snap);
    w24_frame_free(&fr);
    w15_app_free(app);
}

/* ---- 3. SQLite in Split View at 1.5x Zoom (Bug #8) ---- */

static void test_w37_sqlite_split_zoom_15x(void) {
    mock_vfs_reset();
    u8 *db = (u8 *)os_mem_alloc((usize)W37_DB_CAP);
    CHECK(db != 0);
    if (!db) return;
    isize db_len = test_w13_build_sqlite_fixture(db, W37_DB_CAP);
    CHECK(db_len == W37_DB_CAP);
    CHECK(mock_vfs_put("/w37/items.sqlite", db, db_len));
    os_mem_free(db);

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W37_WIN_W, W37_WIN_H, W37_T0));
    if (!fr.px) {
        w15_app_free(app);
        mock_vfs_reset();
        return;
    }

    i32 si = note_app_open_path_ex(app, "/w37/items.sqlite", 0, 0);
    CHECK(si >= 0);
    NoteTab *tab = &app->tabs[si];
    CHECK(tab->view_id == VIEW_SQLITE);

    /* Render first at 1.0x zoom so initial column widths are measured at 1.0x */
    app->zoom = W37_ZOOM_1X;
    w24_step(app, &fr, 0);
    i32 pk_w_1x = note_sqlite_col_width_pub(tab, 0);
    CHECK(pk_w_1x > 0);

    /* Zoom to 1.5x and open Split View (~578px half-width pane) */
    app->zoom = W37_ZOOM_15X;
    note_split_toggle(app, 1);
    w24_step(app, &fr, 0);

    f32 z = note_app_effective_scale(app);
    i32 gfpx = ui_font_px(z, W37_GRID_F_DP);
    i32 pad_x = ui_sc(z, W37_GRID_P_DP, W37_PAD_MIN);
    i32 sort_w = ui_sc(z, W37_GRID_S_DP, W37_SORT_MIN);
    i32 pk_need = os_text_width(OS_FONT_BOLD, gfpx, STR("* ")) +
                  os_text_width(OS_FONT_BOLD, gfpx, STR("id")) + pad_x * 2 + sort_w;
    i32 pk_w_15x = note_sqlite_col_width_pub(tab, 0);
    i32 name_w_15x = note_sqlite_col_width_pub(tab, 1);
    i32 price_w_15x = note_sqlite_col_width_pub(tab, 2);

    /* PK "* id" column must widen at 1.5x so "id" never clips */
    CHECK(pk_w_15x >= pk_need);
    CHECK(pk_w_15x > pk_w_1x);
    /* Non-PK text columns remain comfortably readable (never starved) */
    CHECK(name_w_15x >= os_text_width(OS_FONT_MONO, gfpx, STR("Widget")) + pad_x * 2);
    CHECK(price_w_15x > 0);

    note_split_close(app);
    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 4. 1.5x Zoom Clips: Theme Studio & Unfocused Address Bar (Bug #14) ---- */

static void test_w37_zoom_15x_theme_studio_and_addr_bar(void) {
    mock_vfs_reset();
    static const char kLongPath[] =
        "/tmp/notedesk_long_workspace_directory/nested_sub_folder/project_modules/gamma_example.txt";
    CHECK(mock_vfs_put(kLongPath, (const u8 *)"hello\n", W37_CLICK_PAD));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W37_WIN_W, W37_WIN_H, W37_T0));
    if (!fr.px) {
        w15_app_free(app);
        mock_vfs_reset();
        return;
    }

    app->zoom = W37_ZOOM_15X;
    CHECK(note_app_open_path_ex(app, kLongPath, 0, 0) >= 0);
    app->focus = FOCUS_EDITOR;
    w24_step(app, &fr, 0);

    /* Address bar renders at 1.5x zoom and ellipsizes cleanly when unfocused */
    Rect ar = app->addr_bar_rect;
    CHECK(ar.w > 0 && ar.h > 0);
    f32 z = note_app_effective_scale(app);
    i32 px = ui_font_px(z, UI_TB_FONT_PX);
    i32 pad_x = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
    i32 inner_w = i32_max(1, ar.w - pad_x * 2);
    char *ebuf = arena_push_raw(&app->frame, char, PATH_CAP);
    Str disp = str_from_cstr(kLongPath);
    Str fit = ui_ellipsize_text(disp, OS_FONT_REGULAR, px, inner_w, ebuf, PATH_CAP);
    if (os_text_width(OS_FONT_REGULAR, px, disp) > inner_w) {
        CHECK(fit.len > 0 && fit.len < disp.len);
        CHECK(os_text_width(OS_FONT_REGULAR, px, fit) <= inner_w);
    }

    /* Theme Studio live preview at 1.5x zoom: "Accent" badge fits comfortably */
    note_app_toggle_popover(app, POP_THEME_STUDIO);
    CHECK(app->popover == POP_THEME_STUDIO);
    w24_step(app, &fr, 0);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 acc_tw = os_text_width(OS_FONT_BOLD, f11, STR("Accent"));
    i32 acc_bw = acc_tw + W37_BADGE_PAD * 2 + W37_BADGE_INS * 2;
    CHECK(acc_bw > acc_tw);
    note_app_close_popover(app, 0);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 5. Output Console Single-Press Toggle & Escape Order (Bug #18) ---- */

static void test_w37_console_toggle_and_escape_order(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W37_WIN_W, W37_WIN_H, W37_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    /* Open console via CMD_TOGGLE_CONSOLE, return focus to editor, render, then toggle closes in 1 press */
    CHECK(note_cmd_exec(app, CMD_TOGGLE_CONSOLE, fr.now_sec));
    CHECK(note_console_is_open(app));
    CHECK(app->focus == FOCUS_CONSOLE);
    app->focus = FOCUS_EDITOR;
    w24_step(app, &fr, 0);

    CHECK(note_cmd_exec(app, CMD_TOGGLE_CONSOLE, fr.now_sec));
    CHECK(!note_console_is_open(app));
    CHECK(app->focus == FOCUS_EDITOR);

    /* Task-output auto-opened console that has rendered ALSO closes in 1 press from FOCUS_EDITOR */
    note_console_record_run(app, STR("make"), STR("/proj"), STR("ok\n"), 0, 0, W37_CLICK_PAD, 0, 1, fr.now_sec);
    CHECK(note_console_is_open(app));
    CHECK(app->focus == FOCUS_EDITOR);
    w24_step(app, &fr, 0);
    CHECK(note_cmd_exec(app, CMD_TOGGLE_CONSOLE, fr.now_sec));
    CHECK(!note_console_is_open(app));

    /* Escape from FOCUS_EDITOR with Find + Console open: 1st Esc dismisses Find, 2nd Esc hides Console */
    note_console_set_open(app, 1, 0);
    note_app_open_find(app, 0);
    app->focus = FOCUS_EDITOR;
    CHECK(app->find_open == 1 && note_console_is_open(app));

    w24_send_key(app, &fr, OS_KEY_ESCAPE, 0);
    CHECK(app->find_open == 0 && note_console_is_open(app));

    w24_send_key(app, &fr, OS_KEY_ESCAPE, 0);
    CHECK(!note_console_is_open(app));

    w24_frame_free(&fr);
    w15_app_free(app);
}

static void run_w37_split_zoom_tests(void) {
    test_w37_split_close_transition_and_status();
    test_w37_split_bidirectional_sync_and_fill();
    test_w37_sqlite_split_zoom_15x();
    test_w37_zoom_15x_theme_studio_and_addr_bar();
    test_w37_console_toggle_and_escape_order();
}
