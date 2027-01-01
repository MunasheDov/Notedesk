#pragma once

/*
 * app/note_html_wy.h — WYSIWYG HTML Document Mode & Streaming HTML-to-Markdown Converter (Pure C11).
 * Converts local .html/.htm documents to Markdown via base/base_xml.h (zero browser engine, zero libc)
 * and renders via NoteDesk's Markdown WYSIWYG viewport with a slim 26dp banner bar + toggle button.
 */

#include "base/base_xml.h"
#include "app/note_ui.h"

enum {
    NHW_MAX_IN_BYTES = 4 * 1024 * 1024, NHW_MAX_OUT_BYTES = 8 * 1024 * 1024, NHW_ARENA_PAD = 4096,
    NHW_MAX_HEADING  = 6,  NHW_MAX_LIST_D = 8,  NHW_ENT_MAX_SCAN = 16, NHW_HEAD_TAG_LEN = 2,
    NHW_TAIL_TWO     = 2,  NHW_CLOSE_LEN  = 2,  NHW_NUM_BUF_CAP  = 24, NHW_FMT_SLOTS    = 5,
    NHW_BAR_MIN_H    = 22, NHW_BAR_PAD_M  = 6,  NHW_BAR_GAP_MIN  = 4,  NHW_BTN_PAD_MIN  = 10,
    NHW_BAR_V_PAD    = 4,  NHW_LBL_CAP    = 128, NHW_MIN_BODY_H  = 24,
};
static const f32 NHW_BAR_H_DP = 26.0f, NHW_BAR_PAD_DP = 8.0f, NHW_BAR_GAP_DP = 6.0f, NHW_BTN_PAD_DP = 16.0f;

typedef struct { const char *name; u32 cp; } NhwEntity;
static const NhwEntity kNhwEntities[] = {
    { "nbsp", ' ' }, { "ensp", ' ' }, { "emsp", ' ' }, { "thinsp", ' ' }, { "mdash", 0x2014u }, { "ndash", 0x2013u },
    { "hellip", 0x2026u }, { "lsquo", 0x2018u }, { "rsquo", 0x2019u }, { "ldquo", 0x201Cu }, { "rdquo", 0x201Du },
    { "copy", 0x00A9u }, { "reg", 0x00AEu }, { "trade", 0x2122u }, { "bull", 0x2022u }, { "middot", 0x00B7u },
    { "laquo", 0x00ABu }, { "raquo", 0x00BBu }, { "times", 0x00D7u }, { "divide", 0x00F7u }, { "euro", 0x20ACu },
    { "pound", 0x00A3u }, { "yen", 0x00A5u }, { "sect", 0x00A7u }, { "para", 0x00B6u }, { "deg", 0x00B0u },
    { "plusmn", 0x00B1u }, { "larr", 0x2190u }, { "rarr", 0x2192u }, { "uarr", 0x2191u }, { "darr", 0x2193u },
};

typedef struct { const char *tag; i32 slot; const char *open_md; const char *close_md; } NhwInlineSpec;
static const NhwInlineSpec kNhwInlines[] = {
    { "b", 0, "**", "**" }, { "strong", 0, "**", "**" }, { "i", 1, "*", "*" }, { "em", 1, "*", "*" },
    { "u", 2, "<u>", "</u>" }, { "s", 3, "~~", "~~" }, { "del", 3, "~~", "~~" },
    { "strike", 3, "~~", "~~" }, { "mark", 4, "==", "==" },
};
enum { NHW_PEND_NONE = 0, NHW_PEND_A = 1, NHW_PEND_IMG = 2, NHW_PEND_PRE = 3, NHW_PEND_CODE = 4 };
typedef struct {
    Arena *scratch;
    XmlBuf out, link_buf, cell_buf;
    i32    skip_depth, pre_depth, code_depth, quote_depth, list_depth, tbl_cols, fmt_depth[NHW_FMT_SLOTS], list_num[NHW_MAX_LIST_D];
    u8     list_ord[NHW_MAX_LIST_D], pend_tag;
    b32    at_line_start, pending_space, in_link, in_table, in_cell, tbl_hdr_done, capped, oom, pre_lang_set;
    isize  pre_fence_nl_pos;
    Str    link_href, attr_href, attr_src, attr_alt;
} NhwCtx;
static Str nhw_unescape(Arena *a, Str raw) {
    if (!a || !raw.data || raw.len <= 0 || str_find(raw, STR("&")) < 0) return (raw.data && raw.len > 0) ? raw : STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, raw.len + 1);
    isize out_n = 0;
    for (isize i = 0; i < raw.len; ++i) {
        if (raw.data[i] == '&') {
            isize lim = isize_min(raw.len, i + NHW_ENT_MAX_SCAN), semi = IDX_NONE;
            for (isize j = i + 1; j < lim && semi == IDX_NONE; ++j) {
                if (raw.data[j] == ';') semi = j;
            }
            if (semi > i + 1) {
                Str ent = str_make(raw.data + i + 1, semi - i - 1);
                u32 cp = 0u;
                b32 ok = xml_decode_entity(ent, &cp);
                for (isize k = 0; !ok && k < countof(kNhwEntities); ++k) {
                    if (str_eq_cstr(ent, kNhwEntities[k].name)) {
                        cp = kNhwEntities[k].cp;
                        ok = 1;
                    }
                }
                if (ok) {
                    u8 enc[UTF8_LEN_4];
                    isize en = utf8_encode(cp, enc);
                    mem_copy(dst + out_n, enc, (usize)en);
                    out_n += en;
                    i = semi;
                    continue;
                }
            }
        }
        dst[out_n++] = raw.data[i];
    }
    dst[out_n] = 0u;
    return str_make(dst, out_n);
}

static b32 nhw_tag_in(Str name, const char *const *list, isize n) {
    for (isize i = 0; i < n; ++i) {
        if (str_eq_nocase(name, str_from_cstr(list[i]))) return 1;
    }
    return 0;
}
static inline b32 nhw_is_block(Str name) {
    static const char *const kB[] = { "p", "div", "section", "article", "main", "header", "footer", "nav", "aside", "figure", "figcaption" };
    return nhw_tag_in(name, kB, countof(kB));
}
static inline i32 nhw_head_lv(Str name) {
    return (name.len == NHW_HEAD_TAG_LEN && ascii_lower(name.data[0]) == 'h' &&
            name.data[1] >= '1' && name.data[1] <= (u8)('0' + NHW_MAX_HEADING)) ? (i32)(name.data[1] - '0') : 0;
}
static void nhw_skip_raw(XmlReader *r, Str tag) {
    u8 q = 0u;
    while (r->pos < r->len) {
        u8 c = r->src[r->pos++];
        if (q) {
            if (c == q) q = 0u;
        } else if (c == '"' || c == '\'') q = c;
        else if (c == '>') break;
    }
    r->state = XML_ST_CONTENT;
    while (r->pos + NHW_CLOSE_LEN + tag.len <= r->len) {
        if (r->src[r->pos] == '<' && r->src[r->pos + 1] == '/') {
            isize after = r->pos + NHW_CLOSE_LEN + tag.len;
            if (str_eq_nocase(str_make(r->src + r->pos + NHW_CLOSE_LEN, tag.len), tag) &&
                (after >= r->len || r->src[after] == '>' || ascii_is_space(r->src[after]))) {
                r->pos = after;
                while (r->pos < r->len && r->src[r->pos] != '>') r->pos++;
                if (r->pos < r->len) r->pos++;
                return;
            }
        }
        r->pos++;
    }
    r->pos = r->len;
}

static void nhw_out(NhwCtx *c, Str s) {
    if (c->capped || c->oom || s.len <= 0) return;
    if (c->out.len + s.len > NHW_MAX_OUT_BYTES) c->capped = 1;
    else if (!xml_buf_append_raw(&c->out, s)) c->oom = 1;
}
static void nhw_out_ch(NhwCtx *c, char ch) {
    u8 b = (u8)ch;
    nhw_out(c, str_make(&b, 1));
}
static void nhw_nl(NhwCtx *c, b32 blank) {
    if (c->out.len > 0) {
        b32 e1 = (c->out.data[c->out.len - 1] == '\n');
        b32 e2 = (c->out.len >= NHW_TAIL_TWO && e1 && c->out.data[c->out.len - NHW_TAIL_TWO] == '\n');
        if (blank && !e2) nhw_out(c, e1 ? STR("\n") : STR("\n\n"));
        else if (!blank && !e1) nhw_out_ch(c, '\n');
    }
    c->at_line_start = 1;
    c->pending_space = 0;
}
static void nhw_begin_line(NhwCtx *c) {
    if (!c->at_line_start) return;
    for (i32 i = 0; i < c->quote_depth; ++i) nhw_out(c, STR("> "));
    c->at_line_start = 0;
}
static void nhw_inline(NhwCtx *c, Str s) {
    if (c->capped || c->oom || s.len <= 0) return;
    if (c->in_link) {
        if (!xml_buf_append_raw(&c->link_buf, s)) c->oom = 1;
        return;
    }
    if (c->in_cell) {
        for (isize i = 0; i < s.len && !c->oom; ++i) {
            u8 ch = (s.data[i] == '\r' || s.data[i] == '\n') ? (u8)' ' : s.data[i];
            if (!xml_buf_append_raw(&c->cell_buf, (ch == '|') ? STR("\\|") : str_make(&ch, 1))) c->oom = 1;
        }
        return;
    }
    nhw_begin_line(c);
    nhw_out(c, s);
}
static void nhw_flush_sp(NhwCtx *c) {
    if (!c->pending_space) return;
    c->pending_space = 0;
    XmlBuf *b = c->in_link ? &c->link_buf : (c->in_cell ? &c->cell_buf : 0);
    if (b) {
        if (b->len > 0 && b->data[b->len - 1] != ' ' && !xml_buf_append_raw(b, STR(" "))) c->oom = 1;
    } else if (!c->at_line_start && c->out.len > 0 &&
               c->out.data[c->out.len - 1] != '\n' && c->out.data[c->out.len - 1] != ' ') nhw_out_ch(c, ' ');
}
static void nhw_inline_escaped(NhwCtx *c, Str s) {
    if (c->capped || c->oom || s.len <= 0) return;
    if (c->pre_depth > 0 || c->code_depth > 0) {
        nhw_inline(c, s);
        return;
    }
    isize run0 = 0;
    for (isize i = 0; i < s.len && !c->capped && !c->oom; ++i) {
        u8 ch = s.data[i];
        if (ch == '[' || ch == ']') {
            if (i > run0) nhw_inline(c, str_slice(s, run0, i));
            nhw_inline(c, (ch == '[') ? STR("\\[") : STR("\\]"));
            run0 = i + 1;
        }
    }
    if (run0 < s.len) nhw_inline(c, str_slice(s, run0, s.len));
}
static void nhw_text(NhwCtx *c, Str text) {
    if (c->capped || c->oom || text.len <= 0) return;
    if (c->pre_depth > 0 && !c->in_cell) {
        nhw_out(c, text);
        c->at_line_start = (text.data[text.len - 1] == '\n') ? 1 : 0;
        return;
    }
    for (isize i = 0; i < text.len && !c->capped && !c->oom;) {
        if (ascii_is_space(text.data[i])) {
            while (i < text.len && ascii_is_space(text.data[i])) i++;
            c->pending_space = 1;
            continue;
        }
        isize s = i;
        while (i < text.len && !ascii_is_space(text.data[i])) i++;
        nhw_flush_sp(c);
        nhw_inline_escaped(c, str_make(text.data + s, i - s));
    }
}
static void nhw_tbl_end_cell(NhwCtx *c) {
    if (!c->in_cell) return;
    c->in_cell = c->pending_space = 0;
    Str cell = (c->cell_buf.len > 0) ? str_trim(str_make(c->cell_buf.data, c->cell_buf.len)) : STR_EMPTY;
    if (c->tbl_cols == 0) {
        nhw_begin_line(c);
        nhw_out(c, STR("| "));
    } else nhw_out_ch(c, ' ');
    nhw_out(c, cell);
    nhw_out(c, STR(" |"));
    c->tbl_cols++;
    c->cell_buf.len = 0;
}
static void nhw_tbl_end_row(NhwCtx *c) {
    nhw_tbl_end_cell(c);
    if (c->tbl_cols <= 0) return;
    nhw_out_ch(c, '\n');
    if (!c->tbl_hdr_done) {
        nhw_out_ch(c, '|');
        for (i32 i = 0; i < c->tbl_cols; ++i) nhw_out(c, STR(" --- |"));
        nhw_out_ch(c, '\n');
        c->tbl_hdr_done = 1;
    }
    c->tbl_cols = c->pending_space = 0;
    c->at_line_start = 1;
}
static void nhw_flush_pend(NhwCtx *c) {
    if (c->pend_tag == NHW_PEND_A && !c->in_link) {
        nhw_flush_sp(c);
        c->in_link = 1;
        c->link_href = c->attr_href;
        c->link_buf.len = 0;
    } else if (c->pend_tag == NHW_PEND_IMG && c->attr_src.len > 0) {
        nhw_flush_sp(c);
        nhw_inline(c, STR("!["));
        Str alt = str_trim(c->attr_alt);
        for (isize i = 0; i < alt.len; ++i) {
            u8 ch = (alt.data[i] == '[' || alt.data[i] == ']' || alt.data[i] == '\r' || alt.data[i] == '\n') ? (u8)' ' : alt.data[i];
            nhw_inline(c, str_make(&ch, 1));
        }
        nhw_inline(c, STR("]("));
        nhw_inline(c, str_trim(c->attr_src));
        nhw_inline(c, STR(")"));
    }
    c->pend_tag = NHW_PEND_NONE;
    c->attr_href = c->attr_src = c->attr_alt = STR_EMPTY;
}

static b32 nhw_insert_fence_tag(NhwCtx *c, Str tag) {
    if (!c || c->pre_lang_set || c->pre_fence_nl_pos <= 0 || c->pre_fence_nl_pos >= c->out.len ||
        tag.len <= 0 || c->out.data[c->pre_fence_nl_pos] != '\n') return 0;
    if (c->out.len + tag.len > NHW_MAX_OUT_BYTES) return 0;
    isize old_len = c->out.len;
    if (!xml_buf_append_raw(&c->out, tag)) {
        c->oom = 1;
        return 0;
    }
    isize tail = old_len - c->pre_fence_nl_pos;
    mem_move(c->out.data + c->pre_fence_nl_pos + tag.len, c->out.data + c->pre_fence_nl_pos, (usize)tail);
    mem_copy(c->out.data + c->pre_fence_nl_pos, tag.data, (usize)tag.len);
    c->pre_fence_nl_pos += tag.len;
    c->pre_lang_set = 1;
    return 1;
}

static void nhw_try_class_lang(NhwCtx *c, Str cls) {
    if (!c || c->pre_depth <= 0 || c->pre_lang_set || cls.len <= 0) return;
    static const char *const kPfxs[] = { "language-", "lang-", "brush:" };
    isize i = 0;
    while (i < cls.len) {
        while (i < cls.len && ascii_is_space(cls.data[i])) i++;
        isize s = i;
        while (i < cls.len && !ascii_is_space(cls.data[i])) i++;
        if (i <= s) break;
        Str tok = str_slice(cls, s, i);
        for (isize pi = 0; pi < countof(kPfxs); ++pi) {
            Str pfx = str_from_cstr(kPfxs[pi]);
            if (str_starts_with_nocase(tok, pfx)) {
                tok = str_slice(tok, pfx.len, tok.len);
                break;
            }
        }
        SynLang lg = syn_lang_from_tag(tok);
        if (lg != SYN_LANG_PLAIN && lg != SYN_LANG_MARKDOWN) {
            (void)nhw_insert_fence_tag(c, tok);
            return;
        }
    }
}

static void nhw_on_open(NhwCtx *c, XmlReader *r, Str name, b32 sc) {
    static const char *const kRaw[] = { "script", "style", "noscript" };
    static const char *const kVoid[] = { "br", "hr", "img", "meta", "link", "input", "area", "base", "col", "source", "wbr" };
    if (nhw_tag_in(name, kRaw, countof(kRaw))) {
        if (!sc) nhw_skip_raw(r, name);
        return;
    }
    if (str_eq_nocase(name, STR("head")) || str_eq_nocase(name, STR("svg"))) {
        if (!sc) c->skip_depth++;
        return;
    }
    if (c->skip_depth > 0) return;
    if (str_eq_nocase(name, STR("br"))) {
        if (c->in_cell || c->in_link) c->pending_space = 1;
        else {
            nhw_out_ch(c, '\n');
            c->at_line_start = 1;
            c->pending_space = 0;
        }
        return;
    }
    if (str_eq_nocase(name, STR("hr"))) {
        nhw_nl(c, 1);
        nhw_out(c, STR("---\n\n"));
        c->at_line_start = 1;
        return;
    }
    if (str_eq_nocase(name, STR("img"))) {
        c->pend_tag = NHW_PEND_IMG;
        return;
    }
    if (sc || nhw_tag_in(name, kVoid, countof(kVoid))) return;
    i32 h = nhw_head_lv(name);
    if (h > 0) {
        nhw_nl(c, 1);
        nhw_begin_line(c);
        for (i32 i = 0; i < h; ++i) nhw_out_ch(c, '#');
        nhw_out_ch(c, ' ');
        return;
    }
    for (isize i = 0; i < countof(kNhwInlines); ++i) {
        if (str_eq_nocase(name, str_from_cstr(kNhwInlines[i].tag))) {
            if (c->fmt_depth[kNhwInlines[i].slot]++ == 0) {
                nhw_flush_sp(c);
                nhw_inline(c, str_from_cstr(kNhwInlines[i].open_md));
            }
            return;
        }
    }
    if (str_eq_nocase(name, STR("code"))) {
        if (c->code_depth++ == 0 && c->pre_depth == 0) {
            nhw_flush_sp(c);
            nhw_inline(c, STR("`"));
        } else if (c->pre_depth > 0 && !c->pre_lang_set) {
            c->pend_tag = NHW_PEND_CODE;
        }
    } else if (str_eq_nocase(name, STR("a"))) c->pend_tag = NHW_PEND_A;
    else if (str_eq_nocase(name, STR("table"))) {
        nhw_nl(c, 1);
        c->in_table = 1;
        c->in_cell = c->tbl_hdr_done = c->tbl_cols = 0;
    } else if (str_eq_nocase(name, STR("tr")) && c->in_table) {
        nhw_tbl_end_row(c);
        nhw_nl(c, 0);
    } else if ((str_eq_nocase(name, STR("th")) || str_eq_nocase(name, STR("td"))) && c->in_table) {
        nhw_tbl_end_cell(c);
        c->in_cell = 1;
        c->cell_buf.len = c->pending_space = 0;
    } else if (str_eq_nocase(name, STR("ul")) || str_eq_nocase(name, STR("ol"))) {
        nhw_nl(c, c->list_depth == 0);
        if (c->list_depth < NHW_MAX_LIST_D) {
            c->list_ord[c->list_depth] = str_eq_nocase(name, STR("ol")) ? 1u : 0u;
            c->list_num[c->list_depth] = 0;
        }
        c->list_depth++;
    } else if (str_eq_nocase(name, STR("li"))) {
        nhw_nl(c, 0);
        nhw_begin_line(c);
        i32 lv = i32_clamp(1, c->list_depth, NHW_MAX_LIST_D);
        for (i32 i = 1; i < lv; ++i) nhw_out(c, STR("  "));
        if (c->list_depth > 0 && c->list_ord[lv - 1]) {
            char nb[NHW_NUM_BUF_CAP];
            cstr_fmt(nb, NHW_NUM_BUF_CAP, "%d. ", ++c->list_num[lv - 1]);
            nhw_out(c, str_from_cstr(nb));
        } else nhw_out(c, STR("- "));
    } else if (str_eq_nocase(name, STR("blockquote"))) {
        nhw_nl(c, 1);
        c->quote_depth++;
    } else if (str_eq_nocase(name, STR("pre")) && c->pre_depth++ == 0 && !c->in_cell) {
        nhw_nl(c, 1);
        nhw_out(c, STR("```"));
        c->pre_fence_nl_pos = c->out.len;
        c->pre_lang_set = 0;
        nhw_out_ch(c, '\n');
        c->pend_tag = NHW_PEND_PRE;
        c->at_line_start = 1;
    } else if (nhw_is_block(name) && !c->in_cell) nhw_nl(c, 1);
}
static void nhw_on_close(NhwCtx *c, Str name) {
    if (str_eq_nocase(name, STR("head")) || str_eq_nocase(name, STR("svg"))) {
        if (c->skip_depth > 0) c->skip_depth--;
        return;
    }
    if (c->skip_depth > 0) return;
    for (isize i = 0; i < countof(kNhwInlines); ++i) {
        if (str_eq_nocase(name, str_from_cstr(kNhwInlines[i].tag))) {
            if (c->fmt_depth[kNhwInlines[i].slot] > 0 && --c->fmt_depth[kNhwInlines[i].slot] == 0) {
                nhw_inline(c, str_from_cstr(kNhwInlines[i].close_md));
            }
            return;
        }
    }
    if (str_eq_nocase(name, STR("code")) && c->code_depth > 0 && --c->code_depth == 0 && c->pre_depth == 0) nhw_inline(c, STR("`"));
    else if (str_eq_nocase(name, STR("a")) && c->in_link) {
        c->in_link = 0;
        Str lt = (c->link_buf.len > 0) ? str_trim(str_make(c->link_buf.data, c->link_buf.len)) : STR_EMPTY;
        Str href = str_trim(c->link_href);
        if (href.len > 0) {
            nhw_inline(c, STR("["));
            nhw_inline(c, lt.len > 0 ? lt : href);
            nhw_inline(c, STR("]("));
            nhw_inline(c, href);
            nhw_inline(c, STR(")"));
        } else if (lt.len > 0) nhw_inline(c, lt);
        c->link_buf.len = 0;
        c->link_href = STR_EMPTY;
    } else if (str_eq_nocase(name, STR("table"))) {
        nhw_tbl_end_row(c);
        c->in_table = 0;
        nhw_nl(c, 1);
    } else if (str_eq_nocase(name, STR("tr")) && c->in_table) nhw_tbl_end_row(c);
    else if ((str_eq_nocase(name, STR("th")) || str_eq_nocase(name, STR("td"))) && c->in_table) nhw_tbl_end_cell(c);
    else if (str_eq_nocase(name, STR("ul")) || str_eq_nocase(name, STR("ol"))) {
        if (c->list_depth > 0) c->list_depth--;
        nhw_nl(c, c->list_depth == 0);
    } else if (str_eq_nocase(name, STR("li"))) nhw_nl(c, 0);
    else if (str_eq_nocase(name, STR("blockquote"))) {
        if (c->quote_depth > 0) c->quote_depth--;
        nhw_nl(c, 1);
    } else if (str_eq_nocase(name, STR("pre")) && c->pre_depth > 0 && --c->pre_depth == 0 && !c->in_cell) {
        if (!c->pre_lang_set && c->pre_fence_nl_pos > 0 && c->pre_fence_nl_pos + 1 < c->out.len) {
            Str body = str_make(c->out.data + c->pre_fence_nl_pos + 1, c->out.len - (c->pre_fence_nl_pos + 1));
            SynLang det = syn_detect_lang(body);
            if (det != SYN_LANG_PLAIN && det != SYN_LANG_MARKDOWN) {
                Str nm = syn_lang_label(det);
                if (nm.len > 0) (void)nhw_insert_fence_tag(c, nm);
            }
        }
        c->pre_fence_nl_pos = 0;
        c->pre_lang_set = 0;
        nhw_nl(c, 0);
        nhw_out(c, STR("```\n\n"));
        c->at_line_start = 1;
    } else if ((nhw_head_lv(name) > 0 || nhw_is_block(name)) && !c->in_cell) nhw_nl(c, 1);
}

b32 note_html_to_markdown(Arena *a, Str html, Str *out_md) {
    if (out_md) *out_md = STR_EMPTY;
    if (!a || !out_md) return 0;
    if (!html.data || html.len <= 0) return 1;
    ArenaTemp scr = scratch_begin(&a, 1);
    NhwCtx ctx = { .scratch = scr.arena, .at_line_start = 1 };
    XmlReader r = xml_reader_from_str(html);
    XmlTok tok;
    while (!ctx.capped && !ctx.oom) {
        isize prev = r.pos;
        if (!xml_next(&r, &tok)) {
            if (tok.kind == XML_EOF || r.pos >= r.len) break;
            if (r.state == XML_ST_ATTRS) {
                while (r.pos < r.len && !ascii_is_space(r.src[r.pos]) && r.src[r.pos] != '>') r.pos++;
                if (r.pos < r.len && r.src[r.pos] == '>') {
                    r.pos++;
                    r.state = XML_ST_CONTENT;
                }
            }
            if (r.pos <= prev && r.pos < r.len) r.pos++;
            continue;
        }
        if (tok.kind != XML_ATTR && ctx.pend_tag != NHW_PEND_NONE) nhw_flush_pend(&ctx);
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) nhw_on_open(&ctx, &r, tok.name, tok.kind == XML_SELF_CLOSE_TAG);
        else if (tok.kind == XML_CLOSE_TAG) nhw_on_close(&ctx, tok.name);
        else if (tok.kind == XML_ATTR) {
            if (ctx.pend_tag == NHW_PEND_A && str_eq_nocase(tok.name, STR("href"))) ctx.attr_href = nhw_unescape(ctx.scratch, tok.value);
            else if (ctx.pend_tag == NHW_PEND_IMG && str_eq_nocase(tok.name, STR("src"))) ctx.attr_src = nhw_unescape(ctx.scratch, tok.value);
            else if (ctx.pend_tag == NHW_PEND_IMG && str_eq_nocase(tok.name, STR("alt"))) ctx.attr_alt = nhw_unescape(ctx.scratch, tok.value);
            else if ((ctx.pend_tag == NHW_PEND_PRE || ctx.pend_tag == NHW_PEND_CODE) &&
                     str_eq_nocase(tok.name, STR("class"))) {
                nhw_try_class_lang(&ctx, nhw_unescape(ctx.scratch, tok.value));
            }
        } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && ctx.skip_depth == 0) {
            nhw_text(&ctx, (tok.kind == XML_TEXT) ? nhw_unescape(ctx.scratch, tok.value) : tok.value);
        }
    }
    if (ctx.pend_tag != NHW_PEND_NONE) nhw_flush_pend(&ctx);
    if (ctx.in_table) nhw_tbl_end_row(&ctx);
    if (ctx.pre_depth > 0) {
        nhw_nl(&ctx, 0);
        nhw_out(&ctx, STR("```\n"));
    }
    b32 ok = !ctx.oom;
    if (ok && ctx.out.len > 0) {
        Str res = str_make(ctx.out.data, ctx.out.len);
        while (res.len > 0 && (res.data[res.len - 1] == '\n' || res.data[res.len - 1] == ' ')) res.len--;
        *out_md = str_clone(a, res);
    }
    xml_buf_free(&ctx.out);
    xml_buf_free(&ctx.link_buf);
    xml_buf_free(&ctx.cell_buf);
    scratch_end(scr);
    return ok;
}
#ifndef NOTE_HTML_WY_NO_VIEWPORT
enum { NHW_CACHE_SLOTS = 2 };
typedef struct { u64 tab_uid, edit_gen, lru_tick; i64 doc_bytes; const u8 *orig_ptr; NoteTab preview_tab; b32 doc_ready; } NoteHtmlWyCache;
static NoteHtmlWyCache *g_html_wy_cache[NHW_CACHE_SLOTS] = { 0, 0 };
static u64 g_html_wy_clock = 0;

static void nhw_free_preview(NoteTab *pt, b32 bmk) {
    note_tab_free_md_tbl_edit(pt);
    note_tab_free_md_caches(pt);
    note_tab_free_syn_cache(pt);
    if (bmk) note_bookmarks_free(pt);
}
static void nhw_free_slot(i32 idx) {
    NoteHtmlWyCache *hc = g_html_wy_cache[idx];
    if (!hc) return;
    nhw_free_preview(&hc->preview_tab, 1);
    if (hc->doc_ready) doc_free(&hc->preview_tab.doc);
    os_mem_free(hc);
    g_html_wy_cache[idx] = 0;
}
static void note_html_wy_free(void) {
    for (i32 i = 0; i < NHW_CACHE_SLOTS; ++i) nhw_free_slot(i);
}
static void note_html_wy_free_tab(NoteTab *tab) {
    if (!tab) return;
    for (i32 i = 0; i < NHW_CACHE_SLOTS; ++i) {
        if (g_html_wy_cache[i] && g_html_wy_cache[i]->tab_uid == tab->tab_uid) nhw_free_slot(i);
    }
}
static NoteHtmlWyCache *nhw_sync_cache(NoteTab *tab) {
    if (!tab) return 0;
    i32 slot = IDX_NONE;
    i32 empty_slot = IDX_NONE;
    i32 lru_slot = 0;
    for (i32 i = 0; i < NHW_CACHE_SLOTS; ++i) {
        NoteHtmlWyCache *c = g_html_wy_cache[i];
        if (!c) {
            if (empty_slot < 0) empty_slot = i;
        } else {
            if (c->doc_ready && c->tab_uid == tab->tab_uid) {
                slot = i;
                break;
            }
            if (!g_html_wy_cache[lru_slot] || c->lru_tick < g_html_wy_cache[lru_slot]->lru_tick) lru_slot = i;
        }
    }
    if (slot < 0) slot = (empty_slot >= 0) ? empty_slot : lru_slot;
    if (!g_html_wy_cache[slot]) g_html_wy_cache[slot] = (NoteHtmlWyCache *)os_mem_calloc(1, sizeof(NoteHtmlWyCache));
    NoteHtmlWyCache *hc = g_html_wy_cache[slot];
    if (!hc) return 0;
    hc->lru_tick = ++g_html_wy_clock;
    b32 same = (hc->doc_ready && hc->tab_uid == tab->tab_uid) ? 1 : 0;
    if (same && hc->edit_gen == tab->doc.edit_gen && hc->doc_bytes == tab->doc.total_bytes && hc->orig_ptr == tab->doc.orig_map.data) {
        cstr_copy_cstr(hc->preview_tab.path, PATH_CAP, tab->path);
        return hc;
    }
    i64 prev_top = same ? hc->preview_tab.top_line : 0;
    i32 prev_sub = same ? hc->preview_tab.top_subrow : 0;
    NoteTab *pt = &hc->preview_tab;
    nhw_free_preview(pt, 0);
    if (hc->doc_ready) doc_free(&pt->doc);
    mem_zero(pt, sizeof(*pt));
    doc_init(&pt->doc);
    hc->doc_ready = pt->lang_manual = pt->md_wysiwyg = 1;
    pt->tab_uid = tab->tab_uid;
    pt->lang = SYN_LANG_MARKDOWN;
    pt->doc_mode = NOTE_MODE_HTML;
    pt->is_scratch = tab->is_scratch;
    pt->preferred_x_px = IDX_NONE;
    cstr_copy_cstr(pt->path, PATH_CAP, tab->path);
    i64 rn = i64_min(tab->doc.total_bytes, (i64)NHW_MAX_IN_BYTES);
    u8 *src = (rn > 0) ? (u8 *)os_mem_alloc((usize)rn) : 0;
    if (src) {
        i64 got = doc_read_bytes(&tab->doc, 0, src, rn);
        Arena md_a = arena_create((usize)(got * 2 + NHW_ARENA_PAD));
        Str md = STR_EMPTY;
        if (note_html_to_markdown(&md_a, str_make(src, (isize)got), &md) && md.len > 0) doc_set_text_mem(&pt->doc, md);
        arena_destroy(&md_a);
        os_mem_free(src);
    }
    pt->top_line = i64_clamp(0, prev_top, i64_max(0, doc_total_lines(&pt->doc) - 1));
    pt->top_subrow = prev_sub;
    hc->tab_uid = tab->tab_uid;
    hc->edit_gen = tab->doc.edit_gen;
    hc->doc_bytes = tab->doc.total_bytes;
    hc->orig_ptr = tab->doc.orig_map.data;
    return hc;
}
void note_html_wysiwyg_toggle(NoteApp *app) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return;
    note_tab_sync_view_id(tab);
    if (tab->view_id == VIEW_HTML_WYSIWYG) {
        if (note_tab_set_view(app, tab, VIEW_RAW)) {
            note_app_center_cursor(app, tab);
            note_app_set_status(app, "HTML Source view");
        }
    } else if (note_tab_set_view(app, tab, VIEW_HTML_WYSIWYG)) note_app_set_status(app, "HTML Preview (Read-Only)");
    note_app_save_file_pref(app, tab, FPREF_WYSIWYG);
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}
static void note_html_wy_draw_viewport(NoteUi *ui, NoteTab *tab, Rect ed_r) {
    if (!ui || !ui->app || !ui->f.c || !tab || ed_r.w <= 0 || ed_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    f32 z = ui->f.scale;
    i32 bar_h = ui_sc(z, NHW_BAR_H_DP, NHW_BAR_MIN_H);
    if (ed_r.h > bar_h + NHW_MIN_BODY_H) {
        Rect bar_r = rect_cut_top(&ed_r, bar_h);
        note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("html_wy_bar"), bar_r, UI_WF_NONE);
        draw_rect_fill(c, bar_r, ui->th->bar_bg);
        draw_rect_fill(c, rect_get_bottom(bar_r, 1), ui->th->bar_border);
        i32 f11 = ui_font_px(z, app->tw.font_ui_xs), pad_x = ui_sc(z, NHW_BAR_PAD_DP, NHW_BAR_PAD_M);
        i32 gap = ui_sc(z, NHW_BAR_GAP_DP, NHW_BAR_GAP_MIN), bpad = ui_sc(z, NHW_BTN_PAD_DP, NHW_BTN_PAD_MIN);
        Rect rem = rect_make(bar_r.x + pad_x, bar_r.y + 2, i32_max(0, bar_r.w - pad_x * 2), i32_max(1, bar_r.h - NHW_BAR_V_PAD));
        Str btn_lbl = STR("Edit HTML Source");
        i32 bw = os_text_width(OS_FONT_REGULAR, f11, btn_lbl) + bpad;
        if (rem.w >= bw) {
            Rect btn_r = rect_cut_right(&rem, bw);
            (void)rect_cut_right(&rem, gap);
            if (ui_button(&ui->f, btn_r, btn_lbl, f11, 1, 0, 1, 0).clicked) {
                note_html_wysiwyg_toggle(app);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
        if (rem.w > gap) {
            char lbuf[NHW_LBL_CAP];
            Str fit = ui_ellipsize_text(STR("HTML Preview (Read-Only)"), OS_FONT_REGULAR, f11, rem.w, lbuf, NHW_LBL_CAP);
            if (fit.len > 0) {
                OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
                canvas_push_clip(c, rem);
                draw_text(c, OS_FONT_REGULAR, f11, rem.x, bar_r.y + (bar_r.h - fm11.line_height) / 2, fit, ui->th->muted_text);
                canvas_pop_clip(c);
            }
        }
        note_surface_end(c);
    }
    NoteHtmlWyCache *hc = nhw_sync_cache(tab);
    if (!hc) return;
    if (app->focus == FOCUS_EDITOR && app->popover == POP_NONE && ui->f.inp && hc->preview_tab.doc.has_sel) {
        const OS_Input *inp = ui->f.inp;
        for (isize ki = 0; ki < inp->key_count; ++ki) {
            if (inp->keys[ki].key == OS_KEY_C && (inp->keys[ki].mods & OS_MOD_CTRL) != 0u &&
                (inp->keys[ki].mods & (OS_MOD_ALT | OS_MOD_SHIFT)) == 0u) {
                i64 slo = 0, shi = 0;
                if (doc_sel_range(&hc->preview_tab.doc, &slo, &shi) && shi > slo) {
                    i64 clen = i64_min(shi - slo, (i64)NHW_MAX_OUT_BYTES);
                    u8 *cbuf = (u8 *)os_mem_alloc((usize)clen);
                    if (cbuf) {
                        i64 got = doc_read_bytes(&hc->preview_tab.doc, slo, cbuf, clen);
                        if (got > 0) os_clipboard_set(str_make(cbuf, (isize)got));
                        os_mem_free(cbuf);
                    }
                }
                break;
            }
        }
    }
    draw_editor_viewport(ui, &hc->preview_tab, ed_r);
    app->fast_paint.valid = 0;
}

#endif
