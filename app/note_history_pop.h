#pragma once

/*
 * app/note_history_pop.h — Local Version History & Snapshot Browser Modal (Pure C11).
 *
 * Included by app/note_popovers.c after app/note_pop_hdr.h.
 * Decodes the active tab's undo/redo history groups via note_undo_pack_snapshot,
 * allows non-destructive "Jump to Version" (undo/redo preserving redo stack),
 * and "Compare with Current" opening NoteDesk's Side-by-Side Split Diff tab.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_ui.h"
#include "app/note_diff.h"

enum {
    HISTPOP_MAX_ITEMS      = 256,
    HISTPOP_MIN_W          = 360,
    HISTPOP_MIN_H          = 220,
    HISTPOP_PAD_MIN        = 8,
    HISTPOP_GAP_MIN        = 6,
    HISTPOP_ROW_MIN_H      = 22,
    HISTPOP_BTN_MIN_H      = 22,
    HISTPOP_BTN_PAD_MIN    = 10,
    HISTPOP_SB_MIN_W       = 6,
    HISTPOP_SCRIM_A        = 110,
    HISTPOP_SHAD_LAY       = 3,
    HISTPOP_SHAD_A         = 52,
    HISTPOP_CLAMP_M        = 6,
    HISTPOP_EDGE_PAD       = 12,
    HISTPOP_VARINT_MASK    = 0x7Fu,
    HISTPOP_VARINT_CONT    = 0x80u,
    HISTPOP_VARINT_SHIFT   = 7,
    HISTPOP_VARINT_MAX_SH  = 63,
    HISTPOP_TAG_KIND_MASK  = 0x03u,
    HISTPOP_TAG_SEL_BEFORE = 1u << 2,
    HISTPOP_TAG_SEL_AFTER  = 1u << 3,
    HISTPOP_TAG_SAME_GROUP = 1u << 4,
    HISTPOP_TAG_HAS_DEL    = 1u << 5,
    HISTPOP_TAG_HAS_INS    = 1u << 6,
    HISTPOP_SEC_PER_MIN    = 60,
    HISTPOP_SEC_PER_HOUR   = 3600,
    HISTPOP_SEC_PER_DAY    = 86400,
    HISTPOP_JUST_NOW_SEC   = 5,
    HISTPOP_NAME_MAX       = 40,
};

static const f32 HISTPOP_W_DP       = 480.0f;
static const f32 HISTPOP_H_DP       = 400.0f;
static const f32 HISTPOP_PAD_DP     = 10.0f;
static const f32 HISTPOP_GAP_DP     = 8.0f;
static const f32 HISTPOP_ROW_H_DP   = 26.0f;
static const f32 HISTPOP_BTN_H_DP   = 26.0f;
static const f32 HISTPOP_BTN_PAD_DP = 14.0f;
static const f32 HISTPOP_SB_W_DP    = 8.0f;
static const f64 HISTPOP_MS_PER_SEC = 1000.0;

typedef struct {
    i32 group_idx;
    i64 ins_bytes;
    i64 del_bytes;
    f64 time_sec;
    u8  kind;
    b32 is_current;
    b32 is_saved;
} NoteHistoryItem;

typedef struct {
    u64             tab_uid;
    u64             edit_gen;
    i32             undo_depth;
    i32             redo_depth;
    i32             saved_group;
    i32             total_groups;
    i32             count;
    NoteHistoryItem items[HISTPOP_MAX_ITEMS];
} NoteHistoryCache;

static NoteHistoryCache g_note_hist_cache;

/* ---- Snapshot V2 Entry Varint Decoder (Read-Only) ---- */

static b32 hpop_rd_uvarint(const u8 *src, i64 len, i64 *pos, u64 *out) {
    u64 v = 0u;
    u32 sh = 0u;
    i64 p = *pos;
    while (p < len) {
        u8 b = src[p++];
        if (sh == (u32)HISTPOP_VARINT_MAX_SH && b > 1u) return 0;
        v |= ((u64)(b & (u8)HISTPOP_VARINT_MASK)) << sh;
        if ((b & (u8)HISTPOP_VARINT_CONT) == 0u) {
            *pos = p;
            *out = v;
            return 1;
        }
        sh += (u32)HISTPOP_VARINT_SHIFT;
        if (sh > (u32)HISTPOP_VARINT_MAX_SH) return 0;
    }
    return 0;
}

static b32 hpop_rd_svarint(const u8 *src, i64 len, i64 *pos, i64 *out) {
    u64 z = 0u;
    if (!hpop_rd_uvarint(src, len, pos, &z)) return 0;
    *out = (z & 1u) ? (-(i64)(z >> 1) - 1) : (i64)(z >> 1);
    return 1;
}

static void hpop_refresh_cache(const NoteTab *tab) {
    if (!tab || tab->is_diff) {
        g_note_hist_cache.count = 0;
        g_note_hist_cache.tab_uid = 0;
        return;
    }
    i32 udepth = note_doc_undo_depth(&tab->doc);
    i32 rdepth = note_doc_redo_depth(&tab->doc);
    if (g_note_hist_cache.tab_uid == tab->tab_uid &&
        g_note_hist_cache.edit_gen == tab->doc.edit_gen &&
        g_note_hist_cache.undo_depth == udepth &&
        g_note_hist_cache.redo_depth == rdepth &&
        g_note_hist_cache.count > 0) {
        return;
    }

    i32 prev_saved = (g_note_hist_cache.tab_uid == tab->tab_uid) ? g_note_hist_cache.saved_group : IDX_NONE;
    if (!tab->doc.dirty || (tab->doc.undo && note_undo_is_at_saved(tab->doc.undo))) {
        prev_saved = udepth;
    }

    g_note_hist_cache.tab_uid = tab->tab_uid;
    g_note_hist_cache.edit_gen = tab->doc.edit_gen;
    g_note_hist_cache.undo_depth = udepth;
    g_note_hist_cache.redo_depth = rdepth;
    g_note_hist_cache.saved_group = prev_saved;
    g_note_hist_cache.total_groups = udepth + rdepth;
    g_note_hist_cache.count = 0;

    i32 total_states = udepth + rdepth + 1;
    i32 start_g = i32_max(0, total_states - HISTPOP_MAX_ITEMS);
    i32 out_n = total_states - start_g;
    if (out_n > HISTPOP_MAX_ITEMS) out_n = HISTPOP_MAX_ITEMS;

    for (i32 i = 0; i < out_n; ++i) {
        i32 g = start_g + out_n - 1 - i;
        NoteHistoryItem *it = &g_note_hist_cache.items[i];
        mem_zero(it, sizeof(*it));
        it->group_idx = g;
        it->is_current = (g == udepth) ? 1 : 0;
        it->is_saved = (g == prev_saved) ? 1 : 0;
    }
    g_note_hist_cache.count = out_n;

    NoteUndoSnapshot snap = {0};
    if (!note_undo_pack_snapshot(&tab->doc, &snap)) return;
    i64 elen = snap.raw_len - snap.blob_len;
    if (snap.raw_buf && elen > 0 && snap.count > 0) {
        i64 pos = 0;
        i64 time_ms = 0;
        i32 cur_g = 0;
        for (i32 i = 0; i < snap.count && pos < elen; ++i) {
            u8 tag = snap.raw_buf[pos++];
            if ((tag & (u8)HISTPOP_TAG_SAME_GROUP) == 0u) {
                i64 d_gid = 0;
                if (!hpop_rd_svarint(snap.raw_buf, elen, &pos, &d_gid)) break;
                cur_g++;
            }
            i64 tmp_s = 0;
            u64 d_len = 0u;
            u64 i_len = 0u;
            if (!hpop_rd_svarint(snap.raw_buf, elen, &pos, &tmp_s)) break;
            if (tag & (u8)HISTPOP_TAG_HAS_DEL) {
                if (!hpop_rd_svarint(snap.raw_buf, elen, &pos, &tmp_s) ||
                    !hpop_rd_uvarint(snap.raw_buf, elen, &pos, &d_len)) break;
            }
            if (tag & (u8)HISTPOP_TAG_HAS_INS) {
                if (!hpop_rd_svarint(snap.raw_buf, elen, &pos, &tmp_s) ||
                    !hpop_rd_uvarint(snap.raw_buf, elen, &pos, &i_len)) break;
            }
            if (!hpop_rd_svarint(snap.raw_buf, elen, &pos, &tmp_s)) break;
            if ((tag & (u8)HISTPOP_TAG_SEL_BEFORE) && !hpop_rd_svarint(snap.raw_buf, elen, &pos, &tmp_s)) break;
            if (!hpop_rd_svarint(snap.raw_buf, elen, &pos, &tmp_s)) break;
            if ((tag & (u8)HISTPOP_TAG_SEL_AFTER) && !hpop_rd_svarint(snap.raw_buf, elen, &pos, &tmp_s)) break;
            i64 d_tms = 0;
            if (!hpop_rd_svarint(snap.raw_buf, elen, &pos, &d_tms)) break;
            time_ms += d_tms;

            if (cur_g >= start_g && cur_g < start_g + out_n) {
                i32 slot = (start_g + out_n - 1) - cur_g;
                NoteHistoryItem *it = &g_note_hist_cache.items[slot];
                it->del_bytes += (i64)d_len;
                it->ins_bytes += (i64)i_len;
                it->time_sec = (f64)time_ms / HISTPOP_MS_PER_SEC;
                it->kind = (u8)(tag & (u8)HISTPOP_TAG_KIND_MASK);
            }
        }
    }
    note_undo_free_snapshot(&snap);
}

/* ---- Non-Destructive Jump & Historical Split Diff Compare ---- */

static b32 hpop_jump_to_group(NoteApp *app, NoteTab *tab, i32 target_g) {
    if (!app || !tab || tab->is_diff) return 0;
    i32 cur = note_doc_undo_depth(&tab->doc);
    if (target_g == cur) return 1;

    while (cur > target_g) {
        if (!note_doc_undo(&tab->doc)) break;
        cur--;
    }
    while (cur < target_g) {
        if (!note_doc_redo(&tab->doc)) break;
        cur++;
    }

    tab->max_scroll_valid = 0;
    app->fast_paint.valid = 0;
    note_app_ensure_cursor_visible(app, tab);
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
    note_app_set_status_fmt(app, "Jumped to version #%d (non-destructive)", cur);
    hpop_refresh_cache(tab);
    return 1;
}

static b32 hpop_compare_with_current(NoteApp *app, i32 tab_idx, i32 target_g) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[tab_idx];
    if (tab->is_diff) return 0;

    i32 orig_g = note_doc_undo_depth(&tab->doc);
    if (target_g == orig_g) {
        note_app_set_status(app, "Selected version is already Current");
        return 0;
    }

    b32 saved_sup = tab->doc.suppress_edit_cb;
    tab->doc.suppress_edit_cb = 1;
    i32 cur = orig_g;
    while (cur > target_g && note_doc_undo(&tab->doc)) cur--;
    while (cur < target_g && note_doc_redo(&tab->doc)) cur++;

    isize want = (isize)i64_min(tab->doc.total_bytes, (i64)NOTE_DIFF_MAX_FILE_BYTES);
    u8 *hist_buf = (want > 0) ? (u8 *)os_mem_alloc((usize)want) : 0;
    isize got = 0;
    if (hist_buf && want > 0) {
        got = (isize)doc_read_bytes(&tab->doc, 0, hist_buf, (i64)want);
    }

    while (cur < orig_g && note_doc_redo(&tab->doc)) cur++;
    while (cur > orig_g && note_doc_undo(&tab->doc)) cur--;
    tab->doc.suppress_edit_cb = saved_sup;

    const char *base_dir = app->cache_dir[0] ? app->cache_dir : app->scratch_dir;
    if (!base_dir[0]) {
        os_mem_free(hist_buf);
        note_app_set_status(app, "History compare unavailable (no cache directory)");
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    char *hdir = arena_push(scratch.arena, char, PATH_CAP);
    char *snap_path = arena_push(scratch.arena, char, PATH_CAP);
    cstr_fmt(hdir, PATH_CAP, "%s/history", base_dir);
    os_fs_mkdir_p(hdir);

    char safe_name[HISTPOP_NAME_MAX];
    const char *src_name = tab->display_title[0] ? tab->display_title : "document.txt";
    isize w = 0;
    for (isize i = 0; src_name[i] && w < HISTPOP_NAME_MAX - 1; ++i) {
        u8 ch = (u8)src_name[i];
        safe_name[w++] = (ascii_is_alnum(ch) || ch == '.' || ch == '_' || ch == '-') ? (char)ch : '_';
    }
    safe_name[w] = 0;
    cstr_fmt(snap_path, PATH_CAP, "%s/v%d_%s", hdir, target_g, safe_name);

    b32 wrote = os_fs_write_file_atomic(snap_path, hist_buf ? hist_buf : (const u8 *)"", got);
    os_mem_free(hist_buf);
    b32 ok = 0;
    if (wrote) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        ok = note_diff_open_file(app, tab_idx, snap_path, 0);
    } else {
        note_app_set_status(app, "Could not write temporary history snapshot");
    }
    scratch_end(scratch);
    return ok;
}

/* ---- Formatting & Popover Lifecycle ---- */

static Str hpop_format_age(Arena *a, f64 now_sec, f64 ts_sec) {
    if (ts_sec <= 0.0 || now_sec <= 0.0) return STR_EMPTY;
    i64 diff = (i64)(now_sec - ts_sec);
    if (diff < 0) diff = 0;
    if (diff < HISTPOP_JUST_NOW_SEC) return STR("just now");
    if (diff < HISTPOP_SEC_PER_MIN) return str_fmt(a, "%llds ago", diff);
    if (diff < HISTPOP_SEC_PER_HOUR) return str_fmt(a, "%lldm ago", diff / HISTPOP_SEC_PER_MIN);
    if (diff < HISTPOP_SEC_PER_DAY) return str_fmt(a, "%lldh ago", diff / HISTPOP_SEC_PER_HOUR);
    return str_fmt(a, "%lldd ago", diff / HISTPOP_SEC_PER_DAY);
}

static Str hpop_format_label(Arena *a, const NoteHistoryItem *it) {
    if (it->group_idx == 0) return STR("Initial state");
    if (it->ins_bytes > 0 && it->del_bytes > 0) {
        return str_fmt(a, "#%d  +%lld / -%lld chars", it->group_idx, it->ins_bytes, it->del_bytes);
    }
    if (it->ins_bytes > 0) return str_fmt(a, "#%d  +%lld chars", it->group_idx, it->ins_bytes);
    if (it->del_bytes > 0) return str_fmt(a, "#%d  -%lld chars", it->group_idx, it->del_bytes);
    return str_fmt(a, "#%d  Edit", it->group_idx);
}

static Str hpop_format_meta(Arena *a, const NoteHistoryItem *it, f64 now_sec) {
    Str age = (it->group_idx > 0) ? hpop_format_age(a, now_sec, it->time_sec) : STR_EMPTY;
    if (it->is_current && it->is_saved) return STR("Current \xC2\xB7 Saved");
    if (it->is_current) return STR("Current");
    if (it->is_saved && age.len > 0) return str_fmt(a, "Saved \xC2\xB7 %.*s", (i32)age.len, age.cdata);
    if (it->is_saved) return STR("Saved");
    return age;
}

void note_gdocs_open_history_popover(NoteApp *app) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return;

    note_app_close_popover(app, 1);
    mem_zero(&app->history_scroll, sizeof(app->history_scroll));
    hpop_refresh_cache(tab);

    app->popover = POP_HISTORY;
    app->pop_kbd_idx = 0;
    for (i32 i = 0; i < g_note_hist_cache.count; ++i) {
        if (g_note_hist_cache.items[i].is_current) {
            app->pop_kbd_idx = i;
            break;
        }
    }
    app->fast_paint.valid = 0;
}

b32 note_history_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    (void)now_sec;
    if (!app || !inp || app->popover != POP_HISTORY || inp->key_count <= 0) return 0;
    NoteTab *tab = note_app_active_tab(app);
    hpop_refresh_cache(tab);

    i32 count = g_note_hist_cache.count;
    f32 z = note_app_effective_scale(app);
    i32 row_h = ui_sc(z, HISTPOP_ROW_H_DP, HISTPOP_ROW_MIN_H);
    i32 view_h = ui_sc(z, HISTPOP_H_DP, HISTPOP_MIN_H) / 2;
    b32 consumed = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            app->focus = FOCUS_EDITOR;
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            if (count > 0) {
                app->pop_kbd_idx = note_pop_step_kbd_idx(app->pop_kbd_idx,
                                                         (k == OS_KEY_DOWN) ? 1 : -1, count);
                note_pop_scroll_to_idx(&app->history_scroll, app->pop_kbd_idx, count,
                                       row_h, view_h, app->scroll_smooth);
                if (out_redraw) *out_redraw = 1;
            }
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
            if (tab && app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count) {
                (void)hpop_jump_to_group(app, tab, g_note_hist_cache.items[app->pop_kbd_idx].group_idx);
                if (out_redraw) *out_redraw = 1;
            }
            return 1;
        }
    }
    return consumed;
}

void note_draw_history_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NoteTab *tab = note_app_active_tab(app);
    hpop_refresh_cache(tab);

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, HISTPOP_PAD_DP, HISTPOP_PAD_MIN);
    i32 gap = ui_sc(z, HISTPOP_GAP_DP, HISTPOP_GAP_MIN);
    i32 row_h = ui_sc(z, HISTPOP_ROW_H_DP, HISTPOP_ROW_MIN_H);
    i32 btn_h = ui_sc(z, HISTPOP_BTN_H_DP, HISTPOP_BTN_MIN_H);
    i32 sb_w = ui_sc(z, HISTPOP_SB_W_DP, HISTPOP_SB_MIN_W);

    i32 pw = i32_min(ui_sc(z, HISTPOP_W_DP, HISTPOP_MIN_W), i32_max(HISTPOP_MIN_W, c->w - HISTPOP_EDGE_PAD));
    i32 ph = i32_min(ui_sc(z, HISTPOP_H_DP, HISTPOP_MIN_H), i32_max(HISTPOP_MIN_H, c->h - HISTPOP_EDGE_PAD));
    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect pop_rect = rect_clamp_in(rect_make((c->w - pw) / 2, (c->h - ph) / 2, pw, ph),
                                  bounds, HISTPOP_CLAMP_M);

    b32 allow = !app->anchors.clicked_chrome_toggle;
    if (allow && !ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y) &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        return;
    }

    UiFrame puf = ui->f;
    puf.allow_input = allow;

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("history_popover"), bounds, UI_WF_NONE);
    draw_rect_fill(c, bounds, rgba(0, 0, 0, HISTPOP_SCRIM_A));
    draw_soft_shadow(c, pop_rect, HISTPOP_SHAD_LAY, HISTPOP_SHAD_A);
    draw_rect_fill(c, pop_rect, th->bar_bg);
    draw_rect_outline(c, pop_rect, th->bar_border, 1);

    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(&puf, th, &hdr_r)) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        note_surface_end(c);
        return;
    }
    Str htitle = str_fmt(&app->frame, "Version History (%d states)", g_note_hist_cache.count);
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, htitle);

    Rect inner = rect_pad(client, pad);
    Rect foot = rect_cut_bottom(&inner, btn_h);
    (void)rect_cut_bottom(&inner, gap);
    draw_rect_fill(c, rect_cut_bottom(&inner, 1), th->bar_border);
    (void)rect_cut_bottom(&inner, gap);

    i32 count = g_note_hist_cache.count;
    if (app->pop_kbd_idx < 0 || app->pop_kbd_idx >= count) app->pop_kbd_idx = 0;

    f32 tot_h = (f32)(i32_max(1, count) * row_h);
    Rect list_sb = {0};
    b32 need_sb = 0;
    UiFrame list_f = {0};
    if (note_pop_begin_scroll_list(ui, &puf, &inner, tot_h, sb_w, allow,
                                   &app->history_scroll, &list_sb, &need_sb, &list_f)) {
        Rect list_r = inner;
        canvas_push_clip(c, list_r);
        Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->history_scroll.cur_y, list_r.w, (i32)tot_h);
        for (i32 i = 0; i < count; ++i) {
            Rect rr = rect_cut_top(&row_rem, row_h);
            if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
            const NoteHistoryItem *it = &g_note_hist_cache.items[i];
            Str lbl = hpop_format_label(&app->frame, it);
            Str meta = hpop_format_meta(&app->frame, it, ui->now_sec);
            b32 is_sel = (i == app->pop_kbd_idx) ? 1 : 0;
            if (ui_list_row(&list_f, rr, lbl, meta, f12, is_sel, allow).clicked) {
                app->pop_kbd_idx = i;
                *ui->f.needs_redraw = 1;
            }
        }
        canvas_pop_clip(c);
        if (need_sb) ui_scrollbar(&puf, list_sb, tot_h, (f32)list_r.h, &app->history_scroll);
    }

    b32 has_pick = (tab && count > 0 && app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count) ? 1 : 0;
    const NoteHistoryItem *sel_it = has_pick ? &g_note_hist_cache.items[app->pop_kbd_idx] : 0;
    b32 can_act = (sel_it && !sel_it->is_current) ? 1 : 0;

    i32 bpad = ui_sc(z, HISTPOP_BTN_PAD_DP, HISTPOP_BTN_PAD_MIN);
    Str s_jump = STR("Jump to Version");
    Str s_cmp = STR("Compare with Current");
    i32 w_jump = os_text_width(OS_FONT_BOLD, f12, s_jump) + bpad * 2;
    i32 w_cmp = os_text_width(OS_FONT_REGULAR, f12, s_cmp) + bpad * 2;

    Rect r_jump = rect_cut_right(&foot, w_jump);
    (void)rect_cut_right(&foot, gap);
    Rect r_cmp = rect_cut_right(&foot, w_cmp);

    if (ui_button(&puf, r_jump, s_jump, f12, can_act, can_act, 1, 0).clicked && sel_it) {
        (void)hpop_jump_to_group(app, tab, sel_it->group_idx);
        *ui->f.needs_redraw = 1;
    } else if (ui_button(&puf, r_cmp, s_cmp, f12, can_act, 0, 0, 0).clicked && sel_it) {
        (void)hpop_compare_with_current(app, app->active_tab, sel_it->group_idx);
        *ui->f.needs_redraw = 1;
    }

    note_surface_end(c);
}
