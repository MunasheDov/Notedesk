#pragma once

/*
 * Win64 CRT-Free HKCU "Open With" Registration (included by platform/os_win32_chrome.h).
 * Dynamically loads advapi32.dll and shell32.dll (zero extra link flags, zero UAC prompt).
 * All wchar_t buffers live on the scratch arena (-Wstack-usage=4096 safe).
 * Zero app-domain references.
 */

enum {
    WIN32_ASSOC_BUF_CAP        = 2048,
    WIN32_ASSOC_EXT_CAP        = 64,
    WIN32_ASSOC_NAME_CAP       = 256,
    WIN32_ASSOC_EXE_SUFFIX_LEN = 5,
    WIN32_ASSOC_SHCNE_CHANGED  = 0x08000000,
    WIN32_ASSOC_SHCNE_UPDATE   = 0x00002000,
    WIN32_ASSOC_SHCNF_IDLIST   = 0x0000,
    WIN32_ASSOC_SHCNF_PATHW    = 0x0005,
    WIN32_ASSOC_SHCNF_NOWAIT   = 0x3000,
};

typedef LONG (WINAPI *Win32RegOpenKeyExWFn)(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY);
typedef LONG (WINAPI *Win32RegQueryValueExWFn)(HKEY, LPCWSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);

typedef LONG (WINAPI *Win32RegCreateKeyExWFn)(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM,
                                             const SECURITY_ATTRIBUTES *, PHKEY, LPDWORD);
typedef LONG (WINAPI *Win32RegSetValueExWFn)(HKEY, LPCWSTR, DWORD, DWORD, const BYTE *, DWORD);
typedef LONG (WINAPI *Win32RegDeleteTreeWFn)(HKEY, LPCWSTR);
typedef LONG (WINAPI *Win32RegDeleteValueWFn)(HKEY, LPCWSTR);
typedef LONG (WINAPI *Win32RegCloseKeyFn)(HKEY);
typedef void (WINAPI *Win32SHChangeNotifyFn)(LONG, UINT, LPCVOID, LPCVOID);

typedef struct {
    HMODULE                advapi;
    HMODULE                shell;
    Win32RegCreateKeyExWFn create_key;
    Win32RegSetValueExWFn  set_value;
    Win32RegDeleteTreeWFn  delete_tree;
    Win32RegDeleteValueWFn delete_value;
    Win32RegCloseKeyFn     close_key;
    Win32SHChangeNotifyFn  sh_notify;
} Win32AssocApi;

static b32 win32_assoc_load(Win32AssocApi *api) {
    mem_zero(api, sizeof(*api));
    if (win_is_win9x()) return 0;
    api->advapi = LoadLibraryA("advapi32.dll");
    if (!api->advapi) return 0;
    api->create_key   = (Win32RegCreateKeyExWFn)(void *)GetProcAddress(api->advapi, "RegCreateKeyExW");
    api->set_value    = (Win32RegSetValueExWFn)(void *)GetProcAddress(api->advapi, "RegSetValueExW");
    api->delete_tree  = (Win32RegDeleteTreeWFn)(void *)GetProcAddress(api->advapi, "RegDeleteTreeW");
    if (!api->delete_tree) {
        api->delete_tree = (Win32RegDeleteTreeWFn)(void *)GetProcAddress(api->advapi, "RegDeleteKeyW");
    }
    api->delete_value = (Win32RegDeleteValueWFn)(void *)GetProcAddress(api->advapi, "RegDeleteValueW");
    api->close_key    = (Win32RegCloseKeyFn)(void *)GetProcAddress(api->advapi, "RegCloseKey");
    if (!api->create_key || !api->set_value || !api->close_key) {
        FreeLibrary(api->advapi);
        mem_zero(api, sizeof(*api));
        return 0;
    }
    api->shell = LoadLibraryA("shell32.dll");
    if (api->shell) {
        api->sh_notify = (Win32SHChangeNotifyFn)(void *)GetProcAddress(api->shell, "SHChangeNotify");
    }
    return 1;
}

static void win32_assoc_unload(Win32AssocApi *api) {
    if (!api) return;
    if (api->shell) FreeLibrary(api->shell);
    if (api->advapi) FreeLibrary(api->advapi);
    mem_zero(api, sizeof(*api));
}

static b32 win32_assoc_set_sz(const Win32AssocApi *api, const wchar_t *subkey,
                              const wchar_t *val_name, const wchar_t *val_str) {
    HKEY hk = 0;
    LONG rc = api->create_key(HKEY_CURRENT_USER, subkey, 0, 0,
                              REG_OPTION_NON_VOLATILE, KEY_WRITE, 0, &hk, 0);
    if (rc != ERROR_SUCCESS) return 0;
    b32 ok = 1;
    if (val_str) {
        DWORD cb = (DWORD)((wstr_len(val_str) + 1) * (isize)sizeof(wchar_t));
        if (api->set_value(hk, val_name, 0, REG_SZ, (const BYTE *)val_str, cb) != ERROR_SUCCESS) {
            ok = 0;
        }
    }
    api->close_key(hk);
    return ok;
}

static const char *win32_assoc_exe_base(const char *exe_path) {
    if (!exe_path) return "";
    const char *s1 = cstr_find_last_char(exe_path, '\\');
    const char *s2 = cstr_find_last_char(exe_path, '/');
    const char *sep = (s1 && s2) ? (s1 > s2 ? s1 : s2) : (s1 ? s1 : s2);
    return sep ? (sep + 1) : exe_path;
}

static b32 win32_assoc_format_ext_w(const char *ext, wchar_t *out, isize cap) {
    if (!ext || !ext[0] || !out || cap <= 2) return 0;
    out[0] = 0;
    isize n = 0;
    if (ext[0] != '.') out[n++] = L'.';
    for (const char *p = ext; *p && n + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (c == '\\' || c == '/' || ascii_is_space(c)) return 0;
        out[n++] = (wchar_t)ascii_lower(c);
    }
    out[n] = 0;
    return n > 1;
}

static void win32_assoc_fallback_exe_base(const char *app_name, char *out, isize cap) {
    isize n = 0;
    for (const char *p = app_name ? app_name : ""; *p && n + WIN32_ASSOC_EXE_SUFFIX_LEN < cap; ++p) {
        u8 c = (u8)*p;
        if (ascii_is_alnum(c)) out[n++] = (char)ascii_lower(c);
        else if (c == '-' || c == '_') out[n++] = (char)c;
    }
    if (n == 0) {
        cstr_copy_cstr(out, cap, "app.exe");
    } else {
        out[n] = 0;
        cstr_fmt(out + n, cap - n, ".exe");
    }
}

b32 os_register_open_with(const char *app_name, const char *exe_path,
                          const char *const *exts, isize ext_count,
                          const u8 *icon_png, isize icon_png_len) {
    (void)icon_png;
    (void)icon_png_len;
    if (!app_name || !app_name[0]) return 0;

    Win32AssocApi api;
    if (!win32_assoc_load(&api)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char    *exe_norm = arena_push(scratch.arena, char, WIN32_PATH_CAP);
    wchar_t *wapp     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_NAME_CAP);
    wchar_t *wexe     = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wbase    = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_NAME_CAP);
    wchar_t *wkey     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_BUF_CAP);
    wchar_t *wval     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_BUF_CAP);
    wchar_t *wext     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_EXT_CAP);

    if (exe_path && exe_path[0]) {
        cstr_copy_cstr(exe_norm, WIN32_PATH_CAP, exe_path);
    } else if (!os_get_exe_path(exe_norm, WIN32_PATH_CAP)) {
        scratch_end(scratch);
        win32_assoc_unload(&api);
        return 0;
    }
    for (char *p = exe_norm; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    const char *base_c = win32_assoc_exe_base(exe_norm);
    if (!base_c[0]) {
        scratch_end(scratch);
        win32_assoc_unload(&api);
        return 0;
    }

    win32_utf8_to_wide(app_name, cstr_len(app_name), wapp, WIN32_ASSOC_NAME_CAP);
    win32_utf8_to_wide(exe_norm, cstr_len(exe_norm), wexe, WIN32_PATH_CAP);
    win32_utf8_to_wide(base_c, cstr_len(base_c), wbase, WIN32_ASSOC_NAME_CAP);

    /* HKCU\Software\Classes\Applications\<exe_base> -> FriendlyAppName */
    wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\Applications\\");
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
    b32 ok = win32_assoc_set_sz(&api, wkey, L"FriendlyAppName", wapp);

    /* ...\DefaultIcon -> <exe_path>,0 */
    wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\Applications\\");
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\DefaultIcon");
    wstr_copy(wval, WIN32_ASSOC_BUF_CAP, wexe);
    wstr_append(wval, WIN32_ASSOC_BUF_CAP, L",0");
    if (!win32_assoc_set_sz(&api, wkey, 0, wval)) ok = 0;

    /* ...\shell\open\command -> "<exe_path>" "%1" */
    wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\Applications\\");
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\shell\\open\\command");
    wstr_copy(wval, WIN32_ASSOC_BUF_CAP, L"\"");
    wstr_append(wval, WIN32_ASSOC_BUF_CAP, wexe);
    wstr_append(wval, WIN32_ASSOC_BUF_CAP, L"\" \"%1\"");
    if (!win32_assoc_set_sz(&api, wkey, 0, wval)) ok = 0;

    /* ...\SupportedTypes -> empty REG_SZ value per .ext */
    if (exts && ext_count > 0) {
        wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\Applications\\");
        wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
        wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\SupportedTypes");
        HKEY hsup = 0;
        if (api.create_key(HKEY_CURRENT_USER, wkey, 0, 0,
                           REG_OPTION_NON_VOLATILE, KEY_WRITE, 0, &hsup, 0) == ERROR_SUCCESS) {
            static const wchar_t kEmptyW[1] = { 0 };
            for (isize i = 0; i < ext_count; ++i) {
                if (win32_assoc_format_ext_w(exts[i], wext, WIN32_ASSOC_EXT_CAP)) {
                    (void)api.set_value(hsup, wext, 0, REG_SZ,
                                        (const BYTE *)kEmptyW, (DWORD)sizeof(wchar_t));
                }
            }
            api.close_key(hsup);
        }
    }

    /* HKCU\Software\Classes\*\OpenWithList\<exe_base> (any file) */
    wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\*\\OpenWithList\\");
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
    (void)win32_assoc_set_sz(&api, wkey, 0, 0);

    /* HKCU\Software\Classes\.<ext>\OpenWithList\<exe_base> */
    if (exts && ext_count > 0) {
        for (isize i = 0; i < ext_count; ++i) {
            if (!win32_assoc_format_ext_w(exts[i], wext, WIN32_ASSOC_EXT_CAP)) continue;
            wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\");
            wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wext);
            wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\OpenWithList\\");
            wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
            (void)win32_assoc_set_sz(&api, wkey, 0, 0);
        }
    }

    if (api.sh_notify) {
        api.sh_notify(WIN32_ASSOC_SHCNE_CHANGED, WIN32_ASSOC_SHCNF_IDLIST, 0, 0);
    }

    scratch_end(scratch);
    win32_assoc_unload(&api);
    return ok ? 1 : 0;
}

b32 os_unregister_open_with(const char *app_name, const char *const *exts, isize ext_count) {
    if (!app_name || !app_name[0]) return 0;

    Win32AssocApi api;
    if (!win32_assoc_load(&api)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char    *exe_buf = arena_push(scratch.arena, char, WIN32_PATH_CAP);
    char    *fb_base = arena_push(scratch.arena, char, WIN32_ASSOC_NAME_CAP);
    wchar_t *wbase   = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_NAME_CAP);
    wchar_t *wkey    = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_BUF_CAP);
    wchar_t *wext    = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_EXT_CAP);

    const char *base_c = 0;
    if (os_get_exe_path(exe_buf, WIN32_PATH_CAP) && exe_buf[0]) {
        base_c = win32_assoc_exe_base(exe_buf);
    }
    if (!base_c || !base_c[0]) {
        win32_assoc_fallback_exe_base(app_name, fb_base, WIN32_ASSOC_NAME_CAP);
        base_c = fb_base;
    }
    win32_utf8_to_wide(base_c, cstr_len(base_c), wbase, WIN32_ASSOC_NAME_CAP);

    if (api.delete_tree) {
        wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\Applications\\");
        wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
        (void)api.delete_tree(HKEY_CURRENT_USER, wkey);

        wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\*\\OpenWithList\\");
        wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
        (void)api.delete_tree(HKEY_CURRENT_USER, wkey);

        if (exts && ext_count > 0) {
            for (isize i = 0; i < ext_count; ++i) {
                if (!win32_assoc_format_ext_w(exts[i], wext, WIN32_ASSOC_EXT_CAP)) continue;
                wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\");
                wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wext);
                wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\OpenWithList\\");
                wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
                (void)api.delete_tree(HKEY_CURRENT_USER, wkey);
            }
        }
    }

    if (api.sh_notify) {
        api.sh_notify(WIN32_ASSOC_SHCNE_CHANGED, WIN32_ASSOC_SHCNF_IDLIST, 0, 0);
    }

    scratch_end(scratch);
    win32_assoc_unload(&api);
    return 1;
}

static b32 win32_assoc_read_sz(Win32RegOpenKeyExWFn open_fn, Win32RegQueryValueExWFn query_fn,
                               Win32RegCloseKeyFn close_fn, const wchar_t *subkey,
                               const wchar_t *val_name, wchar_t *out, isize cap, b32 *out_key_exists) {
    if (out_key_exists) *out_key_exists = 0;
    if (out && cap > 0) out[0] = 0;
    HKEY hk = 0;
    if (open_fn(HKEY_CURRENT_USER, subkey, 0, KEY_READ, &hk) != ERROR_SUCCESS) return 0;
    if (out_key_exists) *out_key_exists = 1;
    DWORD typ = 0;
    DWORD cb = (DWORD)(cap * (isize)sizeof(wchar_t));
    b32 ok = (query_fn(hk, val_name, 0, &typ, (LPBYTE)out, &cb) == ERROR_SUCCESS &&
              (typ == REG_SZ || typ == REG_EXPAND_SZ)) ? 1 : 0;
    if (ok && cap > 0) out[cap - 1] = 0;
    else if (out && cap > 0) out[0] = 0;
    close_fn(hk);
    return ok;
}

static b32 win32_assoc_wstr_eq(const wchar_t *a, const wchar_t *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return (*a == 0 && *b == 0) ? 1 : 0;
}

void os_sync_shell_icons(const char *app_name, b32 force_notify) {
    if (!app_name || !app_name[0]) return;
    Win32AssocApi api;
    if (!win32_assoc_load(&api)) return;
    Win32RegOpenKeyExWFn open_fn = (Win32RegOpenKeyExWFn)(void *)GetProcAddress(api.advapi, "RegOpenKeyExW");
    Win32RegQueryValueExWFn query_fn = (Win32RegQueryValueExWFn)(void *)GetProcAddress(api.advapi, "RegQueryValueExW");
    if (!open_fn || !query_fn) {
        win32_assoc_unload(&api);
        return;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    char    *exe_norm = arena_push(scratch.arena, char, WIN32_PATH_CAP);
    wchar_t *wapp     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_NAME_CAP);
    wchar_t *wexe     = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wbase    = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_NAME_CAP);
    wchar_t *wkey     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_BUF_CAP);
    wchar_t *wicon    = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_BUF_CAP);
    wchar_t *wcmd     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_BUF_CAP);
    wchar_t *wcur     = arena_push(scratch.arena, wchar_t, WIN32_ASSOC_BUF_CAP);

    if (!os_get_exe_path(exe_norm, WIN32_PATH_CAP) || !exe_norm[0]) {
        scratch_end(scratch);
        win32_assoc_unload(&api);
        return;
    }
    for (char *p = exe_norm; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    const char *base_c = win32_assoc_exe_base(exe_norm);
    win32_utf8_to_wide(app_name, cstr_len(app_name), wapp, WIN32_ASSOC_NAME_CAP);
    win32_utf8_to_wide(exe_norm, cstr_len(exe_norm), wexe, WIN32_PATH_CAP);
    win32_utf8_to_wide(base_c, cstr_len(base_c), wbase, WIN32_ASSOC_NAME_CAP);

    wstr_copy(wicon, WIN32_ASSOC_BUF_CAP, wexe);
    wstr_append(wicon, WIN32_ASSOC_BUF_CAP, L",0");
    wstr_copy(wcmd, WIN32_ASSOC_BUF_CAP, L"\"");
    wstr_append(wcmd, WIN32_ASSOC_BUF_CAP, wexe);
    wstr_append(wcmd, WIN32_ASSOC_BUF_CAP, L"\" \"%1\"");

    b32 repaired = 0;
    b32 exists = 0;

    /* 1. HKCU\Software\Classes\<app>.File\DefaultIcon & command */
    wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\");
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wapp);
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L".File\\DefaultIcon");
    if (win32_assoc_read_sz(open_fn, query_fn, api.close_key, wkey, 0, wcur, WIN32_ASSOC_BUF_CAP, &exists) || exists) {
        if (!win32_assoc_wstr_eq(wcur, wicon)) {
            (void)win32_assoc_set_sz(&api, wkey, 0, wicon);
            wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\");
            wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wapp);
            wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L".File\\shell\\open\\command");
            (void)win32_assoc_set_sz(&api, wkey, 0, wcmd);
            repaired = 1;
        }
    }

    /* 2. HKCU\Software\Classes\Applications\<exe_base>\DefaultIcon & command */
    if (base_c[0]) {
        wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\Applications\\");
        wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
        wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\DefaultIcon");
        if (win32_assoc_read_sz(open_fn, query_fn, api.close_key, wkey, 0, wcur, WIN32_ASSOC_BUF_CAP, &exists) || exists) {
            if (!win32_assoc_wstr_eq(wcur, wicon)) {
                (void)win32_assoc_set_sz(&api, wkey, 0, wicon);
                wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\Applications\\");
                wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wbase);
                wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\shell\\open\\command");
                (void)win32_assoc_set_sz(&api, wkey, 0, wcmd);
                repaired = 1;
            }
        }
    }

    /* 3. HKCU\Software\<app>\Capabilities -> ApplicationIcon */
    wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\");
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wapp);
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\Capabilities");
    (void)win32_assoc_read_sz(open_fn, query_fn, api.close_key, wkey, L"ApplicationIcon",
                              wcur, WIN32_ASSOC_BUF_CAP, &exists);
    if (exists && !win32_assoc_wstr_eq(wcur, wicon)) {
        (void)win32_assoc_set_sz(&api, wkey, L"ApplicationIcon", wicon);
        repaired = 1;
    }

    /* 4. HKCU\Software\Classes\*\shell\EditWith<app> -> Icon & command */
    wstr_copy(wkey, WIN32_ASSOC_BUF_CAP, L"Software\\Classes\\*\\shell\\EditWith");
    wstr_append(wkey, WIN32_ASSOC_BUF_CAP, wapp);
    (void)win32_assoc_read_sz(open_fn, query_fn, api.close_key, wkey, L"Icon",
                              wcur, WIN32_ASSOC_BUF_CAP, &exists);
    if (exists && !win32_assoc_wstr_eq(wcur, wicon)) {
        (void)win32_assoc_set_sz(&api, wkey, L"Icon", wicon);
        wstr_append(wkey, WIN32_ASSOC_BUF_CAP, L"\\command");
        (void)win32_assoc_set_sz(&api, wkey, 0, wcmd);
        repaired = 1;
    }

    if ((repaired || force_notify) && api.sh_notify) {
        api.sh_notify(WIN32_ASSOC_SHCNE_UPDATE,
                      WIN32_ASSOC_SHCNF_PATHW | WIN32_ASSOC_SHCNF_NOWAIT, wexe, 0);
        api.sh_notify(WIN32_ASSOC_SHCNE_CHANGED,
                      WIN32_ASSOC_SHCNF_IDLIST | WIN32_ASSOC_SHCNF_NOWAIT, 0, 0);
    }

    scratch_end(scratch);
    win32_assoc_unload(&api);
}

#include "platform/os_win32_jumplist.h"
