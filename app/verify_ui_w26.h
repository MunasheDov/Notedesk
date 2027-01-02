#pragma once

/*
 * app/verify_ui_w26.h — Headless G-Buffer UI Verifier Scenarios for Wave 26 (Pure C11).
 *
 * Scenarios (all exercised at 1280x720 and 800x600):
 *  1. floating_help_drag_resize_nonmodal   : Non-modal F1 help subwindow, click-through to CSV grid,
 *                                            header drag (+60, +30), right-edge resize (+40), Esc close.
 *  2. word_vector_icons_and_no_ln          : Word / Document tab with SDF vector icons, default line
 *                                            numbers off (note_tab_wants_line_numbers == 0), toggle on/off.
 *  3. true_wysiwyg_md_table_and_html_links : GFM table checkboxes + inline code pills, zero-reflow
 *                                            fenced C code block click, HTML WYSIWYG links + code drag-select.
 *  4. sqlite_ac_and_blob_ui                : SQLite console autocomplete popup + Tab accept + BLOB tab UI.
 *
 * Included by app/verify_ui_w15.h.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_v3_ext.h"
#include "app/note_modes.h"

enum {
    VUI26_HELP_DRAG_DX     = 60,
    VUI26_HELP_DRAG_DY     = 30,
    VUI26_HELP_RESIZE_DX   = 40,
    VUI26_HELP_HDR_OFF_X   = 36,
    VUI26_HELP_HDR_OFF_Y   = 16,
    VUI26_HELP_EDGE_INSET  = 2,
    VUI26_HELP_GRIP_INSET  = 4,
    VUI26_HELP_ROOM_MIN    = 120,
    VUI26_HELP_SHRINK_L    = 220,
    VUI26_HELP_SHRINK_RX   = 120,
    VUI26_HELP_SHRINK_RY   = 160,
    VUI26_HELP_DELTA_MIN   = 20,
    VUI26_WORD_WIDE_W      = 1280,
    VUI26_WORD_WIDE_H      = 720,
    VUI26_WORD_NARROW_W    = 800,
    VUI26_WORD_NARROW_H    = 600,
    VUI26_MD_PAD_X         = 8,
    VUI26_MD_PAD_Y         = 6,
    VUI26_MD_LH_PAD        = 4,
    VUI26_MD_TBL_HDR_EXTRA = 8,
    VUI26_MD_TBL_SEP_H     = 2,
    VUI26_MD_TBL_ROW_EXTRA = 6,
    VUI26_MD_CHK_OFF_X     = 14,
    VUI26_MD_FENCE_MIN_H   = 24,
    VUI26_MD_FENCE_TOP_PAD = 4,
    VUI26_MD_CLICK_OFF_X   = 40,
    VUI26_MD_BG_PROBE_X    = 4,
    VUI26_MD_FENCE_LINE    = 6,
    VUI26_HTML_DRAG_X0     = 24,
    VUI26_HTML_DRAG_X1     = 180,
    VUI26_HTML_DRAG_Y_OFF  = 84,
    VUI26_SQL_TB_CLICK_X   = 16,
    VUI26_BLOB_ROWID       = 1,
    VUI26_BLOB_BIN_ROWID   = 2,
};

static i32 vui_w26_drag(VuiSession *s, const char *name, i32 x0, i32 y0, i32 x1, i32 y1) {
    i32 viols = 0;
    s->inp.mouse_x = x0;
    s->inp.mouse_y = y0;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.mouse_x = x1;
    s->inp.mouse_y = y1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    return viols;
}

/* ---- 1. floating_help_drag_resize_nonmodal ---- */

static i32 vui_scen_w26_floating_help_drag_resize_nonmodal(VuiSession *s, const char *name) {
    static const char kCsv[] =
        "Item,Qty,Price,Total\n"
        "A,2,10,=[Qty]*[Price]\n"
        "Sum,=SUM($B),,=SUM([Total])\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/w26_sheet.csv",
                                     "w26_sheet.csv", SYN_LANG_CSV, 1, STR(kCsv));
    if (!tab) return 1;
    viols += vui_step_frame(s, name);

    NoteTableState *ts = tab->table;
    if (!ts || tab->view_id != VIEW_TABLE) {
        vui_printf(1, "ASSERT_FAIL %s expected VIEW_TABLE for CSV tab\n", name);
        return viols + 1;
    }

    /* Press F1 to open floating Spreadsheets & Formulas subwindow */
    vui_send_key(s, OS_KEY_F1, 0);
    viols += vui_step_frame(s, name);
    if (!note_help_float_is_open(app) || !app->help_sheet_tab) {
        vui_printf(1, "ASSERT_FAIL %s F1 did not open floating sheet help\n", name);
        return viols + 1;
    }

    Rect pop_r = {0};
    if (!vui_w15_find_node(s, NOTE_WT_POPOVER, STR("help_float"), 0, &pop_r)) {
        vui_printf(1, "ASSERT_FAIL %s help_float node missing after F1\n", name);
        return viols + 1;
    }

    /* On compact 800x600 viewports, resize inward via edges so cells & drag headroom are clear */
    if (s->w - (pop_r.x + pop_r.w) < VUI26_HELP_ROOM_MIN) {
        viols += vui_w26_drag(s, name, pop_r.x + VUI26_HELP_EDGE_INSET, pop_r.y + pop_r.h / 2,
                              pop_r.x + VUI26_HELP_EDGE_INSET + VUI26_HELP_SHRINK_L, pop_r.y + pop_r.h / 2);
        if (vui_w15_find_node(s, NOTE_WT_POPOVER, STR("help_float"), 0, &pop_r)) {
            viols += vui_w26_drag(s, name, pop_r.x + pop_r.w - VUI26_HELP_GRIP_INSET,
                                  pop_r.y + pop_r.h - VUI26_HELP_GRIP_INSET,
                                  pop_r.x + pop_r.w - VUI26_HELP_GRIP_INSET - VUI26_HELP_SHRINK_RX,
                                  pop_r.y + pop_r.h - VUI26_HELP_GRIP_INSET - VUI26_HELP_SHRINK_RY);
        }
        if (!vui_w15_find_node(s, NOTE_WT_POPOVER, STR("help_float"), 0, &pop_r)) {
            vui_printf(1, "ASSERT_FAIL %s help_float missing after compact resize\n", name);
            return viols + 1;
        }
    }

    /* Click a spreadsheet cell OUTSIDE help_float -> Help stays open & grid updates selection */
    VuiTblMetrics tm = vui_tbl_calc_metrics(app, tab, ts);
    Rect er = app->anchors.editor_rect;
    ts->cur_row = 2;
    ts->cur_col = 0;
    i32 cell_x = vui_tbl_col_cx(app, ts, &tm, 0);
    i32 cell_y = er.y + tm.top_bar_h + tm.hdr_h + tm.row_h / 2;
    if (ui_region_contains(pop_r, cell_x, cell_y)) {
        vui_printf(1, "ASSERT_FAIL %s target cell (%d,%d) overlapped help_float\n", name, cell_x, cell_y);
        viols++;
    } else {
        viols += vui_click(s, name, cell_x, cell_y, OS_MBTN_LEFT);
        if (!note_help_float_is_open(app)) {
            vui_printf(1, "ASSERT_FAIL %s help_float closed on outside grid click\n", name);
            viols++;
        }
        if (ts->cur_row != 1 || ts->cur_col != 0) {
            vui_printf(1, "ASSERT_FAIL %s grid click behind help failed (row=%lld col=%d)\n",
                       name, ts->cur_row, ts->cur_col);
            viols++;
        }
    }

    /* Drag Help header by (+60, +30) -> verify help_win.rect.x and y moved cleanly */
    Rect before_drag = pop_r;
    i32 hx0 = before_drag.x + VUI26_HELP_HDR_OFF_X;
    i32 hy0 = before_drag.y + VUI26_HELP_HDR_OFF_Y;
    viols += vui_w26_drag(s, name, hx0, hy0, hx0 + VUI26_HELP_DRAG_DX, hy0 + VUI26_HELP_DRAG_DY);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->help_win.has_rect ||
        v3->help_win.rect.x < before_drag.x + VUI26_HELP_DELTA_MIN ||
        v3->help_win.rect.y < before_drag.y + VUI26_HELP_DELTA_MIN) {
        vui_printf(1, "ASSERT_FAIL %s header drag failed (before=%d,%d after=%d,%d)\n",
                   name, before_drag.x, before_drag.y,
                   v3 ? v3->help_win.rect.x : -1, v3 ? v3->help_win.rect.y : -1);
        viols++;
    }

    /* Drag right edge by +40 -> verify help_win.rect.w grew cleanly */
    Rect before_res = v3 ? v3->help_win.rect : before_drag;
    i32 rx0 = before_res.x + before_res.w - VUI26_HELP_EDGE_INSET;
    i32 ry0 = before_res.y + before_res.h / 2;
    viols += vui_w26_drag(s, name, rx0, ry0, rx0 + VUI26_HELP_RESIZE_DX, ry0);
    v3 = note_app_v3_get(app);
    if (!v3 || !v3->help_win.has_rect ||
        v3->help_win.rect.w < before_res.w + VUI26_HELP_DELTA_MIN) {
        vui_printf(1, "ASSERT_FAIL %s right-edge resize failed (before_w=%d after_w=%d)\n",
                   name, before_res.w, v3 ? v3->help_win.rect.w : -1);
        viols++;
    }

    viols += vui_w15_step_light_dark(s, name);

    /* Press Esc -> closes cleanly */
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (note_help_float_is_open(app)) {
        vui_printf(1, "ASSERT_FAIL %s Esc did not close floating help\n", name);
        viols++;
    }

    /* Exercise Spreadsheet Conditional Coloring popover ('Cond' in Col Action Bar) */
    viols += vui_click_widget(s, name, STR("Cond"));
    if (!vui_has_widget_node(s, NOTE_WT_POPOVER, STR("sheet_cond_pop"))) {
        vui_printf(1, "ASSERT_FAIL %s Cond button did not open sheet_cond_pop\n", name);
        viols++;
    } else {
        viols += vui_send_text(s, name, STR("10"));
        viols += vui_click_widget(s, name, STR("Add Rule"));
        viols += vui_w15_step_light_dark(s, name);
        vui_send_key(s, OS_KEY_ESCAPE, 0);
        viols += vui_step_frame(s, name);
    }
    return viols;
}

/* ---- 2. word_vector_icons_and_no_ln ---- */

static i32 vui_scen_w26_word_vector_icons_and_no_ln(VuiSession *s, const char *name) {
    static const char kWordDoc[] =
        "# Quarterly Editorial Memo\n\n"
        "Paragraph with **bold**, *italic*, <u>underline</u>, ~~strike~~, and ==highlight==.\n\n"
        "> Quoted executive summary line.\n\n"
        "- Bullet item one\n"
        "- [ ] Draft review task\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    i32 orig_w = s->w;
    i32 orig_h = s->h;

    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/w26_memo.md",
                                     "w26_memo.md", SYN_LANG_MARKDOWN, 1, STR(kWordDoc));
    if (!tab) return 1;
    tab->word_mode = 1;
    tab->doc_mode = NOTE_MODE_DOCUMENT;
    tab->doc_mode_manual = 1;
    NoteTabV3Ext *tv3 = note_tab_v3_ensure(tab);
    if (tv3) tv3->ln_manual = 0;

    if (note_tab_wants_line_numbers(app, tab) != 0) {
        vui_printf(1, "ASSERT_FAIL %s expected note_tab_wants_line_numbers == 0 in Word mode\n", name);
        viols++;
    }

    /* Step at 1280x720 (full Word bar with all SDF vector icons) and 800x600 */
    vui_ensure_fb(s, VUI26_WORD_WIDE_W, VUI26_WORD_WIDE_H);
    viols += vui_step_frame(s, name);
    Rect wbar_r = {0};
    if (!vui_w15_find_node(s, NOTE_WT_FORMAT_BAR, STR("word_bar"), 0, &wbar_r)) {
        vui_printf(1, "ASSERT_FAIL %s word_bar missing at 1280x720\n", name);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);

    vui_ensure_fb(s, VUI26_WORD_NARROW_W, VUI26_WORD_NARROW_H);
    viols += vui_step_frame(s, name);
    if (!vui_w15_find_node(s, NOTE_WT_FORMAT_BAR, STR("word_bar"), 0, &wbar_r)) {
        vui_printf(1, "ASSERT_FAIL %s word_bar missing at 800x600\n", name);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);

    vui_ensure_fb(s, orig_w, orig_h);
    viols += vui_step_frame(s, name);

    /* Toggle line numbers ON and back OFF for this Word document */
    note_tab_toggle_line_numbers(app, tab);
    viols += vui_step_frame(s, name);
    if (note_tab_wants_line_numbers(app, tab) != 1) {
        vui_printf(1, "ASSERT_FAIL %s toggling line numbers ON failed\n", name);
        viols++;
    }
    note_tab_toggle_line_numbers(app, tab);
    viols += vui_step_frame(s, name);
    if (note_tab_wants_line_numbers(app, tab) != 0) {
        vui_printf(1, "ASSERT_FAIL %s toggling line numbers OFF failed\n", name);
        viols++;
    }

    /* Paginated Document Mode (multi-page sheets + pagebreak + Light & Dark) */
    static const char kPagedDoc[] =
        "# Quarterly Editorial Memo\n\n"
        "Paragraph with **bold**, *italic*, <u>underline</u>, ~~strike~~, and ==highlight==.\n\n"
        "<!-- pagebreak -->\n\n"
        "## Page Two Section\n\n"
        "Second page content rendered inside a distinct page rectangle.\n";
    doc_set_text_mem(&tab->doc, STR(kPagedDoc));
    tab->word_page_layout = 1;
    tab->word_first_indent_in = 0.5f;
    viols += vui_w15_step_light_dark(s, name);
    const NoteTabV3Ext *ptv3 = note_tab_v3_get(tab);
    if (!ptv3 || ptv3->word_page_count < 2) {
        vui_printf(1, "ASSERT_FAIL %s expected >= 2 pages in paginated Document Mode\n", name);
        viols++;
    }

    /* Browser-style Quick Session Switcher dropdown anchored to top-left tab-bar pill */
    note_app_toggle_popover(app, POP_SESSIONS_QUICK);
    viols += vui_w15_step_light_dark(s, name);
    note_app_close_popover(app, 0);
    viols += vui_step_frame(s, name);
    return viols;
}

/* ---- 3. true_wysiwyg_md_table_and_html_links ---- */

static i32 vui_scen_w26_true_wysiwyg_md_table_and_html_links(VuiSession *s, const char *name) {
    static const char kMdDoc[] =
        "| Task | Symbol |\n"
        "| :--- | :--- |\n"
        "| [ ] Build | `code_var` |\n"
        "| [x] Ship | `release_id` |\n"
        "\n"
        "```c\n"
        "int main(void) { return 0; }\n"
        "```\n";
    static const char kHtmlDoc[] =
        "<p id=\"plinks\">[<a href=\"https://discord.gg/raylib\">raylib Discord server</a>]"
        "[<a href=\"https://github.com/raysan5/raylib\">github.com/raysan5/raylib</a>]</p>"
        "<pre><code class=\"language-c\">int main(void) { return 0; }</code></pre>";

    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/w26_true_wy.md",
                                     "w26_true_wy.md", SYN_LANG_MARKDOWN, 1, STR(kMdDoc));
    if (!tab) return 1;
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + VUI26_MD_LH_PAD;
    i32 gutter_w = vui_ed_gutter_w(app, tab);
    i32 card_x = er.x + gutter_w + VUI26_MD_PAD_X;
    i32 hdr_h = lh + VUI26_MD_TBL_HDR_EXTRA;
    i32 data_y0 = er.y + VUI26_MD_PAD_Y + hdr_h + VUI26_MD_TBL_SEP_H;
    i32 data_h = lh + VUI26_MD_TBL_ROW_EXTRA;

    /* Click checkbox in row 0 ("[ ] Build") -> toggles to "[x] Build" and back */
    i32 chk_x = card_x + VUI26_MD_CHK_OFF_X;
    i32 chk_y0 = data_y0 + data_h / 2;
    viols += vui_click(s, name, chk_x, chk_y0, OS_MBTN_LEFT);
    viols += vui_expect_line(&tab->doc, 2, STR("| [x] Build | `code_var` |"), name, "md_tbl_chk_on");
    s->now_sec += 0.6;
    viols += vui_click(s, name, chk_x, chk_y0, OS_MBTN_LEFT);
    viols += vui_expect_line(&tab->doc, 2, STR("| [ ] Build | `code_var` |"), name, "md_tbl_chk_off");

    /* Click on fenced C code block body line -> cursor lands on line 6 & MD_ROW_FENCE_BODY stays rendered */
    i32 fence_open_h = i32_max(lh, VUI26_MD_FENCE_MIN_H);
    i32 fence_body_y = data_y0 + data_h * 2 + lh + fence_open_h;
    i32 fence_cy = fence_body_y + VUI26_MD_FENCE_TOP_PAD + lh / 2;
    const ThemePalette *th = note_app_theme(app);
    u32 want_border = color_pack_xrgb(th->bar_border);
    u32 raw_bg = color_pack_xrgb(th->bg);
    u32 border_before = (fence_cy >= 0 && fence_cy < s->h && card_x >= 0 && card_x < s->w)
                            ? s->fb[(isize)fence_cy * (isize)s->w + card_x] : 0u;

    viols += vui_click(s, name, card_x + VUI26_MD_CLICK_OFF_X, fence_cy, OS_MBTN_LEFT);
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    u32 border_after = (fence_cy >= 0 && fence_cy < s->h && card_x >= 0 && card_x < s->w)
                           ? s->fb[(isize)fence_cy * (isize)s->w + card_x] : 0u;
    u32 card_px = (fence_cy >= 0 && fence_cy < s->h && card_x + VUI26_MD_BG_PROBE_X < s->w)
                      ? s->fb[(isize)fence_cy * (isize)s->w + card_x + VUI26_MD_BG_PROBE_X] : raw_bg;
    if (cur_ln != VUI26_MD_FENCE_LINE || border_before != want_border ||
        border_after != want_border || card_px == raw_bg) {
        vui_printf(1, "ASSERT_FAIL %s fenced code click reflowed or missed (ln=%lld b0=%06x b1=%06x want=%06x)\n",
                   name, cur_ln, border_before, border_after, want_border);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);

    /* HTML WYSIWYG tab with bracketed links + language-c codeblock + drag-select across codeblock */
    NoteTab *htab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/w26_links.html",
                                      "w26_links.html", SYN_LANG_HTML, 0, STR(kHtmlDoc));
    if (!htab) return viols + 1;
    if (!note_tab_set_view(app, htab, VIEW_HTML_WYSIWYG)) {
        vui_printf(1, "ASSERT_FAIL %s note_tab_set_view(VIEW_HTML_WYSIWYG) failed\n", name);
        return viols + 1;
    }
    viols += vui_step_frame(s, name);
    if (htab->view_id != VIEW_HTML_WYSIWYG ||
        !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("html_wy_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s HTML WYSIWYG bar missing\n", name);
        viols++;
    }

    Rect her = app->anchors.editor_rect;
    i32 drag_y = her.y + VUI26_HTML_DRAG_Y_OFF;
    viols += vui_w26_drag(s, name, her.x + VUI26_HTML_DRAG_X0, drag_y,
                          her.x + VUI26_HTML_DRAG_X1, drag_y);
    viols += vui_w15_step_light_dark(s, name);

    /* Checkbox-prefixed Markdown table ('- [ ] | Column | Score |') + Margin Split-Button */
    NoteTab *ctab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/w26_chk_tbl.md",
                                      "w26_chk_tbl.md", SYN_LANG_MARKDOWN, 1, STR(
        "# Markdown Regression\n"
        "- [ ] | Column | Score |\n"
        "- [ ] | :--- | ---: |\n"
        "- [ ] | Alpha | 42 |\n"
        "- [ ] | Beta | 99 |\n"));
    if (ctab) {
        app->wide_margin = NOTE_MARGIN_AUTO;
        viols += vui_step_frame(s, name);
        Rect mb = app->anchors.margin_btn;
        if (mb.w > VUI26_HELP_DELTA_MIN && mb.h > VUI26_HELP_EDGE_INSET) {
            viols += vui_click(s, name, mb.x + VUI26_HELP_EDGE_INSET, mb.y + mb.h / 2, OS_MBTN_LEFT);
            if (app->wide_margin != NOTE_MARGIN_OFF) {
                vui_printf(1, "ASSERT_FAIL %s margin split toggle did not turn OFF\n", name);
                viols++;
            }
            viols += vui_click(s, name, mb.x + VUI26_HELP_EDGE_INSET, mb.y + mb.h / 2, OS_MBTN_LEFT);
            if (app->wide_margin != NOTE_MARGIN_AUTO) {
                vui_printf(1, "ASSERT_FAIL %s margin split toggle did not restore AUTO\n", name);
                viols++;
            }
            viols += vui_click(s, name, mb.x + mb.w - VUI26_HELP_EDGE_INSET, mb.y + mb.h / 2, OS_MBTN_LEFT);
            if (app->popover != POP_MARGIN) {
                vui_printf(1, "ASSERT_FAIL %s margin chevron did not open POP_MARGIN\n", name);
                viols++;
            } else {
                viols += vui_w15_step_light_dark(s, name);
                vui_send_key(s, OS_KEY_ESCAPE, 0);
                viols += vui_step_frame(s, name);
            }
        }
    }
    return viols;
}

/* ---- 4. sqlite_ac_and_blob_ui ---- */

static i32 vui_scen_w26_sqlite_ac_and_blob_ui(VuiSession *s, const char *name) {
    static const char kJsonBlob[] = "{\"id\":1,\"title\":\"NoteDesk\",\"ok\":true}\n";
    static const u8 kBinBlob[] = { 0x00u, 0xFEu, 0xEDu, 0xFAu, 0xCEu, 0x10u, 0x20u, 0xFFu };

    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    ArenaTemp sc = scratch_begin(0, 0);
    char *db_path = arena_push(sc.arena, char, PATH_CAP);
    os_fs_mkdir_p(app->config_dir);
    cstr_fmt(db_path, PATH_CAP, "%s/w26_ac.sqlite", app->config_dir);
    if (!vui_write_minimal_sqlite_db(db_path)) {
        vui_printf(1, "ASSERT_FAIL %s could not write temp sqlite db\n", name);
        scratch_end(sc);
        return viols + 1;
    }

    i32 si = note_app_open_path_ex(app, db_path, 0, 0);
    viols += vui_step_frame(s, name);
    NoteTab *sq_tab = (si >= 0 && si < app->tab_count) ? &app->tabs[si] : 0;
    if (!sq_tab || sq_tab->view_id != VIEW_SQLITE) {
        vui_printf(1, "ASSERT_FAIL %s VIEW_SQLITE did not open\n", name);
        viols++;
    }

    /* Open SQL Console, focus input, type "SELECT ", trigger autocomplete, accept with Tab */
    Rect top_half = rect_make(0, 0, s->w, s->h / 2);
    Rect sql_btn = {0};
    if (!vui_w15_find_node(s, UI_WT_BUTTON, STR("btn:SQL"), &top_half, &sql_btn)) {
        vui_printf(1, "ASSERT_FAIL %s missing SQL console toggle button\n", name);
        viols++;
    } else {
        viols += vui_click(s, name, sql_btn.x + sql_btn.w / 2, sql_btn.y + sql_btn.h / 2, OS_MBTN_LEFT);
    }

    Rect sql_r = {0};
    Rect tb_r = {0};
    if (!vui_w15_find_node(s, NOTE_WT_DOCK_PANEL, STR("sqlite_sql"), 0, &sql_r) ||
        !vui_w15_find_node(s, UI_WT_TEXTBOX, STR_EMPTY, &sql_r, &tb_r)) {
        vui_printf(1, "ASSERT_FAIL %s SQL console textbox missing\n", name);
        viols++;
    } else {
        viols += vui_click(s, name, tb_r.x + VUI26_SQL_TB_CLICK_X, tb_r.y + tb_r.h / 2, OS_MBTN_LEFT);
        viols += vui_send_text(s, name, STR("SELECT "));
        vui_send_key(s, OS_KEY_SPACE, OS_MOD_CTRL);
        viols += vui_step_frame(s, name);

        if (!vui_has_widget_node(s, NOTE_WT_POPOVER, STR("sqlite_ac"))) {
            vui_printf(1, "ASSERT_FAIL %s sqlite_ac popup did not render after SELECT + Ctrl+Space\n", name);
            viols++;
        }
        viols += vui_w15_step_light_dark(s, name);

        /* Accept top completion with Tab -> popup closes cleanly */
        vui_send_key(s, OS_KEY_TAB, 0);
        viols += vui_step_frame(s, name);
        if (vui_has_widget_node(s, NOTE_WT_POPOVER, STR("sqlite_ac"))) {
            vui_printf(1, "ASSERT_FAIL %s sqlite_ac popup remained open after Tab accept\n", name);
            viols++;
        }

        /* Also exercise automatic prefix trigger (" FROM n") + Tab accept */
        viols += vui_send_text(s, name, STR(" FROM n"));
        if (!vui_has_widget_node(s, NOTE_WT_POPOVER, STR("sqlite_ac"))) {
            vui_printf(1, "ASSERT_FAIL %s sqlite_ac auto-trigger failed for ' FROM n'\n", name);
            viols++;
        }
        vui_send_key(s, OS_KEY_TAB, 0);
        viols += vui_step_frame(s, name);
    }

    /* Open UTF-8 JSON BLOB tab & raw binary BLOB tab via note_sqlite_open_blob_tab */
    i32 tabs_before = app->tab_count;
    if (!note_sqlite_open_blob_tab(app, db_path, STR("notes"), STR("payload"), VUI26_BLOB_ROWID,
                                   1, STR("id"), STR("1"),
                                   (const u8 *)kJsonBlob, (isize)sizeof(kJsonBlob) - 1, 0)) {
        vui_printf(1, "ASSERT_FAIL %s note_sqlite_open_blob_tab (JSON) failed\n", name);
        viols++;
    } else {
        viols += vui_step_frame(s, name);
        viols += vui_w15_step_light_dark(s, name);
    }

    if (!note_sqlite_open_blob_tab(app, db_path, STR("notes"), STR("raw_bin"), VUI26_BLOB_BIN_ROWID,
                                   1, STR("id"), STR("2"),
                                   kBinBlob, (isize)sizeof(kBinBlob), 1)) {
        vui_printf(1, "ASSERT_FAIL %s note_sqlite_open_blob_tab (binary) failed\n", name);
        viols++;
    } else {
        viols += vui_step_frame(s, name);
        viols += vui_w15_step_light_dark(s, name);
    }

    while (app->tab_count > tabs_before) note_app_close_tab(app, app->tab_count - 1, 1);
    if (si >= 0 && si < app->tab_count) note_app_close_tab(app, si, 1);
    (void)os_fs_remove(db_path);
    scratch_end(sc);
    return viols;
}

static i32 vui_run_w26_scenario(VuiSession *s, const char *name, b32 *out_matched) {
    *out_matched = 1;
    if (cstr_eq(name, "floating_help_drag_resize_nonmodal"))   return vui_scen_w26_floating_help_drag_resize_nonmodal(s, name);
    if (cstr_eq(name, "word_vector_icons_and_no_ln"))          return vui_scen_w26_word_vector_icons_and_no_ln(s, name);
    if (cstr_eq(name, "true_wysiwyg_md_table_and_html_links")) return vui_scen_w26_true_wysiwyg_md_table_and_html_links(s, name);
    if (cstr_eq(name, "sqlite_ac_and_blob_ui"))                return vui_scen_w26_sqlite_ac_and_blob_ui(s, name);
    *out_matched = 0;
    return 0;
}
