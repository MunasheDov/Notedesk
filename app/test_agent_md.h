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
        CHECK(str_find_nocase_from(r1, STR("code_font=JetBrains Mono"), 0) >= 0);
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

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}
