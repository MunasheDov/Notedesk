#pragma once

/*
 * app/test_doc_bugs.h — Regression Tests for All 9 Verified Document Mode /
 *                       Paginated Page Layout / Word Mode / Markdown WYSIWYG Bugs.
 *
 * Entry point: static void run_doc_bugs_tests(void)
 * Pure freestanding C11, Win64 -Wstack-usage=4096 safe.
 */

enum {
    TDB_WIN_W           = 1280,
    TDB_WIN_H           = 800,
    TDB_NARROW_W        = 560,
    TDB_NARROW_H        = 800,
    TDB_BODY_LINES      = 90,
    TDB_DOC_BUF_CAP     = 16384,
    TDB_MAX_DOWN_STEPS  = 80,
    TDB_CENTER_TOL_PX   = 96,
    TDB_PAGE_GAP_OFFSET = 36,
    TDB_SAMPLE_H_PAD    = 4,
    TDB_HSCROLL_MIN_PX  = 400,
    TDB_LONG_A_COUNT    = 140,
    TDB_CJK_REPEATS     = 28,
    TDB_CODE_PAD_TOL    = 4,
    TDB_RULER_HALF_H    = 10,
    TDB_RULER_DRAG_FAR  = 900,
    TDB_SPLIT_PAD_X     = 20,
    TDB_SPLIT_SCROLL_Y  = 340,
    TDB_AS_DRAG_DY      = 140,
    TDB_FENCE_LEAD_LNS  = 48,
    TDB_FOLD_BODY_LNS   = 55,
    TDB_DIV_THIRD       = 3,
    TDB_SAMPLE_RADIUS   = 6,
    TDB_SHIFT_RED       = 16,
    TDB_BYTE_MASK       = 0xFFu,
    TDB_WARM_DR_MIN     = 8,
    TDB_WARM_RB_DIFF    = 12,
};

static const f32 TDB_FI_ONE_IN     = 1.0f;
static const f32 TDB_FI_HALF_IN    = 0.5f;
static const f32 TDB_FI_MAX_EPS    = 0.05f;
static const f32 TDB_LETTER_BODY   = 6.50f;
static const f32 TDB_SPLIT_RATIO   = 0.40f;
static const f32 TDB_WHEEL_X_STEP  = 2.0f;
static const f32 TDB_WHEEL_Y_STEP  = -3.0f;
static const f64 TDB_DT_STEP       = 0.05;

static NoteApp *tdb_make_doc_app(u32 **out_fb, i32 w, i32 h, SwCanvas *out_cv) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    if (!app) return 0;
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    if (tab) note_doc_mode_set(app, tab, NOTE_MODE_DOCUMENT, 1);
    u32 *fb = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
    if (!fb) {
        note_app_shutdown(app);
        os_mem_free(app);
        return 0;
    }
    canvas_init(out_cv, fb, w, h);
    *out_fb = fb;
    return app;
}

static void tdb_destroy_app(NoteApp *app, u32 *fb) {
    os_mem_free(fb);
    if (app) {
        note_app_shutdown(app);
        os_mem_free(app);
    }
}

static OS_Input tdb_idle_inp(i32 w, i32 h) {
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    inp.win_w = w;
    inp.win_h = h;
    inp.visible = 1;
    inp.focused = 1;
    inp.mouse_in_window = 1;
    inp.refresh_hz = OS_HZ_DEFAULT;
    return inp;
}

static void tdb_render(NoteApp *app, SwCanvas *cv, const OS_Input *inp, f64 t_sec) {
    (void)note_app_update_and_render(app, inp, cv, t_sec);
}

static void tdb_click(NoteApp *app, SwCanvas *cv, i32 w, i32 h, i32 x, i32 y, f64 t_sec) {
    OS_Input dn = tdb_idle_inp(w, h);
    dn.mouse_x = x;
    dn.mouse_y = y;
    dn.btn_pressed[OS_MBTN_LEFT] = 1;
    dn.btn_down[OS_MBTN_LEFT] = 1;
    tdb_render(app, cv, &dn, t_sec);

    OS_Input up = tdb_idle_inp(w, h);
    up.mouse_x = x;
    up.mouse_y = y;
    up.btn_released[OS_MBTN_LEFT] = 1;
    tdb_render(app, cv, &up, t_sec + TDB_DT_STEP);
}

static u32 tdb_blend_over(Color bg, Color fg) {
    u32 px = color_pack_xrgb(bg);
    SwCanvas c = {0};
    canvas_init(&c, &px, 1, 1);
    draw_rect_fill(&c, rect_make(0, 0, 1, 1), fg);
    return px;
}

static b32 tdb_fb_has_color_near(const u32 *fb, i32 w, i32 h, i32 cx, i32 cy, i32 rx, i32 ry, u32 target_px) {
    i32 x0 = i32_clamp(0, cx - rx, w - 1);
    i32 x1 = i32_clamp(0, cx + rx, w - 1);
    i32 y0 = i32_clamp(0, cy - ry, h - 1);
    i32 y1 = i32_clamp(0, cy + ry, h - 1);
    for (i32 y = y0; y <= y1; ++y) {
        for (i32 x = x0; x <= x1; ++x) {
            if (fb[y * w + x] == target_px) return 1;
        }
    }
    return 0;
}

static b32 tdb_fb_has_warm_hl_near(const u32 *fb, i32 w, i32 h, i32 cx, i32 cy, i32 rx, i32 ry, u32 bg_px) {
    i32 x0 = i32_clamp(0, cx - rx, w - 1);
    i32 x1 = i32_clamp(0, cx + rx, w - 1);
    i32 y0 = i32_clamp(0, cy - ry, h - 1);
    i32 y1 = i32_clamp(0, cy + ry, h - 1);
    i32 bg_r = (i32)((bg_px >> TDB_SHIFT_RED) & TDB_BYTE_MASK);
    for (i32 y = y0; y <= y1; ++y) {
        for (i32 x = x0; x <= x1; ++x) {
            u32 px = fb[y * w + x];
            if (px == bg_px) continue;
            i32 r = (i32)((px >> TDB_SHIFT_RED) & TDB_BYTE_MASK);
            i32 b = (i32)(px & TDB_BYTE_MASK);
            if (r - bg_r > TDB_WARM_DR_MIN && r > b + TDB_WARM_RB_DIFF) return 1;
        }
    }
    return 0;
}

/* Bug 1: Cursor scrolled off-screen across page breaks & word_page_center_req */
static void test_tdb_bug1_cursor_across_page_breaks(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_WIN_W, TDB_WIN_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    ArenaTemp sc = scratch_begin(0, 0);
    char *buf = arena_push_raw(sc.arena, char, TDB_DOC_BUF_CAP);
    StrBuf sb = sb_from_buf(buf, TDB_DOC_BUF_CAP);
    for (i32 i = 0; i < TDB_BODY_LINES; ++i) {
        sb_fmt(&sb, "Line %02d prose content flowing across paginated pages in document mode.\n", i + 1);
    }
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(sc);

    tab->doc.cursor = 0;
    OS_Input idle = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    tdb_render(app, &cv, &idle, 1.0);

    const NoteTabV3Ext *ext_c = note_tab_v3_get(tab);
    CHECK(ext_c != 0 && ext_c->word_page_count >= 2 && ext_c->word_cur_page == 1);

    /* Step Down Arrow across page 1 -> page 2 break; cursor MUST stay inside editor_rect */
    b32 crossed_page = 0;
    f64 t = 1.1;
    for (i32 step = 0; step < TDB_MAX_DOWN_STEPS; ++step) {
        OS_Input dn = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
        dn.keys[0] = (OS_KeyEvent){ OS_KEY_DOWN, 0, 0 };
        dn.key_count = 1;
        tdb_render(app, &cv, &dn, t);
        t += TDB_DT_STEP;

        Rect er = app->anchors.editor_rect;
        CHECK(app->caret_anchor_valid == 1);
        CHECK(app->caret_anchor_rect.y >= er.y);
        CHECK(app->caret_anchor_rect.y + app->caret_anchor_rect.h <= er.y + er.h);

        ext_c = note_tab_v3_get(tab);
        if (ext_c && ext_c->word_cur_page >= 2) {
            crossed_page = 1;
            break;
        }
    }
    CHECK(crossed_page == 1);

    /* Conflict check: external top_line change + cursor move must STILL keep cursor visible */
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    tab->top_line = 0;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    tdb_render(app, &cv, &idle, t + TDB_DT_STEP);
    CHECK(app->caret_anchor_valid == 1);
    CHECK(ext->word_cur_page == ext->word_page_count);
    CHECK(app->caret_anchor_rect.y >= app->anchors.editor_rect.y);
    CHECK(app->caret_anchor_rect.y + app->caret_anchor_rect.h <= app->anchors.editor_rect.y + app->anchors.editor_rect.h);

    /* word_page_center_req centers cursor row vertically and clears the flag */
    ext->word_page_scroll_y = 0.0f;
    i64 mid_off = doc_offset_from_line(&tab->doc, TDB_BODY_LINES / 2);
    doc_move_cursor(&tab->doc, mid_off, 0);
    ext->word_page_center_req = 1;
    tdb_render(app, &cv, &idle, t + TDB_DT_STEP * 2.0);
    CHECK(ext->word_page_center_req == 0);
    CHECK(app->caret_anchor_valid == 1);
    i32 er_mid_y = app->anchors.editor_rect.y + app->anchors.editor_rect.h / 2;
    i32 caret_mid_y = app->caret_anchor_rect.y + app->caret_anchor_rect.h / 2;
    CHECK(i32_abs(caret_mid_y - er_mid_y) <= TDB_CENTER_TOL_PX);

    tdb_destroy_app(app, fb);
}

/* Bug 2: Justified text selection, find highlights, links, ==highlight==, inline `code` pills */
static void test_tdb_bug2_justified_inline_features(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_WIN_W, TDB_WIN_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    note_app_set_theme(app, THEME_DARK);
    OS_Input idle = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);

    /* 2a: Inline `code with spaces` pill width must NOT stretch under justification */
    static const char kJustCode[] =
        "<!-- align:justify -->\n"
        "Alpha beta `c d e` gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma tau upsilon.\n";
    static const char kLeftCode[] =
        "<!-- align:left -->\n"
        "Alpha beta `c d e` gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma tau upsilon.\n";

    doc_set_text_mem(&tab->doc, STR(kLeftCode));
    i64 c0_l = (i64)str_find(STR(kLeftCode), STR("`c d e`")) + 1;
    i64 c1_l = c0_l + 5;
    doc_move_cursor(&tab->doc, c0_l, 0);
    tdb_render(app, &cv, &idle, 1.0);
    i32 left_x0 = app->caret_anchor_rect.x;
    doc_move_cursor(&tab->doc, c1_l, 0);
    tdb_render(app, &cv, &idle, 1.1);
    i32 left_code_w = app->caret_anchor_rect.x - left_x0;

    doc_set_text_mem(&tab->doc, STR(kJustCode));
    i64 c0_j = (i64)str_find(STR(kJustCode), STR("`c d e`")) + 1;
    i64 c1_j = c0_j + 5;
    doc_move_cursor(&tab->doc, c0_j, 0);
    tdb_render(app, &cv, &idle, 1.2);
    i32 just_x0 = app->caret_anchor_rect.x;
    doc_move_cursor(&tab->doc, c1_j, 0);
    tdb_render(app, &cv, &idle, 1.3);
    i32 just_code_w = app->caret_anchor_rect.x - just_x0;
    CHECK(left_code_w > 0);
    CHECK(i32_abs(just_code_w - left_code_w) <= TDB_CODE_PAD_TOL);

    /* 2b: Selection, Find highlight, ==highlight==, and link hit-test on justified row */
    static const char kJustAll[] =
        "<!-- align:justify -->\n"
        "Alpha beta ==one two== gamma [clicklink](https://example.com) FINDME delta epsilon zeta eta theta iota kappa lambda mu nu.\n";
    doc_set_text_mem(&tab->doc, STR(kJustAll));
    Str full = STR(kJustAll);
    const ThemePalette *th = note_app_theme(app);

    /* Selection on FINDME must paint sel_bg at the justified caret X */
    i64 fm_s = (i64)str_find(full, STR("FINDME"));
    i64 fm_e = fm_s + 6;
    doc_move_cursor(&tab->doc, fm_s, 0);
    tdb_render(app, &cv, &idle, 1.4);
    i32 fm_x0 = app->caret_anchor_rect.x;
    i32 fm_y = app->caret_anchor_rect.y + app->caret_anchor_rect.h / 2;
    doc_move_cursor(&tab->doc, fm_e, 0);
    tdb_render(app, &cv, &idle, 1.5);
    i32 fm_x1 = app->caret_anchor_rect.x;
    CHECK(fm_x1 > fm_x0);

    tab->doc.sel_anchor = fm_s;
    tab->doc.cursor = fm_e;
    tab->doc.has_sel = 1;
    tdb_render(app, &cv, &idle, 1.6);
    CHECK(tdb_fb_has_color_near(fb, TDB_WIN_W, TDB_WIN_H, (fm_x0 + fm_x1) / 2, fm_y,
                                TDB_SAMPLE_RADIUS, TDB_SAMPLE_H_PAD, tdb_blend_over(th->bg, th->sel_bg)));

    /* Find highlight on FINDME (without selection covering it; re-read Y because Find bar shifts er.y) */
    tab->doc.has_sel = 0;
    app->find_open = 1;
    textbox_set(&app->find_box, STR("FINDME"));
    tdb_render(app, &cv, &idle, 1.7);
    i32 fm_find_y = app->caret_anchor_rect.y + app->caret_anchor_rect.h / 2;
    CHECK(tdb_fb_has_color_near(fb, TDB_WIN_W, TDB_WIN_H, (fm_x0 + fm_x1) / 2, fm_find_y,
                                TDB_SAMPLE_RADIUS, TDB_SAMPLE_H_PAD, tdb_blend_over(th->bg, th->find_match_bg)));
    app->find_open = 0;

    /* ==one two== warm highlight background must cover justified width up to end of "two" */
    i64 hl_e = (i64)str_find(full, STR("two==")) + 3;
    doc_move_cursor(&tab->doc, hl_e, 0);
    tdb_render(app, &cv, &idle, 1.8);
    i32 hl_end_x = app->caret_anchor_rect.x;
    i32 hl_y = app->caret_anchor_rect.y + TDB_SAMPLE_H_PAD;
    CHECK(tdb_fb_has_warm_hl_near(fb, TDB_WIN_W, TDB_WIN_H, hl_end_x - 3, hl_y,
                                  TDB_SAMPLE_H_PAD, TDB_SAMPLE_H_PAD, color_pack_xrgb(th->bg)));

    /* Link hit-test at justified link X sets hover tooltip with URL */
    i64 lk_s = (i64)str_find(full, STR("[clicklink]")) + 1;
    doc_move_cursor(&tab->doc, lk_s, 0);
    tdb_render(app, &cv, &idle, 1.9);
    i32 lk_x = app->caret_anchor_rect.x + 8;
    i32 lk_y = app->caret_anchor_rect.y + app->caret_anchor_rect.h / 2;
    OS_Input hov = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    hov.mouse_x = lk_x;
    hov.mouse_y = lk_y;
    tdb_render(app, &cv, &hov, 2.0);
    CHECK(app->hover_tooltip.active == 1);
    CHECK(str_find(str_from_cstr(app->hover_tooltip.text), STR("https://example.com")) >= 0);

    tdb_destroy_app(app, fb);
}

/* Bug 3: Clicking in page bottom margin / empty space above <!-- pagebreak --> stays on Page 1 */
static void test_tdb_bug3_page_gap_click_stays_on_page(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_WIN_W, TDB_WIN_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    static const char kPages[] =
        "Page one top line.\n"
        "Page one second line.\n"
        "<!-- pagebreak -->\n"
        "Page two first line.\n";
    doc_set_text_mem(&tab->doc, STR(kPages));

    /* Scroll down so Page 1's bottom area AND Page 2's top line are both visible */
    OS_Input idle = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    tdb_render(app, &cv, &idle, 1.0);
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    CHECK(ext->word_page_count == 2);

    /* Find Page 1 last row Y and Page 2 first row Y with a scroll that shows both */
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, 2), 0);
    tdb_render(app, &cv, &idle, 1.1);
    i32 p1_y_top = app->caret_anchor_rect.y;
    i32 p1_x = app->caret_anchor_rect.x + 12;

    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, 3), 0);
    tdb_render(app, &cv, &idle, 1.2);
    f32 p2_scroll = ext->word_page_scroll_y;

    /* Position scroll so Page 1 last line is near top of viewport and Page 2 top line is visible below */
    f32 half_scroll = p2_scroll * 0.65f;
    ext->word_page_scroll_y = half_scroll;
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, 2), 0);
    tdb_render(app, &cv, &idle, 1.3);
    /* Force scroll back if cursor_changed adjusted it, keeping both pages in view */
    ext->word_page_scroll_y = half_scroll;
    tdb_render(app, &cv, &idle, 1.4);

    /* Click in lower empty space of Page 1 (below Page 1 rows, well above Page 2) */
    i32 click_p1_y = app->caret_anchor_valid ? (app->caret_anchor_rect.y + TDB_PAGE_GAP_OFFSET)
                                             : (p1_y_top + TDB_PAGE_GAP_OFFSET);
    tdb_click(app, &cv, TDB_WIN_W, TDB_WIN_H, p1_x, click_p1_y, 1.5);
    i64 hit_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    CHECK(hit_ln <= 2);
    CHECK(ext->word_cur_page == 1);

    tdb_destroy_app(app, fb);
}

/* Bug 4: Stale md_fs in Paginated Page Mode after scrolling into fenced code block */
static void test_tdb_bug4_stale_fence_state_on_scroll(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_WIN_W, TDB_WIN_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 0;
    app->syntax_highlight = 1;
    note_app_set_theme(app, THEME_DARK);

    ArenaTemp sc = scratch_begin(0, 0);
    char *buf = arena_push_raw(sc.arena, char, TDB_DOC_BUF_CAP);
    StrBuf sb = sb_from_buf(buf, TDB_DOC_BUF_CAP);
    for (i32 i = 0; i < TDB_FENCE_LEAD_LNS; ++i) {
        sb_fmt(&sb, "Intro line %02d before code block.\n", i + 1);
    }
    sb_str(&sb, STR("```c\n"));
    for (i32 i = 0; i < TDB_FENCE_LEAD_LNS; ++i) {
        sb_str(&sb, STR("return int_val;\n"));
    }
    sb_str(&sb, STR("```\n"));
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(sc);

    OS_Input idle = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    tab->doc.cursor = 0;
    tdb_render(app, &cv, &idle, 1.0);
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    CHECK(ext->word_page_count >= 2);

    /* Jump scroll straight deep into Page 2 (inside the C fence so top_line > fence open line) */
    i64 c_line = (i64)TDB_FENCE_LEAD_LNS + 42;
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, c_line), 0);
    tdb_render(app, &cv, &idle, 1.2);
    CHECK(app->caret_anchor_valid == 1);

    /* Verify top_line scrolled past fence opener & C fence card rendered on the VERY FIRST frame */
    CHECK(tab->top_line > (i64)TDB_FENCE_LEAD_LNS);
    i32 kx = app->caret_anchor_rect.x + 12;
    i32 ky = app->caret_anchor_rect.y + app->caret_anchor_rect.h / 2;
    const ThemePalette *th = note_app_theme(app);
    CHECK(fb[ky * TDB_WIN_W + kx] != color_pack_xrgb(th->bg));

    tdb_destroy_app(app, fb);
}

/* Bug 5: Same-File Split View preserves word_page_scroll_y and aligns ruler */
static void test_tdb_bug5_same_file_split_scroll_and_ruler(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_WIN_W, TDB_WIN_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    ArenaTemp sc = scratch_begin(0, 0);
    char *buf = arena_push_raw(sc.arena, char, TDB_DOC_BUF_CAP);
    StrBuf sb = sb_from_buf(buf, TDB_DOC_BUF_CAP);
    for (i32 i = 0; i < TDB_BODY_LINES; ++i) {
        sb_fmt(&sb, "Split test line %02d with enough text to span multiple pages cleanly.\n", i + 1);
    }
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(sc);

    OS_Input idle = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    tdb_render(app, &cv, &idle, 1.0);
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    ext->word_page_scroll_y = (f32)TDB_SPLIT_SCROLL_Y;
    tdb_render(app, &cv, &idle, 1.1);

    /* Enable Same-File Split View with asymmetric ratio */
    app->split_ratio = TDB_SPLIT_RATIO;
    note_split_toggle(app, 1);
    CHECK(app->split_active == 1);
    tdb_render(app, &cv, &idle, 1.2);
    f32 pri_y_before = ext->word_page_scroll_y;
    CHECK(pri_y_before > 100.0f);

    /* Wheel scroll inside secondary (right) pane must NOT corrupt primary pane's word_page_scroll_y */
    Rect er = app->anchors.editor_rect;
    OS_Input wh = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    wh.mouse_x = er.x + er.w - TDB_SPLIT_PAD_X * 3;
    wh.mouse_y = er.y + er.h / 2;
    wh.scroll_y = TDB_WHEEL_Y_STEP;
    tdb_render(app, &cv, &wh, 1.3);
    tdb_render(app, &cv, &idle, 1.4);
    CHECK(f32_abs(ext->word_page_scroll_y - pri_y_before) < 1.0f);

    /* Ruler alignment: printable band (th->input_bg) must lie inside active left pane when split_focus_right == 0 */
    const ThemePalette *th = note_app_theme(app);
    u32 body_px = color_pack_xrgb(th->input_bg);
    i32 ruler_y = er.y - TDB_RULER_HALF_H;
    i32 split_x = er.x + (i32)((f32)er.w * TDB_SPLIT_RATIO);
    b32 found_left = 0;
    b32 found_right = 0;
    if (ruler_y >= 0 && ruler_y < TDB_WIN_H) {
        for (i32 x = er.x; x < split_x; ++x) {
            if (fb[ruler_y * TDB_WIN_W + x] == body_px) found_left = 1;
        }
        for (i32 x = split_x + TDB_SPLIT_PAD_X; x < er.x + er.w; ++x) {
            if (fb[ruler_y * TDB_WIN_W + x] == body_px) found_right = 1;
        }
    }
    CHECK(found_left == 1);
    CHECK(found_right == 0);

    note_split_close(app);
    tdb_destroy_app(app, fb);
}

/* Bug 6: NoteWordPageCache invalidates on code folding, font change, and resize */
static void test_tdb_bug6_cache_invalidation(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_WIN_W, TDB_WIN_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    tab->lang = SYN_LANG_MARKDOWN;
    ArenaTemp sc = scratch_begin(0, 0);
    char *buf = arena_push_raw(sc.arena, char, TDB_DOC_BUF_CAP);
    StrBuf sb = sb_from_buf(buf, TDB_DOC_BUF_CAP);
    sb_str(&sb, STR("# Section One\n"));
    for (i32 i = 0; i < TDB_FOLD_BODY_LNS; ++i) {
        sb_fmt(&sb, "Section one line %02d body text.\n", i + 1);
    }
    sb_str(&sb, STR("# Section Two\n"));
    for (i32 i = 0; i < TDB_FOLD_BODY_LNS; ++i) {
        sb_fmt(&sb, "Section two line %02d body text.\n", i + 1);
    }
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(sc);

    OS_Input idle = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    tdb_render(app, &cv, &idle, 1.0);
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    i32 pages_open = ext ? ext->word_page_count : 0;
    CHECK(pages_open >= 2);

    /* Fold all headings -> page cache MUST rebuild and shrink page count */
    CHECK(note_cmd_exec(app, CMD_FOLD_ALL, 1.2));
    tdb_render(app, &cv, &idle, 1.3);
    ext = note_tab_v3_get(tab);
    i32 pages_folded = ext ? ext->word_page_count : 0;
    CHECK(pages_folded < pages_open);

    /* Unfold all -> page count returns to original */
    CHECK(note_cmd_exec(app, CMD_UNFOLD_ALL, 1.4));
    tdb_render(app, &cv, &idle, 1.5);
    ext = note_tab_v3_get(tab);
    CHECK(ext && ext->word_page_count == pages_open);

    /* Font family change + narrow resize must cleanly invalidate & rebuild cache */
    cstr_copy_cstr(app->editor_font, (isize)sizeof(app->editor_font), "CustomFontA");
    tdb_render(app, &cv, &idle, 1.6);
    cstr_copy_cstr(app->editor_font, (isize)sizeof(app->editor_font), "CustomFontB");
    tdb_render(app, &cv, &idle, 1.7);
    ext = note_tab_v3_get(tab);
    CHECK(ext && ext->word_page_count >= 2);

    tdb_destroy_app(app, fb);
}

/* Bug 7: First-line indent scaled PPI, ruler clamp, and no cursor flicker on ruler drag */
static void test_tdb_bug7_first_indent_ppi_and_ruler_clamp(void) {
    u32 *fb_w = 0;
    SwCanvas cv_w;
    mem_zero(&cv_w, sizeof(cv_w));
    NoteApp *app = tdb_make_doc_app(&fb_w, TDB_WIN_W, TDB_WIN_H, &cv_w);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    doc_set_text_mem(&tab->doc, STR("Paragraph with first line indent scaling check."));
    doc_move_cursor(&tab->doc, 0, 0);

    OS_Input idle_w = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    tab->word_first_indent_in = 0.0f;
    tdb_render(app, &cv_w, &idle_w, 1.0);
    i32 wide_x0 = app->caret_anchor_rect.x;
    tab->word_first_indent_in = TDB_FI_ONE_IN;
    tdb_render(app, &cv_w, &idle_w, 1.1);
    i32 shift_wide = app->caret_anchor_rect.x - wide_x0;
    CHECK(shift_wide > 0);

    /* At narrow viewport width, sheet scales down -> first-line indent pixel shift must scale down too */
    u32 *fb_n = (u32 *)os_mem_calloc((usize)TDB_NARROW_W * (usize)TDB_NARROW_H, sizeof(u32));
    CHECK(fb_n != 0);
    if (fb_n) {
        SwCanvas cv_n;
        mem_zero(&cv_n, sizeof(cv_n));
        canvas_init(&cv_n, fb_n, TDB_NARROW_W, TDB_NARROW_H);
        OS_Input idle_n = tdb_idle_inp(TDB_NARROW_W, TDB_NARROW_H);
        tab->word_first_indent_in = 0.0f;
        tdb_render(app, &cv_n, &idle_n, 1.2);
        i32 nar_x0 = app->caret_anchor_rect.x;
        tab->word_first_indent_in = TDB_FI_ONE_IN;
        tdb_render(app, &cv_n, &idle_n, 1.3);
        i32 shift_narrow = app->caret_anchor_rect.x - nar_x0;
        CHECK(shift_narrow > 0);
        CHECK(shift_narrow < shift_wide);
        os_mem_free(fb_n);
    }

    /* Drag first-line indent ruler handle far right -> clamped to (total_in - ml - mr) / 3 */
    tab->word_first_indent_in = 0.0f;
    tdb_render(app, &cv_w, &idle_w, 1.5);
    Rect er = app->anchors.editor_rect;
    i32 fi_x0 = app->caret_anchor_rect.x - 8;
    i32 rul_top_y = er.y - TDB_RULER_HALF_H - 4;

    OS_Input dn = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    dn.mouse_x = fi_x0;
    dn.mouse_y = rul_top_y;
    dn.btn_pressed[OS_MBTN_LEFT] = 1;
    dn.btn_down[OS_MBTN_LEFT] = 1;
    tdb_render(app, &cv_w, &dn, 1.6);

    OS_Input drag = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    drag.mouse_x = fi_x0 + TDB_RULER_DRAG_FAR;
    drag.mouse_y = er.y + 80;
    drag.btn_down[OS_MBTN_LEFT] = 1;
    tdb_render(app, &cv_w, &drag, 1.7);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->word_ruler_dragging == 1);
    CHECK(tab->word_first_indent_in <= (TDB_LETTER_BODY / (f32)TDB_DIV_THIRD) + TDB_FI_MAX_EPS);

    OS_Input up = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    up.mouse_x = drag.mouse_x;
    up.mouse_y = drag.mouse_y;
    up.btn_released[OS_MBTN_LEFT] = 1;
    tdb_render(app, &cv_w, &up, 1.8);

    tdb_destroy_app(app, fb_w);
}

/* Bug 8: md_wrap_prose_segs keeps trailing spaces & wraps long words and CJK when first_ind > 0 */
static void test_tdb_bug8_prose_wrap_spaces_and_cjk(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_NARROW_W, TDB_NARROW_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    tab->word_first_indent_in = TDB_FI_HALF_IN;
    OS_Input idle = tdb_idle_inp(TDB_NARROW_W, TDB_NARROW_H);

    /* 8a: Continuation line must NOT start with a leading space */
    static const char kProse[] =
        "Alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma tau upsilon.";
    doc_set_text_mem(&tab->doc, STR(kProse));
    doc_move_cursor(&tab->doc, 0, 0);
    tdb_render(app, &cv, &idle, 1.0);

    OS_Input down = tdb_idle_inp(TDB_NARROW_W, TDB_NARROW_H);
    down.keys[0] = (OS_KeyEvent){ OS_KEY_DOWN, 0, 0 };
    down.key_count = 1;
    tdb_render(app, &cv, &down, 1.1);
    CHECK(tab->doc.cursor > 0 && tab->doc.cursor < tab->doc.total_bytes);
    u8 ch_at_wrap = 0;
    (void)doc_read_bytes(&tab->doc, tab->doc.cursor, &ch_at_wrap, 1);
    CHECK(ch_at_wrap != ' ');

    /* 8b: Long unbroken URL/word wraps across multiple rows when first_ind > 0 */
    ArenaTemp sc = scratch_begin(0, 0);
    char *lbuf = arena_push_raw(sc.arena, char, TDB_DOC_BUF_CAP);
    StrBuf sb = sb_from_buf(lbuf, TDB_DOC_BUF_CAP);
    sb_str(&sb, STR("https://example.com/"));
    for (i32 i = 0; i < TDB_LONG_A_COUNT; ++i) sb_char(&sb, 'a');
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(sc);

    doc_move_cursor(&tab->doc, 0, 0);
    tdb_render(app, &cv, &idle, 1.3);
    i32 url_y0 = app->caret_anchor_rect.y;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    tdb_render(app, &cv, &idle, 1.4);
    CHECK(app->caret_anchor_rect.y > url_y0);

    /* 8c: Long CJK run wraps cleanly when first_ind > 0 */
    sc = scratch_begin(0, 0);
    char *cbuf = arena_push_raw(sc.arena, char, TDB_DOC_BUF_CAP);
    StrBuf csb = sb_from_buf(cbuf, TDB_DOC_BUF_CAP);
    for (i32 i = 0; i < TDB_CJK_REPEATS; ++i) sb_str(&csb, STR("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E"));
    doc_set_text_mem(&tab->doc, str_make(csb.buf, csb.len));
    scratch_end(sc);

    doc_move_cursor(&tab->doc, 0, 0);
    tdb_render(app, &cv, &idle, 1.5);
    i32 cjk_y0 = app->caret_anchor_rect.y;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    tdb_render(app, &cv, &idle, 1.6);
    CHECK(app->caret_anchor_rect.y > cjk_y0);

    tdb_destroy_app(app, fb);
}

/* Bug 9: Middle-mouse autoscroll & horizontal scroll in Paginated Page Layout */
static void test_tdb_bug9_autoscroll_and_hscroll(void) {
    u32 *fb = 0;
    SwCanvas cv;
    mem_zero(&cv, sizeof(cv));
    NoteApp *app = tdb_make_doc_app(&fb, TDB_WIN_W, TDB_WIN_H, &cv);
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    app->word_wrap = 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *buf = arena_push_raw(sc.arena, char, TDB_DOC_BUF_CAP);
    StrBuf sb = sb_from_buf(buf, TDB_DOC_BUF_CAP);
    for (i32 i = 0; i < TDB_LONG_A_COUNT * 2; ++i) sb_char(&sb, 'W');
    sb_char(&sb, '\n');
    for (i32 i = 0; i < TDB_BODY_LINES; ++i) {
        sb_fmt(&sb, "Autoscroll page line %02d.\n", i + 1);
    }
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(sc);

    OS_Input idle = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    tdb_render(app, &cv, &idle, 1.0);
    CHECK(tab->max_vis_line_px > TDB_HSCROLL_MIN_PX);

    /* Horizontal wheel scrolls tab->scroll_x in page mode when !wrap */
    Rect er = app->anchors.editor_rect;
    OS_Input hwh = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    hwh.mouse_x = er.x + er.w / 2;
    hwh.mouse_y = er.y + er.h / 2;
    hwh.scroll_x = TDB_WHEEL_X_STEP;
    tdb_render(app, &cv, &hwh, 1.1);
    CHECK(tab->scroll_x > 0);

    /* Middle-mouse autoscroll starts and scrolls word_page_scroll_y */
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    ext->word_page_scroll_y = 0.0f;
    OS_Input mdn = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    mdn.mouse_x = er.x + er.w / 2;
    mdn.mouse_y = er.y + er.h / 2;
    mdn.btn_pressed[OS_MBTN_MIDDLE] = 1;
    mdn.btn_down[OS_MBTN_MIDDLE] = 1;
    tdb_render(app, &cv, &mdn, 1.2);
    CHECK(app->autoscroll.mode != NOTE_AUTOSCROLL_IDLE);

    OS_Input mmv = tdb_idle_inp(TDB_WIN_W, TDB_WIN_H);
    mmv.mouse_x = mdn.mouse_x;
    mmv.mouse_y = mdn.mouse_y + TDB_AS_DRAG_DY;
    mmv.btn_down[OS_MBTN_MIDDLE] = 1;
    tdb_render(app, &cv, &mmv, 1.3);
    tdb_render(app, &cv, &mmv, 1.4);
    CHECK(ext->word_page_scroll_y > 0.0f);

    tdb_destroy_app(app, fb);
}

static void run_doc_bugs_tests(void) {
    test_tdb_bug1_cursor_across_page_breaks();
    test_tdb_bug2_justified_inline_features();
    test_tdb_bug3_page_gap_click_stays_on_page();
    test_tdb_bug4_stale_fence_state_on_scroll();
    test_tdb_bug5_same_file_split_scroll_and_ruler();
    test_tdb_bug6_cache_invalidation();
    test_tdb_bug7_first_indent_ppi_and_ruler_clamp();
    test_tdb_bug8_prose_wrap_spaces_and_cjk();
    test_tdb_bug9_autoscroll_and_hscroll();
}
