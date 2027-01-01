#pragma once

/*
 * app/note_syntax_ext.h — Extension Detection, Comment Prefixes & Prose/Code Detector Helpers.
 * Included by app/note_syntax.c to keep every translation unit compact and modular.
 */

#include "app/note_syntax.h"

enum {
    SYN_DET_MD_HEADING_MAX    = 6,  SYN_DET_MD_INDENT_MAX     = 3,   SYN_DET_MD_BULLET_IND_MAX = 4,
    SYN_DET_MD_FENCE_MIN      = 3,  SYN_DET_MD_HR_MIN         = 3,   SYN_DET_MD_BULLET_STEP    = 3,
    SYN_DET_MD_OLIST_STEP     = 2,  SYN_DET_MD_OLIST_MIN      = 3,   SYN_DET_MD_OLIST_CAP      = 8,
    SYN_DET_MD_BULLET_CAP     = 12, SYN_DET_MD_HEADING_CAP    = 12,  SYN_DET_MD_QUOTE_CAP      = 8,
    SYN_DET_MD_INLINE_CAP     = 8,  SYN_DET_MD_CHECKBOX_LEN   = 3,   SYN_DET_MD_LINK_MAX_SCAN  = 128,
    SYN_DET_MD_BOLD_MAX_SCAN  = 64, SYN_DET_PROSE_MIN_WORDS   = 6,   SYN_DET_PROSE_LIKE_WORDS  = 12,
    SYN_DET_PROSE_PCT_HEAVY   = 80, SYN_DET_PROSE_PCT_LIKE    = 75,  SYN_DET_PROSE_PCT_BASE    = 100,
    SYN_DET_PROSE_LINE_WORDS  = 5,  SYN_DET_PROSE_PUNCT_DIV   = 8,   SYN_DET_PROSE_LIKE_PDIV   = 5,
    SYN_DET_PROSE_LIKE_SDIV   = 10, SYN_DET_PROSE_CODE_MIN    = 14,  SYN_DET_PROSE_LIKE_MIN    = 10,
    SYN_DET_YAML_MIN_KV       = 3,  SYN_DET_YAML_PROSE_WORDS  = 8,   SYN_DET_INI_MIN_KV_NOSEC  = 3,
    SYN_DET_SQL_MAX_SCAN_TOKS = 24, SYN_DET_SQL_MAX_PLAIN_RUN = 3,
};

enum {
    SYN_PB_C_INCLUDE    = 1u << 0,  SYN_PB_C_PREPROC    = 1u << 1,  SYN_PB_C_ARROW      = 1u << 2,
    SYN_PB_JS_STRICT_EQ = 1u << 3,  SYN_PB_JS_ARROW     = 1u << 4,  SYN_PB_GO_DECL      = 1u << 5,
    SYN_PB_HS_ARROW     = 1u << 6,  SYN_PB_SH_SUB       = 1u << 7,  SYN_PB_SH_VAR       = 1u << 8,
    SYN_PB_LUA_NEQ      = 1u << 9,  SYN_PB_RUST_STR     = 1u << 10, SYN_PB_CMT_SLASH    = 1u << 11,
    SYN_PB_CMT_BLOCK    = 1u << 12, SYN_PB_ODIN_RANGE   = 1u << 13,
};

typedef struct {
    i32 total_words, plain_words, code_punct, strong_code_punct, prose_sentences, prose_lines;
    b32 is_prose_heavy, is_prose_like;
} SynProseStats;

typedef struct {
    const char *ext;
    SynLang     lang;
} SynExtEntry;

static const SynExtEntry kSynExtTable[] = {
    { "c", SYN_LANG_C }, { "h", SYN_LANG_C },
    { "cpp", SYN_LANG_CPP }, { "cc", SYN_LANG_CPP }, { "cxx", SYN_LANG_CPP },
    { "hpp", SYN_LANG_CPP }, { "hh", SYN_LANG_CPP }, { "hxx", SYN_LANG_CPP },
    { "py", SYN_LANG_PYTHON }, { "pyw", SYN_LANG_PYTHON },
    { "rs", SYN_LANG_RUST },
    { "js", SYN_LANG_JS }, { "mjs", SYN_LANG_JS }, { "cjs", SYN_LANG_JS },
    { "jsx", SYN_LANG_JS }, { "ts", SYN_LANG_JS }, { "tsx", SYN_LANG_JS },
    { "sh", SYN_LANG_SHELL }, { "bash", SYN_LANG_SHELL }, { "zsh", SYN_LANG_SHELL }, { "fish", SYN_LANG_SHELL },
    { "go", SYN_LANG_GO }, { "java", SYN_LANG_JAVA }, { "cs", SYN_LANG_CSHARP }, { "sql", SYN_LANG_SQL },
    { "html", SYN_LANG_HTML }, { "htm", SYN_LANG_HTML },
    { "css", SYN_LANG_CSS }, { "scss", SYN_LANG_CSS }, { "less", SYN_LANG_CSS },
    { "json", SYN_LANG_JSON }, { "jsonl", SYN_LANG_JSON },
    { "s", SYN_LANG_ASM }, { "asm", SYN_LANG_ASM }, { "lua", SYN_LANG_LUA },
    { "zig", SYN_LANG_ZIG }, { "hs", SYN_LANG_HASKELL },
    { "lisp", SYN_LANG_LISP }, { "lsp", SYN_LANG_LISP }, { "el", SYN_LANG_LISP },
    { "scm", SYN_LANG_LISP }, { "clj", SYN_LANG_LISP },
    { "diff", SYN_LANG_DIFF }, { "patch", SYN_LANG_DIFF },
    { "ini", SYN_LANG_INI }, { "cfg", SYN_LANG_INI }, { "conf", SYN_LANG_INI },
    { "yaml", SYN_LANG_INI }, { "yml", SYN_LANG_INI }, { "env", SYN_LANG_INI },
    { "md", SYN_LANG_MARKDOWN }, { "markdown", SYN_LANG_MARKDOWN },
    { "mdown", SYN_LANG_MARKDOWN }, { "mkd", SYN_LANG_MARKDOWN },
    { "org", SYN_LANG_ORG },
    { "adoc", SYN_LANG_ASCIIDOC }, { "asciidoc", SYN_LANG_ASCIIDOC },
    { "rst", SYN_LANG_RST },
    { "tex", SYN_LANG_LATEX }, { "latex", SYN_LANG_LATEX },
    { "odin", SYN_LANG_ODIN }, { "toml", SYN_LANG_TOML },
    { "csv", SYN_LANG_CSV }, { "tsv", SYN_LANG_TSV }, { "tab", SYN_LANG_TSV },
    { "txt", SYN_LANG_PLAIN },
};

/* Tag-only aliases not already covered by kSynExtTable */
static const SynExtEntry kSynTagAliases[] = {
    { "c++", SYN_LANG_CPP }, { "python", SYN_LANG_PYTHON }, { "rust", SYN_LANG_RUST },
    { "javascript", SYN_LANG_JS }, { "typescript", SYN_LANG_JS }, { "shell", SYN_LANG_SHELL },
    { "golang", SYN_LANG_GO }, { "csharp", SYN_LANG_CSHARP }, { "c#", SYN_LANG_CSHARP },
    { "nasm", SYN_LANG_ASM }, { "haskell", SYN_LANG_HASKELL }, { "elisp", SYN_LANG_LISP },
    { "scheme", SYN_LANG_LISP }, { "clojure", SYN_LANG_LISP },
    { "orgmode", SYN_LANG_ORG }, { "restructuredtext", SYN_LANG_RST },
    { "text", SYN_LANG_PLAIN }, { "plain", SYN_LANG_PLAIN },
};

/* ---- Bounded Detector Lookup & Classification Helpers ---- */

#define SYN_IN_LIST(arr, w, wlen, nc) \
    syn_wlist_contains((SynWordList){ (arr), (i32)countof(arr) }, (w), (wlen), (nc))

static void syn_add_struct(i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT], SynLang lang, i32 w) {
    scores[lang] += w;
    structural[lang] = 1;
}

static i32 syn_lookup_detect_word(const u8 *w, i32 wlen) {
    if (wlen <= 0 || wlen > SYN_MAX_IDENT_LEN) return IDX_NONE;
    i32 lo = 0, hi = (i32)countof(kDetectWords);
    for (i32 step = 0; step < SYN_MAX_KW_STEPS && lo < hi; ++step) {
        i32 mid = lo + (hi - lo) / 2;
        i32 cmp = syn_cmp_word(w, wlen, kDetectWords[mid].word, 1);
        if (cmp == 0) {
            u8 ru = kDetectWords[mid].req_upper;
            if (ru == 1u && !(w[0] >= 'A' && w[0] <= 'Z')) return IDX_NONE;
            if (ru == 0u && (w[0] >= 'A' && w[0] <= 'Z')) return IDX_NONE;
            return mid;
        }
        if (cmp < 0) hi = mid;
        else lo = mid + 1;
    }
    return IDX_NONE;
}

static b32 syn_is_ambiguous_detect_word(const u8 *w, i32 wlen) {
    static const char *const kAmbWords[] = {
        "chan", "curl", "defer", "deriving", "echo", "fi", "from", "function",
        "git", "implements", "lambda", "none", "package", "select", "template", "undefined", "where",
    };
    return SYN_IN_LIST(kAmbWords, w, wlen, 1);
}

static b32 syn_is_english_stopword(const u8 *w, i32 wlen) {
    static const char *const kStop[] = {
        "a", "an", "and", "are", "be", "can", "do", "for", "have", "her", "his", "in", "is", "it",
        "its", "my", "of", "on", "or", "our", "should", "that", "the", "their", "them", "these",
        "they", "this", "those", "to", "was", "we", "were", "will", "with", "you", "your",
    };
    return SYN_IN_LIST(kStop, w, wlen, 1);
}

static b32 syn_is_c_prim_word(const u8 *w, i32 wlen) {
    static const char *const kCPrims[] = {
        "char", "const", "double", "float", "int", "long", "short", "signed", "struct", "unsigned", "void",
    };
    return SYN_IN_LIST(kCPrims, w, wlen, 0);
}

static b32 syn_is_c_qual_word(const u8 *w, i32 wlen) {
    static const char *const kCQuals[] = {
        "const", "extern", "inline", "signed", "static", "unsigned", "volatile",
    };
    return SYN_IN_LIST(kCQuals, w, wlen, 0);
}

static b32 syn_is_sql_clause_kw(const u8 *w, i32 wlen) {
    static const char *const kSqlClause[] = {
        "as", "cross", "for", "full", "group", "having", "inner", "join", "left", "limit",
        "offset", "on", "order", "outer", "right", "set", "union", "using", "where",
    };
    return SYN_IN_LIST(kSqlClause, w, wlen, 1);
}

static b32 syn_is_sql_sel_mod(const u8 *w, i32 wlen) {
    static const char *const kSqlMod[] = {
        "all", "as", "case", "cast", "distinct", "else", "end", "false", "null", "then", "top", "true", "when",
    };
    return SYN_IN_LIST(kSqlMod, w, wlen, 1);
}

static b32 syn_is_ts_prim_type(const u8 *w, i32 wlen) {
    static const char *const kTsTypes[] = { "any", "boolean", "never", "number", "string", "unknown" };
    return SYN_IN_LIST(kTsTypes, w, wlen, 0);
}

static b32 syn_is_css_prop_word(const u8 *w, i32 wlen) {
    static const char *const kCssProps[] = {
        "align-items", "background", "background-color", "border", "color", "display", "flex",
        "font-family", "font-size", "height", "justify-content", "margin", "opacity", "padding",
        "position", "width", "z-index",
    };
    return SYN_IN_LIST(kCssProps, w, wlen, 0);
}

static b32 syn_starts_lit(const u8 *d, i32 len, i32 pos, const char *lit, i32 lit_len, b32 nocase) {
    if (pos + lit_len > len) return 0;
    for (i32 k = 0; k < lit_len; ++k) {
        u8 a = nocase ? ascii_lower(d[pos + k]) : d[pos + k];
        if (a != (u8)lit[k]) return 0;
    }
    return 1;
}

static b32 syn_starts_any(const u8 *d, i32 len, i32 pos, const char *alts, b32 ci, b32 wb) {
    const char *p = alts;
    while (*p) {
        const char *q = p;
        while (*q && *q != '|') q++;
        i32 alen = (i32)(q - p);
        if (alen > 0 && syn_starts_lit(d, len, pos, p, alen, ci) &&
            (!wb || pos + alen >= len || !(ascii_is_alnum(d[pos + alen]) || d[pos + alen] == '_'))) {
            return 1;
        }
        p = (*q == '|') ? (q + 1) : q;
    }
    return 0;
}

static b32 syn_word_in_alts(const u8 *w, i32 wlen, const char *alts, b32 ci) {
    const char *p = alts;
    while (*p) {
        const char *q = p;
        while (*q && *q != '|') q++;
        i32 alen = (i32)(q - p);
        if (alen == wlen) {
            b32 ok = 1;
            for (i32 k = 0; k < alen; ++k) {
                u8 a = ci ? ascii_lower(w[k]) : w[k];
                u8 b = ci ? ascii_lower((u8)p[k]) : (u8)p[k];
                if (a != b) {
                    ok = 0;
                    break;
                }
            }
            if (ok) return 1;
        }
        p = (*q == '|') ? (q + 1) : q;
    }
    return 0;
}

#define SYN_AT(d, len, pos, lit)    syn_starts_lit((d), (len), (pos), (lit), (i32)(sizeof(lit) - 1), 0)
#define SYN_AT_CI(d, len, pos, lit) syn_starts_lit((d), (len), (pos), (lit), (i32)(sizeof(lit) - 1), 1)

static i32 syn_skip_hws(const u8 *d, i32 len, i32 pos) {
    while (pos < len && (d[pos] == ' ' || d[pos] == '\t')) pos++;
    return pos;
}

static i32 syn_scan_ident(const u8 *d, i32 len, i32 pos) {
    i32 end = pos;
    for (i32 s = 0; s < SYN_MAX_IDENT_LEN && end < len && (ascii_is_alnum(d[end]) || d[end] == '_'); ++s) end++;
    return end;
}

static u8 syn_next_ident_ch(const u8 *d, i32 len, i32 pos, i32 *out_n1, i32 *out_after) {
    if (pos >= len || !syn_is_ident_start(d[pos])) return 0u;
    i32 n1 = syn_scan_ident(d, len, pos);
    i32 after = syn_skip_hws(d, len, n1);
    if (out_n1) *out_n1 = n1;
    if (out_after) *out_after = after;
    return (after < len) ? d[after] : 0u;
}

static b32 syn_line_ends_with_colon(const u8 *d, i32 len, i32 pos) {
    i32 p = pos, last = IDX_NONE;
    for (i32 s = 0; s < len - pos && p < len && d[p] != '\n'; ++s) {
        u8 c = d[p];
        if (c == '#') break;
        if (c == '{' || c == ';') return 0;
        if (c != ' ' && c != '\t' && c != '\r') last = p;
        p++;
    }
    return last >= pos && d[last] == ':';
}

static b32 syn_line_has_char(const u8 *d, i32 len, i32 pos, u8 target) {
    for (i32 p = pos; p < len && d[p] != '\n'; ++p) {
        if (d[p] == target) return 1;
    }
    return 0;
}

static b32 syn_is_md_fence_line(const u8 *d, i32 start, i32 end, u8 *out_ch, i32 *out_len) {
    i32 p = start;
    for (i32 k = 0; k < SYN_DET_MD_INDENT_MAX && p < end && d[p] == ' '; ++k) p++;
    if (p >= end || (d[p] != '`' && d[p] != '~')) return 0;
    u8 ch = d[p];
    i32 n = 0;
    while (p + n < end && d[p + n] == ch) n++;
    if (n < SYN_DET_MD_FENCE_MIN) return 0;
    if (ch == '`') {
        for (i32 q = p + n; q < end; ++q) {
            if (d[q] == '`') return 0;
        }
    }
    if (out_ch) *out_ch = ch;
    if (out_len) *out_len = n;
    return 1;
}

/* ---- Combined Single-Pass Prose & Markdown Analyzer ---- */

static b32 syn_is_plain_prose_word(const u8 *w, i32 wlen) {
    if (wlen < 2) return 0;
    b32 any_lower = 0;
    for (i32 k = 0; k < wlen; ++k) {
        u8 c = w[k];
        if (!ascii_is_alpha(c)) return 0;
        if (c >= 'a' && c <= 'z') any_lower = 1;
        else if (k > 0) return 0;
    }
    return any_lower;
}

static i32 syn_score_md_inline(const u8 *d, i32 ls, i32 le) {
    i32 pts = 0;
    for (i32 i = ls; i < le; ++i) {
        if (d[i] == '[' && i + 1 < le && d[i + 1] != ' ' && d[i + 1] != ']') {
            i32 lim = i32_min(le, i + SYN_DET_MD_LINK_MAX_SCAN), close_b = IDX_NONE;
            for (i32 q = i + 1; q < lim; ++q) {
                if (d[q] == ']') {
                    close_b = q;
                    break;
                }
            }
            if (close_b > i + 1 && close_b + 2 < le && d[close_b + 1] == '(') {
                i32 ulim = i32_min(le, close_b + SYN_DET_MD_LINK_MAX_SCAN);
                for (i32 q = close_b + 2; q < ulim; ++q) {
                    if (d[q] == ' ' || d[q] == '\t') break;
                    if (d[q] == ')' && q > close_b + 2) {
                        pts += SYN_W_HIGH;
                        i = q;
                        break;
                    }
                }
            }
        } else if (d[i] == '*' && i + 2 < le && d[i + 1] == '*' && ascii_is_alnum(d[i + 2])) {
            i32 lim = i32_min(le, i + SYN_DET_MD_BOLD_MAX_SCAN);
            for (i32 q = i + 2; q + 1 < lim; ++q) {
                if (d[q] == '*' && d[q + 1] == '*' && ascii_is_alnum(d[q - 1])) {
                    pts += SYN_W_MED;
                    i = q + 1;
                    break;
                }
            }
        }
    }
    return pts;
}

static void syn_analyze_prose_and_md(const u8 *d, i32 len, SynProseStats *out_st, i32 *out_md) {
    SynProseStats st;
    mem_zero(&st, sizeof(st));
    i32 md_score = 0, h1_pts = 0, heading_pts = 0, bullet_cnt = 0, olist_cnt = 0, quote_pts = 0, inline_pts = 0;
    b32 in_fence = 0;
    u8 fence_ch = 0;
    i32 fence_len = 0, pos = 0;

    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 ls = 0, le = 0;
        syn_next_line(d, len, &pos, &ls, &le);

        u8 fch = 0;
        i32 flen = 0;
        if (syn_is_md_fence_line(d, ls, le, &fch, &flen)) {
            if (!in_fence) {
                in_fence = 1;
                fence_ch = fch;
                fence_len = flen;
                md_score += SYN_W_DECISIVE;
            } else if (fch == fence_ch && flen >= fence_len) {
                in_fence = 0;
            }
            continue;
        }
        if (in_fence || ls >= le) continue;

        i32 mp = ls, indent = 0;
        while (mp < le && d[mp] == ' ' && indent < SYN_DET_MD_BULLET_IND_MAX) {
            mp++;
            indent++;
        }
        if (mp < le) {
            if (indent <= SYN_DET_MD_INDENT_MAX && d[mp] == '#') {
                i32 h = 0;
                while (mp + h < le && d[mp + h] == '#' && h <= SYN_DET_MD_HEADING_MAX) h++;
                if (h >= 1 && h <= SYN_DET_MD_HEADING_MAX && mp + h + 1 < le &&
                    d[mp + h] == ' ' && ascii_is_alnum(d[mp + h + 1])) {
                    if (h == 1) {
                        if (h1_pts == 0) h1_pts = SYN_W_HIGH;
                    } else {
                        heading_pts = i32_min(heading_pts + SYN_W_HIGH, SYN_DET_MD_HEADING_CAP);
                    }
                }
            } else if ((d[mp] == '-' || d[mp] == '*' || d[mp] == '+') && mp + 2 < le && d[mp + 1] == ' ') {
                i32 after = mp + 2;
                if (after + SYN_DET_MD_CHECKBOX_LEN < le && d[after] == '[' &&
                    (d[after + 1] == ' ' || d[after + 1] == 'x' || d[after + 1] == 'X') &&
                    d[after + 2] == ']' && d[after + SYN_DET_MD_CHECKBOX_LEN] == ' ') {
                    md_score += SYN_W_STRONG;
                } else if (d[after] != ' ' && d[after] != '\t') bullet_cnt++;
            } else if (indent <= SYN_DET_MD_INDENT_MAX && d[mp] == '>' && mp + 2 < le &&
                       d[mp + 1] == ' ' && d[mp + 2] != ' ') {
                quote_pts = i32_min(quote_pts + SYN_W_MED, SYN_DET_MD_QUOTE_CAP);
            } else if (indent <= SYN_DET_MD_INDENT_MAX && ascii_is_digit(d[mp])) {
                i32 q = mp;
                while (q < le && ascii_is_digit(d[q])) q++;
                if (q + 2 < le && d[q] == '.' && d[q + 1] == ' ' && d[q + 2] != ' ') olist_cnt++;
            } else if (d[mp] == '|') {
                i32 dashes = 0, pipes = 0;
                b32 bad = 0;
                for (i32 q = mp; q < le; ++q) {
                    u8 ch = d[q];
                    if (ch == '-') dashes++;
                    else if (ch == '|') pipes++;
                    else if (ch != ' ' && ch != '\t' && ch != ':') bad = 1;
                }
                if (!bad && pipes >= 2 && dashes >= SYN_DET_MD_HR_MIN) md_score += SYN_W_DECISIVE;
            }
            inline_pts = i32_min(inline_pts + syn_score_md_inline(d, ls, le), SYN_DET_MD_INLINE_CAP);
        }

        i32 line_plain = 0, line_strong = 0, p = ls;
        for (i32 iter = 0; iter < le - ls && p < le; ++iter) {
            u8 c = d[p];
            if (syn_is_ident_start(c)) {
                i32 w0 = p;
                p = syn_scan_ident(d, le, p);
                i32 wlen = p - w0;
                if (wlen >= 2) {
                    st.total_words++;
                    if (syn_is_plain_prose_word(d + w0, wlen)) {
                        st.plain_words++;
                        line_plain++;
                        if (p < le && (d[p] == '.' || d[p] == '?' || d[p] == '!') &&
                            (p + 1 >= le || d[p + 1] == ' ' || d[p + 1] == '\t')) st.prose_sentences++;
                    }
                }
                continue;
            }
            if (c == ';' || c == '{' || c == '}') {
                st.code_punct++;
                st.strong_code_punct++;
                line_strong++;
            } else if ((c == '=' || c == '!' || c == '<' || c == '>' || c == ':' || c == '&' || c == '|') &&
                       p + 1 < le && (d[p + 1] == '=' || d[p + 1] == '>' || d[p + 1] == ':' ||
                                      d[p + 1] == '&' || d[p + 1] == '|')) {
                st.code_punct++;
                st.strong_code_punct++;
                line_strong++;
                p++;
            } else if (c == '(' || c == ')' || c == '[' || c == ']' ||
                       c == '=' || c == '<' || c == '>' || c == '\\' || c == '^' || c == '~') {
                st.code_punct++;
            }
            p++;
        }
        if (line_plain >= SYN_DET_PROSE_LINE_WORDS && line_strong == 0) st.prose_lines++;
    }

    if (st.total_words >= SYN_DET_PROSE_MIN_WORDS &&
        st.plain_words * SYN_DET_PROSE_PCT_BASE >= st.total_words * SYN_DET_PROSE_PCT_HEAVY &&
        st.strong_code_punct == 0 && st.code_punct * SYN_DET_PROSE_PUNCT_DIV <= st.total_words &&
        (st.prose_lines >= 1 || st.prose_sentences >= 1)) st.is_prose_heavy = 1;
    if (st.total_words >= SYN_DET_PROSE_LIKE_WORDS &&
        st.plain_words * SYN_DET_PROSE_PCT_BASE >= st.total_words * SYN_DET_PROSE_PCT_LIKE &&
        st.strong_code_punct * SYN_DET_PROSE_LIKE_SDIV <= st.total_words &&
        st.code_punct * SYN_DET_PROSE_LIKE_PDIV <= st.total_words &&
        (st.prose_lines >= 1 || st.prose_sentences >= 1)) st.is_prose_like = 1;

    md_score += i32_min(h1_pts + heading_pts, SYN_DET_MD_HEADING_CAP);
    if (bullet_cnt >= 1) md_score += i32_min(bullet_cnt * SYN_DET_MD_BULLET_STEP, SYN_DET_MD_BULLET_CAP);
    if (olist_cnt >= SYN_DET_MD_OLIST_MIN) md_score += i32_min(olist_cnt * SYN_DET_MD_OLIST_STEP, SYN_DET_MD_OLIST_CAP);
    md_score += quote_pts + inline_pts;
    *out_st = st;
    *out_md = md_score;
}

/* ---- YAML & Structural SQL Matchers ---- */

static b32 syn_looks_like_yaml(const u8 *d, i32 len) {
    b32 doc_sep = 0;
    i32 kv_lines = 0, list_lines = 0, other_lines = 0, pos = 0;
    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 ls = 0, end = 0;
        syn_next_line(d, len, &pos, &ls, &end);
        while (end > ls && (d[end - 1] == ' ' || d[end - 1] == '\t')) end--;
        i32 p = ls;
        while (p < end && d[p] == ' ') p++;
        if (p >= end || d[p] == '#') continue;
        if (end - p == SYN_MIN_TRIPLE_LEN && SYN_AT(d, end, p, "---")) {
            doc_sep = 1;
            continue;
        }
        if (d[p] == '-' && p + 2 <= end && d[p + 1] == ' ') {
            list_lines++;
            continue;
        }
        if (syn_is_ident_start(d[p])) {
            i32 k = p;
            while (k < end && (ascii_is_alnum(d[k]) || d[k] == '_' || d[k] == '-' || d[k] == '.')) k++;
            if (k > p && k < end && d[k] == ':' && (k + 1 >= end || d[k + 1] == ' ' || d[k + 1] == '\t')) {
                if (syn_line_has_char(d, end, k + 1, ';') || syn_line_has_char(d, end, k + 1, '{')) return 0;
                i32 vwords = 0;
                for (i32 q = k + 1; q < end; ++q) {
                    if (ascii_is_alpha(d[q]) && (q == k + 1 || !ascii_is_alpha(d[q - 1]))) vwords++;
                }
                if (vwords >= SYN_DET_YAML_PROSE_WORDS && d[end - 1] == '.') other_lines++;
                else kv_lines++;
                continue;
            }
        }
        other_lines++;
    }
    if (doc_sep && kv_lines >= 1 && other_lines == 0) return 1;
    return kv_lines >= SYN_DET_YAML_MIN_KV && other_lines == 0 && kv_lines >= list_lines;
}

static b32 syn_sql_ident_after(const u8 *d, i32 len, i32 pos) {
    i32 nm0 = syn_skip_hws(d, len, pos);
    if (nm0 >= len) return 0;
    if (d[nm0] == '"' || d[nm0] == '`') return 1;
    if (!syn_is_ident_start(d[nm0])) return 0;
    i32 nm1 = syn_scan_ident(d, len, nm0);
    return !syn_is_english_stopword(d + nm0, nm1 - nm0);
}

static b32 syn_sql_check_select_from(const u8 *d, i32 len, i32 pos) {
    i32 p = pos, items = 0, plain_run = 0;
    b32 first_tok = 1;
    for (i32 tok = 0; tok < SYN_DET_SQL_MAX_SCAN_TOKS && p < len; ++tok) {
        while (p < len && ascii_is_space(d[p])) p++;
        if (p >= len || d[p] == ';') return 0;
        u8 c = d[p];
        if (syn_is_ident_start(c)) {
            i32 w0 = p;
            p = syn_scan_ident(d, len, p);
            i32 wlen = p - w0;
            if (syn_cmp_word(d + w0, wlen, "from", 1) == 0) {
                if (items < 1) return 0;
                i32 t0 = p;
                while (t0 < len && ascii_is_space(d[t0])) t0++;
                if (t0 >= len) return 0;
                if (d[t0] == '(' || d[t0] == '`' || d[t0] == '"') return 1;
                if (!syn_is_ident_start(d[t0])) return 0;
                i32 t1 = syn_scan_ident(d, len, t0);
                if (syn_is_english_stopword(d + t0, t1 - t0)) return 0;
                i32 after = syn_skip_hws(d, len, (t1 < len && d[t1] == '.') ? syn_scan_ident(d, len, t1 + 1) : t1);
                if (after >= len || d[after] == '\n' || d[after] == '\r' ||
                    d[after] == ';' || d[after] == ',' || d[after] == ')') return 1;
                if (syn_is_ident_start(d[after])) {
                    i32 a1 = 0, a2 = 0;
                    (void)syn_next_ident_ch(d, len, after, &a1, &a2);
                    if (syn_is_sql_clause_kw(d + after, a1 - after)) return 1;
                    if (a2 >= len || d[a2] == '\n' || d[a2] == '\r' || d[a2] == ';' || d[a2] == ',') {
                        return !syn_is_english_stopword(d + after, a1 - after);
                    }
                    if (syn_is_ident_start(d[a2])) {
                        i32 a3 = syn_scan_ident(d, len, a2);
                        return syn_is_sql_clause_kw(d + a2, a3 - a2);
                    }
                }
                return 0;
            }
            if (first_tok && syn_is_english_stopword(d + w0, wlen)) return 0;
            first_tok = 0;
            items++;
            if (syn_is_sql_sel_mod(d + w0, wlen)) plain_run = 0;
            else if (++plain_run >= SYN_DET_SQL_MAX_PLAIN_RUN) return 0;
        } else {
            first_tok = 0;
            plain_run = 0;
            if (c == '*' || ascii_is_digit(c)) items++;
            p++;
        }
    }
    return 0;
}

/* ---- Table-Driven + Contextual Word Scorer ---- */

enum {
    SYN_WR_STRUCT = 1u << 0,
    SYN_WR_AT_W1  = 1u << 1,
    SYN_WR_CI     = 1u << 2,
};

typedef struct {
    const char *word;
    const char *fol;
    SynLang     lang;
    u8          weight;
    u8          flags;
} SynWordRule;

#define SYN_WR(w, f, l, wt, fl) { (w), (f), (l), (u8)(wt), (u8)(fl) }

static const SynWordRule kSynWordRules[] = {
    SYN_WR("primary|foreign",             "key",                          SYN_LANG_SQL,    SYN_W_HIGH,     SYN_WR_STRUCT | SYN_WR_CI),
    SYN_WR("inner|left|right|outer|cross", "join ",                       SYN_LANG_SQL,    SYN_W_HIGH,     SYN_WR_STRUCT | SYN_WR_CI),
    SYN_WR("values",                      "(",                            SYN_LANG_SQL,    SYN_W_HIGH,     SYN_WR_STRUCT | SYN_WR_CI),
    SYN_WR("std",                         "::",                           SYN_LANG_CPP,    SYN_W_DECISIVE, SYN_WR_STRUCT | SYN_WR_AT_W1),
    SYN_WR("template|vector",             "<",                            SYN_LANG_CPP,    SYN_W_STRONG,   SYN_WR_STRUCT),
    SYN_WR("print|range",                 "(",                            SYN_LANG_PYTHON, SYN_W_MED,      0),
    SYN_WR("self",                        ".",                            SYN_LANG_PYTHON, SYN_W_HIGH,     SYN_WR_STRUCT | SYN_WR_AT_W1),
    SYN_WR("pub",                         "fn |struct |enum |trait |use ", SYN_LANG_RUST,  SYN_W_STRONG,   SYN_WR_STRUCT),
    SYN_WR("use",                         "std::|crate::",                SYN_LANG_RUST,   SYN_W_DECISIVE, SYN_WR_STRUCT),
    SYN_WR("println",                     "!",                            SYN_LANG_RUST,   SYN_W_DECISIVE, SYN_WR_STRUCT),
    SYN_WR("Vec|Option|Result",           "<",                            SYN_LANG_RUST,   SYN_W_STRONG,   SYN_WR_STRUCT),
    SYN_WR("console",                     ".log",                         SYN_LANG_JS,     SYN_W_DECISIVE, SYN_WR_STRUCT | SYN_WR_AT_W1),
    SYN_WR("document|window",             ".",                            SYN_LANG_JS,     SYN_W_STRONG,   SYN_WR_STRUCT | SYN_WR_AT_W1),
    SYN_WR("System",                      ".out",                         SYN_LANG_JAVA,   SYN_W_DECISIVE, SYN_WR_STRUCT | SYN_WR_AT_W1),
    SYN_WR("public",                      "class |static ",               SYN_LANG_JAVA,   SYN_W_STRONG,   SYN_WR_STRUCT),
    SYN_WR("using",                       "System",                       SYN_LANG_CSHARP, SYN_W_DECISIVE, SYN_WR_STRUCT),
    SYN_WR("Console",                     ".Write",                       SYN_LANG_CSHARP, SYN_W_DECISIVE, SYN_WR_STRUCT | SYN_WR_AT_W1),
    SYN_WR("async",                       "Task",                         SYN_LANG_CSHARP, SYN_W_STRONG,   SYN_WR_STRUCT),
    SYN_WR("section",                     ".",                            SYN_LANG_ASM,    SYN_W_DECISIVE, SYN_WR_STRUCT | SYN_WR_CI),
    SYN_WR("if",                          "[",                            SYN_LANG_SHELL,  SYN_W_STRONG,   SYN_WR_STRUCT),
    SYN_WR("or_return|or_else|or_break|or_continue", "",                  SYN_LANG_ODIN,   SYN_W_DECISIVE, SYN_WR_STRUCT),
    SYN_WR("bit_set",                     "[",                            SYN_LANG_ODIN,   SYN_W_DECISIVE, SYN_WR_STRUCT),
    SYN_WR("transmute",                   "(",                            SYN_LANG_ODIN,   SYN_W_DECISIVE, SYN_WR_STRUCT),
    SYN_WR("auto_cast",                   " |\t",                         SYN_LANG_ODIN,   SYN_W_DECISIVE, SYN_WR_STRUCT | SYN_WR_AT_W1),
    SYN_WR("rawptr|cstring",              "",                             SYN_LANG_ODIN,   SYN_W_STRONG,   SYN_WR_STRUCT),
};

#undef SYN_WR

static b32 syn_score_word_table(const u8 *d, i32 len, i32 w0, i32 w1, i32 next,
                                i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT]) {
    i32 wlen = w1 - w0;
    for (isize r = 0; r < (isize)countof(kSynWordRules); ++r) {
        const SynWordRule *wr = &kSynWordRules[r];
        b32 ci = (wr->flags & SYN_WR_CI) != 0u;
        if (!syn_word_in_alts(d + w0, wlen, wr->word, ci)) continue;
        i32 fpos = (wr->flags & SYN_WR_AT_W1) ? w1 : next;
        if (wr->fol[0] && !syn_starts_any(d, len, fpos, wr->fol, ci, 0)) continue;
        if (wr->flags & SYN_WR_STRUCT) syn_add_struct(scores, structural, wr->lang, wr->weight);
        else scores[wr->lang] += wr->weight;
        return 1;
    }
    return 0;
}

static b32 syn_score_sql_ctx(const u8 *d, i32 len, i32 w0, i32 w1, i32 next, b32 at_stmt_start,
                             i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT]) {
    i32 wlen = w1 - w0;
    if (at_stmt_start && syn_cmp_word(d + w0, wlen, "select", 1) == 0) {
        if (syn_sql_check_select_from(d, len, w1)) syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
        return 1;
    }
    if (syn_word_in_alts(d + w0, wlen, "create|alter|drop", 1) &&
        syn_starts_any(d, len, next, "table |index |view |unique |temp |temporary ", 1, 0)) {
        if (syn_sql_ident_after(d, len, syn_scan_ident(d, len, next))) {
            syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
        }
        return 1;
    }
    if ((syn_cmp_word(d + w0, wlen, "insert", 1) == 0 && SYN_AT_CI(d, len, next, "into ")) ||
        (at_stmt_start && syn_cmp_word(d + w0, wlen, "delete", 1) == 0 && SYN_AT_CI(d, len, next, "from "))) {
        if (syn_sql_ident_after(d, len, next + SYN_MIN_HTML_CMT_LEN)) {
            syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
        }
        return 1;
    }
    if (at_stmt_start && syn_cmp_word(d + w0, wlen, "update", 1) == 0) {
        i32 t1 = 0, s0 = 0;
        if (syn_next_ident_ch(d, len, next, &t1, &s0) != 0u &&
            !syn_is_english_stopword(d + next, t1 - next) && SYN_AT_CI(d, len, s0, "set ")) {
            i32 c0 = syn_skip_hws(d, len, s0 + SYN_MIN_TRIPLE_LEN);
            if (syn_next_ident_ch(d, len, c0, 0, 0) == '=') {
                syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
            }
        }
        return 1;
    }
    if (syn_word_in_alts(d + w0, wlen, "order|group", 1) &&
        SYN_AT_CI(d, len, next, "by ") && (scores[SYN_LANG_SQL] > 0 || (d[w0] >= 'A' && d[w0] <= 'Z'))) {
        scores[SYN_LANG_SQL] += SYN_W_HIGH;
        return 1;
    }
    if (syn_cmp_word(d + w0, wlen, "where", 1) == 0) {
        i32 c1 = 0;
        u8 op = syn_next_ident_ch(d, len, next, &c1, 0);
        if (c1 > next && !syn_is_english_stopword(d + next, c1 - next) &&
            (op == '=' || op == '<' || op == '>' || op == '!')) scores[SYN_LANG_SQL] += SYN_W_HIGH;
        return 1;
    }
    return 0;
}

static void syn_score_word_ctx(const u8 *d, i32 len, i32 w0, i32 w1, b32 at_line_start, b32 at_stmt_start,
                               i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT]) {
    i32 wlen = w1 - w0;
    i32 next = syn_skip_hws(d, len, w1);
    u8 nc = (next < len) ? d[next] : 0u;

    if (syn_score_word_table(d, len, w0, w1, next, scores, structural)) return;
    if (syn_score_sql_ctx(d, len, w0, w1, next, at_stmt_start, scores, structural)) return;

    if (syn_cmp_word(d + w0, wlen, "const", 0) == 0) {
        if (nc == '{' || nc == '[') {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
            return;
        }
        i32 n1 = 0, af = 0;
        u8 ac = syn_next_ident_ch(d, len, next, &n1, &af);
        if (n1 > next) {
            if (syn_is_c_prim_word(d + next, n1 - next)) {
                syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
                return;
            }
            if ((ac == '=' && (af + 1 >= len || d[af + 1] != '=')) || ac == ':') {
                syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
                return;
            }
        }
    }

    if (syn_cmp_word(d + w0, wlen, "typedef", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_STRONG);
        return;
    }
    if (syn_cmp_word(d + w0, wlen, "static", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 n1 = syn_scan_ident(d, len, next);
        if (syn_cmp_word(d + next, n1 - next, "inline", 0) == 0 || syn_is_c_prim_word(d + next, n1 - next)) {
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_STRONG);
        }
        return;
    }
    if (syn_is_c_prim_word(d + w0, wlen) || syn_is_c_qual_word(d + w0, wlen)) {
        if (nc == '*' || (syn_cmp_word(d + w0, wlen, "struct", 0) == 0 && nc == '{')) {
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 n1 = 0;
            u8 ac = syn_next_ident_ch(d, len, next, &n1, 0);
            if (syn_cmp_word(d + w0, wlen, "int", 0) == 0 && syn_cmp_word(d + next, n1 - next, "main", 0) == 0) {
                syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_DECISIVE);
            } else if (syn_is_c_qual_word(d + w0, wlen) && syn_is_c_prim_word(d + next, n1 - next)) {
                syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
            } else if (syn_cmp_word(d + w0, wlen, "struct", 0) == 0 &&
                       !syn_is_english_stopword(d + next, n1 - next) &&
                       (ac == '{' || ac == '*' || ac == ';')) {
                syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
            }
        }
        return;
    }

    if (syn_cmp_word(d + w0, wlen, "def", 0) == 0 && syn_next_ident_ch(d, len, next, 0, 0) == '(') {
        syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_DECISIVE);
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "from", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 p = next;
        while (p < len && (ascii_is_alnum(d[p]) || d[p] == '_' || d[p] == '.')) p++;
        if (SYN_AT(d, len, syn_skip_hws(d, len, p), "import ")) {
            syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_DECISIVE);
        }
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "import", 0) == 0) {
        if (syn_starts_any(d, len, next, "java.|javax.", 0, 0)) {
            syn_add_struct(scores, structural, SYN_LANG_JAVA, SYN_W_DECISIVE);
        } else if (syn_starts_any(d, len, next, "\"core:|\"vendor:|\"base:", 0, 0)) {
            syn_add_struct(scores, structural, SYN_LANG_ODIN, SYN_W_DECISIVE + SYN_W_STRONG);
        } else if (nc == '"' || nc == '(') {
            syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_STRONG);
        } else if (nc == '{' || nc == '*') {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 a = 0;
            u8 ac = syn_next_ident_ch(d, len, next, 0, &a);
            if (syn_starts_any(d, len, a, "\"core:|\"vendor:|\"base:", 0, 0)) {
                syn_add_struct(scores, structural, SYN_LANG_ODIN, SYN_W_DECISIVE + SYN_W_STRONG);
            } else if (SYN_AT(d, len, a, "from ")) {
                syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
            } else if (!syn_line_has_char(d, len, w1, ';') &&
                       (ac == 0u || ac == '\n' || ac == '\r' || ac == ',' || ac == '.' || SYN_AT(d, len, a, "as "))) {
                syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_HIGH);
            }
        }
    } else if (at_line_start && syn_word_in_alts(d + w0, wlen, "for|elif|while|class", 0) &&
               syn_line_ends_with_colon(d, len, w1)) {
        syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_HIGH);
    } else if (syn_cmp_word(d + w0, wlen, "fn", 0) == 0) {
        u8 ac = syn_next_ident_ch(d, len, next, 0, 0);
        if (ac == '(' || ac == '<') syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "let", 0) == 0) {
        i32 af = 0;
        if (SYN_AT(d, len, next, "mut ")) syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_DECISIVE);
        else if (syn_next_ident_ch(d, len, next, 0, &af) == '=' && (af + 1 >= len || d[af + 1] != '=')) {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_MED);
        }
    } else if (syn_cmp_word(d + w0, wlen, "function", 0) == 0) {
        if (nc == '(' || syn_next_ident_ch(d, len, next, 0, 0) == '(') {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        }
    } else if (syn_cmp_word(d + w0, wlen, "interface", 0) == 0 && next < len && d[next] >= 'A' && d[next] <= 'Z') {
        i32 af = 0;
        u8 ac = syn_next_ident_ch(d, len, next, 0, &af);
        if (ac == '{' || SYN_AT(d, len, af, "extends ")) syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
    } else if (syn_cmp_word(d + w0, wlen, "export", 0) == 0) {
        if (nc == '{' || syn_starts_any(d, len, next, "default |const |function |class |interface |type ", 0, 0)) {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        } else if (at_stmt_start && next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_scan_ident(d, len, next);
            if (n1 < len && d[n1] == '=') syn_add_struct(scores, structural, SYN_LANG_SHELL, SYN_W_STRONG);
        }
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "package", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        u8 ac = syn_next_ident_ch(d, len, next, 0, 0);
        if (ac == 0u || ac == '\n' || ac == '\r') syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_STRONG);
        else if (ac == ';') syn_add_struct(scores, structural, SYN_LANG_JAVA, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "func", 0) == 0) {
        if (nc == '(' || syn_next_ident_ch(d, len, next, 0, 0) == '(') {
            syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_DECISIVE);
        }
    } else if (syn_cmp_word(d + w0, wlen, "fmt", 0) == 0 && w1 + 1 < len && d[w1] == '.') {
        if (d[w1 + 1] >= 'A' && d[w1 + 1] <= 'Z') syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_DECISIVE);
        else if (d[w1 + 1] >= 'a' && d[w1 + 1] <= 'z') syn_add_struct(scores, structural, SYN_LANG_ODIN, SYN_W_HIGH);
    } else if (syn_cmp_word(d + w0, wlen, "local", 0) == 0) {
        if (SYN_AT(d, len, next, "function ")) syn_add_struct(scores, structural, SYN_LANG_LUA, SYN_W_DECISIVE);
        else if (syn_next_ident_ch(d, len, next, 0, 0) == '=') syn_add_struct(scores, structural, SYN_LANG_LUA, SYN_W_HIGH);
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "module", 0) == 0 &&
               next < len && d[next] >= 'A' && d[next] <= 'Z') {
        i32 af = 0;
        u8 ac = syn_next_ident_ch(d, len, next, 0, &af);
        if (SYN_AT(d, len, af, "where") || ac == '(') syn_add_struct(scores, structural, SYN_LANG_HASKELL, SYN_W_DECISIVE);
    } else if (syn_cmp_word(d + w0, wlen, "deriving", 0) == 0 &&
               (nc == '(' || (next < len && d[next] >= 'A' && d[next] <= 'Z'))) {
        syn_add_struct(scores, structural, SYN_LANG_HASKELL, SYN_W_DECISIVE);
    } else if (at_stmt_start && syn_cmp_word(d + w0, wlen, "then", 0) == 0 &&
               (scores[SYN_LANG_SHELL] > 0 || (w0 > 0 && d[w0 - 1] == ';'))) {
        syn_add_struct(scores, structural, SYN_LANG_SHELL, SYN_W_HIGH);
    } else if (at_stmt_start && syn_cmp_word(d + w0, wlen, "fi", 0) == 0 &&
               (next >= len || d[next] == '\n' || d[next] == '\r' || d[next] == ';')) {
        syn_add_struct(scores, structural, SYN_LANG_SHELL, SYN_W_HIGH);
    } else if (w1 < len && d[w1] == ':' && syn_is_css_prop_word(d + w0, wlen) &&
               syn_line_has_char(d, len, w1 + 1, ';')) {
        syn_add_struct(scores, structural, SYN_LANG_CSS, SYN_W_HIGH);
    }
}

/* ---- Extension, Fence Tag & Comment Prefix Lookups ---- */

static b32 syn_lookup_ext_table(const SynExtEntry *tab, isize count, Str key, SynLang *out) {
    for (isize i = 0; i < count; ++i) {
        if (str_eq_nocase(key, str_from_cstr(tab[i].ext))) {
            *out = tab[i].lang;
            return 1;
        }
    }
    return 0;
}

SynLang syn_lang_from_tag(Str tag) {
    if (!tag.data || tag.len <= 0) return SYN_LANG_PLAIN;
    tag = str_trim(tag);
    while (tag.len > 0 && tag.data[0] == '.') {
        tag.data++;
        tag.len--;
    }
    if (tag.len <= 0) return SYN_LANG_PLAIN;
    SynLang lang = SYN_LANG_PLAIN;
    if (syn_lookup_ext_table(kSynExtTable, countof(kSynExtTable), tag, &lang)) return lang;
    if (syn_lookup_ext_table(kSynTagAliases, countof(kSynTagAliases), tag, &lang)) return lang;
    if (syn_v2_lookup_ext(tag, &lang) || syn_v2_lookup_tag(tag, &lang)) return lang;
    return SYN_LANG_PLAIN;
}

SynLang syn_detect_lang_by_path(Str path, Str sample) {
    if (path.data && path.len > 0) {
        isize base_start = 0;
        for (isize i = 0; i < path.len; ++i) {
            if (path.data[i] == '/' || path.data[i] == '\\') base_start = i + 1;
        }
        Str base = str_slice(path, base_start, path.len);
        SynLang lang = SYN_LANG_PLAIN;
        if (syn_v2_detect_basename(base, &lang)) return lang;
        isize last_dot = IDX_NONE;
        for (isize i = 0; i < base.len; ++i) {
            if (base.data[i] == '.') last_dot = i;
        }
        if (last_dot >= 0 && last_dot + 1 < base.len) {
            Str ext = str_slice(base, last_dot + 1, base.len);
            if (syn_lookup_ext_table(kSynExtTable, countof(kSynExtTable), ext, &lang) ||
                syn_v2_lookup_ext(ext, &lang)) return lang;
        }
    }
    return syn_detect_lang(sample);
}

Str syn_line_comment_prefix(SynLang lang) {
    Str v2 = syn_v2_comment_prefix(lang);
    if (v2.len > 0) return v2;
    switch (lang) {
    case SYN_LANG_PYTHON:
    case SYN_LANG_SHELL:
    case SYN_LANG_INI:
    case SYN_LANG_TOML:
    case SYN_LANG_CSV:
    case SYN_LANG_TSV:
    case SYN_LANG_ORG:
    case SYN_LANG_PLAIN:
        return STR("# ");
    case SYN_LANG_SQL:
    case SYN_LANG_LUA:
    case SYN_LANG_HASKELL:
        return STR("-- ");
    case SYN_LANG_ASM:
    case SYN_LANG_LISP:
        return STR("; ");
    case SYN_LANG_MARKDOWN:
        return STR("> ");
    case SYN_LANG_RST:
        return STR(".. ");
    case SYN_LANG_LATEX:
        return STR("% ");
    default:
        return STR("// ");
    }
}

/* ---- Lightweight Bounded Markup Tokenizer (Org, AsciiDoc, reStructuredText, LaTeX) ---- */

static b32 syn_is_rst_adorn_char(u8 c) {
    return (c == '=' || c == '-' || c == '~' || c == '^' ||
            c == '"' || c == '#' || c == '*' || c == '+') ? 1 : 0;
}

static b32 syn_line_is_repeat(const u8 *d, i32 s, i32 e, i32 min_len, b32 (*pred)(u8)) {
    while (e > s && (d[e - 1] == ' ' || d[e - 1] == '\t')) e--;
    if (e - s < min_len || !pred(d[s])) return 0;
    for (i32 p = s + 1; p < e; ++p) {
        if (d[p] != d[s]) return 0;
    }
    return 1;
}

static b32 syn_is_adoc_delim_char(u8 c) {
    return (c == '-' || c == '=' || c == '.' || c == '*' || c == '/') ? 1 : 0;
}

static i32 syn_tokenize_extra_markup(const u8 *d, i32 len, SynLang lang, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 pos = 0;
    for (i32 iter = 0; iter < len && pos < len && out_n < max_spans; ++iter) {
        i32 ls = 0;
        i32 le = 0;
        syn_next_line(d, len, &pos, &ls, &le);
        i32 p = syn_skip_hws(d, le, ls);
        if (p >= le) continue;

        if (lang == SYN_LANG_ORG) {
            if (p == ls && d[p] == '*') {
                i32 h = p;
                while (h < le && d[h] == '*' && h - p < SYN_DET_MD_HEADING_MAX) h++;
                if (h < le && (d[h] == ' ' || d[h] == '\t')) {
                    syn_push_span(out, &out_n, max_spans, ls, le, SYN_FUNC, len);
                    continue;
                }
            } else if (d[p] == '#') {
                SynTokKind k = (p + 1 < le && d[p + 1] == '+') ? SYN_PREPROC : SYN_COMMENT;
                syn_push_span(out, &out_n, max_spans, p, le, k, len);
                continue;
            }
        } else if (lang == SYN_LANG_ASCIIDOC) {
            if (p == ls && d[p] == '=') {
                i32 h = p;
                while (h < le && d[h] == '=' && h - p < SYN_DET_MD_HEADING_MAX) h++;
                if (h < le && (d[h] == ' ' || d[h] == '\t')) {
                    syn_push_span(out, &out_n, max_spans, ls, le, SYN_FUNC, len);
                    continue;
                }
            } else if (d[p] == '/' && p + 1 < le && d[p + 1] == '/') {
                syn_push_span(out, &out_n, max_spans, p, le, SYN_COMMENT, len);
                continue;
            } else if (d[p] == ':' || (d[p] == '[' && d[le - 1] == ']')) {
                syn_push_span(out, &out_n, max_spans, p, le, SYN_PREPROC, len);
                continue;
            } else if (syn_line_is_repeat(d, p, le, SYN_MIN_HTML_CMT_LEN, syn_is_adoc_delim_char)) {
                syn_push_span(out, &out_n, max_spans, p, le, SYN_PUNCT, len);
                continue;
            }
        } else if (lang == SYN_LANG_RST) {
            if (d[p] == '.' && p + 2 < le && d[p + 1] == '.' && d[p + 2] == ' ') {
                b32 is_dir = 0;
                for (i32 q = p + SYN_MIN_TRIPLE_LEN; q + 1 < le; ++q) {
                    if (d[q] == ':' && d[q + 1] == ':') {
                        is_dir = 1;
                        break;
                    }
                }
                syn_push_span(out, &out_n, max_spans, p, le, is_dir ? SYN_PREPROC : SYN_COMMENT, len);
                continue;
            } else if (p == ls && syn_line_is_repeat(d, ls, le, SYN_MIN_TRIPLE_LEN, syn_is_rst_adorn_char)) {
                syn_push_span(out, &out_n, max_spans, ls, le, SYN_FUNC, len);
                continue;
            }
        }

        for (i32 q = p; q < le && out_n < max_spans; ) {
            if (lang == SYN_LANG_ORG && d[q] == '[' && q + 1 < le && d[q + 1] == '[') {
                i32 e = syn_scan_delim2(d, le, q + 2, ']', ']');
                syn_push_span(out, &out_n, max_spans, q, e, SYN_STRING, len);
                q = e;
            } else if (d[q] == '`' || (lang == SYN_LANG_ORG && (d[q] == '~' || d[q] == '='))) {
                u8 ch = d[q];
                i32 e = q + 1;
                while (e < le && d[e] != ch) e++;
                if (e < le) {
                    e++;
                    syn_push_span(out, &out_n, max_spans, q, e, SYN_STRING, len);
                    q = e;
                } else {
                    q++;
                }
            } else {
                q++;
            }
        }
    }
    return out_n;
}
