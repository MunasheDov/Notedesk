#pragma once

/*
 * app/note_format.h — Pure-C11 Document Pretty-Printers & External Formatter Pipe.
 *
 * Implements note_format_document() for JSON, XML/HTML/SVG/XAML/CSPROJ, CSS, SQL,
 * CSV/TSV, Markdown, and generic code (with optional [format.<ext>] tasks.ini pipe).
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

enum {
    FMT_MAX_BYTES         = 4 * 1024 * 1024, FMT_BUF_INIT_CAP      = 4096,
    FMT_JSON_MAX_DEPTH    = 128,             FMT_MAX_INDENT_DEPTH  = 64,
    FMT_INLINE_TEXT_MAX   = 120,             FMT_CSV_MAX_COLS      = 4096,
    FMT_CSV_INIT_ROWS     = 64,              FMT_CSV_INIT_CELLS    = 256,
    FMT_INI_MAX_BYTES     = 128 * 1024,      FMT_EXT_CAP           = 32,
    FMT_CMD_CAP           = 512,             FMT_HEX_DIGITS        = 4,
    FMT_MD_MAX_HASHES     = 6,               FMT_MD_BLANK_COLLAPSE = 3,
    FMT_MD_HARD_BREAK_SP  = 2,               FMT_MD_FENCE_MIN      = 3,
    FMT_MD_MAX_LEAD_SP    = 3,               FMT_SQL_MAX_WORDS     = 3,
};

typedef struct { u8 *data; isize len, cap; b32 oom; } FmtBuf;

static b32 fmt_buf_grow(FmtBuf *b, isize extra) {
    if (!b || b->oom || extra < 0) return 0;
    if (b->len + extra <= b->cap) return 1;
    isize ncap = b->cap > 0 ? b->cap : FMT_BUF_INIT_CAP;
    while (ncap < b->len + extra) {
        if (ncap > ISIZE_MAX / 2) return (b->oom = 1, 0);
        ncap *= 2;
    }
    u8 *p = (u8 *)os_mem_realloc(b->data, (usize)ncap);
    if (!p) return (b->oom = 1, 0);
    b->data = p;
    b->cap = ncap;
    return 1;
}
static void fmt_buf_put(FmtBuf *b, const void *src, isize n) {
    if (!b || !src || n <= 0 || !fmt_buf_grow(b, n)) return;
    mem_copy(b->data + b->len, src, (usize)n);
    b->len += n;
}
static void fmt_buf_ch(FmtBuf *b, u8 ch) { if (b && fmt_buf_grow(b, 1)) b->data[b->len++] = ch; }
static void fmt_buf_str(FmtBuf *b, Str s) { if (s.data && s.len > 0) fmt_buf_put(b, s.data, s.len); }
static void fmt_buf_cstr(FmtBuf *b, const char *s) { if (s) fmt_buf_put(b, s, cstr_len(s)); }
static void fmt_buf_free(FmtBuf *b) {
    if (!b) return;
    os_mem_free(b->data);
    mem_zero(b, sizeof(*b));
}
static b32  fmt_is_hex(u8 c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static b32  fmt_is_ws(u8 c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static void fmt_buf_indent(FmtBuf *b, i32 depth, b32 use_spaces, i32 indent_w) {
    i32 d = i32_clamp(0, depth, FMT_MAX_INDENT_DEPTH);
    i32 n = use_spaces ? (d * i32_clamp(NOTE_TAB_MIN, indent_w, NOTE_TAB_MAX)) : d;
    for (i32 i = 0; i < n; ++i) fmt_buf_ch(b, use_spaces ? ' ' : '\t');
}
static void fmt_buf_trim_line_sp(FmtBuf *out) {
    while (out->len > 0 && (out->data[out->len - 1] == ' ' || out->data[out->len - 1] == '\t')) out->len--;
}
static void fmt_buf_line_ind(FmtBuf *out, i32 depth, b32 use_spaces, i32 indent_w, Str s) {
    fmt_buf_indent(out, depth, use_spaces, indent_w);
    fmt_buf_str(out, s);
    fmt_buf_ch(out, '\n');
}
static isize fmt_scan_c_comment(Str src, isize pos) {
    isize rel = str_find(str_slice(src, pos + 2, src.len), STR("*/"));
    return (rel >= 0) ? (pos + 2 + rel + 2) : src.len;
}
static b32 fmt_str_in_list(Str w, const char *const *list, isize count) {
    for (isize i = 0; i < count; ++i) if (str_eq_nocase(w, str_from_cstr(list[i]))) return 1;
    return 0;
}
static Str fmt_next_line(Str src, isize *io_pos) {
    isize ls = *io_pos, p = ls;
    while (p < src.len && src.data[p] != '\n') p++;
    isize le = (p > ls && src.data[p - 1] == '\r') ? (p - 1) : p;
    if (p < src.len && src.data[p] == '\n') p++;
    *io_pos = p;
    return str_slice(src, ls, le);
}

/* ---- 1. Strict Non-Recursive JSON Pretty-Printer ---- */

typedef struct { b32 is_obj; } FmtJsonFrame;

static void fmt_json_skip_ws(Str src, isize *pos, i64 *line) {
    while (*pos < src.len) {
        u8 c = src.data[*pos];
        if (c == '\n') (*line)++;
        if (!fmt_is_ws(c)) break;
        (*pos)++;
    }
}
static b32 fmt_json_scan_str(Str src, isize *pos, Str *out_raw) {
    isize start = *pos;
    if (start >= src.len || src.data[start] != '"') return 0;
    for (isize p = start + 1; p < src.len; ++p) {
        u8 c = src.data[p];
        if (c == '"') {
            *pos = p + 1;
            *out_raw = str_slice(src, start, p + 1);
            return 1;
        }
        if (c < (u8)ASCII_SPACE) return 0;
        if (c == '\\') {
            if (++p >= src.len) return 0;
            u8 e = src.data[p];
            if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') continue;
            if (e == 'u' && p + FMT_HEX_DIGITS < src.len) {
                for (i32 k = 0; k < FMT_HEX_DIGITS; ++k) if (!fmt_is_hex(src.data[++p])) return 0;
                continue;
            }
            return 0;
        }
    }
    return 0;
}
static b32 fmt_json_scan_digits(Str src, isize *pos) {
    if (*pos >= src.len || !ascii_is_digit(src.data[*pos])) return 0;
    while (*pos < src.len && ascii_is_digit(src.data[*pos])) (*pos)++;
    return 1;
}
static b32 fmt_json_scan_num(Str src, isize *pos, Str *out_raw) {
    isize start = *pos, p = start;
    if (p < src.len && src.data[p] == '-') p++;
    if (p >= src.len) return 0;
    if (src.data[p] == '0') p++;
    else if (src.data[p] >= '1' && src.data[p] <= '9') (void)fmt_json_scan_digits(src, &p);
    else return 0;
    if (p < src.len && src.data[p] == '.') {
        p++;
        if (!fmt_json_scan_digits(src, &p)) return 0;
    }
    if (p < src.len && (src.data[p] == 'e' || src.data[p] == 'E')) {
        p++;
        if (p < src.len && (src.data[p] == '+' || src.data[p] == '-')) p++;
        if (!fmt_json_scan_digits(src, &p)) return 0;
    }
    *pos = p;
    *out_raw = str_slice(src, start, p);
    return 1;
}
static b32 fmt_json_emit_key(Str src, isize *pos, i64 *line, FmtBuf *out) {
    Str key = STR_EMPTY;
    if (!fmt_json_scan_str(src, pos, &key)) return 0;
    fmt_buf_str(out, key);
    fmt_json_skip_ws(src, pos, line);
    if (*pos >= src.len || src.data[*pos] != ':') return 0;
    (*pos)++;
    fmt_buf_cstr(out, ": ");
    return 1;
}
static b32 fmt_json_try_lit(Str src, isize *pos, FmtBuf *out) {
    static const char *const kLits[] = { "true", "false", "null" };
    Str rem = str_slice(src, *pos, src.len);
    for (isize i = 0; i < countof(kLits); ++i) {
        Str lit = str_from_cstr(kLits[i]);
        if (str_starts_with(rem, lit)) {
            fmt_buf_str(out, lit);
            *pos += lit.len;
            return 1;
        }
    }
    return 0;
}

static b32 fmt_format_json(Str src, b32 use_spaces, i32 indent_w, FmtBuf *out, i64 *out_err_line) {
    ArenaTemp sc = scratch_begin(0, 0);
    FmtJsonFrame *stk = arena_push(sc.arena, FmtJsonFrame, FMT_JSON_MAX_DEPTH);
    i32 depth = 0;
    isize pos = 0;
    i64 line = 1;
    b32 expect_val = 1, ok = 1;

    fmt_json_skip_ws(src, &pos, &line);
    if (pos >= src.len) {
        scratch_end(sc);
        return 1;
    }

    while (ok && !out->oom) {
        fmt_json_skip_ws(src, &pos, &line);
        if (expect_val) {
            u8 c = (pos < src.len) ? src.data[pos] : 0;
            if (pos >= src.len) ok = 0;
            else if (c == '{' || c == '[') {
                b32 is_obj = (c == '{') ? 1 : 0;
                u8 close_ch = is_obj ? '}' : ']';
                pos++;
                fmt_json_skip_ws(src, &pos, &line);
                if (pos < src.len && src.data[pos] == close_ch) {
                    pos++;
                    fmt_buf_ch(out, c);
                    fmt_buf_ch(out, close_ch);
                    expect_val = 0;
                } else if (depth >= FMT_JSON_MAX_DEPTH) ok = 0;
                else {
                    stk[depth++].is_obj = is_obj;
                    fmt_buf_ch(out, c);
                    fmt_buf_ch(out, '\n');
                    fmt_buf_indent(out, depth, use_spaces, indent_w);
                    if (is_obj && !fmt_json_emit_key(src, &pos, &line, out)) ok = 0;
                }
            } else if (c == '"' || c == '-' || ascii_is_digit(c)) {
                Str raw = STR_EMPTY;
                ok = (c == '"') ? fmt_json_scan_str(src, &pos, &raw) : fmt_json_scan_num(src, &pos, &raw);
                if (ok) fmt_buf_str(out, raw);
                expect_val = 0;
            } else if (fmt_json_try_lit(src, &pos, out)) expect_val = 0;
            else ok = 0;
        } else {
            if (depth == 0) break;
            u8 c = (pos < src.len) ? src.data[pos] : 0;
            b32 is_obj = stk[depth - 1].is_obj;
            u8 close_ch = is_obj ? '}' : ']';
            if (pos >= src.len) ok = 0;
            else if (c == ',') {
                pos++;
                fmt_buf_cstr(out, ",\n");
                fmt_buf_indent(out, depth, use_spaces, indent_w);
                fmt_json_skip_ws(src, &pos, &line);
                if (is_obj && !fmt_json_emit_key(src, &pos, &line, out)) ok = 0;
                expect_val = 1;
            } else if (c == close_ch) {
                pos++;
                depth--;
                fmt_buf_ch(out, '\n');
                fmt_buf_indent(out, depth, use_spaces, indent_w);
                fmt_buf_ch(out, close_ch);
            } else ok = 0;
        }
    }

    if (ok) {
        fmt_json_skip_ws(src, &pos, &line);
        if (pos != src.len || depth != 0 || expect_val) ok = 0;
    }
    if (ok && out->len > 0) fmt_buf_ch(out, '\n');
    if (!ok && out_err_line) *out_err_line = line;
    scratch_end(sc);
    return ok && !out->oom;
}

/* ---- 2. XML / HTML / SVG / XAML / CSPROJ Formatter ---- */

static b32 fmt_is_html_void(Str tag) {
    static const char *const kV[] = { "area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr" };
    return fmt_str_in_list(tag, kV, countof(kV));
}
static b32 fmt_is_html_raw_tag(Str tag) {
    static const char *const kR[] = { "script", "style", "pre", "textarea" };
    return fmt_str_in_list(tag, kR, countof(kR));
}
static Str fmt_markup_tag_name(Str tag_tok) {
    isize p = (tag_tok.len > 1 && tag_tok.data[1] == '/') ? 2 : 1, s = p;
    while (p < tag_tok.len && !fmt_is_ws(tag_tok.data[p]) && tag_tok.data[p] != '>' && tag_tok.data[p] != '/') p++;
    return str_slice(tag_tok, s, p);
}
static isize fmt_markup_find_gt(Str src, isize start) {
    u8 q = 0;
    for (isize p = start + 1; p < src.len; ++p) {
        u8 c = src.data[p];
        if (q != 0) { if (c == q) q = 0; }
        else if (c == '"' || c == '\'') q = c;
        else if (c == '>') return p + 1;
    }
    return src.len;
}
static b32 fmt_markup_match_close(Str src, isize pos, Str open_name, b32 is_html, isize *out_end) {
    if (pos + 2 >= src.len || src.data[pos] != '<' || src.data[pos + 1] != '/') return 0;
    isize end = fmt_markup_find_gt(src, pos);
    Str cname = fmt_markup_tag_name(str_slice(src, pos, end));
    if (!(is_html ? str_eq_nocase(cname, open_name) : str_eq(cname, open_name))) return 0;
    *out_end = end;
    return 1;
}
static b32 fmt_markup_try_span(Str src, isize *io_pos, Str open_m, Str close_m,
                               i32 depth, b32 use_spaces, i32 indent_w, FmtBuf *out) {
    if (!str_starts_with(str_slice(src, *io_pos, src.len), open_m)) return 0;
    isize rel = str_find(str_slice(src, *io_pos + open_m.len, src.len), close_m);
    isize end = (rel >= 0) ? (*io_pos + open_m.len + rel + close_m.len) : src.len;
    fmt_buf_line_ind(out, depth, use_spaces, indent_w, str_slice(src, *io_pos, end));
    *io_pos = end;
    return 1;
}
static void fmt_buf_line3_ind(FmtBuf *out, i32 depth, b32 sp, i32 w, Str a, Str b, Str c) {
    fmt_buf_indent(out, depth, sp, w);
    fmt_buf_str(out, a);
    fmt_buf_str(out, b);
    fmt_buf_str(out, c);
    fmt_buf_ch(out, '\n');
}

static b32 fmt_format_markup(Str src, b32 is_html, b32 use_spaces, i32 indent_w, FmtBuf *out) {
    i32 depth = 0;
    for (isize pos = 0; pos < src.len && !out->oom;) {
        if (src.data[pos] != '<') {
            isize s = pos;
            while (pos < src.len && src.data[pos] != '<') pos++;
            for (Str rem = str_trim(str_slice(src, s, pos)); rem.len > 0;) {
                Cut lc = str_cut(rem, '\n');
                Str ln = str_trim(lc.head);
                rem = lc.ok ? lc.tail : STR_EMPTY;
                if (ln.len > 0) fmt_buf_line_ind(out, depth, use_spaces, indent_w, ln);
            }
            continue;
        }
        if (fmt_markup_try_span(src, &pos, STR("<!--"), STR("-->"), depth, use_spaces, indent_w, out) ||
            fmt_markup_try_span(src, &pos, STR("<![CDATA["), STR("]]>"), depth, use_spaces, indent_w, out)) continue;
        isize end = fmt_markup_find_gt(src, pos);
        Str tok = str_slice(src, pos, end);
        if (tok.len >= 2 && (tok.data[1] == '?' || tok.data[1] == '!' || tok.data[1] == '/')) {
            if (tok.data[1] == '/' && depth > 0) depth--;
            fmt_buf_line_ind(out, depth, use_spaces, indent_w, tok);
            pos = end;
            continue;
        }
        Str name = fmt_markup_tag_name(tok);
        b32 self_close = (tok.len >= 2 && tok.data[tok.len - 2] == '/') || (is_html && fmt_is_html_void(name));

        if (is_html && !self_close && fmt_is_html_raw_tag(name)) {
            isize close_s = src.len, close_e = src.len;
            for (isize scan = end; scan < src.len; ++scan) {
                if (src.data[scan] == '<' && fmt_markup_match_close(src, scan, name, 1, &close_e)) {
                    close_s = scan;
                    break;
                }
            }
            fmt_buf_line3_ind(out, depth, use_spaces, indent_w, tok,
                              str_slice(src, end, close_s), str_slice(src, close_s, close_e));
            pos = close_e;
            continue;
        }
        if (!self_close) {
            isize next_lt = end;
            b32 has_nl = 0;
            while (next_lt < src.len && src.data[next_lt] != '<') {
                if (src.data[next_lt] == '\n') has_nl = 1;
                next_lt++;
            }
            Str inner = str_trim(str_slice(src, end, next_lt));
            isize close_e = 0;
            if (!has_nl && inner.len <= FMT_INLINE_TEXT_MAX &&
                fmt_markup_match_close(src, next_lt, name, is_html, &close_e)) {
                fmt_buf_line3_ind(out, depth, use_spaces, indent_w, tok, inner, str_slice(src, next_lt, close_e));
                pos = close_e;
                continue;
            }
        }
        fmt_buf_line_ind(out, depth, use_spaces, indent_w, tok);
        if (!self_close && depth < FMT_MAX_INDENT_DEPTH) depth++;
        pos = end;
    }
    return !out->oom;
}

/* ---- 3. CSS Formatter ---- */

static b32 fmt_css_colon_is_decl(Str src, isize pos, i32 depth, isize *io_end, b32 *io_res) {
    if (depth <= 0 || (pos + 1 < src.len && src.data[pos + 1] == ':')) return 0;
    if (pos < *io_end) return *io_res;
    i32 paren = 0;
    u8 q = 0;
    b32 res = 0;
    isize p = pos + 1;
    for (; p < src.len; ++p) {
        u8 c = src.data[p];
        if (q != 0) {
            if (c == '\\' && p + 1 < src.len) p++;
            else if (c == q) q = 0;
        } else if (c == '"' || c == '\'') q = c;
        else if (c == '/' && p + 1 < src.len && src.data[p + 1] == '*') p = fmt_scan_c_comment(src, p) - 1;
        else if (c == '(') paren++;
        else if (c == ')' && paren > 0) paren--;
        else if (paren == 0 && (c == ';' || c == '}' || c == '{')) {
            res = (c != '{') ? 1 : 0;
            break;
        }
    }
    *io_end = p;
    *io_res = res;
    return res;
}

static void fmt_css_prefix(FmtBuf *out, i32 depth, b32 use_spaces, i32 indent_w, b32 at_start, b32 need_sp) {
    if (at_start) fmt_buf_indent(out, depth, use_spaces, indent_w);
    else if (need_sp) fmt_buf_ch(out, ' ');
}
static isize fmt_skip_ws(Str src, isize pos) {
    while (pos < src.len && fmt_is_ws(src.data[pos])) pos++;
    return pos;
}
static isize fmt_scan_quoted(Str src, isize pos, b32 dbl_escape) {
    u8 q = src.data[pos++];
    while (pos < src.len) {
        if (!dbl_escape && src.data[pos] == '\\' && pos + 1 < src.len) pos += 2;
        else if (src.data[pos++] == q) {
            if (dbl_escape && pos < src.len && src.data[pos] == q) pos++;
            else break;
        }
    }
    return pos;
}
static void fmt_finish_open_line(FmtBuf *out, b32 at_start) {
    if (!at_start && out->len > 0) {
        fmt_buf_trim_line_sp(out);
        fmt_buf_ch(out, '\n');
    }
}
static b32 fmt_format_css(Str src, b32 use_spaces, i32 indent_w, FmtBuf *out) {
    i32 depth = 0, paren = 0;
    b32 at_start = 1, need_sp = 0, colon_res = 0;
    isize colon_end = 0;
    for (isize pos = 0; pos < src.len && !out->oom;) {
        u8 c = src.data[pos];
        if (fmt_is_ws(c)) {
            pos = fmt_skip_ws(src, pos);
            if (!at_start) need_sp = 1;
            continue;
        }
        if ((c == '/' && pos + 1 < src.len && src.data[pos + 1] == '*') || c == '"' || c == '\'') {
            isize end = (c == '/') ? fmt_scan_c_comment(src, pos) : fmt_scan_quoted(src, pos, 0);
            fmt_css_prefix(out, depth, use_spaces, indent_w, at_start, need_sp);
            fmt_buf_str(out, str_slice(src, pos, end));
            if (c == '/') fmt_buf_ch(out, '\n');
            at_start = (c == '/') ? 1 : 0;
            need_sp = 0;
            pos = end;
            continue;
        }
        if (c == '{') {
            fmt_buf_trim_line_sp(out);
            fmt_css_prefix(out, depth, use_spaces, indent_w, at_start, 1);
            fmt_buf_cstr(out, "{\n");
            if (depth < FMT_MAX_INDENT_DEPTH) depth++;
            at_start = 1;
            need_sp = 0;
            colon_end = 0;
        } else if (c == '}') {
            fmt_finish_open_line(out, at_start);
            if (depth > 0) depth--;
            fmt_buf_indent(out, depth, use_spaces, indent_w);
            fmt_buf_cstr(out, "}\n");
            at_start = 1;
            need_sp = 0;
            colon_end = 0;
        } else if (c == ';' && paren == 0) {
            fmt_buf_trim_line_sp(out);
            fmt_buf_cstr(out, ";\n");
            at_start = 1;
            need_sp = 0;
        } else if (c == ':' && paren == 0 && fmt_css_colon_is_decl(src, pos, depth, &colon_end, &colon_res)) {
            fmt_buf_trim_line_sp(out);
            fmt_buf_cstr(out, ": ");
            at_start = 0;
            need_sp = 0;
            pos = fmt_skip_ws(src, pos + 1);
            continue;
        } else {
            fmt_css_prefix(out, depth, use_spaces, indent_w, at_start, need_sp && c != ',' && c != ')');
            if (c == '(') paren++;
            else if (c == ')' && paren > 0) paren--;
            fmt_buf_ch(out, c);
            at_start = 0;
            need_sp = (c == ',') ? 1 : 0;
        }
        pos++;
    }
    fmt_finish_open_line(out, at_start);
    return !out->oom;
}

/* ---- 4. SQL Formatter ---- */

static isize fmt_sql_peek_word(Str src, isize pos, Str *out_w) {
    pos = fmt_skip_ws(src, pos);
    isize s = pos;
    while (pos < src.len && (ascii_is_alnum(src.data[pos]) || src.data[pos] == '_')) pos++;
    *out_w = str_slice(src, s, pos);
    return pos;
}
static void fmt_buf_upper_str(FmtBuf *out, Str s) { for (isize i = 0; i < s.len; ++i) fmt_buf_ch(out, ascii_upper(s.data[i])); }
static b32 fmt_sql_is_clause_2(Str w1, Str w2) {
    static const struct { const char *a; const char *b; } kCl2[] = {
        { "LEFT", "JOIN" },   { "RIGHT", "JOIN" },  { "INNER", "JOIN" }, { "CROSS", "JOIN" },
        { "FULL", "JOIN" },   { "GROUP", "BY" },    { "ORDER", "BY" },   { "INSERT", "INTO" },
        { "DELETE", "FROM" }, { "CREATE", "TABLE" }, { "ALTER", "TABLE" }, { "DROP", "TABLE" }, { "UNION", "ALL" },
    };
    for (isize i = 0; i < countof(kCl2); ++i) {
        if (str_eq_nocase(w1, str_from_cstr(kCl2[i].a)) && str_eq_nocase(w2, str_from_cstr(kCl2[i].b))) return 1;
    }
    return 0;
}
static void fmt_sql_emit_clause(FmtBuf *out, const Str *words, i32 nw,
                                i32 paren, b32 *io_at_start, b32 *io_need_sp) {
    if (!*io_at_start && paren == 0) {
        fmt_buf_trim_line_sp(out);
        fmt_buf_ch(out, '\n');
    } else if (!*io_at_start && *io_need_sp) fmt_buf_ch(out, ' ');
    for (i32 i = 0; i < nw; ++i) {
        if (i > 0) fmt_buf_ch(out, ' ');
        fmt_buf_upper_str(out, words[i]);
    }
    *io_at_start = 0;
    *io_need_sp = 1;
}

static b32 fmt_format_sql(Str src, FmtBuf *out) {
    static const char *const kCl1[] = {
        "SELECT", "FROM", "WHERE", "JOIN", "HAVING", "LIMIT",
        "OFFSET", "VALUES", "UPDATE", "SET", "UNION", "RETURNING",
    };
    static const char *const kKw[] = {
        "AND", "OR", "ON", "AS", "IN", "IS", "NOT", "NULL", "ASC", "DESC", "DISTINCT",
        "CASE", "WHEN", "THEN", "ELSE", "END", "PRIMARY", "KEY", "FOREIGN", "REFERENCES",
        "DEFAULT", "UNIQUE", "INDEX", "INTO", "LIKE", "BETWEEN", "EXISTS", "ALL", "ANY",
        "BY", "OUTER", "TABLE",
    };
    b32 at_start = 1, need_sp = 0;
    i32 paren = 0;
    for (isize pos = 0; pos < src.len && !out->oom;) {
        u8 c = src.data[pos];
        if (fmt_is_ws(c)) {
            pos = fmt_skip_ws(src, pos);
            if (!at_start) need_sp = 1;
            continue;
        }
        if (c == '-' && pos + 1 < src.len && src.data[pos + 1] == '-') {
            isize s = pos;
            while (pos < src.len && src.data[pos] != '\n') pos++;
            if (!at_start && need_sp) fmt_buf_ch(out, ' ');
            fmt_buf_str(out, str_trim(str_slice(src, s, pos)));
            fmt_buf_ch(out, '\n');
            if (pos < src.len && src.data[pos] == '\n') pos++;
            at_start = 1;
            need_sp = 0;
            continue;
        }
        if ((c == '/' && pos + 1 < src.len && src.data[pos + 1] == '*') ||
            c == '\'' || c == '"' || c == '`') {
            isize end = (c == '/') ? fmt_scan_c_comment(src, pos) : fmt_scan_quoted(src, pos, 1);
            if (!at_start && need_sp) fmt_buf_ch(out, ' ');
            fmt_buf_str(out, str_slice(src, pos, end));
            at_start = 0;
            need_sp = (c == '/') ? 1 : 0;
            pos = end;
            continue;
        }
        if (ascii_is_alpha(c) || c == '_') {
            Str ws[FMT_SQL_MAX_WORDS] = {0};
            isize p1 = fmt_sql_peek_word(src, pos, &ws[0]);
            isize p2 = fmt_sql_peek_word(src, p1, &ws[1]);
            isize p3 = fmt_sql_peek_word(src, p2, &ws[2]);
            b32 is_cl3 = (ws[2].len > 0 && str_eq_nocase(ws[1], STR("OUTER")) &&
                          str_eq_nocase(ws[2], STR("JOIN")) &&
                          (str_eq_nocase(ws[0], STR("LEFT")) || str_eq_nocase(ws[0], STR("RIGHT")) ||
                           str_eq_nocase(ws[0], STR("FULL"))));
            if (is_cl3) {
                fmt_sql_emit_clause(out, ws, FMT_SQL_MAX_WORDS, paren, &at_start, &need_sp);
                pos = p3;
            } else if (ws[1].len > 0 && fmt_sql_is_clause_2(ws[0], ws[1])) {
                fmt_sql_emit_clause(out, ws, 2, paren, &at_start, &need_sp);
                pos = p2;
            } else if (fmt_str_in_list(ws[0], kCl1, countof(kCl1))) {
                fmt_sql_emit_clause(out, ws, 1, paren, &at_start, &need_sp);
                pos = p1;
            } else {
                if (!at_start && need_sp) fmt_buf_ch(out, ' ');
                if (fmt_str_in_list(ws[0], kKw, countof(kKw))) fmt_buf_upper_str(out, ws[0]);
                else fmt_buf_str(out, ws[0]);
                pos = p1;
                at_start = 0;
                need_sp = 0;
            }
            continue;
        }
        if (c == ';') {
            fmt_buf_trim_line_sp(out);
            fmt_buf_cstr(out, ";\n");
            at_start = 1;
            need_sp = 0;
        } else if (c == ',') {
            fmt_buf_trim_line_sp(out);
            fmt_buf_ch(out, ',');
            at_start = 0;
            need_sp = 1;
        } else {
            if (c == ')') {
                fmt_buf_trim_line_sp(out);
                if (paren > 0) paren--;
            } else {
                if (!at_start && need_sp && c != '.') fmt_buf_ch(out, ' ');
                if (c == '(') paren++;
            }
            fmt_buf_ch(out, c);
            at_start = 0;
            need_sp = 0;
        }
        pos++;
    }
    fmt_finish_open_line(out, at_start);
    return !out->oom;
}

/* ---- 5. CSV / TSV Formatter ---- */

typedef struct { Str text; b32 was_quoted; } FmtCsvCell;
typedef struct { i32 first_cell; i32 col_count; } FmtCsvRow;

static void fmt_csv_emit_cell(FmtBuf *out, Str text, u8 delim, b32 was_quoted) {
    if (!was_quoted) {
        while (text.len > 0 && (text.data[text.len - 1] == ' ' ||
                                (delim != '\t' && text.data[text.len - 1] == '\t'))) text.len--;
    }
    b32 need_q = (was_quoted && text.len > 0 && (text.data[0] == ' ' || text.data[text.len - 1] == ' ')) ? 1 : 0;
    for (isize i = 0; i < text.len && !need_q; ++i) {
        u8 c = text.data[i];
        if (c == delim || c == '"' || c == '\n' || c == '\r') need_q = 1;
    }
    if (!need_q) {
        fmt_buf_str(out, text);
        return;
    }
    fmt_buf_ch(out, '"');
    for (isize i = 0; i < text.len; ++i) {
        if (text.data[i] == '"') fmt_buf_ch(out, '"');
        fmt_buf_ch(out, text.data[i]);
    }
    fmt_buf_ch(out, '"');
}

static void *fmt_arr_ensure(void *ptr, i32 count, i32 *io_cap, i32 init_cap, usize elem_sz, b32 *io_oom) {
    if (count < *io_cap) return ptr;
    i32 ncap = (*io_cap > 0) ? (*io_cap * 2) : init_cap;
    void *np = os_mem_realloc(ptr, (usize)ncap * elem_sz);
    if (!np) return (*io_oom = 1, ptr);
    *io_cap = ncap;
    return np;
}
static Str fmt_csv_scan_cell(Str src, isize *io_pos, u8 delim, Arena *a, b32 *out_quoted, b32 *io_oom) {
    isize pos = *io_pos;
    *out_quoted = 0;
    if (pos >= src.len || src.data[pos] != '"') {
        isize s = pos;
        while (pos < src.len && src.data[pos] != delim && src.data[pos] != '\n' && src.data[pos] != '\r') pos++;
        *io_pos = pos;
        return str_slice(src, s, pos);
    }
    *out_quoted = 1;
    pos++;
    FmtBuf tmp = {0};
    while (pos < src.len && !tmp.oom) {
        if (src.data[pos] == '"') {
            pos++;
            if (pos < src.len && src.data[pos] == '"') {
                fmt_buf_ch(&tmp, '"');
                pos++;
            } else break;
        } else fmt_buf_ch(&tmp, src.data[pos++]);
    }
    while (pos < src.len && src.data[pos] != delim && src.data[pos] != '\n' && src.data[pos] != '\r') pos++;
    *io_pos = pos;
    Str res = STR_EMPTY;
    if (tmp.oom) *io_oom = 1;
    else if (tmp.len > 0) {
        u8 *cp = arena_push_raw(a, u8, tmp.len);
        mem_copy(cp, tmp.data, (usize)tmp.len);
        res = str_make(cp, tmp.len);
    }
    fmt_buf_free(&tmp);
    return res;
}

static b32 fmt_format_delim(Str src, u8 delim, FmtBuf *out) {
    FmtCsvRow *rows = 0;
    FmtCsvCell *cells = 0;
    i32 row_n = 0, row_cap = 0, cell_n = 0, cell_cap = 0, max_cols = 0;
    b32 oom = 0;
    ArenaTemp sc = scratch_begin(0, 0);

    for (isize pos = 0; pos < src.len && !oom;) {
        rows = (FmtCsvRow *)fmt_arr_ensure(rows, row_n, &row_cap, FMT_CSV_INIT_ROWS, sizeof(FmtCsvRow), &oom);
        if (oom) break;
        i32 first_c = cell_n, cols = 0;
        b32 has_data = 0;
        for (;;) {
            cells = (FmtCsvCell *)fmt_arr_ensure(cells, cell_n, &cell_cap, FMT_CSV_INIT_CELLS, sizeof(FmtCsvCell), &oom);
            if (oom) break;
            b32 quoted = 0;
            Str val = fmt_csv_scan_cell(src, &pos, delim, sc.arena, &quoted, &oom);
            if (val.len > 0) has_data = 1;
            if (cols < FMT_CSV_MAX_COLS) {
                cells[cell_n].text = val;
                cells[cell_n].was_quoted = quoted;
                cell_n++;
                cols++;
            }
            if (pos < src.len && src.data[pos] == delim) {
                pos++;
                continue;
            }
            if (pos < src.len && src.data[pos] == '\r') pos++;
            if (pos < src.len && src.data[pos] == '\n') pos++;
            break;
        }
        if (oom || (!has_data && cols <= 1 && pos >= src.len)) break;
        rows[row_n].first_cell = first_c;
        rows[row_n].col_count = cols;
        row_n++;
        if (cols > max_cols) max_cols = cols;
    }

    while (row_n > 0 && rows[row_n - 1].col_count == 1 &&
           cells[rows[row_n - 1].first_cell].text.len == 0) row_n--;

    for (i32 r = 0; r < row_n && !oom && !out->oom; ++r) {
        for (i32 c = 0; c < max_cols; ++c) {
            if (c > 0) fmt_buf_ch(out, delim);
            if (c < rows[r].col_count) {
                const FmtCsvCell *cl = &cells[rows[r].first_cell + c];
                fmt_csv_emit_cell(out, cl->text, delim, cl->was_quoted);
            }
        }
        fmt_buf_ch(out, '\n');
    }
    os_mem_free(rows);
    os_mem_free(cells);
    scratch_end(sc);
    return !oom && !out->oom;
}

/* ---- 6. Markdown Formatter ---- */

static b32 fmt_md_fence_check(Str line, b32 closing, u8 want_ch, i32 want_len, u8 *out_ch, i32 *out_len) {
    isize p = 0;
    while (p < line.len && p < FMT_MD_MAX_LEAD_SP && line.data[p] == ' ') p++;
    if (p >= line.len) return 0;
    u8 ch = line.data[p];
    if (closing ? (ch != want_ch) : (ch != '`' && ch != '~')) return 0;
    isize s = p;
    while (p < line.len && line.data[p] == ch) p++;
    i32 run = (i32)(p - s);
    if (run < (closing ? want_len : FMT_MD_FENCE_MIN)) return 0;
    if (closing) {
        while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
        return (p == line.len) ? 1 : 0;
    }
    if (out_ch) *out_ch = ch;
    if (out_len) *out_len = run;
    return 1;
}

static void fmt_md_flush_blanks(FmtBuf *out, b32 emitted, i32 *io_blank_run) {
    if (emitted && *io_blank_run > 0) {
        i32 n = (*io_blank_run >= FMT_MD_BLANK_COLLAPSE) ? 1 : *io_blank_run;
        for (i32 k = 0; k < n; ++k) fmt_buf_ch(out, '\n');
    }
    *io_blank_run = 0;
}

static b32 fmt_format_markdown(Str src, FmtBuf *out) {
    b32 in_fence = 0, emitted = 0;
    u8 fch = 0;
    i32 flen = 0, blank_run = 0;
    for (isize pos = 0; pos < src.len && !out->oom;) {
        Str line = fmt_next_line(src, &pos);
        if (in_fence) {
            fmt_buf_str(out, line);
            fmt_buf_ch(out, '\n');
            emitted = 1;
            if (fmt_md_fence_check(line, 1, fch, flen, 0, 0)) in_fence = 0;
            continue;
        }
        u8 nfch = 0;
        i32 nflen = 0;
        if (fmt_md_fence_check(line, 0, 0, 0, &nfch, &nflen)) {
            fmt_md_flush_blanks(out, emitted, &blank_run);
            fmt_buf_str(out, line);
            fmt_buf_ch(out, '\n');
            emitted = 1;
            in_fence = 1;
            fch = nfch;
            flen = nflen;
            continue;
        }
        if (str_trim(line).len == 0) {
            blank_run++;
            continue;
        }
        fmt_md_flush_blanks(out, emitted, &blank_run);

        isize lead_sp = 0;
        while (lead_sp < line.len && lead_sp < FMT_MD_MAX_LEAD_SP && line.data[lead_sp] == ' ') lead_sp++;
        isize hp = lead_sp;
        while (hp < line.len && line.data[hp] == '#') hp++;
        isize hcnt = hp - lead_sp;
        if (hcnt >= 1 && hcnt <= FMT_MD_MAX_HASHES && hp < line.len &&
            (line.data[hp] == ' ' || line.data[hp] == '\t' || hcnt >= 2)) {
            Str body = str_trim(str_slice(line, hp, line.len));
            for (isize k = 0; k < lead_sp; ++k) fmt_buf_ch(out, ' ');
            for (isize k = 0; k < hcnt; ++k) fmt_buf_ch(out, '#');
            if (body.len > 0) {
                fmt_buf_ch(out, ' ');
                fmt_buf_str(out, body);
            }
            fmt_buf_ch(out, '\n');
            emitted = 1;
            continue;
        }

        isize end = line.len, trail_sp = 0;
        b32 trail_tab = 0;
        while (end > 0 && (line.data[end - 1] == ' ' || line.data[end - 1] == '\t')) {
            if (line.data[end - 1] == '\t') trail_tab = 1;
            else trail_sp++;
            end--;
        }
        fmt_buf_str(out, str_slice(line, 0, end));
        if (!trail_tab && trail_sp >= FMT_MD_HARD_BREAK_SP) fmt_buf_cstr(out, "  ");
        fmt_buf_ch(out, '\n');
        emitted = 1;
    }
    return !out->oom;
}

/* ---- 7. Generic Code Whitespace Normalization & [format.<ext>] Pipe ---- */

static b32 fmt_format_trim_ws_eol(Str src, FmtBuf *out) {
    for (isize pos = 0; pos < src.len && !out->oom;) {
        Str line = fmt_next_line(src, &pos);
        while (line.len > 0 && (line.data[line.len - 1] == ' ' || line.data[line.len - 1] == '\t')) line.len--;
        fmt_buf_str(out, line);
        fmt_buf_ch(out, '\n');
    }
    return !out->oom;
}
static Str fmt_ext_from_tab(const NoteTab *tab) {
    if (tab && tab->path[0]) {
        Str p = str_from_cstr(tab->path);
        isize sep = IDX_NONE, dot = IDX_NONE;
        for (isize i = p.len - 1; i >= 0; --i) {
            if (p.data[i] == '/' || p.data[i] == '\\') {
                sep = i;
                break;
            }
            if (dot == IDX_NONE && p.data[i] == '.') dot = i;
        }
        if (dot > sep + 1 && dot + 1 < p.len) return str_slice(p, dot + 1, p.len);
    }
    static const struct { SynLang l; const char *e; } kMap[] = {
        { SYN_LANG_C, "c" },         { SYN_LANG_CPP, "cpp" },   { SYN_LANG_PYTHON, "py" },
        { SYN_LANG_RUST, "rs" },     { SYN_LANG_JS, "js" },     { SYN_LANG_SHELL, "sh" },
        { SYN_LANG_GO, "go" },       { SYN_LANG_JAVA, "java" }, { SYN_LANG_CSHARP, "cs" },
        { SYN_LANG_LUA, "lua" },     { SYN_LANG_ZIG, "zig" },   { SYN_LANG_ODIN, "odin" },
        { SYN_LANG_TOML, "toml" },   { SYN_LANG_INI, "ini" },   { SYN_LANG_GDSCRIPT, "gd" },
        { SYN_LANG_HASKELL, "hs" },
    };
    for (isize i = 0; tab && i < countof(kMap); ++i) if (kMap[i].l == tab->lang) return str_from_cstr(kMap[i].e);
    return STR_EMPTY;
}
static b32 fmt_find_external_cmd(const NoteApp *app, Str ext, char *out_cmd, isize cmd_cap) {
    if (!app || app->no_config || !app->config_dir[0] || ext.len <= 0 || !out_cmd || cmd_cap <= 0) return 0;
    out_cmd[0] = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *path = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_fmt(path, PATH_CAP, "%s%stasks.ini", app->config_dir,
             cstr_find_last_char(app->config_dir, '\\') ? "\\" : "/");
    u8 *data = 0;
    isize len = 0;
    b32 found = 0;
    if (os_fs_read_file(path, FMT_INI_MAX_BYTES, &data, &len) && data && len > 0) {
        char want[FMT_EXT_CAP];
        cstr_fmt(want, (isize)sizeof(want), "format.%.*s", (i32)ext.len, ext.cdata);
        Str want_s = str_from_cstr(want);
        b32 in_match = 0;
        for (Str rem = str_make(data, len); rem.len > 0;) {
            Cut lc = str_cut(rem, '\n');
            Str line = str_trim(lc.head);
            rem = lc.ok ? lc.tail : STR_EMPTY;
            if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
            if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
                in_match = str_eq_nocase(str_trim(str_slice(line, 1, line.len - 1)), want_s) ? 1 : 0;
                continue;
            }
            if (!in_match) continue;
            Cut kv = str_cut(line, '=');
            if (kv.ok && str_eq_nocase(str_trim(kv.head), STR("cmd"))) {
                cstr_copy(out_cmd, cmd_cap, str_trim(kv.tail));
                found = (out_cmd[0] != 0) ? 1 : 0;
                break;
            }
        }
    }
    os_mem_free(data);
    scratch_end(sc);
    return found;
}

/* ---- EOL Normalization & Public Entry Point ---- */

static b32 fmt_apply_eol(Str lf_src, NoteEol eol, FmtBuf *out) {
    if (eol == NOTE_EOL_LF) {
        fmt_buf_str(out, lf_src);
        return !out->oom;
    }
    for (isize i = 0; i < lf_src.len && !out->oom; ++i) {
        u8 c = lf_src.data[i];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < lf_src.len && lf_src.data[i + 1] == '\n') i++;
            if (eol == NOTE_EOL_CRLF) fmt_buf_cstr(out, "\r\n");
            else fmt_buf_ch(out, '\r');
        } else fmt_buf_ch(out, c);
    }
    return !out->oom;
}

b32 note_format_document(NoteApp *app, NoteTab *tab, f64 now_sec, b32 quiet) {
    if (!app || !tab || tab->is_diff) return 0;
    if (tab->doc.is_binary) return (!quiet ? note_app_set_status(app, "Cannot format a binary file") : (void)0, 0);
    if (tab->doc.total_bytes <= 0) return (!quiet ? note_app_set_status(app, "Document is empty") : (void)0, 1);
    if (tab->doc.total_bytes > (i64)FMT_MAX_BYTES) return (!quiet ? note_app_set_status(app, "File is too large to format (4 MB limit)") : (void)0, 0);

    isize orig_len = (isize)tab->doc.total_bytes;
    u8 *orig = (u8 *)os_mem_alloc((usize)orig_len);
    if (!orig || doc_read_bytes(&tab->doc, 0, orig, (i64)orig_len) != (i64)orig_len) {
        os_mem_free(orig);
        if (!quiet) note_app_set_status(app, "Not enough memory to format document");
        return 0;
    }
    Str src = str_make(orig, orig_len);
    b32 use_spaces = note_tab_effective_use_spaces(app, tab);
    i32 indent_w = note_tab_effective_tab_width(app, tab);

    FmtBuf lf_out = {0};
    b32 ok = 1;
    i64 err_line = 1;
    if (tab->lang == SYN_LANG_JSON) {
        ok = fmt_format_json(src, use_spaces, indent_w, &lf_out, &err_line);
        if (!ok && !quiet) note_app_set_status_fmt(app, "Could not format JSON: invalid syntax near line %lld", err_line);
    } else if (tab->lang == SYN_LANG_XML || tab->lang == SYN_LANG_HTML) {
        ok = fmt_format_markup(src, tab->lang == SYN_LANG_HTML, use_spaces, indent_w, &lf_out);
    } else if (tab->lang == SYN_LANG_CSS) {
        ok = fmt_format_css(src, use_spaces, indent_w, &lf_out);
    } else if (tab->lang == SYN_LANG_SQL) {
        ok = fmt_format_sql(src, &lf_out);
    } else if (tab->lang == SYN_LANG_CSV || tab->lang == SYN_LANG_TSV) {
        ok = fmt_format_delim(src, (tab->lang == SYN_LANG_TSV) ? '\t' : ',', &lf_out);
    } else if (tab->lang == SYN_LANG_MARKDOWN) {
        ok = fmt_format_markdown(src, &lf_out);
    } else {
        ArenaTemp sc = scratch_begin(0, 0);
        char *ext_cmd = arena_push_raw(sc.arena, char, FMT_CMD_CAP);
        if (fmt_find_external_cmd(app, fmt_ext_from_tab(tab), ext_cmd, FMT_CMD_CAP)) {
            Str piped = STR_EMPTY;
            char *err = arena_push_raw(sc.arena, char, ERR_CAP);
            err[0] = 0;
            ok = note_tasks_external_pipe(app, str_from_cstr(ext_cmd), src, sc.arena, &piped, err, ERR_CAP);
            if (ok) fmt_buf_str(&lf_out, piped);
            else if (!quiet) note_app_set_status_fmt(app, "External formatter failed%s%s", err[0] ? ": " : "", err[0] ? err : "");
        } else {
            ok = fmt_format_trim_ws_eol(src, &lf_out);
        }
        scratch_end(sc);
    }

    FmtBuf final_out = {0};
    if (ok && !lf_out.oom) ok = fmt_apply_eol(str_make(lf_out.data, lf_out.len), tab->doc.eol, &final_out);
    fmt_buf_free(&lf_out);
    if (!ok || final_out.oom) {
        fmt_buf_free(&final_out);
        os_mem_free(orig);
        return 0;
    }
    if (final_out.len == orig_len && (orig_len == 0 || mem_eq(final_out.data, orig, (usize)orig_len))) {
        if (!quiet) note_app_set_status(app, "Already formatted");
        fmt_buf_free(&final_out);
        os_mem_free(orig);
        return 1;
    }
    os_mem_free(orig);
    i64 prev_cur = tab->doc.cursor;
    doc_select_all(&tab->doc);
    b32 applied = doc_insert_text(&tab->doc, str_make(final_out.data, final_out.len), now_sec, 0);
    fmt_buf_free(&final_out);
    if (!applied) return 0;
    doc_move_cursor(&tab->doc, i64_clamp(0, prev_cur, tab->doc.total_bytes), 0);
    tab->max_scroll_valid = 0;
    if (tab->is_scratch && tab->scratch_dirty_since == 0.0) tab->scratch_dirty_since = now_sec;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    if (!quiet) note_app_set_status(app, "Document formatted");
    return 1;
}
