/* Wave 27 UX unit tests: Align-center undo cursor, multi-line blockquote, WYSIWYG pending inline,
 * Settings fast-paint, spreadsheet formula syntax, live heatmap/auto-color, cell style undo, WYSIWYG previews. */
#pragma once

#include "app/note_word_shared.h"
#include "app/note_sheet_syn.h"
#include "app/note_sheet_style.h"
#include "app/note_table_ops.h"
#include "app/note_sheet_heatmap.h"

static b32 w27_doc_eq(const NoteDoc *doc, Str want) {
    if (!doc || doc->total_bytes != (i64)want.len) return 0;
    if (want.len == 0) return 1;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(sc.arena, u8, (usize)want.len);
    b32 ok = 0;
    if (buf) {
        i64 got = doc_read_bytes(doc, 0, buf, (i64)want.len);
        ok = (got == (i64)want.len && str_eq(str_make(buf, (isize)got), want)) ? 1 : 0;
    }
    scratch_end(sc);
    return ok;
}

static void w27_render_frame(NoteApp *app, OS_Input *inp) {
    enum { W27_W = 960, W27_H = 640 };
    u32 *px = (u32 *)os_mem_calloc((usize)W27_W * (usize)W27_H, sizeof(u32));
    if (!px) return;
    SwCanvas c;
    canvas_init(&c, px, W27_W, W27_H);
    (void)note_app_update_and_render(app, inp, &c, 10.0);
    os_mem_free(px);
}

/* ---- 1. Align-Center Undo Restores Exact Cursor (Not Start of Previous Line) ---- */

static void test_w27_align_center_undo_cursor(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->lang = SYN_LANG_MARKDOWN;
        tab->word_mode = 1;
        tab->md_wysiwyg = 1;
        doc_set_text_mem(&tab->doc, STR("First line\nSecond line"));
        i64 end_line2 = tab->doc.total_bytes;
        doc_move_cursor(&tab->doc, end_line2, 0);
        CHECK(tab->doc.cursor == end_line2);

        CHECK(note_word_exec_fmt(app, NOTE_WFMT_ALIGN_CENTER, 1.0));
        Str expect_aligned = STR("<!-- align:center -->\nFirst line\nSecond line");
        CHECK(w27_doc_eq(&tab->doc, expect_aligned));
        CHECK(tab->doc.cursor == expect_aligned.len);

        CHECK(note_tab_undo(tab));
        CHECK(w27_doc_eq(&tab->doc, STR("First line\nSecond line")));
        CHECK(tab->doc.cursor == end_line2);

        CHECK(note_tab_redo(tab));
        CHECK(w27_doc_eq(&tab->doc, expect_aligned));
        CHECK(tab->doc.cursor == expect_aligned.len);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 2. Blockquote Applies to All Selected Lines (Even Partially Selected) ---- */

static void test_w27_multiline_blockquote(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->lang = SYN_LANG_MARKDOWN;
        tab->word_mode = 1;
        tab->md_wysiwyg = 1;
        Str orig = STR("alpha beta\ngamma delta\nepsilon zeta");
        doc_set_text_mem(&tab->doc, orig);
        tab->doc.sel_anchor = 6;
        tab->doc.cursor = 26;
        tab->doc.has_sel = 1;

        CHECK(note_word_exec_fmt(app, NOTE_WFMT_QUOTE, 1.0));
        CHECK(w27_doc_eq(&tab->doc, STR("> alpha beta\n> gamma delta\n> epsilon zeta")));
        CHECK(tab->doc.has_sel == 1);

        CHECK(note_word_exec_fmt(app, NOTE_WFMT_QUOTE, 2.0));
        CHECK(w27_doc_eq(&tab->doc, orig));

        CHECK(note_tab_undo(tab));
        CHECK(w27_doc_eq(&tab->doc, STR("> alpha beta\n> gamma delta\n> epsilon zeta")));
        CHECK(note_tab_undo(tab));
        CHECK(w27_doc_eq(&tab->doc, orig));
        CHECK(tab->doc.sel_anchor == 6 && tab->doc.cursor == 26 && tab->doc.has_sel == 1);

        tab->doc.sel_anchor = 2;
        tab->doc.cursor = doc_offset_from_line(&tab->doc, 2);
        tab->doc.has_sel = 1;
        CHECK(note_word_exec_fmt(app, NOTE_WFMT_QUOTE, 3.0));
        CHECK(w27_doc_eq(&tab->doc, STR("> alpha beta\n> gamma delta\nepsilon zeta")));
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 3. Google-Docs-Style WYSIWYG Inline Formatting With No Selection ---- */

static void test_w27_wysiwyg_pending_inline(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->lang = SYN_LANG_MARKDOWN;
        tab->word_mode = 1;
        tab->md_wysiwyg = 1;
        doc_set_text_mem(&tab->doc, STR("Hello "));
        doc_mark_clean(&tab->doc);
        doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
        u64 gen0 = tab->doc.edit_gen;

        CHECK(note_word_exec_fmt(app, NOTE_WFMT_BOLD, 1.0));
        CHECK(note_word_exec_fmt(app, NOTE_WFMT_STRIKE, 1.0));
        CHECK(w27_doc_eq(&tab->doc, STR("Hello ")));
        CHECK(tab->doc.edit_gen == gen0);
        CHECK(tab->doc.dirty == 0);
        const NoteTabV3Ext *ext = note_tab_v3_get(tab);
        CHECK(ext != 0 && ext->pending_fmt_active == 1);
        CHECK((ext->pending_fmt_flags & (WORD_FMT_BOLD | WORD_FMT_STRIKE)) == (WORD_FMT_BOLD | WORD_FMT_STRIKE));

        OS_Input inp = {0};
        inp.focused = 1;
        inp.text_utf8[0] = 'w';
        inp.text_utf8[1] = 'o';
        inp.text_utf8[2] = 'r';
        inp.text_utf8[3] = 'l';
        inp.text_utf8[4] = 'd';
        inp.text_len = 5;
        w27_render_frame(app, &inp);
        CHECK(w27_doc_eq(&tab->doc, STR("Hello ~~**world**~~")));

        CHECK(note_word_exec_fmt(app, NOTE_WFMT_BOLD, 2.0));
        CHECK(note_word_exec_fmt(app, NOTE_WFMT_STRIKE, 2.0));
        CHECK(w27_doc_eq(&tab->doc, STR("Hello ~~**world**~~")));
        OS_Input inp2 = {0};
        inp2.focused = 1;
        inp2.text_utf8[0] = ' ';
        inp2.text_utf8[1] = 'e';
        inp2.text_utf8[2] = 'n';
        inp2.text_utf8[3] = 'd';
        inp2.text_len = 4;
        w27_render_frame(app, &inp2);
        CHECK(w27_doc_eq(&tab->doc, STR("Hello ~~**world**~~ end")));

        doc_set_text_mem(&tab->doc, STR("Hello world"));
        doc_move_cursor(&tab->doc, 8, 0);
        CHECK(note_word_exec_fmt(app, NOTE_WFMT_BOLD, 3.0));
        CHECK(w27_doc_eq(&tab->doc, STR("Hello **world**")));
        CHECK(tab->doc.cursor == 10);
        CHECK(note_word_exec_fmt(app, NOTE_WFMT_BOLD, 4.0));
        CHECK(w27_doc_eq(&tab->doc, STR("Hello world")));
        CHECK(tab->doc.cursor == 8);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 4. Spreadsheet Formula Syntax Highlighting ---- */

static void test_w27_sheet_formula_syntax(void) {
    CHECK(note_sheet_str_is_formula(STR("=SUM(A1:A10)")) == 1);
    CHECK(note_sheet_str_is_formula(STR("  =SUM(A1:A10)")) == 1);
    CHECK(note_sheet_str_is_formula(STR("Hello")) == 0);
    CHECK(note_sheet_str_is_error(STR("#DIV/0!")) == 1);
    CHECK(note_sheet_str_is_error(STR("#NAME?")) == 1);
    CHECK(note_sheet_str_is_doc_formula(STR("IF(cond, yes, [no])")) == 1);
    CHECK(note_sheet_str_is_doc_formula(STR("A1:C10")) == 1);
    CHECK(note_sheet_str_is_doc_formula(STR("[Header]")) == 1);

    Str f = STR("=SUMIF(A1:A10, \">0\", [Total]) + $B$2 * 20%");
    SynSpan sp[NSH_SYN_MAX_SPANS];
    i32 n = note_sheet_tokenize_formula(f, sp, NSH_SYN_MAX_SPANS);
    CHECK(n > 6);
    CHECK(w26_has_span_kind(f, sp, n, STR("="), SYN_KEYWORD));
    CHECK(w26_has_span_kind(f, sp, n, STR("SUMIF"), SYN_FUNC));
    CHECK(w26_has_span_kind(f, sp, n, STR("A1"), SYN_TYPE));
    CHECK(w26_has_span_kind(f, sp, n, STR("A10"), SYN_TYPE));
    CHECK(w26_has_span_kind(f, sp, n, STR("\">0\""), SYN_STRING));
    CHECK(w26_has_span_kind(f, sp, n, STR("[Total]"), SYN_TYPE));
    CHECK(w26_has_span_kind(f, sp, n, STR("$B$2"), SYN_TYPE));
    CHECK(w26_has_span_kind(f, sp, n, STR("20%"), SYN_NUMBER));

    Str err_s = STR("#DIV/0!");
    i32 ne = note_sheet_tokenize_formula(err_s, sp, NSH_SYN_MAX_SPANS);
    CHECK(w26_has_span_kind(err_s, sp, ne, STR("#DIV/0!"), SYN_PREPROC));
}

/* ---- 5. Live Formula Column Rules, String IF, Heatmap & Auto-Color ---- */

static void test_w27_sheet_live_rules_and_heatmap(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->lang = SYN_LANG_CSV;
        tab->md_wysiwyg = 1;
        tab->view_id = VIEW_TABLE;
        doc_set_text_mem(&tab->doc, STR("Val,Score,Pct,Status\n"
                                        "10,=A2*10,=0.10,=IF(A2>=20, \"Pass\", \"Fail\")\n"
                                        "20, =A3*10,=0.25,=IF(A3>=20, \"Pass\", \"Fail\")\n"
                                        "30,=A4*10,=0.40,=IF(A4>=20, \"Pass\", \"Fail\")\n"));
        char eb[64];
        Str st1 = note_sheet_eval_cell_at_pub(&tab->doc, ',', STR("=IF(A2>=20, \"Pass\", \"Fail\")"), 1, 3, 1, eb, (isize)sizeof(eb));
        CHECK(str_eq(st1, STR("Fail")));
        Str st2 = note_sheet_eval_cell_at_pub(&tab->doc, ',', STR("=IF(A3>=20, \"Pass\", \"Fail\")"), 2, 3, 1, eb, (isize)sizeof(eb));
        CHECK(str_eq(st2, STR("Pass")));
        Str sp_ev = note_sheet_eval_cell_at_pub(&tab->doc, ',', note_sheet_trim_lead(STR(" =A3*10")), 2, 1, 1, eb, (isize)sizeof(eb));
        CHECK(str_eq(sp_ev, STR("200")));

        /* Heatmap RYG on formula column 1 (100, 200, 300) */
        NoteSheetCondRule hm = {0};
        hm.col_lo = 1;
        hm.col_hi = 1;
        hm.row_lo = 1;
        hm.row_hi = -1;
        hm.op = NCOND_HEATMAP_RYG;

        NoteCellStyle cs_lo = {0}, cs_mid = {0}, cs_hi = {0};
        b32 h_lo = 0, h_mid = 0, h_hi = 0;
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &hm, 1, 1, STR("100"), STR("100"), &cs_lo, &h_lo));
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &hm, 2, 1, STR("200"), STR("200"), &cs_mid, &h_mid));
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &hm, 3, 1, STR("300"), STR("300"), &cs_hi, &h_hi));
        CHECK(h_lo && h_mid && h_hi);
        CHECK(cs_lo.bg_rgb == (u32)NCOND_HEAT_RYG_LO);
        CHECK(cs_mid.bg_rgb == (u32)NCOND_HEAT_RYG_MID);
        CHECK(cs_hi.bg_rgb == (u32)NCOND_HEAT_RYG_HI);

        /* Above Avg on formula column 1 (avg = 200 -> 300 matches, 100 does not) */
        NoteSheetCondRule abv = {0};
        abv.col_lo = 1;
        abv.col_hi = 1;
        abv.row_lo = 1;
        abv.row_hi = -1;
        abv.op = NCOND_ABOVE_AVG;
        abv.bg_rgb = 0xD9EAD3u;
        abv.flags = (u16)NCELL_F_HAS_BG;
        NoteCellStyle ca1 = {0}, ca3 = {0};
        b32 ha1 = 0, ha3 = 0;
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &abv, 1, 1, STR("100"), STR("100"), &ca1, &ha1) == 0);
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &abv, 3, 1, STR("300"), STR("300"), &ca3, &ha3) == 1);

        /* Percent comparison parsing: "20%" == 0.20, matches raw formula 0.25 */
        f64 pv_rule = 0.0, pv_cell = 0.0;
        CHECK(ncond_parse_cmp_num(STR("20%"), &pv_rule));
        CHECK(ncond_parse_cmp_num(STR("0.25"), &pv_cell));
        CHECK(pv_cell > pv_rule);

        /* Auto-Color assigns consistent deterministic pastel colors to formula string categories */
        NoteSheetCondRule ac = {0};
        ac.col_lo = 3;
        ac.col_hi = 3;
        ac.row_lo = 1;
        ac.row_hi = -1;
        ac.op = NCOND_AUTO_COLOR;
        NoteCellStyle c_fail = {0}, c_pass1 = {0}, c_pass2 = {0};
        b32 hf = 0, hp_a = 0, hp_b = 0;
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &ac, 1, 3, STR("Fail"), STR("Fail"), &c_fail, &hf));
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &ac, 2, 3, STR("Pass"), STR("Pass"), &c_pass1, &hp_a));
        CHECK(ncond_eval_auto_rule(&tab->doc, ',', 1, &ac, 3, 3, STR("Pass"), STR("Pass"), &c_pass2, &hp_b));
        CHECK(c_pass1.bg_rgb == c_pass2.bg_rgb);
        CHECK(c_fail.bg_rgb != c_pass1.bg_rgb);
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 6. Undo/Redo Cell Style (Bold & Column Align) ---- */

static void test_w27_sheet_style_undo_and_align(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->lang = SYN_LANG_CSV;
        tab->md_wysiwyg = 1;
        tab->view_id = VIEW_TABLE;
        doc_set_text_mem(&tab->doc, STR("Name,Amount\nAlice,100\nBob,200\n"));

        NoteTableState *ts = note_tab_ensure_table_state(tab);
        CHECK(ts != 0);
        if (ts) {
            ts->cur_row = 1;
            ts->cur_col = 0;
            ts->sel_anchor_row = 1;
            ts->sel_anchor_col = 0;
            OS_Input inp = {0};
            inp.focused = 1;
            inp.keys[0].key = OS_KEY_B;
            inp.keys[0].mods = OS_MOD_CTRL;
            inp.key_count = 1;
            w27_render_frame(app, &inp);

            NoteSheetStyles *st = note_sheet_styles_active(tab);
            NoteCellStyle cs = {0};
            CHECK(st != 0 && note_sheet_styles_get(st, 1, 0, &cs));
            CHECK((cs.flags & (u16)NCELL_F_BOLD) != 0u);
            CHECK(note_tab_can_undo(tab) == 1);

            CHECK(note_tab_undo(tab) == 1);
            mem_zero(&cs, sizeof(cs));
            (void)note_sheet_styles_get(st, 1, 0, &cs);
            CHECK((cs.flags & (u16)NCELL_F_BOLD) == 0u);

            CHECK(note_tab_can_redo(tab) == 1);
            CHECK(note_tab_redo(tab) == 1);
            mem_zero(&cs, sizeof(cs));
            CHECK(note_sheet_styles_get(st, 1, 0, &cs));
            CHECK((cs.flags & (u16)NCELL_F_BOLD) != 0u);

            CHECK(note_tbl_apply_col_align(tab, 1, COL_ALIGN_CENTER));
            mem_zero(&cs, sizeof(cs));
            CHECK(note_sheet_styles_get(st, 0, 1, &cs));
            CHECK(cs.align == (u8)NCELL_ALIGN_CENTER);
            CHECK(note_tab_undo(tab) == 1);
            mem_zero(&cs, sizeof(cs));
            (void)note_sheet_styles_get(st, 0, 1, &cs);
            CHECK(cs.align == (u8)NCELL_ALIGN_AUTO);
        }
    }
    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 7. File & Tab Previews Obey WYSIWYG Settings ---- */

static void test_w27_preview_wysiwyg_resolution(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    app->default_wysiwyg = 1;
    CHECK(note_prev_resolve_file_mode(app, "/tmp/doc.md", 0, 0) == NPREV_MODE_PROSE_WY);
    CHECK(note_prev_resolve_file_mode(app, "/tmp/page.html", 0, 0) == NPREV_MODE_HTML_WY);
    CHECK(note_prev_resolve_file_mode(app, "/tmp/data.csv", 0, 0) == NPREV_MODE_TABLE);
    CHECK(note_prev_resolve_file_mode(app, "/tmp/main.c", 0, 0) == NPREV_MODE_RAW);

    app->default_wysiwyg = 0;
    CHECK(note_prev_resolve_file_mode(app, "/tmp/doc.md", 0, 0) == NPREV_MODE_RAW);
    CHECK(note_prev_resolve_file_mode(app, "/tmp/page.html", 0, 0) == NPREV_MODE_RAW);
    CHECK(note_prev_resolve_file_mode(app, "/tmp/data.csv", 0, 0) == NPREV_MODE_RAW);

    app->default_wysiwyg = 1;
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        cstr_copy(tab->path, PATH_CAP, STR("/tmp/custom.md"));
        tab->lang = SYN_LANG_MARKDOWN;
        tab->md_wysiwyg = 0;
        tab->view_id = VIEW_RAW;
        CHECK(note_prev_resolve_tab_mode(tab) == NPREV_MODE_RAW);
        CHECK(note_prev_resolve_file_mode(app, "/tmp/custom.md", 0, 0) == NPREV_MODE_RAW);

        tab->md_wysiwyg = 1;
        tab->view_id = VIEW_MD_HYBRID;
        CHECK(note_prev_resolve_tab_mode(tab) == NPREV_MODE_PROSE_WY);
        CHECK(note_prev_resolve_file_mode(app, "/tmp/custom.md", 0, 0) == NPREV_MODE_PROSE_WY);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w27_ux_tests(void) {
    test_w27_align_center_undo_cursor();
    test_w27_multiline_blockquote();
    test_w27_wysiwyg_pending_inline();
    test_w27_sheet_formula_syntax();
    test_w27_sheet_live_rules_and_heatmap();
    test_w27_sheet_style_undo_and_align();
    test_w27_preview_wysiwyg_resolution();
}
