#pragma once

/*
 * Shared Win32 CRT-Free Console UTF-8 Writer & Growing Named Pipe Reader (Pure C11).
 * Shared by platform/os_win32_ipc.h (Win9x-compatible) and tools/notedesk_ctl_win.c (Win64 CLI).
 * Zero app/ references.
 */

enum {
    WIN32_PIO_UTF8_CHUNK     = 4096,
    WIN32_PIO_UTF8_CP_MAX    = 4,
    WIN32_PIO_UTF8_CONT_MASK = 0xC0u,
    WIN32_PIO_UTF8_CONT_VAL  = 0x80u,
    WIN32_PIO_BUF_GROW       = 2,
};

typedef i32  (*Win32PipeU8ToWFn)(const char *src, isize src_len, wchar_t *dst, i32 dst_cap);
typedef BOOL (*Win32PipeWriteConFn)(HANDLE h, const wchar_t *buf, DWORD len, DWORD *written);

static inline b32 win32_pipe_write_file_all(HANDLE h, const u8 *src, isize len) {
    isize done = 0;
    while (done < len) {
        DWORD wrote = 0;
        if (!WriteFile(h, src + done, (DWORD)(len - done), &wrote, 0) || wrote == 0) return 0;
        done += (isize)wrote;
    }
    return 1;
}

static inline b32 win32_pipe_write_utf8_console(HANDLE h, const u8 *src, isize len,
                                                wchar_t *wbuf, i32 wcap,
                                                Win32PipeU8ToWFn to_w,
                                                Win32PipeWriteConFn write_con) {
    b32 ok = 1;
    isize done = 0;
    while (done < len) {
        isize chunk = isize_min(len - done, (isize)WIN32_PIO_UTF8_CHUNK);
        if (done + chunk < len) {
            isize back = 0;
            while (chunk > 1 && back < (isize)WIN32_PIO_UTF8_CP_MAX &&
                   (src[done + chunk] & WIN32_PIO_UTF8_CONT_MASK) == WIN32_PIO_UTF8_CONT_VAL) {
                chunk--;
                back++;
            }
        }
        i32 wlen = to_w((const char *)(src + done), chunk, wbuf, wcap);
        if (wlen <= 0) {
            if (!win32_pipe_write_file_all(h, src + done, chunk)) {
                ok = 0;
                break;
            }
            done += chunk;
            continue;
        }
        i32 wdone = 0;
        b32 cons_ok = 1;
        while (wdone < wlen) {
            DWORD ww = 0;
            if (!write_con(h, wbuf + wdone, (DWORD)(wlen - wdone), &ww) || ww == 0) {
                cons_ok = 0;
                break;
            }
            wdone += (i32)ww;
        }
        if (!cons_ok) {
            if (wdone == 0) {
                if (!win32_pipe_write_file_all(h, src + done, chunk)) {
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
    return ok;
}

static inline b32 win32_pipe_read_all(HANDLE h, isize init_cap, isize max_cap, isize chunk_sz,
                                      u8 **out_buf, isize *out_len) {
    if (out_buf) *out_buf = 0;
    if (out_len) *out_len = 0;
    isize cap = init_cap;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)cap + 1u);
    if (!buf) return 0;

    b32 ok = 1;
    for (;;) {
        if (len >= cap) {
            if (cap >= max_cap) {
                ok = 0;
                break;
            }
            isize ncap = isize_min(cap * (isize)WIN32_PIO_BUF_GROW, max_cap);
            u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap + 1u);
            if (!nb) {
                ok = 0;
                break;
            }
            buf = nb;
            cap = ncap;
        }
        DWORD want = (DWORD)isize_min(cap - len, chunk_sz);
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
    if (!ok) {
        os_mem_free(buf);
        return 0;
    }
    buf[len] = 0;
    if (out_buf) *out_buf = buf;
    else os_mem_free(buf);
    if (out_len) *out_len = len;
    return 1;
}
