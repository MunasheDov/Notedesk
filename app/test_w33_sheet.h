#pragma once

/*
 * app/test_w33_sheet.h — Unit Tests for Wave 4B: Spreadsheet Power Polish
 * (Cell-Aware Find & CSV-Safe Replace, Style-Safe Sort & Structural Undo,
 * Multi-Cell Range Paste Fill, Formula Click-Ref & String Functions,
 * Quick Row Filter & Freeze Col A) (Pure C11).
 *
 * Included by app/test_core.c (wired in Gather 4).
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern b32  note_table_sync_find_cursor(NoteTab *tab, i64 match_off);
extern b32  note_table_replace_cell_safe(NoteTab *tab, i64 row, i32 col, Str new_val, f64 now_sec);
extern b32  note_table_paste_clipboard_sel(NoteApp *app, NoteTab *tab, NoteTableState *ts, Str clip, f64 now_sec);
extern b32  note_tbl_ux_try_insert_cell_ref(NoteApp *app, NoteTableState *ts, i64 row, i32 col, f64 now_sec);
extern b32  note_table_row_matches_filter(const NoteDoc *doc, i64 row, u8 delim, Str query);
extern void note_table_set_row_filter(NoteTab *tab, Str query);
extern i64  note_table_visible_data_rows(const NoteTab *tab);
extern void note_table_set_freeze_col0(NoteTab *tab, b32 freeze);
extern b32  note_table_get_freeze_col0(const NoteTab *tab);

enum {
    W33_LINE_CAP = 512,
    W33_EVAL_CAP = 128,
    W33_RED_RGB  = 0xF4CCCCu,
    W33_BLUE_RGB = 0xCFE2F3u,
    W33_GRN_RGB  = 0xD9EAD3u,
};

static Str w33_read_line(const NoteDoc *doc, i64 row, u8 *buf, isize cap) {
    i64 got = doc_read_line(doc, row, buf, cap - 1, 0, 0);
    if (got < 0) got = 0;
    buf[got] = 0;
    return str_make(buf, (isize)got);
}

static NoteApp *w33_make_csv_app(Str csv, NoteTab **out_tab, NoteTableState **out_ts) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return 0;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    if (tab) {
        tab->lang = SYN_LANG_CSV;
        tab->md_wysiwyg = 1;
        tab->view_id = VIEW_TABLE;
        doc_set_text_mem(&tab->doc, csv);
    }
    NoteTableState *ts = tab ? note_tab_ensure_table_state(tab) : 0;
    if (out_tab) *out_tab = tab;
    if (out_ts) *out_ts = ts;
    return app;
}

/* ---- 1. Cell-Aware Find Cursor Sync & CSV-Safe Replace ---- */

static void test_w33_find_cursor_and_safe_replace(void) {
    NoteTab *tab = 0;
    NoteTableState *ts = 0;
    Str csv = STR("Name,Tag,Notes\nfoo,bar,foo\n\"a,b\",foo,baz\n");
    NoteApp *app = w33_make_csv_app(csv, &tab, &ts);
    CHECK(app != 0 && tab != 0 && ts != 0);
    if (!app || !tab || !ts) {
        if (app) {
            note_app_shutdown(app);
            os_mem_free(app);
        }
        return;
    }

    /* Row 1: "foo,bar,foo" -> first "foo" at col 0, "bar" at col 1, second "foo" at col 2 */
    i64 lo = 0, hi = 0;
    CHECK(doc_find_next(&tab->doc, STR("foo"), 0, 1, 0, &lo, &hi));
    CHECK(note_table_sync_find_cursor(tab, lo));
    CHECK(ts->cur_row == 1 && ts->cur_col == 0);

    CHECK(doc_find_next(&tab->doc, STR("foo"), hi, 1, 0, &lo, &hi));
    CHECK(note_table_sync_find_cursor(tab, lo));
    CHECK(ts->cur_row == 1 && ts->cur_col == 2);

    /* Row 2: "\"a,b\",foo,baz" -> quoted comma stays col 0, "foo" maps to col 1 */
    i64 r2_start = doc_offset_from_line(&tab->doc, 2);
    CHECK(note_table_sync_find_cursor(tab, r2_start + 3));
    CHECK(ts->cur_row == 2 && ts->cur_col == 0);

    CHECK(doc_find_next(&tab->doc, STR("foo"), hi, 1, 0, &lo, &hi));
    CHECK(note_table_sync_find_cursor(tab, lo));
    CHECK(ts->cur_row == 2 && ts->cur_col == 1);

    /* CSV-safe replace: quotes delimiter, quotes & newlines, and invalidates layout_gen */
    ts->layout_gen = tab->doc.edit_gen + 1;
    CHECK(note_table_replace_cell_safe(tab, 1, 1, STR("x, \"y\""), 2.0));
    CHECK(ts->layout_gen == 0);
    u8 lbuf[W33_LINE_CAP];
    Str row1 = w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf));
    CHECK(str_eq(row1, STR("foo,\"x, \"\"y\"\"\",foo")));

    ts->layout_gen = tab->doc.edit_gen + 1;
    CHECK(note_table_replace_cell_safe(tab, 1, 2, STR("a\nb"), 3.0));
    CHECK(ts->layout_gen == 0);
    CHECK(note_tab_undo(tab));
    row1 = w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf));
    CHECK(str_eq(row1, STR("foo,\"x, \"\"y\"\"\",foo")));

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 2. Style-Safe Sort & Structural Shift Undo/Redo ---- */

static void test_w33_style_safe_sort_and_undo(void) {
    NoteTab *tab = 0;
    NoteTableState *ts = 0;
    Str csv = STR("Name,Score\nBob,30\nAlice,10\nCara,20\n");
    NoteApp *app = w33_make_csv_app(csv, &tab, &ts);
    CHECK(app != 0 && tab != 0 && ts != 0);
    if (!app || !tab || !ts) {
        if (app) {
            note_app_shutdown(app);
            os_mem_free(app);
        }
        return;
    }

    NoteSheetStyles *st = note_sheet_styles_ensure(tab);
    CHECK(st != 0);
    if (st) {
        NoteCellStyle red_bold = { (u32)W33_RED_RGB, 0u, (u16)(NCELL_F_HAS_BG | NCELL_F_BOLD), (u8)NCELL_ALIGN_AUTO, 0u };
        NoteCellStyle blue_fill = { (u32)W33_BLUE_RGB, 0u, (u16)NCELL_F_HAS_BG, (u8)NCELL_ALIGN_AUTO, 0u };
        NoteCellStyle grn_row = { (u32)W33_GRN_RGB, 0u, (u16)NCELL_F_HAS_BG, (u8)NCELL_ALIGN_AUTO, 0u };
        /* Bob is row 1 (red+bold), Alice is row 2 (blue), Cara is row 3 (green row style) */
        note_sheet_styles_set_cell(st, 1, 0, red_bold);
        note_sheet_styles_set_cell(st, 2, 0, blue_fill);
        note_sheet_styles_set_row_id(st, 3, note_sheet_styles_intern(st, grn_row));

        /* Sort ASC by col 1 (Score): row 1 = Alice(10), row 2 = Cara(20), row 3 = Bob(30) */
        ts->cur_col = 1;
        ts->ctx_col = table_col_h_from_idx0(1);
        CHECK(note_table_exec_cmd(app, CMD_TABLE_SORT_ASC, 5.0));

        u8 lbuf[W33_LINE_CAP];
        CHECK(str_eq(w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf)), STR("Alice,10")));
        CHECK(str_eq(w33_read_line(&tab->doc, 2, lbuf, (isize)sizeof(lbuf)), STR("Cara,20")));
        CHECK(str_eq(w33_read_line(&tab->doc, 3, lbuf, (isize)sizeof(lbuf)), STR("Bob,30")));

        NoteCellStyle cs = {0};
        CHECK(note_sheet_styles_get(st, 1, 0, &cs) && cs.bg_rgb == (u32)W33_BLUE_RGB);
        CHECK(note_sheet_styles_get(st, 2, 0, &cs) && cs.bg_rgb == (u32)W33_GRN_RGB);
        CHECK(note_sheet_styles_get(st, 3, 0, &cs) && cs.bg_rgb == (u32)W33_RED_RGB &&
              (cs.flags & (u16)NCELL_F_BOLD) != 0u);

        /* Single Undo restores BOTH text order AND pre-sort styles */
        CHECK(note_tab_undo(tab));
        CHECK(str_eq(w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf)), STR("Bob,30")));
        CHECK(str_eq(w33_read_line(&tab->doc, 2, lbuf, (isize)sizeof(lbuf)), STR("Alice,10")));
        CHECK(note_sheet_styles_get(st, 1, 0, &cs) && cs.bg_rgb == (u32)W33_RED_RGB &&
              (cs.flags & (u16)NCELL_F_BOLD) != 0u);
        CHECK(note_sheet_styles_get(st, 2, 0, &cs) && cs.bg_rgb == (u32)W33_BLUE_RGB);
        CHECK(note_sheet_styles_get(st, 3, 0, &cs) && cs.bg_rgb == (u32)W33_GRN_RGB);

        /* Single Redo re-applies BOTH sorted text AND permuted styles */
        CHECK(note_tab_redo(tab));
        CHECK(str_eq(w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf)), STR("Alice,10")));
        CHECK(note_sheet_styles_get(st, 1, 0, &cs) && cs.bg_rgb == (u32)W33_BLUE_RGB);
        CHECK(note_sheet_styles_get(st, 3, 0, &cs) && cs.bg_rgb == (u32)W33_RED_RGB);

        /* Delete styled row 1 (Alice) -> Undo restores Alice's text AND blue fill */
        ts->cur_row = ts->sel_anchor_row = 1;
        ts->ctx_row = 1;
        CHECK(note_table_exec_cmd(app, CMD_TABLE_DELETE_ROW, 6.0));
        CHECK(str_eq(w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf)), STR("Cara,20")));
        CHECK(note_sheet_styles_get(st, 2, 0, &cs) && cs.bg_rgb == (u32)W33_RED_RGB);

        CHECK(note_tab_undo(tab));
        CHECK(str_eq(w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf)), STR("Alice,10")));
        CHECK(note_sheet_styles_get(st, 1, 0, &cs) && cs.bg_rgb == (u32)W33_BLUE_RGB);
        CHECK(note_sheet_styles_get(st, 3, 0, &cs) && cs.bg_rgb == (u32)W33_RED_RGB);

        /* Insert col 0 -> styles shift right to col 1; Undo shifts styles back to col 0 */
        ts->cur_col = 0;
        ts->ctx_col = table_col_h_from_idx0(0);
        CHECK(note_table_exec_cmd(app, CMD_TABLE_INSERT_COL_LEFT, 6.5));
        CHECK(note_sheet_styles_get(st, 1, 1, &cs) && cs.bg_rgb == (u32)W33_BLUE_RGB);
        CHECK(note_sheet_styles_get(st, 3, 1, &cs) && cs.bg_rgb == (u32)W33_RED_RGB);
        CHECK(note_tab_undo(tab));
        CHECK(note_sheet_styles_get(st, 1, 0, &cs) && cs.bg_rgb == (u32)W33_BLUE_RGB);
        CHECK(note_sheet_styles_get(st, 3, 0, &cs) && cs.bg_rgb == (u32)W33_RED_RGB);
        CHECK(note_tab_redo(tab));
        CHECK(note_sheet_styles_get(st, 1, 1, &cs) && cs.bg_rgb == (u32)W33_BLUE_RGB);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 3. Multi-Cell Range Paste Fill & Click-to-Insert Cell Reference ---- */

static void test_w33_range_paste_and_click_ref(void) {
    NoteTab *tab = 0;
    NoteTableState *ts = 0;
    Str csv = STR("A,B,C\n1,2,3\n4,5,6\n7,8,9\n");
    NoteApp *app = w33_make_csv_app(csv, &tab, &ts);
    CHECK(app != 0 && tab != 0 && ts != 0);
    if (!app || !tab || !ts) {
        if (app) {
            note_app_shutdown(app);
            os_mem_free(app);
        }
        return;
    }

    /* Select 2x2 range (rows 1..2, cols 0..1) and paste single value "42" */
    ts->col_count = 3;
    ts->sel_anchor_row = 1;
    ts->sel_anchor_col = 0;
    ts->cur_row = 2;
    ts->cur_col = 1;
    CHECK(note_table_paste_clipboard_sel(app, tab, ts, STR("42"), 7.0));

    u8 lbuf[W33_LINE_CAP];
    CHECK(str_eq(w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf)), STR("42,42,3")));
    CHECK(str_eq(w33_read_line(&tab->doc, 2, lbuf, (isize)sizeof(lbuf)), STR("42,42,6")));
    CHECK(str_eq(w33_read_line(&tab->doc, 3, lbuf, (isize)sizeof(lbuf)), STR("7,8,9")));

    /* Single Undo restores all 4 cells atomically */
    CHECK(note_tab_undo(tab));
    CHECK(str_eq(w33_read_line(&tab->doc, 1, lbuf, (isize)sizeof(lbuf)), STR("1,2,3")));
    CHECK(str_eq(w33_read_line(&tab->doc, 2, lbuf, (isize)sizeof(lbuf)), STR("4,5,6")));

    /* Click-to-insert cell ref while editing formula starting with '=' */
    ts->editing = 1;
    ts->edit_row = 3;
    ts->edit_col = 2;
    textbox_set(&ts->edit_box, STR("=SUM("));
    CHECK(note_tbl_ux_try_insert_cell_ref(app, ts, 1, 1, 8.0));
    CHECK(ts->editing == 1);
    CHECK(str_eq(textbox_str(&ts->edit_box), STR("=SUM(B2")));

    /* After ':' inserts range end */
    CHECK(textbox_insert(&ts->edit_box, (const u8 *)":", 1));
    CHECK(note_tbl_ux_try_insert_cell_ref(app, ts, 2, 1, 8.1));
    CHECK(str_eq(textbox_str(&ts->edit_box), STR("=SUM(B2:B3")));

    /* After '&' inserts ref */
    textbox_set(&ts->edit_box, STR("=A2 & "));
    CHECK(note_tbl_ux_try_insert_cell_ref(app, ts, 1, 2, 8.2));
    CHECK(str_eq(textbox_str(&ts->edit_box), STR("=A2 & C2")));

    /* Inside quotes or non-formula text must NOT insert ref */
    textbox_set(&ts->edit_box, STR("=\"hello "));
    CHECK(note_tbl_ux_try_insert_cell_ref(app, ts, 1, 0, 8.3) == 0);
    textbox_set(&ts->edit_box, STR("plain text="));
    CHECK(note_tbl_ux_try_insert_cell_ref(app, ts, 1, 0, 8.4) == 0);

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 4. String Formula Functions & '&' Concatenation ---- */

static void test_w33_string_formulas(void) {
    NoteDoc d;
    doc_init(&d);
    doc_set_text_mem(&d, STR("World,Code,  hi   there  \nAlice,42,hello\n"));
    char buf[W33_EVAL_CAP];

    /* CONCAT, UPPER, LOWER, TRIM, LEN, LEFT, RIGHT, & */
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=CONCAT(\"Hi \", A1)"), buf, (isize)sizeof(buf)), STR("Hi World")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=UPPER(A1)"), buf, (isize)sizeof(buf)), STR("WORLD")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=LOWER(A1)"), buf, (isize)sizeof(buf)), STR("world")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=TRIM(C1)"), buf, (isize)sizeof(buf)), STR("hi there")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=LEN(A1)"), buf, (isize)sizeof(buf)), STR("5")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=LEN(A1) + 2"), buf, (isize)sizeof(buf)), STR("7")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=LEFT(A1, 3)"), buf, (isize)sizeof(buf)), STR("Wor")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=RIGHT(A1, 2)"), buf, (isize)sizeof(buf)), STR("ld")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=A1 & \"-\" & B1"), buf, (isize)sizeof(buf)), STR("World-Code")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=A2 & \"-\" & B2"), buf, (isize)sizeof(buf)), STR("Alice-42")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=UPPER(LEFT(C2, 3)) & \"!\""), buf, (isize)sizeof(buf)), STR("HEL!")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&d, ',', STR("=NO_SUCH_FN(A1)"), buf, (isize)sizeof(buf)), STR("#NAME?")));

    doc_free(&d);
}

/* ---- 5. Quick Row Filter & Freeze Col A ---- */

static void test_w33_row_filter_and_freeze(void) {
    NoteTab *tab = 0;
    NoteTableState *ts = 0;
    Str csv = STR("Name,City,Role\nAlice,Tokyo,Engineer\nBob,Paris,Designer\nCarol,tokyo,Manager");
    NoteApp *app = w33_make_csv_app(csv, &tab, &ts);
    CHECK(app != 0 && tab != 0 && ts != 0);
    if (!app || !tab || !ts) {
        if (app) {
            note_app_shutdown(app);
            os_mem_free(app);
        }
        return;
    }

    CHECK(note_table_row_matches_filter(&tab->doc, 1, ',', STR("TOKYO")) == 1);
    CHECK(note_table_row_matches_filter(&tab->doc, 2, ',', STR("TOKYO")) == 0);
    CHECK(note_table_row_matches_filter(&tab->doc, 3, ',', STR("TOKYO")) == 1);
    CHECK(note_table_row_matches_filter(&tab->doc, 2, ',', STR("design")) == 1);
    CHECK(note_table_row_matches_filter(&tab->doc, 2, ',', STR_EMPTY) == 1);

    /* Unfiltered: 3 data rows (header excluded) */
    CHECK(note_table_visible_data_rows(tab) == 3);

    /* Filter "tokyo": 2 matching data rows (non-destructive: doc still has 4 lines) */
    note_table_set_row_filter(tab, STR("tokyo"));
    CHECK(note_table_visible_data_rows(tab) == 2);
    CHECK(doc_total_lines(&tab->doc) == 4);

    /* Clear filter: restores all 3 data rows */
    note_table_set_row_filter(tab, STR_EMPTY);
    CHECK(note_table_visible_data_rows(tab) == 3);

    /* Freeze Col A toggle */
    CHECK(note_table_get_freeze_col0(tab) == 0);
    note_table_set_freeze_col0(tab, 1);
    CHECK(note_table_get_freeze_col0(tab) == 1);
    note_table_set_freeze_col0(tab, 0);
    CHECK(note_table_get_freeze_col0(tab) == 0);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w33_sheet_tests(void) {
    test_w33_find_cursor_and_safe_replace();
    test_w33_style_safe_sort_and_undo();
    test_w33_range_paste_and_click_ref();
    test_w33_string_formulas();
    test_w33_row_filter_and_freeze();
}
