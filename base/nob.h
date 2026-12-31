#pragma once

/*
 * Unified, Lean, Hardened C11 Build Library (POSIX + Windows).
 * Built directly on base/base.h + base/base_str.h (same types, Str/StrBuf/cstr_fmt, zero stdio.h):
 *   - Sub-second mtime comparison (st_mtim on POSIX, 100ns FILETIME on Windows)
 *   - Compiler -MMD -MF .d header dependency parsing
 *   - Event-driven parallel job pool (blocking waitpid(-1) / WaitForMultipleObjects)
 *   - Reaps all running children on failure (zero orphaned compilers)
 *   - Async-signal-safe fork/exec (_exit(127), zero stdio buffers, EINTR retries)
 *   - Clean in-place self-rebuild (execv on POSIX, auto-cleanup .old on Windows)
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "base_str.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifndef NOB_NO_HOST_ALLOC
void *os_mem_alloc(usize size) {
#ifdef _WIN32
    return HeapAlloc(GetProcessHeap(), 0, size ? size : 1);
#else
    return malloc(size ? size : 1);
#endif
}

void *os_mem_calloc(usize count, usize elem_size) {
#ifdef _WIN32
    usize t = count * elem_size;
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, t ? t : 1);
#else
    return calloc(count ? count : 1, elem_size ? elem_size : 1);
#endif
}

void *os_mem_realloc(void *ptr, usize size) {
#ifdef _WIN32
    if (!ptr) return os_mem_alloc(size);
    return HeapReAlloc(GetProcessHeap(), 0, ptr, size ? size : 1);
#else
    return realloc(ptr, size ? size : 1);
#endif
}

void os_mem_free(void *ptr) {
#ifdef _WIN32
    if (ptr) HeapFree(GetProcessHeap(), 0, ptr);
#else
    free(ptr);
#endif
}

static Arena g_nob_scratch[BASE_SCRATCH_COUNT];

Arena *os_scratch_pool(void) {
    return g_nob_scratch;
}

void os_scratch_release(void) {
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) arena_destroy(&g_nob_scratch[i]);
}
#endif

static b32 g_nob_verbose = 0;

/* ---- Unbuffered Console I/O (zero stdio buffering hazards across fork) ---- */

static inline void nob_write_stream(b32 is_err, const char *s, isize n) {
    if (!s || n <= 0) return;
#ifdef _WIN32
    HANDLE h = GetStdHandle(is_err ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD w = 0;
    if (h && h != INVALID_HANDLE_VALUE) WriteFile(h, s, (DWORD)n, &w, 0);
#else
    isize off = 0;
    int fd = is_err ? STDERR_FILENO : STDOUT_FILENO;
    while (off < n) {
        isize wr = (isize)write(fd, s + off, (usize)(n - off));
        if (wr < 0 && errno == EINTR) continue;
        if (wr <= 0) break;
        off += wr;
    }
#endif
}

static inline void nob_print(const char *fmt, ...) BASE_PRINTF(1, 2);
static inline void nob_print(const char *fmt, ...) {
    char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(buf, (isize)sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) nob_write_stream(0, buf, isize_min(n, (isize)sizeof(buf) - 1));
}

static inline void nob_err(const char *fmt, ...) BASE_PRINTF(1, 2);
static inline void nob_err(const char *fmt, ...) {
    char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(buf, (isize)sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) nob_write_stream(1, buf, isize_min(n, (isize)sizeof(buf) - 1));
}

static inline void nob_die(const char *fmt, ...) BASE_PRINTF(1, 2);
static inline void nob_die(const char *fmt, ...) {
    char buf[4096];
    StrBuf sb = sb_from_buf(buf, (isize)sizeof(buf));
    sb_cstr(&sb, "[ERROR] ");
    va_list ap;
    va_start(ap, fmt);
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    sb_char(&sb, '\n');
    nob_write_stream(1, buf, sb.len);
#ifdef _WIN32
    ExitProcess(1);
#else
    _exit(1);
#endif
}

/* ---- Dynamic Command & Growable Byte Buffer ---- */

typedef struct {
    const char **items;
    isize        count;
    isize        cap;
} NobCmd;

typedef struct {
    char *data;
    isize len;
    isize cap;
} NobDynStr;

static inline void *nob_xrealloc(void *p, usize sz) {
    void *r = os_mem_realloc(p, sz);
    if (!r) nob_die("out of memory (%llu bytes)", (u64)sz);
    return r;
}

static inline void nob_dstr_push(NobDynStr *sb, char c) {
    if (sb->len + 2 > sb->cap) {
        sb->cap = sb->cap ? sb->cap * 2 : 128;
        sb->data = (char *)nob_xrealloc(sb->data, (usize)sb->cap);
    }
    sb->data[sb->len++] = c;
    sb->data[sb->len] = 0;
}

#ifdef _WIN32
static inline void nob_dstr_append(NobDynStr *sb, const char *s) {
    isize n = cstr_len(s);
    if (sb->len + n + 1 > sb->cap) {
        isize ncap = sb->cap ? sb->cap * 2 : 128;
        while (ncap < sb->len + n + 1) ncap *= 2;
        sb->cap = ncap;
        sb->data = (char *)nob_xrealloc(sb->data, (usize)sb->cap);
    }
    if (n > 0) mem_copy(sb->data + sb->len, s, (usize)n);
    sb->len += n;
    sb->data[sb->len] = 0;
}
#endif

static inline void nob_dstr_free(NobDynStr *sb) {
    os_mem_free(sb->data);
    sb->data = 0;
    sb->len = 0;
    sb->cap = 0;
}

static inline void nob_cmd_push(NobCmd *c, const char *arg) {
    if (c->count + 2 > c->cap) {
        c->cap = c->cap ? c->cap * 2 : 32;
        c->items = (const char **)nob_xrealloc(c->items, (usize)c->cap * sizeof(const char *));
    }
    c->items[c->count++] = arg;
    c->items[c->count] = 0;
}

static inline void nob_cmd_push_many(NobCmd *c, const char *const *args, isize n) {
    for (isize i = 0; i < n; ++i) nob_cmd_push(c, args[i]);
}

#define nob_cmd_add(c, ...)                                                     \
    do {                                                                        \
        const char *const _a[] = { __VA_ARGS__ };                               \
        nob_cmd_push_many((c), _a, countof(_a));                                \
    } while (0)

static inline void nob_cmd_free(NobCmd *c) {
    os_mem_free(c->items);
    c->items = 0;
    c->count = 0;
    c->cap = 0;
}

static inline void nob_cmd_print(const NobCmd *c) {
    char buf[8192];
    StrBuf sb = sb_from_buf(buf, (isize)sizeof(buf));
    for (isize i = 0; i < c->count; ++i) {
        if (i) sb_char(&sb, ' ');
        const char *a = c->items[i];
        b32 quote = (!a[0] || cstr_find_char(a, ' ') || cstr_find_char(a, '\t'));
        if (quote) sb_char(&sb, '"');
        sb_cstr(&sb, a);
        if (quote) sb_char(&sb, '"');
    }
    sb_char(&sb, '\n');
    nob_write_stream(0, buf, sb.len);
}

/* ---- Filesystem & Sub-Second Timestamps ---- */

static inline i64 nob_mtime_ns(const char *path) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) return -1;
    ULARGE_INTEGER ui;
    ui.LowPart = fad.ftLastWriteTime.dwLowDateTime;
    ui.HighPart = fad.ftLastWriteTime.dwHighDateTime;
    return (i64)ui.QuadPart;
#else
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (i64)st.st_mtim.tv_sec * 1000000000LL + (i64)st.st_mtim.tv_nsec;
#endif
}

static inline i64 nob_file_size(const char *path) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) return -1;
    ULARGE_INTEGER ui;
    ui.LowPart = fad.nFileSizeLow;
    ui.HighPart = fad.nFileSizeHigh;
    return (i64)ui.QuadPart;
#else
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (i64)st.st_size;
#endif
}

static inline b32 nob_mkdir_p(const char *path) {
    char buf[1024];
    isize n = cstr_len(path);
    if (n <= 0 || n >= (isize)sizeof(buf)) return 0;
    mem_copy(buf, path, (usize)n + 1);
    for (isize i = 1; i < n; ++i) {
        if (buf[i] == '/' || buf[i] == '\\') {
            char saved = buf[i];
            buf[i] = 0;
#ifdef _WIN32
            if (!(i == 2 && buf[1] == ':')) CreateDirectoryA(buf, 0);
#else
            mkdir(buf, 0755);
#endif
            buf[i] = saved;
        }
    }
#ifdef _WIN32
    if (!CreateDirectoryA(buf, 0)) {
        DWORD e = GetLastError();
        if (e != ERROR_ALREADY_EXISTS) return 0;
    }
#else
    if (mkdir(buf, 0755) != 0 && errno != EEXIST) return 0;
#endif
    return 1;
}

static inline b32 nob_rm_rf(const char *path) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES) return 1;
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) return DeleteFileA(path) != 0;
    char pat[1024];
    cstr_fmt(pat, (isize)sizeof(pat), "%s\\*", path);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (cstr_eq(fd.cFileName, ".") || cstr_eq(fd.cFileName, "..")) continue;
            char child[1024];
            cstr_fmt(child, (isize)sizeof(child), "%s\\%s", path, fd.cFileName);
            nob_rm_rf(child);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    return RemoveDirectoryA(path) != 0;
#else
    struct stat st;
    if (lstat(path, &st) != 0) return 1;
    if (!S_ISDIR(st.st_mode)) return unlink(path) == 0;
    DIR *d = opendir(path);
    if (d) {
        struct dirent *e = 0;
        while ((e = readdir(d)) != 0) {
            if (cstr_eq(e->d_name, ".") || cstr_eq(e->d_name, "..")) continue;
            char child[1024];
            cstr_fmt(child, (isize)sizeof(child), "%s/%s", path, e->d_name);
            nob_rm_rf(child);
        }
        closedir(d);
    }
    return rmdir(path) == 0;
#endif
}

static inline char *nob_read_file(const char *path, isize *out_len) {
    if (out_len) *out_len = 0;
#ifdef _WIN32
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER sz = {0};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > MB(64)) {
        CloseHandle(h);
        return 0;
    }
    char *buf = (char *)os_mem_alloc((usize)sz.QuadPart + 1);
    DWORD got = 0;
    if (buf && sz.QuadPart > 0) ReadFile(h, buf, (DWORD)sz.QuadPart, &got, 0);
    CloseHandle(h);
    if (!buf) return 0;
    buf[got] = 0;
    if (out_len) *out_len = (isize)got;
    return buf;
#else
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 0 || st.st_size > MB(64)) {
        close(fd);
        return 0;
    }
    isize sz = (isize)st.st_size;
    char *buf = (char *)os_mem_alloc((usize)sz + 1);
    if (!buf) {
        close(fd);
        return 0;
    }
    isize off = 0;
    while (off < sz) {
        isize n = (isize)read(fd, buf + off, (usize)(sz - off));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        off += n;
    }
    close(fd);
    buf[off] = 0;
    if (out_len) *out_len = off;
    return buf;
#endif
}

static inline b32 nob_write_file(const char *path, const char *data, isize len) {
#ifdef _WIN32
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD wr = 0;
    b32 ok = (len <= 0) || (WriteFile(h, data, (DWORD)len, &wr, 0) && (isize)wr == len);
    CloseHandle(h);
    return ok;
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 0;
    isize off = 0;
    b32 ok = 1;
    while (off < len) {
        isize n = (isize)write(fd, data + off, (usize)(len - off));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            ok = 0;
            break;
        }
        off += n;
    }
    close(fd);
    return ok;
#endif
}

/* ---- Build Dependency Checking (explicit inputs + compiler .d depfile) ---- */

static inline b32 nob_needs_rebuild(const char *output, const char *const *inputs, isize n_inputs) {
    i64 out_t = nob_mtime_ns(output);
    if (out_t < 0) return 1;
    for (isize i = 0; i < n_inputs; ++i) {
        i64 in_t = nob_mtime_ns(inputs[i]);
        if (in_t < 0 || in_t > out_t) return 1;
    }
    return 0;
}

static inline b32 nob_needs_rebuild_dep(const char *output, const char *src, const char *dep_path, const char *stamp_path) {
    i64 out_t = nob_mtime_ns(output);
    if (out_t < 0) return 1;
    i64 src_t = nob_mtime_ns(src);
    if (src_t < 0 || src_t > out_t) return 1;
    if (stamp_path) {
        i64 st_t = nob_mtime_ns(stamp_path);
        if (st_t < 0 || st_t > out_t) return 1;
    }
    if (!dep_path) return 0;

    isize len = 0;
    char *dep = nob_read_file(dep_path, &len);
    if (!dep) return 1;

    isize i = 0;
    while (i < len) {
        if (dep[i] == ':') {
            if (i + 1 >= len || dep[i + 1] == ' ' || dep[i + 1] == '\t' || dep[i + 1] == '\r' || dep[i + 1] == '\n') {
                i++;
                break;
            }
        }
        i++;
    }

    b32 rebuild = 0;
    NobDynStr tok = {0};
    while (i < len && !rebuild) {
        while (i < len) {
            if (dep[i] == '\\' && i + 1 < len && (dep[i + 1] == '\n' || dep[i + 1] == '\r')) {
                i++;
                if (i < len && dep[i] == '\r') i++;
                if (i < len && dep[i] == '\n') i++;
                continue;
            }
            if (ascii_is_space((u8)dep[i])) {
                i++;
                continue;
            }
            break;
        }
        if (i >= len) break;
        tok.len = 0;
        while (i < len) {
            if (dep[i] == '\\' && i + 1 < len && (dep[i + 1] == ' ' || dep[i + 1] == '#' || dep[i + 1] == '\\')) {
                nob_dstr_push(&tok, dep[i + 1]);
                i += 2;
            } else if (dep[i] == '\\' && i + 1 < len && (dep[i + 1] == '\n' || dep[i + 1] == '\r')) {
                break;
            } else if (ascii_is_space((u8)dep[i])) {
                break;
            } else {
                nob_dstr_push(&tok, dep[i++]);
            }
        }
        if (tok.len > 0) {
            i64 ht = nob_mtime_ns(tok.data);
            if (ht < 0 || ht > out_t) rebuild = 1;
        }
    }
    nob_dstr_free(&tok);
    os_mem_free(dep);
    return rebuild;
}

static inline b32 nob_sync_flags_stamp(const char *stamp_path, const char *flags_signature) {
    isize old_len = 0;
    char *old = nob_read_file(stamp_path, &old_len);
    b32 same = old && cstr_eq(old, flags_signature);
    os_mem_free(old);
    if (!same) return nob_write_file(stamp_path, flags_signature, cstr_len(flags_signature));
    return 1;
}

/* ---- Process Spawning & Event-Driven Parallel Pool ---- */

#ifdef _WIN32
typedef HANDLE NobProc;
#define NOB_INVALID_PROC ((HANDLE)0)
#else
typedef pid_t NobProc;
#define NOB_INVALID_PROC (-1)
#endif

static inline i32 nob_cpu_count(void) {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwNumberOfProcessors > 0 ? (i32)si.dwNumberOfProcessors : 4;
#else
    isize n = (isize)sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? (i32)n : 4;
#endif
}

static inline NobProc nob_spawn(const NobCmd *cmd) {
    if (cmd->count == 0) return NOB_INVALID_PROC;
#ifdef _WIN32
    NobDynStr line = {0};
    for (isize i = 0; i < cmd->count; ++i) {
        if (i) nob_dstr_push(&line, ' ');
        const char *a = cmd->items[i];
        b32 q = (!a[0] || cstr_find_char(a, ' ') || cstr_find_char(a, '\t') || cstr_find_char(a, '"'));
        if (q) nob_dstr_push(&line, '"');
        for (const char *p = a; *p; ++p) {
            if (*p == '"') nob_dstr_append(&line, "\\\"");
            else nob_dstr_push(&line, *p);
        }
        if (q) nob_dstr_push(&line, '"');
    }
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    mem_zero(&si, sizeof(si));
    mem_zero(&pi, sizeof(pi));
    si.cb = sizeof(si);
    BOOL ok = CreateProcessA(0, line.data, 0, 0, TRUE, 0, 0, 0, &si, &pi);
    nob_dstr_free(&line);
    if (!ok) {
        nob_err("[ERROR] CreateProcess failed for '%s' (err=%u)\n", cmd->items[0], (u32)GetLastError());
        return NOB_INVALID_PROC;
    }
    CloseHandle(pi.hThread);
    return pi.hProcess;
#else
    pid_t pid = fork();
    if (pid < 0) {
        nob_err("[ERROR] fork failed (errno=%d)\n", errno);
        return NOB_INVALID_PROC;
    }
    if (pid == 0) {
        execvp(cmd->items[0], (char *const *)cmd->items);
        const char *msg = "[ERROR] execvp failed\n";
        isize wr = (isize)write(STDERR_FILENO, msg, (usize)cstr_len(msg));
        (void)wr;
        _exit(127);
    }
    return pid;
#endif
}

static inline b32 nob_wait_proc(NobProc p) {
    if (p == NOB_INVALID_PROC) return 0;
#ifdef _WIN32
    WaitForSingleObject(p, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(p, &code);
    CloseHandle(p);
    return code == 0;
#else
    int status = 0;
    for (;;) {
        pid_t r = waitpid(p, &status, 0);
        if (r < 0) {
            if (errno == EINTR) continue;
            return 0;
        }
        break;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

static inline b32 nob_run_sync(const NobCmd *cmd, const char *label) {
    if (g_nob_verbose) nob_cmd_print(cmd);
    else if (label && label[0]) nob_print("%s\n", label);
    NobProc p = nob_spawn(cmd);
    if (p == NOB_INVALID_PROC) return 0;
    return nob_wait_proc(p);
}

enum { NOB_POOL_MAX = 64 };

typedef struct {
    NobProc procs[NOB_POOL_MAX];
    i32     count;
    i32     max_jobs;
    b32     failed;
} NobPool;

static inline void nob_pool_init(NobPool *pool, i32 max_jobs) {
    mem_zero(pool, sizeof(*pool));
    if (max_jobs <= 0) max_jobs = nob_cpu_count();
    if (max_jobs > NOB_POOL_MAX) max_jobs = NOB_POOL_MAX;
    pool->max_jobs = max_jobs;
}

static inline void nob_pool_wait_one(NobPool *pool) {
    if (pool->count <= 0) return;
#ifdef _WIN32
    DWORD idx = WaitForMultipleObjects((DWORD)pool->count, pool->procs, FALSE, INFINITE);
    if (idx < (DWORD)pool->count) {
        DWORD code = 1;
        GetExitCodeProcess(pool->procs[idx], &code);
        CloseHandle(pool->procs[idx]);
        if (code != 0) pool->failed = 1;
        pool->procs[idx] = pool->procs[--pool->count];
    } else {
        pool->failed = 1;
    }
#else
    int status = 0;
    pid_t pid = -1;
    for (;;) {
        pid = waitpid(-1, &status, 0);
        if (pid < 0 && errno == EINTR) continue;
        break;
    }
    if (pid <= 0) {
        pool->failed = 1;
        return;
    }
    b32 ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    if (!ok) pool->failed = 1;
    for (i32 i = 0; i < pool->count; ++i) {
        if (pool->procs[i] == pid) {
            pool->procs[i] = pool->procs[--pool->count];
            return;
        }
    }
#endif
}

static inline b32 nob_pool_submit(NobPool *pool, const NobCmd *cmd, const char *label) {
    while (pool->count >= pool->max_jobs) nob_pool_wait_one(pool);
    if (pool->failed) return 0;
    if (g_nob_verbose) nob_cmd_print(cmd);
    else if (label && label[0]) nob_print("%s\n", label);
    NobProc p = nob_spawn(cmd);
    if (p == NOB_INVALID_PROC) {
        pool->failed = 1;
        return 0;
    }
    pool->procs[pool->count++] = p;
    return 1;
}

static inline b32 nob_pool_finish(NobPool *pool) {
    while (pool->count > 0) nob_pool_wait_one(pool);
    return !pool->failed;
}

/* ---- Clean Self-Rebuild ---- */

#ifndef _WIN32
extern int rename(const char *, const char *);
#endif

static inline void nob_self_rebuild_impl(i32 argc, char **argv, const char *src, const char *const *extras, isize n_extras) {
    (void)argc;
    const char *exe = argv[0];
#ifdef _WIN32
    char old_exe[512];
    cstr_fmt(old_exe, (isize)sizeof(old_exe), "%s.old", exe);
    DeleteFileA(old_exe);
#endif
    const char *inputs[16];
    isize n_in = 0;
    inputs[n_in++] = src;
    for (isize i = 0; i < n_extras && n_in < 16; ++i) inputs[n_in++] = extras[i];
    if (!nob_needs_rebuild(exe, inputs, n_in)) return;

    nob_print("[NOB] Rebuilding %s...\n", exe);

    NobCmd cmd = {0};
#if defined(_MSC_VER)
    char tmp_exe[512];
    cstr_fmt(tmp_exe, (isize)sizeof(tmp_exe), "%s.new.exe", exe);
    nob_cmd_add(&cmd, "cl", "/nologo", "/std:c11", "/O2", "/I.", "/Fe:", tmp_exe, src);
#elif defined(__clang__)
    char tmp_exe[512];
    cstr_fmt(tmp_exe, (isize)sizeof(tmp_exe), "%s.new", exe);
    nob_cmd_add(&cmd, "clang", "-std=c11", "-O2", "-Wall", "-Wextra", "-I.", "-o", tmp_exe, src);
#else
    char tmp_exe[512];
    cstr_fmt(tmp_exe, (isize)sizeof(tmp_exe), "%s.new", exe);
    nob_cmd_add(&cmd, "cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-I.", "-o", tmp_exe, src);
#endif
    if (!nob_run_sync(&cmd, 0)) {
        nob_cmd_free(&cmd);
        nob_die("failed to rebuild %s", exe);
    }
    nob_cmd_free(&cmd);

#ifdef _WIN32
    MoveFileExA(exe, old_exe, MOVEFILE_REPLACE_EXISTING);
    if (!MoveFileExA(tmp_exe, exe, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExA(old_exe, exe, MOVEFILE_REPLACE_EXISTING);
        nob_die("failed to swap %s", exe);
    }
    NobCmd rerun = {0};
    for (i32 i = 0; i < argc; ++i) nob_cmd_push(&rerun, argv[i]);
    b32 ok = nob_run_sync(&rerun, 0);
    nob_cmd_free(&rerun);
    ExitProcess(ok ? 0 : 1);
#else
    if (rename(tmp_exe, exe) != 0) {
        unlink(tmp_exe);
        nob_die("failed to replace %s (errno=%d)", exe, errno);
    }
    execv(exe, argv);
    nob_die("execv(%s) failed (errno=%d)", exe, errno);
#endif
}

#define NOB_SELF_REBUILD(argc, argv, ...)                                       \
    do {                                                                        \
        const char *const _ex[] = { __VA_ARGS__ };                              \
        nob_self_rebuild_impl((argc), (argv), __FILE__, _ex, countof(_ex));     \
    } while (0)
