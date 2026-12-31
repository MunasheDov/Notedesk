#pragma once

/*
 * Win64 CRT-Free Default-Application Query via shlwapi.dll AssocQueryStringW.
 * Included by platform/os_win32_chrome.h. Dynamically loaded, zero extra link deps,
 * scratch-arena wide buffers (-Wstack-usage=4096 safe), bounded 32-entry cache.
 * Zero app-domain references.
 */

enum {
    WIN32_MIME_CACHE_SLOTS         = 32,
    WIN32_MIME_KEY_CAP             = 48,
    WIN32_MIME_NAME_CAP            = 128,
    WIN32_MIME_SCHEME_MIN          = 2,
    WIN32_MIME_SCHEME_MAX          = 24,
    WIN32_MIME_FILE_PFX            = 7,
    WIN32_MIME_EXT_MAX             = 16,
    WIN32_ASSOCSTR_FRIENDLYAPPNAME = 4,
};

typedef HRESULT (WINAPI *Win32AssocQueryStringWFn)(DWORD flags, DWORD str, LPCWSTR assoc,
                                                   LPCWSTR extra, LPWSTR out, DWORD *pcch_out);

typedef struct {
    b32  used;
    b32  found;
    u64  last_use;
    char key[WIN32_MIME_KEY_CAP];
    char name[WIN32_MIME_NAME_CAP];
} Win32MimeCacheSlot;

static Win32MimeCacheSlot       g_win32_mime_cache[WIN32_MIME_CACHE_SLOTS];
static u64                      g_win32_mime_clock = 0;
static b32                      g_win32_mime_init  = 0;
static Win32AssocQueryStringWFn g_win32_assoc_fn   = 0;

static b32 win32_mime_extract_key(const char *target, char *out_key, isize cap) {
    if (!target || !target[0] || !out_key || cap <= 2) return 0;
    out_key[0] = 0;
    Str s = str_trim(str_from_cstr(target));
    if (s.len <= 0) return 0;

    if (s.len >= WIN32_MIME_SCHEME_MIN + 1 && ascii_is_alpha(s.data[0])) {
        isize i = 1;
        while (i < s.len && i <= WIN32_MIME_SCHEME_MAX &&
               (ascii_is_alnum(s.data[i]) || s.data[i] == '+' || s.data[i] == '-' || s.data[i] == '.')) {
            i++;
        }
        if (i >= WIN32_MIME_SCHEME_MIN && i <= WIN32_MIME_SCHEME_MAX && i < s.len && s.data[i] == ':') {
            Str sch = str_slice(s, 0, i);
            if (str_eq_nocase(sch, STR("file")) && s.len > WIN32_MIME_FILE_PFX &&
                str_starts_with_nocase(s, STR("file://"))) {
                s = str_slice(s, WIN32_MIME_FILE_PFX, s.len);
            } else {
                if (i + 1 >= cap) return 0;
                for (isize k = 0; k < i; ++k) out_key[k] = (char)ascii_lower(s.data[k]);
                out_key[i] = 0;
                return 1;
            }
        }
    }

    isize end = s.len;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '?' || s.data[i] == '#') {
            end = i;
            break;
        }
    }
    Str clean = str_slice(s, 0, end);
    isize dot = IDX_NONE;
    for (isize i = clean.len - 1; i >= 0; --i) {
        u8 ch = clean.data[i];
        if (ch == '/' || ch == '\\') break;
        if (ch == '.') {
            dot = i;
            break;
        }
    }
    if (dot < 0 || dot + 1 >= clean.len) return 0;
    Str ext = str_slice(clean, dot, clean.len);
    if (ext.len <= 1 || ext.len > WIN32_MIME_EXT_MAX || ext.len + 1 >= cap) return 0;
    for (isize i = 0; i < ext.len; ++i) out_key[i] = (char)ascii_lower(ext.data[i]);
    out_key[ext.len] = 0;
    return 1;
}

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
    wchar_t *wout = arena_push(scratch.arena, wchar_t, WIN32_MIME_NAME_CAP);
    win32_utf8_to_wide(key, cstr_len(key), wkey, WIN32_MIME_KEY_CAP);
    DWORD cch = (DWORD)WIN32_MIME_NAME_CAP;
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
    if (!out_name || out_cap <= 1) return 0;
    out_name[0] = 0;
    if (!target || !target[0]) return 0;

    char key[WIN32_MIME_KEY_CAP];
    if (!win32_mime_extract_key(target, key, (isize)sizeof(key))) return 0;

    Win32MimeCacheSlot *empty = 0;
    Win32MimeCacheSlot *oldest = 0;
    for (i32 i = 0; i < WIN32_MIME_CACHE_SLOTS; ++i) {
        Win32MimeCacheSlot *s = &g_win32_mime_cache[i];
        if (!s->used) {
            if (!empty) empty = s;
            continue;
        }
        if (cstr_eq(s->key, key)) {
            s->last_use = ++g_win32_mime_clock;
            if (s->found && s->name[0]) {
                cstr_copy_cstr(out_name, out_cap, s->name);
                return 1;
            }
            return 0;
        }
        if (!oldest || s->last_use < oldest->last_use) oldest = s;
    }

    char found_name[WIN32_MIME_NAME_CAP];
    found_name[0] = 0;
    b32 ok = win32_mime_query_uncached(key, found_name, (isize)sizeof(found_name));
    if (!ok && cstr_eq(key, "https")) {
        ok = win32_mime_query_uncached("http", found_name, (isize)sizeof(found_name));
    }

    Win32MimeCacheSlot *dst = empty ? empty : oldest;
    if (dst) {
        mem_zero(dst, sizeof(*dst));
        dst->used = 1;
        dst->found = ok ? 1 : 0;
        dst->last_use = ++g_win32_mime_clock;
        cstr_copy_cstr(dst->key, (isize)sizeof(dst->key), key);
        if (ok) cstr_copy_cstr(dst->name, (isize)sizeof(dst->name), found_name);
    }

    if (ok && found_name[0]) {
        cstr_copy_cstr(out_name, out_cap, found_name);
        return 1;
    }
    return 0;
}
