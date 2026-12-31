#pragma once

/*
 * app/note_compare_pop.h — Compare Source Picker Modal Popover (Pure C11).
 *
 * Included by app/note_popovers.c after app/note_pop_hdr.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_diff.h"

enum {
    CMPOP_MIN_W         = 300,
    CMPOP_MIN_H         = 160,
    CMPOP_PAD_MIN       = 6,
    CMPOP_ROW_MIN_H     = 20,
    CMPOP_SEC_MIN_H     = 16,
    CMPOP_GAP_MIN       = 4,
    CMPOP_QUICK_COUNT   = 3,
    CMPOP_MAX_ITEMS     = 3 + NOTE_MAX_TABS,
    CMPOP_ACT_SAVED     = 0,
    CMPOP_ACT_CLIPBOARD = 1,
    CMPOP_ACT_FILE      = 2,
    CMPOP_ACT_TAB_BASE  = 3,
};

static const f32 CMPOP_W_DP     = 420.0f;
static const f32 CMPOP_MAX_H_DP = 400.0f;
static const f32 CMPOP_PAD_DP   = 8.0f;
static const f32 CMPOP_ROW_H_DP = 25.0f;
static const f32 CMPOP_SEC_H_DP = 20.0f;
static const f32 CMPOP_GAP_DP   = 6.0f;

static b32 note_compare_can_saved(const NoteApp *app) {
    const NoteTab *tab = (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab] : 0;
    const NoteDiffView *dv = note_diff_get(app);
    if (dv && dv->active && (app->diff_pick_side == 0 || app->diff_pick_side == 1)) {
        const NoteDiffSide *other = (app->diff_pick_side == 0) ? &dv->right : &dv->left;
        if (other->kind == DIFF_SRC_TAB && other->tab_idx >= 0 && other->tab_idx < app->tab_count) {
            tab = &app->tabs[other->tab_idx];
        }
    }
    return (tab && !tab->is_scratch && tab->path[0]) ? 1 : 0;
}

static i32 note_compare_item_count(const NoteApp *app) {
    if (!app) return CMPOP_QUICK_COUNT;
    return CMPOP_QUICK_COUNT + i32_clamp(0, app->tab_count, NOTE_MAX_TABS);
}

static b32 note_compare_item_enabled(const NoteApp *app, i32 idx) {
    if (idx == CMPOP_ACT_SAVED) return note_compare_can_saved(app);
    return (idx >= 0 && idx < note_compare_item_count(app)) ? 1 : 0;
}

static i32 note_compare_step_idx(const NoteApp *app, i32 cur, i32 delta) {
    i32 count = note_compare_item_count(app);
    if (count <= 0) return IDX_NONE;
    i32 idx = cur;
    for (i32 tries = 0; tries < count; ++tries) {
        idx = note_pop_step_kbd_idx(idx, delta, count);
        if (note_compare_item_enabled(app, idx)) return idx;
    }
    return IDX_NONE;
}

static void note_compare_exec_item(NoteApp *app, i32 idx) {
    if (!app || !note_compare_item_enabled(app, idx)) return;
    i32 pick_side = app->diff_pick_side;
    NoteDiffView *dv = note_diff_get(app);
    b32 dv_act = (dv && dv->active) ? 1 : 0;

    if (idx == CMPOP_ACT_FILE) {
        app->pending_diff_open = 1;
        note_app_close_popover(app, 0);
        if (!note_jobs_open_dialog_async(app->last_open_dir)) {
            ArenaTemp scratch = scratch_begin(0, 0);
            char *path = arena_push(scratch.arena, char, PATH_CAP);
            b32 ok = os_dialog_open_file("Compare With File", app->last_open_dir, path, PATH_CAP);
            app->pending_diff_open = 0;
            if (ok && path[0]) {
                i32 side = (pick_side == 0 || pick_side == 1) ? pick_side : 1;
                i32 other_tab = app->active_tab;
                if (dv_act) {
                    const NoteDiffSide *other = (side == 0) ? &dv->right : &dv->left;
                    if (other->kind == DIFF_SRC_TAB && other->tab_idx >= 0 && other->tab_idx < app->tab_count) {
                        other_tab = other->tab_idx;
                    }
                }
                (void)note_diff_open_file(app, other_tab, path, side);
            }
            scratch_end(scratch);
        }
        return;
    }

    note_app_close_popover(app, 0);

    if (idx == CMPOP_ACT_SAVED) {
        i32 ref_tab = app->active_tab;
        if (dv_act && (pick_side == 0 || pick_side == 1)) {
            const NoteDiffSide *other = (pick_side == 0) ? &dv->right : &dv->left;
            if (other->kind == DIFF_SRC_TAB && other->tab_idx >= 0 && other->tab_idx < app->tab_count) {
                ref_tab = other->tab_idx;
            }
        }
        if (pick_side == 1 && ref_tab >= 0 && ref_tab < app->tab_count &&
            !app->tabs[ref_tab].is_scratch && app->tabs[ref_tab].path[0]) {
            (void)note_diff_open_file(app, ref_tab, app->tabs[ref_tab].path, 1);
        } else {
            (void)note_diff_open_saved(app, ref_tab);
        }
        return;
    }

    if (idx == CMPOP_ACT_CLIPBOARD) {
        i32 ref_tab = app->active_tab;
        if (dv_act && (pick_side == 0 || pick_side == 1)) {
            const NoteDiffSide *other = (pick_side == 0) ? &dv->right : &dv->left;
            if (other->kind == DIFF_SRC_TAB && other->tab_idx >= 0 && other->tab_idx < app->tab_count) {
                ref_tab = other->tab_idx;
            }
        }
        if (note_diff_open_clipboard(app, ref_tab)) {
            dv = note_diff_get(app);
            if (dv && dv->active) {
                if ((pick_side == 0 && dv->right.kind == DIFF_SRC_CLIPBOARD) ||
                    (pick_side == 1 && dv->left.kind == DIFF_SRC_CLIPBOARD)) {
                    note_diff_swap_sides(app);
                }
            }
        }
        return;
    }

    i32 ti = idx - CMPOP_ACT_TAB_BASE;
    if (ti < 0 || ti >= app->tab_count) return;

    if (dv_act && (pick_side == 0 || pick_side == 1)) {
        const NoteDiffSide *other = (pick_side == 0) ? &dv->right : &dv->left;
        if (other->kind == DIFF_SRC_TAB && other->tab_idx >= 0 && other->tab_idx < app->tab_count) {
            if (pick_side == 0) (void)note_diff_open_tabs(app, ti, other->tab_idx);
            else (void)note_diff_open_tabs(app, other->tab_idx, ti);
        } else if ((other->kind == DIFF_SRC_FILE || other->kind == DIFF_SRC_SAVED) && other->path[0]) {
            const char *path_cp = str_to_cstr(&app->frame, str_from_cstr(other->path));
            (void)note_diff_open_file(app, ti, path_cp, (pick_side == 0) ? 1 : 0);
        } else if (other->kind == DIFF_SRC_CLIPBOARD) {
            if (note_diff_open_clipboard(app, ti)) {
                dv = note_diff_get(app);
                if (dv && dv->active) {
                    if ((pick_side == 0 && dv->left.kind == DIFF_SRC_CLIPBOARD) ||
                        (pick_side == 1 && dv->right.kind == DIFF_SRC_CLIPBOARD)) {
                        note_diff_swap_sides(app);
                    }
                }
            }
        } else {
            (void)note_diff_open_tabs(app, pick_side == 0 ? ti : app->active_tab,
                                      pick_side == 0 ? app->active_tab : ti);
        }
    } else {
        (void)note_diff_open_tabs(app, app->active_tab, ti);
    }
}

static Rect note_compare_calc_rect(const NoteApp *app, i32 win_w, i32 win_h, f32 z) {
    i32 hdr_h = note_pop_hdr_height(z);
    i32 pad = ui_sc(z, CMPOP_PAD_DP, CMPOP_PAD_MIN);
    i32 row_h = ui_sc(z, CMPOP_ROW_H_DP, CMPOP_ROW_MIN_H);
    i32 sec_h = ui_sc(z, CMPOP_SEC_H_DP, CMPOP_SEC_MIN_H);
    i32 gap = ui_sc(z, CMPOP_GAP_DP, CMPOP_GAP_MIN);
    i32 ntabs = i32_clamp(0, app ? app->tab_count : 0, NOTE_MAX_TABS);

    i32 content_h = sec_h + CMPOP_QUICK_COUNT * row_h + gap + 1 + gap + sec_h + i32_max(1, ntabs) * row_h;
    i32 want_h = 2 + hdr_h + 1 + pad * 2 + content_h;
    i32 max_h = i32_min(ui_sc(z, CMPOP_MAX_H_DP, CMPOP_MIN_H), i32_max(CMPOP_MIN_H, win_h - POP_EDGE_PAD));
    i32 pw = note_pop_fit_dim(z, CMPOP_W_DP, CMPOP_MIN_W, win_w - POP_EDGE_PAD);
    i32 ph = i32_min(want_h, max_h);
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static b32 note_compare_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    (void)now_sec;
    if (!app || !inp || app->popover != POP_COMPARE || inp->key_count <= 0) return 0;
    i32 count = note_compare_item_count(app);
    b32 consumed = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            app->pop_kbd_idx = note_compare_step_idx(app, app->pop_kbd_idx, (k == OS_KEY_DOWN) ? 1 : -1);
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
            i32 pick = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count &&
                        note_compare_item_enabled(app, app->pop_kbd_idx))
                           ? app->pop_kbd_idx
                           : note_compare_step_idx(app, IDX_NONE, 1);
            if (pick >= 0) {
                note_compare_exec_item(app, pick);
                if (out_redraw) *out_redraw = 1;
            }
            return 1;
        }
    }
    return consumed;
}

static void note_compare_draw_sec_hdr(SwCanvas *c, const ThemePalette *th, Rect r, Str lbl,
                                      i32 fpx, i32 text_pad) {
    OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, fpx);
    canvas_push_clip(c, r);
    draw_text(c, OS_FONT_BOLD, fpx, r.x + text_pad, r.y + (r.h - fm.line_height) / 2, lbl, th->muted_text);
    canvas_pop_clip(c);
}

static void note_draw_compare_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, CMPOP_PAD_DP, CMPOP_PAD_MIN);
    i32 row_h = ui_sc(z, CMPOP_ROW_H_DP, CMPOP_ROW_MIN_H);
    i32 sec_h = ui_sc(z, CMPOP_SEC_H_DP, CMPOP_SEC_MIN_H);
    i32 gap = ui_sc(z, CMPOP_GAP_DP, CMPOP_GAP_MIN);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(puf, th, &hdr_r)) {
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        return;
    }
    Str title = (app->diff_pick_side == 0) ? STR("Pick Left Source")
                                           : ((app->diff_pick_side == 1) ? STR("Pick Right Source")
                                                                         : STR("Compare Files"));
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, title);

    Rect inner = rect_pad(client, pad);
    if (inner.w < 1 || inner.h < 1) return;

    i32 ntabs = i32_clamp(0, app->tab_count, NOTE_MAX_TABS);
    f32 tot_h = (f32)(sec_h + CMPOP_QUICK_COUNT * row_h + gap + 1 + gap + sec_h + i32_max(1, ntabs) * row_h);
    Rect list_sb = {0};
    b32 need_sb = note_pop_split_sb(&inner, tot_h, sb_w, &list_sb);
    Rect list_r = inner;
    if (list_r.w < 1 || list_r.h < 1) return;

    note_pop_step_scroll(ui, list_r, tot_h, &app->lang_pop_scroll);
    UiFrame list_f = *puf;
    list_f.allow_input = pop_allow_click && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);

    i32 clicked_idx = IDX_NONE;
    b32 can_saved = note_compare_can_saved(app);
    const NoteDiffView *dv = note_diff_get(app);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    canvas_push_clip(c, list_r);
    Rect rem = rect_make(list_r.x, list_r.y - (i32)app->lang_pop_scroll.cur_y, list_r.w, (i32)tot_h);

    Rect s1 = rect_cut_top(&rem, sec_h);
    if (s1.y + s1.h >= list_r.y && s1.y <= list_r.y + list_r.h) {
        note_compare_draw_sec_hdr(c, th, s1, STR("Quick Compare"), f12, text_pad);
    }

    static const char *const kQuickLabels[CMPOP_QUICK_COUNT] = {
        "Saved Version on Disk",
        "Clipboard Contents",
        "Choose File on Disk\xE2\x80\xA6",
    };
    for (i32 qi = 0; qi < CMPOP_QUICK_COUNT; ++qi) {
        Rect rr = rect_cut_top(&rem, row_h);
        if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
        if (qi == CMPOP_ACT_SAVED && !can_saved) {
            canvas_push_clip(c, rr);
            draw_text(c, OS_FONT_REGULAR, f12, rr.x + text_pad, rr.y + (rr.h - fm12.line_height) / 2,
                      str_from_cstr(kQuickLabels[qi]), th->muted_text);
            Str hint = STR("No disk file");
            i32 hw = os_text_width(OS_FONT_REGULAR, f12, hint);
            draw_text(c, OS_FONT_REGULAR, f12, rr.x + rr.w - text_pad - hw,
                      rr.y + (rr.h - fm12.line_height) / 2, hint, th->muted_text);
            canvas_pop_clip(c);
        } else {
            b32 sel = (app->pop_kbd_idx == qi) ? 1 : 0;
            if (ui_list_row(&list_f, rr, str_from_cstr(kQuickLabels[qi]), STR_EMPTY,
                            f12, sel, pop_allow_click).clicked) {
                clicked_idx = qi;
            }
        }
    }

    (void)rect_cut_top(&rem, gap);
    Rect div = rect_cut_top(&rem, 1);
    if (div.y >= list_r.y && div.y < list_r.y + list_r.h) draw_rect_fill(c, div, th->bar_border);
    (void)rect_cut_top(&rem, gap);

    Rect s2 = rect_cut_top(&rem, sec_h);
    if (s2.y + s2.h >= list_r.y && s2.y <= list_r.y + list_r.h) {
        note_compare_draw_sec_hdr(c, th, s2, STR("Open Tabs"), f12, text_pad);
    }

    if (ntabs <= 0) {
        Rect er = rect_cut_top(&rem, row_h);
        draw_text(c, OS_FONT_REGULAR, f12, er.x + text_pad, er.y + (er.h - fm12.line_height) / 2,
                  STR("No open tabs"), th->muted_text);
    } else {
        for (i32 ti = 0; ti < ntabs; ++ti) {
            Rect rr = rect_cut_top(&rem, row_h);
            if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
            const NoteTab *t = &app->tabs[ti];
            Str tag = STR_EMPTY;
            if (dv && dv->active && dv->left.kind == DIFF_SRC_TAB && dv->left.tab_idx == ti) tag = STR("Left");
            else if (dv && dv->active && dv->right.kind == DIFF_SRC_TAB && dv->right.tab_idx == ti) tag = STR("Right");
            else if (ti == app->active_tab) tag = STR("Active");

            i32 tw = (tag.len > 0) ? os_text_width(OS_FONT_REGULAR, f12, tag) : 0;
            i32 max_lbl_w = i32_max(POP_ROW_MIN_SZ, list_r.w - tw - text_pad * POP_ROW_TEXT_GAP_MUL);
            Str raw_t = t->display_title[0] ? str_from_cstr(t->display_title) : STR("Untitled");
            Str fit_t = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_t, max_lbl_w);
            b32 sel = (app->pop_kbd_idx == CMPOP_ACT_TAB_BASE + ti) ? 1 : 0;
            if (ui_list_row(&list_f, rr, fit_t, tag, f12, sel, pop_allow_click).clicked) {
                clicked_idx = CMPOP_ACT_TAB_BASE + ti;
            }
        }
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->lang_pop_scroll);

    if (clicked_idx >= 0) {
        note_compare_exec_item(app, clicked_idx);
        *ui->f.needs_redraw = 1;
    }
}
