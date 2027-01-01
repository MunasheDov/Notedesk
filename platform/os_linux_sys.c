/*
 * Linux System, Memory, Threading, Clock, RSS, Browser Launch & Filesystem Backend (Pure C11).
 * Zero <stdio.h>, zero app-domain types.
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "platform/os_linux_internal.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <malloc.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern int rename(const char *oldpath, const char *newpath);

enum {
    LINUX_MMAP_THRESHOLD      = 131072,
    LINUX_NS_PER_SEC_U64      = 1000000000ull,
    LINUX_STATM_BUF_CAP       = 128,
    LINUX_DEFAULT_PAGESIZE    = 4096,
    LINUX_CONFIG_PATH_CAP     = 512,
    LINUX_CONFIG_BUF_CAP      = 8192,
    LINUX_SCROLL_KEY_LEN      = 13, /* sizeof("ScrollFactor=") - 1 */
    LINUX_WHEEL_KEY_LEN       = 17, /* sizeof("WheelScrollLines=") - 1 */
    LINUX_WHEEL_LINES_MAX     = 30,
    LINUX_EXIT_EXEC_FAIL      = 127,
    LINUX_FALLBACK_HOME_CAP   = 64,
    LINUX_TMP_DIR_MODE        = 0700,
    LINUX_DIR_MODE            = 0755,
    LINUX_FILE_MODE           = 0600,
    LINUX_FS_PATH_CAP         = 1024,
    LINUX_TMP_PATH_CAP        = 1088,
    LINUX_ATOMIC_WRITE_TRIES  = 4,
    LINUX_DIALOG_TITLE_CAP    = 256,
    LINUX_DIALOG_ARG_CAP      = 1280,
    LINUX_DIALOG_EXIT_CANCEL  = 1,
    LINUX_DIALOG_EXIT_TIMEOUT = 5,
    LINUX_CLOSE_FD_FALLBACK   = 1024,
    LINUX_CLOSE_FD_MAX        = 8192,
    LINUX_TMP_SUFFIX_RESERVE  = 64,
    LINUX_SELF_REPLACE_MAX_MB = 64,
    LINUX_SCHEME_MAX_LEN      = 16,
    LINUX_SCHEME_SL_LEN       = 3,
};

static const f64 LINUX_INV_NS_PER_SEC   = 1e-9;
static const f64 LINUX_BYTES_PER_KB     = 1024.0;
static const f32 LINUX_SCROLL_FAC_MIN   = 0.1f;
static const f32 LINUX_SCROLL_FAC_MAX   = 20.0f;
static const f32 LINUX_WHEEL_BASE_LINES = 3.0f;
static const f32 LINUX_SCROLL_MULT_MIN  = 0.25f;
static const f32 LINUX_SCROLL_MULT_MAX  = 6.0f;

/* ---- Memory Boundary & Low-Retention glibc Allocator Tuning ---- */

__attribute__((constructor))
static void linux_malloc_tune_low_rss(void) {
    /* Cap per-thread glibc arenas & lock mmap threshold to 128 KB so video/GIF
     * buffers are immediately munmap'd back to the kernel instead of pinning RSS. */
    mallopt(M_ARENA_MAX, 2);
    mallopt(M_MMAP_THRESHOLD, LINUX_MMAP_THRESHOLD);
    mallopt(M_TRIM_THRESHOLD, LINUX_MMAP_THRESHOLD);
}

void os_mem_trim(void) {
    malloc_trim(0);
}

void *os_mem_alloc(usize size) {
    return malloc(size ? size : 1u);
}

void *os_mem_calloc(usize count, usize elem_size) {
    return calloc(count ? count : 1u, elem_size ? elem_size : 1u);
}

void *os_mem_realloc(void *ptr, usize size) {
    return realloc(ptr, size ? size : 1u);
}

void os_mem_free(void *ptr) {
    free(ptr);
}

static pthread_once_t g_scratch_once = PTHREAD_ONCE_INIT;
static pthread_key_t  g_scratch_key;

static void linux_scratch_dtor(void *ptr) {
    if (!ptr) return;
    Arena *pool = (Arena *)ptr;
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) {
        arena_destroy(&pool[i]);
    }
    os_mem_free(pool);
}

static void linux_scratch_init_key(void) {
    pthread_key_create(&g_scratch_key, linux_scratch_dtor);
}

Arena *os_scratch_pool(void) {
    pthread_once(&g_scratch_once, linux_scratch_init_key);
    Arena *pool = (Arena *)pthread_getspecific(g_scratch_key);
    if (!pool) {
        pool = (Arena *)os_mem_calloc(BASE_SCRATCH_COUNT, sizeof(Arena));
        pthread_setspecific(g_scratch_key, pool);
    }
    return pool;
}

void os_scratch_release(void) {
    pthread_once(&g_scratch_once, linux_scratch_init_key);
    Arena *pool = (Arena *)pthread_getspecific(g_scratch_key);
    if (pool) {
        pthread_setspecific(g_scratch_key, 0);
        linux_scratch_dtor(pool);
    }
}

/* ---- Threading Primitives ---- */

OS_Mutex os_mutex_create(void) {
    OS_Mutex out = {0};
    pthread_mutex_t *mu = (pthread_mutex_t *)os_mem_calloc(1, sizeof(pthread_mutex_t));
    if (!mu) {
        return out;
    }
    if (pthread_mutex_init(mu, 0) != 0) {
        os_mem_free(mu);
        return out;
    }
    out.h = mu;
    return out;
}

void os_mutex_destroy(OS_Mutex m) {
    if (!m.h) {
        return;
    }
    pthread_mutex_destroy((pthread_mutex_t *)m.h);
    os_mem_free(m.h);
}

void os_mutex_lock(OS_Mutex m) {
    if (m.h) {
        pthread_mutex_lock((pthread_mutex_t *)m.h);
    }
}

void os_mutex_unlock(OS_Mutex m) {
    if (m.h) {
        pthread_mutex_unlock((pthread_mutex_t *)m.h);
    }
}

OS_Cond os_cond_create(void) {
    OS_Cond out = {0};
    pthread_cond_t *cv = (pthread_cond_t *)os_mem_calloc(1, sizeof(pthread_cond_t));
    if (!cv) {
        return out;
    }
    if (pthread_cond_init(cv, 0) != 0) {
        os_mem_free(cv);
        return out;
    }
    out.h = cv;
    return out;
}

void os_cond_destroy(OS_Cond c) {
    if (!c.h) {
        return;
    }
    pthread_cond_destroy((pthread_cond_t *)c.h);
    os_mem_free(c.h);
}

void os_delay_ms(i32 ms) {
    if (ms <= 0) return;
    enum { kMillis = 1000 };
    struct timespec delay = {ms / kMillis, (ms % kMillis) * (LINUX_NS_PER_SEC_U64 / kMillis)};
    while (nanosleep(&delay, &delay) && errno == EINTR) {}
}

void os_cond_wait(OS_Cond c, OS_Mutex m) {
    if (c.h && m.h) {
        pthread_cond_wait((pthread_cond_t *)c.h, (pthread_mutex_t *)m.h);
    }
}

void os_cond_signal(OS_Cond c) {
    if (c.h) {
        pthread_cond_signal((pthread_cond_t *)c.h);
    }
}

void os_cond_broadcast(OS_Cond c) {
    if (c.h) {
        pthread_cond_broadcast((pthread_cond_t *)c.h);
    }
}

typedef struct {
    pthread_t   tid;
    OS_ThreadFn fn;
    void       *arg;
} LinuxThread;

static void *linux_thread_trampoline(void *p) {
    LinuxThread *lt = (LinuxThread *)p;
    if (lt && lt->fn) {
        lt->fn(lt->arg);
    }
    return 0;
}

OS_Thread os_thread_spawn(OS_ThreadFn fn, void *arg) {
    OS_Thread out = {0};
    if (!fn) {
        return out;
    }
    LinuxThread *lt = (LinuxThread *)os_mem_calloc(1, sizeof(LinuxThread));
    if (!lt) {
        return out;
    }
    lt->fn = fn;
    lt->arg = arg;
    if (pthread_create(&lt->tid, 0, linux_thread_trampoline, lt) != 0) {
        os_mem_free(lt);
        return out;
    }
    out.h = lt;
    return out;
}

void os_thread_join(OS_Thread t) {
    if (!t.h) {
        return;
    }
    LinuxThread *lt = (LinuxThread *)t.h;
    pthread_join(lt->tid, 0);
    os_mem_free(lt);
}

/* ---- Internal POSIX Full-Buffer I/O Helpers ---- */

b32 linux_write_all(int fd, const u8 *buf, isize len) {
    isize off = 0;
    while (off < len) {
        isize n = (isize)write(fd, buf + off, (usize)(len - off));
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return 0;
        }
        off += n;
    }
    return 1;
}

isize linux_read_all(int fd, u8 *buf, isize cap) {
    isize off = 0;
    while (off < cap) {
        isize n = (isize)read(fd, buf + off, (usize)(cap - off));
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            break;
        }
        off += n;
    }
    return off;
}

/* ---- Time, RSS & Desktop Environment Helpers ---- */

f64 os_now_sec(void) {
    struct timespec ts = {0};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (f64)ts.tv_sec + (f64)ts.tv_nsec * LINUX_INV_NS_PER_SEC;
}

u64 os_now_ns(void) {
    struct timespec ts = {0};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * LINUX_NS_PER_SEC_U64 + (u64)ts.tv_nsec;
}

i64 os_unix_time_sec(void) {
    return (i64)time(0);
}

i32 os_utc_offset_sec(void) {
    time_t now = time(0);
    struct tm lt = {0};
    if (!localtime_r(&now, &lt)) return 0;
    return (i32)lt.tm_gmtoff;
}

f64 os_rss_mb(void) {
    int fd = open("/proc/self/statm", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return 0.0;
    }
    char buf[LINUX_STATM_BUF_CAP];
    isize n = linux_read_all(fd, (u8 *)buf, (isize)sizeof(buf) - 1);
    close(fd);
    if (n <= 0) {
        return 0.0;
    }
    buf[n] = 0;
    Cut c1 = str_cut(str_make(buf, n), ' ');
    if (!c1.ok) {
        return 0.0;
    }
    Cut c2 = str_cut(c1.tail, ' ');
    i64 rss = 0;
    if (!str_parse_i64(c2.head, &rss) || rss <= 0) {
        return 0.0;
    }
    i64 ps = (i64)sysconf(_SC_PAGESIZE);
    return ((f64)rss * (f64)(ps > 0 ? ps : LINUX_DEFAULT_PAGESIZE)) / (LINUX_BYTES_PER_KB * LINUX_BYTES_PER_KB);
}

static b32 linux_parse_proc_kb_line(Str line, Str key, u64 *out_kb) {
    if (!str_starts_with(line, key)) return 0;
    Str rest = str_trim(str_slice(line, key.len, line.len));
    Cut num = str_cut(rest, ' ');
    i64 v = 0;
    if (!str_parse_i64(num.head, &v) || v < 0) return 0;
    *out_kb = (u64)v;
    return 1;
}

b32 os_mem_info(OS_MemInfo *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    out->peak_rss_bytes = linux_peak_rss_bytes();
    int fd = open("/proc/self/smaps_rollup", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        char buf[LINUX_CONFIG_BUF_CAP];
        isize n = linux_read_all(fd, (u8 *)buf, (isize)sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            u64 rss_kb = 0, sc_kb = 0, sd_kb = 0, pc_kb = 0, pd_kb = 0;
            b32 got_rss = 0;
            Str rem = str_make(buf, n);
            while (rem.len > 0) {
                Cut ln = str_cut(rem, '\n');
                rem = ln.tail;
                if (linux_parse_proc_kb_line(ln.head, STR("Rss:"), &rss_kb)) got_rss = 1;
                else if (linux_parse_proc_kb_line(ln.head, STR("Shared_Clean:"), &sc_kb)) {}
                else if (linux_parse_proc_kb_line(ln.head, STR("Shared_Dirty:"), &sd_kb)) {}
                else if (linux_parse_proc_kb_line(ln.head, STR("Private_Clean:"), &pc_kb)) {}
                else if (linux_parse_proc_kb_line(ln.head, STR("Private_Dirty:"), &pd_kb)) {}
            }
            if (got_rss && rss_kb > 0) {
                u64 kb_mul = (u64)KB(1);
                out->rss_bytes = rss_kb * kb_mul;
                out->shared_bytes = (sc_kb + sd_kb) * kb_mul;
                out->private_bytes = (pc_kb + pd_kb) * kb_mul;
                out->has_split = 1;
                return 1;
            }
        }
    }
    f64 mb = os_rss_mb();
    if (mb > 0.0) {
        out->rss_bytes = (u64)(mb * LINUX_BYTES_PER_KB * LINUX_BYTES_PER_KB);
        return 1;
    }
    return 0;
}

f32 os_detect_scroll_multiplier(void) {
    const char *home = getenv("HOME");
    if (!home || !home[0]) {
        return 1.0f;
    }
    f32 factor = 1.0f;
    char path[LINUX_CONFIG_PATH_CAP];
    char buf[LINUX_CONFIG_BUF_CAP];

    cstr_fmt(path, (isize)sizeof(path), "%s/.config/kcminputrc", home);
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0) {
        isize n = linux_read_all(fd, (u8 *)buf, (isize)sizeof(buf) - 1);
        close(fd);
        Str rem = str_make(buf, n);
        while (rem.len > 0) {
            Cut lc = str_cut(rem, '\n');
            Str line = str_trim(lc.head);
            rem = lc.ok ? lc.tail : STR_EMPTY;
            if (str_starts_with(line, STR("ScrollFactor="))) {
                f32 v = 0.0f;
                if (str_parse_f32(str_slice(line, LINUX_SCROLL_KEY_LEN, line.len), &v) &&
                    v >= LINUX_SCROLL_FAC_MIN && v <= LINUX_SCROLL_FAC_MAX) {
                    factor *= v;
                }
            }
        }
    }

    cstr_fmt(path, (isize)sizeof(path), "%s/.config/kdeglobals", home);
    fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0) {
        isize n = linux_read_all(fd, (u8 *)buf, (isize)sizeof(buf) - 1);
        close(fd);
        Str rem = str_make(buf, n);
        while (rem.len > 0) {
            Cut lc = str_cut(rem, '\n');
            Str line = str_trim(lc.head);
            rem = lc.ok ? lc.tail : STR_EMPTY;
            if (str_starts_with(line, STR("WheelScrollLines="))) {
                i64 lines = 0;
                if (str_parse_i64(str_slice(line, LINUX_WHEEL_KEY_LEN, line.len), &lines) &&
                    lines >= 1 && lines <= LINUX_WHEEL_LINES_MAX) {
                    factor *= (f32)lines / LINUX_WHEEL_BASE_LINES;
                }
            }
        }
    }

    return f32_clamp(LINUX_SCROLL_MULT_MIN, factor, LINUX_SCROLL_MULT_MAX);
}

static void linux_close_extra_fds(void) {
    long max_fd = sysconf(_SC_OPEN_MAX);
    if (max_fd <= 0) {
        max_fd = LINUX_CLOSE_FD_FALLBACK;
    }
    if (max_fd > LINUX_CLOSE_FD_MAX) {
        max_fd = LINUX_CLOSE_FD_MAX;
    }
    for (int fd = STDERR_FILENO + 1; fd < (int)max_fd; ++fd) {
        close(fd);
    }
}

static b32 run_url_helper_sync(const char *prog, const char *arg1, const char *arg2, const char *arg3) {
    pid_t p = fork();
    if (p < 0) {
        return 0;
    }
    if (p == 0) {
        if (arg3) {
            execlp(prog, prog, arg1, arg2, arg3, (char *)0);
        } else if (arg2) {
            execlp(prog, prog, arg1, arg2, (char *)0);
        } else {
            execlp(prog, prog, arg1, (char *)0);
        }
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(p, &st, 0) < 0 && errno == EINTR) {
    }
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

static b32 linux_url_is_safe(const char *url) {
    if (!url || !url[0] || url[0] == '-') return 0;
    Str s = str_from_cstr(url);
    if (s.len > STR_URL_MAX_LEN || !ascii_is_alpha(s.data[0])) return 0;
    isize col = 0;
    while (col < s.len && (ascii_is_alnum(s.data[col]) || s.data[col] == '+' || s.data[col] == '-' || s.data[col] == '.')) col++;
    if (col < 2 || col > LINUX_SCHEME_MAX_LEN || col + 1 >= s.len || s.data[col] != ':') return 0;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] <= (u8)ASCII_SPACE || s.data[i] == (u8)ASCII_DEL) return 0;
    }
    Str sch = str_slice(s, 0, col);
    if (str_eq_nocase(sch, STR("javascript")) || str_eq_nocase(sch, STR("vbscript")) ||
        str_eq_nocase(sch, STR("data")) || str_eq_nocase(sch, STR("blob"))) return 0;
    if (col + LINUX_SCHEME_SL_LEN < s.len && s.data[col + 1] == '/' && s.data[col + 2] == '/') return 1;
    return str_eq_nocase(sch, STR("mailto")) || str_eq_nocase(sch, STR("tel")) || str_eq_nocase(sch, STR("magnet")) ||
           str_eq_nocase(sch, STR("sms")) || str_eq_nocase(sch, STR("geo")) ||
           str_eq_nocase(sch, STR("sip")) || str_eq_nocase(sch, STR("sips"));
}

static b32 linux_path_is_safe(const char *path) {
    if (!path || !path[0]) return 0;
    for (const u8 *p = (const u8 *)path; *p; ++p) {
        if (*p < (u8)ASCII_SPACE || *p == (u8)ASCII_DEL) return 0;
    }
    return 1;
}

void os_open_url(const char *url) {
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)url;
    return;
#endif
    if (!linux_url_is_safe(url)) return;
    b32 is_http = str_url_is_http(url);
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        pid_t gc = fork();
        if (gc != 0) _exit(0);
        setsid();
        int dn = open("/dev/null", O_RDWR | O_CLOEXEC);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            dup2(dn, STDOUT_FILENO);
            dup2(dn, STDERR_FILENO);
            if (dn > STDERR_FILENO) close(dn);
        }
        linux_close_extra_fds();
        if (is_http) {
            const char *env_browser = getenv("BROWSER");
            if (env_browser && env_browser[0]) execlp(env_browser, env_browser, "--", url, (char *)0);
        }
        if (run_url_helper_sync("gio", "open", "--", url)) _exit(0);
        if (run_url_helper_sync("xdg-open", "--", url, 0)) _exit(0);
        if (run_url_helper_sync("xdg-open", url, 0, 0)) _exit(0);
        if (is_http) {
            static const char *const fallbacks[] = {
                "firefox", "chromium", "google-chrome", "brave-browser", "librewolf", "vivaldi",
            };
            for (isize i = 0; i < countof(fallbacks); ++i) execlp(fallbacks[i], fallbacks[i], "--", url, (char *)0);
        }
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
}

static void linux_spawn_open_path(const char *path) {
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)path;
    return;
#endif
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        pid_t gc = fork();
        if (gc != 0) _exit(0);
        setsid();
        int dn = open("/dev/null", O_RDWR | O_CLOEXEC);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            dup2(dn, STDOUT_FILENO);
            dup2(dn, STDERR_FILENO);
            if (dn > STDERR_FILENO) close(dn);
        }
        linux_close_extra_fds();
        if (run_url_helper_sync("gio", "open", "--", path)) _exit(0);
        if (run_url_helper_sync("xdg-open", "--", path, 0)) _exit(0);
        if (path[0] != '-' && run_url_helper_sync("xdg-open", path, 0, 0)) _exit(0);
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
}

void os_open_folder(const char *dir_path) {
    if (!linux_path_is_safe(dir_path)) return;
    struct stat sb;
    if (stat(dir_path, &sb) != 0 || !S_ISDIR(sb.st_mode)) return;
    linux_spawn_open_path(dir_path);
}

void os_open_path(const char *path) {
    if (!linux_path_is_safe(path)) return;
    struct stat sb;
    if (stat(path, &sb) != 0) return;
    linux_spawn_open_path(path);
}

b32 os_get_home_dir(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    const char *home = getenv("HOME");
    if (!home || !home[0]) {
        out[0] = 0;
        return 0;
    }
    cstr_copy_cstr(out, cap, home);
    return out[0] != 0;
}

/* ---- App Directories & Filesystem ---- */

void os_get_app_dir(OS_DirKind kind, const char *app_name, char *out, isize cap) {
    if (!out || cap <= 0) {
        return;
    }
    out[0] = 0;
    const char *name = (app_name && app_name[0]) ? app_name : "app";
    const char *home = getenv("HOME");
    char fallback_home[LINUX_FALLBACK_HOME_CAP];
    if (!home || !home[0]) {
        cstr_fmt(fallback_home, (isize)sizeof(fallback_home), "/tmp/chandesk-%u", (u32)getuid());
        mkdir(fallback_home, LINUX_TMP_DIR_MODE);
        home = fallback_home;
    }
    const char *home_or_tmp = home;

    if (kind == OS_DIR_CONFIG) {
        const char *xdg = getenv("XDG_CONFIG_HOME");
        if (xdg && xdg[0]) {
            cstr_fmt(out, cap, "%s/%s", xdg, name);
        } else {
            cstr_fmt(out, cap, "%s/.config/%s", home_or_tmp, name);
        }
    } else if (kind == OS_DIR_CACHE) {
        const char *xdg = getenv("XDG_CACHE_HOME");
        if (xdg && xdg[0]) {
            cstr_fmt(out, cap, "%s/%s", xdg, name);
        } else {
            cstr_fmt(out, cap, "%s/.cache/%s", home_or_tmp, name);
        }
    } else if (kind == OS_DIR_DOWNLOADS) {
        cstr_fmt(out, cap, "%s/Downloads", home_or_tmp);
    } else if (kind == OS_DIR_EXE) {
        char link_buf[PATH_MAX];
        isize n = (isize)readlink("/proc/self/exe", link_buf, sizeof(link_buf) - 1);
        if (n > 0) {
            link_buf[n] = 0;
            const char *slash = cstr_find_last_char(link_buf, '/');
            if (slash) {
                isize dlen = (slash == link_buf) ? 1 : (isize)(slash - link_buf);
                cstr_copy(out, cap, str_make(link_buf, dlen));
            }
        }
    }
}

void os_fs_mkdir_p(const char *path) {
    if (!path || !path[0]) {
        return;
    }
    char tmp[LINUX_FS_PATH_CAP];
    cstr_fmt(tmp, (isize)sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, LINUX_DIR_MODE);
            *p = '/';
        }
    }
    mkdir(tmp, LINUX_DIR_MODE);
}

b32 os_fs_read_file(const char *path, isize max_bytes, u8 **out_data, isize *out_len) {
    if (out_data) {
        *out_data = 0;
    }
    if (out_len) {
        *out_len = 0;
    }
    if (!path || !path[0] || !out_data || !out_len) {
        return 0;
    }
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        return 0;
    }
    struct stat st = {0};
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) {
        close(fd);
        return 0;
    }
    isize sz = (isize)st.st_size;
    if (max_bytes > 0 && sz > max_bytes) {
        close(fd);
        return 0;
    }
    u8 *buf = (u8 *)os_mem_alloc((usize)sz + 1u);
    if (!buf) {
        close(fd);
        return 0;
    }
    isize got = (sz > 0) ? linux_read_all(fd, buf, sz) : 0;
    close(fd);
    if (got != sz) {
        os_mem_free(buf);
        return 0;
    }
    buf[got] = 0;
    *out_data = buf;
    *out_len = got;
    return 1;
}

b32 os_fs_write_file_atomic(const char *path, const u8 *data, isize len) {
    if (!path || !path[0] || len < 0) {
        return 0;
    }
    static u32 g_tmp_seq = 0;
    char tmp[LINUX_TMP_PATH_CAP];
    if (cstr_len(path) + LINUX_TMP_SUFFIX_RESERVE >= (isize)sizeof(tmp)) {
        return 0;
    }
    u64 tid = (u64)(uptr)pthread_self();
    int fd = -1;
    for (i32 tries = 0; tries < LINUX_ATOMIC_WRITE_TRIES; ++tries) {
        u32 seq = __atomic_add_fetch(&g_tmp_seq, 1u, __ATOMIC_RELAXED);
        cstr_fmt(tmp, (isize)sizeof(tmp), "%s.%lld.%llx.%u.tmp", path, (i64)getpid(), tid, seq);
        fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, LINUX_FILE_MODE);
        if (fd >= 0 || errno != EEXIST) {
            break;
        }
    }
    if (fd < 0) {
        return 0;
    }
    b32 ok = (len == 0) || (data != 0 && linux_write_all(fd, data, len));
    if (close(fd) != 0) {
        ok = 0;
    }
    if (!ok) {
        unlink(tmp);
        return 0;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return 0;
    }
    return 1;
}

b32 os_fs_write_file_atomic_fast(const char *path, const u8 *data, isize len) {
    return os_fs_write_file_atomic(path, data, len);
}

b32 os_fs_remove(const char *path) {
    if (!path || !path[0]) {
        return 0;
    }
    return unlink(path) == 0 ? 1 : 0;
}

b32 os_fs_touch(const char *path) {
    if (!path || !path[0]) {
        return 0;
    }
    return utimensat(AT_FDCWD, path, 0, 0) == 0 ? 1 : 0;
}

i64 os_fs_mtime_sec(const char *path) {
    if (!path || !path[0]) {
        return 0;
    }
    struct stat st = {0};
    if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
        return (i64)st.st_mtime;
    }
    return 0;
}

b32 os_fs_stat(const char *path, i64 *out_size, i64 *out_mtime, b32 *out_is_dir) {
    if (out_size) *out_size = 0;
    if (out_mtime) *out_mtime = 0;
    if (out_is_dir) *out_is_dir = 0;
    if (!path || !path[0]) return 0;
    struct stat st = {0};
    if (stat(path, &st) != 0) return 0;
    if (out_size) *out_size = S_ISREG(st.st_mode) ? (i64)st.st_size : 0;
    if (out_mtime) *out_mtime = (i64)st.st_mtime;
    if (out_is_dir) *out_is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
    return 1;
}

isize os_fs_list_dir(const char *dir, OS_DirEntry *out_entries, isize max_entries) {
    if (!dir || !dir[0] || !out_entries || max_entries <= 0) return 0;
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    isize count = 0;
    struct dirent *de = 0;
    while (count < max_entries && (de = readdir(dp)) != 0) {
        if (cstr_eq(de->d_name, ".") || cstr_eq(de->d_name, "..")) continue;
        char full[LINUX_FS_PATH_CAP];
        cstr_fmt(full, (isize)sizeof(full), "%s/%s", dir, de->d_name);
        struct stat lst = {0};
        if (lstat(full, &lst) != 0) continue;
        b32 is_link = S_ISLNK(lst.st_mode) ? 1 : 0;
        struct stat st = lst;
        if (is_link && stat(full, &st) != 0) continue;
        OS_DirEntry *e = &out_entries[count];
        mem_zero(e, sizeof(*e));
        cstr_copy_cstr(e->name, (isize)sizeof(e->name), de->d_name);
        e->size = (i64)st.st_size;
        e->mtime_sec = (i64)st.st_mtime;
        e->is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        e->is_symlink = is_link;
        count++;
    }
    closedir(dp);
    return count;
}

static volatile pid_t g_linux_dialog_pid = 0;

static i32 linux_run_dialog_cmd(const char *const *argv, char *out_path, isize out_cap) {
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)argv;
    if (out_path && out_cap > 0) out_path[0] = 0;
    return LINUX_DIALOG_EXIT_CANCEL;
#endif
    int pipefd[2];
    if (pipe(pipefd) != 0) return IDX_NONE;
    fcntl(pipefd[0], F_SETFD, FD_CLOEXEC);
    fcntl(pipefd[1], F_SETFD, FD_CLOEXEC);
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return IDX_NONE;
    }
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        int devnull = open("/dev/null", O_WRONLY | O_CLOEXEC);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO) close(devnull);
        }
        linux_close_extra_fds();
        execvp(argv[0], (char *const *)argv);
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    __atomic_store_n(&g_linux_dialog_pid, pid, __ATOMIC_RELEASE);
    close(pipefd[1]);
    isize len = 0;
    while (len + 1 < out_cap) {
        isize r = (isize)read(pipefd[0], out_path + len, (usize)(out_cap - len - 1));
        if (r > 0) len += r;
        else if (r == 0) break;
        else if (errno != EINTR) break;
    }
    close(pipefd[0]);
    while (len > 0 && (out_path[len - 1] == '\n' || out_path[len - 1] == '\r')) len--;
    out_path[len] = 0;

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            __atomic_store_n(&g_linux_dialog_pid, 0, __ATOMIC_RELEASE);
            return IDX_NONE;
        }
    }
    __atomic_store_n(&g_linux_dialog_pid, 0, __ATOMIC_RELEASE);
    if (!WIFEXITED(status)) return IDX_NONE;
    return WEXITSTATUS(status);
}

b32 os_dialog_save_file(const char *title, const char *initial_dir, const char *default_name,
                        char *out_path, isize out_cap) {
    if (!out_path || out_cap <= 1) return 0;
    out_path[0] = 0;

    const char *t = (title && title[0]) ? title : "Save File";
    const char *name = (default_name && default_name[0]) ? default_name : "file";

    char init_path[LINUX_FS_PATH_CAP] = {0};
    if (initial_dir && initial_dir[0]) {
        isize dlen = cstr_len(initial_dir);
        if (dlen > 0 && initial_dir[dlen - 1] == '/') {
            cstr_fmt(init_path, (isize)sizeof(init_path), "%s%s", initial_dir, name);
        } else {
            cstr_fmt(init_path, (isize)sizeof(init_path), "%s/%s", initial_dir, name);
        }
    } else {
        cstr_copy_cstr(init_path, (isize)sizeof(init_path), name);
    }

    char title_arg[LINUX_DIALOG_TITLE_CAP];
    char fname_arg[LINUX_DIALOG_ARG_CAP];
    cstr_fmt(title_arg, (isize)sizeof(title_arg), "--title=%s", t);
    cstr_fmt(fname_arg, (isize)sizeof(fname_arg), "--filename=%s", init_path);

    /* 1. Zenity 3.x (with --confirm-overwrite), falling back to Zenity 4.x if flag rejected */
    const char *zen3_argv[] = {
        "zenity", "--file-selection", "--save", "--confirm-overwrite", title_arg, fname_arg, 0
    };
    i32 rc = linux_run_dialog_cmd(zen3_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    if (rc == LINUX_DIALOG_EXIT_CANCEL || rc == LINUX_DIALOG_EXIT_TIMEOUT) {
        out_path[0] = 0;
        return 0;
    }
    if (rc != LINUX_EXIT_EXEC_FAIL) {
        const char *zen4_argv[] = {
            "zenity", "--file-selection", "--save", title_arg, fname_arg, 0
        };
        rc = linux_run_dialog_cmd(zen4_argv, out_path, out_cap);
        if (rc == 0) return out_path[0] != 0;
        if (rc != LINUX_EXIT_EXEC_FAIL) {
            out_path[0] = 0;
            return 0;
        }
    }

    /* 2. KDE kdialog */
    const char *kd_argv[] = { "kdialog", "--getsavefilename", init_path, "--title", t, 0 };
    rc = linux_run_dialog_cmd(kd_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    if (rc != LINUX_EXIT_EXEC_FAIL) {
        out_path[0] = 0;
        return 0;
    }

    /* 3. qarma / yad fallbacks */
    const char *qa_argv[] = {
        "qarma", "--file-selection", "--save", "--confirm-overwrite", title_arg, fname_arg, 0
    };
    rc = linux_run_dialog_cmd(qa_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    if (rc != LINUX_EXIT_EXEC_FAIL) {
        out_path[0] = 0;
        return 0;
    }

    const char *yad_argv[] = {
        "yad", "--file", "--save", "--confirm-overwrite", title_arg, fname_arg, 0
    };
    rc = linux_run_dialog_cmd(yad_argv, out_path, out_cap);
    if (rc == 0) return out_path[0] != 0;
    out_path[0] = 0;
    return 0;
}

b32 os_get_exe_path(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    isize n = (isize)readlink("/proc/self/exe", out, (usize)(cap - 1));
    if (n <= 0) {
        out[0] = 0;
        return 0;
    }
    out[n] = 0;
    return 1;
}

b32 os_self_replace_and_restart(const char *staged_path) {
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)staged_path;
    return 1;
#endif
    if (!staged_path || !staged_path[0]) return 0;
    char exe_path[LINUX_FS_PATH_CAP];
    if (!os_get_exe_path(exe_path, (isize)sizeof(exe_path))) return 0;

    char tmp_path[LINUX_TMP_PATH_CAP];
    if (cstr_len(exe_path) + LINUX_TMP_SUFFIX_RESERVE >= (isize)sizeof(tmp_path)) return 0;

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(staged_path, MB(LINUX_SELF_REPLACE_MAX_MB), &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        return 0;
    }

    static u32 s_replace_seq = 0;
    int fd = -1;
    for (i32 tries = 0; tries < LINUX_ATOMIC_WRITE_TRIES; ++tries) {
        u32 seq = __atomic_add_fetch(&s_replace_seq, 1u, __ATOMIC_RELAXED);
        cstr_fmt(tmp_path, (isize)sizeof(tmp_path), "%s.%lld.%u.new", exe_path, (i64)getpid(), seq);
        fd = open(tmp_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, LINUX_DIR_MODE);
        if (fd >= 0 || errno != EEXIST) break;
    }
    if (fd < 0) {
        os_mem_free(data);
        return 0;
    }
    b32 ok = linux_write_all(fd, data, len);
    os_mem_free(data);
    if (ok && fchmod(fd, LINUX_DIR_MODE) != 0) ok = 0;
    if (ok && fsync(fd) != 0) ok = 0;
    if (close(fd) != 0) ok = 0;
    if (!ok || rename(tmp_path, exe_path) != 0) {
        unlink(tmp_path);
        return 0;
    }

    linux_close_extra_fds();
    char *argv[2] = { exe_path, 0 };
    execv(exe_path, argv);
    return 0;
}

#include "os_linux_ipc.h"
#include "os_linux_assoc.h"
#include "os_linux_fs_ext.h"
#include "os_linux_mime.h"
#include "platform/os_linux_proc.h"
