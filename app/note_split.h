#pragma once

/*
 * app/note_split.h — Side-by-Side Split Editor (Same-File & Multi-Tab, Graceful Auto-Margins).
 *
 * Included by app/note_views.c (via app/note_views_dock.h).
 * Pure C11, zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_ui.h"

enum {
    NSPLIT_MIN_TOTAL_W   = 480,
    NSPLIT_MIN_PANE_W    = 160,
    NSPLIT_MIN_BODY_H    = 40,
    NSPLIT_DIV_MIN_W     = 4,
    NSPLIT_HDR_MIN_H     = 18,
    NSPLIT_ACCENT_H      = 2,
    NSPLIT_PAD_X_MIN     = 6,
    NSPLIT_BTN_PAD_MIN   = 6,
    NSPLIT_CLOSE_MIN_W   = 20,
    NSPLIT_TITLE_BUF_CAP = 128,
    NSPLIT_MIN_TITLE_W   = 40,
    NSPLIT_MIN_PANE_DIV  = 3,
    NSPLIT_PICKER_ROW_MIN = 20,
    NSPLIT_PICKER_MAX_H  = 240,
    NSPLIT_PICKER_MIN_W  = 160,
    NSPLIT_PICKER_PAD_X  = 8,
    NSPLIT_VBAR_MIN_W    = 14,
    NSPLIT_FOCUS_BORDER_A = 140,
    NSPLIT_TINT_NUM      = 28,
    NSPLIT_TINT_DEN      = 100,
};

static const f32 NSPLIT_RATIO_DEF   = 0.50f;
static const f32 NSPLIT_RATIO_MIN   = 0.20f;
static const f32 NSPLIT_RATIO_MAX   = 0.80f;
static const f32 NSPLIT_RATIO_EPS   = 0.10f;
static const f32 NSPLIT_DIV_W_DP    = 4.0f;
static const f32 NSPLIT_HDR_H_DP    = 22.0f;
static const f32 NSPLIT_PAD_X_DP    = 8.0f;
static const f32 NSPLIT_BTN_PAD_DP  = 10.0f;
static const f32 NSPLIT_CLOSE_W_DP  = 22.0f;
static const f32 NSPLIT_ROUND_HALF  = 0.5f;
static const f32 NSPLIT_VBAR_W_DP   = 16.0f;
static const f32 NSPLIT_PICKER_ROW_DP = 22.0f;

typedef struct {
    i64           top_line;
    i32           top_subrow;
    f32           scroll_px_off;
    f32           scroll_rem_px;
    f32           scroll_vel_px;
    i32           scroll_x;
    i64           cursor;
    i64           sel_anchor;
    b32           has_sel;
    b32           max_scroll_valid;
    b32           dragging_vbar;
    b32           dragging_hbar;
    b32           selecting_text;
    DragTextState drag_text_state;
} NoteSplitSavedPane;

static f32   g_split_sec_rem_px = 0.0f;
static f32   g_split_sec_vel_px = 0.0f;
static f32   g_split_sec_wp_scroll_y = 0.0f;
static f32   g_split_sec_wp_scroll_rem = 0.0f;
static f32   g_split_sec_wp_scroll_vel = 0.0f;
static i32   g_split_sec_wp_cur_page = 1;
static i32   g_split_sec_wp_page_count = 1;
static b32   g_split_sec_wp_center_req = 0;
static void *g_split_sec_wp_pages = 0;
static b32   g_split_picker_open = 0;
static b32   g_split_sync_armed = 0;
static i64   g_split_last_primary_top = 0;
static i64   g_split_last_secondary_top = 0;
static i32   g_split_last_primary_idx = IDX_NONE;
static i32   g_split_last_secondary_idx = IDX_NONE;

static void note_split_free_sec_wp_cache(void) {
    if (!g_split_sec_wp_pages) return;
    NoteWordPageCache *pc = (NoteWordPageCache *)g_split_sec_wp_pages;
    os_mem_free(pc->rows);
    os_mem_free(pc->page_first_row);
    os_mem_free(pc);
    g_split_sec_wp_pages = 0;
}

static void note_split_seed_from_tab(NoteApp *app, const NoteTab *t) {
    if (!app || !t) return;
    app->split_top_line = t->top_line;
    app->split_top_sub = t->top_subrow;
    app->split_scroll_px = t->scroll_px_off;
    app->split_scroll_x = t->scroll_x;
    app->split_cursor = t->doc.cursor;
    app->split_sel_anchor = t->doc.sel_anchor;
    app->split_has_sel = t->doc.has_sel;
    g_split_sec_rem_px = 0.0f;
    g_split_sec_vel_px = 0.0f;
    const NoteTabV3Ext *ext = note_tab_v3_get(t);
    g_split_sec_wp_scroll_y = ext ? ext->word_page_scroll_y : 0.0f;
    g_split_sec_wp_scroll_rem = 0.0f;
    g_split_sec_wp_scroll_vel = 0.0f;
    g_split_sec_wp_cur_page = (ext && ext->word_cur_page > 0) ? ext->word_cur_page : 1;
    g_split_sec_wp_page_count = (ext && ext->word_page_count > 0) ? ext->word_page_count : 1;
    g_split_sec_wp_center_req = 0;
    note_split_free_sec_wp_cache();
}

static void note_split_clamp_tab_state(NoteTab *t) {
    if (!t) return;
    i64 max_b = i64_max(0, t->doc.total_bytes);
    i64 max_ln = i64_max(0, doc_total_lines(&t->doc) - 1);
    t->doc.cursor = i64_clamp(0, t->doc.cursor, max_b);
    t->doc.sel_anchor = i64_clamp(0, t->doc.sel_anchor, max_b);
    if (t->doc.cursor == t->doc.sel_anchor) t->doc.has_sel = 0;
    t->top_line = i64_clamp(0, t->top_line, max_ln);
    if (t->top_subrow < 0) t->top_subrow = 0;
    if (t->scroll_x < 0) t->scroll_x = 0;
    t->max_scroll_valid = 0;
}

static void note_split_swap_same_file_state(NoteApp *app, NoteTab *t) {
    if (!app || !t) return;
    i64 tmp_tl = t->top_line;
    i32 tmp_ts = t->top_subrow;
    f32 tmp_sp = t->scroll_px_off;
    i32 tmp_sx = t->scroll_x;
    i64 tmp_cu = t->doc.cursor;
    i64 tmp_an = t->doc.sel_anchor;
    b32 tmp_hs = t->doc.has_sel;
    f32 tmp_rm = t->scroll_rem_px;
    f32 tmp_vl = t->scroll_vel_px;

    t->top_line = app->split_top_line;
    t->top_subrow = app->split_top_sub;
    t->scroll_px_off = app->split_scroll_px;
    t->scroll_x = app->split_scroll_x;
    t->doc.cursor = app->split_cursor;
    t->doc.sel_anchor = app->split_sel_anchor;
    t->doc.has_sel = app->split_has_sel;
    t->scroll_rem_px = g_split_sec_rem_px;
    t->scroll_vel_px = g_split_sec_vel_px;

    app->split_top_line = tmp_tl;
    app->split_top_sub = tmp_ts;
    app->split_scroll_px = tmp_sp;
    app->split_scroll_x = tmp_sx;
    app->split_cursor = tmp_cu;
    app->split_sel_anchor = tmp_an;
    app->split_has_sel = tmp_hs;
    g_split_sec_rem_px = tmp_rm;
    g_split_sec_vel_px = tmp_vl;

    if (note_tab_v3_get(t) || g_split_sec_wp_pages || note_word_is_page_mode(t)) {
        NoteTabV3Ext *ext = note_tab_v3_ensure(t);
        if (ext) {
            f32 tmp_wy = ext->word_page_scroll_y;
            f32 tmp_wr = ext->word_page_scroll_rem;
            f32 tmp_wv = ext->word_page_scroll_vel;
            i32 tmp_cp = ext->word_cur_page;
            i32 tmp_pc = ext->word_page_count;
            b32 tmp_cr = ext->word_page_center_req;
            void *tmp_wp = ext->word_pages;
            ext->word_page_scroll_y = g_split_sec_wp_scroll_y;
            ext->word_page_scroll_rem = g_split_sec_wp_scroll_rem;
            ext->word_page_scroll_vel = g_split_sec_wp_scroll_vel;
            ext->word_cur_page = g_split_sec_wp_cur_page;
            ext->word_page_count = g_split_sec_wp_page_count;
            ext->word_page_center_req = g_split_sec_wp_center_req;
            ext->word_pages = g_split_sec_wp_pages;
            g_split_sec_wp_scroll_y = tmp_wy;
            g_split_sec_wp_scroll_rem = tmp_wr;
            g_split_sec_wp_scroll_vel = tmp_wv;
            g_split_sec_wp_cur_page = tmp_cp;
            g_split_sec_wp_page_count = tmp_pc;
            g_split_sec_wp_center_req = tmp_cr;
            g_split_sec_wp_pages = tmp_wp;
        }
    }

    note_split_clamp_tab_state(t);
}

void note_split_close(NoteApp *app) {
    if (!app) return;
    b32 was_active = app->split_active;
    app->split_active = 0;
    app->split_dragging = 0;
    app->split_focus_right = 0;
    app->split_tab = tab_h_nil();
    g_split_sec_rem_px = 0.0f;
    g_split_sec_vel_px = 0.0f;
    g_split_sec_wp_scroll_y = 0.0f;
    g_split_sec_wp_scroll_rem = 0.0f;
    g_split_sec_wp_scroll_vel = 0.0f;
    g_split_sec_wp_cur_page = 1;
    g_split_sec_wp_page_count = 1;
    g_split_sec_wp_center_req = 0;
    note_split_free_sec_wp_cache();
    g_split_picker_open = 0;
    g_split_sync_armed = 0;
    g_split_last_primary_idx = IDX_NONE;
    g_split_last_secondary_idx = IDX_NONE;
    app->fast_paint.valid = 0;
    NoteTab *tab = note_app_active_tab(app);
    if (tab) tab->max_scroll_valid = 0;
    if (was_active) note_app_set_status(app, "Split View closed");
}

void note_split_set_secondary_tab(NoteApp *app, i32 tab_idx) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return;
    app->split_active = 1;
    app->split_tab = tab_h_from_idx0(tab_idx);
    if (app->split_ratio <= NSPLIT_RATIO_EPS || app->split_ratio >= 1.0f - NSPLIT_RATIO_EPS) {
        app->split_ratio = NSPLIT_RATIO_DEF;
    }
    note_split_seed_from_tab(app, &app->tabs[tab_idx]);
    app->tabs[app->active_tab].max_scroll_valid = 0;
    app->tabs[tab_idx].max_scroll_valid = 0;
    g_split_sync_armed = 0;
    g_split_picker_open = 0;
    app->fast_paint.valid = 0;
}

void note_split_apply_sync_scroll(NoteApp *app) {
    if (!app || !app->split_active || !app->tabs || app->tab_count <= 0) {
        g_split_sync_armed = 0;
        return;
    }
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3 || !v3->split_sync_scroll) {
        g_split_sync_armed = 0;
        return;
    }
    i32 sec_idx = tab_h_to_idx0(app->split_tab);
    if (sec_idx < 0 || sec_idx >= app->tab_count) {
        g_split_sync_armed = 0;
        return;
    }
    NoteTab *pri = &app->tabs[app->active_tab];
    NoteTab *sec = &app->tabs[sec_idx];
    b32 same_file = (sec_idx == app->active_tab) ? 1 : 0;
    i64 pri_top = pri->top_line;
    i64 sec_top = same_file ? app->split_top_line : sec->top_line;
    if (!g_split_sync_armed || g_split_last_primary_idx != app->active_tab ||
        g_split_last_secondary_idx != sec_idx) {
        g_split_last_primary_top = pri_top;
        g_split_last_secondary_top = sec_top;
        g_split_last_primary_idx = app->active_tab;
        g_split_last_secondary_idx = sec_idx;
        g_split_sync_armed = 1;
        return;
    }
    i64 pri_delta = pri_top - g_split_last_primary_top;
    i64 sec_delta = sec_top - g_split_last_secondary_top;
    if (pri_delta != 0 && sec_delta == 0) {
        i64 max_sec = i64_max(0, doc_total_lines(&sec->doc) - 1);
        if (same_file) {
            app->split_top_line = i64_clamp(0, app->split_top_line + pri_delta, max_sec);
            sec_top = app->split_top_line;
        } else {
            sec->top_line = i64_clamp(0, sec->top_line + pri_delta, max_sec);
            sec->max_scroll_valid = 0;
            sec_top = sec->top_line;
        }
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
    } else if (sec_delta != 0 && pri_delta == 0) {
        i64 max_pri = i64_max(0, doc_total_lines(&pri->doc) - 1);
        pri->top_line = i64_clamp(0, pri->top_line + sec_delta, max_pri);
        pri->max_scroll_valid = 0;
        pri_top = pri->top_line;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
    }
    g_split_last_primary_top = pri_top;
    g_split_last_secondary_top = sec_top;
}

void note_split_toggle(NoteApp *app, b32 same_file) {
    if (!app || !app->tabs || app->tab_count <= 0) return;
    b32 want_same = same_file ? 1 : 0;
    b32 cur_same = (app->split_active && tab_h_to_idx0(app->split_tab) == app->active_tab) ? 1 : 0;
    if (app->split_active && want_same == cur_same) {
        note_split_close(app);
        note_app_set_status(app, "Split Editor OFF");
        return;
    }

    i32 target = app->active_tab;
    if (!want_same && app->tab_count > 1) {
        target = (app->active_tab + 1) % app->tab_count;
    }

    app->split_active = 1;
    app->split_tab = tab_h_from_idx0(target);
    app->split_focus_right = 0;
    app->split_dragging = 0;
    if (app->split_ratio <= NSPLIT_RATIO_EPS || app->split_ratio >= 1.0f - NSPLIT_RATIO_EPS) {
        app->split_ratio = NSPLIT_RATIO_DEF;
    }
    note_split_seed_from_tab(app, &app->tabs[target]);
    app->tabs[app->active_tab].max_scroll_valid = 0;
    app->tabs[target].max_scroll_valid = 0;
    g_split_sync_armed = 0;
    app->fast_paint.valid = 0;

    if (target == app->active_tab) {
        note_app_set_status(app, want_same ? "Split View: Same File"
                                           : "Split View: Same File (open another tab to compare)");
    } else {
        note_app_set_status(app, "Split View: Side-by-Side Tabs");
    }
}

void note_split_switch_focus(NoteApp *app) {
    if (!app || !app->split_active || !app->tabs || app->tab_count <= 0) return;
    if (tab_h_is_nil(app->split_tab) || tab_h_to_idx0(app->split_tab) >= app->tab_count) {
        app->split_tab = tab_h_from_idx0(app->active_tab);
    }

    app->split_focus_right = !app->split_focus_right;
    if (tab_h_to_idx0(app->split_tab) == app->active_tab) {
        note_split_swap_same_file_state(app, &app->tabs[app->active_tab]);
    } else {
        i32 prev = app->active_tab;
        app->active_tab = tab_h_to_idx0(app->split_tab);
        app->split_tab = tab_h_from_idx0(prev);
        app->tabs[app->active_tab].max_scroll_valid = 0;
        app->tabs[tab_h_to_idx0(app->split_tab)].max_scroll_valid = 0;
        note_app_sync_window_title(app);
    }

    app->focus = FOCUS_EDITOR;
    app->caret_blink_epoch = app->last_time_sec;
    app->caret_visible = 1;
    g_split_sync_armed = 0;
    app->fast_paint.valid = 0;
}

static Color note_split_tint_active(Color base, Color acc) {
    i32 inv = NSPLIT_TINT_DEN - NSPLIT_TINT_NUM;
    u8 r = (u8)(((i32)base.r * inv + (i32)acc.r * NSPLIT_TINT_NUM) / NSPLIT_TINT_DEN);
    u8 g = (u8)(((i32)base.g * inv + (i32)acc.g * NSPLIT_TINT_NUM) / NSPLIT_TINT_DEN);
    u8 b = (u8)(((i32)base.b * inv + (i32)acc.b * NSPLIT_TINT_NUM) / NSPLIT_TINT_DEN);
    return rgba(r, g, b, RGBA_MAX);
}

static UiBtnResult note_split_hdr_toggle_btn(NoteUi *ui, Rect r, Str lbl, i32 f11, b32 active) {
    UiFrame bf = ui->f;
    UiStyle bst = *ui->f.style;
    if (active) {
        bst.active_bg = note_split_tint_active(ui->th->active_bg, ui->th->accent_bg);
        bf.style = &bst;
    }
    UiBtnResult res = ui_button(&bf, r, lbl, f11, 1, active, 0, 1);
    if (active && r.w > 2) {
        draw_rect_fill(ui->f.c, rect_get_bottom(r, NSPLIT_ACCENT_H), ui->th->accent_bg);
    }
    return res;
}

static void note_split_draw_pane_hdr(NoteUi *ui, Rect hdr_r, i32 tab_idx, b32 is_focused,
                                     b32 is_right, b32 is_same, b32 *out_closed, b32 *out_toggled) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad_x = ui_sc(z, NSPLIT_PAD_X_DP, NSPLIT_PAD_X_MIN);
    i32 bpad = ui_sc(z, NSPLIT_BTN_PAD_DP, NSPLIT_BTN_PAD_MIN);

    note_surface_begin(c, NOTE_WT_CHROME_BAR, is_right ? STR("split_hdr_r") : STR("split_hdr_l"),
                       hdr_r, UI_WF_ALLOW_TEXT_CLIP);
    draw_rect_fill(c, hdr_r, is_focused ? th->bar_bg : th->tab_bg);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);
    if (is_focused) {
        draw_rect_fill(c, rect_get_top(hdr_r, NSPLIT_ACCENT_H), th->accent_bg);
    }

    Rect rem = rect_make(hdr_r.x, hdr_r.y, hdr_r.w, i32_max(1, hdr_r.h - 1));
    b32 hit_btn = 0;

    if (is_right) {
        i32 cw = i32_max(rem.h, ui_sc(z, NSPLIT_CLOSE_W_DP, NSPLIT_CLOSE_MIN_W));
        if (rem.w >= cw + NSPLIT_MIN_TITLE_W) {
            Rect cr = rect_cut_right(&rem, cw);
            UiBtnResult cres = ui_button(&ui->f, cr, STR("\xC3\x97"), f11, 1, 0, 0, 1);
            if (cres.hovered) {
                note_set_hover_tooltip(app, STR("Close Split View"), cr.x + cr.w / 2, cr.y + cr.h, 1, ui->now_sec);
                app->anchors.hit_tooltip = 1;
            }
            if (cres.clicked) {
                hit_btn = 1;
                if (out_closed) *out_closed = 1;
            }
        }

        Str mode_lbl = is_same ? STR("Same") : STR("Tab");
        Str mode_tip = is_same ? STR("Same-File Split (click to switch to other tab)")
                               : STR("Multi-Tab Split (click for same-file split)");
        i32 mw = os_text_width(OS_FONT_REGULAR, f11, mode_lbl) + bpad * 2;
        if (rem.w >= mw + NSPLIT_MIN_TITLE_W) {
            Rect mr = rect_cut_right(&rem, mw);
            UiBtnResult mres = note_split_hdr_toggle_btn(ui, mr, mode_lbl, f11, is_same);
            if (mres.hovered) {
                note_set_hover_tooltip(app, mode_tip, mr.x + mr.w / 2, mr.y + mr.h, 1, ui->now_sec);
                app->anchors.hit_tooltip = 1;
            }
            if (mres.clicked) {
                hit_btn = 1;
                if (out_toggled) *out_toggled = 1;
            }
        }

        NoteAppV3State *v3 = note_app_v3_ensure(app);
        b32 sync_on = (v3 && v3->split_sync_scroll) ? 1 : 0;
        Str sync_lbl = STR("Sync");
        i32 sw = os_text_width(OS_FONT_REGULAR, f11, sync_lbl) + bpad * 2;
        if (rem.w >= sw + NSPLIT_MIN_TITLE_W) {
            Rect sr = rect_cut_right(&rem, sw);
            UiBtnResult sres = note_split_hdr_toggle_btn(ui, sr, sync_lbl, f11, sync_on);
            if (sres.hovered) {
                note_set_hover_tooltip(app, STR("Sync Vertical Scroll"), sr.x + sr.w / 2, sr.y + sr.h, 1, ui->now_sec);
                app->anchors.hit_tooltip = 1;
            }
            if (sres.clicked && v3) {
                hit_btn = 1;
                v3->split_sync_scroll = !v3->split_sync_scroll;
                g_split_sync_armed = 0;
                *ui->f.needs_redraw = 1;
            }
        }
    }

    if (!is_focused && !hit_btn && ui->f.allow_input &&
        ui_region_contains(rem, ui->f.inp->mouse_x, ui->f.inp->mouse_y) &&
        ui->f.inp->btn_pressed[OS_MBTN_LEFT]) {
        g_split_picker_open = !g_split_picker_open;
        *ui->f.needs_redraw = 1;
    }

    const NoteTab *t = (tab_idx >= 0 && tab_idx < app->tab_count) ? &app->tabs[tab_idx] : 0;
    const char *raw_name = (t && t->display_title[0]) ? t->display_title : "Untitled";
    Str title = !is_focused
                    ? str_fmt(&app->frame, "%s%s \xE2\x96\xBE", raw_name, (t && t->doc.dirty) ? " *" : "")
                    : ((t && t->doc.dirty)
                           ? str_fmt(&app->frame, "%s *", raw_name)
                           : str_from_cstr(raw_name));
    Rect tr = rect_pad_xy(rem, pad_x, 0);
    if (tr.w > 0) {
        OS_FontStyle fst = is_focused ? OS_FONT_BOLD : OS_FONT_REGULAR;
        OS_FontMetrics fm = os_font_metrics(fst, f11);
        char ebuf[NSPLIT_TITLE_BUF_CAP];
        Str fit = ui_ellipsize_text(title, fst, f11, tr.w, ebuf, (isize)sizeof(ebuf));
        canvas_push_clip(c, tr);
        draw_text(c, fst, f11, tr.x, tr.y + (tr.h - fm.line_height) / 2,
                  fit, is_focused ? th->text : th->muted_text);
        canvas_pop_clip(c);
    }

    note_surface_end(c);
}

static struct {
    b32 dragging_vbar;
    i32 vbar_grab_y;
} g_split_sec_vbar = {0};

static void note_split_draw_secondary(NoteUi *ui, Rect sec_r, void (*draw_one)(NoteUi *, Rect)) {
    NoteApp *app = ui->app;
    i32 saved_active = app->active_tab;
    b32 same_file = (tab_h_to_idx0(app->split_tab) == saved_active) ? 1 : 0;
    NoteTab *cur_tab = &app->tabs[saved_active];
    NoteSplitSavedPane saved;
    mem_zero(&saved, sizeof(saved));
    i32 saved_vbar_grab_y = 0;
    NoteTabV3Ext *sec_ext = 0;
    f32 saved_wp_y = 0.0f;
    f32 saved_wp_rem = 0.0f;
    f32 saved_wp_vel = 0.0f;
    i32 saved_wp_cur = 1;
    i32 saved_wp_cnt = 1;
    b32 saved_wp_creq = 0;
    void *saved_wp_pages = 0;

    if (same_file) {
        saved.top_line = cur_tab->top_line;
        saved.top_subrow = cur_tab->top_subrow;
        saved.scroll_px_off = cur_tab->scroll_px_off;
        saved.scroll_rem_px = cur_tab->scroll_rem_px;
        saved.scroll_vel_px = cur_tab->scroll_vel_px;
        saved.scroll_x = cur_tab->scroll_x;
        saved.cursor = cur_tab->doc.cursor;
        saved.sel_anchor = cur_tab->doc.sel_anchor;
        saved.has_sel = cur_tab->doc.has_sel;
        saved.max_scroll_valid = cur_tab->max_scroll_valid;
        saved.dragging_vbar = cur_tab->dragging_vbar;
        saved.dragging_hbar = cur_tab->dragging_hbar;
        saved.selecting_text = cur_tab->selecting_text;
        saved.drag_text_state = cur_tab->drag_text_state;
        saved_vbar_grab_y = cur_tab->vbar_grab_y;

        if (note_word_is_page_mode(cur_tab) || cur_tab->v3_ext || g_split_sec_wp_pages) {
            sec_ext = note_tab_v3_ensure(cur_tab);
            if (sec_ext) {
                saved_wp_y = sec_ext->word_page_scroll_y;
                saved_wp_rem = sec_ext->word_page_scroll_rem;
                saved_wp_vel = sec_ext->word_page_scroll_vel;
                saved_wp_cur = sec_ext->word_cur_page;
                saved_wp_cnt = sec_ext->word_page_count;
                saved_wp_creq = sec_ext->word_page_center_req;
                saved_wp_pages = sec_ext->word_pages;
                sec_ext->word_page_scroll_y = g_split_sec_wp_scroll_y;
                sec_ext->word_page_scroll_rem = g_split_sec_wp_scroll_rem;
                sec_ext->word_page_scroll_vel = g_split_sec_wp_scroll_vel;
                sec_ext->word_cur_page = g_split_sec_wp_cur_page;
                sec_ext->word_page_count = g_split_sec_wp_page_count;
                sec_ext->word_page_center_req = 0;
                sec_ext->word_pages = g_split_sec_wp_pages;
            }
        }

        cur_tab->top_line = app->split_top_line;
        cur_tab->top_subrow = app->split_top_sub;
        cur_tab->scroll_px_off = app->split_scroll_px;
        cur_tab->scroll_rem_px = g_split_sec_rem_px;
        cur_tab->scroll_vel_px = g_split_sec_vel_px;
        cur_tab->scroll_x = app->split_scroll_x;
        cur_tab->doc.cursor = app->split_cursor;
        cur_tab->doc.sel_anchor = app->split_sel_anchor;
        cur_tab->doc.has_sel = app->split_has_sel;
        if (!ui->f.inp->btn_down[OS_MBTN_LEFT]) {
            g_split_sec_vbar.dragging_vbar = 0;
            g_split_sec_vbar.vbar_grab_y = 0;
        }
        cur_tab->dragging_vbar = g_split_sec_vbar.dragging_vbar;
        cur_tab->vbar_grab_y = g_split_sec_vbar.vbar_grab_y;
        cur_tab->dragging_hbar = 0;
        cur_tab->selecting_text = 0;
        cur_tab->drag_text_state = DRAG_TEXT_IDLE;
        note_split_clamp_tab_state(cur_tab);
    } else {
        app->active_tab = tab_h_to_idx0(app->split_tab);
    }

    const OS_Input *orig_inp = ui->f.inp;
    OS_Input *sec_inp = arena_push(&app->frame, OS_Input, 1);
    *sec_inp = *orig_inp;
    sec_inp->key_count = 0;
    sec_inp->text_len = 0;
    sec_inp->ime_active = 0;
    sec_inp->ime_len = 0;
    sec_inp->focused = 0;
    i32 vbar_w = ui_sc(ui->f.scale, NSPLIT_VBAR_W_DP, NSPLIT_VBAR_MIN_W);
    b32 over_vbar = ui->f.allow_input && !app->split_dragging &&
                    ui_region_contains(rect_make(sec_r.x + sec_r.w - vbar_w, sec_r.y, vbar_w, sec_r.h),
                                       orig_inp->mouse_x, orig_inp->mouse_y);
    b32 keep_vbar_drag = (over_vbar || app->tabs[app->active_tab].dragging_vbar) ? 1 : 0;
    for (i32 bi = 0; bi < OS_MBTN_COUNT; ++bi) {
        if (keep_vbar_drag && bi == OS_MBTN_LEFT) continue;
        sec_inp->btn_down[bi] = 0;
        sec_inp->btn_pressed[bi] = 0;
        sec_inp->btn_released[bi] = 0;
    }

    b32 hover_sec = ui->f.allow_input && !app->split_dragging &&
                    ui_region_contains(sec_r, orig_inp->mouse_x, orig_inp->mouse_y);
    if (!hover_sec) {
        sec_inp->scroll_x = 0.0f;
        sec_inp->scroll_y = 0.0f;
    }

    NoteUi sec_ui = *ui;
    sec_ui.f.inp = sec_inp;
    sec_ui.f.allow_input = hover_sec;
    draw_one(&sec_ui, sec_r);

    if (same_file) {
        app->split_top_line = cur_tab->top_line;
        app->split_top_sub = cur_tab->top_subrow;
        app->split_scroll_px = cur_tab->scroll_px_off;
        app->split_scroll_x = cur_tab->scroll_x;
        g_split_sec_rem_px = cur_tab->scroll_rem_px;
        g_split_sec_vel_px = cur_tab->scroll_vel_px;

        cur_tab->top_line = saved.top_line;
        cur_tab->top_subrow = saved.top_subrow;
        cur_tab->scroll_px_off = saved.scroll_px_off;
        cur_tab->scroll_rem_px = saved.scroll_rem_px;
        cur_tab->scroll_vel_px = saved.scroll_vel_px;
        cur_tab->scroll_x = saved.scroll_x;
        cur_tab->doc.cursor = saved.cursor;
        cur_tab->doc.sel_anchor = saved.sel_anchor;
        cur_tab->doc.has_sel = saved.has_sel;
        cur_tab->max_scroll_valid = 0;
        g_split_sec_vbar.dragging_vbar = cur_tab->dragging_vbar;
        g_split_sec_vbar.vbar_grab_y = cur_tab->vbar_grab_y;
        cur_tab->dragging_vbar = saved.dragging_vbar;
        cur_tab->vbar_grab_y = saved_vbar_grab_y;
        cur_tab->dragging_hbar = saved.dragging_hbar;
        cur_tab->selecting_text = saved.selecting_text;
        cur_tab->drag_text_state = saved.drag_text_state;
        if (sec_ext) {
            g_split_sec_wp_scroll_y = sec_ext->word_page_scroll_y;
            g_split_sec_wp_scroll_rem = sec_ext->word_page_scroll_rem;
            g_split_sec_wp_scroll_vel = sec_ext->word_page_scroll_vel;
            g_split_sec_wp_cur_page = sec_ext->word_cur_page;
            g_split_sec_wp_page_count = sec_ext->word_page_count;
            g_split_sec_wp_pages = sec_ext->word_pages;
            sec_ext->word_page_scroll_y = saved_wp_y;
            sec_ext->word_page_scroll_rem = saved_wp_rem;
            sec_ext->word_page_scroll_vel = saved_wp_vel;
            sec_ext->word_cur_page = saved_wp_cur;
            sec_ext->word_page_count = saved_wp_cnt;
            sec_ext->word_page_center_req = saved_wp_creq;
            sec_ext->word_pages = saved_wp_pages;
        }
    } else {
        app->active_tab = saved_active;
    }
}

b32 note_split_render_panes(NoteUi *ui, Rect ed_r, void (*draw_one)(NoteUi *, Rect)) {
    if (!ui || !ui->app || !draw_one) return 0;
    NoteApp *app = ui->app;
    if (!app->split_active || !app->tabs || app->tab_count <= 0 || ed_r.w < NSPLIT_MIN_TOTAL_W) {
        g_split_sec_vbar.dragging_vbar = 0;
        g_split_sec_vbar.vbar_grab_y = 0;
        draw_one(ui, ed_r);
        return 0;
    }

    if (tab_h_is_nil(app->split_tab) || tab_h_to_idx0(app->split_tab) >= app->tab_count) {
        app->split_tab = tab_h_from_idx0(app->active_tab);
    }
    app->split_ratio = f32_clamp(NSPLIT_RATIO_MIN,
                                 app->split_ratio > NSPLIT_RATIO_EPS ? app->split_ratio : NSPLIT_RATIO_DEF,
                                 NSPLIT_RATIO_MAX);

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 div_w = ui_sc(z, NSPLIT_DIV_W_DP, NSPLIT_DIV_MIN_W);
    i32 avail_w = i32_max(2, ed_r.w - div_w);
    i32 min_pane = i32_min(NSPLIT_MIN_PANE_W, avail_w / NSPLIT_MIN_PANE_DIV);
    i32 left_w = i32_clamp(min_pane, (i32)((f32)avail_w * app->split_ratio + NSPLIT_ROUND_HALF),
                           i32_max(min_pane, avail_w - min_pane));

    static f64 s_split_last_click_t = 0.0;
    Rect div_r = rect_make(ed_r.x + left_w, ed_r.y, div_w, ed_r.h);
    b32 over_div = 0;
    b32 did_commit = 0;
    i32 act = note_split_bar_step(ui, div_r, inp->mouse_x, ed_r.x + left_w,
                                  &app->split_dragging, 0, &s_split_last_click_t,
                                  &over_div, &did_commit);
    if (did_commit) note_app_mark_config_dirty(app, 0, ui->now_sec);
    if (act == NOTE_SPLIT_ACT_RESET) {
        app->split_ratio = NSPLIT_RATIO_DEF;
        left_w = i32_clamp(min_pane, (i32)((f32)avail_w * app->split_ratio + NSPLIT_ROUND_HALF),
                           i32_max(min_pane, avail_w - min_pane));
        note_split_invalidate_view(app, 1);
    } else if (act == NOTE_SPLIT_ACT_DRAG) {
        f32 nr = (f32)(inp->mouse_x - ed_r.x) / (f32)i32_max(1, ed_r.w);
        app->split_ratio = f32_clamp(NSPLIT_RATIO_MIN, nr, NSPLIT_RATIO_MAX);
        left_w = i32_clamp(min_pane, (i32)((f32)avail_w * app->split_ratio + NSPLIT_ROUND_HALF),
                           i32_max(min_pane, avail_w - min_pane));
        note_split_invalidate_view(app, 1);
        *ui->f.needs_redraw = 1;
    }

    Rect rem = ed_r;
    Rect left_r = rect_cut_left(&rem, left_w);
    div_r = rect_cut_left(&rem, div_w);
    Rect right_r = rem;

    i32 hdr_h = ui_sc(z, NSPLIT_HDR_H_DP, NSPLIT_HDR_MIN_H);
    b32 closed_split = 0;
    b32 toggled_mode = 0;
    b32 hdr_drawn = 0;
    Rect sec_hdr_r = rect_make(0, 0, 0, 0);
    if (left_r.h > hdr_h + NSPLIT_MIN_BODY_H && right_r.h > hdr_h + NSPLIT_MIN_BODY_H) {
        Rect l_hdr = rect_cut_top(&left_r, hdr_h);
        Rect r_hdr = rect_cut_top(&right_r, hdr_h);
        b32 is_same = (tab_h_to_idx0(app->split_tab) == app->active_tab) ? 1 : 0;
        i32 l_tab = app->split_focus_right ? tab_h_to_idx0(app->split_tab) : app->active_tab;
        i32 r_tab = app->split_focus_right ? app->active_tab : tab_h_to_idx0(app->split_tab);
        sec_hdr_r = app->split_focus_right ? l_hdr : r_hdr;
        hdr_drawn = 1;

        note_split_draw_pane_hdr(ui, l_hdr, l_tab, !app->split_focus_right, 0, is_same, 0, 0);
        note_split_draw_pane_hdr(ui, r_hdr, r_tab, app->split_focus_right, 1, is_same,
                                 &closed_split, &toggled_mode);
    }

    if (closed_split) {
        if (hdr_drawn) {
            Rect div_top = rect_make(div_r.x, div_r.y, div_r.w, hdr_h);
            note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("split_hdr_div"), div_top, UI_WF_NONE);
            draw_rect_fill(c, div_top, th->tab_bg);
            draw_rect_fill(c, rect_get_bottom(div_top, 1), th->bar_border);
            note_surface_end(c);
        }
        note_split_close(app);
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        *ui->f.needs_redraw = 1;
        Rect below_r = hdr_drawn
                           ? rect_make(ed_r.x, ed_r.y + hdr_h, ed_r.w, i32_max(1, ed_r.h - hdr_h))
                           : ed_r;
        draw_one(ui, below_r);
        return 0;
    }

    note_split_bar_draw(ui, div_r, STR("split_bar"), (over_div || app->split_dragging) ? 1 : 0,
                        NOTE_SPLIT_STYLE_CENTER_V);
    if (toggled_mode) {
        b32 cur_same = (tab_h_to_idx0(app->split_tab) == app->active_tab) ? 1 : 0;
        note_split_toggle(app, !cur_same);
        *ui->f.needs_redraw = 1;
    }

    Rect focus_r = app->split_focus_right ? right_r : left_r;
    Rect sec_r = app->split_focus_right ? left_r : right_r;

    i32 vbar_w = ui_sc(z, NSPLIT_VBAR_W_DP, NSPLIT_VBAR_MIN_W);
    b32 over_sec_vbar = ui_region_contains(rect_make(sec_r.x + sec_r.w - vbar_w, sec_r.y, vbar_w, sec_r.h),
                                           inp->mouse_x, inp->mouse_y);
    if (!g_split_picker_open && ui->f.allow_input && !app->split_dragging && !over_sec_vbar &&
        inp->btn_pressed[OS_MBTN_LEFT] && ui_region_contains(sec_r, inp->mouse_x, inp->mouse_y)) {
        note_split_switch_focus(app);
        focus_r = app->split_focus_right ? right_r : left_r;
        sec_r = app->split_focus_right ? left_r : right_r;
        *ui->f.needs_redraw = 1;
    }

    note_split_draw_secondary(ui, sec_r, draw_one);

    NoteUi foc_ui = *ui;
    if (app->split_dragging || g_split_picker_open) foc_ui.f.allow_input = 0;
    draw_one(&foc_ui, focus_r);

    note_split_apply_sync_scroll(app);
    if (app->immediate_redraw) *ui->f.needs_redraw = 1;

    /* Subtle focus contrast borders */
    Color foc_col = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NSPLIT_FOCUS_BORDER_A);
    draw_rect_outline(c, focus_r, foc_col, 1);
    draw_rect_outline(c, sec_r, th->bar_border, 1);

    /* Secondary pane tab picker dropdown */
    if (g_split_picker_open && sec_hdr_r.w > 0 && app->tab_count > 0) {
        i32 row_h = ui_sc(z, NSPLIT_PICKER_ROW_DP, NSPLIT_PICKER_ROW_MIN);
        i32 drop_w = i32_clamp(NSPLIT_PICKER_MIN_W, sec_hdr_r.w, i32_max(NSPLIT_PICKER_MIN_W, sec_r.w));
        i32 drop_h = i32_min(NSPLIT_PICKER_MAX_H, app->tab_count * row_h);
        i32 drop_x = i32_min(sec_hdr_r.x, c->w - drop_w);
        Rect drop_r = rect_make(i32_max(0, drop_x), sec_hdr_r.y + sec_hdr_r.h, drop_w, drop_h);
        draw_rect_fill(c, drop_r, th->bar_bg);
        draw_rect_outline(c, drop_r, th->accent_bg, 1);

        i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
        OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, f11);
        i32 cur_sec = tab_h_to_idx0(app->split_tab);
        canvas_push_clip(c, drop_r);
        for (i32 ti = 0; ti < app->tab_count; ++ti) {
            Rect rr = rect_make(drop_r.x, drop_r.y + ti * row_h, drop_r.w, row_h);
            b32 hov = ui_region_contains(rr, inp->mouse_x, inp->mouse_y);
            if (ti == cur_sec || hov) {
                draw_rect_fill(c, rr, hov ? th->accent_bg : th->tab_bg);
            }
            const char *tname = app->tabs[ti].display_title[0] ? app->tabs[ti].display_title : "Untitled";
            draw_text(c, (ti == cur_sec) ? OS_FONT_BOLD : OS_FONT_REGULAR, f11,
                      rr.x + NSPLIT_PICKER_PAD_X, rr.y + (rr.h - fm.line_height) / 2,
                      str_from_cstr(tname), hov ? th->accent_fg : th->text);
            if (hov && inp->btn_pressed[OS_MBTN_LEFT]) {
                note_split_set_secondary_tab(app, ti);
                *ui->f.needs_redraw = 1;
                break;
            }
        }
        canvas_pop_clip(c);
        if (inp->btn_pressed[OS_MBTN_LEFT] &&
            !ui_region_contains(drop_r, inp->mouse_x, inp->mouse_y) &&
            !ui_region_contains(sec_hdr_r, inp->mouse_x, inp->mouse_y)) {
            g_split_picker_open = 0;
            *ui->f.needs_redraw = 1;
        }
    }

    app->fast_paint.valid = 0;
    return 1;
}
