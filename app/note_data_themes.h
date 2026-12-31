#pragma once

/*
 * app/note_data_themes.h — Live-Reloading Data-Driven Themes (<config_dir>/themes/NAME.ini),
 * Tweaks (<config_dir>/tweaks.ini) & Data Layer Coordinator (Pure C11).
 * Included by app/note_config.c right after app/note_data_menus.h.
 * Zero libc, zero POSIX, zero math.h, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NDATA_MAX_THEMES     = 32,   NDATA_THEME_ID_CAP   = 64,   NDATA_THEME_LBL_CAP  = 64,
    NDATA_THEME_MAX_BYTE = 64 * 1024, NDATA_TWEAKS_MAX_B = 32 * 1024, NDATA_DIR_SCAN_CAP = 64,
    NDATA_HEX_RGB_SHORT  = 3,    NDATA_HEX_RGBA_SHORT = 4,    NDATA_HEX_RGB_LEN    = 6,
    NDATA_HEX_RGBA_LEN   = 8,    NDATA_HEX_SHIFT      = 4,    NDATA_HEX_DUP_MUL    = 17,
    NDATA_HEX_IDX_G      = 2,    NDATA_HEX_IDX_B      = 4,    NDATA_HEX_IDX_A      = 6,
    NDATA_RGBA_MIN_ARGS  = 3,    NDATA_RGBA_MAX_ARGS  = 4,    NDATA_OKLCH_ITERS    = 10,
    NDATA_INI_EXT_LEN    = 4,    NDATA_RGB_PFX_LEN    = 4,    NDATA_RGBA_PFX_LEN   = 5,
    NDATA_OKLCH_PFX_LEN  = 6,    NDATA_COLOR_ARG_CAP  = 4,    NDATA_RGB_CH         = 3,
};

static const f64 NDATA_PI           = 3.14159265358979323846;
static const f64 NDATA_HALF_PI      = 1.57079632679489661923;
static const f64 NDATA_DEG_FULL     = 360.0;
static const f64 NDATA_DEG_HALF     = 180.0;
static const f64 NDATA_PCT_DIV      = 100.0;
static const f64 NDATA_RGBA_MAX_F   = 255.0;
static const f64 NDATA_ROUND_HALF   = 0.5;
static const f64 NDATA_CBRT_TWO     = 2.0;
static const f64 NDATA_CBRT_THREE   = 3.0;
static const f64 NDATA_CBRT_INIT    = 0.8;
static const f64 NDATA_SIN_DEN[]    = { 6.0, 120.0, 5040.0, 362880.0, 39916800.0 };
static const f64 NDATA_COS_DEN[]    = { 2.0, 24.0, 720.0, 40320.0, 3628800.0 };
static const f64 NDATA_OK_LMS[NDATA_RGB_CH][2] = {
    {  0.3963377774,  0.2158037573 },
    { -0.1055613458, -0.0638541728 },
    { -0.0894841775, -1.2914855480 },
};
static const f64 NDATA_OK_RGB[NDATA_RGB_CH][NDATA_RGB_CH] = {
    {  4.0767416621, -3.3077115913,  0.2309699292 },
    { -1.2684380046,  2.6097574011, -0.3413193965 },
    { -0.0041960863, -0.7034186147,  1.7076147010 },
};
static const f64 NDATA_SRGB_CUT     = 0.0031308;
static const f64 NDATA_SRGB_LIN_MUL = 12.92;
static const f64 NDATA_SRGB_POW_MUL = 1.055;
static const f64 NDATA_SRGB_POW_SUB = 0.055;

typedef struct {
    b32          used;
    char         id[NDATA_THEME_ID_CAP];
    char         label[NDATA_THEME_LBL_CAP];
    char         file_name[OS_DIR_NAME_CAP];
    i64          mtime_sec;
    i64          size;
    u64          content_hash;
    ThemePalette palette;
} NoteDataThemeSlot;

typedef struct {
    NoteDataThemeSlot builtin_ovr[THEME_COUNT];
    NoteDataThemeSlot custom[NDATA_MAX_THEMES];
    i32               custom_count;
    u64               themes_sig;
    b32               themes_dir_present;
    NoteTweaks        base_tw;
    b32               has_base_tw;
    NoteDataFileStamp tweaks_stamp;
    NoteDataMenus     menus;
} NoteDataLayer;

static const NoteDataMenus *note_data_menus_get(const NoteApp *app) {
    if (!app || !app->data_layer) return 0;
    return &((const NoteDataLayer *)app->data_layer)->menus;
}

/* ---- Pure-C11 Freestanding Oklch -> sRGB Math (Zero math.h) ---- */

static f64 note_data_sqrt(f64 x) {
    if (x <= 0.0) return 0.0;
    f64 y = (x > 1.0) ? x : (NDATA_ROUND_HALF * (x + 1.0));
    for (i32 i = 0; i < NDATA_OKLCH_ITERS; ++i) y = NDATA_ROUND_HALF * (y + x / y);
    return y;
}

static f64 note_data_cbrt(f64 x) {
    if (x <= 0.0) return 0.0;
    f64 y = NDATA_CBRT_INIT;
    for (i32 i = 0; i < NDATA_OKLCH_ITERS; ++i) {
        y = (NDATA_CBRT_TWO * y + x / (y * y)) / NDATA_CBRT_THREE;
    }
    return y;
}

static void note_data_sincos_deg(f64 deg, f64 *out_sin, f64 *out_cos) {
    f64 turns = (f64)(i64)(deg / NDATA_DEG_FULL);
    f64 d = deg - turns * NDATA_DEG_FULL;
    if (d < 0.0) d += NDATA_DEG_FULL;
    f64 rad = d * (NDATA_PI / NDATA_DEG_HALF);
    f64 ss = 1.0;
    f64 cs = 1.0;
    if (rad > NDATA_PI) {
        rad -= NDATA_PI;
        ss = -1.0;
        cs = -1.0;
    }
    if (rad > NDATA_HALF_PI) {
        rad = NDATA_PI - rad;
        cs = -cs;
    }
    f64 x2 = rad * rad;
    f64 sp = 1.0;
    f64 cp = 1.0;
    f64 pw = x2;
    f64 sgn = -1.0;
    for (isize i = 0; i < countof(NDATA_SIN_DEN); ++i) {
        sp += sgn * pw / NDATA_SIN_DEN[i];
        cp += sgn * pw / NDATA_COS_DEN[i];
        pw *= x2;
        sgn = -sgn;
    }
    *out_sin = ss * rad * sp;
    *out_cos = cs * cp;
}

static u8 note_data_linear_to_srgb_u8(f64 lin) {
    f64 x = f64_clamp(0.0, lin, 1.0);
    f64 s = 0.0;
    if (x <= NDATA_SRGB_CUT) {
        s = NDATA_SRGB_LIN_MUL * x;
    } else {
        f64 t = note_data_cbrt(note_data_sqrt(note_data_sqrt(x)));
        f64 t2 = t * t;
        s = NDATA_SRGB_POW_MUL * (t2 * t2 * t) - NDATA_SRGB_POW_SUB;
    }
    return (u8)i32_clamp(0, (i32)(f64_clamp(0.0, s, 1.0) * NDATA_RGBA_MAX_F + NDATA_ROUND_HALF), RGBA_MAX);
}

static Color note_data_oklch_to_color(f64 lv, f64 cv, f64 h_deg, u8 alpha) {
    f64 sh = 0.0;
    f64 ch = 1.0;
    note_data_sincos_deg(h_deg, &sh, &ch);
    f64 a = cv * ch;
    f64 b = cv * sh;
    f64 lms[NDATA_RGB_CH];
    for (i32 i = 0; i < NDATA_RGB_CH; ++i) {
        f64 v = lv + NDATA_OK_LMS[i][0] * a + NDATA_OK_LMS[i][1] * b;
        lms[i] = v * v * v;
    }
    u8 ch_u8[NDATA_RGB_CH];
    for (i32 i = 0; i < NDATA_RGB_CH; ++i) {
        f64 lin = NDATA_OK_RGB[i][0] * lms[0] + NDATA_OK_RGB[i][1] * lms[1] + NDATA_OK_RGB[i][2] * lms[2];
        ch_u8[i] = note_data_linear_to_srgb_u8(lin);
    }
    return rgba(ch_u8[0], ch_u8[1], ch_u8[2], alpha);
}

/* ---- Color Value Parser (#RRGGBB, #RRGGBBAA, rgb(), rgba(), oklch()) ---- */

static b32 note_data_hex_byte(u8 hi_c, u8 lo_c, u8 *out) {
    i32 hi = str_hex_val(hi_c);
    i32 lo = str_hex_val(lo_c);
    if (hi < 0 || lo < 0) return 0;
    *out = (u8)((hi << NDATA_HEX_SHIFT) | lo);
    return 1;
}

static u8 note_data_unit_u8(f64 v) {
    return (u8)i32_clamp(0, (i32)(f64_clamp(0.0, v, 1.0) * NDATA_RGBA_MAX_F + NDATA_ROUND_HALF), RGBA_MAX);
}

static i32 note_data_split_color_args(Str inner, Str *out_args, i32 max_args) {
    i32 n = 0;
    isize i = 0;
    while (i < inner.len && n < max_args) {
        while (i < inner.len && (ascii_is_space(inner.data[i]) || inner.data[i] == ',' ||
                                 inner.data[i] == '/')) {
            i++;
        }
        if (i >= inner.len) break;
        isize start = i;
        while (i < inner.len && !ascii_is_space(inner.data[i]) && inner.data[i] != ',' &&
               inner.data[i] != '/') {
            i++;
        }
        out_args[n++] = str_slice(inner, start, i);
    }
    return n;
}

static b32 note_data_parse_alpha(Str tok, b32 prefer_unit, u8 *out_a) {
    Str t = str_trim(tok);
    if (t.len <= 0) return 0;
    b32 is_pct = (t.data[t.len - 1] == '%') ? 1 : 0;
    b32 has_dot = 0;
    for (isize i = 0; i < t.len; ++i) {
        if (t.data[i] == '.') has_dot = 1;
    }
    f64 fv = 0.0;
    Str num = is_pct ? str_slice(t, 0, t.len - 1) : t;
    if (!str_parse_f64(num, &fv)) return 0;
    if (is_pct) *out_a = note_data_unit_u8(fv / NDATA_PCT_DIV);
    else if (has_dot || prefer_unit || (fv > 0.0 && fv <= 1.0)) *out_a = note_data_unit_u8(fv);
    else *out_a = (u8)i32_clamp(0, (i32)(fv + NDATA_ROUND_HALF), RGBA_MAX);
    return 1;
}

static b32 note_data_parse_color(Str raw, Color *out) {
    Str s = str_trim(raw);
    if (s.len <= 0 || !out) return 0;
    if (s.data[0] == '#') {
        Str h = str_slice(s, 1, s.len);
        u8 r = 0;
        u8 g = 0;
        u8 b = 0;
        u8 a = RGBA_MAX;
        if (h.len == NDATA_HEX_RGB_LEN || h.len == NDATA_HEX_RGBA_LEN) {
            if (!note_data_hex_byte(h.data[0], h.data[1], &r)) return 0;
            if (!note_data_hex_byte(h.data[NDATA_HEX_IDX_G], h.data[NDATA_HEX_IDX_G + 1], &g)) return 0;
            if (!note_data_hex_byte(h.data[NDATA_HEX_IDX_B], h.data[NDATA_HEX_IDX_B + 1], &b)) return 0;
            if (h.len == NDATA_HEX_RGBA_LEN &&
                !note_data_hex_byte(h.data[NDATA_HEX_IDX_A], h.data[NDATA_HEX_IDX_A + 1], &a)) {
                return 0;
            }
            *out = rgba(r, g, b, a);
            return 1;
        }
        if (h.len == NDATA_HEX_RGB_SHORT || h.len == NDATA_HEX_RGBA_SHORT) {
            i32 hr = str_hex_val(h.data[0]);
            i32 hg = str_hex_val(h.data[1]);
            i32 hb = str_hex_val(h.data[NDATA_HEX_IDX_G]);
            i32 ha = (h.len == NDATA_HEX_RGBA_SHORT) ? str_hex_val(h.data[NDATA_HEX_RGB_SHORT]) : 0;
            if (hr < 0 || hg < 0 || hb < 0 || ha < 0) return 0;
            *out = rgba((u8)(hr * NDATA_HEX_DUP_MUL), (u8)(hg * NDATA_HEX_DUP_MUL),
                        (u8)(hb * NDATA_HEX_DUP_MUL),
                        (h.len == NDATA_HEX_RGBA_SHORT) ? (u8)(ha * NDATA_HEX_DUP_MUL) : RGBA_MAX);
            return 1;
        }
        return 0;
    }
    if (s.data[s.len - 1] != ')') return 0;

    b32 is_oklch = str_starts_with_nocase(s, STR("oklch("));
    isize pfx = is_oklch ? NDATA_OKLCH_PFX_LEN
              : str_starts_with_nocase(s, STR("rgba(")) ? NDATA_RGBA_PFX_LEN
              : str_starts_with_nocase(s, STR("rgb("))  ? NDATA_RGB_PFX_LEN : 0;
    if (pfx <= 0) return 0;

    Str args[NDATA_COLOR_ARG_CAP];
    i32 n = note_data_split_color_args(str_slice(s, pfx, s.len - 1), args, NDATA_COLOR_ARG_CAP);
    if (n < NDATA_RGBA_MIN_ARGS || n > NDATA_RGBA_MAX_ARGS) return 0;

    u8 av = RGBA_MAX;
    if (n == NDATA_RGBA_MAX_ARGS && !note_data_parse_alpha(args[NDATA_RGBA_MIN_ARGS], is_oklch, &av)) {
        return 0;
    }
    f64 v0 = 0.0;
    f64 v1 = 0.0;
    f64 v2 = 0.0;
    Str a0 = args[0];
    b32 a0_pct = (is_oklch && a0.len > 0 && a0.data[a0.len - 1] == '%') ? 1 : 0;
    if (!str_parse_f64(a0_pct ? str_slice(a0, 0, a0.len - 1) : a0, &v0) ||
        !str_parse_f64(args[1], &v1) || !str_parse_f64(args[NDATA_HEX_IDX_G], &v2)) {
        return 0;
    }
    if (is_oklch) {
        if (a0_pct) v0 /= NDATA_PCT_DIV;
        *out = note_data_oklch_to_color(f64_clamp(0.0, v0, 1.0), f64_max(0.0, v1), v2, av);
    } else {
        *out = rgba((u8)i32_clamp(0, (i32)(v0 + NDATA_ROUND_HALF), RGBA_MAX),
                    (u8)i32_clamp(0, (i32)(v1 + NDATA_ROUND_HALF), RGBA_MAX),
                    (u8)i32_clamp(0, (i32)(v2 + NDATA_ROUND_HALF), RGBA_MAX), av);
    }
    return 1;
}

/* ---- Theme Palette Field Table & INI Parser ---- */

typedef struct {
    const char *key;
    usize       off;
} NoteThemeFieldMap;

#define NDATA_TH_OFF(field) ((usize)__builtin_offsetof(ThemePalette, field))

static const NoteThemeFieldMap kNoteThemeFields[] = {
    { "bg", NDATA_TH_OFF(bg) },                       { "gutter_bg", NDATA_TH_OFF(gutter_bg) },
    { "gutter_border", NDATA_TH_OFF(gutter_border) }, { "gutter_fg", NDATA_TH_OFF(gutter_fg) },
    { "gutter_cur_fg", NDATA_TH_OFF(gutter_cur_fg) }, { "cur_line_bg", NDATA_TH_OFF(cur_line_bg) },
    { "tab_bg", NDATA_TH_OFF(tab_bg) },               { "bar_bg", NDATA_TH_OFF(bar_bg) },
    { "bar_border", NDATA_TH_OFF(bar_border) },       { "hover_bg", NDATA_TH_OFF(hover_bg) },
    { "active_bg", NDATA_TH_OFF(active_bg) },         { "input_bg", NDATA_TH_OFF(input_bg) },
    { "input_border", NDATA_TH_OFF(input_border) },   { "accent_bg", NDATA_TH_OFF(accent_bg) },
    { "accent_fg", NDATA_TH_OFF(accent_fg) },         { "text", NDATA_TH_OFF(text) },
    { "muted_text", NDATA_TH_OFF(muted_text) },       { "caret", NDATA_TH_OFF(caret) },
    { "sel_bg", NDATA_TH_OFF(sel_bg) },               { "find_match_bg", NDATA_TH_OFF(find_match_bg) },
    { "find_cur_bg", NDATA_TH_OFF(find_cur_bg) },     { "ws_glyph", NDATA_TH_OFF(ws_glyph) },
    { "danger_fg", NDATA_TH_OFF(danger_fg) },         { "success_fg", NDATA_TH_OFF(success_fg) },
    { "scroll_track", NDATA_TH_OFF(scroll_track) },   { "scroll_thumb", NDATA_TH_OFF(scroll_thumb) },
    { "scroll_thumb_hot", NDATA_TH_OFF(scroll_thumb_hot) },
    { "syn_plain", NDATA_TH_OFF(syn[SYN_PLAIN]) },    { "syn_keyword", NDATA_TH_OFF(syn[SYN_KEYWORD]) },
    { "syn_type", NDATA_TH_OFF(syn[SYN_TYPE]) },      { "syn_string", NDATA_TH_OFF(syn[SYN_STRING]) },
    { "syn_number", NDATA_TH_OFF(syn[SYN_NUMBER]) },  { "syn_comment", NDATA_TH_OFF(syn[SYN_COMMENT]) },
    { "syn_preproc", NDATA_TH_OFF(syn[SYN_PREPROC]) },{ "syn_func", NDATA_TH_OFF(syn[SYN_FUNC]) },
    { "syn_punct", NDATA_TH_OFF(syn[SYN_PUNCT]) },
};

static i32 note_data_builtin_theme_by_id(Str id) {
    Str s = str_trim(id);
    if (str_eq_nocase(s, STR("slate_dark")) || str_eq_nocase(s, STR("slate"))) return THEME_DARK;
    if (str_eq_nocase(s, STR("paper_light")) || str_eq_nocase(s, STR("paper"))) return THEME_LIGHT;
    for (i32 i = 0; i < THEME_COUNT; ++i) {
        if (str_eq_nocase(s, str_from_cstr(kNoteThemes[i].id))) return i;
    }
    return IDX_NONE;
}

static i32 note_data_find_custom_by_id(const NoteDataLayer *dl, Str id) {
    if (!dl || id.len <= 0) return IDX_NONE;
    for (i32 i = 0; i < dl->custom_count; ++i) {
        if (str_eq_nocase(id, str_from_cstr(dl->custom[i].id))) return i;
    }
    return IDX_NONE;
}

static b32 note_data_parse_theme_ini(NoteDataThemeSlot *slot, const char *file_name, Str raw) {
    if (!slot || !file_name || !file_name[0]) return 0;
    mem_zero(slot, sizeof(*slot));
    cstr_copy_cstr(slot->file_name, (isize)sizeof(slot->file_name), file_name);

    Str stem = str_from_cstr(file_name);
    if (stem.len > NDATA_INI_EXT_LEN && str_ends_with_nocase(stem, STR(".ini"))) {
        stem = str_slice(stem, 0, stem.len - NDATA_INI_EXT_LEN);
    }

    Str id_s = STR_EMPTY;
    Str lbl_s = STR_EMPTY;
    Str ext_s = STR_EMPTY;
    Str rem = raw;
    Str key = STR_EMPTY;
    Str val = STR_EMPTY;
    while (note_data_ini_next_kv(&rem, &key, &val)) {
        if (str_eq_nocase(key, STR("id")) && val.len > 0)           id_s = val;
        else if (str_eq_nocase(key, STR("label")) && val.len > 0)   lbl_s = val;
        else if (str_eq_nocase(key, STR("extends")) && val.len > 0) ext_s = val;
    }

    if (id_s.len <= 0) id_s = stem;
    if (id_s.len <= 0) return 0;
    cstr_copy(slot->id, (isize)sizeof(slot->id), id_s);

    i32 match_bi = note_data_builtin_theme_by_id(str_from_cstr(slot->id));
    i32 base_bi = (ext_s.len > 0) ? note_data_builtin_theme_by_id(ext_s) : match_bi;
    if (base_bi < 0 || base_bi >= THEME_COUNT) base_bi = THEME_DARK;
    slot->palette = kNoteThemes[base_bi];

    if (lbl_s.len > 0) cstr_copy(slot->label, (isize)sizeof(slot->label), lbl_s);
    else if (match_bi >= 0) cstr_copy_cstr(slot->label, (isize)sizeof(slot->label), kNoteThemes[match_bi].label);
    else cstr_copy(slot->label, (isize)sizeof(slot->label), id_s);

    rem = raw;
    while (note_data_ini_next_kv(&rem, &key, &val)) {
        for (isize i = 0; i < countof(kNoteThemeFields); ++i) {
            if (!str_eq_nocase(key, str_from_cstr(kNoteThemeFields[i].key))) continue;
            Color c = {0};
            if (note_data_parse_color(val, &c)) {
                *(Color *)((u8 *)&slot->palette + kNoteThemeFields[i].off) = c;
            }
            break;
        }
    }

    slot->palette.id = slot->id;
    slot->palette.label = slot->label;
    slot->used = 1;
    return 1;
}

static void note_data_theme_fix_ptrs(NoteDataThemeSlot *slot) {
    if (!slot || !slot->used) return;
    slot->palette.id = slot->id;
    slot->palette.label = slot->label;
}

/* ---- Directory Scan & Live Reload for Themes + Tweaks ---- */

static const NoteDataThemeSlot *note_data_find_prev_slot(const NoteDataLayer *dl, const char *fname) {
    for (i32 i = 0; i < THEME_COUNT; ++i) {
        if (dl->builtin_ovr[i].used && cstr_eq(dl->builtin_ovr[i].file_name, fname)) return &dl->builtin_ovr[i];
    }
    for (i32 i = 0; i < dl->custom_count; ++i) {
        if (dl->custom[i].used && cstr_eq(dl->custom[i].file_name, fname)) return &dl->custom[i];
    }
    return 0;
}

static void note_data_sort_dir_indices(const OS_DirEntry *ents, i32 *idxs, i32 count) {
    for (i32 i = 1; i < count; ++i) {
        i32 cur = idxs[i];
        i32 j = i - 1;
        while (j >= 0 && cstr_cmp(ents[idxs[j]].name, ents[cur].name) > 0) {
            idxs[j + 1] = idxs[j];
            j--;
        }
        idxs[j + 1] = cur;
    }
}

static void note_data_themes_sync_active(NoteApp *app, const NoteDataLayer *dl) {
    if (!app || !dl) return;
    i32 ci = app->custom_theme_id[0] ? note_data_find_custom_by_id(dl, str_from_cstr(app->custom_theme_id)) : IDX_NONE;
    if (ci >= 0) app->theme_id = (ThemeId)(THEME_COUNT + ci);
    else if (app->theme_id >= THEME_COUNT) app->theme_id = THEME_DARK;
}

static b32 note_data_themes_reload(NoteApp *app, NoteDataLayer *dl, b32 force) {
    if (!app || !dl || !app->config_dir[0]) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *dir_path = arena_push(scratch.arena, char, PATH_CAP);
    isize dlen = cstr_fmt(dir_path, PATH_CAP, "%s" NOTE_PATH_SEP "themes", app->config_dir);
    if (dlen <= 0 || dlen >= PATH_CAP) {
        scratch_end(scratch);
        return 0;
    }

    i64 dsz = 0;
    i64 dmt = 0;
    b32 is_dir = 0;
    if (!os_fs_stat(dir_path, &dsz, &dmt, &is_dir) || !is_dir) {
        scratch_end(scratch);
        if (!dl->themes_dir_present && dl->custom_count == 0 && dl->themes_sig == 0) return 0;
        mem_zero(dl->builtin_ovr, sizeof(dl->builtin_ovr));
        mem_zero(dl->custom, sizeof(dl->custom));
        dl->custom_count = 0;
        dl->themes_sig = 0;
        dl->themes_dir_present = 0;
        note_data_themes_sync_active(app, dl);
        return 1;
    }
    dl->themes_dir_present = 1;

    OS_DirEntry *ents = arena_push(scratch.arena, OS_DirEntry, NDATA_DIR_SCAN_CAP);
    isize raw_n = os_fs_list_dir(dir_path, ents, NDATA_DIR_SCAN_CAP);
    i32 *ini_idx = arena_push(scratch.arena, i32, NDATA_DIR_SCAN_CAP);
    i32 ini_n = 0;
    for (isize i = 0; i < raw_n; ++i) {
        Str nm = str_from_cstr(ents[i].name);
        if (!ents[i].is_dir && nm.len > NDATA_INI_EXT_LEN && str_ends_with_nocase(nm, STR(".ini"))) {
            ini_idx[ini_n++] = (i32)i;
        }
    }
    note_data_sort_dir_indices(ents, ini_idx, ini_n);

    i64 now_u = os_unix_time_sec();
    i32 prev_total = dl->custom_count;
    for (i32 i = 0; i < THEME_COUNT; ++i) {
        if (dl->builtin_ovr[i].used) prev_total++;
    }
    b32 need_read = (force || ini_n != prev_total) ? 1 : 0;
    for (i32 i = 0; !need_read && i < ini_n; ++i) {
        const OS_DirEntry *e = &ents[ini_idx[i]];
        const NoteDataThemeSlot *prev = note_data_find_prev_slot(dl, e->name);
        if (!prev || prev->mtime_sec != e->mtime_sec || prev->size != e->size ||
            now_u <= e->mtime_sec + NDATA_SAME_SEC_WIN) {
            need_read = 1;
        }
    }
    if (!need_read) {
        scratch_end(scratch);
        return 0;
    }

    NoteDataThemeSlot *new_bi = arena_push(scratch.arena, NoteDataThemeSlot, THEME_COUNT);
    NoteDataThemeSlot *new_cu = arena_push(scratch.arena, NoteDataThemeSlot, NDATA_MAX_THEMES);
    NoteDataThemeSlot *tmp_sl = arena_new(scratch.arena, NoteDataThemeSlot);
    char *fpath = arena_push(scratch.arena, char, PATH_CAP);
    i32 new_cu_n = 0;
    u64 sig = hash64_bytes(&ini_n, (isize)sizeof(ini_n));

    for (i32 i = 0; i < ini_n; ++i) {
        const OS_DirEntry *e = &ents[ini_idx[i]];
        isize fn_n = cstr_fmt(fpath, PATH_CAP, "%s" NOTE_PATH_SEP "%s", dir_path, e->name);
        if (fn_n <= 0 || fn_n >= PATH_CAP) continue;

        u8 *data = 0;
        isize len = 0;
        if (!os_fs_read_file(fpath, NDATA_THEME_MAX_BYTE, &data, &len) || !data || len <= 0) {
            os_mem_free(data);
            continue;
        }
        u64 h = hash64_bytes(data, len);
        sig ^= hash64_str(str_from_cstr(e->name)) ^ (h + (u64)i);
        b32 parsed = note_data_parse_theme_ini(tmp_sl, e->name, str_make(data, len));
        os_mem_free(data);
        if (!parsed) continue;

        tmp_sl->mtime_sec = e->mtime_sec;
        tmp_sl->size = e->size;
        tmp_sl->content_hash = h;

        i32 bi = note_data_builtin_theme_by_id(str_from_cstr(tmp_sl->id));
        if (bi >= 0 && bi < THEME_COUNT) {
            new_bi[bi] = *tmp_sl;
        } else {
            i32 dst_i = IDX_NONE;
            for (i32 j = 0; j < new_cu_n; ++j) {
                if (str_eq_nocase(str_from_cstr(new_cu[j].id), str_from_cstr(tmp_sl->id))) {
                    dst_i = j;
                    break;
                }
            }
            if (dst_i < 0 && new_cu_n < NDATA_MAX_THEMES) dst_i = new_cu_n++;
            if (dst_i >= 0) new_cu[dst_i] = *tmp_sl;
        }
    }

    b32 changed = (force || sig != dl->themes_sig || new_cu_n != dl->custom_count) ? 1 : 0;
    if (changed) {
        mem_copy(dl->builtin_ovr, new_bi, sizeof(dl->builtin_ovr));
        mem_copy(dl->custom, new_cu, sizeof(dl->custom));
        dl->custom_count = new_cu_n;
        for (i32 i = 0; i < THEME_COUNT; ++i) note_data_theme_fix_ptrs(&dl->builtin_ovr[i]);
        for (i32 i = 0; i < dl->custom_count; ++i) note_data_theme_fix_ptrs(&dl->custom[i]);
        dl->themes_sig = sig;
        note_data_themes_sync_active(app, dl);
    }
    scratch_end(scratch);
    return changed;
}

static b32 note_data_tweaks_reload(NoteApp *app, NoteDataLayer *dl, b32 force) {
    if (!app || !dl) return 0;
    u8 *data = 0;
    isize len = 0;
    b32 deleted = 0;
    if (!note_data_read_file_if_changed(app->config_dir, "tweaks.ini", NDATA_TWEAKS_MAX_B,
                                        &dl->tweaks_stamp, force, &data, &len, &deleted)) {
        return 0;
    }
    if (dl->has_base_tw) app->tw = dl->base_tw;
    if (!deleted && data && len > 0) {
        Str rem = str_make(data, len);
        Str key = STR_EMPTY;
        Str val = STR_EMPTY;
        while (note_data_ini_next_kv(&rem, &key, &val)) {
            (void)note_tweaks_apply_kv(&app->tw, key, val);
        }
    }
    app->zoom = f32_clamp(app->tw.zoom_min, app->zoom, app->tw.zoom_max);
    app->scroll_speed = f32_clamp(app->tw.scroll_speed_min, app->scroll_speed, app->tw.scroll_speed_max);
    os_mem_free(data);
    return 1;
}

static void note_data_sync_base_tweaks(NoteApp *app) {
    if (!app || app->no_config || !app->data_layer) return;
    NoteDataLayer *dl = (NoteDataLayer *)app->data_layer;
    dl->base_tw = app->tw;
    dl->has_base_tw = 1;
    (void)note_data_tweaks_reload(app, dl, 1);
}

static const NoteTweaks *note_data_tweaks_for_save(const NoteApp *app) {
    const NoteDataLayer *dl = app ? (const NoteDataLayer *)app->data_layer : 0;
    return (dl && dl->tweaks_stamp.loaded && dl->has_base_tw) ? &dl->base_tw : &app->tw;
}

/* ---- Public Wave 9A API ---- */

i32 note_theme_total_count(const NoteApp *app) {
    const NoteDataLayer *dl = app ? (const NoteDataLayer *)app->data_layer : 0;
    return THEME_COUNT + (dl ? dl->custom_count : 0);
}

const ThemePalette *note_theme_at(const NoteApp *app, i32 idx) {
    const NoteDataLayer *dl = app ? (const NoteDataLayer *)app->data_layer : 0;
    if (idx >= 0 && idx < THEME_COUNT) {
        return (dl && dl->builtin_ovr[idx].used) ? &dl->builtin_ovr[idx].palette : &kNoteThemes[idx];
    }
    if (dl && idx >= THEME_COUNT && idx < THEME_COUNT + dl->custom_count) {
        return &dl->custom[idx - THEME_COUNT].palette;
    }
    return (dl && dl->builtin_ovr[THEME_DARK].used) ? &dl->builtin_ovr[THEME_DARK].palette
                                                    : &kNoteThemes[THEME_DARK];
}

i32 note_theme_active_idx(const NoteApp *app) {
    if (!app) return THEME_DARK;
    if (app->theme_id < THEME_COUNT) return (i32)app->theme_id;
    const NoteDataLayer *dl = (const NoteDataLayer *)app->data_layer;
    if (dl) {
        i32 ci = app->custom_theme_id[0] ? note_data_find_custom_by_id(dl, str_from_cstr(app->custom_theme_id)) : IDX_NONE;
        if (ci >= 0) return THEME_COUNT + ci;
        if ((i32)app->theme_id - THEME_COUNT < dl->custom_count) return (i32)app->theme_id;
    }
    return THEME_DARK;
}

const ThemePalette *note_app_theme(const NoteApp *app) {
    return note_theme_at(app, note_theme_active_idx(app));
}

static void note_data_apply_config_theme(NoteApp *app, Str val) {
    if (!app) return;
    Str v = str_trim(val);
    if (v.len <= 0) return;
    i32 bi = note_data_builtin_theme_by_id(v);
    if (bi >= 0 && bi < THEME_COUNT) {
        app->theme_id = (ThemeId)bi;
        app->custom_theme_id[0] = 0;
        return;
    }
    const NoteDataLayer *dl = (const NoteDataLayer *)app->data_layer;
    i32 ci = note_data_find_custom_by_id(dl, v);
    if (ci >= 0) {
        app->theme_id = (ThemeId)(THEME_COUNT + ci);
        cstr_copy_cstr(app->custom_theme_id, (isize)sizeof(app->custom_theme_id), dl->custom[ci].id);
        return;
    }
    app->theme_id = THEME_DARK;
    cstr_copy(app->custom_theme_id, (isize)sizeof(app->custom_theme_id), v);
}

void note_app_apply_theme_idx_live(NoteApp *app, i32 idx) {
    if (!app) return;
    i32 total = note_theme_total_count(app);
    if (idx < 0 || idx >= total) idx = THEME_DARK;
    app->theme_id = (ThemeId)idx;
    if (idx < THEME_COUNT) {
        app->custom_theme_id[0] = 0;
    } else {
        const ThemePalette *th = note_theme_at(app, idx);
        cstr_copy_cstr(app->custom_theme_id, (isize)sizeof(app->custom_theme_id), th ? th->id : "");
    }
    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
    app->frame_theme_synced = 0;
}

void note_app_set_theme_idx(NoteApp *app, i32 idx) {
    if (!app) return;
    if (idx < 0 || idx >= note_theme_total_count(app)) return;
    note_app_apply_theme_idx_live(app, idx);
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    const ThemePalette *th = note_app_theme(app);
    note_app_set_status_fmt(app, "Theme: %s", th ? th->label : "");
}

static NoteDataLayer *note_data_ensure_layer(NoteApp *app) {
    if (!app) return 0;
    if (!app->data_layer) app->data_layer = os_mem_calloc(1, sizeof(NoteDataLayer));
    NoteDataLayer *dl = (NoteDataLayer *)app->data_layer;
    if (dl && !dl->has_base_tw) {
        dl->base_tw = app->tw;
        dl->has_base_tw = 1;
    }
    return dl;
}

void note_data_layer_init(NoteApp *app) {
    if (!app || app->no_config) return;
    NoteDataLayer *dl = note_data_ensure_layer(app);
    if (!dl) return;
    (void)note_data_themes_reload(app, dl, 1);
    (void)note_data_tweaks_reload(app, dl, 1);
    (void)note_data_menus_reload(app, &dl->menus, 1);
    note_data_langs_init(app);
}

void note_data_layer_free(NoteApp *app) {
    if (!app) return;
    note_data_langs_free(app);
    if (app->data_layer) {
        os_mem_free(app->data_layer);
        app->data_layer = 0;
    }
}

static b32 note_data_themes_reload_now(NoteApp *app) {
    if (!app || !app->config_dir[0]) return 0;
    NoteDataLayer *dl = note_data_ensure_layer(app);
    if (!dl) return 0;
    dl->themes_sig = 0;
    b32 th_chg = note_data_themes_reload(app, dl, 1);
    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
    app->frame_theme_synced = 0;
    return th_chg;
}

b32 note_data_layer_poll_reload(NoteApp *app, f64 now_sec) {
    if (!app) return 0;
    if (now_sec < 0.0) return note_data_themes_reload_now(app);
    if (app->no_config) return 0;
    NoteDataLayer *dl = note_data_ensure_layer(app);
    if (!dl) return 0;
    b32 th_chg = note_data_themes_reload(app, dl, 0);
    b32 tw_chg = note_data_tweaks_reload(app, dl, 0);
    b32 mn_chg = note_data_menus_reload(app, &dl->menus, 0);
    b32 lg_chg = note_data_langs_poll_reload(app, now_sec);
    if (th_chg || tw_chg || mn_chg || lg_chg) {
        app->fast_paint.valid = 0;
        app->pop_fast_paint.valid = 0;
        if (th_chg) app->frame_theme_synced = 0;
        return 1;
    }
    return 0;
}
