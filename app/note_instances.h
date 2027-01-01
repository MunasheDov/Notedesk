#pragma once

/*
 * app/note_instances.h — Multi-Instance Registry & Post-Update Sibling Relauncher (Pure C11).
 *
 * Registers every live GUI NoteDesk window in `<cache_dir>/instances/inst_<pid>.ini`,
 * prunes stale entries, coordinates graceful sibling shutdown (`SAVE_AND_QUIT_FOR_UPDATE`)
 * across self-updates, and relaunches all sibling windows via `<cache_dir>/update_relaunch.txt`.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_types.h"

enum {
    NOTE_INST_MAX_ENTRIES     = 64,
    NOTE_INST_MAX_SIBLINGS    = 16,
    NOTE_INST_MAX_FILES       = 32,
    NOTE_INST_INI_MAX         = 32768,
    NOTE_INST_RELAUNCH_MAX    = 131072,
    NOTE_INST_SUN_SAFE_MAX    = 100,
    NOTE_INST_STALE_AGE_SEC   = 86400,
    NOTE_INST_FILE_PFX_LEN    = 5,
    NOTE_INST_WIN_PFX_LEN     = 4,
    NOTE_INST_WIN_FIELDS      = 6,
    NOTE_INST_WIN_IDX_W       = 2,
    NOTE_INST_WIN_IDX_H       = 3,
    NOTE_INST_WIN_IDX_POS     = 4,
    NOTE_INST_WIN_IDX_MAX     = 5,
    NOTE_INST_WIN_ARG_CAP     = 48,
    NOTE_INST_RELAUNCH_EXTRA  = 4,
    NOTE_INST_RELAUNCH_PFX    = 23,
    NOTE_INST_PROC_BUF_CAP    = 64,
};

typedef struct {
    u32                pid;
    b32                is_primary;
    b32                has_win;
    OS_WindowPlacement win;
    char               ini_path[PATH_CAP];
    char               ipc_ep[PATH_CAP];
    char               files[NOTE_INST_MAX_FILES][PATH_CAP];
    i32                file_count;
} NoteInstRecord;

static inline b32 note_instances_parse_win_line(Str ln, OS_WindowPlacement *out) {
    if (!out || !str_starts_with(ln, STR("WIN ")) || ln.len <= NOTE_INST_WIN_PFX_LEN) return 0;
    Str rem = str_trim(str_slice(ln, NOTE_INST_WIN_PFX_LEN, ln.len));
    i64 vals[NOTE_INST_WIN_FIELDS] = {0};
    for (i32 fi = 0; fi < NOTE_INST_WIN_FIELDS; ++fi) {
        rem = str_trim(rem);
        if (rem.len <= 0) return 0;
        Cut tok = str_cut(rem, ' ');
        Str part = tok.ok ? tok.head : rem;
        rem = tok.ok ? tok.tail : STR_EMPTY;
        if (!str_parse_i64(part, &vals[fi])) return 0;
    }
    out->x = (i32)vals[0];
    out->y = (i32)vals[1];
    out->w = (i32)vals[NOTE_INST_WIN_IDX_W];
    out->h = (i32)vals[NOTE_INST_WIN_IDX_H];
    out->has_pos = (vals[NOTE_INST_WIN_IDX_POS] != 0) ? 1 : 0;
    out->maximized = (vals[NOTE_INST_WIN_IDX_MAX] != 0) ? 1 : 0;
    return 1;
}

static inline b32 note_instances_dir(const char *cache_dir, char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    isize n = (cache_dir && cache_dir[0])
                  ? cstr_fmt(out, cap, "%s/instances", cache_dir)
                  : cstr_copy_cstr(out, cap, "instances");
    if (n <= 0 || n >= cap) {
        out[0] = 0;
        return 0;
    }
    return 1;
}

static inline b32 note_instances_self_ini_path(const char *cache_dir, u32 pid, char *out, isize cap) {
    if (!out || cap <= 0 || pid == 0u) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    b32 ok = 0;
    if (note_instances_dir(cache_dir, dir, PATH_CAP)) {
        isize n = cstr_fmt(out, cap, "%s/inst_%u.ini", dir, pid);
        ok = (n > 0 && n < cap) ? 1 : 0;
    }
    if (!ok) out[0] = 0;
    scratch_end(sc);
    return ok;
}

static inline b32 note_instances_self_ipc_endpoint(const char *cache_dir, u32 pid, char *out, isize cap) {
    if (!out || cap <= 0 || pid == 0u) return 0;
    out[0] = 0;
#ifdef _WIN32
    (void)cache_dir;
    isize n = cstr_fmt(out, cap, "\\\\.\\pipe\\notedesk_inst_%u", pid);
    return (n > 0 && n < cap) ? 1 : 0;
#else
    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    b32 ok = 0;
    if (note_instances_dir(cache_dir, dir, PATH_CAP)) {
        os_fs_mkdir_p(dir);
        isize n = cstr_fmt(out, cap, "%s/ipc_%u.sock", dir, pid);
        if (n > 0 && n < (isize)NOTE_INST_SUN_SAFE_MAX && n < cap) ok = 1;
    }
    scratch_end(sc);
    if (!ok) {
        isize n = cstr_fmt(out, cap, "/tmp/notedesk_inst_%u.sock", pid);
        ok = (n > 0 && n < (isize)NOTE_INST_SUN_SAFE_MAX && n < cap) ? 1 : 0;
    }
    if (!ok) out[0] = 0;
    return ok;
#endif
}

static inline b32 note_instances_relaunch_path(const char *cache_dir, char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    isize n = (cache_dir && cache_dir[0])
                  ? cstr_fmt(out, cap, "%s/update_relaunch.txt", cache_dir)
                  : cstr_copy_cstr(out, cap, "update_relaunch.txt");
    if (n <= 0 || n >= cap) {
        out[0] = 0;
        return 0;
    }
    return 1;
}

static inline b32 note_instances_has_relaunch(const char *cache_dir) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *path = arena_push(sc.arena, char, PATH_CAP);
    i64 sz = 0;
    b32 is_dir = 0;
    b32 exists = (note_instances_relaunch_path(cache_dir, path, PATH_CAP) &&
                  os_fs_stat(path, &sz, 0, &is_dir) && !is_dir && sz > 0) ? 1 : 0;
    scratch_end(sc);
    return exists;
}

static inline b32 note_instances_pid_alive(u32 pid, const char *ipc_ep, i64 mtime_sec) {
    (void)ipc_ep;
    (void)mtime_sec;
    if (pid == 0u) return 0;
    return os_pid_alive(pid);
}

static inline void note_instances_parse_ini(Str raw, const char *ini_path, NoteInstRecord *out) {
    if (!out) return;
    mem_zero(out, sizeof(*out));
    if (ini_path) cstr_copy_cstr(out->ini_path, PATH_CAP, ini_path);
    Str rem = raw;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str line = str_trim(ln.head);
        if (line.len <= 0 || line.data[0] == '#' || line.data[0] == ';') continue;
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        Str k = str_trim(kv.head);
        Str v = str_trim(kv.tail);
        i64 iv = 0;
        if (str_eq_nocase(k, STR("pid")) && str_parse_i64(v, &iv) && iv > 0) {
            out->pid = (u32)iv;
        } else if (str_eq_nocase(k, STR("ipc"))) {
            cstr_copy(out->ipc_ep, PATH_CAP, v);
        } else if (str_eq_nocase(k, STR("primary")) && str_parse_i64(v, &iv)) {
            out->is_primary = (iv != 0) ? 1 : 0;
        } else if (str_eq_nocase(k, STR("file")) && v.len > 0 && out->file_count < NOTE_INST_MAX_FILES) {
            cstr_copy(out->files[out->file_count++], PATH_CAP, v);
        }
    }
}

static inline void note_instances_remove_stale_entry(const char *ini_path, const char *ipc_ep) {
    if (ini_path && ini_path[0]) (void)os_fs_remove(ini_path);
#ifndef _WIN32
    if (ipc_ep && ipc_ep[0]) {
        Str ep = str_from_cstr(ipc_ep);
        if (str_ends_with(ep, STR(".sock")) && str_find(ep, STR("ipc_")) >= 0) {
            (void)os_fs_remove(ipc_ep);
        }
    }
#else
    (void)ipc_ep;
#endif
}

static inline b32 note_instances_read_entry(const char *dir, const OS_DirEntry *ent,
                                            u32 self_pid, char *fpath, NoteInstRecord *rec) {
    if (!dir || !ent || ent->is_dir) return 0;
    Str nm = str_from_cstr(ent->name);
    if (!str_starts_with(nm, STR("inst_")) || !str_ends_with(nm, STR(".ini"))) return 0;
    isize fn = cstr_fmt(fpath, PATH_CAP, "%s/%s", dir, ent->name);
    if (fn <= 0 || fn >= PATH_CAP) return 0;
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(fpath, NOTE_INST_INI_MAX, &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        (void)os_fs_remove(fpath);
        return 0;
    }
    note_instances_parse_ini(str_make(data, len), fpath, rec);
    os_mem_free(data);
    if (rec->pid == 0u || rec->pid == self_pid) return 0;
    if (!note_instances_pid_alive(rec->pid, rec->ipc_ep, ent->mtime_sec)) {
        note_instances_remove_stale_entry(fpath, rec->ipc_ep);
        return 0;
    }
    return 1;
}

static inline void note_instances_prune_stale(const char *cache_dir) {
    if (!cache_dir || !cache_dir[0]) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    if (!note_instances_dir(cache_dir, dir, PATH_CAP)) {
        scratch_end(sc);
        return;
    }
    OS_DirEntry *ents = arena_push(sc.arena, OS_DirEntry, NOTE_INST_MAX_ENTRIES);
    isize n = os_fs_list_dir(dir, ents, NOTE_INST_MAX_ENTRIES);
    char *fpath = arena_push(sc.arena, char, PATH_CAP);
    NoteInstRecord *rec = arena_new(sc.arena, NoteInstRecord);
    u32 self_pid = os_get_pid();
    for (isize i = 0; i < n; ++i) {
        (void)note_instances_read_entry(dir, &ents[i], self_pid, fpath, rec);
    }
    scratch_end(sc);
}

static inline void note_instances_write_self(const NoteApp *app, const char *ipc_ep) {
    if (!app || !app->cache_dir[0]) return;
    u32 pid = os_get_pid();
    if (pid == 0u) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    char *ini_path = arena_push(sc.arena, char, PATH_CAP);
    char *buf = arena_push_raw(sc.arena, char, NOTE_INST_INI_MAX);
    if (note_instances_dir(app->cache_dir, dir, PATH_CAP)) {
        os_fs_mkdir_p(dir);
    }
    if (note_instances_self_ini_path(app->cache_dir, pid, ini_path, PATH_CAP)) {
        const char *ep = (ipc_ep && ipc_ep[0])
                             ? ipc_ep
                             : (app->agent_ipc_active ? app->agent_ipc.endpoint : "");
        StrBuf sb = sb_from_buf(buf, NOTE_INST_INI_MAX);
        sb_fmt(&sb, "pid=%u\nipc=%s\nprimary=%d\n",
               pid, ep, app->is_secondary_instance ? 0 : 1);
        for (i32 i = 0; app->tabs && i < app->tab_count && i < NOTE_INST_MAX_FILES; ++i) {
            const NoteTab *t = &app->tabs[i];
            if (!t->is_diff && !t->is_scratch && t->path[0]) {
                sb_fmt(&sb, "file=%s\n", t->path);
            }
        }
        if (sb.len > 0 && sb.len + 1 < sb.cap) {
            (void)os_fs_write_file_atomic(ini_path, sb.buf, sb.len);
        }
    }
    scratch_end(sc);
}

static inline void note_instances_register(const NoteApp *app, const char *ipc_ep) {
    if (!app || !app->cache_dir[0]) return;
    note_instances_prune_stale(app->cache_dir);
    note_instances_write_self(app, ipc_ep);
}

static inline void note_instances_unregister(const NoteApp *app) {
    if (!app || !app->cache_dir[0]) return;
    u32 pid = os_get_pid();
    if (pid == 0u) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *ini_path = arena_push(sc.arena, char, PATH_CAP);
    if (note_instances_self_ini_path(app->cache_dir, pid, ini_path, PATH_CAP)) {
        (void)os_fs_remove(ini_path);
    }
#ifndef _WIN32
    char *sock_path = arena_push(sc.arena, char, PATH_CAP);
    if (note_instances_self_ipc_endpoint(app->cache_dir, pid, sock_path, PATH_CAP)) {
        (void)os_fs_remove(sock_path);
    }
#endif
    scratch_end(sc);
}

static inline b32 note_instances_is_update_quit_req(Str req) {
    Str t = str_trim(req);
    Str kw = STR("SAVE_AND_QUIT_FOR_UPDATE");
    if (t.len < kw.len || !str_starts_with_nocase(t, kw)) return 0;
    if (t.len == kw.len) return 1;
    u8 nx = t.data[kw.len];
    return (nx == '\n' || nx == '\r' || nx == ' ' || nx == '\t' || nx == ';') ? 1 : 0;
}

static inline void note_instances_format_quit_reply(const NoteApp *app, StrBuf *out) {
    if (!out) return;
    sb_cstr(out, "OK SAVE_AND_QUIT_FOR_UPDATE\n");
    OS_WindowPlacement wp = {0};
    if (os_window_get_placement(&wp)) {
        sb_fmt(out, "WIN %d %d %d %d %d %d\n",
               wp.x, wp.y, wp.w, wp.h, wp.has_pos ? 1 : 0, wp.maximized ? 1 : 0);
    }
    for (i32 i = 0; app && app->tabs && i < app->tab_count && i < NOTE_INST_MAX_FILES; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!t->is_diff && !t->is_scratch && t->path[0]) {
            sb_fmt(out, "FILE %s\n", t->path);
        }
    }
    sb_cstr(out, "END\n");
}

static inline i32 note_instances_prepare_update_restart(NoteApp *app, char *out_sibling_files[],
                                                        isize max_files, isize *out_file_count) {
    if (out_file_count) *out_file_count = 0;
    if (!app || !app->cache_dir[0]) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    char *rpath = arena_push(sc.arena, char, PATH_CAP);
    if (!note_instances_dir(app->cache_dir, dir, PATH_CAP) ||
        !note_instances_relaunch_path(app->cache_dir, rpath, PATH_CAP)) {
        scratch_end(sc);
        return 0;
    }

    OS_DirEntry *ents = arena_push(sc.arena, OS_DirEntry, NOTE_INST_MAX_ENTRIES);
    isize n = os_fs_list_dir(dir, ents, NOTE_INST_MAX_ENTRIES);
    char *fpath = arena_push(sc.arena, char, PATH_CAP);
    NoteInstRecord *rec = arena_new(sc.arena, NoteInstRecord);
    char *mbuf = (char *)os_mem_alloc((usize)NOTE_INST_RELAUNCH_MAX);
    if (!mbuf) {
        scratch_end(sc);
        return 0;
    }
    StrBuf msb = sb_from_buf(mbuf, NOTE_INST_RELAUNCH_MAX);
    u32 self_pid = os_get_pid();
    i32 sib_count = 0;
    isize out_fidx = 0;

    for (isize i = 0; i < n && sib_count < NOTE_INST_MAX_SIBLINGS; ++i) {
        if (!note_instances_read_entry(dir, &ents[i], self_pid, fpath, rec)) continue;

        /* Never connect to our own active IPC endpoint (prevents self-deadlock on Windows/Linux). */
        b32 is_self_ep = (app->agent_ipc_active && app->agent_ipc.endpoint[0] && rec->ipc_ep[0] &&
                          str_eq_nocase(str_from_cstr(rec->ipc_ep),
                                        str_from_cstr(app->agent_ipc.endpoint))) ? 1 : 0;
        b32 acked = 0;
        if (rec->ipc_ep[0] && !is_self_ep) {
            Str req = STR("SAVE_AND_QUIT_FOR_UPDATE\nEND\n");
            u8 *resp = 0;
            isize resp_len = 0;
            if (os_ipc_connect_send(rec->ipc_ep, req.data, req.len, &resp, &resp_len) &&
                resp && resp_len > 0) {
                Str rstr = str_make(resp, resp_len);
                if (str_find(rstr, STR("OK SAVE_AND_QUIT_FOR_UPDATE")) >= 0) {
                    acked = 1;
                    rec->file_count = 0;
                    rec->has_win = 0;
                    mem_zero(&rec->win, sizeof(rec->win));
                    Str rem = rstr;
                    while (rem.len > 0) {
                        Cut lc = str_cut(rem, '\n');
                        rem = lc.ok ? lc.tail : STR_EMPTY;
                        Str ln = str_trim(lc.head);
                        if (str_starts_with(ln, STR("WIN "))) {
                            if (note_instances_parse_win_line(ln, &rec->win)) rec->has_win = 1;
                        } else if (str_starts_with(ln, STR("FILE ")) &&
                                   ln.len > NOTE_INST_FILE_PFX_LEN &&
                                   rec->file_count < NOTE_INST_MAX_FILES) {
                            Str fp = str_trim(str_slice(ln, NOTE_INST_FILE_PFX_LEN, ln.len));
                            if (fp.len > 0) cstr_copy(rec->files[rec->file_count++], PATH_CAP, fp);
                        }
                    }
                }
            }
            os_mem_free(resp);
        }
        if (!acked) {
            if (!note_instances_pid_alive(rec->pid, rec->ipc_ep, ents[i].mtime_sec)) {
                note_instances_remove_stale_entry(fpath, rec->ipc_ep);
            }
            continue;
        }

        note_instances_remove_stale_entry(fpath, rec->ipc_ep);
        sb_cstr(&msb, "INSTANCE\n");
        if (rec->has_win) {
            sb_fmt(&msb, "WIN %d %d %d %d %d %d\n",
                   rec->win.x, rec->win.y, rec->win.w, rec->win.h,
                   rec->win.has_pos ? 1 : 0, rec->win.maximized ? 1 : 0);
        }
        for (i32 fi = 0; fi < rec->file_count; ++fi) {
            sb_fmt(&msb, "FILE %s\n", rec->files[fi]);
            if (out_sibling_files && out_fidx < max_files && out_sibling_files[out_fidx]) {
                cstr_copy_cstr(out_sibling_files[out_fidx], PATH_CAP, rec->files[fi]);
                out_fidx++;
            }
        }
        sb_cstr(&msb, "END_INSTANCE\n");
        sib_count++;
    }

    if (sib_count > 0 && msb.len > 0) {
        (void)os_fs_write_file_atomic(rpath, msb.buf, msb.len);
    }
    if (out_file_count) *out_file_count = out_fidx;
    os_mem_free(mbuf);
    scratch_end(sc);
    return sib_count;
}

static inline i32 note_instances_relaunch_siblings(NoteApp *app, const char *new_exe_path,
                                                   const char *manifest_override) {
    if (!app) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *mpath = arena_push(sc.arena, char, PATH_CAP);
    if (manifest_override && manifest_override[0]) {
        cstr_copy_cstr(mpath, PATH_CAP, manifest_override);
    } else if (!note_instances_relaunch_path(app->cache_dir, mpath, PATH_CAP)) {
        scratch_end(sc);
        return 0;
    }

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(mpath, NOTE_INST_RELAUNCH_MAX, &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        scratch_end(sc);
        return 0;
    }
    (void)os_fs_remove(mpath);

    char *exe = arena_push(sc.arena, char, PATH_CAP);
    if (new_exe_path && new_exe_path[0]) {
        cstr_copy_cstr(exe, PATH_CAP, new_exe_path);
    } else if (!os_get_exe_path(exe, PATH_CAP) || !exe[0]) {
        os_mem_free(data);
        scratch_end(sc);
        return 0;
    }

    isize argv_cap = (isize)NOTE_INST_MAX_FILES + (isize)NOTE_INST_RELAUNCH_EXTRA;
    const char **argv = arena_push(sc.arena, const char *, NOTE_INST_MAX_FILES);
    const char **spawn_argv = arena_push(sc.arena, const char *, argv_cap);
    isize argc = 0;
    b32 in_inst = 0;
    b32 has_win = 0;
    OS_WindowPlacement inst_wp = {0};
    i32 spawned = 0;
    Str rem = str_make(data, len);
    while (rem.len > 0 && spawned < NOTE_INST_MAX_SIBLINGS) {
        Cut lc = str_cut(rem, '\n');
        rem = lc.ok ? lc.tail : STR_EMPTY;
        Str ln = str_trim(lc.head);
        if (ln.len <= 0) continue;
        if (str_eq(ln, STR("INSTANCE"))) {
            in_inst = 1;
            argc = 0;
            has_win = 0;
            mem_zero(&inst_wp, sizeof(inst_wp));
        } else if (str_eq(ln, STR("END_INSTANCE"))) {
            if (in_inst) {
                isize spawn_argc = 0;
                spawn_argv[spawn_argc++] = "--new-window";
                if (has_win) {
                    if (inst_wp.has_pos) {
                        char *pa = arena_push(sc.arena, char, NOTE_INST_WIN_ARG_CAP);
                        cstr_fmt(pa, NOTE_INST_WIN_ARG_CAP, "--pos=%d,%d", inst_wp.x, inst_wp.y);
                        spawn_argv[spawn_argc++] = pa;
                    }
                    if (inst_wp.w > 0 && inst_wp.h > 0) {
                        char *sa = arena_push(sc.arena, char, NOTE_INST_WIN_ARG_CAP);
                        cstr_fmt(sa, NOTE_INST_WIN_ARG_CAP, "--size=%d,%d", inst_wp.w, inst_wp.h);
                        spawn_argv[spawn_argc++] = sa;
                    }
                    if (inst_wp.maximized) spawn_argv[spawn_argc++] = "--maximized";
                }
                for (isize ai = 0; ai < argc && spawn_argc < argv_cap; ++ai) {
                    spawn_argv[spawn_argc++] = argv[ai];
                }
                if (os_spawn_detached(exe, spawn_argc > 0 ? spawn_argv : 0, spawn_argc)) spawned++;
                in_inst = 0;
                argc = 0;
                has_win = 0;
            }
        } else if (in_inst && str_starts_with(ln, STR("WIN "))) {
            if (note_instances_parse_win_line(ln, &inst_wp)) has_win = 1;
        } else if (in_inst && str_starts_with(ln, STR("FILE ")) &&
                   ln.len > NOTE_INST_FILE_PFX_LEN && argc < NOTE_INST_MAX_FILES) {
            Str fp = str_trim(str_slice(ln, NOTE_INST_FILE_PFX_LEN, ln.len));
            if (fp.len > 0) argv[argc++] = str_to_cstr(sc.arena, fp);
        }
    }

    os_mem_free(data);
    scratch_end(sc);
    return spawned;
}
