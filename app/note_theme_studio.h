#pragma once

/*
 * app/note_theme_studio.h — Smart Oklab Theme Studio Modal (POP_THEME_STUDIO, Pure C11).
 *
 * Included by app/note_popovers.c. Heap-allocated state on app->theme_studio (Win64 stack safe).
 * High-level perceptual Oklab controls mathematically derive all 36 ThemePalette tokens live,
 * with an expandable 36-token swatch drawer, embedded Okhsl/Okhsv/OKLCH color picker,
 * Godot/Blender per-control revert arrows, and single-file .ini Save / Export / Import.
 */

#include "widgets/w_color_picker.h"

enum {
    TS_TOKEN_COUNT    = 36,   TS_SLIDER_COUNT  = 6,    TS_POL_COUNT     = 2,
    TS_DEF_SEL_TOK    = 13,   TS_MIN_W         = 560,  TS_MIN_H         = 400,
    TS_PAD_MIN        = 8,    TS_GAP_MIN       = 5,    TS_ROW_MIN_H     = 20,
    TS_SW_ROW_MIN_H   = 22,   TS_BTN_MIN_H     = 22,   TS_REV_MIN_W     = 18,
    TS_SB_MIN_W       = 8,    TS_LEFT_MIN_W    = 240,  TS_PREV_MIN_H    = 112,
    TS_PICK_MIN_H     = 210,  TS_NAME_CAP      = 64,   TS_EXT_PAD       = 8,
    TS_STATUS_CAP     = 128,
    TS_INI_OUT_CAP    = 16384, TS_INI_MAX_READ = 64 * 1024,
    TS_HEX_SHIFT      = 4,    TS_HEX_MASK      = 0xFu, TS_VAL_MIN_W     = 36,
    TS_LBL_MIN_W      = 82,   TS_POL_LBL_MIN_W = 68,   TS_REV_MIN_MUL   = 3,
    TS_PREV_MIN_DIM   = 40,   TS_PREV_TAB_H    = 18,   TS_PREV_TAB_MAXW = 92,
    TS_PREV_GUT_W     = 28,   TS_PREV_PAD      = 6,    TS_PREV_STAT_H   = 16,
    TS_PREV_BTN_W     = 54,   TS_PREV_BTN_PX   = 4,    TS_PREV_STAT_X1  = 28,
    TS_PREV_STAT_X2   = 58,   TS_PREV_LINES    = 4,    TS_TITLE_MIN_W   = 120,
    TS_SL_BASE_HUE    = 0,    TS_SL_SURF_C     = 1,    TS_SL_ACC_HUE    = 2,
    TS_SL_ACC_C       = 3,    TS_SL_CONTRAST   = 4,    TS_SL_SYN_VIB    = 5,
    TS_CHEV_DP        = 10,   TS_CHEV_MIN      = 8,
};

typedef struct {
    f32 w, h, pad, gap, row_h, sw_row_h, btn_h, rev_w, left_ratio, prev_h, eps;
} NoteTsDims;

static const NoteTsDims kTsD = {
    780.0f, 560.0f, 12.0f, 6.0f, 22.0f, 24.0f, 24.0f, 20.0f, 0.46f, 136.0f, 0.0005f,
};
static const f64 TS_FORCE_RELOAD_SEC = -1.0;

typedef struct {
    const char *label, *fmt;
    f32         min_v, max_v, def_v;
} NoteTsSliderSpec;

static const NoteTsSliderSpec kTsSliders[TS_SLIDER_COUNT] = {
    { "Base Hue",        "%.0f\xC2\xB0", 0.0f,   360.0f, 235.0f },
    { "Surface Tint",    "%.3f",         0.0f,   0.060f, 0.014f },
    { "Accent Hue",      "%.0f\xC2\xB0", 0.0f,   360.0f, 232.0f },
    { "Accent Vibrancy", "%.3f",         0.040f, 0.220f, 0.110f },
    { "Contrast",        "%.2fx",        0.75f,  1.25f,  1.00f  },
    { "Syntax Vibrancy", "%.2fx",        0.50f,  1.40f,  1.00f  },
};

typedef struct {
    f32 bg_base, bg_cs, bg_lo, bg_hi, bg_cmul;
    f32 tx_base, tx_cs, tx_lo, tx_hi, tx_cmul;
    f32 mt_base, mt_cs, mt_lo, mt_hi, mt_cmul;
    f32 gt_base, gt_cs, gt_lo, gt_hi, gt_cmul;
    f32 ac_base, ac_cs, ac_lo, ac_hi, afg_l, afg_c;
    f32 sy_base, sy_cs, sy_lo, sy_hi;
    f32 cm_base, cm_cs, cm_lo, cm_hi, cm_cmul;
    f32 d_gut, d_gbdr, d_cur, d_tab, d_bar, d_hov, d_act, d_inp, d_ibdr, d_ws, d_stk, d_sth, d_shh;
    f32 c_gut, c_bdr, c_cur, c_tab, c_bar, c_hov, c_act, c_inp, c_ws, c_sth;
    f32 sel_dl, find_l, find_c, find_h, fcur_l, fcur_c, fcur_h;
    f32 dng_l, dng_c, dng_h, suc_l, suc_c, suc_h;
    f32 syn_dl[SYN_KIND_COUNT], syn_c[SYN_KIND_COUNT], syn_h[SYN_KIND_COUNT];
    u8  sel_a, find_a, fcur_a;
} NoteTsPolSpec;

static const NoteTsPolSpec kTsPol[TS_POL_COUNT] = {
    { /* Dark */
        0.200f, -0.080f, 0.100f, 0.300f, 1.00f,
        0.910f,  0.160f, 0.760f, 0.990f, 0.45f,
        0.700f,  0.120f, 0.560f, 0.850f, 0.50f,
        0.520f,  0.100f, 0.400f, 0.680f, 0.45f,
        0.480f,  0.060f, 0.380f, 0.620f, 0.970f, 0.008f,
        0.780f,  0.080f, 0.660f, 0.880f,
        0.570f,  0.080f, 0.460f, 0.700f, 0.70f,
        -0.025f, 0.095f, 0.035f, -0.042f, 0.030f, 0.095f, 0.060f, -0.020f, 0.145f, 0.130f, -0.025f, 0.095f, 0.185f,
        0.90f, 0.95f, 1.05f, 0.85f, 1.00f, 1.15f, 1.10f, 0.90f, 0.85f, 1.10f,
        0.00f, 0.76f, 0.13f, 85.0f, 0.72f, 0.16f, 54.0f,
        0.67f, 0.165f, 23.0f, 0.70f, 0.130f, 148.0f,
        { 0.0f, 0.00f, 0.03f, 0.00f, -0.01f, 0.0f, -0.02f, -0.01f, 0.0f },
        { 0.0f, 0.115f, 0.105f, 0.110f, 0.115f, 0.0f, 0.095f, 0.105f, 0.0f },
        { 0.0f, 305.0f, 82.0f, 138.0f, 52.0f, 0.0f, 198.0f, 238.0f, 0.0f },
        118, 88, 148,
    },
    { /* Light */
        0.985f,  0.030f, 0.920f, 0.998f, 0.55f,
        0.210f, -0.140f, 0.080f, 0.340f, 0.55f,
        0.420f, -0.100f, 0.280f, 0.540f, 0.50f,
        0.540f, -0.100f, 0.400f, 0.640f, 0.45f,
        0.470f, -0.060f, 0.360f, 0.560f, 0.985f, 0.006f,
        0.460f, -0.080f, 0.340f, 0.560f,
        0.560f, -0.080f, 0.440f, 0.660f, 0.60f,
        -0.022f, -0.115f, -0.028f, -0.055f, -0.032f, -0.075f, -0.110f, 0.000f, -0.185f, -0.160f, -0.045f, -0.170f, -0.280f,
        0.65f, 0.85f, 0.70f, 0.75f, 0.65f, 0.90f, 0.95f, 0.55f, 0.70f, 0.85f,
        0.03f, 0.80f, 0.14f, 85.0f, 0.70f, 0.16f, 54.0f,
        0.46f, 0.160f, 23.0f, 0.46f, 0.130f, 148.0f,
        { 0.0f, 0.00f, 0.02f, 0.00f, 0.01f, 0.0f, 0.00f, -0.01f, 0.0f },
        { 0.0f, 0.140f, 0.125f, 0.125f, 0.140f, 0.0f, 0.110f, 0.125f, 0.0f },
        { 0.0f, 310.0f, 68.0f, 145.0f, 42.0f, 0.0f, 202.0f, 242.0f, 0.0f },
        56, 108, 148,
    },
};

typedef struct {
    const char *key, *label;
    usize       off;
    b32         has_alpha;
} NoteTsTokenSpec;

#define TS_OFF(field) ((usize)__builtin_offsetof(ThemePalette, field))

static const NoteTsTokenSpec kNoteTsTokens[TS_TOKEN_COUNT] = {
    { "bg", "Editor Background", TS_OFF(bg), 0 }, { "gutter_bg", "Gutter Background", TS_OFF(gutter_bg), 0 },
    { "gutter_border", "Gutter Border", TS_OFF(gutter_border), 0 }, { "gutter_fg", "Gutter Line Numbers", TS_OFF(gutter_fg), 0 },
    { "gutter_cur_fg", "Gutter Current Line", TS_OFF(gutter_cur_fg), 0 }, { "cur_line_bg", "Current Line Fill", TS_OFF(cur_line_bg), 0 },
    { "tab_bg", "Tab Strip Background", TS_OFF(tab_bg), 0 }, { "bar_bg", "Panel / Bar Fill", TS_OFF(bar_bg), 0 },
    { "bar_border", "Panel / Bar Border", TS_OFF(bar_border), 0 }, { "hover_bg", "Hover Background", TS_OFF(hover_bg), 0 },
    { "active_bg", "Active Background", TS_OFF(active_bg), 0 }, { "input_bg", "Input Background", TS_OFF(input_bg), 0 },
    { "input_border", "Input Border", TS_OFF(input_border), 0 }, { "accent_bg", "Accent Background", TS_OFF(accent_bg), 0 },
    { "accent_fg", "Accent Foreground", TS_OFF(accent_fg), 0 }, { "text", "Primary Text", TS_OFF(text), 0 },
    { "muted_text", "Muted Text", TS_OFF(muted_text), 0 }, { "caret", "Editor Caret", TS_OFF(caret), 0 },
    { "sel_bg", "Selection Highlight", TS_OFF(sel_bg), 1 }, { "find_match_bg", "Find Match Highlight", TS_OFF(find_match_bg), 1 },
    { "find_cur_bg", "Active Find Match", TS_OFF(find_cur_bg), 1 }, { "ws_glyph", "Whitespace Glyphs", TS_OFF(ws_glyph), 0 },
    { "danger_fg", "Danger / Error Text", TS_OFF(danger_fg), 0 }, { "success_fg", "Success Text", TS_OFF(success_fg), 0 },
    { "scroll_track", "Scrollbar Track", TS_OFF(scroll_track), 0 }, { "scroll_thumb", "Scrollbar Thumb", TS_OFF(scroll_thumb), 0 },
    { "scroll_thumb_hot", "Scrollbar Thumb Hover", TS_OFF(scroll_thumb_hot), 0 }, { "syn_plain", "Syntax: Plain", TS_OFF(syn[SYN_PLAIN]), 0 },
    { "syn_keyword", "Syntax: Keyword", TS_OFF(syn[SYN_KEYWORD]), 0 }, { "syn_type", "Syntax: Type", TS_OFF(syn[SYN_TYPE]), 0 },
    { "syn_string", "Syntax: String", TS_OFF(syn[SYN_STRING]), 0 }, { "syn_number", "Syntax: Number", TS_OFF(syn[SYN_NUMBER]), 0 },
    { "syn_comment", "Syntax: Comment", TS_OFF(syn[SYN_COMMENT]), 0 }, { "syn_preproc", "Syntax: Preprocessor", TS_OFF(syn[SYN_PREPROC]), 0 },
    { "syn_func", "Syntax: Function", TS_OFF(syn[SYN_FUNC]), 0 }, { "syn_punct", "Syntax: Punctuation", TS_OFF(syn[SYN_PUNCT]), 0 },
};

typedef struct {
    b32          is_light, tokens_expanded, name_focused;
    i32          sel_token;
    f32          sliders[TS_SLIDER_COUNT];
    b32          drag_sliders[TS_SLIDER_COUNT];
    ScrollState  tok_scroll;
    WColorPicker picker;
    TextBox      name_box;
    b32          has_ovr[TS_TOKEN_COUNT];
    Color        ovr_col[TS_TOKEN_COUNT];
    ThemePalette derived, live;
    char         slug_buf[TS_NAME_CAP], label_buf[TS_NAME_CAP];
    char         status_msg[TS_STATUS_CAP];
    b32          status_err;
} NoteThemeStudio;

static Color note_ts_get_tok(const ThemePalette *pal, i32 idx) { return *(const Color *)((const u8 *)pal + kNoteTsTokens[idx].off); }
static void  note_ts_set_tok(ThemePalette *pal, i32 idx, Color c) { *(Color *)((u8 *)pal + kNoteTsTokens[idx].off) = c; }
static Color note_ts_ok(f32 l, f32 c, f32 h, u8 a) { return w_oklch_to_srgb(f32_clamp(0.0f, l, 1.0f), f32_max(0.0f, c), h, a); }

static void note_ts_sync_live(NoteThemeStudio *ts) {
    ts->live = ts->derived;
    for (i32 i = 0; i < TS_TOKEN_COUNT; ++i) {
        if (ts->has_ovr[i]) note_ts_set_tok(&ts->live, i, ts->ovr_col[i]);
    }
}

static void note_ts_sync_picker(NoteThemeStudio *ts) {
    if (ts->sel_token >= 0 && ts->sel_token < TS_TOKEN_COUNT) {
        Color cur = note_ts_get_tok(&ts->live, ts->sel_token);
        Color def = note_ts_get_tok(&ts->derived, ts->sel_token);
        w_color_picker_set(&ts->picker, cur, def, 1, kNoteTsTokens[ts->sel_token].has_alpha);
    }
}

static void note_ts_derive_palette(NoteThemeStudio *ts) {
    const NoteTsPolSpec *s = &kTsPol[ts->is_light ? 1 : 0];
    ThemePalette *p = &ts->derived;
    mem_zero(p, sizeof(*p));
    p->id = ts->slug_buf;
    p->label = ts->label_buf;

    f32 bh = ts->sliders[TS_SL_BASE_HUE];
    f32 sc = ts->sliders[TS_SL_SURF_C];
    f32 ah = ts->sliders[TS_SL_ACC_HUE];
    f32 ac = ts->sliders[TS_SL_ACC_C];
    f32 dc = ts->sliders[TS_SL_CONTRAST] - 1.0f;
    f32 sv = ts->sliders[TS_SL_SYN_VIB];

    f32 bg_l = f32_clamp(s->bg_lo, s->bg_base + s->bg_cs * dc, s->bg_hi);
    f32 tx_l = f32_clamp(s->tx_lo, s->tx_base + s->tx_cs * dc, s->tx_hi);
    f32 mt_l = f32_clamp(s->mt_lo, s->mt_base + s->mt_cs * dc, s->mt_hi);
    f32 gt_l = f32_clamp(s->gt_lo, s->gt_base + s->gt_cs * dc, s->gt_hi);
    f32 ac_l = f32_clamp(s->ac_lo, s->ac_base + s->ac_cs * dc, s->ac_hi);
    f32 sy_l = f32_clamp(s->sy_lo, s->sy_base + s->sy_cs * dc, s->sy_hi);
    f32 cm_l = f32_clamp(s->cm_lo, s->cm_base + s->cm_cs * dc, s->cm_hi);

    p->bg               = note_ts_ok(bg_l, sc * s->bg_cmul, bh, RGBA_MAX);
    p->gutter_bg        = note_ts_ok(bg_l + s->d_gut, sc * s->c_gut, bh, RGBA_MAX);
    p->gutter_border    = note_ts_ok(bg_l + s->d_gbdr, sc * s->c_bdr, bh, RGBA_MAX);
    p->gutter_fg        = note_ts_ok(gt_l, sc * s->gt_cmul, bh, RGBA_MAX);
    p->gutter_cur_fg    = note_ts_ok(tx_l, sc * s->tx_cmul, bh, RGBA_MAX);
    p->cur_line_bg      = note_ts_ok(bg_l + s->d_cur, sc * s->c_cur, bh, RGBA_MAX);
    p->tab_bg           = note_ts_ok(bg_l + s->d_tab, sc * s->c_tab, bh, RGBA_MAX);
    p->bar_bg           = note_ts_ok(bg_l + s->d_bar, sc * s->c_bar, bh, RGBA_MAX);
    p->bar_border       = p->gutter_border;
    p->hover_bg         = note_ts_ok(bg_l + s->d_hov, sc * s->c_hov, bh, RGBA_MAX);
    p->active_bg        = note_ts_ok(bg_l + s->d_act, sc * s->c_act, bh, RGBA_MAX);
    p->input_bg         = note_ts_ok(bg_l + s->d_inp, sc * s->c_inp, bh, RGBA_MAX);
    p->input_border     = note_ts_ok(bg_l + s->d_ibdr, sc * s->c_bdr, bh, RGBA_MAX);
    p->accent_bg        = note_ts_ok(ac_l, ac, ah, RGBA_MAX);
    p->accent_fg        = note_ts_ok(s->afg_l, s->afg_c, ah, RGBA_MAX);
    p->text             = note_ts_ok(tx_l, sc * s->tx_cmul, bh, RGBA_MAX);
    p->muted_text       = note_ts_ok(mt_l, sc * s->mt_cmul, bh, RGBA_MAX);
    p->caret            = p->text;
    p->sel_bg           = note_ts_ok(ac_l + s->sel_dl, ac, ah, s->sel_a);
    p->find_match_bg    = note_ts_ok(s->find_l, s->find_c, s->find_h, s->find_a);
    p->find_cur_bg      = note_ts_ok(s->fcur_l, s->fcur_c, s->fcur_h, s->fcur_a);
    p->ws_glyph         = note_ts_ok(bg_l + s->d_ws, sc * s->c_ws, bh, RGBA_MAX);
    p->danger_fg        = note_ts_ok(s->dng_l, s->dng_c * sv, s->dng_h, RGBA_MAX);
    p->success_fg       = note_ts_ok(s->suc_l, s->suc_c * sv, s->suc_h, RGBA_MAX);
    p->scroll_track     = note_ts_ok(bg_l + s->d_stk, sc * s->c_gut, bh, RGBA_MAX);
    p->scroll_thumb     = note_ts_ok(bg_l + s->d_sth, sc * s->c_sth, bh, RGBA_MAX);
    p->scroll_thumb_hot = note_ts_ok(bg_l + s->d_shh, sc * s->c_sth, bh, RGBA_MAX);

    p->syn[SYN_PLAIN]   = p->text;
    p->syn[SYN_COMMENT] = note_ts_ok(cm_l, sc * s->cm_cmul, bh, RGBA_MAX);
    p->syn[SYN_PUNCT]   = p->muted_text;
    for (i32 k = SYN_KEYWORD; k < SYN_PUNCT; ++k) {
        if (k == SYN_COMMENT) continue;
        p->syn[k] = note_ts_ok(sy_l + s->syn_dl[k], s->syn_c[k] * sv, s->syn_h[k], RGBA_MAX);
    }

    note_ts_sync_live(ts);
    note_ts_sync_picker(ts);
}

static void note_ts_reset_defaults(NoteThemeStudio *ts) {
    ts->is_light = 0;
    for (i32 i = 0; i < TS_SLIDER_COUNT; ++i) ts->sliders[i] = kTsSliders[i].def_v;
    mem_zero(ts->has_ovr, sizeof(ts->has_ovr));
    mem_zero(ts->ovr_col, sizeof(ts->ovr_col));
    mem_zero(ts->drag_sliders, sizeof(ts->drag_sliders));
    if (ts->sel_token < 0 || ts->sel_token >= TS_TOKEN_COUNT) ts->sel_token = TS_DEF_SEL_TOK;
    if (ts->name_box.len <= 0) textbox_set(&ts->name_box, STR("Custom Studio"));
    note_ts_derive_palette(ts);
}

static NoteThemeStudio *note_ts_ensure(NoteApp *app) {
    if (!app) return 0;
    if (!app->theme_studio) {
        NoteThemeStudio *ts = (NoteThemeStudio *)os_mem_calloc(1, sizeof(NoteThemeStudio));
        if (!ts) return 0;
        ts->sel_token = TS_DEF_SEL_TOK;
        textbox_set(&ts->name_box, STR("Custom Studio"));
        note_ts_reset_defaults(ts);
        app->theme_studio = ts;
    }
    return (NoteThemeStudio *)app->theme_studio;
}

void note_theme_studio_free(NoteApp *app) {
    if (!app || !app->theme_studio) return;
    os_mem_free(app->theme_studio);
    app->theme_studio = 0;
}

i32 note_theme_studio_sel_token_pub(const NoteApp *app);
i32 note_theme_studio_sel_token_pub(const NoteApp *app) {
    if (!app || !app->theme_studio) return IDX_NONE;
    return ((const NoteThemeStudio *)app->theme_studio)->sel_token;
}

void note_theme_studio_set_expanded_pub(NoteApp *app, b32 expanded);
void note_theme_studio_set_expanded_pub(NoteApp *app, b32 expanded) {
    NoteThemeStudio *ts = note_ts_ensure(app);
    if (ts) ts->tokens_expanded = expanded ? 1 : 0;
}

static void note_ts_sync_names(NoteThemeStudio *ts) {
    Str raw = str_trim(textbox_str(&ts->name_box));
    if (raw.len <= 0) raw = STR("Custom Studio");
    cstr_copy(ts->label_buf, (isize)sizeof(ts->label_buf), raw);
    isize slen = 0;
    for (isize i = 0; i < raw.len && slen + 1 < TS_NAME_CAP; ++i) {
        u8 ch = raw.data[i];
        if (ch >= 'A' && ch <= 'Z') ts->slug_buf[slen++] = (char)(ch + ('a' - 'A'));
        else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-') {
            ts->slug_buf[slen++] = (char)ch;
        } else if (slen > 0 && ts->slug_buf[slen - 1] != '_') {
            ts->slug_buf[slen++] = '_';
        }
    }
    while (slen > 0 && ts->slug_buf[slen - 1] == '_') slen--;
    if (slen <= 0) cstr_copy_cstr(ts->slug_buf, (isize)sizeof(ts->slug_buf), "custom_studio");
    else ts->slug_buf[slen] = 0;
}

static void note_ts_sb_hex_u8(StrBuf *sb, u8 v) {
    static const char kHex[] = "0123456789ABCDEF";
    sb_char(sb, kHex[(v >> TS_HEX_SHIFT) & TS_HEX_MASK]);
    sb_char(sb, kHex[v & TS_HEX_MASK]);
}

static isize note_ts_format_ini(NoteThemeStudio *ts, char *buf, isize cap) {
    note_ts_sync_names(ts);
    StrBuf sb = sb_from_buf(buf, cap);
    sb_fmt(&sb, "# NoteDesk Theme Studio (.ini)\nid = %s\nlabel = %s\nextends = %s\n\n",
           ts->slug_buf, ts->label_buf, ts->is_light ? "light" : "dark");
    for (i32 i = 0; i < TS_TOKEN_COUNT; ++i) {
        Color col = note_ts_get_tok(&ts->live, i);
        sb_fmt(&sb, "%s = #", kNoteTsTokens[i].key);
        note_ts_sb_hex_u8(&sb, col.r);
        note_ts_sb_hex_u8(&sb, col.g);
        note_ts_sb_hex_u8(&sb, col.b);
        if (kNoteTsTokens[i].has_alpha || col.a < RGBA_MAX) note_ts_sb_hex_u8(&sb, col.a);
        sb_char(&sb, '\n');
    }
    return sb.len;
}

static void note_ts_activate_saved_slug(NoteApp *app, const char *slug, f64 now_sec,
                                        const ThemePalette **io_th) {
    (void)now_sec;
    (void)note_data_layer_poll_reload(app, TS_FORCE_RELOAD_SEC);
    i32 total = note_theme_total_count(app);
    for (i32 i = 0; i < total; ++i) {
        const ThemePalette *th = note_theme_at(app, i);
        if (th && th->id && str_eq_nocase(str_from_cstr(th->id), str_from_cstr(slug))) {
            note_app_set_theme_idx(app, i);
            if (io_th) *io_th = note_app_theme(app);
            return;
        }
    }
}

static void note_ts_sanitize_slug(Str in, char *out, isize cap) {
    if (!out || cap <= 0) return;
    isize w = 0;
    for (isize i = 0; i < in.len && w + 1 < cap; ++i) {
        u8 ch = in.data[i];
        if (ch >= 'A' && ch <= 'Z') ch = (u8)(ch + ('a' - 'A'));
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-') {
            out[w++] = (char)ch;
        }
    }
    out[w] = 0;
    if (w == 0) cstr_copy_cstr(out, cap, "imported_theme");
}

static b32 note_ts_write_config_theme(NoteApp *app, const char *slug, const u8 *bytes, isize len,
                                      f64 now_sec, const ThemePalette **io_th) {
    if (!app->config_dir[0] || !bytes || len <= 0) return 0;
    char safe_slug[TS_NAME_CAP];
    note_ts_sanitize_slug(slug ? str_from_cstr(slug) : STR_EMPTY, safe_slug, (isize)sizeof(safe_slug));
    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    char *fpath = arena_push(sc.arena, char, PATH_CAP);
    cstr_fmt(dir, PATH_CAP, "%s/themes", app->config_dir);
    os_fs_mkdir_p(dir);
    cstr_fmt(fpath, PATH_CAP, "%s/%s.ini", dir, safe_slug);
    b32 ok = os_fs_write_file_atomic(fpath, bytes, len);
    scratch_end(sc);
    if (ok) note_ts_activate_saved_slug(app, safe_slug, now_sec, io_th);
    return ok;
}

static void note_ts_save_to_config(NoteApp *app, NoteThemeStudio *ts, f64 now_sec,
                                   const ThemePalette **io_th) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *ini = arena_push_raw(sc.arena, char, TS_INI_OUT_CAP);
    isize ilen = note_ts_format_ini(ts, ini, TS_INI_OUT_CAP);
    if (note_ts_write_config_theme(app, ts->slug_buf, (const u8 *)ini, ilen, now_sec, io_th)) {
        note_app_set_status_fmt(app, "Saved theme \"%s\" to themes/%s.ini", ts->label_buf, ts->slug_buf);
        cstr_fmt(ts->status_msg, TS_STATUS_CAP, "Saved %s", ts->label_buf);
        ts->status_err = 0;
    } else {
        note_app_set_status(app, "Failed to write theme .ini");
        cstr_copy_cstr(ts->status_msg, TS_STATUS_CAP, "Save failed");
        ts->status_err = 1;
    }
    scratch_end(sc);
}

static void note_ts_export_ini(NoteApp *app, NoteThemeStudio *ts) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *def_name = arena_push(sc.arena, char, TS_NAME_CAP + TS_EXT_PAD);
    char *out_path = arena_push(sc.arena, char, PATH_CAP);
    char *ini = arena_push_raw(sc.arena, char, TS_INI_OUT_CAP);
    isize ilen = note_ts_format_ini(ts, ini, TS_INI_OUT_CAP);
    cstr_fmt(def_name, TS_NAME_CAP + TS_EXT_PAD, "%s.ini", ts->slug_buf);
    const char *init_dir = app->last_open_dir[0] ? app->last_open_dir : app->config_dir;
    if (os_dialog_save_file("Export NoteDesk Theme (.ini)", init_dir, def_name, out_path, PATH_CAP) && out_path[0]) {
        b32 ok = (ilen > 0 && os_fs_write_file_atomic(out_path, (const u8 *)ini, ilen)) ? 1 : 0;
        note_app_set_status_fmt(app, ok ? "Exported theme to %s" : "Failed to export theme to %s", out_path);
        cstr_fmt(ts->status_msg, TS_STATUS_CAP, ok ? "Exported %s.ini" : "Export failed", ts->slug_buf);
        ts->status_err = ok ? 0 : 1;
    }
    scratch_end(sc);
}

static void note_ts_import_ini(NoteApp *app, NoteThemeStudio *ts, f64 now_sec,
                               const ThemePalette **io_th) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *in_path = arena_push(sc.arena, char, PATH_CAP);
    const char *init_dir = app->last_open_dir[0] ? app->last_open_dir : app->config_dir;
    if (!os_dialog_open_file("Import NoteDesk Theme (.ini)", init_dir, in_path, PATH_CAP) || !in_path[0]) {
        scratch_end(sc);
        return;
    }
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(in_path, TS_INI_MAX_READ, &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        note_app_set_status(app, "Failed to read theme .ini");
        cstr_copy_cstr(ts->status_msg, TS_STATUS_CAP, "Import failed");
        ts->status_err = 1;
        scratch_end(sc);
        return;
    }
    Str rem = str_make(data, len);
    Str id_s = STR_EMPTY;
    Str lbl_s = STR_EMPTY;
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str ln = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (ln.len == 0 || ln.data[0] == '#' || ln.data[0] == ';' || ln.data[0] == '[') continue;
        Cut kv = str_cut(ln, '=');
        if (!kv.ok) continue;
        Str k = str_trim(kv.head);
        Str v = str_trim(kv.tail);
        if (str_eq_nocase(k, STR("id")) && v.len > 0) id_s = v;
        else if (str_eq_nocase(k, STR("label")) && v.len > 0) lbl_s = v;
        else if (str_eq_nocase(k, STR("extends"))) ts->is_light = str_eq_nocase(v, STR("light")) ? 1 : 0;
    }
    textbox_set(&ts->name_box, lbl_s.len > 0 ? lbl_s : (id_s.len > 0 ? id_s : STR("Imported Theme")));
    note_ts_sync_names(ts);
    if (id_s.len > 0) note_ts_sanitize_slug(id_s, ts->slug_buf, (isize)sizeof(ts->slug_buf));
    else note_ts_sanitize_slug(str_from_cstr(ts->slug_buf), ts->slug_buf, (isize)sizeof(ts->slug_buf));
    (void)note_ts_write_config_theme(app, ts->slug_buf, data, len, now_sec, io_th);
    note_ts_derive_palette(ts);
    const ThemePalette *act = note_app_theme(app);
    if (act) {
        for (i32 i = 0; i < TS_TOKEN_COUNT; ++i) {
            Color ac = note_ts_get_tok(act, i);
            Color dc = note_ts_get_tok(&ts->derived, i);
            ts->has_ovr[i] = (ac.r != dc.r || ac.g != dc.g || ac.b != dc.b || ac.a != dc.a) ? 1 : 0;
            ts->ovr_col[i] = ac;
        }
        note_ts_derive_palette(ts);
    }
    note_app_set_status_fmt(app, "Imported theme \"%s\"", ts->label_buf);
    cstr_fmt(ts->status_msg, TS_STATUS_CAP, "Imported %s", ts->label_buf);
    ts->status_err = 0;
    os_mem_free(data);
    scratch_end(sc);
}

static Rect note_theme_studio_calc_rect(i32 win_w, i32 win_h, f32 z) {
    i32 pw = note_pop_fit_dim(z, kTsD.w, TS_MIN_W, win_w - POP_EDGE_PAD);
    i32 ph = note_pop_fit_dim(z, kTsD.h, TS_MIN_H, win_h - POP_EDGE_PAD);
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static b32 note_theme_studio_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_THEME_STUDIO) return 0;
    NoteThemeStudio *ts = note_ts_ensure(app);
    if (!ts) return 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) {
            if (ts->name_focused || ts->picker.hex_focused) {
                ts->name_focused = 0;
                ts->picker.hex_focused = 0;
            } else {
                note_app_close_popover(app, 0);
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    if (ts->name_focused) {
        b32 submit = 0;
        if (textbox_handle_input(&ts->name_box, inp, &app->frame, &submit) && out_redraw) {
            *out_redraw = 1;
        }
        if (submit) ts->name_focused = 0;
        return (inp->key_count > 0 || inp->text_len > 0) ? 1 : 0;
    }
    return (ts->picker.hex_focused && (inp->key_count > 0 || inp->text_len > 0)) ? 1 : 0;
}

static b32 note_ts_slider_row(NoteUi *ui, UiFrame *puf, Rect *col, i32 row_h, i32 gap, i32 rev_w,
                              i32 f11, Str label, const char *val_fmt, f32 *io_val, f32 min_v,
                              f32 max_v, f32 def_v, b32 *drag_flag) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, f11);
    Rect r = rect_cut_top(col, row_h);
    (void)rect_cut_top(col, gap / 2);
    b32 changed = 0;

    Rect rev_r = {0};
    if (r.w > rev_w * TS_REV_MIN_MUL) {
        rev_r = rect_cut_right(&r, rev_w);
        (void)rect_cut_right(&r, gap / 2);
    }
    Str max_txt = str_fmt(&ui->app->frame, val_fmt, (f64)max_v);
    i32 max_vw = os_text_width(OS_FONT_MONO, f11, max_txt);
    Rect val_r = rect_cut_right(&r, i32_max(TS_VAL_MIN_W, max_vw + 2));
    (void)rect_cut_right(&r, gap);
    i32 lbl_w = i32_min(r.w / 2, i32_max(TS_LBL_MIN_W, os_text_width(OS_FONT_REGULAR, f11, label) + TS_PREV_BTN_PX));
    Rect lbl_r = rect_cut_left(&r, lbl_w);
    (void)rect_cut_left(&r, gap);

    f32 nv = *io_val;
    if (ui_slider(puf, r, *io_val, min_v, max_v, drag_flag, &nv) && f32_abs(nv - *io_val) > kTsD.eps) {
        *io_val = nv;
        changed = 1;
    }
    b32 modified = (f32_abs(*io_val - def_v) > kTsD.eps) ? 1 : 0;
    if (modified && rev_r.w > 0 && ui_icon_button(puf, rev_r, DRAW_ICON_REFRESH, 1, 0, 0, 1).clicked && !changed) {
        *io_val = def_v;
        changed = 1;
    }

    Str val_txt = str_fmt(&ui->app->frame, val_fmt, (f64)*io_val);
    i32 vw = os_text_width(OS_FONT_MONO, f11, val_txt);
    i32 ty = r.y + (r.h - fm.line_height) / 2;
    draw_text(c, OS_FONT_REGULAR, f11, lbl_r.x, ty, label, th->muted_text);
    draw_text(c, OS_FONT_MONO, f11, val_r.x + val_r.w - vw, ty, val_txt, th->text);
    return changed;
}

static i32 note_ts_prev_seg(SwCanvas *c, i32 f11, i32 tx, i32 ty, Rect lr, Str txt, Color fg, Color bg) {
    i32 w = os_text_width(OS_FONT_MONO, f11, txt);
    if (bg.a > 0) draw_rect_fill(c, rect_make(tx, lr.y + 1, w, lr.h - 2), bg);
    draw_text(c, OS_FONT_MONO, f11, tx, ty, txt, fg);
    return tx + w;
}

static void note_ts_draw_live_preview(SwCanvas *c, const ThemePalette *pal, Rect r, i32 f11) {
    if (r.w < TS_PREV_MIN_DIM || r.h < TS_PREV_MIN_DIM) return;
    canvas_push_clip(c, r);
    draw_rect_fill(c, r, pal->bg);

    Rect rem = rect_pad(r, 1);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fmb = os_font_metrics(OS_FONT_BOLD, f11);
    i32 tab_h = i32_max(TS_PREV_TAB_H, fmb.line_height + TS_PREV_BTN_PX);
    Rect tab_bar = rect_cut_top(&rem, tab_h);
    draw_rect_fill(c, tab_bar, pal->tab_bg);
    Str tab_s = STR("theme.c");
    i32 tab_w = i32_min(tab_bar.w / 2, i32_max(TS_PREV_TAB_MAXW, os_text_width(OS_FONT_BOLD, f11, tab_s) + TS_PREV_PAD * 2));
    Rect t0 = rect_cut_left(&tab_bar, tab_w);
    draw_rect_fill(c, t0, pal->bg);
    draw_rect_fill(c, rect_get_top(t0, 2), pal->accent_bg);
    draw_text(c, OS_FONT_BOLD, f11, t0.x + TS_PREV_PAD, t0.y + (t0.h - fmb.line_height) / 2,
              tab_s, pal->text);
    Str acc_s = STR("Accent");
    i32 acc_tw = os_text_width(OS_FONT_BOLD, f11, acc_s);
    i32 acc_bw = i32_max(TS_PREV_BTN_W, acc_tw + TS_PREV_PAD * 2 + TS_PREV_BTN_PX * 2);
    if (tab_bar.w >= acc_bw + TS_PREV_PAD) {
        Rect ab = rect_pad_xy(rect_cut_right(&tab_bar, acc_bw), TS_PREV_BTN_PX, 2);
        draw_rect_fill(c, ab, pal->accent_bg);
        i32 ax = ab.x + i32_max(2, (ab.w - acc_tw) / 2);
        draw_text(c, OS_FONT_BOLD, f11, ax, ab.y + (ab.h - fmb.line_height) / 2,
                  acc_s, pal->accent_fg);
    }
    draw_rect_fill(c, rect_cut_top(&rem, 1), pal->bar_border);

    i32 stat_h = i32_max(TS_PREV_STAT_H, fm.line_height + 2);
    Rect stat = rect_cut_bottom(&rem, stat_h);
    draw_rect_fill(c, rect_cut_bottom(&rem, 1), pal->bar_border);
    draw_rect_fill(c, stat, pal->bar_bg);
    i32 sty = stat.y + (stat.h - fm.line_height) / 2;
    i32 sx = stat.x + TS_PREV_PAD;
    draw_text(c, OS_FONT_REGULAR, f11, sx, sty, STR("OK"), pal->success_fg);
    sx += i32_max(TS_PREV_STAT_X1, os_text_width(OS_FONT_REGULAR, f11, STR("OK")) + TS_PREV_PAD * 2);
    draw_text(c, OS_FONT_REGULAR, f11, sx, sty, STR("Err"), pal->danger_fg);
    sx += i32_max(TS_PREV_STAT_X2 - TS_PREV_STAT_X1, os_text_width(OS_FONT_REGULAR, f11, STR("Err")) + TS_PREV_PAD * 2);
    draw_text(c, OS_FONT_REGULAR, f11, sx, sty, STR("UTF-8 \xC2\xB7 LF"), pal->muted_text);

    i32 gut_w = i32_max(TS_PREV_GUT_W, os_text_width(OS_FONT_MONO, f11, STR("4")) + TS_PREV_PAD * 2);
    Rect gut = rect_cut_left(&rem, gut_w);
    draw_rect_fill(c, gut, pal->gutter_bg);
    draw_rect_fill(c, rect_cut_left(&rem, 1), pal->gutter_border);

    Color no_bg = rgba(0, 0, 0, 0);
    i32 lh = i32_max(fm.line_height + 2, rem.h / TS_PREV_LINES);
    for (i32 li = 0; li < TS_PREV_LINES && rem.h >= fm.line_height; ++li) {
        Rect lr = rect_cut_top(&rem, lh);
        if (li == 1) draw_rect_fill(c, lr, pal->cur_line_bg);
        char nb[TS_PREV_LINES] = { (char)('1' + li), 0, 0, 0 };
        i32 ty = lr.y + (lr.h - fm.line_height) / 2;
        draw_text(c, OS_FONT_MONO, f11, gut.x + TS_PREV_PAD, ty, str_from_cstr(nb),
                  (li == 1) ? pal->gutter_cur_fg : pal->gutter_fg);
        i32 tx = lr.x + TS_PREV_PAD;
        if (li == 0) {
            (void)note_ts_prev_seg(c, f11, tx, ty, lr, STR("#include \"oklab.h\"  // perceptual"), pal->syn[SYN_COMMENT], no_bg);
        } else if (li == 1) {
            tx = note_ts_prev_seg(c, f11, tx, ty, lr, STR("static "), pal->syn[SYN_KEYWORD], no_bg);
            tx = note_ts_prev_seg(c, f11, tx, ty, lr, STR("Color "), pal->syn[SYN_TYPE], no_bg);
            tx = note_ts_prev_seg(c, f11, tx, ty, lr, STR("mix_ok"), pal->syn[SYN_FUNC], pal->sel_bg);
            (void)note_ts_prev_seg(c, f11, tx, ty, lr, STR("(f32 l)"), pal->syn[SYN_PUNCT], no_bg);
        } else if (li == 2) {
            tx = note_ts_prev_seg(c, f11, tx, ty, lr, STR("  return "), pal->syn[SYN_KEYWORD], no_bg);
            tx = note_ts_prev_seg(c, f11, tx, ty, lr, STR("\"oklch\""), pal->syn[SYN_STRING], pal->find_match_bg);
            tx = note_ts_prev_seg(c, f11, tx, ty, lr, STR(" + "), pal->syn[SYN_PUNCT], no_bg);
            (void)note_ts_prev_seg(c, f11, tx, ty, lr, STR("42"), pal->syn[SYN_NUMBER], pal->find_cur_bg);
        } else {
            (void)note_ts_prev_seg(c, f11, tx, ty, lr, STR("#define CONTRAST_SAFE 1"), pal->syn[SYN_PREPROC], no_bg);
        }
    }
    canvas_pop_clip(c);
    draw_rect_outline(c, r, pal->bar_border, 1);
}

static void note_draw_theme_studio_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;
    NoteThemeStudio *ts = note_ts_ensure(app);
    if (!ts) return;

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    i32 pad = ui_sc(z, kTsD.pad, TS_PAD_MIN);
    i32 gap = ui_sc(z, kTsD.gap, TS_GAP_MIN);
    i32 row_h = ui_sc(z, kTsD.row_h, TS_ROW_MIN_H);
    i32 sw_h = ui_sc(z, kTsD.sw_row_h, TS_SW_ROW_MIN_H);
    i32 btn_h = ui_sc(z, kTsD.btn_h, TS_BTN_MIN_H);
    i32 rev_w = ui_sc(z, kTsD.rev_w, TS_REV_MIN_W);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, TS_SB_MIN_W);

    Rect client = {0};
    Rect hdr_r = {0};
    if (!note_pop_clipped_hdr_begin(ui, puf, pop_rect, z, &hdr_r, &client)) return;
    if (note_pop_hdr_btn(puf, th, &hdr_r, STR("Reset All"), pf.f11, 1, TS_TITLE_MIN_W)) {
        note_ts_reset_defaults(ts);
        ts->status_msg[0] = 0;
        ts->status_err = 0;
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
    }
    if (ts->status_msg[0]) {
        Str sm = str_from_cstr(ts->status_msg);
        i32 sw = os_text_width(OS_FONT_BOLD, pf.f11, sm) + pad * 2;
        if (hdr_r.w > sw + TS_TITLE_MIN_W) {
            Rect sr = rect_cut_right(&hdr_r, sw);
            Color sc = ts->status_err ? th->danger_fg : th->success_fg;
            draw_text(c, OS_FONT_BOLD, pf.f11, sr.x + pad,
                      sr.y + (sr.h - pf.fm11.line_height) / 2, sm, sc);
        }
    }
    note_pop_hdr_title(app, c, th, hdr_r, z, pf.f13, STR("Smart Oklab Theme Studio"));

    Rect body = rect_pad(client, pad);
    Rect foot = rect_cut_bottom(&body, btn_h);
    (void)rect_cut_bottom(&body, gap);
    draw_rect_fill(c, rect_cut_bottom(&body, 1), th->bar_border);
    (void)rect_cut_bottom(&body, gap);

    i32 w_imp = os_text_width(OS_FONT_REGULAR, pf.f11, STR("Import .ini\xE2\x80\xA6")) + pad * 2;
    i32 w_exp = os_text_width(OS_FONT_REGULAR, pf.f11, STR("Export .ini\xE2\x80\xA6")) + pad * 2;
    i32 w_sav = os_text_width(OS_FONT_BOLD, pf.f11, STR("Save Theme")) + pad * 2;
    Rect r_sav = rect_cut_right(&foot, w_sav);
    (void)rect_cut_right(&foot, gap);
    Rect r_exp = rect_cut_right(&foot, w_exp);
    (void)rect_cut_right(&foot, gap);
    Rect r_imp = rect_cut_right(&foot, w_imp);
    (void)rect_cut_right(&foot, gap);
    i32 nlbl_w = os_text_width(OS_FONT_REGULAR, pf.f11, STR("Name:")) + gap;
    Rect nlbl_r = rect_cut_left(&foot, nlbl_w);
    draw_text(c, OS_FONT_REGULAR, pf.f11, nlbl_r.x, nlbl_r.y + (nlbl_r.h - pf.fm11.line_height) / 2,
              STR("Name:"), th->muted_text);
    if (ui_textbox(puf, foot, &ts->name_box, STR("Theme name\xE2\x80\xA6"), ts->name_focused)) {
        ts->name_focused = 1;
        ts->picker.hex_focused = 0;
        *ui->f.needs_redraw = 1;
    } else if (puf->allow_input && ui->f.inp->btn_pressed[OS_MBTN_LEFT] &&
               !ui_region_contains(foot, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
        ts->name_focused = 0;
    }
    if (ui_button(puf, r_sav, STR("Save Theme"), pf.f11, 1, 1, 1, 0).clicked) {
        note_ts_save_to_config(app, ts, ui->now_sec, &ui->th);
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(puf, r_exp, STR("Export .ini\xE2\x80\xA6"), pf.f11, 1, 0, 0, 0).clicked) {
        note_ts_export_ini(app, ts);
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(puf, r_imp, STR("Import .ini\xE2\x80\xA6"), pf.f11, 1, 0, 0, 0).clicked) {
        note_ts_import_ini(app, ts, ui->now_sec, &ui->th);
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 left_w = i32_max(TS_LEFT_MIN_W, (i32)((f32)body.w * kTsD.left_ratio));
    Rect left = rect_cut_left(&body, left_w);
    (void)rect_cut_left(&body, gap);
    draw_rect_fill(c, rect_cut_left(&body, 1), th->bar_border);
    (void)rect_cut_left(&body, gap);
    Rect right = body;

    b32 dirty = 0;
    Rect pol_r = rect_cut_top(&left, row_h);
    (void)rect_cut_top(&left, gap);
    Rect pol_rev = {0};
    if (pol_r.w > rev_w * TS_REV_MIN_MUL) {
        pol_rev = rect_cut_right(&pol_r, rev_w);
        (void)rect_cut_right(&pol_r, gap / 2);
    }
    Rect pol_lbl = rect_cut_left(&pol_r, i32_max(TS_POL_LBL_MIN_W, os_text_width(OS_FONT_REGULAR, pf.f11, STR("Polarity")) + gap));
    draw_text(c, OS_FONT_REGULAR, pf.f11, pol_lbl.x, pol_lbl.y + (pol_lbl.h - pf.fm11.line_height) / 2,
              STR("Polarity"), th->muted_text);
    Rect dk_r = rect_cut_left(&pol_r, (pol_r.w - gap) / 2);
    (void)rect_cut_left(&pol_r, gap);
    if (ui_button(puf, dk_r, STR("Dark"), pf.f11, 1, !ts->is_light, !ts->is_light, 0).clicked && ts->is_light) {
        ts->is_light = 0;
        dirty = 1;
    }
    if (ui_button(puf, pol_r, STR("Light"), pf.f11, 1, ts->is_light, ts->is_light, 0).clicked && !ts->is_light) {
        ts->is_light = 1;
        dirty = 1;
    }
    if (ts->is_light && pol_rev.w > 0 && ui_icon_button(puf, pol_rev, DRAW_ICON_REFRESH, 1, 0, 0, 1).clicked) {
        ts->is_light = 0;
        dirty = 1;
    }

    for (i32 si = 0; si < TS_SLIDER_COUNT; ++si) {
        const NoteTsSliderSpec *sp = &kTsSliders[si];
        dirty |= note_ts_slider_row(ui, puf, &left, row_h, gap, rev_w, pf.f11,
                                    str_from_cstr(sp->label), sp->fmt, &ts->sliders[si],
                                    sp->min_v, sp->max_v, sp->def_v, &ts->drag_sliders[si]);
    }
    if (dirty) {
        note_ts_derive_palette(ts);
        ts->status_msg[0] = 0;
        ts->status_err = 0;
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_top(&left, gap / 2);
    i32 ovr_n = 0;
    for (i32 i = 0; i < TS_TOKEN_COUNT; ++i) {
        if (ts->has_ovr[i]) ovr_n++;
    }
    Rect drw_btn = rect_cut_top(&left, btn_h);
    Str drw_lbl = (ovr_n > 0)
                      ? str_fmt(&app->frame, "All Tokens (36) \xC2\xB7 %d custom", ovr_n)
                      : STR("All Tokens (36)");
    if (ui_button(puf, drw_btn, drw_lbl, pf.f11, 1, ts->tokens_expanded, 0, 0).clicked) {
        ts->tokens_expanded = !ts->tokens_expanded;
        *ui->f.needs_redraw = 1;
    }
    i32 csz = ui_sc(z, TS_CHEV_DP, TS_CHEV_MIN);
    Rect chev_r = rect_make(drw_btn.x + gap, drw_btn.y + (drw_btn.h - csz) / 2, csz, csz);
    draw_icon_aa(c, chev_r, ts->tokens_expanded ? DRAW_ICON_CHEVRON_DOWN : DRAW_ICON_CHEVRON_RIGHT,
                 ts->tokens_expanded ? th->text : th->muted_text);

    if (ts->tokens_expanded && left.h > sw_h) {
        (void)rect_cut_top(&left, gap / 2);
        f32 tot_h = (f32)(TS_TOKEN_COUNT * sw_h);
        Rect sb_r = {0};
        b32 need_sb = 0;
        UiFrame list_f = {0};
        if (note_pop_begin_scroll_list(ui, puf, &left, tot_h, sb_w, pop_allow_click,
                                       &ts->tok_scroll, &sb_r, &need_sb, &list_f)) {
            canvas_push_clip(c, left);
            Rect rrem = rect_make(left.x, left.y - (i32)ts->tok_scroll.cur_y, left.w, (i32)tot_h);
            for (i32 i = 0; i < TS_TOKEN_COUNT; ++i) {
                Rect rr = rect_cut_top(&rrem, sw_h);
                if (rr.y + rr.h <= left.y || rr.y >= left.y + left.h) continue;
                if (i == ts->sel_token) draw_rect_fill(c, rr, th->active_bg);
                Color cur = note_ts_get_tok(&ts->live, i);
                Color def = note_ts_get_tok(&ts->derived, i);
                b32 rev = 0;
                b32 clk = w_color_swatch_row(&list_f, puf->style, rr,
                                             str_from_cstr(kNoteTsTokens[i].label), cur, def, &rev);
                if (rev) {
                    ts->has_ovr[i] = 0;
                    note_ts_derive_palette(ts);
                    ts->status_msg[0] = 0;
                    ts->status_err = 0;
                    app->immediate_redraw = 1;
                    *ui->f.needs_redraw = 1;
                } else if (clk) {
                    ts->sel_token = i;
                    w_color_picker_set(&ts->picker, cur, def, 1, kNoteTsTokens[i].has_alpha);
                    app->immediate_redraw = 1;
                    *ui->f.needs_redraw = 1;
                }
            }
            canvas_pop_clip(c);
            if (need_sb) ui_scrollbar(puf, sb_r, tot_h, (f32)left.h, &ts->tok_scroll);
        }
    }

    i32 prev_h = i32_min(ui_sc(z, kTsD.prev_h, TS_PREV_MIN_H),
                         i32_max(TS_PREV_MIN_H, right.h - TS_PICK_MIN_H - row_h - gap * 2));
    Rect prev_r = rect_cut_top(&right, prev_h);
    note_ts_draw_live_preview(c, &ts->live, prev_r, pf.f11);
    (void)rect_cut_top(&right, gap);

    if (ts->sel_token >= 0 && ts->sel_token < TS_TOKEN_COUNT && right.h > row_h + gap) {
        Rect tok_hdr = rect_cut_top(&right, row_h);
        Str tlbl = str_fmt(&app->frame, "Token: %s (%s)",
                           kNoteTsTokens[ts->sel_token].label, kNoteTsTokens[ts->sel_token].key);
        draw_text(c, OS_FONT_BOLD, pf.f11, tok_hdr.x, tok_hdr.y + (tok_hdr.h - pf.fm11.line_height) / 2,
                  note_pop_ellipsize(&app->frame, OS_FONT_BOLD, pf.f11, tlbl, i32_max(1, tok_hdr.w)), th->text);
        b32 cp_rev = 0;
        if (w_color_picker_draw(puf, puf->style, &ts->picker, right, &app->frame, &cp_rev)) {
            ts->has_ovr[ts->sel_token] = cp_rev ? 0 : 1;
            if (!cp_rev) ts->ovr_col[ts->sel_token] = ts->picker.color;
            note_ts_sync_live(ts);
            ts->status_msg[0] = 0;
            ts->status_err = 0;
            app->immediate_redraw = 1;
            *ui->f.needs_redraw = 1;
        }
    }
    canvas_pop_clip(c);
}
