#pragma once

/*
 * app/note_syntax_ext.h — Filename Extension Language Detection & Line-Comment Prefix Lookup.
 * Included at the end of app/note_syntax.c to keep each translation unit compact and modular.
 */

#include "app/note_syntax.h"

typedef struct {
    const char *ext;
    SynLang     lang;
} SynExtEntry;

static const SynExtEntry kSynExtTable[] = {
    { "c",     SYN_LANG_C },
    { "h",     SYN_LANG_C },
    { "cpp",   SYN_LANG_CPP },
    { "cc",    SYN_LANG_CPP },
    { "cxx",   SYN_LANG_CPP },
    { "hpp",   SYN_LANG_CPP },
    { "hh",    SYN_LANG_CPP },
    { "hxx",   SYN_LANG_CPP },
    { "py",    SYN_LANG_PYTHON },
    { "pyw",   SYN_LANG_PYTHON },
    { "rs",    SYN_LANG_RUST },
    { "js",    SYN_LANG_JS },
    { "mjs",   SYN_LANG_JS },
    { "cjs",   SYN_LANG_JS },
    { "jsx",   SYN_LANG_JS },
    { "ts",    SYN_LANG_JS },
    { "tsx",   SYN_LANG_JS },
    { "sh",    SYN_LANG_SHELL },
    { "bash",  SYN_LANG_SHELL },
    { "zsh",   SYN_LANG_SHELL },
    { "fish",  SYN_LANG_SHELL },
    { "go",    SYN_LANG_GO },
    { "java",  SYN_LANG_JAVA },
    { "cs",    SYN_LANG_CSHARP },
    { "sql",   SYN_LANG_SQL },
    { "html",  SYN_LANG_HTML },
    { "htm",   SYN_LANG_HTML },
    { "xml",   SYN_LANG_HTML },
    { "svg",   SYN_LANG_HTML },
    { "css",   SYN_LANG_CSS },
    { "scss",  SYN_LANG_CSS },
    { "less",  SYN_LANG_CSS },
    { "json",  SYN_LANG_JSON },
    { "jsonl", SYN_LANG_JSON },
    { "s",     SYN_LANG_ASM },
    { "asm",   SYN_LANG_ASM },
    { "lua",   SYN_LANG_LUA },
    { "zig",   SYN_LANG_ZIG },
    { "hs",    SYN_LANG_HASKELL },
    { "lisp",  SYN_LANG_LISP },
    { "lsp",   SYN_LANG_LISP },
    { "el",    SYN_LANG_LISP },
    { "scm",   SYN_LANG_LISP },
    { "clj",   SYN_LANG_LISP },
    { "diff",  SYN_LANG_DIFF },
    { "patch", SYN_LANG_DIFF },
    { "ini",   SYN_LANG_INI },
    { "cfg",   SYN_LANG_INI },
    { "conf",  SYN_LANG_INI },
    { "toml",  SYN_LANG_INI },
    { "env",   SYN_LANG_INI },
    { "txt",      SYN_LANG_PLAIN },
    { "md",       SYN_LANG_MARKDOWN },
    { "markdown", SYN_LANG_MARKDOWN },
    { "mdown",    SYN_LANG_MARKDOWN },
    { "mkd",      SYN_LANG_MARKDOWN },
    { "log",      SYN_LANG_PLAIN },
};

static const SynExtEntry kSynTagTable[] = {
    { "c",          SYN_LANG_C },
    { "h",          SYN_LANG_C },
    { "cpp",        SYN_LANG_CPP },
    { "c++",        SYN_LANG_CPP },
    { "cxx",        SYN_LANG_CPP },
    { "cc",         SYN_LANG_CPP },
    { "hpp",        SYN_LANG_CPP },
    { "hh",         SYN_LANG_CPP },
    { "hxx",        SYN_LANG_CPP },
    { "py",         SYN_LANG_PYTHON },
    { "python",     SYN_LANG_PYTHON },
    { "pyw",        SYN_LANG_PYTHON },
    { "rs",         SYN_LANG_RUST },
    { "rust",       SYN_LANG_RUST },
    { "js",         SYN_LANG_JS },
    { "javascript", SYN_LANG_JS },
    { "ts",         SYN_LANG_JS },
    { "typescript", SYN_LANG_JS },
    { "jsx",        SYN_LANG_JS },
    { "tsx",        SYN_LANG_JS },
    { "mjs",        SYN_LANG_JS },
    { "cjs",        SYN_LANG_JS },
    { "sh",         SYN_LANG_SHELL },
    { "bash",       SYN_LANG_SHELL },
    { "zsh",        SYN_LANG_SHELL },
    { "shell",      SYN_LANG_SHELL },
    { "fish",       SYN_LANG_SHELL },
    { "go",         SYN_LANG_GO },
    { "golang",     SYN_LANG_GO },
    { "java",       SYN_LANG_JAVA },
    { "cs",         SYN_LANG_CSHARP },
    { "csharp",     SYN_LANG_CSHARP },
    { "c#",         SYN_LANG_CSHARP },
    { "sql",        SYN_LANG_SQL },
    { "html",       SYN_LANG_HTML },
    { "htm",        SYN_LANG_HTML },
    { "xml",        SYN_LANG_HTML },
    { "svg",        SYN_LANG_HTML },
    { "css",        SYN_LANG_CSS },
    { "scss",       SYN_LANG_CSS },
    { "less",       SYN_LANG_CSS },
    { "json",       SYN_LANG_JSON },
    { "jsonl",      SYN_LANG_JSON },
    { "asm",        SYN_LANG_ASM },
    { "s",          SYN_LANG_ASM },
    { "nasm",       SYN_LANG_ASM },
    { "lua",        SYN_LANG_LUA },
    { "zig",        SYN_LANG_ZIG },
    { "hs",         SYN_LANG_HASKELL },
    { "haskell",    SYN_LANG_HASKELL },
    { "lisp",       SYN_LANG_LISP },
    { "elisp",      SYN_LANG_LISP },
    { "scheme",     SYN_LANG_LISP },
    { "clojure",    SYN_LANG_LISP },
    { "lsp",        SYN_LANG_LISP },
    { "el",         SYN_LANG_LISP },
    { "scm",        SYN_LANG_LISP },
    { "clj",        SYN_LANG_LISP },
    { "diff",       SYN_LANG_DIFF },
    { "patch",      SYN_LANG_DIFF },
    { "ini",        SYN_LANG_INI },
    { "cfg",        SYN_LANG_INI },
    { "conf",       SYN_LANG_INI },
    { "toml",       SYN_LANG_INI },
    { "yaml",       SYN_LANG_INI },
    { "yml",        SYN_LANG_INI },
    { "md",         SYN_LANG_MARKDOWN },
    { "markdown",   SYN_LANG_MARKDOWN },
    { "mdown",      SYN_LANG_MARKDOWN },
    { "mkd",        SYN_LANG_MARKDOWN },
    { "txt",        SYN_LANG_PLAIN },
    { "text",       SYN_LANG_PLAIN },
    { "plain",      SYN_LANG_PLAIN },
};

SynLang syn_lang_from_tag(Str tag) {
    if (!tag.data || tag.len <= 0) return SYN_LANG_PLAIN;
    tag = str_trim(tag);
    while (tag.len > 0 && tag.data[0] == '.') {
        tag.data++;
        tag.len--;
    }
    if (tag.len <= 0) return SYN_LANG_PLAIN;
    for (isize i = 0; i < countof(kSynTagTable); ++i) {
        if (str_eq_nocase(tag, str_from_cstr(kSynTagTable[i].ext))) {
            return kSynTagTable[i].lang;
        }
    }
    return SYN_LANG_PLAIN;
}

SynLang syn_detect_lang_by_path(Str path, Str sample) {
    if (path.data && path.len > 0) {
        isize base_start = 0;
        for (isize i = 0; i < path.len; ++i) {
            if (path.data[i] == '/' || path.data[i] == '\\') {
                base_start = i + 1;
            }
        }
        Str base = str_slice(path, base_start, path.len);
        isize last_dot = IDX_NONE;
        for (isize i = 0; i < base.len; ++i) {
            if (base.data[i] == '.') {
                last_dot = i;
            }
        }
        if (last_dot >= 0 && last_dot + 1 < base.len) {
            Str ext = str_slice(base, last_dot + 1, base.len);
            for (isize i = 0; i < countof(kSynExtTable); ++i) {
                if (str_eq_nocase(ext, str_from_cstr(kSynExtTable[i].ext))) {
                    return kSynExtTable[i].lang;
                }
            }
        }
    }
    return syn_detect_lang(sample);
}

Str syn_line_comment_prefix(SynLang lang) {
    switch (lang) {
    case SYN_LANG_C:
    case SYN_LANG_CPP:
    case SYN_LANG_RUST:
    case SYN_LANG_JS:
    case SYN_LANG_GO:
    case SYN_LANG_JAVA:
    case SYN_LANG_CSHARP:
    case SYN_LANG_ZIG:
    case SYN_LANG_CSS:
        return STR("// ");
    case SYN_LANG_PYTHON:
    case SYN_LANG_SHELL:
    case SYN_LANG_INI:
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
