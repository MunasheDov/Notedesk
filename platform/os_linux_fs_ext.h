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
    char init_path[LINUX_FS_PATH_CAP] = {0};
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

enum {
    LINUX_MMAP_COPY_MAX   = 64 * 1024 * 1024,
    LINUX_VFS_READ_MAX    = 1 * 1024 * 1024,
    LINUX_POSIX_MODE_MASK = 07777,
};

b32 os_fs_mmap_ro(const char *path, OS_FileMap *out) {
    if (!path || !path[0] || !out) {
        linux_fs_set_err(OS_FS_NOT_FOUND);
        return 0;
    }
    mem_zero(out, sizeof(*out));
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        linux_fs_set_errno(errno);
        return 0;
    }
    struct stat st;
    if (fstat(fd, &st) != 0) {
        linux_fs_set_errno(errno);
        close(fd);
        return 0;
    }
    if (S_ISDIR(st.st_mode)) {
        linux_fs_set_err(OS_FS_IS_DIR);
        close(fd);
        return 0;
    }
    if (!S_ISREG(st.st_mode) || st.st_size < 0) {
        linux_fs_set_err(OS_FS_IO_ERROR);
        close(fd);
        return 0;
    }
    i64 sz = (i64)st.st_size;
    if (sz == 0) {
        /* Try reading virtual files (e.g. /proc) that report st_size == 0 */
        u8 *vbuf = (u8 *)os_mem_alloc((usize)LINUX_VFS_READ_MAX);
        isize got = vbuf ? linux_read_all(fd, vbuf, LINUX_VFS_READ_MAX) : 0;
        close(fd);
        if (got > 0) {
            out->data = vbuf;
            out->size = (i64)got;
            out->mapped = 0;
        } else {
            if (vbuf) os_mem_free(vbuf);
            out->data = 0;
            out->size = 0;
            out->mapped = 0;
        }
        linux_fs_set_err(OS_FS_OK);
        return 1;
    }
    /* Copy files <= 64 MB into heap RAM and close fd immediately: eliminates SIGBUS on external truncation */
    if (sz <= (i64)LINUX_MMAP_COPY_MAX) {
        u8 *buf = (u8 *)os_mem_alloc((usize)sz);
        if (buf) {
            isize got = linux_read_all(fd, buf, (isize)sz);
            close(fd);
            if (got >= 0) {
                out->data = buf;
                out->size = (i64)got;
                out->mapped = 0;
                linux_fs_set_err(OS_FS_OK);
                return 1;
            }
            os_mem_free(buf);
            linux_fs_set_errno(errno);
            return 0;
        }
    }
    void *p = mmap(0, (usize)sz, PROT_READ, MAP_PRIVATE, fd, 0);
    int saved_err = errno;
    close(fd);
    if (p == MAP_FAILED) {
        linux_fs_set_errno(saved_err);
        return 0;
    }
    out->data = (const u8 *)p;
    out->size = sz;
    out->mapped = 1;
    linux_fs_set_err(OS_FS_OK);
    return 1;
}

void os_fs_munmap(OS_FileMap *m) {
    if (!m) return;
    if (m->mapped && m->data && m->size > 0) {
        munmap((void *)(uptr)m->data, (usize)m->size);
    } else if (!m->mapped && m->data) {
        os_mem_free((void *)(uptr)m->data);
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
    if (!w || !dst_path || !dst_path[0]) {
        linux_fs_set_err(OS_FS_NOT_FOUND);
        return 0;
    }
    mem_zero(w, sizeof(*w));

    /* Resolve symlink target so atomic rename updates the target instead of replacing the symlink */
    char resolved[LINUX_FS_PATH_CAP];
    const char *eff_dst = dst_path;
    struct stat lst;
    if (lstat(dst_path, &lst) == 0 && S_ISLNK(lst.st_mode)) {
        char *rp = realpath(dst_path, 0);
        if (rp) {
            if (rp[0]) {
                cstr_copy_cstr(resolved, (isize)sizeof(resolved), rp);
                eff_dst = resolved;
            }
            free(rp);
        }
    }

    if (cstr_len(eff_dst) + LINUX_WRITER_SUFFIX_RESERVE >= (isize)sizeof(w->tmp_path)) {
        linux_fs_set_err(OS_FS_NAME_TOO_LONG);
        return 0;
    }

    /* Preserve existing POSIX permissions and refuse silent overwrite of read-only files */
    mode_t want_mode = (mode_t)LINUX_FILE_MODE;
    b32 had_existing = 0;
    struct stat dst_st;
    if (stat(eff_dst, &dst_st) == 0) {
        if (S_ISDIR(dst_st.st_mode)) {
            linux_fs_set_err(OS_FS_IS_DIR);
            return 0;
        }
        if (access(eff_dst, W_OK) != 0 && (errno == EACCES || errno == EROFS)) {
            linux_fs_set_err(OS_FS_READONLY);
            return 0;
        }
        want_mode = (mode_t)(dst_st.st_mode & (mode_t)LINUX_POSIX_MODE_MASK);
        had_existing = 1;
    }

    cstr_copy_cstr(w->dst_path, (isize)sizeof(w->dst_path), eff_dst);

    const char *slash = cstr_find_last_char(eff_dst, '/');
    if (slash && slash > eff_dst) {
        char parent[LINUX_FS_PATH_CAP];
        isize plen = isize_min((isize)(slash - eff_dst), (isize)sizeof(parent) - 1);
        mem_copy(parent, eff_dst, (usize)plen);
        parent[plen] = 0;
        os_fs_mkdir_p(parent);
    }

    static u32 s_writer_seq = 0;
    int fd = -1;
    int last_err = 0;
    for (i32 tries = 0; tries < LINUX_ATOMIC_WRITE_TRIES; ++tries) {
        u32 seq = __atomic_add_fetch(&s_writer_seq, 1u, __ATOMIC_RELAXED);
        cstr_fmt(w->tmp_path, (isize)sizeof(w->tmp_path), "%s.tmp.%u.%u",
                 eff_dst, (u32)getpid(), seq);
        fd = open(w->tmp_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, want_mode);
        if (fd >= 0) break;
        last_err = errno;
        if (last_err != EEXIST) break;
    }
    if (fd < 0) {
        linux_fs_set_errno(last_err);
        mem_zero(w, sizeof(*w));
        return 0;
    }
    if (had_existing) (void)fchmod(fd, want_mode);
    w->h = (void *)(isize)(fd + 1);
    w->open = 1;
    w->failed = 0;
    linux_fs_set_err(OS_FS_OK);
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
        linux_fs_set_errno(errno);
        w->failed = 1;
        return 0;
    }
    return 1;
}

b32 os_fs_writer_commit(OS_FileWriter *w) {
    if (!w || !w->open) return 0;
    int fd = (int)((isize)w->h - 1);
    b32 ok = !w->failed;
    if (ok && fsync(fd) != 0 && errno != EINVAL && errno != EROFS) {
        linux_fs_set_errno(errno);
        ok = 0;
    }
    if (close(fd) != 0 && ok) {
        linux_fs_set_errno(errno);
        ok = 0;
    }
    w->open = 0;
    w->h = 0;
    if (!ok) {
        unlink(w->tmp_path);
        return 0;
    }
    if (rename(w->tmp_path, w->dst_path) != 0) {
        linux_fs_set_errno(errno);
        unlink(w->tmp_path);
        return 0;
    }
    linux_fs_set_err(OS_FS_OK);
    return 1;
}

b32 os_fs_rename(const char *old_path, const char *new_path) {
    if (!old_path || !old_path[0] || !new_path || !new_path[0]) {
        linux_fs_set_err(OS_FS_IO_ERROR);
        return 0;
    }
    if (rename(old_path, new_path) != 0) {
        linux_fs_set_errno(errno);
        return 0;
    }
    linux_fs_set_err(OS_FS_OK);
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
    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    isize cap = KB(LINUX_CMDLINE_MAX_KB);
    u8 *buf = (u8 *)os_mem_alloc((usize)cap);
    if (!buf) {
        close(fd);
        return 0;
    }
    isize len = 0;
    while (len < cap) {
        isize r = (isize)read(fd, buf + len, (usize)(cap - len));
        if (r > 0) len += (isize)r;
        else if (r < 0 && errno == EINTR) continue;
        else break;
    }
    close(fd);
    if (len <= 0) {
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

/* ---- Default Apps, Printing, Process Helpers (Zero app-domain refs) ---- */

static void linux_redirect_stdio_devnull(void) {
    int dn = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (dn >= 0) {
        dup2(dn, STDIN_FILENO);
        dup2(dn, STDOUT_FILENO);
        dup2(dn, STDERR_FILENO);
        if (dn > STDERR_FILENO) close(dn);
    }
}

static b32 linux_exec_argv_sync(const char *const *argv) {
    pid_t p = fork();
    if (p < 0) return 0;
    if (p == 0) {
        execvp(argv[0], (char *const *)argv);
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
    return (WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 1 : 0;
}

static void linux_update_desktop_db_async(const char *apps_dir) {
    if (!apps_dir || !apps_dir[0]) return;
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        pid_t gc = fork();
        if (gc != 0) _exit(0);
        setsid();
        linux_redirect_stdio_devnull();
        linux_close_extra_fds();
        execlp("update-desktop-database", "update-desktop-database", apps_dir, (char *)0);
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
}

static void linux_defapp_write_kio_menu(Arena *a, const char *data_home, const char *slug,
                                        const char *app_name, const char *exec_esc) {
    char *kio_dir = arena_push(a, char, LINUX_FS_PATH_CAP);
    char *kio_srv = arena_push(a, char, LINUX_FS_PATH_CAP);
    char *kio_file = arena_push(a, char, LINUX_FS_PATH_CAP);
    char *kio_body = arena_push(a, char, LINUX_ASSOC_BODY_CAP);
    cstr_fmt(kio_dir, LINUX_FS_PATH_CAP, "%s/kio", data_home);
    cstr_fmt(kio_srv, LINUX_FS_PATH_CAP, "%s/kio/servicemenus", data_home);
    struct stat ksb = {0};
    if (stat(kio_srv, &ksb) != 0 && stat(kio_dir, &ksb) != 0) return;
    os_fs_mkdir_p(kio_srv);
    cstr_fmt(kio_file, LINUX_FS_PATH_CAP, "%s/%s.desktop", kio_srv, slug);
    isize klen = cstr_fmt(
        kio_body, LINUX_ASSOC_BODY_CAP,
        "[Desktop Entry]\n"
        "Type=Service\n"
        "MimeType=all/allfiles;\n"
        "Actions=edit;\n"
        "X-KDE-Priority=TopLevel\n"
        "\n"
        "[Desktop Action edit]\n"
        "Name=Edit with %s\n"
        "Icon=%s\n"
        "Exec=\"%s\" %%F\n",
        app_name, slug, exec_esc);
    if (klen > 0 && klen < LINUX_ASSOC_BODY_CAP &&
        os_fs_write_file_atomic(kio_file, (const u8 *)kio_body, klen)) {
        chmod(kio_file, LINUX_ASSOC_FILE_MODE);
    }
}

b32 os_register_default_apps(const char *app_name, const char *exe_path,
                             const char *const *exts, isize ext_count,
                             b32 add_context_menu,
                             const u8 *icon_png, isize icon_png_len) {
    (void)exts;
    (void)ext_count;
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)app_name;
    (void)exe_path;
    (void)add_context_menu;
    (void)icon_png;
    (void)icon_png_len;
    return 1;
#endif
    if (!app_name || !app_name[0]) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *data_home = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *exe_buf = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    if (!linux_assoc_data_home(data_home, LINUX_FS_PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }
    const char *exe = (exe_path && exe_path[0]) ? exe_path : 0;
    if (!exe && (!os_get_exe_path(exe_buf, LINUX_FS_PATH_CAP) || !exe_buf[0])) {
        scratch_end(scratch);
        return 0;
    }
    if (!exe) exe = exe_buf;

    char *slug = arena_push(scratch.arena, char, LINUX_ASSOC_SLUG_CAP);
    char *exec_esc = arena_push(scratch.arena, char, LINUX_ASSOC_EXEC_CAP);
    char *apps_dir = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *file_path = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *body = arena_push(scratch.arena, char, LINUX_ASSOC_BODY_CAP);
    linux_assoc_build_slug(app_name, slug, LINUX_ASSOC_SLUG_CAP);
    linux_assoc_escape_exec(exe, exec_esc, LINUX_ASSOC_EXEC_CAP);

    if (icon_png && icon_png_len > 0) {
        cstr_fmt(apps_dir, LINUX_FS_PATH_CAP, "%s/icons/hicolor/256x256/apps", data_home);
        os_fs_mkdir_p(apps_dir);
        cstr_fmt(file_path, LINUX_FS_PATH_CAP, "%s/%s.png", apps_dir, slug);
        if (os_fs_write_file_atomic(file_path, icon_png, icon_png_len)) {
            chmod(file_path, LINUX_ASSOC_FILE_MODE);
        }
    }

    cstr_fmt(apps_dir, LINUX_FS_PATH_CAP, "%s/applications", data_home);
    os_fs_mkdir_p(apps_dir);
    cstr_fmt(file_path, LINUX_FS_PATH_CAP, "%s/%s.desktop", apps_dir, slug);

    isize body_len = cstr_fmt(
        body, LINUX_ASSOC_BODY_CAP,
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=%s\n"
        "Comment=Fast text, document, and data editor\n"
        "Exec=\"%s\" %%F\n"
        "Icon=%s\n"
        "NoDisplay=false\n"
        "Terminal=false\n"
        "Categories=Utility;TextEditor;Development;\n"
        "MimeType=text/plain;text/markdown;text/csv;text/tab-separated-values;text/xml;"
        "application/xml;application/toml;text/x-csrc;text/x-chdr;text/x-c++src;"
        "text/x-python;application/json;text/html;text/css;application/javascript;"
        "text/javascript;text/x-shellscript;application/x-yaml;text/yaml;text/x-patch;"
        "text/x-log;text/x-ini;text/x-sql;text/x-makefile;text/x-cmake;text/rust;\n"
        "StartupNotify=true\n",
        app_name, exec_esc, slug);
    if (add_context_menu && body_len > 0 && body_len < LINUX_ASSOC_BODY_CAP) {
        isize extra = cstr_fmt(
            body + body_len, LINUX_ASSOC_BODY_CAP - body_len,
            "Actions=edit;\n"
            "\n"
            "[Desktop Action edit]\n"
            "Name=Edit with %s\n"
            "Exec=\"%s\" %%F\n",
            app_name, exec_esc);
        if (extra > 0) body_len += extra;
    }

    b32 ok = (body_len > 0 && body_len < LINUX_ASSOC_BODY_CAP &&
              os_fs_write_file_atomic(file_path, (const u8 *)body, body_len));
    if (ok) {
        chmod(file_path, LINUX_ASSOC_FILE_MODE);
        linux_update_desktop_db_async(apps_dir);
        if (add_context_menu) {
            linux_defapp_write_kio_menu(scratch.arena, data_home, slug, app_name, exec_esc);
        }
    }

    scratch_end(scratch);
    return ok ? 1 : 0;
}

#include "platform/os_linux_taskbar.h"

void os_open_default_apps_ui(void) {
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    return;
#endif
    ArenaTemp scratch = scratch_begin(0, 0);
    char *data_home = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *apps_dir = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    apps_dir[0] = 0;
    if (linux_assoc_data_home(data_home, LINUX_FS_PATH_CAP)) {
        cstr_fmt(apps_dir, LINUX_FS_PATH_CAP, "%s/applications", data_home);
    }

    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    b32 prefer_kde = (desk && str_contains_nocase(str_from_cstr(desk), STR("KDE"))) ? 1 : 0;

    pid_t pid = fork();
    if (pid == 0) {
        pid_t gc = fork();
        if (gc != 0) _exit(0);
        setsid();
        linux_redirect_stdio_devnull();
        linux_close_extra_fds();
        if (prefer_kde) {
            execlp("systemsettings", "systemsettings", "kcm_componentchooser", (char *)0);
            execlp("systemsettings5", "systemsettings5", "kcm_componentchooser", (char *)0);
            execlp("gnome-control-center", "gnome-control-center", "default-apps", (char *)0);
        } else {
            execlp("gnome-control-center", "gnome-control-center", "default-apps", (char *)0);
            execlp("systemsettings", "systemsettings", "kcm_componentchooser", (char *)0);
            execlp("systemsettings5", "systemsettings5", "kcm_componentchooser", (char *)0);
        }
        if (apps_dir[0]) {
            if (run_url_helper_sync("gio", "open", "--", apps_dir)) _exit(0);
            execlp("xdg-open", "xdg-open", apps_dir, (char *)0);
        }
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    if (pid > 0) {
        int st = 0;
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    }
    scratch_end(scratch);
}

b32 os_print_document(const char *title, const char *file_path, const char *pdf_path) {
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)title;
    (void)file_path;
    (void)pdf_path;
    return 1;
#endif
    const char *target = (pdf_path && pdf_path[0]) ? pdf_path : file_path;
    if (!linux_path_is_safe(target)) return 0;
    struct stat sb = {0};
    if (stat(target, &sb) != 0) return 0;
    b32 has_title = (title && title[0] && linux_path_is_safe(title)) ? 1 : 0;

    pid_t pid = fork();
    if (pid < 0) return 0;
    if (pid == 0) {
        pid_t gc = fork();
        if (gc != 0) _exit(0);
        setsid();
        linux_redirect_stdio_devnull();
        linux_close_extra_fds();
        if (has_title) {
            const char *lp_argv[] = { "lp", "-t", title, "--", target, 0 };
            if (linux_exec_argv_sync(lp_argv)) _exit(0);
            const char *lpr_argv[] = { "lpr", "-T", title, target, 0 };
            if (target[0] != '-' && linux_exec_argv_sync(lpr_argv)) _exit(0);
        } else {
            const char *lp_argv[] = { "lp", "--", target, 0 };
            if (linux_exec_argv_sync(lp_argv)) _exit(0);
            const char *lpr_argv[] = { "lpr", target, 0 };
            if (target[0] != '-' && linux_exec_argv_sync(lpr_argv)) _exit(0);
        }
        if (run_url_helper_sync("gio", "open", "--", target)) _exit(0);
        if (run_url_helper_sync("xdg-open", "--", target, 0)) _exit(0);
        if (target[0] != '-' && run_url_helper_sync("xdg-open", target, 0, 0)) _exit(0);
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return 1;
}

void os_attach_parent_console(void) {
}

u32 os_get_pid(void) {
    return (u32)getpid();
}

b32 os_pid_alive(u32 pid) {
    if (pid == 0u) return 0;
    if (pid == (u32)getpid()) return 1;
    if (kill((pid_t)pid, 0) == 0) return 1;
    return (errno == EPERM) ? 1 : 0;
}

static b32 linux_normalize_abs_path(const char *raw, char *out, isize cap) {
    if (!raw || raw[0] != '/' || !out || cap <= 1) return 0;
    isize n = 0;
    out[n++] = '/';
    const char *p = raw;
    while (*p) {
        while (*p == '/') ++p;
        if (!*p) break;
        const char *seg = p;
        while (*p && *p != '/') ++p;
        isize slen = (isize)(p - seg);
        if (slen == 1 && seg[0] == '.') {
            continue;
        }
        if (slen == 2 && seg[0] == '.' && seg[1] == '.') {
            if (n > 1) {
                --n;
                while (n > 1 && out[n - 1] != '/') --n;
                if (n > 1 && out[n - 1] == '/') --n;
            }
            continue;
        }
        isize need = (n > 1 ? 1 : 0) + slen;
        if (n + need >= cap) {
            out[0] = 0;
            return 0;
        }
        if (n > 1) out[n++] = '/';
        mem_copy(out + n, seg, (usize)slen);
        n += slen;
    }
    out[n] = 0;
    return 1;
}

b32 os_fs_abs_path(const char *path, char *out, isize cap) {
    if (out && cap > 0) out[0] = 0;
    if (!path || !path[0] || !out || cap <= 1) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *rp = arena_push(scratch.arena, char, PATH_MAX);
    if (realpath(path, rp)) {
        isize rlen = cstr_len(rp);
        if (rlen + 1 <= cap) {
            mem_copy(out, rp, (usize)rlen + 1u);
            scratch_end(scratch);
            return 1;
        }
        scratch_end(scratch);
        return 0;
    }

    isize raw_cap = isize_max((isize)PATH_MAX, cap) + (isize)PATH_MAX;
    char *raw = arena_push(scratch.arena, char, raw_cap);
    b32 ok = 0;
    if (path[0] == '/') {
        isize plen = cstr_len(path);
        if (plen + 1 <= raw_cap) {
            mem_copy(raw, path, (usize)plen + 1u);
            ok = linux_normalize_abs_path(raw, out, cap);
        }
    } else {
        char *cwd = arena_push(scratch.arena, char, PATH_MAX);
        if (getcwd(cwd, (usize)PATH_MAX) && cwd[0] == '/') {
            isize clen = cstr_len(cwd);
            isize plen = cstr_len(path);
            b32 need_sep = (clen > 0 && cwd[clen - 1] != '/') ? 1 : 0;
            if (clen + (need_sep ? 1 : 0) + plen + 1 <= raw_cap) {
                mem_copy(raw, cwd, (usize)clen);
                isize pos = clen;
                if (need_sep) raw[pos++] = '/';
                mem_copy(raw + pos, path, (usize)plen + 1u);
                ok = linux_normalize_abs_path(raw, out, cap);
            }
        }
    }
    scratch_end(scratch);
    return ok;
}

void os_allow_focus_handoff(void) {
}

b32 os_spawn_detached(const char *exe_path, const char *const *argv, isize argc) {
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)exe_path;
    (void)argv;
    (void)argc;
    return 1;
#endif
    if (!exe_path || !exe_path[0] || argc < 0 || (argc > 0 && !argv)) return 0;
    if (access(exe_path, X_OK) != 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char **exec_argv = arena_push(scratch.arena, char *, argc + 2);
    exec_argv[0] = (char *)exe_path;
    for (isize i = 0; i < argc; ++i) {
        exec_argv[i + 1] = (char *)(argv[i] ? argv[i] : "");
    }
    exec_argv[argc + 1] = 0;

    pid_t pid = fork();
    if (pid < 0) {
        scratch_end(scratch);
        return 0;
    }
    if (pid == 0) {
        pid_t gc = fork();
        if (gc != 0) _exit(gc < 0 ? LINUX_EXIT_EXEC_FAIL : 0);
        setsid();
        linux_redirect_stdio_devnull();
        linux_close_extra_fds();
        execv(exe_path, exec_argv);
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    scratch_end(scratch);
    return (WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 1 : 0;
}

static b32 linux_parse_locale_code(const char *raw, char *out_code, isize out_cap) {
    if (!raw || !raw[0] || !out_code || out_cap <= 1) return 0;
    if (cstr_eq(raw, "C") || cstr_eq(raw, "POSIX")) return 0;
    if ((raw[0] == 'C' && raw[1] == '.') ||
        str_starts_with(str_from_cstr(raw), STR("POSIX."))) {
        return 0;
    }
    enum { LINUX_LOCALE_MIN = 2, LINUX_LOCALE_MAX = 3 };
    char code[LINUX_LOCALE_MAX + 1];
    isize n = 0;
    for (const char *p = raw; *p; ++p) {
        u8 c = (u8)*p;
        if (c == '_' || c == '-' || c == '.' || c == '@') break;
        if (!ascii_is_alpha(c)) return 0;
        if (n < LINUX_LOCALE_MAX) code[n++] = (char)ascii_lower(c);
        else return 0;
    }
    if (n < LINUX_LOCALE_MIN || n + 1 > out_cap) return 0;
    code[n] = 0;
    cstr_copy_cstr(out_code, out_cap, code);
    return 1;
}

b32 os_detect_ui_locale(char *out_code, isize out_cap) {
    if (!out_code || out_cap <= 1) return 0;
    static const char *const kEnvKeys[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    for (isize i = 0; i < countof(kEnvKeys); ++i) {
        const char *val = getenv(kEnvKeys[i]);
        if (linux_parse_locale_code(val, out_code, out_cap)) return 1;
    }
    cstr_copy_cstr(out_code, out_cap, "en");
    return 1;
}

#define OS_LINUX_A11Y_IMPL
#include "platform/os_linux_a11y.h"
