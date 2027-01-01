#pragma once

/*
 * app/test_w32_modes_find.h — Unit Tests for Wave 3C: Cross-Mode Ctrl+F,
 * Selection & Navigation across Diff, Console, Hex, JSON & SQLite (Pure C11).
 *
 * Included by app/test_core.c (wired in Gather 3).
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern void note_diff_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw);
extern b32  note_diff_ux_query_state(const NoteApp *app, b32 *out_find_open, i32 *out_match_count,
                                     i32 *out_cur_vrow, i32 *out_sel_lo, i32 *out_sel_hi);
extern void note_diff_ux_set_selection(NoteApp *app, i32 anchor_vrow, i32 cur_vrow, i32 side);
extern b32  note_console_handle_input(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw);
extern b32  note_console_ux_query_find(const NoteApp *app, b32 *out_open, b32 *out_focused,
                                       i32 *out_matches, i64 *out_lo, i64 *out_hi);
extern i32  note_hex_parse_pattern_pub(Str query, u8 *out_buf, i32 cap);
extern b32  note_hex_parse_offset_pub(Str query, i64 *out_off);
extern b32  note_hex_find_pub(NoteApp *app, NoteTab *tab, Str query, b32 backward, i64 *out_off);
extern b32  note_hex_copy_range_pub(NoteApp *app, const NoteTab *tab, i64 lo, i64 hi, b32 ascii_pane);
extern void note_hex_handle_keys_pub(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw);
extern Str  note_json_format_path_pub(NoteTab *tab, char *out_buf, isize cap);
extern b32  note_json_find_pub(NoteTab *tab, Str query, i32 dir, i32 *out_matches, i32 *out_sel_line);
extern b32  note_json_jump_err_pub(NoteApp *app, NoteTab *tab);
extern void note_json_tree_handle_input(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw);
extern b32  note_sqlite_ext_query_state(NoteApp *app, NoteTab *tab, u8 *out_sub_focus, i32 *out_pending_count);
extern b32  note_sqlite_ext_test_unstage(NoteApp *app, NoteTab *tab);
extern b32  note_sqlite_ext_stage_dummy(NoteApp *app, NoteTab *tab, i64 row, i32 col, Str val);

static OS_Input w32_make_key_inp(OS_Key key, u32 mods) {
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    inp.focused = 1;
    inp.keys[0].key = key;
    inp.keys[0].mods = mods;
    inp.key_count = 1;
    return inp;
}

static OS_Input w32_make_text_inp(Str txt) {
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    inp.focused = 1;
    isize n = isize_min(txt.len, (isize)sizeof(inp.text_utf8));
    if (n > 0) mem_copy(inp.text_utf8, txt.data, (usize)n);
    inp.text_len = n;
    return inp;
}

/* ---- 1. Hex Byte-Pattern, ASCII Search, Goto Offset & Byte-Range Copy ---- */

static void test_w32_hex_find_goto_copy(void) {
    mock_vfs_reset();

    u8 raw[64];
    mem_zero(raw, sizeof(raw));
    raw[2] = 0x4Du;
    raw[3] = 0x5Au;
    raw[4] = 0x90u;
    raw[5] = 0x00u;
    const char *hello = "hello";
    mem_copy(raw + 16, hello, 5);
    raw[40] = 0xDEu;
    raw[41] = 0xADu;
    raw[42] = 0xBEu;
    raw[43] = 0xEFu;

    /* Pattern parser checks: hex pairs, 0x prefix, plain ASCII, quoted ASCII */
    u8 pat[32];
    CHECK(note_hex_parse_pattern_pub(STR("4D 5A 90"), pat, 32) == 3);
    CHECK(pat[0] == 0x4Du && pat[1] == 0x5Au && pat[2] == 0x90u);
    CHECK(note_hex_parse_pattern_pub(STR("0x4D5A"), pat, 32) == 2);
    CHECK(pat[0] == 0x4Du && pat[1] == 0x5Au);
    CHECK(note_hex_parse_pattern_pub(STR("hello"), pat, 32) == 5);
    CHECK(mem_eq(pat, "hello", 5));
    CHECK(note_hex_parse_pattern_pub(STR("\"4D 5A\""), pat, 32) == 5);
    CHECK(mem_eq(pat, "4D 5A", 5));

    /* Offset parser checks */
    i64 off = 0;
    CHECK(note_hex_parse_offset_pub(STR("0x20"), &off) && off == 32);
    CHECK(note_hex_parse_offset_pub(STR("1a0h"), &off) && off == 0x1A0);
    CHECK(note_hex_parse_offset_pub(STR("48"), &off) && off == 48);

    CHECK(mock_vfs_put("/hex/sample.bin", raw, (isize)sizeof(raw)));
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    i32 tidx = note_app_open_path(app, "/hex/sample.bin", 0);
    CHECK(tidx >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) {
        w15_app_free(app);
        return;
    }
    if (!tab->hex_mode) note_hex_toggle(app);
    CHECK(tab->hex_mode == 1);

    /* Direct find: hex byte sequence & ASCII */
    i64 found_off = -1;
    CHECK(note_hex_find_pub(app, tab, STR("4D 5A"), 0, &found_off));
    CHECK(found_off == 2 && tab->hex_sel_off == 2);
    CHECK(note_hex_find_pub(app, tab, STR("hello"), 0, &found_off));
    CHECK(found_off == 16 && tab->hex_sel_off == 16);

    /* Interactive Ctrl+F -> pattern -> Enter -> Esc */
    b32 redraw = 0;
    OS_Input k_cf = w32_make_key_inp(OS_KEY_F, OS_MOD_CTRL);
    note_hex_handle_keys_pub(app, tab, &k_cf, &redraw);
    OS_Input t_pat = w32_make_text_inp(STR("DE AD BE EF"));
    note_hex_handle_keys_pub(app, tab, &t_pat, &redraw);
    OS_Input k_ret = w32_make_key_inp(OS_KEY_RETURN, 0);
    note_hex_handle_keys_pub(app, tab, &k_ret, &redraw);
    CHECK(tab->hex_sel_off == 40);
    OS_Input k_esc = w32_make_key_inp(OS_KEY_ESCAPE, 0);
    note_hex_handle_keys_pub(app, tab, &k_esc, &redraw);

    /* Interactive Ctrl+G -> Goto offset 0x20 -> Enter */
    OS_Input k_cg = w32_make_key_inp(OS_KEY_G, OS_MOD_CTRL);
    note_hex_handle_keys_pub(app, tab, &k_cg, &redraw);
    OS_Input t_off = w32_make_text_inp(STR("0x20"));
    note_hex_handle_keys_pub(app, tab, &t_off, &redraw);
    note_hex_handle_keys_pub(app, tab, &k_ret, &redraw);
    CHECK(tab->hex_sel_off == 32);

    /* Shift+Arrow byte-range selection + Ctrl+C hex copy & ASCII copy */
    tab->hex_sel_off = 2;
    OS_Input k_sr = w32_make_key_inp(OS_KEY_RIGHT, OS_MOD_SHIFT);
    note_hex_handle_keys_pub(app, tab, &k_sr, &redraw);
    note_hex_handle_keys_pub(app, tab, &k_sr, &redraw);
    CHECK(tab->hex_sel_off == 4);
    OS_Input k_cc = w32_make_key_inp(OS_KEY_C, OS_MOD_CTRL);
    note_hex_handle_keys_pub(app, tab, &k_cc, &redraw);
    Str clip = os_clipboard_get(&app->frame);
    CHECK(str_eq(clip, STR("4D 5A 90")));

    CHECK(note_hex_copy_range_pub(app, tab, 16, 20, 1));
    clip = os_clipboard_get(&app->frame);
    CHECK(str_eq(clip, STR("hello")));

    w15_app_free(app);
}

/* ---- 2. JSONPath Generation, JSON Search Auto-Expand & Parse Error Jump ---- */

static void test_w32_json_find_path_err(void) {
    mock_vfs_reset();

    static const char kJson[] =
        "{\n"
        "  \"a\": {\n"
        "    \"b\": [\n"
        "      10,\n"
        "      {\"name\": \"needle_val\"}\n"
        "    ]\n"
        "  },\n"
        "  \"items\": [\n"
        "    {\"name\": \"zero\"},\n"
        "    {\"name\": \"one\"},\n"
        "    {\"name\": \"target_item\"}\n"
        "  ],\n"
        "  \"meta\": {\"weird-key\": 42}\n"
        "}\n";

    static const char kBadJson[] =
        "{\n"
        "  \"ok\": 1,\n"
        "  \"bad\": [1, ]\n"
        "}\n";

    CHECK(mock_vfs_put("/json/data.json", (const u8 *)kJson, (isize)sizeof(kJson) - 1));
    CHECK(mock_vfs_put("/json/broken.json", (const u8 *)kBadJson, (isize)sizeof(kBadJson) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    i32 tidx = note_app_open_path(app, "/json/data.json", 0);
    CHECK(tidx >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) {
        w15_app_free(app);
        return;
    }
    (void)note_tab_set_view(app, tab, VIEW_JSON_TREE);

    /* Search deep nested value -> auto-expands ancestors & builds JSONPath $.a.b[1].name */
    i32 matches = 0;
    i32 sel_line = -1;
    char pbuf[256];
    CHECK(note_json_find_pub(tab, STR("needle_val"), 0, &matches, &sel_line));
    CHECK(matches == 1 && sel_line == 4);
    Str p1 = note_json_format_path_pub(tab, pbuf, (isize)sizeof(pbuf));
    CHECK(str_eq(p1, STR("$.a.b[1].name")));

    /* Search items[2].name and copy path via Ctrl+Shift+C */
    CHECK(note_json_find_pub(tab, STR("target_item"), 0, &matches, &sel_line));
    CHECK(matches == 1);
    Str p2 = note_json_format_path_pub(tab, pbuf, (isize)sizeof(pbuf));
    CHECK(str_eq(p2, STR("$.items[2].name")));

    b32 redraw = 0;
    OS_Input k_csc = w32_make_key_inp(OS_KEY_C, OS_MOD_CTRL | OS_MOD_SHIFT);
    note_json_tree_handle_input(app, tab, &k_csc, &redraw);
    CHECK(str_eq(os_clipboard_get(&app->frame), STR("$.items[2].name")));

    /* Bracket-quoted key JSONPath */
    CHECK(note_json_find_pub(tab, STR("weird-key"), 0, &matches, &sel_line));
    Str p3 = note_json_format_path_pub(tab, pbuf, (isize)sizeof(pbuf));
    CHECK(str_eq(p3, STR("$.meta[\"weird-key\"]")));

    /* Interactive Ctrl+F inside JSON tree */
    OS_Input k_cf = w32_make_key_inp(OS_KEY_F, OS_MOD_CTRL);
    note_json_tree_handle_input(app, tab, &k_cf, &redraw);
    OS_Input t_q = w32_make_text_inp(STR("needle_val"));
    note_json_tree_handle_input(app, tab, &t_q, &redraw);
    Str p4 = note_json_format_path_pub(tab, pbuf, (isize)sizeof(pbuf));
    CHECK(str_eq(p4, STR("$.a.b[1].name")));
    OS_Input k_esc = w32_make_key_inp(OS_KEY_ESCAPE, 0);
    note_json_tree_handle_input(app, tab, &k_esc, &redraw);

    /* Parse Error -> Jump to Error Line switches to VIEW_RAW on err_line */
    i32 bidx = note_app_open_path(app, "/json/broken.json", 0);
    CHECK(bidx >= 0);
    NoteTab *btab = note_app_active_tab(app);
    CHECK(btab != 0);
    if (btab) {
        (void)note_tab_set_view(app, btab, VIEW_JSON_TREE);
        CHECK(note_json_jump_err_pub(app, btab));
        CHECK(btab->view_id == VIEW_RAW);
        CHECK(doc_line_from_offset(&btab->doc, btab->doc.cursor) == 2);
    }

    w15_app_free(app);
}

/* ---- 3. Diff In-View Find, Row Selection Copy & Alt+Right Hunk Apply ---- */

static void test_w32_diff_find_sel_apply(void) {
    mock_vfs_reset();

    static const char kLeft[]  = "alpha\nbeta_left\ngamma\ndelta\n";
    static const char kRight[] = "alpha\nbeta_right\ngamma\ndelta_target\n";
    CHECK(mock_vfs_put("/diff/a.txt", (const u8 *)kLeft, (isize)sizeof(kLeft) - 1));
    CHECK(mock_vfs_put("/diff/b.txt", (const u8 *)kRight, (isize)sizeof(kRight) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    i32 t0 = note_app_open_path(app, "/diff/a.txt", 0);
    i32 t1 = note_app_open_path(app, "/diff/b.txt", 0);
    CHECK(t0 >= 0 && t1 >= 0);
    CHECK(note_diff_open_tabs(app, t0, t1));
    CHECK(note_diff_is_active(app));

    /* Ctrl+F toggles inline Diff Find, typing searches, Esc closes */
    b32 redraw = 0;
    OS_Input k_cf = w32_make_key_inp(OS_KEY_F, OS_MOD_CTRL);
    note_diff_handle_keys(app, &k_cf, 1.0, &redraw);
    OS_Input t_q = w32_make_text_inp(STR("delta_target"));
    note_diff_handle_keys(app, &t_q, 1.1, &redraw);

    b32 f_open = 0;
    i32 m_cnt = 0;
    i32 cur_vr = -1;
    CHECK(note_diff_ux_query_state(app, &f_open, &m_cnt, &cur_vr, 0, 0));
    CHECK(f_open == 1 && m_cnt == 1 && cur_vr == 3);

    OS_Input k_esc = w32_make_key_inp(OS_KEY_ESCAPE, 0);
    note_diff_handle_keys(app, &k_esc, 1.2, &redraw);
    CHECK(note_diff_ux_query_state(app, &f_open, 0, 0, 0, 0) && f_open == 0);

    /* Row selection & Ctrl+C copy from active side */
    note_diff_ux_set_selection(app, 0, 1, 1);
    OS_Input k_cc = w32_make_key_inp(OS_KEY_C, OS_MOD_CTRL);
    note_diff_handle_keys(app, &k_cc, 1.3, &redraw);
    CHECK(str_eq(os_clipboard_get(&app->frame), STR("alpha\nbeta_right")));

    /* Alt+Right applies current hunk Left -> Right */
    OS_Input k_ar = w32_make_key_inp(OS_KEY_RIGHT, OS_MOD_ALT);
    note_diff_handle_keys(app, &k_ar, 1.4, &redraw);
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *rb = arena_push_raw(sc.arena, u8, 128);
    i64 rg = doc_read_bytes(&app->tabs[t1].doc, 0, rb, 127);
    rb[rg] = 0;
    CHECK(str_find(str_make(rb, (isize)rg), STR("beta_left")) >= 0);

    /* Alt+Left applies remaining hunk Right -> Left */
    OS_Input k_al = w32_make_key_inp(OS_KEY_LEFT, OS_MOD_ALT);
    note_diff_handle_keys(app, &k_al, 1.5, &redraw);
    i64 lg = doc_read_bytes(&app->tabs[t0].doc, 0, rb, 127);
    rb[lg] = 0;
    CHECK(str_find(str_make(rb, (isize)lg), STR("delta_target")) >= 0);
    scratch_end(sc);

    w15_app_free(app);
}

/* ---- 4. Console-Scoped Find (Ctrl+F / Enter / Shift+Enter / Double Esc) ---- */

static void test_w32_console_find_state(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    note_console_record_run(app, STR("make test"), STR("/proj"),
                            STR("line1 alpha\nline2 beta\nline3 alpha\n"),
                            0, 0, 12, 0, 1, 1.0);
    note_console_set_open(app, 1, 1);
    CHECK(app->focus == FOCUS_CONSOLE);

    b32 redraw = 0;
    OS_Input k_cf = w32_make_key_inp(OS_KEY_F, OS_MOD_CTRL);
    CHECK(note_console_handle_input(app, &k_cf, 1.1, &redraw));

    b32 f_open = 0;
    b32 f_foc = 0;
    i32 m_cnt = 0;
    i64 lo1 = -1;
    i64 hi1 = -1;
    CHECK(note_console_ux_query_find(app, &f_open, &f_foc, &m_cnt, &lo1, &hi1));
    CHECK(f_open == 1 && f_foc == 1);

    OS_Input t_q = w32_make_text_inp(STR("alpha"));
    CHECK(note_console_handle_input(app, &t_q, 1.2, &redraw));
    CHECK(note_console_ux_query_find(app, &f_open, &f_foc, &m_cnt, &lo1, &hi1));
    CHECK(m_cnt == 2 && lo1 >= 0 && hi1 == lo1 + 5);

    /* Enter steps to next match; Shift+Enter steps back */
    OS_Input k_ret = w32_make_key_inp(OS_KEY_RETURN, 0);
    CHECK(note_console_handle_input(app, &k_ret, 1.3, &redraw));
    i64 lo2 = -1;
    CHECK(note_console_ux_query_find(app, 0, 0, 0, &lo2, 0));
    CHECK(lo2 > lo1);

    OS_Input k_sret = w32_make_key_inp(OS_KEY_RETURN, OS_MOD_SHIFT);
    CHECK(note_console_handle_input(app, &k_sret, 1.4, &redraw));
    i64 lo3 = -1;
    CHECK(note_console_ux_query_find(app, 0, 0, 0, &lo3, 0));
    CHECK(lo3 == lo1);

    /* First Esc closes find while keeping FOCUS_CONSOLE; second Esc returns to FOCUS_EDITOR */
    OS_Input k_esc = w32_make_key_inp(OS_KEY_ESCAPE, 0);
    CHECK(note_console_handle_input(app, &k_esc, 1.5, &redraw));
    CHECK(note_console_ux_query_find(app, &f_open, 0, 0, 0, 0) && f_open == 0);
    CHECK(app->focus == FOCUS_CONSOLE);

    CHECK(note_console_handle_input(app, &k_esc, 1.6, &redraw));
    CHECK(app->focus == FOCUS_EDITOR);

    w15_app_free(app);
}

/* ---- 5. SQLite Ctrl+F Filter Focus & Per-Edit Unstage ---- */

static void test_w32_sqlite_filter_unstage(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->view_id = VIEW_SQLITE;
        b32 redraw = 0;
        OS_Input k_cf = w32_make_key_inp(OS_KEY_F, OS_MOD_CTRL);
        CHECK(note_sqlite_handle_input(app, tab, &k_cf, &redraw));
        u8 sub_f = 0;
        i32 pend = 0;
        CHECK(note_sqlite_ext_query_state(app, tab, &sub_f, &pend));
        CHECK(sub_f == 1);

        CHECK(note_sqlite_ext_stage_dummy(app, tab, 0, 0, STR("v1")));
        CHECK(note_sqlite_ext_stage_dummy(app, tab, 1, 0, STR("v2")));
        CHECK(note_sqlite_ext_query_state(app, tab, 0, &pend) && pend == 2);
        CHECK(note_sqlite_ext_test_unstage(app, tab));
        CHECK(note_sqlite_ext_query_state(app, tab, 0, &pend) && pend == 1);
        CHECK(note_sqlite_ext_test_unstage(app, tab));
        CHECK(note_sqlite_ext_query_state(app, tab, 0, &pend) && pend == 0);
    }

    w15_app_free(app);
}

static void run_w32_modes_find_tests(void) {
    test_w32_hex_find_goto_copy();
    test_w32_json_find_path_err();
    test_w32_diff_find_sel_apply();
    test_w32_console_find_state();
    test_w32_sqlite_filter_unstage();
}
