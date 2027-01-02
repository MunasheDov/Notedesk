/* Wave 26 UX unit tests: Floating Help, SQLite BLOBs, HTML Links, Line Numbers, EPUB TOC, HTML Embedded Syntax, Sheet Refs. */
#pragma once

#include "base/base_zip.h"
#include "app/note_links_ext.h"
#define NOTE_SYN_STATE_NO_IMPL
#include "app/note_syn_state.h"
#undef NOTE_SYN_STATE_NO_IMPL

/* ---- Shared Helpers ---- */

static b32 w26_has_span_kind(Str line, const SynSpan *sp, i32 n, Str tok_text, SynTokKind kind) {
    if (!line.data || !sp || n <= 0 || tok_text.len <= 0) return 0;
    for (i32 i = 0; i < n; ++i) {
        if (sp[i].kind != kind) continue;
        if (sp[i].start < 0 || sp[i].end > line.len || sp[i].end <= sp[i].start) continue;
        Str slice = str_slice(line, sp[i].start, sp[i].end);
        if (str_eq(slice, tok_text)) return 1;
    }
    return 0;
}

static b32 w26_parse_toc_tsv_row(Str line, i64 *out_lvl, i64 *out_ln, Str *out_title) {
    isize t1 = str_find(line, STR("\t"));
    if (t1 <= 0) return 0;
    Str rest = str_slice(line, t1 + 1, line.len);
    isize t2 = str_find(rest, STR("\t"));
    if (t2 <= 0) return 0;
    Str s_lvl = str_slice(line, 0, t1);
    Str s_ln = str_slice(rest, 0, t2);
    Str s_title = str_slice(rest, t2 + 1, rest.len);
    i64 lvl = 0;
    i64 ln = 0;
    if (!str_parse_i64(s_lvl, &lvl) || !str_parse_i64(s_ln, &ln)) return 0;
    if (out_lvl) *out_lvl = lvl;
    if (out_ln) *out_ln = ln;
    if (out_title) *out_title = s_title;
    return 1;
}

/* ---- 1. Floating Help Subwindow (note_help_float_*) ---- */

static void test_w26_help_float(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    /* Closed by default */
    CHECK(note_help_float_is_open(app) == 0);
    CHECK(note_help_float_blocks_point(app, 1280, 720, 1.0f, 640, 360) == 0);

    /* Open spreadsheet cheatsheet */
    note_help_float_set_open(app, 1, 1);
    CHECK(note_help_float_is_open(app) == 1);
    CHECK(app->help_sheet_tab == 1);
    CHECK(app->popover == POP_HELP);

    /* Hit-test inside default centered rect vs outside */
    CHECK(note_help_float_blocks_point(app, 1280, 720, 1.0f, 640, 360) == 1);
    CHECK(note_help_float_blocks_point(app, 1280, 720, 1.0f, 5, 5) == 0);

    /* Opening Find bar (which calls note_app_close_popover) must NOT close floating help */
    note_app_open_find(app, 0);
    CHECK(app->find_open == 1);
    CHECK(note_help_float_is_open(app) == 1);
    app->find_open = 0;

    /* Opening/closing POP_SETTINGS and POP_TOOLS must NOT close floating help */
    note_app_toggle_popover(app, POP_SETTINGS);
    CHECK(app->popover == POP_SETTINGS);
    CHECK(note_help_float_is_open(app) == 1);
    note_app_close_popover(app, 1);
    CHECK(app->popover == POP_NONE);
    CHECK(note_help_float_is_open(app) == 1);

    note_app_toggle_popover(app, POP_TOOLS);
    CHECK(app->popover == POP_TOOLS);
    CHECK(note_help_float_is_open(app) == 1);
    CHECK(note_help_float_blocks_point(app, 1280, 720, 1.0f, 640, 360) == 0);
    note_app_close_popover(app, 1);
    CHECK(app->popover == POP_NONE);
    CHECK(note_help_float_is_open(app) == 1);

    /* Status-bar dropdowns (e.g. POP_INDENT) must not be occluded by help_float */
    note_app_toggle_popover(app, POP_INDENT);
    CHECK(app->popover == POP_INDENT);
    CHECK(note_help_float_is_open(app) == 1);
    CHECK(note_help_float_blocks_point(app, 1280, 720, 1.0f, 640, 360) == 0);
    note_app_close_popover(app, 1);
    CHECK(app->popover == POP_NONE);

    /* Still blocks center once other popover closes */
    CHECK(note_help_float_blocks_point(app, 1280, 720, 1.0f, 640, 360) == 1);

    /* Switching tab to general help while open keeps it open */
    note_help_float_set_open(app, 1, 0);
    CHECK(note_help_float_is_open(app) == 1);
    CHECK(app->help_sheet_tab == 0);

    /* Clean close */
    note_help_float_set_open(app, 0, 0);
    CHECK(note_help_float_is_open(app) == 0);
    CHECK(app->popover == POP_NONE);
    CHECK(note_help_float_blocks_point(app, 1280, 720, 1.0f, 640, 360) == 0);

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 2. SQLite BLOB Tabs (PNG, UTF-8 JSON, Binary Hex & Read-Only Save Guard) ---- */

static void test_w26_sqlite_blob_tabs(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    /* 2a. PNG header bytes -> Markdown WYSIWYG image tab with asset://blob.png + read-only */
    static const u8 kPngBytes[16] = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au,
        0x00u, 0x00u, 0x00u, 0x0Du, 'I', 'H', 'D', 'R',
    };
    CHECK(note_sqlite_open_blob_tab(app, "/tmp/demo.db", STR("photos"), STR("img"),
                                    7, 1, STR_EMPTY, STR_EMPTY,
                                    kPngBytes, (isize)sizeof(kPngBytes), 0));
    NoteTab *t_png = note_app_active_tab(app);
    CHECK(t_png != 0);
    if (t_png) {
        CHECK(t_png->lang == SYN_LANG_MARKDOWN);
        CHECK(t_png->md_wysiwyg == 1);
        CHECK(t_png->doc_mode == NOTE_MODE_MARKDOWN);
        CHECK(t_png->doc.dirty == 0);
        CHECK(tc_doc_contains(&t_png->doc, STR("asset://blob.png")));
        const NoteAsset *a_png = note_asset_store_find(t_png->assets, STR("blob.png"));
        CHECK(a_png != 0 && a_png->len == (isize)sizeof(kPngBytes) &&
              mem_eq(a_png->bytes, kPngBytes, sizeof(kPngBytes)));
        const NoteTabV3Ext *v3_png = note_tab_v3_get(t_png);
        CHECK(v3_png != 0);
        if (v3_png) {
            CHECK(v3_png->blob_link.active == 1);
            CHECK(v3_png->blob_link.is_readonly == 1);
        }
    }

    /* 2b. UTF-8 JSON bytes -> editable JSON tab, dirty == 0 */
    static const char kJsonBytes[] = "{\"hello\": 42}";
    CHECK(note_sqlite_open_blob_tab(app, "/tmp/demo.db", STR("records"), STR("payload"),
                                    12, 1, STR_EMPTY, STR_EMPTY,
                                    (const u8 *)kJsonBytes, (isize)(sizeof(kJsonBytes) - 1), 0));
    NoteTab *t_json = note_app_active_tab(app);
    CHECK(t_json != 0);
    if (t_json) {
        CHECK(t_json->lang == SYN_LANG_JSON);
        CHECK(t_json->hex_mode == 0);
        CHECK(t_json->doc.is_binary == 0);
        CHECK(t_json->doc.dirty == 0);
        CHECK(tc_doc_contains(&t_json->doc, STR("{\"hello\": 42}")));
        const NoteTabV3Ext *v3_json = note_tab_v3_get(t_json);
        CHECK(v3_json != 0);
        if (v3_json) {
            CHECK(v3_json->blob_link.active == 1);
            CHECK(v3_json->blob_link.is_readonly == 0);
            CHECK(v3_json->blob_link.is_hex_bin == 0);
        }
    }

    /* 2c. Arbitrary binary bytes -> VIEW_HEX + is_binary + is_hex_bin */
    static const u8 kBinBytes[8] = { 0x00u, 0x01u, 0xFFu, 0xFEu, 0x80u, 0x90u, 0x02u, 0x03u };
    CHECK(note_sqlite_open_blob_tab(app, "/tmp/demo.db", STR("blobs"), STR("raw"),
                                    99, 1, STR_EMPTY, STR_EMPTY,
                                    kBinBytes, (isize)sizeof(kBinBytes), 1));
    NoteTab *t_bin = note_app_active_tab(app);
    CHECK(t_bin != 0);
    if (t_bin) {
        CHECK(t_bin->view_id == VIEW_HEX);
        CHECK(t_bin->hex_mode == 1);
        CHECK(t_bin->doc.is_binary == 1);
        CHECK(t_bin->doc.total_bytes == (i64)sizeof(kBinBytes));
        CHECK(t_bin->doc.dirty == 0);
        const NoteTabV3Ext *v3_bin = note_tab_v3_get(t_bin);
        CHECK(v3_bin != 0);
        if (v3_bin) {
            CHECK(v3_bin->blob_link.active == 1);
            CHECK(v3_bin->blob_link.is_hex_bin == 1);
            CHECK(v3_bin->blob_link.is_readonly == 1);
        }
    }

    /* 2d. Saving a read-only blob link fails cleanly with informative status */
    if (t_png) {
        app->status_msg[0] = 0;
        CHECK(note_sqlite_save_blob_tab(app, t_png) == 0);
        CHECK(str_find(str_from_cstr(app->status_msg), STR("read-only")) >= 0);
    }
    if (t_bin) {
        app->status_msg[0] = 0;
        CHECK(note_sqlite_save_blob_tab(app, t_bin) == 0);
        CHECK(str_find(str_from_cstr(app->status_msg), STR("read-only")) >= 0);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 3. HTML Inline Links with Outer Brackets ---- */

static void test_w26_html_inline_links(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    Str html = STR(
        "<p id=\"plinks\">"
        "[<a href=\"https://discord.gg/raylib\">raylib Discord server</a>]"
        "[<a href=\"https://github.com/raysan5/raylib\">github.com/raysan5/raylib</a>]"
        "[<a href=\"https://github.com/raysan5/raylib/blob/master/src/raylib.h\">raylib.h</a>]"
        "</p>");
    Str md = STR_EMPTY;
    CHECK(note_html_to_markdown(sc.arena, html, &md));
    CHECK(md.len > 0);

    /* Outer brackets must be escaped so Markdown link parsers don't break */
    CHECK(str_find(md, STR("\\[[raylib Discord server](https://discord.gg/raylib)\\]")) >= 0);
    CHECK(str_find(md, STR("\\[[github.com/raysan5/raylib](https://github.com/raysan5/raylib)\\]")) >= 0);
    CHECK(str_find(md, STR("\\[[raylib.h](https://github.com/raysan5/raylib/blob/master/src/raylib.h)\\]")) >= 0);

    /* Escaped outer '[' at col 0 must NOT match as a link */
    NoteLinkSpan sp;
    mem_zero(&sp, sizeof(sp));
    CHECK(nlk_find_md_link_at_col(md, 0, &sp) == 0);

    /* All 3 links must parse cleanly via nlk_find_md_link_at_col */
    isize off1 = str_find(md, STR("raylib Discord server"));
    CHECK(off1 > 0);
    if (off1 > 0) {
        mem_zero(&sp, sizeof(sp));
        CHECK(nlk_find_md_link_at_col(md, (i32)off1, &sp) == 1);
        CHECK(sp.kind == NLK_KIND_WEB);
        CHECK(sp.is_md_syntax == 1);
        CHECK(str_eq(sp.target, STR("https://discord.gg/raylib")));
    }

    isize off2 = str_find(md, STR("github.com/raysan5/raylib]"));
    CHECK(off2 > 0);
    if (off2 > 0) {
        mem_zero(&sp, sizeof(sp));
        CHECK(nlk_find_md_link_at_col(md, (i32)off2, &sp) == 1);
        CHECK(sp.kind == NLK_KIND_WEB);
        CHECK(sp.is_md_syntax == 1);
        CHECK(str_eq(sp.target, STR("https://github.com/raysan5/raylib")));
    }

    isize off3 = str_find(md, STR("raylib.h]"));
    CHECK(off3 > 0);
    if (off3 > 0) {
        mem_zero(&sp, sizeof(sp));
        CHECK(nlk_find_md_link_at_col(md, (i32)off3, &sp) == 1);
        CHECK(sp.kind == NLK_KIND_WEB);
        CHECK(sp.is_md_syntax == 1);
        CHECK(str_eq(sp.target, STR("https://github.com/raysan5/raylib/blob/master/src/raylib.h")));
    }

    scratch_end(sc);
}

/* ---- 4. Default Line Numbers per Mode & Per-Tab Toggle ---- */

static void test_w26_line_numbers_by_mode(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    app->show_line_numbers = 1;
    app->code_line_numbers = 1;

    i32 idx_word = note_app_new_scratch_tab(app, 1);
    i32 idx_doc  = note_app_new_scratch_tab(app, 0);
    i32 idx_docx = note_app_new_scratch_tab(app, 0);
    i32 idx_epub = note_app_new_scratch_tab(app, 0);
    i32 idx_hwy  = note_app_new_scratch_tab(app, 0);
    i32 idx_hsrc = note_app_new_scratch_tab(app, 0);
    i32 idx_code = note_app_new_scratch_tab(app, 0);

    NoteTab *t_word = &app->tabs[idx_word];
    NoteTab *t_doc  = &app->tabs[idx_doc];
    NoteTab *t_docx = &app->tabs[idx_docx];
    NoteTab *t_epub = &app->tabs[idx_epub];
    NoteTab *t_hwy  = &app->tabs[idx_hwy];
    NoteTab *t_hsrc = &app->tabs[idx_hsrc];
    NoteTab *t_code = &app->tabs[idx_code];

    t_word->word_mode = 1;
    t_doc->doc_mode = NOTE_MODE_DOCUMENT;
    t_docx->codec_id = CODEC_ID_DOCX;
    t_epub->codec_id = CODEC_ID_EPUB;
    t_hwy->doc_mode = NOTE_MODE_HTML;
    t_hwy->md_wysiwyg = 1;
    t_hsrc->doc_mode = NOTE_MODE_HTML;
    t_hsrc->md_wysiwyg = 0;
    t_code->doc_mode = NOTE_MODE_CODE;

    /* Prose / document modes default to OFF even when global show_line_numbers == 1 */
    CHECK(note_tab_wants_line_numbers(app, t_word) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_doc) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_docx) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_epub) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_hwy) == 0);

    /* Source HTML and Code default to ON */
    CHECK(note_tab_wants_line_numbers(app, t_hsrc) == 1);
    CHECK(note_tab_wants_line_numbers(app, t_code) == 1);

    /* Toggling a Word tab flips ONLY that tab to 1 without mutating unrelated tabs */
    note_tab_toggle_line_numbers(app, t_word);
    CHECK(note_tab_wants_line_numbers(app, t_word) == 1);
    CHECK(note_tab_wants_line_numbers(app, t_doc) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_docx) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_epub) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_hwy) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_code) == 1);
    CHECK(app->show_line_numbers == 1);

    /* Toggling Word tab again flips it back to 0 */
    note_tab_toggle_line_numbers(app, t_word);
    CHECK(note_tab_wants_line_numbers(app, t_word) == 0);
    CHECK(note_tab_wants_line_numbers(app, t_code) == 1);

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 5. EPUB TOC Parsing & Structured Asset (__notedesk_toc__.tsv) ---- */

static void test_w26_epub_toc(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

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
        "<metadata><dc:title>Atlas of Light</dc:title></metadata>"
        "<manifest>"
        "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>"
        "<item id=\"ch1\" href=\"ch1.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"ch2\" href=\"ch2.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "</manifest>"
        "<spine toc=\"ncx\"><itemref idref=\"ch1\"/><itemref idref=\"ch2\"/></spine></package>"), 1));
    CHECK(zip_writer_add(&zw, STR("OEBPS/toc.ncx"), STR(
        "<?xml version=\"1.0\"?>"
        "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\">"
        "<navMap>"
        "<navPoint id=\"np1\" playOrder=\"1\">"
        "<navLabel><text>Chapter 1: Dawn</text></navLabel>"
        "<content src=\"ch1.xhtml\"/>"
        "</navPoint>"
        "<navPoint id=\"np2\" playOrder=\"2\">"
        "<navLabel><text>Chapter 2: Dusk</text></navLabel>"
        "<content src=\"ch2.xhtml\"/>"
        "<navPoint id=\"np2a\" playOrder=\"3\">"
        "<navLabel><text>Section 2.1</text></navLabel>"
        "<content src=\"ch2.xhtml#sec21\"/>"
        "</navPoint>"
        "</navPoint>"
        "</navMap></ncx>"), 1));
    CHECK(zip_writer_add(&zw, STR("OEBPS/ch1.xhtml"), STR(
        "<html><body><h1>Chapter 1: Dawn</h1>"
        "<p>Morning rises over the valley.</p></body></html>"), 1));
    CHECK(zip_writer_add(&zw, STR("OEBPS/ch2.xhtml"), STR(
        "<html><body><h1>Chapter 2: Dusk</h1>"
        "<p>Shadows lengthen across the ridge.</p>"
        "<h2 id=\"sec21\">Section 2.1</h2>"
        "<p>Stars emerge overhead.</p></body></html>"), 1));

    u8 *epub_bytes = 0;
    isize epub_len = 0;
    CHECK(zip_writer_finish(&zw, &epub_bytes, &epub_len));
    zip_writer_free(&zw);
    CHECK(mock_vfs_put("/docs/atlas_toc.epub", epub_bytes, epub_len));
    os_mem_free(epub_bytes);

    i32 ti = note_app_new_scratch_tab(app, 1);
    NoteTab *tab = &app->tabs[ti];
    char err[256];
    err[0] = 0;
    CHECK(note_codec_open_into_tab(app, tab, "/docs/atlas_toc.epub", err, (isize)sizeof(err)));
    CHECK(tab->codec_id == CODEC_ID_EPUB);

    /* Markdown contains Table of Contents block and clickable chapter links */
    CHECK(tc_doc_contains(&tab->doc, STR("## Table of Contents")));
    CHECK(tc_doc_contains(&tab->doc, STR("[Chapter 1: Dawn](#chapter-1-dawn)")));
    CHECK(tc_doc_contains(&tab->doc, STR("[Chapter 2: Dusk](#chapter-2-dusk)")));
    CHECK(tc_doc_contains(&tab->doc, STR("[Section 2.1](#section-21)")));

    /* Structured asset __notedesk_toc__.tsv exists with exact titles, levels & valid target lines */
    const NoteAsset *toc = note_asset_store_find(tab->assets, STR("__notedesk_toc__.tsv"));
    CHECK(toc != 0 && toc->bytes != 0 && toc->len > 0);
    if (toc && toc->bytes && toc->len > 0) {
        Str tsv = str_make(toc->bytes, toc->len);
        isize pos = 0;
        i32 row_n = 0;
        i64 lvls[4] = { 0, 0, 0, 0 };
        i64 lns[4] = { -1, -1, -1, -1 };
        Str titles[4] = { STR_EMPTY, STR_EMPTY, STR_EMPTY, STR_EMPTY };
        while (pos < tsv.len && row_n < 4) {
            isize eol = pos;
            while (eol < tsv.len && tsv.data[eol] != '\n') eol++;
            Str row = str_slice(tsv, pos, eol);
            pos = (eol < tsv.len) ? (eol + 1) : tsv.len;
            if (row.len <= 0) continue;
            CHECK(w26_parse_toc_tsv_row(row, &lvls[row_n], &lns[row_n], &titles[row_n]));
            row_n++;
        }
        CHECK(row_n == 3);
        CHECK(lvls[0] == 1 && str_eq(titles[0], STR("Chapter 1: Dawn")));
        CHECK(lvls[1] == 1 && str_eq(titles[1], STR("Chapter 2: Dusk")));
        CHECK(lvls[2] == 2 && str_eq(titles[2], STR("Section 2.1")));
        CHECK(lns[0] > 0 && lns[1] > lns[0] && lns[2] > lns[1]);

        /* Verify each target line in the document actually lands on its chapter/section */
        ArenaTemp sc = scratch_begin(0, 0);
        u8 *lbuf = arena_push_raw(sc.arena, u8, 512);
        for (i32 k = 0; k < 3; ++k) {
            i64 got = doc_read_line(&tab->doc, lns[k], lbuf, 512, 0, 0);
            Str line_s = (got > 0) ? str_make(lbuf, (isize)got) : STR_EMPTY;
            b32 hit = (str_find(line_s, titles[k]) >= 0) ? 1 : 0;
            if (!hit && lns[k] + 1 < doc_total_lines(&tab->doc)) {
                i64 got2 = doc_read_line(&tab->doc, lns[k] + 1, lbuf, 512, 0, 0);
                Str line_s2 = (got2 > 0) ? str_make(lbuf, (isize)got2) : STR_EMPTY;
                hit = (str_find(line_s2, titles[k]) >= 0) ? 1 : 0;
            }
            CHECK(hit == 1);
        }
        scratch_end(sc);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 6. Embedded HTML Syntax Highlighting (<style> CSS & <script> JS/JSON) ---- */

static void test_w26_html_embedded_syntax(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    SynSpan sp[64];

    /* 6a. Single-line <style>body { color: red; }</style> */
    Str css_line = STR("<style>body { color: red; display: flex; }</style>");
    i32 n_css = syn_tokenize_ex(css_line, SYN_LANG_HTML, (NoteSynState){ SYN_ST_NONE, 0u }, sp, 64);
    CHECK(n_css >= 5);
    CHECK(w26_has_span_kind(css_line, sp, n_css, STR("<style"), SYN_KEYWORD));
    CHECK(w26_has_span_kind(css_line, sp, n_css, STR("color"), SYN_TYPE));
    CHECK(w26_has_span_kind(css_line, sp, n_css, STR("display"), SYN_TYPE));
    CHECK(w26_has_span_kind(css_line, sp, n_css, STR("flex"), SYN_KEYWORD));
    CHECK(w26_has_span_kind(css_line, sp, n_css, STR("</style"), SYN_KEYWORD));

    /* 6b. Multi-line <script> via note_syn_state_at_line + syn_tokenize_ex */
    i32 ti = note_app_new_scratch_tab(app, 1);
    NoteTab *tab = &app->tabs[ti];
    tab->lang = SYN_LANG_HTML;
    doc_set_text_mem(&tab->doc, STR(
        "<script>\n"
        "const x = 42;\n"
        "/* comment */\n"
        "</script>\n"
        "<p>after</p>\n"));

    NoteSynState st0 = note_syn_state_at_line(app, tab, 0);
    NoteSynState st1 = note_syn_state_at_line(app, tab, 1);
    NoteSynState st2 = note_syn_state_at_line(app, tab, 2);
    NoteSynState st3 = note_syn_state_at_line(app, tab, 3);
    NoteSynState st4 = note_syn_state_at_line(app, tab, 4);

    CHECK(st0.mode == SYN_ST_NONE);
    CHECK(st1.mode == SYN_ST_HTML_SCRIPT);
    CHECK(st2.mode == SYN_ST_HTML_SCRIPT);
    CHECK(st3.mode == SYN_ST_HTML_SCRIPT);
    CHECK(st4.mode == SYN_ST_NONE);

    Str js_l1 = STR("const x = 42;");
    i32 n1 = syn_tokenize_ex(js_l1, SYN_LANG_HTML, st1, sp, 64);
    CHECK(w26_has_span_kind(js_l1, sp, n1, STR("const"), SYN_KEYWORD));
    CHECK(w26_has_span_kind(js_l1, sp, n1, STR("42"), SYN_NUMBER));

    Str js_l2 = STR("/* comment */");
    i32 n2 = syn_tokenize_ex(js_l2, SYN_LANG_HTML, st2, sp, 64);
    CHECK(w26_has_span_kind(js_l2, sp, n2, STR("/* comment */"), SYN_COMMENT));

    Str html_l4 = STR("<p>after</p>");
    i32 n4 = syn_tokenize_ex(html_l4, SYN_LANG_HTML, st4, sp, 64);
    CHECK(w26_has_span_kind(html_l4, sp, n4, STR("<p"), SYN_KEYWORD));
    CHECK(w26_has_span_kind(html_l4, sp, n4, STR("</p"), SYN_KEYWORD));

    /* 6c. Multi-line <script type="application/json"> */
    doc_set_text_mem(&tab->doc, STR(
        "<script type=\"application/json\">\n"
        "{\"a\": 1, \"ok\": true}\n"
        "</script>\n"
        "<div>done</div>\n"));

    NoteSynState jst1 = note_syn_state_at_line(app, tab, 1);
    NoteSynState jst3 = note_syn_state_at_line(app, tab, 3);
    CHECK(jst1.mode == SYN_ST_HTML_SCRIPT);
    CHECK(jst1.depth == SYN_ST_HTML_JSON_DEPTH);
    CHECK(jst3.mode == SYN_ST_NONE);

    Str json_l1 = STR("{\"a\": 1, \"ok\": true}");
    i32 nj = syn_tokenize_ex(json_l1, SYN_LANG_HTML, jst1, sp, 64);
    CHECK(w26_has_span_kind(json_l1, sp, nj, STR("\"a\""), SYN_FUNC));
    CHECK(w26_has_span_kind(json_l1, sp, nj, STR("1"), SYN_NUMBER));
    CHECK(w26_has_span_kind(json_l1, sp, nj, STR("\"ok\""), SYN_FUNC));
    CHECK(w26_has_span_kind(json_l1, sp, nj, STR("true"), SYN_KEYWORD));

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 7. Spreadsheet Whole-Column Refs, Header Refs, Live Rename & Formula Formatting ---- */

static void test_w26_sheet_refs_and_fmt(void) {
    NoteDoc doc;
    doc_init(&doc);
    doc_set_text_mem(&doc, STR(
        "Category,Qty,Unit Price,Subtotal\n"
        "Paid,2,10.50,=[Qty]*[Unit Price]\n"
        "Pending,3,20.00,=[Qty]*[Unit Price]\n"
        "Paid,5,4.00,=[Qty]*[Unit Price]\n"
        "Total,=SUM(B:B),=AVERAGE([Unit Price]),=SUM([Subtotal])\n"));

    char buf[128];

    /* 7a. Row-intersection =[Qty]*[Unit Price] on data rows */
    Str r1 = note_sheet_eval_cell_at_pub(&doc, ',', STR("=[Qty]*[Unit Price]"), 1, 3, 1, buf, (isize)sizeof(buf));
    CHECK(str_eq(r1, STR("21")));
    Str r2 = note_sheet_eval_cell_at_pub(&doc, ',', STR("=[Qty]*[Unit Price]"), 2, 3, 1, buf, (isize)sizeof(buf));
    CHECK(str_eq(r2, STR("60")));
    Str r3 = note_sheet_eval_cell_at_pub(&doc, ',', STR("=[Qty]*[Unit Price]"), 3, 3, 1, buf, (isize)sizeof(buf));
    CHECK(str_eq(r3, STR("20")));

    /* 7b. Whole-column refs inside col B on summary row (row 4, col 1): self-cell skipped */
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM(B:B)"), 4, 1, 1, buf, (isize)sizeof(buf)), STR("10")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM($B:$B)"), 4, 1, 1, buf, (isize)sizeof(buf)), STR("10")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM(B2:B)"), 4, 1, 1, buf, (isize)sizeof(buf)), STR("10")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM($B)"), 4, 1, 1, buf, (isize)sizeof(buf)), STR("10")));

    /* 7c. Header-name refs: bracketed, bare, AVERAGE, SUMIF */
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM([Subtotal])"), 4, 3, 1, buf, (isize)sizeof(buf)), STR("101")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=AVERAGE([Unit Price])"), 4, 2, 1, buf, (isize)sizeof(buf)), STR("11.5")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUMIF([Category], \"Paid\", [Subtotal])"), 4, 3, 1, buf, (isize)sizeof(buf)), STR("41")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM(Qty)"), 4, 1, 1, buf, (isize)sizeof(buf)), STR("10")));

    /* 7d. Unknown header -> #NAME? and IFERROR recovery -> 0 */
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=SUM([Missing])"), 4, 3, 1, buf, (isize)sizeof(buf)), STR("#NAME?")));
    CHECK(str_eq(note_sheet_eval_cell_at_pub(&doc, ',', STR("=IFERROR(SUM([Missing]), 0)"), 4, 3, 1, buf, (isize)sizeof(buf)), STR("0")));

    doc_free(&doc);

    /* 7e. Live header rename: updates [Subtotal] & bare Subtotal, leaves "Subtotal" string untouched */
    NoteDoc rdoc;
    doc_init(&rdoc);
    doc_set_text_mem(&rdoc, STR(
        "Category,Subtotal,Formula\n"
        "Paid,10,=SUM([Subtotal])\n"
        "Paid,20,=SUM(Subtotal)\n"
        "Subtotal,30,=COUNTIF([Category], \"Subtotal\")\n"));

    i32 renamed = note_sheet_rename_header_refs_pub(&rdoc, ',', 1, STR("Subtotal"), STR("Total Cost"), 1.0);
    CHECK(renamed == 2);
    CHECK(tc_doc_contains(&rdoc, STR("Paid,10,=SUM([Total Cost])")));
    CHECK(tc_doc_contains(&rdoc, STR("Paid,20,=SUM([Total Cost])")));
    CHECK(tc_doc_contains(&rdoc, STR("=COUNTIF([Category], \"Subtotal\")")));
    doc_free(&rdoc);

    /* 7f. Formula display formatting (Number, Currency, Percent, Date, Error passthrough) */
    char fbuf[128];
    CHECK(str_eq(note_sheet_format_eval_pub(STR("1234.5"), (u8)COL_FMT_NUMBER, fbuf, (isize)sizeof(fbuf)), STR("1,234.50")));
    CHECK(str_eq(note_sheet_format_eval_pub(STR("1234.5"), (u8)COL_FMT_CURRENCY, fbuf, (isize)sizeof(fbuf)), STR("$1,234.50")));
    CHECK(str_eq(note_sheet_format_eval_pub(STR("0.25"), (u8)COL_FMT_PERCENT, fbuf, (isize)sizeof(fbuf)), STR("25.0%")));
    CHECK(str_eq(note_sheet_format_eval_pub(STR("2026-12-31"), (u8)COL_FMT_DATE, fbuf, (isize)sizeof(fbuf)), STR("12/31/2026")));
    CHECK(str_eq(note_sheet_format_eval_pub(STR("25569"), (u8)COL_FMT_DATE, fbuf, (isize)sizeof(fbuf)), STR("1/1/1970")));
    CHECK(str_eq(note_sheet_format_eval_pub(STR("#DIV/0!"), (u8)COL_FMT_CURRENCY, fbuf, (isize)sizeof(fbuf)), STR("#DIV/0!")));
    CHECK(str_eq(note_sheet_format_eval_pub(STR("#NAME?"), (u8)COL_FMT_NUMBER, fbuf, (isize)sizeof(fbuf)), STR("#NAME?")));
}

static void test_w26_margins_and_checkbox_fix(void) {
    /* 8a. doc_toggle_markdown_checkbox never doubles - [ ] - [x] */
    NoteDoc doc;
    doc_init(&doc);
    doc_set_text_mem(&doc, STR("- [x] Completed task item\n- [ ] Open item\n"));
    doc.cursor = 0;
    doc.sel_anchor = 0;
    doc.has_sel = 0;
    CHECK(doc_toggle_markdown_checkbox(&doc, 0, 1.0));
    CHECK(tc_doc_contains(&doc, STR("- [ ] Completed task item\n")));
    CHECK(!tc_doc_contains(&doc, STR("- [ ] - [x]")));
    CHECK(doc_toggle_markdown_checkbox(&doc, 0, 1.1));
    CHECK(tc_doc_contains(&doc, STR("- [x] Completed task item\n")));
    doc_free(&doc);

    /* 8b. Custom physical-inch margins + config.ini round-trip + narrow collapse */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    CHECK(app->margin_custom_in >= 9.9f && app->margin_custom_in <= 10.1f);
    CHECK(note_v3_ini_apply_kv(app, STR("margin_custom_in"), STR("8.50")));
    CHECK(app->margin_custom_in >= 8.4f && app->margin_custom_in <= 8.6f);
    app->wide_margin = NOTE_MARGIN_CUSTOM;
    i32 wide_m = note_app_wide_margin_px(app, 1920, 0, 8);
    i32 narrow_m = note_app_wide_margin_px(app, 600, 0, 8);
    CHECK(wide_m > 100);
    CHECK(narrow_m == 0);
    char ini_buf[512];
    StrBuf sb = sb_from_buf(ini_buf, (isize)sizeof(ini_buf));
    note_v3_ini_write(app, &sb);
    CHECK(str_find(str_make(ini_buf, sb.len), STR("margin_custom_in = 8.50")) >= 0);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w26_ux_tests(void) {
    test_w26_help_float();
    test_w26_sqlite_blob_tabs();
    test_w26_html_inline_links();
    test_w26_line_numbers_by_mode();
    test_w26_epub_toc();
    test_w26_html_embedded_syntax();
    test_w26_sheet_refs_and_fmt();
    test_w26_margins_and_checkbox_fix();
}
