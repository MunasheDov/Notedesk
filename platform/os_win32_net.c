/* WinHTTP client, threading primitives and filesystem helpers. CRT-free. */

#include "os_win32_internal.h"
#include "base/base_http_gate.h"

#include <commdlg.h>
#include <objbase.h>
#include <winhttp.h>

#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#endif
#ifndef WINHTTP_DECOMPRESSION_FLAG_ALL
#define WINHTTP_DECOMPRESSION_FLAG_ALL 0x00000003
#endif
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL
#define WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL 133
#endif
#ifndef WINHTTP_PROTOCOL_FLAG_HTTP2
#define WINHTTP_PROTOCOL_FLAG_HTTP2 0x1
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY
#define WINHTTP_OPTION_REDIRECT_POLICY 88
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP
#define WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP 1
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY_NEVER
#define WINHTTP_OPTION_REDIRECT_POLICY_NEVER 0
#endif
#ifndef WINHTTP_OPTION_MAX_CONNS_PER_SERVER
#define WINHTTP_OPTION_MAX_CONNS_PER_SERVER 73
#endif
#ifndef WINHTTP_OPTION_MAX_CONNS_PER_1_0_SERVER
#define WINHTTP_OPTION_MAX_CONNS_PER_1_0_SERVER 74
#endif

enum {
    WIN32_DRIVE_ROOT_LEN    = 3,
    WIN32_OLD_SUFFIX_MARGIN = 5,
    WIN32_ATOMIC_MAX_TRIES  = 16,
    WIN32_IO_CHUNK_MAX      = 0x40000000,
    WIN32_TMP_SUFFIX_CAP    = 48,
    WINHTTP_RESOLVE_MS      = 8000,
    WINHTTP_CONNECT_MS      = 10000,
    WINHTTP_SEND_MS         = 15000,
    WINHTTP_RECV_MS         = 30000,
    WINHTTP_HOST_CAP        = 256,
    WINHTTP_PATH_CAP        = 768,
    WINHTTP_IMS_HDR_CAP     = 160,
    WINHTTP_LM_WIDE_CAP     = 128,
    WINHTTP_MAX_BODY_DEF_MB = 64,
    WINHTTP_BUF_INIT_CAP    = 16384,
    WINHTTP_STREAM_BUF_CAP  = 65536,
    WINHTTP_CL_WIDE_CAP     = 32,
    WINHTTP_BATCH_WORKERS   = 4,
    WINHTTP_MAX_CONNS_SRV   = 6,
};

/* ============================================================================
 * Win32 Threading Primitives (CRITICAL_SECTION, CONDITION_VARIABLE, CreateThread)
 * ============================================================================ */

OS_Mutex os_mutex_create(void) {
    CRITICAL_SECTION *cs = (CRITICAL_SECTION *)os_mem_calloc(1, sizeof(CRITICAL_SECTION));
    if (cs) InitializeCriticalSection(cs);
    OS_Mutex m = { cs };
    return m;
}

void os_mutex_destroy(OS_Mutex m) {
    if (!m.h) return;
    DeleteCriticalSection((CRITICAL_SECTION *)m.h);
    os_mem_free(m.h);
}

void os_mutex_lock(OS_Mutex m) { if (m.h) EnterCriticalSection((CRITICAL_SECTION *)m.h); }
void os_mutex_unlock(OS_Mutex m) { if (m.h) LeaveCriticalSection((CRITICAL_SECTION *)m.h); }

OS_Cond os_cond_create(void) {
    CONDITION_VARIABLE *cv = (CONDITION_VARIABLE *)os_mem_calloc(1, sizeof(CONDITION_VARIABLE));
    if (cv) InitializeConditionVariable(cv);
    OS_Cond c = { cv };
    return c;
}

void os_cond_destroy(OS_Cond c) { if (c.h) os_mem_free(c.h); }
void os_delay_ms(i32 ms) { if (ms > 0) Sleep((DWORD)ms); }
void os_cond_wait(OS_Cond c, OS_Mutex m) { if (c.h && m.h) SleepConditionVariableCS((CONDITION_VARIABLE *)c.h, (CRITICAL_SECTION *)m.h, INFINITE); }
void os_cond_signal(OS_Cond c) { if (c.h) WakeConditionVariable((CONDITION_VARIABLE *)c.h); }
void os_cond_broadcast(OS_Cond c) { if (c.h) WakeAllConditionVariable((CONDITION_VARIABLE *)c.h); }

typedef struct {
    OS_ThreadFn fn;
    void       *arg;
} WinThreadCtx;

static DWORD WINAPI win32_thread_trampoline(LPVOID param) {
    WinThreadCtx *ctx = (WinThreadCtx *)param;
    OS_ThreadFn fn = ctx->fn;
    void *arg = ctx->arg;
    os_mem_free(ctx);

    b32 com_ok = SUCCEEDED(CoInitializeEx(0, COINIT_MULTITHREADED)) ? 1 : 0;
    if (fn) fn(arg);
    os_scratch_release();
    if (com_ok) CoUninitialize();
    return 0;
}

OS_Thread os_thread_spawn(OS_ThreadFn fn, void *arg) {
    OS_Thread t = {0};
    if (!fn) return t;
    WinThreadCtx *ctx = (WinThreadCtx *)os_mem_alloc(sizeof(WinThreadCtx));
    if (!ctx) return t;
    ctx->fn = fn;
    ctx->arg = arg;
    HANDLE h = CreateThread(0, 0, win32_thread_trampoline, ctx, 0, 0);
    if (!h) {
        os_mem_free(ctx);
        return t;
    }
    t.h = h;
    return t;
}

void os_thread_join(OS_Thread t) {
    if (!t.h) return;
    WaitForSingleObject((HANDLE)t.h, INFINITE);
    CloseHandle((HANDLE)t.h);
}

/* ============================================================================
 * App Directories & Filesystem Primitives
 * ============================================================================ */

static void win32_strip_trailing_sep(char *s) {
    isize n = cstr_len(s);
    while (n > 1 && (s[n - 1] == '\\' || s[n - 1] == '/')) {
        if (n == WIN32_DRIVE_ROOT_LEN && s[1] == ':') break;
        s[--n] = 0;
    }
}

b32 os_get_exe_path(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    out[0] = 0;
    wchar_t wbuf[WIN32_PATH_CAP];
    DWORD n = GetModuleFileNameW(0, wbuf, WIN32_PATH_CAP);
    if (n == 0 || n >= WIN32_PATH_CAP) return 0;
    win32_wide_to_utf8(wbuf, (int)n, out, (int)cap);
    return out[0] != 0;
}

b32 os_self_replace_and_restart(const char *staged_path) {
    if (!staged_path || !staged_path[0]) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wstaged = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wexe    = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wold    = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    if (win32_utf8_to_wide(staged_path, cstr_len(staged_path), wstaged, WIN32_PATH_CAP) <= 0) {
        scratch_end(scratch);
        return 0;
    }

    DWORD n = GetModuleFileNameW(0, wexe, WIN32_PATH_CAP);
    if (n == 0 || n + WIN32_OLD_SUFFIX_MARGIN >= WIN32_PATH_CAP) {
        scratch_end(scratch);
        return 0;
    }

    wstr_copy(wold, WIN32_PATH_CAP, wexe);
    wstr_append(wold, WIN32_PATH_CAP, L".old");

    DeleteFileW(wold);
    if (!MoveFileExW(wexe, wold, MOVEFILE_REPLACE_EXISTING)) {
        scratch_end(scratch);
        return 0;
    }
    if (!CopyFileW(wstaged, wexe, FALSE)) {
        MoveFileExW(wold, wexe, MOVEFILE_REPLACE_EXISTING);
        scratch_end(scratch);
        return 0;
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    mem_zero(&si, sizeof(si));
    mem_zero(&pi, sizeof(pi));
    si.cb = sizeof(si);
    if (CreateProcessW(wexe, 0, 0, 0, FALSE, 0, 0, 0, &si, &pi)) {
        DeleteFileW(wstaged);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        ExitProcess(0);
    }
    MoveFileExW(wold, wexe, MOVEFILE_REPLACE_EXISTING);
    scratch_end(scratch);
    return 0;
}

void os_get_app_dir(OS_DirKind kind, const char *app_name, char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    const char *name = (app_name && app_name[0]) ? app_name : "App";

    wchar_t wbase[WIN32_PATH_CAP];
    wbase[0] = 0;

    if (kind == OS_DIR_EXE) {
        DWORD n = GetModuleFileNameW(0, wbase, WIN32_PATH_CAP);
        if (n == 0 || n >= WIN32_PATH_CAP) return;
        wchar_t *slash = wstr_find_last_char(wbase, L'\\');
        if (slash) *slash = 0;
        win32_wide_to_utf8(wbase, (int)wstr_len(wbase), out, (int)cap);
        return;
    }

    if (kind == OS_DIR_CONFIG) {
        if (!GetEnvironmentVariableW(L"APPDATA", wbase, WIN32_PATH_CAP)) {
            GetCurrentDirectoryW(WIN32_PATH_CAP, wbase);
        }
        char base[WIN32_PATH_CAP];
        win32_wide_to_utf8(wbase, (int)wstr_len(wbase), base, WIN32_PATH_CAP);
        win32_strip_trailing_sep(base);
        cstr_fmt(out, cap, "%s\\%s", base, name);
    } else if (kind == OS_DIR_CACHE) {
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", wbase, WIN32_PATH_CAP)) {
            GetTempPathW(WIN32_PATH_CAP, wbase);
        }
        char base[WIN32_PATH_CAP];
        win32_wide_to_utf8(wbase, (int)wstr_len(wbase), base, WIN32_PATH_CAP);
        win32_strip_trailing_sep(base);
        cstr_fmt(out, cap, "%s\\%s\\cache", base, name);
    } else if (kind == OS_DIR_DOWNLOADS) {
        if (!GetEnvironmentVariableW(L"USERPROFILE", wbase, WIN32_PATH_CAP)) {
            GetCurrentDirectoryW(WIN32_PATH_CAP, wbase);
        }
        char base[WIN32_PATH_CAP];
        win32_wide_to_utf8(wbase, (int)wstr_len(wbase), base, WIN32_PATH_CAP);
        win32_strip_trailing_sep(base);
        cstr_fmt(out, cap, "%s\\Downloads", base);
    }
}

void os_fs_mkdir_p(const char *path) {
    if (!path || !path[0]) return;
    wchar_t wpath[WIN32_PATH_CAP];
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    win32_mkdir_p_w(wpath);
}

b32 os_fs_read_file(const char *path, isize max_bytes, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!path || !path[0] || !out_data || !out_len) return 0;

    wchar_t wpath[WIN32_PATH_CAP];
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);

    HANDLE h = CreateFileW(wpath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;

    LARGE_INTEGER sz = {0};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 ||
        (max_bytes > 0 && sz.QuadPart > (LONGLONG)max_bytes)) {
        CloseHandle(h);
        return 0;
    }

    isize total = (isize)sz.QuadPart;
    u8 *buf = (u8 *)os_mem_alloc((usize)total + 1u);
    if (!buf) {
        CloseHandle(h);
        return 0;
    }

    isize got_total = 0;
    while (got_total < total) {
        isize rem = total - got_total;
        DWORD chunk = (rem > (isize)WIN32_IO_CHUNK_MAX) ? (DWORD)WIN32_IO_CHUNK_MAX : (DWORD)rem;
        DWORD got = 0;
        if (!ReadFile(h, buf + got_total, chunk, &got, 0) || got == 0) {
            os_mem_free(buf);
            CloseHandle(h);
            return 0;
        }
        got_total += (isize)got;
    }
    CloseHandle(h);
    buf[got_total] = 0;
    *out_data = buf;
    *out_len = got_total;
    return 1;
}

b32 os_fs_write_file_atomic(const char *path, const u8 *data, isize len) {
    if (!path || !path[0] || len < 0 || (len > 0 && !data)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wtmp  = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    int wlen = win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    if (wlen <= 0 || wlen + WIN32_TMP_SUFFIX_CAP >= WIN32_PATH_CAP) {
        scratch_end(scratch);
        return 0;
    }

    static volatile LONG s_atomic_wseq = 0;
    HANDLE h = INVALID_HANDLE_VALUE;
    DWORD pid = GetCurrentProcessId();
    for (i32 attempt = 0; attempt < WIN32_ATOMIC_MAX_TRIES; ++attempt) {
        u32 seq = (u32)InterlockedIncrement(&s_atomic_wseq);
        char suf[WIN32_TMP_SUFFIX_CAP];
        cstr_fmt(suf, (isize)sizeof(suf), ".%u.%u.tmp", (u32)pid, seq);
        wstr_copy(wtmp, WIN32_PATH_CAP, wpath);
        wstr_append_ascii(wtmp, WIN32_PATH_CAP, suf);
        h = CreateFileW(wtmp, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
        if (h != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_FILE_EXISTS) break;
    }
    if (h == INVALID_HANDLE_VALUE) {
        scratch_end(scratch);
        return 0;
    }

    b32 write_ok = 1;
    isize sent = 0;
    while (sent < len) {
        isize rem = len - sent;
        DWORD chunk = (rem > (isize)WIN32_IO_CHUNK_MAX) ? (DWORD)WIN32_IO_CHUNK_MAX : (DWORD)rem;
        DWORD wr = 0;
        if (!WriteFile(h, data + sent, chunk, &wr, 0) || wr == 0) {
            write_ok = 0;
            break;
        }
        sent += (isize)wr;
    }
    if (write_ok && !FlushFileBuffers(h)) write_ok = 0;
    if (!CloseHandle(h)) write_ok = 0;

    b32 ok = (write_ok && MoveFileExW(wtmp, wpath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ? 1 : 0;
    if (!ok) DeleteFileW(wtmp);
    scratch_end(scratch);
    return ok;
}

b32 os_fs_remove(const char *path) {
    if (!path || !path[0]) return 0;
    wchar_t wpath[WIN32_PATH_CAP];
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    return DeleteFileW(wpath) ? 1 : 0;
}

b32 os_fs_touch(const char *path) {
    if (!path || !path[0]) return 0;
    wchar_t wpath[WIN32_PATH_CAP];
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);

    HANDLE h = CreateFileW(wpath, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    FILETIME ft = {0};
    GetSystemTimeAsFileTime(&ft);
    BOOL ok = SetFileTime(h, 0, &ft, &ft);
    CloseHandle(h);
    return ok ? 1 : 0;
}

isize os_fs_list_dir(const char *dir, OS_DirEntry *out_entries, isize max_entries) {
    if (!dir || !dir[0] || !out_entries || max_entries <= 0) return 0;

    wchar_t wpat[WIN32_PATH_CAP];
    win32_utf8_to_wide(dir, cstr_len(dir), wpat, WIN32_PATH_CAP);
    isize wlen = wstr_len(wpat);
    if (wlen > 0 && wpat[wlen - 1] != L'\\' && wpat[wlen - 1] != L'/') {
        wstr_append(wpat, WIN32_PATH_CAP, L"\\*");
    } else {
        wstr_append(wpat, WIN32_PATH_CAP, L"*");
    }

    WIN32_FIND_DATAW fd = {0};
    HANDLE hf = FindFirstFileW(wpat, &fd);
    if (hf == INVALID_HANDLE_VALUE) return 0;

    isize count = 0;
    do {
        if (fd.cFileName[0] == L'.' &&
            (fd.cFileName[1] == 0 || (fd.cFileName[1] == L'.' && fd.cFileName[2] == 0))) {
            continue;
        }
        if (count >= max_entries) break;

        OS_DirEntry *e = &out_entries[count];
        mem_zero(e, sizeof(*e));
        int name_len = win32_wide_to_utf8(fd.cFileName, (int)wstr_len(fd.cFileName),
                                          e->name, (int)sizeof(e->name));
        if (name_len <= 0 || !e->name[0]) continue;
        u64 fsz = ((u64)fd.nFileSizeHigh << 32) | (u64)fd.nFileSizeLow;
        e->size = (i64)fsz;
        u64 ticks = ((u64)fd.ftLastWriteTime.dwHighDateTime << 32) | (u64)fd.ftLastWriteTime.dwLowDateTime;
        e->mtime_sec = (i64)(ticks / WIN32_FILETIME_TICKS_S) - WIN32_FILETIME_EPOCH_S;
        e->is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? 1 : 0;
        count++;
    } while (FindNextFileW(hf, &fd));

    FindClose(hf);
    return count;
}

i64 os_fs_mtime_sec(const char *path) {
    if (!path || !path[0]) return 0;
    wchar_t wpath[WIN32_PATH_CAP];
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    WIN32_FILE_ATTRIBUTE_DATA fad = {0};
    if (!GetFileAttributesExW(wpath, GetFileExInfoStandard, &fad)) {
        return 0;
    }
    if ((fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return 0;
    }
    u64 ticks = ((u64)fad.ftLastWriteTime.dwHighDateTime << 32) | (u64)fad.ftLastWriteTime.dwLowDateTime;
    return (i64)(ticks / WIN32_FILETIME_TICKS_S) - WIN32_FILETIME_EPOCH_S;
}

/* ============================================================================
 * WinHTTP Client (Persistent Keep-Alive Session, Gzip/Deflate, If-Modified-Since)
 * ============================================================================ */

static SRWLOCK   g_http_init_lock = SRWLOCK_INIT;
static HINTERNET g_winhttp_session = 0;

static HINTERNET winhttp_get_session(void) {
    AcquireSRWLockExclusive(&g_http_init_lock);
    if (!g_winhttp_session) {
        g_winhttp_session = WinHttpOpen(
            L"Mozilla/5.0 (Windows NT 10.0; Win64; x64)",
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (!g_winhttp_session) {
            g_winhttp_session = WinHttpOpen(
                L"Mozilla/5.0 (Windows NT 10.0; Win64; x64)",
                WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                WINHTTP_NO_PROXY_NAME,
                WINHTTP_NO_PROXY_BYPASS,
                0);
        }
        if (g_winhttp_session) {
            DWORD decomp = WINHTTP_DECOMPRESSION_FLAG_ALL;
            WinHttpSetOption(g_winhttp_session, WINHTTP_OPTION_DECOMPRESSION, &decomp, sizeof(decomp));
            DWORD http2 = WINHTTP_PROTOCOL_FLAG_HTTP2;
            WinHttpSetOption(g_winhttp_session, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2, sizeof(http2));
            DWORD max_conns = WINHTTP_MAX_CONNS_SRV;
            WinHttpSetOption(g_winhttp_session, WINHTTP_OPTION_MAX_CONNS_PER_SERVER, &max_conns, sizeof(max_conns));
            WinHttpSetOption(g_winhttp_session, WINHTTP_OPTION_MAX_CONNS_PER_1_0_SERVER, &max_conns, sizeof(max_conns));
            WinHttpSetTimeouts(g_winhttp_session, WINHTTP_RESOLVE_MS, WINHTTP_CONNECT_MS,
                               WINHTTP_SEND_MS, WINHTTP_RECV_MS);
        }
    }
    HINTERNET s = g_winhttp_session;
    ReleaseSRWLockExclusive(&g_http_init_lock);
    return s;
}

typedef struct {
    CRITICAL_SECTION   mu;
    CONDITION_VARIABLE work_cv;
    CONDITION_VARIABLE done_cv;
    CONDITION_VARIABLE batch_free_cv;
    HANDLE             threads[WINHTTP_BATCH_WORKERS];
    i32                thread_count;
    b32                inited;
    b32                stopping;
    b32                batch_busy;
    b32                batch_active;
    u64                batch_gen;
    i32                active_workers;
    OS_HttpBatchPullFn pull_fn;
    OS_HttpBatchDoneFn done_fn;
    void              *batch_ctx;
} WinHttpBatchPool;

static WinHttpBatchPool g_batch_pool = {0};

static void winhttp_batch_shutdown(void);

void win32_net_shutdown(void) {
    winhttp_batch_shutdown();
    AcquireSRWLockExclusive(&g_http_init_lock);
    if (g_winhttp_session) {
        WinHttpCloseHandle(g_winhttp_session);
        g_winhttp_session = 0;
    }
    ReleaseSRWLockExclusive(&g_http_init_lock);
}

void os_mem_trim(void) {
    HeapCompact(GetProcessHeap(), 0);
}

static b32 winhttp_open_req(HINTERNET sess, const wchar_t *verb, const char *url,
                            HINTERNET *out_conn, HINTERNET *out_req, char out_err[ERR_CAP]) {
    *out_conn = 0;
    *out_req = 0;
    if (!str_url_is_http(url)) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Unsupported URL scheme");
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wurl = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *host = arena_push(scratch.arena, wchar_t, WINHTTP_HOST_CAP);
    wchar_t *path = arena_push(scratch.arena, wchar_t, WINHTTP_PATH_CAP);
    win32_utf8_to_wide(url, cstr_len(url), wurl, WIN32_PATH_CAP);

    URL_COMPONENTSW uc = {0};
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = WINHTTP_HOST_CAP - 1;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = WINHTTP_PATH_CAP - 1;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc) ||
        (uc.nScheme != INTERNET_SCHEME_HTTPS && uc.nScheme != INTERNET_SCHEME_HTTP) ||
        uc.dwHostNameLength == 0) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid URL");
        scratch_end(scratch);
        return 0;
    }

    HINTERNET conn = WinHttpConnect(sess, host, uc.nPort, 0);
    if (!conn) {
        if (out_err) cstr_fmt(out_err, ERR_CAP, "WinHttpConnect failed (%u)", (u32)GetLastError());
        scratch_end(scratch);
        return 0;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(conn, verb, path[0] ? path : L"/",
                                       0, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    scratch_end(scratch);
    if (!req) {
        WinHttpCloseHandle(conn);
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "WinHttpOpenRequest failed");
        return 0;
    }

    b32 direct = os_gate_direct(url);
    DWORD rpol = direct ? WINHTTP_OPTION_REDIRECT_POLICY_NEVER : WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &rpol, sizeof(rpol)) && direct) {
        WinHttpCloseHandle(req);
        WinHttpCloseHandle(conn);
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Cannot disable redirects");
        return 0;
    }
    *out_conn = conn;
    *out_req = req;
    return 1;
}

static i32 winhttp_headers(HINTERNET req, OS_HttpPermit *p, i32 *out_status) {
    DWORD status = 0;
    DWORD size = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    *out_status = (i32)status;
    i32 retry = 0;
    wchar_t wide[WINHTTP_LM_WIDE_CAP];
    size = sizeof(wide);
    if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, L"Retry-After",
                            wide, &size, WINHTTP_NO_HEADER_INDEX)) {
        char value[WINHTTP_LM_WIDE_CAP];
        win32_wide_to_utf8(wide, (int)wstr_len(wide), value, sizeof(value));
        retry = os_http_retry_seconds(str_from_cstr(value));
    }
    os_gate_headers(p, *out_status, retry);
    return retry;
}

static b32 winhttp_begin_get(const char *url, HINTERNET *out_conn, HINTERNET *out_req, char out_err[ERR_CAP]) {
    if (!str_url_is_http(url)) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTP URL");
        return 0;
    }
    HINTERNET sess = winhttp_get_session();
    if (!sess) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "WinHttpOpen failed");
        return 0;
    }
    return winhttp_open_req(sess, L"GET", url, out_conn, out_req, out_err);
}

static b32 winhttp_valid_header_val(const char *s) {
    if (!s || !s[0]) return 0;
    for (const char *p = s; *p; ++p) {
        u8 ch = (u8)*p;
        if (ch < ASCII_SPACE || ch == ASCII_DEL) return 0;
    }
    return 1;
}

b32 os_http_get_sync(const char *url, const char *if_modified_since, isize max_bytes,
                     u8 **out_body, isize *out_len, i32 *out_status,
                     char out_lm[LM_CAP], char out_err[ERR_CAP]) {
    if (out_body) *out_body = 0;
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (out_lm) out_lm[0] = 0;
    if (out_err) out_err[0] = 0;

    if (!url || !url[0] || !out_body || !out_len || !out_status) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTP arguments");
        return 0;
    }
    if (!str_url_is_http(url)) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTP URL");
        return 0;
    }
    if (if_modified_since && if_modified_since[0] && !winhttp_valid_header_val(if_modified_since)) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTP header");
        return 0;
    }

    OS_HttpPermit p = {0};
    if (!os_gate_begin(&p, url, out_status)) {
        if (*out_status == OS_HTTP_DENIED && out_err) {
            cstr_copy_cstr(out_err, ERR_CAP, "Request blocked after repeated errors");
        }
        return 0;
    }

    HINTERNET conn = 0;
    HINTERNET req = 0;
    if (!winhttp_begin_get(url, &conn, &req, out_err)) {
        os_gate_finish(&p, 0, 0);
        return 0;
    }

    if (if_modified_since && if_modified_since[0]) {
        char ims_hdr[WINHTTP_IMS_HDR_CAP];
        cstr_fmt(ims_hdr, (isize)sizeof(ims_hdr), "If-Modified-Since: %s\r\n", if_modified_since);
        wchar_t wims[WINHTTP_IMS_HDR_CAP];
        win32_utf8_to_wide(ims_hdr, cstr_len(ims_hdr), wims, WINHTTP_IMS_HDR_CAP);
        WinHttpAddRequestHeaders(req, wims, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
    }

    b32 ok = 0;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, 0)) {
        winhttp_headers(req, &p, out_status);
        if (out_lm) {
            wchar_t wlm[WINHTTP_LM_WIDE_CAP] = {0};
            DWORD lm_sz = sizeof(wlm);
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_LAST_MODIFIED, WINHTTP_HEADER_NAME_BY_INDEX,
                                    wlm, &lm_sz, WINHTTP_NO_HEADER_INDEX)) {
                win32_wide_to_utf8(wlm, (int)wstr_len(wlm), out_lm, LM_CAP);
            }
        }

        u8 *buf = 0;
        isize len = 0;
        isize cap = 0;
        b32 oom = 0;
        b32 read_err = 0;
        DWORD read_err_code = 0;
        isize limit = max_bytes > 0 ? max_bytes : MB(WINHTTP_MAX_BODY_DEF_MB);
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) {
                read_err = 1;
                read_err_code = GetLastError();
                break;
            }
            if (avail == 0) break;
            if (len >= limit || (isize)avail > limit - len) {
                oom = 1;
                break;
            }
            isize need = len + (isize)avail + 1;
            if (need > cap) {
                isize ncap = cap > 0 ? cap * 2 : WINHTTP_BUF_INIT_CAP;
                while (ncap < need && ncap < limit + 1) ncap *= 2;
                if (ncap > limit + 1) ncap = limit + 1;
                u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap);
                if (!nb) {
                    oom = 1;
                    break;
                }
                buf = nb;
                cap = ncap;
            }
            DWORD got = 0;
            if (!WinHttpReadData(req, buf + len, avail, &got)) {
                read_err = 1;
                read_err_code = GetLastError();
                break;
            }
            if (got == 0) break;
            len += (isize)got;
        }
        if (oom) {
            os_mem_free(buf);
            if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Response exceeded size limit");
        } else if (read_err) {
            os_mem_free(buf);
            if (out_err) cstr_fmt(out_err, ERR_CAP, "HTTP read error (%u)", (u32)read_err_code);
        } else {
            if (buf) buf[len] = 0;
            *out_body = buf;
            *out_len = len;
            ok = 1;
        }
    } else {
        if (out_err) cstr_fmt(out_err, ERR_CAP, "HTTP error (%u)", (u32)GetLastError());
    }

    os_gate_finish(&p, *out_status, ok);
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    return ok;
}

b32 os_http_get_stream(const char *url, isize max_bytes,
                       OS_HttpStreamChunkFn on_chunk, void *ctx,
                       i32 *out_status, char out_err[ERR_CAP]) {
    if (out_status) *out_status = 0;
    if (out_err) out_err[0] = 0;
    if (!on_chunk || !str_url_is_http(url)) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTP stream arguments");
        return 0;
    }
    OS_HttpPermit p = {0};
    i32 local_status = 0;
    if (!out_status) out_status = &local_status;
    if (!os_gate_stream_begin(&p, url, out_status, on_chunk, ctx)) {
        if (*out_status == OS_HTTP_DENIED && out_err) cstr_copy_cstr(out_err, ERR_CAP, "Request blocked after repeated errors");
        return 0;
    }
    HINTERNET conn = 0;
    HINTERNET req = 0;
    if (!winhttp_begin_get(url, &conn, &req, out_err)) {
        os_gate_finish(&p, 0, 0);
        return 0;
    }
    b32 ok = 0;
    b32 canceled = 0;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, 0)) {
        i32 retry = winhttp_headers(req, &p, out_status);
        if (*out_status >= HTTP_BAD_REQUEST) {
            if (out_err && retry > 0) cstr_fmt(out_err, ERR_CAP, "HTTP %d retry-after=%d", *out_status, retry);
            else if (out_err) cstr_fmt(out_err, ERR_CAP, "HTTP %d", *out_status);
            goto finish;
        }

        isize content_len = -1;
        wchar_t wcl[WINHTTP_CL_WIDE_CAP] = {0};
        DWORD cl_sz = sizeof(wcl);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                                wcl, &cl_sz, WINHTTP_NO_HEADER_INDEX)) {
            char cl_u8[WINHTTP_CL_WIDE_CAP] = {0};
            win32_wide_to_utf8(wcl, (int)wstr_len(wcl), cl_u8, (isize)sizeof(cl_u8));
            i64 parsed = 0;
            if (str_parse_i64(str_trim(str_from_cstr(cl_u8)), &parsed) && parsed >= 0) {
                content_len = (isize)parsed;
            }
        }

        u8 *chunk_buf = (u8 *)os_mem_alloc(WINHTTP_STREAM_BUF_CAP);
        if (!chunk_buf) {
            if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Out of memory");
        } else if (!on_chunk(0, 0, content_len, ctx)) {
            canceled = 1;
            if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Aborted");
        } else {
            isize total = 0;
            isize limit = max_bytes > 0 ? max_bytes : MB(WINHTTP_MAX_BODY_DEF_MB);
            b32 failed = 0;
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(req, &avail)) {
                    if (out_err) cstr_fmt(out_err, ERR_CAP, "HTTP read error (%u)", (u32)GetLastError());
                    failed = 1;
                    break;
                }
                if (avail == 0) break;
                while (avail > 0) {
                    DWORD to_read = (avail > WINHTTP_STREAM_BUF_CAP) ? WINHTTP_STREAM_BUF_CAP : avail;
                    DWORD got = 0;
                    if (!WinHttpReadData(req, chunk_buf, to_read, &got)) {
                        if (out_err) cstr_fmt(out_err, ERR_CAP, "HTTP read error (%u)", (u32)GetLastError());
                        failed = 1;
                        break;
                    }
                    if (got == 0) {
                        avail = 0;
                        break;
                    }
                    if (total >= limit || (isize)got > limit - total) {
                        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Response exceeded size limit");
                        failed = 1;
                        break;
                    }
                    if (!on_chunk(chunk_buf, (isize)got, content_len, ctx)) {
                        canceled = failed = 1;
                        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Aborted");
                        break;
                    }
                    total += (isize)got;
                    avail -= got;
                }
                if (failed) break;
            }
            if (!failed) ok = 1;
        }
        os_mem_free(chunk_buf);
    } else {
        if (out_err) cstr_fmt(out_err, ERR_CAP, "HTTP error (%u)", (u32)GetLastError());
    }

finish:
    os_gate_finish(&p, canceled ? OS_HTTP_CANCELED : *out_status, ok);
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    return ok;
}
#include "platform/os_win32_range.h"
void os_http_preconnect(const char *origin_url) {
    if (os_gate_enabled() || !origin_url || !origin_url[0]) return;
    HINTERNET sess = winhttp_get_session();
    if (!sess) return;

    HINTERNET conn = 0;
    HINTERNET req = 0;
    if (!winhttp_open_req(sess, L"HEAD", origin_url, &conn, &req, 0)) return;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        WinHttpReceiveResponse(req, 0);
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
}

static void winhttp_batch_drain(OS_HttpBatchPullFn pull_fn, OS_HttpBatchDoneFn done_fn, void *ctx) {
    OS_HttpBatchReq req;
    while (pull_fn(&req, ctx)) {
        u8 *body = 0;
        isize len = 0;
        i32 status = 0;
        char lm[LM_CAP];
        char err[ERR_CAP];
        b32 ok = os_http_get_sync(req.url, 0, req.max_bytes, &body, &len, &status, lm, err);
        done_fn(req.user_id, ok, status, ok ? body : 0, ok ? len : 0, ctx);
        if (status == OS_HTTP_DEFERRED) break;
    }
}

static DWORD WINAPI winhttp_batch_worker(LPVOID param) {
    (void)param;
    u64 seen_gen = 0;
    for (;;) {
        EnterCriticalSection(&g_batch_pool.mu);
        while (!g_batch_pool.stopping && (!g_batch_pool.batch_active || seen_gen == g_batch_pool.batch_gen)) {
            SleepConditionVariableCS(&g_batch_pool.work_cv, &g_batch_pool.mu, INFINITE);
        }
        if (g_batch_pool.stopping) {
            LeaveCriticalSection(&g_batch_pool.mu);
            break;
        }
        seen_gen = g_batch_pool.batch_gen;
        OS_HttpBatchPullFn pull_fn = g_batch_pool.pull_fn;
        OS_HttpBatchDoneFn done_fn = g_batch_pool.done_fn;
        void *ctx = g_batch_pool.batch_ctx;
        g_batch_pool.active_workers++;
        LeaveCriticalSection(&g_batch_pool.mu);

        if (pull_fn && done_fn) {
            winhttp_batch_drain(pull_fn, done_fn, ctx);
        }

        EnterCriticalSection(&g_batch_pool.mu);
        g_batch_pool.active_workers--;
        if (g_batch_pool.active_workers == 0) {
            WakeConditionVariable(&g_batch_pool.done_cv);
        }
        LeaveCriticalSection(&g_batch_pool.mu);
    }
    os_scratch_release();
    return 0;
}

static void winhttp_batch_ensure_init(void) {
    AcquireSRWLockExclusive(&g_http_init_lock);
    if (!g_batch_pool.inited) {
        InitializeCriticalSection(&g_batch_pool.mu);
        InitializeConditionVariable(&g_batch_pool.work_cv);
        InitializeConditionVariable(&g_batch_pool.done_cv);
        InitializeConditionVariable(&g_batch_pool.batch_free_cv);
        g_batch_pool.stopping = 0;
        g_batch_pool.batch_busy = 0;
        g_batch_pool.batch_active = 0;
        g_batch_pool.batch_gen = 0;
        g_batch_pool.active_workers = 0;
        g_batch_pool.thread_count = 0;
        for (i32 i = 0; i < WINHTTP_BATCH_WORKERS; ++i) {
            HANDLE h = CreateThread(0, 0, winhttp_batch_worker, 0, 0, 0);
            if (h) g_batch_pool.threads[g_batch_pool.thread_count++] = h;
        }
        g_batch_pool.inited = 1;
    }
    ReleaseSRWLockExclusive(&g_http_init_lock);
}

static void winhttp_batch_shutdown(void) {
    AcquireSRWLockExclusive(&g_http_init_lock);
    b32 was_inited = g_batch_pool.inited;
    g_batch_pool.inited = 0;
    ReleaseSRWLockExclusive(&g_http_init_lock);
    if (!was_inited) return;

    EnterCriticalSection(&g_batch_pool.mu);
    g_batch_pool.stopping = 1;
    g_batch_pool.batch_active = 0;
    WakeAllConditionVariable(&g_batch_pool.work_cv);
    WakeAllConditionVariable(&g_batch_pool.batch_free_cv);
    LeaveCriticalSection(&g_batch_pool.mu);

    for (i32 i = 0; i < g_batch_pool.thread_count; ++i) {
        WaitForSingleObject(g_batch_pool.threads[i], INFINITE);
        CloseHandle(g_batch_pool.threads[i]);
        g_batch_pool.threads[i] = 0;
    }
    g_batch_pool.thread_count = 0;
    DeleteCriticalSection(&g_batch_pool.mu);
}

void os_http_get_batch(OS_HttpBatchPullFn pull_fn, OS_HttpBatchDoneFn done_fn, void *ctx) {
    if (!pull_fn || !done_fn) return;
    (void)winhttp_get_session();
    winhttp_batch_ensure_init();
    if (g_batch_pool.thread_count <= 0) {
        winhttp_batch_drain(pull_fn, done_fn, ctx);
        return;
    }

    EnterCriticalSection(&g_batch_pool.mu);
    while (g_batch_pool.batch_busy && !g_batch_pool.stopping) {
        SleepConditionVariableCS(&g_batch_pool.batch_free_cv, &g_batch_pool.mu, INFINITE);
    }
    if (g_batch_pool.stopping) {
        LeaveCriticalSection(&g_batch_pool.mu);
        return;
    }
    g_batch_pool.batch_busy = 1;
    g_batch_pool.pull_fn = pull_fn;
    g_batch_pool.done_fn = done_fn;
    g_batch_pool.batch_ctx = ctx;
    g_batch_pool.batch_active = 1;
    g_batch_pool.batch_gen++;
    WakeAllConditionVariable(&g_batch_pool.work_cv);
    LeaveCriticalSection(&g_batch_pool.mu);

    winhttp_batch_drain(pull_fn, done_fn, ctx);

    EnterCriticalSection(&g_batch_pool.mu);
    g_batch_pool.batch_active = 0;
    while (g_batch_pool.active_workers > 0) {
        SleepConditionVariableCS(&g_batch_pool.done_cv, &g_batch_pool.mu, INFINITE);
    }
    g_batch_pool.pull_fn = 0;
    g_batch_pool.done_fn = 0;
    g_batch_pool.batch_ctx = 0;
    g_batch_pool.batch_busy = 0;
    WakeConditionVariable(&g_batch_pool.batch_free_cv);
    LeaveCriticalSection(&g_batch_pool.mu);
}

void os_http_batch_wake(void) {
    AcquireSRWLockShared(&g_http_init_lock);
    if (g_batch_pool.inited) {
        EnterCriticalSection(&g_batch_pool.mu);
        if (g_batch_pool.batch_active) {
            g_batch_pool.batch_gen++;
            WakeAllConditionVariable(&g_batch_pool.work_cv);
        }
        LeaveCriticalSection(&g_batch_pool.mu);
    }
    ReleaseSRWLockShared(&g_http_init_lock);
}

#include "os_win32_fs.h"
