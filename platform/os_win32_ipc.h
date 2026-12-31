#pragma once

/*
 * Win64 CRT-Free Stdio Stream & Non-Blocking Named Pipe IPC (Pure C11).
 * Included by platform/os_win32_chrome.h. Zero app/ references.
 */

enum {
    WIN32_IPC_BUF_CAP  = 65536,
    WIN32_IPC_END_LEN  = 3,
    WIN32_IPC_END_PREV = 4,
};

typedef struct {
    HANDLE pipe;
    b32    connected;
    u8    *rx_buf;
    isize  rx_len;
    isize  rx_cap;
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
                                1, WIN32_IPC_BUF_CAP, WIN32_IPC_BUF_CAP, 0, 0);
    if (!p || p == INVALID_HANDLE_VALUE) return 0;

    Win32IpcState *st = (Win32IpcState *)os_mem_calloc(1, sizeof(Win32IpcState));
    if (!st) {
        CloseHandle(p);
        return 0;
    }
    st->rx_buf = (u8 *)os_mem_alloc((usize)WIN32_IPC_BUF_CAP);
    if (!st->rx_buf) {
        os_mem_free(st);
        CloseHandle(p);
        return 0;
    }
    st->pipe = p;
    st->rx_cap = WIN32_IPC_BUF_CAP;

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

isize os_ipc_poll_req(OS_IpcServer *srv, u8 *out_buf, isize cap) {
    if (!srv || !srv->active || !srv->impl || !out_buf || cap <= 1) return 0;
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    if (!st->connected) {
        BOOL ok = ConnectNamedPipe(st->pipe, 0);
        DWORD err = ok ? 0u : GetLastError();
        if (ok || err == ERROR_PIPE_CONNECTED) {
            st->connected = 1;
            st->rx_len = 0;
        } else {
            return 0;
        }
    }
    DWORD avail = 0;
    if (!PeekNamedPipe(st->pipe, 0, 0, 0, &avail, 0)) {
        DWORD err = GetLastError();
        if (err == ERROR_BROKEN_PIPE) {
            isize ret = isize_min(st->rx_len, cap - 1);
            if (ret > 0) {
                mem_copy(out_buf, st->rx_buf, (usize)ret);
                out_buf[ret] = 0;
            }
            DisconnectNamedPipe(st->pipe);
            st->connected = 0;
            st->rx_len = 0;
            return ret;
        }
        return 0;
    }
    while (avail > 0 && st->rx_len < st->rx_cap) {
        DWORD want = (DWORD)isize_min((isize)avail, st->rx_cap - st->rx_len);
        DWORD got = 0;
        if (!ReadFile(st->pipe, st->rx_buf + st->rx_len, want, &got, 0) || got == 0) break;
        st->rx_len += (isize)got;
        avail -= got;
    }
    if (st->rx_len >= (isize)WIN32_IPC_END_LEN) {
        isize p = st->rx_len;
        while (p > 0 && ascii_is_space(st->rx_buf[p - 1])) p--;
        if (p >= (isize)WIN32_IPC_END_LEN &&
            (st->rx_buf[p - WIN32_IPC_END_LEN] == 'E' || st->rx_buf[p - WIN32_IPC_END_LEN] == 'e') &&
            (st->rx_buf[p - 2] == 'N' || st->rx_buf[p - 2] == 'n') &&
            (st->rx_buf[p - 1] == 'D' || st->rx_buf[p - 1] == 'd') &&
            (p == (isize)WIN32_IPC_END_LEN || st->rx_buf[p - WIN32_IPC_END_PREV] == ';' ||
             ascii_is_space(st->rx_buf[p - WIN32_IPC_END_PREV]))) {
            isize ret = isize_min(st->rx_len, cap - 1);
            mem_copy(out_buf, st->rx_buf, (usize)ret);
            out_buf[ret] = 0;
            st->rx_len = 0;
            return ret;
        }
    }
    return 0;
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
    DisconnectNamedPipe(st->pipe);
    st->connected = 0;
    st->rx_len = 0;
    return ok;
}

i32 os_ipc_wait_fd(const OS_IpcServer *srv) {
    (void)srv;
    return IDX_NONE;
}
