#pragma once

/*
 * app/verify_ui_table.h — Headless UI Verifier Scenarios for CSV/TSV Table WYSIWYG,
 * Sorting, In-Cell Editing, Header Toggle, CTX_TABLE Menu, Wide TSV H-Scroll,
 * Rainbow Raw Text Mode, Odin / TOML Views, Inline GFM Pipe Tables, Centered
 * Markdown Images, and Ctrl+Click File Links (Pure C11).
 * Included by app/verify_ui_md.h.
 */

enum {
    VUI_TBL_GUTTER_DP       = 46,
    VUI_TBL_GUTTER_MIN      = 34,
    VUI_TBL_GUTTER_PAD_DP   = 8,
    VUI_TBL_GUTTER_PAD_MIN  = 4,
    VUI_TBL_GUTTER_MIN_DIGS = 3,
    VUI_TBL_LINE_PAD_Y      = 4,
    VUI_TBL_HDR_EXTRA_DP    = 4,
    VUI_TBL_HDR_EXTRA_MIN   = 2,
    VUI_TBL_MIN_DIGIT_W     = 6,
    VUI_TBL_SBAR_MIN_W      = 8,
    VUI_TBL_LINE_BUF_CAP    = 256,
    VUI_TSV_COLS            = 12,
    VUI_TSV_DATA_ROWS       = 32,
    VUI_TSV_SCRATCH_CAP     = 16384,
    VUI_ED_GUTTER_MIN_DIGS  = 4,
    VUI_ED_GUTTER_PAD_X     = 10,
    VUI_ED_TEXT_PAD_X       = 8,
    VUI_ED_TEXT_PAD_Y       = 6,
    VUI_ED_LINE_PAD_Y       = 4,
    VUI_MD_H1_FONT_ADD      = 8,
    VUI_MD_H1_RULE_EXTRA    = 4,
    VUI_MD_TBL_HDR_EXTRA    = 8,
    VUI_MD_TBL_ROW_EXTRA    = 6,
    VUI_MD_TBL_SEP_H        = 2,
    VUI_MD_TBL_CELL_PAD_X   = 8,
    VUI_MD_TBL_SORT_IND_W   = 14,
    VUI_MD_TBL_MIN_COL_W    = 44,
    VUI_MD_TBL_COLS         = 4,
    VUI_MD_IMG_MOCK_H       = 96,
    VUI_MD_IMG_CARD_PAD     = 6,
    VUI_MD_IMG_CAP_SUB      = 2,
    VUI_MD_IMG_CAP_GAP      = 4,
    VUI_MD_PNG_DIM          = 16,
    VUI_NLK_ULINE_PROBE_W   = 24,
    VUI_NLK_ULINE_PROBE_H   = 3,
    VUI_NLK_ULINE_OFF_Y     = 3,
    VUI_NLK_TARGET_LINE_IDX = 4,
};

static const f64 VUI_TIP_DWELL_ADV_SEC = 0.6;

typedef struct {
    i32 gutter_w;
    i32 hdr_h;
    i32 row_h;
    i32 sb_w;
} VuiTblMetrics;

static VuiTblMetrics vui_tbl_calc_metrics(const NoteApp *app, const NoteTab *tab, const NoteTableState *ts) {
    VuiTblMetrics m;
    mem_zero(&m, sizeof(m));
    f32 dpi = (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    f32 z = note_app_effective_scale(app);
    i32 fpx = (ts && ts->layout_fpx > 0) ? ts->layout_fpx : app->editor_font_size;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, fpx);
    m.row_h = i32_max(1, fm.line_height + ui_sc(dpi, (f32)VUI_TBL_LINE_PAD_Y, VUI_TBL_LINE_PAD_Y));
    m.hdr_h = m.row_h + ui_sc(dpi, (f32)VUI_TBL_HDR_EXTRA_DP, VUI_TBL_HDR_EXTRA_MIN);
    m.sb_w = ui_sc(z, app->tw.sbar_w, VUI_TBL_SBAR_MIN_W);

    i64 total_rows = i64_max(1, doc_total_lines(&tab->doc));
    i32 digs = 1;
    for (i64 v = total_rows; v >= 10; v /= 10) {
        digs++;
    }
    if (digs < VUI_TBL_GUTTER_MIN_DIGS) {
        digs = VUI_TBL_GUTTER_MIN_DIGS;
    }
    i32 dw = i32_max(VUI_TBL_MIN_DIGIT_W, os_text_width(OS_FONT_MONO, fpx, STR("0")));
    i32 gpad = ui_sc(dpi, (f32)VUI_TBL_GUTTER_PAD_DP, VUI_TBL_GUTTER_PAD_MIN);
    m.gutter_w = i32_max(ui_sc(dpi, (f32)VUI_TBL_GUTTER_DP, VUI_TBL_GUTTER_MIN), digs * dw + gpad * 2);
    return m;
}

static i32 vui_tbl_col_center_x(const NoteApp *app, const NoteTableState *ts,
                                const VuiTblMetrics *m, i32 col) {
    i32 acc = 0;
    for (i32 c = 0; c < col && c < ts->col_count; ++c) {
        acc += ts->col_widths[c];
    }
    i32 cw = (col >= 0 && col < ts->col_count) ? ts->col_widths[col] : 0;
    return app->anchors.editor_rect.x + m->gutter_w - ts->scroll_x + acc + cw / 2;
}

static i32 vui_tbl_click(VuiSession *s, const char *name, i32 x, i32 y, OS_MouseBtn btn) {
    i32 viols = 0;
    s->inp.mouse_x = x;
    s->inp.mouse_y = y;
    s->inp.btn_down[btn] = 1;
    s->inp.btn_pressed[btn] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[btn] = 0;
    s->inp.btn_released[btn] = 1;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_tbl_click_widget(VuiSession *s, const char *name, Str label) {
    i32 bx = 0;
    i32 by = 0;
    if (!ui_verify_find_widget(s->verify, label, &bx, &by, 0)) {
        vui_printf(1, "ASSERT_FAIL %s could not locate widget '%.*s'\n",
                   name, (i32)label.len, label.cdata);
        return 1;
    }
    return vui_tbl_click(s, name, bx, by, OS_MBTN_LEFT);
}

static i32 vui_tbl_send_text(VuiSession *s, const char *name, Str text) {
    isize n = isize_min(text.len, (isize)OS_INPUT_TEXT_CAP);
    if (n > 0) {
        mem_copy(s->inp.text_utf8, text.data, (usize)n);
    }
    s->inp.text_len = n;
    return vui_step_frame(s, name);
}

static i32 vui_tbl_expect_line(const NoteDoc *doc, i64 line_idx, Str want,
                               const char *name, const char *tag) {
    u8 buf[VUI_TBL_LINE_BUF_CAP];
    i64 got = doc_read_line(doc, line_idx, buf, (i64)sizeof(buf), 0, 0);
    if (!str_eq(str_make(buf, (isize)got), want)) {
        vui_printf(1, "ASSERT_FAIL %s (%s) line %lld got '%.*s' want '%.*s'\n",
                   name, tag, line_idx, (i32)got, (const char *)buf,
                   (i32)want.len, want.cdata);
        return 1;
    }
    return 0;
}

static NoteTab *vui_tbl_setup_tab(NoteApp *app, const char *path, const char *title,
                                  SynLang lang, b32 wysiwyg, Str content) {
    app->active_tab = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    app->scroll_smooth = 0;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 0;
    note_tab_free_table_state(tab);
    note_tab_free_md_tbl_edit(tab);
    tab->is_scratch = 0;
    cstr_copy_cstr(tab->path, PATH_CAP, path);
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), title);
    tab->lang = lang;
    tab->lang_manual = 0;
    tab->md_wysiwyg = wysiwyg;
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_x = 0;
    tab->scroll_px_off = 0.0f;
    doc_set_text_mem(&tab->doc, content);
    doc_move_cursor(&tab->doc, 0, 0);
    return tab;
}

static i32 vui_scen_csv_table_wysiwyg_and_sort(VuiSession *s, const char *name) {
    static const char kCsvDoc[] =
        "Name,Score,City\n"
        "Alice,100,\"New York, NY\"\n"
        "Bob,25,Austin\n"
        "Charlie,9,Seattle\n";

    i32 viols = 0;
    vui_ensure_fb(s, 1280, 720);
    NoteApp *app = s->app;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/scores.csv",
                                     "scores.csv", SYN_LANG_CSV, 1, STR(kCsvDoc));
    if (!tab) return 1;

    /* 1. Render CSV table WYSIWYG in Dark & Light themes */
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    NoteTableState *ts = tab->table;
    if (!ts || ts->col_count != 3 || !ts->has_header) {
        vui_printf(1, "ASSERT_FAIL %s table state invalid (ts=%d cols=%d hdr=%d)\n",
                   name, ts != 0, ts ? ts->col_count : -1, ts ? ts->has_header : -1);
        return viols + 1;
    }

    VuiTblMetrics m = vui_tbl_calc_metrics(app, tab, ts);
    Rect er = app->anchors.editor_rect;
    i32 hdr_y = er.y + m.hdr_h / 2;
    i32 score_x = vui_tbl_col_center_x(app, ts, &m, 1);

    /* 2. Click column 1 (Score) header -> ascending numeric sort: 9, 25, 100 */
    viols += vui_tbl_click(s, name, score_x, hdr_y, OS_MBTN_LEFT);
    if (ts->sort_col != 1 || ts->sort_desc != 0) {
        vui_printf(1, "ASSERT_FAIL %s ascending sort state mismatch (col=%d desc=%d)\n",
                   name, ts->sort_col, ts->sort_desc);
        viols++;
    }
    viols += vui_tbl_expect_line(&tab->doc, 0, STR("Name,Score,City"), name, "sort_asc_hdr");
    viols += vui_tbl_expect_line(&tab->doc, 1, STR("Charlie,9,Seattle"), name, "sort_asc_r1");
    viols += vui_tbl_expect_line(&tab->doc, 2, STR("Bob,25,Austin"), name, "sort_asc_r2");
    viols += vui_tbl_expect_line(&tab->doc, 3, STR("Alice,100,\"New York, NY\""), name, "sort_asc_r3");

    /* 3. Click column 1 (Score) header again -> descending numeric sort: 100, 25, 9 */
    s->now_sec += 0.6;
    viols += vui_tbl_click(s, name, score_x, hdr_y, OS_MBTN_LEFT);
    if (ts->sort_col != 1 || ts->sort_desc != 1) {
        vui_printf(1, "ASSERT_FAIL %s descending sort state mismatch (col=%d desc=%d)\n",
                   name, ts->sort_col, ts->sort_desc);
        viols++;
    }
    viols += vui_tbl_expect_line(&tab->doc, 1, STR("Alice,100,\"New York, NY\""), name, "sort_desc_r1");
    viols += vui_tbl_expect_line(&tab->doc, 2, STR("Bob,25,Austin"), name, "sort_desc_r2");
    viols += vui_tbl_expect_line(&tab->doc, 3, STR("Charlie,9,Seattle"), name, "sort_desc_r3");

    /* 4. Click data cell (row 2, col 2: "Austin"), F2 edit, type ", TX", Return to commit */
    i32 cell_x = vui_tbl_col_center_x(app, ts, &m, 2);
    i32 cell_y = er.y + m.hdr_h + m.row_h + m.row_h / 2;
    s->now_sec += 0.6;
    viols += vui_tbl_click(s, name, cell_x, cell_y, OS_MBTN_LEFT);
    if (ts->cur_row != 2 || ts->cur_col != 2) {
        vui_printf(1, "ASSERT_FAIL %s cell click landed at (%lld,%d) want (2,2)\n",
                   name, ts->cur_row, ts->cur_col);
        viols++;
    }
    vui_send_key(s, OS_KEY_F2, 0);
    viols += vui_step_frame(s, name);
    if (!ts->editing || ts->edit_row != 2 || ts->edit_col != 2) {
        vui_printf(1, "ASSERT_FAIL %s F2 did not enter edit mode (ed=%d at %lld,%d)\n",
                   name, ts->editing, ts->edit_row, ts->edit_col);
        viols++;
    }
    viols += vui_tbl_send_text(s, name, STR(", TX"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    if (ts->editing != 0) {
        vui_printf(1, "ASSERT_FAIL %s Return did not exit cell editing\n", name);
        viols++;
    }
    viols += vui_tbl_expect_line(&tab->doc, 2, STR("Bob,25,\"Austin, TX\""), name, "edit_commit");

    /* 5. Click toolbar "Header" button to toggle headerless mode (A, B, C) and restore */
    viols += vui_tbl_click_widget(s, name, STR("Header"));
    if (ts->has_header != 0) {
        vui_printf(1, "ASSERT_FAIL %s clicking Header did not disable sticky header\n", name);
        viols++;
    }
    viols += vui_tbl_click_widget(s, name, STR("Header"));
    if (ts->has_header != 1) {
        vui_printf(1, "ASSERT_FAIL %s second Header click did not restore sticky header\n", name);
        viols++;
    }

    /* 6. Right-click a cell to open CTX_TABLE context menu, render, and close cleanly */
    i32 rclick_x = vui_tbl_col_center_x(app, ts, &m, 0);
    i32 rclick_y = er.y + m.hdr_h + m.row_h / 2;
    viols += vui_tbl_click(s, name, rclick_x, rclick_y, OS_MBTN_RIGHT);
    if (app->popover != POP_CONTEXT || app->ctx_kind != CTX_TABLE) {
        vui_printf(1, "ASSERT_FAIL %s right-click did not open CTX_TABLE (pop=%u ctx=%u)\n",
                   name, (u32)app->popover, (u32)app->ctx_kind);
        viols++;
    }
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) {
        vui_printf(1, "ASSERT_FAIL %s Escape did not close CTX_TABLE (pop=%u)\n",
                   name, (u32)app->popover);
        viols++;
    }
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_scen_tsv_wide_hscroll_and_raw_rainbow(VuiSession *s, const char *name) {
    i32 viols = 0;
    vui_ensure_fb(s, 900, 600);
    NoteApp *app = s->app;

    ArenaTemp tmp = scratch_begin(0, 0);
    char *tbuf = arena_push_raw(tmp.arena, char, VUI_TSV_SCRATCH_CAP);
    StrBuf sb = sb_from_buf(tbuf, VUI_TSV_SCRATCH_CAP);
    for (i32 c = 0; c < VUI_TSV_COLS; ++c) {
        sb_fmt(&sb, "%sColumn_%02d_Wide", (c > 0) ? "\t" : "", c + 1);
    }
    sb_fmt(&sb, "\n");
    for (i32 r = 0; r < VUI_TSV_DATA_ROWS; ++r) {
        for (i32 c = 0; c < VUI_TSV_COLS; ++c) {
            sb_fmt(&sb, "%sR%02d_C%02d_Val%d", (c > 0) ? "\t" : "", r + 1, c + 1, (r + 1) * (c + 3));
        }
        sb_fmt(&sb, "\n");
    }
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/wide_metrics.tsv",
                                     "wide_metrics.tsv", SYN_LANG_TSV, 1,
                                     str_make(sb.buf, sb.len));
    scratch_end(tmp);
    if (!tab) return 1;

    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    NoteTableState *ts = tab->table;
    if (!ts || ts->col_count != VUI_TSV_COLS) {
        vui_printf(1, "ASSERT_FAIL %s expected %d TSV columns, got %d\n",
                   name, VUI_TSV_COLS, ts ? ts->col_count : -1);
        return viols + 1;
    }

    Rect er = app->anchors.editor_rect;
    VuiTblMetrics m = vui_tbl_calc_metrics(app, tab, ts);

    /* 1. Vertical & horizontal wheel scroll over the wide TSV grid */
    s->inp.mouse_x = er.x + er.w / 2;
    s->inp.mouse_y = er.y + er.h / 2;
    s->inp.scroll_y = 3.0f;
    viols += vui_step_frame(s, name);
    s->inp.scroll_x = 4.0f;
    viols += vui_step_frame(s, name);
    if (ts->scroll_row <= 0 || ts->scroll_x <= 0) {
        vui_printf(1, "ASSERT_FAIL %s TSV wheel scroll did not move (row=%lld sx=%d)\n",
                   name, ts->scroll_row, ts->scroll_x);
        viols++;
    }

    /* 2. Drag the horizontal scrollbar thumb further right */
    i32 prev_sx = ts->scroll_x;
    i32 hbar_y = er.y + er.h - i32_max(2, m.sb_w / 2);
    s->inp.mouse_x = er.x + er.w / 2;
    s->inp.mouse_y = hbar_y;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.mouse_x = er.x + er.w - 120;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    if (ts->scroll_x <= prev_sx) {
        vui_printf(1, "ASSERT_FAIL %s dragging TSV hscrollbar did not advance scroll_x (%d -> %d)\n",
                   name, prev_sx, ts->scroll_x);
        viols++;
    }

    /* 3. Click toolbar "Table" toggle to switch to Raw Text mode with rainbow column highlighting */
    viols += vui_tbl_click_widget(s, name, STR("Table"));
    if (tab->md_wysiwyg != 0) {
        vui_printf(1, "ASSERT_FAIL %s clicking Table toggle did not enter Raw Text mode\n", name);
        viols++;
    }
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    app->word_wrap = 0;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->word_wrap = 1;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_ed_gutter_w(const NoteApp *app, const NoteTab *tab) {
    if (!app || !app->show_line_numbers || !tab) return 0;
    i32 fpx = app->editor_font_size;
    i32 digs = 1;
    for (i64 v = doc_total_lines(&tab->doc); v >= 10; v /= 10) {
        digs++;
    }
    if (digs < VUI_ED_GUTTER_MIN_DIGS) {
        digs = VUI_ED_GUTTER_MIN_DIGS;
    }
    i32 dw = i32_max(VUI_TBL_MIN_DIGIT_W, os_text_width(OS_FONT_MONO, fpx, STR("0")));
    return digs * dw + VUI_ED_GUTTER_PAD_X * 2;
}

static i32 vui_md_tbl_col_w(i32 fpx, Str hdr, const Str *vals, isize nvals, b32 numeric) {
    i32 w = i32_max(VUI_MD_TBL_MIN_COL_W,
                    os_text_width(OS_FONT_BOLD, fpx, hdr) + VUI_MD_TBL_CELL_PAD_X * 2 + VUI_MD_TBL_SORT_IND_W);
    OS_FontStyle st = numeric ? OS_FONT_MONO : OS_FONT_REGULAR;
    for (isize i = 0; i < nvals; ++i) {
        i32 cw = os_text_width(st, fpx, vals[i]) + VUI_MD_TBL_CELL_PAD_X * 2;
        if (cw > w) {
            w = cw;
        }
    }
    return w;
}

static b32 vui_write_encoded_png(const char *path) {
    ArenaTemp tmp = scratch_begin(0, 0);
    i32 dim = VUI_MD_PNG_DIM;
    u32 *px = arena_push_raw(tmp.arena, u32, (usize)dim * (usize)dim);
    for (i32 y = 0; y < dim; ++y) {
        for (i32 x = 0; x < dim; ++x) {
            u32 r = (u32)(x * dim);
            u32 g = (u32)(y * dim);
            px[y * dim + x] = 0xFF000000u | (r << 16) | (g << 8) | 0xA0u;
        }
    }
    u8 *png = 0;
    isize png_len = 0;
    b32 ok = os_encode_png(px, dim, dim, &png, &png_len);
    if (ok && png && png_len > 0) {
        ok = os_fs_write_file_atomic(path, png, png_len);
    }
    if (png) {
        os_mem_free(png);
    }
    scratch_end(tmp);
    return ok;
}

static i32 vui_hover_expect_tip(VuiSession *s, const char *name, const char *tag,
                                i32 x, i32 y, u32 mods, Str must_contain) {
    i32 viols = 0;
    NoteApp *app = s->app;
    s->inp.mouse_x = x;
    s->inp.mouse_y = y;
    s->inp.mods = mods;
    viols += vui_step_frame(s, name);
    s->now_sec += VUI_TIP_DWELL_ADV_SEC;
    viols += vui_step_frame(s, name);
    Str tip = str_from_cstr(app->hover_tooltip.text);
    if (!app->hover_tooltip.active || !app->hover_tooltip.visible_now ||
        (must_contain.len > 0 && str_find_nocase_from(tip, must_contain, 0) < 0)) {
        vui_printf(1, "ASSERT_FAIL %s (%s) tooltip active=%d vis=%d text='%.*s' want '%.*s'\n",
                   name, tag, app->hover_tooltip.active, app->hover_tooltip.visible_now,
                   (i32)tip.len, tip.cdata ? tip.cdata : "",
                   (i32)must_contain.len, must_contain.cdata ? must_contain.cdata : "");
        viols++;
    }
    return viols;
}

static i32 vui_scen_md_table_and_centered_image(VuiSession *s, const char *name) {
    static const char kMdTblImgDoc[] =
        "# Service Status Overview\n"
        "| Service | Latency | Status | Region |\n"
        "| :--- | ---: | :---: | :--- |\n"
        "| Auth | 140 | OK | us-east |\n"
        "| Billing | 12 | OK | eu-west |\n"
        "| Search | 85 | WARN | ap-south |\n"
        "| Gateway | 4 | OK | us-west |\n"
        "\n"
        "![Test Shot](shot.png)\n";

    i32 viols = 0;
    vui_ensure_fb(s, 1280, 720);
    NoteApp *app = s->app;
    os_fs_mkdir_p(app->config_dir);

    ArenaTemp tmp = scratch_begin(0, 0);
    char *img_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    char *doc_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    cstr_fmt(img_path, PATH_CAP, "%s/shot.png", app->config_dir);
    cstr_fmt(doc_path, PATH_CAP, "%s/service_report.md", app->config_dir);

    if (!vui_write_encoded_png(img_path)) {
        vui_printf(1, "ASSERT_FAIL %s failed to encode/write temp PNG '%s'\n", name, img_path);
        scratch_end(tmp);
        return 1;
    }

    NoteTab *tab = vui_tbl_setup_tab(app, doc_path, "service_report.md",
                                     SYN_LANG_MARKDOWN, 1, STR(kMdTblImgDoc));
    if (!tab) {
        (void)os_fs_remove(img_path);
        scratch_end(tmp);
        return 1;
    }
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    /* 1. Render Heading + 4-col GFM Pipe Table + Centered Image in Dark & Light themes */
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    /* Compute exact row Y & column X centers matching note_md_wysiwyg.h / note_md_table.h */
    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + VUI_ED_LINE_PAD_Y;
    i32 gutter_w = vui_ed_gutter_w(app, tab);
    i32 card_x = er.x + gutter_w + VUI_ED_TEXT_PAD_X;
    i32 card_w = i32_max(1, er.w - gutter_w - VUI_ED_TEXT_PAD_X * 2);

    i32 h1_h = os_font_metrics(OS_FONT_BOLD, fpx + VUI_MD_H1_FONT_ADD).line_height +
               VUI_ED_LINE_PAD_Y + VUI_MD_H1_RULE_EXTRA;
    i32 hdr_y = er.y + VUI_ED_TEXT_PAD_Y + h1_h;
    i32 hdr_h = lh + VUI_MD_TBL_HDR_EXTRA;
    i32 data_y0 = hdr_y + hdr_h + VUI_MD_TBL_SEP_H;
    i32 data_h = lh + VUI_MD_TBL_ROW_EXTRA;

    Str col0_vals[VUI_MD_TBL_COLS] = { STR("Auth"), STR("Billing"), STR("Search"), STR("Gateway") };
    Str col1_vals[VUI_MD_TBL_COLS] = { STR("140"), STR("12"), STR("85"), STR("4") };
    Str col2_vals[VUI_MD_TBL_COLS] = { STR("OK"), STR("OK"), STR("WARN"), STR("OK") };
    i32 cw0 = vui_md_tbl_col_w(fpx, STR("Service"), col0_vals, VUI_MD_TBL_COLS, 0);
    i32 cw1 = vui_md_tbl_col_w(fpx, STR("Latency"), col1_vals, VUI_MD_TBL_COLS, 1);
    i32 cw2 = vui_md_tbl_col_w(fpx, STR("Status"), col2_vals, VUI_MD_TBL_COLS, 0);

    /* 2. Click Latency header -> ascending numeric sort: 4, 12, 85, 140 */
    i32 lat_x = card_x + cw0 + cw1 / 2;
    i32 hdr_cy = hdr_y + hdr_h / 2;
    viols += vui_tbl_click(s, name, lat_x, hdr_cy, OS_MBTN_LEFT);
    viols += vui_tbl_expect_line(&tab->doc, 3, STR("| Gateway | 4 | OK | us-west |"), name, "md_sort_asc_r0");
    viols += vui_tbl_expect_line(&tab->doc, 4, STR("| Billing | 12 | OK | eu-west |"), name, "md_sort_asc_r1");
    viols += vui_tbl_expect_line(&tab->doc, 5, STR("| Search | 85 | WARN | ap-south |"), name, "md_sort_asc_r2");
    viols += vui_tbl_expect_line(&tab->doc, 6, STR("| Auth | 140 | OK | us-east |"), name, "md_sort_asc_r3");

    /* 3. Click Latency header again -> descending numeric sort: 140, 85, 12, 4 */
    s->now_sec += VUI_TIP_DWELL_ADV_SEC;
    viols += vui_tbl_click(s, name, lat_x, hdr_cy, OS_MBTN_LEFT);
    viols += vui_tbl_expect_line(&tab->doc, 3, STR("| Auth | 140 | OK | us-east |"), name, "md_sort_desc_r0");
    viols += vui_tbl_expect_line(&tab->doc, 4, STR("| Search | 85 | WARN | ap-south |"), name, "md_sort_desc_r1");
    viols += vui_tbl_expect_line(&tab->doc, 5, STR("| Billing | 12 | OK | eu-west |"), name, "md_sort_desc_r2");
    viols += vui_tbl_expect_line(&tab->doc, 6, STR("| Gateway | 4 | OK | us-west |"), name, "md_sort_desc_r3");

    /* 4. Click data cell (line 4, col 2: "WARN"), F2 edit, type "_HIGH", Return to commit */
    i32 status_x = card_x + cw0 + cw1 + cw2 / 2;
    i32 row4_cy = data_y0 + data_h + data_h / 2;
    s->now_sec += VUI_TIP_DWELL_ADV_SEC;
    viols += vui_tbl_click(s, name, status_x, row4_cy, OS_MBTN_LEFT);
    vui_send_key(s, OS_KEY_F2, 0);
    viols += vui_step_frame(s, name);
    viols += vui_tbl_send_text(s, name, STR("_HIGH"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    viols += vui_tbl_expect_line(&tab->doc, 4, STR("| Search | 85 | WARN_HIGH | ap-south |"), name, "md_edit_commit");

    /* 5. Hover centered image card past dwell time (and verify off-center left does NOT hit card) */
    i32 cpx = i32_max(UI_FONT_PX_MIN, fpx - VUI_MD_IMG_CAP_SUB);
    i32 cap_h = os_font_metrics(OS_FONT_REGULAR, cpx).line_height + VUI_MD_IMG_CAP_GAP;
    i32 img_y = data_y0 + data_h * VUI_MD_TBL_COLS + lh;
    i32 img_h = VUI_MD_IMG_MOCK_H + VUI_MD_IMG_CARD_PAD * 2 + cap_h;
    i32 img_cy = img_y + img_h / 2;

    s->inp.mouse_x = card_x + VUI_MD_IMG_CARD_PAD;
    s->inp.mouse_y = img_cy;
    viols += vui_step_frame(s, name);
    if (app->hover_tooltip.active) {
        vui_printf(1, "ASSERT_FAIL %s image card appears left-aligned instead of centered\n", name);
        viols++;
    }

    viols += vui_hover_expect_tip(s, name, "img_hover_dark", card_x + card_w / 2, img_cy, 0u, STR("shot.png"));
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    if (!app->hover_tooltip.active) {
        vui_printf(1, "ASSERT_FAIL %s image tooltip lost in Light theme\n", name);
        viols++;
    }

    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    s->inp.mods = 0u;
    viols += vui_step_frame(s, name);
    (void)os_fs_remove(img_path);
    scratch_end(tmp);
    return viols;
}

static i32 vui_scen_file_links_hover_and_ctrl_click(VuiSession *s, const char *name) {
    static const char kTargetC[] =
        "/* Line 1 */\n"
        "#include <stdint.h>\n"
        "int fn_a(void) { return 1; }\n"
        "int fn_b(void) { return 2; }\n"
        "int target_line_five(void) { return 5; }\n"
        "int fn_c(void) { return 6; }\n"
        "int fn_d(void) { return 7; }\n"
        "int fn_e(void) { return 8; }\n"
        "int fn_f(void) { return 9; }\n"
        "int fn_g(void) { return 10; }\n";

    i32 viols = 0;
    vui_ensure_fb(s, 1280, 720);
    NoteApp *app = s->app;
    os_fs_mkdir_p(app->config_dir);

    ArenaTemp tmp = scratch_begin(0, 0);
    char *target_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    char *host_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    cstr_fmt(target_path, PATH_CAP, "%s/link_target.c", app->config_dir);
    cstr_fmt(host_path, PATH_CAP, "%s/link_host.md", app->config_dir);

    Str target_s = STR(kTargetC);
    Str host_s = str_fmt(tmp.arena,
                         "See %s:5 for details.\n"
                         "Also check [Open C](link_target.c) here.\n",
                         target_path);

    if (!os_fs_write_file_atomic(target_path, target_s.data, target_s.len) ||
        !os_fs_write_file_atomic(host_path, host_s.data, host_s.len)) {
        vui_printf(1, "ASSERT_FAIL %s failed to write temp link fixtures\n", name);
        (void)os_fs_remove(host_path);
        (void)os_fs_remove(target_path);
        scratch_end(tmp);
        return 1;
    }

    NoteTab *tab = vui_tbl_setup_tab(app, host_path, "link_host.md",
                                     SYN_LANG_MARKDOWN, 0, host_s);
    if (!tab) {
        (void)os_fs_remove(host_path);
        (void)os_fs_remove(target_path);
        scratch_end(tmp);
        return 1;
    }
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + VUI_ED_LINE_PAD_Y;
    i32 base_x = er.x + vui_ed_gutter_w(app, tab) + VUI_ED_TEXT_PAD_X;
    i32 row0_y = er.y + VUI_ED_TEXT_PAD_Y;
    i32 path_x = base_x + os_text_width(OS_FONT_MONO, fpx, STR("See /tmp/notedesk"));

    /* 1. Hover bare file path in Raw Text mode with Ctrl held -> tooltip + 1px accent underline */
    viols += vui_hover_expect_tip(s, name, "raw_bare_link", path_x, row0_y + lh / 2,
                                  OS_MOD_CTRL, STR("link_target.c"));
    Str tip_s = str_from_cstr(app->hover_tooltip.text);
    if (str_find_nocase_from(tip_s, STR("10 lines"), 0) < 0 ||
        str_find_nocase_from(tip_s, STR("line 5"), 0) < 0) {
        vui_printf(1, "ASSERT_FAIL %s link tooltip missing line/count metadata: '%.*s'\n",
                   name, (i32)tip_s.len, tip_s.cdata ? tip_s.cdata : "");
        viols++;
    }
    u32 acc_px = color_pack_xrgb(note_app_theme(app)->accent_bg);
    Rect uline_probe = rect_make(path_x, row0_y + lh - VUI_NLK_ULINE_OFF_Y,
                                 VUI_NLK_ULINE_PROBE_W, VUI_NLK_ULINE_PROBE_H);
    if (!vui_has_pixel_in_rect(s, uline_probe, acc_px)) {
        vui_printf(1, "ASSERT_FAIL %s missing 1px Ctrl-hover accent underline on bare file path\n", name);
        viols++;
    }

    /* 2. Ctrl+Click the bare path -> opens link_target.c in a new tab at line 5 */
    i32 prev_tabs = app->tab_count;
    s->inp.mods = OS_MOD_CTRL;
    viols += vui_tbl_click(s, name, path_x, row0_y + lh / 2, OS_MBTN_LEFT);
    s->inp.mods = 0u;
    viols += vui_step_frame(s, name);

    NoteTab *opened = note_app_active_tab(app);
    i64 got_line = opened ? doc_line_from_offset(&opened->doc, opened->doc.cursor) : IDX_NONE;
    if (app->tab_count != prev_tabs + 1 || !opened || !cstr_eq(opened->path, target_path) ||
        got_line != VUI_NLK_TARGET_LINE_IDX) {
        vui_printf(1, "ASSERT_FAIL %s Ctrl+Click did not open target at line 5 (tabs=%d->%d path='%s' line=%lld)\n",
                   name, prev_tabs, app->tab_count, opened ? opened->path : "", got_line);
        viols++;
    } else {
        viols += vui_tbl_expect_line(&opened->doc, VUI_NLK_TARGET_LINE_IDX,
                                     STR("int target_line_five(void) { return 5; }"),
                                     name, "opened_line5");
    }

    /* 3. Switch back to host tab in Markdown WYSIWYG mode and hover [Open C](link_target.c) */
    app->active_tab = 0;
    app->theme_id = THEME_LIGHT;
    tab = note_app_active_tab(app);
    if (tab) {
        tab->md_wysiwyg = 1;
        doc_move_cursor(&tab->doc, 0, 0);
    }
    viols += vui_step_frame(s, name);
    i32 md_link_x = base_x + os_text_width(OS_FONT_REGULAR, fpx, STR("Also check Open"));
    viols += vui_hover_expect_tip(s, name, "wy_md_link", md_link_x, row0_y + lh + lh / 2,
                                  OS_MOD_CTRL, STR("link_target.c"));

    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    s->inp.mods = 0u;
    viols += vui_step_frame(s, name);
    (void)os_fs_remove(host_path);
    (void)os_fs_remove(target_path);
    scratch_end(tmp);
    return viols;
}

static i32 vui_scen_odin_and_toml_views(VuiSession *s, const char *name) {
    static const char kOdinDoc[] =
        "package notedesk_demo\n"
        "\n"
        "/* Outer block comment\n"
        "   /* Nested inner block comment */\n"
        "   still inside outer comment */\n"
        "\n"
        "import \"core:fmt\"\n"
        "\n"
        "Mode :: enum { Idle, Active, Done }\n"
        "\n"
        "describe_mode :: proc(m: Mode) -> string {\n"
        "    raw_note := `raw\\nverbatim\\tstring`\n"
        "    #partial switch m {\n"
        "    case .Active:\n"
        "        return raw_note\n"
        "    case .Done:\n"
        "        return \"finished\"\n"
        "    }\n"
        "    return \"idle\"\n"
        "}\n";

    static const char kTomlDoc[] =
        "# NoteDesk TOML configuration sample\n"
        "title = \"NoteDesk Service\"\n"
        "\n"
        "[owner]\n"
        "name = \"Ada Lovelace\"\n"
        "created = 2026-05-14T07:32:00Z\n"
        "\n"
        "[database]\n"
        "enabled = true\n"
        "debug = false\n"
        "connection.max_retries = 5\n"
        "database.ports = [8001, 8002, 8003]\n"
        "point = { x = 10, y = 20 }\n"
        "\n"
        "[[servers]]\n"
        "name = \"alpha\"\n"
        "ip = \"10.0.0.1\"\n"
        "role = 'frontend'\n"
        "\n"
        "[[servers]]\n"
        "name = \"beta\"\n"
        "ip = \"10.0.0.2\"\n"
        "role = 'backend'\n";

    i32 viols = 0;
    vui_ensure_fb(s, 1280, 720);
    NoteApp *app = s->app;

    /* 1. Odin syntax highlighting in Dark & Light themes */
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/demo.odin",
                                     "demo.odin", SYN_LANG_ODIN, 0, STR(kOdinDoc));
    if (!tab) return 1;
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);

    /* 2. TOML syntax highlighting in Dark & Light themes */
    tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/config.toml",
                            "config.toml", SYN_LANG_TOML, 0, STR(kTomlDoc));
    if (!tab) return 1;
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);

    viols += vui_run_md_sub(s, "md_table_and_centered_image", 1280, 720, 1.0f,
                            vui_scen_md_table_and_centered_image);
    viols += vui_run_md_sub(s, "file_links_hover_and_ctrl_click", 1280, 720, 1.0f,
                            vui_scen_file_links_hover_and_ctrl_click);
    return viols;
}
