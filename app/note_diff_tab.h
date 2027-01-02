#pragma once

/*
 * app/note_diff_tab.h — Per-Tab Diff Lifecycle, Entry Points, Live Sync & Hunk Merging (Pure C11).
 * Included exclusively by app/note_diff.c to keep every translation unit strictly < 1000 LOC.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    DIFF_TAB_SIDE_MAX = 32,
    DIFF_SHORT_CAP    = 40,
    DIFF_ELLIPSIS_LEN = 3,
};

static NoteDiffView *diff_view_alloc(void) {
    NoteDiffView *dv = (NoteDiffView *)os_mem_calloc(1, sizeof(NoteDiffView));
    if (!dv) return 0;
    dv->split_ratio = DIFF_DEFAULT_SPLIT_RATIO;
    dv->last_click_row = IDX_NONE;
    dv->last_click_side = IDX_NONE;
    dv->left.tab_idx = IDX_NONE;
    dv->right.tab_idx = IDX_NONE;
    return dv;
}

extern void note_diff_ux_forget(const NoteDiffView *dv);

static void diff_view_destroy(NoteDiffView *dv) {
    if (!dv) return;
    note_diff_ux_forget(dv);
    diff_side_clear(&dv->left);
    diff_side_clear(&dv->right);
    os_mem_free(dv->rows);
    os_mem_free(dv->hunks);
    os_mem_free(dv->vis);
    os_mem_free(dv->fold_expanded);
    os_mem_free(dv);
}

void note_tab_free_diff_view(NoteTab *tab) {
    if (!tab || !tab->diff_view) return;
    diff_view_destroy((NoteDiffView *)tab->diff_view);
    tab->diff_view = 0;
}

NoteDiffView *note_diff_ensure(NoteApp *app) {
    if (!app || !app->tabs || app->active_tab < 0 || app->active_tab >= app->tab_count) return 0;
    NoteTab *t = &app->tabs[app->active_tab];
    if (!t->is_diff) return 0;
    if (!t->diff_view) t->diff_view = diff_view_alloc();
    return (NoteDiffView *)t->diff_view;
}

void note_diff_free(NoteApp *app) {
    if (!app || !app->tabs) return;
    for (i32 i = 0; i < app->tab_count; ++i) {
        note_tab_free_diff_view(&app->tabs[i]);
    }
}

b32 note_diff_is_active(const NoteApp *app) {
    const NoteDiffView *dv = note_diff_get(app);
    return (dv && dv->active) ? 1 : 0;
}

static void diff_sync_status(NoteApp *app, const NoteDiffView *dv) {
    if (!app || !dv || !dv->active) return;
    if (dv->left.is_binary || dv->right.is_binary) {
        note_app_set_status(app, "Binary file detected (line diff unavailable)");
    } else if (dv->left.truncated || dv->right.truncated) {
        note_app_set_status_fmt(app, "Diff truncated to 16 MiB (+%d -%d, %d hunks)",
                                dv->stat_added, dv->stat_removed, dv->hunk_count);
    } else if (dv->hunk_count == 0) {
        note_app_set_status(app, "Files are identical");
    } else {
        note_app_set_status_fmt(app, "Diff: +%d -%d (%d hunks)",
                                dv->stat_added, dv->stat_removed, dv->hunk_count);
    }
    app->status_until_sec = 0.0;
}

void note_diff_close(NoteApp *app) {
    if (!app || !app->tabs || app->active_tab < 0 || app->active_tab >= app->tab_count) return;
    if (app->tabs[app->active_tab].is_diff) {
        note_app_close_tab(app, app->active_tab, 1);
        if (app->status_until_sec <= 0.0) app->status_msg[0] = 0;
    }
    app->fast_paint.valid = 0;
}

static void diff_short_title(const char *src, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    const char *s = (src && src[0]) ? src : "Untitled";
    isize len = cstr_len(s);
    isize lim = isize_min((isize)DIFF_TAB_SIDE_MAX, cap - 1);
    if (len <= lim) {
        cstr_copy_cstr(dst, cap, s);
        return;
    }
    isize keep = lim - (isize)DIFF_ELLIPSIS_LEN;
    if (keep < 1) keep = 1;
    while (keep > 1 && diff_is_cont((u8)s[keep])) keep--;
    while (keep > 1 && s[keep - 1] == ' ') keep--;
    cstr_copy(dst, keep + 1, str_make(s, keep));
    cstr_copy_cstr(dst + keep, cap - keep, "...");
}

static void diff_tab_format_title(NoteTab *dt, const NoteDiffView *dv) {
    if (!dt || !dv) return;
    b32 l_saved = (dv->left.kind == DIFF_SRC_SAVED && dv->right.kind == DIFF_SRC_TAB &&
                   dv->left.tab_uid != 0 && dv->left.tab_uid == dv->right.tab_uid) ? 1 : 0;
    b32 r_saved = (dv->right.kind == DIFF_SRC_SAVED && dv->left.kind == DIFF_SRC_TAB &&
                   dv->right.tab_uid != 0 && dv->right.tab_uid == dv->left.tab_uid) ? 1 : 0;
    if (l_saved || r_saved) {
        const char *base = l_saved ? dv->right.title : dv->left.title;
        char bshort[DIFF_SHORT_CAP];
        diff_short_title(base, bshort, (isize)sizeof(bshort));
        cstr_fmt(dt->display_title, (isize)sizeof(dt->display_title), "%s (Diff)", bshort);
        return;
    }
    char lshort[DIFF_SHORT_CAP];
    char rshort[DIFF_SHORT_CAP];
    diff_short_title(dv->left.title, lshort, (isize)sizeof(lshort));
    diff_short_title(dv->right.title, rshort, (isize)sizeof(rshort));
    cstr_fmt(dt->display_title, (isize)sizeof(dt->display_title), "%s \xE2\x86\x94 %s", lshort, rshort);
}

static b32 diff_side_same(const NoteDiffSide *a, const NoteDiffSide *b) {
    if (!a || !b || a->kind != b->kind) return 0;
    if (a->kind == DIFF_SRC_TAB) return (a->tab_uid != 0 && a->tab_uid == b->tab_uid) ? 1 : 0;
    if (a->kind == DIFF_SRC_SAVED || a->kind == DIFF_SRC_FILE) {
        return (a->path[0] && cstr_eq(a->path, b->path)) ? 1 : 0;
    }
    return (a->kind == DIFF_SRC_CLIPBOARD) ? 1 : 0;
}

static i32 diff_find_matching_tab(const NoteApp *app, const NoteDiffView *cand) {
    if (!app || !app->tabs || !cand) return IDX_NONE;
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (!app->tabs[i].is_diff || !app->tabs[i].diff_view) continue;
        const NoteDiffView *dv = (const NoteDiffView *)app->tabs[i].diff_view;
        if (diff_side_same(&dv->left, &cand->left) && diff_side_same(&dv->right, &cand->right)) {
            return i;
        }
    }
    return IDX_NONE;
}

i32 note_diff_resolve_base_tab(const NoteApp *app, i32 tab_idx, i32 pick_side) {
    if (!app || !app->tabs) return IDX_NONE;
    if (tab_idx >= 0 && tab_idx < app->tab_count && !app->tabs[tab_idx].is_diff) return tab_idx;
    const NoteDiffView *dv = note_diff_get(app);
    if (dv && dv->active) {
        if (pick_side == 0 || pick_side == 1) {
            const NoteDiffSide *other = (pick_side == 0) ? &dv->right : &dv->left;
            if (other->kind == DIFF_SRC_TAB) {
                i32 oi = note_app_find_tab_by_uid(app, other->tab_uid);
                if (oi >= 0 && oi < app->tab_count && !app->tabs[oi].is_diff) return oi;
            }
        }
        if (dv->left.kind == DIFF_SRC_TAB) {
            i32 li = note_app_find_tab_by_uid(app, dv->left.tab_uid);
            if (li >= 0 && li < app->tab_count && !app->tabs[li].is_diff) return li;
        }
        if (dv->right.kind == DIFF_SRC_TAB) {
            i32 ri = note_app_find_tab_by_uid(app, dv->right.tab_uid);
            if (ri >= 0 && ri < app->tab_count && !app->tabs[ri].is_diff) return ri;
        }
    }
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (!app->tabs[i].is_diff) return i;
    }
    return IDX_NONE;
}

static b32 diff_commit_view(NoteApp *app, NoteDiffView *cand) {
    if (!app || !app->tabs || !cand) {
        diff_view_destroy(cand);
        return 0;
    }
    i32 idx = diff_find_matching_tab(app, cand);
    b32 created_slot = 0;
    if (idx < 0) {
        if (app->tab_count < NOTE_MAX_TABS) {
            idx = app->tab_count;
            created_slot = 1;
        } else if (app->active_tab >= 0 && app->active_tab < app->tab_count &&
                   app->tabs[app->active_tab].is_diff) {
            idx = app->active_tab;
        } else {
            diff_view_destroy(cand);
            note_app_set_status(app, "Maximum tab limit reached");
            return 0;
        }
    }
    if (!created_slot && app->tabs[idx].diff_view) {
        const NoteDiffView *prev = (const NoteDiffView *)app->tabs[idx].diff_view;
        cand->unified = prev->unified;
        cand->ignore_ws = prev->ignore_ws;
        cand->changes_only = prev->changes_only;
        cand->split_ratio = prev->split_ratio;
    }
    cand->scroll_row = 0;
    cand->scroll_x = 0;
    cand->cur_hunk = diff_hunk_h_from_idx0(0);
    cand->scroll_px_off = 0.0f;
    cand->scroll_rem_px = 0.0f;
    cand->scroll_vel_px = 0.0f;
    if (!note_diff_compute_buffers(cand)) {
        diff_view_destroy(cand);
        return 0;
    }
    NoteTab *dt = &app->tabs[idx];
    if (created_slot) {
        app->tab_count++;
        mem_zero(dt, sizeof(*dt));
        dt->tab_uid = ++app->next_tab_uid;
        dt->is_diff = 1;
        dt->preferred_x_px = IDX_NONE;
    } else {
        note_tab_free_diff_view(dt);
    }
    cand->active = 1;
    dt->diff_view = cand;
    diff_tab_format_title(dt, cand);
    app->active_tab = idx;
    app->focus = FOCUS_EDITOR;
    app->find_open = 0;
    app->replace_open = 0;
    app->goto_open = 0;
    app->fast_paint.valid = 0;
    note_app_sync_window_title(app);
    diff_sync_status(app, cand);
    return 1;
}

b32 note_diff_open_tabs(NoteApp *app, i32 left_tab, i32 right_tab) {
    if (!app || !app->tabs) return 0;
    if (left_tab < 0 || left_tab >= app->tab_count || app->tabs[left_tab].is_diff) return 0;
    if (right_tab < 0 || right_tab >= app->tab_count || app->tabs[right_tab].is_diff) return 0;
    NoteDiffView *cand = diff_view_alloc();
    if (!cand || !diff_side_load_tab(app, &cand->left, left_tab) ||
        !diff_side_load_tab(app, &cand->right, right_tab)) {
        diff_view_destroy(cand);
        return 0;
    }
    return diff_commit_view(app, cand);
}

b32 note_diff_open_saved(NoteApp *app, i32 tab_idx) {
    if (!app) return 0;
    i32 ti = note_diff_resolve_base_tab(app, tab_idx < 0 ? app->active_tab : tab_idx, IDX_NONE);
    if (ti < 0 || ti >= app->tab_count) return 0;
    if (!app->tabs[ti].path[0]) {
        note_app_set_status(app, "Tab has no saved file on disk");
        return 0;
    }
    NoteDiffView *cand = diff_view_alloc();
    if (!cand || !diff_side_load_saved(app, &cand->left, ti)) {
        diff_view_destroy(cand);
        note_app_set_status(app, "Could not read saved file from disk");
        return 0;
    }
    if (!diff_side_load_tab(app, &cand->right, ti)) {
        diff_view_destroy(cand);
        return 0;
    }
    return diff_commit_view(app, cand);
}

b32 note_diff_open_file(NoteApp *app, i32 tab_idx, const char *path, i32 side) {
    if (!app || !path || !path[0]) return 0;
    i32 s_idx = (side == 0) ? 0 : 1;
    i32 raw_ti = (tab_idx < 0) ? app->active_tab : tab_idx;
    const NoteDiffView *cur_dv = note_diff_get(app);
    b32 from_diff_tab = (cur_dv && cur_dv->active && raw_ti == app->active_tab &&
                         raw_ti >= 0 && raw_ti < app->tab_count && app->tabs[raw_ti].is_diff) ? 1 : 0;
    i32 base_ti = IDX_NONE;
    if (app->diff_pick_tab_uid != 0) {
        i32 pi = note_app_find_tab_by_uid(app, app->diff_pick_tab_uid);
        if (pi >= 0 && pi < app->tab_count && !app->tabs[pi].is_diff) base_ti = pi;
    }
    if (base_ti < 0) base_ti = note_diff_resolve_base_tab(app, raw_ti, s_idx);
    app->diff_pick_tab_uid = 0;

    NoteDiffView *cand = diff_view_alloc();
    if (!cand) return 0;
    NoteDiffSide *dst = (s_idx == 0) ? &cand->left : &cand->right;
    NoteDiffSide *other = (s_idx == 0) ? &cand->right : &cand->left;
    if (!diff_side_load_file(dst, path)) {
        diff_view_destroy(cand);
        note_app_set_status(app, "Could not open file for diff");
        return 0;
    }
    b32 other_ok = 0;
    if (from_diff_tab) {
        const NoteDiffSide *cur_other = (s_idx == 0) ? &cur_dv->right : &cur_dv->left;
        if (cur_other->kind == DIFF_SRC_FILE || cur_other->kind == DIFF_SRC_SAVED) {
            other_ok = diff_side_load_file(other, cur_other->path);
        } else if (cur_other->kind == DIFF_SRC_CLIPBOARD) {
            other_ok = diff_side_load_clipboard(other);
        }
    }
    if (!other_ok && base_ti >= 0) {
        other_ok = diff_side_load_tab(app, other, base_ti);
    }
    if (!other_ok) {
        diff_view_destroy(cand);
        return 0;
    }
    return diff_commit_view(app, cand);
}

b32 note_diff_open_files(NoteApp *app, const char *left_path, const char *right_path) {
    if (!app || !left_path || !left_path[0] || !right_path || !right_path[0]) return 0;
    i32 lt = note_app_open_path_ex(app, left_path, 0, 0);
    i32 rt = note_app_open_path_ex(app, right_path, 0, 0);
    if (lt >= 0 && rt >= 0 && !app->tabs[lt].is_diff && !app->tabs[rt].is_diff) {
        return note_diff_open_tabs(app, lt, rt);
    }
    NoteDiffView *cand = diff_view_alloc();
    if (!cand) return 0;
    b32 ok_l = (lt >= 0 && !app->tabs[lt].is_diff) ? diff_side_load_tab(app, &cand->left, lt)
                                                  : diff_side_load_file(&cand->left, left_path);
    b32 ok_r = (rt >= 0 && !app->tabs[rt].is_diff) ? diff_side_load_tab(app, &cand->right, rt)
                                                   : diff_side_load_file(&cand->right, right_path);
    if (!ok_l || !ok_r) {
        diff_view_destroy(cand);
        return 0;
    }
    return diff_commit_view(app, cand);
}

b32 note_diff_open_clipboard(NoteApp *app, i32 tab_idx) {
    if (!app) return 0;
    i32 ti = note_diff_resolve_base_tab(app, tab_idx < 0 ? app->active_tab : tab_idx, IDX_NONE);
    if (ti < 0 || ti >= app->tab_count) return 0;
    NoteDiffView *cand = diff_view_alloc();
    if (!cand || !diff_side_load_tab(app, &cand->left, ti) ||
        !diff_side_load_clipboard(&cand->right)) {
        diff_view_destroy(cand);
        return 0;
    }
    return diff_commit_view(app, cand);
}

void note_diff_sync_live(NoteApp *app) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active) return;
    NoteDiffSide *sides[2] = { &dv->left, &dv->right };
    b32 need = dv->dirty_recompute;
    b32 title_dirty = 0;
    for (i32 k = 0; k < 2; ++k) {
        NoteDiffSide *s = sides[k];
        if (s->kind != DIFF_SRC_TAB) continue;
        i32 ti = note_app_find_tab_by_uid(app, s->tab_uid);
        if (ti < 0 || ti >= app->tab_count || app->tabs[ti].is_diff) {
            s->kind = DIFF_SRC_FILE;
            s->tab_idx = IDX_NONE;
            s->tab_uid = 0;
            continue;
        }
        s->tab_idx = ti;
        const NoteTab *t = &app->tabs[ti];
        if (t->doc.edit_gen != s->tab_edit_gen) {
            diff_side_load_tab(app, s, ti);
            need = 1;
            title_dirty = 1;
        } else {
            const char *cur_t = t->display_title[0] ? t->display_title : "Untitled";
            if (!cstr_eq(s->title, cur_t)) {
                cstr_copy_cstr(s->title, (isize)sizeof(s->title), cur_t);
                title_dirty = 1;
            }
        }
    }
    if (title_dirty && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count &&
        app->tabs[app->active_tab].is_diff) {
        diff_tab_format_title(&app->tabs[app->active_tab], dv);
        note_app_sync_window_title(app);
    }
    if (need) {
        note_diff_compute_buffers(dv);
        diff_sync_status(app, dv);
        app->fast_paint.valid = 0;
    }
}

void note_diff_swap_sides(NoteApp *app) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active) return;
    NoteDiffSide tmp = dv->left;
    dv->left = dv->right;
    dv->right = tmp;
    note_diff_compute_buffers(dv);
    if (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count &&
        app->tabs[app->active_tab].is_diff) {
        diff_tab_format_title(&app->tabs[app->active_tab], dv);
        note_app_sync_window_title(app);
    }
    diff_sync_status(app, dv);
    app->fast_paint.valid = 0;
}

static b32 diff_opt_set(b32 *f, i32 v) {
    if (v < 0 || *f == (v ? 1 : 0)) return 0;
    *f = v ? 1 : 0;
    return 1;
}

void note_diff_set_opts(NoteApp *app, i32 unified, i32 ignore_ws, i32 changes_only) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv) return;
    b32 vc = diff_opt_set(&dv->unified, unified);
    b32 ic = diff_opt_set(&dv->ignore_ws, ignore_ws);
    vc |= diff_opt_set(&dv->changes_only, changes_only);
    if (ic) {
        note_diff_compute_buffers(dv);
        app->fast_paint.valid = 0;
    } else if (vc) {
        note_diff_rebuild_vis(dv);
        dv->scroll_row = i32_clamp(0, dv->scroll_row, i32_max(0, dv->vis_count - 1));
        app->fast_paint.valid = 0;
    }
    diff_sync_status(app, dv);
}

static i32 diff_find_hunk_vis(const NoteDiffView *dv, i32 hi) {
    if (!dv || hi < 0 || hi >= dv->hunk_count || dv->vis_count <= 0) return IDX_NONE;
    DiffHunkH hh = diff_hunk_h_from_idx0(hi);
    i32 target_raw = dv->hunks[hi].first_row;
    if (!dv->unified && !dv->changes_only && target_raw >= 0 && target_raw < dv->vis_count &&
        diff_hunk_h_eq(dv->vis[target_raw].hunk_h, hh)) {
        return target_raw;
    }
    i32 lo = 0;
    i32 hi_i = dv->vis_count;
    while (lo < hi_i) {
        i32 mid = lo + (hi_i - lo) / 2;
        if ((i32)dv->vis[mid].raw_row < target_raw) lo = mid + 1;
        else hi_i = mid;
    }
    return (lo < dv->vis_count && diff_hunk_h_eq(dv->vis[lo].hunk_h, hh)) ? lo : IDX_NONE;
}

void note_diff_scroll_to_hunk(NoteDiffView *dv, i32 hunk_idx, i32 vis_rows) {
    if (!dv || dv->hunk_count <= 0) return;
    i32 clamped = i32_clamp(0, hunk_idx, dv->hunk_count - 1);
    dv->cur_hunk = diff_hunk_h_from_idx0(clamped);
    i32 tv = diff_find_hunk_vis(dv, clamped);
    if (tv < 0 && dv->fold_expanded) {
        mem_set(dv->fold_expanded, 1, (usize)NOTE_DIFF_MAX_FOLDS);
        note_diff_rebuild_vis(dv);
        tv = diff_find_hunk_vis(dv, clamped);
    }
    if (tv < 0) return;
    if (vis_rows <= 0) vis_rows = (dv->last_vis_rows > 0) ? dv->last_vis_rows : DIFF_DEFAULT_VIS_ROWS;
    dv->scroll_row = i32_clamp(0, tv - vis_rows / DIFF_SCROLL_CENTER_DIV,
                               i32_max(0, dv->vis_count - vis_rows));
    dv->scroll_px_off = 0.0f;
    dv->scroll_rem_px = 0.0f;
    dv->scroll_vel_px = 0.0f;
}

b32 note_diff_step_hunk(NoteApp *app, i32 delta) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active || dv->hunk_count <= 0) return 0;
    i32 cur = diff_hunk_h_to_idx0(dv->cur_hunk);
    i32 next = (cur < 0 || cur >= dv->hunk_count)
                   ? ((delta >= 0) ? 0 : (dv->hunk_count - 1))
                   : ((cur + delta) % dv->hunk_count);
    if (next < 0) next += dv->hunk_count;
    note_diff_scroll_to_hunk(dv, next, dv->last_vis_rows);
    diff_sync_status(app, dv);
    app->fast_paint.valid = 0;
    return 1;
}

/* ---- Single-Click Undoable Hunk Merging ---- */

static isize diff_copy_chunk(u8 *dst, isize p, const void *src, isize len) {
    if (len > 0) mem_copy(dst + p, src, (usize)len);
    return p + len;
}

b32 note_diff_apply_hunk(NoteApp *app, i32 hunk_idx, b32 left_to_right, f64 now_sec) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active || hunk_idx < 0 || hunk_idx >= dv->hunk_count) return 0;
    const NoteDiffSide *src = left_to_right ? &dv->left : &dv->right;
    NoteDiffSide *dst = left_to_right ? &dv->right : &dv->left;
    if (dst->kind != DIFF_SRC_TAB) return 0;
    i32 dst_ti = note_app_find_tab_by_uid(app, dst->tab_uid);
    if (dst_ti < 0 || dst_ti >= app->tab_count || app->tabs[dst_ti].is_diff) return 0;
    dst->tab_idx = dst_ti;
    NoteTab *tab = &app->tabs[dst_ti];
    if (tab->doc.is_binary || dst->truncated) return 0;
    if (tab->doc.edit_gen != dst->tab_edit_gen) {
        note_diff_sync_live(app);
        return 0;
    }
    const NoteDiffHunk *h = &dv->hunks[hunk_idx];
    i32 s_beg = left_to_right ? h->left_start : h->right_start;
    i32 s_cnt = left_to_right ? h->left_count : h->right_count;
    i32 d_beg = left_to_right ? h->right_start : h->left_start;
    i32 d_cnt = left_to_right ? h->right_count : h->left_count;
    if ((s_cnt == 0 && d_cnt == 0) || s_beg < 0 || s_beg + s_cnt > src->line_count ||
        d_beg < 0 || d_beg + d_cnt > dst->line_count) return 0;
    u8 eol_b[DIFF_EOL_BUF_CAP];
    i32 eol_n = (tab->doc.eol == NOTE_EOL_CRLF) ? 2 : 1;
    eol_b[0] = (tab->doc.eol == NOTE_EOL_LF) ? '\n' : '\r';
    eol_b[1] = '\n';
    b32 dst_eol = diff_side_ends_eol(dst);
    b32 lead_eol = 0;
    b32 trail_eol = 0;
    i64 off0 = (i64)dst->line_offs[d_beg];
    i64 off1 = (i64)dst->line_offs[d_beg + d_cnt];
    if (s_cnt > 0 && d_cnt > 0) {
        i32 last = d_beg + d_cnt - 1;
        trail_eol = (dst->line_offs[last + 1] > dst->line_offs[last] + dst->line_lens[last]) ? 1 : 0;
    } else if (s_cnt > 0) {
        if (dst->line_count == 0) trail_eol = diff_side_ends_eol(src);
        else if (d_beg < dst->line_count) trail_eol = 1;
        else {
            lead_eol = !dst_eol;
            trail_eol = dst_eol;
        }
    } else if (d_beg > 0 && d_beg + d_cnt == dst->line_count && !dst_eol) {
        off0 = (i64)dst->line_offs[d_beg - 1] + (i64)dst->line_lens[d_beg - 1];
    }
    isize cap = lead_eol ? (isize)eol_n : 0;
    for (i32 k = 0; k < s_cnt; ++k) {
        cap += (isize)src->line_lens[s_beg + k] + ((k + 1 < s_cnt || trail_eol) ? (isize)eol_n : 0);
    }
    u8 *repl = (cap > 0) ? (u8 *)os_mem_alloc((usize)cap) : 0;
    if (cap > 0 && !repl) return 0;
    if (repl) {
        isize p = lead_eol ? diff_copy_chunk(repl, 0, eol_b, (isize)eol_n) : 0;
        for (i32 k = 0; k < s_cnt; ++k) {
            Str ln = note_diff_side_line(src, s_beg + k);
            p = diff_copy_chunk(repl, p, ln.data, ln.len);
            if (k + 1 < s_cnt || trail_eol) p = diff_copy_chunk(repl, p, eol_b, (isize)eol_n);
        }
    }
    i32 prev_cur = diff_hunk_h_to_idx0(dv->cur_hunk);
    i32 prev_cnt = dv->hunk_count;
    tab->doc.sel_anchor = off0;
    tab->doc.cursor = off1;
    tab->doc.has_sel = (off1 > off0) ? 1 : 0;
    b32 ok = doc_insert_text(&tab->doc, str_make(repl, cap), now_sec, 0);
    os_mem_free(repl);
    if (!ok) return 0;
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    note_app_refresh_tab_meta(app, tab);
    note_diff_sync_live(app);
    if (dv->hunk_count > 0 && prev_cur > hunk_idx && dv->hunk_count < prev_cnt) {
        i32 shift = prev_cnt - dv->hunk_count;
        dv->cur_hunk = diff_hunk_h_from_idx0(i32_clamp(0, prev_cur - shift, dv->hunk_count - 1));
    }
    diff_sync_status(app, dv);
    return 1;
}
