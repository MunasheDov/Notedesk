#pragma once

/*
 * Win32 DPI-Aware Window Icons, Focus & Screen Geometry Extensions.
 * Included by platform/os_win32_window.c (100% CRT-free, -Wstack-usage=4096 safe).
 */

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
