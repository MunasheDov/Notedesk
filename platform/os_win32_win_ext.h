#pragma once

/*
 * Win32 DPI-Aware Window Icons, Focus, Z-Order Hit-Test & Layered Drag Preview.
 * Included by platform/os_win32_window.c (100% CRT-free, -Wstack-usage=4096 safe).
 */

enum {
    WIN32_DRAG_MAX_DIM     = 1024,
    WIN32_DWMWA_CLOAKED    = 14,
    WIN32_ALPHA_MAX        = 255u,
    WIN32_DRAG_SHIFT_B     = 0u,
    WIN32_DRAG_SHIFT_G     = 8u,
    WIN32_DRAG_SHIFT_R     = 16u,
    WIN32_DRAG_SHIFT_A     = 24u,
    WIN32_BYTE_MASK        = 0xFFu,
    WIN32_DRAG_BPP         = 32,
};

typedef struct {
    HWND    hwnd;
    HDC     mem_dc;
    HBITMAP dib;
    HGDIOBJ orig_dib;
    u32    *pixels;
    i32     w;
    i32     h;
    b32     visible;
    b32     cls_reg;
} Win32DragPreview;

static Win32DragPreview g_win_drag = {0};

static void win32_set_class_icons(WNDCLASSEXW *wc, HINSTANCE hinst) {
    if (!wc) return;
    HICON big = (HICON)win32_load_image_w(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                          0, 0, LR_DEFAULTSIZE | LR_SHARED);
    HICON sm  = (HICON)win32_load_image_w(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                          GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                          LR_SHARED);
    wc->hIcon   = big ? big : LoadIconA(0, IDI_APPLICATION);
    wc->hIconSm = sm ? sm : wc->hIcon;
}

static void win32_apply_window_icons(HWND hwnd) {
    if (!hwnd) return;
    HINSTANCE hinst = GetModuleHandleA(0);
    i32 big_w = win32_system_metric_dpi(hwnd, SM_CXICON);
    i32 big_h = win32_system_metric_dpi(hwnd, SM_CYICON);
    i32 sm_w  = win32_system_metric_dpi(hwnd, SM_CXSMICON);
    i32 sm_h  = win32_system_metric_dpi(hwnd, SM_CYSMICON);

    HICON big = (HICON)win32_load_image_w(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                          big_w, big_h, LR_DEFAULTCOLOR);
    if (big) {
        win32_send_message_w(hwnd, WM_SETICON, ICON_BIG, (LPARAM)big);
        if (g_win.hicon && g_win.hicon != big) DestroyIcon(g_win.hicon);
        g_win.hicon = big;
    }

    HICON sm = (HICON)win32_load_image_w(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                         sm_w, sm_h, LR_DEFAULTCOLOR);
    if (sm) {
        win32_send_message_w(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)sm);
        if (g_win.hicon_sm && g_win.hicon_sm != sm) DestroyIcon(g_win.hicon_sm);
        g_win.hicon_sm = sm;
    }
}

void os_window_focus(void) {
    if (!g_win.hwnd) return;
    if (IsIconic(g_win.hwnd)) {
        ShowWindow(g_win.hwnd, SW_RESTORE);
    } else if (!IsWindowVisible(g_win.hwnd)) {
        if (!g_win.shown) os_window_show();
        else ShowWindow(g_win.hwnd, SW_SHOW);
    }
    BringWindowToTop(g_win.hwnd);
    SetForegroundWindow(g_win.hwnd);
    SetActiveWindow(g_win.hwnd);
}

void os_window_set_pos(i32 screen_x, i32 screen_y) {
    if (!g_win.hwnd) return;
    if (IsZoomed(g_win.hwnd)) ShowWindow(g_win.hwnd, SW_RESTORE);
    SetWindowPos(g_win.hwnd, 0, (int)screen_x, (int)screen_y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

b32 os_window_get_screen_rect(i32 *out_x, i32 *out_y, i32 *out_w, i32 *out_h) {
    if (!g_win.hwnd) return 0;
    RECT r = {0};
    if (!GetWindowRect(g_win.hwnd, &r)) return 0;
    if (out_x) *out_x = (i32)r.left;
    if (out_y) *out_y = (i32)r.top;
    if (out_w) *out_w = (i32)(r.right - r.left);
    if (out_h) *out_h = (i32)(r.bottom - r.top);
    return 1;
}

typedef struct {
    i32 x;
    i32 y;
    u32 hit_pid;
    HRESULT (WINAPI *dwm_get_attr)(HWND, DWORD, PVOID, DWORD);
} Win32ZHitCtx;

static BOOL CALLBACK win32_zhit_enum_cb(HWND hwnd, LPARAM lp) {
    Win32ZHitCtx *ctx = (Win32ZHitCtx *)lp;
    if (!ctx || hwnd == g_win.hwnd || hwnd == g_win_drag.hwnd) return TRUE;
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;
    LONG_PTR ex = win32_get_window_long_ptr_w(hwnd, GWL_EXSTYLE);
    if ((ex & WS_EX_TRANSPARENT) != 0 && (ex & WS_EX_LAYERED) != 0) return TRUE;
    if (ctx->dwm_get_attr) {
        DWORD cloaked = 0;
        if (ctx->dwm_get_attr(hwnd, (DWORD)WIN32_DWMWA_CLOAKED, &cloaked, (DWORD)sizeof(cloaked)) == S_OK &&
            cloaked != 0) {
            return TRUE;
        }
    }
    RECT r = {0};
    if (!GetWindowRect(hwnd, &r) || r.right <= r.left || r.bottom <= r.top) return TRUE;
    if (ctx->x >= (i32)r.left && ctx->x < (i32)r.right &&
        ctx->y >= (i32)r.top && ctx->y < (i32)r.bottom) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        ctx->hit_pid = (u32)pid;
        return FALSE;
    }
    return TRUE;
}

u32 os_window_other_pid_at_screen_pos(i32 screen_x, i32 screen_y) {
    Win32ZHitCtx ctx = {0};
    ctx.x = screen_x;
    ctx.y = screen_y;
    if (g_win.dwm_dll) {
        FARPROC fp = GetProcAddress(g_win.dwm_dll, "DwmGetWindowAttribute");
        mem_copy(&ctx.dwm_get_attr, &fp, sizeof(ctx.dwm_get_attr));
    }
    EnumWindows(win32_zhit_enum_cb, (LPARAM)&ctx);
    return ctx.hit_pid;
}

static void win32_drag_preview_free_dib(void) {
    if (g_win_drag.mem_dc && g_win_drag.orig_dib) {
        SelectObject(g_win_drag.mem_dc, g_win_drag.orig_dib);
        g_win_drag.orig_dib = 0;
    }
    if (g_win_drag.dib) {
        DeleteObject(g_win_drag.dib);
        g_win_drag.dib = 0;
    }
    g_win_drag.pixels = 0;
    g_win_drag.w = 0;
    g_win_drag.h = 0;
}

static void win32_drag_preview_shutdown(void) {
    win32_drag_preview_free_dib();
    if (g_win_drag.mem_dc) {
        DeleteDC(g_win_drag.mem_dc);
        g_win_drag.mem_dc = 0;
    }
    if (g_win_drag.hwnd) {
        DestroyWindow(g_win_drag.hwnd);
        g_win_drag.hwnd = 0;
    }
    g_win_drag.visible = 0;
}

b32 os_drag_preview_show(i32 screen_x, i32 screen_y, i32 w, i32 h, const u32 *bgra_pixels) {
    if (!win32_has_update_layered_window()) return 0;
    if (!bgra_pixels || w <= 0 || h <= 0 ||
        w > WIN32_DRAG_MAX_DIM || h > WIN32_DRAG_MAX_DIM) {
        return 0;
    }
    HINSTANCE hinst = GetModuleHandleA(0);
    static const WCHAR kCls[] = L"NoteDeskDragPreview";
    if (!g_win_drag.cls_reg) {
        WNDCLASSEXW wc = {0};
        wc.cbSize = (UINT)sizeof(wc);
        wc.lpfnWndProc = win_is_win9x() ? DefWindowProcA : DefWindowProcW;
        wc.hInstance = hinst;
        wc.lpszClassName = kCls;
        win32_register_class_ex_w(&wc);
        g_win_drag.cls_reg = 1;
    }
    if (!g_win_drag.hwnd) {
        DWORD ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
                   WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        g_win_drag.hwnd = win32_create_window_ex_w(ex, kCls, L"", WS_POPUP, screen_x, screen_y,
                                                   w, h, 0, 0, hinst, 0);
        if (!g_win_drag.hwnd) return 0;
    }
    if (!g_win_drag.mem_dc) g_win_drag.mem_dc = CreateCompatibleDC(0);
    if (!g_win_drag.mem_dc) return 0;

    if (!g_win_drag.dib || g_win_drag.w != w || g_win_drag.h != h) {
        win32_drag_preview_free_dib();
        BITMAPINFO bmi = {0};
        bmi.bmiHeader.biSize = (DWORD)sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = (LONG)w;
        bmi.bmiHeader.biHeight = -(LONG)h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = (WORD)WIN32_DRAG_BPP;
        bmi.bmiHeader.biCompression = BI_RGB;
        void *bits = 0;
        g_win_drag.dib = CreateDIBSection(g_win_drag.mem_dc, &bmi, DIB_RGB_COLORS, &bits, 0, 0);
        if (!g_win_drag.dib || !bits) return 0;
        g_win_drag.orig_dib = SelectObject(g_win_drag.mem_dc, g_win_drag.dib);
        g_win_drag.pixels = (u32 *)bits;
        g_win_drag.w = w;
        g_win_drag.h = h;
    }

    i32 count = w * h;
    for (i32 i = 0; i < count; ++i) {
        u32 p = bgra_pixels[i];
        u32 a = (p >> WIN32_DRAG_SHIFT_A) & (u32)WIN32_BYTE_MASK;
        u32 r = (((p >> WIN32_DRAG_SHIFT_R) & (u32)WIN32_BYTE_MASK) * a) / (u32)WIN32_ALPHA_MAX;
        u32 g = (((p >> WIN32_DRAG_SHIFT_G) & (u32)WIN32_BYTE_MASK) * a) / (u32)WIN32_ALPHA_MAX;
        u32 b = (((p >> WIN32_DRAG_SHIFT_B) & (u32)WIN32_BYTE_MASK) * a) / (u32)WIN32_ALPHA_MAX;
        g_win_drag.pixels[i] = (a << WIN32_DRAG_SHIFT_A) | (r << WIN32_DRAG_SHIFT_R) |
                               (g << WIN32_DRAG_SHIFT_G) | b;
    }

    POINT pt_dst = { (LONG)screen_x, (LONG)screen_y };
    POINT pt_src = { 0, 0 };
    SIZE sz = { (LONG)w, (LONG)h };
    BLENDFUNCTION bf = {0};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = (BYTE)WIN32_ALPHA_MAX;
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC screen_dc = GetDC(0);
    win32_update_layered_window(g_win_drag.hwnd, screen_dc, &pt_dst, &sz, g_win_drag.mem_dc, &pt_src,
                                0, &bf, ULW_ALPHA);
    if (screen_dc) ReleaseDC(0, screen_dc);
    if (!g_win_drag.visible) {
        ShowWindow(g_win_drag.hwnd, SW_SHOWNOACTIVATE);
        g_win_drag.visible = 1;
    }
    return 1;
}

void os_drag_preview_move(i32 screen_x, i32 screen_y) {
    if (!g_win_drag.hwnd || !g_win_drag.visible) return;
    SetWindowPos(g_win_drag.hwnd, HWND_TOPMOST, (int)screen_x, (int)screen_y, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE);
}

void os_drag_preview_hide(void) {
    if (!g_win_drag.hwnd || !g_win_drag.visible) return;
    ShowWindow(g_win_drag.hwnd, SW_HIDE);
    g_win_drag.visible = 0;
}

/* ---- Resilient Win32 Modifier State (AutoHotkey / SendInput / PostMessage safe) ---- */

static u32 win32_vk_to_mod(WPARAM vk) {
    if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) return OS_MOD_SHIFT;
    if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) return OS_MOD_CTRL;
    if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) return OS_MOD_ALT;
    return 0u;
}

static u32 win32_sync_mods(void) {
    u32 m = 0u;
    if ((GetKeyState(VK_SHIFT) | GetKeyState(VK_LSHIFT) | GetKeyState(VK_RSHIFT)) & WIN32_KEY_DOWN_MASK) {
        m |= OS_MOD_SHIFT;
    }
    if ((GetKeyState(VK_CONTROL) | GetKeyState(VK_LCONTROL) | GetKeyState(VK_RCONTROL)) & WIN32_KEY_DOWN_MASK) {
        m |= OS_MOD_CTRL;
    }
    if ((GetKeyState(VK_MENU) | GetKeyState(VK_LMENU) | GetKeyState(VK_RMENU)) & WIN32_KEY_DOWN_MASK) {
        m |= OS_MOD_ALT;
    }
    return m;
}

static u32 win32_async_mods(void) {
    u32 m = 0u;
    if ((GetAsyncKeyState(VK_SHIFT) | GetAsyncKeyState(VK_LSHIFT) | GetAsyncKeyState(VK_RSHIFT)) & WIN32_KEY_DOWN_MASK) {
        m |= OS_MOD_SHIFT;
    }
    if ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_LCONTROL) | GetAsyncKeyState(VK_RCONTROL)) & WIN32_KEY_DOWN_MASK) {
        m |= OS_MOD_CTRL;
    }
    if ((GetAsyncKeyState(VK_MENU) | GetAsyncKeyState(VK_LMENU) | GetAsyncKeyState(VK_RMENU)) & WIN32_KEY_DOWN_MASK) {
        m |= OS_MOD_ALT;
    }
    return m;
}

static u32 win32_mods_query(void) {
    u32 sync_m = win32_sync_mods();
    u32 async_m = win32_async_mods();
    g_win.mod_suppressed &= async_m;
    return sync_m | g_win.mod_down | (async_m & ~g_win.mod_suppressed);
}

static u32 win32_mods_mouse(WPARAM wp) {
    u32 m = win32_mods_query();
    if (LOWORD(wp) & MK_SHIFT) m |= OS_MOD_SHIFT;
    if (LOWORD(wp) & MK_CONTROL) m |= OS_MOD_CTRL;
    return m;
}

static void win32_mods_on_key(WPARAM vk, b32 is_down) {
    u32 mm = win32_vk_to_mod(vk);
    if (mm == 0u) return;
    if (is_down) {
        g_win.mod_down |= mm;
        g_win.mod_suppressed &= ~mm;
        return;
    }
    u32 sync_m = win32_sync_mods();
    if ((sync_m & mm) == 0u) {
        g_win.mod_down &= ~mm;
        if ((win32_async_mods() & mm) != 0u) g_win.mod_suppressed |= mm;
    }
}

static void win32_mods_on_focus(b32 focused) {
    g_win.mod_suppressed = 0u;
    g_win.mod_down = focused ? win32_sync_mods() : 0u;
}

static OS_Key win32_translate_vk(WPARAM vk) {
    switch (vk) {
        case VK_BACK:            return OS_KEY_BACKSPACE;
        case VK_DELETE:          return OS_KEY_DELETE;
        case VK_RETURN:          return OS_KEY_RETURN;
        case VK_ESCAPE:          return OS_KEY_ESCAPE;
        case VK_TAB:             return OS_KEY_TAB;
        case VK_SPACE:           return OS_KEY_SPACE;
        case VK_LEFT:            return OS_KEY_LEFT;
        case VK_RIGHT:           return OS_KEY_RIGHT;
        case VK_UP:              return OS_KEY_UP;
        case VK_DOWN:            return OS_KEY_DOWN;
        case VK_HOME:            return OS_KEY_HOME;
        case VK_END:             return OS_KEY_END;
        case VK_PRIOR:           return OS_KEY_PAGE_UP;
        case VK_NEXT:            return OS_KEY_PAGE_DOWN;
        case VK_F1:              return OS_KEY_F1;
        case VK_F2:              return OS_KEY_F2;
        case VK_F3:              return OS_KEY_F3;
        case VK_F5:              return OS_KEY_F5;
        case VK_F7:              return OS_KEY_F7;
        case VK_F10:             return OS_KEY_F10;
        case VK_F11:             return OS_KEY_F11;
        case VK_F12:             return OS_KEY_F12;
        case VK_OEM_PLUS:
        case VK_ADD:             return OS_KEY_PLUS;
        case VK_OEM_MINUS:
        case VK_SUBTRACT:        return OS_KEY_MINUS;
        case '0':
        case VK_NUMPAD0:         return OS_KEY_ZERO;
        case VK_OEM_2:
        case VK_DIVIDE:          return OS_KEY_SLASH;
        case VK_OEM_5:           return OS_KEY_BACKSLASH;
        case VK_OEM_COMMA:       return OS_KEY_COMMA;
        case VK_OEM_PERIOD:
        case VK_DECIMAL:         return OS_KEY_PERIOD;
        case VK_OEM_4:           return OS_KEY_LBRACKET;
        case VK_OEM_6:           return OS_KEY_RBRACKET;
        case VK_BROWSER_BACK:    return OS_KEY_BACK_NAV;
        case VK_BROWSER_FORWARD: return OS_KEY_FWD_NAV;
        default:
            if (vk >= '1' && vk <= '9') return (OS_Key)(OS_KEY_1 + (OS_Key)(vk - '1'));
            if (vk >= VK_NUMPAD1 && vk <= VK_NUMPAD9) return (OS_Key)(OS_KEY_1 + (OS_Key)(vk - VK_NUMPAD1));
            if (vk >= 'A' && vk <= 'Z') return (OS_Key)(OS_KEY_A + (OS_Key)(vk - 'A'));
            return OS_KEY_NONE;
    }
}

/* ---- High-Resolution Clock & Scroll Multiplier ---- */

static volatile LONG g_qpc_ready = 0;
static volatile LONG g_qpc_lock  = 0;
static LARGE_INTEGER g_qpc_freq  = {0};
static LARGE_INTEGER g_qpc_start = {0};

static b32 win32_qpc_ensure_init(void) {
    if (!__atomic_load_n(&g_qpc_ready, __ATOMIC_ACQUIRE)) {
        while (InterlockedExchange(&g_qpc_lock, 1) != 0) Sleep(0);
        if (!g_qpc_ready) {
            QueryPerformanceFrequency(&g_qpc_freq);
            QueryPerformanceCounter(&g_qpc_start);
            __atomic_store_n(&g_qpc_ready, 1, __ATOMIC_RELEASE);
        }
        InterlockedExchange(&g_qpc_lock, 0);
    }
    return g_qpc_freq.QuadPart > 0;
}

f64 os_now_sec(void) {
    if (!win32_qpc_ensure_init()) return 0.0;
    LARGE_INTEGER now = {0};
    QueryPerformanceCounter(&now);
    LONGLONG dt = (now.QuadPart >= g_qpc_start.QuadPart) ? (now.QuadPart - g_qpc_start.QuadPart) : 0;
    return (f64)dt / (f64)g_qpc_freq.QuadPart;
}

u64 os_now_ns(void) {
    if (!win32_qpc_ensure_init()) return 0;
    LARGE_INTEGER now = {0};
    QueryPerformanceCounter(&now);
    u64 dt = (now.QuadPart >= g_qpc_start.QuadPart) ? (u64)(now.QuadPart - g_qpc_start.QuadPart) : 0;
    u64 freq = (u64)g_qpc_freq.QuadPart;
    return (dt / freq) * WIN32_NS_PER_SEC + ((dt % freq) * WIN32_NS_PER_SEC) / freq;
}

i64 os_unix_time_sec(void) {
    FILETIME ft = {0};
    GetSystemTimeAsFileTime(&ft);
    u64 ticks = ((u64)ft.dwHighDateTime << WIN32_COMPAT_U32_SHIFT) | (u64)ft.dwLowDateTime;
    return (i64)(ticks / WIN32_FILETIME_TICKS_S) - WIN32_FILETIME_EPOCH_S;
}

f32 os_detect_scroll_multiplier(void) {
    UINT lines = WIN32_SCROLL_LINES_DEF;
    if (SystemParametersInfoA(SPI_GETWHEELSCROLLLINES, 0, &lines, 0) &&
        lines > 0 && lines < WIN32_SCROLL_LINES_MAX) {
        return f32_clamp(WIN32_SCROLL_MULT_MIN, (f32)lines / (f32)WIN32_SCROLL_LINES_DEF, WIN32_SCROLL_MULT_MAX);
    }
    return 1.0f;
}

#ifdef __i386__
__attribute__((used))
i32 __ctzdi2(u64 x) {
    if (x == 0u) return (i32)WIN32_U64_BITS;
    u32 lo = (u32)x;
    if (lo != 0u) return (i32)__builtin_ctz(lo);
    return (i32)WIN32_COMPAT_U32_SHIFT + (i32)__builtin_ctz((u32)(x >> WIN32_COMPAT_U32_SHIFT));
}
#endif
