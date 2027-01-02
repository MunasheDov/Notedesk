#pragma once

/*
 * app/note_path_util.h — Shared Path Utilities & Heap-Allocated Iterative Directory Walk (Pure C11).
 *
 * Included by app/note_quick_open.h, app/note_proj_search.h, app/note_proj_replace.h,
 * and app/note_dir_browser.h. Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NPATH_WIN_DRIVE_LEN = 3,
    NPATH_DIR_LIST_CAP  = 512,
};

typedef b32 (*NoteFsWalkFileFn)(const char *full_path, const char *rel_path,
                                const OS_DirEntry *entry, void *ctx);
typedef b32 (*NoteFsWalkCancelFn)(void *ctx);

typedef struct {
    i32                max_depth;
    i32                stack_cap;
    b32                skip_bin;
    b32                skip_dot_cache;
    NoteFsWalkCancelFn is_cancelled;
} NoteFsWalkOpts;

typedef struct {
    char path[PATH_CAP];
    char rel[PATH_CAP];
    i32  depth;
} NoteFsWalkFrame;

static inline b32 note_path_is_sep(char ch) {
    return (ch == '/' || ch == '\\') ? 1 : 0;
}

static inline char note_path_dir_sep(const char *p) {
    return (p && cstr_find_char(p, '\\') && !cstr_find_char(p, '/')) ? '\\' : '/';
}

static inline isize note_path_trimmed_len(const char *path) {
    isize n = cstr_len(path);
    while (n > 1 && note_path_is_sep(path[n - 1])) {
        if (n == NPATH_WIN_DRIVE_LEN && ascii_is_alpha((u8)path[0]) && path[1] == ':') break;
        n--;
    }
    return n;
}

static inline isize note_path_last_sep_before(const char *path, isize n) {
    for (isize i = n - 1; i >= 0; --i) {
        if (note_path_is_sep(path[i])) return i;
    }
    return IDX_NONE;
}

static inline b32 note_path_parent_dir(const char *path, char *out, isize cap) {
    if (!path || !path[0] || !out || cap <= 1) return 0;
    isize n = note_path_trimmed_len(path);
    isize last = note_path_last_sep_before(path, n);
    if (last < 0) return 0;
    if (last == 0) {
        if (n <= 1) return 0;
        cstr_copy(out, cap, str_make(path, 1));
        return 1;
    }
    if (last == 2 && ascii_is_alpha((u8)path[0]) && path[1] == ':') {
        if (n <= NPATH_WIN_DRIVE_LEN) return 0;
        cstr_copy(out, cap, str_make(path, NPATH_WIN_DRIVE_LEN));
        return 1;
    }
    cstr_copy(out, cap, str_make(path, last));
    return 1;
}

static inline b32 note_path_join(const char *dir, const char *name, char *out, isize cap) {
    if (!dir || !dir[0] || !name || !name[0] || !out || cap <= 1) return 0;
    StrBuf sb = sb_from_buf(out, cap);
    sb_cstr(&sb, dir);
    if (sb.len > 0 && !note_path_is_sep(out[sb.len - 1])) sb_char(&sb, note_path_dir_sep(dir));
    sb_cstr(&sb, name);
    return (sb.len > 0 && sb.len < cap) ? 1 : 0;
}

static inline Str note_path_leaf(const char *path, Str fallback) {
    if (!path || !path[0]) return fallback;
    isize n = note_path_trimmed_len(path);
    isize last = note_path_last_sep_before(path, n);
    if (last >= 0 && last + 1 < n) return str_make(path + last + 1, n - last - 1);
    return str_make(path, n);
}

static inline Str note_path_basename_str(Str path) {
    isize last = IDX_NONE;
    for (isize i = 0; i < path.len; ++i) {
        if (note_path_is_sep((char)path.data[i])) last = i;
    }
    if (last >= 0 && last + 1 < path.len) return str_slice(path, last + 1, path.len);
    return path;
}

static inline b32 note_path_eq(const char *a, const char *b) {
    if (!a || !b || !a[0] || !b[0]) return 0;
    isize ia = 0;
    isize ib = 0;
    while (a[ia] && b[ib]) {
        char ca = note_path_is_sep(a[ia]) ? '/' : a[ia];
        char cb = note_path_is_sep(b[ib]) ? '/' : b[ib];
#ifdef _WIN32
        ca = (char)ascii_lower((u8)ca);
        cb = (char)ascii_lower((u8)cb);
#endif
        if (ca != cb) return 0;
        ia++;
        ib++;
        if (ca == '/') {
            while (a[ia] && note_path_is_sep(a[ia])) ia++;
            while (b[ib] && note_path_is_sep(b[ib])) ib++;
        }
    }
    while (a[ia] && note_path_is_sep(a[ia])) ia++;
    while (b[ib] && note_path_is_sep(b[ib])) ib++;
    return (!a[ia] && !b[ib]) ? 1 : 0;
}

static inline b32 note_path_is_skip_dir(Str name, b32 skip_bin, b32 skip_dot_cache) {
    static const char *const kSkip[] = {
        ".git", ".hg", ".svn", "node_modules", "build", "dist",
        "target", "__pycache__", ".venv",
    };
    for (usize i = 0; i < countof(kSkip); ++i) {
        if (str_eq_cstr(name, kSkip[i])) return 1;
    }
    if (skip_bin && str_eq(name, STR("bin"))) return 1;
    if (skip_dot_cache && str_eq(name, STR(".cache"))) return 1;
    return 0;
}

static inline void note_fs_walk_dir(const char *root_dir, const NoteFsWalkOpts *opts,
                                    NoteFsWalkFileFn on_file, void *ctx) {
    if (!root_dir || !root_dir[0] || !opts || !on_file) return;
    i32 stack_cap = (opts->stack_cap > 0) ? opts->stack_cap : NPATH_DIR_LIST_CAP;
    NoteFsWalkFrame *stack = (NoteFsWalkFrame *)os_mem_alloc((usize)stack_cap * sizeof(NoteFsWalkFrame));
    NoteFsWalkFrame *cur = (NoteFsWalkFrame *)os_mem_alloc(sizeof(NoteFsWalkFrame));
    OS_DirEntry *ents = (OS_DirEntry *)os_mem_alloc((usize)NPATH_DIR_LIST_CAP * sizeof(OS_DirEntry));
    char *child_path = (char *)os_mem_alloc(PATH_CAP);
    char *child_rel = (char *)os_mem_alloc(PATH_CAP);
    if (!stack || !cur || !ents || !child_path || !child_rel) goto done;

    i32 sp = 0;
    cstr_copy_cstr(stack[sp].path, PATH_CAP, root_dir);
    stack[sp].rel[0] = 0;
    stack[sp++].depth = 0;
    char sep = note_path_dir_sep(root_dir);
    b32 stopped = 0;

    while (sp > 0 && !stopped && (!opts->is_cancelled || !opts->is_cancelled(ctx))) {
        *cur = stack[--sp];
        isize n = os_fs_list_dir(cur->path, ents, NPATH_DIR_LIST_CAP);
        for (isize i = 0; i < n && !stopped; ++i) {
            if (opts->is_cancelled && opts->is_cancelled(ctx)) {
                stopped = 1;
                break;
            }
            Str nm = str_from_cstr(ents[i].name);
            if (nm.len <= 0 || str_eq(nm, STR(".")) || str_eq(nm, STR(".."))) continue;

            isize plen = cstr_len(cur->path);
            if (plen > 0 && note_path_is_sep(cur->path[plen - 1])) {
                cstr_fmt(child_path, PATH_CAP, "%s%s", cur->path, ents[i].name);
            } else {
                cstr_fmt(child_path, PATH_CAP, "%s%c%s", cur->path, sep, ents[i].name);
            }
            if (cur->rel[0]) cstr_fmt(child_rel, PATH_CAP, "%s/%s", cur->rel, ents[i].name);
            else cstr_copy_cstr(child_rel, PATH_CAP, ents[i].name);

            if (ents[i].is_dir) {
                if (!ents[i].is_symlink && cur->depth + 1 < opts->max_depth && sp < stack_cap &&
                    !note_path_is_skip_dir(nm, opts->skip_bin, opts->skip_dot_cache)) {
                    cstr_copy_cstr(stack[sp].path, PATH_CAP, child_path);
                    cstr_copy_cstr(stack[sp].rel, PATH_CAP, child_rel);
                    stack[sp++].depth = cur->depth + 1;
                }
                continue;
            }
            if (!on_file(child_path, child_rel, &ents[i], ctx)) stopped = 1;
        }
    }

done:
    os_mem_free(stack);
    os_mem_free(cur);
    os_mem_free(ents);
    os_mem_free(child_path);
    os_mem_free(child_rel);
}
