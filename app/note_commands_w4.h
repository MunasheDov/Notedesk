#pragma once

/*
 * app/note_commands_w4.h — Wave 4 Command Execution & Badge Helpers (Pure C11).
 *
 * Included by app/note_commands.h under NOTE_COMMANDS_IMPL.
 * Handles Word Mode, Export (PDF/RTF/HTML), Find in Open Tabs, Bookmarks,
 * Hex View, Macros, and Text Power Transforms.
 */

enum {
    NCMD_REFLOW_COLS_DEF = 80,
};

static b32 note_cmd_exec_w5_tbl_col(NoteApp *app, NoteTab *tab, NoteCmdId id, f64 now_sec) {
    if (!tab || tab->is_diff || !syn_lang_is_table(tab->lang) || tab->doc.is_binary) {
        note_app_set_status(app, "Column tools require a CSV or TSV file");
        return 0;
    }
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 0;
    i32 col = (ts->ctx_col >= 0) ? ts->ctx_col : ts->cur_col;
    ts->ctx_col = IDX_NONE;
    if (col < 0) col = 0;
    if (id >= CMD_TBL_COL_FMT_AUTO && id <= CMD_TBL_COL_FMT_DATE) {
        NoteColFmt fmt = (NoteColFmt)(COL_FMT_AUTO + (id - CMD_TBL_COL_FMT_AUTO));
        if (note_tbl_apply_col_fmt(app, tab, col, fmt, now_sec)) note_cmd_mark_tab_edited(app, tab, now_sec);
        app->fast_paint.valid = 0;
        return 1;
    }
    if (id >= CMD_TBL_COL_ALIGN_LEFT && id <= CMD_TBL_COL_ALIGN_RIGHT) {
        NoteColAlign al = (NoteColAlign)(COL_ALIGN_LEFT + (id - CMD_TBL_COL_ALIGN_LEFT));
        (void)note_tbl_apply_col_align(tab, col, al);
        app->fast_paint.valid = 0;
        return 1;
    }
    u32 rule = TBL_COL_RULE_TRIM;
    if (id == CMD_TBL_COL_FILL_DOWN) rule = TBL_COL_RULE_FILL_DOWN;
    else if (id == CMD_TBL_COL_DEDUPE) rule = TBL_COL_RULE_DEDUPE_ROW;
    else if (id == CMD_TBL_COL_DROP_EMPTY) rule = TBL_COL_RULE_DROP_EMPTY;
    if (note_tbl_apply_col_rule(app, tab, col, rule, now_sec)) note_cmd_mark_tab_edited(app, tab, now_sec);
    app->fast_paint.valid = 0;
    return 1;
}

static b32 note_cmd_exec_w4_fmt(NoteApp *app, NoteTab *tab, NoteWordFmtCmd cmd, f64 now_sec) {
    if (!tab || tab->is_diff) return 0;
    if (!note_word_exec_fmt(app, cmd, now_sec)) return 0;
    note_cmd_mark_tab_edited(app, tab, now_sec);
    return 1;
}

static b32 note_cmd_exec_w4(NoteApp *app, NoteTab *tab, i32 target_tab, NoteCmdId id, f64 now_sec) {
    switch (id) {
        case CMD_TOGGLE_WORD_MODE:
            note_word_toggle_mode(app);
            return 1;
        case CMD_WORD_BOLD:
            return note_cmd_exec_w4_fmt(app, tab, NOTE_WFMT_BOLD, now_sec);
        case CMD_WORD_ITALIC:
            return note_cmd_exec_w4_fmt(app, tab, NOTE_WFMT_ITALIC, now_sec);
        case CMD_WORD_UNDERLINE:
            return note_cmd_exec_w4_fmt(app, tab, NOTE_WFMT_UNDERLINE, now_sec);
        case CMD_WORD_HIGHLIGHT:
            return note_cmd_exec_w4_fmt(app, tab, NOTE_WFMT_HIGHLIGHT, now_sec);
        case CMD_WORD_PAGE_LAYOUT:
            note_word_toggle_page_layout(app);
            return 1;
        case CMD_WORD_REVEAL_CODES:
            note_word_toggle_reveal_codes(app);
            return 1;
        case CMD_WORD_OUTLINE:
            note_word_toggle_outline(app);
            return 1;
        case CMD_WORD_PAGE_BREAK:
            return note_cmd_exec_w4_fmt(app, tab, NOTE_WFMT_PAGE_BREAK, now_sec);

        case CMD_EXPORT_PDF:
            if (target_tab < 0 || target_tab >= app->tab_count || app->tabs[target_tab].is_diff) return 0;
            return note_app_export_doc(app, target_tab, NOTE_EXPORT_PDF, now_sec);
        case CMD_EXPORT_RTF:
            if (target_tab < 0 || target_tab >= app->tab_count || app->tabs[target_tab].is_diff) return 0;
            return note_app_export_doc(app, target_tab, NOTE_EXPORT_RTF, now_sec);
        case CMD_EXPORT_HTML:
            if (target_tab < 0 || target_tab >= app->tab_count || app->tabs[target_tab].is_diff) return 0;
            return note_app_export_doc(app, target_tab, NOTE_EXPORT_HTML, now_sec);
        case CMD_EXPORT_DOCX:
            if (target_tab < 0 || target_tab >= app->tab_count || app->tabs[target_tab].is_diff) return 0;
            return note_app_export_doc(app, target_tab, NOTE_EXPORT_DOCX, now_sec);
        case CMD_EXPORT_ODT:
            if (target_tab < 0 || target_tab >= app->tab_count || app->tabs[target_tab].is_diff) return 0;
            return note_app_export_doc(app, target_tab, NOTE_EXPORT_ODT, now_sec);
        case CMD_TOGGLE_JSON_TREE:
            note_json_tree_toggle(app);
            return 1;

        case CMD_FIND_IN_TABS:
            note_search_panel_open(app);
            return 1;
        case CMD_TOGGLE_BOOKMARK: {
            if (!tab || tab->is_diff) return 0;
            i64 ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
            b32 on = note_bookmarks_toggle(tab, ln);
            note_app_set_status_fmt(app, on ? "Bookmarked line %lld" : "Removed bookmark on line %lld",
                                    (i64)(ln + 1));
            app->fast_paint.valid = 0;
            return 1;
        }
        case CMD_NEXT_BOOKMARK:
            if (!tab || tab->is_diff) return 0;
            if (!note_bookmarks_step(app, tab, 1)) note_app_set_status(app, "No bookmarks in tab");
            return 1;
        case CMD_PREV_BOOKMARK:
            if (!tab || tab->is_diff) return 0;
            if (!note_bookmarks_step(app, tab, -1)) note_app_set_status(app, "No bookmarks in tab");
            return 1;
        case CMD_CLEAR_BOOKMARKS:
            if (!tab || tab->is_diff) return 0;
            note_bookmarks_clear(tab);
            note_app_set_status(app, "Cleared bookmarks");
            app->fast_paint.valid = 0;
            return 1;
        case CMD_TOGGLE_HEX_VIEW:
            note_hex_toggle(app);
            return 1;
        case CMD_MACRO_RECORD:
            note_macro_toggle_record(app);
            return 1;
        case CMD_MACRO_PLAY:
            if (!tab || tab->is_diff) return 0;
            if (!note_macro_play(app, now_sec)) return 0;
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;

        case CMD_DEDUPE_LINES: {
            if (!tab || tab->is_diff) return 0;
            b32 chg = doc_dedupe_lines(&tab->doc, now_sec);
            note_app_set_status(app, chg ? "Removed duplicate lines" : "No duplicate lines found");
            if (chg) note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        case CMD_REMOVE_BLANK_LINES: {
            if (!tab || tab->is_diff) return 0;
            b32 chg = doc_remove_blank_lines(&tab->doc, now_sec);
            note_app_set_status(app, chg ? "Removed blank lines" : "No blank lines found");
            if (chg) note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        case CMD_JOIN_LINES: {
            if (!tab || tab->is_diff) return 0;
            b32 chg = doc_join_lines(&tab->doc, now_sec);
            if (chg) {
                note_app_set_status(app, "Joined lines");
                note_cmd_mark_tab_edited(app, tab, now_sec);
            }
            return 1;
        }
        case CMD_REFLOW_PARAGRAPH: {
            if (!tab || tab->is_diff) return 0;
            b32 chg = doc_reflow_paragraph(&tab->doc, NCMD_REFLOW_COLS_DEF, now_sec);
            note_app_set_status(app, chg ? "Reflowed paragraph" : "Paragraph unchanged");
            if (chg) note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        case CMD_REVERSE_LINES: {
            if (!tab || tab->is_diff) return 0;
            b32 chg = doc_reverse_lines(&tab->doc, now_sec);
            note_app_set_status(app, chg ? "Reversed line order" : "Lines unchanged");
            if (chg) note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        case CMD_NUMBER_LINES: {
            if (!tab || tab->is_diff) return 0;
            b32 chg = doc_number_lines(&tab->doc, now_sec);
            note_app_set_status(app, chg ? "Numbered lines" : "No lines to number");
            if (chg) note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        }
        case CMD_SPLIT_TOGGLE:
            note_split_toggle(app, 0);
            return 1;
        case CMD_SPLIT_SAME_FILE:
            note_split_toggle(app, 1);
            return 1;
        case CMD_SPLIT_SWITCH_PANE:
            note_split_switch_focus(app);
            return 1;
        case CMD_SPLIT_CLOSE:
            note_split_close(app);
            return 1;
        case CMD_CLEAR_FORMATTING:
            if (!tab || tab->is_diff) return 0;
            if (!note_gdocs_clear_formatting(app, now_sec)) return 0;
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        case CMD_PAINT_FORMAT_COPY:
            note_gdocs_paint_format_copy(app, 0);
            return 1;
        case CMD_PAINT_FORMAT_APPLY:
            if (!tab || tab->is_diff) return 0;
            if (!note_gdocs_paint_format_apply(app, now_sec)) return 0;
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        case CMD_PASTE_PLAIN:
            if (!tab || tab->is_diff) return 0;
            if (!note_gdocs_paste_plain(app, now_sec)) return 0;
            note_cmd_mark_tab_edited(app, tab, now_sec);
            return 1;
        case CMD_INSERT_LINK:
            if (!tab || tab->is_diff) return 0;
            note_gdocs_open_link_popover(app);
            return 1;
        case CMD_ADD_COMMENT:
            if (!tab || tab->is_diff) return 0;
            note_gdocs_open_comment_popover(app);
            return 1;
        case CMD_VERSION_HISTORY:
            if (!tab || tab->is_diff) return 0;
            note_gdocs_open_history_popover(app);
            return 1;
        case CMD_TOGGLE_WORD_COUNT:
            note_gdocs_toggle_word_count(app);
            return 1;
        case CMD_NAV_BACK:
            if (!tab || tab->is_diff) return 0;
            return note_tab_hist_go(app, tab, -1);
        case CMD_NAV_FORWARD:
            if (!tab || tab->is_diff) return 0;
            return note_tab_hist_go(app, tab, 1);
        case CMD_FOCUS_ADDRESS:
            note_app_close_popover(app, 0);
            app->focus = FOCUS_ADDRESS;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_OPEN_HELP_DOCS:
            return note_help_open_uri(app, STR("help://index"), 0);
        case CMD_TOGGLE_HTML_WYSIWYG:
            note_html_wysiwyg_toggle(app);
            return 1;
        case CMD_PIPE_COMMAND:
            if (!tab || tab->is_diff) return 0;
            note_app_close_popover(app, 0);
            app->focus = FOCUS_ADDRESS;
            app->fast_paint.valid = 0;
            note_app_set_status(app, "Type |<command> in the Address Bar and press Enter to pipe");
            return 1;
        case CMD_OPEN_MODE_PICKER:
            if (!tab || tab->is_diff) return 0;
            note_app_toggle_popover(app, POP_MODE);
            return 1;
        case CMD_OPEN_PLUGINS:
            note_app_toggle_popover(app, POP_PLUGINS);
            return 1;
        case CMD_RUN_FILE_TASK:
            return note_tasks_run_active(app, now_sec);
        case CMD_OPEN_TASK_OUTPUT:
            return note_tasks_open_output(app);
        default:
            if (id >= CMD_TBL_COL_FMT_AUTO && id <= CMD_TBL_COL_DROP_EMPTY) {
                return note_cmd_exec_w5_tbl_col(app, tab, id, now_sec);
            }
            return 0;
    }
}

static Str note_cmd_badge_w4(const NoteApp *app, const NoteTab *tab, NoteCmdId id) {
    switch (id) {
        case CMD_TOGGLE_WORD_MODE:
            return (tab && !tab->is_diff && tab->word_mode) ? STR("ON") : STR("OFF");
        case CMD_WORD_PAGE_LAYOUT:
            return (tab && !tab->is_diff && tab->word_page_layout) ? STR("ON") : STR("OFF");
        case CMD_WORD_REVEAL_CODES:
            return app->show_reveal_codes ? STR("ON") : STR("OFF");
        case CMD_WORD_OUTLINE:
            return app->show_outline ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_HEX_VIEW:
            return (tab && !tab->is_diff && tab->hex_mode) ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_JSON_TREE:
            return (tab && !tab->is_diff && tab->view_id == VIEW_JSON_TREE) ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_HTML_WYSIWYG:
            return (tab && !tab->is_diff && tab->view_id == VIEW_HTML_WYSIWYG) ? STR("ON") : STR("OFF");
        case CMD_MACRO_RECORD:
            return app->macro_recording ? STR("REC") : STR("OFF");
        case CMD_SPLIT_TOGGLE:
            return app->split_active ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_WORD_COUNT:
            return app->show_word_count ? STR("ON") : STR("OFF");
        case CMD_PAINT_FORMAT_COPY:
            return app->paint_fmt_active ? STR("ON") : STR_EMPTY;
        default:
            return STR_EMPTY;
    }
}
