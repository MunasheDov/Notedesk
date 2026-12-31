#pragma once

/*
 * app/note_export.h — Shared Export Primitives & Unified Document Export Dispatch
 *                     (PDF 1.4, RTF 1.5, HTML5 + RTF-to-Markdown Importer).
 *
 * Defines the growable heap byte buffer and Markdown block/table parsers shared by
 * app/note_export_pdf.h, app/note_export_rtf.h, and app/note_export_html.h, then
 * implements note_app_export_doc().
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

#ifdef _WIN32
#define NOTE_EXP_SEP "\\"
#else
#define NOTE_EXP_SEP "/"
#endif

enum {
    NOTE_EXP_BUF_INIT_CAP  = 4096,
    NOTE_EXP_FMT_TMP_CAP   = 256,
    NOTE_EXP_MAX_HEAD_LVL  = 6,
    NOTE_EXP_TBL_MAX_COLS  = 16,
    NOTE_EXP_TBL_MAX_ROWS  = 256,
    NOTE_EXP_HR_MIN_MARKS  = 3,
    NOTE_EXP_FENCE_MIN     = 3,
    NOTE_EXP_U_TAG_LEN     = 3,
    NOTE_EXP_U_CLOSE_LEN   = 4,
    NOTE_EXP_CHK_PREFIX    = 4,
    NOTE_EXP_AL_LEFT       = 0,
    NOTE_EXP_AL_CENTER     = 1,
    NOTE_EXP_AL_RIGHT      = 2,
    NOTE_EXP_AL_JUSTIFY    = 3,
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

/* ---- Shared Markdown Block & Table Helpers ---- */

static isize note_exp_find_delim(Str s, isize from, Str d) {
    for (isize i = from; i + d.len <= s.len; ++i) {
        if (mem_eq(s.data + i, d.data, (usize)d.len)) return i;
    }
    return IDX_NONE;
}

static b32 note_exp_is_pagebreak(Str line) {
    Str t = str_trim(line);
    return str_eq_nocase(t, STR("<!-- pagebreak -->")) ||
           str_eq_nocase(t, STR("<!-- page-break -->"));
}

static b32 note_exp_parse_align(Str line, i32 *out_al, Str *out_rest) {
    Str t = str_trim(line);
    if (!str_starts_with_nocase(t, STR("<!-- align:"))) return 0;
    isize cl = str_find(t, STR("-->"));
    if (cl < 0) return 0;
    Str k = str_trim(str_slice(t, (isize)sizeof("<!-- align:") - 1, cl));
    i32 al = NOTE_EXP_AL_LEFT;
    if (str_eq_nocase(k, STR("center"))) al = NOTE_EXP_AL_CENTER;
    else if (str_eq_nocase(k, STR("right"))) al = NOTE_EXP_AL_RIGHT;
    else if (str_eq_nocase(k, STR("justify"))) al = NOTE_EXP_AL_JUSTIFY;
    else if (str_eq_nocase(k, STR("left"))) al = NOTE_EXP_AL_LEFT;
    else return 0;
    if (out_al) *out_al = al;
    if (out_rest) *out_rest = str_trim(str_slice(t, cl + NOTE_EXP_HR_MIN_MARKS, t.len));
    return 1;
}

static b32 note_exp_is_hr(Str line) {
    Str t = str_trim(line);
    if (t.len < NOTE_EXP_HR_MIN_MARKS) return 0;
    u8 ch = t.data[0];
    if (ch != '-' && ch != '*' && ch != '_') return 0;
    i32 cnt = 0;
    for (isize i = 0; i < t.len; ++i) {
        if (t.data[i] == ch) cnt++;
        else if (t.data[i] != ' ' && t.data[i] != '\t') return 0;
    }
    return cnt >= NOTE_EXP_HR_MIN_MARKS;
}

static b32 note_exp_is_fence(Str line, u8 *out_ch, Str *out_lang) {
    Str t = str_trim(line);
    if (t.len < NOTE_EXP_FENCE_MIN) return 0;
    u8 c = t.data[0];
    if ((c == '`' || c == '~') && t.data[1] == c && t.data[2] == c) {
        if (out_ch) *out_ch = c;
        if (out_lang) {
            isize p = NOTE_EXP_FENCE_MIN;
            while (p < t.len && t.data[p] == c) p++;
            *out_lang = str_trim(str_slice(t, p, t.len));
        }
        return 1;
    }
    return 0;
}

static i32 note_exp_heading_level(Str line, Str *out_text) {
    isize i = 0;
    while (i < line.len && line.data[i] == '#' && i < NOTE_EXP_MAX_HEAD_LVL) i++;
    if (i > 0 && i < line.len && line.data[i] == ' ') {
        if (out_text) *out_text = str_trim(str_slice(line, i + 1, line.len));
        return (i32)i;
    }
    return 0;
}

static b32 note_exp_is_checkbox(Str body, b32 *out_checked, Str *out_text) {
    if (body.len >= NOTE_EXP_CHK_PREFIX && body.data[0] == '[' &&
        body.data[2] == ']' && body.data[NOTE_EXP_HR_MIN_MARKS] == ' ' &&
        (body.data[1] == ' ' || body.data[1] == 'x' || body.data[1] == 'X')) {
        if (out_checked) *out_checked = (body.data[1] != ' ');
        if (out_text) *out_text = str_slice(body, NOTE_EXP_CHK_PREFIX, body.len);
        return 1;
    }
    return 0;
}

static i32 note_exp_split_tbl(Str line, Str cells[NOTE_EXP_TBL_MAX_COLS]) {
    Str t = str_trim(line);
    if (t.len == 0 || str_find(t, STR("|")) < 0) return 0;
    isize s = (t.data[0] == '|') ? 1 : 0;
    isize e = (t.len > s && t.data[t.len - 1] == '|') ? t.len - 1 : t.len;
    i32 cols = 0;
    for (isize i = s; i <= e && cols < NOTE_EXP_TBL_MAX_COLS; ) {
        isize nxt = i;
        while (nxt < e && t.data[nxt] != '|') nxt++;
        cells[cols++] = str_trim(str_slice(t, i, nxt));
        if (nxt >= e) break;
        i = nxt + 1;
    }
    return cols;
}

static b32 note_exp_is_tbl_sep(Str line, i32 *out_cols, i32 aligns[NOTE_EXP_TBL_MAX_COLS]) {
    Str cells[NOTE_EXP_TBL_MAX_COLS];
    i32 cols = note_exp_split_tbl(line, cells);
    if (cols <= 0) return 0;
    for (i32 c = 0; c < cols; ++c) {
        Str cell = cells[c];
        if (cell.len == 0) return 0;
        b32 lc = (cell.data[0] == ':');
        b32 rc = (cell.data[cell.len - 1] == ':');
        i32 ds = 0;
        for (isize k = lc ? 1 : 0; k < (rc ? cell.len - 1 : cell.len); ++k) {
            if (cell.data[k] != '-') return 0;
            ds++;
        }
        if (ds < 1) return 0;
        aligns[c] = (lc && rc) ? NOTE_EXP_AL_CENTER
                               : (rc ? NOTE_EXP_AL_RIGHT : NOTE_EXP_AL_LEFT);
    }
    if (out_cols) *out_cols = cols;
    return 1;
}

static b32 note_exp_is_num_list(Str trimmed, isize *out_dot_pos) {
    isize dp = 0;
    while (dp < trimmed.len && ascii_is_digit(trimmed.data[dp]) && dp < NOTE_EXP_MAX_HEAD_LVL) dp++;
    if (dp > 0 && dp + 1 < trimmed.len && trimmed.data[dp] == '.' && trimmed.data[dp + 1] == ' ') {
        if (out_dot_pos) *out_dot_pos = dp;
        return 1;
    }
    return 0;
}

#define NOTE_EXPORT_COMMON_READY 1

#include "app/note_export_pdf.h"
#include "app/note_export_rtf.h"
#include "app/note_export_html.h"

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

b32 note_app_export_doc(NoteApp *app, i32 tab_idx, NoteExportFmt fmt, f64 now_sec) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[tab_idx];

    const char *ext = ".pdf";
    const char *fmt_name = "PDF";
    if (fmt == NOTE_EXPORT_RTF) {
        ext = ".rtf";
        fmt_name = "RTF";
    } else if (fmt == NOTE_EXPORT_HTML) {
        ext = ".html";
        fmt_name = "HTML";
    } else if (fmt != NOTE_EXPORT_PDF) {
        return 0;
    }

    char out_path[PATH_CAP];
    if (!note_export_build_path(app, tab, ext, out_path, (isize)sizeof(out_path))) {
        note_app_set_status_fmt(app, "Export %s failed: invalid output path", fmt_name);
        return 0;
    }

    b32 paper_a4 = tab->word_paper_a4;
    f32 margin_l = (tab->word_margin_l_in > 0.0f) ? tab->word_margin_l_in : 1.0f;
    f32 margin_r = (tab->word_margin_r_in > 0.0f) ? tab->word_margin_r_in : 1.0f;
    Str title = tab->display_title[0] ? str_from_cstr(tab->display_title) : STR("Untitled");

    u8 *bytes = 0;
    isize len = 0;
    b32 built = 0;
    if (fmt == NOTE_EXPORT_PDF) {
        built = note_export_write_pdf(&tab->doc, paper_a4, margin_l, margin_r, &bytes, &len);
    } else if (fmt == NOTE_EXPORT_RTF) {
        built = note_export_write_rtf(&tab->doc, paper_a4, margin_l, margin_r, &bytes, &len);
    } else {
        built = note_export_write_html(&tab->doc, title, paper_a4, &bytes, &len);
    }

    if (!built || !bytes || len <= 0) {
        os_mem_free(bytes);
        note_app_set_status_fmt(app, "Export %s failed", fmt_name);
        return 0;
    }

    b32 wrote = os_fs_write_file_atomic(out_path, bytes, len);
    os_mem_free(bytes);
    if (!wrote) {
        note_app_set_status_fmt(app, "Export %s write failed: %s", fmt_name, out_path);
        return 0;
    }

    note_app_set_status_fmt(app, "Exported %s", out_path);
    char toast[NOTE_TITLE_CAP];
    cstr_fmt(toast, (isize)sizeof(toast), "Exported %s", note_export_basename(out_path));
    note_app_show_save_toast(app, tab_idx, toast, now_sec);
    return 1;
}
