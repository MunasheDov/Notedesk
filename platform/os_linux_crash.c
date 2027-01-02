/*
 * Linux Platform: Crash Handler (POSIX signals + stacktrace), Self-Contained X11 Fatal/Crash Dialog
 * (zero FreeType dependency — works even when all fonts are missing), Rich FS Stat, & File-ID Rename Lookup.
 */

#define _GNU_SOURCE
#include "platform/os_linux_internal.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#ifdef __GLIBC__
#  include <execinfo.h>
#endif
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

enum {
    LC_ALT_STACK_BYTES   = 65536,
    LC_MAX_FRAMES        = 48,
    LC_REPORT_CAP        = 16384,
    LC_CTX_CAP           = 256,
    LC_PATH_CAP          = 512,
    LC_NAME_CAP          = 64,
    LC_HEX_DIGITS        = 16,
    LC_DEC_CAP           = 32,
    LC_FILE_MODE         = 0644,
    LC_DIR_MODE          = 0755,
    LC_POSIX_MODE_MASK   = 07777,
    LC_EXIT_SIG_BASE     = 128,
    LC_ADDR2LINE_CAP     = 512,
    LC_CLIP_PIPE_BYTES   = 32768,
    LC_SCAN_MAX_ENTRIES  = 4096,

    /* Minimal X11 Crash Dialog layout constants */
    LC_DLG_W             = 720,
    LC_DLG_H             = 500,
    LC_DLG_HDR_H         = 58,
    LC_DLG_FOOT_H        = 50,
    LC_DLG_PAD           = 14,
    LC_DLG_BTN_H         = 30,
    LC_DLG_BTN_COPY_W    = 150,
    LC_DLG_BTN_OPEN_W    = 175,
    LC_DLG_BTN_CLOSE_W   = 90,
    LC_DLG_BTN_GAP       = 10,
    LC_DLG_LINE_H        = 16,
    LC_DLG_SCROLL_STEP   = 3,
    LC_DLG_MAX_LINES     = 512,
    LC_DLG_BORDER_W      = 1,
    LC_DLG_TEXT_OFF_X    = 8,
    LC_DLG_TEXT_OFF_Y    = 13,
    LC_DLG_HDR_Y1        = 22,
    LC_DLG_HDR_Y2        = 44,
    LC_DLG_WHEEL_UP      = 4,
    LC_DLG_WHEEL_DN      = 5,
    LC_DLG_PROP_FMT_8    = 8,
    LC_DLG_PROP_FMT_32   = 32,
    LC_DLG_COL_BG        = 0x1E1E24,
    LC_DLG_COL_HDR       = 0x7A2328,
    LC_DLG_COL_BOX       = 0x141418,
    LC_DLG_COL_BORDER    = 0x45475A,
    LC_DLG_COL_BTN       = 0x313244,
    LC_DLG_COL_BTN_HOV   = 0x45475A,
    LC_DLG_COL_BTN_OK    = 0x2D6A4F,
    LC_DLG_COL_TEXT      = 0xECEFF4,
    LC_DLG_COL_MUTED     = 0xB8C0CC,
    LC_DLG_COL_ACCENT    = 0x89B4FA,
    LC_ARG_FLAG_LEN      = 15,
    LC_DEC_BASE          = 10,
    LC_NIB_BITS          = 4,
    LC_NIB_MASK          = 0xFu,
    LC_EXEC_FAIL_CODE    = 127,
    LC_X11_KEY_ESC_CODE  = 9,
    LC_CLIP_TGT_COUNT    = 3,
    LC_CLIP_TOOL_ARGV    = 4,
    LC_CLIP_PAD_INSET    = 4,
    LC_ARGV_CHILD_CAP    = 3,
    LC_HDR_MARK_LEN      = 5,
    LC_SAVED_PFX_LEN     = 23,
    LC_FP_ALIGN_MASK     = 7,
    LC_MAX_FRAME_STRIDE  = 1048576,
    LC_PROC_STATUS_CAP   = 2048,
    LC_CRASH_TIMEOUT_SEC = 3,
};

/* ---- Thread-Local Filesystem Error & Rich Stat ---- */

static _Thread_local OS_FsErr g_linux_fs_err = OS_FS_OK;

void linux_fs_set_err(OS_FsErr err) {
    g_linux_fs_err = err;
}

void linux_fs_set_errno(int err_no) {
    switch (err_no) {
        case 0:            g_linux_fs_err = OS_FS_OK; break;
        case ENOENT:       g_linux_fs_err = OS_FS_NOT_FOUND; break;
        case EACCES:
        case EPERM:        g_linux_fs_err = OS_FS_ACCESS_DENIED; break;
        case EISDIR:       g_linux_fs_err = OS_FS_IS_DIR; break;
        case EROFS:        g_linux_fs_err = OS_FS_READONLY; break;
        case ENOSPC:
        case EDQUOT:       g_linux_fs_err = OS_FS_DISK_FULL; break;
        case ETXTBSY:
        case EBUSY:
        case EAGAIN:       g_linux_fs_err = OS_FS_SHARING_VIOLATION; break;
        case ENAMETOOLONG: g_linux_fs_err = OS_FS_NAME_TOO_LONG; break;
        case EFBIG:
        case EOVERFLOW:    g_linux_fs_err = OS_FS_TOO_LARGE; break;
        default:           g_linux_fs_err = OS_FS_IO_ERROR; break;
    }
}

OS_FsErr os_fs_last_error(void) {
    return g_linux_fs_err;
}

u64 linux_peak_rss_bytes(void) {
    int fd = open("/proc/self/status", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        char buf[LC_PROC_STATUS_CAP];
        isize n = linux_read_all(fd, (u8 *)buf, (isize)sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            buf[n] = 0;
            Str key = STR("VmHWM:");
            Str rem = str_make(buf, n);
            while (rem.len > 0) {
                Cut ln = str_cut(rem, '\n');
                rem = ln.ok ? ln.tail : STR_EMPTY;
                if (!str_starts_with(ln.head, key)) continue;
                Str rest = str_trim(str_slice(ln.head, key.len, ln.head.len));
                isize dlen = 0;
                while (dlen < rest.len && ascii_is_digit(rest.data[dlen])) dlen++;
                i64 kb = 0;
                if (dlen > 0 && str_parse_i64(str_slice(rest, 0, dlen), &kb) && kb > 0) {
                    return (u64)kb * (u64)KB(1);
                }
                break;
            }
        }
    }
    struct rusage ru;
    mem_zero(&ru, sizeof(ru));
    if (getrusage(RUSAGE_SELF, &ru) != 0 || ru.ru_maxrss <= 0) return 0;
    return (u64)ru.ru_maxrss * (u64)KB(1);
}

b32 os_fs_stat_ex(const char *path, OS_FileInfo *out) {
    if (out) mem_zero(out, sizeof(*out));
    if (!path || !path[0] || !out) {
        g_linux_fs_err = OS_FS_NOT_FOUND;
        return 0;
    }
    struct stat lst;
    b32 is_link = (lstat(path, &lst) == 0 && S_ISLNK(lst.st_mode)) ? 1 : 0;
    struct stat st;
    if (stat(path, &st) != 0) {
        linux_fs_set_errno(errno);
        return 0;
    }
    out->is_symlink = is_link;
    out->is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
    out->is_regular = S_ISREG(st.st_mode) ? 1 : 0;
    out->size = out->is_dir ? 0 : (i64)st.st_size;
    out->mtime_sec = (i64)st.st_mtim.tv_sec;
    out->mtime_nsec = (i32)st.st_mtim.tv_nsec;
    out->dev_id = (u64)st.st_dev;
    out->file_id = (u64)st.st_ino;
    out->posix_mode = (u32)(st.st_mode & LC_POSIX_MODE_MASK);
    if (!out->is_dir) {
        out->is_readonly = (access(path, W_OK) != 0 && (errno == EACCES || errno == EROFS)) ? 1 : 0;
    }
    g_linux_fs_err = OS_FS_OK;
    return 1;
}

static b32 lc_scan_dir_for_id(const char *dir_path, u64 dev_id, u64 file_id,
                              char *out_path, isize out_cap) {
    DIR *dp = opendir(dir_path);
    if (!dp) return 0;
    b32 found = 0;
    isize dlen = cstr_len(dir_path);
    while (dlen > 1 && dir_path[dlen - 1] == '/') dlen--;
    for (i32 scanned = 0; scanned < LC_SCAN_MAX_ENTRIES; ++scanned) {
        struct dirent *ent = readdir(dp);
        if (!ent) break;
        const char *name = ent->d_name;
        if (!name[0] || (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))) continue;
        if (ent->d_ino != 0 && (u64)ent->d_ino != file_id) continue;
        char cand[LC_PATH_CAP];
        cstr_fmt(cand, (isize)sizeof(cand), "%.*s/%s", (int)dlen, dir_path, name);
        struct stat st;
        if (stat(cand, &st) == 0 && S_ISREG(st.st_mode) &&
            (u64)st.st_dev == dev_id && (u64)st.st_ino == file_id) {
            cstr_copy_cstr(out_path, out_cap, cand);
            found = 1;
            break;
        }
    }
    closedir(dp);
    return found;
}

b32 os_fs_find_by_id(const char *dir_path, u64 dev_id, u64 file_id,
                     char *out_path, isize out_cap) {
    if (!dir_path || !dir_path[0] || file_id == 0 || !out_path || out_cap <= 1) return 0;
    out_path[0] = 0;
    if (lc_scan_dir_for_id(dir_path, dev_id, file_id, out_path, out_cap)) return 1;
    /* Also check immediate parent directory in case file was moved one level up */
    const char *sep = cstr_find_last_char(dir_path, '/');
    if (sep && sep > dir_path) {
        char pdir[LC_PATH_CAP];
        isize plen = isize_min((isize)(sep - dir_path), (isize)sizeof(pdir) - 1);
        mem_copy(pdir, dir_path, (usize)plen);
        pdir[plen] = 0;
        if (lc_scan_dir_for_id(pdir, dev_id, file_id, out_path, out_cap)) return 1;
    }
    return 0;
}

/* ---- Async-Signal-Safe Crash Handler & Report Writer ---- */

static u8   g_alt_stack[LC_ALT_STACK_BYTES];
static char g_app_name[LC_NAME_CAP] = "Application";
static char g_app_ver[LC_NAME_CAP]  = "unknown";
static char g_crash_dir[LC_PATH_CAP];
static char g_exe_path[LC_PATH_CAP];
static char g_context[LC_CTX_CAP];
static char g_report_buf[LC_REPORT_CAP];
static char g_report_path[LC_PATH_CAP];
static void *g_frames[LC_MAX_FRAMES];
static volatile sig_atomic_t g_in_crash = 0;

typedef struct {
    char *buf;
    isize len;
    isize cap;
} LcBuf;

static void lc_put_str(LcBuf *b, const char *s) {
    if (!s) return;
    while (*s && b->len + 1 < b->cap) {
        b->buf[b->len++] = *s++;
    }
    b->buf[b->len] = 0;
}

static void lc_put_u64_dec(LcBuf *b, u64 v) {
    char tmp[LC_DEC_CAP];
    isize n = 0;
    if (v == 0) {
        tmp[n++] = '0';
    } else {
        while (v > 0 && n < LC_DEC_CAP) {
            tmp[n++] = (char)('0' + (v % (u64)LC_DEC_BASE));
            v /= (u64)LC_DEC_BASE;
        }
    }
    while (n > 0 && b->len + 1 < b->cap) {
        b->buf[b->len++] = tmp[--n];
    }
    b->buf[b->len] = 0;
}

static void lc_put_u64_hex(LcBuf *b, u64 v) {
    static const char kHex[] = "0123456789abcdef";
    lc_put_str(b, "0x");
    b32 started = 0;
    for (i32 sh = (LC_HEX_DIGITS - 1) * LC_NIB_BITS; sh >= 0; sh -= LC_NIB_BITS) {
        u32 nib = (u32)((v >> (u32)sh) & (u32)LC_NIB_MASK);
        if (nib != 0 || started || sh == 0) {
            started = 1;
            if (b->len + 1 < b->cap) b->buf[b->len++] = kHex[nib];
        }
    }
    b->buf[b->len] = 0;
}

static const char *lc_sig_name(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV (Segmentation Fault)";
        case SIGBUS:  return "SIGBUS (Bus Error)";
        case SIGFPE:  return "SIGFPE (Floating-Point / Divide-by-Zero Exception)";
        case SIGILL:  return "SIGILL (Illegal Instruction)";
        case SIGABRT: return "SIGABRT (Abort)";
        default:      return "Fatal Signal";
    }
}

static void lc_write_fd_all(int fd, const char *data, isize len) {
    isize off = 0;
    while (off < len) {
        isize n = (isize)write(fd, data + off, (usize)(len - off));
        if (n <= 0) {
            if (errno == EINTR) continue;
            break;
        }
        off += n;
    }
}

static int lc_capture_backtrace(void **out, int max_frames, const void *uctx) {
#ifdef __GLIBC__
    (void)uctx;
    return backtrace(out, max_frames);
#elif defined(__x86_64__)
    int count = 0;
    uptr fp = 0;
    if (uctx) {
        const ucontext_t *uc = (const ucontext_t *)uctx;
        uptr rip = (uptr)uc->uc_mcontext.gregs[REG_RIP];
        if (rip && count < max_frames) out[count++] = (void *)rip;
        fp = (uptr)uc->uc_mcontext.gregs[REG_RBP];
    } else {
        fp = (uptr)__builtin_frame_address(0);
    }
    while (fp && (fp & (uptr)LC_FP_ALIGN_MASK) == 0u && count < max_frames) {
        void *const *frame = (void *const *)fp;
        uptr next_fp = (uptr)frame[0];
        void *ret_pc = frame[1];
        if (!ret_pc) break;
        out[count++] = ret_pc;
        if (next_fp <= fp || next_fp - fp > (uptr)LC_MAX_FRAME_STRIDE) break;
        fp = next_fp;
    }
    return count;
#else
    (void)out;
    (void)max_frames;
    (void)uctx;
    return 0;
#endif
}

static void lc_signal_handler(int sig, siginfo_t *si, void *uctx) {
    if (g_in_crash) _exit(LC_EXIT_SIG_BASE + sig);
    g_in_crash = 1;
    /* Guarantee termination if any libc lock is held during SIGABRT/malloc corruption */
    signal(SIGALRM, SIG_DFL);
    (void)alarm(LC_CRASH_TIMEOUT_SEC);

    LcBuf b = { g_report_buf, 0, (isize)sizeof(g_report_buf) };
    g_report_buf[0] = 0;

    lc_put_str(&b, g_app_name);
    lc_put_str(&b, " Crash Report\n========================================\n");
    lc_put_str(&b, "Version:  ");
    lc_put_str(&b, g_app_ver);
    lc_put_str(&b, "\nPlatform: Linux x86_64\nPID:      ");
    lc_put_u64_dec(&b, (u64)getpid());
    lc_put_str(&b, "\nSignal:   ");
    lc_put_str(&b, lc_sig_name(sig));
    lc_put_str(&b, " (");
    lc_put_u64_dec(&b, (u64)sig);
    lc_put_str(&b, ")\n");
    if (si) {
        lc_put_str(&b, "Faulting Address: ");
        lc_put_u64_hex(&b, (u64)(uptr)si->si_addr);
        lc_put_str(&b, "\n");
    }
    if (g_context[0]) {
        lc_put_str(&b, "Context:  ");
        lc_put_str(&b, g_context);
        lc_put_str(&b, "\n");
    }
    if (g_exe_path[0]) {
        lc_put_str(&b, "Binary:   ");
        lc_put_str(&b, g_exe_path);
        lc_put_str(&b, "\n");
    }

#if defined(__x86_64__)
    if (uctx) {
        const ucontext_t *uc = (const ucontext_t *)uctx;
        lc_put_str(&b, "Registers: RIP=");
        lc_put_u64_hex(&b, (u64)uc->uc_mcontext.gregs[REG_RIP]);
        lc_put_str(&b, "  RSP=");
        lc_put_u64_hex(&b, (u64)uc->uc_mcontext.gregs[REG_RSP]);
        lc_put_str(&b, "  RBP=");
        lc_put_u64_hex(&b, (u64)uc->uc_mcontext.gregs[REG_RBP]);
        lc_put_str(&b, "\n");
    }
#else
    (void)uctx;
#endif

    lc_put_str(&b, "\nStacktrace:\n");
    int nframes = lc_capture_backtrace(g_frames, LC_MAX_FRAMES, uctx);
    for (int i = 0; i < nframes; ++i) {
        lc_put_str(&b, "  #");
        lc_put_u64_dec(&b, (u64)i);
        lc_put_str(&b, "  ");
        lc_put_u64_hex(&b, (u64)(uptr)g_frames[i]);
        Dl_info dli;
        if (dladdr(g_frames[i], &dli) != 0 && dli.dli_fname) {
            u64 rel = (u64)((uptr)g_frames[i] - (uptr)dli.dli_fbase);
            lc_put_str(&b, "  ");
            lc_put_str(&b, dli.dli_fname);
            lc_put_str(&b, " (+");
            lc_put_u64_hex(&b, rel);
            lc_put_str(&b, ")");
            if (dli.dli_sname) {
                lc_put_str(&b, " ");
                lc_put_str(&b, dli.dli_sname);
            }
        }
        lc_put_str(&b, "\n");
    }

    /* Write crash report file directly with raw syscalls */
    LcBuf pb = { g_report_path, 0, (isize)sizeof(g_report_path) };
    g_report_path[0] = 0;
    const char *dir = g_crash_dir[0] ? g_crash_dir : "/tmp";
    lc_put_str(&pb, dir);
    lc_put_str(&pb, "/crash_");
    lc_put_u64_dec(&pb, (u64)time(0));
    lc_put_str(&pb, "_");
    lc_put_u64_dec(&pb, (u64)getpid());
    lc_put_str(&pb, ".txt");

    int fd = open(g_report_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, LC_FILE_MODE);
    if (fd >= 0) {
        lc_write_fd_all(fd, g_report_buf, b.len);
        close(fd);
    }

    lc_write_fd_all(STDERR_FILENO, "\n", 1);
    lc_write_fd_all(STDERR_FILENO, g_report_buf, b.len);
    if (fd >= 0) {
        lc_write_fd_all(STDERR_FILENO, "Crash report saved to: ", LC_SAVED_PFX_LEN);
        lc_write_fd_all(STDERR_FILENO, g_report_path, pb.len);
        lc_write_fd_all(STDERR_FILENO, "\n", 1);
    }

    /* Spawn clean self-viewer process to display crash dialog safely */
    if (fd >= 0 && g_exe_path[0]) {
        pid_t child = fork();
        if (child == 0) {
            char arg[LC_PATH_CAP + LC_ARG_FLAG_LEN + 2];
            LcBuf ab = { arg, 0, (isize)sizeof(arg) };
            lc_put_str(&ab, "--crash-report=");
            lc_put_str(&ab, g_report_path);
            char *argv_v[LC_ARGV_CHILD_CAP];
            argv_v[0] = g_exe_path;
            argv_v[1] = arg;
            argv_v[2] = 0;
            execv(g_exe_path, argv_v);
            _exit(1);
        }
    }
    _exit(LC_EXIT_SIG_BASE + sig);
}

void os_crash_init(const char *app_name, const char *version, const char *crash_dir) {
    if (app_name && app_name[0]) cstr_copy_cstr(g_app_name, (isize)sizeof(g_app_name), app_name);
    if (version && version[0]) cstr_copy_cstr(g_app_ver, (isize)sizeof(g_app_ver), version);
    if (crash_dir && crash_dir[0]) {
        cstr_copy_cstr(g_crash_dir, (isize)sizeof(g_crash_dir), crash_dir);
        os_fs_mkdir_p(g_crash_dir);
    }
    isize elen = (isize)readlink("/proc/self/exe", g_exe_path, sizeof(g_exe_path) - 1);
    if (elen > 0) g_exe_path[elen] = 0;

    signal(SIGPIPE, SIG_IGN);
#ifdef __GLIBC__
    {
        /* Pre-load libgcc_s.so.1 outside signal context so backtrace() never dlopen/malloc-deadlocks */
        void *warm[1];
        (void)backtrace(warm, 1);
    }
#endif

    stack_t ss;
    mem_zero(&ss, sizeof(ss));
    ss.ss_sp = g_alt_stack;
    ss.ss_size = sizeof(g_alt_stack);
    (void)sigaltstack(&ss, 0);

    struct sigaction sa;
    mem_zero(&sa, sizeof(sa));
    sa.sa_sigaction = lc_signal_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    (void)sigaction(SIGSEGV, &sa, 0);
    (void)sigaction(SIGBUS, &sa, 0);
    (void)sigaction(SIGFPE, &sa, 0);
    (void)sigaction(SIGILL, &sa, 0);
    (void)sigaction(SIGABRT, &sa, 0);
}

void os_crash_set_context(const char *context_utf8) {
    if (!context_utf8) {
        g_context[0] = 0;
        return;
    }
    cstr_copy_cstr(g_context, (isize)sizeof(g_context), context_utf8);
}

/* ---- Reveal File in File Manager ---- */

void os_reveal_in_file_manager(const char *file_path) {
    if (!file_path || !file_path[0]) return;
    char parent[LC_PATH_CAP];
    parent[0] = 0;
    const char *sep = cstr_find_last_char(file_path, '/');
    if (sep && sep > file_path) {
        isize plen = isize_min((isize)(sep - file_path), (isize)sizeof(parent) - 1);
        mem_copy(parent, file_path, (usize)plen);
        parent[plen] = 0;
    } else {
        cstr_copy_cstr(parent, (isize)sizeof(parent), file_path);
    }

    pid_t pid = fork();
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        /* Try D-Bus FileManager1.ShowItems to select the exact file, else xdg-open parent dir */
        char uri_arg[LC_PATH_CAP + LC_NAME_CAP];
        cstr_fmt(uri_arg, (isize)sizeof(uri_arg), "array:string:file://%s", file_path);
        pid_t db = fork();
        if (db == 0) {
            execlp("dbus-send", "dbus-send", "--session", "--print-reply",
                   "--dest=org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                   "org.freedesktop.FileManager1.ShowItems", uri_arg, "string:", (char *)0);
            _exit(LC_EXEC_FAIL_CODE);
        }
        int st = 1;
        if (db > 0 && waitpid(db, &st, 0) > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0) {
            _exit(0);
        }
        execlp("xdg-open", "xdg-open", parent, (char *)0);
        _exit(LC_EXEC_FAIL_CODE);
    }
}

/* ---- External Clipboard Helper (so clipboard persists after dialog closes) ---- */

static void lc_try_persist_clipboard(const char *text, isize len) {
    static const char *const kTools[][LC_CLIP_TOOL_ARGV] = {
        { "wl-copy", 0, 0, 0 },
        { "xclip", "-selection", "clipboard", 0 },
        { "xsel", "--clipboard", "--input", 0 },
    };
    for (isize i = 0; i < (isize)countof(kTools); ++i) {
        int pfd[2];
        if (pipe(pfd) != 0) continue;
        pid_t pid = fork();
        if (pid == 0) {
            close(pfd[1]);
            dup2(pfd[0], STDIN_FILENO);
            close(pfd[0]);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) {
                dup2(dn, STDOUT_FILENO);
                dup2(dn, STDERR_FILENO);
                close(dn);
            }
            execvp(kTools[i][0], (char *const *)kTools[i]);
            _exit(LC_EXEC_FAIL_CODE);
        }
        close(pfd[0]);
        if (pid > 0) {
            lc_write_fd_all(pfd[1], text, len);
            close(pfd[1]);
            int st = 1;
            if (waitpid(pid, &st, 0) > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0) return;
        } else {
            close(pfd[1]);
        }
    }
}

/* ---- Self-Contained Minimal X11 Fatal / Crash Dialog (Zero FreeType Dependency) ---- */

typedef struct {
    Display *(*open_display)(const char *);
    int      (*close_display)(Display *);
    Window   (*create_simple_window)(Display *, Window, int, int, unsigned int, unsigned int,
                                     unsigned int, unsigned long, unsigned long);
    int      (*destroy_window)(Display *, Window);
    int      (*map_window)(Display *, Window);
    int      (*store_name)(Display *, Window, const char *);
    int      (*select_input)(Display *, Window, long);
    int      (*next_event)(Display *, XEvent *);
    GC       (*create_gc)(Display *, Drawable, unsigned long, XGCValues *);
    int      (*free_gc)(Display *, GC);
    int      (*set_foreground)(Display *, GC, unsigned long);
    int      (*fill_rectangle)(Display *, Drawable, GC, int, int, unsigned int, unsigned int);
    int      (*draw_rectangle)(Display *, Drawable, GC, int, int, unsigned int, unsigned int);
    int      (*draw_string)(Display *, Drawable, GC, int, int, const char *, int);
    int      (*set_clip_rectangles)(Display *, GC, int, int, XRectangle *, int, int);
    int      (*set_clip_mask)(Display *, GC, Pixmap);
    XFontStruct *(*load_query_font)(Display *, const char *);
    int      (*set_font)(Display *, GC, Font);
    int      (*free_font)(Display *, XFontStruct *);
    Atom     (*intern_atom)(Display *, const char *, Bool);
    Status   (*set_wm_protocols)(Display *, Window, Atom *, int);
    int      (*set_selection_owner)(Display *, Atom, Window, Time);
    int      (*change_property)(Display *, Window, Atom, Atom, int, int, const unsigned char *, int);
    Status   (*send_event)(Display *, Window, Bool, long, XEvent *);
    int      (*flush)(Display *);
} LcX11Api;

static b32 lc_load_x11(LcX11Api *api, void **out_lib) {
    mem_zero(api, sizeof(*api));
    void *lib = dlopen("libX11.so.6", RTLD_LAZY);
    if (!lib) lib = dlopen("libX11.so", RTLD_LAZY);
    if (!lib) return 0;
    *out_lib = lib;
    *(void **)&api->open_display         = dlsym(lib, "XOpenDisplay");
    *(void **)&api->close_display        = dlsym(lib, "XCloseDisplay");
    *(void **)&api->create_simple_window = dlsym(lib, "XCreateSimpleWindow");
    *(void **)&api->destroy_window       = dlsym(lib, "XDestroyWindow");
    *(void **)&api->map_window           = dlsym(lib, "XMapWindow");
    *(void **)&api->store_name           = dlsym(lib, "XStoreName");
    *(void **)&api->select_input         = dlsym(lib, "XSelectInput");
    *(void **)&api->next_event           = dlsym(lib, "XNextEvent");
    *(void **)&api->create_gc            = dlsym(lib, "XCreateGC");
    *(void **)&api->free_gc              = dlsym(lib, "XFreeGC");
    *(void **)&api->set_foreground       = dlsym(lib, "XSetForeground");
    *(void **)&api->fill_rectangle       = dlsym(lib, "XFillRectangle");
    *(void **)&api->draw_rectangle       = dlsym(lib, "XDrawRectangle");
    *(void **)&api->draw_string          = dlsym(lib, "XDrawString");
    *(void **)&api->set_clip_rectangles  = dlsym(lib, "XSetClipRectangles");
    *(void **)&api->set_clip_mask        = dlsym(lib, "XSetClipMask");
    *(void **)&api->load_query_font      = dlsym(lib, "XLoadQueryFont");
    *(void **)&api->set_font             = dlsym(lib, "XSetFont");
    *(void **)&api->free_font            = dlsym(lib, "XFreeFont");
    *(void **)&api->intern_atom          = dlsym(lib, "XInternAtom");
    *(void **)&api->set_wm_protocols     = dlsym(lib, "XSetWMProtocols");
    *(void **)&api->set_selection_owner  = dlsym(lib, "XSetSelectionOwner");
    *(void **)&api->change_property      = dlsym(lib, "XChangeProperty");
    *(void **)&api->send_event           = dlsym(lib, "XSendEvent");
    *(void **)&api->flush                = dlsym(lib, "XFlush");
    return (api->open_display && api->create_simple_window && api->next_event &&
            api->create_gc && api->fill_rectangle && api->draw_string &&
            api->intern_atom && api->set_selection_owner && api->send_event) ? 1 : 0;
}

static b32 lc_pt_in(int x, int y, int rx, int ry, int rw, int rh) {
    return (x >= rx && x < rx + rw && y >= ry && y < ry + rh) ? 1 : 0;
}

static void lc_draw_btn(const LcX11Api *x11, Display *dpy, Window win, GC gc,
                        int rx, int ry, int rw, int rh, const char *lbl,
                        unsigned long fill_col, unsigned long text_col) {
    x11->set_foreground(dpy, gc, fill_col);
    x11->fill_rectangle(dpy, win, gc, rx, ry, (unsigned int)rw, (unsigned int)rh);
    x11->set_foreground(dpy, gc, LC_DLG_COL_BORDER);
    x11->draw_rectangle(dpy, win, gc, rx, ry, (unsigned int)(rw - 1), (unsigned int)(rh - 1));
    x11->set_foreground(dpy, gc, text_col);
    int n = (int)cstr_len(lbl);
    int tx = rx + LC_DLG_TEXT_OFF_X;
    int ty = ry + (rh + LC_DLG_TEXT_OFF_Y) / 2 - 2;
    x11->draw_string(dpy, win, gc, tx, ty, lbl, n);
}

void os_show_fatal_dialog(const char *title, const char *summary,
                          const char *details, const char *log_path) {
    const char *ttl = (title && title[0]) ? title : "Fatal Error";
    const char *sum = (summary && summary[0]) ? summary : "An unexpected error occurred.";
    const char *det = (details && details[0]) ? details : "";
    const char *lpath = (log_path && log_path[0]) ? log_path : "";

    /* Always write to stderr as well so headless/terminal users see it */
    lc_write_fd_all(STDERR_FILENO, "\n=== ", LC_HDR_MARK_LEN);
    lc_write_fd_all(STDERR_FILENO, ttl, cstr_len(ttl));
    lc_write_fd_all(STDERR_FILENO, " ===\n", LC_HDR_MARK_LEN);
    lc_write_fd_all(STDERR_FILENO, sum, cstr_len(sum));
    lc_write_fd_all(STDERR_FILENO, "\n", 1);
    if (det[0]) {
        lc_write_fd_all(STDERR_FILENO, det, cstr_len(det));
        lc_write_fd_all(STDERR_FILENO, "\n", 1);
    }

    LcX11Api x11;
    void *xlib = 0;
    if (!lc_load_x11(&x11, &xlib)) return;
    Display *dpy = x11.open_display(0);
    if (!dpy) {
        dlclose(xlib);
        return;
    }

    int screen = DefaultScreen(dpy);
    Window root = RootWindow(dpy, screen);
    int win_w = LC_DLG_W;
    int win_h = LC_DLG_H;
    Window win = x11.create_simple_window(dpy, root, 0, 0, (unsigned int)win_w, (unsigned int)win_h,
                                          LC_DLG_BORDER_W, LC_DLG_COL_BORDER, LC_DLG_COL_BG);
    if (!win) {
        x11.close_display(dpy);
        dlclose(xlib);
        return;
    }
    x11.store_name(dpy, win, ttl);
    Atom wm_del = x11.intern_atom(dpy, "WM_DELETE_WINDOW", False);
    Atom a_clip = x11.intern_atom(dpy, "CLIPBOARD", False);
    Atom a_utf8 = x11.intern_atom(dpy, "UTF8_STRING", False);
    Atom a_tgts = x11.intern_atom(dpy, "TARGETS", False);
    if (x11.set_wm_protocols) x11.set_wm_protocols(dpy, win, &wm_del, 1);

    x11.select_input(dpy, win, ExposureMask | StructureNotifyMask | KeyPressMask |
                               ButtonPressMask | PointerMotionMask);
    GC gc = x11.create_gc(dpy, win, 0, 0);
    XFontStruct *font = x11.load_query_font ? x11.load_query_font(dpy, "fixed") : 0;
    if (font && x11.set_font) x11.set_font(dpy, gc, font->fid);

    /* Split details into display lines */
    const char *line_ptrs[LC_DLG_MAX_LINES];
    int line_lens[LC_DLG_MAX_LINES];
    int line_cnt = 0;
    const char *p = det;
    while (*p && line_cnt < LC_DLG_MAX_LINES) {
        const char *ls = p;
        while (*p && *p != '\n' && *p != '\r') p++;
        line_ptrs[line_cnt] = ls;
        line_lens[line_cnt] = (int)(p - ls);
        line_cnt++;
        if (*p == '\r') p++;
        if (*p == '\n') p++;
    }

    int scroll_y = 0;
    int mx = -1;
    int my = -1;
    b32 copied = 0;
    b32 running = 1;
    x11.map_window(dpy, win);
    x11.flush(dpy);

    while (running) {
        XEvent ev;
        x11.next_event(dpy, &ev);
        int box_x = LC_DLG_PAD;
        int box_y = LC_DLG_HDR_H + LC_DLG_PAD;
        int box_w = i32_max(1, win_w - LC_DLG_PAD * 2);
        int box_h = i32_max(1, win_h - LC_DLG_HDR_H - LC_DLG_FOOT_H - LC_DLG_PAD * 2);
        int vis_lines = i32_max(1, (box_h - LC_DLG_TEXT_OFF_X) / LC_DLG_LINE_H);
        int max_scroll = i32_max(0, line_cnt - vis_lines);
        int by = win_h - LC_DLG_FOOT_H + (LC_DLG_FOOT_H - LC_DLG_BTN_H) / 2;
        int b1x = LC_DLG_PAD;
        int b2x = b1x + LC_DLG_BTN_COPY_W + LC_DLG_BTN_GAP;
        int b3x = win_w - LC_DLG_PAD - LC_DLG_BTN_CLOSE_W;
        b32 need_paint = 0;

        if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == wm_del) {
            running = 0;
        } else if (ev.type == ConfigureNotify) {
            win_w = ev.xconfigure.width;
            win_h = ev.xconfigure.height;
            need_paint = 1;
        } else if (ev.type == Expose && ev.xexpose.count == 0) {
            need_paint = 1;
        } else if (ev.type == MotionNotify) {
            mx = ev.xmotion.x;
            my = ev.xmotion.y;
            need_paint = 1;
        } else if (ev.type == KeyPress) {
            if (ev.xkey.keycode == LC_X11_KEY_ESC_CODE) running = 0;
            scroll_y = i32_clamp(0, scroll_y, max_scroll);
            need_paint = 1;
        } else if (ev.type == ButtonPress) {
            int bx = ev.xbutton.x;
            int bcy = ev.xbutton.y;
            if (ev.xbutton.button == LC_DLG_WHEEL_UP) {
                scroll_y = i32_max(0, scroll_y - LC_DLG_SCROLL_STEP);
                need_paint = 1;
            } else if (ev.xbutton.button == LC_DLG_WHEEL_DN) {
                scroll_y = i32_min(max_scroll, scroll_y + LC_DLG_SCROLL_STEP);
                need_paint = 1;
            } else if (ev.xbutton.button == 1) {
                if (lc_pt_in(bx, bcy, b1x, by, LC_DLG_BTN_COPY_W, LC_DLG_BTN_H)) {
                    x11.set_selection_owner(dpy, a_clip, win, CurrentTime);
                    x11.set_selection_owner(dpy, XA_PRIMARY, win, CurrentTime);
                    lc_try_persist_clipboard(det, cstr_len(det));
                    copied = 1;
                    need_paint = 1;
                } else if (lpath[0] && lc_pt_in(bx, bcy, b2x, by, LC_DLG_BTN_OPEN_W, LC_DLG_BTN_H)) {
                    os_reveal_in_file_manager(lpath);
                } else if (lc_pt_in(bx, bcy, b3x, by, LC_DLG_BTN_CLOSE_W, LC_DLG_BTN_H)) {
                    running = 0;
                }
            }
        } else if (ev.type == SelectionRequest) {
            XSelectionRequestEvent *req = &ev.xselectionrequest;
            XSelectionEvent resp;
            mem_zero(&resp, sizeof(resp));
            resp.type = SelectionNotify;
            resp.display = req->display;
            resp.requestor = req->requestor;
            resp.selection = req->selection;
            resp.target = req->target;
            resp.time = req->time;
            resp.property = req->property ? req->property : req->target;
            if (req->target == a_tgts) {
                Atom ts[LC_CLIP_TGT_COUNT] = { a_tgts, a_utf8, XA_STRING };
                x11.change_property(dpy, req->requestor, resp.property, XA_ATOM, LC_DLG_PROP_FMT_32,
                                    PropModeReplace, (const unsigned char *)ts, LC_CLIP_TGT_COUNT);
            } else if (req->target == a_utf8 || req->target == XA_STRING) {
                x11.change_property(dpy, req->requestor, resp.property, req->target, LC_DLG_PROP_FMT_8,
                                    PropModeReplace, (const unsigned char *)det, (int)cstr_len(det));
            } else {
                resp.property = None;
            }
            x11.send_event(dpy, req->requestor, False, 0, (XEvent *)&resp);
            x11.flush(dpy);
        }

        if (need_paint && running) {
            x11.set_foreground(dpy, gc, LC_DLG_COL_BG);
            x11.fill_rectangle(dpy, win, gc, 0, 0, (unsigned int)win_w, (unsigned int)win_h);

            x11.set_foreground(dpy, gc, LC_DLG_COL_HDR);
            x11.fill_rectangle(dpy, win, gc, 0, 0, (unsigned int)win_w, LC_DLG_HDR_H);
            x11.set_foreground(dpy, gc, LC_DLG_COL_TEXT);
            x11.draw_string(dpy, win, gc, LC_DLG_PAD, LC_DLG_HDR_Y1, ttl, (int)cstr_len(ttl));
            x11.set_foreground(dpy, gc, LC_DLG_COL_MUTED);
            x11.draw_string(dpy, win, gc, LC_DLG_PAD, LC_DLG_HDR_Y2, sum, (int)cstr_len(sum));

            x11.set_foreground(dpy, gc, LC_DLG_COL_BOX);
            x11.fill_rectangle(dpy, win, gc, box_x, box_y, (unsigned int)box_w, (unsigned int)box_h);
            x11.set_foreground(dpy, gc, LC_DLG_COL_BORDER);
            x11.draw_rectangle(dpy, win, gc, box_x, box_y, (unsigned int)(box_w - 1), (unsigned int)(box_h - 1));

            if (x11.set_clip_rectangles) {
                XRectangle cr = { (short)(box_x + 2), (short)(box_y + 2),
                                  (unsigned short)i32_max(1, box_w - LC_CLIP_PAD_INSET),
                                  (unsigned short)i32_max(1, box_h - LC_CLIP_PAD_INSET) };
                x11.set_clip_rectangles(dpy, gc, 0, 0, &cr, 1, Unsorted);
            }
            x11.set_foreground(dpy, gc, LC_DLG_COL_TEXT);
            int ty = box_y + LC_DLG_LINE_H;
            for (int li = scroll_y; li < line_cnt && ty < box_y + box_h - 2; ++li) {
                x11.draw_string(dpy, win, gc, box_x + LC_DLG_TEXT_OFF_X, ty, line_ptrs[li], line_lens[li]);
                ty += LC_DLG_LINE_H;
            }
            if (x11.set_clip_mask) x11.set_clip_mask(dpy, gc, None);

            unsigned long c1 = copied ? LC_DLG_COL_BTN_OK
                                      : (lc_pt_in(mx, my, b1x, by, LC_DLG_BTN_COPY_W, LC_DLG_BTN_H)
                                             ? LC_DLG_COL_BTN_HOV : LC_DLG_COL_BTN);
            lc_draw_btn(&x11, dpy, win, gc, b1x, by, LC_DLG_BTN_COPY_W, LC_DLG_BTN_H,
                        copied ? "Copied to Clipboard" : "Copy to Clipboard", c1, LC_DLG_COL_TEXT);
            if (lpath[0]) {
                unsigned long c2 = lc_pt_in(mx, my, b2x, by, LC_DLG_BTN_OPEN_W, LC_DLG_BTN_H)
                                       ? LC_DLG_COL_BTN_HOV : LC_DLG_COL_BTN;
                lc_draw_btn(&x11, dpy, win, gc, b2x, by, LC_DLG_BTN_OPEN_W, LC_DLG_BTN_H,
                            "Open in File System", c2, LC_DLG_COL_ACCENT);
            }
            unsigned long c3 = lc_pt_in(mx, my, b3x, by, LC_DLG_BTN_CLOSE_W, LC_DLG_BTN_H)
                                   ? LC_DLG_COL_BTN_HOV : LC_DLG_COL_BTN;
            lc_draw_btn(&x11, dpy, win, gc, b3x, by, LC_DLG_BTN_CLOSE_W, LC_DLG_BTN_H,
                        "Close", c3, LC_DLG_COL_TEXT);
            x11.flush(dpy);
        }
    }

    if (font && x11.free_font) x11.free_font(dpy, font);
    x11.free_gc(dpy, gc);
    x11.destroy_window(dpy, win);
    x11.close_display(dpy);
    dlclose(xlib);
}

b32 os_crash_maybe_run_viewer(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (!argv[i]) continue;
        Str a = str_from_cstr(argv[i]);
        if (str_starts_with(a, STR("--crash-report="))) {
            const char *path = argv[i] + LC_ARG_FLAG_LEN;
            u8 *data = 0;
            isize len = 0;
            if (!os_fs_read_file(path, LC_REPORT_CAP, &data, &len) || !data) {
                os_show_fatal_dialog("Crash Report", "Crash report file could not be read.", path, path);
                return 1;
            }
            char summary[LC_CTX_CAP];
            cstr_fmt(summary, (isize)sizeof(summary), "Application exited unexpectedly. Report saved to: %s", path);
            os_show_fatal_dialog("Application Crashed", summary, (const char *)data, path);
            os_mem_free(data);
            return 1;
        }
    }
    return 0;
}

/* ---- Bounded CoW Fork Batch Runner (Max 2 Concurrent Workers for Headless Multiverse) ---- */

typedef i32 (*LinuxCowFn)(void *ctx, u8 *out_buf, isize out_cap, isize *out_len);

i32 linux_cow_run_batch(LinuxCowFn fn, void **ctxs, u8 **out_bufs, isize out_cap,
                        isize *out_lens, i32 count, i32 max_concurrent) {
    if (!fn || !ctxs || !out_bufs || !out_lens || count <= 0 || out_cap <= 0) return 0;
    enum { LC_COW_HARD_MAX = 2, LC_COW_CAP = 1024 };
    i32 conc = i32_clamp(1, max_concurrent, LC_COW_HARD_MAX);
    isize cap = isize_min(out_cap, (isize)LC_COW_CAP);
    i32 completed = 0;
    i32 base = 0;
    while (base < count) {
        i32 batch = i32_min(conc, count - base);
        pid_t pids[LC_COW_HARD_MAX] = { 0, 0 };
        int pfds[LC_COW_HARD_MAX][2] = { { -1, -1 }, { -1, -1 } };
        for (i32 bi = 0; bi < batch; ++bi) {
            i32 idx = base + bi;
            out_lens[idx] = 0;
            if (pipe(pfds[bi]) != 0) {
                pfds[bi][0] = -1;
                pfds[bi][1] = -1;
                continue;
            }
            pid_t pid = fork();
            if (pid == 0) {
                close(pfds[bi][0]);
                u8 local_buf[LC_COW_CAP];
                mem_zero(local_buf, sizeof(local_buf));
                isize n = 0;
                (void)fn(ctxs[idx], local_buf, cap, &n);
                n = isize_clamp(0, n, cap);
                if (n > 0) {
                    isize woff = 0;
                    while (woff < n) {
                        isize wr = (isize)write(pfds[bi][1], local_buf + woff, (usize)(n - woff));
                        if (wr <= 0) break;
                        woff += (isize)wr;
                    }
                }
                close(pfds[bi][1]);
                _exit(0);
            } else if (pid > 0) {
                close(pfds[bi][1]);
                pfds[bi][1] = -1;
                pids[bi] = pid;
            } else {
                close(pfds[bi][0]);
                close(pfds[bi][1]);
                pfds[bi][0] = -1;
                pfds[bi][1] = -1;
            }
        }
        for (i32 bi = 0; bi < batch; ++bi) {
            i32 idx = base + bi;
            if (pfds[bi][0] >= 0) {
                isize roff = 0;
                while (roff < cap) {
                    isize rd = (isize)read(pfds[bi][0], out_bufs[idx] + roff, (usize)(cap - roff));
                    if (rd <= 0) break;
                    roff += (isize)rd;
                }
                close(pfds[bi][0]);
                out_lens[idx] = roff;
            }
            if (pids[bi] > 0) {
                int st = 0;
                (void)waitpid(pids[bi], &st, 0);
                completed++;
            }
        }
        base += batch;
    }
    return completed;
}
