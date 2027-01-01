#pragma once

/*
 * base/base_mime.h — Pure C11 Target Classification, MIME Extension Lookup & App-Name LRU Cache.
 * Shared by platform/os_linux_mime.h and platform/os_win32_mime.h.
 * Zero libc/POSIX headers, zero app-domain references, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base.h"

enum {
    BASE_MIME_CACHE_SLOTS = 32, BASE_MIME_KEY_CAP    = 96, BASE_MIME_NAME_CAP = 128,
    BASE_MIME_SCHEME_MIN  = 2,  BASE_MIME_SCHEME_MAX = 24, BASE_MIME_FILE_PFX = 7,
    BASE_MIME_EXT_MAX     = 16,
};
typedef u8 BaseMimeTargetKind;
enum { BASE_MIME_TARGET_NONE = 0, BASE_MIME_TARGET_SCHEME = 1, BASE_MIME_TARGET_EXT = 2 };

typedef struct { const char *ext, *mime; } BaseMimeExtEntry;
typedef b32 (*BaseMimeResolveFn)(const char *key, char *out_name, isize cap);
typedef struct { b32 used, found; u64 last_use; char key[BASE_MIME_KEY_CAP], name[BASE_MIME_NAME_CAP]; } BaseMimeCacheSlot;
typedef struct { BaseMimeCacheSlot slots[BASE_MIME_CACHE_SLOTS]; u64 clock; } BaseMimeAppCache;

static const BaseMimeExtEntry kBaseMimeExts[] = {
    { ".png", "image/png" }, { ".jpg", "image/jpeg" }, { ".jpeg", "image/jpeg" }, { ".webp", "image/webp" },
    { ".gif", "image/gif" }, { ".bmp", "image/bmp" }, { ".svg", "image/svg+xml" }, { ".ico", "image/x-icon" },
    { ".tif", "image/tiff" }, { ".tiff", "image/tiff" }, { ".avif", "image/avif" }, { ".pdf", "application/pdf" },
    { ".mp4", "video/mp4" }, { ".m4v", "video/mp4" }, { ".mkv", "video/x-matroska" }, { ".webm", "video/webm" },
    { ".avi", "video/x-msvideo" }, { ".mov", "video/quicktime" }, { ".mp3", "audio/mpeg" }, { ".wav", "audio/wav" },
    { ".flac", "audio/flac" }, { ".ogg", "audio/ogg" }, { ".oga", "audio/ogg" }, { ".opus", "audio/opus" },
    { ".m4a", "audio/mp4" }, { ".zip", "application/zip" }, { ".tar", "application/x-tar" }, { ".gz", "application/gzip" },
    { ".bz2", "application/x-bzip2" }, { ".xz", "application/x-xz" }, { ".7z", "application/x-7z-compressed" },
    { ".rar", "application/vnd.rar" }, { ".html", "text/html" }, { ".htm", "text/html" }, { ".txt", "text/plain" },
    { ".log", "text/plain" }, { ".md", "text/markdown" }, { ".csv", "text/csv" }, { ".json", "application/json" },
    { ".xml", "application/xml" }, { ".doc", "application/msword" },
    { ".docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document" },
    { ".xls", "application/vnd.ms-excel" },
    { ".xlsx", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet" },
    { ".ppt", "application/vnd.ms-powerpoint" },
    { ".pptx", "application/vnd.openxmlformats-officedocument.presentationml.presentation" },
    { ".odt", "application/vnd.oasis.opendocument.text" },
    { ".ods", "application/vnd.oasis.opendocument.spreadsheet" },
    { ".epub", "application/epub+zip" },
};

static b32 base_mime_extract_scheme(Str s, char *out, isize cap) {
    if (!s.data || s.len < BASE_MIME_SCHEME_MIN + 1 || !ascii_is_alpha(s.data[0])) return 0;
    isize i = 1;
    while (i < s.len && i <= BASE_MIME_SCHEME_MAX &&
           (ascii_is_alnum(s.data[i]) || s.data[i] == '+' || s.data[i] == '-' || s.data[i] == '.')) {
        i++;
    }
    if (i < BASE_MIME_SCHEME_MIN || i > BASE_MIME_SCHEME_MAX || i >= s.len || s.data[i] != ':') return 0;
    if (!out || i + 1 >= cap) return 0;
    for (isize k = 0; k < i; ++k) out[k] = (char)ascii_lower(s.data[k]);
    out[i] = 0;
    return 1;
}

static b32 base_mime_extract_ext(Str s, char *out, isize cap) {
    if (!s.data || s.len <= 0 || !out || cap <= 2) return 0;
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
    if (ext.len <= 1 || ext.len > BASE_MIME_EXT_MAX || ext.len + 1 >= cap) return 0;
    for (isize i = 0; i < ext.len; ++i) out[i] = (char)ascii_lower(ext.data[i]);
    out[ext.len] = 0;
    return 1;
}

static BaseMimeTargetKind base_mime_classify_target(const char *target, char *out_tok, isize cap) {
    if (out_tok && cap > 0) out_tok[0] = 0;
    if (!target || !target[0] || !out_tok || cap <= 2) return BASE_MIME_TARGET_NONE;
    Str s = str_trim(str_from_cstr(target));
    if (s.len <= 0) return BASE_MIME_TARGET_NONE;
    char scheme[BASE_MIME_SCHEME_MAX + 2];
    if (base_mime_extract_scheme(s, scheme, (isize)sizeof(scheme))) {
        if (cstr_eq(scheme, "file") && s.len > BASE_MIME_FILE_PFX &&
            str_starts_with_nocase(s, STR("file://"))) {
            s = str_slice(s, BASE_MIME_FILE_PFX, s.len);
        } else {
            if (cstr_len(scheme) + 1 >= cap) return BASE_MIME_TARGET_NONE;
            cstr_copy_cstr(out_tok, cap, scheme);
            return BASE_MIME_TARGET_SCHEME;
        }
    }
    return base_mime_extract_ext(s, out_tok, cap) ? BASE_MIME_TARGET_EXT : BASE_MIME_TARGET_NONE;
}

static const char *base_mime_type_for_ext(Str ext) {
    if (!ext.data || ext.len <= 1) return 0;
    for (isize i = 0; i < countof(kBaseMimeExts); ++i) {
        if (str_eq_nocase(ext, str_from_cstr(kBaseMimeExts[i].ext))) return kBaseMimeExts[i].mime;
    }
    return 0;
}

static b32 base_mime_type_for_target(const char *target, char *out_mime, isize mime_cap,
                                     char *out_alt, isize alt_cap) {
    if (out_mime && mime_cap > 0) out_mime[0] = 0;
    if (out_alt && alt_cap > 0) out_alt[0] = 0;
    if (!target || !target[0] || !out_mime || mime_cap <= 1) return 0;
    char tok[BASE_MIME_SCHEME_MAX + 2];
    BaseMimeTargetKind kind = base_mime_classify_target(target, tok, (isize)sizeof(tok));
    if (kind == BASE_MIME_TARGET_SCHEME) {
        cstr_fmt(out_mime, mime_cap, "x-scheme-handler/%s", tok);
        if (out_alt && alt_cap > 1 && cstr_eq(tok, "https")) {
            cstr_copy_cstr(out_alt, alt_cap, "x-scheme-handler/http");
        }
        return out_mime[0] != 0;
    }
    if (kind == BASE_MIME_TARGET_EXT) {
        const char *mime = base_mime_type_for_ext(str_from_cstr(tok));
        if (mime) {
            cstr_copy_cstr(out_mime, mime_cap, mime);
            return 1;
        }
    }
    return 0;
}

static b32 base_mime_cache_query(BaseMimeAppCache *cache, const char *key, const char *alt_key,
                                 BaseMimeResolveFn resolve_fn, char *out_name, isize out_cap) {
    if (!out_name || out_cap <= 1) return 0;
    out_name[0] = 0;
    if (!cache || !key || !key[0] || !resolve_fn) return 0;
    BaseMimeCacheSlot *empty = 0;
    BaseMimeCacheSlot *oldest = 0;
    for (i32 i = 0; i < BASE_MIME_CACHE_SLOTS; ++i) {
        BaseMimeCacheSlot *s = &cache->slots[i];
        if (!s->used) {
            if (!empty) empty = s;
            continue;
        }
        if (cstr_eq(s->key, key)) {
            s->last_use = ++cache->clock;
            if (s->found && s->name[0]) {
                cstr_copy_cstr(out_name, out_cap, s->name);
                return 1;
            }
            return 0;
        }
        if (!oldest || s->last_use < oldest->last_use) oldest = s;
    }
    char found_name[BASE_MIME_NAME_CAP];
    found_name[0] = 0;
    b32 ok = resolve_fn(key, found_name, (isize)sizeof(found_name));
    if (!ok && alt_key && alt_key[0]) ok = resolve_fn(alt_key, found_name, (isize)sizeof(found_name));
    BaseMimeCacheSlot *dst = empty ? empty : oldest;
    if (dst) {
        mem_zero(dst, sizeof(*dst));
        dst->used = 1;
        dst->found = ok ? 1 : 0;
        dst->last_use = ++cache->clock;
        cstr_copy_cstr(dst->key, (isize)sizeof(dst->key), key);
        if (ok) cstr_copy_cstr(dst->name, (isize)sizeof(dst->name), found_name);
    }
    if (ok && found_name[0]) {
        cstr_copy_cstr(out_name, out_cap, found_name);
        return 1;
    }
    return 0;
}
