#pragma once

/*
 * Ultra-Portable Linux Compatibility Layer (GLIBC_2.3.2 floor + musl cleanliness).
 *
 * Included first by platform/os_linux_internal.h (before base/base_os.h and before any
 * system headers) so that:
 *   1. _FORTIFY_SOURCE is disabled before <features.h> (prevents __longjmp_chk@GLIBC_2.11,
 *      __poll_chk@GLIBC_2.16, and __*_chk@GLIBC_2.4 symbols).
 *   2. On x86-64 glibc (non-ASan), glibc 2.17/2.34 symbols (dl*, pthread_*, clock_gettime)
 *      are pinned to @GLIBC_2.2.5 via .symver, preserving vDSO clock_gettime speed.
 *   3. stat/lstat/fstat (GLIBC_2.33) and utimensat (GLIBC_2.6) dispatch through raw
 *      syscall() (@GLIBC_2.2.5) after static-asserting x86-64 144-byte struct stat ABI.
 *   4. clock_nanosleep (GLIBC_2.17) maps to clock_gettime + nanosleep (@GLIBC_2.2.5).
 *   5. glibc-only malloc tuning (mallopt/malloc_trim) is guarded under #ifdef __GLIBC__
 *      so musl libc builds compile cleanly with zero warnings.
 */

#if defined(__linux__) && !defined(OS_LINUX_NO_GLIBC_COMPAT) && !defined(__SANITIZE_ADDRESS__)
#  ifdef _FORTIFY_SOURCE
#    undef _FORTIFY_SOURCE
#  endif
#  define _FORTIFY_SOURCE 0
#endif

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#ifdef __GLIBC__
#  include <malloc.h>
#endif

enum {
    LINUX_COMPAT_STAT_X86_64_BYTES = 144,
    LINUX_COMPAT_NS_PER_SEC        = 1000000000,
    LINUX_COMPAT_ARENA_MAX         = 2,
};

#if defined(__x86_64__) && defined(__GLIBC__) && !defined(OS_LINUX_NO_GLIBC_COMPAT) && !defined(__SANITIZE_ADDRESS__)

__asm__(".symver dlopen,dlopen@GLIBC_2.2.5");
__asm__(".symver dlsym,dlsym@GLIBC_2.2.5");
__asm__(".symver dlclose,dlclose@GLIBC_2.2.5");
__asm__(".symver dladdr,dladdr@GLIBC_2.2.5");
__asm__(".symver pthread_create,pthread_create@GLIBC_2.2.5");
__asm__(".symver pthread_join,pthread_join@GLIBC_2.2.5");
__asm__(".symver pthread_once,pthread_once@GLIBC_2.2.5");
__asm__(".symver pthread_key_create,pthread_key_create@GLIBC_2.2.5");
__asm__(".symver pthread_getspecific,pthread_getspecific@GLIBC_2.2.5");
__asm__(".symver pthread_setspecific,pthread_setspecific@GLIBC_2.2.5");
__asm__(".symver clock_gettime,clock_gettime@GLIBC_2.2.5");

_Static_assert(sizeof(struct stat) == LINUX_COMPAT_STAT_X86_64_BYTES,
               "Linux x86-64 struct stat must match 144-byte kernel ABI");

static inline int linux_compat_stat(const char *path, struct stat *st) {
    return (int)syscall(SYS_stat, path, st);
}

static inline int linux_compat_lstat(const char *path, struct stat *st) {
    return (int)syscall(SYS_lstat, path, st);
}

static inline int linux_compat_fstat(int fd, struct stat *st) {
    return (int)syscall(SYS_fstat, fd, st);
}

#define stat(path, st)  linux_compat_stat((path), (st))
#define lstat(path, st) linux_compat_lstat((path), (st))
#define fstat(fd, st)   linux_compat_fstat((fd), (st))

#ifdef SYS_utimensat
static inline int linux_compat_utimensat(int dirfd, const char *path,
                                         const struct timespec times[2], int flags) {
    return (int)syscall(SYS_utimensat, dirfd, path, times, flags);
}
#define utimensat(dfd, path, times, flags) linux_compat_utimensat((dfd), (path), (times), (flags))
#endif

#endif /* __x86_64__ && __GLIBC__ && !OS_LINUX_NO_GLIBC_COMPAT && !__SANITIZE_ADDRESS__ */

#if defined(__linux__) && !defined(OS_LINUX_NO_GLIBC_COMPAT) && !defined(__SANITIZE_ADDRESS__)
static inline int linux_compat_clock_nanosleep(clockid_t clk, int flags,
                                               const struct timespec *req,
                                               struct timespec *rem) {
    if (!req) return EINVAL;
    struct timespec rel = *req;
    if ((flags & TIMER_ABSTIME) != 0) {
        struct timespec now = {0};
        if (clock_gettime(clk, &now) != 0) return errno;
        rel.tv_sec = req->tv_sec - now.tv_sec;
        rel.tv_nsec = req->tv_nsec - now.tv_nsec;
        if (rel.tv_nsec < 0) {
            rel.tv_sec -= 1;
            rel.tv_nsec += (long)LINUX_COMPAT_NS_PER_SEC;
        }
        if (rel.tv_sec < 0 || (rel.tv_sec == 0 && rel.tv_nsec <= 0)) return 0;
    }
    return (nanosleep(&rel, rem) == 0) ? 0 : errno;
}

#define clock_nanosleep(clk, flags, req, rem) linux_compat_clock_nanosleep((clk), (flags), (req), (rem))
#endif

static inline void linux_compat_malloc_tune(int mmap_threshold) {
#ifdef __GLIBC__
#  ifdef M_ARENA_MAX
    mallopt(M_ARENA_MAX, LINUX_COMPAT_ARENA_MAX);
#  endif
    mallopt(M_MMAP_THRESHOLD, mmap_threshold);
    mallopt(M_TRIM_THRESHOLD, mmap_threshold);
#else
    (void)mmap_threshold;
#endif
}

static inline void linux_compat_malloc_trim(void) {
#ifdef __GLIBC__
    (void)malloc_trim(0);
#endif
}
