#pragma once

/*
 * base/base_scroll.h — Unified Wheel Input & Smooth Spring Scroll Physics (Pure C11).
 *
 * Single source of truth for OS wheel sign conventions across all widgets & views:
 *   - inp->scroll_y > 0  => scroll DOWN  (increase vertical offset / row index)
 *   - inp->scroll_y < 0  => scroll UP    (decrease vertical offset / row index)
 *   - inp->scroll_x > 0  => scroll RIGHT (increase horizontal offset)
 *   - Zoom (Ctrl+Wheel): scroll_y < 0 => zoom IN (+1), scroll_y > 0 => zoom OUT (-1)
 *
 * Zero libc/POSIX, zero app/ refs, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_draw.h"

static const f32 UI_SCROLL_SETTLE_PX  = 0.35f;
static const f32 UI_SCROLL_SETTLE_VEL = 12.0f;
static const f32 UI_SCROLL_GLIDE_PX   = 1.5f;
static const f32 UI_SCROLL_GLIDE_VEL  = 45.0f;
static const f32 UI_SCROLL_DT_MIN     = 0.001f;
static const f32 UI_SCROLL_DT_DEF     = 0.016667f;
static const f32 UI_SCROLL_DT_MAX     = 0.034f;
static const f32 UI_SCROLL_SPRING_W   = 15.5f;
static const f32 UI_SCROLL_HALF       = 0.5f;
static const f32 UI_SCROLL_EXP_C3     = 0.1666667f;
static const f32 UI_SCROLL_MAX_GLIDE  = 900.0f;

typedef struct {
    f32 cur_y;
    f32 target_y;
    f32 vel_y;
    b32 dragging_bar;
    i32 drag_grab_y;
} ScrollState;

/* ---- Unified Wheel Helpers (Single Source of Truth for Sign & Rounding) ---- */

static inline b32 ui_wheel_has_y(const OS_Input *inp) {
    return (inp && f32_abs(inp->scroll_y) > OS_SCROLL_EPS) ? 1 : 0;
}

static inline b32 ui_wheel_has_x(const OS_Input *inp) {
    return (inp && f32_abs(inp->scroll_x) > OS_SCROLL_EPS) ? 1 : 0;
}

static inline i32 ui_wheel_zoom_step(const OS_Input *inp) {
    if (!ui_wheel_has_y(inp)) return 0;
    return (inp->scroll_y < 0.0f) ? 1 : -1;
}

static inline f32 ui_wheel_horiz_axis(const OS_Input *inp) {
    if (!inp) return 0.0f;
    if (ui_wheel_has_x(inp)) return inp->scroll_x;
    if ((inp->mods & OS_MOD_SHIFT) != 0 && ui_wheel_has_y(inp)) return inp->scroll_y;
    return 0.0f;
}

static inline f32 ui_wheel_step_px(f32 scroll_axis, f32 px_per_notch, f32 speed_mult) {
    if (f32_abs(scroll_axis) <= OS_SCROLL_EPS) return 0.0f;
    return scroll_axis * px_per_notch * speed_mult;
}

static inline i64 ui_wheel_step_rows(f32 scroll_y, f32 rows_per_notch, f32 speed_mult) {
    if (f32_abs(scroll_y) <= OS_SCROLL_EPS) return 0;
    i64 d = (i64)(scroll_y * rows_per_notch * speed_mult);
    return (d != 0) ? d : ((scroll_y > 0.0f) ? 1 : -1);
}

static inline b32 ui_wheel_scroll_i64(i64 *io_row, i64 max_row, const OS_Input *inp,
                                      f32 rows_per_notch, f32 speed_mult) {
    if (!io_row || max_row <= 0 || !ui_wheel_has_y(inp)) return 0;
    i64 next = i64_clamp(0, *io_row + ui_wheel_step_rows(inp->scroll_y, rows_per_notch, speed_mult), max_row);
    if (next == *io_row) return 0;
    *io_row = next;
    return 1;
}

static inline b32 ui_wheel_scroll_i32(i32 *io_pos, i32 max_pos, f32 scroll_axis,
                                      f32 step_per_notch, f32 speed_mult) {
    if (!io_pos || max_pos <= 0 || f32_abs(scroll_axis) <= OS_SCROLL_EPS) return 0;
    i64 d = ui_wheel_step_rows(scroll_axis, step_per_notch, speed_mult);
    i32 next = i32_clamp(0, (i32)i64_clamp(0, (i64)(*io_pos) + d, (i64)max_pos), max_pos);
    if (next == *io_pos) return 0;
    *io_pos = next;
    return 1;
}

/* ---- Smooth Sub-Pixel Scroll Physics (Critically damped 2nd-order spring, 0% idle CPU) ---- */

static inline b32 smooth_scroll_is_gliding(const ScrollState *sc) {
    return (sc && (f32_abs(sc->target_y - sc->cur_y) > UI_SCROLL_GLIDE_PX ||
                   f32_abs(sc->vel_y) > UI_SCROLL_GLIDE_VEL)) ? 1 : 0;
}

static inline f32 smooth_scroll_spring_delta(f32 *io_rem, f32 *io_vel, f32 dt) {
    f32 x0 = -(*io_rem);
    f32 step_dt = f32_clamp(UI_SCROLL_DT_MIN, dt > 0.0f ? dt : UI_SCROLL_DT_DEF, UI_SCROLL_DT_MAX);
    f32 wt = UI_SCROLL_SPRING_W * step_dt;
    f32 decay = 1.0f / (1.0f + wt + UI_SCROLL_HALF * wt * wt + UI_SCROLL_EXP_C3 * wt * wt * wt);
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

static inline b32 ui_scroll_wheel_step(ScrollState *sc, const OS_Input *inp, Rect hit_r,
                                       f32 max_y, f32 px_per_notch, f32 speed_mult,
                                       f32 dt, b32 smooth, b32 allow_wheel,
                                       b32 *out_anim, b32 *out_redraw) {
    if (!sc) return 0;
    f32 lim = f32_max(0.0f, max_y);
    b32 moved = 0;
    if (allow_wheel && inp && ui_region_contains(hit_r, inp->mouse_x, inp->mouse_y) &&
        ui_wheel_has_y(inp)) {
        f32 step = ui_wheel_step_px(inp->scroll_y, px_per_notch, speed_mult);
        f32 next_t = f32_clamp(0.0f, sc->target_y + step, lim);
        if (next_t == sc->target_y &&
            ((next_t <= 0.0f && step < 0.0f) || (next_t >= lim && step > 0.0f))) {
            sc->vel_y = 0.0f;
        }
        if (next_t != sc->target_y) {
            sc->target_y = next_t;
            moved = 1;
            if (out_redraw) *out_redraw = 1;
        }
    }
    if (smooth_scroll_step(sc, lim, dt, smooth)) {
        if (out_anim) *out_anim = 1;
        moved = 1;
    }
    return moved;
}
