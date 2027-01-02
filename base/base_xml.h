#pragma once

/*
 * base_xml.h — Freestanding Zero-Alloc Streaming Pull/SAX XML Tokenizer & Escaper.
 *
 * Strictly iterative, zero recursion, < 256 bytes stack frame (Win64 -Wstack-usage=4096 safe).
 * Splits qualified names ("ns:local") cleanly into tok.ns and tok.name, handles CDATA,
 * comments, processing instructions, DOCTYPE declarations, self-closing tags (with or without
 * attributes), numeric/named entity unescaping, and XML escaping to StrBuf or heap XmlBuf.
 */

#include "base/base_str.h"

enum {
    XML_BOM_LEN         = 3,
    XML_BOM_B0          = 0xEFu,
    XML_BOM_B1          = 0xBBu,
    XML_BOM_B2          = 0xBFu,
    XML_COMMENT_OPEN    = 4,
    XML_COMMENT_CLOSE   = 3,
    XML_CDATA_OPEN      = 9,
    XML_CDATA_CLOSE     = 3,
    XML_PI_OPEN         = 2,
    XML_PI_CLOSE        = 2,
    XML_END_TAG_OPEN    = 2,
    XML_SELF_CLOSE_LEN  = 2,
    XML_ENT_MAX_SCAN    = 16,
    XML_BUF_INIT_CAP    = 256,
    XML_BUF_GROW_MUL    = 2,
    XML_DEC_BASE        = 10,
    XML_HEX_BASE        = 16,
};

typedef u32 XmlTokKind;
enum {
    XML_EOF = 0,
    XML_ERR,
    XML_OPEN_TAG,
    XML_CLOSE_TAG,
    XML_SELF_CLOSE_TAG,
    XML_ATTR,
    XML_TEXT,
    XML_CDATA,
    XML_COMMENT,
    XML_PI,
};

typedef u32 XmlState;
enum {
    XML_ST_CONTENT = 0,
    XML_ST_ATTRS   = 1,
};

typedef struct {
    XmlTokKind kind;
    Str        ns;
    Str        name;
    Str        value;
} XmlTok;

typedef struct {
    const u8 *src;
    isize     len;
    isize     pos;
    XmlState  state;
} XmlReader;

typedef struct {
    u8   *data;
    isize len;
    isize cap;
} XmlBuf;

/* ---- Internal Scanning Helpers ---- */

static inline void xml_reader_init(XmlReader *r, const u8 *src, isize len) {
    if (!r) return;
    r->src   = src;
    r->len   = (src && len > 0) ? len : 0;
    r->pos   = 0;
    r->state = XML_ST_CONTENT;
    if (r->len >= XML_BOM_LEN && r->src[0] == (u8)XML_BOM_B0 &&
        r->src[1] == (u8)XML_BOM_B1 && r->src[XML_PI_OPEN] == (u8)XML_BOM_B2) {
        r->pos = XML_BOM_LEN;
    }
}

static inline XmlReader xml_reader_from_str(Str s) {
    XmlReader r;
    xml_reader_init(&r, s.data, s.len);
    return r;
}

static inline b32 xml_is_name_char(u8 c) {
    return ascii_is_alnum(c) || c == '_' || c == '-' || c == '.' || c == ':' || c >= (u8)UTF8_ASCII_LIMIT;
}

static inline void xml_skip_ws(XmlReader *r) {
    while (r->pos < r->len && ascii_is_space(r->src[r->pos])) r->pos++;
}

static inline b32 xml_starts_at(const XmlReader *r, const char *lit, isize lit_len) {
    if (r->len - r->pos < lit_len) return 0;
    return mem_eq(r->src + r->pos, lit, (usize)lit_len);
}

static inline void xml_split_qname(Str qname, Str *out_ns, Str *out_name) {
    Cut c = str_cut(qname, ':');
    if (c.ok) {
        *out_ns   = c.head;
        *out_name = c.tail;
    } else {
        *out_ns   = STR_EMPTY;
        *out_name = qname;
    }
}

static inline b32 xml_read_name(XmlReader *r, Str *out_ns, Str *out_name) {
    isize start = r->pos;
    while (r->pos < r->len && xml_is_name_char(r->src[r->pos])) r->pos++;
    if (r->pos == start) return 0;
    xml_split_qname(str_make(r->src + start, r->pos - start), out_ns, out_name);
    return 1;
}

static inline i32 xml_peek_tag_self_close(const XmlReader *r) {
    isize p = r->pos;
    u8 quote = 0u;
    while (p < r->len) {
        u8 c = r->src[p];
        if (quote) {
            if (c == quote) quote = 0u;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '>') {
            return (p > r->pos && r->src[p - 1] == '/') ? 1 : 0;
        }
        p++;
    }
    return IDX_NONE;
}

static inline b32 xml_skip_decl(XmlReader *r) {
    isize depth = 1;
    u8 quote = 0u;
    r->pos += XML_END_TAG_OPEN;
    while (r->pos < r->len && depth > 0) {
        u8 c = r->src[r->pos++];
        if (quote) {
            if (c == quote) quote = 0u;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '<') {
            depth++;
        } else if (c == '>') {
            depth--;
        }
    }
    return depth == 0;
}

/* ---- Streaming Tokenizer ---- */

static inline b32 xml_next(XmlReader *r, XmlTok *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!r || (!r->src && r->len > 0)) {
        out->kind = XML_ERR;
        return 0;
    }

    for (;;) {
        if (r->state == XML_ST_ATTRS) {
            xml_skip_ws(r);
            if (r->pos >= r->len) {
                out->kind = XML_ERR;
                return 0;
            }
            if (r->src[r->pos] == '>') {
                r->pos++;
                r->state = XML_ST_CONTENT;
                continue;
            }
            if (r->src[r->pos] == '/' && r->pos + 1 < r->len && r->src[r->pos + 1] == '>') {
                r->pos += XML_SELF_CLOSE_LEN;
                r->state = XML_ST_CONTENT;
                continue;
            }
            if (!xml_read_name(r, &out->ns, &out->name)) {
                out->kind = XML_ERR;
                return 0;
            }
            xml_skip_ws(r);
            if (r->pos >= r->len || r->src[r->pos] != '=') {
                out->kind = XML_ERR;
                return 0;
            }
            r->pos++;
            xml_skip_ws(r);
            if (r->pos >= r->len || (r->src[r->pos] != '"' && r->src[r->pos] != '\'')) {
                out->kind = XML_ERR;
                return 0;
            }
            u8 quote = r->src[r->pos++];
            isize vstart = r->pos;
            while (r->pos < r->len && r->src[r->pos] != quote) r->pos++;
            if (r->pos >= r->len) {
                out->kind = XML_ERR;
                return 0;
            }
            out->value = str_make(r->src + vstart, r->pos - vstart);
            r->pos++;
            out->kind = XML_ATTR;
            return 1;
        }

        if (r->pos >= r->len) {
            out->kind = XML_EOF;
            return 0;
        }

        if (r->src[r->pos] != '<') {
            isize start = r->pos;
            while (r->pos < r->len && r->src[r->pos] != '<') r->pos++;
            out->kind  = XML_TEXT;
            out->value = str_make(r->src + start, r->pos - start);
            return 1;
        }

        if (xml_starts_at(r, "<!--", XML_COMMENT_OPEN)) {
            r->pos += XML_COMMENT_OPEN;
            isize start = r->pos;
            isize found = str_find(str_make(r->src + start, r->len - start), STR("-->"));
            if (found < 0) {
                out->kind = XML_ERR;
                return 0;
            }
            out->kind  = XML_COMMENT;
            out->value = str_make(r->src + start, found);
            r->pos = start + found + XML_COMMENT_CLOSE;
            return 1;
        }

        if (xml_starts_at(r, "<![CDATA[", XML_CDATA_OPEN)) {
            r->pos += XML_CDATA_OPEN;
            isize start = r->pos;
            isize found = str_find(str_make(r->src + start, r->len - start), STR("]]>"));
            if (found < 0) {
                out->kind = XML_ERR;
                return 0;
            }
            out->kind  = XML_CDATA;
            out->value = str_make(r->src + start, found);
            r->pos = start + found + XML_CDATA_CLOSE;
            return 1;
        }

        if (xml_starts_at(r, "<!", XML_END_TAG_OPEN)) {
            if (!xml_skip_decl(r)) {
                out->kind = XML_ERR;
                return 0;
            }
            continue;
        }

        if (xml_starts_at(r, "<?", XML_PI_OPEN)) {
            r->pos += XML_PI_OPEN;
            isize start = r->pos;
            isize found = str_find(str_make(r->src + start, r->len - start), STR("?>"));
            if (found < 0) {
                out->kind = XML_ERR;
                return 0;
            }
            isize end = start + found;
            isize np = start;
            while (np < end && xml_is_name_char(r->src[np])) np++;
            xml_split_qname(str_make(r->src + start, np - start), &out->ns, &out->name);
            while (np < end && ascii_is_space(r->src[np])) np++;
            out->value = str_make(r->src + np, end - np);
            out->kind  = XML_PI;
            r->pos = end + XML_PI_CLOSE;
            return 1;
        }

        if (xml_starts_at(r, "</", XML_END_TAG_OPEN)) {
            r->pos += XML_END_TAG_OPEN;
            xml_skip_ws(r);
            if (!xml_read_name(r, &out->ns, &out->name)) {
                out->kind = XML_ERR;
                return 0;
            }
            xml_skip_ws(r);
            if (r->pos >= r->len || r->src[r->pos] != '>') {
                out->kind = XML_ERR;
                return 0;
            }
            r->pos++;
            out->kind = XML_CLOSE_TAG;
            return 1;
        }

        r->pos++;
        if (!xml_read_name(r, &out->ns, &out->name)) {
            out->kind = XML_ERR;
            return 0;
        }
        i32 self_close = xml_peek_tag_self_close(r);
        if (self_close < 0) {
            out->kind = XML_ERR;
            return 0;
        }
        r->state  = XML_ST_ATTRS;
        out->kind = self_close ? XML_SELF_CLOSE_TAG : XML_OPEN_TAG;
        return 1;
    }
}

/* ---- Entity Unescaping & Escaping ---- */

typedef struct {
    const char *name;
    u32         cp;
} XmlEntity;

static inline b32 xml_decode_entity(Str ent, u32 *out_cp) {
    if (ent.len <= 0) return 0;
    if (str_eq(ent, STR("amp"))) {
        *out_cp = '&';
        return 1;
    }
    if (str_eq(ent, STR("lt"))) {
        *out_cp = '<';
        return 1;
    }
    if (str_eq(ent, STR("gt"))) {
        *out_cp = '>';
        return 1;
    }
    if (str_eq(ent, STR("quot"))) {
        *out_cp = '"';
        return 1;
    }
    if (str_eq(ent, STR("apos"))) {
        *out_cp = '\'';
        return 1;
    }
    if (ent.data[0] != '#' || ent.len < XML_PI_OPEN) return 0;

    u32 cp = 0u;
    if (ent.data[1] == 'x' || ent.data[1] == 'X') {
        if (ent.len < XML_BOM_LEN) return 0;
        for (isize i = XML_PI_OPEN; i < ent.len; ++i) {
            i32 v = str_hex_val(ent.data[i]);
            if (v < 0) return 0;
            if (cp > (u32)UTF8_MAX_CP) return 0;
            cp = cp * (u32)XML_HEX_BASE + (u32)v;
        }
    } else {
        for (isize i = 1; i < ent.len; ++i) {
            if (!ascii_is_digit(ent.data[i])) return 0;
            if (cp > (u32)UTF8_MAX_CP) return 0;
            cp = cp * (u32)XML_DEC_BASE + (u32)(ent.data[i] - '0');
        }
    }
    if (cp == 0u || cp > (u32)UTF8_MAX_CP) return 0;
    *out_cp = cp;
    return 1;
}

static inline b32 xml_decode_entity_ex(Str ent, const XmlEntity *extra, isize extra_n, u32 *out_cp) {
    if (xml_decode_entity(ent, out_cp)) return 1;
    if (extra && extra_n > 0) {
        for (isize k = 0; k < extra_n; ++k) {
            if (extra[k].name && str_eq(ent, str_from_cstr(extra[k].name))) {
                *out_cp = extra[k].cp;
                return 1;
            }
        }
    }
    return 0;
}

static inline Str xml_unescape_ex(Arena *a, Str raw, const XmlEntity *extra, isize extra_n) {
    if (!a || !raw.data || raw.len <= 0) return STR_EMPTY;
    isize amp_cnt = 0;
    for (isize i = 0; i < raw.len; ++i) {
        if (raw.data[i] == '&') amp_cnt++;
    }
    if (amp_cnt == 0) return raw;

    u8 *dst = arena_push_raw(a, u8, raw.len + amp_cnt + 1);
    isize out_len = 0;
    for (isize i = 0; i < raw.len; ++i) {
        if (raw.data[i] == '&') {
            isize lim = isize_min(raw.len, i + XML_ENT_MAX_SCAN);
            isize semi = IDX_NONE;
            for (isize j = i + 1; j < lim; ++j) {
                if (raw.data[j] == ';') {
                    semi = j;
                    break;
                }
            }
            if (semi > i + 1) {
                u32 cp = 0u;
                if (xml_decode_entity_ex(str_make(raw.data + i + 1, semi - i - 1), extra, extra_n, &cp)) {
                    u8 enc[UTF8_LEN_4];
                    isize elen = utf8_encode(cp, enc);
                    mem_copy(dst + out_len, enc, (usize)elen);
                    out_len += elen;
                    i = semi;
                    continue;
                }
            }
        }
        dst[out_len++] = raw.data[i];
    }
    dst[out_len] = 0u;
    return str_make(dst, out_len);
}

static inline Str xml_unescape(Arena *a, Str raw) {
    return xml_unescape_ex(a, raw, 0, 0);
}

static inline Str xml_escape_seq(u8 c) {
    if (c == '&') return STR("&amp;");
    if (c == '<') return STR("&lt;");
    if (c == '>') return STR("&gt;");
    if (c == '"') return STR("&quot;");
    if (c == '\'') return STR("&apos;");
    return STR_EMPTY;
}

static inline void xml_append_escaped(StrBuf *sb, Str text) {
    if (!sb || !text.data || text.len <= 0) return;
    for (isize i = 0; i < text.len; ++i) {
        Str esc = xml_escape_seq(text.data[i]);
        if (esc.len > 0) sb_str(sb, esc);
        else sb_char(sb, (char)text.data[i]);
    }
}

static inline b32 xml_buf_reserve(XmlBuf *b, isize extra) {
    if (!b || extra < 0 || b->len > ISIZE_MAX - extra - 1) return 0;
    isize need = b->len + extra + 1;
    if (need <= b->cap) return 1;
    isize next = b->cap > 0 ? b->cap : XML_BUF_INIT_CAP;
    while (next < need) {
        if (next > ISIZE_MAX / XML_BUF_GROW_MUL) {
            next = need;
            break;
        }
        next *= XML_BUF_GROW_MUL;
    }
    u8 *nd = (u8 *)os_mem_realloc(b->data, (usize)next);
    if (!nd) return 0;
    b->data = nd;
    b->cap  = next;
    return 1;
}

static inline b32 xml_buf_append_raw(XmlBuf *b, Str s) {
    if (!b) return 0;
    if (s.len <= 0 || !s.data) return 1;
    if (!xml_buf_reserve(b, s.len)) return 0;
    mem_copy(b->data + b->len, s.data, (usize)s.len);
    b->len += s.len;
    b->data[b->len] = 0u;
    return 1;
}

static inline b32 xml_buf_append_cstr(XmlBuf *b, const char *s) {
    return xml_buf_append_raw(b, str_from_cstr(s));
}

static inline b32 xml_buf_append_escaped(XmlBuf *b, Str text) {
    if (!b) return 0;
    if (text.len <= 0 || !text.data) return 1;
    isize run = 0;
    for (isize i = 0; i < text.len; ++i) {
        Str esc = xml_escape_seq(text.data[i]);
        if (esc.len > 0) {
            if (i > run && !xml_buf_append_raw(b, str_make(text.data + run, i - run))) return 0;
            if (!xml_buf_append_raw(b, esc)) return 0;
            run = i + 1;
        }
    }
    if (text.len > run) {
        if (!xml_buf_append_raw(b, str_make(text.data + run, text.len - run))) return 0;
    }
    return 1;
}

static inline void xml_buf_free(XmlBuf *b) {
    if (!b) return;
    os_mem_free(b->data);
    mem_zero(b, sizeof(*b));
}
