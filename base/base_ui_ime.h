#pragma once

/*
 * Reusable Inline IME Preedit Renderer & Caret Spot Helper (Pure C11).
 * Zero libc/POSIX headers, zero app-domain dependencies. Included by base/base_ui.h.
 */

#include "base_draw.h"

enum {
    UI_IME_PAD_X        = 2,
    UI_IME_TARGET_ALPHA = 64,
    UI_IME_UNDERLINE_H  = 1,
    UI_IME_TARGET_UL_H  = 2,
    UI_IME_CARET_MIN_H  = 4,
};

typedef struct {
    Color bg;
    Color border;
    Color text;
    Color dim;
    Color accent;
    Color caret;
    i32   caret_w;
} UiImeStyle;

static inline Rect ui_draw_ime_preedit(SwCanvas *c, OS_FontStyle font, i32 font_px,
                                       i32 x, i32 y, i32 line_h, Rect clip_r,
                                       const OS_Input *inp, const UiImeStyle *st,
                                       i32 *out_w) {
    if (out_w) *out_w = 0;
    if (!c || !inp || !st || !inp->ime_active || inp->ime_len <= 0) {
        return rect_make(x, y, 0, line_h);
    }
    if (line_h <= 0 || clip_r.w <= 0 || clip_r.h <= 0) {
        return rect_make(x, y, 0, line_h);
    }

    isize pre_len = isize_clamp(0, inp->ime_len, (isize)OS_IME_TEXT_CAP);
    if (pre_len <= 0) return rect_make(x, y, 0, line_h);

    Str pre = str_make(inp->ime_preedit, pre_len);
    i32 pw = os_text_width(font, font_px, pre);
    i32 pad = UI_IME_PAD_X;
    i32 cw = i32_max(1, st->caret_w);
    i32 raw_w = pw + pad * 2 + cw;
    i32 total_w = i32_min(raw_w, clip_r.w);
    i32 max_x = i32_max(clip_r.x, clip_r.x + clip_r.w - total_w);
    i32 px_x = i32_clamp(clip_r.x, x, max_x);

    Rect box = rect_make(px_x, y, total_w, line_h);
    Rect vis_box = rect_intersect(box, clip_r);
    if (vis_box.w <= 0 || vis_box.h <= 0) {
        return rect_make(px_x, y, 0, line_h);
    }

    isize cur_b = isize_clamp(0, inp->ime_cursor, pre_len);
    isize t0_b = isize_clamp(0, inp->ime_target_start, pre_len);
    isize t1_b = isize_clamp(t0_b, inp->ime_target_end, pre_len);
    i32 cur_rel = os_text_width(font, font_px, str_slice(pre, 0, cur_b));
    i32 inner_w = i32_max(1, total_w - pad * 2);
    i32 scroll_x = (cur_rel + cw > inner_w) ? (cur_rel + cw - inner_w) : 0;
    i32 tx = px_x + pad - scroll_x;

    canvas_push_clip(c, vis_box);
    draw_rect_fill(c, box, st->bg);
    if (st->border.a > 0) draw_rect_outline(c, box, st->border, 1);

    b32 has_target = (t1_b > t0_b) ? 1 : 0;
    i32 tx0 = 0;
    i32 tx1 = 0;
    if (has_target) {
        tx0 = tx + os_text_width(font, font_px, str_slice(pre, 0, t0_b));
        tx1 = tx + os_text_width(font, font_px, str_slice(pre, 0, t1_b));
        if (tx1 > tx0) {
            Color tint = rgba(st->accent.r, st->accent.g, st->accent.b, UI_IME_TARGET_ALPHA);
            draw_rect_fill(c, rect_make(tx0, y + 1, tx1 - tx0, i32_max(1, line_h - 2)), tint);
        }
    }

    OS_FontMetrics fm = os_font_metrics(font, font_px);
    i32 ty = y + (line_h - fm.line_height) / 2;
    draw_text(c, font, font_px, tx, ty, pre, st->text);

    i32 ul_y = y + i32_max(0, line_h - UI_IME_UNDERLINE_H);
    draw_rect_fill(c, rect_make(tx, ul_y, i32_max(1, pw), UI_IME_UNDERLINE_H), st->dim);
    if (has_target && tx1 > tx0) {
        i32 tul_y = y + i32_max(0, line_h - UI_IME_TARGET_UL_H);
        draw_rect_fill(c, rect_make(tx0, tul_y, tx1 - tx0, UI_IME_TARGET_UL_H), st->accent);
    }

    i32 caret_x = i32_clamp(px_x + 1, tx + cur_rel, px_x + i32_max(1, total_w - cw));
    i32 caret_h = i32_max(UI_IME_CARET_MIN_H, line_h - 2);
    draw_rect_fill(c, rect_make(caret_x, y + 1, cw, caret_h), st->caret);
    canvas_pop_clip(c);

    if (out_w) *out_w = total_w;
    return box;
}

static inline void ui_textbox_draw_caret_or_ime(SwCanvas *c, const OS_Input *inp,
                                                Color bg, Color border, Color text,
                                                Color muted, Color accent,
                                                Rect r, Rect clip_r,
                                                i32 px, i32 caret_x, i32 caret_pad, i32 caret_w) {
    if (inp && inp->ime_active && inp->ime_len > 0) {
        UiImeStyle ist = { bg, border, text, muted, accent, text, caret_w };
        i32 spot_w = 0;
        Rect box = ui_draw_ime_preedit(c, OS_FONT_REGULAR, px, caret_x, r.y + 1,
                                       i32_max(UI_IME_CARET_MIN_H, r.h - 2), clip_r,
                                       inp, &ist, &spot_w);
        if (inp->focused) {
            os_window_set_ime_spot(box.x, r.y, i32_max(caret_w, spot_w), r.h);
        }
    } else {
        draw_rect_fill(c, rect_make(caret_x, r.y + caret_pad, caret_w,
                                    i32_max(UI_IME_CARET_MIN_H, r.h - caret_pad * 2)), text);
        if (inp && inp->focused) {
            os_window_set_ime_spot(caret_x, r.y, caret_w, r.h);
        }
    }
}
