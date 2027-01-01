#pragma once

/*
 * app/note_missing_tab.h — Self-Healing Missing-File Warning Tabs & Session Tab Reset (Pure C11).
 *
 * Included once by app/note_named_sess.h.
 * Handles safe full-workspace tab teardown (without triggering last-tab app quit),
 * descriptive missing-file placeholder tabs, automatic/manual file healing, and Locate.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

static void nds_clear_all_tabs(NoteApp *app) {
    if (!app || !app->tabs) return;
    if (app->split_active) note_split_close(app);
    note_overlays_clear(app);
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        NoteTab *t = &app->tabs[i];
        if (t->is_diff) {
            note_tab_free_diff_view(t);
        } else {
            note_recovery_clear_tab(app, t);
            note_tab_free_v3_ext(t);
            note_tab_hist_free(t);
            note_tab_free_sqlite(t);
            note_tab_free_bin_view(t);
            note_tab_free_vis_preview(t);
            note_tab_free_diff_snaps(t);
            note_tab_free_table_state(t);
            note_tab_free_md_caches(t);
            note_tab_free_syn_cache(t);
            note_bookmarks_free(t);
            note_asset_store_free(&t->assets);
            note_sheet_book_free(&t->sheets);
            doc_free(&t->doc);
        }
        mem_zero(t, sizeof(*t));
    }
    app->tab_count = 0;
    app->active_tab = IDX_NONE;
    app->confirm_close_tab = IDX_NONE;
    app->confirm_quit_after = 0;
    app->confirm_replace_path[0] = 0;
    app->confirm_replace_scratch = 0;
    app->tab_hover_idx = IDX_NONE;
    app->tab_drag_state = TAB_DRAG_IDLE;
    app->dragging_tab_idx = IDX_NONE;
    app->ctx_tab_idx = IDX_NONE;
    app->caret_anchor_valid = 0;
    app->find_query_hash = 0;
    app->fast_paint.valid = 0;
}

static void nds_format_missing_notice(Arena *a, const char *path, const char *reason,
                                      const char *sess_name, Str *out_body) {
    const char *pstr = (path && path[0]) ? path : "(unknown path)";
    const char *rstr = (reason && reason[0]) ? reason : "File not found on disk";
    if (sess_name && sess_name[0]) {
        *out_body = str_fmt(
            a,
            "Missing Session File\n"
            "====================\n\n"
            "Expected file:\n"
            "  %s\n\n"
            "Session: %s\n"
            "Status:  %s\n\n"
            "This file could not be opened when restoring the session. It may have\n"
            "been moved, renamed, deleted, or located on an unmounted drive.\n\n"
            "Self-healing:\n"
            "  - If the file reappears at the expected path, this tab will reload it automatically.\n"
            "  - Click 'Retry' (or press Ctrl+R) to check again right now.\n"
            "  - Click 'Locate...' to open the moved file in place of this tab.\n"
            "  - Re-saving this session keeps this path intact without overwriting its contents.\n",
            pstr, sess_name, rstr);
    } else {
        *out_body = str_fmt(
            a,
            "Missing File\n"
            "============\n\n"
            "Expected file:\n"
            "  %s\n\n"
            "Status: %s\n\n"
            "This file could not be opened when restoring the previous session.\n"
            "It may have been moved, renamed, deleted, or located on an unmounted drive.\n\n"
            "Self-healing:\n"
            "  - If the file reappears at the expected path, this tab will reload it automatically.\n"
            "  - Click 'Retry' (or press Ctrl+R) to check again right now.\n"
            "  - Click 'Locate...' to open the moved file in place of this tab.\n",
            pstr, rstr);
    }
}

i32 note_app_open_missing_tab(NoteApp *app, const char *path, const char *title,
                              const char *reason, const char *sess_name) {
    if (!app || !app->tabs || !path || !path[0] || app->tab_count >= NOTE_MAX_TABS) return IDX_NONE;
    i32 idx = app->tab_count++;
    NoteTab *t = &app->tabs[idx];
    mem_zero(t, sizeof(*t));
    doc_init(&t->doc);
    t->tab_uid = ++app->next_tab_uid;
    t->missing_file = 1;
    t->is_scratch = 0;
    t->preferred_x_px = IDX_NONE;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), path);

    ArenaTemp sc = scratch_begin(0, 0);
    Str notice = STR_EMPTY;
    nds_format_missing_notice(sc.arena, path, reason, sess_name, &notice);
    doc_set_text_mem(&t->doc, notice);
    t->doc.dirty = 0;
    t->doc.saved_gen = t->doc.edit_gen;
    scratch_end(sc);

    Str base = (title && title[0]) ? str_from_cstr(title)
                                   : note_prev_path_part(str_from_cstr(path), 1);
    cstr_copy(t->display_title, (isize)sizeof(t->display_title),
              (base.len > 0) ? base : STR("Missing File"));
    t->lang = SYN_LANG_PLAIN;
    t->view_id = VIEW_RAW;
    t->doc_mode = NOTE_MODE_PLAIN;
    return idx;
}

b32 note_tab_heal_missing_file(NoteApp *app, i32 idx) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count) return 0;
    NoteTab *t = &app->tabs[idx];
    if (!t->missing_file || !t->path[0]) return 0;
    if (os_fs_mtime_sec(t->path) <= 0) {
        note_app_set_status_fmt(app, "Still missing: %s", t->path);
        return 0;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    NoteTab *tmp = arena_new(sc.arena, NoteTab);
    char *err = arena_push(sc.arena, char, ERR_CAP);
    doc_init(&tmp->doc);
    cstr_copy_cstr(tmp->path, (isize)sizeof(tmp->path), t->path);
    i32 prev_ovl = app->overlay_count;
    if (!note_codec_open_into_tab(app, tmp, t->path, err, ERR_CAP)) {
        note_tab_free_sqlite(tmp);
        note_asset_store_free(&tmp->assets);
        note_sheet_book_free(&tmp->sheets);
        doc_free(&tmp->doc);
        note_app_set_status_fmt(app, "Cannot open %s: %s", t->display_title,
                                err[0] ? err : "I/O error");
        scratch_end(sc);
        return 0;
    }

    for (i32 oi = prev_ovl; app->overlays && oi < app->overlay_count; ++oi) {
        if (tab_h_is_nil(app->overlays[oi].tab)) app->overlays[oi].tab = tab_h_from_idx0(idx);
    }

    void *keep_hist = t->nav_hist;
    u64 keep_uid = t->tab_uid;
    note_recovery_clear_tab(app, t);
    note_tab_free_v3_ext(t);
    note_tab_free_sqlite(t);
    note_tab_free_bin_view(t);
    note_tab_free_vis_preview(t);
    note_tab_free_diff_snaps(t);
    note_tab_free_table_state(t);
    note_tab_free_md_caches(t);
    note_tab_free_syn_cache(t);
    note_bookmarks_free(t);
    note_asset_store_free(&t->assets);
    note_sheet_book_free(&t->sheets);
    doc_free(&t->doc);

    *t = *tmp;
    t->tab_uid = keep_uid ? keep_uid : ++app->next_tab_uid;
    t->nav_hist = keep_hist;
    t->missing_file = 0;
    t->is_scratch = 0;
    t->scratch_has_file = 0;
    t->disk_mtime_sec = os_fs_mtime_sec(t->path);
    t->disk_changed_warned = 0;
    t->preferred_x_px = IDX_NONE;

    note_undo_make_cache_path(app->cache_dir, t->path, 0,
                              t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    (void)note_undo_load_disk(&t->doc, t->undo_cache_path);
    note_undo_mark_saved(t->doc.undo);

    b32 foreign = (t->codec_id != CODEC_ID_RAW_TEXT) ? 1 : 0;
    if (!foreign) note_app_apply_file_prefs(app, t);
    note_app_refresh_tab_meta(app, t);
    note_tab_detect_indent(app, t);
    if (!foreign) note_app_apply_file_prefs(app, t);
    note_tab_sync_view_id(t);
    note_tab_apply_smart_defaults(app, t);
    (void)note_viewstate_apply_tab(app, t);
    note_doc_mode_sync(t);
    note_app_record_recent(app, t->path, t->display_title, 0);
    if (idx == app->active_tab) {
        note_dir_browser_sync_root(app);
        note_app_sync_window_title(app);
    }
    app->fast_paint.valid = 0;
    app->find_query_hash = 0;
    note_app_set_status_fmt(app, "Restored missing file: %s", t->display_title);
    scratch_end(sc);
    return 1;
}

void note_app_locate_missing_tab(NoteApp *app, i32 idx) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count) return;
    NoteTab *t = &app->tabs[idx];
    app->active_tab = idx;
    if (t->path[0]) {
        Str dir = note_prev_path_part(str_from_cstr(t->path), 0);
        if (dir.len > 0 && dir.len < PATH_CAP) {
            ArenaTemp sc = scratch_begin(0, 0);
            char *dbuf = arena_push_raw(sc.arena, char, PATH_CAP);
            cstr_copy(dbuf, PATH_CAP, dir);
            if (os_fs_mtime_sec(dbuf) > 0) {
                cstr_copy_cstr(app->last_open_dir, (isize)sizeof(app->last_open_dir), dbuf);
            }
            scratch_end(sc);
        }
    }
    (void)note_app_open_dialog_ex(app, 1);
}
