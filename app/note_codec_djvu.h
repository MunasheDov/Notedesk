#pragma once

/*
 * app/note_codec_djvu.h — Pure-C11 DjVu (.djvu / .djv) Metadata & Text-Layer Reader.
 *
 * Verifies the AT&TFORM + DJVU/DJVM IFF85 container header, parses INFO (dimensions, DPI,
 * version), DIRM (bundled/indirect page count), TXTa (plain UTF-8 text layer), and detects
 * TXTz (BZZ-compressed text chunks), emitting a clean plain-English Markdown document.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_xml.h"
#include "app/note_codec.h"

enum {
    DJVU_SIG_LEN          = 8,
    DJVU_MIN_FILE_LEN     = 16,
    DJVU_FOURCC_LEN       = 4,
    DJVU_CHUNK_HDR_LEN    = 8,
    DJVU_FORM_TYPE_OFF    = 12,
    DJVU_FORM_SIZE_OFF    = 8,
    DJVU_INFO_MIN_LEN     = 10,
    DJVU_INFO_W_OFF       = 0,
    DJVU_INFO_H_OFF       = 2,
    DJVU_INFO_MINOR_OFF   = 4,
    DJVU_INFO_MAJOR_OFF   = 5,
    DJVU_INFO_DPI_OFF     = 6,
    DJVU_DIRM_MIN_LEN     = 3,
    DJVU_DIRM_BUNDLED_BIT = 0x80u,
    DJVU_TXTA_LEN_BYTES   = 3,
    DJVU_MAX_IMPORT_BYTES = 64 * 1024 * 1024,
    DJVU_MAX_OUT_BYTES    = 32 * 1024 * 1024,
    DJVU_PREVIEW_READ_CAP = 8 * 1024 * 1024,
    DJVU_PREVIEW_OUT_CAP  = 4096,
    DJVU_MAX_PAGES        = 2000,
    DJVU_FMT_CAP          = 256,
    DJVU_DEFAULT_DPI      = 300,
    DJVU_MAX_DPI          = 2400,
    DJVU_SHIFT_8          = 8,
    DJVU_SHIFT_16         = 16,
    DJVU_SHIFT_24         = 24,
    DJVU_TWO              = 2,
    DJVU_THREE            = 3,
    DJVU_ZONE_COL         = 0x0Bu,
    DJVU_ZONE_REG         = 0x1Du,
    DJVU_ZONE_PARA        = 0x1Eu,
    DJVU_ZONE_LINE        = 0x1Fu,
};

static const u8 kDjvuMagic[DJVU_SIG_LEN] = { 'A', 'T', '&', 'T', 'F', 'O', 'R', 'M' };

typedef struct {
    b32    is_multi;
    b32    has_dirm;
    b32    is_bundled;
    i32    dirm_count;
    i32    page_forms;
    u16    width;
    u16    height;
    u16    dpi;
    u8     ver_major;
    u8     ver_minor;
    b32    has_info;
    b32    has_txta;
    b32    has_txtz;
    XmlBuf text_buf;
    isize  max_out_bytes;
    b32    capped;
    b32    oom;
} DjvuParsed;

static inline u16 djvu_rd16_be(const u8 *p) {
    return (u16)(((u32)p[0] << DJVU_SHIFT_8) | (u32)p[1]);
}

static inline u16 djvu_rd16_le(const u8 *p) {
    return (u16)((u32)p[0] | ((u32)p[1] << DJVU_SHIFT_8));
}

static inline u32 djvu_rd24_be(const u8 *p) {
    return ((u32)p[0] << DJVU_SHIFT_16) | ((u32)p[1] << DJVU_SHIFT_8) | (u32)p[DJVU_TWO];
}

static inline u32 djvu_rd32_be(const u8 *p) {
    return ((u32)p[0] << DJVU_SHIFT_24) | ((u32)p[1] << DJVU_SHIFT_16) |
           ((u32)p[DJVU_TWO] << DJVU_SHIFT_8) | (u32)p[DJVU_THREE];
}

static void djvu_append_raw(DjvuParsed *st, Str s) {
    if (st->capped || st->oom || s.len <= 0) return;
    if (st->max_out_bytes > 0 && st->text_buf.len + s.len > st->max_out_bytes) {
        st->capped = 1;
        return;
    }
    if (!xml_buf_append_raw(&st->text_buf, s)) st->oom = 1;
}

static void djvu_append_txta(DjvuParsed *st, const u8 *chunk, isize clen, i32 page_num) {
    if (clen < DJVU_TXTA_LEN_BYTES) return;
    u32 tlen = djvu_rd24_be(chunk);
    if (tlen == 0u || (isize)tlen > clen - DJVU_TXTA_LEN_BYTES) return;

    const u8 *txt = chunk + DJVU_TXTA_LEN_BYTES;
    if (st->text_buf.len > 0) {
        djvu_append_raw(st, STR("\n\n---\n\n"));
    }
    if (st->is_multi && page_num > 0) {
        char hdr[DJVU_FMT_CAP];
        cstr_fmt(hdr, (isize)sizeof(hdr), "## Page %d\n\n", page_num);
        djvu_append_raw(st, str_from_cstr(hdr));
    }

    b32 emitted = 0;
    for (isize i = 0; i < (isize)tlen && !st->capped && !st->oom; ++i) {
        u8 c = txt[i];
        if (c == 0u) continue;
        if (c == '\r') {
            if (i + 1 < (isize)tlen && txt[i + 1] == '\n') continue;
            u8 nl = '\n';
            djvu_append_raw(st, str_make(&nl, 1));
        } else if (c == (u8)DJVU_ZONE_LINE) {
            u8 nl = '\n';
            djvu_append_raw(st, str_make(&nl, 1));
        } else if (c == (u8)DJVU_ZONE_PARA || c == (u8)DJVU_ZONE_REG || c == (u8)DJVU_ZONE_COL) {
            djvu_append_raw(st, STR("\n\n"));
        } else {
            djvu_append_raw(st, str_make(&c, 1));
            if (!ascii_is_space(c)) emitted = 1;
        }
    }
    if (emitted) st->has_txta = 1;
}

static void djvu_parse_page_chunks(DjvuParsed *st, const u8 *data, isize len, i32 page_num) {
    isize p = 0;
    while (p + DJVU_CHUNK_HDR_LEN <= len && !st->capped && !st->oom) {
        const u8 *cid = data + p;
        u32 csz = djvu_rd32_be(data + p + DJVU_FOURCC_LEN);
        p += DJVU_CHUNK_HDR_LEN;
        if ((isize)csz > len - p) break;

        if (mem_eq(cid, "INFO", DJVU_FOURCC_LEN) && (isize)csz >= DJVU_INFO_MIN_LEN && !st->has_info) {
            st->width = djvu_rd16_be(data + p + DJVU_INFO_W_OFF);
            st->height = djvu_rd16_be(data + p + DJVU_INFO_H_OFF);
            st->ver_minor = data[p + DJVU_INFO_MINOR_OFF];
            st->ver_major = data[p + DJVU_INFO_MAJOR_OFF];
            u16 dpi = djvu_rd16_le(data + p + DJVU_INFO_DPI_OFF);
            if (dpi == 0u || dpi > (u16)DJVU_MAX_DPI) dpi = (u16)DJVU_DEFAULT_DPI;
            st->dpi = dpi;
            st->has_info = 1;
        } else if (mem_eq(cid, "TXTa", DJVU_FOURCC_LEN)) {
            djvu_append_txta(st, data + p, (isize)csz, page_num);
        } else if (mem_eq(cid, "TXTz", DJVU_FOURCC_LEN)) {
            st->has_txtz = 1;
        }

        p += (isize)csz;
        if ((csz & 1u) != 0u && p < len) p++;
    }
}

static const char *djvu_basename(const char *path) {
    if (!path || !path[0]) return "DjVu Document";
    const char *last = path;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') last = p + 1;
    }
    return last[0] ? last : "DjVu Document";
}

static b32 djvu_extract_markdown(Arena *scratch, const char *path, Str raw, isize max_out_bytes,
                                 Str *out_md, b32 *out_capped, char *err, isize err_cap) {
    if (out_md) *out_md = STR_EMPTY;
    if (out_capped) *out_capped = 0;
    if (!scratch || !raw.data || raw.len < DJVU_MIN_FILE_LEN || !out_md ||
        !mem_eq(raw.data, kDjvuMagic, DJVU_SIG_LEN)) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid DjVu file");
        return 0;
    }

    const u8 *ftype = raw.data + DJVU_FORM_TYPE_OFF;
    b32 is_djvu = mem_eq(ftype, "DJVU", DJVU_FOURCC_LEN);
    b32 is_djvm = mem_eq(ftype, "DJVM", DJVU_FOURCC_LEN);
    if (!is_djvu && !is_djvm) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Unsupported DjVu form type");
        return 0;
    }

    u32 form_sz = djvu_rd32_be(raw.data + DJVU_FORM_SIZE_OFF);
    isize body_start = DJVU_MIN_FILE_LEN;
    isize body_end = raw.len;
    if (form_sz >= (u32)DJVU_FOURCC_LEN) {
        isize declared_end = (isize)DJVU_FORM_TYPE_OFF + (isize)form_sz;
        if (declared_end < body_end) body_end = declared_end;
    }

    DjvuParsed *st = arena_new(scratch, DjvuParsed);
    st->is_multi = is_djvm;
    st->max_out_bytes = (max_out_bytes > 0) ? max_out_bytes : DJVU_MAX_OUT_BYTES;

    if (is_djvu) {
        st->page_forms = 1;
        djvu_parse_page_chunks(st, raw.data + body_start, body_end - body_start, 1);
    } else {
        isize p = body_start;
        while (p + DJVU_CHUNK_HDR_LEN <= body_end && !st->capped && !st->oom) {
            const u8 *cid = raw.data + p;
            u32 csz = djvu_rd32_be(raw.data + p + DJVU_FOURCC_LEN);
            p += DJVU_CHUNK_HDR_LEN;
            if ((isize)csz > body_end - p) break;

            if (mem_eq(cid, "DIRM", DJVU_FOURCC_LEN) && (isize)csz >= DJVU_DIRM_MIN_LEN) {
                st->has_dirm = 1;
                st->is_bundled = ((raw.data[p] & DJVU_DIRM_BUNDLED_BIT) != 0u) ? 1 : 0;
                st->dirm_count = (i32)djvu_rd16_be(raw.data + p + 1);
            } else if (mem_eq(cid, "FORM", DJVU_FOURCC_LEN) && (isize)csz >= DJVU_FOURCC_LEN) {
                if (mem_eq(raw.data + p, "DJVU", DJVU_FOURCC_LEN) && st->page_forms < DJVU_MAX_PAGES) {
                    st->page_forms++;
                    djvu_parse_page_chunks(st, raw.data + p + DJVU_FOURCC_LEN,
                                           (isize)csz - DJVU_FOURCC_LEN, st->page_forms);
                }
            } else if (mem_eq(cid, "TXTa", DJVU_FOURCC_LEN)) {
                djvu_append_txta(st, raw.data + p, (isize)csz, 0);
            } else if (mem_eq(cid, "TXTz", DJVU_FOURCC_LEN)) {
                st->has_txtz = 1;
            }

            p += (isize)csz;
            if ((csz & 1u) != 0u && p < body_end) p++;
        }
    }

    if (st->oom) {
        xml_buf_free(&st->text_buf);
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory decoding DjVu");
        return 0;
    }

    XmlBuf md;
    mem_zero(&md, sizeof(md));
    const char *bname = djvu_basename(path);
    char line[DJVU_FMT_CAP];
    cstr_fmt(line, (isize)sizeof(line), "# %s\n\n", bname);
    (void)xml_buf_append_cstr(&md, line);

    i32 page_cnt = (st->page_forms > 0) ? st->page_forms : st->dirm_count;
    if (page_cnt <= 0) page_cnt = 1;
    if (st->is_multi && st->has_dirm) {
        cstr_fmt(line, (isize)sizeof(line), "- **Pages:** %d (%s)\n",
                 page_cnt, st->is_bundled ? "bundled" : "indirect");
    } else {
        cstr_fmt(line, (isize)sizeof(line), "- **Pages:** %d\n", page_cnt);
    }
    (void)xml_buf_append_cstr(&md, line);

    if (st->has_info && st->width > 0u && st->height > 0u) {
        cstr_fmt(line, (isize)sizeof(line), "- **Page Size:** %u x %u px\n",
                 (u32)st->width, (u32)st->height);
        (void)xml_buf_append_cstr(&md, line);
    }
    if (st->has_info && st->dpi > 0u) {
        cstr_fmt(line, (isize)sizeof(line), "- **Resolution:** %u DPI\n", (u32)st->dpi);
        (void)xml_buf_append_cstr(&md, line);
    }
    if (st->has_info && (st->ver_major > 0u || st->ver_minor > 0u)) {
        cstr_fmt(line, (isize)sizeof(line), "- **Format Version:** %u.%u\n",
                 (u32)st->ver_major, (u32)st->ver_minor);
        (void)xml_buf_append_cstr(&md, line);
    }

    (void)xml_buf_append_cstr(&md, "\n---\n\n");
    if (st->has_txta && st->text_buf.len > 0) {
        (void)xml_buf_append_raw(&md, str_make(st->text_buf.data, st->text_buf.len));
    } else {
        (void)xml_buf_append_cstr(&md,
                                  "This DjVu file contains scanned pages without plain embedded text.");
    }

    while (md.len > 0 && ascii_is_space(md.data[md.len - 1])) {
        md.len--;
        md.data[md.len] = 0u;
    }

    *out_md = (md.len > 0) ? str_clone(scratch, str_make(md.data, md.len)) : STR_EMPTY;
    if (out_capped) *out_capped = st->capped;
    xml_buf_free(&md);
    xml_buf_free(&st->text_buf);
    return 1;
}

static b32 codec_djvu_probe(const char *path, Str head_bytes) {
    (void)path;
    if (head_bytes.len < DJVU_MIN_FILE_LEN) return 0;
    if (!mem_eq(head_bytes.data, kDjvuMagic, DJVU_SIG_LEN)) return 0;
    const u8 *ft = head_bytes.data + DJVU_FORM_TYPE_OFF;
    return mem_eq(ft, "DJVU", DJVU_FOURCC_LEN) || mem_eq(ft, "DJVM", DJVU_FOURCC_LEN);
}

static b32 codec_djvu_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;
    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, DJVU_MAX_IMPORT_BYTES, DJVU_PREVIEW_READ_CAP, &fv)) {
        return 0;
    }
    ArenaTemp scratch = scratch_begin(0, 0);
    Str md = STR_EMPTY;
    b32 capped = 0;
    b32 ok = djvu_extract_markdown(scratch.arena, path, fv.bytes, DJVU_PREVIEW_OUT_CAP, &md, &capped, 0, 0);
    if (ok) note_codec_format_preview_from_str(STR("DjVu"), md, out_meta, capped);
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}

static b32 codec_djvu_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc) return 0;
    Str md = STR_EMPTY;
    if (!djvu_extract_markdown(ctx->scratch, ctx->path, ctx->raw_bytes, DJVU_MAX_OUT_BYTES,
                               &md, 0, ctx->err, ctx->err_cap)) {
        return 0;
    }
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang = SYN_LANG_MARKDOWN;
    ctx->out_view = VIEW_MD_HYBRID;
    ctx->out_paper_a4 = 0;
    ctx->out_margin_l_in = 1.0f;
    ctx->out_margin_r_in = 1.0f;
    return 1;
}
