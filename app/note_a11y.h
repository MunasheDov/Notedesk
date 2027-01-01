#pragma once

/*
 * app/note_a11y.h — Zero-Overhead Screen Reader Accessibility Bridge (Pure C11).
 *
 * When no assistive technology is listening (`os_a11y_is_active() == 0`),
 * `note_a11y_frame_publish` exits on a single branch (~2 ns, 0 bytes allocated).
 * When active, lazily allocates `BaseAxTree` on `app->a11y`, populates the semantic
 * UI tree + active document caret/selection snapshot, announces status bar changes,
 * and publishes diffs to the OS accessibility backend (AT-SPI2 on Linux, UIA on Win64).
 */

#include "base/base_a11y.h"
#include "app/note_ui.h"

enum {
    NOTE_AX_ID_MENUBAR      = 10u,
    NOTE_AX_ID_MENU_FILE    = 11u,
    NOTE_AX_ID_MENU_EDIT    = 12u,
    NOTE_AX_ID_MENU_VIEW    = 13u,
    NOTE_AX_ID_MENU_TOOLS   = 14u,
    NOTE_AX_ID_MENU_HELP    = 15u,
    NOTE_AX_ID_TABLIST      = 20u,
    NOTE_AX_ID_TAB_BASE     = 100u,
    NOTE_AX_ID_FIND_BOX     = 200u,
    NOTE_AX_ID_REPLACE_BOX  = 201u,
    NOTE_AX_ID_GOTO_BOX     = 202u,
    NOTE_AX_ID_DIALOG       = 300u,
    NOTE_AX_ID_DIALOG_BOX   = 301u,
    NOTE_AX_ID_STATUSBAR    = 400u,
    NOTE_AX_DOC_EXCERPT_MAX = 512,
};

typedef struct {
    BaseAxTree tree;
    char       last_status[NOTE_STATUS_CAP];
} NoteA11yState;

static inline Str note_a11y_popover_title(NotePopoverKind pop) {
    switch (pop) {
        case POP_SETTINGS:      return STR("Settings");
        case POP_TOOLS:         return STR("Tools");
        case POP_RECENT:        return STR("Recent Files");
        case POP_LANG:          return STR("Syntax Language");
        case POP_EOL:           return STR("Line Endings");
        case POP_UPDATER:       return STR("Updates");
        case POP_CONFIRM_CLOSE: return STR("Confirm Close");
        case POP_CONTEXT:       return STR("Context Menu");
        case POP_INDENT:        return STR("Indentation");
        case POP_HELP:          return STR("Shortcuts");
        case POP_PALETTE:       return STR("Command Palette");
        case POP_KEYBINDS:      return STR("Keyboard Shortcuts");
        case POP_MENU_FILE:     return STR("File Menu");
        case POP_MENU_EDIT:     return STR("Edit Menu");
        case POP_MENU_VIEW:     return STR("View Menu");
        case POP_MENU_HELP:     return STR("Help Menu");
        case POP_CHANGELOG:     return STR("Changelog");
        case POP_COMPARE:       return STR("Compare Tabs");
        case POP_LINK:          return STR("Insert Link");
        case POP_COMMENT:       return STR("Comment");
        case POP_HISTORY:       return STR("Version History");
        case POP_PLUGINS:       return STR("Plugins");
        case POP_THEME_STUDIO:  return STR("Theme Studio");
        case POP_MODE:          return STR("Document Mode");
        case POP_ABOUT:         return STR("About NoteDesk");
        case POP_EXPORT:        return STR("Export");
        case POP_FIRST_RUN:     return STR("First-Run Setup");
        case POP_SESSIONS:      return STR("Sessions");
        case POP_MARGIN:        return STR("Margins");
        case POP_NAV_HIST:      return STR("Navigation History");
        default:                return STR("Dialog");
    }
}

static inline b32 note_a11y_tab_readonly(const NoteTab *tab) {
    if (!tab) return 1;
    if (tab->is_diff || tab->doc.is_binary || tab->hex_mode) return 1;
    if (tab->view_id == VIEW_BIN_INFO || tab->view_id == VIEW_DIFF ||
        tab->view_id == VIEW_SQLITE || tab->view_id == VIEW_VISUAL_PREVIEW) {
        return 1;
    }
    return 0;
}

static inline void note_a11y_push_menus(BaseAxTree *tree, const NoteApp *app) {
    if (app->distraction_free) return;
    const ChromeAnchors *ca = &app->anchors;
    i32 mbar = base_ax_push(tree, 0, NOTE_AX_ID_MENUBAR, AX_ROLE_MENUBAR,
                            0u, ca->toolbar_rect, STR("Menu Bar"), STR_EMPTY, STR_EMPTY);
    if (mbar < 0) return;

    static const struct {
        u32             id;
        NotePopoverKind pop;
        const char     *label;
    } kMenus[] = {
        { NOTE_AX_ID_MENU_FILE,  POP_MENU_FILE, "File"  },
        { NOTE_AX_ID_MENU_EDIT,  POP_MENU_EDIT, "Edit"  },
        { NOTE_AX_ID_MENU_VIEW,  POP_MENU_VIEW, "View"  },
        { NOTE_AX_ID_MENU_TOOLS, POP_TOOLS,     "Tools" },
        { NOTE_AX_ID_MENU_HELP,  POP_MENU_HELP, "Help"  },
    };
    const Rect rects[] = {
        ca->menu_file_btn,
        ca->menu_edit_btn,
        ca->menu_view_btn,
        ca->tools_btn,
        ca->menu_help_btn,
    };
    for (isize i = 0; i < countof(kMenus); ++i) {
        u32 st = (app->popover == kMenus[i].pop) ? AX_ST_EXPANDED : 0u;
        (void)base_ax_push(tree, mbar, kMenus[i].id, AX_ROLE_MENU, st,
                           rects[i], str_from_cstr(kMenus[i].label), STR_EMPTY, STR_EMPTY);
    }
}

static inline void note_a11y_push_tabs(BaseAxTree *tree, const NoteApp *app) {
    if (app->distraction_free || !app->tabs || app->tab_count <= 0) return;
    const ChromeAnchors *ca = &app->anchors;
    i32 tlist = base_ax_push(tree, 0, NOTE_AX_ID_TABLIST, AX_ROLE_TABLIST,
                             0u, ca->tabs_rect, STR("Tabs"), STR_EMPTY, STR_EMPTY);
    if (tlist < 0) return;

    i32 limit = i32_min(app->tab_count, NOTE_MAX_TABS);
    for (i32 i = 0; i < limit; ++i) {
        const NoteTab *t = &app->tabs[i];
        u32 st = (i == app->active_tab) ? AX_ST_SELECTED : 0u;
        Str nm = t->display_title[0] ? str_from_cstr(t->display_title) : STR("Untitled");
        Str hp = t->path[0] ? str_from_cstr(t->path) : STR_EMPTY;
        (void)base_ax_push(tree, tlist, NOTE_AX_ID_TAB_BASE + (u32)i, AX_ROLE_TAB,
                           st, ca->tab_rects[i], nm, STR_EMPTY, hp);
    }
}

static inline void note_a11y_push_field(BaseAxTree *tree, i32 parent, u32 id,
                                        b32 focused, Rect r, Str label, const TextBox *tb) {
    u32 st = focused ? AX_ST_FOCUSED : 0u;
    (void)base_ax_push(tree, parent, id, AX_ROLE_TEXTFIELD, st, r, label, textbox_str(tb), STR_EMPTY);
}

static inline void note_a11y_push_find_goto(BaseAxTree *tree, const NoteApp *app, i32 win_w) {
    const ChromeAnchors *ca = &app->anchors;
    i32 bar_y = ca->tabs_h + ca->tool_h;
    b32 no_pop = (app->popover == POP_NONE) ? 1 : 0;
    if (app->find_open) {
        i32 row_h = app->replace_open ? (ca->find_h / 2) : ca->find_h;
        note_a11y_push_field(tree, 0, NOTE_AX_ID_FIND_BOX,
                             no_pop && app->focus == FOCUS_FIND,
                             rect_make(0, bar_y, win_w, row_h), STR("Find"), &app->find_box);
        if (app->replace_open) {
            note_a11y_push_field(tree, 0, NOTE_AX_ID_REPLACE_BOX,
                                 no_pop && app->focus == FOCUS_REPLACE,
                                 rect_make(0, bar_y + row_h, win_w, ca->find_h - row_h),
                                 STR("Replace"), &app->replace_box);
        }
    } else if (app->goto_open) {
        note_a11y_push_field(tree, 0, NOTE_AX_ID_GOTO_BOX,
                             no_pop && app->focus == FOCUS_GOTO,
                             rect_make(0, bar_y, win_w, ca->find_h),
                             STR("Go to line"), &app->goto_box);
    }
}

static inline void note_a11y_push_doc(BaseAxTree *tree, NoteApp *app, const NoteTab *tab,
                                      i64 *out_line, i64 *out_col, i64 *out_total) {
    *out_line = 0;
    *out_col = 0;
    *out_total = 0;
    if (!tab) return;

    i64 total_lines = doc_total_lines(&tab->doc);
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 cur_col = doc_col_from_offset(&tab->doc, tab->doc.cursor);
    i64 line_1 = cur_ln + 1;
    i64 col_1 = cur_col + 1;
    *out_line = line_1;
    *out_col = col_1;
    *out_total = total_lines;

    u8 *lbuf = arena_push_raw(&app->frame, u8, NOTE_AX_DOC_EXCERPT_MAX);
    i64 lread = lbuf ? doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_AX_DOC_EXCERPT_MAX, 0, 0) : 0;
    Str cur_line = (lbuf && lread > 0) ? str_make(lbuf, (isize)lread) : STR_EMPTY;

    Str sel_text = STR_EMPTY;
    b32 has_sel = 0;
    if (tab->doc.has_sel) {
        i64 slo = 0;
        i64 shi = 0;
        if (doc_sel_range(&tab->doc, &slo, &shi) && shi > slo) {
            has_sel = 1;
            i64 want = i64_min(shi - slo, (i64)NOTE_AX_DOC_EXCERPT_MAX);
            u8 *sbuf = arena_push_raw(&app->frame, u8, NOTE_AX_DOC_EXCERPT_MAX);
            i64 sread = sbuf ? doc_read_bytes(&tab->doc, slo, sbuf, want) : 0;
            if (sbuf && sread > 0) sel_text = str_make(sbuf, (isize)sread);
        }
    }

    b32 ro = note_a11y_tab_readonly(tab);
    u32 dstate = 0u;
    if (app->focus == FOCUS_EDITOR && app->popover == POP_NONE) dstate |= AX_ST_FOCUSED;
    if (ro) dstate |= AX_ST_READONLY;

    Str dtitle = tab->display_title[0] ? str_from_cstr(tab->display_title) : STR("Untitled");
    (void)base_ax_push(tree, 0, BASE_AX_DOC_ID, AX_ROLE_DOCUMENT, dstate,
                       app->anchors.editor_rect, dtitle, STR_EMPTY, STR_EMPTY);

    BaseAxDocInfo info = {
        .title       = dtitle,
        .cur_line    = cur_line,
        .line_num    = line_1,
        .col_num     = col_1,
        .total_lines = total_lines,
        .sel_text    = sel_text,
        .has_sel     = has_sel,
        .is_readonly = ro,
    };
    base_ax_set_doc(tree, &info);
}

static inline const TextBox *note_a11y_popover_textbox(const NoteApp *app, Str *out_label) {
    if (app->focus == FOCUS_PALETTE && app->popover == POP_PALETTE) {
        *out_label = STR("Command Palette");
        return &app->palette_box;
    }
    if (app->focus == FOCUS_KEYBIND_SEARCH && app->popover == POP_KEYBINDS) {
        *out_label = STR("Search shortcuts");
        return &app->keybind_search_box;
    }
    if (app->focus == FOCUS_FONT_SEARCH && app->popover == POP_SETTINGS) {
        *out_label = STR("Search fonts");
        return &app->font_search_box;
    }
    if (app->focus == FOCUS_UPDATER_URL && app->popover == POP_UPDATER) {
        *out_label = STR("Update URL");
        return &app->updater_url_box;
    }
    if (app->focus == FOCUS_UPDATER_FALLBACK && app->popover == POP_UPDATER) {
        *out_label = STR("Fallback Update URL");
        return &app->updater_fallback_box;
    }
    if (app->focus == FOCUS_LINK_LABEL && app->popover == POP_LINK) {
        *out_label = STR("Link Label");
        return &app->link_label_box;
    }
    if (app->focus == FOCUS_LINK_URL && app->popover == POP_LINK) {
        *out_label = STR("Link URL");
        return &app->link_url_box;
    }
    if (app->focus == FOCUS_COMMENT && app->popover == POP_COMMENT) {
        *out_label = STR("Comment");
        return &app->comment_box;
    }
    return 0;
}

static inline void note_a11y_push_popover(BaseAxTree *tree, const NoteApp *app,
                                          i32 win_w, i32 win_h) {
    if (app->popover == POP_NONE) return;
    Rect pr = (app->pop_fast_paint.pop_rect.w > 0 && app->pop_fast_paint.pop_rect.h > 0)
                  ? app->pop_fast_paint.pop_rect
                  : rect_make(0, 0, win_w, win_h);
    Str tb_lbl = STR_EMPTY;
    const TextBox *tb = note_a11y_popover_textbox(app, &tb_lbl);
    u32 dst = AX_ST_MODAL | (tb ? 0u : AX_ST_FOCUSED);
    i32 dlg = base_ax_push(tree, 0, NOTE_AX_ID_DIALOG, AX_ROLE_DIALOG, dst,
                           pr, note_a11y_popover_title(app->popover), STR_EMPTY, STR_EMPTY);
    if (dlg >= 0 && tb) {
        (void)base_ax_push(tree, dlg, NOTE_AX_ID_DIALOG_BOX, AX_ROLE_TEXTFIELD, AX_ST_FOCUSED,
                           pr, tb_lbl, textbox_str(tb), STR_EMPTY);
    }
}

static inline void note_a11y_push_status(BaseAxTree *tree, NoteA11yState *st, NoteApp *app,
                                         i64 line_1, i64 col_1, i64 total_lines) {
    Str val = STR("Ready");
    if (app->status_msg[0]) {
        val = str_from_cstr(app->status_msg);
    } else if (total_lines > 0) {
        val = str_fmt(&app->frame, "Ln %lld, Col %lld (%lld lines)",
                      line_1, col_1, total_lines);
    }
    (void)base_ax_push(tree, 0, NOTE_AX_ID_STATUSBAR, AX_ROLE_STATUSBAR, 0u,
                       app->anchors.status_rect, STR("Status Bar"), val, STR_EMPTY);

    if (app->status_msg[0]) {
        if (!cstr_eq(app->status_msg, st->last_status)) {
            cstr_copy_cstr(st->last_status, (isize)sizeof(st->last_status), app->status_msg);
            os_a11y_announce(str_from_cstr(app->status_msg), 1);
        }
    } else {
        st->last_status[0] = 0;
    }
}

static inline void note_a11y_frame_publish(NoteApp *app, i32 win_w, i32 win_h) {
    if (!os_a11y_is_active()) return;
    if (!app) return;

    NoteA11yState *st = (NoteA11yState *)app->a11y;
    if (!st) {
        st = (NoteA11yState *)os_mem_calloc(1u, sizeof(NoteA11yState));
        if (!st) return;
        app->a11y = st;
    }

    const NoteTab *tab = note_app_active_tab(app);
    Str win_title = (tab && tab->display_title[0])
                        ? str_fmt(&app->frame, "%s - NoteDesk", tab->display_title)
                        : STR("NoteDesk");
    if (!base_ax_begin(&st->tree, win_title, rect_make(0, 0, win_w, win_h))) return;

    i64 line_1 = 0;
    i64 col_1 = 0;
    i64 total_lines = 0;
    note_a11y_push_menus(&st->tree, app);
    note_a11y_push_tabs(&st->tree, app);
    note_a11y_push_find_goto(&st->tree, app, win_w);
    note_a11y_push_doc(&st->tree, app, tab, &line_1, &col_1, &total_lines);
    note_a11y_push_popover(&st->tree, app, win_w, win_h);
    note_a11y_push_status(&st->tree, st, app, line_1, col_1, total_lines);

    (void)base_ax_publish(&st->tree);
    os_a11y_publish(&st->tree);
}

static inline void note_a11y_shutdown(NoteApp *app) {
    if (!app || !app->a11y) return;
    os_a11y_publish(0);
    NoteA11yState *st = (NoteA11yState *)app->a11y;
    base_ax_destroy(&st->tree);
    os_mem_free(st);
    app->a11y = 0;
}
