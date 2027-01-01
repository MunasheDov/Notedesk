#pragma once

/*
 * app/note_codec_pdf.h — Pure-C11 Common-Subset PDF Reader (Text + ToUnicode + JPEG Images).
 *
 * Detects %PDF- within first 1024 bytes, rejects /Encrypt PDFs cleanly, parses classic xref +
 * sequential object scan + PDF 1.5+ ObjStm, walks /Pages (depth 32, max 500 pages), inflates
 * /FlateDecode via base/base_inflate.h, decodes /ToUnicode CMaps, UTF-16BE BOM & WinAnsi in
 * BT..ET blocks, extracts /DCTDecode JPEGs to NoteAssetStore (asset://img_N.jpg), emits Markdown.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_zip.h"
#include "base/base_xml.h"
#include "app/note_codec.h"

enum {
    PDFR_SIG_LEN          = 5,    PDFR_HDR_SCAN_MAX     = 1024, PDFR_TAIL_SCAN_MAX    = 2048,
    PDFR_MAX_IMPORT_BYTES = 64 * 1024 * 1024, PDFR_MAX_OUT_BYTES    = 32 * 1024 * 1024,
    PDFR_PREVIEW_READ_CAP = 8 * 1024 * 1024,  PDFR_PREVIEW_OUT_CAP  = 4096,
    PDFR_MAX_STREAM_OUT   = 8 * 1024 * 1024,  PDFR_STREAM_INIT_CAP  = 8192,
    PDFR_STREAM_MIN_MUL   = 4,    PDFR_MAX_OBJS         = 32768, PDFR_HASH_CAP        = 65536,
    PDFR_INIT_OBJ_CAP     = 256,  PDFR_MAX_PREV_HOPS    = 16,    PDFR_MAX_PAGES       = 500,
    PDFR_MAX_TREE_DEPTH   = 32,   PDFR_MAX_TREE_VISITS  = 2048,  PDFR_MAX_OBJSTMS      = 256,
    PDFR_MAX_OBJSTM_BYTES = 4 * 1024 * 1024,
    PDFR_MAX_PAGE_FONTS   = 64,   PDFR_MAX_CMAP_CHARS   = 4096,  PDFR_MAX_CMAP_RANGES = 512,
    PDFR_MAX_IMAGES       = 32,   PDFR_MAX_IMAGE_BYTES  = 16 * 1024 * 1024, PDFR_IMG_NAME_CAP = 32,
    PDFR_MAX_OPS          = 8,    PDFR_MAX_FORM_DEPTH   = 4,     PDFR_UTF8_PAIR_CAP   = 16,
    PDFR_MAX_FORM_DO_PAGE = 64,   PDFR_MAX_FORM_DO_DOC  = 512,
    PDFR_CP1252_LO        = 0x80u, PDFR_CP1252_HI       = 0x9Fu, PDFR_CP1252_COUNT    = 32,
    PDFR_HEX_SHIFT        = 4,    PDFR_OCT_SHIFT        = 3,     PDFR_OCT_MAX_DIGS    = 3,
    PDFR_UTF16_HI_LO      = 0xD800u, PDFR_UTF16_HI_HI   = 0xDBFFu,
    PDFR_UTF16_LO_LO      = 0xDC00u, PDFR_UTF16_LO_HI   = 0xDFFFu,
    PDFR_UTF16_SURR_SHIFT = 10,   PDFR_UTF16_SURR_BASE  = 0x10000u,
    PDFR_JPEG_SOI_0       = 0xFFu, PDFR_JPEG_SOI_1      = 0xD8u,
    PDFR_BOM_FE           = 0xFEu, PDFR_BOM_FF          = 0xFFu,
    PDFR_TWO              = 2,    PDFR_THREE            = 3,     PDFR_FOUR            = 4,
    PDFR_SIX              = 6,    PDFR_SEVEN            = 7,     PDFR_EIGHT           = 8,
    PDFR_NINE             = 9,    PDFR_TEN              = 10,    PDFR_ELEVEN          = 11,
    PDFR_TWELVE           = 12,   PDFR_DEC_BASE         = 10,    PDFR_HASH_MUL        = 2654435761u,
};
static const f64 PDFR_Y_BREAK_EPS     = 0.5;
static const f64 PDFR_PARA_GAP_MULT   = 1.75;
static const f64 PDFR_SPACE_TX_MULT   = 0.22;
static const f64 PDFR_TJ_SPACE_THRESH = -140.0;
static const f64 PDFR_DEF_FONT_SZ     = 12.0;
static const u8  kPdfMagic[PDFR_SIG_LEN] = { '%', 'P', 'D', 'F', '-' };
static const u16 kPdfCp1252[PDFR_CP1252_COUNT] = {
    0x20ACu, 0xFFFDu, 0x201Au, 0x0192u, 0x201Eu, 0x2026u, 0x2020u, 0x2021u,
    0x02C6u, 0x2030u, 0x0160u, 0x2039u, 0x0152u, 0xFFFDu, 0x017Du, 0xFFFDu,
    0xFFFDu, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2013u, 0x2014u,
    0x02DCu, 0x2122u, 0x0161u, 0x203Au, 0x0153u, 0xFFFDu, 0x017Eu, 0x0178u,
};

typedef struct { i32 num, gen; isize off, body_start, body_end, ext_len; const u8 *ext_data; } PdfRObj;
typedef struct { i32 obj_num; Str inherited_res; } PdfRPageRef;
typedef struct { i32 obj_num; char name[PDFR_IMG_NAME_CAP]; b32 emitted; } PdfRImgSlot;
typedef struct { u32 src; u8 src_bytes, utf8_len, utf8[PDFR_UTF8_PAIR_CAP]; } PdfRCmapChar;
typedef struct { u32 lo, hi, dst_cp; u8 src_bytes; } PdfRCmapRange;
typedef struct {
    Str            res_name;
    b32            has_cmap;
    u8             code_bytes;
    PdfRCmapChar  *chars;
    i32            char_count, range_count;
    PdfRCmapRange *ranges;
} PdfRFont;
typedef struct { u8 *data; isize len; } PdfRHeapBuf;
typedef struct {
    Arena           *scratch;
    Str              raw;
    isize            hdr_off, img_total_bytes, max_out_bytes;
    PdfRObj         *objs;
    i32             *hash_tbl;
    i32              obj_count, obj_cap, root_num, page_count, objstm_count, img_count, form_do_total;
    b32              encrypted, capped, oom;
    PdfRPageRef     *pages;
    PdfRHeapBuf     *objstm_bufs;
    NoteAssetStore **assets;
    PdfRImgSlot      imgs[PDFR_MAX_IMAGES];
    XmlBuf           out;
} PdfRDoc;

typedef u8 PdfROpKind;
enum { PDFR_OP_NONE = 0, PDFR_OP_NUM = 1, PDFR_OP_NAME = 2, PDFR_OP_STR = 3, PDFR_OP_ARR = 4 };
typedef struct { PdfROpKind kind; f64 num; Str str; } PdfROperand;
typedef struct {
    PdfRDoc        *doc;
    Arena          *arena;
    const PdfRFont *fonts;
    const PdfRFont *cur_font;
    i32             font_count, form_depth, form_do_page;
    i32             form_anc[PDFR_MAX_FORM_DEPTH];
    Str             res_dict;
    f64             font_sz, cur_x, cur_y;
    b32             in_bt, has_pos, line_has_text, emitted_any;
} PdfRTextCtx;

/* ---- Lexical & Token Helpers ---- */

static inline b32 pdfr_is_ws(u8 c) {
    return c == 0u || c == '\t' || c == '\n' || c == '\f' || c == '\r' || c == ' ';
}
static inline b32 pdfr_is_delim(u8 c) {
    return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' ||
           c == ']' || c == '{' || c == '}' || c == '/' || c == '%';
}
static inline b32 pdfr_is_sep(u8 c) { return pdfr_is_ws(c) || pdfr_is_delim(c); }

static isize pdfr_find_header(Str raw) {
    isize lim = isize_min(raw.len, (isize)PDFR_HDR_SCAN_MAX);
    for (isize i = 0; i + PDFR_SIG_LEN <= lim; ++i) {
        if (mem_eq(raw.data + i, kPdfMagic, PDFR_SIG_LEN)) return i;
    }
    return IDX_NONE;
}

static isize pdfr_find_kw(const u8 *s, isize len, isize from, const char *kw, isize klen, b32 bound) {
    for (isize p = from; p + klen <= len; ++p) {
        if (s[p] == (u8)kw[0] && mem_eq(s + p, kw, (usize)klen) &&
            (!bound || ((p == from || pdfr_is_sep(s[p - 1])) &&
                        (p + klen == len || pdfr_is_sep(s[p + klen]))))) return p;
    }
    return IDX_NONE;
}

static isize pdfr_skip_ws(const u8 *s, isize len, isize p) {
    while (p < len) {
        if (pdfr_is_ws(s[p])) p++;
        else if (s[p] == '%') {
            while (p < len && s[p] != '\n' && s[p] != '\r') p++;
        } else break;
    }
    return p;
}

static isize pdfr_skip_str(const u8 *s, isize len, isize p) {
    if (p >= len || s[p] != '(') return p;
    i32 d = 1;
    for (p++; p < len && d > 0; ++p) {
        if (s[p] == '\\' && p + 1 < len) p++;
        else if (s[p] == '(') d++;
        else if (s[p] == ')') d--;
    }
    return p;
}

static isize pdfr_skip_val(const u8 *s, isize len, isize p, i32 depth) {
    p = pdfr_skip_ws(s, len, p);
    if (p >= len || depth > PDFR_MAX_TREE_DEPTH) return p;
    if (s[p] == '(') return pdfr_skip_str(s, len, p);
    if ((s[p] == '<' && p + 1 < len && s[p + 1] == '<') || s[p] == '[') {
        b32 is_dict = (s[p] == '<') ? 1 : 0;
        p += is_dict ? PDFR_TWO : 1;
        while (p < len) {
            p = pdfr_skip_ws(s, len, p);
            if (is_dict && p + 1 < len && s[p] == '>' && s[p + 1] == '>') return p + PDFR_TWO;
            if (!is_dict && p < len && s[p] == ']') return p + 1;
            isize prev = p;
            p = pdfr_skip_val(s, len, p, depth + 1);
            if (p <= prev) p++;
        }
        return p;
    }
    if (s[p] == '<') {
        for (p++; p < len && s[p] != '>'; ++p) {}
        return (p < len) ? (p + 1) : p;
    }
    if (s[p] == '/') p++;
    while (p < len && !pdfr_is_sep(s[p])) p++;
    return p;
}

static b32 pdfr_read_int(const u8 *s, isize len, isize *io_p, isize *out_v) {
    isize p = pdfr_skip_ws(s, len, *io_p);
    if (p >= len) return 0;
    b32 neg = (s[p] == '-') ? 1 : 0;
    if (s[p] == '-' || s[p] == '+') p++;
    if (p >= len || !ascii_is_digit(s[p])) return 0;
    i64 v = 0;
    while (p < len && ascii_is_digit(s[p])) {
        if (v < (I64_MAX - PDFR_DEC_BASE) / PDFR_DEC_BASE) v = v * PDFR_DEC_BASE + (i64)(s[p] - '0');
        p++;
    }
    if (p < len && !pdfr_is_sep(s[p])) return 0;
    *io_p = p;
    *out_v = (isize)(neg ? -v : v);
    return 1;
}

static b32 pdfr_read_ref(const u8 *s, isize len, isize *io_p, i32 *out_num) {
    isize p = *io_p;
    isize n = 0;
    isize g = 0;
    if (!pdfr_read_int(s, len, &p, &n) || n <= 0 || !pdfr_read_int(s, len, &p, &g) || g < 0) return 0;
    p = pdfr_skip_ws(s, len, p);
    if (p >= len || s[p] != 'R' || (p + 1 < len && !pdfr_is_sep(s[p + 1]))) return 0;
    *io_p = p + 1;
    *out_num = (i32)n;
    return 1;
}

static isize pdfr_decode_hex(const u8 *s, isize len, u8 *dst, isize cap, u32 *out_v, i32 *out_nibs) {
    isize out = 0;
    i32 hi = IDX_NONE;
    i32 nibs = 0;
    u32 val = 0u;
    for (isize i = 0; i < len && s[i] != '>'; ++i) {
        i32 v = str_hex_val(s[i]);
        if (v < 0) continue;
        val = (val << PDFR_HEX_SHIFT) | (u32)v;
        nibs++;
        if (hi < 0) hi = v;
        else {
            if (dst && out < cap) dst[out++] = (u8)((hi << PDFR_HEX_SHIFT) | v);
            hi = IDX_NONE;
        }
    }
    if (hi >= 0 && dst && out < cap) dst[out++] = (u8)(hi << PDFR_HEX_SHIFT);
    if (dst && out <= cap) dst[out] = 0u;
    if (out_v) *out_v = val;
    if (out_nibs) *out_nibs = nibs;
    return out;
}

/* ---- Object Table & Dictionary Access ---- */

static PdfRObj *pdfr_obj_find(PdfRDoc *d, i32 num) {
    if (!d->hash_tbl || num <= 0) return 0;
    u32 mask = (u32)(PDFR_HASH_CAP - 1);
    u32 slot = ((u32)num * (u32)PDFR_HASH_MUL) & mask;
    for (i32 pr = 0; pr < PDFR_HASH_CAP; ++pr) {
        i32 idx = d->hash_tbl[slot];
        if (idx == IDX_NONE) return 0;
        if (d->objs[idx].num == num) return &d->objs[idx];
        slot = (slot + 1u) & mask;
    }
    return 0;
}

static PdfRObj *pdfr_obj_upsert(PdfRDoc *d, i32 num, b32 overwrite) {
    if (num <= 0 || !d->hash_tbl) return 0;
    PdfRObj *ex = pdfr_obj_find(d, num);
    if (ex) return overwrite ? ex : 0;
    if (d->obj_count >= PDFR_MAX_OBJS) return 0;
    if (d->obj_count >= d->obj_cap) {
        i32 ncap = i32_min((d->obj_cap > 0) ? (d->obj_cap * PDFR_TWO) : PDFR_INIT_OBJ_CAP, PDFR_MAX_OBJS);
        PdfRObj *no = (PdfRObj *)os_mem_realloc(d->objs, (usize)ncap * sizeof(PdfRObj));
        if (!no) return 0;
        d->objs = no;
        d->obj_cap = ncap;
    }
    i32 idx = d->obj_count++;
    PdfRObj *o = &d->objs[idx];
    *o = (PdfRObj){ .num = num, .off = IDX_NONE, .body_start = IDX_NONE, .body_end = IDX_NONE };
    u32 mask = (u32)(PDFR_HASH_CAP - 1);
    u32 slot = ((u32)num * (u32)PDFR_HASH_MUL) & mask;
    while (d->hash_tbl[slot] != IDX_NONE) slot = (slot + 1u) & mask;
    d->hash_tbl[slot] = idx;
    return o;
}

static Str pdfr_obj_body(PdfRDoc *d, i32 num) {
    PdfRObj *o = pdfr_obj_find(d, num);
    if (!o) return STR_EMPTY;
    if (o->ext_data && o->ext_len > 0) return str_make(o->ext_data, o->ext_len);
    if (o->body_start >= 0 && o->body_end > o->body_start) {
        return str_make(d->raw.data + o->body_start, o->body_end - o->body_start);
    }
    if (o->off < 0 || o->off >= d->raw.len) return STR_EMPTY;
    const u8 *s = d->raw.data;
    isize len = d->raw.len;
    isize p = o->off;
    isize on = 0;
    isize og = 0;
    if (!pdfr_read_int(s, len, &p, &on) || !pdfr_read_int(s, len, &p, &og)) return STR_EMPTY;
    p = pdfr_skip_ws(s, len, p);
    if (len - p < PDFR_THREE || !mem_eq(s + p, "obj", PDFR_THREE)) return STR_EMPTY;
    p += PDFR_THREE;
    if (p < len && !pdfr_is_sep(s[p])) return STR_EMPTY;
    o->body_start = pdfr_skip_ws(s, len, p);
    o->body_end = pdfr_find_kw(s, len, o->body_start, "endobj", PDFR_SIX, 1);
    if (o->body_end < 0) o->body_end = len;
    return (o->body_end > o->body_start) ? str_make(s + o->body_start, o->body_end - o->body_start) : STR_EMPTY;
}

static Str pdfr_extract_dict(Str body) {
    isize p = pdfr_skip_ws(body.data, body.len, 0);
    if (p + 1 >= body.len || body.data[p] != '<' || body.data[p + 1] != '<') return STR_EMPTY;
    isize end = pdfr_skip_val(body.data, body.len, p, 0);
    return (end > p + PDFR_THREE) ? str_make(body.data + p, end - p) : STR_EMPTY;
}

static b32 pdfr_dict_next(Str dict, isize *io_p, Str *ok, Str *ov) {
    isize lim = dict.len - PDFR_TWO;
    isize p = pdfr_skip_ws(dict.data, lim, *io_p);
    if (p >= lim || dict.data[p] != '/') return 0;
    isize ks = p + 1;
    isize ke = ks;
    while (ke < lim && !pdfr_is_sep(dict.data[ke])) ke++;
    isize vs = pdfr_skip_ws(dict.data, lim, ke);
    isize ve = pdfr_skip_val(dict.data, lim, vs, 0);
    if (ve < lim) {
        isize rp = vs;
        i32 rn = 0;
        if (pdfr_read_ref(dict.data, lim, &rp, &rn)) ve = rp;
    }
    *ok = str_make(dict.data + ks, ke - ks);
    *ov = (ve > vs) ? str_make(dict.data + vs, ve - vs) : STR_EMPTY;
    *io_p = (ve > ke) ? ve : (ke + 1);
    return 1;
}

static b32 pdfr_dict_val(Str dict, const char *key, Str *ov) {
    if (ov) *ov = STR_EMPTY;
    if (dict.len < PDFR_FOUR || dict.data[0] != '<' || dict.data[1] != '<') return 0;
    isize p = PDFR_TWO;
    Str k = STR_EMPTY;
    Str v = STR_EMPTY;
    while (pdfr_dict_next(dict, &p, &k, &v)) {
        if (str_eq_cstr(k, key)) {
            if (ov) *ov = v;
            return 1;
        }
    }
    return 0;
}

static Str pdfr_dict_name(Str dict, const char *key) {
    Str v = STR_EMPTY;
    if (!pdfr_dict_val(dict, key, &v) || v.len < PDFR_TWO || v.data[0] != '/') return STR_EMPTY;
    isize e = 1;
    while (e < v.len && !pdfr_is_sep(v.data[e])) e++;
    return str_make(v.data + 1, e - 1);
}

static b32 pdfr_dict_ref(Str dict, const char *key, i32 *on) {
    Str v = STR_EMPTY;
    isize p = 0;
    return pdfr_dict_val(dict, key, &v) && pdfr_read_ref(v.data, v.len, &p, on);
}

static b32 pdfr_dict_int(PdfRDoc *d, Str dict, const char *key, isize *ov) {
    Str v = STR_EMPTY;
    if (!pdfr_dict_val(dict, key, &v)) return 0;
    isize p = 0;
    i32 rn = 0;
    if (d && pdfr_read_ref(v.data, v.len, &p, &rn)) {
        Str rb = pdfr_obj_body(d, rn);
        p = 0;
        return pdfr_read_int(rb.data, rb.len, &p, ov);
    }
    p = 0;
    return pdfr_read_int(v.data, v.len, &p, ov);
}

static Str pdfr_dict_res(PdfRDoc *d, Str dict, const char *key) {
    Str v = STR_EMPTY;
    if (!pdfr_dict_val(dict, key, &v)) return STR_EMPTY;
    if (v.len >= PDFR_FOUR && v.data[0] == '<' && v.data[1] == '<') return v;
    isize p = 0;
    i32 rn = 0;
    return pdfr_read_ref(v.data, v.len, &p, &rn) ? pdfr_extract_dict(pdfr_obj_body(d, rn)) : STR_EMPTY;
}

static b32 pdfr_has_encrypt(Str dict) {
    Str v = STR_EMPTY;
    return pdfr_dict_val(dict, "Encrypt", &v) && v.len > 0 && !str_eq(str_trim(v), STR("null"));
}

/* ---- Stream Extraction & Decompression ---- */

static b32 pdfr_inflate_buf(Arena *scr, const u8 *src, isize slen, u8 **ob, isize *ol) {
    isize cap = isize_min(isize_max((isize)PDFR_STREAM_INIT_CAP, slen * PDFR_STREAM_MIN_MUL), PDFR_MAX_STREAM_OUT);
    while (cap <= PDFR_MAX_STREAM_OUT) {
        u8 *dst = (u8 *)os_mem_alloc((usize)cap + 1u);
        if (!dst) return 0;
        isize got = zlib_decompress(src, slen, dst, cap, scr);
        if (got < 0 && zlib_is_header(src, slen) && slen > PDFR_TWO) {
            got = deflate_decompress(src + PDFR_TWO, slen - PDFR_TWO, dst, cap, scr);
        }
        if (got < 0) got = deflate_decompress(src, slen, dst, cap, scr);
        if (got >= 0) {
            dst[got] = 0u;
            *ob = dst;
            *ol = got;
            return 1;
        }
        os_mem_free(dst);
        if (cap >= PDFR_MAX_STREAM_OUT) break;
        cap = (cap > PDFR_MAX_STREAM_OUT / PDFR_TWO) ? PDFR_MAX_STREAM_OUT : (cap * PDFR_TWO);
    }
    return 0;
}

static b32 pdfr_filter_is(Str dict, const char *fn) {
    Str v = STR_EMPTY;
    if (!pdfr_dict_val(dict, "Filter", &v)) return 0;
    isize p = (v.len >= PDFR_FOUR && v.data[0] == '[') ? pdfr_skip_ws(v.data, v.len, 1) : 0;
    if (p >= v.len || v.data[p] != '/') return 0;
    isize ks = p + 1;
    isize ke = ks;
    while (ke < v.len && !pdfr_is_sep(v.data[ke])) ke++;
    if (v.data[0] == '[') {
        isize nxt = pdfr_skip_ws(v.data, v.len, ke);
        if (nxt >= v.len || v.data[nxt] != ']') return 0;
    }
    return str_eq_cstr(str_make(v.data + ks, ke - ks), fn);
}

static b32 pdfr_raw_stream(PdfRDoc *d, Str body, Str *od, Str *oraw) {
    *od = pdfr_extract_dict(body);
    *oraw = STR_EMPTY;
    if (od->len <= 0) return 0;
    isize p = pdfr_skip_ws(body.data, body.len, (isize)(od->data - body.data) + od->len);
    if (body.len - p < PDFR_SIX || !mem_eq(body.data + p, "stream", PDFR_SIX)) return 0;
    p += PDFR_SIX;
    if (p < body.len && body.data[p] == '\r') p++;
    if (p < body.len && body.data[p] == '\n') p++;
    isize slen = IDX_NONE;
    if (pdfr_dict_int(d, *od, "Length", &slen) && slen >= 0 && p + slen <= body.len) {
        *oraw = str_make(body.data + p, slen);
        return 1;
    }
    isize q = pdfr_find_kw(body.data, body.len, p, "endstream", PDFR_NINE, 0);
    if (q < 0) return 0;
    if (q > p && body.data[q - 1] == '\n') q--;
    if (q > p && body.data[q - 1] == '\r') q--;
    *oraw = str_make(body.data + p, q - p);
    return 1;
}

static b32 pdfr_decode_stream(PdfRDoc *d, i32 num, u8 **owned, Str *odata) {
    *owned = 0;
    *odata = STR_EMPTY;
    Str dict = STR_EMPTY;
    Str sraw = STR_EMPTY;
    if (!pdfr_raw_stream(d, pdfr_obj_body(d, num), &dict, &sraw)) return 0;
    Str fv = STR_EMPTY;
    if (!pdfr_dict_val(dict, "Filter", &fv)) {
        *odata = sraw;
        return 1;
    }
    if (pdfr_filter_is(dict, "FlateDecode") || pdfr_filter_is(dict, "Fl")) {
        u8 *dec = 0;
        isize dlen = 0;
        if (!pdfr_inflate_buf(d->scratch, sraw.data, sraw.len, &dec, &dlen)) return 0;
        *owned = dec;
        *odata = str_make(dec, dlen);
        return 1;
    }
    if (pdfr_filter_is(dict, "ASCIIHexDecode")) {
        isize cap = sraw.len / PDFR_TWO + PDFR_TWO;
        u8 *dec = (u8 *)os_mem_alloc((usize)cap);
        if (!dec) return 0;
        *owned = dec;
        *odata = str_make(dec, pdfr_decode_hex(sraw.data, sraw.len, dec, cap - 1, 0, 0));
        return 1;
    }
    return 0;
}

/* ---- Classic Xref, Sequential Object Scan & PDF 1.5+ ObjStm ---- */

static b32 pdfr_parse_xref(PdfRDoc *d) {
    const u8 *s = d->raw.data;
    isize len = d->raw.len;
    isize lo = (len > PDFR_TAIL_SCAN_MAX) ? (len - PDFR_TAIL_SCAN_MAX) : 0;
    isize sx = IDX_NONE;
    for (isize p = len - PDFR_NINE; p >= lo; --p) {
        if (s[p] == 's' && mem_eq(s + p, "startxref", PDFR_NINE)) {
            sx = p + PDFR_NINE;
            break;
        }
    }
    isize cur = 0;
    if (sx < 0 || !pdfr_read_int(s, len, &sx, &cur) || cur < 0) return 0;
    b32 any = 0;
    for (i32 hop = 0; hop < PDFR_MAX_PREV_HOPS; ++hop) {
        isize p = pdfr_skip_ws(s, len, d->hdr_off + cur);
        if (p < 0 || len - p < PDFR_FOUR || !mem_eq(s + p, "xref", PDFR_FOUR)) break;
        p += PDFR_FOUR;
        any = 1;
        while (p < len) {
            p = pdfr_skip_ws(s, len, p);
            if (len - p >= PDFR_SEVEN && mem_eq(s + p, "trailer", PDFR_SEVEN)) {
                p += PDFR_SEVEN;
                break;
            }
            isize fn = 0;
            isize cnt = 0;
            if (!pdfr_read_int(s, len, &p, &fn) || !pdfr_read_int(s, len, &p, &cnt) ||
                cnt < 0 || cnt > PDFR_MAX_OBJS) return any;
            for (isize i = 0; i < cnt; ++i) {
                isize eo = 0;
                isize eg = 0;
                if (!pdfr_read_int(s, len, &p, &eo) || !pdfr_read_int(s, len, &p, &eg)) return any;
                p = pdfr_skip_ws(s, len, p);
                if (p >= len) return any;
                if (s[p++] == 'n' && eo > 0 && d->hdr_off + eo < len) {
                    PdfRObj *o = pdfr_obj_upsert(d, (i32)(fn + i), 0);
                    if (o) {
                        o->gen = (i32)eg;
                        o->off = d->hdr_off + eo;
                    }
                }
            }
        }
        Str tr = pdfr_extract_dict(str_make(s + p, len - p));
        if (tr.len <= 0) break;
        if (pdfr_has_encrypt(tr)) d->encrypted = 1;
        if (d->root_num <= 0) (void)pdfr_dict_ref(tr, "Root", &d->root_num);
        isize prev = 0;
        if (!pdfr_dict_int(0, tr, "Prev", &prev) || prev <= 0 || prev == cur) break;
        cur = prev;
    }
    return any;
}

static void pdfr_unpack_objstm(PdfRDoc *d, i32 num, Str dict) {
    isize n = 0;
    isize first = 0;
    if (d->objstm_count >= PDFR_MAX_OBJSTMS || !pdfr_dict_int(d, dict, "N", &n) ||
        n <= 0 || n > PDFR_MAX_OBJS || !pdfr_dict_int(d, dict, "First", &first) || first <= 0) return;
    u8 *owned = 0;
    Str dec = STR_EMPTY;
    if (!pdfr_decode_stream(d, num, &owned, &dec) || dec.len <= first || dec.len > PDFR_MAX_OBJSTM_BYTES) {
        os_mem_free(owned);
        return;
    }
    if (!owned) {
        owned = (u8 *)os_mem_alloc((usize)dec.len + 1u);
        if (!owned) return;
        mem_copy(owned, dec.data, (usize)dec.len);
        owned[dec.len] = 0u;
        dec = str_make(owned, dec.len);
    }
    d->objstm_bufs[d->objstm_count++] = (PdfRHeapBuf){ owned, dec.len };
    ArenaTemp tmp = arena_temp_begin(d->scratch);
    i32 *nums = arena_push(d->scratch, i32, (i32)n);
    isize *offs = arena_push(d->scratch, isize, (i32)n);
    isize p = 0;
    i32 valid = 0;
    for (isize i = 0; i < n; ++i) {
        isize on = 0;
        isize oo = 0;
        if (!pdfr_read_int(dec.data, first, &p, &on) || !pdfr_read_int(dec.data, first, &p, &oo) ||
            on <= 0 || oo < 0) break;
        nums[valid] = (i32)on;
        offs[valid++] = first + oo;
    }
    for (i32 i = 0; i < valid; ++i) {
        isize st = offs[i];
        isize en = (i + 1 < valid && offs[i + 1] > st) ? offs[i + 1] : dec.len;
        if (st >= dec.len || en > dec.len || en <= st) continue;
        PdfRObj *o = pdfr_obj_upsert(d, nums[i], 0);
        if (o) {
            o->ext_data = dec.data + st;
            o->ext_len = en - st;
        }
    }
    arena_temp_end(tmp);
}

static void pdfr_scan_objects(PdfRDoc *d) {
    const u8 *s = d->raw.data;
    isize len = d->raw.len;
    for (isize p = d->hdr_off; p < len; ) {
        if (p + PDFR_SEVEN < len && s[p] == 't' && mem_eq(s + p, "trailer", PDFR_SEVEN) &&
            (p == 0 || pdfr_is_sep(s[p - 1])) && pdfr_is_sep(s[p + PDFR_SEVEN])) {
            Str td = pdfr_extract_dict(str_make(s + p + PDFR_SEVEN, len - (p + PDFR_SEVEN)));
            if (td.len > 0) {
                if (pdfr_has_encrypt(td)) d->encrypted = 1;
                if (d->root_num <= 0) (void)pdfr_dict_ref(td, "Root", &d->root_num);
            }
            p += PDFR_SEVEN;
            continue;
        }
        isize q = p;
        isize on = 0;
        isize og = 0;
        if (ascii_is_digit(s[p]) && (p == 0 || s[p - 1] == '\n' || s[p - 1] == '\r' || s[p - 1] == ' ') &&
            pdfr_read_int(s, len, &q, &on) && on > 0 && on < PDFR_MAX_OBJS * PDFR_FOUR &&
            pdfr_read_int(s, len, &q, &og) && og >= 0) {
            q = pdfr_skip_ws(s, len, q);
            if (len - q >= PDFR_THREE && mem_eq(s + q, "obj", PDFR_THREE) &&
                (q + PDFR_THREE == len || pdfr_is_sep(s[q + PDFR_THREE]))) {
                isize bs = pdfr_skip_ws(s, len, q + PDFR_THREE);
                isize scan = bs;
                Str od = pdfr_extract_dict(str_make(s + bs, len - bs));
                if (od.len > 0) {
                    scan = bs + (isize)(od.data - (s + bs)) + od.len;
                    isize sp = pdfr_skip_ws(s, len, scan);
                    if (len - sp >= PDFR_SIX && mem_eq(s + sp, "stream", PDFR_SIX)) {
                        sp += PDFR_SIX;
                        if (sp < len && s[sp] == '\r') sp++;
                        if (sp < len && s[sp] == '\n') sp++;
                        isize sl = IDX_NONE;
                        if (pdfr_dict_int(0, od, "Length", &sl) && sl >= 0 && sp + sl <= len) scan = sp + sl;
                        else {
                            isize es = pdfr_find_kw(s, len, sp, "endstream", PDFR_NINE, 0);
                            scan = (es >= 0) ? (es + PDFR_NINE) : len;
                        }
                    }
                }
                isize be = pdfr_find_kw(s, len, scan, "endobj", PDFR_SIX, 1);
                if (be < 0) be = len;
                PdfRObj *o = pdfr_obj_upsert(d, (i32)on, 1);
                if (o) *o = (PdfRObj){ (i32)on, (i32)og, p, bs, be, 0, 0 };
                if (od.len > 0) {
                    Str tp = pdfr_dict_name(od, "Type");
                    if (str_eq(tp, STR("XRef"))) {
                        if (pdfr_has_encrypt(od)) d->encrypted = 1;
                        if (d->root_num <= 0) (void)pdfr_dict_ref(od, "Root", &d->root_num);
                    } else if (str_eq(tp, STR("Catalog")) && d->root_num <= 0) d->root_num = (i32)on;
                }
                p = (be + PDFR_SIX <= len) ? (be + PDFR_SIX) : len;
                continue;
            }
        }
        p++;
    }
    i32 snap = d->obj_count;
    for (i32 i = 0; i < snap && d->objstm_count < PDFR_MAX_OBJSTMS; ++i) {
        Str od = pdfr_extract_dict(pdfr_obj_body(d, d->objs[i].num));
        if (od.len > 0 && str_eq(pdfr_dict_name(od, "Type"), STR("ObjStm"))) pdfr_unpack_objstm(d, d->objs[i].num, od);
    }
}

/* ---- /Pages Tree Traversal ---- */

static void pdfr_collect_pages(PdfRDoc *d, i32 node, Str inh_res, i32 depth, i32 *ancestors, i32 *io_visits) {
    if (depth >= PDFR_MAX_TREE_DEPTH || d->page_count >= PDFR_MAX_PAGES ||
        !io_visits || *io_visits >= PDFR_MAX_TREE_VISITS) return;
    for (i32 i = 0; i < depth; ++i) {
        if (ancestors[i] == node) return;
    }
    (*io_visits)++;
    ancestors[depth] = node;
    Str dict = pdfr_extract_dict(pdfr_obj_body(d, node));
    if (dict.len <= 0) return;
    Str res = pdfr_dict_res(d, dict, "Resources");
    if (res.len <= 0) res = inh_res;
    if (str_eq(pdfr_dict_name(dict, "Type"), STR("Page"))) {
        for (i32 i = 0; i < d->page_count; ++i) {
            if (d->pages[i].obj_num == node) return;
        }
        d->pages[d->page_count++] = (PdfRPageRef){ node, res };
        return;
    }
    Str kids = STR_EMPTY;
    if (!pdfr_dict_val(dict, "Kids", &kids)) return;
    if (kids.len > 0 && kids.data[0] != '[') {
        isize rp = 0;
        i32 kn = 0;
        if (pdfr_read_ref(kids.data, kids.len, &rp, &kn)) kids = pdfr_obj_body(d, kn);
    }
    isize p = pdfr_skip_ws(kids.data, kids.len, 0);
    if (p >= kids.len || kids.data[p] != '[') return;
    for (p++; p < kids.len && d->page_count < PDFR_MAX_PAGES && *io_visits < PDFR_MAX_TREE_VISITS; ) {
        p = pdfr_skip_ws(kids.data, kids.len, p);
        if (p >= kids.len || kids.data[p] == ']') break;
        i32 kn = 0;
        if (pdfr_read_ref(kids.data, kids.len, &p, &kn)) {
            pdfr_collect_pages(d, kn, res, depth + 1, ancestors, io_visits);
        } else {
            isize prev = p;
            p = pdfr_skip_val(kids.data, kids.len, p, 0);
            if (p <= prev) p++;
        }
    }
}

/* ---- /ToUnicode CMap & String Decoding ---- */

static isize pdfr_utf16be_to_utf8(const u8 *b, isize len, u8 *dst, isize cap) {
    isize out = 0;
    for (isize i = 0; i + 1 < len; i += PDFR_TWO) {
        u32 cp = ((u32)b[i] << PDFR_EIGHT) | (u32)b[i + 1];
        if (cp >= PDFR_UTF16_HI_LO && cp <= PDFR_UTF16_HI_HI && i + PDFR_THREE < len) {
            u32 lo = ((u32)b[i + PDFR_TWO] << PDFR_EIGHT) | (u32)b[i + PDFR_THREE];
            if (lo >= PDFR_UTF16_LO_LO && lo <= PDFR_UTF16_LO_HI) {
                cp = PDFR_UTF16_SURR_BASE + (((cp - PDFR_UTF16_HI_LO) << PDFR_UTF16_SURR_SHIFT) | (lo - PDFR_UTF16_LO_LO));
                i += PDFR_TWO;
            }
        }
        if (cp == 0u) continue;
        u8 enc[UTF8_LEN_4];
        isize en = utf8_encode(cp, enc);
        if (out + en <= cap) {
            mem_copy(dst + out, enc, (usize)en);
            out += en;
        }
    }
    return out;
}

static b32 pdfr_hex_tok(const u8 *s, isize len, isize *io_p, u8 *raw, isize cap, isize *on, u32 *ov, u8 *osb) {
    isize p = pdfr_skip_ws(s, len, *io_p);
    if (p >= len || s[p] != '<' || (p + 1 < len && s[p + 1] == '<')) return 0;
    isize hs = p + 1;
    isize he = hs;
    while (he < len && s[he] != '>') he++;
    if (he >= len) return 0;
    i32 nibs = 0;
    isize n = pdfr_decode_hex(s + hs, he - hs, raw, cap, ov, &nibs);
    *io_p = he + 1;
    if (on) *on = n;
    if (osb) *osb = (u8)((nibs > PDFR_TWO) ? PDFR_TWO : 1);
    return 1;
}

static void pdfr_cmap_put(PdfRFont *f, u32 src, u8 sb, const u8 *raw, isize rn) {
    if (f->char_count >= PDFR_MAX_CMAP_CHARS) return;
    PdfRCmapChar *cc = &f->chars[f->char_count++];
    cc->src = src;
    cc->src_bytes = sb;
    cc->utf8_len = (rn == 1) ? (u8)utf8_encode((u32)raw[0], cc->utf8)
                             : (u8)pdfr_utf16be_to_utf8(raw, rn, cc->utf8, PDFR_UTF8_PAIR_CAP);
}

static void pdfr_parse_cmap(Arena *a, Str cmap, PdfRFont *f) {
    f->chars = arena_push(a, PdfRCmapChar, PDFR_MAX_CMAP_CHARS);
    f->ranges = arena_push(a, PdfRCmapRange, PDFR_MAX_CMAP_RANGES);
    f->code_bytes = 1;
    const u8 *s = cmap.data;
    isize len = cmap.len;
    u8 raw[PDFR_UTF8_PAIR_CAP];
    for (isize p = 0; p < len; ) {
        b32 is_ch = (p + PDFR_ELEVEN <= len && mem_eq(s + p, "beginbfchar", PDFR_ELEVEN)) ? 1 : 0;
        b32 is_rg = (!is_ch && p + PDFR_TWELVE <= len && mem_eq(s + p, "beginbfrange", PDFR_TWELVE)) ? 1 : 0;
        if (!is_ch && !is_rg) {
            p++;
            continue;
        }
        p += is_ch ? PDFR_ELEVEN : PDFR_TWELVE;
        const char *end_kw = is_ch ? "endbfchar" : "endbfrange";
        isize end_len = is_ch ? PDFR_NINE : PDFR_TEN;
        while (p < len) {
            p = pdfr_skip_ws(s, len, p);
            if (p + end_len <= len && mem_eq(s + p, end_kw, (usize)end_len)) {
                p += end_len;
                break;
            }
            u32 a0 = 0u;
            u32 a1 = 0u;
            u8 sb = 1;
            isize rn = 0;
            if (is_ch) {
                if (!pdfr_hex_tok(s, len, &p, 0, 0, 0, &a0, &sb) ||
                    !pdfr_hex_tok(s, len, &p, raw, PDFR_UTF8_PAIR_CAP - 1, &rn, 0, 0)) {
                    p++;
                    continue;
                }
                if (sb > f->code_bytes) f->code_bytes = sb;
                pdfr_cmap_put(f, a0, sb, raw, rn);
            } else {
                if (!pdfr_hex_tok(s, len, &p, 0, 0, 0, &a0, &sb) || !pdfr_hex_tok(s, len, &p, 0, 0, 0, &a1, 0)) {
                    p++;
                    continue;
                }
                if (sb > f->code_bytes) f->code_bytes = sb;
                p = pdfr_skip_ws(s, len, p);
                if (p < len && s[p] == '[') {
                    for (p++; p < len; ++a0) {
                        p = pdfr_skip_ws(s, len, p);
                        if (p < len && s[p] == ']') {
                            p++;
                            break;
                        }
                        if (!pdfr_hex_tok(s, len, &p, raw, PDFR_UTF8_PAIR_CAP - 1, &rn, 0, 0)) p++;
                        else if (a0 <= a1) pdfr_cmap_put(f, a0, sb, raw, rn);
                    }
                } else {
                    u32 dst_cp = 0u;
                    if (pdfr_hex_tok(s, len, &p, 0, 0, 0, &dst_cp, 0) && a1 >= a0 &&
                        f->range_count < PDFR_MAX_CMAP_RANGES) {
                        f->ranges[f->range_count++] = (PdfRCmapRange){ a0, a1, dst_cp, sb };
                    }
                }
            }
        }
    }
    f->has_cmap = (f->char_count > 0 || f->range_count > 0) ? 1 : 0;
}

static i32 pdfr_load_fonts(PdfRDoc *d, Arena *a, Str res, PdfRFont *fonts) {
    Str fdict = pdfr_dict_res(d, res, "Font");
    if (fdict.len < PDFR_FOUR) return 0;
    i32 cnt = 0;
    isize p = PDFR_TWO;
    Str k = STR_EMPTY;
    Str v = STR_EMPTY;
    while (cnt < PDFR_MAX_PAGE_FONTS && pdfr_dict_next(fdict, &p, &k, &v)) {
        i32 fn = 0;
        isize rp = 0;
        Str fd = pdfr_read_ref(v.data, v.len, &rp, &fn) ? pdfr_extract_dict(pdfr_obj_body(d, fn)) : pdfr_extract_dict(v);
        PdfRFont *f = &fonts[cnt++];
        mem_zero(f, sizeof(*f));
        f->res_name = k;
        f->code_bytes = 1;
        i32 tu = 0;
        if (fd.len > 0 && pdfr_dict_ref(fd, "ToUnicode", &tu)) {
            u8 *owned = 0;
            Str cm = STR_EMPTY;
            if (pdfr_decode_stream(d, tu, &owned, &cm) && cm.len > 0) pdfr_parse_cmap(a, cm, f);
            os_mem_free(owned);
        }
    }
    return cnt;
}

/* ---- Output, String Decoding & JPEG Assets ---- */

static void pdfr_out(PdfRDoc *d, Str s) {
    if (d->capped || d->oom || s.len <= 0) return;
    if (d->max_out_bytes > 0 && d->out.len + s.len > d->max_out_bytes) {
        d->capped = 1;
        return;
    }
    if (!xml_buf_append_raw(&d->out, s)) d->oom = 1;
}
static void pdfr_out_ch(PdfRDoc *d, u8 c) { pdfr_out(d, str_make(&c, 1)); }
static void pdfr_out_cp(PdfRDoc *d, u32 cp) {
    if (cp == 0u) return;
    u8 enc[UTF8_LEN_4];
    pdfr_out(d, str_make(enc, utf8_encode(cp, enc)));
}

static b32 pdfr_cmap_emit(PdfRDoc *d, const PdfRFont *f, u32 code, u8 nb) {
    for (i32 i = 0; i < f->char_count; ++i) {
        if (f->chars[i].src == code && f->chars[i].src_bytes == nb) {
            if (f->chars[i].utf8_len > 0) pdfr_out(d, str_make(f->chars[i].utf8, (isize)f->chars[i].utf8_len));
            return 1;
        }
    }
    for (i32 i = 0; i < f->range_count; ++i) {
        const PdfRCmapRange *r = &f->ranges[i];
        if (r->src_bytes == nb && code >= r->lo && code <= r->hi) {
            pdfr_out_cp(d, r->dst_cp + (code - r->lo));
            return 1;
        }
    }
    return 0;
}

static void pdfr_emit_bytes(PdfRDoc *d, const PdfRFont *font, Str bytes, b32 *has_txt) {
    if (bytes.len <= 0 || d->capped || d->oom) return;
    if (bytes.len >= PDFR_TWO && bytes.data[0] == PDFR_BOM_FE && bytes.data[1] == PDFR_BOM_FF) {
        ArenaTemp tmp = arena_temp_begin(d->scratch);
        isize cap = (bytes.len * PDFR_TWO) + PDFR_FOUR;
        u8 *ub = arena_push_raw(d->scratch, u8, cap);
        isize n = pdfr_utf16be_to_utf8(bytes.data + PDFR_TWO, bytes.len - PDFR_TWO, ub, cap);
        if (n > 0) {
            pdfr_out(d, str_make(ub, n));
            *has_txt = 1;
        }
        arena_temp_end(tmp);
        return;
    }
    if (font && font->has_cmap) {
        for (isize i = 0; i < bytes.len && !d->capped && !d->oom; ) {
            if (font->code_bytes == PDFR_TWO && i + 1 < bytes.len &&
                pdfr_cmap_emit(d, font, ((u32)bytes.data[i] << PDFR_EIGHT) | (u32)bytes.data[i + 1], PDFR_TWO)) {
                *has_txt = 1;
                i += PDFR_TWO;
                continue;
            }
            if (pdfr_cmap_emit(d, font, (u32)bytes.data[i], 1)) {
                *has_txt = 1;
                i++;
                continue;
            }
            u8 b = bytes.data[i++];
            if (b >= (u8)ASCII_SPACE && b < (u8)ASCII_DEL) {
                pdfr_out_ch(d, b);
                *has_txt = 1;
            }
        }
        return;
    }
    for (isize i = 0; i < bytes.len && !d->capped && !d->oom; ++i) {
        u8 b = bytes.data[i];
        if (b == '\r' || b == '\n' || b == '\t') pdfr_out_ch(d, ' ');
        else if (b >= (u8)ASCII_SPACE && b < (u8)ASCII_DEL) {
            pdfr_out_ch(d, b);
            *has_txt = 1;
        } else if (b >= PDFR_CP1252_LO) {
            pdfr_out_cp(d, (b <= PDFR_CP1252_HI) ? (u32)kPdfCp1252[b - PDFR_CP1252_LO] : (u32)b);
            *has_txt = 1;
        }
    }
}

static Str pdfr_parse_str(Arena *a, const u8 *s, isize len, isize *io_p) {
    isize p = *io_p;
    if (p >= len) return STR_EMPTY;
    if (s[p] == '<') {
        isize end = p + 1;
        while (end < len && s[end] != '>') end++;
        isize cap = (end - p) / PDFR_TWO + PDFR_TWO;
        u8 *dst = arena_push_raw(a, u8, cap);
        isize n = pdfr_decode_hex(s + p + 1, end - p - 1, dst, cap - 1, 0, 0);
        *io_p = (end < len) ? (end + 1) : len;
        return str_make(dst, n);
    }
    if (s[p] != '(') return STR_EMPTY;
    isize end = pdfr_skip_str(s, len, p);
    u8 *dst = arena_push_raw(a, u8, (end - p) + 1);
    isize out = 0;
    i32 depth = 1;
    for (p++; p < end && depth > 0; ) {
        u8 c = s[p++];
        if (c == '\\' && p < end) {
            u8 e = s[p++];
            if (e == 'n') dst[out++] = '\n';
            else if (e == 'r') dst[out++] = '\r';
            else if (e == 't') dst[out++] = '\t';
            else if (e == 'b') dst[out++] = '\b';
            else if (e == 'f') dst[out++] = '\f';
            else if (e == '\r' && p < end && s[p] == '\n') p++;
            else if (e == '\r' || e == '\n') { /* continuation */ }
            else if (e >= '0' && e <= '7') {
                u32 oct = (u32)(e - '0');
                for (i32 k = 1; k < PDFR_OCT_MAX_DIGS && p < end && s[p] >= '0' && s[p] <= '7'; ++k) {
                    oct = (oct << PDFR_OCT_SHIFT) | (u32)(s[p++] - '0');
                }
                dst[out++] = (u8)(oct & (u32)BYTE_MASK);
            } else dst[out++] = e;
        } else if (c == '(') {
            depth++;
            dst[out++] = c;
        } else if (c == ')') {
            depth--;
            if (depth > 0) dst[out++] = c;
        } else dst[out++] = c;
    }
    *io_p = end;
    dst[out] = 0u;
    return str_make(dst, out);
}

static i32 pdfr_reg_jpeg(PdfRDoc *d, i32 num) {
    for (i32 i = 0; i < d->img_count; ++i) {
        if (d->imgs[i].obj_num == num) return i;
    }
    if (d->img_count >= PDFR_MAX_IMAGES) return IDX_NONE;
    Str dict = STR_EMPTY;
    Str sraw = STR_EMPTY;
    if (!pdfr_raw_stream(d, pdfr_obj_body(d, num), &dict, &sraw)) return IDX_NONE;
    if (!str_eq(pdfr_dict_name(dict, "Subtype"), STR("Image")) ||
        (!pdfr_filter_is(dict, "DCTDecode") && !pdfr_filter_is(dict, "DCT")) ||
        sraw.len < PDFR_TWO || sraw.data[0] != PDFR_JPEG_SOI_0 || sraw.data[1] != PDFR_JPEG_SOI_1 ||
        d->img_total_bytes + sraw.len > PDFR_MAX_IMAGE_BYTES) return IDX_NONE;
    i32 idx = d->img_count++;
    PdfRImgSlot *slot = &d->imgs[idx];
    mem_zero(slot, sizeof(*slot));
    slot->obj_num = num;
    cstr_fmt(slot->name, PDFR_IMG_NAME_CAP, "img_%d.jpg", idx);
    if (d->assets && !note_asset_store_add(d->assets, str_from_cstr(slot->name), STR("image/jpeg"), sraw.data, sraw.len)) {
        d->img_count--;
        return IDX_NONE;
    }
    d->img_total_bytes += sraw.len;
    return idx;
}

static void pdfr_emit_img(PdfRDoc *d, i32 idx) {
    if (idx < 0 || idx >= d->img_count) return;
    if (d->out.len > 0 && d->out.data[d->out.len - 1] != '\n') pdfr_out_ch(d, '\n');
    pdfr_out(d, STR("\n![Page image](asset://"));
    pdfr_out(d, str_from_cstr(d->imgs[idx].name));
    pdfr_out(d, STR(")\n\n"));
    d->imgs[idx].emitted = 1;
}

static void pdfr_space(PdfRDoc *d) {
    if (d->out.len > 0) {
        u8 c = d->out.data[d->out.len - 1];
        if (c != ' ' && c != '\n' && c != '\t') pdfr_out_ch(d, ' ');
    }
}

static void pdfr_nl(PdfRTextCtx *tc, b32 para) {
    if (!tc->line_has_text) return;
    pdfr_out_ch(tc->doc, '\n');
    if (para) pdfr_out_ch(tc->doc, '\n');
    tc->line_has_text = 0;
}
