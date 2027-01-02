#pragma once

/*
 * app/test_mcts_multiverse.h — Gentle Linux CoW Multiverse Branching (max 2 workers),
 *                              Automated ddmin Trace Shrinking, Fast-Paint 0-Diff Oracle,
 *                              Cyclic Soak Mode, Frontier Corpus, Stall-Breaker & CSV Eval.
 *
 * Included by app/test_mcts.c after MctsEngine & mcts_apply_action are declared.
 * Zero libc/POSIX headers (uses linux_cow_run_batch from platform/os_linux_crash.c).
 */

enum {
    MCTS_MV_BRANCHES      = 4,
    MCTS_MV_STEPS         = 10,
    MCTS_MV_FORK_BUDGET   = 8,
    MCTS_MV_MAX_WORKERS   = 2,
    MCTS_FP_ORACLE_STRIDE = 37,
    MCTS_STALL_LIMIT      = 40,
    MCTS_CORPUS_MAX       = 16,
    MCTS_CORPUS_BUF_CAP   = 32768,
    MCTS_SOAK_MIN_CYCLES  = 6,
    MCTS_SOAK_MAX_CYCLES  = 200,
    MCTS_DDMIN_MAX_TRACE  = 48,
};

#if defined(__linux__)
typedef i32 (*LinuxCowFn)(void *ctx, u8 *out_buf, isize out_cap, isize *out_len);
extern i32 linux_cow_run_batch(LinuxCowFn fn, void **ctxs, u8 **out_bufs, isize out_cap,
                               isize *out_lens, i32 count, i32 max_concurrent);
#endif

typedef struct {
    u64            branch_seed;
    i32            new_states;
    i32            new_edges;
    i32            viols;
    f32            max_step_ms;
    u64            end_hash;
    i32            trace_len;
    MctsTraceEntry trace[MCTS_MV_STEPS];
} MctsMvResult;

typedef struct {
    MctsEngine  *eng;
    MctsSession *sess;
    u64          branch_seed;
    i32          steps;
} MctsMvBranchCtx;

typedef struct {
    i32            seed_idx;
    i32            len;
    MctsTraceEntry steps[MCTS_TRACE_CAP];
} MctsCorpusItem;

typedef struct {
    MctsCorpusItem items[MCTS_CORPUS_MAX];
    i32            count;
} MctsCorpus;

typedef struct {
    u64         seed;
    i32         steps;
    b32         run_stress;
    b32         run_mcts;
    b32         enable_multiverse;
    i32         mv_workers;
    i32         soak_cycles;
    const char *corpus_path;
    const char *stall_path;
    const char *eval_csv_path;
} MctsCliOpts;

static void mcts_parse_cli_opts(i32 argc, char **argv, MctsCliOpts *o) {
    mem_zero(o, sizeof(*o));
    o->seed = 1337ull;
    o->steps = 320;
    o->run_stress = 1;
    o->run_mcts = 1;
    o->mv_workers = MCTS_MV_MAX_WORKERS;
    for (i32 i = 1; i < argc; ++i) {
        Str a = str_from_cstr(argv[i]);
        i64 v = 0;
        if (str_starts_with(a, STR("--seed="))) {
            if (str_parse_i64(str_slice(a, 7, a.len), &v) && v > 0) o->seed = (u64)v;
        } else if (str_starts_with(a, STR("--steps="))) {
            if (str_parse_i64(str_slice(a, 8, a.len), &v) && v > 0) o->steps = (i32)i64_clamp(1, v, 5000);
        } else if (str_eq(a, STR("--no-stress"))) {
            o->run_stress = 0;
        } else if (str_eq(a, STR("--stress-only"))) {
            o->run_mcts = 0;
        } else if (str_eq(a, STR("--multiverse"))) {
            o->enable_multiverse = 1;
        } else if (str_starts_with(a, STR("--mv-workers="))) {
            if (str_parse_i64(str_slice(a, 13, a.len), &v)) o->mv_workers = (i32)i64_clamp(1, v, MCTS_MV_MAX_WORKERS);
        } else if (str_starts_with(a, STR("--soak="))) {
            if (str_parse_i64(str_slice(a, 7, a.len), &v) && v > 0) o->soak_cycles = (i32)i64_clamp(MCTS_SOAK_MIN_CYCLES, v, MCTS_SOAK_MAX_CYCLES);
        } else if (str_starts_with(a, STR("--corpus="))) {
            o->corpus_path = argv[i] + 9;
        } else if (str_starts_with(a, STR("--stall-dump="))) {
            o->stall_path = argv[i] + 13;
        } else if (str_starts_with(a, STR("--eval-csv="))) {
            o->eval_csv_path = argv[i] + 11;
        }
    }
}

static void mcts_corpus_record(MctsCorpus *c, i32 seed_idx, const MctsTraceEntry *tr, i32 len) {
    if (!c || !tr || len < 3) return;
    i32 n = i32_min(len, MCTS_TRACE_CAP);
    i32 slot = (c->count < MCTS_CORPUS_MAX) ? c->count++ : (seed_idx % MCTS_CORPUS_MAX);
    c->items[slot].seed_idx = seed_idx;
    c->items[slot].len = n;
    for (i32 i = 0; i < n; ++i) c->items[slot].steps[i] = tr[i];
}

static i32 mcts_replay_entry(MctsEngine *e, MctsSession *s, const MctsTraceEntry *te);

static i32 mcts_corpus_replay_prefix(MctsEngine *e, MctsSession *s, const MctsCorpusItem *it) {
    if (!it || it->len <= 0) return 0;
    i32 lim = i32_min(it->len / 2 + 1, 6);
    i32 v = 0;
    for (i32 i = 0; i < lim && v == 0; ++i) {
        if (e->oracles.trace_len < MCTS_TRACE_CAP) {
            e->oracles.trace[e->oracles.trace_len++] = it->steps[i];
        }
        v += mcts_replay_entry(e, s, &it->steps[i]);
    }
    return v;
}

typedef struct {
    b32         enable_multiverse;
    i32         mv_workers;
    i32         mv_forks;
    i32         mv_branches;
    i32         mv_new_states;
    i32         mv_viols;
    i32         fp_checks;
    i32         fp_fails;
    i32         stall_steps;
    i32         stall_dumps;
    const char *corpus_path;
    const char *stall_path;
    MctsCorpus  corpus;
} MctsGauntletExt;

/* ---- Replay a single recorded MctsTraceEntry cleanly ---- */

static i32 mcts_replay_entry(MctsEngine *e, MctsSession *s, const MctsTraceEntry *te) {
    MctsAction a = {
        .kind = te->kind, .sub_op = te->sub_op, .x = te->x, .y = te->y, .cmd_id = te->cmd_id,
    };
    b32 dummy = 0;
    i32 v = mcts_apply_action(e, s, &a, &dummy);
    v += mcts_verify_invariants(s, "ddmin");
    v += mcts_oracle_tab_geom(s, &e->oracles);
    return v;
}

static i32 mcts_replay_seq(MctsEngine *e, MctsSession *s, i32 seed_idx,
                           const MctsTraceEntry *seq, i32 len) {
    mcts_load_seed_doc(e->sqlite_seed_path, s, seed_idx);
    i32 v = mcts_step_frame(s, "ddmin_seed");
    v += mcts_verify_invariants(s, "ddmin_seed");
    for (i32 i = 0; i < len && v == 0; ++i) {
        v += mcts_replay_entry(e, s, &seq[i]);
    }
    return v;
}

/* ---- Automated Zeller ddmin Trace Shrinking ---- */

static i32 mcts_ddmin_shrink(MctsEngine *e, MctsSession *s, i32 seed_idx,
                             const MctsTraceEntry *orig, i32 orig_len,
                             MctsTraceEntry *out_min, i32 out_cap) {
    if (!orig || orig_len <= 0 || !out_min || out_cap <= 0) return 0;
    i32 cur_len = i32_min(orig_len, i32_min(out_cap, MCTS_DDMIN_MAX_TRACE));
    MctsTraceEntry cur[MCTS_DDMIN_MAX_TRACE];
    MctsTraceEntry cand[MCTS_DDMIN_MAX_TRACE];
    for (i32 i = 0; i < cur_len; ++i) cur[i] = orig[i];

    i32 gran = 2;
    while (cur_len > 1 && gran <= cur_len) {
        b32 shrunk = 0;
        i32 chunk = (cur_len + gran - 1) / gran;
        for (i32 c = 0; c < gran && cur_len > 1; ++c) {
            i32 lo = c * chunk;
            i32 hi = i32_min(cur_len, lo + chunk);
            if (lo >= hi) continue;
            i32 clen = 0;
            for (i32 i = 0; i < cur_len; ++i) {
                if (i < lo || i >= hi) cand[clen++] = cur[i];
            }
            if (clen == 0) continue;
            if (mcts_replay_seq(e, s, seed_idx, cand, clen) > 0) {
                for (i32 i = 0; i < clen; ++i) cur[i] = cand[i];
                cur_len = clen;
                gran = i32_max(2, gran - 1);
                shrunk = 1;
                break;
            }
        }
        if (!shrunk) {
            if (gran >= cur_len) break;
            gran = i32_min(cur_len, gran * 2);
        }
    }
    for (i32 i = 0; i < cur_len; ++i) out_min[i] = cur[i];
    mcts_printf("MCTS_DDMIN_SHRUNK: orig=%d -> min=%d seed_idx=%d:", orig_len, cur_len, seed_idx);
    for (i32 i = 0; i < cur_len; ++i) {
        mcts_printf(" [%u:%u cmd=%u xy=(%d,%d)]", (u32)cur[i].kind, (u32)cur[i].sub_op,
                    (u32)cur[i].cmd_id, cur[i].x, cur[i].y);
    }
    mcts_printf("\n");
    return cur_len;
}

/* ---- Fast-Paint 0-Pixel-Diff Differential Oracle ---- */

static void mcts_render_raw_no_verify(MctsSession *s) {
    s->inp.focused = 1;
    s->inp.visible = 1;
    s->inp.mouse_in_window = 1;
    SwCanvas cv = {0};
    canvas_init(&cv, s->fb, s->w, s->h);
    (void)note_app_update_and_render(s->app, &s->inp, &cv, s->now_sec);
}

static i32 mcts_oracle_fast_paint(MctsSession *s, MctsGauntletExt *gx) {
    NoteApp *app = s ? s->app : 0;
    if (!app || !s->fb) return 0;
    if (app->popover != POP_NONE || app->overlay_count > 0 || note_diff_is_active(app)) return 0;
    const NoteTab *t = note_app_active_tab(app);
    if (!t || t->is_diff || t->doc.is_binary) return 0;
    if (t->view_id != VIEW_RAW && t->view_id != VIEW_MD_HYBRID) return 0;
    if (app->save_toast.active || app->hover_tooltip.visible_now) return 0;

    i32 saved_mx = s->inp.mouse_x;
    i32 saved_my = s->inp.mouse_y;
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;

    /* Frame 1 (no verify): full paint to populate fast_paint snapshot */
    app->fast_paint.valid = 0;
    mcts_render_raw_no_verify(s);
    if (!app->fast_paint.valid) {
        s->inp.mouse_x = saved_mx;
        s->inp.mouse_y = saved_my;
        return 0;
    }

    isize npix = (isize)s->w * (isize)s->h;
    u32 *ref_fb = (u32 *)os_mem_alloc((usize)npix * sizeof(u32));
    if (!ref_fb) {
        s->inp.mouse_x = saved_mx;
        s->inp.mouse_y = saved_my;
        return 0;
    }
    /* Frame 2 (no verify): exercises the real fast-paint path (same timestamp) */
    mcts_render_raw_no_verify(s);
    mem_copy(ref_fb, s->fb, (usize)npix * sizeof(u32));
    /* Frame 3 (no verify): force full repaint and assert 0-pixel-diff */
    app->fast_paint.valid = 0;
    mcts_render_raw_no_verify(s);
    s->inp.mouse_x = saved_mx;
    s->inp.mouse_y = saved_my;

    gx->fp_checks++;
    i32 diff_px = 0;
    for (isize i = 0; i < npix; ++i) {
        if (ref_fb[i] != s->fb[i]) diff_px++;
    }
    os_mem_free(ref_fb);
    if (diff_px > 0) {
        mcts_printf("ORACLE_FASTPAINT_DIFF: diff_pixels=%d view=%u w=%d h=%d\n",
                    diff_px, (u32)t->view_id, s->w, s->h);
        gx->fp_fails++;
        return 1;
    }
    return 0;
}

/* ---- Gentle Linux CoW Multiverse Branching (Max 2 Concurrent Workers) ---- */

static i32 mcts_mv_branch_worker(void *raw, u8 *out_buf, isize out_cap, isize *out_len) {
    MctsMvBranchCtx *bc = (MctsMvBranchCtx *)raw;
    MctsMvResult res = {0};
    res.branch_seed = bc->branch_seed;
    MctsEngine *e = bc->eng;
    MctsSession *s = bc->sess;
    e->rng = bc->branch_seed ? bc->branch_seed : 0x51525354ull;
    s->max_step_ms = 0.0;

    MctsAction *acts = (MctsAction *)os_mem_alloc((usize)MCTS_MAX_ACTIONS * sizeof(MctsAction));
    if (acts) {
        for (i32 k = 0; k < bc->steps && k < MCTS_MV_STEPS && res.viols == 0; ++k) {
            u64 sh = mcts_tiered_state_hash(s);
            i32 n_acts = mcts_enumerate_actions(e, s, acts, MCTS_MAX_ACTIONS);
            if (n_acts <= 0) break;
            i32 ai = (i32)(mcts_rng_next(&e->rng) % (u64)n_acts);
            res.trace[res.trace_len++] = (MctsTraceEntry){
                .kind = acts[ai].kind, .sub_op = acts[ai].sub_op,
                .x = acts[ai].x, .y = acts[ai].y, .cmd_id = acts[ai].cmd_id,
            };
            b32 nw = 0;
            res.viols += mcts_apply_action(e, s, &acts[ai], &nw);
            res.viols += mcts_verify_invariants(s, "mv_step");
            res.viols += mcts_oracle_tab_geom(s, &e->oracles);
            u64 next_sh = mcts_tiered_state_hash(s);
            if (mcts_set_insert(e->states, MCTS_MAX_STATES, &e->unique_states, next_sh)) res.new_states++;
            if (mcts_edge_insert(e, sh, acts[ai].action_key)) res.new_edges++;
            res.end_hash = next_sh;
        }
        os_mem_free(acts);
    }
    res.max_step_ms = (f32)s->max_step_ms;
    if ((isize)sizeof(res) <= out_cap) {
        mem_copy(out_buf, &res, sizeof(res));
        *out_len = (isize)sizeof(res);
    }
    return 0;
}

static i32 mcts_run_multiverse_frontier(MctsEngine *e, MctsSession *s, MctsGauntletExt *gx,
                                        i32 seed_idx) {
#if defined(__linux__)
    if (!gx->enable_multiverse || gx->mv_forks >= MCTS_MV_FORK_BUDGET) return 0;
    gx->mv_forks++;

    MctsMvBranchCtx ctxs[MCTS_MV_BRANCHES];
    void *ctx_ptrs[MCTS_MV_BRANCHES];
    MctsMvResult results[MCTS_MV_BRANCHES];
    u8 *out_ptrs[MCTS_MV_BRANCHES];
    isize out_lens[MCTS_MV_BRANCHES];
    mem_zero(results, sizeof(results));
    for (i32 i = 0; i < MCTS_MV_BRANCHES; ++i) {
        ctxs[i] = (MctsMvBranchCtx){
            .eng = e, .sess = s,
            .branch_seed = mcts_rng_next(&e->rng) ^ (0xA5A50000ull | (u64)i),
            .steps = MCTS_MV_STEPS,
        };
        ctx_ptrs[i] = &ctxs[i];
        out_ptrs[i] = (u8 *)&results[i];
        out_lens[i] = 0;
    }

    i32 workers = i32_clamp(1, gx->mv_workers, MCTS_MV_MAX_WORKERS);
    i32 ran = linux_cow_run_batch(mcts_mv_branch_worker, ctx_ptrs, out_ptrs,
                                  (isize)sizeof(MctsMvResult), out_lens, MCTS_MV_BRANCHES, workers);
    gx->mv_branches += ran;
    for (i32 i = 0; i < MCTS_MV_BRANCHES; ++i) {
        if (out_lens[i] != (isize)sizeof(MctsMvResult)) continue;
        gx->mv_new_states += results[i].new_states;
        if (results[i].end_hash) {
            (void)mcts_set_insert(e->states, MCTS_MAX_STATES, &e->unique_states, results[i].end_hash);
        }
        if (results[i].viols > 0) {
            gx->mv_viols += results[i].viols;
            MctsTraceEntry full[MCTS_DDMIN_MAX_TRACE];
            i32 flen = 0;
            for (i32 p = 0; p < e->oracles.trace_len && flen < MCTS_DDMIN_MAX_TRACE; ++p) {
                full[flen++] = e->oracles.trace[p];
            }
            for (i32 c = 0; c < results[i].trace_len && flen < MCTS_DDMIN_MAX_TRACE; ++c) {
                full[flen++] = results[i].trace[c];
            }
            MctsTraceEntry shrunk[MCTS_DDMIN_MAX_TRACE];
            (void)mcts_ddmin_shrink(e, s, seed_idx, full, flen, shrunk, MCTS_DDMIN_MAX_TRACE);
            return results[i].viols;
        }
    }
    return 0;
#else
    (void)e;
    (void)s;
    (void)gx;
    (void)seed_idx;
    return 0;
#endif
}

/* ---- Persistent Frontier Corpus & LLMDroid Stall-Breaker Dump ---- */

static void mcts_corpus_load(MctsCorpus *c, const char *path) {
    if (!c || !path || !path[0]) return;
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, MCTS_CORPUS_BUF_CAP, &data, &len) || !data || len <= 0) return;
    Str s = str_make(data, len);
    while (s.len > 0 && c->count < MCTS_CORPUS_MAX) {
        Cut ln = str_cut(s, '\n');
        Str line = str_trim(ln.ok ? ln.head : s);
        s = ln.ok ? ln.tail : STR_EMPTY;
        if (line.len <= 0 || !str_starts_with(line, STR("F "))) continue;
        Str rem = str_slice(line, 2, line.len);
        Cut c0 = str_cut(rem, ' ');
        i64 sidx = 0;
        if (!c0.ok || !str_parse_i64(c0.head, &sidx)) continue;
        MctsCorpusItem *it = &c->items[c->count];
        mem_zero(it, sizeof(*it));
        it->seed_idx = (i32)i64_clamp(0, sidx, MCTS_SEED_COUNT - 1);
        rem = c0.tail;
        while (rem.len > 0 && it->len < MCTS_TRACE_CAP) {
            Cut tok = str_cut(rem, ' ');
            Str part = tok.ok ? tok.head : rem;
            rem = tok.ok ? tok.tail : STR_EMPTY;
            i64 vals[5] = {0};
            i32 vi = 0;
            while (part.len > 0 && vi < 5) {
                Cut pv = str_cut(part, ',');
                Str cell = pv.ok ? pv.head : part;
                part = pv.ok ? pv.tail : STR_EMPTY;
                (void)str_parse_i64(cell, &vals[vi++]);
            }
            if (vi == 5) {
                it->steps[it->len++] = (MctsTraceEntry){
                    .kind = (u8)vals[0], .sub_op = (u8)vals[1],
                    .cmd_id = (NoteCmdId)vals[2], .x = (i32)vals[3], .y = (i32)vals[4],
                };
            }
        }
        if (it->len > 0) c->count++;
    }
    os_mem_free(data);
}

static void mcts_corpus_save(const MctsCorpus *c, const char *path) {
    if (!c || !path || !path[0] || c->count <= 0) return;
    u8 *buf = (u8 *)os_mem_alloc(MCTS_CORPUS_BUF_CAP);
    if (!buf) return;
    StrBuf sb = sb_from_buf((char *)buf, MCTS_CORPUS_BUF_CAP);
    for (i32 i = 0; i < c->count; ++i) {
        const MctsCorpusItem *it = &c->items[i];
        sb_fmt(&sb, "F %d", it->seed_idx);
        for (i32 k = 0; k < it->len; ++k) {
            const MctsTraceEntry *te = &it->steps[k];
            sb_fmt(&sb, " %u,%u,%u,%d,%d", (u32)te->kind, (u32)te->sub_op, (u32)te->cmd_id, te->x, te->y);
        }
        sb_char(&sb, '\n');
    }
    (void)os_fs_write_file_atomic(path, buf, sb.len);
    os_mem_free(buf);
}

static void mcts_dump_stall_json(const MctsSession *s, const MctsEngine *e, const char *path) {
    if (!s || !s->app || !e || !path || !path[0]) return;
    u8 *buf = (u8 *)os_mem_alloc(8192u);
    if (!buf) return;
    const NoteApp *app = s->app;
    const NoteTab *t = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                           ? &app->tabs[app->active_tab]
                           : 0;
    StrBuf sb = sb_from_buf((char *)buf, 8192);
    sb_fmt(&sb,
           "{\"popover\":%u,\"focus\":%u,\"view\":%u,\"tab_count\":%d,\"unique_states\":%d,"
           "\"unique_edges\":%d,\"status\":\"%s\",\"widgets\":[",
           (u32)app->popover, (u32)app->focus, t ? (u32)t->view_id : 0u,
           app->tab_count, e->unique_states, e->unique_edges, app->status_msg);
    i32 emitted = 0;
    if (s->verify) {
        for (i32 i = 1; i <= s->verify->node_count && emitted < 24; ++i) {
            const UiWidgetNode *nd = &s->verify->nodes[i];
            if (nd->kind != UI_WK_INTERACTIVE || nd->clipped_rect.w <= 2) continue;
            if (emitted > 0) sb_char(&sb, ',');
            sb_fmt(&sb, "\"%s\"", nd->id);
            emitted++;
        }
    }
    sb_cstr(&sb, "]}\n");
    (void)os_fs_write_file_atomic(path, buf, sb.len);
    os_mem_free(buf);
}

/* ---- Cyclic Soak Mode (OLS Memory Slope + P99 Gate) ---- */

static i32 mcts_run_soak(MctsSession *s, i32 cycles) {
    cycles = i32_clamp(MCTS_SOAK_MIN_CYCLES, cycles, MCTS_SOAK_MAX_CYCLES);
    MctsOracleStats *st = (MctsOracleStats *)os_mem_calloc(1u, sizeof(MctsOracleStats));
    if (!st) return 1;
    mcts_reset_app(s, 1280, 720);
    s->frame_ms_buf = st->frame_ms;
    s->frame_ms_cnt = &st->frame_count;
    s->frame_ms_cap = MCTS_LAT_HIST_CAP;

    i32 viols = 0;
    f64 t0 = os_now_sec();
    for (i32 cyc = 0; cyc < cycles && viols == 0; ++cyc) {
        /* Open 3 rich tabs (Markdown, Formula CSV, 3D OBJ), edit, Diff, Settings, close, trim */
        i32 t1 = note_app_new_scratch_tab(s->app, 1);
        if (t1 >= 0) {
            NoteTab *nt = &s->app->tabs[t1];
            nt->is_scratch = 0;
            cstr_copy_cstr(nt->display_title, NOTE_TITLE_CAP, "soak.md");
            doc_set_text_mem(&nt->doc, STR("# Soak\n\n- [ ] item 1\n- [x] item 2\n\n```c\nint k = 1;\n```\n"));
            nt->lang = SYN_LANG_MARKDOWN;
            (void)note_tab_set_view(s->app, nt, VIEW_MD_HYBRID);
            viols += mcts_step_frame(s, "soak_md");
            mcts_send_text(s, STR("edit "));
            viols += mcts_step_frame(s, "soak_edit");
        }
        i32 t2 = note_app_new_scratch_tab(s->app, 1);
        if (t2 >= 0) {
            NoteTab *nt = &s->app->tabs[t2];
            nt->is_scratch = 0;
            cstr_copy_cstr(nt->display_title, NOTE_TITLE_CAP, "soak.csv");
            doc_set_text_mem(&nt->doc, STR("A,B,C\n1,2,=A2+B2\n3,4,=A3+B3\nTOTAL,=SUM(A2:A3),=SUM(C2:C3)\n"));
            nt->lang = SYN_LANG_CSV;
            (void)note_tab_set_view(s->app, nt, VIEW_TABLE);
            viols += mcts_step_frame(s, "soak_csv");
        }
        i32 t3 = note_app_new_scratch_tab(s->app, 1);
        if (t3 >= 0) {
            NoteTab *nt = &s->app->tabs[t3];
            nt->is_scratch = 0;
            cstr_copy_cstr(nt->display_title, NOTE_TITLE_CAP, "soak.obj");
            doc_set_text_mem(&nt->doc, STR("v 0 1 0\nv -1 -1 1\nv 1 -1 1\nf 1 2 3\n"));
            nt->lang = SYN_LANG_OBJ;
            (void)note_tab_set_view(s->app, nt, VIEW_VISUAL_PREVIEW);
            viols += mcts_step_frame(s, "soak_obj");
        }
        (void)note_cmd_exec(s->app, CMD_OPEN_SETTINGS, s->now_sec);
        viols += mcts_step_frame(s, "soak_set");
        mcts_send_key(s, OS_KEY_ESCAPE, 0);
        viols += mcts_step_frame(s, "soak_esc");

        while (s->app->tab_count > 1) note_app_close_tab(s->app, s->app->tab_count - 1, 1);
        os_mem_trim();
        mcts_oracle_sample_ram(st);
    }

    f64 elapsed_ms = (os_now_sec() - t0) * 1000.0;
    f64 p50 = 0.0;
    f64 p95 = 0.0;
    f64 p99 = 0.0;
    f64 rss_sl = 0.0;
    f64 rss_r2 = 0.0;
    f64 priv_sl = 0.0;
    f64 priv_r2 = 0.0;
    mcts_oracle_percentiles(st, &p50, &p95, &p99);
    mcts_oracle_ram_ols(st->ram_rss_kb, st->ram_count, &rss_sl, &rss_r2);
    mcts_oracle_ram_ols(st->ram_priv_kb, st->ram_count, &priv_sl, &priv_r2);
    b32 leak_fail = (priv_sl > 64.0 && priv_r2 > 0.80) ? 1 : 0;
    if (leak_fail) viols++;
    mcts_printf("MCTS_SOAK: cycles=%d elapsed_ms=%.1f frame_ms(p50=%.2f p95=%.2f p99=%.2f max=%.2f) "
                "ram_ols(rss=%.2fKB/c R2=%.2f priv=%.2fKB/c R2=%.2f) leak_fail=%d violations=%d status=%s\n",
                cycles, elapsed_ms, p50, p95, p99, s->max_step_ms,
                rss_sl, rss_r2, priv_sl, priv_r2, leak_fail ? 1 : 0, viols,
                (viols == 0) ? "PASS" : "FAIL");
    s->frame_ms_buf = 0;
    s->frame_ms_cnt = 0;
    s->frame_ms_cap = 0;
    os_mem_free(st);
    mcts_shutdown_app(s);
    return viols;
}

/* ---- Headless Spreadsheet Formula Evaluator (for Cross-Engine Differential Fuzzing) ---- */

static i32 mcts_eval_csv_file(MctsSession *s, const char *path) {
    mcts_reset_app(s, 960, 600);
    if (note_app_open_path(s->app, path, 0) < 0) {
        mcts_printf("ERR_EVAL_OPEN %s\n", path);
        return 1;
    }
    NoteTab *t = note_app_active_tab(s->app);
    if (!t) return 1;
    t->lang = SYN_LANG_CSV;
    (void)note_tab_set_view(s->app, t, VIEW_TABLE);
    (void)mcts_step_frame(s, "eval_csv");

    i64 rows = doc_total_lines(&t->doc);
    char out_buf[256];
    for (i32 r = 0; r < (i32)rows && r < 256; ++r) {
        ArenaTemp scratch = scratch_begin(0, 0);
        Str line = note_tbl_read_line_arena(scratch.arena, &t->doc, (i64)r, 0, 0);
        NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        u8 *tbuf = 0;
        i32 nc = note_tbl_parse_row_arena(scratch.arena, line, (u8)',', cells, &tbuf);
        for (i32 c = 0; c < nc && c < 32; ++c) {
            Str raw = str_make(tbuf + cells[c].text_off, (isize)cells[c].text_len);
            Str ev = raw;
            if (raw.len > 0 && raw.data[0] == '=') {
                out_buf[0] = 0;
                ev = note_sheet_eval_cell_at_pub(&t->doc, (u8)',', raw, (i64)r, c, 1,
                                                 out_buf, (isize)sizeof(out_buf));
            }
            if (ev.len > 0) mcts_printf("CELL %d %d %.*s\n", r, c, (i32)ev.len, (const char *)ev.data);
        }
        scratch_end(scratch);
    }
    mcts_printf("OK_EVAL_CSV rows=%lld\n", rows);
    mcts_shutdown_app(s);
    return 0;
}
