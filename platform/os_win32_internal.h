#pragma once

/*
 * Internal contracts shared across Windows (Win32) OS translation units:
 *   os_win32_window.c, os_win32_font.c, os_win32_net.c, os_win32_media.c
 *
 * Pure C11, zero CRT / zero msvcrt.dll, zero app-domain types.
 */

#include "base/base_os.h"

#include <windows.h>

enum {
    WIN32_PATH_CAP = 1024,
};

#define WIN32_NS_PER_SEC       1000000000ull
#define WIN32_FILETIME_TICKS_S 10000000ull
#define WIN32_FILETIME_EPOCH_S 11644473600ll

/* ---- Freestanding UTF-16 helpers (zero CRT / zero msvcrt.dll) ---- */

static inline isize wstr_len(const wchar_t *s) {
    if (!s) return 0;
    const wchar_t *p = s;
    while (*p) ++p;
    return (isize)(p - s);
}

static inline isize wstr_copy(wchar_t *dst, isize cap, const wchar_t *src) {
    if (!dst || cap <= 0) return 0;
    isize n = 0;
    if (src) {
        while (src[n] && n + 1 < cap) {
            dst[n] = src[n];
            ++n;
        }
    }
    dst[n] = 0;
    return n;
}

static inline isize wstr_append(wchar_t *dst, isize cap, const wchar_t *src) {
    if (!dst || cap <= 0) return 0;
    isize n = wstr_len(dst);
    if (src) {
        for (isize i = 0; src[i] && n + 1 < cap; ++i) {
            dst[n++] = src[i];
        }
    }
    if (n < cap) dst[n] = 0;
    return n;
}

static inline wchar_t *wstr_find_last_char(wchar_t *s, wchar_t ch) {
    if (!s) return 0;
    wchar_t *found = 0;
    for (wchar_t *p = s; *p; ++p) {
        if (*p == ch) found = p;
    }
    return found;
}

static inline void wstr_append_ascii(wchar_t *dst, isize cap, const char *s) {
    if (!dst || cap <= 0 || !s) return;
    isize n = wstr_len(dst);
    for (isize i = 0; s[i] && n + 1 < cap; ++i) {
        dst[n++] = (wchar_t)(u8)s[i];
    }
    if (n < cap) dst[n] = 0;
}

/* ---- UTF-8 <-> UTF-16 & path helpers (os_win32_window.c) ---- */

int  win32_utf8_to_wide(const char *src, isize src_len, wchar_t *dst, int dst_cap);
int  win32_wide_to_utf8(const wchar_t *src, int src_len, char *dst, int dst_cap);
void win32_mkdir_p_w(const wchar_t *path);

/* ---- Internal shutdown hooks ---- */

void win32_net_shutdown(void);
b32  win32_http_get_range(const char *url, i64 range_start, i64 range_end, isize max_bytes,
                          u8 **out_body, isize *out_len, i32 *out_status);
void win32_fs_set_err(OS_FsErr err);
void win32_fs_set_gle(DWORD gle);
