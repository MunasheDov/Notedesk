#pragma once

/*
 * Linux Stdio Stream & Non-Blocking Unix Domain Socket IPC (Pure C11).
 * Included by platform/os_linux_sys.c. Zero app/ references.
 */

#include <sys/socket.h>
#include <sys/un.h>

enum {
    LINUX_IPC_LISTEN_BACKLOG = 4,
    LINUX_IPC_BUF_CAP        = 65536,
    LINUX_IPC_SOCK_PERM      = 0600,
    LINUX_IPC_SUN_MAX        = 104,
    LINUX_IPC_END_LEN        = 3,
    LINUX_IPC_END_PREV       = 4,
};

typedef struct {
    int   listen_fd;
    int   client_fd;
    char  path[PATH_CAP];
    u8   *rx_buf;
    isize rx_len;
    isize rx_cap;
} LinuxIpcState;

isize os_stdio_read(u8 *dst, isize max_len) {
    if (!dst || max_len <= 0) return 0;
    for (;;) {
        isize n = (isize)read(STDIN_FILENO, dst, (usize)max_len);
        if (n < 0 && errno == EINTR) continue;
        return n;
    }
}

b32 os_stdio_write(const u8 *src, isize len) {
    if (!src || len <= 0) return 1;
    isize done = 0;
    while (done < len) {
        isize n = (isize)write(STDOUT_FILENO, src + done, (usize)(len - done));
        if (n < 0) {
            if (errno == EINTR) continue;
            return 0;
        }
        if (n == 0) return 0;
        done += n;
    }
    return 1;
}

static void linux_ipc_set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    int fdfl = fcntl(fd, F_GETFD, 0);
    if (fdfl >= 0) (void)fcntl(fd, F_SETFD, fdfl | FD_CLOEXEC);
}

static b32 linux_ipc_probe_live(const struct sockaddr_un *addr) {
    int pfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (pfd < 0) return 0;
    linux_ipc_set_nonblock(pfd);
    int rc = connect(pfd, (const struct sockaddr *)addr, (socklen_t)sizeof(*addr));
    int err = (rc == 0) ? 0 : errno;
    close(pfd);
    return (rc == 0 || err == EINPROGRESS || err == EAGAIN) ? 1 : 0;
}

b32 os_ipc_listen(OS_IpcServer *srv, const char *endpoint) {
    if (!srv || !endpoint || !endpoint[0]) return 0;
    mem_zero(srv, sizeof(*srv));
    if (cstr_len(endpoint) >= (isize)LINUX_IPC_SUN_MAX) return 0;

    struct sockaddr_un addr;
    mem_zero(&addr, sizeof(addr));
    addr.sun_family = AF_UNIX;
    cstr_copy_cstr(addr.sun_path, (isize)sizeof(addr.sun_path), endpoint);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return 0;
    linux_ipc_set_nonblock(fd);

    if (linux_ipc_probe_live(&addr)) {
        close(fd);
        return 0;
    }

    (void)unlink(endpoint);

    if (bind(fd, (struct sockaddr *)&addr, (socklen_t)sizeof(addr)) != 0) {
        close(fd);
        return 0;
    }
    (void)chmod(endpoint, LINUX_IPC_SOCK_PERM);
    if (listen(fd, LINUX_IPC_LISTEN_BACKLOG) != 0) {
        close(fd);
        (void)unlink(endpoint);
        return 0;
    }

    LinuxIpcState *st = (LinuxIpcState *)os_mem_calloc(1, sizeof(LinuxIpcState));
    if (!st) {
        close(fd);
        (void)unlink(endpoint);
        return 0;
    }
    st->rx_buf = (u8 *)os_mem_alloc((usize)LINUX_IPC_BUF_CAP);
    if (!st->rx_buf) {
        os_mem_free(st);
        close(fd);
        (void)unlink(endpoint);
        return 0;
    }
    st->listen_fd = fd;
    st->client_fd = -1;
    st->rx_cap = LINUX_IPC_BUF_CAP;
    cstr_copy_cstr(st->path, PATH_CAP, endpoint);

    srv->impl = st;
    cstr_copy_cstr(srv->endpoint, PATH_CAP, endpoint);
    srv->active = 1;
    return 1;
}

void os_ipc_close(OS_IpcServer *srv) {
    if (!srv) return;
    LinuxIpcState *st = (LinuxIpcState *)srv->impl;
    if (st) {
        if (st->client_fd >= 0) close(st->client_fd);
        if (st->listen_fd >= 0) close(st->listen_fd);
        if (st->path[0]) (void)unlink(st->path);
        os_mem_free(st->rx_buf);
        os_mem_free(st);
    }
    mem_zero(srv, sizeof(*srv));
}

isize os_ipc_poll_req(OS_IpcServer *srv, u8 *out_buf, isize cap) {
    if (!srv || !srv->active || !srv->impl || !out_buf || cap <= 1) return 0;
    LinuxIpcState *st = (LinuxIpcState *)srv->impl;
    if (st->client_fd < 0) {
        int cfd = accept(st->listen_fd, 0, 0);
        if (cfd < 0) return 0;
        linux_ipc_set_nonblock(cfd);
        st->client_fd = cfd;
        st->rx_len = 0;
    }
    while (st->rx_len < st->rx_cap) {
        isize n = (isize)read(st->client_fd, st->rx_buf + st->rx_len, (usize)(st->rx_cap - st->rx_len));
        if (n > 0) {
            st->rx_len += n;
            continue;
        }
        if (n == 0) {
            isize ret = isize_min(st->rx_len, cap - 1);
            if (ret > 0) {
                mem_copy(out_buf, st->rx_buf, (usize)ret);
                out_buf[ret] = 0;
            }
            st->rx_len = 0;
            if (ret == 0) {
                close(st->client_fd);
                st->client_fd = -1;
            }
            return ret;
        }
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        close(st->client_fd);
        st->client_fd = -1;
        st->rx_len = 0;
        return 0;
    }
    /* Return immediately if buffer ends with END marker or is full */
    if (st->rx_len >= (isize)LINUX_IPC_END_LEN) {
        isize p = st->rx_len;
        while (p > 0 && ascii_is_space(st->rx_buf[p - 1])) p--;
        if (p >= (isize)LINUX_IPC_END_LEN &&
            (st->rx_buf[p - LINUX_IPC_END_LEN] == 'E' || st->rx_buf[p - LINUX_IPC_END_LEN] == 'e') &&
            (st->rx_buf[p - 2] == 'N' || st->rx_buf[p - 2] == 'n') &&
            (st->rx_buf[p - 1] == 'D' || st->rx_buf[p - 1] == 'd') &&
            (p == (isize)LINUX_IPC_END_LEN || st->rx_buf[p - LINUX_IPC_END_PREV] == ';' ||
             ascii_is_space(st->rx_buf[p - LINUX_IPC_END_PREV]))) {
            isize ret = isize_min(st->rx_len, cap - 1);
            mem_copy(out_buf, st->rx_buf, (usize)ret);
            out_buf[ret] = 0;
            st->rx_len = 0;
            return ret;
        }
    }
    if (st->rx_len >= st->rx_cap) {
        isize ret = isize_min(st->rx_len, cap - 1);
        mem_copy(out_buf, st->rx_buf, (usize)ret);
        out_buf[ret] = 0;
        st->rx_len = 0;
        return ret;
    }
    return 0;
}

b32 os_ipc_reply(OS_IpcServer *srv, const u8 *data, isize len) {
    if (!srv || !srv->active || !srv->impl) return 0;
    LinuxIpcState *st = (LinuxIpcState *)srv->impl;
    if (st->client_fd < 0) return 0;
    b32 ok = 1;
    isize done = 0;
    while (data && done < len) {
        isize n = (isize)send(st->client_fd, data + done, (usize)(len - done), MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            ok = 0;
            break;
        }
        if (n == 0) {
            ok = 0;
            break;
        }
        done += n;
    }
    close(st->client_fd);
    st->client_fd = -1;
    st->rx_len = 0;
    return ok;
}

i32 os_ipc_wait_fd(const OS_IpcServer *srv) {
    if (!srv || !srv->active || !srv->impl) return IDX_NONE;
    const LinuxIpcState *st = (const LinuxIpcState *)srv->impl;
    return (st->client_fd >= 0) ? (i32)st->client_fd : (i32)st->listen_fd;
}
