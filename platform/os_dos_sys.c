/*
 * 32-bit Protected-Mode DOS (DJGPP / DPMI) System Backend (Pure C11):
 *   - Freestanding memory allocator (sbrk free-list on DJGPP, mmap on host mock)
 *   - Single-threaded cooperative mutex/cond/thread primitives
 *   - High-resolution clock, filesystem (8.3 + DOSLFN), atomic save, clipboard
 *   - Pure-C PNG + GIF image decoder & PNG encoder (base_inflate.h, base_gif.h, base_png.h)
 *   - Crash handler (SIGSEGV/SIGFPE/SIGABRT/SIGILL) restoring VGA text mode 03h + EBP trace
 *
 * Zero libc headers/calls, zero app-domain types.
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#define OS_DOS_NEED_IMG_CODEC
#include "platform/os_dos_internal.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

extern int   rename(const char *oldpath, const char *newpath);
extern char *getenv(const char *name);

#ifndef __DJGPP__
#include <sys/mman.h>
#endif

enum {
    DOS_MEM_ALIGN = 16u, DOS_MEM_ALIGN_MASK = DOS_MEM_ALIGN - 1u, DOS_MEM_SBRK_MIN = 65536u,
    DOS_MEM_HDR_BYTES = 32u, DOS_MEM_MAGIC = 0x444F534Du,
    DOS_NS_PER_SEC_U64 = 1000000000ull, DOS_NS_PER_MS_U64 = 1000000ull, DOS_US_PER_MS = 1000,
    DOS_FILE_MODE = 0644, DOS_DIR_MODE = 0755, DOS_POSIX_MODE_MASK = 07777u,
    DOS_IO_CHUNK = 65536, DOS_FS_READ_DEFAULT_MB = 64, DOS_FS_TMP_CAP = 544,
    DOS_HEX_NIBBLES = 8, DOS_HEX_SHIFT = 4, DOS_HEX_MASK = 0x0Fu,
    DOS_CRASH_BUF_CAP = 4096, DOS_CRASH_CTX_CAP = 256, DOS_CRASH_NAME_CAP = 64,
    DOS_CRASH_FRAMES_MAX = 16, DOS_CRASH_EXIT_BASE = 128,
    DOS_STDIN_FD = 0, DOS_STDOUT_FD = 1, DOS_STDERR_FD = 2,
    DOS_O_BINARY_FLAG =
#ifdef O_BINARY
        O_BINARY,
#else
        0,
#endif
};

static const f64 DOS_INV_NS_PER_SEC = 1e-9;
static const f64 DOS_BYTES_PER_MB   = 1048576.0;

/* ---- Freestanding Memory Allocator (Zero Libc malloc/free) ---- */

static u64 g_dos_mem_live = 0u;
static u64 g_dos_mem_peak = 0u;

static inline usize dos_align_up(usize n) {
    return (n + DOS_MEM_ALIGN_MASK) & ~(usize)DOS_MEM_ALIGN_MASK;
}

static inline void dos_mem_track_add(usize n) {
    g_dos_mem_live += (u64)n;
    if (g_dos_mem_live > g_dos_mem_peak) g_dos_mem_peak = g_dos_mem_live;
}

static inline void dos_mem_track_sub(usize n) {
    g_dos_mem_live = (g_dos_mem_live >= (u64)n) ? (g_dos_mem_live - (u64)n) : 0u;
}

#ifdef __DJGPP__
typedef struct DosMemBlk DosMemBlk;
struct DosMemBlk {
    DosMemBlk *next;
    usize      size;
    u32        used;
    u32        magic;
};

static DosMemBlk *g_dos_heap_head = 0;

void *os_mem_alloc(usize size) {
    if (size > USIZE_MAX - DOS_MEM_ALIGN - DOS_MEM_HDR_BYTES) return 0;
    usize need = dos_align_up(size ? size : 1u);
    DosMemBlk *prev = 0;
    for (DosMemBlk *b = g_dos_heap_head; b; prev = b, b = b->next) {
        if (!b->used && b->size >= need) {
            if (b->size >= need + DOS_MEM_HDR_BYTES + DOS_MEM_ALIGN) {
                DosMemBlk *sp = (DosMemBlk *)((u8 *)b + DOS_MEM_HDR_BYTES + need);
                sp->next = b->next;
                sp->size = b->size - need - DOS_MEM_HDR_BYTES;
                sp->used = 0u;
                sp->magic = DOS_MEM_MAGIC;
                b->next = sp;
                b->size = need;
            }
            b->used = 1u;
            dos_mem_track_add(b->size);
            return (u8 *)b + DOS_MEM_HDR_BYTES;
        }
    }
    usize ask = dos_align_up(need + DOS_MEM_HDR_BYTES);
    if (ask < DOS_MEM_SBRK_MIN) ask = DOS_MEM_SBRK_MIN;
    void *raw = sbrk((isize)ask);
    if (raw == (void *)(isize)IDX_NONE) return 0;
    DosMemBlk *nb = (DosMemBlk *)raw;
    nb->next = 0;
    nb->size = ask - DOS_MEM_HDR_BYTES;
    nb->used = 1u;
    nb->magic = DOS_MEM_MAGIC;
    if (nb->size >= need + DOS_MEM_HDR_BYTES + DOS_MEM_ALIGN) {
        DosMemBlk *sp = (DosMemBlk *)((u8 *)nb + DOS_MEM_HDR_BYTES + need);
        sp->next = 0;
        sp->size = nb->size - need - DOS_MEM_HDR_BYTES;
        sp->used = 0u;
        sp->magic = DOS_MEM_MAGIC;
        nb->next = sp;
        nb->size = need;
    }
    if (prev) prev->next = nb;
    else g_dos_heap_head = nb;
    dos_mem_track_add(nb->size);
    return (u8 *)nb + DOS_MEM_HDR_BYTES;
}

void os_mem_free(void *ptr) {
    if (!ptr) return;
    DosMemBlk *b = (DosMemBlk *)((u8 *)ptr - DOS_MEM_HDR_BYTES);
    if (b->magic != DOS_MEM_MAGIC || !b->used) return;
    b->used = 0u;
    dos_mem_track_sub(b->size);
    while (b->next && !b->next->used &&
           (u8 *)b + DOS_MEM_HDR_BYTES + b->size == (u8 *)b->next) {
        b->size += DOS_MEM_HDR_BYTES + b->next->size;
        b->next = b->next->next;
    }
}

void *os_mem_realloc(void *ptr, usize size) {
    if (!ptr) return os_mem_alloc(size);
    if (size == 0u) {
        os_mem_free(ptr);
        return 0;
    }
    DosMemBlk *b = (DosMemBlk *)((u8 *)ptr - DOS_MEM_HDR_BYTES);
    if (b->magic != DOS_MEM_MAGIC) return 0;
    if (b->size >= size) return ptr;
    void *np = os_mem_alloc(size);
    if (!np) return 0;
    mem_copy(np, ptr, b->size);
    os_mem_free(ptr);
    return np;
}
#else
typedef struct {
    usize total_bytes;
    usize user_bytes;
    u32   magic;
    u32   pad;
} DosHostHdr;

void *os_mem_alloc(usize size) {
    if (size > USIZE_MAX - DOS_MEM_ALIGN - DOS_MEM_HDR_BYTES) return 0;
    usize need = size ? size : 1u;
    usize total = dos_align_up(need + DOS_MEM_HDR_BYTES);
    void *raw = mmap(0, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, IDX_NONE, 0);
    if (raw == MAP_FAILED) return 0;
    DosHostHdr *h = (DosHostHdr *)raw;
    h->total_bytes = total;
    h->user_bytes = need;
    h->magic = DOS_MEM_MAGIC;
    h->pad = 0u;
    dos_mem_track_add(need);
    return (u8 *)raw + DOS_MEM_HDR_BYTES;
}

void os_mem_free(void *ptr) {
    if (!ptr) return;
    DosHostHdr *h = (DosHostHdr *)((u8 *)ptr - DOS_MEM_HDR_BYTES);
    if (h->magic != DOS_MEM_MAGIC) return;
    usize total = h->total_bytes;
    dos_mem_track_sub(h->user_bytes);
    h->magic = 0u;
    (void)munmap(h, total);
}

void *os_mem_realloc(void *ptr, usize size) {
    if (!ptr) return os_mem_alloc(size);
    if (size == 0u) {
        os_mem_free(ptr);
        return 0;
    }
    DosHostHdr *h = (DosHostHdr *)((u8 *)ptr - DOS_MEM_HDR_BYTES);
    if (h->magic != DOS_MEM_MAGIC) return 0;
    usize old_sz = h->user_bytes;
    void *np = os_mem_alloc(size);
    if (!np) return 0;
    mem_copy(np, ptr, usize_min(old_sz, size));
    os_mem_free(ptr);
    return np;
}
#endif

void *os_mem_calloc(usize count, usize elem_size) {
    if (count == 0u || elem_size == 0u) return os_mem_alloc(1u);
    if (elem_size > ((usize)IDX_NONE) / count) return 0;
    usize total = count * elem_size;
    void *p = os_mem_alloc(total);
    if (p) mem_zero(p, total);
    return p;
}

void os_mem_trim(void) {}
f64  os_rss_mb(void) { return (f64)g_dos_mem_live / DOS_BYTES_PER_MB; }

b32 os_mem_info(OS_MemInfo *out) {
    if (!out) return 0;
    out->rss_bytes = g_dos_mem_live;
    out->private_bytes = g_dos_mem_live;
    out->shared_bytes = 0u;
    out->peak_rss_bytes = g_dos_mem_peak;
    out->has_split = 0;
    return 1;
}

static Arena g_dos_scratch[BASE_SCRATCH_COUNT];

Arena *os_scratch_pool(void) { return g_dos_scratch; }

void os_scratch_release(void) {
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) {
        arena_destroy(&g_dos_scratch[i]);
    }
}

/* ---- Single-Threaded Cooperative Threading Primitives ---- */

OS_Mutex os_mutex_create(void) {
    OS_Mutex m = {0};
    return m;
}
void os_mutex_destroy(OS_Mutex m) { (void)m; }
void os_mutex_lock(OS_Mutex m) { (void)m; }
void os_mutex_unlock(OS_Mutex m) { (void)m; }

OS_Cond os_cond_create(void) {
    OS_Cond c = {0};
    return c;
}
void os_cond_destroy(OS_Cond c) { (void)c; }

void os_cond_wait(OS_Cond c, OS_Mutex m) {
    (void)c;
    (void)m;
}

void os_cond_signal(OS_Cond c) { (void)c; }
void os_cond_broadcast(OS_Cond c) { (void)c; }

OS_Thread os_thread_spawn(OS_ThreadFn fn, void *arg) {
    (void)fn;
    (void)arg;
    OS_Thread t = {0};
    return t;
}

void os_thread_join(OS_Thread t) { (void)t; }

/* ---- High-Resolution Clock & Time ---- */

u64 os_now_ns(void) {
#ifdef __DJGPP__
    uclock_t u = uclock();
    return (u64)(u / UCLOCKS_PER_SEC) * (u64)DOS_NS_PER_SEC_U64 +
           ((u64)(u % UCLOCKS_PER_SEC) * (u64)DOS_NS_PER_SEC_U64) / (u64)UCLOCKS_PER_SEC;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0u;
    return (u64)ts.tv_sec * (u64)DOS_NS_PER_SEC_U64 + (u64)ts.tv_nsec;
#endif
}

f64 os_now_sec(void) { return (f64)os_now_ns() * DOS_INV_NS_PER_SEC; }
i64 os_unix_time_sec(void) { return (i64)time(0); }

i32 os_utc_offset_sec(void) {
    time_t now = time(0);
    struct tm *lt = localtime(&now);
    if (!lt) return 0;
#if !defined(__DJGPP__)
    return (i32)lt->tm_gmtoff;
#else
    return 0;
#endif
}

void os_delay_ms(i32 ms) {
    if (ms <= 0) return;
#ifdef __DJGPP__
    usleep((u32)ms * (u32)DOS_US_PER_MS);
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / DOS_US_PER_MS);
    ts.tv_nsec = (long)(ms % DOS_US_PER_MS) * (long)DOS_NS_PER_MS_U64;
    (void)nanosleep(&ts, 0);
#endif
}

/* ---- In-App UTF-8 Clipboard ---- */

static u8   *g_dos_clip_buf = 0;
static isize g_dos_clip_len = 0;

void os_clipboard_set(Str text) {
    if (g_dos_clip_buf) {
        os_mem_free(g_dos_clip_buf);
        g_dos_clip_buf = 0;
        g_dos_clip_len = 0;
    }
    if (!text.data || text.len <= 0) return;
    g_dos_clip_buf = (u8 *)os_mem_alloc((usize)text.len);
    if (!g_dos_clip_buf) return;
    mem_copy(g_dos_clip_buf, text.data, (usize)text.len);
    g_dos_clip_len = text.len;
}

Str os_clipboard_get(Arena *scratch) {
    if (!scratch || !g_dos_clip_buf || g_dos_clip_len <= 0) return STR_EMPTY;
    u8 *dst = arena_push_raw(scratch, u8, g_dos_clip_len);
    mem_copy(dst, g_dos_clip_buf, (usize)g_dos_clip_len);
    return str_make(dst, g_dos_clip_len);
}

void os_clipboard_set_media(u8 *png, isize png_len, u8 *bmp, isize bmp_len,
                            u8 *orig, isize orig_len, OS_MediaMime orig_mime) {
    (void)png_len;
    (void)bmp_len;
    (void)orig_len;
    (void)orig_mime;
    if (png) os_mem_free(png);
    if (bmp && bmp != png) os_mem_free(bmp);
    if (orig && orig != png && orig != bmp) os_mem_free(orig);
}

/* ---- Filesystem (8.3 + DOSLFN Compatible) ---- */

static OS_FsErr g_dos_fs_err = OS_FS_OK;

void dos_fs_set_err(OS_FsErr err) { g_dos_fs_err = err; }

void dos_fs_set_errno(i32 err_no) {
    switch (err_no) {
        case 0:            g_dos_fs_err = OS_FS_OK; break;
        case ENOENT:       g_dos_fs_err = OS_FS_NOT_FOUND; break;
        case EACCES:
        case EPERM:        g_dos_fs_err = OS_FS_ACCESS_DENIED; break;
        case EISDIR:       g_dos_fs_err = OS_FS_IS_DIR; break;
        case EROFS:        g_dos_fs_err = OS_FS_READONLY; break;
        case ENOSPC:       g_dos_fs_err = OS_FS_DISK_FULL; break;
        case EBUSY:        g_dos_fs_err = OS_FS_SHARING_VIOLATION; break;
        case ENAMETOOLONG: g_dos_fs_err = OS_FS_NAME_TOO_LONG; break;
        default:           g_dos_fs_err = OS_FS_IO_ERROR; break;
    }
}

OS_FsErr os_fs_last_error(void) { return g_dos_fs_err; }

static b32 dos_write_all_fd(int fd, const u8 *buf, isize len) {
    isize off = 0;
    while (off < len) {
        isize wr = (isize)write(fd, buf + off, (usize)isize_min(len - off, DOS_IO_CHUNK));
        if (wr < 0) {
            if (errno == EINTR) continue;
            dos_fs_set_errno(errno);
            return 0;
        }
        if (wr == 0) {
            dos_fs_set_err(OS_FS_DISK_FULL);
            return 0;
        }
        off += wr;
    }
    return 1;
}

void os_fs_mkdir_p(const char *path) {
    if (!path || !path[0]) return;
    char tmp[DOS_PATH_CAP];
    isize n = cstr_copy_cstr(tmp, DOS_PATH_CAP, path);
    for (isize i = 1; i < n; ++i) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            if (i == 2 && tmp[1] == ':') continue;
            char saved = tmp[i];
            tmp[i] = 0;
            (void)mkdir(tmp, DOS_DIR_MODE);
            tmp[i] = saved;
        }
    }
    (void)mkdir(tmp, DOS_DIR_MODE);
}

b32 os_fs_read_file(const char *path, isize max_bytes, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!path || !path[0] || !out_data || !out_len) {
        dos_fs_set_err(OS_FS_NOT_FOUND);
        return 0;
    }
    int fd = open(path, O_RDONLY | DOS_O_BINARY_FLAG);
    if (fd < 0) {
        dos_fs_set_errno(errno);
        return 0;
    }
    struct stat st;
    if (fstat(fd, &st) != 0) {
        dos_fs_set_errno(errno);
        close(fd);
        return 0;
    }
    if (S_ISDIR(st.st_mode)) {
        dos_fs_set_err(OS_FS_IS_DIR);
        close(fd);
        return 0;
    }
    isize limit = (max_bytes > 0) ? max_bytes : MB(DOS_FS_READ_DEFAULT_MB);
    if ((i64)st.st_size > (i64)limit) {
        dos_fs_set_err(OS_FS_TOO_LARGE);
        close(fd);
        return 0;
    }
    isize fsz = (isize)st.st_size;
    u8 *buf = (u8 *)os_mem_alloc((usize)(fsz + 1));
    if (!buf) {
        dos_fs_set_err(OS_FS_IO_ERROR);
        close(fd);
        return 0;
    }
    isize got = 0;
    while (got < fsz) {
        isize rd = (isize)read(fd, buf + got, (usize)isize_min(fsz - got, DOS_IO_CHUNK));
        if (rd < 0) {
            if (errno == EINTR) continue;
            dos_fs_set_errno(errno);
            os_mem_free(buf);
            close(fd);
            return 0;
        }
        if (rd == 0) break;
        got += rd;
    }
    close(fd);
    buf[got] = 0u;
    *out_data = buf;
    *out_len = got;
    dos_fs_set_err(OS_FS_OK);
    return 1;
}

static b32 dos_write_atomic_impl(const char *path, const u8 *data, isize len, b32 do_sync) {
    if (!path || !path[0] || len < 0) {
        dos_fs_set_err(OS_FS_IO_ERROR);
        return 0;
    }
    char tmp[DOS_FS_TMP_CAP];
    cstr_fmt(tmp, DOS_FS_TMP_CAP, "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | DOS_O_BINARY_FLAG, DOS_FILE_MODE);
    b32 direct = 0;
    if (fd < 0) {
        direct = 1;
        fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | DOS_O_BINARY_FLAG, DOS_FILE_MODE);
        if (fd < 0) {
            dos_fs_set_errno(errno);
            return 0;
        }
    }
    b32 ok = (len == 0) ? 1 : dos_write_all_fd(fd, data, len);
    if (ok && do_sync) (void)fsync(fd);
    close(fd);
    if (!ok) {
        if (!direct) (void)unlink(tmp);
        return 0;
    }
    if (!direct && rename(tmp, path) != 0) {
        (void)unlink(path);
        if (rename(tmp, path) != 0) {
            dos_fs_set_errno(errno);
            (void)unlink(tmp);
            return 0;
        }
    }
    dos_fs_set_err(OS_FS_OK);
    return 1;
}

b32 os_fs_write_file_atomic(const char *path, const u8 *data, isize len) {
    return dos_write_atomic_impl(path, data, len, 1);
}

b32 os_fs_write_file_atomic_fast(const char *path, const u8 *data, isize len) {
    return dos_write_atomic_impl(path, data, len, 0);
}

b32 os_fs_mmap_ro(const char *path, OS_FileMap *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    u8 *buf = 0;
    isize len = 0;
    if (!os_fs_read_file(path, 0, &buf, &len)) return 0;
    out->data = buf;
    out->size = (i64)len;
    out->h1 = buf;
    out->mapped = 1;
    return 1;
}

void os_fs_munmap(OS_FileMap *m) {
    if (!m) return;
    if (m->h1) os_mem_free(m->h1);
    mem_zero(m, sizeof(*m));
}

void os_fs_mmap_prefetch(const OS_FileMap *m, i64 offset, i64 len) {
    (void)m;
    (void)offset;
    (void)len;
}

b32 os_fs_writer_open(OS_FileWriter *w, const char *dst_path) {
    if (!w || !dst_path || !dst_path[0]) return 0;
    mem_zero(w, sizeof(*w));
    cstr_copy_cstr(w->dst_path, PATH_CAP, dst_path);
    cstr_fmt(w->tmp_path, PATH_CAP, "%s.tmp", dst_path);
    int fd = open(w->tmp_path, O_WRONLY | O_CREAT | O_TRUNC | DOS_O_BINARY_FLAG, DOS_FILE_MODE);
    if (fd < 0) {
        cstr_copy_cstr(w->tmp_path, PATH_CAP, dst_path);
        fd = open(w->tmp_path, O_WRONLY | O_CREAT | O_TRUNC | DOS_O_BINARY_FLAG, DOS_FILE_MODE);
        if (fd < 0) {
            dos_fs_set_errno(errno);
            return 0;
        }
    }
    w->h = (void *)(isize)(fd + 1);
    w->open = 1;
    return 1;
}

b32 os_fs_writer_write(OS_FileWriter *w, const u8 *data, isize len) {
    if (!w || !w->open || w->failed) return 0;
    if (len <= 0) return 1;
    if (!dos_write_all_fd((int)((isize)w->h - 1), data, len)) {
        w->failed = 1;
        return 0;
    }
    return 1;
}

b32 os_fs_writer_commit(OS_FileWriter *w) {
    if (!w || !w->open) return 0;
    close((int)((isize)w->h - 1));
    w->open = 0;
    w->h = 0;
    if (w->failed) {
        if (!cstr_eq(w->tmp_path, w->dst_path)) (void)unlink(w->tmp_path);
        return 0;
    }
    if (!cstr_eq(w->tmp_path, w->dst_path) && rename(w->tmp_path, w->dst_path) != 0) {
        (void)unlink(w->dst_path);
        if (rename(w->tmp_path, w->dst_path) != 0) {
            dos_fs_set_errno(errno);
            (void)unlink(w->tmp_path);
            return 0;
        }
    }
    return 1;
}

void os_fs_writer_abort(OS_FileWriter *w) {
    if (!w || !w->open) return;
    close((int)((isize)w->h - 1));
    w->open = 0;
    w->h = 0;
    if (!cstr_eq(w->tmp_path, w->dst_path)) (void)unlink(w->tmp_path);
}

b32 os_fs_remove(const char *path) {
    if (!path || !path[0]) return 0;
    if (unlink(path) == 0 || rmdir(path) == 0) return 1;
    dos_fs_set_errno(errno);
    return 0;
}

b32 os_fs_rename(const char *old_path, const char *new_path) {
    if (!old_path || !new_path) return 0;
    if (rename(old_path, new_path) == 0) return 1;
    dos_fs_set_errno(errno);
    return 0;
}

b32 os_fs_touch(const char *path) {
    if (!path || !path[0]) return 0;
    int fd = open(path, O_WRONLY | O_CREAT | DOS_O_BINARY_FLAG, DOS_FILE_MODE);
    if (fd < 0) {
        dos_fs_set_errno(errno);
        return 0;
    }
    close(fd);
    return 1;
}

b32 os_fs_stat_ex(const char *path, OS_FileInfo *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!path || !path[0]) {
        dos_fs_set_err(OS_FS_NOT_FOUND);
        return 0;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        dos_fs_set_errno(errno);
        return 0;
    }
    out->size = (i64)st.st_size;
    out->mtime_sec = (i64)st.st_mtime;
    out->dev_id = (u64)st.st_dev;
    out->file_id = (u64)st.st_ino;
    out->posix_mode = (u32)st.st_mode & DOS_POSIX_MODE_MASK;
    out->is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
    out->is_regular = S_ISREG(st.st_mode) ? 1 : 0;
    out->is_readonly = (access(path, W_OK) != 0) ? 1 : 0;
    dos_fs_set_err(OS_FS_OK);
    return 1;
}

b32 os_fs_stat(const char *path, i64 *out_size, i64 *out_mtime, b32 *out_is_dir) {
    OS_FileInfo info;
    if (!os_fs_stat_ex(path, &info)) return 0;
    if (out_size) *out_size = info.size;
    if (out_mtime) *out_mtime = info.mtime_sec;
    if (out_is_dir) *out_is_dir = info.is_dir;
    return 1;
}

i64 os_fs_mtime_sec(const char *path) {
    i64 mt = 0;
    return os_fs_stat(path, 0, &mt, 0) ? mt : 0;
}

b32 os_fs_find_by_id(const char *dir_path, u64 dev_id, u64 file_id, char *out_path, isize out_cap) {
    (void)dir_path;
    (void)dev_id;
    (void)file_id;
    if (out_path && out_cap > 0) out_path[0] = 0;
    return 0;
}

isize os_fs_list_dir(const char *dir, OS_DirEntry *out_entries, isize max_entries) {
    if (!dir || !dir[0] || !out_entries || max_entries <= 0) return 0;
    DIR *dp = opendir(dir);
    if (!dp) {
        dos_fs_set_errno(errno);
        return 0;
    }
    isize n = 0;
    struct dirent *de = 0;
    char full[DOS_PATH_CAP];
    while (n < max_entries && (de = readdir(dp)) != 0) {
        if (cstr_eq(de->d_name, ".") || cstr_eq(de->d_name, "..")) continue;
        OS_DirEntry *e = &out_entries[n];
        mem_zero(e, sizeof(*e));
        cstr_copy_cstr(e->name, OS_DIR_NAME_CAP, de->d_name);
        cstr_fmt(full, DOS_PATH_CAP, "%s/%s", dir, de->d_name);
        (void)os_fs_stat(full, &e->size, &e->mtime_sec, &e->is_dir);
        n++;
    }
    closedir(dp);
    return n;
}

b32 os_fs_abs_path(const char *path, char *out, isize cap) {
    if (!path || !out || cap <= 0) return 0;
    if (path[0] == '/' || path[0] == '\\' || (path[0] && path[1] == ':')) {
        cstr_copy_cstr(out, cap, path);
        return 1;
    }
    char cwd[DOS_PATH_CAP];
    if (!getcwd(cwd, sizeof(cwd))) {
        cstr_copy_cstr(out, cap, path);
        return 1;
    }
    cstr_fmt(out, cap, "%s/%s", cwd, path);
    return 1;
}

b32 os_get_home_dir(char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    const char *home = getenv("HOME");
    if (home && home[0]) {
        cstr_copy_cstr(out, cap, home);
        return 1;
    }
    if (getcwd(out, (usize)cap)) return 1;
    cstr_copy_cstr(out, cap, ".");
    return 1;
}

b32 os_get_exe_path(char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    char cwd[DOS_PATH_CAP];
    if (getcwd(cwd, sizeof(cwd))) {
        cstr_fmt(out, cap, "%s/editor.exe", cwd);
        return 1;
    }
    cstr_copy_cstr(out, cap, "editor.exe");
    return 1;
}

void os_get_app_dir(OS_DirKind kind, const char *app_name, char *out, isize cap) {
    if (!out || cap <= 0) return;
    char home[DOS_PATH_CAP];
    (void)os_get_home_dir(home, DOS_PATH_CAP);
    if (kind == OS_DIR_EXE) {
        cstr_copy_cstr(out, cap, home);
        return;
    }
    const char *tag = (kind == OS_DIR_CACHE) ? "cache" : ((kind == OS_DIR_DOWNLOADS) ? "dl" : "cfg");
    const char *name = (app_name && app_name[0]) ? app_name : "app";
    cstr_fmt(out, cap, "%s/.%s_%s", home, name, tag);
    os_fs_mkdir_p(out);
}

#ifdef __DJGPP__
extern int __crt0_argc;
extern char **__crt0_argv;
#endif
isize os_get_cli_args(Arena *a, Str *out_args, isize max_args) {
#ifdef __DJGPP__
    isize n = 0;
    if (!a || !out_args || max_args <= 0 || __crt0_argc <= 1 || !__crt0_argv) return 0;
    for (int i = 1; i < __crt0_argc && n < max_args; ++i) {
        if (__crt0_argv[i] && __crt0_argv[i][0]) out_args[n++] = str_clone(a, str_from_cstr(__crt0_argv[i]));
    }
    return n;
#else
    (void)a;
    (void)out_args;
    (void)max_args;
    return 0;
#endif
}
isize os_stdio_read(u8 *dst, isize max_len) {
    if (!dst || max_len <= 0) return 0;
    isize r = (isize)read(DOS_STDIN_FD, dst, (usize)max_len);
    return (r > 0) ? r : 0;
}
b32 os_stdio_write(const u8 *src, isize len) {
    return (!src || len <= 0) ? 1 : dos_write_all_fd(DOS_STDOUT_FD, src, len);
}
b32 os_instance_acquire(const char *lock_path, OS_InstanceLock *out_lock) {
    (void)lock_path;
    if (out_lock) {
        out_lock->h = 0;
        out_lock->held = 1;
    }
    return 1;
}
void os_instance_release(OS_InstanceLock *lock) { if (lock) lock->held = 0; }
void os_fast_exit(i32 code) {
    dos_video_emergency_text_mode();
    _exit((int)code);
}

/* ---- Pure-C PNG + GIF Image Codec (Zero External Libs) ---- */

b32 os_decode_image(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!data || len < DOS_GIF_SIG_LEN || !out) return 0;
    mem_zero(out, sizeof(*out));
    if (mem_eq(data, "GIF8", DOS_GIF_SIG_LEN)) return base_decode_gif(data, len, max_w, max_h, out);
    return dos_decode_png_mem(data, len, max_w, max_h, out);
}

void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    if (img->pixels) os_mem_free(img->pixels);
    if (img->delays_ms) os_mem_free(img->delays_ms);
    mem_zero(img, sizeof(*img));
}

b32 os_encode_png(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    return dos_encode_png_mem(pixels, w, h, out_data, out_len);
}

/* ---- Crash Handler (Restores VGA Text Mode 03h + Writes EBP Stacktrace) ---- */

static char g_dos_crash_app[DOS_CRASH_NAME_CAP];
static char g_dos_crash_ver[DOS_CRASH_NAME_CAP];
static char g_dos_crash_dir[DOS_PATH_CAP];
static char g_dos_crash_ctx[DOS_CRASH_CTX_CAP];
static char g_dos_crash_buf[DOS_CRASH_BUF_CAP];
static volatile sig_atomic_t g_dos_crashing = 0;

static void dos_crash_append(isize *len, const char *s) {
    if (!s) return;
    while (*s && *len + 1 < DOS_CRASH_BUF_CAP) g_dos_crash_buf[(*len)++] = *s++;
    g_dos_crash_buf[*len] = 0;
}

static void dos_crash_append_hex(isize *len, u32 val) {
    static const char kHex[] = "0123456789ABCDEF";
    dos_crash_append(len, "0x");
    for (i32 i = DOS_HEX_NIBBLES - 1; i >= 0 && *len + 1 < DOS_CRASH_BUF_CAP; --i) {
        g_dos_crash_buf[(*len)++] = kHex[(val >> (u32)(i * DOS_HEX_SHIFT)) & DOS_HEX_MASK];
    }
    g_dos_crash_buf[*len] = 0;
}

static void dos_write_best_effort(int fd, const void *buf, usize len) {
    if (!buf || len == 0u) return;
    isize wr = (isize)write(fd, buf, len);
    (void)wr;
}

static void dos_crash_handler(int sig) {
    if (g_dos_crashing) _exit(DOS_CRASH_EXIT_BASE + sig);
    g_dos_crashing = 1;
    dos_video_emergency_text_mode();

    isize n = 0;
    dos_crash_append(&n, "FATAL CRASH (DOS 32-bit DPMI)\nApp: ");
    dos_crash_append(&n, g_dos_crash_app[0] ? g_dos_crash_app : "app");
    dos_crash_append(&n, " ");
    dos_crash_append(&n, g_dos_crash_ver[0] ? g_dos_crash_ver : "0");
    dos_crash_append(&n, "\nSignal: ");
    if (sig == SIGSEGV) dos_crash_append(&n, "SIGSEGV");
    else if (sig == SIGFPE) dos_crash_append(&n, "SIGFPE");
    else if (sig == SIGABRT) dos_crash_append(&n, "SIGABRT");
    else if (sig == SIGILL) dos_crash_append(&n, "SIGILL");
    else dos_crash_append(&n, "UNKNOWN");
    dos_crash_append(&n, "\nContext: ");
    dos_crash_append(&n, g_dos_crash_ctx[0] ? g_dos_crash_ctx : "(none)");
    dos_crash_append(&n, "\nBacktrace:\n");
#if defined(__i386__)
    u32 *ebp = (u32 *)__builtin_frame_address(0);
    for (i32 f = 0; f < DOS_CRASH_FRAMES_MAX && ebp; ++f) {
        u32 next_ebp = ebp[0];
        dos_crash_append(&n, "  #");
        dos_crash_append_hex(&n, ebp[1]);
        dos_crash_append(&n, "\n");
        if (next_ebp <= (u32)(uptr)ebp) break;
        ebp = (u32 *)(uptr)next_ebp;
    }
#else
    dos_crash_append(&n, "  (host mock build)\n");
    (void)dos_crash_append_hex;
#endif
    char path[DOS_PATH_CAP];
    if (g_dos_crash_dir[0]) cstr_fmt(path, DOS_PATH_CAP, "%s/crash.txt", g_dos_crash_dir);
    else cstr_copy_cstr(path, DOS_PATH_CAP, "crash.txt");
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | DOS_O_BINARY_FLAG, DOS_FILE_MODE);
    if (fd >= 0) {
        dos_write_best_effort(fd, g_dos_crash_buf, (usize)n);
        close(fd);
    }
    dos_write_best_effort(DOS_STDERR_FD, g_dos_crash_buf, (usize)n);
    _exit(DOS_CRASH_EXIT_BASE + sig);
}

void os_crash_init(const char *app_name, const char *version, const char *crash_dir) {
    if (app_name) cstr_copy_cstr(g_dos_crash_app, DOS_CRASH_NAME_CAP, app_name);
    if (version) cstr_copy_cstr(g_dos_crash_ver, DOS_CRASH_NAME_CAP, version);
    if (crash_dir) cstr_copy_cstr(g_dos_crash_dir, DOS_PATH_CAP, crash_dir);
    (void)signal(SIGSEGV, dos_crash_handler);
    (void)signal(SIGFPE, dos_crash_handler);
    (void)signal(SIGABRT, dos_crash_handler);
    (void)signal(SIGILL, dos_crash_handler);
}

void os_crash_set_context(const char *context_utf8) {
    if (!context_utf8) g_dos_crash_ctx[0] = 0;
    else cstr_copy_cstr(g_dos_crash_ctx, DOS_CRASH_CTX_CAP, context_utf8);
}

b32 os_crash_maybe_run_viewer(int argc, char **argv) {
    (void)argc;
    (void)argv;
    return 0;
}

void os_show_fatal_dialog(const char *title, const char *summary, const char *details, const char *log_path) {
    dos_video_emergency_text_mode();
    if (title) dos_write_best_effort(DOS_STDERR_FD, title, (usize)cstr_len(title));
    if (summary) dos_write_best_effort(DOS_STDERR_FD, summary, (usize)cstr_len(summary));
    if (details) dos_write_best_effort(DOS_STDERR_FD, details, (usize)cstr_len(details));
    if (log_path) dos_write_best_effort(DOS_STDERR_FD, log_path, (usize)cstr_len(log_path));
}

/* ---- Clean Stubs: Shell, Dialogs & A11y ---- */

f32  os_detect_scroll_multiplier(void) { return 1.0f; }
f32  os_detect_dpi_scale(void) { return 1.0f; }
void os_open_url(const char *url) { (void)url; }
void os_open_folder(const char *dir_path) { (void)dir_path; }
void os_open_path(const char *path) { (void)path; }
void os_reveal_in_file_manager(const char *file_path) { (void)file_path; }

b32 os_query_default_app_name(const char *t, char *o, isize c) {
    (void)t;
    if (o && c > 0) o[0] = 0;
    return 0;
}

b32 os_dialog_open_file(const char *t, const char *d, char *o, isize c) {
    (void)t;
    (void)d;
    if (o && c > 0) o[0] = 0;
    return 0;
}

b32 os_dialog_save_file(const char *t, const char *d, const char *n, char *o, isize c) {
    (void)t;
    (void)d;
    (void)n;
    if (o && c > 0) o[0] = 0;
    return 0;
}

b32 os_self_replace_and_restart(const char *staged_path) {
    (void)staged_path;
    return 0;
}

b32 os_register_open_with(const char *a, const char *e, const char *const *x, isize xc, const u8 *i, isize il) {
    (void)a;
    (void)e;
    (void)x;
    (void)xc;
    (void)i;
    (void)il;
    return 0;
}

b32 os_register_default_apps(const char *a, const char *e, const char *const *x, isize xc, b32 cm, const u8 *i, isize il) {
    (void)a;
    (void)e;
    (void)x;
    (void)xc;
    (void)cm;
    (void)i;
    (void)il;
    return 0;
}

void os_open_default_apps_ui(void) {}

void os_sync_shell_icons(const char *a, b32 f) {
    (void)a;
    (void)f;
}

b32 os_unregister_open_with(const char *a, const char *const *x, isize xc) {
    (void)a;
    (void)x;
    (void)xc;
    return 0;
}

b32 os_print_document(const char *t, const char *f, const char *p) {
    (void)t;
    (void)f;
    (void)p;
    return 0;
}

void os_attach_parent_console(void) {}
u32  os_get_pid(void) { return (u32)getpid(); }
b32  os_pid_alive(u32 pid) { return pid == (u32)getpid(); }
void os_allow_focus_handoff(void) {}

b32 os_spawn_detached(const char *e, const char *const *a, isize c) {
    (void)e;
    (void)a;
    (void)c;
    return 0;
}

b32 os_detect_ui_locale(char *o, isize c) {
    if (o && c > 0) cstr_copy_cstr(o, c, "en");
    return 1;
}

b32  os_a11y_is_active(void) { return 0; }
void os_a11y_publish(const void *ax_tree) { (void)ax_tree; }

void os_a11y_announce(Str text, b32 polite) {
    (void)text;
    (void)polite;
}
