#pragma once

/*
 * app/note_syntax_ext.h — Extension Detection, Comment Prefixes & Prose/Code Detector Helpers.
 * Included by app/note_syntax.c to keep every translation unit compact and modular.
 */

#include "app/note_syntax.h"

enum {
    SYN_DET_MD_HEADING_MAX    = 6,
    SYN_DET_MD_INDENT_MAX     = 3,
    SYN_DET_MD_BULLET_IND_MAX = 4,
    SYN_DET_MD_FENCE_MIN      = 3,
    SYN_DET_MD_HR_MIN         = 3,
    SYN_DET_MD_BULLET_STEP    = 3,
    SYN_DET_MD_OLIST_STEP     = 2,
    SYN_DET_MD_OLIST_MIN      = 3,
    SYN_DET_MD_OLIST_CAP      = 8,
    SYN_DET_MD_BULLET_CAP     = 12,
    SYN_DET_MD_HEADING_CAP    = 12,
    SYN_DET_MD_QUOTE_CAP      = 8,
    SYN_DET_MD_INLINE_CAP     = 8,
    SYN_DET_MD_CHECKBOX_LEN   = 3,
    SYN_DET_MD_LINK_MAX_SCAN  = 128,
    SYN_DET_MD_BOLD_MAX_SCAN  = 64,
    SYN_DET_PROSE_MIN_WORDS   = 6,
    SYN_DET_PROSE_LIKE_WORDS  = 12,
    SYN_DET_PROSE_PCT_HEAVY   = 80,
    SYN_DET_PROSE_PCT_LIKE    = 75,
    SYN_DET_PROSE_PCT_BASE    = 100,
    SYN_DET_PROSE_LINE_WORDS  = 5,
    SYN_DET_PROSE_PUNCT_DIV   = 8,
    SYN_DET_PROSE_LIKE_PDIV   = 5,
    SYN_DET_PROSE_LIKE_SDIV   = 10,
    SYN_DET_PROSE_CODE_MIN    = 14,
    SYN_DET_PROSE_LIKE_MIN    = 10,
    SYN_DET_YAML_MIN_KV       = 3,
    SYN_DET_YAML_PROSE_WORDS  = 8,
    SYN_DET_INI_MIN_KV_NOSEC  = 3,
    SYN_DET_SQL_MAX_SCAN_TOKS = 24,
    SYN_DET_SQL_MAX_PLAIN_RUN = 3,
};

enum {
    SYN_PB_C_INCLUDE    = 1u << 0,
    SYN_PB_C_PREPROC    = 1u << 1,
    SYN_PB_C_ARROW      = 1u << 2,
    SYN_PB_JS_STRICT_EQ = 1u << 3,
    SYN_PB_JS_ARROW     = 1u << 4,
    SYN_PB_GO_DECL      = 1u << 5,
    SYN_PB_HS_ARROW     = 1u << 6,
    SYN_PB_SH_SUB       = 1u << 7,
    SYN_PB_SH_VAR       = 1u << 8,
    SYN_PB_LUA_NEQ      = 1u << 9,
    SYN_PB_RUST_STR     = 1u << 10,
    SYN_PB_CMT_SLASH    = 1u << 11,
    SYN_PB_CMT_BLOCK    = 1u << 12,
    SYN_PB_ODIN_RANGE   = 1u << 13,
};

typedef struct {
    i32 total_words;
    i32 plain_words;
    i32 code_punct;
    i32 strong_code_punct;
    i32 prose_sentences;
    i32 prose_lines;
    b32 is_prose_heavy;
    b32 is_prose_like;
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
    { "html", SYN_LANG_HTML }, { "htm", SYN_LANG_HTML }, { "xml", SYN_LANG_HTML }, { "svg", SYN_LANG_HTML },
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
    { "odin", SYN_LANG_ODIN },
    { "toml", SYN_LANG_TOML },
    { "csv", SYN_LANG_CSV },
    { "tsv", SYN_LANG_TSV }, { "tab", SYN_LANG_TSV },
    { "txt", SYN_LANG_PLAIN }, { "log", SYN_LANG_PLAIN },
};

static const SynExtEntry kSynTagTable[] = {
    { "c", SYN_LANG_C }, { "h", SYN_LANG_C },
    { "cpp", SYN_LANG_CPP }, { "c++", SYN_LANG_CPP }, { "cxx", SYN_LANG_CPP }, { "cc", SYN_LANG_CPP },
    { "hpp", SYN_LANG_CPP }, { "hh", SYN_LANG_CPP }, { "hxx", SYN_LANG_CPP },
    { "py", SYN_LANG_PYTHON }, { "python", SYN_LANG_PYTHON }, { "pyw", SYN_LANG_PYTHON },
    { "rs", SYN_LANG_RUST }, { "rust", SYN_LANG_RUST },
    { "js", SYN_LANG_JS }, { "javascript", SYN_LANG_JS }, { "ts", SYN_LANG_JS }, { "typescript", SYN_LANG_JS },
    { "jsx", SYN_LANG_JS }, { "tsx", SYN_LANG_JS }, { "mjs", SYN_LANG_JS }, { "cjs", SYN_LANG_JS },
    { "sh", SYN_LANG_SHELL }, { "bash", SYN_LANG_SHELL }, { "zsh", SYN_LANG_SHELL },
    { "shell", SYN_LANG_SHELL }, { "fish", SYN_LANG_SHELL },
    { "go", SYN_LANG_GO }, { "golang", SYN_LANG_GO }, { "java", SYN_LANG_JAVA },
    { "cs", SYN_LANG_CSHARP }, { "csharp", SYN_LANG_CSHARP }, { "c#", SYN_LANG_CSHARP },
    { "sql", SYN_LANG_SQL },
    { "html", SYN_LANG_HTML }, { "htm", SYN_LANG_HTML }, { "xml", SYN_LANG_HTML }, { "svg", SYN_LANG_HTML },
    { "css", SYN_LANG_CSS }, { "scss", SYN_LANG_CSS }, { "less", SYN_LANG_CSS },
    { "json", SYN_LANG_JSON }, { "jsonl", SYN_LANG_JSON },
    { "asm", SYN_LANG_ASM }, { "s", SYN_LANG_ASM }, { "nasm", SYN_LANG_ASM },
    { "lua", SYN_LANG_LUA }, { "zig", SYN_LANG_ZIG },
    { "hs", SYN_LANG_HASKELL }, { "haskell", SYN_LANG_HASKELL },
    { "lisp", SYN_LANG_LISP }, { "elisp", SYN_LANG_LISP }, { "scheme", SYN_LANG_LISP },
    { "clojure", SYN_LANG_LISP }, { "lsp", SYN_LANG_LISP }, { "el", SYN_LANG_LISP },
    { "scm", SYN_LANG_LISP }, { "clj", SYN_LANG_LISP },
    { "diff", SYN_LANG_DIFF }, { "patch", SYN_LANG_DIFF },
    { "ini", SYN_LANG_INI }, { "cfg", SYN_LANG_INI }, { "conf", SYN_LANG_INI },
    { "yaml", SYN_LANG_INI }, { "yml", SYN_LANG_INI },
    { "md", SYN_LANG_MARKDOWN }, { "markdown", SYN_LANG_MARKDOWN },
    { "mdown", SYN_LANG_MARKDOWN }, { "mkd", SYN_LANG_MARKDOWN },
    { "odin", SYN_LANG_ODIN },
    { "toml", SYN_LANG_TOML },
    { "csv", SYN_LANG_CSV },
    { "tsv", SYN_LANG_TSV },
    { "txt", SYN_LANG_PLAIN }, { "text", SYN_LANG_PLAIN }, { "plain", SYN_LANG_PLAIN },
};

/* ---- Bounded Detector Lookup & Classification Helpers ---- */

static void syn_add_struct(i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT], SynLang lang, i32 w) {
    scores[lang] += w;
    structural[lang] = 1;
}

static i32 syn_lookup_detect_word(const u8 *w, i32 wlen) {
    if (wlen <= 0 || wlen > SYN_MAX_IDENT_LEN) return -1;
    i32 lo = 0;
    i32 hi = (i32)countof(kDetectWords);
    for (i32 step = 0; step < SYN_MAX_KW_STEPS && lo < hi; ++step) {
        i32 mid = lo + (hi - lo) / 2;
        i32 cmp = syn_cmp_word(w, wlen, kDetectWords[mid].word, 1);
        if (cmp == 0) {
            u8 ru = kDetectWords[mid].req_upper;
            if (ru == 1u && !(w[0] >= 'A' && w[0] <= 'Z')) return -1;
            if (ru == 0u && (w[0] >= 'A' && w[0] <= 'Z')) return -1;
            return mid;
        }
        if (cmp < 0) hi = mid;
        else lo = mid + 1;
    }
    return -1;
}

static b32 syn_is_ambiguous_detect_word(const u8 *w, i32 wlen) {
    static const char *const kAmbWords[] = {
        "chan", "curl", "defer", "deriving", "echo", "fi", "from", "function",
        "git", "implements", "lambda", "none", "package", "select", "template",
        "undefined", "where",
    };
    SynWordList wl = { kAmbWords, (i32)countof(kAmbWords) };
    return syn_wlist_contains(wl, w, wlen, 1);
}

static b32 syn_is_english_stopword(const u8 *w, i32 wlen) {
    static const char *const kStop[] = {
        "a", "an", "and", "are", "be", "can", "do", "for", "have", "her", "his",
        "in", "is", "it", "its", "my", "of", "on", "or", "our", "should", "that",
        "the", "their", "them", "these", "they", "this", "those", "to", "was",
        "we", "were", "will", "with", "you", "your",
    };
    SynWordList wl = { kStop, (i32)countof(kStop) };
    return syn_wlist_contains(wl, w, wlen, 1);
}

static b32 syn_is_c_prim_word(const u8 *w, i32 wlen) {
    static const char *const kCPrims[] = {
        "char", "const", "double", "float", "int", "long", "short", "signed", "struct", "unsigned", "void",
    };
    SynWordList wl = { kCPrims, (i32)countof(kCPrims) };
    return syn_wlist_contains(wl, w, wlen, 0);
}

static b32 syn_is_c_qual_word(const u8 *w, i32 wlen) {
    static const char *const kCQuals[] = {
        "const", "extern", "inline", "signed", "static", "unsigned", "volatile",
    };
    SynWordList wl = { kCQuals, (i32)countof(kCQuals) };
    return syn_wlist_contains(wl, w, wlen, 0);
}

static b32 syn_is_sql_clause_kw(const u8 *w, i32 wlen) {
    static const char *const kSqlClause[] = {
        "as", "cross", "for", "full", "group", "having", "inner", "join",
        "left", "limit", "offset", "on", "order", "outer", "right", "set",
        "union", "using", "where",
    };
    SynWordList wl = { kSqlClause, (i32)countof(kSqlClause) };
    return syn_wlist_contains(wl, w, wlen, 1);
}

static b32 syn_is_sql_sel_mod(const u8 *w, i32 wlen) {
    static const char *const kSqlMod[] = {
        "all", "as", "case", "cast", "distinct", "else", "end", "false",
        "null", "then", "top", "true", "when",
    };
    SynWordList wl = { kSqlMod, (i32)countof(kSqlMod) };
    return syn_wlist_contains(wl, w, wlen, 1);
}

static b32 syn_is_ts_prim_type(const u8 *w, i32 wlen) {
    static const char *const kTsTypes[] = {
        "any", "boolean", "never", "number", "string", "unknown",
    };
    SynWordList wl = { kTsTypes, (i32)countof(kTsTypes) };
    return syn_wlist_contains(wl, w, wlen, 0);
}

static b32 syn_is_css_prop_word(const u8 *w, i32 wlen) {
    static const char *const kCssProps[] = {
        "align-items", "background", "background-color", "border", "color",
        "display", "flex", "font-family", "font-size", "height", "justify-content",
        "margin", "opacity", "padding", "position", "width", "z-index",
    };
    SynWordList wl = { kCssProps, (i32)countof(kCssProps) };
    return syn_wlist_contains(wl, w, wlen, 0);
}

static b32 syn_starts_lit(const u8 *d, i32 len, i32 pos, const char *lit, i32 lit_len, b32 nocase) {
    if (pos + lit_len > len) return 0;
    for (i32 k = 0; k < lit_len; ++k) {
        u8 a = nocase ? ascii_lower(d[pos + k]) : d[pos + k];
        if (a != (u8)lit[k]) return 0;
    }
    return 1;
}

#define SYN_AT(d, len, pos, lit)    syn_starts_lit((d), (len), (pos), (lit), (i32)(sizeof(lit) - 1), 0)
#define SYN_AT_CI(d, len, pos, lit) syn_starts_lit((d), (len), (pos), (lit), (i32)(sizeof(lit) - 1), 1)

static i32 syn_skip_hws(const u8 *d, i32 len, i32 pos) {
    while (pos < len && (d[pos] == ' ' || d[pos] == '\t')) pos++;
    return pos;
}

static i32 syn_scan_ident(const u8 *d, i32 len, i32 pos) {
    i32 end = pos;
    for (i32 s = 0; s < SYN_MAX_IDENT_LEN && end < len && (ascii_is_alnum(d[end]) || d[end] == '_'); ++s) {
        end++;
    }
    return end;
}

static b32 syn_line_ends_with_colon(const u8 *d, i32 len, i32 pos) {
    i32 p = pos;
    i32 last = -1;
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
            i32 lim = i32_min(le, i + SYN_DET_MD_LINK_MAX_SCAN);
            i32 close_b = -1;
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
    i32 md_score = 0;
    i32 h1_pts = 0;
    i32 heading_pts = 0;
    i32 bullet_cnt = 0;
    i32 olist_cnt = 0;
    i32 quote_pts = 0;
    i32 inline_pts = 0;
    b32 in_fence = 0;
    u8 fence_ch = 0;
    i32 fence_len = 0;
    i32 pos = 0;

    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 ls = pos;
        while (pos < len && d[pos] != '\n') pos++;
        i32 le = pos;
        if (pos < len) pos++;
        while (le > ls && d[le - 1] == '\r') le--;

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

        /* Markdown line structure */
        i32 mp = ls;
        i32 indent = 0;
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
                } else if (d[after] != ' ' && d[after] != '\t') {
                    bullet_cnt++;
                }
            } else if (indent <= SYN_DET_MD_INDENT_MAX && d[mp] == '>' && mp + 2 < le &&
                       d[mp + 1] == ' ' && d[mp + 2] != ' ') {
                quote_pts = i32_min(quote_pts + SYN_W_MED, SYN_DET_MD_QUOTE_CAP);
            } else if (indent <= SYN_DET_MD_INDENT_MAX && ascii_is_digit(d[mp])) {
                i32 q = mp;
                while (q < le && ascii_is_digit(d[q])) q++;
                if (q + 2 < le && d[q] == '.' && d[q + 1] == ' ' && d[q + 2] != ' ') olist_cnt++;
            } else if (d[mp] == '|') {
                i32 dashes = 0;
                i32 pipes = 0;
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

        /* Prose-likeness scan */
        i32 line_plain = 0;
        i32 line_strong = 0;
        i32 p = ls;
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
                            (p + 1 >= le || d[p + 1] == ' ' || d[p + 1] == '\t')) {
                            st.prose_sentences++;
                        }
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
        st.strong_code_punct == 0 &&
        st.code_punct * SYN_DET_PROSE_PUNCT_DIV <= st.total_words &&
        (st.prose_lines >= 1 || st.prose_sentences >= 1)) {
        st.is_prose_heavy = 1;
    }
    if (st.total_words >= SYN_DET_PROSE_LIKE_WORDS &&
        st.plain_words * SYN_DET_PROSE_PCT_BASE >= st.total_words * SYN_DET_PROSE_PCT_LIKE &&
        st.strong_code_punct * SYN_DET_PROSE_LIKE_SDIV <= st.total_words &&
        st.code_punct * SYN_DET_PROSE_LIKE_PDIV <= st.total_words &&
        (st.prose_lines >= 1 || st.prose_sentences >= 1)) {
        st.is_prose_like = 1;
    }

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
    i32 kv_lines = 0;
    i32 list_lines = 0;
    i32 other_lines = 0;
    i32 pos = 0;
    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 start = pos;
        while (pos < len && d[pos] != '\n') pos++;
        i32 end = pos;
        if (pos < len) pos++;
        while (end > start && (d[end - 1] == ' ' || d[end - 1] == '\t' || d[end - 1] == '\r')) end--;
        i32 p = start;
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
    i32 p = pos;
    i32 items = 0;
    i32 plain_run = 0;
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
                i32 after = (t1 < len && d[t1] == '.') ? syn_scan_ident(d, len, t1 + 1) : t1;
                after = syn_skip_hws(d, len, after);
                if (after >= len || d[after] == '\n' || d[after] == '\r' ||
                    d[after] == ';' || d[after] == ',' || d[after] == ')') {
                    return 1;
                }
                if (syn_is_ident_start(d[after])) {
                    i32 a1 = syn_scan_ident(d, len, after);
                    if (syn_is_sql_clause_kw(d + after, a1 - after)) return 1;
                    i32 a2 = syn_skip_hws(d, len, a1);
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

static void syn_score_sql_ctx(const u8 *d, i32 len, i32 w0, i32 w1, b32 at_stmt_start,
                              i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT]) {
    i32 wlen = w1 - w0;
    i32 next = syn_skip_hws(d, len, w1);

    if (at_stmt_start && syn_cmp_word(d + w0, wlen, "select", 1) == 0) {
        if (syn_sql_check_select_from(d, len, w1)) syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
        return;
    }
    if ((syn_cmp_word(d + w0, wlen, "create", 1) == 0 || syn_cmp_word(d + w0, wlen, "alter", 1) == 0 ||
         syn_cmp_word(d + w0, wlen, "drop", 1) == 0) &&
        (SYN_AT_CI(d, len, next, "table ") || SYN_AT_CI(d, len, next, "index ") ||
         SYN_AT_CI(d, len, next, "view ") || SYN_AT_CI(d, len, next, "unique ") ||
         SYN_AT_CI(d, len, next, "temp ") || SYN_AT_CI(d, len, next, "temporary "))) {
        if (syn_sql_ident_after(d, len, syn_scan_ident(d, len, next))) {
            syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
        }
        return;
    }
    if (syn_cmp_word(d + w0, wlen, "insert", 1) == 0 && SYN_AT_CI(d, len, next, "into ")) {
        if (syn_sql_ident_after(d, len, next + SYN_MIN_HTML_CMT_LEN)) {
            syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
        }
        return;
    }
    if (at_stmt_start && syn_cmp_word(d + w0, wlen, "update", 1) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 t1 = syn_scan_ident(d, len, next);
        i32 s0 = syn_skip_hws(d, len, t1);
        if (!syn_is_english_stopword(d + next, t1 - next) && SYN_AT_CI(d, len, s0, "set ")) {
            i32 c0 = syn_skip_hws(d, len, s0 + SYN_MIN_TRIPLE_LEN);
            if (c0 < len && syn_is_ident_start(d[c0])) {
                i32 c1 = syn_skip_hws(d, len, syn_scan_ident(d, len, c0));
                if (c1 < len && d[c1] == '=') syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
            }
        }
        return;
    }
    if (at_stmt_start && syn_cmp_word(d + w0, wlen, "delete", 1) == 0 && SYN_AT_CI(d, len, next, "from ")) {
        if (syn_sql_ident_after(d, len, next + SYN_MIN_HTML_CMT_LEN)) {
            syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_DECISIVE);
        }
        return;
    }
    if ((syn_cmp_word(d + w0, wlen, "primary", 1) == 0 || syn_cmp_word(d + w0, wlen, "foreign", 1) == 0) &&
        SYN_AT_CI(d, len, next, "key")) {
        syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_HIGH);
    } else if ((syn_cmp_word(d + w0, wlen, "inner", 1) == 0 || syn_cmp_word(d + w0, wlen, "left", 1) == 0 ||
                syn_cmp_word(d + w0, wlen, "right", 1) == 0 || syn_cmp_word(d + w0, wlen, "outer", 1) == 0 ||
                syn_cmp_word(d + w0, wlen, "cross", 1) == 0) && SYN_AT_CI(d, len, next, "join ")) {
        syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_HIGH);
    } else if (syn_cmp_word(d + w0, wlen, "values", 1) == 0 && next < len && d[next] == '(') {
        syn_add_struct(scores, structural, SYN_LANG_SQL, SYN_W_HIGH);
    } else if ((syn_cmp_word(d + w0, wlen, "order", 1) == 0 || syn_cmp_word(d + w0, wlen, "group", 1) == 0) &&
               SYN_AT_CI(d, len, next, "by ") && (scores[SYN_LANG_SQL] > 0 || (d[w0] >= 'A' && d[w0] <= 'Z'))) {
        scores[SYN_LANG_SQL] += SYN_W_HIGH;
    } else if (syn_cmp_word(d + w0, wlen, "where", 1) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 c1 = syn_scan_ident(d, len, next);
        i32 op = syn_skip_hws(d, len, c1);
        if (!syn_is_english_stopword(d + next, c1 - next) && op < len &&
            (d[op] == '=' || d[op] == '<' || d[op] == '>' || d[op] == '!')) {
            scores[SYN_LANG_SQL] += SYN_W_HIGH;
        }
    }
}

/* ---- Contextual Word Scorer ---- */

static void syn_score_word_ctx(const u8 *d, i32 len, i32 w0, i32 w1, b32 at_line_start, b32 at_stmt_start,
                               i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT]) {
    i32 wlen = w1 - w0;
    i32 next = syn_skip_hws(d, len, w1);
    u8 nc = (next < len) ? d[next] : 0u;

    syn_score_sql_ctx(d, len, w0, w1, at_stmt_start, scores, structural);

    if (syn_cmp_word(d + w0, wlen, "const", 0) == 0) {
        if (nc == '{' || nc == '[') {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
            return;
        }
        if (next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_scan_ident(d, len, next);
            if (syn_is_c_prim_word(d + next, n1 - next)) {
                syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
                return;
            }
            i32 after = syn_skip_hws(d, len, n1);
            if (after < len && ((d[after] == '=' && (after + 1 >= len || d[after + 1] != '=')) || d[after] == ':')) {
                syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
                return;
            }
        }
    }

    if (syn_cmp_word(d + w0, wlen, "typedef", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "static", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 n1 = syn_scan_ident(d, len, next);
        if (syn_cmp_word(d + next, n1 - next, "inline", 0) == 0 || syn_is_c_prim_word(d + next, n1 - next)) {
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_STRONG);
        }
    } else if (syn_is_c_prim_word(d + w0, wlen) || syn_is_c_qual_word(d + w0, wlen)) {
        if (nc == '*') {
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
        } else if (syn_cmp_word(d + w0, wlen, "struct", 0) == 0 && nc == '{') {
            syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_scan_ident(d, len, next);
            if (syn_cmp_word(d + w0, wlen, "int", 0) == 0 && syn_cmp_word(d + next, n1 - next, "main", 0) == 0) {
                syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_DECISIVE);
            } else if (syn_is_c_qual_word(d + w0, wlen) && syn_is_c_prim_word(d + next, n1 - next)) {
                syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
            } else if (syn_cmp_word(d + w0, wlen, "struct", 0) == 0 && !syn_is_english_stopword(d + next, n1 - next)) {
                i32 a = syn_skip_hws(d, len, n1);
                if (a < len && (d[a] == '{' || d[a] == '*' || d[a] == ';')) {
                    syn_add_struct(scores, structural, SYN_LANG_C, SYN_W_HIGH);
                }
            }
        }
    }

    if (syn_cmp_word(d + w0, wlen, "std", 0) == 0 && SYN_AT(d, len, w1, "::")) {
        syn_add_struct(scores, structural, SYN_LANG_CPP, SYN_W_DECISIVE);
    } else if ((syn_cmp_word(d + w0, wlen, "template", 0) == 0 || syn_cmp_word(d + w0, wlen, "vector", 0) == 0) &&
               nc == '<') {
        syn_add_struct(scores, structural, SYN_LANG_CPP, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "def", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
        if (n1 < len && d[n1] == '(') syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_DECISIVE);
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "from", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 p = next;
        while (p < len && (ascii_is_alnum(d[p]) || d[p] == '_' || d[p] == '.')) p++;
        if (SYN_AT(d, len, syn_skip_hws(d, len, p), "import ")) {
            syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_DECISIVE);
        }
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "import", 0) == 0) {
        if (SYN_AT(d, len, next, "java.") || SYN_AT(d, len, next, "javax.")) {
            syn_add_struct(scores, structural, SYN_LANG_JAVA, SYN_W_DECISIVE);
        } else if (SYN_AT(d, len, next, "\"core:") || SYN_AT(d, len, next, "\"vendor:") ||
                   SYN_AT(d, len, next, "\"base:")) {
            syn_add_struct(scores, structural, SYN_LANG_ODIN, SYN_W_DECISIVE + SYN_W_STRONG);
        } else if (nc == '"' || nc == '(') {
            syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_STRONG);
        } else if (nc == '{' || nc == '*') {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 a = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
            if (SYN_AT(d, len, a, "from ")) {
                syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
            } else if (!syn_line_has_char(d, len, w1, ';') &&
                       (a >= len || d[a] == '\n' || d[a] == '\r' || d[a] == ',' || d[a] == '.' || SYN_AT(d, len, a, "as "))) {
                syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_HIGH);
            }
        }
    } else if (at_line_start &&
               (syn_cmp_word(d + w0, wlen, "for", 0) == 0 || syn_cmp_word(d + w0, wlen, "elif", 0) == 0 ||
                syn_cmp_word(d + w0, wlen, "while", 0) == 0 || syn_cmp_word(d + w0, wlen, "class", 0) == 0) &&
               syn_line_ends_with_colon(d, len, w1)) {
        syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_HIGH);
    } else if ((syn_cmp_word(d + w0, wlen, "print", 0) == 0 || syn_cmp_word(d + w0, wlen, "range", 0) == 0) && nc == '(') {
        scores[SYN_LANG_PYTHON] += SYN_W_MED;
    } else if (syn_cmp_word(d + w0, wlen, "self", 0) == 0 && w1 < len && d[w1] == '.') {
        syn_add_struct(scores, structural, SYN_LANG_PYTHON, SYN_W_HIGH);
    } else if (syn_cmp_word(d + w0, wlen, "fn", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
        if (n1 < len && (d[n1] == '(' || d[n1] == '<')) syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "let", 0) == 0) {
        if (SYN_AT(d, len, next, "mut ")) {
            syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_DECISIVE);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
            if (n1 < len && d[n1] == '=' && (n1 + 1 >= len || d[n1 + 1] != '=')) {
                syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_MED);
            }
        }
    } else if (syn_cmp_word(d + w0, wlen, "pub", 0) == 0 &&
               (SYN_AT(d, len, next, "fn ") || SYN_AT(d, len, next, "struct ") ||
                SYN_AT(d, len, next, "enum ") || SYN_AT(d, len, next, "trait ") || SYN_AT(d, len, next, "use "))) {
        syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "use", 0) == 0 && (SYN_AT(d, len, next, "std::") || SYN_AT(d, len, next, "crate::"))) {
        syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_DECISIVE);
    } else if (syn_cmp_word(d + w0, wlen, "println", 0) == 0 && nc == '!') {
        syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_DECISIVE);
    } else if ((syn_cmp_word(d + w0, wlen, "Vec", 0) == 0 || syn_cmp_word(d + w0, wlen, "Option", 0) == 0 ||
                syn_cmp_word(d + w0, wlen, "Result", 0) == 0) && nc == '<') {
        syn_add_struct(scores, structural, SYN_LANG_RUST, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "function", 0) == 0) {
        if (nc == '(') {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
            if (n1 < len && d[n1] == '(') syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        }
    } else if (syn_cmp_word(d + w0, wlen, "interface", 0) == 0 && next < len && d[next] >= 'A' && d[next] <= 'Z') {
        i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
        if (n1 < len && (d[n1] == '{' || SYN_AT(d, len, n1, "extends "))) {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_HIGH);
        }
    } else if (syn_cmp_word(d + w0, wlen, "console", 0) == 0 && SYN_AT(d, len, w1, ".log")) {
        syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_DECISIVE);
    } else if ((syn_cmp_word(d + w0, wlen, "document", 0) == 0 || syn_cmp_word(d + w0, wlen, "window", 0) == 0) &&
               w1 < len && d[w1] == '.') {
        syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "export", 0) == 0) {
        if (SYN_AT(d, len, next, "default ") || SYN_AT(d, len, next, "const ") || SYN_AT(d, len, next, "function ") ||
            SYN_AT(d, len, next, "class ") || SYN_AT(d, len, next, "interface ") || SYN_AT(d, len, next, "type ") ||
            nc == '{') {
            syn_add_struct(scores, structural, SYN_LANG_JS, SYN_W_STRONG);
        } else if (at_stmt_start && next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_scan_ident(d, len, next);
            if (n1 < len && d[n1] == '=') syn_add_struct(scores, structural, SYN_LANG_SHELL, SYN_W_STRONG);
        }
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "package", 0) == 0 && next < len && syn_is_ident_start(d[next])) {
        i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
        if (n1 >= len || d[n1] == '\n' || d[n1] == '\r') syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_STRONG);
        else if (d[n1] == ';') syn_add_struct(scores, structural, SYN_LANG_JAVA, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "func", 0) == 0) {
        if (nc == '(') {
            syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_DECISIVE);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
            if (n1 < len && d[n1] == '(') syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_DECISIVE);
        }
    } else if (syn_cmp_word(d + w0, wlen, "fmt", 0) == 0 && w1 < len && d[w1] == '.') {
        if (w1 + 1 < len && d[w1 + 1] >= 'A' && d[w1 + 1] <= 'Z') {
            syn_add_struct(scores, structural, SYN_LANG_GO, SYN_W_DECISIVE);
        } else if (w1 + 1 < len && d[w1 + 1] >= 'a' && d[w1 + 1] <= 'z') {
            syn_add_struct(scores, structural, SYN_LANG_ODIN, SYN_W_HIGH);
        }
    } else if (syn_cmp_word(d + w0, wlen, "System", 0) == 0 && SYN_AT(d, len, w1, ".out")) {
        syn_add_struct(scores, structural, SYN_LANG_JAVA, SYN_W_DECISIVE);
    } else if (syn_cmp_word(d + w0, wlen, "public", 0) == 0 &&
               (SYN_AT(d, len, next, "class ") || SYN_AT(d, len, next, "static "))) {
        syn_add_struct(scores, structural, SYN_LANG_JAVA, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "using", 0) == 0 && SYN_AT(d, len, next, "System")) {
        syn_add_struct(scores, structural, SYN_LANG_CSHARP, SYN_W_DECISIVE);
    } else if (syn_cmp_word(d + w0, wlen, "Console", 0) == 0 && SYN_AT(d, len, w1, ".Write")) {
        syn_add_struct(scores, structural, SYN_LANG_CSHARP, SYN_W_DECISIVE);
    } else if (syn_cmp_word(d + w0, wlen, "async", 0) == 0 && SYN_AT(d, len, next, "Task")) {
        syn_add_struct(scores, structural, SYN_LANG_CSHARP, SYN_W_STRONG);
    } else if (syn_cmp_word(d + w0, wlen, "local", 0) == 0) {
        if (SYN_AT(d, len, next, "function ")) {
            syn_add_struct(scores, structural, SYN_LANG_LUA, SYN_W_DECISIVE);
        } else if (next < len && syn_is_ident_start(d[next])) {
            i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
            if (n1 < len && d[n1] == '=') syn_add_struct(scores, structural, SYN_LANG_LUA, SYN_W_HIGH);
        }
    } else if (at_line_start && syn_cmp_word(d + w0, wlen, "module", 0) == 0 &&
               next < len && d[next] >= 'A' && d[next] <= 'Z') {
        i32 n1 = syn_skip_hws(d, len, syn_scan_ident(d, len, next));
        if (SYN_AT(d, len, n1, "where") || (n1 < len && d[n1] == '(')) {
            syn_add_struct(scores, structural, SYN_LANG_HASKELL, SYN_W_DECISIVE);
        }
    } else if (syn_cmp_word(d + w0, wlen, "deriving", 0) == 0 &&
               (nc == '(' || (next < len && d[next] >= 'A' && d[next] <= 'Z'))) {
        syn_add_struct(scores, structural, SYN_LANG_HASKELL, SYN_W_DECISIVE);
    } else if (syn_cmp_word(d + w0, wlen, "section", 1) == 0 && SYN_AT(d, len, next, ".")) {
        syn_add_struct(scores, structural, SYN_LANG_ASM, SYN_W_DECISIVE);
    } else if (syn_cmp_word(d + w0, wlen, "if", 0) == 0 && nc == '[') {
        syn_add_struct(scores, structural, SYN_LANG_SHELL, SYN_W_STRONG);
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

SynLang syn_lang_from_tag(Str tag) {
    if (!tag.data || tag.len <= 0) return SYN_LANG_PLAIN;
    tag = str_trim(tag);
    while (tag.len > 0 && tag.data[0] == '.') {
        tag.data++;
        tag.len--;
    }
    if (tag.len <= 0) return SYN_LANG_PLAIN;
    for (isize i = 0; i < countof(kSynTagTable); ++i) {
        if (str_eq_nocase(tag, str_from_cstr(kSynTagTable[i].ext))) return kSynTagTable[i].lang;
    }
    return SYN_LANG_PLAIN;
}

SynLang syn_detect_lang_by_path(Str path, Str sample) {
    if (path.data && path.len > 0) {
        isize base_start = 0;
        for (isize i = 0; i < path.len; ++i) {
            if (path.data[i] == '/' || path.data[i] == '\\') base_start = i + 1;
        }
        Str base = str_slice(path, base_start, path.len);
        isize last_dot = IDX_NONE;
        for (isize i = 0; i < base.len; ++i) {
            if (base.data[i] == '.') last_dot = i;
        }
        if (last_dot >= 0 && last_dot + 1 < base.len) {
            Str ext = str_slice(base, last_dot + 1, base.len);
            for (isize i = 0; i < countof(kSynExtTable); ++i) {
                if (str_eq_nocase(ext, str_from_cstr(kSynExtTable[i].ext))) return kSynExtTable[i].lang;
            }
        }
    }
    return syn_detect_lang(sample);
}

Str syn_line_comment_prefix(SynLang lang) {
    switch (lang) {
    case SYN_LANG_PYTHON:
    case SYN_LANG_SHELL:
    case SYN_LANG_INI:
    case SYN_LANG_TOML:
    case SYN_LANG_CSV:
    case SYN_LANG_TSV:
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
    default:
        return STR("// ");
    }
}
