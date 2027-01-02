#pragma once

/*
 * app/test_w38_vis_word.h — Wave 38 Regression Tests:
 *  1. Graphviz .dot visual preview rendering (direct + full NoteVisPreview pane)
 *  2. SVG Bezier adaptive smoothness at high zoom (~224%)
 *  3. Word Mode heading alignment (center/right/left), directive-excluded word count,
 *     ruler & Reveal Codes ellipsizing smoke checks
 *  4. DOCX blockquote + incrementing ordered list + blank separator round-trip
 *  5. ODT ordered/numbered list round-trip
 */

#include "app/note_dot_preview.h"

extern void note_status_count_words_no_html_cmt(const NoteDoc *doc, i64 lo, i64 hi,
                                                i64 *out_chars, i64 *out_words, b32 *out_approx);

enum {
    TW38_VIS_W          = 360,
    TW38_VIS_H          = 260,
    TW38_SVG_W          = 240,
    TW38_SVG_H          = 240,
    TW38_ED_W           = 640,
    TW38_ED_H           = 360,
    TW38_MIN_BEZ_SEGS   = 24,
    TW38_MIN_QUAD_SEGS  = 16,
    TW38_MIN_CIRC_SEGS  = 72,
    TW38_MIN_INK_PX     = 40,
    TW38_ALIGN_SHIFT_PX = 40,
    TW38_BODY_TOP_Y     = 70,
    TW38_BODY_BOT_PAD   = 8,
    TW38_ERR_CAP        = 128,
    TW38_WORD_EXP_DIR   = 5,
    TW38_WORD_EXP_INLINE = 2,
    TW38_WORD_EXP_UNCL  = 4,
    TW38_WORD_EXP_PLAIN = 4,
    TW38_DOT_NODES_EXP  = 3,
    TW38_DOT_EDGES_EXP  = 2,
};

static const f32 TW38_ZOOM_HIGH = 2.24f;

static i32 tw38_count_non_bg(const u32 *px, i32 w, i32 y0, i32 y1, u32 bg_px) {
    i32 cnt = 0;
    for (i32 y = y0; y < y1; ++y) {
        const u32 *row = px + (usize)y * (usize)w;
        for (i32 x = 0; x < w; ++x) {
            if (row[x] != bg_px) cnt++;
        }
    }
    return cnt;
}

static void test_w38_dot_preview_render(void) {
    const char *dot_src =
        "digraph G {\n"
        "  rankdir=LR;\n"
        "  A [label=\"Start\"];\n"
        "  B [label=\"Process\"];\n"
        "  C [label=\"Done\"];\n"
        "  A -> B;\n"
        "  B -> C;\n"
        "}\n";

    /* 1. Direct note_dot_render_view check */
    u32 *px = (u32 *)os_mem_calloc((usize)TW38_VIS_W * (usize)TW38_VIS_H, sizeof(u32));
    CHECK(px != 0);
    SwCanvas c = {0};
    canvas_init(&c, px, TW38_VIS_W, TW38_VIS_H);
    NoteDotStats st = {0};
    note_dot_render_view(str_from_cstr(dot_src), &c, 1, 1.0f, 0.0f, 0.0f, &st);
    CHECK(st.node_count == TW38_DOT_NODES_EXP);
    CHECK(st.edge_count == TW38_DOT_EDGES_EXP);
    u32 bg0 = px[0];
    CHECK(tw38_count_non_bg(px, TW38_VIS_W, 0, TW38_VIS_H, bg0) >= TW38_MIN_INK_PX);

    /* 2. End-to-end NoteVisPreview pane check for .dot file (must NOT route into SVG) */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    cstr_copy_cstr(tab->path, (isize)sizeof(tab->path), "/mock/diagram.dot");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_DOT;
    doc_set_text_mem(&tab->doc, str_from_cstr(dot_src));
    CHECK(note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW));

    mem_zero(px, (usize)TW38_VIS_W * (usize)TW38_VIS_H * sizeof(u32));
    canvas_init(&c, px, TW38_VIS_W, TW38_VIS_H);
    OS_Input inp = { .focused = 1 };
    note_app_update_and_render(app, &inp, &c, 1.0);
    CHECK(tab->vis_preview != 0);
    u32 body_bg = px[(TW38_VIS_H / 2) * TW38_VIS_W + TW38_BODY_BOT_PAD];
    i32 drawn = tw38_count_non_bg(px, TW38_VIS_W, TW38_BODY_TOP_Y, TW38_VIS_H - TW38_BODY_BOT_PAD, body_bg);
    CHECK(drawn >= TW38_MIN_INK_PX);

    note_app_shutdown(app);
    os_mem_free(app);
    os_mem_free(px);
}

static void test_w38_svg_bezier_smoothness(void) {
    /* Large cubic Bezier must subdivide well past the old fixed 8-step facet limit */
    const char *cubic_svg =
        "<svg viewBox=\"0 0 400 240\">"
        "<path d=\"M 10 200 C 10 10 390 10 390 200\" fill=\"none\" stroke=\"#ff2200\" stroke-width=\"4\"/>"
        "</svg>";
    NoteSvgDoc *doc = note_svg_doc_parse(str_from_cstr(cubic_svg));
    CHECK(doc != 0 && doc->shape_count == 1);
    CHECK(doc->seg_count >= TW38_MIN_BEZ_SEGS);

    u32 *px = (u32 *)os_mem_calloc((usize)TW38_SVG_W * (usize)TW38_SVG_H, sizeof(u32));
    CHECK(px != 0);
    SwCanvas c = {0};
    canvas_init(&c, px, TW38_SVG_W, TW38_SVG_H);
    NoteSvgViewOpts opt = { .zoom = TW38_ZOOM_HIGH, .bg_mode = SVG_BG_WHITE, .dark_theme = 0 };
    NoteSvgStats st = {0};
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(tw38_count_non_bg(px, TW38_SVG_W, 0, TW38_SVG_H, px[0]) >= TW38_MIN_INK_PX);
    note_svg_doc_free(doc);

    /* Quadratic Bezier and circle also receive higher smoothness subdivision */
    const char *quad_svg =
        "<svg viewBox=\"0 0 400 240\">"
        "<path d=\"M 10 200 Q 200 10 390 200\" fill=\"none\" stroke=\"#0044ff\" stroke-width=\"3\"/>"
        "</svg>";
    doc = note_svg_doc_parse(str_from_cstr(quad_svg));
    CHECK(doc != 0 && doc->seg_count >= TW38_MIN_QUAD_SEGS);
    note_svg_doc_free(doc);

    const char *circ_svg =
        "<svg viewBox=\"0 0 200 200\">"
        "<circle cx=\"100\" cy=\"100\" r=\"80\" fill=\"#22aa44\"/>"
        "</svg>";
    doc = note_svg_doc_parse(str_from_cstr(circ_svg));
    CHECK(doc != 0 && doc->seg_count >= TW38_MIN_CIRC_SEGS);
    note_svg_doc_free(doc);

    os_mem_free(px);
}

static i32 tw38_find_heading_caret_x(NoteApp *app, NoteTab *tab, const char *md_text, i64 cur_off) {
    u32 *px = (u32 *)os_mem_calloc((usize)TW38_ED_W * (usize)TW38_ED_H, sizeof(u32));
    if (!px) return IDX_NONE;
    doc_set_text_mem(&tab->doc, str_from_cstr(md_text));
    tab->doc.cursor = cur_off;
    tab->doc.sel_anchor = cur_off;
    tab->doc.has_sel = 0;
    tab->top_line = 0;
    tab->top_subrow = 0;
    app->fast_paint.valid = 0;
    app->focus = FOCUS_EDITOR;

    SwCanvas c = {0};
    canvas_init(&c, px, TW38_ED_W, TW38_ED_H);
    OS_Input inp = { .focused = 1 };
    note_app_update_and_render(app, &inp, &c, 2.0);
    os_mem_free(px);
    return app->caret_anchor_valid ? app->caret_anchor_rect.x : IDX_NONE;
}

static void test_w38_word_heading_align_wc_and_ui(void) {
    /* 1. Word count excluding HTML comment directives */
    NoteDoc doc = {0};
    doc_init(&doc);
    i64 chars = 0, words = 0;
    b32 approx = 0;

    const char *dir_md = "<!-- align:center -->\n# Hello World\n\n<!-- pagebreak -->\nOne two three.";
    doc_set_text_mem(&doc, str_from_cstr(dir_md));
    note_status_count_words_no_html_cmt(&doc, 0, doc.total_bytes, &chars, &words, &approx);
    CHECK(!approx && words == TW38_WORD_EXP_DIR);

    const char *inl_md = "Hello <!-- hidden comment words --> world";
    doc_set_text_mem(&doc, str_from_cstr(inl_md));
    note_status_count_words_no_html_cmt(&doc, 0, doc.total_bytes, &chars, &words, &approx);
    CHECK(!approx && words == TW38_WORD_EXP_INLINE);

    const char *uncl_md = "<!-- unclosed directive\nAlpha beta";
    doc_set_text_mem(&doc, str_from_cstr(uncl_md));
    note_status_count_words_no_html_cmt(&doc, 0, doc.total_bytes, &chars, &words, &approx);
    CHECK(!approx && words == TW38_WORD_EXP_UNCL);

    const char *plain_md = "Plain text without comments";
    doc_set_text_mem(&doc, str_from_cstr(plain_md));
    note_status_count_words_no_html_cmt(&doc, 0, doc.total_bytes, &chars, &words, &approx);
    CHECK(!approx && words == TW38_WORD_EXP_PLAIN);
    doc_free(&doc);

    /* 2. Word Mode heading alignment (left vs center vs right) + ruler & Reveal Codes render */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    tab->word_mode = 1;
    tab->word_page_layout = 0;
    app->show_word_count = 1;
    app->show_reveal_codes = 1;

    const char *h_left = "<!-- align:left -->\n# Heading\n";
    const char *h_center = "<!-- align:center -->\n# Heading\n";
    const char *h_right = "<!-- align:right -->\n# Heading\n";
    i64 l_off = (i64)cstr_len("<!-- align:left -->\n# ");
    i64 c_off = (i64)cstr_len("<!-- align:center -->\n# ");
    i64 r_off = (i64)cstr_len("<!-- align:right -->\n# ");

    i32 xl = tw38_find_heading_caret_x(app, tab, h_left, l_off);
    i32 xc = tw38_find_heading_caret_x(app, tab, h_center, c_off);
    i32 xr = tw38_find_heading_caret_x(app, tab, h_right, r_off);
    CHECK(xl >= 0 && xc >= 0 && xr >= 0);
    CHECK(xc > xl + TW38_ALIGN_SHIFT_PX);
    CHECK(xr > xc + TW38_ALIGN_SHIFT_PX);

    /* Smoke test overflowing line in Reveal Codes + Word Ruler */
    const char *long_md =
        "# Very long heading with **bold** and *italic* and `inline_code` that overflows a narrow Reveal Codes panel cleanly without mid-character clipping\n";
    doc_set_text_mem(&tab->doc, str_from_cstr(long_md));
    tab->doc.cursor = 0;
    tab->doc.has_sel = 0;
    tab->word_page_layout = 1;
    u32 *px = (u32 *)os_mem_calloc((usize)TW38_ED_W * (usize)TW38_ED_H, sizeof(u32));
    CHECK(px != 0);
    SwCanvas c = {0};
    canvas_init(&c, px, TW38_ED_W, TW38_ED_H);
    OS_Input inp = { .focused = 1 };
    note_app_update_and_render(app, &inp, &c, 3.0);
    CHECK(tw38_count_non_bg(px, TW38_ED_W, 0, TW38_ED_H, px[0]) >= TW38_MIN_INK_PX);
    os_mem_free(px);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w38_docx_odt_roundtrip(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);

    const char *src_md =
        "# Main Title\n\n"
        "1. First item\n"
        "2. Second item\n"
        "3. Third item\n\n"
        "## Quote Section\n\n"
        "> Important blockquote line\n\n"
        "- Bullet one\n"
        "- Bullet two\n\n"
        "### After Bullets\n\n"
        "1. Restart one\n"
        "2. Restart two\n";
    doc_set_text_mem(&tab->doc, str_from_cstr(src_md));
    tab->lang = SYN_LANG_MARKDOWN;

    char err[TW38_ERR_CAP] = {0};

    /* 1. DOCX export -> re-import round-trip */
    CHECK(note_codec_save_tab(app, tab, "/mock/w38_rt.docx", err, TW38_ERR_CAP));
    i32 docx_idx = note_app_new_scratch_tab(app, 0);
    CHECK(docx_idx >= 0 && docx_idx < app->tab_count);
    NoteTab *imp_docx = &app->tabs[docx_idx];
    CHECK(note_codec_open_into_tab(app, imp_docx, "/mock/w38_rt.docx", err, TW38_ERR_CAP));
    CHECK(tc_doc_contains(&imp_docx->doc, STR("# Main Title")));
    CHECK(tc_doc_contains(&imp_docx->doc, STR("1. First item\n2. Second item\n3. Third item\n\n## Quote Section")));
    CHECK(!tc_doc_contains(&imp_docx->doc, STR("1. Second item")));
    CHECK(tc_doc_contains(&imp_docx->doc, STR("\n\n> Important blockquote line")));
    CHECK(tc_doc_contains(&imp_docx->doc, STR("- Bullet one\n- Bullet two\n\n### After Bullets")));
    CHECK(tc_doc_contains(&imp_docx->doc, STR("1. Restart one\n2. Restart two")));

    /* 2. ODT export -> re-import round-trip */
    CHECK(note_codec_save_tab(app, tab, "/mock/w38_rt.odt", err, TW38_ERR_CAP));
    i32 odt_idx = note_app_new_scratch_tab(app, 0);
    CHECK(odt_idx >= 0 && odt_idx < app->tab_count);
    NoteTab *imp_odt = &app->tabs[odt_idx];
    CHECK(note_codec_open_into_tab(app, imp_odt, "/mock/w38_rt.odt", err, TW38_ERR_CAP));
    CHECK(tc_doc_contains(&imp_odt->doc, STR("# Main Title")));
    CHECK(tc_doc_contains(&imp_odt->doc, STR("1. First item\n2. Second item\n3. Third item")));
    CHECK(!tc_doc_contains(&imp_odt->doc, STR("- First item")));
    CHECK(tc_doc_contains(&imp_odt->doc, STR("> Important blockquote line")));
    CHECK(tc_doc_contains(&imp_odt->doc, STR("- Bullet one\n- Bullet two")));
    CHECK(tc_doc_contains(&imp_odt->doc, STR("1. Restart one\n2. Restart two")));

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w38_vis_word_tests(void) {
    test_w38_dot_preview_render();
    test_w38_svg_bezier_smoothness();
    test_w38_word_heading_align_wc_and_ui();
    test_w38_docx_odt_roundtrip();
}
