#pragma once

/* app/test_w31_enc.h — Unit tests for Wave 2B: Multi-Encoding Detection/Decode/Save,
 * Smarter Binary Detection (UTF-16 & ANSI CSI/SGR), Reopen with Encoding, and POP_ENCODING. */

enum {
    W31_ERR_CAP       = 192,
    W31_READ_CAP      = 4096,
    W31_ANSI_REPEATS  = 40,
    W31_WIN_W         = 960,
    W31_WIN_H         = 540,
};

static b32 test_w31_vfs_eq(const char *path, const u8 *expect, isize expect_len) {
    u8 *buf = 0;
    isize len = 0;
    if (!os_fs_read_file(path, W31_READ_CAP, &buf, &len)) return 0;
    b32 eq = (len == expect_len && (expect_len == 0 || mem_eq(buf, expect, (usize)expect_len))) ? 1 : 0;
    os_mem_free(buf);
    return eq;
}

static NoteDoc *test_w31_alloc_doc(void) {
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(d != 0);
    if (d) doc_init(d);
    return d;
}

static void test_w31_free_doc(NoteDoc *d) {
    if (!d) return;
    doc_free(d);
    os_mem_free(d);
}

static void test_w31_utf16_le_be_roundtrip(void) {
    /* "Hi é 😀\r\nOK"
     * UTF-16 code units:
     *   H(0048) i(0069) ' '(0020) é(00E9) ' '(0020) 😀(D83D DE00) \r(000D) \n(000A) O(004F) K(004B) */
    static const u8 kUtf16Le[] = {
        0xFF, 0xFE,
        0x48, 0x00, 0x69, 0x00, 0x20, 0x00, 0xE9, 0x00, 0x20, 0x00,
        0x3D, 0xD8, 0x00, 0xDE, 0x0D, 0x00, 0x0A, 0x00, 0x4F, 0x00, 0x4B, 0x00,
    };
    static const u8 kUtf16Be[] = {
        0xFE, 0xFF,
        0x00, 0x48, 0x00, 0x69, 0x00, 0x20, 0x00, 0xE9, 0x00, 0x20,
        0xD8, 0x3D, 0xDE, 0x00, 0x00, 0x0D, 0x00, 0x0A, 0x00, 0x4F, 0x00, 0x4B,
    };
    static const u8 kUtf16LeAfterEdit[] = {
        0xFF, 0xFE,
        0x48, 0x00, 0x69, 0x00, 0x20, 0x00, 0xE9, 0x00, 0x20, 0x00,
        0x3D, 0xD8, 0x00, 0xDE, 0x0D, 0x00, 0x0A, 0x00, 0x4F, 0x00, 0x4B, 0x00,
        0x21, 0x00, 0xAC, 0x20,
    };
    static const u8 kUtf16BeAfterEdit[] = {
        0xFE, 0xFF,
        0x00, 0x48, 0x00, 0x69, 0x00, 0x20, 0x00, 0xE9, 0x00, 0x20,
        0xD8, 0x3D, 0xDE, 0x00, 0x00, 0x0D, 0x00, 0x0A, 0x00, 0x4F, 0x00, 0x4B,
        0x00, 0x21, 0x20, 0xAC,
    };

    char err[W31_ERR_CAP];
    NoteDoc *d = test_w31_alloc_doc();

    /* UTF-16 LE open + edit + save + reopen */
    CHECK(mock_vfs_put("/w31/u16le.txt", kUtf16Le, (isize)sizeof(kUtf16Le)));
    CHECK(doc_open_file(d, "/w31/u16le.txt", err, W31_ERR_CAP));
    CHECK(d->is_binary == 0);
    CHECK(d->encoding == NOTE_ENC_UTF16_LE);
    CHECK(d->has_bom == 1);
    CHECK(d->eol == NOTE_EOL_CRLF);
    CHECK(doc_equals(d, "Hi \xC3\xA9 \xF0\x9F\x98\x80\r\nOK"));
    doc_move_cursor(d, d->total_bytes, 0);
    CHECK(doc_insert_text(d, STR("!\xE2\x82\xAC"), 1.0, 0));
    CHECK(d->dirty == 1);
    CHECK(doc_save_file(d, "/w31/u16le.txt", err, W31_ERR_CAP));
    CHECK(d->dirty == 0);
    CHECK(d->encoding == NOTE_ENC_UTF16_LE);
    CHECK(d->has_bom == 1);
    CHECK(doc_equals(d, "Hi \xC3\xA9 \xF0\x9F\x98\x80\r\nOK!\xE2\x82\xAC"));
    CHECK(test_w31_vfs_eq("/w31/u16le.txt", kUtf16LeAfterEdit, (isize)sizeof(kUtf16LeAfterEdit)));

    /* UTF-16 BE open + edit + save + reopen */
    CHECK(mock_vfs_put("/w31/u16be.txt", kUtf16Be, (isize)sizeof(kUtf16Be)));
    CHECK(doc_open_file(d, "/w31/u16be.txt", err, W31_ERR_CAP));
    CHECK(d->is_binary == 0);
    CHECK(d->encoding == NOTE_ENC_UTF16_BE);
    CHECK(d->has_bom == 1);
    CHECK(d->eol == NOTE_EOL_CRLF);
    CHECK(doc_equals(d, "Hi \xC3\xA9 \xF0\x9F\x98\x80\r\nOK"));
    doc_move_cursor(d, d->total_bytes, 0);
    CHECK(doc_insert_text(d, STR("!\xE2\x82\xAC"), 2.0, 0));
    CHECK(doc_save_file(d, "/w31/u16be.txt", err, W31_ERR_CAP));
    CHECK(d->dirty == 0);
    CHECK(d->encoding == NOTE_ENC_UTF16_BE);
    CHECK(doc_equals(d, "Hi \xC3\xA9 \xF0\x9F\x98\x80\r\nOK!\xE2\x82\xAC"));
    CHECK(test_w31_vfs_eq("/w31/u16be.txt", kUtf16BeAfterEdit, (isize)sizeof(kUtf16BeAfterEdit)));

    /* BOM-less UTF-16 LE & BE heuristic detection */
    static const u8 kBomlessLe[] = {
        'H', 0x00, 'e', 0x00, 'l', 0x00, 'l', 0x00, 'o', 0x00, '\n', 0x00,
    };
    static const u8 kBomlessBe[] = {
        0x00, 'W', 0x00, 'o', 0x00, 'r', 0x00, 'l', 0x00, 'd', 0x00, '\n',
    };
    CHECK(doc_open_mem(d, str_make(kBomlessLe, (isize)sizeof(kBomlessLe))));
    CHECK(d->is_binary == 0);
    CHECK(d->encoding == NOTE_ENC_UTF16_LE);
    CHECK(doc_equals(d, "Hello\n"));

    CHECK(doc_open_mem(d, str_make(kBomlessBe, (isize)sizeof(kBomlessBe))));
    CHECK(d->is_binary == 0);
    CHECK(d->encoding == NOTE_ENC_UTF16_BE);
    CHECK(doc_equals(d, "World\n"));

    /* UTF-32 LE BOM (FF FE 00 00) must NOT be misclassified as UTF-16 LE */
    static const u8 kUtf32Le[] = { 0xFF, 0xFE, 0x00, 0x00, 'A', 0x00, 0x00, 0x00 };
    CHECK(doc_open_mem(d, str_make(kUtf32Le, (isize)sizeof(kUtf32Le))));
    CHECK(d->encoding != NOTE_ENC_UTF16_LE);
    CHECK(d->is_binary == 1);

    test_w31_free_doc(d);
}

static void test_w31_win1252_roundtrip(void) {
    /* Windows-1252: "€5 — café™\n" -> 80 35 20 97 20 63 61 66 E9 99 0A */
    static const u8 kWin1252In[] = {
        0x80, '5', ' ', 0x97, ' ', 'c', 'a', 'f', 0xE9, 0x99, '\n',
    };
    static const u8 kWin1252Out[] = {
        0x80, '5', ' ', 0x97, ' ', 'c', 'a', 'f', 0xE9, 0x99, '\n',
        0x80, '9', '?',
    };
    char err[W31_ERR_CAP];
    NoteDoc *d = test_w31_alloc_doc();

    CHECK(mock_vfs_put("/w31/cp1252.txt", kWin1252In, (isize)sizeof(kWin1252In)));
    CHECK(doc_open_file(d, "/w31/cp1252.txt", err, W31_ERR_CAP));
    CHECK(d->is_binary == 0);
    CHECK(d->encoding == NOTE_ENC_WIN1252);
    CHECK(d->has_bom == 0);
    CHECK(doc_equals(d, "\xE2\x82\xAC" "5 \xE2\x80\x94 caf\xC3\xA9\xE2\x84\xA2\n"));

    /* Append Euro (mappable), '9', and emoji (unmappable -> '?') */
    doc_move_cursor(d, d->total_bytes, 0);
    CHECK(doc_insert_text(d, STR("\xE2\x82\xAC" "9\xF0\x9F\x98\x80"), 1.0, 0));
    CHECK(doc_save_file(d, "/w31/cp1252.txt", err, W31_ERR_CAP));
    CHECK(d->dirty == 0);
    CHECK(d->encoding == NOTE_ENC_WIN1252);
    CHECK(test_w31_vfs_eq("/w31/cp1252.txt", kWin1252Out, (isize)sizeof(kWin1252Out)));
    CHECK(doc_equals(d, "\xE2\x82\xAC" "5 \xE2\x80\x94 caf\xC3\xA9\xE2\x84\xA2\n\xE2\x82\xAC" "9?"));

    test_w31_free_doc(d);
}

static void test_w31_utf8_bom_add_strip(void) {
    static const u8 kPlain[] = { 'h', 'e', 'l', 'l', 'o', '\n' };
    static const u8 kWithBom[] = { 0xEF, 0xBB, 0xBF, 'h', 'e', 'l', 'l', 'o', '\n' };
    char err[W31_ERR_CAP];
    NoteDoc *d = test_w31_alloc_doc();

    CHECK(mock_vfs_put("/w31/bom_rt.txt", kPlain, (isize)sizeof(kPlain)));
    CHECK(doc_open_file(d, "/w31/bom_rt.txt", err, W31_ERR_CAP));
    CHECK(d->encoding == NOTE_ENC_UTF8);
    CHECK(d->has_bom == 0);
    CHECK(d->dirty == 0);

    /* Add BOM */
    CHECK(doc_set_encoding(d, NOTE_ENC_UTF8_BOM));
    CHECK(d->encoding == NOTE_ENC_UTF8_BOM);
    CHECK(d->has_bom == 1);
    CHECK(d->dirty == 1);
    CHECK(doc_save_file(d, "/w31/bom_rt.txt", err, W31_ERR_CAP));
    CHECK(d->dirty == 0);
    CHECK(test_w31_vfs_eq("/w31/bom_rt.txt", kWithBom, (isize)sizeof(kWithBom)));

    /* Reopen confirms UTF-8 BOM */
    CHECK(doc_open_file(d, "/w31/bom_rt.txt", err, W31_ERR_CAP));
    CHECK(d->encoding == NOTE_ENC_UTF8_BOM);
    CHECK(d->has_bom == 1);
    CHECK(doc_equals(d, "hello\n"));

    /* Strip BOM */
    CHECK(doc_set_encoding(d, NOTE_ENC_UTF8));
    CHECK(d->encoding == NOTE_ENC_UTF8);
    CHECK(d->has_bom == 0);
    CHECK(d->dirty == 1);
    CHECK(doc_save_file(d, "/w31/bom_rt.txt", err, W31_ERR_CAP));
    CHECK(d->dirty == 0);
    CHECK(test_w31_vfs_eq("/w31/bom_rt.txt", kPlain, (isize)sizeof(kPlain)));

    /* Encoding labels */
    CHECK(str_eq(doc_encoding_label(NOTE_ENC_UTF8), STR("UTF-8")));
    CHECK(str_eq(doc_encoding_label(NOTE_ENC_UTF8_BOM), STR("UTF-8 BOM")));
    CHECK(str_eq(doc_encoding_label(NOTE_ENC_UTF16_LE), STR("UTF-16 LE")));
    CHECK(str_eq(doc_encoding_label(NOTE_ENC_UTF16_BE), STR("UTF-16 BE")));
    CHECK(str_eq(doc_encoding_label(NOTE_ENC_WIN1252), STR("Windows-1252")));

    test_w31_free_doc(d);
}

static void test_w31_ansi_log_not_binary(void) {
    /* Dense ANSI CSI/SGR log (>15% 0x1B bytes) must NOT be flagged binary */
    const char *line = "\x1b[31mE\x1b[0m\n";
    isize llen = cstr_len(line);
    isize tot = llen * W31_ANSI_REPEATS;
    u8 *buf = (u8 *)os_mem_alloc((usize)tot);
    CHECK(buf != 0);
    for (i32 i = 0; i < W31_ANSI_REPEATS; ++i) {
        mem_copy(buf + (isize)i * llen, line, (usize)llen);
    }

    NoteDoc *d = test_w31_alloc_doc();
    CHECK(doc_open_mem(d, str_make(buf, tot)));
    CHECK(d->is_binary == 0);
    CHECK(d->encoding == NOTE_ENC_UTF8);
    CHECK(d->total_bytes == (i64)tot);
    os_mem_free(buf);

    /* Non-CSI binary controls still trigger binary detection */
    static const u8 kCtrlBin[] = { 0x01, 0x02, 0x03, 0x04, 'a', 'b', 'c', 0x1B, 0x05, 0x06 };
    CHECK(doc_open_mem(d, str_make(kCtrlBin, (isize)sizeof(kCtrlBin))));
    CHECK(d->is_binary == 1);

    test_w31_free_doc(d);
}

static void test_w31_reopen_and_popover(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);

    /* File with NUL byte -> initially classified as binary/hex */
    static const u8 kMixedBin[] = { 'L', 'O', 'G', ' ', 0x00, 'o', 'k', '\n' };
    CHECK(mock_vfs_put("/w31/mixed.log", kMixedBin, (isize)sizeof(kMixedBin)));
    i32 idx = note_app_open_path(app, "/w31/mixed.log", 0);
    CHECK(idx >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    CHECK(tab->doc.is_binary == 1);
    tab->hex_mode = 1;
    note_tab_sync_view_id(tab);
    CHECK(tab->view_id == VIEW_HEX);

    /* Escape hatch: Reopen as UTF-8 exits binary & hex mode */
    CHECK(note_tab_reopen_with_encoding(app, tab, NOTE_ENC_UTF8));
    CHECK(tab->doc.is_binary == 0);
    CHECK(tab->hex_mode == 0);
    CHECK(tab->view_id == VIEW_RAW);
    CHECK(tab->doc.encoding == NOTE_ENC_UTF8);
    CHECK(tab->doc.total_bytes == (i64)sizeof(kMixedBin));

    /* Reopen a file forced as Windows-1252 */
    static const u8 kCp1252Raw[] = { 'a', 0x80, 'b' };
    CHECK(mock_vfs_put("/w31/reopen_cp.txt", kCp1252Raw, (isize)sizeof(kCp1252Raw)));
    i32 idx2 = note_app_open_path(app, "/w31/reopen_cp.txt", 0);
    CHECK(idx2 >= 0);
    NoteTab *tab2 = note_app_active_tab(app);
    CHECK(tab2 != 0);
    CHECK(note_tab_reopen_with_encoding(app, tab2, NOTE_ENC_WIN1252));
    CHECK(tab2->doc.is_binary == 0);
    CHECK(tab2->doc.encoding == NOTE_ENC_WIN1252);
    CHECK(doc_equals(&tab2->doc, "a\xE2\x82\xAC" "b"));

    /* Render a frame, verify clickable status-bar enc_btn opens & draws POP_ENCODING */
    u32 *fb = (u32 *)os_mem_calloc((usize)W31_WIN_W * (usize)W31_WIN_H, sizeof(u32));
    CHECK(fb != 0);
    SwCanvas cv;
    canvas_init(&cv, fb, W31_WIN_W, W31_WIN_H);
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    inp.win_w = W31_WIN_W;
    inp.win_h = W31_WIN_H;
    inp.focused = 1;
    (void)note_app_update_and_render(app, &inp, &cv, 1.0);
    CHECK(app->anchors.enc_btn.w > 0 && app->anchors.enc_btn.h > 0);

    /* Click enc_btn -> opens POP_ENCODING */
    inp.mouse_x = app->anchors.enc_btn.x + app->anchors.enc_btn.w / 2;
    inp.mouse_y = app->anchors.enc_btn.y + app->anchors.enc_btn.h / 2;
    inp.mouse_in_window = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    (void)note_app_update_and_render(app, &inp, &cv, 1.1);
    CHECK(app->popover == POP_ENCODING);

    /* Render one frame with POP_ENCODING open */
    mem_zero(&inp, sizeof(inp));
    inp.win_w = W31_WIN_W;
    inp.win_h = W31_WIN_H;
    inp.focused = 1;
    (void)note_app_update_and_render(app, &inp, &cv, 1.2);
    CHECK(app->popover == POP_ENCODING);
    os_mem_free(fb);

    /* POP_ENCODING keyboard nav: Home -> Down -> Return sets NOTE_ENC_UTF8_BOM */
    mem_zero(&inp, sizeof(inp));
    inp.keys[0].key = OS_KEY_HOME;
    inp.keys[1].key = OS_KEY_DOWN;
    inp.keys[2].key = OS_KEY_RETURN;
    inp.key_count = 3;
    b32 redraw = 0;
    CHECK(note_handle_popover_keys(app, &inp, 1.3, &redraw));
    CHECK(app->popover == POP_NONE);
    CHECK(tab2->doc.encoding == NOTE_ENC_UTF8_BOM);
    CHECK(tab2->doc.has_bom == 1);
    CHECK(tab2->doc.dirty == 1);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w31_enc_tests(void) {
    test_w31_utf16_le_be_roundtrip();
    test_w31_win1252_roundtrip();
    test_w31_utf8_bom_add_strip();
    test_w31_ansi_log_not_binary();
    test_w31_reopen_and_popover();
}
