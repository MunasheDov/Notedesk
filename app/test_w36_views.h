#pragma once

/*
 * app/test_w36_views.h — Unit Tests for Wave 36 Views & Polish (Lane 4):
 *   1. HTML Preview active doc helper (live cursor Ln/Col) & encoding_btn_rect
 *   2. Navigate Back clears stale app->status_msg (same-doc & cross-file)
 *   3. CMD_WORD_BLOCKQUOTE partial multi-line toggle, Document Outline naming/rect & CMD_SPREADSHEET_COND
 *   4. Output Console bottom scroll whole-line snapping & console_rect tracking
 *   5. Mode Pill label & POP_MODE JSON Tree row for VIEW_JSON_TREE
 *
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern NoteTab       *note_html_wy_preview_tab_pub(NoteTab *tab, b32 sync_now);
extern const NoteDoc *note_html_wy_active_doc(const NoteTab *tab);
extern f32            note_console_calc_max_scroll(i32 tot_rows, i32 text_h, i32 lh);
extern const char    *note_tab_mode_pill_label(const NoteTab *tab);

enum {
    W36V_WIN_W       = 800,
    W36V_WIN_H       = 600,
    W36V_TOT_ROWS    = 20,
    W36V_SMALL_ROWS  = 5,
    W36V_MED_ROWS    = 10,
    W36V_VIEW_H_FRAC = 152,
    W36V_VIEW_H_TINY = 10,
    W36V_LINE_H      = 18,
    W36V_EXP_TOP_ROW = 12,
    W36V_EXP_TINY_R  = 9,
    W36V_SEL_LO      = 2,
    W36V_SEL_HI      = 14,
    W36V_DOC_BUF_CAP = 256,
    W36V_ELAPSED_MS  = 12,
};

static const f64 W36V_T0 = 10.0;
static const f64 W36V_T1 = 11.0;

static void test_w36_views_html_active_doc(void) {
    mock_vfs_reset();
    static const char kHtml[] =
        "<html><body>\n"
        "<h1>Title Line</h1>\n"
        "<p>Second paragraph content here.</p>\n"
        "<p>Third paragraph content here.</p>\n"
        "</body></html>\n";
    CHECK(mock_vfs_put("/w36v/page.html", (const u8 *)kHtml, (isize)sizeof(kHtml) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    app->default_wysiwyg = 1;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W36V_WIN_W, W36V_WIN_H, W36V_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/w36v/page.html", 0) >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0 && tab->view_id == VIEW_HTML_WYSIWYG);
    w24_step(app, &fr, 0);

    NoteTab *pt = note_html_wy_preview_tab_pub(tab, 1);
    CHECK(pt != 0);
    const NoteDoc *ad0 = note_html_wy_active_doc(tab);
    CHECK(ad0 == &pt->doc && ad0 != &tab->doc);

    /* Move caret down past blank separator line onto paragraph & to EOL: active doc updates live */
    w24_send_key(app, &fr, OS_KEY_DOWN, 0);
    w24_send_key(app, &fr, OS_KEY_DOWN, 0);
    w24_send_key(app, &fr, OS_KEY_END, 0);
    const NoteDoc *ad1 = note_html_wy_active_doc(tab);
    CHECK(ad1 == &pt->doc);
    CHECK(doc_line_from_offset(ad1, ad1->cursor) >= 2);
    CHECK(doc_col_from_offset(ad1, ad1->cursor) > 0);
    CHECK(tab->doc.cursor == 0);

    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->encoding_btn_rect.w > 0 && v3->encoding_btn_rect.h > 0);

    /* Toggle to HTML Source: active doc returns raw source &tab->doc */
    note_html_wysiwyg_toggle(app);
    CHECK(tab->view_id == VIEW_RAW);
    CHECK(note_html_wy_active_doc(tab) == &tab->doc);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

static void test_w36_views_nav_back_clears_status(void) {
    mock_vfs_reset();
    static const char kObj[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    static const char kMdA[] = "# Doc A\nHello world\n";
    static const char kMdB[] = "# Doc B\nOther file\n";
    CHECK(mock_vfs_put("/w36v/mesh.obj", (const u8 *)kObj, (isize)sizeof(kObj) - 1));
    CHECK(mock_vfs_put("/w36v/a.md", (const u8 *)kMdA, (isize)sizeof(kMdA) - 1));
    CHECK(mock_vfs_put("/w36v/b.md", (const u8 *)kMdB, (isize)sizeof(kMdB) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    app->default_wysiwyg = 1;

    /* 1. Same-doc Visual Preview <-> Raw Back clears stale "Code Only" status */
    i32 oi = note_app_open_path_ex(app, "/w36v/mesh.obj", 0, 0);
    CHECK(oi >= 0);
    app->active_tab = oi;
    NoteTab *ot = &app->tabs[oi];
    CHECK(ot->view_id == VIEW_VISUAL_PREVIEW);
    CHECK(note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, W36V_T0) == 1);
    CHECK(ot->view_id == VIEW_RAW);
    CHECK(cstr_eq(app->status_msg, "Code Only"));
    CHECK(note_tab_hist_go(app, ot, -1) == 1);
    CHECK(ot->view_id == VIEW_VISUAL_PREVIEW);
    CHECK(app->status_msg[0] == 0);

    /* 2. Cross-file Back clears stale jump status message */
    i32 ai = note_app_open_path_ex(app, "/w36v/a.md", 0, 0);
    CHECK(ai >= 0);
    app->active_tab = ai;
    CHECK(note_app_open_path_ex(app, "/w36v/b.md", 0, 1) >= 0);
    note_app_set_status(app, "Jumped to epub://chapter-2");
    CHECK(app->status_msg[0] != 0);
    NoteTab *cur = note_app_active_tab(app);
    CHECK(cur != 0 && note_tab_hist_go(app, cur, -1) == 1);
    cur = note_app_active_tab(app);
    CHECK(cur != 0 && cstr_eq(cur->path, "/w36v/a.md"));
    CHECK(app->status_msg[0] == 0);

    w15_app_free(app);
    mock_vfs_reset();
}

static void test_w36_views_blockquote_outline_cond(void) {
    mock_vfs_reset();
    static const char kMd[] = "Alpha line\nBeta line\nGamma line\n";
    static const char kCsv[] = "Name,Score\nAlice,90\nBob,75\n";
    CHECK(mock_vfs_put("/w36v/doc.md", (const u8 *)kMd, (isize)sizeof(kMd) - 1));
    CHECK(mock_vfs_put("/w36v/data.csv", (const u8 *)kCsv, (isize)sizeof(kCsv) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    app->default_wysiwyg = 1;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W36V_WIN_W, W36V_WIN_H, W36V_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/w36v/doc.md", 0) >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);

    /* Partial multi-line selection spanning mid-line 0 to mid-line 1 */
    tab->doc.sel_anchor = W36V_SEL_LO;
    tab->doc.cursor = W36V_SEL_HI;
    tab->doc.has_sel = 1;
    CHECK(note_cmd_exec(app, CMD_WORD_BLOCKQUOTE, W36V_T0) == 1);
    u8 buf[W36V_DOC_BUF_CAP];
    i64 got = doc_read_bytes(&tab->doc, 0, buf, W36V_DOC_BUF_CAP - 1);
    buf[got] = 0;
    CHECK(str_eq(str_make(buf, (isize)got), STR("> Alpha line\n> Beta line\nGamma line\n")));

    /* Toggle again removes "> " cleanly across both selected lines */
    CHECK(note_cmd_exec(app, CMD_WORD_BLOCKQUOTE, W36V_T1) == 1);
    got = doc_read_bytes(&tab->doc, 0, buf, W36V_DOC_BUF_CAP - 1);
    buf[got] = 0;
    CHECK(str_eq(str_make(buf, (isize)got), STR("Alpha line\nBeta line\nGamma line\n")));

    /* Document Outline status naming & outline_rect tracking */
    app->show_outline = 0;
    note_word_toggle_outline(app);
    CHECK(app->show_outline == 1);
    CHECK(cstr_eq(app->status_msg, "Document Outline ON"));
    w24_step(app, &fr, 0);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->outline_rect.w > 0 && v3->outline_rect.h > 0);
    note_word_toggle_outline(app);
    CHECK(app->show_outline == 0);
    CHECK(cstr_eq(app->status_msg, "Document Outline OFF"));
    CHECK(v3->outline_rect.w == 0 && v3->outline_rect.h == 0);

    /* CMD_SPREADSHEET_COND opens and toggles conditional formatting menu on CSV */
    CHECK(note_app_open_path(app, "/w36v/data.csv", 0) >= 0);
    NoteTab *ctab = note_app_active_tab(app);
    CHECK(ctab != 0);
    CHECK(note_cmd_exec(app, CMD_SPREADSHEET_COND, W36V_T0) == 1);
    CHECK(ctab->view_id == VIEW_TABLE);
    const NoteSheetStyles *st = note_sheet_styles_active(ctab);
    CHECK(st != 0 && st->color_menu == (u8)NSH_MENU_COND);
    CHECK(note_cmd_exec(app, CMD_SPREADSHEET_COND, W36V_T1) == 1);
    CHECK(st->color_menu == (u8)NSH_MENU_NONE);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

static void test_w36_views_console_scroll_snap(void) {
    /* Non-divisible viewport height snaps to exact multiple of line height */
    f32 ms = note_console_calc_max_scroll(W36V_TOT_ROWS, W36V_VIEW_H_FRAC, W36V_LINE_H);
    CHECK((i32)ms == W36V_EXP_TOP_ROW * W36V_LINE_H);
    CHECK(((i32)ms % W36V_LINE_H) == 0);

    /* Content fitting completely inside viewport clamps to 0 */
    CHECK(note_console_calc_max_scroll(W36V_SMALL_ROWS, W36V_VIEW_H_FRAC, W36V_LINE_H) == 0.0f);

    /* Tiny viewport still snaps to exact line boundary */
    f32 ms_tiny = note_console_calc_max_scroll(W36V_MED_ROWS, W36V_VIEW_H_TINY, W36V_LINE_H);
    CHECK((i32)ms_tiny == W36V_EXP_TINY_R * W36V_LINE_H);
    CHECK(((i32)ms_tiny % W36V_LINE_H) == 0);

    /* Console open/close updates v3->console_rect */
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    W24Frame fr;
    CHECK(w24_frame_init(&fr, W36V_WIN_W, W36V_WIN_H, W36V_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    note_console_record_run(app,
                            STR("cc -std=c11 -Wall -Wextra \"very_long_source_file_name_for_ellipsize_check.c\" -o out"),
                            STR("."), STR("line 1\nline 2\nline 3\n"), 0, 0, W36V_ELAPSED_MS, 0, 1, W36V_T0);
    w24_step(app, &fr, 0);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->console_rect.w > 0 && v3->console_rect.h > 0);

    note_console_set_open(app, 0, 0);
    w24_step(app, &fr, 0);
    CHECK(v3->console_rect.w == 0 && v3->console_rect.h == 0);

    w24_frame_free(&fr);
    w15_app_free(app);
}

static void test_w36_views_json_mode_pill(void) {
    mock_vfs_reset();
    static const char kJson[] = "{\"name\": \"notedesk\", \"items\": [1, 2, 3]}\n";
    CHECK(mock_vfs_put("/w36v/cfg.json", (const u8 *)kJson, (isize)sizeof(kJson) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;
    CHECK(note_app_open_path(app, "/w36v/cfg.json", 0) >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0 && tab->lang == SYN_LANG_JSON);

    /* Raw JSON shows "Code", JSON Tree view shows "JSON Tree" (not "Code") */
    CHECK(note_tab_set_view(app, tab, VIEW_RAW));
    note_doc_mode_sync(tab);
    CHECK(cstr_eq(note_tab_mode_pill_label(tab), "Code"));

    CHECK(note_tab_set_view(app, tab, VIEW_JSON_TREE));
    note_doc_mode_sync(tab);
    const char *lbl = note_tab_mode_pill_label(tab);
    CHECK(!cstr_eq(lbl, "Code"));
    CHECK(cstr_eq(lbl, "JSON Tree"));

    w15_app_free(app);
    mock_vfs_reset();
}

static void run_w36_views_tests(void) {
    test_w36_views_html_active_doc();
    test_w36_views_nav_back_clears_status();
    test_w36_views_blockquote_outline_cond();
    test_w36_views_console_scroll_snap();
    test_w36_views_json_mode_pill();
}
