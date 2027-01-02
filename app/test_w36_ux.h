#pragma once

/*
 * app/test_w36_ux.h — Unit Tests for Wave 36:
 *   1. Pandoc sourceCode HTML code tables & <pre><code> rendering
 *   2. HTML WYSIWYG Home/End/navigation, read-only guards & Outline sync
 *   3. Markdown WYSIWYG visual Home/End (wrapped subrows + hidden markers)
 *   4. Internal EPUB links (__notedesk_anchors__.tsv) & jump history
 *   5. Least-surprise WYSIWYG vs Visual Preview navigation history
 *
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern NoteTab *note_html_wy_preview_tab_pub(NoteTab *tab, b32 sync_now);

enum {
    W36_WIN_W      = 640,
    W36_WIN_H      = 480,
    W36_MD_ARENA   = 64 * 1024,
    W36_TIP_CAP    = 256,
    W36_LBL_CAP    = 80,
    W36_PAD_LINES  = 24,
    W36_MIN_WRAP_N = 12,
};

/* ---- 1. HTML WYSIWYG Pandoc sourceCode Code Tables & <pre><code> ---- */

static void test_w36_html_pandoc_code_table(void) {
    static const char kPandocHtml[] =
        "<html><body>\n"
        "<h2>Using scanf()</h2>\n"
        "<p>Here is a small C example:</p>\n"
        "<table class=\"sourceCode c numberLines\"><tr class=\"sourceCode\">"
        "<td class=\"lineNumbers\"><pre>1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n</pre></td>"
        "<td class=\"sourceCode\"><pre class=\"sourceCode\"><code class=\"sourceCode c\">"
        "<span class=\"ot\">#include &lt;stdio.h&gt;</span>\n"
        "\n"
        "<span class=\"dt\">int</span> main(<span class=\"dt\">void</span>)\n"
        "{\n"
        "    <span class=\"dt\">int</span> a;\n"
        "\n"
        "    printf(<span class=\"st\">&quot;Enter an integer: &quot;</span>);\n"
        "    scanf(<span class=\"st\">&quot;%d&quot;</span>, &amp;a);\n"
        "\n"
        "    printf(<span class=\"st\">&quot;You entered %d.\\n&quot;</span>, a);\n"
        "    <span class=\"kw\">return</span> <span class=\"dv\">0</span>;\n"
        "}</code></pre></td></tr></table>\n"
        "<p>Sample run 1:</p>\n"
        "<pre><code>$ ./example1\n"
        "Enter an integer: 42\n"
        "You entered 42.</code></pre>\n"
        "<p>Sample run 2:</p>\n"
        "<pre>\n<code>$ ./example1\n"
        "Enter an integer: -7\n"
        "You entered -7.</code></pre>\n"
        "</body></html>\n";

    Arena a = arena_create(W36_MD_ARENA);
    Str md = STR_EMPTY;
    CHECK(note_html_to_markdown(&a, str_from_cstr(kPandocHtml), &md));
    CHECK(md.len > 0);

    /* Must NOT turn code table into a pipe table of line numbers */
    CHECK(str_find(md, STR("| 1 2 3 4 5")) < 0);
    CHECK(str_find(md, STR("| --- |")) < 0);

    /* Must emit fenced C code block preserving blank lines, 4-space indent & entities */
    CHECK(str_find(md, STR("```c\n#include <stdio.h>\n\nint main(void)\n{\n    int a;\n")) >= 0);
    CHECK(str_find(md, STR("    scanf(\"%d\", &a);")) >= 0);
    CHECK(str_find(md, STR("    printf(\"You entered %d.\\n\", a);")) >= 0);
    CHECK(str_find(md, STR("    return 0;\n}\n```")) >= 0);

    /* Both plain <pre><code> blocks preserved verbatim without spurious leading blank line */
    CHECK(str_find(md, STR("```\n$ ./example1\nEnter an integer: 42\nYou entered 42.\n```")) >= 0);
    CHECK(str_find(md, STR("```\n$ ./example1\nEnter an integer: -7\nYou entered -7.\n```")) >= 0);

    /* Real multi-row data table with <td><pre> stays a table and does not leak pre_depth */
    static const char kDataTbl[] =
        "<table><tr><th>Cmd</th><th>Out</th></tr>"
        "<tr><td><code>ls</code></td><td><pre>foo.c\nbar.h</pre></td></tr></table>"
        "<p>After <b>bold</b> text.</p>";
    Str md2 = STR_EMPTY;
    CHECK(note_html_to_markdown(&a, str_from_cstr(kDataTbl), &md2));
    CHECK(str_find(md2, STR("| Cmd | Out |")) >= 0);
    CHECK(str_find(md2, STR("| `ls` | `foo.c` `bar.h` |")) >= 0);
    CHECK(str_find(md2, STR("After **bold** text.")) >= 0);

    /* Pandoc <a href="#cb1-1"></a> and <b> inside <pre> must not inject Markdown noise */
    static const char kCbAnch[] =
        "<div class=\"sourceCode c\"><pre><code>"
        "<span id=\"cb1-1\"><a href=\"#cb1-1\" aria-hidden=\"true\"></a><b>int</b> x = 1;</span>\r\n"
        "<span id=\"cb1-2\"><a href=\"#cb1-2\"></a>return x;</span>"
        "</code></pre></div>";
    Str md3 = STR_EMPTY;
    CHECK(note_html_to_markdown(&a, str_from_cstr(kCbAnch), &md3));
    CHECK(str_find(md3, STR("```c\nint x = 1;\nreturn x;\n```")) >= 0);
    CHECK(str_find(md3, STR("#cb1-1")) < 0);
    CHECK(str_find(md3, STR("**int**")) < 0);
    CHECK(str_find(md3, STR("\r")) < 0);

    /* Body containing triple backticks switches fence to ~~~ */
    static const char kBacktickBody[] = "<pre><code>Use ``` fences here</code></pre>";
    Str md4 = STR_EMPTY;
    CHECK(note_html_to_markdown(&a, str_from_cstr(kBacktickBody), &md4));
    CHECK(str_find(md4, STR("~~~\nUse ``` fences here\n~~~")) >= 0);

    /* Classless single-row layout table with gutter digits + multi-line <pre> */
    static const char kClassless[] =
        "<table><tr><td><pre>1\n2\n</pre></td>"
        "<td><pre>int k = 7;\nreturn k;</pre></td></tr></table>";
    Str md5 = STR_EMPTY;
    CHECK(note_html_to_markdown(&a, str_from_cstr(kClassless), &md5));
    CHECK(str_find(md5, STR("| --- |")) < 0);
    CHECK(str_find(md5, STR("int k = 7;\nreturn k;")) >= 0);

    arena_destroy(&a);
}

/* ---- 2. HTML WYSIWYG Home/End, Selection, Copy, Read-Only & Outline ---- */

static void test_w36_html_wy_keys_and_readonly(void) {
    mock_vfs_reset();
    static const char kHtml[] =
        "<html><body>\n"
        "<h1>Alpha Heading</h1>\n"
        "<p>First paragraph line.</p>\n"
        "<h2>Beta Section</h2>\n"
        "<p>Second paragraph line.</p>\n"
        "</body></html>\n";
    CHECK(mock_vfs_put("/w36/page.html", (const u8 *)kHtml, (isize)sizeof(kHtml) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    app->default_wysiwyg = 1;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W36_WIN_W, W36_WIN_H, 10.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/w36/page.html", 0) >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab && tab->view_id != VIEW_HTML_WYSIWYG) (void)note_tab_set_view(app, tab, VIEW_HTML_WYSIWYG);
    CHECK(tab && tab->view_id == VIEW_HTML_WYSIWYG);

    w24_step(app, &fr, 0);
    NoteTab *pt = note_html_wy_preview_tab_pub(tab, 1);
    CHECK(pt != 0 && pt->view_id == VIEW_MD_HYBRID);
    if (tab && pt) {
        u64 orig_gen = tab->doc.edit_gen;
        i64 orig_bytes = tab->doc.total_bytes;
        i64 ls0 = 0, le0 = 0;
        doc_line_bounds(&pt->doc, 0, &ls0, &le0, 0);

        /* End -> EOL of heading line 0 ("# Alpha Heading") */
        w24_send_key(app, &fr, OS_KEY_END, 0);
        CHECK(pt->doc.cursor == le0);

        /* Home -> after "# " marker (offset 2), NOT byte 0 (read-only) */
        w24_send_key(app, &fr, OS_KEY_HOME, 0);
        CHECK(pt->doc.cursor == ls0 + 2);

        /* Second Home stays at visible start (read-only does not jump behind hidden marker) */
        w24_send_key(app, &fr, OS_KEY_HOME, 0);
        CHECK(pt->doc.cursor == ls0 + 2);

        /* Shift+End selects "Alpha Heading" and Ctrl+C copies it */
        w24_send_key(app, &fr, OS_KEY_END, OS_MOD_SHIFT);
        CHECK(pt->doc.has_sel == 1);
        w24_send_key(app, &fr, OS_KEY_C, OS_MOD_CTRL);
        ArenaTemp sc = scratch_begin(0, 0);
        Str clip = os_clipboard_get(sc.arena);
        CHECK(str_eq(clip, STR("Alpha Heading")));
        scratch_end(sc);

        /* Ctrl+End -> EOF, Ctrl+Home -> BOF, Down -> next line */
        w24_send_key(app, &fr, OS_KEY_END, OS_MOD_CTRL);
        CHECK(pt->doc.cursor == pt->doc.total_bytes);
        w24_send_key(app, &fr, OS_KEY_HOME, OS_MOD_CTRL);
        CHECK(pt->doc.cursor == 0);
        w24_send_key(app, &fr, OS_KEY_DOWN, 0);
        CHECK(doc_line_from_offset(&pt->doc, pt->doc.cursor) >= 1);

        /* Typing & mutating shortcuts must NOT alter raw HTML doc or preview doc */
        u64 pt_gen = pt->doc.edit_gen;
        w24_send_text(app, &fr, STR("X"));
        w24_send_key(app, &fr, OS_KEY_D, OS_MOD_CTRL);
        w24_send_key(app, &fr, OS_KEY_Z, OS_MOD_CTRL);
        w24_send_key(app, &fr, OS_KEY_X, OS_MOD_CTRL);
        w24_send_key(app, &fr, OS_KEY_V, OS_MOD_CTRL);
        w24_send_key(app, &fr, OS_KEY_BACKSPACE, 0);
        CHECK(tab->doc.dirty == 0);
        CHECK(tab->doc.edit_gen == orig_gen);
        CHECK(tab->doc.total_bytes == orig_bytes);
        CHECK(pt->doc.edit_gen == pt_gen);

        /* Outline sync pulls converted Markdown headings from preview_tab */
        char lbl[W36_LBL_CAP];
        i64 hline = IDX_NONE;
        i32 hcnt = word_outline_sync_query_pub(app, tab, 1, lbl, (isize)sizeof(lbl), &hline);
        CHECK(hcnt == 2);
        CHECK(str_eq(str_from_cstr(lbl), STR("Beta Section")));
        CHECK(hline > 0);
    }

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 3. Markdown WYSIWYG Home/End (Wrapped Subrows + Hidden Markers) ---- */

static void test_w36_md_wy_home_end(void) {
    mock_vfs_reset();
    static const char kMd[] =
        "## Heading Title\n"
        "- List item text\n"
        "alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma tau upsilon phi chi psi omega alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma\n";
    CHECK(mock_vfs_put("/w36/nav.md", (const u8 *)kMd, (isize)sizeof(kMd) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    app->default_wysiwyg = 1;
    app->word_wrap = 1;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W36_WIN_W, W36_WIN_H, 20.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/w36/nav.md", 0) >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0 && tab->view_id == VIEW_MD_HYBRID);
    w24_step(app, &fr, 0);

    if (tab) {
        /* Line 0: "## Heading Title" -> marker_len == 3 */
        i64 ls0 = 0, le0 = 0;
        doc_line_bounds(&tab->doc, 0, &ls0, &le0, 0);
        doc_move_cursor(&tab->doc, le0, 0);
        w24_send_key(app, &fr, OS_KEY_HOME, 0);
        CHECK(tab->doc.cursor == ls0 + 3);

        /* Second Home in editable WYSIWYG toggles to raw byte 0 */
        w24_send_key(app, &fr, OS_KEY_HOME, 0);
        CHECK(tab->doc.cursor == ls0);

        /* Shift+Home from EOL stops at visible content start (marker_len == 3) */
        doc_move_cursor(&tab->doc, le0, 0);
        w24_send_key(app, &fr, OS_KEY_HOME, OS_MOD_SHIFT);
        CHECK(tab->doc.cursor == ls0 + 3 && tab->doc.has_sel == 1);

        /* Line 1: "- List item text" -> marker_len == 2 */
        i64 ls1 = 0, le1 = 0;
        doc_line_bounds(&tab->doc, 1, &ls1, &le1, 0);
        doc_move_cursor(&tab->doc, le1, 0);
        w24_send_key(app, &fr, OS_KEY_HOME, 0);
        CHECK(tab->doc.cursor == ls1 + 2);

        /* Line 2: long wrapped paragraph -> visual Home/End stop at subrow boundaries first */
        i64 ls2 = 0, le2 = 0;
        doc_line_bounds(&tab->doc, 2, &ls2, &le2, 0);
        doc_move_cursor(&tab->doc, le2, 0);
        w24_send_key(app, &fr, OS_KEY_HOME, 0);
        i64 sub_start = tab->doc.cursor;
        CHECK(sub_start > ls2 && sub_start < le2);
        /* Second Home jumps to logical/first-subrow start */
        w24_send_key(app, &fr, OS_KEY_HOME, 0);
        CHECK(tab->doc.cursor == ls2);

        /* End from ls2 stops at visual subrow 0 end (< le2), second End reaches logical EOL */
        w24_send_key(app, &fr, OS_KEY_END, 0);
        i64 sub0_end = tab->doc.cursor;
        CHECK(sub0_end > ls2 && sub0_end < le2);
        w24_send_key(app, &fr, OS_KEY_END, 0);
        CHECK(tab->doc.cursor == le2);
    }

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 4. Internal EPUB Links (__notedesk_anchors__.tsv) & Jump History ---- */

static void test_w36_epub_links_and_jump_history(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    Arena a = arena_create(W36_MD_ARENA);
    XmlBuf ch1;
    mem_zero(&ch1, sizeof(ch1));
    (void)xml_buf_append_raw(&ch1, STR(
        "<html><body><h1>Chapter One</h1>"
        "<p>See <a href=\"ch2.xhtml#sec1\">Section One</a>, "
        "<a href=\"#fn1\">local note</a>, and "
        "<a href=\"../Text/notes.xhtml#n1\">[1]</a>.</p>"));
    for (i32 i = 0; i < W36_PAD_LINES; ++i) {
        (void)xml_buf_append_raw(&ch1, STR("<p>Filler paragraph line for scroll distance.</p>"));
    }
    (void)xml_buf_append_raw(&ch1, STR("<p id=\"fn1\">Footnote one body text.</p></body></html>"));

    ZipWriter zw;
    zip_writer_init(&zw);
    CHECK(zip_writer_add(&zw, STR("mimetype"), STR("application/epub+zip"), 0));
    CHECK(zip_writer_add(&zw, STR("META-INF/container.xml"), STR(
        "<?xml version=\"1.0\"?>"
        "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
        "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>"
        "</rootfiles></container>"), 1));
    CHECK(zip_writer_add(&zw, STR("OEBPS/content.opf"), STR(
        "<?xml version=\"1.0\"?>"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
        "<metadata><dc:title>Link Test Book</dc:title></metadata>"
        "<manifest>"
        "<item id=\"c1\" href=\"Chapters/ch1.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"c2\" href=\"Chapters/ch2.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"nt\" href=\"Text/notes.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "</manifest>"
        "<spine><itemref idref=\"c1\"/><itemref idref=\"c2\"/><itemref idref=\"nt\"/></spine>"
        "</package>"), 1));
    CHECK(zip_writer_add(&zw, STR("OEBPS/Chapters/ch1.xhtml"), str_make(ch1.data, ch1.len), 1));
    CHECK(zip_writer_add(&zw, STR("OEBPS/Chapters/ch2.xhtml"), STR(
        "<html><body><h1>Chapter Two</h1>"
        "<p>Intro.</p>"
        "<h2 id=\"sec1\">Deep Section</h2>"
        "<p>Section body.</p></body></html>"), 1));
    CHECK(zip_writer_add(&zw, STR("OEBPS/Text/notes.xhtml"), STR(
        "<html><body><h1>Notes</h1>"
        "<p id=\"n1\">Endnote one detail.</p></body></html>"), 1));
    xml_buf_free(&ch1);

    u8 *epub_bytes = 0;
    isize epub_len = 0;
    CHECK(zip_writer_finish(&zw, &epub_bytes, &epub_len));
    zip_writer_free(&zw);
    CHECK(mock_vfs_put("/w36/book.epub", epub_bytes, epub_len));
    os_mem_free(epub_bytes);

    i32 ti = note_app_new_scratch_tab(app, 1);
    NoteTab *tab = &app->tabs[ti];
    char err[W36_TIP_CAP];
    err[0] = 0;
    CHECK(note_codec_open_into_tab(app, tab, "/w36/book.epub", err, (isize)sizeof(err)));
    CHECK(tab->codec_id == CODEC_ID_EPUB);

    /* Anchors TSV persisted and internal links rewritten & sanitized */
    const NoteAsset *anc = note_asset_store_find(tab->assets, STR("__notedesk_anchors__.tsv"));
    CHECK(anc != 0 && anc->bytes != 0 && anc->len > 0);
    if (anc && anc->bytes) {
        Str atsv = str_make(anc->bytes, anc->len);
        CHECK(str_find(atsv, STR("\tOEBPS/Chapters/ch2.xhtml\tsec1\n")) >= 0);
        CHECK(str_find(atsv, STR("\tOEBPS/Chapters/ch1.xhtml\tfn1\n")) >= 0);
        CHECK(str_find(atsv, STR("\tOEBPS/Text/notes.xhtml\tn1\n")) >= 0);
    }
    CHECK(tc_doc_contains(&tab->doc, STR("[Section One](epub://OEBPS/Chapters/ch2.xhtml#sec1)")));
    CHECK(tc_doc_contains(&tab->doc, STR("[local note](epub://OEBPS/Chapters/ch1.xhtml#fn1)")));
    CHECK(tc_doc_contains(&tab->doc, STR("[1](epub://OEBPS/Text/notes.xhtml#n1)")));
    CHECK(!tc_doc_contains(&tab->doc, STR("[[1]]")));

    /* Link classification & tooltip formatting */
    CHECK(nlk_classify_target(STR("epub://OEBPS/Chapters/ch2.xhtml#sec1")) == NLK_KIND_ANCHOR);
    CHECK(nlk_classify_target(STR("#fig:1")) == NLK_KIND_ANCHOR);
    char tip[W36_TIP_CAP];
    CHECK(note_links_format_tooltip(app, tab, STR("epub://OEBPS/Chapters/ch2.xhtml#sec1"), tip, (isize)sizeof(tip)));
    CHECK(str_find(str_from_cstr(tip), STR("jump to section (line ")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("File not found")) < 0);
    CHECK(note_links_format_tooltip(app, tab, STR("epub://OEBPS/nope.xhtml#missing"), tip, (isize)sizeof(tip)));
    CHECK(str_find(str_from_cstr(tip), STR("Section not found")) >= 0);

    /* Jumping to EPUB anchor records origin & destination in history; Back returns to origin */
    i64 orig_ln = 2;
    i64 orig_off = doc_offset_from_line(&tab->doc, orig_ln);
    doc_move_cursor(&tab->doc, orig_off, 0);
    tab->top_line = 0;
    CHECK(note_links_open_target(app, tab, STR("epub://OEBPS/Chapters/ch2.xhtml#sec1")));
    i64 sec1_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    CHECK(sec1_ln > orig_ln + W36_MIN_WRAP_N);
    CHECK(note_tab_hist_can_back(tab) == 1);

    CHECK(note_tab_hist_go(app, tab, -1) == 1);
    CHECK(doc_line_from_offset(&tab->doc, tab->doc.cursor) == orig_ln);
    CHECK(note_tab_hist_can_forward(tab) == 1);
    CHECK(note_tab_hist_go(app, tab, 1) == 1);
    CHECK(doc_line_from_offset(&tab->doc, tab->doc.cursor) == sec1_ln);

    /* Cross-folder footnote [1] and same-chapter #fn1 also resolve & jump */
    CHECK(note_links_open_target(app, tab, STR("epub://OEBPS/Text/notes.xhtml#n1")));
    i64 n1_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    CHECK(n1_ln > sec1_ln);
    CHECK(note_links_open_target(app, tab, STR("epub://OEBPS/Chapters/ch1.xhtml#fn1")));
    i64 fn1_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    CHECK(fn1_ln > orig_ln && fn1_ln < sec1_ln);

    arena_destroy(&a);
    note_app_shutdown(app);
    os_mem_free(app);
    mock_vfs_reset();
}

/* ---- 5. Least-Surprise WYSIWYG vs Visual Preview Navigation History ---- */

static void test_w36_wysiwyg_history_least_surprise(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    app->default_wysiwyg = 1;

    /* Build a markdown doc with enough lines for an anchor jump */
    XmlBuf mdb;
    mem_zero(&mdb, sizeof(mdb));
    (void)xml_buf_append_raw(&mdb, STR("# Top Heading\n\n[Jump](#target-section)\n\n"));
    for (i32 i = 0; i < W36_PAD_LINES; ++i) {
        (void)xml_buf_append_raw(&mdb, STR("Body filler line.\n"));
    }
    (void)xml_buf_append_raw(&mdb, STR("## Target Section\n\nDone.\n"));
    CHECK(mock_vfs_put("/w36/notes.md", mdb.data, mdb.len));
    xml_buf_free(&mdb);
    CHECK(mock_vfs_put("/w36/other.md", (const u8 *)"# Other\n", 8));
    CHECK(mock_vfs_put("/w36/sample.html", (const u8 *)"<h1>Hi</h1><p>World</p>", 23));
    CHECK(mock_vfs_put("/w36/tri.obj", (const u8 *)"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", 32));

    /* 5a. Toggling Markdown Raw <-> WYSIWYG <-> Word does NOT pollute Back history */
    CHECK(note_app_open_path_ex(app, "/w36/notes.md", 0, 1) >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->view_id == VIEW_MD_HYBRID);
    CHECK(note_tab_hist_can_back(t) == 0);
    note_app_toggle_md_wysiwyg(app);
    CHECK(t->view_id == VIEW_RAW && note_tab_hist_can_back(t) == 0);
    note_word_toggle_mode(app);
    CHECK(t->view_id == VIEW_WORD && note_tab_hist_can_back(t) == 0);
    note_word_toggle_mode(app);
    CHECK(note_tab_hist_can_back(t) == 0);
    CHECK(note_tab_hist_count(t, 0) <= 1);

    /* 5b. Same-doc jump + toggle to Raw -> Back returns to line 0 while preserving Raw view */
    (void)note_tab_set_view(app, t, VIEW_MD_HYBRID);
    doc_move_cursor(&t->doc, 0, 0);
    CHECK(note_links_open_target(app, t, STR("#target-section")));
    CHECK(doc_line_from_offset(&t->doc, t->doc.cursor) > W36_MIN_WRAP_N);
    CHECK(note_tab_hist_can_back(t) == 1);
    note_app_toggle_md_wysiwyg(app);
    CHECK(t->view_id == VIEW_RAW);
    CHECK(note_tab_hist_go(app, t, -1) == 1);
    CHECK(doc_line_from_offset(&t->doc, t->doc.cursor) == 0);
    CHECK(t->view_id == VIEW_RAW);

    /* 5c. Cross-file Back restores the view you left notes.md in (VIEW_RAW) */
    CHECK(note_app_open_path_ex(app, "/w36/other.md", 0, 1) >= 0);
    t = note_app_active_tab(app);
    CHECK(t != 0 && cstr_eq(t->path, "/w36/other.md"));
    CHECK(note_tab_hist_go(app, t, -1) == 1);
    t = note_app_active_tab(app);
    CHECK(t != 0 && cstr_eq(t->path, "/w36/notes.md") && t->view_id == VIEW_RAW);

    /* 5d. HTML WYSIWYG <-> Raw does NOT push history */
    i32 hi = note_app_open_path_ex(app, "/w36/sample.html", 0, 0);
    CHECK(hi >= 0);
    NoteTab *ht = &app->tabs[hi];
    app->active_tab = hi;
    CHECK(ht->view_id == VIEW_HTML_WYSIWYG && note_tab_hist_can_back(ht) == 0);
    note_html_wysiwyg_toggle(app);
    CHECK(ht->view_id == VIEW_RAW && note_tab_hist_can_back(ht) == 0);
    note_html_wysiwyg_toggle(app);
    CHECK(ht->view_id == VIEW_HTML_WYSIWYG && note_tab_hist_can_back(ht) == 0);

    /* 5e. Visual Preview <-> Raw STILL pushes history and Back returns to 3D Preview */
    i32 oi = note_app_open_path_ex(app, "/w36/tri.obj", 0, 0);
    CHECK(oi >= 0);
    NoteTab *ot = &app->tabs[oi];
    app->active_tab = oi;
    CHECK(ot->view_id == VIEW_VISUAL_PREVIEW && note_tab_hist_can_back(ot) == 0);
    CHECK(note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, 10.0) == 1);
    CHECK(ot->view_id == VIEW_RAW && note_tab_hist_can_back(ot) == 1);
    CHECK(note_tab_hist_go(app, ot, -1) == 1);
    CHECK(ot->view_id == VIEW_VISUAL_PREVIEW);

    note_app_shutdown(app);
    os_mem_free(app);
    mock_vfs_reset();
}

static void run_w36_ux_tests(NoteApp *app) {
    (void)app;
    test_w36_html_pandoc_code_table();
    test_w36_html_wy_keys_and_readonly();
    test_w36_md_wy_home_end();
    test_w36_epub_links_and_jump_history();
    test_w36_wysiwyg_history_least_surprise();
}
