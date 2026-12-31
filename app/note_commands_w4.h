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
        default:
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
        case CMD_MACRO_RECORD:
            return app->macro_recording ? STR("REC") : STR("OFF");
        default:
            return STR_EMPTY;
    }
}
