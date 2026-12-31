#pragma once

/*
 * app/note_jobs_undo.h — Non-Blocking Async Background Undo Disk Save (Pure C11).
 *
 * Included by app/note_jobs.c. Captures a self-contained NoteUndoSnapshot on the UI thread
 * (~1-2 ms) and runs LZ compression + atomic disk write on a background worker thread so
 * multi-MB undo flushes never stall the UI frame loop.
 */

typedef struct {
    NoteUndoSnapshot snap;
    char             path[PATH_CAP];
} NoteUndoSaveJob;

static struct {
    OS_Mutex  mu;
    OS_Cond   cv;
    OS_Thread thread;
    b32       inited;
    b32       busy;
    b32       wake_on_done;
} g_undo_save;

static b32 note_undo_save_ensure_init(void) {
    if (g_undo_save.inited) return 1;
    mem_zero(&g_undo_save, sizeof(g_undo_save));
    g_undo_save.mu = os_mutex_create();
    g_undo_save.cv = os_cond_create();
    if (!g_undo_save.mu.h || !g_undo_save.cv.h) {
        if (g_undo_save.cv.h) os_cond_destroy(g_undo_save.cv);
        if (g_undo_save.mu.h) os_mutex_destroy(g_undo_save.mu);
        mem_zero(&g_undo_save, sizeof(g_undo_save));
        return 0;
    }
    g_undo_save.inited = 1;
    return 1;
}

static void note_undo_save_worker_main(void *arg) {
    NoteUndoSaveJob *job = (NoteUndoSaveJob *)arg;
    if (job) {
        (void)note_undo_write_snapshot(&job->snap, job->path);
        os_mem_free(job);
    }
    b32 wake = 0;
    os_mutex_lock(g_undo_save.mu);
    g_undo_save.busy = 0;
    if (g_undo_save.wake_on_done) {
        g_undo_save.wake_on_done = 0;
        wake = 1;
    }
    os_cond_broadcast(g_undo_save.cv);
    os_mutex_unlock(g_undo_save.mu);
    if (wake) os_wake_event_loop();
    os_scratch_release();
}

b32 note_jobs_undo_save_busy(void) {
    if (!g_undo_save.inited) return 0;
    os_mutex_lock(g_undo_save.mu);
    b32 busy = g_undo_save.busy;
    os_mutex_unlock(g_undo_save.mu);
    return busy;
}

void note_jobs_wait_undo_save(void) {
    if (!g_undo_save.inited) return;
    os_mutex_lock(g_undo_save.mu);
    while (g_undo_save.busy) os_cond_wait(g_undo_save.cv, g_undo_save.mu);
    OS_Thread th = g_undo_save.thread;
    g_undo_save.thread.h = 0;
    g_undo_save.wake_on_done = 0;
    os_mutex_unlock(g_undo_save.mu);
    if (th.h) os_thread_join(th);
}

static void note_undo_save_shutdown(void) {
    if (!g_undo_save.inited) return;
    note_jobs_wait_undo_save();
    os_cond_destroy(g_undo_save.cv);
    os_mutex_destroy(g_undo_save.mu);
    mem_zero(&g_undo_save, sizeof(g_undo_save));
}

b32 note_jobs_save_undo_async(const NoteDoc *d, const char *path) {
    if (!d || !d->undo || !path || !path[0]) return 0;
    if (!note_undo_save_ensure_init()) return 0;

    os_mutex_lock(g_undo_save.mu);
    if (g_undo_save.busy) {
        g_undo_save.wake_on_done = 1;
        os_mutex_unlock(g_undo_save.mu);
        return 0;
    }
    OS_Thread prev_th = g_undo_save.thread;
    g_undo_save.thread.h = 0;
    g_undo_save.busy = 1;
    os_mutex_unlock(g_undo_save.mu);

    if (prev_th.h) os_thread_join(prev_th);

    NoteUndoSaveJob *job = (NoteUndoSaveJob *)os_mem_calloc(1, sizeof(NoteUndoSaveJob));
    if (!job || !note_undo_pack_snapshot(d, &job->snap)) {
        if (job) note_undo_free_snapshot(&job->snap);
        os_mem_free(job);
        os_mutex_lock(g_undo_save.mu);
        g_undo_save.busy = 0;
        os_cond_broadcast(g_undo_save.cv);
        os_mutex_unlock(g_undo_save.mu);
        return 0;
    }
    cstr_copy_cstr(job->path, (isize)sizeof(job->path), path);

    os_mutex_lock(g_undo_save.mu);
    OS_Thread th = os_thread_spawn(note_undo_save_worker_main, job);
    if (!th.h) {
        g_undo_save.busy = 0;
        os_cond_broadcast(g_undo_save.cv);
        os_mutex_unlock(g_undo_save.mu);
        note_undo_free_snapshot(&job->snap);
        os_mem_free(job);
        return 0;
    }
    g_undo_save.thread = th;
    os_mutex_unlock(g_undo_save.mu);
    return 1;
}
