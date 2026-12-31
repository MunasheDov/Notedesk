#pragma once

/*
 * app/test_polish.h — Unit Tests for External Reload, Reopen Closed Tab, Whole-Word Find,
 * Bracket Matching, Word/Char Status Counts, OS Open-With Registration, LZ Codec & Undo v2.
 * Included by app/test_core.c.
 */

#include "base/base_lz.h"

static void test_polish_whole_word_and_brackets(void) {
    mock_vfs_reset();
    NoteDoc d;
    doc_init(&d);
    doc_set_text_mem(&d, STR("int print(uint32_t x) {\n    int y = (x + [1, 2][0]);\n    return int_val + int;\n}\n"));

    /* Whole-word find skips "print", "uint32_t", and "int_val" */
    CHECK(doc_count_matches_ex(&d, STR("int"), 1, 0, 100) == 6);
    CHECK(doc_count_matches_ex(&d, STR("int"), 1, 1, 100) == 3);

    i64 lo = 0;
    i64 hi = 0;
    CHECK(doc_find_next_ex(&d, STR("int"), 3, 1, 1, 0, &lo, &hi));
    CHECK(lo == 28 && hi == 31);
    CHECK(doc_find_next_ex(&d, STR("int"), hi, 1, 1, 0, &lo, &hi));
    CHECK(lo == 74 && hi == 77);

    /* Whole-word replace-all leaves "print", "uint32_t", "int_val" untouched */
    i32 rep_n = doc_replace_all_ex(&d, STR("int"), STR("i32"), 1, 1, 1.0);
    CHECK(rep_n == 3);
    CHECK(doc_equals(&d, "i32 print(uint32_t x) {\n    i32 y = (x + [1, 2][0]);\n    return int_val + i32;\n}\n"));

    /* Bracket matching: (), [], {}, nested, unmatched */
    i64 ba = 0;
    i64 bb = 0;
    CHECK(note_find_matching_bracket(&d, 9, &ba, &bb) && ba == 9 && bb == 20);
    CHECK(note_find_matching_bracket(&d, 21, &ba, &bb) && ba == 9 && bb == 20);
    CHECK(note_find_matching_bracket(&d, 22, &ba, &bb) && ba == 22 && bb == 79);
    CHECK(note_find_matching_bracket(&d, 36, &ba, &bb) && ba == 36 && bb == 50);
    CHECK(note_find_matching_bracket(&d, 41, &ba, &bb) && ba == 41 && bb == 46);
    CHECK(!note_find_matching_bracket(&d, 0, &ba, &bb));

    doc_set_text_mem(&d, STR("(unmatched [text)"));
    CHECK(!note_find_matching_bracket(&d, 11, &ba, &bb));

    doc_free(&d);
}

static void test_polish_reload_reopen_stats_and_assoc(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    const i32 fb_w = 960;
    const i32 fb_h = 540;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(fb_px != 0);
    note_app_init(app);

    /* Open file, modify externally on disk while clean -> auto-reload on focus-in */
    CHECK(os_fs_write_file_atomic("/work/watch.c", (const u8 *)"int a = 1;\nint b = 2;\n", 22));
    i32 ti = note_app_open_path_ex(app, "/work/watch.c", 0, 1);
    CHECK(ti >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->disk_mtime_sec > 0);
    doc_move_cursor(&t->doc, 11, 0);

    g_mock_unix_time += 5;
    CHECK(os_fs_write_file_atomic("/work/watch.c", (const u8 *)"int a = 1;\nint b = 99;\n", 23));
    note_app_check_external_changes(app, 10.0);
    CHECK(doc_equals(&t->doc, "int a = 1;\nint b = 99;\n"));
    CHECK(t->doc.cursor == 11);
    CHECK(str_find_nocase_from(str_from_cstr(app->status_msg), STR("Reloaded"), 0) >= 0);

    /* Dirty tab: external change warns without overwriting; explicit Ctrl+R reloads */
    CHECK(doc_insert_text(&t->doc, STR("// local\n"), 11.0, 0));
    CHECK(t->doc.dirty == 1);
    g_mock_unix_time += 5;
    CHECK(os_fs_write_file_atomic("/work/watch.c", (const u8 *)"int external = 7;\n", 18));
    note_app_check_external_changes(app, 12.0);
    CHECK(t->doc.dirty == 1 && t->disk_changed_warned == 1);
    CHECK(str_find_nocase_from(str_from_cstr(app->status_msg), STR("Ctrl+R"), 0) >= 0);
    CHECK(note_cmd_exec(app, CMD_RELOAD_FILE, 13.0));
    CHECK(doc_equals(&t->doc, "int external = 7;\n"));
    CHECK(t->doc.dirty == 0 && t->disk_changed_warned == 0);

    /* Reopen closed tab (Ctrl+Shift+T) restores path & cursor */
    doc_move_cursor(&t->doc, 14, 0);
    i32 s_tab = note_app_new_scratch_tab(app, 0);
    CHECK(s_tab >= 0);
    note_app_close_tab(app, app->active_tab, 1);
    CHECK(app->closed_tab_count == 1);
    CHECK(note_cmd_match_key(OS_KEY_T, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_REOPEN_CLOSED_TAB);
    CHECK(note_cmd_exec(app, CMD_REOPEN_CLOSED_TAB, 14.0));
    t = note_app_active_tab(app);
    CHECK(t != 0 && cstr_eq(t->path, "/work/watch.c") && t->doc.cursor == 14);

    /* Selection word/char count renders cleanly without crashes */
    t->doc.sel_anchor = 0;
    t->doc.cursor = 12;
    t->doc.has_sel = 1;
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 15.0);

    /* OS Open-With registration command */
    CHECK(g_mock_open_with_registered == 0);
    CHECK(note_cmd_exec(app, CMD_REGISTER_OPEN_WITH, 16.0));
    CHECK(g_mock_open_with_registered == 1);
    CHECK(note_app_register_open_with(app, 1));
    CHECK(g_mock_open_with_registered == 0);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void test_polish_md_image_sel_no_flicker(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    const i32 fb_w = 960;
    const i32 fb_h = 640;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(fb_px != 0);
    note_app_init(app);

    /* Real PNG image in mock VFS between two paragraphs */
    static const u8 kTinyPng[] = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,
        0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
        0x08, 0x02, 0x00, 0x00, 0x00, 0x90, 0x77, 0x53,
        0xDE, 0x00, 0x00, 0x00, 0x0C, 0x49, 0x44, 0x41,
        0x54, 0x08, 0xD7, 0x63, 0xF8, 0xCF, 0xC0, 0x00,
        0x00, 0x03, 0x01, 0x01, 0x00, 0x18, 0xDD, 0x8D,
        0xB0, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E,
        0x44, 0xAE, 0x42, 0x60, 0x82
    };
    CHECK(os_fs_write_file_atomic("/work/shot.png", kTinyPng, (isize)sizeof(kTinyPng)));
    Str md_txt = STR("Before paragraph\n![Shot](shot.png)\nAfter paragraph\n");
    CHECK(os_fs_write_file_atomic("/work/img_sel.md", md_txt.data, md_txt.len));
    CHECK(note_app_open_path_ex(app, "/work/img_sel.md", 0, 1) >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->lang == SYN_LANG_MARKDOWN);
    t->md_wysiwyg = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    app->focus = FOCUS_EDITOR;

    /* Initial frame to populate anchors */
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 30.0);
    i32 cx = app->anchors.editor_rect.x + 80;
    i32 top_y = app->anchors.editor_rect.y + 12;
    i32 bot_y = app->anchors.editor_rect.y + 120;

    /* Mouse down below image, then drag upward across image and hold stationary across 5 frames */
    SwCanvas c = {0};
    canvas_init(&c, fb_px, fb_w, fb_h);
    OS_Input inp = {0};
    inp.win_w = fb_w;
    inp.win_h = fb_h;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;
    inp.mouse_x = cx;
    inp.mouse_y = bot_y;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &inp, &c, 30.1);

    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_y = top_y;
    (void)note_app_update_and_render(app, &inp, &c, 30.2);

    i64 stable_cur = t->doc.cursor;
    i64 stable_anc = t->doc.sel_anchor;
    CHECK(t->doc.has_sel == 1);
    for (i32 f = 0; f < 5; ++f) {
        (void)note_app_update_and_render(app, &inp, &c, 30.3 + (f64)f * 0.016);
        CHECK(t->doc.cursor == stable_cur && t->doc.sel_anchor == stable_anc);
    }

    /* Release mouse: selection across image stays completely stable */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_released[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &inp, &c, 30.5);
    CHECK(t->doc.has_sel == 1 && t->doc.cursor == stable_cur && t->doc.sel_anchor == stable_anc);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void test_polish_ime_and_frame_theme(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    const i32 fb_w = 960;
    const i32 fb_h = 540;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(fb_px != 0);
    note_app_init(app);
    note_app_set_theme(app, THEME_DARK);

    CHECK(os_fs_write_file_atomic("/work/ime.txt", (const u8 *)"Hello world\n", 12));
    CHECK(note_app_open_path_ex(app, "/work/ime.txt", 0, 1) >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);
    doc_move_cursor(&t->doc, 5, 0);
    app->focus = FOCUS_EDITOR;

    SwCanvas c = {0};
    canvas_init(&c, fb_px, fb_w, fb_h);
    OS_Input inp = {0};
    inp.win_w = fb_w;
    inp.win_h = fb_h;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;
    inp.mouse_x = -1;
    inp.mouse_y = -1;

    /* 1. Focused editor reports IME spot inside editor_rect (even when caret blink is off) */
    app->caret_blink_epoch = 40.0;
    (void)note_app_update_and_render(app, &inp, &c, 40.0);
    Rect er = app->anchors.editor_rect;
    CHECK(g_mock_ime_h > 0);
    CHECK(g_mock_ime_x >= er.x && g_mock_ime_x < er.x + er.w);
    CHECK(g_mock_ime_y >= er.y && g_mock_ime_y < er.y + er.h);
    CHECK(g_mock_frame_dark == 1);

    /* Caret blink phase OFF: IME spot MUST remain reported (no flicker!) */
    g_mock_ime_h = 0;
    (void)note_app_update_and_render(app, &inp, &c, 40.0 + app->tw.caret_blink_sec * 1.5);
    CHECK(app->caret_visible == 0);
    CHECK(g_mock_ime_h > 0);
    CHECK(g_mock_ime_x >= er.x && g_mock_ime_y >= er.y);

    /* 2. Active IME preedit widens IME spot & blocks Backspace/Return from editing doc */
    Str pre = STR("にほんご");
    mem_copy(inp.ime_preedit, pre.data, (usize)pre.len);
    inp.ime_len = pre.len;
    inp.ime_cursor = pre.len;
    inp.ime_target_start = 0;
    inp.ime_target_end = 6;
    inp.ime_active = 1;
    inp.ime_changed = 1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_BACKSPACE, 0 };
    inp.keys[1] = (OS_KeyEvent){ OS_KEY_RETURN, 0 };
    inp.key_count = 2;
    (void)note_app_update_and_render(app, &inp, &c, 42.0);
    CHECK(g_mock_ime_w > 4);
    CHECK(g_mock_ime_h > 0);
    CHECK(doc_equals(&t->doc, "Hello world\n"));

    /* Clicking inside editor while composing triggers os_window_ime_commit */
    i32 commits_before = g_mock_ime_commits;
    inp.key_count = 0;
    inp.mouse_x = er.x + 80;
    inp.mouse_y = er.y + 12;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &inp, &c, 42.1);
    CHECK(g_mock_ime_commits > commits_before);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = -1;
    inp.mouse_y = -1;

    /* 3. Committed result inserts UTF-8 cleanly into document */
    doc_move_cursor(&t->doc, 5, 0);
    Str committed = STR("日本語");
    mem_copy(inp.text_utf8, committed.data, (usize)committed.len);
    inp.text_len = committed.len;
    inp.ime_active = 0;
    inp.ime_len = 0;
    inp.ime_changed = 1;
    (void)note_app_update_and_render(app, &inp, &c, 42.2);
    CHECK(doc_equals(&t->doc, "Hello日本語 world\n"));
    inp.text_len = 0;
    inp.ime_changed = 0;

    /* 4. Open Find bar -> IME spot moves into Find bar above editor_rect */
    note_app_open_find(app, 0);
    textbox_set(&app->find_box, STR("abc"));
    (void)note_app_update_and_render(app, &inp, &c, 42.3);
    CHECK(app->focus == FOCUS_FIND);
    CHECK(g_mock_ime_h > 0);
    CHECK(g_mock_ime_y < app->anchors.editor_rect.y);

    /* Active IME inside Find bar ignores Backspace and tracks preedit width */
    mem_copy(inp.ime_preedit, pre.data, (usize)pre.len);
    inp.ime_len = pre.len;
    inp.ime_cursor = pre.len;
    inp.ime_target_start = 0;
    inp.ime_target_end = 6;
    inp.ime_active = 1;
    inp.ime_changed = 1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_BACKSPACE, 0 };
    inp.key_count = 1;
    (void)note_app_update_and_render(app, &inp, &c, 42.4);
    CHECK(g_mock_ime_w > 4);
    CHECK(str_eq(textbox_str(&app->find_box), STR("abc")));
    inp.ime_active = 0;
    inp.ime_len = 0;
    inp.ime_changed = 0;
    inp.key_count = 0;

    /* Unfocused window clears IME spot */
    inp.focused = 0;
    (void)note_app_update_and_render(app, &inp, &c, 42.5);
    CHECK(g_mock_ime_w == 0 && g_mock_ime_h == 0);
    inp.focused = 1;

    /* 5. Theme switch dark -> light updates OS window frame theme */
    u32 dark_border = g_mock_frame_border_rgb;
    note_app_set_theme(app, THEME_LIGHT);
    (void)note_app_update_and_render(app, &inp, &c, 42.6);
    CHECK(g_mock_frame_dark == 0);
    CHECK(g_mock_frame_border_rgb != dark_border);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void test_polish_scroll_margins_and_menus(void) {
    mock_vfs_reset();
    g_mock_os_scroll_mult = 2.0f;
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    const i32 fb_w = 1920;
    const i32 fb_h = 800;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(fb_px != 0);
    note_app_init(app);

    /* 1. OS scroll multiplier respected by default, overridden when custom, resettable */
    CHECK(app->scroll_override == 0);
    CHECK(f32_abs(note_effective_scroll_speed(app) - 2.0f) < 0.01f);
    app->scroll_override = 1;
    app->scroll_speed = 1.5f;
    CHECK(f32_abs(note_effective_scroll_speed(app) - 1.5f) < 0.01f);
    app->scroll_override = 0;
    CHECK(f32_abs(note_effective_scroll_speed(app) - 2.0f) < 0.01f);

    /* 2. Classic menu bar default ON, Alt+F/E/V/T & F10 & keyboard nav & skinny auto-fold */
    CHECK(app->classic_menus == 1);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);
    char bigline[600];
    for (i32 i = 0; i < 240; ++i) bigline[i] = (char)('a' + (i % 26));
    bigline[240] = '\n';
    bigline[241] = '\n';
    for (i32 i = 0; i < 240; ++i) bigline[242 + i] = (char)('A' + (i % 26));
    bigline[482] = '\n';
    doc_set_text_mem(&t->doc, str_make(bigline, 483));

    SwCanvas c = {0};
    canvas_init(&c, fb_px, fb_w, fb_h);
    OS_Input inp = {0};
    inp.win_w = fb_w;
    inp.win_h = fb_h;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;

    /* Alt+F opens File, Right cycles to Edit -> View, W toggles word_wrap */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_F, OS_MOD_ALT };
    inp.key_count = 1;
    (void)note_app_update_and_render(app, &inp, &c, 50.0);
    CHECK(app->popover == POP_MENU_FILE);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RIGHT, 0 };
    (void)note_app_update_and_render(app, &inp, &c, 50.1);
    CHECK(app->popover == POP_MENU_EDIT);
    (void)note_app_update_and_render(app, &inp, &c, 50.2);
    CHECK(app->popover == POP_MENU_VIEW);
    b32 wrap_before = app->word_wrap;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_W, 0 };
    (void)note_app_update_and_render(app, &inp, &c, 50.3);
    CHECK(app->word_wrap == !wrap_before);
    CHECK(app->popover == POP_NONE);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_F10, 0 };
    (void)note_app_update_and_render(app, &inp, &c, 50.4);
    CHECK(app->popover == POP_MENU_FILE);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0 };
    (void)note_app_update_and_render(app, &inp, &c, 50.5);
    CHECK(app->popover == POP_NONE);
    inp.key_count = 0;

    /* Expanded toolbar auto-folds when skinny */
    app->classic_menus = 0;
    (void)note_app_update_and_render(app, &inp, &c, 50.6);
    CHECK(app->toolbar_auto_folded == 0);
    SwCanvas c_thin = {0};
    canvas_init(&c_thin, fb_px, 520, 600);
    inp.win_w = 520;
    inp.win_h = 600;
    (void)note_app_update_and_render(app, &inp, &c_thin, 50.7);
    CHECK(app->toolbar_auto_folded == 1);
    inp.win_w = fb_w;
    inp.win_h = fb_h;
    app->classic_menus = 1;

    /* 3. Word-wrap OFF + wide margins: horizontal scroll works without collapsing margins */
    app->word_wrap = 0;
    app->wide_margin = NOTE_MARGIN_COMPACT;
    app->focus = FOCUS_EDITOR;
    t->scroll_x = 0;
    doc_move_cursor(&t->doc, 0, 0);
    (void)note_app_update_and_render(app, &inp, &c, 51.0);
    i32 caret_x0 = g_mock_ime_x;
    CHECK(caret_x0 > 200);
    inp.mouse_x = fb_w / 2;
    inp.mouse_y = app->anchors.editor_rect.y + 40;
    inp.scroll_x = 4.0f;
    (void)note_app_update_and_render(app, &inp, &c, 51.1);
    inp.scroll_x = 0.0f;
    CHECK(t->scroll_x > 0);
    i32 sx_after_first = t->scroll_x;
    doc_move_cursor(&t->doc, 40, 0);
    (void)note_app_update_and_render(app, &inp, &c, 51.15);
    CHECK(g_mock_ime_x > 200);

    /* 4. Mouse drag selection across empty line preserves horizontal scroll_x */
    t->scroll_x = sx_after_first;
    i32 saved_sx = t->scroll_x;
    inp.mouse_x = fb_w / 2;
    inp.mouse_y = app->anchors.editor_rect.y + 12;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &inp, &c, 51.2);
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_y = app->anchors.editor_rect.y + 38;
    (void)note_app_update_and_render(app, &inp, &c, 51.3);
    CHECK(t->scroll_x == saved_sx);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_released[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &inp, &c, 51.4);
    inp.btn_released[OS_MBTN_LEFT] = 0;

    /* 5. Keyboard Shift+Down across empty line preserves horizontal scroll_x */
    doc_move_cursor(&t->doc, 100, 0);
    t->preferred_x_px = IDX_NONE;
    t->scroll_x = 400;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_DOWN, OS_MOD_SHIFT };
    inp.key_count = 1;
    (void)note_app_update_and_render(app, &inp, &c, 51.5);
    CHECK(t->scroll_x == 400);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
}

static void test_polish_lz_and_undo_v2(void) {
    ArenaTemp scratch = scratch_begin(0, 0);

    /* 1. LZ codec: empty & tiny inputs (including literal-only scratch==0 fallback) */
    CHECK(lz_compress_bound(0) == 0);
    u8 tiny_c[512];
    u8 tiny_d[512];
    CHECK(lz_compress((const u8 *)"", 0, tiny_c, 512, scratch.arena) == 0);
    CHECK(lz_decompress(tiny_c, 0, tiny_d, 512) == 0);
    static const char *const kTinySamples[] = { "A", "xyz", "0123456789abcde", "0123456789abcdef" };
    for (isize i = 0; i < countof(kTinySamples); ++i) {
        isize n = cstr_len(kTinySamples[i]);
        isize cl = lz_compress((const u8 *)kTinySamples[i], n, tiny_c, 512, scratch.arena);
        CHECK(cl > 0 && cl <= lz_compress_bound(n));
        CHECK(lz_decompress(tiny_c, cl, tiny_d, 512) == n);
        CHECK(mem_eq(tiny_d, kTinySamples[i], (usize)n));
        isize cl0 = lz_compress((const u8 *)kTinySamples[i], n, tiny_c, 512, 0);
        CHECK(cl0 > 0 && lz_decompress(tiny_c, cl0, tiny_d, 512) == n);
        CHECK(mem_eq(tiny_d, kTinySamples[i], (usize)n));
    }

    /* 2. LZ codec: highly repetitive text + overlapping RLE match (>3x compression) */
    const isize rep_len = 16384;
    u8 *rep_src = (u8 *)os_mem_alloc((usize)rep_len);
    u8 *rep_cmp = (u8 *)os_mem_alloc((usize)lz_compress_bound(rep_len));
    u8 *rep_out = (u8 *)os_mem_alloc((usize)rep_len);
    CHECK(rep_src && rep_cmp && rep_out);
    const char *pat = "static void note_undo_entry_sample(i32 line, i64 offset) { return; }\n";
    isize pat_len = cstr_len(pat);
    for (isize i = 0; i < rep_len - 512; ++i) rep_src[i] = (u8)pat[i % pat_len];
    for (isize i = rep_len - 512; i < rep_len; ++i) rep_src[i] = 'Z';
    isize rep_clen = lz_compress(rep_src, rep_len, rep_cmp, lz_compress_bound(rep_len), scratch.arena);
    CHECK(rep_clen > 0 && rep_clen * 3 < rep_len);
    CHECK(lz_decompress(rep_cmp, rep_clen, rep_out, rep_len) == rep_len);
    CHECK(mem_eq(rep_out, rep_src, (usize)rep_len));
    CHECK(lz_decompress(rep_cmp, rep_clen, rep_out, rep_len - 1) == IDX_NONE);

    /* 3. LZ codec: incompressible pseudo-random bytes */
    const isize rnd_len = 4096;
    u8 *rnd_src = (u8 *)os_mem_alloc((usize)rnd_len);
    u8 *rnd_cmp = (u8 *)os_mem_alloc((usize)lz_compress_bound(rnd_len));
    u8 *rnd_out = (u8 *)os_mem_alloc((usize)rnd_len);
    CHECK(rnd_src && rnd_cmp && rnd_out);
    for (isize i = 0; i < rnd_len; ++i) rnd_src[i] = (u8)(hash64_u64((u64)i + 12345u) & 0xFFu);
    isize rnd_clen = lz_compress(rnd_src, rnd_len, rnd_cmp, lz_compress_bound(rnd_len), scratch.arena);
    CHECK(rnd_clen > 0 && lz_decompress(rnd_cmp, rnd_clen, rnd_out, rnd_len) == rnd_len);
    CHECK(mem_eq(rnd_out, rnd_src, (usize)rnd_len));
    CHECK(lz_compress(rnd_src, rnd_len, rnd_cmp, rnd_len - 1, scratch.arena) == 0);

    /* 4. LZ codec: corrupt, truncated & invalid-offset inputs return -1 cleanly */
    static const u8 bad1[] = { 0xF0 };
    static const u8 bad2[] = { 0xF0, 0xFF };
    static const u8 bad3[] = { 0x50, 'a', 'b' };
    static const u8 bad4[] = { 0x11, 'a' };
    static const u8 bad5[] = { 0x10, 'a', 0x00, 0x00 };
    static const u8 bad6[] = { 0x10, 'a', 0x05, 0x00 };
    static const u8 bad7[] = { 0x10, 'a', 0x01 };
    static const u8 bad8[] = { 0x1F, 'a', 0x01, 0x00 };
    CHECK(lz_decompress(bad1, (isize)sizeof(bad1), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad2, (isize)sizeof(bad2), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad3, (isize)sizeof(bad3), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad4, (isize)sizeof(bad4), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad5, (isize)sizeof(bad5), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad6, (isize)sizeof(bad6), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad7, (isize)sizeof(bad7), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad8, (isize)sizeof(bad8), tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(0, 4, tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad1, -1, tiny_d, 512) == IDX_NONE);
    CHECK(lz_decompress(bad1, 1, tiny_d, -1) == IDX_NONE);
    os_mem_free(rep_src);
    os_mem_free(rep_cmp);
    os_mem_free(rep_out);
    os_mem_free(rnd_src);
    os_mem_free(rnd_cmp);
    os_mem_free(rnd_out);
    scratch_end(scratch);

    /* 5. Undo v2 disk persistence: 2,100+ mixed edits (typing, backspace, delete, grouped, sel) */
    mock_vfs_reset();
    NoteDoc d;
    doc_init(&d);
    doc_set_text_mem(&d, STR("base\n"));
    char err[ERR_CAP];
    f64 t = 100.0;
    for (i32 i = 0; i < 700; ++i) {
        doc_move_cursor(&d, d.total_bytes, 0);
        CHECK(doc_insert_text(&d, STR("line_item "), t, 0));
        t += 1.0;
        CHECK(doc_backspace(&d, 0, 0, t));
        t += 1.0;
        note_undo_begin_group(&d);
        CHECK(doc_insert_text(&d, STR("!\n"), t, 0));
        doc_move_cursor(&d, d.total_bytes - 2, 0);
        CHECK(doc_delete(&d, 0, t));
        note_undo_end_group(&d);
        t += 1.0;
    }
    CHECK(note_doc_undo_depth(&d) == 2100);
    CHECK(doc_save_file(&d, "/work/undo_v2.txt", err, ERR_CAP));

    u8 *final_bytes = (u8 *)os_mem_alloc((usize)d.total_bytes);
    CHECK(final_bytes != 0);
    i64 final_len = d.total_bytes;
    CHECK(doc_read_bytes(&d, 0, final_bytes, final_len) == final_len);

    char cache_path[PATH_CAP];
    note_undo_make_cache_path("/mock/cache", "/work/undo_v2.txt", 0, cache_path, PATH_CAP);
    CHECK(note_undo_save_disk(&d, cache_path));

    u8 *disk_buf = 0;
    isize disk_len = 0;
    CHECK(os_fs_read_file(cache_path, UNDO_CACHE_MAX_BYTES, &disk_buf, &disk_len));
    CHECK(disk_buf != 0 && disk_len >= 64);
    /* Raw v1 for 2800 entries would be > 246 KB; v2 varint + LZ must be dramatically smaller */
    CHECK(disk_len < 30000);

    /* Load into fresh doc, undo all the way to "base\n", redo all the way back */
    NoteDoc d2;
    doc_init(&d2);
    CHECK(doc_open_file(&d2, "/work/undo_v2.txt", err, ERR_CAP));
    CHECK(note_undo_load_disk(&d2, cache_path));
    CHECK(note_doc_undo_depth(&d2) == 2100);
    i32 undo_steps = 0;
    while (note_doc_can_undo(&d2)) {
        CHECK(note_doc_undo(&d2));
        undo_steps++;
    }
    CHECK(undo_steps == 2100);
    CHECK(doc_equals(&d2, "base\n"));
    i32 redo_steps = 0;
    while (note_doc_can_redo(&d2)) {
        CHECK(note_doc_redo(&d2));
        redo_steps++;
    }
    CHECK(redo_steps == 2100);
    CHECK(d2.total_bytes == final_len);
    u8 *redo_bytes = (u8 *)os_mem_alloc((usize)final_len);
    CHECK(redo_bytes != 0);
    CHECK(doc_read_bytes(&d2, 0, redo_bytes, final_len) == final_len);
    CHECK(mem_eq(redo_bytes, final_bytes, (usize)final_len));
    os_mem_free(redo_bytes);
    os_mem_free(final_bytes);
    doc_free(&d2);

    /* 6. Flip 1 byte in saved .ndundo -> checksum mismatch cleanly rejects load */
    disk_buf[disk_len - 1] ^= 0x01u;
    CHECK(os_fs_write_file_atomic(cache_path, disk_buf, disk_len));
    os_mem_free(disk_buf);
    NoteDoc d3;
    doc_init(&d3);
    CHECK(doc_open_file(&d3, "/work/undo_v2.txt", err, ERR_CAP));
    CHECK(!note_undo_load_disk(&d3, cache_path));
    CHECK(!note_doc_can_undo(&d3));
    doc_free(&d3);
    doc_free(&d);

    /* 7. Large history > 20,000 entries (previously dropped at 16,384) -> zero entries lost */
    NoteDoc dbig;
    doc_init(&dbig);
    const i32 big_n = 20500;
    for (i32 i = 0; i < big_n; ++i) {
        u8 ch = (u8)('a' + (i % 26));
        i64 off = dbig.total_bytes;
        CHECK(doc_raw_insert(&dbig, off, &ch, 1));
        note_undo_record(&dbig, UNDO_OP_OTHER, off, 0, 0, &ch, 1,
                         off, off, 0, off + 1, off + 1, 0, (f64)i * 0.1, 0.0);
    }
    CHECK(note_doc_undo_depth(&dbig) == big_n);
    CHECK(doc_save_file(&dbig, "/work/big_undo.txt", err, ERR_CAP));
    note_undo_make_cache_path("/mock/cache", "/work/big_undo.txt", 0, cache_path, PATH_CAP);
    CHECK(note_undo_save_disk(&dbig, cache_path));

    NoteDoc dbig2;
    doc_init(&dbig2);
    CHECK(doc_open_file(&dbig2, "/work/big_undo.txt", err, ERR_CAP));
    CHECK(note_undo_load_disk(&dbig2, cache_path));
    CHECK(note_doc_undo_depth(&dbig2) == big_n);
    for (i32 i = 0; i < big_n; ++i) CHECK(note_doc_undo(&dbig2));
    CHECK(dbig2.total_bytes == 0);
    for (i32 i = 0; i < big_n; ++i) CHECK(note_doc_redo(&dbig2));
    CHECK(dbig2.total_bytes == big_n);
    doc_free(&dbig2);
    doc_free(&dbig);
    mock_vfs_reset();
}

static void run_polish_tests(void) {
    test_polish_whole_word_and_brackets();
    test_polish_reload_reopen_stats_and_assoc();
    test_polish_md_image_sel_no_flicker();
    test_polish_ime_and_frame_theme();
    test_polish_scroll_margins_and_menus();
    test_polish_lz_and_undo_v2();
}
