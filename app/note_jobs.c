/*
 * app/note_jobs.c — Lazy Background Worker Thread (Pure C11, zero libc/OS headers).
 *
 * Spawns zero threads at startup; starts on first submitted job (updater check/download,
 * non-blocking native open/save dialogs, system font enumeration, and undo cache pruning).
 */

#include "app/note_jobs.h"
#include "app/note_updater_guard.h"
#include "app/note_instances.h"
#include "base/base_patch.h"
#include "app/note_jobs_undo.h"

typedef u32 NoteJobKind;
enum {
    NOTE_JOB_NONE         = 0,
    NOTE_JOB_UPD_CHECK    = 1,
    NOTE_JOB_UPD_DOWNLOAD = 2,
    NOTE_JOB_LIST_FONTS   = 3,
    NOTE_JOB_PRUNE_UNDO   = 4,
};

enum {
    NOTE_JOB_QUEUE_CAP          = 16,
    NOTE_UPD_MANIFEST_MAX_BYTES = 128 * 1024,
    NOTE_UPD_ASSET_MAX_MB       = 32,
    NOTE_UPD_PATCH_SCRATCH_MB   = 2,
    NOTE_UPD_MIN_EXE_BYTES      = 4096,
    NOTE_ELF_MAGIC_0            = 0x7Fu,
    NOTE_ELF_MAGIC_IDX3         = 3,
};

typedef struct {
    NoteJobKind kind;
    char        url[URL_CAP];
    char        fallback_url[URL_CAP];
    char        pubkey[NOTE_UPD_PUBKEY_CAP];
    char        expected_sha256[UPD_SHA256_HEX_CAP];
    char        delta_url[URL_CAP];
    char        delta_sha256[UPD_SHA256_HEX_CAP];
    char        cache_dir[PATH_CAP];
    i64         expected_size;
    i64         delta_size;
    b32         delta_available;
} NoteJob;

typedef struct {
    b32  is_save;
    i32  tab_idx;
    char initial_dir[PATH_CAP];
    char default_name[OS_DIR_NAME_CAP];
} NoteDialogReq;

static struct {
    OS_Mutex       mu;
    OS_Cond        cv;
    OS_Thread      thread;
    b32            running;
    b32            stop;
    b32            wakeup_pending;
    NoteJob        queue[NOTE_JOB_QUEUE_CAP];
    i32            head;
    i32            tail;
    i32            count;

    UpdaterInfo    upd;
    b32            upd_dirty;
    char           upd_delta_url[URL_CAP];
    char           upd_delta_sha256[UPD_SHA256_HEX_CAP];
    i64            upd_delta_size;
    b32            upd_delta_available;
    char           opt_fallback_url[URL_CAP];
    char           opt_pubkey[NOTE_UPD_PUBKEY_CAP];
    char           opt_cache_dir[PATH_CAP];

    OS_Thread      dialog_thread;
    b32            dialog_active;
    b32            dialog_ready;
    b32            dialog_is_save;
    i32            dialog_tab_idx;
    b32            dialog_accepted;
    char           dialog_path[PATH_CAP];

    OS_FontFamily *fonts_buf;
    isize          fonts_count;
    b32            fonts_loading;
    b32            fonts_ready;
} g_jobs;

static void note_upd_wake_locked(void) {
    g_jobs.upd_dirty = 1;
    g_jobs.wakeup_pending = 1;
    os_mutex_unlock(g_jobs.mu);
    os_wake_event_loop();
}

static void note_upd_set_error(const char *msg) {
    os_mutex_lock(g_jobs.mu);
    g_jobs.upd.stage = UPD_STAGE_ERROR;
    cstr_copy_cstr(g_jobs.upd.error, (isize)sizeof(g_jobs.upd.error), (msg && msg[0]) ? msg : "Update error");
    note_upd_wake_locked();
}

static b32 note_upd_is_native_binary(const u8 *data, isize len) {
    if (!data || len < NOTE_UPD_MIN_EXE_BYTES) return 0;
#ifdef _WIN32
    return data[0] == 'M' && data[1] == 'Z';
#else
    return data[0] == (u8)NOTE_ELF_MAGIC_0 && data[1] == 'E' && data[2] == 'L' && data[NOTE_ELF_MAGIC_IDX3] == 'F';
#endif
}

static b32 note_upd_running_exe_sha(char out_hex[UPD_SHA256_HEX_CAP]) {
    out_hex[0] = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *exe_path = arena_push(scratch.arena, char, PATH_CAP);
    b32 got_path = os_get_exe_path(exe_path, PATH_CAP) && exe_path[0];
    u8 *bytes = 0;
    isize len = 0;
    b32 ok = got_path && os_fs_read_file(exe_path, MB(NOTE_UPD_ASSET_MAX_MB), &bytes, &len);
    scratch_end(scratch);
    if (!ok || !bytes || len <= 0) {
        os_mem_free(bytes);
        return 0;
    }
    upd_sha256_hex(bytes, (usize)len, out_hex);
    os_mem_free(bytes);
    return 1;
}

static b32 note_upd_is_https_url(const char *url) {
    if (!str_url_is_http(url)) return 0;
    return str_starts_with_nocase(str_from_cstr(url), STR("https://"));
}

static b32 note_upd_has_scheme_prefix(const char *url, Str prefix) {
    if (!url || !url[0]) return 0;
    return str_starts_with_nocase(str_trim(str_from_cstr(url)), prefix);
}

static void note_upd_normalize_url(const char *raw, char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!raw || !raw[0]) return;
    Str u = str_trim(str_from_cstr(raw));
    if (u.len <= 0) return;
    if (str_starts_with_nocase(u, STR("https://")) && u.data[u.len - 1] == '/') {
        cstr_fmt(out, cap, "%.*snotedesk-manifest.ini", (i32)u.len, u.cdata);
    } else {
        cstr_copy(out, cap, u);
    }
}

static b32 note_upd_read_ref(const char *ref, isize max_bytes, u8 **out_data, isize *out_len,
                             char *out_err, isize err_cap) {
    *out_data = 0;
    *out_len = 0;
    if (!ref || !ref[0]) {
        cstr_copy_cstr(out_err, err_cap, "Empty update reference");
        return 0;
    }
    if (note_upd_has_scheme_prefix(ref, STR("http://"))) {
        cstr_copy_cstr(out_err, err_cap, "Remote updates require HTTPS");
        return 0;
    }
    b32 is_https = note_upd_is_https_url(ref);
    if (note_upd_has_scheme_prefix(ref, STR("https://")) && !is_https) {
        cstr_copy_cstr(out_err, err_cap, "Invalid HTTPS update URL");
        return 0;
    }
    if (!upd_url_ref_safe(ref)) {
        cstr_copy_cstr(out_err, err_cap, "Unsafe update URL or path");
        return 0;
    }
    if (!is_https) {
        if (os_fs_read_file(ref, max_bytes, out_data, out_len) && *out_data && *out_len > 0) return 1;
        os_mem_free(*out_data);
        *out_data = 0;
        *out_len = 0;
        cstr_copy_cstr(out_err, err_cap, "Failed to read local update file");
        return 0;
    }
    i32 status = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *lm = arena_push(scratch.arena, char, LM_CAP);
    char *herr = arena_push(scratch.arena, char, ERR_CAP);
    b32 ok = os_http_get_sync(ref, 0, max_bytes, out_data, out_len, &status, lm, herr);
    b32 good = ok && status == HTTP_OK && *out_data && *out_len > 0;
    if (!good) {
        if (herr[0]) cstr_copy_cstr(out_err, err_cap, herr);
        else if (status == OS_HTTP_DENIED) cstr_copy_cstr(out_err, err_cap, "Update request blocked");
        else cstr_fmt(out_err, err_cap, "HTTP %d fetching update", status);
        os_mem_free(*out_data);
        *out_data = 0;
        *out_len = 0;
    }
    scratch_end(scratch);
    return good;
}

static void note_upd_join_rel(const char *base, const char *rel, char *out, isize cap) {
    if (!rel || !rel[0]) cstr_copy_cstr(out, cap, base);
    else cstr_fmt(out, cap, "%s/%s", base, rel);
}

static void note_upd_commit_info(const char *ver, const char *notes, const char *changelog,
                                 const char *asset_url, const char *sha, i64 sz,
                                 b32 delta_avail, const char *delta_url, const char *delta_sha,
                                 i64 delta_sz, u64 seq, b32 sig_ok,
                                 UpdaterStage stage, const char *err_msg) {
    os_mutex_lock(g_jobs.mu);
    cstr_copy_cstr(g_jobs.upd.available_version, (isize)sizeof(g_jobs.upd.available_version), ver ? ver : "");
    cstr_copy_cstr(g_jobs.upd.notes, (isize)sizeof(g_jobs.upd.notes), notes ? notes : "");
    cstr_copy_cstr(g_jobs.upd.changelog, (isize)sizeof(g_jobs.upd.changelog), changelog ? changelog : "");
    cstr_copy_cstr(g_jobs.upd.download_url, (isize)sizeof(g_jobs.upd.download_url), asset_url ? asset_url : "");
    cstr_copy_cstr(g_jobs.upd.expected_sha256, (isize)sizeof(g_jobs.upd.expected_sha256), sha ? sha : "");
    g_jobs.upd.expected_size = sz;
    g_jobs.upd.delta_available = delta_avail ? 1 : 0;
    g_jobs.upd.delta_size = delta_avail ? delta_sz : 0;
    g_jobs.upd.used_delta = 0;
    g_jobs.upd.manifest_seq = seq;
    g_jobs.upd.sig_verified = sig_ok ? 1 : 0;
    g_jobs.upd.stage = stage;
    cstr_copy_cstr(g_jobs.upd.error, (isize)sizeof(g_jobs.upd.error), err_msg ? err_msg : "");
    g_jobs.upd_delta_available = delta_avail ? 1 : 0;
    cstr_copy_cstr(g_jobs.upd_delta_url, (isize)sizeof(g_jobs.upd_delta_url),
                   (delta_avail && delta_url) ? delta_url : "");
    cstr_copy_cstr(g_jobs.upd_delta_sha256, (isize)sizeof(g_jobs.upd_delta_sha256),
                   (delta_avail && delta_sha) ? delta_sha : "");
    g_jobs.upd_delta_size = delta_avail ? delta_sz : 0;
    note_upd_wake_locked();
}

static b32 note_upd_try_local_binary(const char *base_dir, const char *running_sha) {
#ifdef _WIN32
    static const char *const kRelBins[] = {
        "", "notedesk.exe", "notedesk-win64.exe", "bin/notedesk.exe",
        "dist/notedesk-win64/notedesk.exe", "dist/notedesk-win64.exe",
    };
#else
    static const char *const kRelBins[] = {
        "", "notedesk", "notedesk-linux-x64", "bin/notedesk",
        "dist/notedesk-linux/notedesk", "dist/notedesk-linux-x64",
    };
#endif
    ArenaTemp scratch = scratch_begin(0, 0);
    char *cand = arena_push(scratch.arena, char, URL_CAP);
    char *notes = arena_push(scratch.arena, char, UPD_NOTES_CAP);
    b32 found = 0;
    for (isize ci = 0; ci < countof(kRelBins) && !found; ++ci) {
        note_upd_join_rel(base_dir, kRelBins[ci], cand, URL_CAP);
        u8 *bytes = 0;
        isize blen = 0;
        if (!os_fs_read_file(cand, MB(NOTE_UPD_ASSET_MAX_MB), &bytes, &blen)) continue;
        b32 valid = note_upd_is_native_binary(bytes, blen);
        char cand_sha[UPD_SHA256_HEX_CAP];
        if (valid) upd_sha256_hex(bytes, (usize)blen, cand_sha);
        os_mem_free(bytes);
        if (!valid) continue;
        b32 differs = !running_sha[0] || !str_eq_nocase(str_from_cstr(cand_sha), str_from_cstr(running_sha));
        cstr_fmt(notes, UPD_NOTES_CAP, "Local binary: %s", cand);
        note_upd_commit_info("local", notes, "", cand, cand_sha, (i64)blen,
                             0, "", "", 0, 0, 0,
                             differs ? UPD_STAGE_AVAILABLE : UPD_STAGE_UP_TO_DATE, "");
        found = 1;
    }
    scratch_end(scratch);
    return found;
}

static i32 note_upd_load_manifest_raw(const char *src_url, b32 allow_local_bin, UpdateManifest *tmp_m,
                                      b32 *out_is_remote, u8 **out_raw, isize *out_len,
                                      char *manifest_ref, char *out_err) {
    *out_raw = 0;
    *out_len = 0;
    *out_is_remote = 0;
    if (note_upd_has_scheme_prefix(src_url, STR("http://"))) {
        cstr_copy_cstr(out_err, ERR_CAP, "Remote updates require HTTPS");
        return 0;
    }
    b32 is_remote = note_upd_is_https_url(src_url);
    if (note_upd_has_scheme_prefix(src_url, STR("https://")) && !is_remote) {
        cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTPS update URL");
        return 0;
    }
    *out_is_remote = is_remote;
    if (is_remote) {
        cstr_copy_cstr(manifest_ref, URL_CAP, src_url);
        return note_upd_read_ref(manifest_ref, NOTE_UPD_MANIFEST_MAX_BYTES, out_raw, out_len, out_err, ERR_CAP) ? 1 : 0;
    }
    Str s = str_trim(str_from_cstr(src_url));
    while (s.len > 1 && (s.data[s.len - 1] == '/' || s.data[s.len - 1] == '\\')) s.len--;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *clean = arena_push(scratch.arena, char, URL_CAP);
    cstr_copy(clean, URL_CAP, s);
    i32 res = 0;
    if (!clean[0]) {
        cstr_copy_cstr(out_err, ERR_CAP, "Empty update path");
    } else if (!upd_url_ref_safe(clean)) {
        cstr_copy_cstr(out_err, ERR_CAP, "Unsafe local update path");
    } else {
        static const char *const kRelManifests[] = { "", "notedesk-manifest.ini", "dist/notedesk-manifest.ini" };
        for (isize mi = 0; mi < countof(kRelManifests); ++mi) {
            u8 *data = 0;
            isize len = 0;
            note_upd_join_rel(clean, kRelManifests[mi], manifest_ref, URL_CAP);
            if (os_fs_read_file(manifest_ref, NOTE_UPD_MANIFEST_MAX_BYTES, &data, &len) && data && len > 0) {
                if (upd_manifest_parse(str_make(data, len), tmp_m)) {
                    *out_raw = data;
                    *out_len = len;
                    res = 1;
                    break;
                }
            }
            os_mem_free(data);
        }
        if (res == 0) {
            if (allow_local_bin) {
                char running_sha[UPD_SHA256_HEX_CAP];
                note_upd_running_exe_sha(running_sha);
                if (note_upd_try_local_binary(clean, running_sha)) res = IDX_NONE;
                else cstr_copy_cstr(out_err, ERR_CAP, "No manifest or binary found at path");
            } else {
                cstr_copy_cstr(out_err, ERR_CAP, "No manifest found at path");
            }
        }
    }
    scratch_end(scratch);
    return res;
}

static void note_exec_upd_check(const NoteJob *job) {
    UpdateManifest *m = (UpdateManifest *)os_mem_calloc(1, sizeof(UpdateManifest));
    if (!m) {
        note_upd_set_error("Out of memory");
        return;
    }
    ArenaTemp scratch = scratch_begin(0, 0);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    char *manifest_ref = arena_push(scratch.arena, char, URL_CAP);
    char *resolved_url = arena_push(scratch.arena, char, URL_CAP);
    char *resolved_delta = arena_push(scratch.arena, char, URL_CAP);
    char *cache_dir = arena_push(scratch.arena, char, PATH_CAP);
    if (job->cache_dir[0]) cstr_copy_cstr(cache_dir, PATH_CAP, job->cache_dir);
    else os_get_app_dir(OS_DIR_CACHE, "notedesk", cache_dir, PATH_CAP);

    b32 manifest_is_remote = 0;
    u8 *raw_bytes = 0;
    isize raw_len = 0;
    b32 has_fb = (job->fallback_url[0] != 0);
    i32 loaded = note_upd_load_manifest_raw(job->url, !has_fb, m, &manifest_is_remote,
                                            &raw_bytes, &raw_len, manifest_ref, err);
    if (loaded == 0 && has_fb) {
        loaded = note_upd_load_manifest_raw(job->fallback_url, 1, m, &manifest_is_remote,
                                            &raw_bytes, &raw_len, manifest_ref, err);
    }
    if (loaded <= 0) {
        os_mem_free(raw_bytes);
        os_mem_free(m);
        if (loaded == 0) note_upd_set_error(err);
        scratch_end(scratch);
        return;
    }

    Str raw = str_make(raw_bytes, raw_len);
    b32 sig_ok = 0;
    if (!upd_manifest_verify_sig(raw, job->pubkey, &sig_ok, err, ERR_CAP)) {
        os_mem_free(raw_bytes);
        os_mem_free(m);
        note_upd_set_error(err[0] ? err : "Manifest signature verification failed");
        scratch_end(scratch);
        return;
    }
    b32 parsed = upd_manifest_parse(raw, m);
    os_mem_free(raw_bytes);
    if (!parsed) {
        os_mem_free(m);
        note_upd_set_error("Invalid update manifest");
        scratch_end(scratch);
        return;
    }

    NoteUpdState *ust = arena_new(scratch.arena, NoteUpdState);
    note_upd_state_load(cache_dir, ust);
    i64 now_unix = os_unix_time_sec();
    if (!upd_manifest_check_policy(m, ust->last_seen_seq, now_unix, err, ERR_CAP)) {
        os_mem_free(m);
        note_upd_set_error(err[0] ? err : "Manifest rejected by update policy");
        scratch_end(scratch);
        return;
    }
    ust->last_check_unix = now_unix;
    if (m->seq > ust->last_seen_seq) ust->last_seen_seq = m->seq;
    (void)note_upd_state_save(cache_dir, ust);

    if (ust->quarantined_version[0] && cstr_eq(m->version, ust->quarantined_version)) {
        char *qnote = arena_push(scratch.arena, char, UPD_NOTES_CAP);
        cstr_fmt(qnote, UPD_NOTES_CAP, "v%s quarantined after rollback", m->version);
        note_upd_commit_info(m->version, qnote, m->changelog, "", "", 0,
                             0, "", "", 0, m->seq, sig_ok, UPD_STAGE_UP_TO_DATE, "");
        os_mem_free(m);
        scratch_end(scratch);
        return;
    }

#ifdef _WIN32
    const char *raw_asset       = m->win_url;
    const char *raw_sha         = m->win_sha256;
    i64         raw_size        = m->win_size;
    const char *raw_delta_asset = m->win_delta_url;
    const char *raw_delta_sha   = m->win_delta_sha256;
    i64         raw_delta_size  = m->win_delta_size;
#else
    const char *raw_asset       = m->linux_url;
    const char *raw_sha         = m->linux_sha256;
    i64         raw_size        = m->linux_size;
    const char *raw_delta_asset = m->linux_delta_url;
    const char *raw_delta_sha   = m->linux_delta_sha256;
    i64         raw_delta_size  = m->linux_delta_size;
#endif
    upd_resolve_asset_ref(manifest_ref, raw_asset, resolved_url, URL_CAP);

    b32 newer = (upd_semver_cmp(m->version, NOTE_VERSION_STR) > 0);
    if (!newer && !manifest_is_remote && raw_sha[0]) {
        char running_sha[UPD_SHA256_HEX_CAP];
        if (note_upd_running_exe_sha(running_sha) &&
            !str_eq_nocase(str_from_cstr(raw_sha), str_from_cstr(running_sha))) {
            newer = 1;
        }
    }

    UpdaterStage st = newer ? (resolved_url[0] ? UPD_STAGE_AVAILABLE : UPD_STAGE_ERROR) : UPD_STAGE_UP_TO_DATE;
    const char *e = (st == UPD_STAGE_ERROR) ? "No binary for this platform" : "";
    if (resolved_url[0]) {
        if (!upd_url_ref_safe(resolved_url)) {
            resolved_url[0] = 0;
            st = UPD_STAGE_ERROR;
            e = "Unsafe update asset URL";
        } else if (manifest_is_remote && !note_upd_is_https_url(resolved_url)) {
            resolved_url[0] = 0;
            st = UPD_STAGE_ERROR;
            e = "Remote update asset must use HTTPS";
        } else if (!manifest_is_remote && note_upd_has_scheme_prefix(resolved_url, STR("http://"))) {
            resolved_url[0] = 0;
            st = UPD_STAGE_ERROR;
            e = "Remote updates require HTTPS";
        } else if (manifest_is_remote && st == UPD_STAGE_AVAILABLE &&
                   (!upd_sha256_is_valid_hex(raw_sha) || raw_size <= 0)) {
            resolved_url[0] = 0;
            st = UPD_STAGE_ERROR;
            e = "Remote update missing valid SHA-256 or size";
        }
    }

    b32 delta_ok = 0;
    resolved_delta[0] = 0;
    if (st == UPD_STAGE_AVAILABLE && m->delta_from[0] && cstr_eq(m->delta_from, NOTE_VERSION_STR) &&
        raw_delta_asset[0] && upd_sha256_is_valid_hex(raw_delta_sha) && raw_delta_size > 0 &&
        (raw_size <= 0 || raw_delta_size < raw_size)) {
        upd_resolve_asset_ref(manifest_ref, raw_delta_asset, resolved_delta, URL_CAP);
        b32 dscheme_ok = manifest_is_remote
                             ? note_upd_is_https_url(resolved_delta)
                             : !note_upd_has_scheme_prefix(resolved_delta, STR("http://"));
        if (resolved_delta[0] && upd_url_ref_safe(resolved_delta) && dscheme_ok) {
            delta_ok = 1;
        }
    }

    note_upd_commit_info(m->version, m->notes, m->changelog, resolved_url, raw_sha, raw_size,
                         delta_ok, resolved_delta, raw_delta_sha, raw_delta_size,
                         m->seq, sig_ok, st, e);
    os_mem_free(m);
    scratch_end(scratch);
}

static b32 note_upd_verify_full_binary(const u8 *data, isize len, b32 is_remote,
                                       const char *expected_sha, i64 expected_size,
                                       const char **out_fail) {
    if (!note_upd_is_native_binary(data, len)) {
        if (out_fail) *out_fail = "Downloaded file is not a valid native binary";
        return 0;
    }
    if ((is_remote || expected_size > 0) && (i64)len != expected_size) {
        if (out_fail) *out_fail = "Downloaded file size mismatch";
        return 0;
    }
    if (is_remote || (expected_sha && expected_sha[0])) {
        if (!upd_sha256_is_valid_hex(expected_sha)) {
            if (out_fail) *out_fail = "Invalid expected SHA-256";
            return 0;
        }
        char got_hex[UPD_SHA256_HEX_CAP];
        upd_sha256_hex(data, (usize)len, got_hex);
        if (!str_eq_nocase(str_from_cstr(got_hex), str_from_cstr(expected_sha))) {
            if (out_fail) *out_fail = "SHA-256 verification failed";
            return 0;
        }
    }
    return 1;
}

static b32 note_upd_try_delta_download(const NoteJob *job, u8 **out_data, isize *out_len) {
    *out_data = 0;
    *out_len = 0;
    if (!job->delta_available || !job->delta_url[0] ||
        !upd_sha256_is_valid_hex(job->delta_sha256) || job->delta_size <= 0) {
        return 0;
    }
    if (!upd_url_ref_safe(job->delta_url)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    char *exe_path = arena_push(scratch.arena, char, PATH_CAP);
    u8 *patch_data = 0;
    isize patch_len = 0;
    u8 *src_data = 0;
    isize src_len = 0;
    u8 *dst_buf = 0;
    u8 *ops_buf = 0;
    b32 ok = 0;

    if (note_upd_read_ref(job->delta_url, MB(NOTE_UPD_ASSET_MAX_MB), &patch_data, &patch_len, err, ERR_CAP) &&
        (i64)patch_len == job->delta_size) {
        char phex[UPD_SHA256_HEX_CAP];
        upd_sha256_hex(patch_data, (usize)patch_len, phex);
        NdPatchHeader hdr;
        mem_zero(&hdr, sizeof(hdr));
        b32 sha_ok = str_eq_nocase(str_from_cstr(phex), str_from_cstr(job->delta_sha256));
        if (sha_ok && ndpatch_read_header(patch_data, patch_len, &hdr) &&
            (i64)hdr.dst_size >= (i64)NOTE_UPD_MIN_EXE_BYTES &&
            (i64)hdr.dst_size <= (i64)MB(NOTE_UPD_ASSET_MAX_MB) &&
            (i64)hdr.raw_ops_len <= (i64)MB(NOTE_UPD_ASSET_MAX_MB) &&
            (job->expected_size <= 0 || (i64)hdr.dst_size == job->expected_size) &&
            os_get_exe_path(exe_path, PATH_CAP) && exe_path[0] &&
            os_fs_read_file(exe_path, MB(NOTE_UPD_ASSET_MAX_MB), &src_data, &src_len) &&
            src_data && (i64)src_len == (i64)hdr.src_size) {
            isize dst_len = (isize)hdr.dst_size;
            isize ops_cap = ((isize)hdr.raw_ops_len > 0) ? (isize)hdr.raw_ops_len : 1;
            dst_buf = (u8 *)os_mem_alloc((usize)dst_len);
            ops_buf = (u8 *)os_mem_alloc((usize)ops_cap);
            if (dst_buf && ops_buf) {
                Arena patch_a = arena_create(MB(NOTE_UPD_PATCH_SCRATCH_MB));
                b32 applied = ndpatch_apply_into(src_data, src_len, patch_data, patch_len,
                                                 dst_buf, dst_len, ops_buf, ops_cap,
                                                 &patch_a, err, ERR_CAP);
                arena_destroy(&patch_a);
                b32 is_remote = note_upd_is_https_url(job->url);
                if (applied && note_upd_verify_full_binary(dst_buf, dst_len, is_remote,
                                                           job->expected_sha256, job->expected_size, 0)) {
                    *out_data = dst_buf;
                    *out_len = dst_len;
                    dst_buf = 0;
                    ok = 1;
                }
            }
        }
    }

    os_mem_free(ops_buf);
    os_mem_free(dst_buf);
    os_mem_free(src_data);
    os_mem_free(patch_data);
    scratch_end(scratch);
    return ok;
}

static void note_exec_upd_download(const NoteJob *job) {
    ArenaTemp scratch = scratch_begin(0, 0);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    u8 *data = 0;
    isize len = 0;
    b32 used_delta = note_upd_try_delta_download(job, &data, &len);
    const char *fail = 0;

    if (!used_delta) {
        b32 is_remote = note_upd_is_https_url(job->url);
        if (note_upd_has_scheme_prefix(job->url, STR("http://"))) {
            fail = "Remote updates require HTTPS";
        } else if (note_upd_has_scheme_prefix(job->url, STR("https://")) && !is_remote) {
            fail = "Invalid HTTPS update URL";
        } else if (!upd_url_ref_safe(job->url)) {
            fail = "Unsafe update URL or path";
        } else if (is_remote && (!upd_sha256_is_valid_hex(job->expected_sha256) || job->expected_size <= 0)) {
            fail = "Remote update missing valid SHA-256 or size";
        } else if (!note_upd_read_ref(job->url, MB(NOTE_UPD_ASSET_MAX_MB), &data, &len, err, ERR_CAP)) {
            fail = err;
        } else {
            (void)note_upd_verify_full_binary(data, len, is_remote, job->expected_sha256,
                                              job->expected_size, &fail);
        }
    }

    if (fail) {
        os_mem_free(data);
        note_upd_set_error(fail);
        scratch_end(scratch);
        return;
    }

    char *cache_dir = arena_push(scratch.arena, char, PATH_CAP);
    if (job->cache_dir[0]) cstr_copy_cstr(cache_dir, PATH_CAP, job->cache_dir);
    else os_get_app_dir(OS_DIR_CACHE, "notedesk", cache_dir, PATH_CAP);
    if (cache_dir[0]) os_fs_mkdir_p(cache_dir);

    char *staged = arena_push(scratch.arena, char, PATH_CAP);
    b32 staged_ok = note_upd_guard_join(cache_dir, "notedesk-update.staged", staged, PATH_CAP);
    if (!staged_ok) {
        os_mem_free(data);
        note_upd_set_error("Update staging path too long");
        scratch_end(scratch);
        return;
    }

    b32 wrote = os_fs_write_file_atomic(staged, data, len);
    os_mem_free(data);
    if (!wrote) {
        note_upd_set_error("Failed to write staged update file");
    } else {
        os_mutex_lock(g_jobs.mu);
        cstr_copy_cstr(g_jobs.upd.staged_path, (isize)sizeof(g_jobs.upd.staged_path), staged);
        g_jobs.upd.used_delta = used_delta ? 1 : 0;
        g_jobs.upd.error[0] = 0;
        g_jobs.upd.stage = UPD_STAGE_READY_RESTART;
        note_upd_wake_locked();
    }
    scratch_end(scratch);
}

static void note_dialog_thread_main(void *arg) {
    NoteDialogReq *req = (NoteDialogReq *)arg;
    if (!req) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    b32 is_save = req->is_save ? 1 : 0;
    i32 tab_idx = req->tab_idx;
    b32 ok = is_save
                 ? os_dialog_save_file("Save File As", req->initial_dir, req->default_name, path, PATH_CAP)
                 : os_dialog_open_file("Open File", req->initial_dir, path, PATH_CAP);
    b32 accepted = (ok && path[0] != 0) ? 1 : 0;

    os_mutex_lock(g_jobs.mu);
    g_jobs.dialog_active = 0;
    g_jobs.dialog_ready = 1;
    g_jobs.dialog_is_save = is_save;
    g_jobs.dialog_tab_idx = tab_idx;
    g_jobs.dialog_accepted = accepted;
    cstr_copy_cstr(g_jobs.dialog_path, (isize)sizeof(g_jobs.dialog_path), accepted ? path : "");
    g_jobs.wakeup_pending = 1;
    os_mutex_unlock(g_jobs.mu);
    os_wake_event_loop();

    scratch_end(scratch);
    os_mem_free(req);
    os_scratch_release();
}

static void note_exec_list_fonts(void) {
    os_mutex_lock(g_jobs.mu);
    OS_FontFamily *buf = g_jobs.fonts_buf;
    if (!buf) {
        buf = (OS_FontFamily *)os_mem_calloc(NOTE_MAX_FONT_FAMILIES, sizeof(OS_FontFamily));
        g_jobs.fonts_buf = buf;
    }
    os_mutex_unlock(g_jobs.mu);

    isize cnt = buf ? os_font_list_families(buf, NOTE_MAX_FONT_FAMILIES) : 0;

    os_mutex_lock(g_jobs.mu);
    g_jobs.fonts_count = cnt;
    g_jobs.fonts_loading = 0;
    g_jobs.fonts_ready = 1;
    g_jobs.wakeup_pending = 1;
    os_mutex_unlock(g_jobs.mu);
    os_wake_event_loop();
}

static void note_exec_prune_undo(const NoteJob *job) {
    if (job->cache_dir[0]) note_undo_prune_cache(job->cache_dir);
}

static void note_jobs_worker_main(void *arg) {
    (void)arg;
    NoteJob *job = (NoteJob *)os_mem_calloc(1, sizeof(NoteJob));
    if (!job) return;
    for (;;) {
        os_mutex_lock(g_jobs.mu);
        while (!g_jobs.stop && g_jobs.count == 0) os_cond_wait(g_jobs.cv, g_jobs.mu);
        if (g_jobs.stop) {
            os_mutex_unlock(g_jobs.mu);
            break;
        }
        *job = g_jobs.queue[g_jobs.head];
        g_jobs.head = (g_jobs.head + 1) % NOTE_JOB_QUEUE_CAP;
        g_jobs.count--;
        os_mutex_unlock(g_jobs.mu);
        if (job->kind == NOTE_JOB_UPD_CHECK) note_exec_upd_check(job);
        else if (job->kind == NOTE_JOB_UPD_DOWNLOAD) note_exec_upd_download(job);
        else if (job->kind == NOTE_JOB_LIST_FONTS) note_exec_list_fonts();
        else if (job->kind == NOTE_JOB_PRUNE_UNDO) note_exec_prune_undo(job);
    }
    os_mem_free(job);
    os_scratch_release();
}

static b32 note_jobs_ensure_started(void) {
    if (g_jobs.running) return 1;
    mem_zero(&g_jobs, sizeof(g_jobs));
    g_jobs.mu = os_mutex_create();
    g_jobs.cv = os_cond_create();
    if (!g_jobs.mu.h || !g_jobs.cv.h) {
        if (g_jobs.cv.h) os_cond_destroy(g_jobs.cv);
        if (g_jobs.mu.h) os_mutex_destroy(g_jobs.mu);
        mem_zero(&g_jobs, sizeof(g_jobs));
        return 0;
    }
    g_jobs.running = 1;
    g_jobs.thread = os_thread_spawn(note_jobs_worker_main, 0);
    if (!g_jobs.thread.h) {
        os_cond_destroy(g_jobs.cv);
        os_mutex_destroy(g_jobs.mu);
        mem_zero(&g_jobs, sizeof(g_jobs));
        return 0;
    }
    return 1;
}

static NoteJob *note_jobs_alloc_slot_locked(void) {
    if (g_jobs.count >= NOTE_JOB_QUEUE_CAP) return 0;
    NoteJob *slot = &g_jobs.queue[g_jobs.tail];
    mem_zero(slot, sizeof(*slot));
    return slot;
}

static void note_jobs_commit_slot_locked(void) {
    g_jobs.tail = (g_jobs.tail + 1) % NOTE_JOB_QUEUE_CAP;
    g_jobs.count++;
    os_cond_signal(g_jobs.cv);
}

static NoteJob *note_jobs_begin_push_locked(UpdaterStage next_stage) {
    g_jobs.upd.stage = next_stage;
    g_jobs.upd.error[0] = 0;
    g_jobs.upd_dirty = 1;
    NoteJob *slot = note_jobs_alloc_slot_locked();
    if (!slot) {
        g_jobs.upd.stage = UPD_STAGE_ERROR;
        cstr_copy_cstr(g_jobs.upd.error, (isize)sizeof(g_jobs.upd.error), "Update queue busy");
        g_jobs.wakeup_pending = 1;
        return 0;
    }
    return slot;
}

static void note_jobs_end_push_locked(NoteJob *slot) {
    if (slot) note_jobs_commit_slot_locked();
    os_mutex_unlock(g_jobs.mu);
    if (!slot) os_wake_event_loop();
}

void note_jobs_init(void) {
    /* Lazy start: worker thread is spawned on first submitted job for zero startup cost. */
}

void note_jobs_shutdown(void) {
    note_io_shutdown();
    if (!g_jobs.running) {
        os_mem_free(g_jobs.fonts_buf);
        g_jobs.fonts_buf = 0;
        return;
    }
    os_mutex_lock(g_jobs.mu);
    g_jobs.stop = 1;
    OS_Thread dlg_th = g_jobs.dialog_thread;
    g_jobs.dialog_thread.h = 0;
    os_cond_broadcast(g_jobs.cv);
    os_mutex_unlock(g_jobs.mu);
    os_thread_join(g_jobs.thread);
    if (dlg_th.h) os_thread_join(dlg_th);
    os_cond_destroy(g_jobs.cv);
    os_mutex_destroy(g_jobs.mu);
    os_mem_free(g_jobs.fonts_buf);
    g_jobs.fonts_buf = 0;
    g_jobs.running = 0;
}

b32 note_jobs_take_wakeup(void) {
    b32 woke = note_io_take_wakeup();
    if (!g_jobs.running) return woke;
    os_mutex_lock(g_jobs.mu);
    if (g_jobs.wakeup_pending) {
        woke = 1;
        g_jobs.wakeup_pending = 0;
    }
    os_mutex_unlock(g_jobs.mu);
    return woke;
}

void note_updater_set_check_opts(const char *fallback_url, const char *pubkey, const char *cache_dir) {
    cstr_copy_cstr(g_jobs.opt_fallback_url, (isize)sizeof(g_jobs.opt_fallback_url), fallback_url ? fallback_url : "");
    cstr_copy_cstr(g_jobs.opt_pubkey, (isize)sizeof(g_jobs.opt_pubkey), pubkey ? pubkey : "");
    cstr_copy_cstr(g_jobs.opt_cache_dir, (isize)sizeof(g_jobs.opt_cache_dir), cache_dir ? cache_dir : "");
}
void note_updater_get_check_opts(char *out_fallback, isize fb_cap, char *out_pubkey, isize pk_cap,
                                 char *out_cache_dir, isize cd_cap) {
    if (out_fallback && fb_cap > 0) cstr_copy_cstr(out_fallback, fb_cap, g_jobs.opt_fallback_url);
    if (out_pubkey && pk_cap > 0) cstr_copy_cstr(out_pubkey, pk_cap, g_jobs.opt_pubkey);
    if (out_cache_dir && cd_cap > 0) cstr_copy_cstr(out_cache_dir, cd_cap, g_jobs.opt_cache_dir);
}

void note_updater_check_async(const char *manifest_url) {
    if (!note_jobs_ensure_started()) return;
    if (!manifest_url || !manifest_url[0]) {
        note_upd_set_error("Enter an update manifest URL or local path");
        return;
    }
    ArenaTemp scratch = scratch_begin(0, 0);
    char *fb_url = arena_push(scratch.arena, char, URL_CAP);
    char *pubkey = arena_push(scratch.arena, char, NOTE_UPD_PUBKEY_CAP);
    char *cache_dir = arena_push(scratch.arena, char, PATH_CAP);
    note_updater_get_check_opts(fb_url, URL_CAP, pubkey, NOTE_UPD_PUBKEY_CAP, cache_dir, PATH_CAP);

    os_mutex_lock(g_jobs.mu);
    NoteJob *slot = note_jobs_begin_push_locked(UPD_STAGE_CHECKING);
    if (slot) {
        slot->kind = NOTE_JOB_UPD_CHECK;
        note_upd_normalize_url(manifest_url, slot->url, (isize)sizeof(slot->url));
        note_upd_normalize_url(fb_url, slot->fallback_url, (isize)sizeof(slot->fallback_url));
        cstr_copy_cstr(slot->pubkey, (isize)sizeof(slot->pubkey), pubkey);
        cstr_copy_cstr(slot->cache_dir, (isize)sizeof(slot->cache_dir), cache_dir);
    }
    note_jobs_end_push_locked(slot);
    scratch_end(scratch);
}

void note_updater_download_async(const char *asset_url, const char *expected_sha256,
                                 i64 expected_size, const char *cache_dir) {
    if (!note_jobs_ensure_started()) return;
    if (!asset_url || !asset_url[0]) {
        note_upd_set_error("Missing update download URL");
        return;
    }
    os_mutex_lock(g_jobs.mu);
    g_jobs.upd.expected_size = expected_size;
    g_jobs.upd.used_delta = 0;
    NoteJob *slot = note_jobs_begin_push_locked(UPD_STAGE_DOWNLOADING);
    if (slot) {
        slot->kind = NOTE_JOB_UPD_DOWNLOAD;
        cstr_copy_cstr(slot->url, (isize)sizeof(slot->url), asset_url);
        if (expected_sha256) cstr_copy_cstr(slot->expected_sha256, (isize)sizeof(slot->expected_sha256), expected_sha256);
        if (cache_dir) cstr_copy_cstr(slot->cache_dir, (isize)sizeof(slot->cache_dir), cache_dir);
        slot->expected_size = expected_size;
        if (g_jobs.upd_delta_available && g_jobs.upd_delta_url[0] &&
            cstr_eq(asset_url, g_jobs.upd.download_url)) {
            slot->delta_available = 1;
            slot->delta_size = g_jobs.upd_delta_size;
            cstr_copy_cstr(slot->delta_url, (isize)sizeof(slot->delta_url), g_jobs.upd_delta_url);
            cstr_copy_cstr(slot->delta_sha256, (isize)sizeof(slot->delta_sha256), g_jobs.upd_delta_sha256);
        }
    }
    note_jobs_end_push_locked(slot);
}

b32 note_updater_poll(UpdaterInfo *out_info) {
    if (!g_jobs.running || !out_info) return 0;
    b32 got = 0;
    os_mutex_lock(g_jobs.mu);
    if (g_jobs.upd_dirty) {
        *out_info = g_jobs.upd;
        g_jobs.upd_dirty = 0;
        got = 1;
    }
    os_mutex_unlock(g_jobs.mu);
    return got;
}

static b32 note_jobs_launch_dialog_async(b32 is_save, i32 tab_idx,
                                         const char *initial_dir, const char *default_name) {
    if (!note_jobs_ensure_started()) return 0;
    os_mutex_lock(g_jobs.mu);
    if (g_jobs.dialog_active || g_jobs.dialog_ready) {
        os_mutex_unlock(g_jobs.mu);
        return 0;
    }
    OS_Thread prev_dlg = g_jobs.dialog_thread;
    g_jobs.dialog_thread.h = 0;
    g_jobs.dialog_active = 1;
    os_mutex_unlock(g_jobs.mu);

    if (prev_dlg.h) os_thread_join(prev_dlg);

    NoteDialogReq *req = (NoteDialogReq *)os_mem_calloc(1, sizeof(NoteDialogReq));
    if (!req) {
        os_mutex_lock(g_jobs.mu);
        g_jobs.dialog_active = 0;
        os_mutex_unlock(g_jobs.mu);
        return 0;
    }
    req->is_save = is_save ? 1 : 0;
    req->tab_idx = tab_idx;
    if (initial_dir && initial_dir[0]) cstr_copy_cstr(req->initial_dir, (isize)sizeof(req->initial_dir), initial_dir);
    if (default_name && default_name[0]) cstr_copy_cstr(req->default_name, (isize)sizeof(req->default_name), default_name);
    os_mutex_lock(g_jobs.mu);
    OS_Thread th = os_thread_spawn(note_dialog_thread_main, req);
    if (!th.h) {
        g_jobs.dialog_active = 0;
        os_mutex_unlock(g_jobs.mu);
        os_mem_free(req);
        return 0;
    }
    g_jobs.dialog_thread = th;
    os_mutex_unlock(g_jobs.mu);
    return 1;
}
b32 note_jobs_open_dialog_async(const char *initial_dir) { return note_jobs_launch_dialog_async(0, IDX_NONE, initial_dir, 0); }
b32 note_jobs_save_dialog_async(i32 tab_idx, const char *initial_dir, const char *default_name) {
    return note_jobs_launch_dialog_async(1, tab_idx, initial_dir, default_name);
}
b32 note_jobs_poll_dialog(b32 *out_is_save, i32 *out_tab_idx, b32 *out_accepted,
                          char *out_path, isize out_cap) {
    if (!g_jobs.running) return 0;
    b32 got = 0;
    OS_Thread to_join = {0};
    os_mutex_lock(g_jobs.mu);
    if (g_jobs.dialog_ready) {
        if (out_is_save) *out_is_save = g_jobs.dialog_is_save;
        if (out_tab_idx) *out_tab_idx = g_jobs.dialog_tab_idx;
        if (out_accepted) *out_accepted = g_jobs.dialog_accepted;
        if (out_path && out_cap > 0) cstr_copy_cstr(out_path, out_cap, g_jobs.dialog_path);
        g_jobs.dialog_ready = 0;
        if (!g_jobs.dialog_active && g_jobs.dialog_thread.h) {
            to_join = g_jobs.dialog_thread;
            g_jobs.dialog_thread.h = 0;
        }
        got = 1;
    }
    os_mutex_unlock(g_jobs.mu);
    if (to_join.h) os_thread_join(to_join);
    return got;
}
void note_jobs_list_fonts_async(void) {
    if (!note_jobs_ensure_started()) return;
    b32 wake_now = 0;
    os_mutex_lock(g_jobs.mu);
    if (g_jobs.fonts_ready) {
        g_jobs.wakeup_pending = 1;
        wake_now = 1;
    } else if (!g_jobs.fonts_loading) {
        NoteJob *slot = note_jobs_alloc_slot_locked();
        if (slot) {
            slot->kind = NOTE_JOB_LIST_FONTS;
            g_jobs.fonts_loading = 1;
            note_jobs_commit_slot_locked();
        }
    }
    os_mutex_unlock(g_jobs.mu);
    if (wake_now) os_wake_event_loop();
}
b32 note_jobs_poll_fonts(OS_FontFamily *out_families, isize cap, isize *out_count) {
    if (!g_jobs.running) return 0;
    b32 got = 0;
    os_mutex_lock(g_jobs.mu);
    if (g_jobs.fonts_ready) {
        isize n = (g_jobs.fonts_buf && out_families && cap > 0) ? isize_min(g_jobs.fonts_count, cap) : 0;
        if (n > 0) mem_copy(out_families, g_jobs.fonts_buf, (usize)n * sizeof(OS_FontFamily));
        if (out_count) *out_count = n;
        g_jobs.fonts_ready = 0;
        got = 1;
    }
    os_mutex_unlock(g_jobs.mu);
    return got;
}
void note_jobs_prune_undo_async(const char *cache_dir) {
    if (!cache_dir || !cache_dir[0] || !note_jobs_ensure_started()) return;
    os_mutex_lock(g_jobs.mu);
    NoteJob *slot = note_jobs_alloc_slot_locked();
    if (slot) {
        slot->kind = NOTE_JOB_PRUNE_UNDO;
        cstr_copy_cstr(slot->cache_dir, (isize)sizeof(slot->cache_dir), cache_dir);
        note_jobs_commit_slot_locked();
    }
    os_mutex_unlock(g_jobs.mu);
}
b32 note_updater_apply_and_restart(NoteApp *app) {
    if (!app || !app->updater.staged_path[0]) return 0;
    (void)note_instances_prepare_update_restart(app, 0, 0, 0);
    note_instances_unregister(app);
    note_upd_arm_backup_ex(app->cache_dir, app->updater.available_version,
                           NOTE_VERSION_STR, !app->is_secondary_instance);
    if (app->agent_ipc_active) {
        os_window_set_extra_wait_fd_ex(IDX_NONE, 0);
        os_window_set_extra_wait_handle(0);
        os_ipc_close(&app->agent_ipc);
        app->agent_ipc_active = 0;
    }
    os_instance_release(&app->instance_lock);
    if (os_self_replace_and_restart(app->updater.staged_path)) return 1;
    note_upd_clear_pending(app->cache_dir);
    return 0;
}
