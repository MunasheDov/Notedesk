#pragma once

/*
 * widgets/w_address_bar.h — Editable URI/Path Address Bar with Autocomplete Dropdown (Pure C11).
 *
 * Built solely on base/base_ui.h (zero libc, zero app/ refs, Win64 -Wstack-usage=4096 safe).
 * Call w_addr_bar_draw() in the chrome bar pass and w_addr_bar_draw_dropdown() in the
 * overlay/popover pass so suggestions float cleanly over content.
 */

#include "base/base_ui.h"

/* ---- Public Types ---- */

enum {
    WADDR_MAX_SUGG  = 12,
    WADDR_TEXT_CAP  = 256,
    WADDR_BADGE_CAP = 24,
};

typedef struct {
    char label[WADDR_TEXT_CAP];
    char value[WADDR_TEXT_CAP];
    char badge[WADDR_BADGE_CAP];
} WAddrSuggestion;

typedef struct {
    TextBox         box;
    b32             focused;
    b32             dropdown_open;
    i32             sel_idx;
    i32             sugg_count;
    WAddrSuggestion suggs[WADDR_MAX_SUGG];
} WAddrBar;

typedef void (*WAddrSuggestFn)(void *ctx, Str query, WAddrSuggestion *out, i32 max_out, i32 *out_count);

/* ---- Layout Constants ---- */

enum {
    WADDR_ROW_MIN_H   = 22,
    WADDR_PAD_MIN     = 4,
    WADDR_GAP_MIN     = 2,
    WADDR_SHADOW_LAYS = 4,
    WADDR_SHADOW_A    = 96,
    WADDR_MIN_POP_W   = 120,
};

static const f32 WADDR_ROW_H_DP  = 26.0f;
static const f32 WADDR_PAD_DP    = 4.0f;
static const f32 WADDR_GAP_DP    = 2.0f;
static const f32 WADDR_FONT_DP   = 13.0f;

/* ---- Internal Helpers ---- */

static inline Rect waddr_dropdown_rect(const SwCanvas *c, const WAddrBar *bar, Rect bar_r, f32 scale) {
    f32 z = (scale > 0.0f) ? scale : 1.0f;
    i32 pad = ui_sc(z, WADDR_PAD_DP, WADDR_PAD_MIN);
    i32 gap = ui_sc(z, WADDR_GAP_DP, WADDR_GAP_MIN);
    i32 row_h = ui_sc(z, WADDR_ROW_H_DP, WADDR_ROW_MIN_H);
    i32 n = i32_clamp(0, bar ? bar->sugg_count : 0, WADDR_MAX_SUGG);
    i32 pop_h = n * row_h + pad * 2;
    i32 pop_w = i32_max(WADDR_MIN_POP_W, bar_r.w);
    i32 py = bar_r.y + bar_r.h + gap;
    if (c && c->h > 0 && py + pop_h > c->h - gap && bar_r.y - gap - pop_h >= 0) {
        py = bar_r.y - gap - pop_h;
    }
    Rect pop_r = rect_make(bar_r.x, py, pop_w, pop_h);
    if (c && c->w > 0 && c->h > 0) {
        pop_r = rect_clamp_in(pop_r, rect_make(0, 0, c->w, c->h), gap);
    }
    return pop_r;
}

static inline void w_addr_close_ac(WAddrBar *bar) {
    if (!bar) return;
    bar->focused = 0;
    bar->dropdown_open = 0;
    bar->sel_idx = IDX_NONE;
}

static inline void waddr_refresh_suggs(WAddrBar *bar, WAddrSuggestFn suggest_fn, void *suggest_ctx) {
    if (!bar) return;
    bar->sugg_count = 0;
    if (suggest_fn) {
        i32 cnt = 0;
        suggest_fn(suggest_ctx, textbox_str(&bar->box), bar->suggs, WADDR_MAX_SUGG, &cnt);
        bar->sugg_count = i32_clamp(0, cnt, WADDR_MAX_SUGG);
    }
    bar->sel_idx = IDX_NONE;
    bar->dropdown_open = (bar->focused && bar->sugg_count > 0) ? 1 : 0;
}

/* ---- Public API ---- */

/* Draws editable bar + handles input/suggestions; returns 1 on submit (*out_submitted populated) */
static b32 w_addr_bar_draw(UiFrame *f, const UiStyle *st, WAddrBar *bar, Rect r,
                           Str display_text, Str placeholder,
                           WAddrSuggestFn suggest_fn, void *suggest_ctx,
                           char *out_submitted, isize out_cap) {
    if (out_submitted && out_cap > 0) out_submitted[0] = 0;
    if (!f || !f->c || !bar || r.w <= 0 || r.h <= 0) return 0;

    UiFrame uf = *f;
    if (st) uf.style = st;
    if (!bar->focused) {
        Str cur = textbox_str(&bar->box);
        if (!str_eq(cur, display_text)) textbox_set(&bar->box, display_text);
        bar->dropdown_open = 0;
        bar->sel_idx = IDX_NONE;
    }
    if (!uf.allow_input) {
        bar->dropdown_open = 0;
        bar->sel_idx = IDX_NONE;
    }

    ui_surface_begin(uf.c, STR("addr_bar"), r, UI_WF_NONE);
    b32 clicked = ui_textbox(&uf, r, &bar->box, placeholder, bar->focused);
    ui_surface_end(uf.c);

    b32 submitted = 0;
    if (clicked) {
        b32 was_focused = bar->focused;
        bar->focused = 1;
        if (!was_focused) textbox_select_all(&bar->box);
        waddr_refresh_suggs(bar, suggest_fn, suggest_ctx);
        if (uf.needs_redraw) *uf.needs_redraw = 1;
    } else if (bar->focused && uf.allow_input && uf.inp->btn_pressed[OS_MBTN_LEFT]) {
        Rect pop_r = bar->dropdown_open ? waddr_dropdown_rect(uf.c, bar, r, uf.scale) : rect_make(0, 0, 0, 0);
        b32 in_bar = ui_region_contains(r, uf.inp->mouse_x, uf.inp->mouse_y);
        b32 in_pop = (bar->dropdown_open && ui_region_contains(pop_r, uf.inp->mouse_x, uf.inp->mouse_y)) ? 1 : 0;
        if (!in_bar && !in_pop) {
            bar->focused = 0;
            bar->dropdown_open = 0;
            bar->sel_idx = IDX_NONE;
            if (uf.needs_redraw) *uf.needs_redraw = 1;
        }
    }

    if (bar->focused && uf.allow_input) {
        b32 cancelled = 0;
        b32 nav_changed = 0;
        b32 tab_completed = 0;
        for (isize i = 0; i < uf.inp->key_count; ++i) {
            OS_Key k = uf.inp->keys[i].key;
            if (k == OS_KEY_ESCAPE) {
                cancelled = 1;
                break;
            }
            if (k == OS_KEY_DOWN && bar->sugg_count > 0) {
                bar->dropdown_open = 1;
                bar->sel_idx = (bar->sel_idx + 1 >= bar->sugg_count) ? 0 : (bar->sel_idx + 1);
                nav_changed = 1;
            } else if (k == OS_KEY_UP && bar->sugg_count > 0) {
                bar->dropdown_open = 1;
                bar->sel_idx = (bar->sel_idx <= 0) ? (bar->sugg_count - 1) : (bar->sel_idx - 1);
                nav_changed = 1;
            } else if (k == OS_KEY_TAB && bar->dropdown_open && bar->sugg_count > 0) {
                i32 pick = (bar->sel_idx >= 0 && bar->sel_idx < bar->sugg_count) ? bar->sel_idx : 0;
                textbox_set(&bar->box, str_from_cstr(bar->suggs[pick].value));
                tab_completed = 1;
            }
        }
        if (cancelled) {
            bar->focused = 0;
            bar->dropdown_open = 0;
            bar->sel_idx = IDX_NONE;
            textbox_set(&bar->box, display_text);
            if (uf.needs_redraw) *uf.needs_redraw = 1;
            return 0;
        }

        b32 enter_hit = 0;
        ArenaTemp scratch = scratch_begin(0, 0);
        b32 text_ch = textbox_handle_input(&bar->box, uf.inp, scratch.arena, &enter_hit);
        scratch_end(scratch);

        if (text_ch || tab_completed) {
            waddr_refresh_suggs(bar, suggest_fn, suggest_ctx);
            if (uf.needs_redraw) *uf.needs_redraw = 1;
        } else if (nav_changed && uf.needs_redraw) {
            *uf.needs_redraw = 1;
        }

        if (enter_hit) {
            Str pick_str = textbox_str(&bar->box);
            if (bar->dropdown_open && bar->sel_idx >= 0 && bar->sel_idx < bar->sugg_count) {
                pick_str = str_from_cstr(bar->suggs[bar->sel_idx].value);
                textbox_set(&bar->box, pick_str);
            }
            if (out_submitted && out_cap > 0) cstr_copy(out_submitted, out_cap, pick_str);
            bar->focused = 0;
            bar->dropdown_open = 0;
            bar->sel_idx = IDX_NONE;
            submitted = 1;
            if (uf.needs_redraw) *uf.needs_redraw = 1;
        }
    }
    return submitted;
}

static void w_addr_bar_draw_dropdown(UiFrame *f, const UiStyle *st, WAddrBar *bar, Rect bar_r,
                                     char *out_submitted, isize out_cap, b32 *out_picked) {
    if (out_picked) *out_picked = 0;
    if (!f || !f->c || !bar || !bar->dropdown_open || bar->sugg_count <= 0) return;
    if (!f->allow_input) {
        bar->dropdown_open = 0;
        bar->sel_idx = IDX_NONE;
        return;
    }

    UiFrame uf = *f;
    if (st) uf.style = st;
    const UiStyle *use_st = uf.style;
    if (!use_st) return;
    f32 z = (uf.scale > 0.0f) ? uf.scale : 1.0f;
    i32 pad = ui_sc(z, WADDR_PAD_DP, WADDR_PAD_MIN);
    i32 row_h = ui_sc(z, WADDR_ROW_H_DP, WADDR_ROW_MIN_H);
    i32 fpx = ui_font_px(z, WADDR_FONT_DP);

    Rect pop_r = waddr_dropdown_rect(uf.c, bar, bar_r, z);
    if (pop_r.w <= 0 || pop_r.h <= 0) return;

    ui_surface_begin(uf.c, STR("addr_dropdown"), pop_r, UI_WF_NONE);
    draw_soft_shadow(uf.c, pop_r, WADDR_SHADOW_LAYS, WADDR_SHADOW_A);
    draw_rect_fill(uf.c, pop_r, use_st->panel_bg);
    draw_rect_outline(uf.c, pop_r, use_st->panel_border, 1);

    Rect rem = rect_pad(pop_r, pad);
    i32 n = i32_clamp(0, bar->sugg_count, WADDR_MAX_SUGG);
    for (i32 i = 0; i < n; ++i) {
        Rect row_r = rect_cut_top(&rem, row_h);
        if (row_r.h <= 0) break;
        const WAddrSuggestion *sg = &bar->suggs[i];
        Str lbl = sg->label[0] ? str_from_cstr(sg->label) : str_from_cstr(sg->value);
        Str bdg = sg->badge[0] ? str_from_cstr(sg->badge) : STR_EMPTY;
        UiBtnResult res = ui_list_row(&uf, row_r, lbl, bdg, fpx, i == bar->sel_idx, 1);
        if (res.hovered && bar->sel_idx != i) {
            bar->sel_idx = i;
            if (uf.needs_redraw) *uf.needs_redraw = 1;
        }
        if (res.clicked) {
            Str val = str_from_cstr(sg->value);
            if (out_submitted && out_cap > 0) cstr_copy(out_submitted, out_cap, val);
            textbox_set(&bar->box, val);
            bar->focused = 0;
            bar->dropdown_open = 0;
            bar->sel_idx = IDX_NONE;
            if (out_picked) *out_picked = 1;
            if (uf.needs_redraw) *uf.needs_redraw = 1;
            break;
        }
    }
    ui_surface_end(uf.c);
}
