#pragma once

/* app/test_w40_codecs_word.h — Wave 40 Lane R2 regression tests for codecs,
 * exporters, prose IR, and Word inline formatting. */

static void run_w40_codecs_word_tests(void) {
    ArenaTemp sc = scratch_begin(0, 0);

    /* 1. Prose IR table splitter ignores escaped pipes \| */
    {
        Str cells[PROSE_TBL_MAX_COLS];
        i32 cols = prose_split_tbl(STR("| a \\| b | 42 |"), cells);
        CHECK(cols == 2);
        CHECK(str_eq(cells[0], STR("a \\| b")));
        CHECK(str_eq(cells[1], STR("42")));
    }

    /* 2. Word find_enclosing_tag handles ***...*** symmetrically */
    {
        Str line = STR("***hello***");
        isize s = 0;
        isize e = 0;
        CHECK(note_word_find_enclosing_tag(line, 5, STR("**"), STR("**"), &s, &e));
        CHECK(s == 0 && e == line.len);
        s = 0;
        e = 0;
        CHECK(note_word_find_enclosing_tag(line, 5, STR("*"), STR("*"), &s, &e));
        CHECK(s == 0 && e == line.len);
    }

    /* 3. RTF importer: alignment comment ends with newline, table round-trip, overflow depth */
    {
        Str rtf_al = STR("{\\rtf1\\ansi\\qc Centered\\par}");
        Str md_al = STR_EMPTY;
        CHECK(note_rtf_to_markdown(sc.arena, rtf_al, &md_al));
        CHECK(str_find(md_al, STR("<!-- align:center -->\nCentered")) >= 0);

        Str rtf_tbl = STR("{\\rtf1\\ansi\\trowd H1\\cell H2\\cell\\row\\trowd A\\cell B\\cell\\row}");
        Str md_tbl = STR_EMPTY;
        CHECK(note_rtf_to_markdown(sc.arena, rtf_tbl, &md_tbl));
        CHECK(str_find(md_tbl, STR("| H1 | H2 |\n| --- | --- |\n| A | B |\n")) >= 0);

        /* Deeply nested skip destination beyond RTF_STACK_MAX (32) must not leak */
        XmlBuf deep = {0};
        xml_buf_append_cstr(&deep, "{\\rtf1\\ansi{\\fonttbl");
        for (i32 d = 0; d < 40; ++d) xml_buf_append_cstr(&deep, "{");
        xml_buf_append_cstr(&deep, "SECRET");
        for (i32 d = 0; d < 40; ++d) xml_buf_append_cstr(&deep, "}");
        xml_buf_append_cstr(&deep, "}VISIBLE}");
        Str md_deep = STR_EMPTY;
        CHECK(note_rtf_to_markdown(sc.arena, str_make(deep.data, deep.len), &md_deep));
        CHECK(str_find(md_deep, STR("SECRET")) < 0);
        CHECK(str_find(md_deep, STR("VISIBLE")) >= 0);
        xml_buf_free(&deep);
    }

    scratch_end(sc);
}
