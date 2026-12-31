#pragma once

/*
 * clint — Reusable Freestanding C11 Style, Libc/POSIX Boundary & Repetition Linter Library.
 *
 * Architecture:
 *   - Zero libc / zero POSIX dependencies in core (built solely on base/base.h + base/base_str.h).
 *   - Zero project-specific hardcoding: all roots, exclusions, boundaries, and limits come from
 *     ClintConfig (populated programmatically or via clint_config_load_ini).
 *   - Fused single-pass per-file lexer: basic style rules, libc/POSIX/boundary checks, and
 *     repetition token + sliding-window extraction execute inline in one byte-by-byte sweep.
 *   - Agent-first diagnostics: compact structured records formatted with minimal tokens.
 */

#include "base/base_str.h"

/* ---- Rules & Bitmasks ---- */

typedef u32 ClintRule;
enum {
    CLINT_RULE_LEGACY_TYPES  = 0,
    CLINT_RULE_RAW_LONG      = 1,
    CLINT_RULE_CRAMPED_COMMA = 2,
    CLINT_RULE_MULTI_STMT    = 3,
    CLINT_RULE_FILE_LINES    = 4,
    CLINT_RULE_MAGIC_NUM     = 5,
    CLINT_RULE_LIBC          = 6,
    CLINT_RULE_POSIX         = 7,
    CLINT_RULE_BOUNDARY      = 8,
    CLINT_RULE_REPETITION    = 9,
    CLINT_RULE_COUNT         = 10,
};

#define CLINT_BIT(r) (1u << (u32)(r))

enum {
    CLINT_MASK_STYLE = CLINT_BIT(CLINT_RULE_LEGACY_TYPES) |
                       CLINT_BIT(CLINT_RULE_RAW_LONG) |
                       CLINT_BIT(CLINT_RULE_CRAMPED_COMMA) |
                       CLINT_BIT(CLINT_RULE_MULTI_STMT) |
                       CLINT_BIT(CLINT_RULE_FILE_LINES) |
                       CLINT_BIT(CLINT_RULE_MAGIC_NUM),
    CLINT_MASK_LIBC_POSIX = CLINT_BIT(CLINT_RULE_LIBC) |
                            CLINT_BIT(CLINT_RULE_POSIX) |
                            CLINT_BIT(CLINT_RULE_BOUNDARY),
    CLINT_MASK_REP = CLINT_BIT(CLINT_RULE_REPETITION),
    CLINT_MASK_ALL = CLINT_MASK_STYLE | CLINT_MASK_LIBC_POSIX | CLINT_MASK_REP,
};

typedef u32 ClintFormat;
enum {
    CLINT_FMT_COMPACT = 0, /* Agent-first: grouped by file, minimal tokens */
    CLINT_FMT_LINE    = 1, /* Compiler/IDE: path:line:col: rule: sym */
    CLINT_FMT_TSV     = 2, /* Machine-readable tab-separated records */
};

enum {
    CLINT_DEFAULT_MAX_LINES     = 1000,
    CLINT_DEFAULT_REP_MIN       = 36,
    CLINT_REP_MIN_FLOOR         = 8,
    CLINT_REP_MAX_WINDOW        = 128,
    CLINT_DEFAULT_REP_BUCKET    = 160,
    CLINT_DEFAULT_REP_MAX_PAIRS = 1500000,
    CLINT_DEFAULT_REP_MAX_STEPS = 16000000,
    CLINT_DEFAULT_MAX_DIAGS     = 16,
    CLINT_DEFAULT_MAX_REP       = 20,
    CLINT_DEFAULT_ARENA_KB      = 256,
    CLINT_SYM_MAX_LEN           = 48,
    CLINT_DIAG_LIMIT_MAX        = 65535,
    CLINT_PAT_INIT_CAP          = 16,
    CLINT_BOUNDARY_INIT_CAP     = 8,
    CLINT_VEC_INIT_CAP          = 16,
    CLINT_INTERN_INIT_CAP       = 4096,
    CLINT_INTERN_POOL_INIT      = 65536,
    CLINT_SHAPE_TABLE_BITS      = 19,
    CLINT_SHAPE_TABLE_SIZE      = 1 << CLINT_SHAPE_TABLE_BITS,
    CLINT_END_TABLE_BITS        = 17,
    CLINT_END_TABLE_SIZE        = 1 << CLINT_END_TABLE_BITS,
    CLINT_COUNTER_INIT_CAP      = 1024,
    CLINT_EXEC_OP_MIN           = 2,
    CLINT_CLONE_SHOW_SITES      = 4,
};

/* ---- Configuration (Zero Project Hardcoding) ---- */

typedef struct {
    Str  *items;
    isize count;
    isize cap;
} ClintPatList;

typedef struct {
    Str from_pat;   /* Source file pattern (e.g. "base/") */
    Str forbid_pat; /* Forbidden #include target prefix/pattern (e.g. "app/") */
} ClintBoundaryRule;

typedef struct {
    ClintBoundaryRule *items;
    isize              count;
    isize              cap;
} ClintBoundaryList;

typedef struct {
    ClintPatList      roots;            /* Default scan roots (dirs/files) */
    ClintPatList      skip_paths;       /* Completely ignored files/dirs */
    ClintPatList      libc_exclude;     /* Files/dirs allowed to use libc headers/calls */
    ClintPatList      posix_exclude;    /* Files/dirs allowed to use POSIX/OS headers/calls */
    ClintPatList      type_exclude;     /* Files exempt from legacy_types & raw_long */
    ClintPatList      raw_long_exclude; /* Files exempt from raw_long only */
    ClintPatList      magic_exclude;    /* Files exempt from magic_num */
    ClintPatList      crt_mem_files;    /* Files allowed to define memcpy/memset/memmove/memcmp */
    ClintPatList      rep_exclude;      /* Files/dirs excluded from repetition analysis */
    ClintBoundaryList boundaries;       /* Custom #include architectural boundaries */
    u32               enabled_rules;    /* Bitmask of CLINT_BIT(CLINT_RULE_*) */
    u32               max_file_lines;   /* Line count threshold (default 1000) */
    u32               rep_min_tokens;   /* Minimum token window for clones (default 36) */
    u32               rep_bucket_limit; /* Max occurrences per shape group (default 160) */
    i64               rep_max_pairs;    /* Pair verification budget (default 1.5M) */
    i64               rep_max_steps;    /* Token comparison budget (default 16M) */
    u32               max_diags_file;   /* Stored/printed diags cap per file (0 = unlimited) */
    u32               max_rep_findings; /* Printed clone findings cap (0 = unlimited) */
    b32               forbid_stl;       /* Flag C++ STL <vector>/<string>/... as boundary */
    b32               strict_rep;       /* Treat repetition clones as fatal error */
    b32               allow_cpp_ext;    /* Scan .cpp/.hpp/.cc/.hh in addition to .c/.h */
} ClintConfig;

/* ---- Diagnostic & Clone Records ---- */

typedef struct {
    u32       file_idx;
    u32       line;
    u16       col;
    u8        rule;
    u8        pad0;
    Str       sym; /* Short offending symbol/header/literal (empty for comma/multi) */
} ClintDiag;

typedef struct {
    u32 file_idx;
    u32 line;
    u32 end_line;
    u32 tok_start;
    u32 tok_len;
    i32 next;
} ClintCloneSite;

typedef struct {
    u32 file_a;
    u32 line_a;
    u32 end_line_a;
    u32 tok_a;
    u32 file_b;
    u32 line_b;
    u32 end_line_b;
    u32 tok_b;
    u32 tokens;
    b32 exact;
    i32 site_head;
    i32 site_tail;
    u32 site_count;
} ClintClone;

/* ---- Repetition Token & Interning Storage ---- */

typedef struct {
    u32 line;
    u32 text_id;
    u32 shape_id;
    u32 func_id;
    u8  is_id;
    u8  is_op;
    u8  pad0;
    u8  pad1;
} ClintTok;

typedef struct {
    u64 hash;
    u32 off;
    u32 len;
    u32 id;
} ClintInternSlot;

typedef struct {
    ClintInternSlot *slots;
    usize            cap;
    u32              count;
    u8              *pool;
    usize            pool_len;
    usize            pool_cap;
} ClintInternTable;

typedef struct {
    u64 key;
    i32 count;
    u8  used;
} ClintCounterSlot;

typedef struct {
    ClintCounterSlot *slots;
    usize             cap;
    usize             count;
} ClintCounterMap;

typedef struct {
    u32  *lines;
    usize count;
    usize cap;
} ClintLineList;

/* ---- Per-File Record & Engine Context ---- */

typedef struct {
    Str           path;
    u32           total_lines;
    u32           rule_counts[CLINT_RULE_COUNT];
    u32           diag_start;
    u32           diag_count;
    u32           diag_overflow;
    b32           is_changed;
    b32           rep_enabled;
    b32           rep_partial;
    ClintTok     *toks;
    usize         ntoks;
    usize         cap_toks;
    u32          *wins;
    usize         nwins;
    usize         cap_wins;
    ClintLineList added_lines;
} ClintFile;

typedef struct {
    Arena            arena;
    ClintConfig      cfg;
    ClintFile       *files;
    usize            file_count;
    usize            file_cap;
    ClintDiag       *diags;
    usize            diag_count;
    usize            diag_cap;
    ClintClone      *clones;
    usize            clone_count;
    usize            clone_cap;
    ClintCloneSite  *clone_sites;
    usize            clone_site_count;
    usize            clone_site_cap;
    ClintInternTable intern;
    ClintCounterMap  git_delta;
    b32              has_git_diff;
    b32              rep_partial;
    b32              finished;
    u32              totals[CLINT_RULE_COUNT];
    u32              error_count;
    u32              files_with_errors;
} ClintEngine;

typedef void (*ClintWriteFn)(void *ud, const char *data, isize len);

/* ---- Short Rule Names (Agent-First Compact Tags) ---- */

static inline const char *clint_rule_tag(ClintRule r) {
    static const char *const kTags[CLINT_RULE_COUNT] = {
        "type", "long", "comma", "multi", "lines",
        "magic", "libc", "posix", "bound", "rep",
    };
    return (r < CLINT_RULE_COUNT) ? kTags[r] : "?";
}

static inline const char *clint_rule_name(ClintRule r) {
    static const char *const kNames[CLINT_RULE_COUNT] = {
        "legacy_types", "raw_long", "cramped_comma", "multi_stmt", "file_lines",
        "magic_num", "libc", "posix", "boundaries", "repetition",
    };
    return (r < CLINT_RULE_COUNT) ? kNames[r] : "unknown";
}

/* ---- Dynamic Array Helper (Freestanding via os_mem_realloc) ---- */

static inline void *clint_vec_grow(void *ptr, usize *cap, usize need, usize elem_size) {
    if (need <= *cap) return ptr;
    usize next = *cap ? *cap : (usize)CLINT_VEC_INIT_CAP;
    while (next < need) next *= 2u;
    void *grown = os_mem_realloc(ptr, next * elem_size);
    if (!grown) return 0;
    *cap = next;
    return grown;
}

/* ---- Config Initialization & Mutation ---- */

static inline void clint_config_default(ClintConfig *cfg) {
    mem_zero(cfg, sizeof(*cfg));
    cfg->enabled_rules    = CLINT_MASK_ALL;
    cfg->max_file_lines   = CLINT_DEFAULT_MAX_LINES;
    cfg->rep_min_tokens   = CLINT_DEFAULT_REP_MIN;
    cfg->rep_bucket_limit = CLINT_DEFAULT_REP_BUCKET;
    cfg->rep_max_pairs    = CLINT_DEFAULT_REP_MAX_PAIRS;
    cfg->rep_max_steps    = CLINT_DEFAULT_REP_MAX_STEPS;
    cfg->max_diags_file   = CLINT_DEFAULT_MAX_DIAGS;
    cfg->max_rep_findings = CLINT_DEFAULT_MAX_REP;
    cfg->forbid_stl       = 0;
    cfg->strict_rep       = 0;
    cfg->allow_cpp_ext    = 1;
}

static inline void *clint_arena_grow(Arena *a, void *old_ptr, isize count, isize *cap,
                                     isize init_cap, isize elem_size, isize align) {
    if (count < *cap) return old_ptr;
    isize next = (*cap > 0) ? (*cap * 2) : init_cap;
    void *items = arena_alloc_aligned(a, elem_size, next, align, 1);
    if (count > 0 && old_ptr) mem_copy(items, old_ptr, (usize)(count * elem_size));
    *cap = next;
    return items;
}

static inline b32 clint_patlist_add(Arena *a, ClintPatList *list, Str pat) {
    pat = str_trim(pat);
    if (pat.len <= 0) return 1;
    list->items = (Str *)clint_arena_grow(a, list->items, list->count, &list->cap,
                                          CLINT_PAT_INIT_CAP, (isize)sizeof(Str), (isize)_Alignof(Str));
    list->items[list->count++] = str_clone(a, pat);
    return 1;
}

static inline b32 clint_config_add_boundary(Arena *a, ClintConfig *cfg, Str from_pat, Str forbid_pat) {
    from_pat = str_trim(from_pat);
    forbid_pat = str_trim(forbid_pat);
    if (from_pat.len <= 0 || forbid_pat.len <= 0) return 1;
    ClintBoundaryList *bl = &cfg->boundaries;
    bl->items = (ClintBoundaryRule *)clint_arena_grow(
        a, bl->items, bl->count, &bl->cap, CLINT_BOUNDARY_INIT_CAP,
        (isize)sizeof(ClintBoundaryRule), (isize)_Alignof(ClintBoundaryRule));
    bl->items[bl->count].from_pat   = str_clone(a, from_pat);
    bl->items[bl->count].forbid_pat = str_clone(a, forbid_pat);
    bl->count++;
    return 1;
}

/* ---- Include Implementation Modules ---- */

#include "clint_tables.h"
#include "clint_scan.h"
#include "clint_rep.h"
