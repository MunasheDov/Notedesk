#pragma once

/*
 * app/note_svg_preview.h — Pure-C11 Bounded SVG Vector Rasterizer & Shared Visual Math/Color Helpers.
 *
 * Parses <svg>, <g>, <rect>, <circle>, <ellipse>, <line>, <polyline>, <polygon>, <path>, <text>
 * with affine transforms, CSS colors, inline styles, 8-step Bezier flattening, even-odd scanline
 * polygon fill, fast O(length) anti-aliased strokes, and hard complexity caps.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_draw.h"
#include "base/base_xml.h"

enum {
    SVG_MAX_SHAPES      = 2048,  SVG_MAX_PATH_SEGS  = 32768, SVG_MAX_TEXTS       = 256,
    SVG_MAX_INPUT       = 2 * 1024 * 1024,                   SVG_MAX_DEPTH       = 16,
    SVG_BEZIER_STEPS    = 8,     SVG_CIRCLE_SEGS    = 36,    SVG_ROUND_CORNER_N  = 5,
    SVG_SCAN_X_CAP      = 512,   SVG_CHECK_CELL     = 12,    SVG_FIT_PAD_PX      = 16,
    SVG_DEF_W           = 300,   SVG_DEF_H          = 150,   SVG_HEX_SHORT_RGB   = 3,
    SVG_HEX_SHORT_RGBA  = 4,     SVG_HEX_FULL_RGB   = 6,     SVG_HEX_FULL_RGBA   = 8,
    SVG_HEX_MAX_NIB     = 15,    SVG_NIBBLE_MUL     = 17,    SVG_NIBBLE_SHIFT    = 4,
    SVG_RGB_ARGS_MAX    = 4,     SVG_MAT_ARGS_MAX   = 6,     SVG_ARC_ARGS_N      = 7,
    SVG_TEXT_ANCH_START = 0,     SVG_TEXT_ANCH_MID  = 1,     SVG_TEXT_ANCH_END   = 2,
    SVG_SEG_NORMAL      = 0,     SVG_SEG_CLOSE_BOTH = 1,     SVG_SEG_CLOSE_FILL  = 2,
    SVG_FONT_MIN_PX     = 8,     SVG_FONT_MAX_PX    = 44,    SVG_FONT_DEF_PX     = 14,
    SVG_POW_MAX_EXP     = 256,   SVG_CHECK_LIGHT_A  = 236,   SVG_CHECK_LIGHT_B   = 222,
    SVG_CHECK_DARK_A    = 44,    SVG_CHECK_DARK_B   = 36,    SVG_MAT_E_IDX       = 4,
    SVG_MAT_F_IDX       = 5,     SVG_MAX_STYLE_PROPS = 64,
};

static const f32 VIS_PI = 3.14159265f, VIS_TWO_PI = 6.28318531f, VIS_HALF_PI = 1.57079633f, VIS_INV_TWO_PI = 0.15915494f;
static const f32 VIS_DEG_TO_RAD = 0.01745329f, VIS_EPS = 0.0001f, VIS_PCT_SCALE = 2.55f, VIS_PCT_DIV = 100.0f;
static const f32 VIS_SIN_C3 = -0.16666667f, VIS_SIN_C5 = 0.00833333f, VIS_SIN_C7 = -0.00019841f;
static const f32 VIS_COS_C2 = -0.5f, VIS_COS_C4 = 0.04166667f, VIS_COS_C6 = -0.00138889f;
static const f32 VIS_LINE_THIN_MAX = 1.35f, VIS_LINE_AA_PAD = 1.5f, VIS_STROKE_MAX_PX = 32.0f, VIS_COORD_MAX = 16384.0f;
static const f32 VIS_TWO = 2.0f, VIS_CUBIC_THREE = 3.0f, VIS_ROUND_HALF = 0.5f, VIS_RGBA_MAX_F = 255.0f;

static inline f32 vis_clamp_coord(f32 v) { return (v == v) ? f32_clamp(-VIS_COORD_MAX, v, VIS_COORD_MAX) : 0.0f; }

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

/* ---- Shared Fast Canvas Primitives (O(length) Lines, Checkerboard, Even-Odd Fill) ---- */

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
    f32 u0 = steep ? y0 : x0, v0 = steep ? x0 : y0, u1 = steep ? y1 : x1, v1 = steep ? x1 : y1;
    if (u0 > u1) {
        f32 tu = u0, tv = v0;
        u0 = u1;
        v0 = v1;
        u1 = tu;
        v1 = tv;
    }
    f32 du = u1 - u0, dv = v1 - v0;
    if (du < VIS_EPS && f32_abs(dv) < VIS_EPS) {
        vis_plot_aa(c, (i32)f32_floor(x0 + VIS_ROUND_HALF), (i32)f32_floor(y0 + VIS_ROUND_HALF), col, 1.0f);
        return;
    }
    i32 u_min = steep ? c->clip.y : c->clip.x;
    i32 u_max = steep ? (c->clip.y + c->clip.h - 1) : (c->clip.x + c->clip.w - 1);
    i32 v_min = steep ? c->clip.x : c->clip.y;
    i32 v_max = steep ? (c->clip.x + c->clip.w - 1) : (c->clip.y + c->clip.h - 1);
    f32 slope = dv / f32_max(VIS_EPS, du);
    if (thickness <= VIS_LINE_THIN_MAX) {
        f32 cov_s = f32_min(1.0f, thickness);
        i32 iu0 = i32_max(u_min, (i32)f32_floor(u0)), iu1 = i32_min(u_max, (i32)f32_ceil(u1));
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
        f32 pu = (f32)iu + VIS_ROUND_HALF, cv = v0 + (pu - u0) * slope;
        i32 iv0 = i32_max(v_min, (i32)f32_floor(cv) - iband);
        i32 iv1 = i32_min(v_max, (i32)f32_ceil(cv) + iband);
        for (i32 iv = iv0; iv <= iv1; ++iv) {
            f32 pv = (f32)iv + VIS_ROUND_HALF;
            f32 h = f32_clamp(0.0f, ((pu - u0) * du + (pv - v0) * dv) / len2, 1.0f);
            f32 ru = (pu - u0) - du * h, rv = (pv - v0) - dv * h;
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

/* ---- CSS Color Parser (#RGB, #RRGGBB, rgb(), rgba(), none, 42 named colors) ---- */

typedef struct {
    const char *name;
    u32         hex;
} VisNamedColor;

static const VisNamedColor kVisNamedColors[] = {
    { "black", 0x000000u }, { "white", 0xFFFFFFu }, { "red", 0xFF0000u }, { "green", 0x008000u },
    { "blue", 0x0000FFu }, { "yellow", 0xFFFF00u }, { "cyan", 0x00FFFFu }, { "aqua", 0x00FFFFu },
    { "magenta", 0xFF00FFu }, { "fuchsia", 0xFF00FFu }, { "gray", 0x808080u }, { "grey", 0x808080u },
    { "silver", 0xC0C0C0u }, { "darkgray", 0xA9A9A9u }, { "lightgray", 0xD3D3D3u }, { "maroon", 0x800000u },
    { "olive", 0x808000u }, { "lime", 0x00FF00u }, { "teal", 0x008080u }, { "navy", 0x000080u },
    { "purple", 0x800080u }, { "orange", 0xFFA500u }, { "pink", 0xFFC0CBu }, { "brown", 0xA52A2Au },
    { "gold", 0xFFD700u }, { "coral", 0xFF7F50u }, { "crimson", 0xDC143Cu }, { "indigo", 0x4B0082u },
    { "violet", 0xEE82EEu }, { "turquoise", 0x40E0D0u }, { "skyblue", 0x87CEEBu }, { "steelblue", 0x4682B4u },
    { "slategray", 0x708090u }, { "darkblue", 0x00008Bu }, { "darkgreen", 0x006400u }, { "darkred", 0x8B0000u },
    { "salmon", 0xFA8072u }, { "tomato", 0xFF6347u }, { "khaki", 0xF0E68Cu }, { "beige", 0xF5F5DCu },
    { "lightblue", 0xADD8E6u }, { "lightgreen", 0x90EE90u },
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
            if (out_col) *out_col = rgba((u8)(d[0] * SVG_NIBBLE_MUL), (u8)(d[1] * SVG_NIBBLE_MUL),
                                         (u8)(d[2] * SVG_NIBBLE_MUL), (u8)(a * SVG_NIBBLE_MUL));
        } else {
            u8 a = (h.len == SVG_HEX_FULL_RGBA)
                       ? (u8)((d[SVG_HEX_FULL_RGB] << SVG_NIBBLE_SHIFT) | d[SVG_ARC_ARGS_N]) : (u8)RGBA_MAX;
            if (out_col) *out_col = rgba((u8)((d[0] << SVG_NIBBLE_SHIFT) | d[1]),
                                         (u8)((d[2] << SVG_NIBBLE_SHIFT) | d[SVG_HEX_SHORT_RGB]),
                                         (u8)((d[SVG_HEX_SHORT_RGBA] << SVG_NIBBLE_SHIFT) | d[SVG_ROUND_CORNER_N]), a);
        }
        return 1;
    }
    if (str_starts_with_nocase(s, STR("rgb(")) || str_starts_with_nocase(s, STR("rgba("))) {
        isize open = str_find(s, STR("(")), close = str_find(s, STR(")"));
        if (open < 0 || close <= open) return 0;
        Str inner = str_slice(s, open + 1, close);
        f32 vals[SVG_RGB_ARGS_MAX] = { 0.0f, 0.0f, 0.0f, 1.0f };
        b32 is_pct[SVG_RGB_ARGS_MAX] = { 0, 0, 0, 0 };
        isize pos = 0;
        i32 cnt = 0;
        while (cnt < SVG_RGB_ARGS_MAX && vis_parse_num_token(inner, &pos, &vals[cnt])) {
            if (pos < inner.len && inner.data[pos] == '%') {
                is_pct[cnt] = 1;
                pos++;
            }
            cnt++;
        }
        if (cnt < SVG_HEX_SHORT_RGB) return 0;
        u8 ch[SVG_HEX_SHORT_RGB];
        for (i32 i = 0; i < SVG_HEX_SHORT_RGB; ++i) {
            f32 v = is_pct[i] ? (vals[i] * VIS_PCT_SCALE) : vals[i];
            ch[i] = (u8)i32_clamp(0, (i32)(f32_clamp(0.0f, (v == v) ? v : 0.0f, VIS_RGBA_MAX_F) + VIS_ROUND_HALF), RGBA_MAX);
        }
        f32 af = (cnt >= SVG_RGB_ARGS_MAX)
                     ? (is_pct[SVG_HEX_SHORT_RGB] ? (vals[SVG_HEX_SHORT_RGB] / VIS_PCT_DIV) : vals[SVG_HEX_SHORT_RGB]) : 1.0f;
        af = f32_clamp(0.0f, (af == af) ? af : 0.0f, 1.0f);
        if (out_col) *out_col = rgba(ch[0], ch[1], ch[2],
                                     (u8)i32_clamp(0, (i32)(af * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX));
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

/* ---- Shared Vector Segment & Transform Types ---- */

typedef struct { f32 vb_w, vb_h; i32 shape_count, seg_count; b32 was_capped, has_svg; } NoteSvgStats;
typedef struct { f32 a, b, c, d, e, f; } SvgMat;
typedef struct { f32 x0, y0, x1, y1; u8 kind; } SvgSeg;
typedef struct {
    SvgMat mat;
    Color  fill, stroke;
    b32    has_fill, has_stroke;
    f32    stroke_w, opacity, fill_op, stroke_op, font_size;
    i32    text_anchor;
} SvgStyle;
typedef struct { i32 seg_start, seg_count; Color fill, stroke; b32 has_fill, has_stroke; f32 stroke_w; } SvgShape;
typedef struct { f32 x, y, font_size; i32 anchor; Color col; Str text; } SvgTextItem;

typedef struct {
    Arena       *arena;
    SvgStyle     stack[SVG_MAX_DEPTH];
    i32          depth, skip_depth, shape_count, seg_count, text_count;
    SvgShape    *shapes;
    SvgSeg      *segs;
    SvgTextItem *texts;
    b32          has_svg, has_viewbox, has_doc_w, has_doc_h, was_capped, in_text;
    f32          vb_x, vb_y, vb_w, vb_h, doc_w, doc_h, text_x, text_y;
    SvgStyle     text_st;
} SvgParser;

static inline SvgMat svg_mat_ident(void) { return (SvgMat){ 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f }; }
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

/* ---- Scanline Even-Odd Polygon Fill ---- */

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

/* ---- SVG Style, Attributes & Path Flattening ---- */

static f32 svg_parse_len(Str s, f32 def_val) {
    isize p = 0;
    f32 v = def_val;
    return vis_parse_num_token(str_trim(s), &p, &v) ? v : def_val;
}

static void svg_apply_transform(SvgStyle *st, Str xform) {
    isize p = 0;
    while (p < xform.len) {
        while (p < xform.len && (ascii_is_space(xform.data[p]) || xform.data[p] == ',')) p++;
        isize ns = p;
        while (p < xform.len && ascii_is_alpha(xform.data[p])) p++;
        Str fn = str_slice(xform, ns, p);
        while (p < xform.len && ascii_is_space(xform.data[p])) p++;
        if (p >= xform.len || xform.data[p] != '(') break;
        isize args_s = ++p;
        while (p < xform.len && xform.data[p] != ')') p++;
        Str args = str_slice(xform, args_s, p);
        if (p < xform.len && xform.data[p] == ')') p++;

        f32 av[SVG_MAT_ARGS_MAX] = {0};
        isize ap = 0;
        i32 ac = 0;
        while (ac < SVG_MAT_ARGS_MAX && vis_parse_num_token(args, &ap, &av[ac])) ac++;
        SvgMat m = svg_mat_ident();
        if (str_eq_nocase(fn, STR("translate")) && ac >= 1) {
            m.e = av[0];
            m.f = (ac >= 2) ? av[1] : 0.0f;
        } else if (str_eq_nocase(fn, STR("scale")) && ac >= 1) {
            m.a = av[0];
            m.d = (ac >= 2) ? av[1] : av[0];
        } else if (str_eq_nocase(fn, STR("rotate")) && ac >= 1) {
            f32 sn = 0.0f;
            f32 cs = 1.0f;
            vis_sincos(av[0] * VIS_DEG_TO_RAD, &sn, &cs);
            m.a = cs;
            m.b = sn;
            m.c = -sn;
            m.d = cs;
            if (ac >= SVG_HEX_SHORT_RGB) {
                m.e = av[1] - cs * av[1] + sn * av[2];
                m.f = av[2] - sn * av[1] - cs * av[2];
            }
        } else if (str_eq_nocase(fn, STR("matrix")) && ac >= SVG_MAT_ARGS_MAX) {
            m.a = av[0];
            m.b = av[1];
            m.c = av[2];
            m.d = av[SVG_HEX_SHORT_RGB];
            m.e = av[SVG_MAT_E_IDX];
            m.f = av[SVG_MAT_F_IDX];
        }
        st->mat = svg_mat_mul(st->mat, m);
    }
}

static void svg_apply_attr(SvgStyle *st, Str name, Str val, b32 allow_style) {
    val = str_trim(val);
    if (str_eq_nocase(name, STR("fill")) || str_eq_nocase(name, STR("stroke"))) {
        b32 is_none = 0;
        Color col = rgba(0, 0, 0, RGBA_MAX);
        if (vis_parse_css_color(val, &col, &is_none)) {
            if (ascii_lower(name.data[0]) == 'f') {
                st->has_fill = !is_none;
                st->fill = col;
            } else {
                st->has_stroke = !is_none;
                st->stroke = col;
            }
        }
    } else if (str_eq_nocase(name, STR("stroke-width"))) {
        st->stroke_w = f32_max(0.0f, svg_parse_len(val, st->stroke_w));
    } else if (str_eq_nocase(name, STR("opacity"))) {
        st->opacity *= f32_clamp(0.0f, svg_parse_len(val, 1.0f), 1.0f);
    } else if (str_eq_nocase(name, STR("fill-opacity"))) {
        st->fill_op = f32_clamp(0.0f, svg_parse_len(val, 1.0f), 1.0f);
    } else if (str_eq_nocase(name, STR("stroke-opacity"))) {
        st->stroke_op = f32_clamp(0.0f, svg_parse_len(val, 1.0f), 1.0f);
    } else if (str_eq_nocase(name, STR("font-size"))) {
        st->font_size = f32_max(1.0f, svg_parse_len(val, st->font_size));
    } else if (str_eq_nocase(name, STR("text-anchor"))) {
        st->text_anchor = str_eq_nocase(val, STR("middle")) ? SVG_TEXT_ANCH_MID
                        : (str_eq_nocase(val, STR("end")) ? SVG_TEXT_ANCH_END : SVG_TEXT_ANCH_START);
    } else if (str_eq_nocase(name, STR("transform"))) {
        svg_apply_transform(st, val);
    } else if (allow_style && str_eq_nocase(name, STR("style"))) {
        Str rem = val;
        for (i32 n = 0; rem.len > 0 && n < SVG_MAX_STYLE_PROPS; ++n) {
            Cut c = str_cut(rem, ';');
            rem = c.ok ? c.tail : STR_EMPTY;
            Cut kv = str_cut(str_trim(c.head), ':');
            if (kv.ok) svg_apply_attr(st, str_trim(kv.head), str_trim(kv.tail), 0);
        }
    }
}

static void svg_finish_shape(SvgParser *p, const SvgStyle *st, i32 seg_start, b32 allow_fill) {
    i32 cnt = p->seg_count - seg_start;
    if (cnt <= 0) return;
    if (p->shape_count >= SVG_MAX_SHAPES) {
        p->was_capped = 1;
        p->seg_count = seg_start;
        return;
    }
    SvgShape *sh = &p->shapes[p->shape_count++];
    sh->seg_start = seg_start;
    sh->seg_count = cnt;
    sh->has_fill = (allow_fill && st->has_fill) ? 1 : 0;
    sh->has_stroke = (st->has_stroke && st->stroke_w > 0.0f) ? 1 : 0;
    f32 fa = f32_clamp(0.0f, st->opacity * st->fill_op, 1.0f);
    f32 sa = f32_clamp(0.0f, st->opacity * st->stroke_op, 1.0f);
    sh->fill = rgba(st->fill.r, st->fill.g, st->fill.b, (u8)((f32)st->fill.a * fa + VIS_ROUND_HALF));
    sh->stroke = rgba(st->stroke.r, st->stroke.g, st->stroke.b, (u8)((f32)st->stroke.a * sa + VIS_ROUND_HALF));
    sh->stroke_w = st->stroke_w * svg_mat_scale_est(st->mat);
}

static inline void svg_pseg(SvgParser *p, SvgMat m, f32 x0, f32 y0, f32 x1, f32 y1, u8 kind) {
    vis_push_seg(p->segs, &p->seg_count, SVG_MAX_PATH_SEGS, &p->was_capped, m, x0, y0, x1, y1, kind);
}

static void svg_emit_poly(SvgParser *p, const SvgStyle *st, Str pts, b32 closed) {
    i32 s0 = p->seg_count;
    isize pos = 0;
    f32 fx = 0.0f, fy = 0.0f, px = 0.0f, py = 0.0f;
    i32 cnt = 0;
    while (pos < pts.len) {
        f32 x = 0.0f, y = 0.0f;
        if (!vis_parse_num_token(pts, &pos, &x) || !vis_parse_num_token(pts, &pos, &y)) break;
        if (cnt == 0) {
            fx = x;
            fy = y;
        } else {
            svg_pseg(p, st->mat, px, py, x, y, SVG_SEG_NORMAL);
        }
        px = x;
        py = y;
        cnt++;
    }
    if (cnt >= SVG_HEX_SHORT_RGB) {
        svg_pseg(p, st->mat, px, py, fx, fy, closed ? SVG_SEG_CLOSE_BOTH : SVG_SEG_CLOSE_FILL);
    }
    svg_finish_shape(p, st, s0, closed || st->has_fill);
}

static void svg_emit_bezier(SvgParser *p, SvgMat m, b32 is_cubic,
                            f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3) {
    f32 px = x0, py = y0;
    for (i32 i = 1; i <= SVG_BEZIER_STEPS; ++i) {
        f32 t = (f32)i / (f32)SVG_BEZIER_STEPS;
        f32 u = 1.0f - t;
        f32 nx = is_cubic
                     ? (u * u * u * x0 + VIS_CUBIC_THREE * u * u * t * x1 + VIS_CUBIC_THREE * u * t * t * x2 + t * t * t * x3)
                     : (u * u * x0 + VIS_TWO * u * t * x1 + t * t * x2);
        f32 ny = is_cubic
                     ? (u * u * u * y0 + VIS_CUBIC_THREE * u * u * t * y1 + VIS_CUBIC_THREE * u * t * t * y2 + t * t * t * y3)
                     : (u * u * y0 + VIS_TWO * u * t * y1 + t * t * y2);
        svg_pseg(p, m, px, py, nx, ny, SVG_SEG_NORMAL);
        px = nx;
        py = ny;
    }
}

static b32 svg_read_nums(Str d, isize *pos, f32 *out, i32 count) {
    for (i32 i = 0; i < count; ++i) {
        if (!vis_parse_num_token(d, pos, &out[i])) return 0;
    }
    return 1;
}

static void svg_emit_path(SvgParser *p, const SvgStyle *st, Str d) {
    i32 s0 = p->seg_count;
    isize pos = 0;
    u8 cmd = 0;
    f32 cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f, ctrl_x = 0.0f, ctrl_y = 0.0f;
    b32 has_sub = 0, prev_c = 0, prev_q = 0;

    while (pos < d.len && p->seg_count < SVG_MAX_PATH_SEGS) {
        while (pos < d.len && (ascii_is_space(d.data[pos]) || d.data[pos] == ',')) pos++;
        if (pos >= d.len) break;
        if (ascii_is_alpha(d.data[pos])) cmd = d.data[pos++];
        else if (cmd == 0) break;

        b32 rel = (cmd >= 'a' && cmd <= 'z');
        u8 uc = ascii_upper(cmd);
        if (uc == 'Z') {
            if (has_sub && (f32_abs(cx - sx) > VIS_EPS || f32_abs(cy - sy) > VIS_EPS)) {
                svg_pseg(p, st->mat, cx, cy, sx, sy, SVG_SEG_CLOSE_BOTH);
            }
            cx = sx;
            cy = sy;
            has_sub = prev_c = prev_q = 0;
            cmd = 0;
            continue;
        }
        f32 v[SVG_ARC_ARGS_N];
        if (uc == 'M' || uc == 'L' || uc == 'T') {
            if (!svg_read_nums(d, &pos, v, 2)) break;
            if (rel) {
                v[0] += cx;
                v[1] += cy;
            }
            if (uc == 'M') {
                if (has_sub && (f32_abs(cx - sx) > VIS_EPS || f32_abs(cy - sy) > VIS_EPS)) {
                    svg_pseg(p, st->mat, cx, cy, sx, sy, SVG_SEG_CLOSE_FILL);
                }
                sx = v[0];
                sy = v[1];
                has_sub = 1;
                cmd = rel ? (u8)'l' : (u8)'L';
                prev_c = prev_q = 0;
            } else if (uc == 'L') {
                svg_pseg(p, st->mat, cx, cy, v[0], v[1], SVG_SEG_NORMAL);
                prev_c = prev_q = 0;
            } else {
                f32 qx = prev_q ? (VIS_TWO * cx - ctrl_x) : cx;
                f32 qy = prev_q ? (VIS_TWO * cy - ctrl_y) : cy;
                svg_emit_bezier(p, st->mat, 0, cx, cy, qx, qy, v[0], v[1], 0.0f, 0.0f);
                ctrl_x = qx;
                ctrl_y = qy;
                prev_q = 1;
                prev_c = 0;
            }
            cx = v[0];
            cy = v[1];
        } else if (uc == 'H' || uc == 'V') {
            if (!svg_read_nums(d, &pos, v, 1)) break;
            f32 nx = (uc == 'H') ? (rel ? cx + v[0] : v[0]) : cx;
            f32 ny = (uc == 'V') ? (rel ? cy + v[0] : v[0]) : cy;
            svg_pseg(p, st->mat, cx, cy, nx, ny, SVG_SEG_NORMAL);
            cx = nx;
            cy = ny;
            prev_c = prev_q = 0;
        } else if (uc == 'C') {
            if (!svg_read_nums(d, &pos, v, SVG_MAT_ARGS_MAX)) break;
            if (rel) {
                for (i32 i = 0; i < SVG_MAT_ARGS_MAX; i += 2) {
                    v[i] += cx;
                    v[i + 1] += cy;
                }
            }
            svg_emit_bezier(p, st->mat, 1, cx, cy, v[0], v[1], v[2], v[SVG_HEX_SHORT_RGB],
                            v[SVG_MAT_E_IDX], v[SVG_MAT_F_IDX]);
            ctrl_x = v[2];
            ctrl_y = v[SVG_HEX_SHORT_RGB];
            cx = v[SVG_MAT_E_IDX];
            cy = v[SVG_MAT_F_IDX];
            prev_c = 1;
            prev_q = 0;
        } else if (uc == 'S' || uc == 'Q') {
            if (!svg_read_nums(d, &pos, v, SVG_RGB_ARGS_MAX)) break;
            if (rel) {
                v[0] += cx;
                v[1] += cy;
                v[2] += cx;
                v[SVG_HEX_SHORT_RGB] += cy;
            }
            if (uc == 'S') {
                f32 c1x = prev_c ? (VIS_TWO * cx - ctrl_x) : cx;
                f32 c1y = prev_c ? (VIS_TWO * cy - ctrl_y) : cy;
                svg_emit_bezier(p, st->mat, 1, cx, cy, c1x, c1y, v[0], v[1], v[2], v[SVG_HEX_SHORT_RGB]);
                prev_c = 1;
                prev_q = 0;
            } else {
                svg_emit_bezier(p, st->mat, 0, cx, cy, v[0], v[1], v[2], v[SVG_HEX_SHORT_RGB], 0.0f, 0.0f);
                prev_q = 1;
                prev_c = 0;
            }
            ctrl_x = v[0];
            ctrl_y = v[1];
            cx = v[2];
            cy = v[SVG_HEX_SHORT_RGB];
        } else if (uc == 'A') {
            if (!svg_read_nums(d, &pos, v, SVG_ARC_ARGS_N)) break;
            f32 ex = rel ? (cx + v[SVG_MAT_F_IDX]) : v[SVG_MAT_F_IDX];
            f32 ey = rel ? (cy + v[SVG_HEX_FULL_RGB]) : v[SVG_HEX_FULL_RGB];
            svg_pseg(p, st->mat, cx, cy, ex, ey, SVG_SEG_NORMAL);
            cx = ex;
            cy = ey;
            prev_c = prev_q = 0;
        } else break;
    }
    if (has_sub && (f32_abs(cx - sx) > VIS_EPS || f32_abs(cy - sy) > VIS_EPS)) {
        svg_pseg(p, st->mat, cx, cy, sx, sy, SVG_SEG_CLOSE_FILL);
    }
    svg_finish_shape(p, st, s0, 1);
}

/* ---- Streaming SVG Tag Dispatcher & Renderer ---- */

static b32 svg_is_skip_tag(Str name) {
    static const char *const kSkip[] = {
        "defs", "style", "clipPath", "mask", "metadata", "title", "desc",
        "filter", "linearGradient", "radialGradient",
    };
    for (isize i = 0; i < countof(kSkip); ++i) {
        if (str_eq_nocase(name, str_from_cstr(kSkip[i]))) return 1;
    }
    return 0;
}

static void svg_parse_document(SvgParser *p, Str src) {
    isize use_len = src.len;
    if (use_len > SVG_MAX_INPUT) {
        use_len = SVG_MAX_INPUT;
        p->was_capped = 1;
    }

    SvgStyle root = { .mat = svg_mat_ident(), .fill = rgba(0, 0, 0, RGBA_MAX), .has_fill = 1,
                      .stroke_w = 1.0f, .opacity = 1.0f, .fill_op = 1.0f, .stroke_op = 1.0f,
                      .font_size = (f32)SVG_FONT_DEF_PX };
    p->stack[0] = root;

    XmlReader xr;
    xml_reader_init(&xr, src.data, use_len);
    XmlTok tok;
    b32 has_pending = 0;

    while (has_pending || xml_next(&xr, &tok)) {
        has_pending = 0;
        if (tok.kind == XML_EOF || tok.kind == XML_ERR) break;
        if (tok.kind == XML_CLOSE_TAG) {
            if (p->skip_depth > 0) p->skip_depth--;
            else {
                if (str_eq_nocase(tok.name, STR("text"))) p->in_text = 0;
                if (p->depth > 0) p->depth--;
            }
            continue;
        }
        if (tok.kind == XML_TEXT || tok.kind == XML_CDATA) {
            if (p->skip_depth == 0 && p->in_text && p->text_count < SVG_MAX_TEXTS) {
                Str txt = str_trim(xml_unescape(p->arena, tok.value));
                if (txt.len > 0) {
                    SvgTextItem *ti = &p->texts[p->text_count++];
                    svg_mat_pt(p->text_st.mat, p->text_x, p->text_y, &ti->x, &ti->y);
                    ti->font_size = p->text_st.font_size * svg_mat_scale_est(p->text_st.mat);
                    ti->anchor = p->text_st.text_anchor;
                    f32 fa = f32_clamp(0.0f, p->text_st.opacity * p->text_st.fill_op, 1.0f);
                    Color fc = p->text_st.has_fill ? p->text_st.fill : rgba(0, 0, 0, RGBA_MAX);
                    ti->col = rgba(fc.r, fc.g, fc.b, (u8)((f32)fc.a * fa + VIS_ROUND_HALF));
                    ti->text = txt;
                }
            }
            continue;
        }
        if (tok.kind != XML_OPEN_TAG && tok.kind != XML_SELF_CLOSE_TAG) continue;

        b32 is_open = (tok.kind == XML_OPEN_TAG);
        Str tag = tok.name;
        if (p->skip_depth > 0 || svg_is_skip_tag(tag)) {
            if (is_open) p->skip_depth++;
            while (xml_next(&xr, &tok)) {
                if (tok.kind != XML_ATTR) {
                    has_pending = 1;
                    break;
                }
            }
            continue;
        }

        SvgStyle cur = p->stack[p->depth];
        f32 ax = 0.0f, ay = 0.0f, aw = 0.0f, ah = 0.0f, arx = 0.0f, ary = 0.0f;
        f32 acx = 0.0f, acy = 0.0f, ar = 0.0f, ax1 = 0.0f, ay1 = 0.0f, ax2 = 0.0f, ay2 = 0.0f;
        Str attr_d = STR_EMPTY, attr_pts = STR_EMPTY;

        while (xml_next(&xr, &tok)) {
            if (tok.kind != XML_ATTR) {
                has_pending = 1;
                break;
            }
            svg_apply_attr(&cur, tok.name, tok.value, 1);
            if (str_eq_nocase(tag, STR("svg"))) {
                p->has_svg = 1;
                if (str_eq_nocase(tok.name, STR("viewBox"))) {
                    f32 vb[SVG_RGB_ARGS_MAX];
                    isize vp = 0;
                    if (svg_read_nums(tok.value, &vp, vb, SVG_RGB_ARGS_MAX) &&
                        vb[2] > 0.0f && vb[SVG_HEX_SHORT_RGB] > 0.0f) {
                        p->has_viewbox = 1;
                        p->vb_x = vb[0];
                        p->vb_y = vb[1];
                        p->vb_w = vb[2];
                        p->vb_h = vb[SVG_HEX_SHORT_RGB];
                    }
                } else if (str_eq_nocase(tok.name, STR("width")) && svg_parse_len(tok.value, 0.0f) > 0.0f) {
                    p->doc_w = svg_parse_len(tok.value, 0.0f);
                    p->has_doc_w = 1;
                } else if (str_eq_nocase(tok.name, STR("height")) && svg_parse_len(tok.value, 0.0f) > 0.0f) {
                    p->doc_h = svg_parse_len(tok.value, 0.0f);
                    p->has_doc_h = 1;
                }
            } else if (str_eq_nocase(tok.name, STR("x"))) ax = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("y"))) ay = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("width"))) aw = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("height"))) ah = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("rx"))) arx = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("ry"))) ary = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("cx"))) acx = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("cy"))) acy = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("r"))) ar = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("x1"))) ax1 = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("y1"))) ay1 = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("x2"))) ax2 = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("y2"))) ay2 = svg_parse_len(tok.value, 0.0f);
            else if (str_eq_nocase(tok.name, STR("d"))) attr_d = tok.value;
            else if (str_eq_nocase(tok.name, STR("points"))) attr_pts = tok.value;
        }

        if (str_eq_nocase(tag, STR("svg"))) p->has_svg = 1;
        else if (str_eq_nocase(tag, STR("rect")) && aw > 0.0f && ah > 0.0f) {
            i32 s0 = p->seg_count;
            vis_emit_rrect_segs(p->segs, &p->seg_count, SVG_MAX_PATH_SEGS, &p->was_capped,
                                cur.mat, ax, ay, aw, ah, arx, ary, SVG_ROUND_CORNER_N);
            svg_finish_shape(p, &cur, s0, 1);
        } else if ((str_eq_nocase(tag, STR("circle")) && ar > 0.0f) ||
                   (str_eq_nocase(tag, STR("ellipse")) && arx > 0.0f && ary > 0.0f)) {
            i32 s0 = p->seg_count;
            b32 is_c = str_eq_nocase(tag, STR("circle"));
            vis_emit_ellipse_segs(p->segs, &p->seg_count, SVG_MAX_PATH_SEGS, &p->was_capped,
                                  cur.mat, acx, acy, is_c ? ar : arx, is_c ? ar : ary, SVG_CIRCLE_SEGS);
            svg_finish_shape(p, &cur, s0, 1);
        } else if (str_eq_nocase(tag, STR("line"))) {
            i32 s0 = p->seg_count;
            svg_pseg(p, cur.mat, ax1, ay1, ax2, ay2, SVG_SEG_NORMAL);
            svg_finish_shape(p, &cur, s0, 0);
        } else if (str_eq_nocase(tag, STR("polyline"))) svg_emit_poly(p, &cur, attr_pts, 0);
        else if (str_eq_nocase(tag, STR("polygon"))) svg_emit_poly(p, &cur, attr_pts, 1);
        else if (str_eq_nocase(tag, STR("path"))) svg_emit_path(p, &cur, attr_d);
        else if (str_eq_nocase(tag, STR("text")) && is_open) {
            p->in_text = 1;
            p->text_x = ax;
            p->text_y = ay;
            p->text_st = cur;
        }

        if (is_open) {
            if (p->depth + 1 < SVG_MAX_DEPTH) p->stack[++p->depth] = cur;
            else {
                p->was_capped = 1;
                p->skip_depth++;
            }
        }
    }
}

static void note_svg_render(Str src, SwCanvas *dst, b32 dark_theme, NoteSvgStats *out_stats) {
    if (out_stats) mem_zero(out_stats, sizeof(*out_stats));
    if (!dst || !dst->pixels || dst->w <= 0 || dst->h <= 0) return;

    u8 ca = (u8)(dark_theme ? SVG_CHECK_DARK_A : SVG_CHECK_LIGHT_A);
    u8 cb = (u8)(dark_theme ? SVG_CHECK_DARK_B : SVG_CHECK_LIGHT_B);
    vis_draw_checkerboard(dst, rect_make(0, 0, dst->w, dst->h), SVG_CHECK_CELL,
                          rgba(ca, ca, (u8)(ca + SVG_HEX_SHORT_RGBA), RGBA_MAX),
                          rgba(cb, cb, (u8)(cb + SVG_HEX_SHORT_RGBA), RGBA_MAX));

    ArenaTemp scratch = scratch_begin(0, 0);
    SvgParser *p = arena_new(scratch.arena, SvgParser);
    p->arena = scratch.arena;
    p->shapes = arena_push_raw(scratch.arena, SvgShape, SVG_MAX_SHAPES);
    p->segs = arena_push_raw(scratch.arena, SvgSeg, SVG_MAX_PATH_SEGS);
    p->texts = arena_push_raw(scratch.arena, SvgTextItem, SVG_MAX_TEXTS);
    svg_parse_document(p, src);

    f32 vb_x = 0.0f, vb_y = 0.0f, vb_w = (f32)SVG_DEF_W, vb_h = (f32)SVG_DEF_H;
    if (p->has_viewbox) {
        vb_x = p->vb_x;
        vb_y = p->vb_y;
        vb_w = p->vb_w;
        vb_h = p->vb_h;
    } else if (p->has_doc_w && p->has_doc_h) {
        vb_w = p->doc_w;
        vb_h = p->doc_h;
    } else if (p->seg_count > 0) {
        f32 min_x = p->segs[0].x0, max_x = p->segs[0].x0, min_y = p->segs[0].y0, max_y = p->segs[0].y0;
        for (i32 i = 0; i < p->seg_count; ++i) {
            min_x = f32_min(min_x, f32_min(p->segs[i].x0, p->segs[i].x1));
            max_x = f32_max(max_x, f32_max(p->segs[i].x0, p->segs[i].x1));
            min_y = f32_min(min_y, f32_min(p->segs[i].y0, p->segs[i].y1));
            max_y = f32_max(max_y, f32_max(p->segs[i].y0, p->segs[i].y1));
        }
        vb_x = min_x;
        vb_y = min_y;
        vb_w = f32_max(1.0f, max_x - min_x);
        vb_h = f32_max(1.0f, max_y - min_y);
    }
    f32 scale = f32_min((f32)i32_max(1, dst->w - SVG_FIT_PAD_PX * 2) / f32_max(VIS_EPS, vb_w),
                        (f32)i32_max(1, dst->h - SVG_FIT_PAD_PX * 2) / f32_max(VIS_EPS, vb_h));
    f32 off_x = ((f32)dst->w - vb_w * scale) * VIS_ROUND_HALF - vb_x * scale;
    f32 off_y = ((f32)dst->h - vb_h * scale) * VIS_ROUND_HALF - vb_y * scale;
    if (!(scale == scale && scale > 0.0f && off_x == off_x && off_y == off_y)) {
        scale = 1.0f;
        off_x = off_y = 0.0f;
    }

    f32 *xs_buf = arena_push_raw(scratch.arena, f32, SVG_SCAN_X_CAP);
    for (i32 i = 0; i < p->shape_count; ++i) {
        const SvgShape *sh = &p->shapes[i];
        const SvgSeg *segs = p->segs + sh->seg_start;
        if (sh->has_fill && sh->fill.a > 0) {
            vis_fill_segs_evenodd(dst, segs, sh->seg_count, scale, off_x, off_y, sh->fill, xs_buf);
        }
        if (sh->has_stroke && sh->stroke.a > 0) {
            f32 sw = f32_clamp(1.0f, sh->stroke_w * scale, VIS_STROKE_MAX_PX);
            for (i32 j = 0; j < sh->seg_count; ++j) {
                if (segs[j].kind == SVG_SEG_CLOSE_FILL) continue;
                vis_draw_line_fast(dst, segs[j].x0 * scale + off_x, segs[j].y0 * scale + off_y,
                                   segs[j].x1 * scale + off_x, segs[j].y1 * scale + off_y, sw, sh->stroke);
            }
        }
    }

    for (i32 i = 0; i < p->text_count; ++i) {
        const SvgTextItem *ti = &p->texts[i];
        if (ti->col.a == 0 || ti->text.len <= 0) continue;
        f32 fx = ti->x * scale + off_x;
        f32 fy = ti->y * scale + off_y;
        if (!(fx >= -VIS_COORD_MAX && fx <= VIS_COORD_MAX && fy >= -VIS_COORD_MAX && fy <= VIS_COORD_MAX)) continue;
        f32 fs = vis_clamp_coord(ti->font_size * scale);
        i32 fpx = i32_clamp(SVG_FONT_MIN_PX, (i32)(fs + VIS_ROUND_HALF), SVG_FONT_MAX_PX);
        OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, fpx);
        i32 tx = (i32)(fx + VIS_ROUND_HALF);
        i32 ty = (i32)(fy + VIS_ROUND_HALF) - fm.ascent;
        i32 tw = os_text_width(OS_FONT_REGULAR, fpx, ti->text);
        if (ti->anchor == SVG_TEXT_ANCH_MID) tx -= tw / 2;
        else if (ti->anchor == SVG_TEXT_ANCH_END) tx -= tw;
        draw_text(dst, OS_FONT_REGULAR, fpx, tx, ty, ti->text, ti->col);
    }

    if (out_stats) {
        out_stats->vb_w = vb_w;
        out_stats->vb_h = vb_h;
        out_stats->shape_count = p->shape_count;
        out_stats->seg_count = p->seg_count;
        out_stats->was_capped = p->was_capped;
        out_stats->has_svg = p->has_svg;
    }
    scratch_end(scratch);
}
