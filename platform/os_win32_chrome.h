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

enum {
    WIN32_TOP_RESIZE_MIN  = 4,
    WIN32_TOP_RESIZE_MAX  = 6,
    WIN32_CORNER_RESIZE_W = 12,
    WIN32_MIN_TRACK_W     = 480,
    WIN32_MIN_TRACK_H     = 320,
    WIN32_WM_TOGGLE_FS    = WM_APP + 1,
    WIN32_IDC_SCROLL_NS     = 32653,
    WIN32_IDC_SCROLL_UP     = 32655,
    WIN32_IDC_SCROLL_DN     = 32656,
    WIN32_OLD_SUFFIX_MARGIN = 5,
    WIN32_DND_MAX_PATHS     = 16,
    WIN32_DND_MAX_WCHARS    = 32768,
};

static const UINT WIN32_DND_QUERY_COUNT = 0xFFFFFFFFu;

#define WIN32_DPI_CTX_PMV2 ((HANDLE)(isize)-4)

static void win32_cleanup_old_exe(void) {
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wold = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    DWORD exe_n = GetModuleFileNameW(0, wold, WIN32_PATH_CAP);
    if (exe_n > 0 && exe_n + WIN32_OLD_SUFFIX_MARGIN < WIN32_PATH_CAP) {
        wstr_append(wold, WIN32_PATH_CAP, L".old");
        DeleteFileW(wold);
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

static void win32_dwm_ensure_loaded(void) {
    if (!g_win.dwm_dll) {
        g_win.dwm_dll = LoadLibraryA("dwmapi.dll");
    }
    if (g_win.dwm_dll) {
        if (!g_win.dwm_flush) {
            g_win.dwm_flush = (HRESULT (WINAPI *)(void))(void *)GetProcAddress(g_win.dwm_dll, "DwmFlush");
        }
        if (!g_win.dwm_extend_frame_raw) {
            g_win.dwm_extend_frame_raw = (void *)GetProcAddress(
                g_win.dwm_dll, "DwmExtendFrameIntoClientArea");
        }
    }
}

static void win32_apply_custom_frame(HWND hwnd) {
    if (!hwnd || !g_win.custom_chrome || g_win.fullscreen) return;
    win32_dwm_ensure_loaded();
    if (g_win.dwm_extend_frame_raw) {
        WinDwmExtendFrameFn fn = (WinDwmExtendFrameFn)g_win.dwm_extend_frame_raw;
        WinDwmMargins m = { 0, 0, 1, 0 };
        fn(hwnd, &m);
    }
    SetWindowPos(hwnd, 0, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void win32_calc_frame_size(i32 *out_w, i32 *out_h) {
    RECT adj = { 0, 0, 0, 0 };
    AdjustWindowRect(&adj, WS_OVERLAPPEDWINDOW, FALSE);
    if (out_w) *out_w = (i32)(adj.right - adj.left);
    if (out_h) *out_h = g_win.custom_chrome ? (i32)adj.bottom : (i32)(adj.bottom - adj.top);
}

static b32 win32_handle_nccalcsize(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    if (!g_win.custom_chrome || g_win.fullscreen || wp != TRUE) return 0;
    NCCALCSIZE_PARAMS *ncp = (NCCALCSIZE_PARAMS *)lp;
    RECT orig = ncp->rgrc[0];
    LRESULT def_rc = DefWindowProcW(hwnd, WM_NCCALCSIZE, wp, lp);
    if (def_rc != 0) {
        *out_res = def_rc;
        return 1;
    }
    if (IsZoomed(hwnd)) {
        i32 fy = (i32)GetSystemMetrics(SM_CYFRAME) + (i32)GetSystemMetrics(SM_CXPADDEDBORDER);
        ncp->rgrc[0].top = orig.top + fy;
    } else {
        ncp->rgrc[0].top = orig.top;
    }
    *out_res = 0;
    return 1;
}

static b32 win32_handle_nchittest(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    if (!g_win.custom_chrome || g_win.fullscreen) return 0;
    LRESULT hit = DefWindowProcW(hwnd, WM_NCHITTEST, wp, lp);
    if (hit != HTCLIENT) {
        *out_res = hit;
        return 1;
    }
    POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
    ScreenToClient(hwnd, &pt);

    if (!IsZoomed(hwnd)) {
        i32 top_b = (i32)GetSystemMetrics(SM_CYFRAME) + (i32)GetSystemMetrics(SM_CXPADDEDBORDER);
        top_b = i32_clamp(WIN32_TOP_RESIZE_MIN, top_b, WIN32_TOP_RESIZE_MAX);
        if (pt.y >= 0 && pt.y < top_b) {
            if (pt.x < WIN32_CORNER_RESIZE_W) {
                *out_res = HTTOPLEFT;
            } else if (pt.x >= g_win.fb_w - WIN32_CORNER_RESIZE_W) {
                *out_res = HTTOPRIGHT;
            } else {
                *out_res = HTTOP;
            }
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

void os_window_set_custom_chrome(b32 enabled) {
    g_want_custom_chrome = enabled ? 1 : 0;
}

b32 os_window_has_custom_chrome(void) {
    return (g_win.hwnd ? g_win.custom_chrome : g_want_custom_chrome) ? 1 : 0;
}

void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    g_win.cap_x = x;
    g_win.cap_y = y;
    g_win.cap_w = i32_max(0, w);
    g_win.cap_h = i32_max(0, h);
}

void os_window_minimize(void) {
    if (!g_win.hwnd) return;
    if (GetCapture() == g_win.hwnd) ReleaseCapture();
    PostMessageW(g_win.hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

void os_window_toggle_maximize(void) {
    if (!g_win.hwnd) return;
    if (g_win.fullscreen) {
        os_window_toggle_fullscreen();
        return;
    }
    if (GetCapture() == g_win.hwnd) ReleaseCapture();
    PostMessageW(g_win.hwnd, WM_SYSCOMMAND, IsZoomed(g_win.hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
    g_win.exposed = 1;
}

b32 os_window_is_maximized(void) {
    return (g_win.hwnd && !g_win.fullscreen && IsZoomed(g_win.hwnd)) ? 1 : 0;
}

b32 os_mem_info(OS_MemInfo *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    PROCESS_MEMORY_COUNTERS_EX pmc = {0};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc))) {
        u64 rss = (u64)pmc.WorkingSetSize;
        u64 priv = (u64)pmc.PrivateUsage;
        u64 priv_ws = priv < rss ? priv : rss;
        out->rss_bytes = rss;
        out->private_bytes = priv_ws;
        out->shared_bytes = rss > priv_ws ? (rss - priv_ws) : 0;
        out->has_split = 1;
        return 1;
    }
    return 0;
}

f64 os_rss_mb(void) {
    OS_MemInfo info = {0};
    if (os_mem_info(&info)) {
        return (f64)info.rss_bytes / WIN32_BYTES_PER_MB;
    }
    return 0.0;
}

u64 os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    i32 n = (g_win.dib && g_win.pixels && g_win.fb_w > 0 && g_win.fb_h > 0) ? 1 : 0;
    if (out_buf_count) *out_buf_count = n;
    if (out_w) *out_w = g_win.fb_w;
    if (out_h) *out_h = g_win.fb_h;
    if (n <= 0) return 0;
    return (u64)g_win.fb_w * (u64)g_win.fb_h * (u64)sizeof(u32);
}

void os_window_prewarm(void) {
}

b32 os_window_fb_preserved(void) {
    return (g_win.dib && g_win.pixels && !g_win.fb_dirty_full) ? 1 : 0;
}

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
            i32 x0 = i32_clamp(0, rects[i].x, g_win.fb_w);
            i32 y0 = i32_clamp(0, rects[i].y, g_win.fb_h);
            i32 x1 = i32_clamp(x0, rects[i].x + rects[i].w, g_win.fb_w);
            i32 y1 = i32_clamp(y0, rects[i].y + rects[i].h, g_win.fb_h);
            if (x1 > x0 && y1 > y0) {
                BitBlt(hdc, x0, y0, x1 - x0, y1 - y0, g_win.mem_dc, x0, y0, SRCCOPY);
            }
        }
    }
    ReleaseDC(g_win.hwnd, hdc);
}

static b32 win32_wait_vsync_fallback(void) {
    static const f32 WIN32_MS_PER_SEC = 1000.0f;
    f32 hz = (g_win.refresh_hz > 1.0f) ? g_win.refresh_hz : WIN32_REFRESH_DEF_HZ;
    DWORD ms = (DWORD)(WIN32_MS_PER_SEC / hz);
    if (ms < 1) ms = 1;
    if (g_win.wake_ev) {
        return (MsgWaitForMultipleObjects(1, &g_win.wake_ev, FALSE, ms, QS_ALLINPUT) == WAIT_TIMEOUT) ? 1 : 0;
    }
    Sleep(ms);
    return 1;
}

static b32 win32_wait_vsync_impl(void) {
    static const f64 WIN32_DWM_MIN_WAIT_SEC = 0.001;
    MSG msg = {0};
    if (PeekMessageW(&msg, 0, 0, 0, PM_NOREMOVE)) return 0;
    if (g_win.wake_ev && WaitForSingleObject(g_win.wake_ev, 0) == WAIT_OBJECT_0) return 0;
    win32_dwm_ensure_loaded();
    if (g_win.dwm_flush) {
        f64 t0 = os_now_sec();
        if (g_win.dwm_flush() == S_OK && (os_now_sec() - t0) >= WIN32_DWM_MIN_WAIT_SEC) {
            return 1;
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
    win32_dnd_init();
}

static void win32_chrome_shutdown(void) {
    win32_dnd_shutdown();
    if (g_win.dwm_dll) {
        FreeLibrary(g_win.dwm_dll);
        g_win.dwm_dll = 0;
    }
}

static b32 win32_dnd_has_files(void) {
    return (g_win_dnd.count > 0) ? 1 : 0;
}

static void win32_dnd_fill_input(OS_Input *inp) {
    inp->drag_hovering = g_win_dnd.hovering;
    inp->has_dropped_files = win32_dnd_has_files();
    inp->has_dropped_text = (g_win_dnd.dropped_text && g_win_dnd.dropped_text_len > 0) ? 1 : 0;
}

static void win32_dnd_ingest_hdrop(HDROP hdrop, b32 finish_hdrop) {
    if (!hdrop) return;
    UINT total = DragQueryFileW(hdrop, WIN32_DND_QUERY_COUNT, 0, 0);
    for (UINT i = 0; i < total && g_win_dnd.count < WIN32_DND_MAX_PATHS; ++i) {
        UINT wlen = DragQueryFileW(hdrop, i, 0, 0);
        if (wlen == 0 || wlen >= (UINT)WIN32_DND_MAX_WCHARS) continue;
        wchar_t *wbuf = (wchar_t *)os_mem_alloc(((usize)wlen + 1u) * sizeof(wchar_t));
        if (!wbuf) break;
        UINT got = DragQueryFileW(hdrop, i, wbuf, wlen + 1u);
        if (got > 0) {
            int need = WideCharToMultiByte(CP_UTF8, 0, wbuf, (int)got, 0, 0, 0, 0);
            if (need > 0) {
                char *ubuf = (char *)os_mem_alloc((usize)need + 1u);
                if (ubuf) {
                    int wrote = WideCharToMultiByte(CP_UTF8, 0, wbuf, (int)got, ubuf, need, 0, 0);
                    if (wrote > 0) {
                        ubuf[wrote] = 0;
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

static void win32_dnd_handle_drop(HDROP hdrop) {
    win32_dnd_ingest_hdrop(hdrop, 1);
}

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

void os_open_folder(const char *dir_path) {
    if (!dir_path || !dir_path[0]) return;
    wchar_t *wdir = (wchar_t *)os_mem_alloc((usize)WIN32_PATH_CAP * sizeof(wchar_t));
    if (!wdir) return;
    win32_utf8_to_wide(dir_path, cstr_len(dir_path), wdir, WIN32_PATH_CAP);
    DWORD attr = GetFileAttributesW(wdir);
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        ShellExecuteW(0, L"open", wdir, 0, 0, SW_SHOWNORMAL);
    }
    os_mem_free(wdir);
}

void os_open_path(const char *path) {
    if (!path || !path[0]) return;
    wchar_t *wpath = (wchar_t *)os_mem_alloc((usize)WIN32_PATH_CAP * sizeof(wchar_t));
    if (!wpath) return;
    win32_utf8_to_wide(path, cstr_len(path), wpath, WIN32_PATH_CAP);
    DWORD attr = GetFileAttributesW(wpath);
    if (attr != INVALID_FILE_ATTRIBUTES) {
        ShellExecuteW(0, L"open", wpath, 0, 0, SW_SHOWNORMAL);
    }
    os_mem_free(wpath);
}

b32 os_get_home_dir(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    DWORD n = GetEnvironmentVariableA("USERPROFILE", out, (DWORD)cap);
    if (n > 0 && (isize)n < cap) return 1;
    out[0] = 0;
    return 0;
}

#include "platform/os_win32_ipc.h"
#include "platform/os_win32_assoc.h"
