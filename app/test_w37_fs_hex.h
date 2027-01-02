#pragma once

/*
 * app/test_w37_fs_hex.h — Unit Tests for Wave 37 Lane 3 (Corrupt EPUB/Codec Fallback,
 * Instant Read-Only Banner on Open, Hex Mode Pill/Status Bar & Hex PageDown after Wheel Scroll).
 *
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern const char *note_tab_mode_pill_label(const NoteTab *tab);
extern void        note_hex_handle_keys_pub(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw);

enum {
    W37F_WIN_W       = 960,
    W37F_WIN_H       = 640,
    W37_HEX_BYTES   = 16384,
    W37_SCROLL_ROW  = 120,
    W37_SEL_COL     = 5,
    W37_HEX_COLS    = 16,
    W37_HEX_MASK    = 0xFFu,
    W37_BYTE_MUL    = 37,
    W37_RO_MTIME    = 1700000100,
    W37_RO_NSEC     = 250000,
};

static const f64 W37F_T0 = 20.0;

static void test_w37_corrupt_epub_fallback(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    /* 1a. Corrupt .epub with non-ZIP binary garbage -> VIEW_BIN_INFO + warning status */
    static const u8 kGarbageEpub[] = {
        0xDEu, 0xADu, 0xBEu, 0xEFu, 0x00u, 0x01u, 0xFFu, 0xFEu,
        0x80u, 0x90u, 0x00u, 0x02u, 0xAAu, 0xBBu, 0xCCu, 0xDDu,
    };
    CHECK(mock_vfs_put("/w37/corrupt_raw.epub", kGarbageEpub, (isize)sizeof(kGarbageEpub)));
    i32 ti1 = note_app_open_path_ex(app, "/w37/corrupt_raw.epub", 0, 1);
    CHECK(ti1 >= 0);
    if (ti1 >= 0) {
        NoteTab *t1 = &app->tabs[ti1];
        CHECK(t1->doc.is_binary == 1);
        CHECK(t1->view_id == VIEW_BIN_INFO);
        CHECK(t1->doc_mode == NOTE_MODE_BINARY);
        CHECK(app->status_msg[0] != 0);
        CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("epub")));
    }

    /* 1b. Corrupt .epub WITH PK\x03\x04 magic but broken ZIP archive -> VIEW_BIN_INFO + warning status */
    static const u8 kBadZipEpub[] = {
        'P', 'K', 0x03u, 0x04u, 0x00u, 0x00u, 0xFFu, 0xFEu,
        'c', 'o', 'r', 'r', 'u', 'p', 't', 0x00u,
    };
    CHECK(mock_vfs_put("/w37/corrupt_zip.epub", kBadZipEpub, (isize)sizeof(kBadZipEpub)));
    i32 ti2 = note_app_open_path_ex(app, "/w37/corrupt_zip.epub", 0, 0);
    CHECK(ti2 >= 0);
    if (ti2 >= 0) {
        NoteTab *t2 = &app->tabs[ti2];
        CHECK(t2->doc.is_binary == 1);
        CHECK(t2->view_id == VIEW_BIN_INFO);
        CHECK(t2->doc_mode == NOTE_MODE_BINARY);
        CHECK(app->status_msg[0] != 0);
        CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("epub")));
    }

    /* 1c. Corrupt .pdf (bad header binary garbage) & corrupt .docx (broken ZIP) -> VIEW_BIN_INFO */
    static const u8 kBadPdf[] = {
        0xBAu, 0xADu, 0xF0u, 0x0Du, 0x00u, 0xFFu, 0xFEu, 0x00u, 0x01u, 0x02u,
    };
    CHECK(mock_vfs_put("/w37/broken.pdf", kBadPdf, (isize)sizeof(kBadPdf)));
    i32 ti3 = note_app_open_path_ex(app, "/w37/broken.pdf", 0, 0);
    CHECK(ti3 >= 0);
    if (ti3 >= 0) {
        NoteTab *t3 = &app->tabs[ti3];
        CHECK(t3->doc.is_binary == 1);
        CHECK(t3->view_id == VIEW_BIN_INFO);
        CHECK(app->status_msg[0] != 0);
        CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("pdf")));
    }

    CHECK(mock_vfs_put("/w37/broken.docx", kBadZipEpub, (isize)sizeof(kBadZipEpub)));
    i32 ti3b = note_app_open_path_ex(app, "/w37/broken.docx", 0, 0);
    CHECK(ti3b >= 0);
    if (ti3b >= 0) {
        NoteTab *t3b = &app->tabs[ti3b];
        CHECK(t3b->doc.is_binary == 1);
        CHECK(t3b->view_id == VIEW_BIN_INFO);
        CHECK(app->status_msg[0] != 0);
        CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("docx")));
    }

    /* 1d. Opening a normal text file clears the stale codec error status */
    static const char kOkTxt[] = "clean text\n";
    CHECK(mock_vfs_put("/w37/clean.txt", (const u8 *)kOkTxt, (isize)sizeof(kOkTxt) - 1));
    i32 ti4 = note_app_open_path_ex(app, "/w37/clean.txt", 0, 0);
    CHECK(ti4 >= 0);
    CHECK(app->status_msg[0] == 0);

    w15_app_free(app);
    mock_vfs_reset();
}

static void test_w37_instant_readonly_open(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    /* Create a chmod 444 (is_readonly = 1) file on disk BEFORE opening */
    static const char kRoBody[] = "immutable config line\n";
    const char *ro_path = "/w37/locked_444.txt";
    CHECK(mock_vfs_put_ex(ro_path, (const u8 *)kRoBody, (isize)sizeof(kRoBody) - 1, W37_RO_MTIME, 0));
    MockVfsFile *mf = mock_vfs_find(ro_path);
    CHECK(mf != 0);
    if (mf) {
        mf->is_readonly = 1;
        mf->mtime_nsec = W37_RO_NSEC;
    }

    /* Set a stale status message prior to opening to confirm clean open clears it */
    note_app_set_status(app, "Stale previous status");
    i32 ti = note_app_open_path_ex(app, ro_path, 0, 1);
    CHECK(ti >= 0);
    if (ti >= 0) {
        NoteTab *t = &app->tabs[ti];
        const NoteTabV3Ext *ext = note_tab_v3_get(t);
        /* Immediately populated on open — zero poll delay required! */
        CHECK(ext != 0);
        if (ext) {
            CHECK(ext->disk_stat_init == 1);
            CHECK(ext->disk_readonly == 1);
            CHECK(ext->disk_readonly_dismissed == 0);
            CHECK(ext->disk_size == (i64)(sizeof(kRoBody) - 1));
            CHECK(ext->disk_mtime_nsec == (i64)W37_RO_NSEC);
            CHECK(ext->disk_file_id != 0);
        }
        CHECK(app->status_msg[0] == 0);
    }

    w15_app_free(app);
    mock_vfs_reset();
}

static void test_w37_hex_mode_pill_status_and_pagedown(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    u8 *blob = (u8 *)os_mem_alloc((usize)W37_HEX_BYTES);
    CHECK(blob != 0);
    if (!blob) {
        w15_app_free(app);
        return;
    }
    for (i32 i = 0; i < W37_HEX_BYTES; ++i) {
        blob[i] = (u8)((i * W37_BYTE_MUL) & (i32)W37_HEX_MASK);
    }
    CHECK(mock_vfs_put("/w37/data.bin", blob, W37_HEX_BYTES));
    os_mem_free(blob);

    i32 ti = note_app_open_path_ex(app, "/w37/data.bin", 0, 1);
    CHECK(ti >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0 && tab->doc.is_binary == 1);
    if (!tab) {
        w15_app_free(app);
        return;
    }

    /* 1. Binary Inspector mode pill is "Binary", status bar hides lang/indent/eol */
    CHECK(note_tab_set_view(app, tab, VIEW_BIN_INFO));
    note_doc_mode_sync(tab);
    CHECK(cstr_eq(note_tab_mode_pill_label(tab), "Binary"));

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W37F_WIN_W, W37F_WIN_H, W37F_T0));
    if (fr.px) {
        w24_step(app, &fr, 0);
        CHECK(app->anchors.enc_btn.w > 0);
        CHECK(app->anchors.lang_btn.w == 0);
        CHECK(app->anchors.indent_btn.w == 0);
        CHECK(app->anchors.eol_btn.w == 0);
    }

    /* 2. Hex view mode pill is "Hex" (not "Binary"), status bar hides lang/indent/eol */
    CHECK(note_tab_set_view(app, tab, VIEW_HEX));
    note_doc_mode_sync(tab);
    CHECK(cstr_eq(note_tab_mode_pill_label(tab), "Hex"));
    if (fr.px) {
        w24_step(app, &fr, 0);
        CHECK(app->anchors.enc_btn.w > 0);
        CHECK(app->anchors.lang_btn.w == 0);
        CHECK(app->anchors.indent_btn.w == 0);
        CHECK(app->anchors.eol_btn.w == 0);
    }

    /* 3. Wheel-scroll far away from cursor (0x05), then press PageDown -> advances from scrolled viewport! */
    app->focus = FOCUS_EDITOR;
    tab->hex_sel_off = W37_SEL_COL;
    tab->hex_scroll_row = W37_SCROLL_ROW;

    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    inp.focused = 1;
    inp.visible = 1;
    inp.key_count = 1;
    inp.keys[0].key = OS_KEY_PAGE_DOWN;
    b32 redraw = 0;
    note_hex_handle_keys_pub(app, tab, &inp, &redraw);
    CHECK(redraw == 1);
    CHECK(tab->hex_scroll_row > W37_SCROLL_ROW);
    CHECK(tab->hex_sel_off == tab->hex_scroll_row * (i64)W37_HEX_COLS + (i64)W37_SEL_COL);

    /* 4. Now move cursor near end, scroll viewport back up, press PageUp -> steps UP from viewport! */
    i64 scrolled_top = tab->hex_scroll_row;
    tab->hex_sel_off = (i64)(W37_HEX_BYTES - W37_HEX_COLS + W37_SEL_COL);
    tab->hex_scroll_row = scrolled_top;
    inp.keys[0].key = OS_KEY_PAGE_UP;
    redraw = 0;
    note_hex_handle_keys_pub(app, tab, &inp, &redraw);
    CHECK(redraw == 1);
    CHECK(tab->hex_scroll_row < scrolled_top);
    CHECK(tab->hex_sel_off == tab->hex_scroll_row * (i64)W37_HEX_COLS + (i64)W37_SEL_COL);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

static void run_w37_fs_hex_tests(void) {
    test_w37_corrupt_epub_fallback();
    test_w37_instant_readonly_open();
    test_w37_hex_mode_pill_status_and_pagedown();
}
