#pragma once

/*
 * app/note_views_dock.h — Wave 4 Dock Panels, Word Mode Chrome, Hex Routing,
 * Gutter Bookmarks & Macro/Search Panel Input Wiring (Pure C11).
 *
 * Included by app/note_views.c right after app/note_preview.h.
 * Zero libc headers, zero OS headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_bookmarks.h"
#include "app/note_word_fmt.h"
#include "app/note_word_bar.h"
#include "app/note_word_ruler.h"
#include "app/note_data_langs.h"
#include "app/note_word_outline.h"
#include "app/note_word_codes.h"
#include "app/note_view_drv.h"
#include "app/note_split.h"
#include "app/note_hex_view.h"
#include "app/note_json_view.h"
#include "app/note_search_panel.h"
#include "app/note_macro.h"
#include "app/note_kbd_assign.h"
#include "app/note_bincache.h"
#include "app/note_nav_hist.h"
#include "app/note_viewstate.h"
#include "app/note_named_sess.h"
#define NOTE_MODES_IMPL
#include "app/note_modes.h"
#include "app/note_help_docs.h"
#include "app/note_html_wy.h"
#include "app/note_plan9.h"
#include "app/note_tasks.h"
#include "app/note_console.h"

enum {
    NVD_WBAR_MIN_H       = 22,
    NVD_OUTLINE_MIN_W    = 140,
    NVD_OUTLINE_MIN_EDW  = 520,
    NVD_OUTLINE_REM_W    = 240,
    NVD_CODES_MIN_H      = 72,
    NVD_CODES_MIN_EDH    = 240,
    NVD_SEARCH_MIN_H     = 100,
    NVD_SEARCH_MIN_EDH   = 280,
    NVD_CONSOLE_MIN_H    = 100,
    NVD_CONSOLE_MIN_EDH  = 260,
    NVD_DOCK_REM_MIN_H   = 100,
    NVD_RULER_MIN_H      = 16,
    NVD_MIN_EDITOR_H     = 40,
    NVD_BMK_RAD_MIN      = 3,
    NVD_BMK_X_MIN        = 5,
    NVD_SHEET_SHAD_MIN   = 4,
    NVD_SHEET_SHAD_A1    = 28,
    NVD_SHEET_SHAD_A2    = 12,
    NVD_MOD_MASK         = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
};

static const f32 NVD_WBAR_H_DP       = 28.0f;
static const f32 NVD_OUTLINE_W_DP    = 200.0f;
static const f32 NVD_OUTLINE_MIN_DP  = 140.0f;
static const f32 NVD_OUTLINE_MAX_DP  = 480.0f;
static const f32 NVD_CODES_H_DP      = 96.0f;
static const f32 NVD_CODES_MIN_H_DP  = 72.0f;
static const f32 NVD_CODES_MAX_H_DP  = 320.0f;
static const f32 NVD_SEARCH_H_DP      = 180.0f;
static const f32 NVD_SEARCH_MIN_H_DP  = 100.0f;
static const f32 NVD_SEARCH_MAX_H_DP  = 460.0f;
static const f32 NVD_CONSOLE_H_DP     = 200.0f;
static const f32 NVD_CONSOLE_MIN_H_DP = 100.0f;
static const f32 NVD_CONSOLE_MAX_H_DP = 480.0f;
static const f32 NVD_RULER_H_DP      = 20.0f;
static const f32 NVD_BMK_RAD_DP      = 3.5f;
static const f32 NVD_BMK_X_DP        = 6.0f;
static const f32 NVD_PAPER_LETTER_IN = 8.5f;
static const f32 NVD_PAPER_A4_IN     = 8.27f;

static i32 note_word_page_margin_px(const NoteApp *app, const NoteTab *tab,
                                    i32 avail_w, i32 gutter_w) {
    f32 target_in = (tab && tab->word_paper_a4) ? NVD_PAPER_A4_IN : NVD_PAPER_LETTER_IN;
    f32 ppi = editor_physical_ppi(app);
    i32 target_w = (i32)(target_in * ppi + NE_HALF_ROUND) + gutter_w;
    if (avail_w <= target_w) return 0;
    return (avail_w - target_w) / 2;
}

static void note_word_draw_sheet_frame(SwCanvas *c, const ThemePalette *th,
                                       Rect er, Rect page_r, i32 margin_x) {
    (void)er;
    if (!c || !th || page_r.w <= 2 || page_r.h <= 2) return;
    draw_rect_fill(c, rect_get_top(page_r, 1), th->bar_border);
    if (margin_x >= NVD_SHEET_SHAD_MIN) {
        i32 rx = page_r.x + page_r.w;
        draw_rect_fill(c, rect_make(page_r.x - 1, page_r.y, 1, page_r.h), th->bar_border);
        draw_rect_fill(c, rect_make(rx, page_r.y, 1, page_r.h), th->bar_border);
        draw_rect_fill(c, rect_make(rx + 1, page_r.y, 1, page_r.h), rgba(0, 0, 0, NVD_SHEET_SHAD_A1));
        draw_rect_fill(c, rect_make(rx + 2, page_r.y, 1, page_r.h), rgba(0, 0, 0, NVD_SHEET_SHAD_A2));
    }
}

static void note_gutter_draw_bookmark(SwCanvas *c, const ThemePalette *th,
                                      Rect gutter_r, i32 row_y, i32 row_h, f32 dpi) {
    if (!c || !th || gutter_r.w <= 0 || row_h <= 0) return;
    i32 r = ui_sc(dpi, NVD_BMK_RAD_DP, NVD_BMK_RAD_MIN);
    i32 cx = gutter_r.x + i32_max(r + 2, ui_sc(dpi, NVD_BMK_X_DP, NVD_BMK_X_MIN));
    i32 cy = row_y + row_h / 2;
    for (i32 dy = -r; dy <= r; ++dy) {
        i32 hw = r - i32_abs(dy);
        draw_rect_fill(c, rect_make(cx - hw, cy + dy, hw * 2 + 1, 1), th->accent_bg);
    }
}

static void note_views_layout_and_draw_docks(NoteUi *ui, Rect *io_ed_r) {
    if (!ui || !ui->app || !io_ed_r || io_ed_r->w <= 0 || io_ed_r->h <= 0) return;
    NoteApp *app = ui->app;
    NoteTab *tab = note_app_active_tab(app);
    f32 z = ui->f.scale;

    /* 1. Slim 28dp Word Format Bar at top when Word Mode is active */
    if (tab && tab->word_mode && !app->distraction_free && !tab->is_diff && !tab->hex_mode) {
        i32 bar_h = ui_sc(z, NVD_WBAR_H_DP, NVD_WBAR_MIN_H);
        if (io_ed_r->h > bar_h + NVD_MIN_EDITOR_H) {
            Rect bar_r = rect_cut_top(io_ed_r, bar_h);
            note_word_draw_format_bar(ui, bar_r);
        }
    }

    /* 2. Resizable Document Outline sidebar on left when viewport >= 520px */
    if (app->show_outline && io_ed_r->w >= NVD_OUTLINE_MIN_EDW) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        Rect side_r = {0};
        b32 committed = 0;
        if (v3 && note_sidebar_cut_with_resize(ui, io_ed_r, &v3->outline_resize,
                                               STR("outline_resize"),
                                               NVD_OUTLINE_W_DP, NVD_OUTLINE_MIN_DP, NVD_OUTLINE_MAX_DP,
                                               NVD_OUTLINE_MIN_W, NVD_OUTLINE_REM_W, &side_r, &committed)) {
            if (committed) note_app_mark_config_dirty(app, 0, ui->now_sec);
            NoteUi side_ui = *ui;
            if (v3->outline_resize.dragging || committed) side_ui.f.allow_input = 0;
            note_word_draw_outline(&side_ui, side_r);
        }
    }

    /* 3. Resizable bottom dock: Reveal Codes (96dp) OR Search Panel (180dp) */
    b32 show_search = (app->show_search_panel && io_ed_r->h >= NVD_SEARCH_MIN_EDH) ? 1 : 0;
    b32 show_codes = (app->show_reveal_codes && io_ed_r->h >= NVD_CODES_MIN_EDH) ? 1 : 0;
    b32 pick_search = (show_search && (app->focus == FOCUS_SEARCH_PANEL || !show_codes)) ? 1 : 0;
    if (pick_search || show_codes) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        Rect dock_r = {0};
        b32 dcommit = 0;
        if (v3 && note_bottom_dock_cut_with_resize(ui, io_ed_r,
                                                   pick_search ? &v3->search_dock_resize : &v3->codes_dock_resize,
                                                   pick_search ? STR("search_dock_resize") : STR("codes_dock_resize"),
                                                   pick_search ? NVD_SEARCH_H_DP : NVD_CODES_H_DP,
                                                   pick_search ? NVD_SEARCH_MIN_H_DP : NVD_CODES_MIN_H_DP,
                                                   pick_search ? NVD_SEARCH_MAX_H_DP : NVD_CODES_MAX_H_DP,
                                                   pick_search ? NVD_SEARCH_MIN_H : NVD_CODES_MIN_H,
                                                   NVD_DOCK_REM_MIN_H, &dock_r, &dcommit)) {
            NoteUi dock_ui = *ui;
            if ((pick_search ? v3->search_dock_resize.dragging : v3->codes_dock_resize.dragging) || dcommit) dock_ui.f.allow_input = 0;
            if (pick_search) note_search_panel_draw(&dock_ui, dock_r);
            else note_word_draw_reveal_codes(&dock_ui, dock_r);
        }
    }

    /* 4. 20dp Horizontal Ruler directly above editor in Word Mode */
    tab = note_app_active_tab(app);
    if (tab && tab->word_mode && !tab->is_diff && !tab->hex_mode) {
        i32 ruler_h = ui_sc(z, NVD_RULER_H_DP, NVD_RULER_MIN_H);
        if (io_ed_r->h > ruler_h + NVD_MIN_EDITOR_H) {
            Rect ruler_r = rect_cut_top(io_ed_r, ruler_h);
            i32 sb_w = ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W);
            i32 avail_w = i32_max(1, io_ed_r->w - sb_w);
            i32 gutter_w = editor_gutter_width(app, tab);
            i32 margin_x = editor_margin_px(app, tab, avail_w, editor_font_px(app), gutter_w);
            i32 page_x = io_ed_r->x + margin_x + gutter_w;
            i32 page_w = i32_max(1, avail_w - margin_x * 2 - gutter_w);
            note_word_draw_ruler(ui, ruler_r, page_x, page_w);
        }
    }
}

static void note_views_draw_single_pane(NoteUi *ui, Rect pane_r) {
    NoteTab *tab = note_app_active_tab(ui->app);
    if (tab && tab->hex_mode && !tab->is_diff) {
        note_hex_draw_viewport(ui, pane_r);
    } else if (tab && tab->view_id == VIEW_JSON_TREE && !tab->is_diff &&
               !tab->doc.is_binary && tab->lang == SYN_LANG_JSON) {
        note_json_tree_draw_viewport(ui, tab, pane_r);
    } else if (tab && tab->view_id == VIEW_HTML_WYSIWYG && !tab->is_diff &&
               !tab->doc.is_binary && (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML)) {
        note_html_wy_draw_viewport(ui, tab, pane_r);
    } else if (tab && tab->view_id == VIEW_SQLITE && !tab->is_diff) {
        note_sqlite_draw_viewport(ui, tab, pane_r);
    } else {
        draw_editor_viewport(ui, tab, pane_r);
    }
}

static void note_views_render_editor_area(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    (void)tab;
    Rect ed_r = ca->editor_rect;
    note_views_layout_and_draw_docks(ui, &ed_r);
    ca->editor_rect = ed_r;
    NoteUi pane_ui = *ui;
    if (note_addr_bar_dropdown_hit(ui->app, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
        pane_ui.f.allow_input = 0;
    }
    (void)note_split_render_panes(&pane_ui, ed_r, note_views_draw_single_pane);
    note_addr_bar_draw_overlay(ui);
}

static b32 note_views_tab_is_sheet(const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;
    return (tab->view_id == VIEW_TABLE || (syn_lang_is_table(tab->lang) && tab->md_wysiwyg)) ? 1 : 0;
}

static b32 note_views_w4_f2_table_guard(const NoteTab *tab, NoteCmdId cid, OS_Key k, u32 mods) {
    if (!tab) return 0;
    if (cid == CMD_NEXT_BOOKMARK && k == OS_KEY_F2 && (mods & (u32)NVD_MOD_MASK) == 0u) {
        if (tab->view_id == VIEW_SQLITE && !tab->is_diff) return 1;
        if (note_views_tab_is_sheet(tab)) return 1;
        return (tab->md_wysiwyg && !tab->doc.is_binary && tab->lang == SYN_LANG_MARKDOWN && md_tbl_is_active(tab)) ? 1 : 0;
    }
    if (!note_views_tab_is_sheet(tab)) return 0;
    if (tab->table && tab->table->editing) {
        if (cid == CMD_UNDO || cid == CMD_REDO || cid == CMD_WORD_BOLD || cid == CMD_WORD_ITALIC ||
            cid == CMD_WORD_UNDERLINE || cid == CMD_ADD_NEXT_OCCURRENCE || cid == CMD_RELOAD_FILE ||
            cid == CMD_DUPLICATE_LINE || cid == CMD_TOGGLE_BOOKMARK) {
            return 1;
        }
    }
    if (cid == CMD_WORD_BOLD || cid == CMD_WORD_ITALIC || cid == CMD_WORD_UNDERLINE ||
        cid == CMD_ADD_NEXT_OCCURRENCE || cid == CMD_RELOAD_FILE || cid == CMD_DUPLICATE_LINE) {
        return 1;
    }
    return 0;
}

static b32 note_views_w4_escape_dock(NoteApp *app, OS_Key k, b32 *out_redraw) {
    if (note_nav_escape_address(app, k, out_redraw)) return 1;
    if (k == OS_KEY_ESCAPE && app->show_search_panel && app->focus == FOCUS_SEARCH_PANEL) {
        app->show_search_panel = 0;
        app->focus = FOCUS_EDITOR;
        if (out_redraw) *out_redraw = 1;
        return 1;
    }
    if (k == OS_KEY_ESCAPE && note_console_is_open(app)) {
        if (app->focus == FOCUS_CONSOLE) {
            NoteConsoleState *con = ncon_get(app);
            if (con) doc_clear_sel(&con->doc);
            app->focus = FOCUS_EDITOR;
            app->fast_paint.valid = 0;
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        NoteTab *tab = note_app_active_tab(app);
        b32 ed_busy = (app->find_open || app->goto_open || note_help_float_is_open(app) ||
                       (tab && (tab->doc.has_sel || note_mc_count(tab) > 1))) ? 1 : 0;
        if (app->focus == FOCUS_EDITOR && !ed_busy) {
            note_console_set_open(app, 0, 0);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}

static b32 note_views_w4_handle_input(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (note_nav_handle_input(app, note_app_active_tab(app), inp, out_redraw)) {
        return 1;
    }
    if (app->focus == FOCUS_SEARCH_PANEL && app->show_search_panel) {
        note_search_panel_handle_input(app, inp, out_redraw);
        return 1;
    }
    if (app->focus == FOCUS_CONSOLE && note_console_is_open(app)) {
        return note_console_handle_input(app, inp, app->last_time_sec, out_redraw);
    }
    NoteTab *tab = note_app_active_tab(app);
    if (app->focus == FOCUS_EDITOR && tab && tab->view_id == VIEW_SQLITE && !tab->is_diff) {
        return note_sqlite_handle_input(app, tab, inp, out_redraw);
    }
    return 0;
}

static b32 note_try_cycle_find_replace_focus(NoteApp *app, const OS_Input *inp) {
    if (inp->ime_active) return 0;
    if ((app->focus != FOCUS_FIND && app->focus != FOCUS_REPLACE) ||
        !app->find_open || !app->replace_open) {
        return 0;
    }
    for (isize i = 0; i < inp->key_count; ++i) {
        u32 m = inp->keys[i].mods;
        if (inp->keys[i].key == OS_KEY_TAB && !(m & OS_MOD_CTRL) && !(m & OS_MOD_ALT)) {
            if (app->focus == FOCUS_FIND) {
                app->focus = FOCUS_REPLACE;
                textbox_select_all(&app->replace_box);
            } else {
                app->focus = FOCUS_FIND;
                textbox_select_all(&app->find_box);
            }
            return 1;
        }
    }
    return 0;
}
