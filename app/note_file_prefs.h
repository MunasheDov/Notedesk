#pragma once

/*
 * app/note_file_prefs.h — Sparse Per-File Preference LRU Table & INI Persistence (Pure C11).
 * Included exclusively by app/note_config.c. Zero libc, zero POSIX, Win64 stack safe.
 */

enum {
    FPREF_PREFIX_N   = 3,
    FPREF_NUM_FIELDS = 9,
    FPREF_FI_MASK    = 0,
    FPREF_FI_LANG    = 1,
    FPREF_FI_WY      = 2,
    FPREF_FI_SP      = 3,
    FPREF_FI_TW      = 4,
    FPREF_FI_WRAP    = 5,
    FPREF_FI_WS      = 6,
    FPREF_FI_LN      = 7,
    FPREF_FI_MARGIN  = 8,
    FPREF_MASK_ALL   = FPREF_LANG | FPREF_WYSIWYG | FPREF_INDENT |
                       FPREF_WRAP | FPREF_WHITESPACE | FPREF_LINE_NUMS | FPREF_MARGIN,
};

static i32 note_file_pref_find(const NoteApp *app, const char *path) {
    if (!app || !app->file_prefs || !path || !path[0]) return IDX_NONE;
    for (i32 i = 0; i < app->file_pref_count && i < NOTE_MAX_FILE_PREFS; ++i) {
        if (cstr_eq(app->file_prefs[i].path, path)) return i;
    }
    return IDX_NONE;
}

static void note_file_pref_remove_at(NoteApp *app, i32 idx) {
    if (!app || !app->file_prefs || idx < 0 || idx >= app->file_pref_count) return;
    i32 tail = app->file_pref_count - idx - 1;
    if (tail > 0) {
        mem_move(&app->file_prefs[idx], &app->file_prefs[idx + 1],
                 (usize)tail * sizeof(NoteFilePref));
    }
    app->file_pref_count--;
    mem_zero(&app->file_prefs[app->file_pref_count], sizeof(NoteFilePref));
}

static void note_file_pref_move_front(NoteApp *app, i32 idx) {
    if (!app || !app->file_prefs || idx <= 0 || idx >= app->file_pref_count) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteFilePref *tmp = arena_new(scratch.arena, NoteFilePref);
    *tmp = app->file_prefs[idx];
    mem_move(&app->file_prefs[1], &app->file_prefs[0], (usize)idx * sizeof(NoteFilePref));
    app->file_prefs[0] = *tmp;
    scratch_end(scratch);
}

static void note_file_pref_transfer(NoteApp *app, const char *old_path,
                                    const char *new_path, b32 keep_lang) {
    if (!app || !app->file_prefs || !old_path || !old_path[0] || !new_path || !new_path[0]) return;
    i32 oi = note_file_pref_find(app, old_path);
    if (oi < 0) return;
    NoteFilePref *op = &app->file_prefs[oi];
    if (!keep_lang) op->mask &= ~(u32)FPREF_LANG;
    if (op->mask == 0) {
        note_file_pref_remove_at(app, oi);
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
        return;
    }
    i32 ni = note_file_pref_find(app, new_path);
    if (ni >= 0 && ni != oi) {
        note_file_pref_remove_at(app, ni);
        if (ni < oi) oi--;
    }
    cstr_copy_cstr(app->file_prefs[oi].path, (isize)sizeof(app->file_prefs[oi].path), new_path);
    note_file_pref_move_front(app, oi);
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
}

void note_app_save_file_pref(NoteApp *app, const NoteTab *tab, u32 field_mask) {
    if (!app || !app->file_prefs || !tab || !tab->path[0] || field_mask == 0) return;
    u32 eff_mask = field_mask & (u32)FPREF_MASK_ALL;
    if ((eff_mask & (u32)FPREF_LANG) != 0 && !tab->lang_manual) {
        eff_mask &= ~(u32)FPREF_LANG;
    }
    if (eff_mask == 0) return;

    i32 idx = note_file_pref_find(app, tab->path);
    if (idx >= 0) {
        note_file_pref_move_front(app, idx);
    } else {
        i32 keep = i32_min(app->file_pref_count, NOTE_MAX_FILE_PREFS - 1);
        if (keep > 0) {
            mem_move(&app->file_prefs[1], &app->file_prefs[0], (usize)keep * sizeof(NoteFilePref));
        }
        app->file_pref_count = keep + 1;
        mem_zero(&app->file_prefs[0], sizeof(NoteFilePref));
        cstr_copy_cstr(app->file_prefs[0].path, (isize)sizeof(app->file_prefs[0].path), tab->path);
    }

    NoteFilePref *p = &app->file_prefs[0];
    if ((eff_mask & (u32)FPREF_LANG) != 0) {
        p->lang = (tab->lang < SYN_LANG_COUNT) ? tab->lang : SYN_LANG_PLAIN;
    }
    if ((eff_mask & (u32)FPREF_WYSIWYG) != 0) {
        p->md_wysiwyg = tab->md_wysiwyg ? 1 : 0;
    }
    if ((eff_mask & (u32)FPREF_INDENT) != 0) {
        p->use_spaces = tab->tab_use_spaces ? 1 : 0;
        i32 tw = (tab->tab_indent_width > 0) ? tab->tab_indent_width : app->tab_width;
        p->tab_width = i32_clamp(NOTE_TAB_MIN, tw, NOTE_TAB_MAX);
    }
    if ((eff_mask & (u32)FPREF_WRAP) != 0) {
        p->word_wrap = app->word_wrap ? 1 : 0;
    }
    if ((eff_mask & (u32)FPREF_WHITESPACE) != 0) {
        p->show_whitespace = app->show_whitespace ? 1 : 0;
    }
    if ((eff_mask & (u32)FPREF_LINE_NUMS) != 0) {
        p->show_line_numbers = app->show_line_numbers ? 1 : 0;
    }
    if ((eff_mask & (u32)FPREF_MARGIN) != 0) {
        p->wide_margin = (app->wide_margin < NOTE_MARGIN_COUNT)
                             ? app->wide_margin
                             : NOTE_MARGIN_AUTO;
    }
    p->mask |= eff_mask;
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
}

void note_app_clear_file_pref_field(NoteApp *app, const NoteTab *tab, u32 field_mask) {
    if (!app || !app->file_prefs || !tab || !tab->path[0] || field_mask == 0) return;
    i32 idx = note_file_pref_find(app, tab->path);
    if (idx < 0) return;
    NoteFilePref *p = &app->file_prefs[idx];
    if ((p->mask & field_mask) == 0) return;
    p->mask &= ~field_mask;
    if (p->mask == 0) {
        note_file_pref_remove_at(app, idx);
    }
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
}

void note_app_apply_file_prefs(NoteApp *app, NoteTab *tab) {
    if (!app || !app->file_prefs || !tab || !tab->path[0]) return;
    i32 idx = note_file_pref_find(app, tab->path);
    if (idx < 0) return;
    const NoteFilePref *p = &app->file_prefs[idx];
    if ((p->mask & (u32)FPREF_LANG) != 0 && p->lang < SYN_LANG_COUNT) {
        tab->lang = p->lang;
        tab->lang_manual = 1;
    }
    if ((p->mask & (u32)FPREF_WYSIWYG) != 0) {
        tab->md_wysiwyg = (syn_lang_has_wysiwyg(tab->lang) && p->md_wysiwyg) ? 1 : 0;
    }
    if ((p->mask & (u32)FPREF_INDENT) != 0) {
        tab->indent_detected = 1;
        tab->indent_manual = 1;
        tab->tab_use_spaces = p->use_spaces ? 1 : 0;
        tab->tab_indent_width = i32_clamp(NOTE_TAB_MIN, p->tab_width, NOTE_TAB_MAX);
    }
    if ((p->mask & (u32)FPREF_WRAP) != 0) {
        app->word_wrap = p->word_wrap ? 1 : 0;
    }
    if ((p->mask & (u32)FPREF_WHITESPACE) != 0) {
        app->show_whitespace = p->show_whitespace ? 1 : 0;
    }
    if ((p->mask & (u32)FPREF_LINE_NUMS) != 0) {
        app->show_line_numbers = p->show_line_numbers ? 1 : 0;
    }
    if ((p->mask & (u32)FPREF_MARGIN) != 0 && p->wide_margin < NOTE_MARGIN_COUNT) {
        app->wide_margin = p->wide_margin;
    }
}

static void note_ini_parse_file_pref(NoteApp *app, Str key, Str val) {
    if (!app || !app->file_prefs || app->file_pref_count >= NOTE_MAX_FILE_PREFS) return;
    if (key.len <= FPREF_PREFIX_N || !str_starts_with_nocase(key, STR("fp_"))) return;

    i64 fv[FPREF_NUM_FIELDS];
    Str rem = val;
    for (i32 i = 0; i < FPREF_NUM_FIELDS; ++i) {
        Cut c = str_cut(rem, '|');
        if (!c.ok || !str_parse_i64(str_trim(c.head), &fv[i])) return;
        rem = c.tail;
    }
    Str spath = str_trim(rem);
    if (spath.len <= 0) return;
    u32 mask = (fv[FPREF_FI_MASK] > 0) ? ((u32)fv[FPREF_FI_MASK] & (u32)FPREF_MASK_ALL) : 0u;
    if (mask == 0) return;

    NoteFilePref *p = &app->file_prefs[app->file_pref_count];
    mem_zero(p, sizeof(*p));
    isize plen = note_cstr_unescape_field(p->path, (isize)sizeof(p->path), spath);
    if (plen <= 0) {
        mem_zero(p, sizeof(*p));
        return;
    }
    if (note_file_pref_find(app, p->path) >= 0) {
        mem_zero(p, sizeof(*p));
        return;
    }

    p->mask = mask;
    i64 lg = fv[FPREF_FI_LANG];
    p->lang = (lg >= 0 && lg < SYN_LANG_COUNT) ? (SynLang)lg : SYN_LANG_PLAIN;
    p->md_wysiwyg = (fv[FPREF_FI_WY] != 0) ? 1 : 0;
    p->use_spaces = (fv[FPREF_FI_SP] != 0) ? 1 : 0;
    p->tab_width = i32_clamp(NOTE_TAB_MIN, (i32)fv[FPREF_FI_TW], NOTE_TAB_MAX);
    p->word_wrap = (fv[FPREF_FI_WRAP] != 0) ? 1 : 0;
    p->show_whitespace = (fv[FPREF_FI_WS] != 0) ? 1 : 0;
    p->show_line_numbers = (fv[FPREF_FI_LN] != 0) ? 1 : 0;
    i64 mg = fv[FPREF_FI_MARGIN];
    p->wide_margin = (mg >= 0 && mg < NOTE_MARGIN_COUNT) ? (NoteMarginMode)mg : NOTE_MARGIN_AUTO;
    app->file_pref_count++;
}

static void note_sb_write_file_prefs(StrBuf *sb, const NoteApp *app) {
    if (!sb || !app || !app->file_prefs || app->file_pref_count <= 0) return;
    b32 wrote_hdr = 0;
    i32 out_idx = 0;
    for (i32 i = 0; i < app->file_pref_count && i < NOTE_MAX_FILE_PREFS; ++i) {
        const NoteFilePref *p = &app->file_prefs[i];
        if (!p->path[0] || p->mask == 0) continue;
        if (!wrote_hdr) {
            sb_cstr(sb, "\n[file_prefs]\n");
            wrote_hdr = 1;
        }
        sb_fmt(sb, "fp_%d = %u|%u|%d|%d|%d|%d|%d|%d|%u|",
               out_idx++, (u32)p->mask, (u32)p->lang,
               p->md_wysiwyg ? 1 : 0, p->use_spaces ? 1 : 0, p->tab_width,
               p->word_wrap ? 1 : 0, p->show_whitespace ? 1 : 0,
               p->show_line_numbers ? 1 : 0, (u32)p->wide_margin);
        note_sb_escape_field(sb, p->path);
        sb_char(sb, '\n');
    }
}
