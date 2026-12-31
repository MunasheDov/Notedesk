#ifndef NOTE_EXPORT_HTML_H
#ifndef NOTE_EXPORT_COMMON_READY
#include "app/note_export.h"
#else
#define NOTE_EXPORT_HTML_H

/*
 * app/note_export_html.h — Pure-C11 Semantic HTML5 + Print-Ready CSS Exporter.
 *
 * Consumes app/note_prose_ir.h (NoteProseIter + NoteProseInlineIter) to emit
 * self-contained UTF-8 HTML5 with embedded typography, @media print @page rules
 * (US Letter or A4), and optional inline base64 data URIs for asset:// images.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    HTML_LIST_NONE             = 0,
    HTML_LIST_UL               = 1,
    HTML_LIST_OL               = 2,
    HTML_EMBED_ASSET_MAX_BYTES = 4 * 1024 * 1024,
    HTML_B64_GROUP_IN          = 3,
    HTML_B64_GROUP_OUT         = 4,
    HTML_B64_IN_SHIFT_0        = 16,
    HTML_B64_IN_SHIFT_1        = 8,
    HTML_B64_SHIFT_0           = 18,
    HTML_B64_SHIFT_1           = 12,
    HTML_B64_SHIFT_2           = 6,
    HTML_B64_OUT_LAST          = 3,
    HTML_B64_MASK              = 0x3Fu,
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

static void html_emit_base64(NoteExpBuf *b, const u8 *src, isize len) {
    static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (isize i = 0; i < len && !b->oom; i += HTML_B64_GROUP_IN) {
        isize rem = len - i;
        u32 v = ((u32)src[i]) << HTML_B64_IN_SHIFT_0;
        if (rem > 1) v |= ((u32)src[i + 1]) << HTML_B64_IN_SHIFT_1;
        if (rem > 2) v |= (u32)src[i + 2];
        u8 out[HTML_B64_GROUP_OUT];
        out[0] = (u8)kB64[(v >> HTML_B64_SHIFT_0) & HTML_B64_MASK];
        out[1] = (u8)kB64[(v >> HTML_B64_SHIFT_1) & HTML_B64_MASK];
        out[2] = (rem > 1) ? (u8)kB64[(v >> HTML_B64_SHIFT_2) & HTML_B64_MASK] : (u8)'=';
        out[HTML_B64_OUT_LAST] = (rem > 2) ? (u8)kB64[v & HTML_B64_MASK] : (u8)'=';
        note_exp_buf_put(b, out, HTML_B64_GROUP_OUT);
    }
}

static void html_emit_img_src(NoteExpBuf *b, Str src, const NoteAssetStore *assets) {
    if (assets && str_starts_with_nocase(src, STR("asset://"))) {
        const NoteAsset *a = note_asset_store_find(assets, src);
        if (a && a->bytes && a->len > 0 && a->len <= (isize)HTML_EMBED_ASSET_MAX_BYTES) {
            note_exp_buf_cstr(b, "data:");
            note_exp_buf_cstr(b, a->mime[0] ? a->mime : "application/octet-stream");
            note_exp_buf_cstr(b, ";base64,");
            html_emit_base64(b, a->bytes, a->len);
            return;
        }
    }
    html_emit_escaped(b, src);
}

static void html_emit_img_tag(NoteExpBuf *b, Str src, Str alt, const NoteAssetStore *assets) {
    note_exp_buf_cstr(b, "<img src=\"");
    html_emit_img_src(b, src, assets);
    note_exp_buf_cstr(b, "\" alt=\"");
    html_emit_escaped(b, alt);
    note_exp_buf_cstr(b, "\">");
}

static void html_emit_inline(NoteExpBuf *b, Str line, const NoteAssetStore *assets) {
    NoteProseInlineIter it;
    note_prose_inline_init(&it, line);
    NoteProseRun run;
    while (note_prose_inline_next(&it, &run)) {
        if (run.kind == RUN_IMAGE) {
            html_emit_img_tag(b, run.url, run.text, assets);
            continue;
        }
        u32 fl = run.flags;
        if (fl & PROSE_ST_LINK) {
            note_exp_buf_cstr(b, "<a href=\"");
            html_emit_escaped(b, run.url);
            note_exp_buf_cstr(b, "\">");
        }
        if (fl & PROSE_ST_CODE) note_exp_buf_cstr(b, "<code>");
        if (fl & PROSE_ST_BOLD) note_exp_buf_cstr(b, "<strong>");
        if (fl & PROSE_ST_ITALIC) note_exp_buf_cstr(b, "<em>");
        if (fl & PROSE_ST_UNDER) note_exp_buf_cstr(b, "<u>");
        if (fl & PROSE_ST_STRIKE) note_exp_buf_cstr(b, "<del>");
        if (fl & PROSE_ST_HIGHLIGHT) note_exp_buf_cstr(b, "<mark>");
        html_emit_escaped(b, run.text);
        if (fl & PROSE_ST_HIGHLIGHT) note_exp_buf_cstr(b, "</mark>");
        if (fl & PROSE_ST_STRIKE) note_exp_buf_cstr(b, "</del>");
        if (fl & PROSE_ST_UNDER) note_exp_buf_cstr(b, "</u>");
        if (fl & PROSE_ST_ITALIC) note_exp_buf_cstr(b, "</em>");
        if (fl & PROSE_ST_BOLD) note_exp_buf_cstr(b, "</strong>");
        if (fl & PROSE_ST_CODE) note_exp_buf_cstr(b, "</code>");
        if (fl & PROSE_ST_LINK) note_exp_buf_cstr(b, "</a>");
    }
}

static const char *html_align_attr(NoteProseAlign al) {
    if (al == PROSE_ALIGN_CENTER) return " class=\"align-center\"";
    if (al == PROSE_ALIGN_RIGHT) return " class=\"align-right\"";
    if (al == PROSE_ALIGN_JUSTIFY) return " class=\"align-justify\"";
    return "";
}

static const char *html_td_style(NoteProseAlign al) {
    if (al == PROSE_ALIGN_CENTER) return " style=\"text-align:center\"";
    if (al == PROSE_ALIGN_RIGHT) return " style=\"text-align:right\"";
    return "";
}

static void html_close_list(NoteExpBuf *b, i32 *list_kind) {
    if (*list_kind == HTML_LIST_UL) note_exp_buf_cstr(b, "</ul>\n");
    else if (*list_kind == HTML_LIST_OL) note_exp_buf_cstr(b, "</ol>\n");
    *list_kind = HTML_LIST_NONE;
}

static void html_emit_tbl_cells(NoteExpBuf *b, const char *tag, Str cells[PROSE_TBL_MAX_COLS],
                                i32 nc, i32 ncols, const NoteProseAlign aligns[PROSE_TBL_MAX_COLS],
                                const NoteAssetStore *assets) {
    for (i32 c = 0; c < ncols; ++c) {
        note_exp_buf_fmt(b, "<%s%s>", tag, html_td_style(aligns[c]));
        if (c < nc) html_emit_inline(b, cells[c], assets);
        note_exp_buf_fmt(b, "</%s>", tag);
    }
}

static void html_emit_preamble(NoteExpBuf *out, Str title, b32 paper_a4) {
    note_exp_buf_cstr(out,
                      "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
                      "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>");
    html_emit_escaped(out, title.len > 0 ? title : STR("Untitled"));
    note_exp_buf_cstr(out,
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
    note_exp_buf_cstr(out, paper_a4 ? "A4" : "letter");
    note_exp_buf_cstr(out,
                      ";margin:1in;} body{max-width:none;margin:0;padding:0;} pre,blockquote,table{break-inside:avoid;}}\n"
                      "</style>\n</head>\n<body>\n<article class=\"doc\">\n");
}

static b32 note_export_write_html(const NoteDoc *doc, Str title, b32 paper_a4,
                                  const NoteAssetStore *assets,
                                  u8 **out_bytes, isize *out_len) {
    if (!doc || !out_bytes || !out_len) return 0;
    *out_bytes = 0;
    *out_len = 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteExpBuf out = {0};
    html_emit_preamble(&out, title, paper_a4);

    NoteProseIter it;
    note_prose_iter_begin(&it, scratch.arena, doc);
    NoteProseBlock blk;
    i32 list_kind = HTML_LIST_NONE;

    while (!out.oom && note_prose_iter_next(&it, &blk)) {
        if (blk.kind == PROSE_BLANK) {
            html_close_list(&out, &list_kind);
        } else if (blk.kind == PROSE_PAGEBREAK) {
            html_close_list(&out, &list_kind);
            note_exp_buf_cstr(&out, "<div class=\"page-break\"></div>\n");
        } else if (blk.kind == PROSE_HR) {
            html_close_list(&out, &list_kind);
            note_exp_buf_cstr(&out, "<hr>\n");
        } else if (blk.kind == PROSE_CODE_FENCE) {
            html_close_list(&out, &list_kind);
            if (blk.fence_lang.len > 0) {
                note_exp_buf_cstr(&out, "<pre><code class=\"language-");
                html_emit_escaped(&out, blk.fence_lang);
                note_exp_buf_cstr(&out, "\">");
            } else {
                note_exp_buf_cstr(&out, "<pre><code>");
            }
            for (i64 cl = blk.start_line; cl < blk.end_line && !out.oom; ++cl) {
                html_emit_escaped(&out, note_prose_read_line(&it, cl));
                note_exp_buf_char(&out, '\n');
            }
            note_exp_buf_cstr(&out, "</code></pre>\n");
        } else if (blk.kind == PROSE_HEADING) {
            html_close_list(&out, &list_kind);
            note_exp_buf_fmt(&out, "<h%d%s>", blk.heading_level, html_align_attr(blk.align));
            html_emit_inline(&out, blk.text, assets);
            note_exp_buf_fmt(&out, "</h%d>\n", blk.heading_level);
        } else if (blk.kind == PROSE_TABLE) {
            html_close_list(&out, &list_kind);
            Str cells[PROSE_TBL_MAX_COLS];
            i32 nh = note_prose_tbl_row(&it, blk.start_line, cells);
            note_exp_buf_cstr(&out, "<table>\n<thead><tr>");
            html_emit_tbl_cells(&out, "th", cells, nh, blk.tbl_cols, blk.tbl_aligns, assets);
            note_exp_buf_cstr(&out, "</tr></thead>\n<tbody>\n");
            for (i64 r = blk.tbl_body_start; r < blk.end_line && !out.oom; ++r) {
                i32 nc = note_prose_tbl_row(&it, r, cells);
                note_exp_buf_cstr(&out, "<tr>");
                html_emit_tbl_cells(&out, "td", cells, nc, blk.tbl_cols, blk.tbl_aligns, assets);
                note_exp_buf_cstr(&out, "</tr>\n");
            }
            note_exp_buf_cstr(&out, "</tbody>\n</table>\n");
        } else if (blk.kind == PROSE_IMAGE) {
            html_close_list(&out, &list_kind);
            note_exp_buf_fmt(&out, "<p%s>", html_align_attr(blk.align));
            html_emit_img_tag(&out, blk.img_src, blk.img_alt, assets);
            note_exp_buf_cstr(&out, "</p>\n");
        } else if (blk.kind == PROSE_QUOTE) {
            html_close_list(&out, &list_kind);
            note_exp_buf_cstr(&out, "<blockquote><p>");
            html_emit_inline(&out, blk.text, assets);
            note_exp_buf_cstr(&out, "</p></blockquote>\n");
        } else if (blk.kind == PROSE_LIST_ITEM) {
            i32 want = blk.list_ordered ? HTML_LIST_OL : HTML_LIST_UL;
            if (list_kind != want) {
                html_close_list(&out, &list_kind);
                note_exp_buf_cstr(&out, blk.list_ordered ? "<ol>\n" : "<ul>\n");
                list_kind = want;
            }
            if (blk.is_checkbox) {
                note_exp_buf_cstr(&out, blk.checked
                                        ? "<li class=\"task\"><input type=\"checkbox\" checked disabled> "
                                        : "<li class=\"task\"><input type=\"checkbox\" disabled> ");
            } else {
                note_exp_buf_cstr(&out, "<li>");
            }
            html_emit_inline(&out, blk.text, assets);
            note_exp_buf_cstr(&out, "</li>\n");
        } else {
            html_close_list(&out, &list_kind);
            note_exp_buf_fmt(&out, "<p%s>", html_align_attr(blk.align));
            html_emit_inline(&out, blk.text, assets);
            note_exp_buf_cstr(&out, "</p>\n");
        }
    }

    html_close_list(&out, &list_kind);
    note_exp_buf_cstr(&out, "</article>\n</body>\n</html>\n");
    scratch_end(scratch);
    return note_exp_buf_finish(&out, out_bytes, out_len);
}

#endif
#endif
