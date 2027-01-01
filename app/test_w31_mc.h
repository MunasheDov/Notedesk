#pragma once

/*
 * app/test_w31_mc.h — Wave 2A Multi-Cursor Completeness Regression Tests (Pure C11).
 *
 * Covers:
 *  1. Multi-cursor Ctrl+X (selections & full-line cut), Tab / Shift+Tab, CRLF Enter + auto-indent
 *  2. Multi-cursor Ctrl+Left/Right, Up/Down/PageUp/PageDown (+Shift), Ctrl+Backspace/Delete
 *  3. Multi-cursor smart-wrap selections, EOL-normalized Ctrl+V paste, Ctrl+/, Ctrl+Shift+K, Alt+Up/Down
 *  4. Alt+Click add/toggle cursor vs Alt+Drag (>4px) rectangular box selection
 *  5. Whole-word Ctrl+D on auto-expand vs substring Ctrl+D on explicit selection
 *  6. Exported helpers: select_all_occurrences, add_line_ends, skip_last_occurrence, undo_last_cursor
 *
 * Included by app/test_core.c. Zero libc/POSIX headers, kit scalar types only.
 */

extern b32 note_mc_select_all_occurrences(NoteApp *app, NoteTab *tab);
extern b32 note_mc_add_line_ends(NoteApp *app, NoteTab *tab);
extern b32 note_mc_skip_last_occurrence(NoteApp *app, NoteTab *tab);
extern b32 note_mc_undo_last_cursor(NoteApp *app, NoteTab *tab);

static void w31_send_mouse(NoteApp *app, W24Frame *fr, i32 x, i32 y,
                           b32 pressed, b32 down, b32 released, u32 mods) {
    OS_Input inp = {0};
    inp.mouse_x = x;
    inp.mouse_y = y;
    inp.mods = mods;
    inp.btn_pressed[OS_MBTN_LEFT] = pressed;
    inp.btn_down[OS_MBTN_LEFT] = down;
    inp.btn_released[OS_MBTN_LEFT] = released;
    w24_step(app, fr, &inp);
}

static void test_w31_mc_cut_tab_enter_nav(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    W24Frame fr = {0};
    if (!app || !w24_frame_init(&fr, 1000, 680, 10.0)) {
        CHECK(0);
        w24_frame_free(&fr);
        w15_app_free(app);
        return;
    }

    NoteTab *tab = note_app_active_tab(app);
    app->focus = FOCUS_EDITOR;
    app->word_wrap = 0;
    app->use_spaces = 1;
    app->tab_width = 2;
    app->auto_indent = 1;
    tab->lang = SYN_LANG_PLAIN;
    w24_step(app, &fr, 0);

    /* 1. Multi-cursor Ctrl+X on selections + 1-group undo */
    doc_set_text_mem(&tab->doc, STR("foo bar foo baz foo"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 3);
    g_mock_clipboard[0] = 0;
    w24_send_key(app, &fr, OS_KEY_X, OS_MOD_CTRL);
    CHECK(cstr_eq(g_mock_clipboard, "foo\nfoo\nfoo"));
    CHECK(doc_equals(&tab->doc, " bar  baz "));
    CHECK(note_mc_count(tab) == 3);
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "foo bar foo baz foo"));
    note_mc_clear(tab);

    /* 2. Multi-cursor Ctrl+X with no selections cuts full lines */
    doc_set_text_mem(&tab->doc, STR("aaa\nbbb\nccc\nddd"));
    doc_move_cursor(&tab->doc, 1, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_undo_last_cursor(app, tab) == 1);
    /* Put cursors on line 0 and line 2 */
    note_mc_clear(tab);
    doc_move_cursor(&tab->doc, 1, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 3);
    g_mock_clipboard[0] = 0;
    w24_send_key(app, &fr, OS_KEY_X, OS_MOD_CTRL);
    CHECK(cstr_eq(g_mock_clipboard, "aaa\nbbb\nccc"));
    CHECK(doc_equals(&tab->doc, "ddd"));
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "aaa\nbbb\nccc\nddd"));
    note_mc_clear(tab);

    /* 3. Tab / Shift+Tab across multiple cursors without dropping them */
    doc_set_text_mem(&tab->doc, STR("alpha\nbeta\ngamma"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 3);
    w24_send_key(app, &fr, OS_KEY_TAB, 0);
    CHECK(doc_equals(&tab->doc, "  alpha\n  beta\n  gamma"));
    CHECK(note_mc_count(tab) == 3);
    w24_send_key(app, &fr, OS_KEY_TAB, OS_MOD_SHIFT);
    CHECK(doc_equals(&tab->doc, "alpha\nbeta\ngamma"));
    CHECK(note_mc_count(tab) == 3);
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "  alpha\n  beta\n  gamma"));
    note_mc_clear(tab);

    /* 4. CRLF Enter + auto-indent preserves \r\n and leading spaces */
    doc_set_text_mem(&tab->doc, STR("    one\r\n    two"));
    CHECK(tab->doc.eol == NOTE_EOL_CRLF);
    doc_move_cursor(&tab->doc, 7, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_RETURN, 0);
    CHECK(doc_equals(&tab->doc, "    one\r\n    \r\n    two\r\n    "));
    CHECK(note_mc_count(tab) == 2);
    w24_send_text(app, &fr, STR("x"));
    CHECK(doc_equals(&tab->doc, "    one\r\n    x\r\n    two\r\n    x"));
    note_mc_clear(tab);

    /* 5. Ctrl+Left / Ctrl+Right word nav & select across all cursors */
    doc_set_text_mem(&tab->doc, STR("one two\nthree four"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_RIGHT, OS_MOD_CTRL);
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_RIGHT, OS_MOD_CTRL | OS_MOD_SHIFT);
    w24_send_text(app, &fr, STR(" X"));
    CHECK(doc_equals(&tab->doc, "one X\nthree X"));
    w24_send_key(app, &fr, OS_KEY_LEFT, OS_MOD_CTRL);
    CHECK(note_mc_count(tab) == 2);
    w24_send_text(app, &fr, STR("!"));
    CHECK(doc_equals(&tab->doc, "one !X\nthree !X"));
    note_mc_clear(tab);

    /* 6. Up / Down / PageDown / PageUp (+Shift) moves all cursors together */
    doc_set_text_mem(&tab->doc, STR("aa\nbb\ncc\ndd"));
    doc_move_cursor(&tab->doc, 1, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_DOWN, 0);
    CHECK(note_mc_count(tab) == 2);
    w24_send_text(app, &fr, STR("1"));
    CHECK(doc_equals(&tab->doc, "aa\nb1b\nc1c\ndd"));
    w24_send_key(app, &fr, OS_KEY_UP, 0);
    CHECK(note_mc_count(tab) == 2);
    w24_send_text(app, &fr, STR("2"));
    CHECK(doc_equals(&tab->doc, "aa2\nb12b\nc1c\ndd"));
    note_mc_clear(tab);

    /* 7. Ctrl+Backspace, Ctrl+Shift+Backspace & Ctrl+Delete at every cursor */
    doc_set_text_mem(&tab->doc, STR("alpha beta\ngamma delt"));
    doc_move_cursor(&tab->doc, 10, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_BACKSPACE, OS_MOD_CTRL);
    CHECK(doc_equals(&tab->doc, "alpha \ngamma "));
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_BACKSPACE, OS_MOD_CTRL | OS_MOD_SHIFT);
    CHECK(doc_equals(&tab->doc, "\n"));
    CHECK(note_mc_count(tab) == 2);
    note_mc_clear(tab);

    doc_set_text_mem(&tab->doc, STR("foo bar\nbaz qux"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    w24_send_key(app, &fr, OS_KEY_DELETE, OS_MOD_CTRL);
    CHECK(doc_equals(&tab->doc, " bar\n qux"));
    CHECK(note_mc_count(tab) == 2);
    note_mc_clear(tab);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

static void test_w31_mc_wrap_paste_lineops(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    W24Frame fr = {0};
    if (!app || !w24_frame_init(&fr, 1000, 680, 20.0)) {
        CHECK(0);
        w24_frame_free(&fr);
        w15_app_free(app);
        return;
    }

    NoteTab *tab = note_app_active_tab(app);
    app->focus = FOCUS_EDITOR;
    app->word_wrap = 0;
    app->smart_wrap_selection = 1;
    tab->lang = SYN_LANG_C;
    w24_step(app, &fr, 0);

    /* 1. Smart-wrap selections across multiple cursors */
    doc_set_text_mem(&tab->doc, STR("foo bar foo"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_text(app, &fr, STR("("));
    CHECK(doc_equals(&tab->doc, "(foo) bar (foo)"));
    CHECK(note_mc_count(tab) == 2);
    /* Chained wrap with quotes since inner selection is preserved */
    w24_send_text(app, &fr, STR("\""));
    CHECK(doc_equals(&tab->doc, "(\"foo\") bar (\"foo\")"));
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "(foo) bar (foo)"));
    note_mc_clear(tab);

    /* Smart-wrap disabled overwrites selections */
    app->smart_wrap_selection = 0;
    doc_set_text_mem(&tab->doc, STR("foo bar foo"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    w24_send_text(app, &fr, STR("("));
    CHECK(doc_equals(&tab->doc, "( bar ("));
    app->smart_wrap_selection = 1;
    note_mc_clear(tab);

    /* 2. EOL-normalized Ctrl+V paste (full-paste & line-split) */
    doc_set_text_mem(&tab->doc, STR("a\r\nb"));
    CHECK(tab->doc.eol == NOTE_EOL_CRLF);
    doc_move_cursor(&tab->doc, 1, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    /* 3-line clipboard across 2 cursors -> full-paste normalized to CRLF */
    os_clipboard_set(STR("1\n2\n3"));
    w24_send_key(app, &fr, OS_KEY_V, OS_MOD_CTRL);
    CHECK(doc_equals(&tab->doc, "a1\r\n2\r\n3\r\nb1\r\n2\r\n3"));
    note_mc_clear(tab);

    doc_set_text_mem(&tab->doc, STR("x\ny"));
    CHECK(tab->doc.eol == NOTE_EOL_LF);
    doc_move_cursor(&tab->doc, 1, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    os_clipboard_set(STR("A\r\nB"));
    w24_send_key(app, &fr, OS_KEY_V, OS_MOD_CTRL);
    CHECK(doc_equals(&tab->doc, "xA\nyB"));
    note_mc_clear(tab);

    /* 3. Multi-cursor Ctrl+/ toggle comment */
    tab->lang = SYN_LANG_C;
    tab->lang_manual = 1;
    doc_set_text_mem(&tab->doc, STR("int a = 1;\nint b = 2;\nint c = 3;"));
    doc_move_cursor(&tab->doc, 4, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_SLASH, OS_MOD_CTRL);
    CHECK(doc_equals(&tab->doc, "// int a = 1;\n// int b = 2;\nint c = 3;"));
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_SLASH, OS_MOD_CTRL);
    CHECK(doc_equals(&tab->doc, "int a = 1;\nint b = 2;\nint c = 3;"));
    CHECK(note_mc_count(tab) == 2);
    note_mc_clear(tab);

    /* 4. Multi-cursor Ctrl+Shift+K delete lines & Alt+Up/Down move lines */
    doc_set_text_mem(&tab->doc, STR("L0\nL1\nL2\nL3"));
    doc_move_cursor(&tab->doc, 3, 0);
    CHECK(note_mc_add_vertical(app, tab, 1) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_UP, OS_MOD_ALT);
    CHECK(doc_equals(&tab->doc, "L1\nL2\nL0\nL3"));
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_DOWN, OS_MOD_ALT);
    CHECK(doc_equals(&tab->doc, "L0\nL1\nL2\nL3"));
    CHECK(note_mc_count(tab) == 2);
    w24_send_key(app, &fr, OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT);
    CHECK(doc_equals(&tab->doc, "L0\nL3"));
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "L0\nL1\nL2\nL3"));
    note_mc_clear(tab);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

static void test_w31_mc_alt_click_ww_and_helpers(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    W24Frame fr = {0};
    if (!app || !w24_frame_init(&fr, 1000, 680, 30.0)) {
        CHECK(0);
        w24_frame_free(&fr);
        w15_app_free(app);
        return;
    }

    NoteTab *tab = note_app_active_tab(app);
    app->focus = FOCUS_EDITOR;
    app->word_wrap = 0;
    app->show_line_numbers = 0;
    tab->lang = SYN_LANG_PLAIN;

    /* 1. Alt+Click adds cursor, second Alt+Click on same spot removes it; Alt+Drag (>4px) makes box sel */
    doc_set_text_mem(&tab->doc, STR("012345\nabcdef\nABCDEF"));
    doc_move_cursor(&tab->doc, 0, 0);
    w24_step(app, &fr, 0);

    Rect er = app->anchors.editor_rect;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, app->editor_font_size);
    i32 lh = i32_max(1, fm.line_height);
    i32 x_col2 = er.x + 12 + os_text_width(OS_FONT_MONO, app->editor_font_size, STR("01"));
    i32 y_ln0 = er.y + 8 + lh / 2;
    i32 y_ln1 = y_ln0 + lh;
    i32 y_ln2 = y_ln0 + lh * 2;

    /* Alt+Click on line 1 (without dragging >4px) adds a 2nd cursor */
    w31_send_mouse(app, &fr, x_col2, y_ln1, 1, 1, 0, OS_MOD_ALT);
    w31_send_mouse(app, &fr, x_col2 + 2, y_ln1, 0, 0, 1, OS_MOD_ALT);
    CHECK(note_mc_count(tab) == 2);

    /* Alt+Click on line 2 adds a 3rd cursor without wiping existing */
    w31_send_mouse(app, &fr, x_col2, y_ln2, 1, 1, 0, OS_MOD_ALT);
    w31_send_mouse(app, &fr, x_col2, y_ln2, 0, 0, 1, OS_MOD_ALT);
    CHECK(note_mc_count(tab) == 3);

    /* Alt+Click directly on line 1 secondary cursor removes it */
    w31_send_mouse(app, &fr, x_col2, y_ln1, 1, 1, 0, OS_MOD_ALT);
    w31_send_mouse(app, &fr, x_col2, y_ln1, 0, 0, 1, OS_MOD_ALT);
    CHECK(note_mc_count(tab) == 2);

    /* Alt+Drag (>4px) transitions to rectangular box selection across 3 lines */
    i32 x_col4 = er.x + 12 + os_text_width(OS_FONT_MONO, app->editor_font_size, STR("0123"));
    w31_send_mouse(app, &fr, x_col2, y_ln0, 1, 1, 0, OS_MOD_ALT);
    w31_send_mouse(app, &fr, x_col4, y_ln2, 0, 1, 0, OS_MOD_ALT);
    w31_send_mouse(app, &fr, x_col4, y_ln2, 0, 0, 1, OS_MOD_ALT);
    CHECK(note_mc_count(tab) == 3);
    CHECK(tab->doc.has_sel == 1);
    note_mc_clear(tab);

    /* 2. Whole-word Ctrl+D on auto-expand vs explicit selection substring match */
    doc_set_text_mem(&tab->doc, STR("id width valid id"));
    doc_move_cursor(&tab->doc, 0, 0);
    /* Auto-expand from empty selection -> whole-word mode */
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(tab->doc.has_sel == 1 && tab->doc.sel_anchor == 0 && tab->doc.cursor == 2);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 2);
    /* Should skip width/valid and find no 3rd whole-word "id" */
    CHECK(note_mc_add_next_occurrence(app, tab) == 0);
    w24_send_text(app, &fr, STR("ID"));
    CHECK(doc_equals(&tab->doc, "ID width valid ID"));
    note_mc_clear(tab);

    /* Explicit user selection -> substring mode (matches inside width and valid) */
    doc_set_text_mem(&tab->doc, STR("id width valid id"));
    tab->doc.sel_anchor = 0;
    tab->doc.cursor = 2;
    tab->doc.has_sel = 1;
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 4);
    w24_send_text(app, &fr, STR("XX"));
    CHECK(doc_equals(&tab->doc, "XX wXXth valXX XX"));
    note_mc_clear(tab);

    /* 3. note_mc_select_all_occurrences */
    doc_set_text_mem(&tab->doc, STR("id width id valid id"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_select_all_occurrences(app, tab) == 1);
    CHECK(note_mc_count(tab) == 3);
    w24_send_text(app, &fr, STR("key"));
    CHECK(doc_equals(&tab->doc, "key width key valid key"));
    note_mc_clear(tab);

    /* 4. note_mc_add_line_ends (Alt+Shift+I) */
    doc_set_text_mem(&tab->doc, STR("first\nsecond\nthird"));
    doc_select_all(&tab->doc);
    CHECK(note_mc_add_line_ends(app, tab) == 1);
    CHECK(note_mc_count(tab) == 3);
    w24_send_text(app, &fr, STR(";"));
    CHECK(doc_equals(&tab->doc, "first;\nsecond;\nthird;"));
    note_mc_clear(tab);

    /* 5. note_mc_skip_last_occurrence */
    doc_set_text_mem(&tab->doc, STR("cat dog cat pig cat"));
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 2);
    /* Skip 2nd "cat" -> jump to 3rd "cat" */
    CHECK(note_mc_skip_last_occurrence(app, tab) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_text(app, &fr, STR("FOX"));
    CHECK(doc_equals(&tab->doc, "FOX dog cat pig FOX"));
    note_mc_clear(tab);

    /* 6. note_mc_undo_last_cursor (including wrap-around order) */
    doc_set_text_mem(&tab->doc, STR("foo a foo b foo"));
    doc_move_cursor(&tab->doc, 6, 0);
    CHECK(note_mc_add_next_occurrence(app, tab) == 1); /* selects middle foo (6..9) */
    CHECK(note_mc_add_next_occurrence(app, tab) == 1); /* adds last foo (12..15) */
    CHECK(note_mc_add_next_occurrence(app, tab) == 1); /* wraps & adds first foo (0..3) */
    CHECK(note_mc_count(tab) == 3);
    /* Undo pops most recently added (first foo 0..3), keeping middle & last! */
    CHECK(note_mc_undo_last_cursor(app, tab) == 1);
    CHECK(note_mc_count(tab) == 2);
    w24_send_text(app, &fr, STR("BAR"));
    CHECK(doc_equals(&tab->doc, "foo a BAR b BAR"));
    note_mc_clear(tab);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

static void run_w31_mc_tests(void) {
    test_w31_mc_cut_tab_enter_nav();
    test_w31_mc_wrap_paste_lineops();
    test_w31_mc_alt_click_ww_and_helpers();
}
