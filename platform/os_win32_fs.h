#pragma once

/*
 * Win32 FS, Memory-Mapped File, Streaming Atomic Writer, Open Dialog & CLI Extensions.
 * Included by platform/os_win32_net.c (100% CRT-free, -Wstack-usage=4096 safe).
 */

typedef BOOL (WINAPI *WinFileDlgWFn)(LPOPENFILENAMEW);
typedef LPWSTR *(WINAPI *WinCmdLineToArgvWFn)(LPCWSTR, int *);

enum {
    WIN32_WRITER_TMP_MARGIN = 32,
    WIN32_WRITER_MAX_TRIES  = 16,
};

static b32 win32_dialog_file_common(b32 is_save, const char *title, const char *initial_dir,
                                    const char *default_name, char *out_path, isize out_cap) {
    if (!out_path || out_cap <= 1) return 0;
    out_path[0] = 0;

    HMODULE dll = LoadLibraryA("comdlg32.dll");
    if (!dll) return 0;
    const char *proc = is_save ? "GetSaveFileNameW" : "GetOpenFileNameW";
    WinFileDlgWFn dlg_fn = (WinFileDlgWFn)(void *)GetProcAddress(dll, proc);
    if (!dlg_fn) {
        FreeLibrary(dll);
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wfile  = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wdir   = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wtitle = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);

    if (is_save && default_name && default_name[0]) {
        win32_utf8_to_wide(default_name, cstr_len(default_name), wfile, WIN32_PATH_CAP);
    }
    if (initial_dir && initial_dir[0]) {
        win32_utf8_to_wide(initial_dir, cstr_len(initial_dir), wdir, WIN32_PATH_CAP);
    }
    const char *t = (title && title[0]) ? title : (is_save ? "Save File" : "Open File");
    win32_utf8_to_wide(t, cstr_len(t), wtitle, WIN32_PATH_CAP);

    static const wchar_t kAllFilter[] = L"All Files (*.*)\0*.*\0Text Files (*.txt;*.md;*.log)\0*.txt;*.md;*.log\0";
    OPENFILENAMEW ofn;
    mem_zero(&ofn, sizeof(ofn));
    ofn.lStructSize     = (DWORD)sizeof(ofn);
    ofn.hwndOwner       = 0;
    ofn.lpstrFilter     = kAllFilter;
    ofn.nFilterIndex    = 1;
    ofn.lpstrFile       = wfile;
    ofn.nMaxFile        = WIN32_PATH_CAP;
    ofn.lpstrInitialDir = wdir[0] ? wdir : 0;
    ofn.lpstrTitle      = wtitle;
    ofn.Flags           = is_save
                              ? (OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER)
                              : (OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER);

    if (is_save) {
        wchar_t *dot = wstr_find_last_char(wfile, L'.');
        if (dot && dot[1]) ofn.lpstrDefExt = dot + 1;
    }

    b32 ok = 0;
    if (dlg_fn(&ofn) && wfile[0]) {
        win32_wide_to_utf8(wfile, -1, out_path, (int)out_cap);
        ok = out_path[0] != 0;
    }
    scratch_end(scratch);
    FreeLibrary(dll);
    return ok;
}

b32 os_dialog_open_file(const char *title, const char *initial_dir,
                        char *out_path, isize out_cap) {
    return win32_dialog_file_common(0, title, initial_dir, 0, out_path, out_cap);
}

b32 os_dialog_save_file(const char *title, const char *initial_dir, const char *default_name,
                        char *out_path, isize out_cap) {
    return win32_dialog_file_common(1, title, initial_dir, default_name, out_path, out_cap);
}

b32 os_fs_mmap_ro(const char *path, OS_FileMap *out) {
    if (!path || !path[0] || !out) return 0;
    mem_zero(out, sizeof(*out));
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    HANDLE hf = CreateFileW(wpath, GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    scratch_end(scratch);
    if (hf == INVALID_HANDLE_VALUE) return 0;

    LARGE_INTEGER fsz = {0};
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart < 0) {
        CloseHandle(hf);
        return 0;
    }
    if (fsz.QuadPart == 0) {
        CloseHandle(hf);
        out->data = 0;
        out->size = 0;
        out->mapped = 1;
        return 1;
    }
    HANDLE hmap = CreateFileMappingW(hf, 0, PAGE_READONLY, 0, 0, 0);
    if (!hmap) {
        CloseHandle(hf);
        return 0;
    }
    const void *view = MapViewOfFile(hmap, FILE_MAP_READ, 0, 0, 0);
    if (!view) {
        CloseHandle(hmap);
        CloseHandle(hf);
        return 0;
    }
    out->data = (const u8 *)view;
    out->size = (i64)fsz.QuadPart;
    out->h1 = (void *)hf;
    out->h2 = (void *)hmap;
    out->mapped = 1;
    return 1;
}

void os_fs_munmap(OS_FileMap *m) {
    if (!m) return;
    if (m->mapped && m->data) UnmapViewOfFile(m->data);
    if (m->h2) CloseHandle((HANDLE)m->h2);
    if (m->h1) CloseHandle((HANDLE)m->h1);
    mem_zero(m, sizeof(*m));
}

void os_fs_mmap_prefetch(const OS_FileMap *m, i64 offset, i64 len) {
    if (!m || !m->mapped || !m->data || m->size <= 0 || len <= 0) return;
    if (offset < 0) offset = 0;
    if (offset >= m->size) return;
    if (offset + len > m->size) len = m->size - offset;
    static const i64 kPageStep = 4096;
    volatile u8 sink = 0;
    for (i64 p = offset; p < offset + len; p += kPageStep) {
        sink ^= m->data[p];
    }
    sink ^= m->data[offset + len - 1];
    (void)sink;
}

b32 os_fs_stat(const char *path, i64 *out_size, i64 *out_mtime, b32 *out_is_dir) {
    if (out_size) *out_size = 0;
    if (out_mtime) *out_mtime = 0;
    if (out_is_dir) *out_is_dir = 0;
    if (!path || !path[0]) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    WIN32_FILE_ATTRIBUTE_DATA fad = {0};
    b32 ok = GetFileAttributesExW(wpath, GetFileExInfoStandard, &fad) ? 1 : 0;
    scratch_end(scratch);
    if (!ok) return 0;
    b32 is_dir = (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? 1 : 0;
    if (out_is_dir) *out_is_dir = is_dir;
    if (out_size) {
        u64 fsz = ((u64)fad.nFileSizeHigh << 32) | (u64)fad.nFileSizeLow;
        *out_size = is_dir ? 0 : (i64)fsz;
    }
    if (out_mtime) {
        u64 ticks = ((u64)fad.ftLastWriteTime.dwHighDateTime << 32) | (u64)fad.ftLastWriteTime.dwLowDateTime;
        *out_mtime = (i64)(ticks / WIN32_FILETIME_TICKS_S) - WIN32_FILETIME_EPOCH_S;
    }
    return 1;
}

b32 os_fs_writer_open(OS_FileWriter *w, const char *dst_path) {
    if (!w || !dst_path || !dst_path[0]) return 0;
    mem_zero(w, sizeof(*w));
    isize dst_len = cstr_len(dst_path);
    if (dst_len + WIN32_WRITER_TMP_MARGIN >= PATH_CAP) return 0;
    cstr_copy_cstr(w->dst_path, (isize)sizeof(w->dst_path), dst_path);

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wdst = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wtmp = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    if (win32_utf8_to_wide(dst_path, dst_len, wdst, WIN32_PATH_CAP) <= 0) {
        scratch_end(scratch);
        mem_zero(w, sizeof(*w));
        return 0;
    }
    wchar_t *sep = 0;
    for (wchar_t *p = wdst; *p; ++p) {
        if (*p == L'/' || *p == L'\\') sep = p;
    }
    if (sep && sep > wdst) {
        *sep = 0;
        win32_mkdir_p_w(wdst);
    }

    static volatile LONG s_win_wseq = 0;
    HANDLE hf = INVALID_HANDLE_VALUE;
    DWORD pid = GetCurrentProcessId();
    for (i32 attempt = 0; attempt < WIN32_WRITER_MAX_TRIES; ++attempt) {
        u32 seq = (u32)InterlockedIncrement(&s_win_wseq);
        cstr_fmt(w->tmp_path, (isize)sizeof(w->tmp_path), "%s.tmp.%u.%u",
                 dst_path, (u32)pid, seq);
        if (win32_utf8_to_wide(w->tmp_path, cstr_len(w->tmp_path), wtmp, WIN32_PATH_CAP) <= 0) {
            break;
        }
        hf = CreateFileW(wtmp, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
        if (hf != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_FILE_EXISTS) break;
    }
    scratch_end(scratch);
    if (hf == INVALID_HANDLE_VALUE) {
        mem_zero(w, sizeof(*w));
        return 0;
    }
    w->h = (void *)hf;
    w->open = 1;
    w->failed = 0;
    return 1;
}

b32 os_fs_writer_write(OS_FileWriter *w, const u8 *data, isize len) {
    if (!w || !w->open || w->failed) return 0;
    if (len <= 0) return 1;
    if (!data) {
        w->failed = 1;
        return 0;
    }
    HANDLE hf = (HANDLE)w->h;
    isize off = 0;
    static const isize kChunkMax = 16 * 1024 * 1024;
    while (off < len) {
        DWORD chunk = (DWORD)isize_min(len - off, kChunkMax);
        DWORD written = 0;
        if (!WriteFile(hf, data + off, chunk, &written, 0) || written == 0) {
            w->failed = 1;
            return 0;
        }
        off += (isize)written;
    }
    return 1;
}

b32 os_fs_writer_commit(OS_FileWriter *w) {
    if (!w || !w->open) return 0;
    HANDLE hf = (HANDLE)w->h;
    b32 ok = !w->failed;
    if (!CloseHandle(hf)) ok = 0;
    w->open = 0;
    w->h = 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wtmp = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wdst = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(w->tmp_path, cstr_len(w->tmp_path), wtmp, WIN32_PATH_CAP);
    win32_utf8_to_wide(w->dst_path, cstr_len(w->dst_path), wdst, WIN32_PATH_CAP);
    if (!ok) {
        DeleteFileW(wtmp);
        scratch_end(scratch);
        return 0;
    }
    b32 moved = MoveFileExW(wtmp, wdst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 1 : 0;
    if (!moved) DeleteFileW(wtmp);
    scratch_end(scratch);
    return moved;
}

void os_fs_writer_abort(OS_FileWriter *w) {
    if (!w) return;
    if (w->open) {
        CloseHandle((HANDLE)w->h);
        ArenaTemp scratch = scratch_begin(0, 0);
        wchar_t *wtmp = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
        win32_utf8_to_wide(w->tmp_path, cstr_len(w->tmp_path), wtmp, WIN32_PATH_CAP);
        DeleteFileW(wtmp);
        scratch_end(scratch);
    }
    mem_zero(w, sizeof(*w));
}

static void win32_mkdir_parent_of_w(const wchar_t *wpath) {
    isize last = -1;
    for (isize i = 0; wpath[i]; ++i) {
        if (wpath[i] == L'\\' || wpath[i] == L'/') last = i;
    }
    if (last <= 0 || last >= WIN32_PATH_CAP) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wdir = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    mem_copy(wdir, wpath, (usize)last * sizeof(wchar_t));
    wdir[last] = 0;
    win32_mkdir_p_w(wdir);
    scratch_end(scratch);
}

b32 os_instance_acquire(const char *lock_path, OS_InstanceLock *out_lock) {
    if (out_lock) mem_zero(out_lock, sizeof(*out_lock));
    if (!lock_path || !lock_path[0]) return 1;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(lock_path, cstr_len(lock_path), wpath, WIN32_PATH_CAP);
    DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE hf = CreateFileW(wpath, GENERIC_READ | GENERIC_WRITE, share, 0,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf == INVALID_HANDLE_VALUE) {
        win32_mkdir_parent_of_w(wpath);
        hf = CreateFileW(wpath, GENERIC_READ | GENERIC_WRITE, share, 0,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    }
    scratch_end(scratch);
    if (hf == INVALID_HANDLE_VALUE) return 1;

    OVERLAPPED ov_gate = {0};
    ov_gate.Offset = 1;
    b32 got_gate = LockFileEx(hf, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &ov_gate) ? 1 : 0;

    OVERLAPPED ov_pres = {0};
    b32 is_primary = 1;
    if (LockFileEx(hf, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &ov_pres)) {
        (void)UnlockFileEx(hf, 0, 1, 0, &ov_pres);
        (void)LockFileEx(hf, 0, 0, 1, 0, &ov_pres);
    } else {
        is_primary = 0;
        (void)LockFileEx(hf, 0, 0, 1, 0, &ov_pres);
    }
    if (got_gate) (void)UnlockFileEx(hf, 0, 1, 0, &ov_gate);

    if (out_lock) {
        out_lock->h = (void *)hf;
        out_lock->held = 1;
    } else {
        CloseHandle(hf);
    }
    return is_primary;
}

void os_instance_release(OS_InstanceLock *lock) {
    if (!lock) return;
    if (lock->held && lock->h) CloseHandle((HANDLE)lock->h);
    mem_zero(lock, sizeof(*lock));
}

enum {
    WIN32_SELF_OLD_TRIES    = 16,
    WIN32_SELF_COPY_TRIES   = 5,
    WIN32_SELF_COPY_WAIT_MS = 40,
    WIN32_SELF_OLD_MARGIN   = 32,
};

static b32 win32_move_exe_to_old(const wchar_t *wexe, wchar_t *wold, isize cap) {
    wstr_copy(wold, cap, wexe);
    wstr_append(wold, cap, L".old");
    DeleteFileW(wold);
    if (MoveFileExW(wexe, wold, MOVEFILE_REPLACE_EXISTING)) return 1;

    DWORD pid = GetCurrentProcessId();
    char sfx[WIN32_SELF_OLD_MARGIN];
    wchar_t wsfx[WIN32_SELF_OLD_MARGIN];
    for (i32 k = 0; k < WIN32_SELF_OLD_TRIES; ++k) {
        isize slen = cstr_fmt(sfx, (isize)sizeof(sfx), ".%llu.%d.old", (u64)pid, k);
        if (slen <= 0 || slen >= (isize)sizeof(sfx)) break;
        win32_utf8_to_wide(sfx, slen, wsfx, WIN32_SELF_OLD_MARGIN);
        wstr_copy(wold, cap, wexe);
        wstr_append(wold, cap, wsfx);
        if (MoveFileExW(wexe, wold, 0)) return 1;
    }
    return 0;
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
    if (n == 0 || (isize)n + WIN32_SELF_OLD_MARGIN >= WIN32_PATH_CAP) {
        scratch_end(scratch);
        return 0;
    }

    if (!win32_move_exe_to_old(wexe, wold, WIN32_PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }

    b32 copied = 0;
    for (i32 tries = 0; tries < WIN32_SELF_COPY_TRIES; ++tries) {
        if (CopyFileW(wstaged, wexe, FALSE)) {
            copied = 1;
            break;
        }
        Sleep(WIN32_SELF_COPY_WAIT_MS);
    }
    if (!copied) {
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

void os_fast_exit(i32 code) {
    ExitProcess((UINT)code);
}

isize os_get_cli_args(Arena *a, Str *out_args, isize max_args) {
    if (!a || !out_args || max_args <= 0) return 0;
    HMODULE sh = LoadLibraryA("shell32.dll");
    if (!sh) return 0;
    WinCmdLineToArgvWFn parse_fn = (WinCmdLineToArgvWFn)(void *)GetProcAddress(sh, "CommandLineToArgvW");
    if (!parse_fn) {
        FreeLibrary(sh);
        return 0;
    }
    int argc = 0;
    LPWSTR *wargv = parse_fn(GetCommandLineW(), &argc);
    isize count = 0;
    if (wargv && argc > 1) {
        ArenaTemp scratch = scratch_begin(&a, 1);
        char *utf8 = arena_push(scratch.arena, char, WIN32_PATH_CAP);
        for (int i = 1; i < argc && count < max_args; ++i) {
            int n = win32_wide_to_utf8(wargv[i], -1, utf8, WIN32_PATH_CAP);
            if (n > 0 && utf8[0]) {
                out_args[count++] = str_clone(a, str_from_cstr(utf8));
            }
        }
        scratch_end(scratch);
        LocalFree(wargv);
    }
    FreeLibrary(sh);
    return count;
}
