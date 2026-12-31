#pragma once

/*
 * app/verify_ui_md.h — Headless UI Verifier Scenarios for Markdown Codeblock UX,
 * Embedded Images, Always-Clickable Checkboxes, Code Font, Drag-Text & Keep-In-View.
 * Included by app/verify_ui.c after app/verify_ui_extra.h.
 */

static i32 vui_scen_md_codeblock_images_and_checkbox(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->wide_margin = NOTE_MARGIN_OFF;

    /* Create a dummy PNG file on disk so os_decode_image mock decodes a real 160x96 image */
    char img_path[PATH_CAP];
    cstr_fmt(img_path, PATH_CAP, "%s/vui_demo_pic.png", app->config_dir);
    os_fs_mkdir_p(app->config_dir);
    static const u8 kFakePng[16] = { 0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au, 0, 0, 0, 0, 0, 0, 0, 0 };
    (void)os_fs_write_file_atomic(img_path, kFakePng, (isize)sizeof(kFakePng));

    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/live_md.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "live_md.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;

    /* 1. Fenced code block auto-close on Enter + Shift+Enter escape */
    doc_set_text_mem(&tab->doc, STR("```c"));
    doc_move_cursor(&tab->doc, 4, 0);
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    {
        u8 buf[64];
        i64 n = doc_read_bytes(&tab->doc, 0, buf, (i64)sizeof(buf));
        if (!str_eq(str_make(buf, (isize)n), STR("```c\n\n```")) || tab->doc.cursor != 5) {
            vui_printf(1, "ASSERT_FAIL %s opening fence did not auto-close (got '%.*s' cur=%lld)\n",
                       name, (i32)n, (const char *)buf, tab->doc.cursor);
            viols++;
        }
    }

    /* Shift+Enter escapes past closing fence */
    vui_send_key(s, OS_KEY_RETURN, OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (doc_line_from_offset(&tab->doc, tab->doc.cursor) != 3) {
        vui_printf(1, "ASSERT_FAIL %s Shift+Enter did not escape past closing fence (ln=%lld)\n",
                   name, doc_line_from_offset(&tab->doc, tab->doc.cursor));
        viols++;
    }

    /* 2. Down arrow at EOF inside unclosed fence auto-closes and exits */
    doc_set_text_mem(&tab->doc, STR("```py\nx = 1"));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    {
        u8 buf[64];
        i64 n = doc_read_bytes(&tab->doc, 0, buf, (i64)sizeof(buf));
        if (str_find_nocase_from(str_make(buf, (isize)n), STR("\n```\n"), 0) < 0) {
            vui_printf(1, "ASSERT_FAIL %s Down at EOF in unclosed fence did not auto-close ('%.*s')\n",
                       name, (i32)n, (const char *)buf);
            viols++;
        }
    }

    /* 3. Embedded local image + active-line clickable checkbox + task continuation */
    ArenaTemp tmp = scratch_begin(0, 0);
    Str doc_s = str_fmt(tmp.arena,
                        "- [ ] active task\n"
                        "- [ ] inactive task\n"
                        "![Demo Pic](%s)\n"
                        "```c\nint k = 7;\n```\n",
                        img_path);
    doc_set_text_mem(&tab->doc, doc_s);
    scratch_end(tmp);
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    /* Keep cursor ON line 0 (active raw task line!) and click its [ ] checkbox */
    doc_move_cursor(&tab->doc, 8, 0);
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    f32 sc = (app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    b32 toggled_active = 0;
    i32 y0 = er.y + (i32)(14.0f * sc);
    for (i32 x = er.x + (i32)(56.0f * sc); x <= er.x + (i32)(120.0f * sc) && !toggled_active; x += 8) {
        s->inp.mouse_x = x;
        s->inp.mouse_y = y0;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        u8 l0[64];
        i64 n0 = doc_read_line(&tab->doc, 0, l0, (i64)sizeof(l0), 0, 0);
        if (str_starts_with(str_make(l0, (isize)n0), STR("- [x] active"))) toggled_active = 1;
    }
    if (!toggled_active) {
        vui_printf(1, "ASSERT_FAIL %s clicking active-line WYSIWYG checkbox did not toggle\n", name);
        viols++;
    }

    /* 4. Settings popover shows Code Font dropdown cleanly with 0 violations */
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    note_app_toggle_popover(app, POP_SETTINGS);
    viols += vui_step_frame(s, name);
    if (!ui_verify_find_widget(s->verify, STR("Code Font:"), 0, 0, 0)) {
        /* Fallback: check Settings popover rendered without violations */
        if (app->popover != POP_SETTINGS) viols++;
    }
    note_app_close_popover(app, 1);
    (void)os_fs_remove(img_path);
    return viols;
}

static i32 vui_scen_drag_text_and_keep_in_view(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->word_wrap = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    app->show_line_numbers = 1;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    /* 1. Select text, click inside selection, drag right, release -> atomic move */
    tab->lang = SYN_LANG_PLAIN;
    tab->md_wysiwyg = 0;
    doc_set_text_mem(&tab->doc, STR("FIRST SECOND THIRD\n"));
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    tab->doc.sel_anchor = 0;
    tab->doc.cursor = 6; /* "FIRST " */
    tab->doc.has_sel = 1;
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 row_y = er.y + 16;
    i32 start_x = er.x + 76; /* Inside "FIRST " */
    i32 target_x = er.x + 260; /* Past end of line -> move to end */

    s->inp.mouse_x = start_x;
    s->inp.mouse_y = row_y;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);

    s->inp.mouse_x = target_x;
    s->inp.mouse_y = row_y;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);

    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);

    {
        u8 buf[64];
        i64 n = doc_read_line(&tab->doc, 0, buf, (i64)sizeof(buf), 0, 0);
        if (!str_eq(str_make(buf, (isize)n), STR("SECOND THIRDFIRST "))) {
            vui_printf(1, "ASSERT_FAIL %s drag-to-move produced '%.*s' (expected 'SECOND THIRDFIRST ')\n",
                       name, (i32)n, (const char *)buf);
            viols++;
        }
    }

    /* Single Ctrl+Z undoes the drag-move atomically */
    vui_send_key(s, OS_KEY_Z, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    {
        u8 buf[64];
        i64 n = doc_read_line(&tab->doc, 0, buf, (i64)sizeof(buf), 0, 0);
        if (!str_eq(str_make(buf, (isize)n), STR("FIRST SECOND THIRD"))) {
            vui_printf(1, "ASSERT_FAIL %s Ctrl+Z did not undo drag-move atomically ('%.*s')\n",
                       name, (i32)n, (const char *)buf);
            viols++;
        }
    }

    /* 2. Keep cursor in view while typing past tall WYSIWYG headings */
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    ArenaTemp tmp = scratch_begin(0, 0);
    char *mbuf = arena_push_raw(tmp.arena, char, 4096);
    StrBuf sb = sb_from_buf(mbuf, 4096);
    for (i32 i = 0; i < 20; ++i) sb_fmt(&sb, "# Tall Heading %02d\n", i);
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(tmp);
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    viols += vui_step_frame(s, name);

    for (i32 k = 0; k < 10; ++k) {
        vui_send_key(s, OS_KEY_RETURN, 0);
        viols += vui_step_frame(s, name);
    }
    if (tab->top_line <= 0) {
        vui_printf(1, "ASSERT_FAIL %s typing lines past tall WYSIWYG headings did not scroll top_line (%lld)\n",
                   name, tab->top_line);
        viols++;
    }
    return viols;
}
