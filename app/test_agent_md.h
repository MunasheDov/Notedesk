#pragma once

/*
 * app/test_agent_md.h — Unit Tests for Drag-Move, Checkboxes, Code Font,
 * Embedded Images & Semicolon/END Agent Protocol (Pure C11).
 * Included by app/test_core.c.
 */

#include "app/note_agent.h"

static void test_drag_move_checkbox_codefont_and_agent(void) {
    mock_vfs_reset();

    /* 17a. Atomic single-undo drag-to-move & Ctrl-copy (doc_move_range) */
    {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        CHECK(d != 0);
        doc_init(d);
        doc_set_text_mem(d, STR("alpha beta gamma delta"));

        /* Forward move: "beta " (6..11) -> before "delta" (17) */
        CHECK(doc_move_range(d, 6, 11, 17, 0, 10.0));
        CHECK(doc_equals(d, "alpha gamma beta delta"));
        CHECK(d->has_sel && d->sel_anchor == 12 && d->cursor == 17);
        CHECK(note_doc_undo(d));
        CHECK(doc_equals(d, "alpha beta gamma delta"));
        CHECK(note_doc_redo(d));
        CHECK(doc_equals(d, "alpha gamma beta delta"));

        /* Backward move: "delta" (17..22) -> start (0) */
        CHECK(doc_move_range(d, 17, 22, 0, 0, 11.0));
        CHECK(doc_equals(d, "deltaalpha gamma beta "));
        CHECK(note_doc_undo(d));
        CHECK(doc_equals(d, "alpha gamma beta delta"));

        /* No-op drop inside selection collapses cursor without editing */
        CHECK(!doc_move_range(d, 6, 11, 8, 0, 12.0));
        CHECK(!d->has_sel && d->cursor == 8);

        /* Ctrl-drag copy keeps source intact */
        CHECK(doc_move_range(d, 0, 5, 22, 1, 13.0));
        CHECK(doc_equals(d, "alpha gamma beta deltaalpha"));
        CHECK(note_doc_undo(d));
        CHECK(doc_equals(d, "alpha gamma beta delta"));

        doc_free(d);
        os_mem_free(d);
    }

    /* 17b. doc_toggle_markdown_checkbox across plain, bullet, ordered & indented lines */
    {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        CHECK(d != 0);
        doc_init(d);
        doc_set_text_mem(d, STR("plain task\n- bullet\n  * [ ] nested\n1. ordered\n"));

        CHECK(doc_toggle_markdown_checkbox(d, 0, 20.0));
        CHECK(doc_toggle_markdown_checkbox(d, 1, 21.0));
        CHECK(doc_toggle_markdown_checkbox(d, 2, 22.0));
        CHECK(doc_toggle_markdown_checkbox(d, 3, 23.0));
        CHECK(doc_equals(d, "- [ ] plain task\n- [ ] bullet\n  * [x] nested\n1. [ ] ordered\n"));

        /* Toggle back off */
        CHECK(doc_toggle_markdown_checkbox(d, 2, 24.0));
        CHECK(doc_equals(d, "- [ ] plain task\n- [ ] bullet\n  * [ ] nested\n1. [ ] ordered\n"));
        CHECK(note_doc_undo(d));
        CHECK(doc_equals(d, "- [ ] plain task\n- [ ] bullet\n  * [x] nested\n1. [ ] ordered\n"));

        doc_free(d);
        os_mem_free(d);
    }

    /* 17c. code_font config round-trip & image embed helpers */
    {
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app != 0);
        note_app_init(app);
        CHECK(cstr_eq(app->code_font, NOTE_DEFAULT_EDITOR_FONT));
        note_app_set_code_font(app, "Consolas");
        CHECK(cstr_eq(app->code_font, "Consolas"));
        CHECK(cstr_eq(g_mock_code_font, "Consolas"));
        CHECK(note_app_save_config(app));
        note_app_shutdown(app);
        os_mem_free(app);

        NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app2 != 0);
        note_app_init(app2);
        CHECK(cstr_eq(app2->code_font, "Consolas"));

        CHECK(note_path_is_image("/pics/shot.PNG"));
        CHECK(note_path_is_image("diagram.webp"));
        CHECK(!note_path_is_image("/docs/readme.md"));

        CHECK(mock_vfs_put("/docs/note.md", (const u8 *)"# Hi\n", 5));
        CHECK(note_app_open_path_ex(app2, "/docs/note.md", 0, 1) >= 0);
        NoteTab *t = note_app_active_tab(app2);
        CHECK(t != 0);
        doc_move_cursor(&t->doc, t->doc.total_bytes, 0);
        CHECK(note_app_embed_md_image(app2, t, "/docs/img/hero.png", 30.0));
        CHECK(doc_equals(&t->doc, "# Hi\n![hero](img/hero.png)\n"));
        CHECK(note_app_embed_md_image(app2, t, "/other/my pic.jpg", 31.0));
        CHECK(doc_equals(&t->doc, "# Hi\n![hero](img/hero.png)\n![my pic](</other/my pic.jpg>)\n"));

        note_app_shutdown(app2);
        os_mem_free(app2);
    }

    /* 17d. Semicolon-separated END-delimited Agent protocol */
    {
        mock_vfs_reset();
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        char *resp_buf = (char *)os_mem_alloc(65536);
        CHECK(app != 0 && resp_buf != 0);
        note_app_init(app);

        StrBuf out = sb_from_buf(resp_buf, 65536);
        b32 quit = 0;
        Str batch1 = STR(
            "SET_TEXT \"# Plan\\n- [ ] buy; milk END\\nline three\\n\";"
            "TOGGLE_CHECKBOX 2;"
            "GOTO 3 6;"
            "INSERT \"!\";"
            "SET code_font \"JetBrains Mono\";"
            "SET md_wysiwyg 1;"
            "CMD \"Toggle Word Wrap\";"
            "SAVE_AS /agent/plan.md;"
            "READ;"
            "GET_STATE;"
            "TABS;"
            "END"
        );
        CHECK(note_agent_exec_batch(app, batch1, &out, &quit, 50.0));
        CHECK(!quit);
        Str r1 = str_make(out.buf, out.len);
        CHECK(str_find_nocase_from(r1, STR("OK SET_TEXT"), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("OK TOGGLE_CHECKBOX"), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("OK SAVE_AS"), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("- [x] buy; milk END"), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("line !three"), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("md_wysiwyg=1"), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("code_font=\"JetBrains Mono\""), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("path=\"/agent/plan.md\""), 0) >= 0);
        CHECK(str_find_nocase_from(r1, STR("gen="), 0) >= 0);
        CHECK(str_ends_with(r1, STR("END\n")));

        /* Second batch: FIND_ALL, REPLACE_ALL, UNDO, READ_BYTES, LIST_COMMANDS, QUIT */
        out = sb_from_buf(resp_buf, 65536);
        Str batch2 = STR(
            "FIND_ALL \"milk\";"
            "REPLACE_ALL \"milk\" \"coffee\";"
            "READ 2 2;"
            "UNDO;"
            "READ_BYTES 0 6;"
            "LIST_COMMANDS;"
            "QUIT;"
            "END"
        );
        CHECK(note_agent_exec_batch(app, batch2, &out, &quit, 60.0));
        CHECK(quit == 1);
        Str r2 = str_make(out.buf, out.len);
        CHECK(str_find_nocase_from(r2, STR("MATCH 0 line=2"), 0) >= 0);
        CHECK(str_find_nocase_from(r2, STR("buy; coffee END"), 0) >= 0);
        CHECK(str_find_nocase_from(r2, STR("# Plan"), 0) >= 0);
        CHECK(str_find_nocase_from(r2, STR("Toggle Task Checkbox"), 0) >= 0);
        CHECK(str_find_nocase_from(r2, STR("OK QUIT"), 0) >= 0);
        CHECK(str_ends_with(r2, STR("END\n")));

        note_app_shutdown(app);
        os_mem_free(app);
        os_mem_free(resp_buf);
    }

    /* 17e. Per-file sparse prefs ([file_prefs]) + bold manual lang preservation */
    {
        mock_vfs_reset();
        CHECK(mock_vfs_put("/work/buildfile", (const u8 *)"echo hello\n", 11));
        CHECK(mock_vfs_put("/work/other.txt", (const u8 *)"plain notes\n", 12));

        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app != 0);
        note_app_init(app);
        CHECK(note_app_open_path_ex(app, "/work/buildfile", 0, 1) >= 0);
        NoteTab *t = note_app_active_tab(app);
        CHECK(t != 0);
        t->lang = SYN_LANG_PYTHON;
        t->lang_manual = 1;
        t->indent_detected = 1;
        t->indent_manual = 1;
        t->tab_use_spaces = 0;
        t->tab_indent_width = 2;
        note_app_save_file_pref(app, t, FPREF_LANG | FPREF_INDENT);
        CHECK(note_app_save_config(app));
        note_app_shutdown(app);
        os_mem_free(app);

        NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app2 != 0);
        note_app_init(app2);
        app2->restore_session = 0;
        CHECK(note_app_open_path_ex(app2, "/work/buildfile", 0, 1) >= 0);
        NoteTab *t2 = note_app_active_tab(app2);
        CHECK(t2 != 0 && t2->lang == SYN_LANG_PYTHON && t2->lang_manual == 1);
        CHECK(t2->indent_manual == 1 && t2->tab_use_spaces == 0 && t2->tab_indent_width == 2);

        /* Global defaults unaffected for an unseen file */
        CHECK(note_app_open_path_ex(app2, "/work/other.txt", 0, 0) >= 0);
        NoteTab *t3 = note_app_active_tab(app2);
        CHECK(t3 != 0 && t3->lang == SYN_LANG_PLAIN && t3->lang_manual == 0);

        note_app_shutdown(app2);
        os_mem_free(app2);
    }

    /* 17f. Agent PUT_OPEN, Frame/Tree Dump, Overlays & self-healing Recent pruning */
    {
        mock_vfs_reset();
        CHECK(mock_vfs_put("/work/demo.c", (const u8 *)"int foo = 1;\nint bar = foo + 2;\nreturn foo;\n", 44));
        CHECK(mock_vfs_put("/work/gone.txt", (const u8 *)"bye\n", 4));
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        char *resp_buf = (char *)os_mem_alloc(65536);
        CHECK(app != 0 && resp_buf != 0);
        note_app_init(app);

        StrBuf out = sb_from_buf(resp_buf, 65536);
        b32 quit = 0;
        Str batch = STR(
            "PUT_OPEN /work/demo.c;"
            "GET_WIDGET_TREE;"
            "GET_FRAME /work/shot.png;"
            "OVERLAY_MARK_ALL \"foo\" 1 warn \"Hit\";"
            "OVERLAY_NEXT;"
            "OVERLAY_CLEAR;"
            "END"
        );
        CHECK(note_agent_exec_batch(app, batch, &out, &quit, 70.0));
        Str r = str_make(out.buf, out.len);
        CHECK(str_find_nocase_from(r, STR("OK GET_WIDGET_TREE"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("OK GET_FRAME"), 0) >= 0);
        CHECK(mock_vfs_exists("/work/shot.png"));
        CHECK(str_find_nocase_from(r, STR("OK OVERLAY_MARK_ALL count=3"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("OK OVERLAY_NEXT"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("OK OVERLAY_CLEAR"), 0) >= 0);
        CHECK(app->overlay_count == 0);

        note_app_record_recent(app, "/work/gone.txt", "gone.txt", 0);
        CHECK(app->recent_count == 2);
        CHECK(os_fs_remove("/work/gone.txt"));
        note_app_prune_missing_recent(app);
        CHECK(app->recent_count == 1 && cstr_eq(app->recent[0].path, "/work/demo.c"));

        note_app_shutdown(app);
        os_mem_free(app);
        os_mem_free(resp_buf);
    }

    /* 17g. Arbitrary length-prefixed @<N>\\n PUT literals, binary/END/quote/trailing-ws safety & PUT_BYTES */
    {
        mock_vfs_reset();
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        char *resp_buf = (char *)os_mem_alloc(65536);
        CHECK(app != 0 && resp_buf != 0);
        note_app_init(app);

        /* Payload with quotes, backslashes, semicolons, newlines, literal END, NUL byte & trailing spaces */
        const u8 raw_payload[] = "a; \"END\"\n\\x\0y   ";
        isize raw_len = (isize)(sizeof(raw_payload) - 1);
        CHECK(raw_len == 16);

        u8 req[256];
        isize p = cstr_fmt((char *)req, (isize)sizeof(req), "PUT_TEXT @%lld\n", (i64)raw_len);
        mem_copy(req + p, raw_payload, (usize)raw_len);
        p += raw_len;
        /* Partial stream before END (and partial literal containing END) must NOT be marked complete */
        CHECK(!os_ipc_batch_complete(req, p - 4));
        CHECK(!os_ipc_batch_complete(req, p));
        isize tail = cstr_fmt((char *)(req + p), (isize)sizeof(req) - p, "; PUT_BYTES 0 1 @3\nZ!\n; END\n");
        p += tail;
        CHECK(os_ipc_batch_complete(req, p));

        StrBuf out = sb_from_buf(resp_buf, 65536);
        b32 quit = 0;
        CHECK(note_agent_exec_batch(app, str_make(req, p), &out, &quit, 80.0));
        NoteTab *t = note_app_active_tab(app);
        CHECK(t != 0 && t->doc.total_bytes == raw_len - 1 + 3);
        u8 verify[64];
        i64 vlen = doc_read_bytes(&t->doc, 0, verify, 64);
        CHECK(vlen == raw_len + 2);
        CHECK(verify[0] == 'Z' && verify[1] == '!' && verify[2] == '\n' && verify[3] == ';');
        CHECK(verify[13] == 0 && verify[15] == ' ' && verify[16] == ' ' && verify[17] == ' ');

        note_app_shutdown(app);
        os_mem_free(app);
        os_mem_free(resp_buf);
    }

    /* 17h. Code font (OS_FONT_CODE) in Code mode vs OS_FONT_MONO in Plain mode + fast-paint invalidation */
    {
        mock_vfs_reset();
        CHECK(mock_vfs_put("/work/code_demo.c", (const u8 *)"int main(void) { return 0; }\n", 29));
        CHECK(mock_vfs_put("/work/plain_demo.txt", (const u8 *)"hello plain text\n", 17));
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        const i32 cw = 640;
        const i32 ch = 360;
        u32 *fb = (u32 *)os_mem_calloc((usize)cw * (usize)ch, sizeof(u32));
        OS_Input *inp = (OS_Input *)os_mem_calloc(1, sizeof(OS_Input));
        CHECK(app != 0 && fb != 0 && inp != 0);
        note_app_init(app);
        app->restore_session = 0;
        app->focus = FOCUS_EDITOR;
        SwCanvas canvas;
        canvas_init(&canvas, fb, cw, ch);
        inp->win_w = cw;
        inp->win_h = ch;
        inp->visible = 1;
        inp->focused = 1;
        inp->mouse_x = IDX_NONE;
        inp->mouse_y = IDX_NONE;
        inp->refresh_hz = OS_HZ_DEFAULT;

        /* Open & render C file: must use OS_FONT_CODE and capture fp_font_style == OS_FONT_CODE */
        CHECK(note_app_open_path_ex(app, "/work/code_demo.c", 0, 1) >= 0);
        NoteTab *ctab = note_app_active_tab(app);
        CHECK(ctab != 0 && ctab->lang == SYN_LANG_C && ctab->doc_mode == NOTE_MODE_CODE);
        CHECK(editor_tab_font_style(ctab) == OS_FONT_CODE);
        app->status_msg[0] = 0;
        app->fast_paint.valid = 0;
        mem_zero(g_mock_glyph_style_calls, sizeof(g_mock_glyph_style_calls));
        (void)note_app_update_and_render(app, inp, &canvas, 100.0);
        CHECK(g_mock_glyph_style_calls[OS_FONT_CODE] > 0);
        CHECK(app->fast_paint.valid == 1);
        const NoteAppV3State *v3 = note_app_v3_get(app);
        CHECK(v3 != 0 && v3->fp_font_style == (u8)OS_FONT_CODE);
        CHECK(v3->fp_code_font_hash == hash64_str(str_from_cstr(app->code_font)));

        /* Fast-paint path in Code mode must also invoke OS_FONT_CODE (zero OS_FONT_MONO glyphs) */
        g_mock_fb_preserved = 1;
        app->caret_visible = 0;
        mem_zero(g_mock_glyph_style_calls, sizeof(g_mock_glyph_style_calls));
        (void)note_app_update_and_render(app, inp, &canvas, 100.0);
        CHECK(app->present_rect_count > 0);
        CHECK(g_mock_glyph_style_calls[OS_FONT_CODE] > 0);
        CHECK(g_mock_glyph_style_calls[OS_FONT_MONO] == 0);

        /* Calling note_app_set_code_font() invalidates fast-paint and updates OS_FONT_CODE */
        note_app_set_code_font(app, "Consolas");
        CHECK(cstr_eq(g_mock_code_font, "Consolas"));
        CHECK(app->fast_paint.valid == 0);
        app->status_msg[0] = 0;
        (void)note_app_update_and_render(app, inp, &canvas, 101.0);
        v3 = note_app_v3_get(app);
        CHECK(app->fast_paint.valid == 1 && v3 != 0);
        CHECK(v3->fp_code_font_hash == hash64_str(STR("Consolas")));

        /* Stale fp_code_font_hash must block fast-paint even if fast_paint.valid remained set */
        cstr_copy_cstr(app->code_font, (isize)sizeof(app->code_font), "DejaVu Sans Mono");
        (void)note_app_update_and_render(app, inp, &canvas, 101.0);
        CHECK(app->present_rect_count == 0);
        CHECK(v3->fp_code_font_hash == hash64_str(STR("DejaVu Sans Mono")));

        /* Open & render plain text file: must use OS_FONT_MONO (zero OS_FONT_CODE glyphs) */
        CHECK(note_app_open_path_ex(app, "/work/plain_demo.txt", 0, 1) >= 0);
        NoteTab *ptab = note_app_active_tab(app);
        CHECK(ptab != 0 && ptab->lang == SYN_LANG_PLAIN && ptab->doc_mode == NOTE_MODE_PLAIN);
        CHECK(editor_tab_font_style(ptab) == OS_FONT_MONO);
        app->status_msg[0] = 0;
        app->fast_paint.valid = 0;
        mem_zero(g_mock_glyph_style_calls, sizeof(g_mock_glyph_style_calls));
        (void)note_app_update_and_render(app, inp, &canvas, 102.0);
        CHECK(g_mock_glyph_style_calls[OS_FONT_MONO] > 0);
        CHECK(g_mock_glyph_style_calls[OS_FONT_CODE] == 0);
        CHECK(app->fast_paint.valid == 1);
        CHECK(v3->fp_font_style == (u8)OS_FONT_MONO);

        /* Switching plain tab to Code mode switches editor_tab_font_style & invalidates fast-paint */
        ptab->doc_mode = NOTE_MODE_CODE;
        ptab->doc_mode_manual = 1;
        CHECK(editor_tab_font_style(ptab) == OS_FONT_CODE);
        mem_zero(g_mock_glyph_style_calls, sizeof(g_mock_glyph_style_calls));
        (void)note_app_update_and_render(app, inp, &canvas, 102.0);
        CHECK(app->present_rect_count == 0);
        CHECK(g_mock_glyph_style_calls[OS_FONT_CODE] > 0);
        CHECK(v3->fp_font_style == (u8)OS_FONT_CODE);

        g_mock_fb_preserved = 0;
        note_app_shutdown(app);
        os_mem_free(inp);
        os_mem_free(fb);
        os_mem_free(app);
    }

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}
