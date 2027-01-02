#pragma once

/*
 * app/test_w38_log_minimap.h — Unit Tests for Wave 38 Lane 2:
 * Fold-Aware Minimap (slider height, visible-row mapping, click-to-jump, cache invalidation)
 * & Log Table Viewer Overhaul (space-separated Source parsing, severity classification &
 * filtering, auto-expanded Message column, stacktrace-attached sort, Ctrl+F log jump,
 * Log Table mode pill & status text) (Pure C11).
 *
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_v3_ext.h"

extern const char *note_tab_mode_pill_label(const NoteTab *tab);
extern b32         note_table_sync_find_cursor(NoteTab *tab, i64 match_off);
extern void        note_table_set_row_filter(NoteTab *tab, Str query);
extern i64         note_table_visible_data_rows(const NoteTab *tab);
extern void        note_log_set_sev_mask_pub(NoteTab *tab, u8 mask);
extern u8          note_log_classify_sev_pub(Str level);
extern isize       note_log_read_csv_line_pub(const NoteTab *tab, i64 row, u8 *buf, isize cap);
extern void        note_minimap_query_metrics_pub(const NoteApp *app, const NoteTab *tab, Rect r,
                                                  i64 *out_total_vis, i64 *out_vis_span,
                                                  i32 *out_slider_h, i32 *out_slider_y, i32 *out_track_h);
extern i64         note_minimap_click_doc_line_pub(const NoteApp *app, const NoteTab *tab, Rect r, i32 mouse_y);

enum {
    W38LM_WIN_W       = 1120,
    W38LM_WIN_H       = 640,
    W38LM_MM_W        = 84,
    W38LM_MM_H        = 540,
    W38LM_FUNCS       = 50,
    W38LM_BODY_LINES  = 7,
    W38LM_LOG_LINES   = 120,
    W38LM_TARGET_LN   = 99,
    W38LM_LINE_CAP    = 512,
    W38LM_SEV_ERR     = 1u << 0,
    W38LM_SEV_WARN    = 1u << 1,
    W38LM_SEV_INFO    = 1u << 2,
    W38LM_SEV_DEBUG   = 1u << 3,
    W38LM_SEV_OTHER   = 1u << 4,
    W38LM_MSG_MIN_W   = 450,
    W38LM_MID_MIN_LN  = 40,
    W38LM_MID_MAX_LN  = 460,
    W38LM_SCROLL_MIN  = 40,
};

static const f64 W38LM_T0 = 50.0;

static void w38lm_render(NoteApp *app, u32 *fb, i32 w, i32 h, const OS_Input *inp, f64 t) {
    SwCanvas c = {0};
    canvas_init(&c, fb, w, h);
    (void)note_app_update_and_render(app, inp, &c, t);
}

/* ---- 1. Fold-Aware Minimap: Slider Height & Click-to-Jump ---- */

static void test_w38_minimap_fold_aware(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    /* Build a ~450-line C file: 50 functions with 7 body lines + 1 blank line each */
    Arena src_a = arena_create(KB(64));
    StrBuf sb = sb_from_buf(arena_push_raw(&src_a, char, KB(32)), KB(32));
    for (i32 f = 0; f < W38LM_FUNCS; ++f) {
        sb_fmt(&sb, "int func_%02d(int x) {\n", f);
        for (i32 b = 0; b < W38LM_BODY_LINES; ++b) {
            sb_fmt(&sb, "    x += %d;\n", f + b);
        }
        sb_fmt(&sb, "    return x;\n}\n\n");
    }

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) {
        arena_destroy(&src_a);
        w15_app_free(app);
        return;
    }
    tab->lang = SYN_LANG_C;
    tab->lang_manual = 1;
    tab->view_id = VIEW_RAW;
    tab->md_wysiwyg = 0;
    app->show_minimap = 1;
    app->word_wrap = 0;
    app->scroll_smooth = 0;
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    arena_destroy(&src_a);

    u32 *fb = (u32 *)os_mem_calloc((usize)W38LM_WIN_W * (usize)W38LM_WIN_H, sizeof(u32));
    CHECK(fb != 0);
    if (!fb) {
        w15_app_free(app);
        return;
    }

    OS_Input idle = {0};
    idle.focused = 1;
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &idle, W38LM_T0);

    Rect mm_r = rect_make(W38LM_WIN_W - W38LM_MM_W, 60, W38LM_MM_W, W38LM_MM_H);
    i64 raw_lines = doc_total_lines(&tab->doc);
    i64 unf_vis = 0, unf_span = 0;
    i32 unf_sh = 0, unf_sy = 0, unf_th = 0;
    note_minimap_query_metrics_pub(app, tab, mm_r, &unf_vis, &unf_span, &unf_sh, &unf_sy, &unf_th);
    CHECK(raw_lines >= 450);
    CHECK(unf_vis == raw_lines);

    /* Fold All: visible lines drop dramatically (~100 visible lines vs ~550 raw lines) */
    note_fold_all(app, tab, 1);
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &idle, W38LM_T0 + 0.1);

    i64 fld_vis = 0, fld_span = 0;
    i32 fld_sh = 0, fld_sy = 0, fld_th = 0;
    note_minimap_query_metrics_pub(app, tab, mm_r, &fld_vis, &fld_span, &fld_sh, &fld_sy, &fld_th);
    CHECK(fld_vis > 40 && fld_vis < raw_lines / 3);
    CHECK(fld_span > 0 && fld_span < fld_vis);
    /* Slider height must reflect actual visible rows, NOT 97% of the minimap */
    CHECK(fld_sh < W38LM_MM_H / 3);
    CHECK(fld_sh < fld_th);

    /* Click-to-jump at middle of visible track maps to a middle, unfolded doc line */
    i32 mid_y = mm_r.y + 3 + fld_th / 2;
    i64 mid_doc = note_minimap_click_doc_line_pub(app, tab, mm_r, mid_y);
    CHECK(mid_doc > W38LM_MID_MIN_LN && mid_doc < W38LM_MID_MAX_LN);
    CHECK(!note_fold_line_is_hidden(tab, mid_doc));

    /* Real mouse press on rendered minimap jumps tab->top_line cleanly */
    Rect er = app->anchors.editor_rect;
    i32 click_x = er.x + er.w - W38LM_MM_W / 2;
    i32 click_y = er.y + 3 + fld_th / 2;
    OS_Input clk = {0};
    clk.focused = 1;
    clk.mouse_in_window = 1;
    clk.mouse_x = click_x;
    clk.mouse_y = click_y;
    clk.btn_pressed[OS_MBTN_LEFT] = 1;
    clk.btn_down[OS_MBTN_LEFT] = 1;
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &clk, W38LM_T0 + 0.2);
    CHECK(tab->top_line > W38LM_MID_MIN_LN);
    CHECK(!note_fold_line_is_hidden(tab, tab->top_line));

    /* Release drag and unfold all -> minimap metrics restore full line count */
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &idle, W38LM_T0 + 0.3);
    note_fold_all(app, tab, 0);
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &idle, W38LM_T0 + 0.4);
    i64 restored_vis = 0;
    note_minimap_query_metrics_pub(app, tab, mm_r, &restored_vis, 0, 0, 0, 0);
    CHECK(restored_vis == raw_lines);

    os_mem_free(fb);
    w15_app_free(app);
}

/* ---- 2. Log Space-Separated Source Parsing & Severity Classification ---- */

static void test_w38_log_source_and_severity(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    Str log_in = STR(
        "2026-05-12T14:00:01Z DEBUG auth.jwt event=login user=alice\n"
        "2026-05-12T14:00:02Z ERROR db_pool connection refused\n"
        "2026-05-12T14:00:03Z INFO api-gateway latency_ms=12\n"
        "2026-05-12T14:00:04Z WARN auth event=retry count=2\n"
        "2026-05-12T14:00:05Z INFO Server started on port 8080\n"
        "2026-05-12T14:00:06Z ERROR [worker] disk full\n"
        "2026-05-12T14:00:07Z INFO legacy: hello world\n"
    );
    Str csv = STR_EMPTY;
    CHECK(note_log_to_csv(sc.arena, log_in, &csv));
    CHECK(str_find(csv, STR("2026-05-12T14:00:01Z,DEBUG,auth.jwt,event=login user=alice")) >= 0);
    CHECK(str_find(csv, STR("2026-05-12T14:00:02Z,ERROR,db_pool,connection refused")) >= 0);
    CHECK(str_find(csv, STR("2026-05-12T14:00:03Z,INFO,api-gateway,latency_ms=12")) >= 0);
    CHECK(str_find(csv, STR("2026-05-12T14:00:04Z,WARN,auth,event=retry count=2")) >= 0);
    CHECK(str_find(csv, STR("2026-05-12T14:00:05Z,INFO,,Server started on port 8080")) >= 0);
    CHECK(str_find(csv, STR("2026-05-12T14:00:06Z,ERROR,worker,disk full")) >= 0);
    CHECK(str_find(csv, STR("2026-05-12T14:00:07Z,INFO,legacy,hello world")) >= 0);
    scratch_end(sc);

    CHECK(note_log_classify_sev_pub(STR("FATAL")) == (u8)W38LM_SEV_ERR);
    CHECK(note_log_classify_sev_pub(STR("ERROR")) == (u8)W38LM_SEV_ERR);
    CHECK(note_log_classify_sev_pub(STR("crit")) == (u8)W38LM_SEV_ERR);
    CHECK(note_log_classify_sev_pub(STR("WARN")) == (u8)W38LM_SEV_WARN);
    CHECK(note_log_classify_sev_pub(STR("WARNING")) == (u8)W38LM_SEV_WARN);
    CHECK(note_log_classify_sev_pub(STR("INFO")) == (u8)W38LM_SEV_INFO);
    CHECK(note_log_classify_sev_pub(STR("DEBUG")) == (u8)W38LM_SEV_DEBUG);
    CHECK(note_log_classify_sev_pub(STR("TRACE")) == (u8)W38LM_SEV_DEBUG);
    CHECK(note_log_classify_sev_pub(STR("")) == (u8)W38LM_SEV_OTHER);
}

/* ---- 3. Log Severity Filter, Text Filter, Auto-Expand Message & Stacktrace Sort ---- */

static void test_w38_log_filter_expand_and_sort(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) {
        w15_app_free(app);
        return;
    }

    Str log_doc = STR(
        "2026-05-12T14:00:03Z INFO auth.jwt event=login ok\n"
        "2026-05-12T14:00:01Z ERROR app.core NullPointerException: missing session\n"
        "    at com.example.Core.handle(Core.java:88)\n"
        "Caused by: java.io.EOFException: unexpected eof\n"
        "    at com.example.Io.read(Io.java:12)\n"
        "2026-05-12T14:00:02Z WARN cache.lru watermark=85%\n"
        "2026-05-12T14:00:04Z DEBUG http.router matched=/health\n"
    );
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/app.log");
    tab->lang = SYN_LANG_LOG;
    tab->lang_manual = 1;
    doc_set_text_mem(&tab->doc, log_doc);
    CHECK(note_tab_set_view(app, tab, VIEW_TABLE));

    u32 *fb = (u32 *)os_mem_calloc((usize)W38LM_WIN_W * (usize)W38LM_WIN_H, sizeof(u32));
    CHECK(fb != 0);
    if (!fb) {
        w15_app_free(app);
        return;
    }

    OS_Input idle = {0};
    idle.focused = 1;
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &idle, W38LM_T0);

    NoteTableState *ts = tab->table;
    CHECK(ts != 0 && ts->col_count == 4);
    if (ts) {
        /* Message column auto-expands to use remaining viewport width */
        CHECK(ts->col_widths[3] >= W38LM_MSG_MIN_W);
    }

    /* All 7 data rows visible initially */
    CHECK(note_table_visible_data_rows(tab) == 7);

    /* Severity filter: ERR keeps ERROR row + its 3 attached stacktrace continuation rows */
    note_log_set_sev_mask_pub(tab, (u8)W38LM_SEV_ERR);
    CHECK(note_table_visible_data_rows(tab) == 4);

    /* ERR | WARN adds the WARN row */
    note_log_set_sev_mask_pub(tab, (u8)(W38LM_SEV_ERR | W38LM_SEV_WARN));
    CHECK(note_table_visible_data_rows(tab) == 5);

    /* Combine severity + text filter */
    note_table_set_row_filter(tab, STR("EOFException"));
    CHECK(note_table_visible_data_rows(tab) == 1);

    /* Clear filters -> all 7 data rows visible */
    note_table_set_row_filter(tab, STR_EMPTY);
    note_log_set_sev_mask_pub(tab, 0);
    CHECK(note_table_visible_data_rows(tab) == 7);

    /* Sort ascending by Timestamp (col 0): ERROR (14:00:01Z) + 3 stacktrace rows must stay glued at rows 1..4 */
    if (ts) {
        ts->ctx_col = table_col_h_from_idx0(0);
        CHECK(note_table_exec_cmd(app, CMD_TABLE_SORT_ASC, W38LM_T0 + 1.0));
        u8 lbuf[W38LM_LINE_CAP];
        Str r1 = str_make(lbuf, note_log_read_csv_line_pub(tab, 1, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r1, STR("14:00:01Z")) && str_contains_nocase(r1, STR("NullPointerException")));
        Str r2 = str_make(lbuf, note_log_read_csv_line_pub(tab, 2, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r2, STR("Core.handle")));
        Str r3 = str_make(lbuf, note_log_read_csv_line_pub(tab, 3, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r3, STR("EOFException")));
        Str r4 = str_make(lbuf, note_log_read_csv_line_pub(tab, 4, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r4, STR("Io.read")));
        Str r5 = str_make(lbuf, note_log_read_csv_line_pub(tab, 5, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r5, STR("14:00:02Z")) && str_contains_nocase(r5, STR("WARN")));

        /* Sort descending by Level (col 1): WARN -> INFO -> ERROR(+3 frames) -> DEBUG */
        ts->ctx_col = table_col_h_from_idx0(1);
        CHECK(note_table_exec_cmd(app, CMD_TABLE_SORT_DESC, W38LM_T0 + 2.0));
        r3 = str_make(lbuf, note_log_read_csv_line_pub(tab, 3, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r3, STR("ERROR")) && str_contains_nocase(r3, STR("NullPointerException")));
        r4 = str_make(lbuf, note_log_read_csv_line_pub(tab, 4, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r4, STR("Core.handle")));
        r5 = str_make(lbuf, note_log_read_csv_line_pub(tab, 5, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r5, STR("EOFException")));
        Str r6 = str_make(lbuf, note_log_read_csv_line_pub(tab, 6, lbuf, (isize)sizeof(lbuf)));
        CHECK(str_contains_nocase(r6, STR("Io.read")));
    }

    os_mem_free(fb);
    w15_app_free(app);
}

/* ---- 4. Log Ctrl+F Jump & Mode Pill / Status Clarity ---- */

static void test_w38_log_find_jump_and_mode_pill(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) {
        w15_app_free(app);
        return;
    }

    Arena src_a = arena_create(KB(32));
    StrBuf sb = sb_from_buf(arena_push_raw(&src_a, char, KB(16)), KB(16));
    for (i32 i = 0; i < W38LM_LOG_LINES; ++i) {
        if (i == W38LM_TARGET_LN) {
            sb_fmt(&sb, "2026-05-12T15:01:%02dZ ERROR auth.jwt TARGET_TOKEN_99 failed\n", i % 60);
        } else {
            sb_fmt(&sb, "2026-05-12T15:00:%02dZ INFO worker.pool heartbeat seq=%d\n", i % 60, i);
        }
    }

    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/service.log");
    tab->lang = SYN_LANG_LOG;
    tab->lang_manual = 1;
    tab->view_id = VIEW_RAW;
    tab->md_wysiwyg = 0;
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    arena_destroy(&src_a);

    /* Mode pill & toggle status clarity */
    note_doc_mode_sync(tab);
    CHECK(cstr_eq(note_tab_mode_pill_label(tab), "Plain"));

    note_app_toggle_md_wysiwyg(app);
    note_doc_mode_sync(tab);
    CHECK(tab->view_id == VIEW_TABLE);
    CHECK(cstr_eq(note_tab_mode_pill_label(tab), "Log Table"));
    CHECK(cstr_eq(app->status_msg, "Log Table: On"));

    note_app_toggle_md_wysiwyg(app);
    note_doc_mode_sync(tab);
    CHECK(tab->view_id == VIEW_RAW);
    CHECK(cstr_eq(app->status_msg, "Log Table: Off"));

    note_app_toggle_md_wysiwyg(app);
    CHECK(tab->view_id == VIEW_TABLE);

    u32 *fb = (u32 *)os_mem_calloc((usize)W38LM_WIN_W * (usize)W38LM_WIN_H, sizeof(u32));
    CHECK(fb != 0);
    if (!fb) {
        w15_app_free(app);
        return;
    }

    OS_Input idle = {0};
    idle.focused = 1;
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &idle, W38LM_T0);

    /* Ctrl+F find jump in .log table: jumps viewport and highlights matching cell */
    app->find_open = 1;
    textbox_set(&app->find_box, STR("TARGET_TOKEN_99"));
    i64 lo = 0, hi = 0;
    CHECK(doc_find_next(&tab->doc, STR("TARGET_TOKEN_99"), 0, 1, 0, &lo, &hi));
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = 1;
    w38lm_render(app, fb, W38LM_WIN_W, W38LM_WIN_H, &idle, W38LM_T0 + 0.1);

    NoteTableState *ts = tab->table;
    CHECK(ts != 0);
    if (ts) {
        CHECK(ts->cur_row == W38LM_TARGET_LN + 1);
        CHECK(ts->cur_col == 3);
        CHECK(ts->scroll_row >= W38LM_SCROLL_MIN);
    }

    /* Find match in Source column ("auth.jwt") maps to col 2 */
    CHECK(doc_find_next(&tab->doc, STR("auth.jwt"), 0, 1, 0, &lo, &hi));
    CHECK(note_table_sync_find_cursor(tab, lo));
    if (ts) {
        CHECK(ts->cur_row == W38LM_TARGET_LN + 1);
        CHECK(ts->cur_col == 2);
    }

    os_mem_free(fb);
    w15_app_free(app);
}

static void run_w38_log_minimap_tests(void) {
    test_w38_minimap_fold_aware();
    test_w38_log_source_and_severity();
    test_w38_log_filter_expand_and_sort();
    test_w38_log_find_jump_and_mode_pill();
}
