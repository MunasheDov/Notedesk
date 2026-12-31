#pragma once

/*
 * app/test_table_langs.h — Unit Tests for Odin, TOML, CSV, TSV Syntax/Detection,
 * Pure-C Table Data Engine (app/note_table.h), and Table WYSIWYG App/Keyboard Flow.
 * Included by app/test_core.c. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_table.h"

/* ---- Shared Test Helpers ---- */

static b32 test_tbl_check_spans_valid(Str src, const SynSpan *spans, i32 count) {
    i32 prev_end = 0;
    for (i32 i = 0; i < count; ++i) {
        if (spans[i].start < prev_end) return 0;
        if (spans[i].start >= spans[i].end) return 0;
        if (spans[i].end > (i32)src.len) return 0;
        if (spans[i].kind >= SYN_KIND_COUNT) return 0;
        prev_end = spans[i].end;
    }
    return 1;
}

static b32 test_tbl_has_span(Str src, const SynSpan *spans, i32 count, Str needle, SynTokKind kind) {
    for (i32 i = 0; i < count; ++i) {
        if (spans[i].kind != kind) continue;
        Str tok = str_slice(src, (isize)spans[i].start, (isize)spans[i].end);
        if (str_eq(tok, needle)) return 1;
    }
    return 0;
}

static void test_tbl_step_input(NoteApp *app, u32 *px, i32 w, i32 h,
                                OS_Key key, u32 mods, Str text, f64 now_sec) {
    SwCanvas cv;
    canvas_init(&cv, px, w, h);
    OS_Input *inp = (OS_Input *)os_mem_calloc(1, sizeof(OS_Input));
    CHECK(inp != 0);
    if (!inp) return;
    inp->win_w = w;
    inp->win_h = h;
    inp->visible = 1;
    inp->focused = 1;
    inp->mouse_x = IDX_NONE;
    inp->mouse_y = IDX_NONE;
    inp->exposed = 1;
    inp->refresh_hz = OS_HZ_DEFAULT;
    inp->mods = mods;
    if (key != OS_KEY_NONE) {
        inp->keys[0].key = key;
        inp->keys[0].mods = mods;
        inp->key_count = 1;
    }
    if (text.data && text.len > 0) {
        isize n = isize_min(text.len, (isize)OS_INPUT_TEXT_CAP);
        mem_copy(inp->text_utf8, text.data, (usize)n);
        inp->text_len = n;
    }
    (void)note_app_update_and_render(app, inp, &cv, now_sec);
    os_mem_free(inp);
}

static void test_tbl_step_mouse(NoteApp *app, u32 *px, i32 w, i32 h,
                                i32 mx, i32 my, u32 mods, b32 click_left, f64 now_sec) {
    SwCanvas cv;
    canvas_init(&cv, px, w, h);
    OS_Input *inp = (OS_Input *)os_mem_calloc(1, sizeof(OS_Input));
    CHECK(inp != 0);
    if (!inp) return;
    inp->win_w = w;
    inp->win_h = h;
    inp->visible = 1;
    inp->focused = 1;
    inp->mouse_in_window = 1;
    inp->mouse_x = mx;
    inp->mouse_y = my;
    inp->exposed = 1;
    inp->refresh_hz = OS_HZ_DEFAULT;
    inp->mods = mods;
    if (click_left) {
        inp->btn_pressed[OS_MBTN_LEFT] = 1;
        inp->btn_down[OS_MBTN_LEFT] = 1;
    }
    app->fast_paint.valid = 0;
    (void)note_app_update_and_render(app, inp, &cv, now_sec);
    os_mem_free(inp);
}

static void test_tbl_editor_geom(const NoteApp *app, i32 *out_base_x, i32 *out_row0_y, i32 *out_card_w) {
    const i32 sb_w = 16;
    const i32 gutter_w = app->show_line_numbers ? 52 : 0;
    const i32 pad_x = 8;
    const i32 pad_y = 6;
    i32 er_w = i32_max(1, app->anchors.editor_rect.w - sb_w);
    i32 text_x = app->anchors.editor_rect.x + gutter_w;
    i32 text_w = i32_max(1, er_w - gutter_w);
    if (out_base_x) *out_base_x = text_x + pad_x;
    if (out_row0_y) *out_row0_y = app->anchors.editor_rect.y + pad_y;
    if (out_card_w) *out_card_w = i32_max(1, text_w - pad_x * 2);
}

/* ---- 1. Odin (SYN_LANG_ODIN) ---- */

static void test_lang_odin(void) {
    CHECK(syn_verify_tables_sorted() == 1);

    CHECK(syn_detect_lang_by_path(STR("/proj/main.odin"), STR_EMPTY) == SYN_LANG_ODIN);
    CHECK(syn_detect_lang_by_path(STR("MATH.ODIN"), STR_EMPTY) == SYN_LANG_ODIN);
    CHECK(syn_lang_from_tag(STR("odin")) == SYN_LANG_ODIN);
    CHECK(syn_lang_from_tag(STR("ODIN")) == SYN_LANG_ODIN);
    CHECK(str_eq(syn_lang_label(SYN_LANG_ODIN), STR("Odin")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_ODIN), STR("// ")));

    Str src = STR(
        "package main\n"
        "/* outer /* inner */ still comment */\n"
        "@(private)\n"
        "work :: proc(p: rawptr, s: cstring) -> (v: i32, ok: bool) {\n"
        "    defer free(p)\n"
        "    #partial switch v {\n"
        "    case 0: v = load() or_return\n"
        "    }\n"
        "    raw := `hello\\nworld`\n"
        "    return v, true\n"
        "}\n"
    );

    SynSpan *spans = (SynSpan *)os_mem_alloc(256 * sizeof(SynSpan));
    CHECK(spans != 0);
    i32 n = syn_tokenize(src, SYN_LANG_ODIN, spans, 256);
    CHECK(n > 0);
    CHECK(test_tbl_check_spans_valid(src, spans, n));

    /* Nested block comment must form one continuous SYN_COMMENT span */
    CHECK(test_tbl_has_span(src, spans, n, STR("/* outer /* inner */ still comment */"), SYN_COMMENT));

    /* Directives & attributes */
    CHECK(test_tbl_has_span(src, spans, n, STR("#partial"), SYN_PREPROC));
    CHECK(test_tbl_has_span(src, spans, n, STR("@(private)"), SYN_PREPROC));

    /* Keywords */
    CHECK(test_tbl_has_span(src, spans, n, STR("package"), SYN_KEYWORD));
    CHECK(test_tbl_has_span(src, spans, n, STR("proc"), SYN_KEYWORD));
    CHECK(test_tbl_has_span(src, spans, n, STR("defer"), SYN_KEYWORD));
    CHECK(test_tbl_has_span(src, spans, n, STR("or_return"), SYN_KEYWORD));

    /* Types */
    CHECK(test_tbl_has_span(src, spans, n, STR("i32"), SYN_TYPE));
    CHECK(test_tbl_has_span(src, spans, n, STR("rawptr"), SYN_TYPE));
    CHECK(test_tbl_has_span(src, spans, n, STR("cstring"), SYN_TYPE));

    /* Backtick raw string */
    CHECK(test_tbl_has_span(src, spans, n, STR("`hello\\nworld`"), SYN_STRING));

    os_mem_free(spans);

    /* Auto-detection distinguishes Odin from Go */
    Str odin_sample = STR(
        "package main\n"
        "import \"core:fmt\"\n"
        "main :: proc() { fmt.println(\"hi\") }\n"
    );
    Str go_sample = STR(
        "package main\n"
        "import \"fmt\"\n"
        "func main() { fmt.Println(\"hi\") }\n"
    );
    CHECK(syn_detect_lang(odin_sample) == SYN_LANG_ODIN);
    CHECK(syn_detect_lang(go_sample) == SYN_LANG_GO);
}

/* ---- 2. TOML (SYN_LANG_TOML) ---- */

static void test_lang_toml(void) {
    CHECK(syn_detect_lang_by_path(STR("/repo/Cargo.toml"), STR_EMPTY) == SYN_LANG_TOML);
    CHECK(syn_detect_lang_by_path(STR("config.TOML"), STR_EMPTY) == SYN_LANG_TOML);
    CHECK(syn_lang_from_tag(STR("toml")) == SYN_LANG_TOML);
    CHECK(str_eq(syn_lang_label(SYN_LANG_TOML), STR("TOML")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_TOML), STR("# ")));

    Str src = STR(
        "# catalog comment\n"
        "[[products]]\n"
        "name = \"Hammer\"\n"
        "meta.sku = 1_000\n"
        "enabled = true\n"
        "archived = false\n"
        "created = 2026-12-30T19:00:00Z\n"
        "desc = \"\"\"multi\nline\"\"\"\n"
    );

    SynSpan *spans = (SynSpan *)os_mem_alloc(256 * sizeof(SynSpan));
    CHECK(spans != 0);
    i32 n = syn_tokenize(src, SYN_LANG_TOML, spans, 256);
    CHECK(n > 0);
    CHECK(test_tbl_check_spans_valid(src, spans, n));

    CHECK(test_tbl_has_span(src, spans, n, STR("# catalog comment"), SYN_COMMENT));
    CHECK(test_tbl_has_span(src, spans, n, STR("[[products]]"), SYN_PREPROC));
    CHECK(test_tbl_has_span(src, spans, n, STR("name"), SYN_KEYWORD));
    CHECK(test_tbl_has_span(src, spans, n, STR("meta"), SYN_KEYWORD));
    CHECK(test_tbl_has_span(src, spans, n, STR("sku"), SYN_KEYWORD));
    CHECK(test_tbl_has_span(src, spans, n, STR("\"\"\"multi\nline\"\"\""), SYN_STRING));
    CHECK(test_tbl_has_span(src, spans, n, STR("true"), SYN_TYPE));
    CHECK(test_tbl_has_span(src, spans, n, STR("false"), SYN_TYPE));
    CHECK(test_tbl_has_span(src, spans, n, STR("2026-12-30T19:00:00Z"), SYN_NUMBER));
    CHECK(test_tbl_has_span(src, spans, n, STR("1_000"), SYN_NUMBER));

    os_mem_free(spans);

    /* Auto-detection: TOML vs plain INI */
    Str toml_doc = STR(
        "[package]\n"
        "name = \"notedesk\"\n"
        "edition = \"2026\"\n"
        "[[bin]]\n"
        "path = \"src/main.rs\"\n"
    );
    Str ini_doc = STR(
        "[section]\n"
        "foo=bar\n"
        "baz=qux\n"
    );
    CHECK(syn_detect_lang(toml_doc) == SYN_LANG_TOML);
    CHECK(syn_detect_lang(ini_doc) == SYN_LANG_INI);
}

/* ---- 3. CSV & TSV Syntax & Auto-Detection ---- */

static void test_lang_csv_tsv(void) {
    CHECK(syn_detect_lang_by_path(STR("/data/sales.csv"), STR_EMPTY) == SYN_LANG_CSV);
    CHECK(syn_detect_lang_by_path(STR("/data/sales.tsv"), STR_EMPTY) == SYN_LANG_TSV);
    CHECK(syn_detect_lang_by_path(STR("/data/sales.tab"), STR_EMPTY) == SYN_LANG_TSV);
    CHECK(syn_lang_from_tag(STR("csv")) == SYN_LANG_CSV);
    CHECK(syn_lang_from_tag(STR("tsv")) == SYN_LANG_TSV);
    CHECK(str_eq(syn_lang_label(SYN_LANG_CSV), STR("CSV")));
    CHECK(str_eq(syn_lang_label(SYN_LANG_TSV), STR("TSV")));
    CHECK(syn_lang_is_table(SYN_LANG_CSV) && syn_lang_is_table(SYN_LANG_TSV));
    CHECK(!syn_lang_is_table(SYN_LANG_TOML));
    CHECK(syn_lang_has_wysiwyg(SYN_LANG_CSV) && syn_lang_has_wysiwyg(SYN_LANG_TSV));

    SynSpan *spans = (SynSpan *)os_mem_alloc(256 * sizeof(SynSpan));
    CHECK(spans != 0);

    /* Rainbow column cycling across 7 columns + punctuation delimiters */
    Str rainbow_csv = STR("c0,c1,c2,c3,c4,c5,c6\n");
    i32 n = syn_tokenize(rainbow_csv, SYN_LANG_CSV, spans, 256);
    CHECK(n == 13);
    CHECK(test_tbl_check_spans_valid(rainbow_csv, spans, n));
    for (i32 i = 0; i < 6; ++i) {
        CHECK(spans[i * 2 + 1].kind == SYN_PUNCT);
        CHECK(spans[i * 2].kind != SYN_PUNCT);
    }
    CHECK(spans[0].kind != spans[2].kind);
    CHECK(spans[2].kind != spans[4].kind);
    CHECK(spans[4].kind != spans[6].kind);
    CHECK(spans[6].kind != spans[8].kind);
    CHECK(spans[8].kind != spans[10].kind);
    /* Column 6 wraps back to column 0's rainbow color */
    CHECK(spans[12].kind == spans[0].kind);

    /* Quoted field with embedded commas and escaped quotes stays one column color */
    Str quoted_csv = STR("k,\"a, \"\"b\"\", c\",end\n");
    i32 qn = syn_tokenize(quoted_csv, SYN_LANG_CSV, spans, 256);
    CHECK(qn == 5);
    CHECK(test_tbl_check_spans_valid(quoted_csv, spans, qn));
    CHECK(str_eq(str_slice(quoted_csv, spans[0].start, spans[0].end), STR("k")));
    CHECK(spans[1].kind == SYN_PUNCT);
    CHECK(str_eq(str_slice(quoted_csv, spans[2].start, spans[2].end), STR("\"a, \"\"b\"\", c\"")));
    CHECK(spans[2].kind != spans[0].kind && spans[2].kind != SYN_PUNCT);
    CHECK(spans[3].kind == SYN_PUNCT);
    CHECK(str_eq(str_slice(quoted_csv, spans[4].start, spans[4].end), STR("end")));
    CHECK(spans[4].kind != spans[2].kind && spans[4].kind != spans[0].kind);

    /* TSV rainbow tokenizer */
    Str tsv_line = STR("alpha\tbeta\tgamma\n");
    i32 tn = syn_tokenize(tsv_line, SYN_LANG_TSV, spans, 256);
    CHECK(tn == 5);
    CHECK(test_tbl_check_spans_valid(tsv_line, spans, tn));
    CHECK(spans[1].kind == SYN_PUNCT && spans[3].kind == SYN_PUNCT);
    CHECK(spans[0].kind != spans[2].kind && spans[2].kind != spans[4].kind);

    os_mem_free(spans);

    /* Auto-detection: 4-row CSV, 4-row TSV, vs English prose with commas */
    Str csv4 = STR(
        "id,name,score\n"
        "1,alice,95\n"
        "2,bob,88\n"
        "3,carol,91\n"
    );
    Str tsv4 = STR(
        "id\tname\tscore\n"
        "1\talice\t95\n"
        "2\tbob\t88\n"
        "3\tcarol\t91\n"
    );
    Str comma_prose = STR(
        "First, we went to the market, and then we walked home.\n"
        "Second, we cooked a meal, and later we read a quiet book.\n"
        "Third, we cleaned the kitchen, and finally we went to sleep.\n"
        "Fourth, we woke up early, and quickly made fresh coffee.\n"
    );
    CHECK(syn_detect_lang(csv4) == SYN_LANG_CSV);
    CHECK(syn_detect_lang(tsv4) == SYN_LANG_TSV);
    CHECK(syn_detect_lang(comma_prose) == SYN_LANG_PLAIN);
}

/* ---- 4. Pure-C Table Data Engine (app/note_table.h) ---- */

static void test_table_engine_parse_format_layout(void) {
    /* Parse CSV with quotes, escaped quotes & trailing empty cell */
    NoteTblCell *cells = (NoteTblCell *)os_mem_calloc(16, sizeof(NoteTblCell));
    u8 *tbuf = (u8 *)os_mem_alloc(512);
    CHECK(cells != 0 && tbuf != 0);

    Str csv_line = STR("a,\"b, \"\"c\"\"\",d,");
    i32 tused = 0;
    i32 nc = note_tbl_parse_row(csv_line, ',', cells, 16, tbuf, 512, &tused);
    CHECK(nc == 4);
    CHECK(cells[0].raw_s == 0 && cells[0].raw_e == 1 && !cells[0].quoted);
    CHECK(str_eq(str_make(tbuf + cells[0].text_off, cells[0].text_len), STR("a")));
    CHECK(cells[1].raw_s == 2 && cells[1].raw_e == 12 && cells[1].quoted == 1);
    CHECK(str_eq(str_make(tbuf + cells[1].text_off, cells[1].text_len), STR("b, \"c\"")));
    CHECK(cells[2].raw_s == 13 && cells[2].raw_e == 14 && !cells[2].quoted);
    CHECK(str_eq(str_make(tbuf + cells[2].text_off, cells[2].text_len), STR("d")));
    CHECK(cells[3].raw_s == 15 && cells[3].raw_e == 15 && cells[3].text_len == 0);

    /* Parse TSV with trailing empty cell */
    Str tsv_line = STR("x\ty\t");
    i32 tnc = note_tbl_parse_row(tsv_line, '\t', cells, 16, tbuf, 512, &tused);
    CHECK(tnc == 3);
    CHECK(cells[0].raw_s == 0 && cells[0].raw_e == 1);
    CHECK(str_eq(str_make(tbuf + cells[0].text_off, cells[0].text_len), STR("x")));
    CHECK(cells[1].raw_s == 2 && cells[1].raw_e == 3);
    CHECK(str_eq(str_make(tbuf + cells[1].text_off, cells[1].text_len), STR("y")));
    CHECK(cells[2].raw_s == 4 && cells[2].raw_e == 4 && cells[2].text_len == 0);

    os_mem_free(cells);
    os_mem_free(tbuf);

    /* RFC-4180 cell formatting & TSV sanitization */
    Arena fmt_arena = arena_create(KB(16));
    Str qval = note_tbl_format_cell(&fmt_arena, STR("hello, \"world\""), ',');
    CHECK(str_eq(qval, STR("\"hello, \"\"world\"\"\"")));
    Str plain_val = note_tbl_format_cell(&fmt_arena, STR("simple42"), ',');
    CHECK(str_eq(plain_val, STR("simple42")));
    Str tsv_val = note_tbl_format_cell(&fmt_arena, STR("a\tb\nc"), '\t');
    CHECK(str_eq(tsv_val, STR("a b c")));
    arena_destroy(&fmt_arena);

    /* Column alphabetical labels */
    char abuf[NOTE_TBL_ALPHA_BUF_CAP];
    CHECK(str_eq(note_tbl_col_alpha_label(0, abuf, (isize)sizeof(abuf)), STR("A")));
    CHECK(str_eq(note_tbl_col_alpha_label(25, abuf, (isize)sizeof(abuf)), STR("Z")));
    CHECK(str_eq(note_tbl_col_alpha_label(26, abuf, (isize)sizeof(abuf)), STR("AA")));
    CHECK(str_eq(note_tbl_col_alpha_label(27, abuf, (isize)sizeof(abuf)), STR("AB")));
    CHECK(str_eq(note_tbl_col_alpha_label(701, abuf, (isize)sizeof(abuf)), STR("ZZ")));
    CHECK(str_eq(note_tbl_col_alpha_label(702, abuf, (isize)sizeof(abuf)), STR("AAA")));

    /* Layout measurement & manual column width preservation */
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    NoteTableState *ts = (NoteTableState *)os_mem_calloc(1, sizeof(NoteTableState));
    CHECK(d != 0 && ts != 0);
    doc_init(d);
    doc_set_text_mem(d, STR("id,description,val\n1,a noticeably wider description cell,42\n"));
    ts->has_header = 1;
    ts->col_manual[2] = 1;
    ts->col_widths[2] = 155;
    note_tbl_measure_layout(d, ',', ts, 14, 1.0f);
    CHECK(ts->col_count == 3);
    CHECK(ts->col_widths[0] >= NOTE_TBL_COL_MIN_DP);
    CHECK(ts->col_widths[1] > ts->col_widths[0]);
    CHECK(ts->col_widths[1] <= NOTE_TBL_COL_MAX_DP);
    CHECK(ts->col_widths[2] == 155);
    CHECK(ts->layout_gen == d->edit_gen && ts->layout_fpx == 14);

    doc_free(d);
    os_mem_free(ts);
    os_mem_free(d);
}

static void test_table_engine_mutations_sort_clip(void) {
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(d != 0);
    doc_init(d);

    /* note_tbl_set_cell: update existing cell & extend short row + Undo/Redo */
    doc_set_text_mem(d, STR("a,b\n1,2\n"));
    CHECK(note_tbl_set_cell(d, ',', 1, 1, STR("hello, \"world\""), 10.0));
    CHECK(doc_equals(d, "a,b\n1,\"hello, \"\"world\"\"\"\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,b\n1,2\n"));
    CHECK(note_doc_redo(d));
    CHECK(doc_equals(d, "a,b\n1,\"hello, \"\"world\"\"\"\n"));

    CHECK(note_tbl_set_cell(d, ',', 0, 3, STR("extra"), 11.0));
    CHECK(doc_equals(d, "a,b,,extra\n1,\"hello, \"\"world\"\"\"\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,b\n1,\"hello, \"\"world\"\"\"\n"));

    /* note_tbl_clear_range + single-step Undo */
    doc_set_text_mem(d, STR("a,b,c\n1,2,3\n4,5,6\n"));
    CHECK(note_tbl_clear_range(d, ',', 1, 0, 2, 1, 12.0));
    CHECK(doc_equals(d, "a,b,c\n,,3\n,,6\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,b,c\n1,2,3\n4,5,6\n"));
    CHECK(note_doc_redo(d));
    CHECK(doc_equals(d, "a,b,c\n,,3\n,,6\n"));

    /* note_tbl_insert_row / note_tbl_delete_row + Undo */
    doc_set_text_mem(d, STR("a,b,c\n1,2,3\n"));
    CHECK(note_tbl_insert_row(d, ',', 1, 3, 13.0));
    CHECK(doc_equals(d, "a,b,c\n,,\n1,2,3\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,b,c\n1,2,3\n"));
    CHECK(note_doc_redo(d));
    CHECK(doc_equals(d, "a,b,c\n,,\n1,2,3\n"));

    CHECK(note_tbl_delete_row(d, 1, 14.0));
    CHECK(doc_equals(d, "a,b,c\n1,2,3\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,b,c\n,,\n1,2,3\n"));

    /* note_tbl_insert_col / note_tbl_delete_col + Undo */
    doc_set_text_mem(d, STR("a,b\n1,2\n"));
    CHECK(note_tbl_insert_col(d, ',', 1, 15.0));
    CHECK(doc_equals(d, "a,,b\n1,,2\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,b\n1,2\n"));
    CHECK(note_doc_redo(d));
    CHECK(doc_equals(d, "a,,b\n1,,2\n"));

    CHECK(note_tbl_delete_col(d, ',', 1, 16.0));
    CHECK(doc_equals(d, "a,b\n1,2\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,,b\n1,,2\n"));

    /* note_tbl_sort_by_col: numeric order, header toggle, empty-last in both asc/desc, single-step Undo */
    Str sort_orig = STR("name,val\nc,100\na,\nb,2\nd,10\n");
    doc_set_text_mem(d, sort_orig);
    CHECK(note_tbl_sort_by_col(d, ',', 1, 0, 1, 17.0));
    CHECK(doc_equals(d, "name,val\nb,2\nd,10\nc,100\na,\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "name,val\nc,100\na,\nb,2\nd,10\n"));

    CHECK(note_tbl_sort_by_col(d, ',', 1, 1, 1, 18.0));
    CHECK(doc_equals(d, "name,val\nc,100\nd,10\nb,2\na,\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "name,val\nc,100\na,\nb,2\nd,10\n"));

    doc_set_text_mem(d, STR("20,z\n2,a\n100,m\n"));
    CHECK(note_tbl_sort_by_col(d, ',', 0, 0, 0, 19.0));
    CHECK(doc_equals(d, "2,a\n20,z\n100,m\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "20,z\n2,a\n100,m\n"));

    /* note_tbl_copy_range (TSV) & note_tbl_paste_range (2x2 TSV + single-step Undo) */
    Arena clip_arena = arena_create(KB(16));
    doc_set_text_mem(d, STR("k,v,n\n\"a,1\",10,x\nb,20,y\n"));
    Str copied = note_tbl_copy_range(&clip_arena, d, ',', 1, 0, 2, 1);
    CHECK(str_eq(copied, STR("a,1\t10\nb\t20")));
    arena_destroy(&clip_arena);

    doc_set_text_mem(d, STR("a,b,c\n1,2,3\n4,5,6\n"));
    CHECK(note_tbl_paste_range(d, ',', 1, 1, STR("p1\tq1\np2\tq2\n"), 20.0));
    CHECK(doc_equals(d, "a,b,c\n1,p1,q1\n4,p2,q2\n"));
    CHECK(note_doc_undo(d));
    CHECK(doc_equals(d, "a,b,c\n1,2,3\n4,5,6\n"));
    CHECK(note_doc_redo(d));
    CHECK(doc_equals(d, "a,b,c\n1,p1,q1\n4,p2,q2\n"));

    doc_free(d);
    os_mem_free(d);
}

/* ---- 5. App Integration, Commands & Keyboard In-Cell Edit Flow ---- */

static void test_table_app_commands_and_keyboard(void) {
    mock_vfs_reset();
    Str csv_data = STR("item,qty\npear,10\napple,2\ncherry,100\n");
    CHECK(mock_vfs_put("/work/items.csv", csv_data.data, csv_data.len));

    /* Opening .csv defaults to SYN_LANG_CSV + md_wysiwyg=1; toggle persists in [file_prefs] */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    CHECK(note_app_open_path_ex(app, "/work/items.csv", 0, 1) >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->lang == SYN_LANG_CSV && t->md_wysiwyg == 1);

    CHECK(note_cmd_exec(app, CMD_TOGGLE_MD_WYSIWYG, 100.0));
    CHECK(t->md_wysiwyg == 0);
    CHECK(note_app_save_config(app));
    MockVfsFile *ini = mock_vfs_find("/mock/config/config.ini");
    CHECK(ini != 0 && ini->len > 0);
    if (ini && ini->len > 0) {
        Str ini_txt = str_make(ini->data, ini->len);
        CHECK(str_find(ini_txt, STR("[file_prefs]")) >= 0);
        CHECK(str_find(ini_txt, STR("/work/items.csv")) >= 0);
    }
    note_app_shutdown(app);
    os_mem_free(app);

    /* Reloading restores persisted md_wysiwyg=0 for /work/items.csv */
    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    const i32 fb_w = 640;
    const i32 fb_h = 480;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)fb_w * (usize)fb_h, sizeof(u32));
    CHECK(app2 != 0 && fb_px != 0);
    note_app_init(app2);
    app2->restore_session = 0;
    CHECK(note_app_open_path_ex(app2, "/work/items.csv", 0, 1) >= 0);
    NoteTab *t2 = note_app_active_tab(app2);
    CHECK(t2 != 0 && t2->lang == SYN_LANG_CSV && t2->md_wysiwyg == 0);

    /* Toggle WYSIWYG back on and exercise table commands via note_cmd_exec */
    CHECK(note_cmd_exec(app2, CMD_TOGGLE_MD_WYSIWYG, 101.0));
    CHECK(t2->md_wysiwyg == 1);
    NoteTableState *ts = note_tab_ensure_table_state(t2);
    CHECK(ts != 0 && ts->has_header == 1);

    CHECK(note_cmd_exec(app2, CMD_TABLE_TOGGLE_HEADER, 102.0));
    CHECK(ts->has_header == 0);
    CHECK(note_cmd_exec(app2, CMD_TABLE_TOGGLE_HEADER, 103.0));
    CHECK(ts->has_header == 1);

    ts->cur_col = 1;
    ts->sel_anchor_col = 1;
    CHECK(note_cmd_exec(app2, CMD_TABLE_SORT_ASC, 104.0));
    CHECK(ts->sort_col == 1 && ts->sort_desc == 0);
    CHECK(doc_equals(&t2->doc, "item,qty\napple,2\npear,10\ncherry,100\n"));

    CHECK(note_cmd_exec(app2, CMD_TABLE_SORT_DESC, 105.0));
    CHECK(ts->sort_col == 1 && ts->sort_desc == 1);
    CHECK(doc_equals(&t2->doc, "item,qty\ncherry,100\npear,10\napple,2\n"));

    ts->cur_row = 1;
    ts->sel_anchor_row = 1;
    CHECK(note_cmd_exec(app2, CMD_TABLE_INSERT_ROW_BELOW, 106.0));
    CHECK(ts->cur_row == 2);
    CHECK(doc_equals(&t2->doc, "item,qty\ncherry,100\n,\npear,10\napple,2\n"));

    CHECK(note_cmd_exec(app2, CMD_TABLE_DELETE_ROW, 107.0));
    CHECK(doc_equals(&t2->doc, "item,qty\ncherry,100\npear,10\napple,2\n"));

    ts->cur_col = 0;
    ts->sel_anchor_col = 0;
    CHECK(note_cmd_exec(app2, CMD_TABLE_INSERT_COL_RIGHT, 108.0));
    CHECK(ts->cur_col == 1);
    CHECK(doc_equals(&t2->doc, "item,,qty\ncherry,,100\npear,,10\napple,,2\n"));

    CHECK(note_cmd_exec(app2, CMD_TABLE_DELETE_COL, 109.0));
    CHECK(doc_equals(&t2->doc, "item,qty\ncherry,100\npear,10\napple,2\n"));

    /* Step note_app_update_and_render: F2 + text input + Return commits cell edit & moves down */
    app2->focus = FOCUS_EDITOR;
    ts->cur_row = 1;
    ts->sel_anchor_row = 1;
    ts->cur_col = 0;
    ts->sel_anchor_col = 0;

    /* Frame 1: prime layout */
    test_tbl_step_input(app2, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 110.0);
    CHECK(!ts->editing);

    /* Frame 2: F2 opens in-cell editor populated with "cherry" */
    test_tbl_step_input(app2, fb_px, fb_w, fb_h, OS_KEY_F2, 0, STR_EMPTY, 110.1);
    CHECK(ts->editing == 1 && ts->edit_row == 1 && ts->edit_col == 0);
    CHECK(str_eq(textbox_str(&ts->edit_box), STR("cherry")));

    /* Frame 3: type "-pie" to append inside cell editor */
    test_tbl_step_input(app2, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("-pie"), 110.2);
    CHECK(ts->editing == 1);
    CHECK(str_eq(textbox_str(&ts->edit_box), STR("cherry-pie")));

    /* Frame 4: Return commits edit to piece table & moves cursor down to row 2 */
    test_tbl_step_input(app2, fb_px, fb_w, fb_h, OS_KEY_RETURN, 0, STR_EMPTY, 110.3);
    CHECK(ts->editing == 0);
    CHECK(ts->cur_row == 2 && ts->cur_col == 0);
    CHECK(doc_equals(&t2->doc, "item,qty\ncherry-pie,100\npear,10\napple,2\n"));

    /* Single-step Undo reverts committed cell edit cleanly */
    CHECK(note_doc_undo(&t2->doc));
    CHECK(doc_equals(&t2->doc, "item,qty\ncherry,100\npear,10\napple,2\n"));

    note_app_shutdown(app2);
    os_mem_free(fb_px);
    os_mem_free(app2);
}

static void test_md_inline_image_hover_and_open(void) {
    mock_vfs_reset();
    g_mock_opened_path[0] = 0;

    static const u8 kTinyPng[8] = { 0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    Str md_doc = STR("# Notes\n![My Shot](shot.png)\n");
    CHECK(mock_vfs_put("/work/shot.png", kTinyPng, (isize)sizeof(kTinyPng)));
    CHECK(mock_vfs_put("/work/notes.md", md_doc.data, md_doc.len));

    const i32 fb_w = 800;
    const i32 fb_h = 600;
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    u32 *fb_px = (u32 *)os_mem_calloc((usize)fb_w * (usize)fb_h, sizeof(u32));
    CHECK(app != 0 && fb_px != 0);
    note_app_init(app);
    app->wide_margin = NOTE_MARGIN_OFF;
    CHECK(note_app_open_path_ex(app, "/work/notes.md", 0, 1) >= 0);

    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->lang == SYN_LANG_MARKDOWN);
    t->md_wysiwyg = 1;
    doc_move_cursor(&t->doc, 0, 0);

    /* Prime layout so anchors and image cache are populated */
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 200.0);
    i32 base_x = 0;
    i32 row0_y = 0;
    i32 card_w = 0;
    test_tbl_editor_geom(app, &base_x, &row0_y, &card_w);

    /* Line 0 (# Notes, active) = 22px; Line 1 (64x48 image + caption card) centered in card_w */
    i32 img_cx = base_x + card_w / 2;
    i32 img_cy = row0_y + 22 + 30;

    /* Hover outside centered card stays inactive (verifies compact centered sizing) */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, base_x + 2, img_cy, 0, 0, 200.1);
    CHECK(app->hover_tooltip.active == 0);

    /* Hover centered image card -> tooltip includes filename, dimensions, and Ctrl+Click hint */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, img_cx, img_cy, 0, 0, 200.2);
    CHECK(app->hover_tooltip.active == 1);
    Str tip = str_from_cstr(app->hover_tooltip.text);
    CHECK(str_find(tip, STR("shot.png")) >= 0);
    CHECK(str_find(tip, STR("64x48")) >= 0);
    CHECK(str_find(tip, STR("Ctrl+Click")) >= 0);

    /* Ctrl+Click centered image card -> opens resolved image path externally via os_open_path */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, img_cx, img_cy, OS_MOD_CTRL, 1, 200.3);
    CHECK(cstr_eq(g_mock_opened_path, "/work/shot.png"));

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void test_file_links_hover_and_open(void) {
    mock_vfs_reset();
    g_mock_opened_path[0] = 0;
    g_mock_opened_url[0] = 0;
    g_mock_opened_folder[0] = 0;

    Str target_c = STR(
        "/* line 1 */\n"
        "int a = 1;\n"
        "int b = 2;\n"
        "int c = 3;\n"
        "int d = 4;\n"
        "int e = 5;\n"
        "int f = 6;\n"
        "int g = 7;\n"
        "int h = 8;\n"
        "int main(void) { return a; }\n"
    );
    static const u8 kPdfBytes[] = { '%', 'P', 'D', 'F', '-', '1', '.', '4', '\n', 0x00u, 0x01u, 0x02u };
    Str sub_txt = STR("inside folder\n");
    Str doc_md = STR(
        "# Links\n"
        "/work/target.c:4\n"
        "[Read PDF](report.pdf)\n"
        "[Site](https://example.com/docs)\n"
        "/work/sub\n"
    );

    CHECK(mock_vfs_put("/work/target.c", target_c.data, target_c.len));
    CHECK(mock_vfs_put("/work/report.pdf", kPdfBytes, (isize)sizeof(kPdfBytes)));
    CHECK(mock_vfs_put("/work/sub/item.txt", sub_txt.data, sub_txt.len));
    CHECK(mock_vfs_put("/work/doc.md", doc_md.data, doc_md.len));

    const i32 fb_w = 800;
    const i32 fb_h = 600;
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    u32 *fb_px = (u32 *)os_mem_calloc((usize)fb_w * (usize)fb_h, sizeof(u32));
    CHECK(app != 0 && fb_px != 0);
    note_app_init(app);
    app->wide_margin = NOTE_MARGIN_OFF;

    i32 doc_tab_idx = note_app_open_path_ex(app, "/work/doc.md", 0, 1);
    CHECK(doc_tab_idx >= 0);
    NoteTab *doc_tab = &app->tabs[doc_tab_idx];
    doc_tab->md_wysiwyg = 0;

    /* Prime frame in Raw Text mode */
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 210.0);
    i32 base_x = 0;
    i32 row0_y = 0;
    test_tbl_editor_geom(app, &base_x, &row0_y, 0);

    const i32 lh = 22;
    i32 y_line1 = row0_y + lh + 11;
    i32 y_line2 = row0_y + lh * 2 + 11;
    i32 y_line3 = row0_y + lh * 3 + 11;
    i32 y_line4 = row0_y + lh * 4 + 11;

    /* Raw Text mode: hover /work/target.c:4 -> tooltip shows filename, language & Ctrl+Click */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, base_x + 40, y_line1, 0, 0, 210.1);
    CHECK(app->hover_tooltip.active == 1);
    Str tip_c = str_from_cstr(app->hover_tooltip.text);
    CHECK(str_find(tip_c, STR("target.c")) >= 0);
    CHECK(str_find(tip_c, STR("C")) >= 0);
    CHECK(str_find(tip_c, STR("Ctrl+Click")) >= 0);

    /* Raw Text mode: Ctrl+Click /work/target.c:4 -> opens tab & jumps to line 4 (0-based 3) */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, base_x + 40, y_line1, OS_MOD_CTRL, 1, 210.2);
    CHECK(app->tab_count == 2);
    NoteTab *cur_tab = note_app_active_tab(app);
    CHECK(cur_tab != 0 && cstr_eq(cur_tab->path, "/work/target.c"));
    CHECK(doc_line_from_offset(&cur_tab->doc, cur_tab->doc.cursor) == 3);

    /* Switch back to /work/doc.md in WYSIWYG mode */
    app->active_tab = doc_tab_idx;
    doc_tab = note_app_active_tab(app);
    CHECK(doc_tab != 0 && cstr_eq(doc_tab->path, "/work/doc.md"));
    doc_tab->md_wysiwyg = 1;
    doc_move_cursor(&doc_tab->doc, 0, 0);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 210.3);

    /* WYSIWYG: hover [Read PDF](report.pdf) -> tooltip mentions report.pdf & externally */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, base_x + 20, y_line2, 0, 0, 210.4);
    CHECK(app->hover_tooltip.active == 1);
    Str tip_pdf = str_from_cstr(app->hover_tooltip.text);
    CHECK(str_find(tip_pdf, STR("report.pdf")) >= 0);
    CHECK(str_find(tip_pdf, STR("externally")) >= 0);

    /* WYSIWYG: Ctrl+Click [Read PDF](report.pdf) -> OS default app fallback, no new tab */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, base_x + 20, y_line2, OS_MOD_CTRL, 1, 210.5);
    CHECK(cstr_eq(g_mock_opened_path, "/work/report.pdf"));
    CHECK(app->tab_count == 2);

    /* WYSIWYG: Ctrl+Click [Site](https://example.com/docs) -> os_open_url */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, base_x + 12, y_line3, OS_MOD_CTRL, 1, 210.6);
    CHECK(cstr_eq(g_mock_opened_url, "https://example.com/docs"));

    /* Raw Text mode: Ctrl+Click /work/sub -> os_open_folder */
    doc_tab->md_wysiwyg = 0;
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, base_x + 24, y_line4, OS_MOD_CTRL, 1, 210.7);
    CHECK(cstr_eq(g_mock_opened_folder, "/work/sub"));

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void test_md_inline_gfm_pipe_table(void) {
    mock_vfs_reset();

    Str tbl_orig = STR(
        "# Report\n"
        "\n"
        "| Item | Qty | Note |\n"
        "| :--- | ---: | :---: |\n"
        "| Beta | 25 | ok |\n"
        "| Alpha | 9 | first |\n"
    );
    CHECK(mock_vfs_put("/work/tbl.md", tbl_orig.data, tbl_orig.len));

    const i32 fb_w = 800;
    const i32 fb_h = 600;
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    u32 *fb_px = (u32 *)os_mem_calloc((usize)fb_w * (usize)fb_h, sizeof(u32));
    CHECK(app != 0 && fb_px != 0);
    note_app_init(app);
    app->wide_margin = NOTE_MARGIN_OFF;
    CHECK(note_app_open_path_ex(app, "/work/tbl.md", 0, 1) >= 0);

    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->lang == SYN_LANG_MARKDOWN);
    t->md_wysiwyg = 1;
    doc_move_cursor(&t->doc, 0, 0);

    /* Prime layout: line 0 (active, 22), line 1 (22), hdr (30), sep (2), row0 (28), row1 (28) */
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 220.0);
    i32 base_x = 0;
    i32 row0_y = 0;
    test_tbl_editor_geom(app, &base_x, &row0_y, 0);

    /* Column widths at 8px/char + 16 pad + 14 sort: col0=62, col1=54, col2=62 */
    i32 col1_cx = base_x + 62 + 27;
    i32 col2_cx = base_x + 62 + 54 + 31;
    i32 hdr_cy = row0_y + 22 + 22 + 15;
    i32 data0_cy = row0_y + 22 + 22 + 30 + 2 + 14;

    /* Click header cell Qty -> numeric ascending sort places Alpha | 9 above Beta | 25 */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, col1_cx, hdr_cy, 0, 1, 220.1);
    CHECK(doc_equals(&t->doc,
                     "# Report\n"
                     "\n"
                     "| Item | Qty | Note |\n"
                     "| :--- | ---: | :---: |\n"
                     "| Alpha | 9 | first |\n"
                     "| Beta | 25 | ok |\n"));

    /* Single undo restores original table row order */
    CHECK(note_doc_undo(&t->doc));
    CHECK(doc_equals(&t->doc,
                     "# Report\n"
                     "\n"
                     "| Item | Qty | Note |\n"
                     "| :--- | ---: | :---: |\n"
                     "| Beta | 25 | ok |\n"
                     "| Alpha | 9 | first |\n"));

    /* Click data cell (Beta, Note) -> activates inline table cell editor state */
    test_tbl_step_mouse(app, fb_px, fb_w, fb_h, col2_cx, data0_cy, 0, 1, 220.2);
    CHECK(t->md_tbl_edit != 0);

    /* F2 starts editing "ok", typing "!" appends, Return commits "| Beta | 25 | ok! |" & moves down */
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_F2, 0, STR_EMPTY, 220.3);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("!"), 220.4);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_RETURN, 0, STR_EMPTY, 220.5);
    CHECK(doc_equals(&t->doc,
                     "# Report\n"
                     "\n"
                     "| Item | Qty | Note |\n"
                     "| :--- | ---: | :---: |\n"
                     "| Beta | 25 | ok! |\n"
                     "| Alpha | 9 | first |\n"));

    /* Cursor is now on last cell of last row (Alpha, Note): Tab appends a new empty GFM row */
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_TAB, 0, STR_EMPTY, 220.6);
    CHECK(doc_equals(&t->doc,
                     "# Report\n"
                     "\n"
                     "| Item | Qty | Note |\n"
                     "| :--- | ---: | :---: |\n"
                     "| Beta | 25 | ok! |\n"
                     "| Alpha | 9 | first |\n"
                     "|  |  |  |\n"));

    /* Single undo removes the auto-appended GFM row */
    CHECK(note_doc_undo(&t->doc));
    CHECK(doc_equals(&t->doc,
                     "# Report\n"
                     "\n"
                     "| Item | Qty | Note |\n"
                     "| :--- | ---: | :---: |\n"
                     "| Beta | 25 | ok! |\n"
                     "| Alpha | 9 | first |\n"));

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void test_smart_wrap_selection(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    const i32 fb_w = 800;
    const i32 fb_h = 480;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(fb_px != 0);
    note_app_init(app);
    CHECK(app->smart_wrap_selection == 1);

    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);
    t->lang = SYN_LANG_C;
    t->lang_manual = 1;
    app->focus = FOCUS_EDITOR;

    /* Universal wrappers + stacking + inner selection preserved + single-step Undo */
    doc_set_text_mem(&t->doc, STR("hello"));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 5;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("\""), 230.0);
    CHECK(doc_equals(&t->doc, "\"hello\""));
    CHECK(t->doc.has_sel && t->doc.sel_anchor == 1 && t->doc.cursor == 6);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("("), 230.1);
    CHECK(doc_equals(&t->doc, "\"(hello)\""));
    CHECK(note_doc_undo(&t->doc));
    CHECK(doc_equals(&t->doc, "\"hello\""));

    /* Brackets [] {} and backtick `` work in non-Markdown; closing ) replaces normally */
    doc_set_text_mem(&t->doc, STR("val"));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 3;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("["), 230.2);
    CHECK(doc_equals(&t->doc, "[val]"));
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("{"), 230.3);
    CHECK(doc_equals(&t->doc, "[{val}]"));
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("`"), 230.4);
    CHECK(doc_equals(&t->doc, "[{`val`}]"));
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR(")"), 230.5);
    CHECK(doc_equals(&t->doc, "[{`)`}]"));

    /* Anti-irritation guards: no selection never auto-closes, pure WS / single-char ' / multiline quotes replace */
    doc_set_text_mem(&t->doc, STR("foo"));
    doc_move_cursor(&t->doc, 3, 0);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("("), 230.6);
    CHECK(doc_equals(&t->doc, "foo("));

    doc_set_text_mem(&t->doc, STR("   "));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 3;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("\""), 230.7);
    CHECK(doc_equals(&t->doc, "\""));

    doc_set_text_mem(&t->doc, STR("x"));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 1;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("'"), 230.8);
    CHECK(doc_equals(&t->doc, "'"));

    doc_set_text_mem(&t->doc, STR("word"));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 4;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("'"), 230.9);
    CHECK(doc_equals(&t->doc, "'word'"));

    doc_set_text_mem(&t->doc, STR("a\nb"));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 3;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("\""), 231.0);
    CHECK(doc_equals(&t->doc, "\""));

    doc_set_text_mem(&t->doc, STR("a\nb"));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 3;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("("), 231.1);
    CHECK(doc_equals(&t->doc, "(a\nb)"));

    /* Markdown ~ wrapper + Settings toggle + INI persistence */
    t->lang = SYN_LANG_MARKDOWN;
    doc_set_text_mem(&t->doc, STR("strike"));
    t->doc.sel_anchor = 0;
    t->doc.cursor = 6;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("~"), 231.2);
    CHECK(doc_equals(&t->doc, "~strike~"));

    CHECK(note_cmd_exec(app, CMD_TOGGLE_SMART_WRAP, 231.3));
    CHECK(app->smart_wrap_selection == 0);
    CHECK(str_eq(note_cmd_badge(app, CMD_TOGGLE_SMART_WRAP), STR("OFF")));
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR("("), 231.4);
    CHECK(doc_equals(&t->doc, "~(~"));
    CHECK(note_app_save_config(app));
    note_app_shutdown(app);
    os_mem_free(app);

    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init(app2);
    CHECK(app2->smart_wrap_selection == 0);
    note_app_shutdown(app2);
    os_mem_free(app2);
    os_mem_free(fb_px);
}

static void run_table_and_lang_tests(void) {
    test_lang_odin();
    test_lang_toml();
    test_lang_csv_tsv();
    test_table_engine_parse_format_layout();
    test_table_engine_mutations_sort_clip();
    test_table_app_commands_and_keyboard();
    test_md_inline_image_hover_and_open();
    test_file_links_hover_and_open();
    test_md_inline_gfm_pipe_table();
    test_smart_wrap_selection();
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}
