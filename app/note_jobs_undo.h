#pragma once

/*
 * app/note_jobs_undo.h — Persistent Background I/O Worker Pool (Pure C11).
 *
 * Included by app/note_jobs.c. Starts lazily on first queued job (zero startup cost)
 * and processes undo LZ snapshot writes (coalesced by path), atomic async file writes
 * (coalesced by path), orphan scratch pruning, and async Markdown image decoding off-thread.
 */

typedef u32 NoteIoTaskKind;
enum {
    NOTE_IO_NONE            = 0,
    NOTE_IO_UNDO_SAVE       = 1,
    NOTE_IO_WRITE_FILE      = 2,
    NOTE_IO_PRUNE_SCRATCHES = 3,
    NOTE_IO_DECODE_IMG      = 4,
};

enum {
    NOTE_IO_QUEUE_CAP       = 32,
    NOTE_IO_IMG_RES_CAP     = 32,
    NOTE_IO_IMG_MAX_BYTES   = 16 * 1024 * 1024,
    NOTE_IO_PRUNE_KEEP_CAP  = NOTE_MAX_TABS + NOTE_MAX_RECENT,
    NOTE_IO_FLUSH_POLL_MS   = 2,
};

void note_scratch_prune_dir_sync(const char *scratch_dir, const char *const *keep_paths, isize keep_count);

static const f64 NOTE_IO_FLUSH_TIMEOUT_SEC = 0.50;

typedef struct {
    NoteIoTaskKind   kind;
    char             path[PATH_CAP];
    NoteUndoSnapshot snap;
    u8              *data;
    isize            len;
    b32              fast_atomic;
    char           (*keep_paths)[PATH_CAP];
    isize            keep_count;
    i32              img_max_w;
    i32              img_max_h;
    u64              img_req_id;
} NoteIoTask;

typedef struct {
    u64             req_id;
    b32             ok;
    OS_DecodedImage img;
    i64             mtime;
    i64             fsize;
} NoteIoImgRes;

static struct {
    OS_Mutex      mu;
    OS_Cond       cv;
    OS_Cond       done_cv;
    OS_Thread     thread;
    b32           running;
    b32           stop;
    b32           flushing;
    b32           wakeup_pending;
    b32           wake_on_undo_done;
    i32           undo_pending;
    i32           write_pending;

    NoteIoTask   *queue[NOTE_IO_QUEUE_CAP];
    i32           count;

    NoteIoImgRes  img_res[NOTE_IO_IMG_RES_CAP];
    i32           img_head;
    i32           img_tail;
    i32           img_count;
} g_io;

static void note_io_task_free(NoteIoTask *t) {
    if (!t) return;
    if (t->kind == NOTE_IO_UNDO_SAVE) note_undo_free_snapshot(&t->snap);
    os_mem_free(t->data);
    os_mem_free(t->keep_paths);
    os_mem_free(t);
}

static void note_io_ensure_parent_dir(const char *path) {
    if (!path || !path[0]) return;
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    const char *sep = (s2 && (!s1 || s2 > s1)) ? s2 : s1;
    if (!sep || sep <= path) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    isize dlen = (isize)(sep - path);
    char *dir = arena_push_raw(scratch.arena, char, dlen + 1);
    mem_copy(dir, path, (usize)dlen);
    dir[dlen] = 0;
    os_fs_mkdir_p(dir);
    scratch_end(scratch);
}

static void note_io_exec_write_file(const NoteIoTask *task) {
    note_io_ensure_parent_dir(task->path);
    if (task->fast_atomic) {
        (void)os_fs_write_file_atomic_fast(task->path, task->data, task->len);
    } else {
        (void)os_fs_write_file_atomic(task->path, task->data, task->len);
    }
}

static void note_io_exec_prune_scratches(const NoteIoTask *task) {
    if (!task->path[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    const char **ptrs = 0;
    if (task->keep_paths && task->keep_count > 0) {
        ptrs = arena_push(scratch.arena, const char *, task->keep_count);
        for (isize i = 0; i < task->keep_count; ++i) ptrs[i] = task->keep_paths[i];
    }
    note_scratch_prune_dir_sync(task->path, ptrs, task->keep_count);
    scratch_end(scratch);
}

static void note_io_exec_decode_img(const NoteIoTask *task) {
    i64 fsize = 0;
    i64 mtime = 0;
    b32 is_dir = 0;
    b32 ok = 0;
    OS_DecodedImage img = {0};

    if (os_fs_stat(task->path, &fsize, &mtime, &is_dir) && !is_dir) {
        u8 *raw = 0;
        isize raw_len = 0;
        if (os_fs_read_file(task->path, NOTE_IO_IMG_MAX_BYTES, &raw, &raw_len) && raw && raw_len > 0) {
            fsize = (i64)raw_len;
            if (os_decode_image(raw, raw_len, task->img_max_w, task->img_max_h, &img) &&
                img.pixels && img.w > 0 && img.h > 0) {
                ok = 1;
            } else {
                os_decoded_image_free(&img);
            }
        }
        os_mem_free(raw);
    } else {
        mtime = 0;
        fsize = 0;
    }

    OS_DecodedImage evicted = {0};
    os_mutex_lock(g_io.mu);
    if (g_io.img_count >= NOTE_IO_IMG_RES_CAP) {
        evicted = g_io.img_res[g_io.img_head].img;
        mem_zero(&g_io.img_res[g_io.img_head], sizeof(NoteIoImgRes));
        g_io.img_head = (g_io.img_head + 1) % NOTE_IO_IMG_RES_CAP;
        g_io.img_count--;
    }
    NoteIoImgRes *dst = &g_io.img_res[g_io.img_tail];
    dst->req_id = task->img_req_id;
    dst->ok = ok;
    dst->img = img;
    dst->mtime = mtime;
    dst->fsize = fsize;
    g_io.img_tail = (g_io.img_tail + 1) % NOTE_IO_IMG_RES_CAP;
    g_io.img_count++;
    g_io.wakeup_pending = 1;
    os_mutex_unlock(g_io.mu);

    if (evicted.pixels || evicted.delays_ms) os_decoded_image_free(&evicted);
    os_wake_event_loop();
}

static void note_io_worker_main(void *arg) {
    (void)arg;
    for (;;) {
        os_mutex_lock(g_io.mu);
        while (!g_io.stop && g_io.count == 0) os_cond_wait(g_io.cv, g_io.mu);
        if (g_io.stop) {
            os_mutex_unlock(g_io.mu);
            break;
        }
        i32 pick = 0;
        if (g_io.flushing) {
            for (i32 i = 0; i < g_io.count; ++i) {
                NoteIoTaskKind k = g_io.queue[i]->kind;
                if (k == NOTE_IO_UNDO_SAVE || k == NOTE_IO_WRITE_FILE) {
                    pick = i;
                    break;
                }
            }
        }
        NoteIoTask *task = g_io.queue[pick];
        i32 tail = g_io.count - pick - 1;
        if (tail > 0) mem_move(&g_io.queue[pick], &g_io.queue[pick + 1], (usize)tail * sizeof(NoteIoTask *));
        g_io.count--;
        g_io.queue[g_io.count] = 0;
        os_mutex_unlock(g_io.mu);

        NoteIoTaskKind kind = task->kind;
        if (kind == NOTE_IO_UNDO_SAVE) (void)note_undo_write_snapshot(&task->snap, task->path);
        else if (kind == NOTE_IO_WRITE_FILE) note_io_exec_write_file(task);
        else if (kind == NOTE_IO_PRUNE_SCRATCHES) note_io_exec_prune_scratches(task);
        else if (kind == NOTE_IO_DECODE_IMG) note_io_exec_decode_img(task);
        note_io_task_free(task);

        if (kind == NOTE_IO_UNDO_SAVE || kind == NOTE_IO_WRITE_FILE) {
            b32 wake = 0;
            os_mutex_lock(g_io.mu);
            if (kind == NOTE_IO_UNDO_SAVE && g_io.undo_pending > 0) g_io.undo_pending--;
            if (g_io.write_pending > 0) g_io.write_pending--;
            if (g_io.wake_on_undo_done && g_io.count < NOTE_IO_QUEUE_CAP) {
                g_io.wake_on_undo_done = 0;
                wake = 1;
            }
            if (g_io.undo_pending == 0 || g_io.write_pending == 0) os_cond_broadcast(g_io.done_cv);
            os_mutex_unlock(g_io.mu);
            if (wake) os_wake_event_loop();
        }
    }
    os_scratch_release();
}

static b32 note_io_ensure_started(void) {
    if (g_io.running) return 1;
    mem_zero(&g_io, sizeof(g_io));
    g_io.mu = os_mutex_create();
    g_io.cv = os_cond_create();
    g_io.done_cv = os_cond_create();
    if (!g_io.mu.h || !g_io.cv.h || !g_io.done_cv.h) {
        if (g_io.done_cv.h) os_cond_destroy(g_io.done_cv);
        if (g_io.cv.h) os_cond_destroy(g_io.cv);
        if (g_io.mu.h) os_mutex_destroy(g_io.mu);
        mem_zero(&g_io, sizeof(g_io));
        return 0;
    }
    g_io.running = 1;
    g_io.thread = os_thread_spawn(note_io_worker_main, 0);
    if (!g_io.thread.h) {
        os_cond_destroy(g_io.done_cv);
        os_cond_destroy(g_io.cv);
        os_mutex_destroy(g_io.mu);
        mem_zero(&g_io, sizeof(g_io));
        return 0;
    }
    return 1;
}

static b32 note_io_take_wakeup(void) {
    if (!g_io.running) return 0;
    os_mutex_lock(g_io.mu);
    b32 woke = g_io.wakeup_pending;
    g_io.wakeup_pending = 0;
    os_mutex_unlock(g_io.mu);
    return woke;
}

static void note_io_shutdown(void) {
    if (!g_io.running) return;
    os_mutex_lock(g_io.mu);
    g_io.stop = 1;
    os_cond_broadcast(g_io.cv);
    os_cond_broadcast(g_io.done_cv);
    os_mutex_unlock(g_io.mu);
    os_thread_join(g_io.thread);
    for (i32 i = 0; i < g_io.count; ++i) {
        note_io_task_free(g_io.queue[i]);
        g_io.queue[i] = 0;
    }
    while (g_io.img_count > 0) {
        os_decoded_image_free(&g_io.img_res[g_io.img_head].img);
        g_io.img_head = (g_io.img_head + 1) % NOTE_IO_IMG_RES_CAP;
        g_io.img_count--;
    }
    os_cond_destroy(g_io.done_cv);
    os_cond_destroy(g_io.cv);
    os_mutex_destroy(g_io.mu);
    mem_zero(&g_io, sizeof(g_io));
}

b32 note_jobs_undo_save_busy(void) {
    if (!g_io.running) return 0;
    os_mutex_lock(g_io.mu);
    b32 busy = g_io.undo_pending > 0 ? 1 : 0;
    os_mutex_unlock(g_io.mu);
    return busy;
}

void note_jobs_wait_undo_save(void) {
    if (!g_io.running) return;
    os_mutex_lock(g_io.mu);
    g_io.flushing = 1;
    while (g_io.undo_pending > 0 && !g_io.stop) os_cond_wait(g_io.done_cv, g_io.mu);
    g_io.flushing = 0;
    g_io.wake_on_undo_done = 0;
    os_mutex_unlock(g_io.mu);
}

void note_jobs_flush_io(void) {
    if (!g_io.running) return;
    f64 deadline = os_now_sec() + NOTE_IO_FLUSH_TIMEOUT_SEC;
    os_mutex_lock(g_io.mu);
    g_io.flushing = 1;
    i32 pending = g_io.write_pending;
    os_mutex_unlock(g_io.mu);
    while (pending > 0 && os_now_sec() < deadline) {
        os_delay_ms(NOTE_IO_FLUSH_POLL_MS);
        os_mutex_lock(g_io.mu);
        pending = g_io.write_pending;
        os_mutex_unlock(g_io.mu);
    }
    os_mutex_lock(g_io.mu);
    g_io.flushing = 0;
    os_mutex_unlock(g_io.mu);
}

static NoteIoTask *note_io_find_queued_locked(NoteIoTaskKind kind, const char *path) {
    for (i32 i = 0; i < g_io.count; ++i) {
        NoteIoTask *q = g_io.queue[i];
        if (q->kind == kind && (!path || cstr_eq(q->path, path))) return q;
    }
    return 0;
}

b32 note_jobs_save_undo_async(const NoteDoc *d, const char *path) {
    if (!d || !d->undo || !path || !path[0]) return 0;
    if (!note_io_ensure_started()) return 0;

    NoteIoTask *task = (NoteIoTask *)os_mem_calloc(1, sizeof(NoteIoTask));
    if (!task) return 0;
    if (!note_undo_pack_snapshot(d, &task->snap)) {
        note_io_task_free(task);
        return 0;
    }
    task->kind = NOTE_IO_UNDO_SAVE;
    cstr_copy_cstr(task->path, (isize)sizeof(task->path), path);

    NoteUndoSnapshot old_snap = {0};
    b32 replaced = 0;
    b32 queued = 0;
    os_mutex_lock(g_io.mu);
    NoteIoTask *dup = note_io_find_queued_locked(NOTE_IO_UNDO_SAVE, task->path);
    if (dup) {
        old_snap = dup->snap;
        dup->snap = task->snap;
        mem_zero(&task->snap, sizeof(task->snap));
        replaced = 1;
        queued = 1;
    } else if (g_io.count < NOTE_IO_QUEUE_CAP) {
        g_io.queue[g_io.count++] = task;
        g_io.undo_pending++;
        g_io.write_pending++;
        os_cond_signal(g_io.cv);
        queued = 1;
    } else {
        g_io.wake_on_undo_done = 1;
    }
    os_mutex_unlock(g_io.mu);

    if (replaced) {
        note_undo_free_snapshot(&old_snap);
        os_mem_free(task);
    } else if (!queued) {
        note_io_task_free(task);
    }
    return queued;
}

b32 note_jobs_write_file_async(const char *path, const u8 *data, isize len, b32 fast_atomic) {
    if (!path || !path[0] || len < 0 || (len > 0 && !data)) return 0;
    if (!note_io_ensure_started()) return 0;

    NoteIoTask *task = (NoteIoTask *)os_mem_calloc(1, sizeof(NoteIoTask));
    if (!task) return 0;
    if (len > 0) {
        task->data = (u8 *)os_mem_alloc((usize)len);
        if (!task->data) {
            os_mem_free(task);
            return 0;
        }
        mem_copy(task->data, data, (usize)len);
    }
    task->kind = NOTE_IO_WRITE_FILE;
    task->len = len;
    task->fast_atomic = fast_atomic ? 1 : 0;
    cstr_copy_cstr(task->path, (isize)sizeof(task->path), path);

    u8 *old_data = 0;
    b32 replaced = 0;
    b32 queued = 0;
    os_mutex_lock(g_io.mu);
    NoteIoTask *dup = note_io_find_queued_locked(NOTE_IO_WRITE_FILE, task->path);
    if (dup) {
        old_data = dup->data;
        dup->data = task->data;
        dup->len = task->len;
        dup->fast_atomic = (dup->fast_atomic && task->fast_atomic) ? 1 : 0;
        task->data = 0;
        replaced = 1;
        queued = 1;
    } else if (g_io.count < NOTE_IO_QUEUE_CAP) {
        g_io.queue[g_io.count++] = task;
        g_io.write_pending++;
        os_cond_signal(g_io.cv);
        queued = 1;
    }
    os_mutex_unlock(g_io.mu);

    if (replaced) {
        os_mem_free(old_data);
        os_mem_free(task);
    } else if (!queued) {
        note_io_task_free(task);
    }
    return queued;
}

void note_jobs_prune_scratches_async(const char *scratch_dir, const char *const *keep_paths,
                                     isize keep_count) {
    if (!scratch_dir || !scratch_dir[0]) return;
    if (!note_io_ensure_started()) return;

    NoteIoTask *task = (NoteIoTask *)os_mem_calloc(1, sizeof(NoteIoTask));
    if (!task) return;
    task->kind = NOTE_IO_PRUNE_SCRATCHES;
    cstr_copy_cstr(task->path, (isize)sizeof(task->path), scratch_dir);

    isize clamped = (keep_paths && keep_count > 0)
                        ? isize_min(keep_count, (isize)NOTE_IO_PRUNE_KEEP_CAP)
                        : 0;
    if (clamped > 0) {
        task->keep_paths = (char (*)[PATH_CAP])os_mem_calloc((usize)clamped, PATH_CAP);
        if (!task->keep_paths) {
            os_mem_free(task);
            return;
        }
        isize out_n = 0;
        for (isize i = 0; i < clamped; ++i) {
            if (keep_paths[i] && keep_paths[i][0]) {
                cstr_copy_cstr(task->keep_paths[out_n], PATH_CAP, keep_paths[i]);
                out_n++;
            }
        }
        task->keep_count = out_n;
    }

    b32 queued = 0;
    os_mutex_lock(g_io.mu);
    if (!note_io_find_queued_locked(NOTE_IO_PRUNE_SCRATCHES, 0) && g_io.count < NOTE_IO_QUEUE_CAP) {
        g_io.queue[g_io.count++] = task;
        os_cond_signal(g_io.cv);
        queued = 1;
    }
    os_mutex_unlock(g_io.mu);
    if (!queued) note_io_task_free(task);
}

b32 note_jobs_decode_img_async(const char *path, i32 max_w, i32 max_h, u64 req_id) {
    if (!path || !path[0]) return 0;
    if (!note_io_ensure_started()) return 0;

    NoteIoTask *task = (NoteIoTask *)os_mem_calloc(1, sizeof(NoteIoTask));
    if (!task) return 0;
    task->kind = NOTE_IO_DECODE_IMG;
    task->img_max_w = max_w;
    task->img_max_h = max_h;
    task->img_req_id = req_id;
    cstr_copy_cstr(task->path, (isize)sizeof(task->path), path);

    b32 queued = 0;
    os_mutex_lock(g_io.mu);
    if (g_io.count < NOTE_IO_QUEUE_CAP) {
        g_io.queue[g_io.count++] = task;
        os_cond_signal(g_io.cv);
        queued = 1;
    }
    os_mutex_unlock(g_io.mu);
    if (!queued) note_io_task_free(task);
    return queued;
}

b32 note_jobs_poll_img(u64 *out_req_id, b32 *out_ok, OS_DecodedImage *out_img,
                       i64 *out_mtime, i64 *out_fsize) {
    if (!g_io.running) return 0;
    NoteIoImgRes res = {0};
    b32 got = 0;
    os_mutex_lock(g_io.mu);
    if (g_io.img_count > 0) {
        res = g_io.img_res[g_io.img_head];
        mem_zero(&g_io.img_res[g_io.img_head], sizeof(NoteIoImgRes));
        g_io.img_head = (g_io.img_head + 1) % NOTE_IO_IMG_RES_CAP;
        g_io.img_count--;
        got = 1;
    }
    os_mutex_unlock(g_io.mu);
    if (!got) return 0;
    if (out_req_id) *out_req_id = res.req_id;
    if (out_ok) *out_ok = res.ok;
    if (out_img) *out_img = res.img;
    else os_decoded_image_free(&res.img);
    if (out_mtime) *out_mtime = res.mtime;
    if (out_fsize) *out_fsize = res.fsize;
    return 1;
}
