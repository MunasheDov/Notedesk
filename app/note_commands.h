#pragma once

/*
 * app/note_commands.h — Unified Single-Source-of-Truth Command Registry (Pure C11).
 *
 * Included by app/note_views.c (declarations only) and app/note_popovers.c
 * (with #define NOTE_COMMANDS_IMPL before including).
 * Drives global shortcuts, Command Palette (Ctrl+P), Tools popover,
 * Editor/Tab context menus, and the F1 Keyboard Shortcuts cheatsheet.
 */

#include "app/note_ui.h"
#include "app/note_cmd_ids.h"
#include "app/note_diff.h"

enum {
    CMD_F_GLOBAL        = 1u << 0,
    CMD_F_EDITOR_ONLY   = 1u << 1,
    CMD_F_PALETTE       = 1u << 2,
    CMD_F_TOOLS         = 1u << 3,
    CMD_F_CTX_EDITOR    = 1u << 4,
    CMD_F_CTX_TAB       = 1u << 5,
    CMD_F_HELP          = 1u << 6,
    CMD_F_NEEDS_TAB     = 1u << 7,
    CMD_F_CTX_DIV_AFTER = 1u << 8,
    CMD_F_CTX_TABLE     = 1u << 9,
};

typedef struct {
    NoteCmdId   id;
    const char *category;
    const char *label;
    const char *shortcut;
    OS_Key      key;
    u32         mods;
    u32         flags;
} NoteCmdDef;

const NoteCmdDef *note_commands_table(isize *out_count);
i32               note_cmd_count_flag(u32 flag);
const NoteCmdDef *note_cmd_nth_flag(u32 flag, i32 idx);
NoteCmdId         note_cmd_match_key(OS_Key key, u32 mods, NoteFocusKind focus);
NoteCmdId         note_cmd_match_key_app(const NoteApp *app, OS_Key key, u32 mods, NoteFocusKind focus);
Str               note_cmd_shortcut_label(const NoteApp *app, NoteCmdId id, char *buf, isize cap);
b32               note_cmd_exec_ex(NoteApp *app, NoteCmdId id, f64 now_sec, b32 is_repeat);
b32               note_cmd_exec(NoteApp *app, NoteCmdId id, f64 now_sec);
Str               note_cmd_badge(const NoteApp *app, NoteCmdId id);

static inline Str note_cmd_fmt_tip(NoteApp *app, const char *base, NoteCmdId id) {
    char kb[NOTE_TITLE_CAP];
    Str sc = note_cmd_shortcut_label(app, id, kb, (isize)sizeof(kb));
    if (sc.len <= 0) return str_from_cstr(base);
    return str_fmt(&app->frame, "%s (%.*s)", base, (i32)sc.len, sc.cdata);
}

static inline Str note_cmd_fmt_tip2(NoteApp *app, const char *base, NoteCmdId id1, NoteCmdId id2) {
    char kb1[NOTE_TITLE_CAP];
    char kb2[NOTE_TITLE_CAP];
    Str s1 = note_cmd_shortcut_label(app, id1, kb1, (isize)sizeof(kb1));
    Str s2 = note_cmd_shortcut_label(app, id2, kb2, (isize)sizeof(kb2));
    if (s1.len > 0 && s2.len > 0) {
        return str_fmt(&app->frame, "%s (%.*s / %.*s)", base, (i32)s1.len, s1.cdata, (i32)s2.len, s2.cdata);
    }
    if (s1.len > 0) return str_fmt(&app->frame, "%s (%.*s)", base, (i32)s1.len, s1.cdata);
    if (s2.len > 0) return str_fmt(&app->frame, "%s (%.*s)", base, (i32)s2.len, s2.cdata);
    return str_from_cstr(base);
}

enum {
    NOTE_TAB_OVR_INHERIT = 0,
    NOTE_TAB_OVR_OFF     = 1,
    NOTE_TAB_OVR_ON      = 2,
};

static inline b32 note_cmd_has_override(const NoteApp *app, NoteCmdId id) {
    return (app && note_keybinds_get(app, id, 0, 0, 0)) ? 1 : 0;
}

static inline b32 note_tab_effective_word_wrap(const NoteApp *app, const NoteTab *tab) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (ext && ext->wrap_ovr == (u8)NOTE_TAB_OVR_OFF) return 0;
    if (ext && ext->wrap_ovr == (u8)NOTE_TAB_OVR_ON) return 1;
    return (app && app->word_wrap) ? 1 : 0;
}

static inline b32 note_tab_effective_show_ws(const NoteApp *app, const NoteTab *tab) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (ext && ext->ws_ovr == (u8)NOTE_TAB_OVR_OFF) return 0;
    if (ext && ext->ws_ovr == (u8)NOTE_TAB_OVR_ON) return 1;
    return (app && app->show_whitespace) ? 1 : 0;
}

static inline b32 note_tab_can_save_file_pref(const NoteTab *tab) {
    return (tab && !tab->is_scratch && !tab->is_diff && !tab->is_virtual_doc && tab->path[0]) ? 1 : 0;
}

#ifdef NOTE_COMMANDS_IMPL

enum {
    NCMD_CASE_COUNT = 3,
    NCMD_MOD_MASK   = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
};

static const NoteCmdDef kNoteCommands[] = {
    /* File */
    { CMD_NEW_SCRATCH, "File", "New Scratch Tab", "Ctrl+N",
      OS_KEY_N, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_CTX_TAB | CMD_F_HELP | CMD_F_CTX_DIV_AFTER },
    { CMD_OPEN_FILE, "File", "Open File…", "Ctrl+O",
      OS_KEY_O, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_SAVE, "File", "Save", "Ctrl+S",
      OS_KEY_S, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_CTX_TAB | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_SAVE_AS, "File", "Save As…", "Ctrl+Shift+S",
      OS_KEY_S, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_CTX_TAB | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_CLOSE_TAB, "File", "Close Tab", "Ctrl+W",
      OS_KEY_W, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_CTX_TAB | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_REOPEN_CLOSED_TAB, "File", "Reopen Closed Tab", "Ctrl+Shift+T",
      OS_KEY_T, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_CTX_TAB | CMD_F_HELP },
    { CMD_RELOAD_FILE, "File", "Reload from Disk", "Ctrl+R",
      OS_KEY_R, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_CTX_TAB | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_CLOSE_OTHER_TABS, "File", "Close Other Tabs", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TAB | CMD_F_NEEDS_TAB },
    { CMD_NEXT_TAB, "File", "Next Tab", "Ctrl+Tab / Ctrl+PgDn", OS_KEY_TAB, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_PREV_TAB, "File", "Previous Tab", "Ctrl+Shift+Tab / Ctrl+PgUp", OS_KEY_TAB, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_TAB_1, "File", "Switch to Tab 1", "Ctrl+1", OS_KEY_1, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_TAB_2, "File", "Switch to Tab 2", "Ctrl+2", OS_KEY_2, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_TAB_3, "File", "Switch to Tab 3", "Ctrl+3", OS_KEY_3, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_TAB_4, "File", "Switch to Tab 4", "Ctrl+4", OS_KEY_4, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_TAB_5, "File", "Switch to Tab 5", "Ctrl+5", OS_KEY_5, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_TAB_6, "File", "Switch to Tab 6", "Ctrl+6", OS_KEY_6, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_TAB_7, "File", "Switch to Tab 7", "Ctrl+7", OS_KEY_7, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_TAB_8, "File", "Switch to Tab 8", "Ctrl+8", OS_KEY_8, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_TAB_LAST, "File", "Switch to Last Tab", "Ctrl+9", OS_KEY_9, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_OPEN_RECENT, "File", "Recent Files", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_SESSIONS, "File", "Sessions (Save / Open)", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_OPEN_SCRATCH_FOLDER, "File", "Open Scratches Folder", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },

    /* Edit */
    { CMD_UNDO, "Edit", "Undo", "Ctrl+Z",
      OS_KEY_Z, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_REDO, "Edit", "Redo", "Ctrl+Y",
      OS_KEY_Y, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_CUT, "Edit", "Cut", "Ctrl+X",
      OS_KEY_X, OS_MOD_CTRL, CMD_F_PALETTE | CMD_F_CTX_EDITOR | CMD_F_NEEDS_TAB },
    { CMD_COPY, "Edit", "Copy", "Ctrl+C",
      OS_KEY_C, OS_MOD_CTRL, CMD_F_PALETTE | CMD_F_CTX_EDITOR | CMD_F_NEEDS_TAB },
    { CMD_PASTE, "Edit", "Paste", "Ctrl+V",
      OS_KEY_V, OS_MOD_CTRL, CMD_F_PALETTE | CMD_F_CTX_EDITOR | CMD_F_NEEDS_TAB },
    { CMD_SELECT_ALL, "Edit", "Select All", "Ctrl+A",
      OS_KEY_A, OS_MOD_CTRL, CMD_F_PALETTE | CMD_F_CTX_EDITOR | CMD_F_NEEDS_TAB | CMD_F_CTX_DIV_AFTER },
    { CMD_SELECT_LINE, "Edit", "Select Line", "Ctrl+Shift+L",
      OS_KEY_L, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_DUPLICATE_LINE, "Edit", "Duplicate Line", "Alt+Shift+Down",
      OS_KEY_DOWN, OS_MOD_SHIFT | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_DELETE_LINE, "Edit", "Delete Line", "Ctrl+Shift+K",
      OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_MOVE_LINE_UP, "Edit", "Move Line Up", "Alt+Up",
      OS_KEY_UP, OS_MOD_ALT, CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_MOVE_LINE_DOWN, "Edit", "Move Line Down", "Alt+Down",
      OS_KEY_DOWN, OS_MOD_ALT, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_COMMENT, "Edit", "Toggle Line Comment", "Ctrl+/",
      OS_KEY_SLASH, OS_MOD_CTRL, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_CTX_EDITOR | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_EOL_LF, "Edit", "Convert Line Endings → LF (\\n)", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_EOL_CRLF, "Edit", "Convert Line Endings → CRLF (\\r\\n)", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_EOL_CR, "Edit", "Convert Line Endings → CR (\\r)", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_TRIM_WHITESPACE, "Edit", "Trim Trailing Whitespace", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_SORT_LINES_ASC, "Edit", "Sort Lines (A → Z)", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_SORT_LINES_DESC, "Edit", "Sort Lines (Z → A)", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_CASE_UPPER, "Edit", "UPPERCASE", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_CASE_LOWER, "Edit", "lowercase", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_CASE_TITLE, "Edit", "Title Case", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_INSERT_DATETIME, "Edit", "Insert Date/Time", "F5",
      OS_KEY_F5, 0,
      CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_HELP | CMD_F_NEEDS_TAB },

    /* Search */
    { CMD_OPEN_PALETTE, "Search", "Command Palette", "Ctrl+P",
      OS_KEY_P, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_HELP },
    { CMD_FIND, "Search", "Find…", "Ctrl+F",
      OS_KEY_F, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_CTX_EDITOR | CMD_F_HELP },
    { CMD_FIND_REPLACE, "Search", "Find & Replace", "Ctrl+H",
      OS_KEY_H, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_HELP },
    { CMD_FIND_NEXT, "Search", "Find Next Match", "F3",
      OS_KEY_F3, 0, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_FIND_PREV, "Search", "Find Previous Match", "Shift+F3",
      OS_KEY_F3, OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_GOTO_LINE, "Search", "Go To Line…", "Ctrl+G",
      OS_KEY_G, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_CTX_EDITOR | CMD_F_HELP },

    /* Markdown */
    { CMD_TOGGLE_MD_WYSIWYG, "Markdown", "Toggle Markdown WYSIWYG", "Ctrl+Shift+M",
      OS_KEY_M, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_CHECKBOX, "Markdown", "Toggle Task Checkbox", "Ctrl+Shift+X",
      OS_KEY_X, OS_MOD_CTRL | OS_MOD_SHIFT,
      CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_CTX_EDITOR | CMD_F_HELP | CMD_F_NEEDS_TAB },

    /* Table */
    { CMD_TABLE_TOGGLE_HEADER, "Table", "Toggle Sticky Header Row", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB | CMD_F_CTX_DIV_AFTER },
    { CMD_TABLE_SORT_ASC, "Table", "Sort Column Ascending", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB },
    { CMD_TABLE_SORT_DESC, "Table", "Sort Column Descending", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB | CMD_F_CTX_DIV_AFTER },
    { CMD_TABLE_INSERT_ROW_ABOVE, "Table", "Insert Row Above", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB },
    { CMD_TABLE_INSERT_ROW_BELOW, "Table", "Insert Row Below", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB },
    { CMD_TABLE_DELETE_ROW, "Table", "Delete Row", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB | CMD_F_CTX_DIV_AFTER },
    { CMD_TABLE_INSERT_COL_LEFT, "Table", "Insert Column Left", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB },
    { CMD_TABLE_INSERT_COL_RIGHT, "Table", "Insert Column Right", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB },
    { CMD_TABLE_DELETE_COL, "Table", "Delete Column", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_CTX_TABLE | CMD_F_NEEDS_TAB },

    /* View */
    { CMD_TOGGLE_DISTRACTION_FREE, "View", "Distraction-Free Mode", "F11",
      OS_KEY_F11, 0, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_TOGGLE_WORD_WRAP, "View", "Toggle Word Wrap", "Alt+Z",
      OS_KEY_Z, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_TOGGLE_LINE_NUMBERS, "View", "Toggle Line Numbers", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_WHITESPACE, "View", "Toggle Whitespace", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_SYNTAX, "View", "Toggle Syntax Highlighting", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_AUTO_INDENT, "View", "Toggle Auto-Indent", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_SMART_WRAP, "View", "Toggle Selection Wrapping", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_SMOOTH_SCROLL, "View", "Toggle Smooth Scrolling", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_FONT_SIZE_INC, "View", "Increase Font Size", "Ctrl++",
      OS_KEY_PLUS, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_FONT_SIZE_DEC, "View", "Decrease Font Size", "Ctrl+-",
      OS_KEY_MINUS, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_FONT_SIZE_RESET, "View", "Reset Font Size", "Ctrl+0",
      OS_KEY_ZERO, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_OPEN_HELP, "Help", "Keyboard Shortcuts", "F1",
      OS_KEY_F1, 0, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_OPEN_CHANGELOG, "Help", "Changelog\xE2\x80\xA6", "",
      OS_KEY_NONE, 0, CMD_F_PALETTE },

    /* Theme */
    { CMD_THEME_DARK, "Theme", "Dark", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_THEME_LIGHT, "Theme", "Light", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_THEME_MIDNIGHT, "Theme", "Midnight", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_THEME_HIGH_CONTRAST, "Theme", "High Contrast", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_THEME_CYCLE, "Theme", "Cycle Color Theme", "", OS_KEY_NONE, 0, CMD_F_PALETTE },

    /* Margin */
    { CMD_MARGIN_OFF, "Margin", "Off", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_MARGIN_AUTO, "Margin", "Auto (10 in / 25 cm)", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_MARGIN_COMPACT, "Margin", "Compact (7.5 in / 19 cm)", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_MARGIN_BALANCED, "Margin", "Balanced (9.5 in / 24 cm)", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_MARGIN_WIDE, "Margin", "Wide (12 in / 30 cm)", "", OS_KEY_NONE, 0, CMD_F_PALETTE },

    /* Settings */
    { CMD_OPEN_SETTINGS, "Settings", "Open Settings", "Ctrl+,", OS_KEY_COMMA, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_OPEN_THEME_STUDIO, "Settings", "Theme Studio\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_OPEN_KEYBINDS, "Settings", "Keybindings\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_HELP },
    { CMD_OPEN_TOOLS, "Settings", "Open Tools Menu", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_OPEN_LANG, "Settings", "Select Syntax Language", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_OPEN_INDENT, "Settings", "Indentation Settings", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_OPEN_UPDATER, "Settings", "Check for Updates", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_OPEN_PLUGINS, "Settings", "Plugins & Diagnostics\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_RESTORE_SESSION, "Settings", "Restore Open Tabs on Startup", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_AGENT_IPC, "Settings", "Agent Interface (IPC)", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_REGISTER_OPEN_WITH, "Settings", "Register in 'Open With' Menu", "", OS_KEY_NONE, 0, CMD_F_PALETTE },

    /* Agent */
    { CMD_OVERLAY_NEXT, "Agent", "Next Overlay Hint", "Alt+]", OS_KEY_RBRACKET, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_OVERLAY_PREV, "Agent", "Previous Overlay Hint", "Alt+[", OS_KEY_LBRACKET, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_OVERLAY_CLEAR, "Agent", "Clear Overlay Hints", "Alt+Escape", OS_KEY_ESCAPE, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },

    /* Compare / Diff */
    { CMD_DIFF_COMPARE, "Compare", "Compare Files\xE2\x80\xA6", "Ctrl+Shift+D", OS_KEY_D, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_HELP },
    { CMD_DIFF_WITH_SAVED, "Compare", "Compare with Saved on Disk", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_DIFF_WITH_CLIPBOARD, "Compare", "Compare with Clipboard", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_DIFF_NEXT_HUNK, "Compare", "Next Diff Change", "F7", OS_KEY_F7, 0, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_DIFF_PREV_HUNK, "Compare", "Previous Diff Change", "Shift+F7", OS_KEY_F7, OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_DIFF_TOGGLE_UNIFIED, "Compare", "Toggle Split / Unified Diff", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_DIFF_CLOSE, "Compare", "Close Diff Tab", "", OS_KEY_NONE, 0, CMD_F_PALETTE },

    /* Word Mode */
    { CMD_TOGGLE_WORD_MODE, "Word", "Word Processing Mode", "Ctrl+Shift+W", OS_KEY_W, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_BOLD, "Word", "Bold", "Ctrl+B", OS_KEY_B, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_ITALIC, "Word", "Italic", "Ctrl+I", OS_KEY_I, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_UNDERLINE, "Word", "Underline", "Ctrl+U", OS_KEY_U, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_HIGHLIGHT, "Word", "Highlight", "Ctrl+Shift+H", OS_KEY_H, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_PAGE_LAYOUT, "Word", "Toggle Page Layout", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_REVEAL_CODES, "Word", "Toggle Reveal Codes", "Alt+F3", OS_KEY_F3, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_OUTLINE, "Word", "Toggle Document Outline", "Ctrl+Shift+O", OS_KEY_O, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_WORD_PAGE_BREAK, "Word", "Insert Page Break", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },

    /* Export */
    { CMD_EXPORT_PDF, "File", "Export PDF\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_EXPORT_RTF, "File", "Export RTF\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_EXPORT_HTML, "File", "Export HTML\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },

    /* Editor Blindspots */
    { CMD_FIND_IN_TABS, "Search", "Find in Open Tabs\xE2\x80\xA6", "Ctrl+Alt+F", OS_KEY_F, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_TOGGLE_BOOKMARK, "Edit", "Toggle Bookmark", "Ctrl+F2", OS_KEY_F2, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_NEXT_BOOKMARK, "Edit", "Next Bookmark", "F2", OS_KEY_F2, 0, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_PREV_BOOKMARK, "Edit", "Previous Bookmark", "Shift+F2", OS_KEY_F2, OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_CLEAR_BOOKMARKS, "Edit", "Clear All Bookmarks", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_HEX_VIEW, "View", "Toggle Hex View", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_MACRO_RECORD, "Edit", "Record / Stop Macro", "Ctrl+Shift+R", OS_KEY_R, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_MACRO_PLAY, "Edit", "Play Macro", "Ctrl+Shift+E", OS_KEY_E, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },

    /* Text Power Transforms */
    { CMD_DEDUPE_LINES, "Edit", "Deduplicate Lines", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_REMOVE_BLANK_LINES, "Edit", "Remove Blank Lines", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_JOIN_LINES, "Edit", "Join Lines", "Ctrl+J", OS_KEY_J, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_REFLOW_PARAGRAPH, "Edit", "Reflow Paragraph", "Alt+Q", OS_KEY_Q, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_REVERSE_LINES, "Edit", "Reverse Lines", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_NUMBER_LINES, "Edit", "Number Lines", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },

    /* Split View & Google Docs UX */
    { CMD_SPLIT_TOGGLE, "View", "Split Editor", "Ctrl+Alt+S", OS_KEY_S, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_SPLIT_SAME_FILE, "View", "Split Same File", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_SPLIT_SWITCH_PANE, "View", "Switch Split Pane", "Ctrl+Alt+P", OS_KEY_P, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_SPLIT_CLOSE, "View", "Close Split View", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_CLEAR_FORMATTING, "Edit", "Clear Formatting", "Ctrl+\\", OS_KEY_BACKSLASH, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_PAINT_FORMAT_COPY, "Edit", "Copy Formatting", "Ctrl+Alt+C", OS_KEY_C, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_PAINT_FORMAT_APPLY, "Edit", "Apply Formatting", "Ctrl+Alt+V", OS_KEY_V, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_PASTE_PLAIN, "Edit", "Paste Without Formatting", "Ctrl+Shift+V", OS_KEY_V, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_INSERT_LINK, "Edit", "Insert Link\xE2\x80\xA6", "Ctrl+K", OS_KEY_K, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_ADD_COMMENT, "Edit", "Add Comment\xE2\x80\xA6", "Ctrl+Alt+M", OS_KEY_M, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_VERSION_HISTORY, "Edit", "Version History\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_WORD_COUNT, "View", "Toggle Word Count", "Ctrl+Shift+C", OS_KEY_C, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE },

    /* Table Column Header Tools */
    { CMD_TBL_COL_FMT_AUTO, "Table", "Column Format: Auto", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_FMT_TEXT, "Table", "Column Format: Text", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_FMT_NUM, "Table", "Column Format: Number", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_FMT_CURRENCY, "Table", "Column Format: Currency", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_FMT_PCT, "Table", "Column Format: Percent", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_FMT_DATE, "Table", "Column Format: Date", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_ALIGN_LEFT, "Table", "Column Align: Left", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_ALIGN_CENTER, "Table", "Column Align: Center", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_ALIGN_RIGHT, "Table", "Column Align: Right", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_TRIM, "Table", "Column: Trim Whitespace", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_FILL_DOWN, "Table", "Column: Fill Down", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_DEDUPE, "Table", "Column: Deduplicate Rows", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TBL_COL_DROP_EMPTY, "Table", "Column: Drop Empty Rows", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },

    /* Wave 6: Document Export & JSON Tree View */
    { CMD_EXPORT_DOCX, "File", "Export as Word (.docx)\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_EXPORT_ODT, "File", "Export as OpenDocument (.odt)\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_JSON_TREE, "View", "Toggle JSON Tree View", "Ctrl+Alt+J", OS_KEY_J, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_NEEDS_TAB },

    /* Wave 11: Navigation, Modes, Built-In Help, HTML WYSIWYG & Plan 9 Pipe */
    { CMD_NAV_BACK, "Navigation", "Navigate Back", "Alt+Left", OS_KEY_LEFT, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_NAV_FORWARD, "Navigation", "Navigate Forward", "Alt+Right", OS_KEY_RIGHT, OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_FOCUS_ADDRESS, "Navigation", "Focus Address Bar", "Ctrl+L", OS_KEY_L, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE },
    { CMD_OPEN_HELP_DOCS, "Help", "Documentation\xE2\x80\xA6", "Shift+F1", OS_KEY_F1, OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_SPREADSHEET_HELP, "Help", "Spreadsheet & Formula Cheatsheet", "", OS_KEY_NONE, 0, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_TOGGLE_HTML_WYSIWYG, "View", "Toggle HTML WYSIWYG", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_PIPE_COMMAND, "Tools", "Pipe Selection\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_NEEDS_TAB },
    { CMD_OPEN_MODE_PICKER, "View", "Select Document Mode\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },

    /* Wave 12: Filetype Run Tasks & Diagnostics */
    { CMD_RUN_FILE_TASK, "Tools", "Run File Task", "Ctrl+F5 / Shift+F5", OS_KEY_F5, OS_MOD_CTRL,
      CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_CONSOLE, "Tools", "Output Console", "Ctrl+Shift+U", OS_KEY_U, OS_MOD_CTRL | OS_MOD_SHIFT,
      CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_HELP },
    { CMD_OPEN_TASK_OUTPUT, "Tools", "Task Output Tab", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS },
    { CMD_CONFIGURE_TASKS, "Tools", "Configure File Tasks\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_TOOLS },

    /* Wave 16-17: Format, Print, Export, Minimap, Sidebar, Previews & About */
    { CMD_FORMAT_DOC, "Tools", "Format Document", "Shift+Alt+F", OS_KEY_F, OS_MOD_SHIFT | OS_MOD_ALT,
      CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_TOOLS | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_PRINT, "File", "Print\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_EXPORT_MENU, "File", "Export\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_MINIMAP, "View", "Minimap", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_TOGGLE_DIR_BROWSER, "View", "Folder Sidebar", "Ctrl+Shift+B", OS_KEY_B, OS_MOD_CTRL | OS_MOD_SHIFT,
      CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_TOGGLE_VISUAL_PREVIEW, "View", "Visual / 3D Preview", "Ctrl+Shift+Y", OS_KEY_Y, OS_MOD_CTRL | OS_MOD_SHIFT,
      CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_BIN_VIEW, "View", "Binary Inspector", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_DEFAULT_APPS_SETUP, "Help", "Default Apps & Setup\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_ABOUT, "Help", "About NoteDesk", "", OS_KEY_NONE, 0, CMD_F_PALETTE },

    /* Wave 24+: Multi-Cursor, Project Search, Code Folding & Spell Check */
    { CMD_ADD_NEXT_OCCURRENCE, "Edit", "Add Next Occurrence", "Ctrl+D", OS_KEY_D, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_ADD_CURSOR_UP, "Edit", "Add Cursor Above", "Ctrl+Alt+Up", OS_KEY_UP, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_ADD_CURSOR_DOWN, "Edit", "Add Cursor Below", "Ctrl+Alt+Down", OS_KEY_DOWN, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_FIND_IN_FOLDER, "Search", "Find in Folder\xE2\x80\xA6", "Ctrl+Shift+F", OS_KEY_F, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_FOLD_TOGGLE, "View", "Fold / Unfold Block", "Ctrl+Shift+[", OS_KEY_LBRACKET, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_FOLD_ALL, "View", "Fold All", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_UNFOLD_ALL, "View", "Unfold All", "Ctrl+Shift+]", OS_KEY_RBRACKET, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_TOGGLE_SPELL_CHECK, "View", "Spell Check", "", OS_KEY_NONE, 0, CMD_F_PALETTE },
    { CMD_QUICK_OPEN, "Navigation", "Quick Open File\xE2\x80\xA6", "Ctrl+E", OS_KEY_E, OS_MOD_CTRL, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_GOTO_SYMBOL, "Navigation", "Go to Symbol\xE2\x80\xA6", "Ctrl+Shift+P", OS_KEY_P, OS_MOD_CTRL | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_MC_SELECT_ALL_OCC, "Edit", "Select All Occurrences", "Alt+Shift+L", OS_KEY_L, OS_MOD_ALT | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_MC_ADD_LINE_ENDS, "Edit", "Add Cursors to Line Ends", "Alt+Shift+I", OS_KEY_I, OS_MOD_ALT | OS_MOD_SHIFT, CMD_F_GLOBAL | CMD_F_EDITOR_ONLY | CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_MC_SKIP_OCCURRENCE, "Edit", "Skip Next Occurrence", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_MC_UNDO_CURSOR, "Edit", "Undo Last Cursor", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_OPEN_ENCODING, "File", "Text Encoding\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_CASE_CAMEL, "Edit", "Convert to camelCase", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_CASE_SNAKE, "Edit", "Convert to snake_case", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_CASE_KEBAB, "Edit", "Convert to kebab-case", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_SORT_LINES_NOCASE, "Edit", "Sort Lines (Case-Insensitive)", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_SORT_LINES_NUMERIC, "Edit", "Sort Lines (Numeric)", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_INSERT_LINE_BELOW, "Edit", "Insert Line Below", "Ctrl+Enter", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_INSERT_LINE_ABOVE, "Edit", "Insert Line Above", "Ctrl+Shift+Enter", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_HELP | CMD_F_NEEDS_TAB },
    { CMD_WORD_BLOCKQUOTE, "Word", "Toggle Blockquote", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_SPREADSHEET_COND, "Table", "Conditional Formatting / Heatmap\xE2\x80\xA6", "", OS_KEY_NONE, 0, CMD_F_PALETTE | CMD_F_NEEDS_TAB },
    { CMD_SESSIONS_QUICK, "File", "Switch Session / Workspace\xE2\x80\xA6", "Ctrl+Alt+W", OS_KEY_W, OS_MOD_CTRL | OS_MOD_ALT, CMD_F_GLOBAL | CMD_F_PALETTE | CMD_F_HELP },
    { CMD_UNDO_DELETE_SESSION, "File", "Undo Delete Session", "", OS_KEY_NONE, 0, CMD_F_GLOBAL | CMD_F_PALETTE },
};

const NoteCmdDef *note_commands_table(isize *out_count) {
    if (out_count) *out_count = countof(kNoteCommands);
    return kNoteCommands;
}

i32 note_cmd_count_flag(u32 flag) {
    i32 n = 0;
    for (isize i = 0; i < countof(kNoteCommands); ++i) {
        if ((kNoteCommands[i].flags & flag) != 0) n++;
    }
    return n;
}

const NoteCmdDef *note_cmd_nth_flag(u32 flag, i32 idx) {
    if (idx < 0) return 0;
    i32 cur = 0;
    for (isize i = 0; i < countof(kNoteCommands); ++i) {
        if ((kNoteCommands[i].flags & flag) == 0) continue;
        if (cur == idx) return &kNoteCommands[i];
        cur++;
    }
    return 0;
}

NoteCmdId note_cmd_match_key_app(const NoteApp *app, OS_Key key, u32 mods, NoteFocusKind focus) {
    if (key == OS_KEY_NONE) return CMD_NONE;
    u32 m = mods & NCMD_MOD_MASK;

    /* Pass 1: Explicit user keybind overrides take precedence */
    if (app && app->keybind_count > 0) {
        for (isize i = 0; i < countof(kNoteCommands); ++i) {
            const NoteCmdDef *cmd = &kNoteCommands[i];
            OS_Key ek = OS_KEY_NONE;
            u32 em = 0;
            b32 unb = 0;
            if (!note_keybinds_get(app, cmd->id, &ek, &em, &unb)) continue;
            if (unb || ek == OS_KEY_NONE) continue;
            if ((cmd->flags & CMD_F_EDITOR_ONLY) != 0 && focus != FOCUS_EDITOR) continue;
            if ((cmd->flags & CMD_F_GLOBAL) == 0 && (cmd->flags & CMD_F_NEEDS_TAB) != 0 &&
                focus != FOCUS_EDITOR) {
                continue;
            }
            if (ek == key && (em & NCMD_MOD_MASK) == m) return cmd->id;
        }
    }

    /* Pass 2: Default global shortcuts (skipped if user overrode or unbound the command) */
    for (isize i = 0; i < countof(kNoteCommands); ++i) {
        const NoteCmdDef *cmd = &kNoteCommands[i];
        if ((cmd->flags & CMD_F_GLOBAL) == 0 || cmd->key == OS_KEY_NONE) continue;
        if (note_cmd_has_override(app, cmd->id)) continue;
        if ((cmd->flags & CMD_F_EDITOR_ONLY) != 0 && focus != FOCUS_EDITOR) continue;
        if (cmd->key == key && (cmd->mods & NCMD_MOD_MASK) == m) return cmd->id;
    }

    /* Pass 3: Secondary shortcut aliases (active unless those commands were overridden) */
    if (key == OS_KEY_T && m == OS_MOD_CTRL && !note_cmd_has_override(app, CMD_NEW_SCRATCH)) {
        return CMD_NEW_SCRATCH;
    }
    if (key == OS_KEY_RETURN && m == OS_MOD_ALT &&
        !note_cmd_has_override(app, CMD_TOGGLE_DISTRACTION_FREE)) {
        return CMD_TOGGLE_DISTRACTION_FREE;
    }
    if (key == OS_KEY_Z && m == (OS_MOD_CTRL | OS_MOD_SHIFT) && focus == FOCUS_EDITOR &&
        !note_cmd_has_override(app, CMD_REDO)) {
        return CMD_REDO;
    }
    if (key == OS_KEY_F3 && m == OS_MOD_SHIFT && !note_cmd_has_override(app, CMD_FIND_PREV)) {
        return CMD_FIND_PREV;
    }
    if (key == OS_KEY_PLUS && m == (OS_MOD_CTRL | OS_MOD_SHIFT) &&
        !note_cmd_has_override(app, CMD_FONT_SIZE_INC)) {
        return CMD_FONT_SIZE_INC;
    }
    if (key == OS_KEY_PAGE_DOWN && m == OS_MOD_CTRL && !note_cmd_has_override(app, CMD_NEXT_TAB)) return CMD_NEXT_TAB;
    if (key == OS_KEY_PAGE_UP && m == OS_MOD_CTRL && !note_cmd_has_override(app, CMD_PREV_TAB)) return CMD_PREV_TAB;
    if (key == OS_KEY_F5 && m == OS_MOD_SHIFT && !note_cmd_has_override(app, CMD_RUN_FILE_TASK)) return CMD_RUN_FILE_TASK;
    if (key == OS_KEY_BACK_NAV && m == 0 && !note_cmd_has_override(app, CMD_NAV_BACK)) return CMD_NAV_BACK;
    if (key == OS_KEY_FWD_NAV && m == 0 && !note_cmd_has_override(app, CMD_NAV_FORWARD)) return CMD_NAV_FORWARD;
    return CMD_NONE;
}

NoteCmdId note_cmd_match_key(OS_Key key, u32 mods, NoteFocusKind focus) {
    return note_cmd_match_key_app(0, key, mods, focus);
}

Str note_cmd_shortcut_label(const NoteApp *app, NoteCmdId id, char *buf, isize cap) {
    if (buf && cap > 0) buf[0] = 0;
    const NoteCmdDef *cmd = 0;
    for (isize i = 0; i < countof(kNoteCommands); ++i) {
        if (kNoteCommands[i].id == id) {
            cmd = &kNoteCommands[i];
            break;
        }
    }
    if (!cmd) return STR_EMPTY;

    OS_Key ek = OS_KEY_NONE;
    u32 em = 0;
    b32 unb = 0;
    if (app && note_keybinds_get(app, id, &ek, &em, &unb)) {
        if (unb || ek == OS_KEY_NONE) return STR_EMPTY;
        return note_keybinds_format(ek, em, 0, buf, cap);
    }
    if (!cmd->shortcut[0]) return STR_EMPTY;
    if (buf && cap > 0) {
        isize n = cstr_copy_cstr(buf, cap, cmd->shortcut);
        return str_make(buf, n);
    }
    return str_from_cstr(cmd->shortcut);
}

void note_app_open_palette(NoteApp *app) {
    if (!app) return;
    extern void note_qo_reset_file_mode(void);
    note_app_close_popover(app, 1);
    note_qo_reset_file_mode();
    app->popover = POP_PALETTE;
    app->focus = FOCUS_PALETTE;
    textbox_clear(&app->palette_box);
    mem_zero(&app->palette_scroll, sizeof(app->palette_scroll));
    app->pop_kbd_idx = 0;
    app->fast_paint.valid = 0;
}

void note_app_toggle_md_wysiwyg(NoteApp *app) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return;
    b32 promoted_lang = 0;
    if (tab->doc_mode == NOTE_MODE_MARKDOWN && !tab->doc.is_binary && tab->lang != SYN_LANG_MARKDOWN) {
        tab->lang = SYN_LANG_MARKDOWN;
        tab->lang_manual = 1;
        tab->custom_lang_id = 0;
        note_tab_free_syn_cache(tab);
        promoted_lang = 1;
    }
    if (!syn_lang_has_wysiwyg(tab->lang)) {
        if (note_tab_supports_visual_preview(tab)) (void)note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, app->last_time_sec);
        else note_app_set_status(app, "WYSIWYG mode is not available for this file type");
        return;
    }
    if (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML) {
        note_html_wysiwyg_toggle(app);
        return;
    }
    if (tab->doc.is_binary) {
        note_app_set_status(app, syn_lang_is_table(tab->lang) ? "Table Grid unavailable for binary files"
                                                              : "Markdown WYSIWYG unavailable for binary files");
        return;
    }
    note_tab_sync_view_id(tab);
    NoteViewId target_wy = syn_lang_is_table(tab->lang) ? VIEW_TABLE : VIEW_MD_HYBRID;
    NoteViewId next_v = (tab->view_id == target_wy || tab->view_id == VIEW_WORD)
                            ? VIEW_RAW
                            : ((tab->view_id == VIEW_RAW && tab->prev_view_id == VIEW_WORD &&
                                target_wy == VIEW_MD_HYBRID)
                                   ? VIEW_WORD
                                   : target_wy);
    (void)note_tab_set_view(app, tab, next_v);
    app->fast_paint.valid = 0;
    u32 pref_mask = promoted_lang ? (u32)(FPREF_LANG | FPREF_WYSIWYG) : (u32)FPREF_WYSIWYG;
    if (note_tab_can_save_file_pref(tab)) note_app_save_file_pref(app, tab, pref_mask);
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    if (tab->lang == SYN_LANG_LOG) {
        note_app_set_status(app, tab->md_wysiwyg ? "Log Table: On" : "Log Table: Off");
    } else if (syn_lang_is_table(tab->lang)) {
        note_app_set_status(app, tab->md_wysiwyg ? "Table WYSIWYG: On" : "Table WYSIWYG: Off");
    } else {
        note_app_set_status(app, tab->md_wysiwyg ? "Markdown WYSIWYG: On" : "Markdown WYSIWYG: Off");
    }
}

void note_cmd_mark_tab_edited(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!app || !tab) return;
    note_mc_clear(tab);
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) {
        tab->scratch_dirty_since = now_sec;
    }
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
    note_app_ensure_cursor_visible(app, tab);
}

#include "app/note_commands_w4.h"

#include "app/note_commands_edit.h"

static b32 note_cmd_is_popover_cmd(NoteCmdId id) {
    return id == CMD_OPEN_PALETTE || id == CMD_OPEN_HELP || id == CMD_SPREADSHEET_HELP || id == CMD_OPEN_CHANGELOG ||
           id == CMD_OPEN_SETTINGS || id == CMD_OPEN_THEME_STUDIO || id == CMD_OPEN_KEYBINDS ||
           id == CMD_OPEN_TOOLS || id == CMD_OPEN_RECENT || id == CMD_SESSIONS || id == CMD_SESSIONS_QUICK ||
           id == CMD_OPEN_LANG || id == CMD_OPEN_INDENT || id == CMD_OPEN_UPDATER ||
           id == CMD_OPEN_PLUGINS || id == CMD_OPEN_MODE_PICKER ||
           id == CMD_EXPORT_MENU || id == CMD_DEFAULT_APPS_SETUP || id == CMD_ABOUT;
}

b32 note_cmd_exec_ex(NoteApp *app, NoteCmdId id, f64 now_sec, b32 is_repeat) {
    if (!app || id == CMD_NONE) return 0;

    i32 target_tab = app->active_tab;
    if (app->popover == POP_CONTEXT && app->ctx_kind == CTX_TAB &&
        tab_h_is_valid(app->ctx_tab) && tab_h_to_idx0(app->ctx_tab) < app->tab_count) {
        target_tab = tab_h_to_idx0(app->ctx_tab);
    }
    if (!note_cmd_is_popover_cmd(id) &&
        (app->popover == POP_TOOLS || app->popover == POP_CONTEXT || app->popover == POP_PALETTE)) {
        note_app_close_popover(app, 0);
    }

    NoteTab *tab = note_app_active_tab(app);

    if (id >= CMD_UNDO && id <= CMD_INSERT_DATETIME) {
        return note_cmd_exec_edit(app, tab, id, now_sec);
    }
    if (id >= CMD_TABLE_TOGGLE_HEADER && id <= CMD_TABLE_DELETE_COL) {
        return (tab && !tab->is_diff) ? note_table_exec_cmd(app, id, now_sec) : 0;
    }
    if (id >= CMD_DIFF_COMPARE && id <= CMD_DIFF_CLOSE) {
        return note_diff_exec_cmd(app, id, now_sec);
    }
    if (id == CMD_OPEN_PLUGINS || (id >= CMD_TOGGLE_WORD_MODE && id < CMD_COUNT)) {
        return note_cmd_exec_w4(app, tab, target_tab, id, now_sec);
    }

    switch (id) {
        case CMD_NEW_SCRATCH:
            note_app_close_popover(app, 0);
            (void)note_app_new_scratch_tab(app, 1);
            app->focus = FOCUS_EDITOR;
            app->fast_paint.valid = 0;
            return 1;
        case CMD_OPEN_FILE:
            (void)note_app_open_dialog(app);
            return 1;
        case CMD_SAVE:
            if (target_tab >= 0 && target_tab < app->tab_count && !app->tabs[target_tab].is_diff) {
                (void)note_app_save_tab(app, target_tab, 0);
            }
            return 1;
        case CMD_SAVE_AS:
            if (target_tab >= 0 && target_tab < app->tab_count && !app->tabs[target_tab].is_diff) {
                (void)note_app_save_tab(app, target_tab, 1);
            }
            return 1;
        case CMD_CLOSE_TAB:
            if (target_tab >= 0 && target_tab < app->tab_count) note_app_close_tab(app, target_tab, 0);
            return 1;
        case CMD_REOPEN_CLOSED_TAB:
            return note_app_reopen_closed_tab(app);
        case CMD_RELOAD_FILE: {
            if (target_tab < 0 || target_tab >= app->tab_count || app->tabs[target_tab].is_diff) return 0;
            if (target_tab != app->active_tab) app->active_tab = target_tab;
            NoteTab *rt = &app->tabs[app->active_tab];
            if (rt->doc.dirty && !rt->is_scratch && !rt->is_diff && rt->path[0]) {
                NoteAppV3State *v3 = note_app_v3_ensure(app);
                if (v3) {
                    v3->confirm_reload_mode = 1;
                    v3->confirm_close_others_mode = 0;
                    v3->confirm_close_others_keep_uid = 0;
                }
                app->confirm_close_tab = tab_h_from_idx0(app->active_tab);
                app->popover = POP_CONFIRM_CLOSE;
                app->focus = FOCUS_EDITOR;
                app->fast_paint.valid = 0;
                return 1;
            }
            return note_app_reload_active_tab(app);
        }
        case CMD_CLOSE_OTHER_TABS: {
            if (target_tab < 0 || target_tab >= app->tab_count) return 0;
            u64 keep_uid = app->tabs[target_tab].tab_uid;
            for (i32 i = app->tab_count - 1; i >= 0; --i) {
                if (i == target_tab) continue;
                note_app_close_tab(app, i, 0);
                if (app->popover == POP_CONFIRM_CLOSE) {
                    NoteAppV3State *v3 = note_app_v3_ensure(app);
                    if (v3) {
                        v3->confirm_reload_mode = 0;
                        v3->confirm_close_others_mode = 1;
                        v3->confirm_close_others_keep_uid = (i32)keep_uid;
                    }
                    return 1;
                }
                if (i < target_tab) target_tab--;
            }
            NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
            if (v3) {
                v3->confirm_close_others_mode = 0;
                v3->confirm_close_others_keep_uid = 0;
            }
            if (app->tab_count > 0) {
                app->active_tab = i32_clamp(0, target_tab, app->tab_count - 1);
                note_app_sync_window_title(app);
            }
            return 1;
        }
        case CMD_NEXT_TAB:
        case CMD_PREV_TAB:
            if (app->tab_count <= 1) return 0;
            return note_app_switch_tab(app, (app->active_tab + (id == CMD_NEXT_TAB ? 1 : -1) + app->tab_count) % app->tab_count, now_sec);
        case CMD_OPEN_RECENT:
            note_app_toggle_popover(app, POP_RECENT);
            return 1;
        case CMD_OPEN_SCRATCH_FOLDER:
            note_app_open_scratch_folder(app);
            return 1;
        case CMD_OPEN_PALETTE:
            if (app->popover == POP_PALETTE) note_app_close_popover(app, 1);
            else note_app_open_palette(app);
            return 1;
        case CMD_FIND:
            if (!tab || tab->is_diff) return 0;
            note_app_open_find(app, 0);
            return 1;
        case CMD_FIND_REPLACE:
            if (!tab || tab->is_diff) return 0;
            note_app_open_find(app, 1);
            return 1;
        case CMD_FIND_NEXT:
            return note_cmd_exec_find_step_ex(app, tab, 0, is_repeat);
        case CMD_FIND_PREV:
            return note_cmd_exec_find_step_ex(app, tab, 1, is_repeat);
        case CMD_GOTO_LINE:
            if (!tab || tab->is_diff) return 0;
            note_app_open_goto(app);
            return 1;
        case CMD_TOGGLE_MD_WYSIWYG:
            note_app_toggle_md_wysiwyg(app);
            return 1;
        case CMD_TOGGLE_CHECKBOX:
            if (!tab || tab->is_diff) return 0;
            if (doc_toggle_markdown_checkbox(&tab->doc, doc_line_from_offset(&tab->doc, tab->doc.cursor),
                                             now_sec)) {
                note_cmd_mark_tab_edited(app, tab, now_sec);
                return 1;
            }
            return 0;
        case CMD_TOGGLE_DISTRACTION_FREE:
            note_app_toggle_distraction_free(app);
            return 1;
        case CMD_TOGGLE_WORD_WRAP: {
            b32 next_wrap = 0;
            if (tab && !tab->is_diff) {
                next_wrap = !note_tab_effective_word_wrap(app, tab);
                NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
                if (ext) ext->wrap_ovr = next_wrap ? (u8)NOTE_TAB_OVR_ON : (u8)NOTE_TAB_OVR_OFF;
                tab->top_subrow = 0;
                tab->scroll_px_off = 0.0f;
                tab->scroll_rem_px = 0.0f;
                tab->scroll_vel_px = 0.0f;
                tab->scroll_x = 0;
                if (note_tab_can_save_file_pref(tab)) note_app_save_file_pref(app, tab, FPREF_WRAP);
            } else {
                app->word_wrap = !app->word_wrap;
                next_wrap = app->word_wrap;
                note_app_mark_config_dirty(app, 0, now_sec);
            }
            app->fast_paint.valid = 0;
            note_app_set_status(app, next_wrap ? "Word Wrap: On" : "Word Wrap: Off");
            return 1;
        }
        case CMD_TOGGLE_LINE_NUMBERS:
            note_tab_toggle_line_numbers(app, tab);
            if (note_tab_can_save_file_pref(tab)) note_app_save_file_pref(app, tab, FPREF_LINE_NUMS);
            note_app_mark_config_dirty(app, 0, now_sec);
            return 1;
        case CMD_TOGGLE_WHITESPACE: {
            b32 next_ws = 0;
            if (tab && !tab->is_diff) {
                next_ws = !note_tab_effective_show_ws(app, tab);
                NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
                if (ext) ext->ws_ovr = next_ws ? (u8)NOTE_TAB_OVR_ON : (u8)NOTE_TAB_OVR_OFF;
                if (note_tab_can_save_file_pref(tab)) note_app_save_file_pref(app, tab, FPREF_WHITESPACE);
            } else {
                app->show_whitespace = !app->show_whitespace;
                next_ws = app->show_whitespace;
                note_app_mark_config_dirty(app, 0, now_sec);
            }
            app->fast_paint.valid = 0;
            note_app_set_status(app, next_ws ? "Whitespace: On" : "Whitespace: Off");
            return 1;
        }
        case CMD_TOGGLE_SYNTAX:
            app->syntax_highlight = !app->syntax_highlight;
            note_app_mark_config_dirty(app, 0, now_sec);
            return 1;
        case CMD_TOGGLE_AUTO_INDENT:
            app->auto_indent = !app->auto_indent;
            note_app_mark_config_dirty(app, 0, now_sec);
            return 1;
        case CMD_TOGGLE_SMART_WRAP:
            app->smart_wrap_selection = !app->smart_wrap_selection;
            note_app_mark_config_dirty(app, 0, now_sec);
            return 1;
        case CMD_TOGGLE_SMOOTH_SCROLL:
            app->scroll_smooth = !app->scroll_smooth;
            note_app_mark_config_dirty(app, 0, now_sec);
            return 1;
        case CMD_FONT_SIZE_INC:
            note_app_set_editor_font_size(app, app->editor_font_size + 1);
            return 1;
        case CMD_FONT_SIZE_DEC:
            note_app_set_editor_font_size(app, app->editor_font_size - 1);
            return 1;
        case CMD_FONT_SIZE_RESET:
            note_app_set_editor_font_size(app, NOTE_FONT_SIZE_DEF);
            return 1;
        case CMD_OPEN_HELP: {
            b32 is_sheet = (tab && (tab->view_id == VIEW_TABLE || tab->doc_mode == NOTE_MODE_SPREADSHEET)) ? 1 : 0;
            if (note_help_float_is_open(app)) {
                note_help_float_set_open(app, 0, is_sheet);
            } else {
                if (app->popover != POP_NONE && app->popover != POP_HELP) note_app_close_popover(app, 1);
                note_help_float_set_open(app, 1, is_sheet);
            }
            return 1;
        }
        case CMD_OPEN_CHANGELOG:
            note_app_toggle_popover(app, POP_CHANGELOG);
            return 1;
        case CMD_THEME_DARK:
            note_app_set_theme(app, THEME_DARK);
            return 1;
        case CMD_THEME_LIGHT:
            note_app_set_theme(app, THEME_LIGHT);
            return 1;
        case CMD_THEME_MIDNIGHT:
            note_app_set_theme(app, THEME_MIDNIGHT);
            return 1;
        case CMD_THEME_HIGH_CONTRAST:
            note_app_set_theme(app, THEME_HIGH_CONTRAST);
            return 1;
        case CMD_THEME_CYCLE:
            note_app_toggle_theme(app);
            return 1;
        case CMD_MARGIN_OFF:
            note_app_set_margin(app, NOTE_MARGIN_OFF);
            return 1;
        case CMD_MARGIN_AUTO:
            note_app_set_margin(app, NOTE_MARGIN_AUTO);
            return 1;
        case CMD_MARGIN_COMPACT:
            note_app_set_margin(app, NOTE_MARGIN_COMPACT);
            return 1;
        case CMD_MARGIN_BALANCED:
            note_app_set_margin(app, NOTE_MARGIN_BALANCED);
            return 1;
        case CMD_MARGIN_WIDE:
            note_app_set_margin(app, NOTE_MARGIN_WIDE);
            return 1;
        case CMD_OPEN_SETTINGS:
            note_app_toggle_popover(app, POP_SETTINGS);
            return 1;
        case CMD_OPEN_THEME_STUDIO:
            note_app_toggle_popover(app, POP_THEME_STUDIO);
            return 1;
        case CMD_OPEN_KEYBINDS:
            note_app_toggle_popover(app, POP_KEYBINDS);
            return 1;
        case CMD_OPEN_TOOLS:
            note_app_toggle_popover(app, POP_TOOLS);
            return 1;
        case CMD_OPEN_LANG:
            if (!tab || tab->is_diff) return 0;
            note_app_toggle_popover(app, POP_LANG);
            return 1;
        case CMD_OPEN_INDENT:
            if (!tab || tab->is_diff) return 0;
            note_app_toggle_popover(app, POP_INDENT);
            return 1;
        case CMD_OPEN_UPDATER:
            note_app_toggle_popover(app, POP_UPDATER);
            return 1;
        case CMD_TOGGLE_RESTORE_SESSION:
            note_app_set_restore_session(app, !app->restore_session);
            return 1;
        case CMD_TOGGLE_AGENT_IPC:
            note_app_set_agent_ipc(app, !app->agent_ipc_enabled);
            return 1;
        case CMD_REGISTER_OPEN_WITH:
            return note_app_register_open_with(app, 0);
        case CMD_OVERLAY_NEXT:
            return note_overlays_step(app, 1);
        case CMD_OVERLAY_PREV:
            return note_overlays_step(app, -1);
        case CMD_OVERLAY_CLEAR:
            note_overlays_clear(app);
            return 1;
        default:
            return 0;
    }
}

b32 note_cmd_exec(NoteApp *app, NoteCmdId id, f64 now_sec) {
    return note_cmd_exec_ex(app, id, now_sec, 0);
}

Str note_cmd_badge(const NoteApp *app, NoteCmdId id) {
    if (!app) return STR_EMPTY;
    const NoteTab *tab = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    switch (id) {
        case CMD_TOGGLE_MD_WYSIWYG:       return (tab && !tab->is_diff && tab->md_wysiwyg) ? STR("ON") : STR("OFF");
        case CMD_TABLE_TOGGLE_HEADER:     return (tab && !tab->is_diff && (!tab->table || tab->table->has_header)) ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_WORD_WRAP:        return note_tab_effective_word_wrap(app, tab) ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_LINE_NUMBERS:     return note_tab_wants_line_numbers(app, tab) ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_WHITESPACE:       return note_tab_effective_show_ws(app, tab) ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_SYNTAX:           return app->syntax_highlight ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_AUTO_INDENT:      return app->auto_indent ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_SMART_WRAP:       return app->smart_wrap_selection ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_SMOOTH_SCROLL:    return app->scroll_smooth ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_DISTRACTION_FREE: return app->distraction_free ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_RESTORE_SESSION:  return app->restore_session ? STR("ON") : STR("OFF");
        case CMD_TOGGLE_AGENT_IPC:        return app->agent_ipc_enabled ? STR("ON") : STR("OFF");
        case CMD_THEME_DARK:              return (app->theme_id == THEME_DARK) ? STR("Active") : STR_EMPTY;
        case CMD_THEME_LIGHT:             return (app->theme_id == THEME_LIGHT) ? STR("Active") : STR_EMPTY;
        case CMD_THEME_MIDNIGHT:          return (app->theme_id == THEME_MIDNIGHT) ? STR("Active") : STR_EMPTY;
        case CMD_THEME_HIGH_CONTRAST:     return (app->theme_id == THEME_HIGH_CONTRAST) ? STR("Active") : STR_EMPTY;
        case CMD_MARGIN_OFF:              return (app->wide_margin == NOTE_MARGIN_OFF) ? STR("Active") : STR_EMPTY;
        case CMD_MARGIN_AUTO:             return (app->wide_margin == NOTE_MARGIN_AUTO) ? STR("Active") : STR_EMPTY;
        case CMD_MARGIN_COMPACT:          return (app->wide_margin == NOTE_MARGIN_COMPACT) ? STR("Active") : STR_EMPTY;
        case CMD_MARGIN_BALANCED:         return (app->wide_margin == NOTE_MARGIN_BALANCED) ? STR("Active") : STR_EMPTY;
        case CMD_MARGIN_WIDE:             return (app->wide_margin == NOTE_MARGIN_WIDE) ? STR("Active") : STR_EMPTY;
        case CMD_EOL_LF:                  return (tab && !tab->is_diff && tab->doc.eol == NOTE_EOL_LF) ? STR("Active") : STR_EMPTY;
        case CMD_EOL_CRLF:                return (tab && !tab->is_diff && tab->doc.eol == NOTE_EOL_CRLF) ? STR("Active") : STR_EMPTY;
        case CMD_EOL_CR:                  return (tab && !tab->is_diff && tab->doc.eol == NOTE_EOL_CR) ? STR("Active") : STR_EMPTY;
        case CMD_DIFF_COMPARE:            return note_diff_is_active(app) ? STR("Active") : STR_EMPTY;
        case CMD_DIFF_TOGGLE_UNIFIED: {
            const NoteDiffView *dv = note_diff_get(app);
            return (dv && dv->active) ? (dv->unified ? STR("Unified") : STR("Split")) : STR_EMPTY;
        }
        default:
            return note_cmd_badge_w4(app, tab, id);
    }
}

#endif
