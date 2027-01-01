#pragma once

/*
 * app/note_i18n.h — NoteDesk Multi-Language i18n Engine & Language Picker Helpers (Pure C11).
 *
 * Zero libc headers, zero POSIX headers, Win64 -Wstack-usage=4096 safe.
 * Define NOTE_I18N_IMPL in exactly one translation unit (app/note_config.c)
 * to emit note_i18n_init, note_i18n_free, and note_i18n_apply_pref.
 */

#include "base/base_i18n.h"
#include "gen/i18n_ids.h"
#include "app/note_ui.h"

enum {
    NOTE_I18N_ARENA_PAD     = 65536,
    NOTE_I18N_FMT_ARGS2     = 2,
    NOTE_I18N_SUB_MIN_H     = 140,
    NOTE_I18N_SUB_EDGE_PAD  = 12,
    NOTE_I18N_SUB_PAD_MIN   = 4,
    NOTE_I18N_SUB_SBOX_MIN  = 16,
    NOTE_I18N_SUB_ROW_MIN   = 16,
    NOTE_I18N_SUB_SB_MIN    = 6,
    NOTE_I18N_SUB_TPAD_MIN  = 4,
    NOTE_I18N_SUB_CLR_GAP   = 2,
};

static const f32 NOTE_I18N_SUB_PAD_DP   = 6.0f;
static const f32 NOTE_I18N_SUB_SBOX_DP  = 22.0f;
static const f32 NOTE_I18N_SUB_GAP_DP   = 5.0f;
static const f32 NOTE_I18N_SUB_ROW_DP   = 22.0f;
static const f32 NOTE_I18N_SUB_SB_DP    = 8.0f;
static const f32 NOTE_I18N_SUB_TPAD_DP  = 8.0f;
static const f32 NOTE_I18N_SUB_WHEEL_DP = 56.0f;
static const f32 NOTE_I18N_SCROLL_EPS   = 0.001f;
static const f32 NOTE_I18N_SCROLL_MIN_M = 0.5f;

typedef struct {
    BaseI18n    cat;
    Arena       cat_arena;
    b32         cat_ready;
    TextBox     lang_search_box;
    ScrollState lang_sel_scroll;
    i32         detected_lang_idx;
} NoteExtUiState;

void note_i18n_init(NoteApp *app);
void note_i18n_free(NoteApp *app);
void note_i18n_apply_pref(NoteApp *app);

/* ---- State Accessors & O(1) Lookup Helpers ---- */

static inline const NoteExtUiState *note_ext_ui_const(const NoteApp *app) {
    return app ? (const NoteExtUiState *)app->ext_ui : 0;
}

static inline NoteExtUiState *note_ext_ui_mut(NoteApp *app) {
    if (!app) return 0;
    if (!app->ext_ui) app->ext_ui = os_mem_calloc(1, sizeof(NoteExtUiState));
    return (NoteExtUiState *)app->ext_ui;
}

static inline b32 note_i18n_is_auto(const NoteApp *app) {
    if (!app) return 1;
    Str p = str_trim(str_from_cstr(app->ui_lang_pref));
    return (p.len <= 0 || str_eq_nocase(p, STR("auto"))) ? 1 : 0;
}

static inline void note_i18n_load_pref(NoteApp *app, Str val) {
    if (!app) return;
    Str v = str_trim(val);
    if (v.len <= 0) cstr_copy_cstr(app->ui_lang_pref, (isize)sizeof(app->ui_lang_pref), "auto");
    else cstr_copy(app->ui_lang_pref, (isize)sizeof(app->ui_lang_pref), v);
    note_i18n_apply_pref(app);
}

static inline Str note_tr(const NoteApp *app, Str en) {
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return en;
    return base_i18n_tr(&ext->cat, app->ui_lang_idx, en);
}

static inline Str note_tr_ctx(const NoteApp *app, Str ctx, Str en) {
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return en;
    return base_i18n_tr_ctx(&ext->cat, app->ui_lang_idx, ctx, en);
}

static inline Str note_tr_cstr(const NoteApp *app, const char *en) {
    return en ? note_tr(app, str_from_cstr(en)) : STR_EMPTY;
}

static inline const char *note_tr_c(const NoteApp *app, const char *en) {
    if (!en) return "";
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return en;
    return base_i18n_tr_cstr(&ext->cat, app->ui_lang_idx, en);
}

static inline Str note_tr_cat(const NoteApp *app, Str cat) {
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready || app->ui_lang_idx <= 0) return cat;
    u32 kid = 0u;
    if (base_i18n_find_key(&ext->cat, STR("menu"), cat, &kid)) {
        Str r = base_i18n_str(&ext->cat, app->ui_lang_idx, kid);
        if (r.len > 0) return r;
    }
    return base_i18n_tr(&ext->cat, app->ui_lang_idx, cat);
}

static inline Str note_tr_id(const NoteApp *app, u32 key_id) {
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return STR_EMPTY;
    return base_i18n_str(&ext->cat, app->ui_lang_idx, key_id);
}

static inline Str note_tr_fmt1(NoteApp *app, u32 key_id, Str a0) {
    if (!app) return STR_EMPTY;
    Str tpl = note_tr_id(app, key_id);
    if (tpl.len <= 0) return a0;
    Str args[1] = { a0 };
    return base_i18n_fmt(&app->frame, tpl, args, 1);
}

static inline Str note_tr_fmt2(NoteApp *app, u32 key_id, Str a0, Str a1) {
    if (!app) return STR_EMPTY;
    Str tpl = note_tr_id(app, key_id);
    if (tpl.len <= 0) return STR_EMPTY;
    Str args[NOTE_I18N_FMT_ARGS2] = { a0, a1 };
    return base_i18n_fmt(&app->frame, tpl, args, NOTE_I18N_FMT_ARGS2);
}

static inline Str note_tr_plural_str(NoteApp *app, u32 k_one, u32 k_few, u32 k_many, i64 n, Str num_s) {
    if (!app) return STR_EMPTY;
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return num_s;
    Str tpl = base_i18n_plural(&ext->cat, app->ui_lang_idx, k_one, k_few, k_many, n);
    if (tpl.len <= 0) return num_s;
    Str args[1] = { num_s };
    return base_i18n_fmt(&app->frame, tpl, args, 1);
}

static inline Str note_tr_plural(NoteApp *app, u32 k_one, u32 k_few, u32 k_many, i64 n) {
    if (!app) return STR_EMPTY;
    Str num_s = str_fmt(&app->frame, "%lld", (i64)n);
    return note_tr_plural_str(app, k_one, k_few, k_many, n, num_s);
}

/* ---- Settings Language Dropdown Helpers ---- */

static inline i32 note_i18n_opt_count(const NoteApp *app) {
    const NoteExtUiState *ext = note_ext_ui_const(app);
    i32 lcnt = (ext && ext->cat_ready) ? base_i18n_locale_count(&ext->cat) : 1;
    return 1 + lcnt;
}

static inline i32 note_i18n_opt_lang_idx(const NoteApp *app, i32 opt_idx) {
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return 0;
    i32 lcnt = base_i18n_locale_count(&ext->cat);
    if (opt_idx <= 0) {
        return (ext->detected_lang_idx >= 0 && ext->detected_lang_idx < lcnt) ? ext->detected_lang_idx : 0;
    }
    i32 li = opt_idx - 1;
    return (li >= 0 && li < lcnt) ? li : 0;
}

static inline Str note_i18n_active_label(NoteApp *app) {
    if (!app) return STR("English");
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return STR("Auto (English)");
    i32 det = note_i18n_opt_lang_idx(app, 0);
    if (note_i18n_is_auto(app) && (app->preview_kind != PREVIEW_LANG || app->ui_lang_idx == det)) {
        Str auto_s = note_tr(app, STR("Auto"));
        Str nat = base_i18n_locale_name_native(&ext->cat, det);
        if (nat.len <= 0) nat = STR("English");
        return str_fmt(&app->frame, "%.*s (%.*s)", (i32)auto_s.len, auto_s.cdata, (i32)nat.len, nat.cdata);
    }
    Str nat = base_i18n_locale_name_native(&ext->cat, app->ui_lang_idx);
    return (nat.len > 0) ? nat : STR("English");
}

static inline Str note_i18n_opt_label(NoteApp *app, i32 opt_idx, Str *out_right) {
    if (out_right) *out_right = STR_EMPTY;
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return (opt_idx == 0) ? STR("System Default (Auto)") : STR("English");
    if (opt_idx == 0) {
        Str auto_lbl = note_tr_id(app, I18N_KEY_SET_LANGUAGE_AUTO);
        if (auto_lbl.len <= 0) auto_lbl = STR("System Default (Auto)");
        if (out_right) *out_right = base_i18n_locale_name_native(&ext->cat, note_i18n_opt_lang_idx(app, 0));
        return auto_lbl;
    }
    i32 li = note_i18n_opt_lang_idx(app, opt_idx);
    Str nat = base_i18n_locale_name_native(&ext->cat, li);
    Str en = base_i18n_locale_name_en(&ext->cat, li);
    if (out_right) *out_right = base_i18n_locale_code(&ext->cat, li);
    if (nat.len <= 0) return (en.len > 0) ? en : STR("English");
    if (en.len <= 0 || str_eq(nat, en) || str_find(nat, STR("(")) >= 0) return nat;
    return str_fmt(&app->frame, "%.*s (%.*s)", (i32)nat.len, nat.cdata, (i32)en.len, en.cdata);
}

static inline b32 note_i18n_opt_matches(const NoteApp *app, i32 opt_idx, Str q) {
    if (q.len <= 0) return 1;
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return (opt_idx == 0) ? str_contains_nocase(STR("System Default (Auto)"), q) : 1;
    if (opt_idx == 0) {
        if (str_contains_nocase(STR("System Default (Auto)"), q)) return 1;
        Str tr_auto = note_tr_id(app, I18N_KEY_SET_LANGUAGE_AUTO);
        if (tr_auto.len > 0 && str_contains_nocase(tr_auto, q)) return 1;
        i32 det = note_i18n_opt_lang_idx(app, 0);
        return str_contains_nocase(base_i18n_locale_code(&ext->cat, det), q) ||
               str_contains_nocase(base_i18n_locale_name_en(&ext->cat, det), q) ||
               str_contains_nocase(base_i18n_locale_name_native(&ext->cat, det), q);
    }
    i32 li = note_i18n_opt_lang_idx(app, opt_idx);
    return str_contains_nocase(base_i18n_locale_code(&ext->cat, li), q) ||
           str_contains_nocase(base_i18n_locale_name_en(&ext->cat, li), q) ||
           str_contains_nocase(base_i18n_locale_name_native(&ext->cat, li), q);
}

static inline i32 note_i18n_nth_matching_opt(const NoteApp *app, Str q, i32 target_row, i32 *out_total) {
    i32 opt_cnt = note_i18n_opt_count(app);
    i32 idx = 0;
    i32 found = IDX_NONE;
    for (i32 i = 0; i < opt_cnt; ++i) {
        if (note_i18n_opt_matches(app, i, q)) {
            if (idx == target_row) found = i;
            idx++;
        }
    }
    if (out_total) *out_total = idx;
    return found;
}

static inline b32 note_i18n_opt_is_saved_cur(const NoteApp *app, i32 opt_idx) {
    if (!app) return 0;
    if (note_i18n_is_auto(app)) return opt_idx == 0;
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) return opt_idx == 1;
    i32 pref_idx = base_i18n_match_locale(&ext->cat, str_from_cstr(app->ui_lang_pref));
    return opt_idx == (pref_idx + 1);
}

static inline void note_i18n_commit_opt(NoteApp *app, i32 opt_idx) {
    if (!app) return;
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (opt_idx <= 0 || !ext || !ext->cat_ready) {
        cstr_copy_cstr(app->ui_lang_pref, (isize)sizeof(app->ui_lang_pref), "auto");
        app->ui_lang_idx = note_i18n_opt_lang_idx(app, 0);
    } else {
        i32 li = note_i18n_opt_lang_idx(app, opt_idx);
        Str code = base_i18n_locale_code(&ext->cat, li);
        cstr_copy(app->ui_lang_pref, (isize)sizeof(app->ui_lang_pref), (code.len > 0) ? code : STR("en"));
        app->ui_lang_idx = li;
    }
    app->fast_paint.valid = 0;
}

static inline Str note_i18n_ellipsize(Arena *a, OS_FontStyle st, i32 px, Str s, i32 max_w) {
    if (s.len <= 0 || max_w <= 0 || os_text_width(st, px, s) <= max_w) return s;
    Str ell = STR("\xE2\x80\xA6");
    i32 ew = os_text_width(st, px, ell);
    if (ew >= max_w) return ell;
    const u8 *p = s.data;
    const u8 *end = s.data + s.len;
    isize fit = 0;
    while (p < end) {
        const u8 *next = p;
        (void)utf8_next(&next, end);
        if (next <= p) break;
        isize nlen = (isize)(next - s.data);
        if (os_text_width(st, px, str_slice(s, 0, nlen)) + ew > max_w) break;
        p = next;
        fit = nlen;
    }
    return str_fmt(a, "%.*s\xE2\x80\xA6", (i32)fit, s.cdata);
}

static inline void note_i18n_close_lang_sub(NoteApp *app) {
    app->preview_kind = PREVIEW_NONE;
    app->settings_sub_open = SETTINGS_SUB_NONE;
    app->pop_pinned = 0;
    app->pop_kbd_idx = IDX_NONE;
    if (app->focus == FOCUS_LANG_SEARCH) app->focus = FOCUS_EDITOR;
}

static inline i32 note_i18n_lang_sub_h(const NoteApp *app, f32 z, i32 avail_h) {
    i32 pad = ui_sc(z, NOTE_I18N_SUB_PAD_DP, NOTE_I18N_SUB_PAD_MIN);
    i32 sbox = ui_sc(z, NOTE_I18N_SUB_SBOX_DP, NOTE_I18N_SUB_SBOX_MIN);
    i32 gap = ui_sc(z, NOTE_I18N_SUB_GAP_DP, NOTE_I18N_SUB_PAD_MIN);
    i32 row = ui_sc(z, NOTE_I18N_SUB_ROW_DP, NOTE_I18N_SUB_ROW_MIN);
    i32 want = pad * 2 + sbox + gap + note_i18n_opt_count(app) * row;
    return i32_min(want, i32_max(NOTE_I18N_SUB_MIN_H, avail_h - NOTE_I18N_SUB_EDGE_PAD));
}

static inline void note_i18n_scroll_to_row(ScrollState *sc, i32 idx, i32 total, i32 row_h, i32 view_h, b32 smooth) {
    if (!sc || idx < 0 || total <= 0 || row_h <= 0 || view_h <= 0) return;
    f32 max_s = f32_max(0.0f, (f32)(total * row_h) - (f32)view_h);
    f32 top = (f32)(idx * row_h), bot = top + (f32)row_h;
    if (top < sc->target_y) smooth_scroll_jump(sc, top, max_s, smooth);
    else if (bot > sc->target_y + (f32)view_h) smooth_scroll_jump(sc, bot - (f32)view_h, max_s, smooth);
}

static inline b32 note_i18n_handle_lang_input(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_SETTINGS || app->settings_sub_open != SETTINGS_SUB_LANG) return 0;
    NoteExtUiState *ext = note_ext_ui_mut(app);
    if (!ext) return 0;
    b32 consumed = 0, submit = 0;
    if (app->focus == FOCUS_LANG_SEARCH && (inp->text_len > 0 || inp->key_count > 0)) {
        b32 nav_only = (inp->text_len == 0 && inp->key_count > 0);
        for (isize i = 0; nav_only && i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k != OS_KEY_UP && k != OS_KEY_DOWN && k != OS_KEY_RETURN &&
                k != OS_KEY_ESCAPE && k != OS_KEY_HOME && k != OS_KEY_END) nav_only = 0;
        }
        if (!nav_only && textbox_handle_input(&ext->lang_search_box, inp, &app->frame, &submit)) {
            mem_zero(&ext->lang_sel_scroll, sizeof(ext->lang_sel_scroll));
            app->pop_kbd_idx = IDX_NONE;
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (!nav_only && inp->text_len > 0) consumed = 1;
    }
    Str q = str_trim(textbox_str(&ext->lang_search_box));
    i32 total = 0;
    (void)note_i18n_nth_matching_opt(app, q, IDX_NONE, &total);
    f32 z = note_app_effective_scale(app);
    i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
    i32 pad = ui_sc(z, NOTE_I18N_SUB_PAD_DP, NOTE_I18N_SUB_PAD_MIN);
    i32 sbox = ui_sc(z, NOTE_I18N_SUB_SBOX_DP, NOTE_I18N_SUB_SBOX_MIN);
    i32 gap = ui_sc(z, NOTE_I18N_SUB_GAP_DP, NOTE_I18N_SUB_PAD_MIN);
    i32 row_h = ui_sc(z, NOTE_I18N_SUB_ROW_DP, NOTE_I18N_SUB_ROW_MIN);
    i32 view_h = i32_max(row_h, note_i18n_lang_sub_h(app, z, win_h) - pad * 2 - sbox - gap);
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_ESCAPE) {
            if (app->preview_kind == PREVIEW_LANG) {
                app->ui_lang_idx = app->preview_orig_lang;
                app->fast_paint.valid = 0;
            }
            note_i18n_close_lang_sub(app);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if ((k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_HOME || k == OS_KEY_END) && total > 0) {
            if (k == OS_KEY_HOME) app->pop_kbd_idx = 0;
            else if (k == OS_KEY_END) app->pop_kbd_idx = total - 1;
            else {
                i32 d = (k == OS_KEY_DOWN) ? 1 : -1;
                if (app->pop_kbd_idx < 0 || app->pop_kbd_idx >= total) app->pop_kbd_idx = (d > 0) ? 0 : (total - 1);
                else app->pop_kbd_idx = (app->pop_kbd_idx + d + total) % total;
            }
            note_i18n_scroll_to_row(&ext->lang_sel_scroll, app->pop_kbd_idx, total, row_h, view_h, app->scroll_smooth);
            i32 opt = note_i18n_nth_matching_opt(app, q, app->pop_kbd_idx, 0);
            if (opt >= 0 && app->preview_kind == PREVIEW_LANG) {
                app->ui_lang_idx = note_i18n_opt_lang_idx(app, opt);
                app->fast_paint.valid = 0;
            }
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_RETURN || submit) {
            i32 target = (app->pop_kbd_idx >= 0) ? app->pop_kbd_idx : 0;
            i32 pick = note_i18n_nth_matching_opt(app, q, target, 0);
            if (pick < 0 && target > 0) pick = note_i18n_nth_matching_opt(app, q, 0, 0);
            if (pick >= 0) {
                note_i18n_commit_opt(app, pick);
                note_app_mark_config_dirty(app, 1, now_sec);
                note_i18n_close_lang_sub(app);
                if (out_redraw) *out_redraw = 1;
            }
            return 1;
        }
    }
    return consumed;
}

static inline void note_i18n_draw_lang_submenu(NoteUi *ui, ChromeAnchors *ca, Rect sub_r, UiFrame *puf,
                                               b32 pop_allow_click, b32 in_sub) {
    NoteApp *app = ui->app;
    NoteExtUiState *ext = note_ext_ui_mut(app);
    if (!ext) return;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = puf->scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, NOTE_I18N_SUB_PAD_DP, NOTE_I18N_SUB_PAD_MIN);
    i32 sbox_h = ui_sc(z, NOTE_I18N_SUB_SBOX_DP, NOTE_I18N_SUB_SBOX_MIN);
    i32 lgap = ui_sc(z, NOTE_I18N_SUB_GAP_DP, NOTE_I18N_SUB_PAD_MIN);
    i32 sb_w = ui_sc(z, NOTE_I18N_SUB_SB_DP, NOTE_I18N_SUB_SB_MIN);
    i32 row_h = ui_sc(z, NOTE_I18N_SUB_ROW_DP, NOTE_I18N_SUB_ROW_MIN);
    i32 tpad = ui_sc(z, NOTE_I18N_SUB_TPAD_DP, NOTE_I18N_SUB_TPAD_MIN);

    Rect inner = rect_pad(sub_r, pad);
    Rect search_r = rect_cut_top(&inner, sbox_h);
    Rect clr_r = {0};
    if (ext->lang_search_box.len > 0 && search_r.w > search_r.h * 2) {
        clr_r = rect_cut_right(&search_r, search_r.h);
        (void)rect_cut_right(&search_r, NOTE_I18N_SUB_CLR_GAP);
    }
    if (ui_textbox(puf, search_r, &ext->lang_search_box, note_tr(app, STR("Search languages\xE2\x80\xA6")),
                   app->focus == FOCUS_LANG_SEARCH)) {
        app->focus = FOCUS_LANG_SEARCH;
        if (ca) ca->textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }
    if (clr_r.w > 0 && ui_icon_button(puf, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 0).clicked) {
        textbox_clear(&ext->lang_search_box);
        mem_zero(&ext->lang_sel_scroll, sizeof(ext->lang_sel_scroll));
        app->pop_kbd_idx = IDX_NONE;
        app->focus = FOCUS_LANG_SEARCH;
        if (ca) ca->textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_top(&inner, lgap);
    Str q = str_trim(textbox_str(&ext->lang_search_box));
    i32 opt_cnt = note_i18n_opt_count(app), match_cnt = 0;
    (void)note_i18n_nth_matching_opt(app, q, IDX_NONE, &match_cnt);
    f32 tot_h = (f32)(match_cnt * row_h);
    b32 need_sb = (tot_h > (f32)inner.h + 1.0f) ? 1 : 0;
    Rect list_sb = need_sb ? rect_cut_right(&inner, sb_w) : rect_make(0, 0, 0, 0);
    if (need_sb) (void)rect_cut_right(&inner, NOTE_I18N_SUB_CLR_GAP);
    Rect list_r = inner;
    if (list_r.w < 1 || list_r.h < 1) return;

    f32 max_s = f32_max(0.0f, tot_h - (f32)list_r.h);
    if (f32_abs(inp->scroll_y) > NOTE_I18N_SCROLL_EPS && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y)) {
        f32 mult = app->scroll_override ? app->scroll_speed : f32_max(NOTE_I18N_SCROLL_MIN_M, app->os_scroll_mult);
        f32 step = inp->scroll_y * NOTE_I18N_SUB_WHEEL_DP * z * mult;
        smooth_scroll_jump(&ext->lang_sel_scroll, ext->lang_sel_scroll.target_y + step,
                           max_s, app->scroll_smooth);
        *ui->f.needs_redraw = 1;
    }
    if (smooth_scroll_step(&ext->lang_sel_scroll, max_s, ui->f.dt, app->scroll_smooth)) {
        app->animating = 1;
        *ui->f.needs_redraw = 1;
    }

    b32 any_row_hot = ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);
    UiFrame list_f = *puf;
    list_f.allow_input = pop_allow_click && any_row_hot;
    i32 hovered_opt = IDX_NONE, clicked_opt = IDX_NONE, draw_i = 0;

    canvas_push_clip(c, list_r);
    if (match_cnt == 0) {
        draw_text(c, OS_FONT_REGULAR, f12, list_r.x + tpad, list_r.y + (row_h - fm12.line_height) / 2,
                  note_tr(app, STR("No matching languages")), ui->th->muted_text);
    }
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)ext->lang_sel_scroll.cur_y, list_r.w, (i32)tot_h);
    for (i32 i = 0; i < opt_cnt; ++i) {
        if (!note_i18n_opt_matches(app, i, q)) continue;
        Rect rr = rect_cut_top(&row_rem, row_h);
        i32 ridx = draw_i++;
        if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
        Str right_s = STR_EMPTY;
        Str raw_lbl = note_i18n_opt_label(app, i, &right_s);
        i32 rw = (right_s.len > 0) ? os_text_width(OS_FONT_REGULAR, f12, right_s) : 0;
        Str lbl = note_i18n_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_lbl,
                                      i32_max(NOTE_I18N_SUB_ROW_MIN, rr.w - tpad * 2 - (rw > 0 ? (rw + tpad) : 0)));
        b32 is_sel = note_i18n_opt_is_saved_cur(app, i);
        b32 row_sel = (app->pop_kbd_idx >= 0) ? (app->pop_kbd_idx == ridx) : is_sel;
        UiBtnResult rres = ui_list_row(&list_f, rr, lbl, right_s, f12, row_sel, pop_allow_click);
        if (rres.hovered) hovered_opt = i;
        if (rres.clicked) clicked_opt = i;
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &ext->lang_sel_scroll);

    if (clicked_opt >= 0) {
        note_i18n_commit_opt(app, clicked_opt);
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        note_i18n_close_lang_sub(app);
        *ui->f.needs_redraw = 1;
    } else if (app->preview_kind == PREVIEW_LANG) {
        i32 want_lang = app->ui_lang_idx;
        if (hovered_opt >= 0) want_lang = note_i18n_opt_lang_idx(app, hovered_opt);
        else if (app->pop_kbd_idx >= 0) {
            i32 ko = note_i18n_nth_matching_opt(app, q, app->pop_kbd_idx, 0);
            if (ko >= 0) want_lang = note_i18n_opt_lang_idx(app, ko);
        } else if (!in_sub) want_lang = app->preview_orig_lang;
        if (want_lang != app->ui_lang_idx) {
            app->ui_lang_idx = want_lang;
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
    }
}

#ifdef NOTE_I18N_IMPL

#include "gen/i18n_blob.h"

void note_i18n_apply_pref(NoteApp *app) {
    if (!app) return;
    const NoteExtUiState *ext = note_ext_ui_const(app);
    if (!ext || !ext->cat_ready) {
        app->ui_lang_idx = 0;
        return;
    }
    Str pref = str_trim(str_from_cstr(app->ui_lang_pref));
    if (pref.len <= 0 || str_eq_nocase(pref, STR("auto"))) {
        i32 det = ext->detected_lang_idx;
        i32 lcnt = base_i18n_locale_count(&ext->cat);
        app->ui_lang_idx = (det >= 0 && det < lcnt) ? det : 0;
    } else {
        app->ui_lang_idx = base_i18n_match_locale(&ext->cat, pref);
    }
}

void note_i18n_init(NoteApp *app) {
    if (!app) return;
    NoteExtUiState *ext = note_ext_ui_mut(app);
    if (!ext) return;
    if (!ext->cat_ready) {
        isize arena_sz = (isize)NOTE_I18N_RAW_LEN + (isize)NOTE_I18N_ARENA_PAD;
        ext->cat_arena = arena_create(arena_sz);
        ext->cat_ready = base_i18n_open_zlib(kNoteI18nZlib, (isize)NOTE_I18N_ZLIB_LEN,
                                             (isize)NOTE_I18N_RAW_LEN, &ext->cat_arena, &ext->cat);
    }
    char loc[NOTE_OVL_AUTHOR_CAP];
    loc[0] = 0;
    if (ext->cat_ready && os_detect_ui_locale(loc, (isize)sizeof(loc)) && loc[0]) {
        ext->detected_lang_idx = base_i18n_match_locale(&ext->cat, str_from_cstr(loc));
    } else {
        ext->detected_lang_idx = 0;
    }
    if (!app->ui_lang_pref[0]) {
        cstr_copy_cstr(app->ui_lang_pref, (isize)sizeof(app->ui_lang_pref), "auto");
    }
    note_i18n_apply_pref(app);
}

void note_i18n_free(NoteApp *app) {
    if (!app || !app->ext_ui) return;
    NoteExtUiState *ext = (NoteExtUiState *)app->ext_ui;
    arena_destroy(&ext->cat_arena);
    os_mem_free(ext);
    app->ext_ui = 0;
    app->ui_lang_idx = 0;
}

#endif
