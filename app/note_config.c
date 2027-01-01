/*
 * app/note_config.c — Themes, INI Config Persistence, Settings & Lifecycle (Pure C11).
 * Zero libc headers, zero POSIX headers, Win64 -Wstack-usage=4096 safe.
 */
#include "app/note_ui.h"
#include "app/note_jobs.h"
#define NOTE_I18N_IMPL
#include "app/note_i18n.h"
#include "app/note_a11y.h"

#define NOTE_HEX(h)          { (u8)(((h) >> 16) & 0xFFu), (u8)(((h) >> 8) & 0xFFu), (u8)((h) & 0xFFu), 255 }
#define NOTE_RGBA(r, g, b, a) { (u8)(r), (u8)(g), (u8)(b), (u8)(a) }
#ifdef _WIN32
#define NOTE_PATH_SEP "\\"
#else
#define NOTE_PATH_SEP "/"
#endif

static const ThemePalette kNoteThemes[THEME_COUNT] = {
    {
        .id = "dark", .label = "Slate Dark",
        .bg = NOTE_HEX(0x13181C), .gutter_bg = NOTE_HEX(0x0E1216), .gutter_border = NOTE_HEX(0x282D33),
        .gutter_fg = NOTE_HEX(0x5F6469), .gutter_cur_fg = NOTE_HEX(0xDFE3E8), .cur_line_bg = NOTE_HEX(0x191E23),
        .tab_bg = NOTE_HEX(0x0B0F13), .bar_bg = NOTE_HEX(0x191E23), .bar_border = NOTE_HEX(0x282D33),
        .hover_bg = NOTE_HEX(0x2B3239), .active_bg = NOTE_HEX(0x20262B), .input_bg = NOTE_HEX(0x0E1216),
        .input_border = NOTE_HEX(0x363D43), .accent_bg = NOTE_HEX(0x325C7D), .accent_fg = NOTE_HEX(0xF0F3F6),
        .text = NOTE_HEX(0xDFE3E8), .muted_text = NOTE_HEX(0x999FA6), .caret = NOTE_HEX(0xDFE3E8),
        .sel_bg = NOTE_RGBA(50, 92, 125, 115), .find_match_bg = NOTE_RGBA(212, 168, 68, 86),
        .find_cur_bg = NOTE_RGBA(235, 146, 54, 145), .ws_glyph = NOTE_HEX(0x363D43),
        .danger_fg = NOTE_HEX(0xDE5B59), .success_fg = NOTE_HEX(0x59AD73),
        .scroll_track = NOTE_HEX(0x0E1216), .scroll_thumb = NOTE_HEX(0x2B3239), .scroll_thumb_hot = NOTE_HEX(0x454D55),
        .syn = {
            NOTE_HEX(0xDFE3E8), NOTE_HEX(0xC69AE6), NOTE_HEX(0xDFC184),
            NOTE_HEX(0x8EC07C), NOTE_HEX(0xD99B6C), NOTE_HEX(0x6D757E),
            NOTE_HEX(0x6EB3BA), NOTE_HEX(0x82B2D6), NOTE_HEX(0x999FA6),
        },
    },
    {
        .id = "light", .label = "Paper Light",
        .bg = NOTE_HEX(0xFCFAF6), .gutter_bg = NOTE_HEX(0xF6F3ED), .gutter_border = NOTE_HEX(0xD7D4CD),
        .gutter_fg = NOTE_HEX(0x74797F), .gutter_cur_fg = NOTE_HEX(0x14191E), .cur_line_bg = NOTE_HEX(0xF1EDE6),
        .tab_bg = NOTE_HEX(0xE9E6E0), .bar_bg = NOTE_HEX(0xF3F0EA), .bar_border = NOTE_HEX(0xD7D4CD),
        .hover_bg = NOTE_HEX(0xE3DFD7), .active_bg = NOTE_HEX(0xD6D0C5), .input_bg = NOTE_HEX(0xFCFAF6),
        .input_border = NOTE_HEX(0xBEBAB2), .accent_bg = NOTE_HEX(0x13619D), .accent_fg = NOTE_HEX(0xFCFAF6),
        .text = NOTE_HEX(0x14191E), .muted_text = NOTE_HEX(0x474C52), .caret = NOTE_HEX(0x14191E),
        .sel_bg = NOTE_RGBA(19, 97, 157, 52), .find_match_bg = NOTE_RGBA(225, 178, 42, 105),
        .find_cur_bg = NOTE_RGBA(230, 124, 34, 145), .ws_glyph = NOTE_HEX(0xC6C2B9),
        .danger_fg = NOTE_HEX(0xAA292E), .success_fg = NOTE_HEX(0x037138),
        .scroll_track = NOTE_HEX(0xECE9E2), .scroll_thumb = NOTE_HEX(0xC4C0B7), .scroll_thumb_hot = NOTE_HEX(0x9E9A92),
        .syn = {
            NOTE_HEX(0x14191E), NOTE_HEX(0x7B2F8F), NOTE_HEX(0x8C5311),
            NOTE_HEX(0x236E38), NOTE_HEX(0xAD4514), NOTE_HEX(0x74797F),
            NOTE_HEX(0x0F6875), NOTE_HEX(0x1B578A), NOTE_HEX(0x52575D),
        },
    },
    {
        .id = "midnight", .label = "Midnight",
        .bg = NOTE_HEX(0x05070B), .gutter_bg = NOTE_HEX(0x010203), .gutter_border = NOTE_HEX(0x191D23),
        .gutter_fg = NOTE_HEX(0x585E68), .gutter_cur_fg = NOTE_HEX(0xE3E6EC), .cur_line_bg = NOTE_HEX(0x0D1117),
        .tab_bg = NOTE_HEX(0x010102), .bar_bg = NOTE_HEX(0x090C11), .bar_border = NOTE_HEX(0x191D23),
        .hover_bg = NOTE_HEX(0x1D232C), .active_bg = NOTE_HEX(0x151A22), .input_bg = NOTE_HEX(0x010203),
        .input_border = NOTE_HEX(0x282D35), .accent_bg = NOTE_HEX(0x305C8B), .accent_fg = NOTE_HEX(0xF2F5F9),
        .text = NOTE_HEX(0xE3E6EC), .muted_text = NOTE_HEX(0x989DA6), .caret = NOTE_HEX(0xE3E6EC),
        .sel_bg = NOTE_RGBA(48, 92, 139, 118), .find_match_bg = NOTE_RGBA(218, 172, 62, 86),
        .find_cur_bg = NOTE_RGBA(240, 146, 52, 145), .ws_glyph = NOTE_HEX(0x282D35),
        .danger_fg = NOTE_HEX(0xE26260), .success_fg = NOTE_HEX(0x61B87C),
        .scroll_track = NOTE_HEX(0x020305), .scroll_thumb = NOTE_HEX(0x232933), .scroll_thumb_hot = NOTE_HEX(0x3D4655),
        .syn = {
            NOTE_HEX(0xE3E6EC), NOTE_HEX(0xCB9EEB), NOTE_HEX(0xE3C588),
            NOTE_HEX(0x93C682), NOTE_HEX(0xDE9F70), NOTE_HEX(0x69707B),
            NOTE_HEX(0x72B8BF), NOTE_HEX(0x88B8DE), NOTE_HEX(0x989DA6),
        },
    },
    {
        .id = "high_contrast", .label = "High Contrast",
        .bg = NOTE_HEX(0x000000), .gutter_bg = NOTE_HEX(0x060608), .gutter_border = NOTE_HEX(0x686C78),
        .gutter_fg = NOTE_HEX(0xAAAEB8), .gutter_cur_fg = NOTE_HEX(0xFFFFFF), .cur_line_bg = NOTE_HEX(0x14141A),
        .tab_bg = NOTE_HEX(0x0E0E12), .bar_bg = NOTE_HEX(0x18181E), .bar_border = NOTE_HEX(0x686C78),
        .hover_bg = NOTE_HEX(0x343640), .active_bg = NOTE_HEX(0x22242C), .input_bg = NOTE_HEX(0x060608),
        .input_border = NOTE_HEX(0x9CA0AE), .accent_bg = NOTE_HEX(0x4C80B8), .accent_fg = NOTE_HEX(0xFFFFFF),
        .text = NOTE_HEX(0xFFFFFF), .muted_text = NOTE_HEX(0xDADEE6), .caret = NOTE_HEX(0xFFFFFF),
        .sel_bg = NOTE_RGBA(76, 128, 184, 132), .find_match_bg = NOTE_RGBA(240, 198, 64, 110),
        .find_cur_bg = NOTE_RGBA(255, 152, 48, 165), .ws_glyph = NOTE_HEX(0x525662),
        .danger_fg = NOTE_HEX(0xFF7070), .success_fg = NOTE_HEX(0x74E096),
        .scroll_track = NOTE_HEX(0x060608), .scroll_thumb = NOTE_HEX(0x686C78), .scroll_thumb_hot = NOTE_HEX(0xB0B4C2),
        .syn = {
            NOTE_HEX(0xFFFFFF), NOTE_HEX(0xE0B4FF), NOTE_HEX(0xFFE09E),
            NOTE_HEX(0xA6E896), NOTE_HEX(0xFFB580), NOTE_HEX(0x9EA4B2),
            NOTE_HEX(0x88E2EB), NOTE_HEX(0x9ED0FF), NOTE_HEX(0xDADEE6),
        },
    },
};

static const char *const kNoteFontRenderKeys[OS_FONT_RENDER_COUNT] = { "auto", "rgb", "bgr", "grayscale" };
static const char *const kNoteFontRenderLabels[OS_FONT_RENDER_COUNT] = { "Auto", "RGB", "BGR", "Grayscale" };
static const char *const kNoteMarginKeys[NOTE_MARGIN_COUNT] = { "off", "auto", "compact", "balanced", "wide", "custom" };
static const char *const kNoteMarginLabels[NOTE_MARGIN_COUNT] = { "Off", "Auto", "Compact", "Balanced", "Wide", "Custom" };

enum {
    NOTE_INI_MAX_BYTES    = 256 * 1024,
    NOTE_INI_OUT_CAP      = 64 * 1024,
    NOTE_INI_TWEAKS_CAP   = 8192,
    NOTE_WIN_MIN_W        = 320,
    NOTE_WIN_MAX_W        = 7680,
    NOTE_WIN_MIN_H        = 240,
    NOTE_WIN_MAX_H        = 4320,
    NOTE_SANE_WIN_W       = 1160,
    NOTE_SANE_WIN_H       = 740,
    NOTE_WIN_MIN_POS      = -16384,
    NOTE_WIN_MAX_POS      = 16384,
    NOTE_WIN_POS_BOTH     = 3,
    NOTE_CFG_SCROLL_OVR   = 1u << 2,
    NOTE_CFG_SCROLL_SPD   = 1u << 3,
    NOTE_RECENT_PREFIX_N  = 7,
    NOTE_REC_F_KIND = 0, NOTE_REC_F_MTIME = 1, NOTE_REC_F_LABEL = 2, NOTE_REC_F_PATH = 3,
    NOTE_RECENT_FIELDS_N  = 4,
    NOTE_HEX_SHIFT        = 4,
    NOTE_HEX_MASK         = 0x0Fu,
};

static const f32 NOTE_SCALE_MIN        = 0.5f;
static const f32 NOTE_SCALE_MAX        = 4.0f;
static const f32 NOTE_SCROLL_EPS       = 0.001f;
static const f64 NOTE_STATUS_TTL_SEC   = 4.0;
static const f64 NOTE_CFG_DEBOUNCE_SEC = 0.75;

/* ---- Theme & Scale ---- */
const ThemePalette *note_theme_get(ThemeId id) {
    if (id >= THEME_COUNT) id = THEME_DARK;
    return &kNoteThemes[id];
}
UiStyle note_make_ui_style(const ThemePalette *th) {
    if (!th) th = &kNoteThemes[THEME_DARK];
    UiStyle s = {
        .text = th->text, .muted = th->muted_text, .panel_bg = th->bar_bg, .panel_border = th->bar_border,
        .hover_bg = th->hover_bg, .active_bg = th->active_bg, .active_border = th->accent_bg,
        .accent_bg = th->accent_bg, .accent_fg = th->accent_fg, .highlight = th->accent_bg,
        .input_bg = th->input_bg, .input_border = th->input_border, .scroll_track = th->scroll_track,
        .scroll_thumb = th->scroll_thumb, .scroll_thumb_hot = th->scroll_thumb_hot,
    };
    return s;
}
f32 note_app_effective_scale(const NoteApp *app) {
    f32 dpi = (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    f32 zm = (app && app->zoom > 0.0f) ? app->zoom : 1.0f;
    return f32_clamp(NOTE_SCALE_MIN, dpi * zm, NOTE_SCALE_MAX);
}

/* ---- Status & Dirty Tracking ---- */
void note_app_set_status(NoteApp *app, const char *msg) {
    if (!app) return;
    cstr_copy_cstr(app->status_msg, (isize)sizeof(app->status_msg), msg ? msg : "");
    app->status_until_sec = (app->status_msg[0]) ? (os_now_sec() + NOTE_STATUS_TTL_SEC) : 0.0;
}
void note_app_set_status_fmt(NoteApp *app, const char *fmt, ...) {
    if (!app || !fmt) return;
    va_list ap;
    va_start(ap, fmt);
    cstr_vfmt(app->status_msg, (isize)sizeof(app->status_msg), fmt, ap);
    va_end(ap);
    app->status_until_sec = (app->status_msg[0]) ? (os_now_sec() + NOTE_STATUS_TTL_SEC) : 0.0;
}
void note_app_mark_config_dirty(NoteApp *app, b32 immediate, f64 now_sec) {
    if (!app || app->no_config) return;
    if (immediate) {
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        app->config_save_at = 0.0;
        return;
    }
    f64 base_t = (now_sec > 0.0) ? now_sec : os_now_sec();
    f64 when = base_t + NOTE_CFG_DEBOUNCE_SEC;
    if (app->config_save_state != CFG_SAVE_IMMEDIATE &&
        (app->config_save_state == CFG_SAVE_CLEAN || when < app->config_save_at)) {
        app->config_save_state = CFG_SAVE_DEBOUNCED;
        app->config_save_at = when;
    }
}

/* ---- Pure C11 INI Parser & Writer ---- */
typedef u32 NoteIniSec;
enum {
    NOTE_SEC_NONE       = 0,
    NOTE_SEC_SETTINGS   = 1,
    NOTE_SEC_TWEAKS     = 2,
    NOTE_SEC_RECENT     = 3,
    NOTE_SEC_SESSION    = 4,
    NOTE_SEC_FILE_PREFS = 5,
    NOTE_SEC_KEYBINDS   = 6,
};

typedef struct {
    char path[PATH_CAP];
    b32  is_scratch;
    i64  cursor;
    i64  top_line;
    b32  md_wysiwyg;
} NoteSessionEntry;

typedef struct {
    NoteSessionEntry *items;
    i32               count;
    i32               active_tab;
} NoteSessionList;

static void note_ini_parse_session(NoteSessionList *sess, Str key, Str val);
static void note_app_restore_session_list(NoteApp *app, const NoteSessionList *sess);

static b32 note_make_config_path(const NoteApp *app, char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (app && app->config_dir[0]) {
        isize n = cstr_fmt(out, cap, "%s" NOTE_PATH_SEP "config.ini", app->config_dir);
        if (n <= 0 || n >= cap) {
            out[0] = 0;
            return 0;
        }
        return 1;
    }
    isize n = cstr_copy_cstr(out, cap, "config.ini");
    return n > 0 && n < cap;
}
static void note_sb_escape_field(StrBuf *sb, const char *s) {
    static const char kHex[] = "0123456789ABCDEF";
    if (!sb || !s) return;
    isize len = cstr_len(s);
    isize lead_end = 0;
    while (lead_end < len && (s[lead_end] == ' ' || s[lead_end] == '\t')) lead_end++;
    isize trail_start = len;
    while (trail_start > lead_end && (s[trail_start - 1] == ' ' || s[trail_start - 1] == '\t')) {
        trail_start--;
    }
    for (isize i = 0; i < len; ++i) {
        u8 ch = (u8)s[i];
        b32 is_edge_ws = (i < lead_end || i >= trail_start);
        if (ch == '%' || ch == '|' || ch == '\r' || ch == '\n' || is_edge_ws) {
            sb_char(sb, '%');
            sb_char(sb, kHex[(ch >> NOTE_HEX_SHIFT) & NOTE_HEX_MASK]);
            sb_char(sb, kHex[ch & NOTE_HEX_MASK]);
        } else {
            sb_char(sb, (char)ch);
        }
    }
}

static isize note_cstr_unescape_field(char *dst, isize dst_cap, Str src) {
    if (!dst || dst_cap <= 0) return 0;
    isize out = 0;
    for (isize i = 0; i < src.len && out + 1 < dst_cap; ++i) {
        if (src.data[i] == '%' && i + 2 < src.len) {
            i32 hi = str_hex_val(src.data[i + 1]);
            i32 lo = str_hex_val(src.data[i + 2]);
            if (hi >= 0 && lo >= 0) {
                u8 b = (u8)((hi << NOTE_HEX_SHIFT) | lo);
                if (b != 0) dst[out++] = (char)b;
                i += 2;
                continue;
            }
        }
        dst[out++] = (char)src.data[i];
    }
    dst[out] = 0;
    return out;
}
static b32 note_ini_split_pipes(Str val, Str *out_fields, i32 count) {
    Str rem = val;
    for (i32 i = 0; i < count - 1; ++i) {
        Cut c = str_cut(rem, '|');
        if (!c.ok) return 0;
        out_fields[i] = str_trim(c.head);
        rem = c.tail;
    }
    out_fields[count - 1] = str_trim(rem);
    return out_fields[count - 1].len > 0;
}
static b32 note_ini_is_scratch_tag(Str s) {
    return (s.len > 0 && (s.data[0] == 'S' || s.data[0] == 's')) ? 1 : 0;
}
static i64 note_ini_parse_pos_i64(Str s) {
    i64 v = 0;
    return (str_parse_i64(s, &v) && v > 0) ? v : 0;
}

#include "app/note_file_prefs.h"
#include "app/note_keybinds.h"
#include "app/note_data_menus.h"
#include "app/note_data_themes.h"

typedef struct {
    const char *k;
    b32        *p;
} NoteIniBool;

static void note_ini_apply_setting(NoteApp *app, Str key, Str val, b32 load_win,
                                   u32 *win_pos_mask, const NoteTweaks *tw,
                                   char *dst_font, char *dst_code_font) {
    i64 iv = 0;
    f32 fv = 0.0f;
    if (str_parse_i64(val, &iv)) {
        NoteIniBool bools[] = {
            { "show_line_numbers", &app->show_line_numbers }, { "code_line_numbers", &app->code_line_numbers },
            { "default_wysiwyg", &app->default_wysiwyg }, { "show_minimap", &app->show_minimap },
            { "show_dir_browser", &app->show_dir_browser }, { "format_on_save", &app->format_on_save },
            { "first_run_done", &app->first_run_done }, { "word_wrap", &app->word_wrap },
            { "show_whitespace", &app->show_whitespace }, { "syntax_highlight", &app->syntax_highlight },
            { "auto_indent", &app->auto_indent }, { "smart_wrap_selection", &app->smart_wrap_selection },
            { "use_spaces", &app->use_spaces }, { "scroll_smooth", &app->scroll_smooth },
            { "classic_menus", &app->classic_menus }, { "restore_session", &app->restore_session },
            { "agent_ipc", &app->agent_ipc_enabled }, { "show_word_count", &app->show_word_count },
            { "update_auto_check", &app->update_auto_check }, { "spell_check", &app->spell_check },
        };
        for (isize bi = 0; bi < (isize)countof(bools); ++bi) {
            if (str_eq_nocase(key, str_from_cstr(bools[bi].k))) {
                *bools[bi].p = (iv != 0);
                return;
            }
        }
    }
    if (str_eq_nocase(key, STR("theme"))) {
        note_data_apply_config_theme(app, val);
    } else if (str_eq_nocase(key, STR("language"))) {
        note_i18n_load_pref(app, val);
    } else if (str_eq_nocase(key, STR("wide_margin"))) {
        for (NoteMarginMode i = 0; i < NOTE_MARGIN_COUNT; ++i) {
            if (str_eq_nocase(val, str_from_cstr(kNoteMarginKeys[i]))) {
                app->wide_margin = i;
                break;
            }
        }
    } else if (str_eq_nocase(key, STR("editor_font"))) {
        Str v = str_trim(val);
        if (v.len > 0 && dst_font) cstr_copy(dst_font, OS_FONT_NAME_CAP, v);
    } else if (str_eq_nocase(key, STR("code_font"))) {
        Str v = str_trim(val);
        if (v.len > 0 && dst_code_font) cstr_copy(dst_code_font, OS_FONT_NAME_CAP, v);
    } else if (str_eq_nocase(key, STR("editor_font_size")) && str_parse_i64(val, &iv)) {
        app->editor_font_size = i32_clamp(NOTE_FONT_SIZE_MIN, (i32)iv, NOTE_FONT_SIZE_MAX);
    } else if (str_eq_nocase(key, STR("font_render"))) {
        for (OS_FontRenderMode i = 0; i < OS_FONT_RENDER_COUNT; ++i) {
            if (str_eq_nocase(val, str_from_cstr(kNoteFontRenderKeys[i]))) {
                app->font_render_mode = i;
                break;
            }
        }
    } else if (str_eq_nocase(key, STR("zoom")) && str_parse_f32(val, &fv)) {
        app->zoom = f32_clamp(tw->zoom_min, fv, tw->zoom_max);
    } else if (str_eq_nocase(key, STR("tab_width")) && str_parse_i64(val, &iv)) {
        app->tab_width = i32_clamp(NOTE_TAB_MIN, (i32)iv, NOTE_TAB_MAX);
    } else if (str_eq_nocase(key, STR("scroll_speed")) && str_parse_f32(val, &fv)) {
        app->scroll_speed = f32_clamp(tw->scroll_speed_min, fv, tw->scroll_speed_max);
        if (win_pos_mask) *win_pos_mask |= (u32)NOTE_CFG_SCROLL_SPD;
    } else if (str_eq_nocase(key, STR("scroll_override")) && str_parse_i64(val, &iv)) {
        app->scroll_override = (iv != 0);
        if (win_pos_mask) *win_pos_mask |= (u32)NOTE_CFG_SCROLL_OVR;
    } else if (str_eq_nocase(key, STR("last_open_dir"))) {
        cstr_copy(app->last_open_dir, (isize)sizeof(app->last_open_dir), str_trim(val));
    } else if (str_eq_nocase(key, STR("update_url"))) {
        Str v = str_trim(val);
        if (v.len > 0) {
            cstr_copy(app->update_url, (isize)sizeof(app->update_url), v);
            textbox_set(&app->updater_url_box, v);
        }
    } else if (str_eq_nocase(key, STR("update_fallback_url"))) {
        Str v = str_trim(val);
        cstr_copy(app->update_fallback_url, (isize)sizeof(app->update_fallback_url), v);
        textbox_set(&app->updater_fallback_box, v);
    } else if (str_eq_nocase(key, STR("update_pubkey"))) {
        cstr_copy(app->update_pubkey, (isize)sizeof(app->update_pubkey), str_trim(val));
    } else if (load_win && str_eq_nocase(key, STR("win_w")) && str_parse_i64(val, &iv)) {
        app->saved_win.w = i32_clamp(NOTE_WIN_MIN_W, (i32)iv, NOTE_WIN_MAX_W);
    } else if (load_win && str_eq_nocase(key, STR("win_h")) && str_parse_i64(val, &iv)) {
        app->saved_win.h = i32_clamp(NOTE_WIN_MIN_H, (i32)iv, NOTE_WIN_MAX_H);
    } else if (load_win && str_eq_nocase(key, STR("win_x")) && str_parse_i64(val, &iv)) {
        app->saved_win.x = i32_clamp(NOTE_WIN_MIN_POS, (i32)iv, NOTE_WIN_MAX_POS);
        if (win_pos_mask) *win_pos_mask |= 1u;
    } else if (load_win && str_eq_nocase(key, STR("win_y")) && str_parse_i64(val, &iv)) {
        app->saved_win.y = i32_clamp(NOTE_WIN_MIN_POS, (i32)iv, NOTE_WIN_MAX_POS);
        if (win_pos_mask) *win_pos_mask |= 2u;
    } else if (load_win && str_eq_nocase(key, STR("win_max")) && str_parse_i64(val, &iv)) {
        app->saved_win.maximized = (iv != 0);
    } else {
        (void)note_v3_ini_apply_kv(app, key, val);
    }
}

static void note_ini_parse_recent(NoteApp *app, Str key, Str val) {
    if (app->recent_count >= NOTE_MAX_RECENT) return;
    if (key.len <= NOTE_RECENT_PREFIX_N || !str_starts_with_nocase(key, STR("recent_"))) return;
    Str f[NOTE_RECENT_FIELDS_N];
    if (!note_ini_split_pipes(val, f, NOTE_RECENT_FIELDS_N)) return;

    NoteRecentItem *it = &app->recent[app->recent_count];
    mem_zero(it, sizeof(*it));
    it->is_scratch = note_ini_is_scratch_tag(f[NOTE_REC_F_KIND]);
    it->pinned = note_ini_is_pinned_tag(f[NOTE_REC_F_KIND]);
    it->mtime_sec = note_ini_parse_pos_i64(f[NOTE_REC_F_MTIME]);
    isize plen = note_cstr_unescape_field(it->path, (isize)sizeof(it->path), f[NOTE_REC_F_PATH]);
    if (plen <= 0) {
        mem_zero(it, sizeof(*it));
        return;
    }
    if (!it->is_scratch && note_path_is_app_scratch(app, it->path)) it->is_scratch = 1;
    isize llen = note_cstr_unescape_field(it->label, (isize)sizeof(it->label), f[NOTE_REC_F_LABEL]);
    if (llen <= 0) cstr_copy_cstr(it->label, (isize)sizeof(it->label), "Untitled");
    app->recent_count++;
}

static void note_parse_config_text(NoteApp *app, Str raw, b32 is_reload,
                                   NoteTweaks *dst_tw, char *dst_font, char *dst_code_font,
                                   NoteSessionList *dst_sess) {
    NoteIniSec sec = NOTE_SEC_NONE;
    u32 win_pos_mask = 0;
    app->keybind_count = 0;
    if (!is_reload) {
        app->recent_count = 0;
        app->file_pref_count = 0;
    }

    Str rem = raw;
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;

        if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
            Str name = str_trim(str_slice(line, 1, line.len - 1));
            if (str_eq_nocase(name, STR("settings"))) sec = NOTE_SEC_SETTINGS;
            else if (str_eq_nocase(name, STR("tweaks"))) sec = NOTE_SEC_TWEAKS;
            else if (str_eq_nocase(name, STR("recent"))) sec = NOTE_SEC_RECENT;
            else if (str_eq_nocase(name, STR("session"))) sec = NOTE_SEC_SESSION;
            else if (str_eq_nocase(name, STR("file_prefs"))) sec = NOTE_SEC_FILE_PREFS;
            else if (str_eq_nocase(name, STR("keybindings"))) sec = NOTE_SEC_KEYBINDS;
            else sec = NOTE_SEC_NONE;
            continue;
        }
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        Str key = str_trim(kv.head);
        Str val = str_trim(kv.tail);

        if (sec == NOTE_SEC_SETTINGS) {
            note_ini_apply_setting(app, key, val, !is_reload, &win_pos_mask,
                                   dst_tw, dst_font, dst_code_font);
        } else if (sec == NOTE_SEC_TWEAKS) {
            (void)note_tweaks_apply_kv(dst_tw, key, val);
        } else if (sec == NOTE_SEC_RECENT && !is_reload) {
            note_ini_parse_recent(app, key, val);
        } else if (sec == NOTE_SEC_SESSION && !is_reload && dst_sess) {
            note_ini_parse_session(dst_sess, key, val);
        } else if (sec == NOTE_SEC_FILE_PREFS && !is_reload) {
            note_ini_parse_file_pref(app, key, val);
        } else if (sec == NOTE_SEC_KEYBINDS) {
            note_keybinds_ini_parse_kv(app, key, val);
        }
    }
    if ((win_pos_mask & (u32)NOTE_CFG_SCROLL_OVR) == 0 &&
        (win_pos_mask & (u32)NOTE_CFG_SCROLL_SPD) != 0) {
        app->scroll_override = (f32_abs(app->scroll_speed - 1.0f) > NOTE_SCROLL_EPS) ? 1 : 0;
    }
    if (!is_reload) {
        note_recent_normalize_pins(app);
        if ((win_pos_mask & (u32)NOTE_WIN_POS_BOTH) == (u32)NOTE_WIN_POS_BOTH) app->saved_win.has_pos = 1;
    }
}

static void note_app_load_config_ex(NoteApp *app, NoteSessionList *dst_sess) {
    if (!app) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *cfg_path = arena_push(scratch.arena, char, PATH_CAP);
    if (!note_make_config_path(app, cfg_path, PATH_CAP)) {
        scratch_end(scratch);
        return;
    }

    app->keybind_count = 0;
    app->tw = note_tweaks_defaults();
    app->config_mtime_sec = os_fs_mtime_sec(cfg_path);
    app->last_saved_cfg_mtime = 0;
    u8 *data = 0;
    isize len = 0;
    if (os_fs_read_file(cfg_path, NOTE_INI_MAX_BYTES, &data, &len) && data && len > 0) {
        app->last_saved_cfg_hash = hash64_bytes(data, len);
        note_parse_config_text(app, str_make(data, len), 0, &app->tw,
                               app->editor_font, app->code_font, dst_sess);
    }
    os_mem_free(data);
    note_data_sync_base_tweaks(app);
    scratch_end(scratch);
}

void note_app_load_config(NoteApp *app) {
    note_app_load_config_ex(app, 0);
}

static void note_sb_sanitized(StrBuf *sb, const char *s, b32 strip_pipe) {
    if (!s) return;
    for (const char *p = s; *p; ++p) {
        char ch = *p;
        if (ch == '\r' || ch == '\n') ch = ' ';
        else if (strip_pipe && ch == '|') ch = '/';
        sb_char(sb, ch);
    }
}

static void note_sb_kv(StrBuf *sb, const char *key, const char *val) {
    sb_cstr(sb, key);
    note_sb_sanitized(sb, val, 0);
    sb_char(sb, '\n');
}

b32 note_app_save_config(NoteApp *app) {
    if (!app) return 0;
    if (app->no_config) return 1;
    if (app->config_dir[0]) os_fs_mkdir_p(app->config_dir);

    ArenaTemp scratch = scratch_begin(0, 0);
    char *cfg_path = arena_push(scratch.arena, char, PATH_CAP);
    char *out_buf = arena_push_raw(scratch.arena, char, NOTE_INI_OUT_CAP);
    if (!note_make_config_path(app, cfg_path, PATH_CAP)) {
        app->config_write_failed = 1;
        note_app_set_status(app, "Warning: could not save config.ini");
        scratch_end(scratch);
        return 0;
    }

    StrBuf sb = sb_from_buf(out_buf, NOTE_INI_OUT_CAP);
    NoteMarginMode wm = (app->wide_margin < NOTE_MARGIN_COUNT) ? app->wide_margin : NOTE_MARGIN_AUTO;
    sb_fmt(&sb, "[settings]\ntheme = %s\nwide_margin = %s\nlanguage = %s\n",
           note_app_theme(app)->id, kNoteMarginKeys[wm], app->ui_lang_pref[0] ? app->ui_lang_pref : "auto");
    note_sb_kv(&sb, "editor_font = ", app->editor_font[0] ? app->editor_font : NOTE_DEFAULT_EDITOR_FONT);
    note_sb_kv(&sb, "code_font = ", app->code_font[0] ? app->code_font : NOTE_DEFAULT_EDITOR_FONT);
    OS_FontRenderMode rm = (app->font_render_mode < OS_FONT_RENDER_COUNT) ? app->font_render_mode : OS_FONT_RENDER_AUTO;
    sb_fmt(&sb, "editor_font_size = %d\nfont_render = %s\nzoom = %.3f\n",
           app->editor_font_size, kNoteFontRenderKeys[rm], (f64)app->zoom);
    sb_fmt(&sb, "show_line_numbers = %d\ncode_line_numbers = %d\ndefault_wysiwyg = %d\nshow_minimap = %d\n"
                "show_dir_browser = %d\nformat_on_save = %d\nfirst_run_done = %d\nword_wrap = %d\nshow_whitespace = %d\n"
                "syntax_highlight = %d\nauto_indent = %d\nsmart_wrap_selection = %d\nuse_spaces = %d\ntab_width = %d\nscroll_smooth = %d\n",
           app->show_line_numbers ? 1 : 0, app->code_line_numbers ? 1 : 0, app->default_wysiwyg ? 1 : 0,
           app->show_minimap ? 1 : 0, app->show_dir_browser ? 1 : 0, app->format_on_save ? 1 : 0,
           app->first_run_done ? 1 : 0, app->word_wrap ? 1 : 0, app->show_whitespace ? 1 : 0,
           app->syntax_highlight ? 1 : 0, app->auto_indent ? 1 : 0, app->smart_wrap_selection ? 1 : 0,
           app->use_spaces ? 1 : 0, app->tab_width, app->scroll_smooth ? 1 : 0);
    sb_fmt(&sb, "scroll_speed = %.3f\nscroll_override = %d\nclassic_menus = %d\nrestore_session = %d\n"
                "agent_ipc = %d\nshow_word_count = %d\nupdate_auto_check = %d\nspell_check = %d\n",
           (f64)app->scroll_speed, app->scroll_override ? 1 : 0, app->classic_menus ? 1 : 0,
           app->restore_session ? 1 : 0, app->agent_ipc_enabled ? 1 : 0,
           app->show_word_count ? 1 : 0, app->update_auto_check ? 1 : 0, app->spell_check ? 1 : 0);
    if (app->last_open_dir[0]) note_sb_kv(&sb, "last_open_dir = ", app->last_open_dir);
    note_sb_kv(&sb, "update_url = ", app->update_url[0] ? app->update_url : NOTE_DEFAULT_UPDATE_URL);
    if (app->update_fallback_url[0]) note_sb_kv(&sb, "update_fallback_url = ", app->update_fallback_url);
    if (app->update_pubkey[0]) note_sb_kv(&sb, "update_pubkey = ", app->update_pubkey);
    if (app->saved_win.w > 0 && app->saved_win.h > 0) sb_fmt(&sb, "win_w = %d\nwin_h = %d\n", app->saved_win.w, app->saved_win.h);
    if (app->saved_win.has_pos) sb_fmt(&sb, "win_x = %d\nwin_y = %d\n", app->saved_win.x, app->saved_win.y);
    sb_fmt(&sb, "win_max = %d\n", app->saved_win.maximized ? 1 : 0);
    note_v3_ini_write(app, &sb);

    note_tweaks_write_ini(&sb, note_data_tweaks_for_save(app));

    if (app->recent_count > 0) {
        sb_cstr(&sb, "\n[recent]\n");
        for (i32 i = 0; i < app->recent_count && i < NOTE_MAX_RECENT; ++i) {
            const NoteRecentItem *it = &app->recent[i];
            if (!it->path[0]) continue;
            sb_fmt(&sb, "recent_%d = %c%s|%lld|", i, it->is_scratch ? 'S' : 'F',
                   it->pinned ? "P" : "", (i64)it->mtime_sec);
            note_sb_escape_field(&sb, it->label);
            sb_char(&sb, '|');
            note_sb_escape_field(&sb, it->path);
            sb_char(&sb, '\n');
        }
    }
    note_sb_write_file_prefs(&sb, app);
    note_keybinds_ini_write(app, &sb);
    note_viewstate_capture_all(app);
    (void)note_viewstate_save_disk(app);
    if (!app->is_secondary_instance) {
        (void)note_bincache_save_session(app);
        (void)note_bincache_save_history(app);
    }
    if (sb.len <= 0 || sb.len + 1 >= sb.cap) {
        app->config_write_failed = 1;
        note_app_set_status(app, "Warning: could not save config.ini");
        scratch_end(scratch);
        return 0;
    }
    u64 cfg_hash = hash64_bytes(sb.buf, sb.len);
    b32 saved = os_fs_write_file_atomic_fast(cfg_path, sb.buf, sb.len);
    if (saved) {
        i64 mt = os_fs_mtime_sec(cfg_path);
        app->last_saved_cfg_mtime = mt;
        app->last_saved_cfg_hash = cfg_hash;
        app->config_mtime_sec = mt;
        app->config_write_failed = 0;
    } else {
        app->config_write_failed = 1;
        note_app_set_status(app, "Warning: could not save config.ini");
    }
    scratch_end(scratch);
    return saved;
}

void note_app_poll_config_reload(NoteApp *app, f64 now_sec) {
    if (!app || app->no_config) return;
    if (app->next_config_poll_t > 0.0 && now_sec < app->next_config_poll_t) return;
    app->next_config_poll_t = now_sec + app->tw.config_reload_sec;
    (void)note_data_layer_poll_reload(app, now_sec);
    (void)note_plugins_poll_reload(app, now_sec);

    ArenaTemp scratch = scratch_begin(0, 0);
    char *cfg_path = arena_push(scratch.arena, char, PATH_CAP);
    if (!note_make_config_path(app, cfg_path, PATH_CAP)) {
        scratch_end(scratch);
        return;
    }
    i64 mt = os_fs_mtime_sec(cfg_path);
    if (mt <= 0) {
        app->config_mtime_sec = 0;
        app->last_saved_cfg_mtime = 0;
    }
    if (mt <= 0 || (mt == app->config_mtime_sec && mt != app->last_saved_cfg_mtime)) {
        scratch_end(scratch);
        return;
    }
    u8 *data = 0;
    isize len = 0;
    if (os_fs_read_file(cfg_path, NOTE_INI_MAX_BYTES, &data, &len) && data && len > 0) {
        u64 cfg_hash = hash64_bytes(data, len);
        app->config_mtime_sec = mt;
        if (cfg_hash != app->last_saved_cfg_hash) {
            NoteTweaks *tmp_tw = arena_new(scratch.arena, NoteTweaks);
            *tmp_tw = note_tweaks_defaults();
            char *tmp_font = arena_push(scratch.arena, char, OS_FONT_NAME_CAP);
            char *tmp_cfont = arena_push(scratch.arena, char, OS_FONT_NAME_CAP);
            cstr_copy_cstr(tmp_font, OS_FONT_NAME_CAP, app->editor_font);
            cstr_copy_cstr(tmp_cfont, OS_FONT_NAME_CAP, app->code_font);

            note_parse_config_text(app, str_make(data, len), 1, tmp_tw, tmp_font, tmp_cfont, 0);
            app->tw = *tmp_tw;
            note_data_sync_base_tweaks(app);
            app->zoom = f32_clamp(app->tw.zoom_min, app->zoom, app->tw.zoom_max);
            app->scroll_speed = f32_clamp(app->tw.scroll_speed_min, app->scroll_speed, app->tw.scroll_speed_max);

            if (tmp_font[0] && !cstr_eq(tmp_font, app->editor_font) && os_font_set_mono_family(tmp_font)) {
                cstr_copy_cstr(app->editor_font, (isize)sizeof(app->editor_font), tmp_font);
            }
            if (tmp_cfont[0] && !cstr_eq(tmp_cfont, app->code_font) && os_font_set_code_family(tmp_cfont)) {
                cstr_copy_cstr(app->code_font, (isize)sizeof(app->code_font), tmp_cfont);
            }
            os_font_set_render_mode(app->font_render_mode);
            app->last_saved_cfg_hash = cfg_hash;
            app->last_saved_cfg_mtime = 0;
            app->fast_paint.valid = 0;
            note_app_set_status(app, "Reloaded config.ini");
        } else if (app->last_saved_cfg_mtime == mt && os_unix_time_sec() > mt) {
            app->last_saved_cfg_mtime = 0;
        }
    }
    os_mem_free(data);
    note_data_sync_base_tweaks(app);
    scratch_end(scratch);
}

static void note_app_save_viewstate_now(NoteApp *app) {
    note_viewstate_capture_all(app);
    (void)note_viewstate_save_disk(app);
}
void note_app_set_theme(NoteApp *app, ThemeId id) { note_app_set_theme_idx(app, (i32)id); }
void note_app_toggle_theme(NoteApp *app) {
    if (!app) return;
    note_app_set_theme(app, (app->theme_id == THEME_DARK) ? THEME_LIGHT : THEME_DARK);
}
Str note_margin_mode_label(NoteMarginMode mode) {
    return str_from_cstr(kNoteMarginLabels[(mode < NOTE_MARGIN_COUNT) ? mode : NOTE_MARGIN_AUTO]);
}
void note_app_apply_margin_live(NoteApp *app, NoteMarginMode mode) {
    if (app && mode < NOTE_MARGIN_COUNT) app->wide_margin = mode;
}
void note_app_set_margin(NoteApp *app, NoteMarginMode mode) {
    if (!app || mode >= NOTE_MARGIN_COUNT) return;
    app->wide_margin = mode;
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    note_app_set_status_fmt(app, "Wide margin: %s", kNoteMarginLabels[mode]);
}

void note_app_toggle_distraction_free(NoteApp *app) {
    if (!app) return;
    b32 next = !app->distraction_free;
    app->distraction_free = next;
    if (next) {
        note_app_close_popover(app, 1);
        app->find_open = 0;
        app->replace_open = 0;
        app->goto_open = 0;
        app->focus = FOCUS_EDITOR;
        if (!os_window_is_fullscreen()) os_window_toggle_fullscreen();
        char kb[NOTE_TITLE_CAP];
        Str sc = note_cmd_shortcut_label(app, CMD_TOGGLE_DISTRACTION_FREE, kb, (isize)sizeof(kb));
        if (sc.len > 0) note_app_set_status_fmt(app, "Distraction-free mode (%.*s to exit)", (i32)sc.len, sc.cdata);
        else note_app_set_status(app, "Distraction-free mode");
    } else {
        if (os_window_is_fullscreen()) os_window_toggle_fullscreen();
        note_app_set_status(app, "Exited distraction-free mode");
    }
}

static void note_apply_font_field(NoteApp *app, char *dst, isize dst_cap, const char *family,
                                  b32 is_code, b32 commit) {
    if (!app || !dst) return;
    const char *target = (family && family[0]) ? family : NOTE_DEFAULT_EDITOR_FONT;
    if (!cstr_eq(dst, target)) {
        b32 ok = is_code ? os_font_set_code_family(target) : os_font_set_mono_family(target);
        if (!ok) return;
        cstr_copy_cstr(dst, dst_cap, target);
        app->fast_paint.valid = 0;
    }
    if (commit) {
        note_app_mark_config_dirty(app, 1, app->last_time_sec);
        note_app_set_status_fmt(app, is_code ? "Code font: %s" : "Font: %s", dst);
    }
}

void note_app_apply_editor_font_live(NoteApp *app, const char *family) { note_apply_font_field(app, app ? app->editor_font : 0, OS_FONT_NAME_CAP, family, 0, 0); }
void note_app_set_editor_font(NoteApp *app, const char *family) { note_apply_font_field(app, app ? app->editor_font : 0, OS_FONT_NAME_CAP, family, 0, 1); }
void note_app_apply_code_font_live(NoteApp *app, const char *family) { note_apply_font_field(app, app ? app->code_font : 0, OS_FONT_NAME_CAP, family, 1, 0); }
void note_app_set_code_font(NoteApp *app, const char *family) { note_apply_font_field(app, app ? app->code_font : 0, OS_FONT_NAME_CAP, family, 1, 1); }

void note_app_set_editor_font_size(NoteApp *app, i32 px) {
    if (!app) return;
    i32 clamped = i32_clamp(NOTE_FONT_SIZE_MIN, px, NOTE_FONT_SIZE_MAX);
    if (clamped == app->editor_font_size) return;
    app->editor_font_size = clamped;
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    note_app_set_status_fmt(app, "Font size: %dpx", clamped);
}

void note_app_apply_font_render_live(NoteApp *app, OS_FontRenderMode mode) {
    if (!app || mode >= OS_FONT_RENDER_COUNT) return;
    if (app->font_render_mode == mode) return;
    app->font_render_mode = mode;
    os_font_set_render_mode(mode);
}

void note_app_set_font_render(NoteApp *app, OS_FontRenderMode mode) {
    if (!app || mode >= OS_FONT_RENDER_COUNT) return;
    app->font_render_mode = mode;
    os_font_set_render_mode(mode);
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    if (mode == OS_FONT_RENDER_AUTO) {
        OS_FontRenderMode eff = os_font_effective_render_mode();
        const char *lbl = (eff < OS_FONT_RENDER_COUNT) ? kNoteFontRenderLabels[eff] : "Grayscale";
        note_app_set_status_fmt(app, "Font rendering: Auto (%s)", lbl);
    } else {
        note_app_set_status_fmt(app, "Font rendering: %s", kNoteFontRenderLabels[mode]);
    }
}

/* ---- Tabs, Scratch Files & Recent Files ---- */
i32  note_app_open_path_ex_inner(NoteApp *app, const char *path, b32 is_scratch, b32 replace_current);
i32  note_app_open_path_inner(NoteApp *app, const char *path, b32 is_scratch);
b32  note_app_finish_save_as_inner(NoteApp *app, i32 idx, const char *out_path);
void note_app_close_tab_inner(NoteApp *app, i32 idx, b32 force_discard);
#define note_app_open_path_ex note_app_open_path_ex_inner
#define note_app_open_path note_app_open_path_inner
#define note_app_finish_save_as note_app_finish_save_as_inner
#define note_app_close_tab note_app_close_tab_inner
#include "app/note_scratch.h"
#undef note_app_open_path_ex
#undef note_app_open_path
#undef note_app_finish_save_as
#undef note_app_close_tab

i32 note_app_open_path_ex(NoteApp *app, const char *path, b32 is_scratch, b32 replace_current) {
    NoteTab *prev = note_app_active_tab(app);
    i32 prev_idx = app ? app->active_tab : IDX_NONE;
    u64 prev_uid = prev ? prev->tab_uid : 0;
    void *prev_hist = prev ? prev->nav_hist : 0, *prev_sql = prev ? prev->sqlite_view : 0;
    b32 prev_empty = note_tab_is_empty_untouched_scratch(prev), prev_scr = prev ? prev->is_scratch : 0;
    i64 prev_cur = prev ? prev->doc.cursor : 0, prev_top = prev ? prev->top_line : 0;
    u32 prev_view = prev ? (u32)prev->view_id : (u32)VIEW_RAW;
    ArenaTemp sc = scratch_begin(0, 0);
    char *prev_uri = arena_push(sc.arena, char, PATH_CAP);
    if (prev && !prev->is_diff && !prev_empty) {
        const char *u = (prev->is_virtual_doc && prev->virtual_uri[0]) ? prev->virtual_uri : prev->path;
        if (u && u[0]) cstr_copy_cstr(prev_uri, PATH_CAP, u);
    }
    i32 idx = note_app_open_path_ex_inner(app, path, is_scratch, replace_current);
    if (idx >= 0 && app && app->tabs && idx < app->tab_count) {
        NoteTab *t = &app->tabs[idx];
        if (idx == prev_idx && t->tab_uid != prev_uid) {
            if (prev_sql && prev_sql != t->sqlite_view) {
                NoteTab *dt = arena_new(sc.arena, NoteTab);
                dt->sqlite_view = prev_sql;
                note_tab_free_sqlite(dt);
            }
            t->nav_hist = prev_hist;
            if (prev_uri[0]) note_tab_hist_push_ex(t, prev_uri, prev_cur, prev_top, prev_view, 1, prev_scr);
        }
        if (t->path[0]) note_tab_hist_push_ex(t, t->path, t->doc.cursor, t->top_line, (u32)t->view_id, 1, t->is_scratch);
        note_doc_mode_sync(t);
    }
    scratch_end(sc);
    return idx;
}

i32 note_app_open_path(NoteApp *app, const char *path, b32 is_scratch) {
    return note_app_open_path_ex(app, path, is_scratch, 0);
}

b32 note_app_finish_save_as(NoteApp *app, i32 idx, const char *out_path) {
    b32 ok = note_app_finish_save_as_inner(app, idx, out_path);
    if (ok && app && app->tabs && idx >= 0 && idx < app->tab_count) {
        NoteTab *t = &app->tabs[idx];
        if (t->path[0]) note_tab_hist_push(t, t->path, t->doc.cursor, t->top_line);
        note_doc_mode_sync(t);
    }
    return ok;
}

void note_app_close_tab(NoteApp *app, i32 idx, b32 force_discard) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count) return;
    NoteTab *t = &app->tabs[idx];
    b32 will_close = (t->is_diff || t->is_scratch || !t->doc.dirty || force_discard) ? 1 : 0;
    b32 closing_last = (will_close && app->tab_count == 1) ? 1 : 0;
    if (will_close) {
        note_tab_hist_free(t);
        note_tab_free_sqlite(t);
    }
    if (closing_last) app->confirm_quit_after = 1;
    note_app_close_tab_inner(app, idx, force_discard);
    if (closing_last && app->tab_count <= 0) {
        app->active_tab = IDX_NONE;
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
        note_app_sync_window_title(app);
    }
}
/* ---- App Lifecycle ---- */
void note_app_init_opts(NoteApp *app, b32 secondary_instance, b32 no_config) {
    if (!app) return;
    mem_zero(app, sizeof(*app));
    app->is_secondary_instance = secondary_instance ? 1 : 0;
    app->no_config = no_config ? 1 : 0;
    app->perm = arena_create(MB(NOTE_PERM_ARENA_MB));
    app->frame = arena_create(MB(NOTE_FRAME_ARENA_MB));
    app->tw = note_tweaks_defaults();
    app->theme_id = THEME_DARK;
    app->wide_margin = NOTE_MARGIN_AUTO;
    cstr_copy_cstr(app->editor_font, (isize)sizeof(app->editor_font), NOTE_DEFAULT_EDITOR_FONT);
    cstr_copy_cstr(app->code_font, (isize)sizeof(app->code_font), NOTE_DEFAULT_EDITOR_FONT);
    app->editor_font_size = NOTE_FONT_SIZE_DEF;
    app->font_render_mode = OS_FONT_RENDER_AUTO;
    app->zoom = 1.0f;
    app->dpi_scale = 1.0f;
    app->show_line_numbers = 1;
    app->code_line_numbers = 1;
    app->default_wysiwyg = 1;
    app->spell_check = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->auto_indent = 1;
    app->smart_wrap_selection = 1;
    app->use_spaces = 1;
    app->tab_width = NOTE_TAB_WIDTH_DEF;
    app->scroll_smooth = 1;
    app->os_scroll_mult = os_detect_scroll_multiplier();
    app->scroll_speed = 1.0f;
    app->classic_menus = 1;
    app->restore_session = 1;
    app->agent_ipc_enabled = 1;
    app->update_auto_check = 1;
    note_v3_init_defaults(app);
    app->saved_win.w = app->tw.default_win_w;
    app->saved_win.h = app->tw.default_win_h;
    cstr_copy_cstr(app->update_url, (isize)sizeof(app->update_url), NOTE_DEFAULT_UPDATE_URL);
    textbox_set(&app->updater_url_box, str_from_cstr(app->update_url));
    textbox_set(&app->updater_fallback_box, STR_EMPTY);
    app->confirm_close_tab = IDX_NONE;
    app->dragging_tab_idx = IDX_NONE;
    app->drag_tab_target_idx = IDX_NONE;
    app->recent_hover_idx = IDX_NONE;
    app->tab_hover_idx = IDX_NONE;
    app->recent_meta_dirty = 1;
    app->prev_focused_state = 1;
    app->caret_visible = 1;
    app->last_time_sec = os_now_sec();
    app->caret_blink_epoch = app->last_time_sec;
    app->next_config_poll_t = app->no_config ? 0.0 : (app->last_time_sec + app->tw.config_reload_sec);
    os_get_app_dir(OS_DIR_CONFIG, "notedesk", app->config_dir, (isize)sizeof(app->config_dir));
    os_get_app_dir(OS_DIR_CACHE, "notedesk", app->cache_dir, (isize)sizeof(app->cache_dir));
    if (app->config_dir[0]) {
        isize slen = cstr_fmt(app->scratch_dir, (isize)sizeof(app->scratch_dir),
                              "%s" NOTE_PATH_SEP "scratches", app->config_dir);
        if (slen <= 0 || slen >= (isize)sizeof(app->scratch_dir)) app->scratch_dir[0] = 0;
    } else cstr_copy_cstr(app->scratch_dir, (isize)sizeof(app->scratch_dir), "scratches");
    app->tabs = arena_push(&app->perm, NoteTab, NOTE_MAX_TABS);
    app->recent_meta = arena_push(&app->perm, NoteRecentMeta, NOTE_MAX_RECENT);
    app->file_prefs = arena_push(&app->perm, NoteFilePref, NOTE_MAX_FILE_PREFS);
    app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
    app->img_scale_cache = (ImgScaleCache *)os_mem_calloc(1, sizeof(ImgScaleCache));
    app->overlay_cur = IDX_NONE;
    if (!app->no_config) {
        note_data_layer_init(app);
        note_plugins_init(app);
        (void)note_viewstate_load_disk(app);
        ArenaTemp scratch = scratch_begin(0, 0);
        NoteSessionList sess = { .items = arena_push(scratch.arena, NoteSessionEntry, NOTE_MAX_TABS) };
        note_app_load_config_ex(app, &sess);
        if (!app->is_secondary_instance && app->restore_session) {
            if (!note_bincache_load_session(app) && sess.count > 0) {
                note_app_restore_session_list(app, &sess);
                (void)note_bincache_save_session(app);
            }
            (void)note_bincache_load_history(app);
            for (i32 i = 0; i < app->tab_count; ++i) {
                NoteTab *rt = &app->tabs[i];
                if (!rt->nav_hist && !rt->is_diff && rt->path[0] &&
                    (!rt->is_scratch || rt->scratch_has_file)) {
                    note_tab_hist_push(rt, rt->path, rt->doc.cursor, rt->top_line);
                }
                note_doc_mode_sync(rt);
            }
        }
        scratch_end(scratch);
    }
    note_i18n_init(app);
    if (!app->saved_win.has_pos && !app->saved_win.maximized && app->saved_win.w == app->tw.default_win_w) {
        app->saved_win.w = i32_min(app->saved_win.w, NOTE_SANE_WIN_W);
        app->saved_win.h = i32_min(app->saved_win.h, NOTE_SANE_WIN_H);
    }
    app->loaded_win = app->saved_win;
    if (app->tab_count == 0) (void)note_app_new_scratch_tab(app, 1);
    app->config_save_state = CFG_SAVE_CLEAN;
    app->config_save_at = 0.0;
}
void note_app_init_ex(NoteApp *app, b32 secondary_instance) { note_app_init_opts(app, secondary_instance, 0); }
void note_app_init(NoteApp *app) { note_app_init_opts(app, 0, 0); }
void note_app_shutdown(NoteApp *app) {
    if (!app) return;
    note_app_flush_scratches_and_undo(app, os_now_sec(), 1);
    note_jobs_flush_io();
    if (app->config_save_state != CFG_SAVE_CLEAN) {
        note_app_save_config(app);
        app->config_save_state = CFG_SAVE_CLEAN;
    } else if (!app->no_config) {
        note_app_save_viewstate_now(app);
        if (!app->is_secondary_instance) (void)note_bincache_save_history(app);
    }
    os_instance_release(&app->instance_lock);
    if (app->img_scale_cache) {
        img_scale_cache_shutdown(app->img_scale_cache);
        os_mem_free(app->img_scale_cache);
        app->img_scale_cache = 0;
    }
    note_md_img_cache_free(app);
    note_app_free_agent_ckpts(app);
    note_diff_free(app);
    note_keybinds_free(app);
    note_kbd_assign_free(app);
    note_theme_studio_free(app);
    note_addr_bar_free(app);
    note_plumber_free(app);
    note_macro_free(app);
    note_plugins_free(app);
    note_tasks_free(app);
    note_dir_browser_free(app);
    note_data_layer_free(app);
    note_i18n_free(app);
    note_a11y_shutdown(app);
    note_viewstate_free(app);
    note_app_free_v3_app(app);
    if (app->tabs) {
        for (i32 i = 0; i < app->tab_count; ++i) {
            if (!app->tabs[i].doc.dirty) note_recovery_clear_tab(app, &app->tabs[i]);
            note_tab_free_v3_ext(&app->tabs[i]);
            note_tab_hist_free(&app->tabs[i]);
            note_tab_free_sqlite(&app->tabs[i]);
            note_tab_free_bin_view(&app->tabs[i]);
            note_tab_free_vis_preview(&app->tabs[i]);
            note_tab_free_diff_view(&app->tabs[i]);
            note_tab_free_diff_snaps(&app->tabs[i]);
            note_tab_free_table_state(&app->tabs[i]);
            note_tab_free_md_caches(&app->tabs[i]);
            note_tab_free_syn_cache(&app->tabs[i]);
            note_bookmarks_free(&app->tabs[i]);
            note_asset_store_free(&app->tabs[i].assets);
            note_sheet_book_free(&app->tabs[i].sheets);
            doc_free(&app->tabs[i].doc);
        }
    }
    app->tab_count = 0;
    app->tabs = 0;
    app->recent_meta = 0;
    app->file_prefs = 0;
    app->overlays = 0;
    app->font_families = 0;
    arena_destroy(&app->frame);
    arena_destroy(&app->perm);
}
