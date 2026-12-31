/*
 * app/note_views.c — Main NoteDesk Input Dispatch, Layout & Frame Rendering (Pure C11).
 * Zero libc headers, zero OS headers.
 */

#include "base/base_prof.h"
#include "app/note_ui.h"
#include "app/note_commands.h"
#include "app/note_menu.h"
#include "app/note_jobs.h"
#define NOTE_VIEW_DRV_IMPL
#include "app/note_polish.h"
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
#include "app/note_overlays.h"
#define NOTE_MD_IMG_IMPL
#include "app/note_editor_view.h"
#include "app/note_editor_nav.h"
#include "app/note_table_view.h"
#include "app/note_diff_view.h"
#include "app/note_preview.h"
#include "app/note_views_dock.h"

enum {
    NV_MIN_TAB_H       = 22,  NV_MIN_TOOL_H      = 22,  NV_MIN_FIND_H      = 24,  NV_MIN_STATUS_H    = 18,
    NV_TIP_PAD_X       = 8,   NV_TIP_PAD_Y       = 4,   NV_TIP_GAP         = 6,   NV_TIP_MARGIN      = 6,
    NV_TIP_PAD_X_MIN   = 4,   NV_TIP_PAD_Y_MIN   = 2,   NV_TIP_GAP_MIN     = 4,   NV_TIP_MARGIN_MIN  = 4,
    NV_TIP_SHAD_LAYERS = 3,   NV_TIP_SHAD_ALPHA  = 48,  NV_INDEX_BUDGET_MB = 2,   NV_PAGE_MIN_LINES  = 5,
    NV_SEL_PREFILL_MAX = 128, NV_TEXT_MIN_W      = 40,  NV_DROP_SCRIM_A    = 128, NV_DROP_SHAD_LAY   = 4,
    NV_DROP_SHAD_A     = 64,  NV_DROP_MIN_W      = 240, NV_DROP_MIN_H      = 78,  NV_DROP_PAD_MIN    = 12,
    NV_DROP_GAP_MIN    = 4,   NV_DROP_EDGE_PAD   = 24,  NV_HSCROLL_MARG_DIV = 3,  NV_CAPTURE_DEF_W   = 1280,
    NV_CAPTURE_DEF_H   = 720, NV_CAPTURE_MIN_W   = 320, NV_CAPTURE_MIN_H   = 200, NV_CAPTURE_MAX_DIM = 4096,
};

static const f32 NV_DROP_W_DP   = 380.0f;
static const f32 NV_DROP_H_DP   = 104.0f;
static const f32 NV_DROP_PAD_DP = 18.0f;
static const f32 NV_DROP_GAP_DP = 8.0f;

static const f32 NV_HZ_MIN      = 24.0f;
static const f32 NV_HZ_MAX      = 480.0f;
static const f32 NV_DT_SNAP_LO  = 0.72f;
static const f32 NV_DT_SNAP_HI  = 1.28f;
static const f32 NV_DT_MIN      = 0.002f;
static const f32 NV_DT_MAX      = 0.034f;
static const f32 NV_DT_MAX_MULT = 2.0f;
static const f32 NV_IDLE_DT_CUT    = 0.12f;
static const f64 NOTE_TIP_DELAY_SEC = 0.35;
static const f64 NOTE_TIP_WARM_SEC  = 0.35;

void note_app_open_find(NoteApp *app, b32 with_replace) {
    if (!app) return;
    note_app_close_popover(app, 1);
    app->goto_open = 0;
    app->find_open = 1;
    if (with_replace) app->replace_open = 1;
    NoteTab *tab = note_app_active_tab(app);
    if (tab) {
        i64 lo = 0;
        i64 hi = 0;
        if (doc_sel_range(&tab->doc, &lo, &hi) && hi - lo > 0 && hi - lo <= NV_SEL_PREFILL_MAX) {
            u8 buf[NV_SEL_PREFILL_MAX + 1];
            i64 n = doc_read_bytes(&tab->doc, lo, buf, hi - lo);
            b32 single_line = 1;
            for (i64 i = 0; i < n; ++i) {
                if (buf[i] == '\n' || buf[i] == '\r') single_line = 0;
            }
            if (single_line && n > 0) textbox_set(&app->find_box, str_make(buf, (isize)n));
        }
    }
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
    if (app->word_wrap) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 lstart = 0;
    i64 lfull = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
    i32 rel = (i32)i64_clamp(0, tab->doc.cursor - lstart, lread);
    i32 fpx = editor_font_px(app);
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    i32 cx = note_measure_span_px(str_make(lbuf, (isize)lread), 0, rel, 0, OS_FONT_MONO, fpx, eff_tw);
    i32 text_pad_x = editor_text_pad_x(app);
    i32 text_w = i32_max(NV_TEXT_MIN_W, editor_compute_wrap_w(app, tab));
    i32 char_w = i32_max(NE_MIN_DIGIT_W, os_text_width(OS_FONT_MONO, fpx, STR("M")));
    i32 margin = i32_min(text_w / NV_HSCROLL_MARG_DIV, i32_max(text_pad_x * 2, char_w * 2));
    b32 keep_h = (tab->preferred_x_px >= 0 && tab->scroll_x > 0 &&
                  tab->preferred_x_px >= tab->scroll_x && tab->preferred_x_px < tab->scroll_x + text_w);
    if (center_x) {
        if (cx - tab->scroll_x > text_w - margin || cx < tab->scroll_x + margin) {
            tab->scroll_x = i32_max(0, cx - text_w / 2);
        }
    } else if (cx - tab->scroll_x > text_w - margin) tab->scroll_x = i32_max(0, cx - (text_w - margin));
    else if (!keep_h && tab->scroll_x > 0 && cx < tab->scroll_x + margin) {
        tab->scroll_x = (cx < text_w / 2) ? 0 : i32_max(0, cx - margin);
    }
    scratch_end(scratch);
}
void note_app_ensure_cursor_visible(NoteApp *app, NoteTab *tab) {
    if (!app || !tab) return;
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    editor_ensure_cursor_visible_visual(app, tab, cur_ln);
    note_sync_cursor_horiz(app, tab, cur_ln, 0);
}

void note_app_center_cursor(NoteApp *app, NoteTab *tab) {
    if (!app || !tab) return;
    tab->preferred_x_px = IDX_NONE;
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 total_lines = doc_total_lines(&tab->doc);
    i32 lh = editor_line_height(app);
    i32 text_pad_y = editor_text_pad_y(app);
    i32 ed_h = (app->anchors.editor_rect.h > 0) ? app->anchors.editor_rect.h : app->tw.default_win_h;
    i32 vis = i32_max(1, (ed_h - text_pad_y) / lh);
    i32 half_rows = vis / 2;

    if (tab->table && tab->md_wysiwyg && syn_lang_is_table(tab->lang)) {
        NoteTableState *ts = tab->table;
        i64 target_row = i64_clamp(0, cur_ln, i64_max(0, total_lines - 1));
        ts->cur_row = target_row;
        ts->sel_anchor_row = target_row;
        ts->sel_anchor_col = ts->cur_col;
        i64 data_rows = ts->has_header ? i64_max(0, total_lines - 1) : total_lines;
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
    if (tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg) {
        editor_calc_max_scroll_md(app, tab, total_lines, i32_max(lh, ed_h - text_pad_y),
                                  lh, fpx, dpi, wrap_w, eff_tw, &max_top_line, &max_top_sub);
    } else {
        editor_calc_max_scroll(app, tab, total_lines, vis, fpx, wrap_w, eff_tw,
                               &max_top_line, &max_top_sub);
    }

    if (!app->word_wrap) {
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

static void note_mark_scratch_edited(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!tab) return;
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
}

static void note_handle_editor_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                                    f64 now_sec, b32 *out_redraw) {
    if (!tab) return;
    b32 edited = 0;
    b32 moved = 0;

    b32 code_mode = (tab->lang != SYN_LANG_PLAIN && !tab->doc.is_binary);
    b32 colon_indent = (tab->lang == SYN_LANG_PYTHON);
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    b32 eff_sp = note_tab_effective_use_spaces(app, tab);

    if (inp->text_len > 0) {
        Str typed = str_make(inp->text_utf8, inp->text_len);
        if (note_handle_wrap_selection(app, tab, typed, now_sec)) edited = 1;
        else if (doc_insert_text_code(&tab->doc, typed, code_mode && app->auto_indent, eff_tw, now_sec)) edited = 1;
    }

    i32 lh = editor_line_height(app);
    i32 page_lines = i32_max(NV_PAGE_MIN_LINES,
                             (app->anchors.editor_rect.h - editor_text_pad_y(app)) / lh - 1);

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl  = (m & OS_MOD_CTRL) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        b32 alt   = (m & OS_MOD_ALT) != 0;

        if (k == OS_KEY_ESCAPE) {
            doc_clear_sel(&tab->doc);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (alt && (k == OS_KEY_UP || k == OS_KEY_DOWN)) {
            if (doc_move_lines(&tab->doc, k == OS_KEY_UP ? -1 : 1, now_sec)) edited = 1;
        } else if (ctrl && k == OS_KEY_A) {
            doc_select_all(&tab->doc);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (ctrl && k == OS_KEY_L) {
            doc_select_line(&tab->doc);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X)) {
            if (note_cmd_exec(app, k == OS_KEY_X ? CMD_CUT : CMD_COPY, now_sec) && k == OS_KEY_X) edited = 1;
        } else if (ctrl && k == OS_KEY_V) {
            Str clip = os_clipboard_get(&app->frame);
            if (clip.len > 0 && doc_paste_text(&tab->doc, clip, now_sec)) edited = 1;
        } else if (ctrl && k == OS_KEY_D) {
            if (doc_duplicate_selection_or_line(&tab->doc, now_sec)) edited = 1;
        } else if (ctrl && shift && k == OS_KEY_K) {
            if (doc_delete_line(&tab->doc, now_sec)) edited = 1;
        } else if (ctrl && k == OS_KEY_SLASH) {
            Str cpfx = (tab->custom_lang_id > 0) ? note_data_lang_comment_prefix(app, tab->custom_lang_id) : STR_EMPTY;
            Str pfx = (cpfx.len > 0) ? cpfx : syn_line_comment_prefix(tab->lang);
            if (doc_toggle_line_comment(&tab->doc, pfx, now_sec)) edited = 1;
        } else if (k == OS_KEY_RETURN && !alt) {
            if (tab->lang == SYN_LANG_MARKDOWN && md_handle_enter_key(app, tab, shift, ctrl, now_sec)) {
                edited = 1;
            } else if (ctrl) {
                if (doc_insert_line_rel(&tab->doc, shift, app->auto_indent, now_sec)) edited = 1;
            } else if (doc_insert_newline_code(&tab->doc, app->auto_indent, code_mode, colon_indent,
                                               eff_tw, eff_sp, now_sec)) {
                edited = 1;
            }
        } else if (k == OS_KEY_TAB && !ctrl && !alt) {
            if (doc_indent_selection(&tab->doc, shift, eff_tw, eff_sp, now_sec)) edited = 1;
        } else if (k == OS_KEY_BACKSPACE) {
            if (doc_backspace_smart(&tab->doc, ctrl && !shift, ctrl && shift,
                                    code_mode && eff_sp, eff_tw, now_sec)) edited = 1;
        } else if (k == OS_KEY_DELETE) {
            if (doc_delete(&tab->doc, ctrl, now_sec)) edited = 1;
        } else if (k == OS_KEY_LEFT) {
            i64 lo = 0;
            i64 hi = 0;
            i64 dst = (!shift && !ctrl && doc_sel_range(&tab->doc, &lo, &hi))
                          ? lo
                          : (ctrl ? doc_word_left(&tab->doc, tab->doc.cursor)
                                  : doc_step_left(&tab->doc, tab->doc.cursor));
            doc_move_cursor(&tab->doc, dst, shift);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (k == OS_KEY_RIGHT) {
            i64 lo = 0;
            i64 hi = 0;
            i64 dst = (!shift && !ctrl && doc_sel_range(&tab->doc, &lo, &hi))
                          ? hi
                          : (ctrl ? doc_word_right(&tab->doc, tab->doc.cursor)
                                  : doc_step_right(&tab->doc, tab->doc.cursor));
            doc_move_cursor(&tab->doc, dst, shift);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (k == OS_KEY_UP && !alt) {
            editor_move_vertical_visual(app, tab, -1, shift);
            moved = 1;
        } else if (k == OS_KEY_DOWN && !alt) {
            if (!shift && tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg &&
                md_handle_down_escape_eof(tab, now_sec)) {
                edited = 1;
            } else {
                editor_move_vertical_visual(app, tab, 1, shift);
                moved = 1;
            }
        } else if (k == OS_KEY_HOME) {
            if (ctrl) doc_move_cursor(&tab->doc, 0, shift);
            else doc_move_home(&tab->doc, shift);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (k == OS_KEY_END) {
            if (ctrl) doc_move_cursor(&tab->doc, tab->doc.total_bytes, shift);
            else doc_move_end(&tab->doc, shift);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (k == OS_KEY_PAGE_UP) {
            editor_move_vertical_visual(app, tab, -page_lines, shift);
            moved = 1;
        } else if (k == OS_KEY_PAGE_DOWN) {
            editor_move_vertical_visual(app, tab, page_lines, shift);
            moved = 1;
        }
    }

    if (edited) {
        tab->preferred_x_px = IDX_NONE;
        note_mark_scratch_edited(app, tab, now_sec);
        note_app_ensure_cursor_visible(app, tab);
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
    } else if (moved) {
        note_undo_break_coalesce(&tab->doc);
        note_app_ensure_cursor_visible(app, tab);
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
    }
}

static b32 note_handle_global_shortcuts(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                                        f64 now_sec, b32 *out_redraw) {
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (inp->ime_active && (m & (OS_MOD_CTRL | OS_MOD_ALT)) == 0) continue;
        if (note_menu_process_key(app, k, m, now_sec, out_redraw)) {
            consumed = 1;
            continue;
        }
        if (k == OS_KEY_ESCAPE && app->save_toast.active) {
            app->save_toast.active = 0;
            *out_redraw = 1;
        }
        if (k == OS_KEY_ESCAPE && app->popover != POP_NONE) {
            note_app_close_popover(app, 1);
            *out_redraw = 1;
            consumed = 1;
            continue;
        }
        if (note_views_w4_escape_dock(app, k, out_redraw)) {
            consumed = 1;
            continue;
        }
        if (k == OS_KEY_ESCAPE && (app->find_open || app->goto_open)) {
            app->find_open = 0;
            app->replace_open = 0;
            app->goto_open = 0;
            app->focus = FOCUS_EDITOR;
            *out_redraw = 1;
            consumed = 1;
            continue;
        }
        NoteCmdId cid = note_cmd_match_key_app(app, k, m, app->focus);
        if (note_views_w4_f2_table_guard(tab, cid, k, m)) continue;
        if (cid != CMD_NONE) {
            if (note_cmd_exec(app, cid, now_sec)) *out_redraw = 1;
            consumed = 1;
        }
    }
    return consumed;
}
static void note_draw_hover_tooltip(NoteUi *ui) {
    NoteApp *app = ui->app;
    if (!app->hover_tooltip.active || !app->hover_tooltip.text[0]) return;
    f64 now = ui->now_sec;
    f64 held = now - app->hover_tooltip.hover_since_sec;
    f64 warm_dt = now - app->hover_tooltip.last_shown_sec;
    b32 ready = (held >= NOTE_TIP_DELAY_SEC) ||
                (app->hover_tooltip.last_shown_sec > 0.0 && warm_dt >= 0.0 && warm_dt <= NOTE_TIP_WARM_SEC);
    if (!ready) return;

    app->hover_tooltip.visible_now = 1;
    app->hover_tooltip.last_shown_sec = now;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad_x = ui_sc(z, (f32)NV_TIP_PAD_X, NV_TIP_PAD_X_MIN);
    i32 pad_y = ui_sc(z, (f32)NV_TIP_PAD_Y, NV_TIP_PAD_Y_MIN);
    i32 gap = ui_sc(z, (f32)NV_TIP_GAP, NV_TIP_GAP_MIN);
    i32 margin = ui_sc(z, (f32)NV_TIP_MARGIN, NV_TIP_MARGIN_MIN);
    i32 max_w = i32_max(pad_x * 2 + 1, c->w - margin * 2);
    char *tip_buf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
    Str tip = ui_ellipsize_text(str_from_cstr(app->hover_tooltip.text), OS_FONT_REGULAR, f11,
                                i32_max(1, max_w - pad_x * 2), tip_buf, NOTE_TIP_CAP);
    if (tip.len <= 0) return;
    i32 tw = i32_min(max_w, os_text_width(OS_FONT_REGULAR, f11, tip) + pad_x * 2);
    i32 th_px = fm11.line_height + pad_y * 2;
    i32 tx = app->hover_tooltip.anchor_x - tw / 2;
    i32 ty = app->hover_tooltip.place_below
                 ? (app->hover_tooltip.anchor_y + gap)
                 : (app->hover_tooltip.anchor_y - th_px - gap);
    Rect r = rect_clamp_in(rect_make(tx, ty, tw, th_px), rect_make(0, 0, c->w, c->h), margin);
    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 2);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("tooltip"), r, UI_WF_NONE);
    draw_soft_shadow(c, r, NV_TIP_SHAD_LAYERS, NV_TIP_SHAD_ALPHA);
    draw_rect_fill(c, r, th->bar_bg);
    draw_rect_outline(c, r, th->bar_border, 1);
    draw_text(c, OS_FONT_REGULAR, f11, r.x + pad_x, r.y + pad_y, tip, th->text);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
}

static void note_draw_drop_overlay(NoteUi *ui) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm14 = os_font_metrics(OS_FONT_BOLD, f14);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, NV_DROP_PAD_DP, NV_DROP_PAD_MIN);
    i32 gap = ui_sc(z, NV_DROP_GAP_DP, NV_DROP_GAP_MIN);
    i32 avail_w = i32_max(NV_DROP_MIN_W, c->w - NV_DROP_EDGE_PAD);
    i32 avail_h = i32_max(NV_DROP_MIN_H, c->h - NV_DROP_EDGE_PAD);
    i32 cw = i32_min(ui_sc(z, NV_DROP_W_DP, NV_DROP_MIN_W), avail_w);
    i32 ch = i32_min(ui_sc(z, NV_DROP_H_DP, NV_DROP_MIN_H), avail_h);

    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect card = rect_clamp_in(rect_make((c->w - cw) / 2, (c->h - ch) / 2, cw, ch),
                              bounds, NV_TIP_MARGIN);

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 2);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("drop_overlay"), bounds, UI_WF_NONE);
    draw_rect_fill(c, bounds, rgba(0, 0, 0, NV_DROP_SCRIM_A));
    draw_soft_shadow(c, card, NV_DROP_SHAD_LAY, NV_DROP_SHAD_A);
    draw_rect_fill(c, card, th->bar_bg);
    draw_rect_outline(c, card, th->accent_bg, 2);

    NoteTab *tab = note_app_active_tab(app);
    b32 is_md = (tab && tab->lang == SYN_LANG_MARKDOWN) ? 1 : 0;
    Str sub_txt = is_md
                      ? STR("Files open in tabs \xC2\xB7 Images embed at cursor")
                      : STR("Files open in new tabs");
    i32 inner_w = i32_max(1, card.w - pad * 2);
    char *tbuf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
    char *sbuf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
    Str title = ui_ellipsize_text(STR("Drop files to open in NoteDesk"), OS_FONT_BOLD, f14, inner_w, tbuf, NOTE_TIP_CAP);
    Str sub = ui_ellipsize_text(sub_txt, OS_FONT_REGULAR, f12, inner_w, sbuf, NOTE_TIP_CAP);
    i32 tw = os_text_width(OS_FONT_BOLD, f14, title);
    i32 sw = os_text_width(OS_FONT_REGULAR, f12, sub);
    i32 tot_h = fm14.line_height + gap + fm12.line_height;
    i32 y0 = card.y + (card.h - tot_h) / 2;
    canvas_push_clip(c, card);
    draw_text(c, OS_FONT_BOLD, f14, card.x + (card.w - tw) / 2, y0, title, th->text);
    draw_text(c, OS_FONT_REGULAR, f12, card.x + (card.w - sw) / 2,
              y0 + fm14.line_height + gap, sub, th->muted_text);
    canvas_pop_clip(c);

    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
}

static b32 note_try_fast_paint(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    if (!tab || tab->view_id == VIEW_JSON_TREE || !note_fast_paint_can_run(app, tab, inp, c)) return 0;

    NoteFastPaint *fp = &app->fast_paint;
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

    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i32 nseg = 1;
    if (app->word_wrap) {
        nseg = note_wrap_line(lstr, OS_FONT_MONO, fp->fpx, fp->eff_tab_w,
                              fp->wrap_w, segs, NOTE_WRAP_MAX_SEGS);
    } else {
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
    i32 caret_w = ui_sc(dpi, (f32)NE_CARET_W_MIN, NE_CARET_W_MIN);
    u32 bg_cur_px = color_pack_xrgb(th->cur_line_bg);
    Rect row_band = rect_intersect(rect_make(fp->text_r.x, fp->cur_line_y, fp->text_r.w, nseg * fp->lh),
                                   fp->text_r);

    canvas_push_clip(c, fp->text_r);
    draw_rect_fill(c, row_band, th->cur_line_bg);
    for (i32 si = 0; si < nseg; ++si) {
        i32 ry = fp->cur_line_y + si * fp->lh;
        b32 is_last = (si == nseg - 1) ? 1 : 0;
        editor_draw_text_row(c, th, lstr, segs[si].start, segs[si].end, fp->base_x,
                             ry + fp->text_dy, ry, fp->lh, fp->fpx, dpi, fp->eff_tab_w,
                             app->show_whitespace, spans, span_count, 0,
                             is_last, tab->doc.eol, 1, bg_cur_px);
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
    if (!app->has_synth_inp && !app->synth_click_release_pending && !app->has_synth_mouse) return inp;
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
        for (i32 b = 0; b < OS_MBTN_COUNT; ++b) {
            if (s->btn_pressed[b]) {
                m->btn_pressed[b] = 1;
                m->btn_down[b] = 1;
                pressed_now = 1;
            }
            if (s->btn_down[b]) m->btn_down[b] = 1;
            if (s->btn_released[b]) m->btn_released[b] = 1;
        }
        if (s->mouse_in_window) {
            m->mouse_x = s->mouse_x;
            m->mouse_y = s->mouse_y;
            m->mouse_in_window = 1;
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
    if (app->focus == FOCUS_EDITOR && inp->focused) {
        f64 elapsed = now_sec - app->caret_blink_epoch;
        if (elapsed < 0.0) elapsed = 0.0;
        app->caret_visible = ((((i64)(elapsed / app->tw.caret_blink_sec)) & 1) == 0) ? 1 : 0;
    } else {
        app->caret_visible = 0;
    }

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
                (app->focus == FOCUS_FONT_SEARCH || app->focus == FOCUS_UPDATER_URL ||
                 app->focus == FOCUS_UPDATER_FALLBACK || app->focus == FOCUS_PALETTE ||
                 app->focus == FOCUS_KEYBIND_SEARCH || app->focus == FOCUS_LINK_LABEL ||
                 app->focus == FOCUS_LINK_URL || app->focus == FOCUS_COMMENT)) {
                note_handle_popover_text_input(app, inp, &pre_redraw);
            }
        } else if (note_views_w4_handle_input(app, inp, &pre_redraw)) {
            /* Search Panel dock handled text/key input */
        } else if (note_try_cycle_find_replace_focus(app, inp)) {
            pre_redraw = 1;
        } else if (app->focus == FOCUS_FIND && app->find_open) {
            b32 submit = 0;
            if (textbox_handle_input(&app->find_box, inp, &app->frame, &submit)) {
                app->find_query_hash = 0;
                pre_redraw = 1;
            }
            if (submit) {
                chrome_find_step(app, tab, (inp->mods & OS_MOD_SHIFT) != 0);
                pre_redraw = 1;
            }
        } else if (app->focus == FOCUS_REPLACE && app->replace_open) {
            b32 submit = 0;
            if (textbox_handle_input(&app->replace_box, inp, &app->frame, &submit)) pre_redraw = 1;
            if (submit && tab) {
                (void)doc_replace_current_ex(&tab->doc, textbox_str(&app->find_box), textbox_str(&app->replace_box),
                                             app->find_case_sensitive, app->find_whole_word, now_sec);
                chrome_find_step(app, tab, 0);
                note_mark_scratch_edited(app, tab, now_sec);
                pre_redraw = 1;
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
            } else if (tab && syn_lang_is_table(tab->lang) && tab->md_wysiwyg && !tab->doc.is_binary) {
                note_table_handle_keys(app, tab, inp, now_sec, &pre_redraw);
            } else if (tab && tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg && !tab->doc.is_binary &&
                       md_tbl_is_active(tab)) {
                md_tbl_handle_keys(app, tab, inp, now_sec, &pre_redraw);
            } else if (!tab || !tab->hex_mode) {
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

    b32 mid_redraw = 0;
    NoteUi ui = {
        .app = app, .th = th, .now_sec = now_sec,
        .f = { .c = canvas, .inp = inp, .style = &uist, .scale = z, .dt = frame_dt,
               .allow_input = (app->popover == POP_NONE && !ca->autoscroll_swallow &&
                               app->autoscroll.mode == NOTE_AUTOSCROLL_IDLE) ? 1 : 0,
               .cursor = &cursor, .needs_redraw = &mid_redraw },
    };

    app->hover_tooltip.active = 0;
    app->hover_tooltip.visible_now = 0;
    PROF_BEGIN("note_fast_paint");
    b32 fast_hit = !inp->drag_hovering && app->overlay_count <= 0 && !note_diff_is_active(app) &&
                   ((!note_polish_fast_paint_blocked(app, tab) && note_try_fast_paint(&ui, tab, ca)) ||
                    note_try_popover_fast_paint(&ui, ca));
    PROF_END();
    if (fast_hit) {
        if (ca->hit_tooltip) note_draw_hover_tooltip(&ui);
        note_ime_finish_frame(app, inp, ime_pre);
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

    note_toast_tick_dismiss(app, now_sec);
    note_views_render_editor_area(&ui, tab, ca);
    PROF_BEGIN("note_status_popovers");
    if (!app->distraction_free) draw_status_bar(&ui, tab, ca);
    if (pop_before == POP_NONE && app->popover != POP_NONE) ca->clicked_chrome_toggle = 1;
    if (app->popover != POP_NONE) {
        ui.f.allow_input = 1;
        note_draw_popovers(&ui, ca);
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
    if (!app->distraction_free && app->popover == POP_NONE &&
        !inp->drag_hovering && app->tab_hover_idx >= 0) {
        note_draw_tab_preview_card(&ui);
        app->fast_paint.valid = 0;
    }
    PROF_END();
    note_ime_finish_frame(app, inp, ime_pre);
    if (app->fast_paint.valid) app->fast_paint.last_cursor = cursor;
    os_set_cursor(cursor);
    app->immediate_redraw = mid_redraw || app->synth_click_release_pending || app->has_synth_inp;
    return app->animating;
}

b32 note_app_save_frame_png_rect(NoteApp *app, const u32 *live_px, i32 live_w, i32 live_h,
                                 const Rect *crop_rect, const char *png_path,
                                 i32 *out_w, i32 *out_h, isize *out_bytes) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (out_bytes) *out_bytes = 0;
    if (!app || !png_path || !png_path[0]) return 0;

    i32 w = live_w;
    i32 h = live_h;
    const u32 *px = live_px;
    u32 *tmp_px = 0;
    if (!px || w <= 0 || h <= 0) {
        w = i32_clamp(NV_CAPTURE_MIN_W, (app->saved_win.w >= NV_CAPTURE_MIN_W) ? app->saved_win.w : NV_CAPTURE_DEF_W, NV_CAPTURE_MAX_DIM);
        h = i32_clamp(NV_CAPTURE_MIN_H, (app->saved_win.h >= NV_CAPTURE_MIN_H) ? app->saved_win.h : NV_CAPTURE_DEF_H, NV_CAPTURE_MAX_DIM);
        tmp_px = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
        if (!tmp_px) return 0;
        SwCanvas cv;
        canvas_init(&cv, tmp_px, w, h);
        OS_Input inp = { .win_w = w, .win_h = h, .visible = 1, .focused = 1,
                         .mouse_x = IDX_NONE, .mouse_y = IDX_NONE, .exposed = 1, .refresh_hz = OS_HZ_DEFAULT };
        b32 prev_skip = app->skip_bg_in_render;
        app->skip_bg_in_render = 1;
        app->fast_paint.valid = 0;
        app->pop_fast_paint.valid = 0;
        f64 now = (app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec();
        (void)note_app_update_and_render(app, &inp, &cv, now);
        app->skip_bg_in_render = prev_skip;
        px = tmp_px;
    }

    const u32 *enc_px = px;
    i32 enc_w = w;
    i32 enc_h = h;
    u32 *crop_px = 0;
    if (crop_rect) {
        i32 x0 = i32_clamp(0, crop_rect->x, w);
        i32 y0 = i32_clamp(0, crop_rect->y, h);
        enc_w = i32_clamp(x0, crop_rect->x + crop_rect->w, w) - x0;
        enc_h = i32_clamp(y0, crop_rect->y + crop_rect->h, h) - y0;
        crop_px = (enc_w > 0 && enc_h > 0) ? (u32 *)os_mem_alloc((usize)enc_w * (usize)enc_h * sizeof(u32)) : 0;
        if (!crop_px) {
            os_mem_free(tmp_px);
            return 0;
        }
        for (i32 row = 0; row < enc_h; ++row) {
            mem_copy(crop_px + (usize)row * (usize)enc_w,
                     px + (usize)(y0 + row) * (usize)w + (usize)x0, (usize)enc_w * sizeof(u32));
        }
        enc_px = crop_px;
    }

    u8 *png = 0;
    isize png_len = 0;
    b32 enc_ok = os_encode_png(enc_px, enc_w, enc_h, &png, &png_len);
    os_mem_free(crop_px);
    os_mem_free(tmp_px);
    if (!enc_ok || !png || png_len <= 0) {
        os_mem_free(png);
        return 0;
    }
    b32 wrote = os_fs_write_file_atomic(png_path, png, png_len);
    os_mem_free(png);
    if (!wrote) return 0;
    if (out_w) *out_w = enc_w;
    if (out_h) *out_h = enc_h;
    if (out_bytes) *out_bytes = png_len;
    return 1;
}

b32 note_app_save_frame_png(NoteApp *app, const u32 *live_px, i32 live_w, i32 live_h,
                            const char *png_path, i32 *out_w, i32 *out_h, isize *out_bytes) {
    return note_app_save_frame_png_rect(app, live_px, live_w, live_h, 0, png_path, out_w, out_h, out_bytes);
}
