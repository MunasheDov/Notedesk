#pragma once

/* app/note_commands_edit.h — Edit/clipboard/transform command execution (included by note_commands.h). */

static b32 note_cmd_exec_clipboard(NoteApp *app, NoteTab *tab, b32 is_cut, f64 now_sec) {
    if (!tab) return 0;
    i64 lo = 0;
    i64 hi = 0;
    b32 had_sel = doc_sel_range(&tab->doc, &lo, &hi);
    if (!had_sel) {
        i64 ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        i64 le = 0;
        doc_line_bounds(&tab->doc, ln, &lo, &le, &hi);
    }
    if (hi <= lo) return 0;
    i64 len = hi - lo;
    u8 *tmp = (u8 *)os_mem_alloc((usize)len);
    if (tmp) {
        i64 got = doc_read_bytes(&tab->doc, lo, tmp, len);
        os_clipboard_set(str_make(tmp, (isize)got));
        os_mem_free(tmp);
    }
    if (is_cut) {
        b32 edited = had_sel ? doc_backspace(&tab->doc, 0, 0, now_sec)
                             : doc_delete_line(&tab->doc, now_sec);
        if (edited) {
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
    }
    return 1;
}

static b32 note_cmd_exec_edit(NoteApp *app, NoteTab *tab, NoteCmdId id, f64 now_sec) {
    if (!tab || tab->is_diff) return 0;
    if (id == CMD_UNDO) {
        if (!note_tab_undo(tab)) return 0;
        note_cmd_mark_tab_edited(app, tab, now_sec);
        return 1;
    }
    if (id == CMD_REDO) {
        if (!note_tab_redo(tab)) return 0;
        note_cmd_mark_tab_edited(app, tab, now_sec);
        return 1;
    }
    if (id == CMD_CUT || id == CMD_COPY) {
        return note_cmd_exec_clipboard(app, tab, id == CMD_CUT, now_sec);
    }
    if (id == CMD_PASTE) {
        Str clip = os_clipboard_get(&app->frame);
        if (clip.len > 0 && doc_paste_text(&tab->doc, clip, now_sec)) {
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        return 0;
    }
    if (id == CMD_SELECT_ALL) {
        note_mc_clear(tab);
        doc_select_all(&tab->doc);
        return 1;
    }
    if (id == CMD_SELECT_LINE) {
        note_mc_clear(tab);
        doc_select_line(&tab->doc);
        return 1;
    }
    if (id == CMD_DUPLICATE_LINE) {
        if (doc_duplicate_selection_or_line(&tab->doc, now_sec)) {
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        return 0;
    }
    if (id == CMD_DELETE_LINE) {
        if (doc_delete_line(&tab->doc, now_sec)) {
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        return 0;
    }
    if (id == CMD_MOVE_LINE_UP || id == CMD_MOVE_LINE_DOWN) {
        if (doc_move_lines(&tab->doc, id == CMD_MOVE_LINE_UP ? -1 : 1, now_sec)) {
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        return 0;
    }
    if (id == CMD_TOGGLE_COMMENT) {
        Str cpfx = (tab->custom_lang_id > 0) ? note_data_lang_comment_prefix(app, tab->custom_lang_id) : STR_EMPTY;
        Str pfx = (cpfx.len > 0) ? cpfx : syn_line_comment_prefix(tab->lang);
        if (pfx.len == 0) pfx = STR("//");
        if (doc_toggle_line_comment(&tab->doc, pfx, now_sec)) {
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        return 0;
    }
    if (id >= CMD_EOL_LF && id <= CMD_EOL_CR) {
        NoteEol eol = (NoteEol)(id - CMD_EOL_LF);
        (void)doc_convert_eol(&tab->doc, eol, now_sec);
        Str elbl = doc_eol_label(eol);
        note_app_set_status_fmt(app, "Converted line endings to %.*s", (i32)elbl.len, elbl.cdata);
        note_cmd_mark_tab_edited(app, tab, now_sec);
        return 1;
    }
    if (id == CMD_TRIM_WHITESPACE) {
        note_app_set_status(app, doc_trim_trailing_whitespace(&tab->doc, now_sec)
                            ? "Trimmed trailing whitespace" : "No trailing whitespace");
        note_cmd_mark_tab_edited(app, tab, now_sec);
        return 1;
    }
    if (id == CMD_SORT_LINES_ASC || id == CMD_SORT_LINES_DESC) {
        b32 desc = (id == CMD_SORT_LINES_DESC);
        note_app_set_status(app, doc_sort_lines(&tab->doc, desc, now_sec)
                            ? (desc ? "Sorted lines (Z → A)" : "Sorted lines (A → Z)")
                            : "Lines already sorted");
        note_cmd_mark_tab_edited(app, tab, now_sec);
        return 1;
    }
    if (id >= CMD_CASE_UPPER && id <= CMD_CASE_TITLE) {
        static const char *const kCaseMsg[NCMD_CASE_COUNT] = {
            "Converted to UPPERCASE",
            "Converted to lowercase",
            "Converted to Title Case",
        };
        NoteCaseMode cm = (NoteCaseMode)(id - CMD_CASE_UPPER);
        (void)doc_transform_case(&tab->doc, cm, now_sec);
        note_app_set_status(app, kCaseMsg[cm]);
        note_cmd_mark_tab_edited(app, tab, now_sec);
        return 1;
    }
    if (id == CMD_INSERT_DATETIME) {
        if ((tab->view_id == VIEW_TABLE || (syn_lang_is_table(tab->lang) && tab->md_wysiwyg)) &&
            !tab->is_diff && !tab->doc.is_binary) {
            return note_table_insert_datetime(app, tab, now_sec);
        }
        char dt_buf[NPREV_FMT_CAP];
        note_format_date_full(os_unix_time_sec(), os_utc_offset_sec(), dt_buf, (isize)sizeof(dt_buf));
        if (dt_buf[0] && doc_insert_text(&tab->doc, str_from_cstr(dt_buf), now_sec, 0)) {
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        return 0;
    }
    return 0;
}
