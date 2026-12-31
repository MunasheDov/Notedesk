#pragma once

/*
 * app/verify_ui_table.h — Headless UI Verifier Scenarios for CSV/TSV Table WYSIWYG,
 * Sorting, In-Cell Editing, Header Toggle, CTX_TABLE Menu, Wide TSV H-Scroll,
 * Rainbow Raw Text Mode, and Odin / TOML Syntax Views (Pure C11).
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
};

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

    return viols;
}
