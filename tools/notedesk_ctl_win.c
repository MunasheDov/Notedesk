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

#include "base/base_ipc_ctl.h"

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
    CTL_RESP_PAD       = 65536,
    CTL_CONNECT_MS     = 5000,
    CTL_RETRY_MS       = 200,
    CTL_UTF8_CHUNK     = 4096,
    CTL_UTF16_CAP      = 4096,
    CTL_PATH_WCAP      = 4096,
    CTL_ERR_CAP        = 1280,
    CTL_UTF8_CP_MAX    = 4,
    CTL_UTF8_CONT_MASK = 0xC0u,
    CTL_UTF8_CONT_VAL  = 0x80u,
    CTL_PREFIX_CTL_LEN = 6,
    CTL_PREFIX_EP_LEN  = 11,
};

static const char kDefaultPipe[] = "\\\\.\\pipe\\notedesk_agent";

void *os_mem_alloc(usize n) {
    return HeapAlloc(GetProcessHeap(), 0, n ? n : 1u);
}

void *os_mem_calloc(usize count, usize elem_size) {
    usize n = count * elem_size;
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n ? n : 1u);
}

void *os_mem_realloc(void *p, usize n) {
    if (!p) return os_mem_alloc(n);
    return HeapReAlloc(GetProcessHeap(), 0, p, n ? n : 1u);
}

void os_mem_free(void *p) {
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

    wchar_t *wbuf = (wchar_t *)os_mem_alloc((usize)CTL_UTF16_CAP * sizeof(wchar_t));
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
    os_mem_free(wbuf);
    return ok;
}

static void ctl_write_cstr(const char *s) {
    if (s && s[0]) (void)ctl_write_stdout((const u8 *)s, cstr_len(s));
}

static isize ctl_stdin_read(u8 *dst, isize max_len, void *ctx) {
    HANDLE h = (HANDLE)ctx;
    if (!h || h == INVALID_HANDLE_VALUE || max_len <= 0) return 0;
    DWORD got = 0;
    if (!ReadFile(h, dst, (DWORD)max_len, &got, 0) || got == 0) return 0;
    return (isize)got;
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

    isize max_resp = (isize)OS_IPC_LIT_MAX + (isize)CTL_RESP_PAD;
    isize cap = IPC_CTL_CHUNK;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)cap + 1u);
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
            isize ncap = isize_min(cap * (isize)IPC_CTL_GROW, max_resp);
            u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap + 1u);
            if (!nb) {
                ok = 0;
                break;
            }
            buf = nb;
            cap = ncap;
        }
        DWORD got = 0;
        if (ReadFile(h, buf + len, (DWORD)isize_min(cap - len, (isize)IPC_CTL_CHUNK), &got, 0)) {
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
    *out_resp = buf;
    *out_resp_len = len;
    return 1;
}

static i32 ctl_run_ipc(const char *ep, const char *const *args, isize argc) {
    if (!ep || !ep[0]) ep = kDefaultPipe;
    u8 *req = 0;
    isize req_len = 0;
    HANDLE h_in = GetStdHandle(STD_INPUT_HANDLE);
    if (!ipc_ctl_build_from_argv(args, argc, ctl_stdin_read, h_in, &req, &req_len) || !req || req_len <= 0) {
        ctl_write_cstr("ERR CTL empty or oversized command\n");
        os_mem_free(req);
        return 1;
    }

    u8 *resp = 0;
    isize resp_len = 0;
    b32 ok = ctl_pipe_exchange(ep, req, req_len, &resp, &resp_len);
    os_mem_free(req);
    if (!ok) {
        char *ebuf = (char *)os_mem_alloc((usize)CTL_ERR_CAP);
        if (ebuf) {
            isize elen = cstr_fmt(ebuf, CTL_ERR_CAP, "ERR cannot connect to NoteDesk agent IPC at %s\n", ep);
            if (elen > 0) (void)ctl_write_stdout((const u8 *)ebuf, elen);
            os_mem_free(ebuf);
        }
        os_mem_free(resp);
        return 1;
    }
    if (resp && resp_len > 0) (void)ctl_write_stdout(resp, resp_len);
    i32 rc = ipc_ctl_resp_has_err(resp, resp_len) ? 1 : 0;
    os_mem_free(resp);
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
    wchar_t *cmd = (wchar_t *)os_mem_alloc((usize)(elen + tlen + 4) * sizeof(wchar_t));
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
    os_mem_free(cmd);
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
    char *out = (char *)os_mem_alloc((usize)need);
    if (!out) return 0;
    if (WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, need, 0, 0) <= 0) {
        os_mem_free(out);
        return 0;
    }
    return out;
}

void mainCRTStartup(void) {
    wchar_t *mod = (wchar_t *)os_mem_alloc((usize)CTL_PATH_WCAP * sizeof(wchar_t));
    if (!mod) ExitProcess(1);
    DWORD mlen = GetModuleFileNameW(0, mod, (DWORD)CTL_PATH_WCAP);
    if (mlen == 0 || mlen >= (DWORD)CTL_PATH_WCAP) {
        os_mem_free(mod);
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
    wchar_t *sib = (wchar_t *)os_mem_alloc((usize)(dir_len + sib_len + 1) * sizeof(wchar_t));
    if (!sib) {
        os_mem_free(mod);
        ExitProcess(1);
    }
    if (dir_len > 0) mem_copy(sib, mod, (usize)dir_len * sizeof(wchar_t));
    mem_copy(sib + dir_len, kSibExe, (usize)(sib_len + 1) * sizeof(wchar_t));
    os_mem_free(mod);

    int wargc = 0;
    LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    isize argc = (wargv && wargc > 1) ? (isize)(wargc - 1) : 0;
    char **uargs = (argc > 0) ? (char **)os_mem_alloc((usize)argc * sizeof(char *)) : 0;
    const char **ctl_args = (argc > 0) ? (const char **)os_mem_alloc((usize)argc * sizeof(const char *)) : 0;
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
    for (isize i = 0; i < argc; ++i) os_mem_free(uargs[i]);
    os_mem_free(uargs);
    os_mem_free(ctl_args);
    os_mem_free(sib);
    ExitProcess((DWORD)rc);
}
