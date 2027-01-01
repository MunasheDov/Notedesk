#pragma once
/* app/note_diff_view.h — Side-by-Side Split & Unified Inline Diff Viewport UI (Pure C11).
 * Included by app/note_views.c right after app/note_table_view.h. Zero libc/POSIX, Win64 stack safe. */
#include "app/note_diff.h"

enum {
    NDIFF_LIGHT_LUMA_SUM  = 384,  NDIFF_ADD_R           = 46,   NDIFF_ADD_G           = 160,  NDIFF_ADD_B           = 67,
    NDIFF_ADD_BG_A_LIGHT  = 34,   NDIFF_ADD_BG_A_DARK   = 38,   NDIFF_ADD_EM_A_LIGHT  = 88,   NDIFF_ADD_EM_A_DARK   = 96,
    NDIFF_DEL_R           = 229,  NDIFF_DEL_G           = 72,   NDIFF_DEL_B           = 77,   NDIFF_DEL_BG_A_LIGHT  = 34,
    NDIFF_DEL_BG_A_DARK   = 40,   NDIFF_DEL_EM_A_LIGHT  = 88,   NDIFF_DEL_EM_A_DARK   = 102,  NDIFF_ADD_SOLID_HEX   = 0x2EA043u,
    NDIFF_DEL_SOLID_HEX   = 0xE5484Du, NDIFF_MOD_SOLID_HEX = 0xD29922u, NDIFF_HATCH_ALPHA = 55, NDIFF_HATCH_STEP = 8,
    NDIFF_HATCH_MASK      = 7,    NDIFF_RULER_DEL_BIT   = 1,    NDIFF_RULER_INS_BIT   = 2,    NDIFF_INTRA_CACHE_N   = 256,
    NDIFF_INTRA_CACHE_MSK = 255,  NDIFF_RGB_R_SHIFT     = 16,
    NDIFF_THUMB_OVERLAY_A = 190,  NDIFF_HUNK_BAR_W      = 3,    NDIFF_TOGGLE_BAR_H    = 2,    NDIFF_CLOSE_HEX       = 0xE81123u,
    NDIFF_CLOSE_DN_HEX    = 0xC4101Eu, NDIFF_CLOSE_FG_HEX = 0xFFFFFFu, NDIFF_HDR_H_MIN = 26,  NDIFF_CLOSE_MIN_W     = 26,
    NDIFF_NAV_MIN_W       = 24,   NDIFF_BTN_PAD_MIN     = 6,    NDIFF_ICON_MIN        = 8,    NDIFF_SIDE_MIN_W      = 72,
    NDIFF_DIV_MIN_W       = 20,   NDIFF_DIV_DUAL_MIN_W  = 30,   NDIFF_GUTTER_MIN_DIGS = 3,    NDIFF_SIGN_COL_MIN_W  = 16,
    NDIFF_PILL_PAD_MIN    = 5,    NDIFF_PILL_GAP_MIN    = 4,    NDIFF_RULER_MIN_H     = 2,    NDIFF_RULER_SPLIT_W   = 6,
    NDIFF_WHEEL_ROWS      = 3,    NDIFF_KEY_SCROLL_ROWS = 3,    NDIFF_PAGE_MIN_ROWS   = 4,    NDIFF_HSCROLL_MIN     = 24,
    NDIFF_MAX_VIS_CACHE   = 256,
};

static const f32 NDIFF_HDR_H_DP = 32.0f, NDIFF_CLOSE_W_DP = 32.0f, NDIFF_NAV_W_DP = 28.0f, NDIFF_BTN_PAD_DP = 9.0f;
static const f32 NDIFF_ICON_DP = 10.0f, NDIFF_DIV_W_DP = 26.0f, NDIFF_DIV_DUAL_W_DP = 38.0f, NDIFF_SIGN_COL_DP = 20.0f;
static const f32 NDIFF_PILL_PAD_DP = 7.0f, NDIFF_PILL_GAP_DP = 6.0f, NDIFF_SPLIT_MIN = 0.22f, NDIFF_SPLIT_MAX = 0.78f;
static const f32 NDIFF_SPLIT_DEF = 0.5f, NDIFF_HALF = 0.5f;

typedef struct { Color ins_bg, ins_em, del_bg, del_em, ins_solid, del_solid, mod_solid, hatch; } NoteDiffPalette;
typedef struct {
    Rect hdr_r, body_r, vbar_r, hbar_r, left_pane, div_r, right_pane;
    Rect left_gut, left_txt, right_gut, right_txt, uni_old_gut, uni_new_gut, uni_sign_r, uni_txt;
    i32  fpx, lh, text_dy, text_pad_x, text_pad_y, gut_pad_x, sb_w, gutter_w, div_w;
    i32  vis_rows, max_scroll_row, pane_text_w, max_scroll_x;
    b32  show_hbar, can_l2r, can_r2l;
} NoteDiffGeom;
typedef struct { SynSpan *spans; i32 span_count; i32 *row_syn_off; } NoteDiffSideSyn;
typedef struct {
    i32 apply_hunk, toggle_fold, jump_line;
    u64 jump_tab_uid;
    b32 apply_l2r;
} NoteDiffBodyAct;
typedef struct {
    u64       l_hash, r_hash;
    const u8 *l_data, *r_data;
    i32       l_len, r_len, raw_row;
    b32       ignore_ws;
} NoteDiffIntraKey;
typedef struct {
    NoteDiffIntraKey  key;
    b32               valid;
    i32               nl, nr;
    NoteDiffIntraSpan sp_l[NOTE_DIFF_MAX_INTRA_SPANS], sp_r[NOTE_DIFF_MAX_INTRA_SPANS];
} NoteDiffIntraSlot;

static NoteDiffIntraSlot g_ndiff_intra_cache[NDIFF_INTRA_CACHE_N];

static NoteDiffPalette note_diff_palette(const ThemePalette *th) {
    NoteDiffPalette p;
    b32 lt = (((i32)th->bg.r + (i32)th->bg.g + (i32)th->bg.b) > NDIFF_LIGHT_LUMA_SUM) ? 1 : 0;
    p.ins_bg    = rgba(NDIFF_ADD_R, NDIFF_ADD_G, NDIFF_ADD_B, lt ? NDIFF_ADD_BG_A_LIGHT : NDIFF_ADD_BG_A_DARK);
    p.ins_em    = rgba(NDIFF_ADD_R, NDIFF_ADD_G, NDIFF_ADD_B, lt ? NDIFF_ADD_EM_A_LIGHT : NDIFF_ADD_EM_A_DARK);
    p.del_bg    = rgba(NDIFF_DEL_R, NDIFF_DEL_G, NDIFF_DEL_B, lt ? NDIFF_DEL_BG_A_LIGHT : NDIFF_DEL_BG_A_DARK);
    p.del_em    = rgba(NDIFF_DEL_R, NDIFF_DEL_G, NDIFF_DEL_B, lt ? NDIFF_DEL_EM_A_LIGHT : NDIFF_DEL_EM_A_DARK);
    p.ins_solid = rgb_hex(NDIFF_ADD_SOLID_HEX);
    p.del_solid = rgb_hex(NDIFF_DEL_SOLID_HEX);
    p.mod_solid = rgb_hex(NDIFF_MOD_SOLID_HEX);
    p.hatch     = rgba(th->bar_border.r, th->bar_border.g, th->bar_border.b, NDIFF_HATCH_ALPHA);
    return p;
}
static const NoteDiffIntraSlot *note_diff_get_intraline(const NoteDiffView *dv, i32 raw_row,
                                                        i32 left_line, i32 right_line, Str ls, Str rs) {
    NoteDiffIntraSlot *sl = &g_ndiff_intra_cache[(u32)raw_row & (u32)NDIFF_INTRA_CACHE_MSK];
    u64 lh = (dv->left.line_hashes && left_line >= 0 && left_line < dv->left.line_count) ? dv->left.line_hashes[left_line] : 0u;
    u64 rh = (dv->right.line_hashes && right_line >= 0 && right_line < dv->right.line_count) ? dv->right.line_hashes[right_line] : 0u;
    NoteDiffIntraKey k = { lh, rh, ls.data, rs.data, (i32)ls.len, (i32)rs.len, raw_row, dv->ignore_ws };
    if (sl->valid && mem_eq(&sl->key, &k, sizeof(k))) return sl;
    sl->key = k;
    sl->valid = 1;
    sl->nl = sl->nr = 0;
    note_diff_compute_intraline(ls, rs, dv->ignore_ws, sl->sp_l, NOTE_DIFF_MAX_INTRA_SPANS, &sl->nl,
                                sl->sp_r, NOTE_DIFF_MAX_INTRA_SPANS, &sl->nr);
    return sl;
}
static void note_diff_draw_hatch(SwCanvas *c, Rect r, Color bg, Color line_col) {
    if (r.w <= 0 || r.h <= 0) return;
    draw_rect_fill(c, r, bg);
    if (!c->pixels || line_col.a == 0) return;
    Rect cl = rect_intersect(rect_intersect(r, c->clip), rect_make(0, 0, c->w, c->h));
    if (cl.w <= 0 || cl.h <= 0) return;
    i32 x1 = cl.x + cl.w, y1 = cl.y + cl.h;
    u32 s_rb = ((u32)line_col.r << NDIFF_RGB_R_SHIFT) | (u32)line_col.b, sg = (u32)line_col.g, sa = (u32)line_col.a;
    for (i32 y = cl.y; y < y1; ++y) {
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        i32 x = cl.x + ((NDIFF_HATCH_STEP - ((cl.x + y) & NDIFF_HATCH_MASK)) & NDIFF_HATCH_MASK);
        for (; x < x1; x += NDIFF_HATCH_STEP) row[x] = blend_xrgb_rb(row[x], s_rb, sg, sa);
    }
}
static i32 note_diff_gutter_width(const NoteApp *app, const NoteDiffView *dv, i32 fpx) {
    if (!app->show_line_numbers) return 0;
    i32 digs = 1;
    for (i32 v = i32_max(1, i32_max(dv->left.line_count, dv->right.line_count)); v >= NE_DEC_BASE; v /= NE_DEC_BASE) digs++;
    i32 dw = i32_max(NE_MIN_DIGIT_W, os_text_width(OS_FONT_MONO, fpx, STR("0")));
    return i32_max(NDIFF_GUTTER_MIN_DIGS, digs) * dw + editor_gutter_pad_x(app) * 2;
}

static void note_diff_scroll_jump(NoteDiffView *dv, i32 target_row, i32 max_sr) {
    dv->scroll_row = i32_clamp(0, target_row, max_sr);
    dv->scroll_px_off = 0.0f;
    dv->scroll_rem_px = 0.0f;
    dv->scroll_vel_px = 0.0f;
}
static b32 note_diff_shift_scroll_px(NoteDiffView *dv, f32 delta_px, i32 lh, i32 max_sr) {
    f64 flh = (f64)i32_max(1, lh);
    f64 max_p = (f64)i32_max(0, max_sr) * flh;
    f64 raw = (f64)dv->scroll_row * flh + (f64)dv->scroll_px_off + (f64)delta_px;
    f64 pos = f64_clamp(0.0, raw, max_p);
    i32 nr = i32_clamp(0, (i32)(pos / flh), max_sr);
    dv->scroll_row = nr;
    dv->scroll_px_off = (nr >= max_sr) ? 0.0f : (f32)(pos - (f64)nr * flh);
    return (raw <= 0.0 || raw >= max_p) ? 1 : 0;
}
static b32 note_diff_smooth_scroll_step(const NoteApp *app, NoteDiffView *dv, f32 dt, i32 lh, i32 max_sr) {
    if (!app->scroll_smooth ||
        (f32_abs(dv->scroll_rem_px) < UI_SCROLL_SETTLE_PX && f32_abs(dv->scroll_vel_px) < UI_SCROLL_SETTLE_VEL)) {
        if (f32_abs(dv->scroll_rem_px) >= UI_SCROLL_SETTLE_PX) (void)note_diff_shift_scroll_px(dv, dv->scroll_rem_px, lh, max_sr);
        dv->scroll_rem_px = 0.0f;
        dv->scroll_vel_px = 0.0f;
        return 0;
    }
    f32 rem = dv->scroll_rem_px;
    f32 vel = dv->scroll_vel_px;
    f32 delta = smooth_scroll_spring_delta(&rem, &vel, dt);
    if (note_diff_shift_scroll_px(dv, delta, lh, max_sr) ||
        (f32_abs(rem) < UI_SCROLL_SETTLE_PX && f32_abs(vel) < UI_SCROLL_SETTLE_VEL)) {
        dv->scroll_rem_px = 0.0f;
        dv->scroll_vel_px = 0.0f;
        return 0;
    }
    dv->scroll_rem_px = rem;
    dv->scroll_vel_px = vel;
    return 1;
}
static void note_diff_jump_to_tab_line(NoteApp *app, u64 tab_uid, i32 line_idx) {
    i32 tab_idx = note_app_find_tab_by_uid(app, tab_uid);
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return;
    if (app->tabs[tab_idx].is_diff) return;
    app->active_tab = tab_idx;
    app->focus = FOCUS_EDITOR;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return;
    i64 ln = i64_clamp(0, (i64)line_idx, i64_max(0, doc_total_lines(&tab->doc) - 1));
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, ln), 0);
    tab->preferred_x_px = IDX_NONE;
    note_app_center_cursor(app, tab);
    note_app_sync_window_title(app);
    app->fast_paint.valid = 0;
}

/* ---- Command Execution & Keyboard Handling ---- */

b32 note_diff_exec_cmd(NoteApp *app, u32 cmd_id, f64 now_sec) {
    (void)now_sec;
    if (!app) return 0;
    switch (cmd_id) {
    case CMD_DIFF_COMPARE:
        app->diff_pick_side = IDX_NONE;
        note_app_toggle_popover(app, POP_COMPARE);
        return 1;
    case CMD_DIFF_WITH_SAVED:
        (void)note_diff_open_saved(app, app->active_tab);
        return 1;
    case CMD_DIFF_WITH_CLIPBOARD:
        (void)note_diff_open_clipboard(app, app->active_tab);
        return 1;
    case CMD_DIFF_CLOSE:
        note_diff_close(app);
        return 1;
    case CMD_DIFF_NEXT_HUNK:
    case CMD_DIFF_PREV_HUNK:
    case CMD_DIFF_TOGGLE_UNIFIED: {
        NoteDiffView *dv = note_diff_get(app);
        if (!dv || !dv->active) note_app_set_status(app, "No active diff comparison");
        else if (cmd_id == CMD_DIFF_TOGGLE_UNIFIED) {
            note_diff_set_opts(app, dv->unified ? 0 : 1, dv->ignore_ws ? 1 : 0, dv->changes_only ? 1 : 0);
            note_app_set_status(app, dv->unified ? "Diff mode: Unified inline" : "Diff mode: Side-by-side split");
        } else {
            (void)note_diff_step_hunk(app, (cmd_id == CMD_DIFF_NEXT_HUNK) ? 1 : -1);
        }
        return 1;
    }
    default: return 0;
    }
}

static void note_diff_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    (void)now_sec;
    NoteDiffView *dv = note_diff_get(app);
    if (!app || !inp || inp->key_count <= 0 || !dv || !dv->active) return;

    i32 lh = i32_max(1, editor_line_height(app));
    i32 vis = i32_max(1, dv->last_vis_rows > 0 ? dv->last_vis_rows : NDIFF_PAGE_MIN_ROWS);
    i32 max_sr = i32_max(0, dv->vis_count - vis);
    i32 page = i32_max(NDIFF_PAGE_MIN_ROWS, vis - 2);
    i32 hstep = ui_sc(editor_dpi(app), (f32)NE_HSCROLL_STEP_PX, NDIFF_HSCROLL_MIN);
    b32 changed = 0;

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 shift = (m & OS_MOD_SHIFT) != 0, alt = (m & OS_MOD_ALT) != 0, ctrl = (m & OS_MOD_CTRL) != 0;
        if ((k == OS_KEY_F7 && !shift && !ctrl && !alt) || (k == OS_KEY_DOWN && alt && !ctrl)) (void)note_diff_step_hunk(app, 1);
        else if ((k == OS_KEY_F7 && shift && !ctrl && !alt) || (k == OS_KEY_UP && alt && !ctrl)) (void)note_diff_step_hunk(app, -1);
        else if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            i32 dir = (k == OS_KEY_DOWN) ? 1 : -1;
            if (app->scroll_smooth) dv->scroll_rem_px = f32_clamp(-(f32)NE_SCROLL_MAX_REM_PX, dv->scroll_rem_px + (f32)(dir * NDIFF_KEY_SCROLL_ROWS * lh), (f32)NE_SCROLL_MAX_REM_PX);
            else note_diff_scroll_jump(dv, dv->scroll_row + dir * NDIFF_KEY_SCROLL_ROWS, max_sr);
        } else if (k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) note_diff_scroll_jump(dv, dv->scroll_row + (k == OS_KEY_PAGE_DOWN ? page : -page), max_sr);
        else if (k == OS_KEY_HOME || k == OS_KEY_END) note_diff_scroll_jump(dv, (k == OS_KEY_END) ? max_sr : 0, max_sr);
        else if (k == OS_KEY_LEFT || k == OS_KEY_RIGHT) dv->scroll_x = i32_max(0, dv->scroll_x + (k == OS_KEY_RIGHT ? hstep : -hstep));
        else continue;
        changed = 1;
    }
    if (changed && out_redraw) *out_redraw = 1;
}

static UiBtnResult note_diff_hdr_icon(NoteUi *ui, Rect r, DrawIconId ico, b32 enabled,
                                      b32 left_div, b32 right_div, Str tip) {
    UiBtnResult res = ui_icon_button(&ui->f, r, ico, enabled, 0, 0, 1);
    if (left_div) draw_rect_fill(ui->f.c, rect_make(r.x, r.y, 1, r.h), ui->th->bar_border);
    if (right_div) draw_rect_fill(ui->f.c, rect_make(r.x + r.w - 1, r.y, 1, r.h), ui->th->bar_border);
    if (res.hovered && tip.len > 0) note_chrome_set_tooltip(ui, &ui->app->anchors, r, tip, 1);
    return res;
}

static UiBtnResult note_diff_hdr_btn(NoteUi *ui, Rect r, Str lbl, i32 fpx, b32 enabled,
                                     b32 active_bar, b32 left_div, b32 right_div, Str tip) {
    UiBtnResult res = ui_button(&ui->f, r, lbl, fpx, enabled, 0, 0, 1);
    if (left_div) draw_rect_fill(ui->f.c, rect_make(r.x, r.y, 1, r.h), ui->th->bar_border);
    if (right_div) draw_rect_fill(ui->f.c, rect_make(r.x + r.w - 1, r.y, 1, r.h), ui->th->bar_border);
    if (active_bar) draw_rect_fill(ui->f.c, rect_make(r.x, r.y + r.h - NDIFF_TOGGLE_BAR_H, r.w, NDIFF_TOGGLE_BAR_H), ui->th->accent_bg);
    if (res.hovered && tip.len > 0) note_chrome_set_tooltip(ui, &ui->app->anchors, r, tip, 1);
    return res;
}
static b32 note_diff_draw_hdr_close(NoteUi *ui, Rect cr) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    b32 hot = note_win_btn_begin(c, inp, ui->f.allow_input, STR("diff_close"), cr);
    b32 dn = (hot && inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    if (hot) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        draw_rect_fill(c, cr, rgb_hex(dn ? NDIFF_CLOSE_DN_HEX : NDIFF_CLOSE_HEX));
        note_chrome_set_tooltip(ui, &ui->app->anchors, cr, STR("Close Diff Tab (Ctrl+W)"), 1);
    } else {
        draw_rect_fill(c, rect_make(cr.x, cr.y, 1, cr.h), ui->th->bar_border);
    }
    i32 isz = ui_sc(ui->f.scale, NDIFF_ICON_DP, NDIFF_ICON_MIN);
    draw_icon_aa(c, rect_center_x(rect_center_y(cr, isz), isz), DRAW_ICON_CLOSE, hot ? rgb_hex(NDIFF_CLOSE_FG_HEX) : ui->th->text);
    note_win_btn_end(c);
    return (hot && inp->btn_pressed[OS_MBTN_LEFT]) ? 1 : 0;
}
static void note_diff_draw_side_btn(NoteUi *ui, Rect *rem, i32 w, Str raw, i32 fpx,
                                    i32 bpad, i32 pick_side, Str tip) {
    if (w <= 0 || rem->w < w) return;
    Rect br = rect_cut_left(rem, w);
    Str fit = md_tbl_fit_cell(&ui->app->frame, OS_FONT_REGULAR, fpx, raw, i32_max(0, br.w - bpad * 2));
    if (note_diff_hdr_btn(ui, br, fit, fpx, 1, 0, 0, 1, tip).clicked) {
        ui->app->diff_pick_side = pick_side;
        note_app_toggle_popover(ui->app, POP_COMPARE);
        ui->app->anchors.clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }
}

static b32 note_diff_hdr_opt_btn(NoteUi *ui, Rect *rem, i32 min_keep, i32 min_w, i32 bpad,
                                 Str lbl, i32 fpx, b32 active, Str tip) {
    i32 bw = i32_max(min_w, os_text_width(OS_FONT_REGULAR, fpx, lbl) + bpad * 2);
    if (rem->w < bw + min_keep) return 0;
    return note_diff_hdr_btn(ui, rect_cut_right(rem, bw), lbl, fpx, 1, active, 1, 0, tip).clicked;
}
static void note_diff_draw_header(NoteUi *ui, NoteDiffView *dv, const NoteDiffPalette *pal, Rect hdr_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 fpx = ui_font_px(z, app->tw.font_ui_sm);
    i32 bpad = ui_sc(z, NDIFF_BTN_PAD_DP, NDIFF_BTN_PAD_MIN);

    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("diff_hdr"), hdr_r, UI_WF_NONE);
    draw_rect_fill(c, hdr_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);
    Rect rem = rect_make(hdr_r.x, hdr_r.y, hdr_r.w, i32_max(1, hdr_r.h - 1));
    i32 close_w = i32_max(rem.h, ui_sc(z, NDIFF_CLOSE_W_DP, NDIFF_CLOSE_MIN_W));
    if (rem.w < NDIFF_CLOSE_MIN_W || note_diff_draw_hdr_close(ui, rect_cut_right(&rem, i32_min(close_w, rem.w)))) {
        if (rem.w >= NDIFF_CLOSE_MIN_W) {
            note_diff_close(app);
            *ui->f.needs_redraw = 1;
        }
        note_surface_end(c);
        return;
    }

    i32 nav_w = i32_max(rem.h, ui_sc(z, NDIFF_NAV_W_DP, NDIFF_NAV_MIN_W));
    i32 min_keep = NDIFF_SIDE_MIN_W * 2 + nav_w;
    if (note_diff_hdr_opt_btn(ui, &rem, min_keep, 0, bpad, STR("Changes"), fpx, dv->changes_only,
                              STR("Show only changed hunks with collapsed context"))) {
        note_diff_set_opts(app, dv->unified ? 1 : 0, dv->ignore_ws ? 1 : 0, dv->changes_only ? 0 : 1);
        *ui->f.needs_redraw = 1;
    }
    if (note_diff_hdr_opt_btn(ui, &rem, min_keep, 0, bpad, STR("Ignore WS"), fpx, dv->ignore_ws,
                              STR("Ignore whitespace changes"))) {
        note_diff_set_opts(app, dv->unified ? 1 : 0, dv->ignore_ws ? 0 : 1, dv->changes_only ? 1 : 0);
        *ui->f.needs_redraw = 1;
    }
    i32 mode_w = i32_max(os_text_width(OS_FONT_REGULAR, fpx, STR("Unified")),
                         os_text_width(OS_FONT_REGULAR, fpx, STR("Split"))) + bpad * 2;
    if (note_diff_hdr_opt_btn(ui, &rem, min_keep, mode_w, bpad, dv->unified ? STR("Unified") : STR("Split"),
                              fpx, dv->unified, STR("Toggle Split / Unified diff view"))) {
        note_diff_set_opts(app, dv->unified ? 0 : 1, dv->ignore_ws ? 1 : 0, dv->changes_only ? 1 : 0);
        *ui->f.needs_redraw = 1;
    }
    if (rem.w >= nav_w * 2 + min_keep) {
        b32 has_h = (dv->hunk_count > 0) ? 1 : 0;
        if (note_diff_hdr_icon(ui, rect_cut_right(&rem, nav_w), DRAW_ICON_ARROW_DOWN, has_h, 1, 0,
                               STR("Next Difference (F7 / Alt+Down)")).clicked) {
            (void)note_diff_step_hunk(app, 1);
            *ui->f.needs_redraw = 1;
        }
        if (note_diff_hdr_icon(ui, rect_cut_right(&rem, nav_w), DRAW_ICON_ARROW_UP, has_h, 1, 0,
                               STR("Previous Difference (Shift+F7 / Alt+Up)")).clicked) {
            (void)note_diff_step_hunk(app, -1);
            *ui->f.needs_redraw = 1;
        }
    }

    Str l_raw = str_fmt(&app->frame, "Left: %s", dv->left.title[0] ? dv->left.title : "(empty)");
    Str r_raw = str_fmt(&app->frame, "Right: %s", dv->right.title[0] ? dv->right.title : "(empty)");
    i32 l_want = os_text_width(OS_FONT_REGULAR, fpx, l_raw) + bpad * 2;
    i32 r_want = os_text_width(OS_FONT_REGULAR, fpx, r_raw) + bpad * 2;
    Str s_add = STR_EMPTY, s_del = STR_EMPTY, s_hnk = STR_EMPTY, s_id = STR("Identical");
    i32 stats_w = os_text_width(OS_FONT_BOLD, fpx, s_id) + bpad * 2;
    if (dv->hunk_count > 0) {
        s_add = str_fmt(&app->frame, "+%d", dv->stat_added);
        s_del = str_fmt(&app->frame, "-%d", dv->stat_removed);
        i32 cur_h0 = diff_hunk_h_to_idx0(dv->cur_hunk);
        s_hnk = str_fmt(&app->frame, "Hunk %d/%d", (cur_h0 >= 0 && cur_h0 < dv->hunk_count) ? (cur_h0 + 1) : 1, dv->hunk_count);
        stats_w = bpad * 2 + os_text_width(OS_FONT_BOLD, fpx, s_add) + bpad +
                  os_text_width(OS_FONT_BOLD, fpx, s_del) + bpad + os_text_width(OS_FONT_REGULAR, fpx, s_hnk);
    }
    i32 swap_w = (rem.w >= nav_w + NDIFF_SIDE_MIN_W * 2) ? nav_w : 0;
    b32 show_stats = (rem.w - swap_w - stats_w >= NDIFF_SIDE_MIN_W * 2) ? 1 : 0;
    b32 show_hnk = show_stats;
    if (!show_stats && dv->hunk_count > 0) {
        i32 sw2 = bpad * 2 + os_text_width(OS_FONT_BOLD, fpx, s_add) + bpad + os_text_width(OS_FONT_BOLD, fpx, s_del);
        if (rem.w - swap_w - sw2 >= NDIFF_SIDE_MIN_W * 2) {
            show_stats = 1;
            show_hnk = 0;
            stats_w = sw2;
        }
    }
    i32 avail = i32_max(0, rem.w - swap_w - (show_stats ? stats_w : 0));
    i32 lw = 0, rw = 0;
    if (avail >= 2) {
        i32 hs = avail / 2;
        lw = (l_want + r_want <= avail) ? l_want : ((l_want < hs) ? l_want : ((r_want < hs) ? (avail - r_want) : hs));
        rw = (l_want + r_want <= avail) ? r_want : (avail - lw);
    }
    note_diff_draw_side_btn(ui, &rem, lw, l_raw, fpx, bpad, 0, STR("Choose Left compare source"));
    if (swap_w > 0 && rem.w >= swap_w &&
        note_diff_hdr_icon(ui, rect_cut_left(&rem, swap_w), DRAW_ICON_REFRESH, 1, 0, 1,
                           STR("Swap Left and Right sides")).clicked) {
        note_diff_swap_sides(app);
        *ui->f.needs_redraw = 1;
    }
    note_diff_draw_side_btn(ui, &rem, rw, r_raw, fpx, bpad, 1, STR("Choose Right compare source"));
    if (show_stats && rem.w >= stats_w) {
        i32 sy = rem.y + (rem.h - os_font_metrics(OS_FONT_BOLD, fpx).line_height) / 2;
        i32 sx = rem.x + bpad;
        canvas_push_clip(c, rem);
        if (dv->hunk_count == 0) draw_text(c, OS_FONT_BOLD, fpx, sx, sy, s_id, th->success_fg);
        else {
            draw_text(c, OS_FONT_BOLD, fpx, sx, sy, s_add, pal->ins_solid);
            sx += os_text_width(OS_FONT_BOLD, fpx, s_add) + bpad;
            draw_text(c, OS_FONT_BOLD, fpx, sx, sy, s_del, pal->del_solid);
            if (show_hnk) {
                sx += os_text_width(OS_FONT_BOLD, fpx, s_del) + bpad;
                draw_text(c, OS_FONT_REGULAR, fpx, sx, sy, s_hnk, th->muted_text);
            }
        }
        canvas_pop_clip(c);
    }
    note_surface_end(c);
}
/* ---- Geometry, Syntax Window & Scrollbars ---- */
static NoteDiffGeom note_diff_calc_geom(const NoteApp *app, const NoteDiffView *dv, Rect er) {
    NoteDiffGeom g;
    mem_zero(&g, sizeof(g));
    f32 z = note_app_effective_scale(app);
    g.fpx = editor_font_px(app);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, g.fpx);
    g.lh = i32_max(1, editor_line_height(app));
    g.text_dy = (g.lh - fm.line_height) / 2;
    g.text_pad_x = editor_text_pad_x(app);
    g.text_pad_y = editor_text_pad_y(app);
    g.gut_pad_x = editor_gutter_pad_x(app);
    g.sb_w = ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W);
    g.gutter_w = note_diff_gutter_width(app, dv, g.fpx);
    g.can_l2r = (dv->right.kind == DIFF_SRC_TAB && note_app_find_tab_by_uid(app, dv->right.tab_uid) >= 0) ? 1 : 0;
    g.can_r2l = (dv->left.kind == DIFF_SRC_TAB && note_app_find_tab_by_uid(app, dv->left.tab_uid) >= 0) ? 1 : 0;
    g.div_w = (g.can_l2r && g.can_r2l) ? ui_sc(z, NDIFF_DIV_DUAL_W_DP, NDIFF_DIV_DUAL_MIN_W)
                                       : ui_sc(z, NDIFF_DIV_W_DP, NDIFF_DIV_MIN_W);

    Rect rem = er;
    g.hdr_r = rect_cut_top(&rem, ui_sc(z, NDIFF_HDR_H_DP, NDIFF_HDR_H_MIN));
    g.vbar_r = rect_cut_right(&rem, g.sb_w);
    i32 sign_w = ui_sc(editor_dpi(app), NDIFF_SIGN_COL_DP, NDIFF_SIGN_COL_MIN_W);
    i32 avail_w = i32_max(2, rem.w - g.div_w);
    i32 split_lw = i32_clamp(1, (i32)((f32)avail_w * dv->split_ratio + NDIFF_HALF), i32_max(1, avail_w - 1));
    g.pane_text_w = dv->unified
                        ? i32_max(1, rem.w - g.gutter_w * 2 - sign_w - g.text_pad_x * 2)
                        : i32_max(1, i32_min(split_lw, i32_max(1, avail_w - split_lw)) - g.gutter_w - g.text_pad_x * 2);
    g.show_hbar = (rem.h > g.sb_w * 2 && (dv->scroll_x > 0 || dv->max_vis_line_px > g.pane_text_w)) ? 1 : 0;
    if (g.show_hbar) g.hbar_r = rect_cut_bottom(&rem, g.sb_w);
    g.body_r = rem;

    if (dv->unified) {
        Rect u = g.body_r;
        g.uni_old_gut = rect_cut_left(&u, g.gutter_w);
        g.uni_new_gut = rect_cut_left(&u, g.gutter_w);
        g.uni_sign_r  = rect_cut_left(&u, sign_w);
        g.uni_txt     = u;
    } else {
        Rect b = g.body_r;
        g.left_pane = rect_cut_left(&b, split_lw);
        g.div_r = rect_cut_left(&b, g.div_w);
        g.right_pane = b;
        Rect lp = g.left_pane, rp = g.right_pane;
        g.left_gut = rect_cut_left(&lp, g.gutter_w);
        g.left_txt = lp;
        g.right_gut = rect_cut_left(&rp, g.gutter_w);
        g.right_txt = rp;
    }
    g.vis_rows = i32_max(1, (g.body_r.h - g.text_pad_y) / g.lh);
    g.max_scroll_row = i32_max(0, dv->vis_count - g.vis_rows);
    g.max_scroll_x = i32_max(0, i32_max(dv->max_vis_line_px + g.text_pad_x, dv->scroll_x + g.pane_text_w) - g.pane_text_w);
    return g;
}
static NoteDiffSideSyn note_diff_tokenize_visible(NoteApp *app, const NoteDiffView *dv,
                                                  const NoteDiffSide *side, b32 is_right,
                                                  i32 first_row, i32 count) {
    NoteDiffSideSyn out;
    mem_zero(&out, sizeof(out));
    if (!app->syntax_highlight || !side || side->lang == SYN_LANG_PLAIN || count <= 0) return out;
    i32 n = i32_min(count, NDIFF_MAX_VIS_CACHE);
    out.row_syn_off = arena_push_raw(&app->frame, i32, (usize)n);
    u8 *buf = arena_push_raw(&app->frame, u8, NE_SYN_BUF_CAP);
    i32 len = 0;
    for (i32 i = 0; i < n; ++i) {
        out.row_syn_off[i] = IDX_NONE;
        const NoteDiffVisRow *vr = &dv->vis[first_row + i];
        if (vr->kind == DIFF_ROW_FOLD || vr->is_hunk_hdr) continue;
        i32 li = diff_line_h_to_idx0(is_right ? vr->right_line : vr->left_line);
        if (li < 0 || li >= side->line_count) continue;
        Str ls = note_diff_side_line(side, li);
        if (len + (i32)ls.len + 1 >= NE_SYN_BUF_CAP) continue;
        out.row_syn_off[i] = len;
        if (ls.len > 0) {
            mem_copy(buf + len, ls.data, (usize)ls.len);
            len += (i32)ls.len;
        }
        buf[len++] = '\n';
    }
    if (len > 0) {
        out.spans = arena_push_raw(&app->frame, SynSpan, NE_SYN_SPAN_CAP);
        out.span_count = syn_tokenize(str_make(buf, len), side->lang, out.spans, NE_SYN_SPAN_CAP);
    }
    return out;
}
static i32 note_diff_hunk_vis_start(const NoteDiffView *dv, i32 hi, i32 v_lo) {
    i32 target_raw = dv->hunks[hi].first_row;
    if (!dv->unified && !dv->changes_only && target_raw >= 0 && target_raw < dv->vis_count &&
        diff_hunk_h_to_idx0(dv->vis[target_raw].hunk_h) == hi) return target_raw;
    i32 lo = v_lo, hi_i = dv->vis_count;
    while (lo < hi_i) {
        i32 mid = lo + (hi_i - lo) / 2;
        if ((i32)dv->vis[mid].raw_row < target_raw) lo = mid + 1;
        else hi_i = mid;
    }
    return lo;
}
static void note_diff_flush_ruler_span(SwCanvas *c, Rect trk, i32 y0, i32 y1, u32 fl, const NoteDiffPalette *pal) {
    i32 th_px = y1 - y0;
    if (th_px <= 0 || fl == 0u) return;
    b32 has_del = (fl & (u32)NDIFF_RULER_DEL_BIT) != 0u, has_ins = (fl & (u32)NDIFF_RULER_INS_BIT) != 0u;
    if (has_del && has_ins && trk.w >= NDIFF_RULER_SPLIT_W) {
        i32 hw = trk.w / 2;
        draw_rect_fill(c, rect_make(trk.x, y0, hw, th_px), pal->del_solid);
        draw_rect_fill(c, rect_make(trk.x + hw, y0, trk.w - hw, th_px), pal->ins_solid);
    } else {
        Color rc = (has_del && has_ins) ? pal->mod_solid : (has_ins ? pal->ins_solid : pal->del_solid);
        draw_rect_fill(c, rect_make(trk.x, y0, trk.w, th_px), rc);
    }
}
static void note_diff_draw_vbar(NoteUi *ui, NoteDiffView *dv, const NoteDiffGeom *g, const NoteDiffPalette *pal) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    Rect sr = g->vbar_r;
    b32 hot = note_vscrollbar_begin(c, inp, ui->f.allow_input, sr);
    draw_rect_fill(c, sr, ui->th->scroll_track);
    Rect trk = rect_make(sr.x, sr.y, sr.w, i32_max(0, sr.h - (g->show_hbar ? g->sb_w : 0)));
    b32 hot_trk = hot && ui_region_contains(trk, inp->mouse_x, inp->mouse_y);

    if (dv->vis_count > 0 && dv->hunk_count > 0 && trk.h > NE_VBAR_MIN_H) {
        i32 v_lo = 0, pend_y0 = 0, pend_y1 = 0;
        u32 pend_fl = 0u;
        for (i32 hi = 0; hi < dv->hunk_count; ++hi) {
            const NoteDiffHunk *h = &dv->hunks[hi];
            i32 vs = note_diff_hunk_vis_start(dv, hi, v_lo);
            if (vs >= dv->vis_count) break;
            i32 ve = i32_min(dv->vis_count, vs + i32_max(1, dv->unified ? (1 + h->left_count + h->right_count) : h->row_count));
            v_lo = ve;
            i32 y0 = trk.y + (i32)((i64)vs * (i64)trk.h / (i64)dv->vis_count);
            i32 th_px = i32_max(NDIFF_RULER_MIN_H, trk.y + (i32)((i64)ve * (i64)trk.h / (i64)dv->vis_count) - y0);
            if (y0 + th_px > trk.y + trk.h) y0 = i32_max(trk.y, trk.y + trk.h - th_px);
            i32 sy1 = y0 + th_px;
            u32 fl = (h->has_del ? (u32)NDIFF_RULER_DEL_BIT : 0u) | (h->has_ins ? (u32)NDIFF_RULER_INS_BIT : 0u);
            if (pend_fl != 0u && y0 <= pend_y1 && (fl == pend_fl || (y0 == pend_y0 && sy1 <= pend_y1))) {
                pend_y1 = i32_max(pend_y1, sy1);
                pend_fl |= fl;
            } else {
                note_diff_flush_ruler_span(c, trk, pend_y0, pend_y1, pend_fl, pal);
                pend_y0 = y0;
                pend_y1 = sy1;
                pend_fl = fl;
            }
        }
        note_diff_flush_ruler_span(c, trk, pend_y0, pend_y1, pend_fl, pal);
    }

    if (g->max_scroll_row <= 0 || trk.h <= NE_VBAR_MIN_H) {
        dv->dragging_vbar = 0;
        note_vscrollbar_end(c);
        return;
    }
    i32 thumb_min = i32_min(trk.h, ui_sc(z, (f32)NE_VBAR_THUMB_MIN, UI_SCROLL_THUMB_MIN));
    i32 inset = ui_sc(z, (f32)NE_VBAR_INSET, 1);
    i32 thumb_h = i32_clamp(thumb_min, (i32)((f64)trk.h * ((f64)g->vis_rows / (f64)i32_max(1, dv->vis_count)) + NDIFF_HALF), trk.h);
    i32 travel = i32_max(1, trk.h - thumb_h);
    f64 frac = f64_clamp(0.0, ((f64)dv->scroll_row + (f64)dv->scroll_px_off / (f64)g->lh) / (f64)g->max_scroll_row, 1.0);
    i32 thumb_y = trk.y + (i32)(frac * (f64)travel + NDIFF_HALF);
    f64 drag_f = 0.0;
    if (editor_sbar_drag_1d(ui, hot_trk, trk.y, trk.h, thumb_h, &thumb_y,
                            &dv->dragging_vbar, &dv->vbar_grab_y, inp->mouse_y, &drag_f)) {
        note_diff_scroll_jump(dv, (i32)(drag_f * (f64)g->max_scroll_row + NDIFF_HALF), g->max_scroll_row);
        *ui->f.needs_redraw = 1;
    }
    Color tc = editor_sbar_thumb_color(ui->th, dv->dragging_vbar, hot_trk);
    if (dv->hunk_count > 0 && !dv->dragging_vbar) tc.a = NDIFF_THUMB_OVERLAY_A;
    draw_rect_fill(c, rect_make(trk.x + inset, thumb_y, i32_max(2, trk.w - inset * 2), thumb_h), tc);
    note_vscrollbar_end(c);
}
static void note_diff_draw_hbar(NoteUi *ui, NoteDiffView *dv, const NoteDiffGeom *g) {
    if (!g->show_hbar) {
        dv->dragging_hbar = 0;
        return;
    }
    i32 eff_tot = i32_max(dv->max_vis_line_px + g->text_pad_x, dv->scroll_x + g->pane_text_w);
    i32 max_sx = i32_max(0, eff_tot - g->pane_text_w);
    b32 hdrag = 0;
    f64 hfrac = 0.0;
    note_tbl_draw_sbar(ui, g->hbar_r, 1, 0, (f64)i32_max(1, g->pane_text_w) / (f64)i32_max(1, eff_tot),
                       max_sx > 0 ? ((f64)dv->scroll_x / (f64)max_sx) : 0.0,
                       max_sx > 0, &dv->dragging_hbar, &dv->hbar_grab_x, &hdrag, &hfrac);
    if (hdrag) {
        dv->scroll_x = i32_clamp(0, (i32)(hfrac * (f64)max_sx + NDIFF_HALF), max_sx);
        *ui->f.needs_redraw = 1;
    }
}
/* ---- Row Rendering Helpers ---- */
static void note_diff_draw_intra_spans(SwCanvas *c, Str line, const NoteDiffIntraSpan *spans, i32 n,
                                       i32 base_x, i32 ry, i32 lh, i32 fpx, i32 tab_w, Color col) {
    i32 cur_b = 0, cur_x = 0;
    for (i32 i = 0; i < n; ++i) {
        i32 s0 = i32_clamp(0, spans[i].start, (i32)line.len), s1 = i32_clamp(s0, spans[i].end, (i32)line.len);
        if (s1 <= s0) continue;
        if (s0 < cur_b) {
            cur_b = 0;
            cur_x = 0;
        }
        if (s0 > cur_b) {
            cur_x += note_measure_span_px(line, cur_b, s0, cur_x, OS_FONT_MONO, fpx, tab_w);
            cur_b = s0;
        }
        i32 x0 = base_x + cur_x;
        cur_x += note_measure_span_px(line, cur_b, s1, cur_x, OS_FONT_MONO, fpx, tab_w);
        cur_b = s1;
        draw_rect_fill(c, rect_make(x0, ry, i32_max(2, (base_x + cur_x) - x0), lh), col);
    }
}
static b32 note_diff_draw_fold_row(NoteUi *ui, const NoteDiffGeom *g, const NoteDiffVisRow *vr, Rect row_r, b32 hot) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    b32 hov = hot && ui_region_contains(row_r, inp->mouse_x, inp->mouse_y);
    draw_rect_fill(c, row_r, hov ? ui->th->hover_bg : ui->th->bar_bg);
    draw_rect_fill(c, rect_get_top(row_r, 1), ui->th->bar_border);
    draw_rect_fill(c, rect_get_bottom(row_r, 1), ui->th->bar_border);
    Str lbl = str_fmt(&ui->app->frame,
                      "\xC2\xB7\xC2\xB7\xC2\xB7 %d unchanged lines \xE2\x80\x94 click to expand \xC2\xB7\xC2\xB7\xC2\xB7",
                      vr->fold_cnt);
    i32 u_fpx = ui_font_px(ui->f.scale, ui->app->tw.font_ui_sm);
    i32 tw = os_text_width(OS_FONT_REGULAR, u_fpx, lbl);
    canvas_push_clip(c, row_r);
    draw_text(c, OS_FONT_REGULAR, u_fpx, row_r.x + i32_max(g->text_pad_x, (row_r.w - tw) / 2),
              row_r.y + (row_r.h - os_font_metrics(OS_FONT_REGULAR, u_fpx).line_height) / 2,
              lbl, hov ? ui->th->text : ui->th->muted_text);
    canvas_pop_clip(c);
    if (hov && ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    return (hov && inp->btn_pressed[OS_MBTN_LEFT]) ? 1 : 0;
}
static b32 note_diff_draw_action_pill(NoteUi *ui, Rect pr, Str lbl, i32 fpx, b32 hot, Str tip) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    b32 hov = hot && ui_region_contains(pr, inp->mouse_x, inp->mouse_y);
    draw_rect_fill(c, pr, hov ? ui->th->accent_bg : ui->th->active_bg);
    draw_rect_outline(c, pr, hov ? ui->th->accent_bg : ui->th->bar_border, 1);
    i32 tw = os_text_width(OS_FONT_BOLD, fpx, lbl);
    canvas_push_clip(c, pr);
    draw_text(c, OS_FONT_BOLD, fpx, pr.x + (pr.w - tw) / 2,
              pr.y + (pr.h - os_font_metrics(OS_FONT_BOLD, fpx).line_height) / 2,
              lbl, hov ? ui->th->accent_fg : ui->th->text);
    canvas_pop_clip(c);
    if (hov) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (tip.len > 0) note_chrome_set_tooltip(ui, &ui->app->anchors, pr, tip, 1);
    }
    return (hov && inp->btn_pressed[OS_MBTN_LEFT]) ? 1 : 0;
}
static void note_diff_draw_gutter_num(SwCanvas *c, Arena *a, Rect gr, i32 line_idx, i32 fpx,
                                      i32 gut_pad_x, i32 text_dy, Color fg) {
    if (gr.w <= 0 || line_idx < 0) return;
    Str ns = str_fmt(a, "%d", line_idx + 1);
    canvas_push_clip(c, gr);
    draw_text(c, OS_FONT_MONO, fpx, gr.x + gr.w - gut_pad_x - os_text_width(OS_FONT_MONO, fpx, ns),
              gr.y + text_dy, ns, fg);
    canvas_pop_clip(c);
}
static void note_diff_handle_body_click(NoteUi *ui, NoteDiffView *dv, i32 vi, i32 side,
                                        i32 line_idx, i32 hunk_idx, NoteDiffBodyAct *act) {
    if (hunk_idx >= 0 && hunk_idx < dv->hunk_count) dv->cur_hunk = diff_hunk_h_from_idx0(hunk_idx);
    f64 dt = ui->now_sec - dv->last_click_t;
    if (dv->last_click_row == vi && dv->last_click_side == side && dt >= 0.0 && dt <= NE_DBLCLK_SEC && line_idx >= 0) {
        const NoteDiffSide *s = (side == 0) ? &dv->left : &dv->right;
        if (s->kind == DIFF_SRC_TAB && s->tab_uid != 0 &&
            note_app_find_tab_by_uid(ui->app, s->tab_uid) >= 0) {
            dv->last_click_row = IDX_NONE;
            act->jump_tab_uid = s->tab_uid;
            act->jump_line = line_idx;
            return;
        }
    }
    dv->last_click_row = vi;
    dv->last_click_side = side;
    dv->last_click_t = ui->now_sec;
    *ui->f.needs_redraw = 1;
}

static i32 note_diff_draw_code_line(NoteUi *ui, const NoteDiffView *dv, const NoteDiffGeom *g,
                                    Rect txt_r, i32 ry, i32 ri, Str line_s,
                                    const NoteDiffIntraSpan *isp, i32 n_isp, Color em_col,
                                    const NoteDiffSideSyn *syn, f32 dpi, i32 tab_w) {
    SwCanvas *c = ui->f.c;
    Rect tr = rect_make(txt_r.x, ry, txt_r.w, g->lh);
    i32 bx = tr.x + g->text_pad_x - dv->scroll_x;
    canvas_push_clip(c, tr);
    if (n_isp > 0) note_diff_draw_intra_spans(c, line_s, isp, n_isp, bx, ry, g->lh, g->fpx, tab_w, em_col);
    i32 soff = syn->row_syn_off ? syn->row_syn_off[ri] : IDX_NONE;
    editor_draw_text_row(c, ui->th, line_s, 0, (i32)line_s.len, bx, ry + g->text_dy, ry, g->lh, g->fpx,
                         dpi, tab_w, ui->app->show_whitespace,
                         soff >= 0 ? syn->spans : 0, soff >= 0 ? syn->span_count : 0,
                         soff >= 0 ? soff : 0, 0, NOTE_EOL_LF, 0, 0);
    canvas_pop_clip(c);
    return note_measure_span_px(line_s, 0, (i32)line_s.len, 0, OS_FONT_MONO, g->fpx, tab_w);
}
static i32 note_diff_draw_split_side(NoteUi *ui, const NoteDiffView *dv, const NoteDiffGeom *g,
                                     const NoteDiffPalette *pal, Rect pane_r, Rect gut_r, Rect txt_r,
                                     i32 ry, i32 ri, i32 line_idx, b32 has_line, Str line_s,
                                     b32 tinted, Color bg_tint, Color em_col, b32 is_cur_h,
                                     const NoteDiffIntraSpan *isp, i32 n_isp,
                                     const NoteDiffSideSyn *syn, f32 dpi, i32 tab_w) {
    SwCanvas *c = ui->f.c;
    Rect row_r = rect_make(pane_r.x, ry, pane_r.w, g->lh);
    i32 px_w = 0;
    if (has_line) {
        if (tinted) draw_rect_fill(c, row_r, bg_tint);
        if (g->gutter_w > 0) {
            note_diff_draw_gutter_num(c, &ui->app->frame, rect_make(gut_r.x, ry, gut_r.w, g->lh),
                                      line_idx, g->fpx, g->gut_pad_x, g->text_dy, ui->th->gutter_fg);
        }
        px_w = note_diff_draw_code_line(ui, dv, g, txt_r, ry, ri, line_s, isp, n_isp, em_col, syn, dpi, tab_w);
    } else {
        note_diff_draw_hatch(c, row_r, ui->th->gutter_bg, pal->hatch);
    }
    if (is_cur_h) draw_rect_fill(c, rect_make(pane_r.x, ry, NDIFF_HUNK_BAR_W, g->lh), ui->th->accent_bg);
    return px_w;
}

static void note_diff_draw_uni_hdr_pill(NoteUi *ui, Rect *rem_h, Str lbl, i32 u_fpx, i32 ppad,
                                        i32 pgap, b32 hot, Str tip, i32 hunk_idx, b32 l2r, NoteDiffBodyAct *act) {
    i32 pw = os_text_width(OS_FONT_BOLD, u_fpx, lbl) + ppad * 2;
    if (rem_h->w <= pw + NDIFF_SIDE_MIN_W) return;
    Rect pr = rect_cut_right(rem_h, pw);
    (void)rect_cut_right(rem_h, pgap);
    if (note_diff_draw_action_pill(ui, pr, lbl, u_fpx, hot, tip)) {
        act->apply_hunk = hunk_idx;
        act->apply_l2r = l2r;
    }
}
/* ---- Split & Unified Body Renderer ---- */
static void note_diff_draw_body(NoteUi *ui, NoteDiffView *dv, const NoteDiffGeom *g,
                                const NoteDiffPalette *pal, b32 hot, i32 *out_max_px) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    f32 dpi = editor_dpi(app);
    i32 tab_w = i32_clamp(NOTE_TAB_MIN, app->tab_width, NOTE_TAB_MAX);
    i32 u_fpx = ui_font_px(z, app->tw.font_ui_sm);
    i32 ppad = ui_sc(z, NDIFF_PILL_PAD_DP, NDIFF_PILL_PAD_MIN);
    i32 pgap = ui_sc(z, NDIFF_PILL_GAP_DP, NDIFF_PILL_GAP_MIN);

    draw_rect_fill(c, g->body_r, th->bg);
    if (dv->unified) {
        if (g->gutter_w > 0) {
            draw_rect_fill(c, g->uni_old_gut, th->gutter_bg);
            draw_rect_fill(c, g->uni_new_gut, th->gutter_bg);
            draw_rect_fill(c, rect_get_right(g->uni_old_gut, 1), th->bar_border);
            draw_rect_fill(c, rect_get_right(g->uni_new_gut, 1), th->gutter_border);
        }
        draw_rect_fill(c, g->uni_sign_r, th->gutter_bg);
        draw_rect_fill(c, rect_get_right(g->uni_sign_r, 1), th->gutter_border);
    } else {
        if (g->gutter_w > 0) {
            draw_rect_fill(c, g->left_gut, th->gutter_bg);
            draw_rect_fill(c, rect_get_right(g->left_gut, 1), th->gutter_border);
            draw_rect_fill(c, g->right_gut, th->gutter_bg);
            draw_rect_fill(c, rect_get_right(g->right_gut, 1), th->gutter_border);
        }
        draw_rect_fill(c, g->div_r, th->gutter_bg);
        draw_rect_fill(c, rect_get_left(g->div_r, 1), th->gutter_border);
        draw_rect_fill(c, rect_get_right(g->div_r, 1), th->gutter_border);
    }

    i32 first = dv->scroll_row;
    i32 max_rows = i32_min(dv->vis_count - first, i32_min(NDIFF_MAX_VIS_CACHE, g->vis_rows + 2));
    NoteDiffSideSyn syn_l = note_diff_tokenize_visible(app, dv, &dv->left, 0, first, max_rows);
    NoteDiffSideSyn syn_r = note_diff_tokenize_visible(app, dv, &dv->right, 1, first, max_rows);

    NoteDiffBodyAct act = { IDX_NONE, IDX_NONE, 0, 0, 0 };
    b32 div_btn_hit = 0;
    i32 vis_max_px = 0;
    i32 start_y = g->body_r.y + g->text_pad_y - (i32)dv->scroll_px_off;

    canvas_push_clip(c, g->body_r);
    for (i32 ri = 0; ri < max_rows; ++ri) {
        i32 vi = first + ri;
        i32 ry = start_y + ri * g->lh;
        if (ry >= g->body_r.y + g->body_r.h) break;
        const NoteDiffVisRow *vr = &dv->vis[vi];
        Rect row_r = rect_make(g->body_r.x, ry, g->body_r.w, g->lh);

        if (vr->kind == DIFF_ROW_FOLD) {
            if (note_diff_draw_fold_row(ui, g, vr, row_r, hot)) act.toggle_fold = diff_fold_h_to_idx0(vr->fold_h);
            continue;
        }
        i32 hi = diff_hunk_h_to_idx0(vr->hunk_h);
        i32 ll = diff_line_h_to_idx0(vr->left_line);
        i32 rl = diff_line_h_to_idx0(vr->right_line);
        b32 is_cur_h = (!diff_hunk_h_is_nil(vr->hunk_h) && diff_hunk_h_eq(vr->hunk_h, dv->cur_hunk)) ? 1 : 0;

        if (!dv->unified) {
            b32 has_l = (ll >= 0 && ll < dv->left.line_count) ? 1 : 0;
            b32 has_r = (rl >= 0 && rl < dv->right.line_count) ? 1 : 0;
            Str ls = has_l ? note_diff_side_line(&dv->left, ll) : STR_EMPTY;
            Str rs = has_r ? note_diff_side_line(&dv->right, rl) : STR_EMPTY;
            const NoteDiffIntraSlot *isl = 0;
            if (vr->kind == DIFF_ROW_MOD && has_l && has_r) {
                isl = note_diff_get_intraline(dv, (i32)vr->raw_row, ll, rl, ls, rs);
            }
            i32 lw_px = note_diff_draw_split_side(ui, dv, g, pal, g->left_pane, g->left_gut, g->left_txt,
                                                  ry, ri, ll, has_l, ls,
                                                  (vr->kind == DIFF_ROW_DEL || vr->kind == DIFF_ROW_MOD),
                                                  pal->del_bg, pal->del_em, is_cur_h,
                                                  isl ? isl->sp_l : 0, isl ? isl->nl : 0, &syn_l, dpi, tab_w);
            i32 rw_px = note_diff_draw_split_side(ui, dv, g, pal, g->right_pane, g->right_gut, g->right_txt,
                                                  ry, ri, rl, has_r, rs,
                                                  (vr->kind == DIFF_ROW_INS || vr->kind == DIFF_ROW_MOD),
                                                  pal->ins_bg, pal->ins_em, is_cur_h,
                                                  isl ? isl->sp_r : 0, isl ? isl->nr : 0, &syn_r, dpi, tab_w);
            vis_max_px = i32_max(vis_max_px, i32_max(lw_px, rw_px));

            b32 first_h = (hi >= 0 && (vi == first || !diff_hunk_h_eq(dv->vis[vi - 1].hunk_h, vr->hunk_h))) ? 1 : 0;
            if (first_h && (g->can_l2r || g->can_r2l)) {
                Rect drow = rect_make(g->div_r.x + 1, ry + 1, i32_max(1, g->div_r.w - 2), i32_max(1, g->lh - 2));
                if (g->can_r2l && g->can_l2r) {
                    i32 hw = drow.w / 2;
                    Rect bl = rect_make(drow.x, drow.y, i32_max(1, hw - 1), drow.h);
                    Rect br = rect_make(drow.x + hw, drow.y, i32_max(1, drow.w - hw), drow.h);
                    if (hot && (ui_region_contains(bl, inp->mouse_x, inp->mouse_y) ||
                                ui_region_contains(br, inp->mouse_x, inp->mouse_y))) div_btn_hit = 1;
                    if (note_diff_draw_action_pill(ui, bl, STR("\xC2\xAB"), u_fpx, hot, STR("Copy change Right \xE2\x86\x92 Left"))) {
                        act.apply_hunk = hi;
                        act.apply_l2r = 0;
                    }
                    if (note_diff_draw_action_pill(ui, br, STR("\xC2\xBB"), u_fpx, hot, STR("Copy change Left \xE2\x86\x92 Right"))) {
                        act.apply_hunk = hi;
                        act.apply_l2r = 1;
                    }
                } else {
                    if (hot && ui_region_contains(drow, inp->mouse_x, inp->mouse_y)) div_btn_hit = 1;
                    if (note_diff_draw_action_pill(ui, drow, g->can_l2r ? STR("\xC2\xBB") : STR("\xC2\xAB"), u_fpx, hot,
                                                   g->can_l2r ? STR("Copy change Left \xE2\x86\x92 Right")
                                                              : STR("Copy change Right \xE2\x86\x92 Left"))) {
                        act.apply_hunk = hi;
                        act.apply_l2r = g->can_l2r;
                    }
                }
            }
            if (hot && !dv->dragging_split && inp->btn_pressed[OS_MBTN_LEFT]) {
                if (ui_region_contains(rect_make(g->left_pane.x, ry, g->left_pane.w, g->lh), inp->mouse_x, inp->mouse_y)) note_diff_handle_body_click(ui, dv, vi, 0, ll, hi, &act);
                else if (ui_region_contains(rect_make(g->right_pane.x, ry, g->right_pane.w, g->lh), inp->mouse_x, inp->mouse_y)) note_diff_handle_body_click(ui, dv, vi, 1, rl, hi, &act);
            }
            continue;
        }

        /* Unified view row */
        if (vr->is_hunk_hdr && hi >= 0 && hi < dv->hunk_count) {
            const NoteDiffHunk *h = &dv->hunks[hi];
            draw_rect_fill(c, row_r, th->bar_bg);
            draw_rect_fill(c, rect_get_top(row_r, 1), th->bar_border);
            draw_rect_fill(c, rect_get_bottom(row_r, 1), th->bar_border);
            if (is_cur_h) draw_rect_fill(c, rect_make(row_r.x, ry, NDIFF_HUNK_BAR_W, g->lh), th->accent_bg);
            Rect rem_h = rect_pad_xy(row_r, g->text_pad_x, 2);
            if (g->can_r2l) note_diff_draw_uni_hdr_pill(ui, &rem_h, STR("Apply R\xE2\x86\x92L"), u_fpx, ppad, pgap, hot, STR("Copy change Right \xE2\x86\x92 Left"), hi, 0, &act);
            if (g->can_l2r) note_diff_draw_uni_hdr_pill(ui, &rem_h, STR("Apply L\xE2\x86\x92R"), u_fpx, ppad, pgap, hot, STR("Copy change Left \xE2\x86\x92 Right"), hi, 1, &act);
            Str hs = str_fmt(&app->frame, "@@ -%d,%d +%d,%d @@",
                             (h->left_count > 0) ? (h->left_start + 1) : h->left_start, h->left_count,
                             (h->right_count > 0) ? (h->right_start + 1) : h->right_start, h->right_count);
            canvas_push_clip(c, rem_h);
            draw_text(c, OS_FONT_MONO, g->fpx, rem_h.x, ry + g->text_dy, hs, th->muted_text);
            canvas_pop_clip(c);
            continue;
        }

        b32 is_del = (vr->kind == DIFF_ROW_DEL) ? 1 : 0;
        b32 is_ins = (vr->kind == DIFF_ROW_INS) ? 1 : 0;
        if (is_del) draw_rect_fill(c, row_r, pal->del_bg);
        else if (is_ins) draw_rect_fill(c, row_r, pal->ins_bg);
        if (g->gutter_w > 0) {
            note_diff_draw_gutter_num(c, &app->frame, rect_make(g->uni_old_gut.x, ry, g->uni_old_gut.w, g->lh),
                                      is_ins ? IDX_NONE : ll, g->fpx, g->gut_pad_x, g->text_dy, th->gutter_fg);
            note_diff_draw_gutter_num(c, &app->frame, rect_make(g->uni_new_gut.x, ry, g->uni_new_gut.w, g->lh),
                                      is_del ? IDX_NONE : rl, g->fpx, g->gut_pad_x, g->text_dy, th->gutter_fg);
        }
        if (is_del || is_ins) {
            Str sgn = is_del ? STR("-") : STR("+");
            i32 sw = os_text_width(OS_FONT_MONO, g->fpx, sgn);
            draw_text(c, OS_FONT_MONO, g->fpx, g->uni_sign_r.x + (g->uni_sign_r.w - sw) / 2,
                      ry + g->text_dy, sgn, is_del ? pal->del_solid : pal->ins_solid);
        }
        if (is_cur_h) draw_rect_fill(c, rect_make(g->body_r.x, ry, NDIFF_HUNK_BAR_W, g->lh), th->accent_bg);

        Str line = is_ins ? note_diff_side_line(&dv->right, rl) : note_diff_side_line(&dv->left, ll);
        const NoteDiffIntraSlot *isl = 0;
        if ((is_del || is_ins) && (i32)vr->raw_row >= 0 && (i32)vr->raw_row < dv->row_count &&
            dv->rows[vr->raw_row].kind == DIFF_ROW_MOD) {
            const NoteDiffRow *raw = &dv->rows[vr->raw_row];
            i32 rll = diff_line_h_to_idx0(raw->left_line), rrl = diff_line_h_to_idx0(raw->right_line);
            isl = note_diff_get_intraline(dv, (i32)vr->raw_row, rll, rrl,
                                          note_diff_side_line(&dv->left, rll),
                                          note_diff_side_line(&dv->right, rrl));
        }
        i32 upx = note_diff_draw_code_line(ui, dv, g, g->uni_txt, ry, ri, line,
                                           isl ? (is_ins ? isl->sp_r : isl->sp_l) : 0,
                                           isl ? (is_ins ? isl->nr : (is_del ? isl->nl : 0)) : 0,
                                           is_ins ? pal->ins_em : pal->del_em,
                                           is_ins ? &syn_r : &syn_l, dpi, tab_w);
        vis_max_px = i32_max(vis_max_px, upx);
        if (hot && inp->btn_pressed[OS_MBTN_LEFT] && ui_region_contains(row_r, inp->mouse_x, inp->mouse_y)) {
            i32 side = is_ins ? 1 : (is_del ? 0 : (dv->right.kind == DIFF_SRC_TAB ? 1 : 0));
            note_diff_handle_body_click(ui, dv, vi, side, (side == 1) ? rl : ll, hi, &act);
        }
    }
    canvas_pop_clip(c);

    if (!dv->unified && hot && !div_btn_hit && ui_region_contains(g->div_r, inp->mouse_x, inp->mouse_y)) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            f64 dt = ui->now_sec - dv->last_split_click_t;
            if (dt >= 0.0 && dt <= NE_DBLCLK_SEC) {
                dv->split_ratio = NDIFF_SPLIT_DEF;
                dv->last_split_click_t = 0.0;
                dv->dragging_split = 0;
            } else {
                dv->dragging_split = 1;
                dv->last_split_click_t = ui->now_sec;
            }
            *ui->f.needs_redraw = 1;
        }
    }
    if (dv->dragging_split) {
        if (dv->unified || !inp->btn_down[OS_MBTN_LEFT]) dv->dragging_split = 0;
        else {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
            i32 aw = i32_max(1, g->body_r.w - g->div_w);
            dv->split_ratio = f32_clamp(NDIFF_SPLIT_MIN, (f32)(inp->mouse_x - g->body_r.x - g->div_w / 2) / (f32)aw, NDIFF_SPLIT_MAX);
            *ui->f.needs_redraw = 1;
        }
    }

    if (out_max_px) *out_max_px = vis_max_px;
    if (act.jump_tab_uid != 0) {
        note_diff_jump_to_tab_line(app, act.jump_tab_uid, act.jump_line);
        *ui->f.needs_redraw = 1;
    } else if (act.toggle_fold >= 0) {
        note_diff_toggle_fold(dv, act.toggle_fold);
        *ui->f.needs_redraw = 1;
    } else if (act.apply_hunk >= 0) {
        (void)note_diff_apply_hunk(app, act.apply_hunk, act.apply_l2r, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
}

/* ---- Main Diff Viewport Entry Point ---- */

static void note_diff_draw_viewport(NoteUi *ui, Rect er) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    note_diff_sync_live(app);
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active) return;

    if (dv->split_ratio < NDIFF_SPLIT_MIN || dv->split_ratio > NDIFF_SPLIT_MAX) dv->split_ratio = NDIFF_SPLIT_DEF;
    NoteDiffPalette pal = note_diff_palette(ui->th);
    NoteDiffGeom g = note_diff_calc_geom(app, dv, er);
    note_diff_draw_header(ui, dv, &pal, g.hdr_r);
    if (note_diff_get(app) != dv || !dv->active) return;
    g = note_diff_calc_geom(app, dv, er);
    dv->last_vis_rows = g.vis_rows;
    dv->scroll_row = i32_clamp(0, dv->scroll_row, g.max_scroll_row);
    dv->scroll_x = i32_clamp(0, dv->scroll_x, g.max_scroll_x);
    note_diff_draw_vbar(ui, dv, &g, &pal);
    note_diff_draw_hbar(ui, dv, &g);

    b32 hot = note_editor_canvas_begin(c, inp, ui->f.allow_input && !dv->dragging_vbar && !dv->dragging_hbar, g.body_r);
    if (hot && (ui_wheel_has_y(inp) || ui_wheel_has_x(inp))) {
        f32 dpi = editor_dpi(app), spd = note_effective_scroll_speed(app);
        f32 h_axis = ui_wheel_horiz_axis(inp);
        if ((inp->mods & OS_MOD_CTRL) != 0 && ui_wheel_has_y(inp)) {
            note_app_set_editor_font_size(app, app->editor_font_size + ui_wheel_zoom_step(inp));
        } else if (f32_abs(h_axis) > OS_SCROLL_EPS) {
            i32 hstep = ui_sc(dpi, (f32)NE_HSCROLL_STEP_PX, NDIFF_HSCROLL_MIN);
            (void)ui_wheel_scroll_i32(&dv->scroll_x, g.max_scroll_x, h_axis, (f32)hstep, spd);
        } else if (ui_wheel_has_y(inp)) {
            f32 step = inp->scroll_is_smooth ? (NE_SCROLL_SMOOTH_STEP * dpi) : (f32)(g.lh * NDIFF_WHEEL_ROWS);
            dv->scroll_rem_px = f32_clamp(-(f32)NE_SCROLL_MAX_REM_PX,
                                          dv->scroll_rem_px + ui_wheel_step_px(inp->scroll_y, step, spd),
                                          (f32)NE_SCROLL_MAX_REM_PX);
        }
        *ui->f.needs_redraw = 1;
    }
    if (note_diff_smooth_scroll_step(app, dv, ui->f.dt, g.lh, g.max_scroll_row)) app->animating = 1;

    i32 vis_max_px = 0;
    if (dv->vis_count <= 0) {
        draw_rect_fill(c, g.body_r, ui->th->bg);
        Str es = (dv->left.is_binary || dv->right.is_binary)
                     ? STR("Binary file comparison is not supported")
                     : (dv->changes_only ? STR("Files are identical (0 changes)") : STR("Both sides are empty"));
        i32 u_fpx = ui_font_px(ui->f.scale, app->tw.font_ui_lg);
        canvas_push_clip(c, g.body_r);
        draw_text(c, OS_FONT_REGULAR, u_fpx,
                  g.body_r.x + i32_max(g.text_pad_x, (g.body_r.w - os_text_width(OS_FONT_REGULAR, u_fpx, es)) / 2),
                  g.body_r.y + (g.body_r.h - os_font_metrics(OS_FONT_REGULAR, u_fpx).line_height) / 2,
                  es, ui->th->muted_text);
        canvas_pop_clip(c);
    } else {
        note_diff_draw_body(ui, dv, &g, &pal, hot, &vis_max_px);
    }
    if (note_diff_get(app) == dv && dv->active) {
        dv->max_vis_line_px = dv->dragging_hbar ? i32_max(dv->max_vis_line_px, vis_max_px) : vis_max_px;
        b32 next_hbar = (er.h - g.hdr_r.h > g.sb_w * 2 && (dv->scroll_x > 0 || dv->max_vis_line_px > g.pane_text_w)) ? 1 : 0;
        if (next_hbar != g.show_hbar) *ui->f.needs_redraw = 1;
    }
    app->fast_paint.valid = 0;
    note_editor_canvas_end(c);
}
