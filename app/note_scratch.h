#pragma once

/*
 * app/note_scratch.h — Tabs, Scratch File System, Recent Files & Lifecycle Helpers (Pure C11).
 * Included exclusively by app/note_config.c to keep every translation unit concise and modular.
 */

enum {
    NOTE_SCRATCH_ENTROPY_N      = 4,
    NOTE_SCRATCH_MAX_TRIES      = 32,
    NOTE_SCRATCH_PRUNE_MAX_LIST = 512,
    NOTE_SCRATCH_KEEP_MAX       = 64,
    NOTE_SCRATCH_MAX_AGE_S      = 30 * 24 * 3600,
    NOTE_SCRATCH_PREVIEW_LEN    = 36,
    NOTE_SCRATCH_SCAN_BYTES     = 512,
    NOTE_WIN_TITLE_CAP          = 160,
    NOTE_ELLIPSIS_LEN           = 3,
    NOTE_ASCII_DEL              = 0x7Fu,
    NOTE_UTF16_SURR_LO          = 0xD800u,
    NOTE_UTF16_SURR_HI          = 0xDFFFu,
    NOTE_SESSION_TAB_PREFIX_N   = 4,
};

void note_app_set_restore_session(NoteApp *app, b32 enabled) {
    if (!app) return;
    app->restore_session = enabled ? 1 : 0;
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    note_app_set_status(app, app->restore_session ? "Restore open tabs on startup: On" : "Restore open tabs on startup: Off");
}

void note_app_set_agent_ipc(NoteApp *app, b32 enabled) {
    if (!app) return;
    app->agent_ipc_enabled = enabled ? 1 : 0;
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    note_app_set_status(app, app->agent_ipc_enabled ? "Agent interface (IPC): On" : "Agent interface (IPC): Off");
}

void note_app_invalidate_recent_meta(NoteApp *app) {
    if (!app) return;
    app->recent_meta_dirty = 1;
}

void note_app_prune_missing_recent(NoteApp *app) {
    if (!app || app->recent_count <= 0) return;
    i32 dst = 0;
    for (i32 i = 0; i < app->recent_count && i < NOTE_MAX_RECENT; ++i) {
        const char *p = app->recent[i].path;
        if (p[0] && os_fs_mtime_sec(p) > 0) {
            if (dst != i) app->recent[dst] = app->recent[i];
            dst++;
        }
    }
    if (dst != app->recent_count) {
        app->recent_count = dst;
        note_app_invalidate_recent_meta(app);
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
    }
}

void note_app_open_scratch_folder(NoteApp *app) {
    if (!app || !app->scratch_dir[0]) return;
    os_fs_mkdir_p(app->scratch_dir);
    os_open_folder(app->scratch_dir);
    note_app_set_status(app, "Opened scratches folder");
}

static const char *note_path_last_sep(const char *path) {
    if (!path || !path[0]) return 0;
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    return (s1 && (!s2 || s1 > s2)) ? s1 : s2;
}

static const char *note_path_basename(const char *path) {
    if (!path || !path[0]) return "";
    const char *sep = note_path_last_sep(path);
    return sep ? (sep + 1) : path;
}

static void note_remember_parent_dir(NoteApp *app, const char *path) {
    if (!app || !path || !path[0]) return;
    const char *sep = note_path_last_sep(path);
    if (!sep) return;
    isize dlen = (isize)(sep - path);
    if (dlen <= 0) dlen = 1;
    cstr_copy(app->last_open_dir, (isize)sizeof(app->last_open_dir), str_make(path, dlen));
}

static void note_remove_recent_path(NoteApp *app, const char *path) {
    if (!app || !path || !path[0]) return;
    for (i32 i = 0; i < app->recent_count; ++i) {
        if (cstr_eq(app->recent[i].path, path)) {
            i32 tail = app->recent_count - i - 1;
            if (tail > 0) mem_move(&app->recent[i], &app->recent[i + 1], (usize)tail * sizeof(NoteRecentItem));
            app->recent_count--;
            note_app_invalidate_recent_meta(app);
            return;
        }
    }
}

static b32 note_title_cp_valid(u32 cp) {
    if (cp < (u32)ASCII_SPACE || cp == (u32)NOTE_ASCII_DEL) return 0;
    if (cp == (u32)UTF8_REPLACEMENT) return 0;
    if (cp >= (u32)NOTE_UTF16_SURR_LO && cp <= (u32)NOTE_UTF16_SURR_HI) return 0;
    return cp <= (u32)UTF8_MAX_CP;
}

static isize note_sanitize_utf8_bytes(u8 *dst, isize dst_cap, Str src, b32 collapse_ws) {
    if (!dst || dst_cap <= 1) return 0;
    isize out_len = 0;
    b32 prev_sp = 0;
    const u8 *p = src.data;
    const u8 *end = src.data + src.len;
    while (p < end) {
        u32 cp = utf8_next(&p, end);
        if (collapse_ws && (cp == ' ' || cp == '\t')) {
            if (!prev_sp && out_len + 1 < dst_cap) {
                dst[out_len++] = ' ';
                prev_sp = 1;
            }
            continue;
        }
        if (!note_title_cp_valid(cp)) continue;
        u8 enc[UTF8_LEN_4];
        isize elen = utf8_encode(cp, enc);
        if (out_len + elen >= dst_cap) break;
        mem_copy(dst + out_len, enc, (usize)elen);
        out_len += elen;
        prev_sp = 0;
    }
    while (collapse_ws && out_len > 0 && dst[out_len - 1] == ' ') out_len--;
    dst[out_len] = 0;
    return out_len;
}

static void note_sanitize_title_cstr(char *dst, isize dst_cap, const char *src, const char *fallback) {
    if (!dst || dst_cap <= 0) return;
    isize n = note_sanitize_utf8_bytes((u8 *)dst, dst_cap, str_from_cstr(src), 0);
    if (n <= 0) cstr_copy_cstr(dst, dst_cap, fallback ? fallback : "Untitled");
}

static void note_build_scratch_preview(const NoteDoc *doc, char *out, isize out_cap) {
    if (!out || out_cap <= 0) return;
    cstr_copy_cstr(out, out_cap, "Scratch");
    if (!doc || doc->total_bytes <= 0 || doc->is_binary) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, NOTE_SCRATCH_SCAN_BYTES);
    i64 got = doc_read_bytes(doc, 0, buf, NOTE_SCRATCH_SCAN_BYTES);
    if (got <= 0) {
        scratch_end(scratch);
        return;
    }

    isize pos = 0;
    while (pos < (isize)got) {
        isize ls = pos;
        while (pos < (isize)got && buf[pos] != '\n' && buf[pos] != '\r') pos++;
        Str line = str_trim(str_make(buf + ls, pos - ls));
        if (line.len > 0) {
            u8 *clean = arena_push_raw(scratch.arena, u8, NOTE_SCRATCH_SCAN_BYTES);
            isize clen = note_sanitize_utf8_bytes(clean, NOTE_SCRATCH_SCAN_BYTES, line, 1);
            if (clen > 0) {
                isize lim = isize_min((isize)NOTE_SCRATCH_PREVIEW_LEN, out_cap - 1);
                if (clen > lim && lim > NOTE_ELLIPSIS_LEN) {
                    isize n = cstr_copy(out, lim - NOTE_ELLIPSIS_LEN + 1, str_make(clean, clen));
                    while (n > 0 && out[n - 1] == ' ') n--;
                    out[n] = 0;
                    cstr_copy_cstr(out + n, out_cap - n, "...");
                } else {
                    cstr_copy(out, lim + 1, str_make(clean, clen));
                }
                scratch_end(scratch);
                return;
            }
        }
        while (pos < (isize)got && (buf[pos] == '\n' || buf[pos] == '\r')) pos++;
    }
    scratch_end(scratch);
}

static void note_update_tab_undo_path(NoteApp *app, NoteTab *t) {
    if (!app || !t) return;
    if ((!t->is_scratch || t->scratch_has_file) && t->path[0]) {
        note_undo_make_cache_path(app->cache_dir, t->path, 0,
                                  t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    } else {
        note_undo_make_cache_path(app->cache_dir, 0, t->scratch_id,
                                  t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    }
}

NoteTab *note_app_active_tab(NoteApp *app) {
    if (!app || !app->tabs || app->tab_count <= 0) return 0;
    if (app->active_tab < 0 || app->active_tab >= app->tab_count) return 0;
    return &app->tabs[app->active_tab];
}

i32 note_app_find_tab_by_uid(const NoteApp *app, u64 uid) {
    if (!app || !app->tabs || uid == 0) return IDX_NONE;
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (app->tabs[i].tab_uid == uid) return i;
    }
    return IDX_NONE;
}

void note_app_sync_window_title(NoteApp *app) {
    if (!app) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *title = arena_push_raw(scratch.arena, char, NOTE_WIN_TITLE_CAP);
    NoteTab *t = note_app_active_tab(app);
    if (t) {
        const char *name = t->display_title[0] ? t->display_title : (t->is_diff ? "Diff" : "Scratch");
        if (!t->is_diff && !t->is_scratch && t->doc.dirty) cstr_fmt(title, NOTE_WIN_TITLE_CAP, "*%s - NoteDesk", name);
        else cstr_fmt(title, NOTE_WIN_TITLE_CAP, "%s - NoteDesk", name);
    } else {
        cstr_copy_cstr(title, NOTE_WIN_TITLE_CAP, "NoteDesk");
    }
    os_set_window_title(title);
    scratch_end(scratch);
}

void note_tab_detect_indent(const NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->indent_manual) return;
    if (tab->lang == SYN_LANG_PLAIN || tab->doc.is_binary) {
        tab->indent_detected = 0;
        tab->tab_indent_width = 0;
        return;
    }
    b32 use_sp = 1;
    i32 width = 0;
    if (doc_detect_indent(&tab->doc, &use_sp, &width)) {
        tab->indent_detected = 1;
        tab->tab_use_spaces = use_sp;
        tab->tab_indent_width = width;
    } else {
        tab->indent_detected = 0;
        tab->tab_indent_width = 0;
    }
}

i32 note_tab_effective_tab_width(const NoteApp *app, const NoteTab *tab) {
    if (tab && tab->indent_manual &&
        tab->tab_indent_width >= NOTE_TAB_MIN && tab->tab_indent_width <= NOTE_TAB_MAX) {
        return tab->tab_indent_width;
    }
    if (tab && tab->lang != SYN_LANG_PLAIN && tab->indent_detected &&
        tab->tab_use_spaces && tab->tab_indent_width >= NOTE_TAB_MIN &&
        tab->tab_indent_width <= NOTE_TAB_MAX) {
        return tab->tab_indent_width;
    }
    return app ? i32_clamp(NOTE_TAB_MIN, app->tab_width, NOTE_TAB_MAX) : NOTE_TAB_WIDTH_DEF;
}

b32 note_tab_effective_use_spaces(const NoteApp *app, const NoteTab *tab) {
    if (tab && tab->indent_manual) return tab->tab_use_spaces;
    if (tab && tab->lang != SYN_LANG_PLAIN && tab->indent_detected) return tab->tab_use_spaces;
    return app ? app->use_spaces : 1;
}

void note_app_refresh_tab_meta(NoteApp *app, NoteTab *t) {
    if (!app || !t) return;
    if (t->is_diff) {
        if (t == note_app_active_tab(app)) note_app_sync_window_title(app);
        return;
    }
    if (!t->is_scratch && t->path[0]) {
        const char *base = note_path_basename(t->path);
        note_sanitize_title_cstr(t->display_title, (isize)sizeof(t->display_title),
                                 base[0] ? base : t->path, "Untitled");
    } else {
        note_build_scratch_preview(&t->doc, t->display_title, (isize)sizeof(t->display_title));
    }

    t->doc.on_edit = note_overlays_doc_edit_cb;
    t->doc.on_swap = note_overlays_doc_swap_cb;
    t->doc.on_edit_ctx = app;

    SynLang prev_lang = t->lang;
    if (!t->lang_manual) {
        if (t->doc.is_binary) {
            t->lang = SYN_LANG_PLAIN;
        } else {
            Str path_s = t->is_scratch ? STR_EMPTY : str_from_cstr(t->path);
            SynLang by_ext = path_s.len > 0 ? syn_detect_lang_by_path(path_s, STR_EMPTY) : SYN_LANG_PLAIN;
            if (by_ext != SYN_LANG_PLAIN) {
                t->lang = by_ext;
            } else {
                ArenaTemp scratch = scratch_begin(0, 0);
                u8 *sample_buf = arena_push_raw(scratch.arena, u8, NOTE_SAMPLE_BYTES);
                i64 slen = doc_read_bytes(&t->doc, 0, sample_buf, NOTE_SAMPLE_BYTES);
                Str sample = (slen > 0) ? str_make(sample_buf, (isize)slen) : STR_EMPTY;
                t->lang = syn_detect_lang_by_path(path_s, sample);
                scratch_end(scratch);
            }
        }
    }
    if (t->lang != prev_lang || (!t->indent_detected && t->lang != SYN_LANG_PLAIN)) note_tab_detect_indent(app, t);
    if (t == note_app_active_tab(app)) note_app_sync_window_title(app);
}

void note_app_record_recent(NoteApp *app, const char *path, const char *label, b32 is_scratch) {
    if (!app || !path || !path[0]) return;
    note_remove_recent_path(app, path);

    i32 keep = i32_min(app->recent_count, NOTE_MAX_RECENT - 1);
    if (keep > 0) mem_move(&app->recent[1], &app->recent[0], (usize)keep * sizeof(NoteRecentItem));
    app->recent_count = keep + 1;

    NoteRecentItem *item = &app->recent[0];
    mem_zero(item, sizeof(*item));
    cstr_copy_cstr(item->path, (isize)sizeof(item->path), path);
    const char *use_lbl = (label && label[0]) ? label : note_path_basename(path);
    cstr_copy_cstr(item->label, (isize)sizeof(item->label), use_lbl[0] ? use_lbl : "Untitled");
    item->is_scratch = is_scratch ? 1 : 0;
    i64 mt = os_fs_mtime_sec(path);
    item->mtime_sec = (mt > 0) ? mt : os_unix_time_sec();

    note_app_invalidate_recent_meta(app);
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
}

i32 note_app_new_scratch_tab(NoteApp *app, b32 switch_to) {
    if (!app || !app->tabs || app->tab_count >= NOTE_MAX_TABS) return IDX_NONE;
    i32 idx = app->tab_count++;
    NoteTab *t = &app->tabs[idx];
    mem_zero(t, sizeof(*t));
    t->tab_uid = ++app->next_tab_uid;
    doc_init(&t->doc);
    t->doc.on_edit = note_overlays_doc_edit_cb;
    t->doc.on_swap = note_overlays_doc_swap_cb;
    t->doc.on_edit_ctx = app;

    t->is_scratch = 1;
    t->scratch_has_file = 0;
    u64 ts = (u64)os_unix_time_sec();
    f64 now_s = os_now_sec();
    u64 now_bits = 0;
    mem_copy(&now_bits, &now_s, sizeof(now_bits));
    u64 app_ptr = (u64)(uptr)app;
    for (i32 attempt = 0; attempt < NOTE_SCRATCH_MAX_TRIES; ++attempt) {
        u64 seq = ++app->next_scratch_seq;
        u64 entropy[NOTE_SCRATCH_ENTROPY_N] = { ts, now_bits, app_ptr, seq };
        u64 id = hash64_u64(hash64_bytes(entropy, (isize)sizeof(entropy)) ^ seq);
        if (id == 0) id = 1;
        t->scratch_id = id;
        if (!app->scratch_dir[0]) {
            t->path[0] = 0;
            break;
        }
        isize plen = cstr_fmt(t->path, (isize)sizeof(t->path), "%s" NOTE_PATH_SEP "scratch_%llu.txt",
                              app->scratch_dir, (u64)t->scratch_id);
        if (plen <= 0 || plen >= (isize)sizeof(t->path)) {
            t->path[0] = 0;
            break;
        }
        b32 tab_clash = 0;
        for (i32 j = 0; j < idx; ++j) {
            if (cstr_eq(app->tabs[j].path, t->path)) {
                tab_clash = 1;
                break;
            }
        }
        if (!tab_clash && os_fs_mtime_sec(t->path) <= 0) break;
    }
    note_undo_make_cache_path(app->cache_dir, 0, t->scratch_id,
                              t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    cstr_copy_cstr(t->display_title, (isize)sizeof(t->display_title), "Scratch");
    t->lang = SYN_LANG_PLAIN;
    t->preferred_x_px = IDX_NONE;

    if (switch_to) {
        app->active_tab = idx;
        note_app_sync_window_title(app);
    }
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    return idx;
}

static b32 note_tab_is_empty_untouched_scratch(const NoteTab *t) {
    return t && !t->is_diff && t->is_scratch && !t->scratch_has_file &&
           t->doc.total_bytes == 0 && !t->doc.dirty;
}

static void note_save_scratch_tab_quiet(NoteApp *app, NoteTab *t) {
    if (!app || !t || t->is_diff || !t->is_scratch) return;
    if (t->doc.total_bytes <= 0 && !t->scratch_has_file) return;
    if (t->doc.dirty || !t->scratch_has_file) {
        ArenaTemp scratch = scratch_begin(0, 0);
        char *err = arena_push(scratch.arena, char, ERR_CAP);
        os_fs_mkdir_p(app->scratch_dir);
        if (doc_save_file(&t->doc, t->path, err, ERR_CAP)) {
            t->scratch_has_file = 1;
            t->scratch_dirty_since = 0.0;
            note_app_refresh_tab_meta(app, t);
            note_app_record_recent(app, t->path, t->display_title, 1);
        }
        scratch_end(scratch);
    }
    note_update_tab_undo_path(app, t);
    if (t->undo_cache_path[0]) {
        (void)note_undo_save_disk(&t->doc, t->undo_cache_path);
        t->doc.undo_dirty = 0;
    }
}

i32 note_app_open_path_ex(NoteApp *app, const char *path, b32 is_scratch, b32 replace_current) {
    if (!app || !app->tabs || !path || !path[0]) return IDX_NONE;

    for (i32 i = 0; i < app->tab_count; ++i) {
        if (!app->tabs[i].is_diff && cstr_eq(app->tabs[i].path, path)) {
            if (app->active_tab != i) {
                app->active_tab = i;
                note_app_apply_file_prefs(app, &app->tabs[i]);
                note_app_mark_config_dirty(app, 0, app->last_time_sec);
            }
            note_app_sync_window_title(app);
            return i;
        }
    }

    NoteTab *cur = note_app_active_tab(app);
    b32 cur_empty_scratch = note_tab_is_empty_untouched_scratch(cur);
    b32 reuse_active = cur_empty_scratch;
    if (!reuse_active && replace_current && cur && !cur->is_diff) {
        if (cur->is_scratch) {
            if (cur->doc.total_bytes > 0 || cur->scratch_has_file) note_save_scratch_tab_quiet(app, cur);
            reuse_active = 1;
        } else if (!cur->doc.dirty) {
            if (cur->doc.undo_dirty) {
                note_update_tab_undo_path(app, cur);
                if (cur->undo_cache_path[0]) (void)note_undo_save_disk(&cur->doc, cur->undo_cache_path);
                cur->doc.undo_dirty = 0;
            }
            reuse_active = 1;
        } else {
            cstr_copy_cstr(app->confirm_replace_path, (isize)sizeof(app->confirm_replace_path), path);
            app->confirm_replace_scratch = is_scratch ? 1 : 0;
            app->confirm_close_tab = app->active_tab;
            app->confirm_quit_after = 0;
            app->popover = POP_CONFIRM_CLOSE;
            note_app_sync_window_title(app);
            return IDX_NONE;
        }
    }
    if (!reuse_active && app->tab_count >= NOTE_MAX_TABS) {
        note_app_set_status(app, "Maximum tab limit reached");
        return IDX_NONE;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteDoc *loaded = arena_new(scratch.arena, NoteDoc);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    doc_init(loaded);
    if (!doc_open_file(loaded, path, err, ERR_CAP)) {
        doc_free(loaded);
        note_app_set_status_fmt(app, "Open failed: %s", err[0] ? err : path);
        scratch_end(scratch);
        return IDX_NONE;
    }

    i32 idx = reuse_active ? app->active_tab : app->tab_count++;
    NoteTab *t = &app->tabs[idx];
    if (reuse_active) {
        if (cur_empty_scratch && t->undo_cache_path[0]) (void)os_fs_remove(t->undo_cache_path);
        note_tab_free_diff_snaps(t);
        note_tab_free_table_state(t);
        doc_free(&t->doc);
    }
    mem_zero(t, sizeof(*t));
    t->tab_uid = ++app->next_tab_uid;
    t->doc = *loaded;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), path);
    t->is_scratch = is_scratch ? 1 : 0;
    t->scratch_has_file = is_scratch ? 1 : 0;
    t->disk_mtime_sec = is_scratch ? 0 : os_fs_mtime_sec(path);
    t->preferred_x_px = IDX_NONE;

    note_undo_make_cache_path(app->cache_dir, path, 0,
                              t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    (void)note_undo_load_disk(&t->doc, t->undo_cache_path);
    note_undo_mark_saved(t->doc.undo);

    if (!is_scratch) note_remember_parent_dir(app, path);
    app->active_tab = idx;
    note_app_apply_file_prefs(app, t);
    note_app_refresh_tab_meta(app, t);
    note_tab_detect_indent(app, t);
    if (!is_scratch && syn_lang_is_table(t->lang) && !t->doc.is_binary) t->md_wysiwyg = 1;
    note_app_apply_file_prefs(app, t);
    note_app_record_recent(app, t->path, t->display_title, is_scratch);
    note_app_sync_window_title(app);
    scratch_end(scratch);
    return idx;
}

i32 note_app_open_path(NoteApp *app, const char *path, b32 is_scratch) {
    return note_app_open_path_ex(app, path, is_scratch, 0);
}

b32 note_app_open_dialog_ex(NoteApp *app, b32 replace_current) {
    if (!app) return 0;
    app->pending_open_replace = replace_current ? 1 : 0;
    if (note_jobs_open_dialog_async(app->last_open_dir)) return 1;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    b32 ok = os_dialog_open_file("Open File", app->last_open_dir, path, PATH_CAP);
    b32 opened = 0;
    if (ok && path[0]) {
        note_remember_parent_dir(app, path);
        opened = (note_app_open_path_ex(app, path, 0, replace_current) >= 0);
    }
    app->pending_open_replace = 0;
    scratch_end(scratch);
    return opened;
}

b32 note_app_open_dialog(NoteApp *app) {
    return note_app_open_dialog_ex(app, 1);
}

static void note_finish_tab_save(NoteApp *app, NoteTab *t, b32 is_scratch) {
    t->disk_mtime_sec = is_scratch ? 0 : os_fs_mtime_sec(t->path);
    t->disk_changed_warned = 0;
    note_update_tab_undo_path(app, t);
    if (t->undo_cache_path[0]) {
        (void)note_undo_save_disk(&t->doc, t->undo_cache_path);
        t->doc.undo_dirty = 0;
    }
    note_app_refresh_tab_meta(app, t);
    note_app_record_recent(app, t->path, t->display_title, is_scratch);
    note_app_invalidate_recent_meta(app);
    note_app_sync_window_title(app);
}

b32 note_app_finish_save_as(NoteApp *app, i32 idx, const char *out_path) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count || !out_path || !out_path[0]) return 0;
    NoteTab *t = &app->tabs[idx];
    if (t->is_diff) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    if (!doc_save_file(&t->doc, out_path, err, ERR_CAP)) {
        note_app_set_status_fmt(app, "Save failed: %s", err[0] ? err : "I/O error");
        scratch_end(scratch);
        return 0;
    }

    b32 was_scratch = t->is_scratch;
    b32 had_scratch_file = t->scratch_has_file;
    char *old_path = arena_push(scratch.arena, char, PATH_CAP);
    char *old_undo = arena_push(scratch.arena, char, PATH_CAP);
    cstr_copy_cstr(old_path, PATH_CAP, t->path);
    cstr_copy_cstr(old_undo, PATH_CAP, t->undo_cache_path);

    b32 keep_lang = (was_scratch && t->lang_manual &&
                     syn_detect_lang_by_path(str_from_cstr(out_path), STR_EMPTY) == SYN_LANG_PLAIN)
                        ? 1 : 0;

    t->is_scratch = 0;
    t->scratch_has_file = 0;
    t->scratch_dirty_since = 0.0;
    if (!keep_lang) t->lang_manual = 0;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), out_path);
    note_remember_parent_dir(app, out_path);
    if (was_scratch && old_path[0] && !cstr_eq(old_path, out_path)) {
        note_file_pref_transfer(app, old_path, out_path, keep_lang);
        if (keep_lang) note_app_save_file_pref(app, t, FPREF_LANG);
    }

    if (was_scratch && had_scratch_file && old_path[0] && !cstr_eq(old_path, out_path)) {
        (void)os_fs_remove(old_path);
        note_remove_recent_path(app, old_path);
    }
    if (was_scratch && old_undo[0]) (void)os_fs_remove(old_undo);

    note_finish_tab_save(app, t, 0);
    note_app_set_status_fmt(app, "Saved %s", t->display_title);
    scratch_end(scratch);
    return 1;
}

b32 note_app_save_tab(NoteApp *app, i32 idx, b32 force_save_as) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count) return 0;
    NoteTab *t = &app->tabs[idx];
    if (t->is_diff) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    if (t->is_scratch && !force_save_as) {
        os_fs_mkdir_p(app->scratch_dir);
        if (!doc_save_file(&t->doc, t->path, err, ERR_CAP)) {
            note_app_set_status_fmt(app, "Scratch save failed: %s", err[0] ? err : "I/O error");
            scratch_end(scratch);
            return 0;
        }
        t->scratch_has_file = 1;
        t->scratch_dirty_since = 0.0;
        note_finish_tab_save(app, t, 1);
        char kb[NOTE_TITLE_CAP];
        Str sc = note_cmd_shortcut_label(app, CMD_SAVE_AS, kb, (isize)sizeof(kb));
        if (sc.len > 0) note_app_set_status_fmt(app, "Scratch saved (%.*s to Save As)", (i32)sc.len, sc.cdata);
        else note_app_set_status(app, "Scratch saved");
        scratch_end(scratch);
        return 1;
    }
    if (force_save_as || !t->path[0]) {
        const char *def_name = (!t->is_scratch && t->path[0]) ? note_path_basename(t->path) : "untitled.txt";
        if (note_jobs_save_dialog_async(idx, app->last_open_dir, def_name)) {
            scratch_end(scratch);
            return 1;
        }
        char *out_path = arena_push(scratch.arena, char, PATH_CAP);
        if (!os_dialog_save_file("Save File As", app->last_open_dir, def_name, out_path, PATH_CAP) || !out_path[0]) {
            scratch_end(scratch);
            return 0;
        }
        b32 ok = note_app_finish_save_as(app, idx, out_path);
        scratch_end(scratch);
        return ok;
    }
    if (!doc_save_file(&t->doc, t->path, err, ERR_CAP)) {
        note_app_set_status_fmt(app, "Save failed: %s", err[0] ? err : "I/O error");
        scratch_end(scratch);
        return 0;
    }
    note_finish_tab_save(app, t, 0);
    note_app_set_status_fmt(app, "Saved %s", t->display_title);
    scratch_end(scratch);
    return 1;
}

void note_app_flush_scratches_and_undo(NoteApp *app, f64 now_sec, b32 force_all) {
    if (!app || !app->tabs) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *err = arena_push(scratch.arena, char, ERR_CAP);

    for (i32 i = 0; i < app->tab_count; ++i) {
        NoteTab *t = &app->tabs[i];
        if (t->is_diff) continue;
        if (t->is_scratch && t->doc.dirty && (t->doc.total_bytes > 0 || t->scratch_has_file)) {
            if (t->scratch_dirty_since <= 0.0) t->scratch_dirty_since = now_sec;
            if (force_all || (now_sec - t->scratch_dirty_since >= app->tw.scratch_save_sec)) {
                os_fs_mkdir_p(app->scratch_dir);
                err[0] = 0;
                if (doc_save_file(&t->doc, t->path, err, ERR_CAP)) {
                    t->scratch_has_file = 1;
                    t->scratch_dirty_since = 0.0;
                    note_app_refresh_tab_meta(app, t);
                    note_app_record_recent(app, t->path, t->display_title, 1);
                }
            }
        }
        if (t->doc.undo_dirty) {
            if (t->doc.undo_dirty_since <= 0.0) t->doc.undo_dirty_since = now_sec;
            if (force_all || (now_sec - t->doc.undo_dirty_since >= app->tw.undo_flush_sec)) {
                note_update_tab_undo_path(app, t);
                if (t->undo_cache_path[0]) (void)note_undo_save_disk(&t->doc, t->undo_cache_path);
                t->doc.undo_dirty = 0;
            }
        }
    }
    scratch_end(scratch);
}

static b32 note_scratch_is_referenced(const NoteApp *app, const char *full_path) {
    if (!app || !full_path || !full_path[0]) return 0;
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (!app->tabs[i].is_diff && cstr_eq(app->tabs[i].path, full_path)) return 1;
    }
    for (i32 i = 0; i < app->recent_count; ++i) {
        if (cstr_eq(app->recent[i].path, full_path)) return 1;
    }
    return 0;
}

void note_app_prune_orphan_scratches(NoteApp *app) {
    if (!app || !app->scratch_dir[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    OS_DirEntry *entries = arena_push(scratch.arena, OS_DirEntry, NOTE_SCRATCH_PRUNE_MAX_LIST);
    isize n = os_fs_list_dir(app->scratch_dir, entries, NOTE_SCRATCH_PRUNE_MAX_LIST);
    if (n <= 0) {
        scratch_end(scratch);
        return;
    }

    char *full_path = arena_push(scratch.arena, char, PATH_CAP);
    i32 *orphan_idx = arena_push(scratch.arena, i32, n);
    isize orphan_count = 0;
    isize kept_count = 0;
    i64 now_unix = os_unix_time_sec();

    for (isize i = 0; i < n; ++i) {
        Str name = str_from_cstr(entries[i].name);
        if (entries[i].is_dir || !str_starts_with(name, STR("scratch_")) ||
            !str_ends_with(name, STR(".txt"))) {
            continue;
        }
        isize plen = cstr_fmt(full_path, PATH_CAP, "%s" NOTE_PATH_SEP "%s", app->scratch_dir, entries[i].name);
        if (plen <= 0 || plen >= PATH_CAP) continue;
        if (note_scratch_is_referenced(app, full_path)) {
            kept_count++;
            continue;
        }
        if (now_unix > 0 && entries[i].mtime_sec > 0 &&
            (now_unix - entries[i].mtime_sec) > (i64)NOTE_SCRATCH_MAX_AGE_S) {
            (void)os_fs_remove(full_path);
            continue;
        }
        orphan_idx[orphan_count++] = (i32)i;
        kept_count++;
    }

    if (kept_count > (isize)NOTE_SCRATCH_KEEP_MAX && orphan_count > 0) {
        for (isize i = 1; i < orphan_count; ++i) {
            i32 cur = orphan_idx[i];
            i64 cur_mt = entries[cur].mtime_sec;
            isize j = i - 1;
            while (j >= 0 && entries[orphan_idx[j]].mtime_sec > cur_mt) {
                orphan_idx[j + 1] = orphan_idx[j];
                j--;
            }
            orphan_idx[j + 1] = cur;
        }
        for (isize i = 0; i < orphan_count && kept_count > (isize)NOTE_SCRATCH_KEEP_MAX; ++i) {
            const OS_DirEntry *e = &entries[orphan_idx[i]];
            isize plen = cstr_fmt(full_path, PATH_CAP, "%s" NOTE_PATH_SEP "%s", app->scratch_dir, e->name);
            if (plen > 0 && plen < PATH_CAP) (void)os_fs_remove(full_path);
            kept_count--;
        }
    }
    scratch_end(scratch);
}

void note_app_close_tab(NoteApp *app, i32 idx, b32 force_discard) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count) return;
    NoteTab *t = &app->tabs[idx];

    if (t->is_diff) {
        note_tab_free_diff_view(t);
    } else {
        if (t->is_scratch) {
            if (t->doc.total_bytes > 0 || t->scratch_has_file) note_save_scratch_tab_quiet(app, t);
            else if (t->undo_cache_path[0]) (void)os_fs_remove(t->undo_cache_path);
        } else if (t->doc.dirty && !force_discard) {
            app->active_tab = idx;
            app->confirm_close_tab = idx;
            app->confirm_replace_path[0] = 0;
            app->confirm_replace_scratch = 0;
            app->popover = POP_CONFIRM_CLOSE;
            note_app_sync_window_title(app);
            return;
        } else if (!force_discard && t->doc.undo_dirty) {
            note_update_tab_undo_path(app, t);
            if (t->undo_cache_path[0]) (void)note_undo_save_disk(&t->doc, t->undo_cache_path);
        }
        note_app_record_closed_tab(app, t);
        note_tab_free_diff_snaps(t);
        note_tab_free_table_state(t);
        doc_free(&t->doc);
    }
    i32 tail = app->tab_count - idx - 1;
    if (tail > 0) mem_move(&app->tabs[idx], &app->tabs[idx + 1], (usize)tail * sizeof(NoteTab));
    app->tab_count--;

    if (app->confirm_close_tab == idx) app->confirm_close_tab = IDX_NONE;
    else if (app->confirm_close_tab > idx) app->confirm_close_tab--;

    if (app->tab_count <= 0) {
        if (!app->confirm_quit_after) note_app_new_scratch_tab(app, 1);
        else app->active_tab = 0;
    } else if (idx < app->active_tab) {
        app->active_tab--;
    } else if (app->active_tab >= app->tab_count) {
        app->active_tab = app->tab_count - 1;
    }
    app->fast_paint.valid = 0;
    if (app->confirm_quit_after) {
        note_app_request_quit(app);
        return;
    }
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    note_app_sync_window_title(app);
}

void note_app_reorder_tab(NoteApp *app, i32 from_idx, i32 to_idx) {
    if (!app || !app->tabs || app->tab_count < 2) return;
    from_idx = i32_clamp(0, from_idx, app->tab_count - 1);
    to_idx = i32_clamp(0, to_idx, app->tab_count - 1);
    if (from_idx == to_idx) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTab *moved = arena_new(scratch.arena, NoteTab);
    *moved = app->tabs[from_idx];
    if (from_idx < to_idx) {
        mem_move(&app->tabs[from_idx], &app->tabs[from_idx + 1],
                 (usize)(to_idx - from_idx) * sizeof(NoteTab));
    } else {
        mem_move(&app->tabs[to_idx + 1], &app->tabs[to_idx],
                 (usize)(from_idx - to_idx) * sizeof(NoteTab));
    }
    app->tabs[to_idx] = *moved;

    if (app->active_tab == from_idx) {
        app->active_tab = to_idx;
    } else if (from_idx < app->active_tab && app->active_tab <= to_idx) {
        app->active_tab--;
    } else if (to_idx <= app->active_tab && app->active_tab < from_idx) {
        app->active_tab++;
    }
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    scratch_end(scratch);
}

/* ---- Session Tab Persistence Helpers ---- */

static b32 note_tab_persistable(const NoteTab *t) {
    if (!t || t->is_diff || !t->path[0]) return 0;
    return (!t->is_scratch) || t->scratch_has_file;
}

static void note_ini_parse_session(NoteSessionList *sess, Str key, Str val) {
    if (!sess || !sess->items) return;
    if (str_eq_nocase(key, STR("active_tab"))) {
        i64 iv = 0;
        if (str_parse_i64(val, &iv) && iv >= 0) sess->active_tab = (i32)iv;
        return;
    }
    if (sess->count >= NOTE_MAX_TABS) return;
    if (key.len <= NOTE_SESSION_TAB_PREFIX_N || !str_starts_with_nocase(key, STR("tab_"))) return;

    Cut c1 = str_cut(val, '|');
    if (!c1.ok) return;
    Cut c2 = str_cut(c1.tail, '|');
    if (!c2.ok) return;
    Cut c3 = str_cut(c2.tail, '|');
    if (!c3.ok) return;
    Cut c4 = str_cut(c3.tail, '|');
    if (!c4.ok) return;

    Str skind = str_trim(c1.head);
    Str scur  = str_trim(c2.head);
    Str stop  = str_trim(c3.head);
    Str swys  = str_trim(c4.head);
    Str spath = str_trim(c4.tail);
    if (spath.len <= 0) return;

    NoteSessionEntry *e = &sess->items[sess->count];
    mem_zero(e, sizeof(*e));
    e->is_scratch = (skind.len > 0 && (skind.data[0] == 'S' || skind.data[0] == 's')) ? 1 : 0;
    i64 cv = 0;
    if (str_parse_i64(scur, &cv) && cv > 0) e->cursor = cv;
    i64 tv = 0;
    if (str_parse_i64(stop, &tv) && tv > 0) e->top_line = tv;
    i64 wv = 0;
    if (str_parse_i64(swys, &wv)) e->md_wysiwyg = (wv != 0) ? 1 : 0;
    isize plen = note_cstr_unescape_field(e->path, (isize)sizeof(e->path), spath);
    if (plen <= 0) {
        mem_zero(e, sizeof(*e));
        return;
    }
    sess->count++;
}

static void note_sb_write_session(const NoteApp *app, StrBuf *sb) {
    if (!app || !app->tabs || app->tab_count <= 0 || !sb) return;
    i32 saved_count = 0;
    i32 saved_active = 0;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        if (!note_tab_persistable(&app->tabs[i])) continue;
        if (i == app->active_tab) saved_active = saved_count;
        saved_count++;
    }
    if (saved_count <= 0) return;

    sb_cstr(sb, "\n[session]\n");
    sb_fmt(sb, "active_tab = %d\n", saved_active);
    i32 out_idx = 0;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!note_tab_persistable(t)) continue;
        sb_fmt(sb, "tab_%d = %c|%lld|%lld|%d|", out_idx++,
               t->is_scratch ? 'S' : 'F',
               (i64)t->doc.cursor, (i64)t->top_line,
               (syn_lang_has_wysiwyg(t->lang) && t->md_wysiwyg) ? 1 : 0);
        note_sb_escape_field(sb, t->path);
        sb_char(sb, '\n');
    }
}

static i32 note_app_open_session_entry(NoteApp *app, const NoteSessionEntry *e) {
    if (!app || !app->tabs || !e || !e->path[0] || app->tab_count >= NOTE_MAX_TABS) return IDX_NONE;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteDoc *loaded = arena_new(scratch.arena, NoteDoc);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    doc_init(loaded);
    if (!doc_open_file(loaded, e->path, err, ERR_CAP)) {
        doc_free(loaded);
        scratch_end(scratch);
        return IDX_NONE;
    }

    i32 idx = app->tab_count++;
    NoteTab *t = &app->tabs[idx];
    mem_zero(t, sizeof(*t));
    t->tab_uid = ++app->next_tab_uid;
    t->doc = *loaded;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), e->path);
    t->is_scratch = e->is_scratch ? 1 : 0;
    t->scratch_has_file = e->is_scratch ? 1 : 0;
    t->disk_mtime_sec = e->is_scratch ? 0 : os_fs_mtime_sec(e->path);
    t->preferred_x_px = IDX_NONE;

    note_undo_make_cache_path(app->cache_dir, e->path, 0,
                              t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    (void)note_undo_load_disk(&t->doc, t->undo_cache_path);
    note_undo_mark_saved(t->doc.undo);

    note_app_apply_file_prefs(app, t);
    note_app_refresh_tab_meta(app, t);
    note_tab_detect_indent(app, t);

    i64 cur_pos = i64_clamp(0, e->cursor, t->doc.total_bytes);
    t->doc.cursor = cur_pos;
    t->doc.sel_anchor = cur_pos;
    t->doc.has_sel = 0;

    i64 max_line = doc_total_lines(&t->doc) - 1;
    if (max_line < 0) max_line = 0;
    t->top_line = i64_clamp(0, e->top_line, max_line);
    t->md_wysiwyg = (syn_lang_has_wysiwyg(t->lang) && e->md_wysiwyg) ? 1 : 0;
    note_app_apply_file_prefs(app, t);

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

void note_app_request_quit(NoteApp *app) {
    if (!app) {
        os_window_request_quit();
        return;
    }
    note_app_flush_scratches_and_undo(app, os_now_sec(), 1);
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (!app->tabs[i].is_diff && !app->tabs[i].is_scratch && app->tabs[i].doc.dirty) {
            app->active_tab = i;
            app->confirm_close_tab = i;
            app->confirm_quit_after = 1;
            app->confirm_replace_path[0] = 0;
            app->confirm_replace_scratch = 0;
            app->popover = POP_CONFIRM_CLOSE;
            note_app_sync_window_title(app);
            return;
        }
    }
    app->confirm_quit_after = 0;
    app->confirm_close_tab = IDX_NONE;
    app->popover = POP_NONE;
    app->quit_requested = 1;
    os_window_request_quit();
}
