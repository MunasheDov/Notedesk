#pragma once

/*
 * app/note_modes.h — Progressive Disclosure Document Modes & POP_MODE Switcher (Pure C11).
 *
 * Included with #define NOTE_MODES_IMPL by app/note_views_dock.h (via app/note_views.c)
 * and without NOTE_MODES_IMPL by app/note_popovers.c for POP_MODE dispatch.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

#include "app/note_ui.h"

Rect        note_mode_pop_calc_rect(const NoteApp *app, const ChromeAnchors *ca, i32 win_w, i32 win_h, f32 z);
void        note_mode_pop_draw(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click);
b32         note_mode_pop_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw);
const char *note_tab_mode_pill_label(const NoteTab *tab);

static inline b32 note_tab_is_prose_doc_view(const NoteTab *tab) {
    if (!tab) return 0;
    return (tab->word_mode || tab->doc_mode == NOTE_MODE_DOCUMENT ||
            tab->codec_id == CODEC_ID_DOCX || tab->codec_id == CODEC_ID_ODT ||
            tab->codec_id == CODEC_ID_DOC || tab->codec_id == CODEC_ID_EPUB ||
            tab->codec_id == CODEC_ID_MOBI || tab->codec_id == CODEC_ID_PDF ||
            tab->codec_id == CODEC_ID_RTF || tab->codec_id == CODEC_ID_DJVU ||
            (tab->doc_mode == NOTE_MODE_HTML && tab->md_wysiwyg)) ? 1 : 0;
}

static inline b32 note_tab_wants_line_numbers(const NoteApp *app, const NoteTab *tab) {
    if (!app || !tab) return 0;
    const NoteTabV3Ext *v3 = note_tab_v3_get(tab);
    if (v3 && v3->ln_manual) return v3->ln_override ? 1 : 0;
    if (note_tab_is_prose_doc_view(tab)) return 0;
    if (tab->doc_mode == NOTE_MODE_CODE) {
        return (app->show_line_numbers || app->code_line_numbers) ? 1 : 0;
    }
    return app->show_line_numbers ? 1 : 0;
}

static inline void note_tab_toggle_line_numbers(NoteApp *app, NoteTab *tab) {
    if (!app) return;
    b32 next = !note_tab_wants_line_numbers(app, tab);
    if (tab && !tab->is_diff && note_tab_is_prose_doc_view(tab)) {
        NoteTabV3Ext *v3 = note_tab_v3_ensure(tab);
        if (v3) {
            v3->ln_manual = 1;
            v3->ln_override = next ? 1 : 0;
        }
        app->fast_paint.valid = 0;
        return;
    }
    app->show_line_numbers = next ? 1 : 0;
    if (tab && !tab->is_diff) {
        NoteTabV3Ext *v3 = note_tab_v3_ensure(tab);
        if (v3) {
            v3->ln_manual = 1;
            v3->ln_override = next ? 1 : 0;
        }
    }
    app->fast_paint.valid = 0;
}

#ifdef NOTE_MODES_IMPL

#include "app/note_i18n.h"

enum {
    NMODE_POP_MIN_W      = 240,
    NMODE_POP_ROW_MIN_H  = 34,
    NMODE_POP_PAD_MIN    = 4,
    NMODE_POP_TEXT_PAD   = 8,
    NMODE_POP_EDGE_PAD   = 12,
    NMODE_POP_CHK_MIN    = 10,
    NMODE_PILL_GAP_MIN   = 4,
    NMODE_PILL_CHEV_MIN  = 8,
    NMODE_PILL_STRIPE_H  = 2,
    NMODE_MOD_MASK       = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
};

static const f32 NMODE_POP_W_DP     = 296.0f;
static const f32 NMODE_POP_ROW_H_DP = 40.0f;
static const f32 NMODE_POP_PAD_DP   = 5.0f;
static const f32 NMODE_POP_CHK_DP   = 11.0f;
static const f32 NMODE_PILL_GAP_DP  = 4.0f;
static const f32 NMODE_PILL_CHEV_DP = 10.0f;

typedef struct {
    const char *pill;
    const char *title;
    const char *desc;
} NoteModeMeta;

static const NoteModeMeta kNoteModeMeta[NOTE_MODE_COUNT] = {
    [NOTE_MODE_PLAIN] = {
        .pill  = "Plain",
        .title = "Plain",
        .desc  = "Clean plain text and distraction-free scratch notes",
    },
    [NOTE_MODE_CODE] = {
        .pill  = "Code",
        .title = "Code",
        .desc  = "Syntax highlighting, indentation and code navigation",
    },
    [NOTE_MODE_DOCUMENT] = {
        .pill  = "Document",
        .title = "Document",
        .desc  = "Word processing with formatting bar and page ruler",
    },
    [NOTE_MODE_MARKDOWN] = {
        .pill  = "Markdown",
        .title = "Markdown",
        .desc  = "Obsidian-style hybrid Markdown WYSIWYG editing",
    },
    [NOTE_MODE_HTML] = {
        .pill  = "HTML",
        .title = "HTML",
        .desc  = "Live HTML WYSIWYG preview and clean source editing",
    },
    [NOTE_MODE_SPREADSHEET] = {
        .pill  = "Sheet",
        .title = "Spreadsheet",
        .desc  = "Interactive CSV, TSV and multi-sheet table grid",
    },
    [NOTE_MODE_DATABASE] = {
        .pill  = "DB",
        .title = "Database",
        .desc  = "SQLite database workbench, schema browser and SQL console",
    },
    [NOTE_MODE_BINARY] = {
        .pill  = "Binary",
        .title = "Binary",
        .desc  = "Binary header inspector and hex viewer",
    },
};

static b32 nmode_path_is_sqlite(const char *path) {
    if (!path || !path[0]) return 0;
    Str p = str_from_cstr(path);
    return (str_ends_with_nocase(p, STR(".sqlite")) ||
            str_ends_with_nocase(p, STR(".sqlite3")) ||
            str_ends_with_nocase(p, STR(".db")) ||
            str_ends_with_nocase(p, STR(".db3"))) ? 1 : 0;
}

static b32 nmode_path_is_code(const char *path) {
    if (!path || !path[0]) return 0;
    Str p = str_from_cstr(path);
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    const char *sep = (s1 && (!s2 || s1 > s2)) ? s1 : s2;
    Str base = str_from_cstr(sep ? (sep + 1) : path);
    if (str_eq_nocase(base, STR("Makefile")) || str_eq_nocase(base, STR("GNUmakefile"))) return 1;
    return (str_ends_with_nocase(p, STR(".gd")) ||
            str_ends_with_nocase(p, STR(".tscn")) ||
            str_ends_with_nocase(p, STR(".tres")) ||
            str_ends_with_nocase(p, STR(".mk")) ||
            str_ends_with_nocase(p, STR(".csproj")) ||
            str_ends_with_nocase(p, STR(".xaml")) ||
            str_ends_with_nocase(p, STR(".xml")) ||
            str_ends_with_nocase(p, STR(".svg")) ||
            str_ends_with_nocase(p, STR(".dot")) ||
            str_ends_with_nocase(p, STR(".gv")) ||
            str_ends_with_nocase(p, STR(".obj")) ||
            str_ends_with_nocase(p, STR(".mtl")) ||
            str_ends_with_nocase(p, STR(".gltf")) ||
            str_ends_with_nocase(p, STR(".stl")) ||
            str_ends_with_nocase(p, STR(".ply"))) ? 1 : 0;
}

static b32 nmode_path_is_log(const char *path) {
    if (!path || !path[0]) return 0;
    return str_ends_with_nocase(str_from_cstr(path), STR(".log"));
}

static const NoteFilePref *nmode_find_file_pref(const NoteApp *app, const char *path) {
    if (!app || !app->file_prefs || !path || !path[0]) return 0;
    for (i32 i = 0; i < app->file_pref_count && i < NOTE_MAX_FILE_PREFS; ++i) {
        if (cstr_eq(app->file_prefs[i].path, path)) return &app->file_prefs[i];
    }
    return 0;
}

NoteDocMode note_doc_mode_derive(const NoteTab *tab) {
    if (!tab || tab->is_diff) return NOTE_MODE_PLAIN;
    if (tab->codec_id == CODEC_ID_SQLITE || tab->view_id == VIEW_SQLITE ||
        nmode_path_is_sqlite(tab->path)) {
        return NOTE_MODE_DATABASE;
    }
    if (tab->doc.is_binary || tab->codec_id == CODEC_ID_BIN ||
        tab->view_id == VIEW_BIN_INFO || tab->view_id == VIEW_HEX) {
        return NOTE_MODE_BINARY;
    }
    if (tab->is_scratch && tab->lang == SYN_LANG_PLAIN && !tab->word_mode &&
        tab->codec_id == CODEC_ID_RAW_TEXT && !tab->sheets && tab->custom_lang_id <= 0) {
        return NOTE_MODE_PLAIN;
    }
    if (tab->codec_id == CODEC_ID_DOCX || tab->codec_id == CODEC_ID_ODT ||
        tab->codec_id == CODEC_ID_DOC || tab->codec_id == CODEC_ID_RTF ||
        tab->codec_id == CODEC_ID_PDF || tab->codec_id == CODEC_ID_MOBI ||
        tab->codec_id == CODEC_ID_DJVU || tab->word_mode) {
        return NOTE_MODE_DOCUMENT;
    }
    if (tab->lang == SYN_LANG_LOG || nmode_path_is_log(tab->path)) {
        return (tab->view_id == VIEW_TABLE || tab->md_wysiwyg) ? NOTE_MODE_SPREADSHEET : NOTE_MODE_PLAIN;
    }
    if (tab->sheets != 0 || syn_lang_is_table(tab->lang) ||
        tab->codec_id == CODEC_ID_XLSX || tab->codec_id == CODEC_ID_ODS) {
        return NOTE_MODE_SPREADSHEET;
    }
    if (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML) {
        return NOTE_MODE_HTML;
    }
    if (tab->lang == SYN_LANG_MARKDOWN || tab->lang == SYN_LANG_ORG ||
        tab->lang == SYN_LANG_ASCIIDOC || tab->lang == SYN_LANG_RST ||
        tab->lang == SYN_LANG_LATEX || tab->codec_id == CODEC_ID_EPUB) {
        return NOTE_MODE_MARKDOWN;
    }
    if (tab->lang != SYN_LANG_PLAIN || tab->custom_lang_id > 0 || nmode_path_is_code(tab->path)) {
        return NOTE_MODE_CODE;
    }
    return NOTE_MODE_PLAIN;
}

const char *note_doc_mode_label(NoteDocMode mode) {
    if (mode >= NOTE_MODE_COUNT) mode = NOTE_MODE_PLAIN;
    return kNoteModeMeta[mode].pill;
}

static inline b32 nmode_tab_has_json_tree(const NoteTab *tab) {
    return (tab && !tab->is_diff && !tab->doc.is_binary && tab->lang == SYN_LANG_JSON) ? 1 : 0;
}

const char *note_tab_mode_pill_label(const NoteTab *tab) {
    if (!tab) return note_doc_mode_label(NOTE_MODE_PLAIN);
    if (!tab->is_diff && tab->view_id == VIEW_JSON_TREE) return "JSON Tree";
    if (!tab->is_diff && (tab->view_id == VIEW_HEX || tab->hex_mode)) return "Hex";
    if (!tab->is_diff && (tab->lang == SYN_LANG_LOG || nmode_path_is_log(tab->path)) &&
        (tab->view_id == VIEW_TABLE || tab->md_wysiwyg)) {
        return "Log Table";
    }
    return note_doc_mode_label(tab->doc_mode);
}

void note_doc_mode_sync(NoteTab *tab) {
    if (!tab) return;
    note_sqlite_adopt_tab(tab);
    if (!tab->doc_mode_manual) {
        tab->doc_mode = note_doc_mode_derive(tab);
    }
}

void note_doc_mode_set(NoteApp *app, NoteTab *tab, NoteDocMode mode, b32 manual) {
    if (!tab || mode >= NOTE_MODE_COUNT) return;
    tab->doc_mode = mode;
    tab->doc_mode_manual = manual ? 1 : 0;

    if (!tab->is_diff) {
        if (mode == NOTE_MODE_DOCUMENT) {
            (void)note_tab_set_view(app, tab, VIEW_WORD);
        } else if (mode == NOTE_MODE_SPREADSHEET) {
            if (!syn_lang_is_table(tab->lang) && !tab->sheets && !tab->doc.is_binary) {
                tab->lang = SYN_LANG_CSV;
                tab->lang_manual = 1;
                tab->custom_lang_id = 0;
                note_tab_free_syn_cache(tab);
            }
            (void)note_tab_set_view(app, tab, VIEW_TABLE);
            if (app) note_app_save_file_pref(app, tab, FPREF_LANG | FPREF_WYSIWYG);
        } else if (mode == NOTE_MODE_HTML) {
            if (!tab->doc.is_binary) {
                tab->lang = SYN_LANG_HTML;
                tab->lang_manual = 1;
                tab->custom_lang_id = 0;
                note_tab_free_syn_cache(tab);
                (void)note_tab_set_view(app, tab, VIEW_HTML_WYSIWYG);
                if (app) note_app_save_file_pref(app, tab, FPREF_LANG | FPREF_WYSIWYG);
            } else {
                (void)note_tab_set_view(app, tab, VIEW_RAW);
            }
        } else if (mode == NOTE_MODE_MARKDOWN) {
            if (!tab->doc.is_binary) {
                tab->lang = SYN_LANG_MARKDOWN;
                tab->lang_manual = 1;
                tab->custom_lang_id = 0;
                note_tab_free_syn_cache(tab);
                (void)note_tab_set_view(app, tab, VIEW_MD_HYBRID);
                if (app) note_app_save_file_pref(app, tab, FPREF_LANG | FPREF_WYSIWYG);
            } else {
                (void)note_tab_set_view(app, tab, VIEW_RAW);
            }
        } else if (mode == NOTE_MODE_DATABASE) {
            (void)note_tab_set_view(app, tab, VIEW_SQLITE);
        } else if (mode == NOTE_MODE_BINARY) {
            if (!note_tab_can_view(tab, VIEW_BIN_INFO) || !note_tab_set_view(app, tab, VIEW_BIN_INFO)) {
                (void)note_tab_set_view(app, tab, VIEW_HEX);
            }
        } else {
            (void)note_tab_set_view(app, tab, VIEW_RAW);
            tab->prev_view_id = VIEW_RAW;
        }
    }

    if (app) {
        app->fast_paint.valid = 0;
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
        b32 is_log_tbl = (mode == NOTE_MODE_SPREADSHEET && (tab->lang == SYN_LANG_LOG || nmode_path_is_log(tab->path))) ? 1 : 0;
        Str ms = note_tr_fmt1(app, I18N_KEY_STATUS_MODE, is_log_tbl ? STR("Log Table") : note_tr_cstr(app, kNoteModeMeta[mode].title));
        note_app_set_status_fmt(app, "%.*s", (i32)ms.len, ms.cdata);
    }
}

void note_tab_apply_smart_defaults(NoteApp *app, NoteTab *tab) {
    if (!app || !tab || tab->is_diff) return;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    b32 prev_sup = v3 ? v3->hist_suppress_view : 0;
    if (v3) v3->hist_suppress_view = 1;
    const NoteFilePref *fp = (!tab->is_scratch && tab->path[0])
                                 ? nmode_find_file_pref(app, tab->path)
                                 : 0;
    b32 has_view_pref = (fp && (fp->mask & (u32)FPREF_WYSIWYG) != 0u) ? 1 : 0;

    if (tab->codec_id == CODEC_ID_SQLITE || nmode_path_is_sqlite(tab->path)) {
        if (!has_view_pref && tab->view_id != VIEW_SQLITE) {
            if (note_tab_can_view(tab, VIEW_SQLITE)) (void)note_tab_set_view(app, tab, VIEW_SQLITE);
            else tab->view_id = VIEW_SQLITE;
        }
        tab->doc_mode = NOTE_MODE_DATABASE;
        if (v3) v3->hist_suppress_view = prev_sup;
        return;
    }

    if (tab->codec_id == CODEC_ID_BIN) {
        if (!has_view_pref && tab->view_id != VIEW_BIN_INFO) {
            if (note_tab_can_view(tab, VIEW_BIN_INFO)) (void)note_tab_set_view(app, tab, VIEW_BIN_INFO);
            else tab->view_id = VIEW_BIN_INFO;
        }
        tab->doc_mode = NOTE_MODE_BINARY;
        if (v3) v3->hist_suppress_view = prev_sup;
        return;
    }

    if (!has_view_pref && note_path_is_auto_3d_preview(tab->path)) {
        if (note_tab_can_view(tab, VIEW_VISUAL_PREVIEW)) {
            (void)note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW);
        } else {
            tab->view_id = VIEW_VISUAL_PREVIEW;
        }
        note_doc_mode_sync(tab);
        if (v3) v3->hist_suppress_view = prev_sup;
        return;
    }

    if (!has_view_pref && app->default_wysiwyg && !tab->doc.is_binary) {
        if (tab->codec_id == CODEC_ID_DOCX || tab->codec_id == CODEC_ID_ODT ||
            tab->codec_id == CODEC_ID_DOC || tab->codec_id == CODEC_ID_RTF) {
            (void)note_tab_set_view(app, tab, VIEW_WORD);
        } else if (tab->codec_id == CODEC_ID_EPUB || tab->codec_id == CODEC_ID_PDF ||
                   tab->codec_id == CODEC_ID_MOBI || tab->codec_id == CODEC_ID_DJVU) {
            if (tab->view_id != VIEW_WORD && tab->view_id != VIEW_MD_HYBRID) {
                (void)note_tab_set_view(app, tab, VIEW_MD_HYBRID);
            }
            if ((tab->codec_id == CODEC_ID_EPUB || tab->codec_id == CODEC_ID_MOBI) &&
                tab->assets && note_asset_store_find(tab->assets, STR("__notedesk_toc__.tsv"))) {
                app->show_outline = 1;
            }
        } else if (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML) {
            (void)note_tab_set_view(app, tab, VIEW_HTML_WYSIWYG);
        } else if (tab->lang == SYN_LANG_MARKDOWN) {
            (void)note_tab_set_view(app, tab, VIEW_MD_HYBRID);
        } else if (tab->lang == SYN_LANG_CSV || tab->lang == SYN_LANG_TSV ||
                   tab->codec_id == CODEC_ID_XLSX || tab->codec_id == CODEC_ID_ODS ||
                   tab->sheets != 0) {
            (void)note_tab_set_view(app, tab, VIEW_TABLE);
        } else if (note_tab_supports_visual_preview(tab)) {
            if (note_tab_can_view(tab, VIEW_VISUAL_PREVIEW)) {
                (void)note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW);
            } else {
                tab->view_id = VIEW_VISUAL_PREVIEW;
            }
        }
    }

    note_doc_mode_sync(tab);
    if (v3) v3->hist_suppress_view = prev_sup;
}

/* ---- Chrome Row-2 Compact Mode Pill ---- */

static void note_chrome_draw_mode_pill(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca,
                                       Rect *row, i32 min_rem_w, i32 f12) {
    NoteApp *app = ui->app;
    app->mode_pill_btn = rect_make(0, 0, 0, 0);
    if (!tab || tab->is_diff) return;

    note_doc_mode_sync(tab);
    Str lbl = (tab->view_id == VIEW_JSON_TREE)
                  ? STR("JSON Tree")
                  : note_tr_cstr(app, note_tab_mode_pill_label(tab));
    i32 chev_sz = ui_sc(ui->f.scale, NMODE_PILL_CHEV_DP, NMODE_PILL_CHEV_MIN);
    i32 pw = chrome_btn_w(ui->f.scale, f12, lbl) + chev_sz + NMODE_PILL_GAP_MIN;
    i32 gap = ui_sc(ui->f.scale, NMODE_PILL_GAP_DP, NMODE_PILL_GAP_MIN);
    if (row->w < pw + gap + min_rem_w) return;

    (void)rect_cut_right(row, gap);
    Rect pill_r = rect_cut_right(row, pw);
    app->mode_pill_btn = pill_r;

    b32 active = (app->popover == POP_MODE) ? 1 : 0;
    UiBtnResult res = ui_button(&ui->f, pill_r, STR_EMPTY, f12, 1, active, 0, 1);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    Color fg = (active && !res.hovered) ? ui->th->accent_fg : ui->th->text;
    i32 tx = pill_r.x + NMODE_POP_TEXT_PAD;
    i32 ty = pill_r.y + (pill_r.h - fm12.line_height) / 2;
    draw_text(ui->f.c, OS_FONT_BOLD, f12, tx, ty, lbl, fg);
    Rect chev_r = rect_make(pill_r.x + pill_r.w - chev_sz - NMODE_PILL_GAP_MIN,
                            pill_r.y + (pill_r.h - chev_sz) / 2, chev_sz, chev_sz);
    draw_icon_aa(ui->f.c, chev_r, DRAW_ICON_CHEVRON_DOWN, fg);
    if (active && pill_r.w > 2) {
        draw_rect_fill(ui->f.c, rect_get_bottom(pill_r, NMODE_PILL_STRIPE_H), ui->th->accent_bg);
    }
    if (res.clicked) chrome_toggle_pop(ui, ca, POP_MODE);
    if (res.hovered) {
        NoteDocMode m = (tab->doc_mode < NOTE_MODE_COUNT) ? tab->doc_mode : NOTE_MODE_PLAIN;
        b32 is_log_tbl = ((tab->lang == SYN_LANG_LOG || nmode_path_is_log(tab->path)) &&
                          (tab->view_id == VIEW_TABLE || tab->md_wysiwyg)) ? 1 : 0;
        Str mname = (tab->view_id == VIEW_JSON_TREE) ? STR("JSON Tree")
                  : (tab->view_id == VIEW_HEX)       ? STR("Hex")
                  : is_log_tbl                       ? STR("Log Table")
                  : note_tr_cstr(app, kNoteModeMeta[m].title);
        Str tip = note_tr_fmt1(app, I18N_KEY_TIP_DOC_MODE, mname);
        chrome_set_tooltip(ui, ca, pill_r, tip, 1);
    }
    chrome_kbd_rclick(ui, pill_r, CMD_OPEN_MODE_PICKER);
}

/* ---- POP_MODE Quick Switcher Popover ---- */

Rect note_mode_pop_calc_rect(const NoteApp *app, const ChromeAnchors *ca, i32 win_w, i32 win_h, f32 z) {
    if (!app || !ca) return rect_make(0, 0, 0, 0);
    const NoteTab *tab = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    i32 row_cnt = nmode_tab_has_json_tree(tab) ? (NOTE_MODE_COUNT + 1) : NOTE_MODE_COUNT;
    i32 pad = ui_sc(z, NMODE_POP_PAD_DP, NMODE_POP_PAD_MIN);
    i32 row_h = ui_sc(z, NMODE_POP_ROW_H_DP, NMODE_POP_ROW_MIN_H);
    i32 avail_w = i32_max(NMODE_POP_MIN_W, win_w - NMODE_POP_EDGE_PAD);
    i32 pw = i32_min(ui_sc(z, NMODE_POP_W_DP, NMODE_POP_MIN_W), avail_w);
    i32 ph = row_cnt * row_h + pad * 2;
    i32 nav_bot = ca->tabs_h + ca->tool_h;
    Rect anc = (app->mode_pill_btn.w > 0) ? app->mode_pill_btn : ca->settings_btn;
    i32 px = (anc.w > 0) ? (anc.x + anc.w - pw) : (win_w - pw);
    i32 py = i32_max(0, nav_bot - 1);
    px = i32_clamp(0, px, i32_max(0, win_w - pw));
    py = i32_clamp(0, py, i32_max(0, win_h - ph));
    return rect_make(px, py, pw, ph);
}

void note_mode_pop_draw(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    if (!ui || !ui->app || !puf) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = puf->scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad = ui_sc(z, NMODE_POP_PAD_DP, NMODE_POP_PAD_MIN);
    i32 row_h = ui_sc(z, NMODE_POP_ROW_H_DP, NMODE_POP_ROW_MIN_H);
    i32 chk_sz = ui_sc(z, NMODE_POP_CHK_DP, NMODE_POP_CHK_MIN);
    i32 tpad = ui_sc(z, (f32)NMODE_POP_TEXT_PAD, NMODE_POP_PAD_MIN);

    NoteTab *tab = note_app_active_tab(app);
    NoteDocMode cur_mode = tab ? tab->doc_mode : NOTE_MODE_PLAIN;
    b32 has_json = nmode_tab_has_json_tree(tab);
    i32 row_cnt = has_json ? (NOTE_MODE_COUNT + 1) : NOTE_MODE_COUNT;
    b32 cur_json = (has_json && tab->view_id == VIEW_JSON_TREE) ? 1 : 0;
    Rect inner = rect_pad(pop_rect, pad);

    UiStyle hidden_st = *puf->style;
    hidden_st.text = rgba(0, 0, 0, 0);
    hidden_st.accent_fg = rgba(0, 0, 0, 0);
    hidden_st.muted = rgba(0, 0, 0, 0);
    UiFrame row_f = *puf;
    row_f.style = &hidden_st;

    i32 chosen = IDX_NONE;
    canvas_push_clip(c, inner);
    for (i32 i = 0; i < row_cnt; ++i) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        b32 is_json_row = (i == NOTE_MODE_COUNT) ? 1 : 0;
        b32 is_cur = is_json_row ? cur_json : ((tab && !cur_json && cur_mode == (NoteDocMode)i) ? 1 : 0);
        b32 is_sel = (app->pop_kbd_idx >= 0) ? (app->pop_kbd_idx == i) : is_cur;

        Str m_title = is_json_row ? STR("JSON Tree") : note_tr_cstr(app, kNoteModeMeta[i].title);
        Str m_desc = is_json_row ? STR("Interactive collapsible JSON tree explorer") : note_tr_cstr(app, kNoteModeMeta[i].desc);
        UiBtnResult rres = ui_list_row(&row_f, rr, m_title,
                                       STR_EMPTY, f12, is_sel, pop_allow_click);
        if (rres.clicked) chosen = i;

        b32 on_accent = (is_sel && !rres.hovered) ? 1 : 0;
        Color fg = on_accent ? th->accent_fg : th->text;
        Color sub_fg = on_accent ? th->accent_fg : th->muted_text;

        i32 tot_th = fm12.line_height + fm11.line_height;
        i32 ty = rr.y + i32_max(1, (rr.h - tot_th) / 2);
        i32 max_tw = i32_max(1, rr.w - tpad * 2 - (is_cur ? (chk_sz + tpad) : 0));

        canvas_push_clip(c, rr);
        draw_text(c, OS_FONT_BOLD, f12, rr.x + tpad, ty,
                  m_title, fg);
        Str fit_desc = note_prev_ellipsize(&app->frame, OS_FONT_REGULAR, f11, m_desc, max_tw);
        draw_text(c, OS_FONT_REGULAR, f11, rr.x + tpad, ty + fm12.line_height, fit_desc, sub_fg);
        if (is_cur) {
            Rect ck_r = rect_make(rr.x + rr.w - tpad - chk_sz,
                                  rr.y + (rr.h - chk_sz) / 2, chk_sz, chk_sz);
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, fg);
        }
        canvas_pop_clip(c);
    }
    canvas_pop_clip(c);

    if (chosen >= 0 && chosen < row_cnt) {
        if (tab) {
            if (chosen == NOTE_MODE_COUNT) {
                if (note_tab_set_view(app, tab, VIEW_JSON_TREE)) note_app_set_status(app, "Mode: JSON Tree");
            } else {
                note_doc_mode_set(app, tab, (NoteDocMode)chosen, 1);
            }
        }
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
    }
}

b32 note_mode_pop_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_MODE) return 0;
    NoteTab *tab = note_app_active_tab(app);
    b32 has_json = nmode_tab_has_json_tree(tab);
    i32 row_cnt = has_json ? (NOTE_MODE_COUNT + 1) : NOTE_MODE_COUNT;
    i32 cur_def = (has_json && tab->view_id == VIEW_JSON_TREE) ? NOTE_MODE_COUNT : (tab ? (i32)tab->doc_mode : 0);
    b32 consumed = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods & (u32)NMODE_MOD_MASK;
        if (k == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (m != 0u) continue;
        if (k == OS_KEY_DOWN || k == OS_KEY_UP) {
            i32 cur = (app->pop_kbd_idx >= 0) ? app->pop_kbd_idx : cur_def;
            i32 step = (k == OS_KEY_DOWN) ? 1 : (row_cnt - 1);
            app->pop_kbd_idx = (cur + step) % row_cnt;
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_HOME) {
            app->pop_kbd_idx = 0;
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_END) {
            app->pop_kbd_idx = row_cnt - 1;
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
            i32 pick = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < row_cnt) ? app->pop_kbd_idx : cur_def;
            if (tab) {
                if (pick == NOTE_MODE_COUNT) {
                    if (note_tab_set_view(app, tab, VIEW_JSON_TREE)) note_app_set_status(app, "Mode: JSON Tree");
                } else {
                    note_doc_mode_set(app, tab, (NoteDocMode)pick, 1);
                }
            }
            note_app_close_popover(app, 0);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return consumed;
}

#endif
