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
    FPREF_OVR_INHERIT = 0,
    FPREF_OVR_OFF     = 1,
    FPREF_OVR_ON      = 2,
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
    if (!app || !app->file_prefs || !tab || tab->is_scratch || tab->is_diff ||
        tab->is_virtual_doc || !tab->path[0] || field_mask == 0) {
        return;
    }
    if (note_path_is_app_scratch(app, tab->path)) return;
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
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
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
        b32 eff_wrap = (ext && ext->wrap_ovr == (u8)FPREF_OVR_OFF) ? 0
                     : (ext && ext->wrap_ovr == (u8)FPREF_OVR_ON)  ? 1
                     : (app->word_wrap ? 1 : 0);
        p->word_wrap = eff_wrap;
    }
    if ((eff_mask & (u32)FPREF_WHITESPACE) != 0) {
        b32 eff_ws = (ext && ext->ws_ovr == (u8)FPREF_OVR_OFF) ? 0
                   : (ext && ext->ws_ovr == (u8)FPREF_OVR_ON)  ? 1
                   : (app->show_whitespace ? 1 : 0);
        p->show_whitespace = eff_ws;
    }
    if ((eff_mask & (u32)FPREF_LINE_NUMS) != 0) {
        b32 eff_ln = (ext && ext->ln_manual) ? (ext->ln_override ? 1 : 0)
                                             : (app->show_line_numbers ? 1 : 0);
        p->show_line_numbers = eff_ln;
    }
    if ((eff_mask & (u32)FPREF_MARGIN) != 0) {
        NoteMarginMode m = (ext && ext->margin_ovr > 0 && (u32)(ext->margin_ovr - 1u) < (u32)NOTE_MARGIN_COUNT)
                               ? (NoteMarginMode)(ext->margin_ovr - 1u)
                               : app->wide_margin;
        p->wide_margin = (m < NOTE_MARGIN_COUNT) ? m : NOTE_MARGIN_AUTO;
    }
    p->mask |= eff_mask;
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
}

void note_app_clear_file_pref_field(NoteApp *app, const NoteTab *tab, u32 field_mask) {
    if (!app || !app->file_prefs || !tab || tab->is_scratch || tab->is_diff ||
        tab->is_virtual_doc || !tab->path[0] || field_mask == 0) {
        return;
    }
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
    if (!app || !app->file_prefs || !tab || tab->is_scratch || tab->is_diff ||
        tab->is_virtual_doc || !tab->path[0]) {
        return;
    }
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
    u32 v3_mask = (u32)(FPREF_WRAP | FPREF_WHITESPACE | FPREF_LINE_NUMS | FPREF_MARGIN);
    if ((p->mask & v3_mask) != 0) {
        NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
        if (ext) {
            if ((p->mask & (u32)FPREF_WRAP) != 0) {
                ext->wrap_ovr = p->word_wrap ? (u8)FPREF_OVR_ON : (u8)FPREF_OVR_OFF;
            }
            if ((p->mask & (u32)FPREF_WHITESPACE) != 0) {
                ext->ws_ovr = p->show_whitespace ? (u8)FPREF_OVR_ON : (u8)FPREF_OVR_OFF;
            }
            if ((p->mask & (u32)FPREF_LINE_NUMS) != 0) {
                ext->ln_manual = 1;
                ext->ln_override = p->show_line_numbers ? 1 : 0;
            }
            if ((p->mask & (u32)FPREF_MARGIN) != 0 && p->wide_margin < NOTE_MARGIN_COUNT) {
                ext->margin_ovr = (u8)(p->wide_margin + 1u);
            }
        }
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
    if (plen <= 0 || note_path_is_app_scratch(app, p->path)) {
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

/* ---- Recent File Bookmark / Pin Ordering Helpers ---- */

static b32 note_ini_is_pinned_tag(Str s) {
    return (s.len >= 2 && (s.data[1] == 'P' || s.data[1] == 'p' || s.data[1] == '*')) ? 1 : 0;
}

static void note_recent_normalize_pins(NoteApp *app) {
    if (!app || app->recent_count <= 1) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteRecentItem *tmp = arena_push(scratch.arena, NoteRecentItem, NOTE_MAX_RECENT);
    i32 n = i32_min(app->recent_count, NOTE_MAX_RECENT);
    i32 w = 0;
    for (i32 i = 0; i < n; ++i) {
        if (app->recent[i].pinned) tmp[w++] = app->recent[i];
    }
    for (i32 i = 0; i < n; ++i) {
        if (!app->recent[i].pinned) tmp[w++] = app->recent[i];
    }
    mem_copy(app->recent, tmp, (usize)w * sizeof(NoteRecentItem));
    app->recent_count = w;
    scratch_end(scratch);
}

static b32 note_recent_is_pinned_path(const NoteApp *app, const char *path) {
    if (!app || !path || !path[0]) return 0;
    for (i32 i = 0; i < app->recent_count && i < NOTE_MAX_RECENT; ++i) {
        if (cstr_eq(app->recent[i].path, path)) return app->recent[i].pinned ? 1 : 0;
    }
    return 0;
}

static void note_recent_insert_ordered(NoteApp *app, const NoteRecentItem *item) {
    if (!app || !item || !item->path[0]) return;
    i32 pin_end = 0;
    while (pin_end < app->recent_count && pin_end < NOTE_MAX_RECENT && app->recent[pin_end].pinned) {
        pin_end++;
    }
    if (item->pinned) {
        i32 keep = i32_min(app->recent_count, NOTE_MAX_RECENT - 1);
        if (keep > 0) mem_move(&app->recent[1], &app->recent[0], (usize)keep * sizeof(NoteRecentItem));
        app->recent[0] = *item;
        app->recent_count = keep + 1;
        return;
    }
    if (pin_end >= NOTE_MAX_RECENT) return;
    i32 unpinned_cnt = i32_max(0, app->recent_count - pin_end);
    i32 max_unpinned = NOTE_MAX_RECENT - pin_end;
    i32 keep_tail = i32_min(unpinned_cnt, max_unpinned - 1);
    if (keep_tail > 0) {
        mem_move(&app->recent[pin_end + 1], &app->recent[pin_end],
                 (usize)keep_tail * sizeof(NoteRecentItem));
    }
    app->recent[pin_end] = *item;
    app->recent_count = pin_end + keep_tail + 1;
}

void note_app_toggle_recent_pin(NoteApp *app, i32 idx) {
    if (!app || idx < 0 || idx >= app->recent_count || idx >= NOTE_MAX_RECENT) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteRecentItem *moved = arena_new(scratch.arena, NoteRecentItem);
    *moved = app->recent[idx];
    moved->pinned = moved->pinned ? 0 : 1;
    i32 tail = app->recent_count - idx - 1;
    if (tail > 0) {
        mem_move(&app->recent[idx], &app->recent[idx + 1], (usize)tail * sizeof(NoteRecentItem));
    }
    app->recent_count--;
    note_recent_insert_ordered(app, moved);
    scratch_end(scratch);
    note_app_invalidate_recent_meta(app);
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
}
