#pragma once

/*
 * Sorted Language Keyword/Type Tables & Lexer Specifications for app/note_syntax.c.
 * Every keyword/type list MUST remain strictly sorted in ascending ASCII order
 * (verified by syn_verify_tables_sorted() in headless unit tests).
 */

#include "app/note_syntax.h"

typedef u32 SynFlags;
enum {
    SYNF_CMT_SLASH     = 1u << 0,  /* // line comments */
    SYNF_CMT_BLOCK     = 1u << 1,  /* C-style block comments */
    SYNF_CMT_HASH      = 1u << 2,  /* # line comments */
    SYNF_CMT_DASH      = 1u << 3,  /* -- line comments */
    SYNF_CMT_SEMI      = 1u << 4,  /* ; line comments */
    SYNF_CMT_LUA_BLOCK = 1u << 5,  /* --[[ ... ]] */
    SYNF_CMT_HS_BLOCK  = 1u << 6,  /* {- ... -} */
    SYNF_STR_DOUBLE    = 1u << 7,  /* "..." */
    SYNF_STR_SINGLE    = 1u << 8,  /* '...' */
    SYNF_STR_BACKTICK  = 1u << 9,  /* `...` */
    SYNF_STR_TRIPLE    = 1u << 10, /* """...""" and '''...''' */
    SYNF_PREPROC_HASH  = 1u << 11, /* #directive at line start */
    SYNF_PREPROC_AT    = 1u << 12, /* @decorator / @import / @media */
    SYNF_RUST_LIFETIME = 1u << 13, /* 'a lifetime vs 'c' char */
    SYNF_NOCASE_KW     = 1u << 14, /* case-insensitive keyword/type lookup */
    SYNF_SHELL_VARS    = 1u << 15, /* $VAR / ${VAR} */
    SYNF_IDENT_DASH    = 1u << 16, /* allow '-' inside identifiers */
    SYNF_FUNC_CALL     = 1u << 17, /* highlight ident before '(' as SYN_FUNC */
    SYNF_JSON_KEYS     = 1u << 18, /* highlight "key": distinctly */
    SYNF_HASH_HEX      = 1u << 19, /* CSS #rgb / #rrggbb color literal */
    SYNF_STR_PREFIX    = 1u << 20, /* Python f/r/b/u or C L/u8 string prefix */
};

typedef struct {
    const char *const *items;
    i32                count;
} SynWordList;

typedef struct {
    const char *label;
    SynFlags    flags;
    SynWordList keywords;
    SynWordList types;
} SynLangSpec;

#define SYN_WLIST(arr) { (arr), (i32)countof(arr) }
#define SYN_WEMPTY     { 0, 0 }

/* ---- C ---- */
static const char *const kKwC[] = {
    "_Alignas", "_Alignof", "_Atomic", "_Generic", "_Noreturn", "_Static_assert", "_Thread_local",
    "alignas", "alignof", "auto", "break", "case", "const", "continue", "default", "do", "else",
    "enum", "extern", "false", "for", "goto", "if", "inline", "nullptr", "register", "restrict",
    "return", "sizeof", "static", "static_assert", "struct", "switch", "true", "typedef",
    "typeof", "union", "volatile", "while",
};
static const char *const kTyC[] = {
    "FILE", "NULL", "b32", "bool", "char", "double", "f32", "f64", "float", "i16", "i32", "i64",
    "i8", "int", "int16_t", "int32_t", "int64_t", "int8_t", "intptr_t", "isize", "long",
    "ptrdiff_t", "short", "signed", "size_t", "ssize_t", "u16", "u32", "u64", "u8", "uint16_t",
    "uint32_t", "uint64_t", "uint8_t", "uintptr_t", "unsigned", "usize", "void", "wchar_t",
};

/* ---- C++ ---- */
static const char *const kKwCpp[] = {
    "alignas", "alignof", "and", "asm", "auto", "break", "case", "catch", "class", "co_await",
    "co_return", "co_yield", "concept", "const", "const_cast", "consteval", "constexpr",
    "constinit", "continue", "decltype", "default", "delete", "do", "dynamic_cast", "else",
    "enum", "explicit", "export", "extern", "false", "final", "for", "friend", "goto", "if",
    "inline", "mutable", "namespace", "new", "noexcept", "not", "nullptr", "operator", "or",
    "override", "private", "protected", "public", "reinterpret_cast", "requires", "return",
    "sizeof", "static", "static_assert", "static_cast", "struct", "switch", "template", "this",
    "thread_local", "throw", "true", "try", "typedef", "typeid", "typename", "union", "using",
    "virtual", "volatile", "while",
};
static const char *const kTyCpp[] = {
    "NULL", "array", "bool", "char", "char16_t", "char32_t", "char8_t", "double", "float", "int",
    "int16_t", "int32_t", "int64_t", "int8_t", "long", "map", "optional", "pair", "set",
    "shared_ptr", "short", "signed", "size_t", "span", "std", "string", "string_view", "tuple",
    "uint16_t", "uint32_t", "uint64_t", "uint8_t", "unique_ptr", "unordered_map", "unsigned",
    "variant", "vector", "void", "wchar_t",
};

/* ---- Python ---- */
static const char *const kKwPy[] = {
    "False", "None", "True", "and", "as", "assert", "async", "await", "break", "case", "class",
    "continue", "def", "del", "elif", "else", "except", "finally", "for", "from", "global", "if",
    "import", "in", "is", "lambda", "match", "nonlocal", "not", "or", "pass", "raise", "return",
    "try", "while", "with", "yield",
};
static const char *const kTyPy[] = {
    "Any", "Dict", "Exception", "List", "Optional", "Self", "Set", "Tuple", "Union", "bool",
    "bytearray", "bytes", "classmethod", "complex", "dict", "enumerate", "filter", "float",
    "frozenset", "int", "isinstance", "len", "list", "map", "object", "open", "print", "property",
    "range", "self", "set", "staticmethod", "str", "super", "tuple", "type", "zip",
};

/* ---- Rust ---- */
static const char *const kKwRust[] = {
    "Self", "as", "async", "await", "break", "const", "continue", "crate", "dyn", "else", "enum",
    "extern", "false", "fn", "for", "if", "impl", "in", "let", "loop", "match", "mod", "move",
    "mut", "pub", "ref", "return", "self", "static", "struct", "super", "trait", "true", "type",
    "unsafe", "use", "where", "while",
};
static const char *const kTyRust[] = {
    "Arc", "Box", "Cell", "Cow", "Err", "HashMap", "HashSet", "None", "Ok", "Option", "Pin",
    "Rc", "RefCell", "Result", "Some", "String", "Vec", "bool", "char", "f32", "f64", "i128",
    "i16", "i32", "i64", "i8", "isize", "str", "u128", "u16", "u32", "u64", "u8", "usize",
};

/* ---- JavaScript / TypeScript ---- */
static const char *const kKwJs[] = {
    "as", "async", "await", "break", "case", "catch", "class", "const", "continue", "debugger",
    "declare", "default", "delete", "do", "else", "enum", "export", "extends", "false", "finally",
    "for", "from", "function", "get", "if", "implements", "import", "in", "instanceof",
    "interface", "let", "module", "namespace", "new", "null", "of", "private", "protected",
    "public", "readonly", "return", "set", "static", "super", "switch", "this", "throw", "true",
    "try", "type", "typeof", "undefined", "var", "void", "while", "with", "yield",
};
static const char *const kTyJs[] = {
    "Array", "BigInt", "Boolean", "Buffer", "Date", "Error", "Function", "JSON", "Map", "Math",
    "Number", "Object", "Promise", "RegExp", "Set", "String", "Symbol", "Uint8Array", "any",
    "bigint", "boolean", "console", "document", "never", "number", "object", "process", "string",
    "unknown", "window",
};

/* ---- Shell / Bash ---- */
static const char *const kKwSh[] = {
    "alias", "bg", "break", "case", "cd", "continue", "declare", "do", "done", "elif", "else",
    "esac", "eval", "exec", "exit", "export", "false", "fg", "fi", "for", "function", "if", "in",
    "local", "readonly", "return", "select", "set", "shift", "source", "then", "time", "trap",
    "true", "typeset", "unset", "until", "while",
};
static const char *const kTySh[] = {
    "awk", "cat", "chmod", "chown", "cp", "curl", "cut", "dd", "docker", "echo", "env", "ffmpeg",
    "find", "gcc", "git", "grep", "head", "kill", "ln", "ls", "make", "mkdir", "mv", "printf",
    "ps", "pwd", "read", "rm", "rsync", "sed", "sort", "ssh", "sudo", "tail", "tar", "tee",
    "test", "touch", "tr", "uniq", "wc", "wget", "xargs",
};

/* ---- Go ---- */
static const char *const kKwGo[] = {
    "break", "case", "chan", "const", "continue", "default", "defer", "else", "fallthrough",
    "false", "for", "func", "go", "goto", "if", "import", "interface", "iota", "map", "nil",
    "package", "range", "return", "select", "struct", "switch", "true", "type", "var",
};
static const char *const kTyGo[] = {
    "any", "append", "bool", "byte", "cap", "close", "comparable", "complex128", "complex64",
    "copy", "delete", "error", "float32", "float64", "fmt", "int", "int16", "int32", "int64",
    "int8", "len", "make", "new", "panic", "recover", "rune", "string", "uint", "uint16",
    "uint32", "uint64", "uint8", "uintptr",
};

/* ---- Java ---- */
static const char *const kKwJava[] = {
    "abstract", "assert", "break", "case", "catch", "class", "const", "continue", "default", "do",
    "else", "enum", "extends", "false", "final", "finally", "for", "if", "implements", "import",
    "instanceof", "interface", "native", "new", "null", "package", "private", "protected",
    "public", "record", "return", "sealed", "static", "strictfp", "super", "switch",
    "synchronized", "this", "throw", "throws", "transient", "true", "try", "var", "volatile",
    "while", "yield",
};
static const char *const kTyJava[] = {
    "ArrayList", "Boolean", "Byte", "Character", "Double", "Exception", "Float", "HashMap",
    "HashSet", "Integer", "List", "Long", "Map", "Object", "Optional", "RuntimeException", "Set",
    "Short", "String", "StringBuilder", "System", "Thread", "boolean", "byte", "char", "double",
    "float", "int", "long", "short", "void",
};

/* ---- C# ---- */
static const char *const kKwCs[] = {
    "abstract", "as", "async", "await", "base", "break", "case", "catch", "checked", "class",
    "const", "continue", "default", "delegate", "do", "else", "enum", "event", "explicit",
    "extern", "false", "finally", "fixed", "for", "foreach", "get", "goto", "if", "implicit",
    "in", "init", "interface", "internal", "is", "lock", "namespace", "new", "null", "operator",
    "out", "override", "params", "partial", "private", "protected", "public", "readonly",
    "record", "ref", "required", "return", "sealed", "set", "sizeof", "stackalloc", "static",
    "struct", "switch", "this", "throw", "true", "try", "typeof", "unchecked", "unsafe", "using",
    "var", "virtual", "volatile", "when", "where", "while", "with", "yield",
};
static const char *const kTyCs[] = {
    "Action", "Console", "DateTime", "Dictionary", "Exception", "Func", "Guid", "IEnumerable",
    "List", "Span", "String", "Task", "bool", "byte", "char", "decimal", "double", "dynamic",
    "float", "int", "long", "nint", "nuint", "object", "sbyte", "short", "string", "uint",
    "ulong", "ushort", "void",
};

/* ---- SQL (lowercase, matched case-insensitively) ---- */
static const char *const kKwSql[] = {
    "add", "all", "alter", "and", "as", "asc", "begin", "between", "by", "case", "check",
    "column", "commit", "constraint", "create", "cross", "default", "delete", "desc", "distinct",
    "drop", "else", "end", "except", "exists", "false", "foreign", "from", "full", "group",
    "having", "in", "index", "inner", "insert", "intersect", "into", "is", "join", "key", "left",
    "like", "limit", "not", "null", "offset", "on", "or", "order", "outer", "pragma", "primary",
    "references", "returning", "right", "rollback", "select", "set", "table", "then",
    "transaction", "trigger", "true", "union", "unique", "update", "using", "values", "view",
    "when", "where", "with",
};
static const char *const kTySql[] = {
    "avg", "bigint", "blob", "bool", "boolean", "char", "coalesce", "count", "date", "datetime",
    "decimal", "double", "float", "int", "integer", "json", "jsonb", "max", "min", "numeric",
    "real", "serial", "smallint", "sum", "text", "time", "timestamp", "uuid", "varchar",
};

/* ---- CSS ---- */
static const char *const kKwCss[] = {
    "absolute", "auto", "block", "bold", "border-box", "center", "column", "content-box", "fixed",
    "flex", "grid", "hidden", "important", "inherit", "initial", "inline", "inline-block",
    "inline-flex", "italic", "none", "normal", "nowrap", "pointer", "relative", "row", "scroll",
    "solid", "space-between", "static", "sticky", "transparent", "unset", "visible", "wrap",
};
static const char *const kTyCss[] = {
    "align-items", "animation", "background", "background-color", "border", "border-radius",
    "bottom", "box-shadow", "box-sizing", "color", "cursor", "display", "flex-direction", "font",
    "font-family", "font-size", "font-weight", "gap", "grid-template-columns", "height",
    "justify-content", "left", "line-height", "margin", "max-height", "max-width", "min-height",
    "min-width", "opacity", "overflow", "padding", "position", "right", "text-align",
    "text-decoration", "top", "transform", "transition", "width", "z-index",
};

/* ---- JSON ---- */
static const char *const kKwJson[] = {
    "false", "null", "true",
};

/* ---- Assembly (lowercase, matched case-insensitively) ---- */
static const char *const kKwAsm[] = {
    "adc", "add", "and", "b", "bl", "blr", "br", "bswap", "call", "cbz", "cdq", "cltd", "cmov",
    "cmove", "cmovne", "cmp", "cqo", "db", "dd", "dec", "div", "dq", "dw", "end", "equ", "extern",
    "global", "hlt", "idiv", "imul", "in", "inc", "int", "ja", "jae", "jb", "jbe", "je", "jg",
    "jge", "jl", "jle", "jmp", "jne", "jnz", "jz", "ldr", "lea", "leave", "loop", "mov", "movq",
    "movsx", "movsxd", "movzx", "mul", "neg", "nop", "not", "or", "out", "pop", "push", "rep",
    "resb", "resd", "resq", "ret", "rol", "ror", "sal", "sar", "sbb", "section", "shl", "shr",
    "stp", "str", "sub", "syscall", "test", "xchg", "xor",
};
static const char *const kTyAsm[] = {
    "ah", "al", "ax", "bh", "bl", "bp", "bx", "byte", "ch", "cl", "cx", "dh", "di", "dl", "dword",
    "dx", "eax", "ebp", "ebx", "ecx", "edi", "edx", "esi", "esp", "lr", "qword", "r10", "r11",
    "r12", "r13", "r14", "r15", "r8", "r9", "rax", "rbp", "rbx", "rcx", "rdi", "rdx", "rip",
    "rsi", "rsp", "si", "sp", "word", "x0", "x1", "x2", "x3", "xmm0", "xmm1", "xmm2", "xmm3",
    "ymm0", "ymm1",
};

/* ---- Lua ---- */
static const char *const kKwLua[] = {
    "and", "break", "do", "else", "elseif", "end", "false", "for", "function", "goto", "if", "in",
    "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while",
};
static const char *const kTyLua[] = {
    "assert", "coroutine", "error", "io", "ipairs", "math", "next", "os", "pairs", "pcall",
    "print", "require", "select", "setmetatable", "string", "table", "tonumber", "tostring",
    "type", "xpcall",
};

/* ---- Zig ---- */
static const char *const kKwZig[] = {
    "addrspace", "align", "allowzero", "and", "asm", "async", "await", "break", "callconv",
    "catch", "comptime", "const", "continue", "defer", "else", "enum", "errdefer", "error",
    "export", "extern", "false", "fn", "for", "if", "inline", "linksection", "noalias",
    "noinline", "nosuspend", "null", "opaque", "or", "orelse", "packed", "pub", "resume",
    "return", "struct", "suspend", "switch", "test", "threadlocal", "true", "try", "undefined",
    "union", "unreachable", "var", "volatile", "while",
};
static const char *const kTyZig[] = {
    "anyerror", "anyframe", "anyopaque", "anytype", "bool", "c_char", "c_int", "c_long",
    "c_short", "c_uint", "comptime_float", "comptime_int", "f128", "f16", "f32", "f64", "i128",
    "i16", "i32", "i64", "i8", "isize", "noreturn", "std", "type", "u128", "u16", "u32", "u64",
    "u8", "usize", "void",
};

/* ---- Haskell ---- */
static const char *const kKwHs[] = {
    "as", "case", "class", "data", "default", "deriving", "do", "else", "forall", "foreign",
    "hiding", "if", "import", "in", "infix", "infixl", "infixr", "instance", "let", "module",
    "newtype", "of", "qualified", "then", "type", "where",
};
static const char *const kTyHs[] = {
    "Bool", "Char", "Double", "Either", "Eq", "False", "Float", "Functor", "IO", "Int", "Integer",
    "Just", "Left", "Maybe", "Monad", "Nothing", "Num", "Ord", "Right", "Show", "String", "True",
};

/* ---- Lisp / Scheme / Clojure ---- */
static const char *const kKwLisp[] = {
    "and", "begin", "car", "case", "cdr", "cond", "cons", "def", "define", "defmacro", "defn",
    "defparameter", "defstruct", "defun", "defvar", "do", "dolist", "dotimes", "fn", "if",
    "lambda", "let", "let*", "list", "loop", "nil", "not", "or", "progn", "quote", "require",
    "setf", "setq", "t", "unless", "when",
};

/* ---- Odin ---- */
static const char *const kOdinKw[] = {
    "align_of", "asm", "auto_cast", "bit_field", "bit_set", "break", "case", "cast", "context",
    "continue", "defer", "distinct", "do", "dynamic", "else", "enum", "fallthrough", "false",
    "for", "foreign", "if", "import", "in", "map", "matrix", "nil", "not_in", "offset_of",
    "or_break", "or_continue", "or_else", "or_return", "package", "proc", "return", "size_of",
    "struct", "switch", "transmute", "true", "type_of", "typeid", "union", "using", "when",
    "where",
};
static const char *const kOdinTypes[] = {
    "any", "b16", "b32", "b64", "b8", "bool", "byte", "complex128", "complex32", "complex64",
    "cstring", "f16", "f16be", "f16le", "f32", "f32be", "f32le", "f64", "f64be", "f64le",
    "i128", "i128be", "i128le", "i16", "i16be", "i16le", "i32", "i32be", "i32le", "i64",
    "i64be", "i64le", "i8", "int", "quaternion128", "quaternion256", "quaternion64", "rawptr",
    "rune", "string", "u128", "u128be", "u128le", "u16", "u16be", "u16le", "u32", "u32be",
    "u32le", "u64", "u64be", "u64le", "u8", "uint", "uintptr",
};

static const SynLangSpec kSynLangSpecs[SYN_LANG_COUNT] = {
    /* SYN_LANG_PLAIN */
    { "Code", 0u, SYN_WEMPTY, SYN_WEMPTY },
    /* SYN_LANG_C */
    { "C",
      SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
      SYNF_PREPROC_HASH | SYNF_FUNC_CALL | SYNF_STR_PREFIX,
      SYN_WLIST(kKwC), SYN_WLIST(kTyC) },
    /* SYN_LANG_CPP */
    { "C++",
      SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
      SYNF_PREPROC_HASH | SYNF_FUNC_CALL | SYNF_STR_PREFIX,
      SYN_WLIST(kKwCpp), SYN_WLIST(kTyCpp) },
    /* SYN_LANG_PYTHON */
    { "Python",
      SYNF_CMT_HASH | SYNF_STR_DOUBLE | SYNF_STR_SINGLE | SYNF_STR_TRIPLE |
      SYNF_PREPROC_AT | SYNF_FUNC_CALL | SYNF_STR_PREFIX,
      SYN_WLIST(kKwPy), SYN_WLIST(kTyPy) },
    /* SYN_LANG_RUST */
    { "Rust",
      SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
      SYNF_PREPROC_HASH | SYNF_RUST_LIFETIME | SYNF_FUNC_CALL,
      SYN_WLIST(kKwRust), SYN_WLIST(kTyRust) },
    /* SYN_LANG_JS */
    { "JavaScript",
      SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
      SYNF_STR_BACKTICK | SYNF_PREPROC_AT | SYNF_FUNC_CALL,
      SYN_WLIST(kKwJs), SYN_WLIST(kTyJs) },
    /* SYN_LANG_SHELL */
    { "Shell",
      SYNF_CMT_HASH | SYNF_STR_DOUBLE | SYNF_STR_SINGLE | SYNF_STR_BACKTICK | SYNF_SHELL_VARS,
      SYN_WLIST(kKwSh), SYN_WLIST(kTySh) },
    /* SYN_LANG_GO */
    { "Go",
      SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
      SYNF_STR_BACKTICK | SYNF_FUNC_CALL,
      SYN_WLIST(kKwGo), SYN_WLIST(kTyGo) },
    /* SYN_LANG_JAVA */
    { "Java",
      SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
      SYNF_PREPROC_AT | SYNF_FUNC_CALL,
      SYN_WLIST(kKwJava), SYN_WLIST(kTyJava) },
    /* SYN_LANG_CSHARP */
    { "C#",
      SYNF_CMT_SLASH | SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE |
      SYNF_PREPROC_HASH | SYNF_FUNC_CALL | SYNF_STR_PREFIX,
      SYN_WLIST(kKwCs), SYN_WLIST(kTyCs) },
    /* SYN_LANG_SQL */
    { "SQL",
      SYNF_CMT_DASH | SYNF_CMT_BLOCK | SYNF_STR_SINGLE | SYNF_STR_DOUBLE |
      SYNF_NOCASE_KW | SYNF_FUNC_CALL,
      SYN_WLIST(kKwSql), SYN_WLIST(kTySql) },
    /* SYN_LANG_HTML */
    { "HTML", 0u, SYN_WEMPTY, SYN_WEMPTY },
    /* SYN_LANG_CSS */
    { "CSS",
      SYNF_CMT_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE | SYNF_PREPROC_AT |
      SYNF_IDENT_DASH | SYNF_HASH_HEX | SYNF_FUNC_CALL,
      SYN_WLIST(kKwCss), SYN_WLIST(kTyCss) },
    /* SYN_LANG_JSON */
    { "JSON",
      SYNF_STR_DOUBLE | SYNF_JSON_KEYS,
      SYN_WLIST(kKwJson), SYN_WEMPTY },
    /* SYN_LANG_ASM */
    { "Assembly",
      SYNF_CMT_SEMI | SYNF_CMT_HASH | SYNF_CMT_SLASH | SYNF_CMT_BLOCK |
      SYNF_STR_DOUBLE | SYNF_STR_SINGLE | SYNF_NOCASE_KW,
      SYN_WLIST(kKwAsm), SYN_WLIST(kTyAsm) },
    /* SYN_LANG_LUA */
    { "Lua",
      SYNF_CMT_DASH | SYNF_CMT_LUA_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE | SYNF_FUNC_CALL,
      SYN_WLIST(kKwLua), SYN_WLIST(kTyLua) },
    /* SYN_LANG_ZIG */
    { "Zig",
      SYNF_CMT_SLASH | SYNF_STR_DOUBLE | SYNF_STR_SINGLE | SYNF_PREPROC_AT | SYNF_FUNC_CALL,
      SYN_WLIST(kKwZig), SYN_WLIST(kTyZig) },
    /* SYN_LANG_HASKELL */
    { "Haskell",
      SYNF_CMT_DASH | SYNF_CMT_HS_BLOCK | SYNF_STR_DOUBLE | SYNF_STR_SINGLE,
      SYN_WLIST(kKwHs), SYN_WLIST(kTyHs) },
    /* SYN_LANG_LISP */
    { "Lisp",
      SYNF_CMT_SEMI | SYNF_STR_DOUBLE | SYNF_IDENT_DASH,
      SYN_WLIST(kKwLisp), SYN_WEMPTY },
    /* SYN_LANG_DIFF */
    { "Diff", 0u, SYN_WEMPTY, SYN_WEMPTY },
    /* SYN_LANG_INI */
    { "INI", 0u, SYN_WEMPTY, SYN_WEMPTY },
    /* SYN_LANG_MARKDOWN */
    { "Markdown", 0u, SYN_WEMPTY, SYN_WEMPTY },
    /* SYN_LANG_ODIN */
    { "Odin", 0u, SYN_WLIST(kOdinKw), SYN_WLIST(kOdinTypes) },
    /* SYN_LANG_TOML */
    { "TOML", 0u, SYN_WEMPTY, SYN_WEMPTY },
    /* SYN_LANG_CSV */
    { "CSV", 0u, SYN_WEMPTY, SYN_WEMPTY },
    /* SYN_LANG_TSV */
    { "TSV", 0u, SYN_WEMPTY, SYN_WEMPTY },
};

#undef SYN_WLIST
#undef SYN_WEMPTY

enum {
    SYN_W_TINY     = 1,
    SYN_W_LOW      = 2,
    SYN_W_MED      = 4,
    SYN_W_HIGH     = 6,
    SYN_W_STRONG   = 9,
    SYN_W_DECISIVE = 14,
};

typedef struct {
    const char *word;
    SynLang     lang;
    u8          weight;
    u8          req_upper; /* 1: require uppercase first char; 2: case-insensitive */
} SynDetectWord;

#define SYN_DW(w, l, wt, ru) { (w), (l), (u8)(wt), (u8)(ru) }

/* Strictly sorted in ascending lowercase ASCII order (verified by syn_verify_tables_sorted). */
static const SynDetectWord kDetectWords[] = {
    SYN_DW("__init__",    SYN_LANG_PYTHON,  SYN_W_DECISIVE, 0),
    SYN_DW("__name__",    SYN_LANG_PYTHON,  SYN_W_DECISIVE, 0),
    SYN_DW("anytype",     SYN_LANG_ZIG,     SYN_W_STRONG,   0),
    SYN_DW("awk",         SYN_LANG_SHELL,   SYN_W_HIGH,     0),
    SYN_DW("calloc",      SYN_LANG_C,       SYN_W_HIGH,     0),
    SYN_DW("chan",        SYN_LANG_GO,      SYN_W_HIGH,     0),
    SYN_DW("chmod",       SYN_LANG_SHELL,   SYN_W_HIGH,     0),
    SYN_DW("comptime",    SYN_LANG_ZIG,     SYN_W_DECISIVE, 0),
    SYN_DW("constexpr",   SYN_LANG_CPP,     SYN_W_STRONG,   0),
    SYN_DW("cout",        SYN_LANG_CPP,     SYN_W_HIGH,     0),
    SYN_DW("curl",        SYN_LANG_SHELL,   SYN_W_MED,      0),
    SYN_DW("defer",       SYN_LANG_GO,      SYN_W_MED,      0),
    SYN_DW("deriving",    SYN_LANG_HASKELL, SYN_W_DECISIVE, 0),
    SYN_DW("eax",         SYN_LANG_ASM,     SYN_W_HIGH,     2),
    SYN_DW("echo",        SYN_LANG_SHELL,   SYN_W_MED,      0),
    SYN_DW("elif",        SYN_LANG_PYTHON,  SYN_W_STRONG,   0),
    SYN_DW("elseif",      SYN_LANG_LUA,     SYN_W_STRONG,   0),
    SYN_DW("errdefer",    SYN_LANG_ZIG,     SYN_W_DECISIVE, 0),
    SYN_DW("esac",        SYN_LANG_SHELL,   SYN_W_STRONG,   0),
    SYN_DW("ffmpeg",      SYN_LANG_SHELL,   SYN_W_HIGH,     0),
    SYN_DW("fi",          SYN_LANG_SHELL,   SYN_W_MED,      0),
    SYN_DW("foreach",     SYN_LANG_CSHARP,  SYN_W_HIGH,     0),
    SYN_DW("fprintf",     SYN_LANG_C,       SYN_W_HIGH,     0),
    SYN_DW("from",        SYN_LANG_SQL,     SYN_W_LOW,      2),
    SYN_DW("func",        SYN_LANG_GO,      SYN_W_STRONG,   0),
    SYN_DW("function",    SYN_LANG_JS,      SYN_W_HIGH,     0),
    SYN_DW("git",         SYN_LANG_SHELL,   SYN_W_MED,      0),
    SYN_DW("grep",        SYN_LANG_SHELL,   SYN_W_HIGH,     0),
    SYN_DW("impl",        SYN_LANG_RUST,    SYN_W_STRONG,   0),
    SYN_DW("implements",  SYN_LANG_JAVA,    SYN_W_HIGH,     0),
    SYN_DW("iostream",    SYN_LANG_CPP,     SYN_W_DECISIVE, 0),
    SYN_DW("ipairs",      SYN_LANG_LUA,     SYN_W_STRONG,   0),
    SYN_DW("jmp",         SYN_LANG_ASM,     SYN_W_MED,      2),
    SYN_DW("lambda",      SYN_LANG_PYTHON,  SYN_W_MED,      0),
    SYN_DW("malloc",      SYN_LANG_C,       SYN_W_HIGH,     0),
    SYN_DW("memcpy",      SYN_LANG_C,       SYN_W_HIGH,     0),
    SYN_DW("memset",      SYN_LANG_C,       SYN_W_HIGH,     0),
    SYN_DW("mov",         SYN_LANG_ASM,     SYN_W_MED,      2),
    SYN_DW("newtype",     SYN_LANG_HASKELL, SYN_W_DECISIVE, 0),
    SYN_DW("none",        SYN_LANG_PYTHON,  SYN_W_MED,      1),
    SYN_DW("nullptr",     SYN_LANG_CPP,     SYN_W_STRONG,   0),
    SYN_DW("orelse",      SYN_LANG_ZIG,     SYN_W_STRONG,   0),
    SYN_DW("package",     SYN_LANG_GO,      SYN_W_HIGH,     0),
    SYN_DW("printf",      SYN_LANG_C,       SYN_W_MED,      0),
    SYN_DW("rax",         SYN_LANG_ASM,     SYN_W_HIGH,     2),
    SYN_DW("rdi",         SYN_LANG_ASM,     SYN_W_HIGH,     2),
    SYN_DW("rsp",         SYN_LANG_ASM,     SYN_W_HIGH,     2),
    SYN_DW("sed",         SYN_LANG_SHELL,   SYN_W_HIGH,     0),
    SYN_DW("select",      SYN_LANG_SQL,     SYN_W_HIGH,     2),
    SYN_DW("size_t",      SYN_LANG_C,       SYN_W_MED,      0),
    SYN_DW("sizeof",      SYN_LANG_C,       SYN_W_MED,      0),
    SYN_DW("snprintf",    SYN_LANG_C,       SYN_W_HIGH,     0),
    SYN_DW("static_cast", SYN_LANG_CPP,     SYN_W_STRONG,   0),
    SYN_DW("sudo",        SYN_LANG_SHELL,   SYN_W_HIGH,     0),
    SYN_DW("syscall",     SYN_LANG_ASM,     SYN_W_STRONG,   2),
    SYN_DW("template",    SYN_LANG_CPP,     SYN_W_HIGH,     0),
    SYN_DW("typedef",     SYN_LANG_C,       SYN_W_HIGH,     0),
    SYN_DW("typename",    SYN_LANG_CPP,     SYN_W_HIGH,     0),
    SYN_DW("uint32_t",    SYN_LANG_C,       SYN_W_MED,      0),
    SYN_DW("uint64_t",    SYN_LANG_C,       SYN_W_MED,      0),
    SYN_DW("undefined",   SYN_LANG_JS,      SYN_W_HIGH,     0),
    SYN_DW("where",       SYN_LANG_SQL,     SYN_W_MED,      2),
    SYN_DW("xor",         SYN_LANG_ASM,     SYN_W_LOW,      2),
};

#undef SYN_DW
