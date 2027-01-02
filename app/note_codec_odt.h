#pragma once

/*
 * app/note_codec_odt.h — Pure-C11 OpenDocument Text (.odt, ODF 1.2) Format Codec.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 * Full import (styles.xml + content.xml + Pictures + annotations) & ODF 1.2 export.
 */

#include "base/base_zip.h"
#include "base/base_xml.h"
#include "app/note_prose_ir.h"
#include "app/note_codec.h"

enum {
    ODT_MAX_IMPORT_BYTES  = 64 * 1024 * 1024, ODT_MAX_XML_BYTES     = 32 * 1024 * 1024, ODT_PREVIEW_MAX_XML   = 4 * 1024 * 1024,
    ODT_PREVIEW_TEXT_LIM  = 2048,             ODT_PREVIEW_LINE_LIM  = 24,               ODT_ZIP_SIG_LEN       = 4,
    ODT_MAX_ATTRS         = 32,               ODT_MAX_STYLES        = 256,              ODT_MAX_FONTS         = 32,
    ODT_STYLE_INHERIT_MAX = 6,                ODT_SPAN_STACK_MAX    = 16,               ODT_LIST_MAX_DEPTH    = 8,
    ODT_MAX_SPACE_REPEAT  = 256,              ODT_MAX_EXPORT_IMGS   = 128,              ODT_FMT_TMP_CAP       = 256,
    ODT_BOLD_WEIGHT_MIN   = 600,              ODT_INLINE_MASK_COUNT = 64,               ODT_INLINE_STYLE_MASK = 0x3Fu,
    ODT_HEAD_COUNT        = 6,                ODT_STYLE_MARKER_CNT  = 6,                ODT_UNIT_COUNT        = 5,
    ODT_MIME_EXT_COUNT    = 7,                ODT_MONO_KEY_COUNT    = 8,                ODT_ALIGN_KEY_COUNT   = 6,
    ODT_ALIGN_VAR_COUNT   = 3,                ODT_PNG_SIG_LEN       = 4,                ODT_JPG_SIG_LEN       = 3,
    ODT_GIF_SIG_LEN       = 4,                ODT_PNG_B0            = 0x89u,            ODT_JPG_B0            = 0xFFu,
    ODT_JPG_B1            = 0xD8u,            ODT_JPG_B2            = 0xFFu,            ODT_ZIP_STORE         = 0,
    ODT_ZIP_DEFLATE       = 1,                ODT_HSTYLE_CAP        = 24,               ODT_ANN_NONE          = 0,
    ODT_ANN_BODY          = 1,                ODT_ANN_CREATOR       = 2,                ODT_ANN_PARA          = 3,
    ODT_ST_BOLD           = 1u << 0,          ODT_ST_ITALIC         = 1u << 1,          ODT_ST_UNDER          = 1u << 2,
    ODT_ST_STRIKE         = 1u << 3,          ODT_ST_HIGHLIGHT      = 1u << 4,          ODT_ST_CODE           = 1u << 5,
    ODT_ST_PAGE_BREAK     = 1u << 6,          ODT_ST_QUOTE          = 1u << 7,          ODT_ST_HR             = 1u << 8,
    ODT_ST_ALIGN_SET      = 1u << 9,          ODT_ST_LIST_NUM       = 1u << 10,
};

static const f32 ODT_DEFAULT_MARGIN = 1.0f, ODT_MARGIN_MIN_IN = 0.25f, ODT_MARGIN_MAX_IN = 3.0f;
static const f32 ODT_A4_WIDTH_MIN_IN = 7.5f, ODT_A4_WIDTH_MAX_IN = 8.38f;

typedef struct { Str ns, name, value; } OdtAttr;
typedef struct { XmlReader r; XmlTok peek; b32 has_peek, eof; } OdtXmlStream;
typedef struct { Str name, parent; u32 flags; NoteProseAlign align; } OdtStyleDef;
typedef struct { u32 added; b32 opened; } OdtSpanFrame;
typedef struct { Str zip_path, mime; const NoteAsset *asset; } OdtExportImg;

typedef struct {
    b32 active, is_h, prefixed, has_content, prev_sp, in_link;
    i32 heading_lvl, span_depth;
    u32 flags, inline_flags;
    NoteProseAlign align;
    Str link_href;
    OdtSpanFrame spans[ODT_SPAN_STACK_MAX];
} OdtBlkState;

typedef struct {
    b32 active, in_cell, cell_has_p;
    i32 cell_repeat, row_idx, col_idx, hdr_cols;
    isize cell_starts[PROSE_TBL_MAX_COLS], cell_lens[PROSE_TBL_MAX_COLS];
} OdtTblState;

typedef struct {
    Arena *scratch;
    NoteCodecImportCtx *ctx;
    const ZipArchive *za;
    OdtStyleDef *styles;
    Str *mono_fonts;
    OdtAttr *attrs;
    XmlBuf md, cell_buf, ann_author, ann_text;
    i64 cur_line, ann_line;
    i32 style_count, mono_count, cur_col, skip_depth, list_depth, ann_state, ann_col, list_cnt[ODT_LIST_MAX_DEPTH];
    b32 has_output, need_blank, in_body, in_code_fence, list_first_p, ann_has_p, list_ord[ODT_LIST_MAX_DEPTH];
    OdtBlkState blk;
    OdtTblState tbl;
} OdtImportState;

typedef struct {
    Arena *scratch;
    const NoteCodecExportCtx *ctx;
    XmlBuf body;
    u64 used_span_mask;
    OdtExportImg *imgs;
    b32 *comment_emitted;
    i32 img_count, list_depth, table_seq;
    b32 list_ord[ODT_LIST_MAX_DEPTH];
} OdtExportState;

/* ---- Buffer, Unit, MIME & XML Stream Helpers ---- */

static b32 odt_buf_char(XmlBuf *b, u8 ch) { return xml_buf_append_raw(b, str_make(&ch, 1)); }
static b32 odt_tag_is(const XmlTok *t, Str ns, Str name) { return str_eq(t->name, name) && (ns.len == 0 || str_eq(t->ns, ns)); }

static b32 odt_buf_fmt(XmlBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static b32 odt_buf_fmt(XmlBuf *b, const char *fmt, ...) {
    char tmp[ODT_FMT_TMP_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    return xml_buf_append_raw(b, str_make(tmp, sb.len));
}

static b32 odt_xml_next(OdtXmlStream *xs, XmlTok *out) {
    if (xs->has_peek) {
        *out = xs->peek;
        xs->has_peek = 0;
        return 1;
    }
    if (!xs->eof && xml_next(&xs->r, out)) return 1;
    xs->eof = 1;
    return 0;
}

static i32 odt_xml_read_attrs(OdtXmlStream *xs, OdtAttr *attrs, i32 cap) {
    i32 count = 0;
    XmlTok tok;
    while (xml_next(&xs->r, &tok)) {
        if (tok.kind != XML_ATTR) {
            xs->peek = tok;
            xs->has_peek = 1;
            return count;
        }
        if (count < cap) attrs[count++] = (OdtAttr){ tok.ns, tok.name, tok.value };
    }
    xs->eof = 1;
    return count;
}

static Str odt_attr_get(const OdtAttr *a, i32 n, Str ns, Str name) {
    for (i32 i = 0; i < n; ++i) if (str_eq(a[i].name, name) && (ns.len == 0 || str_eq(a[i].ns, ns))) return a[i].value;
    return STR_EMPTY;
}
static b32 odt_zip_get(const ZipArchive *za, Str name, Arena *a, isize cap, Str *out) {
    const ZipEntry *e = zip_find(za, name);
    return e && zip_extract(za, e, a, a, cap, out);
}
static b32 odt_parse_length_in(Str val, f32 *out_in) {
    static const char *kUnits[ODT_UNIT_COUNT] = { "in", "cm", "mm", "pt", "pc" };
    static const f64   kDivs[ODT_UNIT_COUNT]  = { 1.0, 2.54, 25.4, 72.0, 6.0 };
    Str s = str_trim(val);
    isize p = (s.len > 0 && (s.data[0] == '+' || s.data[0] == '-')) ? 1 : 0;
    while (p < s.len && (ascii_is_digit(s.data[p]) || s.data[p] == '.')) p++;
    f64 num = 0.0;
    if (p <= 0 || !str_parse_f64(str_slice(s, 0, p), &num)) return 0;
    Str u = str_trim(str_slice(s, p, s.len));
    for (i32 i = 0; i < ODT_UNIT_COUNT; ++i) {
        if (str_eq_nocase(u, str_from_cstr(kUnits[i]))) {
            if (out_in) *out_in = (f32)(num / kDivs[i]);
            return 1;
        }
    }
    return 0;
}

static b32 odt_is_mono_name(Str s) {
    static const char *kKeys[ODT_MONO_KEY_COUNT] = { "mono", "courier", "consolas", "fixed", "menlo", "code", "preformatted", "source_20_text" };
    for (i32 i = 0; s.len > 0 && i < ODT_MONO_KEY_COUNT; ++i) if (str_contains_nocase(s, str_from_cstr(kKeys[i]))) return 1;
    return 0;
}
static Str odt_basename(Str path) {
    isize last = IDX_NONE;
    for (isize i = 0; i < path.len; ++i) if (path.data[i] == '/' || path.data[i] == '\\') last = i;
    return (last >= 0 && last + 1 < path.len) ? str_slice(path, last + 1, path.len) : path;
}
static Str odt_guess_mime(Str name, Str b) {
    static const char *kExts[ODT_MIME_EXT_COUNT]  = { ".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".bmp" };
    static const char *kMimes[ODT_MIME_EXT_COUNT] = { "image/png", "image/jpeg", "image/jpeg", "image/gif", "image/webp", "image/svg+xml", "image/bmp" };
    for (i32 i = 0; i < ODT_MIME_EXT_COUNT; ++i) if (str_ends_with_nocase(name, str_from_cstr(kExts[i]))) return str_from_cstr(kMimes[i]);
    if (b.len >= ODT_PNG_SIG_LEN && b.data[0] == (u8)ODT_PNG_B0 && b.data[1] == 'P' && b.data[2] == 'N' && b.data[ODT_JPG_SIG_LEN] == 'G') return STR("image/png");
    if (b.len >= ODT_JPG_SIG_LEN && b.data[0] == (u8)ODT_JPG_B0 && b.data[1] == (u8)ODT_JPG_B1 && b.data[2] == (u8)ODT_JPG_B2) return STR("image/jpeg");
    if (b.len >= ODT_GIF_SIG_LEN && mem_eq(b.data, "GIF8", (usize)ODT_GIF_SIG_LEN)) return STR("image/gif");
    return STR("application/octet-stream");
}

/* ---- Style Table & Page Layout Parsing ---- */

static b32 odt_font_is_mono(const OdtImportState *st, Str fn) {
    if (odt_is_mono_name(fn)) return 1;
    for (i32 i = 0; i < st->mono_count; ++i) if (str_eq_nocase(st->mono_fonts[i], fn)) return 1;
    return 0;
}

static void odt_style_resolve(const OdtImportState *st, Str name, u32 *out_fl, NoteProseAlign *out_al) {
    u32 flags = 0u;
    NoteProseAlign align = PROSE_ALIGN_LEFT;
    b32 al_set = 0;
    for (i32 depth = 0; depth < ODT_STYLE_INHERIT_MAX && name.len > 0; ++depth) {
        const OdtStyleDef *d = 0;
        for (i32 i = 0; i < st->style_count && !d; ++i) if (str_eq(st->styles[i].name, name)) d = &st->styles[i];
        if (!d) {
            if (odt_is_mono_name(name)) flags |= ODT_ST_CODE;
            if (str_contains_nocase(name, STR("quot"))) flags |= ODT_ST_QUOTE;
            break;
        }
        flags |= d->flags;
        if (!al_set && (d->flags & ODT_ST_ALIGN_SET) != 0u) {
            align = d->align;
            al_set = 1;
        }
        name = d->parent;
    }
    if (out_fl) *out_fl = flags;
    if (out_al) *out_al = align;
}

static void odt_parse_styles_doc(OdtImportState *st, Str xml, b32 stop_at_body) {
    static const char *kAlKeys[ODT_ALIGN_KEY_COUNT] = { "center", "end", "right", "justify", "start", "left" };
    static const NoteProseAlign kAlVals[ODT_ALIGN_KEY_COUNT] = {
        PROSE_ALIGN_CENTER, PROSE_ALIGN_RIGHT, PROSE_ALIGN_RIGHT, PROSE_ALIGN_JUSTIFY, PROSE_ALIGN_LEFT, PROSE_ALIGN_LEFT,
    };
    OdtXmlStream xs = {0};
    xml_reader_init(&xs.r, xml.data, xml.len);
    XmlTok tok;
    OdtStyleDef *cur = 0;
    while (odt_xml_next(&xs, &tok)) {
        if (tok.kind == XML_CLOSE_TAG) {
            if (odt_tag_is(&tok, STR("style"), STR("style")) || odt_tag_is(&tok, STR("text"), STR("list-style"))) cur = 0;
            continue;
        }
        if (tok.kind != XML_OPEN_TAG && tok.kind != XML_SELF_CLOSE_TAG) continue;
        i32 ac = odt_xml_read_attrs(&xs, st->attrs, ODT_MAX_ATTRS);
        const OdtAttr *a = st->attrs;
        if (stop_at_body && odt_tag_is(&tok, STR("office"), STR("body"))) break;
        if (odt_tag_is(&tok, STR("style"), STR("font-face"))) {
            Str fn = odt_attr_get(a, ac, STR("style"), STR("name"));
            if (fn.len > 0 && st->mono_count < ODT_MAX_FONTS &&
                (str_eq_nocase(odt_attr_get(a, ac, STR("style"), STR("font-pitch")), STR("fixed")) ||
                 odt_is_mono_name(fn) || odt_is_mono_name(odt_attr_get(a, ac, STR("svg"), STR("font-family"))))) {
                st->mono_fonts[st->mono_count++] = fn;
            }
        } else if (odt_tag_is(&tok, STR("style"), STR("page-layout-properties")) && st->ctx) {
            f32 v = 0.0f;
            if (odt_parse_length_in(odt_attr_get(a, ac, STR("fo"), STR("page-width")), &v) && v >= ODT_A4_WIDTH_MIN_IN) st->ctx->out_paper_a4 = (v < ODT_A4_WIDTH_MAX_IN) ? 1 : 0;
            if (odt_parse_length_in(odt_attr_get(a, ac, STR("fo"), STR("margin-left")), &v) && v >= ODT_MARGIN_MIN_IN && v <= ODT_MARGIN_MAX_IN) st->ctx->out_margin_l_in = v;
            if (odt_parse_length_in(odt_attr_get(a, ac, STR("fo"), STR("margin-right")), &v) && v >= ODT_MARGIN_MIN_IN && v <= ODT_MARGIN_MAX_IN) st->ctx->out_margin_r_in = v;
        } else if (odt_tag_is(&tok, STR("style"), STR("style")) || odt_tag_is(&tok, STR("text"), STR("list-style"))) {
            Str nm = odt_attr_get(a, ac, STR("style"), STR("name"));
            OdtStyleDef *d = 0;
            for (i32 i = 0; nm.len > 0 && i < st->style_count && !d; ++i) if (str_eq(st->styles[i].name, nm)) d = &st->styles[i];
            if (!d && nm.len > 0 && st->style_count < ODT_MAX_STYLES) {
                d = &st->styles[st->style_count++];
                mem_zero(d, sizeof(*d));
                d->name = nm;
                if (odt_is_mono_name(nm)) d->flags |= ODT_ST_CODE;
                if (str_contains_nocase(nm, STR("quot"))) d->flags |= ODT_ST_QUOTE;
            }
            Str par = odt_attr_get(a, ac, STR("style"), STR("parent-style-name"));
            if (d && par.len > 0) d->parent = par;
            cur = (tok.kind == XML_SELF_CLOSE_TAG) ? 0 : d;
        } else if (cur && odt_tag_is(&tok, STR("style"), STR("text-properties"))) {
            Str fw = odt_attr_get(a, ac, STR("fo"), STR("font-weight"));
            Str fs = odt_attr_get(a, ac, STR("fo"), STR("font-style"));
            Str ul = odt_attr_get(a, ac, STR("style"), STR("text-underline-style"));
            Str lt = odt_attr_get(a, ac, STR("style"), STR("text-line-through-style"));
            Str bg = odt_attr_get(a, ac, STR("fo"), STR("background-color"));
            i64 num = 0;
            if (fw.len > 0 && (str_eq_nocase(fw, STR("bold")) || (str_parse_i64(fw, &num) && num >= ODT_BOLD_WEIGHT_MIN))) cur->flags |= ODT_ST_BOLD;
            if (str_eq_nocase(fs, STR("italic")) || str_eq_nocase(fs, STR("oblique"))) cur->flags |= ODT_ST_ITALIC;
            if (ul.len > 0 && !str_eq_nocase(ul, STR("none"))) cur->flags |= ODT_ST_UNDER;
            if (lt.len > 0 && !str_eq_nocase(lt, STR("none"))) cur->flags |= ODT_ST_STRIKE;
            if (bg.len > 0 && !str_eq_nocase(bg, STR("transparent")) && !str_eq_nocase(bg, STR("none"))) cur->flags |= ODT_ST_HIGHLIGHT;
            if (odt_font_is_mono(st, odt_attr_get(a, ac, STR("style"), STR("font-name"))) ||
                odt_font_is_mono(st, odt_attr_get(a, ac, STR("fo"), STR("font-family")))) cur->flags |= ODT_ST_CODE;
        } else if (cur && odt_tag_is(&tok, STR("style"), STR("paragraph-properties"))) {
            Str al = odt_attr_get(a, ac, STR("fo"), STR("text-align"));
            for (i32 i = 0; al.len > 0 && i < ODT_ALIGN_KEY_COUNT; ++i) {
                if (str_eq_nocase(al, str_from_cstr(kAlKeys[i]))) {
                    cur->align = kAlVals[i];
                    cur->flags |= ODT_ST_ALIGN_SET;
                    break;
                }
            }
            if (str_eq_nocase(odt_attr_get(a, ac, STR("fo"), STR("break-before")), STR("page"))) cur->flags |= ODT_ST_PAGE_BREAK;
            Str bb = odt_attr_get(a, ac, STR("fo"), STR("border-bottom"));
            if (bb.len > 0 && !str_eq_nocase(bb, STR("none"))) cur->flags |= ODT_ST_HR;
        } else if (cur && odt_tag_is(&tok, STR("text"), STR("list-level-style-number")) && !str_eq_nocase(odt_attr_get(a, ac, STR("style"), STR("num-format")), STR("none"))) cur->flags |= ODT_ST_LIST_NUM;
    }
}

/* ---- ODT Importer (content.xml -> Markdown + Assets + Annotations) ---- */

static void odt_imp_emit(OdtImportState *st, Str s) {
    if (s.len <= 0 || !s.data) return;
    if (st->tbl.in_cell) {
        for (isize i = 0; i < s.len; ++i) {
            u8 c = s.data[i];
            if (c == '\n' || c == '\r' || c == '\t') odt_buf_char(&st->cell_buf, ' ');
            else if (c == '|') xml_buf_append_cstr(&st->cell_buf, "\\|");
            else odt_buf_char(&st->cell_buf, c);
        }
        return;
    }
    xml_buf_append_raw(&st->md, s);
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '\n') {
            st->cur_line++;
            st->cur_col = 0;
        } else {
            st->cur_col++;
        }
    }
}

static void odt_imp_markers(OdtImportState *st, u32 fl, b32 closing) {
    static const u32   kBits[ODT_STYLE_MARKER_CNT]  = { ODT_ST_BOLD, ODT_ST_ITALIC, ODT_ST_UNDER, ODT_ST_STRIKE, ODT_ST_HIGHLIGHT, ODT_ST_CODE };
    static const char *kOpen[ODT_STYLE_MARKER_CNT]  = { "**", "*", "<u>",  "~~", "==", "`" };
    static const char *kClose[ODT_STYLE_MARKER_CNT] = { "**", "*", "</u>", "~~", "==", "`" };
    for (i32 k = 0; k < ODT_STYLE_MARKER_CNT; ++k) {
        i32 idx = closing ? (ODT_STYLE_MARKER_CNT - 1 - k) : k;
        if ((fl & kBits[idx]) != 0u) odt_imp_emit(st, str_from_cstr(closing ? kClose[idx] : kOpen[idx]));
    }
}

static void odt_imp_push_span(OdtImportState *st, u32 fl) {
    fl &= (u32)ODT_INLINE_STYLE_MASK;
    if (fl == 0u || st->blk.span_depth >= ODT_SPAN_STACK_MAX) return;
    u32 added = fl & ~st->blk.inline_flags;
    st->blk.spans[st->blk.span_depth++] = (OdtSpanFrame){ added, 0 };
    st->blk.inline_flags |= added;
}
static void odt_imp_close_link(OdtImportState *st) {
    if (!st->blk.in_link) return;
    odt_imp_emit(st, STR("]("));
    odt_imp_emit(st, st->blk.link_href);
    odt_imp_emit(st, STR(")"));
    st->blk.in_link = 0;
    st->blk.link_href = STR_EMPTY;
}
static void odt_imp_sep(OdtImportState *st, b32 blank_sep) {
    if (st->has_output && (blank_sep || st->need_blank)) odt_imp_emit(st, STR("\n"));
    st->need_blank = 0;
    st->has_output = 1;
}
static void odt_imp_close_code(OdtImportState *st) {
    if (!st->in_code_fence) return;
    odt_imp_emit(st, STR("```\n"));
    st->in_code_fence = 0;
    st->need_blank = 1;
}
static void odt_imp_flush(OdtImportState *st, b32 emit_spans) {
    if (!st->blk.prefixed && !st->tbl.in_cell && !st->in_code_fence) {
        st->blk.prefixed = 1;
        if (st->list_depth > 0) {
            odt_imp_sep(st, 0);
            i32 ind = st->list_first_p ? ((st->list_depth - 1) * 2) : (st->list_depth * 2);
            for (i32 i = 0; i < ind; ++i) odt_imp_emit(st, STR(" "));
            if (st->list_first_p) {
                if (st->list_ord[st->list_depth - 1]) {
                    char nb[ODT_HSTYLE_CAP];
                    cstr_fmt(nb, ODT_HSTYLE_CAP, "%d. ", i32_max(1, st->list_cnt[st->list_depth - 1]));
                    odt_imp_emit(st, str_from_cstr(nb));
                } else odt_imp_emit(st, STR("- "));
            }
            st->list_first_p = 0;
        } else {
            odt_imp_sep(st, 1);
            if (st->blk.align == PROSE_ALIGN_CENTER) odt_imp_emit(st, STR("<!-- align:center -->\n"));
            else if (st->blk.align == PROSE_ALIGN_RIGHT) odt_imp_emit(st, STR("<!-- align:right -->\n"));
            else if (st->blk.align == PROSE_ALIGN_JUSTIFY) odt_imp_emit(st, STR("<!-- align:justify -->\n"));
            if (st->blk.is_h) {
                for (i32 i = 0; i < st->blk.heading_lvl; ++i) odt_imp_emit(st, STR("#"));
                odt_imp_emit(st, STR(" "));
            } else if ((st->blk.flags & ODT_ST_QUOTE) != 0u) odt_imp_emit(st, STR("> "));
        }
    }
    for (i32 i = 0; emit_spans && !st->in_code_fence && i < st->blk.span_depth; ++i) {
        if (!st->blk.spans[i].opened && st->blk.spans[i].added != 0u) {
            odt_imp_markers(st, st->blk.spans[i].added, 0);
            st->blk.spans[i].opened = 1;
        }
    }
}

static void odt_imp_start_block(OdtImportState *st, b32 is_h, i32 lvl, Str sname) {
    u32 fl = 0u;
    NoteProseAlign al = PROSE_ALIGN_LEFT;
    odt_style_resolve(st, sname, &fl, &al);
    st->blk = (OdtBlkState){ .active = 1, .is_h = is_h, .heading_lvl = is_h ? i32_clamp(1, lvl, PROSE_MAX_HEAD_LVL) : 0, .flags = fl, .align = al };
    if (st->tbl.in_cell) {
        if (st->tbl.cell_has_p) odt_imp_emit(st, STR(" "));
        st->tbl.cell_has_p = 1;
        return;
    }
    if (!is_h && st->list_depth == 0 && (fl & ODT_ST_CODE) != 0u && (fl & (ODT_ST_PAGE_BREAK | ODT_ST_HR)) == 0u) {
        if (!st->in_code_fence) {
            odt_imp_sep(st, 1);
            odt_imp_emit(st, STR("```\n"));
            st->in_code_fence = 1;
        }
        return;
    }
    odt_imp_close_code(st);
    if ((fl & ODT_ST_PAGE_BREAK) != 0u) {
        odt_imp_sep(st, 1);
        odt_imp_emit(st, STR("<!-- pagebreak -->\n"));
        st->need_blank = 1;
    }
    if (!is_h && (fl & ODT_ST_QUOTE) == 0u) odt_imp_push_span(st, fl);
}

static void odt_imp_end_block(OdtImportState *st) {
    if (!st->blk.active) return;
    while (st->blk.span_depth > 0) {
        OdtSpanFrame fr = st->blk.spans[--st->blk.span_depth];
        if (fr.opened) odt_imp_markers(st, fr.added, 1);
    }
    odt_imp_close_link(st);
    if (!st->tbl.in_cell) {
        if ((st->blk.flags & ODT_ST_HR) != 0u && !st->blk.has_content && !st->blk.is_h && st->list_depth == 0) {
            odt_imp_sep(st, 1);
            odt_imp_emit(st, STR("---\n"));
            st->need_blank = 1;
        } else if ((st->blk.flags & ODT_ST_PAGE_BREAK) != 0u && !st->blk.has_content) {
            st->need_blank = 1;
        } else if (st->blk.has_content || st->in_code_fence) {
            odt_imp_emit(st, STR("\n"));
            if (!st->in_code_fence && st->list_depth == 0) st->need_blank = 1;
        }
    }
    st->blk.active = 0;
}

static void odt_imp_on_open(OdtImportState *st, const XmlTok *tok, const OdtAttr *a, i32 ac) {
    if (odt_tag_is(tok, STR("office"), STR("text"))) {
        st->in_body = 1;
        return;
    }
    if (!st->in_body || (st->skip_depth > 0 && ++st->skip_depth)) return;
    if (odt_tag_is(tok, STR("text"), STR("tracked-changes")) || odt_tag_is(tok, STR("text"), STR("sequence-decls")) ||
        odt_tag_is(tok, STR("text"), STR("user-field-decls")) || odt_tag_is(tok, STR("text"), STR("variable-decls")) ||
        odt_tag_is(tok, STR("svg"), STR("desc")) || odt_tag_is(tok, STR("draw"), STR("object-ole"))) {
        st->skip_depth = 1;
    } else if (odt_tag_is(tok, STR("office"), STR("annotation"))) {
        st->ann_state = ODT_ANN_BODY;
        st->ann_has_p = 0;
        st->ann_line = st->cur_line;
        st->ann_col = st->cur_col;
        st->ann_author.len = 0;
        st->ann_text.len = 0;
    } else if (st->ann_state != ODT_ANN_NONE) {
        if (odt_tag_is(tok, STR("dc"), STR("creator"))) st->ann_state = ODT_ANN_CREATOR;
        else if (odt_tag_is(tok, STR("text"), STR("p"))) {
            if (st->ann_has_p && st->ann_text.len > 0) odt_buf_char(&st->ann_text, ' ');
            st->ann_has_p = 1;
            st->ann_state = ODT_ANN_PARA;
        }
    } else if (odt_tag_is(tok, STR("table"), STR("table"))) {
        odt_imp_close_code(st);
        st->tbl = (OdtTblState){ .active = 1 };
        st->cell_buf.len = 0;
    } else if (st->tbl.active && odt_tag_is(tok, STR("table"), STR("table-row"))) {
        st->tbl.col_idx = 0;
        st->cell_buf.len = 0;
    } else if (st->tbl.active && odt_tag_is(tok, STR("table"), STR("table-cell"))) {
        i64 rep = 1;
        (void)str_parse_i64(odt_attr_get(a, ac, STR("table"), STR("number-columns-repeated")), &rep);
        st->tbl.in_cell = 1;
        st->tbl.cell_has_p = 0;
        st->tbl.cell_repeat = (i32)i64_clamp(1, rep, (i64)ODT_MAX_SPACE_REPEAT);
        if (st->tbl.col_idx < PROSE_TBL_MAX_COLS) st->tbl.cell_starts[st->tbl.col_idx] = st->cell_buf.len;
    } else if (odt_tag_is(tok, STR("text"), STR("list"))) {
        odt_imp_close_code(st);
        if (st->list_depth < ODT_LIST_MAX_DEPTH) {
            Str lsn = odt_attr_get(a, ac, STR("text"), STR("style-name"));
            u32 lfl = 0u;
            if (lsn.len > 0) odt_style_resolve(st, lsn, &lfl, 0);
            st->list_ord[st->list_depth] = (lsn.len > 0) ? ((lfl & ODT_ST_LIST_NUM) != 0u) : (st->list_depth > 0 ? st->list_ord[st->list_depth - 1] : 0);
            st->list_cnt[st->list_depth] = 0;
            st->list_depth++;
        }
    } else if (odt_tag_is(tok, STR("text"), STR("list-item"))) {
        st->list_first_p = 1;
        if (st->list_depth > 0 && st->list_ord[st->list_depth - 1]) st->list_cnt[st->list_depth - 1]++;
    } else if (odt_tag_is(tok, STR("text"), STR("h")) || odt_tag_is(tok, STR("text"), STR("p"))) {
        i64 lvl = 1;
        b32 is_h = (tok->name.data[0] == 'h');
        if (is_h) (void)str_parse_i64(odt_attr_get(a, ac, STR("text"), STR("outline-level")), &lvl);
        odt_imp_start_block(st, is_h, (i32)lvl, odt_attr_get(a, ac, STR("text"), STR("style-name")));
    } else if (odt_tag_is(tok, STR("text"), STR("span")) && st->blk.active) {
        u32 fl = 0u;
        odt_style_resolve(st, odt_attr_get(a, ac, STR("text"), STR("style-name")), &fl, 0);
        odt_imp_push_span(st, fl);
    } else if (odt_tag_is(tok, STR("text"), STR("a")) && st->blk.active && !st->blk.in_link) {
        odt_imp_flush(st, 1);
        st->blk.link_href = xml_unescape(st->scratch, odt_attr_get(a, ac, STR("xlink"), STR("href")));
        st->blk.in_link = 1;
        odt_imp_emit(st, STR("["));
        st->blk.has_content = 1;
    } else if ((odt_tag_is(tok, STR("text"), STR("s")) || odt_tag_is(tok, STR("text"), STR("tab"))) && st->blk.active) {
        odt_imp_flush(st, 1);
        i64 cnt = 1;
        if (tok->name.data[0] == 't') odt_imp_emit(st, STR("\t"));
        else {
            (void)str_parse_i64(odt_attr_get(a, ac, STR("text"), STR("c")), &cnt);
            for (i32 i = 0; i < (i32)i64_clamp(1, cnt, (i64)ODT_MAX_SPACE_REPEAT); ++i) odt_imp_emit(st, STR(" "));
        }
        st->blk.has_content = 1;
        st->blk.prev_sp = 1;
    } else if (odt_tag_is(tok, STR("text"), STR("line-break")) && st->blk.active) {
        odt_imp_emit(st, st->tbl.in_cell ? STR(" ") : STR("\n"));
        st->blk.prev_sp = 1;
    } else if (odt_tag_is(tok, STR("draw"), STR("image")) && st->blk.active && st->za && st->ctx) {
        Str raw = odt_attr_get(a, ac, STR("xlink"), STR("href"));
        if (raw.len <= 0) return;
        ArenaTemp tmp = arena_temp_begin(st->scratch);
        Str href = xml_unescape(st->scratch, raw);
        if (str_starts_with(href, STR("./"))) href = str_slice(href, 2, href.len);
        Str img = STR_EMPTY;
        if (odt_zip_get(st->za, href, st->scratch, CODEC_ASSET_MAX_ITEM_BYTES, &img) && img.len > 0) {
            Str aname = odt_basename(href);
            if (aname.len > 0 && note_asset_store_add(st->ctx->assets, aname, odt_guess_mime(aname, img), img.data, img.len)) {
                odt_imp_flush(st, 0);
                odt_imp_emit(st, STR("![image](asset://"));
                odt_imp_emit(st, aname);
                odt_imp_emit(st, STR(")"));
                st->blk.has_content = 1;
                st->blk.prev_sp = 0;
            }
        }
        arena_temp_end(tmp);
    }
}

static void odt_imp_on_close(OdtImportState *st, const XmlTok *tok) {
    if (!st->in_body || (st->skip_depth > 0 && (--st->skip_depth >= 0))) return;
    if (odt_tag_is(tok, STR("office"), STR("text"))) {
        odt_imp_close_code(st);
        st->in_body = 0;
    } else if (st->ann_state != ODT_ANN_NONE) {
        if (odt_tag_is(tok, STR("dc"), STR("creator")) || odt_tag_is(tok, STR("text"), STR("p"))) st->ann_state = ODT_ANN_BODY;
        else if (odt_tag_is(tok, STR("office"), STR("annotation"))) {
            Str auth = st->ann_author.len > 0 ? str_make(st->ann_author.data, st->ann_author.len) : STR_EMPTY;
            Str text = st->ann_text.len > 0 ? str_make(st->ann_text.data, st->ann_text.len) : STR_EMPTY;
            note_codec_ctx_add_comment(st->ctx, st->ann_line, st->ann_col, st->ann_col, auth, text);
            st->ann_state = ODT_ANN_NONE;
        }
    } else if (odt_tag_is(tok, STR("text"), STR("span")) && st->blk.active && st->blk.span_depth > 0) {
        OdtSpanFrame fr = st->blk.spans[--st->blk.span_depth];
        if (fr.opened) odt_imp_markers(st, fr.added, 1);
        st->blk.inline_flags &= ~fr.added;
    } else if (odt_tag_is(tok, STR("text"), STR("a"))) odt_imp_close_link(st);
    else if (odt_tag_is(tok, STR("text"), STR("h")) || odt_tag_is(tok, STR("text"), STR("p"))) odt_imp_end_block(st);
    else if (st->tbl.active && odt_tag_is(tok, STR("table"), STR("table-cell")) && st->tbl.in_cell) {
        if (st->tbl.col_idx < PROSE_TBL_MAX_COLS) {
            isize cs = st->tbl.cell_starts[st->tbl.col_idx];
            isize cl = st->cell_buf.len - cs;
            st->tbl.cell_lens[st->tbl.col_idx++] = cl;
            i32 mr = (cl > 0) ? st->tbl.cell_repeat : i32_min(st->tbl.cell_repeat, st->tbl.hdr_cols);
            for (i32 r = 1; r < mr && st->tbl.col_idx < PROSE_TBL_MAX_COLS; ++r) {
                st->tbl.cell_starts[st->tbl.col_idx] = cs;
                st->tbl.cell_lens[st->tbl.col_idx++] = cl;
            }
        }
        st->tbl.in_cell = 0;
    } else if (st->tbl.active && odt_tag_is(tok, STR("table"), STR("table-row")) && st->tbl.col_idx > 0) {
        i32 cols = (st->tbl.row_idx > 0 && st->tbl.hdr_cols > st->tbl.col_idx) ? st->tbl.hdr_cols : st->tbl.col_idx;
        if (st->tbl.row_idx == 0) {
            odt_imp_sep(st, 1);
            st->tbl.hdr_cols = cols;
        }
        odt_imp_emit(st, STR("|"));
        for (i32 c = 0; c < cols; ++c) {
            odt_imp_emit(st, STR(" "));
            if (c < st->tbl.col_idx && st->tbl.cell_lens[c] > 0) odt_imp_emit(st, str_trim(str_make(st->cell_buf.data + st->tbl.cell_starts[c], st->tbl.cell_lens[c])));
            odt_imp_emit(st, STR(" |"));
        }
        odt_imp_emit(st, STR("\n"));
        if (st->tbl.row_idx++ == 0) {
            odt_imp_emit(st, STR("|"));
            for (i32 c = 0; c < cols; ++c) odt_imp_emit(st, STR(" --- |"));
            odt_imp_emit(st, STR("\n"));
        }
        st->tbl.col_idx = 0;
        st->cell_buf.len = 0;
    } else if (st->tbl.active && odt_tag_is(tok, STR("table"), STR("table"))) {
        st->tbl.active = 0;
        st->need_blank = 1;
    } else if (odt_tag_is(tok, STR("text"), STR("list"))) {
        if (st->list_depth > 0 && --st->list_depth == 0) st->need_blank = 1;
    }
}

static b32 codec_odt_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc || !ctx->raw_bytes.data || ctx->raw_bytes.len <= 0) return 0;
    ZipArchive za;
    if (!zip_open(ctx->raw_bytes.data, ctx->raw_bytes.len, ctx->scratch, &za)) {
        if (ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, "Invalid ODT ZIP archive");
        return 0;
    }
    Str content_xml = STR_EMPTY;
    if (!odt_zip_get(&za, STR("content.xml"), ctx->scratch, ODT_MAX_XML_BYTES, &content_xml)) {
        if (ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, "ODT missing or corrupt content.xml");
        return 0;
    }
    ctx->out_paper_a4 = 0;
    ctx->out_margin_l_in = ODT_DEFAULT_MARGIN;
    ctx->out_margin_r_in = ODT_DEFAULT_MARGIN;
    OdtImportState *st = arena_new(ctx->scratch, OdtImportState);
    st->scratch = ctx->scratch;
    st->ctx = ctx;
    st->za = &za;
    st->attrs = arena_push(ctx->scratch, OdtAttr, ODT_MAX_ATTRS);
    st->styles = arena_push(ctx->scratch, OdtStyleDef, ODT_MAX_STYLES);
    st->mono_fonts = arena_push(ctx->scratch, Str, ODT_MAX_FONTS);

    Str styles_xml = STR_EMPTY;
    if (odt_zip_get(&za, STR("styles.xml"), ctx->scratch, ODT_MAX_XML_BYTES, &styles_xml)) odt_parse_styles_doc(st, styles_xml, 0);
    odt_parse_styles_doc(st, content_xml, 1);

    OdtXmlStream xs = {0};
    xml_reader_init(&xs.r, content_xml.data, content_xml.len);
    XmlTok tok;
    while (odt_xml_next(&xs, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            i32 ac = odt_xml_read_attrs(&xs, st->attrs, ODT_MAX_ATTRS);
            odt_imp_on_open(st, &tok, st->attrs, ac);
            if (tok.kind == XML_SELF_CLOSE_TAG) odt_imp_on_close(st, &tok);
        } else if (tok.kind == XML_CLOSE_TAG) odt_imp_on_close(st, &tok);
        else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && tok.value.len > 0) {
            ArenaTemp tmp = arena_temp_begin(st->scratch);
            Str txt = xml_unescape(st->scratch, tok.value);
            if (st->ann_state == ODT_ANN_CREATOR) xml_buf_append_raw(&st->ann_author, txt);
            else if (st->ann_state == ODT_ANN_PARA) xml_buf_append_raw(&st->ann_text, txt);
            else if (st->ann_state == ODT_ANN_NONE && st->blk.active) {
                if (st->in_code_fence) {
                    odt_imp_emit(st, txt);
                    st->blk.has_content = 1;
                } else {
                    u8 *norm = arena_push_raw(st->scratch, u8, txt.len + 1);
                    isize nlen = 0;
                    for (isize i = 0; i < txt.len; ++i) {
                        u8 c = txt.data[i];
                        b32 sp = (c == ' ' || c == '\t' || c == '\r' || c == '\n');
                        if (!sp || ((st->blk.has_content || nlen > 0) && !st->blk.prev_sp)) norm[nlen++] = sp ? ' ' : c;
                        if (!sp || st->blk.has_content || nlen > 0) st->blk.prev_sp = sp;
                    }
                    if (nlen > 0) {
                        odt_imp_flush(st, 1);
                        odt_imp_emit(st, str_make(norm, nlen));
                        st->blk.has_content = 1;
                    }
                }
            }
            arena_temp_end(tmp);
        }
    }
    odt_imp_end_block(st);
    odt_imp_close_code(st);
    doc_set_text_mem(ctx->doc, st->md.len > 0 ? str_make(st->md.data, st->md.len) : STR_EMPTY);
    ctx->out_lang = SYN_LANG_MARKDOWN;
    ctx->out_view = VIEW_WORD;
    xml_buf_free(&st->md);
    xml_buf_free(&st->cell_buf);
    xml_buf_free(&st->ann_author);
    xml_buf_free(&st->ann_text);
    return 1;
}

/* ---- Probe & Lightweight Metadata Preview ---- */

static b32 codec_odt_probe(const char *path, Str head_bytes) {
    (void)path;
    return head_bytes.data && head_bytes.len >= ODT_ZIP_SIG_LEN &&
           (zip_rd32(head_bytes.data) == ZIP_SIG_LOCAL || zip_rd32(head_bytes.data) == ZIP_SIG_EOCD);
}

static b32 codec_odt_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;
    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, ODT_MAX_IMPORT_BYTES, ODT_MAX_IMPORT_BYTES, &fv)) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    b32 ok = 0;
    ZipArchive za;
    Str xml = STR_EMPTY;
    if (zip_open(fv.bytes.data, fv.bytes.len, scratch.arena, &za) &&
        odt_zip_get(&za, STR("content.xml"), scratch.arena, ODT_PREVIEW_MAX_XML, &xml)) {
        XmlBuf prev = {0};
        OdtXmlStream xs = {0};
        xml_reader_init(&xs.r, xml.data, xml.len);
        XmlTok tok;
        b32 in_text = 0, in_p = 0, in_ann = 0, trunc = 0;
        i32 lines = 0;
        while (odt_xml_next(&xs, &tok)) {
            if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
                (void)odt_xml_read_attrs(&xs, 0, 0);
                if (odt_tag_is(&tok, STR("office"), STR("text"))) in_text = 1;
                else if (in_text && odt_tag_is(&tok, STR("office"), STR("annotation"))) in_ann = 1;
                else if (in_text && !in_ann && tok.kind == XML_OPEN_TAG && (odt_tag_is(&tok, STR("text"), STR("p")) || odt_tag_is(&tok, STR("text"), STR("h")))) in_p = 1;
            } else if (tok.kind == XML_CLOSE_TAG) {
                if (odt_tag_is(&tok, STR("office"), STR("annotation"))) in_ann = 0;
                else if (in_p && (odt_tag_is(&tok, STR("text"), STR("p")) || odt_tag_is(&tok, STR("text"), STR("h")))) {
                    in_p = 0;
                    odt_buf_char(&prev, '\n');
                    if (++lines >= ODT_PREVIEW_LINE_LIM || prev.len >= ODT_PREVIEW_TEXT_LIM) {
                        trunc = 1;
                        break;
                    }
                }
            } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && in_p && !in_ann) {
                ArenaTemp ut = arena_temp_begin(scratch.arena);
                xml_buf_append_raw(&prev, xml_unescape(scratch.arena, tok.value));
                arena_temp_end(ut);
            }
        }
        note_codec_format_preview_from_str(STR("ODT"), prev.len > 0 ? str_make(prev.data, prev.len) : STR_EMPTY, out_meta, trunc);
        xml_buf_free(&prev);
        ok = 1;
    }
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}

/* ---- ODT Exporter (NoteProseIter -> ODF 1.2 ZIP) ---- */

static void odt_exp_emit_text(XmlBuf *b, Str s, b32 keep_lead) {
    for (isize i = 0; i < s.len; ) {
        u8 c = s.data[i];
        if (c == '\t') {
            xml_buf_append_cstr(b, "<text:tab/>");
            i++;
        } else if (c == ' ') {
            isize j = i;
            while (j < s.len && s.data[j] == ' ') j++;
            isize rem = j - i;
            if (!keep_lead || i > 0) {
                odt_buf_char(b, ' ');
                rem--;
            }
            if (rem == 1) xml_buf_append_cstr(b, "<text:s/>");
            else if (rem > 1) odt_buf_fmt(b, "<text:s text:c=\"%lld\"/>", (i64)rem);
            i = j;
        } else {
            Str esc = xml_escape_seq(c);
            if (esc.len > 0) xml_buf_append_raw(b, esc);
            else odt_buf_char(b, c);
            i++;
        }
    }
}

static void odt_exp_emit_image(OdtExportState *es, Str src, Str alt) {
    Str zpath = STR_EMPTY;
    const NoteAsset *a = es->ctx->assets ? note_asset_store_find(es->ctx->assets, src) : 0;
    if (a && a->bytes && a->len > 0) {
        Str aname = str_from_cstr(a->name);
        for (i32 i = 0; i < es->img_count && zpath.len == 0; ++i) if (str_eq_nocase(str_from_cstr(es->imgs[i].asset->name), aname)) zpath = es->imgs[i].zip_path;
        if (zpath.len == 0 && es->img_count < ODT_MAX_EXPORT_IMGS) {
            Str base = odt_basename(aname);
            if (base.len <= 0) base = STR("image.bin");
            isize cap = base.len + (isize)sizeof("Pictures/");
            u8 *pbuf = arena_push_raw(es->scratch, u8, cap);
            StrBuf sb = sb_from_buf((char *)pbuf, cap);
            sb_fmt(&sb, "Pictures/%.*s", (i32)base.len, base.cdata);
            zpath = str_make(pbuf, sb.len);
            es->imgs[es->img_count++] = (OdtExportImg){ zpath, a->mime[0] ? str_from_cstr(a->mime) : odt_guess_mime(base, str_make(a->bytes, a->len)), a };
        }
    }
    if (zpath.len > 0) {
        xml_buf_append_cstr(&es->body, "<draw:frame draw:style-name=\"fr1\" text:anchor-type=\"as-char\" svg:width=\"4.5in\" svg:height=\"3.0in\"><draw:image xlink:href=\"");
        xml_buf_append_escaped(&es->body, zpath);
        xml_buf_append_cstr(&es->body, "\" xlink:type=\"simple\" xlink:show=\"embed\" xlink:actuate=\"onLoad\"/></draw:frame>");
    } else if (alt.len > 0) odt_exp_emit_text(&es->body, alt, 0);
}

static void odt_exp_emit_inline(OdtExportState *es, Str line) {
    NoteProseInlineIter it;
    note_prose_inline_init(&it, line);
    NoteProseRun run;
    while (note_prose_inline_next(&it, &run)) {
        if (run.kind == RUN_IMAGE) {
            odt_exp_emit_image(es, run.url, run.text);
            continue;
        }
        b32 is_link = (run.flags & PROSE_ST_LINK) != 0u && run.url.len > 0;
        u32 smask = run.flags & (u32)ODT_INLINE_STYLE_MASK;
        if (is_link) {
            xml_buf_append_cstr(&es->body, "<text:a xlink:type=\"simple\" xlink:href=\"");
            xml_buf_append_escaped(&es->body, run.url);
            xml_buf_append_cstr(&es->body, "\">");
        }
        if (smask != 0u) {
            es->used_span_mask |= (1ULL << smask);
            odt_buf_fmt(&es->body, "<text:span text:style-name=\"T%u\">", smask);
        }
        odt_exp_emit_text(&es->body, run.text, 0);
        if (smask != 0u) xml_buf_append_cstr(&es->body, "</text:span>");
        if (is_link) xml_buf_append_cstr(&es->body, "</text:a>");
    }
}

static void odt_exp_comments(OdtExportState *es, i64 s_ln, i64 e_ln, b32 all_left) {
    for (i32 i = 0; es->ctx->comments && i < es->ctx->comment_count; ++i) {
        const NoteCodecComment *cm = &es->ctx->comments[i];
        if (es->comment_emitted[i] || (!all_left && (cm->line < s_ln || cm->line >= e_ln))) continue;
        xml_buf_append_cstr(&es->body, "<office:annotation>");
        if (cm->author[0]) {
            xml_buf_append_cstr(&es->body, "<dc:creator>");
            xml_buf_append_escaped(&es->body, str_from_cstr(cm->author));
            xml_buf_append_cstr(&es->body, "</dc:creator>");
        }
        xml_buf_append_cstr(&es->body, "<text:p>");
        xml_buf_append_escaped(&es->body, str_from_cstr(cm->text));
        xml_buf_append_cstr(&es->body, "</text:p></office:annotation>");
        es->comment_emitted[i] = 1;
    }
}

static const char *odt_exp_p_style(NoteProseAlign al) {
    return (al == PROSE_ALIGN_CENTER) ? "P_C" : ((al == PROSE_ALIGN_RIGHT) ? "P_R" : ((al == PROSE_ALIGN_JUSTIFY) ? "P_J" : "Standard"));
}
static void odt_exp_close_lists(OdtExportState *es, i32 target) {
    while (es->list_depth > target) {
        xml_buf_append_cstr(&es->body, "</text:list-item></text:list>");
        es->list_depth--;
    }
}
static void odt_exp_tbl_row(OdtExportState *es, Str *cells, i32 nc, i32 ncols, const NoteProseAlign *al, const char *cs) {
    xml_buf_append_cstr(&es->body, "<table:table-row>");
    for (i32 c = 0; c < ncols; ++c) {
        odt_buf_fmt(&es->body, "<table:table-cell office:value-type=\"string\" table:style-name=\"%s\"><text:p text:style-name=\"%s\">", cs, odt_exp_p_style(al[c]));
        if (c < nc) odt_exp_emit_inline(es, cells[c]);
        xml_buf_append_cstr(&es->body, "</text:p></table:table-cell>");
    }
    xml_buf_append_cstr(&es->body, "</table:table-row>");
}
static void odt_exp_build_body(OdtExportState *es) {
    NoteProseIter it;
    note_prose_iter_begin(&it, es->scratch, es->ctx->doc);
    Str *cells = arena_push(es->scratch, Str, PROSE_TBL_MAX_COLS);
    NoteProseBlock blk;
    while (note_prose_iter_next(&it, &blk)) {
        if (blk.kind != PROSE_LIST_ITEM) odt_exp_close_lists(es, 0);
        if (blk.kind == PROSE_BLANK) continue;
        if (blk.kind == PROSE_PAGEBREAK || blk.kind == PROSE_HR) {
            xml_buf_append_cstr(&es->body, blk.kind == PROSE_PAGEBREAK ? "<text:p text:style-name=\"P_PB\"/>" : "<text:p text:style-name=\"P_HR\"/>");
        } else if (blk.kind == PROSE_HEADING) {
            i32 lvl = i32_clamp(1, blk.heading_level, PROSE_MAX_HEAD_LVL);
            char hs[ODT_HSTYLE_CAP];
            const char *sfx = (blk.align == PROSE_ALIGN_CENTER) ? "C" : ((blk.align == PROSE_ALIGN_RIGHT) ? "R" : ((blk.align == PROSE_ALIGN_JUSTIFY) ? "J" : 0));
            if (sfx) cstr_fmt(hs, ODT_HSTYLE_CAP, "H%d_%s", lvl, sfx);
            else cstr_fmt(hs, ODT_HSTYLE_CAP, "Heading_20_%d", lvl);
            odt_buf_fmt(&es->body, "<text:h text:style-name=\"%s\" text:outline-level=\"%d\">", hs, lvl);
            odt_exp_emit_inline(es, blk.text);
            odt_exp_comments(es, blk.start_line, blk.end_line, 0);
            xml_buf_append_cstr(&es->body, "</text:h>");
        } else if (blk.kind == PROSE_CODE_FENCE) {
            for (i64 cl = blk.start_line; cl < blk.end_line; ++cl) {
                xml_buf_append_cstr(&es->body, "<text:p text:style-name=\"Preformatted_20_Text\">");
                odt_exp_emit_text(&es->body, note_prose_read_line(&it, cl), 1);
                odt_exp_comments(es, cl, cl + 1, 0);
                xml_buf_append_cstr(&es->body, "</text:p>");
            }
        } else if (blk.kind == PROSE_TABLE) {
            odt_buf_fmt(&es->body, "<table:table table:name=\"Table%d\" table:style-name=\"Tbl1\"><table:table-column table:number-columns-repeated=\"%d\"/><table:table-header-rows>", ++es->table_seq, blk.tbl_cols);
            odt_exp_tbl_row(es, cells, note_prose_tbl_row(&it, blk.start_line, cells), blk.tbl_cols, blk.tbl_aligns, "TblH");
            xml_buf_append_cstr(&es->body, "</table:table-header-rows>");
            for (i64 r = blk.tbl_body_start; r < blk.end_line; ++r) odt_exp_tbl_row(es, cells, note_prose_tbl_row(&it, r, cells), blk.tbl_cols, blk.tbl_aligns, "TblC");
            xml_buf_append_cstr(&es->body, "</table:table>");
        } else {
            if (blk.kind == PROSE_LIST_ITEM) {
                i32 want = i32_clamp(1, 1 + (blk.list_indent / 2), ODT_LIST_MAX_DEPTH);
                if (want <= es->list_depth && es->list_ord[want - 1] != blk.list_ordered) odt_exp_close_lists(es, want - 1);
                if (want > es->list_depth) {
                    while (es->list_depth < want) {
                        es->list_ord[es->list_depth++] = blk.list_ordered;
                        xml_buf_append_cstr(&es->body, blk.list_ordered ? "<text:list text:style-name=\"L2\"><text:list-item>" : "<text:list text:style-name=\"L1\"><text:list-item>");
                    }
                } else {
                    odt_exp_close_lists(es, want);
                    xml_buf_append_cstr(&es->body, "</text:list-item><text:list-item>");
                }
            }
            const char *ps = (blk.kind == PROSE_LIST_ITEM) ? "Standard" : ((blk.kind == PROSE_QUOTE) ? "Quotations" : odt_exp_p_style(blk.align));
            odt_buf_fmt(&es->body, "<text:p text:style-name=\"%s\">", ps);
            if (blk.kind == PROSE_LIST_ITEM && blk.is_checkbox) xml_buf_append_cstr(&es->body, blk.checked ? "[x] " : "[ ] ");
            if (blk.kind == PROSE_IMAGE) odt_exp_emit_image(es, blk.img_src, blk.img_alt);
            else odt_exp_emit_inline(es, blk.text);
            odt_exp_comments(es, blk.start_line, blk.end_line, 0);
            xml_buf_append_cstr(&es->body, "</text:p>");
        }
    }
    odt_exp_close_lists(es, 0);
    for (i32 i = 0; es->ctx->comments && i < es->ctx->comment_count; ++i) {
        if (!es->comment_emitted[i]) {
            xml_buf_append_cstr(&es->body, "<text:p text:style-name=\"Standard\">");
            odt_exp_comments(es, 0, 0, 1);
            xml_buf_append_cstr(&es->body, "</text:p>");
            break;
        }
    }
}

static void odt_exp_build_xmls(const OdtExportState *es, XmlBuf *sxml, XmlBuf *cxml, XmlBuf *mxml) {
    static const i32   kHeadPt[ODT_HEAD_COUNT]     = { 22, 18, 15, 13, 12, 11 };
    static const char *kAlTag[ODT_ALIGN_VAR_COUNT] = { "C", "R", "J" };
    static const char *kAlVal[ODT_ALIGN_VAR_COUNT] = { "center", "end", "justify" };
    static const char  kFonts[] =
        "<office:font-face-decls><style:font-face style:name=\"Liberation Sans\" svg:font-family=\"&apos;Liberation Sans&apos;, sans-serif\"/>"
        "<style:font-face style:name=\"Liberation Mono\" svg:font-family=\"&apos;Liberation Mono&apos;, monospace\" style:font-pitch=\"fixed\"/></office:font-face-decls>\n";
    f32 ml = (es->ctx->margin_l_in >= ODT_MARGIN_MIN_IN && es->ctx->margin_l_in <= ODT_MARGIN_MAX_IN) ? es->ctx->margin_l_in : ODT_DEFAULT_MARGIN;
    f32 mr = (es->ctx->margin_r_in >= ODT_MARGIN_MIN_IN && es->ctx->margin_r_in <= ODT_MARGIN_MAX_IN) ? es->ctx->margin_r_in : ODT_DEFAULT_MARGIN;

    xml_buf_append_cstr(sxml, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-styles xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" xmlns:svg=\"urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0\" office:version=\"1.2\">\n");
    xml_buf_append_cstr(sxml, kFonts);
    xml_buf_append_cstr(sxml, "<office:styles><style:style style:name=\"Standard\" style:family=\"paragraph\"><style:paragraph-properties fo:margin-bottom=\"0.08in\"/><style:text-properties style:font-name=\"Liberation Sans\" fo:font-size=\"11pt\"/></style:style>");
    for (i32 i = 0; i < ODT_HEAD_COUNT; ++i) {
        odt_buf_fmt(sxml, "<style:style style:name=\"Heading_20_%d\" style:family=\"paragraph\" style:parent-style-name=\"Standard\">", i + 1);
        odt_buf_fmt(sxml, "<style:paragraph-properties fo:margin-top=\"0.16in\" fo:margin-bottom=\"0.08in\"/><style:text-properties fo:font-size=\"%dpt\" fo:font-weight=\"bold\"/></style:style>", kHeadPt[i]);
    }
    xml_buf_append_cstr(sxml, "<style:style style:name=\"Quotations\" style:family=\"paragraph\" style:parent-style-name=\"Standard\"><style:paragraph-properties fo:margin-left=\"0.40in\" fo:border-left=\"2pt solid #888888\" fo:padding-left=\"0.12in\"/><style:text-properties fo:font-style=\"italic\"/></style:style><style:style style:name=\"Preformatted_20_Text\" style:family=\"paragraph\" style:parent-style-name=\"Standard\"><style:paragraph-properties fo:background-color=\"#f4f6f8\" fo:margin-bottom=\"0in\"/><style:text-properties style:font-name=\"Liberation Mono\" fo:font-size=\"9.5pt\"/></style:style><text:list-style style:name=\"L1\"><text:list-level-style-bullet text:level=\"1\" text:bullet-char=\"&#x2022;\"/><text:list-level-style-bullet text:level=\"2\" text:bullet-char=\"&#x25E6;\"/></text:list-style><text:list-style style:name=\"L2\"><text:list-level-style-number text:level=\"1\" style:num-suffix=\".\" style:num-format=\"1\"/><text:list-level-style-number text:level=\"2\" style:num-suffix=\".\" style:num-format=\"1\"/></text:list-style></office:styles>\n<office:automatic-styles><style:page-layout style:name=\"pm1\"><style:page-layout-properties ");
    xml_buf_append_cstr(sxml, es->ctx->paper_a4 ? "fo:page-width=\"21.00cm\" fo:page-height=\"29.70cm\" " : "fo:page-width=\"8.50in\" fo:page-height=\"11.00in\" ");
    odt_buf_fmt(sxml, "fo:margin-top=\"1.00in\" fo:margin-bottom=\"1.00in\" fo:margin-left=\"%.2fin\" fo:margin-right=\"%.2fin\"/>", (f64)ml, (f64)mr);
    xml_buf_append_cstr(sxml, "</style:page-layout></office:automatic-styles>\n<office:master-styles><style:master-page style:name=\"Standard\" style:page-layout-name=\"pm1\"/></office:master-styles>\n</office:document-styles>\n");

    xml_buf_append_cstr(cxml, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\" xmlns:draw=\"urn:oasis:names:tc:opendocument:xmlns:drawing:1.0\" xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:svg=\"urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0\" office:version=\"1.2\">\n");
    xml_buf_append_cstr(cxml, kFonts);
    xml_buf_append_cstr(cxml, "<office:automatic-styles><style:style style:name=\"P_PB\" style:family=\"paragraph\" style:parent-style-name=\"Standard\"><style:paragraph-properties fo:break-before=\"page\"/></style:style><style:style style:name=\"P_HR\" style:family=\"paragraph\" style:parent-style-name=\"Standard\"><style:paragraph-properties fo:border-bottom=\"0.75pt solid #888888\"/></style:style><style:style style:name=\"Tbl1\" style:family=\"table\"><style:table-properties table:align=\"margins\"/></style:style><style:style style:name=\"TblH\" style:family=\"table-cell\"><style:table-cell-properties fo:background-color=\"#f0f2f5\" fo:padding=\"0.06in\" fo:border=\"0.5pt solid #cccccc\"/></style:style><style:style style:name=\"TblC\" style:family=\"table-cell\"><style:table-cell-properties fo:padding=\"0.06in\" fo:border=\"0.5pt solid #cccccc\"/></style:style><style:style style:name=\"fr1\" style:family=\"graphic\"/>");
    for (i32 a = 0; a < ODT_ALIGN_VAR_COUNT; ++a) {
        odt_buf_fmt(cxml, "<style:style style:name=\"P_%s\" style:family=\"paragraph\" style:parent-style-name=\"Standard\"><style:paragraph-properties fo:text-align=\"%s\"/></style:style>", kAlTag[a], kAlVal[a]);
        for (i32 i = 1; i <= ODT_HEAD_COUNT; ++i) {
            odt_buf_fmt(cxml, "<style:style style:name=\"H%d_%s\" style:family=\"paragraph\" style:parent-style-name=\"Heading_20_%d\"><style:paragraph-properties fo:text-align=\"%s\"/></style:style>", i, kAlTag[a], i, kAlVal[a]);
        }
    }
    for (u32 m = 1u; m < (u32)ODT_INLINE_MASK_COUNT; ++m) {
        if ((es->used_span_mask & (1ULL << m)) == 0ULL) continue;
        odt_buf_fmt(cxml, "<style:style style:name=\"T%u\" style:family=\"text\"><style:text-properties", m);
        if (m & PROSE_ST_BOLD) xml_buf_append_cstr(cxml, " fo:font-weight=\"bold\"");
        if (m & PROSE_ST_ITALIC) xml_buf_append_cstr(cxml, " fo:font-style=\"italic\"");
        if (m & PROSE_ST_UNDER) xml_buf_append_cstr(cxml, " style:text-underline-style=\"solid\"");
        if (m & PROSE_ST_STRIKE) xml_buf_append_cstr(cxml, " style:text-line-through-style=\"solid\"");
        if (m & PROSE_ST_HIGHLIGHT) xml_buf_append_cstr(cxml, " fo:background-color=\"#fff3a0\"");
        if (m & PROSE_ST_CODE) xml_buf_append_cstr(cxml, " style:font-name=\"Liberation Mono\"");
        xml_buf_append_cstr(cxml, "/></style:style>");
    }
    xml_buf_append_cstr(cxml, "</office:automatic-styles>\n<office:body><office:text>");
    if (es->body.len > 0) xml_buf_append_raw(cxml, str_make(es->body.data, es->body.len));
    xml_buf_append_cstr(cxml, "</office:text></office:body>\n</office:document-content>\n");

    xml_buf_append_cstr(mxml, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.2\">\n<manifest:file-entry manifest:full-path=\"/\" manifest:version=\"1.2\" manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>\n<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>\n<manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/>\n");
    for (i32 i = 0; i < es->img_count; ++i) {
        xml_buf_append_cstr(mxml, "<manifest:file-entry manifest:full-path=\"");
        xml_buf_append_escaped(mxml, es->imgs[i].zip_path);
        xml_buf_append_cstr(mxml, "\" manifest:media-type=\"");
        xml_buf_append_escaped(mxml, es->imgs[i].mime);
        xml_buf_append_cstr(mxml, "\"/>\n");
    }
    xml_buf_append_cstr(mxml, "</manifest:manifest>\n");
}

static b32 codec_odt_export(const NoteCodecExportCtx *ctx) {
    if (!ctx || !ctx->doc || !ctx->out_bytes || !ctx->out_len) return 0;
    *ctx->out_bytes = 0;
    *ctx->out_len = 0;
    ArenaTemp local_tmp = ctx->scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
    Arena *scratch = ctx->scratch ? ctx->scratch : local_tmp.arena;
    OdtExportState *es = arena_new(scratch, OdtExportState);
    es->scratch = scratch;
    es->ctx = ctx;
    es->imgs = arena_push(scratch, OdtExportImg, ODT_MAX_EXPORT_IMGS);
    if (ctx->comment_count > 0) es->comment_emitted = arena_push(scratch, b32, ctx->comment_count);

    odt_exp_build_body(es);
    XmlBuf sxml = {0}, cxml = {0}, mxml = {0};
    odt_exp_build_xmls(es, &sxml, &cxml, &mxml);

    ZipWriter zw;
    zip_writer_init(&zw);
    b32 ok = zip_writer_add(&zw, STR("mimetype"), STR("application/vnd.oasis.opendocument.text"), ODT_ZIP_STORE);
    if (ok) ok = zip_writer_add(&zw, STR("META-INF/manifest.xml"), str_make(mxml.data, mxml.len), ODT_ZIP_DEFLATE);
    if (ok) ok = zip_writer_add(&zw, STR("styles.xml"), str_make(sxml.data, sxml.len), ODT_ZIP_DEFLATE);
    if (ok) ok = zip_writer_add(&zw, STR("content.xml"), str_make(cxml.data, cxml.len), ODT_ZIP_DEFLATE);
    for (i32 i = 0; ok && i < es->img_count; ++i) ok = zip_writer_add(&zw, es->imgs[i].zip_path, str_make(es->imgs[i].asset->bytes, es->imgs[i].asset->len), ODT_ZIP_DEFLATE);
    if (ok) ok = zip_writer_finish(&zw, ctx->out_bytes, ctx->out_len);

    zip_writer_free(&zw);
    xml_buf_free(&es->body);
    xml_buf_free(&sxml);
    xml_buf_free(&cxml);
    xml_buf_free(&mxml);
    if (local_tmp.arena) scratch_end(local_tmp);
    return ok;
}

static void note_codec_odt_register(void) {
    NoteFormatCodec c = {
        .id = CODEC_ID_ODT, .name = "OpenDocument Text", .short_name = "ODT",
        .default_ext = ".odt", .exts = ".odt",
        .flags = CODEC_F_READ | CODEC_F_WRITE | CODEC_F_EXPORT | CODEC_F_LOSSY_WARN | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH,
        .default_view = VIEW_WORD, .max_import_bytes = ODT_MAX_IMPORT_BYTES,
        .probe = codec_odt_probe, .probe_meta = codec_odt_probe_meta,
        .import_doc = codec_odt_import, .export_doc = codec_odt_export,
    };
    note_codec_register(&c);
}
