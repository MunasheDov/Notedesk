#pragma once

/*
 * app/test_polish.h — Unit Tests for External Reload, Reopen Closed Tab, Whole-Word Find,
 * Bracket Matching, Word/Char Status Counts, OS Open-With Registration, LZ Codec & Undo v2.
 * Included by app/test_core.c.
 */

#include "base/base_lz.h"
#include "base/base_inflate.h"
#include "base/base_patch.h"
#include "base/base_regex.h"
#include "app/note_menu.h"
#include "app/note_updater_guard.h"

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
    CHECK(app->popover == POP_CONFIRM_CLOSE);
    note_app_close_popover(app, 0);
    CHECK(note_app_reload_active_tab(app));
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

    note_app_shutdown(app);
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
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    NoteDoc *d2 = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(d != 0 && d2 != 0);
    doc_init(d);
    doc_set_text_mem(d, STR("base\n"));
    char err[ERR_CAP];
    f64 t = 100.0;
    for (i32 i = 0; i < 700; ++i) {
        doc_move_cursor(d, d->total_bytes, 0);
        CHECK(doc_insert_text(d, STR("line_item "), t, 0));
        t += 1.0;
        CHECK(doc_backspace(d, 0, 0, t));
        t += 1.0;
        note_undo_begin_group(d);
        CHECK(doc_insert_text(d, STR("!\n"), t, 0));
        doc_move_cursor(d, d->total_bytes - 2, 0);
        CHECK(doc_delete(d, 0, t));
        note_undo_end_group(d);
        t += 1.0;
    }
    CHECK(note_doc_undo_depth(d) == 2100);
    CHECK(doc_save_file(d, "/work/undo_v2.txt", err, ERR_CAP));

    u8 *final_bytes = (u8 *)os_mem_alloc((usize)d->total_bytes);
    CHECK(final_bytes != 0);
    i64 final_len = d->total_bytes;
    CHECK(doc_read_bytes(d, 0, final_bytes, final_len) == final_len);

    char cache_path[PATH_CAP];
    note_undo_make_cache_path("/mock/cache", "/work/undo_v2.txt", 0, cache_path, PATH_CAP);
    CHECK(note_undo_save_disk(d, cache_path));

    u8 *disk_buf = 0;
    isize disk_len = 0;
    CHECK(os_fs_read_file(cache_path, UNDO_CACHE_MAX_BYTES, &disk_buf, &disk_len));
    CHECK(disk_buf != 0 && disk_len >= 64);
    /* Raw v1 for 2800 entries would be > 246 KB; v2 varint + LZ must be dramatically smaller */
    CHECK(disk_len < 30000);

    /* Load into fresh doc, undo all the way to "base\n", redo all the way back */
    doc_init(d2);
    CHECK(doc_open_file(d2, "/work/undo_v2.txt", err, ERR_CAP));
    CHECK(note_undo_load_disk(d2, cache_path));
    CHECK(note_doc_undo_depth(d2) == 2100);
    i32 undo_steps = 0;
    while (note_doc_can_undo(d2)) {
        CHECK(note_doc_undo(d2));
        undo_steps++;
    }
    CHECK(undo_steps == 2100);
    CHECK(doc_equals(d2, "base\n"));
    i32 redo_steps = 0;
    while (note_doc_can_redo(d2)) {
        CHECK(note_doc_redo(d2));
        redo_steps++;
    }
    CHECK(redo_steps == 2100);
    CHECK(d2->total_bytes == final_len);
    u8 *redo_bytes = (u8 *)os_mem_alloc((usize)final_len);
    CHECK(redo_bytes != 0);
    CHECK(doc_read_bytes(d2, 0, redo_bytes, final_len) == final_len);
    CHECK(mem_eq(redo_bytes, final_bytes, (usize)final_len));
    os_mem_free(redo_bytes);
    os_mem_free(final_bytes);
    doc_free(d2);

    /* 6. Flip 1 byte in saved .ndundo -> checksum mismatch cleanly rejects load */
    disk_buf[disk_len - 1] ^= 0x01u;
    CHECK(os_fs_write_file_atomic(cache_path, disk_buf, disk_len));
    os_mem_free(disk_buf);
    doc_init(d2);
    CHECK(doc_open_file(d2, "/work/undo_v2.txt", err, ERR_CAP));
    CHECK(!note_undo_load_disk(d2, cache_path));
    CHECK(!note_doc_can_undo(d2));
    doc_free(d2);
    doc_free(d);

    /* 7. Large history > 20,000 entries (previously dropped at 16,384) -> zero entries lost */
    doc_init(d);
    const i32 big_n = 20500;
    b32 all_ok = 1;
    for (i32 i = 0; i < big_n; ++i) {
        u8 ch = (u8)('a' + (i % 26));
        i64 off = d->total_bytes;
        if (!doc_raw_insert(d, off, &ch, 1)) {
            all_ok = 0;
            break;
        }
        note_undo_record(d, UNDO_OP_OTHER, off, 0, 0, &ch, 1,
                         off, off, 0, off + 1, off + 1, 0, (f64)i * 0.1, 0.0);
    }
    CHECK(all_ok);
    CHECK(note_doc_undo_depth(d) == big_n);
    CHECK(doc_save_file(d, "/work/big_undo.txt", err, ERR_CAP));
    note_undo_make_cache_path("/mock/cache", "/work/big_undo.txt", 0, cache_path, PATH_CAP);
    CHECK(note_undo_save_disk(d, cache_path));

    doc_init(d2);
    CHECK(doc_open_file(d2, "/work/big_undo.txt", err, ERR_CAP));
    CHECK(note_undo_load_disk(d2, cache_path));
    CHECK(note_doc_undo_depth(d2) == big_n);
    all_ok = 1;
    for (i32 i = 0; i < big_n && all_ok; ++i) {
        if (!note_doc_undo(d2)) all_ok = 0;
    }
    CHECK(all_ok && d2->total_bytes == 0);
    all_ok = 1;
    for (i32 i = 0; i < big_n && all_ok; ++i) {
        if (!note_doc_redo(d2)) all_ok = 0;
    }
    CHECK(all_ok && d2->total_bytes == big_n);
    doc_free(d2);
    doc_free(d);
    os_mem_free(d2);
    os_mem_free(d);
    mock_vfs_reset();
}

static void test_polish_deflate_delta_ed25519_and_help_menu(void) {
    Arena scratch = arena_create(MB(2));

    /* 1. Zlib inflate (stored + fixed-Huffman vectors + corrupt Adler32 rejection) */
    static const u8 kZlibHello[] = {
        0x78u, 0x9Cu, 0xF3u, 0x48u, 0xCDu, 0xC9u, 0xC9u, 0xD7u, 0x51u, 0x08u,
        0xCFu, 0x2Fu, 0xCAu, 0x49u, 0x51u, 0x04u, 0x00u, 0x1Fu, 0x9Eu, 0x04u, 0x6Au
    };
    u8 zout[64] = {0};
    isize zlen = zlib_decompress(kZlibHello, (isize)sizeof(kZlibHello), zout, (isize)sizeof(zout), &scratch);
    CHECK(zlen == 13);
    CHECK(mem_eq(zout, "Hello, World!", 13));
    u8 zbad[sizeof(kZlibHello)];
    mem_copy(zbad, kZlibHello, sizeof(zbad));
    zbad[sizeof(zbad) - 1] ^= 0x01u;
    CHECK(zlib_decompress(zbad, (isize)sizeof(zbad), zout, (isize)sizeof(zout), &scratch) < 0);

    /* 2. Ed25519 RFC 8032 test vector #1 (empty message) & #2 (0x72) + tampered sig rejection */
    static const u8 kPub1[32] = {
        0xd7u, 0x5au, 0x98u, 0x01u, 0x82u, 0xb1u, 0x0au, 0xb7u, 0xd5u, 0x4bu, 0xfeu, 0xd3u, 0xc9u, 0x64u, 0x07u, 0x3au,
        0x0eu, 0xe1u, 0x72u, 0xf3u, 0xdau, 0xa6u, 0x23u, 0x25u, 0xafu, 0x02u, 0x1au, 0x68u, 0xf7u, 0x07u, 0x51u, 0x1au
    };
    static const u8 kSig1[64] = {
        0xe5u, 0x56u, 0x43u, 0x00u, 0xc3u, 0x60u, 0xacu, 0x72u, 0x90u, 0x86u, 0xe2u, 0xccu, 0x80u, 0x6eu, 0x82u, 0x8au,
        0x84u, 0x87u, 0x7fu, 0x1eu, 0xb8u, 0xe5u, 0xd9u, 0x74u, 0xd8u, 0x73u, 0xe0u, 0x65u, 0x22u, 0x49u, 0x01u, 0x55u,
        0x5fu, 0xb8u, 0x82u, 0x15u, 0x90u, 0xa3u, 0x3bu, 0xacu, 0xc6u, 0x1eu, 0x39u, 0x70u, 0x1cu, 0xf9u, 0xb4u, 0x6bu,
        0xd2u, 0x5bu, 0xf5u, 0xf0u, 0x59u, 0x5bu, 0xbeu, 0x24u, 0x65u, 0x51u, 0x41u, 0x43u, 0x8eu, 0x7au, 0x10u, 0x0bu
    };
    CHECK(ed25519_verify(kSig1, kPub1, (const u8 *)"", 0));
    u8 bad_sig1[64];
    mem_copy(bad_sig1, kSig1, 64);
    bad_sig1[0] ^= 0x01u;
    CHECK(!ed25519_verify(bad_sig1, kPub1, (const u8 *)"", 0));

    static const u8 kPub2[32] = {
        0x3du, 0x40u, 0x17u, 0xc3u, 0xe8u, 0x43u, 0x89u, 0x5au, 0x92u, 0xb7u, 0x0au, 0xa7u, 0x4du, 0x1bu, 0x7eu, 0xbcu,
        0x9cu, 0x98u, 0x2cu, 0xcfu, 0x2eu, 0xc4u, 0x96u, 0x8cu, 0xc0u, 0xcdu, 0x55u, 0xf1u, 0x2au, 0xf4u, 0x66u, 0x0cu
    };
    static const u8 kSig2[64] = {
        0x92u, 0xa0u, 0x09u, 0xa9u, 0xf0u, 0xd4u, 0xcau, 0xb8u, 0x72u, 0x0eu, 0x82u, 0x0bu, 0x5fu, 0x64u, 0x25u, 0x40u,
        0xa2u, 0xb2u, 0x7bu, 0x54u, 0x16u, 0x50u, 0x3fu, 0x8fu, 0xb3u, 0x76u, 0x22u, 0x23u, 0xebu, 0xdbu, 0x69u, 0xdau,
        0x08u, 0x5au, 0xc1u, 0xe4u, 0x3eu, 0x15u, 0x99u, 0x6eu, 0x45u, 0x8fu, 0x36u, 0x13u, 0xd0u, 0xf1u, 0x1du, 0x8cu,
        0x38u, 0x7bu, 0x2eu, 0xaeu, 0xb4u, 0x30u, 0x2au, 0xeeu, 0xb0u, 0x0du, 0x29u, 0x16u, 0x12u, 0xbbu, 0x0cu, 0x00u
    };
    static const u8 kMsg2[1] = { 0x72u };
    CHECK(ed25519_verify(kSig2, kPub2, kMsg2, 1));
    static const u8 kMsg2Bad[1] = { 0x73u };
    CHECK(!ed25519_verify(kSig2, kPub2, kMsg2Bad, 1));

    /* 3. Manifest policy (seq rollback + expiry freeze) & NDPT delta apply */
    UpdateManifest m = {0};
    m.seq = 10;
    m.expires_unix = 2000;
    char perr[ERR_CAP] = {0};
    CHECK(upd_manifest_check_policy(&m, 10, 1500, perr, ERR_CAP));
    CHECK(!upd_manifest_check_policy(&m, 11, 1500, perr, ERR_CAP));
    CHECK(!upd_manifest_check_policy(&m, 10, 2001, perr, ERR_CAP));

    /* Construct a valid NDPT v1 delta: "Hello old world!" -> "Hello NEW world!!" */
    const u8 old_b[] = "Hello old world!";
    const u8 new_b[] = "Hello NEW world!!";
    u8 ops[64];
    isize op_n = 0;
    /* COPY delta=0 (zz=0), len=6 -> src_pos becomes 6 */
    ops[op_n++] = (u8)NDPATCH_OP_COPY;
    ops[op_n++] = 0u;
    ops[op_n++] = 6u;
    /* LIT 3 "NEW" */
    ops[op_n++] = (u8)NDPATCH_OP_LIT;
    ops[op_n++] = 3u;
    ops[op_n++] = 'N';
    ops[op_n++] = 'E';
    ops[op_n++] = 'W';
    /* COPY delta=+3 (zz=6 -> src_pos=9), len=7 (" world!") */
    ops[op_n++] = (u8)NDPATCH_OP_COPY;
    ops[op_n++] = 6u;
    ops[op_n++] = 7u;
    /* LIT 1 "!" */
    ops[op_n++] = (u8)NDPATCH_OP_LIT;
    ops[op_n++] = 1u;
    ops[op_n++] = '!';

    u8 patch_buf[256] = {0};
    u32 magic = NDPATCH_MAGIC;
    u32 ver = NDPATCH_VERSION;
    u64 osz = 16u;
    u64 nsz = 17u;
    u64 rlen = (u64)op_n;
    for (i32 bi = 0; bi < 4; ++bi) {
        patch_buf[NDPATCH_OFF_MAGIC + bi] = (u8)(magic >> (bi * 8));
        patch_buf[NDPATCH_OFF_VERSION + bi] = (u8)(ver >> (bi * 8));
    }
    for (i32 bi = 0; bi < 8; ++bi) {
        patch_buf[NDPATCH_OFF_SRC_SIZE + bi] = (u8)(osz >> (bi * 8));
        patch_buf[NDPATCH_OFF_DST_SIZE + bi] = (u8)(nsz >> (bi * 8));
        patch_buf[NDPATCH_OFF_RAW_OPS + bi] = (u8)(rlen >> (bi * 8));
    }
    upd_sha256_bytes(old_b, 16, patch_buf + NDPATCH_OFF_SRC_SHA256);
    upd_sha256_bytes(new_b, 17, patch_buf + NDPATCH_OFF_DST_SHA256);
    mem_copy(patch_buf + NDPATCH_HDR_SIZE, ops, (usize)op_n);
    u8 patched[32] = {0};
    CHECK(ndpatch_apply_into(old_b, 16, patch_buf, NDPATCH_HDR_SIZE + op_n,
                             patched, (isize)sizeof(patched), 0, 0, &scratch, perr, ERR_CAP));
    CHECK(mem_eq(patched, new_b, 17));
    patch_buf[NDPATCH_HDR_SIZE + op_n - 1] ^= 0x01u;
    CHECK(!ndpatch_apply_into(old_b, 16, patch_buf, NDPATCH_HDR_SIZE + op_n,
                              patched, (isize)sizeof(patched), 0, 0, &scratch, perr, ERR_CAP));

    /* 4. Updater guard state & pending persistence */
    mock_vfs_reset();
    NoteUpdState st = { .last_seen_seq = 42, .last_check_unix = 1700000000 };
    cstr_copy_cstr(st.quarantined_version, (isize)sizeof(st.quarantined_version), "0.1.9");
    CHECK(note_upd_state_save("/mock/ucache", &st));
    NoteUpdState st2 = {0};
    note_upd_state_load("/mock/ucache", &st2);
    CHECK(st2.last_seen_seq == 42);
    CHECK(st2.last_check_unix == 1700000000);
    CHECK(cstr_eq(st2.quarantined_version, "0.1.9"));
    CHECK(note_upd_write_pending("/mock/ucache", "0.1.2", "0.1.1", "/mock/ucache/bak"));
    NoteUpdPending pend = {0};
    CHECK(note_upd_pending_load("/mock/ucache", &pend));
    CHECK(cstr_eq(pend.target_version, "0.1.2") && cstr_eq(pend.prev_version, "0.1.1") && pend.attempts == 0);
    note_upd_clear_pending("/mock/ucache");
    CHECK(!note_upd_pending_load("/mock/ucache", &pend));

    /* 5. Help dropdown (Alt+H), 5-menu cycling, bundled changelog & CMD_OPEN_CHANGELOG */
    CHECK(note_bundled_changelog().len > 0);
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    b32 rd = 0;
    CHECK(note_menu_process_key(app, OS_KEY_H, OS_MOD_ALT, 1.0, &rd));
    CHECK(app->popover == POP_MENU_HELP);
    CHECK(note_menu_process_key(app, OS_KEY_RIGHT, 0, 1.0, &rd));
    CHECK(app->popover == POP_MENU_FILE);
    CHECK(note_menu_process_key(app, OS_KEY_LEFT, 0, 1.0, &rd));
    CHECK(app->popover == POP_MENU_HELP);
    CHECK(note_cmd_exec(app, CMD_OPEN_CHANGELOG, 1.0));
    CHECK(app->popover == POP_CHANGELOG);
    CHECK(note_cmd_exec(app, CMD_OPEN_HELP, 1.0));
    CHECK(app->popover == POP_HELP);

    note_app_shutdown(app);
    os_mem_free(app);

    /* 8. SSE2 draw_rect_fill alpha blend matches scalar blend_xrgb bit-for-bit */
    {
        enum { BLEND_W = 19, BLEND_H = 3, BLEND_ALPHAS = 6 };
        static const u8 kAlphas[BLEND_ALPHAS] = { 1, 34, 110, 128, 200, 254 };
        u32 *px = arena_push_raw(&scratch, u32, BLEND_W * BLEND_H);
        SwCanvas cv;
        canvas_init(&cv, px, BLEND_W, BLEND_H);
        for (i32 ai = 0; ai < BLEND_ALPHAS; ++ai) {
            for (i32 i = 0; i < BLEND_W * BLEND_H; ++i) {
                px[i] = ARGB_ALPHA_MASK | ((u32)((i * 37) & 0xFF) << 16) |
                        ((u32)((i * 73) & 0xFF) << 8) | (u32)((i * 19) & 0xFF);
            }
            u32 expected[BLEND_W];
            Color src = rgba(42, 137, 211, kAlphas[ai]);
            for (i32 x = 0; x < BLEND_W; ++x) {
                expected[x] = blend_xrgb(px[x], src.r, src.g, src.b, src.a);
            }
            draw_rect_fill(&cv, rect_make(0, 0, BLEND_W, 1), src);
            for (i32 x = 0; x < BLEND_W; ++x) {
                CHECK(px[x] == expected[x]);
            }
        }
    }

    /* 9. O(1) exact line cache works on partially-indexed multi-piece documents */
    {
        enum { LINE_BYTES = 32 };
        isize big_sz = (isize)NOTE_SYNC_INDEX_LIMIT + (isize)NOTE_PIECE_CHUNK_BYTES;
        u8 *big = (u8 *)os_mem_alloc((usize)big_sz);
        CHECK(big != 0);
        for (isize i = 0; i < big_sz; ++i) {
            big[i] = ((i % LINE_BYTES) == (LINE_BYTES - 1)) ? '\n' : 'a';
        }
        CHECK(mock_vfs_put("/mock/big_partial.c", big, big_sz));
        os_mem_free(big);

        NoteDoc doc;
        doc_init(&doc);
        CHECK(doc_open_file(&doc, "/mock/big_partial.c", 0, 0));
        CHECK(!doc.fully_indexed && doc.piece_count >= 3);
        i64 tot = doc_total_lines(&doc);
        i64 target = tot - 20;
        i64 off0 = doc_offset_from_line(&doc, target);
        CHECK(doc.cache_exact.v > 1u && doc.cache_exact_line == target);
        for (i64 k = 1; k <= 10; ++k) {
            i64 offk = doc_offset_from_line(&doc, target + k);
            CHECK(offk == off0 + k * LINE_BYTES);
            CHECK(doc.cache_exact_line == target + k);
        }
        doc_free(&doc);
    }

    /* 10. ChanDesk-style middle-mouse autoscroll (hold-drag, click-lock, cancel-swallow, Esc) */
    {
        NoteApp *as_app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(as_app != 0);
        note_app_init(as_app);
        NoteTab *t = note_app_active_tab(as_app);
        CHECK(t != 0);
        char *lines = (char *)os_mem_alloc(KB(64));
        CHECK(lines != 0);
        StrBuf sb = { (u8 *)lines, KB(64), 0 };
        for (i32 i = 0; i < 200; ++i) sb_fmt(&sb, "Line %03d of autoscroll test content\n", i);
        doc_insert_text(&t->doc, str_make(sb.buf, sb.len), 1.0, 0);
        os_mem_free(lines);
        doc_move_cursor(&t->doc, 0, 0);
        t->top_line = 0;

        enum { AS_W = 900, AS_H = 500 };
        u32 *fb = (u32 *)os_mem_calloc((usize)AS_W * (usize)AS_H, sizeof(u32));
        SwCanvas cv = {0};
        OS_Input inp = { .win_w = AS_W, .win_h = AS_H, .focused = 1, .visible = 1,
                         .mouse_in_window = 1, .refresh_hz = OS_HZ_DEFAULT };

        /* Hold-drag down scrolls and stops on release */
        inp.mouse_x = 200;
        inp.mouse_y = 200;
        inp.btn_down[OS_MBTN_MIDDLE] = 1;
        inp.btn_pressed[OS_MBTN_MIDDLE] = 1;
        canvas_init(&cv, fb, AS_W, AS_H);
        note_app_update_and_render(as_app, &inp, &cv, 1.0);
        CHECK(as_app->autoscroll.mode == NOTE_AUTOSCROLL_PRESSED && !as_app->autoscroll.dragged);

        inp.btn_pressed[OS_MBTN_MIDDLE] = 0;
        inp.mouse_y = 340;
        canvas_init(&cv, fb, AS_W, AS_H);
        b32 anim = note_app_update_and_render(as_app, &inp, &cv, 1.05);
        CHECK(as_app->autoscroll.mode == NOTE_AUTOSCROLL_PRESSED && as_app->autoscroll.dragged);
        CHECK(anim && (t->top_line > 0 || t->scroll_px_off > 0.0f));
        i64 scrolled_line = t->top_line;

        inp.btn_down[OS_MBTN_MIDDLE] = 0;
        canvas_init(&cv, fb, AS_W, AS_H);
        note_app_update_and_render(as_app, &inp, &cv, 1.10);
        CHECK(as_app->autoscroll.mode == NOTE_AUTOSCROLL_IDLE);

        /* Quick middle-click release enters LOCKED; move up scrolls back; left-click cancels & swallows */
        inp.mouse_y = 260;
        inp.btn_down[OS_MBTN_MIDDLE] = 1;
        inp.btn_pressed[OS_MBTN_MIDDLE] = 1;
        canvas_init(&cv, fb, AS_W, AS_H);
        note_app_update_and_render(as_app, &inp, &cv, 1.15);
        CHECK(as_app->autoscroll.mode == NOTE_AUTOSCROLL_PRESSED);

        inp.btn_pressed[OS_MBTN_MIDDLE] = 0;
        inp.btn_down[OS_MBTN_MIDDLE] = 0;
        canvas_init(&cv, fb, AS_W, AS_H);
        note_app_update_and_render(as_app, &inp, &cv, 1.20);
        CHECK(as_app->autoscroll.mode == NOTE_AUTOSCROLL_LOCKED);

        inp.mouse_y = 120;
        canvas_init(&cv, fb, AS_W, AS_H);
        note_app_update_and_render(as_app, &inp, &cv, 1.25);
        CHECK(t->top_line < scrolled_line || t->scroll_px_off == 0.0f);

        i64 cur_before = t->doc.cursor;
        inp.mouse_y = 220;
        inp.btn_down[OS_MBTN_LEFT] = 1;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        canvas_init(&cv, fb, AS_W, AS_H);
        note_app_update_and_render(as_app, &inp, &cv, 1.30);
        CHECK(as_app->autoscroll.mode == NOTE_AUTOSCROLL_IDLE);
        CHECK(t->doc.cursor == cur_before);

        os_mem_free(fb);
        note_app_shutdown(as_app);
        os_mem_free(as_app);
    }

    arena_destroy(&scratch);
    mock_vfs_reset();
}

static void test_type_chars(NoteDoc *d, const char *s, f64 *io_t) {
    for (isize i = 0; s[i]; ++i) {
        CHECK(doc_insert_text(d, str_make((const u8 *)(s + i), 1), *io_t, 1));
        *io_t += 0.05;
    }
}

static void test_wave12_undo_coalesce_and_xforms(void) {
    NoteDoc d;
    doc_init(&d);
    f64 t = 10.0;

    /* 1. Smart Undo Coalescing: prose words, spaces, punctuation, BS/Del boundaries */
    test_type_chars(&d, "The quick brown ", &t);
    CHECK(note_doc_undo_depth(&d) == 3);
    CHECK(note_doc_undo(&d) && doc_equals(&d, "The quick "));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "The "));
    CHECK(note_doc_undo(&d) && doc_equals(&d, ""));

    doc_set_text_mem(&d, STR_EMPTY);
    test_type_chars(&d, "   ", &t);
    CHECK(note_doc_undo_depth(&d) == 1);
    CHECK(note_doc_undo(&d) && doc_equals(&d, ""));

    doc_set_text_mem(&d, STR_EMPTY);
    test_type_chars(&d, "foo.bar(baz)", &t);
    CHECK(note_doc_undo_depth(&d) == 6);
    CHECK(note_doc_undo(&d) && doc_equals(&d, "foo.bar(baz"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "foo.bar("));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "foo.bar"));

    doc_set_text_mem(&d, STR("ab\ncd  ef"));
    doc_move_cursor(&d, d.total_bytes, 0);
    for (i32 i = 0; i < 8; ++i) {
        CHECK(doc_backspace(&d, 0, 0, t));
        t += 0.05;
    }
    CHECK(doc_equals(&d, "a") && note_doc_undo_depth(&d) == 5);
    CHECK(note_doc_undo(&d) && doc_equals(&d, "ab"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "ab\n"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "ab\ncd"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "ab\ncd  "));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "ab\ncd  ef"));

    doc_set_text_mem(&d, STR("ab  \ncd"));
    doc_move_cursor(&d, 0, 0);
    for (i32 i = 0; i < 7; ++i) {
        CHECK(doc_delete(&d, 0, t));
        t += 0.05;
    }
    CHECK(doc_equals(&d, "") && note_doc_undo_depth(&d) == 4);
    CHECK(note_doc_undo(&d) && doc_equals(&d, "cd"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "\ncd"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "  \ncd"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "ab  \ncd"));

    /* 2. Six Text Power Transforms — each undoable in 1 Ctrl+Z */
    doc_set_text_mem(&d, STR("b\na\nb\nc\na\n"));
    CHECK(doc_dedupe_lines(&d, 20.0) && doc_equals(&d, "b\na\nc\n"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "b\na\nb\nc\na\n"));

    doc_set_text_mem(&d, STR("a\n\n  \t \nb\n\nc\n"));
    CHECK(doc_remove_blank_lines(&d, 21.0) && doc_equals(&d, "a\nb\nc\n"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "a\n\n  \t \nb\n\nc\n"));

    doc_set_text_mem(&d, STR("hello  \n  world\nthird\n"));
    doc_move_cursor(&d, 0, 0);
    CHECK(doc_join_lines(&d, 22.0) && doc_equals(&d, "hello world\nthird\n"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "hello  \n  world\nthird\n"));

    doc_set_text_mem(&d, STR("// alpha beta\n// gamma delta epsilon\n\n// next para\n"));
    doc_move_cursor(&d, 0, 0);
    CHECK(doc_reflow_paragraph(&d, 20, 23.0));
    CHECK(doc_equals(&d, "// alpha beta gamma\n// delta epsilon\n\n// next para\n"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "// alpha beta\n// gamma delta epsilon\n\n// next para\n"));

    doc_set_text_mem(&d, STR("first\nsecond\nthird\n"));
    CHECK(doc_reverse_lines(&d, 24.0) && doc_equals(&d, "third\nsecond\nfirst\n"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "first\nsecond\nthird\n"));

    doc_set_text_mem(&d, STR("alpha\nbeta\ngamma\n"));
    CHECK(doc_number_lines(&d, 25.0) && doc_equals(&d, "1. alpha\n2. beta\n3. gamma\n"));
    CHECK(note_doc_undo(&d) && doc_equals(&d, "alpha\nbeta\ngamma\n"));

    doc_free(&d);
}

static void test_wave12_regex_and_save_toast(void) {
    /* 1. base/base_regex.h: captures $0-$9, lazy quantifiers, anchors, CI, replace, ReDoS */
    BaseRegex re = {0};
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    i32 cap_n = 0;
    char err[128];
    char out[128];

    CHECK(!base_regex_compile(&re, STR("[unclosed"), 0, err, (isize)sizeof(err)) && err[0] != 0);
    CHECK(!base_regex_compile(&re, STR("(unclosed"), 0, err, (isize)sizeof(err)));
    CHECK(!base_regex_compile(&re, STR("*bad"), 0, err, (isize)sizeof(err)));

    CHECK(base_regex_compile(&re, STR("(a)(b)(c)(d)(e)(f)(g)(h)(i)"), 0, err, (isize)sizeof(err)));
    Str cap_src = STR("xxabcdefghiyy");
    CHECK(base_regex_find(&re, cap_src, 0, 1, 1, caps, &cap_n) && cap_n == 10);
    CHECK(caps[0].start == 2 && caps[0].end == 11 && caps[9].start == 10 && caps[9].end == 11);
    isize rlen = base_regex_expand_replace(STR("$9-$1-$0-$$\\t\\n"), cap_src, caps, cap_n, out, (isize)sizeof(out));
    CHECK(str_eq(str_make((const u8 *)out, rlen), STR("i-a-abcdefghi-$\t\n")));
    base_regex_free(&re);

    Str tags = STR("<a><b><c>");
    CHECK(base_regex_compile(&re, STR("<.*?>"), 0, err, (isize)sizeof(err)));
    CHECK(base_regex_find(&re, tags, 0, 1, 1, caps, &cap_n) && caps[0].start == 0 && caps[0].end == 3);
    base_regex_free(&re);
    CHECK(base_regex_compile(&re, STR("<.+?>"), 0, err, (isize)sizeof(err)));
    CHECK(base_regex_find(&re, tags, 0, 1, 1, caps, &cap_n) && caps[0].start == 0 && caps[0].end == 3);
    base_regex_free(&re);

    CHECK(base_regex_compile(&re, STR("^foo$"), 0, err, (isize)sizeof(err)));
    CHECK(base_regex_find(&re, STR("bar\nfoo\nbaz"), 0, 1, 1, caps, &cap_n) && caps[0].start == 4 && caps[0].end == 7);
    base_regex_free(&re);
    CHECK(base_regex_compile(&re, STR("\\bcat\\b"), 0, err, (isize)sizeof(err)));
    CHECK(base_regex_find(&re, STR("scatter cat!"), 0, 1, 1, caps, &cap_n) && caps[0].start == 8 && caps[0].end == 11);
    base_regex_free(&re);

    CHECK(base_regex_compile(&re, STR("[a-z]+_ok"), 1, err, (isize)sizeof(err)));
    CHECK(base_regex_find(&re, STR("123 HeLLo_OK!"), 0, 1, 1, caps, &cap_n) && caps[0].start == 4 && caps[0].end == 12);
    base_regex_free(&re);

    CHECK(base_regex_compile(&re, STR("(a+)+b"), 0, err, (isize)sizeof(err)));
    u8 redos[202];
    mem_set(redos, 'a', 200);
    CHECK(!base_regex_find(&re, str_make(redos, 200), 0, 1, 1, caps, &cap_n));
    redos[200] = 'b';
    CHECK(base_regex_find(&re, str_make(redos, 201), 0, 1, 1, caps, &cap_n) && caps[0].start == 0 && caps[0].end == 201);
    base_regex_free(&re);

    /* 2. Cursor-Anchored Save Toast lifecycle */
    mock_vfs_reset();
    g_mock_now_sec = 500.0;
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    const i32 fb_w = 800;
    const i32 fb_h = 480;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(app != 0 && fb_px != 0);
    note_app_init(app);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);

    CHECK(doc_insert_text(&t->doc, STR("hello toast"), 501.0, 0));
    note_app_flush_scratches_and_undo(app, 505.0, 1);
    CHECK(app->save_toast.active == 0);

    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 509.9);
    g_mock_now_sec = 510.0;
    CHECK(note_app_save_tab(app, app->active_tab, 0));
    CHECK(app->save_toast.active == 1 && app->save_toast.anchor_h > 0);
    f64 fade_t = app->save_toast.fade_sec;
    f64 end_t = app->save_toast.until_sec;
    CHECK(fade_t > 510.0 && end_t > fade_t);

    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 510.2);
    CHECK(app->save_toast.active == 1 && app->animating == 0);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, (fade_t + end_t) * 0.5);
    CHECK(app->save_toast.active == 1 && app->animating == 1);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, end_t + 0.01);
    CHECK(app->save_toast.active == 0);

    note_app_show_save_toast(app, app->active_tab, "Saved", 520.0);
    CHECK(app->save_toast.active == 1);
    CHECK(doc_insert_text(&t->doc, STR("!"), 520.1, 0));
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_NONE, 0, STR_EMPTY, 520.2);
    CHECK(app->save_toast.active == 0);

    note_app_show_save_toast(app, app->active_tab, "Saved", 530.0);
    CHECK(app->save_toast.active == 1);
    test_tbl_step_input(app, fb_px, fb_w, fb_h, OS_KEY_ESCAPE, 0, STR_EMPTY, 530.1);
    CHECK(app->save_toast.active == 0);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
    mock_vfs_reset();
}

static void run_polish_tests(void) {
    test_polish_whole_word_and_brackets();
    test_polish_reload_reopen_stats_and_assoc();
    test_polish_md_image_sel_no_flicker();
    test_polish_ime_and_frame_theme();
    test_polish_lz_and_undo_v2();
    test_polish_deflate_delta_ed25519_and_help_menu();
    test_wave12_undo_coalesce_and_xforms();
    test_wave12_regex_and_save_toast();
}
