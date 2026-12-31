#pragma once

/* Win64 CRT-Free Isolated Subprocess Pipe Primitive (Pure C11). Included by platform/os_win32_window.c. */

enum {
    WIN32_PROC_CMD_WCAP      = 16384,
    WIN32_PROC_CWD_WCAP      = 1024,
    WIN32_PROC_IO_CHUNK      = 65536,
    WIN32_PROC_POLL_SLEEP_MS = 1,
    WIN32_PROC_KILL_WAIT_MS  = 500,
    WIN32_PROC_NS_PER_MS     = 1000000,
};

typedef struct {
    HANDLE h_proc;
    HANDLE h_job;
    i32    exit_code;
    b32    exited;
} Win32SubprocHandle;

static b32 win32_proc_is_shell(const char *path) {
    if (!path || !path[0]) return 0;
    Str s = str_from_cstr(path);
    return str_ends_with_nocase(s, STR("cmd.exe")) || str_eq_nocase(s, STR("cmd")) ||
           str_ends_with_nocase(s, STR("powershell.exe")) || str_ends_with_nocase(s, STR("pwsh.exe")) ||
           str_eq(s, STR("sh")) || str_ends_with(s, STR("/sh")) || str_ends_with_nocase(s, STR("sh.exe"));
}
static void win32_proc_wpush(wchar_t *dst, isize *io_len, isize cap, wchar_t ch) {
    if (*io_len + 1 < cap) dst[(*io_len)++] = ch;
    if (*io_len < cap) dst[*io_len] = 0;
}
static void win32_proc_append_arg(wchar_t *dst, isize *io_len, isize cap, const wchar_t *arg, b32 raw_pass) {
    if (*io_len > 0) win32_proc_wpush(dst, io_len, cap, L' ');
    b32 need_q = !raw_pass && (!arg || !arg[0]);
    for (isize i = 0; !raw_pass && !need_q && arg && arg[i]; ++i) {
        if (arg[i] == L' ' || arg[i] == L'\t' || arg[i] == L'"') need_q = 1;
    }
    if (!need_q) {
        for (isize i = 0; arg && arg[i]; ++i) win32_proc_wpush(dst, io_len, cap, arg[i]);
        return;
    }
    win32_proc_wpush(dst, io_len, cap, L'"');
    isize bs = 0;
    for (isize i = 0; arg && arg[i]; ++i) {
        if (arg[i] == L'\\') {
            bs++;
        } else if (arg[i] == L'"') {
            for (isize k = 0; k < bs * 2 + 1; ++k) win32_proc_wpush(dst, io_len, cap, L'\\');
            win32_proc_wpush(dst, io_len, cap, L'"');
            bs = 0;
        } else {
            for (isize k = 0; k < bs; ++k) win32_proc_wpush(dst, io_len, cap, L'\\');
            bs = 0;
            win32_proc_wpush(dst, io_len, cap, arg[i]);
        }
    }
    for (isize k = 0; k < bs * 2; ++k) win32_proc_wpush(dst, io_len, cap, L'\\');
    win32_proc_wpush(dst, io_len, cap, L'"');
}
static HANDLE win32_proc_create_kill_job(void) {
    HANDLE job = CreateJobObjectW(0, 0);
    if (!job) return 0;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {0};
    jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, (DWORD)sizeof(jeli))) {
        CloseHandle(job);
        return 0;
    }
    return job;
}
static wchar_t *win32_proc_build_cmd(Arena *a, const char *exe_path, const char *const *argv) {
    wchar_t *wcmd = arena_push(a, wchar_t, WIN32_PROC_CMD_WCAP);
    wchar_t *warg = arena_push(a, wchar_t, WIN32_PROC_CMD_WCAP);
    wcmd[0] = 0;
    isize cmd_len = 0;
    Str es = str_from_cstr(exe_path);
    b32 is_cmd_c = (argv && argv[0] && argv[1] && str_eq_nocase(str_from_cstr(argv[1]), STR("/c")) &&
                    (str_ends_with_nocase(es, STR("cmd.exe")) || str_eq_nocase(es, STR("cmd"))));
    if (argv && argv[0]) {
        for (isize i = 0; argv[i]; ++i) {
            const char *s = (i == 0) ? exe_path : argv[i];
            win32_utf8_to_wide(s, cstr_len(s), warg, (int)WIN32_PROC_CMD_WCAP);
            win32_proc_append_arg(wcmd, &cmd_len, (isize)WIN32_PROC_CMD_WCAP, warg, is_cmd_c && i >= 2);
        }
    } else {
        win32_utf8_to_wide(exe_path, cstr_len(exe_path), warg, (int)WIN32_PROC_CMD_WCAP);
        win32_proc_append_arg(wcmd, &cmd_len, (isize)WIN32_PROC_CMD_WCAP, warg, 0);
    }
    return wcmd;
}

b32 os_subproc_spawn_ex(const char *exe_path, const char *const *argv,
                        const char *cwd, OS_Subproc *out) {
    if (out) mem_zero(out, sizeof(*out));
    if (!exe_path || !exe_path[0] || !out) return 0;
    SECURITY_ATTRIBUTES sa = { (DWORD)sizeof(SECURITY_ATTRIBUTES), 0, TRUE };
    HANDLE in_r = 0;
    HANDLE in_w = 0;
    HANDLE out_r = 0;
    HANDLE out_w = 0;
    if (!CreatePipe(&in_r, &in_w, &sa, 0)) return 0;
    if (!CreatePipe(&out_r, &out_w, &sa, 0)) {
        CloseHandle(in_r);
        CloseHandle(in_w);
        return 0;
    }
    (void)SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0);
    (void)SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
    b32 merge_err = win32_proc_is_shell(exe_path) || (argv && argv[0] && win32_proc_is_shell(argv[0]));
    HANDLE h_nul = merge_err ? INVALID_HANDLE_VALUE
                             : CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                           &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wcmd = win32_proc_build_cmd(scratch.arena, exe_path, argv);
    wchar_t *wcwd = 0;
    if (cwd && cwd[0]) {
        wcwd = arena_push(scratch.arena, wchar_t, WIN32_PROC_CWD_WCAP);
        win32_utf8_to_wide(cwd, cstr_len(cwd), wcwd, (int)WIN32_PROC_CWD_WCAP);
    }
    STARTUPINFOW si = {0};
    si.cb = (DWORD)sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in_r;
    si.hStdOutput = out_w;
    si.hStdError = (h_nul != INVALID_HANDLE_VALUE) ? h_nul : out_w;
    PROCESS_INFORMATION pi = {0};
    BOOL ok = CreateProcessW(0, wcmd, 0, 0, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, 0, wcwd, &si, &pi);
    scratch_end(scratch);
    CloseHandle(in_r);
    CloseHandle(out_w);
    if (h_nul != INVALID_HANDLE_VALUE) CloseHandle(h_nul);
    if (!ok) {
        CloseHandle(in_w);
        CloseHandle(out_r);
        return 0;
    }
    HANDLE h_job = win32_proc_create_kill_job();
    if (h_job && !AssignProcessToJobObject(h_job, pi.hProcess)) {
        CloseHandle(h_job);
        h_job = 0;
    }
    (void)ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    Win32SubprocHandle *sh = (Win32SubprocHandle *)os_mem_calloc(1, sizeof(Win32SubprocHandle));
    if (!sh) {
        if (h_job) {
            (void)TerminateJobObject(h_job, 1);
            CloseHandle(h_job);
        }
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        CloseHandle(in_w);
        CloseHandle(out_r);
        return 0;
    }
    sh->h_proc = pi.hProcess;
    sh->h_job = h_job;
    sh->exit_code = IDX_NONE;
    out->h_proc = sh;
    out->h_in = in_w;
    out->h_out = out_r;
    out->pid = (i64)pi.dwProcessId;
    out->alive = 1;
    return 1;
}

b32 os_subproc_spawn(const char *exe_path, const char *const *argv, OS_Subproc *out) {
    return os_subproc_spawn_ex(exe_path, argv, 0, out);
}
b32 os_subproc_write_all(OS_Subproc *p, const u8 *data, isize len, i32 timeout_ms) {
    (void)timeout_ms;
    if (!p || len < 0) return 0;
    if (len == 0) return 1;
    if (!data || !p->h_in) return 0;
    isize done = 0;
    while (done < len) {
        DWORD chunk = (DWORD)isize_min(len - done, (isize)WIN32_PROC_IO_CHUNK);
        DWORD wrote = 0;
        if (!WriteFile((HANDLE)p->h_in, data + done, chunk, &wrote, 0) || wrote == 0) return 0;
        done += (isize)wrote;
    }
    return 1;
}
static i32 win32_proc_wait_readable(HANDLE h, i32 timeout_ms, DWORD *out_avail) {
    *out_avail = 0;
    u64 deadline = (timeout_ms > 0) ? (os_now_ns() + (u64)timeout_ms * (u64)WIN32_PROC_NS_PER_MS) : 0u;
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(h, 0, 0, 0, &avail, 0)) return IDX_NONE;
        if (avail > 0) {
            *out_avail = avail;
            return 1;
        }
        if (timeout_ms == 0 || (timeout_ms > 0 && os_now_ns() >= deadline)) return 0;
        Sleep((DWORD)WIN32_PROC_POLL_SLEEP_MS);
    }
}

isize os_subproc_read_exact(OS_Subproc *p, u8 *dst, isize len, i32 timeout_ms) {
    if (!p || len < 0 || (len > 0 && !dst) || !p->h_out) return IDX_NONE;
    if (len == 0) return 0;
    u64 deadline = (timeout_ms > 0) ? (os_now_ns() + (u64)timeout_ms * (u64)WIN32_PROC_NS_PER_MS) : 0u;
    isize done = 0;
    while (done < len) {
        i32 rem = timeout_ms;
        if (timeout_ms > 0) {
            u64 now = os_now_ns();
            if (now >= deadline) return done;
            u64 diff = (deadline - now) / (u64)WIN32_PROC_NS_PER_MS;
            rem = (diff > (u64)I32_MAX) ? I32_MAX : (i32)diff;
        }
        DWORD avail = 0;
        if (win32_proc_wait_readable((HANDLE)p->h_out, rem, &avail) <= 0) return done;
        DWORD got = 0;
        DWORD want = (DWORD)isize_min(len - done, (isize)avail);
        if (!ReadFile((HANDLE)p->h_out, dst + done, want, &got, 0) || got == 0) return done;
        done += (isize)got;
    }
    return done;
}
isize os_subproc_read_avail(OS_Subproc *p, u8 *dst, isize cap, i32 timeout_ms) {
    if (!p || !dst || cap <= 0 || !p->h_out) return IDX_NONE;
    DWORD avail = 0;
    i32 w = win32_proc_wait_readable((HANDLE)p->h_out, timeout_ms, &avail);
    if (w <= 0) return (w < 0) ? IDX_NONE : 0;
    DWORD got = 0;
    DWORD want = (DWORD)isize_min(cap, (isize)avail);
    if (!ReadFile((HANDLE)p->h_out, dst, want, &got, 0) || got == 0) return IDX_NONE;
    return (isize)got;
}
void os_subproc_close_stdin(OS_Subproc *p) {
    if (!p || !p->h_in) return;
    CloseHandle((HANDLE)p->h_in);
    p->h_in = 0;
}
b32 os_subproc_is_alive(OS_Subproc *p, i32 *out_exit_code) {
    if (out_exit_code) *out_exit_code = IDX_NONE;
    if (!p || !p->h_proc) return 0;
    Win32SubprocHandle *sh = (Win32SubprocHandle *)p->h_proc;
    if (!p->alive || sh->exited) {
        if (out_exit_code) *out_exit_code = sh->exit_code;
        return 0;
    }
    if (WaitForSingleObject(sh->h_proc, 0) == WAIT_TIMEOUT) return 1;
    DWORD code = 0;
    if (GetExitCodeProcess(sh->h_proc, &code)) sh->exit_code = (i32)code;
    sh->exited = 1;
    p->alive = 0;
    if (out_exit_code) *out_exit_code = sh->exit_code;
    return 0;
}

void os_subproc_kill(OS_Subproc *p) {
    if (!p) return;
    os_subproc_close_stdin(p);
    if (p->h_out) CloseHandle((HANDLE)p->h_out);
    if (p->h_proc) {
        Win32SubprocHandle *sh = (Win32SubprocHandle *)p->h_proc;
        if (sh->h_job) {
            (void)TerminateJobObject(sh->h_job, 1);
            CloseHandle(sh->h_job);
        }
        if (sh->h_proc) {
            if (p->alive && !sh->exited) {
                (void)TerminateProcess(sh->h_proc, 1);
                (void)WaitForSingleObject(sh->h_proc, (DWORD)WIN32_PROC_KILL_WAIT_MS);
            }
            CloseHandle(sh->h_proc);
        }
        os_mem_free(sh);
    }
    mem_zero(p, sizeof(*p));
}
