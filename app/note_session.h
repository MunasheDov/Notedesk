#pragma once

/*
 * app/note_session.h — Legacy INI [session] Migration & Session Restore Helpers (Pure C11).
 * Included exclusively by app/note_scratch.h (via app/note_config.c).
 * Active session persistence uses binary cache <cache_dir>/session.ndbin (app/note_bincache.h).
 */

enum {
    NOTE_SESS_F_KIND      = 0,
    NOTE_SESS_F_CUR       = 1,
    NOTE_SESS_F_TOP       = 2,
    NOTE_SESS_F_WYS       = 3,
    NOTE_SESS_F_PATH      = 4,
    NOTE_SESSION_FIELDS_N = 5,
};

static void note_ini_parse_session(NoteSessionList *sess, Str key, Str val) {
    if (!sess || !sess->items) return;
    if (str_eq_nocase(key, STR("active_tab"))) {
        i64 iv = 0;
        if (str_parse_i64(val, &iv) && iv >= 0) sess->active_tab = (i32)iv;
        return;
    }
    if (sess->count >= NOTE_MAX_TABS) return;
    if (key.len <= NOTE_SESSION_TAB_PREFIX_N || !str_starts_with_nocase(key, STR("tab_"))) return;

    Str f[NOTE_SESSION_FIELDS_N];
    if (!note_ini_split_pipes(val, f, NOTE_SESSION_FIELDS_N)) return;

    NoteSessionEntry *e = &sess->items[sess->count];
    mem_zero(e, sizeof(*e));
    e->is_scratch = note_ini_is_scratch_tag(f[NOTE_SESS_F_KIND]);
    e->cursor = note_ini_parse_pos_i64(f[NOTE_SESS_F_CUR]);
    e->top_line = note_ini_parse_pos_i64(f[NOTE_SESS_F_TOP]);
    i64 wv = 0;
    if (str_parse_i64(f[NOTE_SESS_F_WYS], &wv)) e->md_wysiwyg = (wv != 0) ? 1 : 0;
    isize plen = note_cstr_unescape_field(e->path, (isize)sizeof(e->path), f[NOTE_SESS_F_PATH]);
    if (plen <= 0) {
        mem_zero(e, sizeof(*e));
        return;
    }
    sess->count++;
}

extern i32 note_bincache_open_restored_tab(NoteApp *app, const char *path, b32 is_scratch,
                                           b32 md_wysiwyg, b32 word_mode, b32 hex_mode,
                                           b32 lang_manual, b32 restore_modes, u32 view_id,
                                           u32 lang, i64 cursor, i64 top_line);

static i32 note_app_open_session_entry(NoteApp *app, const NoteSessionEntry *e) {
    if (!e) return IDX_NONE;
    return note_bincache_open_restored_tab(app, e->path, e->is_scratch ? 1 : 0,
                                           e->md_wysiwyg ? 1 : 0, 0, 0, 0, 0,
                                           0u, 0u, e->cursor, e->top_line);
}

static void note_app_restore_session_list(NoteApp *app, const NoteSessionList *sess) {
    if (!app || !sess || !sess->items || sess->count <= 0) return;
    i32 restored_active = IDX_NONE;
    for (i32 i = 0; i < sess->count && app->tab_count < NOTE_MAX_TABS; ++i) {
        const NoteSessionEntry *e = &sess->items[i];
        if (!e->path[0] || os_fs_mtime_sec(e->path) <= 0) continue;
        b32 dup = 0;
        for (i32 j = 0; j < app->tab_count; ++j) {
            if (cstr_eq(app->tabs[j].path, e->path)) {
                dup = 1;
                if (i == sess->active_tab) restored_active = j;
                break;
            }
        }
        if (dup) continue;
        i32 idx = note_app_open_session_entry(app, e);
        if (idx >= 0 && i == sess->active_tab) restored_active = idx;
    }
    if (app->tab_count > 0) {
        i32 want = (restored_active >= 0) ? restored_active : sess->active_tab;
        app->active_tab = i32_clamp(0, want, app->tab_count - 1);
        note_app_apply_file_prefs(app, &app->tabs[app->active_tab]);
        note_app_sync_window_title(app);
    }
}
