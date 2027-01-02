#pragma once

/*
 * Win32 FS, Memory-Mapped File, Streaming Atomic Writer, Open Dialog & CLI Extensions.
 * Included by platform/os_win32_net.c (100% CRT-free, -Wstack-usage=4096 safe).
 */

#include <shellapi.h>

typedef BOOL (WINAPI *WinFileDlgWFn)(LPOPENFILENAMEW);
typedef BOOL (WINAPI *WinFileDlgAFn)(LPOPENFILENAMEA);
typedef LPWSTR *(WINAPI *WinCmdLineToArgvWFn)(LPCWSTR, int *);

enum {
    WIN32_WRITER_TMP_MARGIN    = 32,
    WIN32_WRITER_MAX_TRIES     = 16,
    WIN32_SHELLEXEC_OK_MIN     = 32,
    WIN32_DEFAPP_BUF_CAP       = 2048,
    WIN32_DEFAPP_NAME_CAP      = 256,
    WIN32_DEFAPP_EXT_CAP       = 64,
    WIN32_DEFAPP_SHCNE_CHANGED = 0x08000000,
    WIN32_DEFAPP_SHCNE_UPDATE  = 0x00002000,
    WIN32_DEFAPP_SHCNF_IDLIST  = 0x0000,
    WIN32_DEFAPP_SHCNF_PATHW   = 0x0005,
    WIN32_DEFAPP_SHCNF_NOWAIT  = 0x3000,
    WIN32_DETACH_CMD_WCAP      = 16384,
    WIN32_DETACH_ARG_WCAP      = 4096,
    WIN32_DETACHED_PROC_FLAG   = 0x00000008,
};

static const u32 WIN32_ATTACH_PARENT_PROC = 0xFFFFFFFFu;

static b32 win32_dialog_file_common(b32 is_save, const char *title, const char *initial_dir,
                                    const char *default_name, char *out_path, isize out_cap) {
    if (!out_path || out_cap <= 1) return 0;
    out_path[0] = 0;

    HMODULE dll = LoadLibraryA("comdlg32.dll");
    if (!dll) return 0;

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

    DWORD flags = is_save
        ? (OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER)
        : (OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER);
    b32 ok = 0;

    if (win_is_win9x()) {
        const char *proc_a = is_save ? "GetSaveFileNameA" : "GetOpenFileNameA";
        WinFileDlgAFn dlg_a = (WinFileDlgAFn)(void *)GetProcAddress(dll, proc_a);
        if (dlg_a) {
            char *afile = arena_push(scratch.arena, char, WIN32_PATH_CAP);
            char *adir = arena_push(scratch.arena, char, WIN32_PATH_CAP);
            char *atitle = arena_push(scratch.arena, char, WIN32_PATH_CAP);
            win32_w_to_acp(wfile, afile, WIN32_PATH_CAP);
            win32_w_to_acp(wdir, adir, WIN32_PATH_CAP);
            win32_w_to_acp(wtitle, atitle, WIN32_PATH_CAP);
            static const char kAllFilterA[] = "All Files (*.*)\0*.*\0Text Files (*.txt;*.md;*.log)\0*.txt;*.md;*.log\0";
            OPENFILENAMEA ofna;
            mem_zero(&ofna, sizeof(ofna));
            ofna.lStructSize = (DWORD)sizeof(ofna);
            ofna.lpstrFilter = kAllFilterA;
            ofna.nFilterIndex = 1;
            ofna.lpstrFile = afile;
            ofna.nMaxFile = WIN32_PATH_CAP;
            ofna.lpstrInitialDir = adir[0] ? adir : 0;
            ofna.lpstrTitle = atitle;
            ofna.Flags = flags;
            if (is_save) {
                const char *dot = cstr_find_last_char(afile, '.');
                if (dot && dot[1]) ofna.lpstrDefExt = dot + 1;
            }
            if (dlg_a(&ofna) && afile[0]) {
                win32_acp_to_w(afile, wfile, WIN32_PATH_CAP);
                win32_wide_to_utf8(wfile, -1, out_path, (int)out_cap);
                ok = out_path[0] != 0;
            }
        }
    } else {
        const char *proc = is_save ? "GetSaveFileNameW" : "GetOpenFileNameW";
        WinFileDlgWFn dlg_fn = (WinFileDlgWFn)(void *)GetProcAddress(dll, proc);
        if (dlg_fn) {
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
            ofn.Flags           = flags;
            if (is_save) {
                wchar_t *dot = wstr_find_last_char(wfile, L'.');
                if (dot && dot[1]) ofn.lpstrDefExt = dot + 1;
            }
            if (dlg_fn(&ofn) && wfile[0]) {
                win32_wide_to_utf8(wfile, -1, out_path, (int)out_cap);
                ok = out_path[0] != 0;
            }
        }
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

enum {
    WIN32_COMMIT_RETRIES  = 5,
    WIN32_COMMIT_SLEEP_MS = 20,
};

b32 os_fs_stat(const char *path, i64 *out_size, i64 *out_mtime, b32 *out_is_dir) {
    if (out_size) *out_size = 0;
    if (out_mtime) *out_mtime = 0;
    if (out_is_dir) *out_is_dir = 0;
    if (!path || !path[0]) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    WIN32_FILE_ATTRIBUTE_DATA fad = {0};
    b32 ok = win32_get_file_attributes_ex_w(wpath, &fad);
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
        hf = win32_create_file_w(wtmp, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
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
    if (ok && !FlushFileBuffers(hf)) {
        DWORD fgle = GetLastError();
        if (fgle != ERROR_INVALID_FUNCTION) {
            win32_fs_set_gle(fgle);
            ok = 0;
        }
    }
    if (!CloseHandle(hf)) ok = 0;
    w->open = 0;
    w->h = 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wtmp = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wdst = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    win32_utf8_to_wide(w->tmp_path, cstr_len(w->tmp_path), wtmp, WIN32_PATH_CAP);
    win32_utf8_to_wide(w->dst_path, cstr_len(w->dst_path), wdst, WIN32_PATH_CAP);
    if (!ok) {
        win32_delete_file_w(wtmp);
        scratch_end(scratch);
        return 0;
    }
    DWORD dattr = win32_get_file_attributes_w(wdst);
    if (dattr != INVALID_FILE_ATTRIBUTES && (dattr & FILE_ATTRIBUTE_READONLY) != 0) {
        win32_delete_file_w(wtmp);
        scratch_end(scratch);
        win32_fs_set_err(OS_FS_READONLY);
        return 0;
    }
    b32 moved = 0;
    DWORD gle = ERROR_SUCCESS;
    for (i32 tries = 0; tries < WIN32_COMMIT_RETRIES; ++tries) {
        if (win32_move_file_ex_w(wtmp, wdst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            moved = 1;
            break;
        }
        gle = GetLastError();
        if (gle != ERROR_SHARING_VIOLATION && gle != ERROR_ACCESS_DENIED) break;
        Sleep(WIN32_COMMIT_SLEEP_MS);
    }
    if (!moved) {
        win32_fs_set_gle(gle);
        win32_delete_file_w(wtmp);
    } else {
        win32_fs_set_err(OS_FS_OK);
    }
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
        win32_delete_file_w(wtmp);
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
    HANDLE hf = win32_create_file_w(wpath, GENERIC_READ | GENERIC_WRITE, share, 0,
                                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf == INVALID_HANDLE_VALUE) {
        win32_mkdir_parent_of_w(wpath);
        hf = win32_create_file_w(wpath, GENERIC_READ | GENERIC_WRITE, share, 0,
                                 OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    }
    scratch_end(scratch);
    if (hf == INVALID_HANDLE_VALUE) return 1;

    b32 is_primary = 1;
    if (win32_has_lock_file_ex()) {
        OVERLAPPED ov_gate = {0};
        ov_gate.Offset = 1;
        b32 got_gate = win32_lock_file_ex(hf, LOCKFILE_EXCLUSIVE_LOCK, 1, 0, &ov_gate) ? 1 : 0;

        OVERLAPPED ov_pres = {0};
        if (win32_lock_file_ex(hf, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 1, 0, &ov_pres)) {
            (void)win32_unlock_file_ex(hf, 1, 0, &ov_pres);
            (void)win32_lock_file_ex(hf, 0, 1, 0, &ov_pres);
        } else {
            is_primary = 0;
            (void)win32_lock_file_ex(hf, 0, 1, 0, &ov_pres);
        }
        if (got_gate) (void)win32_unlock_file_ex(hf, 1, 0, &ov_gate);
    } else {
        is_primary = LockFile(hf, 0, 0, 1, 0) ? 1 : 0;
    }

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
    WIN32_SELF_COPY_TRIES   = 20,
    WIN32_SELF_COPY_WAIT_MS = 40,
    WIN32_SELF_OLD_MARGIN   = 32,
};

static b32 win32_move_exe_to_old(const wchar_t *wexe, wchar_t *wold, isize cap) {
    wstr_copy(wold, cap, wexe);
    wstr_append(wold, cap, L".old");
    win32_delete_file_w(wold);
    if (win32_move_file_ex_w(wexe, wold, MOVEFILE_REPLACE_EXISTING)) return 1;

    DWORD pid = GetCurrentProcessId();
    char sfx[WIN32_SELF_OLD_MARGIN];
    wchar_t wsfx[WIN32_SELF_OLD_MARGIN];
    for (i32 k = 0; k < WIN32_SELF_OLD_TRIES; ++k) {
        isize slen = cstr_fmt(sfx, (isize)sizeof(sfx), ".%llu.%d.old", (u64)pid, k);
        if (slen <= 0 || slen >= (isize)sizeof(sfx)) break;
        win32_utf8_to_wide(sfx, slen, wsfx, WIN32_SELF_OLD_MARGIN);
        wstr_copy(wold, cap, wexe);
        wstr_append(wold, cap, wsfx);
        if (win32_move_file_ex_w(wexe, wold, 0)) return 1;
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

    DWORD n = win32_get_module_file_name_w(0, wexe, WIN32_PATH_CAP);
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
        if (win32_copy_file_w(wstaged, wexe, FALSE)) {
            copied = 1;
            break;
        }
        Sleep(WIN32_SELF_COPY_WAIT_MS);
    }
    if (!copied) {
        win32_move_file_ex_w(wold, wexe, MOVEFILE_REPLACE_EXISTING);
        scratch_end(scratch);
        return 0;
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    mem_zero(&si, sizeof(si));
    mem_zero(&pi, sizeof(pi));
    si.cb = sizeof(si);
    if (win32_create_process_w(wexe, 0, 0, 0, FALSE, 0, 0, 0, &si, &pi)) {
        win32_delete_file_w(wstaged);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        ExitProcess(0);
    }
    win32_move_file_ex_w(wold, wexe, MOVEFILE_REPLACE_EXISTING);
    scratch_end(scratch);
    return 0;
}

void os_fast_exit(i32 code) {
    ExitProcess((UINT)code);
}

static isize win32_parse_cmdline_a(const char *cmd, Arena *a, Str *out_args, isize max_args) {
    if (!cmd || !cmd[0]) return 0;
    ArenaTemp scratch = scratch_begin(&a, 1);
    char *tok = arena_push(scratch.arena, char, WIN32_PATH_CAP);
    wchar_t *wtok = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    char *utf8 = arena_push(scratch.arena, char, WIN32_PATH_CAP);
    isize count = 0;
    isize arg_idx = 0;
    const char *p = cmd;
    while (*p && count < max_args) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        isize tn = 0;
        b32 in_q = 0;
        while (*p && (in_q || (*p != ' ' && *p != '\t'))) {
            if (*p == '"') {
                in_q = !in_q;
                ++p;
                continue;
            }
            if (tn + 1 < WIN32_PATH_CAP) tok[tn++] = *p;
            ++p;
        }
        tok[tn] = 0;
        if (arg_idx > 0 && tn > 0) {
            win32_acp_to_w(tok, wtok, WIN32_PATH_CAP);
            int u8n = win32_wide_to_utf8(wtok, -1, utf8, WIN32_PATH_CAP);
            if (u8n > 0 && utf8[0]) {
                out_args[count++] = str_clone(a, str_from_cstr(utf8));
            }
        }
        arg_idx++;
    }
    scratch_end(scratch);
    return count;
}

isize os_get_cli_args(Arena *a, Str *out_args, isize max_args) {
    if (!a || !out_args || max_args <= 0) return 0;
    if (win_is_win9x()) {
        return win32_parse_cmdline_a(GetCommandLineA(), a, out_args, max_args);
    }
    HMODULE sh = LoadLibraryA("shell32.dll");
    if (!sh) return win32_parse_cmdline_a(GetCommandLineA(), a, out_args, max_args);
    WinCmdLineToArgvWFn parse_fn = (WinCmdLineToArgvWFn)(void *)GetProcAddress(sh, "CommandLineToArgvW");
    if (!parse_fn) {
        FreeLibrary(sh);
        return win32_parse_cmdline_a(GetCommandLineA(), a, out_args, max_args);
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

/* ---- Default Apps, Printing, Console & Detached Spawn (CRT-free, stack <= 4KB) ---- */

typedef LONG (WINAPI *WinFsRegCreateKeyExWFn)(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM,
                                             const SECURITY_ATTRIBUTES *, PHKEY, LPDWORD);
typedef LONG (WINAPI *WinFsRegSetValueExWFn)(HKEY, LPCWSTR, DWORD, DWORD, const BYTE *, DWORD);
typedef LONG (WINAPI *WinFsRegCloseKeyFn)(HKEY);
typedef void (WINAPI *WinFsSHChangeNotifyFn)(LONG, UINT, LPCVOID, LPCVOID);
typedef BOOL (WINAPI *WinFsAttachConsoleFn)(DWORD);

typedef struct {
    WinFsRegCreateKeyExWFn create_key;
    WinFsRegSetValueExWFn  set_value;
    WinFsRegCloseKeyFn     close_key;
} WinFsRegApi;

static b32 win32_fs_reg_write_sz(const WinFsRegApi *api, const wchar_t *subkey,
                                 const wchar_t *val_name, const wchar_t *val_str) {
    HKEY hk = 0;
    if (api->create_key(HKEY_CURRENT_USER, subkey, 0, 0,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, 0, &hk, 0) != ERROR_SUCCESS) {
        return 0;
    }
    DWORD cb = (DWORD)((wstr_len(val_str) + 1) * (isize)sizeof(wchar_t));
    b32 ok = (api->set_value(hk, val_name, 0, REG_SZ, (const BYTE *)val_str, cb) == ERROR_SUCCESS) ? 1 : 0;
    api->close_key(hk);
    return ok;
}

static void win32_fs_alnum_token_w(const char *src, wchar_t *dst, isize cap) {
    isize n = 0;
    for (const char *p = src ? src : ""; *p && n + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (ascii_is_alnum(c)) dst[n++] = (wchar_t)c;
    }
    if (n == 0 && cap > 1) {
        wstr_copy(dst, cap, L"App");
    } else if (cap > 0) {
        dst[n] = 0;
    }
}

static b32 win32_fs_norm_ext_w(const char *ext, wchar_t *dst, isize cap) {
    if (!ext || !ext[0] || !dst || cap <= 2) return 0;
    isize n = 0;
    if (ext[0] != '.') dst[n++] = L'.';
    for (const char *p = ext; *p && n + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (c == '\\' || c == '/' || ascii_is_space(c)) return 0;
        dst[n++] = (wchar_t)ascii_lower(c);
    }
    dst[n] = 0;
    return n > 1;
}

b32 os_register_default_apps(const char *app_name, const char *exe_path,
                             const char *const *exts, isize ext_count,
                             b32 add_context_menu,
                             const u8 *icon_png, isize icon_png_len) {
    if (!app_name || !app_name[0] || win_is_win9x()) return 0;
    (void)os_register_open_with(app_name, exe_path, exts, ext_count, icon_png, icon_png_len);

    HMODULE adv = LoadLibraryA("advapi32.dll");
    if (!adv) return 0;
    WinFsRegApi reg = {
        (WinFsRegCreateKeyExWFn)(void *)GetProcAddress(adv, "RegCreateKeyExW"),
        (WinFsRegSetValueExWFn)(void *)GetProcAddress(adv, "RegSetValueExW"),
        (WinFsRegCloseKeyFn)(void *)GetProcAddress(adv, "RegCloseKey"),
    };
    if (!reg.create_key || !reg.set_value || !reg.close_key) {
        FreeLibrary(adv);
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    char    *exe_norm = arena_push(scratch.arena, char, WIN32_PATH_CAP);
    wchar_t *wapp     = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_NAME_CAP);
    wchar_t *wtok     = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_NAME_CAP);
    wchar_t *wprogid  = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_NAME_CAP);
    wchar_t *wexe     = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wkey     = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_BUF_CAP);
    wchar_t *wcap     = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_BUF_CAP);
    wchar_t *wicon    = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_BUF_CAP);
    wchar_t *wcmd     = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_BUF_CAP);
    wchar_t *wval     = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_BUF_CAP);
    wchar_t *wext     = arena_push(scratch.arena, wchar_t, WIN32_DEFAPP_EXT_CAP);

    if (exe_path && exe_path[0]) {
        cstr_copy_cstr(exe_norm, WIN32_PATH_CAP, exe_path);
    } else if (!os_get_exe_path(exe_norm, WIN32_PATH_CAP)) {
        scratch_end(scratch);
        FreeLibrary(adv);
        return 0;
    }
    for (char *p = exe_norm; *p; ++p) {
        if (*p == '/') *p = '\\';
    }

    win32_utf8_to_wide(app_name, cstr_len(app_name), wapp, WIN32_DEFAPP_NAME_CAP);
    win32_fs_alnum_token_w(app_name, wtok, WIN32_DEFAPP_NAME_CAP);
    win32_utf8_to_wide(exe_norm, cstr_len(exe_norm), wexe, WIN32_PATH_CAP);

    wstr_copy(wprogid, WIN32_DEFAPP_NAME_CAP, wapp);
    wstr_append(wprogid, WIN32_DEFAPP_NAME_CAP, L".File");
    wstr_copy(wcap, WIN32_DEFAPP_BUF_CAP, L"Software\\");
    wstr_append(wcap, WIN32_DEFAPP_BUF_CAP, wapp);
    wstr_append(wcap, WIN32_DEFAPP_BUF_CAP, L"\\Capabilities");

    wstr_copy(wicon, WIN32_DEFAPP_BUF_CAP, wexe);
    wstr_append(wicon, WIN32_DEFAPP_BUF_CAP, L",0");

    wstr_copy(wcmd, WIN32_DEFAPP_BUF_CAP, L"\"");
    wstr_append(wcmd, WIN32_DEFAPP_BUF_CAP, wexe);
    wstr_append(wcmd, WIN32_DEFAPP_BUF_CAP, L"\" \"%1\"");

    b32 ok = win32_fs_reg_write_sz(&reg, L"Software\\RegisteredApplications", wapp, wcap);
    if (!win32_fs_reg_write_sz(&reg, wcap, L"ApplicationName", wapp)) ok = 0;
    if (!win32_fs_reg_write_sz(&reg, wcap, L"ApplicationDescription",
                               L"Fast text, document, and data editor")) ok = 0;
    if (!win32_fs_reg_write_sz(&reg, wcap, L"ApplicationIcon", wicon)) ok = 0;

    if (exts && ext_count > 0) {
        wstr_copy(wkey, WIN32_DEFAPP_BUF_CAP, wcap);
        wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, L"\\FileAssociations");
        HKEY hfa = 0;
        if (reg.create_key(HKEY_CURRENT_USER, wkey, 0, 0,
                           REG_OPTION_NON_VOLATILE, KEY_WRITE, 0, &hfa, 0) == ERROR_SUCCESS) {
            DWORD pcb = (DWORD)((wstr_len(wprogid) + 1) * (isize)sizeof(wchar_t));
            for (isize i = 0; i < ext_count; ++i) {
                if (win32_fs_norm_ext_w(exts[i], wext, WIN32_DEFAPP_EXT_CAP)) {
                    (void)reg.set_value(hfa, wext, 0, REG_SZ, (const BYTE *)wprogid, pcb);
                }
            }
            reg.close_key(hfa);
        }
        /* Also register HKCU\Software\Classes\.<ext>\OpenWithProgids -> <progid> */
        for (isize i = 0; i < ext_count; ++i) {
            if (!win32_fs_norm_ext_w(exts[i], wext, WIN32_DEFAPP_EXT_CAP)) continue;
            wstr_copy(wkey, WIN32_DEFAPP_BUF_CAP, L"Software\\Classes\\");
            wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, wext);
            wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, L"\\OpenWithProgids");
            HKEY hop = 0;
            if (reg.create_key(HKEY_CURRENT_USER, wkey, 0, 0,
                               REG_OPTION_NON_VOLATILE, KEY_WRITE, 0, &hop, 0) == ERROR_SUCCESS) {
                static const wchar_t kEmptyW[1] = { 0 };
                (void)reg.set_value(hop, wprogid, 0, REG_NONE, (const BYTE *)kEmptyW, 0);
                reg.close_key(hop);
            }
        }
    }

    wstr_copy(wkey, WIN32_DEFAPP_BUF_CAP, L"Software\\Classes\\");
    wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, wprogid);
    wstr_copy(wval, WIN32_DEFAPP_BUF_CAP, wapp);
    wstr_append(wval, WIN32_DEFAPP_BUF_CAP, L" File");
    (void)win32_fs_reg_write_sz(&reg, wkey, 0, wval);

    wstr_copy(wkey, WIN32_DEFAPP_BUF_CAP, L"Software\\Classes\\");
    wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, wprogid);
    wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, L"\\DefaultIcon");
    if (!win32_fs_reg_write_sz(&reg, wkey, 0, wicon)) ok = 0;

    wstr_copy(wkey, WIN32_DEFAPP_BUF_CAP, L"Software\\Classes\\");
    wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, wprogid);
    wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, L"\\shell\\open\\command");
    if (!win32_fs_reg_write_sz(&reg, wkey, 0, wcmd)) ok = 0;

    if (add_context_menu) {
        wstr_copy(wkey, WIN32_DEFAPP_BUF_CAP, L"Software\\Classes\\*\\shell\\EditWith");
        wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, wtok);
        wstr_copy(wval, WIN32_DEFAPP_BUF_CAP, L"Edit with ");
        wstr_append(wval, WIN32_DEFAPP_BUF_CAP, wapp);
        if (!win32_fs_reg_write_sz(&reg, wkey, 0, wval)) ok = 0;
        (void)win32_fs_reg_write_sz(&reg, wkey, L"Icon", wicon);
        wstr_append(wkey, WIN32_DEFAPP_BUF_CAP, L"\\command");
        if (!win32_fs_reg_write_sz(&reg, wkey, 0, wcmd)) ok = 0;
    }

    HMODULE sh = LoadLibraryA("shell32.dll");
    if (sh) {
        WinFsSHChangeNotifyFn notify = (WinFsSHChangeNotifyFn)(void *)GetProcAddress(sh, "SHChangeNotify");
        if (notify) {
            notify(WIN32_DEFAPP_SHCNE_UPDATE,
                   WIN32_DEFAPP_SHCNF_PATHW | WIN32_DEFAPP_SHCNF_NOWAIT, wexe, 0);
            notify(WIN32_DEFAPP_SHCNE_CHANGED, WIN32_DEFAPP_SHCNF_IDLIST, 0, 0);
        }
        FreeLibrary(sh);
    }

    scratch_end(scratch);
    FreeLibrary(adv);
    return ok ? 1 : 0;
}

void os_open_default_apps_ui(void) {
    (void)win32_shell_execute_w(0, L"open", L"ms-settings:defaultapps", 0, 0, SW_SHOWNORMAL);
}

b32 os_print_document(const char *title, const char *file_path, const char *pdf_path) {
    (void)title;
    const char *target = (pdf_path && pdf_path[0]) ? pdf_path : file_path;
    if (!target || !target[0]) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    if (win32_utf8_to_wide(target, cstr_len(target), wpath, WIN32_PATH_CAP) <= 0 ||
        win32_get_file_attributes_w(wpath) == INVALID_FILE_ATTRIBUTES) {
        scratch_end(scratch);
        return 0;
    }
    HINSTANCE res = win32_shell_execute_w(0, L"print", wpath, 0, 0, SW_HIDE);
    if ((isize)(uptr)res <= WIN32_SHELLEXEC_OK_MIN) {
        res = win32_shell_execute_w(0, L"open", wpath, 0, 0, SW_SHOWNORMAL);
    }
    scratch_end(scratch);
    return ((isize)(uptr)res > WIN32_SHELLEXEC_OK_MIN) ? 1 : 0;
}

void os_attach_parent_console(void) {
    (void)win32_attach_console((DWORD)WIN32_ATTACH_PARENT_PROC);
}

#ifndef PROCESS_QUERY_LIMITED_INFORMATION
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000u
#endif

u32 os_get_pid(void) {
    return (u32)GetCurrentProcessId();
}

b32 os_pid_alive(u32 pid) {
    if (pid == 0u) return 0;
    if (pid == (u32)GetCurrentProcessId()) return 1;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!h) h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, (DWORD)pid);
    if (!h) h = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid);
    if (!h) return (GetLastError() == ERROR_ACCESS_DENIED) ? 1 : 0;
    DWORD code = 0;
    b32 alive = (GetExitCodeProcess(h, &code) && code == STILL_ACTIVE) ? 1 : 0;
    if (!alive && GetLastError() == ERROR_ACCESS_DENIED) {
        alive = (WaitForSingleObject(h, 0) == WAIT_TIMEOUT) ? 1 : 0;
    }
    CloseHandle(h);
    return alive;
}

static void win32_fs_cmd_push(wchar_t *buf, isize *pos, isize cap, wchar_t ch) {
    if (*pos + 1 < cap) {
        buf[*pos] = ch;
        *pos += 1;
        buf[*pos] = 0;
    }
}

static void win32_fs_cmd_quote_arg(wchar_t *buf, isize *pos, isize cap, const wchar_t *arg) {
    if (*pos > 0) win32_fs_cmd_push(buf, pos, cap, L' ');
    b32 quote = (!arg || !arg[0]) ? 1 : 0;
    if (!quote) {
        for (const wchar_t *p = arg; *p; ++p) {
            if (*p == L' ' || *p == L'\t' || *p == L'"') {
                quote = 1;
                break;
            }
        }
    }
    if (!quote) {
        for (const wchar_t *p = arg; *p; ++p) win32_fs_cmd_push(buf, pos, cap, *p);
        return;
    }
    win32_fs_cmd_push(buf, pos, cap, L'"');
    isize slashes = 0;
    for (const wchar_t *p = arg ? arg : L""; *p; ++p) {
        if (*p == L'\\') {
            slashes++;
            continue;
        }
        if (*p == L'"') {
            for (isize k = 0; k < slashes * 2 + 1; ++k) win32_fs_cmd_push(buf, pos, cap, L'\\');
            win32_fs_cmd_push(buf, pos, cap, L'"');
            slashes = 0;
            continue;
        }
        while (slashes-- > 0) win32_fs_cmd_push(buf, pos, cap, L'\\');
        slashes = 0;
        win32_fs_cmd_push(buf, pos, cap, *p);
    }
    for (isize k = 0; k < slashes * 2; ++k) win32_fs_cmd_push(buf, pos, cap, L'\\');
    win32_fs_cmd_push(buf, pos, cap, L'"');
}

b32 os_spawn_detached(const char *exe_path, const char *const *argv, isize argc) {
    if (!exe_path || !exe_path[0] || argc < 0 || (argc > 0 && !argv)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wexe = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wcmd = arena_push(scratch.arena, wchar_t, WIN32_DETACH_CMD_WCAP);
    wchar_t *warg = arena_push(scratch.arena, wchar_t, WIN32_DETACH_ARG_WCAP);
    if (win32_utf8_to_wide(exe_path, cstr_len(exe_path), wexe, WIN32_PATH_CAP) <= 0) {
        scratch_end(scratch);
        return 0;
    }

    isize pos = 0;
    wcmd[0] = 0;
    win32_fs_cmd_quote_arg(wcmd, &pos, WIN32_DETACH_CMD_WCAP, wexe);
    for (isize i = 0; i < argc; ++i) {
        const char *a = argv[i] ? argv[i] : "";
        win32_utf8_to_wide(a, cstr_len(a), warg, WIN32_DETACH_ARG_WCAP);
        win32_fs_cmd_quote_arg(wcmd, &pos, WIN32_DETACH_CMD_WCAP, warg);
    }

    STARTUPINFOW si = {0};
    PROCESS_INFORMATION pi = {0};
    si.cb = (DWORD)sizeof(si);
    BOOL ok = win32_create_process_w(wexe, wcmd, 0, 0, FALSE, (DWORD)WIN32_DETACHED_PROC_FLAG, 0, 0, &si, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    scratch_end(scratch);
    return ok ? 1 : 0;
}

typedef int    (WINAPI *WinGetLocaleNameFn)(LPWSTR, int);
typedef LANGID (WINAPI *WinGetUiLangFn)(void);

enum {
    WIN32_LOCALE_WCAP      = 96,
    WIN32_LOCALE_MIN_LEN   = 2,
    WIN32_LOCALE_MAX_LEN   = 3,
    WIN32_PRIMARY_LANG_MSK = 0x03FFu,
    WIN32_LANG_AR          = 0x01u,
    WIN32_LANG_ZH          = 0x04u,
    WIN32_LANG_DE          = 0x07u,
    WIN32_LANG_EN          = 0x09u,
    WIN32_LANG_ES          = 0x0Au,
    WIN32_LANG_FR          = 0x0Cu,
    WIN32_LANG_IT          = 0x10u,
    WIN32_LANG_JA          = 0x11u,
    WIN32_LANG_KO          = 0x12u,
    WIN32_LANG_NL          = 0x13u,
    WIN32_LANG_PL          = 0x15u,
    WIN32_LANG_PT          = 0x16u,
    WIN32_LANG_RU          = 0x19u,
    WIN32_LANG_TR          = 0x1Fu,
    WIN32_LANG_UK          = 0x22u,
    WIN32_LANG_HI          = 0x39u,
};

static const char *win32_langid_to_code(u32 primary) {
    switch (primary) {
        case WIN32_LANG_JA: return "ja";
        case WIN32_LANG_ZH: return "zh";
        case WIN32_LANG_KO: return "ko";
        case WIN32_LANG_DE: return "de";
        case WIN32_LANG_ES: return "es";
        case WIN32_LANG_RU: return "ru";
        case WIN32_LANG_FR: return "fr";
        case WIN32_LANG_IT: return "it";
        case WIN32_LANG_PT: return "pt";
        case WIN32_LANG_PL: return "pl";
        case WIN32_LANG_NL: return "nl";
        case WIN32_LANG_TR: return "tr";
        case WIN32_LANG_UK: return "uk";
        case WIN32_LANG_AR: return "ar";
        case WIN32_LANG_HI: return "hi";
        case WIN32_LANG_EN:
        default:            return "en";
    }
}

b32 os_detect_ui_locale(char *out_code, isize out_cap) {
    if (!out_code || out_cap <= 1) return 0;
    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    if (k32) {
        WinGetLocaleNameFn get_loc =
            (WinGetLocaleNameFn)(void *)GetProcAddress(k32, "GetUserDefaultLocaleName");
        if (get_loc) {
            wchar_t wloc[WIN32_LOCALE_WCAP];
            wloc[0] = 0;
            if (get_loc(wloc, WIN32_LOCALE_WCAP) > 0 && wloc[0]) {
                char code[WIN32_LOCALE_MAX_LEN + 1];
                isize n = 0;
                b32 valid = 1;
                for (isize i = 0; wloc[i]; ++i) {
                    wchar_t wc = wloc[i];
                    if (wc == L'-' || wc == L'_') break;
                    if (wc >= L'A' && wc <= L'Z') wc = (wchar_t)(wc - L'A' + L'a');
                    if (wc < L'a' || wc > L'z' || n >= WIN32_LOCALE_MAX_LEN) {
                        valid = 0;
                        break;
                    }
                    code[n++] = (char)wc;
                }
                if (valid && n >= WIN32_LOCALE_MIN_LEN && n + 1 <= out_cap) {
                    code[n] = 0;
                    cstr_copy_cstr(out_code, out_cap, code);
                    return 1;
                }
            }
        }
        WinGetUiLangFn get_ui_lang =
            (WinGetUiLangFn)(void *)GetProcAddress(k32, "GetUserDefaultUILanguage");
        if (get_ui_lang) {
            u32 primary = (u32)get_ui_lang() & WIN32_PRIMARY_LANG_MSK;
            cstr_copy_cstr(out_code, out_cap, win32_langid_to_code(primary));
            return 1;
        }
    }
    cstr_copy_cstr(out_code, out_cap, "en");
    return 1;
}

typedef BOOL (WINAPI *WinAllowSetFgFn)(DWORD);

static const DWORD WIN32_ASFW_ANY = 0xFFFFFFFFu;

b32 os_fs_abs_path(const char *path, char *out, isize cap) {
    if (out && cap > 0) out[0] = 0;
    if (!path || !path[0] || !out || cap <= 1) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wsrc = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wabs = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    b32 ok = 0;
    if (win32_utf8_to_wide(path, cstr_len(path), wsrc, WIN32_PATH_CAP) > 0) {
        DWORD n = win32_get_full_path_name_w(wsrc, WIN32_PATH_CAP, wabs, 0);
        if (n > 0 && n < (DWORD)WIN32_PATH_CAP) {
            i32 ulen = (i32)win32_wide_to_utf8(wabs, (int)n, out, (int)cap);
            if (ulen > 0) ok = 1;
            else out[0] = 0;
        }
    }
    scratch_end(scratch);
    return ok;
}

void os_allow_focus_handoff(void) {
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (!u32) return;
    WinAllowSetFgFn fn = (WinAllowSetFgFn)(void *)GetProcAddress(u32, "AllowSetForegroundWindow");
    if (fn) (void)fn(WIN32_ASFW_ANY);
}

b32 os_cursor_screen_pos(i32 *out_x, i32 *out_y) {
    POINT pt = {0};
    if (!GetCursorPos(&pt)) return 0;
    if (out_x) *out_x = (i32)pt.x;
    if (out_y) *out_y = (i32)pt.y;
    return 1;
}
