#pragma once

#include "app/note_instances.h"
#include "app/note_tab_drag.h"

/*
 * app/test_w24.h — High-ROI Regression Unit Tests for Waves 24–25 (Pure C11).
 *
 * Covers:
 *  1. Crash Recovery Journal (.ndrec): debounce write, restore, CRC tamper rejection,
 *     journal cleanup on Save & discard
 *  2. Async Background Find (>2 MB file): literal, case-insensitive, whole-word, regex,
 *     bad-regex, and mock synchronous fallback via note_async_find_request/poll
 *  3. Multi-Cursor & Box Selection: Ctrl+D next occurrence, Ctrl+Alt+Down/Up vertical,
 *     Alt+Drag box selection, broadcast typing, N-line smart paste, UTF-8 CJK backspace,
 *     multi-cursor copy, and clear
 *  4. Code Folding: brace C, Markdown headings (with fenced-code guard), Python
 *     indentation, and XML tags (with comment/self-close guards), sync/toggle/all/reveal
 *  5. Offline Spell Check: lazy zero-alloc when disabled, NDS1 dictionary check,
 *     acronyms/camelCase/contractions/inflections, suggestions ("recieve"->"receive",
 *     "Teh"->"The"), personal dictionary persistence, local <config_dir>/dicts/ .dic files
 *  6. Project-Wide Folder Search: note_proj_search_open, query scan, glob filtering,
 *     binary skip, jump-to-hit, and Escape close
 *
 * Included by app/test_core.c. Zero libc/POSIX headers, kit scalar types only,
 * Win64 -Wstack-usage=4096 safe, 0 ASan/UBSan/LSan leaks.
 */

#include "app/note_v3_ext.h"

/* ---- Shared Headless Input & Render Helpers ---- */

typedef struct {
    u32 *px;
    i32  w;
    i32  h;
    f64  now_sec;
} W24Frame;

static b32 w24_frame_init(W24Frame *f, i32 w, i32 h, f64 now_sec) {
    mem_zero(f, sizeof(*f));
    f->px = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
    if (!f->px) return 0;
    f->w = w;
    f->h = h;
    f->now_sec = now_sec;
    return 1;
}

static void w24_frame_free(W24Frame *f) {
    if (!f) return;
    os_mem_free(f->px);
    mem_zero(f, sizeof(*f));
}

static void w24_step(NoteApp *app, W24Frame *f, const OS_Input *custom_inp) {
    OS_Input inp = {0};
    if (custom_inp) inp = *custom_inp;
    inp.win_w = f->w;
    inp.win_h = f->h;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;
    f->now_sec += 0.05;
    (void)w15_render_frame(app, f->px, f->w, f->h, &inp, f->now_sec);
}

static void w24_send_text(NoteApp *app, W24Frame *f, Str text) {
    OS_Input inp = {0};
    isize n = isize_min(text.len, (isize)OS_INPUT_TEXT_CAP);
    if (n > 0) mem_copy(inp.text_utf8, text.data, (usize)n);
    inp.text_len = n;
    w24_step(app, f, &inp);
}

static void w24_send_key(NoteApp *app, W24Frame *f, OS_Key key, u32 mods) {
    OS_Input inp = {0};
    inp.keys[0].key = key;
    inp.keys[0].mods = mods;
    inp.key_count = 1;
    w24_step(app, f, &inp);
}

static void w24_rclick_word(NoteApp *app, W24Frame *f, Str line0, isize byte_off) {
    Rect er = app->anchors.editor_rect;
    i32 x = er.x + 8 + os_text_width(OS_FONT_MONO, app->editor_font_size, str_slice(line0, 0, byte_off));
    i32 y = er.y + 6 + 8;
    OS_Input inp = {0};
    inp.mouse_x = x;
    inp.mouse_y = y;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    w24_step(app, f, &inp);
    note_app_close_popover(app, 0);
}

static b32 w24_sugs_contain(const NoteAppV3State *v3, const char *want) {
    if (!v3 || !v3->ctx_has_spell) return 0;
    for (i32 i = 0; i < v3->ctx_spell_sug_count && i < NOTE_SPELL_MAX_SUGS; ++i) {
        if (cstr_eq(v3->ctx_spell_sugs[i], want)) return 1;
    }
    return 0;
}

static b32 w24_fold_has_region(const NoteTab *tab, i64 start_line, i64 end_line) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || !ext->fold.regions) return 0;
    for (i32 i = 0; i < ext->fold.count; ++i) {
        if (ext->fold.regions[i].start_line == start_line &&
            ext->fold.regions[i].end_line == end_line) {
            return 1;
        }
    }
    return 0;
}

/* ---- 1. Crash Recovery Journal (.ndrec) ---- */

static void test_w24_crash_recovery(void) {
    mock_vfs_reset();
    g_mock_unix_time = 1767100000;
    g_mock_now_sec = 100.0;

    static const char kDiskText[] = "original disk line\nsecond line\n";
    static const char kUnsaved1[] = "UNSAVED: original disk line\nsecond line\n";
    static const char kUnsaved2[] = "UNSAVED: original disk line\nsecond line\n+more";
    CHECK(mock_vfs_put("/work/draft.txt", (const u8 *)kDiskText, (isize)sizeof(kDiskText) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    i32 tidx = note_app_open_path(app, "/work/draft.txt", 0);
    CHECK(tidx >= 0);
    NoteTab *tab = &app->tabs[tidx];
    CHECK(doc_equals(&tab->doc, kDiskText));
    CHECK(tab->doc.dirty == 0);

    /* Clean tab must NOT write a journal */
    note_recovery_poll(app, 10.0);
    const NoteTabV3Ext *ext0 = note_tab_v3_get(tab);
    CHECK(!ext0 || ext0->recovery_path[0] == 0);

    /* Make dirty edit and flush journal via note_recovery_poll */
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(doc_insert_text(&tab->doc, STR("UNSAVED: "), 10.0, 0));
    CHECK(tab->doc.dirty == 1);
    CHECK(doc_equals(&tab->doc, kUnsaved1));
    note_recovery_poll(app, 10.0);

    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    CHECK(ext != 0 && ext->recovery_path[0] != 0);
    CHECK(ext && mock_vfs_exists(ext->recovery_path));

    ArenaTemp sc = scratch_begin(0, 0);
    char *rec_path = arena_push_raw(sc.arena, char, PATH_CAP);
    rec_path[0] = 0;
    if (ext) cstr_copy_cstr(rec_path, PATH_CAP, ext->recovery_path);

    /* Debounce check: <3s skips write, >=3s updates journal */
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    CHECK(doc_insert_text(&tab->doc, STR("+more"), 11.0, 0));
    CHECK(doc_equals(&tab->doc, kUnsaved2));
    u64 gen_after = tab->doc.edit_gen;
    note_recovery_poll(app, 11.5);
    CHECK(ext && ext->last_rec_gen != gen_after);
    note_recovery_poll(app, 14.0);
    CHECK(ext && ext->last_rec_gen == gen_after);

    /* Simulate crash (shutdown without saving) and reopen */
    w15_app_free(app);
    CHECK(mock_vfs_exists(rec_path));

    /* Direct note_recovery_try_restore verification on a cleanly opened disk buffer */
    NoteApp *app2 = w15_app_new();
    CHECK(app2 != 0);
    if (app2) {
        NoteTab *t2 = &app2->tabs[0];
        t2->is_scratch = 0;
        cstr_copy_cstr(t2->path, (isize)sizeof(t2->path), "/work/draft.txt");
        char err[ERR_CAP];
        CHECK(doc_open_file(&t2->doc, "/work/draft.txt", err, ERR_CAP));
        CHECK(doc_equals(&t2->doc, kDiskText));
        CHECK(note_recovery_try_restore(app2, t2) == 1);
        CHECK(doc_equals(&t2->doc, kUnsaved2));
        CHECK(t2->doc.dirty == 1);
        CHECK(t2->doc.cursor == (i64)((isize)sizeof(kUnsaved2) - 1));
        const NoteTabV3Ext *e2 = note_tab_v3_get(t2);
        CHECK(e2 != 0 && e2->recovery_active == 1);
        w15_app_free(app2);
    }

    /* Snapshot valid .ndrec bytes before CRC tamper test */
    u8 *saved_rec = 0;
    isize saved_rec_len = 0;
    CHECK(os_fs_read_file(rec_path, 65536, &saved_rec, &saved_rec_len) && saved_rec && saved_rec_len > 40);

    /* CRC tamper rejection: flip one payload byte in .ndrec and verify rejection */
    MockVfsFile *rec_f = mock_vfs_find(rec_path);
    CHECK(rec_f != 0 && rec_f->len > 40);
    if (rec_f && rec_f->len > 40) {
        rec_f->data[rec_f->len - 1] = (u8)(rec_f->data[rec_f->len - 1] ^ 0xFFu);
    }
    NoteApp *app3 = w15_app_new();
    CHECK(app3 != 0);
    if (app3) {
        i32 i3 = note_app_open_path(app3, "/work/draft.txt", 0);
        CHECK(i3 >= 0);
        NoteTab *t3 = &app3->tabs[i3];
        CHECK(note_recovery_try_restore(app3, t3) == 0);
        CHECK(doc_equals(&t3->doc, kDiskText));
        const NoteTabV3Ext *e3 = note_tab_v3_get(t3);
        CHECK(!e3 || e3->recovery_active == 0);
        w15_app_free(app3);
    }

    /* Restore valid .ndrec, reopen via note_app_open_path (auto-restore), then Save deletes .ndrec */
    if (saved_rec && saved_rec_len > 0) {
        CHECK(mock_vfs_put(rec_path, saved_rec, saved_rec_len));
        os_mem_free(saved_rec);
    }
    NoteApp *app4 = w15_app_new();
    CHECK(app4 != 0);
    if (app4) {
        i32 i4 = note_app_open_path(app4, "/work/draft.txt", 0);
        CHECK(i4 >= 0);
        NoteTab *t4 = &app4->tabs[i4];
        CHECK(doc_equals(&t4->doc, kUnsaved2));
        const NoteTabV3Ext *e4 = note_tab_v3_get(t4);
        CHECK(e4 != 0 && e4->recovery_active == 1);

        CHECK(note_app_save_tab(app4, i4, 0));
        CHECK(!mock_vfs_exists(rec_path));
        CHECK(e4->recovery_active == 0);
        CHECK(vfs_equals("/work/draft.txt", (const u8 *)kUnsaved2, (isize)sizeof(kUnsaved2) - 1));

        /* Also verify explicit note_recovery_clear_tab removes a freshly written journal */
        CHECK(doc_insert_text(&t4->doc, STR("!"), 105.0, 0));
        note_recovery_poll(app4, 110.0);
        CHECK(mock_vfs_exists(rec_path));
        note_recovery_clear_tab(app4, t4);
        CHECK(!mock_vfs_exists(rec_path));
        w15_app_free(app4);
    }

    scratch_end(sc);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 2. Async Background Find (> 2 MB File, Sync Mock Fallback) ---- */

static void test_w24_async_find(void) {
    mock_vfs_reset();

    const isize total_sz = 2049 * 1024; /* >2 MiB (NAF_LARGE_FILE_BYTES) */
    u8 *big = (u8 *)os_mem_alloc((usize)total_sz);
    CHECK(big != 0);
    if (!big) return;

    mem_set(big, 'z', (usize)total_sz);
    for (isize i = 63; i < total_sz; i += 64) big[i] = '\n';

    /* Plant 7 standalone uppercase, 1 embedded uppercase, and 2 standalone lowercase */
    static const isize kUpOffs[7] = {
        4, 256 * 1024 + 8, 700 * 1024 + 4, 1024 * 1024 + 12,
        1400 * 1024 + 4, 1800 * 1024 + 10, 2048 * 1024 + 6,
    };
    Str needle_up = STR("WAVE24_FIND");
    Str needle_lo = STR("wave24_find");
    for (isize k = 0; k < countof(kUpOffs); ++k) {
        isize o = kUpOffs[k];
        big[o - 1] = ' ';
        mem_copy(big + o, needle_up.data, (usize)needle_up.len);
        big[o + needle_up.len] = ' ';
    }
    isize emb = 1600 * 1024 + 10;
    big[emb - 1] = 'q';
    mem_copy(big + emb, needle_up.data, (usize)needle_up.len);
    big[emb + needle_up.len] = 'q';

    static const isize kLoOffs[2] = { 512 * 1024 + 8, 1950 * 1024 + 8 };
    for (isize k = 0; k < countof(kLoOffs); ++k) {
        isize o = kLoOffs[k];
        big[o - 1] = ' ';
        mem_copy(big + o, needle_lo.data, (usize)needle_lo.len);
        big[o + needle_lo.len] = ' ';
    }

    CHECK(mock_vfs_put("/work/large25mb.log", big, total_sz));
    os_mem_free(big);

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    i32 tidx = note_app_open_path(app, "/work/large25mb.log", 0);
    CHECK(tidx >= 0);
    NoteTab *tab = &app->tabs[tidx];
    CHECK(tab->doc.total_bytes == (i64)total_sz);

    /* Case-sensitive literal (8), whole-word (7), case-insensitive (10) on >2 MiB file */
    note_async_find_request(app, tab, needle_up, 1, 0, 0);
    CHECK(note_async_find_poll(app) == 1 && app->find_match_count == 8);
    CHECK(app->find_count_capped == 0 && app->find_regex_err == 0 && note_async_find_is_busy(app) == 0);
    note_async_find_request(app, tab, needle_up, 1, 1, 0);
    CHECK(note_async_find_poll(app) == 1 && app->find_match_count == 7);
    note_async_find_request(app, tab, needle_up, 0, 0, 0);
    CHECK(note_async_find_poll(app) == 1 && app->find_match_count == 10);

    /* Regex mode + bad-regex checks on compact buffer (avoids 40k-line ASan regex scan) */
    static const char kReBuf[] =
        " WAVE24_FIND \n WAVE24_FIND \n WAVE24_FIND \n WAVE24_FIND \n"
        " WAVE24_FIND \n WAVE24_FIND \n WAVE24_FIND \nqWAVE24_FINDq\n wave24_find \n";
    doc_set_text_mem(&tab->doc, STR(kReBuf));
    note_async_find_request(app, tab, STR("WAVE24_[A-Z]+"), 1, 0, 1);
    CHECK(note_async_find_poll(app) == 1 && app->find_match_count == 8 && app->find_regex_err == 0);
    note_async_find_request(app, tab, STR("[unclosed"), 1, 0, 1);
    CHECK(note_async_find_poll(app) == 1 && app->find_regex_err == 1 && app->find_match_count == 0);
    note_async_find_request(app, tab, STR_EMPTY, 0, 0, 0);
    CHECK(app->find_match_count == 0 && app->find_regex_err == 0);

    w15_app_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 3. Multi-Cursor & Box Selection ---- */

static void test_w24_multicursor(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, 960, 640, 20.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    NoteTab *tab = note_app_active_tab(app);
    app->focus = FOCUS_EDITOR;
    app->word_wrap = 0;

    /* Ctrl+D (note_mc_add_next_occurrence) + broadcast insert + single-group undo */
    doc_set_text_mem(&tab->doc, STR("foo bar foo baz foo"));
    doc_move_cursor(&tab->doc, 0, 0);
    w24_step(app, &fr, 0);

    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 1);
    CHECK(tab->doc.has_sel == 1 && tab->doc.sel_anchor == 0 && tab->doc.cursor == 3);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 2);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 3);
    CHECK(note_mc_add_next_occurrence(app, tab) == 0);

    w24_send_text(app, &fr, STR("QUX"));
    CHECK(doc_equals(&tab->doc, "QUX bar QUX baz QUX"));
    CHECK(note_mc_count(tab) == 3);
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "foo bar foo baz foo"));
    note_mc_clear(tab);
    CHECK(note_mc_count(tab) == 1);

    /* N-line smart paste across 3 cursors */
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    os_clipboard_set(STR("one\ntwo\nthree"));
    w24_send_key(app, &fr, OS_KEY_V, OS_MOD_CTRL);
    CHECK(doc_equals(&tab->doc, "one bar two baz three"));
    note_mc_clear(tab);

    /* Ctrl+Alt+Down / Up (note_mc_add_vertical) */
    doc_set_text_mem(&tab->doc, STR("aaa\nbbb\nccc"));
    doc_move_cursor(&tab->doc, 2, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_add_vertical(app, tab, 1) == 0);
    CHECK(note_mc_count(tab) == 3);
    w24_send_text(app, &fr, STR("!"));
    CHECK(doc_equals(&tab->doc, "aa!a\nbb!b\ncc!c"));
    note_mc_clear(tab);

    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    CHECK(note_mc_add_vertical(app, tab, -1) == 1);
    CHECK(note_mc_count(tab) == 2);
    note_mc_clear(tab);

    /* Alt+Drag box selection (note_mc_set_box_sel) + note_mc_copy + replace */
    doc_set_text_mem(&tab->doc, STR("012345\nabcdef\nABCDEF"));
    note_mc_set_box_sel(app, tab, 0, 1, 2, 4);
    CHECK(note_mc_count(tab) == 3);
    g_mock_clipboard[0] = 0;
    w24_send_key(app, &fr, OS_KEY_C, OS_MOD_CTRL);
    CHECK(cstr_eq(g_mock_clipboard, "123\nbcd\nBCD"));
    w24_send_text(app, &fr, STR("X"));
    CHECK(doc_equals(&tab->doc, "0X45\naXef\nAXEF"));
    note_mc_clear(tab);

    /* UTF-8 CJK backspace across 3 vertical cursors */
    doc_set_text_mem(&tab->doc, STR("a\xE6\x97\xA5\xE6\x9C\xAC\nb\xE6\x97\xA5\xE6\x9C\xAC\nc\xE6\x97\xA5\xE6\x9C\xAC"));
    doc_move_cursor(&tab->doc, 7, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 3);
    w24_send_key(app, &fr, OS_KEY_BACKSPACE, 0);
    CHECK(doc_equals(&tab->doc, "a\xE6\x97\xA5\nb\xE6\x97\xA5\nc\xE6\x97\xA5"));

    /* Escape clears secondary cursors */
    w24_send_key(app, &fr, OS_KEY_ESCAPE, 0);
    CHECK(note_mc_count(tab) == 1);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 4. Code Folding (C, Markdown, Python, XML) ---- */

static void test_w24_code_folding(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    NoteTab *tab = note_app_active_tab(app);

    /* 4a. Brace C file with comments/strings containing braces */
    static const char kC[] =
        "/* { ignore comment } */\n"
        "int foo(int x) {\n"
        "    const char *s = \"{ ignore }\";\n"
        "    if (x > 0) {\n"
        "        return x;\n"
        "    }\n"
        "    return 0;\n"
        "}\n";
    tab->lang = SYN_LANG_C;
    doc_set_text_mem(&tab->doc, STR(kC));
    note_fold_all(app, tab, 0); /* syncs regions */
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    CHECK(ext != 0 && ext->fold.count == 2);
    CHECK(w24_fold_has_region(tab, 1, 7));
    CHECK(w24_fold_has_region(tab, 3, 5));

    /* Toggle inner fold at line 3 */
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, 3), 0);
    note_fold_toggle_cur(app, tab);
    CHECK(note_fold_line_is_hidden(tab, 3) == 0);
    CHECK(note_fold_line_is_hidden(tab, 4) == 1);
    CHECK(note_fold_line_is_hidden(tab, 5) == 1);
    CHECK(note_fold_line_is_hidden(tab, 6) == 0);
    note_fold_toggle_cur(app, tab);
    CHECK(note_fold_line_is_hidden(tab, 4) == 0);

    /* Fold all -> reveal nested line 4 unfolds both outer & inner */
    note_fold_all(app, tab, 1);
    CHECK(note_fold_line_is_hidden(tab, 2) == 1);
    CHECK(note_fold_line_is_hidden(tab, 4) == 1);
    CHECK(note_fold_line_is_hidden(tab, 7) == 1);
    note_fold_reveal_line(tab, 4);
    CHECK(note_fold_line_is_hidden(tab, 4) == 0);
    CHECK(note_fold_line_is_hidden(tab, 2) == 0);
    note_fold_all(app, tab, 0);
    CHECK(ext->fold.any_collapsed == 0);

    /* 4b. Markdown headings (fenced code block '#' ignored) */
    static const char kMd[] =
        "# Title\n"
        "intro\n"
        "## Sub\n"
        "```\n"
        "# not a heading\n"
        "```\n"
        "# Second\n"
        "tail\n";
    tab->lang = SYN_LANG_MARKDOWN;
    doc_set_text_mem(&tab->doc, STR(kMd));
    note_fold_all(app, tab, 0);
    CHECK(ext->fold.count == 3);
    CHECK(w24_fold_has_region(tab, 0, 5));
    CHECK(w24_fold_has_region(tab, 2, 5));
    CHECK(w24_fold_has_region(tab, 6, 8));
    note_fold_all(app, tab, 1);
    CHECK(note_fold_line_is_hidden(tab, 1) == 1);
    CHECK(note_fold_line_is_hidden(tab, 4) == 1);
    CHECK(note_fold_line_is_hidden(tab, 7) == 1);
    note_fold_reveal_line(tab, 4);
    CHECK(note_fold_line_is_hidden(tab, 4) == 0);
    note_fold_all(app, tab, 0);

    /* 4c. Python indentation */
    static const char kPy[] =
        "def compute(n):\n"
        "    if n > 0:\n"
        "        return n * 2\n"
        "    return 0\n"
        "\n"
        "def idle():\n"
        "    pass\n";
    tab->lang = SYN_LANG_PYTHON;
    doc_set_text_mem(&tab->doc, STR(kPy));
    note_fold_all(app, tab, 0);
    CHECK(w24_fold_has_region(tab, 0, 3));
    CHECK(w24_fold_has_region(tab, 1, 2));
    CHECK(w24_fold_has_region(tab, 5, 6));
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, 0), 0);
    note_fold_toggle_cur(app, tab);
    CHECK(note_fold_line_is_hidden(tab, 1) == 1);
    CHECK(note_fold_line_is_hidden(tab, 3) == 1);
    CHECK(note_fold_line_is_hidden(tab, 5) == 0);
    note_fold_all(app, tab, 0);

    /* 4d. XML tags (comments, single-line & self-closing tags ignored) */
    static const char kXml[] =
        "<root>\n"
        "  <!-- <ignored>\n"
        "  -->\n"
        "  <item id=\"1\">\n"
        "    <name>ok</name>\n"
        "    <empty/>\n"
        "  </item>\n"
        "</root>\n";
    tab->lang = SYN_LANG_XML;
    doc_set_text_mem(&tab->doc, STR(kXml));
    note_fold_all(app, tab, 0);
    CHECK(ext->fold.count == 2);
    CHECK(w24_fold_has_region(tab, 0, 7));
    CHECK(w24_fold_has_region(tab, 3, 6));
    note_fold_all(app, tab, 1);
    CHECK(note_fold_line_is_hidden(tab, 4) == 1);
    CHECK(note_fold_line_is_hidden(tab, 6) == 1);
    note_fold_reveal_line(tab, 4);
    CHECK(note_fold_line_is_hidden(tab, 4) == 0);
    note_fold_all(app, tab, 0);

    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 5. Offline Spell Check ---- */

static void test_w24_spell_check(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, 1280, 640, 30.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    NoteTab *tab = note_app_active_tab(app);
    tab->lang = SYN_LANG_PLAIN;
    tab->doc_mode = NOTE_MODE_PLAIN;
    app->show_line_numbers = 0;
    app->word_wrap = 0;
    app->wide_margin = NOTE_MARGIN_OFF;

    static const char kLine1[] = "hello helooo JSON camelCase don't running recieve Teh quuxnotedesk";
    Str s1 = STR(kLine1);
    doc_set_text_mem(&tab->doc, s1);

    /* Lazy zero-alloc when disabled */
    app->spell_check = 0;
    w24_step(app, &fr, 0);
    w24_rclick_word(app, &fr, s1, 8); /* "helooo" */
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(!v3 || v3->spell == 0);

    /* Enable spell check -> lazily decompresses built-in NDS1 English dictionary */
    note_spell_toggle(app);
    CHECK(app->spell_check == 1);
    w24_step(app, &fr, 0);
    v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->spell != 0);

    /* Valid words: "hello", "JSON", "camelCase", "don't", "running" */
    w24_rclick_word(app, &fr, s1, 2);  /* hello */
    CHECK(v3->ctx_has_spell == 0);
    w24_rclick_word(app, &fr, s1, 15); /* JSON */
    CHECK(v3->ctx_has_spell == 0);
    w24_rclick_word(app, &fr, s1, 22); /* camelCase */
    CHECK(v3->ctx_has_spell == 0);
    w24_rclick_word(app, &fr, s1, 30); /* don't */
    CHECK(v3->ctx_has_spell == 0);
    w24_rclick_word(app, &fr, s1, 37); /* running */
    CHECK(v3->ctx_has_spell == 0);

    /* Invalid word + suggestions */
    w24_rclick_word(app, &fr, s1, 8);  /* helooo */
    CHECK(v3->ctx_has_spell == 1 && cstr_eq(v3->ctx_spell_word, "helooo"));

    w24_rclick_word(app, &fr, s1, 45); /* recieve -> receive */
    CHECK(v3->ctx_has_spell == 1 && cstr_eq(v3->ctx_spell_word, "recieve"));
    CHECK(w24_sugs_contain(v3, "receive"));

    w24_rclick_word(app, &fr, s1, 51); /* Teh -> The (capitalization preserved) */
    CHECK(v3->ctx_has_spell == 1 && cstr_eq(v3->ctx_spell_word, "Teh"));
    CHECK(w24_sugs_contain(v3, "The"));

    /* Personal dictionary persistence via note_spell_add_personal */
    w24_rclick_word(app, &fr, s1, 58); /* quuxnotedesk */
    CHECK(v3->ctx_has_spell == 1);
    note_spell_add_personal(app, STR("quuxnotedesk"));
    CHECK(mock_vfs_exists("/mock/config/dictionary.txt"));
    w24_rclick_word(app, &fr, s1, 58);
    CHECK(v3->ctx_has_spell == 0);
    w15_app_free(app);

    /* Reload fresh app with local Hunspell .dic in <config_dir>/dicts/ + saved dictionary.txt */
    static const char kCustomDic[] = "2\n# custom tech terms\nzorgblat/SM\nfrabjous/D\n";
    CHECK(mock_vfs_put("/mock/config/dicts/tech.dic", (const u8 *)kCustomDic,
                       (isize)sizeof(kCustomDic) - 1));

    NoteApp *app2 = w15_app_new();
    CHECK(app2 != 0);
    if (app2) {
        NoteTab *t2 = note_app_active_tab(app2);
        t2->lang = SYN_LANG_PLAIN;
        t2->doc_mode = NOTE_MODE_PLAIN;
        app2->show_line_numbers = 0;
        app2->word_wrap = 0;
        app2->wide_margin = NOTE_MARGIN_OFF;
        app2->spell_check = 1;

        static const char kLine2[] = "quuxnotedesk zorgblat frabjous unknownxyz";
        Str s2 = STR(kLine2);
        doc_set_text_mem(&t2->doc, s2);
        w24_step(app2, &fr, 0);
        const NoteAppV3State *v3b = note_app_v3_get(app2);
        CHECK(v3b != 0 && v3b->spell != 0);

        w24_rclick_word(app2, &fr, s2, 4);  /* quuxnotedesk (from dictionary.txt) */
        CHECK(v3b->ctx_has_spell == 0);
        w24_rclick_word(app2, &fr, s2, 16); /* zorgblat (from tech.dic) */
        CHECK(v3b->ctx_has_spell == 0);
        w24_rclick_word(app2, &fr, s2, 25); /* frabjous (from tech.dic) */
        CHECK(v3b->ctx_has_spell == 0);
        w24_rclick_word(app2, &fr, s2, 35); /* unknownxyz (still misspelled) */
        CHECK(v3b->ctx_has_spell == 1);

        /* Session ignore suppresses unknownxyz */
        note_spell_ignore_session(app2, STR("unknownxyz"));
        w24_rclick_word(app2, &fr, s2, 35);
        CHECK(v3b->ctx_has_spell == 0);
        w15_app_free(app2);
    }

    w24_frame_free(&fr);
    mock_vfs_reset();
}

/* ---- 6. Project-Wide Folder Search ---- */

static void test_w24_proj_search(void) {
    mock_vfs_reset();

    static const char kCFile[] = "int a = 1;\n// MAGIC_TOKEN in c file\n";
    static const char kMdFile[] = "# Doc\nFound MAGIC_TOKEN in markdown\n";
    static const char kTxtFile[] = "nothing relevant here\n";
    static const u8 kBinFile[] = { 'P', 'K', 0u, 1u, 'M', 'A', 'G', 'I', 'C', '_', 'T', 'O', 'K', 'E', 'N' };

    CHECK(mock_vfs_put("/proj/alpha.c", (const u8 *)kCFile, (isize)sizeof(kCFile) - 1));
    CHECK(mock_vfs_put("/proj/notes.md", (const u8 *)kMdFile, (isize)sizeof(kMdFile) - 1));
    CHECK(mock_vfs_put("/proj/readme.txt", (const u8 *)kTxtFile, (isize)sizeof(kTxtFile) - 1));
    CHECK(mock_vfs_put("/proj/blob.bin", kBinFile, (isize)sizeof(kBinFile)));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, 1024, 640, 40.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    /* Open /proj/readme.txt so folder search resolves root_dir = "/proj" */
    i32 ridx = note_app_open_path(app, "/proj/readme.txt", 0);
    CHECK(ridx >= 0);
    w24_step(app, &fr, 0);

    note_proj_search_open(app);
    CHECK(app->show_search_panel == 1);
    CHECK(app->focus == FOCUS_SEARCH_PANEL);

    /* Query MAGIC_TOKEN -> sync mock scan finds hits and poll reports dirty_ui */
    w24_send_text(app, &fr, STR("MAGIC_TOKEN"));
    CHECK(note_proj_search_poll(app) == 1);

    /* Tab to glob filter and restrict to *.md -> Enter jumps directly to /proj/notes.md */
    w24_send_key(app, &fr, OS_KEY_TAB, 0);
    w24_send_text(app, &fr, STR("*.md"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    NoteTab *act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/proj/notes.md"));
    i64 slo = 0;
    i64 shi = 0;
    CHECK(act && doc_sel_range(&act->doc, &slo, &shi) && (shi - slo) == 11);

    /* Reopen folder search (prefills selected MAGIC_TOKEN), filter *.c -> jumps to /proj/alpha.c */
    note_proj_search_open(app);
    w24_send_key(app, &fr, OS_KEY_TAB, 0);
    w24_send_text(app, &fr, STR("*.c"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/proj/alpha.c"));
    CHECK(act && doc_sel_range(&act->doc, &slo, &shi) && (shi - slo) == 11);

    /* Binary file must be skipped even when glob matches *.bin */
    note_proj_search_open(app);
    w24_send_key(app, &fr, OS_KEY_TAB, 0);
    w24_send_text(app, &fr, STR("*.bin"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/proj/alpha.c"));
    CHECK(app->focus == FOCUS_SEARCH_PANEL);

    /* Escape closes docked Folder Search panel */
    w24_send_key(app, &fr, OS_KEY_ESCAPE, 0);
    CHECK(app->show_search_panel == 0);
    CHECK(app->focus == FOCUS_EDITOR);

    w24_frame_free(&fr);
    w15_app_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_w24_sidebar_width_config(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    app->no_config = 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    if (v3) {
        v3->dir_browser_resize.width_dp = 336.0f;
        v3->outline_resize.width_dp = 264.0f;
        v3->vis_preview_split.ratio = 0.62f;
    }
    CHECK(note_app_save_config(app));
    w15_app_free(app);

    NoteApp *app2 = w15_app_new();
    app2->no_config = 0;
    note_app_load_config(app2);
    const NoteAppV3State *v3_2 = note_app_v3_get(app2);
    CHECK(v3_2 != 0);
    if (v3_2) {
        CHECK(f32_abs(v3_2->dir_browser_resize.width_dp - 336.0f) < 0.2f);
        CHECK(f32_abs(v3_2->outline_resize.width_dp - 264.0f) < 0.2f);
        CHECK(f32_abs(v3_2->vis_preview_split.ratio - 0.62f) < 0.01f);
    }
    /* Clamping check for out-of-range manual INI edits */
    CHECK(note_v3_ini_apply_kv(app2, STR("dir_browser_width"), STR("9999")));
    CHECK(note_v3_ini_apply_kv(app2, STR("outline_width"), STR("12")));
    CHECK(note_v3_ini_apply_kv(app2, STR("vis_split_ratio"), STR("0.99")));
    v3_2 = note_app_v3_get(app2);
    if (v3_2) {
        CHECK(f32_abs(v3_2->dir_browser_resize.width_dp - (f32)NOTE_SIDEBAR_W_MAX) < 0.2f);
        CHECK(f32_abs(v3_2->outline_resize.width_dp - (f32)NOTE_SIDEBAR_W_MIN) < 0.2f);
        CHECK(f32_abs(v3_2->vis_preview_split.ratio - NOTE_VIS_SPLIT_MAX_R) < 0.01f);
    }
    w15_app_free(app2);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_w24_obj_many_numbers(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    SynSpan *spans = arena_push(sc.arena, SynSpan, 128);

    Str face_line = STR("f 1/1/1 2/2/2 3/3/3 4/4/4 5/5/5 6/6/6\n");
    i32 n1 = syn_tokenize_ex(face_line, SYN_LANG_OBJ, (NoteSynState){0}, spans, 128);
    i32 num_cnt1 = 0;
    for (i32 i = 0; i < n1; ++i) {
        if (spans[i].kind == SYN_NUMBER) num_cnt1++;
    }
    CHECK(num_cnt1 == 18);

    Str vert_line = STR("v 1.0 2.0 3.0 4.0 5.0 6.0 7.0 8.0 9.0 10.0 11.0 12.0 13.0 14.0\n");
    i32 n2 = syn_tokenize_ex(vert_line, SYN_LANG_OBJ, (NoteSynState){0}, spans, 128);
    i32 num_cnt2 = 0;
    for (i32 i = 0; i < n2; ++i) {
        if (spans[i].kind == SYN_NUMBER) num_cnt2++;
    }
    CHECK(num_cnt2 == 14);
    scratch_end(sc);
}

static void test_w24_codec_probe_preview_safe(void) {
    mock_vfs_reset();
    static const char kRtf[] = "{\\rtf1\\ansi Hello from RTF preview!\\par Second line.\\par}";
    (void)os_fs_write_file_atomic("/mock/recent_test.rtf", (const u8 *)kRtf, (isize)sizeof(kRtf) - 1);
    i64 lines = 0;
    b32 approx = 0;
    b32 is_bin = 0;
    char prev[NOTE_PREVIEW_BUF_CAP];
    mem_zero(prev, sizeof(prev));
    CHECK(note_codec_probe_preview("/mock/recent_test.rtf", &lines, &approx, &is_bin, prev, (isize)sizeof(prev)));
    CHECK(!is_bin && lines >= 1);
    CHECK(str_contains_nocase(str_from_cstr(prev), STR("Hello")));
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_w24_unified_scroll_contract(void) {
    /* Unified base/base_scroll.h contract: scroll_y > 0 = down (+), scroll_y < 0 = up (-) */
    CHECK(ui_wheel_step_rows(1.0f, 3.0f, 1.0f) == 3);
    CHECK(ui_wheel_step_rows(-1.0f, 3.0f, 1.0f) == -3);
    CHECK(ui_wheel_step_rows(0.1f, 3.0f, 1.0f) == 1);
    CHECK(ui_wheel_step_rows(-0.1f, 3.0f, 1.0f) == -1);
    CHECK(ui_wheel_step_rows(0.0f, 3.0f, 1.0f) == 0);

    OS_Input inp = {0};
    inp.scroll_y = 2.0f;
    i64 row = 0;
    CHECK(ui_wheel_scroll_i64(&row, 100, &inp, 3.0f, 1.0f) && row == 6);
    inp.scroll_y = -1.0f;
    CHECK(ui_wheel_scroll_i64(&row, 100, &inp, 3.0f, 1.0f) && row == 3);
    CHECK(ui_wheel_zoom_step(&inp) == 1);
    inp.scroll_y = 1.0f;
    CHECK(ui_wheel_zoom_step(&inp) == -1);

    ScrollState sc = {0};
    Rect box = rect_make(0, 0, 200, 200);
    inp.mouse_x = 50;
    inp.mouse_y = 50;
    inp.scroll_y = 1.0f;
    b32 anim = 0;
    b32 redraw = 0;
    CHECK(ui_scroll_wheel_step(&sc, &inp, box, 500.0f, 96.0f, 1.0f, 0.016f, 0, 1, &anim, &redraw));
    CHECK(redraw == 1 && f32_abs(sc.cur_y - 96.0f) < 0.5f && f32_abs(sc.target_y - 96.0f) < 0.5f);
    inp.scroll_y = -2.0f;
    CHECK(ui_scroll_wheel_step(&sc, &inp, box, 500.0f, 96.0f, 1.0f, 0.016f, 0, 1, &anim, &redraw));
    CHECK(sc.cur_y == 0.0f && sc.target_y == 0.0f && sc.vel_y == 0.0f);

    /* HTML <pre><code class="cpp hljs "> must preserve C++ fence tag for syntax highlighting */
    ArenaTemp sc_a = scratch_begin(0, 0);
    Str md_out = STR_EMPTY;
    CHECK(note_html_to_markdown(sc_a.arena,
                                STR("<pre><code class=\"cpp hljs \">float Clamp(float v);</code></pre>"),
                                &md_out));
    CHECK(str_contains_nocase(md_out, STR("```cpp\n")));
    scratch_end(sc_a);
}

static void test_w24_update_restart_safety(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    app->no_config = 0;
    cstr_copy_cstr(app->cache_dir, PATH_CAP, "/mock/cache");

    /* 1. Dead PID inst_*.ini must be pruned immediately without any IPC connect attempt */
    static const char kDeadInst[] = "pid=7777\nipc=\\\\.\\pipe\\notedesk_agent\nprimary=1\n";
    (void)os_fs_write_file_atomic("/mock/cache/instances/inst_7777.ini",
                                  (const u8 *)kDeadInst, (isize)sizeof(kDeadInst) - 1);
    g_mock_alive_pid = 0u;
    g_mock_ipc_connect_calls = 0;
    CHECK(note_instances_prepare_update_restart(app, 0, 0, 0) == 0);
    CHECK(g_mock_ipc_connect_calls == 0);
    CHECK(!os_fs_stat("/mock/cache/instances/inst_7777.ini", 0, 0, 0));

    /* 2. Even if another PID is alive, never connect to our own active IPC endpoint (no self-deadlock) */
    static const char kSelfEpInst[] = "pid=9999\nipc=\\\\.\\pipe\\notedesk_agent\nprimary=1\n";
    (void)os_fs_write_file_atomic("/mock/cache/instances/inst_9999.ini",
                                  (const u8 *)kSelfEpInst, (isize)sizeof(kSelfEpInst) - 1);
    app->agent_ipc_active = 1;
    cstr_copy_cstr(app->agent_ipc.endpoint, PATH_CAP, "\\\\.\\pipe\\notedesk_agent");
    g_mock_alive_pid = 9999u;
    g_mock_ipc_connect_calls = 0;
    CHECK(note_instances_prepare_update_restart(app, 0, 0, 0) == 0);
    CHECK(g_mock_ipc_connect_calls == 0);
    g_mock_alive_pid = 0u;

    /* 3. Session binary cache preserves VIEW_VISUAL_PREVIEW for .obj tabs across restart */
    static const char kObj[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    (void)os_fs_write_file_atomic("/mock/cube.obj", (const u8 *)kObj, (isize)sizeof(kObj) - 1);
    i32 oi = note_app_open_path_ex(app, "/mock/cube.obj", 0, 0);
    CHECK(oi >= 0 && app->tabs[oi].view_id == VIEW_VISUAL_PREVIEW);
    CHECK(note_bincache_save_session(app));
    w15_app_free(app);

    NoteApp *app2 = w15_app_new();
    app2->no_config = 0;
    cstr_copy_cstr(app2->cache_dir, PATH_CAP, "/mock/cache");
    CHECK(note_bincache_load_session(app2));
    b32 found_obj_vis = 0;
    for (i32 i = 0; i < app2->tab_count; ++i) {
        if (cstr_eq(app2->tabs[i].path, "/mock/cube.obj") &&
            app2->tabs[i].view_id == VIEW_VISUAL_PREVIEW) {
            found_obj_vis = 1;
        }
    }
    CHECK(found_obj_vis);
    w15_app_free(app2);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_w24_tab_xfer_and_single_inst(void) {
    mock_vfs_reset();
    g_mock_focus_calls = 0;
    static const char kCleanC[] = "int main(void) {\n    return 0;\n}\n";
    static const char kDirtyC[] = "int main(void) {\n    return 42;\n}\n";
    CHECK(mock_vfs_put("/work/xfer.c", (const u8 *)kCleanC, (isize)sizeof(kCleanC) - 1));
    CHECK(mock_vfs_put("/work/cli_open.txt", (const u8 *)"from cli\n", 9));
    NoteApp *src = w15_app_new();
    NoteApp *dst = w15_app_new();
    if (!src || !dst) return;
    cstr_copy_cstr(src->cache_dir, PATH_CAP, "/mock/cache");
    cstr_copy_cstr(dst->cache_dir, PATH_CAP, "/mock/cache");
    ArenaTemp sc = scratch_begin(0, 0);
    char *xp = arena_push(sc.arena, char, PATH_CAP);
    char *rbuf = arena_push_raw(sc.arena, char, NTD_IPC_REPLY_CAP);
    /* 1. Clean real file .ndtab round-trip */
    i32 ci = note_app_open_path_ex(src, "/work/xfer.c", 0, 0);
    NoteTab *st = &src->tabs[ci];
    st->lang = SYN_LANG_C;
    st->lang_manual = 1;
    st->hex_mode = 1;
    note_tab_sync_view_id(st);
    st->doc.cursor = 17;
    st->top_line = 1;
    CHECK(ci >= 0 && note_tab_xfer_write(src, st, xp, PATH_CAP) && mock_vfs_exists(xp));
    i32 a1 = note_tab_xfer_adopt(dst, xp, IDX_NONE, 1);
    CHECK(a1 >= 0 && !mock_vfs_exists(xp) && cstr_eq(dst->tabs[a1].path, "/work/xfer.c") && dst->tabs[a1].doc.dirty == 0);
    CHECK(dst->tabs[a1].lang == SYN_LANG_C && dst->tabs[a1].lang_manual == 1 && dst->tabs[a1].view_id == VIEW_HEX && dst->tabs[a1].doc.cursor == 17 && dst->tabs[a1].top_line == 1);
    /* 2. Dirty unsaved real file + 3. Scratch file .ndtab round-trip */
    doc_set_text_mem(&st->doc, STR(kDirtyC));
    st->doc.dirty = 1;
    st->hex_mode = 0;
    note_tab_sync_view_id(st);
    st->doc.cursor = 22;
    CHECK(note_tab_xfer_write(src, st, xp, PATH_CAP));
    i32 a2 = note_tab_xfer_adopt(dst, xp, IDX_NONE, 1);
    CHECK(a2 >= 0 && cstr_eq(dst->tabs[a2].path, "/work/xfer.c") && dst->tabs[a2].doc.dirty == 1 && doc_equals(&dst->tabs[a2].doc, kDirtyC) && dst->tabs[a2].doc.cursor == 22);
    i32 si = note_app_new_scratch_tab(src, 1);
    doc_set_text_mem(&src->tabs[si].doc, STR("scratch payload\n"));
    src->tabs[si].doc.dirty = 1;
    src->tabs[si].lang = SYN_LANG_PYTHON;
    src->tabs[si].lang_manual = 1;
    CHECK(note_tab_xfer_write(src, &src->tabs[si], xp, PATH_CAP));
    i32 a3 = note_tab_xfer_adopt(dst, xp, IDX_NONE, 1);
    CHECK(a3 >= 0 && dst->tabs[a3].is_scratch == 1 && doc_equals(&dst->tabs[a3].doc, "scratch payload\n") && dst->tabs[a3].lang == SYN_LANG_PYTHON && dst->tabs[a3].lang_manual == 1);
    /* 4. IPC handlers: QUERY_WINDOW_RECT & OPEN_CLI_FILES */
    StrBuf rsb = sb_from_buf(rbuf, NTD_IPC_REPLY_CAP);
    b32 dirty = 0;
    CHECK(note_tab_drag_handle_ipc_str(dst, STR("QUERY_WINDOW_RECT\nEND\n"), &rsb, &dirty) && str_starts_with(str_make(rsb.buf, rsb.len), STR("OK RECT 100 100 1280 720 ")));
    rsb = sb_from_buf(rbuf, NTD_IPC_REPLY_CAP);
    CHECK(note_tab_drag_handle_ipc_str(dst, STR("OPEN_CLI_FILES\nFILE /work/cli_open.txt\nEND\n"), &rsb, &dirty));
    CHECK(str_find(str_make(rsb.buf, rsb.len), STR("OK OPEN_CLI_FILES count=1")) >= 0 && dirty == 1 && g_mock_focus_calls > 0 && cstr_eq(note_app_active_tab(dst)->path, "/work/cli_open.txt"));
    scratch_end(sc);
    w15_app_free(src);
    w15_app_free(dst);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void run_w24_tests(void) {
    test_w24_crash_recovery();
    test_w24_async_find();
    test_w24_multicursor();
    test_w24_code_folding();
    test_w24_spell_check();
    test_w24_proj_search();
    test_w24_sidebar_width_config();
    test_w24_obj_many_numbers();
    test_w24_codec_probe_preview_safe();
    test_w24_unified_scroll_contract();
    test_w24_update_restart_safety();
    test_w24_tab_xfer_and_single_inst();
}
