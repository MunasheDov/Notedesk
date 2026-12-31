#pragma once

/*
 * Linux FS & Native Open Dialog Extensions (included by platform/os_linux_sys.c).
 * Implements: os_dialog_open_file, os_fs_mmap_ro/munmap/prefetch, streaming atomic
 * writer (os_fs_writer_*), and os_get_cli_args.
 */

#include <sys/mman.h>
#include <sys/file.h>

enum {
    LINUX_MMAP_PREFETCH_PAGE    = 4096,
    LINUX_CMDLINE_MAX_KB        = 64,
    LINUX_WRITER_SUFFIX_RESERVE = 32,
};

b32 os_dialog_open_file(const char *title, const char *initial_dir,
                        char *out_path, isize out_cap) {
    if (!out_path || out_cap <= 1) return 0;
    out_path[0] = 0;

    const char *t = (title && title[0]) ? title : "Open File";
    char init_path[LINUX_FS_PATH_CAP];
    if (initial_dir && initial_dir[0]) {
        isize dlen = cstr_len(initial_dir);
        if (dlen > 0 && initial_dir[dlen - 1] == '/') {
            cstr_copy_cstr(init_path, (isize)sizeof(init_path), initial_dir);
        } else {
            cstr_fmt(init_path, (isize)sizeof(init_path), "%s/", initial_dir);
        }
    } else {
        init_path[0] = 0;
    }

    char title_arg[LINUX_DIALOG_TITLE_CAP];
    char fname_arg[LINUX_DIALOG_ARG_CAP];
    cstr_fmt(title_arg, (isize)sizeof(title_arg), "--title=%s", t);
    cstr_fmt(fname_arg, (isize)sizeof(fname_arg), "--filename=%s", init_path);

    const char *zen_argv[] = {
        "zenity", "--file-selection", title_arg, init_path[0] ? fname_arg : 0, 0
    };
    i32 rc = linux_run_dialog_cmd(zen_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    if (rc == LINUX_DIALOG_EXIT_CANCEL || rc == LINUX_DIALOG_EXIT_TIMEOUT) {
        out_path[0] = 0;
        return 0;
    }

    const char *kd_argv[] = {
        "kdialog", "--getopenfilename", init_path[0] ? init_path : ".", "--title", t, 0
    };
    rc = linux_run_dialog_cmd(kd_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    if (rc != LINUX_EXIT_EXEC_FAIL) {
        out_path[0] = 0;
        return 0;
    }

    const char *qa_argv[] = {
        "qarma", "--file-selection", title_arg, init_path[0] ? fname_arg : 0, 0
    };
    rc = linux_run_dialog_cmd(qa_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    if (rc != LINUX_EXIT_EXEC_FAIL) {
        out_path[0] = 0;
        return 0;
    }

    const char *yad_argv[] = {
        "yad", "--file", title_arg, init_path[0] ? fname_arg : 0, 0
    };
    rc = linux_run_dialog_cmd(yad_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    out_path[0] = 0;
    return 0;
}

b32 os_fs_mmap_ro(const char *path, OS_FileMap *out) {
    if (!path || !path[0] || !out) return 0;
    mem_zero(out, sizeof(*out));
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) {
        close(fd);
        return 0;
    }
    i64 sz = (i64)st.st_size;
    if (sz == 0) {
        close(fd);
        out->data = 0;
        out->size = 0;
        out->mapped = 1;
        return 1;
    }
    void *p = mmap(0, (usize)sz, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (p == MAP_FAILED) return 0;
    out->data = (const u8 *)p;
    out->size = sz;
    out->mapped = 1;
    return 1;
}

void os_fs_munmap(OS_FileMap *m) {
    if (!m) return;
    if (m->mapped && m->data && m->size > 0) {
        munmap((void *)(uptr)m->data, (usize)m->size);
    }
    mem_zero(m, sizeof(*m));
}

void os_fs_mmap_prefetch(const OS_FileMap *m, i64 offset, i64 len) {
    if (!m || !m->mapped || !m->data || m->size <= 0 || len <= 0) return;
    if (offset < 0) offset = 0;
    if (offset >= m->size) return;
    if (offset + len > m->size) len = m->size - offset;
    i64 aligned = offset & ~((i64)LINUX_MMAP_PREFETCH_PAGE - 1);
    i64 alen = len + (offset - aligned);
    (void)madvise((void *)((uptr)m->data + (usize)aligned), (usize)alen, MADV_WILLNEED);
}

b32 os_fs_writer_open(OS_FileWriter *w, const char *dst_path) {
    if (!w || !dst_path || !dst_path[0]) return 0;
    if (cstr_len(dst_path) + LINUX_WRITER_SUFFIX_RESERVE >= (isize)sizeof(w->tmp_path)) {
        return 0;
    }
    mem_zero(w, sizeof(*w));
    cstr_copy_cstr(w->dst_path, (isize)sizeof(w->dst_path), dst_path);

    const char *slash = cstr_find_last_char(dst_path, '/');
    if (slash && slash > dst_path) {
        char parent[LINUX_FS_PATH_CAP];
        isize plen = isize_min((isize)(slash - dst_path), (isize)sizeof(parent) - 1);
        mem_copy(parent, dst_path, (usize)plen);
        parent[plen] = 0;
        os_fs_mkdir_p(parent);
    }

    static u32 s_writer_seq = 0;
    int fd = -1;
    for (i32 tries = 0; tries < LINUX_ATOMIC_WRITE_TRIES; ++tries) {
        u32 seq = __atomic_add_fetch(&s_writer_seq, 1u, __ATOMIC_RELAXED);
        cstr_fmt(w->tmp_path, (isize)sizeof(w->tmp_path), "%s.tmp.%u.%u",
                 dst_path, (u32)getpid(), seq);
        fd = open(w->tmp_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, LINUX_FILE_MODE);
        if (fd >= 0 || errno != EEXIST) break;
    }
    if (fd < 0) {
        mem_zero(w, sizeof(*w));
        return 0;
    }
    w->h = (void *)(isize)(fd + 1);
    w->open = 1;
    w->failed = 0;
    return 1;
}

b32 os_fs_writer_write(OS_FileWriter *w, const u8 *data, isize len) {
    if (!w || !w->open || w->failed) return 0;
    if (len <= 0) return 1;
    if (!data) {
        w->failed = 1;
        return 0;
    }
    int fd = (int)((isize)w->h - 1);
    if (!linux_write_all(fd, data, len)) {
        w->failed = 1;
        return 0;
    }
    return 1;
}

b32 os_fs_writer_commit(OS_FileWriter *w) {
    if (!w || !w->open) return 0;
    int fd = (int)((isize)w->h - 1);
    b32 ok = !w->failed;
    if (close(fd) != 0) ok = 0;
    w->open = 0;
    w->h = 0;
    if (!ok) {
        unlink(w->tmp_path);
        return 0;
    }
    if (rename(w->tmp_path, w->dst_path) != 0) {
        unlink(w->tmp_path);
        return 0;
    }
    return 1;
}

void os_fs_writer_abort(OS_FileWriter *w) {
    if (!w) return;
    if (w->open) {
        int fd = (int)((isize)w->h - 1);
        close(fd);
        unlink(w->tmp_path);
    }
    mem_zero(w, sizeof(*w));
}

static void linux_mkdir_parent_of(const char *path) {
    const char *sep = cstr_find_last_char(path, '/');
    if (!sep || sep <= path) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *dir = arena_push(scratch.arena, char, PATH_CAP);
    isize dlen = (isize)(sep - path);
    if (dlen > 0 && dlen < PATH_CAP) {
        cstr_copy(dir, PATH_CAP, str_make(path, dlen));
        os_fs_mkdir_p(dir);
    }
    scratch_end(scratch);
}

b32 os_instance_acquire(const char *lock_path, OS_InstanceLock *out_lock) {
    if (out_lock) mem_zero(out_lock, sizeof(*out_lock));
    if (!lock_path || !lock_path[0]) return 1;
    int fd = open(lock_path, O_CREAT | O_RDWR | O_CLOEXEC, LINUX_FILE_MODE);
    if (fd < 0 && errno == ENOENT) {
        linux_mkdir_parent_of(lock_path);
        fd = open(lock_path, O_CREAT | O_RDWR | O_CLOEXEC, LINUX_FILE_MODE);
    }
    if (fd < 0) return 1;

    b32 is_primary = 1;
    if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
        (void)flock(fd, LOCK_SH | LOCK_NB);
    } else if (errno == EWOULDBLOCK || errno == EAGAIN) {
        is_primary = 0;
        (void)flock(fd, LOCK_SH | LOCK_NB);
    }
    if (out_lock) {
        out_lock->h = (void *)(isize)(fd + 1);
        out_lock->held = 1;
    } else {
        close(fd);
    }
    return is_primary;
}

void os_instance_release(OS_InstanceLock *lock) {
    if (!lock) return;
    if (lock->held && lock->h) {
        int fd = (int)((isize)lock->h - 1);
        if (fd >= 0) close(fd);
    }
    mem_zero(lock, sizeof(*lock));
}

void os_fast_exit(i32 code) {
    pid_t pid = __atomic_load_n(&g_linux_dialog_pid, __ATOMIC_ACQUIRE);
    if (pid > 0) {
        kill(pid, SIGTERM);
    }
    _exit((int)code);
}

isize os_get_cli_args(Arena *a, Str *out_args, isize max_args) {
    if (!a || !out_args || max_args <= 0) return 0;
    u8 *buf = 0;
    isize len = 0;
    if (!os_fs_read_file("/proc/self/cmdline", KB(LINUX_CMDLINE_MAX_KB), &buf, &len) || !buf || len <= 0) {
        os_mem_free(buf);
        return 0;
    }
    isize count = 0;
    isize pos = 0;
    b32 skipped_exe = 0;
    while (pos < len && count < max_args) {
        isize end = pos;
        while (end < len && buf[end] != 0) end++;
        isize alen = end - pos;
        if (!skipped_exe) {
            skipped_exe = 1;
        } else if (alen > 0) {
            out_args[count++] = str_clone(a, str_make(buf + pos, alen));
        }
        pos = end + 1;
    }
    os_mem_free(buf);
    return count;
}
