/*
 * tools/notedesk_ctl_win.c — CRT-Free Win64 Console-Subsystem CLI Wrapper (Pure C11).
 *
 * Compiled into bin/notedesk.com and copied to bin/notedesk-ctl.exe.
 * - Handles `--ctl` (and all invocations via `notedesk-ctl.exe`) directly over Win32 Named Pipe
 *   for ~1 ms round-trips and 100% native PowerShell/CMD stdout/stdin/pipe capture.
 * - Forwards CLI-only flags (`--help`, `--agent`, `--register`, `--unregister`, `--bench-startup`)
 *   synchronously to sibling `notedesk.exe` with inherited std handles and exact exit code.
 * - Launches sibling `notedesk.exe` detached for normal GUI invocations so the terminal returns
 *   instantaneously.
 */

#include "base/base_str.h"

#include <windows.h>
#include <shellapi.h>

/* ---- CRT-Free Intrinsics (zero msvcrt.dll) ---- */

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (usize i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memset(void *dst, int v, usize n) {
    u8 *d = (u8 *)dst;
    for (usize i = 0; i < n; ++i) d[i] = (u8)v;
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memmove(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d < s) {
        for (usize i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (usize i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
int memcmp(const void *a, const void *b, usize n) {
    const u8 *x = (const u8 *)a;
    const u8 *y = (const u8 *)b;
    for (usize i = 0; i < n; ++i) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}

__attribute__((naked, used))
void ___chkstk_ms(void) {
    __asm__ volatile(
        "pushq %%rcx\n\t"
        "pushq %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "lea   24(%%rsp), %%rcx\n\t"
        "jb    2f\n\t"
        "1:\n\t"
        "subq  $0x1000, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "subq  $0x1000, %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "ja    1b\n\t"
        "2:\n\t"
        "subq  %%rax, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "popq  %%rax\n\t"
        "popq  %%rcx\n\t"
        "ret\n\t"
        :::
    );
}

enum {
    CTL_INIT_CAP       = 4096,
    CTL_CHUNK          = 16384,
    CTL_GROW           = 2,
    CTL_LIT_MAX        = 16 * 1024 * 1024,
    CTL_RESP_PAD       = 65536,
    CTL_CONNECT_MS     = 5000,
    CTL_RETRY_MS       = 200,
    CTL_UTF8_CHUNK     = 4096,
    CTL_UTF16_CAP      = 4096,
    CTL_PATH_WCAP      = 4096,
    CTL_ERR_CAP        = 1280,
    CTL_HDR_CAP        = 32,
    CTL_END_LEN        = 3,
    CTL_DEC_BASE       = 10,
    CTL_UTF8_CP_MAX    = 4,
    CTL_UTF8_CONT_MASK = 0xC0u,
    CTL_UTF8_CONT_VAL  = 0x80u,
    CTL_PREFIX_CTL_LEN = 6,
    CTL_PREFIX_EP_LEN  = 11,
};

static const char kDefaultPipe[] = "\\\\.\\pipe\\notedesk_agent";

static void *ctl_alloc(usize n) {
    return HeapAlloc(GetProcessHeap(), 0, n ? n : 1u);
}

static void *ctl_realloc(void *p, usize n) {
    if (!p) return ctl_alloc(n);
    return HeapReAlloc(GetProcessHeap(), 0, p, n ? n : 1u);
}

static void ctl_free(void *p) {
    if (p) HeapFree(GetProcessHeap(), 0, p);
}

static isize ctl_wlen(const wchar_t *s) {
    isize n = 0;
    while (s && s[n]) n++;
    return n;
}

static b32 ctl_write_file_all(HANDLE h, const u8 *src, isize len) {
    isize done = 0;
    while (done < len) {
        DWORD wrote = 0;
        if (!WriteFile(h, src + done, (DWORD)(len - done), &wrote, 0) || wrote == 0) return 0;
        done += (isize)wrote;
    }
    return 1;
}

static b32 ctl_write_stdout(const u8 *src, isize len) {
    if (!src || len <= 0) return 1;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE) return 0;
    if (GetFileType(h) != FILE_TYPE_CHAR) return ctl_write_file_all(h, src, len);

    wchar_t *wbuf = (wchar_t *)ctl_alloc((usize)CTL_UTF16_CAP * sizeof(wchar_t));
    if (!wbuf) return ctl_write_file_all(h, src, len);
    b32 ok = 1;
    isize done = 0;
    while (done < len) {
        isize chunk = isize_min(len - done, (isize)CTL_UTF8_CHUNK);
        if (done + chunk < len) {
            isize back = 0;
            while (chunk > 1 && back < (isize)CTL_UTF8_CP_MAX &&
                   (src[done + chunk] & CTL_UTF8_CONT_MASK) == CTL_UTF8_CONT_VAL) {
                chunk--;
                back++;
            }
        }
        i32 wlen = (i32)MultiByteToWideChar(CP_UTF8, 0, (const char *)(src + done), (i32)chunk,
                                            wbuf, (i32)CTL_UTF16_CAP);
        if (wlen <= 0) {
            if (!ctl_write_file_all(h, src + done, chunk)) {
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
            if (!WriteConsoleW(h, wbuf + wdone, (DWORD)(wlen - wdone), &ww, 0) || ww == 0) {
                cons_ok = 0;
                break;
            }
            wdone += (i32)ww;
        }
        if (!cons_ok) {
            if (wdone == 0) {
                if (!ctl_write_file_all(h, src + done, chunk)) {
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
    ctl_free(wbuf);
    return ok;
}

static void ctl_write_cstr(const char *s) {
    if (s && s[0]) (void)ctl_write_stdout((const u8 *)s, cstr_len(s));
}

static b32 ctl_append(u8 **buf, isize *len, isize *cap, const u8 *src, isize n) {
    if (n <= 0) return 1;
    if (*len > (isize)CTL_LIT_MAX - n) return 0;
    isize need = *len + n;
    if (need > *cap) {
        isize ncap = (*cap > 0) ? *cap : (isize)CTL_INIT_CAP;
        while (ncap < need) {
            ncap = (ncap > (isize)CTL_LIT_MAX / CTL_GROW) ? (isize)CTL_LIT_MAX : (ncap * CTL_GROW);
        }
        u8 *nb = (u8 *)ctl_realloc(*buf, (usize)ncap + 1u);
        if (!nb) return 0;
        *buf = nb;
        *cap = ncap;
    }
    mem_copy(*buf + *len, src, (usize)n);
    *len += n;
    (*buf)[*len] = 0;
    return 1;
}

static b32 ctl_read_stdin(u8 **out_buf, isize *out_len) {
    *out_buf = 0;
    *out_len = 0;
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    isize cap = CTL_INIT_CAP;
    isize len = 0;
    u8 *buf = (u8 *)ctl_alloc((usize)cap + 1u);
    if (!buf) return 0;
    if (h && h != INVALID_HANDLE_VALUE) {
        for (;;) {
            if (cap - len < (isize)CTL_CHUNK && cap < (isize)CTL_LIT_MAX) {
                isize ncap = isize_min(cap * (isize)CTL_GROW, (isize)CTL_LIT_MAX);
                u8 *nb = (u8 *)ctl_realloc(buf, (usize)ncap + 1u);
                if (!nb) {
                    ctl_free(buf);
                    return 0;
                }
                buf = nb;
                cap = ncap;
            }
            isize avail = cap - len;
            if (avail <= 0) {
                ctl_free(buf);
                return 0;
            }
            DWORD got = 0;
            if (!ReadFile(h, buf + len, (DWORD)isize_min((isize)CTL_CHUNK, avail), &got, 0) || got == 0) {
                break;
            }
            len += (isize)got;
        }
    }
    buf[len] = 0;
    *out_buf = buf;
    *out_len = len;
    return 1;
}

static b32 ctl_batch_complete(const u8 *buf, isize len) {
    if (!buf || len <= 0) return 0;
    isize pos = 0;
    while (pos < len) {
        while (pos < len && (buf[pos] == ';' || ascii_is_space(buf[pos]))) pos++;
        if (pos >= len) break;
        isize start = pos;
        u8 qm = 0;
        b32 at_tok = 1;
        while (pos < len) {
            u8 ch = buf[pos];
            if (qm == 1u) {
                if (ch == '\\' && pos + 1 < len) {
                    pos += 2;
                    continue;
                }
                if (ch == '"') qm = 0;
                pos++;
                continue;
            }
            if (qm == 2u || qm == 3u) {
                if ((qm == 2u && ch == '\'') || (qm == 3u && ch == '"')) qm = 0;
                pos++;
                continue;
            }
            if (at_tok && (ch == 'r' || ch == 'R') && pos + 1 < len && buf[pos + 1] == '"') {
                qm = 3u;
                at_tok = 0;
                pos += 2;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                qm = (ch == '"') ? 1u : 2u;
                at_tok = 0;
                pos++;
                continue;
            }
            if (ch == ';' || ch == '\n' || ch == '\r') break;
            if (at_tok && ch == '@') {
                isize dp = pos + 1;
                i64 lit_n = 0;
                b32 ok_n = 1;
                while (dp < len && ascii_is_digit(buf[dp])) {
                    lit_n = lit_n * (i64)CTL_DEC_BASE + (i64)(buf[dp] - '0');
                    if (lit_n > (i64)CTL_LIT_MAX) ok_n = 0;
                    dp++;
                }
                if (dp > pos + 1 && ok_n) {
                    if (dp == len || (dp + 1 == len && buf[dp] == '\r')) return 0;
                    isize doff = IDX_NONE;
                    if (buf[dp] == '\n') doff = dp + 1;
                    else if (buf[dp] == '\r' && dp + 1 < len && buf[dp + 1] == '\n') doff = dp + 2;
                    if (doff >= 0) {
                        if ((i64)doff + lit_n > (i64)len) return 0;
                        pos = doff + (isize)lit_n;
                        at_tok = 0;
                        continue;
                    }
                }
            }
            at_tok = ascii_is_space(ch);
            pos++;
        }
        if (qm != 0u) return 0;
        isize end = pos;
        while (end > start && (buf[end - 1] == ' ' || buf[end - 1] == '\t')) end--;
        if (end - start == (isize)CTL_END_LEN &&
            (buf[start] == 'E' || buf[start] == 'e') &&
            (buf[start + 1] == 'N' || buf[start + 1] == 'n') &&
            (buf[start + 2] == 'D' || buf[start + 2] == 'd')) {
            return 1;
        }
        if (pos < len && (buf[pos] == ';' || buf[pos] == '\n' || buf[pos] == '\r')) pos++;
    }
    return 0;
}

static b32 ctl_resp_has_err(const u8 *resp, isize resp_len) {
    if (!resp || resp_len <= 0) return 1;
    isize p = 0;
    while (p < resp_len) {
        isize eol = p;
        while (eol < resp_len && resp[eol] != '\n') eol++;
        isize lend = eol;
        if (lend > p && resp[lend - 1] == '\r') lend--;
        Str line = str_make(resp + p, lend - p);
        p = (eol < resp_len) ? (eol + 1) : resp_len;
        if (str_starts_with(line, STR("DATA_BEGIN "))) {
            i64 dlen = 0;
            if (str_parse_i64(str_slice(line, STR("DATA_BEGIN ").len, line.len), &dlen) && dlen >= 0) {
                p = isize_min(resp_len, p + (isize)dlen);
                if (p < resp_len && resp[p] == '\r') p++;
                if (p < resp_len && resp[p] == '\n') p++;
                while (p < resp_len && resp[p] != '\n') p++;
                if (p < resp_len) p++;
            }
            continue;
        }
        if (str_starts_with(line, STR("ERR "))) return 1;
    }
    return 0;
}

static b32 ctl_pipe_exchange(const char *ep, const u8 *req, isize req_len,
                             u8 **out_resp, isize *out_resp_len) {
    *out_resp = 0;
    *out_resp_len = 0;
    HANDLE h = INVALID_HANDLE_VALUE;
    u64 deadline = (u64)GetTickCount64() + (u64)CTL_CONNECT_MS;
    for (;;) {
        h = CreateFileA(ep, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        if (h != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_PIPE_BUSY) break;
        u64 now = (u64)GetTickCount64();
        if (now >= deadline) break;
        u64 rem = deadline - now;
        DWORD wms = (rem < (u64)CTL_RETRY_MS) ? (DWORD)rem : (DWORD)CTL_RETRY_MS;
        if (wms == 0u) wms = 1u;
        if (!WaitNamedPipeA(ep, wms) && GetLastError() == ERROR_FILE_NOT_FOUND) break;
    }
    if (!h || h == INVALID_HANDLE_VALUE) return 0;

    if (!ctl_write_file_all(h, req, req_len)) {
        CloseHandle(h);
        return 0;
    }

    isize max_resp = (isize)CTL_LIT_MAX + (isize)CTL_RESP_PAD;
    isize cap = CTL_CHUNK;
    isize len = 0;
    u8 *buf = (u8 *)ctl_alloc((usize)cap + 1u);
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
            isize ncap = isize_min(cap * (isize)CTL_GROW, max_resp);
            u8 *nb = (u8 *)ctl_realloc(buf, (usize)ncap + 1u);
            if (!nb) {
                ok = 0;
                break;
            }
            buf = nb;
            cap = ncap;
        }
        DWORD got = 0;
        if (ReadFile(h, buf + len, (DWORD)isize_min(cap - len, (isize)CTL_CHUNK), &got, 0)) {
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
        ctl_free(buf);
        return 0;
    }
    buf[len] = 0;
    *out_resp = buf;
    *out_resp_len = len;
    return 1;
}

static i32 ctl_run_ipc(const char *ep, const char *const *args, isize argc) {
    if (!ep || !ep[0]) ep = kDefaultPipe;
    u8 *req = 0;
    isize req_len = 0;
    isize req_cap = 0;
    b32 build_ok = 1;

    if (argc <= 0) {
        build_ok = ctl_read_stdin(&req, &req_len);
        req_cap = req_len;
    } else {
        u8 *joined = 0;
        isize jlen = 0;
        isize jcap = 0;
        for (isize i = 0; i < argc && build_ok; ++i) {
            if (i > 0) build_ok = ctl_append(&joined, &jlen, &jcap, (const u8 *)" ", 1);
            if (build_ok) {
                Str a = str_from_cstr(args[i]);
                build_ok = ctl_append(&joined, &jlen, &jcap, a.data, a.len);
            }
        }
        u8 *stdin_buf = 0;
        isize stdin_len = 0;
        b32 stdin_read = 0;
        u8 qm = 0;
        isize seg = 0;
        for (isize i = 0; i < jlen && build_ok; ++i) {
            u8 ch = joined[i];
            if (qm == 1u) {
                if (ch == '\\' && i + 1 < jlen) {
                    i++;
                    continue;
                }
                if (ch == '"') qm = 0;
                continue;
            }
            if (qm == 2u || qm == 3u) {
                if ((qm == 2u && ch == '\'') || (qm == 3u && ch == '"')) qm = 0;
                continue;
            }
            if ((ch == 'r' || ch == 'R') && i + 1 < jlen && joined[i + 1] == '"' &&
                (i == 0 || ascii_is_space(joined[i - 1]) || joined[i - 1] == ';')) {
                qm = 3u;
                i++;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                qm = (ch == '"') ? 1u : 2u;
                continue;
            }
            if (ch == '@' && i + 1 < jlen && joined[i + 1] == '-') {
                b32 lb = (i == 0 || ascii_is_space(joined[i - 1]) || joined[i - 1] == ';');
                b32 rb = (i + 2 == jlen || ascii_is_space(joined[i + 2]) || joined[i + 2] == ';');
                if (lb && rb) {
                    if (!stdin_read) {
                        build_ok = ctl_read_stdin(&stdin_buf, &stdin_len);
                        stdin_read = 1;
                    }
                    if (build_ok) build_ok = ctl_append(&req, &req_len, &req_cap, joined + seg, i - seg);
                    if (build_ok) {
                        char hdr[CTL_HDR_CAP];
                        isize hlen = cstr_fmt(hdr, (isize)sizeof(hdr), "@%lld\n", (i64)stdin_len);
                        build_ok = ctl_append(&req, &req_len, &req_cap, (const u8 *)hdr, hlen);
                    }
                    if (build_ok && stdin_len > 0) {
                        build_ok = ctl_append(&req, &req_len, &req_cap, stdin_buf, stdin_len);
                    }
                    seg = i + 2;
                    i++;
                }
            }
        }
        if (build_ok && seg < jlen) {
            build_ok = ctl_append(&req, &req_len, &req_cap, joined + seg, jlen - seg);
        }
        ctl_free(stdin_buf);
        ctl_free(joined);
    }

    if (!build_ok || !req || req_len <= 0) {
        ctl_write_cstr("ERR CTL empty or oversized command\n");
        ctl_free(req);
        return 1;
    }
    if (!ctl_batch_complete(req, req_len)) {
        Str end_s = STR("; END\n");
        if (!ctl_append(&req, &req_len, &req_cap, end_s.data, end_s.len)) {
            ctl_write_cstr("ERR CTL request too large\n");
            ctl_free(req);
            return 1;
        }
    }

    u8 *resp = 0;
    isize resp_len = 0;
    b32 ok = ctl_pipe_exchange(ep, req, req_len, &resp, &resp_len);
    ctl_free(req);
    if (!ok) {
        char *ebuf = (char *)ctl_alloc((usize)CTL_ERR_CAP);
        if (ebuf) {
            isize elen = cstr_fmt(ebuf, CTL_ERR_CAP, "ERR cannot connect to NoteDesk agent IPC at %s\n", ep);
            if (elen > 0) (void)ctl_write_stdout((const u8 *)ebuf, elen);
            ctl_free(ebuf);
        }
        ctl_free(resp);
        return 1;
    }
    if (resp && resp_len > 0) (void)ctl_write_stdout(resp, resp_len);
    i32 rc = ctl_resp_has_err(resp, resp_len) ? 1 : 0;
    ctl_free(resp);
    return rc;
}

static const wchar_t *ctl_skip_argv0(const wchar_t *cmd) {
    if (!cmd) return L"";
    const wchar_t *p = cmd;
    while (*p == L' ' || *p == L'\t') p++;
    if (*p == L'"') {
        p++;
        while (*p && *p != L'"') p++;
        if (*p == L'"') p++;
    } else {
        while (*p && *p != L' ' && *p != L'\t') p++;
    }
    return p;
}

static void ctl_make_inheritable(HANDLE h) {
    if (h && h != INVALID_HANDLE_VALUE) {
        (void)SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    }
}

static i32 ctl_spawn_sibling(const wchar_t *exe_path, b32 sync_wait) {
    const wchar_t *tail = ctl_skip_argv0(GetCommandLineW());
    isize elen = ctl_wlen(exe_path);
    isize tlen = ctl_wlen(tail);
    wchar_t *cmd = (wchar_t *)ctl_alloc((usize)(elen + tlen + 4) * sizeof(wchar_t));
    if (!cmd) return 1;
    isize p = 0;
    cmd[p++] = L'"';
    mem_copy(cmd + p, exe_path, (usize)elen * sizeof(wchar_t));
    p += elen;
    cmd[p++] = L'"';
    if (tlen > 0) {
        mem_copy(cmd + p, tail, (usize)tlen * sizeof(wchar_t));
        p += tlen;
    }
    cmd[p] = 0;

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    mem_zero(&si, sizeof(si));
    mem_zero(&pi, sizeof(pi));
    si.cb = (DWORD)sizeof(si);

    BOOL inherit = FALSE;
    DWORD flags = DETACHED_PROCESS;
    if (sync_wait) {
        HANDLE hin = GetStdHandle(STD_INPUT_HANDLE);
        HANDLE hout = GetStdHandle(STD_OUTPUT_HANDLE);
        HANDLE herr = GetStdHandle(STD_ERROR_HANDLE);
        ctl_make_inheritable(hin);
        ctl_make_inheritable(hout);
        ctl_make_inheritable(herr);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = hin;
        si.hStdOutput = hout;
        si.hStdError = herr;
        inherit = TRUE;
        flags = 0;
    }

    BOOL ok = CreateProcessW(exe_path, cmd, 0, 0, inherit, flags, 0, 0, &si, &pi);
    ctl_free(cmd);
    if (!ok) {
        ctl_write_cstr("ERR failed to launch sibling notedesk.exe\n");
        return 1;
    }
    i32 rc = 0;
    if (sync_wait) {
        (void)WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1;
        if (GetExitCodeProcess(pi.hProcess, &code)) rc = (i32)code;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return rc;
}

static b32 ctl_wstr_has_ctl_tag(const wchar_t *name) {
    if (!name) return 0;
    for (const wchar_t *p = name; p[0] && p[1] && p[2] && p[3]; ++p) {
        wchar_t c1 = (p[1] >= L'A' && p[1] <= L'Z') ? (wchar_t)(p[1] + (L'a' - L'A')) : p[1];
        wchar_t c2 = (p[2] >= L'A' && p[2] <= L'Z') ? (wchar_t)(p[2] + (L'a' - L'A')) : p[2];
        wchar_t c3 = (p[3] >= L'A' && p[3] <= L'Z') ? (wchar_t)(p[3] + (L'a' - L'A')) : p[3];
        if (p[0] == L'-' && c1 == L'c' && c2 == L't' && c3 == L'l') return 1;
    }
    return 0;
}

static char *ctl_wide_to_utf8(const wchar_t *ws) {
    i32 need = (i32)WideCharToMultiByte(CP_UTF8, 0, ws, -1, 0, 0, 0, 0);
    if (need <= 0) return 0;
    char *out = (char *)ctl_alloc((usize)need);
    if (!out) return 0;
    if (WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, need, 0, 0) <= 0) {
        ctl_free(out);
        return 0;
    }
    return out;
}

void mainCRTStartup(void) {
    wchar_t *mod = (wchar_t *)ctl_alloc((usize)CTL_PATH_WCAP * sizeof(wchar_t));
    if (!mod) ExitProcess(1);
    DWORD mlen = GetModuleFileNameW(0, mod, (DWORD)CTL_PATH_WCAP);
    if (mlen == 0 || mlen >= (DWORD)CTL_PATH_WCAP) {
        ctl_free(mod);
        ExitProcess(1);
    }
    mod[mlen] = 0;

    isize slash = IDX_NONE;
    for (isize i = 0; i < (isize)mlen; ++i) {
        if (mod[i] == L'\\' || mod[i] == L'/') slash = i;
    }
    const wchar_t *bname = (slash >= 0) ? (mod + slash + 1) : mod;
    b32 is_ctl_exe = ctl_wstr_has_ctl_tag(bname);

    static const wchar_t kSibExe[] = L"notedesk.exe";
    isize dir_len = (slash >= 0) ? (slash + 1) : 0;
    isize sib_len = (isize)(countof(kSibExe) - 1);
    wchar_t *sib = (wchar_t *)ctl_alloc((usize)(dir_len + sib_len + 1) * sizeof(wchar_t));
    if (!sib) {
        ctl_free(mod);
        ExitProcess(1);
    }
    if (dir_len > 0) mem_copy(sib, mod, (usize)dir_len * sizeof(wchar_t));
    mem_copy(sib + dir_len, kSibExe, (usize)(sib_len + 1) * sizeof(wchar_t));
    ctl_free(mod);

    int wargc = 0;
    LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    isize argc = (wargv && wargc > 1) ? (isize)(wargc - 1) : 0;
    char **uargs = (argc > 0) ? (char **)ctl_alloc((usize)argc * sizeof(char *)) : 0;
    const char **ctl_args = (argc > 0) ? (const char **)ctl_alloc((usize)argc * sizeof(const char *)) : 0;
    for (isize i = 0; i < argc; ++i) {
        uargs[i] = ctl_wide_to_utf8(wargv[i + 1]);
    }
    if (wargv) LocalFree(wargv);

    b32 ctl_mode = is_ctl_exe;
    b32 sync_cli = 0;
    const char *ep = 0;
    isize ctl_argc = 0;

    if (is_ctl_exe && argc == 1 && uargs[0] &&
        (cstr_eq(uargs[0], "-h") || cstr_eq(uargs[0], "--help") || cstr_eq(uargs[0], "--usage"))) {
        ctl_mode = 0;
        sync_cli = 1;
    } else {
        b32 seen_ctl_flag = 0;
        for (isize i = 0; i < argc; ++i) {
            const char *a = uargs[i];
            if (!a || !a[0]) continue;
            if (ctl_mode) {
                if (is_ctl_exe && !seen_ctl_flag && ctl_argc == 0 && cstr_eq(a, "--ctl")) {
                    seen_ctl_flag = 1;
                } else if (is_ctl_exe && !seen_ctl_flag && ctl_argc == 0 && cstr_starts_with(a, "--ctl=")) {
                    seen_ctl_flag = 1;
                    ep = a + CTL_PREFIX_CTL_LEN;
                } else if (cstr_eq(a, "--endpoint") && i + 1 < argc) {
                    ep = uargs[++i];
                } else if (cstr_starts_with(a, "--endpoint=")) {
                    ep = a + CTL_PREFIX_EP_LEN;
                } else if (ctl_args) {
                    ctl_args[ctl_argc++] = a;
                }
                continue;
            }
            if (cstr_eq(a, "--ctl")) {
                ctl_mode = 1;
            } else if (cstr_starts_with(a, "--ctl=")) {
                ctl_mode = 1;
                ep = a + CTL_PREFIX_CTL_LEN;
            } else if (cstr_eq(a, "--endpoint") && i + 1 < argc) {
                ep = uargs[++i];
            } else if (cstr_starts_with(a, "--endpoint=")) {
                ep = a + CTL_PREFIX_EP_LEN;
            } else if (cstr_eq(a, "-h") || cstr_eq(a, "--help") || cstr_eq(a, "--usage") ||
                       cstr_eq(a, "--agent") || cstr_eq(a, "--register") || cstr_eq(a, "--unregister") ||
                       cstr_eq(a, "--bench-startup") || cstr_starts_with(a, "--bench-startup=")) {
                sync_cli = 1;
            }
        }
    }

    i32 rc = ctl_mode ? ctl_run_ipc(ep, ctl_args, ctl_argc) : ctl_spawn_sibling(sib, sync_cli);
    for (isize i = 0; i < argc; ++i) ctl_free(uargs[i]);
    ctl_free(uargs);
    ctl_free(ctl_args);
    ctl_free(sib);
    ExitProcess((DWORD)rc);
}
