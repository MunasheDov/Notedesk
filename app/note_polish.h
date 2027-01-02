#pragma once

/*
 * app/note_polish.h — External File Change Detection, Reopen Closed Tab Stack,
 * Bounded UTF-8 Word/Char Counters, Bracket Match Highlighting & OS "Open With" (Pure C11).
 *
 * Included by app/note_views.c before app/note_chrome.h and app/note_editor_view.h.
 * Zero libc headers, zero POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_v3_ext.h"
#include "app/note_i18n.h"

enum {
    NPOL_STATS_SCAN_CAP   = 256 * 1024,
    NPOL_STATS_CHUNK_SZ   = 4096,
    NPOL_BRACKET_SCAN_CAP = 16384,
    NPOL_BRACKET_CHUNK_SZ = 4096,
    NPOL_KILO_BIN         = 1024,
    NPOL_MEGA_BIN         = 1024 * 1024,
    NPOL_DEC_BASE         = 10,
    NPOL_DEC_GROUP        = 3,
    NPOL_COMMAS_CAP       = 32,
    NPOL_BRACKET_PAIR_N   = 2,
    NPOL_BRACKET_BG_A     = 88,
    NPOL_BRACKET_EDGE_A   = 185,
    NPOL_BANNER_MIN_H     = 24,
    NPOL_BANNER_MIN_REM_H = 32,
    NPOL_BANNER_STRIPE_W  = 3,
    NPOL_BANNER_TINT_A    = 26,
    NPOL_BANNER_PAD_MIN   = 6,
    NPOL_BANNER_PAD_Y_MIN = 3,
    NPOL_BANNER_GAP_MIN   = 4,
    NPOL_BANNER_BPAD_MIN  = 12,
    NPOL_BANNER_MSG_CAP   = 192,
    NPOL_WC_CMT_OPEN_LEN  = 4,
    NPOL_WC_CMT_DASH_N    = 2,
};

static const f32 NPOL_BANNER_H_DP     = 30.0f;
static const f32 NPOL_BANNER_PAD_X_DP = 10.0f;
static const f32 NPOL_BANNER_PAD_Y_DP = 4.0f;
static const f32 NPOL_BANNER_GAP_DP   = 6.0f;
static const f32 NPOL_BANNER_BPAD_DP  = 16.0f;
static const f64 NPOL_EXT_POLL_SEC    = 2.0;

static const char *const kNoteOpenWithExts[] = {
    "txt", "md", "markdown", "csv", "tsv", "odin", "toml",
    "c", "h", "cpp", "hpp", "py", "rs", "go", "js", "ts",
    "json", "ini", "cfg", "yaml", "yml", "sh", "sql",
    "html", "css", "lua", "zig", "log",
    "rtf", "docx", "odt", "doc", "xlsx", "ods", "epub",
    "org", "adoc", "rst", "tex",
    "db", "sqlite", "sqlite3",
};

/* ---- External File Change Detection & Reload ---- */

static b32 note_app_reload_tab_idx(NoteApp *app, i32 idx, b32 preserve_view) {
    if (!app || !app->tabs || idx < 0 || idx >= app->tab_count) return 0;
    NoteTab *t = &app->tabs[idx];
    if (t->is_scratch || !t->path[0]) return 0;
    if (t->missing_file) return note_tab_heal_missing_file(app, idx);

    i64 saved_cursor = t->doc.cursor;
    i64 saved_top_line = t->top_line;
    i32 saved_top_sub = t->top_subrow;
    i32 saved_scroll_x = t->scroll_x;
    NoteDocEditFn saved_on_edit = t->doc.on_edit;
    NoteDocSwapFn saved_on_swap = t->doc.on_swap;
    void *saved_ctx = t->doc.on_edit_ctx;

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTab *tmp = arena_new(scratch.arena, NoteTab);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    doc_init(&tmp->doc);
    cstr_copy_cstr(tmp->path, (isize)sizeof(tmp->path), t->path);
    i32 prev_ovl = app->overlay_count;
    b32 ok = note_codec_open_into_tab(app, tmp, t->path, err, ERR_CAP);
    if (!ok) {
        note_tab_free_sqlite(tmp);
        note_asset_store_free(&tmp->assets);
        note_sheet_book_free(&tmp->sheets);
        doc_free(&tmp->doc);
        note_app_set_status_fmt(app, "Reload failed: %s", err[0] ? err : t->display_title);
        scratch_end(scratch);
        return 0;
    }
    for (i32 oi = prev_ovl; app->overlays && oi < app->overlay_count; ++oi) {
        if (tab_h_is_nil(app->overlays[oi].tab)) app->overlays[oi].tab = tab_h_from_idx0(idx);
    }

    b32 undoable_ok = 0;
    if (t->codec_id == CODEC_ID_RAW_TEXT && tmp->codec_id == CODEC_ID_RAW_TEXT &&
        !t->doc.is_binary && !tmp->doc.is_binary &&
        (t->doc.dirty || t->doc.edit_gen > 0) &&
        tmp->doc.total_bytes <= (i64)NOTE_SYNC_INDEX_LIMIT &&
        t->doc.total_bytes <= (i64)NOTE_SYNC_INDEX_LIMIT) {
        i64 new_len = tmp->doc.total_bytes;
        u8 *new_buf = (new_len > 0) ? (u8 *)os_mem_alloc((usize)new_len) : 0;
        if (new_len == 0 || new_buf) {
            i64 got = (new_len > 0) ? doc_read_bytes(&tmp->doc, 0, new_buf, new_len) : 0;
            i64 cur_after = preserve_view ? i64_clamp(0, saved_cursor, got) : 0;
            b32 rep_ok = (t->doc.total_bytes > 0 || got > 0)
                             ? doc_replace_range(&t->doc, 0, t->doc.total_bytes,
                                                 str_make(new_buf, (isize)got),
                                                 cur_after, cur_after, 0, app->last_time_sec)
                             : 1;
            os_mem_free(new_buf);
            if (rep_ok) {
                t->doc.eol = tmp->doc.eol;
                t->doc.has_bom = tmp->doc.has_bom;
                doc_mark_clean(&t->doc);
                note_tab_free_sqlite(tmp);
                note_asset_store_free(&tmp->assets);
                note_sheet_book_free(&tmp->sheets);
                doc_free(&tmp->doc);
                undoable_ok = 1;
            }
        }
    }
    if (!undoable_ok) {
        note_tab_free_sqlite(t);
        note_asset_store_free(&t->assets);
        note_sheet_book_free(&t->sheets);
        doc_free(&t->doc);
        t->doc = tmp->doc;
        t->codec_id = tmp->codec_id;
        t->assets = tmp->assets;
        t->sheets = tmp->sheets;
        t->sqlite_view = tmp->sqlite_view;
        if (tmp->codec_id != CODEC_ID_RAW_TEXT) {
            t->word_mode = tmp->word_mode;
            t->md_wysiwyg = tmp->md_wysiwyg;
            t->lang = tmp->lang;
            t->lang_manual = tmp->lang_manual;
        }
        t->doc.on_edit = saved_on_edit;
        t->doc.on_swap = saved_on_swap;
        t->doc.on_edit_ctx = saved_ctx;
    }

    if (preserve_view) {
        i64 clamped_cur = i64_clamp(0, saved_cursor, t->doc.total_bytes);
        t->doc.cursor = clamped_cur;
        t->doc.sel_anchor = clamped_cur;
        t->doc.has_sel = 0;
        i64 max_ln = i64_max(0, doc_total_lines(&t->doc) - 1);
        t->top_line = i64_clamp(0, saved_top_line, max_ln);
        t->top_subrow = (t->top_line == saved_top_line) ? i32_max(0, saved_top_sub) : 0;
        t->scroll_x = i32_max(0, saved_scroll_x);
    } else {
        t->doc.cursor = 0;
        t->doc.sel_anchor = 0;
        t->doc.has_sel = 0;
        t->top_line = 0;
        t->top_subrow = 0;
        t->scroll_x = 0;
    }

    t->scroll_px_off = 0.0f;
    t->scroll_rem_px = 0.0f;
    t->scroll_vel_px = 0.0f;
    t->max_scroll_valid = 0;
    t->preferred_x_px = IDX_NONE;
    t->sel_stat_gen = 0;
    t->brk_cache_gen = 0;
    note_tab_free_diff_snaps(t);
    note_tab_free_md_tbl_edit(t);

    t->disk_mtime_sec = os_fs_mtime_sec(t->path);
    t->disk_changed_warned = 0;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)t->v3_ext;
    if (ext) {
        ext->disk_deleted = 0;
        ext->recovery_active = 0;
        ext->disk_stat_init = 0;
    }
    note_app_refresh_tab_meta(app, t);
    note_tab_sync_view_id(t);
    app->fast_paint.valid = 0;
    app->find_query_hash = 0;
    scratch_end(scratch);
    return 1;
}

#include "app/note_fs_watch.h"

void note_app_check_external_changes(NoteApp *app, f64 now_sec) {
    (void)now_sec;
    if (!app || !app->tabs || app->tab_count <= 0) return;
    for (i32 i = 0; i < app->tab_count; ++i) {
        nfs_check_tab(app, i);
    }
}

void note_app_poll_external_changes(NoteApp *app, f64 now_sec) {
    if (!app || !app->tabs || app->tab_count <= 0 || app->skip_bg_in_render) return;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return;
    if (v3->next_ext_check_sec > 0.0 && now_sec < v3->next_ext_check_sec) return;
    v3->next_ext_check_sec = now_sec + NPOL_EXT_POLL_SEC;
    note_app_check_external_changes(app, now_sec);
}

b32 note_app_reload_active_tab(NoteApp *app) {
    if (!app || !app->tabs || app->active_tab < 0 || app->active_tab >= app->tab_count) return 0;
    NoteTab *t = &app->tabs[app->active_tab];
    if (t->is_scratch || t->is_diff || t->is_virtual_doc || !t->path[0]) {
        note_app_set_status(app, "Cannot reload unsaved scratch tab");
        return 0;
    }
    if (!note_app_reload_tab_idx(app, app->active_tab, 1)) return 0;
    note_app_set_status_fmt(app, "Reloaded %s from disk", t->display_title);
    return 1;
}

static void note_polish_on_focus_change(NoteApp *app, b32 focused, f64 now_sec) {
    if (app->prev_focused_state && !focused) {
        NoteTab *t = note_app_active_tab(app);
        if (t) note_undo_break_coalesce(&t->doc);
        if (!app->skip_bg_in_render) note_app_flush_scratches_and_undo(app, now_sec, 1);
    }
    if (!app->prev_focused_state && focused && !app->skip_bg_in_render) {
        note_app_check_external_changes(app, now_sec);
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->next_ext_check_sec = now_sec + NPOL_EXT_POLL_SEC;
    } else if (focused && !app->skip_bg_in_render) {
        note_app_poll_external_changes(app, now_sec);
    }
    app->prev_focused_state = focused ? 1 : 0;
}

/* ---- Top File Notification Banner (Crash Recovery / External Change / Deleted) ---- */

static i32 npol_banner_btn_w(f32 z, i32 fpx, Str lbl) {
    return os_text_width(OS_FONT_REGULAR, fpx, lbl) +
           ui_sc(z, NPOL_BANNER_BPAD_DP, NPOL_BANNER_BPAD_MIN);
}

static b32 npol_banner_btn(NoteUi *ui, Rect *row, i32 fpx, i32 gap, Str lbl, b32 accent) {
    i32 bw = npol_banner_btn_w(ui->f.scale, fpx, lbl);
    if (row->w < bw) return 0;
    Rect br = rect_cut_right(row, bw);
    if (row->w >= gap) (void)rect_cut_right(row, gap);
    return ui_button(&ui->f, br, lbl, fpx, 1, accent, accent, 0).clicked;
}

static Color npol_warn_amber(const ThemePalette *th) {
    enum { NP_LUMA_R = 299, NP_LUMA_G = 587, NP_LUMA_B = 114, NP_LUMA_DIV = 1000, NP_LUMA_LT = 128,
           NP_WARN_DARK_HEX = 0xE89B2Du, NP_WARN_LIGHT_HEX = 0xC26A0Au };
    u32 luma = ((u32)th->bg.r * (u32)NP_LUMA_R + (u32)th->bg.g * (u32)NP_LUMA_G +
                (u32)th->bg.b * (u32)NP_LUMA_B) / (u32)NP_LUMA_DIV;
    return rgb_hex((luma >= (u32)NP_LUMA_LT) ? (u32)NP_WARN_LIGHT_HEX : (u32)NP_WARN_DARK_HEX);
}

static void note_draw_file_banner(NoteUi *ui, NoteTab *tab, Rect *io_pane_r) {
    if (!ui || !ui->app || !tab || !io_pane_r || io_pane_r->w <= 0 || io_pane_r->h <= 0) return;
    const NoteTabV3Ext *ext_ro = note_tab_v3_get(tab);
    b32 is_miss = tab->missing_file ? 1 : 0;
    b32 is_rec = (ext_ro && ext_ro->recovery_active) ? 1 : 0;
    b32 is_chg = tab->disk_changed_warned ? 1 : 0;
    b32 is_ren = (ext_ro && ext_ro->disk_renamed && ext_ro->disk_renamed_path[0]) ? 1 : 0;
    b32 is_del = (ext_ro && ext_ro->disk_deleted) ? 1 : 0;
    b32 is_ro  = (ext_ro && ext_ro->disk_readonly && !ext_ro->disk_readonly_dismissed) ? 1 : 0;
    if (!is_miss && !is_rec && !is_chg && !is_ren && !is_del && !is_ro) return;

    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 bar_h = ui_sc(z, NPOL_BANNER_H_DP, NPOL_BANNER_MIN_H);
    if (io_pane_r->h < bar_h + NPOL_BANNER_MIN_REM_H) return;

    Rect bar = rect_cut_top(io_pane_r, bar_h);
    Color accent = (is_miss || is_ren || is_ro) ? npol_warn_amber(th) : (is_del ? th->danger_fg : th->accent_bg);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    i32 pad_x = ui_sc(z, NPOL_BANNER_PAD_X_DP, NPOL_BANNER_PAD_MIN);
    i32 pad_y = ui_sc(z, NPOL_BANNER_PAD_Y_DP, NPOL_BANNER_PAD_Y_MIN);
    i32 gap_s = ui_sc(z, NPOL_BANNER_GAP_DP, NPOL_BANNER_GAP_MIN);

    i32 tab_idx = IDX_NONE;
    if (app->tabs) {
        for (i32 i = 0; i < app->tab_count; ++i) {
            if (&app->tabs[i] == tab) {
                tab_idx = i;
                break;
            }
        }
    }

    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("file_banner"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, bar, rgba(accent.r, accent.g, accent.b, NPOL_BANNER_TINT_A));
    draw_rect_fill(c, rect_get_left(bar, NPOL_BANNER_STRIPE_W), accent);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);

    Rect inner = rect_make(bar.x + NPOL_BANNER_STRIPE_W, bar.y,
                           i32_max(0, bar.w - NPOL_BANNER_STRIPE_W), i32_max(1, bar.h - 1));
    Rect row = rect_pad_xy(inner, pad_x, pad_y);

    Str msg = STR_EMPTY;
    b32 close_missing = 0;
    if (is_miss) {
        msg = str_fmt(&app->frame, "Missing file: %s \xE2\x80\x94 auto-reloads when restored",
                      tab->path[0] ? tab->path : tab->display_title);
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Close Tab")), 0)) {
            close_missing = 1;
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Locate\xE2\x80\xA6")), 0)) {
            if (tab_idx >= 0) note_app_locate_missing_tab(app, tab_idx);
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Retry")), 1)) {
            if (tab_idx >= 0) (void)note_tab_heal_missing_file(app, tab_idx);
            *ui->f.needs_redraw = 1;
        }
    } else if (is_rec) {
        msg = note_tr(app, STR("Recovered unsaved changes from a previous session"));
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Discard & Reload")), 0)) {
            note_recovery_discard_tab(app, tab);
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Keep")), 1)) {
            note_recovery_clear_tab(app, tab);
            note_app_set_status(app, "Kept recovered changes");
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
    } else if (is_chg) {
        msg = note_tr(app, STR("This file changed on disk"));
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Keep Mine")), 0)) {
            OS_FileInfo fi = {0};
            if (os_fs_stat_ex(tab->path, &fi)) {
                NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
                if (ext) nfs_record_stat(tab, ext, &fi);
            }
            tab->disk_changed_warned = 0;
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Compare")), 0)) {
            if (tab_idx >= 0) (void)note_diff_open_saved(app, tab_idx);
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Reload")), 1)) {
            if (tab_idx == app->active_tab) (void)note_app_reload_active_tab(app);
            else if (tab_idx >= 0) (void)note_app_reload_tab_idx(app, tab_idx, 1);
            *ui->f.needs_redraw = 1;
        }
    } else if (is_ren) {
        msg = str_fmt(&app->frame, "File was renamed or moved to %s", nfs_basename(ext_ro->disk_renamed_path));
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Dismiss")), 0)) {
            NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
            if (ext) {
                ext->disk_renamed = 0;
                ext->disk_renamed_path[0] = 0;
            }
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Save to Old Path")), 0)) {
            if (tab_idx >= 0 && note_app_save_tab(app, tab_idx, 0)) {
                NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
                if (ext) {
                    ext->disk_renamed = 0;
                    ext->disk_renamed_path[0] = 0;
                }
            }
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Follow New Path")), 1)) {
            (void)note_tab_follow_rename(app, tab);
            *ui->f.needs_redraw = 1;
        }
    } else if (is_del) {
        msg = note_tr(app, STR("This file was removed from disk"));
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Dismiss")), 0)) {
            NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
            if (ext) ext->disk_deleted = 0;
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Save Again")), 1)) {
            if (tab_idx >= 0 && note_app_save_tab(app, tab_idx, 0)) {
                NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
                if (ext) ext->disk_deleted = 0;
            }
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
    } else {
        msg = note_tr(app, STR("This file is read-only on disk \xE2\x80\x94 use Save As to save a copy"));
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Dismiss")), 0)) {
            NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
            if (ext) ext->disk_readonly_dismissed = 1;
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
        if (npol_banner_btn(ui, &row, f12, gap_s, note_tr(app, STR("Save As\xE2\x80\xA6")), 1)) {
            if (tab_idx >= 0) (void)note_app_save_tab(app, tab_idx, 1);
            *ui->f.needs_redraw = 1;
        }
    }

    if (row.w > 0 && msg.len > 0) {
        char ell[NPOL_BANNER_MSG_CAP];
        Str fitted = ui_ellipsize_text(msg, OS_FONT_BOLD, f12, row.w, ell, (isize)sizeof(ell));
        if (fitted.len > 0) {
            draw_text(c, OS_FONT_BOLD, f12, row.x, row.y + (row.h - fm12.line_height) / 2,
                      fitted, th->text);
        }
    }
    note_surface_end(c);
    if (close_missing && tab_idx >= 0 && tab_idx < app->tab_count) {
        note_app_close_tab(app, tab_idx, 1);
    }
}

/* ---- Reopen Closed Tab (LIFO Stack, Max NOTE_MAX_CLOSED_TABS) ---- */

void note_app_record_closed_tab(NoteApp *app, const NoteTab *t) {
    if (!app || !t || !t->path[0]) return;
    if (t->is_scratch && !t->scratch_has_file) return;
    if (!app->closed_tabs) {
        app->closed_tabs = arena_push(&app->perm, NoteClosedTab, NOTE_MAX_CLOSED_TABS);
        if (!app->closed_tabs) return;
    }

    i32 dup_idx = IDX_NONE;
    for (i32 i = 0; i < app->closed_tab_count && i < NOTE_MAX_CLOSED_TABS; ++i) {
        if (cstr_eq(app->closed_tabs[i].path, t->path)) {
            dup_idx = i;
            break;
        }
    }
    i32 shift_n = (dup_idx >= 0) ? dup_idx : i32_min(app->closed_tab_count, NOTE_MAX_CLOSED_TABS - 1);
    if (shift_n > 0) mem_move(&app->closed_tabs[1], &app->closed_tabs[0], (usize)shift_n * sizeof(NoteClosedTab));
    if (dup_idx < 0) app->closed_tab_count = shift_n + 1;

    NoteClosedTab *slot = &app->closed_tabs[0];
    mem_zero(slot, sizeof(*slot));
    cstr_copy_cstr(slot->path, (isize)sizeof(slot->path), t->path);
    slot->is_scratch = t->is_scratch ? 1 : 0;
    slot->cursor = t->doc.cursor;
    slot->top_line = t->top_line;
    slot->md_wysiwyg = t->md_wysiwyg ? 1 : 0;
    slot->lang = (u8)t->lang;
    slot->lang_manual = t->lang_manual ? 1u : 0u;
}

b32 note_app_reopen_closed_tab(NoteApp *app) {
    if (!app) return 0;
    if (!app->closed_tabs || app->closed_tab_count <= 0) {
        note_app_set_status(app, "No recently closed tabs");
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteClosedTab *item = arena_new(scratch.arena, NoteClosedTab);
    *item = app->closed_tabs[0];

    i32 rem = app->closed_tab_count - 1;
    if (rem > 0) mem_move(&app->closed_tabs[0], &app->closed_tabs[1], (usize)rem * sizeof(NoteClosedTab));
    app->closed_tab_count = rem;
    mem_zero(&app->closed_tabs[rem], sizeof(NoteClosedTab));

    i32 idx = note_app_open_path_ex(app, item->path, item->is_scratch, 0);
    if (idx < 0 || idx >= app->tab_count) {
        scratch_end(scratch);
        return 0;
    }

    NoteTab *t = &app->tabs[idx];
    i64 cur = i64_clamp(0, item->cursor, t->doc.total_bytes);
    t->doc.cursor = cur;
    t->doc.sel_anchor = cur;
    t->doc.has_sel = 0;
    i64 max_ln = i64_max(0, doc_total_lines(&t->doc) - 1);
    t->top_line = i64_clamp(0, item->top_line, max_ln);
    t->top_subrow = 0;
    t->scroll_px_off = 0.0f;
    t->scroll_rem_px = 0.0f;
    t->scroll_vel_px = 0.0f;
    if (item->lang_manual && item->lang < (u8)SYN_LANG_COUNT) {
        t->lang = (SynLang)item->lang;
        t->lang_manual = 1;
        t->custom_lang_id = 0;
        note_tab_free_syn_cache(t);
        note_doc_mode_sync(t);
    }
    if (syn_lang_has_wysiwyg(t->lang)) {
        t->md_wysiwyg = item->md_wysiwyg ? 1 : 0;
        note_tab_sync_view_id(t);
    }
    app->fast_paint.valid = 0;
    scratch_end(scratch);
    return 1;
}

/* ---- Bounded UTF-8 Word & Character Counters & Status Formatters ---- */

static inline b32 note_polish_is_word_byte(u8 b) {
    return (ascii_is_alnum(b) || b == '_' || b >= (u8)UTF8_ASCII_LIMIT) ? 1 : 0;
}

static inline void note_wc_step_byte(u8 b, i64 *io_chars, i64 *io_words, b32 *io_in_word) {
    if ((b & (u8)UTF8_CONT_MASK) != (u8)UTF8_CONT_TAG) {
        (*io_chars)++;
        b32 is_w = note_polish_is_word_byte(b);
        if (is_w && !*io_in_word) (*io_words)++;
        *io_in_word = is_w;
    }
}

static void note_count_utf8_words_chars_ex(const NoteDoc *doc, i64 lo, i64 hi, b32 strip_html_cmt,
                                           i64 *out_chars, i64 *out_words, b32 *out_approx) {
    static const u8 kCmtOpen[NPOL_WC_CMT_OPEN_LEN] = { '<', '!', '-', '-' };
    if (out_chars) *out_chars = 0;
    if (out_words) *out_words = 0;
    if (out_approx) *out_approx = 0;
    if (!doc || hi <= lo) return;
    lo = i64_clamp(0, lo, doc->total_bytes);
    hi = i64_clamp(lo, hi, doc->total_bytes);
    i64 span = hi - lo;
    if (span <= 0) return;
    if (span > (i64)NPOL_STATS_SCAN_CAP) {
        if (out_approx) *out_approx = 1;
        if (out_chars) *out_chars = span;
        return;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, NPOL_STATS_CHUNK_SZ);
    i64 chars = 0, words = 0, cmt_chars = 0, cmt_words = 0;
    b32 in_word = 0, cmt_in_word = 0, in_cmt = 0;
    i32 open_m = 0, close_m = 0;
    for (i64 pos = lo; pos < hi;) {
        i64 got = doc_read_bytes(doc, pos, buf, i64_min((i64)NPOL_STATS_CHUNK_SZ, hi - pos));
        if (got <= 0) break;
        for (i64 i = 0; i < got; ++i) {
            u8 b = buf[i];
            if (!strip_html_cmt) {
                note_wc_step_byte(b, &chars, &words, &in_word);
                continue;
            }
            if (in_cmt) {
                note_wc_step_byte(b, &cmt_chars, &cmt_words, &cmt_in_word);
                if (b == '-') {
                    if (close_m < NPOL_WC_CMT_DASH_N) close_m++;
                } else if (b == '>' && close_m == NPOL_WC_CMT_DASH_N) {
                    in_cmt = 0;
                    close_m = 0;
                    cmt_chars = 0;
                    cmt_words = 0;
                    cmt_in_word = 0;
                    in_word = 0;
                } else {
                    close_m = 0;
                }
                continue;
            }
            if (b == kCmtOpen[open_m]) {
                if (++open_m == NPOL_WC_CMT_OPEN_LEN) {
                    in_cmt = 1;
                    open_m = 0;
                    close_m = 0;
                    cmt_chars = NPOL_WC_CMT_OPEN_LEN;
                    cmt_words = 0;
                    cmt_in_word = 0;
                    in_word = 0;
                }
                continue;
            }
            if (open_m > 0) {
                chars += (i64)open_m;
                open_m = 0;
                in_word = 0;
                if (b == kCmtOpen[0]) {
                    open_m = 1;
                    continue;
                }
            }
            note_wc_step_byte(b, &chars, &words, &in_word);
        }
        pos += got;
    }
    scratch_end(scratch);
    if (in_cmt) {
        chars += cmt_chars;
        words += cmt_words;
    } else if (open_m > 0) {
        chars += (i64)open_m;
    }
    if (out_chars) *out_chars = chars;
    if (out_words) *out_words = words;
}

static void note_count_utf8_words_chars(const NoteDoc *doc, i64 lo, i64 hi,
                                        i64 *out_chars, i64 *out_words, b32 *out_approx) {
    note_count_utf8_words_chars_ex(doc, lo, hi, 0, out_chars, out_words, out_approx);
}

static Str note_fmt_commas_i64(Arena *a, i64 v) {
    char rev[NPOL_COMMAS_CAP];
    isize rlen = 0;
    u64 mag = (v < 0) ? (u64)(-(v + 1)) + 1ULL : (u64)v;
    i32 grp = 0;
    do {
        if (grp == NPOL_DEC_GROUP && rlen + 1 < NPOL_COMMAS_CAP) {
            rev[rlen++] = ',';
            grp = 0;
        }
        if (rlen + 1 < NPOL_COMMAS_CAP) {
            rev[rlen++] = (char)('0' + (mag % (u64)NPOL_DEC_BASE));
        }
        mag /= (u64)NPOL_DEC_BASE;
        grp++;
    } while (mag > 0);
    if (v < 0 && rlen + 1 < NPOL_COMMAS_CAP) rev[rlen++] = '-';

    char *out = arena_push_raw(a, char, rlen + 1);
    for (isize i = 0; i < rlen; ++i) {
        out[i] = rev[rlen - 1 - i];
    }
    out[rlen] = 0;
    return str_make(out, rlen);
}

static Str note_fmt_bytes_compact(Arena *a, i64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (i64)NPOL_MEGA_BIN) {
        i64 tenths = (bytes * (i64)NPOL_DEC_BASE + (i64)NPOL_MEGA_BIN / 2) / (i64)NPOL_MEGA_BIN;
        return str_fmt(a, "%lld.%lld MB", tenths / (i64)NPOL_DEC_BASE, tenths % (i64)NPOL_DEC_BASE);
    }
    if (bytes >= (i64)NPOL_KILO_BIN) {
        i64 tenths = (bytes * (i64)NPOL_DEC_BASE + (i64)NPOL_KILO_BIN / 2) / (i64)NPOL_KILO_BIN;
        return str_fmt(a, "%lld.%lld KB", tenths / (i64)NPOL_DEC_BASE, tenths % (i64)NPOL_DEC_BASE);
    }
    return str_fmt(a, "%lld B", bytes);
}

static Str note_format_sel_status(Arena *a, NoteTab *tab) {
    if (!a || !tab) return STR_EMPTY;
    if (syn_lang_is_table(tab->lang) && tab->md_wysiwyg && tab->table) return STR_EMPTY;
    i64 lo = 0;
    i64 hi = 0;
    if (!doc_sel_range(&tab->doc, &lo, &hi) || hi <= lo) return STR_EMPTY;

    u64 gen_key = tab->doc.edit_gen + 1ULL;
    if (gen_key == 0ULL) gen_key = 1ULL;
    if (tab->sel_stat_gen == gen_key && tab->sel_stat_lo == lo &&
        tab->sel_stat_hi == hi && tab->sel_stat_buf[0]) {
        return str_from_cstr(tab->sel_stat_buf);
    }

    i64 chars = 0;
    i64 words = 0;
    b32 approx = 0;
    note_count_utf8_words_chars(&tab->doc, lo, hi, &chars, &words, &approx);
    if (approx) {
        Str sz = note_fmt_bytes_compact(a, hi - lo);
        cstr_fmt(tab->sel_stat_buf, (isize)sizeof(tab->sel_stat_buf),
                 "Sel: %.*s", (i32)sz.len, sz.cdata);
    } else {
        Str cs = note_fmt_commas_i64(a, chars);
        Str ws = note_fmt_commas_i64(a, words);
        cstr_fmt(tab->sel_stat_buf, (isize)sizeof(tab->sel_stat_buf),
                 "Sel: %.*s %s (%.*s %s)",
                 (i32)cs.len, cs.cdata, chars == 1 ? "char" : "chars",
                 (i32)ws.len, ws.cdata, words == 1 ? "word" : "words");
    }
    tab->sel_stat_gen = gen_key;
    tab->sel_stat_lo = lo;
    tab->sel_stat_hi = hi;
    return str_from_cstr(tab->sel_stat_buf);
}

static void note_cached_doc_stats_ex(const NoteTab *tab, b32 strip_html_cmt,
                                     i64 *out_chars, i64 *out_words, b32 *out_approx) {
    static u64 s_uid = 0, s_gen = 0;
    static i64 s_bytes = -1, s_chars = 0, s_words = 0;
    static b32 s_approx = 0, s_strip = 0;
    if (!tab) return;
    b32 strip = strip_html_cmt ? 1 : 0;
    if (s_uid != tab->tab_uid || s_gen != tab->doc.edit_gen ||
        s_bytes != tab->doc.total_bytes || s_strip != strip) {
        note_count_utf8_words_chars_ex(&tab->doc, 0, tab->doc.total_bytes, strip,
                                       &s_chars, &s_words, &s_approx);
        s_uid = tab->tab_uid;
        s_gen = tab->doc.edit_gen;
        s_bytes = tab->doc.total_bytes;
        s_strip = strip;
    }
    if (out_chars) *out_chars = s_chars;
    if (out_words) *out_words = s_words;
    if (out_approx) *out_approx = s_approx;
}

static void note_cached_doc_stats(const NoteTab *tab, i64 *out_chars, i64 *out_words, b32 *out_approx) {
    note_cached_doc_stats_ex(tab, 0, out_chars, out_words, out_approx);
}

static Str note_format_doc_stats_tooltip(Arena *a, const NoteTab *tab) {
    if (!a || !tab) return STR_EMPTY;
    i64 lines = doc_total_lines(&tab->doc);
    Str ls = note_fmt_commas_i64(a, lines);
    i64 chars = 0, words = 0;
    b32 approx = 0;
    note_cached_doc_stats(tab, &chars, &words, &approx);
    if (approx || tab->doc.is_binary) {
        Str sz = note_fmt_bytes_compact(a, tab->doc.total_bytes);
        return str_fmt(a, "%.*s %s \xC2\xB7 %.*s",
                       (i32)ls.len, ls.cdata, lines == 1 ? "line" : "lines",
                       (i32)sz.len, sz.cdata);
    }
    Str ws = note_fmt_commas_i64(a, words);
    Str cs = note_fmt_commas_i64(a, chars);
    return str_fmt(a, "%.*s %s \xC2\xB7 %.*s %s \xC2\xB7 %.*s %s",
                   (i32)ls.len, ls.cdata, lines == 1 ? "line" : "lines",
                   (i32)ws.len, ws.cdata, words == 1 ? "word" : "words",
                   (i32)cs.len, cs.cdata, chars == 1 ? "char" : "chars");
}

static Str note_format_status_pos(Arena *a, const NoteTab *tab) {
    if (syn_lang_is_table(tab->lang) && tab->md_wysiwyg && tab->table) {
        i64 r_cnt = i64_abs(tab->table->cur_row - tab->table->sel_anchor_row) + 1;
        i32 c_cnt = i32_abs(tab->table->cur_col - tab->table->sel_anchor_col) + 1;
        return (r_cnt > 1 || c_cnt > 1)
                   ? str_fmt(a, "%lld\xC3\x97%d sel", r_cnt, c_cnt)
                   : str_fmt(a, "Row %lld, Col %d", tab->table->cur_row + 1, tab->table->cur_col + 1);
    }
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1;
    i64 cur_col = doc_col_from_offset(&tab->doc, tab->doc.cursor) + 1;
    return str_fmt(a, "Ln %lld, Col %lld", cur_ln, cur_col);
}

static Str note_format_status_left(const NoteApp *app, const NoteTab *tab, f64 now_sec) {
    if (app->status_msg[0] && (app->status_until_sec <= 0.0 || now_sec <= app->status_until_sec)) {
        return str_from_cstr(app->status_msg);
    }
    if (!tab) return STR_EMPTY;
    if (tab->is_scratch) {
        return tab->scratch_has_file ? STR("Scratch (auto-saved)") : STR("Scratch (unsaved)");
    }
    if (tab->is_virtual_doc && tab->virtual_uri[0]) return str_from_cstr(tab->virtual_uri);
    return str_from_cstr(tab->path);
}

static void note_draw_status_muted(SwCanvas *c, const ThemePalette *th, Rect *row,
                                   i32 gap_s, i32 f11, i32 lh11, i32 pill_pad,
                                   i32 min_left_w, Str lbl) {
    if (lbl.len <= 0) return;
    i32 w = os_text_width(OS_FONT_REGULAR, f11, lbl) + pill_pad;
    if (row->w <= w + min_left_w) return;
    (void)rect_cut_right(row, gap_s);
    Rect r = rect_cut_right(row, w);
    draw_text(c, OS_FONT_REGULAR, f11, r.x + gap_s, r.y + (r.h - lh11) / 2, lbl, th->muted_text);
}

/* ---- Bracket Match Finding & Highlight Rendering ---- */

static b32 note_bracket_partner(u8 ch, u8 *out_match, i32 *out_dir) {
    static const struct { u8 ch; u8 match; i32 dir; } kBrk[] = {
        { '(', ')', 1 }, { '[', ']', 1 }, { '{', '}', 1 },
        { ')', '(', -1 }, { ']', '[', -1 }, { '}', '{', -1 },
    };
    for (isize i = 0; i < countof(kBrk); ++i) {
        if (kBrk[i].ch == ch) {
            *out_match = kBrk[i].match;
            *out_dir = kBrk[i].dir;
            return 1;
        }
    }
    return 0;
}

static b32 note_bracket_scan(const NoteDoc *doc, i64 start_off, u8 open_ch,
                             u8 match_ch, i32 dir, i64 *out_match_off) {
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, NPOL_BRACKET_CHUNK_SZ);
    i32 depth = 1;

    if (dir > 0) {
        i64 pos = start_off + 1;
        i64 end = i64_min(doc->total_bytes, start_off + 1 + (i64)NPOL_BRACKET_SCAN_CAP);
        while (pos < end) {
            i64 to_read = i64_min((i64)NPOL_BRACKET_CHUNK_SZ, end - pos);
            i64 got = doc_read_bytes(doc, pos, buf, to_read);
            if (got <= 0) break;
            for (i64 i = 0; i < got; ++i) {
                if (buf[i] == open_ch) {
                    depth++;
                } else if (buf[i] == match_ch) {
                    depth--;
                    if (depth == 0) {
                        *out_match_off = pos + i;
                        scratch_end(scratch);
                        return 1;
                    }
                }
            }
            pos += got;
        }
    } else {
        i64 pos = start_off;
        i64 min_off = i64_max(0, start_off - (i64)NPOL_BRACKET_SCAN_CAP);
        while (pos > min_off) {
            i64 win_start = i64_max(min_off, pos - (i64)NPOL_BRACKET_CHUNK_SZ);
            i64 got = doc_read_bytes(doc, win_start, buf, pos - win_start);
            if (got <= 0) break;
            for (i64 i = got - 1; i >= 0; --i) {
                if (buf[i] == open_ch) {
                    depth++;
                } else if (buf[i] == match_ch) {
                    depth--;
                    if (depth == 0) {
                        *out_match_off = win_start + i;
                        scratch_end(scratch);
                        return 1;
                    }
                }
            }
            pos = win_start;
        }
    }

    scratch_end(scratch);
    return 0;
}

b32 note_find_matching_bracket(const NoteDoc *doc, i64 cursor, i64 *out_a, i64 *out_b) {
    if (out_a) *out_a = 0;
    if (out_b) *out_b = 0;
    if (!doc || doc->total_bytes <= 1 || doc->is_binary) return 0;

    cursor = i64_clamp(0, cursor, doc->total_bytes);
    u8 b_prev = (cursor > 0) ? doc_byte_at(doc, cursor - 1) : 0;
    u8 b_at = (cursor < doc->total_bytes) ? doc_byte_at(doc, cursor) : 0;

    u8 pm = 0;
    u8 am = 0;
    i32 pdir = 0;
    i32 adir = 0;
    b32 prev_ok = (cursor > 0) ? note_bracket_partner(b_prev, &pm, &pdir) : 0;
    b32 at_ok = (cursor < doc->total_bytes) ? note_bracket_partner(b_at, &am, &adir) : 0;
    if (!prev_ok && !at_ok) return 0;

    i64 cand_off[NPOL_BRACKET_PAIR_N];
    u8 cand_ch[NPOL_BRACKET_PAIR_N];
    u8 cand_m[NPOL_BRACKET_PAIR_N];
    i32 cand_dir[NPOL_BRACKET_PAIR_N];
    i32 ncand = 0;

    b32 prefer_prev = prev_ok && (pdir < 0 || !at_ok);
    if (prefer_prev) {
        cand_off[ncand] = cursor - 1;
        cand_ch[ncand] = b_prev;
        cand_m[ncand] = pm;
        cand_dir[ncand++] = pdir;
        if (at_ok) {
            cand_off[ncand] = cursor;
            cand_ch[ncand] = b_at;
            cand_m[ncand] = am;
            cand_dir[ncand++] = adir;
        }
    } else {
        cand_off[ncand] = cursor;
        cand_ch[ncand] = b_at;
        cand_m[ncand] = am;
        cand_dir[ncand++] = adir;
        if (prev_ok) {
            cand_off[ncand] = cursor - 1;
            cand_ch[ncand] = b_prev;
            cand_m[ncand] = pm;
            cand_dir[ncand++] = pdir;
        }
    }

    for (i32 ci = 0; ci < ncand; ++ci) {
        i64 moff = 0;
        if (note_bracket_scan(doc, cand_off[ci], cand_ch[ci], cand_m[ci], cand_dir[ci], &moff)) {
            if (out_a) *out_a = i64_min(cand_off[ci], moff);
            if (out_b) *out_b = i64_max(cand_off[ci], moff);
            return 1;
        }
    }
    return 0;
}

static b32 note_draw_bracket_match_row(const NoteApp *app, const NoteTab *tab, SwCanvas *c, const ThemePalette *th,
                                       Str lstr, i64 line_doc_start, i32 seg_start, i32 seg_end,
                                       i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 eff_tab_w) {
    if (!app || !app->has_bracket_match) return 0;
    i64 offs[NPOL_BRACKET_PAIR_N] = { app->bracket_a_off, app->bracket_b_off };
    i64 row_lo = line_doc_start + (i64)seg_start;
    i64 row_hi = line_doc_start + (i64)seg_end;
    b32 hit = 0;
    Color bg = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NPOL_BRACKET_BG_A);
    Color edge = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NPOL_BRACKET_EDGE_A);

    for (i32 bi = 0; bi < NPOL_BRACKET_PAIR_N; ++bi) {
        i64 bo = offs[bi];
        if (bo < row_lo || bo >= row_hi) continue;
        i32 rel = (i32)(bo - line_doc_start);
        if (rel < seg_start || rel >= seg_end) continue;
        i32 x0 = base_x + note_measure_span_px(lstr, seg_start, rel, 0, editor_tab_font_style(tab), fpx, eff_tab_w);
        i32 x1 = base_x + note_measure_span_px(lstr, seg_start, rel + 1, 0, editor_tab_font_style(tab), fpx, eff_tab_w);
        Rect br = rect_make(x0, row_y, i32_max(2, x1 - x0), lh);
        draw_rect_fill(c, br, bg);
        draw_rect_outline(c, br, edge, 1);
        hit = 1;
    }
    return hit;
}

static b32 note_tab_matching_bracket(NoteTab *tab, i64 *out_a, i64 *out_b) {
    if (out_a) *out_a = 0;
    if (out_b) *out_b = 0;
    if (!tab || tab->doc.is_binary) return 0;
    u64 gen_key = tab->doc.edit_gen + 1ULL;
    if (gen_key == 0ULL) gen_key = 1ULL;
    if (tab->brk_cache_gen != gen_key || tab->brk_cache_cur != tab->doc.cursor) {
        i64 ba = 0;
        i64 bb = 0;
        tab->brk_cache_has = note_find_matching_bracket(&tab->doc, tab->doc.cursor, &ba, &bb);
        tab->brk_cache_a = ba;
        tab->brk_cache_b = bb;
        tab->brk_cache_gen = gen_key;
        tab->brk_cache_cur = tab->doc.cursor;
    }
    if (tab->brk_cache_has) {
        if (out_a) *out_a = tab->brk_cache_a;
        if (out_b) *out_b = tab->brk_cache_b;
    }
    return tab->brk_cache_has;
}

static b32 note_polish_fast_paint_blocked(const NoteApp *app, NoteTab *tab) {
    if (app->has_bracket_match) return 1;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (v3 && v3->incoming_tab_active) return 1;
    if (tab) {
        const NoteTabV3Ext *ext = note_tab_v3_get(tab);
        if (tab->missing_file || tab->disk_changed_warned ||
            (ext && (ext->recovery_active || ext->disk_deleted))) {
            return 1;
        }
        if (note_tab_matching_bracket(tab, 0, 0)) {
            return 1;
        }
    }
    return 0;
}

/* ---- OS "Open With" Registration ---- */

b32 note_app_register_open_with(NoteApp *app, b32 unregister) {
    if (unregister) {
        b32 ok = os_unregister_open_with("NoteDesk", kNoteOpenWithExts, countof(kNoteOpenWithExts));
        if (app) {
            note_app_set_status(app, ok ? "Removed NoteDesk from OS 'Open With'"
                                        : "Failed to remove NoteDesk from OS 'Open With'");
        }
        return ok;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    char *exe = 0;
    u8 *png = 0;
    isize png_len = 0;
    if (!note_os_reg_prepare(app, scratch.arena, &exe, &png, &png_len)) {
        scratch_end(scratch);
        return 0;
    }

    b32 ok = os_register_open_with("NoteDesk", exe, kNoteOpenWithExts,
                                   countof(kNoteOpenWithExts), png, png_len);
    os_mem_free(png);
    scratch_end(scratch);
    if (ok && app) note_named_sess_sync_taskbar(app);

    if (app) {
        note_app_set_status(app, ok ? "Registered NoteDesk in OS 'Open With'"
                                    : "Failed to register NoteDesk in OS 'Open With'");
    }
    return ok;
}
