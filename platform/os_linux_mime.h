#pragma once

/*
 * Linux XDG Default-Application Lookup for URLs, URIs & File Extensions (Pure C11).
 * Included by platform/os_linux_sys.c. Zero fork/exec, bounded 32-entry cache via
 * base/base_mime.h, zero app-domain references.
 */

#include "base/base_mime.h"

enum {
    LINUX_MIME_DESK_CAP    = 160,
    LINUX_MIME_MAX_BYTES   = 256 * 1024,
    LINUX_MIME_DESK_MAX    = 64 * 1024,
    LINUX_MIME_SEC_NONE    = 0,
    LINUX_MIME_SEC_DEFAULT = 1,
    LINUX_MIME_SEC_ADDED   = 2,
    LINUX_MIME_SEC_CACHE   = 3,
    LINUX_MIME_SEC_OTHER   = 4,
};

static BaseMimeAppCache g_linux_mime_cache;

static b32 linux_mime_read_file(const char *path, isize max_bytes, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!path || !path[0] || !out_data || !out_len) return 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    struct stat st = {0};
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > max_bytes) {
        close(fd);
        return 0;
    }
    isize sz = (isize)st.st_size;
    u8 *buf = (u8 *)os_mem_alloc((usize)sz + 1u);
    if (!buf) {
        close(fd);
        return 0;
    }
    isize got = 0;
    while (got < sz) {
        isize r = (isize)read(fd, buf + got, (usize)(sz - got));
        if (r > 0) got += r;
        else if (r == 0) break;
        else if (errno != EINTR) {
            got = 0;
            break;
        }
    }
    close(fd);
    if (got <= 0) {
        os_mem_free(buf);
        return 0;
    }
    buf[got] = 0;
    *out_data = buf;
    *out_len = got;
    return 1;
}

static b32 linux_mime_parse_section(Str line, Str *out_sec) {
    if (line.len < 2 || line.data[0] != '[' || line.data[line.len - 1] != ']') return 0;
    if (out_sec) *out_sec = str_trim(str_slice(line, 1, line.len - 1));
    return 1;
}

static b32 linux_mime_parse_desktop_name(const char *desktop_path, char *out_name, isize cap) {
    if (!desktop_path || !desktop_path[0] || !out_name || cap <= 1) return 0;
    u8 *data = 0;
    isize len = 0;
    if (!linux_mime_read_file(desktop_path, LINUX_MIME_DESK_MAX, &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        return 0;
    }

    b32 in_entry = 0;
    b32 found = 0;
    Str rem = str_make(data, len);
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len <= 0 || line.data[0] == '#') continue;
        Str sec = STR_EMPTY;
        if (linux_mime_parse_section(line, &sec)) {
            if (in_entry) break;
            if (str_eq(sec, STR("Desktop Entry"))) in_entry = 1;
            continue;
        }
        if (!in_entry) continue;
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        if (str_eq(str_trim(kv.head), STR("Name"))) {
            Str val = str_trim(kv.tail);
            if (val.len > 0) {
                cstr_copy(out_name, cap, val);
                found = out_name[0] != 0;
                break;
            }
        }
    }
    os_mem_free(data);
    return found;
}

static b32 linux_mime_resolve_desktop_id(Str desktop_id, const char *data_home,
                                         char *out_name, isize cap) {
    desktop_id = str_trim(desktop_id);
    if (desktop_id.len <= 0 || desktop_id.len >= LINUX_MIME_DESK_CAP) return 0;
    for (isize i = 0; i < desktop_id.len; ++i) {
        if (desktop_id.data[i] == '/' || desktop_id.data[i] == '\\') return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    b32 ok = 0;
    if (data_home && data_home[0]) {
        cstr_fmt(path, LINUX_FS_PATH_CAP, "%s/applications/%.*s",
                 data_home, (i32)desktop_id.len, desktop_id.cdata);
        ok = linux_mime_parse_desktop_name(path, out_name, cap);
    }
    static const char *const kSysDirs[] = {
        "/usr/local/share/applications",
        "/usr/share/applications",
        "/var/lib/flatpak/exports/share/applications",
        "/var/lib/snapd/desktop/applications",
    };
    for (isize i = 0; !ok && i < countof(kSysDirs); ++i) {
        cstr_fmt(path, LINUX_FS_PATH_CAP, "%s/%.*s",
                 kSysDirs[i], (i32)desktop_id.len, desktop_id.cdata);
        ok = linux_mime_parse_desktop_name(path, out_name, cap);
    }
    scratch_end(scratch);
    return ok;
}

static b32 linux_mime_resolve_list_val(Str val, const char *data_home, char *out_name, isize cap) {
    Str rem = val;
    while (rem.len > 0) {
        Cut c = str_cut(rem, ';');
        Str item = str_trim(c.head);
        rem = c.ok ? c.tail : STR_EMPTY;
        if (item.len > 0 && linux_mime_resolve_desktop_id(item, data_home, out_name, cap)) return 1;
    }
    return 0;
}

static b32 linux_mime_lookup_in_file(const char *list_path, Str want_mime, i32 want_sec,
                                     const char *data_home, char *out_name, isize cap) {
    if (!list_path || !list_path[0]) return 0;
    u8 *data = 0;
    isize len = 0;
    if (!linux_mime_read_file(list_path, LINUX_MIME_MAX_BYTES, &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        return 0;
    }

    i32 cur_sec = LINUX_MIME_SEC_NONE;
    b32 found = 0;
    Str rem = str_make(data, len);
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len <= 0 || line.data[0] == '#') continue;
        Str sec = STR_EMPTY;
        if (linux_mime_parse_section(line, &sec)) {
            if (str_eq(sec, STR("Default Applications"))) cur_sec = LINUX_MIME_SEC_DEFAULT;
            else if (str_eq(sec, STR("Added Associations"))) cur_sec = LINUX_MIME_SEC_ADDED;
            else if (str_eq(sec, STR("MIME Cache"))) cur_sec = LINUX_MIME_SEC_CACHE;
            else cur_sec = LINUX_MIME_SEC_OTHER;
            continue;
        }
        if (cur_sec != want_sec) continue;
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        if (str_eq_nocase(str_trim(kv.head), want_mime)) {
            if (linux_mime_resolve_list_val(kv.tail, data_home, out_name, cap)) {
                found = 1;
                break;
            }
        }
    }
    os_mem_free(data);
    return found;
}

static b32 linux_mime_resolve_uncached(const char *mime_cstr, char *out_name, isize cap) {
    if (!mime_cstr || !mime_cstr[0]) return 0;
    Str want = str_from_cstr(mime_cstr);
    ArenaTemp scratch = scratch_begin(0, 0);
    char *cfg_home = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *data_home = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *path = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);

    const char *xdg_cfg = getenv("XDG_CONFIG_HOME");
    if (xdg_cfg && xdg_cfg[0]) {
        cstr_copy_cstr(cfg_home, LINUX_FS_PATH_CAP, xdg_cfg);
    } else {
        const char *home = getenv("HOME");
        if (home && home[0]) cstr_fmt(cfg_home, LINUX_FS_PATH_CAP, "%s/.config", home);
    }
    (void)linux_assoc_data_home(data_home, LINUX_FS_PATH_CAP);

    b32 ok = 0;
    if (cfg_home[0]) {
        cstr_fmt(path, LINUX_FS_PATH_CAP, "%s/mimeapps.list", cfg_home);
        ok = linux_mime_lookup_in_file(path, want, LINUX_MIME_SEC_DEFAULT, data_home, out_name, cap);
    }
    if (!ok && data_home[0]) {
        cstr_fmt(path, LINUX_FS_PATH_CAP, "%s/applications/mimeapps.list", data_home);
        ok = linux_mime_lookup_in_file(path, want, LINUX_MIME_SEC_DEFAULT, data_home, out_name, cap);
    }
    if (!ok) {
        ok = linux_mime_lookup_in_file("/etc/xdg/mimeapps.list", want,
                                       LINUX_MIME_SEC_DEFAULT, data_home, out_name, cap);
    }
    if (!ok) {
        ok = linux_mime_lookup_in_file("/usr/share/applications/mimeapps.list", want,
                                       LINUX_MIME_SEC_DEFAULT, data_home, out_name, cap);
    }
    if (!ok) {
        ok = linux_mime_lookup_in_file("/usr/share/applications/defaults.list", want,
                                       LINUX_MIME_SEC_DEFAULT, data_home, out_name, cap);
    }
    if (!ok && cfg_home[0]) {
        cstr_fmt(path, LINUX_FS_PATH_CAP, "%s/mimeapps.list", cfg_home);
        ok = linux_mime_lookup_in_file(path, want, LINUX_MIME_SEC_ADDED, data_home, out_name, cap);
    }
    if (!ok && data_home[0]) {
        cstr_fmt(path, LINUX_FS_PATH_CAP, "%s/applications/mimeinfo.cache", data_home);
        ok = linux_mime_lookup_in_file(path, want, LINUX_MIME_SEC_CACHE, data_home, out_name, cap);
    }
    if (!ok) {
        ok = linux_mime_lookup_in_file("/usr/share/applications/mimeinfo.cache", want,
                                       LINUX_MIME_SEC_CACHE, data_home, out_name, cap);
    }
    scratch_end(scratch);
    return ok;
}

b32 os_query_default_app_name(const char *target, char *out_name, isize out_cap) {
    char mime[BASE_MIME_KEY_CAP];
    char alt[BASE_MIME_KEY_CAP];
    if (!base_mime_type_for_target(target, mime, (isize)sizeof(mime), alt, (isize)sizeof(alt))) {
        if (out_name && out_cap > 0) out_name[0] = 0;
        return 0;
    }
    return base_mime_cache_query(&g_linux_mime_cache, mime, alt[0] ? alt : 0,
                                 linux_mime_resolve_uncached, out_name, out_cap);
}
