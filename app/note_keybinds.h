#pragma once

/*
 * app/note_keybinds.h — Custom Keybinding Registry, Formatting, Conflict Detection
 * & Sparse [keybindings] INI Persistence (Pure C11).
 * Included exclusively by app/note_config.c. Zero libc, zero POSIX, Win64 stack safe.
 */

#include "app/note_commands.h"

enum {
    NOTE_KB_MOD_MASK  = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
    NOTE_KB_FMT_CAP   = 64,
    NOTE_KB_CMD_CAP   = 28,
    NOTE_KB_KEY_CAP   = 16,
};

typedef struct {
    u32  id;
    char name[NOTE_KB_CMD_CAP];
} NoteCmdNameEntry;

typedef struct {
    OS_Key key;
    char   name[NOTE_KB_KEY_CAP];
} NoteKeyNameEntry;

static const NoteCmdNameEntry kNoteCmdNames[] = {
    /* File */
    { CMD_NEW_SCRATCH,             "new_scratch" },
    { CMD_OPEN_FILE,               "open_file" },
    { CMD_SAVE,                    "save" },
    { CMD_SAVE_AS,                 "save_as" },
    { CMD_CLOSE_TAB,               "close_tab" },
    { CMD_REOPEN_CLOSED_TAB,       "reopen_closed_tab" },
    { CMD_RELOAD_FILE,             "reload_file" },
    { CMD_CLOSE_OTHER_TABS,        "close_other_tabs" },
    { CMD_NEXT_TAB,                "next_tab" },
    { CMD_PREV_TAB,                "prev_tab" },
    { CMD_TAB_1,                   "tab_1" },
    { CMD_TAB_2,                   "tab_2" },
    { CMD_TAB_3,                   "tab_3" },
    { CMD_TAB_4,                   "tab_4" },
    { CMD_TAB_5,                   "tab_5" },
    { CMD_TAB_6,                   "tab_6" },
    { CMD_TAB_7,                   "tab_7" },
    { CMD_TAB_8,                   "tab_8" },
    { CMD_TAB_LAST,                "tab_last" },
    { CMD_OPEN_RECENT,             "open_recent" },
    { CMD_SESSIONS,                "sessions" },
    { CMD_OPEN_SCRATCH_FOLDER,     "open_scratch_folder" },

    /* Edit */
    { CMD_UNDO,                    "undo" },
    { CMD_REDO,                    "redo" },
    { CMD_CUT,                     "cut" },
    { CMD_COPY,                    "copy" },
    { CMD_PASTE,                   "paste" },
    { CMD_SELECT_ALL,              "select_all" },
    { CMD_SELECT_LINE,             "select_line" },
    { CMD_DUPLICATE_LINE,          "duplicate_line" },
    { CMD_DELETE_LINE,             "delete_line" },
    { CMD_MOVE_LINE_UP,            "move_line_up" },
    { CMD_MOVE_LINE_DOWN,          "move_line_down" },
    { CMD_TOGGLE_COMMENT,          "toggle_comment" },
    { CMD_EOL_LF,                  "eol_lf" },
    { CMD_EOL_CRLF,                "eol_crlf" },
    { CMD_EOL_CR,                  "eol_cr" },
    { CMD_TRIM_WHITESPACE,         "trim_whitespace" },
    { CMD_SORT_LINES_ASC,          "sort_lines_asc" },
    { CMD_SORT_LINES_DESC,         "sort_lines_desc" },
    { CMD_CASE_UPPER,              "case_upper" },
    { CMD_CASE_LOWER,              "case_lower" },
    { CMD_CASE_TITLE,              "case_title" },
    { CMD_INSERT_DATETIME,         "insert_datetime" },

    /* Search */
    { CMD_OPEN_PALETTE,            "open_palette" },
    { CMD_FIND,                    "find" },
    { CMD_FIND_REPLACE,            "find_replace" },
    { CMD_FIND_NEXT,               "find_next" },
    { CMD_FIND_PREV,               "find_prev" },
    { CMD_GOTO_LINE,               "goto_line" },

    /* Markdown */
    { CMD_TOGGLE_MD_WYSIWYG,       "toggle_md_wysiwyg" },
    { CMD_TOGGLE_CHECKBOX,         "toggle_checkbox" },

    /* Table */
    { CMD_TABLE_TOGGLE_HEADER,     "table_toggle_header" },
    { CMD_TABLE_SORT_ASC,          "table_sort_asc" },
    { CMD_TABLE_SORT_DESC,         "table_sort_desc" },
    { CMD_TABLE_INSERT_ROW_ABOVE,  "table_insert_row_above" },
    { CMD_TABLE_INSERT_ROW_BELOW,  "table_insert_row_below" },
    { CMD_TABLE_DELETE_ROW,        "table_delete_row" },
    { CMD_TABLE_INSERT_COL_LEFT,   "table_insert_col_left" },
    { CMD_TABLE_INSERT_COL_RIGHT,  "table_insert_col_right" },
    { CMD_TABLE_DELETE_COL,        "table_delete_col" },

    /* View */
    { CMD_TOGGLE_DISTRACTION_FREE, "toggle_distraction_free" },
    { CMD_TOGGLE_WORD_WRAP,        "toggle_word_wrap" },
    { CMD_TOGGLE_LINE_NUMBERS,     "toggle_line_numbers" },
    { CMD_TOGGLE_WHITESPACE,       "toggle_whitespace" },
    { CMD_TOGGLE_SYNTAX,           "toggle_syntax" },
    { CMD_TOGGLE_AUTO_INDENT,      "toggle_auto_indent" },
    { CMD_TOGGLE_SMART_WRAP,       "toggle_smart_wrap" },
    { CMD_TOGGLE_SMOOTH_SCROLL,    "toggle_smooth_scroll" },
    { CMD_FONT_SIZE_INC,           "font_size_inc" },
    { CMD_FONT_SIZE_DEC,           "font_size_dec" },
    { CMD_FONT_SIZE_RESET,         "font_size_reset" },
    { CMD_OPEN_HELP,               "open_help" },
    { CMD_SPREADSHEET_HELP,        "spreadsheet_help" },
    { CMD_OPEN_CHANGELOG,          "open_changelog" },

    /* Theme */
    { CMD_THEME_DARK,              "theme_dark" },
    { CMD_THEME_LIGHT,             "theme_light" },
    { CMD_THEME_MIDNIGHT,          "theme_midnight" },
    { CMD_THEME_HIGH_CONTRAST,     "theme_high_contrast" },
    { CMD_THEME_CYCLE,             "theme_cycle" },

    /* Margin */
    { CMD_MARGIN_OFF,              "margin_off" },
    { CMD_MARGIN_AUTO,             "margin_auto" },
    { CMD_MARGIN_COMPACT,          "margin_compact" },
    { CMD_MARGIN_BALANCED,         "margin_balanced" },
    { CMD_MARGIN_WIDE,             "margin_wide" },

    /* Settings */
    { CMD_OPEN_SETTINGS,           "open_settings" },
    { CMD_OPEN_KEYBINDS,           "open_keybinds" },
    { CMD_OPEN_TOOLS,              "open_tools" },
    { CMD_OPEN_LANG,               "open_lang" },
    { CMD_OPEN_INDENT,             "open_indent" },
    { CMD_OPEN_UPDATER,            "open_updater" },
    { CMD_TOGGLE_RESTORE_SESSION,  "toggle_restore_session" },
    { CMD_TOGGLE_AGENT_IPC,        "toggle_agent_ipc" },
    { CMD_REGISTER_OPEN_WITH,      "register_open_with" },

    /* Agent */
    { CMD_OVERLAY_NEXT,            "overlay_next" },
    { CMD_OVERLAY_PREV,            "overlay_prev" },
    { CMD_OVERLAY_CLEAR,           "overlay_clear" },

    /* Compare / Diff */
    { CMD_DIFF_COMPARE,            "diff_compare" },
    { CMD_DIFF_WITH_SAVED,         "diff_with_saved" },
    { CMD_DIFF_WITH_CLIPBOARD,     "diff_with_clipboard" },
    { CMD_DIFF_NEXT_HUNK,          "diff_next_hunk" },
    { CMD_DIFF_PREV_HUNK,          "diff_prev_hunk" },
    { CMD_DIFF_TOGGLE_UNIFIED,     "diff_toggle_unified" },
    { CMD_DIFF_CLOSE,              "diff_close" },

    /* Word Mode */
    { CMD_TOGGLE_WORD_MODE,        "toggle_word_mode" },
    { CMD_WORD_BOLD,               "word_bold" },
    { CMD_WORD_ITALIC,             "word_italic" },
    { CMD_WORD_UNDERLINE,          "word_underline" },
    { CMD_WORD_HIGHLIGHT,          "word_highlight" },
    { CMD_WORD_PAGE_LAYOUT,        "word_page_layout" },
    { CMD_WORD_REVEAL_CODES,       "word_reveal_codes" },
    { CMD_WORD_OUTLINE,            "word_outline" },
    { CMD_WORD_PAGE_BREAK,         "word_page_break" },

    /* Export */
    { CMD_EXPORT_PDF,              "export_pdf" },
    { CMD_EXPORT_RTF,              "export_rtf" },
    { CMD_EXPORT_HTML,             "export_html" },

    /* Editor Blindspots */
    { CMD_FIND_IN_TABS,            "find_in_tabs" },
    { CMD_TOGGLE_BOOKMARK,         "toggle_bookmark" },
    { CMD_NEXT_BOOKMARK,           "next_bookmark" },
    { CMD_PREV_BOOKMARK,           "prev_bookmark" },
    { CMD_CLEAR_BOOKMARKS,         "clear_bookmarks" },
    { CMD_TOGGLE_HEX_VIEW,         "toggle_hex_view" },
    { CMD_MACRO_RECORD,            "macro_record" },
    { CMD_MACRO_PLAY,              "macro_play" },

    /* Text Power Transforms */
    { CMD_DEDUPE_LINES,            "dedupe_lines" },
    { CMD_REMOVE_BLANK_LINES,      "remove_blank_lines" },
    { CMD_JOIN_LINES,              "join_lines" },
    { CMD_REFLOW_PARAGRAPH,        "reflow_paragraph" },
    { CMD_REVERSE_LINES,           "reverse_lines" },
    { CMD_NUMBER_LINES,            "number_lines" },

    /* Split View & Google Docs UX */
    { CMD_SPLIT_TOGGLE,            "split_toggle" },
    { CMD_SPLIT_SAME_FILE,         "split_same_file" },
    { CMD_SPLIT_SWITCH_PANE,       "split_switch_pane" },
    { CMD_SPLIT_CLOSE,             "split_close" },
    { CMD_CLEAR_FORMATTING,        "clear_formatting" },
    { CMD_PAINT_FORMAT_COPY,       "paint_format_copy" },
    { CMD_PAINT_FORMAT_APPLY,      "paint_format_apply" },
    { CMD_PASTE_PLAIN,             "paste_plain" },
    { CMD_INSERT_LINK,             "insert_link" },
    { CMD_ADD_COMMENT,             "add_comment" },
    { CMD_VERSION_HISTORY,         "version_history" },
    { CMD_TOGGLE_WORD_COUNT,       "toggle_word_count" },

    /* Table Column Header Tools */
    { CMD_TBL_COL_FMT_AUTO,        "tbl_col_fmt_auto" },
    { CMD_TBL_COL_FMT_TEXT,        "tbl_col_fmt_text" },
    { CMD_TBL_COL_FMT_NUM,         "tbl_col_fmt_num" },
    { CMD_TBL_COL_FMT_CURRENCY,    "tbl_col_fmt_currency" },
    { CMD_TBL_COL_FMT_PCT,         "tbl_col_fmt_pct" },
    { CMD_TBL_COL_FMT_DATE,        "tbl_col_fmt_date" },
    { CMD_TBL_COL_ALIGN_LEFT,      "tbl_col_align_left" },
    { CMD_TBL_COL_ALIGN_CENTER,    "tbl_col_align_center" },
    { CMD_TBL_COL_ALIGN_RIGHT,     "tbl_col_align_right" },
    { CMD_TBL_COL_TRIM,            "tbl_col_trim" },
    { CMD_TBL_COL_FILL_DOWN,       "tbl_col_fill_down" },
    { CMD_TBL_COL_DEDUPE,          "tbl_col_dedupe" },
    { CMD_TBL_COL_DROP_EMPTY,      "tbl_col_drop_empty" },
    { CMD_RUN_FILE_TASK,           "run_file_task" },
    { CMD_OPEN_TASK_OUTPUT,        "open_task_output" },
    { CMD_CONFIGURE_TASKS,         "configure_tasks" },
    { CMD_TOGGLE_CONSOLE,          "toggle_console" },
    { CMD_OPEN_THEME_STUDIO,       "open_theme_studio" },
    { CMD_OPEN_PLUGINS,            "open_plugins" },
    { CMD_EXPORT_DOCX,             "export_docx" },
    { CMD_EXPORT_ODT,              "export_odt" },
    { CMD_TOGGLE_JSON_TREE,        "toggle_json_tree" },
    { CMD_NAV_BACK,                "nav_back" },
    { CMD_NAV_FORWARD,             "nav_forward" },
    { CMD_FOCUS_ADDRESS,           "focus_address" },
    { CMD_OPEN_HELP_DOCS,          "open_help_docs" },
    { CMD_TOGGLE_HTML_WYSIWYG,     "toggle_html_wysiwyg" },
    { CMD_PIPE_COMMAND,            "pipe_command" },
    { CMD_OPEN_MODE_PICKER,        "open_mode_picker" },
    { CMD_FORMAT_DOC,              "format_doc" },
    { CMD_PRINT,                   "print" },
    { CMD_EXPORT_MENU,             "export_menu" },
    { CMD_TOGGLE_MINIMAP,          "toggle_minimap" },
    { CMD_TOGGLE_DIR_BROWSER,      "toggle_dir_browser" },
    { CMD_TOGGLE_VISUAL_PREVIEW,   "toggle_visual_preview" },
    { CMD_TOGGLE_BIN_VIEW,         "toggle_bin_view" },
    { CMD_DEFAULT_APPS_SETUP,      "default_apps_setup" },
    { CMD_ABOUT,                   "about" },
    { CMD_ADD_NEXT_OCCURRENCE,     "add_next_occurrence" },
    { CMD_ADD_CURSOR_UP,           "add_cursor_up" },
    { CMD_ADD_CURSOR_DOWN,         "add_cursor_down" },
    { CMD_FIND_IN_FOLDER,          "find_in_folder" },
    { CMD_FOLD_TOGGLE,             "fold_toggle" },
    { CMD_FOLD_ALL,                "fold_all" },
    { CMD_UNFOLD_ALL,              "unfold_all" },
    { CMD_TOGGLE_SPELL_CHECK,      "toggle_spell_check" },
    { CMD_QUICK_OPEN,              "quick_open" },
    { CMD_GOTO_SYMBOL,             "goto_symbol" },
    { CMD_MC_SELECT_ALL_OCC,       "mc_select_all_occurrences" },
    { CMD_MC_ADD_LINE_ENDS,        "mc_add_line_ends" },
    { CMD_MC_SKIP_OCCURRENCE,      "mc_skip_occurrence" },
    { CMD_MC_UNDO_CURSOR,          "mc_undo_cursor" },
    { CMD_OPEN_ENCODING,           "open_encoding" },
    { CMD_CASE_CAMEL,              "case_camel" },
    { CMD_CASE_SNAKE,              "case_snake" },
    { CMD_CASE_KEBAB,              "case_kebab" },
    { CMD_SORT_LINES_NOCASE,       "sort_lines_nocase" },
    { CMD_SORT_LINES_NUMERIC,      "sort_lines_numeric" },
    { CMD_INSERT_LINE_BELOW,       "insert_line_below" },
    { CMD_INSERT_LINE_ABOVE,       "insert_line_above" },
    { CMD_WORD_BLOCKQUOTE,         "word_blockquote" },
    { CMD_SPREADSHEET_COND,        "spreadsheet_cond" },
    { CMD_SESSIONS_QUICK,          "sessions_quick" },
    { CMD_UNDO_DELETE_SESSION,     "undo_delete_session" },
};

static const NoteKeyNameEntry kNoteKeyNames[] = {
    { OS_KEY_BACKSPACE, "Backspace" },
    { OS_KEY_DELETE,    "Delete" },
    { OS_KEY_RETURN,    "Enter" },
    { OS_KEY_ESCAPE,    "Escape" },
    { OS_KEY_TAB,       "Tab" },
    { OS_KEY_SPACE,     "Space" },
    { OS_KEY_LEFT,      "Left" },
    { OS_KEY_RIGHT,     "Right" },
    { OS_KEY_UP,        "Up" },
    { OS_KEY_DOWN,      "Down" },
    { OS_KEY_HOME,      "Home" },
    { OS_KEY_END,       "End" },
    { OS_KEY_PAGE_UP,   "PageUp" },
    { OS_KEY_PAGE_DOWN, "PageDown" },
    { OS_KEY_F1,        "F1" },
    { OS_KEY_F2,        "F2" },
    { OS_KEY_F3,        "F3" },
    { OS_KEY_F5,        "F5" },
    { OS_KEY_F7,        "F7" },
    { OS_KEY_F10,       "F10" },
    { OS_KEY_F11,       "F11" },
    { OS_KEY_F12,       "F12" },
    { OS_KEY_PLUS,      "+" },
    { OS_KEY_MINUS,     "-" },
    { OS_KEY_ZERO,      "0" },
    { OS_KEY_1,         "1" },
    { OS_KEY_2,         "2" },
    { OS_KEY_3,         "3" },
    { OS_KEY_4,         "4" },
    { OS_KEY_5,         "5" },
    { OS_KEY_6,         "6" },
    { OS_KEY_7,         "7" },
    { OS_KEY_8,         "8" },
    { OS_KEY_9,         "9" },
    { OS_KEY_SLASH,     "/" },
    { OS_KEY_BACKSLASH, "\\" },
    { OS_KEY_COMMA,     "," },
    { OS_KEY_PERIOD,    "." },
    { OS_KEY_LBRACKET,  "[" },
    { OS_KEY_RBRACKET,  "]" },
    { OS_KEY_A,         "A" },
    { OS_KEY_B,         "B" },
    { OS_KEY_C,         "C" },
    { OS_KEY_D,         "D" },
    { OS_KEY_E,         "E" },
    { OS_KEY_F,         "F" },
    { OS_KEY_G,         "G" },
    { OS_KEY_H,         "H" },
    { OS_KEY_I,         "I" },
    { OS_KEY_J,         "J" },
    { OS_KEY_K,         "K" },
    { OS_KEY_L,         "L" },
    { OS_KEY_M,         "M" },
    { OS_KEY_N,         "N" },
    { OS_KEY_O,         "O" },
    { OS_KEY_P,         "P" },
    { OS_KEY_Q,         "Q" },
    { OS_KEY_R,         "R" },
    { OS_KEY_S,         "S" },
    { OS_KEY_T,         "T" },
    { OS_KEY_U,         "U" },
    { OS_KEY_V,         "V" },
    { OS_KEY_W,         "W" },
    { OS_KEY_X,         "X" },
    { OS_KEY_Y,         "Y" },
    { OS_KEY_Z,         "Z" },
    { OS_KEY_BACK_NAV,  "Back" },
    { OS_KEY_FWD_NAV,   "Forward" },
};

static const NoteKeyNameEntry kNoteKeyAliases[] = {
    { OS_KEY_BACKSPACE, "Bksp" },
    { OS_KEY_BACKSPACE, "BS" },
    { OS_KEY_DELETE,    "Del" },
    { OS_KEY_RETURN,    "Return" },
    { OS_KEY_ESCAPE,    "Esc" },
    { OS_KEY_PAGE_UP,   "PgUp" },
    { OS_KEY_PAGE_DOWN, "PgDn" },
    { OS_KEY_PLUS,      "Plus" },
    { OS_KEY_PLUS,      "Equal" },
    { OS_KEY_PLUS,      "=" },
    { OS_KEY_MINUS,     "Minus" },
    { OS_KEY_ZERO,      "Zero" },
    { OS_KEY_SLASH,     "Slash" },
    { OS_KEY_LBRACKET,  "BracketLeft" },
    { OS_KEY_LBRACKET,  "LBracket" },
    { OS_KEY_RBRACKET,  "BracketRight" },
    { OS_KEY_RBRACKET,  "RBracket" },
    { OS_KEY_BACK_NAV,  "BackNav" },
    { OS_KEY_FWD_NAV,   "FwdNav" },
};

const char *note_cmd_id_name(u32 cmd_id) {
    for (isize i = 0; i < countof(kNoteCmdNames); ++i) {
        if (kNoteCmdNames[i].id == cmd_id) return kNoteCmdNames[i].name;
    }
    return 0;
}

u32 note_cmd_id_from_name(Str name) {
    Str t = str_trim(name);
    if (t.len <= 0) return CMD_NONE;
    for (isize i = 0; i < countof(kNoteCmdNames); ++i) {
        if (str_eq_nocase(t, str_from_cstr(kNoteCmdNames[i].name))) {
            return kNoteCmdNames[i].id;
        }
    }
    return CMD_NONE;
}

i32 note_keybinds_cmd_name_dup_count(void) {
    i32 dups = 0;
    for (isize i = 0; i < countof(kNoteCmdNames); ++i) {
        for (isize j = i + 1; j < countof(kNoteCmdNames); ++j) {
            if (kNoteCmdNames[i].id == kNoteCmdNames[j].id ||
                str_eq_nocase(str_from_cstr(kNoteCmdNames[i].name),
                              str_from_cstr(kNoteCmdNames[j].name))) {
                dups++;
            }
        }
    }
    return dups;
}

static const char *note_kb_key_name(OS_Key key) {
    for (isize i = 0; i < countof(kNoteKeyNames); ++i) {
        if (kNoteKeyNames[i].key == key) return kNoteKeyNames[i].name;
    }
    return 0;
}

static OS_Key note_kb_parse_key_token(Str tok) {
    Str t = str_trim(tok);
    if (t.len <= 0) return OS_KEY_NONE;
    for (isize i = 0; i < countof(kNoteKeyNames); ++i) {
        if (str_eq_nocase(t, str_from_cstr(kNoteKeyNames[i].name))) {
            return kNoteKeyNames[i].key;
        }
    }
    for (isize i = 0; i < countof(kNoteKeyAliases); ++i) {
        if (str_eq_nocase(t, str_from_cstr(kNoteKeyAliases[i].name))) {
            return kNoteKeyAliases[i].key;
        }
    }
    return OS_KEY_NONE;
}

static u32 note_kb_parse_mod_token(Str tok) {
    if (str_eq_nocase(tok, STR("ctrl")) || str_eq_nocase(tok, STR("control"))) return OS_MOD_CTRL;
    if (str_eq_nocase(tok, STR("alt"))) return OS_MOD_ALT;
    if (str_eq_nocase(tok, STR("shift"))) return OS_MOD_SHIFT;
    return 0;
}

Str note_keybinds_format(OS_Key key, u32 mods, b32 unbound, char *buf, isize cap) {
    if (!buf || cap <= 0) return STR_EMPTY;
    buf[0] = 0;
    if (unbound) {
        isize n = cstr_copy_cstr(buf, cap, "None");
        return str_make(buf, n);
    }
    if (key == OS_KEY_NONE) return STR_EMPTY;
    const char *kname = note_kb_key_name(key);
    if (!kname) return STR_EMPTY;

    StrBuf sb = sb_from_buf(buf, cap);
    if ((mods & OS_MOD_CTRL) != 0) sb_cstr(&sb, "Ctrl+");
    if ((mods & OS_MOD_ALT) != 0) sb_cstr(&sb, "Alt+");
    if ((mods & OS_MOD_SHIFT) != 0) sb_cstr(&sb, "Shift+");
    sb_cstr(&sb, kname);
    return str_make(sb.buf, sb.len);
}

b32 note_keybinds_parse(Str s, OS_Key *out_key, u32 *out_mods, b32 *out_unbound) {
    if (out_key) *out_key = OS_KEY_NONE;
    if (out_mods) *out_mods = 0;
    if (out_unbound) *out_unbound = 0;

    Str rem = str_trim(s);
    if (rem.len <= 0) return 0;
    if (str_eq_nocase(rem, STR("none")) || str_eq_nocase(rem, STR("unbound"))) {
        if (out_unbound) *out_unbound = 1;
        return 1;
    }

    u32 mods = 0;
    while (rem.len > 1) {
        isize plus_pos = IDX_NONE;
        for (isize i = 0; i < rem.len; ++i) {
            if (rem.data[i] == '+') {
                plus_pos = i;
                break;
            }
        }
        if (plus_pos <= 0) break;
        Str tok = str_trim(str_slice(rem, 0, plus_pos));
        u32 mb = note_kb_parse_mod_token(tok);
        if (mb == 0) break;
        mods |= mb;
        rem = str_trim(str_slice(rem, plus_pos + 1, rem.len));
    }

    OS_Key k = note_kb_parse_key_token(rem);
    if (k == OS_KEY_NONE) return 0;
    if (out_key) *out_key = k;
    if (out_mods) *out_mods = mods & (u32)NOTE_KB_MOD_MASK;
    if (out_unbound) *out_unbound = 0;
    return 1;
}

static void note_keybinds_put(NoteApp *app, u32 cmd_id, OS_Key key, u32 mods, b32 unbound) {
    if (!app || cmd_id == CMD_NONE || cmd_id >= CMD_COUNT) return;
    if (!app->keybinds) {
        usize bytes = (usize)NOTE_MAX_KEYBINDS * sizeof(NoteKeybindOverride);
        app->keybinds = (NoteKeybindOverride *)os_mem_alloc(bytes);
        if (!app->keybinds) return;
        mem_zero(app->keybinds, bytes);
    }
    u32 norm_mods = unbound ? 0u : (mods & (u32)NOTE_KB_MOD_MASK);
    OS_Key norm_key = unbound ? OS_KEY_NONE : key;
    b32 norm_unb = unbound ? 1 : 0;

    for (i32 i = 0; i < app->keybind_count && i < NOTE_MAX_KEYBINDS; ++i) {
        if (app->keybinds[i].cmd_id == cmd_id) {
            app->keybinds[i].key = norm_key;
            app->keybinds[i].mods = norm_mods;
            app->keybinds[i].unbound = norm_unb;
            return;
        }
    }
    if (app->keybind_count >= NOTE_MAX_KEYBINDS) return;
    NoteKeybindOverride *slot = &app->keybinds[app->keybind_count++];
    slot->cmd_id = cmd_id;
    slot->key = norm_key;
    slot->mods = norm_mods;
    slot->unbound = norm_unb;
}

void note_keybinds_set(NoteApp *app, u32 cmd_id, OS_Key key, u32 mods, b32 unbound) {
    if (!app || cmd_id == CMD_NONE || cmd_id >= CMD_COUNT) return;
    note_keybinds_put(app, cmd_id, key, mods, unbound);
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
}

void note_keybinds_reset(NoteApp *app, u32 cmd_id) {
    if (!app || !app->keybinds || app->keybind_count <= 0) return;
    for (i32 i = 0; i < app->keybind_count && i < NOTE_MAX_KEYBINDS; ++i) {
        if (app->keybinds[i].cmd_id != cmd_id) continue;
        i32 tail = app->keybind_count - i - 1;
        if (tail > 0) {
            mem_move(&app->keybinds[i], &app->keybinds[i + 1],
                     (usize)tail * sizeof(NoteKeybindOverride));
        }
        app->keybind_count--;
        mem_zero(&app->keybinds[app->keybind_count], sizeof(NoteKeybindOverride));
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
        return;
    }
}

void note_keybinds_reset_all(NoteApp *app) {
    if (!app) return;
    if (app->keybinds && app->keybind_count > 0) {
        mem_zero(app->keybinds, (usize)app->keybind_count * sizeof(NoteKeybindOverride));
    }
    if (app->keybind_count > 0) {
        app->keybind_count = 0;
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
    }
}

b32 note_keybinds_get(const NoteApp *app, u32 cmd_id, OS_Key *out_key, u32 *out_mods, b32 *out_unbound) {
    if (!app || !app->keybinds || app->keybind_count <= 0 || cmd_id == CMD_NONE) return 0;
    for (i32 i = 0; i < app->keybind_count && i < NOTE_MAX_KEYBINDS; ++i) {
        if (app->keybinds[i].cmd_id == cmd_id) {
            if (out_key) *out_key = app->keybinds[i].key;
            if (out_mods) *out_mods = app->keybinds[i].mods;
            if (out_unbound) *out_unbound = app->keybinds[i].unbound;
            return 1;
        }
    }
    return 0;
}

static void note_kb_effective(const NoteApp *app, const NoteCmdDef *cmd,
                              OS_Key *out_key, u32 *out_mods, b32 *out_unbound) {
    OS_Key k = cmd->key;
    u32 m = cmd->mods & (u32)NOTE_KB_MOD_MASK;
    b32 unb = 0;
    if (app && note_keybinds_get(app, cmd->id, &k, &m, &unb)) {
        m &= (u32)NOTE_KB_MOD_MASK;
    }
    *out_key = k;
    *out_mods = m;
    *out_unbound = unb;
}

i32 note_keybinds_conflict_count(const NoteApp *app, u32 cmd_id, u32 *out_other_cmd) {
    if (out_other_cmd) *out_other_cmd = CMD_NONE;
    if (cmd_id == CMD_NONE) return 0;

    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    const NoteCmdDef *self = 0;
    for (isize i = 0; i < cmd_count; ++i) {
        if (table[i].id == cmd_id) {
            self = &table[i];
            break;
        }
    }
    if (!self) return 0;

    OS_Key sk = OS_KEY_NONE;
    u32 sm = 0;
    b32 sunb = 0;
    note_kb_effective(app, self, &sk, &sm, &sunb);
    if (sunb || sk == OS_KEY_NONE) return 0;

    i32 conflicts = 0;
    for (isize i = 0; i < cmd_count; ++i) {
        const NoteCmdDef *other = &table[i];
        if (other->id == cmd_id) continue;
        OS_Key ok = OS_KEY_NONE;
        u32 om = 0;
        b32 ounb = 0;
        note_kb_effective(app, other, &ok, &om, &ounb);
        if (ounb || ok == OS_KEY_NONE) continue;
        if (ok == sk && om == sm) {
            if (conflicts == 0 && out_other_cmd) *out_other_cmd = other->id;
            conflicts++;
        }
    }
    return conflicts;
}

static void note_keybinds_free(NoteApp *app) {
    if (!app) return;
    os_mem_free(app->keybinds);
    app->keybinds = 0;
    app->keybind_count = 0;
}

static void note_keybinds_ini_parse_kv(NoteApp *app, Str key, Str val) {
    if (!app) return;
    u32 cid = note_cmd_id_from_name(key);
    if (cid == CMD_NONE) return;
    OS_Key k = OS_KEY_NONE;
    u32 m = 0;
    b32 unb = 0;
    if (!note_keybinds_parse(val, &k, &m, &unb)) return;
    note_keybinds_put(app, cid, k, m, unb);
}

static void note_keybinds_ini_write(const NoteApp *app, StrBuf *sb) {
    if (!app || !sb || !app->keybinds || app->keybind_count <= 0) return;
    b32 wrote_hdr = 0;
    for (i32 i = 0; i < app->keybind_count && i < NOTE_MAX_KEYBINDS; ++i) {
        const NoteKeybindOverride *ov = &app->keybinds[i];
        const char *name = note_cmd_id_name(ov->cmd_id);
        if (!name || !name[0]) continue;
        char kbuf[NOTE_KB_FMT_CAP];
        Str val = note_keybinds_format(ov->key, ov->mods, ov->unbound, kbuf, (isize)sizeof(kbuf));
        if (val.len <= 0) continue;
        if (!wrote_hdr) {
            sb_cstr(sb, "\n[keybindings]\n");
            wrote_hdr = 1;
        }
        sb_fmt(sb, "%s = %.*s\n", name, (i32)val.len, val.cdata);
    }
}
