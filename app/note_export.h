#pragma once

/*
 * app/note_export.h — Shared Export Buffer, Unified Codec Dispatch & Document Exporters
 *                     (PDF 1.4, RTF 1.5, HTML5 + Format Codec Registry).
 *
 * Defines the growable heap byte buffer NoteExpBuf, includes the shared Rich Markdown
 * pull iterator (app/note_prose_ir.h), exporters (PDF, RTF, HTML), and codec registry
 * (app/note_codec.h), then implements note_app_export_doc().
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"
#include "app/note_prose_ir.h"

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

static b32 note_exp_buf_grow(NoteExpBuf *b, isize extra) {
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

static void note_exp_buf_put(NoteExpBuf *b, const void *src, isize n) {
    if (!b || !src || n <= 0 || !note_exp_buf_grow(b, n)) return;
    mem_copy(b->data + b->len, src, (usize)n);
    b->len += n;
}

static void note_exp_buf_cstr(NoteExpBuf *b, const char *s) {
    if (s) note_exp_buf_put(b, s, cstr_len(s));
}

static void note_exp_buf_char(NoteExpBuf *b, u8 c) {
    if (!b || !note_exp_buf_grow(b, 1)) return;
    b->data[b->len++] = c;
}

static void note_exp_buf_fmt(NoteExpBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static void note_exp_buf_fmt(NoteExpBuf *b, const char *fmt, ...) {
    char tmp[NOTE_EXP_FMT_TMP_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    if (sb.len > 0) note_exp_buf_put(b, tmp, sb.len);
}

static void note_exp_buf_free(NoteExpBuf *b) {
    if (b && b->data) os_mem_free(b->data);
    if (b) mem_zero(b, sizeof(*b));
}

static b32 note_exp_buf_finish(NoteExpBuf *b, u8 **out_bytes, isize *out_len) {
    if (!b || b->oom) {
        note_exp_buf_free(b);
        return 0;
    }
    *out_bytes = b->data;
    *out_len = b->len;
    return 1;
}

#define NOTE_EXPORT_COMMON_READY 1

#include "app/note_export_pdf.h"
#include "app/note_export_rtf.h"
#include "app/note_export_html.h"
#include "app/note_codec.h"
#include "app/note_codec_docx.h"
#include "app/note_codec_odt.h"
#include "app/note_codec_xlsx.h"
#include "app/note_codec_doc.h"
#include "app/note_codec_epub.h"

static void note_codecs_register_extra(void) {
    note_codec_docx_register();
    note_codec_odt_register();
    note_codec_xlsx_register();
    note_codec_ods_register();
    note_codec_doc_register();
    note_codec_epub_register();
    note_codec_sqlite_register();
}

/* ---- Path Resolution & Unified Export Dispatch ---- */

static const char *note_export_basename(const char *path) {
    if (!path) return "";
    const char *last = path;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') last = p + 1;
    }
    return last;
}

static void note_export_sanitize_stem(const char *title, char *out, isize cap) {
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

static b32 note_export_build_path(const NoteApp *app, const NoteTab *tab, const char *ext,
                                  char *out_path, isize cap) {
    if (!app || !tab || !ext || !out_path || cap <= 0) return 0;
    out_path[0] = 0;
    if (!tab->is_scratch && tab->path[0]) {
        const char *p = tab->path;
        const char *last_sep = 0;
        const char *last_dot = 0;
        for (const char *q = p; *q; ++q) {
            if (*q == '/' || *q == '\\') {
                last_sep = q;
                last_dot = 0;
            } else if (*q == '.') {
                last_dot = q;
            }
        }
        isize stem_len = (last_dot && (!last_sep || last_dot > last_sep + 1))
                         ? (isize)(last_dot - p) : cstr_len(p);
        StrBuf sb = sb_from_buf(out_path, cap);
        sb_str(&sb, str_make(p, stem_len));
        sb_cstr(&sb, ext);
        return out_path[0] != 0;
    }

    char stem[NOTE_TITLE_CAP];
    note_export_sanitize_stem(tab->display_title, stem, (isize)sizeof(stem));
    if (app->scratch_dir[0]) {
        os_fs_mkdir_p(app->scratch_dir);
        cstr_fmt(out_path, cap, "%s%s%s%s", app->scratch_dir, NOTE_EXP_SEP, stem, ext);
    } else {
        cstr_fmt(out_path, cap, "%s%s", stem, ext);
    }
    return out_path[0] != 0;
}

static b32 note_app_export_via_codec(NoteApp *app, i32 tab_idx, NoteCodecId cid, f64 now_sec) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    const NoteFormatCodec *codec = note_codec_get(cid);
    if (!codec || (codec->flags & CODEC_F_EXPORT) == 0u || !codec->export_doc) return 0;

    NoteTab *tab = &app->tabs[tab_idx];
    const char *ext = codec->default_ext ? codec->default_ext : ".out";
    const char *fmt_name = codec->short_name ? codec->short_name : "Document";

    ArenaTemp scratch = scratch_begin(0, 0);
    char *out_path = arena_push(scratch.arena, char, PATH_CAP);
    if (!note_export_build_path(app, tab, ext, out_path, PATH_CAP)) {
        note_app_set_status_fmt(app, "Export %s failed: invalid output path", fmt_name);
        scratch_end(scratch);
        return 0;
    }

    if (tab->sheets) (void)note_sheet_book_sync_active(tab);

    u8 *bytes = 0;
    isize len = 0;
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    b32 built = note_codec_export_tab_bytes(app, codec, tab, scratch.arena, &bytes, &len, err, ERR_CAP);
    if (!built || !bytes || len <= 0) {
        os_mem_free(bytes);
        note_app_set_status_fmt(app, "Export %s failed%s%s", fmt_name,
                                err[0] ? ": " : "", err[0] ? err : "");
        scratch_end(scratch);
        return 0;
    }

    b32 wrote = os_fs_write_file_atomic(out_path, bytes, len);
    os_mem_free(bytes);
    if (!wrote) {
        note_app_set_status_fmt(app, "Export %s write failed: %s", fmt_name, out_path);
        scratch_end(scratch);
        return 0;
    }

    note_app_set_status_fmt(app, "Exported %s", out_path);
    char toast[NOTE_TITLE_CAP];
    cstr_fmt(toast, (isize)sizeof(toast), "Exported %s", note_export_basename(out_path));
    note_app_show_save_toast(app, tab_idx, toast, now_sec);
    scratch_end(scratch);
    return 1;
}

b32 note_app_export_doc(NoteApp *app, i32 tab_idx, NoteExportFmt fmt, f64 now_sec) {
    NoteCodecId cid = CODEC_ID_PDF;
    if (fmt == NOTE_EXPORT_RTF) cid = CODEC_ID_RTF;
    else if (fmt == NOTE_EXPORT_HTML) cid = CODEC_ID_HTML;
    else if (fmt == NOTE_EXPORT_DOCX) cid = CODEC_ID_DOCX;
    else if (fmt == NOTE_EXPORT_ODT) cid = CODEC_ID_ODT;
    else if (fmt != NOTE_EXPORT_PDF) return 0;
    return note_app_export_via_codec(app, tab_idx, cid, now_sec);
}
