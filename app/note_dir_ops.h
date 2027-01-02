#pragma once

/*
 * app/note_dir_ops.h — Folder Sidebar CRUD Operations, Inline Prompt/Delete Bar,
 * Quick Filter, Keyboard Nav & Right-Click Context Overlay (Pure C11).
 *
 * Included by app/note_dir_browser.h (never standalone).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

enum {
    NDB_ACT_H_MIN       = 20,
    NDB_FILTER_H_MIN    = 22,
    NDB_PROMPT_LBL_MIN  = 14,
    NDB_PROMPT_ROW_MIN  = 22,
    NDB_PROMPT_GAPS     = 3,
    NDB_BANNER_H_MIN    = 18,
    NDB_GAP_MIN         = 2,
    NDB_BTN_PAD_MIN     = 4,
    NDB_CLEAR_W_MIN     = 18,
    NDB_CTX_ROW_H_MIN   = 20,
    NDB_CTX_PAD_MIN     = 3,
    NDB_CTX_MIN_W       = 112,
    NDB_CTX_MARGIN      = 4,
    NDB_CTX_SHAD_LAYERS = 3,
    NDB_CTX_SHAD_ALPHA  = 48,
    NDB_CTX_NEW_FILE    = 0,
    NDB_CTX_NEW_FOLDER  = 1,
    NDB_CTX_RENAME      = 2,
    NDB_CTX_DELETE      = 3,
    NDB_CTX_COPY_PATH   = 4,
    NDB_CTX_REVEAL      = 5,
    NDB_CTX_COUNT       = 6,
};

static const f32 NDB_ACT_H_DP       = 22.0f;
static const f32 NDB_FILTER_H_DP    = 24.0f;
static const f32 NDB_PROMPT_LBL_DP  = 16.0f;
static const f32 NDB_PROMPT_ROW_DP  = 24.0f;
static const f32 NDB_BANNER_H_DP    = 20.0f;
static const f32 NDB_GAP_DP         = 3.0f;
static const f32 NDB_BTN_PAD_DP     = 5.0f;
static const f32 NDB_CLEAR_W_DP     = 20.0f;
static const f32 NDB_CTX_ROW_H_DP   = 22.0f;
static const f32 NDB_CTX_PAD_DP     = 4.0f;
static const f32 NDB_CTX_W_DP       = 164.0f;

static const char *const kNdbCtxLabels[NDB_CTX_COUNT] = {
    "New File",
    "New Folder",
    "Rename",
    "Delete",
    "Copy Path",
    "Reveal in File Manager",
};

/* ---- Focus & Name Validation Helpers ---- */

static inline b32 ndb_has_focus(const NoteApp *app, const NoteDirBrowser *db) {
    if (!app || !db) return 0;
    return (app->focus == (NoteFocusKind)NDB_APP_FOCUS_ID && db->focus_kind != NDB_FOCUS_NONE) ? 1 : 0;
}

static inline void ndb_claim_focus(NoteApp *app, NoteDirBrowser *db, NdbFocusKind kind) {
    if (!app || !db) return;
    db->focus_kind = kind;
    app->focus = (NoteFocusKind)NDB_APP_FOCUS_ID;
    app->fast_paint.valid = 0;
}

static inline void ndb_release_focus(NoteApp *app, NoteDirBrowser *db) {
    if (!db) return;
    db->focus_kind = NDB_FOCUS_NONE;
    if (app && app->focus == (NoteFocusKind)NDB_APP_FOCUS_ID) {
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
    }
}

static b32 ndb_valid_entry_name(Str name) {
    if (name.len <= 0 || name.len >= (isize)OS_DIR_NAME_CAP) return 0;
    if (str_eq(name, STR(".")) || str_eq(name, STR(".."))) return 0;
    for (isize i = 0; i < name.len; ++i) {
        u8 ch = name.data[i];
        if (ch == 0u || ch == '/' || ch == '\\') return 0;
    }
    return 1;
}

static void ndb_select_rename_stem(TextBox *tb, b32 is_dir) {
    if (!tb || tb->len <= 0) return;
    if (is_dir) {
        textbox_select_all(tb);
        return;
    }
    isize dot = IDX_NONE;
    for (isize i = tb->len - 1; i > 0; --i) {
        if (tb->buf[i] == '.') {
            dot = i;
            break;
        }
    }
    if (dot > 0) {
        tb->has_sel = 1;
        tb->sel_anchor = 0;
        tb->cursor = dot;
    } else {
        textbox_select_all(tb);
    }
}

/* ---- Target Directory & Open-Tab Path Sync Helpers ---- */

static void ndb_target_dir_for_node(const NoteDirBrowser *db, NdbNodeH nh, char *out, isize out_cap) {
    if (!db || !out || out_cap <= 1) return;
    out[0] = 0;
    if (BASE_HANDLE_VALID_IN(nh, db->node_count)) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *npath = arena_push_raw(sc.arena, char, PATH_CAP);
        if (ndb_build_node_path(db, nh, npath, PATH_CAP)) {
            if (db->nodes[nh.v].is_dir) {
                cstr_copy_cstr(out, out_cap, npath);
            } else if (!note_path_parent_dir(npath, out, out_cap)) {
                cstr_copy_cstr(out, out_cap, db->root_dir);
            }
        }
        scratch_end(sc);
    }
    if (!out[0]) cstr_copy_cstr(out, out_cap, db->root_dir);
    ndb_normalize_dir(out);
}

static void ndb_update_open_tabs_after_rename(NoteApp *app, const char *old_path, const char *new_path) {
    if (!app || !app->tabs || !old_path || !old_path[0] || !new_path || !new_path[0]) return;
    isize old_len = note_path_trimmed_len(old_path);
    b32 any_changed = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *updated = arena_push_raw(sc.arena, char, PATH_CAP);
    char *prev_path = arena_push_raw(sc.arena, char, PATH_CAP);
    char *new_cache = arena_push_raw(sc.arena, char, PATH_CAP);
    for (i32 i = 0; i < app->tab_count; ++i) {
        NoteTab *t = &app->tabs[i];
        if (t->is_scratch || t->is_diff || t->is_virtual_doc || !t->path[0]) continue;
        b32 matched = 0;
        if (cstr_eq(t->path, old_path)) {
            cstr_copy_cstr(prev_path, PATH_CAP, t->path);
            cstr_copy_cstr(t->path, PATH_CAP, new_path);
            if (!t->lang_manual) t->lang = syn_detect_lang_by_path(str_from_cstr(t->path), STR_EMPTY);
            matched = 1;
        } else if (ndb_path_under_root(t->path, old_path)) {
            const char *suffix = t->path + old_len;
            StrBuf sb = sb_from_buf(updated, PATH_CAP);
            sb_cstr(&sb, new_path);
            sb_cstr(&sb, suffix);
            if (sb.len > 0 && sb.len < PATH_CAP) {
                cstr_copy_cstr(prev_path, PATH_CAP, t->path);
                cstr_copy_cstr(t->path, PATH_CAP, updated);
                matched = 1;
            }
        }
        if (matched) {
            cstr_copy_cstr(t->doc.orig_path, (isize)sizeof(t->doc.orig_path), t->path);
            if (app->cache_dir[0]) {
                note_undo_make_cache_path(app->cache_dir, t->path, 0, new_cache, PATH_CAP);
                if (t->undo_cache_path[0] && new_cache[0] && !cstr_eq(t->undo_cache_path, new_cache) &&
                    os_fs_stat(t->undo_cache_path, 0, 0, 0)) {
                    (void)os_fs_rename(t->undo_cache_path, new_cache);
                }
                if (new_cache[0]) cstr_copy_cstr(t->undo_cache_path, PATH_CAP, new_cache);
            }
            note_viewstate_transfer(app, prev_path, t->path);
            NoteTabV3Ext *ext = (NoteTabV3Ext *)t->v3_ext;
            if (ext) ext->disk_stat_init = 0;
            t->disk_mtime_sec = os_fs_mtime_sec(t->path);
            t->missing_file = 0;
            note_app_refresh_tab_meta(app, t);
            any_changed = 1;
        }
    }
    scratch_end(sc);
    if (any_changed) note_app_sync_window_title(app);
}

/* ---- Core File & Folder CRUD Operations ---- */

static b32 ndb_prepare_create_path(NoteApp *app, const NoteDirBrowser *db, const char *parent_dir,
                                   const char *raw_name, const char *invalid_msg,
                                   char *out_name, char *out_path) {
    if (!app || !db || !raw_name || !out_name || !out_path) return 0;
    Str nm = str_trim(str_from_cstr(raw_name));
    if (!ndb_valid_entry_name(nm)) {
        note_app_set_status(app, invalid_msg);
        return 0;
    }
    const char *dir = (parent_dir && parent_dir[0]) ? parent_dir : db->root_dir;
    if (!dir || !dir[0]) return 0;
    cstr_copy(out_name, OS_DIR_NAME_CAP, nm);
    return note_path_join(dir, out_name, out_path, PATH_CAP);
}

static b32 ndb_op_create_file(NoteApp *app, NoteDirBrowser *db, const char *parent_dir, const char *raw_name) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *name_c = arena_push_raw(sc.arena, char, OS_DIR_NAME_CAP);
    char *full_path = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!ndb_prepare_create_path(app, db, parent_dir, raw_name, "Invalid file name", name_c, full_path)) {
        scratch_end(sc);
        return 0;
    }
    if (os_fs_stat(full_path, 0, 0, 0)) {
        note_app_set_status(app, "File already exists");
        scratch_end(sc);
        return 0;
    }
    if (!os_fs_write_file_atomic(full_path, (const u8 *)"", 0)) {
        note_app_set_status(app, "Failed to create file");
        scratch_end(sc);
        return 0;
    }
    ndb_reload_root(db);
    (void)ndb_reveal_path(db, full_path, 0);
    (void)note_app_open_path_ex(app, full_path, 0, 0);
    ndb_release_focus(app, db);
    note_app_set_status_fmt(app, "Created %s", name_c);
    app->fast_paint.valid = 0;
    scratch_end(sc);
    return 1;
}

static b32 ndb_op_create_folder(NoteApp *app, NoteDirBrowser *db, const char *parent_dir, const char *raw_name) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *name_c = arena_push_raw(sc.arena, char, OS_DIR_NAME_CAP);
    char *full_path = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!ndb_prepare_create_path(app, db, parent_dir, raw_name, "Invalid folder name", name_c, full_path)) {
        scratch_end(sc);
        return 0;
    }
    b32 is_dir = 0;
    if (os_fs_stat(full_path, 0, 0, &is_dir) && !is_dir) {
        note_app_set_status(app, "File already exists with that name");
        scratch_end(sc);
        return 0;
    }
    os_fs_mkdir_p(full_path);
    ndb_reload_root(db);
    (void)ndb_reveal_path(db, full_path, 0);
    note_app_set_status_fmt(app, "Created folder %s", name_c);
    app->fast_paint.valid = 0;
    scratch_end(sc);
    return 1;
}

static b32 ndb_op_rename_path(NoteApp *app, NoteDirBrowser *db, const char *old_path, const char *raw_new_name) {
    if (!app || !db || !old_path || !old_path[0] || !raw_new_name) return 0;
    Str nm = str_trim(str_from_cstr(raw_new_name));
    if (!ndb_valid_entry_name(nm)) {
        note_app_set_status(app, "Invalid name");
        return 0;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    char *name_c = arena_push_raw(sc.arena, char, OS_DIR_NAME_CAP);
    char *pdir = arena_push_raw(sc.arena, char, PATH_CAP);
    char *new_path = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_copy(name_c, OS_DIR_NAME_CAP, nm);
    if (!note_path_parent_dir(old_path, pdir, PATH_CAP) || !note_path_join(pdir, name_c, new_path, PATH_CAP)) {
        note_app_set_status(app, "Rename failed");
        scratch_end(sc);
        return 0;
    }
    if (cstr_eq(old_path, new_path)) {
        scratch_end(sc);
        return 1;
    }
    if (os_fs_stat(new_path, 0, 0, 0)) {
        note_app_set_status(app, "Target already exists");
        scratch_end(sc);
        return 0;
    }
    if (!os_fs_rename(old_path, new_path)) {
        note_app_set_status(app, "Rename failed");
        scratch_end(sc);
        return 0;
    }
    ndb_update_open_tabs_after_rename(app, old_path, new_path);
    ndb_reload_root(db);
    (void)ndb_reveal_path(db, new_path, 0);
    note_app_set_status_fmt(app, "Renamed to %s", name_c);
    app->fast_paint.valid = 0;
    scratch_end(sc);
    return 1;
}

enum {
    NDB_RM_MAX_DEPTH = 32,
    NDB_RM_LIST_CAP  = 256,
};

static b32 ndb_remove_recursive(const char *path, i32 depth) {
    if (!path || !path[0] || depth > NDB_RM_MAX_DEPTH) return 0;
    if (cstr_eq(path, "/") || cstr_eq(path, "\\")) return 0;
    b32 is_dir = 0;
    if (!os_fs_stat(path, 0, 0, &is_dir)) return 0;
    if (!is_dir) return os_fs_remove(path);

    ArenaTemp sc = scratch_begin(0, 0);
    OS_DirEntry *ents = arena_push_raw(sc.arena, OS_DirEntry, NDB_RM_LIST_CAP);
    char *child = arena_push_raw(sc.arena, char, PATH_CAP);
    isize n = os_fs_list_dir(path, ents, NDB_RM_LIST_CAP);
    b32 ok = 1;
    for (isize i = 0; i < n; ++i) {
        if (cstr_eq(ents[i].name, ".") || cstr_eq(ents[i].name, "..")) continue;
        if (!note_path_join(path, ents[i].name, child, PATH_CAP)) {
            ok = 0;
            break;
        }
        if (ents[i].is_dir) {
            if (!ndb_remove_recursive(child, depth + 1)) ok = 0;
        } else {
            if (!os_fs_remove(child)) ok = 0;
        }
    }
    scratch_end(sc);
    if (!ok) return 0;
    return os_fs_remove(path);
}

static b32 ndb_op_delete_path(NoteApp *app, NoteDirBrowser *db, const char *target_path) {
    if (!app || !db || !target_path || !target_path[0]) return 0;
    if (!ndb_remove_recursive(target_path, 0)) {
        note_app_set_status(app, "Delete failed");
        return 0;
    }
    ndb_reload_root(db);
    note_app_set_status(app, "Deleted item");
    app->fast_paint.valid = 0;
    return 1;
}

/* ---- Prompt Starters ---- */

static void ndb_cancel_prompt(NoteApp *app, NoteDirBrowser *db, b32 keep_tree_focus) {
    if (!db) return;
    db->prompt_mode = NDB_PROMPT_NONE;
    db->prompt_dir[0] = 0;
    db->prompt_target[0] = 0;
    db->prompt_name[0] = 0;
    textbox_clear(&db->prompt_box);
    if (keep_tree_focus && app) ndb_claim_focus(app, db, NDB_FOCUS_TREE);
    else ndb_release_focus(app, db);
}

static NdbNodeH ndb_selected_node(NoteDirBrowser *db) {
    if (!db) return ndb_node_h_nil();
    ndb_ensure_vis(db);
    if (db->tree.sel_row >= 0 && db->tree.sel_row < db->vis_count) {
        return db->vis_rows[db->tree.sel_row];
    }
    return ndb_node_h_nil();
}

static void ndb_begin_create_prompt(NoteApp *app, NoteDirBrowser *db, NdbPromptMode mode, NdbNodeH anchor) {
    if (!app || !db) return;
    db->ctx_open = 0;
    db->prompt_mode = mode;
    db->prompt_target[0] = 0;
    db->prompt_name[0] = 0;
    ndb_target_dir_for_node(db, anchor, db->prompt_dir, PATH_CAP);
    textbox_clear(&db->prompt_box);
    ndb_claim_focus(app, db, NDB_FOCUS_PROMPT);
}

static void ndb_begin_node_prompt(NoteApp *app, NoteDirBrowser *db, NdbNodeH node_h,
                                  NdbPromptMode mode, NdbFocusKind focus_kind) {
    if (!app || !db || !BASE_HANDLE_VALID_IN(node_h, db->node_count)) return;
    db->ctx_open = 0;
    if (!ndb_build_node_path(db, node_h, db->prompt_target, PATH_CAP)) return;
    const NoteDirNode *nd = &db->nodes[node_h.v];
    db->prompt_mode = mode;
    db->prompt_dir[0] = 0;
    cstr_copy_cstr(db->prompt_name, OS_DIR_NAME_CAP, nd->name);
    if (mode == NDB_PROMPT_RENAME) {
        textbox_set(&db->prompt_box, str_from_cstr(nd->name));
        ndb_select_rename_stem(&db->prompt_box, nd->is_dir ? 1 : 0);
    }
    ndb_claim_focus(app, db, focus_kind);
}

static void ndb_begin_rename_prompt(NoteApp *app, NoteDirBrowser *db, NdbNodeH node_h) {
    ndb_begin_node_prompt(app, db, node_h, NDB_PROMPT_RENAME, NDB_FOCUS_PROMPT);
}

static void ndb_begin_delete_prompt(NoteApp *app, NoteDirBrowser *db, NdbNodeH node_h) {
    ndb_begin_node_prompt(app, db, node_h, NDB_PROMPT_DELETE, NDB_FOCUS_TREE);
}

static void ndb_commit_prompt(NoteApp *app, NoteDirBrowser *db) {
    if (!app || !db) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *val = arena_push_raw(sc.arena, char, OS_DIR_NAME_CAP);
    cstr_copy(val, OS_DIR_NAME_CAP, textbox_str(&db->prompt_box));
    b32 ok = 0;
    NdbPromptMode mode = db->prompt_mode;
    if (mode == NDB_PROMPT_NEW_FILE) {
        ok = ndb_op_create_file(app, db, db->prompt_dir, val);
    } else if (mode == NDB_PROMPT_NEW_FOLDER) {
        ok = ndb_op_create_folder(app, db, db->prompt_dir, val);
    } else if (mode == NDB_PROMPT_RENAME) {
        ok = ndb_op_rename_path(app, db, db->prompt_target, val);
    }
    scratch_end(sc);
    if (ok) {
        b32 keep_tree = (mode == NDB_PROMPT_NEW_FILE) ? 0 : 1;
        ndb_cancel_prompt(app, db, keep_tree);
    }
}

/* ---- Keyboard Dispatch (Filter, Prompt, Delete Confirm & WTree) ---- */

static void ndb_handle_keyboard(NoteApp *app, NoteDirBrowser *db, const WTreeModel *model,
                                const OS_Input *inp, b32 *out_redraw) {
    if (!app || !db || !inp || !ndb_has_focus(app, db)) return;
    if (inp->key_count <= 0 && inp->text_len <= 0) return;

    if (db->focus_kind == NDB_FOCUS_PROMPT && db->prompt_mode != NDB_PROMPT_NONE &&
        db->prompt_mode != NDB_PROMPT_DELETE) {
        for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
            if (inp->keys[i].key == OS_KEY_ESCAPE) {
                ndb_cancel_prompt(app, db, 1);
                if (out_redraw) *out_redraw = 1;
                return;
            }
        }
        b32 submit = 0;
        if (textbox_handle_input(&db->prompt_box, inp, &app->frame, &submit)) {
            if (out_redraw) *out_redraw = 1;
        }
        if (submit) {
            ndb_commit_prompt(app, db);
            if (out_redraw) *out_redraw = 1;
        }
        return;
    }

    if (db->focus_kind == NDB_FOCUS_FILTER) {
        for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_ESCAPE) {
                if (db->filter_box.len > 0) {
                    textbox_clear(&db->filter_box);
                    db->vis_dirty = 1;
                    db->tree.scroll_row = 0;
                } else {
                    ndb_release_focus(app, db);
                }
                if (out_redraw) *out_redraw = 1;
                return;
            }
            if (k == OS_KEY_DOWN || k == OS_KEY_RETURN) {
                ndb_ensure_vis(db);
                ndb_claim_focus(app, db, NDB_FOCUS_TREE);
                if (db->vis_count > 0 && (db->tree.sel_row < 0 || db->tree.sel_row >= db->vis_count)) {
                    db->tree.sel_row = 0;
                }
                if (out_redraw) *out_redraw = 1;
                return;
            }
        }
        b32 submit = 0;
        if (textbox_handle_input(&db->filter_box, inp, &app->frame, &submit)) {
            db->vis_dirty = 1;
            db->tree.scroll_row = 0;
            ndb_ensure_vis(db);
            db->tree.sel_row = (db->vis_count > 0) ? 0 : IDX_NONE;
            if (out_redraw) *out_redraw = 1;
        }
        return;
    }

    if (db->focus_kind == NDB_FOCUS_TREE) {
        if (db->prompt_mode == NDB_PROMPT_DELETE) {
            for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
                OS_Key k = inp->keys[i].key;
                if (k == OS_KEY_ESCAPE || k == OS_KEY_N) {
                    ndb_cancel_prompt(app, db, 1);
                    if (out_redraw) *out_redraw = 1;
                    return;
                }
                if (k == OS_KEY_RETURN || k == OS_KEY_Y) {
                    (void)ndb_op_delete_path(app, db, db->prompt_target);
                    ndb_cancel_prompt(app, db, 1);
                    if (out_redraw) *out_redraw = 1;
                    return;
                }
            }
            return;
        }
        if (db->ctx_open) {
            for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
                if (inp->keys[i].key == OS_KEY_ESCAPE) {
                    db->ctx_open = 0;
                    if (out_redraw) *out_redraw = 1;
                    return;
                }
            }
            return;
        }
        for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            u32 m = inp->keys[i].mods;
            if ((m & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
            if (k == OS_KEY_ESCAPE) {
                ndb_release_focus(app, db);
                if (out_redraw) *out_redraw = 1;
                return;
            }
            if (k == OS_KEY_F2) {
                NdbNodeH sel = ndb_selected_node(db);
                if (BASE_HANDLE_VALID_IN(sel, db->node_count)) {
                    ndb_begin_rename_prompt(app, db, sel);
                    if (out_redraw) *out_redraw = 1;
                }
                return;
            }
            if (k == OS_KEY_DELETE) {
                NdbNodeH sel = ndb_selected_node(db);
                if (BASE_HANDLE_VALID_IN(sel, db->node_count)) {
                    ndb_begin_delete_prompt(app, db, sel);
                    if (out_redraw) *out_redraw = 1;
                }
                return;
            }
        }
        if (w_tree_handle_keys(model, &db->tree, inp, out_redraw)) {
            app->fast_paint.valid = 0;
        }
    }
}

/* ---- Action Strip, Filter Bar, Inline Prompt & Context Overlay UI ---- */

static b32 ndb_strip_text_btn(NoteUi *ui, Rect *io_row, i32 fpx, i32 pad_x, i32 gap_x,
                              Str lbl, b32 active, Str tip) {
    i32 bw = os_text_width(OS_FONT_BOLD, fpx, lbl) + pad_x * 2;
    if (io_row->w < bw) return 0;
    Rect br = rect_cut_left(io_row, bw);
    (void)rect_cut_left(io_row, gap_x);
    UiBtnResult res = ui_button(&ui->f, br, lbl, fpx, 1, active, 0, 0);
    if (res.hovered) {
        note_set_hover_tooltip(ui->app, tip, br.x + br.w / 2, br.y + br.h, 1, ui->now_sec);
        ui->app->anchors.hit_tooltip = 1;
    }
    if (res.clicked) {
        ui->app->fast_paint.valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        return 1;
    }
    return 0;
}

static void ndb_draw_action_strip(NoteUi *ui, NoteDirBrowser *db, Rect *io_body) {
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;
    i32 act_h = ui_sc(z, NDB_ACT_H_DP, NDB_ACT_H_MIN);
    if (io_body->h <= act_h + NDB_FILTER_H_MIN) return;

    NoteApp *app = ui->app;
    Rect bar = rect_cut_top(io_body, act_h);
    draw_rect_fill(ui->f.c, bar, ui->th->bar_bg);
    draw_rect_fill(ui->f.c, rect_cut_top(io_body, 1), ui->th->bar_border);

    i32 pad_x = ui_sc(z, NDB_BTN_PAD_DP, NDB_BTN_PAD_MIN);
    i32 gap_x = ui_sc(z, NDB_GAP_DP, NDB_GAP_MIN);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    Rect row = rect_pad_xy(bar, pad_x, NDB_GAP_MIN);

    if (ndb_strip_text_btn(ui, &row, f11, pad_x, gap_x, STR("+F"),
                           db->prompt_mode == NDB_PROMPT_NEW_FILE, note_tr(app, STR("New File")))) {
        ndb_begin_create_prompt(app, db, NDB_PROMPT_NEW_FILE, ndb_selected_node(db));
    }
    if (ndb_strip_text_btn(ui, &row, f11, pad_x, gap_x, STR("+D"),
                           db->prompt_mode == NDB_PROMPT_NEW_FOLDER, note_tr(app, STR("New Folder")))) {
        ndb_begin_create_prompt(app, db, NDB_PROMPT_NEW_FOLDER, ndb_selected_node(db));
    }
    if (ndb_strip_text_btn(ui, &row, f11, pad_x, gap_x, STR("Loc"), 0,
                           note_tr(app, STR("Reveal Active File")))) {
        (void)note_dir_browser_reveal_active(app);
    }
    Str hid_tip = db->show_hidden
                      ? note_tr(app, STR("Hide Dotfiles & Build Folders"))
                      : note_tr(app, STR("Show Dotfiles & Build Folders"));
    if (ndb_strip_text_btn(ui, &row, f11, pad_x, gap_x, STR("."), db->show_hidden, hid_tip)) {
        db->show_hidden = db->show_hidden ? 0 : 1;
        ndb_reload_root(db);
    }
}

static void ndb_draw_filter_bar(NoteUi *ui, NoteDirBrowser *db, Rect *io_body) {
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;
    i32 fh = ui_sc(z, NDB_FILTER_H_DP, NDB_FILTER_H_MIN);
    if (io_body->h <= fh + NDB_BANNER_H_MIN) return;

    NoteApp *app = ui->app;
    i32 pad_x = ui_sc(z, NDB_BTN_PAD_DP, NDB_BTN_PAD_MIN);
    i32 gap_x = ui_sc(z, NDB_GAP_DP, NDB_GAP_MIN);
    Rect strip = rect_cut_top(io_body, fh + gap_x * 2);
    draw_rect_fill(ui->f.c, strip, ui->th->bar_bg);
    Rect inner = rect_pad_xy(strip, pad_x, gap_x);

    if (db->filter_box.len > 0) {
        i32 cw = ui_sc(z, NDB_CLEAR_W_DP, NDB_CLEAR_W_MIN);
        if (inner.w > cw + NDB_CLEAR_W_MIN) {
            Rect cr = rect_cut_right(&inner, cw);
            (void)rect_cut_right(&inner, gap_x);
            if (ui_icon_button(&ui->f, cr, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
                textbox_clear(&db->filter_box);
                db->vis_dirty = 1;
                db->tree.scroll_row = 0;
                app->fast_paint.valid = 0;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    }

    b32 foc = (ndb_has_focus(app, db) && db->focus_kind == NDB_FOCUS_FILTER) ? 1 : 0;
    if (ui_textbox(&ui->f, inner, &db->filter_box, note_tr(app, STR("Filter files\xE2\x80\xA6")), foc)) {
        db->ctx_open = 0;
        ndb_claim_focus(app, db, NDB_FOCUS_FILTER);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

static void ndb_draw_ellipsized_text(NoteApp *app, SwCanvas *c, Rect r, OS_FontStyle style,
                                     i32 fpx, Str text, Color col) {
    if (r.w <= 0 || r.h <= 0 || text.len <= 0) return;
    char *ebuf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
    Str fit = ui_ellipsize_text(text, style, fpx, i32_max(1, r.w), ebuf, NOTE_TIP_CAP);
    OS_FontMetrics fm = os_font_metrics(style, fpx);
    canvas_push_clip(c, r);
    draw_text(c, style, fpx, r.x, r.y + (r.h - fm.line_height) / 2, fit, col);
    canvas_pop_clip(c);
}

static void ndb_draw_prompt_bar(NoteUi *ui, NoteDirBrowser *db, Rect *io_body) {
    if (db->prompt_mode == NDB_PROMPT_NONE) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad_x = ui_sc(z, NDB_BTN_PAD_DP, NDB_BTN_PAD_MIN);
    i32 gap_x = ui_sc(z, NDB_GAP_DP, NDB_GAP_MIN);

    if (db->prompt_mode == NDB_PROMPT_DELETE) {
        i32 dh = ui_sc(z, NDB_PROMPT_ROW_DP, NDB_PROMPT_ROW_MIN) + gap_x * 2;
        if (io_body->h <= dh) return;
        Rect strip = rect_cut_top(io_body, dh);
        draw_rect_fill(c, strip, th->tab_bg);
        draw_rect_fill(c, rect_cut_top(io_body, 1), th->bar_border);
        Rect row = rect_pad_xy(strip, pad_x, gap_x);

        Str no_lbl = note_tr(app, STR("No"));
        Str yes_lbl = note_tr(app, STR("Yes"));
        i32 no_w = os_text_width(OS_FONT_BOLD, f11, no_lbl) + pad_x * 2;
        i32 yes_w = os_text_width(OS_FONT_BOLD, f11, yes_lbl) + pad_x * 2;
        if (row.w > no_w + yes_w + gap_x * 2) {
            Rect nr = rect_cut_right(&row, no_w);
            (void)rect_cut_right(&row, gap_x);
            Rect yr = rect_cut_right(&row, yes_w);
            (void)rect_cut_right(&row, gap_x);
            if (ui_button(&ui->f, yr, yes_lbl, f11, 1, 1, 1, 0).clicked) {
                (void)ndb_op_delete_path(app, db, db->prompt_target);
                ndb_cancel_prompt(app, db, 1);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
            if (ui_button(&ui->f, nr, no_lbl, f11, 1, 0, 0, 0).clicked) {
                ndb_cancel_prompt(app, db, 1);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
        if (row.w > 2) {
            ndb_draw_ellipsized_text(app, c, row, OS_FONT_BOLD, f11,
                                     str_fmt(&app->frame, "Delete %s?", db->prompt_name), th->danger_fg);
        }
        return;
    }

    i32 lbl_h = ui_sc(z, NDB_PROMPT_LBL_DP, NDB_PROMPT_LBL_MIN);
    i32 row_h = ui_sc(z, NDB_PROMPT_ROW_DP, NDB_PROMPT_ROW_MIN);
    i32 total_h = lbl_h + row_h + gap_x * NDB_PROMPT_GAPS;
    if (io_body->h <= total_h) return;

    Rect strip = rect_cut_top(io_body, total_h);
    draw_rect_fill(c, strip, th->tab_bg);
    draw_rect_fill(c, rect_cut_top(io_body, 1), th->bar_border);
    Rect inner = rect_pad_xy(strip, pad_x, gap_x);

    Rect lbl_r = rect_cut_top(&inner, lbl_h);
    (void)rect_cut_top(&inner, gap_x);
    Str heading = (db->prompt_mode == NDB_PROMPT_NEW_FILE) ? note_tr(app, STR("New file:"))
                : (db->prompt_mode == NDB_PROMPT_NEW_FOLDER) ? note_tr(app, STR("New folder:"))
                                                             : note_tr(app, STR("Rename:"));
    ndb_draw_ellipsized_text(app, c, lbl_r, OS_FONT_BOLD, f11, heading, th->text);

    Str ok_lbl = note_tr(app, STR("OK"));
    i32 ok_w = os_text_width(OS_FONT_BOLD, f11, ok_lbl) + pad_x * 2;
    i32 cw = ui_sc(z, NDB_CLEAR_W_DP, NDB_CLEAR_W_MIN);
    if (inner.w > ok_w + cw + gap_x * 2) {
        Rect xr = rect_cut_right(&inner, cw);
        (void)rect_cut_right(&inner, gap_x);
        Rect okr = rect_cut_right(&inner, ok_w);
        (void)rect_cut_right(&inner, gap_x);
        if (ui_button(&ui->f, okr, ok_lbl, f11, 1, 0, 1, 0).clicked) {
            ndb_commit_prompt(app, db);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        if (ui_icon_button(&ui->f, xr, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
            ndb_cancel_prompt(app, db, 1);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    b32 foc = (ndb_has_focus(app, db) && db->focus_kind == NDB_FOCUS_PROMPT) ? 1 : 0;
    if (ui_textbox(&ui->f, inner, &db->prompt_box, note_tr(app, STR("Name\xE2\x80\xA6")), foc)) {
        ndb_claim_focus(app, db, NDB_FOCUS_PROMPT);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

static void ndb_draw_truncation_banner(NoteUi *ui, const NoteDirBrowser *db, Rect *io_body) {
    if (!db->truncated) return;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;
    i32 bh = ui_sc(z, NDB_BANNER_H_DP, NDB_BANNER_H_MIN);
    if (io_body->h <= bh * 2) return;

    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    Rect banner = rect_cut_bottom(io_body, bh);
    draw_rect_fill(c, banner, th->tab_bg);
    draw_rect_fill(c, rect_get_top(banner, 1), th->bar_border);

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad_x = ui_sc(z, NDB_BTN_PAD_DP, NDB_BTN_PAD_MIN);
    Rect tr = rect_pad_xy(banner, pad_x, 0);
    if (tr.w > 2) {
        ndb_draw_ellipsized_text(app, c, tr, OS_FONT_REGULAR, f11,
                                 str_fmt(&app->frame, "Showing first %d items", db->node_count), th->muted_text);
    }
}

static void ndb_exec_ctx_action(NoteApp *app, NoteDirBrowser *db, i32 idx) {
    NdbNodeH nh = db->ctx_node;
    db->ctx_open = 0;
    if (idx == NDB_CTX_NEW_FILE) {
        ndb_begin_create_prompt(app, db, NDB_PROMPT_NEW_FILE, nh);
        return;
    }
    if (idx == NDB_CTX_NEW_FOLDER) {
        ndb_begin_create_prompt(app, db, NDB_PROMPT_NEW_FOLDER, nh);
        return;
    }
    if (!BASE_HANDLE_VALID_IN(nh, db->node_count)) return;
    if (idx == NDB_CTX_RENAME) {
        ndb_begin_rename_prompt(app, db, nh);
        return;
    }
    if (idx == NDB_CTX_DELETE) {
        ndb_begin_delete_prompt(app, db, nh);
        return;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    char *full_path = arena_push_raw(sc.arena, char, PATH_CAP);
    if (ndb_build_node_path(db, nh, full_path, PATH_CAP)) {
        if (idx == NDB_CTX_COPY_PATH) {
            os_clipboard_set(str_from_cstr(full_path));
            note_app_set_status(app, "Copied path");
        } else if (idx == NDB_CTX_REVEAL) {
            os_reveal_in_file_manager(full_path);
        }
    }
    scratch_end(sc);
}

static void ndb_draw_ctx_overlay(NoteUi *ui, NoteDirBrowser *db, Rect sidebar_r) {
    if (!db->ctx_open) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 row_h = ui_sc(z, NDB_CTX_ROW_H_DP, NDB_CTX_ROW_H_MIN);
    i32 pad = ui_sc(z, NDB_CTX_PAD_DP, NDB_CTX_PAD_MIN);
    i32 want_w = ui_sc(z, NDB_CTX_W_DP, NDB_CTX_MIN_W);
    i32 max_w = i32_max(NDB_CTX_MIN_W, sidebar_r.w - NDB_CTX_MARGIN * 2);
    i32 pop_w = i32_min(want_w, max_w);
    i32 pop_h = row_h * NDB_CTX_COUNT + pad * 2;
    Rect pop_r = rect_clamp_in(rect_make(db->ctx_x, db->ctx_y, pop_w, pop_h), sidebar_r, NDB_CTX_MARGIN);

    b32 click_any = ui->f.allow_input &&
                    (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT] ||
                     inp->btn_pressed[OS_MBTN_MIDDLE]);
    if (click_any && !ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y)) {
        db->ctx_open = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        return;
    }

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("dir_ctx_menu"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, NDB_CTX_SHAD_LAYERS, NDB_CTX_SHAD_ALPHA);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);

    Rect inner = rect_pad(pop_r, pad);
    i32 clicked = IDX_NONE;
    for (i32 i = 0; i < NDB_CTX_COUNT; ++i) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (ui_list_row(&ui->f, rr, note_tr_cstr(app, kNdbCtxLabels[i]), STR_EMPTY, f12, 0, 1).clicked) {
            clicked = i;
        }
    }
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    if (clicked >= 0) {
        ndb_exec_ctx_action(app, db, clicked);
        app->fast_paint.valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

/* ---- Public Helpers & Testable Accessors ---- */

b32 note_dir_browser_reveal_active(NoteApp *app) {
    if (!app) return 0;
    const NoteTab *act = note_app_active_tab(app);
    if (!act || act->is_scratch || act->is_diff || act->is_virtual_doc || !act->path[0]) {
        note_app_set_status(app, "No active file to reveal");
        return 0;
    }
    NoteDirBrowser *db = ndb_ensure_state(app);
    if (!db) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *tdir = arena_push_raw(sc.arena, char, PATH_CAP);
    if (note_path_parent_dir(act->path, tdir, PATH_CAP)) ndb_normalize_dir(tdir);
    else tdir[0] = 0;

    if (!db->loaded || !db->root_dir[0] || !ndb_path_under_root(act->path, db->root_dir)) {
        if (tdir[0]) {
            cstr_copy_cstr(db->root_dir, PATH_CAP, tdir);
            ndb_reload_root(db);
        }
    }
    if (tdir[0]) cstr_copy_cstr(db->last_tab_dir, PATH_CAP, tdir);
    scratch_end(sc);

    b32 found = ndb_reveal_path(db, act->path, 1);
    app->fast_paint.valid = 0;
    return found;
}

b32 note_dir_browser_is_noise_name(const char *name, b32 is_dir) {
    return ndb_is_noise_entry(name, is_dir);
}

void note_dir_browser_set_show_hidden(NoteApp *app, b32 show_hidden) {
    if (!app) return;
    NoteDirBrowser *db = ndb_ensure_state(app);
    if (!db) return;
    db->show_hidden = show_hidden ? 1 : 0;
    if (db->loaded && db->root_dir[0]) ndb_reload_root(db);
}

void note_dir_browser_set_filter(NoteApp *app, Str query) {
    if (!app) return;
    NoteDirBrowser *db = ndb_ensure_state(app);
    if (!db) return;
    textbox_set(&db->filter_box, query);
    db->vis_dirty = 1;
    db->tree.scroll_row = 0;
    ndb_ensure_vis(db);
}

i32 note_dir_browser_vis_count(NoteApp *app) {
    if (!app || !app->dir_browser) return 0;
    NoteDirBrowser *db = (NoteDirBrowser *)app->dir_browser;
    ndb_ensure_vis(db);
    return db->vis_count;
}

b32 note_dir_browser_vis_name(NoteApp *app, i32 row, char *out, isize out_cap) {
    if (!app || !app->dir_browser || !out || out_cap <= 1) return 0;
    NoteDirBrowser *db = (NoteDirBrowser *)app->dir_browser;
    ndb_ensure_vis(db);
    if (row < 0 || row >= db->vis_count) return 0;
    NdbNodeH nh = db->vis_rows[row];
    if (!BASE_HANDLE_VALID_IN(nh, db->node_count)) return 0;
    cstr_copy_cstr(out, out_cap, db->nodes[nh.v].name);
    return 1;
}

const char *note_dir_browser_root_dir(const NoteApp *app) {
    if (!app || !app->dir_browser) return "";
    const NoteDirBrowser *db = (const NoteDirBrowser *)app->dir_browser;
    return db->root_dir;
}

i32 note_dir_browser_selected_row(const NoteApp *app) {
    if (!app || !app->dir_browser) return IDX_NONE;
    const NoteDirBrowser *db = (const NoteDirBrowser *)app->dir_browser;
    return db->tree.sel_row;
}

b32 note_dir_browser_op_create_file(NoteApp *app, const char *parent_dir, const char *name) {
    if (!app) return 0;
    NoteDirBrowser *db = ndb_ensure_state(app);
    return db ? ndb_op_create_file(app, db, parent_dir, name) : 0;
}

b32 note_dir_browser_op_create_folder(NoteApp *app, const char *parent_dir, const char *name) {
    if (!app) return 0;
    NoteDirBrowser *db = ndb_ensure_state(app);
    return db ? ndb_op_create_folder(app, db, parent_dir, name) : 0;
}

b32 note_dir_browser_op_rename(NoteApp *app, const char *old_path, const char *new_name) {
    if (!app) return 0;
    NoteDirBrowser *db = ndb_ensure_state(app);
    return db ? ndb_op_rename_path(app, db, old_path, new_name) : 0;
}

b32 note_dir_browser_op_delete(NoteApp *app, const char *target_path) {
    if (!app) return 0;
    NoteDirBrowser *db = ndb_ensure_state(app);
    return db ? ndb_op_delete_path(app, db, target_path) : 0;
}
