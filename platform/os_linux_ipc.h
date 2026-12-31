#pragma once

/*
 * Linux Stdio Stream & Non-Blocking Unix Domain Socket IPC (Pure C11).
 * Included by platform/os_linux_sys.c. Zero app/ references.
 */

#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>

enum {
    LINUX_IPC_LISTEN_BACKLOG      = 4,
    LINUX_IPC_BUF_INIT            = 65536,
    LINUX_IPC_BUF_MAX             = 16 * 1024 * 1024,
    LINUX_IPC_GROW_MIN            = 16384,
    LINUX_IPC_SOCK_PERM           = 0600,
    LINUX_IPC_SUN_MAX             = 104,
    LINUX_IPC_RESP_PAD            = 65536,
    LINUX_IPC_CONNECT_TIMEOUT_SEC = 5,
};

static const f64 OS_IPC_IDLE_TIMEOUT_SEC = 5.0;

typedef struct {
    int   listen_fd;
    int   client_fd;
    char  path[PATH_CAP];
    u8   *rx_buf;
    isize rx_len;
    isize rx_cap;
    b32   req_ready;
    u8   *tx_buf;
    isize tx_len;
    isize tx_sent;
    isize tx_cap;
    f64   client_act_sec;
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
    st->rx_buf = (u8 *)os_mem_alloc((usize)LINUX_IPC_BUF_INIT);
    if (!st->rx_buf) {
        os_mem_free(st);
        close(fd);
        (void)unlink(endpoint);
        return 0;
    }
    st->listen_fd = fd;
    st->client_fd = -1;
    st->rx_cap = LINUX_IPC_BUF_INIT;
    st->req_ready = 0;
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
        os_mem_free(st->tx_buf);
        os_mem_free(st);
    }
    mem_zero(srv, sizeof(*srv));
}

static b32 linux_ipc_ensure_space(LinuxIpcState *st) {
    if (st->rx_cap - st->rx_len >= (isize)LINUX_IPC_GROW_MIN) return 1;
    if (st->rx_cap >= (isize)LINUX_IPC_BUF_MAX) return 0;
    isize ncap = isize_min(st->rx_cap * 2, (isize)LINUX_IPC_BUF_MAX);
    u8 *nb = (u8 *)os_mem_realloc(st->rx_buf, (usize)ncap);
    if (!nb) return 0;
    st->rx_buf = nb;
    st->rx_cap = ncap;
    return 1;
}

static void linux_ipc_reset_client(LinuxIpcState *st) {
    if (st->client_fd >= 0) {
        close(st->client_fd);
        st->client_fd = -1;
    }
    st->rx_len = 0;
    st->req_ready = 0;
    st->tx_len = 0;
    st->tx_sent = 0;
    st->client_act_sec = 0.0;
    if (st->rx_cap > (isize)LINUX_IPC_BUF_INIT) {
        u8 *shrunk = (u8 *)os_mem_realloc(st->rx_buf, (usize)LINUX_IPC_BUF_INIT);
        if (shrunk) {
            st->rx_buf = shrunk;
            st->rx_cap = LINUX_IPC_BUF_INIT;
        }
    }
    if (st->tx_buf && st->tx_cap > (isize)LINUX_IPC_BUF_INIT) {
        u8 *shrunk = (u8 *)os_mem_realloc(st->tx_buf, (usize)LINUX_IPC_BUF_INIT);
        if (shrunk) {
            st->tx_buf = shrunk;
            st->tx_cap = LINUX_IPC_BUF_INIT;
        }
    }
}

b32 os_ipc_want_write(const OS_IpcServer *srv) {
    if (!srv || !srv->active || !srv->impl) return 0;
    const LinuxIpcState *st = (const LinuxIpcState *)srv->impl;
    return (st->client_fd >= 0 && st->tx_sent < st->tx_len) ? 1 : 0;
}

b32 os_ipc_tick_tx(OS_IpcServer *srv, f64 now_sec) {
    if (!srv || !srv->active || !srv->impl) return 0;
    LinuxIpcState *st = (LinuxIpcState *)srv->impl;
    if (st->client_fd < 0) return 0;
    if (st->tx_sent < st->tx_len) {
        while (st->tx_sent < st->tx_len) {
            isize n = (isize)send(st->client_fd, st->tx_buf + st->tx_sent,
                                  (usize)(st->tx_len - st->tx_sent), MSG_NOSIGNAL);
            if (n > 0) {
                st->tx_sent += n;
                if (now_sec > 0.0) st->client_act_sec = now_sec;
                continue;
            }
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            linux_ipc_reset_client(st);
            return 1;
        }
        if (st->tx_sent >= st->tx_len) {
            linux_ipc_reset_client(st);
            return 1;
        }
    }
    if (st->client_fd >= 0 && now_sec > 0.0 && st->client_act_sec > 0.0 &&
        (now_sec - st->client_act_sec) > OS_IPC_IDLE_TIMEOUT_SEC) {
        linux_ipc_reset_client(st);
        return 1;
    }
    return 0;
}

b32 os_ipc_poll_req_view(OS_IpcServer *srv, const u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!srv || !srv->active || !srv->impl) return 0;
    LinuxIpcState *st = (LinuxIpcState *)srv->impl;
    if (st->tx_sent < st->tx_len) {
        (void)os_ipc_tick_tx(srv, os_now_sec());
        if (st->tx_sent < st->tx_len) return 0;
    }
    if (st->req_ready) {
        if (out_data) *out_data = st->rx_buf;
        if (out_len) *out_len = st->rx_len;
        return st->rx_len > 0;
    }
    if (st->client_fd < 0) {
        int cfd = accept(st->listen_fd, 0, 0);
        if (cfd < 0) return 0;
        linux_ipc_set_nonblock(cfd);
        st->client_fd = cfd;
        st->rx_len = 0;
        st->client_act_sec = os_now_sec();
    }
    for (;;) {
        if (st->rx_len >= st->rx_cap - 1 && !linux_ipc_ensure_space(st)) break;
        isize avail = (st->rx_cap - 1) - st->rx_len;
        if (avail <= 0) break;
        isize n = (isize)recv(st->client_fd, st->rx_buf + st->rx_len, (usize)avail, 0);
        if (n > 0) {
            st->rx_len += n;
            st->client_act_sec = os_now_sec();
            continue;
        }
        if (n == 0) {
            if (st->rx_len > 0) {
                st->rx_buf[st->rx_len] = 0;
                st->req_ready = 1;
                if (out_data) *out_data = st->rx_buf;
                if (out_len) *out_len = st->rx_len;
                return 1;
            }
            linux_ipc_reset_client(st);
            return 0;
        }
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        linux_ipc_reset_client(st);
        return 0;
    }
    if (st->rx_len > 0 && (os_ipc_batch_complete(st->rx_buf, st->rx_len) ||
                           st->rx_len >= (isize)LINUX_IPC_BUF_MAX - 1)) {
        st->rx_buf[st->rx_len] = 0;
        st->req_ready = 1;
        if (out_data) *out_data = st->rx_buf;
        if (out_len) *out_len = st->rx_len;
        return 1;
    }
    return 0;
}

isize os_ipc_poll_req(OS_IpcServer *srv, u8 *out_buf, isize cap) {
    if (!out_buf || cap <= 1) return 0;
    const u8 *data = 0;
    isize len = 0;
    if (!os_ipc_poll_req_view(srv, &data, &len) || len <= 0) return 0;
    isize ret = isize_min(len, cap - 1);
    mem_copy(out_buf, data, (usize)ret);
    out_buf[ret] = 0;
    return ret;
}

b32 os_ipc_reply(OS_IpcServer *srv, const u8 *data, isize len) {
    if (!srv || !srv->active || !srv->impl) return 0;
    LinuxIpcState *st = (LinuxIpcState *)srv->impl;
    if (st->client_fd < 0) return 0;
    isize done = 0;
    while (data && done < len) {
        isize n = (isize)send(st->client_fd, data + done, (usize)(len - done), MSG_NOSIGNAL);
        if (n > 0) {
            done += n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            isize rem = len - done;
            if (rem > st->tx_cap) {
                u8 *nb = (u8 *)os_mem_realloc(st->tx_buf, (usize)rem);
                if (!nb) {
                    linux_ipc_reset_client(st);
                    return 0;
                }
                st->tx_buf = nb;
                st->tx_cap = rem;
            }
            mem_copy(st->tx_buf, data + done, (usize)rem);
            st->tx_len = rem;
            st->tx_sent = 0;
            st->rx_len = 0;
            st->req_ready = 0;
            st->client_act_sec = os_now_sec();
            return 1;
        }
        linux_ipc_reset_client(st);
        return 0;
    }
    linux_ipc_reset_client(st);
    return 1;
}

void os_ipc_abort_client(OS_IpcServer *srv, const u8 *data, isize len) {
    if (!srv || !srv->active || !srv->impl) return;
    LinuxIpcState *st = (LinuxIpcState *)srv->impl;
    if (st->client_fd < 0) return;
    if (data && len > 0) {
        (void)send(st->client_fd, data, (usize)len, MSG_NOSIGNAL);
    }
    linux_ipc_reset_client(st);
}

b32 os_ipc_is_alive(const OS_IpcServer *srv) {
    if (!srv || !srv->active || !srv->impl) return 0;
    const LinuxIpcState *st = (const LinuxIpcState *)srv->impl;
    if (st->listen_fd < 0 || !st->path[0]) return 0;
    struct stat sb;
    return (stat(st->path, &sb) == 0 && S_ISSOCK(sb.st_mode)) ? 1 : 0;
}

i32 os_ipc_wait_fd(const OS_IpcServer *srv) {
    if (!srv || !srv->active || !srv->impl) return IDX_NONE;
    const LinuxIpcState *st = (const LinuxIpcState *)srv->impl;
    return (st->client_fd >= 0) ? (i32)st->client_fd : (i32)st->listen_fd;
}

void *os_ipc_wait_handle(const OS_IpcServer *srv) {
    (void)srv;
    return 0;
}

b32 os_ipc_connect_send(const char *endpoint, const u8 *req, isize req_len,
                        u8 **out_resp, isize *out_resp_len) {
    if (out_resp) *out_resp = 0;
    if (out_resp_len) *out_resp_len = 0;
    if (!endpoint || !endpoint[0] || req_len < 0 || (req_len > 0 && !req)) return 0;
    if (cstr_len(endpoint) >= (isize)LINUX_IPC_SUN_MAX) return 0;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return 0;
    int fdfl = fcntl(fd, F_GETFD, 0);
    if (fdfl >= 0) (void)fcntl(fd, F_SETFD, fdfl | FD_CLOEXEC);

    struct timeval tv;
    mem_zero(&tv, sizeof(tv));
    tv.tv_sec = LINUX_IPC_CONNECT_TIMEOUT_SEC;
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, (socklen_t)sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, (socklen_t)sizeof(tv));

    struct sockaddr_un addr;
    mem_zero(&addr, sizeof(addr));
    addr.sun_family = AF_UNIX;
    cstr_copy_cstr(addr.sun_path, (isize)sizeof(addr.sun_path), endpoint);
    if (connect(fd, (const struct sockaddr *)&addr, (socklen_t)sizeof(addr)) != 0) {
        close(fd);
        return 0;
    }

    isize sent = 0;
    while (sent < req_len) {
        isize n = (isize)send(fd, req + sent, (usize)(req_len - sent), MSG_NOSIGNAL);
        if (n > 0) {
            sent += n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        close(fd);
        return 0;
    }
    (void)shutdown(fd, SHUT_WR);

    isize max_resp = (isize)OS_IPC_LIT_MAX + (isize)LINUX_IPC_RESP_PAD;
    isize cap = LINUX_IPC_BUF_INIT;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)(cap + 1));
    if (!buf) {
        close(fd);
        return 0;
    }
    b32 ok = 1;
    for (;;) {
        if (len >= cap) {
            if (cap >= max_resp) {
                ok = 0;
                break;
            }
            isize ncap = isize_min(cap * 2, max_resp);
            u8 *nb = (u8 *)os_mem_realloc(buf, (usize)(ncap + 1));
            if (!nb) {
                ok = 0;
                break;
            }
            buf = nb;
            cap = ncap;
        }
        isize n = (isize)recv(fd, buf + len, (usize)(cap - len), 0);
        if (n > 0) {
            len += n;
            continue;
        }
        if (n == 0) break;
        if (errno == EINTR) continue;
        ok = 0;
        break;
    }
    close(fd);
    if (!ok) {
        os_mem_free(buf);
        return 0;
    }
    buf[len] = 0;
    if (out_resp) *out_resp = buf;
    else os_mem_free(buf);
    if (out_resp_len) *out_resp_len = len;
    return 1;
}
