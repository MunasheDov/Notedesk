#pragma once

/*
 * app/note_codec_docx.h — Pure-C11 OOXML Word (.docx) Format Codec (Import + Export + Probe).
 *
 * Implements CODEC_ID_DOCX on base/base_zip.h, base/base_xml.h, app/note_prose_ir.h, and
 * app/note_codec.h. Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_zip.h"
#include "base/base_xml.h"
#include "app/note_prose_ir.h"
#include "app/note_codec.h"

enum {
    DOCX_MAX_IMPORT_BYTES = 64 * 1024 * 1024, DOCX_MAX_XML_BYTES     = 32 * 1024 * 1024,
    DOCX_MAX_MEDIA_BYTES  = 32 * 1024 * 1024, DOCX_PREVIEW_MAX_XML   = 4 * 1024 * 1024,
    DOCX_PREVIEW_MAX_MD   = 4096,  DOCX_MAGIC_LEN       = 4,   DOCX_FMT_BUF_CAP       = 256,
    DOCX_MAX_RELS         = 512,   DOCX_MAX_STYLES      = 256, DOCX_MAX_NUM_ABS       = 128,
    DOCX_MAX_NUMS         = 256,   DOCX_MAX_COMMENTS    = 128, DOCX_MAX_PARA_COMMENTS = 16,
    DOCX_MAX_HEAD_LVL     = 6,     DOCX_MAX_LIST_LVL    = 5,   DOCX_LIST_INDENT_STEP  = 2,
    DOCX_NUM_BULLET_ID    = 1,     DOCX_NUM_ORDERED_ID  = 2,
    DOCX_RID_NUMBERING    = 2,     DOCX_RID_COMMENTS    = 3,
    DOCX_EXP_MAX_RELS     = 512,   DOCX_EXP_MAX_MEDIA   = 128, DOCX_TWIPS_PER_INCH    = 1440,
    DOCX_A4_W_TWIPS       = 11906, DOCX_A4_H_TWIPS      = 16838,
    DOCX_LETTER_W_TWIPS   = 12240, DOCX_LETTER_H_TWIPS  = 15840,
    DOCX_A4_DETECT_MAX_W  = 12080, DOCX_A4_DETECT_MIN_H = 16300,
    DOCX_EMU_IMG_W        = 4572000, DOCX_EMU_IMG_H     = 3048000,
    DOCX_STEP_2           = 2,     DOCX_STEP_3          = 3,   DOCX_STEP_4            = 4,
    DOCX_H1_SZ            = 40,    DOCX_H_SZ_STEP       = 4,   DOCX_H_SZ_MIN          = 20, DOCX_NUM_BUF_CAP = 16,
    DOCX_RF_BOLD          = 1u << 0, DOCX_RF_ITALIC     = 1u << 1, DOCX_RF_UNDER      = 1u << 2,
    DOCX_RF_STRIKE        = 1u << 3, DOCX_RF_HIGHLIGHT  = 1u << 4, DOCX_RF_CODE       = 1u << 5,
};
static const f32 DOCX_TWIPS_PER_INCH_F = 1440.0f;
static const f32 DOCX_ROUND_HALF       = 0.5f;
static const f32 DOCX_MIN_MARGIN_IN    = 0.25f;
static const f32 DOCX_MAX_MARGIN_IN    = 3.0f;
static const u8  kDocxMagicLocal[DOCX_MAGIC_LEN] = { 0x50u, 0x4Bu, 0x03u, 0x04u };

typedef u8 DocxAttrTag;
enum {
    DOCX_AT_NONE = 0, DOCX_AT_PSTYLE, DOCX_AT_JC, DOCX_AT_ILVL, DOCX_AT_NUMID,
    DOCX_AT_RSTYLE, DOCX_AT_RFONTS, DOCX_AT_LINK, DOCX_AT_BR, DOCX_AT_BLIP,
    DOCX_AT_CMT_START, DOCX_AT_CMT_END, DOCX_AT_CMT_REF, DOCX_AT_PGSZ, DOCX_AT_PGMAR,
};

typedef struct { Str key, val; i32 num; b32 flag; } DocxKV;
typedef struct { Str id, author, text; b32 emitted; } DocxComment;
typedef struct { Str id; i32 col_s, col_e; } DocxParaCmt;
typedef struct { i32 id; Str target; b32 is_image; } DocxExpRel;
typedef struct { i32 rid; Str name, zip_path; const u8 *bytes; isize len; } DocxExpMedia;
typedef struct { const char *name; DocxAttrTag tag; } DocxTagMap;
typedef struct { const char *name; u32 flag; } DocxRFlagMap;
typedef struct { i32 head_lvl, ilvl; b32 is_code, is_quote, is_list, list_ord, has_pagebreak; NoteProseAlign align; } DocxParaProps;

typedef struct {
    NoteCodecImportCtx *ctx;
    const ZipArchive   *za;
    DocxKV             *rels, *styles, *nums;
    DocxComment        *comments;
    i32                 rel_count, style_count, num_count, comment_count, para_cmt_count;
    XmlBuf              out, pbuf, rbuf, link_buf, row_buf;
    isize               cell_off[PROSE_TBL_MAX_COLS], cell_len[PROSE_TBL_MAX_COLS];
    DocxParaCmt         para_cmts[DOCX_MAX_PARA_COMMENTS];
    i64                 cur_line, pg_w_twips, pg_h_twips, mar_l_twips, mar_r_twips;
    i32                 p_depth, tbl_depth, tbl_row_idx, tbl_cols, tr_col, br_pending, img_seq, ord_cnt[DOCX_MAX_LIST_LVL + 1];
    b32                 in_ppr, in_r, in_rpr, in_t, in_link, in_code_fence;
    DocxAttrTag         attr_tag;
    u32                 attr_rflag, r_flags;
    DocxParaProps       p;
    Str                 link_url;
} DocxImpState;

typedef struct {
    const NoteCodecExportCtx *ctx;
    XmlBuf                    doc;
    DocxExpRel                rels[DOCX_EXP_MAX_RELS];
    DocxExpMedia              media[DOCX_EXP_MAX_MEDIA];
    Str                       tbl_cells[PROSE_TBL_MAX_COLS];
    u8                       *cmt_done;
    i32                       rel_count, media_count, next_rid, next_docpr;
} DocxExpState;

/* ---- Buffer, Lookup & Classification Helpers ---- */

static inline Str docx_xb_str(const XmlBuf *b) { return (b && b->data && b->len > 0) ? str_make(b->data, b->len) : STR_EMPTY; }
static inline void docx_xb_clear(XmlBuf *b) {
    if (b && b->data) b->data[0] = 0u;
    if (b) b->len = 0;
}
static inline b32 docx_xb_char(XmlBuf *b, char c) {
    u8 ch = (u8)c;
    return xml_buf_append_raw(b, str_make(&ch, 1));
}
static void docx_xb_wrap(XmlBuf *b, const char *pre, Str mid, const char *post, b32 esc) {
    if (pre && pre[0]) xml_buf_append_cstr(b, pre);
    if (mid.len > 0) {
        if (esc) xml_buf_append_escaped(b, mid);
        else xml_buf_append_raw(b, mid);
    }
    if (post && post[0]) xml_buf_append_cstr(b, post);
}
static b32 docx_xb_fmt(XmlBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static b32 docx_xb_fmt(XmlBuf *b, const char *fmt, ...) {
    char tmp[DOCX_FMT_BUF_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    return xml_buf_append_raw(b, str_make(tmp, sb.len));
}
static b32 docx_extract_xml(const ZipArchive *za, Arena *a, Str name, isize cap, Str *out) {
    const ZipEntry *ent = zip_find(za, name);
    return ent ? zip_extract(za, ent, a, a, cap, out) : 0;
}
static const DocxKV *docx_kv_find(const DocxKV *arr, i32 n, Str key, b32 nocase) {
    for (i32 i = 0; i < n; ++i) if (nocase ? str_eq_nocase(arr[i].key, key) : str_eq(arr[i].key, key)) return &arr[i];
    return 0;
}
static DocxAttrTag docx_lookup_tag(const DocxTagMap *tbl, isize n, Str name) {
    for (isize k = 0; k < n; ++k) if (str_eq_cstr(name, tbl[k].name)) return tbl[k].tag;
    return DOCX_AT_NONE;
}
static b32 docx_font_is_mono(Str f) {
    return str_contains_nocase(f, STR("mono")) || str_contains_nocase(f, STR("courier")) ||
           str_contains_nocase(f, STR("consolas")) || str_contains_nocase(f, STR("menlo")) ||
           str_contains_nocase(f, STR("monaco")) || str_contains_nocase(f, STR("code"));
}
static i32 docx_heading_lvl_from_name(Str s) {
    Str t = str_trim(s);
    if (t.len <= 0) return 0;
    if (str_eq_nocase(t, STR("Title"))) return 1;
    if (str_starts_with_nocase(t, STR("Heading"))) {
        isize p = (isize)sizeof("Heading") - 1;
        while (p < t.len && (t.data[p] == ' ' || t.data[p] == '_')) p++;
        if (p < t.len && t.data[p] >= '1' && t.data[p] <= '6') return (i32)(t.data[p] - '0');
    }
    if (t.len == DOCX_STEP_2 && (t.data[0] == 'H' || t.data[0] == 'h') && t.data[1] >= '1' && t.data[1] <= '6') return (i32)(t.data[1] - '0');
    return 0;
}
static Str docx_mime_from_path(Str p) {
    if (str_ends_with_nocase(p, STR(".png"))) return STR("image/png");
    if (str_ends_with_nocase(p, STR(".jpg")) || str_ends_with_nocase(p, STR(".jpeg"))) return STR("image/jpeg");
    if (str_ends_with_nocase(p, STR(".gif"))) return STR("image/gif");
    if (str_ends_with_nocase(p, STR(".bmp"))) return STR("image/bmp");
    if (str_ends_with_nocase(p, STR(".webp"))) return STR("image/webp");
    if (str_ends_with_nocase(p, STR(".svg"))) return STR("image/svg+xml");
    return STR("application/octet-stream");
}

/* ---- Import Sub-Parsers (rels, styles, numbering, comments) ---- */

static void docx_parse_rels(const ZipArchive *za, Arena *a, DocxImpState *st) {
    Str xml = STR_EMPTY;
    if (!docx_extract_xml(za, a, STR("word/_rels/document.xml.rels"), DOCX_MAX_XML_BYTES, &xml)) return;
    XmlReader r = xml_reader_from_str(xml);
    XmlTok tok;
    b32 in_rel = 0;
    DocxKV cur = {0};
    for (;;) {
        b32 more = xml_next(&r, &tok);
        if (!more || tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            if (in_rel && cur.key.len > 0 && cur.val.len > 0 && st->rel_count < DOCX_MAX_RELS) st->rels[st->rel_count++] = cur;
            if (!more) break;
            in_rel = str_eq(tok.name, STR("Relationship"));
            mem_zero(&cur, sizeof(cur));
        } else if (tok.kind == XML_ATTR && in_rel) {
            if (str_eq(tok.name, STR("Id"))) cur.key = xml_unescape(a, tok.value);
            else if (str_eq(tok.name, STR("Target"))) cur.val = xml_unescape(a, tok.value);
            else if (str_eq(tok.name, STR("TargetMode"))) cur.flag = str_eq_nocase(tok.value, STR("External"));
        }
    }
}

static void docx_parse_styles(const ZipArchive *za, Arena *a, DocxImpState *st) {
    Str xml = STR_EMPTY;
    if (!docx_extract_xml(za, a, STR("word/styles.xml"), DOCX_MAX_XML_BYTES, &xml)) return;
    XmlReader r = xml_reader_from_str(xml);
    XmlTok tok;
    b32 in_st = 0;
    i32 sub = 0;
    DocxKV cur = {0};
    while (xml_next(&r, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            sub = str_eq(tok.name, STR("style")) ? 1 : (in_st && str_eq(tok.name, STR("name")) ? DOCX_STEP_2
                  : (in_st && str_eq(tok.name, STR("outlineLvl")) ? DOCX_STEP_3
                     : (in_st && str_eq(tok.name, STR("rFonts")) ? DOCX_STEP_4 : 0)));
            if (sub == 1) {
                in_st = (tok.kind == XML_OPEN_TAG);
                mem_zero(&cur, sizeof(cur));
            }
        } else if (tok.kind == XML_ATTR) {
            if (sub == 1 && str_eq(tok.name, STR("styleId"))) cur.key = xml_unescape(a, tok.value);
            else if (sub == DOCX_STEP_2 && str_eq(tok.name, STR("val"))) {
                i32 lvl = docx_heading_lvl_from_name(tok.value);
                if (lvl > 0) cur.num = lvl;
                if (str_contains_nocase(tok.value, STR("code")) || str_contains_nocase(tok.value, STR("verbatim"))) cur.flag |= 1;
                if (str_contains_nocase(tok.value, STR("quote"))) cur.flag |= DOCX_STEP_2;
            } else if (sub == DOCX_STEP_3 && str_eq(tok.name, STR("val"))) {
                i64 ol = 0;
                if (str_parse_i64(tok.value, &ol) && ol >= 0 && ol < DOCX_MAX_HEAD_LVL) cur.num = (i32)(ol + 1);
            } else if (sub == DOCX_STEP_4 && (str_eq(tok.name, STR("ascii")) || str_eq(tok.name, STR("hAnsi"))) && docx_font_is_mono(tok.value)) cur.flag |= 1;
        } else if (tok.kind == XML_CLOSE_TAG && str_eq(tok.name, STR("style"))) {
            if (in_st && cur.key.len > 0) {
                if (cur.num == 0) cur.num = docx_heading_lvl_from_name(cur.key);
                if ((cur.num > 0 || cur.flag) && st->style_count < DOCX_MAX_STYLES) st->styles[st->style_count++] = cur;
            }
            in_st = 0;
            sub = 0;
        }
    }
}

static void docx_parse_numbering(const ZipArchive *za, Arena *a, DocxImpState *st) {
    Str xml = STR_EMPTY;
    if (!docx_extract_xml(za, a, STR("word/numbering.xml"), DOCX_MAX_XML_BYTES, &xml)) return;
    DocxKV *abs_map = arena_push(a, DocxKV, DOCX_MAX_NUM_ABS);
    i32 abs_n = 0, sub = 0;
    XmlReader r = xml_reader_from_str(xml);
    XmlTok tok;
    b32 in_abs = 0, got_fmt = 0, cur_ord = 0;
    Str cur_id = STR_EMPTY;
    while (xml_next(&r, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            sub = str_eq(tok.name, STR("abstractNum")) ? 1 : (in_abs && str_eq(tok.name, STR("numFmt")) ? DOCX_STEP_2
                  : (str_eq(tok.name, STR("num")) ? DOCX_STEP_3 : (!in_abs && str_eq(tok.name, STR("abstractNumId")) ? DOCX_STEP_4 : 0)));
            if (sub == 1) {
                in_abs = 1;
                got_fmt = 0;
                cur_ord = 0;
                cur_id = STR_EMPTY;
            } else if (sub == DOCX_STEP_3) cur_id = STR_EMPTY;
        } else if (tok.kind == XML_ATTR) {
            if ((sub == 1 && str_eq(tok.name, STR("abstractNumId"))) || (sub == DOCX_STEP_3 && str_eq(tok.name, STR("numId")))) cur_id = tok.value;
            else if (sub == DOCX_STEP_2 && str_eq(tok.name, STR("val")) && !got_fmt) {
                got_fmt = 1;
                cur_ord = !str_eq_nocase(tok.value, STR("bullet")) && !str_eq_nocase(tok.value, STR("none"));
            } else if (sub == DOCX_STEP_4 && str_eq(tok.name, STR("val")) && cur_id.len > 0 && st->num_count < DOCX_MAX_NUMS) {
                const DocxKV *ab = docx_kv_find(abs_map, abs_n, tok.value, 0);
                st->nums[st->num_count].key = cur_id;
                st->nums[st->num_count++].flag = ab ? ab->flag : 0;
            }
        } else if (tok.kind == XML_CLOSE_TAG && in_abs && str_eq(tok.name, STR("abstractNum"))) {
            if (cur_id.len > 0 && abs_n < DOCX_MAX_NUM_ABS) {
                abs_map[abs_n].key = cur_id;
                abs_map[abs_n++].flag = cur_ord;
            }
            in_abs = 0;
        }
    }
}

static void docx_parse_comments(const ZipArchive *za, Arena *a, DocxImpState *st) {
    Str xml = STR_EMPTY;
    if (!docx_extract_xml(za, a, STR("word/comments.xml"), DOCX_MAX_XML_BYTES, &xml)) return;
    XmlReader r = xml_reader_from_str(xml);
    XmlTok tok;
    XmlBuf cbuf = {0};
    b32 in_cmt = 0, in_t = 0, on_cmt = 0;
    Str cid = STR_EMPTY, cauth = STR_EMPTY;
    while (xml_next(&r, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            on_cmt = 0;
            if (str_eq(tok.name, STR("comment"))) {
                in_cmt = (tok.kind == XML_OPEN_TAG);
                on_cmt = in_cmt;
                cid = STR_EMPTY;
                cauth = STR_EMPTY;
                docx_xb_clear(&cbuf);
            } else if (in_cmt && str_eq(tok.name, STR("t"))) in_t = (tok.kind == XML_OPEN_TAG);
            else if (in_cmt && (str_eq(tok.name, STR("p")) || str_eq(tok.name, STR("br"))) && cbuf.len > 0 && cbuf.data[cbuf.len - 1] != ' ') docx_xb_char(&cbuf, ' ');
        } else if (tok.kind == XML_ATTR && on_cmt) {
            if (str_eq(tok.name, STR("id"))) cid = xml_unescape(a, tok.value);
            else if (str_eq(tok.name, STR("author"))) cauth = xml_unescape(a, tok.value);
        } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && in_cmt && in_t) {
            xml_buf_append_raw(&cbuf, (tok.kind == XML_TEXT) ? xml_unescape(a, tok.value) : tok.value);
        } else if (tok.kind == XML_CLOSE_TAG && str_eq(tok.name, STR("t"))) in_t = 0;
        else if (tok.kind == XML_CLOSE_TAG && in_cmt && str_eq(tok.name, STR("comment"))) {
            Str txt = str_trim(docx_xb_str(&cbuf));
            if (cid.len > 0 && txt.len > 0 && st->comment_count < DOCX_MAX_COMMENTS) {
                DocxComment *cm = &st->comments[st->comment_count++];
                mem_zero(cm, sizeof(*cm));
                cm->id = cid;
                cm->author = cauth;
                cm->text = str_clone(a, txt);
            }
            in_cmt = 0;
            in_t = 0;
        }
    }
    xml_buf_free(&cbuf);
}

/* ---- Import Document Emission & XML State Machine ---- */

static void docx_md_put(DocxImpState *st, Str s) {
    if (s.len <= 0 || !s.data) return;
    xml_buf_append_raw(&st->out, s);
    for (isize i = 0; i < s.len; ++i) if (s.data[i] == '\n') st->cur_line++;
}
static void docx_ensure_blank_sep(DocxImpState *st) {
    if (st->out.len > 0 && (st->out.len < DOCX_STEP_2 || st->out.data[st->out.len - DOCX_STEP_2] != '\n')) docx_md_put(st, STR("\n"));
}
static void docx_close_code_fence(DocxImpState *st) {
    if (!st->in_code_fence) return;
    docx_md_put(st, STR("```\n\n"));
    st->in_code_fence = 0;
}
static void docx_flush_run(DocxImpState *st) {
    Str raw = docx_xb_str(&st->rbuf);
    if (raw.len <= 0) return;
    XmlBuf *dst = st->in_link ? &st->link_buf : &st->pbuf;
    u32 fl = st->p.is_code ? 0u : st->r_flags;
    if (fl == 0u) xml_buf_append_raw(dst, raw);
    else {
        isize ls = 0, rs = raw.len;
        while (ls < raw.len && (raw.data[ls] == ' ' || raw.data[ls] == '\t')) ls++;
        while (rs > ls && (raw.data[rs - 1] == ' ' || raw.data[rs - 1] == '\t')) rs--;
        if (ls > 0) xml_buf_append_raw(dst, str_slice(raw, 0, ls));
        Str core = str_slice(raw, ls, rs);
        if (core.len > 0 && (fl & DOCX_RF_CODE)) docx_xb_wrap(dst, "`", core, "`", 0);
        else if (core.len > 0) {
            const char *bi = ((fl & DOCX_RF_BOLD) && (fl & DOCX_RF_ITALIC)) ? "***"
                             : ((fl & DOCX_RF_BOLD) ? "**" : ((fl & DOCX_RF_ITALIC) ? "*" : ""));
            docx_xb_fmt(dst, "%s%s%s%s", bi, (fl & DOCX_RF_UNDER) ? "<u>" : "", (fl & DOCX_RF_STRIKE) ? "~~" : "", (fl & DOCX_RF_HIGHLIGHT) ? "==" : "");
            xml_buf_append_raw(dst, core);
            docx_xb_fmt(dst, "%s%s%s%s", (fl & DOCX_RF_HIGHLIGHT) ? "==" : "", (fl & DOCX_RF_STRIKE) ? "~~" : "", (fl & DOCX_RF_UNDER) ? "</u>" : "", bi);
        }
        if (rs < raw.len) xml_buf_append_raw(dst, str_slice(raw, rs, raw.len));
    }
    docx_xb_clear(&st->rbuf);
}
static void docx_import_blip(DocxImpState *st, Str rid) {
    const DocxKV *rel = docx_kv_find(st->rels, st->rel_count, rid, 0);
    if (!rel || rel->flag || rel->val.len <= 0) return;
    ArenaTemp tmp = arena_temp_begin(st->ctx->scratch);
    Str tgt = rel->val, zpath = tgt;
    if (tgt.data[0] == '/') zpath = str_slice(tgt, 1, tgt.len);
    else if (str_starts_with(tgt, STR("../"))) zpath = str_slice(tgt, (isize)sizeof("../") - 1, tgt.len);
    else if (!str_starts_with(tgt, STR("word/"))) {
        XmlBuf pb = {0};
        docx_xb_wrap(&pb, "word/", tgt, 0, 0);
        zpath = str_clone(st->ctx->scratch, docx_xb_str(&pb));
        xml_buf_free(&pb);
    }
    Str img = STR_EMPTY;
    if (docx_extract_xml(st->za, st->ctx->scratch, zpath, DOCX_MAX_MEDIA_BYTES, &img)) {
        isize last = 0;
        for (isize i = 0; i < zpath.len; ++i) {
            if (zpath.data[i] == '/' || zpath.data[i] == '\\') last = i + 1;
        }
        Str base = str_slice(zpath, last, zpath.len);
        char nbuf[DOCX_FMT_BUF_CAP];
        if (base.len > 0) cstr_copy(nbuf, (isize)sizeof(nbuf), base);
        else cstr_fmt(nbuf, (isize)sizeof(nbuf), "image%d.bin", ++st->img_seq);
        Str aname = str_from_cstr(nbuf);
        if (note_asset_store_add(st->ctx->assets, aname, docx_mime_from_path(aname), img.data, img.len)) {
            docx_xb_wrap(st->in_link ? &st->link_buf : &st->pbuf, "![image](asset://", aname, ")", 0);
        }
    }
    arena_temp_end(tmp);
}
static void docx_emit_para_comments(DocxImpState *st, i64 line, i32 pfx) {
    for (i32 i = 0; i < st->para_cmt_count; ++i) {
        DocxParaCmt *pc = &st->para_cmts[i];
        for (i32 j = 0; j < st->comment_count; ++j) {
            DocxComment *cm = &st->comments[j];
            if (!cm->emitted && str_eq(cm->id, pc->id)) {
                cm->emitted = 1;
                note_codec_ctx_add_comment(st->ctx, line, pfx + pc->col_s, pfx + i32_max(pc->col_s, pc->col_e), cm->author, cm->text);
                break;
            }
        }
    }
    st->para_cmt_count = 0;
}

static void docx_flush_paragraph(DocxImpState *st) {
    Str ptxt = docx_xb_str(&st->pbuf);
    if (st->tbl_depth > 0) {
        Str t = str_trim(ptxt);
        if (st->tr_col < PROSE_TBL_MAX_COLS && t.len > 0) {
            if (st->cell_len[st->tr_col] > 0) docx_xb_char(&st->row_buf, ' ');
            for (isize i = 0; i < t.len; ++i) {
                u8 c = t.data[i];
                if (c == '|') xml_buf_append_cstr(&st->row_buf, "\\|");
                else docx_xb_char(&st->row_buf, (c == '\n' || c == '\r') ? ' ' : (char)c);
            }
            st->cell_len[st->tr_col] = st->row_buf.len - st->cell_off[st->tr_col];
        }
    } else if (st->p.is_code && !st->p.has_pagebreak) {
        if (!st->in_code_fence) {
            docx_ensure_blank_sep(st);
            mem_zero(st->ord_cnt, sizeof(st->ord_cnt));
            docx_md_put(st, STR("```\n"));
            st->in_code_fence = 1;
        }
        i64 pline = st->cur_line;
        docx_md_put(st, ptxt);
        docx_md_put(st, STR("\n"));
        docx_emit_para_comments(st, pline, 0);
    } else {
        docx_close_code_fence(st);
        if (ptxt.len > 0 || st->para_cmt_count > 0) {
            if (!st->p.is_list) {
                docx_ensure_blank_sep(st);
                mem_zero(st->ord_cnt, sizeof(st->ord_cnt));
            }
            if (st->p.align != PROSE_ALIGN_LEFT && ptxt.len > 0) {
                docx_md_put(st, (st->p.align == PROSE_ALIGN_CENTER) ? STR("<!-- align:center -->\n")
                            : ((st->p.align == PROSE_ALIGN_RIGHT) ? STR("<!-- align:right -->\n") : STR("<!-- align:justify -->\n")));
            }
            i64 pline = st->cur_line;
            i32 pfx = 0;
            if (st->p.head_lvl > 0) {
                i32 lvl = i32_clamp(1, st->p.head_lvl, DOCX_MAX_HEAD_LVL);
                for (i32 k = 0; k < lvl; ++k) docx_md_put(st, STR("#"));
                docx_md_put(st, STR(" "));
                pfx = lvl + 1;
            } else if (st->p.is_quote) {
                docx_md_put(st, STR("> "));
                pfx = DOCX_STEP_2;
            } else if (st->p.is_list) {
                i32 lv = i32_clamp(0, st->p.ilvl, DOCX_MAX_LIST_LVL), sp = lv * DOCX_LIST_INDENT_STEP;
                for (i32 k = 0; k < sp; ++k) docx_md_put(st, STR(" "));
                for (i32 k = lv + (st->p.list_ord ? 1 : 0); k <= DOCX_MAX_LIST_LVL; ++k) st->ord_cnt[k] = 0;
                char nb[DOCX_NUM_BUF_CAP];
                Str mk = STR("- ");
                if (st->p.list_ord) {
                    cstr_fmt(nb, DOCX_NUM_BUF_CAP, "%d. ", ++st->ord_cnt[lv]);
                    mk = str_from_cstr(nb);
                }
                docx_md_put(st, mk);
                pfx = sp + (i32)mk.len;
            }
            docx_md_put(st, ptxt);
            docx_md_put(st, st->p.is_list ? STR("\n") : STR("\n\n"));
            docx_emit_para_comments(st, pline, pfx);
        }
        if (st->p.has_pagebreak) {
            docx_ensure_blank_sep(st);
            docx_md_put(st, STR("<!-- pagebreak -->\n\n"));
        }
    }
    docx_xb_clear(&st->pbuf);
}

static void docx_flush_table_row(DocxImpState *st) {
    if (st->tr_col <= 0) return;
    docx_close_code_fence(st);
    if (st->tbl_row_idx == 0) {
        docx_ensure_blank_sep(st);
        mem_zero(st->ord_cnt, sizeof(st->ord_cnt));
        st->tbl_cols = st->tr_col;
    }
    i32 cols = i32_max(st->tbl_cols, st->tr_col);
    i64 rline = st->cur_line;
    docx_md_put(st, STR("|"));
    for (i32 c = 0; c < cols; ++c) {
        docx_md_put(st, STR(" "));
        if (c < st->tr_col && st->cell_len[c] > 0) docx_md_put(st, str_make(st->row_buf.data + st->cell_off[c], st->cell_len[c]));
        docx_md_put(st, STR(" |"));
    }
    docx_md_put(st, STR("\n"));
    if (st->tbl_row_idx++ == 0) {
        docx_md_put(st, STR("|"));
        for (i32 c = 0; c < cols; ++c) docx_md_put(st, STR(" --- |"));
        docx_md_put(st, STR("\n"));
    }
    docx_emit_para_comments(st, rline, 0);
}

static void docx_handle_attr(DocxImpState *st, const XmlTok *tok) {
    Arena *a = st->ctx->scratch;
    DocxAttrTag at = st->attr_tag;
    b32 is_val = str_eq(tok->name, STR("val"));
    if (st->attr_rflag != 0u && is_val) {
        Str v = str_trim(tok->value);
        if (str_eq(v, STR("0")) || str_eq_nocase(v, STR("false")) || str_eq_nocase(v, STR("none"))) st->r_flags &= ~st->attr_rflag;
        return;
    }
    if (at == DOCX_AT_PSTYLE && is_val) {
        const DocxKV *ds = docx_kv_find(st->styles, st->style_count, tok->value, 1);
        st->p.head_lvl = (ds && ds->num > 0) ? ds->num : docx_heading_lvl_from_name(tok->value);
        if ((ds && (ds->flag & 1)) || str_contains_nocase(tok->value, STR("code"))) st->p.is_code = 1;
        if ((ds && (ds->flag & DOCX_STEP_2)) || str_contains_nocase(tok->value, STR("quote"))) st->p.is_quote = 1;
    } else if (at == DOCX_AT_JC && is_val) {
        if (str_eq_nocase(tok->value, STR("center"))) st->p.align = PROSE_ALIGN_CENTER;
        else if (str_eq_nocase(tok->value, STR("right"))) st->p.align = PROSE_ALIGN_RIGHT;
        else if (str_eq_nocase(tok->value, STR("both"))) st->p.align = PROSE_ALIGN_JUSTIFY;
    } else if (at == DOCX_AT_ILVL && is_val) {
        i64 lv = 0;
        if (str_parse_i64(tok->value, &lv)) st->p.ilvl = (i32)lv;
    } else if (at == DOCX_AT_NUMID && is_val && !str_eq(tok->value, STR("0"))) {
        const DocxKV *nm = docx_kv_find(st->nums, st->num_count, tok->value, 0);
        st->p.is_list = 1;
        st->p.list_ord = nm ? nm->flag : 0;
    } else if (at == DOCX_AT_RSTYLE && is_val) {
        const DocxKV *ds = docx_kv_find(st->styles, st->style_count, tok->value, 1);
        if ((ds && (ds->flag & 1)) || str_contains_nocase(tok->value, STR("code"))) st->r_flags |= DOCX_RF_CODE;
    } else if (at == DOCX_AT_RFONTS && docx_font_is_mono(tok->value) &&
               (str_eq(tok->name, STR("ascii")) || str_eq(tok->name, STR("hAnsi")) || str_eq(tok->name, STR("cs")))) {
        st->r_flags |= DOCX_RF_CODE;
    } else if (at == DOCX_AT_LINK && str_eq(tok->name, STR("id"))) {
        const DocxKV *rel = docx_kv_find(st->rels, st->rel_count, tok->value, 0);
        if (rel && rel->val.len > 0) st->link_url = rel->val;
    } else if (at == DOCX_AT_BR && str_eq(tok->name, STR("type")) && str_eq_nocase(tok->value, STR("page"))) {
        st->br_pending = DOCX_STEP_2;
    } else if (at == DOCX_AT_BLIP && (str_eq(tok->name, STR("embed")) || str_eq(tok->name, STR("id")))) {
        docx_import_blip(st, xml_unescape(a, tok->value));
    } else if ((at == DOCX_AT_CMT_START || at == DOCX_AT_CMT_END || at == DOCX_AT_CMT_REF) && str_eq(tok->name, STR("id"))) {
        Str cid = xml_unescape(a, tok->value);
        b32 seen = 0;
        for (i32 i = 0; i < st->para_cmt_count; ++i) {
            if (str_eq(st->para_cmts[i].id, cid)) {
                if (at == DOCX_AT_CMT_END) st->para_cmts[i].col_e = (i32)st->pbuf.len;
                seen = 1;
                break;
            }
        }
        if (!seen && at != DOCX_AT_CMT_END && st->para_cmt_count < DOCX_MAX_PARA_COMMENTS) {
            st->para_cmts[st->para_cmt_count++] = (DocxParaCmt){ cid, (i32)st->pbuf.len, (i32)st->pbuf.len };
        }
    } else if (at == DOCX_AT_PGSZ) {
        if (str_eq(tok->name, STR("w"))) str_parse_i64(tok->value, &st->pg_w_twips);
        else if (str_eq(tok->name, STR("h"))) str_parse_i64(tok->value, &st->pg_h_twips);
    } else if (at == DOCX_AT_PGMAR) {
        if (str_eq(tok->name, STR("left"))) str_parse_i64(tok->value, &st->mar_l_twips);
        else if (str_eq(tok->name, STR("right"))) str_parse_i64(tok->value, &st->mar_r_twips);
    }
}

static void docx_handle_open_tag(DocxImpState *st, const XmlTok *tok) {
    static const DocxRFlagMap kRF[] = {
        { "b", DOCX_RF_BOLD }, { "i", DOCX_RF_ITALIC }, { "u", DOCX_RF_UNDER },
        { "strike", DOCX_RF_STRIKE }, { "dstrike", DOCX_RF_STRIKE }, { "highlight", DOCX_RF_HIGHLIGHT },
    };
    static const DocxTagMap kPpr[] = {
        { "pStyle", DOCX_AT_PSTYLE }, { "jc", DOCX_AT_JC }, { "ilvl", DOCX_AT_ILVL }, { "numId", DOCX_AT_NUMID },
    };
    static const DocxTagMap kAny[] = {
        { "blip", DOCX_AT_BLIP }, { "imagedata", DOCX_AT_BLIP }, { "commentRangeStart", DOCX_AT_CMT_START },
        { "commentRangeEnd", DOCX_AT_CMT_END }, { "commentReference", DOCX_AT_CMT_REF },
        { "pgSz", DOCX_AT_PGSZ }, { "pgMar", DOCX_AT_PGMAR },
    };
    b32 is_open = (tok->kind == XML_OPEN_TAG);
    st->attr_tag = DOCX_AT_NONE;
    st->attr_rflag = 0u;
    Str n = tok->name;
    if (str_eq(n, STR("tbl")) && is_open) {
        if (st->tbl_depth++ == 0) {
            docx_close_code_fence(st);
            st->tbl_row_idx = 0;
            st->tbl_cols = 0;
        }
    } else if (str_eq(n, STR("tr")) && is_open && st->tbl_depth == 1) {
        st->tr_col = 0;
        docx_xb_clear(&st->row_buf);
    } else if (str_eq(n, STR("tc")) && is_open && st->tbl_depth == 1 && st->tr_col < PROSE_TBL_MAX_COLS) {
        st->cell_off[st->tr_col] = st->row_buf.len;
        st->cell_len[st->tr_col] = 0;
    } else if (str_eq(n, STR("p")) && is_open) {
        if (++st->p_depth == 1) {
            mem_zero(&st->p, sizeof(st->p));
            docx_xb_clear(&st->pbuf);
        }
    } else if (str_eq(n, STR("pPr")) && is_open && st->p_depth == 1) st->in_ppr = 1;
    else if (str_eq(n, STR("hyperlink")) && is_open) {
        st->in_link = 1;
        st->link_url = STR_EMPTY;
        docx_xb_clear(&st->link_buf);
        st->attr_tag = DOCX_AT_LINK;
    } else if (str_eq(n, STR("r")) && is_open) {
        st->in_r = 1;
        st->r_flags = 0u;
        docx_xb_clear(&st->rbuf);
    } else if (str_eq(n, STR("rPr")) && is_open && st->in_r && !st->in_ppr) st->in_rpr = 1;
    else if (str_eq(n, STR("t")) && is_open && st->in_r) st->in_t = 1;
    else if (str_eq(n, STR("tab")) && st->in_r) docx_xb_char(&st->rbuf, '\t');
    else if (str_eq(n, STR("br"))) {
        st->br_pending = 1;
        st->attr_tag = DOCX_AT_BR;
    } else if (st->in_rpr && str_eq(n, STR("rFonts"))) st->attr_tag = DOCX_AT_RFONTS;
    else if (st->in_rpr && str_eq(n, STR("rStyle"))) st->attr_tag = DOCX_AT_RSTYLE;
    else if (st->in_rpr) {
        for (isize k = 0; k < (isize)(sizeof(kRF) / sizeof(kRF[0])); ++k) {
            if (str_eq_cstr(n, kRF[k].name)) {
                st->attr_rflag = kRF[k].flag;
                st->r_flags |= kRF[k].flag;
                return;
            }
        }
    } else if (st->in_ppr && str_eq(n, STR("left"))) st->p.is_quote = 1;
    else if (st->in_ppr) st->attr_tag = docx_lookup_tag(kPpr, (isize)(sizeof(kPpr) / sizeof(kPpr[0])), n);
    if (st->attr_tag == DOCX_AT_NONE) st->attr_tag = docx_lookup_tag(kAny, (isize)(sizeof(kAny) / sizeof(kAny[0])), n);
}

static void docx_handle_close_tag(DocxImpState *st, const XmlTok *tok) {
    Str n = tok->name;
    if (str_eq(n, STR("t"))) st->in_t = 0;
    else if (str_eq(n, STR("rPr"))) st->in_rpr = 0;
    else if (str_eq(n, STR("pPr"))) st->in_ppr = 0;
    else if (str_eq(n, STR("r"))) {
        docx_flush_run(st);
        st->in_r = 0;
        st->in_rpr = 0;
        st->in_t = 0;
    } else if (str_eq(n, STR("hyperlink"))) {
        Str ltxt = docx_xb_str(&st->link_buf);
        if (ltxt.len > 0 && st->link_url.len > 0) {
            docx_xb_wrap(&st->pbuf, "[", ltxt, "](", 0);
            docx_xb_wrap(&st->pbuf, 0, st->link_url, ")", 0);
        } else if (ltxt.len > 0) xml_buf_append_raw(&st->pbuf, ltxt);
        docx_xb_clear(&st->link_buf);
        st->in_link = 0;
        st->link_url = STR_EMPTY;
    } else if (str_eq(n, STR("p"))) {
        if (st->p_depth == 1) docx_flush_paragraph(st);
        if (st->p_depth > 0) st->p_depth--;
    } else if (str_eq(n, STR("tc")) && st->tbl_depth == 1 && st->tr_col < PROSE_TBL_MAX_COLS) st->tr_col++;
    else if (str_eq(n, STR("tr")) && st->tbl_depth == 1) docx_flush_table_row(st);
    else if (str_eq(n, STR("tbl"))) {
        if (st->tbl_depth == 1 && st->tbl_row_idx > 0) docx_md_put(st, STR("\n"));
        if (st->tbl_depth > 0) st->tbl_depth--;
    }
}

static b32 codec_docx_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc || !ctx->raw_bytes.data || ctx->raw_bytes.len <= 0) return 0;
    ZipArchive za;
    if (!zip_open(ctx->raw_bytes.data, ctx->raw_bytes.len, ctx->scratch, &za)) {
        if (ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, "Invalid DOCX archive");
        return 0;
    }
    Str doc_xml = STR_EMPTY;
    if (!docx_extract_xml(&za, ctx->scratch, STR("word/document.xml"), DOCX_MAX_XML_BYTES, &doc_xml)) {
        if (ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, "DOCX missing word/document.xml");
        return 0;
    }
    DocxImpState *st = arena_new(ctx->scratch, DocxImpState);
    st->ctx = ctx;
    st->za = &za;
    st->rels = arena_push(ctx->scratch, DocxKV, DOCX_MAX_RELS);
    st->styles = arena_push(ctx->scratch, DocxKV, DOCX_MAX_STYLES);
    st->nums = arena_push(ctx->scratch, DocxKV, DOCX_MAX_NUMS);
    st->comments = arena_push(ctx->scratch, DocxComment, DOCX_MAX_COMMENTS);
    docx_parse_rels(&za, ctx->scratch, st);
    docx_parse_styles(&za, ctx->scratch, st);
    docx_parse_numbering(&za, ctx->scratch, st);
    docx_parse_comments(&za, ctx->scratch, st);

    XmlReader r = xml_reader_from_str(doc_xml);
    XmlTok tok;
    while (xml_next(&r, &tok)) {
        if (tok.kind != XML_ATTR && st->br_pending) {
            if (st->br_pending == DOCX_STEP_2) st->p.has_pagebreak = 1;
            else if (st->in_r) docx_xb_char(&st->rbuf, ' ');
            st->br_pending = 0;
        }
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) docx_handle_open_tag(st, &tok);
        else if (tok.kind == XML_ATTR) docx_handle_attr(st, &tok);
        else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && st->in_r && st->in_t) {
            xml_buf_append_raw(&st->rbuf, (tok.kind == XML_TEXT) ? xml_unescape(ctx->scratch, tok.value) : tok.value);
        } else if (tok.kind == XML_CLOSE_TAG) {
            docx_handle_close_tag(st, &tok);
            st->attr_tag = DOCX_AT_NONE;
            st->attr_rflag = 0u;
        }
    }
    if (st->br_pending == DOCX_STEP_2) st->p.has_pagebreak = 1;
    docx_close_code_fence(st);
    Str md = docx_xb_str(&st->out);
    while (md.len > 1 && md.data[md.len - 1] == '\n' && md.data[md.len - DOCX_STEP_2] == '\n') md.len--;
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang = SYN_LANG_MARKDOWN;
    ctx->out_view = VIEW_WORD;
    ctx->out_paper_a4 = (st->pg_w_twips > 0 && st->pg_h_twips > 0 && st->pg_w_twips <= DOCX_A4_DETECT_MAX_W && st->pg_h_twips >= DOCX_A4_DETECT_MIN_H) ? 1 : 0;
    ctx->out_margin_l_in = (st->mar_l_twips > 0) ? f32_clamp(DOCX_MIN_MARGIN_IN, (f32)st->mar_l_twips / DOCX_TWIPS_PER_INCH_F, DOCX_MAX_MARGIN_IN) : 1.0f;
    ctx->out_margin_r_in = (st->mar_r_twips > 0) ? f32_clamp(DOCX_MIN_MARGIN_IN, (f32)st->mar_r_twips / DOCX_TWIPS_PER_INCH_F, DOCX_MAX_MARGIN_IN) : 1.0f;
    xml_buf_free(&st->out);
    xml_buf_free(&st->pbuf);
    xml_buf_free(&st->rbuf);
    xml_buf_free(&st->link_buf);
    xml_buf_free(&st->row_buf);
    return 1;
}

/* ---- Probe & Preview Metadata ---- */

static b32 codec_docx_probe(const char *path, Str head_bytes) {
    (void)path;
    if (!head_bytes.data || head_bytes.len < DOCX_MAGIC_LEN) return 0;
    u32 sig = zip_rd32(head_bytes.data);
    return sig == ZIP_SIG_LOCAL || sig == ZIP_SIG_EOCD;
}
static b32 codec_docx_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;
    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, DOCX_MAX_IMPORT_BYTES, DOCX_MAX_IMPORT_BYTES, &fv)) return 0;
    b32 ok = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    ZipArchive za;
    Str xml = STR_EMPTY;
    if (zip_open(fv.bytes.data, fv.bytes.len, scratch.arena, &za) &&
        docx_extract_xml(&za, scratch.arena, STR("word/document.xml"), DOCX_PREVIEW_MAX_XML, &xml)) {
        XmlReader r = xml_reader_from_str(xml);
        XmlTok tok;
        XmlBuf pb = {0};
        b32 in_t = 0, truncated = 0;
        while (xml_next(&r, &tok)) {
            if (pb.len >= DOCX_PREVIEW_MAX_MD) {
                truncated = 1;
                break;
            }
            if (tok.kind == XML_OPEN_TAG && str_eq(tok.name, STR("t"))) in_t = 1;
            else if (tok.kind == XML_CLOSE_TAG && str_eq(tok.name, STR("t"))) in_t = 0;
            else if (tok.kind == XML_CLOSE_TAG && str_eq(tok.name, STR("p")) && pb.len > 0) docx_xb_char(&pb, '\n');
            else if (tok.kind == XML_SELF_CLOSE_TAG && str_eq(tok.name, STR("tab"))) docx_xb_char(&pb, ' ');
            else if (tok.kind == XML_SELF_CLOSE_TAG && str_eq(tok.name, STR("br"))) docx_xb_char(&pb, '\n');
            else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && in_t) xml_buf_append_raw(&pb, (tok.kind == XML_TEXT) ? xml_unescape(scratch.arena, tok.value) : tok.value);
        }
        note_codec_format_preview_from_str(STR("DOCX"), docx_xb_str(&pb), out_meta, truncated);
        xml_buf_free(&pb);
        ok = 1;
    }
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}

/* ---- OOXML Export ---- */

static i32 docx_exp_add_rel(DocxExpState *exp, Str target, b32 is_image) {
    for (i32 i = 0; i < exp->rel_count; ++i) if (exp->rels[i].is_image == is_image && str_eq(exp->rels[i].target, target)) return exp->rels[i].id;
    if (exp->rel_count >= DOCX_EXP_MAX_RELS) return IDX_NONE;
    DocxExpRel *rel = &exp->rels[exp->rel_count++];
    rel->id = exp->next_rid++;
    rel->target = str_clone(exp->ctx->scratch, target);
    rel->is_image = is_image;
    return rel->id;
}
static void docx_exp_emit_cmt(DocxExpState *exp, i64 line_s, i64 line_e, b32 is_end) {
    if (!exp->cmt_done) return;
    for (i32 i = 0; i < exp->ctx->comment_count; ++i) {
        const NoteCodecComment *cm = &exp->ctx->comments[i];
        if (!exp->cmt_done[i] && cm->line >= line_s && cm->line < line_e) {
            if (is_end) {
                exp->cmt_done[i] = 1u;
                docx_xb_fmt(&exp->doc, "<w:commentRangeEnd w:id=\"%d\"/><w:r><w:commentReference w:id=\"%d\"/></w:r>", i, i);
            } else docx_xb_fmt(&exp->doc, "<w:commentRangeStart w:id=\"%d\"/>", i);
        }
    }
}
static void docx_exp_emit_align(XmlBuf *b, NoteProseAlign al) {
    if (al == PROSE_ALIGN_CENTER) xml_buf_append_cstr(b, "<w:jc w:val=\"center\"/>");
    else if (al == PROSE_ALIGN_RIGHT) xml_buf_append_cstr(b, "<w:jc w:val=\"right\"/>");
    else if (al == PROSE_ALIGN_JUSTIFY) xml_buf_append_cstr(b, "<w:jc w:val=\"both\"/>");
}

static void docx_exp_emit_drawing(DocxExpState *exp, Str src, Str alt) {
    const NoteAsset *a = exp->ctx->assets ? note_asset_store_find(exp->ctx->assets, src) : 0;
    if (!a || !a->bytes || a->len <= 0) {
        if (alt.len > 0) docx_xb_wrap(&exp->doc, "<w:r><w:t xml:space=\"preserve\">", alt, "</w:t></w:r>", 1);
        return;
    }
    Str aname = str_from_cstr(a->name);
    i32 rid = IDX_NONE;
    for (i32 i = 0; i < exp->media_count; ++i) if (str_eq(exp->media[i].name, aname)) rid = exp->media[i].rid;
    if (rid < 0 && exp->media_count < DOCX_EXP_MAX_MEDIA) {
        XmlBuf b = {0};
        docx_xb_wrap(&b, "media/", aname, 0, 0);
        rid = docx_exp_add_rel(exp, docx_xb_str(&b), 1);
        docx_xb_clear(&b);
        if (rid >= 0) {
            docx_xb_wrap(&b, "word/media/", aname, 0, 0);
            exp->media[exp->media_count++] = (DocxExpMedia){ rid, str_clone(exp->ctx->scratch, aname), str_clone(exp->ctx->scratch, docx_xb_str(&b)), a->bytes, a->len };
        }
        xml_buf_free(&b);
    }
    if (rid < 0) return;
    i32 did = exp->next_docpr++;
    Str nm = (alt.len > 0) ? alt : aname;
    xml_buf_append_cstr(&exp->doc, "<w:r><w:drawing><wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\">");
    docx_xb_fmt(&exp->doc, "<wp:extent cx=\"%d\" cy=\"%d\"/><wp:docPr id=\"%d\" name=\"", DOCX_EMU_IMG_W, DOCX_EMU_IMG_H, did);
    docx_xb_wrap(&exp->doc, 0, nm, "\"/><a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><pic:pic><pic:nvPicPr>", 1);
    docx_xb_fmt(&exp->doc, "<pic:cNvPr id=\"%d\" name=\"", did);
    docx_xb_wrap(&exp->doc, 0, nm, "\"/><pic:cNvPicPr/></pic:nvPicPr><pic:blipFill>", 1);
    docx_xb_fmt(&exp->doc, "<a:blip r:embed=\"rId%d\"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill><pic:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"%d\" cy=\"%d\"/>", rid, DOCX_EMU_IMG_W, DOCX_EMU_IMG_H);
    xml_buf_append_cstr(&exp->doc, "</a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></pic:spPr></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r>");
}
static void docx_exp_emit_run(DocxExpState *exp, Str text, u32 fl) {
    if (text.len <= 0) return;
    xml_buf_append_cstr(&exp->doc, "<w:r>");
    if (fl != 0u) {
        xml_buf_append_cstr(&exp->doc, "<w:rPr>");
        if (fl & PROSE_ST_BOLD) xml_buf_append_cstr(&exp->doc, "<w:b/>");
        if (fl & PROSE_ST_ITALIC) xml_buf_append_cstr(&exp->doc, "<w:i/>");
        if (fl & PROSE_ST_UNDER) xml_buf_append_cstr(&exp->doc, "<w:u w:val=\"single\"/>");
        if (fl & PROSE_ST_STRIKE) xml_buf_append_cstr(&exp->doc, "<w:strike/>");
        if (fl & PROSE_ST_HIGHLIGHT) xml_buf_append_cstr(&exp->doc, "<w:highlight w:val=\"yellow\"/>");
        if (fl & PROSE_ST_CODE) xml_buf_append_cstr(&exp->doc, "<w:rFonts w:ascii=\"Consolas\" w:hAnsi=\"Consolas\" w:cs=\"Consolas\"/><w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"F0F0F0\"/>");
        if (fl & PROSE_ST_LINK) xml_buf_append_cstr(&exp->doc, "<w:color w:val=\"0563C1\"/>");
        xml_buf_append_cstr(&exp->doc, "</w:rPr>");
    }
    docx_xb_wrap(&exp->doc, "<w:t xml:space=\"preserve\">", text, "</w:t></w:r>", 1);
}
static void docx_exp_emit_inline(DocxExpState *exp, Str line) {
    NoteProseInlineIter it;
    note_prose_inline_init(&it, line);
    NoteProseRun run;
    while (note_prose_inline_next(&it, &run)) {
        if (run.kind == RUN_IMAGE) {
            docx_exp_emit_drawing(exp, run.url, run.text);
            continue;
        }
        i32 rid = ((run.flags & PROSE_ST_LINK) != 0u && run.url.len > 0) ? docx_exp_add_rel(exp, run.url, 0) : IDX_NONE;
        if (rid >= 0) docx_xb_fmt(&exp->doc, "<w:hyperlink r:id=\"rId%d\">", rid);
        docx_exp_emit_run(exp, run.text, run.flags);
        if (rid >= 0) xml_buf_append_cstr(&exp->doc, "</w:hyperlink>");
    }
}

static void docx_exp_emit_block(DocxExpState *exp, const NoteProseIter *it, const NoteProseBlock *blk) {
    if (blk->kind == PROSE_BLANK) return;
    if (blk->kind == PROSE_PAGEBREAK) {
        xml_buf_append_cstr(&exp->doc, "<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>");
    } else if (blk->kind == PROSE_HR) {
        xml_buf_append_cstr(&exp->doc, "<w:p><w:pPr><w:pBdr><w:bottom w:val=\"single\" w:sz=\"6\" w:space=\"1\" w:color=\"CCCCCC\"/></w:pBdr></w:pPr></w:p>");
    } else if (blk->kind == PROSE_TABLE) {
        xml_buf_append_cstr(&exp->doc, "<w:tbl><w:tblPr><w:tblBorders><w:top w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"CCCCCC\"/><w:left w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"CCCCCC\"/><w:bottom w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"CCCCCC\"/><w:right w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"CCCCCC\"/><w:insideH w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"CCCCCC\"/><w:insideV w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"CCCCCC\"/></w:tblBorders></w:tblPr>");
        for (i64 r = blk->start_line; r < blk->end_line; ++r) {
            if (r == blk->start_line + 1) continue;
            b32 is_hdr = (r == blk->start_line);
            i64 ce = is_hdr ? blk->tbl_body_start : (r + 1);
            i32 nc = note_prose_tbl_row(it, r, exp->tbl_cells);
            xml_buf_append_cstr(&exp->doc, "<w:tr>");
            for (i32 c = 0; c < blk->tbl_cols; ++c) {
                xml_buf_append_cstr(&exp->doc, is_hdr ? "<w:tc><w:tcPr><w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"F4F4F4\"/></w:tcPr><w:p>" : "<w:tc><w:p>");
                if (blk->tbl_aligns[c] != PROSE_ALIGN_LEFT) {
                    xml_buf_append_cstr(&exp->doc, "<w:pPr>");
                    docx_exp_emit_align(&exp->doc, blk->tbl_aligns[c]);
                    xml_buf_append_cstr(&exp->doc, "</w:pPr>");
                }
                if (c == 0) docx_exp_emit_cmt(exp, r, ce, 0);
                if (c < nc) docx_exp_emit_inline(exp, exp->tbl_cells[c]);
                if (c == 0) docx_exp_emit_cmt(exp, r, ce, 1);
                xml_buf_append_cstr(&exp->doc, "</w:p></w:tc>");
            }
            xml_buf_append_cstr(&exp->doc, "</w:tr>");
        }
        xml_buf_append_cstr(&exp->doc, "</w:tbl>");
    } else if (blk->kind == PROSE_CODE_FENCE) {
        for (i64 ln = blk->start_line; ln < blk->end_line; ++ln) {
            xml_buf_append_cstr(&exp->doc, "<w:p><w:pPr><w:pStyle w:val=\"CodeBlock\"/><w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"F4F4F4\"/></w:pPr>");
            docx_exp_emit_cmt(exp, ln, ln + 1, 0);
            docx_exp_emit_run(exp, note_prose_read_line(it, ln), PROSE_ST_CODE);
            docx_exp_emit_cmt(exp, ln, ln + 1, 1);
            xml_buf_append_cstr(&exp->doc, "</w:p>");
        }
    } else {
        xml_buf_append_cstr(&exp->doc, "<w:p>");
        if (blk->kind == PROSE_HEADING || blk->kind == PROSE_LIST_ITEM || blk->kind == PROSE_QUOTE || blk->align != PROSE_ALIGN_LEFT) {
            xml_buf_append_cstr(&exp->doc, "<w:pPr>");
            if (blk->kind == PROSE_HEADING) docx_xb_fmt(&exp->doc, "<w:pStyle w:val=\"Heading%d\"/>", i32_clamp(1, blk->heading_level, DOCX_MAX_HEAD_LVL));
            else if (blk->kind == PROSE_LIST_ITEM) {
                docx_xb_fmt(&exp->doc, "<w:numPr><w:ilvl w:val=\"%d\"/><w:numId w:val=\"%d\"/></w:numPr>",
                            i32_clamp(0, blk->list_indent / DOCX_LIST_INDENT_STEP, DOCX_MAX_LIST_LVL),
                            blk->list_ordered ? DOCX_NUM_ORDERED_ID : DOCX_NUM_BULLET_ID);
            } else if (blk->kind == PROSE_QUOTE) xml_buf_append_cstr(&exp->doc, "<w:pStyle w:val=\"Quote\"/><w:ind w:left=\"720\"/><w:pBdr><w:left w:val=\"single\" w:sz=\"12\" w:space=\"8\" w:color=\"999999\"/></w:pBdr>");
            docx_exp_emit_align(&exp->doc, blk->align);
            xml_buf_append_cstr(&exp->doc, "</w:pPr>");
        }
        docx_exp_emit_cmt(exp, blk->start_line, blk->end_line, 0);
        if (blk->kind == PROSE_IMAGE) docx_exp_emit_drawing(exp, blk->img_src, blk->img_alt);
        else {
            if (blk->kind == PROSE_LIST_ITEM && blk->is_checkbox) docx_exp_emit_run(exp, blk->checked ? STR("[x] ") : STR("[ ] "), 0u);
            docx_exp_emit_inline(exp, blk->text);
        }
        docx_exp_emit_cmt(exp, blk->start_line, blk->end_line, 1);
        xml_buf_append_cstr(&exp->doc, "</w:p>");
    }
}

static void docx_exp_add_xml(ZipWriter *zw, Str name, const XmlBuf *b) { zip_writer_add(zw, name, docx_xb_str(b), 1); }
static void docx_exp_build_parts(DocxExpState *exp, ZipWriter *zw, b32 has_cmts) {
    static const char kXmlHdr[] = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    static const char kRootRels[] = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/></Relationships>";
    static const char kNumberingXml[] = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:abstractNum w:abstractNumId=\"0\"><w:lvl w:ilvl=\"0\"><w:numFmt w:val=\"bullet\"/><w:lvlText w:val=\"-\"/></w:lvl></w:abstractNum><w:abstractNum w:abstractNumId=\"1\"><w:lvl w:ilvl=\"0\"><w:numFmt w:val=\"decimal\"/><w:lvlText w:val=\"%1.\"/></w:lvl></w:abstractNum><w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num><w:num w:numId=\"2\"><w:abstractNumId w:val=\"1\"/></w:num></w:numbering>";
    XmlBuf b = {0};
    xml_buf_append_cstr(&b, kXmlHdr);
    xml_buf_append_cstr(&b, "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Default Extension=\"png\" ContentType=\"image/png\"/><Default Extension=\"jpg\" ContentType=\"image/jpeg\"/><Default Extension=\"jpeg\" ContentType=\"image/jpeg\"/><Default Extension=\"gif\" ContentType=\"image/gif\"/><Default Extension=\"bmp\" ContentType=\"image/bmp\"/><Default Extension=\"webp\" ContentType=\"image/webp\"/><Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/><Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/><Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>");
    if (has_cmts) xml_buf_append_cstr(&b, "<Override PartName=\"/word/comments.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.comments+xml\"/>");
    xml_buf_append_cstr(&b, "</Types>");
    docx_exp_add_xml(zw, STR("[Content_Types].xml"), &b);
    docx_xb_clear(&b);
    xml_buf_append_cstr(&b, kXmlHdr);
    xml_buf_append_cstr(&b, "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/></w:style>");
    for (i32 h = 1; h <= DOCX_MAX_HEAD_LVL; ++h) {
        docx_xb_fmt(&b, "<w:style w:type=\"paragraph\" w:styleId=\"Heading%d\"><w:name w:val=\"heading %d\"/><w:pPr><w:outlineLvl w:val=\"%d\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"%d\"/></w:rPr></w:style>",
                    h, h, h - 1, i32_max(DOCX_H_SZ_MIN, DOCX_H1_SZ - (h - 1) * DOCX_H_SZ_STEP));
    }
    xml_buf_append_cstr(&b, "<w:style w:type=\"paragraph\" w:styleId=\"Quote\"><w:name w:val=\"Quote\"/><w:pPr><w:ind w:left=\"720\"/><w:pBdr><w:left w:val=\"single\" w:sz=\"12\" w:space=\"8\" w:color=\"999999\"/></w:pBdr></w:pPr></w:style><w:style w:type=\"paragraph\" w:styleId=\"CodeBlock\"><w:name w:val=\"CodeBlock\"/><w:rPr><w:rFonts w:ascii=\"Consolas\" w:hAnsi=\"Consolas\" w:cs=\"Consolas\"/></w:rPr></w:style></w:styles>");
    docx_exp_add_xml(zw, STR("word/styles.xml"), &b);
    docx_xb_clear(&b);
    xml_buf_append_cstr(&b, kXmlHdr);
    xml_buf_append_cstr(&b, "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/><Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering\" Target=\"numbering.xml\"/>");
    if (has_cmts) xml_buf_append_cstr(&b, "<Relationship Id=\"rId3\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/comments\" Target=\"comments.xml\"/>");
    for (i32 i = 0; i < exp->rel_count; ++i) {
        const DocxExpRel *rel = &exp->rels[i];
        docx_xb_fmt(&b, "<Relationship Id=\"rId%d\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/%s\" Target=\"", rel->id, rel->is_image ? "image" : "hyperlink");
        docx_xb_wrap(&b, 0, rel->target, rel->is_image ? "\"/>" : "\" TargetMode=\"External\"/>", 1);
    }
    xml_buf_append_cstr(&b, "</Relationships>");
    docx_exp_add_xml(zw, STR("word/_rels/document.xml.rels"), &b);
    zip_writer_add(zw, STR("_rels/.rels"), str_from_cstr(kRootRels), 1);
    zip_writer_add(zw, STR("word/numbering.xml"), str_from_cstr(kNumberingXml), 1);
    docx_exp_add_xml(zw, STR("word/document.xml"), &exp->doc);
    if (has_cmts) {
        docx_xb_clear(&b);
        xml_buf_append_cstr(&b, kXmlHdr);
        xml_buf_append_cstr(&b, "<w:comments xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">");
        for (i32 i = 0; i < exp->ctx->comment_count; ++i) {
            const NoteCodecComment *cm = &exp->ctx->comments[i];
            docx_xb_fmt(&b, "<w:comment w:id=\"%d\" w:author=\"", i);
            docx_xb_wrap(&b, 0, cm->author[0] ? str_from_cstr(cm->author) : STR("Author"), "\"><w:p><w:r><w:t xml:space=\"preserve\">", 1);
            docx_xb_wrap(&b, 0, str_from_cstr(cm->text), "</w:t></w:r></w:p></w:comment>", 1);
        }
        xml_buf_append_cstr(&b, "</w:comments>");
        docx_exp_add_xml(zw, STR("word/comments.xml"), &b);
    }
    xml_buf_free(&b);
    for (i32 i = 0; i < exp->media_count; ++i) zip_writer_add(zw, exp->media[i].zip_path, str_make(exp->media[i].bytes, exp->media[i].len), 1);
}
static b32 codec_docx_export(const NoteCodecExportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc || !ctx->out_bytes || !ctx->out_len) return 0;
    *ctx->out_bytes = 0;
    *ctx->out_len = 0;
    b32 has_cmts = (ctx->comments != 0 && ctx->comment_count > 0);
    DocxExpState *exp = arena_new(ctx->scratch, DocxExpState);
    exp->ctx = ctx;
    exp->next_rid = has_cmts ? (DOCX_RID_COMMENTS + 1) : (DOCX_RID_NUMBERING + 1);
    exp->next_docpr = 1;
    if (has_cmts) exp->cmt_done = arena_push(ctx->scratch, u8, ctx->comment_count);
    xml_buf_append_cstr(&exp->doc, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><w:body>");
    NoteProseIter it;
    note_prose_iter_begin(&it, ctx->scratch, ctx->doc);
    NoteProseBlock *blk = arena_new(ctx->scratch, NoteProseBlock);
    while (note_prose_iter_next(&it, blk)) docx_exp_emit_block(exp, &it, blk);
    if (has_cmts) {
        b32 any_left = 0;
        for (i32 i = 0; i < ctx->comment_count; ++i) {
            if (!exp->cmt_done[i]) any_left = 1;
        }
        if (any_left) {
            xml_buf_append_cstr(&exp->doc, "<w:p>");
            docx_exp_emit_cmt(exp, 0, I64_MAX, 0);
            docx_exp_emit_cmt(exp, 0, I64_MAX, 1);
            xml_buf_append_cstr(&exp->doc, "</w:p>");
        }
    }
    i32 pg_w = ctx->paper_a4 ? DOCX_A4_W_TWIPS : DOCX_LETTER_W_TWIPS;
    i32 pg_h = ctx->paper_a4 ? DOCX_A4_H_TWIPS : DOCX_LETTER_H_TWIPS;
    i32 mar_l = (i32)(((ctx->margin_l_in > 0.0f) ? ctx->margin_l_in : 1.0f) * DOCX_TWIPS_PER_INCH_F + DOCX_ROUND_HALF);
    i32 mar_r = (i32)(((ctx->margin_r_in > 0.0f) ? ctx->margin_r_in : 1.0f) * DOCX_TWIPS_PER_INCH_F + DOCX_ROUND_HALF);
    docx_xb_fmt(&exp->doc, "<w:sectPr><w:pgSz w:w=\"%d\" w:h=\"%d\"/><w:pgMar w:top=\"%d\" w:right=\"%d\" w:bottom=\"%d\" w:left=\"%d\"/></w:sectPr></w:body></w:document>",
                pg_w, pg_h, DOCX_TWIPS_PER_INCH, mar_r, DOCX_TWIPS_PER_INCH, mar_l);
    ZipWriter zw;
    zip_writer_init(&zw);
    docx_exp_build_parts(exp, &zw, has_cmts);
    b32 ok = zip_writer_finish(&zw, ctx->out_bytes, ctx->out_len);
    zip_writer_free(&zw);
    xml_buf_free(&exp->doc);
    return ok;
}

static void note_codec_docx_register(void) {
    NoteFormatCodec codec = {
        .id = CODEC_ID_DOCX, .name = "Word Document", .short_name = "DOCX",
        .default_ext = ".docx", .exts = ".docx",
        .magic = kDocxMagicLocal, .magic_len = DOCX_MAGIC_LEN,
        .flags = CODEC_F_READ | CODEC_F_WRITE | CODEC_F_EXPORT | CODEC_F_LOSSY_WARN | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH,
        .default_view = VIEW_WORD, .max_import_bytes = DOCX_MAX_IMPORT_BYTES,
        .probe = codec_docx_probe, .probe_meta = codec_docx_probe_meta,
        .import_doc = codec_docx_import, .export_doc = codec_docx_export,
    };
    note_codec_register(&codec);
}
