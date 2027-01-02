#pragma once

/*
 * app/note_mem_prof.h — Live & Headless Runtime RAM Attribution Profiler (Pure C11).
 * Measures OS RSS / Private / Shared / Peak RSS plus exact per-subsystem heap & arena
 * footprint across Core, Documents, Undo, Fonts, Spreadsheets, and Rich Views.
 * Included at the end of app/note_views.c. Zero libc, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NMEM_FONT_STAT_CAP = 64,
    NMEM_SQLITE_EST_KB = 256,
};

static inline u64 nmem_arr_bytes(const void *ptr, i64 count, usize elem_size) {
    return (ptr && count > 0) ? ((u64)count * (u64)elem_size) : 0u;
}

static u64 nmem_arena_bytes(const Arena *a) {
    if (!a) return 0;
    isize used = arena_used(a);
    return (used > 0) ? (u64)used : 0;
}

static u64 nmem_diff_view_bytes(const NoteDiffView *dv) {
    if (!dv) return 0;
    u64 b = (u64)sizeof(NoteDiffView);
    const NoteDiffSide *sides[2] = { &dv->left, &dv->right };
    for (i32 si = 0; si < 2; ++si) {
        const NoteDiffSide *s = sides[si];
        b += nmem_arr_bytes(s->buf, s->len, 1);
        b += nmem_arr_bytes(s->line_offs, (s->line_count > 0) ? (s->line_count + 1) : 0, sizeof(i32));
        b += nmem_arr_bytes(s->line_lens, s->line_count, sizeof(i32));
        b += nmem_arr_bytes(s->line_hashes, s->line_count, sizeof(u64));
    }
    b += nmem_arr_bytes(dv->rows, dv->row_cap, sizeof(NoteDiffRow));
    b += nmem_arr_bytes(dv->hunks, dv->hunk_cap, sizeof(NoteDiffHunk));
    b += nmem_arr_bytes(dv->vis, dv->vis_cap, sizeof(NoteDiffVisRow));
    b += nmem_arr_bytes(dv->fold_expanded, dv->fold_count, 1);
    return b;
}

static u64 nmem_json_bytes(const NoteJsonTree *jt) {
    if (!jt) return 0;
    return (u64)sizeof(NoteJsonTree) +
           nmem_arr_bytes(jt->src, jt->src_len, 1) +
           nmem_arr_bytes(jt->nodes, jt->node_cap, sizeof(NoteJsonNode)) +
           nmem_arr_bytes(jt->vis_rows, jt->vis_cap, sizeof(*jt->vis_rows));
}

static u64 nmem_sheet_styles_bytes(const NoteSheetStyles *ss) {
    if (!ss) return 0;
    return (u64)sizeof(NoteSheetStyles) +
           nmem_arr_bytes(ss->palette, ss->palette_cap, sizeof(NoteCellStyle)) +
           nmem_arr_bytes(ss->cells, ss->cell_cap, sizeof(NoteCellStyleSlot)) +
           nmem_arr_bytes(ss->rows, ss->row_cap, sizeof(NoteRowStyleSlot));
}

static u64 nmem_table_bytes(const NoteTab *t) {
    u64 b = 0;
    if (t->table) {
        const NoteTableState *ts = t->table;
        b += (u64)sizeof(NoteTableState);
        if (ts->local_styles) b += nmem_sheet_styles_bytes((const NoteSheetStyles *)ts->local_styles);
    }
    if (t->sheets) {
        const NoteSheetBook *sb = t->sheets;
        b += (u64)sizeof(NoteSheetBook);
        for (i32 si = 0; sb->sheets && si < sb->count && si < NOTE_SHEET_MAX_COUNT; ++si) {
            b += nmem_arr_bytes(sb->sheets[si].csv_bytes, sb->sheets[si].csv_len, 1);
            if (sb->sheets[si].styles) {
                b += nmem_sheet_styles_bytes((const NoteSheetStyles *)sb->sheets[si].styles);
            }
        }
    }
    return b;
}

static u64 nmem_doc_bytes(const NoteDoc *d, u64 *io_orig_heap, u64 *io_orig_mmap, u64 *io_undo) {
    if (!d) return 0;
    if (d->orig_map.data && d->orig_map.size > 0) {
        if (d->orig_map.mapped) *io_orig_mmap += (u64)d->orig_map.size;
        else *io_orig_heap += (u64)d->orig_map.size;
    }
    if (d->undo) *io_undo += note_undo_ram_bytes(d->undo);
    return nmem_arr_bytes(d->add_buf, d->add_cap, 1) +
           nmem_arr_bytes(d->pieces, d->piece_cap, sizeof(NotePiece));
}

static u64 nmem_console_bytes(const NoteConsoleMgr *mgr, u64 *io_orig_heap,
                              u64 *io_orig_mmap, u64 *io_undo) {
    if (!mgr) return 0;
    u64 b = (u64)sizeof(NoteConsoleMgr);
    for (i32 ci = 1; ci <= NCON_MAX_CHANS; ++ci) {
        const NoteConsoleChan *ch = mgr->chans[ci];
        if (!ch) continue;
        b += (u64)sizeof(NoteConsoleChan);
        b += nmem_doc_bytes(&ch->doc, io_orig_heap, io_orig_mmap, io_undo);
        b += nmem_arr_bytes(ch->spans, ch->span_cap, sizeof(NoteAnsiSpan));
        b += nmem_arr_bytes(ch->styles, ch->style_cap, sizeof(NoteAnsiStyle));
        b += nmem_arr_bytes(ch->wrap_prefix, ch->wrap_cap, sizeof(i32));
        for (i32 si = 0; si < NCON_SNAP_CAP; ++si) {
            if (ch->snaps[si].valid) {
                b += nmem_arr_bytes(ch->snaps[si].spans, ch->snaps[si].count, sizeof(NoteAnsiSpan));
            }
        }
    }
    return b;
}

void note_mem_snapshot(const NoteApp *app, NoteMemSnapshot *out) {
    if (!out) return;
    mem_zero(out, sizeof(*out));

    OS_MemInfo mi = {0};
    if (os_mem_info(&mi)) {
        out->os_rss_bytes = mi.rss_bytes;
        out->os_private_bytes = mi.private_bytes;
        out->os_shared_bytes = mi.shared_bytes;
        out->os_peak_rss_bytes = (mi.peak_rss_bytes > mi.rss_bytes) ? mi.peak_rss_bytes : mi.rss_bytes;
        out->os_has_split = mi.has_split;
    } else {
        f64 mb = os_rss_mb();
        if (mb > 0.0) out->os_rss_bytes = (u64)(mb * (f64)MB(1));
    }

    out->fb_bytes = os_window_fb_bytes(0, 0, 0);

    OS_FontAtlasStat fstats[NMEM_FONT_STAT_CAP];
    isize fn = os_font_atlas_stats(fstats, NMEM_FONT_STAT_CAP);
    out->font_atlas_buckets = (i32)fn;
    for (isize i = 0; i < fn; ++i) {
        out->font_atlas_bytes += fstats[i].bytes_cap;
        out->font_atlas_used_bytes += fstats[i].bytes_used;
    }

    if (!app) return;

    u64 core = (u64)sizeof(NoteApp);
    core += nmem_arena_bytes(&app->perm);
    core += nmem_arena_bytes(&app->frame);
    if (!app->perm.cur) {
        core += nmem_arr_bytes(app->tabs, NOTE_MAX_TABS, sizeof(NoteTab));
        core += nmem_arr_bytes(app->recent_meta, NOTE_MAX_RECENT, sizeof(NoteRecentMeta));
        core += nmem_arr_bytes(app->file_prefs, NOTE_MAX_FILE_PREFS, sizeof(NoteFilePref));
        core += nmem_arr_bytes(app->overlays, NOTE_MAX_OVERLAYS, sizeof(NoteOverlay));
    }
    if (app->viewstate_cache) core += (u64)sizeof(NoteViewStateCache);
    if (app->dir_browser) core += (u64)sizeof(NoteDirBrowser);

    u64 views = 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (v3) {
        core += (u64)sizeof(NoteAppV3State);
        if (v3->spell) {
            const NoteSpellState *sp = (const NoteSpellState *)v3->spell;
            core += (u64)sizeof(NoteSpellState);
            core += nmem_arr_bytes(sp->slots, sp->slot_cap, sizeof(u64));
            core += nmem_arr_bytes(sp->dict_raw, sp->dict_raw_len, 1);
        }
        if (v3->proj_search) {
            const NoteProjSearch *ps = (const NoteProjSearch *)v3->proj_search;
            views += (u64)sizeof(NoteProjSearch);
            views += nmem_arr_bytes(ps->hits, ps->hit_cap, sizeof(NoteProjHit));
            views += nmem_arr_bytes(ps->files, ps->file_cap, sizeof(NoteProjFile));
        }
        if (v3->console) {
            views += nmem_console_bytes((const NoteConsoleMgr *)v3->console,
                                        &out->doc_orig_heap_bytes,
                                        &out->doc_orig_mmap_bytes, &out->undo_bytes);
        }
    }
    views += note_unity_ram_bytes(app);
    out->tab_count = app->tab_count;
    for (i32 i = 0; app->tabs && i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (t->diff_view) views += nmem_diff_view_bytes((const NoteDiffView *)t->diff_view);
        out->total_doc_bytes += t->doc.total_bytes;
        out->doc_edit_bytes += nmem_doc_bytes(&t->doc, &out->doc_orig_heap_bytes,
                                              &out->doc_orig_mmap_bytes, &out->undo_bytes);
        if (t->nav_hist) out->doc_edit_bytes += (u64)sizeof(NoteTabHistory);
        if (t->bookmarks) out->doc_edit_bytes += (u64)sizeof(NoteBookmarkSet);
        if (t->v3_ext) {
            const NoteTabV3Ext *ext = (const NoteTabV3Ext *)t->v3_ext;
            out->doc_edit_bytes += (u64)sizeof(NoteTabV3Ext) +
                                   nmem_arr_bytes(ext->fold.regions, ext->fold.cap, sizeof(NoteFoldRegion));
        }
        if (t->assets) {
            out->doc_edit_bytes += (u64)sizeof(NoteAssetStore) + (u64)t->assets->total_bytes;
        }
        out->table_bytes += nmem_table_bytes(t);
        if (t->json_tree) views += nmem_json_bytes((const NoteJsonTree *)t->json_tree);
        views += note_vis_and_bin_ram_bytes(t);
        if (t->sqlite_view) views += (u64)KB(NMEM_SQLITE_EST_KB);
    }

    out->table_bytes += nmem_arr_bytes(g_nsh_memo.slots, NSH_MEMO_SLOTS, sizeof(NshMemoSlot));
    if (g_nsh_hdr_cache) out->table_bytes += (u64)sizeof(NshHdrCache);

    out->core_bytes = core;
    out->views_bytes = views;
    out->accounted_bytes = out->font_atlas_bytes + out->core_bytes +
                           out->doc_orig_heap_bytes + out->doc_edit_bytes +
                           out->undo_bytes + out->table_bytes + out->views_bytes;
    u64 base_rss = out->os_has_split ? out->os_private_bytes : out->os_rss_bytes;
    out->unaccounted_bytes = (base_rss > out->accounted_bytes) ? (base_rss - out->accounted_bytes) : 0;
}

void note_mem_trim_caches(NoteApp *app) {
    if (app) {
        arena_reset(&app->frame);
        NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
        if (v3 && v3->spell) {
            b32 need_spell = 0;
            if (app->spell_check && app->tabs) {
                for (i32 i = 0; i < app->tab_count; ++i) {
                    if (nsp_is_prose_tab(&app->tabs[i]) && app->tabs[i].doc.total_bytes > 0) {
                        need_spell = 1;
                        break;
                    }
                }
            }
            if (!need_spell) note_spell_free(v3);
        }
        if (!app->show_dir_browser && app->dir_browser) {
            note_dir_browser_free(app);
        }
        note_proj_search_trim_ram(app);
        if (!app->no_config && app->cache_dir[0] && app->viewstate_cache) {
            (void)note_viewstate_save_disk(app);
            os_mem_free(app->viewstate_cache);
            app->viewstate_cache = 0;
        }
    }
    scratch_trim_idle();
    os_mem_trim();
}

void note_mem_format_kv(const NoteMemSnapshot *s, StrBuf *out) {
    if (!s || !out) return;
    sb_fmt(out,
           "rss_bytes=%llu\nprivate_bytes=%llu\nshared_bytes=%llu\npeak_rss_bytes=%llu\n"
           "fb_bytes=%llu\nfont_bytes=%llu\nfont_used_bytes=%llu\nfont_buckets=%d\n"
           "core_bytes=%llu\ndoc_orig_heap_bytes=%llu\ndoc_orig_mmap_bytes=%llu\n"
           "doc_edit_bytes=%llu\nundo_bytes=%llu\ntable_bytes=%llu\nviews_bytes=%llu\n"
           "accounted_bytes=%llu\nunaccounted_bytes=%llu\ntabs=%d\ntotal_doc_bytes=%lld\n",
           s->os_rss_bytes, s->os_private_bytes, s->os_shared_bytes, s->os_peak_rss_bytes,
           s->fb_bytes, s->font_atlas_bytes, s->font_atlas_used_bytes, s->font_atlas_buckets,
           s->core_bytes, s->doc_orig_heap_bytes, s->doc_orig_mmap_bytes,
           s->doc_edit_bytes, s->undo_bytes, s->table_bytes, s->views_bytes,
           s->accounted_bytes, s->unaccounted_bytes, s->tab_count, s->total_doc_bytes);
}
