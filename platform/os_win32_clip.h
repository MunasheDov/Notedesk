#pragma once

/*
 * platform/os_win32_clip.h — Win32 Multi-Format Clipboard (UTF-16, CF_DIB, PNG, GIF, JPEG).
 * Included by platform/os_win32_window.c to keep each translation unit well under 1,000 LOC.
 */

void os_clipboard_set(Str text) {
    if (!g_win.hwnd || !OpenClipboard(g_win.hwnd)) return;
    EmptyClipboard();
    int wlen = 0;
    if (text.data && text.len > 0) {
        wlen = MultiByteToWideChar(CP_UTF8, 0, (const char *)text.data, (int)text.len, 0, 0);
        if (wlen < 0) wlen = 0;
    }
    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, (usize)(wlen + 1) * sizeof(wchar_t));
    if (hmem) {
        wchar_t *dst = (wchar_t *)GlobalLock(hmem);
        if (dst) {
            if (wlen > 0) {
                MultiByteToWideChar(CP_UTF8, 0, (const char *)text.data, (int)text.len, dst, wlen);
            }
            dst[wlen] = 0;
            GlobalUnlock(hmem);
            if (!SetClipboardData(CF_UNICODETEXT, hmem)) GlobalFree(hmem);
        } else {
            GlobalFree(hmem);
        }
    }
    CloseClipboard();
}

enum {
    WIN32_CLIP_MAX_WCHARS = 0x1FFFFFFF,
};

Str os_clipboard_get(Arena *scratch) {
    if (!scratch || !g_win.hwnd || !IsClipboardFormatAvailable(CF_UNICODETEXT)) return STR_EMPTY;
    if (!OpenClipboard(g_win.hwnd)) return STR_EMPTY;
    Str out = STR_EMPTY;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        usize max_wchars = (usize)GlobalSize(h) / sizeof(wchar_t);
        const wchar_t *ws = (const wchar_t *)GlobalLock(h);
        if (ws) {
            usize wlen = 0;
            while (wlen < max_wchars && ws[wlen] != 0) {
                ++wlen;
            }
            if (wlen > 0 && wlen <= (usize)WIN32_CLIP_MAX_WCHARS) {
                int u8len = WideCharToMultiByte(CP_UTF8, 0, ws, (int)wlen, 0, 0, 0, 0);
                if (u8len > 0) {
                    u8 *buf = arena_push_raw(scratch, u8, (isize)u8len + 1);
                    WideCharToMultiByte(CP_UTF8, 0, ws, (int)wlen, (char *)buf, u8len, 0, 0);
                    buf[u8len] = 0;
                    out = str_make(buf, (isize)u8len);
                }
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

static void win32_free_clip_triplet(u8 *png, u8 *bmp, u8 *orig) {
    if (orig && orig != png && orig != bmp) os_mem_free(orig);
    if (bmp && bmp != png) os_mem_free(bmp);
    os_mem_free(png);
}

void os_clipboard_set_media(u8 *png, isize png_len, u8 *bmp, isize bmp_len,
                            u8 *orig, isize orig_len, OS_MediaMime orig_mime) {
    AcquireSRWLockExclusive(&g_clip.lock);
    win32_free_clip_triplet(g_clip.png, g_clip.bmp, g_clip.orig);
    g_clip.png = png;
    g_clip.png_len = png_len;
    g_clip.bmp = bmp;
    g_clip.bmp_len = bmp_len;
    g_clip.orig = orig;
    g_clip.orig_len = orig_len;
    g_clip.orig_mime = orig_mime;
    g_clip.has_media = ((png && png_len > 0) || (bmp && bmp_len > 0) || (orig && orig_len > 0)) ? 1 : 0;
    ReleaseSRWLockExclusive(&g_clip.lock);
    os_wake_event_loop();
}

static void win32_set_clip_blob(UINT fmt, const u8 *data, isize len) {
    if (!fmt || !data || len <= 0) return;
    HGLOBAL hm = GlobalAlloc(GMEM_MOVEABLE, (usize)len);
    if (!hm) return;
    void *dst = GlobalLock(hm);
    if (dst) {
        mem_copy(dst, data, (usize)len);
        GlobalUnlock(hm);
        if (!SetClipboardData(fmt, hm)) GlobalFree(hm);
    } else {
        GlobalFree(hm);
    }
}

static void win32_clipboard_apply_pending(void) {
    u8 *png = 0;
    u8 *bmp = 0;
    u8 *orig = 0;
    isize png_len = 0;
    isize bmp_len = 0;
    isize orig_len = 0;
    OS_MediaMime orig_mime = OS_MIME_NONE;

    AcquireSRWLockExclusive(&g_clip.lock);
    if (g_clip.has_media) {
        png = g_clip.png;
        png_len = g_clip.png_len;
        bmp = g_clip.bmp;
        bmp_len = g_clip.bmp_len;
        orig = g_clip.orig;
        orig_len = g_clip.orig_len;
        orig_mime = g_clip.orig_mime;
        g_clip.png = 0;
        g_clip.png_len = 0;
        g_clip.bmp = 0;
        g_clip.bmp_len = 0;
        g_clip.orig = 0;
        g_clip.orig_len = 0;
        g_clip.orig_mime = OS_MIME_NONE;
        g_clip.has_media = 0;
    }
    ReleaseSRWLockExclusive(&g_clip.lock);

    if (!png && !bmp && !orig) return;
    if (g_win.hwnd && OpenClipboard(g_win.hwnd)) {
        EmptyClipboard();
        // CF_DIB is BITMAPINFOHEADER + pixel bits (skip 14-byte BITMAPFILEHEADER)
        if (bmp && bmp_len > WIN32_BMP_MIN_SZ) {
            win32_set_clip_blob(CF_DIB, bmp + WIN32_BMP_FILE_HDR_SZ, bmp_len - WIN32_BMP_FILE_HDR_SZ);
        }
        if (png && png_len > 0 && g_win.fmt_png) {
            win32_set_clip_blob(g_win.fmt_png, png, png_len);
        }
        if (orig && orig_len > 0) {
            if (orig_mime == OS_MIME_GIF && g_win.fmt_gif) {
                win32_set_clip_blob(g_win.fmt_gif, orig, orig_len);
            } else if (orig_mime == OS_MIME_JPEG && g_win.fmt_jpg) {
                win32_set_clip_blob(g_win.fmt_jpg, orig, orig_len);
            } else if (orig_mime == OS_MIME_PNG && !png && g_win.fmt_png) {
                win32_set_clip_blob(g_win.fmt_png, orig, orig_len);
            }
        }
        CloseClipboard();
    }
    win32_free_clip_triplet(png, bmp, orig);
}
