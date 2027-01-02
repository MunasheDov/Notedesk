#pragma once

/*
 * platform/os_win32_chrome.h — Native Win32 Borderless Custom Chrome (DWM + WM_NCCALCSIZE).
 * Included by platform/os_win32_window.c so each file stays cleanly under 1,000 LOC.
 * Preserves Aero Snap, DWM drop shadow, native edge resizing, Win+Arrow snap, system menu,
 * and exact maximized work-area Fitts's Law (y=0 reaches tabs and close button cleanly).
 */

#ifndef SM_CXPADDEDBORDER
#define SM_CXPADDEDBORDER 92
#endif
#ifndef WM_DWMCOMPOSITIONCHANGED
#define WM_DWMCOMPOSITIONCHANGED 0x031E
#endif
#ifndef WM_THEMECHANGED
#define WM_THEMECHANGED 0x031A
#endif

enum {
    WIN32_DPI_BASE_INT        = 96,       WIN32_EDGE_RESIZE_MIN     = 4,
    WIN32_EDGE_RESIZE_W       = 6,        WIN32_CORNER_RESIZE_W     = 12,
    WIN32_AUTOHIDE_EDGE_PX    = 2,        WIN32_ICONIC_COORD_MIN    = -30000,
    WIN32_DWMWA_DARK_OLD      = 19,       WIN32_DWMWA_DARK_MODE     = 20,
    WIN32_DWMWA_BORDER_COLOR  = 34,       WIN32_DWMWA_CAPTION_COLOR = 35,
    WIN32_RGB_MASK            = 0xFFu,    WIN32_RGB_SHIFT_G         = 8,
    WIN32_RGB_SHIFT_R         = 16,       WIN32_CAP_DARK_RGB        = 0x1E1E24u,
    WIN32_CAP_LIGHT_RGB       = 0xF3F3F3u, WIN32_MIN_TRACK_W        = 480,
    WIN32_MIN_TRACK_H         = 320,      WIN32_WM_TOGGLE_FS        = WM_APP + 1,
    WIN32_IDC_SCROLL_NS       = 32653,    WIN32_IDC_SCROLL_UP       = 32655,
    WIN32_IDC_SCROLL_DN       = 32656,    WIN32_OLD_SUFFIX_MARGIN   = 5,
    WIN32_DND_MAX_PATHS       = 16,       WIN32_DND_MAX_WCHARS      = 32768,
    WIN32_DWM_SPIN_MAX        = 4,        WIN32_SCHEME_MAX_LEN      = 16,
    WIN32_SCHEME_SL_LEN       = 3,
};

static const UINT WIN32_DND_QUERY_COUNT  = 0xFFFFFFFFu;
static const u32  WIN32_BORDER_NONE      = 0xFFFFFFFFu;
static const u32  WIN32_DWMWA_COLOR_NONE = 0xFFFFFFFEu;
static const u32  WIN32_BG_FILL_DEFAULT  = 0xFF16191Fu;
static const u32  WIN32_XRGB_ALPHA_MASK  = 0xFF000000u;
static const u32  WIN32_XRGB_RGB_MASK    = 0x00FFFFFFu;

static struct {
    b32 is_dark;
    u32 border_rgb;
    b32 has_theme;
} g_win_frame = {0};

#define WIN32_DPI_CTX_PMV2 ((HANDLE)(isize)-4)

static void win32_cleanup_old_exe(void) {
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wexe = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wpat = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wdir = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wdel = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    WIN32_FIND_DATAW *fd = arena_new(scratch.arena, WIN32_FIND_DATAW);
    DWORD exe_n = win32_get_module_file_name_w(0, wexe, WIN32_PATH_CAP);
    if (exe_n > 0 && exe_n + WIN32_OLD_SUFFIX_MARGIN + 2 < WIN32_PATH_CAP) {
        wstr_copy(wpat, WIN32_PATH_CAP, wexe);
        wstr_append(wpat, WIN32_PATH_CAP, L"*.old");
        wstr_copy(wdir, WIN32_PATH_CAP, wexe);
        wchar_t *slash = wstr_find_last_char(wdir, L'\\');
        if (slash) slash[1] = 0;
        else wdir[0] = 0;
        HANDLE fh = win32_find_first_file_w(wpat, fd);
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if ((fd->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && fd->cFileName[0]) {
                    wstr_copy(wdel, WIN32_PATH_CAP, wdir);
                    wstr_append(wdel, WIN32_PATH_CAP, fd->cFileName);
                    win32_delete_file_w(wdel);
                }
            } while (win32_find_next_file_w(fh, fd));
            FindClose(fh);
        }
    }
    scratch_end(scratch);
}

static void win32_enable_dpi_awareness(void) {
    HMODULE u32_mod = GetModuleHandleA("user32.dll");
    if (!u32_mod) return;
    typedef BOOL (WINAPI *SetDpiCtxFn)(HANDLE);
    SetDpiCtxFn ctx_fn = (SetDpiCtxFn)(void *)GetProcAddress(u32_mod, "SetProcessDpiAwarenessContext");
    if (ctx_fn && ctx_fn(WIN32_DPI_CTX_PMV2)) return;
    typedef BOOL (WINAPI *SetDpiFn)(void);
    SetDpiFn fn = (SetDpiFn)(void *)GetProcAddress(u32_mod, "SetProcessDPIAware");
    if (fn) fn();
}

static void win32_init_cursors(void) {
    g_win.cursors[OS_CURSOR_ARROW]       = LoadCursorA(0, IDC_ARROW);
    g_win.cursors[OS_CURSOR_HAND]        = LoadCursorA(0, IDC_HAND);
    g_win.cursors[OS_CURSOR_IBEAM]       = LoadCursorA(0, IDC_IBEAM);
    HCURSOR fallback_ns                  = LoadCursorA(0, IDC_SIZENS);
    g_win.cursors[OS_CURSOR_NS]          = LoadCursorA(0, MAKEINTRESOURCEA(WIN32_IDC_SCROLL_NS));
    g_win.cursors[OS_CURSOR_EW]          = LoadCursorA(0, IDC_SIZEWE);
    g_win.cursors[OS_CURSOR_SCROLL_UP]   = LoadCursorA(0, MAKEINTRESOURCEA(WIN32_IDC_SCROLL_UP));
    g_win.cursors[OS_CURSOR_SCROLL_DOWN] = LoadCursorA(0, MAKEINTRESOURCEA(WIN32_IDC_SCROLL_DN));
    if (!g_win.cursors[OS_CURSOR_NS])          g_win.cursors[OS_CURSOR_NS]          = fallback_ns;
    if (!g_win.cursors[OS_CURSOR_SCROLL_UP])   g_win.cursors[OS_CURSOR_SCROLL_UP]   = fallback_ns;
    if (!g_win.cursors[OS_CURSOR_SCROLL_DOWN]) g_win.cursors[OS_CURSOR_SCROLL_DOWN] = fallback_ns;
}

typedef struct {
    int cxLeftWidth;
    int cxRightWidth;
    int cyTopHeight;
    int cyBottomHeight;
} WinDwmMargins;

typedef HRESULT (WINAPI *WinDwmExtendFrameFn)(HWND, const WinDwmMargins *);
typedef HRESULT (WINAPI *WinDwmSetAttrFn)(HWND, DWORD, const void *, DWORD);

static UINT win32_window_dpi(HWND hwnd) {
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32 && hwnd) {
        typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
        GetDpiForWindowFn wfn = (GetDpiForWindowFn)(void *)GetProcAddress(u32, "GetDpiForWindow");
        if (wfn) {
            UINT dpi = wfn(hwnd);
            if (dpi > 0) return dpi;
        }
    }
    return (UINT)WIN32_DPI_BASE_INT;
}

static i32 win32_system_metric_dpi(HWND hwnd, int idx) {
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32 && hwnd) {
        typedef int (WINAPI *GetSysMetricsForDpiFn)(int, UINT);
        GetSysMetricsForDpiFn fn = (GetSysMetricsForDpiFn)(void *)GetProcAddress(u32, "GetSystemMetricsForDpi");
        if (fn) {
            return (i32)fn(idx, win32_window_dpi(hwnd));
        }
    }
    return (i32)GetSystemMetrics(idx);
}

static i32 win32_scale_dpi(HWND hwnd, i32 px) {
    UINT dpi = win32_window_dpi(hwnd);
    return (i32)(((i64)px * (i64)dpi + (i64)(WIN32_DPI_BASE_INT / 2)) / (i64)WIN32_DPI_BASE_INT);
}

static void win32_dwm_ensure_loaded(void) {
    if (!g_win.dwm_dll) g_win.dwm_dll = LoadLibraryA("dwmapi.dll");
    if (!g_win.dwm_dll) return;
    if (!g_win.dwm_flush) g_win.dwm_flush = (HRESULT (WINAPI *)(void))(void *)GetProcAddress(g_win.dwm_dll, "DwmFlush");
    if (!g_win.dwm_is_comp_enabled) {
        g_win.dwm_is_comp_enabled = (HRESULT (WINAPI *)(BOOL *))(void *)GetProcAddress(g_win.dwm_dll, "DwmIsCompositionEnabled");
    }
    if (!g_win.dwm_extend_frame_raw) g_win.dwm_extend_frame_raw = (void *)GetProcAddress(g_win.dwm_dll, "DwmExtendFrameIntoClientArea");
    if (!g_win.dwm_set_attr_raw) g_win.dwm_set_attr_raw = (void *)GetProcAddress(g_win.dwm_dll, "DwmSetWindowAttribute");
}

static COLORREF win32_rgb_to_colorref(u32 rgb) {
    u32 r = (rgb >> WIN32_RGB_SHIFT_R) & WIN32_RGB_MASK;
    u32 g = (rgb >> WIN32_RGB_SHIFT_G) & WIN32_RGB_MASK;
    u32 b = rgb & WIN32_RGB_MASK;
    return (COLORREF)(r | (g << WIN32_RGB_SHIFT_G) | (b << WIN32_RGB_SHIFT_R));
}

static void win32_apply_frame_theme(HWND hwnd) {
    if (!hwnd || !g_win_frame.has_theme) return;
    win32_dwm_ensure_loaded();
    if (!g_win.dwm_set_attr_raw) return;
    WinDwmSetAttrFn fn = (WinDwmSetAttrFn)g_win.dwm_set_attr_raw;
    BOOL dark = g_win_frame.is_dark ? TRUE : FALSE;
    if (FAILED(fn(hwnd, (DWORD)WIN32_DWMWA_DARK_MODE, &dark, (DWORD)sizeof(dark)))) {
        fn(hwnd, (DWORD)WIN32_DWMWA_DARK_OLD, &dark, (DWORD)sizeof(dark));
    }
    COLORREF bcol = (g_win_frame.border_rgb == WIN32_BORDER_NONE)
        ? (COLORREF)WIN32_DWMWA_COLOR_NONE
        : win32_rgb_to_colorref(g_win_frame.border_rgb);
    fn(hwnd, (DWORD)WIN32_DWMWA_BORDER_COLOR, &bcol, (DWORD)sizeof(bcol));
    u32 cap_rgb = (g_win_frame.border_rgb != WIN32_BORDER_NONE)
        ? g_win_frame.border_rgb
        : (g_win_frame.is_dark ? (u32)WIN32_CAP_DARK_RGB : (u32)WIN32_CAP_LIGHT_RGB);
    COLORREF ccol = win32_rgb_to_colorref(cap_rgb);
    fn(hwnd, (DWORD)WIN32_DWMWA_CAPTION_COLOR, &ccol, (DWORD)sizeof(ccol));
}

void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    g_win_frame.is_dark = is_dark ? 1 : 0;
    g_win_frame.border_rgb = border_rgb;
    g_win_frame.has_theme = 1;
    if (g_win.hwnd) {
        win32_apply_frame_theme(g_win.hwnd);
    }
}

void os_window_set_bg_color(u32 bg_rgb) {
    g_win.bg_fill_xrgb = WIN32_XRGB_ALPHA_MASK | (bg_rgb & WIN32_XRGB_RGB_MASK);
}

void os_window_set_resize_cb(void (*cb)(void *ctx), void *ctx) {
    g_win.resize_cb = cb;
    g_win.resize_ctx = ctx;
}

static void win32_fb_fill_and_preserve(u32 *dst, i32 w, i32 h, const u32 *old_px, i32 old_w, i32 old_h) {
    if (!old_px && g_start_hidden && !g_win.shown) return;
    u32 fill = g_win.bg_fill_xrgb ? g_win.bg_fill_xrgb : WIN32_BG_FILL_DEFAULT;
    usize total = (usize)w * (usize)h;
    for (usize i = 0; i < total; ++i) {
        dst[i] = fill;
    }
    if (old_px && old_w > 0 && old_h > 0) {
        i32 cw = i32_min(old_w, w);
        i32 ch = i32_min(old_h, h);
        usize row_bytes = (usize)cw * sizeof(u32);
        for (i32 y = 0; y < ch; ++y) {
            mem_copy(dst + (usize)y * (usize)w, old_px + (usize)y * (usize)old_w, row_bytes);
        }
    }
}

static b32 win32_invoke_resize_cb(void) {
    if (g_win.resize_cb && !g_win.in_resize_cb) {
        g_win.in_resize_cb = 1;
        g_win.resize_cb(g_win.resize_ctx);
        g_win.in_resize_cb = 0;
        return 1;
    }
    return 0;
}

static void win32_apply_custom_frame(HWND hwnd) {
    if (!hwnd || !g_win.custom_chrome || g_win.fullscreen) return;
    win32_dwm_ensure_loaded();
    if (g_win.dwm_extend_frame_raw) {
        WinDwmExtendFrameFn fn = (WinDwmExtendFrameFn)g_win.dwm_extend_frame_raw;
        WinDwmMargins m = { 0, 0, 1, 0 };
        fn(hwnd, &m);
    }
    win32_apply_frame_theme(hwnd);
    SetWindowPos(hwnd, 0, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void win32_sync_custom_frame(HWND hwnd) {
    if (!hwnd || !g_win.custom_chrome || g_win.fullscreen || g_win.in_frame_sync) return;
    g_win.in_frame_sync = 1;
    win32_apply_custom_frame(hwnd);
    g_win.in_frame_sync = 0;
}

static void win32_calc_frame_size(i32 *out_w, i32 *out_h) {
    if (g_win.custom_chrome) {
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;
        return;
    }
    RECT adj = { 0, 0, 0, 0 };
    AdjustWindowRect(&adj, WS_OVERLAPPEDWINDOW, FALSE);
    if (out_w) *out_w = (i32)(adj.right - adj.left);
    if (out_h) *out_h = (i32)(adj.bottom - adj.top);
}

static void win32_adjust_maximized_rect(HWND hwnd, RECT *r) {
    if (!r || IsIconic(hwnd) || !IsZoomed(hwnd)) return;
    if (r->right <= r->left || r->bottom <= r->top) return;
    if (r->left <= WIN32_ICONIC_COORD_MIN || r->top <= WIN32_ICONIC_COORD_MIN) return;

    HMONITOR mon = win32_monitor_from_rect(r, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {0};
    mi.cbSize = sizeof(mi);
    if (mon && win32_get_monitor_info_w(mon, &mi)) {
        if (r->right <= mi.rcMonitor.left || r->left >= mi.rcMonitor.right ||
            r->bottom <= mi.rcMonitor.top || r->top >= mi.rcMonitor.bottom) {
            return;
        }
        if (r->left   < mi.rcWork.left)   r->left   = mi.rcWork.left;
        if (r->top    < mi.rcWork.top)    r->top    = mi.rcWork.top;
        if (r->right  > mi.rcWork.right)  r->right  = mi.rcWork.right;
        if (r->bottom > mi.rcWork.bottom) r->bottom = mi.rcWork.bottom;
        APPBARDATA abd = {0};
        abd.cbSize = sizeof(abd);
        if ((SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0 &&
            mi.rcWork.left == mi.rcMonitor.left && mi.rcWork.top == mi.rcMonitor.top &&
            mi.rcWork.right == mi.rcMonitor.right && mi.rcWork.bottom == mi.rcMonitor.bottom) {
            for (UINT edge = ABE_LEFT; edge <= ABE_BOTTOM; ++edge) {
                APPBARDATA ea = {0};
                ea.cbSize = sizeof(ea);
                ea.uEdge = edge;
                HWND tb = (HWND)(uptr)SHAppBarMessage(ABM_GETAUTOHIDEBAR, &ea);
                if (tb && win32_monitor_from_window(tb, MONITOR_DEFAULTTONEAREST) == mon) {
                    if (edge == ABE_LEFT)        r->left   += WIN32_AUTOHIDE_EDGE_PX;
                    else if (edge == ABE_TOP)    r->top    += WIN32_AUTOHIDE_EDGE_PX;
                    else if (edge == ABE_RIGHT)  r->right  -= WIN32_AUTOHIDE_EDGE_PX;
                    else if (edge == ABE_BOTTOM) r->bottom -= WIN32_AUTOHIDE_EDGE_PX;
                }
            }
        }
        return;
    }

    i32 fx = win32_system_metric_dpi(hwnd, SM_CXFRAME) +
             win32_system_metric_dpi(hwnd, SM_CXPADDEDBORDER);
    i32 fy = win32_system_metric_dpi(hwnd, SM_CYFRAME) +
             win32_system_metric_dpi(hwnd, SM_CXPADDEDBORDER);
    r->left   += fx;
    r->top    += fy;
    r->right  -= fx;
    r->bottom -= fy;
}

static b32 win32_handle_nccalcsize(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    if (!g_win.custom_chrome || g_win.fullscreen) return 0;
    if (!lp) {
        *out_res = 0;
        return 1;
    }
    RECT *r = (wp == TRUE) ? &((NCCALCSIZE_PARAMS *)lp)->rgrc[0] : (RECT *)lp;
    win32_adjust_maximized_rect(hwnd, r);
    *out_res = 0;
    return 1;
}

static b32 win32_handle_nchittest(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    (void)wp;
    if (!g_win.custom_chrome || g_win.fullscreen) return 0;
    POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
    ScreenToClient(hwnd, &pt);
    RECT cr = {0};
    GetClientRect(hwnd, &cr);
    i32 cw = (i32)(cr.right - cr.left);
    i32 ch = (i32)(cr.bottom - cr.top);

    if (!IsZoomed(hwnd) && cw > 0 && ch > 0) {
        i32 edge = i32_max(WIN32_EDGE_RESIZE_MIN, win32_scale_dpi(hwnd, WIN32_EDGE_RESIZE_W));
        i32 corner = i32_max(edge, win32_scale_dpi(hwnd, WIN32_CORNER_RESIZE_W));
        b32 on_l = (pt.x >= 0 && pt.x < edge);
        b32 on_r = (pt.x < cw && pt.x >= cw - edge);
        b32 on_t = (pt.y >= 0 && pt.y < edge);
        b32 on_b = (pt.y < ch && pt.y >= ch - edge);
        if (on_l || on_r || on_t || on_b) {
            b32 cl = (pt.x < corner);
            b32 cr_hit = (pt.x >= cw - corner);
            b32 ct = (pt.y < corner);
            b32 cb = (pt.y >= ch - corner);
            if ((on_t && cl) || (on_l && ct)) *out_res = HTTOPLEFT;
            else if ((on_t && cr_hit) || (on_r && ct)) *out_res = HTTOPRIGHT;
            else if ((on_b && cr_hit) || (on_r && cb)) *out_res = HTBOTTOMRIGHT;
            else if ((on_b && cl) || (on_l && cb)) *out_res = HTBOTTOMLEFT;
            else if (on_t) *out_res = HTTOP;
            else if (on_r) *out_res = HTRIGHT;
            else if (on_b) *out_res = HTBOTTOM;
            else *out_res = HTLEFT;
            return 1;
        }
    }

    if (g_win.cap_w > 0 && g_win.cap_h > 0 &&
        pt.x >= g_win.cap_x && pt.x < g_win.cap_x + g_win.cap_w &&
        pt.y >= g_win.cap_y && pt.y < g_win.cap_y + g_win.cap_h) {
        *out_res = HTCAPTION;
        return 1;
    }

    *out_res = HTCLIENT;
    return 1;
}

void os_window_set_custom_chrome(b32 enabled) { g_want_custom_chrome = enabled ? 1 : 0; }
b32 os_window_has_custom_chrome(void) { return (g_win.hwnd ? g_win.custom_chrome : g_want_custom_chrome) ? 1 : 0; }

void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    g_win.cap_x = x;
    g_win.cap_y = y;
    g_win.cap_w = i32_max(0, w);
    g_win.cap_h = i32_max(0, h);
}

void os_window_set_start_hidden(b32 hidden) { g_start_hidden = hidden ? 1 : 0; }

static void win32_primary_work_offset(i32 *out_x, i32 *out_y) {
    i32 ox = 0;
    i32 oy = 0;
    POINT orig = { 0, 0 };
    HMONITOR pmon = win32_monitor_from_point(orig, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO pmi = {0};
    pmi.cbSize = sizeof(pmi);
    if (pmon && win32_get_monitor_info_w(pmon, &pmi)) {
        ox = (i32)(pmi.rcWork.left - pmi.rcMonitor.left);
        oy = (i32)(pmi.rcWork.top - pmi.rcMonitor.top);
    }
    if (out_x) *out_x = ox;
    if (out_y) *out_y = oy;
}

static void win32_prepare_show_placement(i32 init_w, i32 init_h, i32 frame_w, i32 frame_h,
                                         i32 *out_dib_w, i32 *out_dib_h) {
    STARTUPINFOA si = {0};
    si.cb = sizeof(si);
    GetStartupInfoA(&si);
    int nshow = (si.dwFlags & STARTF_USESHOWWINDOW) ? (int)si.wShowWindow : SW_SHOWDEFAULT;
    b32 want_max = (g_has_init_placement && g_init_placement.maximized) ? 1 : 0;
    if (g_has_init_placement && g_init_placement.has_pos) {
        WINDOWPLACEMENT wp = {0};
        wp.length = sizeof(wp);
        wp.rcNormalPosition.left   = (LONG)g_init_placement.x;
        wp.rcNormalPosition.top    = (LONG)g_init_placement.y;
        wp.rcNormalPosition.right  = (LONG)(g_init_placement.x + init_w + frame_w);
        wp.rcNormalPosition.bottom = (LONG)(g_init_placement.y + init_h + frame_h);
        if (nshow == SW_SHOWMINIMIZED || nshow == SW_SHOWMINNOACTIVE) {
            wp.flags = want_max ? WPF_RESTORETOMAXIMIZED : 0;
            wp.showCmd = (UINT)nshow;
        } else {
            wp.showCmd = want_max ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        }
        g_win.pending_wp = wp;
        g_win.has_pending_wp = 1;
    } else {
        g_win.pending_show_cmd = want_max ? SW_SHOWMAXIMIZED : (nshow ? nshow : SW_SHOWDEFAULT);
        g_win.has_pending_wp = 0;
    }
    i32 dw = init_w;
    i32 dh = init_h;
    if (want_max) {
        HMONITOR mon = 0;
        if (g_win.has_pending_wp) {
            i32 ox = 0;
            i32 oy = 0;
            win32_primary_work_offset(&ox, &oy);
            RECT sr = {
                g_win.pending_wp.rcNormalPosition.left + ox,
                g_win.pending_wp.rcNormalPosition.top + oy,
                g_win.pending_wp.rcNormalPosition.right + ox,
                g_win.pending_wp.rcNormalPosition.bottom + oy,
            };
            mon = win32_monitor_from_rect(&sr, MONITOR_DEFAULTTONEAREST);
        } else {
            mon = win32_monitor_from_window(g_win.hwnd, MONITOR_DEFAULTTOPRIMARY);
        }
        MONITORINFO mi = {0};
        mi.cbSize = sizeof(mi);
        if (mon && win32_get_monitor_info_w(mon, &mi)) {
            i32 rw = (i32)(mi.rcWork.right - mi.rcWork.left);
            i32 rh = (i32)(mi.rcWork.bottom - mi.rcWork.top);
            if (rw >= WIN32_FB_MIN_DIM && rh >= WIN32_FB_MIN_DIM) {
                dw = rw;
                dh = rh;
            }
        }
    }
    if (out_dib_w) *out_dib_w = dw;
    if (out_dib_h) *out_dib_h = dh;
}

void os_window_show(void) {
    if (!g_win.hwnd || g_win.shown) return;
    g_win.shown = 1;
    g_win.fb_dirty_full = 0;
    if (g_win.has_pending_wp) {
        UINT dpi0 = win32_window_dpi(g_win.hwnd);
        SetWindowPlacement(g_win.hwnd, &g_win.pending_wp);
        if (win32_window_dpi(g_win.hwnd) != dpi0) {
            SetWindowPlacement(g_win.hwnd, &g_win.pending_wp);
        }
    } else {
        ShowWindow(g_win.hwnd, g_win.pending_show_cmd ? g_win.pending_show_cmd : SW_SHOWDEFAULT);
    }
    UpdateWindow(g_win.hwnd);
    GdiFlush();
}

void os_window_minimize(void) {
    if (!g_win.hwnd) return;
    if (GetCapture() == g_win.hwnd) ReleaseCapture();
    mem_zero(g_win.btn_down, sizeof(g_win.btn_down));
    win32_post_message_w(g_win.hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

void os_window_toggle_maximize(void) {
    if (!g_win.hwnd) return;
    mem_zero(g_win.btn_down, sizeof(g_win.btn_down));
    if (g_win.fullscreen) {
        os_window_toggle_fullscreen();
        return;
    }
    if (GetCapture() == g_win.hwnd) ReleaseCapture();
    win32_post_message_w(g_win.hwnd, WM_SYSCOMMAND, IsZoomed(g_win.hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
    g_win.exposed = 1;
}

void os_window_set_initial_placement(const OS_WindowPlacement *placement) {
    if (placement) {
        g_init_placement = *placement;
        g_has_init_placement = 1;
    } else {
        mem_zero(&g_init_placement, sizeof(g_init_placement));
        g_has_init_placement = 0;
    }
}

b32 os_window_get_placement(OS_WindowPlacement *out) {
    if (!out || !g_win.hwnd) return 0;
    WINDOWPLACEMENT wp = {0};
    wp.length = sizeof(wp);
    if (g_win.fullscreen) {
        wp = g_win.fs_prev_placement;
    } else if (!GetWindowPlacement(g_win.hwnd, &wp)) {
        return 0;
    }
    i32 frame_w = 0;
    i32 frame_h = 0;
    win32_calc_frame_size(&frame_w, &frame_h);
    out->x = (i32)wp.rcNormalPosition.left;
    out->y = (i32)wp.rcNormalPosition.top;
    out->w = i32_max(WIN32_FB_MIN_DIM, (i32)(wp.rcNormalPosition.right - wp.rcNormalPosition.left) - frame_w);
    out->h = i32_max(WIN32_FB_MIN_DIM, (i32)(wp.rcNormalPosition.bottom - wp.rcNormalPosition.top) - frame_h);
    out->has_pos = 1;
    out->maximized = (wp.showCmd == SW_SHOWMAXIMIZED ||
                      (wp.showCmd == SW_SHOWMINIMIZED && (wp.flags & WPF_RESTORETOMAXIMIZED))) ? 1 : 0;
    if (out->maximized && !g_win.fullscreen && !IsIconic(g_win.hwnd)) {
        i32 ox = 0;
        i32 oy = 0;
        win32_primary_work_offset(&ox, &oy);
        RECT sr = {
            wp.rcNormalPosition.left + ox,
            wp.rcNormalPosition.top + oy,
            wp.rcNormalPosition.right + ox,
            wp.rcNormalPosition.bottom + oy,
        };
        HMONITOR cur_mon = win32_monitor_from_window(g_win.hwnd, MONITOR_DEFAULTTONEAREST);
        HMONITOR norm_mon = win32_monitor_from_rect(&sr, MONITOR_DEFAULTTONEAREST);
        if (cur_mon && cur_mon != norm_mon) {
            MONITORINFO cmi = {0};
            cmi.cbSize = sizeof(cmi);
            if (win32_get_monitor_info_w(cur_mon, &cmi)) {
                i32 mw = (i32)(cmi.rcWork.right - cmi.rcWork.left);
                i32 mh = (i32)(cmi.rcWork.bottom - cmi.rcWork.top);
                i32 cw = i32_clamp(WIN32_FB_MIN_DIM, out->w, i32_max(WIN32_FB_MIN_DIM, mw - frame_w));
                i32 ch = i32_clamp(WIN32_FB_MIN_DIM, out->h, i32_max(WIN32_FB_MIN_DIM, mh - frame_h));
                out->x = (i32)cmi.rcWork.left - ox + i32_max(0, (mw - (cw + frame_w)) / 2);
                out->y = (i32)cmi.rcWork.top - oy + i32_max(0, (mh - (ch + frame_h)) / 2);
                out->w = cw;
                out->h = ch;
            }
        }
    }
    return 1;
}

/* Raymond Chen's borderless fullscreen toggle (preserves normal/maximized placement & current monitor). */
static void win32_do_toggle_fullscreen(void) {
    if (!g_win.hwnd) return;
    DWORD style = (DWORD)win32_get_window_long_w(g_win.hwnd, GWL_STYLE);
    if (!g_win.fullscreen && (style & WS_OVERLAPPEDWINDOW)) {
        MONITORINFO mi = {0};
        mi.cbSize = sizeof(mi);
        g_win.fs_prev_placement.length = sizeof(g_win.fs_prev_placement);
        if (GetWindowPlacement(g_win.hwnd, &g_win.fs_prev_placement) &&
            win32_get_monitor_info_w(win32_monitor_from_window(g_win.hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            g_win.fullscreen = 1;
            win32_set_window_long_w(g_win.hwnd, GWL_STYLE, (LONG)(style & ~(DWORD)WS_OVERLAPPEDWINDOW));
            SetWindowPos(g_win.hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else if (g_win.fullscreen) {
        g_win.fullscreen = 0;
        win32_set_window_long_w(g_win.hwnd, GWL_STYLE, (LONG)(style | (DWORD)WS_OVERLAPPEDWINDOW));
        SetWindowPlacement(g_win.hwnd, &g_win.fs_prev_placement);
        SetWindowPos(g_win.hwnd, 0, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        if (g_win.custom_chrome) win32_apply_custom_frame(g_win.hwnd);
    }
    g_win.exposed = 1;
}

void os_window_toggle_fullscreen(void) { if (g_win.hwnd) win32_post_message_w(g_win.hwnd, WIN32_WM_TOGGLE_FS, 0, 0); }
b32 os_window_is_fullscreen(void) { return g_win.fullscreen ? 1 : 0; }
b32 os_window_is_maximized(void) { return (g_win.hwnd && !g_win.fullscreen && IsZoomed(g_win.hwnd)) ? 1 : 0; }

b32 os_mem_info(OS_MemInfo *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    Win32ProcMemCountersEx pmc = {0};
    if (win32_get_process_memory_info(GetCurrentProcess(), &pmc)) {
        u64 rss = (u64)pmc.WorkingSetSize;
        u64 priv = (u64)pmc.PrivateUsage;
        u64 priv_ws = priv < rss ? priv : rss;
        out->rss_bytes = rss;
        out->private_bytes = priv_ws;
        out->shared_bytes = rss > priv_ws ? (rss - priv_ws) : 0;
        out->peak_rss_bytes = (u64)pmc.PeakWorkingSetSize;
        out->has_split = (pmc.PrivateUsage > 0) ? 1 : 0;
        return 1;
    }
    return 0;
}

f64 os_rss_mb(void) {
    OS_MemInfo info = {0};
    return os_mem_info(&info) ? ((f64)info.rss_bytes / WIN32_BYTES_PER_MB) : 0.0;
}

u64 os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    i32 n = (g_win.dib && g_win.pixels && g_win.fb_w > 0 && g_win.fb_h > 0) ? 1 : 0;
    if (out_buf_count) *out_buf_count = n;
    if (out_w) *out_w = g_win.fb_w;
    if (out_h) *out_h = g_win.fb_h;
    if (n <= 0) return 0;
    return (u64)g_win.fb_w * (u64)g_win.fb_h * (u64)sizeof(u32);
}

void os_window_prewarm(void) {}
b32 os_window_fb_preserved(void) { return (g_win.dib && g_win.pixels && !g_win.fb_dirty_full) ? 1 : 0; }

void os_window_present_rects(const OS_Rect *rects, isize count) {
    if (!g_win.hwnd || !g_win.mem_dc || !g_win.dib || g_win.fb_w <= 0 || g_win.fb_h <= 0) return;
    HDC hdc = GetDC(g_win.hwnd);
    if (!hdc) return;
    b32 full = (!rects || count <= 0 || g_win.fb_dirty_full) ? 1 : 0;
    if (full) {
        BitBlt(hdc, 0, 0, g_win.fb_w, g_win.fb_h, g_win.mem_dc, 0, 0, SRCCOPY);
        g_win.fb_dirty_full = 0;
    } else {
        for (isize i = 0; i < count; ++i) {
            i32 x0 = 0;
            i32 y0 = 0;
            i32 rw = 0;
            i32 rh = 0;
            if (os_rect_clamp_fb(rects[i].x, rects[i].y, rects[i].w, rects[i].h,
                                 g_win.fb_w, g_win.fb_h, &x0, &y0, &rw, &rh)) {
                BitBlt(hdc, x0, y0, rw, rh, g_win.mem_dc, x0, y0, SRCCOPY);
            }
        }
    }
    ReleaseDC(g_win.hwnd, hdc);
}

static b32 win32_has_urgent_msg(void) {
    MSG msg = {0};
    if (!win32_peek_message_w(&msg, 0, 0, 0, PM_NOREMOVE)) return 0;
    static const UINT kUrgent[] = {
        WM_QUIT, WM_KEYDOWN, WM_SYSKEYDOWN, WM_CHAR,
        WM_LBUTTONDOWN, WM_RBUTTONDOWN, WM_MBUTTONDOWN,
        WM_MOUSEWHEEL, WM_MOUSEHWHEEL,
    };
    for (isize i = 0; i < (isize)countof(kUrgent); ++i) {
        if (msg.message == kUrgent[i]) return 1;
    }
    for (isize i = 0; i < (isize)countof(kUrgent); ++i) {
        if (win32_peek_message_w(&msg, 0, kUrgent[i], kUrgent[i], PM_NOREMOVE)) return 1;
    }
    return 0;
}

static b32 win32_wait_vsync_fallback(void) {
    static const f32 WIN32_MS_PER_SEC = 1000.0f;
    f32 hz = (g_win.refresh_hz > 1.0f) ? g_win.refresh_hz : WIN32_REFRESH_DEF_HZ;
    DWORD ms = (DWORD)(WIN32_MS_PER_SEC / hz);
    if (ms < 1) ms = 1;
    HANDLE handles[WIN32_WAIT_HANDLE_MAX];
    DWORD count = 0;
    if (g_win.wake_ev) handles[count++] = g_win.wake_ev;
    if (g_win.extra_wait_handle && g_win.extra_wait_handle != g_win.wake_ev) {
        handles[count++] = g_win.extra_wait_handle;
    }
    if (count > 0) {
        return (MsgWaitForMultipleObjects(count, handles, FALSE, ms, QS_ALLINPUT) == WAIT_TIMEOUT) ? 1 : 0;
    }
    Sleep(ms);
    return 1;
}

static b32 win32_wait_vsync_impl(void) {
    static const f64 WIN32_DWM_SPIN_SEC = 0.0002;
    if (win32_has_urgent_msg()) return 0;
    if (g_win.wake_ev && WaitForSingleObject(g_win.wake_ev, 0) == WAIT_OBJECT_0) return 0;
    if (g_win.extra_wait_handle && WaitForSingleObject(g_win.extra_wait_handle, 0) == WAIT_OBJECT_0) return 0;
    win32_dwm_ensure_loaded();
    if (g_win.dwm_flush) {
        BOOL comp_enabled = TRUE;
        b32 dwm_ok = (!g_win.dwm_is_comp_enabled ||
                      (SUCCEEDED(g_win.dwm_is_comp_enabled(&comp_enabled)) && comp_enabled)) ? 1 : 0;
        if (dwm_ok) {
            f64 t0 = os_now_sec();
            HRESULT hr = g_win.dwm_flush();
            f64 dt = os_now_sec() - t0;
            if (SUCCEEDED(hr)) {
                if (dt < WIN32_DWM_SPIN_SEC) {
                    if (g_win.dwm_fast_spins <= WIN32_DWM_SPIN_MAX) g_win.dwm_fast_spins++;
                } else {
                    g_win.dwm_fast_spins = 0;
                }
                if (g_win.dwm_fast_spins <= WIN32_DWM_SPIN_MAX) return 1;
            }
        }
    }
    return win32_wait_vsync_fallback();
}

/* ---- Native File & Text Drag-and-Drop (OLE IDropTarget + WM_DROPFILES fallback) ---- */

typedef struct {
    char *utf8;
    isize len;
} Win32DndEntry;

static struct {
    Win32DndEntry entries[WIN32_DND_MAX_PATHS];
    isize         count;
    char         *dropped_text;
    isize         dropped_text_len;
    b32           hovering;
    b32           ole_init;
    b32           drop_registered;
} g_win_dnd;

static void win32_dnd_free_files(void) {
    for (isize i = 0; i < g_win_dnd.count; ++i) {
        os_mem_free(g_win_dnd.entries[i].utf8);
        g_win_dnd.entries[i].utf8 = 0;
        g_win_dnd.entries[i].len = 0;
    }
    g_win_dnd.count = 0;
}

static void win32_dnd_free_text(void) {
    os_mem_free(g_win_dnd.dropped_text);
    g_win_dnd.dropped_text = 0;
    g_win_dnd.dropped_text_len = 0;
}

static void win32_dnd_ingest_hdrop(HDROP hdrop, b32 finish_hdrop);

#include "platform/os_win32_dnd_src.h"

static void win32_dnd_shutdown(void) {
    win32_dnd_free_files();
    win32_dnd_free_text();
    win32_dnd_revoke(g_win.hwnd);
    win32_dnd_uninit_ole();
    g_win_dnd.hovering = 0;
}

static void win32_dnd_init(void) {
    win32_dnd_free_files();
    win32_dnd_free_text();
    g_win_dnd.hovering = 0;
    if (g_win.hwnd) win32_dnd_register_target(g_win.hwnd);
}

static void win32_init_window_hooks(HWND hwnd) {
    if (g_win.custom_chrome) win32_apply_custom_frame(hwnd);
    else win32_apply_frame_theme(hwnd);
    win32_dnd_init();
}

static void win32_chrome_shutdown(void) {
    win32_ime_shutdown();
    win32_dnd_shutdown();
    if (g_win.dwm_dll) {
        FreeLibrary(g_win.dwm_dll);
        g_win.dwm_dll = 0;
    }
}

void os_window_set_extra_wait_fd_ex(i32 fd, b32 want_write) {
    (void)fd;
    (void)want_write;
}
void os_window_set_extra_wait_fd(i32 fd) { os_window_set_extra_wait_fd_ex(fd, 0); }

f32 os_window_refresh_hz(void) {
    if (g_win.refresh_hz > 1.0f) return g_win.refresh_hz;
    f32 hz = WIN32_REFRESH_DEF_HZ;
    HMONITOR mon = g_win.hwnd ? win32_monitor_from_window(g_win.hwnd, MONITOR_DEFAULTTONEAREST) : 0;
    if (mon) {
        MONITORINFOEXW mi = {0};
        mi.cbSize = sizeof(mi);
        if (win32_get_monitor_info_w(mon, (MONITORINFO *)&mi)) {
            DEVMODEW dm = {0};
            dm.dmSize = sizeof(dm);
            if (win32_enum_display_settings_w(mi.szDevice[0] ? mi.szDevice : 0, ENUM_CURRENT_SETTINGS, &dm) &&
                dm.dmDisplayFrequency >= WIN32_REFRESH_MIN_HZ && dm.dmDisplayFrequency <= WIN32_REFRESH_MAX_HZ) {
                hz = (f32)dm.dmDisplayFrequency;
            }
        }
    }
    g_win.refresh_hz = hz;
    return hz;
}

b32 os_window_wait_vsync(void) { return win32_wait_vsync_impl(); }

u32 *os_window_pixels(i32 *out_w, i32 *out_h) {
    if (out_w) *out_w = g_win.fb_w;
    if (out_h) *out_h = g_win.fb_h;
    return g_win.pixels;
}

void os_window_present(void) { os_window_present_rects(0, 0); }
static b32 win32_dnd_has_files(void) { return (g_win_dnd.count > 0) ? 1 : 0; }

static void win32_dnd_fill_input(OS_Input *inp) {
    inp->drag_hovering = g_win_dnd.hovering;
    inp->has_dropped_files = win32_dnd_has_files();
    inp->has_dropped_text = (g_win_dnd.dropped_text && g_win_dnd.dropped_text_len > 0) ? 1 : 0;
}

static void win32_dnd_ingest_hdrop(HDROP hdrop, b32 finish_hdrop) {
    if (!hdrop) return;
    UINT total = win32_drag_query_file_w(hdrop, WIN32_DND_QUERY_COUNT, 0, 0);
    for (UINT i = 0; i < total && g_win_dnd.count < WIN32_DND_MAX_PATHS; ++i) {
        UINT wlen = win32_drag_query_file_w(hdrop, i, 0, 0);
        if (wlen == 0 || wlen >= (UINT)WIN32_DND_MAX_WCHARS) continue;
        wchar_t *wbuf = (wchar_t *)os_mem_alloc(((usize)wlen + 1u) * sizeof(wchar_t));
        if (!wbuf) break;
        UINT got = win32_drag_query_file_w(hdrop, i, wbuf, wlen + 1u);
        if (got > 0) {
            isize need = win32_wide_to_utf8_len(wbuf, (isize)got);
            if (need > 0) {
                char *ubuf = (char *)os_mem_alloc((usize)need + 1u);
                if (ubuf) {
                    int wrote = win32_wide_to_utf8(wbuf, (int)got, ubuf, (int)(need + 1));
                    if (wrote > 0) {
                        g_win_dnd.entries[g_win_dnd.count].utf8 = ubuf;
                        g_win_dnd.entries[g_win_dnd.count].len = (isize)wrote;
                        g_win_dnd.count++;
                    } else {
                        os_mem_free(ubuf);
                    }
                }
            }
        }
        os_mem_free(wbuf);
    }
    if (finish_hdrop) DragFinish(hdrop);
    g_win.exposed = 1;
}

static void win32_dnd_handle_drop(HDROP hdrop) { win32_dnd_ingest_hdrop(hdrop, 1); }

isize os_window_take_dropped_files(Arena *a, Str *out_paths, isize max_paths) {
    isize out_n = 0;
    for (isize idx = 0; idx < g_win_dnd.count && a && out_paths && out_n < max_paths; ++idx) {
        Win32DndEntry *ent = &g_win_dnd.entries[idx];
        if (ent->utf8 && ent->len > 0) {
            out_paths[out_n++] = str_clone(a, str_make(ent->utf8, ent->len));
        }
    }
    win32_dnd_free_files();
    return out_n;
}

Str os_window_take_dropped_text(Arena *a) {
    Str out = STR_EMPTY;
    if (a && g_win_dnd.dropped_text && g_win_dnd.dropped_text_len > 0) {
        out = str_clone(a, str_make(g_win_dnd.dropped_text, g_win_dnd.dropped_text_len));
    }
    win32_dnd_free_text();
    return out;
}

i32 os_utc_offset_sec(void) {
    enum { WIN32_SEC_PER_MIN = 60 };
    TIME_ZONE_INFORMATION tzi;
    mem_zero(&tzi, sizeof(tzi));
    DWORD mode = GetTimeZoneInformation(&tzi);
    LONG bias_min = tzi.Bias;
    if (mode == TIME_ZONE_ID_DAYLIGHT) bias_min += tzi.DaylightBias;
    else if (mode == TIME_ZONE_ID_STANDARD) bias_min += tzi.StandardBias;
    return (i32)(-bias_min * WIN32_SEC_PER_MIN);
}

f32 os_detect_dpi_scale(void) {
    UINT dpi = 0;
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32 && g_win.hwnd) {
        typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
        GetDpiForWindowFn wfn = (GetDpiForWindowFn)(void *)GetProcAddress(u32, "GetDpiForWindow");
        if (wfn) dpi = wfn(g_win.hwnd);
    }
    if (dpi == 0 && u32) {
        typedef UINT (WINAPI *GetDpiForSystemFn)(void);
        GetDpiForSystemFn fn = (GetDpiForSystemFn)(void *)GetProcAddress(u32, "GetDpiForSystem");
        if (fn) dpi = fn();
    }
    if (dpi == 0) {
        HDC dc = GetDC(0);
        if (dc) {
            int lpx = GetDeviceCaps(dc, LOGPIXELSX);
            if (lpx > 0) dpi = (UINT)lpx;
            ReleaseDC(0, dc);
        }
    }
    if (dpi == 0) return 1.0f;
    f32 s = f32_clamp(WIN32_DPI_SCALE_MIN, (f32)dpi / WIN32_DPI_BASE, WIN32_DPI_SCALE_MAX);
    return f32_floor(s * WIN32_DPI_STEP + WIN32_DPI_ROUND_HALF) / WIN32_DPI_STEP;
}

void os_set_window_title(const char *title) {
    if (!title) return;
    if (g_win.hwnd && g_win.title_applied && cstr_eq(g_win.pending_title, title)) return;
    cstr_copy_cstr(g_win.pending_title, (isize)sizeof(g_win.pending_title), title);
    if (g_win.hwnd) {
        g_win.title_applied = 1;
        wchar_t wt[WIN32_TITLE_CAP];
        win32_utf8_to_wide(title, cstr_len(title), wt, WIN32_TITLE_CAP);
        win32_set_window_text_w(g_win.hwnd, wt);
    }
}

void os_set_window_icon(const OS_IconImage *icons, isize count) {
    (void)icons;
    (void)count;
}

void os_set_cursor(OS_Cursor cursor) {
    if (cursor > OS_CURSOR_SCROLL_DOWN) cursor = OS_CURSOR_ARROW;
    if (cursor == g_win.cur_cursor) return;
    g_win.cur_cursor = cursor;
    if (g_win.cursors[cursor]) SetCursor(g_win.cursors[cursor]);
}

static b32 win32_has_no_ctrl(const char *s, b32 reject_space) {
    if (!s || !s[0]) return 0;
    for (const u8 *p = (const u8 *)s; *p; ++p) {
        if ((reject_space ? (*p <= (u8)ASCII_SPACE) : (*p < (u8)ASCII_SPACE)) || *p == (u8)ASCII_DEL) return 0;
    }
    return 1;
}

static b32 win32_url_is_safe(const char *url) {
    if (!win32_has_no_ctrl(url, 1) || url[0] == '-') return 0;
    Str s = str_from_cstr(url);
    if (s.len > STR_URL_MAX_LEN || !ascii_is_alpha(s.data[0])) return 0;
    isize c = 0;
    while (c < s.len && (ascii_is_alnum(s.data[c]) || s.data[c] == '+' || s.data[c] == '-' || s.data[c] == '.')) c++;
    if (c < 2 || c > WIN32_SCHEME_MAX_LEN || c + 1 >= s.len || s.data[c] != ':') return 0;
    Str sch = str_slice(s, 0, c);
    static const char *const kBad[] = { "javascript", "vbscript", "data", "blob" };
    for (isize k = 0; k < countof(kBad); ++k) {
        if (str_eq_nocase(sch, str_from_cstr(kBad[k]))) return 0;
    }
    if (c + WIN32_SCHEME_SL_LEN < s.len && s.data[c + 1] == '/' && s.data[c + 2] == '/') return 1;
    static const char *const kOpq[] = { "mailto", "tel", "magnet", "sms", "geo", "sip", "sips", "ms-settings" };
    for (isize k = 0; k < countof(kOpq); ++k) {
        if (str_eq_nocase(sch, str_from_cstr(kOpq[k]))) return 1;
    }
    return 0;
}

static void win32_shell_open_utf8(const char *s, b32 check_fs, b32 need_dir) {
    wchar_t *ws = (wchar_t *)os_mem_alloc((usize)WIN32_PATH_CAP * sizeof(wchar_t));
    if (!ws) return;
    win32_utf8_to_wide(s, cstr_len(s), ws, WIN32_PATH_CAP);
    b32 ok = 1;
    if (check_fs) {
        DWORD attr = win32_get_file_attributes_w(ws);
        ok = (attr != INVALID_FILE_ATTRIBUTES && (!need_dir || (attr & FILE_ATTRIBUTE_DIRECTORY) != 0)) ? 1 : 0;
    }
    if (ok) win32_shell_execute_w(0, L"open", ws, 0, 0, SW_SHOWNORMAL);
    os_mem_free(ws);
}

void os_open_url(const char *url) { if (win32_url_is_safe(url)) win32_shell_open_utf8(url, 0, 0); }
void os_open_folder(const char *dir_path) { if (win32_has_no_ctrl(dir_path, 0)) win32_shell_open_utf8(dir_path, 1, 1); }
void os_open_path(const char *path) { if (win32_has_no_ctrl(path, 0)) win32_shell_open_utf8(path, 1, 0); }

b32 os_get_home_dir(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    wchar_t *wbuf = (wchar_t *)os_mem_alloc((usize)WIN32_PATH_CAP * sizeof(wchar_t));
    if (!wbuf) {
        out[0] = 0;
        return 0;
    }
    DWORD n = win32_get_environment_variable_w(L"USERPROFILE", wbuf, (DWORD)WIN32_PATH_CAP);
    b32 ok = (n > 0 && n < (DWORD)WIN32_PATH_CAP && win32_wide_to_utf8(wbuf, (isize)n, out, cap) > 0) ? 1 : 0;
    os_mem_free(wbuf);
    if (!ok) out[0] = 0;
    return ok;
}

#include "platform/os_win32_ipc.h"
#include "platform/os_win32_assoc.h"
#include "platform/os_win32_mime.h"
