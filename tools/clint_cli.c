/*
 * clint — Agent-First C/C++ Style, Libc/POSIX Boundary & Repetition Checker CLI.
 *
 * Built on tools/clint/clint.h + base/nob.h (zero project-specific hardcoding;
 * auto-loads .clint.ini when present, cross-platform POSIX + Win32).
 */

#include "base/nob.h"
#include "tools/clint/clint.h"

enum {
    CLI_PATH_CAP        = 1024,
    CLI_DIR_STACK_MAX   = 2048,
    CLI_INIT_CAP        = 64,
    CLI_GIT_CAP_INIT    = 4096,
    CLI_GIT_HUNK_MAX    = 4096,
    CLI_ARENA_KB        = 64,
    CLI_ERR_CAP         = 256,
    CLI_EXEC_FAIL_CODE  = 127,
    CLI_DEC_BASE        = 10,
    CLI_GIT_SHA_PAD     = 80,
    CLI_GIT_ARGV_PAD    = 14,
    CLI_DIFF_PREFIX_LEN = 6,
    CLI_WIN_CMD_CAP     = 32768,
};

typedef struct {
    char **items;
    usize  count;
    usize  cap;
} StrVec;

static void strvec_free(StrVec *v) {
    for (usize i = 0; i < v->count; ++i) os_mem_free(v->items[i]);
    os_mem_free(v->items);
    mem_zero(v, sizeof(*v));
}

static b32 strvec_push_copy(StrVec *v, const char *s, isize len) {
    char **g = (char **)clint_vec_grow(v->items, &v->cap, v->count + 1u, sizeof(char *));
    if (!g) return 0;
    v->items = g;
    char *copy = (char *)os_mem_alloc((usize)len + 1u);
    if (!copy) return 0;
    if (len > 0) mem_copy(copy, s, (usize)len);
    copy[len] = 0;
    v->items[v->count++] = copy;
    return 1;
}

static void strvec_sort_dedup(StrVec *v) {
    for (usize i = 1; i < v->count; ++i) {
        char *key = v->items[i];
        usize j = i;
        while (j > 0u && cstr_cmp(key, v->items[j - 1u]) < 0) {
            v->items[j] = v->items[j - 1u];
            j--;
        }
        v->items[j] = key;
    }
    usize out = 0u;
    for (usize i = 0; i < v->count; ++i) {
        if (out > 0u && cstr_eq(v->items[out - 1u], v->items[i])) {
            os_mem_free(v->items[i]);
            continue;
        }
        v->items[out++] = v->items[i];
    }
    v->count = out;
}

static b32 strvec_contains(const StrVec *v, const char *s) {
    usize lo = 0u;
    usize hi = v->count;
    while (lo < hi) {
        usize mid = lo + (hi - lo) / 2u;
        i32 c = cstr_cmp(v->items[mid], s);
        if (c < 0) lo = mid + 1u;
        else if (c > 0) hi = mid;
        else return 1;
    }
    return 0;
}

/* ---- Iterative Cross-Platform File Collector ---- */

static b32 path_is_dir(const char *path) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
#else
    struct stat st;
    if (lstat(path, &st) != 0) return 0;
    return S_ISDIR(st.st_mode);
#endif
}

static void collect_path(const ClintConfig *cfg, const char *root, StrVec *out) {
    if (!root || !root[0]) return;
    char clean_root[CLI_PATH_CAP];
    isize rlen = cstr_copy_cstr(clean_root, (isize)sizeof(clean_root), root);
    while (rlen > 1 && (clean_root[rlen - 1] == '/' || clean_root[rlen - 1] == '\\')) {
        clean_root[--rlen] = 0;
    }
    if (!path_is_dir(clean_root)) {
        Str rps = clint_normalize_rel(str_from_cstr(clean_root));
        if (clint_has_code_ext(rps, cfg->allow_cpp_ext) &&
            !clint_patlist_matches(&cfg->skip_paths, rps)) {
            strvec_push_copy(out, rps.cdata, rps.len);
        }
        return;
    }

    StrVec stack = {0};
    strvec_push_copy(&stack, clean_root, rlen);

    while (stack.count > 0u) {
        char *cur = stack.items[--stack.count];
        b32 is_dot = cstr_eq(cur, ".");

#ifdef _WIN32
        char pat[CLI_PATH_CAP];
        cstr_fmt(pat, (isize)sizeof(pat), "%s\\*", cur);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                const char *name = fd.cFileName;
                if (cstr_eq(name, ".") || cstr_eq(name, "..") || name[0] == '.') continue;
                char child[CLI_PATH_CAP];
                if (is_dot) cstr_copy_cstr(child, (isize)sizeof(child), name);
                else cstr_fmt(child, (isize)sizeof(child), "%s/%s", cur, name);
                Str cs = clint_normalize_rel(str_from_cstr(child));
                if (clint_patlist_matches(&cfg->skip_paths, cs)) continue;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    if (stack.count < CLI_DIR_STACK_MAX) {
                        strvec_push_copy(&stack, cs.cdata, cs.len);
                    }
                } else if (clint_has_code_ext(cs, cfg->allow_cpp_ext)) {
                    strvec_push_copy(out, cs.cdata, cs.len);
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
#else
        DIR *d = opendir(cur);
        if (d) {
            struct dirent *ent = 0;
            while ((ent = readdir(d)) != 0) {
                const char *name = ent->d_name;
                if (cstr_eq(name, ".") || cstr_eq(name, "..") || name[0] == '.') continue;
                char child[CLI_PATH_CAP];
                if (is_dot) cstr_copy_cstr(child, (isize)sizeof(child), name);
                else cstr_fmt(child, (isize)sizeof(child), "%s/%s", cur, name);
                struct stat st;
                if (lstat(child, &st) != 0 || S_ISLNK(st.st_mode)) continue;
                Str cs = clint_normalize_rel(str_from_cstr(child));
                if (clint_patlist_matches(&cfg->skip_paths, cs)) continue;
                if (S_ISDIR(st.st_mode)) {
                    if (stack.count < CLI_DIR_STACK_MAX) {
                        strvec_push_copy(&stack, cs.cdata, cs.len);
                    }
                } else if (S_ISREG(st.st_mode) && clint_has_code_ext(cs, cfg->allow_cpp_ext)) {
                    strvec_push_copy(out, cs.cdata, cs.len);
                }
            }
            closedir(d);
        }
#endif
        os_mem_free(cur);
    }
    strvec_free(&stack);
}

/* ---- Optional Git Capture Helper (for --base REV Incremental Repetition Mode) ---- */

static b32 exec_git_capture(const char *const *argv, char **out_buf, usize *out_len) {
    *out_buf = 0;
    *out_len = 0u;
#ifdef _WIN32
    char *cmdline = (char *)os_mem_alloc(CLI_WIN_CMD_CAP);
    if (!cmdline) return 0;
    StrBuf csb = sb_from_buf(cmdline, CLI_WIN_CMD_CAP);
    for (usize ai = 0u; argv[ai]; ++ai) {
        if (ai > 0u) sb_char(&csb, ' ');
        const char *arg = argv[ai];
        b32 need_q = (arg[0] == 0);
        for (const char *p = arg; *p; ++p) {
            if (*p == ' ' || *p == '\t' || *p == '"') {
                need_q = 1;
                break;
            }
        }
        if (!need_q) {
            sb_cstr(&csb, arg);
        } else {
            sb_char(&csb, '"');
            for (const char *p = arg; *p; ++p) {
                if (*p == '"') sb_cstr(&csb, "\\\"");
                else sb_char(&csb, *p);
            }
            sb_char(&csb, '"');
        }
    }
    SECURITY_ATTRIBUTES sa;
    mem_zero(&sa, sizeof(sa));
    sa.nLength = (DWORD)sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE rd = 0;
    HANDLE wr = 0;
    if (!CreatePipe(&rd, &wr, &sa, 0u)) {
        os_mem_free(cmdline);
        return 0;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0u);
    HANDLE nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0u, 0);
    STARTUPINFOA si;
    mem_zero(&si, sizeof(si));
    si.cb = (DWORD)sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError  = (nul != INVALID_HANDLE_VALUE) ? nul : wr;
    si.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    mem_zero(&pi, sizeof(pi));
    BOOL ok = CreateProcessA(0, cmdline, 0, 0, TRUE, 0u, 0, 0, &si, &pi);
    os_mem_free(cmdline);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(rd);
        return 0;
    }
    usize cap = CLI_GIT_CAP_INIT;
    usize len = 0u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) {
        CloseHandle(rd);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return 0;
    }
    for (;;) {
        if (len + 1u >= cap) {
            usize next = cap * 2u;
            char *g = (char *)os_mem_realloc(buf, next);
            if (!g) {
                os_mem_free(buf);
                CloseHandle(rd);
                WaitForSingleObject(pi.hProcess, INFINITE);
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
                return 0;
            }
            buf = g;
            cap = next;
        }
        DWORD got = 0u;
        if (!ReadFile(rd, buf + len, (DWORD)(cap - len - 1u), &got, 0) || got == 0u) break;
        len += (usize)got;
    }
    CloseHandle(rd);
    buf[len] = 0;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1u;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code != 0u) {
        os_mem_free(buf);
        return 0;
    }
    *out_buf = buf;
    *out_len = len;
    return 1;
#else
    int pipefd[2];
    if (pipe(pipefd) != 0) return 0;
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return 0;
    }
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp("git", (char *const *)argv);
        _exit(CLI_EXEC_FAIL_CODE);
    }
    close(pipefd[1]);
    usize cap = CLI_GIT_CAP_INIT;
    usize len = 0u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) {
        close(pipefd[0]);
        waitpid(pid, 0, 0);
        return 0;
    }
    for (;;) {
        if (len + 1u >= cap) {
            usize next = cap * 2u;
            char *g = (char *)os_mem_realloc(buf, next);
            if (!g) {
                os_mem_free(buf);
                close(pipefd[0]);
                waitpid(pid, 0, 0);
                return 0;
            }
            buf = g;
            cap = next;
        }
        isize r = (isize)read(pipefd[0], buf + len, cap - len - 1u);
        if (r > 0) len += (usize)r;
        else if (r == 0) break;
        else if (errno != EINTR) break;
    }
    close(pipefd[0]);
    buf[len] = 0;
    int status = 0;
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        os_mem_free(buf);
        return 0;
    }
    *out_buf = buf;
    *out_len = len;
    return 1;
#endif
}

static u64 parse_u64_prefix(const char *s, const char **end_out) {
    u64 v = 0u;
    while (*s >= '0' && *s <= '9') {
        v = v * (u64)CLI_DEC_BASE + (u64)(*s - '0');
        s++;
    }
    if (end_out) *end_out = s;
    return v;
}

static b32 load_git_diff_context(ClintEngine *eng, const char *base_ref, StrVec *changed_out) {
    char ref_arg[CLI_PATH_CAP];
    cstr_fmt(ref_arg, (isize)sizeof(ref_arg), "%s^{commit}", base_ref);
    const char *rev_argv[] = { "git", "rev-parse", "--verify", "--end-of-options", ref_arg, 0 };
    char *base_sha = 0;
    usize base_len = 0u;
    if (!exec_git_capture(rev_argv, &base_sha, &base_len)) {
        nob_err("clint: invalid git --base '%s'\n", base_ref);
        return 0;
    }
    while (base_len > 0u && (base_sha[base_len - 1u] == '\n' || base_sha[base_len - 1u] == '\r')) {
        base_sha[--base_len] = 0;
    }

    const char *diff_argv[] = { "git", "diff", "--no-renames", "--name-only", "-z", base_sha, "--", ".", 0 };
    const char *new_argv[]  = { "git", "ls-files", "--others", "--exclude-standard", "-z", "--", ".", 0 };
    char *diff_out = 0;
    char *new_out  = 0;
    usize diff_len = 0u;
    usize new_len  = 0u;
    if (!exec_git_capture(diff_argv, &diff_out, &diff_len) ||
        !exec_git_capture(new_argv, &new_out, &new_len)) {
        os_mem_free(base_sha);
        os_mem_free(diff_out);
        os_mem_free(new_out);
        nob_err("clint: git change query failed\n");
        return 0;
    }

    const char *bufs[2] = { diff_out, new_out };
    usize lens[2] = { diff_len, new_len };
    for (i32 bi = 0; bi < 2; ++bi) {
        usize pos = 0u;
        while (pos < lens[bi]) {
            usize start = pos;
            while (pos < lens[bi] && bufs[bi][pos] != 0) pos++;
            if (pos > start) {
                Str ps = clint_normalize_rel(str_make(bufs[bi] + start, (isize)(pos - start)));
                if (clint_has_code_ext(ps, eng->cfg.allow_cpp_ext) &&
                    !clint_patlist_matches(&eng->cfg.skip_paths, ps)) {
                    strvec_push_copy(changed_out, ps.cdata, ps.len);
                }
            }
            pos++;
        }
    }
    strvec_sort_dedup(changed_out);
    os_mem_free(diff_out);
    os_mem_free(new_out);

    eng->has_git_diff = 1;

    /* Feed pre-edit base blobs into delta counter; mark untracked files' lines as added */
    for (usize pi = 0; pi < changed_out->count; ++pi) {
        const char *pth = changed_out->items[pi];
        char spec[CLI_PATH_CAP + CLI_GIT_SHA_PAD];
        cstr_fmt(spec, (isize)sizeof(spec), "%s:%s", base_sha, pth);
        const char *cat_argv[] = { "git", "cat-file", "blob", spec, 0 };
        char *blob = 0;
        usize blen = 0u;
        if (exec_git_capture(cat_argv, &blob, &blen)) {
            clint_engine_add_git_base_blob(eng, (const u8 *)blob, blen);
            os_mem_free(blob);
        } else {
            /* New file: mark all scanned lines as added */
            for (usize fi = 0; fi < eng->file_count; ++fi) {
                if (str_eq_cstr(eng->files[fi].path, pth)) {
                    eng->files[fi].is_changed = 1;
                    for (usize t = 0; t < eng->files[fi].ntoks; ++t) {
                        clint_linelist_add(&eng->files[fi].added_lines, eng->files[fi].toks[t].line);
                    }
                    break;
                }
            }
        }
    }

    /* Single batched git diff -U0 to collect added line numbers */
    if (changed_out->count > 0u) {
        const char **uargv = (const char **)os_mem_alloc(
            sizeof(const char *) * (changed_out->count + (usize)CLI_GIT_ARGV_PAD));
        if (uargv) {
            usize ac = 0u;
            uargv[ac++] = "git";
            uargv[ac++] = "-c";
            uargv[ac++] = "diff.noprefix=false";
            uargv[ac++] = "diff";
            uargv[ac++] = "--no-ext-diff";
            uargv[ac++] = "--no-textconv";
            uargv[ac++] = "-U0";
            uargv[ac++] = base_sha;
            uargv[ac++] = "--";
            for (usize pi = 0; pi < changed_out->count; ++pi) uargv[ac++] = changed_out->items[pi];
            uargv[ac] = 0;
            char *ud = 0;
            usize ud_len = 0u;
            if (exec_git_capture(uargv, &ud, &ud_len)) {
                char cur_path[CLI_PATH_CAP];
                cur_path[0] = 0;
                Str rem = str_make(ud, (isize)ud_len);
                while (rem.len > 0) {
                    Cut ln = str_cut(rem, '\n');
                    rem = ln.ok ? ln.tail : STR_EMPTY;
                    Str line = ln.head;
                    if (str_starts_with(line, STR("+++ b/"))) {
                        cstr_copy(cur_path, (isize)sizeof(cur_path),
                                  str_slice(line, CLI_DIFF_PREFIX_LEN, line.len));
                    } else if (cur_path[0] && str_starts_with(line, STR("@@ -"))) {
                        isize ppos = str_find(line, STR("+"));
                        if (ppos >= 0 && ppos + 1 < line.len) {
                            const char *end = 0;
                            u64 start_line = parse_u64_prefix(line.cdata + ppos + 1, &end);
                            u64 count_line = 1u;
                            if (end && *end == ',') count_line = parse_u64_prefix(end + 1, &end);
                            u32 lines_buf[CLI_GIT_HUNK_MAX];
                            usize nl = 0u;
                            for (u64 z = 0u; z < count_line && nl < CLI_GIT_HUNK_MAX; ++z) {
                                lines_buf[nl++] = (u32)(start_line + z);
                            }
                            if (nl > 0u) clint_engine_mark_added_lines(eng, cur_path, lines_buf, nl);
                        }
                    }
                }
                os_mem_free(ud);
            }
            os_mem_free(uargv);
        }
    }

    os_mem_free(base_sha);
    return 1;
}

/* ---- CLI Rule Filter & Output Writer ---- */

static b32 parse_only_rules(const char *csv, u32 *out_mask) {
    u32 mask = 0u;
    Str rem = str_from_cstr(csv);
    while (rem.len > 0) {
        Cut c = str_cut(rem, ',');
        Str tok = str_trim(c.head);
        if (str_eq(tok, STR("style"))) mask |= CLINT_MASK_STYLE;
        else if (str_eq(tok, STR("libc"))) mask |= CLINT_BIT(CLINT_RULE_LIBC);
        else if (str_eq(tok, STR("posix"))) mask |= CLINT_BIT(CLINT_RULE_POSIX);
        else if (str_eq(tok, STR("boundary")) || str_eq(tok, STR("boundaries"))) mask |= CLINT_BIT(CLINT_RULE_BOUNDARY);
        else if (str_eq(tok, STR("rep")) || str_eq(tok, STR("repetition"))) mask |= CLINT_MASK_REP;
        else if (str_eq(tok, STR("type")) || str_eq(tok, STR("legacy_types"))) mask |= CLINT_BIT(CLINT_RULE_LEGACY_TYPES);
        else if (str_eq(tok, STR("long")) || str_eq(tok, STR("raw_long"))) mask |= CLINT_BIT(CLINT_RULE_RAW_LONG);
        else if (str_eq(tok, STR("comma"))) mask |= CLINT_BIT(CLINT_RULE_CRAMPED_COMMA);
        else if (str_eq(tok, STR("multi"))) mask |= CLINT_BIT(CLINT_RULE_MULTI_STMT);
        else if (str_eq(tok, STR("lines"))) mask |= CLINT_BIT(CLINT_RULE_FILE_LINES);
        else if (str_eq(tok, STR("magic"))) mask |= CLINT_BIT(CLINT_RULE_MAGIC_NUM);
        else if (str_eq(tok, STR("all"))) mask |= CLINT_MASK_ALL;
        else return 0;
        if (!c.ok) break;
        rem = c.tail;
    }
    *out_mask = mask;
    return 1;
}

static void cli_write_cb(void *ud, const char *data, isize len) {
    b32 is_err = *(const b32 *)ud;
    nob_write_stream(is_err, data, len);
}

static void print_usage(const char *prog) {
    nob_print(
        "Usage: %s [options] [paths...]\n"
        "  -c, --config <file>     Load INI config (default: auto-load .clint.ini)\n"
        "  --no-config             Ignore .clint.ini\n"
        "  --only <groups>         Enable subset: style,libc,posix,boundary,rep\n"
        "  --no-style|--no-libc|--no-posix|--no-boundary|--no-rep\n"
        "  --exclude <pat>         Skip matching paths/dirs\n"
        "  --libc-exclude <pat>    Exclude paths from libc checks\n"
        "  --posix-exclude <pat>   Exclude paths from POSIX/OS checks\n"
        "  --rep-exclude <pat>     Exclude paths from repetition checks\n"
        "  --strict-rep            Fail exit code on repetition clones\n"
        "  --rep-min <N>           Min token window for clones (default 36)\n"
        "  --max-lines <N>         Max lines per file (default 1000, 0=off)\n"
        "  --base <REV>            Incremental git-diff repetition check vs REV\n"
        "  --format <compact|line|tsv>  Output format (default: compact)\n"
        "  --max-diags <N>         Max diags per file (default 16, 0=all)\n"
        "  --max-rep <N>           Max clone pairs shown (default 20, 0=all)\n"
        "  --forbid-stl            Flag C++ STL headers under boundary rule\n"
        "  -q, --quiet             Print nothing when completely clean\n",
        prog);
}

static b32 cli_need_arg(int *i, int argc, char **argv, const char **out) {
    if (*i + 1 >= argc) {
        nob_err("clint: missing argument for '%s'\n", argv[*i]);
        return 0;
    }
    *out = argv[++(*i)];
    return 1;
}

static b32 cli_parse_u32_opt(int *i, int argc, char **argv, b32 allow_zero, u32 *out) {
    const char *opt = argv[*i];
    const char *val = 0;
    if (!cli_need_arg(i, argc, argv, &val)) return 0;
    i64 v = 0;
    if (!str_parse_i64(str_from_cstr(val), &v) || v < (allow_zero ? 0 : 1)) {
        nob_err("clint: invalid value '%s' for '%s'\n", val, opt);
        return 0;
    }
    *out = (u32)v;
    return 1;
}

int main(int argc, char **argv) {
    Arena cfg_arena = arena_create(KB(CLI_ARENA_KB));
    ClintConfig cfg;
    clint_config_default(&cfg);

    const char *config_path = 0;
    b32 no_config = 0;
    const char *git_base = 0;
    ClintFormat fmt = CLINT_FMT_COMPACT;
    b32 quiet = 0;
    StrVec cli_paths = {0};

    /* Pre-scan config flags so CLI overrides take precedence over config file */
    for (int i = 1; i < argc; ++i) {
        if (cstr_eq(argv[i], "--config") || cstr_eq(argv[i], "-c")) {
            if (!cli_need_arg(&i, argc, argv, &config_path)) {
                arena_destroy(&cfg_arena);
                return 2;
            }
        } else if (cstr_eq(argv[i], "--no-config")) {
            no_config = 1;
        } else if (cstr_eq(argv[i], "-h") || cstr_eq(argv[i], "--help")) {
            print_usage(argv[0]);
            arena_destroy(&cfg_arena);
            return 0;
        }
    }

    if (!no_config) {
        const char *try_path = config_path ? config_path : ".clint.ini";
        isize clen = 0;
        char *ctext = nob_read_file(try_path, &clen);
        if (ctext) {
            char ebuf[CLI_ERR_CAP];
            StrBuf esb = sb_from_buf(ebuf, (isize)sizeof(ebuf));
            b32 ok = clint_config_load_ini(&cfg_arena, &cfg, str_make(ctext, clen), &esb);
            os_mem_free(ctext);
            if (!ok) {
                nob_err("clint: %s\n", ebuf);
                arena_destroy(&cfg_arena);
                return 2;
            }
        } else if (config_path) {
            nob_err("clint: cannot read config '%s'\n", config_path);
            arena_destroy(&cfg_arena);
            return 2;
        }
    }

    /* Apply CLI overrides */
    b32 arg_err = 0;
    for (int i = 1; i < argc && !arg_err; ++i) {
        const char *a = argv[i];
        const char *val = 0;
        if (cstr_eq(a, "--config") || cstr_eq(a, "-c")) {
            i++;
        } else if (cstr_eq(a, "--no-config")) {
            /* handled */
        } else if (cstr_eq(a, "--only")) {
            u32 m = 0u;
            if (!cli_need_arg(&i, argc, argv, &val)) {
                arg_err = 1;
            } else if (!parse_only_rules(val, &m)) {
                nob_err("clint: unknown --only value '%s'\n", val);
                arg_err = 1;
            } else {
                cfg.enabled_rules = m;
            }
        } else if (cstr_eq(a, "--no-style")) {
            cfg.enabled_rules &= ~CLINT_MASK_STYLE;
        } else if (cstr_eq(a, "--no-libc")) {
            cfg.enabled_rules &= ~CLINT_BIT(CLINT_RULE_LIBC);
        } else if (cstr_eq(a, "--no-posix")) {
            cfg.enabled_rules &= ~CLINT_BIT(CLINT_RULE_POSIX);
        } else if (cstr_eq(a, "--no-boundary")) {
            cfg.enabled_rules &= ~CLINT_BIT(CLINT_RULE_BOUNDARY);
        } else if (cstr_eq(a, "--no-rep")) {
            cfg.enabled_rules &= ~CLINT_MASK_REP;
        } else if (cstr_eq(a, "--strict-rep")) {
            cfg.strict_rep = 1;
        } else if (cstr_eq(a, "--forbid-stl")) {
            cfg.forbid_stl = 1;
        } else if (cstr_eq(a, "--exclude") || cstr_eq(a, "--skip")) {
            if (!cli_need_arg(&i, argc, argv, &val)) arg_err = 1;
            else clint_patlist_add(&cfg_arena, &cfg.skip_paths, str_from_cstr(val));
        } else if (cstr_eq(a, "--libc-exclude")) {
            if (!cli_need_arg(&i, argc, argv, &val)) arg_err = 1;
            else clint_patlist_add(&cfg_arena, &cfg.libc_exclude, str_from_cstr(val));
        } else if (cstr_eq(a, "--posix-exclude")) {
            if (!cli_need_arg(&i, argc, argv, &val)) arg_err = 1;
            else clint_patlist_add(&cfg_arena, &cfg.posix_exclude, str_from_cstr(val));
        } else if (cstr_eq(a, "--rep-exclude")) {
            if (!cli_need_arg(&i, argc, argv, &val)) arg_err = 1;
            else clint_patlist_add(&cfg_arena, &cfg.rep_exclude, str_from_cstr(val));
        } else if (cstr_eq(a, "--rep-min")) {
            if (!cli_parse_u32_opt(&i, argc, argv, 0, &cfg.rep_min_tokens)) arg_err = 1;
        } else if (cstr_eq(a, "--max-lines")) {
            if (!cli_parse_u32_opt(&i, argc, argv, 1, &cfg.max_file_lines)) arg_err = 1;
        } else if (cstr_eq(a, "--max-diags")) {
            if (!cli_parse_u32_opt(&i, argc, argv, 1, &cfg.max_diags_file)) arg_err = 1;
        } else if (cstr_eq(a, "--max-rep")) {
            if (!cli_parse_u32_opt(&i, argc, argv, 1, &cfg.max_rep_findings)) arg_err = 1;
        } else if (cstr_eq(a, "--base")) {
            if (!cli_need_arg(&i, argc, argv, &git_base)) arg_err = 1;
        } else if (cstr_eq(a, "--format")) {
            if (!cli_need_arg(&i, argc, argv, &val)) {
                arg_err = 1;
            } else if (cstr_eq(val, "compact")) {
                fmt = CLINT_FMT_COMPACT;
            } else if (cstr_eq(val, "line")) {
                fmt = CLINT_FMT_LINE;
            } else if (cstr_eq(val, "tsv")) {
                fmt = CLINT_FMT_TSV;
            } else {
                nob_err("clint: unknown --format '%s'\n", val);
                arg_err = 1;
            }
        } else if (cstr_eq(a, "-q") || cstr_eq(a, "--quiet")) {
            quiet = 1;
        } else if (a[0] == '-') {
            nob_err("clint: unknown option '%s' (try --help)\n", a);
            arg_err = 1;
        } else {
            strvec_push_copy(&cli_paths, a, cstr_len(a));
        }
    }
    if (arg_err) {
        strvec_free(&cli_paths);
        arena_destroy(&cfg_arena);
        return 2;
    }

    StrVec files = {0};
    if (cli_paths.count > 0u) {
        for (usize i = 0; i < cli_paths.count; ++i) collect_path(&cfg, cli_paths.items[i], &files);
    } else if (cfg.roots.count > 0) {
        for (isize i = 0; i < cfg.roots.count; ++i) collect_path(&cfg, cfg.roots.items[i].cdata, &files);
    } else {
        collect_path(&cfg, ".", &files);
    }
    strvec_sort_dedup(&files);

    ClintEngine eng;
    if (!clint_engine_init(&eng, &cfg)) {
        nob_err("clint: out of memory\n");
        strvec_free(&files);
        strvec_free(&cli_paths);
        arena_destroy(&cfg_arena);
        return 2;
    }

    /* Single fused pass over every collected file */
    for (usize i = 0; i < files.count; ++i) {
        isize len = 0;
        char *buf = nob_read_file(files.items[i], &len);
        if (!buf) continue;
        clint_engine_scan_buffer(&eng, files.items[i], (const u8 *)buf, (usize)len, 0);
        os_mem_free(buf);
    }

    StrVec git_changed = {0};
    if (git_base && (cfg.enabled_rules & CLINT_MASK_REP)) {
        if (!load_git_diff_context(&eng, git_base, &git_changed)) {
            strvec_free(&git_changed);
            clint_engine_free(&eng);
            strvec_free(&files);
            strvec_free(&cli_paths);
            arena_destroy(&cfg_arena);
            return 2;
        }
        /* Mark changed files in engine */
        for (usize fi = 0; fi < eng.file_count; ++fi) {
            if (strvec_contains(&git_changed, eng.files[fi].path.cdata)) {
                eng.files[fi].is_changed = 1;
            }
        }
    }

    clint_engine_finish(&eng);

    b32 failed = clint_engine_failed(&eng);
    b32 out_err = failed;
    clint_write_report(&eng, fmt, quiet, cli_write_cb, &out_err);

    strvec_free(&git_changed);
    clint_engine_free(&eng);
    strvec_free(&files);
    strvec_free(&cli_paths);
    arena_destroy(&cfg_arena);
    return failed ? 1 : 0;
}
