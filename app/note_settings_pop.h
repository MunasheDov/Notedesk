#pragma once

/*
 * app/note_settings_pop.h — NoteDesk Settings Popover & Live-Preview Submenus (Pure C11).
 * Included by app/note_popovers.c. Zero libc, zero OS headers.
 */

#include "gen/settings_meta.h"

enum {
    SPOP_ROW_MIN_H       = 18, SPOP_DD_MIN_W        = 112, SPOP_STEP_BTN_MIN   = 22,
    SPOP_SEG_BTN_MIN     = 26, SPOP_GAP_MIN         = 3,   SPOP_PCT_ROUND      = 100,
    SPOP_THEME_MIN_W     = 100, SPOP_FONT_MIN_W     = 190, SPOP_FONT_MIN_H     = 170,
    SPOP_FONT_MIN_CL     = 110, SPOP_MENU_ROW_MIN   = 16,  SPOP_APPEAR_ROWS    = 7,
    SPOP_EDITOR_CHKS     = 11, SPOP_TAB_OPTS        = 3,   SPOP_RESET_BTN_MIN  = 48,
    SPOP_BTN_TEXT_PAD    = 10, SPOP_MENU_PAD_EXTRA  = 12,  SPOP_CLAMP_MARGIN   = 6,
    SPOP_EDGE_PAD        = 12, SPOP_CHEV_MIN        = 7,   SPOP_CHEV_PAD_MIN   = 4,
    SPOP_CHEV_GAP        = 2,  SPOP_TAB_W_2         = 2,   SPOP_TAB_W_4        = 4,
    SPOP_TAB_W_8         = 8,  SPOP_FONT_FOOT_MIN   = 16,  POP_SET_CHK_MIN_H   = 14,
    POP_SET_CHK_STEP_MIN = 16, POP_SET_DIV_MIN      = 5,   SPOP_SUB_SPEC_COUNT = 3,
    SPOP_THEME_LIST_CAP  = 36, SPOP_REV_BTN_MIN     = 14,
};

static const f32 SPOP_ROW_H_DP       = 20.0f;
static const f32 SPOP_ROW_STEP_DP    = 23.0f;
static const f32 SPOP_DD_W_DP        = 148.0f;
static const f32 SPOP_FONT_W_DP      = 236.0f;
static const f32 SPOP_FONT_H_DP      = 260.0f;
static const f32 SPOP_FONT_FOOT_DP   = 20.0f;
static const f32 SPOP_STEP_BTN_DP    = 25.0f;
static const f32 SPOP_GAP_DP         = 4.0f;
static const f32 SPOP_HALF_ROUND     = 0.5f;
static const f32 SPOP_RESET_BTN_DP   = 56.0f;
static const f32 SPOP_SUB_W_DP       = 148.0f;
static const f32 SPOP_MENU_ROW_DP    = 22.0f;
static const f32 POP_SET_CHK_H_DP    = 17.0f;
static const f32 POP_SET_CHK_STEP_DP = 19.0f;
static const f32 POP_SET_DIV_DP      = 7.0f;
static const f32 SPOP_CHEV_DP        = 9.0f;
static const f32 SPOP_CHEV_PAD_DP    = 5.0f;
static const f64 SPOP_FONT_DEBOUNCE  = 0.09;

static const char *const kNoteFontRenderLabels[OS_FONT_RENDER_COUNT] = {
    "Auto", "Subpixel RGB", "Subpixel BGR", "Grayscale",
};

static const char *const kNoteMarginLabels[NOTE_MARGIN_COUNT] = {
    "Off", "Auto (10 in / 25 cm)", "Compact (7.5 in / 19 cm)",
    "Balanced (9.5 in / 24 cm)", "Wide (12 in / 30 cm)",
};

typedef struct {
    SettingsSubKind    sub;
    PreviewKind        pv;
    i32                count;
    b32                use_md_font;
    const char *const *labels;
} SettingsSubSpec;

static SettingsSubSpec g_theme_sub_spec = {
    SETTINGS_SUB_THEME, PREVIEW_THEME, THEME_COUNT, 1, 0,
};

static const SettingsSubSpec kSettingsSubSpecs[SPOP_SUB_SPEC_COUNT] = {
    { SETTINGS_SUB_THEME,       PREVIEW_THEME,       THEME_COUNT,          1, 0 },
    { SETTINGS_SUB_FONT_RENDER, PREVIEW_FONT_RENDER, OS_FONT_RENDER_COUNT, 0, kNoteFontRenderLabels },
    { SETTINGS_SUB_MARGIN,      PREVIEW_MARGIN,      NOTE_MARGIN_COUNT,    0, kNoteMarginLabels },
};

static const SettingsSubSpec *note_settings_sub_spec(SettingsSubKind kind) {
    if (kind == SETTINGS_SUB_THEME) return &g_theme_sub_spec;
    for (i32 i = 0; i < SPOP_SUB_SPEC_COUNT; ++i) {
        if (kSettingsSubSpecs[i].sub == kind) return &kSettingsSubSpecs[i];
    }
    return 0;
}

static i32 note_settings_sub_count(const NoteApp *app, const SettingsSubSpec *sp) {
    if (!sp) return 0;
    if (sp->sub == SETTINGS_SUB_THEME) {
        i32 n = i32_min(note_theme_total_count(app), SPOP_THEME_LIST_CAP);
        g_theme_sub_spec.count = n;
        return n;
    }
    return sp->count;
}

static const char *const *note_settings_sub_labels(const NoteApp *app, const SettingsSubSpec *sp,
                                                   const char **theme_buf, i32 *out_count) {
    i32 n = note_settings_sub_count(app, sp);
    if (out_count) *out_count = n;
    if (sp->labels) return sp->labels;
    for (i32 i = 0; i < n; ++i) {
        const ThemePalette *th = note_theme_at(app, i);
        theme_buf[i] = (th && th->label) ? th->label : "";
    }
    return theme_buf;
}

static void note_settings_sub_get_state(const NoteApp *app, SettingsSubKind kind,
                                        i32 *out_cur, i32 *out_orig) {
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

static void note_settings_sub_apply(NoteApp *app, SettingsSubKind kind, i32 val,
                                    b32 commit, const ThemePalette **io_th) {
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
        } else {
            note_app_apply_margin_live(app, (NoteMarginMode)val);
        }
    }
}

static void note_settings_sub_close(NoteApp *app) {
    app->preview_kind = PREVIEW_NONE;
    app->settings_sub_open = SETTINGS_SUB_NONE;
    app->pop_pinned = 0;
    app->pop_kbd_idx = IDX_NONE;
    if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_EDITOR;
}

typedef struct {
    Rect hdr;
    Rect th_lbl;
    Rect th_dd;
    Rect fn_lbl;
    Rect fn_dd;
    Rect cfn_lbl;
    Rect cfn_dd;
    Rect fsz_lbl;
    Rect fsz_minus;
    Rect fsz_mid;
    Rect fsz_plus;
    Rect fr_lbl;
    Rect fr_dd;
    Rect zm_lbl;
    Rect zm_minus;
    Rect zm_mid;
    Rect zm_plus;
    Rect mg_lbl;
    Rect mg_dd;
} NoteSettingsAppearLayout;

static void note_settings_sub_save_orig(NoteApp *app, SettingsSubKind kind) {
    if (kind == SETTINGS_SUB_THEME) app->preview_orig_theme = (ThemeId)note_theme_active_idx(app);
    else if (kind == SETTINGS_SUB_FONT_RENDER) app->preview_orig_font_render = app->font_render_mode;
    else if (kind == SETTINGS_SUB_MARGIN) app->preview_orig_margin = app->wide_margin;
}

static void note_settings_cut_dd_row(Rect *body, i32 step_h, i32 row_h, i32 dd_w,
                                     Rect *out_lbl, Rect *out_dd) {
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
    i32 set_hdr_s = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_row_h = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H);
    i32 set_row_s = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 dd_w      = ui_sc(z, SPOP_DD_W_DP, SPOP_DD_MIN_W);
    i32 btn_w     = ui_sc(z, SPOP_STEP_BTN_DP, SPOP_STEP_BTN_MIN);
    i32 gap_s     = ui_sc(z, SPOP_GAP_DP, SPOP_GAP_MIN);

    NoteSettingsAppearLayout lay = {0};
    lay.hdr = rect_cut_top(body, set_hdr_s);
    note_settings_cut_dd_row(body, set_row_s, set_row_h, dd_w, &lay.th_lbl, &lay.th_dd);
    note_settings_cut_dd_row(body, set_row_s, set_row_h, dd_w, &lay.fn_lbl, &lay.fn_dd);
    note_settings_cut_dd_row(body, set_row_s, set_row_h, dd_w, &lay.cfn_lbl, &lay.cfn_dd);
    lay.fsz_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    note_settings_cut_stepper(&lay.fsz_lbl, dd_w, btn_w, gap_s,
                              &lay.fsz_minus, &lay.fsz_mid, &lay.fsz_plus);
    note_settings_cut_dd_row(body, set_row_s, set_row_h, dd_w, &lay.fr_lbl, &lay.fr_dd);
    lay.zm_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    note_settings_cut_stepper(&lay.zm_lbl, dd_w, btn_w, gap_s,
                              &lay.zm_minus, &lay.zm_mid, &lay.zm_plus);
    note_settings_cut_dd_row(body, set_row_s, set_row_h, dd_w, &lay.mg_lbl, &lay.mg_dd);
    return lay;
}

static b32 note_settings_is_font_sub(SettingsSubKind kind) {
    return kind == SETTINGS_SUB_FONT || kind == SETTINGS_SUB_CODE_FONT;
}

static b32 note_settings_is_font_preview(PreviewKind kind) {
    return kind == PREVIEW_FONT || kind == PREVIEW_CODE_FONT;
}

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
    } else if (app->preview_kind == PREVIEW_FONT) {
        note_app_apply_editor_font_live(app, app->preview_orig_font);
    } else if (app->preview_kind == PREVIEW_CODE_FONT) {
        note_app_apply_code_font_live(app, app->preview_orig_code_font);
    } else if (app->preview_kind == PREVIEW_FONT_RENDER) {
        note_app_apply_font_render_live(app, app->preview_orig_font_render);
    } else if (app->preview_kind == PREVIEW_MARGIN) {
        note_app_apply_margin_live(app, app->preview_orig_margin);
    }
    app->preview_kind = PREVIEW_NONE;
}

static i32 note_font_filter_tier(const char *name, Str q) {
    if (!name || !name[0]) return -1;
    if (q.len == 0) return 0;
    Str s = str_from_cstr(name);
    if (str_eq_nocase(s, q)) return 0;
    if (str_starts_with_nocase(s, q)) return 1;
    if (str_contains_nocase(s, q)) return 2;
    return -1;
}

static const char *note_find_matching_font_at(const NoteApp *app, i32 target_idx, i32 *out_total) {
    Str q = str_trim(textbox_str(&app->font_search_box));
    i32 max_tier = q.len > 0 ? 2 : 0;
    i32 idx = 0;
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
    b32 is_code = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT ||
                   app->preview_kind == PREVIEW_CODE_FONT);
    if (is_code) note_app_set_code_font(app, family);
    else note_app_set_editor_font(app, family);
    note_settings_sub_close(app);
}

static b32 note_settings_font_kbd_step(NoteApp *app, const OS_Input *inp, f64 now_sec,
                                       b32 *out_needs_redraw) {
    if (!app || !inp || app->popover != POP_SETTINGS ||
        !note_settings_is_font_sub(app->settings_sub_open)) {
        return 0;
    }
    i32 total = 0;
    (void)note_find_matching_font_at(app, IDX_NONE, &total);
    f32 z = note_app_effective_scale(app);
    i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
    i32 pad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
    i32 sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
    i32 lgap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 sh = i32_min(ui_sc(z, SPOP_FONT_H_DP, SPOP_FONT_MIN_H),
                     i32_max(SPOP_FONT_MIN_CL, win_h - SPOP_EDGE_PAD));
    i32 view_h = i32_max(row_h, sh - pad * 2 - sbox_h - lgap);

    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        i32 nav = note_pop_list_nav_key(app, inp->keys[i].key, total, &app->font_pop_scroll,
                                        row_h, view_h, 0, out_needs_redraw);
        if (nav == POP_NAV_MOVED) {
            const char *fname = (total > 0) ? note_find_matching_font_at(app, app->pop_kbd_idx, 0) : 0;
            if (fname && note_settings_is_font_preview(app->preview_kind)) {
                note_settings_schedule_font_preview(app, fname, now_sec);
            }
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

static void note_settings_handle_font_search_input(NoteApp *app, const OS_Input *inp,
                                                   b32 *out_needs_redraw) {
    b32 submit = 0;
    if (textbox_handle_input(&app->font_search_box, inp, &app->frame, &submit)) {
        mem_zero(&app->font_pop_scroll, sizeof(app->font_pop_scroll));
        app->pop_kbd_idx = IDX_NONE;
        if (out_needs_redraw) *out_needs_redraw = 1;
    }
    (void)submit;
    (void)note_settings_font_kbd_step(app, inp, app->last_time_sec, out_needs_redraw);
}

static Str note_settings_font_render_btn_label(OS_FontRenderMode mode) {
    if (mode != OS_FONT_RENDER_AUTO && mode < OS_FONT_RENDER_COUNT) {
        return str_from_cstr(kNoteFontRenderLabels[mode]);
    }
    OS_ScreenFontInfo si = os_font_screen_info();
    if (si.detected_mode == OS_FONT_RENDER_RGB) return STR("Auto (RGB)");
    if (si.detected_mode == OS_FONT_RENDER_BGR) return STR("Auto (BGR)");
    if (si.reason == OS_SCREEN_REASON_OLED)    return STR("Auto (OLED)");
    if (si.reason == OS_SCREEN_REASON_HIDPI)   return STR("Auto (HiDPI)");
    if (si.reason == OS_SCREEN_REASON_ROTATED) return STR("Auto (Rot)");
    return STR("Auto (Gray)");
}

static i32 note_settings_popover_calc_h(f32 z) {
    i32 set_pad_y = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 set_hdr_s = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_chk_s = ui_sc(z, POP_SET_CHK_STEP_DP, POP_SET_CHK_STEP_MIN);
    i32 set_spd_s = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_row_s = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 set_div_s = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);

    i32 h = set_pad_y + set_hdr_s + set_row_s * SPOP_APPEAR_ROWS;
    h += set_div_s + set_hdr_s + set_chk_s * SPOP_EDITOR_CHKS + set_row_s + set_spd_s + set_row_s;
    h += set_div_s + set_row_s;
    return h + set_pad_y;
}

static Rect note_settings_sub_rect(const NoteApp *app, Rect pop_rect, Rect bounds, f32 z, i32 c_w) {
    Rect empty = {0};
    if (!app || app->settings_sub_open == SETTINGS_SUB_NONE) return empty;

    i32 set_pad_x = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    i32 set_pad_y = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 pop_pad_s = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);

    Rect body = rect_pad_xy(pop_rect, set_pad_x, set_pad_y);
    NoteSettingsAppearLayout lay = note_settings_cut_appear(&body, z);

    Rect anchor = {0};
    i32 sw = 0;
    i32 sh = 0;
    const SettingsSubSpec *sp = note_settings_sub_spec(app->settings_sub_open);
    if (sp) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        const char *tbuf[SPOP_THEME_LIST_CAP];
        i32 cnt = 0;
        const char *const *lbls = note_settings_sub_labels(app, sp, tbuf, &cnt);
        anchor = (sp->sub == SETTINGS_SUB_THEME)       ? lay.th_dd
               : (sp->sub == SETTINGS_SUB_FONT_RENDER) ? lay.fr_dd
                                                       : lay.mg_dd;
        sw = note_pop_menu_width(lbls, cnt, sp->use_md_font ? f13 : f12, pop_pad_s, z,
                                 i32_max(anchor.w, ui_sc(z, SPOP_SUB_W_DP, SPOP_THEME_MIN_W)),
                                 c_w - SPOP_EDGE_PAD, SPOP_THEME_MIN_W);
        sh = i32_min(cnt * row_h + pop_pad_s * 2,
                     i32_max(row_h + pop_pad_s * 2, bounds.h - SPOP_EDGE_PAD));
    } else if (note_settings_is_font_sub(app->settings_sub_open)) {
        anchor = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT) ? lay.cfn_dd : lay.fn_dd;
        sw = i32_min(i32_max(anchor.w, ui_sc(z, SPOP_FONT_W_DP, SPOP_FONT_MIN_W)),
                     i32_max(SPOP_FONT_MIN_W, c_w - SPOP_EDGE_PAD));
        sh = i32_min(ui_sc(z, SPOP_FONT_H_DP, SPOP_FONT_MIN_H),
                     i32_max(SPOP_FONT_MIN_CL, bounds.h - SPOP_EDGE_PAD));
    } else {
        return empty;
    }
    return rect_clamp_in(rect_make(anchor.x + anchor.w - sw, anchor.y + anchor.h + 2, sw, sh),
                         bounds, SPOP_CLAMP_MARGIN);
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
    i32 pad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
    i32 sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
    i32 list_gap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 text_pad = ui_sc(z, POP_ROW_PAD_DP, POP_ROW_PAD_MIN);

    Rect inner = rect_pad(sub_r, pad);
    Rect sbox_r = rect_cut_top(&inner, sbox_h);
    NotePopSearchRes sr = note_pop_draw_search_box(ui, puf, ca, sbox_r, &app->font_search_box,
                                                   STR("Search fonts…"), FOCUS_FONT_SEARCH,
                                                   app->focus == FOCUS_FONT_SEARCH, 2, 0,
                                                   &app->font_pop_scroll);
    if (sr.cleared) app->pop_kbd_idx = IDX_NONE;

    (void)rect_cut_top(&inner, list_gap);
    Rect footer_r = {0};
    if (app->font_families_loading) {
        i32 footer_h = ui_sc(z, SPOP_FONT_FOOT_DP, SPOP_FONT_FOOT_MIN);
        footer_r = rect_cut_bottom(&inner, footer_h);
        (void)rect_cut_bottom(&inner, list_gap);
    }
    Rect list_sb = rect_cut_right(&inner, sb_w);
    (void)rect_cut_right(&inner, 2);
    Rect list_r = inner;
    if (list_r.w < 1 || list_r.h < 1) return;

    Str q = str_trim(textbox_str(&app->font_search_box));
    i32 max_tier = q.len > 0 ? 2 : 0;
    isize match_cnt = 0;
    for (isize i = 0; i < app->font_family_count; ++i) {
        if (note_font_filter_tier(app->font_families[i].name, q) >= 0) match_cnt++;
    }
    f32 tot_h = (f32)(match_cnt * row_h);
    note_pop_step_scroll(ui, list_r, tot_h, &app->font_pop_scroll);

    b32 is_code = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT);
    PreviewKind want_pv = is_code ? PREVIEW_CODE_FONT : PREVIEW_FONT;
    const char *cur_font = is_code ? app->code_font : app->editor_font;
    const char *orig_buf = is_code ? app->preview_orig_code_font : app->preview_orig_font;

    b32 any_row_hot = ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);
    const char *orig_name = (app->preview_kind == want_pv && orig_buf[0]) ? orig_buf : cur_font;
    const char *hovered_name = 0;
    const char *clicked_name = 0;
    UiFrame list_f = *puf;
    list_f.allow_input = pop_allow_click && any_row_hot;

    canvas_push_clip(c, list_r);
    if (match_cnt == 0) {
        draw_text(c, OS_FONT_REGULAR, f12, list_r.x + text_pad,
                  list_r.y + (row_h - fm12.line_height) / 2, STR("No matching fonts"), th->muted_text);
    }
    i32 draw_i = 0;
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->font_pop_scroll.cur_y, list_r.w, (i32)tot_h);
    for (i32 tier = 0; tier <= max_tier; ++tier) {
        for (isize i = 0; i < app->font_family_count; ++i) {
            const char *fname = app->font_families[i].name;
            if (note_font_filter_tier(fname, q) != tier) continue;
            Rect rr = rect_cut_top(&row_rem, row_h);
            i32 row_idx = draw_i++;
            if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
            b32 is_sel = str_eq_nocase(str_from_cstr(fname), str_from_cstr(orig_name));
            b32 is_kbd = (app->pop_kbd_idx == row_idx);
            b32 row_sel = (app->pop_kbd_idx >= 0) ? is_kbd : is_sel;
            if (app->pop_kbd_idx < 0 && q.len > 0 && row_idx == 0 && !any_row_hot && !is_sel) {
                draw_rect_fill(c, rr, th->hover_bg);
            }
            UiBtnResult rres = ui_list_row(&list_f, rr, str_from_cstr(fname), STR_EMPTY, f12,
                                           row_sel, pop_allow_click);
            if (rres.hovered) hovered_name = fname;
            if (rres.clicked) clicked_name = fname;
        }
    }
    canvas_pop_clip(c);
    ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->font_pop_scroll);

    if (app->font_families_loading && footer_r.h > 0) {
        i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
        OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
        draw_rect_fill(c, rect_get_top(footer_r, 1), th->bar_border);
        canvas_push_clip(c, footer_r);
        draw_text(c, OS_FONT_REGULAR, f11, footer_r.x + text_pad,
                  footer_r.y + (footer_r.h - fm11.line_height) / 2,
                  STR("Loading system fonts…"), th->muted_text);
        canvas_pop_clip(c);
    }

    if (clicked_name) {
        note_settings_commit_font(app, clicked_name);
        *ui->f.needs_redraw = 1;
    } else if (app->preview_kind == want_pv) {
        if (hovered_name) {
            note_settings_schedule_font_preview(app, hovered_name, ui->now_sec);
        } else if (!in_sub && app->pop_kbd_idx < 0) {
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

static void note_draw_settings_submenu(NoteUi *ui, ChromeAnchors *ca, Rect sub_r, UiFrame *puf,
                                       b32 pop_allow_click, b32 in_sub) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 pop_pad_s = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 1);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("settings_sub"), sub_r, UI_WF_NONE);
    draw_soft_shadow(c, sub_r, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, sub_r, th->bar_bg);
    draw_rect_outline(c, sub_r, th->bar_border, 1);

    const SettingsSubSpec *sp = note_settings_sub_spec(app->settings_sub_open);
    if (note_settings_is_font_sub(app->settings_sub_open)) {
        note_draw_settings_font_submenu(ui, ca, sub_r, puf, pop_allow_click, in_sub);
    } else if (sp) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        const char *tbuf[SPOP_THEME_LIST_CAP];
        i32 cnt = 0;
        const char *const *lbls = note_settings_sub_labels(app, sp, tbuf, &cnt);
        i32 cur_val = 0;
        i32 orig_val = 0;
        note_settings_sub_get_state(app, sp->sub, &cur_val, &orig_val);
        i32 orig_idx = (app->preview_kind == sp->pv) ? orig_val : cur_val;
        i32 hi_idx = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < cnt)
                         ? app->pop_kbd_idx : orig_idx;
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, row_h,
                                       sp->use_md_font ? f13 : f12,
                                       lbls, cnt, hi_idx, pop_allow_click);
        if (app->preview_kind == sp->pv) {
            i32 want = note_settings_sub_want_idx(mr.hovered_idx, app->pop_kbd_idx,
                                                  cnt, in_sub, cur_val, orig_val);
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

static b32 note_settings_revert_btn(UiFrame *uf, Rect *row, b32 modified) {
    if (!modified || row->w < SPOP_REV_BTN_MIN * 2) return 0;
    i32 sz = i32_max(SPOP_REV_BTN_MIN, row->h);
    Rect rr = rect_cut_right(row, sz);
    (void)rect_cut_right(row, SPOP_CHEV_GAP);
    return ui_icon_button(uf, rr, DRAW_ICON_REFRESH, 1, 0, 0, 1).clicked;
}

static b32 note_settings_chk(NoteUi *ui, UiFrame *uf, Rect *body, i32 step_h, i32 chk_h,
                             i32 f13, NoteSettingId sid, b32 *val) {
    const NoteSettingMeta *m = &kNoteSettingsMeta[sid];
    b32 def_v = (m->def_i32 != 0) ? 1 : 0;
    Rect r = rect_get_top(rect_cut_top(body, step_h), chk_h);
    b32 rev = note_settings_revert_btn(uf, &r, (*val ? 1 : 0) != def_v);
    b32 clk = ui_checkbox(uf, r, str_from_cstr(m->label), f13, *val);
    if (!rev && !clk) return 0;
    *val = rev ? def_v : !(*val);
    note_app_mark_config_dirty(ui->app, 1, ui->now_sec);
    *ui->f.needs_redraw = 1;
    return 1;
}

static void note_draw_settings_editor_section(NoteUi *ui, ChromeAnchors *ca,
                                              UiFrame *base_puf, Rect *body) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = base_puf->scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    i32 set_hdr_s = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_chk_h = ui_sc(z, POP_SET_CHK_H_DP, POP_SET_CHK_MIN_H);
    i32 set_chk_s = ui_sc(z, POP_SET_CHK_STEP_DP, POP_SET_CHK_STEP_MIN);
    i32 set_spd_s = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_row_h = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H);
    i32 set_row_s = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 set_div_s = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);
    i32 dd_w      = ui_sc(z, SPOP_DD_W_DP, SPOP_DD_MIN_W);
    i32 gap_s     = ui_sc(z, SPOP_GAP_DP, SPOP_GAP_MIN);
    i32 lbl_dy    = (set_row_h - fm12.line_height) / 2;

    draw_rect_fill(c, rect_get_top(rect_cut_top(body, set_div_s), 1), th->bar_border);
    Rect ed_hdr = rect_cut_top(body, set_hdr_s);
    draw_text(c, OS_FONT_BOLD, f14, ed_hdr.x, ed_hdr.y, STR("Editor"), th->text);

    if (note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, SET_SHOW_LINE_NUMBERS, &app->show_line_numbers)) {
        note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_LINE_NUMS);
    }
    if (note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, SET_WORD_WRAP, &app->word_wrap)) {
        NoteTab *tab = note_app_active_tab(app);
        note_app_clear_file_pref_field(app, tab, FPREF_WRAP);
        if (tab) {
            tab->top_subrow = 0;
            tab->scroll_px_off = 0.0f;
            tab->scroll_rem_px = 0.0f;
            tab->scroll_vel_px = 0.0f;
            tab->scroll_x = 0;
        }
    }
    if (note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, SET_SHOW_WHITESPACE, &app->show_whitespace)) {
        note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_WHITESPACE);
    }
    struct { NoteSettingId sid; b32 *val; } plain_chks[] = {
        { SET_SYNTAX_HIGHLIGHT, &app->syntax_highlight },
        { SET_AUTO_INDENT,      &app->auto_indent },
        { SET_SMART_WRAP_SEL,   &app->smart_wrap_selection },
        { SET_USE_SPACES,       &app->use_spaces },
        { SET_SCROLL_SMOOTH,    &app->scroll_smooth },
        { SET_CLASSIC_MENUS,    &app->classic_menus },
    };
    for (isize ci = 0; ci < countof(plain_chks); ++ci) {
        (void)note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13,
                                plain_chks[ci].sid, plain_chks[ci].val);
    }
    Rect rs_r = rect_get_top(rect_cut_top(body, set_chk_s), set_chk_h);
    b32 rs_def = (kNoteSettingsMeta[SET_RESTORE_SESSION].def_i32 != 0) ? 1 : 0;
    b32 rs_rev = note_settings_revert_btn(base_puf, &rs_r, (app->restore_session ? 1 : 0) != rs_def);
    if (rs_rev || ui_checkbox(base_puf, rs_r, str_from_cstr(kNoteSettingsMeta[SET_RESTORE_SESSION].label),
                              f13, app->restore_session)) {
        note_app_set_restore_session(app, rs_rev ? rs_def : !app->restore_session);
        *ui->f.needs_redraw = 1;
    }
    Rect ai_r = rect_get_top(rect_cut_top(body, set_chk_s), set_chk_h);
    b32 ai_def = (kNoteSettingsMeta[SET_AGENT_IPC].def_i32 != 0) ? 1 : 0;
    b32 ai_rev = note_settings_revert_btn(base_puf, &ai_r, (app->agent_ipc_enabled ? 1 : 0) != ai_def);
    if (ai_rev || ui_checkbox(base_puf, ai_r, str_from_cstr(kNoteSettingsMeta[SET_AGENT_IPC].label),
                              f13, app->agent_ipc_enabled)) {
        note_app_set_agent_ipc(app, ai_rev ? ai_def : !app->agent_ipc_enabled);
        *ui->f.needs_redraw = 1;
    }
    if (base_puf->allow_input &&
        ui_region_contains(ai_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y) &&
        !ui->f.inp->btn_down[OS_MBTN_LEFT] && !ui->f.inp->btn_down[OS_MBTN_RIGHT] &&
        !ui->f.inp->btn_down[OS_MBTN_MIDDLE]) {
        note_set_hover_tooltip(app, str_from_cstr(kNoteSettingsMeta[SET_AGENT_IPC].help),
                               ai_r.x + ai_r.w / 2, ai_r.y, 0, ui->now_sec);
        ca->hit_tooltip = 1;
    }

    Rect tw_row = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    Rect tw_ctrl = rect_cut_right(&tw_row, dd_w);
    i32 tw_def = kNoteSettingsMeta[SET_TAB_WIDTH].def_i32;
    if (note_settings_revert_btn(base_puf, &tw_row, app->tab_width != tw_def)) {
        app->tab_width = tw_def;
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    Str tw_lbl = str_fmt(&app->frame, "%s:", kNoteSettingsMeta[SET_TAB_WIDTH].label);
    draw_text(c, OS_FONT_REGULAR, f12, tw_row.x, tw_row.y + lbl_dy, tw_lbl, th->muted_text);
    static const i32 kTabOpts[SPOP_TAB_OPTS] = { SPOP_TAB_W_2, SPOP_TAB_W_4, SPOP_TAB_W_8 };
    static const char *const kTabLbls[SPOP_TAB_OPTS] = { "2", "4", "8" };
    i32 seg_w = i32_max(SPOP_SEG_BTN_MIN, (tw_ctrl.w - gap_s * 2) / SPOP_TAB_OPTS);
    for (i32 i = 0; i < SPOP_TAB_OPTS; ++i) {
        Rect sr = (i == SPOP_TAB_OPTS - 1) ? tw_ctrl : rect_cut_left(&tw_ctrl, seg_w);
        if (i < SPOP_TAB_OPTS - 1) (void)rect_cut_left(&tw_ctrl, gap_s);
        b32 is_cur = (app->tab_width == kTabOpts[i]);
        if (ui_button(base_puf, sr, str_from_cstr(kTabLbls[i]), f12, 1, is_cur, is_cur, 0).clicked) {
            app->tab_width = kTabOpts[i];
            note_app_mark_config_dirty(app, 1, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }

    Rect spd_r = rect_cut_top(body, set_spd_s);
    f32 eff_spd = note_effective_scroll_speed(app);
    Str vstr = app->scroll_override
                   ? str_fmt(&app->frame, "%.2fx (Custom)", (f64)app->scroll_speed)
                   : str_fmt(&app->frame, "%.2fx (OS)", (f64)eff_spd);
    Rect spd_val = rect_cut_right(&spd_r, os_text_width(OS_FONT_BOLD, f12, vstr));
    Str spd_lbl = str_fmt(&app->frame, "%s:", kNoteSettingsMeta[SET_SCROLL_SPEED].label);
    draw_text(c, OS_FONT_REGULAR, f12, spd_r.x, spd_r.y, spd_lbl, th->muted_text);
    draw_text(c, OS_FONT_BOLD, f12, spd_val.x, spd_val.y, vstr, th->text);

    Rect sld_row = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    i32 reset_w = i32_max(ui_sc(z, SPOP_RESET_BTN_DP, SPOP_RESET_BTN_MIN),
                          os_text_width(OS_FONT_REGULAR, f12, STR("Reset")) + SPOP_BTN_TEXT_PAD * 2);
    Rect reset_r = rect_cut_right(&sld_row, reset_w);
    (void)rect_cut_right(&sld_row, gap_s);
    f32 new_spd = eff_spd;
    if (ui_slider(base_puf, sld_row, eff_spd,
                  app->tw.scroll_speed_min, app->tw.scroll_speed_max,
                  &app->dragging_scroll_slider, &new_spd)) {
        f32 snapped = f32_floor(new_spd * POP_SPD_SNAP + SPOP_HALF_ROUND) / POP_SPD_SNAP;
        if (!app->scroll_override || f32_abs(snapped - app->scroll_speed) > POP_EPS_TINY) {
            app->scroll_override = 1;
            app->scroll_speed = snapped;
            note_app_mark_config_dirty(app, 1, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }
    if (ui_button(base_puf, reset_r, STR("Reset"), f12, 1, 0, 0, 0).clicked) {
        app->scroll_override = 0;
        app->scroll_speed = kNoteSettingsMeta[SET_SCROLL_SPEED].def_f32;
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }

    draw_rect_fill(c, rect_get_top(rect_cut_top(body, set_div_s), 1), th->bar_border);
    Rect act_row = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    Rect ts_r = rect_cut_left(&act_row, (act_row.w - gap_s) / 2);
    (void)rect_cut_left(&act_row, gap_s);
    if (ui_button(base_puf, ts_r, STR("Theme Studio\xE2\x80\xA6"), f12, 1, 0, 0, 0).clicked) {
        note_app_toggle_popover(app, POP_THEME_STUDIO);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(base_puf, act_row, STR("Keybindings\xE2\x80\xA6"), f12, 1, 0, 0, 0).clicked) {
        note_app_toggle_popover(app, POP_KEYBINDS);
        *ui->f.needs_redraw = 1;
    }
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
        if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_EDITOR;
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

static b32 note_settings_dd_row(NoteUi *ui, UiFrame *uf, ChromeAnchors *ca, Rect lbl_r,
                                Rect dd_r, i32 lbl_dy, i32 f12, NoteSettingId sid, Str val_lbl,
                                SettingsSubKind kind, b32 modified, b32 *io_toggled) {
    NoteApp *app = ui->app;
    f32 z = uf->scale;
    b32 reverted = note_settings_revert_btn(uf, &lbl_r, modified);
    Str lbl = str_fmt(&app->frame, "%s:", kNoteSettingsMeta[sid].label);
    Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, lbl, i32_max(1, lbl_r.w));
    draw_text(ui->f.c, OS_FONT_REGULAR, f12, lbl_r.x, lbl_r.y + lbl_dy, fit_lbl, ui->th->muted_text);
    b32 active = (app->settings_sub_open == kind);
    i32 chev_sz = ui_sc(z, SPOP_CHEV_DP, SPOP_CHEV_MIN);
    i32 chev_pad = ui_sc(z, SPOP_CHEV_PAD_DP, SPOP_CHEV_PAD_MIN);
    i32 max_tw = i32_max(SPOP_MENU_ROW_MIN, dd_r.w - (chev_sz + chev_pad + SPOP_CHEV_GAP) * 2);
    Str fit = note_pop_ellipsize(&app->frame, active ? OS_FONT_BOLD : OS_FONT_REGULAR,
                                 f12, val_lbl, max_tw);
    if (ui_button(uf, dd_r, fit, f12, 1, active, 0, 0).clicked) {
        note_settings_toggle_sub(ui, ca, kind);
        *io_toggled = 1;
        *ui->f.needs_redraw = 1;
    }
    Rect chev_r = rect_make(dd_r.x + dd_r.w - chev_pad - chev_sz,
                            dd_r.y + (dd_r.h - chev_sz) / 2, chev_sz, chev_sz);
    draw_icon_aa(ui->f.c, chev_r, DRAW_ICON_CHEVRON_RIGHT,
                 active ? ui->th->text : ui->th->muted_text);
    return reverted;
}

static i32 note_settings_stepper_row(NoteUi *ui, UiFrame *uf, Rect lbl_r, Rect minus_r,
                                     Rect mid_r, Rect plus_r, i32 lbl_dy, i32 f12, NoteSettingId sid,
                                     Str mid_lbl, b32 modified, b32 can_dec, b32 can_inc) {
    if (note_settings_revert_btn(uf, &lbl_r, modified)) return 2;
    Str lbl = str_fmt(&ui->app->frame, "%s:", kNoteSettingsMeta[sid].label);
    Str fit_lbl = note_pop_ellipsize(&ui->app->frame, OS_FONT_REGULAR, f12, lbl, i32_max(1, lbl_r.w));
    draw_text(ui->f.c, OS_FONT_REGULAR, f12, lbl_r.x, lbl_r.y + lbl_dy, fit_lbl, ui->th->muted_text);
    if (ui_button(uf, minus_r, STR("-"), f12, can_dec, 0, 0, 0).clicked) return -1;
    if (ui_button(uf, mid_r, mid_lbl, f12, 1, 0, 0, 0).clicked) return 2;
    if (ui_button(uf, plus_r, STR("+"), f12, can_inc, 0, 0, 0).clicked) return 1;
    return 0;
}

static void note_draw_settings_popover(NoteUi *ui, ChromeAnchors *ca, Rect pop_rect, UiFrame *puf,
                                       b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 set_pad_x = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    i32 set_pad_y = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 set_row_h = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H);

    Rect bounds = rect_make(0, 0, c->w, c->h);
    b32 use_pin = (app->pop_pinned && app->settings_sub_open != SETTINGS_SUB_NONE &&
                   app->pop_sub_pin_rect.w > 0);
    Rect sub_r = use_pin ? app->pop_sub_pin_rect
                         : note_settings_sub_rect(app, pop_rect, bounds, z, c->w);
    b32 sub_open = (app->settings_sub_open != SETTINGS_SUB_NONE && sub_r.w > 0);
    b32 in_sub = sub_open && ui_region_contains(sub_r, inp->mouse_x, inp->mouse_y);

    UiFrame base_puf = *puf;
    if (in_sub) base_puf.allow_input = 0;

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect body = rect_pad_xy(pop_rect, set_pad_x, set_pad_y);
    i32 lbl_dy = (set_row_h - fm12.line_height) / 2;

    /* ---- Appearance ---- */
    NoteSettingsAppearLayout lay = note_settings_cut_appear(&body, z);
    draw_text(c, OS_FONT_BOLD, f14, lay.hdr.x, lay.hdr.y, STR("Appearance"), th->text);

    b32 sub_toggled = 0;
    if (note_settings_dd_row(ui, &base_puf, ca, lay.th_lbl, lay.th_dd, lbl_dy, f12, SET_THEME,
                             str_from_cstr(th->label), SETTINGS_SUB_THEME,
                             note_theme_active_idx(app) != kNoteSettingsMeta[SET_THEME].def_i32,
                             &sub_toggled)) {
        note_app_set_theme_idx(app, kNoteSettingsMeta[SET_THEME].def_i32);
        ui->th = note_app_theme(app);
        *ui->f.needs_redraw = 1;
    }
    const char *def_fn = kNoteSettingsMeta[SET_EDITOR_FONT].def_str;
    Str raw_font = str_from_cstr(app->editor_font[0] ? app->editor_font : def_fn);
    if (note_settings_dd_row(ui, &base_puf, ca, lay.fn_lbl, lay.fn_dd, lbl_dy, f12, SET_EDITOR_FONT,
                             raw_font, SETTINGS_SUB_FONT,
                             !str_eq_nocase(raw_font, str_from_cstr(def_fn)), &sub_toggled)) {
        note_app_set_editor_font(app, def_fn);
        *ui->f.needs_redraw = 1;
    }
    const char *def_cfn = kNoteSettingsMeta[SET_CODE_FONT].def_str;
    Str raw_cfont = str_from_cstr(app->code_font[0] ? app->code_font : def_cfn);
    if (note_settings_dd_row(ui, &base_puf, ca, lay.cfn_lbl, lay.cfn_dd, lbl_dy, f12, SET_CODE_FONT,
                             raw_cfont, SETTINGS_SUB_CODE_FONT,
                             !str_eq_nocase(raw_cfont, str_from_cstr(def_cfn)), &sub_toggled)) {
        note_app_set_code_font(app, def_cfn);
        *ui->f.needs_redraw = 1;
    }

    i32 fsz_def = kNoteSettingsMeta[SET_EDITOR_FONT_SIZE].def_i32;
    i32 cur_fsz = (app->editor_font_size > 0) ? app->editor_font_size : fsz_def;
    i32 fsz_act = note_settings_stepper_row(ui, &base_puf, lay.fsz_lbl, lay.fsz_minus, lay.fsz_mid,
                                            lay.fsz_plus, lbl_dy, f12, SET_EDITOR_FONT_SIZE,
                                            str_fmt(&app->frame, "%dpx", cur_fsz), cur_fsz != fsz_def,
                                            cur_fsz > NOTE_FONT_SIZE_MIN, cur_fsz < NOTE_FONT_SIZE_MAX);
    if (fsz_act != 0) {
        i32 nv = (fsz_act == 2) ? fsz_def
                                : i32_clamp(NOTE_FONT_SIZE_MIN, cur_fsz + fsz_act, NOTE_FONT_SIZE_MAX);
        note_app_set_editor_font_size(app, nv);
        *ui->f.needs_redraw = 1;
    }

    OS_FontRenderMode fr_def = (OS_FontRenderMode)kNoteSettingsMeta[SET_FONT_RENDER].def_i32;
    if (note_settings_dd_row(ui, &base_puf, ca, lay.fr_lbl, lay.fr_dd, lbl_dy, f12, SET_FONT_RENDER,
                             note_settings_font_render_btn_label(app->font_render_mode),
                             SETTINGS_SUB_FONT_RENDER, app->font_render_mode != fr_def, &sub_toggled)) {
        note_app_set_font_render(app, fr_def);
        *ui->f.needs_redraw = 1;
    }

    f32 zm_def = kNoteSettingsMeta[SET_ZOOM].def_f32;
    i32 zoom_pct = (i32)(app->zoom * (f32)SPOP_PCT_ROUND + SPOP_HALF_ROUND);
    i32 zm_act = note_settings_stepper_row(ui, &base_puf, lay.zm_lbl, lay.zm_minus, lay.zm_mid,
                                           lay.zm_plus, lbl_dy, f12, SET_ZOOM,
                                           str_fmt(&app->frame, "%d%%", zoom_pct),
                                           f32_abs(app->zoom - zm_def) > POP_EPS_TINY,
                                           app->zoom > app->tw.zoom_min + POP_EPS_TINY,
                                           app->zoom < app->tw.zoom_max - POP_EPS_TINY);
    if (zm_act != 0) {
        app->zoom = (zm_act == 2)
                        ? zm_def
                        : f32_clamp(app->tw.zoom_min,
                                    app->zoom + (f32)zm_act * app->tw.zoom_step, app->tw.zoom_max);
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }

    NoteMarginMode mg_def = (NoteMarginMode)kNoteSettingsMeta[SET_WIDE_MARGIN].def_i32;
    if (note_settings_dd_row(ui, &base_puf, ca, lay.mg_lbl, lay.mg_dd, lbl_dy, f12, SET_WIDE_MARGIN,
                             note_margin_mode_label(app->wide_margin), SETTINGS_SUB_MARGIN,
                             app->wide_margin != mg_def, &sub_toggled)) {
        note_app_set_margin(app, mg_def);
        note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_MARGIN);
        *ui->f.needs_redraw = 1;
    }

    note_draw_settings_editor_section(ui, ca, &base_puf, &body);
    canvas_pop_clip(c);
    if (app->popover != POP_SETTINGS) return;

    if (sub_toggled) {
        if (app->settings_sub_open != SETTINGS_SUB_NONE) {
            sub_r = note_settings_sub_rect(app, pop_rect, bounds, z, c->w);
            sub_open = (sub_r.w > 0);
            in_sub = sub_open && ui_region_contains(sub_r, inp->mouse_x, inp->mouse_y);
            app->pop_pinned = 0;
        } else {
            app->pop_pinned = 0;
            sub_open = 0;
        }
    }
    if (sub_open && !app->pop_pinned) {
        app->pop_pinned = 1;
        app->pop_pin_rect = pop_rect;
        app->pop_sub_pin_rect = sub_r;
        app->pop_pin_scale = z;
    }

    if (!sub_open) return;
    if (pop_allow_click && !in_sub && !sub_toggled &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_settings_revert_preview(app, &ui->th);
        note_settings_sub_close(app);
        *ui->f.needs_redraw = 1;
        return;
    }
    if (in_sub && note_settings_is_font_sub(app->settings_sub_open)) {
        ca->textbox_clicked = 1;
    }
    note_draw_settings_submenu(ui, ca, sub_r, puf, pop_allow_click && !sub_toggled, in_sub);
}
