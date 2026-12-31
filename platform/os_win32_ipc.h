#pragma once

/*
 * Win64 CRT-Free Stdio Stream & Overlapped Multi-Instance Named Pipe IPC (Pure C11).
 * Included by platform/os_win32_chrome.h. Zero app/ references.
 */

#ifndef FILE_FLAG_FIRST_PIPE_INSTANCE
#define FILE_FLAG_FIRST_PIPE_INSTANCE 0x00080000u
#endif

#ifndef ATTACH_PARENT_PROCESS
#define ATTACH_PARENT_PROCESS ((DWORD)-1)
#endif

enum {
    WIN32_IPC_BUF_INIT         = 65536,
    WIN32_IPC_BUF_MAX          = 16 * 1024 * 1024,
    WIN32_IPC_GROW_MIN         = 16384,
    WIN32_IPC_RESP_PAD         = 65536,
    WIN32_IPC_MAX_INSTANCES    = 16,
    WIN32_IPC_READ_CHUNK       = 16384,
    WIN32_IPC_IO_TIMEOUT_MS    = 5000,
    WIN32_IPC_REPLY_TIMEOUT_MS = 15000,
    WIN32_IPC_CLOSE_WAIT_MS    = 250,
    WIN32_IPC_RETRY_MS         = 200,
    WIN32_IPC_ERR_SLEEP_MS     = 10,
    WIN32_IPC_CANCEL_WAIT_MS   = 250,
    WIN32_IPC_WAIT_HANDLES     = 2,
    WIN32_IPC_BUF_GROW         = 2,
    WIN32_STDIO_UTF8_CHUNK     = 4096,
    WIN32_STDIO_UTF16_CAP      = 4096,
    WIN32_UTF8_CONT_MASK       = 0xC0u,
    WIN32_UTF8_CONT_VAL        = 0x80u,
};

static const f64 WIN32_IPC_CONNECT_DEADLINE_SEC = 5.0;

typedef BOOL (WINAPI *Win32CancelIoExFn)(HANDLE, LPOVERLAPPED);

typedef struct {
    SRWLOCK           lock;
    HANDLE            thread;
    HANDLE            stop_ev;
    HANDLE            reply_ev;
    HANDLE            io_ev;
    HANDLE            wake_ev;
    HANDLE            listen_pipe;
    HANDLE            client_pipe;
    Win32CancelIoExFn cancel_io_ex;
    char              endpoint[PATH_CAP];
    b32               stopping;
    b32               req_ready;
    b32               has_client;
    u8               *req_buf;
    isize             req_len;
    isize             req_cap;
    u8               *tx_buf;
    isize             tx_len;
    isize             tx_cap;
} Win32IpcState;

/* ---- Stdio & Console Handling (Safe Under Redirection) ---- */

static b32 g_win_console_tried = 0;

static HANDLE win32_ensure_std_handle(DWORD std_id) {
    HANDLE h = GetStdHandle(std_id);
    DWORD ft = (h && h != INVALID_HANDLE_VALUE) ? GetFileType(h) : FILE_TYPE_UNKNOWN;
    if (h && h != INVALID_HANDLE_VALUE && ft != FILE_TYPE_UNKNOWN) return h;
    if (!g_win_console_tried) {
        g_win_console_tried = 1;
        (void)AttachConsole(ATTACH_PARENT_PROCESS);
    }
    h = GetStdHandle(std_id);
    if (!h || h == INVALID_HANDLE_VALUE) return 0;
    return h;
}

static b32 win32_write_file_all(HANDLE h, const u8 *src, isize len) {
    isize done = 0;
    while (done < len) {
        DWORD wrote = 0;
        if (!WriteFile(h, src + done, (DWORD)(len - done), &wrote, 0) || wrote == 0) return 0;
        done += (isize)wrote;
    }
    return 1;
}

isize os_stdio_read(u8 *dst, isize max_len) {
    if (!dst || max_len <= 0) return 0;
    HANDLE h = win32_ensure_std_handle(STD_INPUT_HANDLE);
    if (!h) return 0;
    DWORD got = 0;
    if (!ReadFile(h, dst, (DWORD)max_len, &got, 0)) return 0;
    return (isize)got;
}

b32 os_stdio_write(const u8 *src, isize len) {
    if (!src || len <= 0) return 1;
    HANDLE h = win32_ensure_std_handle(STD_OUTPUT_HANDLE);
    if (!h) return 0;
    if (GetFileType(h) != FILE_TYPE_CHAR) {
        return win32_write_file_all(h, src, len);
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wbuf = arena_push(scratch.arena, wchar_t, WIN32_STDIO_UTF16_CAP);
    b32 ok = 1;
    isize done = 0;
    while (done < len) {
        isize chunk = isize_min(len - done, (isize)WIN32_STDIO_UTF8_CHUNK);
        if (done + chunk < len) {
            isize back = 0;
            while (chunk > 1 && back < (isize)WIN32_UTF8_CP_MAX &&
                   (src[done + chunk] & WIN32_UTF8_CONT_MASK) == WIN32_UTF8_CONT_VAL) {
                chunk--;
                back++;
            }
        }
        i32 wlen = (i32)MultiByteToWideChar(CP_UTF8, 0, (const char *)(src + done), (i32)chunk,
                                            wbuf, (i32)WIN32_STDIO_UTF16_CAP);
        if (wlen <= 0) {
            if (!win32_write_file_all(h, src + done, chunk)) {
                ok = 0;
                break;
            }
            done += chunk;
            continue;
        }
        i32 wdone = 0;
        b32 cons_ok = 1;
        while (wdone < wlen) {
            DWORD wwrote = 0;
            if (!WriteConsoleW(h, wbuf + wdone, (DWORD)(wlen - wdone), &wwrote, 0) || wwrote == 0) {
                cons_ok = 0;
                break;
            }
            wdone += (i32)wwrote;
        }
        if (!cons_ok) {
            if (wdone == 0) {
                if (!win32_write_file_all(h, src + done, chunk)) {
                    ok = 0;
                    break;
                }
            } else {
                ok = 0;
                break;
            }
        }
        done += chunk;
    }
    scratch_end(scratch);
    return ok;
}

/* ---- Overlapped Named Pipe Helpers ---- */

static Win32CancelIoExFn win32_ipc_load_cancel_io_ex(void) {
    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    if (!k32) return 0;
    return (Win32CancelIoExFn)(void *)GetProcAddress(k32, "CancelIoEx");
}

static HANDLE win32_ipc_create_pipe(const char *endpoint, b32 first_instance) {
    DWORD open_mode = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED;
    if (first_instance) open_mode |= FILE_FLAG_FIRST_PIPE_INSTANCE;
    DWORD pipe_mode = PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT;
    return CreateNamedPipeA(endpoint, open_mode, pipe_mode,
                            (DWORD)WIN32_IPC_MAX_INSTANCES,
                            (DWORD)WIN32_IPC_BUF_INIT,
                            (DWORD)WIN32_IPC_BUF_INIT, 0, 0);
}

static void win32_ipc_cancel_and_drain(Win32IpcState *st, HANDLE pipe, OVERLAPPED *ov) {
    BOOL cancelled = FALSE;
    DWORD err = 0;
    if (st->cancel_io_ex) {
        cancelled = st->cancel_io_ex(pipe, ov);
        if (!cancelled) err = GetLastError();
    }
    if (!cancelled && err != ERROR_NOT_FOUND) {
        cancelled = CancelIo(pipe);
        if (!cancelled) err = GetLastError();
    }
    DWORD dummy = 0;
    if (cancelled || err == ERROR_NOT_FOUND) {
        (void)GetOverlappedResult(pipe, ov, &dummy, TRUE);
    } else {
        (void)WaitForSingleObject(st->io_ev, (DWORD)WIN32_IPC_CANCEL_WAIT_MS);
        (void)GetOverlappedResult(pipe, ov, &dummy, FALSE);
    }
}

static b32 win32_ipc_buf_ensure(u8 **buf, isize *cap, isize len) {
    if (*cap - len >= (isize)WIN32_IPC_GROW_MIN) return 1;
    if (*cap >= (isize)WIN32_IPC_BUF_MAX) return 0;
    isize ncap = (*cap > 0)
        ? isize_min(*cap * (isize)WIN32_IPC_BUF_GROW, (isize)WIN32_IPC_BUF_MAX)
        : (isize)WIN32_IPC_BUF_INIT;
    u8 *nb = (u8 *)os_mem_realloc(*buf, (usize)ncap);
    if (!nb) return 0;
    *buf = nb;
    *cap = ncap;
    return 1;
}

static void win32_ipc_buf_shrink(u8 **buf, isize *cap) {
    if (*buf && *cap > (isize)WIN32_IPC_BUF_INIT) {
        u8 *shrunk = (u8 *)os_mem_realloc(*buf, (usize)WIN32_IPC_BUF_INIT);
        if (shrunk) {
            *buf = shrunk;
            *cap = WIN32_IPC_BUF_INIT;
        }
    }
}

static b32 win32_ipc_read_request(Win32IpcState *st, HANDLE pipe,
                                  u8 **io_buf, isize *io_cap, isize *out_len) {
    *out_len = 0;
    isize len = 0;
    b32 timed_out = 0;
    for (;;) {
        if (len >= *io_cap - 1 && !win32_ipc_buf_ensure(io_buf, io_cap, len)) {
            break;
        }
        isize space = (*io_cap - 1) - len;
        if (space <= 0) break;
        DWORD want = (DWORD)isize_min(space, (isize)WIN32_IPC_READ_CHUNK);
        ResetEvent(st->io_ev);
        OVERLAPPED ov;
        mem_zero(&ov, sizeof(ov));
        ov.hEvent = st->io_ev;
        DWORD got = 0;
        BOOL ok = ReadFile(pipe, *io_buf + len, want, &got, &ov);
        if (!ok) {
            DWORD err = GetLastError();
            if (err == ERROR_IO_PENDING) {
                HANDLE wait_h[WIN32_IPC_WAIT_HANDLES] = { st->stop_ev, st->io_ev };
                DWORD wr = WaitForMultipleObjects(WIN32_IPC_WAIT_HANDLES, wait_h, FALSE,
                                                  (DWORD)WIN32_IPC_IO_TIMEOUT_MS);
                if (wr == WAIT_OBJECT_0) {
                    win32_ipc_cancel_and_drain(st, pipe, &ov);
                    return 0;
                }
                if (wr == WAIT_OBJECT_0 + 1) {
                    if (!GetOverlappedResult(pipe, &ov, &got, FALSE)) {
                        DWORD gerr = GetLastError();
                        if (gerr == ERROR_BROKEN_PIPE || gerr == ERROR_PIPE_NOT_CONNECTED ||
                            gerr == ERROR_NO_DATA) {
                            break;
                        }
                        return 0;
                    }
                } else {
                    win32_ipc_cancel_and_drain(st, pipe, &ov);
                    timed_out = 1;
                    break;
                }
            } else if (err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED ||
                       err == ERROR_NO_DATA) {
                break;
            } else {
                return 0;
            }
        }
        if (got == 0) break;
        len += (isize)got;
        if (os_ipc_batch_complete(*io_buf, len) || len >= (isize)WIN32_IPC_BUF_MAX - 1) {
            break;
        }
    }
    if (timed_out || len <= 0) return 0;
    (*io_buf)[len] = 0;
    *out_len = len;
    return 1;
}

static b32 win32_ipc_write_reply(Win32IpcState *st, HANDLE pipe, const u8 *data, isize len) {
    if (!data || len <= 0) return 1;
    isize done = 0;
    while (done < len) {
        DWORD chunk = (DWORD)isize_min(len - done, (isize)WIN32_IPC_BUF_INIT);
        ResetEvent(st->io_ev);
        OVERLAPPED ov;
        mem_zero(&ov, sizeof(ov));
        ov.hEvent = st->io_ev;
        DWORD wrote = 0;
        BOOL ok = WriteFile(pipe, data + done, chunk, &wrote, &ov);
        if (!ok) {
            DWORD err = GetLastError();
            if (err == ERROR_IO_PENDING) {
                HANDLE wait_h[WIN32_IPC_WAIT_HANDLES] = { st->stop_ev, st->io_ev };
                DWORD wr = WaitForMultipleObjects(WIN32_IPC_WAIT_HANDLES, wait_h, FALSE,
                                                  (DWORD)WIN32_IPC_IO_TIMEOUT_MS);
                if (wr == WAIT_OBJECT_0 + 1) {
                    if (!GetOverlappedResult(pipe, &ov, &wrote, FALSE)) {
                        return 0;
                    }
                } else {
                    win32_ipc_cancel_and_drain(st, pipe, &ov);
                    return 0;
                }
            } else {
                return 0;
            }
        }
        if (wrote == 0) return 0;
        done += (isize)wrote;
    }
    return 1;
}

static b32 win32_ipc_publish_req(Win32IpcState *st, const u8 *src, isize len) {
    b32 published = 0;
    AcquireSRWLockExclusive(&st->lock);
    if (!st->stopping) {
        if (len + 1 > st->req_cap) {
            isize ncap = isize_max(len + 1, (isize)WIN32_IPC_BUF_INIT);
            u8 *nb = (u8 *)os_mem_realloc(st->req_buf, (usize)ncap);
            if (nb) {
                st->req_buf = nb;
                st->req_cap = ncap;
            }
        }
        if (st->req_buf && st->req_cap >= len + 1) {
            mem_copy(st->req_buf, src, (usize)len);
            st->req_buf[len] = 0;
            st->req_len = len;
            st->req_ready = 1;
            st->has_client = 1;
            st->tx_len = 0;
            ResetEvent(st->reply_ev);
            if (st->wake_ev) SetEvent(st->wake_ev);
            published = 1;
        }
    }
    ReleaseSRWLockExclusive(&st->lock);
    return published;
}

static void win32_ipc_service_client(Win32IpcState *st, HANDLE client_pipe,
                                     u8 **rx_buf, isize *rx_cap) {
    isize req_len = 0;
    if (win32_ipc_read_request(st, client_pipe, rx_buf, rx_cap, &req_len) &&
        win32_ipc_publish_req(st, *rx_buf, req_len)) {
        os_wake_event_loop();
        HANDLE wait_h[WIN32_IPC_WAIT_HANDLES] = { st->stop_ev, st->reply_ev };
        DWORD wr = WaitForMultipleObjects(WIN32_IPC_WAIT_HANDLES, wait_h, FALSE,
                                          (DWORD)WIN32_IPC_REPLY_TIMEOUT_MS);
        const u8 *tx_ptr = 0;
        isize tx_len = 0;
        b32 do_write = 0;
        AcquireSRWLockExclusive(&st->lock);
        if (wr == WAIT_OBJECT_0 + 1 && !st->stopping) {
            tx_ptr = st->tx_buf;
            tx_len = st->tx_len;
            do_write = 1;
        }
        st->req_ready = 0;
        st->req_len = 0;
        st->has_client = 0;
        ResetEvent(st->reply_ev);
        if (st->wake_ev) ResetEvent(st->wake_ev);
        ReleaseSRWLockExclusive(&st->lock);

        if (do_write && tx_ptr && tx_len > 0) {
            b32 wok = win32_ipc_write_reply(st, client_pipe, tx_ptr, tx_len);
            if (wok && WaitForSingleObject(st->stop_ev, 0) != WAIT_OBJECT_0) {
                (void)FlushFileBuffers(client_pipe);
            }
        }
        AcquireSRWLockExclusive(&st->lock);
        st->tx_len = 0;
        win32_ipc_buf_shrink(&st->tx_buf, &st->tx_cap);
        ReleaseSRWLockExclusive(&st->lock);
    }

    AcquireSRWLockExclusive(&st->lock);
    if (st->client_pipe == client_pipe) st->client_pipe = 0;
    ReleaseSRWLockExclusive(&st->lock);
    (void)DisconnectNamedPipe(client_pipe);
    CloseHandle(client_pipe);
    win32_ipc_buf_shrink(rx_buf, rx_cap);
}

static DWORD WINAPI win32_ipc_thread_proc(LPVOID arg) {
    Win32IpcState *st = (Win32IpcState *)arg;
    if (!st) return 0;

    isize rx_cap = WIN32_IPC_BUF_INIT;
    u8 *rx_buf = (u8 *)os_mem_alloc((usize)rx_cap);
    if (!rx_buf) return 0;

    while (WaitForSingleObject(st->stop_ev, 0) != WAIT_OBJECT_0) {
        AcquireSRWLockExclusive(&st->lock);
        HANDLE lpipe = st->listen_pipe;
        ReleaseSRWLockExclusive(&st->lock);

        if (!lpipe || lpipe == INVALID_HANDLE_VALUE) {
            lpipe = win32_ipc_create_pipe(st->endpoint, 0);
            if (!lpipe || lpipe == INVALID_HANDLE_VALUE) {
                if (WaitForSingleObject(st->stop_ev, (DWORD)WIN32_IPC_ERR_SLEEP_MS) == WAIT_OBJECT_0) {
                    break;
                }
                continue;
            }
            AcquireSRWLockExclusive(&st->lock);
            if (st->stopping) {
                ReleaseSRWLockExclusive(&st->lock);
                CloseHandle(lpipe);
                break;
            }
            st->listen_pipe = lpipe;
            ReleaseSRWLockExclusive(&st->lock);
        }

        ResetEvent(st->io_ev);
        OVERLAPPED ov;
        mem_zero(&ov, sizeof(ov));
        ov.hEvent = st->io_ev;
        BOOL conn_ok = ConnectNamedPipe(lpipe, &ov);
        b32 connected = 0;
        if (conn_ok) {
            connected = 1;
        } else {
            DWORD err = GetLastError();
            if (err == ERROR_PIPE_CONNECTED) {
                connected = 1;
            } else if (err == ERROR_IO_PENDING) {
                HANDLE wait_h[WIN32_IPC_WAIT_HANDLES] = { st->stop_ev, st->io_ev };
                DWORD wr = WaitForMultipleObjects(WIN32_IPC_WAIT_HANDLES, wait_h, FALSE, INFINITE);
                if (wr == WAIT_OBJECT_0) {
                    win32_ipc_cancel_and_drain(st, lpipe, &ov);
                    break;
                }
                if (wr == WAIT_OBJECT_0 + 1) {
                    DWORD dummy = 0;
                    if (GetOverlappedResult(lpipe, &ov, &dummy, FALSE)) {
                        connected = 1;
                    }
                } else {
                    win32_ipc_cancel_and_drain(st, lpipe, &ov);
                }
            }
        }

        if (!connected) {
            AcquireSRWLockExclusive(&st->lock);
            if (st->listen_pipe == lpipe) st->listen_pipe = 0;
            ReleaseSRWLockExclusive(&st->lock);
            CloseHandle(lpipe);
            if (WaitForSingleObject(st->stop_ev, (DWORD)WIN32_IPC_ERR_SLEEP_MS) == WAIT_OBJECT_0) {
                break;
            }
            continue;
        }

        HANDLE next_listen = win32_ipc_create_pipe(st->endpoint, 0);
        AcquireSRWLockExclusive(&st->lock);
        if (st->stopping) {
            if (st->listen_pipe == lpipe) st->listen_pipe = 0;
            ReleaseSRWLockExclusive(&st->lock);
            if (next_listen && next_listen != INVALID_HANDLE_VALUE) CloseHandle(next_listen);
            (void)DisconnectNamedPipe(lpipe);
            CloseHandle(lpipe);
            break;
        }
        st->client_pipe = lpipe;
        st->listen_pipe = (next_listen && next_listen != INVALID_HANDLE_VALUE) ? next_listen : 0;
        ReleaseSRWLockExclusive(&st->lock);

        win32_ipc_service_client(st, lpipe, &rx_buf, &rx_cap);
    }

    AcquireSRWLockExclusive(&st->lock);
    HANDLE rem_client = st->client_pipe;
    HANDLE rem_listen = st->listen_pipe;
    st->client_pipe = 0;
    st->listen_pipe = 0;
    ReleaseSRWLockExclusive(&st->lock);

    if (rem_client && rem_client != INVALID_HANDLE_VALUE) {
        (void)DisconnectNamedPipe(rem_client);
        CloseHandle(rem_client);
    }
    if (rem_listen && rem_listen != INVALID_HANDLE_VALUE) {
        CloseHandle(rem_listen);
    }
    os_mem_free(rx_buf);
    return 0;
}

/* ---- Public OS IPC Server & Client API ---- */

b32 os_ipc_listen(OS_IpcServer *srv, const char *endpoint) {
    if (!srv || !endpoint || !endpoint[0]) return 0;
    mem_zero(srv, sizeof(*srv));

    HANDLE p = win32_ipc_create_pipe(endpoint, 1);
    if (!p || p == INVALID_HANDLE_VALUE) return 0;

    Win32IpcState *st = (Win32IpcState *)os_mem_calloc(1, sizeof(Win32IpcState));
    if (!st) {
        CloseHandle(p);
        return 0;
    }
    InitializeSRWLock(&st->lock);
    st->stop_ev = CreateEventA(0, TRUE, FALSE, 0);
    st->reply_ev = CreateEventA(0, TRUE, FALSE, 0);
    st->io_ev = CreateEventA(0, TRUE, FALSE, 0);
    st->wake_ev = CreateEventA(0, TRUE, FALSE, 0);
    st->req_buf = (u8 *)os_mem_alloc((usize)WIN32_IPC_BUF_INIT);
    if (!st->stop_ev || !st->reply_ev || !st->io_ev || !st->wake_ev || !st->req_buf) {
        if (st->stop_ev) CloseHandle(st->stop_ev);
        if (st->reply_ev) CloseHandle(st->reply_ev);
        if (st->io_ev) CloseHandle(st->io_ev);
        if (st->wake_ev) CloseHandle(st->wake_ev);
        os_mem_free(st->req_buf);
        os_mem_free(st);
        CloseHandle(p);
        return 0;
    }

    st->listen_pipe = p;
    st->req_cap = WIN32_IPC_BUF_INIT;
    st->cancel_io_ex = win32_ipc_load_cancel_io_ex();
    cstr_copy_cstr(st->endpoint, PATH_CAP, endpoint);

    st->thread = CreateThread(0, 0, win32_ipc_thread_proc, st, 0, 0);
    if (!st->thread) {
        CloseHandle(st->stop_ev);
        CloseHandle(st->reply_ev);
        CloseHandle(st->io_ev);
        CloseHandle(st->wake_ev);
        os_mem_free(st->req_buf);
        os_mem_free(st);
        CloseHandle(p);
        return 0;
    }

    srv->impl = st;
    cstr_copy_cstr(srv->endpoint, PATH_CAP, endpoint);
    srv->active = 1;
    return 1;
}

void os_ipc_close(OS_IpcServer *srv) {
    if (!srv) return;
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    if (st) {
        AcquireSRWLockExclusive(&st->lock);
        st->stopping = 1;
        st->req_ready = 0;
        st->has_client = 0;
        if (st->stop_ev) SetEvent(st->stop_ev);
        if (st->reply_ev) SetEvent(st->reply_ev);
        if (st->wake_ev) ResetEvent(st->wake_ev);
        if (st->cancel_io_ex) {
            if (st->listen_pipe && st->listen_pipe != INVALID_HANDLE_VALUE) {
                (void)st->cancel_io_ex(st->listen_pipe, 0);
            }
            if (st->client_pipe && st->client_pipe != INVALID_HANDLE_VALUE) {
                (void)st->cancel_io_ex(st->client_pipe, 0);
            }
        }
        ReleaseSRWLockExclusive(&st->lock);

        b32 joined = 1;
        if (st->thread) {
            DWORD wr = WaitForSingleObject(st->thread, (DWORD)WIN32_IPC_CLOSE_WAIT_MS);
            joined = (wr == WAIT_OBJECT_0) ? 1 : 0;
            CloseHandle(st->thread);
            st->thread = 0;
        }
        if (joined) {
            if (st->client_pipe && st->client_pipe != INVALID_HANDLE_VALUE) {
                (void)DisconnectNamedPipe(st->client_pipe);
                CloseHandle(st->client_pipe);
            }
            if (st->listen_pipe && st->listen_pipe != INVALID_HANDLE_VALUE) {
                CloseHandle(st->listen_pipe);
            }
            if (st->stop_ev) CloseHandle(st->stop_ev);
            if (st->reply_ev) CloseHandle(st->reply_ev);
            if (st->io_ev) CloseHandle(st->io_ev);
            if (st->wake_ev) CloseHandle(st->wake_ev);
            os_mem_free(st->req_buf);
            os_mem_free(st->tx_buf);
            os_mem_free(st);
        }
    }
    mem_zero(srv, sizeof(*srv));
}

b32 os_ipc_poll_req_view(OS_IpcServer *srv, const u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!srv || !srv->active || !srv->impl) return 0;
    Win32IpcState *st = (Win32IpcState *)srv->impl;
    b32 ready = 0;
    const u8 *data = 0;
    isize len = 0;
    AcquireSRWLockExclusive(&st->lock);
    if (st->req_ready && st->req_len > 0 && st->req_buf) {
        ready = 1;
        data = st->req_buf;
        len = st->req_len;
    }
    if (st->wake_ev) ResetEvent(st->wake_ev);
    ReleaseSRWLockExclusive(&st->lock);
    if (ready) {
        if (out_data) *out_data = data;
        if (out_len) *out_len = len;
    }
    return ready;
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

static b32 win32_ipc_submit_reply(Win32IpcState *st, const u8 *data, isize len) {
    b32 ok = 0;
    AcquireSRWLockExclusive(&st->lock);
    if (st->has_client) {
        ok = 1;
        st->tx_len = 0;
        if (data && len > 0) {
            if (len > st->tx_cap) {
                u8 *nb = (u8 *)os_mem_realloc(st->tx_buf, (usize)len);
                if (nb) {
                    st->tx_buf = nb;
                    st->tx_cap = len;
                } else {
                    ok = 0;
                }
            }
            if (ok) {
                mem_copy(st->tx_buf, data, (usize)len);
                st->tx_len = len;
            }
        }
        st->req_ready = 0;
        st->req_len = 0;
        if (st->wake_ev) ResetEvent(st->wake_ev);
        SetEvent(st->reply_ev);
    }
    ReleaseSRWLockExclusive(&st->lock);
    return ok;
}

b32 os_ipc_reply(OS_IpcServer *srv, const u8 *data, isize len) {
    if (!srv || !srv->active || !srv->impl) return 0;
    return win32_ipc_submit_reply((Win32IpcState *)srv->impl, data, len);
}

void os_ipc_abort_client(OS_IpcServer *srv, const u8 *data, isize len) {
    if (!srv || !srv->active || !srv->impl) return;
    (void)win32_ipc_submit_reply((Win32IpcState *)srv->impl, data, len);
}

b32 os_ipc_is_alive(const OS_IpcServer *srv) {
    if (!srv || !srv->active || !srv->impl) return 0;
    const Win32IpcState *st = (const Win32IpcState *)srv->impl;
    if (!st->thread || st->stopping) return 0;
    return (WaitForSingleObject(st->thread, 0) == WAIT_TIMEOUT) ? 1 : 0;
}

i32 os_ipc_wait_fd(const OS_IpcServer *srv) {
    (void)srv;
    return IDX_NONE;
}

void *os_ipc_wait_handle(const OS_IpcServer *srv) {
    if (!srv || !srv->active || !srv->impl) return 0;
    const Win32IpcState *st = (const Win32IpcState *)srv->impl;
    return (void *)st->wake_ev;
}

b32 os_ipc_want_write(const OS_IpcServer *srv) {
    (void)srv;
    return 0;
}

b32 os_ipc_tick_tx(OS_IpcServer *srv, f64 now_sec) {
    (void)srv;
    (void)now_sec;
    return 0;
}

b32 os_ipc_connect_send(const char *endpoint, const u8 *req, isize req_len,
                        u8 **out_resp, isize *out_resp_len) {
    if (out_resp) *out_resp = 0;
    if (out_resp_len) *out_resp_len = 0;
    if (!endpoint || !endpoint[0] || req_len < 0 || (req_len > 0 && !req)) return 0;

    HANDLE h = INVALID_HANDLE_VALUE;
    f64 deadline = os_now_sec() + WIN32_IPC_CONNECT_DEADLINE_SEC;
    for (;;) {
        h = CreateFileA(endpoint, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        if (h != INVALID_HANDLE_VALUE) break;
        DWORD err = GetLastError();
        if (err != ERROR_PIPE_BUSY) break;
        f64 rem = deadline - os_now_sec();
        if (rem <= 0.0) break;
        DWORD wait_ms = (DWORD)WIN32_IPC_RETRY_MS;
        f64 rem_ms = rem * OS_MS_PER_SEC;
        if (rem_ms < (f64)wait_ms) {
            wait_ms = (rem_ms >= 1.0) ? (DWORD)rem_ms : 1u;
        }
        if (!WaitNamedPipeA(endpoint, wait_ms)) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND) break;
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
            isize ncap = isize_min(cap * (isize)WIN32_IPC_BUF_GROW, max_resp);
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
