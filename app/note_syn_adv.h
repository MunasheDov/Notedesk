#pragma once

/*
 * app/note_syn_adv.h — Cross-Language Advanced Lexer & State Scanner Helpers (Pure C11).
 *
 * Two inclusion modes:
 *  - NOTE_SYN_ADV_TOKENIZER (from app/note_syntax.c): number scanner v2, JS regex/template
 *    ${...} nesting, Rust/C++/Lua/C#/Java/SQL/Python/Shell/Zig/C-line-cont tokenizers.
 *  - NOTE_SYN_ADV_STATE (from app/note_syn_state.h): state scanners for raw strings, C/C++
 *    line continuations, JS template ${...}, Lua [=[...]=], DOT, Shell, YAML, and ShaderLab.
 * Zero libc/POSIX headers, Power-of-Ten bounded loops, Win64 -Wstack-usage=4096 safe.
 */

enum {
    SYN_RAW_RUST        = 1,
    SYN_RAW_RUST_DQ     = 2,
    SYN_RAW_CPP         = 3,
    SYN_RAW_LUA         = 4,
    SYN_RAW_CS_VERBATIM = 5,
    SYN_RAW_SQL_SQ      = 6,
    SYN_RAW_DOT_DQ      = 7,
    SYN_RAW_SH_DQ       = 8,
    SYN_RAW_SH_SQ       = 9,
};

enum {
    SYN_LC_DQ      = 0,
    SYN_LC_SQ      = 1,
    SYN_LC_CMT     = 2,
    SYN_LC_PREPROC = 3,
};

enum {
    SYN_SHADER_END_CG   = 0,
    SYN_SHADER_END_HLSL = 1,
    SYN_SHADER_END_GLSL = 2,
};

enum {
    SYN_CPP_DELIM_MAX     = 16,
    SYN_JS_TPL_MAX        = 8,
    SYN_NUM_SUFFIX_MAX    = 6,
    SYN_ASCII_PRINT_LO    = 0x21u,
    SYN_ASCII_PRINT_HI    = 0x7Eu,
    SYN_SHIFT_BYTE        = 8,
    SYN_SHIFT_HALF        = 16,
    SYN_BYTE_MASK         = 0xFFu,
    SYN_SHADER_CG_LEN     = 9,
    SYN_SHADER_HLSL_LEN   = 11,
    SYN_SHADER_END_CG_LEN = 5,
    SYN_SHADER_END_HL_LEN = 7,
};

static const u32 kSynFnv32Offset = 2166136261u;
static const u32 kSynFnv32Prime  = 16777619u;

static inline b32 syn_cpp_is_delim_ch(u8 c) {
    return (c >= SYN_ASCII_PRINT_LO && c <= SYN_ASCII_PRINT_HI && c != '(' && c != ')' && c != '\\') ? 1 : 0;
}

static inline u8 syn_cpp_delim_hash(const u8 *d, i32 len) {
    u32 h = kSynFnv32Offset;
    for (i32 i = 0; i < len; ++i) {
        h ^= (u32)d[i];
        h *= kSynFnv32Prime;
    }
    return (u8)((h ^ (h >> SYN_SHIFT_BYTE) ^ (h >> SYN_SHIFT_HALF)) & SYN_BYTE_MASK);
}

static inline b32 syn_match_cpp_raw_open(const u8 *d, i32 len, i32 pos,
                                         i32 *out_body, i32 *out_d0, i32 *out_dlen) {
    i32 p = pos;
    if (p + 2 < len && d[p] == 'u' && d[p + 1] == '8' && d[p + 2] == 'R') p += 2;
    else if (p + 1 < len && (d[p] == 'L' || d[p] == 'u' || d[p] == 'U') && d[p + 1] == 'R') p += 1;
    if (p + 2 >= len || d[p] != 'R' || d[p + 1] != '"') return 0;
    i32 d0 = p + 2;
    i32 q = d0;
    while (q < len && q - d0 < SYN_CPP_DELIM_MAX && syn_cpp_is_delim_ch(d[q])) q++;
    if (q >= len || d[q] != '(') return 0;
    if (out_body) *out_body = q + 1;
    if (out_d0) *out_d0 = d0;
    if (out_dlen) *out_dlen = q - d0;
    return 1;
}

static inline b32 syn_match_rust_raw_open(const u8 *d, i32 len, i32 pos,
                                          i32 *out_body, i32 *out_hashes) {
    i32 p = pos;
    if (p + 1 < len && (d[p] == 'b' || d[p] == 'c') && d[p + 1] == 'r') p++;
    if (p >= len || d[p] != 'r') return 0;
    p++;
    i32 h0 = p;
    while (p < len && d[p] == '#' && p - h0 < SYN_ST_MAX_DEPTH) p++;
    if (p >= len || d[p] != '"') return 0;
    if (out_body) *out_body = p + 1;
    if (out_hashes) *out_hashes = p - h0;
    return 1;
}

static inline b32 syn_match_lua_long_open(const u8 *d, i32 len, i32 pos,
                                          i32 *out_body, i32 *out_eqs) {
    if (pos + 1 >= len || d[pos] != '[') return 0;
    i32 p = pos + 1;
    while (p < len && d[p] == '=' && p - (pos + 1) < SYN_ST_MAX_DEPTH) p++;
    if (p >= len || d[p] != '[') return 0;
    if (out_body) *out_body = p + 1;
    if (out_eqs) *out_eqs = p - (pos + 1);
    return 1;
}

static inline b32 syn_match_lua_long_close(const u8 *d, i32 len, i32 pos, i32 eqs) {
    if (pos + eqs + 2 > len || d[pos] != ']') return 0;
    for (i32 k = 0; k < eqs; ++k) {
        if (d[pos + 1 + k] != '=') return 0;
    }
    return (d[pos + 1 + eqs] == ']') ? 1 : 0;
}

static inline b32 syn_js_punct_allows_regex(u8 c) {
    return (c == '(' || c == '[' || c == '{' || c == '}' || c == ',' || c == ';' ||
            c == ':' || c == '=' || c == '!' || c == '?' || c == '&' || c == '|' ||
            c == '^' || c == '~' || c == '+' || c == '-' || c == '*' || c == '/' ||
            c == '%' || c == '<' || c == '>') ? 1 : 0;
}

static inline i32 syn_scan_js_regex_lit(const u8 *d, i32 len, i32 start) {
    if (start + 1 >= len || d[start] != '/') return 0;
    u8 n1 = d[start + 1];
    if (n1 == '/' || n1 == '*' || n1 == '\n' || n1 == '\r') return 0;
    b32 in_cls = 0;
    i32 i = start + 1;
    for (i32 s = 0; s < len - start && i < len; ++s) {
        u8 c = d[i];
        if (c == '\n' || c == '\r') return 0;
        if (c == '\\' && i + 1 < len && d[i + 1] != '\n' && d[i + 1] != '\r') {
            i += 2;
            continue;
        }
        if (in_cls) {
            if (c == ']') in_cls = 0;
            i++;
        } else if (c == '[') {
            in_cls = 1;
            i++;
        } else if (c == '/') {
            i++;
            while (i < len && (d[i] == 'g' || d[i] == 'i' || d[i] == 'm' || d[i] == 's' ||
                               d[i] == 'u' || d[i] == 'v' || d[i] == 'y' || d[i] == 'd')) {
                i++;
            }
            return i;
        } else {
            i++;
        }
    }
    return 0;
}

static inline b32 syn_line_ends_bslash(const u8 *d, i32 line_start, i32 eol) {
    i32 e = eol;
    while (e > line_start && d[e - 1] == '\r') e--;
    return (e > line_start && d[e - 1] == '\\') ? 1 : 0;
}

static inline i32 syn_scan_quoted_body(const u8 *d, i32 len, i32 start, u8 q,
                                       b32 multiline, b32 allow_esc, b32 doubled_q) {
    i32 i = start;
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (allow_esc && c == '\\' && i + 1 < len) {
            if (d[i + 1] == '\r' && i + 2 < len && d[i + 2] == '\n') i += SYN_ST_TRIPLE_LEN;
            else i += 2;
            continue;
        }
        if (doubled_q && c == q && i + 1 < len && d[i + 1] == q) {
            i += 2;
            continue;
        }
        if (c == q) return i + 1;
        if (!multiline && c == '\n') return i;
        i++;
    }
    return i;
}

#ifdef NOTE_SYN_ADV_TOKENIZER

static b32 syn_num_valid_suffix(const u8 *s, i32 n, b32 is_odin) {
    if (n <= 0 || n > SYN_NUM_SUFFIX_MAX) return 0;
    u8 c0 = ascii_lower(s[0]);
    if (n == 1) {
        return (c0 == 'u' || c0 == 'l' || c0 == 'f' || c0 == 'd' || c0 == 'm' ||
                c0 == 'n' || c0 == 'z' || (is_odin && (c0 == 'i' || c0 == 'j' || c0 == 'k'))) ? 1 : 0;
    }
    if (n == 2) {
        u8 c1 = ascii_lower(s[1]);
        if ((c0 == 'u' && (c1 == 'l' || c1 == 'z' || c1 == '8')) ||
            (c0 == 'l' && (c1 == 'u' || c1 == 'l')) ||
            (c0 == 'z' && c1 == 'u') || (c0 == 'i' && c1 == '8')) return 1;
        return 0;
    }
    if (n == SYN_ST_TRIPLE_LEN) {
        u8 c1 = ascii_lower(s[1]);
        u8 c2 = ascii_lower(s[2]);
        if ((c0 == 'u' && c1 == 'l' && c2 == 'l') || (c0 == 'l' && c1 == 'l' && c2 == 'u')) return 1;
        if ((c0 == 'i' || c0 == 'u') &&
            ((c1 == '1' && c2 == '6') || (c1 == '3' && c2 == '2') || (c1 == '6' && c2 == '4'))) return 1;
        if (c0 == 'f' && ((c1 == '3' && c2 == '2') || (c1 == '6' && c2 == '4') ||
                          (c1 == '1' && c2 == '6'))) return 1;
        return 0;
    }
    if (syn_cmp_word(s, n, "i128", 1) == 0 || syn_cmp_word(s, n, "u128", 1) == 0 ||
        syn_cmp_word(s, n, "f128", 1) == 0 || syn_cmp_word(s, n, "isize", 1) == 0 ||
        syn_cmp_word(s, n, "usize", 1) == 0) {
        return 1;
    }
    return 0;
}

static i32 syn_scan_number_v2(const u8 *d, i32 len, i32 start, b32 is_odin) {
    i32 i = start;
    b32 is_hex = 0;
    b32 is_bin = 0;
    b32 is_oct = 0;
    if (d[i] == '0' && i + 1 < len) {
        u8 nx = ascii_lower(d[i + 1]);
        if (nx == 'x' || (is_odin && nx == 'h')) {
            is_hex = 1;
            i += 2;
        } else if (nx == 'b') {
            is_bin = 1;
            i += 2;
        } else if (nx == 'o' || (is_odin && nx == 'z')) {
            is_oct = 1;
            i += 2;
        } else if (is_odin && nx == 'd') {
            i += 2;
        }
    }
    b32 seen_dot = 0;
    b32 seen_exp = 0;
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (c == '_') {
            i++;
        } else if (is_hex && !seen_exp) {
            if (ascii_is_xdigit(c)) i++;
            else if (c == '.' && !seen_dot && (i + 1 >= len || d[i + 1] != '.')) {
                seen_dot = 1;
                i++;
            } else if ((c == 'p' || c == 'P') && i > start + 2) {
                i32 p = i + 1;
                if (p < len && (d[p] == '+' || d[p] == '-')) p++;
                if (p < len && ascii_is_digit(d[p])) {
                    seen_exp = 1;
                    i = p + 1;
                } else break;
            } else break;
        } else if (is_bin) {
            if (c == '0' || c == '1') i++;
            else break;
        } else if (is_oct) {
            if (c >= '0' && c <= '7') i++;
            else break;
        } else {
            if (ascii_is_digit(c)) i++;
            else if (c == '.' && !seen_dot && !seen_exp) {
                if (i + 1 < len && d[i + 1] == '.') break;
                seen_dot = 1;
                i++;
            } else if ((c == 'e' || c == 'E') && !seen_exp && i > start) {
                i32 p = i + 1;
                if (p < len && (d[p] == '+' || d[p] == '-')) p++;
                if (p < len && ascii_is_digit(d[p])) {
                    seen_exp = 1;
                    i = p + 1;
                } else break;
            } else break;
        }
    }
    if (i < len && ascii_is_alpha(d[i])) {
        i32 s0 = i;
        i32 p = i;
        while (p < len && p - s0 <= SYN_NUM_SUFFIX_MAX && (ascii_is_alnum(d[p]) || d[p] == '_')) p++;
        b32 boundary = (p >= len || (!ascii_is_alnum(d[p]) && d[p] != '_')) ? 1 : 0;
        if (boundary && syn_num_valid_suffix(d + s0, p - s0, is_odin)) i = p;
    }
    return i;
}

static i32 syn_scan_rust_raw_end(const u8 *d, i32 len, i32 start, i32 hashes) {
    for (i32 i = start; i < len; ++i) {
        if (d[i] == '"') {
            if (i + 1 + hashes <= len) {
                b32 ok = 1;
                for (i32 k = 0; k < hashes; ++k) {
                    if (d[i + 1 + k] != '#') {
                        ok = 0;
                        break;
                    }
                }
                if (ok) return i + 1 + hashes;
            }
        }
    }
    return len;
}

static i32 syn_scan_cpp_raw_end(const u8 *d, i32 len, i32 start, const u8 *delim, i32 dlen) {
    for (i32 i = start; i < len; ++i) {
        if (d[i] == ')' && i + 1 + dlen < len && d[i + 1 + dlen] == '"') {
            b32 ok = 1;
            for (i32 k = 0; k < dlen; ++k) {
                if (d[i + 1 + k] != delim[k]) {
                    ok = 0;
                    break;
                }
            }
            if (ok) return i + 2 + dlen;
        }
    }
    return len;
}

static i32 syn_scan_cpp_raw_end_hash(const u8 *d, i32 len, i32 start, i32 dlen, u8 dhash) {
    for (i32 i = start; i < len; ++i) {
        if (d[i] == ')' && i + 1 + dlen < len && d[i + 1 + dlen] == '"') {
            if (dlen == 0) return i + 2;
            b32 ok = 1;
            for (i32 k = 0; k < dlen; ++k) {
                if (!syn_cpp_is_delim_ch(d[i + 1 + k])) {
                    ok = 0;
                    break;
                }
            }
            if (ok && syn_cpp_delim_hash(d + i + 1, dlen) == dhash) return i + 2 + dlen;
        }
    }
    return len;
}

static i32 syn_scan_lua_long_end(const u8 *d, i32 len, i32 start, i32 eqs) {
    for (i32 i = start; i < len; ++i) {
        if (d[i] == ']' && syn_match_lua_long_close(d, len, i, eqs)) return i + eqs + 2;
    }
    return len;
}

static i32 syn_scan_c_line_cmt_cont(const u8 *d, i32 len, i32 start) {
    i32 p = start;
    for (i32 s = 0; s < len && p < len; ++s) {
        i32 eol = syn_scan_to_eol(d, len, p);
        if (eol < len && syn_line_ends_bslash(d, p, eol)) {
            p = eol + 1;
            continue;
        }
        return eol;
    }
    return len;
}

static b32 syn_js_kw_allows_regex(const u8 *w, i32 wlen) {
    static const char kJsRegexKw[] =
        "await case delete do else in instanceof new of return throw typeof void yield";
    SynWordList wl = { kJsRegexKw, (i32)(sizeof(kJsRegexKw) - 1u) };
    return syn_wlist_contains(wl, w, wlen, 0);
}

static i32 syn_scan_init_state_adv(const u8 *d, i32 len, SynLang lang, NoteSynState st, SynTokKind *out_kind) {
    if (st.mode == SYN_ST_BLOCK_CMT && lang == SYN_LANG_LUA) {
        if (out_kind) *out_kind = SYN_COMMENT;
        return syn_scan_lua_long_end(d, len, 0, (i32)st.depth);
    }
    if (st.mode == SYN_ST_TRIPLE_DQ && lang == SYN_LANG_CSHARP) {
        if (out_kind) *out_kind = SYN_STRING;
        return syn_scan_triple_end(d, len, 0, '"', 0, 0);
    }
    if (st.mode == SYN_ST_RAW_STR) {
        if (out_kind) *out_kind = SYN_STRING;
        if (st.sub == SYN_RAW_RUST) return syn_scan_rust_raw_end(d, len, 0, (i32)st.depth);
        if (st.sub == SYN_RAW_CPP) return syn_scan_cpp_raw_end_hash(d, len, 0, (i32)st.depth, st.delim);
        if (st.sub == SYN_RAW_LUA) return syn_scan_lua_long_end(d, len, 0, (i32)st.depth);
        if (st.sub == SYN_RAW_CS_VERBATIM) return syn_scan_quoted_body(d, len, 0, '"', 1, 0, 1);
        if (st.sub == SYN_RAW_SQL_SQ) return syn_scan_quoted_body(d, len, 0, '\'', 1, 0, 1);
        if (st.sub == SYN_RAW_SH_SQ) return syn_scan_quoted_body(d, len, 0, '\'', 1, 0, 0);
        return syn_scan_quoted_body(d, len, 0, '"', 1, 1, 0);
    }
    if (st.mode == SYN_ST_LINE_CONT) {
        if (st.sub == SYN_LC_CMT) {
            if (out_kind) *out_kind = SYN_COMMENT;
            return syn_scan_c_line_cmt_cont(d, len, 0);
        }
        if (st.sub == SYN_LC_DQ || st.sub == SYN_LC_SQ) {
            if (out_kind) *out_kind = SYN_STRING;
            return syn_scan_quoted_body(d, len, 0, (st.sub == SYN_LC_DQ) ? '"' : '\'', 0, 1, 0);
        }
        return 0;
    }
    return IDX_NONE;
}

static i32 syn_js_tokenize_tpl(const u8 *d, i32 len, i32 start, NoteSynState init_st, b32 is_resume,
                               SynSpan *out, i32 *io_n, i32 max_spans, const SynLangSpec *spec) {
    u8 bstack[SYN_JS_TPL_MAX];
    mem_zero(bstack, sizeof(bstack));
    i32 depth = 1;
    b32 in_expr = 0;
    i32 i = start;
    i32 str_s = start;
    b32 regex_ok = 1;

    if (is_resume) {
        depth = i32_clamp(1, (i32)init_st.depth, SYN_JS_TPL_MAX);
        if (init_st.sub != 0u) {
            in_expr = 1;
            bstack[depth - 1] = (init_st.delim > 0u) ? init_st.delim : 1u;
        }
    } else {
        i = start + 1;
    }

    for (i32 iter = 0; iter < len && i < len && depth > 0 && *io_n < max_spans; ++iter) {
        i32 prev = i;
        u8 c = d[i];
        if (!in_expr) {
            if (c == '\\' && i + 1 < len) {
                i += 2;
            } else if (c == '`') {
                i++;
                syn_push_span(out, io_n, max_spans, str_s, i, SYN_STRING, len);
                depth--;
                if (depth > 0) {
                    in_expr = 1;
                    regex_ok = 0;
                }
            } else if (c == '$' && i + 1 < len && d[i + 1] == '{') {
                if (i > str_s) syn_push_span(out, io_n, max_spans, str_s, i, SYN_STRING, len);
                syn_push_span(out, io_n, max_spans, i, i + 2, SYN_PUNCT, len);
                i += 2;
                in_expr = 1;
                bstack[depth - 1] = 1u;
                regex_ok = 1;
            } else {
                i++;
            }
        } else {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                i++;
            } else if (c == '/' && i + 1 < len && d[i + 1] == '/') {
                i32 e = syn_scan_to_eol(d, len, i + 2);
                syn_push_span(out, io_n, max_spans, i, e, SYN_COMMENT, len);
                i = e;
            } else if (c == '/' && i + 1 < len && d[i + 1] == '*') {
                i32 e = syn_scan_delim2(d, len, i + 2, '*', '/');
                syn_push_span(out, io_n, max_spans, i, e, SYN_COMMENT, len);
                i = e;
            } else if (c == '/' && regex_ok) {
                i32 re = syn_scan_js_regex_lit(d, len, i);
                if (re > i) {
                    syn_push_span(out, io_n, max_spans, i, re, SYN_STRING, len);
                    i = re;
                    regex_ok = 0;
                } else {
                    i++;
                    regex_ok = 1;
                }
            } else if (c == '"' || c == '\'') {
                i32 e = syn_scan_quoted_body(d, len, i + 1, c, 0, 1, 0);
                syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
                i = e;
                regex_ok = 0;
            } else if (c == '`') {
                if (depth < SYN_JS_TPL_MAX) {
                    depth++;
                    bstack[depth - 1] = 0u;
                    str_s = i;
                    i++;
                    in_expr = 0;
                } else {
                    i32 e = syn_scan_quoted_body(d, len, i + 1, '`', 1, 1, 0);
                    syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
                    i = e;
                    regex_ok = 0;
                }
            } else if (c == '{') {
                if (bstack[depth - 1] < SYN_ST_MAX_DEPTH) bstack[depth - 1]++;
                i++;
                regex_ok = 1;
            } else if (c == '}') {
                bstack[depth - 1]--;
                if (bstack[depth - 1] == 0u) {
                    syn_push_span(out, io_n, max_spans, i, i + 1, SYN_PUNCT, len);
                    i++;
                    in_expr = 0;
                    str_s = i;
                } else {
                    i++;
                    regex_ok = 1;
                }
            } else if (ascii_is_digit(c)) {
                i32 n0 = i;
                i = syn_scan_number_v2(d, len, i, 0);
                syn_push_span(out, io_n, max_spans, n0, i, SYN_NUMBER, len);
                regex_ok = 0;
            } else if (syn_is_ident_start(c)) {
                i32 w0 = i;
                for (i32 s = 0; s < len && i < len && syn_is_ident_char(d[i], 0u); ++s) i++;
                i32 wlen = i - w0;
                SynTokKind kind = SYN_PLAIN;
                if (spec && syn_wlist_contains(spec->keywords, d + w0, wlen, 0)) kind = SYN_KEYWORD;
                else if (spec && syn_wlist_contains(spec->types, d + w0, wlen, 0)) kind = SYN_TYPE;
                else {
                    i32 p = i;
                    while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
                    if (p < len && d[p] == '(') kind = SYN_FUNC;
                }
                syn_push_span(out, io_n, max_spans, w0, i, kind, len);
                regex_ok = (kind == SYN_KEYWORD && syn_js_kw_allows_regex(d + w0, wlen)) ? 1 : 0;
            } else {
                regex_ok = syn_js_punct_allows_regex(c);
                i++;
            }
        }
        if (i <= prev) i = prev + 1;
    }
    if (!in_expr && depth > 0 && i > str_s) {
        syn_push_span(out, io_n, max_spans, str_s, i, SYN_STRING, len);
    }
    return i;
}

static b32 syn_is_py_prefix2(u8 a, u8 b) {
    u8 la = ascii_lower(a);
    u8 lb = ascii_lower(b);
    return ((la == 'r' && (lb == 'f' || lb == 'b')) || ((la == 'f' || la == 'b') && lb == 'r')) ? 1 : 0;
}

static b32 syn_try_adv_lang_tok(const u8 *d, i32 len, SynLang lang, SynFlags flags, b32 *io_regex_ok,
                                i32 *io_i, SynSpan *out, i32 *io_n, i32 max_spans, const SynLangSpec *spec) {
    i32 i = *io_i;
    u8 c = d[i];

    if ((lang == SYN_LANG_C || lang == SYN_LANG_CPP) && c == '/' && i + 1 < len && d[i + 1] == '/') {
        i32 e = syn_scan_c_line_cmt_cont(d, len, i + 2);
        syn_push_span(out, io_n, max_spans, i, e, SYN_COMMENT, len);
        *io_i = e;
        return 1;
    }
    if (lang == SYN_LANG_LUA && c == '-' && i + 2 < len && d[i + 1] == '-' && d[i + 2] == '[') {
        i32 body = 0;
        i32 eqs = 0;
        if (syn_match_lua_long_open(d, len, i + 2, &body, &eqs)) {
            i32 e = syn_scan_lua_long_end(d, len, body, eqs);
            syn_push_span(out, io_n, max_spans, i, e, SYN_COMMENT, len);
            *io_i = e;
            return 1;
        }
    }
    if (lang == SYN_LANG_LUA && c == '[') {
        i32 body = 0;
        i32 eqs = 0;
        if (syn_match_lua_long_open(d, len, i, &body, &eqs)) {
            i32 e = syn_scan_lua_long_end(d, len, body, eqs);
            syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
            *io_i = e;
            return 1;
        }
    }
    if (lang == SYN_LANG_ZIG && c == '\\' && i + 1 < len && d[i + 1] == '\\') {
        i32 e = syn_scan_to_eol(d, len, i + 2);
        syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if (lang == SYN_LANG_CPP && (c == 'R' || c == 'L' || c == 'u' || c == 'U')) {
        i32 body = 0;
        i32 d0 = 0;
        i32 dlen = 0;
        if (syn_match_cpp_raw_open(d, len, i, &body, &d0, &dlen)) {
            i32 e = syn_scan_cpp_raw_end(d, len, body, d + d0, dlen);
            syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
            *io_i = e;
            return 1;
        }
    }
    if ((lang == SYN_LANG_C || lang == SYN_LANG_CPP) &&
        c == 'u' && i + 2 < len && d[i + 1] == '8' && (d[i + 2] == '"' || d[i + 2] == '\'')) {
        i32 e = syn_scan_quoted_body(d, len, i + SYN_ST_TRIPLE_LEN, d[i + 2], 0, 1, 0);
        syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if (lang == SYN_LANG_RUST) {
        if (c == 'r' || c == 'b' || c == 'c') {
            i32 body = 0;
            i32 hashes = 0;
            if (syn_match_rust_raw_open(d, len, i, &body, &hashes)) {
                i32 e = syn_scan_rust_raw_end(d, len, body, hashes);
                syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
                *io_i = e;
                return 1;
            }
            if ((c == 'b' || c == 'c') && i + 1 < len && d[i + 1] == '"') {
                i32 e = syn_scan_quoted_body(d, len, i + 2, '"', 1, 1, 0);
                syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
                *io_i = e;
                return 1;
            }
            if (c == 'b' && i + 1 < len && d[i + 1] == '\'') {
                i32 ce = syn_scan_rust_char_lit(d, len, i + 1);
                if (ce > i + 1) {
                    syn_push_span(out, io_n, max_spans, i, ce, SYN_STRING, len);
                    *io_i = ce;
                    return 1;
                }
            }
        } else if (c == '"') {
            i32 e = syn_scan_quoted_body(d, len, i + 1, '"', 1, 1, 0);
            syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
            *io_i = e;
            return 1;
        }
    }
    if ((lang == SYN_LANG_PYTHON || lang == SYN_LANG_GDSCRIPT) &&
        i + 2 < len && syn_is_py_prefix2(c, d[i + 1]) && (d[i + 2] == '"' || d[i + 2] == '\'')) {
        u8 q = d[i + 2];
        i32 e = (i + SYN_ST_TRIPLE_LEN + 1 < len && d[i + SYN_ST_TRIPLE_LEN] == q &&
                 d[i + SYN_ST_TRIPLE_LEN + 1] == q)
                    ? syn_scan_triple_end(d, len, i + SYN_ST_TRIPLE_LEN + 2, q, 1, 0)
                    : syn_scan_quoted_body(d, len, i + SYN_ST_TRIPLE_LEN, q, 0, 1, 0);
        syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if (lang == SYN_LANG_CSHARP) {
        if ((c == '@' && i + 1 < len && d[i + 1] == '"') ||
            (((c == '@' && i + 1 < len && d[i + 1] == '$') || (c == '$' && i + 1 < len && d[i + 1] == '@')) &&
             i + 2 < len && d[i + 2] == '"')) {
            i32 qpos = (d[i + 1] == '"') ? (i + 1) : (i + 2);
            i32 e = syn_scan_quoted_body(d, len, qpos + 1, '"', 1, 0, 1);
            syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
            *io_i = e;
            return 1;
        }
        if (c == '"' && i + 2 < len && d[i + 1] == '"' && d[i + 2] == '"') {
            i32 e = syn_scan_triple_end(d, len, i + SYN_ST_TRIPLE_LEN, '"', 0, 0);
            syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
            *io_i = e;
            return 1;
        }
    }
    if (lang == SYN_LANG_JAVA && c == '"' && i + 2 < len && d[i + 1] == '"' && d[i + 2] == '"') {
        i32 e = syn_scan_triple_end(d, len, i + SYN_ST_TRIPLE_LEN, '"', 1, 0);
        syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if (lang == SYN_LANG_SQL && c == '\'') {
        i32 e = syn_scan_quoted_body(d, len, i + 1, '\'', 1, 0, 1);
        syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if (lang == SYN_LANG_SHELL && (c == '"' || c == '\'')) {
        i32 e = syn_scan_quoted_body(d, len, i + 1, c, 1, c == '"', 0);
        syn_push_span(out, io_n, max_spans, i, e, SYN_STRING, len);
        *io_i = e;
        return 1;
    }
    if (lang == SYN_LANG_JS) {
        if (c == '`') {
            *io_i = syn_js_tokenize_tpl(d, len, i, syn_state_none(), 0, out, io_n, max_spans, spec);
            if (io_regex_ok) *io_regex_ok = 0;
            return 1;
        }
        if (c == '/' && io_regex_ok && *io_regex_ok) {
            i32 re = syn_scan_js_regex_lit(d, len, i);
            if (re > i) {
                syn_push_span(out, io_n, max_spans, i, re, SYN_STRING, len);
                *io_i = re;
                *io_regex_ok = 0;
                return 1;
            }
        }
    }
    (void)flags;
    return 0;
}

#endif /* NOTE_SYN_ADV_TOKENIZER */

#ifdef NOTE_SYN_ADV_STATE

static b32 syn_st_step_raw_str(const u8 *d, i32 lim, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    u8 sub = sc->st.sub;
    if (sub == SYN_RAW_RUST) {
        i = syn_sse2_scan_4(d, i, lim, '"', '"');
        *io_i = i;
        if (i >= lim) return 1;
        if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        i32 hashes = (i32)sc->st.depth;
        if (i + 1 + hashes <= buf_len) {
            b32 ok = 1;
            for (i32 k = 0; k < hashes; ++k) {
                if (d[i + 1 + k] != '#') {
                    ok = 0;
                    break;
                }
            }
            if (ok) {
                sc->st = syn_state_none();
                *io_i = i + 1 + hashes;
                return 0;
            }
        }
        *io_i = i + 1;
        return 0;
    }
    if (sub == SYN_RAW_CPP) {
        i = syn_sse2_scan_4(d, i, lim, ')', ')');
        *io_i = i;
        if (i >= lim) return 1;
        if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        i32 dlen = (i32)sc->st.depth;
        if (i + 1 + dlen < buf_len && d[i + 1 + dlen] == '"') {
            b32 ok = 1;
            for (i32 k = 0; k < dlen; ++k) {
                if (!syn_cpp_is_delim_ch(d[i + 1 + k])) {
                    ok = 0;
                    break;
                }
            }
            if (ok && (dlen == 0 || syn_cpp_delim_hash(d + i + 1, dlen) == sc->st.delim)) {
                sc->st = syn_state_none();
                *io_i = i + 2 + dlen;
                return 0;
            }
        }
        *io_i = i + 1;
        return 0;
    }
    if (sub == SYN_RAW_LUA) {
        i = syn_sse2_scan_4(d, i, lim, ']', ']');
        *io_i = i;
        if (i >= lim) return 1;
        if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        i32 eqs = (i32)sc->st.depth;
        if (syn_match_lua_long_close(d, buf_len, i, eqs)) {
            sc->st = syn_state_none();
            *io_i = i + eqs + 2;
            return 0;
        }
        *io_i = i + 1;
        return 0;
    }
    if (sub == SYN_RAW_CS_VERBATIM || sub == SYN_RAW_SQL_SQ) {
        u8 q = (sub == SYN_RAW_CS_VERBATIM) ? '"' : '\'';
        i = syn_sse2_scan_4(d, i, lim, q, q);
        *io_i = i;
        if (i >= lim) return 1;
        if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        if (i + 1 < buf_len && d[i + 1] == q) {
            *io_i = i + 2;
        } else {
            sc->st = syn_state_none();
            *io_i = i + 1;
        }
        return 0;
    }
    u8 q = (sub == SYN_RAW_SH_SQ) ? '\'' : '"';
    b32 allow_esc = (sub != SYN_RAW_SH_SQ) ? 1 : 0;
    return syn_step_quoted_any(d, lim, buf_len, q, allow_esc, 0, 0, 0, io_i, sc);
}

static b32 syn_st_step_line_cont(const u8 *d, i32 lim, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    if (sc->st.sub == SYN_LC_CMT || sc->st.sub == SYN_LC_PREPROC) {
        i = syn_sse2_scan_4(d, i, lim, '\\', '\\');
        *io_i = i;
        if (i >= lim) return 1;
        u8 c = d[i];
        if (c == '\\') {
            b32 is_eol_bs = (i + 1 < buf_len && (d[i + 1] == '\n' || d[i + 1] == '\r')) ? 1 : 0;
            sc->esc = is_eol_bs ? 1u : 0u;
            *io_i = i + 1;
            return 0;
        }
        b32 keep = (sc->esc != 0u) ? 1 : 0;
        if (!keep) sc->st = syn_state_none();
        return syn_step_eol(d, buf_len, io_i, sc);
    }
    u8 q = (sc->st.sub == SYN_LC_DQ) ? '"' : '\'';
    if (sc->esc) {
        sc->esc = 0u;
        if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        *io_i = i + 1;
        return 0;
    }
    i = syn_sse2_scan_4(d, i, lim, q, '\\');
    *io_i = i;
    if (i >= lim) return 1;
    u8 c = d[i];
    if (c == '\n' || c == '\r') {
        sc->st = syn_state_none();
        return syn_step_eol(d, buf_len, io_i, sc);
    }
    if (c == '\\') {
        sc->esc = 1u;
        *io_i = i + 1;
    } else {
        sc->st = syn_state_none();
        *io_i = i + 1;
    }
    return 0;
}

static b32 syn_st_step_js_bt(const u8 *d, i32 lim, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    if (sc->st.sub == 0u) {
        if (sc->esc) {
            sc->esc = 0u;
            if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
            *io_i = i + 1;
            return 0;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '`', '\\', '$', '`', '`');
        *io_i = i;
        if (i >= lim) return 1;
        u8 c = d[i];
        if (c == '\n' || c == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        if (c == '\\') {
            sc->esc = 1u;
            *io_i = i + 1;
        } else if (c == '$' && i + 1 < buf_len && d[i + 1] == '{') {
            sc->st.sub = 1u;
            sc->st.delim = 1u;
            *io_i = i + 2;
        } else if (c == '`') {
            if (sc->st.depth > 1u) {
                sc->st.depth--;
                sc->st.sub = 1u;
                if (sc->st.delim == 0u) sc->st.delim = 1u;
            } else {
                sc->st = syn_state_none();
            }
            *io_i = i + 1;
        } else {
            *io_i = i + 1;
        }
        return 0;
    }
    if (sc->sub != SYN_SUB_NONE) return syn_step_sub_state(d, lim, buf_len, 1, io_i, sc);
    i = syn_sse2_scan_eol5(d, i, lim, '{', '}', '`', '"', '\'');
    *io_i = i;
    if (i >= lim) return 1;
    u8 c = d[i];
    if (c == '\n' || c == '\r') return syn_step_eol(d, buf_len, io_i, sc);
    if (c == '{') {
        if (sc->st.delim < SYN_ST_MAX_DEPTH) sc->st.delim++;
        *io_i = i + 1;
    } else if (c == '}') {
        if (sc->st.delim > 1u) {
            sc->st.delim--;
        } else {
            sc->st.sub = 0u;
            sc->st.delim = 0u;
        }
        *io_i = i + 1;
    } else if (c == '`') {
        if (sc->st.depth < SYN_JS_TPL_MAX) sc->st.depth++;
        sc->st.sub = 0u;
        sc->esc = 0u;
        *io_i = i + 1;
    } else if (c == '"' || c == '\'') {
        syn_enter_sub_quote(sc, c);
        *io_i = i + 1;
    } else {
        *io_i = i + 1;
    }
    return 0;
}

static i32 syn_scan_buf_lua_hs_v2_simd(const u8 *d, i32 lim, i32 buf_len, b32 is_hs, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_RAW_STR) {
            if (syn_st_step_raw_str(d, lim, buf_len, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            if (is_hs) {
                if (syn_step_block_cmt(d, lim, buf_len, '{', '-', '-', '}', 0u, 1, &i, sc)) break;
            } else {
                i = syn_sse2_scan_4(d, i, lim, ']', ']');
                if (i >= lim) break;
                if (d[i] == '\n' || d[i] == '\r') {
                    if (syn_step_eol(d, buf_len, &i, sc)) break;
                } else if (syn_match_lua_long_close(d, buf_len, i, (i32)sc->st.depth)) {
                    i += (i32)sc->st.depth + 2;
                    sc->st = syn_state_none();
                } else i++;
            }
            continue;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '-', '"', '\'', is_hs ? '{' : '[', '-');
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (is_hs && c == '{' && i + 1 < buf_len && d[i + 1] == '-') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u, 0u, 0u };
            i += 2;
        } else if (!is_hs && c == '-' && i + 2 < buf_len && d[i + 1] == '-' && d[i + 2] == '[') {
            i32 body = 0;
            i32 eqs = 0;
            if (syn_match_lua_long_open(d, buf_len, i + 2, &body, &eqs)) {
                sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, (u8)eqs, 0u, 0u };
                i = body;
            } else {
                sc->sub = SYN_SUB_LINE_CMT;
                i += 2;
            }
        } else if (!is_hs && c == '[') {
            i32 body = 0;
            i32 eqs = 0;
            if (syn_match_lua_long_open(d, buf_len, i, &body, &eqs)) {
                sc->st = (NoteSynState){ SYN_ST_RAW_STR, (u8)eqs, (u8)SYN_RAW_LUA, 0u };
                i = body;
            } else i++;
        } else if (c == '-' && i + 1 < buf_len && d[i + 1] == '-') {
            sc->sub = SYN_SUB_LINE_CMT;
            i += 2;
        } else if (c == '"' || c == '\'') {
            syn_enter_sub_quote(sc, c);
            i++;
        } else i++;
    }
    return i;
}

#endif /* NOTE_SYN_ADV_STATE */
