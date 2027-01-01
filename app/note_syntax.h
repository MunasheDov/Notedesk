#pragma once

/*
 * Power-of-Ten Bounded Syntax Tokenizer & Language Detector (Pure C11).
 * Ported from ChanDesk with filename extension detection and comment-prefix lookup.
 */

#include "base/base_str.h"

typedef u8 SynLang;
enum {
    SYN_LANG_PLAIN   = 0,
    SYN_LANG_C       = 1,
    SYN_LANG_CPP     = 2,
    SYN_LANG_PYTHON  = 3,
    SYN_LANG_RUST    = 4,
    SYN_LANG_JS      = 5,
    SYN_LANG_SHELL   = 6,
    SYN_LANG_GO      = 7,
    SYN_LANG_JAVA    = 8,
    SYN_LANG_CSHARP  = 9,
    SYN_LANG_SQL     = 10,
    SYN_LANG_HTML    = 11,
    SYN_LANG_CSS     = 12,
    SYN_LANG_JSON    = 13,
    SYN_LANG_ASM     = 14,
    SYN_LANG_LUA     = 15,
    SYN_LANG_ZIG     = 16,
    SYN_LANG_HASKELL = 17,
    SYN_LANG_LISP    = 18,
    SYN_LANG_DIFF    = 19,
    SYN_LANG_INI      = 20,
    SYN_LANG_MARKDOWN = 21,
    SYN_LANG_ODIN     = 22,
    SYN_LANG_TOML     = 23,
    SYN_LANG_CSV      = 24,
    SYN_LANG_TSV      = 25,
    SYN_LANG_ORG      = 26,
    SYN_LANG_ASCIIDOC = 27,
    SYN_LANG_RST      = 28,
    SYN_LANG_LATEX    = 29,
    SYN_LANG_XML      = 30,
    SYN_LANG_MAKEFILE = 31,
    SYN_LANG_GDSCRIPT = 32,
    SYN_LANG_TSCN     = 33,
    SYN_LANG_LOG      = 34,
    SYN_LANG_DOT      = 35,
    SYN_LANG_OBJ      = 36,
    SYN_LANG_COUNT    = 37,
};

static inline b32 syn_lang_is_table(SynLang lang) {
    return lang == SYN_LANG_CSV || lang == SYN_LANG_TSV || lang == SYN_LANG_LOG;
}

static inline b32 syn_lang_has_wysiwyg(SynLang lang) {
    return lang == SYN_LANG_MARKDOWN || lang == SYN_LANG_CSV || lang == SYN_LANG_TSV ||
           lang == SYN_LANG_HTML || lang == SYN_LANG_LOG;
}

static inline b32 syn_lang_has_visual_preview(SynLang lang) {
    return lang == SYN_LANG_XML || lang == SYN_LANG_DOT || lang == SYN_LANG_OBJ;
}

static inline b32 syn_lang_is_code(SynLang lang) {
    return (lang >= SYN_LANG_C && lang <= SYN_LANG_DIFF && lang != SYN_LANG_HTML) ||
           lang == SYN_LANG_ODIN || lang == SYN_LANG_TOML || lang == SYN_LANG_INI ||
           lang == SYN_LANG_XML || lang == SYN_LANG_MAKEFILE || lang == SYN_LANG_GDSCRIPT ||
           lang == SYN_LANG_TSCN || lang == SYN_LANG_DOT || lang == SYN_LANG_OBJ;
}

typedef u8 SynTokKind;
enum {
    SYN_PLAIN      = 0,
    SYN_KEYWORD    = 1,
    SYN_TYPE       = 2,
    SYN_STRING     = 3,
    SYN_NUMBER     = 4,
    SYN_COMMENT    = 5,
    SYN_PREPROC    = 6,
    SYN_FUNC       = 7,
    SYN_PUNCT      = 8,
    SYN_KIND_COUNT = 9,
};

enum {
    SYN_MAX_INPUT_BYTES     = 65536,
    SYN_MAX_SPANS           = 4096,
    SYN_MAX_DETECT_BYTES    = 4096,
    SYN_MAX_IDENT_LEN       = 64,
    SYN_MAX_KW_STEPS        = 16,
    SYN_DETECT_MIN_SCORE    = 6,
    SYN_SPAN_PAD            = 3,
};

typedef u8 SynStateMode;
enum {
    SYN_ST_NONE            = 0,
    SYN_ST_BLOCK_CMT       = 1, /* C/C++/JS/Go/Rust/Java/C#/SQL/CSS/Odin/HTML/Lua/Haskell block comments */
    SYN_ST_TRIPLE_DQ       = 2, /* Python/TOML """ ... """ */
    SYN_ST_TRIPLE_SQ       = 3, /* Python/TOML ''' ... ''' */
    SYN_ST_BACKTICK        = 4, /* Go/JS/Odin ` ... ` */
    SYN_ST_HTML_STYLE      = 5, /* Embedded CSS inside HTML <style> ... </style> */
    SYN_ST_HTML_SCRIPT     = 6, /* Embedded JS inside HTML <script> ... </script> */
    SYN_ST_HTML_STYLE_CMT  = 7, /* Block comment inside HTML <style> */
    SYN_ST_HTML_SCRIPT_CMT = 8, /* Block comment inside HTML <script> */
    SYN_ST_HTML_SCRIPT_BT  = 9, /* Template literal `...` inside HTML <script> */
};

typedef struct {
    SynStateMode mode;
    u8           depth; /* nesting depth for Rust/Odin/Haskell block comments; 1 for non-nesting */
} NoteSynState;

typedef struct {
    i32        start;
    i32        end;
    SynTokKind kind;
    u8         _pad[SYN_SPAN_PAD];
} SynSpan;

Str      syn_lang_label(SynLang lang);
SynLang  syn_lang_from_tag(Str tag);
SynLang  syn_detect_lang(Str src);
SynLang  syn_detect_lang_by_path(Str path, Str sample);
Str      syn_line_comment_prefix(SynLang lang);
i32      syn_tokenize(Str src, SynLang lang, SynSpan *out_spans, i32 max_spans);
i32      syn_tokenize_ex(Str src, SynLang lang, NoteSynState init_state, SynSpan *out_spans, i32 max_spans);
i32      syn_tokenize_markdown(Str src, b32 start_in_fence, SynLang start_fence_lang,
                               char start_fence_ch, i32 start_fence_len,
                               SynSpan *out_spans, i32 max_spans);
SynSpan *syn_tokenize_arena(Arena *a, Str src, SynLang lang, i32 *out_count);
b32      syn_verify_tables_sorted(void);
