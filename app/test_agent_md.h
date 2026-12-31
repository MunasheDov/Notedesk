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

    /* 17f. Expanded Agent GET/PUT, Frame/Tree Dump, Overlays & --usage */
    {
        mock_vfs_reset();
        CHECK(mock_vfs_put("/work/demo.c", (const u8 *)"int foo = 1;\nint bar = foo + 2;\nreturn foo;\n", 44));
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        char *resp_buf = (char *)os_mem_alloc(65536);
        CHECK(app != 0 && resp_buf != 0);
        note_app_init(app);
        app->last_mouse_x = 321;
        app->last_mouse_y = 123;
        app->last_mouse_in = 1;

        Str usage = note_agent_usage_text();
        CHECK(str_find_nocase_from(usage, STR("GET_FRAME"), 0) >= 0);
        CHECK(str_find_nocase_from(usage, STR("OVERLAY_MARK_ALL"), 0) >= 0);

        StrBuf out = sb_from_buf(resp_buf, 65536);
        b32 quit = 0;
        Str batch = STR(
            "PUT_OPEN /work/demo.c;"
            "GET_MOUSE;"
            "GET_CURSOR;"
            "GET_LINE 2;"
            "GET_VISIBLE;"
            "GET_SCROLL;"
            "GET_WIDGET_TREE;"
            "GET_FRAME /work/shot.png;"
            "PUT_LINE 1 \"int foo = 99;\";"
            "PUT_SCROLL 2 40;"
            "OVERLAY_MARK_ALL \"foo\" 1 warn \"Hit\";"
            "GET_OVERLAYS;"
            "OVERLAY_NEXT;"
            "OVERLAY_CLEAR;"
            "END"
        );
        CHECK(note_agent_exec_batch(app, batch, &out, &quit, 70.0));
        Str r = str_make(out.buf, out.len);
        CHECK(str_find_nocase_from(r, STR("mouse_x=321"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("int bar = foo + 2;"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("OK GET_WIDGET_TREE"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("OK GET_FRAME"), 0) >= 0);
        CHECK(mock_vfs_exists("/work/shot.png"));
        CHECK(str_find_nocase_from(r, STR("OK OVERLAY_MARK_ALL count=3"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("OK OVERLAY_NEXT"), 0) >= 0);
        CHECK(str_find_nocase_from(r, STR("OK OVERLAY_CLEAR"), 0) >= 0);
        CHECK(app->overlay_count == 0);

        note_app_shutdown(app);
        os_mem_free(app);
        os_mem_free(resp_buf);
    }

    /* 17g. Scratch auto-detects real Markdown/code while keeping prose Plaintext & honoring manual lang */
    {
        mock_vfs_reset();
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app != 0);
        note_app_init(app);
        NoteTab *t = note_app_active_tab(app);
        CHECK(t != 0 && t->is_scratch == 1 && t->lang == SYN_LANG_PLAIN);
        CHECK(doc_insert_text(&t->doc, STR("We should select the right option from the list where the user can function normally.\n"), 1.0, 0));
        note_app_refresh_tab_meta(app, t);
        CHECK(t->lang == SYN_LANG_PLAIN && t->lang_manual == 0);
        CHECK(doc_insert_text(&t->doc, STR("# Heading\n- bullet\n```c\nint main(void) { return 0; }\n```\n"), 1.1, 0));
        note_app_refresh_tab_meta(app, t);
        CHECK(t->lang == SYN_LANG_MARKDOWN && t->lang_manual == 0);
        CHECK(note_app_save_tab(app, app->active_tab, 0));
        char spath[PATH_CAP];
        cstr_copy_cstr(spath, PATH_CAP, t->path);
        t->lang = SYN_LANG_C;
        t->lang_manual = 1;
        note_app_save_file_pref(app, t, FPREF_LANG);
        CHECK(note_app_save_config(app));
        note_app_shutdown(app);
        os_mem_free(app);

        NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app2 != 0);
        note_app_init(app2);
        app2->restore_session = 0;
        CHECK(note_app_open_path_ex(app2, spath, 1, 1) >= 0);
        NoteTab *t2 = note_app_active_tab(app2);
        CHECK(t2 != 0 && t2->lang == SYN_LANG_C && t2->lang_manual == 1);
        i32 s2 = note_app_new_scratch_tab(app2, 1);
        CHECK(s2 >= 0 && app2->tabs[s2].lang == SYN_LANG_PLAIN && app2->tabs[s2].lang_manual == 0);
        note_app_shutdown(app2);
        os_mem_free(app2);
    }

    /* 17h. F5 Insert Date/Time command & hotkey */
    {
        mock_vfs_reset();
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app != 0);
        note_app_init(app);
        CHECK(note_cmd_match_key(OS_KEY_F5, 0, FOCUS_EDITOR) == CMD_INSERT_DATETIME);
        CHECK(note_cmd_match_key(OS_KEY_F5, 0, FOCUS_FIND) == CMD_NONE);
        CHECK(note_cmd_exec(app, CMD_INSERT_DATETIME, 2.0));
        NoteTab *t = note_app_active_tab(app);
        u8 dt[32];
        i64 dn = doc_read_bytes(&t->doc, 0, dt, 31);
        CHECK(dn == 16 && dt[4] == '-' && dt[7] == '-' && dt[10] == ' ' && dt[13] == ':');
        note_app_shutdown(app);
        os_mem_free(app);
    }

    /* 17i. Agent IPC default ON, config persistence, command toggle & self-healing Recent */
    {
        mock_vfs_reset();
        CHECK(mock_vfs_put("/work/keep.txt", (const u8 *)"ok\n", 3));
        CHECK(mock_vfs_put("/work/gone.txt", (const u8 *)"bye\n", 4));
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app != 0);
        note_app_init(app);
        CHECK(app->agent_ipc_enabled == 1);
        CHECK(note_cmd_exec(app, CMD_TOGGLE_AGENT_IPC, 3.0));
        CHECK(app->agent_ipc_enabled == 0);
        note_app_record_recent(app, "/work/keep.txt", "keep.txt", 0);
        note_app_record_recent(app, "/work/gone.txt", "gone.txt", 0);
        CHECK(app->recent_count == 2);
        CHECK(os_fs_remove("/work/gone.txt"));
        note_app_prune_missing_recent(app);
        CHECK(app->recent_count == 1 && cstr_eq(app->recent[0].path, "/work/keep.txt"));
        CHECK(note_app_save_config(app));
        note_app_shutdown(app);
        os_mem_free(app);

        NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app2 != 0);
        note_app_init(app2);
        CHECK(app2->agent_ipc_enabled == 0);
        Str usage = note_agent_usage_text();
        CHECK(str_find_nocase_from(usage, STR("--no-agent-ipc"), 0) >= 0);
        CHECK(str_find_nocase_from(usage, STR("PUT_BYTES"), 0) >= 0);
        note_app_shutdown(app2);
        os_mem_free(app2);
    }

    /* 17j. Arbitrary length-prefixed @<N>\\n PUT literals, binary/END/quote/trailing-ws safety & PUT_BYTES */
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

        /* Rapid toggle stress on agent_ipc_enabled (50 flips) */
        for (i32 k = 0; k < 50; ++k) {
            CHECK(note_cmd_exec(app, CMD_TOGGLE_AGENT_IPC, 81.0 + (f64)k * 0.01));
            CHECK(app->agent_ipc_enabled == ((k & 1) ? 1 : 0));
        }

        /* 17k. IPC close resets active server state & off->on toggle stays consistent */
        CHECK(app->agent_ipc_enabled == 1);
        app->agent_ipc.active = 1;
        cstr_copy_cstr(app->agent_ipc.endpoint, PATH_CAP, "\\\\.\\pipe\\notedesk_agent");
        app->agent_ipc_active = 1;
        CHECK(note_cmd_exec(app, CMD_TOGGLE_AGENT_IPC, 82.0));
        CHECK(app->agent_ipc_enabled == 0);
        Str off_msg = STR("ERR IPC agent interface was turned off by user\nEND\n");
        os_ipc_abort_client(&app->agent_ipc, off_msg.data, off_msg.len);
        os_ipc_close(&app->agent_ipc);
        app->agent_ipc_active = 0;
        CHECK(app->agent_ipc.active == 0 && app->agent_ipc.impl == 0 && app->agent_ipc.endpoint[0] == 0);
        CHECK(!os_ipc_is_alive(&app->agent_ipc));
        os_ipc_close(&app->agent_ipc);
        CHECK(app->agent_ipc.active == 0 && app->agent_ipc_active == 0);
        CHECK(note_cmd_exec(app, CMD_TOGGLE_AGENT_IPC, 82.5));
        CHECK(app->agent_ipc_enabled == 1);

        note_app_shutdown(app);
        os_mem_free(app);
        os_mem_free(resp_buf);
    }

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}
