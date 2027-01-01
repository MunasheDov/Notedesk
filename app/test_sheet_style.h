/* Spreadsheet cell styling, ODS/XLSX color round-trip, and contrast tests (included by test_core.c). */
#pragma once

#include "app/note_sheet_style.h"

static void test_sheet_style_primitives(void) {
    /* Hex RGB parser: #RGB, #RRGGBB, AARRGGBB, invalid */
    u32 rgb = 0u;
    CHECK(note_sheet_parse_hex_rgb(STR("#f0a"), &rgb) && rgb == 0xFF00AAu);
    CHECK(note_sheet_parse_hex_rgb(STR("#1A2b3C"), &rgb) && rgb == 0x1A2B3Cu);
    CHECK(note_sheet_parse_hex_rgb(STR("FFD9EAD3"), &rgb) && rgb == 0xD9EAD3u);
    CHECK(!note_sheet_parse_hex_rgb(STR("transparent"), &rgb));
    CHECK(!note_sheet_parse_hex_rgb(STR("#12345"), &rgb));

    /* CSS length parser */
    CHECK(note_sheet_parse_css_len_px(STR("2.54cm")) == 96);
    CHECK(note_sheet_parse_css_len_px(STR("1in")) == 96);
    CHECK(note_sheet_parse_css_len_px(STR("25.4mm")) == 96);
    CHECK(note_sheet_parse_css_len_px(STR("72pt")) == 96);
    CHECK(note_sheet_parse_css_len_px(STR("140px")) == 140);
    CHECK(note_sheet_parse_css_len_px(STR("0cm")) == 0);

    /* Contrast-aware cell colors */
    ThemePalette dark_th = {0};
    dark_th.bg = rgb_hex(0x181A1Fu);
    dark_th.text = rgb_hex(0xE8EAEDu);
    ThemePalette light_th = {0};
    light_th.bg = rgb_hex(0xF6F4EFu);
    light_th.text = rgb_hex(0x1C1E24u);

    NoteCellStyle light_fill = {0};
    light_fill.bg_rgb = 0xFFF2CCu;
    light_fill.flags = (u16)NCELL_F_HAS_BG;
    Color out_bg = {0}, out_fg = {0};
    b32 has_bg = 0;
    note_sheet_cell_colors(&dark_th, &light_fill, &has_bg, &out_bg, &out_fg);
    CHECK(has_bg == 1);
    CHECK(out_bg.r == 0xFFu && out_bg.g == 0xF2u && out_bg.b == 0xCCu);
    CHECK(out_fg.r < 64u && out_fg.g < 64u && out_fg.b < 64u);

    NoteCellStyle dark_fill = {0};
    dark_fill.bg_rgb = 0x1F3A68u;
    dark_fill.flags = (u16)NCELL_F_HAS_BG;
    note_sheet_cell_colors(&light_th, &dark_fill, &has_bg, &out_bg, &out_fg);
    CHECK(has_bg == 1);
    CHECK(out_fg.r > 200u && out_fg.g > 200u && out_fg.b > 200u);

    /* Unreadable dark text on dark theme without bg falls back to theme text */
    NoteCellStyle dark_ink_no_bg = {0};
    dark_ink_no_bg.fg_rgb = 0x111111u;
    dark_ink_no_bg.flags = (u16)NCELL_F_HAS_FG;
    note_sheet_cell_colors(&dark_th, &dark_ink_no_bg, &has_bg, &out_bg, &out_fg);
    CHECK(has_bg == 0);
    CHECK(out_fg.r == dark_th.text.r && out_fg.g == dark_th.text.g && out_fg.b == dark_th.text.b);

    /* Sparse styles + row/col shift */
    NoteSheetStyles *st = note_sheet_styles_new();
    CHECK(st != 0);
    NoteCellStyle cs = {0};
    cs.bg_rgb = 0x6AA84Fu;
    cs.fg_rgb = 0xFFFFFFu;
    cs.flags = (u16)(NCELL_F_HAS_BG | NCELL_F_HAS_FG | NCELL_F_BOLD);
    cs.align = (u8)NCELL_ALIGN_CENTER;
    note_sheet_styles_set_cell(st, 2, 1, cs);
    note_sheet_styles_set_col_width(st, 1, 150);

    note_sheet_styles_shift_rows(st, 1, 1);
    NoteCellStyle got = {0};
    CHECK(!note_sheet_styles_get(st, 2, 1, &got));
    CHECK(note_sheet_styles_get(st, 3, 1, &got));
    CHECK(got.bg_rgb == 0x6AA84Fu && got.fg_rgb == 0xFFFFFFu && (got.flags & (u16)NCELL_F_BOLD) != 0u);

    note_sheet_styles_shift_cols(st, 1, 1);
    CHECK(!note_sheet_styles_get(st, 3, 1, &got));
    CHECK(note_sheet_styles_get(st, 3, 2, &got));
    CHECK(got.bg_rgb == 0x6AA84Fu && got.align == (u8)NCELL_ALIGN_CENTER);
    CHECK(st->col_width_px[2] == 150);

    note_sheet_styles_free(st);
}

static void test_ods_and_xlsx_color_roundtrip(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    /* Build a LibreOffice-style .ods with styles.xml parent inheritance + content.xml colors */
    static const char kOdsStylesXml[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<office:document-styles xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
        " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
        " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\">"
        "<office:styles>"
        "<style:style style:name=\"BaseHdr\" style:family=\"table-cell\">"
        "<style:table-cell-properties fo:background-color=\"#1F4E79\" fo:border=\"0.5pt solid #000000\"/>"
        "<style:text-properties fo:color=\"#FFFFFF\" fo:font-weight=\"bold\"/>"
        "</style:style>"
        "</office:styles></office:document-styles>";
    static const char kOdsContentXml[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
        " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
        " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\""
        " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
        " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\">"
        "<office:automatic-styles>"
        "<style:style style:name=\"co1\" style:family=\"table-column\">"
        "<style:table-column-properties style:column-width=\"3.81cm\"/></style:style>"
        "<style:style style:name=\"ceHdr\" style:family=\"table-cell\" style:parent-style-name=\"BaseHdr\">"
        "<style:paragraph-properties fo:text-align=\"center\"/></style:style>"
        "<style:style style:name=\"ceGreen\" style:family=\"table-cell\">"
        "<style:table-cell-properties fo:background-color=\"#D9EAD3\"/>"
        "<style:text-properties fo:color=\"#1E7E34\" fo:font-style=\"italic\"/></style:style>"
        "<style:style style:name=\"ceEmptyRed\" style:family=\"table-cell\">"
        "<style:table-cell-properties fo:background-color=\"#F4CCCC\"/></style:style>"
        "</office:automatic-styles>"
        "<office:body><office:spreadsheet><table:table table:name=\"Budget\">"
        "<table:table-column table:style-name=\"co1\"/>"
        "<table:table-row>"
        "<table:table-cell table:style-name=\"ceHdr\" office:value-type=\"string\"><text:p>Item</text:p></table:table-cell>"
        "<table:table-cell table:style-name=\"ceHdr\" office:value-type=\"string\"><text:p>Amount</text:p></table:table-cell>"
        "</table:table-row>"
        "<table:table-row>"
        "<table:table-cell table:style-name=\"ceGreen\" office:value-type=\"string\"><text:p>OK</text:p></table:table-cell>"
        "<table:table-cell office:value-type=\"float\" office:value=\"42\"><text:p>42</text:p></table:table-cell>"
        "<table:table-cell table:style-name=\"ceEmptyRed\"/>"
        "</table:table-row>"
        "</table:table></office:spreadsheet></office:body></office:document-content>";

    ZipWriter zw;
    zip_writer_init(&zw);
    CHECK(zip_writer_add(&zw, STR("mimetype"), STR("application/vnd.oasis.opendocument.spreadsheet"), 0));
    CHECK(zip_writer_add(&zw, STR("styles.xml"), STR(kOdsStylesXml), 1));
    CHECK(zip_writer_add(&zw, STR("content.xml"), STR(kOdsContentXml), 1));
    u8 *ods_bytes = 0;
    isize ods_len = 0;
    CHECK(zip_writer_finish(&zw, &ods_bytes, &ods_len));
    zip_writer_free(&zw);
    CHECK(mock_vfs_put("/sheets/colors.ods", ods_bytes, ods_len));
    os_mem_free(ods_bytes);

    char err[ERR_CAP];
    i32 idx = note_app_new_scratch_tab(app, 1);
    CHECK(idx >= 0);
    CHECK(note_codec_open_into_tab(app, &app->tabs[idx], "/sheets/colors.ods", err, ERR_CAP));
    NoteTab *t = &app->tabs[idx];
    CHECK(t->codec_id == CODEC_ID_ODS);
    CHECK(t->sheets != 0 && t->sheets->count == 1);
    const NoteSheetStyles *st = (const NoteSheetStyles *)t->sheets->sheets[0].styles;
    CHECK(st != 0);
    CHECK(st->col_width_px[0] >= 140 && st->col_width_px[0] <= 148);

    /* Verify inherited parent style + own alignment on (0, 0) */
    NoteCellStyle cs = {0};
    CHECK(note_sheet_styles_get(st, 0, 0, &cs));
    CHECK((cs.flags & (u16)NCELL_F_HAS_BG) != 0u && cs.bg_rgb == 0x1F4E79u);
    CHECK((cs.flags & (u16)NCELL_F_HAS_FG) != 0u && cs.fg_rgb == 0xFFFFFFu);
    CHECK((cs.flags & (u16)NCELL_F_BOLD) != 0u && (cs.flags & (u16)NCELL_F_BORDER_ALL) != 0u);
    CHECK(cs.align == (u8)NCELL_ALIGN_CENTER);

    /* Verify green italic cell (1, 0) and empty colored cell (1, 2) */
    CHECK(note_sheet_styles_get(st, 1, 0, &cs));
    CHECK(cs.bg_rgb == 0xD9EAD3u && cs.fg_rgb == 0x1E7E34u && (cs.flags & (u16)NCELL_F_ITALIC) != 0u);
    CHECK(note_sheet_styles_get(st, 1, 2, &cs));
    CHECK((cs.flags & (u16)NCELL_F_HAS_BG) != 0u && cs.bg_rgb == 0xF4CCCCu);

    /* Save back to .ods and .xlsx, reopen both, verify colors survive both round-trips! */
    CHECK(note_codec_save_tab(app, t, "/sheets/colors_out.ods", err, ERR_CAP));
    i32 idx_ods2 = note_app_new_scratch_tab(app, 1);
    CHECK(note_codec_open_into_tab(app, &app->tabs[idx_ods2], "/sheets/colors_out.ods", err, ERR_CAP));
    CHECK(app->tabs[idx_ods2].sheets != 0 && app->tabs[idx_ods2].sheets->count >= 1);
    if (app->tabs[idx_ods2].sheets && app->tabs[idx_ods2].sheets->count >= 1) {
        const NoteSheetStyles *st_ods2 = (const NoteSheetStyles *)app->tabs[idx_ods2].sheets->sheets[0].styles;
        CHECK(st_ods2 != 0);
        CHECK(note_sheet_styles_get(st_ods2, 0, 0, &cs) && cs.bg_rgb == 0x1F4E79u && cs.fg_rgb == 0xFFFFFFu);
        CHECK(note_sheet_styles_get(st_ods2, 1, 0, &cs) && cs.bg_rgb == 0xD9EAD3u && cs.fg_rgb == 0x1E7E34u);
        CHECK(note_sheet_styles_get(st_ods2, 1, 2, &cs) && cs.bg_rgb == 0xF4CCCCu);
    }

    CHECK(note_codec_save_tab(app, t, "/sheets/colors_out.xlsx", err, ERR_CAP));
    i32 idx_xlsx = note_app_new_scratch_tab(app, 1);
    CHECK(note_codec_open_into_tab(app, &app->tabs[idx_xlsx], "/sheets/colors_out.xlsx", err, ERR_CAP));
    CHECK(app->tabs[idx_xlsx].sheets != 0 && app->tabs[idx_xlsx].sheets->count >= 1);
    if (app->tabs[idx_xlsx].sheets && app->tabs[idx_xlsx].sheets->count >= 1) {
        const NoteSheetStyles *st_xlsx = (const NoteSheetStyles *)app->tabs[idx_xlsx].sheets->sheets[0].styles;
        CHECK(st_xlsx != 0);
        CHECK(note_sheet_styles_get(st_xlsx, 0, 0, &cs) && cs.bg_rgb == 0x1F4E79u && cs.fg_rgb == 0xFFFFFFu &&
              (cs.flags & (u16)NCELL_F_BOLD) != 0u);
        CHECK(note_sheet_styles_get(st_xlsx, 1, 0, &cs) && cs.bg_rgb == 0xD9EAD3u && cs.fg_rgb == 0x1E7E34u &&
              (cs.flags & (u16)NCELL_F_ITALIC) != 0u);
        CHECK(note_sheet_styles_get(st_xlsx, 1, 2, &cs) && cs.bg_rgb == 0xF4CCCCu);
    }

    note_app_shutdown(app);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_tab_drag_v2_zorder_and_hover(void) {
    mock_vfs_reset();
    NoteApp *src = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    NoteApp *dst = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(src != 0 && dst != 0);
    if (!src || !dst) return;
    note_app_init_opts(src, 0, 1);
    note_app_init_opts(dst, 0, 1);

    /* 1. NDT2 transfer preserves selection, scroll_x, and top_subrow */
    NoteTab *st = &src->tabs[0];
    doc_set_text_mem(&st->doc, STR("alpha beta gamma\nsecond line here\n"));
    st->doc.dirty = 1;
    st->doc.sel_anchor = 6;
    st->doc.cursor = 10;
    st->doc.has_sel = 1;
    st->scroll_x = 120;
    st->top_subrow = 2;

    ArenaTemp sc = scratch_begin(0, 0);
    char *xp = arena_push(sc.arena, char, PATH_CAP);
    CHECK(note_tab_xfer_write(src, st, xp, PATH_CAP));
    i32 ai = note_tab_xfer_adopt(dst, xp, IDX_NONE, 1);
    CHECK(ai >= 0);
    if (ai >= 0) {
        NoteTab *at = &dst->tabs[ai];
        CHECK(at->doc.has_sel == 1 && at->doc.sel_anchor == 6 && at->doc.cursor == 10);
        CHECK(at->scroll_x == 120 && at->top_subrow == 2);
    }

    /* 2. TAB_DRAG_HOVER and TAB_DRAG_LEAVE update & clear incoming drop preview state */
    char *rbuf = arena_push(sc.arena, char, NTD_IPC_REPLY_CAP);
    StrBuf rsb = sb_from_buf(rbuf, NTD_IPC_REPLY_CAP);
    b32 dirty = 0;
    CHECK(note_tab_drag_handle_ipc_str(dst, STR("TAB_DRAG_HOVER 215 notes.md\nEND\n"), &rsb, &dirty));
    CHECK(str_find(str_make(rsb.buf, rsb.len), STR("OK TAB_DRAG_HOVER")) >= 0 && dirty == 1);
    const NoteAppV3State *dv3 = note_app_v3_get(dst);
    CHECK(dv3 != 0 && dv3->incoming_tab_active == 1 && dv3->incoming_tab_rel_x == 215 &&
          cstr_eq(dv3->incoming_tab_title, "notes.md"));

    rsb = sb_from_buf(rbuf, NTD_IPC_REPLY_CAP);
    dirty = 0;
    CHECK(note_tab_drag_handle_ipc_str(dst, STR("TAB_DRAG_LEAVE\nEND\n"), &rsb, &dirty));
    CHECK(str_find(str_make(rsb.buf, rsb.len), STR("OK TAB_DRAG_LEAVE")) >= 0 && dirty == 1);
    CHECK(dv3 != 0 && dv3->incoming_tab_active == 0);

    /* 3. Z-order hit-test skips occluded siblings & enforces tab_bar_only for 1-tab window move */
    NoteAppV3State *sv3 = note_app_v3_ensure(src);
    sv3->tab_drag_sibs = (NoteTabDragSib *)os_mem_calloc((usize)NOTE_TAB_DRAG_MAX_SIBS,
                                                         sizeof(NoteTabDragSib));
    CHECK(sv3->tab_drag_sibs != 0);
    sv3->tab_drag_sib_count = 2;
    sv3->tab_drag_sibs[0].pid = 1001u;
    sv3->tab_drag_sibs[0].wx = 200;
    sv3->tab_drag_sibs[0].wy = 100;
    sv3->tab_drag_sibs[0].ww = 800;
    sv3->tab_drag_sibs[0].wh = 600;
    sv3->tab_drag_sibs[0].tabs_h = 34;
    cstr_copy_cstr(sv3->tab_drag_sibs[0].ipc_ep, PATH_CAP, "/tmp/s1");
    sv3->tab_drag_sibs[1].pid = 1002u;
    sv3->tab_drag_sibs[1].wx = 250;
    sv3->tab_drag_sibs[1].wy = 100;
    sv3->tab_drag_sibs[1].ww = 800;
    sv3->tab_drag_sibs[1].wh = 600;
    sv3->tab_drag_sibs[1].tabs_h = 34;
    cstr_copy_cstr(sv3->tab_drag_sibs[1].ipc_ep, PATH_CAP, "/tmp/s2");

    i32 rel_x = IDX_NONE;
    /* Unrelated app (PID 9999) occluding both siblings -> must NOT match */
    g_mock_other_pid_at_cursor = 9999u;
    CHECK(note_tab_drag_hit_sib(sv3, 400, 120, 0, &rel_x) == IDX_NONE);
    /* Sibling 1 (PID 1002) is topmost -> matches sibling 1 with rel_x = 150 */
    g_mock_other_pid_at_cursor = 1002u;
    CHECK(note_tab_drag_hit_sib(sv3, 400, 120, 1, &rel_x) == 1 && rel_x == 150);
    /* Below sibling 1's tab bar: tab_bar_only rejects, full-window detached drag accepts */
    CHECK(note_tab_drag_hit_sib(sv3, 400, 400, 1, &rel_x) == IDX_NONE);
    CHECK(note_tab_drag_hit_sib(sv3, 400, 400, 0, &rel_x) == 1 && rel_x == 150);
    g_mock_other_pid_at_cursor = 0u;

    scratch_end(sc);
    note_app_shutdown(src);
    note_app_shutdown(dst);
    os_mem_free(src);
    os_mem_free(dst);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void run_sheet_style_tests(void) {
    test_sheet_style_primitives();
    test_ods_and_xlsx_color_roundtrip();
    test_tab_drag_v2_zorder_and_hover();
}
