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

static i32 note_app_open_session_entry(NoteApp *app, const NoteSessionEntry *e) {
    if (!app || !app->tabs || !e || !e->path[0] || app->tab_count >= NOTE_MAX_TABS) return IDX_NONE;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTab *tmp = arena_new(scratch.arena, NoteTab);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    doc_init(&tmp->doc);
    cstr_copy_cstr(tmp->path, (isize)sizeof(tmp->path), e->path);
    tmp->is_scratch = e->is_scratch ? 1 : 0;
    i32 prev_ovl = app->overlay_count;
    if (!note_codec_open_into_tab(app, tmp, e->path, err, ERR_CAP)) {
        note_asset_store_free(&tmp->assets);
        note_sheet_book_free(&tmp->sheets);
        doc_free(&tmp->doc);
        scratch_end(scratch);
        return IDX_NONE;
    }

    i32 idx = app->tab_count++;
    for (i32 oi = prev_ovl; app->overlays && oi < app->overlay_count; ++oi) {
        if (app->overlays[oi].tab_idx < 0) app->overlays[oi].tab_idx = idx;
    }
    NoteTab *t = &app->tabs[idx];
    *t = *tmp;
    t->tab_uid = ++app->next_tab_uid;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), e->path);
    t->is_scratch = e->is_scratch ? 1 : 0;
    t->scratch_has_file = e->is_scratch ? 1 : 0;
    t->disk_mtime_sec = e->is_scratch ? 0 : os_fs_mtime_sec(e->path);
    t->preferred_x_px = IDX_NONE;

    note_undo_make_cache_path(app->cache_dir, e->path, 0,
                              t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    (void)note_undo_load_disk(&t->doc, t->undo_cache_path);
    note_undo_mark_saved(t->doc.undo);

    b32 foreign = (t->codec_id != CODEC_ID_RAW_TEXT) ? 1 : 0;
    if (!foreign) note_app_apply_file_prefs(app, t);
    note_app_refresh_tab_meta(app, t);
    note_tab_detect_indent(app, t);

    i64 cur_pos = i64_clamp(0, e->cursor, t->doc.total_bytes);
    t->doc.cursor = cur_pos;
    t->doc.sel_anchor = cur_pos;
    t->doc.has_sel = 0;

    i64 max_line = doc_total_lines(&t->doc) - 1;
    if (max_line < 0) max_line = 0;
    t->top_line = i64_clamp(0, e->top_line, max_line);
    if (!foreign) {
        t->md_wysiwyg = (syn_lang_has_wysiwyg(t->lang) && e->md_wysiwyg) ? 1 : 0;
        note_app_apply_file_prefs(app, t);
    }
    note_tab_sync_view_id(t);

    scratch_end(scratch);
    return idx;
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
