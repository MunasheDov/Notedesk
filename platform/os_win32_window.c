/*
 * Windows Native Win32 Window, Zero-Flicker DIBSection Framebuffer, Input,
 * Multi-Format Clipboard (UTF-16, CF_DIB, PNG, GIF, JPEG), Clock & CRT-Free Runtime.
 *
 * Pure C11, 100% CRT-free (zero msvcrt.dll), zero app-domain types.
 */

#include "os_win32_internal.h"

#include <objbase.h>

/* ---- CRT-Free Runtime Primitives (zero msvcrt.dll) ---- */

enum {
    WIN32_MEM_VEC64 = 64,
    WIN32_MEM_VEC48 = 48,
    WIN32_MEM_VEC32 = 32,
    WIN32_MEM_VEC16 = 16,
    WIN32_MEM_WORD8 = 8,
    WIN32_MEM_WORD4 = 4,
    WIN32_U64_BITS  = 64,
};

#ifdef __SSE2__
static const u64 WIN32_MEM_BYTE_REP = 0x0101010101010101ull;
typedef u8  win_v16u8 __attribute__((vector_size(WIN32_MEM_VEC16), aligned(1), may_alias));
typedef u64 __attribute__((aligned(1), may_alias)) win_u64u;
#else
static const u32 WIN32_MEM_BYTE_REP32 = 0x01010101u;
typedef u32 __attribute__((aligned(1), may_alias)) win_u32u;
#endif

#if defined(__GNUC__) && !defined(__clang__)
#define WIN32_NO_LOOP_DIST __attribute__((optimize("no-tree-loop-distribute-patterns")))
#else
#define WIN32_NO_LOOP_DIST
#endif

static WIN32_NO_LOOP_DIST
void *win32_memcpy_fwd(void *dst, const void *src, usize n) {
    if (n == 0 || dst == src) return dst;
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
#ifdef __SSE2__
    while (n >= WIN32_MEM_VEC64) {
        win_v16u8 v0 = *(const win_v16u8 *)(s);
        win_v16u8 v1 = *(const win_v16u8 *)(s + WIN32_MEM_VEC16);
        win_v16u8 v2 = *(const win_v16u8 *)(s + WIN32_MEM_VEC32);
        win_v16u8 v3 = *(const win_v16u8 *)(s + WIN32_MEM_VEC48);
        *(win_v16u8 *)(d)                   = v0;
        *(win_v16u8 *)(d + WIN32_MEM_VEC16) = v1;
        *(win_v16u8 *)(d + WIN32_MEM_VEC32) = v2;
        *(win_v16u8 *)(d + WIN32_MEM_VEC48) = v3;
        d += WIN32_MEM_VEC64;
        s += WIN32_MEM_VEC64;
        n -= WIN32_MEM_VEC64;
    }
    while (n >= WIN32_MEM_VEC16) {
        *(win_v16u8 *)d = *(const win_v16u8 *)s;
        d += WIN32_MEM_VEC16;
        s += WIN32_MEM_VEC16;
        n -= WIN32_MEM_VEC16;
    }
    while (n >= WIN32_MEM_WORD8) {
        *(win_u64u *)d = *(const win_u64u *)s;
        d += WIN32_MEM_WORD8;
        s += WIN32_MEM_WORD8;
        n -= WIN32_MEM_WORD8;
    }
#else
    while (n >= WIN32_MEM_WORD4) {
        *(win_u32u *)d = *(const win_u32u *)s;
        d += WIN32_MEM_WORD4;
        s += WIN32_MEM_WORD4;
        n -= WIN32_MEM_WORD4;
    }
#endif
    while (n > 0) {
        *d++ = *s++;
        n--;
    }
    return dst;
}

__attribute__((used)) WIN32_NO_LOOP_DIST
void *memcpy(void *dst, const void *src, usize n) {
    return win32_memcpy_fwd(dst, src, n);
}

__attribute__((used)) WIN32_NO_LOOP_DIST
void *memset(void *dst, int v, usize n) {
    u8 *d = (u8 *)dst;
    u8 b = (u8)v;
#ifdef __SSE2__
    if (n >= WIN32_MEM_VEC16) {
        win_v16u8 pat = { b, b, b, b, b, b, b, b, b, b, b, b, b, b, b, b };
        while (n >= WIN32_MEM_VEC64) {
            *(win_v16u8 *)(d)                   = pat;
            *(win_v16u8 *)(d + WIN32_MEM_VEC16) = pat;
            *(win_v16u8 *)(d + WIN32_MEM_VEC32) = pat;
            *(win_v16u8 *)(d + WIN32_MEM_VEC48) = pat;
            d += WIN32_MEM_VEC64;
            n -= WIN32_MEM_VEC64;
        }
        while (n >= WIN32_MEM_VEC16) {
            *(win_v16u8 *)d = pat;
            d += WIN32_MEM_VEC16;
            n -= WIN32_MEM_VEC16;
        }
    }
    if (n >= WIN32_MEM_WORD8) {
        *(win_u64u *)d = (u64)b * WIN32_MEM_BYTE_REP;
        d += WIN32_MEM_WORD8;
        n -= WIN32_MEM_WORD8;
    }
#else
    u32 pat32 = (u32)b * WIN32_MEM_BYTE_REP32;
    while (n >= WIN32_MEM_WORD4) {
        *(win_u32u *)d = pat32;
        d += WIN32_MEM_WORD4;
        n -= WIN32_MEM_WORD4;
    }
#endif
    while (n > 0) {
        *d++ = b;
        n--;
    }
    return dst;
}

__attribute__((used)) WIN32_NO_LOOP_DIST
void *memmove(void *dst, const void *src, usize n) {
    if (n == 0 || dst == src) return dst;
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    uptr da = (uptr)d;
    uptr sa = (uptr)s;
    if (da < sa || (da - sa) >= (uptr)n) {
        return win32_memcpy_fwd(dst, src, n);
    }
    d += n;
    s += n;
#ifdef __SSE2__
    while (n >= WIN32_MEM_VEC64) {
        d -= WIN32_MEM_VEC64;
        s -= WIN32_MEM_VEC64;
        n -= WIN32_MEM_VEC64;
        win_v16u8 v3 = *(const win_v16u8 *)(s + WIN32_MEM_VEC48);
        win_v16u8 v2 = *(const win_v16u8 *)(s + WIN32_MEM_VEC32);
        win_v16u8 v1 = *(const win_v16u8 *)(s + WIN32_MEM_VEC16);
        win_v16u8 v0 = *(const win_v16u8 *)(s);
        *(win_v16u8 *)(d + WIN32_MEM_VEC48) = v3;
        *(win_v16u8 *)(d + WIN32_MEM_VEC32) = v2;
        *(win_v16u8 *)(d + WIN32_MEM_VEC16) = v1;
        *(win_v16u8 *)(d)                   = v0;
    }
    while (n >= WIN32_MEM_VEC16) {
        d -= WIN32_MEM_VEC16;
        s -= WIN32_MEM_VEC16;
        n -= WIN32_MEM_VEC16;
        *(win_v16u8 *)d = *(const win_v16u8 *)s;
    }
    while (n >= WIN32_MEM_WORD8) {
        d -= WIN32_MEM_WORD8;
        s -= WIN32_MEM_WORD8;
        n -= WIN32_MEM_WORD8;
        *(win_u64u *)d = *(const win_u64u *)s;
    }
#else
    while (n >= WIN32_MEM_WORD4) {
        d -= WIN32_MEM_WORD4;
        s -= WIN32_MEM_WORD4;
        n -= WIN32_MEM_WORD4;
        *(win_u32u *)d = *(const win_u32u *)s;
    }
#endif
    while (n > 0) {
        *--d = *--s;
        n--;
    }
    return dst;
}

__attribute__((used)) WIN32_NO_LOOP_DIST
int memcmp(const void *a, const void *b, usize n) {
    const u8 *x = (const u8 *)a;
    const u8 *y = (const u8 *)b;
    for (usize i = 0; i < n; ++i) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}

#ifdef __i386__
/* On 32-bit COFF, C symbol __chkstk_ms becomes linker symbol ___chkstk_ms */
__attribute__((naked, used))
void __chkstk_ms(void) {
    __asm__ volatile(
        "pushl %%ecx\n\t"
        "pushl %%eax\n\t"
        "cmpl  $0x1000, %%eax\n\t"
        "leal  12(%%esp), %%ecx\n\t"
        "jb    2f\n\t"
        "1:\n\t"
        "subl  $0x1000, %%ecx\n\t"
        "orl   $0, (%%ecx)\n\t"
        "subl  $0x1000, %%eax\n\t"
        "cmpl  $0x1000, %%eax\n\t"
        "ja    1b\n\t"
        "2:\n\t"
        "subl  %%eax, %%ecx\n\t"
        "orl   $0, (%%ecx)\n\t"
        "popl  %%eax\n\t"
        "popl  %%ecx\n\t"
        "ret\n\t"
        :::
    );
}

__attribute__((used))
u64 __udivmoddi4(u64 n, u64 d, u64 *out_rem) {
    if (d == 0u) {
        if (out_rem) *out_rem = 0u;
        return 0u;
    }
    u64 q = 0u;
    u64 r = 0u;
    for (i32 i = WIN32_U64_BITS - 1; i >= 0; --i) {
        r = (r << 1) | ((n >> (u32)i) & 1ull);
        if (r >= d) {
            r -= d;
            q |= (1ull << (u32)i);
        }
    }
    if (out_rem) *out_rem = r;
    return q;
}

__attribute__((used))
u64 __udivdi3(u64 n, u64 d) {
    return __udivmoddi4(n, d, 0);
}

__attribute__((used))
u64 __umoddi3(u64 n, u64 d) {
    u64 r = 0u;
    (void)__udivmoddi4(n, d, &r);
    return r;
}

__attribute__((used))
i64 __divdi3(i64 a, i64 b) {
    b32 neg = ((a < 0) ^ (b < 0)) ? 1 : 0;
    u64 ua = (a < 0) ? (0ull - (u64)a) : (u64)a;
    u64 ub = (b < 0) ? (0ull - (u64)b) : (u64)b;
    u64 q = __udivmoddi4(ua, ub, 0);
    return neg ? (i64)(0ull - q) : (i64)q;
}

__attribute__((used))
i64 __moddi3(i64 a, i64 b) {
    u64 ua = (a < 0) ? (0ull - (u64)a) : (u64)a;
    u64 ub = (b < 0) ? (0ull - (u64)b) : (u64)b;
    u64 r = 0u;
    (void)__udivmoddi4(ua, ub, &r);
    return (a < 0) ? (i64)(0ull - r) : (i64)r;
}
#else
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
#endif

/* ---- Platform Heap Boundary ---- */
void *os_mem_alloc(usize size) {
    return HeapAlloc(GetProcessHeap(), 0, size ? size : 1);
}

void *os_mem_calloc(usize count, usize elem_size) {
    if (elem_size != 0u && count > USIZE_MAX / elem_size) return 0;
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

/* ---- Window Constants & Clock ---- */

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
    WIN32_WAIT_HANDLE_MAX  = 2,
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

/* ---- Window, DIBSection Framebuffer, Input & Multi-Format Clipboard ---- */

typedef struct {
    Win32Lock    lock;
    b32          has_media;
    u8          *png;
    isize        png_len;
    u8          *bmp;
    isize        bmp_len;
    u8          *orig;
    isize        orig_len;
    OS_MediaMime orig_mime;
} WinClipPending;

static WinClipPending g_clip = { WIN32_LOCK_INIT, 0, 0, 0, 0, 0, 0, 0, OS_MIME_NONE };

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
    HRESULT    (WINAPI *dwm_is_comp_enabled)(BOOL *);
    i32        dwm_fast_spins;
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
    HANDLE     extra_wait_handle;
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
    u32             mod_down, mod_suppressed;
    WINDOWPLACEMENT pending_wp;
    int             pending_show_cmd;
} WinWindowState;

static WinWindowState     g_win = {0};
static OS_WindowPlacement g_init_placement = {0};
static b32                g_has_init_placement = 0;
static b32                g_want_custom_chrome = 0;
static b32                g_start_hidden = 0;

void os_wake_event_loop(void) {
    if (g_win.wake_ev) SetEvent(g_win.wake_ev);
}

#include "platform/os_win32_clip.h"
#include "platform/os_win32_ime.h"
#include "platform/os_win32_chrome.h"
#include "platform/os_win32_proc.h"
#include "platform/os_win32_a11y.h"
#include "platform/os_win32_win_ext.h"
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

static u32 win32_mods(void) { return win32_mods_query(); }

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
                return win32_def_window_proc_w(hwnd, msg, wp, (LPARAM)-1);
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
            b32 was_dirty = g_win.fb_dirty_full;
            if (g_win.in_size_move && g_win.fb_dirty_full && win32_invoke_resize_cb()) {
                g_win.fb_dirty_full = 0;
                was_dirty = 0;
            }
            PAINTSTRUCT ps = {0};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (g_win.mem_dc && g_win.dib) {
                BitBlt(hdc, 0, 0, g_win.fb_w, g_win.fb_h, g_win.mem_dc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            if (was_dirty || !g_win.pixels) {
                g_win.exposed = 1;
            }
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
            b32 rendered_live = 0;
            if (nw > 0 && nh > 0) {
                b32 changed = (!g_win.dib || g_win.fb_w != nw || g_win.fb_h != nh) ? 1 : 0;
                win32_fb_ensure(nw, nh);
                if (g_win.shown && (changed || was_min || max_chg)) {
                    rendered_live = win32_invoke_resize_cb();
                }
            }
            if (g_win.shown) {
                if (g_win.in_size_move && rendered_live) {
                    g_win.fb_dirty_full = 0;
                    g_win.exposed = 0;
                } else {
                    g_win.fb_dirty_full = 1;
                    g_win.exposed = 1;
                }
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
            win32_mods_on_focus(1);
            return 0;
        case WM_KILLFOCUS:
            g_win.focused = 0;
            win32_mods_on_focus(0);
            mem_zero(g_win.btn_down, sizeof(g_win.btn_down));
            if (inp) mem_zero(inp->btn_down, sizeof(inp->btn_down));
            return 0;
        case WM_MOUSEMOVE:
            if (!g_win.tracking_leave) {
                win32_track_mouse_leave(hwnd);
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
                inp->mods = win32_mods_mouse(wp);
                // Positive delta = wheel up = negative scroll_y
                inp->scroll_y -= (f32)delta / WIN32_WHEEL_DELTA;
            }
            return 0;
        }
        case WM_MOUSEHWHEEL: {
            short delta = (short)HIWORD(wp);
            if (inp) {
                inp->mods = win32_mods_mouse(wp);
                inp->scroll_x += (f32)delta / WIN32_WHEEL_DELTA;
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            win32_mods_on_key(wp, 1);
            u32 mods = win32_mods();
            OS_Key k = win32_translate_vk(wp);
            b32 is_repeat = (((u64)(uptr)lp & (1ull << WIN32_KEY_REPEAT_BIT)) != 0u) ? 1 : 0;
            if (inp) {
                inp->mods = mods;
                if (k != OS_KEY_NONE && !(k == OS_KEY_F11 && is_repeat) &&
                    inp->key_count < countof(inp->keys)) {
                    OS_KeyEvent ev = { k, mods, is_repeat };
                    inp->keys[inp->key_count++] = ev;
                }
            }
            if (msg == WM_SYSKEYDOWN && wp == VK_F4) break;
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP:
            win32_mods_on_key(wp, 0);
            if (inp) inp->mods = win32_mods();
            break;
        case WM_CHAR: {
            u32 mods = win32_mods();
            if (!(mods & (OS_MOD_CTRL | OS_MOD_ALT))) {
                WCHAR ch = (WCHAR)wp;
                if (win_is_win9x() && ch > (WCHAR)WIN32_W9X_ASCII_MAX && ch <= (WCHAR)BYTE_MASK) {
                    char ab = (char)(u8)ch;
                    WCHAR wc_acp = 0;
                    if (MultiByteToWideChar(CP_ACP, 0, &ab, 1, &wc_acp, 1) == 1) ch = wc_acp;
                }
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
        case WM_GETOBJECT:
            if ((i32)lp == WIN32_OBJID_CLIENT) return win32_a11y_handle_getobject(hwnd, wp, lp);
            break;
        case WM_DPICHANGED: {
            const RECT *sug = (const RECT *)lp;
            if (sug) SetWindowPos(hwnd, 0, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top, SWP_NOZORDER | SWP_NOACTIVATE);
            win32_apply_window_icons(hwnd);
            g_win.exposed = 1;
            return 0;
        }
        default:
            break;
    }
    return win32_def_window_proc_w(hwnd, msg, wp, lp);
}

b32 os_window_init(i32 w, i32 h, const char *title) {
    win32_cleanup_old_exe();
    if (SUCCEEDED(win32_co_init(COINIT_APARTMENTTHREADED))) {
        g_win.com_init = 1;
    }
    win32_enable_dpi_awareness();
    g_win.wake_ev = CreateEventA(0, FALSE, FALSE, 0);
    g_win.fmt_png = win32_register_clipboard_format_w(L"PNG");
    g_win.fmt_gif = win32_register_clipboard_format_w(L"GIF");
    g_win.fmt_jpg = win32_register_clipboard_format_w(L"JFIF");
    win32_init_cursors();
    HINSTANCE hinst = GetModuleHandleA(0);
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = win32_wndproc;
    wc.hInstance = hinst;
    win32_set_class_icons(&wc, hinst);
    wc.hCursor = g_win.cursors[OS_CURSOR_ARROW];
    wc.lpszClassName = L"OSNativeWindow";
    win32_register_class_ex_w(&wc);
    g_win.custom_chrome = g_want_custom_chrome ? 1 : 0;
    i32 init_w = w > WIN32_FB_MIN_DIM ? w : WIN32_INIT_WIN_W;
    i32 init_h = h > WIN32_FB_MIN_DIM ? h : WIN32_INIT_WIN_H;
    i32 frame_w = 0;
    i32 frame_h = 0;
    win32_calc_frame_size(&frame_w, &frame_h);

    i32 win_x = CW_USEDEFAULT;
    i32 win_y = CW_USEDEFAULT;
    RECT wa = {0};
    if ((!g_has_init_placement || !g_init_placement.has_pos) &&
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0)) {
        i32 wa_w = (i32)(wa.right - wa.left);
        i32 wa_h = (i32)(wa.bottom - wa.top);
        if (wa_w > WIN32_FB_MIN_DIM && wa_h > WIN32_FB_MIN_DIM) {
            if (init_w + frame_w > wa_w) init_w = i32_max(WIN32_FB_MIN_DIM, wa_w - frame_w);
            if (init_h + frame_h > wa_h) init_h = i32_max(WIN32_FB_MIN_DIM, wa_h - frame_h);
            win_x = (i32)wa.left + i32_max(0, (wa_w - (init_w + frame_w)) / 2);
            win_y = (i32)wa.top + i32_max(0, (wa_h - (init_h + frame_h)) / 2);
        }
    }

    const char *t0 = (title && title[0]) ? title : (g_win.pending_title[0] ? g_win.pending_title : "Window");
    wchar_t wtitle[WIN32_TITLE_CAP];
    win32_utf8_to_wide(t0, cstr_len(t0), wtitle, WIN32_TITLE_CAP);

    g_win.hwnd = win32_create_window_ex_w(
        0, wc.lpszClassName, wtitle, WS_OVERLAPPEDWINDOW,
        win_x, win_y, init_w + frame_w, init_h + frame_h,
        0, 0, hinst, 0);
    if (!g_win.hwnd) return 0;
    win32_init_window_hooks(g_win.hwnd);
    win32_apply_window_icons(g_win.hwnd);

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
    win32_drag_preview_shutdown();
    win32_net_shutdown();
    win32_lock_acquire(&g_clip.lock);
    win32_free_clip_triplet(g_clip.png, g_clip.bmp, g_clip.orig);
    g_clip.png = 0;
    g_clip.png_len = 0;
    g_clip.bmp = 0;
    g_clip.bmp_len = 0;
    g_clip.orig = 0;
    g_clip.orig_len = 0;
    g_clip.orig_mime = OS_MIME_NONE;
    g_clip.has_media = 0;
    win32_lock_release(&g_clip.lock);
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
    win32_a11y_shutdown();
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

void os_window_set_extra_wait_handle(void *handle) {
    g_win.extra_wait_handle = (HANDLE)handle;
}

void os_window_wait_event(i32 timeout_ms) {
    if (timeout_ms == 0) return;
    MSG msg = {0};
    if (!win32_peek_message_w(&msg, 0, 0, 0, PM_NOREMOVE)) {
        DWORD wait = (timeout_ms < 0) ? INFINITE : (DWORD)timeout_ms;
        HANDLE handles[WIN32_WAIT_HANDLE_MAX];
        DWORD count = 0;
        if (g_win.wake_ev) handles[count++] = g_win.wake_ev;
        if (g_win.extra_wait_handle && g_win.extra_wait_handle != g_win.wake_ev) {
            handles[count++] = g_win.extra_wait_handle;
        }
        if (count > 0) {
            MsgWaitForMultipleObjects(count, handles, FALSE, wait, QS_ALLINPUT);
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
    while (win32_peek_message_w(&msg, 0, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_win.running = 0;
            break;
        }
        TranslateMessage(&msg);
        win32_dispatch_message_w(&msg);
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
