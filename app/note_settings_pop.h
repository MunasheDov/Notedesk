#pragma once

/*
 * app/note_settings_pop.h — NoteDesk Settings Popover, Diagnostics & Live Submenus (Pure C11).
 * Included by app/note_popovers.c. Zero libc, zero OS headers, Win64 stack safe.
 */

#include "gen/settings_meta.h"

enum {
    SPOP_ROW_MIN_H = 18, SPOP_DD_MIN_W = 112, SPOP_STEP_BTN_MIN = 22, SPOP_SEG_BTN_MIN = 26,
    SPOP_GAP_MIN = 3, SPOP_PCT_ROUND = 100, SPOP_THEME_MIN_W = 100, SPOP_FONT_MIN_W = 190,
    SPOP_FONT_MIN_H = 170, SPOP_FONT_MIN_CL = 110, SPOP_MENU_ROW_MIN = 16, SPOP_APPEAR_ROWS = 8,
    SPOP_EDITOR_CHKS = 15, SPOP_VIEW_CHKS = 2, SPOP_TAB_OPTS = 3, SPOP_RESET_BTN_MIN = 48,
    SPOP_BTN_TEXT_PAD = 10, SPOP_CLAMP_MARGIN = 6, SPOP_EDGE_PAD = 12, SPOP_CHEV_MIN = 7,
    SPOP_CHEV_PAD_MIN = 4, SPOP_CHEV_GAP = 2, SPOP_TAB_W_2 = 2, SPOP_TAB_W_4 = 4, SPOP_TAB_W_8 = 8,
    SPOP_FONT_FOOT_MIN = 16, POP_SET_CHK_MIN_H = 14, POP_SET_CHK_STEP_MIN = 16, POP_SET_DIV_MIN = 5,
    SPOP_SUB_SPEC_COUNT = 3, SPOP_THEME_LIST_CAP = 36, SPOP_REV_BTN_MIN = 14, SPOP_JUMP_BG_A = 34,
    SPOP_DIAG_BG_A = 28, SPOP_DIAG_ERR_CAP = 1024, SPOP_DIAG_MAX_LINES = 4, SPOP_DIAG_LINE_MIN = 15,
    SPOP_PILL_MIN_H = 20, SPOP_CHK_BOX_EXTRA = 30, SPOP_DIAG_BTN_MIN_W = 84, SPOP_FOOT_ROWS = 2, SPOP_LANG_MIN_W = 210,
};
static const f32 SPOP_ROW_H_DP = 20.0f, SPOP_ROW_STEP_DP = 23.0f, SPOP_DD_W_DP = 144.0f, SPOP_FONT_W_DP = 236.0f;
static const f32 SPOP_FONT_H_DP = 260.0f, SPOP_FONT_FOOT_DP = 20.0f, SPOP_STEP_BTN_DP = 25.0f, SPOP_GAP_DP = 4.0f;
static const f32 SPOP_HALF_ROUND = 0.5f, SPOP_RESET_BTN_DP = 56.0f, SPOP_SUB_W_DP = 148.0f, SPOP_MENU_ROW_DP = 22.0f;
static const f32 POP_SET_CHK_H_DP = 17.0f, POP_SET_CHK_STEP_DP = 19.0f, POP_SET_DIV_DP = 7.0f, SPOP_CHEV_DP = 9.0f;
static const f32 SPOP_CHEV_PAD_DP = 5.0f, SPOP_PILL_H_DP = 22.0f, SPOP_DIAG_LINE_DP = 17.0f, SPOP_LANG_W_DP = 256.0f;
static const f64 SPOP_FONT_DEBOUNCE = 0.09;

static ScrollState g_settings_scroll;
static u64 g_settings_jump_scrolled_hash;

static const char *const kNoteFontRenderLabels[OS_FONT_RENDER_COUNT] = {
    "Auto", "Subpixel RGB", "Subpixel BGR", "Grayscale",
};
static const char *const kNoteMarginLabels[NOTE_MARGIN_COUNT] = {
    "Off", "Auto (10 in / 25 cm)", "Compact (7.5 in / 19 cm)", "Balanced (9.5 in / 24 cm)", "Wide (12 in / 30 cm)", "Custom",
};

typedef struct { SettingsSubKind sub; PreviewKind pv; i32 count; b32 use_md_font; const char *const *labels; } SettingsSubSpec;
static SettingsSubSpec g_theme_sub_spec = { SETTINGS_SUB_THEME, PREVIEW_THEME, THEME_COUNT, 1, 0 };
static const SettingsSubSpec kSettingsSubSpecs[SPOP_SUB_SPEC_COUNT] = {
    { SETTINGS_SUB_THEME,       PREVIEW_THEME,       THEME_COUNT,          1, 0 },
    { SETTINGS_SUB_FONT_RENDER, PREVIEW_FONT_RENDER, OS_FONT_RENDER_COUNT, 0, kNoteFontRenderLabels },
    { SETTINGS_SUB_MARGIN,      PREVIEW_MARGIN,      NOTE_MARGIN_COUNT,    0, kNoteMarginLabels },
};

static const SettingsSubSpec *note_settings_sub_spec(SettingsSubKind kind) {
    if (kind == SETTINGS_SUB_THEME) return &g_theme_sub_spec;
    for (i32 i = 0; i < SPOP_SUB_SPEC_COUNT; ++i) if (kSettingsSubSpecs[i].sub == kind) return &kSettingsSubSpecs[i];
    return 0;
}
static i32 note_settings_sub_count(const NoteApp *app, const SettingsSubSpec *sp) {
    if (!sp) return 0;
    if (sp->sub == SETTINGS_SUB_THEME) {
        g_theme_sub_spec.count = i32_min(note_theme_total_count(app), SPOP_THEME_LIST_CAP);
        return g_theme_sub_spec.count;
    }
    return sp->count;
}
static const char *const *note_settings_sub_labels(const NoteApp *app, const SettingsSubSpec *sp,
                                                   const char **theme_buf, i32 *out_count) {
    i32 n = note_settings_sub_count(app, sp);
    if (out_count) *out_count = n;
    for (i32 i = 0; i < n; ++i) {
        const ThemePalette *th = sp->labels ? 0 : note_theme_at(app, i);
        const char *raw = sp->labels ? sp->labels[i] : ((th && th->label) ? th->label : "");
        theme_buf[i] = note_tr_c(app, raw);
    }
    return theme_buf;
}
static void note_settings_sub_get_state(const NoteApp *app, SettingsSubKind kind, i32 *out_cur, i32 *out_orig) {
    if (kind == SETTINGS_SUB_THEME) {
        *out_cur = note_theme_active_idx(app);
        *out_orig = (i32)app->preview_orig_theme;
    } else if (kind == SETTINGS_SUB_FONT_RENDER) {
        *out_cur = (i32)app->font_render_mode;
        *out_orig = (i32)app->preview_orig_font_render;
    } else {
        *out_cur = (i32)app->wide_margin;
        *out_orig = (i32)app->preview_orig_margin;
    }
}
static void note_settings_sub_apply(NoteApp *app, SettingsSubKind kind, i32 val, b32 commit, const ThemePalette **io_th) {
    if (kind == SETTINGS_SUB_THEME) {
        if (commit) note_app_set_theme_idx(app, val);
        else note_app_apply_theme_idx_live(app, val);
        if (io_th) *io_th = note_app_theme(app);
    } else if (kind == SETTINGS_SUB_FONT_RENDER) {
        if (commit) note_app_set_font_render(app, (OS_FontRenderMode)val);
        else note_app_apply_font_render_live(app, (OS_FontRenderMode)val);
    } else if (kind == SETTINGS_SUB_MARGIN) {
        if (commit) {
            note_app_set_margin(app, (NoteMarginMode)val);
            note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_MARGIN);
        } else note_app_apply_margin_live(app, (NoteMarginMode)val);
    }
}
static void note_settings_sub_close(NoteApp *app) {
    app->preview_kind = PREVIEW_NONE;
    app->settings_sub_open = SETTINGS_SUB_NONE;
    app->pop_pinned = 0;
    app->pop_kbd_idx = IDX_NONE;
    if (app->focus == FOCUS_FONT_SEARCH || app->focus == FOCUS_LANG_SEARCH) app->focus = FOCUS_EDITOR;
}

typedef struct {
    Rect hdr, lg_lbl, lg_dd, th_lbl, th_dd, fn_lbl, fn_dd, cfn_lbl, cfn_dd;
    Rect fsz_lbl, fsz_minus, fsz_mid, fsz_plus, fr_lbl, fr_dd;
    Rect zm_lbl, zm_minus, zm_mid, zm_plus, mg_lbl, mg_dd;
} NoteSettingsAppearLayout;

static void note_settings_sub_save_orig(NoteApp *app, SettingsSubKind kind) {
    if (kind == SETTINGS_SUB_THEME) app->preview_orig_theme = (ThemeId)note_theme_active_idx(app);
    else if (kind == SETTINGS_SUB_FONT_RENDER) app->preview_orig_font_render = app->font_render_mode;
    else if (kind == SETTINGS_SUB_MARGIN) app->preview_orig_margin = app->wide_margin;
}
static void note_settings_cut_dd_row(Rect *body, i32 step_h, i32 row_h, i32 dd_w, Rect *out_lbl, Rect *out_dd) {
    *out_lbl = rect_get_top(rect_cut_top(body, step_h), row_h);
    *out_dd = rect_cut_right(out_lbl, dd_w);
}
static void note_settings_cut_stepper(Rect *row, i32 ctrl_w, i32 btn_w, i32 gap_s,
                                      Rect *out_minus, Rect *out_mid, Rect *out_plus) {
    Rect ctrl = rect_cut_right(row, ctrl_w);
    *out_minus = rect_cut_left(&ctrl, btn_w);
    (void)rect_cut_left(&ctrl, gap_s);
    *out_plus = rect_cut_right(&ctrl, btn_w);
    (void)rect_cut_right(&ctrl, gap_s);
    *out_mid = ctrl;
}
static NoteSettingsAppearLayout note_settings_cut_appear(Rect *body, f32 z) {
    i32 hdr_s = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN), row_h = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H);
    i32 row_s = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H), dd_w = ui_sc(z, SPOP_DD_W_DP, SPOP_DD_MIN_W);
    i32 btn_w = ui_sc(z, SPOP_STEP_BTN_DP, SPOP_STEP_BTN_MIN), gap_s = ui_sc(z, SPOP_GAP_DP, SPOP_GAP_MIN);
    NoteSettingsAppearLayout lay = {0};
    lay.hdr = rect_cut_top(body, hdr_s);
    note_settings_cut_dd_row(body, row_s, row_h, dd_w, &lay.lg_lbl, &lay.lg_dd);
    note_settings_cut_dd_row(body, row_s, row_h, dd_w, &lay.th_lbl, &lay.th_dd);
    note_settings_cut_dd_row(body, row_s, row_h, dd_w, &lay.fn_lbl, &lay.fn_dd);
    note_settings_cut_dd_row(body, row_s, row_h, dd_w, &lay.cfn_lbl, &lay.cfn_dd);
    lay.fsz_lbl = rect_get_top(rect_cut_top(body, row_s), row_h);
    note_settings_cut_stepper(&lay.fsz_lbl, dd_w, btn_w, gap_s, &lay.fsz_minus, &lay.fsz_mid, &lay.fsz_plus);
    note_settings_cut_dd_row(body, row_s, row_h, dd_w, &lay.fr_lbl, &lay.fr_dd);
    lay.zm_lbl = rect_get_top(rect_cut_top(body, row_s), row_h);
    note_settings_cut_stepper(&lay.zm_lbl, dd_w, btn_w, gap_s, &lay.zm_minus, &lay.zm_mid, &lay.zm_plus);
    note_settings_cut_dd_row(body, row_s, row_h, dd_w, &lay.mg_lbl, &lay.mg_dd);
    return lay;
}
static b32 note_settings_is_font_sub(SettingsSubKind kind) { return kind == SETTINGS_SUB_FONT || kind == SETTINGS_SUB_CODE_FONT; }
static b32 note_settings_is_font_preview(PreviewKind kind) { return kind == PREVIEW_FONT || kind == PREVIEW_CODE_FONT; }
static void note_settings_clear_font_debounce(NoteApp *app) {
    if (!app) return;
    app->font_preview_due_sec = 0.0;
    app->font_preview_pending[0] = 0;
}
static void note_settings_schedule_font_preview(NoteApp *app, const char *family, f64 now_sec) {
    if (!app || !family || !family[0]) return;
    const char *cur = (app->preview_kind == PREVIEW_CODE_FONT) ? app->code_font : app->editor_font;
    if (cstr_eq(family, cur)) {
        note_settings_clear_font_debounce(app);
        return;
    }
    if (app->font_preview_due_sec > 0.0 && cstr_eq(app->font_preview_pending, family)) {
        app->animating = 1;
        return;
    }
    cstr_copy_cstr(app->font_preview_pending, (isize)sizeof(app->font_preview_pending), family);
    app->font_preview_due_sec = now_sec + SPOP_FONT_DEBOUNCE;
    app->animating = 1;
}
static void note_settings_revert_preview(NoteApp *app, const ThemePalette **io_th) {
    if (!app) return;
    note_settings_clear_font_debounce(app);
    if (app->preview_kind == PREVIEW_THEME) {
        note_app_apply_theme_idx_live(app, (i32)app->preview_orig_theme);
        if (io_th) *io_th = note_app_theme(app);
    } else if (app->preview_kind == PREVIEW_FONT) note_app_apply_editor_font_live(app, app->preview_orig_font);
    else if (app->preview_kind == PREVIEW_CODE_FONT) note_app_apply_code_font_live(app, app->preview_orig_code_font);
    else if (app->preview_kind == PREVIEW_FONT_RENDER) note_app_apply_font_render_live(app, app->preview_orig_font_render);
    else if (app->preview_kind == PREVIEW_MARGIN) note_app_apply_margin_live(app, app->preview_orig_margin);
    else if (app->preview_kind == PREVIEW_LANG) {
        app->ui_lang_idx = app->preview_orig_lang;
        app->fast_paint.valid = 0;
    }
    app->preview_kind = PREVIEW_NONE;
}
static i32 note_font_filter_tier(const char *name, Str q) {
    if (!name || !name[0]) return -1;
    if (q.len == 0) return 0;
    Str s = str_from_cstr(name);
    if (str_eq_nocase(s, q)) return 0;
    if (str_starts_with_nocase(s, q)) return 1;
    return str_contains_nocase(s, q) ? 2 : -1;
}
static const char *note_find_matching_font_at(const NoteApp *app, i32 target_idx, i32 *out_total) {
    Str q = str_trim(textbox_str(&app->font_search_box));
    i32 max_tier = q.len > 0 ? 2 : 0, idx = 0;
    const char *found = 0;
    for (i32 tier = 0; tier <= max_tier; ++tier) {
        for (isize i = 0; i < app->font_family_count; ++i) {
            if (note_font_filter_tier(app->font_families[i].name, q) == tier) {
                if (idx == target_idx) found = app->font_families[i].name;
                idx++;
            }
        }
    }
    if (out_total) *out_total = idx;
    return found;
}
static void note_settings_commit_font(NoteApp *app, const char *family) {
    if (!app || !family || !family[0]) return;
    note_settings_clear_font_debounce(app);
    b32 is_code = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT || app->preview_kind == PREVIEW_CODE_FONT);
    if (is_code) note_app_set_code_font(app, family);
    else note_app_set_editor_font(app, family);
    note_settings_sub_close(app);
}
static b32 note_settings_font_kbd_step(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw) {
    if (!app || !inp || app->popover != POP_SETTINGS || !note_settings_is_font_sub(app->settings_sub_open)) return 0;
    i32 total = 0;
    (void)note_find_matching_font_at(app, IDX_NONE, &total);
    f32 z = note_app_effective_scale(app);
    i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
    i32 pad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN), sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
    i32 lgap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN), row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 sh = i32_min(ui_sc(z, SPOP_FONT_H_DP, SPOP_FONT_MIN_H), i32_max(SPOP_FONT_MIN_CL, win_h - SPOP_EDGE_PAD));
    i32 view_h = i32_max(row_h, sh - pad * 2 - sbox_h - lgap);
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        i32 nav = note_pop_list_nav_key(app, inp->keys[i].key, total, &app->font_pop_scroll, row_h, view_h, 0, out_needs_redraw);
        if (nav == POP_NAV_MOVED) {
            const char *fname = (total > 0) ? note_find_matching_font_at(app, app->pop_kbd_idx, 0) : 0;
            if (fname && note_settings_is_font_preview(app->preview_kind)) note_settings_schedule_font_preview(app, fname, now_sec);
            consumed = 1;
        } else if (nav == POP_NAV_COMMIT) {
            i32 target = (app->pop_kbd_idx >= 0) ? app->pop_kbd_idx : 0;
            const char *pick = note_find_matching_font_at(app, target, 0);
            if (!pick && target > 0) pick = note_find_matching_font_at(app, 0, 0);
            if (pick) {
                note_settings_commit_font(app, pick);
                if (out_needs_redraw) *out_needs_redraw = 1;
            }
            consumed = 1;
        }
    }
    return consumed;
}
static void note_settings_handle_font_search_input(NoteApp *app, const OS_Input *inp, b32 *out_needs_redraw) {
    b32 submit = 0;
    if (textbox_handle_input(&app->font_search_box, inp, &app->frame, &submit)) {
        mem_zero(&app->font_pop_scroll, sizeof(app->font_pop_scroll));
        app->pop_kbd_idx = IDX_NONE;
        if (out_needs_redraw) *out_needs_redraw = 1;
    }
    (void)submit;
    (void)note_settings_font_kbd_step(app, inp, app->last_time_sec, out_needs_redraw);
}
static Str note_settings_font_render_btn_label(const NoteApp *app, OS_FontRenderMode mode) {
    if (mode != OS_FONT_RENDER_AUTO && mode < OS_FONT_RENDER_COUNT) return note_tr_cstr(app, kNoteFontRenderLabels[mode]);
    OS_ScreenFontInfo si = os_font_screen_info();
    if (si.detected_mode == OS_FONT_RENDER_RGB) return note_tr(app, STR("Auto (RGB)"));
    if (si.detected_mode == OS_FONT_RENDER_BGR) return note_tr(app, STR("Auto (BGR)"));
    if (si.reason == OS_SCREEN_REASON_OLED)    return note_tr(app, STR("Auto (OLED)"));
    if (si.reason == OS_SCREEN_REASON_HIDPI)   return note_tr(app, STR("Auto (HiDPI)"));
    if (si.reason == OS_SCREEN_REASON_ROTATED) return note_tr(app, STR("Auto (Rot)"));
    return note_tr(app, STR("Auto (Gray)"));
}

/* ---- Height, Scrollable Layout & Submenu Rect ---- */
static i32 note_settings_content_calc_h(f32 z) {
    i32 hdr = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN), chk = ui_sc(z, POP_SET_CHK_STEP_DP, POP_SET_CHK_STEP_MIN);
    i32 spd = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN), row = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 div = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);
    return (hdr + row * SPOP_APPEAR_ROWS) + (div + hdr + chk * SPOP_EDITOR_CHKS + row + spd + row) +
           (div + hdr + chk * SPOP_VIEW_CHKS);
}
static i32 note_settings_top_bar_h(f32 z) { return ui_sc(z, SPOP_PILL_H_DP, SPOP_PILL_MIN_H) + ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN); }
static i32 note_settings_footer_h(f32 z) { return ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN) + ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H) * SPOP_FOOT_ROWS; }
static i32 note_settings_popover_calc_h_ex(f32 z, const ChromeAnchors *ca, i32 pop_top, i32 win_h) {
    return note_pop_clamp_above_status(ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN) * 2 + note_settings_top_bar_h(z) +
                                       note_settings_content_calc_h(z) + note_settings_footer_h(z), ca, pop_top, win_h, POP_SET_BOT_PAD);
}
#define note_settings_popover_calc_h(z_) note_settings_popover_calc_h_ex((z_), ca, pop_top, win_h)
static Rect note_settings_sub_rect(const NoteApp *app, Rect pop_rect, Rect bounds, f32 z, i32 c_w) {
    Rect empty = {0};
    if (!app || app->settings_sub_open == SETTINGS_SUB_NONE || app->settings_show_diag) return empty;
    i32 pad_x = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN), pad_y = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 pop_pad_s = ui_sc(z, POP_PAD_DP, POP_PAD_MIN), sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm), f13 = ui_font_px(z, app->tw.font_ui_md);

    Rect body = rect_pad_xy(pop_rect, pad_x, pad_y);
    (void)rect_cut_top(&body, note_settings_top_bar_h(z));
    (void)rect_cut_bottom(&body, note_settings_footer_h(z));
    i32 tot_h = note_settings_content_calc_h(z);
    if (tot_h > body.h + 1) (void)rect_cut_right(&body, sb_w + 2);
    Rect scroll_body = rect_make(body.x, body.y - (i32)(g_settings_scroll.cur_y + SPOP_HALF_ROUND), body.w, i32_max(body.h, tot_h));
    NoteSettingsAppearLayout lay = note_settings_cut_appear(&scroll_body, z);

    Rect anchor = {0};
    i32 sw = 0, sh = 0;
    const SettingsSubSpec *sp = note_settings_sub_spec(app->settings_sub_open);
    if (sp) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN), cnt = 0;
        const char *tbuf[SPOP_THEME_LIST_CAP];
        const char *const *lbls = note_settings_sub_labels(app, sp, tbuf, &cnt);
        anchor = (sp->sub == SETTINGS_SUB_THEME) ? lay.th_dd : ((sp->sub == SETTINGS_SUB_FONT_RENDER) ? lay.fr_dd : lay.mg_dd);
        sw = note_pop_menu_width(lbls, cnt, sp->use_md_font ? f13 : f12, pop_pad_s, z,
                                 i32_max(anchor.w, ui_sc(z, SPOP_SUB_W_DP, SPOP_THEME_MIN_W)), c_w - SPOP_EDGE_PAD, SPOP_THEME_MIN_W);
        sh = i32_min(cnt * row_h + pop_pad_s * 2, i32_max(row_h + pop_pad_s * 2, bounds.h - SPOP_EDGE_PAD));
    } else if (note_settings_is_font_sub(app->settings_sub_open)) {
        anchor = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT) ? lay.cfn_dd : lay.fn_dd;
        sw = i32_min(i32_max(anchor.w, ui_sc(z, SPOP_FONT_W_DP, SPOP_FONT_MIN_W)), i32_max(SPOP_FONT_MIN_W, c_w - SPOP_EDGE_PAD));
        sh = i32_min(ui_sc(z, SPOP_FONT_H_DP, SPOP_FONT_MIN_H), i32_max(SPOP_FONT_MIN_CL, bounds.h - SPOP_EDGE_PAD));
    } else if (app->settings_sub_open == SETTINGS_SUB_LANG) {
        anchor = lay.lg_dd;
        sw = i32_min(i32_max(anchor.w, ui_sc(z, SPOP_LANG_W_DP, SPOP_LANG_MIN_W)), i32_max(SPOP_LANG_MIN_W, c_w - SPOP_EDGE_PAD));
        sh = note_i18n_lang_sub_h(app, z, bounds.h);
    } else return empty;
    return rect_clamp_in(rect_make(anchor.x + anchor.w - sw, anchor.y + anchor.h + 2, sw, sh), bounds, SPOP_CLAMP_MARGIN);
}

static void note_draw_settings_font_submenu(NoteUi *ui, ChromeAnchors *ca, Rect sub_r, UiFrame *puf,
                                            b32 pop_allow_click, b32 in_sub) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN), sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
    i32 list_gap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN), sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ), text_pad = ui_sc(z, POP_ROW_PAD_DP, POP_ROW_PAD_MIN);

    Rect inner = rect_pad(sub_r, pad);
    NotePopSearchRes sr = note_pop_draw_search_box(ui, puf, ca, rect_cut_top(&inner, sbox_h), &app->font_search_box,
                                                   note_tr(app, STR("Search fonts\xE2\x80\xA6")), FOCUS_FONT_SEARCH, app->focus == FOCUS_FONT_SEARCH, 2, 0, &app->font_pop_scroll);
    if (sr.cleared) app->pop_kbd_idx = IDX_NONE;
    (void)rect_cut_top(&inner, list_gap);
    Rect footer_r = {0};
    if (app->font_families_loading) {
        footer_r = rect_cut_bottom(&inner, ui_sc(z, SPOP_FONT_FOOT_DP, SPOP_FONT_FOOT_MIN));
        (void)rect_cut_bottom(&inner, list_gap);
    }
    Rect list_sb = rect_cut_right(&inner, sb_w);
    (void)rect_cut_right(&inner, 2);
    Rect list_r = inner;
    if (list_r.w < 1 || list_r.h < 1) return;
    Str q = str_trim(textbox_str(&app->font_search_box));
    i32 max_tier = q.len > 0 ? 2 : 0;
    i8 *tiers = (app->font_family_count > 0) ? arena_push_raw(&app->frame, i8, app->font_family_count) : 0;
    isize match_cnt = 0;
    for (isize i = 0; i < app->font_family_count; ++i) {
        i8 t = (i8)note_font_filter_tier(app->font_families[i].name, q);
        if (tiers) tiers[i] = t;
        if (t >= 0) match_cnt++;
    }
    f32 tot_h = (f32)(match_cnt * row_h);
    note_pop_step_scroll(ui, list_r, tot_h, &app->font_pop_scroll);
    b32 is_code = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT);
    PreviewKind want_pv = is_code ? PREVIEW_CODE_FONT : PREVIEW_FONT;
    const char *cur_font = is_code ? app->code_font : app->editor_font;
    const char *orig_buf = is_code ? app->preview_orig_code_font : app->preview_orig_font;
    b32 any_row_hot = ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);
    const char *orig_name = (app->preview_kind == want_pv && orig_buf[0]) ? orig_buf : cur_font;
    const char *hovered_name = 0, *clicked_name = 0;
    UiFrame list_f = *puf;
    list_f.allow_input = pop_allow_click && any_row_hot;
    canvas_push_clip(c, list_r);
    if (match_cnt == 0) draw_text(c, OS_FONT_REGULAR, f12, list_r.x + text_pad, list_r.y + (row_h - fm12.line_height) / 2, note_tr(app, STR("No matching fonts")), th->muted_text);
    i32 draw_i = 0;
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->font_pop_scroll.cur_y, list_r.w, (i32)tot_h);
    for (i32 tier = 0; tier <= max_tier; ++tier) {
        for (isize i = 0; i < app->font_family_count; ++i) {
            if (!tiers || tiers[i] != (i8)tier) continue;
            const char *fname = app->font_families[i].name;
            Rect rr = rect_cut_top(&row_rem, row_h);
            i32 row_idx = draw_i++;
            if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
            b32 is_sel = str_eq_nocase(str_from_cstr(fname), str_from_cstr(orig_name));
            b32 row_sel = (app->pop_kbd_idx >= 0) ? (app->pop_kbd_idx == row_idx) : is_sel;
            if (app->pop_kbd_idx < 0 && q.len > 0 && row_idx == 0 && !any_row_hot && !is_sel) draw_rect_fill(c, rr, th->hover_bg);
            UiBtnResult rres = ui_list_row(&list_f, rr, str_from_cstr(fname), STR_EMPTY, f12, row_sel, pop_allow_click);
            if (rres.hovered) hovered_name = fname;
            if (rres.clicked) clicked_name = fname;
        }
    }
    canvas_pop_clip(c);
    ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->font_pop_scroll);
    if (app->font_families_loading && footer_r.h > 0) {
        i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
        draw_rect_fill(c, rect_get_top(footer_r, 1), th->bar_border);
        canvas_push_clip(c, footer_r);
        draw_text(c, OS_FONT_REGULAR, f11, footer_r.x + text_pad, footer_r.y + (footer_r.h - os_font_metrics(OS_FONT_REGULAR, f11).line_height) / 2, note_tr(app, STR("Loading system fonts\xE2\x80\xA6")), th->muted_text);
        canvas_pop_clip(c);
    }
    if (clicked_name) {
        note_settings_commit_font(app, clicked_name);
        *ui->f.needs_redraw = 1;
    } else if (app->preview_kind == want_pv) {
        if (hovered_name && !ui_wheel_has_y(ui->f.inp) && f32_abs(app->font_pop_scroll.vel_y) < 1.0f) note_settings_schedule_font_preview(app, hovered_name, ui->now_sec);
        else if (!in_sub && app->pop_kbd_idx < 0) {
            note_settings_clear_font_debounce(app);
            if (orig_buf[0] && !cstr_eq(orig_buf, cur_font)) {
                if (is_code) note_app_apply_code_font_live(app, orig_buf);
                else note_app_apply_editor_font_live(app, orig_buf);
                *ui->f.needs_redraw = 1;
            }
        }
        note_app_tick_font_preview(app, ui->now_sec);
        if (app->font_preview_due_sec > 0.0) app->animating = 1;
    }
}
static i32 note_settings_sub_want_idx(i32 hov, i32 kbd, i32 count, b32 in_sub, i32 cur, i32 orig) {
    if (hov >= 0 && hov < count) return hov;
    if (kbd >= 0 && kbd < count) return kbd;
    return in_sub ? cur : orig;
}
static void note_draw_settings_submenu(NoteUi *ui, ChromeAnchors *ca, Rect sub_r, UiFrame *puf, b32 pop_allow_click, b32 in_sub) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm), f13 = ui_font_px(z, app->tw.font_ui_md), pop_pad_s = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 1);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("settings_sub"), sub_r, UI_WF_NONE);
    draw_soft_shadow(c, sub_r, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, sub_r, th->bar_bg);
    draw_rect_outline(c, sub_r, th->bar_border, 1);

    const SettingsSubSpec *sp = note_settings_sub_spec(app->settings_sub_open);
    if (app->settings_sub_open == SETTINGS_SUB_LANG) {
        note_i18n_draw_lang_submenu(ui, ca, sub_r, puf, pop_allow_click, in_sub);
    } else if (note_settings_is_font_sub(app->settings_sub_open)) {
        note_draw_settings_font_submenu(ui, ca, sub_r, puf, pop_allow_click, in_sub);
    } else if (sp) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN), cnt = 0, cur_val = 0, orig_val = 0;
        const char *tbuf[SPOP_THEME_LIST_CAP];
        const char *const *lbls = note_settings_sub_labels(app, sp, tbuf, &cnt);
        note_settings_sub_get_state(app, sp->sub, &cur_val, &orig_val);
        i32 orig_idx = (app->preview_kind == sp->pv) ? orig_val : cur_val;
        i32 hi_idx = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < cnt) ? app->pop_kbd_idx : orig_idx;
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, row_h, sp->use_md_font ? f13 : f12, lbls, cnt, hi_idx, pop_allow_click);
        if (app->preview_kind == sp->pv) {
            i32 want = note_settings_sub_want_idx(mr.hovered_idx, app->pop_kbd_idx, cnt, in_sub, cur_val, orig_val);
            if (want != cur_val) {
                note_settings_sub_apply(app, sp->sub, want, 0, &ui->th);
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            note_settings_sub_apply(app, sp->sub, mr.clicked_idx, 1, &ui->th);
            note_settings_sub_close(app);
            *ui->f.needs_redraw = 1;
        }
    }
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
}

/* ---- Row Helpers, Jump Highlight & Diagnostics Panel ---- */

static inline b32 note_settings_row_vis(Rect r, Rect vis) { return (r.y + r.h > vis.y && r.y < vis.y + vis.h) ? 1 : 0; }
static void note_settings_jump_hi(NoteUi *ui, NoteSettingId sid, Rect full_row) {
    if (!ui->app->settings_jump_key[0]) return;
    const char *skey = (sid < (NoteSettingId)NOTE_SETTINGS_META_COUNT) ? note_set_str(kNoteSettingsMeta[sid].key_off) : "language";
    if (!str_eq_nocase(str_from_cstr(ui->app->settings_jump_key), str_from_cstr(skey))) return;
    Color ac = ui->th->accent_bg;
    draw_rect_fill(ui->f.c, full_row, rgba(ac.r, ac.g, ac.b, SPOP_JUMP_BG_A));
    draw_rect_outline(ui->f.c, full_row, ac, 1);
}
static i32 note_settings_jump_target_y(const NoteApp *app, f32 z) {
    if (!app || !app->settings_jump_key[0]) return IDX_NONE;
    Str k = str_from_cstr(app->settings_jump_key);
    i32 hdr = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN), chk = ui_sc(z, POP_SET_CHK_STEP_DP, POP_SET_CHK_STEP_MIN);
    i32 row = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H), div = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);
    i32 spd = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN), y = hdr;
    if (str_eq_nocase(k, STR("language"))) return 0;
    y += row;
    static const NoteSettingId kAppIds[SPOP_APPEAR_ROWS - 1] = {
        SET_THEME, SET_EDITOR_FONT, SET_CODE_FONT, SET_EDITOR_FONT_SIZE, SET_FONT_RENDER, SET_ZOOM, SET_WIDE_MARGIN,
    };
    for (i32 i = 0; i < SPOP_APPEAR_ROWS - 1; ++i) {
        if (str_eq_nocase(k, str_from_cstr(note_set_str(kNoteSettingsMeta[kAppIds[i]].key_off)))) return i32_max(0, y - hdr);
        y += row;
    }
    y += div + hdr;
    static const NoteSettingId kEdIds[SPOP_EDITOR_CHKS] = {
        SET_SHOW_LINE_NUMBERS, SET_CODE_LINE_NUMBERS, SET_DEFAULT_WYSIWYG, SET_WORD_WRAP, SET_SHOW_WHITESPACE,
        SET_SYNTAX_HIGHLIGHT, SET_AUTO_INDENT, SET_SMART_WRAP_SEL, SET_USE_SPACES, SET_FORMAT_ON_SAVE,
        SET_SPELL_CHECK, SET_SCROLL_SMOOTH, SET_CLASSIC_MENUS, SET_RESTORE_SESSION, SET_AGENT_IPC,
    };
    for (i32 i = 0; i < SPOP_EDITOR_CHKS; ++i) {
        if (str_eq_nocase(k, str_from_cstr(note_set_str(kNoteSettingsMeta[kEdIds[i]].key_off)))) return i32_max(0, y - row);
        y += chk;
    }
    if (str_eq_nocase(k, str_from_cstr(note_set_str(kNoteSettingsMeta[SET_TAB_WIDTH].key_off)))) return i32_max(0, y - row);
    y += row;
    if (str_eq_nocase(k, str_from_cstr(note_set_str(kNoteSettingsMeta[SET_SCROLL_SPEED].key_off)))) return i32_max(0, y - row);
    y += spd + row + div + hdr;
    if (str_eq_nocase(k, str_from_cstr(note_set_str(kNoteSettingsMeta[SET_SHOW_MINIMAP].key_off)))) return i32_max(0, y - row);
    y += chk;
    return str_eq_nocase(k, str_from_cstr(note_set_str(kNoteSettingsMeta[SET_SHOW_DIR_BROWSER].key_off))) ? i32_max(0, y - row) : IDX_NONE;
}
static b32 note_settings_revert_btn(UiFrame *uf, Rect *row, b32 modified) {
    if (!modified || row->w < SPOP_REV_BTN_MIN * 2) return 0;
    Rect rr = rect_cut_right(row, i32_max(SPOP_REV_BTN_MIN, row->h));
    (void)rect_cut_right(row, SPOP_CHEV_GAP);
    return ui_icon_button(uf, rr, DRAW_ICON_REFRESH, 1, 0, 0, 1).clicked;
}
static b32 note_settings_chk_ex(NoteUi *ui, UiFrame *uf, Rect *body, Rect vis, i32 step_h, i32 chk_h,
                                i32 f13, NoteSettingId sid, b32 cur, b32 *io_val, b32 mark_cfg, Rect *out_r) {
    Rect r = rect_get_top(rect_cut_top(body, step_h), chk_h);
    if (out_r) *out_r = r;
    if (!note_settings_row_vis(r, vis)) return 0;
    note_settings_jump_hi(ui, sid, r);
    const NoteSettingMeta *m = &kNoteSettingsMeta[sid];
    b32 def_v = (m->def_i32 != 0) ? 1 : 0;
    b32 rev = note_settings_revert_btn(uf, &r, (cur ? 1 : 0) != def_v);
    i32 max_tw = i32_max(SPOP_MENU_ROW_MIN, r.w - ui_sc(uf->scale, (f32)SPOP_CHK_BOX_EXTRA, SPOP_CHK_BOX_EXTRA));
    Str lbl = note_pop_ellipsize(&ui->app->frame, OS_FONT_REGULAR, f13, note_tr_cstr(ui->app, note_set_str(m->lbl_off)), max_tw);
    if (!rev && !ui_checkbox(uf, r, lbl, f13, cur)) return 0;
    *io_val = rev ? def_v : !cur;
    ui->app->settings_jump_key[0] = 0;
    if (mark_cfg) note_app_mark_config_dirty(ui->app, 1, ui->now_sec);
    *ui->f.needs_redraw = 1;
    return 1;
}
static void note_draw_settings_editor_section(NoteUi *ui, ChromeAnchors *ca, UiFrame *list_f, Rect *body, Rect vis) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = list_f->scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm), f13 = ui_font_px(z, app->tw.font_ui_md), f14 = ui_font_px(z, app->tw.font_ui_lg);
    i32 set_hdr_s = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN), set_chk_h = ui_sc(z, POP_SET_CHK_H_DP, POP_SET_CHK_MIN_H);
    i32 set_chk_s = ui_sc(z, POP_SET_CHK_STEP_DP, POP_SET_CHK_STEP_MIN), set_spd_s = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_row_h = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H), set_row_s = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 set_div_s = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN), dd_w = ui_sc(z, SPOP_DD_W_DP, SPOP_DD_MIN_W);
    i32 gap_s = ui_sc(z, SPOP_GAP_DP, SPOP_GAP_MIN), lbl_dy = (set_row_h - os_font_metrics(OS_FONT_REGULAR, f12).line_height) / 2;

    Rect div1 = rect_get_top(rect_cut_top(body, set_div_s), 1);
    if (note_settings_row_vis(div1, vis)) draw_rect_fill(c, div1, th->bar_border);
    Rect ed_hdr = rect_cut_top(body, set_hdr_s);
    if (note_settings_row_vis(ed_hdr, vis)) draw_text(c, OS_FONT_BOLD, f14, ed_hdr.x, ed_hdr.y, note_tr(app, STR("Editor")), th->text);

    if (note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_SHOW_LINE_NUMBERS, app->show_line_numbers, &app->show_line_numbers, 1, 0)) {
        note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_LINE_NUMS);
    }
    (void)note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_CODE_LINE_NUMBERS, app->code_line_numbers, &app->code_line_numbers, 1, 0);
    (void)note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_DEFAULT_WYSIWYG, app->default_wysiwyg, &app->default_wysiwyg, 1, 0);
    if (note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_WORD_WRAP, app->word_wrap, &app->word_wrap, 1, 0)) {
        NoteTab *tab = note_app_active_tab(app);
        note_app_clear_file_pref_field(app, tab, FPREF_WRAP);
        if (tab) {
            tab->top_subrow = tab->scroll_x = 0;
            tab->scroll_px_off = tab->scroll_rem_px = tab->scroll_vel_px = 0.0f;
        }
    }
    if (note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_SHOW_WHITESPACE, app->show_whitespace, &app->show_whitespace, 1, 0)) {
        note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_WHITESPACE);
    }
    struct { NoteSettingId sid; b32 *val; } plain[] = {
        { SET_SYNTAX_HIGHLIGHT, &app->syntax_highlight }, { SET_AUTO_INDENT, &app->auto_indent },
        { SET_SMART_WRAP_SEL, &app->smart_wrap_selection }, { SET_USE_SPACES, &app->use_spaces },
        { SET_FORMAT_ON_SAVE, &app->format_on_save }, { SET_SPELL_CHECK, &app->spell_check },
        { SET_SCROLL_SMOOTH, &app->scroll_smooth }, { SET_CLASSIC_MENUS, &app->classic_menus },
    };
    for (isize ci = 0; ci < countof(plain); ++ci) {
        (void)note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, plain[ci].sid, *plain[ci].val, plain[ci].val, 1, 0);
    }
    b32 next_b = 0;
    if (note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_RESTORE_SESSION, app->restore_session, &next_b, 0, 0)) {
        note_app_set_restore_session(app, next_b);
    }
    Rect ai_r = {0};
    if (note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_AGENT_IPC, app->agent_ipc_enabled, &next_b, 0, &ai_r)) {
        note_app_set_agent_ipc(app, next_b);
    }
    if (list_f->allow_input && note_settings_row_vis(ai_r, vis) && ui_region_contains(ai_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y) &&
        !ui->f.inp->btn_down[OS_MBTN_LEFT] && !ui->f.inp->btn_down[OS_MBTN_RIGHT] && !ui->f.inp->btn_down[OS_MBTN_MIDDLE]) {
        note_set_hover_tooltip(app, note_tr_cstr(app, note_set_str(kNoteSettingsMeta[SET_AGENT_IPC].help_off)), ai_r.x + ai_r.w / 2, ai_r.y, 0, ui->now_sec);
        ca->hit_tooltip = 1;
    }

    Rect tw_row = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    if (note_settings_row_vis(tw_row, vis)) {
        note_settings_jump_hi(ui, SET_TAB_WIDTH, tw_row);
        Rect tw_ctrl = rect_cut_right(&tw_row, dd_w);
        i32 tw_def = kNoteSettingsMeta[SET_TAB_WIDTH].def_i32;
        if (note_settings_revert_btn(list_f, &tw_row, app->tab_width != tw_def)) {
            app->tab_width = tw_def;
            app->settings_jump_key[0] = 0;
            note_app_mark_config_dirty(app, 1, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
        Str tw_lbl = note_tr_cstr(app, note_set_str(kNoteSettingsMeta[SET_TAB_WIDTH].lbl_off));
        draw_text(c, OS_FONT_REGULAR, f12, tw_row.x, tw_row.y + lbl_dy, str_fmt(&app->frame, "%.*s:", (i32)tw_lbl.len, tw_lbl.cdata), th->muted_text);
        static const i32 kTabOpts[SPOP_TAB_OPTS] = { SPOP_TAB_W_2, SPOP_TAB_W_4, SPOP_TAB_W_8 };
        static const char *const kTabLbls[SPOP_TAB_OPTS] = { "2", "4", "8" };
        i32 seg_w = i32_max(SPOP_SEG_BTN_MIN, (tw_ctrl.w - gap_s * 2) / SPOP_TAB_OPTS);
        for (i32 i = 0; i < SPOP_TAB_OPTS; ++i) {
            Rect sr = (i == SPOP_TAB_OPTS - 1) ? tw_ctrl : rect_cut_left(&tw_ctrl, seg_w);
            if (i < SPOP_TAB_OPTS - 1) (void)rect_cut_left(&tw_ctrl, gap_s);
            b32 is_cur = (app->tab_width == kTabOpts[i]);
            if (ui_button(list_f, sr, str_from_cstr(kTabLbls[i]), f12, 1, is_cur, is_cur, 0).clicked) {
                app->tab_width = kTabOpts[i];
                app->settings_jump_key[0] = 0;
                note_app_mark_config_dirty(app, 1, ui->now_sec);
                *ui->f.needs_redraw = 1;
            }
        }
    }

    Rect spd_r = rect_cut_top(body, set_spd_s);
    f32 eff_spd = note_effective_scroll_speed(app);
    if (note_settings_row_vis(spd_r, vis)) {
        note_settings_jump_hi(ui, SET_SCROLL_SPEED, spd_r);
        Str vstr = app->scroll_override ? str_fmt(&app->frame, "%.2fx (Custom)", (f64)app->scroll_speed)
                                        : str_fmt(&app->frame, "%.2fx (OS)", (f64)eff_spd);
        Rect spd_val = rect_cut_right(&spd_r, os_text_width(OS_FONT_BOLD, f12, vstr));
        Str spd_lbl = note_tr_cstr(app, note_set_str(kNoteSettingsMeta[SET_SCROLL_SPEED].lbl_off));
        draw_text(c, OS_FONT_REGULAR, f12, spd_r.x, spd_r.y, str_fmt(&app->frame, "%.*s:", (i32)spd_lbl.len, spd_lbl.cdata), th->muted_text);
        draw_text(c, OS_FONT_BOLD, f12, spd_val.x, spd_val.y, vstr, th->text);
    }

    Rect sld_row = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    if (note_settings_row_vis(sld_row, vis)) {
        Str rst_lbl = note_tr(app, STR("Reset"));
        i32 reset_w = i32_max(ui_sc(z, SPOP_RESET_BTN_DP, SPOP_RESET_BTN_MIN), os_text_width(OS_FONT_REGULAR, f12, rst_lbl) + SPOP_BTN_TEXT_PAD * 2);
        Rect reset_r = rect_cut_right(&sld_row, reset_w);
        (void)rect_cut_right(&sld_row, gap_s);
        f32 new_spd = eff_spd;
        if (ui_slider(list_f, sld_row, eff_spd, app->tw.scroll_speed_min, app->tw.scroll_speed_max, &app->dragging_scroll_slider, &new_spd)) {
            f32 snapped = f32_floor(new_spd * POP_SPD_SNAP + SPOP_HALF_ROUND) / POP_SPD_SNAP;
            if (!app->scroll_override || f32_abs(snapped - app->scroll_speed) > POP_EPS_TINY) {
                app->scroll_override = 1;
                app->scroll_speed = snapped;
                app->settings_jump_key[0] = 0;
                note_app_mark_config_dirty(app, 1, ui->now_sec);
                *ui->f.needs_redraw = 1;
            }
        }
        if (ui_button(list_f, reset_r, rst_lbl, f12, 1, 0, 0, 0).clicked) {
            app->scroll_override = 0;
            app->scroll_speed = kNoteSettingsMeta[SET_SCROLL_SPEED].def_f32;
            app->settings_jump_key[0] = 0;
            note_app_mark_config_dirty(app, 1, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }

    Rect div2 = rect_get_top(rect_cut_top(body, set_div_s), 1);
    if (note_settings_row_vis(div2, vis)) draw_rect_fill(c, div2, th->bar_border);
    Rect vw_hdr = rect_cut_top(body, set_hdr_s);
    if (note_settings_row_vis(vw_hdr, vis)) draw_text(c, OS_FONT_BOLD, f14, vw_hdr.x, vw_hdr.y, note_tr_ctx(app, STR("menu"), STR("View")), th->text);
    (void)note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_SHOW_MINIMAP, app->show_minimap, &app->show_minimap, 1, 0);
    (void)note_settings_chk_ex(ui, list_f, body, vis, set_chk_s, set_chk_h, f13, SET_SHOW_DIR_BROWSER, app->show_dir_browser, &app->show_dir_browser, 1, 0);
}
static void note_settings_toggle_sub(NoteUi *ui, ChromeAnchors *ca, SettingsSubKind kind) {
    NoteApp *app = ui->app;
    app->pop_kbd_idx = IDX_NONE;
    if (app->settings_sub_open == kind) {
        note_settings_revert_preview(app, &ui->th);
        note_settings_sub_close(app);
        return;
    }
    note_settings_revert_preview(app, &ui->th);
    const SettingsSubSpec *sp = note_settings_sub_spec(kind);
    if (sp) {
        (void)note_settings_sub_count(app, sp);
        app->preview_kind = sp->pv;
        note_settings_sub_save_orig(app, kind);
        if (app->focus == FOCUS_FONT_SEARCH || app->focus == FOCUS_LANG_SEARCH) app->focus = FOCUS_EDITOR;
    } else if (kind == SETTINGS_SUB_LANG) {
        NoteExtUiState *ext = note_ext_ui_mut(app);
        app->preview_orig_lang = app->ui_lang_idx;
        app->preview_kind = PREVIEW_LANG;
        if (ext) {
            textbox_clear(&ext->lang_search_box);
            mem_zero(&ext->lang_sel_scroll, sizeof(ext->lang_sel_scroll));
        }
        app->focus = FOCUS_LANG_SEARCH;
        ca->textbox_clicked = 1;
    } else if (note_settings_is_font_sub(kind)) {
        b32 is_code = (kind == SETTINGS_SUB_CODE_FONT);
        const char *cur = is_code ? app->code_font : app->editor_font;
        char *orig = is_code ? app->preview_orig_code_font : app->preview_orig_font;
        note_app_ensure_font_families(app);
        cstr_copy_cstr(orig, OS_FONT_NAME_CAP, cur[0] ? cur : NOTE_DEFAULT_EDITOR_FONT);
        app->preview_kind = is_code ? PREVIEW_CODE_FONT : PREVIEW_FONT;
        textbox_clear(&app->font_search_box);
        mem_zero(&app->font_pop_scroll, sizeof(app->font_pop_scroll));
        app->focus = FOCUS_FONT_SEARCH;
        ca->textbox_clicked = 1;
    }
    app->settings_sub_open = kind;
}
static b32 note_settings_dd_row(NoteUi *ui, UiFrame *uf, ChromeAnchors *ca, Rect lbl_r, Rect dd_r, Rect vis,
                                i32 lbl_dy, i32 f12, NoteSettingId sid, Str val_lbl, SettingsSubKind kind,
                                b32 modified, b32 *io_toggled) {
    Rect full = rect_make(lbl_r.x, lbl_r.y, (dd_r.x + dd_r.w) - lbl_r.x, lbl_r.h);
    if (!note_settings_row_vis(full, vis)) return 0;
    NoteApp *app = ui->app;
    f32 z = uf->scale;
    note_settings_jump_hi(ui, sid, full);
    b32 reverted = note_settings_revert_btn(uf, &lbl_r, modified);
    Str raw_name = (sid < (NoteSettingId)NOTE_SETTINGS_META_COUNT) ? note_tr_cstr(app, note_set_str(kNoteSettingsMeta[sid].lbl_off)) : note_tr(app, STR("Language"));
    Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, str_fmt(&app->frame, "%.*s:", (i32)raw_name.len, raw_name.cdata), i32_max(1, lbl_r.w));
    draw_text(ui->f.c, OS_FONT_REGULAR, f12, lbl_r.x, lbl_r.y + lbl_dy, fit_lbl, ui->th->muted_text);
    b32 active = (app->settings_sub_open == kind);
    i32 chev_sz = ui_sc(z, SPOP_CHEV_DP, SPOP_CHEV_MIN), chev_pad = ui_sc(z, SPOP_CHEV_PAD_DP, SPOP_CHEV_PAD_MIN);
    Str fit = note_pop_ellipsize(&app->frame, active ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, val_lbl,
                                 i32_max(SPOP_MENU_ROW_MIN, dd_r.w - (chev_sz + chev_pad + SPOP_CHEV_GAP) * 2));
    if (ui_button(uf, dd_r, fit, f12, 1, active, 0, 0).clicked) {
        note_settings_toggle_sub(ui, ca, kind);
        app->settings_jump_key[0] = 0;
        *io_toggled = 1;
        *ui->f.needs_redraw = 1;
    }
    Rect chev_r = rect_make(dd_r.x + dd_r.w - chev_pad - chev_sz, dd_r.y + (dd_r.h - chev_sz) / 2, chev_sz, chev_sz);
    draw_icon_aa(ui->f.c, chev_r, DRAW_ICON_CHEVRON_RIGHT, active ? ui->th->text : ui->th->muted_text);
    if (reverted) app->settings_jump_key[0] = 0;
    return reverted;
}
static i32 note_settings_stepper_row(NoteUi *ui, UiFrame *uf, Rect lbl_r, Rect minus_r, Rect mid_r, Rect plus_r,
                                     Rect vis, i32 lbl_dy, i32 f12, NoteSettingId sid, Str mid_lbl,
                                     b32 modified, b32 can_dec, b32 can_inc) {
    Rect full = rect_make(lbl_r.x, lbl_r.y, (plus_r.x + plus_r.w) - lbl_r.x, lbl_r.h);
    if (!note_settings_row_vis(full, vis)) return 0;
    note_settings_jump_hi(ui, sid, full);
    if (note_settings_revert_btn(uf, &lbl_r, modified)) {
        ui->app->settings_jump_key[0] = 0;
        return 2;
    }
    Str raw_name = note_tr_cstr(ui->app, note_set_str(kNoteSettingsMeta[sid].lbl_off));
    Str fit_lbl = note_pop_ellipsize(&ui->app->frame, OS_FONT_REGULAR, f12, str_fmt(&ui->app->frame, "%.*s:", (i32)raw_name.len, raw_name.cdata), i32_max(1, lbl_r.w));
    draw_text(ui->f.c, OS_FONT_REGULAR, f12, lbl_r.x, lbl_r.y + lbl_dy, fit_lbl, ui->th->muted_text);
    i32 act = 0;
    if (ui_button(uf, minus_r, STR("-"), f12, can_dec, 0, 0, 0).clicked) act = -1;
    if (ui_button(uf, mid_r, mid_lbl, f12, 1, 0, 0, 0).clicked) act = 2;
    if (ui_button(uf, plus_r, STR("+"), f12, can_inc, 0, 0, 0).clicked) act = 1;
    if (act != 0) ui->app->settings_jump_key[0] = 0;
    return act;
}
static void note_settings_draw_diag_line(NoteUi *ui, Rect *rem, i32 lh, i32 fpx, OS_FontStyle st, Str txt, Color col) {
    if (rem->h < lh || txt.len <= 0) return;
    Rect r = rect_cut_top(rem, lh);
    Str fit = note_pop_ellipsize(&ui->app->frame, st, fpx, txt, i32_max(1, r.w));
    draw_text(ui->f.c, st, fpx, r.x, r.y + (r.h - os_font_metrics(st, fpx).line_height) / 2, fit, col);
}
static void note_draw_settings_diagnostics(NoteUi *ui, UiFrame *base_puf, Rect view_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = base_puf->scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 lh = ui_sc(z, SPOP_DIAG_LINE_DP, SPOP_DIAG_LINE_MIN), row_h = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H), gap_s = ui_sc(z, SPOP_GAP_DP, SPOP_GAP_MIN);
    i32 plg_cnt = note_plugins_count(app), plg_err = note_plugins_error_count(app), task_warns = 0;
    b32 upd_err = (app->updater.stage == UPD_STAGE_ERROR && app->updater.error[0]) ? 1 : 0;
    const char *first_warn = 0;
    for (i32 i = 0; app->overlays && i < app->overlay_count; ++i) {
        if (app->overlays[i].kind == OVL_ERR || app->overlays[i].kind == OVL_WARN) {
            if (!first_warn && app->overlays[i].label[0]) first_warn = app->overlays[i].label;
            task_warns++;
        }
    }
    i32 issues = (app->config_write_failed ? 1 : 0) + plg_err + (upd_err ? 1 : 0) + (task_warns > 0 ? 1 : 0);
    Rect rem = view_r, banner = rect_cut_top(&rem, row_h + gap_s);
    Color bcol = (issues == 0) ? th->success_fg : th->danger_fg;
    draw_rect_fill(c, banner, rgba(bcol.r, bcol.g, bcol.b, SPOP_DIAG_BG_A));
    draw_rect_outline(c, banner, bcol, 1);
    Str st_s = (issues == 0) ? note_tr(app, STR("Everything looks good."))
                             : note_tr_plural(app, I18N_KEY_N_ITEM_ONE, I18N_KEY_N_ITEM_FEW, I18N_KEY_N_ITEM_MANY, issues);
    draw_text(c, OS_FONT_BOLD, f12, banner.x + gap_s * 2, banner.y + (banner.h - os_font_metrics(OS_FONT_BOLD, f12).line_height) / 2, st_s, bcol);
    (void)rect_cut_top(&rem, gap_s);

    Str cfg_s = app->no_config ? STR("Settings file: disabled (--no-config)")
                               : (app->config_dir[0] ? str_fmt(&app->frame, "Settings file: %s/config.ini", app->config_dir) : STR("Settings file: not configured"));
    note_settings_draw_diag_line(ui, &rem, lh, f11, OS_FONT_REGULAR, cfg_s, th->text);
    if (app->config_write_failed) note_settings_draw_diag_line(ui, &rem, lh, f11, OS_FONT_BOLD, STR("Could not save config.ini. Check folder permissions."), th->danger_fg);
    Str th_s = app->custom_theme_id[0] ? str_fmt(&app->frame, "Theme: %s (custom)", th->label ? th->label : "Custom")
                                       : str_fmt(&app->frame, "Theme: %s", th->label ? th->label : "Default");
    note_settings_draw_diag_line(ui, &rem, lh, f11, OS_FONT_REGULAR, th_s, th->text);
    Str plg_s = (plg_err > 0) ? str_fmt(&app->frame, "Plugins: %d loaded, %d %s", plg_cnt, plg_err, plg_err == 1 ? "error" : "errors")
                              : str_fmt(&app->frame, "Plugins: %d loaded, no errors", plg_cnt);
    note_settings_draw_diag_line(ui, &rem, lh, f11, plg_err > 0 ? OS_FONT_BOLD : OS_FONT_REGULAR, plg_s, plg_err > 0 ? th->danger_fg : th->text);
    if (plg_err > 0 && rem.h >= lh) {
        StrBuf sb = sb_from_buf(arena_push_raw(&app->frame, char, SPOP_DIAG_ERR_CAP), SPOP_DIAG_ERR_CAP);
        note_plugins_format_errors(app, &sb);
        for (Str erem = str_make(sb.buf, sb.len); erem.len > 0 && rem.h >= lh;) {
            Cut lc = str_cut(erem, '\n');
            erem = lc.ok ? lc.tail : STR_EMPTY;
            Str ln = str_trim(lc.head);
            if (ln.len > 0) note_settings_draw_diag_line(ui, &rem, lh, f11, OS_FONT_REGULAR, ln, th->muted_text);
        }
    }
    Str tw_s = (task_warns > 0) ? str_fmt(&app->frame, "Task warnings: %d active", task_warns) : STR("Task warnings: none");
    note_settings_draw_diag_line(ui, &rem, lh, f11, task_warns > 0 ? OS_FONT_BOLD : OS_FONT_REGULAR, tw_s, task_warns > 0 ? th->danger_fg : th->muted_text);
    if (first_warn) note_settings_draw_diag_line(ui, &rem, lh, f11, OS_FONT_REGULAR, str_from_cstr(first_warn), th->muted_text);
    if (upd_err) note_settings_draw_diag_line(ui, &rem, lh, f11, OS_FONT_REGULAR, str_fmt(&app->frame, "Updates: %s", app->updater.error), th->danger_fg);
    if (rem.h >= row_h + gap_s) {
        (void)rect_cut_top(&rem, gap_s);
        Rect act = rect_cut_top(&rem, row_h);
        Rect b1 = rect_cut_left(&act, i32_min(i32_max(SPOP_DIAG_BTN_MIN_W, (act.w - gap_s) / 2), act.w));
        if (ui_button(base_puf, b1, note_tr(app, STR("Plugins\xE2\x80\xA6")), f11, 1, 0, 0, 0).clicked) {
            note_app_toggle_popover(app, POP_PLUGINS);
            *ui->f.needs_redraw = 1;
        }
        if (plg_err > 0 && act.w > gap_s + SPOP_DIAG_BTN_MIN_W / 2) {
            (void)rect_cut_left(&act, gap_s);
            if (ui_button(base_puf, act, note_tr(app, STR("Clear Errors")), f11, 1, 0, 0, 0).clicked) {
                note_plugins_clear_errors(app);
                *ui->f.needs_redraw = 1;
            }
        }
    }
}

static void note_draw_settings_popover(NoteUi *ui, ChromeAnchors *ca, Rect pop_rect, UiFrame *puf, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), f12 = ui_font_px(z, app->tw.font_ui_sm), f14 = ui_font_px(z, app->tw.font_ui_lg);
    i32 pad_x = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN), pad_y = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 row_h = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H), row_s = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 div_s = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN), gap_s = ui_sc(z, SPOP_GAP_DP, SPOP_GAP_MIN);
    i32 pill_h = ui_sc(z, SPOP_PILL_H_DP, SPOP_PILL_MIN_H), sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);

    Rect bounds = rect_make(0, 0, c->w, (ca->status_h > 0 && ca->status_rect.y > 0) ? ca->status_rect.y : c->h);
    b32 use_pin = (app->pop_pinned && app->settings_sub_open != SETTINGS_SUB_NONE && !app->settings_show_diag && app->pop_sub_pin_rect.w > 0);
    Rect sub_r = use_pin ? app->pop_sub_pin_rect : note_settings_sub_rect(app, pop_rect, bounds, z, c->w);
    b32 sub_open = (!app->settings_show_diag && app->settings_sub_open != SETTINGS_SUB_NONE && sub_r.w > 0);
    b32 in_sub = sub_open && ui_region_contains(sub_r, inp->mouse_x, inp->mouse_y);
    UiFrame base_puf = *puf;
    if (in_sub) base_puf.allow_input = 0;

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect body = rect_pad_xy(pop_rect, pad_x, pad_y);
    i32 lbl_dy = (row_h - os_font_metrics(OS_FONT_REGULAR, f12).line_height) / 2;

    Rect top_row = rect_cut_top(&body, pill_h), set_tab = rect_cut_left(&top_row, (top_row.w - gap_s) / 2);
    (void)rect_cut_left(&top_row, gap_s);
    b32 has_issue = (app->config_write_failed || note_plugins_error_count(app) > 0 || (app->updater.stage == UPD_STAGE_ERROR && app->updater.error[0])) ? 1 : 0;
    if (ui_button(&base_puf, set_tab, note_tr(app, STR("Settings")), f11, 1, !app->settings_show_diag, !app->settings_show_diag, 0).clicked) {
        app->settings_show_diag = 0;
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, top_row, note_tr(app, has_issue ? STR("Diagnostics (!)") : STR("Diagnostics")), f11, 1, app->settings_show_diag, app->settings_show_diag, 0).clicked) {
        app->settings_show_diag = 1;
        if (app->settings_sub_open != SETTINGS_SUB_NONE) {
            note_settings_revert_preview(app, &ui->th);
            note_settings_sub_close(app);
        }
        *ui->f.needs_redraw = 1;
    }
    draw_rect_fill(c, rect_get_bottom(rect_cut_top(&body, div_s), 1), th->bar_border);

    Rect foot = rect_cut_bottom(&body, note_settings_footer_h(z));
    draw_rect_fill(c, rect_get_top(rect_cut_top(&foot, div_s), 1), th->bar_border);
    i32 fpad = ui_sc(z, SPOP_CHEV_PAD_DP, SPOP_CHEV_PAD_MIN) * 2;
    Rect act_row1 = rect_get_top(rect_cut_top(&foot, row_s), row_h);
    Str ts_raw = note_tr(app, STR("Theme Studio\xE2\x80\xA6")), kb_raw = note_tr(app, STR("Keybindings\xE2\x80\xA6"));
    i32 fav = i32_max(2, act_row1.w - gap_s), ts_need = os_text_width(OS_FONT_REGULAR, f12, ts_raw) + fpad, kb_need = os_text_width(OS_FONT_REGULAR, f12, kb_raw) + fpad;
    i32 ts_w = (ts_need + kb_need <= fav) ? i32_clamp(ts_need, fav / 2, fav - kb_need) : (fav / 2);
    Rect ts_r = rect_cut_left(&act_row1, ts_w);
    (void)rect_cut_left(&act_row1, gap_s);
    if (ui_button(&base_puf, ts_r, note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, ts_raw, i32_max(1, ts_r.w - fpad)), f12, 1, 0, 0, 0).clicked) {
        note_app_toggle_popover(app, POP_THEME_STUDIO);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, act_row1, note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, kb_raw, i32_max(1, act_row1.w - fpad)), f12, 1, 0, 0, 0).clicked) {
        note_app_toggle_popover(app, POP_KEYBINDS);
        *ui->f.needs_redraw = 1;
    }
    Rect setup_r = rect_get_top(rect_cut_top(&foot, row_s), row_h);
    if (ui_button(&base_puf, setup_r, note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, note_tr(app, STR("Default Apps & Setup\xE2\x80\xA6")), i32_max(1, setup_r.w - fpad)), f12, 1, 0, 0, 0).clicked) {
        note_app_toggle_popover(app, POP_FIRST_RUN);
        *ui->f.needs_redraw = 1;
    }

    b32 sub_toggled = 0;
    if (app->popover == POP_SETTINGS && app->settings_show_diag) {
        note_draw_settings_diagnostics(ui, &base_puf, body);
    } else if (app->popover == POP_SETTINGS && body.w > 0 && body.h > 0) {
        f32 tot_h = (f32)note_settings_content_calc_h(z);
        if (app->settings_jump_key[0]) {
            u64 jh = hash64_str(str_from_cstr(app->settings_jump_key));
            if (jh != g_settings_jump_scrolled_hash) {
                g_settings_jump_scrolled_hash = jh;
                i32 ty = note_settings_jump_target_y(app, z);
                if (ty >= 0) smooth_scroll_jump(&g_settings_scroll, (f32)ty, f32_max(0.0f, tot_h - (f32)body.h), 0);
            }
        } else g_settings_jump_scrolled_hash = 0;

        Rect list_sb = {0}, view_r = body;
        b32 need_sb = 0;
        UiFrame list_f = base_puf;
        if (note_pop_begin_scroll_list(ui, &base_puf, &view_r, tot_h, sb_w, !in_sub && pop_allow_click, &g_settings_scroll, &list_sb, &need_sb, &list_f)) {
            Rect sbody = rect_make(view_r.x, view_r.y - (i32)(g_settings_scroll.cur_y + SPOP_HALF_ROUND), view_r.w, i32_max(view_r.h, (i32)tot_h));
            canvas_push_clip(c, view_r);
            NoteSettingsAppearLayout lay = note_settings_cut_appear(&sbody, z);
            if (note_settings_row_vis(lay.hdr, view_r)) draw_text(c, OS_FONT_BOLD, f14, lay.hdr.x, lay.hdr.y, note_tr(app, STR("Appearance")), th->text);
            if (note_settings_dd_row(ui, &list_f, ca, lay.lg_lbl, lay.lg_dd, view_r, lbl_dy, f12, (NoteSettingId)NOTE_SETTINGS_META_COUNT,
                                     note_i18n_active_label(app), SETTINGS_SUB_LANG, !note_i18n_is_auto(app), &sub_toggled)) {
                note_i18n_commit_opt(app, 0);
                note_app_mark_config_dirty(app, 1, ui->now_sec);
                note_settings_sub_close(app);
                *ui->f.needs_redraw = 1;
            }
            if (list_f.allow_input && note_settings_row_vis(lay.lg_lbl, view_r) && ui_region_contains(lay.lg_lbl, inp->mouse_x, inp->mouse_y) &&
                !inp->btn_down[OS_MBTN_LEFT] && !inp->btn_down[OS_MBTN_RIGHT] && !inp->btn_down[OS_MBTN_MIDDLE]) {
                note_set_hover_tooltip(app, note_tr_id(app, I18N_KEY_SET_LANGUAGE_HELP), lay.lg_lbl.x + lay.lg_lbl.w / 2, lay.lg_lbl.y, 0, ui->now_sec);
                ca->hit_tooltip = 1;
            }
            if (note_settings_dd_row(ui, &list_f, ca, lay.th_lbl, lay.th_dd, view_r, lbl_dy, f12, SET_THEME, note_tr_cstr(app, th->label),
                                     SETTINGS_SUB_THEME, note_theme_active_idx(app) != kNoteSettingsMeta[SET_THEME].def_i32, &sub_toggled)) {
                note_app_set_theme_idx(app, kNoteSettingsMeta[SET_THEME].def_i32);
                ui->th = note_app_theme(app);
                *ui->f.needs_redraw = 1;
            }
            const char *def_fn = note_set_str(kNoteSettingsMeta[SET_EDITOR_FONT].def_off), *def_cfn = note_set_str(kNoteSettingsMeta[SET_CODE_FONT].def_off);
            Str raw_font = str_from_cstr(app->editor_font[0] ? app->editor_font : def_fn);
            if (note_settings_dd_row(ui, &list_f, ca, lay.fn_lbl, lay.fn_dd, view_r, lbl_dy, f12, SET_EDITOR_FONT, raw_font,
                                     SETTINGS_SUB_FONT, !str_eq_nocase(raw_font, str_from_cstr(def_fn)), &sub_toggled)) {
                note_app_set_editor_font(app, def_fn);
                *ui->f.needs_redraw = 1;
            }
            Str raw_cfont = str_from_cstr(app->code_font[0] ? app->code_font : def_cfn);
            if (note_settings_dd_row(ui, &list_f, ca, lay.cfn_lbl, lay.cfn_dd, view_r, lbl_dy, f12, SET_CODE_FONT, raw_cfont,
                                     SETTINGS_SUB_CODE_FONT, !str_eq_nocase(raw_cfont, str_from_cstr(def_cfn)), &sub_toggled)) {
                note_app_set_code_font(app, def_cfn);
                *ui->f.needs_redraw = 1;
            }
            i32 fsz_def = kNoteSettingsMeta[SET_EDITOR_FONT_SIZE].def_i32, cur_fsz = (app->editor_font_size > 0) ? app->editor_font_size : fsz_def;
            i32 fsz_act = note_settings_stepper_row(ui, &list_f, lay.fsz_lbl, lay.fsz_minus, lay.fsz_mid, lay.fsz_plus, view_r, lbl_dy, f12,
                                                    SET_EDITOR_FONT_SIZE, str_fmt(&app->frame, "%dpx", cur_fsz), cur_fsz != fsz_def, cur_fsz > NOTE_FONT_SIZE_MIN, cur_fsz < NOTE_FONT_SIZE_MAX);
            if (fsz_act != 0) {
                note_app_set_editor_font_size(app, (fsz_act == 2) ? fsz_def : i32_clamp(NOTE_FONT_SIZE_MIN, cur_fsz + fsz_act, NOTE_FONT_SIZE_MAX));
                *ui->f.needs_redraw = 1;
            }
            OS_FontRenderMode fr_def = (OS_FontRenderMode)kNoteSettingsMeta[SET_FONT_RENDER].def_i32;
            if (note_settings_dd_row(ui, &list_f, ca, lay.fr_lbl, lay.fr_dd, view_r, lbl_dy, f12, SET_FONT_RENDER,
                                     note_settings_font_render_btn_label(app, app->font_render_mode), SETTINGS_SUB_FONT_RENDER, app->font_render_mode != fr_def, &sub_toggled)) {
                note_app_set_font_render(app, fr_def);
                *ui->f.needs_redraw = 1;
            }
            f32 zm_def = kNoteSettingsMeta[SET_ZOOM].def_f32;
            i32 zm_act = note_settings_stepper_row(ui, &list_f, lay.zm_lbl, lay.zm_minus, lay.zm_mid, lay.zm_plus, view_r, lbl_dy, f12, SET_ZOOM,
                                                   str_fmt(&app->frame, "%d%%", (i32)(app->zoom * (f32)SPOP_PCT_ROUND + SPOP_HALF_ROUND)),
                                                   f32_abs(app->zoom - zm_def) > POP_EPS_TINY, app->zoom > app->tw.zoom_min + POP_EPS_TINY, app->zoom < app->tw.zoom_max - POP_EPS_TINY);
            if (zm_act != 0) {
                app->zoom = (zm_act == 2) ? zm_def : f32_clamp(app->tw.zoom_min, app->zoom + (f32)zm_act * app->tw.zoom_step, app->tw.zoom_max);
                note_app_mark_config_dirty(app, 1, ui->now_sec);
                *ui->f.needs_redraw = 1;
            }
            NoteMarginMode mg_def = (NoteMarginMode)kNoteSettingsMeta[SET_WIDE_MARGIN].def_i32;
            if (note_settings_dd_row(ui, &list_f, ca, lay.mg_lbl, lay.mg_dd, view_r, lbl_dy, f12, SET_WIDE_MARGIN,
                                     note_tr(app, note_margin_mode_label(app->wide_margin)), SETTINGS_SUB_MARGIN, app->wide_margin != mg_def, &sub_toggled)) {
                note_app_set_margin(app, mg_def);
                note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_MARGIN);
                *ui->f.needs_redraw = 1;
            }
            note_draw_settings_editor_section(ui, ca, &list_f, &sbody, view_r);
            canvas_pop_clip(c);
            if (need_sb) {
                f32 prev_sy = g_settings_scroll.cur_y;
                ui_scrollbar(&base_puf, list_sb, tot_h, (f32)view_r.h, &g_settings_scroll);
                if (g_settings_scroll.cur_y != prev_sy) *ui->f.needs_redraw = 1;
            }
        }
    }
    canvas_pop_clip(c);
    if (app->popover != POP_SETTINGS || app->settings_show_diag) return;
    if (sub_toggled) {
        if (app->settings_sub_open != SETTINGS_SUB_NONE) {
            sub_r = note_settings_sub_rect(app, pop_rect, bounds, z, c->w);
            sub_open = (sub_r.w > 0);
            in_sub = sub_open && ui_region_contains(sub_r, inp->mouse_x, inp->mouse_y);
        } else sub_open = 0;
        app->pop_pinned = 0;
    }
    if (sub_open && !app->pop_pinned) {
        app->pop_pinned = 1;
        app->pop_pin_rect = pop_rect;
        app->pop_sub_pin_rect = sub_r;
        app->pop_pin_scale = z;
    }
    if (!sub_open) return;
    if (pop_allow_click && !in_sub && !sub_toggled && (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_settings_revert_preview(app, &ui->th);
        note_settings_sub_close(app);
        *ui->f.needs_redraw = 1;
        return;
    }
    if (in_sub && (note_settings_is_font_sub(app->settings_sub_open) || app->settings_sub_open == SETTINGS_SUB_LANG)) ca->textbox_clicked = 1;
    note_draw_settings_submenu(ui, ca, sub_r, puf, pop_allow_click && !sub_toggled, in_sub);
}
