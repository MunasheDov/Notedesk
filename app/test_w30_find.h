#pragma once

/*
 * app/test_w30_find.h — Wave 1D Find & Replace Correctness & Ergonomics Tests (Pure C11).
 *
 * Covers:
 *  1. \1..\9 and $& regex replacement backreferences (base_regex_expand_replace)
 *  2. Whole-word + regex matching, counting, single/all replace, and async find parity
 *  3. Regex compile error message propagation into err_out & v3->find_regex_err_msg
 *  4. Preserve Case (ALL UPPER, all lower, Title Case, multi-word Title) for literal & regex
 *  5. Find/Replace in Selection (literal & regex; bytes outside selection untouched)
 *  6. Regex viewport highlight spans (note_find_regex_line_spans + headless frame render)
 *  7. Keyboard toggles (Alt+C/W/R/L/P, Ctrl+Alt+Enter) & Find/Replace history (Up/Down)
 */

#include "base/base_regex.h"
#include "app/note_v3_ext.h"

extern b32 doc_find_next_range_ex(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                                  b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                                  i64 *out_lo, i64 *out_hi);
extern b32 doc_replace_current_range_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                                        b32 whole_word, b32 preserve_case, i64 range_lo, i64 range_hi,
                                        f64 now_sec);
extern i32 doc_replace_all_range_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                                    b32 whole_word, b32 preserve_case, i64 range_lo, i64 range_hi,
                                    f64 now_sec);
extern b32 doc_find_next_regex_ex(const NoteDoc *d, Str pattern, i64 from_off, b32 case_sensitive,
                                  b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                                  i64 *out_lo, i64 *out_hi, b32 *out_bad_regex,
                                  char *err_out, isize err_cap);
extern i32 doc_count_matches_regex_ex(const NoteDoc *d, Str pattern, b32 case_sensitive,
                                      b32 whole_word, i64 range_lo, i64 range_hi, i32 cap,
                                      b32 *out_bad_regex, char *err_out, isize err_cap);
extern b32 doc_replace_current_regex_ex(NoteDoc *d, Str pattern, Str replacement,
                                        b32 case_sensitive, b32 whole_word, b32 preserve_case,
                                        i64 range_lo, i64 range_hi, f64 now_sec,
                                        b32 *out_bad_regex, char *err_out, isize err_cap);
extern i32 doc_replace_all_regex_ex(NoteDoc *d, Str pattern, Str replacement,
                                    b32 case_sensitive, b32 whole_word, b32 preserve_case,
                                    i64 range_lo, i64 range_hi, f64 now_sec,
                                    b32 *out_bad_regex, char *err_out, isize err_cap);
extern i32 note_find_regex_line_spans(const BaseRegex *re, Str line, b32 whole_word,
                                      BaseRegexSpan *out_spans, i32 max_spans);
extern b32 note_find_bar_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                                     f64 now_sec, b32 *out_redraw);

static void w30_test_regex_backrefs(void) {
    BaseRegex re;
    char err[ERR_CAP];
    CHECK(base_regex_compile(&re, STR("([a-z]+)_([0-9]+)"), 0, err, (isize)sizeof(err)) == 1);
    Str text = STR("prefix foo_42 suffix");
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    i32 cnt = 0;
    CHECK(base_regex_find(&re, text, 0, 1, 1, caps, &cnt) == 1);
    CHECK(cnt == 3);

    char out[128];
    isize n1 = base_regex_expand_replace(STR("\\2-\\1"), text, caps, cnt, out, (isize)sizeof(out));
    CHECK(n1 == 6);
    CHECK(str_eq(str_make(out, n1), STR("42-foo")));

    isize n2 = base_regex_expand_replace(STR("[$&] => \\1:\\2"), text, caps, cnt, out, (isize)sizeof(out));
    CHECK(str_eq(str_make(out, n2), STR("[foo_42] => foo:42")));

    /* Size query mode (out == 0) must match written length */
    isize n2_q = base_regex_expand_replace(STR("[$&] => \\1:\\2"), text, caps, cnt, 0, 0);
    CHECK(n2_q == n2);

    /* Out-of-range group \9 expands to empty cleanly; $$ and \\ stay literal */
    isize n3 = base_regex_expand_replace(STR("$$\\9\\\\\\1"), text, caps, cnt, out, (isize)sizeof(out));
    CHECK(str_eq(str_make(out, n3), STR("$\\foo")));

    base_regex_free(&re);

    /* End-to-end doc replace all with \1 and $& */
    NoteDoc d;
    doc_init(&d);
    doc_insert_text(&d, STR("cat_1 dog_2"), 1.0, 0);
    b32 bad = 0;
    i32 rep_n = doc_replace_all_regex_ex(&d, STR("([a-z]+)_([0-9]+)"), STR("\\2:\\1($&)"),
                                         1, 0, 0, 0, IDX_NONE, 2.0, &bad, err, (isize)sizeof(err));
    CHECK(bad == 0);
    CHECK(rep_n == 2);
    CHECK(doc_equals(&d, "1:cat(cat_1) 2:dog(dog_2)"));
    doc_free(&d);
}

static void w30_test_whole_word_regex_and_errors(void) {
    NoteDoc d;
    doc_init(&d);
    doc_insert_text(&d, STR("foo xfoo foox foo_1 foo"), 1.0, 0);

    b32 bad = 0;
    char err[ERR_CAP];
    i32 cnt_all = doc_count_matches_regex_ex(&d, STR("foo"), 1, 0, 0, IDX_NONE,
                                             100, &bad, err, (isize)sizeof(err));
    i32 cnt_ww = doc_count_matches_regex_ex(&d, STR("foo"), 1, 1, 0, IDX_NONE,
                                            100, &bad, err, (isize)sizeof(err));
    CHECK(bad == 0);
    CHECK(err[0] == 0);
    CHECK(cnt_all == 5);
    CHECK(cnt_ww == 2);

    /* Forward & backward whole-word regex stepping */
    i64 lo = 0;
    i64 hi = 0;
    CHECK(doc_find_next_regex_ex(&d, STR("foo"), 1, 1, 1, 0, 0, IDX_NONE,
                                 &lo, &hi, &bad, err, (isize)sizeof(err)) == 1);
    CHECK(lo == 20 && hi == 23);
    CHECK(doc_find_next_regex_ex(&d, STR("foo"), 20, 1, 1, 1, 0, IDX_NONE,
                                 &lo, &hi, &bad, err, (isize)sizeof(err)) == 1);
    CHECK(lo == 0 && hi == 3);

    /* Replace current with whole_word=1 skips non-whole-word "xfoo" */
    doc_move_cursor(&d, 4, 0);
    CHECK(doc_replace_current_regex_ex(&d, STR("foo"), STR("BAR"), 1, 1, 0,
                                       0, IDX_NONE, 2.0, &bad, err, (isize)sizeof(err)) == 1);
    CHECK(doc_equals(&d, "foo xfoo foox foo_1 BAR"));

    /* Replace all with whole_word=1 replaces only standalone "foo" */
    i32 rn = doc_replace_all_regex_ex(&d, STR("foo"), STR("Z"), 1, 1, 0,
                                      0, IDX_NONE, 3.0, &bad, err, (isize)sizeof(err));
    CHECK(rn == 1);
    CHECK(doc_equals(&d, "Z xfoo foox foo_1 BAR"));

    /* Regex compile error message propagation */
    bad = 0;
    err[0] = 0;
    CHECK(doc_find_next_regex_ex(&d, STR("[unclosed"), 0, 1, 0, 0, 0, IDX_NONE,
                                 &lo, &hi, &bad, err, (isize)sizeof(err)) == 0);
    CHECK(bad == 1);
    CHECK(err[0] != 0);

    bad = 0;
    err[0] = 0;
    CHECK(doc_count_matches_regex_ex(&d, STR("(abc"), 1, 0, 0, IDX_NONE,
                                     100, &bad, err, (isize)sizeof(err)) == 0);
    CHECK(bad == 1);
    CHECK(err[0] != 0);
    doc_free(&d);

    /* Async find whole-word regex & error message propagation into v3->find_regex_err_msg */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    doc_insert_text(&tab->doc, STR("cat scatter cat_2 cat"), 1.0, 0);

    note_async_find_request(app, tab, STR("c[a-z]+"), 1, 0, 1);
    CHECK(app->find_regex_err == 0);
    CHECK(app->find_match_count == 4);

    note_async_find_request(app, tab, STR("cat"), 1, 1, 1);
    CHECK(app->find_regex_err == 0);
    CHECK(app->find_match_count == 2);

    note_async_find_request(app, tab, STR("[broken"), 1, 0, 1);
    CHECK(app->find_regex_err == 1);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->find_regex_err_msg[0] != 0);

    note_async_find_request(app, tab, STR("cat"), 1, 0, 1);
    CHECK(app->find_regex_err == 0);
    CHECK(v3->find_regex_err_msg[0] == 0);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void w30_test_preserve_case(void) {
    /* Literal preserve case: UPPER, lower, Title */
    NoteDoc d;
    doc_init(&d);
    doc_insert_text(&d, STR("FOO foo Foo fOo"), 1.0, 0);
    i32 n = doc_replace_all_range_ex(&d, STR("foo"), STR("bar"), 0, 0, 1, 0, IDX_NONE, 1.0);
    CHECK(n == 4);
    CHECK(doc_equals(&d, "BAR bar Bar bar"));
    doc_free(&d);

    /* Multi-word Title Case preservation */
    doc_init(&d);
    doc_insert_text(&d, STR("Hello World / HELLO WORLD / hello world"), 1.0, 0);
    n = doc_replace_all_range_ex(&d, STR("hello world"), STR("good night"), 0, 0, 1, 0, IDX_NONE, 1.0);
    CHECK(n == 3);
    CHECK(doc_equals(&d, "Good Night / GOOD NIGHT / good night"));
    doc_free(&d);

    /* Single replace current with preserve case */
    doc_init(&d);
    doc_insert_text(&d, STR("Alpha BETA gamma"), 1.0, 0);
    CHECK(doc_replace_current_range_ex(&d, STR("alpha"), STR("delta"), 0, 0, 1, 0, IDX_NONE, 1.0) == 1);
    CHECK(doc_replace_current_range_ex(&d, STR("beta"), STR("omega"), 0, 0, 1, 0, IDX_NONE, 2.0) == 1);
    CHECK(doc_equals(&d, "Delta OMEGA gamma"));
    doc_free(&d);

    /* Regex replace all with preserve case */
    doc_init(&d);
    doc_insert_text(&d, STR("CAT cat Cat"), 1.0, 0);
    b32 bad = 0;
    n = doc_replace_all_regex_ex(&d, STR("c[a-z]t"), STR("dog"), 0, 0, 1,
                                 0, IDX_NONE, 1.0, &bad, 0, 0);
    CHECK(bad == 0);
    CHECK(n == 3);
    CHECK(doc_equals(&d, "DOG dog Dog"));
    doc_free(&d);
}

static void w30_test_replace_in_selection(void) {
    /* Literal Replace All in Selection leaves prefix & suffix untouched */
    NoteDoc d;
    doc_init(&d);
    doc_insert_text(&d, STR("aaa [aaa aaa] aaa"), 1.0, 0);
    i32 n = doc_replace_all_range_ex(&d, STR("aaa"), STR("bb"), 1, 0, 0, 4, 13, 1.0);
    CHECK(n == 2);
    CHECK(doc_equals(&d, "aaa [bb bb] aaa"));

    /* Scoped literal Find Next & Find Prev stay strictly inside [4, 11] */
    i64 lo = 0;
    i64 hi = 0;
    CHECK(doc_find_next_range_ex(&d, STR("aaa"), 4, 1, 0, 0, 4, 11, &lo, &hi) == 0);
    CHECK(doc_find_next_range_ex(&d, STR("bb"), 4, 1, 0, 0, 4, 11, &lo, &hi) == 1);
    CHECK(lo == 5 && hi == 7);
    CHECK(doc_find_next_range_ex(&d, STR("bb"), 11, 1, 0, 1, 4, 11, &lo, &hi) == 1);
    CHECK(lo == 8 && hi == 10);
    doc_free(&d);

    /* Regex Replace All in Selection leaves text outside selection untouched */
    doc_init(&d);
    doc_insert_text(&d, STR("id1\nid2 id3\nid4"), 1.0, 0);
    b32 bad = 0;
    n = doc_replace_all_regex_ex(&d, STR("id([0-9])"), STR("N\\1"), 1, 0, 0,
                                 4, 11, 1.0, &bad, 0, 0);
    CHECK(bad == 0);
    CHECK(n == 2);
    CHECK(doc_equals(&d, "id1\nN2 N3\nid4"));
    doc_free(&d);
}

static void w30_test_regex_viewport_highlights_and_bar_keys(void) {
    /* Direct span extraction with case-insensitive & whole-word */
    BaseRegex re;
    CHECK(base_regex_compile(&re, STR("foo[0-9]+"), 1, 0, 0) == 1);
    Str line = STR("FOO1 xfoo2 foo33 bar_foo4 foo5");
    BaseRegexSpan sp[16];
    i32 n_all = note_find_regex_line_spans(&re, line, 0, sp, 16);
    CHECK(n_all == 5);
    CHECK(sp[0].start == 0 && sp[0].end == 4);
    CHECK(sp[2].start == 11 && sp[2].end == 16);

    i32 n_ww = note_find_regex_line_spans(&re, line, 1, sp, 16);
    CHECK(n_ww == 3);
    CHECK(sp[0].start == 0 && sp[0].end == 4);
    CHECK(sp[1].start == 11 && sp[1].end == 16);
    CHECK(sp[2].start == 26 && sp[2].end == 30);
    base_regex_free(&re);

    /* Headless viewport render: regex "[0-9]+" paints highlights where literal "[0-9]+" does not */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    doc_insert_text(&tab->doc, STR("alpha 12345 beta 67890"), 1.0, 0);
    note_app_open_find(app, 1);
    textbox_set(&app->find_box, STR("[0-9]+"));

    i32 fw = 640;
    i32 fh = 320;
    u32 *px_lit = (u32 *)os_mem_calloc((usize)fw * (usize)fh, sizeof(u32));
    u32 *px_re = (u32 *)os_mem_calloc((usize)fw * (usize)fh, sizeof(u32));
    CHECK(px_lit != 0 && px_re != 0);
    OS_Input inp = {0};
    inp.win_w = fw;
    inp.win_h = fh;
    inp.focused = 1;
    inp.visible = 1;

    app->find_regex = 0;
    app->find_query_hash = 0;
    SwCanvas c_lit;
    canvas_init(&c_lit, px_lit, fw, fh);
    (void)note_app_update_and_render(app, &inp, &c_lit, 1.0);
    CHECK(app->find_match_count == 0);

    app->find_regex = 1;
    app->find_query_hash = 0;
    SwCanvas c_re;
    canvas_init(&c_re, px_re, fw, fh);
    (void)note_app_update_and_render(app, &inp, &c_re, 1.05);
    CHECK(app->find_match_count == 2);

    i32 ed_y0 = app->anchors.tabs_h + app->anchors.tool_h + app->anchors.find_h;
    i32 ed_y1 = fh - app->anchors.status_h;
    i32 diff_px = 0;
    for (i32 y = ed_y0; y < ed_y1; ++y) {
        for (i32 x = 0; x < fw; ++x) {
            if (px_lit[y * fw + x] != px_re[y * fw + x]) diff_px++;
        }
    }
    CHECK(diff_px > 0);
    os_mem_free(px_lit);
    os_mem_free(px_re);

    /* Keyboard toggles: Alt+C, Alt+W, Alt+R, Alt+P, Alt+L */
    app->focus = FOCUS_FIND;
    app->find_case_sensitive = 0;
    app->find_whole_word = 0;
    app->find_regex = 0;
    tab->doc.sel_anchor = 0;
    tab->doc.cursor = 11;
    tab->doc.has_sel = 1;

    OS_Input kinp = {0};
    kinp.key_count = 5;
    kinp.keys[0] = (OS_KeyEvent){ OS_KEY_C, OS_MOD_ALT, 0 };
    kinp.keys[1] = (OS_KeyEvent){ OS_KEY_W, OS_MOD_ALT, 0 };
    kinp.keys[2] = (OS_KeyEvent){ OS_KEY_R, OS_MOD_ALT, 0 };
    kinp.keys[3] = (OS_KeyEvent){ OS_KEY_L, OS_MOD_ALT, 0 };
    kinp.keys[4] = (OS_KeyEvent){ OS_KEY_P, OS_MOD_ALT, 0 };
    b32 redr = 0;
    CHECK(note_find_bar_handle_keys(app, tab, &kinp, 2.0, &redr) == 1);
    CHECK(redr == 1);
    CHECK(app->find_case_sensitive == 1);
    CHECK(app->find_whole_word == 1);
    CHECK(app->find_regex == 1);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3->find_in_sel == 1);
    CHECK(v3->find_sel_lo == 0 && v3->find_sel_hi == 11);
    CHECK(v3->find_preserve_case == 1);

    /* Ctrl+Alt+Enter Replace All in Selection */
    app->find_regex = 0;
    app->find_whole_word = 0;
    app->find_case_sensitive = 0;
    v3->find_preserve_case = 0;
    textbox_set(&app->find_box, STR("12345"));
    textbox_set(&app->replace_box, STR("XXXXX"));
    OS_Input ra_inp = {0};
    ra_inp.key_count = 1;
    ra_inp.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, OS_MOD_CTRL | OS_MOD_ALT, 0 };
    CHECK(note_find_bar_handle_keys(app, tab, &ra_inp, 3.0, &redr) == 1);
    CHECK(doc_equals(&tab->doc, "alpha XXXXX beta 67890"));

    /* History recall with Up / Down arrows */
    textbox_set(&app->find_box, STR("draft_q"));
    OS_Input up_inp = {0};
    up_inp.key_count = 1;
    up_inp.keys[0] = (OS_KeyEvent){ OS_KEY_UP, 0, 0 };
    CHECK(note_find_bar_handle_keys(app, tab, &up_inp, 4.0, &redr) == 1);
    CHECK(str_eq(textbox_str(&app->find_box), STR("12345")));

    OS_Input dn_inp = {0};
    dn_inp.key_count = 1;
    dn_inp.keys[0] = (OS_KeyEvent){ OS_KEY_DOWN, 0, 0 };
    CHECK(note_find_bar_handle_keys(app, tab, &dn_inp, 4.5, &redr) == 1);
    CHECK(str_eq(textbox_str(&app->find_box), STR("draft_q")));

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w30_find_tests(void) {
    w30_test_regex_backrefs();
    w30_test_whole_word_regex_and_errors();
    w30_test_preserve_case();
    w30_test_replace_in_selection();
    w30_test_regex_viewport_highlights_and_bar_keys();
}
