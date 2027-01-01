#pragma once

/*
 * app/note_svg_ext.h — Pure-C11 SVG Math, Color, Geometry, Gradient & 4x-AA Scanline Core.
 *
 * Companion header included by app/note_svg_preview.h. Provides zero-libm trig/arc math,
 * fast O(length) AA strokes, extended CSS color parser (#hex/rgb/hsl/148 named colors),
 * W3C F.6.5 elliptical arc tessellation, linear/radial gradient evaluation, and 4x vertical
 * supersampled signed-winding (nonzero + evenodd) scanline rasterizer.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_draw.h"
#include "base/base_xml.h"
#include "app/note_handles.h"

enum {
    SVG_MAX_SHAPES      = 2048,  SVG_MAX_PATH_SEGS  = 32768, SVG_MAX_TEXTS       = 1024,
    SVG_MAX_INPUT       = 2 * 1024 * 1024,                   SVG_MAX_DEPTH       = 16,
    SVG_MAX_GRADS       = 64,    SVG_MAX_GRAD_STOPS = 8,     SVG_MAX_CSS_RULES   = 128,
    SVG_MAX_DEFS        = 128,   SVG_MAX_USE_DEPTH  = 4,     SVG_ID_CAP          = 48,
    SVG_DEF_STACK_CAP   = 32,    SVG_DOC_ARENA_KB   = 64,    SVG_BEZIER_STEPS    = 8,
    SVG_CIRCLE_SEGS     = 36,    SVG_ROUND_CORNER_N = 5,     SVG_ARC_SEGS_PER_90 = 16,
    SVG_ARC_MAX_SEGS    = 64,    SVG_SCAN_X_CAP     = 512,   SVG_CHECK_CELL      = 12,
    SVG_FIT_PAD_PX      = 16,    SVG_DEF_W          = 300,   SVG_DEF_H           = 150,
    SVG_HEX_SHORT_RGB   = 3,     SVG_HEX_SHORT_RGBA = 4,     SVG_HEX_FULL_RGB    = 6,
    SVG_HEX_FULL_RGBA   = 8,     SVG_HEX_MAX_NIB    = 15,    SVG_NIBBLE_MUL      = 17,
    SVG_NIBBLE_SHIFT    = 4,     SVG_RGB_ARGS_MAX   = 4,     SVG_MAT_ARGS_MAX    = 6,
    SVG_ARC_ARGS_N      = 7,     SVG_TEXT_ANCH_START = 0,    SVG_TEXT_ANCH_MID   = 1,
    SVG_TEXT_ANCH_END   = 2,     SVG_SEG_NORMAL     = 0,     SVG_SEG_CLOSE_BOTH  = 1,
    SVG_SEG_CLOSE_FILL  = 2,     SVG_FONT_MIN_PX    = 4,     SVG_FONT_OS_MIN_PX  = 8,
    SVG_FONT_MAX_PX     = 72,    SVG_FONT_DEF_PX    = 14,    SVG_FONT_MEAS_PX    = 32,
    SVG_FONT_SCALE_REF  = 16,    SVG_SCALE_BUF_MAX_W = 1024, SVG_SCALE_BUF_MAX_H = 48,
    SVG_FONT_BOLD_MIN   = 600,   SVG_RGB_CH_COUNT   = 3,     SVG_POW_MAX_EXP     = 256,
    SVG_TEXT_BASE_AUTO  = 0,     SVG_TEXT_BASE_MID  = 1,     SVG_TEXT_BASE_HANG  = 2,
    SVG_TEXT_BASE_AFTER = 3,     SVG_FONT_FLAG_BOLD = 1,     SVG_FONT_FLAG_ITALIC = 2,
    SVG_FONT_FLAG_MONO  = 4,     SVG_CHECK_LIGHT_A  = 236,   SVG_CHECK_LIGHT_B   = 222,
    SVG_CHECK_DARK_A    = 44,    SVG_CHECK_DARK_B   = 36,    SVG_MAT_E_IDX       = 4,
    SVG_MAT_F_IDX       = 5,     SVG_MAX_STYLE_PROPS = 64,   SVG_FILL_NONZERO    = 0,
    SVG_FILL_EVENODD    = 1,     SVG_GRAD_LINEAR    = 0,     SVG_GRAD_RADIAL     = 1,
    SVG_GRAD_OBJ_BBOX   = 0,     SVG_GRAD_USER_SPACE = 1,    SVG_CSS_TAG         = 0,
    SVG_CSS_CLASS       = 1,     SVG_CSS_ID         = 2,     SVG_AA_SUB_Y        = 4,
    SVG_AA_SUB_WEIGHT   = 64,    SVG_AA_FULL_COV    = 256,   SVG_AA_HALF_COV     = 128,
    SVG_AA_SHIFT        = 8,     SVG_OPAQUE_BG_MIN  = 250,   SVG_HSL_SEC_0       = 0,
    SVG_HSL_SEC_1       = 1,     SVG_HSL_SEC_2      = 2,     SVG_HSL_SEC_3       = 3,
    SVG_HSL_SEC_4       = 4,     SVG_HSL_SEC_5      = 5,     SVG_HSL_SECTORS     = 6,
    SVG_BG_WHITE_RGB    = 0xFFFFFFu,                         SVG_BG_DARK_RGB     = 0x181A20u,
    SVG_BG_AUTO_DARK    = 0x1E222Au,                         SVG_BG_AUTO_LIGHT   = 0xFFFFFFu,
    SVG_RGB_SHIFT_R     = 16,    SVG_RGB_SHIFT_G    = 8,
};

typedef u32 NoteSvgBgMode;
enum {
    SVG_BG_AUTO   = 0,
    SVG_BG_CHECK  = 1,
    SVG_BG_WHITE  = 2,
    SVG_BG_DARK   = 3,
    SVG_BG_CUSTOM = 4,
};

static const f32 VIS_PI            = 3.14159265f;
static const f32 VIS_TWO_PI        = 6.28318531f;
static const f32 VIS_HALF_PI       = 1.57079633f;
static const f32 VIS_QUARTER_PI    = 0.78539816f;
static const f32 VIS_INV_TWO_PI    = 0.15915494f;
static const f32 VIS_DEG_TO_RAD    = 0.01745329f;
static const f32 VIS_EPS           = 0.0001f;
static const f32 VIS_PCT_SCALE     = 2.55f;
static const f32 VIS_PCT_DIV       = 100.0f;
static const f32 VIS_SIN_C3        = -0.16666667f;
static const f32 VIS_SIN_C5        = 0.00833333f;
static const f32 VIS_SIN_C7        = -0.00019841f;
static const f32 VIS_COS_C2        = -0.5f;
static const f32 VIS_COS_C4        = 0.04166667f;
static const f32 VIS_COS_C6        = -0.00138889f;
static const f32 VIS_TAN_PI_8      = 0.41421356f;
static const f32 VIS_ATAN_C3       = -0.33333333f;
static const f32 VIS_ATAN_C5       = 0.2f;
static const f32 VIS_ATAN_C7       = -0.14285714f;
static const f32 VIS_ATAN_C9       = 0.11111111f;
static const f32 VIS_LINE_THIN_MAX = 1.35f;
static const f32 VIS_LINE_AA_PAD   = 1.5f;
static const f32 VIS_STROKE_MIN_PX = 0.35f;
static const f32 VIS_STROKE_MAX_PX = 32.0f;
static const f32 VIS_COORD_MAX     = 16384.0f;
static const f32 VIS_TWO           = 2.0f;
static const f32 VIS_CUBIC_THREE   = 3.0f;
static const f32 VIS_ROUND_HALF    = 0.5f;
static const f32 VIS_RGBA_MAX_F    = 255.0f;
static const f32 VIS_HSL_FULL_DEG  = 360.0f;
static const f32 VIS_HSL_SEC_DEG   = 60.0f;
static const f32 VIS_HSL_GRAD_DEG  = 0.9f;
static const f32 VIS_AA_SUB_STEP   = 0.25f;
static const f32 VIS_AA_SUB_SCALE  = 64.0f;
static const f32 SVG_ZOOM_MIN      = 0.05f;
static const f32 SVG_ZOOM_MAX      = 64.0f;
static const f32 SVG_UNIT_IN_PX    = 96.0f;
static const f32 SVG_UNIT_CM_PX    = 37.795276f;
static const f32 SVG_UNIT_MM_PX    = 3.7795276f;
static const f32 SVG_UNIT_PT_PX    = 1.3333334f;
static const f32 SVG_UNIT_PC_PX    = 16.0f;
static const f32 SVG_UNIT_EM_PX    = 16.0f;
static const f32 SVG_UNIT_EX_MUL   = 0.5f;
static const f32 SVG_FONT_USER_MIN  = 0.1f;
static const f32 SVG_FONT_SKIP_PX   = 2.5f;
static const f32 SVG_TEXT_COORD_MAX = 1000000.0f;
static const f32 SVG_BG_RECT_TOL    = 0.05f;

static inline f32 vis_clamp_coord(f32 v) {
    return (v == v) ? f32_clamp(-VIS_COORD_MAX, v, VIS_COORD_MAX) : 0.0f;
}

/* ---- Shared Pure-C11 Math Helpers (Zero libm) ---- */

static inline void vis_sincos(f32 rad, f32 *out_s, f32 *out_c) {
    f32 k = f32_floor((rad + VIS_PI) * VIS_INV_TWO_PI);
    f32 x = rad - k * VIS_TWO_PI;
    f32 sign_c = 1.0f;
    if (x > VIS_HALF_PI) {
        x = VIS_PI - x;
        sign_c = -1.0f;
    } else if (x < -VIS_HALF_PI) {
        x = -VIS_PI - x;
        sign_c = -1.0f;
    }
    f32 x2 = x * x;
    f32 s = x * (1.0f + x2 * (VIS_SIN_C3 + x2 * (VIS_SIN_C5 + x2 * VIS_SIN_C7)));
    f32 c = sign_c * (1.0f + x2 * (VIS_COS_C2 + x2 * (VIS_COS_C4 + x2 * VIS_COS_C6)));
    if (out_s) *out_s = s;
    if (out_c) *out_c = c;
}

static inline f32 vis_atan(f32 x) {
    f32 sign = 1.0f;
    if (x < 0.0f) {
        x = -x;
        sign = -1.0f;
    }
    b32 inv = 0;
    if (x > 1.0f) {
        x = 1.0f / x;
        inv = 1;
    }
    f32 base = 0.0f;
    if (x > VIS_TAN_PI_8) {
        x = (x - 1.0f) / (x + 1.0f);
        base = VIS_QUARTER_PI;
    }
    f32 x2 = x * x;
    f32 r = base + x * (1.0f + x2 * (VIS_ATAN_C3 + x2 * (VIS_ATAN_C5 + x2 * (VIS_ATAN_C7 + x2 * VIS_ATAN_C9))));
    if (inv) r = VIS_HALF_PI - r;
    return sign * r;
}

static inline f32 vis_atan2(f32 y, f32 x) {
    if (x > 0.0f) return vis_atan(y / x);
    if (x < 0.0f) return (y >= 0.0f) ? (vis_atan(y / x) + VIS_PI) : (vis_atan(y / x) - VIS_PI);
    if (y > 0.0f) return VIS_HALF_PI;
    if (y < 0.0f) return -VIS_HALF_PI;
    return 0.0f;
}

static inline f32 vis_acos(f32 x) {
    f32 c = f32_clamp(-1.0f, (x == x) ? x : 0.0f, 1.0f);
    return vis_atan2(draw_f32_sqrt(f32_max(0.0f, 1.0f - c * c)), c);
}

static inline f32 vis_tan(f32 rad) {
    f32 s = 0.0f;
    f32 c = 1.0f;
    vis_sincos(rad, &s, &c);
    if (f32_abs(c) < VIS_EPS) c = (c < 0.0f) ? -VIS_EPS : VIS_EPS;
    return vis_clamp_coord(s / c);
}

static inline f32 vis_f32_pow_int(f32 base, i32 exp) {
    if (exp <= 0) return 1.0f;
    if (exp > SVG_POW_MAX_EXP) exp = SVG_POW_MAX_EXP;
    f32 res = 1.0f;
    f32 b = base;
    for (i32 e = exp; e > 0; e >>= 1) {
        if (e & 1) res *= b;
        b *= b;
    }
    return res;
}

/* ---- Shared Fast Canvas Primitives (O(length) Lines, Checkerboard) ---- */

static inline void vis_plot_aa(SwCanvas *c, i32 x, i32 y, Color col, f32 cov) {
    if (x < c->clip.x || x >= c->clip.x + c->clip.w) return;
    if (y < c->clip.y || y >= c->clip.y + c->clip.h) return;
    if (cov <= 0.0f || col.a == 0) return;
    draw_blend_aa_px(&c->pixels[(usize)y * (usize)c->w + (usize)x], col, cov);
}

static inline void vis_draw_line_fast(SwCanvas *c, f32 x0, f32 y0, f32 x1, f32 y1,
                                      f32 thickness, Color col) {
    if (!c || !c->pixels || col.a == 0 || !(thickness > 0.0f) ||
        x0 != x0 || y0 != y0 || x1 != x1 || y1 != y1) return;
    x0 = vis_clamp_coord(x0);
    y0 = vis_clamp_coord(y0);
    x1 = vis_clamp_coord(x1);
    y1 = vis_clamp_coord(y1);
    b32 steep = (f32_abs(y1 - y0) > f32_abs(x1 - x0)) ? 1 : 0;
    f32 u0 = steep ? y0 : x0;
    f32 v0 = steep ? x0 : y0;
    f32 u1 = steep ? y1 : x1;
    f32 v1 = steep ? x1 : y1;
    if (u0 > u1) {
        f32 tu = u0;
        f32 tv = v0;
        u0 = u1;
        v0 = v1;
        u1 = tu;
        v1 = tv;
    }
    f32 du = u1 - u0;
    f32 dv = v1 - v0;
    if (du < VIS_EPS && f32_abs(dv) < VIS_EPS) {
        vis_plot_aa(c, (i32)f32_floor(x0 + VIS_ROUND_HALF), (i32)f32_floor(y0 + VIS_ROUND_HALF), col,
                    f32_min(1.0f, thickness));
        return;
    }
    i32 u_min = steep ? c->clip.y : c->clip.x;
    i32 u_max = steep ? (c->clip.y + c->clip.h - 1) : (c->clip.x + c->clip.w - 1);
    i32 v_min = steep ? c->clip.x : c->clip.y;
    i32 v_max = steep ? (c->clip.x + c->clip.w - 1) : (c->clip.y + c->clip.h - 1);
    f32 slope = dv / f32_max(VIS_EPS, du);
    if (thickness <= VIS_LINE_THIN_MAX) {
        f32 cov_s = f32_min(1.0f, thickness);
        i32 iu0 = i32_max(u_min, (i32)f32_floor(u0));
        i32 iu1 = i32_min(u_max, (i32)f32_ceil(u1));
        for (i32 iu = iu0; iu <= iu1; ++iu) {
            f32 fv = v0 + ((f32)iu - u0) * slope;
            i32 iv = (i32)f32_floor(fv);
            f32 frac = fv - (f32)iv;
            vis_plot_aa(c, steep ? iv : iu, steep ? iu : iv, col, (1.0f - frac) * cov_s);
            vis_plot_aa(c, steep ? (iv + 1) : iu, steep ? iu : (iv + 1), col, frac * cov_s);
        }
        return;
    }
    f32 half_t = f32_min(thickness, VIS_STROKE_MAX_PX) * VIS_ROUND_HALF;
    f32 len2 = f32_max(VIS_EPS, du * du + dv * dv);
    i32 iband = (i32)f32_ceil((half_t + VIS_LINE_AA_PAD) * (draw_f32_sqrt(len2) / f32_max(VIS_EPS, du))) + 1;
    i32 iu0 = i32_max(u_min, (i32)f32_floor(u0 - half_t - VIS_LINE_AA_PAD));
    i32 iu1 = i32_min(u_max, (i32)f32_ceil(u1 + half_t + VIS_LINE_AA_PAD));
    for (i32 iu = iu0; iu <= iu1; ++iu) {
        f32 pu = (f32)iu + VIS_ROUND_HALF;
        f32 cv = v0 + (pu - u0) * slope;
        i32 iv0 = i32_max(v_min, (i32)f32_floor(cv) - iband);
        i32 iv1 = i32_min(v_max, (i32)f32_ceil(cv) + iband);
        for (i32 iv = iv0; iv <= iv1; ++iv) {
            f32 pv = (f32)iv + VIS_ROUND_HALF;
            f32 h = f32_clamp(0.0f, ((pu - u0) * du + (pv - v0) * dv) / len2, 1.0f);
            f32 ru = (pu - u0) - du * h;
            f32 rv = (pv - v0) - dv * h;
            f32 cov = f32_clamp(0.0f, VIS_ROUND_HALF - (draw_f32_sqrt(ru * ru + rv * rv) - half_t), 1.0f);
            if (cov > 0.0f) vis_plot_aa(c, steep ? iv : iu, steep ? iu : iv, col, cov);
        }
    }
}

static inline void vis_draw_checkerboard(SwCanvas *c, Rect r, i32 cell, Color c0, Color c1) {
    if (!c || !c->pixels || r.w <= 0 || r.h <= 0 || cell <= 0) return;
    Rect cr = rect_intersect(r, c->clip);
    if (cr.w <= 0 || cr.h <= 0) return;
    u32 p0 = color_pack_xrgb(c0);
    u32 p1 = color_pack_xrgb(c1);
    for (i32 y = cr.y; y < cr.y + cr.h; ++y) {
        i32 cy = (y - r.y) / cell;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = cr.x; x < cr.x + cr.w; ++x) {
            row[x] = ((((x - r.x) / cell) + cy) & 1) ? p1 : p0;
        }
    }
}

/* ---- CSS Color Parser (#RGB/#RGBA/#RRGGBB/#RRGGBBAA, rgb/rgba, hsl/hsla, 148 Named Colors) ---- */

enum { VIS_NAMED_COLOR_CAP = 22 };

typedef struct {
    char name[VIS_NAMED_COLOR_CAP];
    u32  hex;
} VisNamedColor;

static const VisNamedColor kVisNamedColors[] = {
    { "aliceblue", 0xF0F8FFu }, { "antiquewhite", 0xFAEBD7u }, { "aqua", 0x00FFFFu }, { "aquamarine", 0x7FFFD4u },
    { "azure", 0xF0FFFFu }, { "beige", 0xF5F5DCu }, { "bisque", 0xFFE4C4u }, { "black", 0x000000u },
    { "blanchedalmond", 0xFFEBCDu }, { "blue", 0x0000FFu }, { "blueviolet", 0x8A2BE2u }, { "brown", 0xA52A2Au },
    { "burlywood", 0xDEB887u }, { "cadetblue", 0x5F9EA0u }, { "chartreuse", 0x7FFF00u }, { "chocolate", 0xD2691Eu },
    { "coral", 0xFF7F50u }, { "cornflowerblue", 0x6495EDu }, { "cornsilk", 0xFFF8DCu }, { "crimson", 0xDC143Cu },
    { "cyan", 0x00FFFFu }, { "darkblue", 0x00008Bu }, { "darkcyan", 0x008B8Bu }, { "darkgoldenrod", 0xB8860Bu },
    { "darkgray", 0xA9A9A9u }, { "darkgreen", 0x006400u }, { "darkgrey", 0xA9A9A9u }, { "darkkhaki", 0xBDB76Bu },
    { "darkmagenta", 0x8B008Bu }, { "darkolivegreen", 0x556B2Fu }, { "darkorange", 0xFF8C00u }, { "darkorchid", 0x9932CCu },
    { "darkred", 0x8B0000u }, { "darksalmon", 0xE9967Au }, { "darkseagreen", 0x8FBC8Fu }, { "darkslateblue", 0x483D8Bu },
    { "darkslategray", 0x2F4F4Fu }, { "darkslategrey", 0x2F4F4Fu }, { "darkturquoise", 0x00CED1u }, { "darkviolet", 0x9400D3u },
    { "deeppink", 0xFF1493u }, { "deepskyblue", 0x00BFFFu }, { "dimgray", 0x696969u }, { "dimgrey", 0x696969u },
    { "dodgerblue", 0x1E90FFu }, { "firebrick", 0xB22222u }, { "floralwhite", 0xFFFAF0u }, { "forestgreen", 0x228B22u },
    { "fuchsia", 0xFF00FFu }, { "gainsboro", 0xDCDCDCu }, { "ghostwhite", 0xF8F8FFu }, { "gold", 0xFFD700u },
    { "goldenrod", 0xDAA520u }, { "gray", 0x808080u }, { "green", 0x008000u }, { "greenyellow", 0xADFF2Fu },
    { "grey", 0x808080u }, { "honeydew", 0xF0FFF0u }, { "hotpink", 0xFF69B4u }, { "indianred", 0xCD5C5Cu },
    { "indigo", 0x4B0082u }, { "ivory", 0xFFFFF0u }, { "khaki", 0xF0E68Cu }, { "lavender", 0xE6E6FAu },
    { "lavenderblush", 0xFFF0F5u }, { "lawngreen", 0x7CFC00u }, { "lemonchiffon", 0xFFFACDu }, { "lightblue", 0xADD8E6u },
    { "lightcoral", 0xF08080u }, { "lightcyan", 0xE0FFFFu }, { "lightgoldenrodyellow", 0xFAFAD2u }, { "lightgray", 0xD3D3D3u },
    { "lightgreen", 0x90EE90u }, { "lightgrey", 0xD3D3D3u }, { "lightpink", 0xFFB6C1u }, { "lightsalmon", 0xFFA07Au },
    { "lightseagreen", 0x20B2AAu }, { "lightskyblue", 0x87CEFAu }, { "lightslategray", 0x778899u }, { "lightslategrey", 0x778899u },
    { "lightsteelblue", 0xB0C4DEu }, { "lightyellow", 0xFFFFE0u }, { "lime", 0x00FF00u }, { "limegreen", 0x32CD32u },
    { "linen", 0xFAF0E6u }, { "magenta", 0xFF00FFu }, { "maroon", 0x800000u }, { "mediumaquamarine", 0x66CDAAu },
    { "mediumblue", 0x0000CDu }, { "mediumorchid", 0xBA55D3u }, { "mediumpurple", 0x9370DBu }, { "mediumseagreen", 0x3CB371u },
    { "mediumslateblue", 0x7B68EEu }, { "mediumspringgreen", 0x00FA9Au }, { "mediumturquoise", 0x48D1CCu }, { "mediumvioletred", 0xC71585u },
    { "midnightblue", 0x191970u }, { "mintcream", 0xF5FFFAu }, { "mistyrose", 0xFFE4E1u }, { "moccasin", 0xFFE4B5u },
    { "navajowhite", 0xFFDEADu }, { "navy", 0x000080u }, { "oldlace", 0xFDF5E6u }, { "olive", 0x808000u },
    { "olivedrab", 0x6B8E23u }, { "orange", 0xFFA500u }, { "orangered", 0xFF4500u }, { "orchid", 0xDA70D6u },
    { "palegoldenrod", 0xEEE8AAu }, { "palegreen", 0x98FB98u }, { "paleturquoise", 0xAFEEEEu }, { "palevioletred", 0xDB7093u },
    { "papayawhip", 0xFFEFD5u }, { "peachpuff", 0xFFDAB9u }, { "peru", 0xCD853Fu }, { "pink", 0xFFC0CBu },
    { "plum", 0xDDA0DDu }, { "powderblue", 0xB0E0E6u }, { "purple", 0x800080u }, { "rebeccapurple", 0x663399u },
    { "red", 0xFF0000u }, { "rosybrown", 0xBC8F8Fu }, { "royalblue", 0x4169E1u }, { "saddlebrown", 0x8B4513u },
    { "salmon", 0xFA8072u }, { "sandybrown", 0xF4A460u }, { "seagreen", 0x2E8B57u }, { "seashell", 0xFFF5EEu },
    { "sienna", 0xA0522Du }, { "silver", 0xC0C0C0u }, { "skyblue", 0x87CEEBu }, { "slateblue", 0x6A5ACDu },
    { "slategray", 0x708090u }, { "slategrey", 0x708090u }, { "snow", 0xFFFAFAu }, { "springgreen", 0x00FF7Fu },
    { "steelblue", 0x4682B4u }, { "tan", 0xD2B48Cu }, { "teal", 0x008080u }, { "thistle", 0xD8BFD8u },
    { "tomato", 0xFF6347u }, { "turquoise", 0x40E0D0u }, { "violet", 0xEE82EEu }, { "wheat", 0xF5DEB3u },
    { "white", 0xFFFFFFu }, { "whitesmoke", 0xF5F5F5u }, { "yellow", 0xFFFF00u }, { "yellowgreen", 0x9ACD32u },
};

static inline b32 vis_parse_num_token(Str s, isize *io_pos, f32 *out_val) {
    isize p = *io_pos;
    while (p < s.len && (ascii_is_space(s.data[p]) || s.data[p] == ',')) p++;
    if (p >= s.len) return 0;
    isize start = p;
    if (s.data[p] == '+' || s.data[p] == '-') p++;
    b32 any_dig = 0;
    while (p < s.len && ascii_is_digit(s.data[p])) {
        any_dig = 1;
        p++;
    }
    if (p < s.len && s.data[p] == '.') {
        p++;
        while (p < s.len && ascii_is_digit(s.data[p])) {
            any_dig = 1;
            p++;
        }
    }
    if (!any_dig) return 0;
    if (p < s.len && (s.data[p] == 'e' || s.data[p] == 'E')) {
        isize ep = p + 1;
        if (ep < s.len && (s.data[ep] == '+' || s.data[ep] == '-')) ep++;
        if (ep < s.len && ascii_is_digit(s.data[ep])) {
            while (ep < s.len && ascii_is_digit(s.data[ep])) ep++;
            p = ep;
        }
    }
    f32 v = 0.0f;
    if (!str_parse_f32(str_slice(s, start, p), &v)) return 0;
    *io_pos = p;
    if (out_val) *out_val = v;
    return 1;
}

static inline b32 vis_parse_arc_flag(Str s, isize *io_pos, b32 *out_flag) {
    isize p = *io_pos;
    while (p < s.len && (ascii_is_space(s.data[p]) || s.data[p] == ',')) p++;
    if (p >= s.len) return 0;
    if (s.data[p] == '0' || s.data[p] == '1') {
        if (out_flag) *out_flag = (s.data[p] == '1') ? 1 : 0;
        *io_pos = p + 1;
        return 1;
    }
    return 0;
}

static inline Color vis_hsl_to_rgba(f32 h_deg, f32 s, f32 l, f32 af) {
    f32 h = h_deg - f32_floor(h_deg / VIS_HSL_FULL_DEG) * VIS_HSL_FULL_DEG;
    s = f32_clamp(0.0f, (s == s) ? s : 0.0f, 1.0f);
    l = f32_clamp(0.0f, (l == l) ? l : 0.0f, 1.0f);
    af = f32_clamp(0.0f, (af == af) ? af : 0.0f, 1.0f);
    f32 c = (1.0f - f32_abs(VIS_TWO * l - 1.0f)) * s;
    f32 hp = h / VIS_HSL_SEC_DEG;
    f32 x = c * (1.0f - f32_abs(hp - VIS_TWO * f32_floor(hp * VIS_ROUND_HALF) - 1.0f));
    f32 m = l - c * VIS_ROUND_HALF;
    i32 sec = ((i32)f32_floor(hp)) % SVG_HSL_SECTORS;
    if (sec < 0) sec += SVG_HSL_SECTORS;
    f32 r1 = 0.0f;
    f32 g1 = 0.0f;
    f32 b1 = 0.0f;
    if (sec == SVG_HSL_SEC_0) {
        r1 = c;
        g1 = x;
    } else if (sec == SVG_HSL_SEC_1) {
        r1 = x;
        g1 = c;
    } else if (sec == SVG_HSL_SEC_2) {
        g1 = c;
        b1 = x;
    } else if (sec == SVG_HSL_SEC_3) {
        g1 = x;
        b1 = c;
    } else if (sec == SVG_HSL_SEC_4) {
        r1 = x;
        b1 = c;
    } else {
        r1 = c;
        b1 = x;
    }
    return rgba((u8)i32_clamp(0, (i32)((r1 + m) * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX),
                (u8)i32_clamp(0, (i32)((g1 + m) * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX),
                (u8)i32_clamp(0, (i32)((b1 + m) * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX),
                (u8)i32_clamp(0, (i32)(af * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX));
}

static inline i32 vis_parse_color_args(Str inner, f32 vals[SVG_RGB_ARGS_MAX], b32 is_pct[SVG_RGB_ARGS_MAX],
                                       f32 *out_hue_mul) {
    isize pos = 0;
    i32 cnt = 0;
    if (out_hue_mul) *out_hue_mul = 1.0f;
    while (cnt < SVG_RGB_ARGS_MAX) {
        while (pos < inner.len && (ascii_is_space(inner.data[pos]) || inner.data[pos] == ',' ||
                                   inner.data[pos] == '/')) {
            pos++;
        }
        if (!vis_parse_num_token(inner, &pos, &vals[cnt])) break;
        if (pos < inner.len && inner.data[pos] == '%') {
            is_pct[cnt] = 1;
            pos++;
        } else if (cnt == 0 && out_hue_mul) {
            isize us = pos;
            while (pos < inner.len && ascii_is_alpha(inner.data[pos])) pos++;
            Str u = str_slice(inner, us, pos);
            if (str_eq_nocase(u, STR("rad"))) *out_hue_mul = 1.0f / VIS_DEG_TO_RAD;
            else if (str_eq_nocase(u, STR("grad"))) *out_hue_mul = VIS_HSL_GRAD_DEG;
            else if (str_eq_nocase(u, STR("turn"))) *out_hue_mul = VIS_HSL_FULL_DEG;
        }
        cnt++;
    }
    return cnt;
}

static inline b32 vis_parse_css_color(Str raw, Color *out_col, b32 *out_none) {
    if (out_none) *out_none = 0;
    Str s = str_trim(raw);
    if (s.len <= 0) return 0;
    if (str_eq_nocase(s, STR("none")) || str_eq_nocase(s, STR("transparent"))) {
        if (out_none) *out_none = 1;
        if (out_col) *out_col = rgba(0, 0, 0, 0);
        return 1;
    }
    if (str_eq_nocase(s, STR("currentColor"))) {
        if (out_col) *out_col = rgba(0, 0, 0, RGBA_MAX);
        return 1;
    }
    if (s.data[0] == '#') {
        Str h = str_slice(s, 1, s.len);
        if (h.len != SVG_HEX_SHORT_RGB && h.len != SVG_HEX_SHORT_RGBA &&
            h.len != SVG_HEX_FULL_RGB && h.len != SVG_HEX_FULL_RGBA) return 0;
        i32 d[SVG_HEX_FULL_RGBA];
        for (isize i = 0; i < h.len; ++i) {
            d[i] = str_hex_val(h.data[i]);
            if (d[i] < 0) return 0;
        }
        if (h.len <= SVG_HEX_SHORT_RGBA) {
            i32 a = (h.len == SVG_HEX_SHORT_RGBA) ? d[SVG_HEX_SHORT_RGB] : SVG_HEX_MAX_NIB;
            if (out_col) {
                *out_col = rgba((u8)(d[0] * SVG_NIBBLE_MUL), (u8)(d[1] * SVG_NIBBLE_MUL),
                                (u8)(d[2] * SVG_NIBBLE_MUL), (u8)(a * SVG_NIBBLE_MUL));
            }
        } else {
            u8 a = (h.len == SVG_HEX_FULL_RGBA)
                       ? (u8)((d[SVG_HEX_FULL_RGB] << SVG_NIBBLE_SHIFT) | d[SVG_ARC_ARGS_N]) : (u8)RGBA_MAX;
            if (out_col) {
                *out_col = rgba((u8)((d[0] << SVG_NIBBLE_SHIFT) | d[1]),
                                (u8)((d[2] << SVG_NIBBLE_SHIFT) | d[SVG_HEX_SHORT_RGB]),
                                (u8)((d[SVG_HEX_SHORT_RGBA] << SVG_NIBBLE_SHIFT) | d[SVG_ROUND_CORNER_N]), a);
            }
        }
        return 1;
    }
    b32 is_rgb = str_starts_with_nocase(s, STR("rgb(")) || str_starts_with_nocase(s, STR("rgba("));
    b32 is_hsl = str_starts_with_nocase(s, STR("hsl(")) || str_starts_with_nocase(s, STR("hsla("));
    if (is_rgb || is_hsl) {
        isize open = str_find(s, STR("("));
        isize close = str_find(s, STR(")"));
        if (open < 0 || close <= open) return 0;
        f32 vals[SVG_RGB_ARGS_MAX] = { 0.0f, 0.0f, 0.0f, 1.0f };
        b32 is_pct[SVG_RGB_ARGS_MAX] = { 0, 0, 0, 0 };
        f32 hmul = 1.0f;
        i32 cnt = vis_parse_color_args(str_slice(s, open + 1, close), vals, is_pct, is_hsl ? &hmul : 0);
        if (cnt < SVG_HEX_SHORT_RGB) return 0;
        f32 af = (cnt >= SVG_RGB_ARGS_MAX)
                     ? (is_pct[SVG_HEX_SHORT_RGB] ? (vals[SVG_HEX_SHORT_RGB] / VIS_PCT_DIV) : vals[SVG_HEX_SHORT_RGB])
                     : 1.0f;
        af = f32_clamp(0.0f, (af == af) ? af : 0.0f, 1.0f);
        if (is_hsl) {
            f32 sv = (is_pct[1] || vals[1] > 1.0f) ? (vals[1] / VIS_PCT_DIV) : vals[1];
            f32 lv = (is_pct[2] || vals[2] > 1.0f) ? (vals[2] / VIS_PCT_DIV) : vals[2];
            if (out_col) *out_col = vis_hsl_to_rgba(vals[0] * hmul, sv, lv, af);
            return 1;
        }
        u8 ch[SVG_HEX_SHORT_RGB];
        for (i32 i = 0; i < SVG_HEX_SHORT_RGB; ++i) {
            f32 v = is_pct[i] ? (vals[i] * VIS_PCT_SCALE) : vals[i];
            ch[i] = (u8)i32_clamp(0, (i32)(f32_clamp(0.0f, (v == v) ? v : 0.0f, VIS_RGBA_MAX_F) + VIS_ROUND_HALF),
                                  RGBA_MAX);
        }
        if (out_col) {
            *out_col = rgba(ch[0], ch[1], ch[2],
                            (u8)i32_clamp(0, (i32)(af * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX));
        }
        return 1;
    }
    for (isize i = 0; i < countof(kVisNamedColors); ++i) {
        if (str_eq_nocase(s, str_from_cstr(kVisNamedColors[i].name))) {
            if (out_col) *out_col = rgb_hex(kVisNamedColors[i].hex);
            return 1;
        }
    }
    return 0;
}

static inline b32 vis_parse_url_id(Str raw, Str *out_id, Str *out_fallback) {
    Str s = str_trim(raw);
    if (!str_starts_with_nocase(s, STR("url("))) return 0;
    isize open = str_find(s, STR("("));
    isize close = str_find(s, STR(")"));
    if (open < 0 || close <= open) return 0;
    Str inner = str_trim(str_slice(s, open + 1, close));
    if (inner.len >= 2 && ((inner.data[0] == '\'' && inner.data[inner.len - 1] == '\'') ||
                           (inner.data[0] == '"' && inner.data[inner.len - 1] == '"'))) {
        inner = str_trim(str_slice(inner, 1, inner.len - 1));
    }
    if (inner.len < 2 || inner.data[0] != '#') return 0;
    if (out_id) *out_id = str_slice(inner, 1, inner.len);
    if (out_fallback) *out_fallback = str_trim(str_slice(s, close + 1, s.len));
    return 1;
}

/* ---- Shared Vector, Gradient, Style & Cached Document Types ---- */

typedef struct {
    f32           zoom;          /* 1.0f = fit to viewport */
    f32           pan_x;         /* viewport px offset from fitted center */
    f32           pan_y;
    NoteSvgBgMode bg_mode;
    u32           custom_bg_rgb; /* 0xRRGGBB */
    b32           dark_theme;
} NoteSvgViewOpts;

typedef struct {
    f32 vb_w;
    f32 vb_h;
    i32 shape_count;
    i32 seg_count;
    b32 was_capped;
    b32 has_svg;
    f32 fit_scale;
    b32 has_doc_bg;
    u32 doc_bg_rgb;
} NoteSvgStats;

typedef struct { f32 a, b, c, d, e, f; } SvgMat;
typedef struct { f32 x0, y0, x1, y1; u8 kind; } SvgSeg;

typedef struct {
    f32   offset;
    Color col;
} SvgGradStop;

typedef struct {
    char        id[SVG_ID_CAP];
    u8          kind;
    u8          units;
    f32         x1, y1, x2, y2;
    f32         cx, cy, r;
    i32         stop_count;
    SvgGradStop stops[SVG_MAX_GRAD_STOPS];
} SvgGradient;

typedef struct {
    u8  kind;
    Str tag_sel;
    Str sel;
    Str decls;
} SvgCssRule;

typedef struct {
    char  id[SVG_ID_CAP];
    isize start_off;
    isize end_off;
} SvgDefSlice;

typedef struct {
    SvgMat mat;
    Color  fill;
    Color  stroke;
    Color  color;
    b32    has_fill;
    b32    has_stroke;
    b32    fill_cur_col;
    b32    stroke_cur_col;
    b32    hidden;
    i32      fill_rule;
    SvgGradH fill_grad;
    SvgGradH stroke_grad;
    f32      stroke_w;
    f32      opacity;
    f32      fill_op;
    f32      stroke_op;
    f32      font_size;
    i32      text_anchor;
    u8       text_baseline;
    u8       font_flags;
} SvgStyle;

enum {
    SVG_SHAPE_F_HAS_FILL   = 1u << 0,
    SVG_SHAPE_F_HAS_STROKE = 1u << 1,
    SVG_SHAPE_F_EVENODD    = 1u << 2,
};

typedef struct {
    u16      seg_start;
    u16      seg_count;
    Color    fill;
    Color    stroke;
    SvgGradH fill_grad;
    u8       flags;
    f32      stroke_w;
    f32      bx0, by0, bx1, by1;
} SvgShape;
BASE_STATIC_ASSERT(sizeof(SvgShape) <= 36, "SvgShape compact");

typedef struct {
    f32   x, y, font_size;
    i32   anchor;
    u8    baseline;
    u8    font_style;
    Color col;
    Str   text;
} SvgTextItem;

typedef struct NoteSvgDoc NoteSvgDoc;
struct NoteSvgDoc {
    Arena        arena;
    SvgShape    *shapes;
    SvgSeg      *segs;
    SvgTextItem *texts;
    SvgGradient *grads;
    i32          shape_count;
    i32          seg_count;
    i32          text_count;
    i32          grad_count;
    f32          vb_x, vb_y, vb_w, vb_h;
    b32          has_svg;
    b32          was_capped;
    b32          has_doc_bg;
    u32          doc_bg_rgb;
};

/* ---- Affine Transform & Geometry Emitters ---- */

static inline SvgMat svg_mat_ident(void) {
    return (SvgMat){ 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
}

static inline SvgMat svg_mat_mul(SvgMat p, SvgMat c) {
    return (SvgMat){
        p.a * c.a + p.c * c.b, p.b * c.a + p.d * c.b,
        p.a * c.c + p.c * c.d, p.b * c.c + p.d * c.d,
        p.a * c.e + p.c * c.f + p.e, p.b * c.e + p.d * c.f + p.f
    };
}

static inline void svg_mat_pt(SvgMat m, f32 x, f32 y, f32 *ox, f32 *oy) {
    *ox = m.a * x + m.c * y + m.e;
    *oy = m.b * x + m.d * y + m.f;
}

static inline f32 svg_mat_scale_est(SvgMat m) {
    return (draw_f32_sqrt(m.a * m.a + m.b * m.b) + draw_f32_sqrt(m.c * m.c + m.d * m.d)) * VIS_ROUND_HALF;
}

static inline void vis_push_seg(SvgSeg *out, i32 *io_cnt, i32 max_cnt, b32 *io_cap,
                                SvgMat m, f32 x0, f32 y0, f32 x1, f32 y1, u8 kind) {
    if (*io_cnt >= max_cnt) {
        if (io_cap) *io_cap = 1;
        return;
    }
    SvgSeg *sg = &out[(*io_cnt)++];
    svg_mat_pt(m, x0, y0, &sg->x0, &sg->y0);
    svg_mat_pt(m, x1, y1, &sg->x1, &sg->y1);
    sg->kind = kind;
}

static inline void vis_emit_ellipse_segs(SvgSeg *out, i32 *io_cnt, i32 max_cnt, b32 *io_cap,
                                         SvgMat m, f32 cx, f32 cy, f32 rx, f32 ry, i32 steps) {
    f32 px = cx + rx;
    f32 py = cy;
    for (i32 i = 1; i <= steps; ++i) {
        f32 sn = 0.0f;
        f32 cs = 1.0f;
        vis_sincos((f32)i * VIS_TWO_PI / (f32)steps, &sn, &cs);
        f32 nx = cx + cs * rx;
        f32 ny = cy + sn * ry;
        vis_push_seg(out, io_cnt, max_cnt, io_cap, m, px, py, nx, ny, SVG_SEG_NORMAL);
        px = nx;
        py = ny;
    }
}

static inline void vis_emit_rrect_segs(SvgSeg *out, i32 *io_cnt, i32 max_cnt, b32 *io_cap,
                                       SvgMat m, f32 x, f32 y, f32 w, f32 h,
                                       f32 rx, f32 ry, i32 corner_steps) {
    if (rx <= 0.0f && ry <= 0.0f) {
        vis_push_seg(out, io_cnt, max_cnt, io_cap, m, x, y, x + w, y, SVG_SEG_NORMAL);
        vis_push_seg(out, io_cnt, max_cnt, io_cap, m, x + w, y, x + w, y + h, SVG_SEG_NORMAL);
        vis_push_seg(out, io_cnt, max_cnt, io_cap, m, x + w, y + h, x, y + h, SVG_SEG_NORMAL);
        vis_push_seg(out, io_cnt, max_cnt, io_cap, m, x, y + h, x, y, SVG_SEG_CLOSE_BOTH);
        return;
    }
    if (rx <= 0.0f) rx = ry;
    if (ry <= 0.0f) ry = rx;
    rx = f32_min(rx, w * VIS_ROUND_HALF);
    ry = f32_min(ry, h * VIS_ROUND_HALF);
    f32 cxs[SVG_HEX_SHORT_RGBA] = { x + w - rx, x + w - rx, x + rx, x + rx };
    f32 cys[SVG_HEX_SHORT_RGBA] = { y + ry, y + h - ry, y + h - ry, y + ry };
    f32 a0s[SVG_HEX_SHORT_RGBA] = { -VIS_HALF_PI, 0.0f, VIS_HALF_PI, VIS_PI };
    f32 fx = x + rx;
    f32 fy = y;
    f32 px = fx;
    f32 py = fy;
    for (i32 q = 0; q < SVG_HEX_SHORT_RGBA; ++q) {
        for (i32 k = 0; k <= corner_steps; ++k) {
            f32 sn = 0.0f;
            f32 cs = 1.0f;
            vis_sincos(a0s[q] + VIS_HALF_PI * ((f32)k / (f32)corner_steps), &sn, &cs);
            f32 nx = cxs[q] + cs * rx;
            f32 ny = cys[q] + sn * ry;
            if (f32_abs(nx - px) > VIS_EPS || f32_abs(ny - py) > VIS_EPS) {
                vis_push_seg(out, io_cnt, max_cnt, io_cap, m, px, py, nx, ny, SVG_SEG_NORMAL);
                px = nx;
                py = ny;
            }
        }
    }
    vis_push_seg(out, io_cnt, max_cnt, io_cap, m, px, py, fx, fy, SVG_SEG_CLOSE_BOTH);
}

/* W3C SVG F.6.5 Endpoint-to-Center Elliptical Arc Tessellation (~16 segments per 90 deg) */

static inline f32 vis_vec_angle(f32 ux, f32 uy, f32 vx, f32 vy) {
    f32 dot = ux * vx + uy * vy;
    f32 len = draw_f32_sqrt((ux * ux + uy * uy) * (vx * vx + vy * vy));
    f32 ang = (len > VIS_EPS) ? vis_acos(dot / len) : 0.0f;
    return (ux * vy - uy * vx < 0.0f) ? -ang : ang;
}

static inline void vis_emit_arc_segs(SvgSeg *out, i32 *io_cnt, i32 max_cnt, b32 *io_cap,
                                     SvgMat m, f32 x1, f32 y1, f32 rx, f32 ry,
                                     f32 phi_deg, b32 large_arc, b32 sweep, f32 x2, f32 y2) {
    if (f32_abs(x1 - x2) < VIS_EPS && f32_abs(y1 - y2) < VIS_EPS) return;
    rx = f32_abs(rx);
    ry = f32_abs(ry);
    if (rx < VIS_EPS || ry < VIS_EPS) {
        vis_push_seg(out, io_cnt, max_cnt, io_cap, m, x1, y1, x2, y2, SVG_SEG_NORMAL);
        return;
    }
    f32 sin_p = 0.0f;
    f32 cos_p = 1.0f;
    vis_sincos(phi_deg * VIS_DEG_TO_RAD, &sin_p, &cos_p);
    f32 dx2 = (x1 - x2) * VIS_ROUND_HALF;
    f32 dy2 = (y1 - y2) * VIS_ROUND_HALF;
    f32 x1p = cos_p * dx2 + sin_p * dy2;
    f32 y1p = -sin_p * dx2 + cos_p * dy2;
    f32 rx2 = rx * rx;
    f32 ry2 = ry * ry;
    f32 x1p2 = x1p * x1p;
    f32 y1p2 = y1p * y1p;
    f32 lam = x1p2 / rx2 + y1p2 / ry2;
    if (lam > 1.0f) {
        f32 sc = draw_f32_sqrt(lam);
        rx *= sc;
        ry *= sc;
        rx2 = rx * rx;
        ry2 = ry * ry;
    }
    f32 num = rx2 * ry2 - rx2 * y1p2 - ry2 * x1p2;
    f32 den = rx2 * y1p2 + ry2 * x1p2;
    f32 sq = (den > VIS_EPS) ? draw_f32_sqrt(f32_max(0.0f, num / den)) : 0.0f;
    if (large_arc == sweep) sq = -sq;
    f32 cxp = sq * (rx * y1p / ry);
    f32 cyp = -sq * (ry * x1p / rx);
    f32 cx = cos_p * cxp - sin_p * cyp + (x1 + x2) * VIS_ROUND_HALF;
    f32 cy = sin_p * cxp + cos_p * cyp + (y1 + y2) * VIS_ROUND_HALF;

    f32 vx1 = (x1p - cxp) / rx;
    f32 vy1 = (y1p - cyp) / ry;
    f32 vx2 = (-x1p - cxp) / rx;
    f32 vy2 = (-y1p - cyp) / ry;
    f32 theta1 = vis_vec_angle(1.0f, 0.0f, vx1, vy1);
    f32 dtheta = vis_vec_angle(vx1, vy1, vx2, vy2);
    if (!sweep && dtheta > 0.0f) dtheta -= VIS_TWO_PI;
    else if (sweep && dtheta < 0.0f) dtheta += VIS_TWO_PI;

    i32 steps = (i32)f32_ceil((f32_abs(dtheta) / VIS_HALF_PI) * (f32)SVG_ARC_SEGS_PER_90);
    steps = i32_clamp(1, steps, SVG_ARC_MAX_SEGS);
    f32 px = x1;
    f32 py = y1;
    for (i32 i = 1; i <= steps; ++i) {
        f32 nx = x2;
        f32 ny = y2;
        if (i < steps) {
            f32 sa = 0.0f;
            f32 ca = 1.0f;
            vis_sincos(theta1 + dtheta * ((f32)i / (f32)steps), &sa, &ca);
            f32 ex = rx * ca;
            f32 ey = ry * sa;
            nx = cx + cos_p * ex - sin_p * ey;
            ny = cy + sin_p * ex + cos_p * ey;
        }
        vis_push_seg(out, io_cnt, max_cnt, io_cap, m, px, py, nx, ny, SVG_SEG_NORMAL);
        px = nx;
        py = ny;
    }
}

/* ---- Gradient Evaluation & 4x Vertical Supersampled AA Scanline Rasterizers ---- */

static inline Color svg_eval_grad_t(const SvgGradient *g, f32 t) {
    if (!g || g->stop_count <= 0) return rgba(0, 0, 0, 0);
    if (g->stop_count == 1 || t <= g->stops[0].offset) return g->stops[0].col;
    i32 last = g->stop_count - 1;
    if (t >= g->stops[last].offset) return g->stops[last].col;
    for (i32 i = 0; i < last; ++i) {
        if (t <= g->stops[i + 1].offset) {
            f32 span = g->stops[i + 1].offset - g->stops[i].offset;
            f32 k = (span > VIS_EPS) ? ((t - g->stops[i].offset) / span) : 1.0f;
            Color a = g->stops[i].col;
            Color b = g->stops[i + 1].col;
            return rgba((u8)((f32)a.r + ((f32)b.r - (f32)a.r) * k + VIS_ROUND_HALF),
                        (u8)((f32)a.g + ((f32)b.g - (f32)a.g) * k + VIS_ROUND_HALF),
                        (u8)((f32)a.b + ((f32)b.b - (f32)a.b) * k + VIS_ROUND_HALF),
                        (u8)((f32)a.a + ((f32)b.a - (f32)a.a) * k + VIS_ROUND_HALF));
        }
    }
    return g->stops[last].col;
}

/* Legacy compatible even-odd polygon fill (used by note_dot_preview.h). */
static void vis_fill_segs_evenodd(SwCanvas *c, const SvgSeg *segs, i32 count,
                                  f32 scale, f32 off_x, f32 off_y, Color col, f32 *xs_buf) {
    if (!c || !c->pixels || count <= 0 || col.a == 0 ||
        scale != scale || off_x != off_x || off_y != off_y) return;
    f32 min_y = (f32)c->h;
    f32 max_y = 0.0f;
    for (i32 i = 0; i < count; ++i) {
        f32 y0 = vis_clamp_coord(segs[i].y0 * scale + off_y);
        f32 y1 = vis_clamp_coord(segs[i].y1 * scale + off_y);
        min_y = f32_min(min_y, f32_min(y0, y1));
        max_y = f32_max(max_y, f32_max(y0, y1));
    }
    i32 iy0 = i32_max(c->clip.y, (i32)f32_floor(vis_clamp_coord(min_y)));
    i32 iy1 = i32_min(c->clip.y + c->clip.h - 1, (i32)f32_ceil(vis_clamp_coord(max_y)));
    if (iy0 > iy1) return;

    u32 solid = color_pack_xrgb(col);
    u32 s_rb = ((u32)col.r << DRAW_SHIFT_R) | (u32)col.b;
    i32 cx0 = c->clip.x;
    i32 cx1 = c->clip.x + c->clip.w;
    for (i32 y = iy0; y <= iy1; ++y) {
        f32 py = (f32)y + VIS_ROUND_HALF;
        i32 nx = 0;
        for (i32 i = 0; i < count && nx < SVG_SCAN_X_CAP; ++i) {
            f32 y0 = segs[i].y0 * scale + off_y;
            f32 y1 = segs[i].y1 * scale + off_y;
            if ((y0 <= py && y1 > py) || (y1 <= py && y0 > py)) {
                f32 x0 = segs[i].x0 * scale + off_x;
                f32 x1 = segs[i].x1 * scale + off_x;
                f32 ix = vis_clamp_coord(x0 + (py - y0) * (x1 - x0) / (y1 - y0));
                i32 j = nx++;
                while (j > 0 && xs_buf[j - 1] > ix) {
                    xs_buf[j] = xs_buf[j - 1];
                    j--;
                }
                xs_buf[j] = ix;
            }
        }
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 k = 0; k + 1 < nx; k += 2) {
            i32 x0 = i32_max(cx0, (i32)f32_ceil(xs_buf[k] - VIS_ROUND_HALF));
            i32 x1 = i32_min(cx1, (i32)f32_ceil(xs_buf[k + 1] - VIS_ROUND_HALF));
            if (x1 <= x0) continue;
            if (col.a == RGBA_MAX) {
                fill_u32_span(row + x0, (usize)(x1 - x0), solid);
            } else {
                for (i32 x = x0; x < x1; ++x) row[x] = blend_xrgb_rb(row[x], s_rb, col.g, col.a);
            }
        }
    }
}

/* ---- Scaled Glyph Blitters (Unbounded Zoom-In Bilinear & Zoom-Out Box Filter) ---- */

static inline u32 svg_glyph_sample(const OS_Glyph *g, i32 x, i32 y) {
    if (x < 0 || x >= g->w || y < 0 || y >= g->h) return 0u;
    if (g->format == OS_GLYPH_SUBPX_RGB || g->format == OS_GLYPH_SUBPX_BGR) {
        const u8 *p = g->alpha + ((usize)y * (usize)g->w + (usize)x) * OS_FONT_SUBPX_CH;
        return ((u32)p[0] + (u32)p[1] + (u32)p[2] + 1u) / OS_FONT_SUBPX_CH;
    }
    return (u32)g->alpha[(usize)y * (usize)g->w + (usize)x];
}

static void svg_blit_glyph_up(SwCanvas *dst, const OS_Glyph *g, f32 gx0, f32 gy0,
                              f32 ratio, Color col, u32 solid) {
    if (!g || !g->alpha || g->w <= 0 || g->h <= 0 || !(ratio > 0.0f)) return;
    f32 inv_r = 1.0f / ratio;
    i32 dx0 = i32_max(dst->clip.x, (i32)f32_floor(gx0 - 1.0f));
    i32 dx1 = i32_min(dst->clip.x + dst->clip.w, (i32)f32_ceil(gx0 + (f32)g->w * ratio + 1.0f));
    i32 dy0 = i32_max(dst->clip.y, (i32)f32_floor(gy0 - 1.0f));
    i32 dy1 = i32_min(dst->clip.y + dst->clip.h, (i32)f32_ceil(gy0 + (f32)g->h * ratio + 1.0f));
    if (dx0 >= dx1 || dy0 >= dy1) return;
    canvas_note_dirty_y(dst, dy0);
    u32 round_bilin = (u32)SVG_AA_HALF_COV << SVG_AA_SHIFT;
    for (i32 dy = dy0; dy < dy1; ++dy) {
        f32 sy = ((f32)dy + VIS_ROUND_HALF - gy0) * inv_r - VIS_ROUND_HALF;
        i32 iy0 = (i32)f32_floor(sy);
        if (iy0 + 1 < 0 || iy0 >= g->h) continue;
        u32 wy1 = (u32)i32_clamp(0, (i32)((sy - (f32)iy0) * (f32)SVG_AA_FULL_COV + VIS_ROUND_HALF), SVG_AA_FULL_COV);
        u32 wy0 = (u32)SVG_AA_FULL_COV - wy1;
        u32 *drow = dst->pixels + (usize)dy * (usize)dst->w;
        for (i32 dx = dx0; dx < dx1; ++dx) {
            f32 sx = ((f32)dx + VIS_ROUND_HALF - gx0) * inv_r - VIS_ROUND_HALF;
            i32 ix0 = (i32)f32_floor(sx);
            if (ix0 + 1 < 0 || ix0 >= g->w) continue;
            u32 wx1 = (u32)i32_clamp(0, (i32)((sx - (f32)ix0) * (f32)SVG_AA_FULL_COV + VIS_ROUND_HALF), SVG_AA_FULL_COV);
            u32 wx0 = (u32)SVG_AA_FULL_COV - wx1;
            u32 top = svg_glyph_sample(g, ix0, iy0) * wx0 + svg_glyph_sample(g, ix0 + 1, iy0) * wx1;
            u32 bot = svg_glyph_sample(g, ix0, iy0 + 1) * wx0 + svg_glyph_sample(g, ix0 + 1, iy0 + 1) * wx1;
            u32 cov = (top * wy0 + bot * wy1 + round_bilin) >> (SVG_AA_SHIFT * 2);
            if (cov > 0u) {
                u32 a = (((u32)col.a * cov + SWAR_ROUND) * DRAW_DIV255_MUL) >> DRAW_SHIFT_R;
                if (a >= (u32)RGBA_MAX) drow[dx] = solid;
                else if (a > 0u) drow[dx] = blend_xrgb(drow[dx], col.r, col.g, col.b, a);
            }
        }
    }
}

static void svg_blit_glyph_down(SwCanvas *dst, const OS_Glyph *g, f32 gx0, f32 gy0,
                                f32 ratio, Color col, u32 solid) {
    if (!g || !g->alpha || g->w <= 0 || g->h <= 0 || !(ratio > 0.0f)) return;
    f32 inv_r = 1.0f / ratio;
    i32 dx0 = i32_max(dst->clip.x, (i32)f32_floor(gx0));
    i32 dx1 = i32_min(dst->clip.x + dst->clip.w, (i32)f32_ceil(gx0 + (f32)g->w * ratio));
    i32 dy0 = i32_max(dst->clip.y, (i32)f32_floor(gy0));
    i32 dy1 = i32_min(dst->clip.y + dst->clip.h, (i32)f32_ceil(gy0 + (f32)g->h * ratio));
    if (dx0 >= dx1 || dy0 >= dy1) return;
    canvas_note_dirty_y(dst, dy0);
    for (i32 dy = dy0; dy < dy1; ++dy) {
        i32 sy0 = i32_clamp(0, (i32)f32_floor(((f32)dy - gy0) * inv_r), g->h - 1);
        i32 sy1 = i32_clamp(sy0 + 1, (i32)f32_ceil(((f32)(dy + 1) - gy0) * inv_r), g->h);
        u32 *drow = dst->pixels + (usize)dy * (usize)dst->w;
        for (i32 dx = dx0; dx < dx1; ++dx) {
            i32 sx0 = i32_clamp(0, (i32)f32_floor(((f32)dx - gx0) * inv_r), g->w - 1);
            i32 sx1 = i32_clamp(sx0 + 1, (i32)f32_ceil(((f32)(dx + 1) - gx0) * inv_r), g->w);
            u32 sum = 0u;
            u32 cnt = 0u;
            for (i32 sy = sy0; sy < sy1; ++sy) {
                for (i32 sx = sx0; sx < sx1; ++sx) {
                    sum += svg_glyph_sample(g, sx, sy);
                    cnt++;
                }
            }
            u32 cov = (cnt > 0u) ? (sum / cnt) : 0u;
            if (cov > 0u) {
                u32 a = (((u32)col.a * cov + SWAR_ROUND) * DRAW_DIV255_MUL) >> DRAW_SHIFT_R;
                if (a >= (u32)RGBA_MAX) drow[dx] = solid;
                else if (a > 0u) drow[dx] = blend_xrgb(drow[dx], col.r, col.g, col.b, a);
            }
        }
    }
}

