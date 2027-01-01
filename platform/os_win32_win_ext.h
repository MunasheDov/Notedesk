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
    HICON big = (HICON)LoadImageW(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                  0, 0, LR_DEFAULTSIZE | LR_SHARED);
    HICON sm  = (HICON)LoadImageW(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                  GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                  LR_SHARED);
    wc->hIcon   = big ? big : LoadIconA(0, IDI_APPLICATION);
    wc->hIconSm = sm ? sm : wc->hIcon;
}

static void win32_apply_window_icons(HWND hwnd) {
    if (!hwnd) return;
    HINSTANCE hinst = GetModuleHandleW(0);
    i32 big_w = win32_system_metric_dpi(hwnd, SM_CXICON);
    i32 big_h = win32_system_metric_dpi(hwnd, SM_CYICON);
    i32 sm_w  = win32_system_metric_dpi(hwnd, SM_CXSMICON);
    i32 sm_h  = win32_system_metric_dpi(hwnd, SM_CYSMICON);

    HICON big = (HICON)LoadImageW(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                  (int)big_w, (int)big_h, LR_DEFAULTCOLOR);
    if (big) {
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)big);
        if (g_win.hicon && g_win.hicon != big) DestroyIcon(g_win.hicon);
        g_win.hicon = big;
    }

    HICON sm = (HICON)LoadImageW(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                 (int)sm_w, (int)sm_h, LR_DEFAULTCOLOR);
    if (sm) {
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)sm);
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
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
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
    if (!bgra_pixels || w <= 0 || h <= 0 ||
        w > WIN32_DRAG_MAX_DIM || h > WIN32_DRAG_MAX_DIM) {
        return 0;
    }
    HINSTANCE hinst = GetModuleHandleW(0);
    static const WCHAR kCls[] = L"NoteDeskDragPreview";
    if (!g_win_drag.cls_reg) {
        WNDCLASSEXW wc = {0};
        wc.cbSize = (UINT)sizeof(wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = hinst;
        wc.lpszClassName = kCls;
        RegisterClassExW(&wc);
        g_win_drag.cls_reg = 1;
    }
    if (!g_win_drag.hwnd) {
        DWORD ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
                   WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        g_win_drag.hwnd = CreateWindowExW(ex, kCls, L"", WS_POPUP, (int)screen_x, (int)screen_y,
                                          (int)w, (int)h, 0, 0, hinst, 0);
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
    UpdateLayeredWindow(g_win_drag.hwnd, screen_dc, &pt_dst, &sz, g_win_drag.mem_dc, &pt_src,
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
