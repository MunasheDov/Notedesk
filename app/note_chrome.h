#pragma once

/*
 * app/note_chrome.h — Draggable Tab Strip, Custom Window Chrome, Toolbar, Find/GoTo & Status Bar.
 * Included by app/note_views.c (Pure C11, zero libc, zero OS headers).
 */

#define NOTE_VIEW_DRV_IMPL
#include "app/note_view_drv.h"
#include "app/note_tab_drag.h"
#include "app/note_tab_drag_ui.h"
#define NOTE_MARGIN_VIEW_IMPL
#include "app/note_margin_ui.h"

extern void doc_begin_frame_budget(i32 max_pieces);
static i32  note_chrome_menus_min_w(f32 z, i32 f12);
static i32  note_chrome_menus_min_w_tr(const NoteApp *app, f32 z, i32 f12);
static Rect note_chrome_menu_mid_rect(const NoteTab *tab, const ChromeAnchors *ca, Rect row, f32 z, i32 f12);
static void note_chrome_draw_nav_addr(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect mid, i32 f12);
static void note_chrome_draw_mode_pill(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect *row, i32 min_rem_w, i32 f12);

enum {
    NC_WIN_BTN_COUNT = 3, NC_WIN_CLOSE_HEX = 0xE81123u, NC_WIN_CLOSE_FG_HEX = 0xFFFFFFu,
    NC_WIN_UNFOCUSED_A = 145, NC_WIN_RESTORE_OFF = 2, NC_MIN_WIN_ICON = 8,
    NC_GAP_XS = 2, NC_GAP_S = 4, NC_GAP_M = 6, NC_GAP_L = 8,
    NC_MIN_TAB_W = 72, NC_MIN_TAB_CAP = 170, NC_MIN_TAB_XW = 16, NC_MIN_TAB_TOP_PAD = 2,
    NC_MIN_NEW_TAB_W = 24, NC_MIN_NEW_TAB_H = 18, NC_MIN_BTN_H = 18, NC_MIN_BTN_PAD = 10,
    NC_DRAG_THRESH = 6, NC_DRAG_SHADOW_A = 90, NC_DRAG_GHOST_A = 225, NC_DRAG_DIM_A = 100,
    NC_TAB_IND_W = 3, NC_TAB_IND_CAP_W = 7, NC_TAB_IND_CAP_H = 3, NC_TAB_STRIPE_H = 2,
    NC_FIND_BOX_MIN_W = 120, NC_GOTO_BOX_MIN_W = 100, NC_STAT_PILL_PAD = 10,
    NC_STAT_MIN_LEFT_W = 80, NC_FIND_ROW_GAP = 4, NC_TAB_PAD_MULT = 3,
    NC_BOX_W_DIV = 3, NC_DIRTY_DOT_MIN_D = 6, NC_BADGE_BG_A = 36, NC_FIND_HASH_REGEX = 4,
    NC_FRAME_LAZY_PCS = 4,
};

static const f32 NC_WIN_ICON_DP = 10.0f, NC_WIN_STROKE_BIAS = 0.25f, NC_WIN_CLOSE_THICK = 1.25f;
static const f32 NC_WIN_DRAG_MIN_DP = 36.0f, NC_TAB_CAP_DP = 210.0f, NC_TAB_MIN_W_DP = 88.0f;
static const f32 NC_TAB_XW_DP = 22.0f, NC_NEW_TAB_W_DP = 28.0f, NC_BTN_PAD_DP = 18.0f;
static const f32 NC_GROUP_SEP_DP = 7.0f, NC_FIND_BOX_DP = 230.0f, NC_GOTO_BOX_DP = 140.0f;
static const f32 NC_DIRTY_DOT_R_DP = 3.5f, NC_DIRTY_DOT_R_MIN = 3.0f, NC_HALF_F32 = 0.5f;

static inline void chrome_set_tooltip(NoteUi *ui, ChromeAnchors *ca, Rect r, Str tip, b32 below) { note_chrome_set_tooltip(ui, ca, r, tip, below); }

static inline void chrome_toggle_pop(NoteUi *ui, ChromeAnchors *ca, NotePopoverKind kind) {
    note_app_toggle_popover(ui->app, kind);
    ca->clicked_chrome_toggle = 1;
    *ui->f.needs_redraw = 1;
}
static void chrome_kbd_rclick(NoteUi *ui, Rect r, NoteCmdId cid) {
    if (cid == CMD_NONE || !ui->f.allow_input || !ui->f.inp->btn_pressed[OS_MBTN_RIGHT]) return;
    if (!ui_region_contains(r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) return;
    note_kbd_assign_open(ui->app, cid, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
    *ui->f.needs_redraw = 1;
}

static void draw_window_controls(NoteUi *ui, ChromeAnchors *ca, i32 x0, i32 bar_h, i32 btn_w, b32 is_restorable, b32 allow_input) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 icon_sz = ui_sc(z, NC_WIN_ICON_DP, NC_MIN_WIN_ICON);
    i32 stroke = i32_max(1, (i32)(z + NC_WIN_STROKE_BIAS));
    i32 draw_h = i32_max(1, bar_h - 1);
    b32 in_win = allow_input && inp->mouse_in_window;

    Color base_fg = th->text;
    if (!inp->focused) base_fg.a = NC_WIN_UNFOCUSED_A;

    static const char *const kWinBtnNames[NC_WIN_BTN_COUNT] = { "min", "max", "close" };
    Rect ctrl = rect_make(x0, 0, i32_max(btn_w * NC_WIN_BTN_COUNT, c->w - x0), bar_h);
    for (i32 bi = 0; bi < NC_WIN_BTN_COUNT; ++bi) {
        Rect hit_r = rect_cut_left(&ctrl, bi == NC_WIN_BTN_COUNT - 1 ? ctrl.w : btn_w);
        Rect vis_r = rect_get_top(hit_r, draw_h);
        b32 hot = note_win_btn_begin(c, inp, in_win, str_from_cstr(kWinBtnNames[bi]), hit_r);
        b32 is_close = (bi == NC_WIN_BTN_COUNT - 1);

        if (hot) {
            draw_rect_fill(c, vis_r, is_close ? rgb_hex(NC_WIN_CLOSE_HEX) : th->hover_bg);
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (bi == 0) os_window_minimize();
                else if (bi == 1) os_window_toggle_maximize();
                else {
                    note_app_request_quit(ui->app);
                    if (ui->app->popover != POP_NONE) ca->clicked_chrome_toggle = 1;
                }
                *ui->f.needs_redraw = 1;
            }
        }

        Color fg = (hot && is_close) ? rgb_hex(NC_WIN_CLOSE_FG_HEX) : base_fg;
        i32 cx = vis_r.x + vis_r.w / 2;
        i32 cy = vis_r.y + vis_r.h / 2;
        i32 half = icon_sz / 2;
        if (bi == 0) {
            draw_rect_fill(c, rect_make(cx - half, cy, icon_sz, stroke), fg);
        } else if (bi == 1) {
            if (is_restorable) {
                i32 off = ui_sc(z, (f32)NC_WIN_RESTORE_OFF, NC_WIN_RESTORE_OFF);
                i32 sq = i32_max(NC_MIN_WIN_ICON - NC_WIN_RESTORE_OFF, icon_sz - off);
                i32 fx = cx - half;
                i32 fy = cy - half + off;
                draw_rect_outline(c, rect_make(fx, fy, sq, sq), fg, stroke);
                draw_rect_fill(c, rect_make(fx + off, fy - off, sq, stroke), fg);
                draw_rect_fill(c, rect_make(fx + off + sq - stroke, fy - off, stroke, sq), fg);
                draw_rect_fill(c, rect_make(fx + off, fy - off, stroke, off), fg);
                draw_rect_fill(c, rect_make(fx + sq, fy + sq - off - stroke, off, stroke), fg);
            } else {
                draw_rect_outline(c, rect_make(cx - half, cy - half, icon_sz, icon_sz), fg, stroke);
            }
        } else {
            f32 x0_f = (f32)(cx - half) + NC_HALF_F32, y0_f = (f32)(cy - half) + NC_HALF_F32;
            f32 x1_f = (f32)(cx - half + icon_sz - 1) + NC_HALF_F32, y1_f = (f32)(cy - half + icon_sz - 1) + NC_HALF_F32;
            f32 lth = f32_max(NC_WIN_CLOSE_THICK, (f32)stroke);
            draw_line_aa(c, x0_f, y0_f, x1_f, y1_f, lth, fg);
            draw_line_aa(c, x1_f, y0_f, x0_f, y1_f, lth, fg);
        }
        note_win_btn_end(c);
    }
}

static Color chrome_warn_amber(const ThemePalette *th) {
    enum { NC_LUMA_R = 299, NC_LUMA_G = 587, NC_LUMA_B = 114, NC_LUMA_DIV = 1000, NC_LUMA_LT = 128,
           NC_WARN_DARK_HEX = 0xE89B2Du, NC_WARN_LIGHT_HEX = 0xC26A0Au };
    u32 luma = ((u32)th->bg.r * (u32)NC_LUMA_R + (u32)th->bg.g * (u32)NC_LUMA_G +
                (u32)th->bg.b * (u32)NC_LUMA_B) / (u32)NC_LUMA_DIV;
    return rgb_hex((luma >= (u32)NC_LUMA_LT) ? (u32)NC_WARN_LIGHT_HEX : (u32)NC_WARN_DARK_HEX);
}

#include "app/note_tab_bar.h"

static i32 chrome_btn_w(f32 z, i32 fpx, Str lbl) { return os_text_width(OS_FONT_BOLD, fpx, lbl) + ui_sc(z, NC_BTN_PAD_DP, NC_MIN_BTN_PAD); }
static void chrome_draw_group_sep(SwCanvas *c, const ThemePalette *th, Rect sep_r) {
    i32 pad = i32_max(NC_GAP_S, sep_r.h / NC_GAP_S);
    draw_rect_fill(c, rect_make(sep_r.x + sep_r.w / 2, sep_r.y + pad, 1, i32_max(2, sep_r.h - pad * 2)), th->bar_border);
}

static UiBtnResult chrome_toolbar_btn(NoteUi *ui, Rect r, Str lbl, i32 fpx, b32 enabled, b32 active) {
    UiBtnResult res = ui_button(&ui->f, r, lbl, fpx, enabled, active, 0, 1);
    if (active && r.w > 2) draw_rect_fill(ui->f.c, rect_get_bottom(r, NC_TAB_STRIPE_H), ui->th->accent_bg);
    return res;
}

static b32 chrome_tool_slot(NoteUi *ui, ChromeAnchors *ca, Rect *row, b32 right, i32 f12,
                            Str lbl, Str tip, b32 enabled, b32 active, Rect *out_r, NoteCmdId cid) {
    i32 w = chrome_btn_w(ui->f.scale, f12, lbl);
    if (out_r) *out_r = rect_make(0, 0, 0, 0);
    if (row->w < w) return 0;
    Rect r = right ? rect_cut_right(row, w) : rect_cut_left(row, w);
    if (out_r) *out_r = r;
    UiBtnResult res = chrome_toolbar_btn(ui, r, lbl, f12, enabled, active);
    if (res.hovered) chrome_set_tooltip(ui, ca, r, tip, 1);
    chrome_kbd_rclick(ui, r, cid);
    return res.clicked;
}

static Str chrome_addr_display_text(Arena *a, const NoteTab *tab) {
    if (!tab) return STR_EMPTY;
    if (tab->is_diff) return STR("diff://compare");
    if (tab->is_virtual_doc && tab->virtual_uri[0]) return str_from_cstr(tab->virtual_uri);
    if (tab->is_scratch) return str_fmt(a, "scratch://%s", tab->display_title[0] ? tab->display_title : "Scratch");
    return tab->path[0] ? str_from_cstr(tab->path) : STR("scratch://Scratch");
}

static void chrome_draw_nav_addr_fit(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect mid, i32 f12) {
    note_chrome_draw_nav_addr(ui, tab, ca, mid, f12);
    NoteApp *app = ui->app;
    Rect r = app->addr_bar_rect;
    if (app->focus == FOCUS_ADDRESS || r.w <= 0 || r.h <= 0) return;
    Str disp = chrome_addr_display_text(&app->frame, tab);
    if (disp.len <= 0) return;
    f32 z = ui->f.scale;
    i32 px = ui_font_px(z, UI_TB_FONT_PX);
    i32 pad_x = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
    i32 clip_x = ui_sc(z, UI_TB_CLIP_X, UI_CHECK_INS_MIN);
    i32 inner_w = i32_max(1, r.w - pad_x * 2);
    if (os_text_width(OS_FONT_REGULAR, px, disp) <= inner_w) return;
    char *ebuf = arena_push_raw(&app->frame, char, PATH_CAP);
    Str fit = ui_ellipsize_text(disp, OS_FONT_REGULAR, px, inner_w, ebuf, PATH_CAP);
    Rect inner_clip = rect_make(r.x + clip_x, r.y + 1, i32_max(0, r.w - clip_x * 2), i32_max(0, r.h - 2));
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, px);
    SwCanvas *c = ui->f.c;
    canvas_push_clip(c, inner_clip);
    draw_rect_fill(c, inner_clip, ui->th->input_bg);
    if (fit.len > 0) draw_text(c, OS_FONT_REGULAR, px, r.x + pad_x, r.y + (r.h - fm.line_height) / 2, fit, ui->th->text);
    canvas_pop_clip(c);
    if (ui->f.allow_input && ui->f.inp && ui_region_contains(r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
        chrome_set_tooltip(ui, ca, r, disp, 1);
    }
}
static void draw_tool_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    Rect bar = rect_make(0, ca->tabs_h, c->w, ca->tool_h);
    ca->toolbar_rect = bar;
    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("tool_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);
    /* Fitts' law toolbar: full height (0 vertical inset), flush outer edges, contiguous groups */
    Rect row = rect_make(bar.x, bar.y, bar.w, i32_max(NC_MIN_BTN_H, bar.h - 1));
    i32 sep_w = ui_sc(z, NC_GROUP_SEP_DP, NC_GAP_S + 1);
    i32 gear_w = i32_max(row.h + ui_sc(z, (f32)NC_GAP_M, NC_GAP_S), row.h);
    Rect z_r = rect_make(0, 0, 0, 0);
    ca->menu_file_btn = ca->menu_edit_btn = ca->menu_view_btn = z_r;
    ca->menu_help_btn = ca->tools_btn = ca->recent_btn = z_r;
    i32 expanded_min_w = note_menu_expanded_toolbar_min_w(app, z, f12, gear_w, sep_w, tab) +
                         note_margin_split_w(z, row.h);
    app->toolbar_auto_folded = (!app->classic_menus && row.w < expanded_min_w) ? 1 : 0;
    b32 use_menus = (app->classic_menus || app->toolbar_auto_folded) ? 1 : 0;
    /* Right controls first (cut right so left buttons never collide) */
    ca->settings_btn = rect_cut_right(&row, gear_w);
    b32 set_open = (app->popover == POP_SETTINGS);
    UiBtnResult set_r = ui_icon_button(&ui->f, ca->settings_btn, DRAW_ICON_GEAR, 1, set_open, 0, 1);
    if (set_open) draw_rect_fill(c, rect_get_bottom(ca->settings_btn, NC_TAB_STRIPE_H), th->accent_bg);
    if (set_r.clicked) chrome_toggle_pop(ui, ca, POP_SETTINGS);
    if (set_r.hovered) chrome_set_tooltip(ui, ca, ca->settings_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Open Settings"), CMD_OPEN_SETTINGS), 1);
    chrome_kbd_rclick(ui, ca->settings_btn, CMD_OPEN_SETTINGS);
    note_chrome_draw_margin_split(ui, tab, ca, &row, use_menus ? note_chrome_menus_min_w(z, f12) : 0);
    if (use_menus) {
        note_chrome_draw_mode_pill(ui, tab, ca, &row, note_chrome_menus_min_w(z, f12), f12);
        note_menu_draw_bar(ui, tab, ca, row, f12);
        Rect mid = note_chrome_menu_mid_rect(tab, ca, row, z, f12);
        if (tab && !tab->is_diff && !tab->doc.is_binary &&
            !syn_lang_has_wysiwyg(tab->lang) && tab->doc_mode == NOTE_MODE_MARKDOWN) {
            i32 wy_w = chrome_btn_w(z, f12, note_tr(app, STR("WYSIWYG")));
            i32 mmin = note_chrome_menus_min_w_tr(app, z, f12);
            i32 rem_w = (mid.x + mid.w) - ca->toolbar_rect.x;
            if (rem_w >= wy_w + mmin) mid.w = i32_max(0, mid.w - wy_w);
        }
        chrome_draw_nav_addr_fit(ui, tab, ca, mid, f12);
        note_surface_end(c);
        return;
    }
    note_chrome_draw_mode_pill(ui, tab, ca, &row, 0, f12);
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr_ctx(app, STR("menu"), STR("Help")), note_tr(app, STR("Help, Keybindings, Changelog & Updates (Alt+H)")), 1, app->popover == POP_MENU_HELP, &ca->menu_help_btn, CMD_OPEN_HELP)) chrome_toggle_pop(ui, ca, POP_MENU_HELP);
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr_ctx(app, STR("menu"), STR("Tools")), note_tr(app, STR("Tools & Utilities (Alt+T)")), 1, app->popover == POP_TOOLS, &ca->tools_btn, CMD_OPEN_TOOLS)) chrome_toggle_pop(ui, ca, POP_TOOLS);
    b32 has_text = (tab && !tab->is_diff) ? 1 : 0;
    Str sp_lbl = note_tr(app, STR("Space"));
    if (row.w >= chrome_btn_w(z, f12, sp_lbl) + sep_w) {
        chrome_draw_group_sep(c, th, rect_cut_right(&row, sep_w));
        if (chrome_tool_slot(ui, ca, &row, 1, f12, sp_lbl, note_tr(app, STR("Toggle Whitespace")), 1, app->show_whitespace, 0, CMD_TOGGLE_WHITESPACE)) {
            app->show_whitespace = !app->show_whitespace;
            if (has_text && tab->path[0]) note_app_save_file_pref(app, tab, FPREF_WHITESPACE);
            note_app_mark_config_dirty(app, 0, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, STR("Wrap")), note_cmd_fmt_tip(app, note_tr_c(app, "Toggle Word Wrap"), CMD_TOGGLE_WORD_WRAP), 1, app->word_wrap, 0, CMD_TOGGLE_WORD_WRAP)) {
        app->word_wrap = !app->word_wrap;
        if (has_text) {
            tab->top_subrow = 0;
            tab->scroll_px_off = 0.0f;
            tab->scroll_rem_px = 0.0f;
            tab->scroll_vel_px = 0.0f;
            tab->scroll_x = 0;
            if (tab->path[0]) note_app_save_file_pref(app, tab, FPREF_WRAP);
        }
        note_app_mark_config_dirty(app, 0, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, STR("Lines")), note_tr(app, STR("Toggle Line Numbers")), 1, note_tab_wants_line_numbers(app, tab), 0, CMD_TOGGLE_LINE_NUMBERS)) {
        note_tab_toggle_line_numbers(app, tab);
        if (has_text && tab->path[0]) note_app_save_file_pref(app, tab, FPREF_LINE_NUMS);
        note_app_mark_config_dirty(app, 0, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (has_text && (syn_lang_has_wysiwyg(tab->lang) ||
                     (tab->doc_mode == NOTE_MODE_MARKDOWN && !tab->doc.is_binary))) {
        b32 is_tbl = syn_lang_is_table(tab->lang), is_html = (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML) ? 1 : 0;
        b32 can_wy = !tab->doc.is_binary, wy_on = is_html ? (tab->view_id == VIEW_HTML_WYSIWYG) : tab->md_wysiwyg;
        Str wy_tip = can_wy ? note_cmd_fmt_tip(app, note_tr_c(app, is_tbl ? "Toggle Table Grid" : (is_html ? "Toggle HTML WYSIWYG" : "Toggle Markdown WYSIWYG")), CMD_TOGGLE_MD_WYSIWYG)
                            : note_tr(app, STR("Table view unavailable for binary file"));
        if (chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, is_tbl ? STR("Table") : STR("WYSIWYG")),
                             wy_tip, can_wy, can_wy && wy_on, 0, CMD_TOGGLE_MD_WYSIWYG) && can_wy) {
            note_app_toggle_md_wysiwyg(app);
            note_tab_sync_view_id(tab);
            *ui->f.needs_redraw = 1;
        }
        if (is_tbl && can_wy && tab->md_wysiwyg &&
            chrome_tool_slot(ui, ca, &row, 1, f12, note_tr(app, STR("Header")), note_tr(app, STR("Toggle Sticky Header Row")), 1, tab->table ? tab->table->has_header : 1, 0, CMD_TABLE_TOGGLE_HEADER)) {
            (void)note_table_exec_cmd(app, CMD_TABLE_TOGGLE_HEADER, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    } else if (has_text && note_tab_supports_visual_preview(tab)) {
        Str vlbl = note_tab_vis_toggle_label(tab);
        Str vtip = note_cmd_fmt_tip(app, note_path_is_3d_model(tab->path) ? "Toggle 3D Preview" : "Toggle Visual Preview", CMD_TOGGLE_VISUAL_PREVIEW);
        if (chrome_tool_slot(ui, ca, &row, 1, f12, vlbl, vtip, 1, tab->view_id == VIEW_VISUAL_PREVIEW, 0, CMD_TOGGLE_VISUAL_PREVIEW)) {
            (void)note_cmd_exec(app, CMD_TOGGLE_VISUAL_PREVIEW, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }
    /* Left file group (flush to left edge, zero dead gap within group) */
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("New")), note_cmd_fmt_tip(app, note_tr_c(app, "New Scratch"), CMD_NEW_SCRATCH), 1, 0, 0, CMD_NEW_SCRATCH)) {
        note_app_new_scratch_tab(app, 1);
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
        *ui->f.needs_redraw = 1;
    }
    Str open_lbl = note_tr(app, STR("Open"));
    i32 open_w = chrome_btn_w(z, f12, open_lbl);
    if (row.w >= open_w) {
        Rect r = rect_cut_left(&row, open_w);
        UiBtnResult open_r = chrome_toolbar_btn(ui, r, open_lbl, f12, 1, 0);
        if (open_r.clicked) {
            (void)note_app_open_dialog_ex(app, 1);
            *ui->f.needs_redraw = 1;
        } else if (open_r.hovered && ui->f.allow_input && inp->btn_pressed[OS_MBTN_MIDDLE]) {
            (void)note_app_open_dialog_ex(app, 0);
            *ui->f.needs_redraw = 1;
        }
        chrome_kbd_rclick(ui, r, CMD_OPEN_FILE);
        if (open_r.hovered) {
            chrome_set_tooltip(ui, ca, r, note_cmd_fmt_tip(app, note_tr_c(app, "Open File\xE2\x80\xA6"), CMD_OPEN_FILE), 1);
        }
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Save")), note_cmd_fmt_tip(app, note_tr_c(app, "Save"), CMD_SAVE), has_text, 0, 0, CMD_SAVE) && has_text) {
        (void)note_app_save_tab(app, app->active_tab, 0);
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Save As")), note_cmd_fmt_tip(app, note_tr_c(app, "Save As"), CMD_SAVE_AS), has_text, 0, 0, CMD_SAVE_AS) && has_text) {
        (void)note_app_save_tab(app, app->active_tab, 1);
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Recent")), note_tr(app, STR("Recent Files & Scratches")),
                         1, app->popover == POP_RECENT, &ca->recent_btn, CMD_OPEN_RECENT)) {
        chrome_toggle_pop(ui, ca, POP_RECENT);
    }
    /* Semantic group break between File and Edit controls */
    b32 can_undo = has_text && note_tab_can_undo(tab);
    b32 can_redo = has_text && note_tab_can_redo(tab);
    Str undo_lbl = note_tr(app, STR("Undo"));
    if (row.w >= chrome_btn_w(z, f12, undo_lbl) + sep_w) {
        chrome_draw_group_sep(c, th, rect_cut_left(&row, sep_w));
        if (chrome_tool_slot(ui, ca, &row, 0, f12, undo_lbl, note_cmd_fmt_tip(app, note_tr_c(app, "Undo"), CMD_UNDO), can_undo, 0, 0, CMD_UNDO) &&
            has_text && note_cmd_exec(app, CMD_UNDO, ui->now_sec)) {
            *ui->f.needs_redraw = 1;
        }
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Redo")), note_cmd_fmt_tip(app, note_tr_c(app, "Redo"), CMD_REDO), can_redo, 0, 0, CMD_REDO) &&
        has_text && note_cmd_exec(app, CMD_REDO, ui->now_sec)) {
        *ui->f.needs_redraw = 1;
    }
    if (chrome_tool_slot(ui, ca, &row, 0, f12, note_tr(app, STR("Find")),
                         note_cmd_fmt_tip2(app, note_tr_c(app, "Find & Replace"), CMD_FIND, CMD_FIND_REPLACE), has_text, app->find_open, 0, CMD_FIND) && has_text) {
        if (app->find_open) {
            app->find_open = 0;
            app->replace_open = 0;
            app->focus = FOCUS_EDITOR;
        } else {
            note_app_open_find(app, 0);
        }
        *ui->f.needs_redraw = 1;
    }
    chrome_draw_nav_addr_fit(ui, tab, ca, row, f12);
    note_surface_end(c);
}

#include "app/note_find_bar.h"
#include "app/note_status_bar.h"
