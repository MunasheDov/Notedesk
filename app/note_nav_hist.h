#pragma once

/*
 * app/note_nav_hist.h — Per-Tab Back/Forward History (history.ndbin),
 * ChanDesk-style Nav Buttons & Editable Address Bar Host Glue (Pure C11).
 * Included once by app/note_views_dock.h (via app/note_views.c).
 */

#include "widgets/w_address_bar.h"
#include "app/note_i18n.h"

static NoteTab *note_html_wy_preview_tab_for(NoteTab *tab, b32 sync_now);

enum {
    NHIST_MAX_ENTRIES = 64, NHIST_VERSION = 1u, NHIST_HDR_BYTES = 16, NHIST_HDR_LEN_OFF = 8,
    NHIST_HDR_CRC_OFF = 12, NHIST_MAGIC_LEN = 4, NHIST_MAGIC_B3 = 3, NHIST_MAX_FILE_BYTES = 512 * 1024,
    NHIST_WRITE_BUF_CAP = 256 * 1024, NHIST_F_VIRTUAL = 1u << 0, NHIST_F_SCRATCH = 1u << 1,
    NHIST_F_HAS_VIEW = 1u << 2, NHIST_VIEW_SHIFT = 8u, NHIST_VIEW_MASK = 0xFFu, NHIST_JUMP_MIN_LINES = 8,
    NHIST_MAX_DIR_LIST = 128, NHIST_NAV_MIN_W = 22, NHIST_ADDR_MIN_W = 140, NHIST_ADDR_PAD_Y_MIN = 2,
    NHIST_ADDR_GAP_MIN = 4, NHIST_SEP_MIN_W = 5, NHIST_FILE_PFX_LEN = 7, NHIST_SCRATCH_PFX_N = 10,
    NHIST_MOD_MASK = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
};

static const f32 NHIST_NAV_W_DP = 26.0f, NHIST_ADDR_MIN_DP = 140.0f, NHIST_ADDR_PAD_Y_DP = 3.0f, NHIST_ADDR_GAP_DP = 4.0f, NHIST_SEP_W_DP = 7.0f;
typedef struct {
    char uri[PATH_CAP];
    i64  cursor;
    i64  top_line;
    i64  hex_sel_off;
    i64  hex_scroll_row;
    u32  view_id;
    b32  has_view_id;
    b32  is_virtual;
    b32  is_scratch;
} NoteHistEntry;
typedef struct { NoteHistEntry entries[NHIST_MAX_ENTRIES]; u8 count; NavHistH cur; b32 navigating; } NoteTabHistory;
typedef struct { const char *uri; const char *label; } NoteAddrPreset;

static const NoteAddrPreset kNoteHelpSuggs[] = {
    { "help://index",     "help://index — NoteDesk Documentation" },
    { "help://shortcuts", "help://shortcuts — Keyboard Shortcuts" },
    { "help://settings",  "help://settings — Configuration & Tweaks" },
    { "help://modes",     "help://modes — Document Modes Guide" },
    { "help://formats",   "help://formats — Supported File Formats" },
    { "help://plugins",     "help://plugins — Customization & Plugins" },
    { "help://plan9",       "help://plan9 — Address Bar, Links & Pipes" },
    { "help://spreadsheet", "help://spreadsheet — Spreadsheet & Formula Reference" },
};
static const NoteAddrPreset kNotePipeSuggs[] = {
    { "|sort", "|sort — Sort lines" }, { "|uniq", "|uniq — Deduplicate lines" },
    { "|wc -l", "|wc -l — Count lines" }, { "|tr a-z A-Z", "|tr a-z A-Z — Uppercase" },
};

/* ---- Per-Tab Back/Forward History ---- */
static NoteTabHistory *nhist_ensure(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->nav_hist) {
        NoteTabHistory *h = (NoteTabHistory *)os_mem_calloc(1, sizeof(NoteTabHistory));
        if (!h) return 0;
        tab->nav_hist = h;
    }
    return (NoteTabHistory *)tab->nav_hist;
}
static const char *nhist_last_sep(const char *path) {
    if (!path || !path[0]) return 0;
    const char *s1 = cstr_find_last_char(path, '/'), *s2 = cstr_find_last_char(path, '\\');
    return (s1 && (!s2 || s1 > s2)) ? s1 : s2;
}
static const char *nhist_tab_key(const NoteTab *t) {
    return !t ? "" : ((t->is_virtual_doc && t->virtual_uri[0]) ? t->virtual_uri : t->path);
}
void note_tab_hist_free(NoteTab *tab) {
    if (!tab || !tab->nav_hist) return;
    os_mem_free(tab->nav_hist);
    tab->nav_hist = 0;
}

static void nhist_append_entry(NoteTabHistory *h, const char *uri_or_path, i64 cursor, i64 top_line,
                               i64 hex_off, i64 hex_row, u32 view_id, b32 has_view_id, b32 is_scratch) {
    if (BASE_HANDLE_VALID_IN(h->cur, h->count) && h->cur.v < h->count) h->count = h->cur.v;
    if (h->count >= (u8)NHIST_MAX_ENTRIES) {
        mem_move(&h->entries[0], &h->entries[1], (usize)(NHIST_MAX_ENTRIES - 1) * sizeof(NoteHistEntry));
        h->count = (u8)(NHIST_MAX_ENTRIES - 1);
    }
    NoteHistEntry *e = &h->entries[h->count];
    mem_zero(e, sizeof(*e));
    cstr_copy_cstr(e->uri, (isize)sizeof(e->uri), uri_or_path);
    e->cursor = i64_max(0, cursor);
    e->top_line = i64_max(0, top_line);
    e->hex_sel_off = i64_max(0, hex_off);
    e->hex_scroll_row = i64_max(0, hex_row);
    e->view_id = view_id;
    e->has_view_id = has_view_id ? 1 : 0;
    e->is_virtual = note_help_is_uri(str_from_cstr(uri_or_path)) ? 1 : 0;
    e->is_scratch = is_scratch ? 1 : 0;
    h->count++;
    h->cur = nav_hist_h_make(h->count);
}

void note_tab_hist_push_ex(NoteTab *tab, const char *uri_or_path, i64 cursor, i64 top_line,
                           u32 view_id, b32 has_view_id, b32 is_scratch) {
    if (!tab || !uri_or_path || !uri_or_path[0]) return;
    NoteTabHistory *h = nhist_ensure(tab);
    if (!h || h->navigating) return;
    if (BASE_HANDLE_VALID_IN(h->cur, h->count) && cstr_eq(h->entries[h->cur.v - 1u].uri, uri_or_path)) {
        NoteHistEntry *cur = &h->entries[h->cur.v - 1u];
        if (!has_view_id || !cur->has_view_id ||
            !note_view_transition_is_hist((NoteViewId)cur->view_id, (NoteViewId)view_id)) {
            cur->cursor = i64_max(0, cursor);
            cur->top_line = i64_max(0, top_line);
            cur->hex_sel_off = i64_max(0, tab->hex_sel_off);
            cur->hex_scroll_row = i64_max(0, tab->hex_scroll_row);
            if (has_view_id) {
                cur->view_id = view_id;
                cur->has_view_id = 1;
            }
            if (is_scratch) cur->is_scratch = 1;
            return;
        }
    }
    nhist_append_entry(h, uri_or_path, cursor, top_line, tab->hex_sel_off, tab->hex_scroll_row,
                       view_id, has_view_id, is_scratch);
}

void note_tab_hist_push(NoteTab *tab, const char *uri_or_path, i64 cursor, i64 top_line) {
    if (!tab) return;
    note_tab_hist_push_ex(tab, uri_or_path, cursor, top_line, (u32)tab->view_id, 1, tab->is_scratch);
}

void note_tab_hist_record_view(NoteTab *tab, u32 prev_view, u32 next_view) {
    if (!tab || tab->is_diff || prev_view == next_view) return;
    const char *key = nhist_tab_key(tab);
    if (!key[0]) return;
    if (!note_view_transition_is_hist((NoteViewId)prev_view, (NoteViewId)next_view)) {
        NoteTabHistory *h = (NoteTabHistory *)tab->nav_hist;
        if (h && !h->navigating && BASE_HANDLE_VALID_IN(h->cur, h->count) &&
            cstr_eq(h->entries[h->cur.v - 1u].uri, key)) {
            NoteHistEntry *cur = &h->entries[h->cur.v - 1u];
            cur->view_id = next_view;
            cur->has_view_id = 1;
        }
        return;
    }
    NoteTabHistory *h = nhist_ensure(tab);
    if (!h || h->navigating) return;
    if (h->count == 0) {
        nhist_append_entry(h, key, tab->doc.cursor, tab->top_line, tab->hex_sel_off,
                           tab->hex_scroll_row, prev_view, 1, tab->is_scratch);
    } else if (BASE_HANDLE_VALID_IN(h->cur, h->count) && cstr_eq(h->entries[h->cur.v - 1u].uri, key)) {
        NoteHistEntry *cur = &h->entries[h->cur.v - 1u];
        cur->cursor = i64_max(0, tab->doc.cursor);
        cur->top_line = i64_max(0, tab->top_line);
        cur->hex_sel_off = i64_max(0, tab->hex_sel_off);
        cur->hex_scroll_row = i64_max(0, tab->hex_scroll_row);
        if (!cur->has_view_id) {
            cur->view_id = prev_view;
            cur->has_view_id = 1;
        }
        if (tab->is_scratch) cur->is_scratch = 1;
    }
    nhist_append_entry(h, key, tab->doc.cursor, tab->top_line, tab->hex_sel_off,
                       tab->hex_scroll_row, next_view, 1, tab->is_scratch);
}

void note_tab_hist_record_jump(NoteTab *tab, i64 prev_cur, i64 prev_top, i64 next_cur, i64 next_top) {
    if (!tab || tab->is_diff) return;
    if (i64_abs(next_top - prev_top) < (i64)NHIST_JUMP_MIN_LINES && i64_abs(next_cur - prev_cur) == 0) return;
    const char *key = nhist_tab_key(tab);
    if (!key[0]) return;
    NoteTabHistory *h = nhist_ensure(tab);
    if (!h || h->navigating) return;
    if (h->count == 0) {
        nhist_append_entry(h, key, prev_cur, prev_top, tab->hex_sel_off,
                           tab->hex_scroll_row, (u32)tab->view_id, 1, tab->is_scratch);
    } else if (BASE_HANDLE_VALID_IN(h->cur, h->count) && cstr_eq(h->entries[h->cur.v - 1u].uri, key)) {
        h->entries[h->cur.v - 1u].cursor = i64_max(0, prev_cur);
        h->entries[h->cur.v - 1u].top_line = i64_max(0, prev_top);
    }
    nhist_append_entry(h, key, next_cur, next_top, tab->hex_sel_off,
                       tab->hex_scroll_row, (u32)tab->view_id, 1, tab->is_scratch);
}

b32 note_tab_hist_can_back(const NoteTab *tab) {
    const NoteTabHistory *h = tab ? (const NoteTabHistory *)tab->nav_hist : 0;
    return (h && h->count > 1u && h->cur.v > 1u) ? 1 : 0;
}
b32 note_tab_hist_can_forward(const NoteTab *tab) {
    const NoteTabHistory *h = tab ? (const NoteTabHistory *)tab->nav_hist : 0;
    return (h && h->count > 1u && BASE_HANDLE_VALID_IN(h->cur, h->count) && h->cur.v < h->count) ? 1 : 0;
}
Str note_view_label_pub(u32 view_id) {
    return str_from_cstr(note_view_label((NoteViewId)view_id));
}

i32 note_tab_hist_count(const NoteTab *tab, i32 *out_cur_idx) {
    const NoteTabHistory *h = tab ? (const NoteTabHistory *)tab->nav_hist : 0;
    if (out_cur_idx) *out_cur_idx = h ? nav_hist_h_to_idx0(h->cur) : IDX_NONE;
    return h ? (i32)h->count : 0;
}

b32 note_tab_hist_get(const NoteTab *tab, i32 idx, NoteTabHistItem *out) {
    const NoteTabHistory *h = tab ? (const NoteTabHistory *)tab->nav_hist : 0;
    if (!h || !out || idx < 0 || idx >= h->count) return 0;
    const NoteHistEntry *e = &h->entries[idx];
    cstr_copy_cstr(out->uri, PATH_CAP, e->uri);
    out->cursor = e->cursor;
    out->top_line = e->top_line;
    out->view_id = e->view_id;
    out->has_view_id = e->has_view_id;
    out->is_virtual = e->is_virtual;
    out->is_scratch = e->is_scratch;
    return 1;
}

static void nhist_save_current(NoteTab *tab, NoteTabHistory *h) {
    if (!tab || !h || !BASE_HANDLE_VALID_IN(h->cur, h->count)) return;
    NoteTab *nav_t = (tab->view_id == VIEW_HTML_WYSIWYG) ? note_html_wy_preview_tab_for(tab, 0) : 0;
    if (!nav_t) nav_t = tab;
    NoteHistEntry *cur_e = &h->entries[h->cur.v - 1u];
    cur_e->cursor = i64_max(0, nav_t->doc.cursor);
    cur_e->top_line = i64_max(0, nav_t->top_line);
    cur_e->hex_sel_off = i64_max(0, tab->hex_sel_off);
    cur_e->hex_scroll_row = i64_max(0, tab->hex_scroll_row);
    cur_e->view_id = (u32)tab->view_id;
    cur_e->has_view_id = 1;
    if (tab->is_scratch) cur_e->is_scratch = 1;
}

static b32 nhist_apply_target(NoteApp *app, NoteTab *tab, NoteTabHistory *h, i32 target) {
    if (!app || !tab || !h || target < 0 || target >= h->count) return 0;
    const char *cur_key = nhist_tab_key(tab);
    ArenaTemp sc = scratch_begin(0, 0);
    char *target_uri = arena_push(sc.arena, char, PATH_CAP);
    NoteHistEntry *dst = &h->entries[target];
    cstr_copy_cstr(target_uri, PATH_CAP, dst->uri);
    i64 target_cur = dst->cursor;
    i64 target_top = dst->top_line;
    i64 target_hex_off = dst->hex_sel_off;
    i64 target_hex_row = dst->hex_scroll_row;
    u32 target_view = dst->view_id;
    b32 target_has_view = dst->has_view_id;
    b32 target_virt = (dst->is_virtual || note_help_is_uri(str_from_cstr(target_uri))) ? 1 : 0;
    b32 target_scr = (dst->is_scratch || note_path_is_app_scratch(app, target_uri)) ? 1 : 0;
    b32 same_doc = (cur_key[0] && cstr_eq(cur_key, target_uri)) ? 1 : 0;
    NavHistH old_cur = h->cur;
    h->cur = nav_hist_h_from_idx0(target);
    h->navigating = 1;
    b32 ok = 0;
    if (same_doc) {
        ok = 1;
        app->status_msg[0] = 0;
        app->status_until_sec = 0.0;
        if (target_has_view && target_view < (u32)VIEW_COUNT &&
            note_view_transition_is_hist(tab->view_id, (NoteViewId)target_view)) {
            (void)note_tab_set_view(app, tab, (NoteViewId)target_view);
        }
        NoteTab *nav_t = (tab->view_id == VIEW_HTML_WYSIWYG) ? note_html_wy_preview_tab_for(tab, 1) : 0;
        if (!nav_t) nav_t = tab;
        doc_move_cursor(&nav_t->doc, i64_clamp(0, target_cur, nav_t->doc.total_bytes), 0);
        nav_t->top_line = i64_clamp(0, target_top, i64_max(0, doc_total_lines(&nav_t->doc) - 1));
        tab->hex_sel_off = i64_clamp(0, target_hex_off, i64_max(0, tab->doc.total_bytes - 1));
        tab->hex_scroll_row = i64_max(0, target_hex_row);
        nav_t->top_subrow = 0;
        nav_t->scroll_px_off = nav_t->scroll_rem_px = nav_t->scroll_vel_px = 0.0f;
        nav_t->preferred_x_px = IDX_NONE;
        note_doc_mode_sync(tab);
        app->fast_paint.valid = 0;
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
    } else {
        i32 prev_tab = app->active_tab;
        ok = target_virt ? note_help_open_uri(app, str_from_cstr(target_uri), 0)
                         : (note_app_open_path_ex(app, target_uri, target_scr, 1) >= 0);
        if (!ok || app->active_tab != prev_tab) h->cur = old_cur;
        if (ok) {
            app->status_msg[0] = 0;
            app->status_until_sec = 0.0;
            NoteTab *act = note_app_active_tab(app);
            if (act && !act->is_diff) {
                if (target_has_view && target_view < (u32)VIEW_COUNT && (NoteViewId)target_view != act->view_id) {
                    (void)note_tab_set_view(app, act, (NoteViewId)target_view);
                }
                doc_move_cursor(&act->doc, i64_clamp(0, target_cur, act->doc.total_bytes), 0);
                act->top_line = i64_clamp(0, target_top, i64_max(0, doc_total_lines(&act->doc) - 1));
                act->hex_sel_off = i64_clamp(0, target_hex_off, i64_max(0, act->doc.total_bytes - 1));
                act->hex_scroll_row = i64_max(0, target_hex_row);
                act->top_subrow = 0;
                act->scroll_px_off = act->scroll_rem_px = act->scroll_vel_px = 0.0f;
                act->preferred_x_px = IDX_NONE;
                note_doc_mode_sync(act);
            }
            app->fast_paint.valid = 0;
            note_app_mark_config_dirty(app, 0, app->last_time_sec);
        }
    }
    h->navigating = 0;
    scratch_end(sc);
    return ok;
}

b32 note_tab_hist_go_idx(NoteApp *app, NoteTab *tab, i32 target_idx) {
    if (!app || !tab || !tab->nav_hist) return 0;
    NoteTabHistory *h = (NoteTabHistory *)tab->nav_hist;
    if (h->count == 0u || target_idx < 0 || target_idx >= (i32)h->count || target_idx == nav_hist_h_to_idx0(h->cur)) return 0;
    nhist_save_current(tab, h);
    const char *cur_key = nhist_tab_key(tab);
    NoteHistEntry *e = &h->entries[target_idx];
    b32 same_doc = (cur_key[0] && cstr_eq(cur_key, e->uri)) ? 1 : 0;
    b32 is_virt = (e->is_virtual || note_help_is_uri(str_from_cstr(e->uri))) ? 1 : 0;
    if (!same_doc && !is_virt && os_fs_mtime_sec(e->uri) <= 0) {
        const char *sep = nhist_last_sep(e->uri);
        const char *base = sep ? (sep + 1) : e->uri;
        note_app_set_status_fmt(app, "Missing file removed from history: %s", base[0] ? base : e->uri);
        i32 tail = (i32)h->count - target_idx - 1;
        if (tail > 0) mem_move(&h->entries[target_idx], &h->entries[target_idx + 1], (usize)tail * sizeof(NoteHistEntry));
        h->count--;
        if (target_idx < nav_hist_h_to_idx0(h->cur)) h->cur.v--;
        return 0;
    }
    return nhist_apply_target(app, tab, h, target_idx);
}

b32 note_tab_hist_go(NoteApp *app, NoteTab *tab, i32 dir) {
    if (!app || !tab || !tab->nav_hist || dir == 0) return 0;
    NoteTabHistory *h = (NoteTabHistory *)tab->nav_hist;
    if (h->count <= 1u || !BASE_HANDLE_VALID_IN(h->cur, h->count)) return 0;
    i32 step = (dir < 0) ? -1 : 1;
    nhist_save_current(tab, h);

    const char *cur_key = nhist_tab_key(tab);
    ArenaTemp sc = scratch_begin(0, 0);
    char *skipped = arena_push(sc.arena, char, NOTE_TITLE_CAP);
    i32 target = nav_hist_h_to_idx0(h->cur) + step;
    while (target >= 0 && target < (i32)h->count) {
        NoteHistEntry *e = &h->entries[target];
        b32 same_doc = (cur_key[0] && cstr_eq(cur_key, e->uri)) ? 1 : 0;
        b32 is_virt = (e->is_virtual || note_help_is_uri(str_from_cstr(e->uri))) ? 1 : 0;
        if (!same_doc && !is_virt && os_fs_mtime_sec(e->uri) <= 0) {
            const char *sep = nhist_last_sep(e->uri);
            const char *base = sep ? (sep + 1) : e->uri;
            cstr_copy_cstr(skipped, NOTE_TITLE_CAP, base[0] ? base : e->uri);
            i32 tail = (i32)h->count - target - 1;
            if (tail > 0) mem_move(&h->entries[target], &h->entries[target + 1], (usize)tail * sizeof(NoteHistEntry));
            h->count--;
            if (target < nav_hist_h_to_idx0(h->cur)) h->cur.v--;
            if (step < 0) target--;
            continue;
        }
        break;
    }
    b32 ok = (target >= 0 && target < (i32)h->count) ? nhist_apply_target(app, tab, h, target) : 0;
    if (skipped[0]) note_app_set_status_fmt(app, "Skipped missing file: %s", skipped);
    scratch_end(sc);
    return ok;
}

/* ---- Binary Cache Persistence: <cache_dir>/history.ndbin (Magic "NDHS") ---- */
static b32 nhist_make_cache_path(const NoteApp *app, char *out, isize cap) {
    if (!out || cap <= 1 || !app || !app->cache_dir[0]) return 0;
    isize dlen = cstr_len(app->cache_dir);
    while (dlen > 1 && (app->cache_dir[dlen - 1] == '/' || app->cache_dir[dlen - 1] == '\\')) dlen--;
    isize n = cstr_fmt(out, cap, "%.*s/history.ndbin", (i32)dlen, app->cache_dir);
    return (n > 0 && n < cap) ? 1 : 0;
}
b32 note_bincache_save_history(const NoteApp *app) {
    if (!app || app->no_config || app->is_secondary_instance || !app->cache_dir[0]) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *hpath = arena_push(sc.arena, char, PATH_CAP);
    b32 ok = 0;
    if (nhist_make_cache_path(app, hpath, PATH_CAP)) {
        os_fs_mkdir_p(app->cache_dir);
        u32 rec_count = 0u;
        for (i32 i = 0; app->tabs && i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
            const NoteTabHistory *h = (const NoteTabHistory *)app->tabs[i].nav_hist;
            if (h && h->count > 0 && nhist_tab_key(&app->tabs[i])[0]) rec_count++;
        }
        u8 *raw = arena_push_raw(sc.arena, u8, NHIST_WRITE_BUF_CAP);
        NdbcWriter w = { .buf = raw, .cap = NHIST_WRITE_BUF_CAP };
        ndbc_wr_bytes(&w, "NDHS", (isize)NHIST_MAGIC_LEN);
        ndbc_wr_u32(&w, (u32)NHIST_VERSION);
        ndbc_wr_u32(&w, 0u);
        ndbc_wr_u32(&w, 0u);
        ndbc_wr_u32(&w, rec_count);
        for (i32 i = 0; app->tabs && i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
            const NoteTabHistory *h = (const NoteTabHistory *)app->tabs[i].nav_hist;
            const char *key = nhist_tab_key(&app->tabs[i]);
            isize klen = (h && h->count > 0 && key[0]) ? cstr_len(key) : 0;
            if (klen <= 0 || klen >= PATH_CAP) continue;
            i32 cnt = i32_clamp(0, (i32)h->count, NHIST_MAX_ENTRIES);
            ndbc_wr_u32(&w, (u32)i32_clamp(0, nav_hist_h_to_idx0(h->cur), i32_max(0, cnt - 1)));
            ndbc_wr_u32(&w, (u32)cnt);
            ndbc_wr_u32(&w, (u32)klen);
            ndbc_wr_bytes(&w, key, klen);
            for (i32 j = 0; j < cnt; ++j) {
                const NoteHistEntry *e = &h->entries[j];
                isize ulen = isize_min(cstr_len(e->uri), (isize)PATH_CAP - 1);
                u32 efl = (e->is_virtual ? (u32)NHIST_F_VIRTUAL : 0u) |
                          (e->is_scratch ? (u32)NHIST_F_SCRATCH : 0u) |
                          (e->has_view_id ? ((u32)NHIST_F_HAS_VIEW | (((u32)e->view_id & (u32)NHIST_VIEW_MASK) << (u32)NHIST_VIEW_SHIFT)) : 0u);
                ndbc_wr_u32(&w, efl);
                ndbc_wr_u32(&w, (u32)ulen);
                ndbc_wr_u64(&w, (u64)i64_max(0, e->cursor));
                ndbc_wr_u64(&w, (u64)i64_max(0, e->top_line));
                ndbc_wr_bytes(&w, e->uri, ulen);
            }
        }
        if (!w.overflow && w.len >= NHIST_HDR_BYTES) {
            u32 plen = (u32)(w.len - NHIST_HDR_BYTES);
            ndbc_wr_u32_at(raw + NHIST_HDR_LEN_OFF, plen);
            ndbc_wr_u32_at(raw + NHIST_HDR_CRC_OFF, base_crc32(raw + NHIST_HDR_BYTES, (usize)plen));
            ok = os_fs_write_file_atomic(hpath, raw, w.len);
        }
    }
    scratch_end(sc);
    return ok;
}
static b32 nhist_rd_cstr(NdbcReader *r, u32 slen, char *dst, isize cap) {
    if (r->failed || slen >= (u32)cap || r->pos + (isize)slen > r->len) {
        r->failed = 1;
        return 0;
    }
    if (slen > 0u) mem_copy(dst, r->buf + r->pos, (usize)slen);
    dst[slen] = 0;
    r->pos += (isize)slen;
    return 1;
}
b32 note_bincache_load_history(NoteApp *app) {
    if (!app || app->no_config || !app->tabs || !app->cache_dir[0]) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *hpath = arena_push(sc.arena, char, PATH_CAP);
    u8 *data = 0;
    isize len = 0;
    b32 ok = 0;
    if (nhist_make_cache_path(app, hpath, PATH_CAP) &&
        os_fs_read_file(hpath, NHIST_MAX_FILE_BYTES, &data, &len) &&
        data && len >= NHIST_HDR_BYTES + (isize)sizeof(u32)) {
        NdbcReader hr = { .buf = data, .len = len, .pos = NHIST_MAGIC_LEN };
        b32 magic = (data[0] == 'N' && data[1] == 'D' && data[2] == 'H' && data[NHIST_MAGIC_B3] == 'S') ? 1 : 0;
        u32 ver = ndbc_rd_u32(&hr), plen = ndbc_rd_u32(&hr), crc = ndbc_rd_u32(&hr);
        if (magic && ver == (u32)NHIST_VERSION && (isize)plen == len - NHIST_HDR_BYTES &&
            base_crc32(data + NHIST_HDR_BYTES, (usize)plen) == crc) {
            NdbcReader pr = { .buf = data + NHIST_HDR_BYTES, .len = (isize)plen };
            u32 rec_count = ndbc_rd_u32(&pr);
            char *key_buf = arena_push(sc.arena, char, PATH_CAP);
            char *uri_buf = arena_push(sc.arena, char, PATH_CAP);
            for (u32 r = 0u; r < rec_count && r < (u32)NOTE_MAX_TABS && !pr.failed; ++r) {
                u32 cur_idx = ndbc_rd_u32(&pr), ent_cnt = ndbc_rd_u32(&pr), klen = ndbc_rd_u32(&pr);
                if (klen == 0u || ent_cnt > (u32)NHIST_MAX_ENTRIES || !nhist_rd_cstr(&pr, klen, key_buf, PATH_CAP)) {
                    pr.failed = 1;
                    break;
                }
                NoteTab *tab = 0;
                for (i32 i = 0; i < app->tab_count; ++i) {
                    if (cstr_eq(nhist_tab_key(&app->tabs[i]), key_buf)) {
                        tab = &app->tabs[i];
                        break;
                    }
                }
                NoteTabHistory *h = nhist_ensure(tab);
                if (h) h->count = 0;
                for (u32 j = 0u; j < ent_cnt; ++j) {
                    u32 fl = ndbc_rd_u32(&pr), ulen = ndbc_rd_u32(&pr);
                    i64 cur_pos = (i64)ndbc_rd_u64(&pr), top_ln = (i64)ndbc_rd_u64(&pr);
                    if (!nhist_rd_cstr(&pr, ulen, uri_buf, PATH_CAP)) break;
                    if (h && ulen > 0u && h->count < NHIST_MAX_ENTRIES) {
                        NoteHistEntry *e = &h->entries[h->count++];
                        mem_zero(e, sizeof(*e));
                        cstr_copy_cstr(e->uri, (isize)sizeof(e->uri), uri_buf);
                        e->cursor = i64_max(0, cur_pos);
                        e->top_line = i64_max(0, top_ln);
                        e->is_virtual = ((fl & (u32)NHIST_F_VIRTUAL) != 0u) ? 1 : 0;
                        e->is_scratch = ((fl & (u32)NHIST_F_SCRATCH) != 0u || note_path_is_app_scratch(app, uri_buf)) ? 1 : 0;
                        e->has_view_id = ((fl & (u32)NHIST_F_HAS_VIEW) != 0u) ? 1 : 0;
                        e->view_id = e->has_view_id ? ((fl >> (u32)NHIST_VIEW_SHIFT) & (u32)NHIST_VIEW_MASK) : 0u;
                    }
                }
                if (h) h->cur = (h->count > 0u) ? nav_hist_h_from_idx0(i32_clamp(0, (i32)cur_idx, (i32)h->count - 1)) : nav_hist_h_nil();
            }
            ok = !pr.failed;
        }
    }
    os_mem_free(data);
    scratch_end(sc);
    return ok;
}

/* ---- Editable Address Bar Host Glue (widgets/w_address_bar.h) ---- */
typedef struct {
    WAddrBar bar;
    u64      skip_frame_id;
} NoteAddrBarHost;

static WAddrBar *naddr_ensure(NoteApp *app) {
    if (!app) return 0;
    if (!app->addr_bar) {
        NoteAddrBarHost *host = (NoteAddrBarHost *)os_mem_calloc(1, sizeof(NoteAddrBarHost));
        if (host) {
            host->bar.sel_idx = IDX_NONE;
            app->addr_bar = host;
        }
    }
    return (WAddrBar *)app->addr_bar;
}
void note_addr_bar_free(NoteApp *app) {
    if (!app || !app->addr_bar) return;
    os_mem_free(app->addr_bar);
    app->addr_bar = 0;
}
static Str naddr_display_text(Arena *a, const NoteTab *tab) {
    if (!tab) return STR_EMPTY;
    if (tab->is_diff) return STR("diff://compare");
    if (tab->is_virtual_doc && tab->virtual_uri[0]) return str_from_cstr(tab->virtual_uri);
    if (tab->is_scratch) return str_fmt(a, "scratch://%s", tab->display_title[0] ? tab->display_title : "Scratch");
    return tab->path[0] ? str_from_cstr(tab->path) : STR("scratch://Scratch");
}
static b32 naddr_extract_pipe(const NoteApp *app, Arena *a, Str s, Str *out_pipe) {
    if (out_pipe) *out_pipe = STR_EMPTY;
    if (s.len <= 0) return 0;
    if (s.data[0] == '|') {
        if (out_pipe) *out_pipe = s;
        return 1;
    }
    const NoteTab *tab = (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    if (!tab || tab->is_diff) return 0;
    Str disp = naddr_display_text(a, tab);
    if (disp.len > 0 && s.len > disp.len && str_starts_with(s, disp)) {
        isize p = disp.len;
        while (p < s.len && (s.data[p] == ' ' || s.data[p] == '\t')) p++;
        if (p < s.len && s.data[p] == '|') {
            if (out_pipe) *out_pipe = str_slice(s, p, s.len);
            return 1;
        }
    }
    return 0;
}
static void naddr_release_if_hidden(NoteApp *app) {
    if (!app) return;
    WAddrBar *bar = (WAddrBar *)app->addr_bar;
    if (bar) w_addr_close_ac(bar);
    if (app->focus == FOCUS_ADDRESS) {
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
    }
}
static b32 naddr_contains_nocase(Str hay, Str needle) {
    if (needle.len <= 0) return 1;
    for (isize i = 0; i + needle.len <= hay.len; ++i) if (str_eq_nocase(str_slice(hay, i, i + needle.len), needle)) return 1;
    return 0;
}
static void naddr_push_sugg(WAddrSuggestion *out, i32 max_out, i32 *io_cnt, Str label, Str value, Str badge) {
    if (!out || !io_cnt || *io_cnt >= max_out || value.len <= 0) return;
    for (i32 i = 0; i < *io_cnt; ++i) if (str_eq(str_from_cstr(out[i].value), value)) return;
    WAddrSuggestion *sg = &out[(*io_cnt)++];
    mem_zero(sg, sizeof(*sg));
    cstr_copy(sg->label, (isize)sizeof(sg->label), label.len > 0 ? label : value);
    cstr_copy(sg->value, (isize)sizeof(sg->value), value);
    cstr_copy(sg->badge, (isize)sizeof(sg->badge), badge);
}

static void naddr_suggest_fs(NoteApp *app, Str q, WAddrSuggestion *out, i32 max_out, i32 *io_cnt) {
    if (*io_cnt >= max_out) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *dir_buf = arena_push(sc.arena, char, PATH_CAP), *full_buf = arena_push(sc.arena, char, PATH_CAP);
    Str prefix = q;
    isize last_sep = IDX_NONE;
    for (isize i = 0; i < q.len; ++i) if (q.data[i] == '/' || q.data[i] == '\\') last_sep = i;
    if (last_sep >= 0) {
        cstr_copy(dir_buf, PATH_CAP, str_slice(q, 0, last_sep == 0 ? 1 : last_sep));
        prefix = str_slice(q, last_sep + 1, q.len);
    } else {
        NoteTab *tab = note_app_active_tab(app);
        const char *sep = (tab && !tab->is_scratch && !tab->is_diff && tab->path[0]) ? nhist_last_sep(tab->path) : 0;
        if (sep) cstr_copy(dir_buf, PATH_CAP, str_make(tab->path, sep == tab->path ? 1 : (isize)(sep - tab->path)));
        if (!dir_buf[0] && app->last_open_dir[0]) cstr_copy_cstr(dir_buf, PATH_CAP, app->last_open_dir);
        if (!dir_buf[0]) cstr_copy_cstr(dir_buf, PATH_CAP, ".");
    }
    OS_DirEntry *ents = arena_push(sc.arena, OS_DirEntry, NHIST_MAX_DIR_LIST);
    isize n = os_fs_list_dir(dir_buf, ents, NHIST_MAX_DIR_LIST), dlen = cstr_len(dir_buf);
    b32 want_dot = (prefix.len > 0 && prefix.data[0] == '.') ? 1 : 0;
    b32 trail_sep = (dlen > 0 && (dir_buf[dlen - 1] == '/' || dir_buf[dlen - 1] == '\\')) ? 1 : 0;
    for (isize i = 0; i < n && *io_cnt < max_out; ++i) {
        Str name = str_from_cstr(ents[i].name);
        if (name.len <= 0 || str_eq(name, STR(".")) || str_eq(name, STR(".."))) continue;
        if ((!want_dot && name.data[0] == '.') || (prefix.len > 0 && !naddr_contains_nocase(name, prefix))) continue;
        isize fl = cstr_fmt(full_buf, PATH_CAP, trail_sep ? "%s%s%s" : "%s/%s%s", dir_buf, ents[i].name, ents[i].is_dir ? "/" : "");
        if (fl <= 0 || fl >= PATH_CAP) continue;
        Str lbl = ents[i].is_dir ? str_fmt(sc.arena, "%s/", ents[i].name) : name;
        naddr_push_sugg(out, max_out, io_cnt, lbl, str_make(full_buf, fl), ents[i].is_dir ? STR("Dir") : STR("File"));
    }
    scratch_end(sc);
}

static void naddr_suggest_cb(void *ctx, Str query, WAddrSuggestion *out, i32 max_out, i32 *out_count) {
    NoteApp *app = (NoteApp *)ctx;
    i32 cnt = 0;
    if (!app || !out || max_out <= 0) {
        if (out_count) *out_count = 0;
        return;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    Str q = str_trim(query);
    Str pipe_q = STR_EMPTY;
    if (q.len > 0 && q.data[0] == ':') {
        i64 ln = 0;
        Cut parts = str_cut(str_slice(q, 1, q.len), ':');
        NoteTab *tab = note_app_active_tab(app);
        i64 tot = (tab && !tab->is_diff) ? doc_total_lines(&tab->doc) : 1;
        if (str_parse_i64(str_trim(parts.head), &ln)) {
            naddr_push_sugg(out, max_out, &cnt, str_fmt(sc.arena, "Jump to line %lld (of %lld)", (i64)i64_clamp(1, ln, i64_max(1, tot)), (i64)tot), q, STR("Line"));
        } else {
            naddr_push_sugg(out, max_out, &cnt, STR("Go to line :N or :line:col"), STR(":1"), STR("Line"));
            if (tot > 1) naddr_push_sugg(out, max_out, &cnt, str_fmt(sc.arena, "Jump to last line (%lld)", (i64)tot), str_fmt(sc.arena, ":%lld", (i64)tot), STR("Line"));
        }
    } else if (naddr_extract_pipe(app, sc.arena, q, &pipe_q)) {
        Str cmd = str_trim(str_slice(pipe_q, 1, pipe_q.len));
        if (cmd.len > 0) naddr_push_sugg(out, max_out, &cnt, str_fmt(sc.arena, "Pipe through: %.*s", (i32)cmd.len, cmd.cdata), pipe_q, STR("Pipe"));
        else for (isize i = 0; i < countof(kNotePipeSuggs); ++i) naddr_push_sugg(out, max_out, &cnt, str_from_cstr(kNotePipeSuggs[i].label), str_from_cstr(kNotePipeSuggs[i].uri), STR("Pipe"));
    } else {
        b32 force_help = (str_starts_with_nocase(q, STR("help")) || q.len == 0) ? 1 : 0;
        for (isize i = 0; i < countof(kNoteHelpSuggs) && cnt < max_out; ++i) {
            Str u = str_from_cstr(kNoteHelpSuggs[i].uri), l = str_from_cstr(kNoteHelpSuggs[i].label);
            if (naddr_contains_nocase(force_help ? l : u, q)) naddr_push_sugg(out, max_out, &cnt, l, u, STR("Help"));
        }
        for (i32 i = 0; app->tabs && i < app->tab_count && cnt < max_out; ++i) {
            if (app->tabs[i].is_diff) continue;
            Str disp = naddr_display_text(sc.arena, &app->tabs[i]);
            Str ttl = app->tabs[i].display_title[0] ? str_from_cstr(app->tabs[i].display_title) : disp;
            if (naddr_contains_nocase(ttl, q) || naddr_contains_nocase(disp, q)) naddr_push_sugg(out, max_out, &cnt, ttl, disp, STR("Tab"));
        }
        if (!str_starts_with_nocase(q, STR("help://")) && !str_starts_with_nocase(q, STR("scratch://"))) naddr_suggest_fs(app, q, out, max_out, &cnt);
        if (q.len == 0 && cnt < max_out) {
            naddr_push_sugg(out, max_out, &cnt, STR(":123 — Jump to line number"), STR(":1"), STR("Line"));
            naddr_push_sugg(out, max_out, &cnt, STR("|cmd — Plan 9 pipe selection/doc"), STR("|sort"), STR("Pipe"));
        }
    }
    if (out_count) *out_count = cnt;
    scratch_end(sc);
}

static void naddr_submit(NoteApp *app, Str raw, f64 now_sec) {
    if (!app) return;
    Str s = str_trim(raw);
    app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    if (s.len <= 0) return;
    {
        ArenaTemp sc_p = scratch_begin(0, 0);
        Str pipe_s = STR_EMPTY;
        if (naddr_extract_pipe(app, sc_p.arena, s, &pipe_s)) {
            Str cmd = str_trim(str_slice(pipe_s, 1, pipe_s.len));
            if (cmd.len > 0) (void)note_pipe_exec(app, cmd, now_sec);
            scratch_end(sc_p);
            return;
        }
        scratch_end(sc_p);
    }
    if (note_help_is_uri(s) || str_starts_with_nocase(s, STR("help://"))) {
        (void)note_help_open_uri(app, s, 0);
        return;
    }
    if (s.data[0] == ':') {
        NoteTab *tab = note_app_active_tab(app);
        if (!tab || tab->is_diff) return;
        textbox_set(&app->goto_box, str_slice(s, 1, s.len));
        chrome_goto_submit(app, tab);
        return;
    }
    if (str_starts_with_nocase(s, STR("scratch://"))) {
        Str want = str_slice(s, NHIST_SCRATCH_PFX_N, s.len);
        for (i32 i = 0; app->tabs && i < app->tab_count; ++i) {
            if (app->tabs[i].is_scratch && str_eq_nocase(str_from_cstr(app->tabs[i].display_title), want)) {
                app->active_tab = i;
                note_app_sync_window_title(app);
                return;
            }
        }
        note_app_set_status(app, "Scratch tab not found");
        return;
    }
    if (str_starts_with_nocase(s, STR("file://"))) s = str_slice(s, NHIST_FILE_PFX_LEN, s.len);
    if (s.len <= 0) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *path_buf = arena_push(sc.arena, char, PATH_CAP);
    cstr_copy(path_buf, PATH_CAP, s);
    b32 is_dir = 0;
    if (os_fs_stat(path_buf, 0, 0, &is_dir) && is_dir) {
        WAddrBar *bar = (app->addr_bar_rect.w > 0) ? naddr_ensure(app) : 0;
        if (bar) {
            isize plen = cstr_len(path_buf);
            if (plen > 0 && path_buf[plen - 1] != '/' && path_buf[plen - 1] != '\\' && plen + 1 < PATH_CAP) {
                path_buf[plen] = '/';
                path_buf[plen + 1] = 0;
            }
            textbox_set(&bar->box, str_from_cstr(path_buf));
            bar->focused = 1;
            app->focus = FOCUS_ADDRESS;
            waddr_refresh_suggs(bar, naddr_suggest_cb, app);
        }
    } else (void)note_app_open_path_ex(app, path_buf, 0, 1);
    scratch_end(sc);
}

void note_nav_submit_addr(NoteApp *app, Str raw, f64 now_sec) { naddr_submit(app, raw, now_sec); }

b32 note_nav_focus_addr_bar(NoteApp *app, f64 now_sec) {
    if (!app || app->distraction_free || app->addr_bar_rect.w <= 0) {
        if (app && app->focus == FOCUS_ADDRESS) naddr_release_if_hidden(app);
        return 0;
    }
    WAddrBar *bar = naddr_ensure(app);
    if (!bar) return 0;
    note_app_close_popover(app, 1);
    ArenaTemp sc = scratch_begin(0, 0);
    textbox_set(&bar->box, naddr_display_text(sc.arena, note_app_active_tab(app)));
    scratch_end(sc);
    textbox_select_all(&bar->box);
    bar->focused = 1;
    app->focus = FOCUS_ADDRESS;
    waddr_refresh_suggs(bar, naddr_suggest_cb, app);
    (void)now_sec;
    const NoteAppV3State *v3_f = note_app_v3_get(app);
    ((NoteAddrBarHost *)bar)->skip_frame_id = v3_f ? v3_f->frame_id : 0u;
    app->fast_paint.valid = 0;
    return 1;
}

b32 note_nav_open_pipe_bar(NoteApp *app, f64 now_sec) {
    if (!app || app->distraction_free || app->addr_bar_rect.w <= 0) {
        if (app && app->focus == FOCUS_ADDRESS) naddr_release_if_hidden(app);
        return 0;
    }
    WAddrBar *bar = naddr_ensure(app);
    if (!bar) return 0;
    note_app_close_popover(app, 0);
    textbox_set(&bar->box, STR("|"));
    bar->focused = 1;
    app->focus = FOCUS_ADDRESS;
    waddr_refresh_suggs(bar, naddr_suggest_cb, app);
    (void)now_sec;
    const NoteAppV3State *v3_p = note_app_v3_get(app);
    ((NoteAddrBarHost *)bar)->skip_frame_id = v3_p ? v3_p->frame_id : 0u;
    app->fast_paint.valid = 0;
    return 1;
}

static void note_addr_bar_focus(NoteApp *app) {
    if (!app || app->distraction_free) return;
    if (app->addr_bar_rect.w <= 0) {
        naddr_release_if_hidden(app);
        note_app_set_status(app, "Address bar is hidden \xE2\x80\x94 widen the window or enable Classic Menus");
        return;
    }
    (void)note_nav_focus_addr_bar(app, -1.0);
}
static b32 note_nav_escape_address(NoteApp *app, OS_Key k, b32 *out_redraw) {
    if (!app || k != OS_KEY_ESCAPE || app->focus != FOCUS_ADDRESS) return 0;
    WAddrBar *bar = (WAddrBar *)app->addr_bar;
    if (bar) {
        bar->focused = bar->dropdown_open = 0;
        bar->sel_idx = IDX_NONE;
    }
    app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    if (out_redraw) *out_redraw = 1;
    return 1;
}
static b32 note_nav_handle_input(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp) return 0;
    if (app->focus == FOCUS_ADDRESS) {
        if (app->distraction_free || app->addr_bar_rect.w <= 0) {
            naddr_release_if_hidden(app);
            if (out_redraw) *out_redraw = 1;
            return 0;
        }
        for (isize i = 0; i < inp->key_count; ++i) {
            if ((inp->keys[i].mods & (u32)NHIST_MOD_MASK) == OS_MOD_CTRL && inp->keys[i].key == OS_KEY_L) {
                note_addr_bar_focus(app);
                if (out_redraw) *out_redraw = 1;
                break;
            }
        }
        return 1;
    }
    if (app->popover != POP_NONE) return 0;
    if (inp->btn_pressed[OS_MBTN_BACK] || inp->btn_pressed[OS_MBTN_FWD]) {
        if (note_tab_hist_go(app, tab, inp->btn_pressed[OS_MBTN_BACK] ? -1 : 1) && out_redraw) *out_redraw = 1;
        return 1;
    }
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods & (u32)NHIST_MOD_MASK;
        i32 dir = ((m == OS_MOD_ALT && k == OS_KEY_LEFT) || k == OS_KEY_BACK_NAV) ? -1
                : ((m == OS_MOD_ALT && k == OS_KEY_RIGHT) || k == OS_KEY_FWD_NAV) ? 1 : 0;
        if (dir != 0) {
            if (note_tab_hist_go(app, tab, dir) && out_redraw) *out_redraw = 1;
            return 1;
        }
        if (m == OS_MOD_CTRL && k == OS_KEY_L && !app->distraction_free) {
            note_addr_bar_focus(app);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}
static i32 note_chrome_menus_min_w_tr(const NoteApp *app, f32 z, i32 f12) {
    static const char *const kLabs[] = { "File", "Edit", "View", "Tools", "Help" };
    i32 total = 0;
    for (isize i = 0; i < countof(kLabs); ++i) {
        Str lbl = app ? note_tr_ctx(app, STR("menu"), str_from_cstr(kLabs[i])) : str_from_cstr(kLabs[i]);
        total += chrome_btn_w(z, f12, lbl);
    }
    return total;
}
static Rect note_chrome_menu_mid_rect(const NoteTab *tab, const ChromeAnchors *ca, Rect row, f32 z, i32 f12) {
    (void)tab;
    (void)z;
    (void)f12;
    i32 x0 = row.x;
    const Rect *mbs[] = { &ca->menu_file_btn, &ca->menu_edit_btn, &ca->menu_view_btn, &ca->tools_btn, &ca->menu_help_btn };
    for (isize i = 0; i < countof(mbs); ++i) if (mbs[i]->w > 0 && mbs[i]->x + mbs[i]->w > x0) x0 = mbs[i]->x + mbs[i]->w;
    return rect_make(x0, row.y, i32_max(0, (row.x + row.w) - x0), row.h);
}
static const f64 NHIST_HOLD_OPEN_SEC = 0.35;
enum { NHIST_CLICK_SLOP_PX = 8 };

static void nhist_draw_nav_btn(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect r, DrawIconId icon, b32 enabled, i32 dir, Str tip, NoteCmdId cid) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    b32 held_here = (v3 && v3->nav_hold_dir == dir && !v3->nav_hold_opened) ? 1 : 0;
    UiBtnResult res = ui_icon_button(&ui->f, r, icon, enabled, held_here, 0, 1);

    if (res.clicked && enabled && tab && v3) {
        v3->nav_hold_dir = dir;
        v3->nav_hold_since_sec = ui->now_sec;
        v3->nav_hold_tab_uid = tab->tab_uid;
        v3->nav_hold_opened = 0;
        *ui->f.needs_redraw = 1;
    }
    if (v3 && v3->nav_hold_dir == dir && !v3->nav_hold_opened && inp) {
        if (!enabled || !tab || tab->tab_uid != v3->nav_hold_tab_uid) {
            v3->nav_hold_dir = 0;
            v3->nav_hold_since_sec = 0.0;
        } else if (inp->btn_down[OS_MBTN_LEFT]) {
            if (ui->now_sec - v3->nav_hold_since_sec >= NHIST_HOLD_OPEN_SEC) {
                v3->nav_hold_opened = 1;
                note_nav_hist_pop_open(app, dir, 1);
                ca->clicked_chrome_toggle = 1;
                *ui->f.needs_redraw = 1;
            }
        } else {
            Rect slop = rect_make(r.x - NHIST_CLICK_SLOP_PX, r.y - NHIST_CLICK_SLOP_PX,
                                  r.w + NHIST_CLICK_SLOP_PX * 2, r.h + NHIST_CLICK_SLOP_PX * 2);
            v3->nav_hold_dir = 0;
            v3->nav_hold_since_sec = 0.0;
            if (ui_region_contains(slop, inp->mouse_x, inp->mouse_y)) {
                (void)note_tab_hist_go(app, tab, dir);
            }
            *ui->f.needs_redraw = 1;
        }
    }

    if (res.hovered) chrome_set_tooltip(ui, ca, r, tip, 1);
    if (enabled && ui->f.allow_input && inp && inp->btn_pressed[OS_MBTN_RIGHT] &&
        (inp->mods & OS_MOD_SHIFT) == 0u && ui_region_contains(r, inp->mouse_x, inp->mouse_y)) {
        note_nav_hist_pop_open(app, dir, 0);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
        return;
    }
    chrome_kbd_rclick(ui, r, cid);
}

static void note_chrome_draw_nav_addr(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, Rect mid, i32 f12) {
    NoteApp *app = ui->app;
    f32 z = ui->f.scale;
    if ((app->classic_menus || app->toolbar_auto_folded) && tab && !tab->is_diff && mid.w > 0) {
        i32 mmin = note_chrome_menus_min_w_tr(app, z, f12);
        i32 rem_w = (mid.x + mid.w) - ca->toolbar_rect.x;
        if (!tab->doc.is_binary && (syn_lang_has_wysiwyg(tab->lang) || tab->doc_mode == NOTE_MODE_MARKDOWN)) {
            b32 is_tbl = syn_lang_is_table(tab->lang);
            i32 w1 = chrome_btn_w(z, f12, note_tr(app, is_tbl ? STR("Table") : STR("WYSIWYG")));
            if (rem_w >= w1 + mmin) {
                rem_w -= w1;
                mid.w = i32_max(0, mid.w - w1);
            }
            if (is_tbl && tab->md_wysiwyg) {
                i32 w2 = chrome_btn_w(z, f12, note_tr(app, STR("Header")));
                if (rem_w >= w2 + mmin) mid.w = i32_max(0, mid.w - w2);
            }
        } else if (note_tab_supports_visual_preview(tab)) {
            i32 w1 = chrome_btn_w(z, f12, note_tab_vis_toggle_label(tab));
            if (rem_w >= w1 + mmin) mid.w = i32_max(0, mid.w - w1);
        }
    }
    app->nav_back_btn = app->nav_fwd_btn = app->addr_bar_rect = rect_make(0, 0, 0, 0);
    i32 sep_w = ui_sc(z, NHIST_SEP_W_DP, NHIST_SEP_MIN_W), nav_w = ui_sc(z, NHIST_NAV_W_DP, NHIST_NAV_MIN_W);
    if (mid.w < sep_w + nav_w * 2) {
        naddr_release_if_hidden(app);
        return;
    }
    chrome_draw_group_sep(ui->f.c, ui->th, rect_cut_left(&mid, sep_w));
    app->nav_back_btn = rect_cut_left(&mid, nav_w);
    nhist_draw_nav_btn(ui, tab, ca, app->nav_back_btn, DRAW_ICON_ARROW_LEFT, note_tab_hist_can_back(tab), -1, STR("Back (Alt+Left \xC2\xB7 Hold or right-click for history)"), CMD_NAV_BACK);
    app->nav_fwd_btn = rect_cut_left(&mid, nav_w);
    nhist_draw_nav_btn(ui, tab, ca, app->nav_fwd_btn, DRAW_ICON_ARROW_RIGHT, note_tab_hist_can_forward(tab), 1, STR("Forward (Alt+Right \xC2\xB7 Hold or right-click for history)"), CMD_NAV_FORWARD);
    i32 pad_y = i32_min(ui_sc(z, NHIST_ADDR_PAD_Y_DP, NHIST_ADDR_PAD_Y_MIN), i32_max(1, (mid.h - NC_MIN_BTN_H) / 2));
    Rect addr_slot = rect_pad_xy(mid, ui_sc(z, NHIST_ADDR_GAP_DP, NHIST_ADDR_GAP_MIN), pad_y);
    WAddrBar *bar = (addr_slot.w >= ui_sc(z, NHIST_ADDR_MIN_DP, NHIST_ADDR_MIN_W) && addr_slot.h >= NC_MIN_BTN_H) ? naddr_ensure(app) : 0;
    if (!bar) {
        naddr_release_if_hidden(app);
        return;
    }
    app->addr_bar_rect = addr_slot;
    Str disp = naddr_display_text(&app->frame, tab);
    if (app->focus == FOCUS_ADDRESS && !bar->focused) {
        textbox_set(&bar->box, disp);
        textbox_select_all(&bar->box);
        bar->focused = 1;
        waddr_refresh_suggs(bar, naddr_suggest_cb, app);
    } else if (app->focus != FOCUS_ADDRESS && bar->focused) {
        bar->focused = bar->dropdown_open = 0;
        bar->sel_idx = IDX_NONE;
    }
    b32 was_foc = bar->focused;
    UiFrame addr_f = ui->f;
    NoteAddrBarHost *host = (NoteAddrBarHost *)bar;
    const NoteAppV3State *v3_cur = note_app_v3_get(app);
    u64 cur_frame_id = v3_cur ? v3_cur->frame_id : 0u;
    if (host->skip_frame_id != 0u) {
        b32 same_frame = (host->skip_frame_id == cur_frame_id) ? 1 : 0;
        host->skip_frame_id = 0u;
        if (same_frame && ui->f.inp) {
            OS_Input *muted = arena_new(&app->frame, OS_Input);
            *muted = *ui->f.inp;
            muted->key_count = 0;
            muted->text_len = 0;
            muted->btn_pressed[OS_MBTN_LEFT] = 0;
            addr_f.inp = muted;
        }
    }
    char *submitted = arena_push(&app->frame, char, PATH_CAP);
    b32 did_submit = w_addr_bar_draw(&addr_f, ui->f.style, bar, addr_slot, disp, STR("Path, :line, help://, or |cmd (Ctrl+L)"), naddr_suggest_cb, app, submitted, PATH_CAP);
    if (!was_foc && bar->focused) {
        note_app_close_popover(app, 1);
        app->focus = FOCUS_ADDRESS;
        ca->textbox_clicked = 1;
        app->fast_paint.valid = 0;
    } else if (was_foc && !bar->focused && app->focus == FOCUS_ADDRESS) {
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
    }
    if (did_submit && submitted[0]) {
        naddr_submit(app, str_from_cstr(submitted), ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
}
static b32 note_addr_bar_dropdown_hit(NoteApp *app, i32 mx, i32 my) {
    WAddrBar *bar = app ? (WAddrBar *)app->addr_bar : 0;
    if (!bar) return 0;
    if (app->distraction_free || app->focus != FOCUS_ADDRESS) {
        w_addr_close_ac(bar);
        return 0;
    }
    if (!bar->dropdown_open || bar->sugg_count <= 0 || app->addr_bar_rect.w <= 0) return 0;
    SwCanvas tmp_c = { .w = app->last_win_w, .h = app->last_win_h };
    return ui_region_contains(waddr_dropdown_rect(&tmp_c, bar, app->addr_bar_rect, note_app_effective_scale(app)), mx, my);
}
static void note_addr_bar_draw_overlay(NoteUi *ui) {
    NoteApp *app = ui ? ui->app : 0;
    WAddrBar *bar = app ? (WAddrBar *)app->addr_bar : 0;
    if (!bar) return;
    if (app->distraction_free || app->focus != FOCUS_ADDRESS) {
        w_addr_close_ac(bar);
        return;
    }
    if (!bar->dropdown_open || bar->sugg_count <= 0 || app->addr_bar_rect.w <= 0) return;
    char *picked_buf = arena_push(&app->frame, char, PATH_CAP);
    b32 picked = 0;
    UI_VERIFY_LAYER(ui->f.c, UI_LAYER_POPOVER);
    w_addr_bar_draw_dropdown(&ui->f, ui->f.style, bar, app->addr_bar_rect, picked_buf, PATH_CAP, &picked);
    UI_VERIFY_LAYER(ui->f.c, UI_LAYER_BG);
    app->fast_paint.valid = 0;
    if (picked && picked_buf[0]) {
        naddr_submit(app, str_from_cstr(picked_buf), ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
}
