#pragma once

/*
 * app/note_word_ruler.h — Interactive Physical-PPI Horizontal Ruler (Pure C11).
 *
 * Included by app/note_views.c (via app/note_views_dock.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_ui.h"

enum {
    WRUL_DRAG_NONE     = 0,
    WRUL_DRAG_LEFT     = 1,
    WRUL_DRAG_FIRST    = 2,
    WRUL_DRAG_RIGHT    = 3,
    WRUL_PPI_MIN       = 48,
    WRUL_PPI_MAX       = 600,
    WRUL_EIGHTHS_IN    = 8,
    WRUL_HALF_IN       = 4,
    WRUL_MAX_EIGHTHS   = 256,
    WRUL_TICK_FULL_H   = 5,
    WRUL_TICK_HALF_H   = 3,
    WRUL_TICK_EIGHTH_H = 2,
    WRUL_FONT_MIN      = 8,
    WRUL_TRI_HW_MIN    = 4,
    WRUL_TRI_H_MIN     = 4,
    WRUL_TRI_BAND_DIV  = 3,
    WRUL_HIT_PAD       = 4,
    WRUL_LBL_EDGE_PAD  = 4,
    WRUL_LBL_GAP       = 2,
    WRUL_TIP_BUF_CAP   = 64,
};

static const f32 WRUL_DEF_PPI       = 96.0f;
static const f32 WRUL_A4_W_IN       = 8.27f;
static const f32 WRUL_LTR_W_IN      = 8.50f;
static const f32 WRUL_MARGIN_MIN_IN = 0.25f;
static const f32 WRUL_MARGIN_MAX_IN = 2.50f;
static const f32 WRUL_MIN_BODY_IN   = 1.00f;
static const f32 WRUL_EIGHTH_IN_F   = 0.125f;
static const f32 WRUL_SNAP_STEP_IN  = 0.125f;
static const f32 WRUL_HALF_F32      = 0.5f;
static const f32 WRUL_FONT_DP       = 9.0f;
static const f32 WRUL_TRI_HW_DP     = 5.0f;
static const f32 WRUL_TRI_H_DP      = 5.0f;
static const f32 WRUL_MIN_PX_PER_IN = 24.0f;

typedef struct {
    i32 handle;
    u64 tab_uid;
    f64 last_click_t;
    i32 last_click_h;
} WordRulerDrag;

static const f64 WRUL_DBLCLK_SEC = 0.40;
static WordRulerDrag g_word_ruler_drag = { 0, 0, 0.0, 0 };

static f32 word_ruler_ppi(const NoteApp *app) {
    OS_ScreenFontInfo si = os_font_screen_info();
    if (si.ppi >= WRUL_PPI_MIN && si.ppi <= WRUL_PPI_MAX) return (f32)si.ppi;
    f32 dpi = (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    return WRUL_DEF_PPI * dpi;
}

static f32 word_ruler_snap(f32 val, b32 fine) {
    if (fine) return val;
    f32 steps = f32_floor(val / WRUL_SNAP_STEP_IN + WRUL_HALF_F32);
    return steps * WRUL_SNAP_STEP_IN;
}

static Rect word_ruler_handle_hit(i32 cx, i32 y0, i32 y1, i32 hw) {
    i32 pad = hw + WRUL_HIT_PAD;
    return rect_make(cx - pad, y0, pad * 2, i32_max(1, y1 - y0));
}

void note_word_draw_ruler(NoteUi *ui, Rect ruler_r, i32 page_x, i32 page_w) {
    if (!ui || !ui->app || ruler_r.w <= 0 || ruler_r.h <= 0) return;
    NoteApp *app = ui->app;
    NoteTab *tab = note_app_active_tab(app);
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    note_surface_begin(c, NOTE_WT_RULER, STR("word_ruler"), ruler_r, UI_WF_ALLOW_TEXT_CLIP);
    draw_rect_fill(c, ruler_r, th->tab_bg);
    draw_rect_fill(c, rect_get_bottom(ruler_r, 1), th->bar_border);

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) v3->word_ruler_dragging = 0;

    if (!tab || tab->is_diff || tab->doc.is_binary) {
        g_word_ruler_drag.handle = WRUL_DRAG_NONE;
        note_surface_end(c);
        return;
    }

    if (page_w <= 0) {
        page_x = ruler_r.x;
        page_w = ruler_r.w;
    }
    f32 paper_in = tab->word_paper_a4 ? WRUL_A4_W_IN : WRUL_LTR_W_IN;
    f32 ppi = word_ruler_ppi(app);
    f32 px_per_in = tab->word_page_layout
                        ? f32_max(WRUL_MIN_PX_PER_IN, (f32)page_w / paper_in)
                        : f32_max(WRUL_MIN_PX_PER_IN, ppi);
    f32 total_in = (f32)page_w / px_per_in;

    f32 ml = f32_clamp(WRUL_MARGIN_MIN_IN,
                       tab->word_margin_l_in > 0.0f ? tab->word_margin_l_in : 1.0f,
                       WRUL_MARGIN_MAX_IN);
    f32 mr = f32_clamp(WRUL_MARGIN_MIN_IN,
                       tab->word_margin_r_in > 0.0f ? tab->word_margin_r_in : 1.0f,
                       WRUL_MARGIN_MAX_IN);
    f32 fi_max = f32_min(WRUL_MARGIN_MAX_IN, f32_max(0.0f, (total_in - ml - mr) / (f32)NWP_FIRST_IND_DIV));
    f32 fi = f32_clamp(0.0f, tab->word_first_indent_in, fi_max);

    i32 x_ml = page_x + (i32)(ml * px_per_in + WRUL_HALF_F32);
    i32 x_fi = page_x + (i32)((ml + fi) * px_per_in + WRUL_HALF_F32);
    i32 x_mr = page_x + page_w - (i32)(mr * px_per_in + WRUL_HALF_F32);
    i32 tri_hw = ui_sc(z, WRUL_TRI_HW_DP, WRUL_TRI_HW_MIN);
    i32 mid_y = ruler_r.y + ruler_r.h / 2;
    i32 bot_y = ruler_r.y + ruler_r.h - 1;

    Rect hit_fi = word_ruler_handle_hit(x_fi, ruler_r.y, mid_y, tri_hw);
    Rect hit_ml = word_ruler_handle_hit(x_ml, mid_y, bot_y, tri_hw);
    Rect hit_mr = word_ruler_handle_hit(x_mr, ruler_r.y, bot_y, tri_hw);

    if (g_word_ruler_drag.tab_uid != tab->tab_uid || !inp->btn_down[OS_MBTN_LEFT]) {
        g_word_ruler_drag.handle = WRUL_DRAG_NONE;
    }

    b32 over_fi = ui->f.allow_input && ui_region_contains(hit_fi, inp->mouse_x, inp->mouse_y);
    b32 over_ml = ui->f.allow_input && ui_region_contains(hit_ml, inp->mouse_x, inp->mouse_y);
    b32 over_mr = ui->f.allow_input && ui_region_contains(hit_mr, inp->mouse_x, inp->mouse_y);

    if (ui->f.allow_input && inp->btn_pressed[OS_MBTN_LEFT]) {
        i32 hit_h = over_fi ? WRUL_DRAG_FIRST : (over_ml ? WRUL_DRAG_LEFT : (over_mr ? WRUL_DRAG_RIGHT : WRUL_DRAG_NONE));
        if (hit_h != WRUL_DRAG_NONE) {
            f64 dt = ui->now_sec - g_word_ruler_drag.last_click_t;
            if (g_word_ruler_drag.last_click_h == hit_h && g_word_ruler_drag.last_click_t > 0.0 &&
                dt >= 0.0 && dt <= WRUL_DBLCLK_SEC) {
                if (hit_h == WRUL_DRAG_FIRST) tab->word_first_indent_in = 0.0f;
                else {
                    tab->word_margin_l_in = 1.0f;
                    tab->word_margin_r_in = 1.0f;
                }
                g_word_ruler_drag.handle = WRUL_DRAG_NONE;
                g_word_ruler_drag.last_click_t = 0.0;
                g_word_ruler_drag.last_click_h = WRUL_DRAG_NONE;
                tab->max_scroll_valid = 0;
                app->fast_paint.valid = 0;
                note_app_set_status(app, (hit_h == WRUL_DRAG_FIRST) ? "First-line indent reset to 0.00\"" : "Page margins reset to 1.00\"");
                *ui->f.needs_redraw = 1;
            } else {
                g_word_ruler_drag.handle = hit_h;
                g_word_ruler_drag.tab_uid = tab->tab_uid;
                g_word_ruler_drag.last_click_t = ui->now_sec;
                g_word_ruler_drag.last_click_h = hit_h;
            }
        }
    }

    if (g_word_ruler_drag.handle != WRUL_DRAG_NONE && inp->btn_down[OS_MBTN_LEFT]) {
        b32 fine = (inp->mods & OS_MOD_SHIFT) != 0u;
        f32 max_pair = f32_max(WRUL_MARGIN_MIN_IN, total_in - WRUL_MIN_BODY_IN);
        if (g_word_ruler_drag.handle == WRUL_DRAG_LEFT) {
            f32 raw = (f32)(inp->mouse_x - page_x) / px_per_in;
            f32 lim = f32_min(WRUL_MARGIN_MAX_IN, f32_max(WRUL_MARGIN_MIN_IN, max_pair - mr));
            ml = f32_clamp(WRUL_MARGIN_MIN_IN, word_ruler_snap(raw, fine), lim);
            tab->word_margin_l_in = ml;
            fi_max = f32_min(WRUL_MARGIN_MAX_IN, f32_max(0.0f, (total_in - ml - mr) / (f32)NWP_FIRST_IND_DIV));
            if (tab->word_first_indent_in > fi_max) {
                fi = fi_max;
                tab->word_first_indent_in = fi;
            }
        } else if (g_word_ruler_drag.handle == WRUL_DRAG_FIRST) {
            f32 raw = (f32)(inp->mouse_x - page_x) / px_per_in - ml;
            fi = f32_clamp(0.0f, word_ruler_snap(raw, fine), fi_max);
            tab->word_first_indent_in = fi;
        } else if (g_word_ruler_drag.handle == WRUL_DRAG_RIGHT) {
            f32 raw = (f32)(page_x + page_w - inp->mouse_x) / px_per_in;
            f32 lim = f32_min(WRUL_MARGIN_MAX_IN, f32_max(WRUL_MARGIN_MIN_IN, max_pair - ml));
            mr = f32_clamp(WRUL_MARGIN_MIN_IN, word_ruler_snap(raw, fine), lim);
            tab->word_margin_r_in = mr;
            fi_max = f32_min(WRUL_MARGIN_MAX_IN, f32_max(0.0f, (total_in - ml - mr) / (f32)NWP_FIRST_IND_DIV));
            if (tab->word_first_indent_in > fi_max) {
                fi = fi_max;
                tab->word_first_indent_in = fi;
            }
        }
        x_ml = page_x + (i32)(ml * px_per_in + WRUL_HALF_F32);
        x_fi = page_x + (i32)((ml + fi) * px_per_in + WRUL_HALF_F32);
        x_mr = page_x + page_w - (i32)(mr * px_per_in + WRUL_HALF_F32);
        if (v3) {
            v3->word_ruler_dragging = 1;
            v3->word_ruler_guide_x = (g_word_ruler_drag.handle == WRUL_DRAG_FIRST)
                                         ? x_fi
                                         : ((g_word_ruler_drag.handle == WRUL_DRAG_LEFT) ? x_ml : x_mr);
        }
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
        tab->max_scroll_valid = 0;
        app->fast_paint.valid = 0;
        *ui->f.needs_redraw = 1;
    } else if (over_fi || over_ml || over_mr) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;
        char tip[WRUL_TIP_BUF_CAP];
        Rect ar = over_fi ? hit_fi : (over_ml ? hit_ml : hit_mr);
        if (over_fi) cstr_fmt(tip, (isize)sizeof(tip), "First-Line Indent: %.2f\" (dbl-click to reset)", (f64)fi);
        else if (over_ml) cstr_fmt(tip, (isize)sizeof(tip), "Left Margin: %.2f\" (dbl-click to reset)", (f64)ml);
        else cstr_fmt(tip, (isize)sizeof(tip), "Right Margin: %.2f\" (dbl-click to reset)", (f64)mr);
        note_set_hover_tooltip(app, str_from_cstr(tip), ar.x + ar.w / 2, ruler_r.y + ruler_r.h, 1, ui->now_sec);
        app->anchors.hit_tooltip = 1;
    }

    canvas_push_clip(c, ruler_r);

    /* Printable column band vs shaded margins */
    i32 body_x0 = i32_clamp(page_x, x_ml, page_x + page_w);
    i32 body_x1 = i32_clamp(body_x0, x_mr, page_x + page_w);
    Rect body_r = rect_make(body_x0, ruler_r.y + 1, i32_max(0, body_x1 - body_x0), i32_max(1, ruler_r.h - 2));
    if (body_r.w > 0) draw_rect_fill(c, body_r, th->input_bg);
    draw_rect_fill(c, rect_make(page_x, ruler_r.y, 1, ruler_r.h), th->bar_border);
    draw_rect_fill(c, rect_make(page_x + page_w - 1, ruler_r.y, 1, ruler_r.h), th->bar_border);

    /* 1/8", 1/2", and 1" calibration ticks + margin-relative inch numbers (Google Docs / Word style) */
    i32 fpx = i32_max(WRUL_FONT_MIN, ui_font_px(z, WRUL_FONT_DP));
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, fpx);
    i32 ty = ruler_r.y + i32_max(1, (ruler_r.h - fm.line_height) / 2 - 1);
    i32 min_e = -i32_min(WRUL_MAX_EIGHTHS, (i32)(ml * (f32)WRUL_EIGHTHS_IN) + 1);
    i32 max_e = i32_min(WRUL_MAX_EIGHTHS, (i32)((total_in - ml) * (f32)WRUL_EIGHTHS_IN) + 1);

    for (i32 e = min_e; e <= max_e; ++e) {
        i32 tx = x_ml + (i32)((f32)e * WRUL_EIGHTH_IN_F * px_per_in + (e >= 0 ? WRUL_HALF_F32 : -WRUL_HALF_F32));
        if (tx < page_x || tx > page_x + page_w) continue;
        if (tx < ruler_r.x || tx >= ruler_r.x + ruler_r.w) continue;
        i32 ae = i32_abs(e);
        b32 is_inch = ((ae % WRUL_EIGHTHS_IN) == 0);
        b32 is_half = (!is_inch && (ae % WRUL_HALF_IN) == 0);
        i32 th_px = is_inch ? WRUL_TICK_FULL_H : (is_half ? WRUL_TICK_HALF_H : WRUL_TICK_EIGHTH_H);
        i32 t_h = i32_min(th_px, i32_max(1, ruler_r.h - 2));
        draw_rect_fill(c, rect_make(tx, bot_y - t_h, 1, t_h), is_inch ? th->text : th->muted_text);

        if (is_inch && ae > 0) {
            Str num = str_fmt(&app->frame, "%d", ae / WRUL_EIGHTHS_IN);
            i32 nw = os_text_width(OS_FONT_REGULAR, fpx, num);
            i32 nx = tx - nw / 2;
            i32 clr = tri_hw + WRUL_LBL_GAP;
            if (nx < x_ml + clr && nx + nw > x_ml - clr) nx = x_ml + clr;
            if (nx < x_fi + clr && nx + nw > x_fi - clr) nx = x_fi + clr;
            if (nx < x_mr + clr && nx + nw > x_mr - clr) nx = x_mr - clr - nw;
            if (nx >= page_x + WRUL_LBL_EDGE_PAD && nx + nw <= page_x + page_w - WRUL_LBL_EDGE_PAD) {
                draw_text(c, OS_FONT_REGULAR, fpx, nx, ty, num, th->muted_text);
            }
        }
    }

    /* Draggable margin & first-line indent triangles positioned at top/bottom edges */
    i32 tri_h = i32_clamp(WRUL_TRI_H_MIN, ui_sc(z, WRUL_TRI_H_DP, WRUL_TRI_H_MIN),
                          i32_max(WRUL_TRI_H_MIN, (ruler_r.h - 2) / WRUL_TRI_BAND_DIV));
    f32 hwf = (f32)tri_hw;
    f32 fy_top = (f32)(ruler_r.y + 1);
    f32 fy_top_tip = fy_top + (f32)tri_h;
    f32 fy_bot = (f32)(bot_y - 1);
    f32 fy_bot_tip = fy_bot - (f32)tri_h;

    Color col_fi = (g_word_ruler_drag.handle == WRUL_DRAG_FIRST || over_fi) ? th->accent_bg : th->text;
    Color col_ml = (g_word_ruler_drag.handle == WRUL_DRAG_LEFT || over_ml) ? th->accent_bg : th->text;
    Color col_mr = (g_word_ruler_drag.handle == WRUL_DRAG_RIGHT || over_mr) ? th->accent_bg : th->text;

    /* First-line indent: compact top downward triangle */
    draw_tri_aa(c, (f32)x_fi - hwf, fy_top, (f32)x_fi + hwf, fy_top, (f32)x_fi, fy_top_tip, col_fi);
    /* Left margin: compact bottom upward triangle */
    draw_tri_aa(c, (f32)x_ml, fy_bot_tip, (f32)x_ml + hwf, fy_bot, (f32)x_ml - hwf, fy_bot, col_ml);
    /* Right margin: compact bottom upward triangle */
    draw_tri_aa(c, (f32)x_mr, fy_bot_tip, (f32)x_mr + hwf, fy_bot, (f32)x_mr - hwf, fy_bot, col_mr);

    canvas_pop_clip(c);
    note_surface_end(c);
}
