#pragma once

/* app/note_scratch.h — Tabs, Scratch File System, Recent Files & Lifecycle Helpers. */
void note_overlays_clear_tab(NoteApp *app, i32 tab_idx);
void note_overlays_on_tab_closed(NoteApp *app, i32 closed_idx);
void note_overlays_on_tab_reordered(NoteApp *app, i32 from_idx, i32 to_idx);

enum {
    NOTE_SCRATCH_ENTROPY_N      = 4,
    NOTE_SCRATCH_MAX_TRIES      = 32,
    NOTE_SCRATCH_PRUNE_MAX_LIST = 512,
    NOTE_SCRATCH_KEEP_MAX       = 64,
    NOTE_SCRATCH_MAX_AGE_S      = 30 * 24 * 3600,
    NOTE_SCRATCH_ASYNC_MAX_BYTES = 4 * 1024 * 1024,
    NOTE_SCRATCH_PREVIEW_LEN    = 36,
    NOTE_SCRATCH_SCAN_BYTES     = 512,
    NOTE_WIN_TITLE_CAP          = 160,
    NOTE_ELLIPSIS_LEN           = 3,
    NOTE_ASCII_DEL              = 0x7Fu,
    NOTE_UTF16_SURR_LO          = 0xD800u,
    NOTE_UTF16_SURR_HI          = 0xDFFFu,
    NOTE_SESSION_TAB_PREFIX_N   = 4,
    NOTE_RTF_IMPORT_MAX_BYTES   = 16 * 1024 * 1024,
};

void note_app_ensure_font_families(NoteApp *app) {
    if (!app) return;
    if (!app->font_families) {
        app->font_families = arena_push(&app->perm, OS_FontFamily, NOTE_MAX_FONT_FAMILIES);
        if (!app->font_families) return;
    }
    if (app->font_family_count == 0) {
        static const char *const kBundledFonts[] = { "JetBrains Mono", "Arimo", "Roboto" };
        isize n = isize_min((isize)countof(kBundledFonts), (isize)NOTE_MAX_FONT_FAMILIES);
        for (isize i = 0; i < n; ++i) cstr_copy_cstr(app->font_families[i].name, OS_FONT_NAME_CAP, kBundledFonts[i]);
        app->font_family_count = n;
    }
    if (!app->font_families_loaded && !app->font_families_loading) {
        app->font_families_loading = 1;
        note_jobs_list_fonts_async();
    }
}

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
    if (app) app->recent_meta_dirty = 1;
}
void note_app_prune_missing_recent(NoteApp *app) {
    if (!app || app->recent_count <= 0) return;
    i32 dst = 0;
    for (i32 i = 0; i < app->recent_count && i < NOTE_MAX_RECENT; ++i) {
        if (app->recent[i].path[0] && os_fs_mtime_sec(app->recent[i].path) > 0) {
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
    const char *s1 = cstr_find_last_char(path, '/'), *s2 = cstr_find_last_char(path, '\\');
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
    cstr_copy(app->last_open_dir, (isize)sizeof(app->last_open_dir), str_make(path, dlen > 0 ? dlen : 1));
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
    if (cp < (u32)ASCII_SPACE || cp == (u32)NOTE_ASCII_DEL || cp == (u32)UTF8_REPLACEMENT) return 0;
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
        note_undo_make_cache_path(app->cache_dir, t->path, 0, t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    } else {
        note_undo_make_cache_path(app->cache_dir, 0, t->scratch_id, t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    }
}
NoteTab *note_app_active_tab(NoteApp *app) {
    if (!app || !app->tabs || app->active_tab < 0 || app->active_tab >= app->tab_count) return 0;
    return &app->tabs[app->active_tab];
}
i32 note_app_find_tab_by_uid(const NoteApp *app, u64 uid) {
    if (!app || !app->tabs || uid == 0) return IDX_NONE;
    for (i32 i = 0; i < app->tab_count; ++i) if (app->tabs[i].tab_uid == uid) return i;
    return IDX_NONE;
}
void note_app_sync_window_title(NoteApp *app) {
    if (!app) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *title = arena_push_raw(scratch.arena, char, NOTE_WIN_TITLE_CAP);
    NoteTab *t = note_app_active_tab(app);
    if (t) {
        const char *name = t->display_title[0] ? t->display_title : (t->is_diff ? "Diff" : "Scratch");
        cstr_fmt(title, NOTE_WIN_TITLE_CAP, (!t->is_diff && !t->is_scratch && t->doc.dirty) ? "*%s - NoteDesk" : "%s - NoteDesk", name);
    } else {
        cstr_copy_cstr(title, NOTE_WIN_TITLE_CAP, "NoteDesk");
    }
    os_set_window_title(title);
    scratch_end(scratch);
}
void note_tab_detect_indent(const NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->indent_manual) return;
    b32 use_sp = 1;
    i32 width = 0;
    if (tab->lang != SYN_LANG_PLAIN && !tab->doc.is_binary && doc_detect_indent(&tab->doc, &use_sp, &width)) {
        tab->indent_detected = 1;
        tab->tab_use_spaces = use_sp;
        tab->tab_indent_width = width;
    } else {
        tab->indent_detected = 0;
        tab->tab_indent_width = 0;
    }
}
i32 note_tab_effective_tab_width(const NoteApp *app, const NoteTab *tab) {
    if (tab && tab->indent_manual && tab->tab_indent_width >= NOTE_TAB_MIN && tab->tab_indent_width <= NOTE_TAB_MAX) return tab->tab_indent_width;
    if (tab && tab->lang != SYN_LANG_PLAIN && tab->indent_detected && tab->tab_use_spaces &&
        tab->tab_indent_width >= NOTE_TAB_MIN && tab->tab_indent_width <= NOTE_TAB_MAX) return tab->tab_indent_width;
    return app ? i32_clamp(NOTE_TAB_MIN, app->tab_width, NOTE_TAB_MAX) : NOTE_TAB_WIDTH_DEF;
}
b32 note_tab_effective_use_spaces(const NoteApp *app, const NoteTab *tab) {
    if (tab && tab->indent_manual) return tab->tab_use_spaces;
    if (tab && tab->lang != SYN_LANG_PLAIN && tab->indent_detected) return tab->tab_use_spaces;
    return app ? app->use_spaces : 1;
}

static void note_tab_on_edit_cb(void *ctx, const NoteDoc *doc, i64 off, i64 del_len, i64 ins_len) {
    NoteApp *app = (NoteApp *)ctx;
    note_overlays_doc_edit_cb(ctx, doc, off, del_len, ins_len);
    if (!app || !app->tabs || !doc) return;
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (&app->tabs[i].doc == doc) {
            note_bookmarks_on_edit(&app->tabs[i], off, del_len, ins_len);
            break;
        }
    }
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

    t->doc.on_edit = note_tab_on_edit_cb;
    t->doc.on_swap = note_overlays_doc_swap_cb;
    t->doc.on_edit_ctx = app;

    SynLang prev_lang = t->lang;
    if (!t->lang_manual && !t->word_mode) {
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
    b32 was_pinned = note_recent_is_pinned_path(app, path);
    note_remove_recent_path(app, path);
    ArenaTemp sc = scratch_begin(0, 0);
    NoteRecentItem *item = arena_new(sc.arena, NoteRecentItem);
    cstr_copy_cstr(item->path, (isize)sizeof(item->path), path);
    const char *use_lbl = (label && label[0]) ? label : note_path_basename(path);
    cstr_copy_cstr(item->label, (isize)sizeof(item->label), use_lbl[0] ? use_lbl : "Untitled");
    item->is_scratch = is_scratch ? 1 : 0;
    item->pinned = was_pinned;
    i64 mt = os_fs_mtime_sec(path);
    item->mtime_sec = (mt > 0) ? mt : os_unix_time_sec();
    note_recent_insert_ordered(app, item);
    scratch_end(sc);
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
    t->doc.on_edit = note_tab_on_edit_cb;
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

static b32 note_write_scratch_async(NoteTab *t) {
    if (!t || !t->path[0] || t->doc.total_bytes < 0 ||
        t->doc.total_bytes > (i64)NOTE_SCRATCH_ASYNC_MAX_BYTES) {
        return 0;
    }
#ifdef _WIN32
    if (t->doc.orig_map.mapped && t->doc.orig_path[0] &&
        str_eq_nocase(str_from_cstr(t->doc.orig_path), str_from_cstr(t->path))) {
        return 0;
    }
#endif
    if (t->doc.has_bom || (!t->doc.is_binary && t->doc.eol != NOTE_EOL_LF)) return 0;
    isize len = (isize)t->doc.total_bytes;
    u8 *buf = 0;
    if (len > 0) {
        buf = (u8 *)os_mem_alloc((usize)len);
        if (!buf) return 0;
        if (doc_read_bytes(&t->doc, 0, buf, (i64)len) != (i64)len) {
            os_mem_free(buf);
            return 0;
        }
    }
    b32 queued = note_jobs_write_file_async(t->path, buf, len, 1);
    os_mem_free(buf);
    if (!queued) return 0;
    doc_mark_clean(&t->doc);
    return 1;
}

static void note_flush_one_scratch(NoteApp *app, NoteTab *t, char *err) {
    b32 saved = note_write_scratch_async(t);
    if (!saved) {
        os_fs_mkdir_p(app->scratch_dir);
        err[0] = 0;
        saved = doc_save_file(&t->doc, t->path, err, ERR_CAP);
    }
    if (saved) {
        t->scratch_has_file = 1;
        t->scratch_dirty_since = 0.0;
        note_app_refresh_tab_meta(app, t);
        note_app_record_recent(app, t->path, t->display_title, 1);
    }
}

static void note_flush_one_undo(NoteApp *app, NoteTab *t) {
    note_update_tab_undo_path(app, t);
    if (t->undo_cache_path[0]) {
        if (!note_jobs_save_undo_async(&t->doc, t->undo_cache_path)) {
            (void)note_undo_save_disk(&t->doc, t->undo_cache_path);
        }
    }
    t->doc.undo_dirty = 0;
    t->doc.undo_dirty_since = 0.0;
}

static void note_save_scratch_tab_quiet(NoteApp *app, NoteTab *t) {
    if (!app || !t || t->is_diff || !t->is_scratch) return;
    if (t->doc.total_bytes <= 0 && !t->scratch_has_file) return;
    if (t->doc.dirty || !t->scratch_has_file) {
        ArenaTemp scratch = scratch_begin(0, 0);
        char *err = arena_push(scratch.arena, char, ERR_CAP);
        note_flush_one_scratch(app, t, err);
        scratch_end(scratch);
    }
    note_flush_one_undo(app, t);
}

static b32 note_codec_is_readonly(NoteCodecId id) {
    return (id == CODEC_ID_DOC || id == CODEC_ID_PDF ||
            id == CODEC_ID_MOBI || id == CODEC_ID_DJVU || id == CODEC_ID_BIN) ? 1 : 0;
}

b32 note_codec_open_with_fallback(NoteApp *app, NoteTab *tab, const char *path,
                                  char *warn, isize warn_cap, char *err, isize err_cap);

static void note_tab_free_resources(NoteTab *t) {
    note_tab_free_v3_ext(t);
    note_tab_free_diff_snaps(t);
    note_tab_free_table_state(t);
    note_tab_free_md_caches(t);
    note_tab_free_syn_cache(t);
    note_tab_free_bin_view(t);
    note_tab_free_vis_preview(t);
    note_bookmarks_free(t);
    note_asset_store_free(&t->assets);
    note_sheet_book_free(&t->sheets);
    doc_free(&t->doc);
}

static void note_sync_tab_disk_stat(NoteTab *t, b32 is_scratch) {
    if (!t) return;
    NoteTabV3Ext *ext = is_scratch ? (NoteTabV3Ext *)t->v3_ext : note_tab_v3_ensure(t);
    if (is_scratch || !t->path[0]) {
        t->disk_mtime_sec = 0;
        if (ext) ext->disk_stat_init = ext->disk_deleted = ext->disk_renamed = 0;
        return;
    }
    OS_FileInfo fi = {0};
    if (os_fs_stat_ex(t->path, &fi)) {
        t->disk_mtime_sec = fi.mtime_sec;
        if (ext) {
            ext->disk_size = fi.size;
            ext->disk_mtime_nsec = fi.mtime_nsec;
            ext->disk_dev_id = fi.dev_id;
            ext->disk_file_id = fi.file_id;
            ext->disk_readonly = fi.is_readonly;
            ext->disk_readonly_dismissed = 0;
            ext->disk_stat_init = 1;
            ext->disk_deleted = ext->disk_renamed = ext->heal_perm_denied = 0;
            ext->disk_renamed_path[0] = 0;
        }
    } else {
        t->disk_mtime_sec = os_fs_mtime_sec(t->path);
        if (ext) ext->disk_stat_init = 0;
    }
}

i32 note_app_open_path_ex(NoteApp *app, const char *path, b32 is_scratch, b32 replace_current) {
    if (!app || !app->tabs || !path || !path[0]) return IDX_NONE;
    if (!is_scratch && note_path_is_app_scratch(app, path)) is_scratch = 1;
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (!app->tabs[i].is_diff && cstr_eq(app->tabs[i].path, path)) {
            if (app->active_tab != i) {
                app->status_msg[0] = 0;
                app->status_until_sec = 0.0;
            }
            if (app->tabs[i].missing_file) (void)note_tab_heal_missing_file(app, i);
            if (app->active_tab != i) {
                app->active_tab = i;
                if (!app->tabs[i].is_scratch) note_dir_browser_sync_root(app);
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
            app->confirm_close_tab = tab_h_from_idx0(app->active_tab);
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
    NoteTab *tmp = arena_new(scratch.arena, NoteTab);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    char *codec_warn = arena_push(scratch.arena, char, ERR_CAP);
    doc_init(&tmp->doc);
    cstr_copy_cstr(tmp->path, (isize)sizeof(tmp->path), path);
    tmp->is_scratch = is_scratch ? 1 : 0;
    i32 prev_ovl = app->overlay_count;
    if (!note_codec_open_with_fallback(app, tmp, path, codec_warn, ERR_CAP, err, ERR_CAP)) {
        note_asset_store_free(&tmp->assets);
        note_sheet_book_free(&tmp->sheets);
        doc_free(&tmp->doc);
        note_app_set_status_fmt(app, "Open failed: %s", err[0] ? err : path);
        scratch_end(scratch);
        return IDX_NONE;
    }

    i32 idx = reuse_active ? app->active_tab : app->tab_count++;
    for (i32 oi = prev_ovl; app->overlays && oi < app->overlay_count; ++oi) {
        if (tab_h_is_nil(app->overlays[oi].tab)) app->overlays[oi].tab = tab_h_from_idx0(idx);
    }
    NoteTab *t = &app->tabs[idx];
    if (reuse_active) {
        if (!cur_empty_scratch) note_viewstate_capture_tab(app, t);
        if (cur_empty_scratch && t->undo_cache_path[0]) (void)os_fs_remove(t->undo_cache_path);
        note_overlays_clear_tab(app, idx);
        note_recovery_clear_tab(app, t);
        note_tab_free_resources(t);
    }
    *t = *tmp;
    t->tab_uid = ++app->next_tab_uid;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), path);
    t->is_scratch = is_scratch ? 1 : 0;
    t->scratch_has_file = is_scratch ? 1 : 0;
    note_sync_tab_disk_stat(t, is_scratch);
    t->preferred_x_px = IDX_NONE;

    note_undo_make_cache_path(app->cache_dir, path, 0,
                              t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    (void)note_undo_load_disk(&t->doc, t->undo_cache_path);
    note_undo_mark_saved(t->doc.undo);
    if (!is_scratch) (void)note_recovery_try_restore(app, t);

    b32 foreign = (t->codec_id != CODEC_ID_RAW_TEXT) ? 1 : 0;
    if (!is_scratch) note_remember_parent_dir(app, path);
    app->active_tab = idx;
    if (!foreign) note_app_apply_file_prefs(app, t);
    note_app_refresh_tab_meta(app, t);
    note_tab_detect_indent(app, t);
    if (!foreign) note_app_apply_file_prefs(app, t);
    note_tab_sync_view_id(t);
    if (!is_scratch) {
        note_tab_apply_smart_defaults(app, t);
        note_dir_browser_sync_root(app);
    }
    (void)note_viewstate_apply_tab(app, t);
    note_app_record_recent(app, t->path, t->display_title, is_scratch);
    if (codec_warn[0]) {
        note_app_set_status(app, codec_warn);
    } else {
        app->status_msg[0] = 0;
        app->status_until_sec = 0.0;
    }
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
b32 note_app_open_dialog(NoteApp *app) { return note_app_open_dialog_ex(app, 1); }
static void note_finish_tab_save(NoteApp *app, NoteTab *t, b32 is_scratch) {
    t->disk_changed_warned = t->missing_file = 0;
    note_sync_tab_disk_stat(t, is_scratch);
    if (!is_scratch) note_recovery_clear_tab(app, t);
    note_flush_one_undo(app, t);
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
    if (app->format_on_save && !t->is_scratch && !t->doc.is_binary) (void)note_format_document(app, t, os_now_sec(), 1);
    note_doc_apply_save_hygiene(app, t, os_now_sec());
    if (!note_codec_save_tab(app, t, out_path, err, ERR_CAP)) {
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

    b32 keep_lang = (t->lang_manual &&
                     syn_detect_lang_by_path(str_from_cstr(out_path), STR_EMPTY) == SYN_LANG_PLAIN) ? 1 : 0;

    t->is_scratch = 0;
    t->scratch_has_file = 0;
    t->scratch_dirty_since = 0.0;
    if (!keep_lang) t->lang_manual = 0;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), out_path);
    note_remember_parent_dir(app, out_path);
    b32 was_pinned = (old_path[0] && note_recent_is_pinned_path(app, old_path)) ? 1 : 0;
    if (was_scratch && old_path[0] && !cstr_eq(old_path, out_path)) {
        note_file_pref_transfer(app, old_path, out_path, keep_lang);
    }
    if (keep_lang) note_app_save_file_pref(app, t, FPREF_LANG);
    if (old_path[0] && !cstr_eq(old_path, out_path)) note_viewstate_transfer(app, old_path, out_path);
    note_viewstate_capture_tab(app, t);
    if (was_scratch && had_scratch_file && old_path[0] && !cstr_eq(old_path, out_path)) {
        (void)os_fs_remove(old_path);
        note_remove_recent_path(app, old_path);
    }
    if (was_scratch && old_undo[0]) (void)os_fs_remove(old_undo);
    note_finish_tab_save(app, t, 0);
    if (was_pinned) {
        for (i32 ri = 0; ri < app->recent_count; ++ri) {
            if (cstr_eq(app->recent[ri].path, out_path) && !app->recent[ri].pinned) {
                note_app_toggle_recent_pin(app, ri);
                break;
            }
        }
    }
    note_app_set_status_fmt(app, "Saved %s", t->display_title);
    if (idx == app->active_tab) {
        char *toast = arena_push_raw(scratch.arena, char, NOTE_TITLE_CAP);
        cstr_fmt(toast, NOTE_TITLE_CAP, "Saved as %s", t->display_title);
        note_app_show_save_toast(app, idx, toast, os_now_sec());
    }
    scratch_end(scratch);
    return 1;
}

b32 note_app_save_tab(NoteApp *app, i32 idx, b32 force_save_as) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count) return 0;
    NoteTab *t = &app->tabs[idx];
    if (t->is_diff) return 0;
    const NoteTabV3Ext *bv3 = note_tab_v3_get(t);
    if (!force_save_as && bv3 && bv3->blob_link.active) return note_sqlite_save_blob_tab(app, t);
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
        if (idx == app->active_tab) note_app_show_save_toast(app, idx, "Saved", os_now_sec());
        char kb[NOTE_TITLE_CAP];
        Str sc = note_cmd_shortcut_label(app, CMD_SAVE_AS, kb, (isize)sizeof(kb));
        if (sc.len > 0) note_app_set_status_fmt(app, "Scratch saved (%.*s to Save As)", (i32)sc.len, sc.cdata);
        else note_app_set_status(app, "Scratch saved");
        scratch_end(scratch);
        return 1;
    }
    if (!t->is_scratch && !force_save_as && t->missing_file && !t->doc.dirty) {
        note_app_set_status(app, "Missing file notice not saved \xE2\x80\x94 edit, Locate, or Save As");
        scratch_end(scratch);
        return 0;
    }
    if (!t->is_scratch && !force_save_as && note_codec_is_readonly(t->codec_id)) {
        force_save_as = 1;
        note_app_set_status_fmt(app, "%s is read-only \xE2\x80\x94 choose a writable Save As format",
                                note_codec_short_name(t->codec_id));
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
    if (app->format_on_save && !t->is_scratch && !t->doc.is_binary) (void)note_format_document(app, t, os_now_sec(), 1);
    note_doc_apply_save_hygiene(app, t, os_now_sec());
    if (!note_codec_save_tab(app, t, t->path, err, ERR_CAP)) {
        note_app_set_status_fmt(app, "Save failed: %s", err[0] ? err : "I/O error");
        scratch_end(scratch);
        return 0;
    }
    note_finish_tab_save(app, t, 0);
    note_app_set_status_fmt(app, "Saved %s", t->display_title);
    if (idx == app->active_tab) note_app_show_save_toast(app, idx, "Saved", os_now_sec());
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
        b32 scr_need = (t->doc.dirty && (t->doc.total_bytes > 0 || t->scratch_has_file)) ||
                       (force_all && t->path[0] && !t->scratch_has_file && (t->lang_manual || t->doc_mode_manual));
        if (t->is_scratch && scr_need) {
            if (t->scratch_dirty_since <= 0.0) t->scratch_dirty_since = now_sec;
            if (force_all || (now_sec - t->scratch_dirty_since >= app->tw.scratch_save_sec)) {
                note_flush_one_scratch(app, t, err);
            }
        }
        if (t->doc.undo_dirty) {
            if (t->doc.undo_dirty_since <= 0.0) t->doc.undo_dirty_since = now_sec;
            if (force_all || (now_sec - t->doc.undo_dirty_since >= app->tw.undo_flush_sec)) {
                note_flush_one_undo(app, t);
            }
        }
    }
    scratch_end(scratch);
}

static b32 note_scratch_keep_contains(const char *const *keep_paths, isize keep_count, const char *full_path) {
    if (!keep_paths || keep_count <= 0 || !full_path || !full_path[0]) return 0;
    for (isize i = 0; i < keep_count; ++i) {
        if (keep_paths[i] && cstr_eq(keep_paths[i], full_path)) return 1;
    }
    return 0;
}

void note_scratch_prune_dir_sync(const char *scratch_dir, const char *const *keep_paths, isize keep_count) {
    if (!scratch_dir || !scratch_dir[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    OS_DirEntry *entries = arena_push(scratch.arena, OS_DirEntry, NOTE_SCRATCH_PRUNE_MAX_LIST);
    isize n = os_fs_list_dir(scratch_dir, entries, NOTE_SCRATCH_PRUNE_MAX_LIST);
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
        isize plen = cstr_fmt(full_path, PATH_CAP, "%s" NOTE_PATH_SEP "%s", scratch_dir, entries[i].name);
        if (plen <= 0 || plen >= PATH_CAP) continue;
        if (note_scratch_keep_contains(keep_paths, keep_count, full_path)) {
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
            isize plen = cstr_fmt(full_path, PATH_CAP, "%s" NOTE_PATH_SEP "%s", scratch_dir, e->name);
            if (plen > 0 && plen < PATH_CAP) (void)os_fs_remove(full_path);
            kept_count--;
        }
    }
    scratch_end(scratch);
}

isize note_scratch_collect_keep_paths(const NoteApp *app, const char **out_keep, isize cap) {
    if (!app || !out_keep || cap <= 0) return 0;
    isize cnt = 0;
    for (i32 i = 0; app->tabs && i < app->tab_count && cnt < cap; ++i) {
        if (!app->tabs[i].is_diff && app->tabs[i].path[0]) out_keep[cnt++] = app->tabs[i].path;
    }
    for (i32 i = 0; i < app->recent_count && cnt < cap; ++i) {
        if (app->recent[i].path[0]) out_keep[cnt++] = app->recent[i].path;
    }
    return cnt;
}

void note_app_prune_orphan_scratches(NoteApp *app) {
    if (!app || !app->scratch_dir[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    isize cap = (isize)NOTE_MAX_TABS + (isize)NOTE_MAX_RECENT;
    const char **keep = arena_push(scratch.arena, const char *, cap);
    isize cnt = note_scratch_collect_keep_paths(app, keep, cap);
    note_scratch_prune_dir_sync(app->scratch_dir, keep, cnt);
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
            app->confirm_close_tab = tab_h_from_idx0(idx);
            app->confirm_replace_path[0] = 0;
            app->confirm_replace_scratch = 0;
            app->popover = POP_CONFIRM_CLOSE;
            note_app_sync_window_title(app);
            return;
        } else if (!force_discard && t->doc.undo_dirty) {
            note_update_tab_undo_path(app, t);
            if (t->undo_cache_path[0]) (void)note_undo_save_disk(&t->doc, t->undo_cache_path);
        }
        note_viewstate_capture_tab(app, t);
        note_app_record_closed_tab(app, t);
        note_recovery_clear_tab(app, t);
        note_tab_free_resources(t);
    }
    i32 tail = app->tab_count - idx - 1;
    if (tail > 0) mem_move(&app->tabs[idx], &app->tabs[idx + 1], (usize)tail * sizeof(NoteTab));
    app->tab_count--;
    note_overlays_on_tab_closed(app, idx);

    if (tab_h_to_idx0(app->confirm_close_tab) == idx) app->confirm_close_tab = tab_h_nil();
    else if (tab_h_to_idx0(app->confirm_close_tab) > idx) app->confirm_close_tab = tab_h_from_idx0(tab_h_to_idx0(app->confirm_close_tab) - 1);
    if (app->split_active) {
        if (tab_h_to_idx0(app->split_tab) == idx || app->tab_count <= 0) note_split_close(app);
        else if (idx < tab_h_to_idx0(app->split_tab)) app->split_tab = tab_h_from_idx0(tab_h_to_idx0(app->split_tab) - 1);
    }

    if (app->tab_count <= 0) {
        if (!app->confirm_quit_after) note_app_new_scratch_tab(app, 1);
        else app->active_tab = 0;
    } else if (idx < app->active_tab) app->active_tab--;
    else if (app->active_tab >= app->tab_count) app->active_tab = app->tab_count - 1;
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
    note_overlays_on_tab_reordered(app, from_idx, to_idx);

    if (app->active_tab == from_idx) {
        app->active_tab = to_idx;
    } else if (from_idx < app->active_tab && app->active_tab <= to_idx) {
        app->active_tab--;
    } else if (to_idx <= app->active_tab && app->active_tab < from_idx) {
        app->active_tab++;
    }
    if (app->split_active) {
        if (tab_h_to_idx0(app->split_tab) == from_idx) app->split_tab = tab_h_from_idx0(to_idx);
        else if (from_idx < tab_h_to_idx0(app->split_tab) && tab_h_to_idx0(app->split_tab) <= to_idx) app->split_tab = tab_h_from_idx0(tab_h_to_idx0(app->split_tab) - 1);
        else if (to_idx <= tab_h_to_idx0(app->split_tab) && tab_h_to_idx0(app->split_tab) < from_idx) app->split_tab = tab_h_from_idx0(tab_h_to_idx0(app->split_tab) + 1);
    }
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    scratch_end(scratch);
}

/* ---- Session Tab Persistence Helpers ---- */
#include "app/note_session.h"

void note_app_request_quit(NoteApp *app) {
    if (!app) {
        os_window_request_quit();
        return;
    }
    note_app_flush_scratches_and_undo(app, os_now_sec(), 1);
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (!app->tabs[i].is_diff && !app->tabs[i].is_scratch && app->tabs[i].doc.dirty) {
            app->active_tab = i;
            app->confirm_close_tab = tab_h_from_idx0(i);
            app->confirm_quit_after = 1;
            app->confirm_replace_path[0] = 0;
            app->confirm_replace_scratch = 0;
            app->popover = POP_CONFIRM_CLOSE;
            note_app_sync_window_title(app);
            return;
        }
    }
    app->confirm_quit_after = 0;
    app->confirm_close_tab = tab_h_nil();
    app->popover = POP_NONE;
    app->quit_requested = 1;
    os_window_request_quit();
}
