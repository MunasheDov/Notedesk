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
    SYN_RUST_CHAR_MAX_SCAN  = 8,
    SYN_HEX_COLOR_MIN       = 3,
    SYN_HEX_COLOR_MAX       = 8,
    SYN_SHEBANG_MAX_LINE    = 128,
    SYN_DETECT_MAX_LINES    = 128,
    SYN_DETECT_MIN_BYTES    = 4,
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

b32 syn_verify_tables_sorted(void) {
    for (i32 li = 0; li < SYN_LANG_COUNT; ++li) {
        if (!syn_list_is_sorted(kSynLangSpecs[li].keywords)) return 0;
        if (!syn_list_is_sorted(kSynLangSpecs[li].types)) return 0;
    }
    for (isize i = 1; i < (isize)countof(kDetectWords); ++i) {
        if (cstr_cmp(kDetectWords[i - 1].word, kDetectWords[i].word) >= 0) return 0;
    }
    return 1;
}

Str syn_lang_label(SynLang lang) {
    if (lang == SYN_LANG_MARKDOWN) return STR("Markdown");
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

static i32 syn_scan_block_comment(const u8 *d, i32 len, i32 start, u8 end0, u8 end1) {
    i32 i = start;
    for (i32 s = 0; s < len && i < len; ++s) {
        if (d[i] == end0 && i + 1 < len && d[i + 1] == end1) return i + 2;
        i++;
    }
    return len;
}

static i32 syn_scan_quoted(const u8 *d, i32 len, i32 start, u8 quote, b32 multiline) {
    i32 i = start + 1;
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (c == '\\' && i + 1 < len) {
            i += 2;
            continue;
        }
        if (c == quote) return i + 1;
        if (!multiline && c == '\n') return i;
        i++;
    }
    return i;
}

static i32 syn_scan_triple_quoted(const u8 *d, i32 len, i32 start, u8 quote) {
    i32 i = start + SYN_MIN_TRIPLE_LEN;
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (c == '\\' && i + 1 < len) {
            i += 2;
            continue;
        }
        if (c == quote && i + 2 < len && d[i + 1] == quote && d[i + 2] == quote) {
            return i + SYN_MIN_TRIPLE_LEN;
        }
        i++;
    }
    return len;
}

static i32 syn_scan_number(const u8 *d, i32 len, i32 start) {
    i32 i = start;
    if (d[i] == '0' && i + 1 < len &&
        (d[i + 1] == 'x' || d[i + 1] == 'X' || d[i + 1] == 'b' || d[i + 1] == 'B' ||
         d[i + 1] == 'o' || d[i + 1] == 'O')) {
        i += 2;
    }
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (ascii_is_xdigit(c) || c == '_' || c == '.') {
            i++;
        } else if ((c == 'e' || c == 'E' || c == 'p' || c == 'P') && i > start) {
            i++;
            if (i < len && (d[i] == '+' || d[i] == '-')) i++;
        } else if (c == 'u' || c == 'U' || c == 'l' || c == 'L' || c == 'f' || c == 'F' ||
                   c == 'i' || c == 'z' || c == 'h') {
            i++;
        } else {
            break;
        }
    }
    return i;
}

static b32 syn_is_rust_char_lit(const u8 *d, i32 len, i32 start, i32 *out_end) {
    if (start + 2 >= len) return 0;
    if (d[start + 1] == '\\') {
        i32 lim = i32_min(len, start + SYN_RUST_CHAR_MAX_SCAN);
        for (i32 k = start + 2; k < lim; ++k) {
            if (d[k] == '\n') return 0;
            if (d[k] == '\'') {
                *out_end = k + 1;
                return 1;
            }
        }
        return 0;
    }
    if (d[start + 1] != '\'' && d[start + 1] != '\n' && d[start + 2] == '\'') {
        *out_end = start + SYN_MIN_TRIPLE_LEN;
        return 1;
    }
    return 0;
}

/* ---- Dedicated Bounded Scanners for Diff, HTML, INI ---- */

static i32 syn_tokenize_diff(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        i32 eol = syn_scan_to_eol(d, len, i);
        if (eol > i) {
            Str line = str_make(d + i, eol - i);
            SynTokKind kind = SYN_PLAIN;
            if (str_starts_with(line, STR("diff ")) || str_starts_with(line, STR("index ")) ||
                str_starts_with(line, STR("--- ")) || str_starts_with(line, STR("+++ "))) {
                kind = SYN_FUNC;
            } else if (str_starts_with(line, STR("@@"))) {
                kind = SYN_PREPROC;
            } else if (d[i] == '+') {
                kind = SYN_STRING;
            } else if (d[i] == '-') {
                kind = SYN_NUMBER;
            }
            syn_push_span(out, &out_n, max_spans, i, eol, kind, len);
        }
        i = (eol < len) ? (eol + 1) : len;
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}

static i32 syn_tokenize_ini(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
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
        if (i <= prev) i = prev + 1;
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
                i += SYN_MIN_HTML_CMT_LEN;
                for (i32 s = 0; s < len && i < len; ++s) {
                    if (i + SYN_MIN_HTML_END_LEN <= len && d[i] == '-' && d[i + 1] == '-' && d[i + 2] == '>') {
                        i += SYN_MIN_HTML_END_LEN;
                        break;
                    }
                    i++;
                }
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
                        i = syn_scan_quoted(d, len, i, d[i], 0);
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
    if ((flags & SYNF_CMT_SLASH) && c == '/' && i + 1 < len && d[i + 1] == '/') {
        i32 e = syn_scan_to_eol(d, len, i + 2);
        syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_CMT_BLOCK) && c == '/' && i + 1 < len && d[i + 1] == '*') {
        i32 e = (flags & SYNF_RUST_LIFETIME)
                    ? syn_scan_nested_block(d, len, i + 2, '/', '*', '*', '/', 1)
                    : syn_scan_block_comment(d, len, i + 2, '*', '/');
        syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_CMT_HASH) && c == '#') {
        i32 e = syn_scan_to_eol(d, len, i + 1);
        syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_CMT_LUA_BLOCK) && c == '-' && i + SYN_MIN_LUA_BLK_LEN <= len &&
        d[i + 1] == '-' && d[i + 2] == '[' && d[i + SYN_MIN_TRIPLE_LEN] == '[') {
        i32 e = syn_scan_block_comment(d, len, i + SYN_MIN_LUA_BLK_LEN, ']', ']');
        syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_CMT_DASH) && c == '-' && i + 1 < len && d[i + 1] == '-') {
        i32 e = syn_scan_to_eol(d, len, i + 2);
        syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_CMT_HS_BLOCK) && c == '{' && i + 1 < len && d[i + 1] == '-') {
        i32 e = syn_scan_nested_block(d, len, i + 2, '{', '-', '-', '}', 1);
        syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_CMT_SEMI) && c == ';') {
        i32 e = syn_scan_to_eol(d, len, i + 1);
        syn_push_span(out, out_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    return 0;
}

static b32 syn_try_preproc(const u8 *d, i32 len, SynFlags flags, b32 at_line_start,
                           i32 *io_i, SynSpan *out, i32 *out_n, i32 max_spans) {
    i32 i = *io_i;
    u8 c = d[i];
    if ((flags & SYNF_PREPROC_HASH) && c == '#') {
        if ((flags & SYNF_RUST_LIFETIME) && i + 1 < len && (d[i + 1] == '[' || (d[i + 1] == '!' && i + 2 < len && d[i + 2] == '['))) {
            i32 e = (d[i + 1] == '!') ? (i + SYN_MIN_TRIPLE_LEN) : (i + 2);
            i32 depth = 1;
            for (i32 s = 0; s < len && e < len && depth > 0; ++s) {
                if (d[e] == '[') depth++;
                else if (d[e] == ']') depth--;
                else if (d[e] == '\n') break;
                e++;
            }
            syn_push_span(out, out_n, max_spans, i, e, SYN_PREPROC, len);
            *io_i = e;
            return 1;
        }
        if (at_line_start) {
            i32 p = i + 1;
            while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
            i32 w0 = p;
            for (i32 s = 0; s < len && p < len && syn_is_ident_char(d[p], 0u); ++s) p++;
            syn_push_span(out, out_n, max_spans, i, p, SYN_PREPROC, len);
            if (syn_cmp_word(d + w0, p - w0, "include", 0) == 0) {
                while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
                if (p < len && d[p] == '<') {
                    i32 a0 = p;
                    p++;
                    for (i32 s = 0; s < len && p < len && d[p] != '>' && d[p] != '\n'; ++s) p++;
                    if (p < len && d[p] == '>') p++;
                    syn_push_span(out, out_n, max_spans, a0, p, SYN_STRING, len);
                }
            }
            *io_i = p;
            return 1;
        }
    }
    if ((flags & SYNF_PREPROC_AT) && c == '@' && i + 1 < len && syn_is_ident_start(d[i + 1])) {
        i32 p = i + 1;
        for (i32 s = 0; s < len && p < len && syn_is_ident_char(d[p], flags); ++s) p++;
        syn_push_span(out, out_n, max_spans, i, p, SYN_PREPROC, len);
        *io_i = p;
        return 1;
    }
    if ((flags & SYNF_SHELL_VARS) && c == '$' && i + 1 < len) {
        i32 p = i + 1;
        if (d[p] == '{') {
            p++;
            for (i32 s = 0; s < len && p < len && d[p] != '}' && d[p] != '\n'; ++s) p++;
            if (p < len && d[p] == '}') p++;
            syn_push_span(out, out_n, max_spans, i, p, SYN_TYPE, len);
            *io_i = p;
            return 1;
        }
        if (syn_is_ident_start(d[p]) || ascii_is_digit(d[p]) || d[p] == '?' || d[p] == '@' || d[p] == '#') {
            p++;
            for (i32 s = 0; s < len && p < len && (ascii_is_alnum(d[p]) || d[p] == '_'); ++s) p++;
            syn_push_span(out, out_n, max_spans, i, p, SYN_TYPE, len);
            *io_i = p;
            return 1;
        }
    }
    if ((flags & SYNF_HASH_HEX) && c == '#' && i + SYN_HEX_COLOR_MIN < len && ascii_is_xdigit(d[i + 1])) {
        i32 p = i + 1;
        for (i32 s = 0; s < SYN_HEX_COLOR_MAX && p < len && ascii_is_xdigit(d[p]); ++s) p++;
        syn_push_span(out, out_n, max_spans, i, p, SYN_NUMBER, len);
        *io_i = p;
        return 1;
    }
    return 0;
}

static b32 syn_try_string(const u8 *d, i32 len, SynFlags flags, i32 *io_i, SynSpan *out, i32 *out_n, i32 max_spans) {
    i32 i = *io_i;
    u8 c = d[i];
    if ((flags & SYNF_STR_TRIPLE) && (c == '"' || c == '\'') &&
        i + 2 < len && d[i + 1] == c && d[i + 2] == c) {
        i32 e = syn_scan_triple_quoted(d, len, i, c);
        syn_push_span(out, out_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_STR_DOUBLE) && c == '"') {
        i32 e = syn_scan_quoted(d, len, i, '"', 0);
        SynTokKind kind = SYN_STRING;
        if (flags & SYNF_JSON_KEYS) {
            i32 p = e;
            while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
            if (p < len && d[p] == ':') kind = SYN_FUNC;
        }
        syn_push_span(out, out_n, max_spans, i, e, kind, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_STR_SINGLE) && c == '\'') {
        if (flags & SYNF_RUST_LIFETIME) {
            i32 ce = 0;
            if (syn_is_rust_char_lit(d, len, i, &ce)) {
                syn_push_span(out, out_n, max_spans, i, ce, SYN_STRING, len);
                *io_i = ce;
                return 1;
            }
            if (i + 1 < len && syn_is_ident_start(d[i + 1])) {
                i32 p = i + 1;
                for (i32 s = 0; s < len && p < len && syn_is_ident_char(d[p], 0u); ++s) p++;
                syn_push_span(out, out_n, max_spans, i, p, SYN_PREPROC, len);
                *io_i = p;
                return 1;
            }
            return 0;
        }
        i32 e = syn_scan_quoted(d, len, i, '\'', 0);
        syn_push_span(out, out_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if ((flags & SYNF_STR_BACKTICK) && c == '`') {
        i32 e = syn_scan_quoted(d, len, i, '`', 1);
        syn_push_span(out, out_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    return 0;
}

#include "app/note_md_syn.h"

static i32 syn_tokenize_odin(const u8 *d, i32 len, SynSpan *out, i32 max_spans);
static i32 syn_tokenize_toml(const u8 *d, i32 len, SynSpan *out, i32 max_spans);
static i32 syn_tokenize_delim_table(const u8 *d, i32 len, u8 delim, SynSpan *out, i32 max_spans);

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
    i32 out_n = 0;
    i32 i = 0;
    if (init_state.mode != SYN_ST_NONE) {
        SynTokKind ik = SYN_COMMENT;
        i = syn_scan_init_state(d, len, lang, init_state, &ik);
        syn_push_span(out_spans, &out_n, cap, 0, i, ik, len);
        if (i >= len || out_n >= cap) return out_n;
    }
    if (lang == SYN_LANG_HTML || lang == SYN_LANG_ODIN || lang == SYN_LANG_TOML) {
        i32 rem_n = (lang == SYN_LANG_HTML) ? syn_tokenize_html(d + i, len - i, out_spans + out_n, cap - out_n)
                  : (lang == SYN_LANG_ODIN) ? syn_tokenize_odin(d + i, len - i, out_spans + out_n, cap - out_n)
                                            : syn_tokenize_toml(d + i, len - i, out_spans + out_n, cap - out_n);
        syn_shift_spans(out_spans + out_n, rem_n, i);
        return out_n + rem_n;
    }
    const SynLangSpec *spec = &kSynLangSpecs[lang];
    SynFlags flags = spec->flags;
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
            i = syn_scan_number(d, len, i);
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
                }
            }
            syn_push_span(out_spans, &out_n, cap, w0, i, kind, len);
            at_line_start = 0;
        } else {
            i++;
            at_line_start = 0;
        }

        /* Guaranteed strict forward progress invariant (Power-of-Ten Rule 2) */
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

static SynLang syn_detect_shebang(const u8 *d, i32 len) {
    if (len < SYN_DETECT_MIN_BYTES || d[0] != '#' || d[1] != '!') return SYN_LANG_PLAIN;
    i32 eol = 2;
    i32 lim = i32_min(len, SYN_SHEBANG_MAX_LINE);
    for (; eol < lim && d[eol] != '\n'; ++eol) {}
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
        Str rem = str_make(d + pos, len - pos);
        if (str_starts_with(rem, STR("--- "))) has_minus = 1;
        else if (str_starts_with(rem, STR("+++ "))) has_plus = 1;
        else if (str_starts_with(rem, STR("@@ -"))) has_hunk = 1;
        while (pos < len && d[pos] != '\n') pos++;
        if (pos < len) pos++;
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
                i32 p = k + 1;
                while (p <= j && (d[p] == ' ' || d[p] == '\t')) p++;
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
    i32 sections = 0;
    i32 kv_lines = 0;
    i32 other_lines = 0;
    i32 pos = 0;
    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 start = pos;
        while (pos < len && d[pos] != '\n') pos++;
        i32 end = pos;
        if (pos < len) pos++;
        while (start < end && (d[start] == ' ' || d[start] == '\t')) start++;
        while (end > start && (d[end - 1] == ' ' || d[end - 1] == '\t' || d[end - 1] == '\r')) end--;
        if (start >= end || d[start] == '#' || d[start] == ';') continue;
        if (d[start] == '[' && d[end - 1] == ']' && end - start >= SYN_MIN_TRIPLE_LEN) {
            sections++;
        } else if (syn_is_ident_start(d[start])) {
            i32 eq = start;
            while (eq < end && (ascii_is_alnum(d[eq]) || d[eq] == '_' || d[eq] == '-' || d[eq] == '.')) eq++;
            while (eq < end && (d[eq] == ' ' || d[eq] == '\t')) eq++;
            if (eq < end && d[eq] == '=' && (eq + 1 >= end || d[eq + 1] != '=') &&
                d[end - 1] != ';' && d[end - 1] != '{') {
                kv_lines++;
            } else {
                other_lines++;
            }
        } else {
            other_lines++;
        }
    }
    if (sections >= 1 && kv_lines >= 1) return 1;
    return kv_lines >= SYN_DET_INI_MIN_KV_NOSEC && other_lines == 0;
}

static void syn_score_punct(const u8 *d, i32 len, i32 i,
                            i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT], u32 *punct_seen) {
    u8 c = d[i];
    if (c == '#') {
        if (SYN_AT(d, len, i, "#include") && !(*punct_seen & SYN_PB_C_INCLUDE)) {
            *punct_seen |= SYN_PB_C_INCLUDE;
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_DECISIVE);
        } else if ((SYN_AT(d, len, i, "#define ") || SYN_AT(d, len, i, "#ifdef ") ||
                    SYN_AT(d, len, i, "#ifndef ") || SYN_AT(d, len, i, "#pragma ")) &&
                   !(*punct_seen & SYN_PB_C_PREPROC)) {
            *punct_seen |= SYN_PB_C_PREPROC;
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
        } else if (SYN_AT(d, len, i, "#[derive")) {
            syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_DECISIVE);
        }
    } else if (c == '*' && SYN_AT(d, len, i, "*const")) {
        syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_STRONG);
    } else if (c == '<') {
        if (SYN_AT_CI(d, len, i, "<!doctype") || SYN_AT_CI(d, len, i, "<html") || SYN_AT_CI(d, len, i, "<?xml")) {
            syn_add_struct(scores, structural, SYN_LANG_HTML, SYN_W_DECISIVE);
        } else if (SYN_AT_CI(d, len, i, "<body") || SYN_AT_CI(d, len, i, "</body>") ||
                   SYN_AT_CI(d, len, i, "</html>") || SYN_AT_CI(d, len, i, "<head") ||
                   SYN_AT_CI(d, len, i, "<div") || SYN_AT_CI(d, len, i, "</div>") ||
                   SYN_AT_CI(d, len, i, "<span") || SYN_AT_CI(d, len, i, "<script") ||
                   SYN_AT_CI(d, len, i, "<table") || SYN_AT_CI(d, len, i, "<form")) {
            syn_add_struct(scores, structural, SYN_LANG_HTML, SYN_W_STRONG);
        } else if (SYN_AT(d, len, i, "<!--")) {
            syn_add_struct(scores, structural, SYN_LANG_HTML, SYN_W_HIGH);
        } else if (SYN_AT(d, len, i, "<-") && !(*punct_seen & SYN_PB_HS_ARROW)) {
            *punct_seen |= SYN_PB_HS_ARROW;
            scores[SYN_LANG_HASKELL] += SYN_W_MED;
        }
    } else if (c == '@') {
        if (SYN_AT(d, len, i, "@media") || SYN_AT(d, len, i, "@keyframes")) {
            syn_add_struct(scores, structural, SYN_LANG_CSS, SYN_W_DECISIVE);
        } else if (SYN_AT(d, len, i, "@import(")) {
            syn_add_struct(scores, structural, SYN_LANG_ZIG, SYN_W_DECISIVE + SYN_W_STRONG);
        } else if (SYN_AT(d, len, i, "@Override")) {
            syn_add_struct(scores, structural, SYN_LANG_JAVA, SYN_W_STRONG);
        }
    } else if (c == '(') {
        if (SYN_AT(d, len, i, "(defun ") || SYN_AT(d, len, i, "(define ") ||
            SYN_AT(d, len, i, "(lambda ") || SYN_AT(d, len, i, "(setq ")) {
            syn_add_struct(scores, structural, SYN_LANG_LISP, SYN_W_DECISIVE);
        } else if (SYN_AT(d, len, i, "(let ") || SYN_AT(d, len, i, "(cond ")) {
            syn_add_struct(scores, structural, SYN_LANG_LISP, SYN_W_STRONG);
        }
    } else if (c == '=') {
        if (SYN_AT(d, len, i, "===") && !(*punct_seen & SYN_PB_JS_STRICT_EQ)) {
            *punct_seen |= SYN_PB_JS_STRICT_EQ;
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        } else if (SYN_AT(d, len, i, "=>") && !(*punct_seen & SYN_PB_JS_ARROW)) {
            i32 after = syn_skip_hws(d, len, i + 2);
            i32 before = i - 1;
            while (before >= 0 && (d[before] == ' ' || d[before] == '\t')) before--;
            if ((before >= 0 && d[before] == ')') || (after < len && d[after] == '{')) {
                *punct_seen |= SYN_PB_JS_ARROW;
                syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
            }
        }
    } else if (c == '!' && SYN_AT(d, len, i, "!==") && !(*punct_seen & SYN_PB_JS_STRICT_EQ)) {
        *punct_seen |= SYN_PB_JS_STRICT_EQ;
        syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
    } else if (c == ':') {
        if (SYN_AT(d, len, i, ":=") && !(*punct_seen & SYN_PB_GO_DECL)) {
            *punct_seen |= SYN_PB_GO_DECL;
            syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_HIGH);
        } else {
            i32 t0 = syn_skip_hws(d, len, i + 1);
            if (t0 < len && syn_is_ident_start(d[t0])) {
                i32 t1 = syn_scan_ident(d, len, t0);
                i32 a = syn_skip_hws(d, len, t1);
                if (syn_is_ts_prim_type(d + t0, t1 - t0) && a < len &&
                    (d[a] == ';' || d[a] == ',' || d[a] == ')' || d[a] == '}' ||
                     d[a] == '|' || d[a] == '&' || d[a] == '[' || d[a] == '=')) {
                    syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
                }
            }
        }
    } else if (c == '-') {
        if (SYN_AT(d, len, i, "--[[")) {
            syn_add_struct(scores, structural, SYN_LANG_LUA, SYN_W_DECISIVE);
        } else if (SYN_AT(d, len, i, "->") && !(*punct_seen & SYN_PB_C_ARROW) &&
                   i > 0 && (ascii_is_alnum(d[i - 1]) || d[i - 1] == '_' || d[i - 1] == ')' || d[i - 1] == ']') &&
                   i + 2 < len && syn_is_ident_start(d[i + 2])) {
            *punct_seen |= SYN_PB_C_ARROW;
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_MED);
        }
    } else if (c == '~' && SYN_AT(d, len, i, "~=") && !(*punct_seen & SYN_PB_LUA_NEQ)) {
        *punct_seen |= SYN_PB_LUA_NEQ;
        syn_add_struct(scores, structural, SYN_LANG_LUA, SYN_W_HIGH);
    } else if (c == '&' && SYN_AT(d, len, i, "&str") && !(*punct_seen & SYN_PB_RUST_STR)) {
        *punct_seen |= SYN_PB_RUST_STR;
        syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_STRONG);
    } else if (c == '$') {
        if (SYN_AT(d, len, i, "$(") && !(*punct_seen & SYN_PB_SH_SUB)) {
            *punct_seen |= SYN_PB_SH_SUB;
            syn_add_struct(scores, structural, SYN_LANG_SHELL, SYN_W_MED);
        } else if (SYN_AT(d, len, i, "${") && !(*punct_seen & SYN_PB_SH_VAR)) {
            *punct_seen |= SYN_PB_SH_VAR;
            scores[SYN_LANG_SHELL] += SYN_W_LOW;
        }
    } else if (c == '.' && (SYN_AT_CI(d, len, i, ".globl") || SYN_AT_CI(d, len, i, ".global"))) {
        syn_add_struct(scores, structural, SYN_LANG_ASM, SYN_W_DECISIVE);
    }
    syn_score_odin_punct(d, len, i, scores, structural, punct_seen);
}

#undef SYN_AT
#undef SYN_AT_CI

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
    b32 in_str = 0;
    b32 in_fence = 0;
    u8 fence_ch = 0;
    i32 fence_len = 0;
    b32 at_line_start = 1;
    b32 at_stmt_start = 1;
    i32 i = 0;

    /* Explicit outer bound (Power-of-Ten Rule 2) */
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
                at_line_start = 1;
                at_stmt_start = 1;
                continue;
            }
            if (in_fence) {
                i = (le < len) ? (le + 1) : len;
                at_line_start = 1;
                at_stmt_start = 1;
                continue;
            }
        }

        if (in_str) {
            if (c == '\\' && i + 1 < len) {
                i += 2;
                continue;
            }
            if (c == '"') {
                in_str = 0;
            } else if (c == '\n') {
                in_str = 0;
                at_line_start = 1;
                at_stmt_start = 1;
            }
            i++;
            continue;
        }
        if (c == '\n') {
            at_line_start = 1;
            at_stmt_start = 1;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        if (c == '"') {
            in_str = 1;
            at_line_start = 0;
            at_stmt_start = 0;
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
            if (is_line_cmt) {
                i = syn_scan_to_eol(d, len, i + 2);
            } else {
                i = syn_scan_block_comment(d, len, i + 2, '*', '/');
            }
            at_line_start = 0;
            at_stmt_start = 0;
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
            syn_score_odin_word(d, len, w0, i, at_line_start, scores, structural);
            at_line_start = 0;
            at_stmt_start = 0;
        } else {
            syn_score_punct(d, len, i, scores, structural, &punct_seen);
            at_line_start = 0;
            at_stmt_start = (c == ';' || c == '(') ? 1 : 0;
            i++;
        }
        if (i <= prev_i) i = prev_i + 1;
    }

    if (syn_looks_like_ini(d, len) || syn_looks_like_yaml(d, len)) {
        scores[SYN_LANG_INI] += SYN_W_STRONG;
        structural[SYN_LANG_INI] = 1;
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
    if (best == SYN_LANG_PLAIN) {
        best = syn_detect_table_lang(d, len);
    }
    return best;
}
