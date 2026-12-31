/*
 * Windows Native Win32 Window, Zero-Flicker DIBSection Framebuffer, Input,
 * Multi-Format Clipboard (UTF-16, CF_DIB, PNG, GIF, JPEG), Clock & CRT-Free Runtime.
 *
 * Pure C11, 100% CRT-free (zero msvcrt.dll), zero app-domain types.
 */

#include "os_win32_internal.h"

#include <objbase.h>
#include <psapi.h>
#include <shellapi.h>

/* ---- CRT-Free Runtime Primitives (zero msvcrt.dll) ---- */

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (usize i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memset(void *dst, int v, usize n) {
    u8 *d = (u8 *)dst;
    for (usize i = 0; i < n; ++i) d[i] = (u8)v;
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memmove(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d < s) {
        for (usize i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (usize i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
int memcmp(const void *a, const void *b, usize n) {
    const u8 *x = (const u8 *)a;
    const u8 *y = (const u8 *)b;
    for (usize i = 0; i < n; ++i) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}

__attribute__((naked, used))
void ___chkstk_ms(void) {
    __asm__ volatile(
        "pushq %%rcx\n\t"
        "pushq %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "lea   24(%%rsp), %%rcx\n\t"
        "jb    2f\n\t"
        "1:\n\t"
        "subq  $0x1000, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "subq  $0x1000, %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "ja    1b\n\t"
        "2:\n\t"
        "subq  %%rax, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "popq  %%rax\n\t"
        "popq  %%rcx\n\t"
        "ret\n\t"
        :::
    );
}

/* ---- Platform Heap Boundary ---- */

void *os_mem_alloc(usize size) {
    return HeapAlloc(GetProcessHeap(), 0, size ? size : 1);
}

void *os_mem_calloc(usize count, usize elem_size) {
    usize total = count * elem_size;
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total ? total : 1);
}

void *os_mem_realloc(void *ptr, usize size) {
    if (!ptr) return os_mem_alloc(size);
    return HeapReAlloc(GetProcessHeap(), 0, ptr, size ? size : 1);
}

void os_mem_free(void *ptr) {
    if (ptr) HeapFree(GetProcessHeap(), 0, ptr);
}

static volatile LONG g_win_scratch_state = 0;
static DWORD         g_win_scratch_tls   = TLS_OUT_OF_INDEXES;

Arena *os_scratch_pool(void) {
    if (g_win_scratch_state != 2) {
        if (InterlockedCompareExchange(&g_win_scratch_state, 1, 0) == 0) {
            g_win_scratch_tls = TlsAlloc();
            InterlockedExchange(&g_win_scratch_state, 2);
        } else {
            while (g_win_scratch_state != 2) Sleep(0);
        }
    }
    if (g_win_scratch_tls == TLS_OUT_OF_INDEXES) return 0;
    Arena *pool = (Arena *)TlsGetValue(g_win_scratch_tls);
    if (!pool) {
        pool = (Arena *)os_mem_calloc(BASE_SCRATCH_COUNT, sizeof(Arena));
        TlsSetValue(g_win_scratch_tls, pool);
    }
    return pool;
}

void os_scratch_release(void) {
    if (g_win_scratch_state != 2 || g_win_scratch_tls == TLS_OUT_OF_INDEXES) return;
    Arena *pool = (Arena *)TlsGetValue(g_win_scratch_tls);
    if (pool) {
        TlsSetValue(g_win_scratch_tls, 0);
        for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) arena_destroy(&pool[i]);
        os_mem_free(pool);
    }
}

/* ---- UTF-8 <-> UTF-16 & Recursive Directory Creation ---- */

int win32_utf8_to_wide(const char *src, isize src_len, wchar_t *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    if (!src || src_len <= 0) {
        dst[0] = 0;
        return 0;
    }
    int n = MultiByteToWideChar(CP_UTF8, 0, src, (int)src_len, dst, dst_cap - 1);
    if (n < 0) n = 0;
    dst[n] = 0;
    return n;
}

int win32_wide_to_utf8(const wchar_t *src, int src_len, char *dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    if (!src || src_len == 0) {
        dst[0] = 0;
        return 0;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, src, src_len, dst, dst_cap - 1, 0, 0);
    if (n < 0) n = 0;
    dst[n] = 0;
    return n;
}

void win32_mkdir_p_w(const wchar_t *path) {
    if (!path || !path[0]) return;
    wchar_t tmp[WIN32_PATH_CAP];
    wstr_copy(tmp, WIN32_PATH_CAP, path);
    for (wchar_t *p = tmp + 1; *p; ++p) {
        if (*p == L'\\' || *p == L'/') {
            if (p == tmp + 2 && tmp[1] == L':') continue;
            wchar_t sv = *p;
            *p = 0;
            CreateDirectoryW(tmp, 0);
            *p = sv;
        }
    }
    CreateDirectoryW(tmp, 0);
}

enum {
    WIN32_SCROLL_LINES_DEF = 3,
    WIN32_SCROLL_LINES_MAX = 100,
    WIN32_CURSOR_COUNT     = 7,
    WIN32_TITLE_CAP        = 256,
    WIN32_BMP_FILE_HDR_SZ  = 14,
    WIN32_BMP_MIN_SZ       = 54,
    WIN32_FB_MIN_DIM       = 64,
    WIN32_FB_MAX_DIM       = 8192,
    WIN32_DIB_BPP          = 32,
    WIN32_KEY_DOWN_MASK    = 0x8000,
    WIN32_UTF8_CP_MAX      = 4,
    WIN32_SURR_HI_MIN      = 0xD800u,
    WIN32_SURR_HI_MAX      = 0xDBFFu,
    WIN32_SURR_LO_MIN      = 0xDC00u,
    WIN32_SURR_LO_MAX      = 0xDFFFu,
    WIN32_SURR_BASE        = 0x10000u,
    WIN32_SURR_SHIFT       = 10,
    WIN32_INIT_WIN_W       = 1280,
    WIN32_INIT_WIN_H       = 800,
    WIN32_REFRESH_MIN_HZ   = 24,
    WIN32_REFRESH_MAX_HZ   = 480,
    WIN32_KEY_REPEAT_BIT   = 30,
    WIN32_INIT_UNINIT      = 0,
    WIN32_INIT_BUSY        = 1,
    WIN32_INIT_DONE        = 2,
};

#define WIN32_BYTES_PER_MB     (1024.0 * 1024.0)
#define WIN32_SCROLL_MULT_MIN  0.25f
#define WIN32_SCROLL_MULT_MAX  10.0f
#define WIN32_WHEEL_DELTA      120.0f
#define WIN32_REFRESH_DEF_HZ   60.0f
#define WIN32_DPI_BASE         96.0f
#define WIN32_DPI_SCALE_MIN    0.5f
#define WIN32_DPI_SCALE_MAX    2.5f
#define WIN32_DPI_STEP         10.0f
#define WIN32_DPI_ROUND_HALF   0.5f

/* ---- Clock, RSS, Scroll Multiplier & Browser Open ---- */

static volatile LONG g_qpc_state = 0;
static LARGE_INTEGER g_qpc_freq = {0};
static LARGE_INTEGER g_qpc_start = {0};

static b32 win32_qpc_ensure_init(void) {
    if (InterlockedCompareExchange(&g_qpc_state, 0, 0) != WIN32_INIT_DONE) {
        if (InterlockedCompareExchange(&g_qpc_state, WIN32_INIT_BUSY, WIN32_INIT_UNINIT) == WIN32_INIT_UNINIT) {
            QueryPerformanceFrequency(&g_qpc_freq);
            QueryPerformanceCounter(&g_qpc_start);
            InterlockedExchange(&g_qpc_state, WIN32_INIT_DONE);
        } else {
            while (InterlockedCompareExchange(&g_qpc_state, 0, 0) != WIN32_INIT_DONE) Sleep(0);
        }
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
    u64 ticks = ((u64)ft.dwHighDateTime << 32) | (u64)ft.dwLowDateTime;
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

void os_open_url(const char *url) {
    if (!str_url_is_http(url)) return;
    wchar_t wurl[WIN32_PATH_CAP];
    win32_utf8_to_wide(url, cstr_len(url), wurl, WIN32_PATH_CAP);
    ShellExecuteW(0, L"open", wurl, 0, 0, SW_SHOWNORMAL);
}

/* ---- Window, DIBSection Framebuffer, Input & Multi-Format Clipboard ---- */

typedef struct {
    SRWLOCK      lock;
    b32          has_media;
    u8          *png;
    isize        png_len;
    u8          *bmp;
    isize        bmp_len;
    u8          *orig;
    isize        orig_len;
    OS_MediaMime orig_mime;
} WinClipPending;

static WinClipPending g_clip = { SRWLOCK_INIT, 0, 0, 0, 0, 0, 0, 0, OS_MIME_NONE };

typedef struct {
    HWND       hwnd;
    HDC        mem_dc;
    HBITMAP    dib;
    HGDIOBJ    orig_dib;
    u32       *pixels;
    i32        fb_w;
    i32        fb_h;
    b32        running;
    b32        focused;
    b32        minimized;
    b32        exposed;
    f32        refresh_hz;
    HMODULE    dwm_dll;
    HRESULT    (WINAPI *dwm_flush)(void);
    void      *dwm_extend_frame_raw;
    void      *dwm_set_attr_raw;
    b32        custom_chrome;
    i32        cap_x, cap_y, cap_w, cap_h;
    b32        mouse_in_window;
    b32        tracking_leave;
    b32        btn_down[OS_MBTN_COUNT];
    OS_Cursor  cur_cursor;
    HCURSOR    cursors[WIN32_CURSOR_COUNT];
    HICON      hicon;
    HICON      hicon_sm;
    HANDLE     wake_ev;
    UINT       fmt_png;
    UINT       fmt_gif;
    UINT       fmt_jpg;
    WCHAR      high_surrogate;
    char       pending_title[WIN32_TITLE_CAP];
    OS_Input       *cur_inp;
    b32             com_init, title_applied, fb_dirty_full;
    b32             fullscreen;
    WINDOWPLACEMENT fs_prev_placement;
    u32             bg_fill_xrgb;
    void          (*resize_cb)(void *ctx);
    void           *resize_ctx;
    b32             in_size_move, in_resize_cb, in_frame_sync, was_maximized, shown, has_pending_wp;
    WINDOWPLACEMENT pending_wp;
    int             pending_show_cmd;
} WinWindowState;

static WinWindowState     g_win = {0};
static OS_WindowPlacement g_init_placement = {0};
static b32                g_has_init_placement = 0;
static b32                g_want_custom_chrome = 0;
static b32                g_start_hidden = 0;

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

void os_wake_event_loop(void) {
    if (g_win.wake_ev) SetEvent(g_win.wake_ev);
}

void os_set_window_title(const char *title) {
    if (!title) return;
    if (g_win.hwnd && g_win.title_applied && cstr_eq(g_win.pending_title, title)) return;
    cstr_copy_cstr(g_win.pending_title, (isize)sizeof(g_win.pending_title), title);
    if (g_win.hwnd) {
        g_win.title_applied = 1;
        wchar_t wt[WIN32_TITLE_CAP];
        win32_utf8_to_wide(title, cstr_len(title), wt, WIN32_TITLE_CAP);
        SetWindowTextW(g_win.hwnd, wt);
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

#include "platform/os_win32_clip.h"
#include "platform/os_win32_ime.h"
#include "platform/os_win32_chrome.h"

static void win32_do_toggle_fullscreen(void);

static void win32_fb_ensure(i32 w, i32 h) {
    w = i32_clamp(WIN32_FB_MIN_DIM, w, WIN32_FB_MAX_DIM);
    h = i32_clamp(WIN32_FB_MIN_DIM, h, WIN32_FB_MAX_DIM);
    if (g_win.dib && g_win.fb_w == w && g_win.fb_h == h) return;

    if (!g_win.mem_dc) g_win.mem_dc = CreateCompatibleDC(0);

    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // top-down 32-bit BGRA == 0xAARRGGBB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = WIN32_DIB_BPP;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = 0;
    HBITMAP new_dib = CreateDIBSection(g_win.mem_dc, &bmi, DIB_RGB_COLORS, &bits, 0, 0);
    if (new_dib && bits) {
        win32_fb_fill_and_preserve((u32 *)bits, w, h, g_win.pixels, g_win.fb_w, g_win.fb_h);
        HBITMAP old_dib = g_win.dib;
        HGDIOBJ prev = SelectObject(g_win.mem_dc, new_dib);
        if (!old_dib && !g_win.orig_dib) g_win.orig_dib = prev;
        if (old_dib) DeleteObject(old_dib);
        g_win.dib = new_dib;
        g_win.pixels = (u32 *)bits;
        g_win.fb_w = w;
        g_win.fb_h = h;
        g_win.fb_dirty_full = 1;
    }
}

static u32 win32_mods(void) {
    u32 m = 0;
    if (GetKeyState(VK_SHIFT)   & WIN32_KEY_DOWN_MASK) m |= OS_MOD_SHIFT;
    if (GetKeyState(VK_CONTROL) & WIN32_KEY_DOWN_MASK) m |= OS_MOD_CTRL;
    if (GetKeyState(VK_MENU)    & WIN32_KEY_DOWN_MASK) m |= OS_MOD_ALT;
    return m;
}

static OS_Key win32_translate_vk(WPARAM vk) {
    switch (vk) {
        case VK_BACK:            return OS_KEY_BACKSPACE;
        case VK_DELETE:          return OS_KEY_DELETE;
        case VK_RETURN:          return OS_KEY_RETURN;
        case VK_ESCAPE:          return OS_KEY_ESCAPE;
        case VK_TAB:             return OS_KEY_TAB;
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
        case VK_OEM_PLUS:
        case VK_ADD:             return OS_KEY_PLUS;
        case VK_OEM_MINUS:
        case VK_SUBTRACT:        return OS_KEY_MINUS;
        case '0':
        case VK_NUMPAD0:         return OS_KEY_ZERO;
        case VK_OEM_2:
        case VK_DIVIDE:          return OS_KEY_SLASH;
        case VK_OEM_4:           return OS_KEY_LBRACKET;
        case VK_OEM_6:           return OS_KEY_RBRACKET;
        case VK_BROWSER_BACK:    return OS_KEY_BACK_NAV;
        case VK_BROWSER_FORWARD: return OS_KEY_FWD_NAV;
        default:
            if (vk >= 'A' && vk <= 'Z') {
                return (OS_Key)(OS_KEY_A + (OS_Key)(vk - 'A'));
            }
            return OS_KEY_NONE;
    }
}

static void win32_push_utf8_cp(OS_Input *inp, u32 cp) {
    if (!inp || cp < ASCII_SPACE || cp == ASCII_DEL) return;
    u8 buf[WIN32_UTF8_CP_MAX];
    isize n = utf8_encode(cp, buf);
    if (n > 0 && inp->text_len + n <= (isize)sizeof(inp->text_utf8)) {
        mem_copy(inp->text_utf8 + inp->text_len, buf, (usize)n);
        inp->text_len += n;
    }
}

static LRESULT CALLBACK win32_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    OS_Input *inp = g_win.cur_inp;

    switch (msg) {
        case WM_NCCALCSIZE: {
            LRESULT nc_res = 0;
            if (win32_handle_nccalcsize(hwnd, wp, lp, &nc_res)) return nc_res;
            break;
        }
        case WM_NCACTIVATE:
            if (g_win.custom_chrome && !g_win.fullscreen) {
                if (IsIconic(hwnd)) break;
                return DefWindowProcW(hwnd, msg, wp, (LPARAM)-1);
            }
            break;
        case WM_NCHITTEST: {
            LRESULT ht_res = 0;
            if (win32_handle_nchittest(hwnd, wp, lp, &ht_res)) return ht_res;
            break;
        }
        case WM_IME_SETCONTEXT:
        case WM_IME_STARTCOMPOSITION:
        case WM_IME_COMPOSITION:
        case WM_IME_ENDCOMPOSITION:
        case WM_IME_NOTIFY:
        case WM_IME_REQUEST: {
            LRESULT ime_res = 0;
            if (win32_ime_handle_msg(hwnd, msg, wp, lp, inp, &ime_res)) return ime_res;
            break;
        }
        case WM_DWMCOMPOSITIONCHANGED:
        case WM_THEMECHANGED:
        case WM_SYSCOLORCHANGE:
            if (g_win.custom_chrome && !g_win.fullscreen) win32_sync_custom_frame(hwnd);
            return 0;
        case WM_GETMINMAXINFO: {
            MINMAXINFO *mmi = (MINMAXINFO *)lp;
            if (mmi) {
                mmi->ptMinTrackSize.x = WIN32_MIN_TRACK_W;
                mmi->ptMinTrackSize.y = WIN32_MIN_TRACK_H;
            }
            return 0;
        }
        case WM_NCMOUSEMOVE:
            if (g_win.custom_chrome && inp) {
                POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
                ScreenToClient(hwnd, &pt);
                inp->mouse_x = pt.x;
                inp->mouse_y = pt.y;
                g_win.exposed = 1;
            }
            break;
        case WIN32_WM_TOGGLE_FS:
            win32_do_toggle_fullscreen();
            return 0;
        case WM_CAPTURECHANGED:
            mem_zero(g_win.btn_down, sizeof(g_win.btn_down));
            if (inp) mem_zero(inp->btn_down, sizeof(inp->btn_down));
            return 0;
        case WM_CLOSE:
            g_win.running = 0;
            return 0;
        case WM_DESTROY:
            win32_dnd_revoke(hwnd);
            g_win.running = 0;
            PostQuitMessage(0);
            return 0;
        case WM_ERASEBKGND:
            return 1; // zero flicker
        case WM_PAINT: {
            if (g_win.in_size_move && g_win.fb_dirty_full) {
                win32_invoke_resize_cb();
            }
            PAINTSTRUCT ps = {0};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (g_win.mem_dc && g_win.dib) {
                BitBlt(hdc, 0, 0, g_win.fb_w, g_win.fb_h, g_win.mem_dc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            g_win.exposed = 1;
            return 0;
        }
        case WM_SIZE: {
            if (wp == SIZE_MINIMIZED) {
                g_win.minimized = 1;
                return 0;
            }
            b32 was_min = g_win.minimized;
            b32 is_max = (wp == SIZE_MAXIMIZED || IsZoomed(hwnd)) ? 1 : 0;
            b32 max_chg = (is_max != g_win.was_maximized) ? 1 : 0;
            g_win.minimized = 0;
            g_win.was_maximized = is_max;
            if (g_win.custom_chrome && !g_win.fullscreen && !g_win.in_frame_sync && (was_min || max_chg)) {
                win32_sync_custom_frame(hwnd);
            }
            i32 nw = (i32)(short)LOWORD(lp);
            i32 nh = (i32)(short)HIWORD(lp);
            RECT cr = {0};
            if (GetClientRect(hwnd, &cr) && cr.right > cr.left && cr.bottom > cr.top) {
                nw = (i32)(cr.right - cr.left);
                nh = (i32)(cr.bottom - cr.top);
            }
            if (nw > 0 && nh > 0) {
                b32 changed = (!g_win.dib || g_win.fb_w != nw || g_win.fb_h != nh) ? 1 : 0;
                win32_fb_ensure(nw, nh);
                if (g_win.shown && (changed || was_min || max_chg)) win32_invoke_resize_cb();
            }
            if (g_win.shown) {
                g_win.fb_dirty_full = 1;
                g_win.exposed = 1;
                if (was_min) InvalidateRect(hwnd, 0, FALSE);
            }
            return 0;
        }
        case WM_DISPLAYCHANGE:
        case WM_MOVE:
            g_win.refresh_hz = 0.0f;
            return 0;
        case WM_ENTERSIZEMOVE:
            g_win.in_size_move = 1;
            return 0;
        case WM_EXITSIZEMOVE:
            g_win.in_size_move = 0;
            g_win.exposed = 1;
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && g_win.cursors[g_win.cur_cursor]) {
                SetCursor(g_win.cursors[g_win.cur_cursor]);
                return TRUE;
            }
            break;
        case WM_SETFOCUS:
            g_win.focused = 1;
            return 0;
        case WM_KILLFOCUS:
            g_win.focused = 0;
            mem_zero(g_win.btn_down, sizeof(g_win.btn_down));
            if (inp) mem_zero(inp->btn_down, sizeof(inp->btn_down));
            return 0;
        case WM_MOUSEMOVE:
            if (!g_win.tracking_leave) {
                TRACKMOUSEEVENT tme = {0};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                g_win.tracking_leave = 1;
            }
            g_win.mouse_in_window = 1;
            if (inp) {
                inp->mouse_x = (i32)(short)LOWORD(lp);
                inp->mouse_y = (i32)(short)HIWORD(lp);
                inp->mods = win32_mods();
            }
            return 0;
        case WM_MOUSELEAVE:
            g_win.mouse_in_window = 0;
            g_win.tracking_leave = 0;
            return 0;
        case WM_LBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_XBUTTONDOWN: {
            OS_MouseBtn btn = OS_MBTN_LEFT;
            if (msg == WM_MBUTTONDOWN) btn = OS_MBTN_MIDDLE;
            else if (msg == WM_RBUTTONDOWN) btn = OS_MBTN_RIGHT;
            else if (msg == WM_XBUTTONDOWN) btn = (HIWORD(wp) == XBUTTON1) ? OS_MBTN_BACK : OS_MBTN_FWD;
            SetCapture(hwnd);
            g_win.btn_down[btn] = 1;
            if (inp) {
                inp->mouse_x = (i32)(short)LOWORD(lp);
                inp->mouse_y = (i32)(short)HIWORD(lp);
                inp->mods = win32_mods();
                inp->btn_down[btn] = 1;
                inp->btn_pressed[btn] = 1;
            }
            return (msg == WM_XBUTTONDOWN) ? TRUE : 0;
        }
        case WM_LBUTTONUP:
        case WM_MBUTTONUP:
        case WM_RBUTTONUP:
        case WM_XBUTTONUP: {
            OS_MouseBtn btn = OS_MBTN_LEFT;
            if (msg == WM_MBUTTONUP) btn = OS_MBTN_MIDDLE;
            else if (msg == WM_RBUTTONUP) btn = OS_MBTN_RIGHT;
            else if (msg == WM_XBUTTONUP) btn = (HIWORD(wp) == XBUTTON1) ? OS_MBTN_BACK : OS_MBTN_FWD;
            if (GetCapture() == hwnd) ReleaseCapture();
            g_win.btn_down[btn] = 0;
            if (inp) {
                inp->mouse_x = (i32)(short)LOWORD(lp);
                inp->mouse_y = (i32)(short)HIWORD(lp);
                inp->mods = win32_mods();
                inp->btn_down[btn] = 0;
                inp->btn_released[btn] = 1;
            }
            return (msg == WM_XBUTTONUP) ? TRUE : 0;
        }
        case WM_MOUSEWHEEL: {
            short delta = (short)HIWORD(wp);
            if (inp) {
                POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
                ScreenToClient(hwnd, &pt);
                inp->mouse_x = pt.x;
                inp->mouse_y = pt.y;
                inp->mods = win32_mods();
                // Positive delta = wheel up = negative scroll_y
                inp->scroll_y -= (f32)delta / WIN32_WHEEL_DELTA;
            }
            return 0;
        }
        case WM_MOUSEHWHEEL: {
            short delta = (short)HIWORD(wp);
            if (inp) {
                inp->mods = win32_mods();
                inp->scroll_x += (f32)delta / WIN32_WHEEL_DELTA;
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            u32 mods = win32_mods();
            OS_Key k = win32_translate_vk(wp);
            b32 is_repeat = ((lp & (1LL << WIN32_KEY_REPEAT_BIT)) != 0);
            if (inp) {
                inp->mods = mods;
                if (k != OS_KEY_NONE && !(k == OS_KEY_F11 && is_repeat) &&
                    inp->key_count < countof(inp->keys)) {
                    OS_KeyEvent ev = { k, mods };
                    inp->keys[inp->key_count++] = ev;
                }
            }
            // Let Alt+F4 pass through to DefWindowProcW
            if (msg == WM_SYSKEYDOWN && wp == VK_F4) break;
            if (msg == WM_SYSKEYDOWN) return 0;
            return 0;
        }
        case WM_CHAR: {
            u32 mods = win32_mods();
            if (!(mods & (OS_MOD_CTRL | OS_MOD_ALT))) {
                WCHAR ch = (WCHAR)wp;
                if (ch >= WIN32_SURR_HI_MIN && ch <= WIN32_SURR_HI_MAX) {
                    g_win.high_surrogate = ch;
                } else if (ch >= WIN32_SURR_LO_MIN && ch <= WIN32_SURR_LO_MAX && g_win.high_surrogate) {
                    u32 hi = (u32)(g_win.high_surrogate - WIN32_SURR_HI_MIN);
                    u32 lo = (u32)(ch - WIN32_SURR_LO_MIN);
                    u32 cp = WIN32_SURR_BASE + ((hi << WIN32_SURR_SHIFT) | lo);
                    g_win.high_surrogate = 0;
                    win32_push_utf8_cp(inp, cp);
                } else {
                    g_win.high_surrogate = 0;
                    win32_push_utf8_cp(inp, (u32)ch);
                }
            }
            return 0;
        }
        case WM_DROPFILES:
            win32_dnd_handle_drop((HDROP)wp);
            return 0;
        case WM_DPICHANGED: {
            const RECT *sug = (const RECT *)lp;
            if (sug) SetWindowPos(hwnd, 0, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top, SWP_NOZORDER | SWP_NOACTIVATE);
            g_win.exposed = 1;
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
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
    return 1;
}

/* Raymond Chen's borderless fullscreen toggle (preserves normal/maximized placement & current monitor). */
static void win32_do_toggle_fullscreen(void) {
    if (!g_win.hwnd) return;
    DWORD style = (DWORD)GetWindowLongW(g_win.hwnd, GWL_STYLE);
    if (!g_win.fullscreen && (style & WS_OVERLAPPEDWINDOW)) {
        MONITORINFO mi = {0};
        mi.cbSize = sizeof(mi);
        g_win.fs_prev_placement.length = sizeof(g_win.fs_prev_placement);
        if (GetWindowPlacement(g_win.hwnd, &g_win.fs_prev_placement) &&
            GetMonitorInfoW(MonitorFromWindow(g_win.hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            g_win.fullscreen = 1;
            SetWindowLongW(g_win.hwnd, GWL_STYLE, (LONG)(style & ~(DWORD)WS_OVERLAPPEDWINDOW));
            SetWindowPos(g_win.hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else if (g_win.fullscreen) {
        g_win.fullscreen = 0;
        SetWindowLongW(g_win.hwnd, GWL_STYLE, (LONG)(style | (DWORD)WS_OVERLAPPEDWINDOW));
        SetWindowPlacement(g_win.hwnd, &g_win.fs_prev_placement);
        SetWindowPos(g_win.hwnd, 0, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        if (g_win.custom_chrome) win32_apply_custom_frame(g_win.hwnd);
    }
    g_win.exposed = 1;
}

void os_window_toggle_fullscreen(void) {
    if (!g_win.hwnd) return;
    PostMessageW(g_win.hwnd, WIN32_WM_TOGGLE_FS, 0, 0);
}

b32 os_window_is_fullscreen(void) {
    return g_win.fullscreen ? 1 : 0;
}

b32 os_window_init(i32 w, i32 h, const char *title) {
    win32_cleanup_old_exe();
    if (SUCCEEDED(CoInitializeEx(0, COINIT_APARTMENTTHREADED))) {
        g_win.com_init = 1;
    }
    win32_enable_dpi_awareness();

    g_win.wake_ev = CreateEventW(0, FALSE, FALSE, 0);
    g_win.fmt_png = RegisterClipboardFormatW(L"PNG");
    g_win.fmt_gif = RegisterClipboardFormatW(L"GIF");
    g_win.fmt_jpg = RegisterClipboardFormatW(L"JFIF");
    win32_init_cursors();

    HINSTANCE hinst = GetModuleHandleW(0);
    g_win.hicon = (HICON)LoadImageW(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    g_win.hicon_sm = (HICON)LoadImageW(hinst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                       GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = win32_wndproc;
    wc.hInstance = hinst;
    wc.hIcon = g_win.hicon ? g_win.hicon : LoadIconA(0, IDI_APPLICATION);
    wc.hIconSm = g_win.hicon_sm ? g_win.hicon_sm : wc.hIcon;
    wc.hCursor = g_win.cursors[OS_CURSOR_ARROW];
    wc.lpszClassName = L"OSNativeWindow";
    RegisterClassExW(&wc);

    g_win.custom_chrome = g_want_custom_chrome ? 1 : 0;
    i32 init_w = w > WIN32_FB_MIN_DIM ? w : WIN32_INIT_WIN_W;
    i32 init_h = h > WIN32_FB_MIN_DIM ? h : WIN32_INIT_WIN_H;
    i32 frame_w = 0;
    i32 frame_h = 0;
    win32_calc_frame_size(&frame_w, &frame_h);

    const char *t0 = (title && title[0]) ? title : (g_win.pending_title[0] ? g_win.pending_title : "Window");
    wchar_t wtitle[WIN32_TITLE_CAP];
    win32_utf8_to_wide(t0, cstr_len(t0), wtitle, WIN32_TITLE_CAP);

    g_win.hwnd = CreateWindowExW(
        0, wc.lpszClassName, wtitle, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, init_w + frame_w, init_h + frame_h,
        0, 0, hinst, 0);
    if (!g_win.hwnd) return 0;
    win32_init_window_hooks(g_win.hwnd);

    i32 dib_w = init_w;
    i32 dib_h = init_h;
    win32_prepare_show_placement(init_w, init_h, frame_w, frame_h, &dib_w, &dib_h);
    g_win.shown = 0;
    if (g_start_hidden) {
        win32_fb_ensure(dib_w, dib_h);
    } else {
        os_window_show();
        RECT cr = {0};
        GetClientRect(g_win.hwnd, &cr);
        win32_fb_ensure(cr.right - cr.left, cr.bottom - cr.top);
    }

    g_win.running = 1;
    g_win.focused = 1;
    g_win.mouse_in_window = 0;
    return 1;
}

void os_window_shutdown(void) {
    win32_net_shutdown();

    AcquireSRWLockExclusive(&g_clip.lock);
    win32_free_clip_triplet(g_clip.png, g_clip.bmp, g_clip.orig);
    g_clip.png = 0;
    g_clip.png_len = 0;
    g_clip.bmp = 0;
    g_clip.bmp_len = 0;
    g_clip.orig = 0;
    g_clip.orig_len = 0;
    g_clip.orig_mime = OS_MIME_NONE;
    g_clip.has_media = 0;
    ReleaseSRWLockExclusive(&g_clip.lock);

    if (g_win.hwnd) {
        DestroyWindow(g_win.hwnd);
        g_win.hwnd = 0;
    }
    if (g_win.hicon) DestroyIcon(g_win.hicon);
    if (g_win.hicon_sm) DestroyIcon(g_win.hicon_sm);
    if (g_win.mem_dc && g_win.orig_dib) {
        SelectObject(g_win.mem_dc, g_win.orig_dib);
        g_win.orig_dib = 0;
    }
    if (g_win.dib) {
        DeleteObject(g_win.dib);
        g_win.dib = 0;
    }
    if (g_win.mem_dc) {
        DeleteDC(g_win.mem_dc);
        g_win.mem_dc = 0;
    }
    if (g_win.wake_ev) {
        CloseHandle(g_win.wake_ev);
        g_win.wake_ev = 0;
    }
    win32_chrome_shutdown();
    b32 had_com = g_win.com_init;
    mem_zero(&g_win, sizeof(g_win));
    if (had_com) CoUninitialize();
    os_scratch_release();
}

b32 os_window_should_close(void) { return !g_win.running; }
void os_window_hide(void) { if (g_win.hwnd) ShowWindow(g_win.hwnd, SW_HIDE); }
void os_window_request_quit(void) {
    g_win.running = 0;
    os_wake_event_loop();
}

void os_window_wait_event(i32 timeout_ms) {
    if (timeout_ms == 0) return;
    MSG msg = {0};
    if (!PeekMessageW(&msg, 0, 0, 0, PM_NOREMOVE)) {
        DWORD wait = (timeout_ms < 0) ? INFINITE : (DWORD)timeout_ms;
        if (g_win.wake_ev) {
            MsgWaitForMultipleObjects(1, &g_win.wake_ev, FALSE, wait, QS_ALLINPUT);
        } else if (timeout_ms > 0) {
            Sleep((DWORD)timeout_ms);
        }
    }
}

void os_window_poll(OS_Input *inp) {
    if (!inp) return;
    mem_zero(inp->btn_pressed, sizeof(inp->btn_pressed));
    mem_zero(inp->btn_released, sizeof(inp->btn_released));
    inp->scroll_x = 0.0f;
    inp->scroll_y = 0.0f;
    inp->scroll_is_smooth = 0;
    inp->key_count = 0;
    inp->text_len = 0;
    inp->exposed = 0;

    g_win.cur_inp = inp;
    MSG msg = {0};
    while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_win.running = 0;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    win32_clipboard_apply_pending();
    g_win.cur_inp = 0;

    if (g_win.hwnd && GetFocus() == g_win.hwnd) g_win.focused = 1;
    if (GetCapture() != g_win.hwnd && (GetAsyncKeyState(VK_LBUTTON) & WIN32_KEY_DOWN_MASK) == 0) {
        g_win.btn_down[OS_MBTN_LEFT] = 0;
    }
    mem_copy(inp->btn_down, g_win.btn_down, sizeof(inp->btn_down));
    b32 iconic = (g_win.hwnd && IsIconic(g_win.hwnd)) ? 1 : g_win.minimized;
    b32 vis = (g_win.hwnd && IsWindowVisible(g_win.hwnd) && !iconic && g_win.fb_w > 0 && g_win.fb_h > 0) ? 1 : 0;
    inp->win_w = g_win.fb_w;
    inp->win_h = g_win.fb_h;
    inp->focused = g_win.focused;
    inp->mouse_in_window = g_win.mouse_in_window;
    inp->minimized = iconic;
    inp->visible = vis;
    inp->exposed = g_win.exposed;
    inp->refresh_hz = os_window_refresh_hz();
    inp->mods = win32_mods();
    win32_dnd_fill_input(inp);
    win32_ime_fill_input(inp);
    g_win.exposed = 0;
}
