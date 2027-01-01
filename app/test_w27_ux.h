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

static void test_w27_updater_highlight_copy(void) {
    enum {
        UPD_TST_W       = 1000,
        UPD_TST_H       = 700,
        UPD_TST_DRAG_DX = 90,
    };
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    app->skip_bg_in_render = 1;

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        doc_insert_text(&tab->doc, STR("BACKGROUND_EDITOR_TEXT"), 1.0, 0);
        doc_select_all(&tab->doc);
    }

    u32 *px = (u32 *)os_mem_calloc((usize)(UPD_TST_W * UPD_TST_H), sizeof(u32));
    CHECK(px != 0);
    SwCanvas c = {0};
    canvas_init(&c, px, UPD_TST_W, UPD_TST_H);
    OS_Input inp = {0};
    inp.win_w = UPD_TST_W;
    inp.win_h = UPD_TST_H;
    inp.focused = 1;

    /* Initial frame to populate ChromeAnchors (including updater_btn) */
    (void)note_app_update_and_render(app, &inp, &c, 1.0);

    /* Open updater popover with custom changelog and a long error message */
    note_app_toggle_popover(app, POP_UPDATER);
    app->updater.stage = UPD_STAGE_ERROR;
    cstr_copy_cstr(app->updater.error, (isize)sizeof(app->updater.error),
                   "Manifest fetch failed: HTTP 503 Service Unavailable from update mirror endpoint");
    cstr_copy_cstr(app->updater.changelog, (isize)sizeof(app->updater.changelog),
                   "# Changelog\n\n## 0.3.7 - 2027-01-01\n- Highlightable release notes text\n- Selectable error banner\n");
    (void)note_app_update_and_render(app, &inp, &c, 1.1);

    /* Ctrl+C with error stage & no selection copies full error (not background editor text) */
    OS_Input k_copy = inp;
    k_copy.key_count = 1;
    k_copy.keys[0].key = OS_KEY_C;
    k_copy.keys[0].mods = OS_MOD_CTRL;
    (void)note_app_update_and_render(app, &k_copy, &c, 1.2);
    {
        ArenaTemp sc = scratch_begin(0, 0);
        Str clip = os_clipboard_get(sc.arena);
        CHECK(str_find(clip, STR("HTTP 503 Service Unavailable")) >= 0);
        CHECK(str_find(clip, STR("BACKGROUND_EDITOR_TEXT")) < 0);
        scratch_end(sc);
    }

    /* Ctrl+A then Ctrl+C selects and copies full changelog text */
    OS_Input k_all = inp;
    k_all.key_count = 1;
    k_all.keys[0].key = OS_KEY_A;
    k_all.keys[0].mods = OS_MOD_CTRL;
    (void)note_app_update_and_render(app, &k_all, &c, 1.3);
    (void)note_app_update_and_render(app, &k_copy, &c, 1.4);
    {
        ArenaTemp sc = scratch_begin(0, 0);
        Str clip = os_clipboard_get(sc.arena);
        CHECK(str_find(clip, STR("0.3.7 - 2027-01-01")) >= 0);
        CHECK(str_find(clip, STR("Highlightable release notes text")) >= 0);
        CHECK(str_find(clip, STR("Selectable error banner")) >= 0);
        CHECK(str_find(clip, STR("BACKGROUND_EDITOR_TEXT")) < 0);
        scratch_end(sc);
    }

    /* Locate updater popover rect via updater_btn anchor and drag-select inside changelog box */
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0);
    i32 pop_x = i32_clamp(6, app->anchors.updater_btn.x, UPD_TST_W - 446);
    i32 pop_y = i32_max(6, UPD_TST_H - app->anchors.status_h - 380);
    i32 cl_x0 = pop_x + 24;
    i32 cl_y0 = pop_y + 92;

    OS_Input m_dn = inp;
    m_dn.mouse_x = cl_x0;
    m_dn.mouse_y = cl_y0;
    m_dn.btn_pressed[OS_MBTN_LEFT] = 1;
    m_dn.btn_down[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &m_dn, &c, 2.0);

    OS_Input m_dr = inp;
    m_dr.mouse_x = cl_x0 + UPD_TST_DRAG_DX;
    m_dr.mouse_y = cl_y0 + 22;
    m_dr.btn_down[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &m_dr, &c, 2.1);

    OS_Input m_up = inp;
    m_up.mouse_x = m_dr.mouse_x;
    m_up.mouse_y = m_dr.mouse_y;
    m_up.btn_released[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &m_up, &c, 2.2);

    CHECK(v3 && v3->pop_sel_target == 2);
    CHECK(v3 && v3->pop_sel_anchor != v3->pop_sel_cursor);
    (void)note_app_update_and_render(app, &k_copy, &c, 2.3);
    {
        ArenaTemp sc = scratch_begin(0, 0);
        Str clip = os_clipboard_get(sc.arena);
        CHECK(clip.len > 0);
        CHECK(str_find(clip, STR("BACKGROUND_EDITOR_TEXT")) < 0);
        scratch_end(sc);
    }

    /* Closing popover clears selection cleanly */
    note_app_close_popover(app, 0);
    CHECK(v3 && v3->pop_sel_target == 0 && v3->pop_sel_anchor == 0 && v3->pop_sel_cursor == 0);

    /* Changelog modal also supports Ctrl+A + Ctrl+C */
    note_app_toggle_popover(app, POP_CHANGELOG);
    (void)note_app_update_and_render(app, &inp, &c, 3.0);
    (void)note_app_update_and_render(app, &k_all, &c, 3.1);
    (void)note_app_update_and_render(app, &k_copy, &c, 3.2);
    {
        ArenaTemp sc = scratch_begin(0, 0);
        Str clip = os_clipboard_get(sc.arena);
        CHECK(str_find(clip, STR("Highlightable release notes text")) >= 0);
        scratch_end(sc);
    }

    /* First-click-and-drag works on unfocused TextBox (e.g. Update source URL box) */
    TextBox tb = {0};
    textbox_set(&tb, STR("https://example.com/manifest.ini"));
    UiStyle ust = {0};
    OS_Input t_inp = inp;
    t_inp.mouse_x = 20;
    t_inp.mouse_y = 14;
    t_inp.btn_pressed[OS_MBTN_LEFT] = 1;
    t_inp.btn_down[OS_MBTN_LEFT] = 1;
    b32 tb_redraw = 0;
    UiFrame tuf = { .c = &c, .inp = &t_inp, .style = &ust, .scale = 1.0f, .allow_input = 1, .needs_redraw = &tb_redraw };
    Rect tbr = rect_make(10, 4, 240, 24);
    CHECK(ui_textbox(&tuf, tbr, &tb, STR("URL"), 0) == 1);
    CHECK(tb.dragging == 1);
    t_inp.btn_pressed[OS_MBTN_LEFT] = 0;
    t_inp.mouse_x = 120;
    (void)ui_textbox(&tuf, tbr, &tb, STR("URL"), 1);
    CHECK(tb.has_sel == 1 && tb.cursor > tb.sel_anchor);

    os_mem_free(px);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w27_format_c_document(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    app->use_spaces = 1;
    app->tab_width = 4;

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->lang = SYN_LANG_C;
        tab->lang_manual = 1;
        const char *messy =
            "   #include <stdio.h>   \n"
            "\n\n\n"
            "int main(void) {\n"
            "printf(\"brace { inside string }\");  \n"
            "switch (1) {\n"
            "case 1:\n"
            "if (1) {\n"
            "/*\n"
            "* block comment\n"
            "*/\n"
            "return 0;\n"
            "}\n"
            "break;\n"
            "default:\n"
            "return 1;\n"
            "}\n"
            "}\n";
        doc_set_text_mem(&tab->doc, str_from_cstr(messy));
        u64 g0 = tab->doc.edit_gen;
        CHECK(note_cmd_exec(app, CMD_FORMAT_DOC, 10.0) == 1);
        CHECK(tab->doc.edit_gen > g0);

        char out[1024] = {0};
        i64 got = doc_read_bytes(&tab->doc, 0, (u8 *)out, (i64)sizeof(out) - 1);
        Str res = str_make((const u8 *)out, (isize)got);
        const char *want =
            "#include <stdio.h>\n"
            "\n"
            "int main(void) {\n"
            "    printf(\"brace { inside string }\");\n"
            "    switch (1) {\n"
            "        case 1:\n"
            "            if (1) {\n"
            "                /*\n"
            "                 * block comment\n"
            "                 */\n"
            "                return 0;\n"
            "            }\n"
            "            break;\n"
            "        default:\n"
            "            return 1;\n"
            "    }\n"
            "}\n";
        CHECK(str_eq(res, str_from_cstr(want)));

        /* Running Format Document again is idempotent and does not bump edit_gen */
        u64 g1 = tab->doc.edit_gen;
        CHECK(note_cmd_exec(app, CMD_FORMAT_DOC, 11.0) == 1);
        CHECK(tab->doc.edit_gen == g1);
    }

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w27_scratch_self_heal_and_hist(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    cstr_copy_cstr(app->scratch_dir, PATH_CAP, "/mock_cfg/scratches");
    os_fs_mkdir_p(app->scratch_dir);

    const char *spath = "/mock_cfg/scratches/scratch_999001.txt";
    const char *other = "/mock_cfg/other.txt";
    Str scont = STR("My important quick note\nSecond line\n");
    CHECK(os_fs_write_file_atomic(spath, scont.data, scont.len));
    CHECK(os_fs_write_file_atomic(other, (const u8 *)"Other file\n", 11));

    /* Opening a scratch path with is_scratch=0 must self-heal to scratch title + autosave */
    i32 si = note_app_open_path_ex(app, spath, 0, 1);
    CHECK(si >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->is_scratch == 1);
    CHECK(str_eq(str_from_cstr(t->display_title), STR("My important quick note")));

    /* Replace current tab with another file, then navigate Back -> must keep is_scratch == 1 */
    i32 oi = note_app_open_path_ex(app, other, 0, 1);
    CHECK(oi >= 0);
    t = note_app_active_tab(app);
    CHECK(t != 0 && t->is_scratch == 0);
    CHECK(note_tab_hist_can_back(t) == 1);
    CHECK(note_tab_hist_go(app, t, -1) == 1);
    t = note_app_active_tab(app);
    CHECK(t != 0 && t->is_scratch == 1);
    CHECK(str_eq(str_from_cstr(t->display_title), STR("My important quick note")));

    /* Editing scratch tab marks it dirty and flush autosaves it back to disk */
    doc_move_cursor(&t->doc, t->doc.total_bytes, 0);
    CHECK(doc_insert_text(&t->doc, STR("Edited line\n"), 2.0, 0));
    t->scratch_dirty_since = 2.0;
    note_app_flush_scratches_and_undo(app, 10.0, 1);
    CHECK(t->doc.dirty == 0);
    u8 *disk = 0;
    isize dlen = 0;
    CHECK(os_fs_read_file(spath, 4096, &disk, &dlen) && disk != 0);
    CHECK(str_find(str_make(disk, dlen), STR("Edited line")) >= 0);
    os_mem_free(disk);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w27_3d_preview_ux_and_tab_history(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    app->default_wysiwyg = 1;

    /* 1. Binary 3D model (.glb): enters 3D preview, toggles to Hex & back, and Back/Forward works */
    const char *glb_path = "/mock_3d/cube.glb";
    u8 glb_hdr[24] = { 'g', 'l', 'T', 'F', 2, 0, 0, 0, 24, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    CHECK(os_fs_write_file_atomic(glb_path, glb_hdr, (isize)sizeof(glb_hdr)));

    i32 gi = note_app_open_path_ex(app, glb_path, 0, 1);
    CHECK(gi >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->doc.is_binary == 1);
    CHECK(t->view_id == VIEW_VISUAL_PREVIEW);
    CHECK(note_tab_supports_visual_preview(t) == 1);
    CHECK(str_eq(note_tab_vis_toggle_label(t), STR("3D Preview")));
    CHECK(note_tab_hist_can_back(t) == 0);

    /* Leave 3D preview via CMD_TOGGLE_VISUAL_PREVIEW -> enters VIEW_HEX & pushes history */
    CHECK(note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, 5.0) == 1);
    CHECK(t->view_id == VIEW_HEX);
    CHECK(note_tab_hist_can_back(t) == 1);

    /* Browser-like Back returns straight into 3D preview, Forward returns to Hex */
    CHECK(note_tab_hist_go(app, t, -1) == 1);
    CHECK(t->view_id == VIEW_VISUAL_PREVIEW);
    CHECK(note_tab_hist_can_forward(t) == 1);
    CHECK(note_tab_hist_go(app, t, 1) == 1);
    CHECK(t->view_id == VIEW_HEX);

    /* CMD_TOGGLE_VISUAL_PREVIEW from Hex returns to 3D preview even on binary .glb */
    CHECK(note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, 6.0) == 1);
    CHECK(t->view_id == VIEW_VISUAL_PREVIEW);

    /* 2. Text 3D model (.obj): Code Only <-> 3D Preview history + cross-file Back restores 3D Preview */
    const char *obj_path = "/mock_3d/tri.obj";
    const char *txt_path = "/mock_3d/readme.txt";
    Str obj_s = STR("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    CHECK(os_fs_write_file_atomic(obj_path, obj_s.data, obj_s.len));
    CHECK(os_fs_write_file_atomic(txt_path, (const u8 *)"notes\n", 6));

    CHECK(note_app_open_path_ex(app, obj_path, 0, 1) >= 0);
    t = note_app_active_tab(app);
    CHECK(t != 0 && t->view_id == VIEW_VISUAL_PREVIEW);
    CHECK(note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, 7.0) == 1);
    CHECK(t->view_id == VIEW_RAW);
    CHECK(note_tab_hist_go(app, t, -1) == 1);
    CHECK(t->view_id == VIEW_VISUAL_PREVIEW);

    /* Open another file in same tab, then go Back -> returns to tri.obj IN 3D Preview */
    CHECK(note_app_open_path_ex(app, txt_path, 0, 1) >= 0);
    t = note_app_active_tab(app);
    CHECK(t != 0 && cstr_eq(t->path, txt_path));
    CHECK(note_tab_hist_go(app, t, -1) == 1);
    t = note_app_active_tab(app);
    CHECK(t != 0 && cstr_eq(t->path, obj_path) && t->view_id == VIEW_VISUAL_PREVIEW);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_w27_docs_links_and_md_changelog(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    /* 1. Compressed bundled assets inflate cleanly */
    isize ic_cnt = 0;
    const OS_IconImage *icons = note_window_icons(&ic_cnt);
    CHECK(icons != 0 && ic_cnt == 3 && icons[0].w == 16 && icons[1].w == 32 && icons[2].w == 48);
    Str bcl = note_bundled_changelog();
    CHECK(bcl.len > 1000 && str_find(bcl, STR("## 0.3.")) >= 0);

    /* 2. All 8 built-in help pages inflate and open cleanly */
    static const char *const kHelpUris[] = {
        "help://index", "help://modes", "help://formats", "help://plugins",
        "help://plan9", "help://settings", "help://shortcuts", "help://spreadsheet",
    };
    for (isize i = 0; i < countof(kHelpUris); ++i) {
        CHECK(note_help_open_uri(app, str_from_cstr(kHelpUris[i]), 0) == 1);
        NoteTab *ht = note_app_active_tab(app);
        CHECK(ht != 0 && ht->is_virtual_doc == 1 && ht->doc.total_bytes > 100);
    }

    /* 3. settings: links classify as NLK_KIND_HELP, format proper tooltips, and open Settings */
    NoteTab *ht = note_app_active_tab(app);
    CHECK(ht != 0 && ht->is_virtual_doc == 1);
    char tip[NOTE_TIP_CAP] = {0};
    CHECK(note_links_format_tooltip(app, ht, STR("settings:"), tip, NOTE_TIP_CAP) == 1);
    CHECK(str_find(str_from_cstr(tip), STR("Click to open Settings")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("File not found")) < 0);

    CHECK(note_links_format_tooltip(app, ht, STR("settings:diagnostics"), tip, NOTE_TIP_CAP) == 1);
    CHECK(str_find(str_from_cstr(tip), STR("Click to open Diagnostics")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("File not found")) < 0);

    CHECK(note_links_format_tooltip(app, ht, STR("settings:Editor#word_wrap"), tip, NOTE_TIP_CAP) == 1);
    CHECK(str_find(str_from_cstr(tip), STR("Click to open Settings")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("File not found")) < 0);

    CHECK(note_links_format_tooltip(app, ht, STR("help://modes"), tip, NOTE_TIP_CAP) == 1);
    CHECK(str_find(str_from_cstr(tip), STR("Click to open Help")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("Ctrl+Click")) < 0);

    /* Clicking a settings: link opens POP_SETTINGS instead of failing with File not found */
    CHECK(note_links_open_target(app, ht, STR("settings:Editor#word_wrap")) == 1);
    CHECK(app->popover == POP_SETTINGS);
    CHECK(cstr_eq(app->settings_jump_key, "word_wrap"));
    note_app_close_popover(app, 0);

    /* 4. Updater changelog strips raw Markdown markers cleanly on Ctrl+A + Ctrl+C */
    note_app_toggle_popover(app, POP_UPDATER);
    cstr_copy_cstr(app->updater.changelog, (isize)sizeof(app->updater.changelog),
                   "# Changelog\n\n## 0.3.7\n### Highlights\n- **Bold Title**: Press `Ctrl+F5` with *italic* [docs](help://index)\n");
    OS_Input k_all = {0};
    k_all.key_count = 1;
    k_all.keys[0].key = OS_KEY_A;
    k_all.keys[0].mods = OS_MOD_CTRL;
    OS_Input k_copy = {0};
    k_copy.key_count = 1;
    k_copy.keys[0].key = OS_KEY_C;
    k_copy.keys[0].mods = OS_MOD_CTRL;
    b32 rd = 0;
    CHECK(note_handle_popover_keys(app, &k_all, 1.0, &rd) == 1);
    CHECK(note_handle_popover_keys(app, &k_copy, 1.1, &rd) == 1);
    {
        ArenaTemp sc = scratch_begin(0, 0);
        Str clip = os_clipboard_get(sc.arena);
        CHECK(str_find(clip, STR("Bold Title: Press Ctrl+F5 with italic docs")) >= 0);
        CHECK(str_find(clip, STR("Highlights")) >= 0);
        CHECK(str_find(clip, STR("**")) < 0);
        CHECK(str_find(clip, STR("`")) < 0);
        CHECK(str_find(clip, STR("###")) < 0);
        scratch_end(sc);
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
    test_w27_updater_highlight_copy();
    test_w27_format_c_document();
    test_w27_scratch_self_heal_and_hist();
    test_w27_3d_preview_ux_and_tab_history();
    test_w27_docs_links_and_md_changelog();
}
