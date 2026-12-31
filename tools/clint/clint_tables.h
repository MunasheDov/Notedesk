#pragma once

/*
 * clint_tables.h — Symbol Classification Tables, Iterative Path Matcher & INI Config Loader.
 * Freestanding C11 (zero libc, zero POSIX, zero project-specific paths).
 */

/* ---- Character Helpers ---- */

static inline b32 clint_is_ident_start(u8 c) {
    return ascii_is_alpha(c) || c == '_';
}

static inline b32 clint_is_ident_char(u8 c) {
    return ascii_is_alnum(c) || c == '_';
}

static inline b32 clint_list_contains(Str tok, const char *const *table, isize count) {
    for (isize i = 0; i < count; ++i) {
        if (str_eq_cstr(tok, table[i])) return 1;
    }
    return 0;
}

static inline b32 clint_list_contains_nocase(Str tok, const char *const *table, isize count) {
    for (isize i = 0; i < count; ++i) {
        if (str_eq_nocase(tok, str_from_cstr(table[i]))) return 1;
    }
    return 0;
}

/* ---- Path Pattern Matching (Iterative, Zero Recursion) ---- */

static inline b32 clint_glob_match(Str text, Str pat) {
    isize ti = 0;
    isize pi = 0;
    isize star_pi = IDX_NONE;
    isize star_ti = 0;
    while (ti < text.len) {
        if (pi < pat.len && (pat.data[pi] == '?' || pat.data[pi] == text.data[ti])) {
            ti++;
            pi++;
        } else if (pi < pat.len && pat.data[pi] == '*') {
            star_pi = pi++;
            star_ti = ti;
        } else if (star_pi != IDX_NONE) {
            pi = star_pi + 1;
            ti = ++star_ti;
        } else {
            return 0;
        }
    }
    while (pi < pat.len && pat.data[pi] == '*') pi++;
    return pi == pat.len;
}

static inline Str clint_normalize_rel(Str path) {
    while (path.len >= 2 && path.data[0] == '.' && path.data[1] == '/') {
        path.data += 2;
        path.len -= 2;
    }
    return path;
}

/*
 * Matches relative paths against a pattern:
 *   - Contains '*' or '?': glob match against full path or basename (if pattern has no '/')
 *   - Ends with '/': directory prefix match ("build/" matches "build/x.c" and "a/build/x.c" and "build")
 *   - Otherwise: exact match against full path
 */
static inline b32 clint_path_match(Str path, Str pat) {
    path = clint_normalize_rel(path);
    pat = clint_normalize_rel(pat);
    if (pat.len <= 0 || path.len <= 0) return 0;

    b32 has_glob = 0;
    b32 has_slash = 0;
    for (isize i = 0; i < pat.len; ++i) {
        if (pat.data[i] == '*' || pat.data[i] == '?') has_glob = 1;
        if (pat.data[i] == '/') has_slash = 1;
    }
    if (has_glob) {
        if (clint_glob_match(path, pat)) return 1;
        if (!has_slash) {
            isize last_slash = IDX_NONE;
            for (isize i = 0; i < path.len; ++i) {
                if (path.data[i] == '/') last_slash = i;
            }
            Str base = (last_slash >= 0) ? str_slice(path, last_slash + 1, path.len) : path;
            return clint_glob_match(base, pat);
        }
        return 0;
    }
    if (pat.data[pat.len - 1] == '/') {
        if (str_starts_with(path, pat)) return 1;
        Str dir_no_slash = str_slice(pat, 0, pat.len - 1);
        if (str_eq(path, dir_no_slash)) return 1;
        /* Match nested directory segment "/dir/" */
        isize start = 0;
        while (start < path.len) {
            isize slash = start;
            while (slash < path.len && path.data[slash] != '/') slash++;
            Str seg = str_slice(path, start, slash);
            if (str_eq(seg, dir_no_slash)) return 1;
            start = slash + 1;
        }
        return 0;
    }
    return str_eq(path, pat);
}

static inline b32 clint_patlist_matches(const ClintPatList *list, Str path) {
    for (isize i = 0; i < list->count; ++i) {
        if (clint_path_match(path, list->items[i])) return 1;
    }
    return 0;
}

static inline b32 clint_has_code_ext(Str path, b32 allow_cpp) {
    if (str_ends_with_nocase(path, STR(".c")) || str_ends_with_nocase(path, STR(".h"))) {
        return 1;
    }
    if (allow_cpp) {
        return str_ends_with_nocase(path, STR(".cpp")) ||
               str_ends_with_nocase(path, STR(".hpp")) ||
               str_ends_with_nocase(path, STR(".cc")) ||
               str_ends_with_nocase(path, STR(".hh"));
    }
    return 0;
}

static inline b32 clint_is_generated_filename(Str path) {
    isize last_slash = IDX_NONE;
    for (isize i = 0; i < path.len; ++i) {
        if (path.data[i] == '/') last_slash = i;
    }
    Str name = (last_slash >= 0) ? str_slice(path, last_slash + 1, path.len) : path;
    isize last_dot = IDX_NONE;
    for (isize i = 0; i < name.len; ++i) {
        if (name.data[i] == '.') last_dot = i;
    }
    Str stem = (last_dot >= 0) ? str_slice(name, 0, last_dot) : name;
    static const char *const kGenSuffix[] = {
        "_generated", "-generated", ".generated",
        "_gen", "-gen", ".gen", ".pb", ".tab",
    };
    for (isize i = 0; i < countof(kGenSuffix); ++i) {
        if (str_ends_with_nocase(stem, str_from_cstr(kGenSuffix[i]))) return 1;
    }
    return 0;
}

enum { CLINT_GEN_HEADER_SCAN_BYTES = 512 };

static inline b32 clint_is_generated_header(const u8 *buf, usize len) {
    isize n = (len < (usize)CLINT_GEN_HEADER_SCAN_BYTES) ? (isize)len : CLINT_GEN_HEADER_SCAN_BYTES;
    Str head = str_make(buf, n);
    static const char *const kPhrases[] = {
        "auto-generated", "auto generated", "autogenerated",
        "generated by", "generated file", "do not edit",
    };
    for (isize i = 0; i < countof(kPhrases); ++i) {
        if (str_contains_nocase(head, str_from_cstr(kPhrases[i]))) return 1;
    }
    return 0;
}

/* ---- Language & Rule Symbol Tables ---- */

static inline b32 clint_is_legacy_type(Str tok) {
    static const char *const kLegacy[] = {
        "S8", "S16", "S32", "S64", "U8", "U16", "U32", "U64", "F32", "F64", "B32",
        "int8_t", "int16_t", "int32_t", "int64_t",
        "uint8_t", "uint16_t", "uint32_t", "uint64_t",
        "size_t", "ssize_t", "ptrdiff_t", "uintptr_t", "intptr_t",
        "int8", "int16", "int32", "int64",
        "uint8", "uint16", "uint32", "uint64",
    };
    return clint_list_contains(tok, kLegacy, countof(kLegacy));
}

static inline b32 clint_is_libc_header(Str hdr) {
    static const char *const kLibcHdrs[] = {
        "stdio.h", "stdlib.h", "string.h", "strings.h", "ctype.h",
        "math.h", "assert.h", "stdint.h", "stddef.h", "stdbool.h",
    };
    return clint_list_contains_nocase(hdr, kLibcHdrs, countof(kLibcHdrs));
}

static inline b32 clint_is_posix_header(Str hdr) {
    static const char *const kPosixHdrs[] = {
        "unistd.h", "pthread.h", "dirent.h", "dlfcn.h", "fcntl.h", "limits.h", "locale.h",
        "poll.h", "signal.h", "errno.h", "time.h", "setjmp.h", "libgen.h", "termios.h",
        "netdb.h", "semaphore.h", "sched.h", "spawn.h", "glob.h", "fnmatch.h", "regex.h",
        "pwd.h", "grp.h", "ft2build.h", "jpeglib.h", "png.h",
        "windows.h", "winsock2.h", "winhttp.h", "objbase.h", "psapi.h", "shellapi.h",
        "wincodec.h", "mfapi.h", "mfidl.h", "mfreadwrite.h", "mmsystem.h",
    };
    if (clint_list_contains_nocase(hdr, kPosixHdrs, countof(kPosixHdrs))) return 1;
    if (str_ends_with(hdr, STR(".h")) &&
        (str_starts_with(hdr, STR("sys/")) ||
         str_starts_with(hdr, STR("linux/")) ||
         str_starts_with(hdr, STR("netinet/")) ||
         str_starts_with(hdr, STR("arpa/")) ||
         str_starts_with(hdr, STR("X11/")) ||
         str_starts_with(hdr, STR("GL/")) ||
         str_starts_with(hdr, STR("alsa/")) ||
         str_starts_with(hdr, STR("freetype/")))) {
        return 1;
    }
    return 0;
}

static inline b32 clint_is_stl_header(Str hdr) {
    static const char *const kStl[] = {
        "vector", "string", "unordered_map", "map", "set", "unordered_set",
        "memory", "iostream", "sstream", "fstream", "algorithm", "functional",
        "thread", "mutex", "future", "queue", "stack", "deque", "list", "array",
        "optional", "variant", "any", "tuple", "chrono", "filesystem",
    };
    return clint_list_contains(hdr, kStl, countof(kStl));
}

static inline b32 clint_is_libc_call(Str tok) {
    static const char *const kCalls[] = {
        "strlen", "strnlen", "strcmp", "strncmp", "strcasecmp", "strncasecmp",
        "strcpy", "strncpy", "strcat", "strncat", "strdup", "strndup",
        "strchr", "strrchr", "strstr", "strtok", "strtok_r", "strspn", "strcspn", "strpbrk",
        "wcslen", "wcsncpy", "wcscpy", "wcsrchr", "wcscmp", "_snwprintf",
        "memcpy", "memmove", "memset", "memcmp", "memchr",
        "snprintf", "vsnprintf", "sprintf", "vsprintf", "sscanf",
        "printf", "fprintf", "vprintf", "vfprintf", "puts", "fputs", "fputc", "fgets", "fgetc",
        "fopen", "fclose", "fread", "fwrite", "fseek", "ftell", "fflush", "fscanf",
        "setvbuf", "open_memstream", "fmemopen",
        "atoi", "atof", "atol", "strtol", "strtoul", "strtoll", "strtoull", "strtod", "strtof",
        "qsort", "bsearch",
        "malloc", "calloc", "realloc", "free", "exit", "abort",
        "fabsf", "fabs", "floorf", "floor", "ceilf", "ceil", "pow", "powf", "sqrtf", "expf",
        "abs", "labs", "llabs",
        "isalnum", "isalpha", "isdigit", "isspace", "tolower", "toupper",
    };
    return clint_list_contains(tok, kCalls, countof(kCalls));
}

static inline b32 clint_is_posix_call(Str tok) {
    static const char *const kPosixCalls[] = {
        "open", "close", "read", "write", "pread", "pwrite", "lseek",
        "fsync", "fdatasync", "ftruncate", "stat", "fstat", "lstat",
        "mkdir", "rmdir", "unlink", "rename", "opendir", "readdir", "closedir",
        "chdir", "getcwd", "access", "chmod", "chown", "symlink", "readlink", "realpath",
        "fork", "vfork", "execv", "execve", "execvp", "waitpid",
        "pipe", "pipe2", "dup", "dup2", "kill", "sigaction",
        "mmap", "munmap", "mprotect", "dlopen", "dlsym", "dlclose",
        "pthread_create", "pthread_join", "pthread_mutex_lock", "pthread_mutex_unlock",
        "pthread_cond_wait", "pthread_cond_signal",
        "poll", "ppoll", "epoll_create", "epoll_create1", "epoll_wait",
        "socket", "setsockopt", "getsockopt", "getaddrinfo",
        "clock_gettime", "gettimeofday", "nanosleep", "usleep", "sleep",
        "sysconf", "getenv", "setenv", "unsetenv", "system", "popen", "pclose",
        "isatty", "fcntl", "ioctl", "getpid", "getuid",
    };
    return clint_list_contains(tok, kPosixCalls, countof(kPosixCalls));
}

static inline b32 clint_is_allowed_magic_num(Str tok, b32 after_shift) {
    static const char *const kAllow[] = {
        "0", "1", "2", "0u", "1u", "2u", "0U", "1U", "2U", "0L", "1L", "2L",
        "0ULL", "1ULL", "0ull", "1ull", "0LL", "1LL", "0ll", "1ll",
        "0.0", "1.0", "0.5", "0.0f", "1.0f", "0.5f",
    };
    if (clint_list_contains(tok, kAllow, countof(kAllow))) return 1;
    if (after_shift) {
        static const char *const kShifts[] = {
            "8", "16", "24", "32", "8u", "16u", "24u", "32u",
        };
        if (clint_list_contains(tok, kShifts, countof(kShifts))) return 1;
    }
    return 0;
}

static inline b32 clint_is_rep_keyword(Str tok) {
    static const char *const kKw[] = {
        "auto", "break", "case", "char", "const", "continue", "default", "do",
        "double", "else", "enum", "extern", "float", "for", "goto", "if", "inline",
        "int", "long", "register", "restrict", "return", "short", "signed", "sizeof",
        "static", "struct", "switch", "typedef", "union", "unsigned", "void",
        "volatile", "while", "_Alignas", "_Alignof", "_Atomic", "_Bool", "_Complex",
        "_Generic", "_Imaginary", "_Noreturn", "_Static_assert", "_Thread_local",
        "alignas", "alignof", "bool", "false", "static_assert",
        "thread_local", "true", "typeof", "typeof_unqual",
        "namespace", "template", "typename", "using", "nullptr", "constexpr",
        "operator", "new", "delete", "class", "public", "private", "protected",
        "override", "final", "noexcept", "explicit", "mutable", "virtual",
        "u8", "u16", "u32", "u64", "i8", "i16", "i32", "i64",
        "f32", "f64", "b32", "isize", "usize", "uptr",
    };
    return clint_list_contains(tok, kKw, countof(kKw));
}

static inline b32 clint_is_rep_exec_word(Str tok) {
    static const char *const kExec[] = {
        "if", "while", "for", "switch", "continue", "do", "else", "goto",
    };
    return clint_list_contains(tok, kExec, countof(kExec));
}

static inline b32 clint_is_rep_exec_op(Str tok) {
    static const char *const kOps[] = {
        "++", "--", "+=", "-=", "*=", "/=", "%=", "|=", "^=", "&=", "<<=", ">>=",
    };
    return clint_list_contains(tok, kOps, countof(kOps));
}

static inline b32 clint_is_crt_mem_sym(Str tok) {
    return str_eq(tok, STR("memcpy")) || str_eq(tok, STR("memset")) ||
           str_eq(tok, STR("memmove")) || str_eq(tok, STR("memcmp"));
}

/* ---- INI Configuration Loader (Freestanding) ---- */

enum {
    CLINT_SEC_NONE       = 0,
    CLINT_SEC_CLINT      = 1,
    CLINT_SEC_EXCLUDE    = 2,
    CLINT_SEC_BOUNDARIES = 3,
};

static inline void clint_patlist_add_csv(Arena *a, ClintPatList *list, Str csv) {
    while (csv.len > 0) {
        Cut c = str_cut(csv, ',');
        clint_patlist_add(a, list, c.head);
        if (!c.ok) break;
        csv = c.tail;
    }
}

static inline b32 clint_config_load_ini(Arena *a, ClintConfig *cfg, Str text, StrBuf *err) {
    i32 sec = CLINT_SEC_NONE;
    u32 line_no = 0;
    Str rem = text;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        line_no++;
        Str line = ln.head;
        /* Strip trailing comments (# or ;) */
        for (isize i = 0; i < line.len; ++i) {
            if (line.data[i] == '#' || line.data[i] == ';') {
                line = str_slice(line, 0, i);
                break;
            }
        }
        line = str_trim(line);
        if (line.len == 0) continue;

        if (line.data[0] == '[') {
            if (line.data[line.len - 1] != ']') {
                if (err) sb_fmt(err, "config:%u bad section header", line_no);
                return 0;
            }
            Str name = str_trim(str_slice(line, 1, line.len - 1));
            if (str_eq_nocase(name, STR("clint"))) sec = CLINT_SEC_CLINT;
            else if (str_eq_nocase(name, STR("exclude"))) sec = CLINT_SEC_EXCLUDE;
            else if (str_eq_nocase(name, STR("boundaries"))) sec = CLINT_SEC_BOUNDARIES;
            else {
                if (err) sb_fmt(err, "config:%u unknown section [%.*s]", line_no, (i32)name.len, name.cdata);
                return 0;
            }
            continue;
        }

        Cut kv = str_cut(line, '=');
        if (!kv.ok) {
            if (err) sb_fmt(err, "config:%u expected key = value", line_no);
            return 0;
        }
        Str key = str_trim(kv.head);
        Str val = str_trim(kv.tail);

        if (sec == CLINT_SEC_CLINT) {
            i64 iv = 0;
            if (str_eq(key, STR("roots"))) {
                clint_patlist_add_csv(a, &cfg->roots, val);
            } else if (str_eq(key, STR("max_file_lines"))) {
                if (!str_parse_i64(val, &iv) || iv < 0) {
                    if (err) sb_fmt(err, "config:%u invalid integer for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                cfg->max_file_lines = (u32)iv;
            } else if (str_eq(key, STR("rep_min_tokens"))) {
                if (!str_parse_i64(val, &iv) || iv <= 0) {
                    if (err) sb_fmt(err, "config:%u invalid positive integer for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                if (iv < CLINT_REP_MIN_FLOOR) iv = CLINT_REP_MIN_FLOOR;
                if (iv > CLINT_REP_MAX_WINDOW) iv = CLINT_REP_MAX_WINDOW;
                cfg->rep_min_tokens = (u32)iv;
            } else if (str_eq(key, STR("rep_bucket_limit"))) {
                if (!str_parse_i64(val, &iv) || iv <= 0) {
                    if (err) sb_fmt(err, "config:%u invalid positive integer for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                cfg->rep_bucket_limit = (u32)iv;
            } else if (str_eq(key, STR("max_diags_file"))) {
                if (!str_parse_i64(val, &iv) || iv < 0) {
                    if (err) sb_fmt(err, "config:%u invalid integer for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                cfg->max_diags_file = (u32)iv;
            } else if (str_eq(key, STR("max_rep_findings"))) {
                if (!str_parse_i64(val, &iv) || iv < 0) {
                    if (err) sb_fmt(err, "config:%u invalid integer for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                cfg->max_rep_findings = (u32)iv;
            } else if (str_eq(key, STR("strict_rep"))) {
                if (!str_parse_i64(val, &iv) || (iv != 0 && iv != 1)) {
                    if (err) sb_fmt(err, "config:%u expected 0 or 1 for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                cfg->strict_rep = iv != 0;
            } else if (str_eq(key, STR("forbid_stl"))) {
                if (!str_parse_i64(val, &iv) || (iv != 0 && iv != 1)) {
                    if (err) sb_fmt(err, "config:%u expected 0 or 1 for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                cfg->forbid_stl = iv != 0;
            } else if (str_eq(key, STR("allow_cpp_ext"))) {
                if (!str_parse_i64(val, &iv) || (iv != 0 && iv != 1)) {
                    if (err) sb_fmt(err, "config:%u expected 0 or 1 for '%.*s'", line_no, (i32)key.len, key.cdata);
                    return 0;
                }
                cfg->allow_cpp_ext = iv != 0;
            } else {
                if (err) sb_fmt(err, "config:%u unknown key '%.*s' in [clint]", line_no, (i32)key.len, key.cdata);
                return 0;
            }
        } else if (sec == CLINT_SEC_EXCLUDE) {
            if (str_eq(key, STR("skip"))) clint_patlist_add_csv(a, &cfg->skip_paths, val);
            else if (str_eq(key, STR("libc"))) clint_patlist_add_csv(a, &cfg->libc_exclude, val);
            else if (str_eq(key, STR("posix"))) clint_patlist_add_csv(a, &cfg->posix_exclude, val);
            else if (str_eq(key, STR("types"))) clint_patlist_add_csv(a, &cfg->type_exclude, val);
            else if (str_eq(key, STR("raw_long"))) clint_patlist_add_csv(a, &cfg->raw_long_exclude, val);
            else if (str_eq(key, STR("magic"))) clint_patlist_add_csv(a, &cfg->magic_exclude, val);
            else if (str_eq(key, STR("crt_mem"))) clint_patlist_add_csv(a, &cfg->crt_mem_files, val);
            else if (str_eq(key, STR("rep"))) clint_patlist_add_csv(a, &cfg->rep_exclude, val);
            else {
                if (err) sb_fmt(err, "config:%u unknown key '%.*s' in [exclude]", line_no, (i32)key.len, key.cdata);
                return 0;
            }
        } else if (sec == CLINT_SEC_BOUNDARIES) {
            while (val.len > 0) {
                Cut c = str_cut(val, ',');
                clint_config_add_boundary(a, cfg, key, c.head);
                if (!c.ok) break;
                val = c.tail;
            }
        } else {
            if (err) sb_fmt(err, "config:%u key '%.*s' outside any section", line_no, (i32)key.len, key.cdata);
            return 0;
        }
    }
    return 1;
}
