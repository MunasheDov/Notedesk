#pragma once

/*
 * app/note_sess_pin.h — Pinned / Favorited Named Sessions & OS Taskbar Sync (Pure C11).
 *
 * Included by app/note_named_sess.h.
 * Stores pinned session names in <sessions_dir>/pinned.txt (one sanitized name per line)
 * and publishes pinned sessions to the OS taskbar right-click menu (Windows Jump List
 * Tasks / Linux FreeDesktop Desktop Actions) via os_set_taskbar_actions().
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NDS_PIN_FILE_MAX      = 16384,
    NDS_TASKBAR_MAX_ITEMS = 10,
    NDS_TB_ID_CAP         = 32,
    NDS_TB_LBL_CAP        = 96,
    NDS_TB_ARGS_CAP       = 192,
    NDS_TRASH_MAX         = 8,
};

typedef struct {
    char  name[NOTE_NAMED_SESS_NAME_CAP];
    u8   *data;
    isize len;
    b32   was_pinned;
    b32   was_active;
} NoteSessTrashItem;

typedef struct {
    NoteSessTrashItem items[NDS_TRASH_MAX];
    i32               count;
} NoteSessTrash;

typedef struct {
    char s[NOTE_NAMED_SESS_NAME_CAP];
} NdsPinName;

typedef struct {
    char id[NDS_TB_ID_CAP];
    char lbl[NDS_TB_LBL_CAP];
    char args[NDS_TB_ARGS_CAP];
} NdsTbBuf;

static b32 nds_pin_make_path(const NoteApp *app, char *out_dir, isize dir_cap,
                             char *out_path, isize path_cap) {
    if (!out_path || path_cap <= 1) return 0;
    out_path[0] = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *dbuf = out_dir ? out_dir : arena_push_raw(sc.arena, char, PATH_CAP);
    isize dcap = out_dir ? dir_cap : (isize)PATH_CAP;
    if (!nds_make_dir(app, dbuf, dcap)) {
        scratch_end(sc);
        return 0;
    }
    isize n = cstr_fmt(out_path, path_cap, "%s/pinned.txt", dbuf);
    scratch_end(sc);
    if (n <= 0 || n >= path_cap) {
        out_path[0] = 0;
        return 0;
    }
    return 1;
}

static i32 nds_pin_find_idx(const NdsPinName *names, i32 count, Str target) {
    Str clean = str_trim(target);
    if (clean.len <= 0) return IDX_NONE;
    for (i32 i = 0; i < count; ++i) {
        if (str_eq_nocase(str_from_cstr(names[i].s), clean)) return i;
    }
    return IDX_NONE;
}

static i32 nds_pin_load_list(const NoteApp *app, NdsPinName *out_names, i32 cap) {
    if (!app || !out_names || cap <= 0) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *ppath = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!nds_pin_make_path(app, 0, 0, ppath, PATH_CAP)) {
        scratch_end(sc);
        return 0;
    }
    u8 *data = 0;
    isize len = 0;
    i32 count = 0;
    if (os_fs_read_file(ppath, NDS_PIN_FILE_MAX, &data, &len) && data && len > 0) {
        Str rest = str_make(data, len);
        while (rest.len > 0 && count < cap) {
            Cut lc = str_cut(rest, '\n');
            rest = lc.ok ? lc.tail : STR_EMPTY;
            Str ln = str_trim(lc.head);
            if (ln.len <= 0) continue;
            if (nds_pin_find_idx(out_names, count, ln) >= 0) continue;
            cstr_copy(out_names[count].s, NOTE_NAMED_SESS_NAME_CAP, ln);
            if (out_names[count].s[0]) count++;
        }
    }
    os_mem_free(data);
    scratch_end(sc);
    return count;
}

static b32 nds_pin_save_list(const NoteApp *app, const NdsPinName *names, i32 count) {
    if (!app) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *sdir = arena_push_raw(sc.arena, char, PATH_CAP);
    char *ppath = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!nds_pin_make_path(app, sdir, PATH_CAP, ppath, PATH_CAP)) {
        scratch_end(sc);
        return 0;
    }
    if (count <= 0) {
        (void)os_fs_remove(ppath);
        scratch_end(sc);
        return 1;
    }
    char *buf = arena_push_raw(sc.arena, char, NDS_PIN_FILE_MAX);
    StrBuf sb = sb_from_buf(buf, NDS_PIN_FILE_MAX);
    for (i32 i = 0; i < count; ++i) {
        if (!names[i].s[0]) continue;
        sb_cstr(&sb, names[i].s);
        sb_char(&sb, '\n');
    }
    os_fs_mkdir_p(sdir);
    b32 ok = (sb.len > 0 && sb.len + 1 < sb.cap &&
              os_fs_write_file_atomic(ppath, (const u8 *)sb.buf, sb.len)) ? 1 : 0;
    scratch_end(sc);
    return ok;
}

static b32 nds_pin_is_pinned(const NoteApp *app, Str name) {
    Str clean = str_trim(name);
    if (!app || clean.len <= 0) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    NdsPinName *pins = arena_push(sc.arena, NdsPinName, NOTE_NAMED_SESS_MAX_LIST);
    i32 cnt = nds_pin_load_list(app, pins, NOTE_NAMED_SESS_MAX_LIST);
    b32 found = (nds_pin_find_idx(pins, cnt, clean) >= 0) ? 1 : 0;
    scratch_end(sc);
    return found;
}

static b32 nds_pin_remove_name(const NoteApp *app, Str name) {
    Str clean = str_trim(name);
    if (!app || clean.len <= 0) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    NdsPinName *pins = arena_push(sc.arena, NdsPinName, NOTE_NAMED_SESS_MAX_LIST);
    i32 cnt = nds_pin_load_list(app, pins, NOTE_NAMED_SESS_MAX_LIST);
    i32 idx = nds_pin_find_idx(pins, cnt, clean);
    b32 removed = 0;
    if (idx >= 0) {
        for (i32 i = idx + 1; i < cnt; ++i) {
            pins[i - 1] = pins[i];
        }
        cnt--;
        (void)nds_pin_save_list(app, pins, cnt);
        removed = 1;
    }
    scratch_end(sc);
    return removed;
}

static void nds_format_session_cli_arg(const char *sess_name, char *out, isize cap) {
    if (!out || cap <= 1) return;
    StrBuf sb = sb_from_buf(out, cap);
    sb_cstr(&sb, "--session \"");
    for (const char *p = sess_name ? sess_name : ""; *p; ++p) {
        char c = *p;
        if (c == '"' || c == '\\') sb_char(&sb, '\\');
        if (c != '\r' && c != '\n') sb_char(&sb, c);
    }
    sb_char(&sb, '"');
}

void note_named_sess_sync_taskbar(const NoteApp *app) {
    if (!app) return;
    ArenaTemp sc = scratch_begin(0, 0);
    NoteNamedSessInfo *list = arena_push(sc.arena, NoteNamedSessInfo, NOTE_NAMED_SESS_MAX_LIST);
    i32 total = note_named_sess_list(app, list, NOTE_NAMED_SESS_MAX_LIST);

    OS_TaskbarAction *acts = arena_push(sc.arena, OS_TaskbarAction, NDS_TASKBAR_MAX_ITEMS);
    NdsTbBuf *bufs = arena_push(sc.arena, NdsTbBuf, NDS_TASKBAR_MAX_ITEMS);

    i32 n = 0;
    for (i32 i = 0; i < total && n < (i32)NDS_TASKBAR_MAX_ITEMS; ++i) {
        if (!list[i].pinned || !list[i].name[0]) continue;
        (void)cstr_fmt(bufs[n].id, NDS_TB_ID_CAP, "sess_%d", n);
        (void)cstr_fmt(bufs[n].lbl, NDS_TB_LBL_CAP, "Session: %s", list[i].name);
        nds_format_session_cli_arg(list[i].name, bufs[n].args, NDS_TB_ARGS_CAP);
        acts[n].id = bufs[n].id;
        acts[n].label = bufs[n].lbl;
        acts[n].args = bufs[n].args;
        n++;
    }

    char *exe = arena_push_raw(sc.arena, char, PATH_CAP);
    exe[0] = 0;
    (void)os_get_exe_path(exe, PATH_CAP);
    (void)os_set_taskbar_actions("NoteDesk", exe, "Pinned Sessions", acts, n);
    scratch_end(sc);
}

b32 note_named_sess_toggle_pin(NoteApp *app, Str name) {
    if (!app) return 0;
    Str clean = str_trim(name);
    if (clean.len <= 0) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    NdsPinName *pins = arena_push(sc.arena, NdsPinName, NOTE_NAMED_SESS_MAX_LIST);
    i32 cnt = nds_pin_load_list(app, pins, NOTE_NAMED_SESS_MAX_LIST);
    i32 idx = nds_pin_find_idx(pins, cnt, clean);
    b32 now_pinned = 0;

    if (idx >= 0) {
        for (i32 i = idx + 1; i < cnt; ++i) {
            pins[i - 1] = pins[i];
        }
        cnt--;
        now_pinned = 0;
    } else if (cnt < (i32)NOTE_NAMED_SESS_MAX_LIST) {
        cstr_copy(pins[cnt].s, NOTE_NAMED_SESS_NAME_CAP, clean);
        cnt++;
        now_pinned = 1;
    } else {
        scratch_end(sc);
        return 0;
    }

    b32 ok = nds_pin_save_list(app, pins, cnt);
    if (ok) {
        note_app_set_status_fmt(app, now_pinned ? "Pinned session '%.*s'" : "Unpinned session '%.*s'",
                                (i32)clean.len, clean.cdata);
        note_named_sess_sync_taskbar(app);
    }
    scratch_end(sc);
    return ok;
}

static NoteSessTrash *nds_trash_ensure(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    if (!v3->sess_trash) {
        v3->sess_trash = os_mem_calloc(1u, sizeof(NoteSessTrash));
    }
    return (NoteSessTrash *)v3->sess_trash;
}

static const NoteSessTrash *nds_trash_get(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    return v3 ? (const NoteSessTrash *)v3->sess_trash : 0;
}

static void nds_trash_push(NoteApp *app, Str name, u8 *raw, isize len,
                           b32 was_pinned, b32 was_active) {
    if (!app || !raw || len <= 0) {
        os_mem_free(raw);
        return;
    }
    NoteSessTrash *tr = nds_trash_ensure(app);
    if (!tr) {
        os_mem_free(raw);
        return;
    }
    if (tr->count >= (i32)NDS_TRASH_MAX) {
        os_mem_free(tr->items[0].data);
        for (i32 i = 1; i < tr->count; ++i) tr->items[i - 1] = tr->items[i];
        tr->count--;
    }
    NoteSessTrashItem *slot = &tr->items[tr->count++];
    mem_zero(slot, sizeof(*slot));
    cstr_copy(slot->name, (isize)sizeof(slot->name), str_trim(name));
    slot->data = raw;
    slot->len = len;
    slot->was_pinned = was_pinned ? 1 : 0;
    slot->was_active = was_active ? 1 : 0;
}

static void nds_trash_evict_name(NoteApp *app, Str name) {
    Str clean = str_trim(name);
    if (!app || clean.len <= 0) return;
    NoteAppV3State *v3 = (NoteAppV3State *)note_app_v3_get(app);
    NoteSessTrash *tr = v3 ? (NoteSessTrash *)v3->sess_trash : 0;
    if (!tr || tr->count <= 0) return;
    i32 w = 0;
    for (i32 i = 0; i < tr->count; ++i) {
        if (str_eq_nocase(str_from_cstr(tr->items[i].name), clean)) {
            os_mem_free(tr->items[i].data);
            tr->items[i].data = 0;
        } else {
            if (w != i) tr->items[w] = tr->items[i];
            w++;
        }
    }
    for (i32 i = w; i < tr->count; ++i) {
        mem_zero(&tr->items[i], sizeof(tr->items[i]));
    }
    tr->count = w;
}

b32 note_named_sess_can_undo_delete(const NoteApp *app, char *out_name, isize cap) {
    if (out_name && cap > 0) out_name[0] = 0;
    const NoteSessTrash *tr = nds_trash_get(app);
    if (!tr || tr->count <= 0) return 0;
    const NoteSessTrashItem *top = &tr->items[tr->count - 1];
    if (out_name && cap > 1) cstr_copy_cstr(out_name, cap, top->name);
    return 1;
}

b32 note_named_sess_undo_delete(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    NoteSessTrash *tr = v3 ? (NoteSessTrash *)v3->sess_trash : 0;
    if (!tr || tr->count <= 0) return 0;

    NoteSessTrashItem item = tr->items[tr->count - 1];
    tr->count--;
    mem_zero(&tr->items[tr->count], sizeof(tr->items[tr->count]));

    ArenaTemp sc = scratch_begin(0, 0);
    char *sdir = arena_push_raw(sc.arena, char, PATH_CAP);
    char *fpath = arena_push_raw(sc.arena, char, PATH_CAP);
    b32 ok = 0;
    if (item.data && item.len > 0 &&
        nds_make_file_path(app, str_from_cstr(item.name), sdir, PATH_CAP, fpath, PATH_CAP)) {
        if (os_fs_mtime_sec(fpath) > 0) {
            os_mem_free(item.data);
            note_app_set_status_fmt(app, "Cannot restore '%s': a newer session with that name exists",
                                    item.name);
            scratch_end(sc);
            return 0;
        }
        os_fs_mkdir_p(sdir);
        ok = os_fs_write_file_atomic(fpath, item.data, item.len);
    }
    os_mem_free(item.data);

    if (ok) {
        if (item.was_pinned && !nds_pin_is_pinned(app, str_from_cstr(item.name))) {
            NdsPinName *pins = arena_push(sc.arena, NdsPinName, NOTE_NAMED_SESS_MAX_LIST);
            i32 cnt = nds_pin_load_list(app, pins, NOTE_NAMED_SESS_MAX_LIST);
            if (cnt < (i32)NOTE_NAMED_SESS_MAX_LIST) {
                cstr_copy_cstr(pins[cnt].s, NOTE_NAMED_SESS_NAME_CAP, item.name);
                cnt++;
                (void)nds_pin_save_list(app, pins, cnt);
            }
            note_named_sess_sync_taskbar(app);
        }
        if (item.was_active && !app->active_session_name[0]) {
            cstr_copy_cstr(app->active_session_name, (isize)sizeof(app->active_session_name), item.name);
        }
        if (v3) v3->sessions_ui_dirty = 1;
        note_app_set_status_fmt(app, "Restored session '%s'", item.name);
    }
    scratch_end(sc);
    return ok;
}

void note_named_sess_trash_clear(NoteApp *app) {
    NoteAppV3State *v3 = (NoteAppV3State *)note_app_v3_get(app);
    NoteSessTrash *tr = v3 ? (NoteSessTrash *)v3->sess_trash : 0;
    if (!tr) return;
    for (i32 i = 0; i < tr->count; ++i) {
        os_mem_free(tr->items[i].data);
        tr->items[i].data = 0;
    }
    tr->count = 0;
}

void note_named_sess_trash_free(NoteApp *app) {
    NoteAppV3State *v3 = (NoteAppV3State *)note_app_v3_get(app);
    if (!v3 || !v3->sess_trash) return;
    note_named_sess_trash_clear(app);
    os_mem_free(v3->sess_trash);
    v3->sess_trash = 0;
}
