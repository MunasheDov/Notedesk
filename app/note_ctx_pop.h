#pragma once

/*
 * app/note_ctx_pop.h — Context Menus (Editor & Tab), Indent Menu, Help Card,
 * Offline Changelog Modal, and Full Popover Keyboard Navigation (Pure C11).
 * Included by app/note_popovers.c. All context/help items derive from kNoteCommands[].
 */

#include "gen/changelog_data.h"

enum {
    IND_OPT_SPACES    = 0,
    IND_OPT_TABS      = 1,
    IND_OPT_W2        = 2,
    IND_OPT_W4        = 3,
    IND_OPT_W8        = 4,
    IND_OPT_COUNT     = 5,
    IND_OPT_DIV_AFTER = 1,
    IND_W_2           = 2,
    IND_W_4           = 4,
    IND_W_8           = 8,
    IND_WIDTH_COUNT   = 3,

    CPOP_DIV_H        = 5,
    CPOP_DIV_PAD      = 2,
    CPOP_MIN_W        = 170,
    CPOP_IND_MIN_W    = 150,
    CPOP_CHECK_MIN    = 8,
    CPOP_KEY_GAP_MIN  = 16,

    CPOP_TAB_X_NONE   = 0,
    CPOP_TAB_X_ACTIVE = 1,
    CPOP_TAB_X_PICK   = 2,
    CPOP_TAB_X_SAVED  = 3,
    CPOP_TAB_X_MAX    = 2,

    HPOP_MIN_W        = 360,
    HPOP_MIN_H        = 200,
    HPOP_PAD_MIN      = 10,
    HPOP_SEC_H_MIN    = 16,
    HPOP_ROW_H_MIN    = 15,
    HPOP_TIP_H_MIN    = 14,
    HPOP_TIP_COUNT    = 4,
    HPOP_TITLE_MIN_W  = 120,
    HPOP_GAP_MIN      = 6,
    HPOP_COL_GAP_MIN  = 14,
    HPOP_SEC_GAP_MIN  = 6,

    CLPOP_MIN_W       = 340,
    CLPOP_MIN_H       = 220,
};

static const f32 CPOP_W_DP        = 216.0f;
static const f32 CPOP_IND_W_DP    = 188.0f;
static const f32 CPOP_CHECK_DP    = 10.0f;
static const f32 CPOP_KEY_GAP_DP  = 22.0f;

static const f32 HPOP_W_DP        = 560.0f;
static const f32 HPOP_PAD_DP      = 14.0f;
static const f32 HPOP_SEC_H_DP    = 20.0f;
static const f32 HPOP_ROW_H_DP    = 19.0f;
static const f32 HPOP_TIP_H_DP    = 17.0f;
static const f32 HPOP_GAP_DP      = 8.0f;
static const f32 HPOP_COL_GAP_DP  = 20.0f;
static const f32 HPOP_SEC_GAP_DP  = 10.0f;

static const f32 CLPOP_W_DP        = 540.0f;
static const f32 CLPOP_H_DP        = 440.0f;
static const f32 CLPOP_KEY_STEP_DP = 48.0f;

static Str note_help_tip_line(NoteApp *app, i32 idx) {
    char kb[NOTE_TITLE_CAP];
    if (idx == 0) {
        Str sc = note_cmd_shortcut_label(app, CMD_OPEN_PALETTE, kb, (isize)sizeof(kb));
        return sc.len > 0
                   ? str_fmt(&app->frame, "%.*s Command Palette \xC2\xB7 Alt+F/E/V/T/H or F10 opens menus",
                             (i32)sc.len, sc.cdata)
                   : STR("Alt+F/E/V/T/H or F10 opens menus \xC2\xB7 View -> Command Palette");
    }
    if (idx == 1) {
        return STR("Ctrl+Click opens file paths & URLs \xC2\xB7 Drag files or images into the window");
    }
    if (idx == 2) {
        Str sc = note_cmd_shortcut_label(app, CMD_TOGGLE_MD_WYSIWYG, kb, (isize)sizeof(kb));
        return sc.len > 0
                   ? str_fmt(&app->frame, "%.*s toggles Markdown WYSIWYG or CSV/TSV Table Grid",
                             (i32)sc.len, sc.cdata)
                   : STR("Toggle Markdown WYSIWYG or CSV/TSV Table Grid from the View menu");
    }
    return STR("Middle-click in Recent/Open opens a new tab \xC2\xB7 Scratches auto-save");
}

static const char *const kIndentLabels[IND_OPT_COUNT] = {
    "Indent with Spaces",
    "Indent with Tabs",
    "Width: 2",
    "Width: 4",
    "Width: 8",
};

/* ---- Context Menu Actions & Rendering (Unified Command Table) ---- */

typedef struct {
    const char *label;
    i32         kind;
    NoteCmdId   sc_cmd;
} NoteCtxTabExtra;

static i32 note_ctx_tab_extras(const NoteApp *app, NoteCtxTabExtra *out) {
    if (!app || app->ctx_kind != CTX_TAB || !out) return 0;
    i32 tab_idx = (app->ctx_tab_idx >= 0 && app->ctx_tab_idx < app->tab_count)
                      ? app->ctx_tab_idx : app->active_tab;
    const NoteTab *ctab = (app->tabs && tab_idx >= 0 && tab_idx < app->tab_count)
                              ? &app->tabs[tab_idx] : 0;
    i32 n = 0;
    if (ctab && app->active_tab >= 0 && app->active_tab < app->tab_count &&
        tab_idx != app->active_tab) {
        out[n].label = "Compare with Active Tab";
        out[n].kind = CPOP_TAB_X_ACTIVE;
        out[n].sc_cmd = CMD_NONE;
        n++;
    } else {
        out[n].label = "Compare\xE2\x80\xA6";
        out[n].kind = CPOP_TAB_X_PICK;
        out[n].sc_cmd = CMD_DIFF_COMPARE;
        n++;
    }
    if (ctab && ctab->path[0] && !ctab->is_scratch) {
        out[n].label = "Compare with Saved";
        out[n].kind = CPOP_TAB_X_SAVED;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    return n;
}

static void note_ctx_exec_tab_extra(NoteApp *app, i32 kind, f64 now_sec) {
    if (!app || kind == CPOP_TAB_X_NONE) return;
    i32 tab_idx = (app->ctx_tab_idx >= 0 && app->ctx_tab_idx < app->tab_count)
                      ? app->ctx_tab_idx : app->active_tab;
    note_app_close_popover(app, 0);
    if (kind == CPOP_TAB_X_ACTIVE) {
        (void)note_diff_open_tabs(app, app->active_tab, tab_idx);
    } else if (kind == CPOP_TAB_X_PICK) {
        (void)note_cmd_exec(app, CMD_DIFF_COMPARE, now_sec);
    } else if (kind == CPOP_TAB_X_SAVED) {
        (void)note_diff_open_saved(app, tab_idx);
    }
}

static u32 note_ctx_flag(const NoteApp *app) {
    if (!app) return 0;
    if (app->ctx_kind == CTX_EDITOR) return CMD_F_CTX_EDITOR;
    if (app->ctx_kind == CTX_TAB) return CMD_F_CTX_TAB;
    if (app->ctx_kind == CTX_TABLE) return CMD_F_CTX_TABLE;
    return 0;
}

static i32 note_ctx_item_count(const NoteApp *app) {
    u32 flag = note_ctx_flag(app);
    i32 base = flag ? note_cmd_count_flag(flag) : 0;
    NoteCtxTabExtra ex[CPOP_TAB_X_MAX];
    return base + note_ctx_tab_extras(app, ex);
}

static void note_exec_context_action(NoteApp *app, i32 idx, f64 now_sec) {
    u32 flag = note_ctx_flag(app);
    if (!flag) return;
    i32 base = note_cmd_count_flag(flag);
    if (idx < base) {
        const NoteCmdDef *cmd = note_cmd_nth_flag(flag, idx);
        if (cmd) (void)note_cmd_exec(app, cmd->id, now_sec);
        return;
    }
    NoteCtxTabExtra ex[CPOP_TAB_X_MAX];
    i32 ex_n = note_ctx_tab_extras(app, ex);
    i32 ei = idx - base;
    if (ei >= 0 && ei < ex_n) note_ctx_exec_tab_extra(app, ex[ei].kind, now_sec);
}

static Rect note_ctx_calc_rect(const NoteApp *app, i32 win_w, i32 win_h, f32 z) {
    u32 flag = note_ctx_flag(app);
    i32 base_count = flag ? note_cmd_count_flag(flag) : 0;
    NoteCtxTabExtra ex[CPOP_TAB_X_MAX];
    i32 ex_count = note_ctx_tab_extras(app, ex);
    i32 count = base_count + ex_count;
    if (count <= 0) return rect_make(0, 0, 0, 0);

    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    i32 key_gap = ui_sc(z, CPOP_KEY_GAP_DP, CPOP_KEY_GAP_MIN);

    i32 widest = 0;
    i32 divs = 0;
    i32 seen = 0;
    for (isize i = 0; i < cmd_count; ++i) {
        const NoteCmdDef *cmd = &table[i];
        if ((cmd->flags & flag) == 0) continue;
        i32 lw = os_text_width(OS_FONT_BOLD, f12, str_from_cstr(cmd->label));
        char kb_buf[NOTE_TITLE_CAP];
        Str sc_s = note_cmd_shortcut_label(app, cmd->id, kb_buf, (isize)sizeof(kb_buf));
        i32 kw = sc_s.len > 0 ? os_text_width(OS_FONT_REGULAR, f12, sc_s) : 0;
        i32 row_w = lw + (kw > 0 ? (key_gap + kw) : 0);
        if (row_w > widest) widest = row_w;
        seen++;
        if ((cmd->flags & CMD_F_CTX_DIV_AFTER) != 0 && seen < base_count) divs++;
    }
    if (base_count > 0 && ex_count > 0) divs++;
    for (i32 ei = 0; ei < ex_count; ++ei) {
        i32 lw = os_text_width(OS_FONT_BOLD, f12, str_from_cstr(ex[ei].label));
        char kb_buf[NOTE_TITLE_CAP];
        Str sc_s = (ex[ei].sc_cmd != CMD_NONE)
                       ? note_cmd_shortcut_label(app, ex[ei].sc_cmd, kb_buf, (isize)sizeof(kb_buf))
                       : STR_EMPTY;
        i32 kw = sc_s.len > 0 ? os_text_width(OS_FONT_REGULAR, f12, sc_s) : 0;
        i32 row_w = lw + (kw > 0 ? (key_gap + kw) : 0);
        if (row_w > widest) widest = row_w;
    }
    i32 need_w = widest + text_pad * 2 + pad * 2;
    i32 avail_w = win_w - POP_EDGE_PAD;
    i32 pw = i32_min(i32_max(ui_sc(z, CPOP_W_DP, CPOP_MIN_W), need_w), i32_max(CPOP_MIN_W, avail_w));
    i32 ph = count * row_h + divs * CPOP_DIV_H + pad * 2;
    return rect_clamp_in(rect_make(app->ctx_x, app->ctx_y, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static void note_draw_context_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    u32 flag = note_ctx_flag(app);
    i32 base_count = flag ? note_cmd_count_flag(flag) : 0;
    NoteCtxTabExtra ex[CPOP_TAB_X_MAX];
    i32 ex_count = note_ctx_tab_extras(app, ex);
    if (base_count + ex_count <= 0) return;

    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    Rect inner = rect_pad(pop_rect, pad);
    const OS_Input *inp = ui->f.inp;
    if (puf->allow_input && app->pop_kbd_idx >= 0 &&
        ui_region_contains(inner, inp->mouse_x, inp->mouse_y)) {
        Rect scan = inner;
        i32 s_idx = 0;
        b32 cleared = 0;
        for (isize i = 0; i < cmd_count; ++i) {
            const NoteCmdDef *cmd = &table[i];
            if ((cmd->flags & flag) == 0) continue;
            Rect rr = rect_cut_top(&scan, row_h);
            if (rr.h <= 0) break;
            if (ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) {
                app->pop_kbd_idx = IDX_NONE;
                cleared = 1;
                break;
            }
            s_idx++;
            if ((cmd->flags & CMD_F_CTX_DIV_AFTER) != 0 && s_idx < base_count) {
                (void)rect_cut_top(&scan, CPOP_DIV_H);
            }
        }
        if (!cleared && base_count > 0 && ex_count > 0) (void)rect_cut_top(&scan, CPOP_DIV_H);
        for (i32 ei = 0; !cleared && ei < ex_count; ++ei) {
            Rect rr = rect_cut_top(&scan, row_h);
            if (rr.h <= 0) break;
            if (ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) {
                app->pop_kbd_idx = IDX_NONE;
                break;
            }
        }
    }

    canvas_push_clip(c, inner);
    i32 row_idx = 0;
    b32 clicked_any = 0;
    for (isize i = 0; i < cmd_count; ++i) {
        const NoteCmdDef *cmd = &table[i];
        if ((cmd->flags & flag) == 0) continue;
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        b32 is_kbd = (row_idx == app->pop_kbd_idx);
        char kb_buf[NOTE_TITLE_CAP];
        Str sc_s = note_cmd_shortcut_label(app, cmd->id, kb_buf, (isize)sizeof(kb_buf));
        if (ui_list_row(puf, rr, str_from_cstr(cmd->label), sc_s,
                        f12, is_kbd, pop_allow_click).clicked) {
            (void)note_cmd_exec(app, cmd->id, ui->now_sec);
            *ui->f.needs_redraw = 1;
            clicked_any = 1;
            break;
        }
        row_idx++;
        if ((cmd->flags & CMD_F_CTX_DIV_AFTER) != 0 && row_idx < base_count) {
            Rect div_r = rect_cut_top(&inner, CPOP_DIV_H);
            draw_rect_fill(c, rect_make(div_r.x + CPOP_DIV_PAD, div_r.y + CPOP_DIV_PAD,
                                        i32_max(0, div_r.w - CPOP_DIV_PAD * 2), 1), th->bar_border);
        }
    }
    if (!clicked_any && base_count > 0 && ex_count > 0) {
        Rect div_r = rect_cut_top(&inner, CPOP_DIV_H);
        draw_rect_fill(c, rect_make(div_r.x + CPOP_DIV_PAD, div_r.y + CPOP_DIV_PAD,
                                    i32_max(0, div_r.w - CPOP_DIV_PAD * 2), 1), th->bar_border);
    }
    for (i32 ei = 0; !clicked_any && ei < ex_count; ++ei) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        b32 is_kbd = (row_idx == app->pop_kbd_idx);
        char kb_buf[NOTE_TITLE_CAP];
        Str sc_s = (ex[ei].sc_cmd != CMD_NONE)
                       ? note_cmd_shortcut_label(app, ex[ei].sc_cmd, kb_buf, (isize)sizeof(kb_buf))
                       : STR_EMPTY;
        if (ui_list_row(puf, rr, str_from_cstr(ex[ei].label), sc_s,
                        f12, is_kbd, pop_allow_click).clicked) {
            note_ctx_exec_tab_extra(app, ex[ei].kind, ui->now_sec);
            *ui->f.needs_redraw = 1;
            break;
        }
        row_idx++;
    }
    canvas_pop_clip(c);
}

/* ---- Indent Menu Popover ---- */

static void note_exec_indent_action(NoteApp *app, i32 idx, f64 now_sec) {
    if (!app || idx < 0 || idx >= IND_OPT_COUNT) return;
    NoteTab *tab = note_app_active_tab(app);
    static const i32 kIndWidths[IND_WIDTH_COUNT] = { IND_W_2, IND_W_4, IND_W_8 };

    if (idx == IND_OPT_SPACES) {
        app->use_spaces = 1;
        if (tab) tab->tab_use_spaces = 1;
        note_app_set_status(app, "Indentation: Spaces");
    } else if (idx == IND_OPT_TABS) {
        app->use_spaces = 0;
        if (tab) tab->tab_use_spaces = 0;
        note_app_set_status(app, "Indentation: Tabs");
    } else {
        i32 w = kIndWidths[idx - IND_OPT_W2];
        app->tab_width = w;
        if (tab) tab->tab_indent_width = w;
        note_app_set_status_fmt(app, "Tab width: %d", w);
    }
    if (tab) {
        tab->indent_detected = 1;
        tab->indent_manual = 1;
        note_app_save_file_pref(app, tab, FPREF_INDENT);
    }
    note_app_mark_config_dirty(app, 1, now_sec);
    note_app_close_popover(app, 0);
}

static Rect note_indent_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                  i32 win_w, i32 win_h, f32 z) {
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 avail_w = win_w - POP_EDGE_PAD;
    i32 pw = note_pop_menu_width(kIndentLabels, IND_OPT_COUNT, f12, pad, z,
                                 ui_sc(z, CPOP_IND_W_DP, CPOP_IND_MIN_W),
                                 avail_w, CPOP_IND_MIN_W);
    i32 ph = IND_OPT_COUNT * row_h + CPOP_DIV_H + pad * 2;
    return note_pop_anchor_above(ca->indent_btn, pw, ph, win_w, win_h, ca->status_h);
}

static void note_draw_indent_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    NoteTab *tab = note_app_active_tab(app);
    b32 eff_sp = note_tab_effective_use_spaces(app, tab);
    i32 eff_tw = note_tab_effective_tab_width(app, tab);

    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 chk_sz = ui_sc(z, CPOP_CHECK_DP, CPOP_CHECK_MIN);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    Rect inner = rect_pad(pop_rect, pad);

    canvas_push_clip(c, inner);
    for (i32 i = 0; i < IND_OPT_COUNT; ++i) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        b32 is_cur = (i == IND_OPT_SPACES) ? eff_sp
                   : (i == IND_OPT_TABS)   ? !eff_sp
                   : (i == IND_OPT_W2)     ? (eff_tw == IND_W_2)
                   : (i == IND_OPT_W4)     ? (eff_tw == IND_W_4)
                                           : (eff_tw == IND_W_8);
        b32 is_sel = (app->pop_kbd_idx >= 0) ? (i == app->pop_kbd_idx) : is_cur;
        UiBtnResult rres = ui_list_row(puf, rr, str_from_cstr(kIndentLabels[i]), STR_EMPTY,
                                       f12, is_sel, pop_allow_click);
        if (is_cur) {
            Rect ck_r = rect_make(rr.x + rr.w - text_pad - chk_sz,
                                  rr.y + (rr.h - chk_sz) / 2, chk_sz, chk_sz);
            Color ck_col = (is_sel && !rres.hovered) ? th->accent_fg : th->text;
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, ck_col);
        }
        if (rres.clicked) {
            note_exec_indent_action(app, i, ui->now_sec);
            *ui->f.needs_redraw = 1;
            break;
        }
        if (i == IND_OPT_DIV_AFTER) {
            Rect div_r = rect_cut_top(&inner, CPOP_DIV_H);
            draw_rect_fill(c, rect_make(div_r.x + CPOP_DIV_PAD, div_r.y + CPOP_DIV_PAD,
                                        i32_max(0, div_r.w - CPOP_DIV_PAD * 2), 1), th->bar_border);
        }
    }
    canvas_pop_clip(c);
}

/* ---- Help Card Modal (F1, Unified Command Table) ---- */

static b32 note_help_matches_cat(const NoteCmdDef *cmd, const char *cat_a,
                                 const char *cat_b, const char *cat_c) {
    if ((cmd->flags & CMD_F_HELP) == 0) return 0;
    if (cat_a && cstr_eq(cmd->category, cat_a)) return 1;
    if (cat_b && cstr_eq(cmd->category, cat_b)) return 1;
    if (cat_c && cstr_eq(cmd->category, cat_c)) return 1;
    return 0;
}

static i32 note_help_count_cat(const char *cat_a, const char *cat_b, const char *cat_c) {
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    i32 n = 0;
    for (isize i = 0; i < cmd_count; ++i) {
        if (note_help_matches_cat(&table[i], cat_a, cat_b, cat_c)) n++;
    }
    return n;
}

static Rect note_help_calc_rect(i32 win_w, i32 win_h, f32 z) {
    i32 pad = ui_sc(z, HPOP_PAD_DP, HPOP_PAD_MIN);
    i32 hdr_h = note_pop_hdr_height(z);
    i32 gap = ui_sc(z, HPOP_GAP_DP, HPOP_GAP_MIN);
    i32 sec_h = ui_sc(z, HPOP_SEC_H_DP, HPOP_SEC_H_MIN);
    i32 row_h = ui_sc(z, HPOP_ROW_H_DP, HPOP_ROW_H_MIN);
    i32 tip_h = ui_sc(z, HPOP_TIP_H_DP, HPOP_TIP_H_MIN);
    i32 sec_gap = ui_sc(z, HPOP_SEC_GAP_DP, HPOP_SEC_GAP_MIN);
    i32 left_rows = note_help_count_cat("File", 0, 0) + note_help_count_cat("Edit", 0, 0);
    i32 right_rows = note_help_count_cat("Search", 0, 0) +
                     note_help_count_cat("View", "Markdown", "Help");
    i32 col_rows = i32_max(1, i32_max(left_rows, right_rows));
    i32 tips_h = gap + 1 + gap + sec_h + tip_h * HPOP_TIP_COUNT;
    i32 avail_w = win_w - POP_EDGE_PAD;
    i32 pw = note_pop_fit_dim(z, HPOP_W_DP, HPOP_MIN_W, avail_w);
    i32 want_h = 2 + hdr_h + 1 + pad * 2 + sec_h * 2 + row_h * col_rows + sec_gap + tips_h;
    i32 ph = i32_min(want_h, i32_max(HPOP_MIN_H, win_h - POP_EDGE_PAD));
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static void note_draw_help_section(NoteUi *ui, Rect *col, Str title,
                                   const char *cat_a, const char *cat_b, const char *cat_c,
                                   i32 f12, i32 f11, i32 sec_h, i32 row_h, i32 gap) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);

    Rect hr = rect_cut_top(col, sec_h);
    if (hr.h > 0) {
        draw_text(c, OS_FONT_BOLD, f12, hr.x, hr.y + (hr.h - fm12.line_height) / 2,
                  title, th->text);
    }
    for (isize i = 0; i < cmd_count; ++i) {
        const NoteCmdDef *cmd = &table[i];
        if (!note_help_matches_cat(cmd, cat_a, cat_b, cat_c)) continue;
        Rect rr = rect_cut_top(col, row_h);
        if (rr.h <= 0) break;
        char kb_buf[NOTE_TITLE_CAP];
        Str key_s = note_cmd_shortcut_label(ui->app, cmd->id, kb_buf, (isize)sizeof(kb_buf));
        i32 kw = os_text_width(OS_FONT_BOLD, f11, key_s);
        i32 lbl_max = i32_max(POP_ROW_MIN_SZ, rr.w - kw - gap);
        Str lbl = note_pop_ellipsize(&ui->app->frame, OS_FONT_REGULAR, f11,
                                     str_from_cstr(cmd->label), lbl_max);
        i32 ty = rr.y + (rr.h - fm11.line_height) / 2;
        draw_text(c, OS_FONT_REGULAR, f11, rr.x, ty, lbl, th->muted_text);
        draw_text(c, OS_FONT_BOLD, f11, rr.x + rr.w - kw, ty, key_s, th->text);
    }
}

static void note_draw_help_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    i32 pad = ui_sc(z, HPOP_PAD_DP, HPOP_PAD_MIN);
    i32 gap = ui_sc(z, HPOP_GAP_DP, HPOP_GAP_MIN);
    i32 col_gap = ui_sc(z, HPOP_COL_GAP_DP, HPOP_COL_GAP_MIN);
    i32 sec_h = ui_sc(z, HPOP_SEC_H_DP, HPOP_SEC_H_MIN);
    i32 row_h = ui_sc(z, HPOP_ROW_H_DP, HPOP_ROW_H_MIN);
    i32 tip_h = ui_sc(z, HPOP_TIP_H_DP, HPOP_TIP_H_MIN);
    i32 sec_gap = ui_sc(z, HPOP_SEC_GAP_DP, HPOP_SEC_GAP_MIN);

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(puf, th, &hdr_r)) {
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, STR("Changelog"), f11, 1, HPOP_TITLE_MIN_W)) {
        note_app_toggle_popover(app, POP_CHANGELOG);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, STR("Keybindings"), f11, 1, HPOP_TITLE_MIN_W)) {
        note_app_toggle_popover(app, POP_KEYBINDS);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }
    Str raw_title = str_fmt(&app->frame, "NoteDesk v%s \xE2\x80\x94 Help Card", NOTE_VERSION_STR);
    note_pop_hdr_title(app, c, th, hdr_r, z, f13, raw_title);
    Rect body = rect_pad(client, pad);

    i32 tips_inner_h = sec_h + tip_h * HPOP_TIP_COUNT;
    if (body.h > tips_inner_h + gap * 2 + 1 + sec_h * 2) {
        Rect tips_r = rect_cut_bottom(&body, tips_inner_h);
        (void)rect_cut_bottom(&body, gap);
        draw_rect_fill(c, rect_cut_bottom(&body, 1), th->bar_border);
        (void)rect_cut_bottom(&body, gap);

        Rect thdr = rect_cut_top(&tips_r, sec_h);
        draw_text(c, OS_FONT_BOLD, f12, thdr.x, thdr.y + (thdr.h - fm12.line_height) / 2,
                  STR("Quick Tips"), th->text);
        for (i32 ti = 0; ti < HPOP_TIP_COUNT; ++ti) {
            Rect tr = rect_cut_top(&tips_r, tip_h);
            if (tr.h <= 0) break;
            Str tip_s = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11,
                                           note_help_tip_line(app, ti), i32_max(1, tr.w));
            draw_text(c, OS_FONT_REGULAR, f11, tr.x, tr.y + (tr.h - fm11.line_height) / 2,
                      tip_s, th->muted_text);
        }
    }

    i32 col_w = i32_max(POP_ROW_MIN_SZ, (body.w - col_gap) / 2);
    Rect left_col = rect_cut_left(&body, col_w);
    (void)rect_cut_left(&body, col_gap);
    Rect right_col = body;

    canvas_push_clip(c, left_col);
    note_draw_help_section(ui, &left_col, STR("File"), "File", 0, 0,
                           f12, f11, sec_h, row_h, gap);
    (void)rect_cut_top(&left_col, sec_gap);
    note_draw_help_section(ui, &left_col, STR("Edit"), "Edit", 0, 0,
                           f12, f11, sec_h, row_h, gap);
    canvas_pop_clip(c);

    canvas_push_clip(c, right_col);
    note_draw_help_section(ui, &right_col, STR("Search"), "Search", 0, 0,
                           f12, f11, sec_h, row_h, gap);
    (void)rect_cut_top(&right_col, sec_gap);
    note_draw_help_section(ui, &right_col, STR("View, Markdown & Help"),
                           "View", "Markdown", "Help", f12, f11, sec_h, row_h, gap);
    canvas_pop_clip(c);

    canvas_pop_clip(c);
}

/* ---- Offline-Ready Changelog Modal ---- */

static Str note_changelog_source(const NoteApp *app) {
    if (app && app->updater.changelog[0] != 0) {
        return str_from_cstr(app->updater.changelog);
    }
    return str_make(kNoteBundledChangelog, kNoteBundledChangelogLen);
}

static Rect note_changelog_calc_rect(i32 win_w, i32 win_h, f32 z) {
    i32 avail_w = win_w - POP_EDGE_PAD;
    i32 avail_h = win_h - POP_EDGE_PAD;
    i32 pw = note_pop_fit_dim(z, CLPOP_W_DP, CLPOP_MIN_W, avail_w);
    i32 ph = note_pop_fit_dim(z, CLPOP_H_DP, CLPOP_MIN_H, avail_h);
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static i32 note_changelog_measure_max_scroll(NoteApp *app, Rect box_r, f32 z, i32 *out_view_h) {
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 box_pad = ui_sc(z, UPOP_BOX_PAD_DP, UPOP_BOX_PAD_MIN);
    i32 sbar_w = ui_sc(z, UPOP_SBAR_W_DP, UPOP_SBAR_MIN_W);
    Rect inner = rect_pad(box_r, box_pad);
    if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
    if (inner.h < 1) inner.h = 1;
    if (out_view_h) *out_view_h = inner.h;
    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, UPOP_WRAP_SEG_CAP);
    if (!segs) return 0;
    Str cl = note_changelog_source(app);
    const ThemePalette *th = note_app_theme(app);
    i32 ch = note_updater_changelog_layout(0, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                           inner, 0, 0, segs, UPOP_WRAP_SEG_CAP);
    if (ch > inner.h) {
        (void)rect_cut_right(&inner, sbar_w + 2);
        if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
        ch = note_updater_changelog_layout(0, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                           inner, 0, 0, segs, UPOP_WRAP_SEG_CAP);
    }
    return i32_max(0, ch - inner.h);
}

static void note_draw_changelog_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 pad = ui_sc(z, HPOP_PAD_DP, HPOP_PAD_MIN);
    i32 box_pad = ui_sc(z, UPOP_BOX_PAD_DP, UPOP_BOX_PAD_MIN);
    i32 sbar_w = ui_sc(z, UPOP_SBAR_W_DP, UPOP_SBAR_MIN_W);

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(puf, th, &hdr_r)) {
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, STR("Check for Updates"), f11, 1, HPOP_TITLE_MIN_W)) {
        note_app_toggle_popover(app, POP_UPDATER);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }
    Str raw_title = str_fmt(&app->frame, "NoteDesk Changelog \xE2\x80\x94 v%s", NOTE_VERSION_STR);
    note_pop_hdr_title(app, c, th, hdr_r, z, f13, raw_title);

    Rect box_r = rect_pad(client, pad);
    if (box_r.h < UPOP_BOX_EMPTY_MIN) box_r.h = UPOP_BOX_EMPTY_MIN;
    draw_rect_fill(c, box_r, th->input_bg);
    draw_rect_outline(c, box_r, th->bar_border, 1);

    Str cl = note_changelog_source(app);
    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, UPOP_WRAP_SEG_CAP);
    Rect inner = rect_pad(box_r, box_pad);
    if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
    if (inner.h < 1) inner.h = 1;

    i32 content_h = note_updater_changelog_layout(c, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                                  inner, 0, 0, segs, UPOP_WRAP_SEG_CAP);
    b32 need_sb = (content_h > inner.h) ? 1 : 0;
    if (need_sb) {
        (void)rect_cut_right(&inner, sbar_w + 2);
        if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
        content_h = note_updater_changelog_layout(c, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                                  inner, 0, 0, segs, UPOP_WRAP_SEG_CAP);
    }

    f32 max_s = f32_max(0.0f, (f32)(content_h - inner.h));
    if (puf->allow_input && f32_abs(inp->scroll_y) > POP_EPS_TINY &&
        ui_region_contains(box_r, inp->mouse_x, inp->mouse_y)) {
        f32 step = inp->scroll_y * UPOP_WHEEL_STEP * ui->f.scale * note_effective_scroll_speed(app);
        f32 next_t = f32_clamp(0.0f, app->changelog_scroll.target_y + step, max_s);
        if (next_t == app->changelog_scroll.target_y &&
            ((next_t <= 0.0f && step < 0.0f) || (next_t >= max_s && step > 0.0f))) {
            app->changelog_scroll.vel_y = 0.0f;
        }
        app->changelog_scroll.target_y = next_t;
    }
    if (smooth_scroll_step(&app->changelog_scroll, max_s, ui->f.dt, app->scroll_smooth)) {
        app->animating = 1;
    }

    i32 sc_px = (i32)(app->changelog_scroll.cur_y + 0.5f);
    canvas_push_clip(c, inner);
    (void)note_updater_changelog_layout(c, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                        inner, sc_px, 1, segs, UPOP_WRAP_SEG_CAP);
    canvas_pop_clip(c);
    if (need_sb) {
        Rect sbr = rect_get_right(rect_pad(box_r, 1), sbar_w);
        ui_scrollbar(puf, sbr, (f32)content_h, (f32)inner.h, &app->changelog_scroll);
    }
    canvas_pop_clip(c);
}

/* ---- Full Keyboard Navigation Across All Popovers ---- */

static b32 note_handle_settings_sub_keys(NoteApp *app, const OS_Input *inp, f64 now_sec,
                                         b32 *out_redraw) {
    if (app->settings_sub_open == SETTINGS_SUB_FONT ||
        app->settings_sub_open == SETTINGS_SUB_CODE_FONT) {
        if (inp->text_len > 0) return 0;
        return note_settings_font_kbd_step(app, inp, now_sec, out_redraw);
    }

    i32 count = 0;
    if (app->settings_sub_open == SETTINGS_SUB_THEME) count = THEME_COUNT;
    else if (app->settings_sub_open == SETTINGS_SUB_MARGIN) count = NOTE_MARGIN_COUNT;
    else if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER) count = OS_FONT_RENDER_COUNT;
    else return 0;

    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            i32 delta = (k == OS_KEY_DOWN) ? 1 : -1;
            app->pop_kbd_idx = note_pop_step_kbd_idx(app->pop_kbd_idx, delta, count);
            if (app->pop_kbd_idx >= 0) {
                if (app->settings_sub_open == SETTINGS_SUB_THEME &&
                    app->preview_kind == PREVIEW_THEME) {
                    app->theme_id = (ThemeId)app->pop_kbd_idx;
                } else if (app->settings_sub_open == SETTINGS_SUB_MARGIN &&
                           app->preview_kind == PREVIEW_MARGIN) {
                    note_app_apply_margin_live(app, (NoteMarginMode)app->pop_kbd_idx);
                } else if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER &&
                           app->preview_kind == PREVIEW_FONT_RENDER) {
                    note_app_apply_font_render_live(app, (OS_FontRenderMode)app->pop_kbd_idx);
                }
            }
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
            if (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count) {
                if (app->settings_sub_open == SETTINGS_SUB_THEME) {
                    note_app_set_theme(app, (ThemeId)app->pop_kbd_idx);
                } else if (app->settings_sub_open == SETTINGS_SUB_MARGIN) {
                    note_app_set_margin(app, (NoteMarginMode)app->pop_kbd_idx);
                } else if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER) {
                    note_app_set_font_render(app, (OS_FontRenderMode)app->pop_kbd_idx);
                }
                app->preview_kind = PREVIEW_NONE;
                app->settings_sub_open = SETTINGS_SUB_NONE;
                app->pop_pinned = 0;
                app->pop_kbd_idx = IDX_NONE;
                if (out_redraw) *out_redraw = 1;
            }
            consumed = 1;
        }
    }
    return consumed;
}

static i32 note_pop_kbd_count(const NoteApp *app) {
    if (app->popover == POP_EOL) return NOTE_EOL_COUNT;
    if (app->popover == POP_LANG) return 1 + SYN_LANG_COUNT;
    if (app->popover == POP_TOOLS) return note_cmd_count_flag(CMD_F_TOOLS);
    if (app->popover == POP_RECENT) return app->recent_count;
    if (app->popover == POP_CONTEXT) return note_ctx_item_count(app);
    if (app->popover == POP_INDENT) return IND_OPT_COUNT;
    return 0;
}

static void note_pop_kbd_autoscroll(NoteApp *app, const OS_Input *inp, i32 count) {
    f32 z = note_app_effective_scale(app);
    i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);

    if (app->popover == POP_LANG) {
        i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
        i32 max_h = note_pop_fit_dim(z, POP_LANG_H_DP, POP_LANG_MIN_H,
                                     win_h - app->anchors.status_h - POP_EDGE_PAD);
        i32 want_h = count * row_h + pad * 2;
        i32 view_h = i32_max(row_h, i32_min(want_h, max_h) - pad * 2);
        note_pop_scroll_to_idx(&app->lang_pop_scroll, app->pop_kbd_idx, count,
                               row_h, view_h, app->scroll_smooth);
    } else if (app->popover == POP_RECENT) {
        i32 lpad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
        i32 hdr_h = note_pop_hdr_height(z);
        i32 nav_bot = app->anchors.tabs_h + app->anchors.tool_h;
        i32 pop_top = i32_max(0, nav_bot - 1);
        i32 avail_h = i32_max(1, win_h - pop_top);
        i32 max_h = i32_min(avail_h, note_pop_fit_dim(z, POP_RECENT_H_DP, POP_RECENT_MIN_H,
                                                      avail_h - POP_EDGE_PAD));
        i32 want_h = 2 + hdr_h + 1 + lpad * 2 + i32_max(1, count) * row_h;
        i32 view_h = i32_max(row_h, i32_min(want_h, max_h) - 2 - hdr_h - 1 - lpad * 2);
        note_pop_scroll_to_idx(&app->recent_pop_scroll, app->pop_kbd_idx, count,
                               row_h, view_h, app->scroll_smooth);
    }
}

static void note_pop_kbd_commit(NoteApp *app, f64 now_sec) {
    i32 idx = app->pop_kbd_idx;
    if (idx < 0) return;
    if (app->popover == POP_EOL) note_exec_eol_action(app, idx, now_sec);
    else if (app->popover == POP_LANG) note_exec_lang_action(app, idx);
    else if (app->popover == POP_TOOLS) {
        const NoteCmdDef *cmd = note_cmd_nth_flag(CMD_F_TOOLS, idx);
        if (cmd) (void)note_cmd_exec(app, cmd->id, now_sec);
    } else if (app->popover == POP_RECENT) note_exec_recent_action(app, idx);
    else if (app->popover == POP_CONTEXT) note_exec_context_action(app, idx, now_sec);
    else if (app->popover == POP_INDENT) note_exec_indent_action(app, idx, now_sec);
}

b32 note_handle_popover_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || app->popover == POP_NONE || inp->key_count <= 0) return 0;

    if (app->popover == POP_PALETTE) {
        return note_palette_handle_keys(app, inp, now_sec, out_redraw);
    }

    if (app->popover == POP_CONFIRM_CLOSE) {
        b32 consumed = 0;
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_RETURN || k == OS_KEY_S) {
                note_exec_confirm_close(app, 1);
                if (out_redraw) *out_redraw = 1;
                consumed = 1;
                break;
            } else if (k == OS_KEY_D) {
                note_exec_confirm_close(app, 0);
                if (out_redraw) *out_redraw = 1;
                consumed = 1;
                break;
            } else if (k == OS_KEY_ESCAPE) {
                note_app_close_popover(app, 0);
                if (out_redraw) *out_redraw = 1;
                consumed = 1;
                break;
            }
        }
        return consumed;
    }

    if (app->popover == POP_HELP) {
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_ESCAPE || k == OS_KEY_F1 || k == OS_KEY_RETURN) {
                note_app_close_popover(app, 0);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
        }
        return 0;
    }

    if (app->popover == POP_CHANGELOG) {
        f32 z = note_app_effective_scale(app);
        i32 win_w = (inp->win_w > 0) ? inp->win_w : app->tw.default_win_w;
        i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
        Rect pop_r = note_changelog_calc_rect(win_w, win_h, z);
        i32 pad = ui_sc(z, HPOP_PAD_DP, HPOP_PAD_MIN);
        i32 hdr_h = note_pop_hdr_height(z);
        Rect client = rect_pad(pop_r, 1);
        (void)rect_cut_top(&client, hdr_h + 1);
        Rect box_r = rect_pad(client, pad);
        if (box_r.h < UPOP_BOX_EMPTY_MIN) box_r.h = UPOP_BOX_EMPTY_MIN;
        i32 view_h = box_r.h;
        f32 max_s = (f32)note_changelog_measure_max_scroll(app, box_r, z, &view_h);
        f32 step = (f32)ui_sc(z, CLPOP_KEY_STEP_DP, HPOP_ROW_H_MIN);
        f32 page = f32_max(step, (f32)view_h - step);
        b32 consumed = 0;
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_ESCAPE || k == OS_KEY_RETURN) {
                note_app_close_popover(app, 0);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if (k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP ||
                k == OS_KEY_PAGE_DOWN || k == OS_KEY_HOME || k == OS_KEY_END) {
                f32 tgt = app->changelog_scroll.target_y;
                if (k == OS_KEY_UP)             tgt -= step;
                else if (k == OS_KEY_DOWN)      tgt += step;
                else if (k == OS_KEY_PAGE_UP)   tgt -= page;
                else if (k == OS_KEY_PAGE_DOWN) tgt += page;
                else if (k == OS_KEY_HOME)      tgt = 0.0f;
                else                            tgt = max_s;
                smooth_scroll_jump(&app->changelog_scroll, tgt, max_s, app->scroll_smooth);
                if (out_redraw) *out_redraw = 1;
                consumed = 1;
            }
        }
        return consumed;
    }

    if (app->popover == POP_SETTINGS) {
        return note_handle_settings_sub_keys(app, inp, now_sec, out_redraw);
    }

    i32 count = note_pop_kbd_count(app);
    if (count <= 0) return 0;

    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            i32 delta = (k == OS_KEY_DOWN) ? 1 : -1;
            app->pop_kbd_idx = note_pop_step_kbd_idx(app->pop_kbd_idx, delta, count);
            note_pop_kbd_autoscroll(app, inp, count);
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
            if (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count) {
                note_pop_kbd_commit(app, now_sec);
                if (out_redraw) *out_redraw = 1;
            }
            consumed = 1;
            break;
        }
    }
    return consumed;
}
