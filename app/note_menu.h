#pragma once

/*
 * app/note_menu.h — Classic Windows-Style Menu Bar (File, Edit, View, Tools, Help),
 * Unified Dropdown Menus, Responsive Auto-Fold Width & Full Keyboard Navigation
 * (Pure C11, zero libc, zero OS headers, Win64 -Wstack-usage=4096 safe).
 *
 * Included by app/note_views.c (declarations only) and app/note_popovers.c
 * (with #define NOTE_MENU_IMPL before including).
 */

#include "app/note_ui.h"

i32  note_menu_expanded_toolbar_min_w(f32 z, i32 f12, i32 gear_w, i32 sep_w, const NoteTab *tab);
void note_menu_draw_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect row, i32 f12);
void note_chrome_set_tooltip(NoteUi *ui, ChromeAnchors *ca, Rect r, Str tip, b32 below);
b32  note_menu_try_hotkey(NoteApp *app, OS_Key k, u32 mods, b32 *out_redraw);
b32  note_menu_handle_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw);
b32  note_menu_process_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw);

#ifdef NOTE_MENU_IMPL

enum {
    NMENU_MAX_ITEMS      = 24,
    NMENU_BAR_COUNT      = 5,
    NMENU_BTN_PAD_MIN    = 10,
    NMENU_STRIPE_H       = 2,
    NMENU_DIV_H          = 7,
    NMENU_DIV_PAD_X      = 6,
    NMENU_CHK_COL_MIN    = 18,
    NMENU_CHK_SZ_MIN     = 8,
    NMENU_KEY_GAP_MIN    = 20,
    NMENU_MIN_W          = 190,
    NMENU_SC_CAP         = 64,
    NMENU_TIP_HASH_SH    = 32,
    NMENU_UNDER_MIN_W    = 2,
    NMENU_UNDER_PAD_BOT  = 2,
    NMENU_MOD_MASK       = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
};

static const f32 NMENU_BTN_PAD_DP = 18.0f;
static const f32 NMENU_CHK_COL_DP = 24.0f;
static const f32 NMENU_CHK_SZ_DP  = 10.0f;
static const f32 NMENU_KEY_GAP_DP = 28.0f;
static const f32 NMENU_W_DP       = 236.0f;

enum {
    NMENU_ACT_NONE     = 0,
    NMENU_ACT_RECENT   = 1,
    NMENU_ACT_SETTINGS = 2,
    NMENU_ACT_EXIT     = 3,
};

typedef struct {
    const char *label;
    u32         cmd_id;
    u8          mnemonic;
    b32         is_sep;
    b32         is_toggle;
    b32         checked;
    b32         enabled;
    i32         custom_act;
    const char *fallback_shortcut;
} NoteMenuItem;

static const NotePopoverKind kNoteMenuCycle[NMENU_BAR_COUNT] = {
    POP_MENU_FILE,
    POP_MENU_EDIT,
    POP_MENU_VIEW,
    POP_TOOLS,
    POP_MENU_HELP,
};

static u8 note_menu_ascii_upper(u8 ch) {
    return (ch >= 'a' && ch <= 'z') ? (u8)(ch - ('a' - 'A')) : ch;
}

void note_chrome_set_tooltip(NoteUi *ui, ChromeAnchors *ca, Rect r, Str tip, b32 below) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (tip.len <= 0) return;
    if (inp->btn_down[OS_MBTN_LEFT] || inp->btn_down[OS_MBTN_RIGHT] ||
        inp->btn_down[OS_MBTN_MIDDLE]) {
        return;
    }
    u64 h = hash64_bytes(tip.data, tip.len) ^
            ((u64)(u32)r.x << NMENU_TIP_HASH_SH) ^ (u64)(u32)r.y;
    if (h != app->hover_tooltip.hover_hash) {
        app->hover_tooltip.hover_hash = h;
        app->hover_tooltip.hover_since_sec = ui->now_sec;
    }
    app->hover_tooltip.active = 1;
    app->hover_tooltip.anchor_x = r.x + r.w / 2;
    app->hover_tooltip.anchor_y = below ? (r.y + r.h) : r.y;
    app->hover_tooltip.place_below = below;
    cstr_copy(app->hover_tooltip.text, (isize)sizeof(app->hover_tooltip.text), tip);
    ca->hit_tooltip = 1;
}

static isize note_menu_find_mnemonic_idx(Str lbl, u8 mnem) {
    if (lbl.len <= 0 || mnem == 0) return IDX_NONE;
    u8 want = note_menu_ascii_upper(mnem);
    isize fallback = IDX_NONE;
    for (isize i = 0; i < lbl.len; ++i) {
        u8 ch = lbl.data[i];
        if (ch >= (u8)UTF8_ASCII_LIMIT) continue;
        if (note_menu_ascii_upper(ch) != want) continue;
        if (i == 0) return 0;
        u8 prev = lbl.data[i - 1];
        if (prev == ' ' || prev == '/' || prev == '-' || prev == '(') return i;
        if (fallback < 0) fallback = i;
    }
    return fallback;
}

static void note_menu_draw_mnemonic_ul(SwCanvas *c, OS_FontStyle fst, i32 fpx,
                                       i32 tx, i32 ty, i32 max_y, Str lbl, u8 mnem, Color col) {
    isize idx = note_menu_find_mnemonic_idx(lbl, mnem);
    if (idx < 0 || idx >= lbl.len) return;
    OS_FontMetrics fm = os_font_metrics(fst, fpx);
    i32 pre_w = (idx > 0) ? os_text_width(fst, fpx, str_slice(lbl, 0, idx)) : 0;
    i32 ch_w = os_text_width(fst, fpx, str_slice(lbl, idx, idx + 1));
    i32 uy = i32_min(max_y, ty + fm.ascent + 1);
    draw_rect_fill(c, rect_make(tx + pre_w, uy, i32_max(NMENU_UNDER_MIN_W, ch_w), 1), col);
}

/* ---- Menu Item Construction ---- */

static void note_menu_push(NoteMenuItem *items, i32 *io_count, const char *label,
                           u32 cmd_id, u8 mnem, b32 is_toggle, b32 checked,
                           b32 enabled, i32 custom_act, const char *fallback_sc) {
    if (*io_count >= NMENU_MAX_ITEMS) return;
    NoteMenuItem *it = &items[(*io_count)++];
    mem_zero(it, sizeof(*it));
    it->label = label;
    it->cmd_id = cmd_id;
    it->mnemonic = mnem;
    it->is_toggle = is_toggle ? 1 : 0;
    it->checked = checked ? 1 : 0;
    it->enabled = enabled ? 1 : 0;
    it->custom_act = custom_act;
    it->fallback_shortcut = fallback_sc;
}

static void note_menu_push_sep(NoteMenuItem *items, i32 *io_count) {
    if (*io_count <= 0 || *io_count >= NMENU_MAX_ITEMS) return;
    if (items[*io_count - 1].is_sep) return;
    NoteMenuItem *it = &items[(*io_count)++];
    mem_zero(it, sizeof(*it));
    it->is_sep = 1;
}

static i32 note_menu_build_file(const NoteApp *app, const NoteTab *tab, NoteMenuItem *items) {
    i32 n = 0;
    b32 has_tab = (tab != 0) ? 1 : 0;
    b32 is_text = (tab && !tab->is_diff) ? 1 : 0;
    b32 can_reload = (is_text && tab->path[0] && !tab->is_scratch) ? 1 : 0;
    b32 can_reopen = (app->closed_tab_count > 0) ? 1 : 0;

    note_menu_push(items, &n, "New Scratch", CMD_NEW_SCRATCH, 'N', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Open\xE2\x80\xA6", CMD_OPEN_FILE, 'O', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Recent Files\xE2\x80\xA6", CMD_OPEN_RECENT, 'R', 0, 0, 1,
                   NMENU_ACT_RECENT, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Save", CMD_SAVE, 'S', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Save As\xE2\x80\xA6", CMD_SAVE_AS, 'A', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Reload from Disk", CMD_RELOAD_FILE, 'L', 0, 0, can_reload,
                   NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Close Tab", CMD_CLOSE_TAB, 'C', 0, 0, has_tab, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Reopen Closed Tab", CMD_REOPEN_CLOSED_TAB, 'T', 0, 0, can_reopen,
                   NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Settings\xE2\x80\xA6", CMD_OPEN_SETTINGS, 'G', 0, 0, 1,
                   NMENU_ACT_SETTINGS, 0);
    note_menu_push(items, &n, "Exit", CMD_NONE, 'X', 0, 0, 1, NMENU_ACT_EXIT, "Alt+F4");
    return n;
}

static i32 note_menu_build_edit(const NoteTab *tab, NoteMenuItem *items) {
    i32 n = 0;
    b32 is_text = (tab && !tab->is_diff) ? 1 : 0;
    b32 can_undo = (is_text && note_doc_can_undo(&tab->doc)) ? 1 : 0;
    b32 can_redo = (is_text && note_doc_can_redo(&tab->doc)) ? 1 : 0;

    note_menu_push(items, &n, "Undo", CMD_UNDO, 'U', 0, 0, can_undo, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Redo", CMD_REDO, 'R', 0, 0, can_redo, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Cut", CMD_CUT, 'T', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Copy", CMD_COPY, 'C', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Paste", CMD_PASTE, 'P', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Select All", CMD_SELECT_ALL, 'A', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Find\xE2\x80\xA6", CMD_FIND, 'F', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Replace\xE2\x80\xA6", CMD_FIND_REPLACE, 'H', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Go To Line\xE2\x80\xA6", CMD_GOTO_LINE, 'G', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Insert Date/Time", CMD_INSERT_DATETIME, 'D', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    return n;
}

static i32 note_menu_build_view(const NoteApp *app, const NoteTab *tab, NoteMenuItem *items) {
    i32 n = 0;
    note_menu_push(items, &n, "Word Wrap", CMD_TOGGLE_WORD_WRAP, 'W', 1, app->word_wrap, 1,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Line Numbers", CMD_TOGGLE_LINE_NUMBERS, 'L', 1,
                   app->show_line_numbers, 1, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Show Whitespace", CMD_TOGGLE_WHITESPACE, 'S', 1,
                   app->show_whitespace, 1, NMENU_ACT_NONE, 0);
    if (tab && !tab->is_diff && syn_lang_has_wysiwyg(tab->lang)) {
        b32 is_tbl = syn_lang_is_table(tab->lang);
        note_menu_push(items, &n, is_tbl ? "Table Grid" : "Markdown WYSIWYG",
                       CMD_TOGGLE_MD_WYSIWYG, 'M', 1, tab->md_wysiwyg, 1, NMENU_ACT_NONE, 0);
        if (is_tbl && tab->md_wysiwyg) {
            b32 hdr_on = tab->table ? tab->table->has_header : 1;
            note_menu_push(items, &n, "Sticky Header Row", CMD_TABLE_TOGGLE_HEADER, 'H', 1,
                           hdr_on, 1, NMENU_ACT_NONE, 0);
        }
    }
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Zoom In", CMD_FONT_SIZE_INC, 'I', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Zoom Out", CMD_FONT_SIZE_DEC, 'O', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Reset Zoom", CMD_FONT_SIZE_RESET, '0', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Distraction-Free", CMD_TOGGLE_DISTRACTION_FREE, 'F', 1,
                   app->distraction_free, 1, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Command Palette\xE2\x80\xA6", CMD_OPEN_PALETTE, 'P', 0, 0, 1,
                   NMENU_ACT_NONE, 0);
    if (note_diff_is_active(app)) {
        note_menu_push_sep(items, &n);
        note_menu_push(items, &n, "Close Diff Tab", CMD_DIFF_CLOSE, 'D', 0, 0, 1,
                       NMENU_ACT_NONE, 0);
    }
    return n;
}

static i32 note_menu_build_tools(const NoteTab *tab, NoteMenuItem *items) {
    i32 n = 0;
    b32 is_text = (tab && !tab->is_diff) ? 1 : 0;
    NoteEol eol = is_text ? tab->doc.eol : NOTE_EOL_LF;

    note_menu_push(items, &n, "Toggle Line Comment", CMD_TOGGLE_COMMENT, 'C', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Duplicate Line", CMD_DUPLICATE_LINE, 'D', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Move Line Up", CMD_MOVE_LINE_UP, 'M', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Move Line Down", CMD_MOVE_LINE_DOWN, 'N', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Trim Trailing Whitespace", CMD_TRIM_WHITESPACE, 'W', 0, 0, is_text,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Sort Lines (A \xE2\x86\x92 Z)", CMD_SORT_LINES_ASC, 'A', 0, 0,
                   is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Sort Lines (Z \xE2\x86\x92 A)", CMD_SORT_LINES_DESC, 'Z', 0, 0,
                   is_text, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "UPPERCASE", CMD_CASE_UPPER, 'U', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "lowercase", CMD_CASE_LOWER, 'L', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Title Case", CMD_CASE_TITLE, 'T', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Line Endings \xE2\x86\x92 LF (\\n)", CMD_EOL_LF, 'F', 1,
                   is_text && eol == NOTE_EOL_LF, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Line Endings \xE2\x86\x92 CRLF (\\r\\n)", CMD_EOL_CRLF, 'R', 1,
                   is_text && eol == NOTE_EOL_CRLF, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Line Endings \xE2\x86\x92 CR (\\r)", CMD_EOL_CR, 'E', 1,
                   is_text && eol == NOTE_EOL_CR, is_text, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    b32 can_saved = (is_text && tab->path[0] && !tab->is_scratch) ? 1 : 0;
    note_menu_push(items, &n, "Compare Files\xE2\x80\xA6", CMD_DIFF_COMPARE, 'F', 0, 0, 1,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Compare with Saved", CMD_DIFF_WITH_SAVED, 'V', 0, 0, can_saved,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Compare with Clipboard", CMD_DIFF_WITH_CLIPBOARD, 'B', 0, 0,
                   is_text, NMENU_ACT_NONE, 0);
    return n;
}

static i32 note_menu_build_help(NoteMenuItem *items) {
    i32 n = 0;
    note_menu_push(items, &n, "Help Card & Shortcuts\xE2\x80\xA6", CMD_OPEN_HELP, 'H', 0, 0, 1,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Keybindings\xE2\x80\xA6", CMD_OPEN_KEYBINDS, 'K', 0, 0, 1,
                   NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(items, &n, "Changelog\xE2\x80\xA6", CMD_OPEN_CHANGELOG, 'C', 0, 0, 1,
                   NMENU_ACT_NONE, 0);
    note_menu_push(items, &n, "Check for Updates\xE2\x80\xA6", CMD_OPEN_UPDATER, 'U', 0, 0, 1,
                   NMENU_ACT_NONE, 0);
    return n;
}

static i32 note_menu_build(const NoteApp *app, NotePopoverKind kind, NoteMenuItem *items) {
    if (!app || !items) return 0;
    const NoteTab *tab = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    if (kind == POP_MENU_FILE) return note_menu_build_file(app, tab, items);
    if (kind == POP_MENU_EDIT) return note_menu_build_edit(tab, items);
    if (kind == POP_MENU_VIEW) return note_menu_build_view(app, tab, items);
    if (kind == POP_TOOLS)     return note_menu_build_tools(tab, items);
    if (kind == POP_MENU_HELP) return note_menu_build_help(items);
    return 0;
}

static Str note_menu_item_shortcut(const NoteApp *app, const NoteMenuItem *it,
                                   char *buf, isize cap) {
    if (it->cmd_id != CMD_NONE) {
        return note_cmd_shortcut_label(app, it->cmd_id, buf, cap);
    }
    if (it->fallback_shortcut && it->fallback_shortcut[0]) {
        return str_from_cstr(it->fallback_shortcut);
    }
    return STR_EMPTY;
}

static i32 note_menu_first_enabled(const NoteMenuItem *items, i32 count) {
    for (i32 i = 0; i < count; ++i) {
        if (!items[i].is_sep && items[i].enabled) return i;
    }
    return IDX_NONE;
}

static i32 note_menu_last_enabled(const NoteMenuItem *items, i32 count) {
    for (i32 i = count - 1; i >= 0; --i) {
        if (!items[i].is_sep && items[i].enabled) return i;
    }
    return IDX_NONE;
}

static i32 note_menu_step_enabled(const NoteMenuItem *items, i32 count, i32 cur, i32 delta) {
    if (count <= 0) return IDX_NONE;
    if (cur < 0 || cur >= count) {
        return (delta > 0) ? note_menu_first_enabled(items, count)
                           : note_menu_last_enabled(items, count);
    }
    for (i32 step = 1; step <= count; ++step) {
        i32 idx = (cur + delta * step + count * 2) % count;
        if (!items[idx].is_sep && items[idx].enabled) return idx;
    }
    return IDX_NONE;
}

static void note_menu_open(NoteApp *app, NotePopoverKind kind, b32 kb_active) {
    note_app_close_popover(app, 1);
    app->popover = kind;
    app->menu_kb_active = kb_active ? 1 : 0;
    app->menu_prev_mx = app->last_mouse_x;
    app->menu_prev_my = app->last_mouse_y;
    app->menu_prev_valid = 1;
    if (kb_active) {
        NoteMenuItem items[NMENU_MAX_ITEMS];
        i32 n = note_menu_build(app, kind, items);
        app->menu_sel_idx = note_menu_first_enabled(items, n);
    } else {
        app->menu_sel_idx = IDX_NONE;
    }
}

static void note_menu_exec_item(NoteApp *app, const NoteMenuItem *it, f64 now_sec) {
    if (!app || !it || it->is_sep || !it->enabled) return;
    u32 cid = it->cmd_id;
    i32 act = it->custom_act;
    note_app_close_popover(app, 0);
    if (act == NMENU_ACT_RECENT) {
        note_app_toggle_popover(app, POP_RECENT);
        return;
    }
    if (act == NMENU_ACT_SETTINGS) {
        note_app_toggle_popover(app, POP_SETTINGS);
        return;
    }
    if (act == NMENU_ACT_EXIT) {
        note_app_request_quit(app);
        return;
    }
    if (cid != CMD_NONE) {
        (void)note_cmd_exec(app, cid, now_sec);
        NoteTab *tab = note_app_active_tab(app);
        if (tab && !tab->is_diff && tab->path[0]) {
            if (cid == CMD_TOGGLE_WORD_WRAP) note_app_save_file_pref(app, tab, FPREF_WRAP);
            else if (cid == CMD_TOGGLE_LINE_NUMBERS) note_app_save_file_pref(app, tab, FPREF_LINE_NUMS);
            else if (cid == CMD_TOGGLE_WHITESPACE) note_app_save_file_pref(app, tab, FPREF_WHITESPACE);
        }
    }
}

/* ---- Classic Menu Bar & Responsive Auto-Fold Width ---- */

i32 note_menu_expanded_toolbar_min_w(f32 z, i32 f12, i32 gear_w, i32 sep_w, const NoteTab *tab) {
    static const char *const kExpLabels[] = {
        "New", "Open", "Save", "Save As", "Recent",
        "Undo", "Redo", "Find",
        "Lines", "Wrap", "Space", "Tools", "Help",
    };
    i32 pad = ui_sc(z, NMENU_BTN_PAD_DP, NMENU_BTN_PAD_MIN);
    i32 total = gear_w + sep_w * 2;
    for (isize i = 0; i < countof(kExpLabels); ++i) {
        total += os_text_width(OS_FONT_BOLD, f12, str_from_cstr(kExpLabels[i])) + pad;
    }
    if (tab && !tab->is_diff && syn_lang_has_wysiwyg(tab->lang)) {
        b32 is_tbl = syn_lang_is_table(tab->lang);
        total += os_text_width(OS_FONT_BOLD, f12, is_tbl ? STR("Table") : STR("WYSIWYG")) + pad;
        if (is_tbl && tab->md_wysiwyg) {
            total += os_text_width(OS_FONT_BOLD, f12, STR("Header")) + pad;
        }
    }
    return total;
}

void note_menu_draw_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect row, i32 f12) {
    static const char *const kBarLabels[NMENU_BAR_COUNT] = { "File", "Edit", "View", "Tools", "Help" };
    static const char *const kBarTips[NMENU_BAR_COUNT] = {
        "File menu (Alt+F)",
        "Edit menu (Alt+E)",
        "View menu (Alt+V)",
        "Tools & Utilities (Alt+T)",
        "Help, Keybindings, Changelog & Updates (Alt+H)",
    };
    static const u8 kBarMnems[NMENU_BAR_COUNT] = { 'F', 'E', 'V', 'T', 'H' };

    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 pad = ui_sc(z, NMENU_BTN_PAD_DP, NMENU_BTN_PAD_MIN);

    b32 mouse_moved = (!app->menu_bar_prev_valid ||
                       inp->mouse_x != app->menu_bar_prev_mx ||
                       inp->mouse_y != app->menu_bar_prev_my) ? 1 : 0;
    app->menu_bar_prev_mx = inp->mouse_x;
    app->menu_bar_prev_my = inp->mouse_y;
    app->menu_bar_prev_valid = 1;

    /* Reserve width for the top-level menus so optional right toggles never crowd them */
    i32 menus_min_w = 0;
    for (i32 bi = 0; bi < NMENU_BAR_COUNT; ++bi) {
        menus_min_w += os_text_width(OS_FONT_BOLD, f12, str_from_cstr(kBarLabels[bi])) + pad;
    }

    if (tab && !tab->is_diff && syn_lang_has_wysiwyg(tab->lang)) {
        b32 is_tbl = syn_lang_is_table(tab->lang);
        Str wlbl = is_tbl ? STR("Table") : STR("WYSIWYG");
        i32 ww = os_text_width(OS_FONT_BOLD, f12, wlbl) + pad;
        if (row.w >= ww + menus_min_w) {
            Rect wr = rect_cut_right(&row, ww);
            UiBtnResult wres = ui_button(&ui->f, wr, wlbl, f12, 1, tab->md_wysiwyg, 0, 1);
            if (tab->md_wysiwyg && wr.w > 2) {
                draw_rect_fill(c, rect_get_bottom(wr, NMENU_STRIPE_H), th->accent_bg);
            }
            if (wres.clicked) {
                note_app_toggle_md_wysiwyg(app);
                *ui->f.needs_redraw = 1;
            }
            if (wres.hovered && app->popover == POP_NONE) {
                note_chrome_set_tooltip(ui, ca, wr,
                                        note_cmd_fmt_tip(app, is_tbl ? "Toggle Table Grid"
                                                                     : "Toggle Markdown WYSIWYG",
                                                         CMD_TOGGLE_MD_WYSIWYG), 1);
            }
        }
        if (is_tbl && tab->md_wysiwyg) {
            Str hlbl = STR("Header");
            i32 hw = os_text_width(OS_FONT_BOLD, f12, hlbl) + pad;
            if (row.w >= hw + menus_min_w) {
                Rect hr = rect_cut_right(&row, hw);
                b32 hdr_on = tab->table ? tab->table->has_header : 1;
                UiBtnResult hres = ui_button(&ui->f, hr, hlbl, f12, 1, hdr_on, 0, 1);
                if (hdr_on && hr.w > 2) {
                    draw_rect_fill(c, rect_get_bottom(hr, NMENU_STRIPE_H), th->accent_bg);
                }
                if (hres.clicked) {
                    (void)note_table_exec_cmd(app, CMD_TABLE_TOGGLE_HEADER, ui->now_sec);
                    *ui->f.needs_redraw = 1;
                }
                if (hres.hovered && app->popover == POP_NONE) {
                    note_chrome_set_tooltip(ui, ca, hr, STR("Toggle Sticky Header Row"), 1);
                }
            }
        }
    }

    Rect *anchors[NMENU_BAR_COUNT] = {
        &ca->menu_file_btn,
        &ca->menu_edit_btn,
        &ca->menu_view_btn,
        &ca->tools_btn,
        &ca->menu_help_btn,
    };

    /* Pre-pass: compute all menu bar button rects & resolve hover-switch before drawing */
    Rect btn_rects[NMENU_BAR_COUNT];
    i32 btn_count = 0;
    for (i32 bi = 0; bi < NMENU_BAR_COUNT; ++bi) {
        Str lbl = str_from_cstr(kBarLabels[bi]);
        i32 bw = os_text_width(OS_FONT_BOLD, f12, lbl) + pad;
        if (row.w < bw) break;
        btn_rects[bi] = rect_cut_left(&row, bw);
        *anchors[bi] = btn_rects[bi];
        btn_count = bi + 1;
    }

    b32 menu_open = note_is_menu_popover(app->popover);
    if (menu_open && !inp->btn_pressed[OS_MBTN_LEFT] && (!app->menu_kb_active || mouse_moved)) {
        for (i32 bi = 0; bi < btn_count; ++bi) {
            NotePopoverKind kind = kNoteMenuCycle[bi];
            if (app->popover != kind &&
                ui_region_contains(btn_rects[bi], inp->mouse_x, inp->mouse_y)) {
                note_menu_open(app, kind, 0);
                *ui->f.needs_redraw = 1;
                break;
            }
        }
    }

    b32 show_ul = ((inp->mods & OS_MOD_ALT) != 0 || menu_open) ? 1 : 0;
    UiFrame menu_f = ui->f;
    menu_f.allow_input = (ui->f.allow_input || menu_open) ? 1 : 0;

    for (i32 bi = 0; bi < btn_count; ++bi) {
        Str lbl = str_from_cstr(kBarLabels[bi]);
        Rect br = btn_rects[bi];
        NotePopoverKind kind = kNoteMenuCycle[bi];
        b32 active = (app->popover == kind) ? 1 : 0;
        UiBtnResult res = ui_button(&menu_f, br, lbl, f12, 1, active, 0, 1);
        if (active && br.w > 2) {
            draw_rect_fill(c, rect_get_bottom(br, NMENU_STRIPE_H), th->accent_bg);
        }
        if (show_ul) {
            OS_FontStyle fst = active ? OS_FONT_BOLD : OS_FONT_REGULAR;
            OS_FontMetrics fm = os_font_metrics(fst, f12);
            i32 tw = os_text_width(fst, f12, lbl);
            i32 tx = br.x + i32_max(UI_BTN_PAD_X_MIN, (br.w - tw) / 2);
            i32 ty = br.y + (br.h - fm.line_height) / 2;
            canvas_push_clip(c, br);
            note_menu_draw_mnemonic_ul(c, fst, f12, tx, ty,
                                       br.y + br.h - NMENU_STRIPE_H - 1, lbl,
                                       kBarMnems[bi], th->text);
            canvas_pop_clip(c);
        }
        if (res.clicked) {
            if (active) {
                note_app_close_popover(app, 1);
            } else {
                note_menu_open(app, kind, 0);
            }
            ca->clicked_chrome_toggle = 1;
            *ui->f.needs_redraw = 1;
        } else if (res.hovered && !menu_open && app->popover == POP_NONE) {
            note_chrome_set_tooltip(ui, ca, br, str_from_cstr(kBarTips[bi]), 1);
        }
    }
}

/* ---- Unified Dropdown Rect Calculation & Rendering ---- */

static Rect note_menu_anchor_rect(const ChromeAnchors *ca, NotePopoverKind kind) {
    if (kind == POP_MENU_FILE) return ca->menu_file_btn;
    if (kind == POP_MENU_EDIT) return ca->menu_edit_btn;
    if (kind == POP_MENU_VIEW) return ca->menu_view_btn;
    if (kind == POP_TOOLS)     return ca->tools_btn;
    if (kind == POP_MENU_HELP) return ca->menu_help_btn;
    return rect_make(0, 0, 0, 0);
}

static Rect note_menu_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                i32 win_w, i32 win_h, f32 z) {
    NoteMenuItem items[NMENU_MAX_ITEMS];
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) return rect_make(0, 0, 0, 0);

    i32 nav_bot = ca->tabs_h + ca->tool_h;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    i32 chk_col = ui_sc(z, NMENU_CHK_COL_DP, NMENU_CHK_COL_MIN);
    i32 key_gap = ui_sc(z, NMENU_KEY_GAP_DP, NMENU_KEY_GAP_MIN);

    i32 widest = 0;
    i32 want_h = pad * 2;
    for (i32 i = 0; i < count; ++i) {
        if (items[i].is_sep) {
            want_h += NMENU_DIV_H;
            continue;
        }
        want_h += row_h;
        i32 lw = os_text_width(OS_FONT_REGULAR, f12, str_from_cstr(items[i].label));
        char sc_buf[NMENU_SC_CAP];
        Str sc = note_menu_item_shortcut(app, &items[i], sc_buf, (isize)sizeof(sc_buf));
        i32 kw = (sc.len > 0) ? os_text_width(OS_FONT_REGULAR, f12, sc) : 0;
        i32 rw = chk_col + lw + (kw > 0 ? (key_gap + kw) : 0) + text_pad;
        if (rw > widest) widest = rw;
    }

    i32 avail_w = i32_max(1, win_w);
    i32 min_w = ui_sc(z, NMENU_W_DP, NMENU_MIN_W);
    i32 pw = i32_min(i32_max(min_w, widest + pad * 2), avail_w);
    i32 pop_top = i32_max(0, nav_bot - 1);
    i32 avail_h = i32_max(1, win_h - pop_top);
    i32 max_h = i32_min(avail_h, i32_max(POP_MIN_CLAMP_H, avail_h - POP_EDGE_PAD));
    i32 ph = i32_min(want_h, max_h);
    Rect anc = note_menu_anchor_rect(ca, app->popover);
    b32 right_align = (!app->classic_menus && !app->toolbar_auto_folded &&
                       (app->popover == POP_TOOLS || app->popover == POP_MENU_HELP)) ? 1 : 0;
    return note_pop_anchor_below(anc, right_align, pw, ph, nav_bot, win_w, win_h);
}

static void note_menu_draw(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;

    NoteMenuItem items[NMENU_MAX_ITEMS];
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) return;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    i32 chk_col = ui_sc(z, NMENU_CHK_COL_DP, NMENU_CHK_COL_MIN);
    i32 chk_sz = ui_sc(z, NMENU_CHK_SZ_DP, NMENU_CHK_SZ_MIN);
    i32 key_gap = ui_sc(z, NMENU_KEY_GAP_DP, NMENU_KEY_GAP_MIN);

    Rect inner = rect_pad(pop_rect, pad);
    Rect row_rects[NMENU_MAX_ITEMS];
    i32 vis_count = 0;
    {
        Rect rem = inner;
        for (i32 i = 0; i < count; ++i) {
            if (items[i].is_sep) {
                if (rem.h < NMENU_DIV_H) break;
                row_rects[i] = rect_cut_top(&rem, NMENU_DIV_H);
            } else {
                if (rem.h < row_h) break;
                row_rects[i] = rect_cut_top(&rem, row_h);
            }
            vis_count = i + 1;
        }
    }

    i32 hov_idx = IDX_NONE;
    if (puf->allow_input && ui_region_contains(inner, inp->mouse_x, inp->mouse_y)) {
        for (i32 i = 0; i < vis_count; ++i) {
            if (!items[i].is_sep && items[i].enabled &&
                ui_region_contains(row_rects[i], inp->mouse_x, inp->mouse_y)) {
                hov_idx = i;
                break;
            }
        }
    }

    b32 mouse_moved = (!app->menu_prev_valid ||
                       inp->mouse_x != app->menu_prev_mx ||
                       inp->mouse_y != app->menu_prev_my) ? 1 : 0;
    app->menu_prev_mx = inp->mouse_x;
    app->menu_prev_my = inp->mouse_y;
    app->menu_prev_valid = 1;

    if (mouse_moved) {
        if (hov_idx >= 0) {
            app->menu_sel_idx = hov_idx;
            app->menu_kb_active = 0;
        } else if (!app->menu_kb_active) {
            app->menu_sel_idx = IDX_NONE;
        }
    }

    i32 hi_idx = IDX_NONE;
    if (app->menu_kb_active) {
        if (app->menu_sel_idx >= 0 && app->menu_sel_idx < vis_count &&
            !items[app->menu_sel_idx].is_sep && items[app->menu_sel_idx].enabled) {
            hi_idx = app->menu_sel_idx;
        }
    } else {
        hi_idx = hov_idx;
    }

    b32 show_mnem = (app->menu_kb_active || (inp->mods & OS_MOD_ALT) != 0) ? 1 : 0;

    UiStyle hidden_st = *puf->style;
    hidden_st.text = rgba(0, 0, 0, 0);
    hidden_st.accent_fg = rgba(0, 0, 0, 0);
    hidden_st.muted = rgba(0, 0, 0, 0);

    OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 exec_idx = IDX_NONE;

    canvas_push_clip(c, inner);
    for (i32 i = 0; i < vis_count; ++i) {
        const NoteMenuItem *it = &items[i];
        Rect rr = row_rects[i];
        if (it->is_sep) {
            draw_rect_fill(c, rect_make(rr.x + NMENU_DIV_PAD_X, rr.y + rr.h / 2,
                                        i32_max(0, rr.w - NMENU_DIV_PAD_X * 2), 1),
                           th->bar_border);
            continue;
        }

        UiStyle row_st = hidden_st;
        b32 is_sel = 0;
        if (i != hi_idx) {
            row_st.hover_bg = rgba(0, 0, 0, 0);
        } else if (app->menu_kb_active) {
            is_sel = 1;
            row_st.hover_bg = th->accent_bg;
        }

        UiFrame row_f = *puf;
        row_f.style = &row_st;
        row_f.allow_input = (puf->allow_input && it->enabled) ? 1 : 0;

        Str lbl = str_from_cstr(it->label);
        UiBtnResult rres = ui_list_row(&row_f, rr, lbl, STR_EMPTY, f12, is_sel, pop_allow_click);
        if (rres.clicked) exec_idx = i;

        b32 kb_hi = (i == hi_idx && app->menu_kb_active) ? 1 : 0;
        Color fg = kb_hi ? th->accent_fg : th->text;
        Color sc_col = kb_hi ? th->accent_fg : th->muted_text;
        if (!it->enabled) {
            fg.a = UI_BTN_DISABLED_A;
            sc_col.a = UI_BTN_DISABLED_A;
        }

        if (it->is_toggle && it->checked) {
            Rect ck_r = rect_make(rr.x + (chk_col - chk_sz) / 2,
                                  rr.y + (rr.h - chk_sz) / 2, chk_sz, chk_sz);
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, fg);
        }

        char sc_buf[NMENU_SC_CAP];
        Str sc = note_menu_item_shortcut(app, it, sc_buf, (isize)sizeof(sc_buf));
        i32 sc_w = (sc.len > 0) ? os_text_width(OS_FONT_REGULAR, f12, sc) : 0;

        i32 ty = rr.y + (rr.h - fm_reg.line_height) / 2;
        i32 lbl_x = rr.x + chk_col;
        i32 lbl_max_w = i32_max(1, rr.w - chk_col - text_pad - (sc_w > 0 ? (sc_w + key_gap) : 0));
        Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, lbl, lbl_max_w);

        canvas_push_clip(c, rr);
        draw_text(c, OS_FONT_REGULAR, f12, lbl_x, ty, fit_lbl, fg);
        if (show_mnem && it->enabled && it->mnemonic != 0) {
            note_menu_draw_mnemonic_ul(c, OS_FONT_REGULAR, f12, lbl_x, ty,
                                       rr.y + rr.h - NMENU_UNDER_PAD_BOT, fit_lbl,
                                       it->mnemonic, fg);
        }
        if (sc.len > 0 && rr.w > chk_col + sc_w + text_pad * 2) {
            draw_text(c, OS_FONT_REGULAR, f12, rr.x + rr.w - text_pad - sc_w, ty, sc, sc_col);
        }
        canvas_pop_clip(c);
    }
    canvas_pop_clip(c);

    if (exec_idx >= 0 && exec_idx < count) {
        note_menu_exec_item(app, &items[exec_idx], ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
}

/* ---- Windows Menu Hotkeys & Keyboard Navigation ---- */

b32 note_menu_try_hotkey(NoteApp *app, OS_Key k, u32 mods, b32 *out_redraw) {
    if (!app) return 0;
    u32 m = mods & (u32)NMENU_MOD_MASK;
    if (k == OS_KEY_F10 && m == 0) {
        if (note_is_menu_popover(app->popover)) {
            note_app_close_popover(app, 1);
            app->focus = FOCUS_EDITOR;
        } else {
            note_menu_open(app, POP_MENU_FILE, 1);
        }
        if (out_redraw) *out_redraw = 1;
        return 1;
    }
    if (m == OS_MOD_ALT) {
        NotePopoverKind target = POP_NONE;
        if (k == OS_KEY_F)      target = POP_MENU_FILE;
        else if (k == OS_KEY_E) target = POP_MENU_EDIT;
        else if (k == OS_KEY_V) target = POP_MENU_VIEW;
        else if (k == OS_KEY_T) target = POP_TOOLS;
        else if (k == OS_KEY_H) target = POP_MENU_HELP;
        if (target != POP_NONE) {
            if (app->popover == target) {
                note_app_close_popover(app, 1);
                app->focus = FOCUS_EDITOR;
            } else {
                note_menu_open(app, target, 1);
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}

b32 note_menu_handle_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw) {
    if (!app || !note_is_menu_popover(app->popover)) return 0;
    b32 ctrl = (mods & OS_MOD_CTRL) != 0;
    b32 alt = (mods & OS_MOD_ALT) != 0;

    if (k == OS_KEY_ESCAPE) {
        note_app_close_popover(app, 1);
        app->focus = FOCUS_EDITOR;
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    if (!ctrl && !alt && (k == OS_KEY_LEFT || k == OS_KEY_RIGHT)) {
        i32 cur_idx = 0;
        for (i32 i = 0; i < NMENU_BAR_COUNT; ++i) {
            if (kNoteMenuCycle[i] == app->popover) {
                cur_idx = i;
                break;
            }
        }
        i32 step = (k == OS_KEY_RIGHT) ? 1 : (NMENU_BAR_COUNT - 1);
        note_menu_open(app, kNoteMenuCycle[(cur_idx + step) % NMENU_BAR_COUNT], 1);
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    NoteMenuItem items[NMENU_MAX_ITEMS];
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) return 0;

    if (!ctrl && !alt && (k == OS_KEY_DOWN || k == OS_KEY_UP)) {
        app->menu_sel_idx = note_menu_step_enabled(items, count, app->menu_sel_idx,
                                                   (k == OS_KEY_DOWN) ? 1 : -1);
        app->menu_kb_active = 1;
        if (out_redraw) *out_redraw = 1;
        return 1;
    }
    if (!ctrl && !alt && (k == OS_KEY_HOME || k == OS_KEY_END)) {
        app->menu_sel_idx = (k == OS_KEY_HOME) ? note_menu_first_enabled(items, count)
                                               : note_menu_last_enabled(items, count);
        app->menu_kb_active = 1;
        if (out_redraw) *out_redraw = 1;
        return 1;
    }
    if (!ctrl && !alt && k == OS_KEY_RETURN) {
        if (app->menu_sel_idx >= 0 && app->menu_sel_idx < count) {
            note_menu_exec_item(app, &items[app->menu_sel_idx], now_sec);
        }
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    if (!ctrl) {
        u8 ch = 0;
        if (k >= OS_KEY_A && k <= OS_KEY_Z) ch = (u8)('A' + (k - OS_KEY_A));
        else if (k == OS_KEY_ZERO)          ch = '0';
        if (ch != 0) {
            for (i32 i = 0; i < count; ++i) {
                if (!items[i].is_sep && items[i].enabled && items[i].mnemonic == ch) {
                    note_menu_exec_item(app, &items[i], now_sec);
                    if (out_redraw) *out_redraw = 1;
                    return 1;
                }
            }
        }
    }
    return 0;
}

b32 note_menu_process_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw) {
    if (note_menu_try_hotkey(app, k, mods, out_redraw)) return 1;
    if (note_is_menu_popover(app->popover)) {
        return note_menu_handle_key(app, k, mods, now_sec, out_redraw);
    }
    return 0;
}

static b32 note_menu_handle_inp(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || !note_is_menu_popover(app->popover)) return 0;
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        if (note_menu_process_key(app, inp->keys[i].key, inp->keys[i].mods, now_sec, out_redraw)) {
            consumed = 1;
            if (!note_is_menu_popover(app->popover)) break;
        }
    }
    return consumed;
}

#endif
