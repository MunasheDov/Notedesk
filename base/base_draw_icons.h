#pragma once

/*
 * Analytical SDF Vector UI Icons (Zero libm, Subpixel Accurate).
 * Included at the bottom of base/base_draw.h.
 */

typedef enum {
    DRAW_ICON_NONE = 0,
    DRAW_ICON_ARROW_LEFT,
    DRAW_ICON_ARROW_RIGHT,
    DRAW_ICON_ARROW_UP,
    DRAW_ICON_ARROW_DOWN,
    DRAW_ICON_REFRESH,
    DRAW_ICON_GEAR,
    DRAW_ICON_CLOSE,
    DRAW_ICON_EXPAND,
    DRAW_ICON_BOLT,
    DRAW_ICON_HOME,
    DRAW_ICON_CHECK,
    DRAW_ICON_CHEVRON_DOWN,
    DRAW_ICON_CHEVRON_RIGHT,
    DRAW_ICON_ALIGN_LEFT,
    DRAW_ICON_ALIGN_CENTER,
    DRAW_ICON_ALIGN_RIGHT,
    DRAW_ICON_ALIGN_JUSTIFY,
    DRAW_ICON_LIST_BULLET,
    DRAW_ICON_LIST_NUMBER,
    DRAW_ICON_LIST_CHECK,
    DRAW_ICON_QUOTE,
    DRAW_ICON_HIGHLIGHT,
    DRAW_ICON_CLEAR_FMT,
    DRAW_ICON_PAINT_FMT,
    DRAW_ICON_LINK,
    DRAW_ICON_IMAGE,
    DRAW_ICON_TABLE,
    DRAW_ICON_OUTLINE,
    DRAW_ICON_CODE,
    DRAW_ICON_UNDO,
    DRAW_ICON_REDO,
    DRAW_ICON_SEARCH,
    DRAW_ICON_SAVE,
    DRAW_ICON_FILE_NEW,
    DRAW_ICON_FOLDER_OPEN,
    DRAW_ICON_WRAP,
    DRAW_ICON_STRIKE,
    DRAW_ICON_UNDERLINE,
    DRAW_ICON_MARGINS,
} DrawIconId;

static inline Str draw_icon_label(DrawIconId icon) {
    switch (icon) {
        case DRAW_ICON_ARROW_LEFT:    return STR("back");
        case DRAW_ICON_ARROW_RIGHT:   return STR("fwd");
        case DRAW_ICON_ARROW_UP:      return STR("up");
        case DRAW_ICON_ARROW_DOWN:    return STR("down");
        case DRAW_ICON_REFRESH:       return STR("refresh");
        case DRAW_ICON_GEAR:          return STR("gear");
        case DRAW_ICON_CLOSE:         return STR("close");
        case DRAW_ICON_EXPAND:        return STR("expand");
        case DRAW_ICON_BOLT:          return STR("bolt");
        case DRAW_ICON_HOME:          return STR("home");
        case DRAW_ICON_CHECK:         return STR("check");
        case DRAW_ICON_CHEVRON_DOWN:  return STR("chevron_down");
        case DRAW_ICON_CHEVRON_RIGHT: return STR("chevron_right");
        case DRAW_ICON_ALIGN_LEFT:    return STR("align_left");
        case DRAW_ICON_ALIGN_CENTER:  return STR("align_center");
        case DRAW_ICON_ALIGN_RIGHT:   return STR("align_right");
        case DRAW_ICON_ALIGN_JUSTIFY: return STR("align_justify");
        case DRAW_ICON_LIST_BULLET:   return STR("list_bullet");
        case DRAW_ICON_LIST_NUMBER:   return STR("list_number");
        case DRAW_ICON_LIST_CHECK:    return STR("list_check");
        case DRAW_ICON_QUOTE:         return STR("quote");
        case DRAW_ICON_HIGHLIGHT:     return STR("highlight");
        case DRAW_ICON_CLEAR_FMT:     return STR("clear_fmt");
        case DRAW_ICON_PAINT_FMT:     return STR("paint_fmt");
        case DRAW_ICON_LINK:          return STR("link");
        case DRAW_ICON_IMAGE:         return STR("image");
        case DRAW_ICON_TABLE:         return STR("table");
        case DRAW_ICON_OUTLINE:       return STR("outline");
        case DRAW_ICON_CODE:          return STR("code");
        case DRAW_ICON_UNDO:          return STR("undo");
        case DRAW_ICON_REDO:          return STR("redo");
        case DRAW_ICON_SEARCH:        return STR("search");
        case DRAW_ICON_SAVE:          return STR("save");
        case DRAW_ICON_FILE_NEW:      return STR("file_new");
        case DRAW_ICON_FOLDER_OPEN:   return STR("folder_open");
        case DRAW_ICON_WRAP:          return STR("wrap");
        case DRAW_ICON_STRIKE:        return STR("strike");
        case DRAW_ICON_UNDERLINE:     return STR("underline");
        case DRAW_ICON_MARGINS:       return STR("margins");
        default:                      return STR("icon");
    }
}

enum {
    DRAW_ICON_MAX_PX      = 64,
    DRAW_GEAR_TEETH       = 8,
    DRAW_ICON_CACHE_MAX_D = 32,
    DRAW_ICON_CACHE_SLOTS = 64,
    DRAW_ICON_CACHE_MASK  = DRAW_ICON_CACHE_SLOTS - 1,
    DRAW_ICON_HASH_MUL    = 31u,
    DRAW_ICON_HASH_W      = 7u,
    DRAW_ICON_KEY_SH1     = 12,
    DRAW_ICON_KEY_SH2     = 6,
};

static const f32 DRAW_ICON_SW_BASE   = 0.115f;
static const f32 DRAW_ICON_SW_MINPX  = 0.80f;
static const f32 DRAW_ICON_SW_MAX    = 0.175f;
static const f32 DRAW_ARR_TIP_X      = -0.58f;
static const f32 DRAW_ARR_TAIL_X     =  0.58f;
static const f32 DRAW_ARR_WING_X     = -0.06f;
static const f32 DRAW_ARR_WING_Y     =  0.48f;
static const f32 DRAW_REF_ARC_R      =  0.56f;
static const f32 DRAW_REF_HD_TIP_X   =  0.38f;
static const f32 DRAW_REF_HD_BASE_X  = -0.02f;
static const f32 DRAW_REF_HD_TOP_Y   = -0.84f;
static const f32 DRAW_REF_HD_BOT_Y   = -0.28f;
static const f32 DRAW_GEAR_BODY_R    =  0.590f;
static const f32 DRAW_GEAR_TOOTH_IN  =  0.487f;
static const f32 DRAW_GEAR_TOOTH_OUT =  0.731f;
static const f32 DRAW_GEAR_TOOTH_R   =  0.135f;
static const f32 DRAW_GEAR_HOLE_R    =  0.276f;
static const f32 DRAW_GEAR_COS[DRAW_GEAR_TEETH] = {
    1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f, 0.0f, 0.70710678f
};
static const f32 DRAW_GEAR_SIN[DRAW_GEAR_TEETH] = {
    0.0f, 0.70710678f, 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f
};
static const f32 DRAW_CLOSE_EXTENT  =  0.48f;
static const f32 DRAW_EXP_IN        =  0.14f;
static const f32 DRAW_EXP_OUT       =  0.62f;
static const f32 DRAW_EXP_WING      =  0.20f;
static const f32 DRAW_BOLT_TIP_X    =  0.20f;
static const f32 DRAW_BOLT_TIP_Y    =  0.82f;
static const f32 DRAW_BOLT_OUT_X    =  0.54f;
static const f32 DRAW_BOLT_IN_X     =  0.14f;
static const f32 DRAW_BOLT_WAIST_Y  =  0.12f;
static const f32 DRAW_HOME_ROOF_TOP = -0.68f;
static const f32 DRAW_HOME_ROOF_W   =  0.72f;
static const f32 DRAW_HOME_WALL_W   =  0.46f;
static const f32 DRAW_HOME_WALL_TOP = -0.04f;
static const f32 DRAW_HOME_WALL_BOT =  0.62f;
static const f32 DRAW_HOME_DOOR_W   =  0.16f;
static const f32 DRAW_HOME_DOOR_TOP =  0.22f;
static const f32 DRAW_HOME_DOOR_BOT =  0.66f;
static const f32 DRAW_CHECK_X0      = -0.50f;
static const f32 DRAW_CHECK_Y0      =  0.04f;
static const f32 DRAW_CHECK_X1      = -0.12f;
static const f32 DRAW_CHECK_Y1      =  0.42f;
static const f32 DRAW_CHECK_X2      =  0.54f;
static const f32 DRAW_CHECK_Y2      = -0.38f;
static const f32 DRAW_CHEV_SPAN     =  0.46f;
static const f32 DRAW_CHEV_BACK     = -0.18f;
static const f32 DRAW_CHEV_TIP      =  0.28f;

static inline f32 draw_sdf_seg(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by) {
    f32 pax = px - ax;
    f32 pay = py - ay;
    f32 bax = bx - ax;
    f32 bay = by - ay;
    f32 den = bax * bax + bay * bay;
    f32 h = (den > DRAW_AA_MIN_LEN) ? f32_clamp(0.0f, (pax * bax + pay * bay) / den, 1.0f) : 0.0f;
    f32 dx = pax - bax * h;
    f32 dy = pay - bay * h;
    return draw_f32_sqrt(dx * dx + dy * dy);
}

static inline f32 draw_sdf_tri(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by, f32 cx, f32 cy) {
    f32 d0 = draw_sdf_seg(px, py, ax, ay, bx, by);
    f32 d1 = draw_sdf_seg(px, py, bx, by, cx, cy);
    f32 d2 = draw_sdf_seg(px, py, cx, cy, ax, ay);
    f32 d = f32_min(d0, f32_min(d1, d2));
    f32 c0 = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    f32 c1 = (cx - bx) * (py - by) - (cy - by) * (px - bx);
    f32 c2 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx);
    if ((c0 >= 0.0f && c1 >= 0.0f && c2 >= 0.0f) || (c0 <= 0.0f && c1 <= 0.0f && c2 <= 0.0f)) {
        return -d;
    }
    return d;
}

static inline f32 draw_sdf_arrow_left(f32 u, f32 v, f32 sw) {
    f32 d0 = draw_sdf_seg(u, v, DRAW_ARR_TIP_X, 0.0f, DRAW_ARR_TAIL_X, 0.0f);
    f32 d1 = draw_sdf_seg(u, v, DRAW_ARR_WING_X, -DRAW_ARR_WING_Y, DRAW_ARR_TIP_X, 0.0f);
    f32 d2 = draw_sdf_seg(u, v, DRAW_ARR_TIP_X, 0.0f, DRAW_ARR_WING_X, DRAW_ARR_WING_Y);
    return f32_min(d0, f32_min(d1, d2)) - sw;
}

static inline f32 draw_sdf_chevron_down(f32 u, f32 v, f32 sw) {
    f32 d0 = draw_sdf_seg(u, v, -DRAW_CHEV_SPAN, DRAW_CHEV_BACK, 0.0f, DRAW_CHEV_TIP);
    f32 d1 = draw_sdf_seg(u, v, 0.0f, DRAW_CHEV_TIP, DRAW_CHEV_SPAN, DRAW_CHEV_BACK);
    return f32_min(d0, d1) - sw;
}

#include "base/base_draw_icons_ext.h"

static inline f32 draw_sdf_icon(f32 u, f32 v, DrawIconId icon, f32 sw) {
    switch (icon) {
        case DRAW_ICON_ARROW_LEFT:  return draw_sdf_arrow_left(u, v, sw);
        case DRAW_ICON_ARROW_RIGHT: return draw_sdf_arrow_left(-u, v, sw);
        case DRAW_ICON_ARROW_UP:    return draw_sdf_arrow_left(v, u, sw);
        case DRAW_ICON_ARROW_DOWN:  return draw_sdf_arrow_left(-v, u, sw);
        case DRAW_ICON_REFRESH: {
            f32 d_arc = 0.0f;
            if (u > 0.0f && v < 0.0f) {
                f32 dy1 = v + DRAW_REF_ARC_R;
                f32 dx2 = u - DRAW_REF_ARC_R;
                f32 de1 = draw_f32_sqrt(u * u + dy1 * dy1);
                f32 de2 = draw_f32_sqrt(dx2 * dx2 + v * v);
                d_arc = f32_min(de1, de2) - sw;
            } else {
                f32 r = draw_f32_sqrt(u * u + v * v);
                d_arc = f32_abs(r - DRAW_REF_ARC_R) - sw;
            }
            f32 d_head = draw_sdf_tri(u, v, DRAW_REF_HD_TIP_X, -DRAW_REF_ARC_R,
                                      DRAW_REF_HD_BASE_X, DRAW_REF_HD_TOP_Y,
                                      DRAW_REF_HD_BASE_X, DRAW_REF_HD_BOT_Y);
            return f32_min(d_arc, d_head);
        }
        case DRAW_ICON_GEAR: {
            f32 r = draw_f32_sqrt(u * u + v * v);
            f32 body = r - DRAW_GEAR_BODY_R;
            for (i32 k = 0; k < DRAW_GEAR_TEETH; ++k) {
                f32 cx = DRAW_GEAR_COS[k];
                f32 cy = DRAW_GEAR_SIN[k];
                f32 tooth = draw_sdf_seg(u, v,
                                         cx * DRAW_GEAR_TOOTH_IN, cy * DRAW_GEAR_TOOTH_IN,
                                         cx * DRAW_GEAR_TOOTH_OUT, cy * DRAW_GEAR_TOOTH_OUT) - DRAW_GEAR_TOOTH_R;
                body = f32_min(body, tooth);
            }
            f32 hole = r - DRAW_GEAR_HOLE_R;
            return f32_max(body, -hole);
        }
        case DRAW_ICON_CLOSE: {
            f32 d0 = draw_sdf_seg(u, v, -DRAW_CLOSE_EXTENT, -DRAW_CLOSE_EXTENT,
                                  DRAW_CLOSE_EXTENT, DRAW_CLOSE_EXTENT);
            f32 d1 = draw_sdf_seg(u, v, DRAW_CLOSE_EXTENT, -DRAW_CLOSE_EXTENT,
                                  -DRAW_CLOSE_EXTENT, DRAW_CLOSE_EXTENT);
            return f32_min(d0, d1) - sw;
        }
        case DRAW_ICON_EXPAND: {
            f32 da0 = draw_sdf_seg(u, v, DRAW_EXP_IN, -DRAW_EXP_IN, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 da1 = draw_sdf_seg(u, v, DRAW_EXP_WING, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 da2 = draw_sdf_seg(u, v, DRAW_EXP_OUT, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_WING);
            f32 db0 = draw_sdf_seg(-u, -v, DRAW_EXP_IN, -DRAW_EXP_IN, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 db1 = draw_sdf_seg(-u, -v, DRAW_EXP_WING, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 db2 = draw_sdf_seg(-u, -v, DRAW_EXP_OUT, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_WING);
            f32 da = f32_min(da0, f32_min(da1, da2));
            f32 db = f32_min(db0, f32_min(db1, db2));
            return f32_min(da, db) - sw;
        }
        case DRAW_ICON_BOLT: {
            f32 t0 = draw_sdf_tri(u, v, DRAW_BOLT_TIP_X, -DRAW_BOLT_TIP_Y,
                                  -DRAW_BOLT_OUT_X, DRAW_BOLT_WAIST_Y,
                                  DRAW_BOLT_IN_X, DRAW_BOLT_WAIST_Y);
            f32 t1 = draw_sdf_tri(u, v, -DRAW_BOLT_TIP_X, DRAW_BOLT_TIP_Y,
                                  DRAW_BOLT_OUT_X, -DRAW_BOLT_WAIST_Y,
                                  -DRAW_BOLT_IN_X, -DRAW_BOLT_WAIST_Y);
            return f32_min(t0, t1);
        }
        case DRAW_ICON_HOME: {
            f32 roof = draw_sdf_tri(u, v, 0.0f, DRAW_HOME_ROOF_TOP,
                                    -DRAW_HOME_ROOF_W, 0.0f, DRAW_HOME_ROOF_W, 0.0f);
            f32 wx = f32_abs(u) - DRAW_HOME_WALL_W;
            f32 wy = f32_max(DRAW_HOME_WALL_TOP - v, v - DRAW_HOME_WALL_BOT);
            f32 walls = f32_max(wx, wy);
            f32 dx = f32_abs(u) - DRAW_HOME_DOOR_W;
            f32 dy = f32_max(DRAW_HOME_DOOR_TOP - v, v - DRAW_HOME_DOOR_BOT);
            f32 door = f32_max(dx, dy);
            return f32_max(f32_min(roof, walls), -door);
        }
        case DRAW_ICON_CHECK: {
            f32 d0 = draw_sdf_seg(u, v, DRAW_CHECK_X0, DRAW_CHECK_Y0, DRAW_CHECK_X1, DRAW_CHECK_Y1);
            f32 d1 = draw_sdf_seg(u, v, DRAW_CHECK_X1, DRAW_CHECK_Y1, DRAW_CHECK_X2, DRAW_CHECK_Y2);
            return f32_min(d0, d1) - sw;
        }
        case DRAW_ICON_CHEVRON_DOWN:  return draw_sdf_chevron_down(u, v, sw);
        case DRAW_ICON_CHEVRON_RIGHT: return draw_sdf_chevron_down(v, u, sw);
        default: return draw_sdf_icon_ext(u, v, icon, sw);
    }
}

typedef struct {
    u32 key;
    u8  cov[DRAW_ICON_CACHE_MAX_D * DRAW_ICON_CACHE_MAX_D];
} DrawIconCacheSlot;

static inline void draw_icon_aa(SwCanvas *c, Rect r, DrawIconId icon, Color col) {
    if (!c || !c->pixels || icon == DRAW_ICON_NONE || col.a == 0 || r.w <= 2 || r.h <= 2) return;
    i32 rw = i32_min(r.w, DRAW_ICON_MAX_PX);
    i32 rh = i32_min(r.h, DRAW_ICON_MAX_PX);
    i32 ms = i32_min(rw, rh);
    f32 half_s = (f32)ms * DRAW_AA_HALF;
    if (half_s < 1.0f) return;

    i32 x0 = i32_max(c->clip.x, r.x);
    i32 y0 = i32_max(c->clip.y, r.y);
    i32 x1 = i32_min(c->clip.x + c->clip.w, r.x + rw);
    i32 y1 = i32_min(c->clip.y + c->clip.h, r.y + rh);
    if (x0 >= x1 || y0 >= y1) return;
    canvas_note_dirty_y(c, y0);
    UI_VERIFY_STAMP_R(c, rect_make(x0, y0, x1 - x0, y1 - y0));

    if (rw <= DRAW_ICON_CACHE_MAX_D && rh <= DRAW_ICON_CACHE_MAX_D) {
        static DrawIconCacheSlot s_ico_cache[DRAW_ICON_CACHE_SLOTS];
        u32 key = ((u32)icon << DRAW_ICON_KEY_SH1) | ((u32)rw << DRAW_ICON_KEY_SH2) | (u32)rh;
        u32 slot_i = ((u32)icon * DRAW_ICON_HASH_MUL + (u32)rw * DRAW_ICON_HASH_W + (u32)rh) & (u32)DRAW_ICON_CACHE_MASK;
        DrawIconCacheSlot *sl = &s_ico_cache[slot_i];
        if (sl->key != key) {
            f32 inv_hs = 1.0f / half_s;
            f32 ccx = (f32)rw * DRAW_AA_HALF;
            f32 ccy = (f32)rh * DRAW_AA_HALF;
            f32 sw = f32_clamp(DRAW_ICON_SW_BASE, DRAW_ICON_SW_MINPX * inv_hs, DRAW_ICON_SW_MAX);
            for (i32 py = 0; py < rh; ++py) {
                f32 v = ((f32)py + DRAW_AA_HALF - ccy) * inv_hs;
                u8 *dst = sl->cov + (usize)py * (usize)rw;
                for (i32 px = 0; px < rw; ++px) {
                    f32 u = ((f32)px + DRAW_AA_HALF - ccx) * inv_hs;
                    f32 d = draw_sdf_icon(u, v, icon, sw);
                    f32 cov = f32_clamp(0.0f, DRAW_AA_HALF - d * half_s, 1.0f);
                    dst[px] = (u8)(cov * (f32)RGBA_MAX + DRAW_AA_HALF);
                }
            }
            sl->key = key;
        }
        for (i32 y = y0; y < y1; ++y) {
            const u8 *src = sl->cov + (usize)(y - r.y) * (usize)rw + (usize)(x0 - r.x);
            u32 *row = c->pixels + (usize)y * (usize)c->w;
            for (i32 x = x0; x < x1; ++x) {
                u32 a = (u32)*src++;
                if (a > 0u) {
                    u32 eff = (a * (u32)col.a + SWAR_ROUND) >> SSE2_BLEND_SHIFT;
                    if (eff > 0u) row[x] = blend_xrgb(row[x], col.r, col.g, col.b, eff);
                }
            }
        }
        return;
    }

    f32 inv_hs = 1.0f / half_s;
    f32 ccx = (f32)r.x + (f32)rw * DRAW_AA_HALF;
    f32 ccy = (f32)r.y + (f32)rh * DRAW_AA_HALF;
    f32 sw = f32_clamp(DRAW_ICON_SW_BASE, DRAW_ICON_SW_MINPX * inv_hs, DRAW_ICON_SW_MAX);

    for (i32 y = y0; y < y1; ++y) {
        f32 v = ((f32)y + DRAW_AA_HALF - ccy) * inv_hs;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x < x1; ++x) {
            f32 u = ((f32)x + DRAW_AA_HALF - ccx) * inv_hs;
            f32 d = draw_sdf_icon(u, v, icon, sw);
            f32 cov = f32_clamp(0.0f, DRAW_AA_HALF - d * half_s, 1.0f);
            if (cov > 0.0f) draw_blend_aa_px(&row[x], col, cov);
        }
    }
}
