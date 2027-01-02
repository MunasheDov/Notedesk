#pragma once

/*
 * app/test_w37_xform_fold.h — Unit Tests for Wave 37 Lane 2:
 *   1. Numeric sort with negative numbers, decimals & natural tie-break (Bug #3)
 *   2. Acronym-aware snake_case / kebab-case transforms (Bug #11)
 *   3. Spreadsheet direct text cell refs (=A2, chained, headers, IF, arithmetic) (Bug #10)
 *   4. Large-file folding cap (>4096 blocks, line 75k+) & Fold All/Unfold All status (Bug #12a)
 *   5. Fold '...' pill clamping inside text_r away from Minimap (Bug #12b)
 *
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern Rect note_v3_fold_pill_clamp_pub(Rect pr, Rect bounds, f32 dpi);

enum {
    W37_BUF_CAP         = 256,
    W37X_WIN_W           = 960,
    W37X_WIN_H           = 600,
    W37_LARGE_FN_COUNT  = 26000,
    W37_LARGE_CHK_LINE  = 75000,
    W37_OLD_FOLD_CAP    = 4096,
    W37_NEW_FOLD_CAP    = 32768,
    W37_FN_LINE_STRIDE  = 3,
    W37_FN_BYTES_EST    = 36,
    W37_TEXT_X          = 60,
    W37_TEXT_Y          = 40,
    W37_TEXT_W          = 600,
    W37_TEXT_H          = 400,
    W37_PILL_W          = 24,
    W37_PILL_H          = 16,
    W37_PILL_SHORT_X    = 180,
    W37_PILL_EDGE_X     = 650,
    W37_PILL_OVER_X     = 740,
    W37_PILL_Y          = 50,
    W37_SHEET_ROW_1     = 1,
    W37_SHEET_ROW_2     = 2,
    W37_SHEET_COL_REF   = 2,
    W37_SHEET_COL_CHAIN = 3,
    W37_SHEET_COL_MATH  = 4,
    W37_CASE_CAMEL      = 0,
    W37_CASE_SNAKE      = 1,
    W37_CASE_KEBAB      = 2,
};

static const f64 W37X_T0  = 10.0;
static const f64 W37_T1  = 11.0;
static const f32 W37_DPI = 1.0f;

static void w37_check_doc_eq(const NoteDoc *d, Str expected) {
    u8 buf[W37_BUF_CAP];
    CHECK(d->total_bytes == (i64)expected.len);
    if (d->total_bytes == (i64)expected.len && expected.len < (isize)sizeof(buf)) {
        i64 n = doc_read_bytes(d, 0, buf, d->total_bytes);
        CHECK(n == (i64)expected.len && mem_cmp(buf, expected.data, (usize)expected.len) == 0);
    }
}

static void test_w37_numeric_sort(void) {
    /* Signed negatives and decimals */
    NoteDoc d;
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("42\n-5\n3.5\n100\n-50\n3.14\n0\n2\n9\n15"), W37X_T0, 0));
    CHECK(doc_sort_lines_ex(&d, 0, 0, 1, W37_T1));
    w37_check_doc_eq(&d, STR("-50\n-5\n0\n2\n3.14\n3.5\n9\n15\n42\n100"));
    doc_free(&d);

    /* Leading whitespace, plus sign, leading-dot and trailing-dot decimals */
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("  3.\n+10\n.5\n-0.25\n  -10"), W37X_T0, 0));
    CHECK(doc_sort_lines_ex(&d, 0, 0, 1, W37_T1));
    w37_check_doc_eq(&d, STR("  -10\n-0.25\n.5\n  3.\n+10"));
    doc_free(&d);

    /* Descending numeric sort */
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("3.14\n-5\n3.5\n-50"), W37X_T0, 0));
    CHECK(doc_sort_lines_ex(&d, 1, 0, 1, W37_T1));
    w37_check_doc_eq(&d, STR("3.5\n3.14\n-5\n-50"));
    doc_free(&d);

    /* Equal-number case-insensitive tie-break */
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("5 banana\n5 Apple\n-1 zebra\n-1 ant"), W37X_T0, 0));
    CHECK(doc_sort_lines_ex(&d, 0, 0, 1, W37_T1));
    w37_check_doc_eq(&d, STR("-1 ant\n-1 zebra\n5 Apple\n5 banana"));
    doc_free(&d);

    /* Non-numeric natural fallback preserved */
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("item10\nitem2\nItem1"), W37X_T0, 0));
    CHECK(doc_sort_lines_ex(&d, 0, 1, 1, W37_T1));
    w37_check_doc_eq(&d, STR("Item1\nitem2\nitem10"));
    doc_free(&d);
}

static void w37_check_ident_case(Str in_s, i32 mode, Str exp_s, b32 exp_changed) {
    NoteDoc d;
    doc_init(&d);
    CHECK(doc_insert_text(&d, in_s, W37X_T0, 0));
    doc_move_cursor(&d, 1, 0);
    CHECK(doc_transform_ident_case(&d, mode, W37_T1) == exp_changed);
    w37_check_doc_eq(&d, exp_s);
    doc_free(&d);
}

static void test_w37_acronym_ident_case(void) {
    w37_check_ident_case(STR("HTTPServerResponse"), W37_CASE_SNAKE, STR("http_server_response"), 1);
    w37_check_ident_case(STR("HTTPServerResponse"), W37_CASE_KEBAB, STR("http-server-response"), 1);
    w37_check_ident_case(STR("XMLHttpRequest"), W37_CASE_SNAKE, STR("xml_http_request"), 1);
    w37_check_ident_case(STR("XMLHttpRequest"), W37_CASE_KEBAB, STR("xml-http-request"), 1);
    w37_check_ident_case(STR("getHTTPResponse"), W37_CASE_SNAKE, STR("get_http_response"), 1);
    w37_check_ident_case(STR("HTML5Parser"), W37_CASE_SNAKE, STR("html5_parser"), 1);
    w37_check_ident_case(STR("myVar"), W37_CASE_SNAKE, STR("my_var"), 1);
    w37_check_ident_case(STR("user_profile"), W37_CASE_SNAKE, STR("user_profile"), 0);
    w37_check_ident_case(STR("FOO_BAR"), W37_CASE_SNAKE, STR("foo_bar"), 1);
    w37_check_ident_case(STR("FOO_BAR"), W37_CASE_KEBAB, STR("foo-bar"), 1);
    w37_check_ident_case(STR("http_server_response"), W37_CASE_CAMEL, STR("httpServerResponse"), 1);
}

static void test_w37_sheet_text_ref(void) {
    NoteDoc d;
    doc_init(&d);
    static const char kCsv[] =
        "Name,Val,Ref,Chain,Math,Empty\n"
        "hello,10,=A2,=C2,=A2+1,\n"
        "\"unclosed quote,2,3\",25,=A3,world,=SUM(A2:B3),\n";
    CHECK(doc_insert_text(&d, str_make((const u8 *)kCsv, (isize)sizeof(kCsv) - 1), W37X_T0, 0));

    char buf[W37_BUF_CAP];
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=A2"), W37_SHEET_ROW_1, W37_SHEET_COL_REF,
                                             1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=C2"), W37_SHEET_ROW_1, W37_SHEET_COL_CHAIN,
                                             1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=A3"), W37_SHEET_ROW_2, W37_SHEET_COL_REF,
                                             1, buf, (isize)sizeof(buf)), STR("unclosed quote,2,3")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=[Name]"), W37_SHEET_ROW_1, W37_SHEET_COL_REF,
                                             1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=Name"), W37_SHEET_ROW_1, W37_SHEET_COL_REF,
                                             1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=(A2)"), W37_SHEET_ROW_1, W37_SHEET_COL_REF,
                                             1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=IF(1, A2, \"no\")"), W37_SHEET_ROW_1,
                                             W37_SHEET_COL_REF, 1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=IF(0, \"no\", A2)"), W37_SHEET_ROW_1,
                                             W37_SHEET_COL_REF, 1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=IFERROR(A2, \"fb\")"), W37_SHEET_ROW_1,
                                             W37_SHEET_COL_REF, 1, buf, (isize)sizeof(buf)), STR("hello")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=IFERROR(1/0, A2)"), W37_SHEET_ROW_1,
                                             W37_SHEET_COL_REF, 1, buf, (isize)sizeof(buf)), STR("hello")));

    /* Numeric arithmetic, aggregates, empty cells, and numeric/string IF stay intact */
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=A2+1"), W37_SHEET_ROW_1, W37_SHEET_COL_MATH,
                                             1, buf, (isize)sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=1+A2"), W37_SHEET_ROW_1, W37_SHEET_COL_MATH,
                                             1, buf, (isize)sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=SUM(A2:B3)"), W37_SHEET_ROW_2,
                                             W37_SHEET_COL_MATH, 1, buf, (isize)sizeof(buf)), STR("35")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=B2"), W37_SHEET_ROW_1, W37_SHEET_COL_REF,
                                             1, buf, (isize)sizeof(buf)), STR("10")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=F2"), W37_SHEET_ROW_1, W37_SHEET_COL_REF,
                                             1, buf, (isize)sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=IF(B2>=10, \"Pass\", \"Fail\")"),
                                             W37_SHEET_ROW_1, W37_SHEET_COL_REF, 1, buf,
                                             (isize)sizeof(buf)), STR("Pass")));
    doc_free(&d);

    /* Circular reference still produces #CIRC! */
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("=B1,=A1\n"), W37X_T0, 0));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&d, ',', STR("=B1"), 0, 0, 0, buf, (isize)sizeof(buf)),
                 STR("#CIRC!")));
    doc_free(&d);
}

static void test_w37_large_file_fold(void) {
    CHECK((i32)NOTE_FOLD_MAX_REGIONS == (i32)W37_NEW_FOLD_CAP);

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) {
        w15_app_free(app);
        return;
    }
    tab->lang = SYN_LANG_C;
    tab->lang_manual = 1;

    isize cap = (isize)W37_LARGE_FN_COUNT * (isize)W37_FN_BYTES_EST + W37_BUF_CAP;
    char *src = (char *)os_mem_alloc((usize)cap);
    CHECK(src != 0);
    if (src) {
        StrBuf sb = sb_from_buf(src, cap);
        for (i32 i = 0; i < W37_LARGE_FN_COUNT; ++i) {
            sb_fmt(&sb, "void f%d(void) {\n  return;\n}\n", i);
        }
        CHECK(doc_insert_text(&tab->doc, str_make((const u8 *)sb.buf, sb.len), W37X_T0, 0));
        os_mem_free(src);

        note_fold_all(app, tab, 1);
        const NoteTabV3Ext *ext = note_tab_v3_get(tab);
        CHECK(ext != 0);
        if (ext) {
            CHECK(ext->fold.count > W37_OLD_FOLD_CAP);
            CHECK(ext->fold.count == W37_LARGE_FN_COUNT);
            CHECK(ext->fold.any_collapsed == 1);
        }
        /* Line 75,000 is the start of function 25,000 (75000 / 3) */
        CHECK((W37_LARGE_CHK_LINE % W37_FN_LINE_STRIDE) == 0);
        CHECK(note_fold_line_is_hidden(tab, W37_LARGE_CHK_LINE + 1) == 1);
        CHECK(note_fold_line_is_hidden(tab, W37_LARGE_CHK_LINE) == 0);
        CHECK(cstr_eq(app->status_msg, "Folded 26000 blocks"));

        note_fold_all(app, tab, 0);
        CHECK(note_fold_line_is_hidden(tab, W37_LARGE_CHK_LINE + 1) == 0);
        CHECK(cstr_eq(app->status_msg, "Unfolded all blocks"));
    }

    w15_app_free(app);
}

static void test_w37_fold_pill_clip(void) {
    Rect text_r = rect_make(W37_TEXT_X, W37_TEXT_Y, W37_TEXT_W, W37_TEXT_H);
    i32 text_r_right = text_r.x + text_r.w;

    /* Short line pill stays untouched */
    Rect p_short = rect_make(W37_PILL_SHORT_X, W37_PILL_Y, W37_PILL_W, W37_PILL_H);
    Rect c_short = note_v3_fold_pill_clamp_pub(p_short, text_r, W37_DPI);
    CHECK(c_short.x == p_short.x && c_short.w == p_short.w);

    /* Partially overflowing pill near right edge clamps strictly left of text_r right / Minimap */
    Rect p_edge = rect_make(W37_PILL_EDGE_X, W37_PILL_Y, W37_PILL_W, W37_PILL_H);
    Rect c_edge = note_v3_fold_pill_clamp_pub(p_edge, text_r, W37_DPI);
    CHECK(c_edge.x >= text_r.x && c_edge.x + c_edge.w < text_r_right);

    /* Far-overflowing pill on a very long line clamps strictly inside text_r */
    Rect p_over = rect_make(W37_PILL_OVER_X, W37_PILL_Y, W37_PILL_W, W37_PILL_H);
    Rect c_over = note_v3_fold_pill_clamp_pub(p_over, text_r, W37_DPI);
    CHECK(c_over.x >= text_r.x && c_over.x + c_over.w < text_r_right);
    CHECK(c_over.x == c_edge.x);

    /* Render a real frame with Minimap ON and a long collapsed C function */
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    app->show_minimap = 1;
    app->word_wrap = 0;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W37X_WIN_W, W37X_WIN_H, W37X_T0));
    if (fr.px) {
        NoteTab *tab = note_app_active_tab(app);
        CHECK(tab != 0);
        if (tab) {
            tab->lang = SYN_LANG_C;
            tab->lang_manual = 1;
            static const char kLongFn[] =
                "static int very_long_function_signature_that_extends_far_past_the_editor_viewport_right_edge_toward_minimap(int alpha, int beta, int gamma) {\n"
                "    return alpha + beta + gamma;\n"
                "}\n";
            CHECK(doc_insert_text(&tab->doc, str_make((const u8 *)kLongFn, (isize)sizeof(kLongFn) - 1),
                                  W37X_T0, 0));
            note_fold_all(app, tab, 1);
            CHECK(note_fold_line_is_hidden(tab, 1) == 1);
            w24_step(app, &fr, 0);
            CHECK(note_fold_line_is_hidden(tab, 1) == 1);
        }
        w24_frame_free(&fr);
    }
    w15_app_free(app);
}

static void run_w37_xform_fold_tests(void) {
    test_w37_numeric_sort();
    test_w37_acronym_ident_case();
    test_w37_sheet_text_ref();
    test_w37_large_file_fold();
    test_w37_fold_pill_clip();
}
