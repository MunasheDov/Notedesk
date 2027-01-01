/*
 * Core Module: Power-of-Ten Bounded Syntax Tokenizer & Heuristic Language Detector.
 * Pure C11, zero libc, zero OS headers, zero recursion, fixed loop bounds on all paths.
 */

#include "app/note_syntax_tables.h"
#define NOTE_SYN_TOKENIZE_HELPERS
#include "app/note_syn_state.h"
#undef NOTE_SYN_TOKENIZE_HELPERS

enum {
    SYN_MIN_TRIPLE_LEN      = 3,
    SYN_MIN_LUA_BLK_LEN     = 4,
    SYN_MIN_HTML_CMT_LEN    = 4,
    SYN_MIN_HTML_END_LEN    = 3,
    SYN_HEX_COLOR_MIN       = 3,
    SYN_HEX_COLOR_MAX       = 8,
    SYN_SHEBANG_MAX_LINE    = 128,
    SYN_DETECT_MAX_LINES    = 128,
    SYN_DETECT_MIN_BYTES    = 4,
    SYN_ODIN_PROC_LEN       = 4,
};

enum {
    SYNF_ODIN_DIRECTIVE   = 1u << 21, /* Odin #ident directives & @(attrs) */
    SYNF_COLON_DECL_IDENT = 1u << 22, /* Odin ident :: proc, nested block cmt, raw `...` */
    SYNF_ODIN_FLAGS       = SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
                            SYNF_STR_BACKTICK | SYNF_PREPROC_AT | SYNF_FUNC_CALL |
                            SYNF_ODIN_DIRECTIVE | SYNF_COLON_DECL_IDENT,
};

/* ---- Safe Byte & Bounded Keyword Lookup Helpers ---- */

static b32 syn_is_ident_start(u8 c) {
    return ascii_is_alpha(c) || c == '_';
}

static b32 syn_is_ident_char(u8 c, SynFlags flags) {
    if (ascii_is_alnum(c) || c == '_') return 1;
    if ((flags & SYNF_IDENT_DASH) && c == '-') return 1;
    return 0;
}

static b32 syn_is_word_boundary(const u8 *d, i32 len, i32 s, i32 e) {
    if (s > 0 && (ascii_is_alnum(d[s - 1]) || d[s - 1] == '_')) return 0;
    if (e < len && (ascii_is_alnum(d[e]) || d[e] == '_')) return 0;
    return 1;
}

static i32 syn_cmp_word(const u8 *w, i32 wlen, const char *lit, b32 nocase) {
    i32 lim = i32_min(wlen, SYN_MAX_IDENT_LEN);
    for (i32 k = 0; k < lim; ++k) {
        u8 b = (u8)lit[k];
        if (b == 0u) return 1;
        u8 a = nocase ? ascii_lower(w[k]) : w[k];
        if (a != b) return (i32)a - (i32)b;
    }
    return (lit[lim] == 0) ? 0 : -1;
}

static b32 syn_wlist_contains(SynWordList wl, const u8 *w, i32 wlen, b32 nocase) {
    if (!wl.items || wl.count <= 0 || wlen <= 0 || wlen > SYN_MAX_IDENT_LEN) return 0;
    i32 lo = 0;
    i32 hi = wl.count;
    for (i32 step = 0; step < SYN_MAX_KW_STEPS && lo < hi; ++step) {
        i32 mid = lo + (hi - lo) / 2;
        i32 cmp = syn_cmp_word(w, wlen, wl.items[mid], nocase);
        if (cmp == 0) return 1;
        if (cmp < 0) hi = mid;
        else lo = mid + 1;
    }
    return 0;
}

static b32 syn_list_is_sorted(SynWordList wl) {
    for (i32 i = 1; i < wl.count; ++i) {
        if (cstr_cmp(wl.items[i - 1], wl.items[i]) >= 0) return 0;
    }
    return 1;
}

static b32 syn_v2_verify_tables_sorted(void);
static Str syn_v2_lang_label(SynLang lang);
static const SynLangSpec *syn_v2_lang_spec(SynLang lang);
static i32 syn_v2_tokenize(const u8 *d, i32 len, SynLang lang, NoteSynState init_state, SynSpan *out, i32 cap);
static b32 syn_v2_detect_basename(Str base, SynLang *out);
static b32 syn_v2_lookup_ext(Str key, SynLang *out);
static b32 syn_v2_lookup_tag(Str key, SynLang *out);
static Str syn_v2_comment_prefix(SynLang lang);

b32 syn_verify_tables_sorted(void) {
    for (i32 li = 0; li < SYN_LANG_COUNT; ++li) {
        if (!syn_list_is_sorted(kSynLangSpecs[li].keywords)) return 0;
        if (!syn_list_is_sorted(kSynLangSpecs[li].types)) return 0;
    }
    for (isize i = 1; i < (isize)countof(kDetectWords); ++i) {
        if (cstr_cmp(kDetectWords[i - 1].word, kDetectWords[i].word) >= 0) return 0;
    }
    return syn_v2_verify_tables_sorted();
}

Str syn_lang_label(SynLang lang) {
    if (lang == SYN_LANG_MARKDOWN) return STR("Markdown");
    if (lang == SYN_LANG_ORG) return STR("Org");
    if (lang == SYN_LANG_ASCIIDOC) return STR("AsciiDoc");
    if (lang == SYN_LANG_RST) return STR("reStructuredText");
    if (lang == SYN_LANG_LATEX) return STR("LaTeX");
    Str v2 = syn_v2_lang_label(lang);
    if (v2.len > 0) return v2;
    if (lang >= SYN_LANG_COUNT) lang = SYN_LANG_PLAIN;
    return str_from_cstr(kSynLangSpecs[lang].label);
}

static void syn_push_span(SynSpan *out, i32 *out_n, i32 max_spans, i32 s, i32 e, SynTokKind kind, i32 len) {
    if (!out || !out_n || *out_n >= max_spans || kind == SYN_PLAIN) return;
    if (s < 0 || e <= s || e > len) return;
    if (*out_n > 0 && s < out[*out_n - 1].end) return;
    out[*out_n].start = s;
    out[*out_n].end = e;
    out[*out_n].kind = kind;
    (*out_n)++;
}

/* ---- Bounded Sub-Scanners (Power-of-Ten Rule 2: explicit step caps) ---- */

static i32 syn_scan_to_eol(const u8 *d, i32 len, i32 start) {
    i32 i = start;
    for (i32 s = 0; s < len && i < len && d[i] != '\n'; ++s) i++;
    return i;
}

static void syn_next_line(const u8 *d, i32 len, i32 *io_pos, i32 *out_ls, i32 *out_le) {
    i32 ls = *io_pos;
    i32 le = syn_scan_to_eol(d, len, ls);
    *io_pos = (le < len) ? (le + 1) : len;
    while (le > ls && d[le - 1] == '\r') le--;
    *out_ls = ls;
    *out_le = le;
}

static i32 syn_scan_quoted(const u8 *d, i32 len, i32 start, u8 quote, b32 multiline, b32 allow_esc) {
    i32 i = start + 1;
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (allow_esc && c == '\\' && i + 1 < len) {
            i += 2;
            continue;
        }
        if (c == quote) return i + 1;
        if (!multiline && c == '\n') return i;
        i++;
    }
    return i;
}

static i32 syn_scan_number(const u8 *d, i32 len, i32 start, b32 is_odin) {
    i32 i = start;
    if (d[i] == '0' && i + 1 < len) {
        u8 nx = ascii_lower(d[i + 1]);
        if (nx == 'x' || nx == 'b' || nx == 'o' || (is_odin && (nx == 'h' || nx == 'd' || nx == 'z'))) {
            i += 2;
        }
    }
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (c == '.') {
            if (i + 1 < len && d[i + 1] == '.') break;
            i++;
        } else if (ascii_is_xdigit(c) || c == '_') {
            i++;
        } else if ((c == 'e' || c == 'E' || c == 'p' || c == 'P') && i > start) {
            i++;
            if (i < len && (d[i] == '+' || d[i] == '-')) i++;
        } else if (c == 'u' || c == 'U' || c == 'l' || c == 'L' || c == 'f' || c == 'F' ||
                   c == 'i' || c == 'z' || c == 'h' || (is_odin && (c == 'j' || c == 'k'))) {
            i++;
        } else {
            break;
        }
    }
    return i;
}

static i32 syn_odin_scan_attr_parens(const u8 *d, i32 len, i32 start) {
    i32 p = start + 2;
    i32 depth = 1;
    for (i32 s = 0; s < len && p < len && depth > 0; ++s) {
        u8 c = d[p];
        if (c == '"' || c == '\'') p = syn_scan_quoted(d, len, p, c, 0, 1);
        else if (c == '(') {
            depth++;
            p++;
        } else if (c == ')') {
            depth--;
            p++;
        } else if (c == '\n') break;
        else p++;
    }
    return p;
}

static b32 syn_odin_is_proc_decl(const u8 *d, i32 len, i32 p) {
    if (p + 1 >= len || d[p] != ':' || d[p + 1] != ':') return 0;
    p += 2;
    while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
    if (p < len && d[p] == '#') {
        p++;
        for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < len && (ascii_is_alnum(d[p]) || d[p] == '_'); ++s) p++;
        while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
    }
    return p + SYN_ODIN_PROC_LEN <= len &&
           syn_cmp_word(d + p, SYN_ODIN_PROC_LEN, "proc", 0) == 0 &&
           syn_is_word_boundary(d, len, p, p + SYN_ODIN_PROC_LEN);
}

/* ---- Dedicated Bounded Scanners for Diff, HTML, INI ---- */

static i32 syn_tokenize_diff(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 eol = syn_scan_to_eol(d, len, i);
        if (eol > i) {
            Str line = str_make(d + i, eol - i);
            SynTokKind kind = SYN_PLAIN;
            if (str_starts_with(line, STR("diff ")) || str_starts_with(line, STR("index ")) ||
                str_starts_with(line, STR("--- ")) || str_starts_with(line, STR("+++ "))) {
                kind = SYN_FUNC;
            } else if (str_starts_with(line, STR("@@"))) kind = SYN_PREPROC;
            else if (d[i] == '+') kind = SYN_STRING;
            else if (d[i] == '-') kind = SYN_NUMBER;
            syn_push_span(out, &out_n, max_spans, i, eol, kind, len);
        }
        i = (eol < len) ? (eol + 1) : len;
    }
    return out_n;
}

static i32 syn_tokenize_ini(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 eol = syn_scan_to_eol(d, len, i);
        i32 p = i;
        while (p < eol && (d[p] == ' ' || d[p] == '\t')) p++;
        if (p < eol) {
            if (d[p] == '#' || d[p] == ';') {
                syn_push_span(out, &out_n, max_spans, p, eol, SYN_COMMENT, len);
            } else if (d[p] == '[') {
                syn_push_span(out, &out_n, max_spans, p, eol, SYN_PREPROC, len);
            } else {
                i32 eq = p;
                while (eq < eol && d[eq] != '=' && d[eq] != ':') eq++;
                if (eq > p && eq < eol) {
                    i32 kend = eq;
                    while (kend > p && (d[kend - 1] == ' ' || d[kend - 1] == '\t')) kend--;
                    syn_push_span(out, &out_n, max_spans, p, kend, SYN_KEYWORD, len);
                    i32 v = eq + 1;
                    while (v < eol && (d[v] == ' ' || d[v] == '\t')) v++;
                    if (v < eol) {
                        SynTokKind vk = (d[v] == '"' || d[v] == '\'') ? SYN_STRING
                                      : (ascii_is_digit(d[v]) ? SYN_NUMBER : SYN_PLAIN);
                        syn_push_span(out, &out_n, max_spans, v, eol, vk, len);
                    }
                }
            }
        }
        i = (eol < len) ? (eol + 1) : len;
    }
    return out_n;
}

static i32 syn_tokenize_html(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        if (d[i] == '<') {
            if (i + SYN_MIN_HTML_CMT_LEN <= len &&
                d[i + 1] == '!' && d[i + 2] == '-' && d[i + SYN_MIN_TRIPLE_LEN] == '-') {
                i32 c0 = i;
                i = syn_scan_delim3(d, len, i + SYN_MIN_HTML_CMT_LEN, '-', '-', '>');
                syn_push_span(out, &out_n, max_spans, c0, i, SYN_COMMENT, len);
            } else {
                i32 t0 = i;
                i++;
                if (i < len && (d[i] == '/' || d[i] == '!')) i++;
                i32 n0 = i;
                for (i32 s = 0; s < len && i < len && (ascii_is_alnum(d[i]) || d[i] == '-' || d[i] == ':'); ++s) i++;
                syn_push_span(out, &out_n, max_spans, t0, i, (n0 > t0 + 1 && d[t0 + 1] == '!') ? SYN_PREPROC : SYN_KEYWORD, len);
                for (i32 s = 0; s < len && i < len && d[i] != '>' && out_n < max_spans; ++s) {
                    if (d[i] == '"' || d[i] == '\'') {
                        i32 s0 = i;
                        i = syn_scan_quoted(d, len, i, d[i], 0, 1);
                        syn_push_span(out, &out_n, max_spans, s0, i, SYN_STRING, len);
                    } else if (syn_is_ident_start(d[i])) {
                        i32 a0 = i;
                        for (i32 k = 0; k < len && i < len && (ascii_is_alnum(d[i]) || d[i] == '-' || d[i] == '_' || d[i] == ':'); ++k) i++;
                        syn_push_span(out, &out_n, max_spans, a0, i, SYN_TYPE, len);
                    } else {
                        i++;
                    }
                }
                if (i < len && d[i] == '/' && i + 1 < len && d[i + 1] == '>') {
                    syn_push_span(out, &out_n, max_spans, i, i + 2, SYN_KEYWORD, len);
                    i += 2;
                } else if (i < len && d[i] == '>') {
                    syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_KEYWORD, len);
                    i++;
                }
            }
        } else {
            i++;
        }
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}

/* ---- Main Table-Driven Bounded Lexer ---- */

static b32 syn_try_comment(const u8 *d, i32 len, SynFlags flags, i32 *io_i, SynSpan *out, i32 *out_n, i32 max_spans) {
    i32 i = *io_i;
    u8 c = d[i];
    i32 e = IDX_NONE;
    if ((flags & SYNF_CMT_SLASH) && c == '/' && i + 1 < len && d[i + 1] == '/') {
        e = syn_scan_to_eol(d, len, i + 2);
    } else if ((flags & SYNF_CMT_BLOCK) && c == '/' && i + 1 < len && d[i + 1] == '*') {
        e = (flags & (SYNF_RUST_LIFETIME | SYNF_COLON_DECL_IDENT))
                ? syn_scan_nested_block(d, len, i + 2, '/', '*', '*', '/', 1)
                : syn_scan_delim2(d, len, i + 2, '*', '/');
    } else if ((flags & SYNF_CMT_HASH) && c == '#') {
        e = syn_scan_to_eol(d, len, i + 1);
    } else if ((flags & SYNF_CMT_LUA_BLOCK) && c == '-' && i + SYN_MIN_LUA_BLK_LEN <= len &&
               d[i + 1] == '-' && d[i + 2] == '[' && d[i + SYN_MIN_TRIPLE_LEN] == '[') {
        e = syn_scan_delim2(d, len, i + SYN_MIN_LUA_BLK_LEN, ']', ']');
    } else if ((flags & SYNF_CMT_DASH) && c == '-' && i + 1 < len && d[i + 1] == '-') {
        e = syn_scan_to_eol(d, len, i + 2);
    } else if ((flags & SYNF_CMT_HS_BLOCK) && c == '{' && i + 1 < len && d[i + 1] == '-') {
        e = syn_scan_nested_block(d, len, i + 2, '{', '-', '-', '}', 1);
    } else if ((flags & SYNF_CMT_SEMI) && c == ';') {
        e = syn_scan_to_eol(d, len, i + 1);
    }
    if (e < 0) return 0;
    syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
    *io_i = e;
    return 1;
}

static b32 syn_try_preproc(const u8 *d, i32 len, SynFlags flags, b32 at_line_start,
                           i32 *io_i, SynSpan *out, i32 *out_n, i32 max_spans) {
    i32 i = *io_i, p = IDX_NONE;
    u8 c = d[i];
    SynTokKind kind = SYN_PREPROC;
    if ((flags & SYNF_ODIN_DIRECTIVE) && c == '#' && i + 1 < len && syn_is_ident_start(d[i + 1])) {
        p = i + 1;
        for (i32 s = 0; s < len && p < len && syn_is_ident_char(d[p], 0u); ++s) p++;
    } else if ((flags & SYNF_ODIN_DIRECTIVE) && c == '@' && i + 1 < len && d[i + 1] == '(') {
        p = syn_odin_scan_attr_parens(d, len, i);
    } else if ((flags & SYNF_PREPROC_HASH) && c == '#') {
        if ((flags & SYNF_RUST_LIFETIME) && i + 1 < len &&
            (d[i + 1] == '[' || (d[i + 1] == '!' && i + 2 < len && d[i + 2] == '['))) {
            p = (d[i + 1] == '!') ? (i + SYN_MIN_TRIPLE_LEN) : (i + 2);
            i32 depth = 1;
            for (i32 s = 0; s < len && p < len && depth > 0; ++s) {
                if (d[p] == '[') depth++;
                else if (d[p] == ']') depth--;
                else if (d[p] == '\n') break;
                p++;
            }
        } else if (at_line_start) {
            p = i + 1;
            while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
            i32 w0 = p;
            for (i32 s = 0; s < len && p < len && syn_is_ident_char(d[p], 0u); ++s) p++;
            syn_push_span(out, out_n, max_spans, i, p, SYN_PREPROC, len);
            if (syn_cmp_word(d + w0, p - w0, "include", 0) == 0) {
                while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
                if (p < len && d[p] == '<') {
                    i32 a0 = p++;
                    for (i32 s = 0; s < len && p < len && d[p] != '>' && d[p] != '\n'; ++s) p++;
                    if (p < len && d[p] == '>') p++;
                    syn_push_span(out, out_n, max_spans, a0, p, SYN_STRING, len);
                }
            }
            *io_i = p;
            return 1;
        }
    } else if ((flags & SYNF_PREPROC_AT) && c == '@' && i + 1 < len && syn_is_ident_start(d[i + 1])) {
        p = i + 1;
        for (i32 s = 0; s < len && p < len && syn_is_ident_char(d[p], flags); ++s) p++;
    } else if ((flags & SYNF_SHELL_VARS) && c == '$' && i + 1 < len) {
        kind = SYN_TYPE;
        if (d[i + 1] == '{') {
            p = i + 2;
            for (i32 s = 0; s < len && p < len && d[p] != '}' && d[p] != '\n'; ++s) p++;
            if (p < len && d[p] == '}') p++;
        } else if (syn_is_ident_start(d[i + 1]) || ascii_is_digit(d[i + 1]) ||
                   d[i + 1] == '?' || d[i + 1] == '@' || d[i + 1] == '#') {
            p = i + 2;
            for (i32 s = 0; s < len && p < len && (ascii_is_alnum(d[p]) || d[p] == '_'); ++s) p++;
        }
    } else if ((flags & SYNF_HASH_HEX) && c == '#' && i + SYN_HEX_COLOR_MIN < len && ascii_is_xdigit(d[i + 1])) {
        kind = SYN_NUMBER;
        p = i + 1;
        for (i32 s = 0; s < SYN_HEX_COLOR_MAX && p < len && ascii_is_xdigit(d[p]); ++s) p++;
    }
    if (p < 0) return 0;
    syn_push_span(out, out_n, max_spans, i, p, kind, len);
    *io_i = p;
    return 1;
}

static b32 syn_try_string(const u8 *d, i32 len, SynFlags flags, i32 *io_i, SynSpan *out, i32 *out_n, i32 max_spans) {
    i32 i = *io_i, e = IDX_NONE;
    u8 c = d[i];
    SynTokKind kind = SYN_STRING;
    if ((flags & SYNF_STR_TRIPLE) && (c == '"' || c == '\'') &&
        i + 2 < len && d[i + 1] == c && d[i + 2] == c) {
        e = syn_scan_triple_end(d, len, i + SYN_MIN_TRIPLE_LEN, c, 1, 0);
    } else if ((flags & SYNF_STR_DOUBLE) && c == '"') {
        e = syn_scan_quoted(d, len, i, '"', 0, 1);
        if (flags & SYNF_JSON_KEYS) {
            i32 p = e;
            while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
            if (p < len && d[p] == ':') kind = SYN_FUNC;
        }
    } else if ((flags & SYNF_STR_SINGLE) && c == '\'') {
        if (flags & SYNF_RUST_LIFETIME) {
            i32 ce = syn_scan_rust_char_lit(d, len, i);
            if (ce > i) e = ce;
            else if (i + 1 < len && syn_is_ident_start(d[i + 1])) {
                kind = SYN_PREPROC;
                e = i + 1;
                for (i32 s = 0; s < len && e < len && syn_is_ident_char(d[e], 0u); ++s) e++;
            }
        } else {
            e = syn_scan_quoted(d, len, i, '\'', 0, 1);
        }
    } else if ((flags & SYNF_STR_BACKTICK) && c == '`') {
        e = syn_scan_quoted(d, len, i, '`', 1, (flags & SYNF_COLON_DECL_IDENT) == 0u);
    }
    if (e < 0) return 0;
    syn_push_span(out, out_n, max_spans, i, e, kind, len);
    *io_i = e;
    return 1;
}

#include "app/note_md_syn.h"

static i32 syn_tokenize_toml(const u8 *d, i32 len, SynSpan *out, i32 max_spans);
static i32 syn_tokenize_delim_table(const u8 *d, i32 len, u8 delim, SynSpan *out, i32 max_spans);
static i32 syn_tokenize_extra_markup(const u8 *d, i32 len, SynLang lang, SynSpan *out, i32 max_spans);

static i32 syn_tokenize_latex(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    static const char *const kTexFuncs[] = {
        "chapter", "part", "section", "subsection", "subsubsection", "title",
    };
    SynWordList fn_wl = { kTexFuncs, (i32)countof(kTexFuncs) };
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        u8 c = d[i];
        if (c == '%') {
            i32 e = syn_scan_to_eol(d, len, i + 1);
            syn_push_span(out, &out_n, max_spans, i, e, SYN_COMMENT, len);
            i = e;
        } else if (c == '\\') {
            i32 w0 = i + 1;
            if (w0 < len && ascii_is_alpha(d[w0])) {
                i32 p = w0;
                for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < len && ascii_is_alpha(d[p]); ++s) p++;
                SynTokKind k = syn_wlist_contains(fn_wl, d + w0, p - w0, 0) ? SYN_FUNC : SYN_KEYWORD;
                if (p < len && d[p] == '*') p++;
                syn_push_span(out, &out_n, max_spans, i, p, k, len);
                i = p;
            } else {
                i = (w0 < len) ? (w0 + 1) : len;
            }
        } else if (c == '$') {
            b32 dbl = (i + 1 < len && d[i + 1] == '$') ? 1 : 0;
            i32 p = i + (dbl ? 2 : 1);
            while (p < len && d[p] != '\n') {
                if (d[p] == '\\' && p + 1 < len) {
                    p += 2;
                    continue;
                }
                if (d[p] == '$') {
                    p += (dbl && p + 1 < len && d[p + 1] == '$') ? 2 : 1;
                    break;
                }
                p++;
            }
            syn_push_span(out, &out_n, max_spans, i, p, SYN_STRING, len);
            i = p;
        } else if (c == '{' || c == '}' || c == '[' || c == ']') {
            syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
            i++;
        } else {
            i++;
        }
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}

i32 syn_tokenize_ex(Str src, SynLang lang, NoteSynState init_state, SynSpan *out_spans, i32 max_spans) {
    if (!src.data || src.len <= 0 || !out_spans || max_spans <= 0) return 0;
    if (lang == SYN_LANG_PLAIN || lang >= SYN_LANG_COUNT) return 0;
    i32 len = (src.len > SYN_MAX_INPUT_BYTES) ? SYN_MAX_INPUT_BYTES : (i32)src.len;
    i32 cap = i32_min(max_spans, SYN_MAX_SPANS);
    const u8 *d = src.data;
    if (lang == SYN_LANG_MARKDOWN) return syn_tokenize_markdown(src, 0, SYN_LANG_PLAIN, 0, 0, out_spans, cap);
    if (lang == SYN_LANG_DIFF) return syn_tokenize_diff(d, len, out_spans, cap);
    if (lang == SYN_LANG_INI)  return syn_tokenize_ini(d, len, out_spans, cap);
    if (lang == SYN_LANG_CSV)  return syn_tokenize_delim_table(d, len, ',', out_spans, cap);
    if (lang == SYN_LANG_TSV)  return syn_tokenize_delim_table(d, len, '\t', out_spans, cap);
    if (lang == SYN_LANG_LATEX) return syn_tokenize_latex(d, len, out_spans, cap);
    if (lang >= SYN_LANG_ORG && lang <= SYN_LANG_RST) {
        return syn_tokenize_extra_markup(d, len, lang, out_spans, cap);
    }
    i32 v2_n = syn_v2_tokenize(d, len, lang, init_state, out_spans, cap);
    if (v2_n >= 0) return v2_n;
    i32 out_n = 0;
    i32 i = 0;
    if (init_state.mode != SYN_ST_NONE) {
        SynTokKind ik = SYN_COMMENT;
        i = syn_scan_init_state(d, len, lang, init_state, &ik);
        syn_push_span(out_spans, &out_n, cap, 0, i, ik, len);
        if (i >= len || out_n >= cap) return out_n;
    }
    if (lang == SYN_LANG_HTML || lang == SYN_LANG_TOML) {
        i32 rem_n = (lang == SYN_LANG_HTML)
                        ? syn_tokenize_html(d + i, len - i, out_spans + out_n, cap - out_n)
                        : syn_tokenize_toml(d + i, len - i, out_spans + out_n, cap - out_n);
        syn_shift_spans(out_spans + out_n, rem_n, i);
        return out_n + rem_n;
    }
    const SynLangSpec *v2_spec = syn_v2_lang_spec(lang);
    const SynLangSpec *spec = v2_spec ? v2_spec : &kSynLangSpecs[lang];
    SynFlags flags = (lang == SYN_LANG_ODIN) ? (SynFlags)SYNF_ODIN_FLAGS : spec->flags;
    b32 nocase = (flags & SYNF_NOCASE_KW) != 0u;
    b32 at_line_start = (i == 0) ? 1 : 0;

    for (i32 iter = 0; iter < len && i < len && out_n < cap; ++iter) {
        i32 prev_i = i;
        u8 c = d[i];

        if (c == '\n') {
            at_line_start = 1;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }

        if (syn_try_comment(d, len, flags, &i, out_spans, &out_n, cap)) {
            at_line_start = 0;
        } else if (syn_try_preproc(d, len, flags, at_line_start, &i, out_spans, &out_n, cap)) {
            at_line_start = 0;
        } else if ((flags & SYNF_STR_PREFIX) &&
                   (c == 'f' || c == 'r' || c == 'b' || c == 'u' || c == 'L' || c == 'F' || c == 'R' || c == '$' || c == '@') &&
                   i + 1 < len && (d[i + 1] == '"' || d[i + 1] == '\'')) {
            i32 s0 = i;
            i++;
            i32 se = i;
            if (syn_try_string(d, len, flags, &se, out_spans, &out_n, cap)) {
                if (out_n > 0 && out_spans[out_n - 1].start == i) out_spans[out_n - 1].start = s0;
                i = se;
            }
            at_line_start = 0;
        } else if (syn_try_string(d, len, flags, &i, out_spans, &out_n, cap)) {
            at_line_start = 0;
        } else if (ascii_is_digit(c)) {
            i32 n0 = i;
            i = syn_scan_number(d, len, i, (flags & SYNF_COLON_DECL_IDENT) != 0u);
            syn_push_span(out_spans, &out_n, cap, n0, i, SYN_NUMBER, len);
            at_line_start = 0;
        } else if (syn_is_ident_start(c)) {
            i32 w0 = i;
            for (i32 s = 0; s < len && i < len && syn_is_ident_char(d[i], flags); ++s) i++;
            i32 wlen = i - w0;
            SynTokKind kind = SYN_PLAIN;
            if (syn_wlist_contains(spec->keywords, d + w0, wlen, nocase)) {
                kind = SYN_KEYWORD;
            } else if (syn_wlist_contains(spec->types, d + w0, wlen, nocase)) {
                kind = SYN_TYPE;
            } else if ((flags & SYNF_FUNC_CALL) != 0u) {
                i32 p = i;
                while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
                if (p < len && (d[p] == '(' || ((flags & SYNF_RUST_LIFETIME) && d[p] == '!'))) {
                    kind = SYN_FUNC;
                } else if ((flags & SYNF_COLON_DECL_IDENT) && syn_odin_is_proc_decl(d, len, p)) {
                    kind = SYN_FUNC;
                }
            }
            syn_push_span(out_spans, &out_n, cap, w0, i, kind, len);
            at_line_start = 0;
        } else {
            i++;
            at_line_start = 0;
        }

        if (i <= prev_i) i = prev_i + 1;
    }
    return out_n;
}

i32 syn_tokenize(Str src, SynLang lang, SynSpan *out_spans, i32 max_spans) {
    return syn_tokenize_ex(src, lang, (NoteSynState){ SYN_ST_NONE, 0u }, out_spans, max_spans);
}

SynSpan *syn_tokenize_arena(Arena *a, Str src, SynLang lang, i32 *out_count) {
    if (out_count) *out_count = 0;
    if (!a || !src.data || src.len <= 0 || lang == SYN_LANG_PLAIN || lang >= SYN_LANG_COUNT) return 0;
    i32 cap = i32_min(SYN_MAX_SPANS, (i32)isize_min(src.len, (isize)SYN_MAX_INPUT_BYTES));
    if (cap <= 0) return 0;
    ArenaTemp scratch = scratch_begin(&a, 1);
    SynSpan *tmp = arena_push_raw(scratch.arena, SynSpan, cap);
    i32 n = syn_tokenize(src, lang, tmp, cap);
    SynSpan *res = 0;
    if (n > 0) {
        res = arena_push_raw(a, SynSpan, n);
        mem_copy(res, tmp, (usize)n * sizeof(SynSpan));
        if (out_count) *out_count = n;
    }
    scratch_end(scratch);
    return res;
}

#include "app/note_syntax_ext.h"
#include "app/note_syntax_langs.h"
#include "app/note_syntax_v2.h"
#include "app/note_log_table.h"

static SynLang syn_detect_shebang(const u8 *d, i32 len) {
    if (len < SYN_DETECT_MIN_BYTES || d[0] != '#' || d[1] != '!') return SYN_LANG_PLAIN;
    i32 eol = syn_scan_to_eol(d, i32_min(len, SYN_SHEBANG_MAX_LINE), 2);
    Str line = str_make(d, eol);
    if (str_contains_nocase(line, STR("python"))) return SYN_LANG_PYTHON;
    if (str_contains_nocase(line, STR("bash")) || str_contains_nocase(line, STR("/sh")) ||
        str_contains_nocase(line, STR("zsh")) || str_contains_nocase(line, STR("dash"))) {
        return SYN_LANG_SHELL;
    }
    if (str_contains_nocase(line, STR("node")) || str_contains_nocase(line, STR("deno"))) return SYN_LANG_JS;
    if (str_contains_nocase(line, STR("lua"))) return SYN_LANG_LUA;
    return SYN_LANG_SHELL;
}

static b32 syn_looks_like_diff(const u8 *d, i32 len) {
    Str head = str_make(d, i32_min(len, SYN_SHEBANG_MAX_LINE));
    if (str_starts_with(head, STR("diff --git "))) return 1;
    b32 has_minus = 0;
    b32 has_plus = 0;
    b32 has_hunk = 0;
    i32 pos = 0;
    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 ls = 0, le = 0;
        syn_next_line(d, len, &pos, &ls, &le);
        Str rem = str_make(d + ls, le - ls);
        if (str_starts_with(rem, STR("--- "))) has_minus = 1;
        else if (str_starts_with(rem, STR("+++ "))) has_plus = 1;
        else if (str_starts_with(rem, STR("@@ -"))) has_hunk = 1;
    }
    return has_hunk && (has_minus || has_plus);
}

static b32 syn_looks_like_json(const u8 *d, i32 len) {
    i32 i = 0;
    while (i < len && ascii_is_space(d[i])) i++;
    if (i >= len || (d[i] != '{' && d[i] != '[')) return 0;
    i32 j = len - 1;
    while (j > i && ascii_is_space(d[j])) j--;
    if ((d[i] == '{' && d[j] != '}') || (d[i] == '[' && d[j] != ']')) return 0;
    i32 key_colons = 0;
    b32 in_str = 0;
    for (i32 k = i; k <= j; ++k) {
        u8 c = d[k];
        if (in_str) {
            if (c == '\\' && k + 1 <= j) {
                k++;
                continue;
            }
            if (c == '"') {
                in_str = 0;
                i32 p = syn_skip_hws(d, j + 1, k + 1);
                if (p <= j && d[p] == ':') key_colons++;
            }
        } else {
            if (c == '"') in_str = 1;
            else if (c == ';' || c == '=') return 0;
        }
    }
    return key_colons >= 1;
}

static b32 syn_looks_like_ini(const u8 *d, i32 len) {
    i32 sections = 0, kv_lines = 0, other_lines = 0, pos = 0;
    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 ls = 0, end = 0;
        syn_next_line(d, len, &pos, &ls, &end);
        i32 start = syn_skip_hws(d, end, ls);
        while (end > start && (d[end - 1] == ' ' || d[end - 1] == '\t')) end--;
        if (start >= end || d[start] == '#' || d[start] == ';') continue;
        if (d[start] == '[' && d[end - 1] == ']' && end - start >= SYN_MIN_TRIPLE_LEN) {
            sections++;
        } else if (syn_is_ident_start(d[start])) {
            i32 eq = start;
            while (eq < end && (ascii_is_alnum(d[eq]) || d[eq] == '_' || d[eq] == '-' || d[eq] == '.')) eq++;
            eq = syn_skip_hws(d, end, eq);
            if (eq < end && d[eq] == '=' && (eq + 1 >= end || d[eq + 1] != '=') &&
                d[end - 1] != ';' && d[end - 1] != '{') kv_lines++;
            else other_lines++;
        } else {
            other_lines++;
        }
    }
    if (sections >= 1 && kv_lines >= 1) return 1;
    return kv_lines >= SYN_DET_INI_MIN_KV_NOSEC && other_lines == 0;
}

enum {
    SYN_PR_STRUCT = 1u << 0,
    SYN_PR_CI     = 1u << 1,
    SYN_PR_WB     = 1u << 2,
};

typedef struct {
    const char *lit;
    SynLang     lang;
    u8          weight;
    u8          flags;
    u32         seen_bit;
} SynPunctRule;

#define SYN_PR(lit, lang, wt, fl, bit) { (lit), (lang), (u8)(wt), (u8)(fl), (u32)(bit) }

static const SynPunctRule kSynPunctRules[] = {
    SYN_PR("#include",        SYN_LANG_C,       SYN_W_DECISIVE, SYN_PR_STRUCT,            SYN_PB_C_INCLUDE),
    SYN_PR("#define |#ifdef |#ifndef |#pragma ", SYN_LANG_C, SYN_W_HIGH, SYN_PR_STRUCT,   SYN_PB_C_PREPROC),
    SYN_PR("#[derive",        SYN_LANG_RUST,    SYN_W_DECISIVE, SYN_PR_STRUCT,            0),
    SYN_PR("#partial|#bounds_check|#no_bounds_check|#packed|#raw_union|#soa|#force_inline|#config|#load",
                              SYN_LANG_ODIN,    SYN_W_STRONG,   SYN_PR_STRUCT | SYN_PR_WB, 0),
    SYN_PR("*const",          SYN_LANG_C,       SYN_W_STRONG,   SYN_PR_STRUCT,            0),
    SYN_PR("<!doctype|<html", SYN_LANG_HTML, SYN_W_DECISIVE, SYN_PR_STRUCT | SYN_PR_CI, 0),
    SYN_PR("<?xml",           SYN_LANG_XML,  SYN_W_DECISIVE, SYN_PR_STRUCT | SYN_PR_CI, 0),
    SYN_PR("[gd_scene ",      SYN_LANG_TSCN, SYN_W_DECISIVE, SYN_PR_STRUCT,            0),
    SYN_PR("<body|</body>|</html>|<head|<div|</div>|<span|<script|<table|<form",
                              SYN_LANG_HTML,    SYN_W_STRONG,   SYN_PR_STRUCT | SYN_PR_CI, 0),
    SYN_PR("<!--",            SYN_LANG_HTML,    SYN_W_HIGH,     SYN_PR_STRUCT,            0),
    SYN_PR("<-",              SYN_LANG_HASKELL, SYN_W_MED,      0,                        SYN_PB_HS_ARROW),
    SYN_PR("@media|@keyframes", SYN_LANG_CSS,   SYN_W_DECISIVE, SYN_PR_STRUCT,            0),
    SYN_PR("@import(",        SYN_LANG_ZIG,     SYN_W_DECISIVE + SYN_W_STRONG, SYN_PR_STRUCT, 0),
    SYN_PR("@Override",       SYN_LANG_JAVA,    SYN_W_STRONG,   SYN_PR_STRUCT,            0),
    SYN_PR("(defun |(define |(lambda |(setq ", SYN_LANG_LISP, SYN_W_DECISIVE, SYN_PR_STRUCT, 0),
    SYN_PR("(let |(cond ",    SYN_LANG_LISP,    SYN_W_STRONG,   SYN_PR_STRUCT,            0),
    SYN_PR("===",             SYN_LANG_JS,      SYN_W_STRONG,   SYN_PR_STRUCT,            SYN_PB_JS_STRICT_EQ),
    SYN_PR("!==",             SYN_LANG_JS,      SYN_W_STRONG,   SYN_PR_STRUCT,            SYN_PB_JS_STRICT_EQ),
    SYN_PR(":=",              SYN_LANG_GO,      SYN_W_HIGH,     SYN_PR_STRUCT,            SYN_PB_GO_DECL),
    SYN_PR("--[[",            SYN_LANG_LUA,     SYN_W_DECISIVE, SYN_PR_STRUCT,            0),
    SYN_PR("~=",              SYN_LANG_LUA,     SYN_W_HIGH,     SYN_PR_STRUCT,            SYN_PB_LUA_NEQ),
    SYN_PR("&str",            SYN_LANG_RUST,    SYN_W_STRONG,   SYN_PR_STRUCT,            SYN_PB_RUST_STR),
    SYN_PR("$(",              SYN_LANG_SHELL,   SYN_W_MED,      SYN_PR_STRUCT,            SYN_PB_SH_SUB),
    SYN_PR("${",              SYN_LANG_SHELL,   SYN_W_LOW,      0,                        SYN_PB_SH_VAR),
    SYN_PR(".globl|.global",  SYN_LANG_ASM,     SYN_W_DECISIVE, SYN_PR_STRUCT | SYN_PR_CI, 0),
    SYN_PR("..<",             SYN_LANG_ODIN,    SYN_W_MED,      SYN_PR_STRUCT,            SYN_PB_ODIN_RANGE),
};

#undef SYN_PR

static void syn_score_punct(const u8 *d, i32 len, i32 i,
                            i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT], u32 *punct_seen) {
    u8 c = d[i];
    for (isize r = 0; r < (isize)countof(kSynPunctRules); ++r) {
        const SynPunctRule *pr = &kSynPunctRules[r];
        if ((u8)pr->lit[0] != c) continue;
        if (!syn_starts_any(d, len, i, pr->lit, (pr->flags & SYN_PR_CI) != 0u, (pr->flags & SYN_PR_WB) != 0u)) {
            continue;
        }
        if (pr->seen_bit == 0u || !(*punct_seen & pr->seen_bit)) {
            *punct_seen |= pr->seen_bit;
            if (pr->flags & SYN_PR_STRUCT) syn_add_struct(scores, structural, pr->lang, pr->weight);
            else scores[pr->lang] += pr->weight;
        }
        return;
    }
    if (c == '=' && SYN_AT(d, len, i, "=>") && !(*punct_seen & SYN_PB_JS_ARROW)) {
        i32 after = syn_skip_hws(d, len, i + 2);
        i32 before = i - 1;
        while (before >= 0 && (d[before] == ' ' || d[before] == '\t')) before--;
        if ((before >= 0 && d[before] == ')') || (after < len && d[after] == '{')) {
            *punct_seen |= SYN_PB_JS_ARROW;
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
        }
    } else if (c == ':') {
        if (SYN_AT(d, len, i, "::")) {
            static const char *const kOdinDecl[] = { "bit_field", "bit_set", "distinct", "enum", "struct", "union" };
            i32 p = syn_skip_hws(d, len, i + 2);
            if (p < len && d[p] == '#') p = syn_skip_hws(d, len, syn_scan_ident(d, len, p + 1));
            if (p < len && syn_is_ident_start(d[p])) {
                i32 pe = syn_scan_ident(d, len, p);
                if (syn_cmp_word(d + p, pe - p, "proc", 0) == 0) {
                    syn_add_struct(scores, structural, SYN_LANG_ODIN, SYN_W_DECISIVE * 2);
                } else if (SYN_IN_LIST(kOdinDecl, d + p, pe - p, 0)) {
                    syn_add_struct(scores, structural, SYN_LANG_ODIN, SYN_W_DECISIVE);
                }
            }
        } else {
            i32 t0 = syn_skip_hws(d, len, i + 1);
            i32 t1 = 0;
            u8 ac = syn_next_ident_ch(d, len, t0, &t1, 0);
            if (t1 > t0 && syn_is_ts_prim_type(d + t0, t1 - t0) &&
                (ac == ';' || ac == ',' || ac == ')' || ac == '}' ||
                 ac == '|' || ac == '&' || ac == '[' || ac == '=')) {
                syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
            }
        }
    } else if (c == '-' && SYN_AT(d, len, i, "->") && !(*punct_seen & SYN_PB_C_ARROW) &&
               i > 0 && (ascii_is_alnum(d[i - 1]) || d[i - 1] == '_' || d[i - 1] == ')' || d[i - 1] == ']') &&
               i + 2 < len && syn_is_ident_start(d[i + 2])) {
        *punct_seen |= SYN_PB_C_ARROW;
        syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_MED);
    }
}

#undef SYN_AT
#undef SYN_AT_CI
#undef SYN_IN_LIST

SynLang syn_detect_lang(Str src) {
    if (!src.data || src.len < SYN_DETECT_MIN_BYTES) return SYN_LANG_PLAIN;
    i32 len = (src.len > SYN_MAX_DETECT_BYTES) ? SYN_MAX_DETECT_BYTES : (i32)src.len;
    const u8 *d = src.data;

    SynLang sb = syn_detect_shebang(d, len);
    if (sb != SYN_LANG_PLAIN) return sb;
    if (syn_looks_like_diff(d, len)) return SYN_LANG_DIFF;
    if (syn_looks_like_json(d, len)) return SYN_LANG_JSON;

    SynProseStats prose;
    i32 md_score = 0;
    syn_analyze_prose_and_md(d, len, &prose, &md_score);

    i32 scores[SYN_LANG_COUNT];
    u8 structural[SYN_LANG_COUNT];
    u8 seen_word[countof(kDetectWords)];
    mem_zero(scores, sizeof(scores));
    mem_zero(structural, sizeof(structural));
    mem_zero(seen_word, sizeof(seen_word));

    u32 punct_seen = 0u;
    b32 in_str = 0, in_fence = 0, at_line_start = 1, at_stmt_start = 1;
    u8 fence_ch = 0;
    i32 fence_len = 0, i = 0;

    for (i32 iter = 0; iter < len && i < len; ++iter) {
        i32 prev_i = i;
        u8 c = d[i];

        if (at_line_start && !in_str) {
            i32 le = syn_scan_to_eol(d, len, i);
            i32 ce = (le > i && d[le - 1] == '\r') ? (le - 1) : le;
            u8 fch = 0;
            i32 flen = 0;
            if (syn_is_md_fence_line(d, i, ce, &fch, &flen)) {
                if (!in_fence) {
                    in_fence = 1;
                    fence_ch = fch;
                    fence_len = flen;
                } else if (fch == fence_ch && flen >= fence_len) {
                    in_fence = 0;
                }
                i = (le < len) ? (le + 1) : len;
                at_line_start = at_stmt_start = 1;
                continue;
            }
            if (in_fence) {
                i = (le < len) ? (le + 1) : len;
                at_line_start = at_stmt_start = 1;
                continue;
            }
        }

        if (in_str) {
            if (c == '\\' && i + 1 < len) {
                i += 2;
                continue;
            }
            if (c == '"') in_str = 0;
            else if (c == '\n') {
                in_str = 0;
                at_line_start = at_stmt_start = 1;
            }
            i++;
            continue;
        }
        if (c == '\n') {
            at_line_start = at_stmt_start = 1;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        if (c == '"') {
            in_str = 1;
            at_line_start = at_stmt_start = 0;
            i++;
            continue;
        }
        if (c == '/' && i + 1 < len && ((d[i + 1] == '/' && (i == 0 || d[i - 1] != ':')) || d[i + 1] == '*')) {
            b32 is_line_cmt = (d[i + 1] == '/');
            u32 bit = is_line_cmt ? SYN_PB_CMT_SLASH : SYN_PB_CMT_BLOCK;
            if (!(punct_seen & bit)) {
                punct_seen |= bit;
                scores[SYN_LANG_C] += SYN_W_TINY;
                scores[SYN_LANG_CPP] += SYN_W_TINY;
                scores[SYN_LANG_RUST] += SYN_W_TINY;
                scores[SYN_LANG_JS] += SYN_W_TINY;
                scores[SYN_LANG_GO] += SYN_W_TINY;
                scores[SYN_LANG_ODIN] += SYN_W_TINY;
            }
            i = is_line_cmt ? syn_scan_to_eol(d, len, i + 2) : syn_scan_delim2(d, len, i + 2, '*', '/');
            at_line_start = at_stmt_start = 0;
            continue;
        }

        if (syn_is_ident_start(c)) {
            i32 w0 = i;
            for (i32 s = 0; s < len && i < len && (ascii_is_alnum(d[i]) || d[i] == '_'); ++s) i++;
            i32 wlen = i - w0;
            if (!prose.is_prose_heavy && !syn_is_ambiguous_detect_word(d + w0, wlen)) {
                i32 wi = syn_lookup_detect_word(d + w0, wlen);
                if (wi >= 0 && !seen_word[wi]) {
                    scores[kDetectWords[wi].lang] += (i32)kDetectWords[wi].weight;
                    seen_word[wi] = 1;
                }
            }
            syn_score_word_ctx(d, len, w0, i, at_line_start, at_stmt_start, scores, structural);
            at_line_start = at_stmt_start = 0;
        } else {
            syn_score_punct(d, len, i, scores, structural, &punct_seen);
            at_line_start = 0;
            at_stmt_start = (c == ';' || c == '(') ? 1 : 0;
            i++;
        }
        if (i <= prev_i) i = prev_i + 1;
    }

    if (syn_looks_like_ini(d, len) || syn_looks_like_yaml(d, len)) {
        syn_add_struct(scores, structural, SYN_LANG_INI, SYN_W_STRONG);
    }
    syn_score_toml(d, len, scores, structural);
    if (scores[SYN_LANG_CPP] >= SYN_W_STRONG && scores[SYN_LANG_C] > 0) {
        scores[SYN_LANG_CPP] += scores[SYN_LANG_C];
        if (structural[SYN_LANG_C]) structural[SYN_LANG_CPP] = 1;
    }
    scores[SYN_LANG_MARKDOWN] = md_score;

    SynLang best = SYN_LANG_PLAIN;
    i32 best_score = SYN_DETECT_MIN_SCORE - 1;
    for (i32 li = 1; li < SYN_LANG_COUNT; ++li) {
        i32 sc = scores[li];
        if (li != SYN_LANG_MARKDOWN) {
            if (prose.is_prose_heavy) {
                if (!structural[li] || sc < SYN_DET_PROSE_CODE_MIN) continue;
            } else if (prose.is_prose_like) {
                if (!structural[li] || sc < SYN_DET_PROSE_LIKE_MIN) continue;
            }
        }
        if (sc > best_score) {
            best_score = sc;
            best = (SynLang)li;
        }
    }
    if (best == SYN_LANG_PLAIN) best = syn_detect_table_lang(d, len);
    return best;
}
