#pragma once

/* app/test_w39_core.h — Wave 39 Core Engine regression tests. */

extern void note_diff_ux_forget(const NoteDiffView *dv);

static void test_w39_doc_convert_eol(void) {
    NoteDoc d;
    doc_init(&d);
    const char *src = "a\r\n\xC3\xA9""b";
    CHECK(doc_insert_text(&d, str_from_cstr(src), 1.0, 0));
    d.eol = NOTE_EOL_CRLF;
    d.cursor = 4; /* mid UTF-8 sequence after CRLF -> 3 after LF normalization */
    CHECK(doc_convert_eol(&d, NOTE_EOL_LF, 2.0));
    CHECK(d.eol == NOTE_EOL_LF);
    u8 cur_b = 0;
    CHECK(doc_read_bytes(&d, d.cursor, &cur_b, 1) == 1);
    CHECK((cur_b & UTF8_CONT_MASK) != UTF8_CONT_TAG);
    doc_free(&d);

    /* Clean newline-free doc: changing EOL bumps edit_gen and refreshes dirty. */
    NoteDoc d2;
    doc_init(&d2);
    CHECK(doc_insert_text(&d2, STR("hello"), 1.0, 0));
    d2.eol = NOTE_EOL_LF;
    d2.dirty = 0;
    u64 gen0 = d2.edit_gen;
    CHECK(doc_convert_eol(&d2, NOTE_EOL_CRLF, 2.0));
    CHECK(d2.eol == NOTE_EOL_CRLF);
    CHECK(d2.edit_gen > gen0);
    doc_free(&d2);
}

static void test_w39_ensure_final_nl_undo_cursor(void) {
    NoteDoc d;
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("abc\ndef"), 1.0, 0));
    d.eol = NOTE_EOL_LF;
    doc_move_cursor(&d, 2, 0);
    CHECK(doc_ensure_final_newline(&d, 2.0));
    CHECK(d.total_bytes == 8);
    CHECK(d.cursor == 2);
    CHECK(note_doc_undo(&d));
    CHECK(d.total_bytes == 7);
    CHECK(d.cursor == 2);
    doc_free(&d);
}

static void test_w39_sort_lines_trailing_nl(void) {
    NoteDoc d;
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("c\na\nb\n"), 1.0, 0));
    d.eol = NOTE_EOL_LF;
    CHECK(doc_sort_lines_ex(&d, 0, 0, 0, 2.0));
    CHECK(d.total_bytes == 6);
    u8 buf[16] = {0};
    doc_read_bytes(&d, 0, buf, d.total_bytes);
    CHECK(mem_eq(buf, "a\nb\nc\n", 6));
    doc_free(&d);
}

static void test_w39_diff_ux_forget(void) {
    NoteDiffView dv;
    mem_zero(&dv, sizeof(dv));
    /* Safe to call on untracked / NULL views */
    note_diff_ux_forget(&dv);
    note_diff_ux_forget(0);
    CHECK(1);
}

static void test_w39_unindexed_regex_find_count_replace(void) {
    NoteDoc d;
    doc_init(&d);
    CHECK(doc_insert_text(&d, STR("alpha\nbeta\nalpha\n"), 1.0, 0));
    i64 lo = 0, hi = 0;
    b32 bad = 0;
    CHECK(doc_find_next_regex_ex(&d, STR("alpha"), 0, 1, 1, 0, 0, IDX_NONE, &lo, &hi, &bad, 0, 0));
    CHECK(lo == 0 && hi == 5);
    CHECK(doc_count_matches_regex_ex(&d, STR("alpha"), 1, 1, 0, IDX_NONE, 100, &bad, 0, 0) == 2);
    CHECK(doc_replace_all_regex_ex(&d, STR("alpha"), STR("ALPHA"), 1, 1, 0, 0, IDX_NONE, 2.0, &bad, 0, 0) == 2);
    doc_free(&d);
}

static void run_w39_core_tests(void) {
    test_w39_doc_convert_eol();
    test_w39_ensure_final_nl_undo_cursor();
    test_w39_sort_lines_trailing_nl();
    test_w39_diff_ux_forget();
    test_w39_unindexed_regex_find_count_replace();
}
