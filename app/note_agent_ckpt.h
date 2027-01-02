#pragma once

/*
 * app/note_agent_ckpt.h — Tab-Level & App-Level Agent Savepoints / Checkpoints (Pure C11).
 *
 * Included by app/note_agent.h after app/note_agent_adv.h.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe (all snapshots heap-allocated).
 */

enum {
    NOTE_CKPT_MAX       = 16,
    NOTE_CKPT_NAME_CAP  = 64,
    NOTE_CKPT_DOC_MAX   = 16 * 1024 * 1024,
    NOTE_CKPT_TOTAL_MAX = 64 * 1024 * 1024,
};

typedef struct {
    u8     *data;
    isize   len;
    u64     edit_gen;
    i64     cursor;
    i64     sel_anchor;
    b32     has_sel;
    i64     top_line;
    i32     top_subrow;
    i32     scroll_x;
    SynLang lang;
    b32     lang_manual;
    b32     md_wysiwyg;
    NoteEol eol;
    b32     dirty;
    b32     is_scratch;
    u64     scratch_id;
    b32     scratch_has_file;
    char    path[PATH_CAP];
    char    display_title[NOTE_TITLE_CAP];
    i32     orig_tab_idx;
} NoteCkptTabSnap;

typedef struct {
    ThemeId        theme_id;
    b32            word_wrap;
    b32            show_line_numbers;
    b32            show_whitespace;
    b32            syntax_highlight;
    NoteMarginMode wide_margin;
    i32            editor_font_size;
    f32            zoom;
    b32            distraction_free;
} NoteCkptViewSnap;

typedef struct {
    u64               id;
    char              name[NOTE_CKPT_NAME_CAP];
    b32               is_app;
    isize             total_bytes;
    NoteCkptTabSnap  *tabs;
    i32               tab_count;
    i32               active_tab;
    NoteOverlay      *overlays;
    i32               overlay_count;
    OverlayH          overlay_cur;
    NoteCkptViewSnap  view;
} NoteCkptEntry;

typedef struct {
    void          (*destroy)(void *self);
    u64             next_id;
    i32             count;
    isize           total_bytes;
    NoteCkptEntry   entries[NOTE_CKPT_MAX];
} NoteAgentCkptStore;

static void agent_ckpt_free_entry(NoteCkptEntry *e) {
    if (!e) return;
    if (e->tabs) {
        for (i32 i = 0; i < e->tab_count; ++i) {
            if (e->tabs[i].data) os_mem_free(e->tabs[i].data);
        }
        os_mem_free(e->tabs);
    }
    if (e->overlays) os_mem_free(e->overlays);
    mem_zero(e, sizeof(*e));
}

static void agent_ckpt_store_destroy(void *raw) {
    NoteAgentCkptStore *s = (NoteAgentCkptStore *)raw;
    if (!s) return;
    for (i32 i = 0; i < s->count; ++i) agent_ckpt_free_entry(&s->entries[i]);
    os_mem_free(s);
}

static NoteAgentCkptStore *agent_ckpt_ensure_store(NoteApp *app) {
    if (!app) return 0;
    NoteAgentCkptStore *s = (NoteAgentCkptStore *)app->agent_ckpts;
    if (!s) {
        s = (NoteAgentCkptStore *)os_mem_calloc(1, sizeof(NoteAgentCkptStore));
        if (!s) return 0;
        s->destroy = agent_ckpt_store_destroy;
        s->next_id = 1;
        app->agent_ckpts = s;
    }
    return s;
}

static void agent_ckpt_remove_at(NoteAgentCkptStore *s, i32 idx) {
    if (!s || idx < 0 || idx >= s->count) return;
    s->total_bytes = isize_max(0, s->total_bytes - s->entries[idx].total_bytes);
    agent_ckpt_free_entry(&s->entries[idx]);
    i32 tail = s->count - idx - 1;
    if (tail > 0) {
        mem_move(&s->entries[idx], &s->entries[idx + 1], (usize)tail * sizeof(NoteCkptEntry));
    }
    s->count--;
    mem_zero(&s->entries[s->count], sizeof(NoteCkptEntry));
}

static b32 agent_ckpt_capture_tab(const NoteTab *tab, i32 tab_idx, NoteCkptTabSnap *dst,
                                  const char **out_err) {
    mem_zero(dst, sizeof(*dst));
    if (tab->doc.total_bytes > (i64)NOTE_CKPT_DOC_MAX) {
        if (out_err) *out_err = "document exceeds 16 MiB checkpoint limit";
        return 0;
    }
    isize blen = (isize)tab->doc.total_bytes;
    if (blen > 0) {
        dst->data = (u8 *)os_mem_alloc((usize)blen);
        if (!dst->data) {
            if (out_err) *out_err = "out of memory";
            return 0;
        }
        (void)doc_read_bytes(&tab->doc, 0, dst->data, (i64)blen);
    }
    dst->len = blen;
    dst->edit_gen = tab->doc.edit_gen;
    dst->cursor = tab->doc.cursor;
    dst->sel_anchor = tab->doc.sel_anchor;
    dst->has_sel = tab->doc.has_sel;
    dst->top_line = tab->top_line;
    dst->top_subrow = tab->top_subrow;
    dst->scroll_x = tab->scroll_x;
    dst->lang = tab->lang;
    dst->lang_manual = tab->lang_manual;
    dst->md_wysiwyg = tab->md_wysiwyg;
    dst->eol = tab->doc.eol;
    dst->dirty = tab->doc.dirty;
    dst->is_scratch = tab->is_scratch;
    dst->scratch_id = tab->scratch_id;
    dst->scratch_has_file = tab->scratch_has_file;
    cstr_copy_cstr(dst->path, (isize)sizeof(dst->path), tab->path);
    cstr_copy_cstr(dst->display_title, (isize)sizeof(dst->display_title), tab->display_title);
    dst->orig_tab_idx = tab_idx;
    return 1;
}

static b32 agent_ckpt_capture_overlays(const NoteApp *app, b32 is_app, i32 tab_idx,
                                       NoteOverlay **out_ov, i32 *out_cnt, OverlayH *out_cur) {
    *out_ov = 0;
    *out_cnt = 0;
    *out_cur = overlay_h_nil();
    if (!app || !app->overlays || app->overlay_count <= 0) return 1;
    i32 cnt = 0;
    for (i32 i = 0; i < app->overlay_count; ++i) {
        if (is_app || agent_ovl_matches_tab(app, &app->overlays[i], tab_idx)) cnt++;
    }
    if (cnt <= 0) return 1;
    NoteOverlay *buf = (NoteOverlay *)os_mem_alloc((usize)cnt * sizeof(NoteOverlay));
    if (!buf) return 0;
    i32 k = 0;
    i32 old_cur = overlay_h_to_idx0(app->overlay_cur);
    for (i32 i = 0; i < app->overlay_count; ++i) {
        if (!is_app && !agent_ovl_matches_tab(app, &app->overlays[i], tab_idx)) continue;
        buf[k] = app->overlays[i];
        if (!is_app) buf[k].tab = tab_h_from_idx0(tab_idx);
        if (i == old_cur) *out_cur = overlay_h_from_idx0(k);
        k++;
    }
    *out_ov = buf;
    *out_cnt = k;
    return 1;
}

static b32 agent_ckpt_commit(NoteAgentCkptStore *s, NoteCkptEntry *entry, const char **out_err) {
    if (entry->total_bytes > (isize)NOTE_CKPT_TOTAL_MAX) {
        if (out_err) *out_err = "snapshot exceeds 64 MiB total checkpoint limit";
        return 0;
    }
    if (entry->name[0]) {
        for (i32 i = s->count - 1; i >= 0; --i) {
            if (s->entries[i].is_app == entry->is_app &&
                cstr_eq(s->entries[i].name, entry->name)) {
                agent_ckpt_remove_at(s, i);
                break;
            }
        }
    }
    while (s->count > 0 &&
           (s->count >= NOTE_CKPT_MAX ||
            s->total_bytes + entry->total_bytes > (isize)NOTE_CKPT_TOTAL_MAX)) {
        agent_ckpt_remove_at(s, 0);
    }
    entry->id = s->next_id++;
    s->entries[s->count++] = *entry;
    s->total_bytes += entry->total_bytes;
    mem_zero(entry, sizeof(*entry));
    return 1;
}

static i32 agent_ckpt_find_key(const NoteAgentCkptStore *s, Str key, b32 app_only, b32 prefer_tab) {
    if (!s || s->count <= 0 || key.len <= 0) return IDX_NONE;
    if (prefer_tab && !app_only) {
        for (i32 i = s->count - 1; i >= 0; --i) {
            if (!s->entries[i].is_app && s->entries[i].name[0] &&
                str_eq(str_from_cstr(s->entries[i].name), key)) return i;
        }
    }
    for (i32 i = s->count - 1; i >= 0; --i) {
        if (app_only && !s->entries[i].is_app) continue;
        if (s->entries[i].name[0] && str_eq(str_from_cstr(s->entries[i].name), key)) return i;
    }
    i64 want_id = 0;
    if (str_parse_i64(key, &want_id) && want_id > 0) {
        for (i32 i = s->count - 1; i >= 0; --i) {
            if (app_only && !s->entries[i].is_app) continue;
            if (s->entries[i].id == (u64)want_id) return i;
        }
    }
    return IDX_NONE;
}

static b32 agent_ckpt_doc_differs(const NoteDoc *doc, const u8 *data, isize len) {
    if (doc->total_bytes != (i64)len) return 1;
    if (len <= 0) return 0;
    u8 *cur = (u8 *)os_mem_alloc((usize)len);
    if (!cur) return 1;
    (void)doc_read_bytes(doc, 0, cur, (i64)len);
    b32 diff = !mem_eq(cur, data, (usize)len);
    os_mem_free(cur);
    return diff;
}

static void agent_ckpt_replace_doc_if_diff(NoteDoc *doc, const u8 *data, isize len, f64 now) {
    if (!agent_ckpt_doc_differs(doc, data, len)) return;
    doc_select_all(doc);
    if (len > 0 || doc->has_sel) {
        (void)doc_insert_text(doc, str_make(data, len), now, 0);
    }
}

static void agent_ckpt_apply_tab_state(NoteTab *tab, const NoteCkptTabSnap *ts) {
    tab->doc.eol = ts->eol;
    tab->lang = ts->lang;
    tab->lang_manual = ts->lang_manual;
    tab->md_wysiwyg = ts->md_wysiwyg;
    tab->doc.cursor = i64_clamp(0, ts->cursor, tab->doc.total_bytes);
    tab->doc.sel_anchor = i64_clamp(0, ts->sel_anchor, tab->doc.total_bytes);
    tab->doc.has_sel = (ts->has_sel && tab->doc.cursor != tab->doc.sel_anchor) ? 1 : 0;
    i64 max_ln = i64_max(0, doc_total_lines(&tab->doc) - 1);
    tab->top_line = i64_clamp(0, ts->top_line, max_ln);
    tab->top_subrow = i32_max(0, ts->top_subrow);
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    tab->scroll_x = i32_max(0, ts->scroll_x);
    tab->preferred_x_px = IDX_NONE;
}

static void agent_ckpt_restore_tab_overlays(NoteApp *app, i32 target_tab, const NoteCkptEntry *e) {
    if (!app) return;
    b32 removed_cur = 0;
    if (app->overlays && app->overlay_count > 0) {
        i32 dst = 0;
        OverlayH new_cur = overlay_h_nil();
        i32 old_cur = overlay_h_to_idx0(app->overlay_cur);
        for (i32 i = 0; i < app->overlay_count; ++i) {
            if (agent_ovl_matches_tab(app, &app->overlays[i], target_tab)) {
                if (i == old_cur) removed_cur = 1;
                continue;
            }
            if (i == old_cur) new_cur = overlay_h_from_idx0(dst);
            if (dst != i) app->overlays[dst] = app->overlays[i];
            dst++;
        }
        app->overlay_count = dst;
        app->overlay_cur = new_cur;
    }
    if (e->overlay_count > 0 && agent_ensure_overlays(app)) {
        i32 base = app->overlay_count;
        i32 added = 0;
        for (i32 i = 0; i < e->overlay_count && app->overlay_count < NOTE_MAX_OVERLAYS; ++i) {
            NoteOverlay *o = &app->overlays[app->overlay_count++];
            *o = e->overlays[i];
            o->tab = tab_h_from_idx0(target_tab);
            note_overlays_sync_offsets(app, o);
            added++;
        }
        i32 e_cur = overlay_h_to_idx0(e->overlay_cur);
        if (e_cur >= 0 && e_cur < added &&
            (removed_cur || overlay_h_is_nil(app->overlay_cur))) {
            app->overlay_cur = overlay_h_from_idx0(base + e_cur);
        }
    }
}

static i32 agent_ckpt_do_restore_tab(AgentCtx *c, NoteTab *tab, const NoteCkptEntry *e) {
    if (!tab || !e || !e->tabs || e->tab_count <= 0) {
        return agent_err(c->out, "RESTORE", "no target tab");
    }
    const NoteCkptTabSnap *ts = &e->tabs[0];
    agent_ckpt_replace_doc_if_diff(&tab->doc, ts->data, ts->len, c->now);
    agent_ckpt_apply_tab_state(tab, ts);
    agent_ckpt_restore_tab_overlays(c->app, c->target_tab, e);
    agent_mark_edited(c->app, tab, c->now);
    sb_fmt(c->out, "OK RESTORE id=%llu scope=tab tab=%d bytes=%lld\n",
           (u64)e->id, c->target_tab, (i64)tab->doc.total_bytes);
    return 1;
}

static i32 agent_ckpt_do_restore_app(AgentCtx *c, const NoteCkptEntry *e) {
    NoteApp *app = c->app;
    if (!e || !e->tabs || e->tab_count <= 0) {
        return agent_err(c->out, "RESTORE_APP", "empty app checkpoint");
    }
    i32 want_n = i32_clamp(1, e->tab_count, NOTE_MAX_TABS);
    note_overlays_clear(app);
    while (app->tab_count > want_n) note_app_close_tab(app, app->tab_count - 1, 1);
    while (app->tab_count < want_n) {
        if (note_app_new_scratch_tab(app, 0) < 0) break;
    }
    i32 n = i32_min(want_n, app->tab_count);
    for (i32 i = 0; i < n; ++i) {
        NoteTab *t = &app->tabs[i];
        const NoteCkptTabSnap *ts = &e->tabs[i];
        if (cstr_eq(t->path, ts->path) && t->is_scratch == ts->is_scratch) {
            agent_ckpt_replace_doc_if_diff(&t->doc, ts->data, ts->len, c->now);
        } else {
            note_tab_free_diff_snaps(t);
            note_tab_free_diff_view(t);
            note_tab_free_table_state(t);
            note_tab_free_syn_cache(t);
            note_tab_free_md_tbl_edit(t);
            note_tab_free_md_caches(t);
            note_tab_free_json_tree(t);
            note_tab_free_sqlite(t);
            note_tab_free_bin_view(t);
            note_tab_free_vis_preview(t);
            t->is_diff = 0;
            t->is_virtual_doc = 0;
            t->hex_mode = 0;
            t->word_mode = 0;
            t->view_id = 0;
            doc_set_text_mem(&t->doc, str_make(ts->data, ts->len));
            t->doc.on_edit = note_overlays_doc_edit_cb;
            t->doc.on_swap = note_overlays_doc_swap_cb;
            t->doc.on_edit_ctx = app;
        }
        t->is_scratch = ts->is_scratch;
        t->scratch_id = ts->scratch_id;
        t->scratch_has_file = ts->scratch_has_file;
        t->scratch_dirty_since = 0.0;
        cstr_copy_cstr(t->path, (isize)sizeof(t->path), ts->path);
        cstr_copy_cstr(t->display_title, (isize)sizeof(t->display_title), ts->display_title);
        if (!t->is_scratch && t->path[0]) {
            cstr_copy_cstr(t->doc.orig_path, (isize)sizeof(t->doc.orig_path), ts->path);
            t->disk_mtime_sec = os_fs_mtime_sec(t->path);
        } else {
            t->doc.orig_path[0] = 0;
            t->disk_mtime_sec = 0;
        }
        t->disk_changed_warned = 0;
        if ((!t->is_scratch || t->scratch_has_file) && t->path[0]) {
            note_undo_make_cache_path(app->cache_dir, t->path, 0,
                                      t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
        } else {
            note_undo_make_cache_path(app->cache_dir, 0, t->scratch_id,
                                      t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
        }
        agent_ckpt_apply_tab_state(t, ts);
        t->doc.dirty = ts->dirty;
        t->doc.saved_gen = ts->dirty ? 0 : t->doc.edit_gen;
        note_app_refresh_tab_meta(app, t);
        t->lang = ts->lang;
        note_doc_mode_sync(t);
        note_tab_sync_view_id(t);
        cstr_copy_cstr(t->display_title, (isize)sizeof(t->display_title), ts->display_title);
    }
    app->active_tab = i32_clamp(0, e->active_tab, i32_max(0, app->tab_count - 1));
    if (e->overlay_count > 0 && agent_ensure_overlays(app)) {
        i32 cnt = i32_min(e->overlay_count, NOTE_MAX_OVERLAYS);
        mem_copy(app->overlays, e->overlays, (usize)cnt * sizeof(NoteOverlay));
        app->overlay_count = cnt;
        for (i32 i = 0; i < cnt; ++i) note_overlays_sync_offsets(app, &app->overlays[i]);
        i32 e_cur = overlay_h_to_idx0(e->overlay_cur);
        app->overlay_cur = (e_cur >= 0 && e_cur < cnt) ? e->overlay_cur : overlay_h_nil();
    }
    note_app_set_theme(app, e->view.theme_id);
    note_app_set_margin(app, e->view.wide_margin);
    note_app_set_editor_font_size(app, e->view.editor_font_size);
    app->word_wrap = e->view.word_wrap;
    app->show_line_numbers = e->view.show_line_numbers;
    app->show_whitespace = e->view.show_whitespace;
    app->syntax_highlight = e->view.syntax_highlight;
    app->zoom = f32_clamp(app->tw.zoom_min, e->view.zoom, app->tw.zoom_max);
    app->distraction_free = e->view.distraction_free;
    note_app_sync_window_title(app);
    app->fast_paint.valid = 0;
    sb_fmt(c->out, "OK RESTORE_APP id=%llu tabs=%d active=%d\n",
           (u64)e->id, app->tab_count, app->active_tab);
    return 1;
}

static i32 agent_cmd_ckpt_save(AgentCtx *c, NoteTab *tab, b32 is_app, Str name) {
    const char *tag = is_app ? "CHECKPOINT_APP" : "CHECKPOINT";
    NoteApp *app = c->app;
    if (!is_app && !tab) return agent_err(c->out, tag, "no active tab");
    if (is_app && app->tab_count <= 0) return agent_err(c->out, tag, "no open tabs");
    NoteAgentCkptStore *s = agent_ckpt_ensure_store(app);
    if (!s) return agent_err(c->out, tag, "out of memory");

    NoteCkptEntry *tmp = arena_push(c->a, NoteCkptEntry, 1);
    if (!tmp) return agent_err(c->out, tag, "out of memory");
    tmp->is_app = is_app ? 1 : 0;
    if (name.len > 0) cstr_copy(tmp->name, (isize)sizeof(tmp->name), name);

    i32 ntabs = is_app ? app->tab_count : 1;
    tmp->tabs = (NoteCkptTabSnap *)os_mem_calloc((usize)ntabs, sizeof(NoteCkptTabSnap));
    if (!tmp->tabs) return agent_err(c->out, tag, "out of memory");
    tmp->tab_count = ntabs;
    tmp->active_tab = is_app ? app->active_tab : c->target_tab;

    const char *err_msg = "out of memory";
    if (is_app) {
        for (i32 i = 0; i < ntabs; ++i) {
            if (!agent_ckpt_capture_tab(&app->tabs[i], i, &tmp->tabs[i], &err_msg)) {
                agent_ckpt_free_entry(tmp);
                return agent_err(c->out, tag, err_msg);
            }
            tmp->total_bytes += tmp->tabs[i].len;
        }
        tmp->view.theme_id = app->theme_id;
        tmp->view.word_wrap = app->word_wrap;
        tmp->view.show_line_numbers = app->show_line_numbers;
        tmp->view.show_whitespace = app->show_whitespace;
        tmp->view.syntax_highlight = app->syntax_highlight;
        tmp->view.wide_margin = app->wide_margin;
        tmp->view.editor_font_size = app->editor_font_size;
        tmp->view.zoom = app->zoom;
        tmp->view.distraction_free = app->distraction_free;
    } else {
        if (!agent_ckpt_capture_tab(tab, c->target_tab, &tmp->tabs[0], &err_msg)) {
            agent_ckpt_free_entry(tmp);
            return agent_err(c->out, tag, err_msg);
        }
        tmp->total_bytes = tmp->tabs[0].len;
    }
    if (!agent_ckpt_capture_overlays(app, is_app, c->target_tab,
                                     &tmp->overlays, &tmp->overlay_count, &tmp->overlay_cur)) {
        agent_ckpt_free_entry(tmp);
        return agent_err(c->out, tag, "out of memory");
    }
    if (!agent_ckpt_commit(s, tmp, &err_msg)) {
        agent_ckpt_free_entry(tmp);
        return agent_err(c->out, tag, err_msg);
    }
    const NoteCkptEntry *saved = &s->entries[s->count - 1];
    if (is_app) {
        sb_fmt(c->out, "OK CHECKPOINT_APP id=%llu scope=app tabs=%d active=%d bytes=%lld",
               (u64)saved->id, saved->tab_count, saved->active_tab, (i64)saved->total_bytes);
    } else {
        sb_fmt(c->out, "OK CHECKPOINT id=%llu scope=tab tab=%d gen=%llu bytes=%lld",
               (u64)saved->id, c->target_tab, (u64)saved->tabs[0].edit_gen, (i64)saved->total_bytes);
    }
    agent_sb_qkv(c->out, " name=", saved->name);
    sb_char(c->out, '\n');
    return 1;
}

static i32 agent_cmd_ckpt(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "CHECKPOINT") || agent_is(cmd, "CHECKPOINT_APP")) {
        b32 is_app = agent_is(cmd, "CHECKPOINT_APP");
        Str name = STR_EMPTY;
        if (is_app) {
            if (c->argc >= 2) name = c->argv[1];
        } else if (c->argc >= 2) {
            if (agent_is(c->argv[1], "app")) {
                is_app = 1;
                if (c->argc >= NOTE_AGENT_ARG_THREE) name = c->argv[2];
            } else if (agent_is(c->argv[1], "tab")) {
                if (c->argc >= NOTE_AGENT_ARG_THREE) name = c->argv[2];
            } else {
                name = c->argv[1];
            }
        }
        return agent_cmd_ckpt_save(c, tab, is_app, name);
    }
    if (agent_is(cmd, "RESTORE") || agent_is(cmd, "RESTORE_APP")) {
        b32 app_only = agent_is(cmd, "RESTORE_APP");
        const char *tag = app_only ? "RESTORE_APP" : "RESTORE";
        NoteAgentCkptStore *s = (NoteAgentCkptStore *)c->app->agent_ckpts;
        if (!s || s->count <= 0) return agent_err(c->out, tag, "no checkpoints saved");
        i32 idx = IDX_NONE;
        if (c->argc >= 2) {
            idx = agent_ckpt_find_key(s, c->argv[1], app_only, c->tab_scoped);
        } else if (app_only) {
            for (i32 i = s->count - 1; i >= 0; --i) {
                if (s->entries[i].is_app) {
                    idx = i;
                    break;
                }
            }
        } else {
            for (i32 i = s->count - 1; i >= 0; --i) {
                if (!s->entries[i].is_app && s->entries[i].active_tab == c->target_tab) {
                    idx = i;
                    break;
                }
            }
            if (idx < 0) idx = s->count - 1;
        }
        if (idx < 0) return agent_err(c->out, tag, "checkpoint not found");
        const NoteCkptEntry *e = &s->entries[idx];
        return e->is_app ? agent_ckpt_do_restore_app(c, e) : agent_ckpt_do_restore_tab(c, tab, e);
    }
    if (agent_is(cmd, "CHECKPOINTS") || agent_is(cmd, "GET_CHECKPOINTS")) {
        NoteAgentCkptStore *s = (NoteAgentCkptStore *)c->app->agent_ckpts;
        i32 cnt = s ? s->count : 0;
        for (i32 i = 0; i < cnt; ++i) {
            const NoteCkptEntry *e = &s->entries[i];
            u64 gen = (!e->is_app && e->tabs && e->tab_count > 0) ? e->tabs[0].edit_gen : 0;
            sb_fmt(c->out, "CKPT %llu scope=%s tab=%d tabs=%d gen=%llu bytes=%lld",
                   (u64)e->id, e->is_app ? "app" : "tab", e->active_tab,
                   e->tab_count, (u64)gen, (i64)e->total_bytes);
            agent_sb_qkv(c->out, " name=", e->name);
            sb_char(c->out, '\n');
        }
        sb_fmt(c->out, "OK CHECKPOINTS count=%d\n", cnt);
        return 1;
    }
    if (agent_is(cmd, "CHECKPOINT_DROP") || agent_is(cmd, "DROP_CHECKPOINT")) {
        if (c->argc < 2 || c->argv[1].len <= 0) {
            return agent_err(c->out, "CHECKPOINT_DROP", "missing name, id, or all");
        }
        NoteAgentCkptStore *s = (NoteAgentCkptStore *)c->app->agent_ckpts;
        if (agent_is(c->argv[1], "all")) {
            i32 dropped = s ? s->count : 0;
            while (s && s->count > 0) agent_ckpt_remove_at(s, s->count - 1);
            sb_fmt(c->out, "OK CHECKPOINT_DROP dropped=%d remaining=0\n", dropped);
            return 1;
        }
        if (!s || s->count <= 0) return agent_err(c->out, "CHECKPOINT_DROP", "checkpoint not found");
        i32 idx = agent_ckpt_find_key(s, c->argv[1], 0, c->tab_scoped);
        if (idx < 0) return agent_err(c->out, "CHECKPOINT_DROP", "checkpoint not found");
        agent_ckpt_remove_at(s, idx);
        sb_fmt(c->out, "OK CHECKPOINT_DROP dropped=1 remaining=%d\n", s->count);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}
