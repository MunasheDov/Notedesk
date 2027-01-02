/* Wave 36 Spreadsheet unit tests: #CIRC! cycle detection, formula-aware sort with summary footer
 * pinning, relative row reference rewriting, undo fidelity, and Cond toggle helper. */
#pragma once

#include "app/note_sheet_style.h"
#include "app/note_table_ops.h"

extern b32 note_sheet_cond_toggle_active(NoteApp *app, NoteTab *tab);

enum {
    W36_OUT_CAP  = 64,
    W36_LINE_CAP = 256,
    W36_SALES_DATA_ROWS = 6,
    W36_SALES_TOTAL_ROW = 7,
    W36_COL_SKU   = 0,
    W36_COL_UNITS = 2,
    W36_COL_PRICE = 3,
    W36_COL_REV   = 4,
};

static b32 w36_line_eq(const NoteDoc *doc, i64 row, Str want) {
    u8 buf[W36_LINE_CAP];
    i64 got = doc_read_line(doc, row, buf, (i64)sizeof(buf), 0, 0);
    return (got == (i64)want.len && str_eq(str_make(buf, (isize)got), want)) ? 1 : 0;
}

static Str w36_eval_rc(const NoteDoc *doc, i64 row, i32 col, Str formula, char *out, isize cap) {
    return note_sheet_eval_cell_at_pub(doc, ',', formula, row, col, 1, out, cap);
}

static void test_w36_sheet_circ_detection(void) {
    /* 1. Direct self-reference (=A2) -> #CIRC! */
    NoteDoc doc;
    doc_init(&doc);
    doc_set_text_mem(&doc, STR("A,B,C\n=A2,10,20\n"));
    char out[W36_OUT_CAP];
    CHECK(str_eq(w36_eval_rc(&doc, 1, 0, STR("=A2"), out, (isize)sizeof(out)), STR("#CIRC!")));
    CHECK(str_eq(w36_eval_rc(&doc, 1, 0, STR("=A2+5"), out, (isize)sizeof(out)), STR("#CIRC!")));
    doc_free(&doc);

    /* 2. Range self-ref (=SUM(C2:C7) placed in C2) -> #CIRC! (NOT 2547!) and downstream E2 -> #CIRC! */
    doc_init(&doc);
    static const char kRangeSelfCsv[] =
        "SKU,Product,Units,Price,Revenue\n"
        "ND-104,4K Studio Monitor Arm,=SUM(C2:C7),249.99,=C2*D2\n"
        "ND-101,Mechanical Keycap Set,42,39.50,=C3*D3\n"
        "ND-102,Ergonomic Desk Mat,85,24.00,=C4*D4\n"
        "ND-103,USB-C Dock Pro,19,189.99,=C5*D5\n"
        "ND-105,Braided Display Cable,110,14.75,=C6*D6\n"
        "ND-106,Noise-Isolating Headset,27,129.00,=C7*D7\n"
        "TOTAL,,=SUM(C2:C7),,=SUM(E2:E7)\n";
    doc_set_text_mem(&doc, str_from_cstr(kRangeSelfCsv));

    /* C2 self-referential range -> #CIRC! */
    Str c2 = w36_eval_rc(&doc, 1, W36_COL_UNITS, STR("=SUM(C2:C7)"), out, (isize)sizeof(out));
    CHECK(str_eq(c2, STR("#CIRC!")));
    /* Downstream E2 (=C2*D2) referencing circular C2 propagates #CIRC! (NOT 0 / $0.00) */
    Str e2 = w36_eval_rc(&doc, 1, W36_COL_REV, STR("=C2*D2"), out, (isize)sizeof(out));
    CHECK(str_eq(e2, STR("#CIRC!")));
    /* Downstream aggregates over circular cells propagate #CIRC! */
    CHECK(str_eq(w36_eval_rc(&doc, W36_SALES_TOTAL_ROW, W36_COL_UNITS, STR("=SUM(C2:C7)"), out, (isize)sizeof(out)), STR("#CIRC!")));
    CHECK(str_eq(w36_eval_rc(&doc, W36_SALES_TOTAL_ROW, W36_COL_REV, STR("=SUM(E2:E7)"), out, (isize)sizeof(out)), STR("#CIRC!")));
    CHECK(str_eq(w36_eval_rc(&doc, W36_SALES_TOTAL_ROW, W36_COL_PRICE, STR("=AVERAGE(C2:C7)"), out, (isize)sizeof(out)), STR("#CIRC!")));
    /* Unrelated healthy formula row stays exact */
    CHECK(str_eq(w36_eval_rc(&doc, 2, W36_COL_REV, STR("=C3*D3"), out, (isize)sizeof(out)), STR("1659")));
    doc_free(&doc);

    /* 3. Indirect 2-cell cycle (A2=B2+1, B2=A2+1) + downstream cell evaluated BEFORE cycle cells */
    doc_init(&doc);
    doc_set_text_mem(&doc, STR("A,B,C,D\n=B2+1,=A2+1,5,=A2*10\n"));
    /* Evaluate downstream D2 FIRST before A2/B2 are cached */
    CHECK(str_eq(w36_eval_rc(&doc, 1, 3, STR("=A2*10"), out, (isize)sizeof(out)), STR("#CIRC!")));
    CHECK(str_eq(w36_eval_rc(&doc, 1, 0, STR("=B2+1"), out, (isize)sizeof(out)), STR("#CIRC!")));
    CHECK(str_eq(w36_eval_rc(&doc, 1, 1, STR("=A2+1"), out, (isize)sizeof(out)), STR("#CIRC!")));
    /* Re-evaluate D2 from memoized cycle state */
    CHECK(str_eq(w36_eval_rc(&doc, 1, 3, STR("=A2*10"), out, (isize)sizeof(out)), STR("#CIRC!")));
    /* IFERROR does not swallow #CIRC! */
    CHECK(str_eq(w36_eval_rc(&doc, 1, 2, STR("=IFERROR(A2, 0)"), out, (isize)sizeof(out)), STR("#CIRC!")));
    doc_free(&doc);

    /* 4. Indirect 3-cell cycle (A2->B2->C2->A2) */
    doc_init(&doc);
    doc_set_text_mem(&doc, STR("A,B,C\n=B2+1,=C2+1,=A2+1\n"));
    CHECK(str_eq(w36_eval_rc(&doc, 1, 0, STR("=B2+1"), out, (isize)sizeof(out)), STR("#CIRC!")));
    CHECK(str_eq(w36_eval_rc(&doc, 1, 1, STR("=C2+1"), out, (isize)sizeof(out)), STR("#CIRC!")));
    CHECK(str_eq(w36_eval_rc(&doc, 1, 2, STR("=A2+1"), out, (isize)sizeof(out)), STR("#CIRC!")));
    doc_free(&doc);

    /* 5. Non-circular whole-column ref (=SUM(C:C)) in TOTAL row still skips self cleanly */
    doc_init(&doc);
    doc_set_text_mem(&doc, STR("SKU,Product,Units\nA,X,42\nB,Y,85\nTOTAL,,=SUM(C:C)\n"));
    CHECK(str_eq(w36_eval_rc(&doc, 3, W36_COL_UNITS, STR("=SUM(C:C)"), out, (isize)sizeof(out)), STR("127")));
    doc_free(&doc);
}

static void test_w36_sheet_formula_sort(void) {
    static const char kSalesCsv[] =
        "SKU,Product,Units,Price,Revenue\n"
        "ND-101,Mechanical Keycap Set,42,39.50,=C2*D2\n"
        "ND-102,Ergonomic Desk Mat,85,24.00,=C3*D3\n"
        "ND-103,USB-C Dock Pro,19,189.99,=C4*D4\n"
        "ND-104,4K Studio Monitor Arm,12,249.99,=C5*D5\n"
        "ND-105,Braided Display Cable,110,14.75,=C6*D6\n"
        "ND-106,Noise-Isolating Headset,27,129.00,=C7*D7\n"
        "TOTAL,,=SUM(C2:C7),,=SUM(E2:E7)\n";

    NoteDoc doc;
    doc_init(&doc);
    doc_set_text_mem(&doc, str_from_cstr(kSalesCsv));

    isize *perm = 0;
    isize sort_cnt = 0, start_row = 0;
    NoteTblSortStatus st = note_tbl_sort_by_col_perm(&doc, ',', W36_COL_UNITS, 1, 1, 1.0,
                                                     &perm, &sort_cnt, &start_row);
    CHECK(st == NOTE_TBL_SORT_CHANGED);
    CHECK(start_row == 1);
    CHECK(sort_cnt == W36_SALES_DATA_ROWS);
    os_mem_free(perm);

    /* Header and TOTAL summary row stay pinned at row 1 and row 8 */
    CHECK(w36_line_eq(&doc, 0, STR("SKU,Product,Units,Price,Revenue")));
    CHECK(w36_line_eq(&doc, 1, STR("ND-105,Braided Display Cable,110,14.75,=C2*D2")));
    CHECK(w36_line_eq(&doc, 2, STR("ND-102,Ergonomic Desk Mat,85,24.00,=C3*D3")));
    CHECK(w36_line_eq(&doc, 3, STR("ND-101,Mechanical Keycap Set,42,39.50,=C4*D4")));
    CHECK(w36_line_eq(&doc, 4, STR("ND-106,Noise-Isolating Headset,27,129.00,=C5*D5")));
    CHECK(w36_line_eq(&doc, 5, STR("ND-103,USB-C Dock Pro,19,189.99,=C6*D6")));
    CHECK(w36_line_eq(&doc, 6, STR("ND-104,4K Studio Monitor Arm,12,249.99,=C7*D7")));
    CHECK(w36_line_eq(&doc, W36_SALES_TOTAL_ROW, STR("TOTAL,,=SUM(C2:C7),,=SUM(E2:E7)")));

    /* Every moved row's formula evaluates to exact Units * Price */
    char out[W36_OUT_CAP];
    CHECK(str_eq(w36_eval_rc(&doc, 1, W36_COL_REV, STR("=C2*D2"), out, (isize)sizeof(out)), STR("1622.5")));
    CHECK(str_eq(w36_eval_rc(&doc, 2, W36_COL_REV, STR("=C3*D3"), out, (isize)sizeof(out)), STR("2040")));
    CHECK(str_eq(w36_eval_rc(&doc, 3, W36_COL_REV, STR("=C4*D4"), out, (isize)sizeof(out)), STR("1659")));
    CHECK(str_eq(w36_eval_rc(&doc, 4, W36_COL_REV, STR("=C5*D5"), out, (isize)sizeof(out)), STR("3483")));
    CHECK(str_eq(w36_eval_rc(&doc, 5, W36_COL_REV, STR("=C6*D6"), out, (isize)sizeof(out)), STR("3609.81")));
    CHECK(str_eq(w36_eval_rc(&doc, 6, W36_COL_REV, STR("=C7*D7"), out, (isize)sizeof(out)), STR("2999.88")));

    /* TOTAL row formulas remain exact: 295 and 15414.19 */
    CHECK(str_eq(w36_eval_rc(&doc, W36_SALES_TOTAL_ROW, W36_COL_UNITS, STR("=SUM(C2:C7)"), out, (isize)sizeof(out)), STR("295")));
    CHECK(str_eq(w36_eval_rc(&doc, W36_SALES_TOTAL_ROW, W36_COL_REV, STR("=SUM(E2:E7)"), out, (isize)sizeof(out)), STR("15414.19")));

    /* Single-step Undo restores exact pre-sort order & original formulas */
    CHECK(note_doc_undo(&doc));
    CHECK(w36_line_eq(&doc, 1, STR("ND-101,Mechanical Keycap Set,42,39.50,=C2*D2")));
    CHECK(w36_line_eq(&doc, 5, STR("ND-105,Braided Display Cable,110,14.75,=C6*D6")));
    CHECK(w36_line_eq(&doc, W36_SALES_TOTAL_ROW, STR("TOTAL,,=SUM(C2:C7),,=SUM(E2:E7)")));

    /* Sorting by formula column Revenue (desc) sorts by evaluated values and pins TOTAL */
    st = note_tbl_sort_by_col_perm(&doc, ',', W36_COL_REV, 1, 1, 2.0, 0, 0, 0);
    CHECK(st == NOTE_TBL_SORT_CHANGED);
    CHECK(w36_line_eq(&doc, 1, STR("ND-103,USB-C Dock Pro,19,189.99,=C2*D2")));
    CHECK(w36_line_eq(&doc, 2, STR("ND-106,Noise-Isolating Headset,27,129.00,=C3*D3")));
    CHECK(w36_line_eq(&doc, 6, STR("ND-105,Braided Display Cable,110,14.75,=C7*D7")));
    CHECK(w36_line_eq(&doc, W36_SALES_TOTAL_ROW, STR("TOTAL,,=SUM(C2:C7),,=SUM(E2:E7)")));
    doc_free(&doc);

    /* Absolute row refs ($C$2, C$2) stay unchanged and multi-row ranges (B2:B4) stay intact */
    doc_init(&doc);
    static const char kAbsRangeCsv[] =
        "Item,Val,Share,Fixed\n"
        "Low,10,=B2/SUM(B2:B4),=B2+$B$2+B$2\n"
        "High,30,=B3/SUM(B2:B4),=B3+$B$2+B$2\n"
        "Mid,20,=B4/SUM(B2:B4),=B4+$B$2+B$2\n"
        ",=SUM(B2:B4),=AVERAGE(B2:B4),\n";
    doc_set_text_mem(&doc, str_from_cstr(kAbsRangeCsv));
    st = note_tbl_sort_by_col_perm(&doc, ',', 1, 1, 1, 3.0, 0, 0, 0);
    CHECK(st == NOTE_TBL_SORT_CHANGED);
    CHECK(w36_line_eq(&doc, 1, STR("High,30,=B2/SUM(B2:B4),=B2+$B$2+B$2")));
    CHECK(w36_line_eq(&doc, 2, STR("Mid,20,=B3/SUM(B2:B4),=B3+$B$2+B$2")));
    CHECK(w36_line_eq(&doc, 3, STR("Low,10,=B4/SUM(B2:B4),=B4+$B$2+B$2")));
    /* Unlabeled vertical-aggregate footer row stays pinned at row 5 */
    CHECK(w36_line_eq(&doc, 4, STR(",=SUM(B2:B4),=AVERAGE(B2:B4),")));
    doc_free(&doc);
}

static void test_w36_sheet_cond_toggle(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        /* Plain text tab rejects Cond toggle cleanly */
        tab->lang = SYN_LANG_PLAIN;
        CHECK(!note_sheet_cond_toggle_active(app, tab));

        /* CSV tab opens and closes Conditional Coloring popover */
        tab->lang = SYN_LANG_CSV;
        doc_set_text_mem(&tab->doc, STR("A,B\n1,2\n3,4\n"));
        CHECK(note_sheet_cond_toggle_active(app, tab));
        NoteSheetStyles *st = note_sheet_styles_active(tab);
        CHECK(st != 0 && st->color_menu == NSH_MENU_COND);
        CHECK(note_sheet_cond_toggle_active(app, tab));
        CHECK(st != 0 && st->color_menu == NSH_MENU_NONE);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w36_sheet_tests(void) {
    test_w36_sheet_circ_detection();
    test_w36_sheet_formula_sort();
    test_w36_sheet_cond_toggle();
}
