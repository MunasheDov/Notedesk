#pragma once

/*
 * Win64 CRT-Free Default-Application Query via shlwapi.dll AssocQueryStringW.
 * Included by platform/os_win32_chrome.h. Dynamically loaded, zero extra link deps,
 * scratch-arena wide buffers (-Wstack-usage=4096 safe), bounded 32-entry cache via
 * base/base_mime.h. Zero app-domain references.
 */

#include "base/base_mime.h"

enum {
    WIN32_MIME_KEY_CAP             = 48,
    WIN32_ASSOCSTR_FRIENDLYAPPNAME = 4,
};

typedef HRESULT (WINAPI *Win32AssocQueryStringWFn)(DWORD flags, DWORD str, LPCWSTR assoc,
                                                   LPCWSTR extra, LPWSTR out, DWORD *pcch_out);

static BaseMimeAppCache         g_win32_mime_cache;
static b32                      g_win32_mime_init = 0;
static Win32AssocQueryStringWFn g_win32_assoc_fn  = 0;

static b32 win32_mime_query_uncached(const char *key, char *out_name, isize cap) {
    if (!g_win32_mime_init) {
        g_win32_mime_init = 1;
        HMODULE mod = LoadLibraryW(L"shlwapi.dll");
        if (mod) {
            g_win32_assoc_fn = (Win32AssocQueryStringWFn)(void *)GetProcAddress(mod, "AssocQueryStringW");
        }
    }
    if (!g_win32_assoc_fn || !key || !key[0]) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wkey = arena_push(scratch.arena, wchar_t, WIN32_MIME_KEY_CAP);
    wchar_t *wout = arena_push(scratch.arena, wchar_t, BASE_MIME_NAME_CAP);
    win32_utf8_to_wide(key, cstr_len(key), wkey, WIN32_MIME_KEY_CAP);
    DWORD cch = (DWORD)BASE_MIME_NAME_CAP;
    HRESULT hr = g_win32_assoc_fn(0u, (DWORD)WIN32_ASSOCSTR_FRIENDLYAPPNAME, wkey, 0, wout, &cch);
    b32 ok = 0;
    if (hr == S_OK && cch > 1u && wout[0] != 0) {
        int n = win32_wide_to_utf8(wout, -1, out_name, (int)cap);
        ok = (n > 0 && out_name[0] != 0) ? 1 : 0;
    }
    scratch_end(scratch);
    return ok;
}

b32 os_query_default_app_name(const char *target, char *out_name, isize out_cap) {
    char key[WIN32_MIME_KEY_CAP];
    if (base_mime_classify_target(target, key, (isize)sizeof(key)) == BASE_MIME_TARGET_NONE) {
        if (out_name && out_cap > 0) out_name[0] = 0;
        return 0;
    }
    const char *alt = cstr_eq(key, "https") ? "http" : 0;
    return base_mime_cache_query(&g_win32_mime_cache, key, alt,
                                 win32_mime_query_uncached, out_name, out_cap);
}
