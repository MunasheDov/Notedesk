#pragma once

/*
 * app/note_fs_watch.h — External Filesystem Edge-Case Monitoring & Graceful Recovery.
 * Detects: sub-second modifications, size/inode swaps, external deletions, external renames/moves
 * (via dev_id + file_id), read-only transitions, and permission-denied missing-tab stabilization.
 * Included by app/note_polish.h. Pure C11, zero libc, Win64 -Wstack-usage=4096 safe.
 */

static void nfs_parent_dir(const char *path, char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!path || !path[0]) return;
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    const char *sep = (s2 > s1) ? s2 : s1;
    if (!sep || sep <= path) return;
    isize n = isize_min((isize)(sep - path), cap - 1);
    mem_copy(out, path, (usize)n);
    out[n] = 0;
}

static const char *nfs_basename(const char *path) {
    if (!path || !path[0]) return "";
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    const char *sep = (s2 > s1) ? s2 : s1;
    return (sep && sep[1]) ? (sep + 1) : path;
}

static void nfs_record_stat(NoteTab *t, NoteTabV3Ext *ext, const OS_FileInfo *fi) {
    if (!t || !ext || !fi) return;
    t->disk_mtime_sec = fi->mtime_sec;
    ext->disk_size = fi->size;
    ext->disk_mtime_nsec = fi->mtime_nsec;
    ext->disk_dev_id = fi->dev_id;
    ext->disk_file_id = fi->file_id;
    ext->disk_readonly = fi->is_readonly;
    ext->disk_stat_init = 1;
}

b32 note_tab_follow_rename(NoteApp *app, NoteTab *tab) {
    if (!app || !tab) return 0;
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext || !ext->disk_renamed || !ext->disk_renamed_path[0]) return 0;
    cstr_copy_cstr(tab->path, (isize)sizeof(tab->path), ext->disk_renamed_path);
    cstr_copy_cstr(tab->doc.orig_path, (isize)sizeof(tab->doc.orig_path), ext->disk_renamed_path);
    ext->disk_renamed = 0;
    ext->disk_renamed_path[0] = 0;
    ext->disk_deleted = 0;

    OS_FileInfo fi = {0};
    if (os_fs_stat_ex(tab->path, &fi)) nfs_record_stat(tab, ext, &fi);
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    app->fast_paint.valid = 0;
    note_app_set_status_fmt(app, "Following renamed file: %s", tab->display_title);
    return 1;
}

static void nfs_check_tab(NoteApp *app, i32 i) {
    NoteTab *t = &app->tabs[i];
    if (t->is_scratch || t->is_diff || t->is_virtual_doc || !t->path[0]) return;

    OS_FileInfo fi = {0};
    b32 exists = os_fs_stat_ex(t->path, &fi);
    OS_FsErr st_err = exists ? OS_FS_OK : os_fs_last_error();

    if (t->missing_file) {
        if (exists && !fi.is_dir) {
            NoteTabV3Ext *ext = note_tab_v3_ensure(t);
            if (!t->doc.dirty) {
                if (ext && ext->heal_perm_denied) return;
                if (!note_tab_heal_missing_file(app, i) &&
                    os_fs_last_error() == OS_FS_ACCESS_DENIED && ext) {
                    ext->heal_perm_denied = 1;
                    note_app_set_status_fmt(app, "Permission denied opening: %s", t->display_title);
                }
            } else {
                t->missing_file = 0;
                if (ext) nfs_record_stat(t, ext, &fi);
                t->disk_changed_warned = 1;
                app->fast_paint.valid = 0;
                note_app_set_status_fmt(app, "Missing file reappeared on disk: %s", t->display_title);
            }
        }
        return;
    }

    if (!exists || fi.is_dir) {
        if (t->disk_mtime_sec > 0 && st_err != OS_FS_ACCESS_DENIED) {
            NoteTabV3Ext *ext = note_tab_v3_ensure(t);
            if (ext && !ext->disk_deleted && !ext->disk_renamed) {
                /* Check if the file was renamed or moved in place / to parent dir via (dev_id, file_id) */
                ArenaTemp sc = scratch_begin(0, 0);
                char *pdir = arena_push(sc.arena, char, PATH_CAP);
                char *found = arena_push(sc.arena, char, PATH_CAP);
                nfs_parent_dir(t->path, pdir, PATH_CAP);
                if (ext->disk_file_id != 0 && pdir[0] &&
                    os_fs_find_by_id(pdir, ext->disk_dev_id, ext->disk_file_id, found, PATH_CAP) &&
                    !cstr_eq(found, t->path)) {
                    ext->disk_renamed = 1;
                    cstr_copy_cstr(ext->disk_renamed_path, (isize)sizeof(ext->disk_renamed_path), found);
                    ext->disk_deleted = 0;
                    t->disk_changed_warned = 0;
                    app->fast_paint.valid = 0;
                    app->immediate_redraw = 1;
                    note_app_set_status_fmt(app, "File renamed or moved to: %s", nfs_basename(found));
                } else {
                    ext->disk_deleted = 1;
                    t->disk_changed_warned = 0;
                    app->fast_paint.valid = 0;
                    app->immediate_redraw = 1;
                    note_app_set_status_fmt(app, "File removed from disk: %s", t->display_title);
                }
                scratch_end(sc);
            }
        }
        return;
    }

    NoteTabV3Ext *ext = note_tab_v3_ensure(t);
    if (!ext) return;
    if (ext->disk_deleted || ext->disk_renamed) {
        ext->disk_deleted = 0;
        ext->disk_renamed = 0;
        ext->disk_renamed_path[0] = 0;
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }

    if (!ext->disk_stat_init) {
        b32 prev_ro = ext->disk_readonly;
        i64 prev_mt = t->disk_mtime_sec;
        nfs_record_stat(t, ext, &fi);
        if (fi.is_readonly && !prev_ro) {
            ext->disk_readonly_dismissed = 0;
            app->fast_paint.valid = 0;
            app->immediate_redraw = 1;
        }
        if (prev_mt > 0 && prev_mt != fi.mtime_sec) {
            if (!t->doc.dirty) {
                if (note_app_reload_tab_idx(app, i, 1)) {
                    app->immediate_redraw = 1;
                    note_app_set_status_fmt(app, "Reloaded %s (changed on disk)", t->display_title);
                }
            } else {
                t->disk_changed_warned = 1;
                app->fast_paint.valid = 0;
                app->immediate_redraw = 1;
            }
        }
        return;
    }

    /* Detect live read-only permission transitions */
    if (fi.is_readonly != ext->disk_readonly) {
        ext->disk_readonly = fi.is_readonly;
        ext->disk_readonly_dismissed = 0;
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
        if (fi.is_readonly) {
            note_app_set_status_fmt(app, "File is now read-only on disk: %s", t->display_title);
        } else {
            note_app_set_status_fmt(app, "File is writable again: %s", t->display_title);
        }
    }

    /* Detect content change via sub-second mtime, size, OR inode/file-id replacement */
    b32 changed = (fi.mtime_sec != t->disk_mtime_sec ||
                   fi.mtime_nsec != ext->disk_mtime_nsec ||
                   fi.size != ext->disk_size ||
                   (ext->disk_file_id != 0 && fi.file_id != 0 && fi.file_id != ext->disk_file_id)) ? 1 : 0;
    if (changed) {
        if (!t->doc.dirty) {
            if (note_app_reload_tab_idx(app, i, 1)) {
                nfs_record_stat(t, ext, &fi);
                app->immediate_redraw = 1;
                note_app_set_status_fmt(app, "Reloaded %s (changed on disk)", t->display_title);
            }
        } else if (!t->disk_changed_warned) {
            t->disk_changed_warned = 1;
            app->fast_paint.valid = 0;
            app->immediate_redraw = 1;
            char kb[NOTE_TITLE_CAP];
            Str sc = note_cmd_shortcut_label(app, CMD_RELOAD_FILE, kb, (isize)sizeof(kb));
            if (sc.len > 0) {
                note_app_set_status_fmt(app, "File changed on disk \xE2\x80\x94 press %.*s to reload",
                                        (i32)sc.len, sc.cdata);
            } else {
                note_app_set_status(app, "File changed on disk \xE2\x80\x94 reload from File menu");
            }
        }
    }
}
