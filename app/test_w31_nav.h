#pragma once

/*
 * app/test_w31_nav.h — Unit Tests for Wave 2D: Unified Quick Open, Go to Symbol (@),
 * Go to Line (:) & Project/Open-Tabs Replace (Pure C11).
 *
 * Included by app/test_core.c (wired in Gather 2).
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

extern void note_app_open_quick_open(NoteApp *app);
extern void note_app_open_goto_symbol(NoteApp *app);
extern i32  note_proj_replace_open_tabs(NoteApp *app, Str query, Str replacement,
                                        b32 case_sens, b32 whole_word, b32 use_regex,
                                        f64 now_sec, i32 *out_tabs_changed);
extern i32  note_proj_replace_folder(NoteApp *app, Str replacement, f64 now_sec,
                                     i32 *out_files_changed);

static Str w31_doc_text(const NoteDoc *d, Arena *a) {
    i64 len = d ? d->total_bytes : 0;
    if (len <= 0) return STR_EMPTY;
    u8 *buf = arena_push_raw(a, u8, (isize)len + 1);
    if (!buf) return STR_EMPTY;
    i64 got = doc_read_bytes(d, 0, buf, len);
    buf[got] = 0;
    return str_make(buf, (isize)got);
}

static Str w31_vfs_text(const char *path, Arena *a) {
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, 1024 * 1024, &data, &len) || !data) return STR_EMPTY;
    u8 *copy = arena_push_raw(a, u8, len + 1);
    if (copy && len > 0) mem_copy(copy, data, (usize)len);
    if (copy) copy[len] = 0;
    os_mem_free(data);
    return copy ? str_make(copy, len) : STR_EMPTY;
}

/* ---- 1. Go to Symbol (@) on C & Markdown Docs ---- */

static void test_w31_goto_symbol(void) {
    mock_vfs_reset();

    static const char kCDoc[] =
        "/* sample C source */\n"
        "struct RenderNode {\n"
        "    int id;\n"
        "};\n"
        "\n"
        "static int compute_alpha_sum(int x) {\n"
        "    return x + 1;\n"
        "}\n"
        "\n"
        "void draw_viewport_frame(void) {\n"
        "    /* body */\n"
        "}\n";

    static const char kMdDoc[] =
        "# Project Overview\n"
        "Intro paragraph.\n"
        "```sh\n"
        "# Not a heading inside fence\n"
        "```\n"
        "## Build Pipeline\n"
        "Details here.\n"
        "### Release Artifacts\n"
        "More text.\n";

    CHECK(mock_vfs_put("/sym/engine.c", (const u8 *)kCDoc, (isize)sizeof(kCDoc) - 1));
    CHECK(mock_vfs_put("/sym/guide.md", (const u8 *)kMdDoc, (isize)sizeof(kMdDoc) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, 1024, 640, 10.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    i32 cidx = note_app_open_path(app, "/sym/engine.c", 0);
    CHECK(cidx >= 0);
    w24_step(app, &fr, 0);

    /* Open via note_app_open_goto_symbol -> pre-filled with "@" */
    note_app_open_goto_symbol(app);
    CHECK(app->popover == POP_PALETTE && app->focus == FOCUS_PALETTE);
    CHECK(str_eq(textbox_str(&app->palette_box), STR("@")));
    w24_step(app, &fr, 0);

    /* Fuzzy match "dvf" -> draw_viewport_frame (line 10, 0-based line 9) */
    w24_send_text(app, &fr, STR("dvf"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    NoteTab *ctab = note_app_active_tab(app);
    CHECK(ctab != 0);
    if (ctab) {
        i64 ln = doc_line_from_offset(&ctab->doc, ctab->doc.cursor);
        CHECK(ln == 9);
        CHECK(note_tab_hist_can_back(ctab) == 1);
    }

    /* Fuzzy match "@RenderNode" via standard palette -> line 2 (0-based line 1) */
    note_app_open_palette(app);
    textbox_set(&app->palette_box, STR("@rnd"));
    w24_step(app, &fr, 0);
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    if (ctab) {
        CHECK(doc_line_from_offset(&ctab->doc, ctab->doc.cursor) == 1);
    }

    /* Switch to Markdown doc and verify headings + fenced code skip */
    i32 midx = note_app_open_path(app, "/sym/guide.md", 0);
    CHECK(midx >= 0);
    w24_step(app, &fr, 0);

    note_app_open_goto_symbol(app);
    w24_send_text(app, &fr, STR("relart"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    NoteTab *mtab = note_app_active_tab(app);
    CHECK(mtab != 0);
    if (mtab) {
        /* "### Release Artifacts" is line 8 (0-based line 7) */
        CHECK(doc_line_from_offset(&mtab->doc, mtab->doc.cursor) == 7);
    }

    /* Fenced code "# Not a heading inside fence" must NOT match */
    note_app_open_goto_symbol(app);
    w24_send_text(app, &fr, STR("Not a heading"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    /* 0 matches so palette stays open and cursor does not jump to line 3 */
    CHECK(app->popover == POP_PALETTE);
    if (mtab) {
        CHECK(doc_line_from_offset(&mtab->doc, mtab->doc.cursor) == 7);
    }
    w24_send_key(app, &fr, OS_KEY_ESCAPE, 0);
    CHECK(app->popover == POP_NONE);

    w24_frame_free(&fr);
    w15_app_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 2. Go to Line (:) via Palette ---- */

static void test_w31_goto_line_palette(void) {
    mock_vfs_reset();

    static const char kLines[] =
        "line_one\n"
        "line_two\n"
        "abcdefghij\n"
        "line_four\n"
        "line_five\n";

    CHECK(mock_vfs_put("/nav/lines.txt", (const u8 *)kLines, (isize)sizeof(kLines) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, 1024, 640, 20.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/nav/lines.txt", 0) >= 0);
    w24_step(app, &fr, 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);

    /* Jump to :3:5 -> 0-based line 2, 0-based col 4 ('e') */
    note_app_open_palette(app);
    textbox_set(&app->palette_box, STR(":3:5"));
    w24_step(app, &fr, 0);
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    if (tab) {
        CHECK(doc_line_from_offset(&tab->doc, tab->doc.cursor) == 2);
        CHECK(doc_col_from_offset(&tab->doc, tab->doc.cursor) == 4);
    }

    /* Jump to :999 clamps to last line */
    note_app_open_palette(app);
    textbox_set(&app->palette_box, STR(":999"));
    w24_step(app, &fr, 0);
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    if (tab) {
        CHECK(doc_line_from_offset(&tab->doc, tab->doc.cursor) == doc_total_lines(&tab->doc) - 1);
    }

    /* Backward compatibility: note_app_open_palette + "tww" still toggles word wrap */
    b32 orig_wrap = note_tab_effective_word_wrap(app, tab);
    note_app_open_palette(app);
    textbox_set(&app->palette_box, STR("tww"));
    w24_step(app, &fr, 0);
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    CHECK(note_tab_effective_word_wrap(app, tab) == !orig_wrap);

    w24_frame_free(&fr);
    w15_app_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 3. Quick Open Fuzzy Ranking (Open Tabs + Recent + Workspace) ---- */

static void test_w31_quick_open_files(void) {
    mock_vfs_reset();

    static const char kA[] = "int alpha(void) { return 1; }\n";
    static const char kB[] = "int beta_widget(void) { return 2; }\n";
    static const char kC[] = "int gamma_core(void) { return 3; }\n";
    static const char kD[] = "int recent_only(void) { return 4; }\n";

    CHECK(mock_vfs_put("/ws/alpha.c", (const u8 *)kA, (isize)sizeof(kA) - 1));
    CHECK(mock_vfs_put("/ws/beta_widget.c", (const u8 *)kB, (isize)sizeof(kB) - 1));
    CHECK(mock_vfs_put("/ws/gamma_core.c", (const u8 *)kC, (isize)sizeof(kC) - 1));
    CHECK(mock_vfs_put("/elsewhere/recent_only.c", (const u8 *)kD, (isize)sizeof(kD) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, 1024, 640, 30.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    /* Open /ws/alpha.c (so workspace root resolves to /ws) and record a closed recent file */
    i32 aidx = note_app_open_path(app, "/ws/alpha.c", 0);
    CHECK(aidx >= 0);
    note_app_record_recent(app, "/elsewhere/recent_only.c", "recent_only.c", 0);
    w24_step(app, &fr, 0);

    /* Quick Open File Mode -> fuzzy match workspace file "gcore" -> opens /ws/gamma_core.c */
    note_app_open_quick_open(app);
    CHECK(app->popover == POP_PALETTE && app->focus == FOCUS_PALETTE);
    w24_send_text(app, &fr, STR("gcore"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    NoteTab *act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/ws/gamma_core.c"));

    /* Quick Open via ? prefix from standard palette -> match Recent file "reconly" */
    note_app_open_palette(app);
    textbox_set(&app->palette_box, STR("?reconly"));
    w24_step(app, &fr, 0);
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/elsewhere/recent_only.c"));

    /* Quick Open File Mode -> match Open Tab "alpha" switches directly without duplicating */
    i32 tabs_before = app->tab_count;
    note_app_open_quick_open(app);
    w24_send_text(app, &fr, STR("alpha"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    act = note_app_active_tab(app);
    CHECK(act != 0 && cstr_eq(act->path, "/ws/alpha.c"));
    CHECK(app->tab_count == tabs_before);

    /* Typing ">" inside Quick Open switches back to Commands */
    b32 wrap_before = note_tab_effective_word_wrap(app, act);
    note_app_open_quick_open(app);
    w24_send_text(app, &fr, STR(">tww"));
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(app->popover == POP_NONE);
    CHECK(note_tab_effective_word_wrap(app, act) == !wrap_before);

    w24_frame_free(&fr);
    w15_app_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 4. Replace in Open Tabs (Literal + Regex + Undoable) ---- */

static void test_w31_replace_open_tabs(void) {
    mock_vfs_reset();

    static const char kTab1[] = "foo bar foo_extra foo\n";
    static const char kTab2[] = "item_12 and item_34\n";
    static const u8   kBin[]  = { 0x7Fu, 'E', 'L', 'F', 0u, 'f', 'o', 'o' };

    CHECK(mock_vfs_put("/tabs/one.txt", (const u8 *)kTab1, (isize)sizeof(kTab1) - 1));
    CHECK(mock_vfs_put("/tabs/two.txt", (const u8 *)kTab2, (isize)sizeof(kTab2) - 1));
    CHECK(mock_vfs_put("/tabs/raw.bin", kBin, (isize)sizeof(kBin)));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    i32 t1 = note_app_open_path(app, "/tabs/one.txt", 0);
    i32 t2 = note_app_open_path(app, "/tabs/two.txt", 0);
    i32 tb = note_app_open_path(app, "/tabs/raw.bin", 0);
    CHECK(t1 >= 0 && t2 >= 0 && tb >= 0);
    CHECK(app->tabs[tb].doc.is_binary == 1);

    ArenaTemp scr = scratch_begin(0, 0);

    /* Literal whole-word replace "foo" -> "QUX" (must skip foo_extra and binary tab) */
    i32 tabs_hit = 0;
    i32 n1 = note_proj_replace_open_tabs(app, STR("foo"), STR("QUX"), 1, 1, 0, 50.0, &tabs_hit);
    CHECK(n1 == 2 && tabs_hit == 1);
    CHECK(str_eq(w31_doc_text(&app->tabs[t1].doc, scr.arena), STR("QUX bar foo_extra QUX\n")));

    /* Undo reverts tab 1 atomically in one step */
    CHECK(note_tab_undo(&app->tabs[t1]) == 1);
    CHECK(str_eq(w31_doc_text(&app->tabs[t1].doc, scr.arena), STR("foo bar foo_extra foo\n")));

    /* Regex replace with capture group across open tabs */
    i32 tabs_re = 0;
    i32 n2 = note_proj_replace_open_tabs(app, STR("item_([0-9]+)"), STR("id#\\1($&)"),
                                         1, 0, 1, 51.0, &tabs_re);
    CHECK(n2 == 2 && tabs_re == 1);
    CHECK(str_eq(w31_doc_text(&app->tabs[t2].doc, scr.arena),
                 STR("id#12(item_12) and id#34(item_34)\n")));
    CHECK(note_tab_undo(&app->tabs[t2]) == 1);
    CHECK(str_eq(w31_doc_text(&app->tabs[t2].doc, scr.arena), STR("item_12 and item_34\n")));

    /* Also exercise Open Tabs Search Panel UI (Tab to Replace box + Enter) */
    W24Frame fr;
    CHECK(w24_frame_init(&fr, 1024, 640, 52.0));
    if (fr.px) {
        app->find_case_sensitive = 1;
        app->find_whole_word = 0;
        app->find_regex = 0;
        note_search_panel_open(app);
        w24_step(app, &fr, 0);
        w24_send_text(app, &fr, STR("bar"));
        w24_send_key(app, &fr, OS_KEY_TAB, 0);
        w24_send_text(app, &fr, STR("BAZ"));
        w24_send_key(app, &fr, OS_KEY_RETURN, 0);
        CHECK(str_eq(w31_doc_text(&app->tabs[t1].doc, scr.arena), STR("foo BAZ foo_extra foo\n")));
        CHECK(note_tab_undo(&app->tabs[t1]) == 1);
        w24_send_key(app, &fr, OS_KEY_ESCAPE, 0);
        w24_frame_free(&fr);
    }

    scratch_end(scr);
    w15_app_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 5. Replace in Folder (VFS Files + Open Dirty Tab Awareness + Regex) ---- */

static void test_w31_replace_in_folder(void) {
    mock_vfs_reset();

    static const char kDiskOpen[] = "int old_disk_only = 1;\n";
    static const char kClosed1[]  = "val = tag_10 + tag_20;\n";
    static const char kClosed2[]  = "another tag_30 here\r\n";

    CHECK(mock_vfs_put("/frep/open_tab.c", (const u8 *)kDiskOpen, (isize)sizeof(kDiskOpen) - 1));
    CHECK(mock_vfs_put("/frep/closed_a.c", (const u8 *)kClosed1, (isize)sizeof(kClosed1) - 1));
    CHECK(mock_vfs_put("/frep/closed_b.c", (const u8 *)kClosed2, (isize)sizeof(kClosed2) - 1));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, 1024, 640, 60.0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    /* Open /frep/open_tab.c and make an UNSAVED dirty edit adding tag_99 */
    i32 oidx = note_app_open_path(app, "/frep/open_tab.c", 0);
    CHECK(oidx >= 0);
    NoteTab *otab = &app->tabs[oidx];
    doc_move_cursor(&otab->doc, otab->doc.total_bytes, 0);
    CHECK(doc_insert_text(&otab->doc, STR("int live = tag_99;\n"), 60.5, 0));
    CHECK(otab->doc.dirty == 1);
    w24_step(app, &fr, 0);

    /* Open Folder Search with Regex enabled and search tag_([0-9]+) */
    app->find_regex = 1;
    app->find_case_sensitive = 1;
    app->find_whole_word = 0;
    note_proj_search_open(app);
    w24_send_text(app, &fr, STR("tag_([0-9]+)"));
    (void)note_proj_search_poll(app);

    /* Execute Folder Replace All with capture group $1 -> replaces in dirty open tab + 2 closed VFS files */
    i32 files_changed = 0;
    i32 rep_n = note_proj_replace_folder(app, STR("ID_$1"), 61.0, &files_changed);
    CHECK(rep_n == 4);
    CHECK(files_changed == 3);
    CHECK(str_eq(str_from_cstr(app->status_msg), STR("Replaced 4 matches across 3 files")));

    ArenaTemp scr = scratch_begin(0, 0);

    /* Dirty open tab was updated via undoable NoteDoc edit (disk still untouched) */
    CHECK(str_eq(w31_doc_text(&otab->doc, scr.arena),
                 STR("int old_disk_only = 1;\nint live = ID_99;\n")));
    CHECK(str_eq(w31_vfs_text("/frep/open_tab.c", scr.arena), STR("int old_disk_only = 1;\n")));

    /* Undo reverts the open tab's folder replace atomically */
    CHECK(note_tab_undo(otab) == 1);
    CHECK(str_eq(w31_doc_text(&otab->doc, scr.arena),
                 STR("int old_disk_only = 1;\nint live = tag_99;\n")));

    /* Closed VFS files were atomically updated on disk (preserving CRLF in closed_b.c!) */
    CHECK(str_eq(w31_vfs_text("/frep/closed_a.c", scr.arena), STR("val = ID_10 + ID_20;\n")));
    CHECK(str_eq(w31_vfs_text("/frep/closed_b.c", scr.arena), STR("another ID_30 here\r\n")));

    scratch_end(scr);
    w24_frame_free(&fr);
    w15_app_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void run_w31_nav_tests(void) {
    test_w31_goto_symbol();
    test_w31_goto_line_palette();
    test_w31_quick_open_files();
    test_w31_replace_open_tabs();
    test_w31_replace_in_folder();
}
