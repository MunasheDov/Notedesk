#pragma once

/*
 * app/test_w39_sheets.h — Wave 39 Spreadsheet & CSV Table regression tests:
 *  1. Formula memo cache raw_hash isolation (multi-subexpression string formulas).
 *  2. Circular string formula detection (#CIRC!).
 *  3. Percent cell evaluation in SUM / SUMIF.
 *  4. Single-cell CSV copy/paste with commas preserving adjacent columns + multi-cell round-trip.
 */

static void run_w39_sheets_tests(void) {
    Arena a = arena_create(MB(2));
    NoteDoc doc;
    doc_init(&doc);
    char buf[128];

    /* 1. Multi-subexpression string formula memo cache isolation */
    {
        doc_set_text_mem(&doc, STR("expr,val\n\"=(1+1)\",x\n"));
        Str r = note_sheet_eval_cell_at_pub(&doc, ',',
                    STR("=\"A=\" & (1+1) & \", B=\" & (2+3)"), 1, 0, 1,
                    buf, (isize)sizeof(buf));
        CHECK(str_eq(r, STR("A=2, B=5")));
        /* Evaluating a second formula at the same (row, col) must not collide. */
        Str r2 = note_sheet_eval_cell_at_pub(&doc, ',',
                     STR("=\"C=\" & (10+5) & \", D=\" & (4*4)"), 1, 0, 1,
                     buf, (isize)sizeof(buf));
        CHECK(str_eq(r2, STR("C=15, D=16")));
    }

    /* 2. Circular string formula detection (#CIRC!) */
    {
        doc_set_text_mem(&doc, STR("=B1 & \"x\",=A1 & \"y\"\n"));
        Str r1 = note_sheet_eval_cell_at_pub(&doc, ',', STR("=B1 & \"x\""), 0, 0, 0,
                                             buf, (isize)sizeof(buf));
        CHECK(str_eq(r1, STR("#CIRC!")));
        Str r2 = note_sheet_eval_cell_at_pub(&doc, ',', STR("=A1 & \"y\""), 0, 1, 0,
                                             buf, (isize)sizeof(buf));
        CHECK(str_eq(r2, STR("#CIRC!")));
    }

    /* 3. Percent cell evaluation in range & conditional aggregates */
    {
        doc_set_text_mem(&doc, STR("Pct,Label\n50.0%,a\n25%,a\n10%,b\n"));
        Str sum_r = note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM(A2:A4)*200"), 4, 0, 1,
                                                buf, (isize)sizeof(buf));
        CHECK(str_eq(sum_r, STR("170")));
        Str sumif_r = note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUMIF(B2:B4, \"a\", A2:A4)*200"), 4, 1, 1,
                                                  buf, (isize)sizeof(buf));
        CHECK(str_eq(sumif_r, STR("150")));
    }

    /* 4. Single-cell CSV copy/paste with commas preserves adjacent column B */
    {
        doc_set_text_mem(&doc, STR("A,B\n\"$1,200.00\",keep1\n\"Hello, World\",keep2\n"));
        Str c1 = note_tbl_copy_range(&a, &doc, ',', 1, 0, 1, 0);
        CHECK(str_eq(c1, STR("$1,200.00")));
        CHECK(note_tbl_paste_range(&doc, ',', 2, 0, c1, 5.0));
        u8 lb[256];
        i64 ll = doc_read_line(&doc, 2, lb, (i64)sizeof(lb), 0, 0);
        NoteTblCell cells[8];
        u8 tb[256];
        i32 nc = note_tbl_parse_row(str_make(lb, (isize)ll), ',', cells, 8, tb, 256, 0);
        CHECK(nc == 2);
        CHECK(str_eq(str_make(tb + cells[0].text_off, cells[0].text_len), STR("$1,200.00")));
        CHECK(str_eq(str_make(tb + cells[1].text_off, cells[1].text_len), STR("keep2")));

        Str c2 = note_tbl_copy_range(&a, &doc, ',', 1, 0, 2, 1);
        CHECK(note_tbl_paste_range(&doc, ',', 1, 0, c2, 6.0));
        ll = doc_read_line(&doc, 1, lb, (i64)sizeof(lb), 0, 0);
        nc = note_tbl_parse_row(str_make(lb, (isize)ll), ',', cells, 8, tb, 256, 0);
        CHECK(nc == 2);
        CHECK(str_eq(str_make(tb + cells[1].text_off, cells[1].text_len), STR("keep1")));
    }

    doc_free(&doc);
    arena_destroy(&a);
}
