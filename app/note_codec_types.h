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

/* ---- Shared Non-ZIP/XML Codec Helpers ---- */

enum {
    CODEC_CP1252_LO   = 0x80u,
    CODEC_CP1252_HI   = 0x9Fu,
    CODEC_CP1252_CNT  = 32,
    CODEC_IMG_PNG_LEN = 4,
    CODEC_IMG_JPG_LEN = 3,
    CODEC_IMG_GIF_LEN = 4,
    CODEC_IMG_PNG_B0  = 0x89u,
    CODEC_IMG_JPG_B0  = 0xFFu,
    CODEC_IMG_JPG_B1  = 0xD8u,
    CODEC_IMG_JPG_B2  = 0xFFu,
};

static const u16 kNoteCodecCp1252[CODEC_CP1252_CNT] = {
    0x20ACu, 0xFFFDu, 0x201Au, 0x0192u, 0x201Eu, 0x2026u, 0x2020u, 0x2021u,
    0x02C6u, 0x2030u, 0x0160u, 0x2039u, 0x0152u, 0xFFFDu, 0x017Du, 0xFFFDu,
    0xFFFDu, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2013u, 0x2014u,
    0x02DCu, 0x2122u, 0x0161u, 0x203Au, 0x0153u, 0xFFFDu, 0x017Eu, 0x0178u,
};

static inline u32 note_codec_cp1252_to_cp(u8 b) {
    if (b >= (u8)CODEC_CP1252_LO && b <= (u8)CODEC_CP1252_HI) {
        return (u32)kNoteCodecCp1252[b - (u8)CODEC_CP1252_LO];
    }
    return (u32)b;
}

static inline Str note_codec_guess_img_mime(Str path, Str bytes) {
    static const char *const kExts[] = { ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp", ".svg" };
    static const char *const kMimes[] = {
        "image/png", "image/jpeg", "image/jpeg", "image/gif", "image/bmp", "image/webp", "image/svg+xml",
    };
    for (isize i = 0; i < countof(kExts); ++i) {
        if (str_ends_with_nocase(path, str_from_cstr(kExts[i]))) return str_from_cstr(kMimes[i]);
    }
    if (bytes.len >= CODEC_IMG_PNG_LEN && bytes.data[0] == (u8)CODEC_IMG_PNG_B0 &&
        bytes.data[1] == 'P' && bytes.data[2] == 'N' && bytes.data[CODEC_IMG_JPG_LEN] == 'G') {
        return STR("image/png");
    }
    if (bytes.len >= CODEC_IMG_JPG_LEN && bytes.data[0] == (u8)CODEC_IMG_JPG_B0 &&
        bytes.data[1] == (u8)CODEC_IMG_JPG_B1 && bytes.data[2] == (u8)CODEC_IMG_JPG_B2) {
        return STR("image/jpeg");
    }
    if (bytes.len >= CODEC_IMG_GIF_LEN && mem_eq(bytes.data, "GIF8", (usize)CODEC_IMG_GIF_LEN)) {
        return STR("image/gif");
    }
    return STR("application/octet-stream");
}

static inline b32 note_codec_finish_md_import(NoteCodecImportCtx *ctx, Str md, NoteViewId view) {
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang        = SYN_LANG_MARKDOWN;
    ctx->out_view        = view;
    ctx->out_paper_a4    = 0;
    ctx->out_margin_l_in = 1.0f;
    ctx->out_margin_r_in = 1.0f;
    return 1;
}

typedef b32 (*NoteCodecExtractPreviewFn)(Arena *scratch, const char *path, Str raw,
                                         isize max_out, Str *out_md, b32 *out_capped);

void note_codec_format_preview_from_str(Str badge, Str md, NoteCodecMeta *out_meta, b32 approx);

static inline b32 note_codec_probe_meta_run(const char *path, isize max_mmap, isize max_read,
                                            isize min_bytes, isize max_out, Str badge,
                                            NoteCodecExtractPreviewFn fn, NoteCodecMeta *out_meta) {
    if (!path || !out_meta || !fn) return 0;
    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, max_mmap, max_read, &fv)) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    Str md = STR_EMPTY;
    b32 capped = 0;
    b32 ok = (fv.bytes.len >= min_bytes) ? fn(scratch.arena, path, fv.bytes, max_out, &md, &capped) : 0;
    if (ok) note_codec_format_preview_from_str(badge, md, out_meta, capped);
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}
