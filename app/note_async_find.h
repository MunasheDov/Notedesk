#pragma once

/*
 * app/note_async_find.h — Off-UI-Thread Background Find & Match Counter (Pure C11).
 *
 * Lazily spawns a single persistent worker thread on the first large-file (>2 MB) search,
 * cancels stale keystrokes every 256 KB (<0.5 ms), and falls back cleanly to synchronous
 * counting under mock test_core builds where os_thread_spawn returns {0}.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_regex.h"
#include "app/note_v3_ext.h"
#include "app/note_ui.h"

void note_async_find_free(NoteApp *app);

enum {
    NAF_LARGE_FILE_BYTES  = 2 * 1024 * 1024,
    NAF_MAX_SCAN_BYTES    = 64 * 1024 * 1024,
    NAF_CANCEL_STEP_BYTES = 256 * 1024,
    NAF_QUERY_CAP         = BASE_TEXTBOX_CAP,
    NAF_UTF8_BOM_LEN      = 3,
    NAF_HASH_CASE         = 1u,
    NAF_HASH_WORD         = 2u,
    NAF_HASH_REGEX        = 4u,
};

typedef struct {
    u64        tab_uid;
    u64        edit_gen;
    b32        truncated;
    OS_FileMap map;
    u8        *buf;
    const u8  *data;
    i64        data_len;
    i32        refs;
} NafSnap;

typedef struct {
    u64        gen;
    u64        tab_uid;
    u64        edit_gen;
    u64        query_hash;
    i64        cursor;
    b32        case_sens;
    b32        whole_word;
    b32        regex;
    b32        truncated;
    NafSnap   *snap;
    const u8  *data;
    i64        data_len;
    isize      query_len;
    char       query[NAF_QUERY_CAP];
} NafJob;

typedef struct {
    u64  gen;
    u64  tab_uid;
    u64  edit_gen;
    u64  query_hash;
    i32  match_count;
    b32  capped;
    b32  bad_regex;
    i64  first_match_off;
    char regex_err[ERR_CAP];
} NafResult;

typedef struct {
    OS_Mutex  mu;
    OS_Cond   cv;
    OS_Thread thread;
    b32       thread_tried;
    b32       thread_running;
    b32       shutdown;

    u64       active_gen;
    u64       active_tab_uid;
    u64       active_edit_gen;
    u64       active_query_hash;
    b32       pending;
    b32       working;
    NafJob    req;
    NafSnap  *cached_snap;

    b32       result_ready;
    NafResult res;
    i64       last_first_match_off;
} NoteAsyncFind;

static inline u64 naf_query_hash(Str q, b32 case_sens, b32 whole_word, b32 regex) {
    return hash64_bytes(q.data, q.len) ^
           (case_sens ? (u64)NAF_HASH_CASE : 0u) ^
           (whole_word ? (u64)NAF_HASH_WORD : 0u) ^
           (regex ? (u64)NAF_HASH_REGEX : 0u);
}

static inline b32 naf_is_word_byte(u8 b) {
    return (ascii_is_alnum(b) || b == '_' || b >= (u8)UTF8_ASCII_LIMIT) ? 1 : 0;
}

static b32 naf_buf_match_at(const u8 *hay, const u8 *needle, isize nlen, b32 case_sens) {
    if (case_sens) return mem_eq(hay, needle, (usize)nlen);
    for (isize i = 0; i < nlen; ++i) {
        if (ascii_lower(hay[i]) != ascii_lower(needle[i])) return 0;
    }
    return 1;
}

static b32 naf_whole_word_ok(const u8 *data, i64 len, i64 lo, i64 hi, Str query) {
    if (!query.data || query.len <= 0) return 1;
    if (naf_is_word_byte(query.data[0]) && lo > 0 && naf_is_word_byte(data[lo - 1])) {
        return 0;
    }
    if (naf_is_word_byte(query.data[query.len - 1]) && hi < len && naf_is_word_byte(data[hi])) {
        return 0;
    }
    return 1;
}

static b32 naf_regex_word_ok(const u8 *data, i64 len, i64 lo, i64 hi) {
    if (hi <= lo) return 1;
    if (naf_is_word_byte(data[lo]) && lo > 0 && naf_is_word_byte(data[lo - 1])) return 0;
    if (naf_is_word_byte(data[hi - 1]) && hi < len && naf_is_word_byte(data[hi])) return 0;
    return 1;
}

static void naf_snap_free_now(NafSnap *s) {
    if (!s) return;
    if (s->buf) os_mem_free(s->buf);
    if (s->map.mapped) os_fs_munmap(&s->map);
    os_mem_free(s);
}

static void naf_snap_unref_locked(NafSnap *s) {
    if (!s) return;
    if (--s->refs <= 0) naf_snap_free_now(s);
}

static void naf_job_release_locked(NafJob *job) {
    if (!job) return;
    if (job->snap) {
        naf_snap_unref_locked(job->snap);
        job->snap = 0;
    }
    job->data = 0;
    job->data_len = 0;
}

static b32 naf_is_cancelled(NoteAsyncFind *af, u64 my_gen) {
    if (!af || !af->thread_running) return 0;
    os_mutex_lock(af->mu);
    b32 stop = (af->shutdown || af->active_gen != my_gen) ? 1 : 0;
    os_mutex_unlock(af->mu);
    return stop;
}

static b32 naf_scan_literal(NoteAsyncFind *af, const NafJob *job, NafResult *out) {
    Str q = str_make(job->query, job->query_len);
    const u8 *data = job->data;
    i64 len = job->data_len;
    i64 qlen = (i64)q.len;
    i32 cap = NOTE_MAX_FIND_COUNT;

    if (!data || len <= 0 || qlen <= 0 || qlen > len) {
        out->match_count = 0;
        out->capped = 0;
        out->bad_regex = 0;
        out->first_match_off = IDX_NONE;
        return 1;
    }

    u8 first = job->case_sens ? q.data[0] : ascii_lower(q.data[0]);
    i32 count = 0;
    i64 first_ge = IDX_NONE;
    i64 first_any = IDX_NONE;
    i64 pos = 0;
    i64 next_chk = (i64)NAF_CANCEL_STEP_BYTES;

    while (pos + qlen <= len && count < cap) {
        if (pos >= next_chk) {
            if (naf_is_cancelled(af, job->gen)) return 0;
            next_chk = pos + (i64)NAF_CANCEL_STEP_BYTES;
        }
        u8 b = job->case_sens ? data[pos] : ascii_lower(data[pos]);
        if (b == first && naf_buf_match_at(data + pos, q.data, q.len, job->case_sens) &&
            (!job->whole_word || naf_whole_word_ok(data, len, pos, pos + qlen, q))) {
            count++;
            if (first_any < 0) first_any = pos;
            if (first_ge < 0 && pos >= job->cursor) first_ge = pos;
            pos += qlen;
        } else {
            pos++;
        }
    }

    out->match_count = count;
    out->capped = (count >= cap || (job->truncated && count > 0)) ? 1 : 0;
    out->bad_regex = 0;
    out->first_match_off = (first_ge >= 0) ? first_ge : first_any;
    return 1;
}

static b32 naf_scan_regex(NoteAsyncFind *af, const NafJob *job, NafResult *out) {
    Str pat = str_make(job->query, job->query_len);
    BaseRegex re;
    if (!base_regex_compile(&re, pat, !job->case_sens, out->regex_err, (isize)sizeof(out->regex_err))) {
        out->match_count = 0;
        out->capped = 0;
        out->bad_regex = 1;
        out->first_match_off = IDX_NONE;
        return 1;
    }

    const u8 *data = job->data;
    i64 len = job->data_len;
    i32 cap = NOTE_MAX_FIND_COUNT;
    i32 count = 0;
    i64 first_ge = IDX_NONE;
    i64 first_any = IDX_NONE;
    i64 pos = 0;
    i64 next_chk = (i64)NAF_CANCEL_STEP_BYTES;
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];

    while (pos <= len && count < cap) {
        if (pos >= next_chk) {
            if (naf_is_cancelled(af, job->gen)) {
                base_regex_free(&re);
                return 0;
            }
            next_chk = pos + (i64)NAF_CANCEL_STEP_BYTES;
        }
        i64 lstart = pos;
        i64 lend = pos;
        while (lend < len && data[lend] != '\n' && data[lend] != '\r') lend++;
        i64 full_len = lend - lstart;
        i64 read_len = i64_min(full_len, (i64)NOTE_LINE_READ_CAP);
        Str line = (read_len > 0 && data) ? str_make(data + lstart, (isize)read_len) : STR_EMPTY;
        b32 at_end = (read_len == full_len) ? 1 : 0;

        for (isize lp = 0; lp <= line.len && count < cap;) {
            if (!base_regex_find(&re, line, lp, 1, at_end, caps, 0)) break;
            i64 m_off = lstart + (i64)caps[0].start;
            i64 m_end = lstart + (i64)caps[0].end;
            if (!job->whole_word || naf_regex_word_ok(data, len, m_off, m_end)) {
                count++;
                if (first_any < 0) first_any = m_off;
                if (first_ge < 0 && m_off >= job->cursor) first_ge = m_off;
                if (caps[0].end > caps[0].start) {
                    lp = caps[0].end;
                } else {
                    if (caps[0].start >= line.len) break;
                    lp = caps[0].start + 1;
                    while (lp < line.len && (line.data[lp] & UTF8_CONT_MASK) == UTF8_CONT_TAG) lp++;
                }
            } else {
                if (caps[0].start >= line.len) break;
                lp = caps[0].start + 1;
                while (lp < line.len && (line.data[lp] & UTF8_CONT_MASK) == UTF8_CONT_TAG) lp++;
            }
        }

        if (lend >= len) break;
        if (data[lend] == '\r' && lend + 1 < len && data[lend + 1] == '\n') pos = lend + 2;
        else pos = lend + 1;
    }

    base_regex_free(&re);
    out->match_count = count;
    out->capped = (count >= cap || (job->truncated && count > 0)) ? 1 : 0;
    out->bad_regex = 0;
    out->regex_err[0] = 0;
    out->first_match_off = (first_ge >= 0) ? first_ge : first_any;
    return 1;
}

static b32 naf_exec_job(NoteAsyncFind *af, const NafJob *job, NafResult *out) {
    mem_zero(out, sizeof(*out));
    out->gen = job->gen;
    out->tab_uid = job->tab_uid;
    out->edit_gen = job->edit_gen;
    out->query_hash = job->query_hash;
    out->first_match_off = IDX_NONE;
    return job->regex ? naf_scan_regex(af, job, out) : naf_scan_literal(af, job, out);
}

static void naf_worker_main(void *arg) {
    NoteAsyncFind *af = (NoteAsyncFind *)arg;
    if (!af) return;

    NafJob *job = (NafJob *)os_mem_calloc(1, sizeof(NafJob));
    if (!job) return;

    for (;;) {
        os_mutex_lock(af->mu);
        while (!af->shutdown && !af->pending) {
            os_cond_wait(af->cv, af->mu);
        }
        if (af->shutdown) {
            os_mutex_unlock(af->mu);
            break;
        }
        *job = af->req;
        mem_zero(&af->req, sizeof(af->req));
        af->pending = 0;
        af->working = 1;
        os_mutex_unlock(af->mu);

        NafResult res;
        b32 completed = naf_exec_job(af, job, &res);

        os_mutex_lock(af->mu);
        naf_job_release_locked(job);
        af->working = 0;
        if (completed && !af->shutdown && af->active_gen == res.gen) {
            af->res = res;
            af->result_ready = 1;
        }
        os_mutex_unlock(af->mu);
    }

    os_mem_free(job);
    os_scratch_release();
}

static NoteAsyncFind *naf_ensure_state(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    if (!v3->async_find) {
        v3->async_find = os_mem_calloc(1, sizeof(NoteAsyncFind));
    }
    return (NoteAsyncFind *)v3->async_find;
}

static b32 naf_ensure_worker(NoteAsyncFind *af) {
    if (!af) return 0;
    if (af->thread_running) return 1;
    if (af->thread_tried) return 0;
    af->thread_tried = 1;

    af->mu = os_mutex_create();
    af->cv = os_cond_create();
    if (!af->mu.h || !af->cv.h) {
        if (af->cv.h) os_cond_destroy(af->cv);
        if (af->mu.h) os_mutex_destroy(af->mu);
        af->mu.h = 0;
        af->cv.h = 0;
        return 0;
    }
    af->shutdown = 0;
    af->thread_running = 1;
    af->thread = os_thread_spawn(naf_worker_main, af);
    if (!af->thread.h) {
        af->thread_running = 0;
        os_cond_destroy(af->cv);
        os_mutex_destroy(af->mu);
        af->mu.h = 0;
        af->cv.h = 0;
        return 0;
    }
    return 1;
}

static NafSnap *naf_acquire_snapshot(NoteAsyncFind *af, const NoteTab *tab) {
    if (af->thread_running) os_mutex_lock(af->mu);
    NafSnap *hit = af->cached_snap;
    if (hit && hit->tab_uid == tab->tab_uid && hit->edit_gen == tab->doc.edit_gen) {
        hit->refs++;
        if (af->thread_running) os_mutex_unlock(af->mu);
        return hit;
    }
    if (af->thread_running) os_mutex_unlock(af->mu);

    NafSnap *s = (NafSnap *)os_mem_calloc(1, sizeof(NafSnap));
    if (!s) return 0;
    s->tab_uid = tab->tab_uid;
    s->edit_gen = tab->doc.edit_gen;
    s->refs = 2;

    i64 total = tab->doc.total_bytes;
    if (total > 0) {
        i64 scan_len = i64_min(total, (i64)NAF_MAX_SCAN_BYTES);
        s->truncated = (total > (i64)NAF_MAX_SCAN_BYTES) ? 1 : 0;
        i64 bom_off = 0;
        enum { NAF_BOM_B0 = 0xEFu, NAF_BOM_B1 = 0xBBu, NAF_BOM_B2 = 0xBFu };
        if (tab->doc.has_bom && tab->doc.orig_map.mapped && tab->doc.orig_map.data &&
            tab->doc.orig_map.size == total + (i64)NAF_UTF8_BOM_LEN &&
            tab->doc.orig_map.data[0] == NAF_BOM_B0 && tab->doc.orig_map.data[1] == NAF_BOM_B1 &&
            tab->doc.orig_map.data[2] == NAF_BOM_B2) {
            bom_off = (i64)NAF_UTF8_BOM_LEN;
        }
        b32 mapped = 0;
#ifndef _WIN32
        if (!tab->doc.dirty && !tab->doc.is_binary &&
            tab->doc.orig_map.mapped && tab->doc.orig_path[0]) {
            OS_FileMap fm = {0};
            if (os_fs_mmap_ro(tab->doc.orig_path, &fm)) {
                if (fm.data && fm.size >= bom_off && (fm.size - bom_off) == total) {
                    s->map = fm;
                    s->data = fm.data + bom_off;
                    s->data_len = scan_len;
                    mapped = 1;
                } else {
                    os_fs_munmap(&fm);
                }
            }
        }
#endif
        if (!mapped) {
            u8 *buf = (u8 *)os_mem_alloc((usize)scan_len);
            if (!buf) {
                os_mem_free(s);
                return 0;
            }
            i64 got = 0;
            if (!tab->doc.dirty && tab->doc.orig_map.mapped && tab->doc.orig_map.data &&
                tab->doc.orig_map.size >= bom_off + scan_len) {
                mem_copy(buf, tab->doc.orig_map.data + bom_off, (usize)scan_len);
                got = scan_len;
            } else {
                got = doc_read_bytes(&tab->doc, 0, buf, scan_len);
            }
            s->buf = buf;
            s->data = buf;
            s->data_len = i64_max(0, got);
        }
    }

    if (af->thread_running) os_mutex_lock(af->mu);
    if (af->cached_snap) naf_snap_unref_locked(af->cached_snap);
    af->cached_snap = s;
    if (af->thread_running) os_mutex_unlock(af->mu);
    return s;
}

static void naf_apply_result(NoteApp *app, NoteAsyncFind *af, const NafResult *res) {
    app->find_match_count = res->match_count;
    app->find_count_gen = res->edit_gen;
    app->find_count_tab_uid = res->tab_uid;
    app->find_query_hash = res->query_hash;
    app->find_count_capped = res->capped;
    app->find_regex_err = res->bad_regex;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) {
        if (res->bad_regex) cstr_copy_cstr(v3->find_regex_err_msg, ERR_CAP, res->regex_err);
        else v3->find_regex_err_msg[0] = 0;
    }
    if (af) af->last_first_match_off = res->first_match_off;
}

void note_async_find_request(NoteApp *app, NoteTab *tab, Str query,
                             b32 case_sens, b32 whole_word, b32 regex) {
    if (!app) return;
    NoteAsyncFind *af = naf_ensure_state(app);
    if (!af) return;

    if (!tab || !query.data || query.len <= 0) {
        if (af->thread_running) os_mutex_lock(af->mu);
        af->active_gen++;
        af->active_tab_uid = 0;
        af->active_edit_gen = 0;
        af->active_query_hash = 0;
        af->pending = 0;
        af->result_ready = 0;
        naf_job_release_locked(&af->req);
        if (af->thread_running) os_mutex_unlock(af->mu);
        app->find_match_count = 0;
        app->find_count_capped = 0;
        app->find_regex_err = 0;
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->find_regex_err_msg[0] = 0;
        return;
    }

    isize qlen = isize_min(query.len, (isize)NAF_QUERY_CAP - 1);
    Str q = str_make(query.data, qlen);
    u64 qh = naf_query_hash(q, case_sens, whole_word, regex);

    /* Deduplicate repeated requests for an already active/completed identical query */
    if (af->thread_running) os_mutex_lock(af->mu);
    b32 same = (af->active_tab_uid == tab->tab_uid &&
                af->active_edit_gen == tab->doc.edit_gen &&
                af->active_query_hash == qh &&
                (af->pending || af->working || af->result_ready)) ? 1 : 0;
    if (af->thread_running) os_mutex_unlock(af->mu);
    if (same) {
        app->find_query_hash = qh;
        return;
    }

    b32 use_async = (tab->doc.total_bytes > (i64)NAF_LARGE_FILE_BYTES &&
                     naf_ensure_worker(af)) ? 1 : 0;

    NafJob *job = (NafJob *)os_mem_calloc(1, sizeof(NafJob));
    if (!job) return;
    job->tab_uid = tab->tab_uid;
    job->edit_gen = tab->doc.edit_gen;
    job->query_hash = qh;
    job->cursor = i64_clamp(0, tab->doc.cursor, tab->doc.total_bytes);
    job->case_sens = case_sens ? 1 : 0;
    job->whole_word = whole_word ? 1 : 0;
    job->regex = regex ? 1 : 0;
    job->query_len = qlen;
    mem_copy(job->query, q.data, (usize)qlen);
    job->query[qlen] = 0;

    NafSnap *snap = naf_acquire_snapshot(af, tab);
    if (!snap) {
        os_mem_free(job);
        return;
    }
    job->snap = snap;
    job->data = snap->data;
    job->data_len = snap->data_len;
    job->truncated = snap->truncated;

    if (use_async) {
        os_mutex_lock(af->mu);
        af->active_gen++;
        job->gen = af->active_gen;
        af->active_tab_uid = job->tab_uid;
        af->active_edit_gen = job->edit_gen;
        af->active_query_hash = job->query_hash;
        naf_job_release_locked(&af->req);
        af->req = *job;
        af->pending = 1;
        af->result_ready = 0;
        os_cond_signal(af->cv);
        os_mutex_unlock(af->mu);
        os_mem_free(job);
        app->find_query_hash = qh;
        return;
    }

    /* Synchronous path for small files (<= 2 MB) or mock test_core builds */
    if (af->thread_running) os_mutex_lock(af->mu);
    af->active_gen++;
    job->gen = af->active_gen;
    af->active_tab_uid = job->tab_uid;
    af->active_edit_gen = job->edit_gen;
    af->active_query_hash = job->query_hash;
    af->pending = 0;
    af->result_ready = 0;
    naf_job_release_locked(&af->req);
    if (af->thread_running) os_mutex_unlock(af->mu);

    NafResult res = {0};
    (void)naf_exec_job(af, job, &res);
    if (af->thread_running) os_mutex_lock(af->mu);
    naf_job_release_locked(job);
    if (af->active_gen == res.gen) {
        af->res = res;
        af->result_ready = 1;
    }
    if (af->thread_running) os_mutex_unlock(af->mu);
    os_mem_free(job);
    naf_apply_result(app, af, &res);
}

b32 note_async_find_poll(NoteApp *app) {
    if (!app) return 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->async_find) return 0;
    NoteAsyncFind *af = (NoteAsyncFind *)v3->async_find;

    b32 has_res = 0;
    NafResult res = {0};
    if (af->thread_running) os_mutex_lock(af->mu);
    if (af->result_ready) {
        res = af->res;
        af->result_ready = 0;
        has_res = 1;
    }
    if (af->thread_running) os_mutex_unlock(af->mu);
    if (!has_res) return 0;

    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 0;
    if (res.tab_uid != tab->tab_uid || res.edit_gen != tab->doc.edit_gen ||
        res.query_hash != app->find_query_hash) {
        return 0;
    }
    naf_apply_result(app, af, &res);
    return 1;
}

b32 note_async_find_is_busy(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->async_find) return 0;
    NoteAsyncFind *af = (NoteAsyncFind *)v3->async_find;
    if (!af->thread_running) return 0;

    os_mutex_lock(af->mu);
    b32 busy = (af->pending || af->working) ? 1 : 0;
    if (busy) {
        const NoteTab *tab = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                                 ? &app->tabs[app->active_tab]
                                 : 0;
        if (!tab || af->active_tab_uid != tab->tab_uid ||
            af->active_edit_gen != tab->doc.edit_gen ||
            af->active_query_hash != app->find_query_hash) {
            busy = 0;
        }
    }
    os_mutex_unlock(af->mu);
    return busy;
}

void note_async_find_free(NoteApp *app) {
    if (!app) return;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    if (!v3 || !v3->async_find) return;
    NoteAsyncFind *af = (NoteAsyncFind *)v3->async_find;
    v3->async_find = 0;

    if (af->thread_running) {
        os_mutex_lock(af->mu);
        af->shutdown = 1;
        af->active_gen++;
        os_cond_signal(af->cv);
        os_mutex_unlock(af->mu);
        if (af->thread.h) os_thread_join(af->thread);
        af->thread.h = 0;
        af->thread_running = 0;
    }
    naf_job_release_locked(&af->req);
    if (af->cached_snap) {
        naf_snap_unref_locked(af->cached_snap);
        af->cached_snap = 0;
    }
    if (af->cv.h) os_cond_destroy(af->cv);
    if (af->mu.h) os_mutex_destroy(af->mu);
    os_mem_free(af);
}
