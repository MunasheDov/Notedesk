#pragma once

/*
 * app/note_codec_v3.h — Wave 17 Codec Pack Registration, EPUB Writer & PE/ELF Binary Codec.
 *
 * Includes PDF, MOBI, and DjVu readers, implements EPUB 3/2 ZIP writer (epub_write_tab)
 * for Edit+Save on CODEC_ID_EPUB, implements streaming-mmap PE/ELF binary codec
 * (CODEC_ID_BIN), and exposes void note_codecs_v3_register(void).
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_codec.h"
#include "app/note_codec_pdf.h"
#include "app/note_codec_mobi.h"
#include "app/note_codec_djvu.h"

enum {
    EPUBW_MAX_CHAPTERS    = 128,
    EPUBW_MAX_ASSETS      = 256,
    EPUBW_TITLE_CAP       = 160,
    EPUBW_FMT_CAP         = 256,
    EPUBW_LIST_NONE       = 0,
    EPUBW_LIST_UL         = 1,
    EPUBW_LIST_OL         = 2,
    BIN_ELF_MAGIC_LEN     = 4,
    BIN_PE_MIN_HDR        = 64,
    BIN_PE_LFANEW_OFF     = 0x3C,
    BIN_PE_SIG_LEN        = 4,
    BIN_HEAD_PROBE_BYTES  = 64,
    BIN_SHIFT_8           = 8,
    BIN_SHIFT_16          = 16,
    BIN_SHIFT_24          = 24,
    BIN_TWO               = 2,
    BIN_THREE             = 3,
    BIN_ELF_CLASS_OFF     = 4,
    BIN_ELF_CLASS_64      = 2,
    BIN_PE_OPT_MAGIC_OFF  = 24,
    BIN_PE32PLUS_MAGIC_LO = 0x0Bu,
    BIN_PE32PLUS_MAGIC_HI = 0x02u,
};

static const u8 kBinElfMagic[BIN_ELF_MAGIC_LEN] = { 0x7Fu, 'E', 'L', 'F' };

/* ---- EPUB 3 / 2 Writer (Edit + Save for CODEC_ID_EPUB) ---- */

typedef struct {
    char   title[EPUBW_TITLE_CAP];
    XmlBuf body;
    i32    list_kind;
    b32    has_content;
} EpubWriteCh;

typedef struct {
    Str       orig_name;
    Str       zip_rel;
    Str       mime;
    const u8 *bytes;
    isize     len;
    b32       compress;
} EpubWriteAsset;

typedef struct {
    Arena                    *scratch;
    const NoteCodecExportCtx *ctx;
    EpubWriteCh              *chs;
    i32                       ch_count;
    EpubWriteAsset           *assets;
    i32                       asset_count;
    Str                       book_title;
    Str                       tbl_cells[PROSE_TBL_MAX_COLS];
    b32                       oom;
} EpubWriteCtx;

static void epubw_buf_fmt(XmlBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static void epubw_buf_fmt(XmlBuf *b, const char *fmt, ...) {
    char tmp[EPUBW_FMT_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    if (sb.len > 0) (void)xml_buf_append_raw(b, str_make(tmp, sb.len));
}

static b32 epubw_mime_is_compressible(Str mime) {
    return str_contains_nocase(mime, STR("svg")) || str_contains_nocase(mime, STR("xml")) ||
           str_contains_nocase(mime, STR("text/"));
}

static Str epubw_register_asset(EpubWriteCtx *w, Str src) {
    if (!w->ctx->assets || !str_starts_with_nocase(src, STR("asset://"))) return STR_EMPTY;
    const NoteAsset *a = note_asset_store_find(w->ctx->assets, src);
    if (!a || !a->bytes || a->len <= 0) return STR_EMPTY;
    Str norm = str_from_cstr(a->name);
    for (i32 i = 0; i < w->asset_count; ++i) {
        if (str_eq(w->assets[i].orig_name, norm)) return w->assets[i].zip_rel;
    }
    if (w->asset_count >= EPUBW_MAX_ASSETS) return STR_EMPTY;

    Str safe = epub_sanitize_asset_name(w->scratch, norm);
    Str rel = str_fmt(w->scratch, "images/%.*s", (i32)safe.len, safe.cdata);
    Str mime = a->mime[0] ? str_from_cstr(a->mime) : epub_mime_from_path(safe);
    EpubWriteAsset *slot = &w->assets[w->asset_count++];
    slot->orig_name = norm;
    slot->zip_rel = rel;
    slot->mime = mime;
    slot->bytes = a->bytes;
    slot->len = a->len;
    slot->compress = epubw_mime_is_compressible(mime);
    return rel;
}

static EpubWriteCh *epubw_cur_ch(EpubWriteCtx *w) {
    if (w->ch_count <= 0) {
        w->ch_count = 1;
        mem_zero(&w->chs[0], sizeof(w->chs[0]));
    }
    return &w->chs[w->ch_count - 1];
}

static void epubw_close_list(EpubWriteCh *ch) {
    if (ch->list_kind == EPUBW_LIST_UL) (void)xml_buf_append_cstr(&ch->body, "</ul>\n");
    else if (ch->list_kind == EPUBW_LIST_OL) (void)xml_buf_append_cstr(&ch->body, "</ol>\n");
    ch->list_kind = EPUBW_LIST_NONE;
}

static EpubWriteCh *epubw_start_next_ch(EpubWriteCtx *w) {
    if (w->ch_count > 0) epubw_close_list(&w->chs[w->ch_count - 1]);
    if (w->ch_count >= EPUBW_MAX_CHAPTERS) return &w->chs[w->ch_count - 1];
    EpubWriteCh *ch = &w->chs[w->ch_count++];
    mem_zero(ch, sizeof(*ch));
    return ch;
}

static void epubw_emit_img(EpubWriteCtx *w, XmlBuf *b, Str src, Str alt) {
    Str rel = epubw_register_asset(w, src);
    Str use = (rel.len > 0) ? rel : src;
    (void)xml_buf_append_cstr(b, "<img src=\"");
    (void)xml_buf_append_escaped(b, use);
    (void)xml_buf_append_cstr(b, "\" alt=\"");
    (void)xml_buf_append_escaped(b, alt);
    (void)xml_buf_append_cstr(b, "\"/>");
}

static void epubw_emit_inline(EpubWriteCtx *w, XmlBuf *b, Str line) {
    NoteProseInlineIter it;
    note_prose_inline_init(&it, line);
    NoteProseRun run;
    while (note_prose_inline_next(&it, &run)) {
        if (run.kind == RUN_IMAGE) {
            epubw_emit_img(w, b, run.url, run.text);
            continue;
        }
        u32 fl = run.flags;
        if (fl & PROSE_ST_LINK) {
            (void)xml_buf_append_cstr(b, "<a href=\"");
            (void)xml_buf_append_escaped(b, run.url);
            (void)xml_buf_append_cstr(b, "\">");
        }
        if (fl & PROSE_ST_CODE) (void)xml_buf_append_cstr(b, "<code>");
        if (fl & PROSE_ST_BOLD) (void)xml_buf_append_cstr(b, "<strong>");
        if (fl & PROSE_ST_ITALIC) (void)xml_buf_append_cstr(b, "<em>");
        if (fl & PROSE_ST_UNDER) (void)xml_buf_append_cstr(b, "<u>");
        if (fl & PROSE_ST_STRIKE) (void)xml_buf_append_cstr(b, "<del>");
        if (fl & PROSE_ST_HIGHLIGHT) (void)xml_buf_append_cstr(b, "<mark>");
        (void)xml_buf_append_escaped(b, run.text);
        if (fl & PROSE_ST_HIGHLIGHT) (void)xml_buf_append_cstr(b, "</mark>");
        if (fl & PROSE_ST_STRIKE) (void)xml_buf_append_cstr(b, "</del>");
        if (fl & PROSE_ST_UNDER) (void)xml_buf_append_cstr(b, "</u>");
        if (fl & PROSE_ST_ITALIC) (void)xml_buf_append_cstr(b, "</em>");
        if (fl & PROSE_ST_BOLD) (void)xml_buf_append_cstr(b, "</strong>");
        if (fl & PROSE_ST_CODE) (void)xml_buf_append_cstr(b, "</code>");
        if (fl & PROSE_ST_LINK) (void)xml_buf_append_cstr(b, "</a>");
    }
}

static void epubw_emit_block(EpubWriteCtx *w, NoteProseIter *it, const NoteProseBlock *blk) {
    if (blk->kind == PROSE_BLANK) {
        if (w->ch_count > 0) epubw_close_list(&w->chs[w->ch_count - 1]);
        return;
    }
    if (blk->kind == PROSE_PAGEBREAK || blk->kind == PROSE_HR) {
        EpubWriteCh *cur = epubw_cur_ch(w);
        if (cur->has_content) (void)epubw_start_next_ch(w);
        return;
    }

    EpubWriteCh *ch = epubw_cur_ch(w);
    if (blk->kind == PROSE_HEADING && blk->heading_level == 1 && ch->has_content) {
        ch = epubw_start_next_ch(w);
    }

    if (blk->kind != PROSE_LIST_ITEM) epubw_close_list(ch);
    XmlBuf *b = &ch->body;

    if (blk->kind == PROSE_HEADING) {
        i32 lv = i32_clamp(1, blk->heading_level, EPUB_MAX_HEADING);
        if (!ch->title[0] && blk->text.len > 0) {
            cstr_copy(ch->title, EPUBW_TITLE_CAP, str_trim(blk->text));
        }
        if (lv == 1 && w->book_title.len == 0 && blk->text.len > 0) {
            w->book_title = str_clone(w->scratch, str_trim(blk->text));
        }
        epubw_buf_fmt(b, "<h%d>", lv);
        epubw_emit_inline(w, b, blk->text);
        epubw_buf_fmt(b, "</h%d>\n", lv);
        ch->has_content = 1;
    } else if (blk->kind == PROSE_PARA) {
        (void)xml_buf_append_cstr(b, "<p>");
        epubw_emit_inline(w, b, blk->text);
        (void)xml_buf_append_cstr(b, "</p>\n");
        ch->has_content = 1;
    } else if (blk->kind == PROSE_LIST_ITEM) {
        i32 want = blk->list_ordered ? EPUBW_LIST_OL : EPUBW_LIST_UL;
        if (ch->list_kind != want) {
            epubw_close_list(ch);
            (void)xml_buf_append_cstr(b, want == EPUBW_LIST_OL ? "<ol>\n" : "<ul>\n");
            ch->list_kind = want;
        }
        (void)xml_buf_append_cstr(b, "<li>");
        if (blk->is_checkbox) {
            (void)xml_buf_append_cstr(b, blk->checked ? "[x] " : "[ ] ");
        }
        epubw_emit_inline(w, b, blk->text);
        (void)xml_buf_append_cstr(b, "</li>\n");
        ch->has_content = 1;
    } else if (blk->kind == PROSE_QUOTE) {
        (void)xml_buf_append_cstr(b, "<blockquote><p>");
        epubw_emit_inline(w, b, blk->text);
        (void)xml_buf_append_cstr(b, "</p></blockquote>\n");
        ch->has_content = 1;
    } else if (blk->kind == PROSE_IMAGE) {
        (void)xml_buf_append_cstr(b, "<p>");
        epubw_emit_img(w, b, blk->img_src, blk->img_alt);
        (void)xml_buf_append_cstr(b, "</p>\n");
        ch->has_content = 1;
    } else if (blk->kind == PROSE_CODE_FENCE) {
        (void)xml_buf_append_cstr(b, "<pre><code>");
        for (i64 ln = blk->start_line; ln <= blk->end_line; ++ln) {
            Str code_ln = note_prose_read_line(it, ln);
            (void)xml_buf_append_escaped(b, code_ln);
            (void)xml_buf_append_cstr(b, "\n");
        }
        (void)xml_buf_append_cstr(b, "</code></pre>\n");
        ch->has_content = 1;
    } else if (blk->kind == PROSE_TABLE) {
        (void)xml_buf_append_cstr(b, "<table><thead><tr>");
        i32 nc = note_prose_tbl_row(it, blk->start_line, w->tbl_cells);
        for (i32 c = 0; c < blk->tbl_cols; ++c) {
            (void)xml_buf_append_cstr(b, "<th>");
            if (c < nc) epubw_emit_inline(w, b, w->tbl_cells[c]);
            (void)xml_buf_append_cstr(b, "</th>");
        }
        (void)xml_buf_append_cstr(b, "</tr></thead><tbody>\n");
        for (i64 ln = blk->tbl_body_start; ln <= blk->end_line; ++ln) {
            i32 rnc = note_prose_tbl_row(it, ln, w->tbl_cells);
            (void)xml_buf_append_cstr(b, "<tr>");
            for (i32 c = 0; c < blk->tbl_cols; ++c) {
                (void)xml_buf_append_cstr(b, "<td>");
                if (c < rnc) epubw_emit_inline(w, b, w->tbl_cells[c]);
                (void)xml_buf_append_cstr(b, "</td>");
            }
            (void)xml_buf_append_cstr(b, "</tr>\n");
        }
        (void)xml_buf_append_cstr(b, "</tbody></table>\n");
        ch->has_content = 1;
    }
}

static void epubw_collect_unreferenced_assets(EpubWriteCtx *w) {
    if (!w->ctx->assets || w->ctx->assets->count <= 0) return;
    for (i32 i = 0; i < w->ctx->assets->count && w->asset_count < EPUBW_MAX_ASSETS; ++i) {
        const NoteAsset *a = &w->ctx->assets->items[i];
        if (!a->bytes || a->len <= 0 || !a->name[0]) continue;
        Str uri = str_fmt(w->scratch, "asset://%s", a->name);
        (void)epubw_register_asset(w, uri);
    }
}

static b32 epubw_write_package_files(EpubWriteCtx *w, ZipWriter *zw) {
    Str title = w->book_title.len > 0
                ? w->book_title
                : (w->ctx->title.len > 0 ? w->ctx->title : STR("Untitled"));

    /* 1. Uncompressed mimetype MUST be first entry in EPUB ZIP */
    if (!zip_writer_add(zw, STR("mimetype"), STR("application/epub+zip"), 0)) return 0;

    /* 2. META-INF/container.xml */
    Str container_xml = STR(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
        "  <rootfiles>\n"
        "    <rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>\n"
        "  </rootfiles>\n"
        "</container>\n");
    if (!zip_writer_add(zw, STR("META-INF/container.xml"), container_xml, 1)) return 0;

    /* 3. OEBPS/content.opf */
    XmlBuf opf;
    mem_zero(&opf, sizeof(opf));
    (void)xml_buf_append_cstr(&opf,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"bookid\">\n"
        "  <metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
        "    <dc:identifier id=\"bookid\">urn:uuid:notedesk-epub-0001</dc:identifier>\n"
        "    <dc:title>");
    (void)xml_buf_append_escaped(&opf, title);
    (void)xml_buf_append_cstr(&opf,
        "</dc:title>\n"
        "    <dc:language>en</dc:language>\n"
        "  </metadata>\n"
        "  <manifest>\n"
        "    <item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>\n"
        "    <item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>\n");
    for (i32 i = 0; i < w->ch_count; ++i) {
        epubw_buf_fmt(&opf,
            "    <item id=\"ch%d\" href=\"chapter_%d.xhtml\" media-type=\"application/xhtml+xml\"/>\n",
            i + 1, i + 1);
    }
    for (i32 i = 0; i < w->asset_count; ++i) {
        epubw_buf_fmt(&opf, "    <item id=\"img%d\" href=\"", i + 1);
        (void)xml_buf_append_escaped(&opf, w->assets[i].zip_rel);
        (void)xml_buf_append_cstr(&opf, "\" media-type=\"");
        (void)xml_buf_append_escaped(&opf, w->assets[i].mime);
        (void)xml_buf_append_cstr(&opf, "\"/>\n");
    }
    (void)xml_buf_append_cstr(&opf, "  </manifest>\n  <spine toc=\"ncx\">\n");
    for (i32 i = 0; i < w->ch_count; ++i) {
        epubw_buf_fmt(&opf, "    <itemref idref=\"ch%d\"/>\n", i + 1);
    }
    (void)xml_buf_append_cstr(&opf, "  </spine>\n</package>\n");
    b32 ok = zip_writer_add(zw, STR("OEBPS/content.opf"), str_make(opf.data, opf.len), 1);
    xml_buf_free(&opf);
    if (!ok) return 0;

    /* 4. OEBPS/toc.ncx */
    XmlBuf ncx;
    mem_zero(&ncx, sizeof(ncx));
    (void)xml_buf_append_cstr(&ncx,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\">\n"
        "  <head><meta name=\"dtb:uid\" content=\"urn:uuid:notedesk-epub-0001\"/></head>\n"
        "  <docTitle><text>");
    (void)xml_buf_append_escaped(&ncx, title);
    (void)xml_buf_append_cstr(&ncx, "</text></docTitle>\n  <navMap>\n");
    for (i32 i = 0; i < w->ch_count; ++i) {
        char fallback[EPUBW_TITLE_CAP];
        cstr_fmt(fallback, (isize)sizeof(fallback), "Chapter %d", i + 1);
        Str ctitle = w->chs[i].title[0] ? str_from_cstr(w->chs[i].title) : str_from_cstr(fallback);
        epubw_buf_fmt(&ncx, "    <navPoint id=\"np%d\" playOrder=\"%d\"><navLabel><text>", i + 1, i + 1);
        (void)xml_buf_append_escaped(&ncx, ctitle);
        epubw_buf_fmt(&ncx, "</text></navLabel><content src=\"chapter_%d.xhtml\"/></navPoint>\n", i + 1);
    }
    (void)xml_buf_append_cstr(&ncx, "  </navMap>\n</ncx>\n");
    ok = zip_writer_add(zw, STR("OEBPS/toc.ncx"), str_make(ncx.data, ncx.len), 1);
    xml_buf_free(&ncx);
    if (!ok) return 0;

    /* 5. OEBPS/nav.xhtml */
    XmlBuf nav;
    mem_zero(&nav, sizeof(nav));
    (void)xml_buf_append_cstr(&nav,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\">\n"
        "<head><meta charset=\"utf-8\"/><title>Table of Contents</title></head>\n"
        "<body><nav epub:type=\"toc\"><h1>");
    (void)xml_buf_append_escaped(&nav, title);
    (void)xml_buf_append_cstr(&nav, "</h1><ol>\n");
    for (i32 i = 0; i < w->ch_count; ++i) {
        char fallback[EPUBW_TITLE_CAP];
        cstr_fmt(fallback, (isize)sizeof(fallback), "Chapter %d", i + 1);
        Str ctitle = w->chs[i].title[0] ? str_from_cstr(w->chs[i].title) : str_from_cstr(fallback);
        epubw_buf_fmt(&nav, "<li><a href=\"chapter_%d.xhtml\">", i + 1);
        (void)xml_buf_append_escaped(&nav, ctitle);
        (void)xml_buf_append_cstr(&nav, "</a></li>\n");
    }
    (void)xml_buf_append_cstr(&nav, "</ol></nav></body>\n</html>\n");
    ok = zip_writer_add(zw, STR("OEBPS/nav.xhtml"), str_make(nav.data, nav.len), 1);
    xml_buf_free(&nav);
    if (!ok) return 0;

    /* 6. OEBPS/chapter_N.xhtml */
    for (i32 i = 0; i < w->ch_count; ++i) {
        char cname[EPUBW_FMT_CAP];
        cstr_fmt(cname, (isize)sizeof(cname), "OEBPS/chapter_%d.xhtml", i + 1);
        char fallback[EPUBW_TITLE_CAP];
        cstr_fmt(fallback, (isize)sizeof(fallback), "Chapter %d", i + 1);
        Str ctitle = w->chs[i].title[0] ? str_from_cstr(w->chs[i].title) : str_from_cstr(fallback);

        XmlBuf page;
        mem_zero(&page, sizeof(page));
        (void)xml_buf_append_cstr(&page,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<html xmlns=\"http://www.w3.org/1999/xhtml\">\n"
            "<head><meta charset=\"utf-8\"/><title>");
        (void)xml_buf_append_escaped(&page, ctitle);
        (void)xml_buf_append_cstr(&page, "</title></head>\n<body>\n");
        if (w->chs[i].body.len > 0) {
            (void)xml_buf_append_raw(&page, str_make(w->chs[i].body.data, w->chs[i].body.len));
        } else {
            (void)xml_buf_append_cstr(&page, "<p></p>\n");
        }
        (void)xml_buf_append_cstr(&page, "</body>\n</html>\n");
        ok = zip_writer_add(zw, str_from_cstr(cname), str_make(page.data, page.len), 1);
        xml_buf_free(&page);
        if (!ok) return 0;
    }

    /* 7. Embedded Assets (OEBPS/images/...) */
    for (i32 i = 0; i < w->asset_count; ++i) {
        Str zpath = str_fmt(w->scratch, "OEBPS/%.*s",
                            (i32)w->assets[i].zip_rel.len, w->assets[i].zip_rel.cdata);
        if (!zip_writer_add(zw, zpath, str_make(w->assets[i].bytes, w->assets[i].len),
                            w->assets[i].compress)) {
            return 0;
        }
    }
    return 1;
}

static b32 epub_write_tab(const NoteCodecExportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc || !ctx->out_bytes || !ctx->out_len) return 0;
    *ctx->out_bytes = 0;
    *ctx->out_len = 0;

    ArenaTemp tmp = arena_temp_begin(ctx->scratch);
    EpubWriteCtx *w = arena_new(ctx->scratch, EpubWriteCtx);
    w->scratch = ctx->scratch;
    w->ctx = ctx;
    w->chs = arena_push(ctx->scratch, EpubWriteCh, EPUBW_MAX_CHAPTERS);
    w->assets = arena_push(ctx->scratch, EpubWriteAsset, EPUBW_MAX_ASSETS);

    NoteProseIter it;
    note_prose_iter_begin(&it, ctx->scratch, ctx->doc);
    NoteProseBlock *blk = arena_new(ctx->scratch, NoteProseBlock);
    while (note_prose_iter_next(&it, blk)) epubw_emit_block(w, &it, blk);
    if (w->ch_count == 0) (void)epubw_cur_ch(w);
    epubw_close_list(&w->chs[w->ch_count - 1]);
    if (w->ch_count > 1 && !w->chs[w->ch_count - 1].has_content) {
        xml_buf_free(&w->chs[w->ch_count - 1].body);
        w->ch_count--;
    }
    epubw_collect_unreferenced_assets(w);

    ZipWriter zw;
    zip_writer_init(&zw);
    b32 ok = epubw_write_package_files(w, &zw) &&
             zip_writer_finish(&zw, ctx->out_bytes, ctx->out_len);
    zip_writer_free(&zw);

    for (i32 i = 0; i < w->ch_count; ++i) xml_buf_free(&w->chs[i].body);
    arena_temp_end(tmp);
    return ok;
}

/* ---- PE / ELF Binary Codec (Zero-Copy Streaming Mmap) ---- */

static inline u32 bin_rd32_le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << BIN_SHIFT_8) |
           ((u32)p[BIN_TWO] << BIN_SHIFT_16) | ((u32)p[BIN_THREE] << BIN_SHIFT_24);
}

static b32 bin_head_is_elf(Str head) {
    return head.len >= BIN_ELF_MAGIC_LEN && mem_eq(head.data, kBinElfMagic, BIN_ELF_MAGIC_LEN);
}

static b32 bin_head_is_pe(Str head) {
    if (head.len < BIN_PE_MIN_HDR || head.data[0] != 'M' || head.data[1] != 'Z') return 0;
    u32 pe_off = bin_rd32_le(head.data + BIN_PE_LFANEW_OFF);
    if (pe_off < (u32)BIN_PE_MIN_HDR || (isize)pe_off + BIN_PE_SIG_LEN > head.len) return 0;
    return head.data[pe_off] == 'P' && head.data[pe_off + 1] == 'E' &&
           head.data[pe_off + BIN_TWO] == 0u && head.data[pe_off + BIN_THREE] == 0u;
}

static b32 bin_doc_is_pe_or_elf(const NoteDoc *doc) {
    if (!doc || doc->total_bytes < BIN_ELF_MAGIC_LEN) return 0;
    u8 hdr[BIN_HEAD_PROBE_BYTES];
    i64 got = doc_read_bytes(doc, 0, hdr, (i64)sizeof(hdr));
    if (got < BIN_ELF_MAGIC_LEN) return 0;
    if (mem_eq(hdr, kBinElfMagic, BIN_ELF_MAGIC_LEN)) return 1;
    if (got >= BIN_PE_MIN_HDR && hdr[0] == 'M' && hdr[1] == 'Z') {
        u32 pe_off = bin_rd32_le(hdr + BIN_PE_LFANEW_OFF);
        if (pe_off >= (u32)BIN_PE_MIN_HDR && (i64)pe_off + BIN_PE_SIG_LEN <= doc->total_bytes) {
            u8 sig[BIN_PE_SIG_LEN];
            if (doc_read_bytes(doc, (i64)pe_off, sig, BIN_PE_SIG_LEN) == BIN_PE_SIG_LEN) {
                return sig[0] == 'P' && sig[1] == 'E' && sig[BIN_TWO] == 0u && sig[BIN_THREE] == 0u;
            }
        }
    }
    return 0;
}

static b32 codec_bin_probe(const char *path, Str head_bytes) {
    if (bin_head_is_elf(head_bytes) || bin_head_is_pe(head_bytes)) return 1;
    if (path && str_ends_with_nocase(str_from_cstr(path), STR(".bin"))) {
        for (isize i = 0; i < head_bytes.len; ++i) {
            if (head_bytes.data[i] == 0u) return 1;
        }
    }
    return 0;
}

static b32 codec_bin_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)path;
    if (!out_meta) return 0;
    mem_zero(out_meta, sizeof(*out_meta));
    cstr_copy_cstr(out_meta->badge, CODEC_BADGE_CAP, "Binary");
    if (bin_head_is_elf(head_bytes)) {
        b32 is64 = (head_bytes.len > BIN_ELF_CLASS_OFF && head_bytes.data[BIN_ELF_CLASS_OFF] == BIN_ELF_CLASS_64);
        cstr_copy_cstr(out_meta->preview, NOTE_PREVIEW_BUF_CAP,
                       is64 ? "[Binary] ELF64 Executable / Shared Object"
                            : "[Binary] ELF32 Executable / Shared Object");
    } else if (bin_head_is_pe(head_bytes)) {
        u32 pe_off = bin_rd32_le(head_bytes.data + BIN_PE_LFANEW_OFF);
        b32 is64 = ((isize)pe_off + BIN_PE_OPT_MAGIC_OFF + BIN_TWO <= head_bytes.len &&
                    head_bytes.data[pe_off + BIN_PE_OPT_MAGIC_OFF] == BIN_PE32PLUS_MAGIC_LO &&
                    head_bytes.data[pe_off + BIN_PE_OPT_MAGIC_OFF + 1] == BIN_PE32PLUS_MAGIC_HI);
        cstr_copy_cstr(out_meta->preview, NOTE_PREVIEW_BUF_CAP,
                       is64 ? "[Binary] PE32+ (Win64) Executable / DLL"
                            : "[Binary] PE32 (Win32) Executable / DLL");
    } else {
        cstr_copy_cstr(out_meta->preview, NOTE_PREVIEW_BUF_CAP, "[Binary] Raw Binary File");
    }
    out_meta->line_count = 1;
    out_meta->line_approx = 1;
    out_meta->is_binary = 1;
    return 1;
}

static void note_codec_adopt_stream_bin(NoteTab *tab, const NoteFormatCodec *cand, const char *path) {
    (void)path;
    if (!tab) return;
    b32 is_pe_elf = bin_doc_is_pe_or_elf(&tab->doc);
    b32 is_bin_ext = (cand && cand->id == CODEC_ID_BIN && tab->doc.is_binary) ? 1 : 0;
    if (!is_pe_elf && !is_bin_ext) return;

    tab->codec_id = CODEC_ID_BIN;
    tab->doc.is_binary = 1;
    tab->view_id = VIEW_BIN_INFO;
    tab->doc_mode = NOTE_MODE_BINARY;
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
    tab->hex_mode = 0;
}

/* ---- PDF Content Stream Execution & Extraction Driver ---- */

static void pdfr_move_pos(PdfRTextCtx *tc, f64 dx, f64 dy, f64 nx, f64 ny, b32 check) {
    if (check) {
        f64 ady = (dy < 0.0) ? -dy : dy;
        if (ady > PDFR_Y_BREAK_EPS) pdfr_nl(tc, ady > tc->font_sz * PDFR_PARA_GAP_MULT);
        else if (dx > tc->font_sz * PDFR_SPACE_TX_MULT && tc->line_has_text) pdfr_space(tc->doc);
    }
    tc->cur_x = nx;
    tc->cur_y = ny;
    tc->has_pos = 1;
}

static void pdfr_run_content(PdfRTextCtx *tc, Str stream);

static void pdfr_handle_do(PdfRTextCtx *tc, Str xname) {
    Str xdict = pdfr_dict_res(tc->doc, tc->res_dict, "XObject");
    if (xdict.len <= 0) return;
    char key[PDFR_IMG_NAME_CAP * PDFR_TWO];
    cstr_copy(key, (isize)sizeof(key), xname);
    i32 xn = 0;
    if (!pdfr_dict_ref(xdict, key, &xn)) return;
    Str xd = pdfr_extract_dict(pdfr_obj_body(tc->doc, xn));
    Str st = pdfr_dict_name(xd, "Subtype");
    if (str_eq(st, STR("Image"))) {
        i32 ii = pdfr_reg_jpeg(tc->doc, xn);
        if (ii >= 0) {
            pdfr_emit_img(tc->doc, ii);
            tc->line_has_text = 0;
            tc->emitted_any = 1;
        }
    } else if (str_eq(st, STR("Form")) && tc->form_depth < PDFR_MAX_FORM_DEPTH &&
               tc->form_do_page < PDFR_MAX_FORM_DO_PAGE &&
               tc->doc->form_do_total < PDFR_MAX_FORM_DO_DOC) {
        for (i32 i = 0; i < tc->form_depth; ++i) {
            if (tc->form_anc[i] == xn) return;
        }
        tc->form_do_page++;
        tc->doc->form_do_total++;
        u8 *owned = 0;
        Str fs = STR_EMPTY;
        if (pdfr_decode_stream(tc->doc, xn, &owned, &fs) && fs.len > 0) {
            Str prev = tc->res_dict;
            Str fres = pdfr_dict_res(tc->doc, xd, "Resources");
            if (fres.len > 0) tc->res_dict = fres;
            tc->form_anc[tc->form_depth] = xn;
            tc->form_depth++;
            pdfr_run_content(tc, fs);
            tc->form_depth--;
            tc->res_dict = prev;
        }
        os_mem_free(owned);
    }
}

static void pdfr_run_tj(PdfRTextCtx *tc, Str arr) {
    isize lim = (arr.len > 0 && arr.data[arr.len - 1] == ']') ? (arr.len - 1) : arr.len;
    for (isize p = 1; p < lim && !tc->doc->capped && !tc->doc->oom; ) {
        p = pdfr_skip_ws(arr.data, lim, p);
        if (p >= lim) break;
        if (arr.data[p] == '(' || (arr.data[p] == '<' && (p + 1 >= lim || arr.data[p + 1] != '<'))) {
            ArenaTemp tmp = arena_temp_begin(tc->arena);
            Str st = pdfr_parse_str(tc->arena, arr.data, lim, &p);
            pdfr_emit_bytes(tc->doc, tc->cur_font, st, &tc->line_has_text);
            if (tc->line_has_text) tc->emitted_any = 1;
            arena_temp_end(tmp);
        } else {
            isize ns = p;
            while (p < lim && !pdfr_is_sep(arr.data[p])) p++;
            f64 adj = 0.0;
            if (p > ns && str_parse_f64(str_make(arr.data + ns, p - ns), &adj) &&
                adj < PDFR_TJ_SPACE_THRESH && tc->line_has_text) pdfr_space(tc->doc);
            if (p <= ns) p++;
        }
    }
}

static void pdfr_run_content(PdfRTextCtx *tc, Str stream) {
    const u8 *s = stream.data;
    isize len = stream.len;
    PdfROperand ops[PDFR_MAX_OPS];
    i32 nops = 0;
    for (isize p = 0; p < len && !tc->doc->capped && !tc->doc->oom; ) {
        p = pdfr_skip_ws(s, len, p);
        if (p >= len) break;
        if (s[p] == '(' || (s[p] == '<' && (p + 1 >= len || s[p + 1] != '<'))) {
            Str st = pdfr_parse_str(tc->arena, s, len, &p);
            if (nops < PDFR_MAX_OPS) ops[nops++] = (PdfROperand){ PDFR_OP_STR, 0.0, st };
            continue;
        }
        if (s[p] == '<') {
            p = pdfr_skip_val(s, len, p, 0);
            continue;
        }
        if (s[p] == '[') {
            isize ae = pdfr_skip_val(s, len, p, 0);
            if (nops < PDFR_MAX_OPS) ops[nops++] = (PdfROperand){ PDFR_OP_ARR, 0.0, str_make(s + p, ae - p) };
            p = ae;
            continue;
        }
        if (s[p] == '/') {
            isize ns = p + 1;
            for (p = ns; p < len && !pdfr_is_sep(s[p]); ++p) {}
            if (nops < PDFR_MAX_OPS) ops[nops++] = (PdfROperand){ PDFR_OP_NAME, 0.0, str_make(s + ns, p - ns) };
            continue;
        }
        isize ts = p;
        while (p < len && !pdfr_is_sep(s[p])) p++;
        if (p == ts) {
            p++;
            continue;
        }
        Str tok = str_make(s + ts, p - ts);
        f64 nv = 0.0;
        if ((ascii_is_digit(tok.data[0]) || tok.data[0] == '-' || tok.data[0] == '+' || tok.data[0] == '.') &&
            str_parse_f64(tok, &nv)) {
            if (nops < PDFR_MAX_OPS) ops[nops++] = (PdfROperand){ PDFR_OP_NUM, nv, tok };
            continue;
        }
        if (str_eq(tok, STR("BT"))) {
            tc->in_bt = 1;
            tc->has_pos = 0;
        } else if (str_eq(tok, STR("ET"))) {
            if (tc->line_has_text) pdfr_nl(tc, 0);
            tc->in_bt = 0;
            tc->has_pos = 0;
        } else if (str_eq(tok, STR("Tf")) && nops >= PDFR_TWO) {
            Str fn = ops[nops - PDFR_TWO].str;
            if (ops[nops - 1].kind == PDFR_OP_NUM && ops[nops - 1].num > 0.0) tc->font_sz = ops[nops - 1].num;
            tc->cur_font = 0;
            for (i32 fi = 0; fi < tc->font_count; ++fi) {
                if (str_eq(tc->fonts[fi].res_name, fn)) {
                    tc->cur_font = &tc->fonts[fi];
                    break;
                }
            }
        } else if (tc->in_bt && (str_eq(tok, STR("Td")) || str_eq(tok, STR("TD"))) && nops >= PDFR_TWO) {
            f64 tx = ops[nops - PDFR_TWO].num;
            f64 ty = ops[nops - 1].num;
            pdfr_move_pos(tc, tx, ty, tc->cur_x + tx, tc->cur_y + ty, 1);
        } else if (tc->in_bt && str_eq(tok, STR("Tm")) && nops >= PDFR_SIX) {
            f64 nx = ops[nops - PDFR_TWO].num;
            f64 ny = ops[nops - 1].num;
            pdfr_move_pos(tc, nx - tc->cur_x, ny - tc->cur_y, nx, ny, tc->has_pos);
        } else if (tc->in_bt && str_eq(tok, STR("T*"))) {
            pdfr_nl(tc, 0);
        } else if (tc->in_bt && nops >= 1 && ops[nops - 1].kind == PDFR_OP_STR &&
                   (str_eq(tok, STR("Tj")) || str_eq(tok, STR("'")) || str_eq(tok, STR("\"")))) {
            if (!str_eq(tok, STR("Tj"))) pdfr_nl(tc, 0);
            pdfr_emit_bytes(tc->doc, tc->cur_font, ops[nops - 1].str, &tc->line_has_text);
            if (tc->line_has_text) tc->emitted_any = 1;
        } else if (tc->in_bt && str_eq(tok, STR("TJ")) && nops >= 1 && ops[nops - 1].kind == PDFR_OP_ARR) {
            pdfr_run_tj(tc, ops[nops - 1].str);
        } else if (str_eq(tok, STR("Do")) && nops >= 1 && ops[nops - 1].kind == PDFR_OP_NAME) {
            pdfr_handle_do(tc, ops[nops - 1].str);
        }
        nops = 0;
    }
}

static void pdfr_exec_obj(PdfRTextCtx *tc, i32 num) {
    u8 *owned = 0;
    Str sd = STR_EMPTY;
    if (pdfr_decode_stream(tc->doc, num, &owned, &sd) && sd.len > 0) pdfr_run_content(tc, sd);
    os_mem_free(owned);
}

static void pdfr_process_page(PdfRDoc *d, const PdfRPageRef *pg, b32 *emitted) {
    ArenaTemp tmp = arena_temp_begin(d->scratch);
    Str pdict = pdfr_extract_dict(pdfr_obj_body(d, pg->obj_num));
    Str res = pdfr_dict_res(d, pdict, "Resources");
    if (res.len <= 0) res = pg->inherited_res;
    PdfRFont *fonts = arena_push(d->scratch, PdfRFont, PDFR_MAX_PAGE_FONTS);
    PdfRTextCtx *tc = arena_new(d->scratch, PdfRTextCtx);
    tc->doc = d;
    tc->arena = d->scratch;
    tc->fonts = fonts;
    tc->font_count = pdfr_load_fonts(d, d->scratch, res, fonts);
    tc->res_dict = res;
    tc->font_sz = PDFR_DEF_FONT_SZ;

    Str cont = STR_EMPTY;
    if (pdfr_dict_val(pdict, "Contents", &cont)) {
        isize rp = 0;
        i32 cn = 0;
        if (pdfr_read_ref(cont.data, cont.len, &rp, &cn)) {
            Str cb = pdfr_obj_body(d, cn);
            isize cbp = pdfr_skip_ws(cb.data, cb.len, 0);
            if (cbp < cb.len && cb.data[cbp] == '[') cont = str_make(cb.data + cbp, cb.len - cbp);
            else {
                pdfr_exec_obj(tc, cn);
                cont = STR_EMPTY;
            }
        }
        if (cont.len > 0 && cont.data[0] == '[') {
            for (isize ap = 1; ap < cont.len && !d->capped && !d->oom; ) {
                ap = pdfr_skip_ws(cont.data, cont.len, ap);
                if (ap >= cont.len || cont.data[ap] == ']') break;
                i32 sn = 0;
                if (pdfr_read_ref(cont.data, cont.len, &ap, &sn)) pdfr_exec_obj(tc, sn);
                else ap++;
            }
        }
    }
    if (tc->line_has_text) pdfr_nl(tc, 0);

    Str xdict = pdfr_dict_res(d, res, "XObject");
    if (xdict.len >= PDFR_FOUR) {
        isize xp = PDFR_TWO;
        Str xk = STR_EMPTY;
        Str xv = STR_EMPTY;
        while (d->img_count < PDFR_MAX_IMAGES && pdfr_dict_next(xdict, &xp, &xk, &xv)) {
            isize rp = 0;
            i32 xn = 0;
            if (pdfr_read_ref(xv.data, xv.len, &rp, &xn)) {
                i32 ii = pdfr_reg_jpeg(d, xn);
                if (ii >= 0 && !d->imgs[ii].emitted) {
                    pdfr_emit_img(d, ii);
                    tc->emitted_any = 1;
                }
            }
        }
    }
    *emitted = tc->emitted_any;
    arena_temp_end(tmp);
}

static void pdfr_doc_free(PdfRDoc *d) {
    if (!d) return;
    for (i32 i = 0; i < d->objstm_count; ++i) os_mem_free(d->objstm_bufs[i].data);
    os_mem_free(d->objs);
    os_mem_free(d->hash_tbl);
    xml_buf_free(&d->out);
}

static b32 pdfr_fail(PdfRDoc *d, char *err, isize cap, const char *msg) {
    pdfr_doc_free(d);
    if (err && cap > 0 && msg) cstr_copy_cstr(err, cap, msg);
    return 0;
}

static b32 pdf_extract_markdown(Arena *scratch, Str raw, NoteAssetStore **assets,
                                isize max_out, Str *out_md, b32 *out_cap, char *err, isize err_cap) {
    if (out_md) *out_md = STR_EMPTY;
    if (out_cap) *out_cap = 0;
    isize hdr_off = pdfr_find_header(raw);
    if (!scratch || !raw.data || hdr_off < 0 || !out_md) return pdfr_fail(0, err, err_cap, "Invalid PDF file");

    PdfRDoc *d = arena_new(scratch, PdfRDoc);
    d->scratch = scratch;
    d->raw = raw;
    d->hdr_off = hdr_off;
    d->assets = assets;
    d->pages = arena_push(scratch, PdfRPageRef, PDFR_MAX_PAGES);
    d->objstm_bufs = arena_push(scratch, PdfRHeapBuf, PDFR_MAX_OBJSTMS);
    d->max_out_bytes = (max_out > 0) ? max_out : PDFR_MAX_OUT_BYTES;
    d->hash_tbl = (i32 *)os_mem_alloc((usize)PDFR_HASH_CAP * sizeof(i32));
    if (!d->hash_tbl) return pdfr_fail(d, err, err_cap, "Out of memory reading PDF");
    for (i32 i = 0; i < PDFR_HASH_CAP; ++i) d->hash_tbl[i] = IDX_NONE;

    b32 xref_ok = pdfr_parse_xref(d);
    if (!d->encrypted && (!xref_ok || d->root_num <= 0 || d->obj_count == 0)) pdfr_scan_objects(d);
    if (d->encrypted) return pdfr_fail(d, err, err_cap, "This PDF is password-protected and cannot be opened.");

    if (d->root_num > 0) {
        Str cat = pdfr_extract_dict(pdfr_obj_body(d, d->root_num));
        i32 pnum = 0;
        i32 tree_anc[PDFR_MAX_TREE_DEPTH];
        i32 tree_visits = 0;
        if (pdfr_dict_ref(cat, "Pages", &pnum)) pdfr_collect_pages(d, pnum, STR_EMPTY, 0, tree_anc, &tree_visits);
    }
    if (d->page_count == 0) {
        if (xref_ok) pdfr_scan_objects(d);
        if (d->encrypted) return pdfr_fail(d, err, err_cap, "This PDF is password-protected and cannot be opened.");
        for (i32 i = 0; i < d->obj_count && d->page_count < PDFR_MAX_PAGES; ++i) {
            Str od = pdfr_extract_dict(pdfr_obj_body(d, d->objs[i].num));
            if (od.len > 0 && str_eq(pdfr_dict_name(od, "Type"), STR("Page"))) {
                d->pages[d->page_count++] = (PdfRPageRef){ d->objs[i].num, STR_EMPTY };
            }
        }
    }

    i32 emitted_pages = 0;
    for (i32 i = 0; i < d->page_count && !d->capped && !d->oom; ++i) {
        isize mark = d->out.len;
        if (emitted_pages > 0) pdfr_out(d, STR("\n---\n\n"));
        b32 got = 0;
        pdfr_process_page(d, &d->pages[i], &got);
        if (got) emitted_pages++;
        else d->out.len = mark;
    }
    if (d->oom) return pdfr_fail(d, err, err_cap, "Out of memory reading PDF");
    if (d->out.len == 0) pdfr_out(d, STR("*This PDF has no extractable text.*\n"));
    while (d->out.len > 0 && ascii_is_space(d->out.data[d->out.len - 1])) {
        d->out.len--;
        d->out.data[d->out.len] = 0u;
    }
    *out_md = (d->out.len > 0) ? str_clone(scratch, str_make(d->out.data, d->out.len)) : STR_EMPTY;
    if (out_cap) *out_cap = d->capped;
    pdfr_doc_free(d);
    return 1;
}

/* ---- PDF Codec Wrappers & Public Wave 17 Codec Registration ---- */

static b32 codec_pdf_probe(const char *path, Str head_bytes) {
    (void)path;
    return pdfr_find_header(head_bytes) >= 0;
}

static b32 codec_pdf_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;
    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, PDFR_MAX_IMPORT_BYTES, PDFR_PREVIEW_READ_CAP, &fv)) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    Str md = STR_EMPTY;
    b32 capped = 0;
    b32 ok = pdf_extract_markdown(scratch.arena, fv.bytes, 0, PDFR_PREVIEW_OUT_CAP, &md, &capped, 0, 0);
    if (ok) note_codec_format_preview_from_str(STR("PDF"), md, out_meta, capped);
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}

static b32 codec_pdf_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc) return 0;
    Str md = STR_EMPTY;
    if (!pdf_extract_markdown(ctx->scratch, ctx->raw_bytes, ctx->assets,
                              PDFR_MAX_OUT_BYTES, &md, 0, ctx->err, ctx->err_cap)) return 0;
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang = SYN_LANG_MARKDOWN;
    ctx->out_view = VIEW_MD_HYBRID;
    ctx->out_paper_a4 = 0;
    ctx->out_margin_l_in = 1.0f;
    ctx->out_margin_r_in = 1.0f;
    return 1;
}

void note_codecs_v3_register(void) {
    NoteFormatCodec pdf;
    mem_zero(&pdf, sizeof(pdf));
    pdf.id = CODEC_ID_PDF;
    pdf.name = "PDF Document";
    pdf.short_name = "PDF";
    pdf.default_ext = ".pdf";
    pdf.exts = ".pdf";
    pdf.magic = kPdfMagic;
    pdf.magic_len = PDFR_SIG_LEN;
    pdf.flags = CODEC_F_READ | CODEC_F_EXPORT | CODEC_F_OPEN_WITH;
    pdf.default_view = VIEW_MD_HYBRID;
    pdf.max_import_bytes = PDFR_MAX_IMPORT_BYTES;
    pdf.probe = codec_pdf_probe;
    pdf.probe_meta = codec_pdf_probe_meta;
    pdf.import_doc = codec_pdf_import;
    pdf.export_doc = codec_pdf_export;
    (void)note_codec_register(&pdf);

    NoteFormatCodec mobi;
    mem_zero(&mobi, sizeof(mobi));
    mobi.id = CODEC_ID_MOBI;
    mobi.name = "MOBI E-Book";
    mobi.short_name = "MOBI";
    mobi.default_ext = ".mobi";
    mobi.exts = ".mobi|.prc|.azw";
    mobi.flags = CODEC_F_READ | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH;
    mobi.default_view = VIEW_MD_HYBRID;
    mobi.max_import_bytes = MOBI_MAX_IMPORT_BYTES;
    mobi.probe = codec_mobi_probe;
    mobi.probe_meta = codec_mobi_probe_meta;
    mobi.import_doc = codec_mobi_import;
    (void)note_codec_register(&mobi);

    NoteFormatCodec djvu;
    mem_zero(&djvu, sizeof(djvu));
    djvu.id = CODEC_ID_DJVU;
    djvu.name = "DjVu Document";
    djvu.short_name = "DjVu";
    djvu.default_ext = ".djvu";
    djvu.exts = ".djvu|.djv";
    djvu.magic = kDjvuMagic;
    djvu.magic_len = DJVU_SIG_LEN;
    djvu.flags = CODEC_F_READ | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH;
    djvu.default_view = VIEW_MD_HYBRID;
    djvu.max_import_bytes = DJVU_MAX_IMPORT_BYTES;
    djvu.probe = codec_djvu_probe;
    djvu.probe_meta = codec_djvu_probe_meta;
    djvu.import_doc = codec_djvu_import;
    (void)note_codec_register(&djvu);

    NoteFormatCodec bin;
    mem_zero(&bin, sizeof(bin));
    bin.id = CODEC_ID_BIN;
    bin.name = "Binary Executable / Library";
    bin.short_name = "Binary";
    bin.default_ext = ".bin";
    bin.exts = ".dll|.exe|.so|.sys|.o|.bin";
    bin.flags = CODEC_F_READ | CODEC_F_STREAM_MMAP | CODEC_F_OPEN_WITH;
    bin.default_view = VIEW_BIN_INFO;
    bin.max_import_bytes = 0;
    bin.probe = codec_bin_probe;
    bin.probe_meta = codec_bin_probe_meta;
    (void)note_codec_register(&bin);
}
