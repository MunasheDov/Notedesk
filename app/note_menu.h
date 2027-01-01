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
#include "app/note_i18n.h"

i32  note_menu_expanded_toolbar_min_w(const NoteApp *app, f32 z, i32 f12, i32 gear_w, i32 sep_w, const NoteTab *tab);
void note_menu_draw_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect row, i32 f12);
void note_chrome_set_tooltip(NoteUi *ui, ChromeAnchors *ca, Rect r, Str tip, b32 below);
b32  note_menu_try_hotkey(NoteApp *app, OS_Key k, u32 mods, b32 *out_redraw);
b32  note_menu_handle_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw);
b32  note_menu_process_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw);

#ifdef NOTE_MENU_IMPL

#include "app/note_modes.h"

enum {
    NMENU_MAX_ITEMS = 48,   NMENU_BAR_COUNT = 5,     NMENU_BTN_PAD_MIN = 10, NMENU_STRIPE_H = 2,
    NMENU_DIV_H = 7,        NMENU_DIV_PAD_X = 6,     NMENU_CHK_COL_MIN = 18, NMENU_CHK_SZ_MIN = 8,
    NMENU_KEY_GAP_MIN = 20, NMENU_MIN_W = 190,       NMENU_SC_CAP = 64,      NMENU_UNDER_MIN_W = 2,
    NMENU_UNDER_PAD_BOT = 2,
    NMENU_MOD_MASK = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
    NMENU_ACT_NONE = 0,     NMENU_ACT_RECENT = 1,    NMENU_ACT_SETTINGS = 2, NMENU_ACT_EXIT = 3,
};

static const f32 NMENU_BTN_PAD_DP = 18.0f;
static const f32 NMENU_CHK_COL_DP = 24.0f;
static const f32 NMENU_CHK_SZ_DP  = 10.0f;
static const f32 NMENU_KEY_GAP_DP = 28.0f;
static const f32 NMENU_W_DP       = 236.0f;

typedef struct {
    Str         label;
    Str         plugin_op;
    u32         cmd_id;
    u8          mnemonic;
    u8          is_sep;
    u8          is_toggle;
    u8          checked;
    u8          enabled;
    u8          custom_act;
    const char *fallback_shortcut;
} NoteMenuItem;

static const NotePopoverKind kNoteMenuCycle[NMENU_BAR_COUNT] = {
    POP_MENU_FILE, POP_MENU_EDIT, POP_MENU_VIEW, POP_TOOLS, POP_MENU_HELP,
};

static u8 note_menu_ascii_upper(u8 ch) { return (ch >= 'a' && ch <= 'z') ? (u8)(ch - ('a' - 'A')) : ch; }

void note_chrome_set_tooltip(NoteUi *ui, ChromeAnchors *ca, Rect r, Str tip, b32 below) {
    const OS_Input *inp = ui->f.inp;
    if (tip.len <= 0 || inp->btn_down[OS_MBTN_LEFT] || inp->btn_down[OS_MBTN_RIGHT] ||
        inp->btn_down[OS_MBTN_MIDDLE]) return;
    note_set_hover_tooltip(ui->app, tip, r.x + r.w / 2, below ? (r.y + r.h) : r.y, below, ui->now_sec);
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

static void note_menu_push(const NoteApp *app, NotePopoverKind kind,
                           NoteMenuItem *items, i32 *io_count, const char *label,
                           u32 cmd_id, u8 mnem, b32 is_toggle, b32 checked,
                           b32 enabled, i32 custom_act, const char *fallback_sc) {
    if (*io_count >= NMENU_MAX_ITEMS) return;
    if (cmd_id != CMD_NONE && note_data_menu_is_hidden(app, kind, cmd_id)) return;
    NoteMenuItem *it = &items[(*io_count)++];
    mem_zero(it, sizeof(*it));
    it->label = note_tr_cstr(app, label);
    it->cmd_id = cmd_id;
    it->mnemonic = mnem;
    it->is_toggle = is_toggle ? 1u : 0u;
    it->checked = checked ? 1u : 0u;
    it->enabled = enabled ? 1u : 0u;
    it->custom_act = (u8)custom_act;
    it->fallback_shortcut = fallback_sc;
}

static void note_menu_push_sep(NoteMenuItem *items, i32 *io_count) {
    if (*io_count <= 0 || *io_count >= NMENU_MAX_ITEMS) return;
    if (items[*io_count - 1].is_sep) return;
    NoteMenuItem *it = &items[(*io_count)++];
    mem_zero(it, sizeof(*it));
    it->is_sep = 1;
}

enum {
    NMEN_E_ALWAYS = 0, NMEN_E_TAB = 1, NMEN_E_TEXT = 2, NMEN_E_RELOAD = 3,
    NMEN_E_REOPEN = 4, NMEN_E_UNDO = 5, NMEN_E_REDO = 6, NMEN_E_SAVED = 7,
    NMEN_M_ALL    = 0u,
    NMEN_M_PLAIN  = 1u << NOTE_MODE_PLAIN,
    NMEN_M_CODE   = 1u << NOTE_MODE_CODE,
    NMEN_M_DOC    = 1u << NOTE_MODE_DOCUMENT,
    NMEN_M_MD     = 1u << NOTE_MODE_MARKDOWN,
    NMEN_M_HTML   = 1u << NOTE_MODE_HTML,
    NMEN_M_SHEET  = 1u << NOTE_MODE_SPREADSHEET,
    NMEN_M_PROSE  = NMEN_M_DOC | NMEN_M_MD | NMEN_M_HTML,
};

typedef struct {
    const char *label;
    u32         cmd_id;
    u8          mnemonic;
    u8          en_rule;
    u8          custom_act;
    u16         mode_mask;
    const char *fallback_sc;
} NoteMenuSpec;

static u32 note_menu_tab_mode_mask(const NoteTab *tab) {
    if (!tab || tab->is_diff) return NMEN_M_PLAIN;
    NoteDocMode m = (tab->doc_mode < NOTE_MODE_COUNT) ? tab->doc_mode : NOTE_MODE_PLAIN;
    u32 bit = 1u << (u32)m;
    if (tab->word_mode) bit |= NMEN_M_DOC;
    if (tab->lang == SYN_LANG_MARKDOWN) bit |= NMEN_M_MD;
    if (tab->lang == SYN_LANG_HTML) bit |= NMEN_M_HTML;
    if (syn_lang_is_table(tab->lang)) bit |= NMEN_M_SHEET;
    if (tab->lang != SYN_LANG_PLAIN && tab->lang != SYN_LANG_MARKDOWN &&
        tab->lang != SYN_LANG_HTML && !syn_lang_is_table(tab->lang)) {
        bit |= NMEN_M_CODE;
    }
    return bit;
}

static b32 note_menu_rule_enabled(u8 rule, const NoteApp *app, const NoteTab *tab) {
    b32 is_text = (tab && !tab->is_diff) ? 1 : 0;
    switch (rule) {
        case NMEN_E_TAB:    return tab != 0;
        case NMEN_E_TEXT:   return is_text;
        case NMEN_E_RELOAD:
        case NMEN_E_SAVED:  return is_text && tab->path[0] && !tab->is_scratch;
        case NMEN_E_REOPEN: return app && app->closed_tab_count > 0;
        case NMEN_E_UNDO:   return is_text && note_tab_can_undo(tab);
        case NMEN_E_REDO:   return is_text && note_tab_can_redo(tab);
        default:            return 1;
    }
}

static void note_menu_emit_specs(NotePopoverKind kind, NoteMenuItem *items, i32 *io_count,
                                 const NoteMenuSpec *specs, isize spec_count,
                                 const NoteApp *app, const NoteTab *tab) {
    b32 is_text = (tab && !tab->is_diff) ? 1 : 0;
    NoteEol eol = is_text ? tab->doc.eol : NOTE_EOL_LF;
    u32 mbits = note_menu_tab_mode_mask(tab);
    for (isize i = 0; i < spec_count; ++i) {
        const NoteMenuSpec *sp = &specs[i];
        if (!sp->label) {
            note_menu_push_sep(items, io_count);
            continue;
        }
        if (sp->mode_mask != NMEN_M_ALL && (mbits & (u32)sp->mode_mask) == 0) continue;
        b32 is_tog = (sp->cmd_id == CMD_EOL_LF || sp->cmd_id == CMD_EOL_CRLF ||
                      sp->cmd_id == CMD_EOL_CR || sp->cmd_id == CMD_MACRO_RECORD);
        b32 chk = (sp->cmd_id == CMD_MACRO_RECORD)
                      ? (app && app->macro_recording)
                      : (is_tog && is_text &&
                         ((sp->cmd_id == CMD_EOL_LF && eol == NOTE_EOL_LF) ||
                          (sp->cmd_id == CMD_EOL_CRLF && eol == NOTE_EOL_CRLF) ||
                          (sp->cmd_id == CMD_EOL_CR && eol == NOTE_EOL_CR)));
        b32 en = note_menu_rule_enabled(sp->en_rule, app, tab);
        note_menu_push(app, kind, items, io_count, sp->label, sp->cmd_id, sp->mnemonic,
                       is_tog, chk, en, (i32)sp->custom_act, sp->fallback_sc);
    }
}

static i32 note_menu_build_view(const NoteApp *app, const NoteTab *tab, NoteMenuItem *items) {
    i32 n = 0;
    b32 is_text = (tab && !tab->is_diff) ? 1 : 0;
    u32 mbits = note_menu_tab_mode_mask(tab);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Back", CMD_NAV_BACK, 'B', 0, 0, is_text && note_tab_hist_can_back(tab), NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Forward", CMD_NAV_FORWARD, 'A', 0, 0, is_text && note_tab_hist_can_forward(tab), NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Address Bar", CMD_FOCUS_ADDRESS, 'D', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Document Mode\xE2\x80\xA6", CMD_OPEN_MODE_PICKER, 'K', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Word Wrap", CMD_TOGGLE_WORD_WRAP, 'W', 1, app->word_wrap, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Line Numbers", CMD_TOGGLE_LINE_NUMBERS, 'L', 1, note_tab_wants_line_numbers(app, tab), 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Show Whitespace", CMD_TOGGLE_WHITESPACE, 'S', 1, app->show_whitespace, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Minimap", CMD_TOGGLE_MINIMAP, 'M', 1, app->show_minimap, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Folder Sidebar", CMD_TOGGLE_DIR_BROWSER, 'R', 1, app->show_dir_browser, 1, NMENU_ACT_NONE, 0);
    if (is_text && !tab->doc.is_binary && syn_lang_has_wysiwyg(tab->lang) && tab->lang != SYN_LANG_HTML) {
        b32 is_tbl = syn_lang_is_table(tab->lang);
        note_menu_push(app, POP_MENU_VIEW, items, &n, is_tbl ? "Table Grid" : "Markdown WYSIWYG", CMD_TOGGLE_MD_WYSIWYG, 'Y', 1, tab->md_wysiwyg, 1, NMENU_ACT_NONE, 0);
        if (is_tbl && tab->md_wysiwyg) {
            note_menu_push(app, POP_MENU_VIEW, items, &n, "Sticky Header Row", CMD_TABLE_TOGGLE_HEADER, 'H', 1, tab->table ? tab->table->has_header : 1, 1, NMENU_ACT_NONE, 0);
        }
    }
    if (is_text && (mbits & NMEN_M_HTML) != 0) {
        note_menu_push(app, POP_MENU_VIEW, items, &n, "HTML WYSIWYG", CMD_TOGGLE_HTML_WYSIWYG, 'H', 1, tab->view_id == VIEW_HTML_WYSIWYG, 1, NMENU_ACT_NONE, 0);
    }
    if (is_text && note_tab_supports_visual_preview(tab)) {
        const char *vl = note_path_is_3d_model(tab->path) ? "3D Preview" : "Visual Preview";
        note_menu_push(app, POP_MENU_VIEW, items, &n, vl, CMD_TOGGLE_VISUAL_PREVIEW, 'V', 1, tab->view_id == VIEW_VISUAL_PREVIEW, 1, NMENU_ACT_NONE, 0);
    }
    if (is_text && (tab->doc.is_binary || tab->codec_id == CODEC_ID_BIN || tab->view_id == VIEW_BIN_INFO)) {
        note_menu_push(app, POP_MENU_VIEW, items, &n, "Binary Inspector", CMD_TOGGLE_BIN_VIEW, 'Y', 1, tab->view_id == VIEW_BIN_INFO, 1, NMENU_ACT_NONE, 0);
    }
    note_menu_push_sep(items, &n);
    if (is_text && (mbits & NMEN_M_PROSE) != 0) {
        note_menu_push(app, POP_MENU_VIEW, items, &n, "Word Processing Mode", CMD_TOGGLE_WORD_MODE, 'G', 1, tab->word_mode, 1, NMENU_ACT_NONE, 0);
        if (tab->word_mode || (mbits & NMEN_M_DOC) != 0) {
            note_menu_push(app, POP_MENU_VIEW, items, &n, "Page Layout", CMD_WORD_PAGE_LAYOUT, 'Q', 1, tab->word_page_layout, tab->word_mode, NMENU_ACT_NONE, 0);
            note_menu_push(app, POP_MENU_VIEW, items, &n, "Reveal Codes", CMD_WORD_REVEAL_CODES, 'C', 1, app->show_reveal_codes, 1, NMENU_ACT_NONE, 0);
        }
        note_menu_push(app, POP_MENU_VIEW, items, &n, "Document Outline", CMD_WORD_OUTLINE, 'U', 1, app->show_outline, 1, NMENU_ACT_NONE, 0);
    }
    if (is_text && ((mbits & NMEN_M_CODE) != 0 || tab->doc.is_binary || tab->codec_id == CODEC_ID_BIN || tab->hex_mode)) {
        note_menu_push(app, POP_MENU_VIEW, items, &n, "Hex View", CMD_TOGGLE_HEX_VIEW, 'X', 1, tab->hex_mode, 1, NMENU_ACT_NONE, 0);
    }
    if (is_text && !tab->doc.is_binary && tab->lang == SYN_LANG_JSON) {
        note_menu_push(app, POP_MENU_VIEW, items, &n, "JSON Tree View", CMD_TOGGLE_JSON_TREE, 'J', 1, tab->view_id == VIEW_JSON_TREE, 1, NMENU_ACT_NONE, 0);
    }
    note_menu_push_sep(items, &n);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Split Editor", CMD_SPLIT_TOGGLE, 'T', 1, app->split_active, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Split Same File", CMD_SPLIT_SAME_FILE, 'E', 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Word Count", CMD_TOGGLE_WORD_COUNT, 'N', 1, app->show_word_count, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Spell Check", CMD_TOGGLE_SPELL_CHECK, 0, 1, app->spell_check, 1, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Fold / Unfold Block", CMD_FOLD_TOGGLE, 0, 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Fold All", CMD_FOLD_ALL, 0, 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Unfold All", CMD_UNFOLD_ALL, 0, 0, 0, is_text, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Zoom In", CMD_FONT_SIZE_INC, 'I', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Zoom Out", CMD_FONT_SIZE_DEC, 'O', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Reset Zoom", CMD_FONT_SIZE_RESET, '0', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push_sep(items, &n);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Distraction-Free", CMD_TOGGLE_DISTRACTION_FREE, 'F', 1, app->distraction_free, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Command Palette\xE2\x80\xA6", CMD_OPEN_PALETTE, 'P', 0, 0, 1, NMENU_ACT_NONE, 0);
    note_menu_push(app, POP_MENU_VIEW, items, &n, "Theme Studio\xE2\x80\xA6", CMD_OPEN_THEME_STUDIO, 'Z', 0, 0, 1, NMENU_ACT_NONE, 0);
    if (note_diff_is_active(app)) {
        note_menu_push_sep(items, &n);
        note_menu_push(app, POP_MENU_VIEW, items, &n, "Close Diff Tab", CMD_DIFF_CLOSE, 'X', 0, 0, 1, NMENU_ACT_NONE, 0);
    }
    return n;
}

static i32 note_menu_build(const NoteApp *app, NotePopoverKind kind, NoteMenuItem *items) {
    static const NoteMenuSpec kFileMenu[] = {
        { "New Scratch", CMD_NEW_SCRATCH, 'N', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Open\xE2\x80\xA6", CMD_OPEN_FILE, 'O', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Recent Files\xE2\x80\xA6", CMD_OPEN_RECENT, 'R', NMEN_E_ALWAYS, NMENU_ACT_RECENT, NMEN_M_ALL, 0 },
        { "Sessions\xE2\x80\xA6", CMD_SESSIONS, 'M', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Save", CMD_SAVE, 'S', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Save As\xE2\x80\xA6", CMD_SAVE_AS, 'A', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Reload from Disk", CMD_RELOAD_FILE, 'L', NMEN_E_RELOAD, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Export\xE2\x80\xA6", CMD_EXPORT_MENU, 'E', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Print\xE2\x80\xA6", CMD_PRINT, 'P', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Close Tab", CMD_CLOSE_TAB, 'C', NMEN_E_TAB, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Reopen Closed Tab", CMD_REOPEN_CLOSED_TAB, 'T', NMEN_E_REOPEN, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Exit", CMD_NONE, 'X', NMEN_E_ALWAYS, NMENU_ACT_EXIT, NMEN_M_ALL, "Alt+F4" },
    };
    static const NoteMenuSpec kEditMenu[] = {
        { "Undo", CMD_UNDO, 'U', NMEN_E_UNDO, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Redo", CMD_REDO, 'R', NMEN_E_REDO, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Cut", CMD_CUT, 'T', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Copy", CMD_COPY, 'C', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Paste", CMD_PASTE, 'P', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Paste Plain", CMD_PASTE_PLAIN, 'V', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_PROSE, 0 },
        { "Select All", CMD_SELECT_ALL, 'A', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Add Next Occurrence", CMD_ADD_NEXT_OCCURRENCE, 'X', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Clear Formatting", CMD_CLEAR_FORMATTING, 'L', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_PROSE, 0 },
        { "Insert Link\xE2\x80\xA6", CMD_INSERT_LINK, 'K', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_PROSE, 0 },
        { "Add Comment\xE2\x80\xA6", CMD_ADD_COMMENT, 'O', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_PROSE, 0 },
        { "Version History\xE2\x80\xA6", CMD_VERSION_HISTORY, 'S', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_PROSE, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Insert Row Above", CMD_TABLE_INSERT_ROW_ABOVE, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_SHEET, 0 },
        { "Insert Row Below", CMD_TABLE_INSERT_ROW_BELOW, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_SHEET, 0 },
        { "Delete Row", CMD_TABLE_DELETE_ROW, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_SHEET, 0 },
        { "Insert Column Left", CMD_TABLE_INSERT_COL_LEFT, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_SHEET, 0 },
        { "Insert Column Right", CMD_TABLE_INSERT_COL_RIGHT, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_SHEET, 0 },
        { "Delete Column", CMD_TABLE_DELETE_COL, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_SHEET, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Find\xE2\x80\xA6", CMD_FIND, 'F', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Replace\xE2\x80\xA6", CMD_FIND_REPLACE, 'H', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Find in Folder\xE2\x80\xA6", CMD_FIND_IN_FOLDER, 0, NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Find in Open Tabs\xE2\x80\xA6", CMD_FIND_IN_TABS, 'I', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Go To Line\xE2\x80\xA6", CMD_GOTO_LINE, 'G', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Toggle Bookmark", CMD_TOGGLE_BOOKMARK, 'B', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Next Bookmark", CMD_NEXT_BOOKMARK, 'N', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Join Lines", CMD_JOIN_LINES, 'J', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Reflow Paragraph", CMD_REFLOW_PARAGRAPH, 'Q', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Insert Date/Time", CMD_INSERT_DATETIME, 'D', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Settings\xE2\x80\xA6", CMD_OPEN_SETTINGS, 'E', NMEN_E_ALWAYS, NMENU_ACT_SETTINGS, NMEN_M_ALL, "Ctrl+," },
    };
    static const NoteMenuSpec kToolsMenu[] = {
        { "Format Document", CMD_FORMAT_DOC, 'F', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Toggle Line Comment", CMD_TOGGLE_COMMENT, 'C', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_CODE | NMEN_M_HTML, 0 },
        { "Duplicate Line", CMD_DUPLICATE_LINE, 'D', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Move Line Up", CMD_MOVE_LINE_UP, 'M', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Move Line Down", CMD_MOVE_LINE_DOWN, 'N', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Trim Trailing Whitespace", CMD_TRIM_WHITESPACE, 'W', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Sort Lines (A \xE2\x86\x92 Z)", CMD_SORT_LINES_ASC, 'A', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Sort Lines (Z \xE2\x86\x92 A)", CMD_SORT_LINES_DESC, 'Z', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Deduplicate Lines", CMD_DEDUPE_LINES, 'Q', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Remove Blank Lines", CMD_REMOVE_BLANK_LINES, 'K', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Reverse Lines", CMD_REVERSE_LINES, 'S', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Number Lines", CMD_NUMBER_LINES, 'I', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "UPPERCASE", CMD_CASE_UPPER, 'U', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "lowercase", CMD_CASE_LOWER, 'L', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Title Case", CMD_CASE_TITLE, 'T', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Line Endings \xE2\x86\x92 LF (\\n)", CMD_EOL_LF, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Line Endings \xE2\x86\x92 CRLF (\\r\\n)", CMD_EOL_CRLF, 'R', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Line Endings \xE2\x86\x92 CR (\\r)", CMD_EOL_CR, 'E', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Compare Files\xE2\x80\xA6", CMD_DIFF_COMPARE, 'P', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Compare with Saved", CMD_DIFF_WITH_SAVED, 'V', NMEN_E_SAVED, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Compare with Clipboard", CMD_DIFF_WITH_CLIPBOARD, 'B', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Pipe Selection\xE2\x80\xA6", CMD_PIPE_COMMAND, 'X', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Run File Task", CMD_RUN_FILE_TASK, 0, NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Output Console", CMD_TOGGLE_CONSOLE, 'O', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Configure File Tasks\xE2\x80\xA6", CMD_CONFIGURE_TASKS, 0, NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Record Macro", CMD_MACRO_RECORD, 'G', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Play Macro", CMD_MACRO_PLAY, 'Y', NMEN_E_TEXT, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Plugins & Diagnostics\xE2\x80\xA6", CMD_OPEN_PLUGINS, 0, NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
    };
    static const NoteMenuSpec kHelpMenu[] = {
        { "Documentation\xE2\x80\xA6", CMD_OPEN_HELP_DOCS, 'D', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Keyboard Shortcuts\xE2\x80\xA6", CMD_OPEN_HELP, 'H', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Keybindings\xE2\x80\xA6", CMD_OPEN_KEYBINDS, 'K', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "Default Apps & Setup\xE2\x80\xA6", CMD_DEFAULT_APPS_SETUP, 'S', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Changelog\xE2\x80\xA6", CMD_OPEN_CHANGELOG, 'C', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { "Check for Updates\xE2\x80\xA6", CMD_OPEN_UPDATER, 'U', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { "About NoteDesk", CMD_ABOUT, 'A', NMEN_E_ALWAYS, NMENU_ACT_NONE, NMEN_M_ALL, 0 },
    };

    if (!app || !items) return 0;
    const NoteTab *tab = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    i32 n = 0;
    if (kind == POP_MENU_FILE) note_menu_emit_specs(kind, items, &n, kFileMenu, countof(kFileMenu), app, tab);
    else if (kind == POP_MENU_EDIT) note_menu_emit_specs(kind, items, &n, kEditMenu, countof(kEditMenu), app, tab);
    else if (kind == POP_MENU_VIEW) n = note_menu_build_view(app, tab, items);
    else if (kind == POP_TOOLS) note_menu_emit_specs(kind, items, &n, kToolsMenu, countof(kToolsMenu), app, tab);
    else if (kind == POP_MENU_HELP) note_menu_emit_specs(kind, items, &n, kHelpMenu, countof(kHelpMenu), app, tab);

    i32 custom_n = note_data_menu_custom_count(app, kind);
    for (i32 ci = 0; ci < custom_n && n < NMENU_MAX_ITEMS; ++ci) {
        Str clbl = STR_EMPTY;
        Str cplug = STR_EMPTY;
        u32 ccid = CMD_NONE;
        b32 csep = 0;
        if (!note_data_menu_custom_get(app, kind, ci, &clbl, &ccid, &csep, &cplug)) continue;
        if (csep) {
            note_menu_push_sep(items, &n);
        } else if (clbl.len > 0 && (ccid != CMD_NONE || cplug.len > 0)) {
            NoteMenuItem *it = &items[n++];
            mem_zero(it, sizeof(*it));
            it->label = clbl;
            it->plugin_op = cplug;
            it->cmd_id = ccid;
            it->enabled = 1;
        }
    }
    while (n > 0 && items[n - 1].is_sep) n--;
    return n;
}

static Str note_menu_item_shortcut(const NoteApp *app, const NoteMenuItem *it, char *buf, isize cap) {
    if (it->cmd_id != CMD_NONE) return note_cmd_shortcut_label(app, it->cmd_id, buf, cap);
    return (it->fallback_shortcut && it->fallback_shortcut[0]) ? str_from_cstr(it->fallback_shortcut) : STR_EMPTY;
}

static i32 note_menu_first_enabled(const NoteMenuItem *items, i32 count) {
    for (i32 i = 0; i < count; ++i) if (!items[i].is_sep && items[i].enabled) return i;
    return IDX_NONE;
}
static i32 note_menu_last_enabled(const NoteMenuItem *items, i32 count) {
    for (i32 i = count - 1; i >= 0; --i) if (!items[i].is_sep && items[i].enabled) return i;
    return IDX_NONE;
}
static i32 note_menu_step_enabled(const NoteMenuItem *items, i32 count, i32 cur, i32 delta) {
    if (count <= 0) return IDX_NONE;
    if (cur < 0 || cur >= count) return (delta > 0) ? note_menu_first_enabled(items, count) : note_menu_last_enabled(items, count);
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
    app->menu_sel_idx = IDX_NONE;
    if (kb_active) {
        ArenaTemp sc = scratch_begin(0, 0);
        NoteMenuItem *items = arena_push(sc.arena, NoteMenuItem, NMENU_MAX_ITEMS);
        app->menu_sel_idx = note_menu_first_enabled(items, note_menu_build(app, kind, items));
        scratch_end(sc);
    }
}

static void note_menu_exec_item(NoteApp *app, const NoteMenuItem *it, f64 now_sec) {
    if (!app || !it || it->is_sep || !it->enabled) return;
    u32 cid = it->cmd_id;
    i32 act = it->custom_act;
    Str plug = it->plugin_op;
    note_app_close_popover(app, 0);
    if (act == NMENU_ACT_RECENT) note_app_toggle_popover(app, POP_RECENT);
    else if (act == NMENU_ACT_SETTINGS) note_app_toggle_popover(app, POP_SETTINGS);
    else if (act == NMENU_ACT_EXIT) note_app_request_quit(app);
    else if (plug.len > 0) (void)note_plugins_exec_menu_op(app, plug, now_sec);
    else if (cid != CMD_NONE) {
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

i32 note_menu_expanded_toolbar_min_w(const NoteApp *app, f32 z, i32 f12, i32 gear_w, i32 sep_w, const NoteTab *tab) {
    static const char *const kExpLabels[] = {
        "New", "Open", "Save", "Save As", "Recent",
        "Undo", "Redo", "Find",
        "Lines", "Wrap", "Space", "Tools", "Help",
    };
    i32 pad = ui_sc(z, NMENU_BTN_PAD_DP, NMENU_BTN_PAD_MIN);
    i32 total = gear_w + sep_w * 2;
    for (isize i = 0; i < countof(kExpLabels); ++i) {
        total += os_text_width(OS_FONT_BOLD, f12, note_tr_cat(app, str_from_cstr(kExpLabels[i]))) + pad;
    }
    if (tab && !tab->is_diff && !tab->doc.is_binary && syn_lang_has_wysiwyg(tab->lang)) {
        b32 is_tbl = syn_lang_is_table(tab->lang);
        total += os_text_width(OS_FONT_BOLD, f12, note_tr(app, is_tbl ? STR("Table") : STR("WYSIWYG"))) + pad;
        if (is_tbl && tab->md_wysiwyg) total += os_text_width(OS_FONT_BOLD, f12, note_tr(app, STR("Header"))) + pad;
    } else if (tab && !tab->is_diff && note_tab_supports_visual_preview(tab)) {
        total += os_text_width(OS_FONT_BOLD, f12, note_tab_vis_toggle_label(tab)) + pad;
    }
    return total;
}

static b32 note_menu_bar_toggle(NoteUi *ui, ChromeAnchors *ca, Rect *row, i32 min_rem_w,
                                i32 pad, i32 f12, Str lbl, b32 active, Str tip) {
    i32 w = os_text_width(OS_FONT_BOLD, f12, lbl) + pad;
    if (row->w < w + min_rem_w) return 0;
    Rect r = rect_cut_right(row, w);
    UiBtnResult res = ui_button(&ui->f, r, lbl, f12, 1, active, 0, 1);
    if (active && r.w > 2) draw_rect_fill(ui->f.c, rect_get_bottom(r, NMENU_STRIPE_H), ui->th->accent_bg);
    if (res.hovered && ui->app->popover == POP_NONE) note_chrome_set_tooltip(ui, ca, r, tip, 1);
    return res.clicked;
}

static const char *const kNoteMenuBarLabels[NMENU_BAR_COUNT] = { "File", "Edit", "View", "Tools", "Help" };
static const char *const kNoteMenuBarTips[NMENU_BAR_COUNT] = {
    "File menu (Alt+F)", "Edit menu (Alt+E)", "View menu (Alt+V)",
    "Tools & Utilities (Alt+T)", "Help, Keybindings, Changelog & Updates (Alt+H)",
};
static const u8 kNoteMenuBarMnems[NMENU_BAR_COUNT] = { 'F', 'E', 'V', 'T', 'H' };

void note_menu_draw_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect row, i32 f12) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 pad = ui_sc(z, NMENU_BTN_PAD_DP, NMENU_BTN_PAD_MIN);
    b32 mouse_moved = (!app->menu_bar_prev_valid || inp->mouse_x != app->menu_bar_prev_mx ||
                       inp->mouse_y != app->menu_bar_prev_my) ? 1 : 0;
    app->menu_bar_prev_mx = inp->mouse_x;
    app->menu_bar_prev_my = inp->mouse_y;
    app->menu_bar_prev_valid = 1;
    i32 menus_min_w = 0;
    for (i32 bi = 0; bi < NMENU_BAR_COUNT; ++bi) {
        menus_min_w += os_text_width(OS_FONT_BOLD, f12, note_tr_ctx(app, STR("menu"), str_from_cstr(kNoteMenuBarLabels[bi]))) + pad;
    }

    if (tab && !tab->is_diff && !tab->doc.is_binary && syn_lang_has_wysiwyg(tab->lang)) {
        b32 is_tbl = syn_lang_is_table(tab->lang);
        b32 is_html = (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML) ? 1 : 0;
        b32 wy_on = is_html ? (tab->view_id == VIEW_HTML_WYSIWYG) : tab->md_wysiwyg;
        const char *tip_c = is_tbl ? "Toggle Table Grid" : (is_html ? "Toggle HTML WYSIWYG" : "Toggle Markdown WYSIWYG");
        Str wtip = note_cmd_fmt_tip(app, note_tr_c(app, tip_c), CMD_TOGGLE_MD_WYSIWYG);
        if (note_menu_bar_toggle(ui, ca, &row, menus_min_w, pad, f12,
                                 note_tr(app, is_tbl ? STR("Table") : STR("WYSIWYG")), wy_on, wtip)) {
            note_app_toggle_md_wysiwyg(app);
            *ui->f.needs_redraw = 1;
        }
        if (is_tbl && tab->md_wysiwyg &&
            note_menu_bar_toggle(ui, ca, &row, menus_min_w, pad, f12,
                                 note_tr(app, STR("Header")), tab->table ? tab->table->has_header : 1,
                                 note_tr(app, STR("Toggle Sticky Header Row")))) {
            (void)note_table_exec_cmd(app, CMD_TABLE_TOGGLE_HEADER, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    } else if (tab && !tab->is_diff && note_tab_supports_visual_preview(tab)) {
        Str vtip = note_cmd_fmt_tip(app, note_path_is_3d_model(tab->path) ? "Toggle 3D Preview" : "Toggle Visual Preview", CMD_TOGGLE_VISUAL_PREVIEW);
        if (note_menu_bar_toggle(ui, ca, &row, menus_min_w, pad, f12, note_tab_vis_toggle_label(tab), tab->view_id == VIEW_VISUAL_PREVIEW, vtip)) {
            (void)note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }

    Rect *anchors[NMENU_BAR_COUNT] = {
        &ca->menu_file_btn, &ca->menu_edit_btn, &ca->menu_view_btn, &ca->tools_btn, &ca->menu_help_btn,
    };

    /* Pre-pass: compute all menu bar button rects & resolve hover-switch before drawing */
    Rect btn_rects[NMENU_BAR_COUNT];
    i32 btn_count = 0;
    for (i32 bi = 0; bi < NMENU_BAR_COUNT; ++bi) {
        Str lbl = note_tr_ctx(app, STR("menu"), str_from_cstr(kNoteMenuBarLabels[bi]));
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
        Str lbl = note_tr_ctx(app, STR("menu"), str_from_cstr(kNoteMenuBarLabels[bi]));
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
                                       kNoteMenuBarMnems[bi], th->text);
            canvas_pop_clip(c);
        }
        if (res.clicked) {
            if (active) note_app_close_popover(app, 1);
            else note_menu_open(app, kind, 0);
            ca->clicked_chrome_toggle = 1;
            *ui->f.needs_redraw = 1;
        } else if (res.hovered && !menu_open && app->popover == POP_NONE) {
            note_chrome_set_tooltip(ui, ca, br, note_tr_cstr(app, kNoteMenuBarTips[bi]), 1);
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

typedef struct {
    i32 f12, pad, row_h, text_pad, chk_col, chk_sz, key_gap;
} NoteMenuMetrics;

static NoteMenuMetrics note_menu_metrics(const NoteApp *app, f32 z) {
    NoteMenuMetrics m;
    m.f12 = ui_font_px(z, app->tw.font_ui_sm);
    m.pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    m.row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    m.text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    m.chk_col = ui_sc(z, NMENU_CHK_COL_DP, NMENU_CHK_COL_MIN);
    m.chk_sz = ui_sc(z, NMENU_CHK_SZ_DP, NMENU_CHK_SZ_MIN);
    m.key_gap = ui_sc(z, NMENU_KEY_GAP_DP, NMENU_KEY_GAP_MIN);
    return m;
}

static Rect note_menu_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                i32 win_w, i32 win_h, f32 z) {
    ArenaTemp sc = scratch_begin(0, 0);
    NoteMenuItem *items = arena_push(sc.arena, NoteMenuItem, NMENU_MAX_ITEMS);
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) {
        scratch_end(sc);
        return rect_make(0, 0, 0, 0);
    }

    i32 nav_bot = ca->tabs_h + ca->tool_h;
    NoteMenuMetrics m = note_menu_metrics(app, z);
    i32 widest = 0;
    i32 want_h = m.pad * 2;
    for (i32 i = 0; i < count; ++i) {
        if (items[i].is_sep) {
            want_h += NMENU_DIV_H;
            continue;
        }
        want_h += m.row_h;
        i32 lw = os_text_width(OS_FONT_REGULAR, m.f12, items[i].label);
        char sc_buf[NMENU_SC_CAP];
        Str sc_s = note_menu_item_shortcut(app, &items[i], sc_buf, (isize)sizeof(sc_buf));
        i32 kw = (sc_s.len > 0) ? os_text_width(OS_FONT_REGULAR, m.f12, sc_s) : 0;
        i32 rw = m.chk_col + lw + (kw > 0 ? (m.key_gap + kw) : 0) + m.text_pad;
        if (rw > widest) widest = rw;
    }
    scratch_end(sc);

    i32 avail_w = i32_max(1, win_w);
    i32 min_w = ui_sc(z, NMENU_W_DP, NMENU_MIN_W);
    i32 pw = i32_min(i32_max(min_w, widest + m.pad * 2), avail_w);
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

    ArenaTemp sc = scratch_begin(0, 0);
    NoteMenuItem *items = arena_push(sc.arena, NoteMenuItem, NMENU_MAX_ITEMS);
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) {
        scratch_end(sc);
        return;
    }

    NoteMenuMetrics m = note_menu_metrics(app, puf->scale);
    Rect inner = rect_pad(pop_rect, m.pad);
    Rect *row_rects = arena_push(sc.arena, Rect, NMENU_MAX_ITEMS);
    i32 vis_count = 0;
    {
        Rect rem = inner;
        for (i32 i = 0; i < count; ++i) {
            if (items[i].is_sep) {
                if (rem.h < NMENU_DIV_H) break;
                row_rects[i] = rect_cut_top(&rem, NMENU_DIV_H);
            } else {
                if (rem.h < m.row_h) break;
                row_rects[i] = rect_cut_top(&rem, m.row_h);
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

    OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, m.f12);
    i32 exec_idx = IDX_NONE;
    u32 rclick_cmd = CMD_NONE;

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

        Str lbl = it->label;
        UiBtnResult rres = ui_list_row(&row_f, rr, lbl, STR_EMPTY, m.f12, is_sel, pop_allow_click);
        if (rres.clicked) exec_idx = i;
        if (pop_allow_click && puf->allow_input && it->cmd_id != CMD_NONE &&
            inp->btn_pressed[OS_MBTN_RIGHT] && ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) {
            rclick_cmd = it->cmd_id;
        }

        b32 kb_hi = (i == hi_idx && app->menu_kb_active) ? 1 : 0;
        Color fg = kb_hi ? th->accent_fg : th->text;
        Color sc_col = kb_hi ? th->accent_fg : th->muted_text;
        if (!it->enabled) {
            fg.a = UI_BTN_DISABLED_A;
            sc_col.a = UI_BTN_DISABLED_A;
        }

        if (it->is_toggle && it->checked) {
            Rect ck_r = rect_make(rr.x + (m.chk_col - m.chk_sz) / 2,
                                  rr.y + (rr.h - m.chk_sz) / 2, m.chk_sz, m.chk_sz);
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, fg);
        }

        char sc_buf[NMENU_SC_CAP];
        Str sc = note_menu_item_shortcut(app, it, sc_buf, (isize)sizeof(sc_buf));
        i32 sc_w = (sc.len > 0) ? os_text_width(OS_FONT_REGULAR, m.f12, sc) : 0;

        i32 ty = rr.y + (rr.h - fm_reg.line_height) / 2;
        i32 lbl_x = rr.x + m.chk_col;
        i32 lbl_max_w = i32_max(1, rr.w - m.chk_col - m.text_pad - (sc_w > 0 ? (sc_w + m.key_gap) : 0));
        Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, m.f12, lbl, lbl_max_w);

        canvas_push_clip(c, rr);
        draw_text(c, OS_FONT_REGULAR, m.f12, lbl_x, ty, fit_lbl, fg);
        if (show_mnem && it->enabled && it->mnemonic != 0) {
            note_menu_draw_mnemonic_ul(c, OS_FONT_REGULAR, m.f12, lbl_x, ty,
                                       rr.y + rr.h - NMENU_UNDER_PAD_BOT, fit_lbl,
                                       it->mnemonic, fg);
        }
        if (sc.len > 0 && rr.w > m.chk_col + sc_w + m.text_pad * 2) {
            draw_text(c, OS_FONT_REGULAR, m.f12, rr.x + rr.w - m.text_pad - sc_w, ty, sc, sc_col);
        }
        canvas_pop_clip(c);
    }
    canvas_pop_clip(c);

    if (rclick_cmd != CMD_NONE) {
        scratch_end(sc);
        note_kbd_assign_open(app, rclick_cmd, inp->mouse_x, inp->mouse_y);
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
        return;
    }
    if (exec_idx >= 0 && exec_idx < count) {
        NoteMenuItem chosen = items[exec_idx];
        scratch_end(sc);
        note_menu_exec_item(app, &chosen, ui->now_sec);
        *ui->f.needs_redraw = 1;
        return;
    }
    scratch_end(sc);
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
        static const OS_Key kBarKeys[NMENU_BAR_COUNT] = { OS_KEY_F, OS_KEY_E, OS_KEY_V, OS_KEY_T, OS_KEY_H };
        for (i32 i = 0; i < NMENU_BAR_COUNT; ++i) {
            if (k != kBarKeys[i]) continue;
            NotePopoverKind target = kNoteMenuCycle[i];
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

    ArenaTemp sc = scratch_begin(0, 0);
    NoteMenuItem *items = arena_push(sc.arena, NoteMenuItem, NMENU_MAX_ITEMS);
    i32 count = note_menu_build(app, app->popover, items);
    if (count <= 0) {
        scratch_end(sc);
        return 0;
    }

    if (!ctrl && !alt && (k == OS_KEY_DOWN || k == OS_KEY_UP)) {
        app->menu_sel_idx = note_menu_step_enabled(items, count, app->menu_sel_idx,
                                                   (k == OS_KEY_DOWN) ? 1 : -1);
        app->menu_kb_active = 1;
        if (out_redraw) *out_redraw = 1;
        scratch_end(sc);
        return 1;
    }
    if (!ctrl && !alt && (k == OS_KEY_HOME || k == OS_KEY_END)) {
        app->menu_sel_idx = (k == OS_KEY_HOME) ? note_menu_first_enabled(items, count)
                                               : note_menu_last_enabled(items, count);
        app->menu_kb_active = 1;
        if (out_redraw) *out_redraw = 1;
        scratch_end(sc);
        return 1;
    }
    if (!ctrl && !alt && k == OS_KEY_RETURN) {
        if (app->menu_sel_idx >= 0 && app->menu_sel_idx < count) {
            NoteMenuItem chosen = items[app->menu_sel_idx];
            scratch_end(sc);
            note_menu_exec_item(app, &chosen, now_sec);
        } else {
            scratch_end(sc);
        }
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    if (!ctrl) {
        u8 ch = 0;
        if (k >= OS_KEY_A && k <= OS_KEY_Z) ch = (u8)('A' + (k - OS_KEY_A));
        else if (k >= OS_KEY_1 && k <= OS_KEY_9) ch = (u8)('1' + (k - OS_KEY_1));
        else if (k == OS_KEY_ZERO)          ch = '0';
        if (ch != 0) {
            for (i32 i = 0; i < count; ++i) {
                if (!items[i].is_sep && items[i].enabled && items[i].mnemonic == ch) {
                    NoteMenuItem chosen = items[i];
                    scratch_end(sc);
                    note_menu_exec_item(app, &chosen, now_sec);
                    if (out_redraw) *out_redraw = 1;
                    return 1;
                }
            }
        }
    }
    scratch_end(sc);
    return 0;
}

b32 note_menu_process_key(NoteApp *app, OS_Key k, u32 mods, f64 now_sec, b32 *out_redraw) {
    if (note_kbd_assign_is_open(app)) {
        OS_Input *kinp = arena_push(&app->frame, OS_Input, 1);
        if (!kinp) return 0;
        kinp->keys[0].key = k;
        kinp->keys[0].mods = mods;
        kinp->key_count = 1;
        return note_kbd_assign_handle_key(app, kinp, out_redraw);
    }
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
