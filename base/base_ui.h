#pragma once

/*
 * Reusable Immediate-Mode UI Primitives (Casey Muratori API Design, Pure C11).
 * Flat caller-owned POD state, zero hidden widget trees, zero app-domain dependencies.
 */

#include "base_draw.h"
#include "base_ui_ime.h"

/* ---- Scale Helpers ---- */

enum {
    UI_FONT_PX_MIN       = 8,
    UI_FONT_PX_MAX       = 44,
    UI_BTN_DISABLED_A    = 110,
    UI_TOGGLE_OFF_A      = 105,
    UI_TOGGLE_DIS_A      = 60,
    UI_BTN_PAD_X_MIN     = 3,
    UI_ICON_MIN_PX       = 8,
    UI_ICON_PAD_PX       = 4,
    UI_LINK_HIT_PAD      = 2,
    UI_PLACEHOLDER_A     = 135,
    UI_CARET_MIN_H       = 4,
    UI_CHECK_BOX_MIN     = 10,
    UI_CHECK_BOX_PAD     = 4,
    UI_CHECK_INS_MIN     = 2,
    UI_CHECK_GAP_MIN     = 4,
    UI_SLIDER_TRK_MIN    = 3,
    UI_SLIDER_KNOB_MIN   = 5,
    UI_SLIDER_KNOB_HMIN  = 8,
    UI_SCROLL_THUMB_MIN  = 16,
    UI_SCROLL_THUMB_HMIN = 8,
    UI_MENU_TEXT_PAD_MIN = 6,
    UI_BDR_TOP           = 1u << 0,
    UI_BDR_BOT           = 1u << 1,
    UI_BDR_LEFT          = 1u << 2,
    UI_BDR_RIGHT         = 1u << 3,
    UI_BDR_ALL           = UI_BDR_TOP | UI_BDR_BOT | UI_BDR_LEFT | UI_BDR_RIGHT,
};

static const f32 UI_SCROLL_SETTLE_PX  = 0.35f;
static const f32 UI_SCROLL_SETTLE_VEL = 12.0f;
static const f32 UI_SCROLL_GLIDE_PX   = 1.5f;
static const f32 UI_SCROLL_GLIDE_VEL  = 45.0f;
static const f32 UI_SCROLL_DT_MIN     = 0.001f;
static const f32 UI_SCROLL_DT_DEF     = 0.016667f;
static const f32 UI_SCROLL_DT_MAX     = 0.034f;
static const f32 UI_SCROLL_SPRING_W   = 15.5f;
static const f32 UI_SCROLL_EXP_C3     = 0.1666667f;
static const f32 UI_SCROLL_MAX_GLIDE  = 900.0f;
static const f32 UI_TB_FONT_PX        = 13.0f;
static const f32 UI_TB_PAD_X          = 6.0f;
static const f32 UI_TB_CLIP_X         = 4.0f;
static const f32 UI_TB_CARET_PAD      = 3.0f;
static const f32 UI_CARET_ROUND       = 0.25f;
static const f32 UI_CHECK_BOX_SZ      = 14.0f;
static const f32 UI_CHECK_PAD_X       = 4.0f;
static const f32 UI_CHECK_GAP         = 8.0f;
static const f32 UI_SLIDER_EPS        = 0.0001f;
static const f32 UI_SLIDER_TRK_HOT    = 6.0f;
static const f32 UI_SLIDER_TRK_H      = 4.0f;
static const f32 UI_SLIDER_KNOB_W     = 8.0f;
static const f32 UI_SLIDER_KNOB_H     = 12.0f;
static const f32 UI_SCROLL_THUMB_BASE = 26.0f;
static const f32 UI_SCROLL_INSET_BASE = 2.0f;
static const f32 UI_MENU_TEXT_PAD     = 10.0f;
static const f32 UI_ICON_RATIO        = 0.68f;
static const f32 UI_SEG_ICON_RATIO    = 0.56f;
static const f32 UI_ICON_ROUND        = 0.5f;

static inline i32 ui_sc(f32 scale, f32 base, i32 min_px) { return i32_max(min_px, (i32)(base * scale + 0.5f)); }
static inline i32 ui_font_px(f32 scale, f32 base_px) { return i32_clamp(UI_FONT_PX_MIN, (i32)(base_px * scale + 0.5f), UI_FONT_PX_MAX); }

/* ---- RectCut Immediate-Mode UI Layout (Zero-Allocation Rectangle Slicing) ---- */

static inline Rect rect_cut_left(Rect *r, i32 a) {
    i32 n = i32_clamp(0, a, i32_max(0, r->w));
    Rect out = rect_make(r->x, r->y, n, r->h);
    r->x += n;
    r->w -= n;
    return out;
}
static inline Rect rect_cut_right(Rect *r, i32 a) {
    i32 n = i32_clamp(0, a, i32_max(0, r->w));
    r->w -= n;
    return rect_make(r->x + r->w, r->y, n, r->h);
}
static inline Rect rect_cut_top(Rect *r, i32 a) {
    i32 n = i32_clamp(0, a, i32_max(0, r->h));
    Rect out = rect_make(r->x, r->y, r->w, n);
    r->y += n;
    r->h -= n;
    return out;
}
static inline Rect rect_cut_bottom(Rect *r, i32 a) {
    i32 n = i32_clamp(0, a, i32_max(0, r->h));
    r->h -= n;
    return rect_make(r->x, r->y + r->h, r->w, n);
}
static inline Rect rect_get_left(Rect r, i32 a) { return rect_make(r.x, r.y, i32_clamp(0, a, i32_max(0, r.w)), r.h); }
static inline Rect rect_get_right(Rect r, i32 a) {
    i32 n = i32_clamp(0, a, i32_max(0, r.w));
    return rect_make(r.x + r.w - n, r.y, n, r.h);
}
static inline Rect rect_get_top(Rect r, i32 a) { return rect_make(r.x, r.y, r.w, i32_clamp(0, a, i32_max(0, r.h))); }
static inline Rect rect_get_bottom(Rect r, i32 a) {
    i32 n = i32_clamp(0, a, i32_max(0, r.h));
    return rect_make(r.x, r.y + r.h - n, r.w, n);
}
static inline Rect rect_pad_xy(Rect r, i32 px, i32 py) { return rect_make(r.x + px, r.y + py, i32_max(0, r.w - px * 2), i32_max(0, r.h - py * 2)); }
static inline Rect rect_pad(Rect r, i32 p) { return rect_pad_xy(r, p, p); }
static inline Rect rect_center_x(Rect r, i32 w) {
    i32 nw = i32_min(i32_max(0, w), i32_max(0, r.w));
    return rect_make(r.x + (r.w - nw) / 2, r.y, nw, r.h);
}
static inline Rect rect_center_y(Rect r, i32 h) {
    i32 nh = i32_min(i32_max(0, h), i32_max(0, r.h));
    return rect_make(r.x, r.y + (r.h - nh) / 2, r.w, nh);
}

/* ---- Generic Widget Style & Per-Frame Context ---- */

typedef struct {
    Color text;
    Color muted;
    Color panel_bg;
    Color panel_border;
    Color hover_bg;
    Color active_bg;
    Color active_border;
    Color accent_bg;
    Color accent_fg;
    Color highlight;
    Color input_bg;
    Color input_border;
    Color scroll_track;
    Color scroll_thumb;
    Color scroll_thumb_hot;
} UiStyle;

typedef struct {
    SwCanvas       *c;
    const OS_Input *inp;
    const UiStyle  *style;
    f32             scale;
    f32             dt;
    b32             allow_input;
    OS_Cursor      *cursor;
    b32            *needs_redraw;
} UiFrame;

typedef struct {
    b32 clicked;
    b32 middle_clicked;
    b32 hovered;
} UiBtnResult;

typedef struct {
    i32 hovered_idx;
    i32 clicked_idx;
} UiMenuResult;

/* ---- Single-Line POD TextBox ---- */

enum {
    BASE_TEXTBOX_CAP  = 512,
    UI_TB_SEL_ALPHA   = 110,
    UI_TB_DBLCLK_DIST = 6,
    UI_TB_CLICK_WORD  = 2,
    UI_TB_CLICK_ALL   = 3,
};

static const f64 UI_TB_DBLCLK_SEC = 0.45;

typedef struct {
    char  buf[BASE_TEXTBOX_CAP];
    isize len;
    isize cursor;
    isize sel_anchor;
    isize anchor_lo;
    isize anchor_hi;
    b32   has_sel;
    b32   dragging;
    i32   scroll_x;
    i32   click_count;
    i32   last_click_x;
    i32   last_click_y;
    f64   last_click_t;
} TextBox;

static inline void textbox_clear_sel(TextBox *tb) {
    tb->has_sel = 0;
    tb->sel_anchor = 0;
}
static inline void textbox_select_all(TextBox *tb) {
    if (tb->len > 0) {
        tb->has_sel = 1;
        tb->sel_anchor = 0;
        tb->cursor = tb->len;
    } else {
        textbox_clear_sel(tb);
    }
}
static inline b32 textbox_sel_range(const TextBox *tb, isize *out_lo, isize *out_hi) {
    if (!tb->has_sel || tb->sel_anchor == tb->cursor) return 0;
    isize a = isize_clamp(0, tb->sel_anchor, tb->len);
    isize b = isize_clamp(0, tb->cursor, tb->len);
    if (a == b) return 0;
    if (out_lo) *out_lo = a < b ? a : b;
    if (out_hi) *out_hi = a < b ? b : a;
    return 1;
}

static inline void textbox_set(TextBox *tb, Str s) {
    isize n = isize_min(s.len, (isize)BASE_TEXTBOX_CAP - 1);
    if (n > 0) mem_copy(tb->buf, s.data, (usize)n);
    tb->buf[n] = 0;
    tb->len = n;
    tb->cursor = n;
    tb->sel_anchor = 0;
    tb->has_sel = 0;
    tb->dragging = 0;
    tb->scroll_x = 0;
}
static inline void textbox_clear(TextBox *tb) { textbox_set(tb, STR_EMPTY); }
static inline Str textbox_str(const TextBox *tb) { return str_make(tb->buf, tb->len); }

static inline b32 textbox_delete_range(TextBox *tb, isize lo, isize hi) {
    lo = isize_clamp(0, lo, tb->len);
    hi = isize_clamp(lo, hi, tb->len);
    if (hi <= lo) return 0;
    mem_move(tb->buf + lo, tb->buf + hi, (usize)(tb->len - hi));
    tb->len -= (hi - lo);
    tb->cursor = lo;
    tb->buf[tb->len] = 0;
    textbox_clear_sel(tb);
    return 1;
}
static inline b32 textbox_delete_sel(TextBox *tb) {
    isize lo = 0, hi = 0;
    return textbox_sel_range(tb, &lo, &hi) ? textbox_delete_range(tb, lo, hi) : 0;
}
static inline b32 textbox_is_word_byte(u8 c) { return ascii_is_alnum(c) || c == '_' || c > ASCII_DEL; }

static inline isize textbox_step_left(const TextBox *tb, isize pos) {
    if (pos <= 0) return 0;
    pos--;
    while (pos > 0 && ((u8)tb->buf[pos] & UTF8_CONT_MASK) == UTF8_CONT_TAG) pos--;
    return pos;
}
static inline isize textbox_step_right(const TextBox *tb, isize pos) {
    if (pos >= tb->len) return tb->len;
    pos++;
    while (pos < tb->len && ((u8)tb->buf[pos] & UTF8_CONT_MASK) == UTF8_CONT_TAG) pos++;
    return pos;
}
static inline isize textbox_word_left(const TextBox *tb, isize pos) {
    while (pos > 0 && !textbox_is_word_byte((u8)tb->buf[pos - 1])) pos = textbox_step_left(tb, pos);
    while (pos > 0 && textbox_is_word_byte((u8)tb->buf[pos - 1])) pos = textbox_step_left(tb, pos);
    return pos;
}
static inline isize textbox_word_right(const TextBox *tb, isize pos) {
    while (pos < tb->len && !textbox_is_word_byte((u8)tb->buf[pos])) pos = textbox_step_right(tb, pos);
    while (pos < tb->len && textbox_is_word_byte((u8)tb->buf[pos])) pos = textbox_step_right(tb, pos);
    return pos;
}

static inline b32 textbox_insert(TextBox *tb, const u8 *bytes, isize len) {
    b32 changed = textbox_delete_sel(tb);
    isize avail = (isize)BASE_TEXTBOX_CAP - 1 - tb->len;
    if (avail <= 0 || !bytes || len <= 0) return changed;
    isize clean_len = 0;
    for (isize i = 0; i < len && clean_len < avail; ++i) {
        if (bytes[i] != '\r' && bytes[i] != '\n') clean_len++;
    }
    if (clean_len <= 0) return changed;
    mem_move(tb->buf + tb->cursor + clean_len, tb->buf + tb->cursor, (usize)(tb->len - tb->cursor));
    isize w = 0;
    for (isize i = 0; i < len && w < clean_len; ++i) {
        if (bytes[i] != '\r' && bytes[i] != '\n') tb->buf[tb->cursor + w++] = (char)bytes[i];
    }
    tb->len += clean_len;
    tb->cursor += clean_len;
    tb->buf[tb->len] = 0;
    return 1;
}

static inline void textbox_move_cursor(TextBox *tb, isize target, b32 extend_sel) {
    if (extend_sel) {
        if (!tb->has_sel) {
            tb->has_sel = 1;
            tb->sel_anchor = tb->cursor;
        }
    } else {
        textbox_clear_sel(tb);
    }
    tb->cursor = isize_clamp(0, target, tb->len);
    if (tb->has_sel && tb->sel_anchor == tb->cursor) textbox_clear_sel(tb);
}

static inline b32 textbox_handle_input(TextBox *tb, const OS_Input *inp, Arena *scratch, b32 *out_submit) {
    b32 changed = 0;
    if (out_submit) *out_submit = 0;
    if (inp->text_len > 0) changed |= textbox_insert(tb, inp->text_utf8, inp->text_len);
    if (inp->ime_active) return changed;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl  = (m & OS_MOD_CTRL) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        isize lo = 0, hi = 0;
        if (k == OS_KEY_RETURN) {
            if (out_submit) *out_submit = 1;
        } else if (k == OS_KEY_BACKSPACE) {
            if (textbox_delete_sel(tb)) changed = 1;
            else if (tb->cursor > 0) {
                isize dst = ctrl ? textbox_word_left(tb, tb->cursor) : textbox_step_left(tb, tb->cursor);
                changed |= textbox_delete_range(tb, dst, tb->cursor);
            }
        } else if (k == OS_KEY_DELETE) {
            if (textbox_delete_sel(tb)) changed = 1;
            else if (tb->cursor < tb->len) {
                isize dst = ctrl ? textbox_word_right(tb, tb->cursor) : textbox_step_right(tb, tb->cursor);
                changed |= textbox_delete_range(tb, tb->cursor, dst);
            }
        } else if (k == OS_KEY_LEFT) {
            isize dst = (!shift && !ctrl && textbox_sel_range(tb, &lo, &hi))
                ? lo : (ctrl ? textbox_word_left(tb, tb->cursor) : textbox_step_left(tb, tb->cursor));
            textbox_move_cursor(tb, dst, shift);
        } else if (k == OS_KEY_RIGHT) {
            isize dst = (!shift && !ctrl && textbox_sel_range(tb, &lo, &hi))
                ? hi : (ctrl ? textbox_word_right(tb, tb->cursor) : textbox_step_right(tb, tb->cursor));
            textbox_move_cursor(tb, dst, shift);
        } else if (k == OS_KEY_HOME) {
            textbox_move_cursor(tb, 0, shift);
        } else if (k == OS_KEY_END) {
            textbox_move_cursor(tb, tb->len, shift);
        } else if (ctrl && k == OS_KEY_A) {
            textbox_select_all(tb);
        } else if (ctrl && k == OS_KEY_V) {
            Str clip = os_clipboard_get(scratch);
            if (clip.len > 0) changed |= textbox_insert(tb, clip.data, clip.len);
        } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X)) {
            b32 has_s = textbox_sel_range(tb, &lo, &hi);
            os_clipboard_set(has_s ? str_make(tb->buf + lo, hi - lo) : textbox_str(tb));
            if (k == OS_KEY_X) {
                if (has_s) changed |= textbox_delete_range(tb, lo, hi);
                else {
                    textbox_clear(tb);
                    changed = 1;
                }
            }
        }
    }
    return changed;
}

/* ---- Smooth Sub-Pixel Scroll Physics (Critically damped 2nd-order spring, 0% idle CPU when settled) ---- */

typedef struct {
    f32 cur_y;
    f32 target_y;
    f32 vel_y;
    b32 dragging_bar;
    i32 drag_grab_y;
} ScrollState;

static inline b32 smooth_scroll_is_gliding(const ScrollState *sc) {
    return (sc && (f32_abs(sc->target_y - sc->cur_y) > UI_SCROLL_GLIDE_PX ||
                   f32_abs(sc->vel_y) > UI_SCROLL_GLIDE_VEL)) ? 1 : 0;
}

static inline f32 smooth_scroll_spring_delta(f32 *io_rem, f32 *io_vel, f32 dt) {
    f32 x0 = -(*io_rem);
    f32 step_dt = f32_clamp(UI_SCROLL_DT_MIN, dt > 0.0f ? dt : UI_SCROLL_DT_DEF, UI_SCROLL_DT_MAX);
    f32 wt = UI_SCROLL_SPRING_W * step_dt;
    f32 decay = 1.0f / (1.0f + wt + UI_ICON_ROUND * wt * wt + UI_SCROLL_EXP_C3 * wt * wt * wt);
    f32 b = *io_vel + UI_SCROLL_SPRING_W * x0;
    f32 next_x = (x0 + b * step_dt) * decay;
    f32 next_v = (*io_vel - UI_SCROLL_SPRING_W * b * step_dt) * decay;
    *io_rem = -next_x;
    *io_vel = next_v;
    return next_x - x0;
}

static inline b32 smooth_scroll_step(ScrollState *sc, f32 max_y, f32 dt, b32 smooth) {
    f32 lim = f32_max(0.0f, max_y);
    sc->target_y = f32_clamp(0.0f, sc->target_y, lim);
    sc->cur_y    = f32_clamp(0.0f, sc->cur_y, lim);
    f32 rem = sc->target_y - sc->cur_y;
    if (!smooth || (f32_abs(rem) < UI_SCROLL_SETTLE_PX && f32_abs(sc->vel_y) < UI_SCROLL_SETTLE_VEL)) {
        sc->cur_y = sc->target_y;
        sc->vel_y = 0.0f;
        return 0;
    }
    f32 next_v = sc->vel_y;
    (void)smooth_scroll_spring_delta(&rem, &next_v, dt);
    f32 next_y = f32_clamp(0.0f, sc->target_y - rem, lim);
    if ((next_y <= 0.0f && next_v < 0.0f) || (next_y >= lim && next_v > 0.0f)) next_v = 0.0f;
    if ((next_y == sc->cur_y || f32_abs(sc->target_y - next_y) < UI_SCROLL_SETTLE_PX) &&
        f32_abs(next_v) < UI_SCROLL_SETTLE_VEL) {
        sc->cur_y = sc->target_y;
        sc->vel_y = 0.0f;
        return 0;
    }
    sc->cur_y = next_y;
    sc->vel_y = next_v;
    return 1;
}

static inline void smooth_scroll_jump(ScrollState *sc, f32 dest_y, f32 max_y, b32 smooth) {
    f32 dst = f32_clamp(0.0f, dest_y, f32_max(0.0f, max_y));
    sc->target_y = dst;
    if (!smooth) {
        sc->cur_y = dst;
        sc->vel_y = 0.0f;
        return;
    }
    f32 diff = dst - sc->cur_y;
    if (diff > UI_SCROLL_MAX_GLIDE || diff < -UI_SCROLL_MAX_GLIDE) {
        sc->cur_y = dst + ((diff > 0.0f) ? -UI_SCROLL_MAX_GLIDE : UI_SCROLL_MAX_GLIDE);
        sc->vel_y = 0.0f;
    }
}

/* ---- Immediate-Mode Widgets ---- */

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
#define UI_SRC_PARAMS , const char *ui_f_, i32 ui_l_
#define UI_SRC_ARGS   , ui_f_, ui_l_
#define UI_KIT_BEGIN(c, wt, k, lbl, r, fl) \
    UI_VERIFY_SCOPE_BEGIN((c), (wt), (k), (lbl), (r), (fl), __FILE__, ui_f_, ui_l_)
#define UI_KIT_END(c) UI_VERIFY_SCOPE_END(c)
#else
#define UI_SRC_PARAMS
#define UI_SRC_ARGS
#define UI_KIT_BEGIN(c, wt, k, lbl, r, fl) ((void)0)
#define UI_KIT_END(c) ((void)0)
#endif

static inline void ui_surface_begin_impl(SwCanvas *c, Str name, Rect r, UiWidgetFlags flags UI_SRC_PARAMS) {
    (void)c;
    (void)name;
    (void)r;
    (void)flags;
    UI_KIT_BEGIN(c, UI_WT_SURFACE, UI_WK_SURFACE, name, r, flags);
}
static inline void ui_surface_end(SwCanvas *c) {
    (void)c;
    UI_KIT_END(c);
}

static inline UiBtnResult ui_hit_btn(const UiFrame *ui, Rect r, b32 enabled, b32 allow_click) {
    UiBtnResult res = {0};
    b32 hot = ui->allow_input && enabled && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    res.hovered = hot;
    if (hot) {
        if (ui->cursor) *ui->cursor = OS_CURSOR_HAND;
        if (allow_click && ui->inp->btn_pressed[OS_MBTN_LEFT]) res.clicked = 1;
        if (allow_click && ui->inp->btn_pressed[OS_MBTN_MIDDLE]) res.middle_clicked = 1;
    }
    return res;
}

static inline UiBtnResult ui_button_core(const UiFrame *ui, Rect r, Str label, i32 font_px,
                                         b32 enabled, b32 active, b32 accent, b32 flat, u32 bdr_mask) {
    const UiStyle *st = ui->style;
    UiBtnResult res = ui_hit_btn(ui, r, enabled, 1);
    b32 hot = res.hovered;
    b32 pressed = (hot && ui->inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    Color fill = rgba(0, 0, 0, 0);
    Color border = rgba(0, 0, 0, 0);
    Color fg = st->text;
    if (flat) {
        fill = (pressed || active) ? st->active_bg : (hot ? st->hover_bg : rgba(0, 0, 0, 0));
    } else if (accent) {
        fill = (pressed || active || hot) ? st->accent_bg : st->panel_bg;
        border = pressed ? st->active_border : st->panel_border;
        fg = (pressed || active || hot) ? st->accent_fg : st->text;
    } else {
        fill = (pressed || active) ? st->active_bg : (hot ? st->hover_bg : st->panel_bg);
        border = (pressed && bdr_mask == UI_BDR_ALL) ? st->active_border : st->panel_border;
    }
    if (!enabled) fg.a = UI_BTN_DISABLED_A;
    if (fill.a > 0) draw_rect_fill(ui->c, r, fill);
    if (border.a > 0 && bdr_mask != 0u) {
        if (bdr_mask == UI_BDR_ALL) {
            draw_rect_outline(ui->c, r, border, 1);
        } else {
            if (bdr_mask & UI_BDR_TOP) draw_rect_fill(ui->c, rect_make(r.x, r.y, r.w, 1), border);
            if (bdr_mask & UI_BDR_BOT) draw_rect_fill(ui->c, rect_make(r.x, r.y + r.h - 1, r.w, 1), border);
            if (bdr_mask & UI_BDR_LEFT) draw_rect_fill(ui->c, rect_make(r.x, r.y, 1, r.h), border);
            if (bdr_mask & UI_BDR_RIGHT) draw_rect_fill(ui->c, rect_make(r.x + r.w - 1, r.y, 1, r.h), border);
        }
    }
    if (label.len > 0) {
        OS_FontStyle fst = active ? OS_FONT_BOLD : OS_FONT_REGULAR;
        OS_FontMetrics fm = os_font_metrics(fst, font_px);
        i32 tw = os_text_width(fst, font_px, label);
        i32 tx = r.x + i32_max(UI_BTN_PAD_X_MIN, (r.w - tw) / 2);
        i32 ty = r.y + (r.h - fm.line_height) / 2;
        canvas_push_clip(ui->c, r);
        draw_text(ui->c, fst, font_px, tx, ty, label, fg);
        canvas_pop_clip(ui->c);
    }
    return res;
}
static inline UiBtnResult ui_button_impl(const UiFrame *ui, Rect r, Str label, i32 font_px,
                                         b32 enabled, b32 active, b32 accent, b32 flat UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_BUTTON, UI_WK_INTERACTIVE, label, r, enabled ? UI_WF_ENABLED : UI_WF_NONE);
    UiBtnResult res = ui_button_core(ui, r, label, font_px, enabled, active, accent, flat, UI_BDR_ALL);
    UI_KIT_END(ui->c);
    return res;
}

static inline void ui_draw_icon_centered(SwCanvas *c, Rect r, DrawIconId icon, Color fg, f32 ratio) {
    i32 min_d = i32_min(r.w, r.h);
    i32 max_isz = i32_max(UI_ICON_MIN_PX, min_d - UI_ICON_PAD_PX);
    i32 isz = i32_clamp(UI_ICON_MIN_PX, (i32)((f32)min_d * ratio + UI_ICON_ROUND), max_isz);
    Rect ir = rect_make(r.x + (r.w - isz) / 2, r.y + (r.h - isz) / 2, isz, isz);
    canvas_push_clip(c, r);
    draw_icon_aa(c, ir, icon, fg);
    canvas_pop_clip(c);
}

static inline UiBtnResult ui_icon_button_impl(const UiFrame *ui, Rect r, DrawIconId icon,
                                              b32 enabled, b32 active, b32 accent, b32 flat UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_ICON_BUTTON, UI_WK_INTERACTIVE, draw_icon_label(icon), r, enabled ? UI_WF_ENABLED : UI_WF_NONE);
    UiBtnResult res = ui_button_core(ui, r, STR_EMPTY, UI_FONT_PX_MIN, enabled, active, accent, flat, UI_BDR_ALL);
    const UiStyle *st = ui->style;
    Color fg = (accent && (active || res.hovered)) ? st->accent_fg : st->text;
    if (!enabled) fg.a = UI_BTN_DISABLED_A;
    ui_draw_icon_centered(ui->c, r, icon, fg, UI_ICON_RATIO);
    UI_KIT_END(ui->c);
    return res;
}

static inline UiBtnResult ui_icon_toggle_button_impl(const UiFrame *ui, Rect r, DrawIconId icon,
                                                     b32 enabled, b32 on UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_TOGGLE_BUTTON, UI_WK_INTERACTIVE, draw_icon_label(icon), r, enabled ? UI_WF_ENABLED : UI_WF_NONE);
    UiBtnResult res = ui_button_core(ui, r, STR_EMPTY, UI_FONT_PX_MIN, enabled, 0, 0, 0, UI_BDR_ALL);
    const UiStyle *st = ui->style;
    Color fg = on ? st->text : st->muted;
    if (!enabled) fg.a = UI_TOGGLE_DIS_A;
    else if (!on) fg.a = UI_TOGGLE_OFF_A;
    ui_draw_icon_centered(ui->c, r, icon, fg, UI_ICON_RATIO);
    UI_KIT_END(ui->c);
    return res;
}

static inline UiBtnResult ui_icon_seg_button_impl(const UiFrame *ui, Rect r, DrawIconId icon,
                                                  b32 enabled, b32 active, b32 draw_left_sep, b32 draw_right_sep UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_SEG_BUTTON, UI_WK_INTERACTIVE, draw_icon_label(icon), r, enabled ? UI_WF_ENABLED : UI_WF_NONE);
    u32 bdr = UI_BDR_TOP | UI_BDR_BOT | (draw_left_sep ? UI_BDR_LEFT : 0u) | (draw_right_sep ? UI_BDR_RIGHT : 0u);
    UiBtnResult res = ui_button_core(ui, r, STR_EMPTY, UI_FONT_PX_MIN, enabled, active, 0, 0, bdr);
    Color fg = ui->style->text;
    if (!enabled) fg.a = UI_BTN_DISABLED_A;
    ui_draw_icon_centered(ui->c, r, icon, fg, UI_SEG_ICON_RATIO);
    UI_KIT_END(ui->c);
    return res;
}

static inline b32 ui_link_text_impl(const UiFrame *ui, i32 x, i32 y, i32 font_px, Str label,
                                    Color normal_col, Color hot_col, b32 underline_always, i32 *out_w UI_SRC_PARAMS) {
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, font_px);
    i32 tw = os_text_width(OS_FONT_REGULAR, font_px, label);
    if (out_w) *out_w = tw;
    Rect hit = rect_make(x, y, tw, fm.line_height + UI_LINK_HIT_PAD);
    UI_KIT_BEGIN(ui->c, UI_WT_LINK, UI_WK_INTERACTIVE, label, hit, UI_WF_ENABLED);
    b32 hot = ui->allow_input && rect_contains(hit, ui->inp->mouse_x, ui->inp->mouse_y);
    if (hot && ui->cursor) *ui->cursor = OS_CURSOR_HAND;
    Color col = hot ? hot_col : normal_col;
    TextDeco deco = (underline_always || hot) ? DECO_UNDERLINE : DECO_NONE;
    draw_text_deco(ui->c, OS_FONT_REGULAR, font_px, x, y, label, col, deco);
    UI_KIT_END(ui->c);
    return hot && ui->inp->btn_pressed[OS_MBTN_LEFT];
}

static inline i32 ui_font_tab_w_26_6(const OS_FontPage *pg, OS_FontStyle style, i32 fpx) {
    i32 sp = (pg && pg->ascii_adv_26_6[0] > 0)
        ? (i32)pg->ascii_adv_26_6[0]
        : (i32_max(TAB_SPACE_COUNT, os_font_glyph_subpx(style, fpx, ' ', 0).advance) << OS_FONT_ADV_SHIFT);
    return i32_max(TAB_SPACE_COUNT << OS_FONT_ADV_SHIFT, sp) * TAB_SPACE_COUNT;
}

static inline i32 ui_advance_cp_26_6(const OS_FontPage *pg, OS_FontStyle style, i32 fpx,
                                     u32 prev_cp, u32 cp, i32 tab_w_26_6) {
    if (cp == '\n' || cp == '\r') return 0;
    if (cp == '\t') return tab_w_26_6;
    if (cp < ASCII_SPACE || cp == ASCII_DEL) return 0;
    i32 kern = 0;
    if (prev_cp != 0u) {
        if (pg && prev_cp >= ASCII_SPACE && prev_cp < ASCII_DEL && cp >= ASCII_SPACE && cp < ASCII_DEL) {
            kern = (i32)pg->ascii_kern_26_6[prev_cp - ASCII_SPACE][cp - ASCII_SPACE];
        } else {
            kern = os_font_kerning_26_6(style, fpx, prev_cp, cp);
        }
    }
    if (pg && cp >= ASCII_SPACE && cp < ASCII_DEL) return kern + (i32)pg->ascii_adv_26_6[cp - ASCII_SPACE];
    OS_Glyph g = os_font_glyph_subpx(style, fpx, cp, 0);
    return kern + ((g.adv_26_6 > 0) ? g.adv_26_6 : (g.advance << OS_FONT_ADV_SHIFT));
}

static inline isize textbox_pos_from_x_style(Str text, i32 local_x, OS_FontStyle style, i32 fpx) {
    if (local_x <= 0 || !text.data || text.len <= 0) return 0;
    const OS_FontPage *pg = os_font_page(style, fpx);
    i32 tab_w = ui_font_tab_w_26_6(pg, style, fpx);
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    i32 w_26_6 = 0;
    i32 prev_w = 0;
    u32 prev_cp = 0;
    while (p < end) {
        isize pos = (isize)(p - text.data);
        u32 cp = utf8_next(&p, end);
        w_26_6 += ui_advance_cp_26_6(pg, style, fpx, prev_cp, cp, tab_w);
        prev_cp = (cp == '\n' || cp == '\r' || cp == '\t') ? 0u : cp;
        i32 cur_w = (w_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        if (local_x < (prev_w + cur_w) / 2) return pos;
        prev_w = cur_w;
    }
    return text.len;
}

static inline isize textbox_pos_from_x(const TextBox *tb, i32 px, i32 rel_x) { return textbox_pos_from_x_style(textbox_str(tb), rel_x, OS_FONT_REGULAR, px); }

static inline Str ui_ellipsize_text(Str text, OS_FontStyle style, i32 fpx, i32 max_w, char *buf, isize cap) {
    if (!text.data || text.len <= 0 || max_w <= 0) return STR_EMPTY;
    const OS_FontPage *pg = os_font_page(style, fpx);
    i32 tab_w = ui_font_tab_w_26_6(pg, style, fpx);
    Str ell = STR("\xE2\x80\xA6");
    i32 ell_w = os_text_width(style, fpx, ell);
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    i32 w_26_6 = 0;
    u32 prev_cp = 0;
    isize best = 0;
    b32 fits = 1;
    while (p < end) {
        u32 cp = utf8_next(&p, end);
        w_26_6 += ui_advance_cp_26_6(pg, style, fpx, prev_cp, cp, tab_w);
        prev_cp = (cp == '\n' || cp == '\r' || cp == '\t') ? 0u : cp;
        i32 cur_w = (w_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        if (cur_w > max_w) {
            fits = 0;
            break;
        }
        if (cur_w + ell_w <= max_w) best = (isize)(p - text.data);
    }
    if (fits) return text;
    if (ell_w > max_w || !buf || cap <= ell.len) return STR_EMPTY;
    isize max_pfx = cap - 1 - ell.len;
    if (best > max_pfx) {
        best = max_pfx;
        while (best > 0 && (text.data[best] & UTF8_CONT_MASK) == UTF8_CONT_TAG) best--;
    }
    if (best > 0) mem_copy(buf, text.data, (usize)best);
    mem_copy(buf + best, ell.data, (usize)ell.len);
    isize out_len = best + ell.len;
    buf[out_len] = 0;
    return str_make(buf, out_len);
}

static inline b32 ui_textbox_impl(const UiFrame *ui, Rect r, TextBox *tb, Str placeholder, b32 focused UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_TEXTBOX, UI_WK_INTERACTIVE, placeholder, r, UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP | (focused ? UI_WF_FOCUSED : 0));
    const UiStyle *st = ui->style;
    f32 z = ui->scale;
    b32 clicked = 0;
    i32 px = ui_font_px(z, UI_TB_FONT_PX);
    i32 pad_x = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
    i32 clip_x = ui_sc(z, UI_TB_CLIP_X, UI_CHECK_INS_MIN);
    i32 caret_pad = ui_sc(z, UI_TB_CARET_PAD, UI_CHECK_INS_MIN);
    i32 caret_w = i32_max(1, (i32)(z + UI_CARET_ROUND));
    i32 inner_w = i32_max(1, r.w - pad_x * 2);

    b32 hot = ui->allow_input && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    if (hot) {
        if (ui->cursor) *ui->cursor = OS_CURSOR_IBEAM;
        if (ui->inp->btn_pressed[OS_MBTN_LEFT]) {
            if (ui->inp->ime_active) os_window_ime_commit();
            clicked = 1;
            isize hit_pos = textbox_pos_from_x(tb, px, ui->inp->mouse_x - (r.x + pad_x) + tb->scroll_x);
            f64 now_t = os_now_sec();
            b32 same_spot = (i32_abs(ui->inp->mouse_x - tb->last_click_x) <= UI_TB_DBLCLK_DIST &&
                             i32_abs(ui->inp->mouse_y - tb->last_click_y) <= UI_TB_DBLCLK_DIST);
            if (focused && tb->click_count > 0 && same_spot &&
                (now_t - tb->last_click_t) >= 0.0 && (now_t - tb->last_click_t) <= UI_TB_DBLCLK_SEC) {
                tb->click_count = (tb->click_count >= UI_TB_CLICK_ALL) ? 1 : (tb->click_count + 1);
            } else {
                tb->click_count = 1;
            }
            tb->last_click_t = now_t;
            tb->last_click_x = ui->inp->mouse_x;
            tb->last_click_y = ui->inp->mouse_y;

            if (tb->click_count == UI_TB_CLICK_WORD) {
                isize w0 = 0, w1 = 0;
                str_expand_word_at(textbox_str(tb), hit_pos, &w0, &w1);
                tb->anchor_lo = w0;
                tb->anchor_hi = w1;
                tb->sel_anchor = w0;
                tb->cursor = w1;
                tb->has_sel = (w1 > w0);
            } else if (tb->click_count >= UI_TB_CLICK_ALL) {
                tb->anchor_lo = 0;
                tb->anchor_hi = tb->len;
                textbox_select_all(tb);
            } else {
                tb->anchor_lo = hit_pos;
                tb->anchor_hi = hit_pos;
                tb->cursor = hit_pos;
                tb->sel_anchor = hit_pos;
                tb->has_sel = 0;
            }
            tb->dragging = focused ? 1 : 0;
        }
    }
    if (!focused || !ui->inp->btn_down[OS_MBTN_LEFT]) {
        tb->dragging = 0;
    } else if (tb->dragging) {
        isize drag_pos = textbox_pos_from_x(tb, px, ui->inp->mouse_x - (r.x + pad_x) + tb->scroll_x);
        isize new_anc = tb->sel_anchor;
        isize new_cur = drag_pos;
        if (tb->click_count == UI_TB_CLICK_WORD) {
            isize w0 = 0, w1 = 0;
            str_expand_word_at(textbox_str(tb), drag_pos, &w0, &w1);
            if (w0 < tb->anchor_lo) {
                new_anc = tb->anchor_hi;
                new_cur = w0;
            } else if (w1 > tb->anchor_hi) {
                new_anc = tb->anchor_lo;
                new_cur = w1;
            } else {
                new_anc = tb->anchor_lo;
                new_cur = tb->anchor_hi;
            }
        } else if (tb->click_count >= UI_TB_CLICK_ALL) {
            new_anc = 0;
            new_cur = tb->len;
        }
        if (new_cur != tb->cursor || new_anc != tb->sel_anchor) {
            tb->sel_anchor = new_anc;
            tb->cursor = new_cur;
            tb->has_sel = (tb->cursor != tb->sel_anchor);
            if (ui->needs_redraw) *ui->needs_redraw = 1;
        }
    }

    i32 caret_rel = os_text_width(OS_FONT_REGULAR, px, str_make(tb->buf, tb->cursor));
    i32 full_w = os_text_width(OS_FONT_REGULAR, px, textbox_str(tb));
    if (focused) {
        if (caret_rel - tb->scroll_x > inner_w - caret_w) {
            tb->scroll_x = caret_rel - (inner_w - caret_w);
        } else if (caret_rel - tb->scroll_x < 0) {
            tb->scroll_x = caret_rel;
        }
    }
    i32 max_scroll = i32_max(0, full_w - inner_w + caret_w);
    tb->scroll_x = i32_clamp(0, tb->scroll_x, max_scroll);

    draw_rect_fill(ui->c, r, st->input_bg);
    draw_rect_outline(ui->c, r, focused ? st->active_border : st->input_border, 1);

    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, px);
    i32 ty = r.y + (r.h - fm.line_height) / 2;
    i32 tx = r.x + pad_x - tb->scroll_x;
    Rect inner_clip = rect_make(r.x + clip_x, r.y + 1, i32_max(0, r.w - clip_x * 2), i32_max(0, r.h - 2));
    canvas_push_clip(ui->c, inner_clip);
    if (tb->len > 0) {
        isize lo = 0, hi = 0;
        if (focused && textbox_sel_range(tb, &lo, &hi)) {
            i32 sx0 = tx + os_text_width(OS_FONT_REGULAR, px, str_make(tb->buf, lo));
            i32 sx1 = tx + os_text_width(OS_FONT_REGULAR, px, str_make(tb->buf, hi));
            Color sel_col = st->accent_bg;
            sel_col.a = UI_TB_SEL_ALPHA;
            draw_rect_fill(ui->c, rect_make(sx0, r.y + caret_pad, i32_max(1, sx1 - sx0), i32_max(UI_CARET_MIN_H, r.h - caret_pad * 2)), sel_col);
        }
        draw_text(ui->c, OS_FONT_REGULAR, px, tx, ty, textbox_str(tb), st->text);
    } else if (!(focused && ui->inp->ime_active && ui->inp->ime_len > 0)) {
        Color ph = st->muted;
        ph.a = UI_PLACEHOLDER_A;
        draw_text(ui->c, OS_FONT_REGULAR, px, r.x + pad_x, ty, placeholder, ph);
    }
    if (focused) {
        i32 cx = (tb->len > 0) ? (tx + caret_rel) : (r.x + pad_x);
        ui_textbox_draw_caret_or_ime(ui->c, ui->inp, st->input_bg, st->input_border, st->text,
                                     st->muted, st->accent_bg, r, inner_clip, px, cx, caret_pad, caret_w);
    }
    canvas_pop_clip(ui->c);
    UI_KIT_END(ui->c);
    return clicked;
}

static inline b32 ui_checkbox_impl(const UiFrame *ui, Rect r, Str label, i32 font_px, b32 checked UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_CHECKBOX, UI_WK_INTERACTIVE, label, r, UI_WF_ENABLED);
    const UiStyle *st = ui->style;
    f32 z = ui->scale;
    b32 hot = ui->allow_input && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    b32 pressed = (hot && ui->inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    if (hot) {
        if (ui->cursor) *ui->cursor = OS_CURSOR_HAND;
        draw_rect_fill(ui->c, r, pressed ? st->active_bg : st->hover_bg);
    }
    i32 box_sz = i32_clamp(UI_CHECK_BOX_MIN, ui_sc(z, UI_CHECK_BOX_SZ, UI_CHECK_BOX_MIN), i32_max(UI_CHECK_BOX_MIN, r.h - UI_CHECK_BOX_PAD));
    Rect rem = r;
    (void)rect_cut_left(&rem, ui_sc(z, UI_CHECK_PAD_X, UI_CHECK_INS_MIN));
    Rect box = rect_center_y(rect_cut_left(&rem, box_sz), box_sz);
    Color box_bg = checked ? st->accent_bg : (pressed ? st->active_bg : (hot ? st->hover_bg : st->input_bg));
    draw_rect_fill(ui->c, box, box_bg);
    draw_rect_outline(ui->c, box, (hot || checked) ? st->active_border : st->input_border, 1);
    if (checked) draw_icon_aa(ui->c, rect_pad(box, 1), DRAW_ICON_CHECK, st->accent_fg);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, font_px);
    (void)rect_cut_left(&rem, ui_sc(z, UI_CHECK_GAP, UI_CHECK_GAP_MIN));
    i32 ty = rem.y + (rem.h - fm.line_height) / 2;
    draw_text(ui->c, OS_FONT_REGULAR, font_px, rem.x, ty, label, st->text);
    UI_KIT_END(ui->c);
    return hot && ui->inp->btn_pressed[OS_MBTN_LEFT];
}

static inline b32 ui_slider_impl(const UiFrame *ui, Rect r, f32 value, f32 min_v, f32 max_v,
                                 b32 *dragging, f32 *out_new_val UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_SLIDER, UI_WK_INTERACTIVE, STR_EMPTY, r, UI_WF_ENABLED);
    const UiStyle *st = ui->style;
    f32 z = ui->scale;
    f32 span = f32_max(UI_SLIDER_EPS, max_v - min_v);
    f32 norm = f32_clamp(0.0f, (value - min_v) / span, 1.0f);
    b32 hot = ui->allow_input && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    if (hot && ui->cursor) *ui->cursor = OS_CURSOR_HAND;

    b32 changed = 0;
    if (hot && ui->inp->btn_pressed[OS_MBTN_LEFT] && dragging) *dragging = 1;
    if (dragging && *dragging && !ui->inp->btn_down[OS_MBTN_LEFT]) *dragging = 0;
    if ((hot && ui->inp->btn_pressed[OS_MBTN_LEFT]) || (dragging && *dragging)) {
        f32 f = f32_clamp(0.0f, (f32)(ui->inp->mouse_x - r.x) / (f32)i32_max(1, r.w), 1.0f);
        norm = f;
        if (out_new_val) *out_new_val = min_v + f * span;
        changed = 1;
    }

    i32 trk_h = ui_sc(z, (hot || (dragging && *dragging)) ? UI_SLIDER_TRK_HOT : UI_SLIDER_TRK_H, UI_SLIDER_TRK_MIN);
    i32 trk_y = r.y + (r.h - trk_h) / 2;
    draw_rect_fill(ui->c, rect_make(r.x, trk_y, r.w, trk_h), st->input_bg);
    i32 fill_w = (i32)(norm * (f32)r.w + 0.5f);
    if (fill_w > 0) draw_rect_fill(ui->c, rect_make(r.x, trk_y, fill_w, trk_h), st->highlight);

    i32 knob_w = ui_sc(z, UI_SLIDER_KNOB_W, UI_SLIDER_KNOB_MIN);
    i32 knob_h = i32_min(r.h, ui_sc(z, UI_SLIDER_KNOB_H, UI_SLIDER_KNOB_HMIN));
    i32 knob_x = i32_clamp(r.x, r.x + fill_w - knob_w / 2, r.x + r.w - knob_w);
    draw_rect_fill(ui->c, rect_make(knob_x, r.y + (r.h - knob_h) / 2, knob_w, knob_h), st->text);
    UI_KIT_END(ui->c);
    return changed;
}

static inline void ui_scrollbar_impl(const UiFrame *ui, Rect bar, f32 content_h, f32 view_h,
                                     ScrollState *sc, b32 run_input UI_SRC_PARAMS) {
    f32 max_y = f32_max(0.0f, content_h - view_h);
    if (max_y <= 1.0f || bar.w <= 0 || bar.h <= 0) {
        sc->dragging_bar = 0;
        return;
    }
    UI_KIT_BEGIN(ui->c, UI_WT_SCROLLBAR, UI_WK_INTERACTIVE, STR_EMPTY, bar, UI_WF_ENABLED);
    i32 min_thumb = i32_min(bar.h, ui_sc(ui->scale, UI_SCROLL_THUMB_BASE, UI_SCROLL_THUMB_MIN));
    i32 thumb_h = i32_clamp(min_thumb, (i32)(bar.h * (view_h / f32_max(1.0f, content_h)) + 0.5f), bar.h);
    i32 travel = i32_max(1, bar.h - thumb_h);
    i32 thumb_y = bar.y + (i32)((f32)travel * f32_clamp(0.0f, sc->cur_y / max_y, 1.0f) + 0.5f);
    b32 over = ui->allow_input && rect_contains(bar, ui->inp->mouse_x, ui->inp->mouse_y);
    if (run_input) {
        if (over && ui->inp->btn_pressed[OS_MBTN_LEFT]) {
            sc->dragging_bar = 1;
            b32 on_thumb = (ui->inp->mouse_y >= thumb_y && ui->inp->mouse_y < thumb_y + thumb_h);
            sc->drag_grab_y = on_thumb ? (ui->inp->mouse_y - thumb_y) : (thumb_h / 2);
        }
        if (sc->dragging_bar) {
            if (!ui->inp->btn_down[OS_MBTN_LEFT]) {
                sc->dragging_bar = 0;
            } else {
                i32 pos = i32_clamp(0, ui->inp->mouse_y - bar.y - sc->drag_grab_y, travel);
                sc->cur_y = ((f32)pos / (f32)travel) * max_y;
                sc->target_y = sc->cur_y;
                sc->vel_y = 0.0f;
                thumb_y = bar.y + pos;
            }
        }
    }
    if ((over || sc->dragging_bar) && ui->cursor) *ui->cursor = OS_CURSOR_HAND;
    draw_rect_fill(ui->c, bar, ui->style->scroll_track);
    Color tc = sc->dragging_bar ? ui->style->accent_bg
                                : (over ? ui->style->scroll_thumb_hot : ui->style->scroll_thumb);
    i32 inset = ui_sc(ui->scale, UI_SCROLL_INSET_BASE, 1);
    draw_rect_fill(ui->c, rect_make(bar.x + inset, thumb_y + 1,
                                    i32_max(2, bar.w - inset * 2), i32_max(UI_SCROLL_THUMB_HMIN, thumb_h - 2)), tc);
    UI_KIT_END(ui->c);
}

static inline UiBtnResult ui_list_row_impl(const UiFrame *ui, Rect r, Str label, Str right_label, i32 font_px,
                                           b32 selected, b32 allow_click UI_SRC_PARAMS) {
    UI_KIT_BEGIN(ui->c, UI_WT_LIST_ROW, UI_WK_INTERACTIVE, label, r, UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP);
    const UiStyle *st = ui->style;
    UiBtnResult res = ui_hit_btn(ui, r, 1, allow_click);
    b32 hot = res.hovered;
    b32 pressed = (hot && allow_click && ui->inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    if (pressed) draw_rect_fill(ui->c, r, st->active_bg);
    else if (hot) draw_rect_fill(ui->c, r, st->hover_bg);
    else if (selected) draw_rect_fill(ui->c, r, st->accent_bg);
    Color fg = (selected && !hot) ? st->accent_fg : st->text;
    OS_FontStyle fst = selected ? OS_FONT_BOLD : OS_FONT_REGULAR;
    OS_FontMetrics fm = os_font_metrics(fst, font_px);
    i32 pad = ui_sc(ui->scale, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    i32 ty = r.y + (r.h - fm.line_height) / 2;
    canvas_push_clip(ui->c, r);
    draw_text(ui->c, fst, font_px, r.x + pad, ty, label, fg);
    if (right_label.len > 0) {
        i32 rw = os_text_width(OS_FONT_REGULAR, font_px, right_label);
        draw_text(ui->c, OS_FONT_REGULAR, font_px, r.x + r.w - pad - rw, ty, right_label,
                  (selected && !hot) ? st->accent_fg : st->muted);
    }
    canvas_pop_clip(ui->c);
    UI_KIT_END(ui->c);
    return res;
}

static inline UiMenuResult ui_menu_list_impl(const UiFrame *ui, Rect pop_rect, i32 pad, i32 row_h, i32 font_px,
                                             const char *const *labels, i32 count, i32 selected_idx, b32 allow_click UI_SRC_PARAMS) {
    UiMenuResult res = { -1, -1 };
    const UiStyle *st = ui->style;
    Rect inner = rect_pad(pop_rect, pad);
    if (inner.w < 1) inner.w = 1;
    UI_KIT_BEGIN(ui->c, UI_WT_MENU_LIST, UI_WK_SURFACE, STR_EMPTY, inner, UI_WF_NONE);
    Rect hit_rem = inner;
    for (i32 i = 0; i < count; ++i) {
        Rect row = rect_cut_top(&hit_rem, row_h);
        if (ui->allow_input && rect_contains_raw(row, ui->inp->mouse_x, ui->inp->mouse_y)) {
            res.hovered_idx = i;
            if (ui->cursor) *ui->cursor = OS_CURSOR_HAND;
            if (allow_click && ui->inp->btn_pressed[OS_MBTN_LEFT]) res.clicked_idx = i;
            break;
        }
    }
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, font_px);
    i32 text_pad = ui_sc(ui->scale, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    Rect draw_rem = inner;
    canvas_push_clip(ui->c, inner);
    for (i32 i = 0; i < count; ++i) {
        Rect row = rect_cut_top(&draw_rem, row_h);
        Str lbl = str_from_cstr(labels[i]);
        UI_KIT_BEGIN(ui->c, UI_WT_MENU_ROW, UI_WK_INTERACTIVE, lbl, row, UI_WF_ENABLED);
        b32 is_hov = (i == res.hovered_idx);
        b32 is_prs = (is_hov && allow_click && ui->inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
        b32 is_sel = (i == selected_idx && res.hovered_idx < 0);
        if (is_prs) draw_rect_fill(ui->c, row, st->active_bg);
        else if (is_hov) draw_rect_fill(ui->c, row, st->hover_bg);
        else if (is_sel) draw_rect_fill(ui->c, row, st->accent_bg);
        Color fg = is_sel ? st->accent_fg : st->text;
        draw_text(ui->c, is_sel ? OS_FONT_BOLD : OS_FONT_REGULAR, font_px,
                  row.x + text_pad, row.y + (row.h - fm.line_height) / 2, lbl, fg);
        UI_KIT_END(ui->c);
    }
    canvas_pop_clip(ui->c);
    UI_KIT_END(ui->c);
    return res;
}

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
#define ui_surface_begin(c, name, r, fl)              ui_surface_begin_impl((c), (name), (r), (fl), __FILE__, __LINE__)
#define ui_button(ui, r, l, px, en, act, acc, fl)     ui_button_impl((ui), (r), (l), (px), (en), (act), (acc), (fl), __FILE__, __LINE__)
#define ui_icon_button(ui, r, ic, en, act, acc, fl)   ui_icon_button_impl((ui), (r), (ic), (en), (act), (acc), (fl), __FILE__, __LINE__)
#define ui_icon_toggle_button(ui, r, ic, en, on)      ui_icon_toggle_button_impl((ui), (r), (ic), (en), (on), __FILE__, __LINE__)
#define ui_icon_seg_button(ui, r, ic, en, a, ls, rs)  ui_icon_seg_button_impl((ui), (r), (ic), (en), (a), (ls), (rs), __FILE__, __LINE__)
#define ui_link_text(ui, x, y, px, l, nc, hc, u, ow)  ui_link_text_impl((ui), (x), (y), (px), (l), (nc), (hc), (u), (ow), __FILE__, __LINE__)
#define ui_textbox(ui, r, tb, ph, foc)                ui_textbox_impl((ui), (r), (tb), (ph), (foc), __FILE__, __LINE__)
#define ui_checkbox(ui, r, l, px, chk)                ui_checkbox_impl((ui), (r), (l), (px), (chk), __FILE__, __LINE__)
#define ui_slider(ui, r, v, mn, mx, dr, nv)           ui_slider_impl((ui), (r), (v), (mn), (mx), (dr), (nv), __FILE__, __LINE__)
#define ui_scrollbar(ui, bar, ch, vh, sc)             ui_scrollbar_impl((ui), (bar), (ch), (vh), (sc), 1, __FILE__, __LINE__)
#define ui_scrollbar_draw(ui, bar, ch, vh, sc)        ui_scrollbar_impl((ui), (bar), (ch), (vh), (sc), 0, __FILE__, __LINE__)
#define ui_list_row(ui, r, l, rl, px, sel, ac)        ui_list_row_impl((ui), (r), (l), (rl), (px), (sel), (ac), __FILE__, __LINE__)
#define ui_menu_list(ui, pr, p, rh, px, ls, n, s, ac) ui_menu_list_impl((ui), (pr), (p), (rh), (px), (ls), (n), (s), (ac), __FILE__, __LINE__)
#else
#define ui_surface_begin      ui_surface_begin_impl
#define ui_button             ui_button_impl
#define ui_icon_button        ui_icon_button_impl
#define ui_icon_toggle_button ui_icon_toggle_button_impl
#define ui_icon_seg_button    ui_icon_seg_button_impl
#define ui_link_text          ui_link_text_impl
#define ui_textbox            ui_textbox_impl
#define ui_checkbox           ui_checkbox_impl
#define ui_slider             ui_slider_impl
#define ui_scrollbar(ui, bar, ch, vh, sc)             ui_scrollbar_impl((ui), (bar), (ch), (vh), (sc), 1)
#define ui_scrollbar_draw(ui, bar, ch, vh, sc)        ui_scrollbar_impl((ui), (bar), (ch), (vh), (sc), 0)
#define ui_list_row           ui_list_row_impl
#define ui_menu_list          ui_menu_list_impl
#endif
