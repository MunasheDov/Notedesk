#pragma once

/*
 * app/test_w40_fmt_persist.h — Wave 40 Lane R5 regression tests:
 * C-family formatter (JS backtick, Rust lifetime/attr, C++ digit sep, block comment),
 * SQL formatter (dot-qualified keywords, SELECT .5),
 * CSS formatter (URL colons inside declarations),
 * Markdown formatter (inline triple-backtick code span).
 */

static void w40_fmt_expect(NoteApp *app, SynLang lang, const char *in_txt,
                           const char *must_contain) {
    i32 ti = note_app_new_scratch_tab(app, 0);
    CHECK(ti >= 0);
    NoteTab *t = &app->tabs[ti];
    t->lang = lang;
    t->lang_manual = 1;
    doc_set_text_mem_with_encoding(&t->doc, str_from_cstr(in_txt), NOTE_ENC_UTF8, 1);
    b32 ok = note_format_document(app, t, 1.0, 1);
    CHECK(ok);
    isize n = (isize)t->doc.total_bytes;
    u8 *buf = (u8 *)os_mem_alloc((usize)(n + 1));
    CHECK(buf != 0);
    doc_read_bytes(&t->doc, 0, buf, (i64)n);
    buf[n] = 0;
    Str out = str_make(buf, n);
    CHECK(str_find(out, str_from_cstr(must_contain)) >= 0);
    os_mem_free(buf);
    note_app_close_tab(app, ti, 1);
}

static void run_w40_fmt_persist_tests(void) {
    NoteApp *app = (NoteApp *)os_mem_alloc(sizeof(NoteApp));
    CHECK(app != 0);
    mem_zero(app, sizeof(NoteApp));
    note_app_init(app);
    app->use_spaces = 1;
    app->tab_width = 4;

    /* 1. JS backtick template literal with blank lines and '}' */
    w40_fmt_expect(app, SYN_LANG_JS,
                   "function f() {\nconst s = `\n\n    }\n\n`;\nreturn s;\n}\n",
                   "\n\n    }\n\n`;");

    /* 2. Rust lifetime and #[test] attribute indentation */
    w40_fmt_expect(app, SYN_LANG_RUST,
                   "fn f(x: &'static str) {\n#[test]\nfn t() {\nlet y = 1;\n}\n}\n",
                   "    #[test]\n    fn t()");

    /* 3. C++14 digit separator */
    w40_fmt_expect(app, SYN_LANG_CPP,
                   "void f() {\nint n = 1'000;\nif (n) {\nn++;\n}\n}\n",
                   "        n++;");

    /* 4. C block comment closing mid-line followed by code */
    w40_fmt_expect(app, SYN_LANG_C,
                   "void f() {\n/* a\n b */ if (x) {\ny();\n}\n}\n",
                   "        y();");

    /* 5. SQL dot-qualified keywords & SELECT .5 */
    w40_fmt_expect(app, SYN_LANG_SQL,
                   "select u.from, u.where, .5 from users u;\n",
                   "u.from");
    w40_fmt_expect(app, SYN_LANG_SQL,
                   "select u.from, u.where, .5 from users u;\n",
                   "u.where");
    w40_fmt_expect(app, SYN_LANG_SQL,
                   "select .5 from dual;\n",
                   "SELECT .5");

    /* 6. CSS URL colons inside declaration */
    w40_fmt_expect(app, SYN_LANG_CSS,
                   ":root { --api: https://localhost:8080/v1; }\n",
                   "--api: https://localhost:8080/v1;");

    /* 7. Markdown inline triple-backtick code span */
    w40_fmt_expect(app, SYN_LANG_MARKDOWN,
                   "```foo``` bar\n\n\n\n##heading\n",
                   "## heading");

    note_app_shutdown(app);
    os_mem_free(app);
}
