#pragma once

/*
 * clint_rep.h — Cross-File Repetition Matcher (Exact + Alpha-Renamed Token Clones),
 *               Git-Diff Delta Support, and Agent-First Token-Efficient Report Formatter.
 *
 * Freestanding C11 (zero libc, zero POSIX, zero stdio).
 */

/* ---- Canonical Alpha-Renamed Pattern Hashing ---- */

static const u32 CLINT_ID_UNSEEN   = 0xFFFFFFFFu;
static const u32 CLINT_ID_TAG_BIT  = 0x80000000u;
static const u32 CLINT_END_SHIFT_A = 32u;
static const u32 CLINT_END_SHIFT_D = 13u;

static inline u64 clint_rep_pattern_hash(const ClintTok *toks, u32 start, u32 rep_min) {
    u64 h = FNV1A_64_OFFSET;
    u32 seen[CLINT_REP_MAX_WINDOW];
    u32 id_count = 0u;
    for (u32 k = 0u; k < rep_min; ++k) {
        const ClintTok *t = &toks[start + k];
        u32 code = 0u;
        if (!t->is_id) {
            code = t->shape_id;
        } else {
            u32 found = CLINT_ID_UNSEEN;
            for (u32 i = 0u; i < id_count; ++i) {
                if (seen[i] == t->text_id) {
                    found = i;
                    break;
                }
            }
            if (found == CLINT_ID_UNSEEN && id_count < CLINT_REP_MAX_WINDOW) {
                seen[id_count] = t->text_id;
                code = CLINT_ID_TAG_BIT | id_count;
                id_count++;
            } else if (found != CLINT_ID_UNSEEN) {
                code = CLINT_ID_TAG_BIT | found;
            } else {
                code = CLINT_ID_TAG_BIT | id_count;
            }
        }
        h ^= (u64)code;
        h *= FNV1A_64_PRIME;
    }
    return h;
}

static inline b32 clint_rep_patterns_equal(const ClintTok *a, u32 ai,
                                           const ClintTok *b, u32 bi, u32 rep_min) {
    u32 seen_a[CLINT_REP_MAX_WINDOW];
    u32 seen_b[CLINT_REP_MAX_WINDOW];
    u32 id_count = 0u;
    for (u32 k = 0u; k < rep_min; ++k) {
        const ClintTok *ta = &a[ai + k];
        const ClintTok *tb = &b[bi + k];
        if (ta->shape_id != tb->shape_id) return 0;
        if (ta->is_id) {
            u32 fa = CLINT_ID_UNSEEN;
            u32 fb = CLINT_ID_UNSEEN;
            for (u32 i = 0u; i < id_count; ++i) {
                if (seen_a[i] == ta->text_id) fa = i;
                if (seen_b[i] == tb->text_id) fb = i;
            }
            if (fa != fb) return 0;
            if (fa == CLINT_ID_UNSEEN && id_count < CLINT_REP_MAX_WINDOW) {
                seen_a[id_count] = ta->text_id;
                seen_b[id_count] = tb->text_id;
                id_count++;
            }
        }
    }
    return 1;
}

/* ---- Git-Diff Helper: Feed Old Blob & Mark Added Lines ---- */

static inline void clint_engine_mark_added_lines(ClintEngine *eng, const char *rel_path,
                                                 const u32 *lines, usize count) {
    if (!eng || !rel_path || !lines || count == 0u) return;
    Str rps = clint_normalize_rel(str_from_cstr(rel_path));
    for (usize i = 0; i < eng->file_count; ++i) {
        if (str_eq(eng->files[i].path, rps)) {
            eng->files[i].is_changed = 1;
            eng->has_git_diff = 1;
            for (usize k = 0; k < count; ++k) {
                clint_linelist_add(&eng->files[i].added_lines, lines[k]);
            }
            return;
        }
    }
}

static inline void clint_engine_add_git_base_blob(ClintEngine *eng, const u8 *buf, usize len) {
    if (!eng || !(eng->cfg.enabled_rules & CLINT_MASK_REP) || !buf || len == 0u) return;
    if (clint_is_generated_header(buf, len)) return;
    eng->has_git_diff = 1;

    ClintFile tmp;
    mem_zero(&tmp, sizeof(tmp));
    clint_scan_tokens_core(eng, &tmp, 0u, STR_EMPTY, buf, len, 0, 1);

    u32 rep_min = eng->cfg.rep_min_tokens;
    for (usize wi = 0; wi < tmp.nwins; ++wi) {
        u64 ph = clint_rep_pattern_hash(tmp.toks, tmp.wins[wi], rep_min);
        clint_counter_add(&eng->git_delta, ph, -1);
    }
    os_mem_free(tmp.toks);
    os_mem_free(tmp.wins);
}

/* ---- Clone Verification (O(1) Stamped Bidirectional Bindings) ---- */

enum { CLINT_VERIFY_MIN_CAP = 64 };

typedef struct {
    u32 *fwd_to;
    u32 *fwd_pos;
    u32 *fwd_stamp;
    u32 *rev_to;
    u32 *rev_pos;
    u32 *rev_stamp;
    u32  cap;
    u32  stamp;
} ClintVerifyWork;

typedef struct {
    i32 src_idx;
    u32 start;
    i32 next;
} ClintRepEntry;

typedef struct {
    u64 hash;
    i32 rep_src;
    u32 rep_start;
    i32 first;
    i32 last;
    u32 count;
    b32 saturated;
    i32 next_group;
} ClintShapeGroup;

typedef struct {
    u32 a;
    u32 b;
    i32 delta;
    u32 end;
    u8  used;
} ClintRepEnd;

static inline b32 clint_verify_init(ClintVerifyWork *w, u32 max_id) {
    mem_zero(w, sizeof(*w));
    u32 cap = max_id + 1u;
    if (cap < CLINT_VERIFY_MIN_CAP) cap = CLINT_VERIFY_MIN_CAP;
    w->fwd_to    = (u32 *)os_mem_alloc(sizeof(u32) * cap);
    w->fwd_pos   = (u32 *)os_mem_alloc(sizeof(u32) * cap);
    w->fwd_stamp = (u32 *)os_mem_calloc(cap, sizeof(u32));
    w->rev_to    = (u32 *)os_mem_alloc(sizeof(u32) * cap);
    w->rev_pos   = (u32 *)os_mem_alloc(sizeof(u32) * cap);
    w->rev_stamp = (u32 *)os_mem_calloc(cap, sizeof(u32));
    if (!w->fwd_to || !w->fwd_pos || !w->fwd_stamp ||
        !w->rev_to || !w->rev_pos || !w->rev_stamp) {
        os_mem_free(w->fwd_to);
        os_mem_free(w->fwd_pos);
        os_mem_free(w->fwd_stamp);
        os_mem_free(w->rev_to);
        os_mem_free(w->rev_pos);
        os_mem_free(w->rev_stamp);
        mem_zero(w, sizeof(*w));
        return 0;
    }
    w->cap = cap;
    return 1;
}

static inline void clint_verify_free(ClintVerifyWork *w) {
    os_mem_free(w->fwd_to);
    os_mem_free(w->fwd_pos);
    os_mem_free(w->fwd_stamp);
    os_mem_free(w->rev_to);
    os_mem_free(w->rev_pos);
    os_mem_free(w->rev_stamp);
    mem_zero(w, sizeof(*w));
}

static inline void clint_verify_run(const ClintFile *a, u32 i, const ClintFile *b, u32 j,
                                    u32 limit, ClintVerifyWork *work,
                                    u32 *out_n, b32 *out_exact, u32 *out_advance) {
    work->stamp++;
    if (work->stamp == 0u) {
        mem_zero(work->fwd_stamp, sizeof(u32) * work->cap);
        mem_zero(work->rev_stamp, sizeof(u32) * work->cap);
        work->stamp = 1u;
    }
    u32 stamp = work->stamp;
    b32 exact = 1;
    u32 fn_a = a->toks[i].func_id;
    u32 fn_b = b->toks[j].func_id;
    for (u32 k = 0u; k < limit; ++k) {
        const ClintTok *ta = &a->toks[i + k];
        const ClintTok *tb = &b->toks[j + k];
        if (ta->func_id != fn_a || tb->func_id != fn_b || ta->shape_id != tb->shape_id) {
            *out_n = k;
            *out_exact = exact;
            *out_advance = k;
            return;
        }
        if (ta->is_id) {
            u32 aid = ta->text_id;
            u32 bid = tb->text_id;
            if (work->fwd_stamp[aid] == stamp) {
                if (work->fwd_to[aid] != bid) {
                    *out_n = k;
                    *out_exact = exact;
                    *out_advance = work->fwd_pos[aid] + 1u;
                    return;
                }
            } else {
                work->fwd_stamp[aid] = stamp;
                work->fwd_to[aid]    = bid;
                work->fwd_pos[aid]   = k;
            }
            if (work->rev_stamp[bid] == stamp) {
                if (work->rev_to[bid] != aid) {
                    *out_n = k;
                    *out_exact = exact;
                    *out_advance = work->rev_pos[bid] + 1u;
                    return;
                }
            } else {
                work->rev_stamp[bid] = stamp;
                work->rev_to[bid]    = aid;
                work->rev_pos[bid]   = k;
            }
            if (aid != bid) exact = 0;
        }
    }
    *out_n = limit;
    *out_exact = exact;
    *out_advance = limit;
}

static inline u32 clint_rep_end_hash(u32 a, u32 b, i32 delta) {
    u64 h = ((u64)a << CLINT_END_SHIFT_A) ^ (u64)b ^ ((u64)(u32)delta << CLINT_END_SHIFT_D);
    h ^= h >> MURMUR3_SHIFT;
    h *= MURMUR3_MIX1;
    h ^= h >> MURMUR3_SHIFT;
    return (u32)h;
}

static inline b32 clint_rep_git_matches(const ClintEngine *eng, const ClintFile *f,
                                        u32 tok_start, u32 n) {
    if (!f->is_changed || f->added_lines.count == 0u) return 0;
    u32 rep_min = eng->cfg.rep_min_tokens;
    for (u32 k = tok_start; k + rep_min <= tok_start + n; ++k) {
        u64 ph = clint_rep_pattern_hash(f->toks, k, rep_min);
        if (clint_counter_get(&eng->git_delta, ph) <= 0) continue;
        for (u32 t = k; t < k + rep_min; ++t) {
            if (clint_linelist_has(&f->added_lines, f->toks[t].line)) return 1;
        }
    }
    return 0;
}

static inline b32 clint_site_overlaps(const ClintCloneSite *s, u32 file_idx, u32 tok_start,
                                      u32 tok_len, u32 min_overlap) {
    if (s->file_idx != file_idx) return 0;
    u32 lo = (s->tok_start > tok_start) ? s->tok_start : tok_start;
    u32 hi_s = s->tok_start + s->tok_len;
    u32 hi_n = tok_start + tok_len;
    u32 hi = (hi_s < hi_n) ? hi_s : hi_n;
    if (hi <= lo) return 0;
    u32 ov = hi - lo;
    u32 half_s = s->tok_len / 2u;
    u32 half_n = tok_len / 2u;
    u32 req = min_overlap;
    if (half_s > req) req = half_s;
    if (half_n > req) req = half_n;
    return ov >= req;
}

static inline void clint_clone_absorb_overlaps(ClintEngine *eng, ClintClone *c, i32 keep_idx) {
    ClintCloneSite *keep = &eng->clone_sites[keep_idx];
    i32 prev = IDX_NONE;
    i32 si = c->site_head;
    while (si >= 0) {
        i32 next = eng->clone_sites[si].next;
        if (si != keep_idx) {
            ClintCloneSite *other = &eng->clone_sites[si];
            if (other->file_idx == keep->file_idx &&
                other->tok_start < keep->tok_start + keep->tok_len &&
                keep->tok_start < other->tok_start + other->tok_len) {
                u32 lo = (other->tok_start < keep->tok_start) ? other->tok_start : keep->tok_start;
                u32 hi_k = keep->tok_start + keep->tok_len;
                u32 hi_o = other->tok_start + other->tok_len;
                u32 hi = (hi_o > hi_k) ? hi_o : hi_k;
                const ClintFile *f = &eng->files[keep->file_idx];
                keep->tok_start = lo;
                keep->tok_len   = hi - lo;
                keep->line      = f->toks[lo].line;
                keep->end_line  = f->toks[hi - 1u].line;
                if (prev >= 0) eng->clone_sites[prev].next = next;
                else c->site_head = next;
                if (c->site_tail == si) c->site_tail = prev;
                if (c->site_count > 0u) c->site_count--;
                si = next;
                continue;
            }
        }
        prev = si;
        si = next;
    }
}

static inline i32 clint_clone_add_site(ClintEngine *eng, ClintClone *c, u32 file_idx,
                                       u32 tok_start, u32 tok_len) {
    for (i32 si = c->site_head; si >= 0; si = eng->clone_sites[si].next) {
        ClintCloneSite *s = &eng->clone_sites[si];
        if (s->file_idx == file_idx &&
            s->tok_start < tok_start + tok_len && tok_start < s->tok_start + s->tok_len) {
            if (tok_len > s->tok_len) {
                const ClintFile *f = &eng->files[file_idx];
                s->tok_start = tok_start;
                s->tok_len   = tok_len;
                s->line      = f->toks[tok_start].line;
                s->end_line  = f->toks[tok_start + tok_len - 1u].line;
                clint_clone_absorb_overlaps(eng, c, si);
            }
            return si;
        }
    }
    ClintCloneSite *sg = (ClintCloneSite *)clint_vec_grow(
        eng->clone_sites, &eng->clone_site_cap, eng->clone_site_count + 1u, sizeof(ClintCloneSite));
    if (!sg) return IDX_NONE;
    eng->clone_sites = sg;
    i32 idx = (i32)eng->clone_site_count++;
    const ClintFile *f = &eng->files[file_idx];
    ClintCloneSite *s = &eng->clone_sites[idx];
    s->file_idx  = file_idx;
    s->line      = f->toks[tok_start].line;
    s->end_line  = f->toks[tok_start + tok_len - 1u].line;
    s->tok_start = tok_start;
    s->tok_len   = tok_len;
    s->next      = IDX_NONE;
    if (c->site_tail >= 0) eng->clone_sites[c->site_tail].next = idx;
    else c->site_head = idx;
    c->site_tail = idx;
    c->site_count++;
    return idx;
}

static inline void clint_clone_sync_primary(ClintEngine *eng, ClintClone *c) {
    if (c->site_head < 0) return;
    const ClintCloneSite *sa = &eng->clone_sites[c->site_head];
    c->file_a     = sa->file_idx;
    c->line_a     = sa->line;
    c->end_line_a = sa->end_line;
    c->tok_a      = sa->tok_start;
    if (sa->next >= 0) {
        const ClintCloneSite *sb = &eng->clone_sites[sa->next];
        c->file_b     = sb->file_idx;
        c->line_b     = sb->line;
        c->end_line_b = sb->end_line;
        c->tok_b      = sb->tok_start;
    }
}

static inline void clint_record_clone(ClintEngine *eng, u32 a_idx, u32 i,
                                      u32 b_idx, u32 j, u32 n, b32 exact) {
    if (eng->has_git_diff) {
        b32 hit_a = clint_rep_git_matches(eng, &eng->files[a_idx], i, n);
        b32 hit_b = clint_rep_git_matches(eng, &eng->files[b_idx], j, n);
        if (!hit_a && !hit_b) return;
    }

    if (a_idx > b_idx || (a_idx == b_idx && i > j)) {
        u32 tf = a_idx;
        a_idx = b_idx;
        b_idx = tf;
        u32 tt = i;
        i = j;
        j = tt;
    }

    u32 rep_min = eng->cfg.rep_min_tokens;
    i32 cluster_a = IDX_NONE;
    i32 cluster_b = IDX_NONE;
    for (usize k = 0; k < eng->clone_count; ++k) {
        ClintClone *c = &eng->clones[k];
        b32 has_a = 0;
        b32 has_b = 0;
        for (i32 si = c->site_head; si >= 0; si = eng->clone_sites[si].next) {
            const ClintCloneSite *s = &eng->clone_sites[si];
            if (!has_a && clint_site_overlaps(s, a_idx, i, n, rep_min)) has_a = 1;
            if (!has_b && clint_site_overlaps(s, b_idx, j, n, rep_min)) has_b = 1;
        }
        if (has_a && has_b) {
            clint_clone_add_site(eng, c, a_idx, i, n);
            clint_clone_add_site(eng, c, b_idx, j, n);
            if (n > c->tokens) c->tokens = n;
            if (!exact) c->exact = 0;
            clint_clone_sync_primary(eng, c);
            return;
        }
        if (has_a && cluster_a == IDX_NONE) cluster_a = (i32)k;
        if (has_b && cluster_b == IDX_NONE) cluster_b = (i32)k;
    }

    if (cluster_a != IDX_NONE && cluster_b != IDX_NONE && cluster_a != cluster_b) {
        if (cluster_a > cluster_b) {
            i32 tmp = cluster_a;
            cluster_a = cluster_b;
            cluster_b = tmp;
        }
        ClintClone *dst = &eng->clones[cluster_a];
        ClintClone src = eng->clones[cluster_b];
        if (!exact || !src.exact) dst->exact = 0;
        if (n > dst->tokens) dst->tokens = n;
        if (src.tokens > dst->tokens) dst->tokens = src.tokens;
        clint_clone_add_site(eng, dst, a_idx, i, n);
        clint_clone_add_site(eng, dst, b_idx, j, n);
        for (i32 si = src.site_head; si >= 0; ) {
            ClintCloneSite s = eng->clone_sites[si];
            si = s.next;
            clint_clone_add_site(eng, dst, s.file_idx, s.tok_start, s.tok_len);
        }
        clint_clone_sync_primary(eng, dst);
        usize last = eng->clone_count - 1u;
        if ((usize)cluster_b < last) eng->clones[cluster_b] = eng->clones[last];
        eng->clone_count = last;
        return;
    }

    if (cluster_a != IDX_NONE) {
        ClintClone *c = &eng->clones[cluster_a];
        clint_clone_add_site(eng, c, a_idx, i, n);
        clint_clone_add_site(eng, c, b_idx, j, n);
        if (!exact) c->exact = 0;
        if (n > c->tokens) c->tokens = n;
        clint_clone_sync_primary(eng, c);
        return;
    }
    if (cluster_b != IDX_NONE) {
        ClintClone *c = &eng->clones[cluster_b];
        clint_clone_add_site(eng, c, a_idx, i, n);
        clint_clone_add_site(eng, c, b_idx, j, n);
        if (!exact) c->exact = 0;
        if (n > c->tokens) c->tokens = n;
        clint_clone_sync_primary(eng, c);
        return;
    }

    ClintClone *grown = (ClintClone *)clint_vec_grow(eng->clones, &eng->clone_cap,
                                                     eng->clone_count + 1u, sizeof(ClintClone));
    if (!grown) return;
    eng->clones = grown;
    ClintClone *c = &eng->clones[eng->clone_count++];
    const ClintFile *fa = &eng->files[a_idx];
    const ClintFile *fb = &eng->files[b_idx];
    c->file_a     = a_idx;
    c->line_a     = fa->toks[i].line;
    c->end_line_a = fa->toks[i + n - 1u].line;
    c->tok_a      = i;
    c->file_b     = b_idx;
    c->line_b     = fb->toks[j].line;
    c->end_line_b = fb->toks[j + n - 1u].line;
    c->tok_b      = j;
    c->tokens     = n;
    c->exact      = exact;
    c->site_head  = IDX_NONE;
    c->site_tail  = IDX_NONE;
    c->site_count = 0u;
    clint_clone_add_site(eng, c, a_idx, i, n);
    clint_clone_add_site(eng, c, b_idx, j, n);
}

static inline void clint_run_repetition_match(ClintEngine *eng) {
    if (!(eng->cfg.enabled_rules & CLINT_MASK_REP) || eng->file_count == 0u) return;

    u32 rep_min = eng->cfg.rep_min_tokens;
    if (eng->has_git_diff) {
        for (usize fi = 0; fi < eng->file_count; ++fi) {
            ClintFile *f = &eng->files[fi];
            if (!f->is_changed || !f->rep_enabled) continue;
            for (usize wi = 0; wi < f->nwins; ++wi) {
                u64 ph = clint_rep_pattern_hash(f->toks, f->wins[wi], rep_min);
                clint_counter_add(&eng->git_delta, ph, 1);
            }
        }
    }

    i32 *heads = (i32 *)os_mem_alloc(sizeof(i32) * CLINT_SHAPE_TABLE_SIZE);
    ClintRepEnd *ends = (ClintRepEnd *)os_mem_calloc(CLINT_END_TABLE_SIZE, sizeof(ClintRepEnd));
    ClintVerifyWork work;
    ClintShapeGroup *groups = 0;
    usize group_count = 0u;
    usize group_cap = 0u;
    ClintRepEntry *entries = 0;
    usize entry_count = 0u;
    usize entry_cap = 0u;

    if (!heads || !ends || !clint_verify_init(&work, eng->intern.count)) {
        os_mem_free(heads);
        os_mem_free(ends);
        eng->rep_partial = 1;
        return;
    }
    for (usize i = 0; i < CLINT_SHAPE_TABLE_SIZE; ++i) heads[i] = IDX_NONE;

    i64 pairs = eng->cfg.rep_max_pairs;
    i64 steps = eng->cfg.rep_max_steps;
    u32 bucket_lim = eng->cfg.rep_bucket_limit;
    usize shape_mask = CLINT_SHAPE_TABLE_SIZE - 1u;
    u32 end_mask = CLINT_END_TABLE_SIZE - 1u;
    u32 ends_used = 0u;

    for (usize a_idx = 0; a_idx < eng->file_count; ++a_idx) {
        ClintFile *a = &eng->files[a_idx];
        if (!a->rep_enabled) continue;
        for (usize wi = 0; wi < a->nwins; ++wi) {
            u32 i = a->wins[wi];
            u64 h = clint_rep_pattern_hash(a->toks, i, rep_min);
            usize slot = (usize)(h & shape_mask);
            i32 group_idx = IDX_NONE;
            for (i32 gi = heads[slot]; gi >= 0; gi = groups[gi].next_group) {
                ClintShapeGroup *g = &groups[gi];
                if (g->hash != h) continue;
                if (!clint_rep_patterns_equal(a->toks, i, eng->files[g->rep_src].toks,
                                              g->rep_start, rep_min)) {
                    continue;
                }
                group_idx = gi;
                break;
            }
            if (group_idx < 0) {
                ClintShapeGroup *gg = (ClintShapeGroup *)clint_vec_grow(
                    groups, &group_cap, group_count + 1u, sizeof(ClintShapeGroup));
                if (!gg) {
                    eng->rep_partial = 1;
                    goto done;
                }
                groups = gg;
                group_idx = (i32)group_count++;
                ClintShapeGroup *g = &groups[group_idx];
                g->hash       = h;
                g->rep_src    = (i32)a_idx;
                g->rep_start  = i;
                g->first      = IDX_NONE;
                g->last       = IDX_NONE;
                g->count      = 0u;
                g->saturated  = 0;
                g->next_group = heads[slot];
                heads[slot]   = group_idx;
            }
            ClintShapeGroup *group = &groups[group_idx];
            if (group->count >= bucket_lim) {
                if (!group->saturated) {
                    for (i32 ei = group->first; ei >= 0; ei = entries[ei].next) {
                        eng->files[entries[ei].src_idx].rep_partial = 1;
                    }
                    group->saturated = 1;
                }
                a->rep_partial = 1;
                eng->rep_partial = 1;
                continue;
            }
            for (i32 ei = group->first; ei >= 0; ei = entries[ei].next) {
                i32 b_idx = entries[ei].src_idx;
                if (eng->has_git_diff && !a->is_changed && !eng->files[b_idx].is_changed) {
                    continue;
                }
                u32 j = entries[ei].start;
                if ((i32)a_idx == b_idx && (i32)i - (i32)j < (i32)rep_min) continue;
                i32 delta = (i32)i - (i32)j;
                u32 eh = clint_rep_end_hash((u32)a_idx, (u32)b_idx, delta) & end_mask;
                ClintRepEnd *found = 0;
                for (u32 p = 0u; p < CLINT_END_TABLE_SIZE; ++p) {
                    ClintRepEnd *e = &ends[eh];
                    if (!e->used) break;
                    if (e->a == (u32)a_idx && e->b == (u32)b_idx && e->delta == delta) {
                        found = e;
                        break;
                    }
                    eh = (eh + 1u) & end_mask;
                }
                if (found && found->end > i) continue;
                if (pairs <= 0 || steps <= 0) {
                    eng->rep_partial = 1;
                    goto done;
                }
                ClintFile *b = &eng->files[b_idx];
                u32 limit = (u32)(a->ntoks - i);
                u32 blim  = (u32)(b->ntoks - j);
                if (blim < limit) limit = blim;
                if ((i32)a_idx == b_idx && (u32)delta < limit) limit = (u32)delta;
                u32 vlim = ((i64)limit > steps) ? (u32)steps : limit;
                u32 n = 0u;
                u32 advance = 0u;
                b32 exact = 0;
                clint_verify_run(a, i, b, j, vlim, &work, &n, &exact, &advance);
                if ((i64)n == steps && n < limit) {
                    a->rep_partial = 1;
                    b->rep_partial = 1;
                    eng->rep_partial = 1;
                }
                pairs--;
                steps -= (i64)n + 1;
                if (n >= rep_min) {
                    u32 end_val = ((i32)a_idx != b_idx || n < (u32)delta) ? i + advance : i + 1u;
                    u32 eslot = clint_rep_end_hash((u32)a_idx, (u32)b_idx, delta) & end_mask;
                    for (u32 p = 0u; p < CLINT_END_TABLE_SIZE; ++p) {
                        ClintRepEnd *e = &ends[eslot];
                        if (!e->used) {
                            if (ends_used * 2u < CLINT_END_TABLE_SIZE) {
                                e->used  = 1u;
                                e->a     = (u32)a_idx;
                                e->b     = (u32)b_idx;
                                e->delta = delta;
                                e->end   = end_val;
                                ends_used++;
                            }
                            break;
                        }
                        if (e->a == (u32)a_idx && e->b == (u32)b_idx && e->delta == delta) {
                            e->end = end_val;
                            break;
                        }
                        eslot = (eslot + 1u) & end_mask;
                    }
                    clint_record_clone(eng, (u32)a_idx, i, (u32)b_idx, j, n, exact);
                }
            }
            ClintRepEntry *eg = (ClintRepEntry *)clint_vec_grow(
                entries, &entry_cap, entry_count + 1u, sizeof(ClintRepEntry));
            if (!eg) {
                eng->rep_partial = 1;
                goto done;
            }
            entries = eg;
            i32 new_idx = (i32)entry_count++;
            entries[new_idx].src_idx = (i32)a_idx;
            entries[new_idx].start   = i;
            entries[new_idx].next    = IDX_NONE;
            if (group->last >= 0) entries[group->last].next = new_idx;
            else group->first = new_idx;
            group->last = new_idx;
            group->count++;
        }
    }

done:
    os_mem_free(heads);
    os_mem_free(groups);
    os_mem_free(entries);
    os_mem_free(ends);
    clint_verify_free(&work);
}

static inline i32 clint_clone_cmp(const ClintEngine *eng, const ClintClone *a, const ClintClone *b) {
    /* Biggest clones first, then highest copy count */
    if (a->tokens != b->tokens) return (a->tokens > b->tokens) ? -1 : 1;
    if (a->site_count != b->site_count) return (a->site_count > b->site_count) ? -1 : 1;
    i32 pc = cstr_cmp(eng->files[a->file_a].path.cdata, eng->files[b->file_a].path.cdata);
    if (pc != 0) return pc;
    if (a->line_a != b->line_a) return (a->line_a < b->line_a) ? -1 : 1;
    return (a->line_b < b->line_b) ? -1 : (a->line_b > b->line_b ? 1 : 0);
}

static inline void clint_engine_finish(ClintEngine *eng) {
    if (!eng || eng->finished) return;
    eng->finished = 1;

    clint_run_repetition_match(eng);

    /* Sort clones deterministically (insertion sort; clone_count is typically small) */
    for (usize i = 1; i < eng->clone_count; ++i) {
        ClintClone key = eng->clones[i];
        usize j = i;
        while (j > 0u && clint_clone_cmp(eng, &key, &eng->clones[j - 1u]) < 0) {
            eng->clones[j] = eng->clones[j - 1u];
            j--;
        }
        eng->clones[j] = key;
    }

    eng->totals[CLINT_RULE_REPETITION] = (u32)eng->clone_count;
    eng->error_count = 0u;
    for (u32 r = 0; r < CLINT_RULE_REPETITION; ++r) {
        eng->error_count += eng->totals[r];
    }
    if (eng->cfg.strict_rep) {
        eng->error_count += eng->totals[CLINT_RULE_REPETITION];
    }

    eng->files_with_errors = 0u;
    for (usize i = 0; i < eng->file_count; ++i) {
        u32 fsum = 0u;
        for (u32 r = 0; r < CLINT_RULE_REPETITION; ++r) fsum += eng->files[i].rule_counts[r];
        if (fsum > 0u) eng->files_with_errors++;
    }
}

static inline b32 clint_engine_failed(const ClintEngine *eng) {
    return eng && eng->error_count > 0u;
}

/* ---- Agent-First Streaming Report Formatter ---- */

enum {
    CLINT_FMT_BUF_CAP   = 2048,
    CLINT_FMT_FLUSH_PAD = 64,
};

static inline void clint_flush_sb(StrBuf *sb, ClintWriteFn write_fn, void *ud) {
    if (sb->len > 0 && write_fn) {
        write_fn(ud, (const char *)sb->buf, sb->len);
    }
    sb->len = 0;
    if (sb->buf && sb->cap > 0) sb->buf[0] = 0;
}

static inline void clint_write_report(const ClintEngine *eng, ClintFormat fmt, b32 quiet,
                                      ClintWriteFn write_fn, void *ud) {
    if (!eng || !write_fn) return;
    char buf[CLINT_FMT_BUF_CAP];
    StrBuf sb = sb_from_buf(buf, (isize)sizeof(buf));

    /* 1. Per-file style / libc / POSIX / boundary diagnostics */
    for (usize fi = 0; fi < eng->file_count; ++fi) {
        const ClintFile *f = &eng->files[fi];
        u32 fsum = 0u;
        for (u32 r = 0; r < CLINT_RULE_REPETITION; ++r) fsum += f->rule_counts[r];
        if (fsum == 0u) continue;

        usize d_beg = (usize)f->diag_start;
        usize d_end = d_beg + (usize)f->diag_count;
        if (d_end > eng->diag_count) d_end = eng->diag_count;

        if (fmt == CLINT_FMT_COMPACT) {
            sb_str(&sb, f->path);
            sb_cstr(&sb, " [");
            b32 first = 1;
            for (u32 r = 0; r < CLINT_RULE_REPETITION; ++r) {
                if (f->rule_counts[r] == 0u) continue;
                if (!first) sb_char(&sb, ' ');
                sb_fmt(&sb, "%s=%u", clint_rule_tag(r), f->rule_counts[r]);
                first = 0;
            }
            sb_cstr(&sb, "]:");
            for (usize di = d_beg; di < d_end; ++di) {
                const ClintDiag *d = &eng->diags[di];
                if (sb.len > CLINT_FMT_BUF_CAP - CLINT_SYM_MAX_LEN - CLINT_FMT_FLUSH_PAD) {
                    clint_flush_sb(&sb, write_fn, ud);
                }
                sb_fmt(&sb, " %u:%s", d->line, clint_rule_tag(d->rule));
                if (d->sym.len > 0) {
                    sb_char(&sb, ':');
                    sb_str(&sb, d->sym);
                }
            }
            if (f->diag_overflow > 0u) sb_fmt(&sb, " (+%u)", f->diag_overflow);
            sb_char(&sb, '\n');
            clint_flush_sb(&sb, write_fn, ud);
        } else if (fmt == CLINT_FMT_LINE) {
            for (usize di = d_beg; di < d_end; ++di) {
                const ClintDiag *d = &eng->diags[di];
                sb_str(&sb, f->path);
                sb_fmt(&sb, ":%u:%u: %s", d->line, (u32)d->col, clint_rule_tag(d->rule));
                if (d->sym.len > 0) {
                    sb_cstr(&sb, ": ");
                    sb_str(&sb, d->sym);
                }
                sb_char(&sb, '\n');
                clint_flush_sb(&sb, write_fn, ud);
            }
        } else {
            for (usize di = d_beg; di < d_end; ++di) {
                const ClintDiag *d = &eng->diags[di];
                sb_cstr(&sb, "diag\t");
                sb_str(&sb, f->path);
                sb_fmt(&sb, "\t%u\t%u\t%s\t", d->line, (u32)d->col, clint_rule_tag(d->rule));
                sb_str(&sb, d->sym);
                sb_char(&sb, '\n');
                clint_flush_sb(&sb, write_fn, ud);
            }
        }
    }

    /* 2. Cross-file / intra-file repetition findings */
    usize rep_show = eng->clone_count;
    if (eng->cfg.max_rep_findings > 0u && rep_show > (usize)eng->cfg.max_rep_findings) {
        rep_show = (usize)eng->cfg.max_rep_findings;
    }
    for (usize ci = 0; ci < rep_show; ++ci) {
        const ClintClone *c = &eng->clones[ci];
        const char *kind = c->exact ? "exact" : "renamed";
        Str pa = eng->files[c->file_a].path;
        Str pb = eng->files[c->file_b].path;
        if (fmt == CLINT_FMT_COMPACT) {
            if (c->site_count > 2u) {
                sb_fmt(&sb, "rep %s %ut (%ux)", kind, c->tokens, c->site_count);
            } else {
                sb_fmt(&sb, "rep %s %ut", kind, c->tokens);
            }
            u32 shown = 0u;
            for (i32 si = c->site_head; si >= 0 && shown < CLINT_CLONE_SHOW_SITES;
                 si = eng->clone_sites[si].next) {
                const ClintCloneSite *s = &eng->clone_sites[si];
                sb_cstr(&sb, shown == 0u ? " " : " == ");
                sb_str(&sb, eng->files[s->file_idx].path);
                sb_fmt(&sb, ":%u-%u", s->line, s->end_line);
                shown++;
            }
            if (c->site_count > shown) sb_fmt(&sb, " (+%u)", c->site_count - shown);
            sb_char(&sb, '\n');
        } else if (fmt == CLINT_FMT_LINE) {
            sb_str(&sb, pa);
            sb_fmt(&sb, ":%u:1: rep: %s %ut (%ux)", c->line_a, kind, c->tokens, c->site_count);
            u32 shown = 0u;
            for (i32 si = c->site_head; si >= 0 && shown < CLINT_CLONE_SHOW_SITES;
                 si = eng->clone_sites[si].next) {
                const ClintCloneSite *s = &eng->clone_sites[si];
                if (shown == 0u) {
                    shown++;
                    continue;
                }
                sb_cstr(&sb, " == ");
                sb_str(&sb, eng->files[s->file_idx].path);
                sb_fmt(&sb, ":%u-%u", s->line, s->end_line);
                shown++;
            }
            if (c->site_count > shown) sb_fmt(&sb, " (+%u)", c->site_count - shown);
            sb_char(&sb, '\n');
        } else {
            sb_fmt(&sb, "rep\t%s\t%u\t%u\t", kind, c->tokens, c->site_count);
            sb_str(&sb, pa);
            sb_fmt(&sb, "\t%u\t%u\t", c->line_a, c->end_line_a);
            sb_str(&sb, pb);
            sb_fmt(&sb, "\t%u\t%u\n", c->line_b, c->end_line_b);
        }
        clint_flush_sb(&sb, write_fn, ud);
    }
    if (eng->clone_count > rep_show && fmt != CLINT_FMT_TSV) {
        sb_fmt(&sb, "rep (+%u more)\n", (u32)(eng->clone_count - rep_show));
        clint_flush_sb(&sb, write_fn, ud);
    }

    /* 3. Single-line summary (omitted in TSV or quiet-clean mode) */
    b32 failed = clint_engine_failed(eng);
    if (fmt == CLINT_FMT_TSV) return;
    if (quiet && !failed && eng->clone_count == 0u) return;

    sb_fmt(&sb, "CLINT %s files=%u err=%u", failed ? "FAIL" : "OK",
           (u32)eng->file_count, eng->error_count);
    if (eng->error_count > 0u) {
        sb_cstr(&sb, " (");
        b32 first = 1;
        for (u32 r = 0; r < CLINT_RULE_COUNT; ++r) {
            if (r == CLINT_RULE_REPETITION && !eng->cfg.strict_rep) continue;
            if (eng->totals[r] == 0u) continue;
            if (!first) sb_char(&sb, ' ');
            sb_fmt(&sb, "%s=%u", clint_rule_tag(r), eng->totals[r]);
            first = 0;
        }
        sb_char(&sb, ')');
    }
    if (eng->cfg.enabled_rules & CLINT_MASK_REP) {
        sb_fmt(&sb, " rep=%u", (u32)eng->clone_count);
        if (eng->clone_count > 0u && !eng->cfg.strict_rep) sb_cstr(&sb, " (advisory)");
        if (eng->rep_partial) sb_cstr(&sb, " partial");
    }
    sb_char(&sb, '\n');
    clint_flush_sb(&sb, write_fn, ud);
}

static inline void clint_sb_write_cb(void *ud, const char *data, isize len) {
    sb_str((StrBuf *)ud, str_make(data, len));
}

static inline void clint_format_report(const ClintEngine *eng, ClintFormat fmt, b32 quiet, StrBuf *out) {
    clint_write_report(eng, fmt, quiet, clint_sb_write_cb, out);
}
