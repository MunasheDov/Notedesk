#pragma once

/*
 * app/note_settings_pop.h — NoteDesk Settings Popover & Live-Preview Submenus (Pure C11).
 * Included by app/note_popovers.c. Zero libc, zero OS headers.
 */

enum {
    SPOP_ROW_MIN_H      = 18,
    SPOP_DD_MIN_W       = 112,
    SPOP_STEP_BTN_MIN   = 22,
    SPOP_SEG_BTN_MIN    = 26,
    SPOP_GAP_MIN        = 3,
    SPOP_PCT_ROUND      = 100,
    SPOP_THEME_MIN_W    = 100,
    SPOP_FONT_MIN_W     = 190,
    SPOP_FONT_MIN_H     = 170,
    SPOP_FONT_MIN_CL    = 110,
    SPOP_MENU_ROW_MIN   = 16,
    SPOP_APPEAR_ROWS    = 7,
    SPOP_EDITOR_CHKS    = 11,
    SPOP_TAB_OPTS       = 3,
    SPOP_RESET_BTN_MIN  = 48,
    SPOP_BTN_TEXT_PAD   = 10,
    SPOP_MENU_PAD_EXTRA = 12,
    SPOP_CLAMP_MARGIN   = 6,
    SPOP_EDGE_PAD       = 12,
    SPOP_CHEV_MIN       = 7,
    SPOP_CHEV_PAD_MIN   = 4,
    SPOP_CHEV_GAP       = 2,
    SPOP_TAB_W_2        = 2,
    SPOP_TAB_W_4        = 4,
    SPOP_TAB_W_8        = 8,
    SPOP_FONT_FOOT_MIN  = 16,
    POP_SET_CHK_MIN_H   = 14,
    POP_SET_CHK_STEP_MIN = 16,
    POP_SET_DIV_MIN     = 5,
    SPOP_TIP_HASH_SHIFT = 32,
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
    "Auto",
    "Subpixel RGB",
    "Subpixel BGR",
    "Grayscale",
};

static const char *const kNoteMarginLabels[NOTE_MARGIN_COUNT] = {
    "Off",
    "Auto (10 in / 25 cm)",
    "Compact (7.5 in / 19 cm)",
    "Balanced (9.5 in / 24 cm)",
    "Wide (12 in / 30 cm)",
};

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
    lay.th_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    lay.th_dd = rect_cut_right(&lay.th_lbl, dd_w);
    lay.fn_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    lay.fn_dd = rect_cut_right(&lay.fn_lbl, dd_w);
    lay.cfn_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    lay.cfn_dd = rect_cut_right(&lay.cfn_lbl, dd_w);
    lay.fsz_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    note_settings_cut_stepper(&lay.fsz_lbl, dd_w, btn_w, gap_s,
                              &lay.fsz_minus, &lay.fsz_mid, &lay.fsz_plus);
    lay.fr_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    lay.fr_dd = rect_cut_right(&lay.fr_lbl, dd_w);
    lay.zm_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    note_settings_cut_stepper(&lay.zm_lbl, dd_w, btn_w, gap_s,
                              &lay.zm_minus, &lay.zm_mid, &lay.zm_plus);
    lay.mg_lbl = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    lay.mg_dd = rect_cut_right(&lay.mg_lbl, dd_w);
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
        app->theme_id = app->preview_orig_theme;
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
    app->preview_kind = PREVIEW_NONE;
    app->settings_sub_open = SETTINGS_SUB_NONE;
    app->pop_pinned = 0;
    app->pop_kbd_idx = IDX_NONE;
    if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_EDITOR;
}

static b32 note_settings_font_kbd_step(NoteApp *app, const OS_Input *inp, f64 now_sec,
                                       b32 *out_needs_redraw) {
    if (!app || !inp || app->popover != POP_SETTINGS ||
        !note_settings_is_font_sub(app->settings_sub_open)) {
        return 0;
    }
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            i32 total = 0;
            (void)note_find_matching_font_at(app, IDX_NONE, &total);
            if (total > 0) {
                i32 delta = (k == OS_KEY_DOWN) ? 1 : -1;
                app->pop_kbd_idx = note_pop_step_kbd_idx(app->pop_kbd_idx, delta, total);
                const char *fname = note_find_matching_font_at(app, app->pop_kbd_idx, 0);
                if (fname && note_settings_is_font_preview(app->preview_kind)) {
                    note_settings_schedule_font_preview(app, fname, now_sec);
                }
                f32 z = note_app_effective_scale(app);
                i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
                i32 pad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
                i32 sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
                i32 lgap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN);
                i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
                i32 sh = i32_min(ui_sc(z, SPOP_FONT_H_DP, SPOP_FONT_MIN_H),
                                 i32_max(SPOP_FONT_MIN_CL, win_h - SPOP_EDGE_PAD));
                i32 view_h = i32_max(row_h, sh - pad * 2 - sbox_h - lgap);
                note_pop_scroll_to_idx(&app->font_pop_scroll, app->pop_kbd_idx, total,
                                       row_h, view_h, app->scroll_smooth);
                if (out_needs_redraw) *out_needs_redraw = 1;
            }
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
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
    if (app->settings_sub_open == SETTINGS_SUB_THEME) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        const char *labels[THEME_COUNT];
        for (i32 i = 0; i < THEME_COUNT; ++i) labels[i] = note_theme_get((ThemeId)i)->label;
        anchor = lay.th_dd;
        sw = note_pop_menu_width(labels, THEME_COUNT, f13, pop_pad_s, z,
                                 i32_max(anchor.w, ui_sc(z, SPOP_SUB_W_DP, SPOP_THEME_MIN_W)),
                                 c_w - SPOP_EDGE_PAD, SPOP_THEME_MIN_W);
        sh = THEME_COUNT * row_h + pop_pad_s * 2;
    } else if (note_settings_is_font_sub(app->settings_sub_open)) {
        anchor = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT) ? lay.cfn_dd : lay.fn_dd;
        sw = i32_min(i32_max(anchor.w, ui_sc(z, SPOP_FONT_W_DP, SPOP_FONT_MIN_W)),
                     i32_max(SPOP_FONT_MIN_W, c_w - SPOP_EDGE_PAD));
        sh = i32_min(ui_sc(z, SPOP_FONT_H_DP, SPOP_FONT_MIN_H),
                     i32_max(SPOP_FONT_MIN_CL, bounds.h - SPOP_EDGE_PAD));
    } else if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        anchor = lay.fr_dd;
        sw = note_pop_menu_width(kNoteFontRenderLabels, OS_FONT_RENDER_COUNT, f12, pop_pad_s, z,
                                 i32_max(anchor.w, ui_sc(z, SPOP_SUB_W_DP, SPOP_THEME_MIN_W)),
                                 c_w - SPOP_EDGE_PAD, SPOP_THEME_MIN_W);
        sh = OS_FONT_RENDER_COUNT * row_h + pop_pad_s * 2;
    } else if (app->settings_sub_open == SETTINGS_SUB_MARGIN) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        anchor = lay.mg_dd;
        sw = note_pop_menu_width(kNoteMarginLabels, NOTE_MARGIN_COUNT, f12, pop_pad_s, z,
                                 i32_max(anchor.w, ui_sc(z, SPOP_SUB_W_DP, SPOP_THEME_MIN_W)),
                                 c_w - SPOP_EDGE_PAD, SPOP_THEME_MIN_W);
        sh = NOTE_MARGIN_COUNT * row_h + pop_pad_s * 2;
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
    Rect clear_r = {0};
    b32 has_clear = (app->font_search_box.len > 0 && sbox_r.w > sbox_h * 2);
    if (has_clear) {
        clear_r = rect_cut_right(&sbox_r, sbox_h);
        (void)rect_cut_right(&sbox_r, 2);
    }
    if (ui_textbox(puf, sbox_r, &app->font_search_box, STR("Search fonts…"),
                   app->focus == FOCUS_FONT_SEARCH)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_FONT_SEARCH;
        *ui->f.needs_redraw = 1;
    }
    if (has_clear && ui_icon_button(puf, clear_r, DRAW_ICON_CLOSE, 1, 0, 0, 0).clicked) {
        textbox_clear(&app->font_search_box);
        mem_zero(&app->font_pop_scroll, sizeof(app->font_pop_scroll));
        app->pop_kbd_idx = IDX_NONE;
        app->focus = FOCUS_FONT_SEARCH;
        ca->textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }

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

    if (note_settings_is_font_sub(app->settings_sub_open)) {
        note_draw_settings_font_submenu(ui, ca, sub_r, puf, pop_allow_click, in_sub);
    } else if (app->settings_sub_open == SETTINGS_SUB_THEME) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        const char *labels[THEME_COUNT];
        for (i32 i = 0; i < THEME_COUNT; ++i) labels[i] = note_theme_get((ThemeId)i)->label;
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_THEME
                             ? app->preview_orig_theme : app->theme_id);
        i32 hi_idx = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < THEME_COUNT)
                         ? app->pop_kbd_idx : orig_idx;
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, row_h, f13, labels, THEME_COUNT,
                                       hi_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_THEME) {
            ThemeId want = (ThemeId)note_settings_sub_want_idx(mr.hovered_idx, app->pop_kbd_idx,
                                                               THEME_COUNT, in_sub,
                                                               (i32)app->theme_id,
                                                               (i32)app->preview_orig_theme);
            if (want != app->theme_id) {
                app->theme_id = want;
                ui->th = note_app_theme(app);
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            note_app_set_theme(app, (ThemeId)mr.clicked_idx);
            ui->th = note_app_theme(app);
            app->preview_kind = PREVIEW_NONE;
            app->settings_sub_open = SETTINGS_SUB_NONE;
            app->pop_pinned = 0;
            app->pop_kbd_idx = IDX_NONE;
            *ui->f.needs_redraw = 1;
        }
    } else if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_FONT_RENDER
                             ? app->preview_orig_font_render : app->font_render_mode);
        i32 hi_idx = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < OS_FONT_RENDER_COUNT)
                         ? app->pop_kbd_idx : orig_idx;
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, row_h, f12,
                                       kNoteFontRenderLabels, OS_FONT_RENDER_COUNT,
                                       hi_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_FONT_RENDER) {
            OS_FontRenderMode want = (OS_FontRenderMode)note_settings_sub_want_idx(
                mr.hovered_idx, app->pop_kbd_idx, OS_FONT_RENDER_COUNT, in_sub,
                (i32)app->font_render_mode, (i32)app->preview_orig_font_render);
            if (want != app->font_render_mode) {
                note_app_apply_font_render_live(app, want);
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            note_app_set_font_render(app, (OS_FontRenderMode)mr.clicked_idx);
            app->preview_kind = PREVIEW_NONE;
            app->settings_sub_open = SETTINGS_SUB_NONE;
            app->pop_pinned = 0;
            app->pop_kbd_idx = IDX_NONE;
            *ui->f.needs_redraw = 1;
        }
    } else if (app->settings_sub_open == SETTINGS_SUB_MARGIN) {
        i32 row_h = ui_sc(z, SPOP_MENU_ROW_DP, SPOP_MENU_ROW_MIN);
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_MARGIN
                             ? app->preview_orig_margin : app->wide_margin);
        i32 hi_idx = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < NOTE_MARGIN_COUNT)
                         ? app->pop_kbd_idx : orig_idx;
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, row_h, f12,
                                       kNoteMarginLabels, NOTE_MARGIN_COUNT,
                                       hi_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_MARGIN) {
            NoteMarginMode want = (NoteMarginMode)note_settings_sub_want_idx(
                mr.hovered_idx, app->pop_kbd_idx, NOTE_MARGIN_COUNT, in_sub,
                (i32)app->wide_margin, (i32)app->preview_orig_margin);
            if (want != app->wide_margin) {
                note_app_apply_margin_live(app, want);
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            note_app_set_margin(app, (NoteMarginMode)mr.clicked_idx);
            note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_MARGIN);
            app->preview_kind = PREVIEW_NONE;
            app->settings_sub_open = SETTINGS_SUB_NONE;
            app->pop_pinned = 0;
            app->pop_kbd_idx = IDX_NONE;
            *ui->f.needs_redraw = 1;
        }
    }
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
}

static b32 note_settings_chk(NoteUi *ui, UiFrame *uf, Rect *body, i32 step_h, i32 chk_h,
                             i32 f13, Str label, b32 *val) {
    Rect r = rect_get_top(rect_cut_top(body, step_h), chk_h);
    if (!ui_checkbox(uf, r, label, f13, *val)) return 0;
    *val = !(*val);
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

    if (note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Line numbers"), &app->show_line_numbers)) {
        note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_LINE_NUMS);
    }
    if (note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Word wrap"), &app->word_wrap)) {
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
    if (note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Show whitespace"), &app->show_whitespace)) {
        note_app_clear_file_pref_field(app, note_app_active_tab(app), FPREF_WHITESPACE);
    }
    (void)note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Syntax highlighting"), &app->syntax_highlight);
    (void)note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Auto-indent"), &app->auto_indent);
    (void)note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Wrap selection with quotes/brackets"), &app->smart_wrap_selection);
    (void)note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Indent with spaces"), &app->use_spaces);
    (void)note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Smooth scrolling"), &app->scroll_smooth);
    (void)note_settings_chk(ui, base_puf, body, set_chk_s, set_chk_h, f13, STR("Classic File / Edit menus"), &app->classic_menus);
    Rect rs_r = rect_get_top(rect_cut_top(body, set_chk_s), set_chk_h);
    if (ui_checkbox(base_puf, rs_r, STR("Restore open tabs on startup"), f13, app->restore_session)) {
        note_app_set_restore_session(app, !app->restore_session);
        *ui->f.needs_redraw = 1;
    }
    Rect ai_r = rect_get_top(rect_cut_top(body, set_chk_s), set_chk_h);
    if (ui_checkbox(base_puf, ai_r, STR("Agent interface (IPC)"), f13, app->agent_ipc_enabled)) {
        note_app_set_agent_ipc(app, !app->agent_ipc_enabled);
        *ui->f.needs_redraw = 1;
    }
    if (base_puf->allow_input &&
        ui_region_contains(ai_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y) &&
        !ui->f.inp->btn_down[OS_MBTN_LEFT] && !ui->f.inp->btn_down[OS_MBTN_RIGHT] &&
        !ui->f.inp->btn_down[OS_MBTN_MIDDLE]) {
        Str tip = STR("Allow external AI agents to read, edit, and annotate NoteDesk via local IPC socket (agent.sock)");
        u64 h = hash64_bytes(tip.data, tip.len) ^
                ((u64)(u32)ai_r.x << SPOP_TIP_HASH_SHIFT) ^ (u64)(u32)ai_r.y;
        if (h != app->hover_tooltip.hover_hash) {
            app->hover_tooltip.hover_hash = h;
            app->hover_tooltip.hover_since_sec = ui->now_sec;
        }
        app->hover_tooltip.active = 1;
        app->hover_tooltip.anchor_x = ai_r.x + ai_r.w / 2;
        app->hover_tooltip.anchor_y = ai_r.y;
        app->hover_tooltip.place_below = 0;
        cstr_copy(app->hover_tooltip.text, (isize)sizeof(app->hover_tooltip.text), tip);
        ca->hit_tooltip = 1;
    }

    Rect tw_row = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    Rect tw_ctrl = rect_cut_right(&tw_row, dd_w);
    draw_text(c, OS_FONT_REGULAR, f12, tw_row.x, tw_row.y + lbl_dy, STR("Tab width:"), th->muted_text);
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
    draw_text(c, OS_FONT_REGULAR, f12, spd_r.x, spd_r.y, STR("Scroll speed:"), th->muted_text);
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
        app->scroll_speed = 1.0f;
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }

    draw_rect_fill(c, rect_get_top(rect_cut_top(body, set_div_s), 1), th->bar_border);
    Rect kb_row = rect_get_top(rect_cut_top(body, set_row_s), set_row_h);
    if (ui_button(base_puf, kb_row, STR("Keybindings…"), f12, 1, 0, 0, 0).clicked) {
        note_app_toggle_popover(app, POP_KEYBINDS);
        *ui->f.needs_redraw = 1;
    }
}

static void note_settings_toggle_sub(NoteUi *ui, ChromeAnchors *ca, SettingsSubKind kind) {
    NoteApp *app = ui->app;
    app->pop_kbd_idx = IDX_NONE;
    if (app->settings_sub_open == kind) {
        note_settings_revert_preview(app, &ui->th);
        app->settings_sub_open = SETTINGS_SUB_NONE;
        app->pop_pinned = 0;
        if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_EDITOR;
        return;
    }
    note_settings_revert_preview(app, &ui->th);
    if (kind == SETTINGS_SUB_THEME) {
        app->preview_kind = PREVIEW_THEME;
        app->preview_orig_theme = app->theme_id;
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
    } else if (kind == SETTINGS_SUB_FONT_RENDER) {
        app->preview_kind = PREVIEW_FONT_RENDER;
        app->preview_orig_font_render = app->font_render_mode;
        if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_EDITOR;
    } else if (kind == SETTINGS_SUB_MARGIN) {
        app->preview_kind = PREVIEW_MARGIN;
        app->preview_orig_margin = app->wide_margin;
        if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_EDITOR;
    }
    app->settings_sub_open = kind;
}

static void note_settings_dd_row(NoteUi *ui, UiFrame *uf, ChromeAnchors *ca, Rect lbl_r,
                                 Rect dd_r, i32 lbl_dy, i32 f12, Str lbl, Str val_lbl,
                                 SettingsSubKind kind, b32 *io_toggled) {
    NoteApp *app = ui->app;
    f32 z = uf->scale;
    draw_text(ui->f.c, OS_FONT_REGULAR, f12, lbl_r.x, lbl_r.y + lbl_dy, lbl, ui->th->muted_text);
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
    note_settings_dd_row(ui, &base_puf, ca, lay.th_lbl, lay.th_dd, lbl_dy, f12,
                         STR("Theme:"), str_from_cstr(th->label), SETTINGS_SUB_THEME, &sub_toggled);
    Str raw_font = str_from_cstr(app->editor_font[0] ? app->editor_font : NOTE_DEFAULT_EDITOR_FONT);
    note_settings_dd_row(ui, &base_puf, ca, lay.fn_lbl, lay.fn_dd, lbl_dy, f12,
                         STR("Editor Font:"), raw_font, SETTINGS_SUB_FONT, &sub_toggled);
    Str raw_cfont = str_from_cstr(app->code_font[0] ? app->code_font : NOTE_DEFAULT_EDITOR_FONT);
    note_settings_dd_row(ui, &base_puf, ca, lay.cfn_lbl, lay.cfn_dd, lbl_dy, f12,
                         STR("Code Font:"), raw_cfont, SETTINGS_SUB_CODE_FONT, &sub_toggled);

    draw_text(c, OS_FONT_REGULAR, f12, lay.fsz_lbl.x, lay.fsz_lbl.y + lbl_dy, STR("Font size:"), th->muted_text);
    i32 cur_fsz = (app->editor_font_size > 0) ? app->editor_font_size : NOTE_FONT_SIZE_DEF;
    if (ui_button(&base_puf, lay.fsz_minus, STR("-"), f12,
                  cur_fsz > NOTE_FONT_SIZE_MIN, 0, 0, 0).clicked) {
        note_app_set_editor_font_size(app, i32_clamp(NOTE_FONT_SIZE_MIN, cur_fsz - 1, NOTE_FONT_SIZE_MAX));
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, lay.fsz_mid, str_fmt(&app->frame, "%dpx", cur_fsz), f12, 1, 0, 0, 0).clicked) {
        note_app_set_editor_font_size(app, NOTE_FONT_SIZE_DEF);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, lay.fsz_plus, STR("+"), f12,
                  cur_fsz < NOTE_FONT_SIZE_MAX, 0, 0, 0).clicked) {
        note_app_set_editor_font_size(app, i32_clamp(NOTE_FONT_SIZE_MIN, cur_fsz + 1, NOTE_FONT_SIZE_MAX));
        *ui->f.needs_redraw = 1;
    }

    note_settings_dd_row(ui, &base_puf, ca, lay.fr_lbl, lay.fr_dd, lbl_dy, f12,
                         STR("Rendering:"), note_settings_font_render_btn_label(app->font_render_mode),
                         SETTINGS_SUB_FONT_RENDER, &sub_toggled);

    draw_text(c, OS_FONT_REGULAR, f12, lay.zm_lbl.x, lay.zm_lbl.y + lbl_dy, STR("UI Zoom:"), th->muted_text);
    i32 zoom_pct = (i32)(app->zoom * (f32)SPOP_PCT_ROUND + SPOP_HALF_ROUND);
    if (ui_button(&base_puf, lay.zm_minus, STR("-"), f12,
                  app->zoom > app->tw.zoom_min + POP_EPS_TINY, 0, 0, 0).clicked) {
        app->zoom = f32_clamp(app->tw.zoom_min, app->zoom - app->tw.zoom_step, app->tw.zoom_max);
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, lay.zm_mid, str_fmt(&app->frame, "%d%%", zoom_pct), f12, 1, 0, 0, 0).clicked) {
        app->zoom = 1.0f;
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, lay.zm_plus, STR("+"), f12,
                  app->zoom < app->tw.zoom_max - POP_EPS_TINY, 0, 0, 0).clicked) {
        app->zoom = f32_clamp(app->tw.zoom_min, app->zoom + app->tw.zoom_step, app->tw.zoom_max);
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }

    note_settings_dd_row(ui, &base_puf, ca, lay.mg_lbl, lay.mg_dd, lbl_dy, f12,
                         STR("Wide Margin:"), note_margin_mode_label(app->wide_margin),
                         SETTINGS_SUB_MARGIN, &sub_toggled);

    note_draw_settings_editor_section(ui, ca, &base_puf, &body);
    canvas_pop_clip(c);
    if (app->popover != POP_SETTINGS) return;

    if (sub_toggled) {
        if (app->settings_sub_open != SETTINGS_SUB_NONE) {
            sub_r = note_settings_sub_rect(app, pop_rect, bounds, z, c->w);
            app->pop_pinned = 1;
            app->pop_pin_rect = pop_rect;
            app->pop_sub_pin_rect = sub_r;
            app->pop_pin_scale = z;
            sub_open = (sub_r.w > 0);
            in_sub = sub_open && ui_region_contains(sub_r, inp->mouse_x, inp->mouse_y);
        } else {
            app->pop_pinned = 0;
            sub_open = 0;
        }
    } else if (sub_open && !app->pop_pinned) {
        app->pop_pinned = 1;
        app->pop_pin_rect = pop_rect;
        app->pop_sub_pin_rect = sub_r;
        app->pop_pin_scale = z;
    }

    if (!sub_open) return;
    if (pop_allow_click && !in_sub && !sub_toggled &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_settings_revert_preview(app, &ui->th);
        app->settings_sub_open = SETTINGS_SUB_NONE;
        app->pop_pinned = 0;
        app->pop_kbd_idx = IDX_NONE;
        if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        return;
    }
    if (in_sub && note_settings_is_font_sub(app->settings_sub_open)) {
        ca->textbox_clicked = 1;
    }
    note_draw_settings_submenu(ui, ca, sub_r, puf, pop_allow_click && !sub_toggled, in_sub);
}
