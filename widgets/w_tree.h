#pragma once

/*
 * widgets/w_tree.h — Standalone Reusable Virtualized Collapsible Tree Widget (Pure C11).
 *
 * Built solely on base/base_ui.h (zero libc, zero app/ refs, Win64 -Wstack-usage=4096 safe).
 * Renders O(visible_rows) tree items with indent guides, AA disclosure chevrons,
 * customizable key/value/badge colors, zebra stripes, keyboard navigation, and scrollbar.
 */

#include "base/base_ui.h"

/* ---- Public Types ---- */

typedef struct {
    i32   depth;
    b32   has_children;
    b32   expanded;
    Str   key;
    Str   value;
    Str   badge;
    Color key_color;   /* a == 0 -> uses st->text */
    Color value_color; /* a == 0 -> uses st->muted */
    Color badge_color; /* a == 0 -> uses st->muted */
} WTreeRow;

typedef struct {
    void *ctx;
    i32  (*row_count)(void *ctx);
    b32  (*row_info)(void *ctx, i32 row, Arena *a, WTreeRow *out);
    b32  (*on_toggle)(void *ctx, i32 row, b32 expand);
    i32  (*parent_row)(void *ctx, i32 row);
    void (*on_select)(void *ctx, i32 row);
    void (*on_activate)(void *ctx, i32 row);
} WTreeModel;

typedef struct {
    i32 scroll_row;
    i32 sel_row;
    i32 last_vis_rows;
    i32 last_click_row;
    f64 last_click_t;
    b32 dragging_vbar;
    i32 vbar_grab_y;
    f32 font_px;
    b32 initialized;
} WTreeState;

/* ---- Named Constants ---- */

enum {
    WTREE_PAD_X_MIN    = 6,
    WTREE_INDENT_MIN   = 14,
    WTREE_TRI_BOX_MIN  = 12,
    WTREE_LINE_PAD_MIN = 4,
    WTREE_SBAR_MIN_W   = 10,
    WTREE_SBAR_PAD     = 2,
    WTREE_THUMB_MIN    = 20,
    WTREE_WHEEL_ROWS   = 3,
    WTREE_PAGE_MIN     = 4,
    WTREE_ZEBRA_A      = 10,
    WTREE_SEL_A        = 46,
    WTREE_SEL_BAR_W    = 2,
    WTREE_HIT_SLOP_PX  = 3,
    WTREE_ELL_CAP      = 256,
};

static const f32 WTREE_DEF_FONT_DP = 13.0f;
static const f32 WTREE_LINE_PAD_DP = 5.0f;
static const f32 WTREE_PAD_X_DP    = 8.0f;
static const f32 WTREE_INDENT_DP   = 18.0f;
static const f32 WTREE_TRI_BOX_DP  = 16.0f;
static const f32 WTREE_SBAR_W_DP   = 12.0f;
static const f32 WTREE_GAP_DP      = 6.0f;
static const f64 WTREE_DBLCLK_SEC  = 0.42;

/* ---- Internal Helpers ---- */

static inline i32 wtree_total(const WTreeModel *m) {
    return (m && m->row_count) ? i32_max(0, m->row_count(m->ctx)) : 0;
}

static inline void wtree_select(const WTreeModel *m, WTreeState *ts, i32 row, i32 total, i32 vis_rows) {
    if (total <= 0) {
        ts->sel_row = IDX_NONE;
        ts->scroll_row = 0;
        return;
    }
    i32 nr = i32_clamp(0, row, total - 1);
    b32 changed = (nr != ts->sel_row) ? 1 : 0;
    ts->sel_row = nr;
    i32 vr = i32_max(1, vis_rows);
    if (nr < ts->scroll_row) ts->scroll_row = nr;
    else if (nr >= ts->scroll_row + vr) ts->scroll_row = nr - vr + 1;
    ts->scroll_row = i32_clamp(0, ts->scroll_row, i32_max(0, total - vr));
    if (changed && m && m->on_select) m->on_select(m->ctx, nr);
}

static inline i32 wtree_draw_seg(SwCanvas *c, OS_FontStyle fst, i32 fpx, i32 x, i32 y, i32 max_x, Str text, Color col) {
    if (text.len <= 0 || x >= max_x) return x;
    char ebuf[WTREE_ELL_CAP];
    Str fit = ui_ellipsize_text(text, fst, fpx, i32_max(0, max_x - x), ebuf, (isize)sizeof(ebuf));
    if (fit.len <= 0) return max_x;
    return x + draw_text(c, fst, fpx, x, y, fit, col);
}

static void wtree_draw_vbar(const UiFrame *uf, Rect bar, i32 total, i32 vis_rows, WTreeState *ts, b32 *out_changed) {
    if (bar.w <= 0 || bar.h <= 0) return;
    UI_VERIFY_SCOPE_BEGIN(uf->c, UI_WT_SCROLLBAR, UI_WK_INTERACTIVE, STR("tree_vbar"),
                          bar, UI_WF_ENABLED, "base/base_ui.h", __FILE__, __LINE__);
    draw_rect_fill(uf->c, bar, uf->style->scroll_track);
    i32 max_sr = i32_max(0, total - vis_rows);
    if (max_sr <= 0) {
        ts->dragging_vbar = 0;
        UI_VERIFY_SCOPE_END(uf->c);
        return;
    }
    i32 th = i32_clamp(i32_min(bar.h, WTREE_THUMB_MIN),
                       (i32)((f64)bar.h * ((f64)vis_rows / (f64)i32_max(1, total)) + 0.5), bar.h);
    i32 trv = i32_max(1, bar.h - th);
    i32 ty = (i32)(f64_clamp(0.0, (f64)ts->scroll_row / (f64)max_sr, 1.0) * (f64)trv + 0.5);
    b32 over = uf->allow_input && ui_region_contains(bar, uf->inp->mouse_x, uf->inp->mouse_y);
    i32 my = uf->inp->mouse_y - bar.y;
    if (over && uf->inp->btn_pressed[OS_MBTN_LEFT]) {
        ts->dragging_vbar = 1;
        ts->vbar_grab_y = (my >= ty && my < ty + th) ? (my - ty) : (th / 2);
    }
    if (!uf->inp->btn_down[OS_MBTN_LEFT]) {
        ts->dragging_vbar = 0;
    } else if (ts->dragging_vbar) {
        ty = i32_clamp(0, my - ts->vbar_grab_y, trv);
        i32 nsr = i32_clamp(0, (i32)(((f64)ty / (f64)trv) * (f64)max_sr + 0.5), max_sr);
        if (nsr != ts->scroll_row) {
            ts->scroll_row = nsr;
            if (out_changed) *out_changed = 1;
        }
    }
    if ((over || ts->dragging_vbar) && uf->cursor) *uf->cursor = OS_CURSOR_HAND;
    Color tc = ts->dragging_vbar ? uf->style->accent_bg : (over ? uf->style->scroll_thumb_hot : uf->style->scroll_thumb);
    draw_rect_fill(uf->c, rect_make(bar.x + WTREE_SBAR_PAD, bar.y + ty, i32_max(2, bar.w - WTREE_SBAR_PAD * 2), th), tc);
    UI_VERIFY_SCOPE_END(uf->c);
}

/* ---- Public API ---- */

static void w_tree_state_init(WTreeState *ts) {
    if (!ts) return;
    mem_zero(ts, sizeof(*ts));
    ts->sel_row = IDX_NONE;
    ts->last_click_row = IDX_NONE;
    ts->initialized = 1;
}

static b32 w_tree_handle_keys(const WTreeModel *m, WTreeState *ts, const OS_Input *inp, b32 *out_redraw) {
    if (!m || !ts || !inp || inp->ime_active) return 0;
    i32 total = wtree_total(m);
    if (total <= 0) return 0;
    i32 vis = i32_max(1, ts->last_vis_rows);
    i32 page = i32_max(WTREE_PAGE_MIN, vis - 1);
    b32 changed = 0;

    if (ts->sel_row < 0 || ts->sel_row >= total) ts->sel_row = 0;

    if (inp->text_len == 1 && inp->text_utf8[0] == ' ' && m->row_info && m->on_toggle) {
        ArenaTemp tmp = scratch_begin(0, 0);
        WTreeRow info;
        mem_zero(&info, sizeof(info));
        if (m->row_info(m->ctx, ts->sel_row, tmp.arena, &info) && info.has_children) {
            if (m->on_toggle(m->ctx, ts->sel_row, !info.expanded)) changed = 1;
        }
        scratch_end(tmp);
    }

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if ((inp->keys[i].mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
        total = wtree_total(m);
        if (total <= 0) break;
        if (k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP ||
            k == OS_KEY_PAGE_DOWN || k == OS_KEY_HOME || k == OS_KEY_END) {
            i32 dst = (k == OS_KEY_UP) ? (ts->sel_row - 1)
                    : (k == OS_KEY_DOWN) ? (ts->sel_row + 1)
                    : (k == OS_KEY_PAGE_UP) ? (ts->sel_row - page)
                    : (k == OS_KEY_PAGE_DOWN) ? (ts->sel_row + page)
                    : (k == OS_KEY_HOME) ? 0 : (total - 1);
            wtree_select(m, ts, dst, total, vis);
            changed = 1;
        } else if ((k == OS_KEY_RIGHT || k == OS_KEY_LEFT || k == OS_KEY_RETURN) && m->row_info) {
            ArenaTemp tmp = scratch_begin(0, 0);
            WTreeRow info;
            mem_zero(&info, sizeof(info));
            if (m->row_info(m->ctx, ts->sel_row, tmp.arena, &info)) {
                if (k == OS_KEY_RIGHT) {
                    if (info.has_children && !info.expanded && m->on_toggle) {
                        if (m->on_toggle(m->ctx, ts->sel_row, 1)) changed = 1;
                    } else if (info.has_children && info.expanded && ts->sel_row + 1 < total) {
                        wtree_select(m, ts, ts->sel_row + 1, total, vis);
                        changed = 1;
                    }
                } else if (k == OS_KEY_LEFT) {
                    if (info.has_children && info.expanded && m->on_toggle) {
                        if (m->on_toggle(m->ctx, ts->sel_row, 0)) changed = 1;
                    } else if (m->parent_row) {
                        i32 pr = m->parent_row(m->ctx, ts->sel_row);
                        if (pr >= 0 && pr < total) {
                            wtree_select(m, ts, pr, total, vis);
                            changed = 1;
                        }
                    }
                } else if (k == OS_KEY_RETURN) {
                    if (info.has_children && m->on_toggle) {
                        if (m->on_toggle(m->ctx, ts->sel_row, !info.expanded)) changed = 1;
                    } else if (!info.has_children && m->on_activate) {
                        m->on_activate(m->ctx, ts->sel_row);
                        changed = 1;
                    }
                }
            }
            scratch_end(tmp);
        }
    }
    if (changed && out_redraw) *out_redraw = 1;
    return changed;
}

static void w_tree_draw(UiFrame *f, const UiStyle *st, const WTreeModel *m,
                        WTreeState *ts, Rect r, Arena *scratch) {
    if (!f || !f->c || !m || !ts || r.w <= 0 || r.h <= 0) return;
    if (!ts->initialized) w_tree_state_init(ts);

    UiFrame uf = *f;
    if (st) uf.style = st;
    const UiStyle *us = uf.style;
    f32 z = (uf.scale > 0.0f) ? uf.scale : 1.0f;

    i32 fpx = ui_font_px(z, (ts->font_px > 0.0f) ? ts->font_px : WTREE_DEF_FONT_DP);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, fpx);
    i32 lh = i32_max(1, fm.line_height + ui_sc(z, WTREE_LINE_PAD_DP, WTREE_LINE_PAD_MIN));
    i32 text_dy = (lh - fm.line_height) / 2;
    i32 pad_x = ui_sc(z, WTREE_PAD_X_DP, WTREE_PAD_X_MIN);
    i32 indent_w = ui_sc(z, WTREE_INDENT_DP, WTREE_INDENT_MIN);
    i32 tri_w = ui_sc(z, WTREE_TRI_BOX_DP, WTREE_TRI_BOX_MIN);
    i32 gap_x = ui_sc(z, WTREE_GAP_DP, WTREE_HIT_SLOP_PX);
    i32 sb_w = ui_sc(z, WTREE_SBAR_W_DP, WTREE_SBAR_MIN_W);

    Rect rem = r;
    Rect vbar_r = rect_cut_right(&rem, sb_w);
    Rect body_r = rem;
    i32 total = wtree_total(m);
    i32 vis_rows = i32_max(1, body_r.h / lh);
    i32 max_sr = i32_max(0, total - vis_rows);
    ts->last_vis_rows = vis_rows;
    ts->scroll_row = i32_clamp(0, ts->scroll_row, max_sr);
    if (ts->sel_row >= total) ts->sel_row = (total > 0) ? (total - 1) : IDX_NONE;

    ArenaTemp tmp = scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
    Arena *a = scratch ? scratch : tmp.arena;
    b32 redraw = 0;

    ui_surface_begin(uf.c, STR("w_tree"), r, UI_WF_NONE);
    wtree_draw_vbar(&uf, vbar_r, total, vis_rows, ts, &redraw);

    UI_VERIFY_SCOPE_BEGIN(uf.c, UI_WT_LIST_ROW, UI_WK_INTERACTIVE, STR("tree_body"), body_r,
                          UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, "base/base_ui.h", __FILE__, __LINE__);
    const OS_Input *inp = uf.inp;
    b32 hot = uf.allow_input && ui_region_contains(body_r, inp->mouse_x, inp->mouse_y);
    if (hot && f32_abs(inp->scroll_y) > OS_SCROLL_EPS && max_sr > 0) {
        i32 delta = (i32)(-inp->scroll_y * (f32)WTREE_WHEEL_ROWS);
        if (delta == 0) delta = (inp->scroll_y > 0.0f) ? -1 : 1;
        i32 nsr = i32_clamp(0, ts->scroll_row + delta, max_sr);
        if (nsr != ts->scroll_row) {
            ts->scroll_row = nsr;
            redraw = 1;
        }
    }
    if (hot && total > 0) {
        i32 hr = ts->scroll_row + (inp->mouse_y - body_r.y) / lh;
        if (hr >= 0 && hr < total) {
            if (uf.cursor) *uf.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                f64 now = os_now_sec();
                b32 dbl = (hr == ts->last_click_row && (now - ts->last_click_t) <= WTREE_DBLCLK_SEC) ? 1 : 0;
                wtree_select(m, ts, hr, total, vis_rows);
                if (m->row_info) {
                    ArenaTemp rt = arena_temp_begin(a);
                    WTreeRow info;
                    mem_zero(&info, sizeof(info));
                    if (m->row_info(m->ctx, hr, a, &info)) {
                        i32 tri_x = body_r.x + pad_x + i32_max(0, info.depth) * indent_w;
                        b32 on_tri = (inp->mouse_x >= tri_x - WTREE_HIT_SLOP_PX &&
                                      inp->mouse_x < tri_x + tri_w + WTREE_HIT_SLOP_PX) ? 1 : 0;
                        if (info.has_children && (on_tri || dbl) && m->on_toggle) {
                            (void)m->on_toggle(m->ctx, hr, !info.expanded);
                            total = wtree_total(m);
                            max_sr = i32_max(0, total - vis_rows);
                            ts->scroll_row = i32_clamp(0, ts->scroll_row, max_sr);
                        } else if (!info.has_children && dbl && m->on_activate) {
                            m->on_activate(m->ctx, hr);
                        }
                    }
                    arena_temp_end(rt);
                }
                ts->last_click_row = hr;
                ts->last_click_t = now;
                redraw = 1;
            }
        }
    }

    draw_rect_fill(uf.c, body_r, us->input_bg);
    canvas_push_clip(uf.c, body_r);
    Color zebra_c = rgba(us->text.r, us->text.g, us->text.b, WTREE_ZEBRA_A);
    Color sel_c = rgba(us->accent_bg.r, us->accent_bg.g, us->accent_bg.b, WTREE_SEL_A);
    i32 max_x = body_r.x + body_r.w - pad_x;

    for (i32 i = 0; i <= vis_rows; ++i) {
        i32 ri = ts->scroll_row + i;
        if (ri >= total) break;
        i32 ry = body_r.y + i * lh;
        if (ry >= body_r.y + body_r.h) break;
        Rect row_r = rect_make(body_r.x, ry, body_r.w, lh);
        b32 is_sel = (ri == ts->sel_row) ? 1 : 0;
        if (is_sel) {
            draw_rect_fill(uf.c, row_r, sel_c);
            draw_rect_fill(uf.c, rect_get_left(row_r, WTREE_SEL_BAR_W), us->accent_bg);
        } else if ((ri & 1) != 0) {
            draw_rect_fill(uf.c, row_r, zebra_c);
        }

        ArenaTemp rt = arena_temp_begin(a);
        WTreeRow info;
        mem_zero(&info, sizeof(info));
        if (m->row_info && m->row_info(m->ctx, ri, a, &info)) {
            i32 depth = i32_max(0, info.depth);
            for (i32 d = 0; d < depth; ++d) {
                i32 gx = body_r.x + pad_x + d * indent_w + tri_w / 2;
                if (gx < max_x) draw_rect_fill(uf.c, rect_make(gx, ry, 1, lh), us->panel_border);
            }
            i32 x = body_r.x + pad_x + depth * indent_w;
            if (info.has_children) {
                Rect tr = rect_center_y(rect_make(x, ry, tri_w, lh), tri_w);
                draw_icon_aa(uf.c, rect_pad(tr, 2), info.expanded ? DRAW_ICON_CHEVRON_DOWN : DRAW_ICON_CHEVRON_RIGHT,
                             is_sel ? us->accent_bg : us->muted);
            }
            x += tri_w;
            i32 ty = ry + text_dy;
            if (info.key.len > 0) {
                Color kc = (info.key_color.a > 0) ? info.key_color : us->text;
                x = wtree_draw_seg(uf.c, OS_FONT_MONO, fpx, x, ty, max_x, info.key, kc);
                if (info.value.len > 0) {
                    x = wtree_draw_seg(uf.c, OS_FONT_MONO, fpx, x, ty, max_x, STR(": "), us->muted);
                } else if (info.badge.len > 0) {
                    x += gap_x;
                }
            }
            if (info.value.len > 0) {
                Color vc = (info.value_color.a > 0) ? info.value_color : us->muted;
                x = wtree_draw_seg(uf.c, OS_FONT_MONO, fpx, x, ty, max_x, info.value, vc);
                if (info.badge.len > 0) x += gap_x;
            }
            if (info.badge.len > 0) {
                Color bc = (info.badge_color.a > 0) ? info.badge_color : us->muted;
                (void)wtree_draw_seg(uf.c, OS_FONT_REGULAR, fpx, x, ty, max_x, info.badge, bc);
            }
        }
        arena_temp_end(rt);
    }

    canvas_pop_clip(uf.c);
    draw_rect_outline(uf.c, body_r, us->panel_border, 1);
    UI_VERIFY_SCOPE_END(uf.c);
    ui_surface_end(uf.c);
    if (!scratch) scratch_end(tmp);
    if (redraw && uf.needs_redraw) *uf.needs_redraw = 1;
}
