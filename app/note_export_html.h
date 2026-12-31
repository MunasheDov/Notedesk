#ifndef NOTE_EXPORT_HTML_H
#ifndef NOTE_EXPORT_COMMON_READY
#include "app/note_export.h"
#else
#define NOTE_EXPORT_HTML_H

/*
 * app/note_export_html.h — Pure-C11 Semantic HTML5 + Print-Ready CSS Exporter.
 *
 * Emits self-contained UTF-8 HTML5 with embedded typography and @media print @page rules
 * (US Letter or A4), properly escaping HTML entities and rendering headings, inline styles,
 * lists, checkboxes, blockquotes, fenced code blocks, GFM pipe tables, images, links,
 * alignment classes, horizontal rules, and page breaks.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    HTML_LIST_NONE = 0,
    HTML_LIST_UL   = 1,
    HTML_LIST_OL   = 2,
};

static void html_emit_escaped(NoteExpBuf *b, Str s) {
    for (isize i = 0; i < s.len; ++i) {
        u8 c = s.data[i];
        if (c == '&') note_exp_buf_cstr(b, "&amp;");
        else if (c == '<') note_exp_buf_cstr(b, "&lt;");
        else if (c == '>') note_exp_buf_cstr(b, "&gt;");
        else if (c == '"') note_exp_buf_cstr(b, "&quot;");
        else note_exp_buf_char(b, c);
    }
}

static void html_emit_inline(NoteExpBuf *b, Str line) {
    isize i = 0;
    while (i < line.len) {
        u8 c = line.data[i];
        if (c == '\\' && i + 1 < line.len) {
            html_emit_escaped(b, str_slice(line, i + 1, i + 2));
            i += 2;
            continue;
        }
        if (c == '`') {
            isize cl = note_exp_find_delim(line, i + 1, STR("`"));
            if (cl > i) {
                note_exp_buf_cstr(b, "<code>");
                html_emit_escaped(b, str_slice(line, i + 1, cl));
                note_exp_buf_cstr(b, "</code>");
                i = cl + 1;
                continue;
            }
        }
        if (c == '<' && str_starts_with_nocase(str_slice(line, i, line.len), STR("<u>"))) {
            isize cl = str_find_nocase_from(line, STR("</u>"), i + NOTE_EXP_U_TAG_LEN);
            if (cl > i) {
                note_exp_buf_cstr(b, "<u>");
                html_emit_inline(b, str_slice(line, i + NOTE_EXP_U_TAG_LEN, cl));
                note_exp_buf_cstr(b, "</u>");
                i = cl + NOTE_EXP_U_CLOSE_LEN;
                continue;
            }
        }
        if ((c == '*' || c == '_') && i + 2 < line.len &&
            line.data[i + 1] == c && line.data[i + 2] == c) {
            Str d = str_slice(line, i, i + NOTE_EXP_HR_MIN_MARKS);
            isize cl = note_exp_find_delim(line, i + NOTE_EXP_HR_MIN_MARKS, d);
            if (cl > i + NOTE_EXP_HR_MIN_MARKS) {
                note_exp_buf_cstr(b, "<strong><em>");
                html_emit_inline(b, str_slice(line, i + NOTE_EXP_HR_MIN_MARKS, cl));
                note_exp_buf_cstr(b, "</em></strong>");
                i = cl + NOTE_EXP_HR_MIN_MARKS;
                continue;
            }
        }
        if ((c == '*' || c == '_' || c == '~' || c == '=') &&
            i + 1 < line.len && line.data[i + 1] == c) {
            Str d = str_slice(line, i, i + 2);
            isize cl = note_exp_find_delim(line, i + 2, d);
            if (cl > i + 2) {
                const char *ot = (c == '~') ? "<del>" : ((c == '=') ? "<mark>" : "<strong>");
                const char *ct = (c == '~') ? "</del>" : ((c == '=') ? "</mark>" : "</strong>");
                note_exp_buf_cstr(b, ot);
                html_emit_inline(b, str_slice(line, i + 2, cl));
                note_exp_buf_cstr(b, ct);
                i = cl + 2;
                continue;
            }
        }
        if ((c == '*' || c == '_') && i + 1 < line.len && line.data[i + 1] != ' ') {
            isize cl = note_exp_find_delim(line, i + 1, str_slice(line, i, i + 1));
            if (cl > i + 1) {
                note_exp_buf_cstr(b, "<em>");
                html_emit_inline(b, str_slice(line, i + 1, cl));
                note_exp_buf_cstr(b, "</em>");
                i = cl + 1;
                continue;
            }
        }
        if (c == '!' && i + 1 < line.len && line.data[i + 1] == '[') {
            isize rb = note_exp_find_delim(line, i + 2, STR("]("));
            isize rp = (rb > i + 1) ? note_exp_find_delim(line, rb + 2, STR(")")) : IDX_NONE;
            if (rp > rb + 1) {
                note_exp_buf_cstr(b, "<img src=\"");
                html_emit_escaped(b, str_trim(str_slice(line, rb + 2, rp)));
                note_exp_buf_cstr(b, "\" alt=\"");
                html_emit_escaped(b, str_slice(line, i + 2, rb));
                note_exp_buf_cstr(b, "\">");
                i = rp + 1;
                continue;
            }
        }
        if (c == '[') {
            isize rb = note_exp_find_delim(line, i + 1, STR("]("));
            isize rp = (rb > i) ? note_exp_find_delim(line, rb + 2, STR(")")) : IDX_NONE;
            if (rp > rb + 1) {
                note_exp_buf_cstr(b, "<a href=\"");
                html_emit_escaped(b, str_trim(str_slice(line, rb + 2, rp)));
                note_exp_buf_cstr(b, "\">");
                html_emit_inline(b, str_slice(line, i + 1, rb));
                note_exp_buf_cstr(b, "</a>");
                i = rp + 1;
                continue;
            }
        }
        html_emit_escaped(b, str_slice(line, i, i + 1));
        i++;
    }
}

static const char *html_align_attr(i32 al) {
    if (al == NOTE_EXP_AL_CENTER) return " class=\"align-center\"";
    if (al == NOTE_EXP_AL_RIGHT) return " class=\"align-right\"";
    if (al == NOTE_EXP_AL_JUSTIFY) return " class=\"align-justify\"";
    return "";
}

static const char *html_td_style(i32 al) {
    if (al == NOTE_EXP_AL_CENTER) return " style=\"text-align:center\"";
    if (al == NOTE_EXP_AL_RIGHT) return " style=\"text-align:right\"";
    return "";
}

static void html_close_list(NoteExpBuf *b, i32 *list_kind) {
    if (*list_kind == HTML_LIST_UL) note_exp_buf_cstr(b, "</ul>\n");
    else if (*list_kind == HTML_LIST_OL) note_exp_buf_cstr(b, "</ol>\n");
    *list_kind = HTML_LIST_NONE;
}

static void html_emit_tbl_cells(NoteExpBuf *b, const char *tag, Str cells[NOTE_EXP_TBL_MAX_COLS],
                                i32 nc, i32 ncols, const i32 aligns[NOTE_EXP_TBL_MAX_COLS]) {
    for (i32 c = 0; c < ncols; ++c) {
        note_exp_buf_fmt(b, "<%s%s>", tag, html_td_style(aligns[c]));
        if (c < nc) html_emit_inline(b, cells[c]);
        note_exp_buf_fmt(b, "</%s>", tag);
    }
}

static b32 note_export_write_html(const NoteDoc *doc, Str title, b32 paper_a4,
                                  u8 **out_bytes, isize *out_len) {
    if (!doc || !out_bytes || !out_len) return 0;
    *out_bytes = 0;
    *out_len = 0;

    u8 *lbuf = (u8 *)os_mem_alloc((usize)NOTE_LINE_READ_CAP);
    u8 *nbuf = (u8 *)os_mem_alloc((usize)NOTE_LINE_READ_CAP);
    if (!lbuf || !nbuf) {
        os_mem_free(lbuf);
        os_mem_free(nbuf);
        return 0;
    }

    NoteExpBuf out = {0};
    note_exp_buf_cstr(&out,
                      "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
                      "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>");
    html_emit_escaped(&out, title.len > 0 ? title : STR("Untitled"));
    note_exp_buf_cstr(&out,
                      "</title>\n<style>\n"
                      ":root{color-scheme:light;}\n"
                      "body{font-family:system-ui,-apple-system,Segoe UI,Roboto,Helvetica,Arial,sans-serif;"
                      "line-height:1.6;color:#1b1f24;background:#fff;max-width:780px;margin:2rem auto;padding:0 1.25rem;}\n"
                      "h1,h2,h3,h4,h5,h6{line-height:1.25;margin:1.35em 0 0.5em;font-weight:700;}\n"
                      "h1,h2{padding-bottom:0.25em;border-bottom:1px solid #d8dee4;}\n"
                      "p{margin:0.65em 0;} hr{border:0;border-top:1px solid #d0d7de;margin:1.25em 0;}\n"
                      "code{font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:0.9em;"
                      "background:#f3f4f6;padding:0.15em 0.35em;border-radius:4px;}\n"
                      "pre{background:#f6f8fa;border:1px solid #e1e4e8;border-radius:6px;padding:0.85em 1em;overflow-x:auto;}\n"
                      "pre code{background:none;padding:0;}\n"
                      "blockquote{margin:0.8em 0;padding:0.25em 1em;color:#57606a;border-left:3px solid #afb8c1;}\n"
                      "table{border-collapse:collapse;width:100%;margin:1em 0;}\n"
                      "th,td{border:1px solid #d0d7de;padding:0.45em 0.7em;text-align:left;}\n"
                      "thead th{background:#f6f8fa;font-weight:600;}\n"
                      "mark{background:#fff3a0;padding:0.05em 0.2em;border-radius:2px;}\n"
                      "img{max-width:100%;height:auto;} ul,ol{padding-left:1.6em;}\n"
                      "li.task{list-style:none;margin-left:-1.2em;}\n"
                      ".align-center{text-align:center;} .align-right{text-align:right;} .align-justify{text-align:justify;}\n"
                      ".page-break{page-break-before:always;break-before:page;}\n"
                      "@media print{@page{size:");
    note_exp_buf_cstr(&out, paper_a4 ? "A4" : "letter");
    note_exp_buf_cstr(&out,
                      ";margin:1in;} body{max-width:none;margin:0;padding:0;} pre,blockquote,table{break-inside:avoid;}}\n"
                      "</style>\n</head>\n<body>\n<article class=\"doc\">\n");

    i64 total_lines = doc_total_lines(doc);
    b32 in_fence = 0;
    u8 fence_ch = 0;
    i32 list_kind = HTML_LIST_NONE;
    i32 pending_al = NOTE_EXP_AL_LEFT;

    for (i64 ln = 0; ln < total_lines && !out.oom; ++ln) {
        i64 llen = doc_read_line(doc, ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str line = str_make(lbuf, (isize)llen);

        if (in_fence) {
            u8 cch = 0;
            if (note_exp_is_fence(line, &cch, 0) && cch == fence_ch) {
                note_exp_buf_cstr(&out, "</code></pre>\n");
                in_fence = 0;
            } else {
                html_emit_escaped(&out, line);
                note_exp_buf_char(&out, '\n');
            }
            continue;
        }
        if (note_exp_is_pagebreak(line)) {
            html_close_list(&out, &list_kind);
            note_exp_buf_cstr(&out, "<div class=\"page-break\"></div>\n");
            pending_al = NOTE_EXP_AL_LEFT;
            continue;
        }
        Str after_al = STR_EMPTY;
        i32 pal = NOTE_EXP_AL_LEFT;
        if (note_exp_parse_align(line, &pal, &after_al)) {
            pending_al = pal;
            if (after_al.len == 0) continue;
            line = after_al;
        }
        Str trimmed = str_trim(line);
        if (trimmed.len == 0) {
            html_close_list(&out, &list_kind);
            continue;
        }
        Str flang = STR_EMPTY;
        if (note_exp_is_fence(line, &fence_ch, &flang)) {
            html_close_list(&out, &list_kind);
            if (flang.len > 0) {
                note_exp_buf_cstr(&out, "<pre><code class=\"language-");
                html_emit_escaped(&out, flang);
                note_exp_buf_cstr(&out, "\">");
            } else {
                note_exp_buf_cstr(&out, "<pre><code>");
            }
            in_fence = 1;
            continue;
        }
        if (note_exp_is_hr(line)) {
            html_close_list(&out, &list_kind);
            note_exp_buf_cstr(&out, "<hr>\n");
            continue;
        }

        Str htxt = STR_EMPTY;
        i32 hlvl = note_exp_heading_level(line, &htxt);
        if (hlvl > 0) {
            html_close_list(&out, &list_kind);
            note_exp_buf_fmt(&out, "<h%d%s>", hlvl, html_align_attr(pending_al));
            html_emit_inline(&out, htxt);
            note_exp_buf_fmt(&out, "</h%d>\n", hlvl);
            pending_al = NOTE_EXP_AL_LEFT;
            continue;
        }

        if (ln + 1 < total_lines && str_find(line, STR("|")) >= 0) {
            i64 nlen = doc_read_line(doc, ln + 1, nbuf, NOTE_LINE_READ_CAP, 0, 0);
            i32 ncols = 0;
            i32 aligns[NOTE_EXP_TBL_MAX_COLS];
            mem_zero(aligns, sizeof(aligns));
            if (note_exp_is_tbl_sep(str_make(nbuf, (isize)nlen), &ncols, aligns)) {
                html_close_list(&out, &list_kind);
                Str cells[NOTE_EXP_TBL_MAX_COLS];
                i32 nh = note_exp_split_tbl(line, cells);
                note_exp_buf_cstr(&out, "<table>\n<thead><tr>");
                html_emit_tbl_cells(&out, "th", cells, nh, ncols, aligns);
                note_exp_buf_cstr(&out, "</tr></thead>\n<tbody>\n");
                ln += 2;
                for (i32 r = 0; ln < total_lines && r < NOTE_EXP_TBL_MAX_ROWS && !out.oom; ++r, ++ln) {
                    i64 rlen = doc_read_line(doc, ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
                    i32 nc = note_exp_split_tbl(str_make(lbuf, (isize)rlen), cells);
                    if (nc == 0) {
                        ln--;
                        break;
                    }
                    note_exp_buf_cstr(&out, "<tr>");
                    html_emit_tbl_cells(&out, "td", cells, nc, ncols, aligns);
                    note_exp_buf_cstr(&out, "</tr>\n");
                }
                if (ln >= total_lines) ln = total_lines - 1;
                note_exp_buf_cstr(&out, "</tbody>\n</table>\n");
                pending_al = NOTE_EXP_AL_LEFT;
                continue;
            }
        }

        if (trimmed.data[0] == '>') {
            html_close_list(&out, &list_kind);
            Str qt = str_slice(trimmed, 1, trimmed.len);
            if (qt.len > 0 && qt.data[0] == ' ') qt = str_slice(qt, 1, qt.len);
            note_exp_buf_cstr(&out, "<blockquote><p>");
            html_emit_inline(&out, qt);
            note_exp_buf_cstr(&out, "</p></blockquote>\n");
            pending_al = NOTE_EXP_AL_LEFT;
            continue;
        }

        if ((trimmed.data[0] == '-' || trimmed.data[0] == '*' || trimmed.data[0] == '+') &&
            trimmed.len >= 2 && trimmed.data[1] == ' ') {
            if (list_kind != HTML_LIST_UL) {
                html_close_list(&out, &list_kind);
                note_exp_buf_cstr(&out, "<ul>\n");
                list_kind = HTML_LIST_UL;
            }
            Str body = str_slice(trimmed, 2, trimmed.len);
            b32 checked = 0;
            Str chk_txt = STR_EMPTY;
            if (note_exp_is_checkbox(body, &checked, &chk_txt)) {
                note_exp_buf_cstr(&out, checked
                                        ? "<li class=\"task\"><input type=\"checkbox\" checked disabled> "
                                        : "<li class=\"task\"><input type=\"checkbox\" disabled> ");
                body = chk_txt;
            } else {
                note_exp_buf_cstr(&out, "<li>");
            }
            html_emit_inline(&out, body);
            note_exp_buf_cstr(&out, "</li>\n");
            pending_al = NOTE_EXP_AL_LEFT;
            continue;
        }

        isize dp = 0;
        if (note_exp_is_num_list(trimmed, &dp)) {
            if (list_kind != HTML_LIST_OL) {
                html_close_list(&out, &list_kind);
                note_exp_buf_cstr(&out, "<ol>\n");
                list_kind = HTML_LIST_OL;
            }
            note_exp_buf_cstr(&out, "<li>");
            html_emit_inline(&out, str_slice(trimmed, dp + 2, trimmed.len));
            note_exp_buf_cstr(&out, "</li>\n");
            pending_al = NOTE_EXP_AL_LEFT;
            continue;
        }

        html_close_list(&out, &list_kind);
        note_exp_buf_fmt(&out, "<p%s>", html_align_attr(pending_al));
        html_emit_inline(&out, line);
        note_exp_buf_cstr(&out, "</p>\n");
        pending_al = NOTE_EXP_AL_LEFT;
    }

    if (in_fence) note_exp_buf_cstr(&out, "</code></pre>\n");
    html_close_list(&out, &list_kind);
    note_exp_buf_cstr(&out, "</article>\n</body>\n</html>\n");

    os_mem_free(lbuf);
    os_mem_free(nbuf);
    if (out.oom) {
        note_exp_buf_free(&out);
        return 0;
    }
    *out_bytes = out.data;
    *out_len = out.len;
    return 1;
}

#endif
#endif
