/*
 * app/note_views.c — Main NoteDesk Input Dispatch, Layout & Frame Rendering (Pure C11).
 * Zero libc headers, zero OS headers.
 */

#define BASE_TEXT_BLEND_IMPL
#include "base/base_prof.h"
#include "app/note_ui.h"
#include "app/note_commands.h"
#include "app/note_menu.h"
#include "app/note_jobs.h"
#include "app/note_v3_ext.h"
#include "app/note_recovery.h"
#include "app/note_async_find.h"
#include "app/note_multicursor.h"
#include "app/note_fold.h"
#include "app/note_spell.h"
#include "app/note_proj_search.h"
#include "app/note_unity_meta.h"
#define NOTE_VIEW_DRV_IMPL
#include "app/note_polish.h"
static inline b32  note_tab_wants_line_numbers(const NoteApp *app, const NoteTab *tab);
static inline void note_tab_toggle_line_numbers(NoteApp *app, NoteTab *tab);
#include "app/note_chrome.h"
#include "app/note_fast_paint.h"
#include "app/note_ime.h"
#include "app/note_toast.h"
#include "app/note_autoscroll.h"
static void note_sync_cursor_horiz(NoteApp *app, NoteTab *tab, i64 cur_ln, b32 center_x);
static void note_table_draw_viewport(NoteUi *ui, NoteTab *tab, Rect ed_r);
static void note_diff_draw_viewport(NoteUi *ui, Rect er);
static i32  note_word_page_margin_px(const NoteApp *app, const NoteTab *tab, i32 avail_w, i32 gutter_w);
static void note_word_draw_sheet_frame(SwCanvas *c, const ThemePalette *th, Rect er, Rect page_r, i32 margin_x);
static void note_gutter_draw_bookmark(SwCanvas *c, const ThemePalette *th, Rect gutter_r, i32 row_y, i32 row_h, f32 dpi);
static i32  note_v3_fold_gutter_extra(const NoteApp *app, const NoteTab *tab);
static b32  note_v3_fold_interact(NoteUi *ui, NoteTab *tab, const void *rows_v, const Str *row_lines, i32 row_count, Rect gutter_r, Rect text_r, i32 base_x, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w);
static void note_v3_draw_fold_gutter(SwCanvas *c, const ThemePalette *th, const OS_Input *inp, b32 hot, const NoteTab *tab, i64 line_idx, Rect gutter_r, i32 row_y, i32 row_h, f32 dpi);
static void note_v3_draw_fold_pill_at(SwCanvas *c, const ThemePalette *th, const OS_Input *inp, b32 hot, const NoteTab *tab, i64 line_idx, i32 end_x, i32 row_y, i32 lh, i32 fpx, f32 dpi);
static b32  note_v3_draw_sel_row(SwCanvas *c, const ThemePalette *th, const NoteTab *tab, Str lstr, i64 line_doc_start, i32 seg_start, i32 seg_end, b32 is_last_subrow, b32 has_sel, i64 sel_lo, i64 sel_hi, i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 eff_tab_w);
static void note_v3_draw_row_decor(NoteApp *app, const NoteTab *tab, SwCanvas *c, const ThemePalette *th, const OS_Input *inp, b32 hot, i64 line_idx, Str lstr, i64 line_doc_start, i32 seg_start, i32 seg_end, b32 is_last_subrow, i32 base_x, i32 row_y, i32 text_dy, i32 ascent, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w, i32 caret_w);
static void note_v3_editor_lclick(NoteUi *ui, NoteTab *tab, f32 dpi, b32 has_sel, i64 sel_lo, i64 sel_hi, i64 hit_off, i64 hit_line);
static void note_v3_box_sel_drag(NoteApp *app, NoteTab *tab, const OS_Input *inp, i64 drag_off, b32 has_rows);
static void note_word_apply_page_margins(const NoteApp *app, const NoteTab *tab, Rect *page_r);
#include "app/note_overlays.h"
#include "app/note_minimap.h"
#define NOTE_MD_IMG_IMPL
#include "app/note_editor_view.h"
#include "app/note_editor_nav.h"
#include "app/note_table_view.h"
#include "app/note_diff_view.h"
#define NOTE_PREV_WY_IMPL
#include "app/note_preview.h"
#undef NOTE_PREV_WY_IMPL
#include "app/note_views_dock.h"
#include "app/note_unity_view.h"
#include "app/note_views_ext.h"
#include "app/note_a11y.h"

enum {
    NV_MIN_TAB_H        = 22,  NV_MIN_TOOL_H       = 22,  NV_MIN_FIND_H      = 24,  NV_MIN_STATUS_H   = 18,
    NV_INDEX_BUDGET_MB  = 2,   NV_PAGE_MIN_LINES   = 5,   NV_SEL_PREFILL_MAX = 128, NV_TEXT_MIN_W     = 40,
    NV_HSCROLL_MARG_DIV = 3,
};

static const f32 NV_HZ_MIN      = 24.0f;
static const f32 NV_HZ_MAX      = 480.0f;
static const f32 NV_DT_SNAP_LO  = 0.72f;
static const f32 NV_DT_SNAP_HI  = 1.28f;
static const f32 NV_DT_MIN      = 0.002f;
static const f32 NV_DT_MAX      = 0.034f;
static const f32 NV_DT_MAX_MULT = 2.0f;
static const f32 NV_IDLE_DT_CUT = 0.12f;

void note_app_open_find(NoteApp *app, b32 with_replace) {
    if (!app) return;
    note_app_close_popover(app, 1);
    app->goto_open = 0;
    app->find_open = 1;
    if (with_replace) app->replace_open = 1;
    note_search_prefill_from_sel(app, &app->find_box, NV_SEL_PREFILL_MAX);
    textbox_select_all(&app->find_box);
    app->focus = FOCUS_FIND;
}

void note_app_open_goto(NoteApp *app) {
    if (!app) return;
    note_app_close_popover(app, 1);
    app->find_open = 0;
    app->replace_open = 0;
    app->goto_open = 1;
    textbox_clear(&app->goto_box);
    app->focus = FOCUS_GOTO;
}

static void note_sync_cursor_horiz(NoteApp *app, NoteTab *tab, i64 cur_ln, b32 center_x) {
    if (note_tab_effective_word_wrap(app, tab)) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 lstart = 0;
    i64 lfull = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
    i32 rel = (i32)i64_clamp(0, tab->doc.cursor - lstart, lread);
    i32 fpx = editor_font_px(app);
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    OS_FontStyle fstyle = editor_tab_font_style(tab);
    i32 cx = note_measure_span_px(str_make(lbuf, (isize)lread), 0, rel, 0, fstyle, fpx, eff_tw);
    i32 text_pad_x = editor_text_pad_x(app);
    i32 text_w = i32_max(NV_TEXT_MIN_W, editor_compute_wrap_w(app, tab));
    i32 char_w = i32_max(NE_MIN_DIGIT_W, os_text_width(fstyle, fpx, STR("M")));
    i32 margin = i32_min(text_w / NV_HSCROLL_MARG_DIV, i32_max(text_pad_x * 2, char_w * 2));
    b32 keep_h = (tab->preferred_x_px >= 0 && tab->scroll_x > 0 &&
                  tab->preferred_x_px >= tab->scroll_x && tab->preferred_x_px < tab->scroll_x + text_w);
    if (center_x) {
        if (cx - tab->scroll_x > text_w - margin || cx < tab->scroll_x + margin) tab->scroll_x = i32_max(0, cx - text_w / 2);
    } else if (cx - tab->scroll_x > text_w - margin) tab->scroll_x = i32_max(0, cx - (text_w - margin));
    else if (!keep_h && tab->scroll_x > 0 && cx < tab->scroll_x + margin) tab->scroll_x = (cx < text_w / 2) ? 0 : i32_max(0, cx - margin);
    scratch_end(scratch);
}
void note_app_ensure_cursor_visible(NoteApp *app, NoteTab *tab) {
    if (!app || !tab) return;
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    note_fold_reveal_line(tab, cur_ln);
    if (note_word_is_page_mode(tab)) {
        NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
        if (ext) ext->word_page_center_req = 1;
        return;
    }
    editor_ensure_cursor_visible_visual(app, tab, cur_ln);
    note_sync_cursor_horiz(app, tab, cur_ln, 0);
}

void note_app_center_cursor(NoteApp *app, NoteTab *tab) {
    if (!app || !tab) return;
    tab->preferred_x_px = IDX_NONE;
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    note_fold_reveal_line(tab, cur_ln);
    if (note_word_is_page_mode(tab)) {
        NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
        if (ext) ext->word_page_center_req = 1;
        return;
    }
    i64 total_lines = doc_total_lines(&tab->doc);
    i32 lh = editor_line_height_for(app, tab);
    i32 text_pad_y = editor_text_pad_y(app);
    i32 ed_h = (app->anchors.editor_rect.h > 0) ? app->anchors.editor_rect.h : app->tw.default_win_h;
    i32 vis = i32_max(1, (ed_h - text_pad_y) / lh);
    i32 half_rows = vis / 2;

    if (tab->table && (tab->view_id == VIEW_TABLE || (tab->md_wysiwyg && syn_lang_is_table(tab->lang)))) {
        NoteTableState *ts = tab->table;
        const NoteDoc *tdoc = note_tbl_doc_const(tab);
        i64 tbl_lines = tdoc ? doc_total_lines(tdoc) : total_lines;
        i64 target_row = i64_clamp(0, cur_ln, i64_max(0, tbl_lines - 1));
        ts->cur_row = target_row;
        ts->sel_anchor_row = target_row;
        ts->sel_anchor_col = ts->cur_col;
        i64 data_rows = ts->has_header ? i64_max(0, tbl_lines - 1) : tbl_lines;
        i64 brow = ts->has_header ? i64_max(0, target_row - 1) : target_row;
        i32 vis_rows = i32_max(1, vis - 1);
        ts->scroll_row = i64_clamp(0, brow - (i64)(vis_rows / 2), i64_max(0, data_rows - (i64)vis_rows));
        ts->scroll_rem_px = 0.0f;
    }

    f32 dpi = editor_dpi(app);
    i32 fpx = editor_font_px(app);
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    i32 wrap_w = editor_compute_wrap_w(app, tab);
    i64 max_top_line = 0;
    i32 max_top_sub = 0;
    if (tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg) editor_calc_max_scroll_md(app, tab, total_lines, i32_max(lh, ed_h - text_pad_y), lh, fpx, dpi, wrap_w, eff_tw, &max_top_line, &max_top_sub);
    else editor_calc_max_scroll(app, tab, total_lines, vis, fpx, wrap_w, eff_tw, &max_top_line, &max_top_sub);

    if (!note_tab_effective_word_wrap(app, tab)) {
        i64 want_top = i64_clamp(0, cur_ln - (i64)half_rows, max_top_line);
        i64 line_diff = want_top - tab->top_line;
        f32 px_diff = (f32)line_diff * (f32)lh - tab->scroll_px_off;
        if (app->scroll_smooth && f32_abs(px_diff) > UI_SCROLL_SETTLE_PX &&
            f32_abs(px_diff) <= UI_SCROLL_MAX_GLIDE) {
            tab->scroll_rem_px = px_diff;
        } else {
            tab->top_line = want_top;
            tab->top_subrow = 0;
            tab->scroll_px_off = 0.0f;
            tab->scroll_rem_px = 0.0f;
            tab->scroll_vel_px = 0.0f;
        }
        note_sync_cursor_horiz(app, tab, cur_ln, 1);
        return;
    }

    /* Word-wrap aware centering: locate cursor subrow and walk back half_rows visual rows */
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(scratch.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    i32 nseg = editor_nav_wrap_active_line(app, tab, str_make(lbuf, (isize)lread),
                                           lh, fpx, dpi, eff_tw, wrap_w, segs);
    i32 rel_cur = (i32)i64_clamp(0, tab->doc.cursor - lstart, lread);
    i32 cur_sub = editor_nav_find_subrow(segs, nseg, rel_cur);
    scratch_end(scratch);

    i64 top_ln = cur_ln;
    i32 top_sub = cur_sub;
    editor_walk_back_subrows(app, tab, cur_ln, cur_sub, half_rows,
                             fpx, wrap_w, eff_tw, &top_ln, &top_sub);
    tab->top_line = top_ln;
    tab->top_subrow = top_sub;
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    editor_clamp_scroll_pos(tab, max_top_line, max_top_sub);
}

b32 note_app_jump_line_col(NoteApp *app, i64 line_1based, i64 col_1based) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return 0;
    i64 tot = doc_total_lines(&tab->doc);
    i64 clamped_ln = i64_clamp(1, line_1based, i64_max(1, tot));
    i64 ls = 0;
    i64 le = 0;
    doc_line_bounds(&tab->doc, clamped_ln - 1, &ls, &le, 0);
    i64 off = ls;
    for (i64 ci = 1; ci < col_1based && off < le; ++ci) {
        off = doc_step_right(&tab->doc, off);
    }
    i64 prev_cur = tab->doc.cursor;
    i64 prev_top = tab->top_line;
    doc_move_cursor(&tab->doc, off, 0);
    note_fold_reveal_line(tab, clamped_ln - 1);
    tab->preferred_x_px = IDX_NONE;
    note_app_center_cursor(app, tab);
    note_tab_hist_record_jump(tab, prev_cur, prev_top, tab->doc.cursor, tab->top_line);
    app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}

b32 note_os_reg_prepare(NoteApp *app, Arena *a, char **out_exe, u8 **out_png, isize *out_png_len) {
    if (out_exe) *out_exe = 0;
    if (out_png) *out_png = 0;
    if (out_png_len) *out_png_len = 0;
    if (!a || !out_exe) return 0;
    char *exe = arena_push(a, char, PATH_CAP);
    if (!exe || !os_get_exe_path(exe, PATH_CAP) || !exe[0]) {
        if (app) note_app_set_status(app, "Could not locate NoteDesk executable");
        return 0;
    }
    *out_exe = exe;
    u8 *png = 0;
    isize png_len = 0;
    isize ic_cnt = 0;
    const OS_IconImage *icons = note_window_icons(&ic_cnt);
    const OS_IconImage *ic = (icons && ic_cnt > 0) ? &icons[ic_cnt - 1] : 0;
    if (ic && ic->argb && ic->w > 0 && ic->h > 0) {
        if (!os_encode_png(ic->argb, ic->w, ic->h, &png, &png_len)) {
            os_mem_free(png);
            png = 0;
            png_len = 0;
        }
    }
    if (out_png) *out_png = png;
    else os_mem_free(png);
    if (out_png_len) *out_png_len = png_len;
    return 1;
}

static void note_mark_scratch_edited(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!tab) return;
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
}

#include "app/note_editor_keys.h"

static b32 note_is_blocking_modal_popover(NotePopoverKind p) {
    return (p == POP_KEYBINDS || p == POP_THEME_STUDIO || p == POP_CONFIRM_CLOSE ||
            p == POP_ABOUT || p == POP_CHANGELOG || p == POP_UPDATER ||
            p == POP_SESSIONS || p == POP_PLUGINS || p == POP_FIRST_RUN) ? 1 : 0;
}

static b32 note_handle_global_shortcuts(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                                        f64 now_sec, b32 *out_redraw) {
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (inp->ime_active && (m & (OS_MOD_CTRL | OS_MOD_ALT)) == 0) continue;
        if (!note_is_blocking_modal_popover(app->popover) &&
            note_menu_process_key(app, k, m, now_sec, out_redraw)) {
            consumed = 1;
            continue;
        }
        if (k == OS_KEY_ESCAPE && app->save_toast.active) {
            app->save_toast.active = 0;
            *out_redraw = 1;
        }
        NoteAppV3State *v3_esc = app->v3_app ? (NoteAppV3State *)app->v3_app : 0;
        if (k == OS_KEY_ESCAPE && v3_esc && v3_esc->tab_list_open) {
            v3_esc->tab_list_open = 0;
            *out_redraw = 1;
            consumed = 1;
            continue;
        }
        if (k == OS_KEY_ESCAPE && app->popover != POP_NONE && app->popover != POP_THEME_STUDIO &&
            app->popover != POP_SESSIONS && app->popover != POP_SESSIONS_QUICK) {
            if (app->popover == POP_HELP) note_help_float_set_open(app, 0, app->help_sheet_tab);
            else note_app_close_popover(app, 1);
            *out_redraw = 1;
            consumed = 1;
            continue;
        }
        if (app->popover == POP_NONE && note_views_ext_escape_dock(app, k, out_redraw)) {
            consumed = 1;
            continue;
        }
        if (app->popover == POP_NONE && k == OS_KEY_ESCAPE && (app->find_open || app->goto_open)) {
            app->find_open = 0;
            app->replace_open = 0;
            app->goto_open = 0;
            app->focus = FOCUS_EDITOR;
            *out_redraw = 1;
            consumed = 1;
            continue;
        }
        if (app->popover == POP_NONE && k == OS_KEY_ESCAPE && note_help_float_is_open(app) &&
            !(tab && tab->table && tab->table->editing)) {
            note_help_float_set_open(app, 0, app->help_sheet_tab);
            *out_redraw = 1;
            consumed = 1;
            continue;
        }
        if (note_is_blocking_modal_popover(app->popover)) continue;
        NoteCmdId cid = note_cmd_match_key_app(app, k, m, app->focus);
        if (app->focus == FOCUS_EDITOR && note_views_w4_f2_table_guard(tab, cid, k, m)) continue;
        if ((app->popover == POP_UPDATER || app->popover == POP_CHANGELOG) &&
            (cid == CMD_COPY || cid == CMD_SELECT_ALL)) {
            continue;
        }
        if (app->popover == POP_NONE) {
            if (app->focus == FOCUS_CONSOLE && cid == CMD_FIND) continue;
            if (app->focus == FOCUS_EDITOR && tab) {
                if (tab->is_diff && (cid == CMD_FIND || cid == CMD_COPY)) continue;
                if (tab->hex_mode && (cid == CMD_FIND || cid == CMD_FIND_NEXT || cid == CMD_FIND_PREV ||
                                      cid == CMD_GOTO_LINE || cid == CMD_COPY)) continue;
                if (tab->view_id == VIEW_JSON_TREE &&
                    (cid == CMD_FIND || cid == CMD_FIND_NEXT || cid == CMD_FIND_PREV ||
                     cid == CMD_COPY || cid == CMD_TOGGLE_WORD_COUNT)) continue;
                if (tab->view_id == VIEW_SQLITE && cid == CMD_FIND) continue;
                if (tab->view_id == VIEW_HTML_WYSIWYG) {
                    if (cid == CMD_COPY || cid == CMD_SELECT_ALL) continue;
                    if (cid == CMD_UNDO || cid == CMD_REDO || cid == CMD_CUT || cid == CMD_PASTE ||
                        cid == CMD_DELETE_LINE || cid == CMD_DUPLICATE_LINE ||
                        cid == CMD_MOVE_LINE_UP || cid == CMD_MOVE_LINE_DOWN ||
                        cid == CMD_TOGGLE_COMMENT || cid == CMD_INSERT_DATETIME ||
                        cid == CMD_TOGGLE_CHECKBOX) {
                        consumed = 1;
                        continue;
                    }
                }
            }
        }
        if (cid != CMD_NONE) {
            if (note_cmd_exec_ex(app, cid, now_sec, inp->keys[i].is_repeat)) *out_redraw = 1;
            consumed = 1;
        }
    }
    return consumed;
}

static b32 note_try_wheel_switch_tab(NoteApp *app, const ChromeAnchors *ca,
                                     const OS_Input *inp, f64 now_sec) {
    const NoteAppV3State *v3w = note_app_v3_get(app);
    if (!app || !ca || !inp || app->popover != POP_NONE || ca->autoscroll_swallow ||
        (v3w && v3w->tab_list_open) ||
        app->autoscroll.mode != NOTE_AUTOSCROLL_IDLE || app->tab_drag_state != TAB_DRAG_IDLE ||
        app->tab_count <= 1) {
        return 0;
    }
    b32 has_y = ui_wheel_has_y(inp);
    b32 has_x = ui_wheel_has_x(inp);
    if (!has_y && !has_x) return 0;

    b32 over_tabs = (!app->distraction_free &&
                     ui_region_contains(ca->tabs_rect, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
    b32 alt_chord = ((inp->mods & OS_MOD_ALT) != 0u && (inp->mods & OS_MOD_CTRL) == 0u && has_y) ? 1 : 0;
    if (!over_tabs && !alt_chord) return 0;

    f32 delta = has_y ? inp->scroll_y : inp->scroll_x;
    i32 steps = 0;
    if (!inp->scroll_is_smooth) {
        steps = (i32)delta;
        if (steps == 0) steps = (delta > 0.0f) ? 1 : -1;
        app->tab_wheel_accum = 0.0f;
    } else {
        if ((delta > 0.0f && app->tab_wheel_accum < 0.0f) ||
            (delta < 0.0f && app->tab_wheel_accum > 0.0f)) {
            app->tab_wheel_accum = 0.0f;
        }
        app->tab_wheel_accum += delta;
        while (app->tab_wheel_accum >= 1.0f) {
            steps++;
            app->tab_wheel_accum -= 1.0f;
        }
        while (app->tab_wheel_accum <= -1.0f) {
            steps--;
            app->tab_wheel_accum += 1.0f;
        }
    }
    if (steps != 0) {
        i32 n = app->tab_count;
        i32 target = ((app->active_tab + steps) % n + n) % n;
        (void)note_app_switch_tab(app, target, now_sec);
    }
    return 1;
}

static b32 note_try_fast_paint(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca, b32 caret_flipped) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    const NoteTabV3Ext *v3e = note_tab_v3_get(tab);
    if (!tab || tab->view_id != VIEW_RAW || app->show_minimap ||
        (v3e && (v3e->mc.count > 0 || v3e->fold.any_collapsed)) ||
        app->fast_paint.code_line_numbers != note_tab_wants_line_numbers(app, tab) ||
        app->fast_paint.show_dir_browser != app->show_dir_browser ||
        !note_fast_paint_can_run(app, tab, inp, c)) {
        return 0;
    }

    NoteFastPaint *fp = &app->fast_paint;
    if (!caret_flipped && tab->doc.cursor == fp->cursor && tab->doc.edit_gen == fp->edit_gen &&
        inp->key_count == 0 && inp->text_len == 0 && !app->hover_tooltip.active &&
        (inp->mouse_x != fp->mouse_x || inp->mouse_y != fp->mouse_y)) {
        fp->mouse_x = inp->mouse_x;
        fp->mouse_y = inp->mouse_y;
        app->present_rect_count = IDX_NONE;
        if (ui->f.cursor) *ui->f.cursor = fp->last_cursor;
        return 1;
    }
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    if (cur_ln != fp->cur_line) return 0;

    u8 *lbuf = arena_push_raw(&app->frame, u8, NOTE_LINE_READ_CAP);
    i64 lstart = 0;
    i64 lfull = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
    Str lstr = str_make(lbuf, (isize)lread);

    b32 do_syn = app->syntax_highlight && (tab->lang != SYN_LANG_PLAIN || tab->custom_lang_id > 0);
    b32 has_ml = note_line_has_ml_delim(lstr);
    if (do_syn && (fp->cur_line_has_ml_delim || has_ml || !fp->cur_line_syn_clean)) return 0;
    if (do_syn && tab->custom_lang_id <= 0) {
        if (tab->lang == SYN_LANG_MARKDOWN && !tab->md_wysiwyg) {
            MdFenceState mfs;
            md_scan_fence_state_before(&tab->doc, cur_ln, &mfs);
            if (mfs.in_fence) return 0;
        }
        NoteSynState init_st = note_syn_state_at_line(app, tab, cur_ln);
        if (init_st.mode != SYN_ST_NONE) return 0;
    }

    OS_FontStyle fstyle = editor_tab_font_style(tab);
    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i32 nseg = 1;
    if (note_tab_effective_word_wrap(app, tab)) {
        nseg = note_wrap_line(lstr, fstyle, fp->fpx, fp->eff_tab_w,
                              fp->wrap_w, segs, NOTE_WRAP_MAX_SEGS);
    } else {
        if (tab->doc.edit_gen != fp->edit_gen && tab->max_vis_line_px <= fp->wrap_w) {
            i32 lw = note_measure_span_px(lstr, 0, (i32)lstr.len, 0, fstyle, fp->fpx, fp->eff_tab_w);
            if (lw > fp->wrap_w) return 0;
        }
        segs[0] = (NoteWrapSeg){ 0, (i32)lstr.len, 0 };
    }
    if (nseg != fp->cur_line_nseg) return 0;
    if (fp->cur_line_y + nseg * fp->lh > fp->text_r.y + fp->text_r.h) return 0;

    SynSpan *spans = 0;
    i32 span_count = 0;
    if (do_syn && lread > 0) {
        spans = arena_push_raw(&app->frame, SynSpan, NE_SYN_SPAN_CAP);
        span_count = (tab->custom_lang_id > 0)
                         ? note_data_lang_tokenize(app, tab->custom_lang_id, lstr, spans, NE_SYN_SPAN_CAP)
                         : syn_tokenize(lstr, tab->lang, spans, NE_SYN_SPAN_CAP);
    }

    f32 dpi = editor_dpi(app);
    OS_FontMetrics fp_fm = os_font_metrics(fstyle, fp->fpx);
    i32 caret_w = ui_sc(dpi, (f32)NE_CARET_W_MIN, NE_CARET_W_MIN);
    u32 bg_cur_px = color_pack_xrgb(th->cur_line_bg);
    Rect row_band = rect_intersect(rect_make(fp->text_r.x, fp->cur_line_y, fp->text_r.w, nseg * fp->lh),
                                   fp->text_r);

    canvas_push_clip(c, fp->text_r);
    draw_rect_fill(c, row_band, th->cur_line_bg);
    for (i32 si = 0; si < nseg; ++si) {
        i32 ry = fp->cur_line_y + si * fp->lh;
        b32 is_last = (si == nseg - 1) ? 1 : 0;
        editor_draw_text_row_style(c, th, lstr, segs[si].start, segs[si].end, fp->base_x,
                                   ry + fp->text_dy, ry, fp->lh, fp->fpx, dpi, fp->eff_tab_w,
                                   note_tab_effective_show_ws(app, tab), spans, span_count, 0,
                                   is_last, tab->doc.eol, 1, bg_cur_px, fstyle);
        if (app->spell_check) {
            note_spell_draw_line_waves(c, app, tab, lstr, segs[si].start, segs[si].end,
                                       fstyle, fp->fpx, fp->eff_tab_w, fp->base_x,
                                       ry + fp->text_dy + fp_fm.ascent, th->danger_fg);
        }
        note_ime_draw_editor_caret(app, tab, c, th, inp, lstr, lstart,
                                   segs[si].start, segs[si].end, is_last,
                                   fp->base_x, ry, fp->lh, fp->fpx, fp->eff_tab_w,
                                   fp->text_r, caret_w);
    }
    canvas_pop_clip(c);

    app->present_rect_count = 0;
    app->present_rects[app->present_rect_count++] = (OS_Rect){ row_band.x, row_band.y, row_band.w, row_band.h };

    b32 cursor_or_doc_changed = (tab->doc.cursor != fp->cursor || tab->doc.edit_gen != fp->edit_gen);
    if (cursor_or_doc_changed && !app->distraction_free && ca->status_h > 0) {
        draw_status_bar(ui, tab, ca);
        app->present_rects[app->present_rect_count++] = (OS_Rect){ 0, c->h - ca->status_h, c->w, ca->status_h };
    }

    fp->mouse_x = inp->mouse_x;
    fp->mouse_y = inp->mouse_y;
    fp->cursor = tab->doc.cursor;
    fp->edit_gen = tab->doc.edit_gen;
    fp->cur_line_has_ml_delim = has_ml;
    if (ui->f.cursor) *ui->f.cursor = fp->last_cursor;
    return 1;
}

typedef struct { void (*destroy)(void *self); } NoteDiffOpaque;

void note_tab_free_diff_snaps(NoteTab *tab) {
    if (!tab || !tab->diff_snaps) return;
    NoteDiffOpaque *op = (NoteDiffOpaque *)tab->diff_snaps;
    tab->diff_snaps = 0;
    if (op->destroy) op->destroy(op);
    else os_mem_free(op);
}

static const OS_Input *note_merge_synth_input(NoteApp *app, const OS_Input *inp) {
    NoteAppV3State *v3 = app->v3_app ? (NoteAppV3State *)app->v3_app : 0;
    if (!app->has_synth_inp && !app->synth_click_release_pending && !app->has_synth_mouse &&
        (!v3 || v3->synth_q_count <= 0)) {
        return inp;
    }
    OS_Input *m = arena_push(&app->frame, OS_Input, 1);
    *m = *inp;
    if (app->has_synth_mouse) {
        m->mouse_x = app->synth_mouse_x;
        m->mouse_y = app->synth_mouse_y;
        m->mouse_in_window = 1;
    }
    b32 pressed_now = 0;
    if (app->has_synth_inp) {
        const OS_Input *s = &app->synth_inp;
        for (isize i = 0; i < s->key_count && m->key_count < OS_INPUT_KEY_CAP; ++i) m->keys[m->key_count++] = s->keys[i];
        isize take = isize_clamp(0, s->text_len, (isize)OS_INPUT_TEXT_CAP - m->text_len);
        if (take > 0) {
            mem_copy(m->text_utf8 + m->text_len, s->text_utf8, (usize)take);
            m->text_len += take;
        }
        m->scroll_x += s->scroll_x;
        m->scroll_y += s->scroll_y;
        m->mods |= s->mods;
        if (s->mouse_in_window) {
            m->mouse_x = s->mouse_x;
            m->mouse_y = s->mouse_y;
            m->mouse_in_window = 1;
            app->has_synth_mouse = 1;
            app->synth_mouse_x = s->mouse_x;
            app->synth_mouse_y = s->mouse_y;
        }
        for (i32 b = 0; b < OS_MBTN_COUNT; ++b) {
            if (s->btn_pressed[b]) {
                m->btn_pressed[b] = 1;
                m->btn_down[b] = 1;
                pressed_now = 1;
                app->synth_click_release_pending = 1;
                app->synth_click_btn = b;
                app->synth_click_x = m->mouse_x;
                app->synth_click_y = m->mouse_y;
            }
            if (s->btn_down[b]) m->btn_down[b] = 1;
            if (s->btn_released[b]) m->btn_released[b] = 1;
        }
        m->focused = 1;
        mem_zero(&app->synth_inp, sizeof(app->synth_inp));
        app->has_synth_inp = 0;
        app->fast_paint.valid = 0;
    }
    if (app->synth_click_release_pending && !pressed_now) {
        i32 b = i32_clamp(0, app->synth_click_btn, OS_MBTN_COUNT - 1);
        m->btn_released[b] = 1;
        m->btn_down[b] = 0;
        m->mouse_x = app->synth_click_x;
        m->mouse_y = app->synth_click_y;
        m->mouse_in_window = 1;
        m->focused = 1;
        app->synth_click_release_pending = 0;
        app->fast_paint.valid = 0;
    }
    if (!app->has_synth_inp && !app->synth_click_release_pending && v3 && v3->synth_q_count > 0) {
        app->synth_inp = v3->synth_q[v3->synth_q_head];
        mem_zero(&v3->synth_q[v3->synth_q_head], sizeof(OS_Input));
        v3->synth_q_head = (v3->synth_q_head + 1) % NOTE_SYNTH_Q_CAP;
        v3->synth_q_count--;
        app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
    }
    return m;
}

static b32 note_raw_input_active(const NoteApp *app, const OS_Input *inp) {
    if (inp->key_count > 0 || inp->text_len > 0 || inp->ime_changed ||
        f32_abs(inp->scroll_x) > OS_SCROLL_EPS || f32_abs(inp->scroll_y) > OS_SCROLL_EPS) return 1;
    for (i32 b = 0; b < OS_MBTN_COUNT; ++b) if (inp->btn_pressed[b] || inp->btn_released[b]) return 1;
    return (!app->has_synth_mouse && inp->mouse_in_window && app->last_mouse_in &&
            (inp->mouse_x != app->last_mouse_x || inp->mouse_y != app->last_mouse_y)) ? 1 : 0;
}

b32 note_app_update_and_render(NoteApp *app, const OS_Input *inp, SwCanvas *canvas, f64 now_sec) {
    if (!app || !inp || !canvas) return 0;
    NoteAppV3State *v3_f = note_app_v3_ensure(app);
    if (v3_f) v3_f->frame_id++;
    arena_reset(&app->frame);
    if (app->app_start_sec <= 0.0) app->app_start_sec = now_sec;
    b32 is_real_frame = (!app->has_synth_inp && !app->synth_click_release_pending) ? 1 : 0;
    if (note_raw_input_active(app, inp)) app->last_user_input_sec = now_sec;
    inp = note_merge_synth_input(app, inp);
    app->last_mouse_x = inp->mouse_x;
    app->last_mouse_y = inp->mouse_y;
    app->last_mouse_in = inp->mouse_in_window ? 1 : 0;
    app->last_win_w = canvas->w;
    app->last_win_h = canvas->h;
    app->animating = 0;
    app->immediate_redraw = 0;
    app->present_rect_count = 0;

    /* Refresh-rate-snapped frame delta time (Chan-style smooth scroll physics) */
    f32 hz = (inp->refresh_hz > 0.0f) ? inp->refresh_hz : OS_HZ_DEFAULT;
    f32 nom_dt = 1.0f / f32_clamp(NV_HZ_MIN, hz, NV_HZ_MAX);
    f32 frame_dt = nom_dt;
    if (app->last_render_sec > 0.0 && now_sec > app->last_render_sec) {
        f32 raw_dt = (f32)(now_sec - app->last_render_sec);
        if (raw_dt >= NV_IDLE_DT_CUT ||
            (raw_dt >= nom_dt * NV_DT_SNAP_LO && raw_dt <= nom_dt * NV_DT_SNAP_HI)) {
            frame_dt = nom_dt;
        } else {
            f32 max_dt = f32_min(NV_DT_MAX, nom_dt * NV_DT_MAX_MULT);
            frame_dt = f32_clamp(NV_DT_MIN, raw_dt, max_dt);
        }
    }
    app->last_render_sec = now_sec;
    app->last_time_sec = now_sec;
    note_app_tick_font_preview(app, now_sec);

    b32 pre_redraw = 0;
    NoteImeSnap ime_pre = note_ime_snap(app);
    if (inp->focused && !app->prev_focused_state) app->os_scroll_mult = os_detect_scroll_multiplier();
    note_polish_on_focus_change(app, inp->focused, now_sec);
    if (!app->skip_bg_in_render) {
        if (note_updater_poll(&app->updater)) pre_redraw = 1;
        if (note_async_find_poll(app) || note_proj_search_poll(app)) pre_redraw = 1;
        note_recovery_poll(app, now_sec);
        note_app_poll_config_reload(app, now_sec);
        if (note_data_langs_poll_reload(app, now_sec)) pre_redraw = 1;
        note_app_flush_scratches_and_undo(app, now_sec, 0);

        if (app->config_save_state == CFG_SAVE_IMMEDIATE ||
            (app->config_save_state == CFG_SAVE_DEBOUNCED && now_sec >= app->config_save_at)) {
            note_app_save_config(app);
            app->config_save_state = CFG_SAVE_CLEAN;
            app->config_save_at = 0.0;
        }
    }
    note_views_ext_maybe_open_first_run(app);

    NoteTab *tab = note_app_active_tab(app);
    if (inp->has_dropped_files) {
        Str *dropped = arena_push_raw(&app->frame, Str, NOTE_MAX_TABS);
        isize drop_n = os_window_take_dropped_files(&app->frame, dropped, NOTE_MAX_TABS);
        i32 opened = 0;
        i32 embedded = 0;
        for (isize di = 0; di < drop_n; ++di) {
            if (dropped[di].len <= 0) continue;
            const char *cpath = str_to_cstr(&app->frame, dropped[di]);
            if (tab && tab->lang == SYN_LANG_MARKDOWN && note_path_is_image(cpath)) {
                if (note_app_embed_md_image(app, tab, cpath, now_sec)) {
                    note_mark_scratch_edited(app, tab, now_sec);
                    note_app_ensure_cursor_visible(app, tab);
                    embedded++;
                }
            } else if (note_app_open_path(app, cpath, 0) >= 0) opened++;
        }
        if (opened > 0 || embedded > 0) {
            note_app_close_popover(app, 0);
            app->focus = FOCUS_EDITOR;
            app->fast_paint.valid = 0;
            if (embedded > 0) {
                app->caret_blink_epoch = now_sec;
                app->caret_visible = 1;
            }
            pre_redraw = 1;
        }
        tab = note_app_active_tab(app);
    }
    if (inp->has_dropped_text) {
        Str dtxt = os_window_take_dropped_text(&app->frame);
        if (tab && !tab->doc.is_binary && dtxt.len > 0 &&
            doc_insert_text(&tab->doc, dtxt, now_sec, 0)) {
            note_app_close_popover(app, 0);
            app->focus = FOCUS_EDITOR;
            note_mark_scratch_edited(app, tab, now_sec);
            note_app_ensure_cursor_visible(app, tab);
            app->caret_blink_epoch = now_sec;
            app->caret_visible = 1;
            app->fast_paint.valid = 0;
            pre_redraw = 1;
        }
    }
    if (!app->skip_bg_in_render && tab && !tab->doc.fully_indexed &&
        doc_index_step(&tab->doc, MB(NV_INDEX_BUDGET_MB))) {
        pre_redraw = 1;
    }

    /* Caret blink phase */
    b32 prev_caret_vis = app->caret_visible;
    if ((app->focus == FOCUS_EDITOR || app->focus == FOCUS_CONSOLE) && inp->focused) {
        f64 elapsed = now_sec - app->caret_blink_epoch;
        if (elapsed < 0.0) elapsed = 0.0;
        app->caret_visible = ((((i64)(elapsed / app->tw.caret_blink_sec)) & 1) == 0) ? 1 : 0;
    } else {
        app->caret_visible = 0;
    }
    b32 caret_flipped = (app->caret_visible != prev_caret_vis) ? 1 : 0;

    /* Keyboard handling (runs BEFORE rendering so Frame 0 already reflects the keystroke) */
    u64 pre_edit_gen = tab ? tab->doc.edit_gen : 0;
    i32 pre_edit_tab = app->active_tab;
    b32 rec_kb = (app->popover == POP_KEYBINDS && app->keybind_rec_cmd != 0);
    b32 global_hit = rec_kb ? 0 : note_handle_global_shortcuts(app, tab, inp, now_sec, &pre_redraw);
    tab = note_app_active_tab(app);
    if (app->macro_recording && !global_hit && app->popover == POP_NONE && app->focus == FOCUS_EDITOR) {
        note_macro_capture_input(app, inp);
    }
    if (!global_hit) {
        if (app->popover != POP_NONE) {
            if ((inp->ime_active || !note_handle_popover_keys(app, inp, now_sec, &pre_redraw)) &&
                (app->focus == FOCUS_FONT_SEARCH || app->focus == FOCUS_LANG_SEARCH ||
                 app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK ||
                 app->focus == FOCUS_PALETTE || app->focus == FOCUS_KEYBIND_SEARCH ||
                 app->focus == FOCUS_LINK_LABEL || app->focus == FOCUS_LINK_URL ||
                 app->focus == FOCUS_COMMENT || app->focus == FOCUS_SESSION_NAME)) {
                note_handle_popover_text_input(app, inp, &pre_redraw);
            }
            tab = note_app_active_tab(app);
        } else if (app->show_search_panel && app->focus == FOCUS_SEARCH_PANEL &&
                   note_proj_search_is_folder_mode(app) &&
                   note_proj_search_handle_input(app, inp, &pre_redraw)) {
            /* Project-Wide Folder Search dock handled text/key input */
        } else if (note_views_w4_handle_input(app, inp, &pre_redraw)) {
            /* Search Panel dock handled text/key input */
        } else if (note_try_cycle_find_replace_focus(app, inp)) {
            pre_redraw = 1;
        } else if (app->focus == FOCUS_FIND && app->find_open) {
            b32 submit = 0;
            if (textbox_handle_input(&app->find_box, inp, &app->frame, &submit)) {
                app->find_query_hash = 0;
                app->find_wrap_locked = 0;
                app->find_wrap_lock_dir = 0;
                pre_redraw = 1;
            }
            if (submit) {
                for (isize ki = 0; !inp->ime_active && ki < inp->key_count; ++ki) {
                    if (inp->keys[ki].key == OS_KEY_RETURN) {
                        u32 km = inp->keys[ki].mods & (OS_MOD_CTRL | OS_MOD_SHIFT | OS_MOD_ALT);
                        if (km == (OS_MOD_CTRL | OS_MOD_ALT)) continue;
                        b32 back = (inp->keys[ki].mods & OS_MOD_SHIFT) != 0;
                        chrome_find_step_ex(app, tab, back, inp->keys[ki].is_repeat);
                    }
                }
                pre_redraw = 1;
            }
        } else if (app->focus == FOCUS_REPLACE && app->replace_open) {
            b32 submit = 0;
            if (textbox_handle_input(&app->replace_box, inp, &app->frame, &submit)) pre_redraw = 1;
            if (submit && tab) {
                b32 rep_all = 0;
                for (isize ki = 0; !inp->ime_active && ki < inp->key_count; ++ki) {
                    u32 km = inp->keys[ki].mods & (OS_MOD_CTRL | OS_MOD_SHIFT | OS_MOD_ALT);
                    if (inp->keys[ki].key == OS_KEY_RETURN && km == (OS_MOD_CTRL | OS_MOD_ALT)) {
                        rep_all = 1;
                        break;
                    }
                }
                if (!rep_all) {
                    (void)chrome_find_replace_one(app, tab, now_sec);
                    pre_redraw = 1;
                }
            }
        } else if (app->focus == FOCUS_GOTO && app->goto_open) {
            b32 submit = 0;
            if (textbox_handle_input(&app->goto_box, inp, &app->frame, &submit)) pre_redraw = 1;
            if (submit) {
                chrome_goto_submit(app, tab);
                pre_redraw = 1;
            }
        } else if (app->focus == FOCUS_EDITOR) {
            if (note_diff_is_active(app)) {
                note_diff_handle_keys(app, inp, now_sec, &pre_redraw);
            } else if (tab && tab->view_id == VIEW_JSON_TREE && !tab->is_diff &&
                       !tab->doc.is_binary && tab->lang == SYN_LANG_JSON) {
                note_json_tree_handle_input(app, tab, inp, &pre_redraw);
            } else if (tab && (tab->view_id == VIEW_TABLE ||
                               (syn_lang_is_table(tab->lang) && tab->md_wysiwyg)) &&
                       !tab->doc.is_binary && !tab->is_diff) {
                note_table_handle_keys(app, tab, inp, now_sec, &pre_redraw);
            } else if (tab && tab->view_id == VIEW_HTML_WYSIWYG && !tab->is_diff && !tab->doc.is_binary) {
                note_html_wy_handle_keys(app, tab, inp, now_sec, &pre_redraw);
            } else if (tab && tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg && !tab->doc.is_binary &&
                       md_tbl_is_active(tab)) {
                md_tbl_handle_keys(app, tab, inp, now_sec, &pre_redraw);
            } else if (!tab || (!tab->hex_mode && tab->view_id != VIEW_BIN_INFO &&
                                !(tab->view_id == VIEW_VISUAL_PREVIEW && !tab->is_diff &&
                                  (tab->doc.is_binary || note_vis_preview_wants_keys(tab, inp))))) {
                note_handle_editor_keys(app, tab, inp, now_sec, &pre_redraw);
            }
        }
    }
    if (is_real_frame && tab && app->active_tab == pre_edit_tab && tab->doc.edit_gen != pre_edit_gen) {
        app->last_user_edit_sec = now_sec;
        app->last_user_input_sec = now_sec;
    }
    (void)pre_redraw;

    const ThemePalette *th = note_app_theme(app);
    note_ime_sync_frame_theme(app, th);
    UiStyle uist = note_make_ui_style(th);
    f32 z = note_app_effective_scale(app);
    OS_Cursor cursor = OS_CURSOR_ARROW;

    ChromeAnchors *ca = &app->anchors;
    ca->clicked_chrome_toggle = 0;
    ca->textbox_clicked = 0;
    ca->hit_tooltip = 0;
    ca->autoscroll_swallow = note_tick_autoscroll(app, tab, inp, &pre_redraw);
    ca->tabs_h = app->distraction_free ? 0 : ui_sc(z, app->tw.tab_bar_h, NV_MIN_TAB_H);
    ca->tool_h = app->distraction_free ? 0 : ui_sc(z, app->tw.tool_bar_h, NV_MIN_TOOL_H);
    ca->status_h = app->distraction_free ? 0 : ui_sc(z, app->tw.status_bar_h, NV_MIN_STATUS_H);
    i32 find_row_h = ui_sc(z, app->tw.find_bar_h, NV_MIN_FIND_H);
    ca->find_h = app->goto_open ? find_row_h
                                : (app->find_open ? (app->replace_open ? find_row_h * 2 : find_row_h) : 0);
    i32 ed_top = ca->tabs_h + ca->tool_h + ca->find_h;
    ca->tabs_rect = rect_make(0, 0, canvas->w, ca->tabs_h);
    ca->toolbar_rect = rect_make(0, ca->tabs_h, canvas->w, ca->tool_h);
    ca->status_rect = rect_make(0, i32_max(0, canvas->h - ca->status_h), canvas->w, ca->status_h);
    ca->editor_rect = rect_make(0, ed_top, canvas->w, i32_max(1, canvas->h - ed_top - ca->status_h));

    if (note_try_wheel_switch_tab(app, ca, inp, now_sec)) {
        OS_Input *wheel_inp = arena_new(&app->frame, OS_Input);
        *wheel_inp = *inp;
        wheel_inp->scroll_y = 0.0f;
        wheel_inp->scroll_x = 0.0f;
        inp = wheel_inp;
        tab = note_app_active_tab(app);
        pre_redraw = 1;
    }

    b32 mid_redraw = 0;
    b32 help_open = note_help_float_is_open(app);
    b32 help_blocks = help_open && note_help_float_blocks_point(app, canvas->w, canvas->h, z, inp->mouse_x, inp->mouse_y);
    const NoteAppV3State *v3_cur = note_app_v3_get(app);
    b32 tab_list_open = (!app->distraction_free && v3_cur && v3_cur->tab_list_open) ? 1 : 0;
    NoteUi ui = {
        .app = app, .th = th, .now_sec = now_sec,
        .f = { .c = canvas, .inp = inp, .style = &uist, .scale = z, .dt = frame_dt,
               .allow_input = ((app->popover == POP_NONE || app->popover == POP_HELP) &&
                               !help_blocks && !tab_list_open && !ca->autoscroll_swallow &&
                               app->autoscroll.mode == NOTE_AUTOSCROLL_IDLE) ? 1 : 0,
               .cursor = &cursor, .needs_redraw = &mid_redraw },
    };

    app->hover_tooltip.active = 0;
    app->hover_tooltip.visible_now = 0;
    PROF_BEGIN("note_fast_paint");
    b32 ed_ok = (app->overlay_count <= 0 && !note_diff_is_active(app)) ? 1 : 0;
    b32 fast_hit = !inp->drag_hovering && !tab_list_open &&
                   (help_open
                        ? (ed_ok && note_try_help_float_fast_paint(&ui, ca))
                        : ((ed_ok && !note_polish_fast_paint_blocked(app, tab) && note_try_fast_paint(&ui, tab, ca, caret_flipped)) ||
                           note_try_popover_fast_paint(&ui, ca)));
    PROF_END();
    if (fast_hit) {
        if (v3_cur && v3_cur->last_editor_rect.w > 0 && v3_cur->last_editor_rect.h > 0) {
            ca->editor_rect = v3_cur->last_editor_rect;
        }
        if (ca->hit_tooltip) note_draw_hover_tooltip(&ui);
        note_ime_finish_frame(app, inp, ime_pre);
        note_a11y_frame_publish(app, canvas->w, canvas->h);
        os_set_cursor(cursor);
        app->immediate_redraw = mid_redraw || app->synth_click_release_pending || app->has_synth_inp;
        return app->animating;
    }
    NotePopoverKind pop_before = app->popover;
    PROF_BEGIN("note_chrome");
    if (!app->distraction_free) {
        draw_tab_bar(&ui, ca);
        tab = note_app_active_tab(app);
        draw_tool_bar(&ui, tab, ca);
        tab = note_app_active_tab(app);
    } else if (os_window_has_custom_chrome()) {
        os_window_set_caption_rect(0, 0, 0, 0);
    }
    draw_find_goto_bar(&ui, tab, ca);
    PROF_END();

    note_console_sync_active_tab(app);
    note_toast_tick_dismiss(app, now_sec);
    note_views_ext_render_editor_area(&ui, tab, ca);
    NoteAppV3State *v3_lay = note_app_v3_ensure(app);
    if (v3_lay) {
        v3_lay->last_editor_rect = ca->editor_rect;
        if (!app->show_search_panel) v3_lay->last_dock_rect = rect_make(0, 0, 0, 0);
        if (!app->show_dir_browser) v3_lay->last_sidebar_rect = rect_make(0, 0, 0, 0);
    }
    PROF_BEGIN("note_status_popovers");
    if (!app->distraction_free) draw_status_bar(&ui, tab, ca);
    if (pop_before == POP_NONE && app->popover != POP_NONE) ca->clicked_chrome_toggle = 1;
    if (app->popover != POP_NONE) {
        ui.f.allow_input = 1;
        note_draw_popovers(&ui, ca);
        app->fast_paint.valid = 0;
    }
    NoteAppV3State *v3_ovl = app->v3_app ? (NoteAppV3State *)app->v3_app : 0;
    if (v3_ovl && app->popover == POP_NONE) v3_ovl->last_pop_rect = rect_make(0, 0, 0, 0);
    if (v3_ovl && v3_ovl->tab_list_open) {
        if (app->distraction_free || app->popover != POP_NONE || !v3_ovl->tab_list_has_overflow) {
            v3_ovl->tab_list_open = 0;
        } else {
            ui.f.allow_input = 1;
            draw_tab_list_overlay(&ui, ca, v3_ovl->tab_list_btn_rect,
                                  ui_font_px(z, app->tw.font_ui_sm), z);
            app->fast_paint.valid = 0;
        }
    }
    if (note_help_float_is_open(app)) {
        ui.f.allow_input = 1;
        note_help_float_draw(&ui, ca);
        app->fast_paint.valid = 0;
    }
    note_toast_tick_and_draw(app, canvas, th, now_sec);
    if (app->save_toast.active) {
        app->fast_paint.valid = 0;
        app->fast_paint.had_save_toast = 1;
        app->pop_fast_paint.valid = 0;
    }
    if (inp->drag_hovering) {
        note_draw_drop_overlay(&ui);
        app->fast_paint.valid = 0;
        app->pop_fast_paint.valid = 0;
    }
    if (ca->hit_tooltip) {
        note_draw_hover_tooltip(&ui);
        app->fast_paint.valid = 0;
        app->pop_fast_paint.valid = 0;
    } else {
        app->hover_tooltip.hover_hash = 0;
        app->hover_tooltip.hover_since_sec = 0.0;
        app->hover_tooltip.visible_now = 0;
    }
    if (!app->distraction_free && app->popover == POP_NONE && !(v3_ovl && v3_ovl->tab_list_open) &&
        !inp->drag_hovering && tab_h_is_valid(app->tab_hover)) {
        note_draw_tab_preview_card(&ui);
        app->fast_paint.valid = 0;
    }
    PROF_END();
    note_ime_finish_frame(app, inp, ime_pre);
    if (app->fast_paint.valid) app->fast_paint.last_cursor = cursor;
    os_set_cursor(cursor);
    if (app->skip_bg_in_render && !app->deferred_init_done && !app->first_run_done &&
        !app->no_config && !app->is_secondary_instance && app->popover == POP_NONE) {
        mid_redraw = 1;
    }
    app->immediate_redraw = mid_redraw || app->synth_click_release_pending || app->has_synth_inp;
    note_a11y_frame_publish(app, canvas->w, canvas->h);
    return app->animating;
}

#include "app/note_mem_prof.h"
