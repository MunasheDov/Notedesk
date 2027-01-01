#pragma once

/* Linux Isolated Subprocess Pipe Primitive (Pure C11). Included by platform/os_linux_sys.c. */

#include <poll.h>
#if defined(__linux__) && !defined(_GNU_SOURCE)
extern int pipe2(int pipefd[2], int flags);
#endif

enum {
    LINUX_PROC_NS_PER_MS     = 1000000,
    LINUX_PROC_EXIT_SIG_BASE = 128,
    LINUX_PROC_EXIT_CHDIR    = 126,
    LINUX_PROC_EXIT_BIAS     = 1024,
    LINUX_PROC_FD_BIAS       = 1,
};

static inline void *linux_proc_pack_fd(int fd) {
    return (fd >= 0) ? (void *)(uptr)((u32)fd + (u32)LINUX_PROC_FD_BIAS) : 0;
}
static inline int linux_proc_unpack_fd(void *h) {
    return h ? (int)((uptr)h - (uptr)LINUX_PROC_FD_BIAS) : IDX_NONE;
}
static b32 linux_proc_pipe_cloexec(int fds[2]) {
#if defined(__linux__)
    if (pipe2(fds, O_CLOEXEC) == 0) return 1;
#endif
    if (pipe(fds) != 0) return 0;
    (void)fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    return 1;
}
static void linux_proc_close_all(int a[2], int b[2], int c[2]) {
    if (a[0] >= 0) close(a[0]);
    if (a[1] >= 0) close(a[1]);
    if (b[0] >= 0) close(b[0]);
    if (b[1] >= 0) close(b[1]);
    if (c[0] >= 0) close(c[0]);
    if (c[1] >= 0) close(c[1]);
}
static void linux_proc_child_fail(int err_fd, i32 exit_code) {
    i32 e = errno;
    isize wr = (isize)write(err_fd, &e, sizeof(e));
    (void)wr;
    _exit(exit_code);
}
static void linux_proc_ignore_sigpipe(void) {
    static volatile i32 g_done = 0;
    if (__atomic_load_n(&g_done, __ATOMIC_ACQUIRE)) return;
    struct sigaction cur;
    if (sigaction(SIGPIPE, 0, &cur) == 0 && cur.sa_handler == SIG_DFL) {
        struct sigaction ign = {0};
        ign.sa_handler = SIG_IGN;
        (void)sigaction(SIGPIPE, &ign, 0);
    }
    __atomic_store_n(&g_done, 1, __ATOMIC_RELEASE);
}
static b32 linux_proc_is_shell_cmd(const char *path) {
    if (!path || !path[0]) return 0;
    Str s = str_from_cstr(path);
    return str_eq(s, STR("sh")) || str_ends_with(s, STR("/sh")) ||
           str_eq(s, STR("bash")) || str_ends_with(s, STR("/bash")) ||
           str_eq(s, STR("zsh")) || str_ends_with(s, STR("/zsh")) ||
           str_ends_with_nocase(s, STR("cmd.exe"));
}
static i32 linux_proc_rem_ms(u64 deadline_ns, i32 timeout_ms) {
    if (timeout_ms < 0) return IDX_NONE;
    if (timeout_ms == 0) return 0;
    u64 now = os_now_ns();
    if (now >= deadline_ns) return 0;
    u64 rem = (deadline_ns - now) / (u64)LINUX_PROC_NS_PER_MS;
    return (rem > (u64)I32_MAX) ? I32_MAX : (i32)rem;
}
static void linux_proc_set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}
b32 os_subproc_spawn_ex(const char *exe_path, const char *const *argv,
                        const char *cwd, OS_Subproc *out) {
    if (out) mem_zero(out, sizeof(*out));
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)exe_path;
    (void)argv;
    (void)cwd;
    return 0;
#endif
    if (!exe_path || !exe_path[0] || !out) return 0;
    linux_proc_ignore_sigpipe();
    int in_p[2] = { IDX_NONE, IDX_NONE };
    int out_p[2] = { IDX_NONE, IDX_NONE };
    int err_p[2] = { IDX_NONE, IDX_NONE };
    if (!linux_proc_pipe_cloexec(in_p) || !linux_proc_pipe_cloexec(out_p) || !linux_proc_pipe_cloexec(err_p)) {
        linux_proc_close_all(in_p, out_p, err_p);
        return 0;
    }
    b32 merge_err = linux_proc_is_shell_cmd(exe_path) ||
                    (argv && argv[0] && linux_proc_is_shell_cmd(argv[0]));
    pid_t pid = fork();
    if (pid < 0) {
        linux_proc_close_all(in_p, out_p, err_p);
        return 0;
    }
    if (pid == 0) {
        (void)setpgid(0, 0);
        struct sigaction dfl = {0};
        dfl.sa_handler = SIG_DFL;
        (void)sigaction(SIGPIPE, &dfl, 0);
        close(in_p[1]);
        close(out_p[0]);
        close(err_p[0]);
        if (dup2(in_p[0], STDIN_FILENO) < 0 || dup2(out_p[1], STDOUT_FILENO) < 0) {
            linux_proc_child_fail(err_p[1], LINUX_EXIT_EXEC_FAIL);
        }
        if (merge_err) {
            (void)dup2(out_p[1], STDERR_FILENO);
        } else {
            int dn = open("/dev/null", O_WRONLY | O_CLOEXEC);
            if (dn >= 0) {
                (void)dup2(dn, STDERR_FILENO);
                if (dn > STDERR_FILENO) close(dn);
            }
        }
        if (in_p[0] > STDERR_FILENO) close(in_p[0]);
        if (out_p[1] > STDERR_FILENO) close(out_p[1]);
        if (cwd && cwd[0] && chdir(cwd) != 0) linux_proc_child_fail(err_p[1], LINUX_PROC_EXIT_CHDIR);
        long max_fd = sysconf(_SC_OPEN_MAX);
        if (max_fd <= 0) max_fd = LINUX_CLOSE_FD_FALLBACK;
        if (max_fd > LINUX_CLOSE_FD_MAX) max_fd = LINUX_CLOSE_FD_MAX;
        for (int fd = STDERR_FILENO + 1; fd < (int)max_fd; ++fd) {
            if (fd != err_p[1]) close(fd);
        }
        char *fallback_argv[2] = { (char *)exe_path, 0 };
        execvp(exe_path, (argv && argv[0]) ? (char *const *)argv : fallback_argv);
        linux_proc_child_fail(err_p[1], LINUX_EXIT_EXEC_FAIL);
    }
    (void)setpgid(pid, pid);
    close(in_p[0]);
    close(out_p[1]);
    close(err_p[1]);
    i32 child_err = 0;
    isize er = 0;
    do { er = (isize)read(err_p[0], &child_err, sizeof(child_err)); } while (er < 0 && errno == EINTR);
    close(err_p[0]);
    if (er > 0) {
        close(in_p[1]);
        close(out_p[0]);
        int st = 0;
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
        return 0;
    }
    linux_proc_set_nonblock(in_p[1]);
    linux_proc_set_nonblock(out_p[0]);
    out->h_in = linux_proc_pack_fd(in_p[1]);
    out->h_out = linux_proc_pack_fd(out_p[0]);
    out->pid = (i64)pid;
    out->alive = 1;
    return 1;
}

b32 os_subproc_spawn(const char *exe_path, const char *const *argv, OS_Subproc *out) {
    return os_subproc_spawn_ex(exe_path, argv, 0, out);
}
b32 os_subproc_write_all(OS_Subproc *p, const u8 *data, isize len, i32 timeout_ms) {
    if (!p || len < 0) return 0;
    if (len == 0) return 1;
    int fd = data ? linux_proc_unpack_fd(p->h_in) : IDX_NONE;
    if (fd < 0) return 0;
    u64 deadline = (timeout_ms > 0) ? (os_now_ns() + (u64)timeout_ms * (u64)LINUX_PROC_NS_PER_MS) : 0u;
    isize done = 0;
    while (done < len) {
        struct pollfd pfd = { fd, POLLOUT, 0 };
        int rc = poll(&pfd, 1, linux_proc_rem_ms(deadline, timeout_ms));
        if (rc < 0 && errno == EINTR) continue;
        if (rc <= 0 || (pfd.revents & (POLLERR | POLLHUP | POLLNVAL))) return 0;
        isize w = (isize)write(fd, data + done, (usize)(len - done));
        if (w > 0) done += w;
        else if (w < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
        else return 0;
    }
    return 1;
}

isize os_subproc_read_exact(OS_Subproc *p, u8 *dst, isize len, i32 timeout_ms) {
    if (!p || len < 0 || (len > 0 && !dst)) return IDX_NONE;
    if (len == 0) return 0;
    int fd = linux_proc_unpack_fd(p->h_out);
    if (fd < 0) return IDX_NONE;
    u64 deadline = (timeout_ms > 0) ? (os_now_ns() + (u64)timeout_ms * (u64)LINUX_PROC_NS_PER_MS) : 0u;
    isize done = 0;
    while (done < len) {
        struct pollfd pfd = { fd, POLLIN, 0 };
        int rc = poll(&pfd, 1, linux_proc_rem_ms(deadline, timeout_ms));
        if (rc < 0 && errno == EINTR) continue;
        if (rc < 0) return IDX_NONE;
        if (rc == 0) return done;
        isize r = (isize)read(fd, dst + done, (usize)(len - done));
        if (r > 0) done += r;
        else if (r == 0) return done;
        else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) return IDX_NONE;
        else if (timeout_ms == 0) return done;
    }
    return done;
}
isize os_subproc_read_avail(OS_Subproc *p, u8 *dst, isize cap, i32 timeout_ms) {
    if (!p || !dst || cap <= 0) return IDX_NONE;
    int fd = linux_proc_unpack_fd(p->h_out);
    if (fd < 0) return IDX_NONE;
    u64 deadline = (timeout_ms > 0) ? (os_now_ns() + (u64)timeout_ms * (u64)LINUX_PROC_NS_PER_MS) : 0u;
    for (;;) {
        struct pollfd pfd = { fd, POLLIN, 0 };
        int rc = poll(&pfd, 1, linux_proc_rem_ms(deadline, timeout_ms));
        if (rc < 0 && errno == EINTR) continue;
        if (rc <= 0) return (rc < 0) ? IDX_NONE : 0;
        isize r = (isize)read(fd, dst, (usize)cap);
        if (r > 0) return r;
        if (r == 0) return IDX_NONE;
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK) return IDX_NONE;
        if (timeout_ms == 0 || (timeout_ms > 0 && os_now_ns() >= deadline)) return 0;
    }
}

void os_subproc_close_stdin(OS_Subproc *p) {
    if (!p || !p->h_in) return;
    close(linux_proc_unpack_fd(p->h_in));
    p->h_in = 0;
}
b32 os_subproc_is_alive(OS_Subproc *p, i32 *out_exit_code) {
    if (out_exit_code) *out_exit_code = IDX_NONE;
    if (!p) return 0;
    if (!p->alive) {
        if (p->h_proc && out_exit_code) *out_exit_code = (i32)(u32)(uptr)p->h_proc - (i32)LINUX_PROC_EXIT_BIAS;
        return 0;
    }
    if (p->pid <= 0) {
        p->alive = 0;
        return 0;
    }
    for (;;) {
        int st = 0;
        pid_t r = waitpid((pid_t)p->pid, &st, WNOHANG);
        if (r == 0) return 1;
        if (r < 0 && errno == EINTR) continue;
        i32 code = IDX_NONE;
        if (r > 0 && WIFEXITED(st)) code = (i32)WEXITSTATUS(st);
        else if (r > 0 && WIFSIGNALED(st)) code = (i32)LINUX_PROC_EXIT_SIG_BASE + (i32)WTERMSIG(st);
        p->alive = 0;
        p->h_proc = (void *)(uptr)(u32)(code + (i32)LINUX_PROC_EXIT_BIAS);
        if (out_exit_code) *out_exit_code = code;
        return 0;
    }
}

void os_subproc_kill(OS_Subproc *p) {
    if (!p) return;
    os_subproc_close_stdin(p);
    if (p->h_out) close(linux_proc_unpack_fd(p->h_out));
    if (p->pid > 0 && p->alive) {
        (void)kill(-(pid_t)p->pid, SIGKILL);
        (void)kill((pid_t)p->pid, SIGKILL);
        int st = 0;
        while (waitpid((pid_t)p->pid, &st, 0) < 0 && errno == EINTR) {}
    }
    mem_zero(p, sizeof(*p));
}
