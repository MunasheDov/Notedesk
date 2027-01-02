#pragma once

/*
 * app/note_commands_w4.h — Wave 4 Command Execution & Badge Helpers (Pure C11).
 *
 * Included by app/note_commands.h under NOTE_COMMANDS_IMPL.
 * Handles Word Mode, Export (PDF/RTF/HTML), Find in Open Tabs, Bookmarks,
 * Hex View, Macros, and Text Power Transforms.
 */

#include "app/note_sheet_style.h"

enum {
    NCMD_REFLOW_COLS_DEF = 80,
};

b32 note_app_switch_tab(NoteApp *app, i32 idx, f64 now_sec) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count || idx == app->active_tab) return 0;
    NoteTab *prev_t = note_app_active_tab(app);
    if (prev_t && !prev_t->is_diff && prev_t->is_scratch && prev_t->doc.dirty &&
        (prev_t->doc.total_bytes > 0 || prev_t->scratch_has_file)) {
        note_app_flush_scratches_and_undo(app, now_sec, 1);
    }
    app->active_tab = idx;
    if (app->tabs[idx].is_diff) {
        app->find_open = 0;
        app->replace_open = 0;
        app->goto_open = 0;
    } else {
        if (!app->tabs[idx].is_scratch) note_dir_browser_sync_root(app);
    }
    app->fast_paint.valid = 0;
    note_console_on_tab_switched(app, app->tabs[idx].tab_uid);
    note_app_sync_window_title(app);
    note_app_mark_config_dirty(app, 0, now_sec);
    return 1;
}

static b32 note_cmd_exec_w5_tbl_col(NoteApp *app, NoteTab *tab, NoteCmdId id, f64 now_sec) {
    if (!tab || tab->is_diff || !syn_lang_is_table(tab->lang) || tab->doc.is_binary) {
        note_app_set_status(app, "Column tools require a CSV or TSV file");
        return 1;
    }
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 0;
    i32 col = table_col_h_is_valid(ts->ctx_col) ? table_col_h_to_idx0(ts->ctx_col) : ts->cur_col;
    ts->ctx_col = table_col_h_nil();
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

extern b32 doc_find_next_regex_ex(const NoteDoc *d, Str pattern, i64 from_off, b32 case_sensitive,
                                  b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                                  i64 *out_lo, i64 *out_hi, b32 *out_bad_regex,
                                  char *err_out, isize err_cap);

static b32 note_cmd_exec_find_step_ex(NoteApp *app, NoteTab *tab, b32 backward, b32 is_repeat) {
    if (!tab || tab->is_diff || app->find_box.len <= 0) return 0;
    Str query = textbox_str(&app->find_box);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    i64 r_lo = 0;
    i64 r_hi = IDX_NONE;
    if (v3 && v3->find_in_sel && v3->find_sel_hi > v3->find_sel_lo) {
        r_lo = i64_clamp(0, v3->find_sel_lo, tab->doc.total_bytes);
        r_hi = i64_clamp(r_lo, v3->find_sel_hi, tab->doc.total_bytes);
    }
    i64 s_lo = tab->doc.cursor;
    i64 s_hi = tab->doc.cursor;
    (void)doc_sel_range(&tab->doc, &s_lo, &s_hi);
    i64 origin = backward ? s_lo : s_hi;
    i64 m_lo = 0;
    i64 m_hi = 0;
    b32 regex_err = 0;
    char *err_buf = v3 ? v3->find_regex_err_msg : 0;
    isize err_cap = v3 ? (isize)sizeof(v3->find_regex_err_msg) : 0;
    if (err_buf) err_buf[0] = 0;
    b32 hit = app->find_regex
        ? doc_find_next_regex_ex(&tab->doc, query, origin, app->find_case_sensitive,
                                 app->find_whole_word, backward, r_lo, r_hi,
                                 &m_lo, &m_hi, &regex_err, err_buf, err_cap)
        : doc_find_next_range_ex(&tab->doc, query, origin, app->find_case_sensitive,
                                 app->find_whole_word, backward, r_lo, r_hi,
                                 &m_lo, &m_hi);
    app->find_regex_err = app->find_regex ? regex_err : 0;
    if (!hit) {
        app->find_wrap_locked = 0;
        app->find_wrap_lock_dir = 0;
        note_app_set_status(app, regex_err ? "Invalid regular expression" : "No matches found");
        return 1;
    }
    b32 did_wrap = backward ? (m_lo >= origin) : (m_lo < origin);
    if (is_repeat && did_wrap) {
        app->find_wrap_locked = 1;
        app->find_wrap_lock_dir = backward ? -1 : 1;
        note_app_set_status(app, backward ? "Start of file \xE2\x80\x94 press again to wrap"
                                          : "End of file \xE2\x80\x94 press again to wrap");
        return 1;
    }
    app->find_wrap_locked = 0;
    app->find_wrap_lock_dir = 0;
    tab->doc.sel_anchor = m_lo;
    tab->doc.cursor = m_hi;
    tab->doc.has_sel = (m_hi != m_lo) ? 1 : 0;
    note_app_center_cursor(app, tab);
    return 1;
}

static b32 note_cmd_exec_w4_fmt(NoteApp *app, NoteTab *tab, NoteWordFmtCmd cmd, f64 now_sec) {
    if (!tab || tab->is_diff) return 0;
    u64 before_gen = tab->doc.edit_gen;
    if (!note_word_exec_fmt(app, cmd, now_sec)) return 0;
    if (tab->doc.edit_gen != before_gen) note_cmd_mark_tab_edited(app, tab, now_sec);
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
        case CMD_WORD_BLOCKQUOTE:
            return note_cmd_exec_w4_fmt(app, tab, NOTE_WFMT_QUOTE, now_sec);
        case CMD_SPREADSHEET_COND: {
            if (!tab || tab->is_diff || tab->doc.is_binary ||
                (!syn_lang_is_table(tab->lang) && !tab->sheets)) {
                note_app_set_status(app, "Conditional formatting requires a CSV, TSV, or spreadsheet file");
                return 1;
            }
            if (tab->view_id != VIEW_TABLE) (void)note_tab_set_view(app, tab, VIEW_TABLE);
            NoteSheetStyles *st = note_sheet_styles_ensure(tab);
            if (st) {
                st->color_menu = (st->color_menu == (u8)NSH_MENU_COND) ? (u8)NSH_MENU_NONE : (u8)NSH_MENU_COND;
                st->hover_swatch = 0;
                note_app_close_popover(app, 0);
                app->focus = FOCUS_EDITOR;
                app->fast_paint.valid = 0;
                app->immediate_redraw = 1;
                note_app_set_status(app, st->color_menu == (u8)NSH_MENU_COND
                                             ? "Conditional formatting menu opened"
                                             : "Conditional formatting menu closed");
            }
            return 1;
        }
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
            if (app->split_active) note_split_close(app);
            else note_app_set_status(app, "Split View is not active");
            return 1;
        case CMD_CLEAR_FORMATTING:
            if (!tab || tab->is_diff) return 0;
            if (syn_lang_is_code(tab->lang) && !tab->word_mode) {
                note_app_set_status(app, "Formatting requires a Markdown, Word, or plain text document");
                return 1;
            }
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
            if (app->distraction_free) {
                note_app_set_status(app, "Address bar is hidden in Distraction-Free mode (F11)");
                return 1;
            }
            if (app->addr_bar_rect.w <= 0) {
                note_app_set_status(app, "Address bar is hidden \xE2\x80\x94 widen the window or enable Classic Menus");
                return 1;
            }
            (void)note_nav_focus_addr_bar(app, now_sec);
            return 1;
        case CMD_OPEN_HELP_DOCS:
            return note_help_open_uri(app, STR("help://index"), 0);
        case CMD_SPREADSHEET_HELP:
            if (note_help_float_is_open(app) && app->help_sheet_tab) {
                note_help_float_set_open(app, 0, 1);
            } else {
                if (app->popover != POP_NONE && app->popover != POP_HELP) note_app_close_popover(app, 1);
                note_help_float_set_open(app, 1, 1);
            }
            return 1;
        case CMD_TOGGLE_HTML_WYSIWYG:
            note_html_wysiwyg_toggle(app);
            return 1;
        case CMD_PIPE_COMMAND:
            if (!tab || tab->is_diff) return 0;
            if (app->distraction_free) {
                note_app_set_status(app, "Address bar is hidden in Distraction-Free mode (F11)");
                return 1;
            }
            if (app->addr_bar_rect.w <= 0) {
                note_app_set_status(app, "Address bar is hidden \xE2\x80\x94 widen the window or enable Classic Menus to pipe");
                return 1;
            }
            if (note_nav_open_pipe_bar(app, now_sec)) {
                note_app_set_status(app, "Type command after | in the Address Bar and press Enter to pipe");
            }
            return 1;
        case CMD_OPEN_MODE_PICKER:
            if (!tab || tab->is_diff) return 0;
            note_app_toggle_popover(app, POP_MODE);
            return 1;
        case CMD_OPEN_PLUGINS:
            note_app_toggle_popover(app, POP_PLUGINS);
            return 1;
        case CMD_RUN_FILE_TASK:
            (void)note_tasks_run_active(app, now_sec);
            return 1;
        case CMD_OPEN_TASK_OUTPUT:
            return note_tasks_open_output(app);
        case CMD_CONFIGURE_TASKS:
            (void)note_tasks_open_config(app);
            return 1;
        case CMD_TOGGLE_CONSOLE: {
            NoteAppV3State *v3c = app->v3_app ? (NoteAppV3State *)app->v3_app : 0;
            b32 unrendered_auto = (note_console_is_open(app) && app->focus != FOCUS_CONSOLE &&
                                   note_console_span_count(app) > 0 &&
                                   (!v3c || v3c->console_rect.w <= 0)) ? 1 : 0;
            if (unrendered_auto) {
                note_console_toggle(app);
            } else if (note_console_is_open(app)) {
                note_console_set_open(app, 0, 0);
                if (v3c) v3c->console_rect = rect_make(0, 0, 0, 0);
            } else {
                note_console_set_open(app, 1, 1);
            }
            return 1;
        }
        case CMD_FORMAT_DOC: {
            if (!tab || tab->is_diff) return 0;
            u64 before_gen = tab->doc.edit_gen;
            if (note_format_document(app, tab, now_sec, 0) && tab->doc.edit_gen != before_gen) {
                note_cmd_mark_tab_edited(app, tab, now_sec);
            }
            return 1;
        }
        case CMD_PRINT:
            if (!tab || tab->is_diff) return 0;
            note_print_active_tab(app, now_sec);
            return 1;
        case CMD_EXPORT_MENU:
            if (!tab || tab->is_diff) return 0;
            note_app_toggle_popover(app, POP_EXPORT);
            return 1;
        case CMD_TOGGLE_MINIMAP:
            app->show_minimap = !app->show_minimap;
            app->fast_paint.valid = 0;
            note_app_mark_config_dirty(app, 0, now_sec);
            note_app_set_status(app, app->show_minimap ? "Minimap: On" : "Minimap: Off");
            return 1;
        case CMD_TOGGLE_DIR_BROWSER:
            app->show_dir_browser = !app->show_dir_browser;
            if (app->show_dir_browser) note_dir_browser_sync_root(app);
            app->fast_paint.valid = 0;
            note_app_mark_config_dirty(app, 0, now_sec);
            note_app_set_status(app, app->show_dir_browser ? "Folder sidebar: On" : "Folder sidebar: Off");
            return 1;
        case CMD_TOGGLE_VISUAL_PREVIEW: {
            if (!tab || tab->is_diff) return 0;
            if (tab->view_id != VIEW_VISUAL_PREVIEW && !note_tab_supports_visual_preview(tab)) {
                note_app_set_status(app, "Visual Preview requires an SVG, DOT, OBJ, MTL, GLB, GLTF, STL, or PLY file");
                return 1;
            }
            NoteViewId off_v = tab->doc.is_binary ? VIEW_HEX : VIEW_RAW;
            NoteViewId next_v = (tab->view_id == VIEW_VISUAL_PREVIEW) ? off_v : VIEW_VISUAL_PREVIEW;
            if (!note_tab_set_view(app, tab, next_v)) return 1;
            b32 is_3d = note_path_is_3d_model(tab->path);
            note_app_set_status(app, next_v == VIEW_VISUAL_PREVIEW
                                         ? (is_3d ? "3D Preview: On" : "Visual Preview: On")
                                         : (tab->doc.is_binary ? "Hex View" : "Code Only"));
            return 1;
        }
        case CMD_TOGGLE_BIN_VIEW: {
            if (!tab || tab->is_diff) return 0;
            if (!tab->doc.is_binary && tab->codec_id != CODEC_ID_BIN &&
                tab->view_id != VIEW_BIN_INFO && tab->view_id != VIEW_HEX) {
                note_app_set_status(app, "Binary Inspector requires a binary file");
                return 1;
            }
            NoteViewId next_v = (tab->view_id == VIEW_BIN_INFO) ? VIEW_HEX : VIEW_BIN_INFO;
            if (!note_tab_set_view(app, tab, next_v)) return 1;
            note_app_set_status(app, next_v == VIEW_BIN_INFO ? "Binary Inspector" : "Hex View");
            return 1;
        }
        case CMD_DEFAULT_APPS_SETUP:
            note_app_toggle_popover(app, POP_FIRST_RUN);
            return 1;
        case CMD_SESSIONS:
            note_app_toggle_popover(app, POP_SESSIONS);
            return 1;
        case CMD_SESSIONS_QUICK:
            note_app_toggle_popover(app, POP_SESSIONS_QUICK);
            return 1;
        case CMD_UNDO_DELETE_SESSION:
            if (!note_named_sess_undo_delete(app)) {
                note_app_set_status(app, "No deleted session to restore");
            }
            return 1;
        case CMD_TAB_1:
        case CMD_TAB_2:
        case CMD_TAB_3:
        case CMD_TAB_4:
        case CMD_TAB_5:
        case CMD_TAB_6:
        case CMD_TAB_7:
        case CMD_TAB_8: {
            i32 idx = (i32)(id - CMD_TAB_1);
            return (idx < app->tab_count) ? note_app_switch_tab(app, idx, now_sec) : 0;
        }
        case CMD_TAB_LAST:
            return (app->tab_count > 0) ? note_app_switch_tab(app, app->tab_count - 1, now_sec) : 0;
        case CMD_ABOUT:
            note_app_toggle_popover(app, POP_ABOUT);
            return 1;
        case CMD_ADD_NEXT_OCCURRENCE:
            if (!tab || tab->is_diff) return 0;
            if (!note_mc_add_next_occurrence(app, tab)) return 0;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_ADD_CURSOR_UP:
            if (!tab || tab->is_diff) return 0;
            if (!note_mc_add_vertical(app, tab, -1)) return 0;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_ADD_CURSOR_DOWN:
            if (!tab || tab->is_diff) return 0;
            if (!note_mc_add_vertical(app, tab, 1)) return 0;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_FIND_IN_FOLDER:
            note_proj_search_open(app);
            return 1;
        case CMD_FOLD_TOGGLE:
            if (!tab || tab->is_diff) return 0;
            note_fold_toggle_cur(app, tab);
            app->fast_paint.valid = 0;
            return 1;
        case CMD_FOLD_ALL:
            if (!tab || tab->is_diff) return 0;
            note_fold_all(app, tab, 1);
            app->fast_paint.valid = 0;
            return 1;
        case CMD_UNFOLD_ALL:
            if (!tab || tab->is_diff) return 0;
            note_fold_all(app, tab, 0);
            app->fast_paint.valid = 0;
            return 1;
        case CMD_TOGGLE_SPELL_CHECK:
            note_spell_toggle(app);
            return 1;
        case CMD_QUICK_OPEN:
            note_app_open_quick_open(app);
            return 1;
        case CMD_GOTO_SYMBOL:
            if (!tab || tab->is_diff) return 0;
            note_app_open_goto_symbol(app);
            return 1;
        case CMD_MC_SELECT_ALL_OCC:
            if (!tab || tab->is_diff) return 0;
            if (!note_mc_select_all_occurrences(app, tab)) return 0;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_MC_ADD_LINE_ENDS:
            if (!tab || tab->is_diff) return 0;
            if (!note_mc_add_line_ends(app, tab)) return 0;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_MC_SKIP_OCCURRENCE:
            if (!tab || tab->is_diff) return 0;
            if (!note_mc_skip_last_occurrence(app, tab)) return 0;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_MC_UNDO_CURSOR:
            if (!tab || tab->is_diff) return 0;
            if (!note_mc_undo_last_cursor(app, tab)) return 0;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_OPEN_ENCODING:
            if (!tab || tab->is_diff) return 0;
            note_app_toggle_popover(app, POP_ENCODING);
            return 1;
        case CMD_CASE_CAMEL:
        case CMD_CASE_SNAKE:
        case CMD_CASE_KEBAB:
            if (!tab || tab->is_diff) return 0;
            if (doc_transform_ident_case(&tab->doc, (i32)(id - CMD_CASE_CAMEL), now_sec)) {
                note_cmd_mark_tab_edited(app, tab, now_sec);
                note_app_set_status(app, id == CMD_CASE_CAMEL ? "Converted to camelCase"
                                       : (id == CMD_CASE_SNAKE ? "Converted to snake_case"
                                                               : "Converted to kebab-case"));
            }
            return 1;
        case CMD_SORT_LINES_NOCASE:
        case CMD_SORT_LINES_NUMERIC:
            if (!tab || tab->is_diff) return 0;
            if (doc_sort_lines_ex(&tab->doc, 0, id == CMD_SORT_LINES_NOCASE, id == CMD_SORT_LINES_NUMERIC, now_sec)) {
                note_cmd_mark_tab_edited(app, tab, now_sec);
                note_app_set_status(app, id == CMD_SORT_LINES_NUMERIC ? "Sorted lines numerically"
                                                                      : "Sorted lines (case-insensitive)");
            }
            return 1;
        case CMD_INSERT_LINE_BELOW:
        case CMD_INSERT_LINE_ABOVE:
            if (!tab || tab->is_diff) return 0;
            if (doc_insert_line_rel(&tab->doc, id == CMD_INSERT_LINE_ABOVE, app->auto_indent, now_sec)) {
                note_cmd_mark_tab_edited(app, tab, now_sec);
            }
            return 1;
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
        case CMD_TOGGLE_MINIMAP:
            return app->show_minimap ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_DIR_BROWSER:
            return app->show_dir_browser ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_VISUAL_PREVIEW:
            return (tab && !tab->is_diff && tab->view_id == VIEW_VISUAL_PREVIEW) ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_BIN_VIEW:
            return (tab && !tab->is_diff && tab->view_id == VIEW_BIN_INFO) ? STR("ON") : STR("OFF");
        case CMD_PAINT_FORMAT_COPY:
            return app->paint_fmt_active ? STR("ON") : STR_EMPTY;
        case CMD_TOGGLE_SPELL_CHECK:
            return app->spell_check ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_CONSOLE:
            return note_console_is_open(app) ? STR("ON") : STR("OFF");
        default:
            return STR_EMPTY;
    }
}
