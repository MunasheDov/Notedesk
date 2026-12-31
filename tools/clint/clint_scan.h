#pragma once

/*
 * clint_scan.h — Fused Single-Pass C/C++ Lexer, Style/Libc/POSIX/Boundary Analyzer,
 *                and Inline Repetition Token/Window Producer.
 *
 * Every byte of a source buffer is visited exactly once. Style rules, libc/POSIX
 * boundary checks, and repetition tokenization + sliding window extraction run inline
 * in a single state machine with zero per-line scratch copies and zero libc calls.
 */

/* ---- Freestanding String Intern Table (for Repetition Tokens) ---- */

static inline b32 clint_intern_init(ClintInternTable *t) {
    mem_zero(t, sizeof(*t));
    t->cap = CLINT_INTERN_INIT_CAP;
    t->slots = (ClintInternSlot *)os_mem_calloc(t->cap, sizeof(ClintInternSlot));
    t->pool_cap = CLINT_INTERN_POOL_INIT;
    t->pool = (u8 *)os_mem_alloc(t->pool_cap);
    if (!t->slots || !t->pool) {
        os_mem_free(t->slots);
        os_mem_free(t->pool);
        mem_zero(t, sizeof(*t));
        return 0;
    }
    return 1;
}

static inline void clint_intern_free(ClintInternTable *t) {
    os_mem_free(t->slots);
    os_mem_free(t->pool);
    mem_zero(t, sizeof(*t));
}

static inline b32 clint_intern_rehash(ClintInternTable *t, usize new_cap) {
    ClintInternSlot *ns = (ClintInternSlot *)os_mem_calloc(new_cap, sizeof(ClintInternSlot));
    if (!ns) return 0;
    usize mask = new_cap - 1u;
    for (usize i = 0; i < t->cap; ++i) {
        if (t->slots[i].id == 0u) continue;
        usize idx = (usize)(t->slots[i].hash & mask);
        while (ns[idx].id != 0u) idx = (idx + 1u) & mask;
        ns[idx] = t->slots[i];
    }
    os_mem_free(t->slots);
    t->slots = ns;
    t->cap = new_cap;
    return 1;
}

static inline u32 clint_intern_get(ClintInternTable *t, const u8 *data, usize len) {
    if ((usize)(t->count + 1u) * 2u > t->cap) {
        if (!clint_intern_rehash(t, t->cap * 2u)) return 0u;
    }
    u64 h = hash64_bytes(data, (isize)len);
    usize mask = t->cap - 1u;
    usize idx = (usize)(h & mask);
    while (t->slots[idx].id != 0u) {
        ClintInternSlot *s = &t->slots[idx];
        if (s->hash == h && s->len == (u32)len && mem_eq(t->pool + s->off, data, len)) {
            return s->id;
        }
        idx = (idx + 1u) & mask;
    }
    if (t->pool_len + len > t->pool_cap) {
        usize next = t->pool_cap;
        while (next < t->pool_len + len) next *= 2u;
        u8 *grown = (u8 *)os_mem_realloc(t->pool, next);
        if (!grown) return 0u;
        t->pool = grown;
        t->pool_cap = next;
    }
    u32 off = (u32)t->pool_len;
    if (len > 0u) mem_copy(t->pool + off, data, len);
    t->pool_len += len;
    u32 id = ++t->count;
    t->slots[idx].hash = h;
    t->slots[idx].off  = off;
    t->slots[idx].len  = (u32)len;
    t->slots[idx].id   = id;
    return id;
}

/* ---- Open-Addressed Counter Map (for Git-Diff Repetition Delta) ---- */

static inline b32 clint_counter_rehash(ClintCounterMap *m, usize new_cap) {
    ClintCounterSlot *ns = (ClintCounterSlot *)os_mem_calloc(new_cap, sizeof(ClintCounterSlot));
    if (!ns) return 0;
    usize mask = new_cap - 1u;
    for (usize i = 0; i < m->cap; ++i) {
        if (!m->slots[i].used) continue;
        usize idx = (usize)(m->slots[i].key & mask);
        while (ns[idx].used) idx = (idx + 1u) & mask;
        ns[idx] = m->slots[i];
    }
    os_mem_free(m->slots);
    m->slots = ns;
    m->cap = new_cap;
    return 1;
}

static inline i32 clint_counter_get(const ClintCounterMap *m, u64 key) {
    if (m->cap == 0u) return 0;
    usize mask = m->cap - 1u;
    usize idx = (usize)(key & mask);
    while (m->slots[idx].used) {
        if (m->slots[idx].key == key) return m->slots[idx].count;
        idx = (idx + 1u) & mask;
    }
    return 0;
}

static inline void clint_counter_add(ClintCounterMap *m, u64 key, i32 delta) {
    if (delta == 0) return;
    if (m->cap == 0u) {
        if (!clint_counter_rehash(m, CLINT_COUNTER_INIT_CAP)) return;
    } else if ((m->count + 1u) * 2u > m->cap) {
        if (!clint_counter_rehash(m, m->cap * 2u)) return;
    }
    usize mask = m->cap - 1u;
    usize idx = (usize)(key & mask);
    while (m->slots[idx].used) {
        if (m->slots[idx].key == key) {
            m->slots[idx].count += delta;
            return;
        }
        idx = (idx + 1u) & mask;
    }
    m->slots[idx].key   = key;
    m->slots[idx].count = delta;
    m->slots[idx].used  = 1u;
    m->count++;
}

/* ---- Sorted Line List (for Git-Diff Added Lines) ---- */

static inline usize clint_linelist_lower_bound(const ClintLineList *list, u32 line) {
    usize lo = 0u;
    usize hi = list->count;
    while (lo < hi) {
        usize mid = lo + (hi - lo) / 2u;
        if (list->lines[mid] < line) lo = mid + 1u;
        else hi = mid;
    }
    return lo;
}

static inline b32 clint_linelist_has(const ClintLineList *list, u32 line) {
    usize pos = clint_linelist_lower_bound(list, line);
    return pos < list->count && list->lines[pos] == line;
}

static inline void clint_linelist_add(ClintLineList *list, u32 line) {
    usize pos = clint_linelist_lower_bound(list, line);
    if (pos < list->count && list->lines[pos] == line) return;
    u32 *grown = (u32 *)clint_vec_grow(list->lines, &list->cap, list->count + 1u, sizeof(u32));
    if (!grown) return;
    list->lines = grown;
    if (pos < list->count) {
        mem_move(&list->lines[pos + 1u], &list->lines[pos], (list->count - pos) * sizeof(u32));
    }
    list->lines[pos] = line;
    list->count++;
}

/* ---- Engine Lifecycle ---- */

static inline b32 clint_engine_init(ClintEngine *eng, const ClintConfig *cfg) {
    mem_zero(eng, sizeof(*eng));
    eng->cfg = *cfg;
    if (eng->cfg.rep_min_tokens < CLINT_REP_MIN_FLOOR) {
        eng->cfg.rep_min_tokens = CLINT_REP_MIN_FLOOR;
    }
    if (eng->cfg.rep_min_tokens > CLINT_REP_MAX_WINDOW) {
        eng->cfg.rep_min_tokens = CLINT_REP_MAX_WINDOW;
    }
    eng->arena = arena_create(KB(CLINT_DEFAULT_ARENA_KB));
    if (eng->cfg.enabled_rules & CLINT_MASK_REP) {
        if (!clint_intern_init(&eng->intern)) {
            arena_destroy(&eng->arena);
            return 0;
        }
    }
    return 1;
}

static inline void clint_engine_free(ClintEngine *eng) {
    if (!eng) return;
    for (usize i = 0; i < eng->file_count; ++i) {
        os_mem_free(eng->files[i].toks);
        os_mem_free(eng->files[i].wins);
        os_mem_free(eng->files[i].added_lines.lines);
    }
    os_mem_free(eng->files);
    os_mem_free(eng->diags);
    os_mem_free(eng->clones);
    os_mem_free(eng->clone_sites);
    os_mem_free(eng->git_delta.slots);
    clint_intern_free(&eng->intern);
    arena_destroy(&eng->arena);
    mem_zero(eng, sizeof(*eng));
}

/* ---- Diagnostic & Inline Token Emitters ---- */

static inline void clint_emit_diag(ClintEngine *eng, u32 file_idx, u32 line, u16 col,
                                   ClintRule rule, Str sym) {
    ClintFile *f = &eng->files[file_idx];
    if (f->rule_counts[rule] < CLINT_DIAG_LIMIT_MAX) f->rule_counts[rule]++;
    eng->totals[rule]++;
    if (eng->cfg.max_diags_file > 0u && f->diag_count >= eng->cfg.max_diags_file) {
        f->diag_overflow++;
        return;
    }
    ClintDiag *grown = (ClintDiag *)clint_vec_grow(eng->diags, &eng->diag_cap,
                                                   eng->diag_count + 1u, sizeof(ClintDiag));
    if (!grown) return;
    eng->diags = grown;
    if (sym.len > CLINT_SYM_MAX_LEN) sym.len = CLINT_SYM_MAX_LEN;
    ClintDiag *d = &eng->diags[eng->diag_count++];
    d->file_idx = file_idx;
    d->line     = line;
    d->col      = col;
    d->rule     = (u8)rule;
    d->pad0     = 0u;
    d->sym      = sym.len > 0 ? str_clone(&eng->arena, sym) : STR_EMPTY;
    f->diag_count++;
}

enum {
    CLINT_ANGLE_PAD      = 4,
    CLINT_INCLUDE_KW_LEN = 7,
    CLINT_CRLF_CONT_LEN  = 3,
    CLINT_PREV_NONE      = 0,
    CLINT_PREV_MEMBER    = 1, /* . or -> */
    CLINT_PREV_SHIFT     = 2, /* << or >> */
    CLINT_LINE_WORD_CAP  = 3,
};

static inline void clint_emit_angle_diag(ClintEngine *eng, u32 file_idx, u32 line, u16 col,
                                         ClintRule rule, Str hdr) {
    char tmp[CLINT_SYM_MAX_LEN + CLINT_ANGLE_PAD];
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_char(&sb, '<');
    sb_str(&sb, hdr);
    sb_char(&sb, '>');
    clint_emit_diag(eng, file_idx, line, col, rule, str_make(sb.buf, sb.len));
}

static inline b32 clint_file_push_tok(ClintFile *f, u32 line, u32 text_id,
                                      b32 is_id, b32 is_op, u32 func_id,
                                      u32 rep_min, u32 *op_count) {
    ClintTok *grown = (ClintTok *)clint_vec_grow(f->toks, &f->cap_toks,
                                                 f->ntoks + 1u, sizeof(ClintTok));
    if (!grown) return 0;
    f->toks = grown;
    usize e = f->ntoks++;
    ClintTok *t = &f->toks[e];
    t->line     = line;
    t->text_id  = text_id;
    t->shape_id = is_id ? 0u : text_id;
    t->func_id  = func_id;
    t->is_id    = is_id ? 1u : 0u;
    t->is_op    = is_op ? 1u : 0u;
    t->pad0     = 0u;
    t->pad1     = 0u;

    /* Fused sliding window extraction: no second pass over tokens! */
    *op_count += is_op ? 1u : 0u;
    if (e >= (usize)rep_min) {
        *op_count -= f->toks[e - (usize)rep_min].is_op ? 1u : 0u;
    }
    if (e + 1u >= (usize)rep_min) {
        u32 start = (u32)(e + 1u - (usize)rep_min);
        if (*op_count >= CLINT_EXEC_OP_MIN && f->toks[start].func_id == func_id) {
            u32 *wg = (u32 *)clint_vec_grow(f->wins, &f->cap_wins, f->nwins + 1u, sizeof(u32));
            if (!wg) return 0;
            f->wins = wg;
            f->wins[f->nwins++] = start;
        }
    }
    return 1;
}

/* ---- Inline Preprocessor #include Handler ---- */

static inline void clint_scan_include_directive(ClintEngine *eng, u32 file_idx, Str rel_path,
                                                const u8 *buf, usize line_start, usize dir_start,
                                                usize dir_end, u32 line_no, b32 check_libc,
                                                b32 check_posix, b32 check_boundary) {
    usize i = dir_start + 1u; /* skip '#' */
    while (i < dir_end && (buf[i] == ' ' || buf[i] == '\t')) i++;
    if (i + CLINT_INCLUDE_KW_LEN > dir_end || !mem_eq(buf + i, "include", CLINT_INCLUDE_KW_LEN)) {
        return;
    }
    i += CLINT_INCLUDE_KW_LEN;
    while (i < dir_end && (buf[i] == ' ' || buf[i] == '\t')) i++;
    if (i >= dir_end) return;

    usize col_raw = (i >= line_start) ? (i - line_start + 1u) : (i - dir_start + 1u);
    u16 col = (col_raw > CLINT_DIAG_LIMIT_MAX) ? (u16)CLINT_DIAG_LIMIT_MAX : (u16)col_raw;
    b32 is_angle = (buf[i] == '<');
    u8 close_ch = is_angle ? '>' : '"';
    if (!is_angle && buf[i] != '"') return;
    i++;
    usize hstart = i;
    while (i < dir_end && buf[i] != close_ch && (!is_angle || !ascii_is_space(buf[i]))) i++;
    if (i >= dir_end || buf[i] != close_ch) return;
    Str hdr = str_make(buf + hstart, (isize)(i - hstart));

    if (is_angle) {
        if (check_libc && clint_is_libc_header(hdr)) {
            clint_emit_angle_diag(eng, file_idx, line_no, col, CLINT_RULE_LIBC, hdr);
        }
        if (check_posix && clint_is_posix_header(hdr)) {
            clint_emit_angle_diag(eng, file_idx, line_no, col, CLINT_RULE_POSIX, hdr);
        }
        if (check_boundary && eng->cfg.forbid_stl && clint_is_stl_header(hdr)) {
            clint_emit_angle_diag(eng, file_idx, line_no, col, CLINT_RULE_BOUNDARY, hdr);
        }
    }
    if (check_boundary) {
        for (isize bi = 0; bi < eng->cfg.boundaries.count; ++bi) {
            ClintBoundaryRule *br = &eng->cfg.boundaries.items[bi];
            if (clint_path_match(rel_path, br->from_pat) &&
                (str_starts_with(hdr, br->forbid_pat) || clint_path_match(hdr, br->forbid_pat))) {
                if (is_angle) clint_emit_angle_diag(eng, file_idx, line_no, col, CLINT_RULE_BOUNDARY, hdr);
                else clint_emit_diag(eng, file_idx, line_no, col, CLINT_RULE_BOUNDARY, hdr);
                break;
            }
        }
    }
}

/* ---- Line-Level Multi-Stmt Exemption Helper ---- */

static inline b32 clint_line_exempt_multi(const Str words[CLINT_LINE_WORD_CAP], i32 nwords) {
    if (nwords <= 0) return 0;
    Str w0 = words[0];
    if (str_eq(w0, STR("typedef")) ||
        str_eq(w0, STR("case")) || str_eq(w0, STR("default")) ||
        str_eq(w0, STR("struct")) || str_eq(w0, STR("union")) ||
        str_eq(w0, STR("enum"))) {
        return 1;
    }
    if ((str_eq(w0, STR("static")) || str_eq(w0, STR("const"))) && nwords >= 2) {
        Str w1 = words[1];
        if (str_eq(w1, STR("const")) && nwords >= CLINT_LINE_WORD_CAP) w1 = words[2];
        if (str_eq(w1, STR("struct")) || str_eq(w1, STR("union")) || str_eq(w1, STR("enum"))) {
            return 1;
        }
    }
    return 0;
}

static inline void clint_rollback_line_magic(ClintEngine *eng, u32 file_idx,
                                             usize diag_mark, u32 cnt_mark,
                                             u32 ovf_mark, u32 tot_mark) {
    ClintFile *f = &eng->files[file_idx];
    usize dst = diag_mark;
    u32 removed = 0u;
    for (usize i = diag_mark; i < eng->diag_count; ++i) {
        if (eng->diags[i].file_idx == file_idx && eng->diags[i].rule == CLINT_RULE_MAGIC_NUM) {
            removed++;
        } else {
            if (dst != i) eng->diags[dst] = eng->diags[i];
            dst++;
        }
    }
    eng->diag_count = dst;
    f->diag_count -= removed;
    f->rule_counts[CLINT_RULE_MAGIC_NUM] = cnt_mark;
    f->diag_overflow = ovf_mark;
    eng->totals[CLINT_RULE_MAGIC_NUM] = tot_mark;
}

/* ---- Fused Single-Pass Buffer Scanner ---- */

typedef struct {
    Str words[CLINT_LINE_WORD_CAP];
    i32 nwords;
    b32 saw_raw_long;
    b32 saw_comma_err;
    b32 saw_multi_err;
    b32 in_for_hdr;
    i32 for_depth;
    b32 saw_first_semi;
    b32 saw_code_after_semi;
    b32 maybe_const;
    b32 const_exempt;
    b32 static_assert_exempt;
    b32 base_printf_wait;
    i32 base_printf_depth;
    usize magic_diag_mark;
    u32   magic_cnt_mark;
    u32   magic_ovf_mark;
    u32   magic_tot_mark;
} ClintLineState;

static inline void clint_line_state_reset(ClintLineState *ls, ClintEngine *eng, u32 file_idx) {
    mem_zero(ls, sizeof(*ls));
    if (eng) {
        ClintFile *f = &eng->files[file_idx];
        ls->magic_diag_mark = eng->diag_count;
        ls->magic_cnt_mark  = f->rule_counts[CLINT_RULE_MAGIC_NUM];
        ls->magic_ovf_mark  = f->diag_overflow;
        ls->magic_tot_mark  = eng->totals[CLINT_RULE_MAGIC_NUM];
    }
}

static inline void clint_scan_tokens_core(ClintEngine *eng, ClintFile *f, u32 file_idx,
                                          Str rps, const u8 *buf, usize len, b32 run_diag,
                                          b32 check_rep) {
    u32 mask = run_diag ? eng->cfg.enabled_rules : 0u;
    b32 exempt_types = run_diag && clint_patlist_matches(&eng->cfg.type_exclude, rps);
    b32 check_types  = ((mask & CLINT_BIT(CLINT_RULE_LEGACY_TYPES)) != 0u) && !exempt_types;
    b32 check_long   = ((mask & CLINT_BIT(CLINT_RULE_RAW_LONG)) != 0u) && !exempt_types &&
                       !clint_patlist_matches(&eng->cfg.raw_long_exclude, rps);
    b32 check_comma  = (mask & CLINT_BIT(CLINT_RULE_CRAMPED_COMMA)) != 0u;
    b32 check_multi  = (mask & CLINT_BIT(CLINT_RULE_MULTI_STMT)) != 0u;
    b32 check_lines  = (mask & CLINT_BIT(CLINT_RULE_FILE_LINES)) != 0u;
    b32 check_magic  = ((mask & CLINT_BIT(CLINT_RULE_MAGIC_NUM)) != 0u) &&
                       !clint_patlist_matches(&eng->cfg.magic_exclude, rps);
    b32 check_libc   = ((mask & CLINT_BIT(CLINT_RULE_LIBC)) != 0u) &&
                       !clint_patlist_matches(&eng->cfg.libc_exclude, rps);
    b32 check_posix  = ((mask & CLINT_BIT(CLINT_RULE_POSIX)) != 0u) &&
                       !clint_patlist_matches(&eng->cfg.posix_exclude, rps);
    b32 check_bound  = (mask & CLINT_BIT(CLINT_RULE_BOUNDARY)) != 0u;
    b32 allow_crt    = run_diag && clint_patlist_matches(&eng->cfg.crt_mem_files, rps);

    u32 rep_min  = eng->cfg.rep_min_tokens;
    u32 op_count = 0u;

    /* Structural state shared across style, libc/POSIX, and repetition */
    u32 line_no = 1u;
    usize line_start = 0u;
    b32 at_line_start = 1;
    i32 brace_depth = 0;
    u32 func_id = 0u;
    b32 saw_enum = 0;
    i32 enum_depth = IDX_NONE;
    b32 saw_top_assign = 0;
    i32 table_depth = IDX_NONE;
    i32 const_brace_depth = 0;
    i32 const_stmt_depth = IDX_NONE;
    i32 prev_tok = CLINT_PREV_NONE;

    ClintLineState ls;
    clint_line_state_reset(&ls, run_diag ? eng : 0, file_idx);

    usize i = 0u;
    while (i < len) {
        u8 c = buf[i];

        if (c == '\n') {
            line_no++;
            i++;
            line_start = i;
            at_line_start = 1;
            clint_line_state_reset(&ls, run_diag ? eng : 0, file_idx);
            continue;
        }
        if (ascii_is_space(c)) {
            i++;
            continue;
        }
        /* Line continuation backslash */
        if (c == '\\' && i + 1u < len &&
            (buf[i + 1u] == '\n' || (buf[i + 1u] == '\r' && i + 2u < len && buf[i + 2u] == '\n'))) {
            i += (buf[i + 1u] == '\n') ? 2u : (usize)CLINT_CRLF_CONT_LEN;
            line_no++;
            line_start = i;
            continue;
        }
        /* Single-line comment */
        if (c == '/' && i + 1u < len && buf[i + 1u] == '/') {
            i += 2u;
            while (i < len && buf[i] != '\n') i++;
            continue;
        }
        /* Block comment */
        if (c == '/' && i + 1u < len && buf[i + 1u] == '*') {
            i += 2u;
            while (i < len) {
                if (buf[i] == '\n') {
                    line_no++;
                    line_start = i + 1u;
                    at_line_start = 1;
                    clint_line_state_reset(&ls, run_diag ? eng : 0, file_idx);
                } else if (buf[i] == '*' && i + 1u < len && buf[i + 1u] == '/') {
                    i += 2u;
                    break;
                }
                i++;
            }
            continue;
        }
        /* Preprocessor directive at line start */
        if (at_line_start && c == '#') {
            usize dir_line_start = line_start;
            u32 dir_line_no = line_no;
            usize dir_start = i;
            i++;
            while (i < len) {
                if (buf[i] == '\\' && i + 1u < len && buf[i + 1u] == '\n') {
                    i += 2u;
                    line_no++;
                    line_start = i;
                    continue;
                }
                if (buf[i] == '\\' && i + 2u < len && buf[i + 1u] == '\r' && buf[i + 2u] == '\n') {
                    i += (usize)CLINT_CRLF_CONT_LEN;
                    line_no++;
                    line_start = i;
                    continue;
                }
                if (buf[i] == '\n') break;
                i++;
            }
            if (check_libc || check_posix || check_bound) {
                clint_scan_include_directive(eng, file_idx, rps, buf, dir_line_start, dir_start, i,
                                             dir_line_no, check_libc, check_posix, check_bound);
            }
            continue;
        }

        at_line_start = 0;
        usize tok_start = i;
        u32 tok_line = line_no;
        usize col_raw = tok_start - line_start + 1u;
        u16 tok_col = (col_raw > CLINT_DIAG_LIMIT_MAX) ? (u16)CLINT_DIAG_LIMIT_MAX : (u16)col_raw;

        /* String and char literals (including L/u/U/u8 prefixes) */
        usize qprefix = 0u;
        if (c == 'u' && i + 2u < len && buf[i + 1u] == '8' &&
            (buf[i + 2u] == '"' || buf[i + 2u] == '\'')) {
            qprefix = 2u;
        } else if ((c == 'L' || c == 'u' || c == 'U') && i + 1u < len &&
                   (buf[i + 1u] == '"' || buf[i + 1u] == '\'')) {
            qprefix = 1u;
        }
        if (qprefix > 0u || c == '"' || c == '\'') {
            usize qpos = i + qprefix;
            u8 quote = buf[qpos];
            i = qpos + 1u;
            while (i < len) {
                if (buf[i] == '\\' && i + 1u < len) {
                    if (buf[i + 1u] == '\n') {
                        line_no++;
                        line_start = i + 2u;
                    }
                    i += 2u;
                    continue;
                }
                if (buf[i] == quote) {
                    i++;
                    break;
                }
                if (buf[i] == '\n') break;
                i++;
            }
            if (ls.saw_first_semi && !ls.saw_code_after_semi) ls.saw_first_semi = 0;
            prev_tok = CLINT_PREV_NONE;
            if (check_rep) {
                u32 tid = clint_intern_get(&eng->intern, buf + tok_start, i - tok_start);
                if (tid) clint_file_push_tok(f, tok_line, tid, 0, 0, func_id, rep_min, &op_count);
            }
            continue;
        }

        /* Numeric literals */
        if (ascii_is_digit(c) || (c == '.' && i + 1u < len && ascii_is_digit(buf[i + 1u]))) {
            i++;
            if (c == '.') i = tok_start + 2u;
            while (i < len) {
                u8 ch = buf[i];
                if ((ch == 'e' || ch == 'E' || ch == 'p' || ch == 'P') && i + 1u < len &&
                    (buf[i + 1u] == '+' || buf[i + 1u] == '-')) {
                    i += 2u;
                } else if (clint_is_ident_char(ch) || ch == '.') {
                    i++;
                } else {
                    break;
                }
            }
            Str ntok = str_make(buf + tok_start, (isize)(i - tok_start));
            b32 in_exempt = (enum_depth >= 0 || const_brace_depth > 0 || const_stmt_depth >= 0 ||
                             ls.const_exempt || ls.static_assert_exempt || ls.base_printf_depth > 0);
            if (check_magic && !in_exempt &&
                !clint_is_allowed_magic_num(ntok, prev_tok == CLINT_PREV_SHIFT)) {
                clint_emit_diag(eng, file_idx, tok_line, tok_col, CLINT_RULE_MAGIC_NUM, ntok);
            }
            if (ls.saw_first_semi && !ls.saw_code_after_semi) ls.saw_first_semi = 0;
            prev_tok = CLINT_PREV_NONE;
            if (check_rep) {
                u32 tid = clint_intern_get(&eng->intern, buf + tok_start, i - tok_start);
                if (tid) clint_file_push_tok(f, tok_line, tid, 0, 0, func_id, rep_min, &op_count);
            }
            continue;
        }

        /* Identifiers and keywords */
        if (clint_is_ident_start(c)) {
            i++;
            while (i < len && clint_is_ident_char(buf[i])) i++;
            usize tlen = i - tok_start;
            Str tok = str_make(buf + tok_start, (isize)tlen);

            if (str_eq(tok, STR("enum"))) saw_enum = 1;

            if (run_diag && ls.nwords < CLINT_LINE_WORD_CAP) {
                ls.words[ls.nwords++] = tok;
                if (ls.nwords == 1) {
                    if (brace_depth == 0 && str_eq(tok, STR("const"))) ls.maybe_const = 1;
                    else if (str_eq(tok, STR("BASE_STATIC_ASSERT"))) ls.static_assert_exempt = 1;
                } else if (ls.nwords == 2) {
                    if (str_eq(ls.words[0], STR("static")) && str_eq(tok, STR("const"))) {
                        ls.maybe_const = 1;
                    }
                }
            }

            if (run_diag && str_eq(tok, STR("BASE_PRINTF"))) {
                ls.base_printf_wait = 1;
            }

            /* Peek next non-space/tab byte for call / for(...) checks */
            usize pk = i;
            while (pk < len && (buf[pk] == ' ' || buf[pk] == '\t')) pk++;
            b32 followed_by_lparen = (pk < len && buf[pk] == '(');

            /* Style: legacy types & raw long */
            if (check_types && clint_is_legacy_type(tok)) {
                clint_emit_diag(eng, file_idx, tok_line, tok_col, CLINT_RULE_LEGACY_TYPES, tok);
            } else if (check_long && !ls.saw_raw_long && str_eq(tok, STR("long"))) {
                ls.saw_raw_long = 1;
                clint_emit_diag(eng, file_idx, tok_line, tok_col, CLINT_RULE_RAW_LONG, tok);
            }

            /* Libc & POSIX calls (ignore member access .fn / ->fn and CRT definitions) */
            if (followed_by_lparen && prev_tok != CLINT_PREV_MEMBER) {
                b32 is_crt_def = allow_crt && clint_is_crt_mem_sym(tok) && ls.nwords >= 2 &&
                                 (str_eq(ls.words[0], STR("void")) ||
                                  str_eq(ls.words[0], STR("int")) ||
                                  str_eq(ls.words[0], STR("i32")));
                if (check_libc && !is_crt_def && clint_is_libc_call(tok)) {
                    clint_emit_diag(eng, file_idx, tok_line, tok_col, CLINT_RULE_LIBC, tok);
                } else if (check_posix && clint_is_posix_call(tok)) {
                    clint_emit_diag(eng, file_idx, tok_line, tok_col, CLINT_RULE_POSIX, tok);
                }
            }

            /* Multi-stmt tracking: for(...) header & code after semicolon */
            if (check_multi && !ls.in_for_hdr && str_eq(tok, STR("for")) && followed_by_lparen) {
                ls.in_for_hdr = 1;
                ls.for_depth = 0;
            }
            if (!ls.in_for_hdr && ls.saw_first_semi && !ls.saw_code_after_semi) {
                ls.saw_code_after_semi = 1;
            }

            /* Repetition inline token + window emission */
            if (check_rep) {
                b32 is_kw = clint_is_rep_keyword(tok);
                b32 is_op = is_kw && clint_is_rep_exec_word(tok);
                u32 tid = clint_intern_get(&eng->intern, buf + tok_start, tlen);
                if (tid) {
                    clint_file_push_tok(f, tok_line, tid, !is_kw, is_op, func_id, rep_min, &op_count);
                }
            }

            prev_tok = CLINT_PREV_NONE;
            continue;
        }

        /* Operators and punctuation */
        static const char *const kOps3[] = { ">>=", "<<=", "..." };
        static const char *const kOps2[] = {
            "->", "++", "--", "<<", ">>", "&&", "||", "+=", "-=", "*=", "/=", "%=",
            "|=", "^=", "&=", "==", "!=", "<=", ">=", "##", "::",
        };
        usize op_len = 1u;
        for (isize k = 0; k < countof(kOps3); ++k) {
            usize l = (usize)cstr_len(kOps3[k]);
            if (i + l <= len && mem_eq(buf + i, kOps3[k], l)) {
                op_len = l;
                break;
            }
        }
        if (op_len == 1u) {
            for (isize k = 0; k < countof(kOps2); ++k) {
                usize l = (usize)cstr_len(kOps2[k]);
                if (i + l <= len && mem_eq(buf + i, kOps2[k], l)) {
                    op_len = l;
                    break;
                }
            }
        }
        Str op_str = str_make(buf + tok_start, (isize)op_len);
        i += op_len;

        /* Cramped comma check in O(1) */
        if (op_len == 1u && c == ',' && check_comma && !ls.saw_comma_err && i < len) {
            u8 nx = buf[i];
            if (ascii_is_alnum(nx) || nx == '_' || nx == '"' || nx == '\'' ||
                nx == '&' || nx == '*' || nx == '(') {
                ls.saw_comma_err = 1;
                clint_emit_diag(eng, file_idx, tok_line, tok_col, CLINT_RULE_CRAMPED_COMMA, STR_EMPTY);
            }
        }

        /* BASE_PRINTF(...) parenthesis depth tracking */
        if (ls.base_printf_wait) {
            if (op_len == 1u && c == '(') {
                ls.base_printf_depth = 1;
                ls.base_printf_wait = 0;
            } else {
                ls.base_printf_wait = 0;
            }
        } else if (ls.base_printf_depth > 0 && op_len == 1u) {
            if (c == '(') ls.base_printf_depth++;
            else if (c == ')') ls.base_printf_depth--;
        }

        /* Multi-stmt tracking */
        if (check_multi && !ls.saw_multi_err && !clint_line_exempt_multi(ls.words, ls.nwords)) {
            if (ls.in_for_hdr) {
                if (op_len == 1u && c == '(') ls.for_depth++;
                else if (op_len == 1u && c == ')') {
                    ls.for_depth--;
                    if (ls.for_depth <= 0) ls.in_for_hdr = 0;
                }
            } else if (op_len == 1u && c == ';') {
                if (ls.saw_first_semi && ls.saw_code_after_semi) {
                    ls.saw_multi_err = 1;
                    clint_emit_diag(eng, file_idx, tok_line, tok_col, CLINT_RULE_MULTI_STMT, STR_EMPTY);
                }
                ls.saw_first_semi = 1;
                ls.saw_code_after_semi = 0;
            } else if (ls.saw_first_semi && !ls.saw_code_after_semi) {
                if ((op_len == 1u &&
                     (c == '*' || c == '(' || c == '!' || c == '~' || c == '+' || c == '-' || c == '&')) ||
                    (op_len == 2u &&
                     (mem_eq(buf + tok_start, "++", 2u) || mem_eq(buf + tok_start, "--", 2u)))) {
                    ls.saw_code_after_semi = 1;
                } else {
                    ls.saw_first_semi = 0;
                }
            }
        }

        /* const ... = { ... } magic_num exemption (single-pass rollback, persists across newlines) */
        if (op_len == 1u && c == '=' && ls.maybe_const && !ls.const_exempt) {
            ls.const_exempt = 1;
            if (const_stmt_depth < 0) const_stmt_depth = brace_depth;
            if (check_magic) {
                clint_rollback_line_magic(eng, file_idx, ls.magic_diag_mark, ls.magic_cnt_mark,
                                          ls.magic_ovf_mark, ls.magic_tot_mark);
            }
        }

        /* Shared structural brace/enum/table/function tracking */
        b32 in_data_block = (enum_depth >= 0) || (table_depth >= 0);
        b32 is_op = clint_is_rep_exec_op(op_str);
        if (op_len == 1u && c == '=' && !in_data_block && brace_depth > 0) is_op = 1;

        u32 tok_func_id = func_id;
        if (op_len == 1u) {
            if (c == '{') {
                if (saw_enum && enum_depth < 0) {
                    enum_depth = brace_depth;
                    saw_enum = 0;
                } else if (saw_top_assign && table_depth < 0) {
                    table_depth = brace_depth;
                    saw_top_assign = 0;
                }
                if (ls.const_exempt || const_stmt_depth >= 0 || const_brace_depth > 0) {
                    const_brace_depth++;
                }
                brace_depth++;
            } else if (c == '}') {
                if (brace_depth > 0) brace_depth--;
                if (enum_depth >= 0 && brace_depth == enum_depth) enum_depth = IDX_NONE;
                if (table_depth >= 0 && brace_depth == table_depth) table_depth = IDX_NONE;
                if (const_brace_depth > 0) const_brace_depth--;
                if (const_stmt_depth >= 0 && brace_depth < const_stmt_depth) const_stmt_depth = IDX_NONE;
                if (brace_depth == 0) {
                    saw_enum = 0;
                    saw_top_assign = 0;
                }
            } else if (c == '=') {
                if (enum_depth < 0) saw_enum = 0;
                if (brace_depth == 0) saw_top_assign = 1;
            } else if (c == ';') {
                if (enum_depth < 0) saw_enum = 0;
                if (const_stmt_depth >= 0 && brace_depth == const_stmt_depth) {
                    const_stmt_depth = IDX_NONE;
                }
                if (brace_depth == 0) saw_top_assign = 0;
            }
        }

        if (check_rep) {
            u32 tid = clint_intern_get(&eng->intern, buf + tok_start, op_len);
            if (tid) {
                clint_file_push_tok(f, tok_line, tid, 0, is_op, tok_func_id, rep_min, &op_count);
            }
        }
        if (op_len == 1u && c == '}' && brace_depth == 0) func_id++;

        /* Track previous token kind for O(1) member/shift lookbehind */
        if ((op_len == 1u && c == '.') || (op_len == 2u && mem_eq(buf + tok_start, "->", 2u))) {
            prev_tok = CLINT_PREV_MEMBER;
        } else if (op_len == 2u && (mem_eq(buf + tok_start, "<<", 2u) || mem_eq(buf + tok_start, ">>", 2u))) {
            prev_tok = CLINT_PREV_SHIFT;
        } else {
            prev_tok = CLINT_PREV_NONE;
        }
    }

    if (run_diag) {
        u32 total_lines = (buf[len - 1u] == '\n') ? (line_no - 1u) : line_no;
        f->total_lines = total_lines;
        if (check_lines && eng->cfg.max_file_lines > 0u && total_lines >= eng->cfg.max_file_lines) {
            char lmsg[CLINT_SYM_MAX_LEN];
            cstr_fmt(lmsg, (isize)sizeof(lmsg), "%u/%u", total_lines, eng->cfg.max_file_lines);
            clint_emit_diag(eng, file_idx, total_lines, 1u, CLINT_RULE_FILE_LINES, str_from_cstr(lmsg));
        }
    }
}

static inline i32 clint_engine_scan_buffer(ClintEngine *eng, const char *rel_path,
                                           const u8 *buf, usize len, b32 is_changed) {
    if (!eng || !rel_path || !rel_path[0]) return IDX_NONE;
    Str rps = clint_normalize_rel(str_from_cstr(rel_path));
    if (!clint_has_code_ext(rps, eng->cfg.allow_cpp_ext)) return IDX_NONE;
    if (clint_patlist_matches(&eng->cfg.skip_paths, rps)) return IDX_NONE;

    ClintFile *fg = (ClintFile *)clint_vec_grow(eng->files, &eng->file_cap,
                                                eng->file_count + 1u, sizeof(ClintFile));
    if (!fg) return IDX_NONE;
    eng->files = fg;
    u32 file_idx = (u32)eng->file_count++;
    ClintFile *f = &eng->files[file_idx];
    mem_zero(f, sizeof(*f));
    f->path       = str_clone(&eng->arena, rps);
    f->diag_start = (u32)eng->diag_count;
    f->is_changed = is_changed;

    if (!buf || len == 0u) return (i32)file_idx;

    b32 check_rep = ((eng->cfg.enabled_rules & CLINT_MASK_REP) != 0u) &&
                    !clint_patlist_matches(&eng->cfg.rep_exclude, rps) &&
                    !clint_is_generated_filename(rps) &&
                    !clint_is_generated_header(buf, len);
    f->rep_enabled = check_rep;
    clint_scan_tokens_core(eng, f, file_idx, rps, buf, len, 1, check_rep);
    return (i32)file_idx;
}
