#pragma once

/*
 * app/note_print.h — Pure-C11 Document Printing via Built-In PDF 1.4 Exporter.
 *
 * Generates <cache_dir>/notedesk_print.pdf using app/note_export_pdf.h
 * (note_export_write_pdf), writes it atomically, and dispatches to os_print_document().
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"
#include "app/note_format.h"
#include "app/note_prose_ir.h"

#ifndef NOTE_EXPORT_COMMON_READY
#define NOTE_EXPORT_COMMON_READY 1

enum {
    PRINT_FMT_TMP_CAP = 256,
};

typedef FmtBuf NoteExpBuf;

static void note_exp_buf_put(NoteExpBuf *b, const void *src, isize n) { fmt_buf_put(b, src, n); }
static void note_exp_buf_cstr(NoteExpBuf *b, const char *s) { fmt_buf_cstr(b, s); }
static void note_exp_buf_char(NoteExpBuf *b, u8 c) { fmt_buf_ch(b, c); }
static void note_exp_buf_free(NoteExpBuf *b) { fmt_buf_free(b); }

static void note_exp_buf_fmt(NoteExpBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static void note_exp_buf_fmt(NoteExpBuf *b, const char *fmt, ...) {
    char tmp[PRINT_FMT_TMP_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    if (sb.len > 0) fmt_buf_put(b, tmp, sb.len);
}

static b32 note_exp_buf_finish(NoteExpBuf *b, u8 **out_bytes, isize *out_len) {
    if (!b || b->oom) {
        fmt_buf_free(b);
        return 0;
    }
    *out_bytes = b->data;
    *out_len = b->len;
    return 1;
}

#endif

#include "app/note_export_pdf.h"

void note_print_active_tab(NoteApp *app, f64 now_sec) {
    (void)now_sec;
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) {
        note_app_set_status(app, "Nothing printable in the active tab");
        return;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    char *cache_dir = arena_push_raw(scratch.arena, char, PATH_CAP);
    char *pdf_path = arena_push_raw(scratch.arena, char, PATH_CAP);
    cache_dir[0] = 0;
    pdf_path[0] = 0;

    if (app->cache_dir[0]) cstr_copy_cstr(cache_dir, PATH_CAP, app->cache_dir);
    else os_get_app_dir(OS_DIR_CACHE, "NoteDesk", cache_dir, PATH_CAP);
    if (!cache_dir[0]) {
        note_app_set_status(app, "Could not open print dialog");
        scratch_end(scratch);
        return;
    }
    os_fs_mkdir_p(cache_dir);

#ifdef _WIN32
    const char *sep = "\\";
#else
    const char *sep = "/";
#endif
    cstr_fmt(pdf_path, PATH_CAP, "%s%snotedesk_print.pdf", cache_dir, sep);

    f32 ml = (tab->word_margin_l_in > 0.0f) ? tab->word_margin_l_in : 1.0f;
    f32 mr = (tab->word_margin_r_in > 0.0f) ? tab->word_margin_r_in : 1.0f;
    u8 *pdf_bytes = 0;
    isize pdf_len = 0;
    b32 built = note_export_write_pdf(&tab->doc, tab->word_paper_a4, ml, mr, &pdf_bytes, &pdf_len);
    if (!built || !pdf_bytes || pdf_len <= 0) {
        os_mem_free(pdf_bytes);
        note_app_set_status(app, "Could not open print dialog");
        scratch_end(scratch);
        return;
    }

    b32 wrote = os_fs_write_file_atomic(pdf_path, pdf_bytes, pdf_len);
    os_mem_free(pdf_bytes);
    if (!wrote) {
        note_app_set_status(app, "Could not open print dialog");
        scratch_end(scratch);
        return;
    }

    const char *title = tab->display_title[0] ? tab->display_title : "Untitled";
    const char *fpath = (!tab->is_scratch && tab->path[0]) ? tab->path : "";
    b32 ok = os_print_document(title, fpath, pdf_path);
    note_app_set_status(app, ok ? "Sent to printer" : "Could not open print dialog");
    scratch_end(scratch);
}
