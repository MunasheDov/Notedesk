#pragma once

/*
 * app/note_codec_types.h — Shared Export Buffer & Format Codec Types (Pure C11).
 *
 * Lightweight type-only header shared by app/note_export.h, app/note_codec.h,
 * and app/note_sqlite_view.h so UI/codec translation units compile independently.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

#ifdef _WIN32
#define NOTE_EXP_SEP "\\"
#else
#define NOTE_EXP_SEP "/"
#endif

enum {
    NOTE_EXP_BUF_INIT_CAP = 4096,
    NOTE_EXP_FMT_TMP_CAP  = 256,
};

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    b32   oom;
} NoteExpBuf;

static inline b32 note_exp_buf_grow(NoteExpBuf *b, isize extra) {
    if (b->oom || extra < 0) return 0;
    if (b->len + extra <= b->cap) return 1;
    isize ncap = b->cap > 0 ? b->cap : NOTE_EXP_BUF_INIT_CAP;
    while (ncap < b->len + extra) {
        if (ncap > ISIZE_MAX / 2) {
            b->oom = 1;
            return 0;
        }
        ncap *= 2;
    }
    u8 *p = (u8 *)os_mem_realloc(b->data, (usize)ncap);
    if (!p) {
        b->oom = 1;
        return 0;
    }
    b->data = p;
    b->cap = ncap;
    return 1;
}

static inline void note_exp_buf_put(NoteExpBuf *b, const void *src, isize n) {
    if (!b || !src || n <= 0 || !note_exp_buf_grow(b, n)) return;
    mem_copy(b->data + b->len, src, (usize)n);
    b->len += n;
}

static inline void note_exp_buf_cstr(NoteExpBuf *b, const char *s) {
    if (s) note_exp_buf_put(b, s, cstr_len(s));
}

static inline void note_exp_buf_char(NoteExpBuf *b, u8 c) {
    if (!b || !note_exp_buf_grow(b, 1)) return;
    b->data[b->len++] = c;
}

static inline void note_exp_buf_fmt(NoteExpBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static inline void note_exp_buf_fmt(NoteExpBuf *b, const char *fmt, ...) {
    char tmp[NOTE_EXP_FMT_TMP_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    if (sb.len > 0) note_exp_buf_put(b, tmp, sb.len);
}

static inline void note_exp_buf_free(NoteExpBuf *b) {
    if (b && b->data) os_mem_free(b->data);
    if (b) mem_zero(b, sizeof(*b));
}

static inline b32 note_exp_buf_finish(NoteExpBuf *b, u8 **out_bytes, isize *out_len) {
    if (!b || b->oom) {
        note_exp_buf_free(b);
        return 0;
    }
    *out_bytes = b->data;
    *out_len = b->len;
    return 1;
}

enum {
    CODEC_F_READ        = 1u << 0,
    CODEC_F_WRITE       = 1u << 1,
    CODEC_F_EXPORT      = 1u << 2,
    CODEC_F_LOSSY_WARN  = 1u << 3,
    CODEC_F_STREAM_MMAP = 1u << 4,
    CODEC_F_CONTAINER   = 1u << 5,
    CODEC_F_OPEN_WITH   = 1u << 6,
};

enum {
    CODEC_ASSET_INIT_CAP       = 8,
    CODEC_ASSET_MAX_COUNT      = 512,
    CODEC_ASSET_MAX_ITEM_BYTES = 32 * 1024 * 1024,
    CODEC_ASSET_MAX_TOTAL      = 128 * 1024 * 1024,
    CODEC_PROBE_HEAD_BYTES     = 1024,
    CODEC_RTF_MAX_IMPORT_BYTES = 32 * 1024 * 1024,
    CODEC_PREVIEW_MAX_READ     = 256 * 1024,
    CODEC_PREVIEW_MAX_LINES    = 9,
    CODEC_PREVIEW_LINE_BYTES   = 60,
    CODEC_BADGE_CAP            = 16,
    CODEC_MAX_IMPORT_COMMENTS  = 64,
    CODEC_RTF_MAGIC_LEN        = 5,
};

typedef struct {
    i64  line;
    i32  col_start;
    i32  col_end;
    char author[NOTE_OVL_AUTHOR_CAP];
    char text[NOTE_OVL_LABEL_CAP];
} NoteCodecComment;

typedef struct {
    char badge[CODEC_BADGE_CAP];
    char preview[NOTE_PREVIEW_BUF_CAP];
    i64  line_count;
    b32  line_approx;
    b32  is_binary;
} NoteCodecMeta;

typedef struct {
    Arena            *scratch;
    const char       *path;
    Str               raw_bytes;
    NoteDoc          *doc;
    NoteAssetStore  **assets;
    NoteSheetBook   **sheets;
    NoteCodecComment *comments;
    i32               comment_count;
    i32               comment_cap;
    SynLang           out_lang;
    NoteViewId        out_view;
    b32               out_paper_a4;
    f32               out_margin_l_in;
    f32               out_margin_r_in;
    char             *err;
    isize             err_cap;
} NoteCodecImportCtx;

typedef struct {
    Arena                *scratch;
    const NoteDoc        *doc;
    const NoteAssetStore *assets;
    const NoteSheetBook  *sheets;
    const NoteCodecComment *comments;
    i32                   comment_count;
    Str                   title;
    b32                   paper_a4;
    f32                   margin_l_in;
    f32                   margin_r_in;
    u8                  **out_bytes;
    isize                *out_len;
    char                 *err;
    isize                 err_cap;
} NoteCodecExportCtx;

typedef struct NoteFormatCodec NoteFormatCodec;
struct NoteFormatCodec {
    NoteCodecId  id;
    const char  *name;
    const char  *short_name;
    const char  *default_ext;
    const char  *exts;
    const u8    *magic;
    i32          magic_len;
    u32          flags;
    NoteViewId   default_view;
    i64          max_import_bytes;
    b32        (*probe)(const char *path, Str head_bytes);
    b32        (*probe_meta)(const char *path, Str head_bytes, NoteCodecMeta *out_meta);
    b32        (*import_doc)(NoteCodecImportCtx *ctx);
    b32        (*export_doc)(const NoteCodecExportCtx *ctx);
};

b32 note_codec_register(const NoteFormatCodec *c);
b32 note_export_build_path(const NoteApp *app, const NoteTab *tab, const char *ext,
                           char *out_path, isize out_cap);

typedef struct {
    OS_FileMap fm;
    u8        *heap_buf;
    Str        bytes;
} NoteCodecFileView;

static inline b32 note_codec_read_bounded_preview_file(const char *path, isize max_mmap_bytes,
                                                       isize max_read_bytes, NoteCodecFileView *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!path || !path[0]) return 0;
    if (os_fs_mmap_ro(path, &out->fm)) {
        if (out->fm.size <= 0 || out->fm.size > (i64)max_mmap_bytes) {
            os_fs_munmap(&out->fm);
            return 0;
        }
        out->bytes = str_make(out->fm.data, (isize)out->fm.size);
        return (out->bytes.data != 0 && out->bytes.len > 0) ? 1 : 0;
    }
    isize len = 0;
    if (os_fs_read_file(path, max_read_bytes, &out->heap_buf, &len) && out->heap_buf && len > 0) {
        out->bytes = str_make(out->heap_buf, len);
        return 1;
    }
    os_mem_free(out->heap_buf);
    out->heap_buf = 0;
    return 0;
}

static inline void note_codec_close_preview_file(NoteCodecFileView *v) {
    if (!v) return;
    if (v->fm.mapped || v->fm.data) os_fs_munmap(&v->fm);
    os_mem_free(v->heap_buf);
    mem_zero(v, sizeof(*v));
}

static inline const char *note_export_basename(const char *path) {
    if (!path) return "";
    const char *last = path;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') last = p + 1;
    }
    return last;
}

static inline void note_export_sanitize_stem(const char *title, char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    Str s = str_trim(str_from_cstr(title));
    if (s.len > 0) {
        const char *dot = 0;
        for (isize i = 0; i < s.len; ++i) {
            if (s.data[i] == '.') dot = (const char *)(s.data + i);
        }
        if (dot && dot > (const char *)s.data) {
            s.len = (isize)(dot - (const char *)s.data);
        }
    }
    StrBuf sb = sb_from_buf(out, cap);
    for (isize i = 0; i < s.len; ++i) {
        u8 c = s.data[i];
        if (c < (u8)ASCII_SPACE || c == (u8)ASCII_DEL ||
            c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            sb_char(&sb, '_');
        } else {
            sb_char(&sb, (char)c);
        }
    }
    while (sb.len > 0 && (sb.buf[sb.len - 1] == ' ' || sb.buf[sb.len - 1] == '.')) {
        sb.len--;
        sb.buf[sb.len] = 0;
    }
    if (sb.len == 0) cstr_copy_cstr(out, cap, "untitled");
}
