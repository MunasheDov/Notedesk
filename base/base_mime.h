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

static const char kBaseMimeExtPairs[] =
    ".png\0image/png\0.jpg\0image/jpeg\0.jpeg\0image/jpeg\0.webp\0image/webp\0"
    ".gif\0image/gif\0.bmp\0image/bmp\0.svg\0image/svg+xml\0.ico\0image/x-icon\0"
    ".tif\0image/tiff\0.tiff\0image/tiff\0.avif\0image/avif\0.pdf\0application/pdf\0"
    ".mp4\0video/mp4\0.m4v\0video/mp4\0.mkv\0video/x-matroska\0.webm\0video/webm\0"
    ".avi\0video/x-msvideo\0.mov\0video/quicktime\0.mp3\0audio/mpeg\0.wav\0audio/wav\0"
    ".flac\0audio/flac\0.ogg\0audio/ogg\0.oga\0audio/ogg\0.opus\0audio/opus\0"
    ".m4a\0audio/mp4\0.zip\0application/zip\0.tar\0application/x-tar\0.gz\0application/gzip\0"
    ".bz2\0application/x-bzip2\0.xz\0application/x-xz\0.7z\0application/x-7z-compressed\0"
    ".rar\0application/vnd.rar\0.html\0text/html\0.htm\0text/html\0.txt\0text/plain\0"
    ".log\0text/plain\0.md\0text/markdown\0.csv\0text/csv\0.json\0application/json\0"
    ".xml\0application/xml\0.doc\0application/msword\0"
    ".docx\0application/vnd.openxmlformats-officedocument.wordprocessingml.document\0"
    ".xls\0application/vnd.ms-excel\0"
    ".xlsx\0application/vnd.openxmlformats-officedocument.spreadsheetml.sheet\0"
    ".ppt\0application/vnd.ms-powerpoint\0"
    ".pptx\0application/vnd.openxmlformats-officedocument.presentationml.presentation\0"
    ".odt\0application/vnd.oasis.opendocument.text\0"
    ".ods\0application/vnd.oasis.opendocument.spreadsheet\0"
    ".epub\0application/epub+zip\0";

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
    const char *p = kBaseMimeExtPairs;
    const char *end = kBaseMimeExtPairs + (sizeof(kBaseMimeExtPairs) - 1u);
    while (p < end && *p) {
        isize elen = cstr_len(p);
        const char *mime = p + elen + 1;
        if (mime >= end) break;
        isize mlen = cstr_len(mime);
        if (str_eq_nocase(ext, str_make((const u8 *)p, elen))) return mime;
        p = mime + mlen + 1;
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
