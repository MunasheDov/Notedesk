#pragma once

/*
 * Win64 CRT-Free Stdio Stream & Non-Blocking Named Pipe IPC (Pure C11).
 * Included by platform/os_win32_chrome.h. Zero app/ references.
 */

enum {
    WIN32_IPC_BUF_INIT   = 65536,
    WIN32_IPC_BUF_MAX    = 16 * 1024 * 1024,
    WIN32_IPC_GROW_MIN   = 16384,
    WIN32_IPC_RESP_PAD   = 65536,
    WIN32_IPC_WAIT_MS    = 5000,
    WIN32_IPC_READ_CHUNK = 16384,
};

static const f64 OS_IPC_IDLE_TIMEOUT_SEC = 5.0;

typedef struct {
    HANDLE pipe;
    b32    connected;
    b32    req_ready;
    u8    *rx_buf;
    isize  rx_len;
    isize  rx_cap;
    f64    client_act_sec;
} Win32IpcState;

isize os_stdio_read(u8 *dst, isize max_len) {
    if (!dst || max_len <= 0) return 0;
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE) return 0;
    DWORD got = 0;
    if (!ReadFile(h, dst, (DWORD)max_len, &got, 0)) return 0;
    return (isize)got;
}

b32 os_stdio_write(const u8 *src, isize len) {
    if (!src || len <= 0) return 1;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE) return 0;
    isize done = 0;
    while (done < len) {
        DWORD wrote = 0;
        if (!WriteFile(h, src + done, (DWORD)(len - done), &wrote, 0) || wrote == 0) return 0;
        done += (isize)wrote;
    }
    return 1;
}

b32 os_ipc_listen(OS_IpcServer *srv, const char *endpoint) {
    if (!srv || !endpoint || !endpoint[0]) return 0;
    mem_zero(srv, sizeof(*srv));

    HANDLE p = CreateNamedPipeA(endpoint, PIPE_ACCESS_DUPLEX,
                                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT,
                                1, WIN32_IPC_BUF_INIT, WIN32_IPC_BUF_INIT, 0, 0);
    if (!p || p == INVALID_HANDLE_VALUE) return 0;

    Win32IpcState *st = (Win32IpcState *)os_mem_calloc(1, sizeof(Win32IpcState));
    if (!st) {
        CloseHandle(p);
        return 0;
    }
    st->rx_buf = (u8 *)os_mem_alloc((usize)WIN32_IPC_BUF_INIT);
    if (!st->rx_buf) {
        os_mem_free(st);
        CloseHandle(p);
        return 0;
    }
    st->pipe = p;
    st->rx_cap = WIN32_IPC_BUF_INIT;

    srv->impl = st;
    cstr_copy_cstr(srv->endpoint, PATH_CAP, endpoint);
    srv->active = 1;
    return 1;
}

void os_ipc_close(OS_IpcServer *srv) {
    if (!srv) return;
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    if (st) {
        if (st->pipe && st->pipe != INVALID_HANDLE_VALUE) {
            if (st->connected) DisconnectNamedPipe(st->pipe);
            CloseHandle(st->pipe);
        }
        os_mem_free(st->rx_buf);
        os_mem_free(st);
    }
    mem_zero(srv, sizeof(*srv));
}

static b32 win32_ipc_ensure_space(Win32IpcState *st) {
    if (st->rx_cap - st->rx_len >= (isize)WIN32_IPC_GROW_MIN) return 1;
    if (st->rx_cap >= (isize)WIN32_IPC_BUF_MAX) return 0;
    isize ncap = isize_min(st->rx_cap * 2, (isize)WIN32_IPC_BUF_MAX);
    u8 *nb = (u8 *)os_mem_realloc(st->rx_buf, (usize)ncap);
    if (!nb) return 0;
    st->rx_buf = nb;
    st->rx_cap = ncap;
    return 1;
}

static void win32_ipc_reset_client(Win32IpcState *st) {
    if (st->connected) {
        DisconnectNamedPipe(st->pipe);
        st->connected = 0;
    }
    st->rx_len = 0;
    st->req_ready = 0;
    st->client_act_sec = 0.0;
    if (st->rx_cap > (isize)WIN32_IPC_BUF_INIT) {
        u8 *shrunk = (u8 *)os_mem_realloc(st->rx_buf, (usize)WIN32_IPC_BUF_INIT);
        if (shrunk) {
            st->rx_buf = shrunk;
            st->rx_cap = WIN32_IPC_BUF_INIT;
        }
    }
}

b32 os_ipc_poll_req_view(OS_IpcServer *srv, const u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!srv || !srv->active || !srv->impl) return 0;
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    if (st->req_ready) {
        if (out_data) *out_data = st->rx_buf;
        if (out_len) *out_len = st->rx_len;
        return st->rx_len > 0;
    }
    if (!st->connected) {
        BOOL ok = ConnectNamedPipe(st->pipe, 0);
        DWORD err = ok ? 0u : GetLastError();
        if (ok || err == ERROR_PIPE_CONNECTED) {
            st->connected = 1;
            st->rx_len = 0;
            st->client_act_sec = os_now_sec();
        } else {
            return 0;
        }
    }
    DWORD avail = 0;
    if (!PeekNamedPipe(st->pipe, 0, 0, 0, &avail, 0)) {
        DWORD err = GetLastError();
        if (err == ERROR_BROKEN_PIPE) {
            if (st->rx_len > 0) {
                st->rx_buf[st->rx_len] = 0;
                st->req_ready = 1;
                if (out_data) *out_data = st->rx_buf;
                if (out_len) *out_len = st->rx_len;
                return 1;
            }
            win32_ipc_reset_client(st);
        }
        return 0;
    }
    while (avail > 0) {
        if (st->rx_len >= st->rx_cap - 1 && !win32_ipc_ensure_space(st)) break;
        isize space = (st->rx_cap - 1) - st->rx_len;
        if (space <= 0) break;
        DWORD want = (DWORD)isize_min((isize)avail, space);
        DWORD got = 0;
        if (!ReadFile(st->pipe, st->rx_buf + st->rx_len, want, &got, 0) || got == 0) break;
        st->rx_len += (isize)got;
        st->client_act_sec = os_now_sec();
        avail -= got;
    }
    if (st->rx_len > 0 && (os_ipc_batch_complete(st->rx_buf, st->rx_len) ||
                           st->rx_len >= (isize)WIN32_IPC_BUF_MAX - 1)) {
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
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    if (!st->connected) return 0;
    b32 ok = 1;
    isize done = 0;
    while (data && done < len) {
        DWORD wrote = 0;
        if (!WriteFile(st->pipe, data + done, (DWORD)(len - done), &wrote, 0) || wrote == 0) {
            ok = 0;
            break;
        }
        done += (isize)wrote;
    }
    FlushFileBuffers(st->pipe);
    win32_ipc_reset_client(st);
    return ok;
}

void os_ipc_abort_client(OS_IpcServer *srv, const u8 *data, isize len) {
    if (!srv || !srv->active || !srv->impl) return;
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    if (!st->connected) return;
    if (data && len > 0) {
        DWORD wrote = 0;
        (void)WriteFile(st->pipe, data, (DWORD)len, &wrote, 0);
        FlushFileBuffers(st->pipe);
    }
    win32_ipc_reset_client(st);
}

b32 os_ipc_is_alive(const OS_IpcServer *srv) {
    return (srv && srv->active && srv->impl) ? 1 : 0;
}

i32 os_ipc_wait_fd(const OS_IpcServer *srv) {
    (void)srv;
    return IDX_NONE;
}

b32 os_ipc_want_write(const OS_IpcServer *srv) {
    (void)srv;
    return 0;
}

b32 os_ipc_tick_tx(OS_IpcServer *srv, f64 now_sec) {
    if (!srv || !srv->active || !srv->impl) return 0;
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    if (!st->connected) return 0;
    if (now_sec > 0.0 && st->client_act_sec > 0.0 &&
        (now_sec - st->client_act_sec) > OS_IPC_IDLE_TIMEOUT_SEC) {
        win32_ipc_reset_client(st);
        return 1;
    }
    return 0;
}

b32 os_ipc_connect_send(const char *endpoint, const u8 *req, isize req_len,
                        u8 **out_resp, isize *out_resp_len) {
    if (out_resp) *out_resp = 0;
    if (out_resp_len) *out_resp_len = 0;
    if (!endpoint || !endpoint[0] || req_len < 0 || (req_len > 0 && !req)) return 0;

    HANDLE h = CreateFileA(endpoint, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY) {
        if (WaitNamedPipeA(endpoint, WIN32_IPC_WAIT_MS)) {
            h = CreateFileA(endpoint, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        }
    }
    if (!h || h == INVALID_HANDLE_VALUE) return 0;

    isize sent = 0;
    while (sent < req_len) {
        DWORD wrote = 0;
        if (!WriteFile(h, req + sent, (DWORD)(req_len - sent), &wrote, 0) || wrote == 0) {
            CloseHandle(h);
            return 0;
        }
        sent += (isize)wrote;
    }

    isize max_resp = (isize)OS_IPC_LIT_MAX + (isize)WIN32_IPC_RESP_PAD;
    isize cap = WIN32_IPC_BUF_INIT;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)(cap + 1));
    if (!buf) {
        CloseHandle(h);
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
        DWORD want = (DWORD)isize_min(cap - len, (isize)WIN32_IPC_READ_CHUNK);
        DWORD got = 0;
        if (ReadFile(h, buf + len, want, &got, 0)) {
            if (got == 0) break;
            len += (isize)got;
            continue;
        }
        DWORD err = GetLastError();
        if (err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED) break;
        ok = 0;
        break;
    }
    CloseHandle(h);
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
