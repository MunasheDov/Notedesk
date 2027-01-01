/*
 * Windows (Win64) Platform: CRT-Free Crash Handler (SEH + RtlVirtualUnwind stacktrace),
 * Native Win32 Crash/Fatal Dialog (Copy to Clipboard + Open in File System + scrollable trace),
 * Rich FS Stat & File-ID Rename Lookup.
 * Pure C11, zero CRT / zero msvcrt.dll, -Wstack-usage=4096 safe.
 */

#include "platform/os_win32_internal.h"
#include <shellapi.h>

enum {
    WC_MAX_FRAMES       = 48,
    WC_REPORT_CAP       = 16384,
    WC_CTX_CAP          = 256,
    WC_NAME_CAP         = 64,
    WC_HEX_DIGITS       = 16,
    WC_DEC_CAP          = 32,
    WC_SCAN_MAX_ENTRIES = 4096,
    WC_STACK_GUARANTEE  = 32768,
    WC_ARG_FLAG_LEN     = 15,

    /* Native Win32 Crash Dialog geometry & control IDs */
    WC_DLG_W            = 720,
    WC_DLG_H            = 500,
    WC_DLG_PAD          = 14,
    WC_DLG_SUM_H        = 40,
    WC_DLG_BTN_H        = 30,
    WC_DLG_BTN_COPY_W   = 155,
    WC_DLG_BTN_OPEN_W   = 175,
    WC_DLG_BTN_CLOSE_W  = 95,
    WC_DLG_BTN_GAP      = 10,
    WC_ID_EDIT          = 1001,
    WC_ID_COPY          = 1002,
    WC_ID_OPEN          = 1003,
    WC_ID_CLOSE         = 1004,
    WC_DEC_BASE         = 10,
    WC_NIB_BITS         = 4,
    WC_NIB_MASK         = 0xFu,
    WC_FT_NS_SCALE      = 100,
    WC_U32_SHIFT        = 32,
    WC_MMAP_COPY_MAX    = 64 * 1024 * 1024,
    WC_READ_CHUNK_MAX   = 4 * 1024 * 1024,
    WC_PAGE_STEP        = 4096,
};

b32 os_fs_mmap_ro(const char *path, OS_FileMap *out) {
    if (!path || !path[0] || !out) {
        win32_fs_set_err(OS_FS_NOT_FOUND);
        return 0;
    }
    mem_zero(out, sizeof(*out));
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    DWORD attr = GetFileAttributesW(wpath);
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        scratch_end(scratch);
        win32_fs_set_err(OS_FS_IS_DIR);
        return 0;
    }
    HANDLE hf = CreateFileW(wpath, GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    DWORD gle = (hf == INVALID_HANDLE_VALUE) ? GetLastError() : ERROR_SUCCESS;
    scratch_end(scratch);
    if (hf == INVALID_HANDLE_VALUE) {
        win32_fs_set_gle(gle);
        return 0;
    }
    LARGE_INTEGER fsz = {0};
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart < 0) {
        win32_fs_set_gle(GetLastError());
        CloseHandle(hf);
        return 0;
    }
    if (fsz.QuadPart == 0) {
        CloseHandle(hf);
        out->data = 0;
        out->size = 0;
        out->mapped = 0;
        win32_fs_set_err(OS_FS_OK);
        return 1;
    }
    if (fsz.QuadPart <= (LONGLONG)WC_MMAP_COPY_MAX) {
        isize total = (isize)fsz.QuadPart;
        u8 *buf = (u8 *)os_mem_alloc((usize)total);
        if (buf) {
            isize off = 0;
            b32 rok = 1;
            while (off < total) {
                DWORD want = (DWORD)isize_min(total - off, (isize)WC_READ_CHUNK_MAX);
                DWORD got = 0;
                if (!ReadFile(hf, buf + off, want, &got, 0)) {
                    win32_fs_set_gle(GetLastError());
                    rok = 0;
                    break;
                }
                if (got == 0) break;
                off += (isize)got;
            }
            CloseHandle(hf);
            if (rok) {
                out->data = buf;
                out->size = (i64)off;
                out->mapped = 0;
                win32_fs_set_err(OS_FS_OK);
                return 1;
            }
            os_mem_free(buf);
            return 0;
        }
    }
    HANDLE hmap = CreateFileMappingW(hf, 0, PAGE_READONLY, 0, 0, 0);
    if (!hmap) {
        win32_fs_set_gle(GetLastError());
        CloseHandle(hf);
        return 0;
    }
    const void *view = MapViewOfFile(hmap, FILE_MAP_READ, 0, 0, 0);
    if (!view) {
        win32_fs_set_gle(GetLastError());
        CloseHandle(hmap);
        CloseHandle(hf);
        return 0;
    }
    out->data = (const u8 *)view;
    out->size = (i64)fsz.QuadPart;
    out->h1 = (void *)hf;
    out->h2 = (void *)hmap;
    out->mapped = 1;
    win32_fs_set_err(OS_FS_OK);
    return 1;
}

void os_fs_munmap(OS_FileMap *m) {
    if (!m) return;
    if (m->mapped && m->data) UnmapViewOfFile(m->data);
    else if (!m->mapped && m->data) os_mem_free((void *)(uptr)m->data);
    if (m->h2) CloseHandle((HANDLE)m->h2);
    if (m->h1) CloseHandle((HANDLE)m->h1);
    mem_zero(m, sizeof(*m));
}

void os_fs_mmap_prefetch(const OS_FileMap *m, i64 offset, i64 len) {
    if (!m || !m->mapped || !m->data || m->size <= 0 || len <= 0) return;
    if (offset < 0) offset = 0;
    if (offset >= m->size) return;
    if (offset + len > m->size) len = m->size - offset;
    volatile u8 sink = 0;
    for (i64 p = offset; p < offset + len; p += (i64)WC_PAGE_STEP) {
        sink ^= m->data[p];
    }
    sink ^= m->data[offset + len - 1];
    (void)sink;
}

/* ---- Thread-Local Filesystem Error & Rich Stat (CRT-free Win32 TLS) ---- */

static volatile LONG g_win_fs_tls_init = 0;
static DWORD         g_win_fs_tls_slot = TLS_OUT_OF_INDEXES;

static DWORD win32_fs_tls(void) {
    DWORD s = g_win_fs_tls_slot;
    if (s == TLS_OUT_OF_INDEXES && InterlockedCompareExchange(&g_win_fs_tls_init, 1, 0) == 0) {
        s = TlsAlloc();
        g_win_fs_tls_slot = s;
    }
    return g_win_fs_tls_slot;
}

void win32_fs_set_err(OS_FsErr err) {
    DWORD s = win32_fs_tls();
    if (s != TLS_OUT_OF_INDEXES) TlsSetValue(s, (LPVOID)(uptr)err);
}

void win32_fs_set_gle(DWORD gle) {
    OS_FsErr err = OS_FS_IO_ERROR;
    switch (gle) {
        case ERROR_SUCCESS:            err = OS_FS_OK; break;
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:     err = OS_FS_NOT_FOUND; break;
        case ERROR_ACCESS_DENIED:      err = OS_FS_ACCESS_DENIED; break;
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
        case ERROR_USER_MAPPED_FILE:   err = OS_FS_SHARING_VIOLATION; break;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:   err = OS_FS_DISK_FULL; break;
        case ERROR_WRITE_PROTECT:      err = OS_FS_READONLY; break;
        case ERROR_FILENAME_EXCED_RANGE:
            err = OS_FS_NAME_TOO_LONG;
            break;
        default:                       err = OS_FS_IO_ERROR; break;
    }
    win32_fs_set_err(err);
}

OS_FsErr os_fs_last_error(void) {
    DWORD s = g_win_fs_tls_slot;
    return (s != TLS_OUT_OF_INDEXES) ? (OS_FsErr)(uptr)TlsGetValue(s) : OS_FS_OK;
}

b32 os_fs_stat_ex(const char *path, OS_FileInfo *out) {
    if (out) mem_zero(out, sizeof(*out));
    if (!path || !path[0] || !out) {
        win32_fs_set_err(OS_FS_NOT_FOUND);
        return 0;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);

    HANDLE hf = CreateFileW(wpath, 0,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, 0);
    if (hf == INVALID_HANDLE_VALUE) {
        DWORD gle = GetLastError();
        WIN32_FILE_ATTRIBUTE_DATA fad = {0};
        b32 ok_attr = GetFileAttributesExW(wpath, GetFileExInfoStandard, &fad) ? 1 : 0;
        scratch_end(sc);
        if (!ok_attr) {
            win32_fs_set_gle(gle);
            return 0;
        }
        out->is_dir = (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
        out->is_symlink = (fad.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 1 : 0;
        out->is_readonly = (fad.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 1 : 0;
        out->is_regular = !out->is_dir;
        u64 fsz = ((u64)fad.nFileSizeHigh << WC_U32_SHIFT) | (u64)fad.nFileSizeLow;
        out->size = out->is_dir ? 0 : (i64)fsz;
        u64 ticks = ((u64)fad.ftLastWriteTime.dwHighDateTime << WC_U32_SHIFT) | (u64)fad.ftLastWriteTime.dwLowDateTime;
        out->mtime_sec = (i64)(ticks / WIN32_FILETIME_TICKS_S) - WIN32_FILETIME_EPOCH_S;
        out->mtime_nsec = (i32)((ticks % WIN32_FILETIME_TICKS_S) * (u64)WC_FT_NS_SCALE);
        win32_fs_set_err(OS_FS_OK);
        return 1;
    }
    scratch_end(sc);

    BY_HANDLE_FILE_INFORMATION fi = {0};
    b32 ok = GetFileInformationByHandle(hf, &fi) ? 1 : 0;
    DWORD gle = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(hf);
    if (!ok) {
        win32_fs_set_gle(gle);
        return 0;
    }
    out->is_dir = (fi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
    out->is_symlink = (fi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 1 : 0;
    out->is_readonly = (fi.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 1 : 0;
    out->is_regular = !out->is_dir;
    u64 fsz = ((u64)fi.nFileSizeHigh << WC_U32_SHIFT) | (u64)fi.nFileSizeLow;
    out->size = out->is_dir ? 0 : (i64)fsz;
    u64 ticks = ((u64)fi.ftLastWriteTime.dwHighDateTime << WC_U32_SHIFT) | (u64)fi.ftLastWriteTime.dwLowDateTime;
    out->mtime_sec = (i64)(ticks / WIN32_FILETIME_TICKS_S) - WIN32_FILETIME_EPOCH_S;
    out->mtime_nsec = (i32)((ticks % WIN32_FILETIME_TICKS_S) * (u64)WC_FT_NS_SCALE);
    out->dev_id = (u64)fi.dwVolumeSerialNumber;
    out->file_id = ((u64)fi.nFileIndexHigh << WC_U32_SHIFT) | (u64)fi.nFileIndexLow;
    win32_fs_set_err(OS_FS_OK);
    return 1;
}

static b32 wc_scan_dir_for_id(const char *dir_path, u64 dev_id, u64 file_id,
                              char *out_path, isize out_cap) {
    ArenaTemp sc = scratch_begin(0, 0);
    wchar_t *wpat = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wdir = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    char *cand = arena_push(sc.arena, char, PATH_CAP);
    win32_utf8_to_wide(dir_path, cstr_len(dir_path), wdir, WIN32_PATH_CAP);
    isize wl = wstr_len(wdir);
    while (wl > 1 && (wdir[wl - 1] == L'\\' || wdir[wl - 1] == L'/')) wdir[--wl] = 0;
    wstr_copy(wpat, WIN32_PATH_CAP, wdir);
    wstr_append(wpat, WIN32_PATH_CAP, L"\\*");

    WIN32_FIND_DATAW *fd = arena_new(sc.arena, WIN32_FIND_DATAW);
    HANDLE hfind = FindFirstFileW(wpat, fd);
    b32 found = 0;
    if (hfind != INVALID_HANDLE_VALUE) {
        for (i32 scanned = 0; scanned < WC_SCAN_MAX_ENTRIES; ++scanned) {
            if ((fd->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                wchar_t *wfull = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
                wstr_copy(wfull, WIN32_PATH_CAP, wdir);
                wstr_append(wfull, WIN32_PATH_CAP, L"\\");
                wstr_append(wfull, WIN32_PATH_CAP, fd->cFileName);
                win32_wide_to_utf8(wfull, -1, cand, (int)PATH_CAP);
                OS_FileInfo info = {0};
                if (os_fs_stat_ex(cand, &info) && info.dev_id == dev_id && info.file_id == file_id) {
                    cstr_copy_cstr(out_path, out_cap, cand);
                    found = 1;
                    break;
                }
            }
            if (!FindNextFileW(hfind, fd)) break;
        }
        FindClose(hfind);
    }
    scratch_end(sc);
    return found;
}

b32 os_fs_find_by_id(const char *dir_path, u64 dev_id, u64 file_id,
                     char *out_path, isize out_cap) {
    if (!dir_path || !dir_path[0] || file_id == 0 || !out_path || out_cap <= 1) return 0;
    out_path[0] = 0;
    if (wc_scan_dir_for_id(dir_path, dev_id, file_id, out_path, out_cap)) return 1;
    const char *sep = cstr_find_last_char(dir_path, '\\');
    const char *sep2 = cstr_find_last_char(dir_path, '/');
    if (sep2 > sep) sep = sep2;
    if (sep && sep > dir_path) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *pdir = arena_push(sc.arena, char, PATH_CAP);
        isize plen = isize_min((isize)(sep - dir_path), PATH_CAP - 1);
        mem_copy(pdir, dir_path, (usize)plen);
        pdir[plen] = 0;
        b32 ok = wc_scan_dir_for_id(pdir, dev_id, file_id, out_path, out_cap);
        scratch_end(sc);
        return ok;
    }
    return 0;
}

/* ---- Reveal File in Explorer ---- */

void os_reveal_in_file_manager(const char *file_path) {
    if (!file_path || !file_path[0]) return;
    ArenaTemp sc = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *warg = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP + WC_NAME_CAP);
    win32_utf8_to_wide(file_path, cstr_len(file_path), wpath, WIN32_PATH_CAP);
    for (wchar_t *p = wpath; *p; ++p) {
        if (*p == L'/') *p = L'\\';
    }
    wstr_copy(warg, WIN32_PATH_CAP + WC_NAME_CAP, L"/select,\"");
    wstr_append(warg, WIN32_PATH_CAP + WC_NAME_CAP, wpath);
    wstr_append(warg, WIN32_PATH_CAP + WC_NAME_CAP, L"\"");
    ShellExecuteW(0, L"open", L"explorer.exe", warg, 0, SW_SHOWNORMAL);
    scratch_end(sc);
}

/* ---- CRT-Free Crash Handler & Stack Unwinder ---- */

static char    g_wc_app_name[WC_NAME_CAP] = "Application";
static char    g_wc_app_ver[WC_NAME_CAP]  = "unknown";
static char    g_wc_crash_dir[PATH_CAP];
static wchar_t g_wc_exe_w[WIN32_PATH_CAP];
static char    g_wc_context[WC_CTX_CAP];
static char    g_wc_report[WC_REPORT_CAP];
static char    g_wc_report_path[PATH_CAP];
static wchar_t g_wc_report_w[WIN32_PATH_CAP];
static wchar_t g_wc_cmd_w[WIN32_PATH_CAP * 2];
static wchar_t g_wc_mod_w[WIN32_PATH_CAP];
static char    g_wc_mod_u8[PATH_CAP];
static CONTEXT g_wc_ctx;
static volatile LONG g_wc_in_crash = 0;

typedef struct {
    char *buf;
    isize len;
    isize cap;
} WcBuf;

static void wc_put_str(WcBuf *b, const char *s) {
    if (!s) return;
    while (*s && b->len + 1 < b->cap) {
        b->buf[b->len++] = *s++;
    }
    b->buf[b->len] = 0;
}

static void wc_put_u64_dec(WcBuf *b, u64 v) {
    char tmp[WC_DEC_CAP];
    isize n = 0;
    if (v == 0) {
        tmp[n++] = '0';
    } else {
        while (v > 0 && n < WC_DEC_CAP) {
            tmp[n++] = (char)('0' + (v % (u64)WC_DEC_BASE));
            v /= (u64)WC_DEC_BASE;
        }
    }
    while (n > 0 && b->len + 1 < b->cap) {
        b->buf[b->len++] = tmp[--n];
    }
    b->buf[b->len] = 0;
}

static void wc_put_u64_hex(WcBuf *b, u64 v) {
    static const char kHex[] = "0123456789abcdef";
    wc_put_str(b, "0x");
    b32 started = 0;
    for (i32 sh = (WC_HEX_DIGITS - 1) * WC_NIB_BITS; sh >= 0; sh -= WC_NIB_BITS) {
        u32 nib = (u32)((v >> (u32)sh) & (u32)WC_NIB_MASK);
        if (nib != 0 || started || sh == 0) {
            started = 1;
            if (b->len + 1 < b->cap) b->buf[b->len++] = kHex[nib];
        }
    }
    b->buf[b->len] = 0;
}

static const char *wc_exc_name(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:     return "EXCEPTION_ACCESS_VIOLATION";
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
        case EXCEPTION_DATATYPE_MISALIGNMENT:return "EXCEPTION_DATATYPE_MISALIGNMENT";
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:   return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
        case EXCEPTION_ILLEGAL_INSTRUCTION:  return "EXCEPTION_ILLEGAL_INSTRUCTION";
        case EXCEPTION_IN_PAGE_ERROR:        return "EXCEPTION_IN_PAGE_ERROR";
        case EXCEPTION_INT_DIVIDE_BY_ZERO:   return "EXCEPTION_INT_DIVIDE_BY_ZERO";
        case EXCEPTION_STACK_OVERFLOW:       return "EXCEPTION_STACK_OVERFLOW";
        default:                             return "Unhandled Win32 Exception";
    }
}

static void wc_format_frame(WcBuf *b, i32 idx, u64 rip) {
    wc_put_str(b, "  #");
    wc_put_u64_dec(b, (u64)idx);
    wc_put_str(b, "  ");
    wc_put_u64_hex(b, rip);
    HMODULE hm = 0;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)(uptr)rip, &hm) && hm) {
        DWORD n = GetModuleFileNameW(hm, g_wc_mod_w, WIN32_PATH_CAP);
        if (n > 0) {
            win32_wide_to_utf8(g_wc_mod_w, (int)n, g_wc_mod_u8, (int)sizeof(g_wc_mod_u8));
            wc_put_str(b, "  ");
            wc_put_str(b, g_wc_mod_u8);
            wc_put_str(b, " (+");
            wc_put_u64_hex(b, rip - (u64)(uptr)hm);
            wc_put_str(b, ")");
        }
    }
    wc_put_str(b, "\n");
}

static LONG WINAPI win32_crash_filter(EXCEPTION_POINTERS *ep) {
    if (InterlockedExchange(&g_wc_in_crash, 1) != 0) ExitProcess(1);

    WcBuf b = { g_wc_report, 0, (isize)sizeof(g_wc_report) };
    g_wc_report[0] = 0;
    DWORD code = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0;
    u64 addr = (ep && ep->ExceptionRecord) ? (u64)(uptr)ep->ExceptionRecord->ExceptionAddress : 0;

    wc_put_str(&b, g_wc_app_name);
    wc_put_str(&b, " Crash Report\r\n========================================\r\n");
    wc_put_str(&b, "Version:   ");
    wc_put_str(&b, g_wc_app_ver);
    wc_put_str(&b, "\r\nPlatform:  Windows x64\r\nPID:       ");
    wc_put_u64_dec(&b, (u64)GetCurrentProcessId());
    wc_put_str(&b, "\r\nException: ");
    wc_put_str(&b, wc_exc_name(code));
    wc_put_str(&b, " (");
    wc_put_u64_hex(&b, (u64)code);
    wc_put_str(&b, ")\r\nAddress:   ");
    wc_put_u64_hex(&b, addr);
    wc_put_str(&b, "\r\n");
    if (g_wc_context[0]) {
        wc_put_str(&b, "Context:   ");
        wc_put_str(&b, g_wc_context);
        wc_put_str(&b, "\r\n");
    }

    if (ep && ep->ContextRecord) {
        g_wc_ctx = *ep->ContextRecord;
        wc_put_str(&b, "Registers: RIP=");
        wc_put_u64_hex(&b, (u64)g_wc_ctx.Rip);
        wc_put_str(&b, "  RSP=");
        wc_put_u64_hex(&b, (u64)g_wc_ctx.Rsp);
        wc_put_str(&b, "  RBP=");
        wc_put_u64_hex(&b, (u64)g_wc_ctx.Rbp);
        wc_put_str(&b, "\r\n\r\nStacktrace:\r\n");
        for (i32 f = 0; f < WC_MAX_FRAMES && g_wc_ctx.Rip != 0; ++f) {
            wc_format_frame(&b, f, (u64)g_wc_ctx.Rip);
            DWORD64 img_base = 0;
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(g_wc_ctx.Rip, &img_base, 0);
            if (!rf) {
                g_wc_ctx.Rip = *(DWORD64 *)(uptr)g_wc_ctx.Rsp;
                g_wc_ctx.Rsp += sizeof(DWORD64);
            } else {
                PVOID hdata = 0;
                DWORD64 estab = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, img_base, g_wc_ctx.Rip, rf, &g_wc_ctx, &hdata, &estab, 0);
            }
        }
    }

    FILETIME ft = {0};
    GetSystemTimeAsFileTime(&ft);
    u64 ticks = ((u64)ft.dwHighDateTime << WC_U32_SHIFT) | (u64)ft.dwLowDateTime;
    u64 unix_s = (ticks / WIN32_FILETIME_TICKS_S > (u64)WIN32_FILETIME_EPOCH_S)
                     ? (ticks / WIN32_FILETIME_TICKS_S - (u64)WIN32_FILETIME_EPOCH_S) : 0;

    WcBuf pb = { g_wc_report_path, 0, (isize)sizeof(g_wc_report_path) };
    wc_put_str(&pb, g_wc_crash_dir[0] ? g_wc_crash_dir : ".");
    wc_put_str(&pb, "\\crash_");
    wc_put_u64_dec(&pb, unix_s);
    wc_put_str(&pb, "_");
    wc_put_u64_dec(&pb, (u64)GetCurrentProcessId());
    wc_put_str(&pb, ".txt");

    win32_utf8_to_wide(g_wc_report_path, pb.len, g_wc_report_w, WIN32_PATH_CAP);
    HANDLE hf = CreateFileW(g_wc_report_w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    b32 wrote = 0;
    if (hf != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(hf, g_wc_report, (DWORD)b.len, &wr, 0);
        CloseHandle(hf);
        wrote = 1;
    }

    if (wrote && g_wc_exe_w[0]) {
        wstr_copy(g_wc_cmd_w, WIN32_PATH_CAP * 2, L"\"");
        wstr_append(g_wc_cmd_w, WIN32_PATH_CAP * 2, g_wc_exe_w);
        wstr_append(g_wc_cmd_w, WIN32_PATH_CAP * 2, L"\" --crash-report=\"");
        wstr_append(g_wc_cmd_w, WIN32_PATH_CAP * 2, g_wc_report_w);
        wstr_append(g_wc_cmd_w, WIN32_PATH_CAP * 2, L"\"");
        STARTUPINFOW si = {0};
        si.cb = (DWORD)sizeof(si);
        PROCESS_INFORMATION pi = {0};
        if (CreateProcessW(g_wc_exe_w, g_wc_cmd_w, 0, 0, FALSE, 0, 0, 0, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            ExitProcess(1);
        }
    }

    os_show_fatal_dialog("Application Crashed", "The application exited unexpectedly.", g_wc_report,
                         wrote ? g_wc_report_path : 0);
    ExitProcess(1);
    return EXCEPTION_EXECUTE_HANDLER;
}

void os_crash_init(const char *app_name, const char *version, const char *crash_dir) {
    if (app_name && app_name[0]) cstr_copy_cstr(g_wc_app_name, (isize)sizeof(g_wc_app_name), app_name);
    if (version && version[0]) cstr_copy_cstr(g_wc_app_ver, (isize)sizeof(g_wc_app_ver), version);
    if (crash_dir && crash_dir[0]) {
        cstr_copy_cstr(g_wc_crash_dir, (isize)sizeof(g_wc_crash_dir), crash_dir);
        os_fs_mkdir_p(g_wc_crash_dir);
    }
    GetModuleFileNameW(0, g_wc_exe_w, WIN32_PATH_CAP);
    ULONG guar = WC_STACK_GUARANTEE;
    SetThreadStackGuarantee(&guar);
    SetUnhandledExceptionFilter(win32_crash_filter);
}

void os_crash_set_context(const char *context_utf8) {
    if (!context_utf8) {
        g_wc_context[0] = 0;
        return;
    }
    cstr_copy_cstr(g_wc_context, (isize)sizeof(g_wc_context), context_utf8);
}

/* ---- Native Win32 Modal Crash / Fatal Dialog ---- */

typedef struct {
    const char *details;
    const char *log_path;
    HWND        btn_copy;
    b32         done;
} WcDlgState;

static WcDlgState *g_wc_dlg = 0;

static void wc_copy_utf8_clipboard(HWND hwnd, const char *utf8) {
    if (!utf8 || !utf8[0]) return;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, 0, 0);
    if (wlen <= 0) return;
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (usize)wlen * sizeof(wchar_t));
    if (!hg) return;
    wchar_t *dst = (wchar_t *)GlobalLock(hg);
    if (!dst) {
        GlobalFree(hg);
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, dst, wlen);
    GlobalUnlock(hg);
    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        SetClipboardData(CF_UNICODETEXT, hg);
        CloseClipboard();
    } else {
        GlobalFree(hg);
    }
}

static LRESULT CALLBACK wc_dlg_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND && g_wc_dlg) {
        WORD id = LOWORD(wp);
        if (id == WC_ID_COPY) {
            wc_copy_utf8_clipboard(hwnd, g_wc_dlg->details);
            if (g_wc_dlg->btn_copy) SetWindowTextW(g_wc_dlg->btn_copy, L"Copied!");
            return 0;
        }
        if (id == WC_ID_OPEN && g_wc_dlg->log_path && g_wc_dlg->log_path[0]) {
            os_reveal_in_file_manager(g_wc_dlg->log_path);
            return 0;
        }
        if (id == WC_ID_CLOSE) {
            g_wc_dlg->done = 1;
            DestroyWindow(hwnd);
            return 0;
        }
    } else if (msg == WM_CLOSE || msg == WM_DESTROY) {
        if (g_wc_dlg) g_wc_dlg->done = 1;
        if (msg == WM_CLOSE) DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void os_show_fatal_dialog(const char *title, const char *summary,
                          const char *details, const char *log_path) {
    const char *ttl = (title && title[0]) ? title : "Fatal Error";
    const char *sum = (summary && summary[0]) ? summary : "An unexpected error occurred.";
    const char *det = (details && details[0]) ? details : "";
    const char *lpath = (log_path && log_path[0]) ? log_path : "";

    HINSTANCE hi = GetModuleHandleW(0);
    WNDCLASSEXW wc = {0};
    wc.cbSize = (UINT)sizeof(wc);
    wc.lpfnWndProc = wc_dlg_proc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursorW(0, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(uptr)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"BaseFatalCrashDlg";
    RegisterClassExW(&wc);

    ArenaTemp sc = scratch_begin(0, 0);
    wchar_t *wttl = arena_push(sc.arena, wchar_t, WC_CTX_CAP);
    wchar_t *wsum = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(ttl, cstr_len(ttl), wttl, WC_CTX_CAP);
    win32_utf8_to_wide(sum, cstr_len(sum), wsum, WIN32_PATH_CAP);

    int sx = (GetSystemMetrics(SM_CXSCREEN) - WC_DLG_W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - WC_DLG_H) / 2;
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName, wttl,
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                sx, sy, WC_DLG_W, WC_DLG_H, 0, 0, hi, 0);
    if (!hwnd) {
        MessageBoxW(0, wsum, wttl, MB_OK | MB_ICONERROR);
        scratch_end(sc);
        return;
    }

    RECT rc = {0};
    GetClientRect(hwnd, &rc);
    int cw = rc.right - rc.left;
    int ch = rc.bottom - rc.top;
    HFONT ui_f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HFONT mono_f = (HFONT)GetStockObject(ANSI_FIXED_FONT);

    HWND hsum = CreateWindowExW(0, L"STATIC", wsum, WS_CHILD | WS_VISIBLE,
                                WC_DLG_PAD, WC_DLG_PAD, cw - WC_DLG_PAD * 2, WC_DLG_SUM_H,
                                hwnd, 0, hi, 0);
    SendMessageW(hsum, WM_SETFONT, (WPARAM)ui_f, TRUE);

    int edit_y = WC_DLG_PAD + WC_DLG_SUM_H + WC_DLG_PAD / 2;
    int edit_h = i32_max(WC_DLG_BTN_H, ch - edit_y - WC_DLG_BTN_H - WC_DLG_PAD * 2);
    HWND hedit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                 WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                                 ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
                                 WC_DLG_PAD, edit_y, cw - WC_DLG_PAD * 2, edit_h,
                                 hwnd, (HMENU)(uptr)WC_ID_EDIT, hi, 0);
    SendMessageW(hedit, WM_SETFONT, (WPARAM)mono_f, TRUE);

    int wlen = MultiByteToWideChar(CP_UTF8, 0, det, -1, 0, 0);
    if (wlen > 0) {
        wchar_t *wdet = (wchar_t *)os_mem_alloc((usize)wlen * sizeof(wchar_t));
        if (wdet) {
            MultiByteToWideChar(CP_UTF8, 0, det, -1, wdet, wlen);
            SetWindowTextW(hedit, wdet);
            os_mem_free(wdet);
        }
    }

    int by = ch - WC_DLG_PAD - WC_DLG_BTN_H;
    HWND hcopy = CreateWindowExW(0, L"BUTTON", L"Copy to Clipboard", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                 WC_DLG_PAD, by, WC_DLG_BTN_COPY_W, WC_DLG_BTN_H,
                                 hwnd, (HMENU)(uptr)WC_ID_COPY, hi, 0);
    SendMessageW(hcopy, WM_SETFONT, (WPARAM)ui_f, TRUE);

    if (lpath[0]) {
        HWND hopen = CreateWindowExW(0, L"BUTTON", L"Open in File System", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                     WC_DLG_PAD + WC_DLG_BTN_COPY_W + WC_DLG_BTN_GAP, by,
                                     WC_DLG_BTN_OPEN_W, WC_DLG_BTN_H,
                                     hwnd, (HMENU)(uptr)WC_ID_OPEN, hi, 0);
        SendMessageW(hopen, WM_SETFONT, (WPARAM)ui_f, TRUE);
    }

    HWND hcls = CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                cw - WC_DLG_PAD - WC_DLG_BTN_CLOSE_W, by, WC_DLG_BTN_CLOSE_W, WC_DLG_BTN_H,
                                hwnd, (HMENU)(uptr)WC_ID_CLOSE, hi, 0);
    SendMessageW(hcls, WM_SETFONT, (WPARAM)ui_f, TRUE);

    WcDlgState st = { det, lpath, hcopy, 0 };
    g_wc_dlg = &st;
    MSG msg;
    while (!st.done && GetMessageW(&msg, 0, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_wc_dlg = 0;
    scratch_end(sc);
}

b32 os_crash_maybe_run_viewer(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (!argv[i]) continue;
        Str a = str_from_cstr(argv[i]);
        if (str_starts_with(a, STR("--crash-report="))) {
            const char *path = argv[i] + WC_ARG_FLAG_LEN;
            u8 *data = 0;
            isize len = 0;
            if (!os_fs_read_file(path, WC_REPORT_CAP, &data, &len) || !data) {
                os_show_fatal_dialog("Crash Report", "Crash report file could not be read.", path, path);
                return 1;
            }
            ArenaTemp sc = scratch_begin(0, 0);
            char *summary = arena_push(sc.arena, char, PATH_CAP);
            cstr_fmt(summary, PATH_CAP, "Application exited unexpectedly. Report saved to: %s", path);
            os_show_fatal_dialog("Application Crashed", summary, (const char *)data, path);
            scratch_end(sc);
            os_mem_free(data);
            return 1;
        }
    }
    return 0;
}
