#pragma once

/*
 * app/verify_ui_table.h — Headless UI Verifier Scenarios for CSV/TSV Table WYSIWYG,
 * Wide TSV H-Scroll, Rainbow Raw Mode, Odin / TOML Views, Inline GFM Pipe Tables,
 * Centered Markdown Images, and Ctrl+Click File Links (Pure C11).
 * Included by app/verify_ui_md.h.
 */

typedef struct {
    i32 gutter_w;
    i32 hdr_h;
    i32 row_h;
    i32 sb_w;
    i32 top_bar_h;
} VuiTblMetrics;

static VuiTblMetrics vui_tbl_calc_metrics(const NoteApp *app, const NoteTab *tab, const NoteTableState *ts) {
    VuiTblMetrics m = {0};
    f32 dpi = (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    f32 z = note_app_effective_scale(app);
    i32 fpx = (ts && ts->layout_fpx > 0) ? ts->layout_fpx : app->editor_font_size;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, fpx);
    m.row_h = i32_max(1, fm.line_height + ui_sc(dpi, 4.0f, 4));
    m.hdr_h = m.row_h + ui_sc(dpi, 4.0f, 2);
    m.sb_w = ui_sc(z, app->tw.sbar_w, 8);
    if (tab && tab->lang != SYN_LANG_LOG && app->anchors.editor_rect.h >= 240) {
        m.top_bar_h = ui_sc(z, 28.0f, 24);
        i32 cbar_h = ui_sc(z, 26.0f, 22);
        if (app->anchors.editor_rect.h - m.top_bar_h > cbar_h + m.hdr_h + m.row_h) {
            m.top_bar_h += cbar_h;
        }
    }
    i32 digs = 1;
    for (i64 v = i64_max(1, doc_total_lines(&tab->doc)); v >= 10; v /= 10) digs++;
    if (digs < 3) digs = 3;
    i32 dw = i32_max(6, os_text_width(OS_FONT_MONO, fpx, STR("0")));
    i32 gpad = ui_sc(dpi, 8.0f, 4);
    m.gutter_w = i32_max(ui_sc(dpi, 46.0f, 34), digs * dw + gpad * 2);
    return m;
}

static i32 vui_tbl_col_cx(const NoteApp *app, const NoteTableState *ts, const VuiTblMetrics *m, i32 col) {
    i32 acc = 0;
    for (i32 c = 0; c < col && c < ts->col_count; ++c) acc += ts->col_widths[c];
    i32 cw = (col >= 0 && col < ts->col_count) ? ts->col_widths[col] : 0;
    return app->anchors.editor_rect.x + m->gutter_w - ts->scroll_x + acc + cw / 2;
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
    note_sheet_book_free(&tab->sheets);
    tab->codec_id = CODEC_ID_RAW_TEXT;
    tab->view_id = VIEW_RAW;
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
    NoteApp *app = s->app;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/scores.csv",
                                     "scores.csv", SYN_LANG_CSV, 1, STR(kCsvDoc));
    if (!tab) return 1;

    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    NoteTableState *ts = tab->table;
    if (!ts || ts->col_count != 3 || !ts->has_header) {
        vui_printf(1, "ASSERT_FAIL %s table state invalid\n", name);
        return viols + 1;
    }

    VuiTblMetrics m = vui_tbl_calc_metrics(app, tab, ts);
    Rect er = app->anchors.editor_rect;
    i32 hdr_y = er.y + m.top_bar_h + m.hdr_h / 2;
    i32 score_x = vui_tbl_col_cx(app, ts, &m, 1);
    i32 score_sort_x = score_x + ts->col_widths[1] / 2 - 8;

    /* Clicking header title selects column & opens privileged Column Action Strip */
    viols += vui_click(s, name, score_x, hdr_y, OS_MBTN_LEFT);
    viols += vui_step_frame(s, name);
    if (table_col_h_to_idx0(ts->col_selected) != 1) viols++;
    viols += vui_click_widget(s, name, STR("Sort ↑"));
    if (table_col_h_to_idx0(ts->sort_col) != 1 || ts->sort_desc != 0) viols++;
    viols += vui_expect_line(&tab->doc, 1, STR("Charlie,9,Seattle"), name, "sort_asc_r1");
    viols += vui_expect_line(&tab->doc, 3, STR("Alice,100,\"New York, NY\""), name, "sort_asc_r3");

    s->now_sec += 0.6;
    viols += vui_click_widget(s, name, STR("Sort ↓"));
    if (table_col_h_to_idx0(ts->sort_col) != 1 || ts->sort_desc != 1) viols++;
    viols += vui_expect_line(&tab->doc, 1, STR("Alice,100,\"New York, NY\""), name, "sort_desc_r1");
    viols += vui_expect_line(&tab->doc, 3, STR("Charlie,9,Seattle"), name, "sort_desc_r3");

    /* Dismiss column strip with Escape, then verify right-chevron sort click too */
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (!table_col_h_is_nil(ts->col_selected)) viols++;
    s->now_sec += 0.6;
    viols += vui_click(s, name, score_sort_x, hdr_y, OS_MBTN_LEFT);
    if (table_col_h_to_idx0(ts->sort_col) != 1 || ts->sort_desc != 0) viols++;
    s->now_sec += 0.6;
    viols += vui_click(s, name, score_sort_x, hdr_y, OS_MBTN_LEFT);
    if (table_col_h_to_idx0(ts->sort_col) != 1 || ts->sort_desc != 1) viols++;

    /* Click (row 2, col 2: "Austin"), F2 edit, append ", TX", Return */
    i32 cell_x = vui_tbl_col_cx(app, ts, &m, 2);
    i32 cell_y = er.y + m.top_bar_h + m.hdr_h + m.row_h + m.row_h / 2;
    s->now_sec += 0.6;
    viols += vui_click(s, name, cell_x, cell_y, OS_MBTN_LEFT);
    vui_send_key(s, OS_KEY_F2, 0);
    viols += vui_step_frame(s, name);
    viols += vui_send_text(s, name, STR(", TX"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 2, STR("Bob,25,\"Austin, TX\""), name, "edit_commit");

    /* Header toggle + CTX_TABLE right-click menu */
    viols += vui_click_widget(s, name, STR("Header"));
    if (ts->has_header != 0) viols++;
    viols += vui_click_widget(s, name, STR("Header"));
    if (ts->has_header != 1) viols++;

    viols += vui_click(s, name, vui_tbl_col_cx(app, ts, &m, 0), er.y + m.top_bar_h + m.hdr_h + m.row_h / 2, OS_MBTN_RIGHT);
    if (app->popover != POP_CONTEXT || app->ctx_kind != CTX_TABLE) {
        vui_printf(1, "ASSERT_FAIL %s right-click did not open CTX_TABLE\n", name);
        viols++;
    }
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_scen_tsv_wide_hscroll_and_raw_rainbow(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    ArenaTemp tmp = scratch_begin(0, 0);
    char *tbuf = arena_push_raw(tmp.arena, char, 16384);
    StrBuf sb = sb_from_buf(tbuf, 16384);
    for (i32 c = 0; c < 12; ++c) sb_fmt(&sb, "%sColumn_%02d_Wide", (c > 0) ? "\t" : "", c + 1);
    sb_cstr(&sb, "\n");
    for (i32 r = 0; r < 32; ++r) {
        for (i32 c = 0; c < 12; ++c) sb_fmt(&sb, "%sR%02d_C%02d_Val%d", (c > 0) ? "\t" : "", r + 1, c + 1, (r + 1) * (c + 3));
        sb_cstr(&sb, "\n");
    }
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/wide_metrics.tsv",
                                     "wide_metrics.tsv", SYN_LANG_TSV, 1, str_make(sb.buf, sb.len));
    scratch_end(tmp);
    if (!tab) return 1;

    viols += vui_step_frame(s, name);
    NoteTableState *ts = tab->table;
    if (!ts || ts->col_count != 12) return viols + 1;

    Rect er = app->anchors.editor_rect;
    VuiTblMetrics m = vui_tbl_calc_metrics(app, tab, ts);
    s->inp.mouse_x = er.x + er.w / 2;
    s->inp.mouse_y = er.y + er.h / 2;
    s->inp.scroll_y = 3.0f;
    viols += vui_step_frame(s, name);
    s->inp.scroll_x = 4.0f;
    viols += vui_step_frame(s, name);
    if (ts->scroll_row <= 0 || ts->scroll_x <= 0) {
        vui_printf(1, "ASSERT_FAIL %s TSV wheel scroll did not move\n", name);
        viols++;
    }

    /* Drag horizontal scrollbar thumb further right */
    i32 prev_sx = ts->scroll_x;
    s->inp.mouse_x = er.x + er.w / 2;
    s->inp.mouse_y = er.y + er.h - i32_max(2, m.sb_w / 2);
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
        vui_printf(1, "ASSERT_FAIL %s dragging TSV hscrollbar did not advance scroll_x\n", name);
        viols++;
    }

    /* Toggle Table -> Raw Text rainbow mode in Light theme */
    viols += vui_click_widget(s, name, STR("Table"));
    if (tab->md_wysiwyg != 0) viols++;
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    app->word_wrap = 0;
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_md_tbl_col_w(i32 fpx, Str hdr, const Str *vals, isize nvals, b32 numeric) {
    i32 w = i32_max(44, os_text_width(OS_FONT_BOLD, fpx, hdr) + 16 + 14);
    OS_FontStyle st = numeric ? OS_FONT_MONO : OS_FONT_REGULAR;
    for (isize i = 0; i < nvals; ++i) {
        i32 cw = os_text_width(st, fpx, vals[i]) + 16;
        if (cw > w) w = cw;
    }
    return w;
}

static b32 vui_write_stub_png(const char *path) {
    static const u8 kFakePng[16] = { 0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au, 0, 0, 0, 0, 0, 0, 0, 0 };
    return os_fs_write_file_atomic(path, kFakePng, (isize)sizeof(kFakePng));
}

static i32 vui_hover_expect_tip(VuiSession *s, const char *name, const char *tag,
                                i32 x, i32 y, u32 mods, Str must_contain) {
    i32 viols = 0;
    s->inp.mouse_x = x;
    s->inp.mouse_y = y;
    s->inp.mods = mods;
    viols += vui_step_frame(s, name);
    s->now_sec += 0.6;
    viols += vui_step_frame(s, name);
    Str tip = str_from_cstr(s->app->hover_tooltip.text);
    if (!s->app->hover_tooltip.active || !s->app->hover_tooltip.visible_now ||
        (must_contain.len > 0 && str_find_nocase_from(tip, must_contain, 0) < 0)) {
        vui_printf(1, "ASSERT_FAIL %s (%s) tooltip active=%d vis=%d text='%.*s'\n",
                   name, tag, s->app->hover_tooltip.active, s->app->hover_tooltip.visible_now,
                   (i32)tip.len, tip.cdata ? tip.cdata : "");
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
    NoteApp *app = s->app;
    os_fs_mkdir_p(app->config_dir);
    ArenaTemp tmp = scratch_begin(0, 0);
    char *img_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    char *doc_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    cstr_fmt(img_path, PATH_CAP, "%s/shot.png", app->config_dir);
    cstr_fmt(doc_path, PATH_CAP, "%s/service_report.md", app->config_dir);
    if (!vui_write_stub_png(img_path)) {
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

    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + 4;
    i32 gutter_w = vui_ed_gutter_w(app, tab);
    i32 card_x = er.x + gutter_w + 8;
    i32 card_w = i32_max(1, er.w - gutter_w - 16);
    i32 h1_h = os_font_metrics(OS_FONT_BOLD, fpx + 8).line_height + 8;
    i32 hdr_y = er.y + 6 + h1_h;
    i32 hdr_h = lh + 8;
    i32 data_y0 = hdr_y + hdr_h + 2;
    i32 data_h = lh + 6;

    Str col0[4] = { STR("Auth"), STR("Billing"), STR("Search"), STR("Gateway") };
    Str col1[4] = { STR("140"), STR("12"), STR("85"), STR("4") };
    Str col2[4] = { STR("OK"), STR("OK"), STR("WARN"), STR("OK") };
    i32 cw0 = vui_md_tbl_col_w(fpx, STR("Service"), col0, 4, 0);
    i32 cw1 = vui_md_tbl_col_w(fpx, STR("Latency"), col1, 4, 1);
    i32 cw2 = vui_md_tbl_col_w(fpx, STR("Status"), col2, 4, 0);

    /* Sort Latency asc -> desc (click right-edge sort indicator zone), then F2-edit Status cell */
    i32 lat_x = card_x + cw0 + cw1 - 10;
    viols += vui_click(s, name, lat_x, hdr_y + hdr_h / 2, OS_MBTN_LEFT);
    viols += vui_expect_line(&tab->doc, 3, STR("| Gateway | 4 | OK | us-west |"), name, "md_sort_asc");
    s->now_sec += 0.6;
    viols += vui_click(s, name, lat_x, hdr_y + hdr_h / 2, OS_MBTN_LEFT);
    viols += vui_expect_line(&tab->doc, 3, STR("| Auth | 140 | OK | us-east |"), name, "md_sort_desc");

    s->now_sec += 0.6;
    viols += vui_click(s, name, card_x + cw0 + cw1 + cw2 / 2, data_y0 + data_h + data_h / 2, OS_MBTN_LEFT);
    vui_send_key(s, OS_KEY_F2, 0);
    viols += vui_step_frame(s, name);
    viols += vui_send_text(s, name, STR("_HIGH"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 4, STR("| Search | 85 | WARN_HIGH | ap-south |"), name, "md_edit");

    /* Verify centered image card (left edge misses, center hits tooltip) */
    i32 cap_h = os_font_metrics(OS_FONT_REGULAR, i32_max(UI_FONT_PX_MIN, fpx - 2)).line_height + 4;
    i32 img_cy = data_y0 + data_h * 4 + lh + (96 + 12 + cap_h) / 2;
    s->inp.mouse_x = card_x + 6;
    s->inp.mouse_y = img_cy;
    viols += vui_step_frame(s, name);
    if (app->hover_tooltip.active) {
        vui_printf(1, "ASSERT_FAIL %s image card appears left-aligned instead of centered\n", name);
        viols++;
    }
    viols += vui_hover_expect_tip(s, name, "img_hover", card_x + card_w / 2, img_cy, 0u, STR("shot.png"));

    (void)os_fs_remove(img_path);
    scratch_end(tmp);
    return viols;
}

static i32 vui_scen_file_links_hover_and_ctrl_click(VuiSession *s, const char *name) {
    static const char kTargetC[] =
        "/* Line 1 */\n#include <stdint.h>\n"
        "int fn_a(void) { return 1; }\nint fn_b(void) { return 2; }\n"
        "int target_line_five(void) { return 5; }\n"
        "int fn_c(void) { return 6; }\nint fn_d(void) { return 7; }\n"
        "int fn_e(void) { return 8; }\nint fn_f(void) { return 9; }\n"
        "int fn_g(void) { return 10; }\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    os_fs_mkdir_p(app->config_dir);
    ArenaTemp tmp = scratch_begin(0, 0);
    char *target_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    char *host_path = arena_push_raw(tmp.arena, char, PATH_CAP);
    cstr_fmt(target_path, PATH_CAP, "%s/link_target.c", app->config_dir);
    cstr_fmt(host_path, PATH_CAP, "%s/link_host.md", app->config_dir);

    Str target_s = STR(kTargetC);
    Str host_s = str_fmt(tmp.arena, "See %s:5 for details.\nAlso check [Open C](link_target.c) here.\n", target_path);
    if (!os_fs_write_file_atomic(target_path, target_s.data, target_s.len) ||
        !os_fs_write_file_atomic(host_path, host_s.data, host_s.len)) {
        scratch_end(tmp);
        return 1;
    }

    NoteTab *tab = vui_tbl_setup_tab(app, host_path, "link_host.md", SYN_LANG_MARKDOWN, 0, host_s);
    if (!tab) {
        scratch_end(tmp);
        return 1;
    }
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + 4;
    i32 base_x = er.x + vui_ed_gutter_w(app, tab) + 8;
    i32 row0_y = er.y + 6;
    i32 path_x = base_x + os_text_width(OS_FONT_MONO, fpx, STR("See /tmp/notedesk"));

    /* Ctrl-hover bare file path -> tooltip + 1px accent underline */
    viols += vui_hover_expect_tip(s, name, "raw_bare_link", path_x, row0_y + lh / 2, OS_MOD_CTRL, STR("line 5"));
    u32 acc_px = color_pack_xrgb(note_app_theme(app)->accent_bg);
    if (!vui_has_pixel_in_rect(s, rect_make(path_x, row0_y + lh - 3, 24, 3), acc_px)) {
        vui_printf(1, "ASSERT_FAIL %s missing 1px Ctrl-hover accent underline\n", name);
        viols++;
    }

    /* Ctrl+Click opens link_target.c at line 5 */
    i32 prev_tabs = app->tab_count;
    s->inp.mods = OS_MOD_CTRL;
    viols += vui_click(s, name, path_x, row0_y + lh / 2, OS_MBTN_LEFT);
    s->inp.mods = 0u;
    NoteTab *opened = note_app_active_tab(app);
    i64 got_line = opened ? doc_line_from_offset(&opened->doc, opened->doc.cursor) : IDX_NONE;
    if (app->tab_count != prev_tabs + 1 || !opened || !cstr_eq(opened->path, target_path) || got_line != 4) {
        vui_printf(1, "ASSERT_FAIL %s Ctrl+Click did not open target at line 5\n", name);
        viols++;
    }

    /* Switch back to host tab in Markdown WYSIWYG and hover [Open C](link_target.c) */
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
    s->inp.mods = 0u;
    (void)os_fs_remove(host_path);
    (void)os_fs_remove(target_path);
    scratch_end(tmp);
    return viols;
}

static i32 vui_scen_odin_and_toml_views(VuiSession *s, const char *name) {
    static const char kOdinDoc[] =
        "package notedesk_demo\n/* Outer /* Nested */ comment */\n"
        "import \"core:fmt\"\nMode :: enum { Idle, Active, Done }\n"
        "describe :: proc(m: Mode) -> string { return `raw\\nstr` }\n";
    static const char kTomlDoc[] =
        "# TOML sample\ntitle = \"NoteDesk\"\n[database]\nenabled = true\n"
        "ports = [8001, 8002]\n[[servers]]\nname = \"alpha\"\nrole = 'frontend'\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    if (!vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/demo.odin", "demo.odin", SYN_LANG_ODIN, 0, STR(kOdinDoc))) return 1;
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    if (!vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/config.toml", "config.toml", SYN_LANG_TOML, 0, STR(kTomlDoc))) return 1;
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    return viols;
}

static b32 vui_has_widget_node(const VuiSession *s, UiWidgetType wt, Str id_sub) {
    if (!s || !s->verify) return 0;
    for (i32 i = 1; i <= s->verify->node_count; ++i) {
        const UiWidgetNode *nd = &s->verify->nodes[i];
        if (nd->type_id != wt || nd->clipped_rect.w <= 0 || nd->clipped_rect.h <= 0) continue;
        if (id_sub.len <= 0 || str_contains_nocase(str_from_cstr(nd->id), id_sub)) return 1;
    }
    return 0;
}

static NoteSheetBook *vui_sheet_book_make(const Str *names, const Str *csvs, i32 count) {
    if (!names || !csvs || count <= 0 || count > NOTE_SHEET_MAX_COUNT) return 0;
    NoteSheetBook *book = (NoteSheetBook *)os_mem_calloc(1, sizeof(NoteSheetBook));
    if (book) book->active_sheet = sheet_h_from_idx0(0);
    if (!book) return 0;
    book->sheets = (NoteSheetEntry *)os_mem_calloc((usize)count, sizeof(NoteSheetEntry));
    if (!book->sheets) {
        os_mem_free(book);
        return 0;
    }
    book->count = count;
    for (i32 i = 0; i < count; ++i) {
        cstr_copy(book->sheets[i].name, NOTE_SHEET_NAME_CAP, names[i]);
        if (csvs[i].data && csvs[i].len > 0) {
            u8 *copy = (u8 *)os_mem_alloc((usize)csvs[i].len);
            if (!copy) {
                note_sheet_book_free(&book);
                return 0;
            }
            mem_copy(copy, csvs[i].data, (usize)csvs[i].len);
            book->sheets[i].csv_bytes = copy;
            book->sheets[i].csv_len = csvs[i].len;
        }
    }
    return book;
}

static i32 vui_check_multisheet_bar(VuiSession *s, const char *name) {
    static const Str kNames[3] = { STR("Sales"), STR("Costs"), STR("Summary") };
    static const Str kCsvs[3] = {
        STR("Region,Q1,Q2,Total\nNorth,1200,1450,2650\nSouth,980,1120,2100\nWest,1540,1680,3220\n"),
        STR("Category,Budget,Actual,Delta\nInfra,400,380,-20\nStaff,1800,1850,50\nTravel,250,210,-40\n"),
        STR("Metric,Value,Notes\nRevenue,7970,On target\nExpenses,2440,Under budget\nMargin,5530,Healthy\n"),
    };
    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/quarterly.xlsx",
                                     "quarterly.xlsx", SYN_LANG_CSV, 1, kCsvs[0]);
    if (!tab) return 1;
    tab->codec_id = CODEC_ID_XLSX;
    tab->sheets = vui_sheet_book_make(kNames, kCsvs, 3);
    if (!tab->sheets) return 1;
    (void)note_tab_set_view(app, tab, VIEW_TABLE);

    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    if (!vui_has_widget_node(s, NOTE_WT_SHEET_BAR, STR("sheet_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s missing NOTE_WT_SHEET_BAR\n", name);
        viols++;
    }

    viols += vui_click_widget(s, name, STR("Costs"));
    viols += vui_step_frame(s, name);
    if (sheet_h_to_idx0(tab->sheets->active_sheet) != 1) {
        vui_printf(1, "ASSERT_FAIL %s clicking Costs sheet did not switch active_sheet=%d\n",
                   name, sheet_h_to_idx0(tab->sheets->active_sheet));
        viols++;
    }
    viols += vui_expect_line(&tab->doc, 0, STR("Category,Budget,Actual,Delta"), name, "sheet_costs_hdr");
    viols += vui_expect_line(&tab->doc, 1, STR("Infra,400,380,-20"), name, "sheet_costs_r1");

    /* Click column 1 header to show top 26dp Column Action Strip AND bottom 24dp Sheet Bar together */
    NoteTableState *ts = tab->table;
    if (!ts || ts->col_count < 2) {
        vui_printf(1, "ASSERT_FAIL %s Costs sheet table state invalid\n", name);
        note_sheet_book_free(&tab->sheets);
        return viols + 1;
    }
    VuiTblMetrics m = vui_tbl_calc_metrics(app, tab, ts);
    Rect er = app->anchors.editor_rect;
    viols += vui_click(s, name, vui_tbl_col_cx(app, ts, &m, 1), er.y + m.top_bar_h + m.hdr_h / 2, OS_MBTN_LEFT);
    viols += vui_step_frame(s, name);
    if (table_col_h_to_idx0(ts->col_selected) != 1 ||
        !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("col_action_bar")) ||
        !vui_has_widget_node(s, NOTE_WT_SHEET_BAR, STR("sheet_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s col_action_bar + sheet_bar not simultaneously active (sel=%d)\n",
                   name, table_col_h_to_idx0(ts->col_selected));
        viols++;
    }
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    viols += vui_click_widget(s, name, STR("Summary"));
    viols += vui_step_frame(s, name);
    if (sheet_h_to_idx0(tab->sheets->active_sheet) != 2) viols++;
    viols += vui_expect_line(&tab->doc, 0, STR("Metric,Value,Notes"), name, "sheet_summary_hdr");
    note_sheet_book_free(&tab->sheets);
    return viols;
}

static i32 vui_check_split_view(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    ArenaTemp tmp = scratch_begin(0, 0);
    char *cbuf = arena_push_raw(tmp.arena, char, 4096);
    StrBuf sb = sb_from_buf(cbuf, 4096);
    sb_cstr(&sb, "/* Split View Auto-Margin Layout Verification */\n");
    for (i32 i = 1; i <= 26; ++i) {
        sb_fmt(&sb, "static i32 split_row_%02d(i32 x) { return x * %d + %d; }\n", i, i + 1, i * 3);
    }
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/split_demo.c",
                                     "split_demo.c", SYN_LANG_C, 0, str_make(sb.buf, sb.len));
    scratch_end(tmp);
    if (!tab) return 1;

    app->wide_margin = NOTE_MARGIN_AUTO;
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    /* 1. Same-file split view */
    note_split_toggle(app, 1);
    viols += vui_step_frame(s, name);
    if (!app->split_active || tab_h_to_idx0(app->split_tab) != app->active_tab ||
        !vui_has_widget_node(s, NOTE_WT_SPLIT_BAR, STR("split_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s same-file split failed active=%d idx=%d\n",
                   name, app->split_active, tab_h_to_idx0(app->split_tab));
        viols++;
    }
    note_split_switch_focus(app);
    viols += vui_step_frame(s, name);
    if (!app->split_focus_right) viols++;
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);

    /* 2. Multi-tab split view */
    note_split_toggle(app, 0);
    viols += vui_step_frame(s, name);
    if (!app->split_active || tab_h_to_idx0(app->split_tab) == app->active_tab) {
        vui_printf(1, "ASSERT_FAIL %s multi-tab split failed active=%d idx=%d act=%d\n",
                   name, app->split_active, tab_h_to_idx0(app->split_tab), app->active_tab);
        viols++;
    }
    note_split_switch_focus(app);
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    note_split_close(app);
    app->active_tab = 0;
    app->wide_margin = NOTE_MARGIN_OFF;
    viols += vui_step_frame(s, name);
    if (app->split_active) viols++;
    return viols;
}

static i32 vui_check_json_tree(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    ArenaTemp tmp = scratch_begin(0, 0);
    char *jbuf = arena_push_raw(tmp.arena, char, 8192);
    StrBuf sb = sb_from_buf(jbuf, 8192);
    sb_cstr(&sb, "{\n  \"service\": \"notedesk-telemetry\",\n  \"config\": {\n"
                 "    \"retries\": 3,\n    \"enabled\": true,\n    \"region\": \"us-west\"\n  },\n"
                 "  \"records\": [\n");
    for (i32 i = 0; i < 18; ++i) {
        sb_fmt(&sb, "    {\"id\": %d, \"node\": \"worker-%02d\", \"ok\": %s}%s\n",
               i + 1, i + 1, (i % 3 == 0) ? "false" : "true", (i + 1 < 18) ? "," : "");
    }
    sb_cstr(&sb, "  ]\n}\n");
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/telemetry.json",
                                     "telemetry.json", SYN_LANG_JSON, 0, str_make(sb.buf, sb.len));
    scratch_end(tmp);
    if (!tab) return 1;

    note_json_tree_toggle(app);
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    if (tab->view_id != VIEW_JSON_TREE || !tab->json_tree ||
        !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("json_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s VIEW_JSON_TREE did not activate view=%u\n",
                   name, (u32)tab->view_id);
        return viols + 1;
    }

    viols += vui_click_widget(s, name, STR("Collapse All"));
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);

    viols += vui_click_widget(s, name, STR("Expand All"));
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);

    /* Scroll tree body and select/navigate nodes */
    Rect er = app->anchors.editor_rect;
    s->inp.mouse_x = er.x + er.w / 2;
    s->inp.mouse_y = er.y + er.h / 2;
    s->inp.scroll_y = 4.0f;
    viols += vui_step_frame(s, name);

    viols += vui_click(s, name, er.x + 80, er.y + 70, OS_MBTN_LEFT);
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_LEFT, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_RIGHT, 0);
    viols += vui_step_frame(s, name);

    viols += vui_click_widget(s, name, STR("Copy Path"));
    if (!str_starts_with(str_from_cstr(app->status_msg), STR("Copied path: $"))) {
        vui_printf(1, "ASSERT_FAIL %s Copy Path unexpected status '%s'\n", name, app->status_msg);
        viols++;
    }

    viols += vui_click_widget(s, name, STR("Raw Text"));
    if (tab->view_id != VIEW_RAW) {
        vui_printf(1, "ASSERT_FAIL %s Raw Text button did not restore VIEW_RAW\n", name);
        viols++;
    }
    return viols;
}

static i32 vui_scen_multisheet_split_and_json(VuiSession *s, const char *name) {
    i32 viols = 0;
    viols += vui_check_multisheet_bar(s, name);
    viols += vui_check_split_view(s, name);
    viols += vui_check_json_tree(s, name);
    return viols;
}

static b32 vui_write_minimal_sqlite_db(const char *path) {
    ArenaTemp sc = scratch_begin(0, 0);
    enum { VUI_SQL_PG = 1024, VUI_SQL_TOT = 2048 };
    u8 *buf = arena_push(sc.arena, u8, VUI_SQL_TOT);
    mem_copy(buf, "SQLite format 3", 16u);
    buf[16] = 0x04u;
    buf[18] = 1u;
    buf[19] = 1u;
    buf[21] = 64u;
    buf[22] = 32u;
    buf[23] = 32u;
    buf[27] = 1u;
    buf[31] = 2u;
    buf[59] = 1u;

    /* Page 1: sqlite_master with 1 table: notes(id INTEGER PRIMARY KEY, title TEXT, score REAL) */
    static const char kSchema[] = "CREATE TABLE notes(id INTEGER PRIMARY KEY, title TEXT, score REAL)";
    const isize slen = (isize)sizeof(kSchema) - 1;
    const isize clen = 2 + 7 + 5 + 5 + 5 + 1 + slen;
    const i32 moff = VUI_SQL_PG - (i32)clen;
    buf[100] = 0x0Du;
    buf[104] = 1u;
    buf[105] = (u8)(moff >> 8);
    buf[106] = (u8)(moff & 0xFF);
    buf[108] = (u8)(moff >> 8);
    buf[109] = (u8)(moff & 0xFF);
    u8 *c0 = buf + moff;
    c0[0] = (u8)(clen - 2);
    c0[1] = 1u;
    c0[2] = 7u;
    c0[3] = 23u;
    c0[4] = 23u;
    c0[5] = 23u;
    c0[6] = 1u;
    c0[7] = 0x81u;
    c0[8] = 0x11u;
    mem_copy(c0 + 9, "table", 5u);
    mem_copy(c0 + 14, "notes", 5u);
    mem_copy(c0 + 19, "notes", 5u);
    c0[24] = 2u;
    mem_copy(c0 + 25, kSchema, (usize)slen);

    /* Page 2: notes leaf with 2 rows */
    u8 *pg2 = buf + VUI_SQL_PG;
    static const u8 kRecA[] = {
        17u, 1u, 4u, 0u, 23u, 7u,
        'F', 'i', 'r', 's', 't',
        0x40u, 0x24u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    };
    static const u8 kRecB[] = {
        18u, 2u, 4u, 0u, 25u, 7u,
        'S', 'e', 'c', 'o', 'n', 'd',
        0x40u, 0x39u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    };
    const i32 o1 = VUI_SQL_PG - (i32)sizeof(kRecA);
    const i32 o2 = o1 - (i32)sizeof(kRecB);
    pg2[0] = 0x0Du;
    pg2[4] = 2u;
    pg2[5] = (u8)(o2 >> 8);
    pg2[6] = (u8)(o2 & 0xFF);
    pg2[8] = (u8)(o1 >> 8);
    pg2[9] = (u8)(o1 & 0xFF);
    pg2[10] = (u8)(o2 >> 8);
    pg2[11] = (u8)(o2 & 0xFF);
    mem_copy(pg2 + o1, kRecA, sizeof(kRecA));
    mem_copy(pg2 + o2, kRecB, sizeof(kRecB));

    b32 ok = os_fs_write_file_atomic(path, buf, VUI_SQL_TOT);
    scratch_end(sc);
    return ok;
}

static i32 vui_scen_w10_w13_surfaces(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    /* 1. POP_THEME_STUDIO: Dark & Light themes + token drawer + swatch click + close */
    app->theme_id = THEME_DARK;
    note_app_toggle_popover(app, POP_THEME_STUDIO);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_THEME_STUDIO) viols++;
    viols += vui_click_widget(s, name, STR("All Tokens (36)"));
    viols += vui_click_widget(s, name, STR("Gutter Background"));
    viols += vui_click_widget(s, name, STR("Light"));
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) viols++;

    /* 2. POP_PLUGINS: roster + diagnostics panel under Dark & Light */
    note_plugins_record_error(app, STR("demo_wasm"), STR("wasm"), STR("call"), 5, STR("out of fuel"));
    note_app_toggle_popover(app, POP_PLUGINS);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_PLUGINS || !ui_verify_find_widget(s->verify, STR("Rescan"), 0, 0, 0)) viols++;
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    note_plugins_clear_errors(app);
    if (app->popover != POP_NONE) viols++;

    /* 3. POP_MODE: progressive mode switcher */
    note_app_toggle_popover(app, POP_MODE);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_MODE) viols++;
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) viols++;

    /* 4. help://index virtual Markdown WYSIWYG + Back/Forward nav + Address Bar */
    if (!note_help_open_uri(app, STR("help://index"), 1)) viols++;
    viols += vui_step_frame(s, name);
    NoteTab *ht = note_app_active_tab(app);
    if (!ht || !ht->is_virtual_doc || !ht->md_wysiwyg || app->addr_bar_rect.w <= 0 ||
        app->nav_back_btn.w <= 0 || app->nav_fwd_btn.w <= 0) {
        vui_printf(1, "ASSERT_FAIL %s help://index or nav/addr chrome missing\n", name);
        viols++;
    }
    if (!note_help_open_uri(app, STR("help://shortcuts"), 0)) viols++;
    viols += vui_step_frame(s, name);
    if (app->nav_back_btn.w > 0) {
        viols += vui_click(s, name, app->nav_back_btn.x + app->nav_back_btn.w / 2,
                           app->nav_back_btn.y + app->nav_back_btn.h / 2, OS_MBTN_LEFT);
    }
    ht = note_app_active_tab(app);
    if (!ht || !cstr_eq(ht->virtual_uri, "help://index")) viols++;
    if (app->nav_fwd_btn.w > 0) {
        viols += vui_click(s, name, app->nav_fwd_btn.x + app->nav_fwd_btn.w / 2,
                           app->nav_fwd_btn.y + app->nav_fwd_btn.h / 2, OS_MBTN_LEFT);
    }
    vui_send_key(s, OS_KEY_L, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    if (app->focus != FOCUS_ADDRESS) viols++;
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);

    /* 5. VIEW_HTML_WYSIWYG tab: HTML preview banner + Markdown content + toggle */
    static const char kHtmlDoc[] =
        "<html><body><h1>NoteDesk HTML</h1>"
        "<p>Previewing <b>rich</b> HTML with <em>zero</em> browser engine.</p>"
        "<table><tr><th>Feature</th><th>Status</th></tr>"
        "<tr><td>HTML WYSIWYG</td><td>Ready</td></tr></table></body></html>";
    NoteTab *html_tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/preview.html",
                                          "preview.html", SYN_LANG_HTML, 0, STR(kHtmlDoc));
    if (!html_tab) return viols + 1;
    viols += vui_step_frame(s, name);
    viols += vui_click_widget(s, name, STR("WYSIWYG"));
    if (html_tab->view_id != VIEW_HTML_WYSIWYG || !html_tab->md_wysiwyg ||
        !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("html_wy_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s toolbar WYSIWYG did not enter VIEW_HTML_WYSIWYG\n", name);
        viols++;
    }
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    viols += vui_click_widget(s, name, STR("Edit HTML Source"));
    if (html_tab->view_id != VIEW_RAW || html_tab->md_wysiwyg) viols++;
    note_app_toggle_md_wysiwyg(app);
    viols += vui_step_frame(s, name);
    if (html_tab->view_id != VIEW_HTML_WYSIWYG || !html_tab->md_wysiwyg) viols++;
    viols += vui_click_widget(s, name, STR("WYSIWYG"));
    if (html_tab->view_id != VIEW_RAW || html_tab->md_wysiwyg) viols++;

    /* 6. VIEW_SQLITE tab: real minimal SQLite 3 DB in /tmp + Schema + WGrid + DDL + SQL */
    ArenaTemp sc = scratch_begin(0, 0);
    char *db_path = arena_push(sc.arena, char, PATH_CAP);
    os_fs_mkdir_p(app->config_dir);
    cstr_fmt(db_path, PATH_CAP, "%s/w13_sample.sqlite", app->config_dir);
    if (!vui_write_minimal_sqlite_db(db_path)) {
        vui_printf(1, "ASSERT_FAIL %s could not write temp sqlite db\n", name);
        scratch_end(sc);
        return viols + 1;
    }
    i32 si = note_app_open_path_ex(app, db_path, 0, 0);
    viols += vui_step_frame(s, name);
    NoteTab *sq_tab = (si >= 0 && si < app->tab_count) ? &app->tabs[si] : 0;
    if (!sq_tab || sq_tab->view_id != VIEW_SQLITE ||
        !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("sqlite_bar")) ||
        !vui_has_widget_node(s, NOTE_WT_OUTLINE, STR("sqlite_schema")) ||
        !ui_verify_find_widget(s->verify, STR("w_grid"), 0, 0, 0)) {
        vui_printf(1, "ASSERT_FAIL %s VIEW_SQLITE did not render workbench\n", name);
        viols++;
    }
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    viols += vui_click_widget(s, name, STR("DDL"));
    if (!vui_has_widget_node(s, NOTE_WT_DOCK_PANEL, STR("sqlite_ddl"))) viols++;
    viols += vui_click_widget(s, name, STR("Data Grid"));
    i32 sql_x = 0;
    i32 sql_y = 0;
    for (i32 ni = 1; ni <= s->verify->node_count; ++ni) {
        const UiWidgetNode *nd = &s->verify->nodes[ni];
        if (nd->type_id == UI_WT_BUTTON && cstr_eq(nd->id, "btn:SQL") && nd->rect.y < s->h / 2) {
            sql_x = nd->rect.x + nd->rect.w / 2;
            sql_y = nd->rect.y + nd->rect.h / 2;
            break;
        }
    }
    if (sql_x > 0) viols += vui_click(s, name, sql_x, sql_y, OS_MBTN_LEFT);
    if (!vui_has_widget_node(s, NOTE_WT_DOCK_PANEL, STR("sqlite_sql"))) viols++;
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    if (sql_x > 0) viols += vui_click(s, name, sql_x, sql_y, OS_MBTN_LEFT);
    note_app_close_tab(app, si, 1);
    (void)os_fs_remove(db_path);
    scratch_end(sc);
    return viols;
}

static i32 vui_scen_spreadsheet_parity(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    /* Start with a 1-line header-only CSV (previously dead-body unclickable!) */
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/budget.csv",
                                     "budget.csv", SYN_LANG_CSV, 1, STR("Item,Qty,Price"));
    if (!tab) return 1;
    app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    NoteTableState *ts = tab->table;
    if (!ts || ts->col_count != 3 || !ts->has_header) return viols + 1;

    VuiTblMetrics m = vui_tbl_calc_metrics(app, tab, ts);
    Rect er = app->anchors.editor_rect;
    i32 body_y0 = er.y + m.top_bar_h + m.hdr_h;

    /* 1. Right-click empty body on header-only CSV opens CTX_TABLE (never dead) */
    viols += vui_click(s, name, vui_tbl_col_cx(app, ts, &m, 1), body_y0 + m.row_h * 2, OS_MBTN_RIGHT);
    if (app->popover != POP_CONTEXT || app->ctx_kind != CTX_TABLE) viols++;
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);

    /* 2. Left-click ghost '+' row col 0 -> appends row 2 & starts editing; Tab-Tab-Enter adds row 3 at col 0 */
    viols += vui_click(s, name, vui_tbl_col_cx(app, ts, &m, 0), body_y0 + m.row_h / 2, OS_MBTN_LEFT);
    if (!ts->editing || ts->edit_row != 1 || ts->edit_col != 0) viols++;
    viols += vui_send_text(s, name, STR("Apple"));
    vui_send_key(s, OS_KEY_TAB, 0);
    viols += vui_step_frame(s, name);
    viols += vui_send_text(s, name, STR("4"));
    vui_send_key(s, OS_KEY_TAB, 0);
    viols += vui_step_frame(s, name);
    viols += vui_send_text(s, name, STR("2.5"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 1, STR("Apple,4,2.5"), name, "tab_tab_enter_r1");
    if (doc_total_lines(&tab->doc) != 3 || ts->cur_row != 2 || ts->cur_col != 0) viols++;

    /* Type row 3 and commit */
    viols += vui_send_text(s, name, STR("Pear"));
    vui_send_key(s, OS_KEY_TAB, 0);
    viols += vui_step_frame(s, name);
    viols += vui_send_text(s, name, STR("3"));
    vui_send_key(s, OS_KEY_TAB, 0);
    viols += vui_step_frame(s, name);
    viols += vui_send_text(s, name, STR("1.5"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 2, STR("Pear,3,1.5"), name, "r2_commit");

    /* 3. Click '+' column header -> appends col 4 and starts editing header */
    i32 add_col_x = er.x + m.gutter_w - ts->scroll_x + ts->col_widths[0] + ts->col_widths[1] + ts->col_widths[2] + 10;
    viols += vui_click(s, name, add_col_x, er.y + m.top_bar_h + m.hdr_h / 2, OS_MBTN_LEFT);
    if (!ts->editing || ts->edit_row != 0 || ts->edit_col != 3) viols++;
    viols += vui_send_text(s, name, STR("Total"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 0, STR("Item,Qty,Price,Total"), name, "add_col_hdr");

    /* 4. Compound formula in D2, then drag Fill Handle down to D3 -> auto-shifts to =B3*C3 */
    viols += vui_send_text(s, name, STR("=(B2*C2)+1"));
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_UP, 0);
    viols += vui_step_frame(s, name);
    i32 fh_x = er.x + m.gutter_w - ts->scroll_x + ts->col_widths[0] + ts->col_widths[1] + ts->col_widths[2] + ts->col_widths[3] - 1;
    i32 fh_y = body_y0 + m.row_h - 1;
    s->inp.mouse_x = fh_x;
    s->inp.mouse_y = fh_y;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.mouse_y = body_y0 + m.row_h * 2 - 4;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 2, STR("Pear,3,1.5,=(B3*C3)+1"), name, "fill_handle_formula");

    /* 5. Formula bar +Row / +Col buttons & Ctrl+B / Ctrl+Space / Shift+Space / Light theme */
    i64 before_r = doc_total_lines(&tab->doc);
    viols += vui_click_widget(s, name, STR("+Row"));
    if (doc_total_lines(&tab->doc) != before_r + 1) viols++;
    vui_send_key(s, OS_KEY_B, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_SPACE, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    if (table_col_h_to_idx0(ts->col_selected) != ts->cur_col) viols++;
    vui_send_key(s, OS_KEY_SPACE, OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (ts->sel_anchor_col != 0 || ts->cur_col != ts->col_count - 1) viols++;
    app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    app->theme_id = THEME_DARK;
    return viols;
}
