#pragma once

/*
 * Zero-unicows.dll Win95/98/ME Unicode Shim (Pure C11, 100% CRT-Free).
 *
 * On Windows NT/2000/XP/Vista/7/10/11 (!win_is_win9x()), calls native *W APIs directly.
 * On Windows 95/98/ME (win_is_win9x()), transparently converts UTF-16 <-> CP_ACP and
 * dispatches to *A equivalents. Static *W imports exist as exported stubs on Win95/98/ME
 * so PE loading succeeds cleanly without unicows.dll.
 *
 * All multi-KB temporary buffers use the thread-local scratch arena (-Wstack-usage=4096 safe).
 * Zero app-domain references.
 */

static const DWORD WIN32_W9X_VER_BIT = 0x80000000u;

enum {
    WIN32_W9X_ACP_CAP      = 2048,
    WIN32_W9X_CMD_ACP_CAP  = 16384,
    WIN32_W9X_CLS_CAP      = 256,
    WIN32_W9X_FONT_CAP     = 64,
    WIN32_W9X_ASCII_MAX    = 127,
    WIN32_W9X_MB_CAP       = 4,
    WIN32_W9X_BYTE_SHIFT   = 8,
    WIN32_W9X_ACP_PAD      = 4,
    WIN32_W9X_SURR_HI_MIN  = 0xD800u,
    WIN32_W9X_SURR_HI_MAX  = 0xDBFFu,
    WIN32_W9X_SURR_LO_MIN  = 0xDC00u,
    WIN32_W9X_SURR_LO_MAX  = 0xDFFFu,
    WIN32_W9X_SURR_BASE    = 0x10000u,
    WIN32_W9X_SURR_SHIFT   = 10,
    WIN32_W9X_SURR_MASK    = 0x3FFu,
};

/* ---- Pure-C UTF-8 <-> UTF-16 (Works on Win95 RTM where CP_UTF8 is absent) ---- */

static inline isize win32_utf8_to_wide_len(const char *src, isize src_len) {
    if (!src || src_len <= 0) return 0;
    const u8 *p = (const u8 *)src;
    const u8 *end = p + src_len;
    isize n = 0;
    while (p < end) {
        u32 cp = utf8_next(&p, end);
        n += (cp >= (u32)WIN32_W9X_SURR_BASE) ? 2 : 1;
    }
    return n;
}

static inline int win32_utf8_to_wide(const char *src, isize src_len, wchar_t *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    if (!src || src_len <= 0) {
        dst[0] = 0;
        return 0;
    }
    const u8 *p = (const u8 *)src;
    const u8 *end = p + src_len;
    int out = 0;
    int lim = dst_cap - 1;
    while (p < end && out < lim) {
        u32 cp = utf8_next(&p, end);
        if (cp < (u32)WIN32_W9X_SURR_BASE) {
            dst[out++] = (wchar_t)cp;
        } else if (out + 2 <= lim) {
            u32 v = cp - (u32)WIN32_W9X_SURR_BASE;
            dst[out++] = (wchar_t)((u32)WIN32_W9X_SURR_HI_MIN + (v >> WIN32_W9X_SURR_SHIFT));
            dst[out++] = (wchar_t)((u32)WIN32_W9X_SURR_LO_MIN + (v & (u32)WIN32_W9X_SURR_MASK));
        } else {
            break;
        }
    }
    dst[out] = 0;
    return out;
}

static inline isize win32_wide_to_utf8_len(const wchar_t *src, isize src_len) {
    if (!src) return 0;
    isize len = (src_len < 0) ? wstr_len(src) : src_len;
    isize n = 0;
    u8 tmp[UTF8_LEN_4];
    for (isize i = 0; i < len; ++i) {
        u32 cp = (u32)(u16)src[i];
        if (cp >= (u32)WIN32_W9X_SURR_HI_MIN && cp <= (u32)WIN32_W9X_SURR_HI_MAX && i + 1 < len) {
            u32 lo = (u32)(u16)src[i + 1];
            if (lo >= (u32)WIN32_W9X_SURR_LO_MIN && lo <= (u32)WIN32_W9X_SURR_LO_MAX) {
                cp = (u32)WIN32_W9X_SURR_BASE +
                     (((cp - (u32)WIN32_W9X_SURR_HI_MIN) << WIN32_W9X_SURR_SHIFT) |
                      (lo - (u32)WIN32_W9X_SURR_LO_MIN));
                i++;
            }
        }
        n += utf8_encode(cp, tmp);
    }
    return n;
}

static inline int win32_wide_to_utf8(const wchar_t *src, int src_len, char *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    if (!src || src_len == 0) {
        dst[0] = 0;
        return 0;
    }
    isize len = (src_len < 0) ? wstr_len(src) : (isize)src_len;
    int out = 0;
    int lim = dst_cap - 1;
    u8 enc[UTF8_LEN_4];
    for (isize i = 0; i < len; ++i) {
        u32 cp = (u32)(u16)src[i];
        if (cp >= (u32)WIN32_W9X_SURR_HI_MIN && cp <= (u32)WIN32_W9X_SURR_HI_MAX && i + 1 < len) {
            u32 lo = (u32)(u16)src[i + 1];
            if (lo >= (u32)WIN32_W9X_SURR_LO_MIN && lo <= (u32)WIN32_W9X_SURR_LO_MAX) {
                cp = (u32)WIN32_W9X_SURR_BASE +
                     (((cp - (u32)WIN32_W9X_SURR_HI_MIN) << WIN32_W9X_SURR_SHIFT) |
                      (lo - (u32)WIN32_W9X_SURR_LO_MIN));
                i++;
            }
        }
        isize en = utf8_encode(cp, enc);
        if (out + (int)en > lim) break;
        for (isize k = 0; k < en; ++k) dst[out++] = (char)enc[k];
    }
    dst[out] = 0;
    return out;
}

static inline b32 win_is_win9x(void) {
    static b32 s_checked = 0;
    static b32 s_is_w9x = 0;
    if (!s_checked) {
        s_is_w9x = ((GetVersion() & WIN32_W9X_VER_BIT) != 0u) ? 1 : 0;
        s_checked = 1;
    }
    return s_is_w9x;
}

static inline int win32_w_to_acp(const wchar_t *src, char *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    dst[0] = 0;
    if (!src || !src[0]) return 0;
    int n = WideCharToMultiByte(CP_ACP, 0, src, -1, dst, dst_cap, 0, 0);
    if (n <= 0) {
        dst[0] = 0;
        return 0;
    }
    dst[dst_cap - 1] = 0;
    return n - 1;
}

static inline int win32_w_to_acp_n(const wchar_t *src, int src_len, char *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    dst[0] = 0;
    if (!src || src_len == 0) return 0;
    int n = WideCharToMultiByte(CP_ACP, 0, src, src_len, dst, dst_cap - 1, 0, 0);
    if (n < 0) n = 0;
    dst[n] = 0;
    return n;
}

static inline int win32_acp_to_w(const char *src, wchar_t *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    dst[0] = 0;
    if (!src || !src[0]) return 0;
    int n = MultiByteToWideChar(CP_ACP, 0, src, -1, dst, dst_cap);
    if (n <= 0) {
        dst[0] = 0;
        return 0;
    }
    dst[dst_cap - 1] = 0;
    return n - 1;
}

static inline int win32_acp_to_w_n(const char *src, int src_len, wchar_t *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    dst[0] = 0;
    if (!src || src_len == 0) return 0;
    int n = MultiByteToWideChar(CP_ACP, 0, src, src_len, dst, dst_cap - 1);
    if (n < 0) n = 0;
    dst[n] = 0;
    return n;
}

/* ---- User32 Window & Message Wrappers ---- */

static inline ATOM win32_register_class_ex_w(const WNDCLASSEXW *wc) {
    if (!wc) return 0;
    if (!win_is_win9x()) return RegisterClassExW(wc);
    char cls_a[WIN32_W9X_CLS_CAP];
    char menu_a[WIN32_W9X_CLS_CAP];
    WNDCLASSEXA wca;
    mem_zero(&wca, sizeof(wca));
    wca.cbSize = (UINT)sizeof(wca);
    wca.style = wc->style;
    wca.lpfnWndProc = wc->lpfnWndProc;
    wca.cbClsExtra = wc->cbClsExtra;
    wca.cbWndExtra = wc->cbWndExtra;
    wca.hInstance = wc->hInstance;
    wca.hIcon = wc->hIcon;
    wca.hCursor = wc->hCursor;
    wca.hbrBackground = wc->hbrBackground;
    wca.hIconSm = wc->hIconSm;
    if (wc->lpszMenuName) {
        if (IS_INTRESOURCE(wc->lpszMenuName)) {
            wca.lpszMenuName = (LPCSTR)wc->lpszMenuName;
        } else {
            win32_w_to_acp(wc->lpszMenuName, menu_a, WIN32_W9X_CLS_CAP);
            wca.lpszMenuName = menu_a;
        }
    }
    if (wc->lpszClassName) {
        if (IS_INTRESOURCE(wc->lpszClassName)) {
            wca.lpszClassName = (LPCSTR)wc->lpszClassName;
        } else {
            win32_w_to_acp(wc->lpszClassName, cls_a, WIN32_W9X_CLS_CAP);
            wca.lpszClassName = cls_a;
        }
    }
    return RegisterClassExA(&wca);
}

static inline HWND win32_create_window_ex_w(DWORD ex, LPCWSTR cls, LPCWSTR title, DWORD style,
                                            i32 x, i32 y, i32 w, i32 h, HWND parent,
                                            HMENU menu, HINSTANCE hinst, LPVOID param) {
    if (!win_is_win9x()) {
        return CreateWindowExW(ex, cls, title, style, (int)x, (int)y, (int)w, (int)h,
                               parent, menu, hinst, param);
    }
    ArenaTemp sc = scratch_begin(0, 0);
    char *cls_a = 0;
    const char *cls_ptr = 0;
    if (cls) {
        if (IS_INTRESOURCE(cls)) {
            cls_ptr = (const char *)cls;
        } else {
            cls_a = arena_push(sc.arena, char, WIN32_W9X_CLS_CAP);
            win32_w_to_acp(cls, cls_a, WIN32_W9X_CLS_CAP);
            cls_ptr = cls_a;
        }
    }
    char *title_a = 0;
    if (title) {
        title_a = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
        win32_w_to_acp(title, title_a, WIN32_W9X_ACP_CAP);
    }
    HWND res = CreateWindowExA(ex, cls_ptr, title_a, style, (int)x, (int)y, (int)w, (int)h,
                               parent, menu, hinst, param);
    scratch_end(sc);
    return res;
}

static inline LRESULT win32_def_window_proc_w(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return win_is_win9x() ? DefWindowProcA(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

static inline BOOL win32_get_message_w(LPMSG msg, HWND hwnd, UINT mn, UINT mx) {
    return win_is_win9x() ? GetMessageA(msg, hwnd, mn, mx) : GetMessageW(msg, hwnd, mn, mx);
}

static inline BOOL win32_peek_message_w(LPMSG msg, HWND hwnd, UINT mn, UINT mx, UINT rm) {
    return win_is_win9x() ? PeekMessageA(msg, hwnd, mn, mx, rm) : PeekMessageW(msg, hwnd, mn, mx, rm);
}

static inline LRESULT win32_dispatch_message_w(const MSG *msg) {
    return win_is_win9x() ? DispatchMessageA(msg) : DispatchMessageW(msg);
}

static inline BOOL win32_post_message_w(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return win_is_win9x() ? PostMessageA(hwnd, msg, wp, lp) : PostMessageW(hwnd, msg, wp, lp);
}

static inline LRESULT win32_send_message_w(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return win_is_win9x() ? SendMessageA(hwnd, msg, wp, lp) : SendMessageW(hwnd, msg, wp, lp);
}

static inline BOOL win32_set_window_text_w(HWND hwnd, LPCWSTR text) {
    if (!win_is_win9x()) return SetWindowTextW(hwnd, text);
    if (!text || !text[0]) return SetWindowTextA(hwnd, "");
    int need = WideCharToMultiByte(CP_ACP, 0, text, -1, 0, 0, 0, 0);
    if (need <= 0) return SetWindowTextA(hwnd, "");
    char *buf = (char *)os_mem_alloc((usize)need);
    if (!buf) return FALSE;
    WideCharToMultiByte(CP_ACP, 0, text, -1, buf, need, 0, 0);
    buf[need - 1] = 0;
    BOOL ok = SetWindowTextA(hwnd, buf);
    os_mem_free(buf);
    return ok;
}

static inline LONG win32_get_window_long_w(HWND hwnd, i32 idx) {
    return win_is_win9x() ? GetWindowLongA(hwnd, (int)idx) : GetWindowLongW(hwnd, (int)idx);
}

static inline LONG win32_set_window_long_w(HWND hwnd, i32 idx, LONG val) {
    return win_is_win9x() ? SetWindowLongA(hwnd, (int)idx, val) : SetWindowLongW(hwnd, (int)idx, val);
}

static inline LONG_PTR win32_get_window_long_ptr_w(HWND hwnd, i32 idx) {
#ifdef _WIN64
    return win_is_win9x() ? GetWindowLongPtrA(hwnd, (int)idx) : GetWindowLongPtrW(hwnd, (int)idx);
#else
    return (LONG_PTR)(win_is_win9x() ? GetWindowLongA(hwnd, (int)idx) : GetWindowLongW(hwnd, (int)idx));
#endif
}

static inline i32 win32_message_box_w(HWND hwnd, LPCWSTR text, LPCWSTR cap, UINT type) {
    if (!win_is_win9x()) return (i32)MessageBoxW(hwnd, text, cap, type);
    ArenaTemp sc = scratch_begin(0, 0);
    char *ta = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    char *ca = arena_push(sc.arena, char, WIN32_W9X_CLS_CAP);
    win32_w_to_acp(text, ta, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(cap, ca, WIN32_W9X_CLS_CAP);
    i32 r = (i32)MessageBoxA(hwnd, ta, ca, type);
    scratch_end(sc);
    return r;
}

static inline HANDLE win32_load_image_w(HINSTANCE hi, LPCWSTR name, UINT type, i32 cx, i32 cy, UINT flags) {
    if (!win_is_win9x()) return LoadImageW(hi, name, type, (int)cx, (int)cy, flags);
    if (!name || IS_INTRESOURCE(name)) return LoadImageA(hi, (LPCSTR)name, type, (int)cx, (int)cy, flags);
    ArenaTemp sc = scratch_begin(0, 0);
    char *na = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(name, na, WIN32_W9X_ACP_CAP);
    HANDLE h = LoadImageA(hi, na, type, (int)cx, (int)cy, flags);
    scratch_end(sc);
    return h;
}

static inline HCURSOR win32_load_cursor_w(HINSTANCE hi, LPCWSTR name) {
    if (!win_is_win9x()) return LoadCursorW(hi, name);
    if (!name || IS_INTRESOURCE(name)) return LoadCursorA(hi, (LPCSTR)name);
    ArenaTemp sc = scratch_begin(0, 0);
    char *na = arena_push(sc.arena, char, WIN32_W9X_CLS_CAP);
    win32_w_to_acp(name, na, WIN32_W9X_CLS_CAP);
    HCURSOR hc = LoadCursorA(hi, na);
    scratch_end(sc);
    return hc;
}

static inline BOOL win32_system_parameters_info_w(UINT action, UINT param, PVOID pv, UINT winini) {
    return win_is_win9x()
        ? SystemParametersInfoA(action, param, pv, winini)
        : SystemParametersInfoW(action, param, pv, winini);
}

static inline UINT win32_register_clipboard_format_w(LPCWSTR fmt) {
    if (!win_is_win9x()) return RegisterClipboardFormatW(fmt);
    char a[WIN32_W9X_CLS_CAP];
    win32_w_to_acp(fmt, a, WIN32_W9X_CLS_CAP);
    return RegisterClipboardFormatA(a);
}

static inline BOOL win32_enum_display_settings_w(LPCWSTR dev, DWORD mode, DEVMODEW *dm) {
    if (!dm) return FALSE;
    if (!win_is_win9x()) return EnumDisplaySettingsW(dev, mode, dm);
    char dev_a[WIN32_W9X_CLS_CAP];
    const char *dp = 0;
    if (dev && dev[0]) {
        win32_w_to_acp(dev, dev_a, WIN32_W9X_CLS_CAP);
        dp = dev_a;
    }
    DEVMODEA dma;
    mem_zero(&dma, sizeof(dma));
    dma.dmSize = (WORD)sizeof(dma);
    if (!EnumDisplaySettingsA(dp, mode, &dma)) return FALSE;
    dm->dmFields = dma.dmFields;
    dm->dmBitsPerPel = dma.dmBitsPerPel;
    dm->dmPelsWidth = dma.dmPelsWidth;
    dm->dmPelsHeight = dma.dmPelsHeight;
    dm->dmDisplayFrequency = dma.dmDisplayFrequency;
    dm->dmDisplayOrientation = dma.dmDisplayOrientation;
    return TRUE;
}

/* ---- Kernel32 Filesystem, Process & Console Wrappers ---- */

static inline HANDLE win32_create_file_w(LPCWSTR path, DWORD access, DWORD share,
                                         LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                         DWORD flags, HANDLE tmpl) {
    if (!win_is_win9x()) return CreateFileW(path, access, share, sa, disp, flags, tmpl);
    ArenaTemp sc = scratch_begin(0, 0);
    char *pa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(path, pa, WIN32_W9X_ACP_CAP);
    DWORD a_flags = flags & ~(DWORD)FILE_FLAG_BACKUP_SEMANTICS;
    HANDLE h = CreateFileA(pa, access, share, sa, disp, a_flags, tmpl);
    scratch_end(sc);
    return h;
}

static inline void win32_find_data_a_to_w(const WIN32_FIND_DATAA *src, WIN32_FIND_DATAW *dst) {
    mem_zero(dst, sizeof(*dst));
    dst->dwFileAttributes = src->dwFileAttributes;
    dst->ftCreationTime = src->ftCreationTime;
    dst->ftLastAccessTime = src->ftLastAccessTime;
    dst->ftLastWriteTime = src->ftLastWriteTime;
    dst->nFileSizeHigh = src->nFileSizeHigh;
    dst->nFileSizeLow = src->nFileSizeLow;
    dst->dwReserved0 = src->dwReserved0;
    dst->dwReserved1 = src->dwReserved1;
    win32_acp_to_w(src->cFileName, dst->cFileName, MAX_PATH);
    win32_acp_to_w(src->cAlternateFileName, dst->cAlternateFileName, (int)countof(dst->cAlternateFileName));
}

static inline HANDLE win32_find_first_file_w(LPCWSTR pat, WIN32_FIND_DATAW *fd) {
    if (!win_is_win9x()) return FindFirstFileW(pat, fd);
    ArenaTemp sc = scratch_begin(0, 0);
    char *pa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    WIN32_FIND_DATAA *fda = arena_new(sc.arena, WIN32_FIND_DATAA);
    win32_w_to_acp(pat, pa, WIN32_W9X_ACP_CAP);
    HANDLE h = FindFirstFileA(pa, fda);
    if (h != INVALID_HANDLE_VALUE && fd) {
        win32_find_data_a_to_w(fda, fd);
    }
    scratch_end(sc);
    return h;
}

static inline BOOL win32_find_next_file_w(HANDLE h, WIN32_FIND_DATAW *fd) {
    if (!win_is_win9x()) return FindNextFileW(h, fd);
    ArenaTemp sc = scratch_begin(0, 0);
    WIN32_FIND_DATAA *fda = arena_new(sc.arena, WIN32_FIND_DATAA);
    BOOL ok = FindNextFileA(h, fda);
    if (ok && fd) {
        win32_find_data_a_to_w(fda, fd);
    }
    scratch_end(sc);
    return ok;
}

static inline BOOL win32_delete_file_w(LPCWSTR path) {
    if (!win_is_win9x()) return DeleteFileW(path);
    ArenaTemp sc = scratch_begin(0, 0);
    char *pa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(path, pa, WIN32_W9X_ACP_CAP);
    BOOL ok = DeleteFileA(pa);
    scratch_end(sc);
    return ok;
}

static inline BOOL win32_create_directory_w(LPCWSTR path, LPSECURITY_ATTRIBUTES sa) {
    if (!win_is_win9x()) return CreateDirectoryW(path, sa);
    ArenaTemp sc = scratch_begin(0, 0);
    char *pa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(path, pa, WIN32_W9X_ACP_CAP);
    BOOL ok = CreateDirectoryA(pa, sa);
    scratch_end(sc);
    return ok;
}

static inline void win32_mkdir_p_w(const wchar_t *path) {
    if (!path || !path[0]) return;
    ArenaTemp sc = scratch_begin(0, 0);
    wchar_t *tmp = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    wstr_copy(tmp, WIN32_PATH_CAP, path);
    for (wchar_t *p = tmp + 1; *p; ++p) {
        if (*p == L'\\' || *p == L'/') {
            if (p == tmp + 2 && tmp[1] == L':') continue;
            wchar_t sv = *p;
            *p = 0;
            win32_create_directory_w(tmp, 0);
            *p = sv;
        }
    }
    win32_create_directory_w(tmp, 0);
    scratch_end(sc);
}

static inline BOOL win32_copy_file_w(LPCWSTR src, LPCWSTR dst, BOOL fail_if_exists) {
    if (!win_is_win9x()) return CopyFileW(src, dst, fail_if_exists);
    ArenaTemp sc = scratch_begin(0, 0);
    char *sa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    char *da = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(src, sa, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(dst, da, WIN32_W9X_ACP_CAP);
    BOOL ok = CopyFileA(sa, da, fail_if_exists);
    scratch_end(sc);
    return ok;
}

static inline DWORD win32_get_file_attributes_w(LPCWSTR path) {
    if (!win_is_win9x()) return GetFileAttributesW(path);
    ArenaTemp sc = scratch_begin(0, 0);
    char *pa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(path, pa, WIN32_W9X_ACP_CAP);
    DWORD attr = GetFileAttributesA(pa);
    scratch_end(sc);
    return attr;
}

static inline DWORD win32_get_full_path_name_w(LPCWSTR src, DWORD cap, LPWSTR dst, LPWSTR *file_part) {
    if (!win_is_win9x()) return GetFullPathNameW(src, cap, dst, file_part);
    if (file_part) *file_part = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *sa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    char *da = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(src, sa, WIN32_W9X_ACP_CAP);
    DWORD n = GetFullPathNameA(sa, (DWORD)WIN32_W9X_ACP_CAP, da, 0);
    DWORD out_n = 0;
    if (n > 0 && n < (DWORD)WIN32_W9X_ACP_CAP) {
        out_n = (DWORD)win32_acp_to_w(da, dst, (int)cap);
    }
    scratch_end(sc);
    return out_n;
}

static inline DWORD win32_get_current_directory_w(DWORD cap, LPWSTR dst) {
    if (!win_is_win9x()) return GetCurrentDirectoryW(cap, dst);
    ArenaTemp sc = scratch_begin(0, 0);
    char *da = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    DWORD n = GetCurrentDirectoryA((DWORD)WIN32_W9X_ACP_CAP, da);
    DWORD out_n = 0;
    if (n > 0 && n < (DWORD)WIN32_W9X_ACP_CAP) {
        out_n = (DWORD)win32_acp_to_w(da, dst, (int)cap);
    }
    scratch_end(sc);
    return out_n;
}

static inline DWORD win32_get_temp_path_w(DWORD cap, LPWSTR dst) {
    if (!win_is_win9x()) return GetTempPathW(cap, dst);
    ArenaTemp sc = scratch_begin(0, 0);
    char *da = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    DWORD n = GetTempPathA((DWORD)WIN32_W9X_ACP_CAP, da);
    DWORD out_n = 0;
    if (n > 0 && n < (DWORD)WIN32_W9X_ACP_CAP) {
        out_n = (DWORD)win32_acp_to_w(da, dst, (int)cap);
    }
    scratch_end(sc);
    return out_n;
}

static inline DWORD win32_get_module_file_name_w(HMODULE hm, LPWSTR dst, DWORD cap) {
    if (!win_is_win9x()) return GetModuleFileNameW(hm, dst, cap);
    char da[WIN32_PATH_CAP];
    DWORD n = GetModuleFileNameA(hm, da, (DWORD)WIN32_PATH_CAP);
    if (n == 0 || n >= (DWORD)WIN32_PATH_CAP) return 0;
    da[n] = 0;
    return (DWORD)win32_acp_to_w(da, dst, (int)cap);
}

static inline DWORD win32_get_environment_variable_w(LPCWSTR name, LPWSTR dst, DWORD cap) {
    if (!win_is_win9x()) return GetEnvironmentVariableW(name, dst, cap);
    ArenaTemp sc = scratch_begin(0, 0);
    char *na = arena_push(sc.arena, char, WIN32_W9X_CLS_CAP);
    char *va = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(name, na, WIN32_W9X_CLS_CAP);
    DWORD n = GetEnvironmentVariableA(na, va, (DWORD)WIN32_W9X_ACP_CAP);
    DWORD out_n = 0;
    if (n > 0 && n < (DWORD)WIN32_W9X_ACP_CAP) {
        out_n = (DWORD)win32_acp_to_w(va, dst, (int)cap);
    }
    scratch_end(sc);
    return out_n;
}

static inline HMODULE win32_load_library_w(LPCWSTR name) {
    if (!win_is_win9x()) return LoadLibraryW(name);
    ArenaTemp sc = scratch_begin(0, 0);
    char *na = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(name, na, WIN32_W9X_ACP_CAP);
    HMODULE hm = LoadLibraryA(na);
    scratch_end(sc);
    return hm;
}

static inline BOOL win32_create_process_w(LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa,
                                          LPSECURITY_ATTRIBUTES ta, BOOL inh, DWORD flags,
                                          LPVOID env, LPCWSTR cwd, LPSTARTUPINFOW si,
                                          LPPROCESS_INFORMATION pi) {
    if (!win_is_win9x()) {
        return CreateProcessW(app, cmd, pa, ta, inh, flags, env, cwd, si, pi);
    }
    ArenaTemp sc = scratch_begin(0, 0);
    char *app_a = 0;
    char *cmd_a = 0;
    char *cwd_a = 0;
    if (app && app[0]) {
        app_a = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
        win32_w_to_acp(app, app_a, WIN32_W9X_ACP_CAP);
    }
    if (cmd && cmd[0]) {
        cmd_a = arena_push(sc.arena, char, WIN32_W9X_CMD_ACP_CAP);
        win32_w_to_acp(cmd, cmd_a, WIN32_W9X_CMD_ACP_CAP);
    }
    if (cwd && cwd[0]) {
        cwd_a = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
        win32_w_to_acp(cwd, cwd_a, WIN32_W9X_ACP_CAP);
    }
    STARTUPINFOA sia;
    mem_zero(&sia, sizeof(sia));
    sia.cb = (DWORD)sizeof(sia);
    if (si) {
        sia.dwFlags = si->dwFlags;
        sia.wShowWindow = si->wShowWindow;
        sia.hStdInput = si->hStdInput;
        sia.hStdOutput = si->hStdOutput;
        sia.hStdError = si->hStdError;
    }
    BOOL ok = CreateProcessA(app_a, cmd_a, pa, ta, inh, flags, env, cwd_a, &sia, pi);
    scratch_end(sc);
    return ok;
}

static inline BOOL win32_write_console_w(HANDLE h, const wchar_t *buf, DWORD len, DWORD *written) {
    if (!win_is_win9x()) return WriteConsoleW(h, buf, len, written, 0);
    ArenaTemp sc = scratch_begin(0, 0);
    int cap = (int)len * 2 + WIN32_W9X_ACP_PAD;
    char *abuf = arena_push(sc.arena, char, (isize)cap);
    int n = win32_w_to_acp_n(buf, (int)len, abuf, cap);
    DWORD wr = 0;
    BOOL ok = (n > 0) ? WriteConsoleA(h, abuf, (DWORD)n, &wr, 0) : TRUE;
    if (written) *written = ok ? len : 0;
    scratch_end(sc);
    return ok;
}

/* ---- Shell32 Wrappers ---- */

static inline HINSTANCE win32_shell_execute_w(HWND hwnd, LPCWSTR op, LPCWSTR file,
                                              LPCWSTR params, LPCWSTR dir, i32 show) {
    if (!win_is_win9x()) return ShellExecuteW(hwnd, op, file, params, dir, (int)show);
    ArenaTemp sc = scratch_begin(0, 0);
    char *op_a = 0;
    char *file_a = 0;
    char *par_a = 0;
    char *dir_a = 0;
    if (op) {
        op_a = arena_push(sc.arena, char, WIN32_W9X_CLS_CAP);
        win32_w_to_acp(op, op_a, WIN32_W9X_CLS_CAP);
    }
    if (file) {
        file_a = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
        win32_w_to_acp(file, file_a, WIN32_W9X_ACP_CAP);
    }
    if (params) {
        par_a = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
        win32_w_to_acp(params, par_a, WIN32_W9X_ACP_CAP);
    }
    if (dir) {
        dir_a = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
        win32_w_to_acp(dir, dir_a, WIN32_W9X_ACP_CAP);
    }
    HINSTANCE res = ShellExecuteA(hwnd, op_a, file_a, par_a, dir_a, (int)show);
    scratch_end(sc);
    return res;
}

static inline UINT win32_drag_query_file_w(HDROP hdrop, UINT idx, LPWSTR buf, UINT cch) {
    if (!win_is_win9x()) return DragQueryFileW(hdrop, idx, buf, cch);
    if (!buf || cch == 0) return DragQueryFileA(hdrop, idx, 0, 0);
    ArenaTemp sc = scratch_begin(0, 0);
    char *abuf = arena_push(sc.arena, char, (isize)cch * 2 + WIN32_W9X_ACP_PAD);
    UINT n = DragQueryFileA(hdrop, idx, abuf, cch * 2 + 2);
    UINT out_n = 0;
    if (n > 0) {
        out_n = (UINT)win32_acp_to_w(abuf, buf, (int)cch);
    }
    scratch_end(sc);
    return out_n;
}

/* ---- GDI32 Font Wrappers ---- */

static inline HFONT win32_create_font_indirect_w(const LOGFONTW *lfw) {
    if (!lfw) return 0;
    if (!win_is_win9x()) return CreateFontIndirectW(lfw);
    LOGFONTA lfa;
    mem_zero(&lfa, sizeof(lfa));
    lfa.lfHeight = lfw->lfHeight;
    lfa.lfWidth = lfw->lfWidth;
    lfa.lfEscapement = lfw->lfEscapement;
    lfa.lfOrientation = lfw->lfOrientation;
    lfa.lfWeight = lfw->lfWeight;
    lfa.lfItalic = lfw->lfItalic;
    lfa.lfUnderline = lfw->lfUnderline;
    lfa.lfStrikeOut = lfw->lfStrikeOut;
    lfa.lfCharSet = lfw->lfCharSet;
    lfa.lfOutPrecision = lfw->lfOutPrecision;
    lfa.lfClipPrecision = lfw->lfClipPrecision;
    lfa.lfQuality = lfw->lfQuality;
    lfa.lfPitchAndFamily = lfw->lfPitchAndFamily;
    win32_w_to_acp(lfw->lfFaceName, lfa.lfFaceName, LF_FACESIZE);
    return CreateFontIndirectA(&lfa);
}

static inline BOOL win32_get_text_metrics_w(HDC dc, TEXTMETRICW *tmw) {
    if (!tmw) return FALSE;
    if (!win_is_win9x()) return GetTextMetricsW(dc, tmw);
    TEXTMETRICA tma;
    mem_zero(&tma, sizeof(tma));
    if (!GetTextMetricsA(dc, &tma)) return FALSE;
    mem_zero(tmw, sizeof(*tmw));
    tmw->tmHeight = tma.tmHeight;
    tmw->tmAscent = tma.tmAscent;
    tmw->tmDescent = tma.tmDescent;
    tmw->tmInternalLeading = tma.tmInternalLeading;
    tmw->tmExternalLeading = tma.tmExternalLeading;
    tmw->tmAveCharWidth = tma.tmAveCharWidth;
    tmw->tmMaxCharWidth = tma.tmMaxCharWidth;
    tmw->tmWeight = tma.tmWeight;
    tmw->tmOverhang = tma.tmOverhang;
    tmw->tmDigitizedAspectX = tma.tmDigitizedAspectX;
    tmw->tmDigitizedAspectY = tma.tmDigitizedAspectY;
    tmw->tmItalic = tma.tmItalic;
    tmw->tmUnderlined = tma.tmUnderlined;
    tmw->tmStruckOut = tma.tmStruckOut;
    tmw->tmPitchAndFamily = tma.tmPitchAndFamily;
    tmw->tmCharSet = tma.tmCharSet;
    return TRUE;
}

static inline DWORD win32_get_glyph_outline_w(HDC dc, UINT ch, UINT fmt, GLYPHMETRICS *gm,
                                              DWORD cb, LPVOID buf, const MAT2 *mat) {
    if (!win_is_win9x()) return GetGlyphOutlineW(dc, ch, fmt, gm, cb, buf, mat);
    UINT ach = ch;
    if ((fmt & GGO_GLYPH_INDEX) == 0u && ch > (UINT)WIN32_W9X_ASCII_MAX) {
        wchar_t wc = (wchar_t)ch;
        char mb[WIN32_W9X_MB_CAP] = {0};
        int n = WideCharToMultiByte(CP_ACP, 0, &wc, 1, mb, (int)sizeof(mb), 0, 0);
        if (n == 1) ach = (UINT)(u8)mb[0];
        else if (n == 2) ach = ((UINT)(u8)mb[0] << WIN32_W9X_BYTE_SHIFT) | (UINT)(u8)mb[1];
    }
    return GetGlyphOutlineA(dc, ach, fmt, gm, cb, buf, mat);
}

static inline DWORD win32_get_kerning_pairs_w(HDC dc, DWORD n, KERNINGPAIR *pairs) {
    return win_is_win9x() ? GetKerningPairsA(dc, n, pairs) : GetKerningPairsW(dc, n, pairs);
}

typedef int (CALLBACK *Win32EnumFontWFn)(const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM);

typedef struct {
    Win32EnumFontWFn cb;
    LPARAM           lp;
} Win32EnumFontThunkCtx;

static int CALLBACK win32_enum_font_a_thunk(const LOGFONTA *lfa, const TEXTMETRICA *tma,
                                            DWORD font_type, LPARAM lp) {
    Win32EnumFontThunkCtx *ctx = (Win32EnumFontThunkCtx *)lp;
    if (!ctx || !ctx->cb || !lfa) return 0;
    LOGFONTW lfw;
    mem_zero(&lfw, sizeof(lfw));
    lfw.lfHeight = lfa->lfHeight;
    lfw.lfWeight = lfa->lfWeight;
    lfw.lfItalic = lfa->lfItalic;
    lfw.lfCharSet = lfa->lfCharSet;
    lfw.lfPitchAndFamily = lfa->lfPitchAndFamily;
    win32_acp_to_w(lfa->lfFaceName, lfw.lfFaceName, LF_FACESIZE);
    TEXTMETRICW tmw;
    mem_zero(&tmw, sizeof(tmw));
    if (tma) {
        tmw.tmHeight = tma->tmHeight;
        tmw.tmAscent = tma->tmAscent;
        tmw.tmDescent = tma->tmDescent;
    }
    return ctx->cb(&lfw, &tmw, font_type, ctx->lp);
}

static inline int win32_enum_font_families_ex_w(HDC dc, LOGFONTW *lfw, Win32EnumFontWFn cb, LPARAM lp) {
    if (!lfw || !cb) return 0;
    if (!win_is_win9x()) {
        return EnumFontFamiliesExW(dc, lfw, (FONTENUMPROCW)cb, lp, 0);
    }
    LOGFONTA lfa;
    mem_zero(&lfa, sizeof(lfa));
    lfa.lfCharSet = lfw->lfCharSet;
    lfa.lfPitchAndFamily = lfw->lfPitchAndFamily;
    win32_w_to_acp(lfw->lfFaceName, lfa.lfFaceName, LF_FACESIZE);
    Win32EnumFontThunkCtx thunk = { cb, lp };
    return EnumFontFamiliesExA(dc, &lfa, (FONTENUMPROCA)win32_enum_font_a_thunk, (LPARAM)&thunk, 0);
}
