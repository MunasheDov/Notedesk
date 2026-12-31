#pragma once

/*
 * app/note_updater_guard.h — Boot Healthcheck, Crash-Loop Rollback, Quarantine & Auto-Check Guard.
 * Pure C11, zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_jobs.h"

enum {
    NOTE_UPD_MAX_ATTEMPTS   = 2,
    NOTE_UPD_AUTO_CHECK_SEC = 21600,
    NOTE_UPD_INI_MAX_BYTES  = 16384,
    NOTE_UPD_INI_OUT_CAP    = 4096,
    NOTE_UPD_NOTICE_MAX     = 256,
    NOTE_UPD_BACKUP_MAX_MB  = 32,
    NOTE_UPD_DEC_BASE       = 10,
};

static const f64 NOTE_UPD_AUTO_DELAY_SEC = 3.0;

typedef struct {
    u64  last_seen_seq;
    char quarantined_version[UPD_VER_CAP];
    i64  last_check_unix;
} NoteUpdState;

typedef struct {
    char target_version[UPD_VER_CAP];
    char prev_version[UPD_VER_CAP];
    i32  attempts;
    b32  restore_primary;
    char backup_path[PATH_CAP];
} NoteUpdPending;

static inline b32 note_upd_guard_join(const char *cache_dir, const char *name, char *out, isize cap) {
    if (!out || cap <= 0 || !name || !name[0]) return 0;
    out[0] = 0;
    isize n = (cache_dir && cache_dir[0])
                  ? cstr_fmt(out, cap, "%s/%s", cache_dir, name)
                  : cstr_copy_cstr(out, cap, name);
    if (n <= 0 || n >= cap) {
        out[0] = 0;
        return 0;
    }
    return 1;
}

static inline b32 note_upd_file_exists(const char *path) {
    if (!path || !path[0]) return 0;
    i64 sz = 0;
    b32 is_dir = 0;
    return (os_fs_stat(path, &sz, 0, &is_dir) && !is_dir && sz > 0) ? 1 : 0;
}

static inline b32 note_upd_parse_u64(Str s, u64 *out) {
    Str t = str_trim(s);
    if (t.len <= 0) return 0;
    u64 val = 0;
    for (isize i = 0; i < t.len; ++i) {
        u8 ch = t.data[i];
        if (!ascii_is_digit(ch)) return 0;
        u64 digit = (u64)(ch - '0');
        if (val > (~(u64)0 - digit) / (u64)NOTE_UPD_DEC_BASE) return 0;
        val = val * (u64)NOTE_UPD_DEC_BASE + digit;
    }
    if (out) *out = val;
    return 1;
}

static inline void note_upd_state_load(const char *cache_dir, NoteUpdState *out) {
    if (!out) return;
    mem_zero(out, sizeof(*out));
    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    u8 *data = 0;
    isize len = 0;
    if (note_upd_guard_join(cache_dir, "update_state.ini", path, PATH_CAP) &&
        os_fs_read_file(path, NOTE_UPD_INI_MAX_BYTES, &data, &len) && data && len > 0) {
        Str rem = str_make(data, len);
        while (rem.len > 0) {
            Cut ln = str_cut(rem, '\n');
            rem = ln.ok ? ln.tail : STR_EMPTY;
            Str line = str_trim(ln.head);
            if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
            Cut kv = str_cut(line, '=');
            if (!kv.ok) continue;
            Str key = str_trim(kv.head);
            Str val = str_trim(kv.tail);
            u64 uv = 0;
            i64 iv = 0;
            if (str_eq_nocase(key, STR("last_seen_seq")) && note_upd_parse_u64(val, &uv)) {
                out->last_seen_seq = uv;
            } else if (str_eq_nocase(key, STR("quarantined_version"))) {
                cstr_copy(out->quarantined_version, (isize)sizeof(out->quarantined_version), val);
            } else if (str_eq_nocase(key, STR("last_check_unix")) && str_parse_i64(val, &iv) && iv >= 0) {
                out->last_check_unix = iv;
            }
        }
    }
    os_mem_free(data);
    scratch_end(scratch);
}

static inline b32 note_upd_state_save(const char *cache_dir, const NoteUpdState *st) {
    if (!st) return 0;
    if (cache_dir && cache_dir[0]) os_fs_mkdir_p(cache_dir);
    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    char *buf = arena_push_raw(scratch.arena, char, NOTE_UPD_INI_OUT_CAP);
    b32 ok = 0;
    if (note_upd_guard_join(cache_dir, "update_state.ini", path, PATH_CAP)) {
        StrBuf sb = sb_from_buf(buf, NOTE_UPD_INI_OUT_CAP);
        sb_fmt(&sb, "last_seen_seq = %llu\n", st->last_seen_seq);
        if (st->quarantined_version[0]) {
            sb_fmt(&sb, "quarantined_version = %s\n", st->quarantined_version);
        }
        sb_fmt(&sb, "last_check_unix = %lld\n", st->last_check_unix);
        if (sb.len > 0 && sb.len + 1 < sb.cap) {
            ok = os_fs_write_file_atomic(path, sb.buf, sb.len);
        }
    }
    scratch_end(scratch);
    return ok;
}

static inline b32 note_upd_pending_load(const char *cache_dir, NoteUpdPending *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    u8 *data = 0;
    isize len = 0;
    b32 found = 0;
    if (note_upd_guard_join(cache_dir, "update_pending.ini", path, PATH_CAP) &&
        os_fs_read_file(path, NOTE_UPD_INI_MAX_BYTES, &data, &len) && data && len > 0) {
        found = 1;
        Str rem = str_make(data, len);
        while (rem.len > 0) {
            Cut ln = str_cut(rem, '\n');
            rem = ln.ok ? ln.tail : STR_EMPTY;
            Str line = str_trim(ln.head);
            if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
            Cut kv = str_cut(line, '=');
            if (!kv.ok) continue;
            Str key = str_trim(kv.head);
            Str val = str_trim(kv.tail);
            i64 iv = 0;
            if (str_eq_nocase(key, STR("target_version"))) {
                cstr_copy(out->target_version, (isize)sizeof(out->target_version), val);
            } else if (str_eq_nocase(key, STR("prev_version"))) {
                cstr_copy(out->prev_version, (isize)sizeof(out->prev_version), val);
            } else if (str_eq_nocase(key, STR("attempts")) && str_parse_i64(val, &iv) && iv >= 0) {
                out->attempts = (i32)iv;
            } else if (str_eq_nocase(key, STR("restore_primary")) && str_parse_i64(val, &iv)) {
                out->restore_primary = (iv != 0) ? 1 : 0;
            } else if (str_eq_nocase(key, STR("backup_path"))) {
                cstr_copy(out->backup_path, (isize)sizeof(out->backup_path), val);
            }
        }
    }
    os_mem_free(data);
    scratch_end(scratch);
    return found;
}

static inline b32 note_upd_write_pending_full(const char *cache_dir, const char *target_ver,
                                              const char *prev_ver, i32 attempts,
                                              b32 restore_primary, const char *backup_path) {
    if (cache_dir && cache_dir[0]) os_fs_mkdir_p(cache_dir);
    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    char *buf = arena_push_raw(scratch.arena, char, NOTE_UPD_INI_OUT_CAP);
    b32 ok = 0;
    if (note_upd_guard_join(cache_dir, "update_pending.ini", path, PATH_CAP)) {
        StrBuf sb = sb_from_buf(buf, NOTE_UPD_INI_OUT_CAP);
        sb_fmt(&sb, "target_version = %s\nprev_version = %s\nattempts = %d\nrestore_primary = %d\nbackup_path = %s\n",
               target_ver ? target_ver : "",
               prev_ver ? prev_ver : "",
               attempts,
               restore_primary ? 1 : 0,
               backup_path ? backup_path : "");
        if (sb.len > 0 && sb.len + 1 < sb.cap) {
            ok = os_fs_write_file_atomic(path, sb.buf, sb.len);
        }
    }
    scratch_end(scratch);
    return ok;
}

static inline b32 note_upd_write_pending_ex(const char *cache_dir, const char *target_ver,
                                            const char *prev_ver, i32 attempts,
                                            const char *backup_path) {
    return note_upd_write_pending_full(cache_dir, target_ver, prev_ver, attempts, 0, backup_path);
}

static inline b32 note_upd_write_pending(const char *cache_dir, const char *target_ver,
                                         const char *prev_ver, const char *backup_path) {
    return note_upd_write_pending_full(cache_dir, target_ver, prev_ver, 0, 0, backup_path);
}

static inline b32 note_upd_pending_wants_primary(const char *cache_dir) {
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteUpdPending *pend = arena_new(scratch.arena, NoteUpdPending);
    b32 want = (note_upd_pending_load(cache_dir, pend) && pend->restore_primary) ? 1 : 0;
    scratch_end(scratch);
    return want;
}

static inline void note_upd_clear_pending(const char *cache_dir) {
    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    if (note_upd_guard_join(cache_dir, "update_pending.ini", path, PATH_CAP)) {
        (void)os_fs_remove(path);
    }
    scratch_end(scratch);
}

static inline b32 note_upd_boot_check(const char *cache_dir, char *out_rollback_notice, isize notice_cap) {
    if (out_rollback_notice && notice_cap > 0) out_rollback_notice[0] = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteUpdPending *pend = arena_new(scratch.arena, NoteUpdPending);
    if (note_upd_pending_load(cache_dir, pend)) {
        pend->attempts++;
        if (pend->attempts >= NOTE_UPD_MAX_ATTEMPTS && note_upd_file_exists(pend->backup_path)) {
            NoteUpdState *st = arena_new(scratch.arena, NoteUpdState);
            note_upd_state_load(cache_dir, st);
            if (pend->target_version[0]) {
                cstr_copy_cstr(st->quarantined_version, (isize)sizeof(st->quarantined_version),
                               pend->target_version);
            }
            (void)note_upd_state_save(cache_dir, st);
            note_upd_clear_pending(cache_dir);

            char *npath = arena_push(scratch.arena, char, PATH_CAP);
            char *nmsg = arena_push(scratch.arena, char, NOTE_UPD_NOTICE_MAX);
            isize nlen = cstr_fmt(nmsg, NOTE_UPD_NOTICE_MAX,
                                  "Rolled back failed update v%s to v%s (quarantined)",
                                  pend->target_version[0] ? pend->target_version : "?",
                                  pend->prev_version[0] ? pend->prev_version : "previous");
            if (nlen > 0 && note_upd_guard_join(cache_dir, "update_rollback_notice.txt", npath, PATH_CAP)) {
                (void)os_fs_write_file_atomic(npath, (const u8 *)nmsg, nlen);
            }
            b32 replaced = os_self_replace_and_restart(pend->backup_path);
            scratch_end(scratch);
            if (replaced) return 1;
            return 0;
        }
        (void)note_upd_write_pending_full(cache_dir, pend->target_version, pend->prev_version,
                                          pend->attempts, pend->restore_primary, pend->backup_path);
    }

    char *npath = arena_push(scratch.arena, char, PATH_CAP);
    u8 *ndata = 0;
    isize nlen = 0;
    if (note_upd_guard_join(cache_dir, "update_rollback_notice.txt", npath, PATH_CAP) &&
        os_fs_read_file(npath, NOTE_UPD_NOTICE_MAX, &ndata, &nlen) && ndata && nlen > 0) {
        if (out_rollback_notice && notice_cap > 0) {
            cstr_copy(out_rollback_notice, notice_cap, str_trim(str_make(ndata, nlen)));
        }
        (void)os_fs_remove(npath);
    }
    os_mem_free(ndata);
    scratch_end(scratch);
    return 0;
}

static inline void note_upd_mark_healthy(const char *cache_dir, u64 manifest_seq) {
    note_upd_clear_pending(cache_dir);
    ArenaTemp scratch = scratch_begin(0, 0);
    char *bak = arena_push(scratch.arena, char, PATH_CAP);
    if (note_upd_guard_join(cache_dir, "notedesk-rollback.bak", bak, PATH_CAP)) {
        (void)os_fs_remove(bak);
    }
    if (manifest_seq > 0) {
        NoteUpdState *st = arena_new(scratch.arena, NoteUpdState);
        note_upd_state_load(cache_dir, st);
        if (manifest_seq > st->last_seen_seq) {
            st->last_seen_seq = manifest_seq;
            (void)note_upd_state_save(cache_dir, st);
        }
    }
    scratch_end(scratch);
}

static inline void note_upd_arm_backup_ex(const char *cache_dir, const char *target_ver,
                                          const char *prev_ver, b32 restore_primary) {
    ArenaTemp scratch = scratch_begin(0, 0);
    char *exe_path = arena_push(scratch.arena, char, PATH_CAP);
    char *bak_path = arena_push(scratch.arena, char, PATH_CAP);
    bak_path[0] = 0;
    if (os_get_exe_path(exe_path, PATH_CAP) && exe_path[0]) {
        u8 *exe_bytes = 0;
        isize exe_len = 0;
        if (os_fs_read_file(exe_path, MB(NOTE_UPD_BACKUP_MAX_MB), &exe_bytes, &exe_len) &&
            exe_bytes && exe_len > 0) {
            if (cache_dir && cache_dir[0]) os_fs_mkdir_p(cache_dir);
            if (note_upd_guard_join(cache_dir, "notedesk-rollback.bak", bak_path, PATH_CAP)) {
                if (!os_fs_write_file_atomic(bak_path, exe_bytes, exe_len)) bak_path[0] = 0;
            }
            if (!bak_path[0]) {
                isize n = cstr_fmt(bak_path, PATH_CAP, "%s.old", exe_path);
                if (n <= 0 || n >= PATH_CAP || !os_fs_write_file_atomic(bak_path, exe_bytes, exe_len)) {
                    bak_path[0] = 0;
                }
            }
        }
        os_mem_free(exe_bytes);
    }
    (void)note_upd_write_pending_full(cache_dir, target_ver, prev_ver, 0, restore_primary, bak_path);
    scratch_end(scratch);
}

static inline void note_upd_arm_backup(const char *cache_dir, const char *target_ver, const char *prev_ver) {
    note_upd_arm_backup_ex(cache_dir, target_ver, prev_ver, 0);
}

static inline void note_upd_maybe_auto_check(NoteApp *app, f64 now_sec) {
    if (!app || !app->update_auto_check || app->update_auto_checked) return;
    if (app->update_auto_check_at <= 0.0 || now_sec < app->update_auto_check_at) return;
    app->update_auto_checked = 1;
    app->update_auto_check_at = 0.0;
    if (app->updater.stage != UPD_STAGE_IDLE) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteUpdState *st = arena_new(scratch.arena, NoteUpdState);
    note_upd_state_load(app->cache_dir, st);
    i64 now_u = os_unix_time_sec();
    b32 throttled = (st->last_check_unix > 0 && now_u >= st->last_check_unix &&
                     (now_u - st->last_check_unix) < (i64)NOTE_UPD_AUTO_CHECK_SEC);
    scratch_end(scratch);
    if (!throttled) {
        note_jobs_start_update_check(app);
    }
}
