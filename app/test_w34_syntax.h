#pragma once

/*
 * app/test_w34_syntax.h — Wave 34 Syntax Highlighting Refinement Unit Tests.
 *
 * Tests multi-line SVG/XML/HTML scrolling, chunk-boundary state scanning,
 * checkpoint early-exit convergence + 4-slot ring cache, cross-language
 * lexer/state parity fixes, and Markdown fenced multi-line blocks.
 */

#define NOTE_SYN_STATE_NO_IMPL
#include "app/note_syn_state.h"
#undef NOTE_SYN_STATE_NO_IMPL

enum {
    W34_SYN_SPAN_CAP = 256,
    W34_BIG_HTML_PAD = 65500,
    W34_CONV_LINES   = 2000,
    W34_CONV_CMT_LN  = 1000,
    W34_CONV_Q_LN    = 1800,
};

static b32 w34_has_span(Str src, const SynSpan *sp, i32 n, Str tok, SynTokKind kind) {
    if (!src.data || !sp || n <= 0 || tok.len <= 0) return 0;
    for (i32 i = 0; i < n; ++i) {
        if (sp[i].kind != kind) continue;
        if (sp[i].start < 0 || sp[i].end > src.len || sp[i].end <= sp[i].start) continue;
        if (str_eq(str_slice(src, sp[i].start, sp[i].end), tok)) return 1;
    }
    return 0;
}

static void w34_check_spans_valid(Str src, const SynSpan *sp, i32 n) {
    i32 prev_end = 0;
    for (i32 i = 0; i < n; ++i) {
        CHECK(sp[i].start >= prev_end);
        CHECK(sp[i].start < sp[i].end);
        CHECK(sp[i].end <= (i32)src.len);
        CHECK(sp[i].kind < SYN_KIND_COUNT);
        prev_end = sp[i].end;
    }
}

static void test_w34_svg_xml_multiline(NoteApp *app) {
    SynSpan *sp = (SynSpan *)os_mem_alloc((usize)W34_SYN_SPAN_CAP * sizeof(SynSpan));
    CHECK(sp != 0);
    if (!sp) return;

    i32 ti = note_app_new_scratch_tab(app, 1);
    NoteTab *tab = &app->tabs[ti];
    tab->lang = SYN_LANG_XML;

    /* 1. Scrolled multi-line SVG <svg ...> and <path d="M 0 0\n L 10 10"\n fill="red"/> */
    doc_set_text_mem(&tab->doc, STR(
        "<svg\n"
        "  xmlns=\"http://www.w3.org/2000/svg\"\n"
        "  viewBox=\"0 0 100 100\">\n"
        "  <path d=\"M 0 0\n"
        "           L 10 10\"\n"
        "        fill=\"red\"/>\n"
        "</svg>\n"));

    NoteSynState s0 = note_syn_state_at_line(app, tab, 0);
    NoteSynState s1 = note_syn_state_at_line(app, tab, 1);
    NoteSynState s2 = note_syn_state_at_line(app, tab, 2);
    NoteSynState s3 = note_syn_state_at_line(app, tab, 3);
    NoteSynState s4 = note_syn_state_at_line(app, tab, 4);
    NoteSynState s5 = note_syn_state_at_line(app, tab, 5);
    NoteSynState s6 = note_syn_state_at_line(app, tab, 6);

    CHECK(s0.mode == SYN_ST_NONE);
    CHECK(s1.mode == SYN_ST_XML_TAG);
    CHECK(s2.mode == SYN_ST_XML_TAG);
    CHECK(s3.mode == SYN_ST_NONE);
    CHECK(s4.mode == SYN_ST_XML_ATTR_DQ);
    CHECK(s5.mode == SYN_ST_XML_TAG);
    CHECK(s6.mode == SYN_ST_NONE);

    Str l1 = STR("  xmlns=\"http://www.w3.org/2000/svg\"");
    i32 n1 = syn_tokenize_ex(l1, SYN_LANG_XML, s1, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(l1, sp, n1);
    CHECK(w34_has_span(l1, sp, n1, STR("xmlns"), SYN_TYPE));
    CHECK(w34_has_span(l1, sp, n1, STR("\"http://www.w3.org/2000/svg\""), SYN_STRING));

    Str l2 = STR("  viewBox=\"0 0 100 100\">");
    i32 n2 = syn_tokenize_ex(l2, SYN_LANG_XML, s2, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(l2, sp, n2);
    CHECK(w34_has_span(l2, sp, n2, STR("viewBox"), SYN_TYPE));
    CHECK(w34_has_span(l2, sp, n2, STR("\"0 0 100 100\""), SYN_STRING));
    CHECK(w34_has_span(l2, sp, n2, STR(">"), SYN_KEYWORD));

    Str l4 = STR("           L 10 10\"");
    i32 n4 = syn_tokenize_ex(l4, SYN_LANG_XML, s4, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(l4, sp, n4);
    CHECK(w34_has_span(l4, sp, n4, STR("           L 10 10\""), SYN_STRING));

    Str l5 = STR("        fill=\"red\"/>");
    i32 n5 = syn_tokenize_ex(l5, SYN_LANG_XML, s5, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(l5, sp, n5);
    CHECK(w34_has_span(l5, sp, n5, STR("fill"), SYN_TYPE));
    CHECK(w34_has_span(l5, sp, n5, STR("\"red\""), SYN_STRING));
    CHECK(w34_has_span(l5, sp, n5, STR("/>"), SYN_KEYWORD));

    /* 2. XML CDATA, PI, comment, entities, and SVG <style> / <script> */
    doc_set_text_mem(&tab->doc, STR(
        "<?xml\n"
        "  version=\"1.0\"?>\n"
        "<!--\n"
        "  block comment\n"
        "-->\n"
        "<![CDATA[\n"
        "  raw <text>\n"
        "]]>\n"
        "<style\n"
        "  type=\"text/css\">\n"
        ".cls { color: red; }\n"
        "</style>\n"
        "<script\n"
        "  type=\"application/json\">\n"
        "{\"k\": 1}\n"
        "</script>\n"
        "<text>&amp;&#x20;&nbsp;</text>\n"));

    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_XML_PI);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_BLOCK_CMT);
    CHECK(note_syn_state_at_line(app, tab, 6).mode == SYN_ST_XML_CDATA);
    CHECK(note_syn_state_at_line(app, tab, 9).mode == SYN_ST_XML_TAG);
    CHECK(note_syn_state_at_line(app, tab, 9).sub == SYN_XML_SUB_STYLE);
    CHECK(note_syn_state_at_line(app, tab, 10).mode == SYN_ST_HTML_STYLE);
    CHECK(note_syn_state_at_line(app, tab, 12).mode == SYN_ST_NONE);
    CHECK(note_syn_state_at_line(app, tab, 13).mode == SYN_ST_XML_TAG);
    CHECK(note_syn_state_at_line(app, tab, 13).sub == SYN_XML_SUB_SCRIPT);
    NoteSynState jst = note_syn_state_at_line(app, tab, 14);
    CHECK(jst.mode == SYN_ST_HTML_SCRIPT);
    CHECK(jst.depth == SYN_ST_HTML_JSON_DEPTH);
    CHECK(note_syn_state_at_line(app, tab, 16).mode == SYN_ST_NONE);

    Str pi_l = STR("  version=\"1.0\"?>");
    i32 npi = syn_tokenize_ex(pi_l, SYN_LANG_XML, note_syn_state_at_line(app, tab, 1), sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(pi_l, sp, npi, STR("version"), SYN_TYPE));
    CHECK(w34_has_span(pi_l, sp, npi, STR("?>"), SYN_PREPROC));

    Str cd_l = STR("  raw <text>\n]]>");
    i32 ncd = syn_tokenize_ex(cd_l, SYN_LANG_XML, note_syn_state_at_line(app, tab, 6), sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(cd_l, sp, ncd, STR("  raw <text>\n"), SYN_STRING));
    CHECK(w34_has_span(cd_l, sp, ncd, STR("]]>"), SYN_PREPROC));

    Str css_l = STR(".cls { color: red; }");
    i32 ncss = syn_tokenize_ex(css_l, SYN_LANG_XML, note_syn_state_at_line(app, tab, 10), sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(css_l, sp, ncss, STR("color"), SYN_TYPE));

    Str ent_l = STR("<text>&amp;&#x20;&nbsp;</text>");
    i32 nent_x = syn_tokenize_ex(ent_l, SYN_LANG_XML, syn_state_none(), sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(ent_l, sp, nent_x, STR("&amp;"), SYN_PREPROC));
    CHECK(w34_has_span(ent_l, sp, nent_x, STR("&#x20;"), SYN_PREPROC));
    CHECK(w34_has_span(ent_l, sp, nent_x, STR("&nbsp;"), SYN_PREPROC));
    i32 nent_h = syn_tokenize_ex(ent_l, SYN_LANG_HTML, syn_state_none(), sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(ent_l, sp, nent_h, STR("&amp;"), SYN_PREPROC));
    CHECK(w34_has_span(ent_l, sp, nent_h, STR("&#x20;"), SYN_PREPROC));
    CHECK(w34_has_span(ent_l, sp, nent_h, STR("&nbsp;"), SYN_PREPROC));

    note_app_close_tab(app, ti, 1);
    os_mem_free(sp);
}

static void test_w34_html_multiline_and_chunk_boundary(NoteApp *app) {
    SynSpan *sp = (SynSpan *)os_mem_alloc((usize)W34_SYN_SPAN_CAP * sizeof(SynSpan));
    CHECK(sp != 0);
    if (!sp) return;

    i32 ti = note_app_new_scratch_tab(app, 1);
    NoteTab *tab = &app->tabs[ti];
    tab->lang = SYN_LANG_HTML;

    doc_set_text_mem(&tab->doc, STR(
        "<div\n"
        "  class=\"a\n"
        "b\">\n"
        "<p>ok</p>\n"));

    NoteSynState h1 = note_syn_state_at_line(app, tab, 1);
    NoteSynState h2 = note_syn_state_at_line(app, tab, 2);
    NoteSynState h3 = note_syn_state_at_line(app, tab, 3);
    CHECK(h1.mode == SYN_ST_XML_TAG);
    CHECK(h2.mode == SYN_ST_XML_ATTR_DQ);
    CHECK(h3.mode == SYN_ST_NONE);

    Str hl2 = STR("b\">");
    i32 nh2 = syn_tokenize_ex(hl2, SYN_LANG_HTML, h2, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(hl2, sp, nh2, STR("b\""), SYN_STRING));
    CHECK(w34_has_span(hl2, sp, nh2, STR(">"), SYN_KEYWORD));

    /* Synthetic >64 KiB HTML doc with multi-line <script> straddling the 65536 chunk boundary */
    ArenaTemp sc = scratch_begin(0, 0);
    i32 cap = W34_BIG_HTML_PAD + 1024;
    u8 *big = arena_push_raw(sc.arena, u8, (usize)cap);
    i32 pos = 0;
    i64 pad_lines = 0;
    static const char kPadLine[] = "<p>01234567890123456789012345678901234567890123456789</p>\n";
    i32 plen = (i32)(sizeof(kPadLine) - 1u);
    while (pos + plen < W34_BIG_HTML_PAD) {
        mem_copy(big + pos, kPadLine, (usize)plen);
        pos += plen;
        pad_lines++;
    }
    while (pos < SYN_SCAN_CHUNK - 3) {
        big[pos++] = ' ';
    }
    static const char kStraddle[] =
        "<script\n"
        "  type=\"application/json\"\n"
        "  async>\n"
        "{\"boundary\": 1}\n"
        "</script>\n"
        "<div>tail</div>\n";
    i32 slen = (i32)(sizeof(kStraddle) - 1u);
    mem_copy(big + pos, kStraddle, (usize)slen);
    pos += slen;

    doc_set_text_mem(&tab->doc, str_make(big, pos));
    NoteSynState b_tag1 = note_syn_state_at_line(app, tab, pad_lines + 1);
    NoteSynState b_tag2 = note_syn_state_at_line(app, tab, pad_lines + 2);
    NoteSynState b_body = note_syn_state_at_line(app, tab, pad_lines + 3);
    NoteSynState b_tail = note_syn_state_at_line(app, tab, pad_lines + 5);

    CHECK(b_tag1.mode == SYN_ST_XML_TAG);
    CHECK(b_tag1.sub == SYN_XML_SUB_SCRIPT);
    CHECK(b_tag2.mode == SYN_ST_XML_TAG);
    CHECK(b_tag2.sub == SYN_XML_SUB_SCRIPT_JSON);
    CHECK(b_body.mode == SYN_ST_HTML_SCRIPT);
    CHECK(b_body.depth == SYN_ST_HTML_JSON_DEPTH);
    CHECK(b_tail.mode == SYN_ST_NONE);

    scratch_end(sc);
    note_app_close_tab(app, ti, 1);
    os_mem_free(sp);
}

static void test_w34_checkpoint_convergence(NoteApp *app) {
    i32 ti = note_app_new_scratch_tab(app, 1);
    NoteTab *tab = &app->tabs[ti];
    tab->lang = SYN_LANG_C;

    ArenaTemp sc = scratch_begin(0, 0);
    i32 cap = W34_CONV_LINES * 32;
    u8 *buf = arena_push_raw(sc.arena, u8, (usize)cap);
    i32 pos = 0;
    for (i32 ln = 0; ln < W34_CONV_LINES; ++ln) {
        Str line = STR("int val = 123;\n");
        if (ln == W34_CONV_CMT_LN) line = STR("/* block start\n");
        else if (ln == W34_CONV_CMT_LN + 3) line = STR("block end */\n");
        mem_copy(buf + pos, line.data, (usize)line.len);
        pos += (i32)line.len;
    }
    doc_set_text_mem(&tab->doc, str_make(buf, pos));

    CHECK(note_syn_state_at_line(app, tab, W34_CONV_Q_LN).mode == SYN_ST_NONE);
    CHECK(note_syn_state_at_line(app, tab, W34_CONV_CMT_LN + 1).mode == SYN_ST_BLOCK_CMT);
    NoteSynCache *c = (NoteSynCache *)tab->syn_cache;
    CHECK(c != 0);
    if (c) {
        i32 cps_before = c->cp_count;
        u32 conv_before = c->conv_count;
        CHECK(cps_before >= 14);

        /* Insert a single line near top (line 2) — must converge and preserve tail checkpoints */
        i64 ins_off = doc_offset_from_line(&tab->doc, 2);
        doc_move_cursor(&tab->doc, ins_off, 0);
        CHECK(doc_insert_text(&tab->doc, STR("int inserted = 7;\n"), 1.0, 0));

        CHECK(note_syn_state_at_line(app, tab, W34_CONV_Q_LN).mode == SYN_ST_NONE);
        CHECK(c->conv_count == conv_before + 1u);
        CHECK(c->cp_count == cps_before);
        CHECK(note_syn_state_at_line(app, tab, W34_CONV_CMT_LN + 2).mode == SYN_ST_BLOCK_CMT);
        CHECK(note_syn_state_at_line(app, tab, W34_CONV_CMT_LN + 5).mode == SYN_ST_NONE);

        /* 4-slot ring cache holds 4 distinct lines concurrently */
        NoteSynState q0 = note_syn_state_at_line(app, tab, 300);
        NoteSynState q1 = note_syn_state_at_line(app, tab, 600);
        NoteSynState q2 = note_syn_state_at_line(app, tab, W34_CONV_CMT_LN + 2);
        NoteSynState q3 = note_syn_state_at_line(app, tab, 1500);
        CHECK(q0.mode == SYN_ST_NONE && q1.mode == SYN_ST_NONE &&
              q2.mode == SYN_ST_BLOCK_CMT && q3.mode == SYN_ST_NONE);
        CHECK(note_syn_state_at_line(app, tab, 300).mode == SYN_ST_NONE);
        CHECK(note_syn_state_at_line(app, tab, W34_CONV_CMT_LN + 2).mode == SYN_ST_BLOCK_CMT);

        /* Opening block comment at line 2 stays commented until line 1005's closing delimiter */
        doc_move_cursor(&tab->doc, ins_off, 0);
        CHECK(doc_insert_text(&tab->doc, STR("/* opened\n"), 2.0, 0));
        CHECK(note_syn_state_at_line(app, tab, 500).mode == SYN_ST_BLOCK_CMT);
        CHECK(note_syn_state_at_line(app, tab, W34_CONV_Q_LN).mode == SYN_ST_NONE);

        /* Truly unclosed block comment after line 1100 cannot converge — falls back cleanly */
        i64 ins_late = doc_offset_from_line(&tab->doc, 1100);
        doc_move_cursor(&tab->doc, ins_late, 0);
        CHECK(doc_insert_text(&tab->doc, STR("/* truly unclosed\n"), 3.0, 0));
        CHECK(note_syn_state_at_line(app, tab, W34_CONV_Q_LN).mode == SYN_ST_BLOCK_CMT);
    }

    scratch_end(sc);
    note_app_close_tab(app, ti, 1);
}

static void test_w34_cross_language_parity(NoteApp *app) {
    SynSpan *sp = (SynSpan *)os_mem_alloc((usize)W34_SYN_SPAN_CAP * sizeof(SynSpan));
    CHECK(sp != 0);
    if (!sp) return;

    i32 ti = note_app_new_scratch_tab(app, 1);
    NoteTab *tab = &app->tabs[ti];

    /* 1. Number hex suffix boundary */
    Str num_s = STR("123abc 0deadbeef 0xdeadbeef 42ull 3.14f 100i32 0xFFu64");
    i32 nn = syn_tokenize(num_s, SYN_LANG_C, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(num_s, sp, nn);
    CHECK(w34_has_span(num_s, sp, nn, STR("123"), SYN_NUMBER));
    CHECK(!w34_has_span(num_s, sp, nn, STR("123abc"), SYN_NUMBER));
    CHECK(w34_has_span(num_s, sp, nn, STR("0"), SYN_NUMBER));
    CHECK(!w34_has_span(num_s, sp, nn, STR("0deadbeef"), SYN_NUMBER));
    CHECK(w34_has_span(num_s, sp, nn, STR("0xdeadbeef"), SYN_NUMBER));
    CHECK(w34_has_span(num_s, sp, nn, STR("42ull"), SYN_NUMBER));
    CHECK(w34_has_span(num_s, sp, nn, STR("3.14f"), SYN_NUMBER));
    CHECK(w34_has_span(num_s, sp, nn, STR("100i32"), SYN_NUMBER));
    CHECK(w34_has_span(num_s, sp, nn, STR("0xFFu64"), SYN_NUMBER));

    /* 2. Go raw backtick parity */
    Str go_s = STR("s := `\\`\nx := 42\n");
    i32 ngo = syn_tokenize(go_s, SYN_LANG_GO, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(go_s, sp, ngo);
    CHECK(w34_has_span(go_s, sp, ngo, STR("`\\`"), SYN_STRING));
    CHECK(w34_has_span(go_s, sp, ngo, STR("42"), SYN_NUMBER));
    tab->lang = SYN_LANG_GO;
    doc_set_text_mem(&tab->doc, go_s);
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_NONE);

    /* 3. JS regex literals & nested template ${...} */
    Str js_re = STR("const r = /a\\/b/gi; const r2 = /[\\/']/g; const ok = true;");
    i32 nre = syn_tokenize(js_re, SYN_LANG_JS, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(js_re, sp, nre);
    CHECK(w34_has_span(js_re, sp, nre, STR("/a\\/b/gi"), SYN_STRING));
    CHECK(w34_has_span(js_re, sp, nre, STR("/[\\/']/g"), SYN_STRING));
    CHECK(w34_has_span(js_re, sp, nre, STR("true"), SYN_KEYWORD));

    Str js_tpl = STR("const s = `hi ${a ? `x` : \"y\"}`;");
    i32 ntpl = syn_tokenize(js_tpl, SYN_LANG_JS, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(js_tpl, sp, ntpl);
    CHECK(w34_has_span(js_tpl, sp, ntpl, STR("`hi "), SYN_STRING));
    CHECK(w34_has_span(js_tpl, sp, ntpl, STR("${"), SYN_PUNCT));
    CHECK(w34_has_span(js_tpl, sp, ntpl, STR("`x`"), SYN_STRING));
    CHECK(w34_has_span(js_tpl, sp, ntpl, STR("\"y\""), SYN_STRING));
    CHECK(w34_has_span(js_tpl, sp, ntpl, STR("}"), SYN_PUNCT));
    CHECK(w34_has_span(js_tpl, sp, ntpl, STR("`"), SYN_STRING));

    /* 4. Python 2-char prefixes */
    Str py_s = STR("a = rf\"x\"\nb = br'y'\n");
    i32 npy = syn_tokenize(py_s, SYN_LANG_PYTHON, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(py_s, sp, npy, STR("rf\"x\""), SYN_STRING));
    CHECK(w34_has_span(py_s, sp, npy, STR("br'y'"), SYN_STRING));

    /* 5. C# verbatim @"a\b""c" and triple-quoted raw strings */
    Str cs_s = STR("var a = @\"a\\b\"\"c\";\nvar b = \"\"\"\nblock\n\"\"\";\n");
    i32 ncs = syn_tokenize(cs_s, SYN_LANG_CSHARP, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(cs_s, sp, ncs, STR("@\"a\\b\"\"c\""), SYN_STRING));
    CHECK(w34_has_span(cs_s, sp, ncs, STR("\"\"\"\nblock\n\"\"\""), SYN_STRING));
    tab->lang = SYN_LANG_CSHARP;
    doc_set_text_mem(&tab->doc, cs_s);
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_TRIPLE_DQ);
    CHECK(note_syn_state_at_line(app, tab, 4).mode == SYN_ST_NONE);

    /* 6. Rust raw strings r##"a "# b"## and multi-line */
    Str rs_s = STR("let s = r##\"a \"# b\"##;\nlet m = r#\"line1\nline2\"#;\n");
    i32 nrs = syn_tokenize(rs_s, SYN_LANG_RUST, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(rs_s, sp, nrs, STR("r##\"a \"# b\"##"), SYN_STRING));
    CHECK(w34_has_span(rs_s, sp, nrs, STR("r#\"line1\nline2\"#"), SYN_STRING));
    tab->lang = SYN_LANG_RUST;
    doc_set_text_mem(&tab->doc, rs_s);
    NoteSynState rst = note_syn_state_at_line(app, tab, 2);
    CHECK(rst.mode == SYN_ST_RAW_STR && rst.sub == SYN_RAW_RUST && rst.depth == 1u);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_NONE);

    /* 7. C++ raw string R"tag(hello)tag" */
    Str cpp_s = STR("auto s = R\"tag(hello\nworld)tag\";\nint k = 1;\n");
    i32 ncpp = syn_tokenize(cpp_s, SYN_LANG_CPP, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(cpp_s, sp, ncpp, STR("R\"tag(hello\nworld)tag\""), SYN_STRING));
    tab->lang = SYN_LANG_CPP;
    doc_set_text_mem(&tab->doc, cpp_s);
    NoteSynState cpst = note_syn_state_at_line(app, tab, 1);
    CHECK(cpst.mode == SYN_ST_RAW_STR && cpst.sub == SYN_RAW_CPP && cpst.depth == 3u);
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_NONE);

    /* 8. Lua --[=[cmt]=] and [=[str]=] */
    Str lua_s = STR("--[=[cmt\n]=]\nlocal s = [=[str\n]=]\nlocal n = 1\n");
    i32 nlua = syn_tokenize(lua_s, SYN_LANG_LUA, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(lua_s, sp, nlua, STR("--[=[cmt\n]=]"), SYN_COMMENT));
    CHECK(w34_has_span(lua_s, sp, nlua, STR("[=[str\n]=]"), SYN_STRING));
    tab->lang = SYN_LANG_LUA;
    doc_set_text_mem(&tab->doc, lua_s);
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_BLOCK_CMT);
    CHECK(note_syn_state_at_line(app, tab, 1).depth == 1u);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_RAW_STR);
    CHECK(note_syn_state_at_line(app, tab, 3).sub == SYN_RAW_LUA);
    CHECK(note_syn_state_at_line(app, tab, 4).mode == SYN_ST_NONE);

    /* 9. SQL multi-line 'it''s\nok' */
    Str sql_s = STR("SELECT 'it''s\nok' FROM t;\n");
    i32 nsql = syn_tokenize(sql_s, SYN_LANG_SQL, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(sql_s, sp, nsql, STR("'it''s\nok'"), SYN_STRING));
    tab->lang = SYN_LANG_SQL;
    doc_set_text_mem(&tab->doc, sql_s);
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_RAW_STR);
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_NONE);

    /* 10. JSON multi-line key lookahead */
    Str js_k = STR("{\"key\"\n: 1}");
    i32 njk = syn_tokenize(js_k, SYN_LANG_JSON, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(js_k, sp, njk, STR("\"key\""), SYN_FUNC));

    /* 11. C backslash line continuations (//, #define, "...") */
    Str c_lc = STR("// cont \\\nstill cmt\n#define FOO \\\n  42\nconst char *s = \"a\\\nb\";\nint ok = 1;\n");
    i32 nclc = syn_tokenize(c_lc, SYN_LANG_C, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(c_lc, sp, nclc, STR("// cont \\\nstill cmt"), SYN_COMMENT));
    CHECK(w34_has_span(c_lc, sp, nclc, STR("\"a\\\nb\""), SYN_STRING));
    tab->lang = SYN_LANG_C;
    doc_set_text_mem(&tab->doc, c_lc);
    NoteSynState lc_cmt = note_syn_state_at_line(app, tab, 1);
    NoteSynState lc_pp = note_syn_state_at_line(app, tab, 3);
    NoteSynState lc_dq = note_syn_state_at_line(app, tab, 5);
    CHECK(lc_cmt.mode == SYN_ST_LINE_CONT && lc_cmt.sub == SYN_LC_CMT);
    CHECK(lc_pp.mode == SYN_ST_LINE_CONT && lc_pp.sub == SYN_LC_PREPROC);
    CHECK(lc_dq.mode == SYN_ST_LINE_CONT && lc_dq.sub == SYN_LC_DQ);
    CHECK(note_syn_state_at_line(app, tab, 6).mode == SYN_ST_NONE);

    /* 12. YAML block scalar & ShaderLab CGPROGRAM state tracking */
    tab->lang = SYN_LANG_YAML;
    doc_set_text_mem(&tab->doc, STR("desc: |\n  line1\n  line2\nnext: 1\n"));
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_YAML_BLOCK);
    CHECK(note_syn_state_at_line(app, tab, 1).depth == 1u);
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_YAML_BLOCK);
    CHECK(note_syn_state_at_line(app, tab, 4).mode == SYN_ST_NONE);

    tab->lang = SYN_LANG_SHADER;
    doc_set_text_mem(&tab->doc, STR("SubShader {\nCGPROGRAM\n/* cmt\n*/\nfloat4 f;\nENDCG\n}\n"));
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_SHADER_CODE);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_SHADER_CODE_CMT);
    CHECK(note_syn_state_at_line(app, tab, 4).mode == SYN_ST_SHADER_CODE);
    CHECK(note_syn_state_at_line(app, tab, 6).mode == SYN_ST_NONE);

    /* 13. GDScript, ASM, DOT, Shell, Java, Zig, and JS multi-line template ${...} */
    tab->lang = SYN_LANG_GDSCRIPT;
    doc_set_text_mem(&tab->doc, STR("var s = \"\"\"\nline1\n\"\"\"\nvar x = 1\n"));
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_TRIPLE_DQ);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_NONE);

    tab->lang = SYN_LANG_ASM;
    doc_set_text_mem(&tab->doc, STR("; /* ignored\n/* real\ncmt */\nmov eax, 1\n"));
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_NONE);
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_BLOCK_CMT);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_NONE);

    tab->lang = SYN_LANG_DOT;
    doc_set_text_mem(&tab->doc, STR("digraph G {\n  a [label=\"line1\nline2\"];\n}\n"));
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_RAW_STR);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_NONE);

    tab->lang = SYN_LANG_SHELL;
    doc_set_text_mem(&tab->doc, STR("echo 'hello\nworld'\necho ok\n"));
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_RAW_STR);
    CHECK(note_syn_state_at_line(app, tab, 2).mode == SYN_ST_NONE);

    tab->lang = SYN_LANG_JAVA;
    doc_set_text_mem(&tab->doc, STR("String s = \"\"\"\nhello\n\"\"\";\nint x = 1;\n"));
    CHECK(note_syn_state_at_line(app, tab, 1).mode == SYN_ST_TRIPLE_DQ);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_NONE);

    Str zig_s = STR("const s =\n    \\\\hello world\n    \\\\second line\n;");
    i32 nzig = syn_tokenize(zig_s, SYN_LANG_ZIG, sp, W34_SYN_SPAN_CAP);
    CHECK(w34_has_span(zig_s, sp, nzig, STR("\\\\hello world"), SYN_STRING));
    CHECK(w34_has_span(zig_s, sp, nzig, STR("\\\\second line"), SYN_STRING));

    tab->lang = SYN_LANG_JS;
    doc_set_text_mem(&tab->doc, STR("const x = `start ${\n  foo({ a: 1 })\n} end`;\nconst y = 2;\n"));
    NoteSynState jbt1 = note_syn_state_at_line(app, tab, 1);
    CHECK(jbt1.mode == SYN_ST_BACKTICK && jbt1.sub == 1u);
    CHECK(note_syn_state_at_line(app, tab, 3).mode == SYN_ST_NONE);
    Str jml = STR("  foo({ a: 1 })\n} end`;");
    i32 njml = syn_tokenize_ex(jml, SYN_LANG_JS, jbt1, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(jml, sp, njml);
    CHECK(w34_has_span(jml, sp, njml, STR("foo"), SYN_FUNC));
    CHECK(w34_has_span(jml, sp, njml, STR("1"), SYN_NUMBER));
    CHECK(w34_has_span(jml, sp, njml, STR("}"), SYN_PUNCT));
    CHECK(w34_has_span(jml, sp, njml, STR(" end`"), SYN_STRING));

    note_app_close_tab(app, ti, 1);
    os_mem_free(sp);
}

static void test_w34_markdown_fenced_multiline(void) {
    SynSpan *sp = (SynSpan *)os_mem_alloc((usize)W34_SYN_SPAN_CAP * sizeof(SynSpan));
    CHECK(sp != 0);
    if (!sp) return;

    Str md_c = STR("```c\n/* multi\nline */\nint x = 1;\n```\n");
    i32 nc = syn_tokenize_markdown(md_c, 0, SYN_LANG_PLAIN, 0, 0, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(md_c, sp, nc);
    CHECK(w34_has_span(md_c, sp, nc, STR("/* multi\nline */"), SYN_COMMENT));
    CHECK(w34_has_span(md_c, sp, nc, STR("int"), SYN_TYPE));
    CHECK(w34_has_span(md_c, sp, nc, STR("1"), SYN_NUMBER));

    Str md_svg = STR(
        "```svg\n"
        "<svg\n"
        "  xmlns=\"http://www.w3.org/2000/svg\">\n"
        "  <path d=\"M 0 0\n"
        "           L 10 10\"\n"
        "        fill=\"red\"/>\n"
        "</svg>\n"
        "```\n");
    i32 ns = syn_tokenize_markdown(md_svg, 0, SYN_LANG_PLAIN, 0, 0, sp, W34_SYN_SPAN_CAP);
    w34_check_spans_valid(md_svg, sp, ns);
    CHECK(w34_has_span(md_svg, sp, ns, STR("xmlns"), SYN_TYPE));
    CHECK(w34_has_span(md_svg, sp, ns, STR("\"M 0 0\n           L 10 10\""), SYN_STRING));
    CHECK(w34_has_span(md_svg, sp, ns, STR("fill"), SYN_TYPE));

    os_mem_free(sp);
}

static void run_w34_syntax_tests(NoteApp *app) {
    NoteApp *owned = 0;
    if (!app) {
        owned = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(owned != 0);
        if (!owned) return;
        note_app_init_opts(owned, 0, 1);
        app = owned;
    }
    test_w34_svg_xml_multiline(app);
    test_w34_html_multiline_and_chunk_boundary(app);
    test_w34_checkpoint_convergence(app);
    test_w34_cross_language_parity(app);
    test_w34_markdown_fenced_multiline();
    if (owned) {
        note_app_shutdown(owned);
        os_mem_free(owned);
    }
}
