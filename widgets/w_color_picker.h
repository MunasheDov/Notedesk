#pragma once

/*
 * widgets/w_color_picker.h — Standalone Björn Ottosson Okhsl / Okhsv / OKLCH Color Picker (Pure C11).
 *
 * Built solely on base/base_ui.h (zero libc, zero math.h, zero app/ refs).
 * Exact freestanding Oklab + sRGB gamut cusp solver, 2D perceptual color plane,
 * constant-lightness Okhsl hue strip, optional checkerboard alpha strip, live Before/After
 * swatches, editable #RRGGBB[AA] hex box, L/C/H readout, and Godot/Blender revert button.
 */

#include "base/base_ui.h"

/* ---- Public Types ---- */

typedef u8 WColorSpace;
enum {
    WCP_OKHSL = 0, /* Björn Ottosson Okhsl (default: constant perceptual lightness across hues) */
    WCP_OKHSV = 1, /* Björn Ottosson Okhsv (perceptual gamut-mapped saturation/value) */
    WCP_OKLCH = 2, /* Polar Oklab (Lightness, Chroma, Hue) */
};

typedef struct {
    f32         h;       /* 0..1 hue (turns) */
    f32         s;       /* 0..1 saturation or normalized chroma */
    f32         l;       /* 0..1 lightness or value */
    u8          alpha;   /* 0..255 */
    WColorSpace mode;
    Color       color;
    Color       default_color;
    b32         has_default;
    b32         show_alpha;
    b32         drag_plane;
    b32         drag_hue;
    b32         drag_alpha;
    TextBox     hex_box;
    b32         hex_focused;
    b32         initialized;
} WColorPicker;

/* ---- Named Constants (Zero Magic Numbers) ---- */

enum {
    WCP_MODE_COUNT = 3, WCP_CBRT_ITERS = 4, WCP_HEX_RGB = 6, WCP_HEX_RGBA = 8,
    WCP_RGBA_CH = 4, WCP_RGB_CH = 3, WCP_HEX_SHIFT = 4, WCP_HEX_MASK = 0xFu,
    WCP_DEC_BASE = 10, WCP_HEX_CAP = 16, WCP_INFO_CAP = 64, WCP_ELL_CAP = 96,
    WCP_CHK_PX = 6, WCP_STEP_PX = 2, WCP_TAB_MIN = 20, WCP_GAP_MIN = 4,
    WCP_PAD_MIN = 4, WCP_STRIP_MIN = 14, WCP_ROW_MIN = 22, WCP_SW_MIN = 24,
    WCP_REV_MIN = 20, WCP_INFO_MIN = 14, WCP_IND_H = 2, WCP_RING_OUT = 6,
    WCP_RING_IN = 5, WCP_RING_BDR = 2, WCP_SW_BOX_MIN = 18, WCP_CHK_LO = 196,
    WCP_CHK_HI = 236, WCP_F64_SHIFT = 52, WCP_F64_BIAS = 1023, WCP_F64_EMASK = 0x7FF,
    WCP_CBRT_MAGIC = 0x2A517D47u, WCP_CBRT_DIV3 = 3u,
    WCP_MS_K0 = 0, WCP_MS_K1 = 1, WCP_MS_K2 = 2, WCP_MS_K3 = 3, WCP_MS_K4 = 4,
    WCP_MS_WL = 5, WCP_MS_WM = 6, WCP_MS_WS = 7, WCP_MS_COLS = 8,
    WCP_STM_LEN = 10, WCP_MAT_LEN = 9, WCP_IM1_LEN = 6, WCP_LN_LEN = 5, WCP_EXP_LEN = 6, WCP_SIN_LEN = 5,
    WCP_SRGB_LUT_N = 1024, WCP_PLANE_CACHE_MAX_G = 256, WCP_HUE_CACHE_MAX_H = 512,
};

static const u64 WCP_F64_MMASK = 0x000FFFFFFFFFFFFFull, WCP_F64_ONE = 0x3FF0000000000000ull;
static const f64 WCP_TWO_F64 = 2.0, WCP_LN2 = 0.69314718055994530942, WCP_INV_LN2 = 1.44269504088896340736;
static const f64 WCP_SQRT2 = 1.41421356237309504880, WCP_PI64 = 3.14159265358979323846, WCP_HPI64 = 1.57079632679489661923;
static const f64 WCP_QPI64 = 0.78539816339744830962, WCP_TAU64 = 6.28318530717958647692, WCP_TAN_PI8 = 0.41421356237309504880;
static const f64 WCP_EXP_LIM = 600.0, WCP_ATAN_C13 = 1.0 / 13.0;
static const f64 WCP_LN_C[WCP_LN_LEN]   = { 1.0 / 3.0, 1.0 / 5.0, 1.0 / 7.0, 1.0 / 9.0, 1.0 / 11.0 };
static const f64 WCP_EXP_C[WCP_EXP_LEN] = { 1.0 / 2.0, 1.0 / 6.0, 1.0 / 24.0, 1.0 / 120.0, 1.0 / 720.0, 1.0 / 5040.0 };
static const f64 WCP_SIN_D[WCP_SIN_LEN] = { 6.0, 20.0, 42.0, 72.0, 110.0 };
static const f32 WCP_PI = 3.14159265358979323846f, WCP_TAU = 6.28318530717958647692f;
static const f32 WCP_DEG360 = 360.0f, WCP_DEG180 = 180.0f, WCP_EPS = 1e-6f, WCP_BIG = 1e20f;
static const f32 WCP_SRGB_LC = 0.04045f, WCP_SRGB_GC = 0.0031308f, WCP_SRGB_SL = 12.92f;
static const f32 WCP_SRGB_OF = 0.055f, WCP_SRGB_SC = 1.055f, WCP_SRGB_G = 2.4f, WCP_SRGB_IG = 1.0f / 2.4f;
static const f32 WCP_INV255 = 1.0f / 255.0f, WCP_255 = 255.0f, WCP_D3 = 3.0f, WCP_D6 = 6.0f;
static const f32 WCP_TOE_K1 = 0.206f, WCP_TOE_K2 = 0.03f, WCP_TOE_K3 = (1.0f + 0.206f) / (1.0f + 0.03f);
static const f32 WCP_TOE_4 = 4.0f, WCP_HSL_MID = 0.8f, WCP_HSL_INV = 1.25f, WCP_CS_CA = 0.4f;
static const f32 WCP_CS_CB = 0.8f, WCP_CS_CMID = 0.9f, WCP_HSV_S0 = 0.5f, WCP_OKLCH_MAX_C = 0.37f;
static const f32 WCP_HUE_L = 0.68f, WCP_HUE_S = 0.92f, WCP_MS_RA = -1.88170328f, WCP_MS_RB = -0.80936493f;
static const f32 WCP_MS_GA = 1.81444104f, WCP_MS_GB = -1.19445276f;
static const f32 WCP_TAB_DP = 24.0f, WCP_GAP_DP = 6.0f, WCP_PAD_DP = 8.0f, WCP_STRIP_DP = 18.0f;
static const f32 WCP_ROW_DP = 26.0f, WCP_SW_DP = 44.0f, WCP_REV_DP = 26.0f, WCP_INFO_DP = 18.0f;
static const f32 WCP_FONT_DP = 12.0f, WCP_IFONT_DP = 11.0f, WCP_SWBOX_DP = 22.0f;

static const f32 WCP_M1[WCP_MAT_LEN] = {
    0.4122214708f, 0.5363325363f, 0.0514459929f, 0.2119034982f, 0.6806995451f,
    0.1073969566f, 0.0883024619f, 0.2817188376f, 0.6299787005f,
};
static const f32 WCP_M2[WCP_MAT_LEN] = {
    0.2104542553f, 0.7936177850f, -0.0040720468f, 1.9779984951f, -2.4285922050f,
    0.4505937099f, 0.0259040371f, 0.7827717662f, -0.8086757660f,
};
static const f32 WCP_IM1[WCP_IM1_LEN] = {
    0.3963377774f, 0.2158037573f, -0.1055613458f, -0.0638541728f, -0.0894841775f, -1.2914855480f,
};
static const f32 WCP_IM2[WCP_MAT_LEN] = {
    4.0767416621f, -3.3077115913f, 0.2309699292f, -1.2684380046f, 2.6097574011f,
    -0.3413193965f, -0.0041960863f, -0.7034186147f, 1.7076147010f,
};
static const f32 WCP_MS_TBL[WCP_MODE_COUNT][WCP_MS_COLS] = {
    { 1.19086277f, 1.76576728f, 0.59662641f, 0.75515197f, 0.56771245f, 4.0767416621f, -3.3077115913f, 0.2309699292f },
    { 0.73956515f, -0.45954404f, 0.08285427f, 0.12541070f, 0.14503204f, -1.2684380046f, 2.6097574011f, -0.3413193965f },
    { 1.35733652f, -0.00915799f, -1.15130210f, -0.50559606f, 0.00692167f, -0.0041960863f, -0.7034186147f, 1.7076147010f },
};
static const f32 WCP_STM_S[WCP_STM_LEN] = {
    0.11516993f, 7.44778970f, 4.15901240f, -2.19557347f, 1.75198401f,
    -2.13704948f, -10.02301043f, -4.24894561f, 5.38770819f, 4.69891013f,
};
static const f32 WCP_STM_T[WCP_STM_LEN] = {
    0.11239642f, 1.61320320f, -0.68124379f, 0.40370612f, 0.90148123f,
    -0.27087943f, 0.61223990f, 0.00299215f, -0.45399568f, -0.14661872f,
};

/* ---- Freestanding Pure-C11 Math Primitives (Zero math.h) ---- */

static inline f32 wcp_sqrt(f32 x) { return draw_f32_sqrt(x); }
static inline f32 wcp_cbrt(f32 x) {
    if (x == 0.0f) return 0.0f;
    b32 neg = (x < 0.0f) ? 1 : 0;
    f32 ax = neg ? -x : x;
    union { f32 f; u32 u; } cv;
    cv.f = ax;
    cv.u = cv.u / WCP_CBRT_DIV3 + WCP_CBRT_MAGIC;
    f64 y = (f64)cv.f, a = (f64)ax;
    for (i32 i = 0; i < WCP_CBRT_ITERS; ++i) {
        f64 y3 = y * y * y;
        y = y * (y3 + WCP_TWO_F64 * a) / (WCP_TWO_F64 * y3 + a);
    }
    return neg ? (f32)(-y) : (f32)y;
}
static inline f64 wcp_ln(f64 x) {
    if (x <= 0.0) return -WCP_EXP_LIM;
    union { f64 f; u64 u; } cv;
    cv.f = x;
    i32 e = (i32)((cv.u >> WCP_F64_SHIFT) & (u64)WCP_F64_EMASK) - WCP_F64_BIAS;
    cv.u = (cv.u & WCP_F64_MMASK) | WCP_F64_ONE;
    f64 m = cv.f;
    if (m > WCP_SQRT2) {
        m *= 0.5;
        e++;
    }
    f64 t = (m - 1.0) / (m + 1.0), t2 = t * t, poly = WCP_LN_C[WCP_LN_LEN - 1];
    for (i32 i = WCP_LN_LEN - 2; i >= 0; --i) poly = WCP_LN_C[i] + t2 * poly;
    return WCP_TWO_F64 * t * (1.0 + t2 * poly) + (f64)e * WCP_LN2;
}
static inline f64 wcp_exp(f64 x) {
    x = f64_clamp(-WCP_EXP_LIM, x, WCP_EXP_LIM);
    f64 kf = x * WCP_INV_LN2;
    i32 k = (kf >= 0.0) ? (i32)(kf + 0.5) : (i32)(kf - 0.5);
    f64 r = x - (f64)k * WCP_LN2, p = WCP_EXP_C[WCP_EXP_LEN - 1];
    for (i32 i = WCP_EXP_LEN - 2; i >= 0; --i) p = WCP_EXP_C[i] + r * p;
    union { f64 f; u64 u; } sc;
    sc.u = (u64)(k + WCP_F64_BIAS) << WCP_F64_SHIFT;
    return (1.0 + r * (1.0 + r * p)) * sc.f;
}
static inline f32 wcp_powf(f32 x, f32 p) { return (x <= 0.0f) ? 0.0f : (f32)wcp_exp((f64)p * wcp_ln((f64)x)); }
static inline f32 wcp_sin(f32 x) {
    f64 v = (f64)x, q = v / WCP_TAU64;
    i64 qi = (i64)q;
    if (q < (f64)qi) qi--;
    v -= (f64)qi * WCP_TAU64;
    if (v > WCP_PI64) v -= WCP_TAU64;
    if (v > WCP_HPI64) v = WCP_PI64 - v;
    else if (v < -WCP_HPI64) v = -WCP_PI64 - v;
    f64 v2 = v * v, s = 1.0;
    for (i32 i = WCP_SIN_LEN - 1; i >= 0; --i) s = 1.0 - (v2 / WCP_SIN_D[i]) * s;
    return (f32)(v * s);
}
static inline f32 wcp_cos(f32 x) { return wcp_sin(x + (f32)WCP_HPI64); }
static inline f32 wcp_atan2(f32 y, f32 x) {
    if (x == 0.0f && y == 0.0f) return 0.0f;
    f64 ax = f64_abs((f64)x), ay = f64_abs((f64)y), off = 0.0;
    b32 sw = (ay > ax) ? 1 : 0;
    f64 t = sw ? (ax / ay) : (ay / ax);
    if (t > WCP_TAN_PI8) {
        t = (t - 1.0) / (t + 1.0);
        off = WCP_QPI64;
    }
    f64 t2 = t * t, p = WCP_ATAN_C13;
    for (i32 i = WCP_LN_LEN - 1; i >= 0; --i) p = WCP_LN_C[i] - t2 * p;
    f64 a = off + t * (1.0 - t2 * p);
    if (sw) a = WCP_HPI64 - a;
    if (x < 0.0f) a = WCP_PI64 - a;
    return (y < 0.0f) ? (f32)(-a) : (f32)a;
}

/* ---- Oklab & Björn Ottosson Gamut Cusp Math ---- */

typedef struct { f32 r, g, b; } WcpRgb;
typedef struct { f32 L, a, b; } WcpLab;
typedef struct { f32 L, C; } WcpLC;
typedef struct { f32 S, T; } WcpST;
typedef struct { f32 C_0, C_mid, C_max; } WcpCs;

static inline f32 wcp_srgb_to_lin(f32 x) { return (x <= WCP_SRGB_LC) ? (x / WCP_SRGB_SL) : wcp_powf((x + WCP_SRGB_OF) / WCP_SRGB_SC, WCP_SRGB_G); }
static inline f32 wcp_lin_to_srgb(f32 x) { return (x <= WCP_SRGB_GC) ? (WCP_SRGB_SL * x) : (WCP_SRGB_SC * wcp_powf(x, WCP_SRGB_IG) - WCP_SRGB_OF); }
static inline u8 wcp_f2u8(f32 x) { return (u8)i32_clamp(0, (i32)(f32_clamp(0.0f, x, 1.0f) * WCP_255 + 0.5f), RGBA_MAX); }
static u8 g_wcp_srgb_lut[WCP_SRGB_LUT_N + 1];
static b32 g_wcp_srgb_lut_ready = 0;
static inline void wcp_ensure_srgb_lut(void) {
    if (g_wcp_srgb_lut_ready) return;
    f32 inv = 1.0f / (f32)WCP_SRGB_LUT_N;
    for (i32 i = 0; i <= WCP_SRGB_LUT_N; ++i) {
        g_wcp_srgb_lut[i] = wcp_f2u8(wcp_lin_to_srgb((f32)i * inv));
    }
    g_wcp_srgb_lut_ready = 1;
}
static inline u8 wcp_lin_to_u8_fast(f32 x) {
    if (x <= 0.0f) return 0;
    if (x >= 1.0f) return (u8)RGBA_MAX;
    return g_wcp_srgb_lut[(i32)(x * (f32)WCP_SRGB_LUT_N + 0.5f)];
}
static inline Color wcp_lin_to_col(WcpRgb c, u8 a) {
    wcp_ensure_srgb_lut();
    return rgba(wcp_lin_to_u8_fast(c.r), wcp_lin_to_u8_fast(c.g), wcp_lin_to_u8_fast(c.b), a);
}
static inline WcpRgb wcp_col_to_lin(Color c) {
    WcpRgb o = { wcp_srgb_to_lin((f32)c.r * WCP_INV255), wcp_srgb_to_lin((f32)c.g * WCP_INV255), wcp_srgb_to_lin((f32)c.b * WCP_INV255) };
    return o;
}
static inline f32 wcp_dot3(const f32 *m, f32 x, f32 y, f32 z) { return m[0] * x + m[1] * y + m[2] * z; }

static inline WcpLab wcp_lin_to_oklab(WcpRgb c) {
    f32 l = wcp_cbrt(wcp_dot3(&WCP_M1[0], c.r, c.g, c.b));
    f32 m = wcp_cbrt(wcp_dot3(&WCP_M1[WCP_RGB_CH], c.r, c.g, c.b));
    f32 s = wcp_cbrt(wcp_dot3(&WCP_M1[WCP_HEX_RGB], c.r, c.g, c.b));
    WcpLab o = { wcp_dot3(&WCP_M2[0], l, m, s), wcp_dot3(&WCP_M2[WCP_RGB_CH], l, m, s), wcp_dot3(&WCP_M2[WCP_HEX_RGB], l, m, s) };
    return o;
}
static inline WcpRgb wcp_oklab_to_lin(WcpLab c) {
    f32 l_ = c.L + WCP_IM1[0] * c.a + WCP_IM1[1] * c.b;
    f32 m_ = c.L + WCP_IM1[2] * c.a + WCP_IM1[WCP_RGB_CH] * c.b;
    f32 s_ = c.L + WCP_IM1[WCP_RGBA_CH] * c.a + WCP_IM1[WCP_MS_WL] * c.b;
    f32 l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    WcpRgb o = { wcp_dot3(&WCP_IM2[0], l, m, s), wcp_dot3(&WCP_IM2[WCP_RGB_CH], l, m, s), wcp_dot3(&WCP_IM2[WCP_HEX_RGB], l, m, s) };
    return o;
}
static inline f32 wcp_halley_step(const f32 *w, f32 l, f32 m, f32 s, f32 l1, f32 m1, f32 s1, f32 l2, f32 m2, f32 s2, f32 bias) {
    f32 f = wcp_dot3(w, l, m, s) - bias, f1 = wcp_dot3(w, l1, m1, s1), f2 = wcp_dot3(w, l2, m2, s2);
    f32 u = f1 / f32_max(WCP_EPS, f1 * f1 - 0.5f * f * f2);
    return (u >= 0.0f) ? (-f * u) : WCP_BIG;
}
static inline f32 wcp_compute_max_saturation(f32 a, f32 b) {
    i32 row = (WCP_MS_RA * a + WCP_MS_RB * b > 1.0f) ? 0 : ((WCP_MS_GA * a + WCP_MS_GB * b > 1.0f) ? 1 : 2);
    const f32 *k = WCP_MS_TBL[row];
    f32 S = k[WCP_MS_K0] + k[WCP_MS_K1] * a + k[WCP_MS_K2] * b + k[WCP_MS_K3] * a * a + k[WCP_MS_K4] * a * b;
    f32 kl = WCP_IM1[0] * a + WCP_IM1[1] * b, km = WCP_IM1[2] * a + WCP_IM1[WCP_RGB_CH] * b, ks = WCP_IM1[WCP_RGBA_CH] * a + WCP_IM1[WCP_MS_WL] * b;
    f32 l_ = 1.0f + S * kl, m_ = 1.0f + S * km, s_ = 1.0f + S * ks;
    f32 f  = wcp_dot3(&k[WCP_MS_WL], l_ * l_ * l_, m_ * m_ * m_, s_ * s_ * s_);
    f32 f1 = wcp_dot3(&k[WCP_MS_WL], WCP_D3 * kl * l_ * l_, WCP_D3 * km * m_ * m_, WCP_D3 * ks * s_ * s_);
    f32 f2 = wcp_dot3(&k[WCP_MS_WL], WCP_D6 * kl * kl * l_, WCP_D6 * km * km * m_, WCP_D6 * ks * ks * s_);
    f32 den = f1 * f1 - 0.5f * f * f2;
    if (f32_abs(den) > WCP_EPS) S -= f * f1 / den;
    return S;
}
static inline WcpLC wcp_find_cusp(f32 a, f32 b) {
    f32 sc = wcp_compute_max_saturation(a, b);
    WcpRgb rgb = wcp_oklab_to_lin((WcpLab){ 1.0f, sc * a, sc * b });
    f32 lc = wcp_cbrt(1.0f / f32_max(WCP_EPS, f32_max(rgb.r, f32_max(rgb.g, rgb.b))));
    return (WcpLC){ lc, lc * sc };
}
static inline f32 wcp_find_gamut_intersection(f32 a, f32 b, f32 L1, f32 C1, f32 L0, WcpLC cusp) {
    if (((L1 - L0) * cusp.C - (cusp.L - L0) * C1) <= 0.0f) {
        f32 d = C1 * cusp.L + cusp.C * (L0 - L1);
        return (f32_abs(d) > WCP_EPS) ? (cusp.C * L0 / d) : 0.0f;
    }
    f32 d = C1 * (cusp.L - 1.0f) + cusp.C * (L0 - L1);
    f32 t = (f32_abs(d) > WCP_EPS) ? (cusp.C * (L0 - 1.0f) / d) : 0.0f;
    f32 dL = L1 - L0, kl = WCP_IM1[0] * a + WCP_IM1[1] * b, km = WCP_IM1[2] * a + WCP_IM1[WCP_RGB_CH] * b, ks = WCP_IM1[WCP_RGBA_CH] * a + WCP_IM1[WCP_MS_WL] * b;
    f32 ldt = dL + C1 * kl, mdt = dL + C1 * km, sdt = dL + C1 * ks;
    f32 L = L0 * (1.0f - t) + t * L1, C = t * C1;
    f32 l_ = L + C * kl, m_ = L + C * km, s_ = L + C * ks;
    f32 l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    f32 l1 = WCP_D3 * ldt * l_ * l_, m1 = WCP_D3 * mdt * m_ * m_, s1 = WCP_D3 * sdt * s_ * s_;
    f32 l2 = WCP_D6 * ldt * ldt * l_, m2 = WCP_D6 * mdt * mdt * m_, s2 = WCP_D6 * sdt * sdt * s_;
    f32 tr = wcp_halley_step(&WCP_IM2[0], l, m, s, l1, m1, s1, l2, m2, s2, 1.0f);
    f32 tg = wcp_halley_step(&WCP_IM2[WCP_RGB_CH], l, m, s, l1, m1, s1, l2, m2, s2, 1.0f);
    f32 tb = wcp_halley_step(&WCP_IM2[WCP_HEX_RGB], l, m, s, l1, m1, s1, l2, m2, s2, 1.0f);
    f32 step = f32_min(tr, f32_min(tg, tb));
    if (step < WCP_BIG * 0.5f) t += step;
    return t;
}
static inline f32 wcp_toe(f32 x) {
    f32 t = WCP_TOE_K3 * x - WCP_TOE_K1;
    return 0.5f * (t + wcp_sqrt(t * t + WCP_TOE_4 * WCP_TOE_K2 * WCP_TOE_K3 * x));
}
static inline f32 wcp_toe_inv(f32 x) { return (x * x + WCP_TOE_K1 * x) / (WCP_TOE_K3 * (x + WCP_TOE_K2)); }
static inline WcpST wcp_to_st(WcpLC c) { return (WcpST){ c.C / f32_max(WCP_EPS, c.L), c.C / f32_max(WCP_EPS, 1.0f - c.L) }; }
static inline f32 wcp_eval_st(const f32 *p, f32 a_, f32 b_) {
    return p[0] + 1.0f / (p[1] + p[2] * b_ + a_ * (p[WCP_RGB_CH] + p[WCP_RGBA_CH] * b_ +
           a_ * (p[WCP_MS_WL] + p[WCP_MS_WM] * b_ + a_ * (p[WCP_MS_WS] + p[WCP_HEX_RGBA] * b_ + p[WCP_MAT_LEN] * a_))));
}
static inline WcpCs wcp_get_cs(f32 L, f32 a_, f32 b_) {
    WcpLC cusp = wcp_find_cusp(a_, b_);
    f32 C_max = wcp_find_gamut_intersection(a_, b_, L, 1.0f, L, cusp);
    WcpST smax = wcp_to_st(cusp);
    f32 k = C_max / f32_max(WCP_EPS, f32_min(L * smax.S, (1.0f - L) * smax.T));
    f32 ca = f32_max(WCP_EPS, L * wcp_eval_st(WCP_STM_S, a_, b_)), cb = f32_max(WCP_EPS, (1.0f - L) * wcp_eval_st(WCP_STM_T, a_, b_));
    f32 C_mid = WCP_CS_CMID * k * wcp_sqrt(wcp_sqrt(1.0f / (1.0f / (ca * ca * ca * ca) + 1.0f / (cb * cb * cb * cb))));
    f32 c0a = f32_max(WCP_EPS, L * WCP_CS_CA), c0b = f32_max(WCP_EPS, (1.0f - L) * WCP_CS_CB);
    return (WcpCs){ wcp_sqrt(1.0f / (1.0f / (c0a * c0a) + 1.0f / (c0b * c0b))), C_mid, C_max };
}
static inline f32 wcp_wrap01(f32 x) {
    f32 f = x - f32_floor(x);
    return (f < 0.0f) ? (f + 1.0f) : f;
}

/* ---- Public Freestanding Color Conversion API ---- */

static Color w_oklch_to_srgb(f32 L, f32 C, f32 h_deg, u8 alpha) {
    f32 rad = h_deg * (WCP_PI / WCP_DEG180);
    return wcp_lin_to_col(wcp_oklab_to_lin((WcpLab){ f32_clamp(0.0f, L, 1.0f), f32_max(0.0f, C) * wcp_cos(rad), f32_max(0.0f, C) * wcp_sin(rad) }), alpha);
}
static void w_srgb_to_oklch(Color c, f32 *out_L, f32 *out_C, f32 *out_h_deg) {
    WcpLab lab = wcp_lin_to_oklab(wcp_col_to_lin(c));
    f32 C = wcp_sqrt(lab.a * lab.a + lab.b * lab.b), h = (C > WCP_EPS) ? (wcp_atan2(lab.b, lab.a) * (WCP_DEG180 / WCP_PI)) : 0.0f;
    if (h < 0.0f) h += WCP_DEG360;
    if (out_L) *out_L = f32_clamp(0.0f, lab.L, 1.0f);
    if (out_C) *out_C = C;
    if (out_h_deg) *out_h_deg = h;
}
static Color w_okhsl_to_srgb(f32 h_turns, f32 s, f32 l, u8 alpha) {
    l = f32_clamp(0.0f, l, 1.0f);
    s = f32_clamp(0.0f, s, 1.0f);
    if (l >= 1.0f) return rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, alpha);
    if (l <= 0.0f) return rgba(0, 0, 0, alpha);
    f32 a_ = wcp_cos(WCP_TAU * h_turns), b_ = wcp_sin(WCP_TAU * h_turns), L = wcp_toe_inv(l), C = 0.0f;
    WcpCs cs = wcp_get_cs(L, a_, b_);
    if (s < WCP_HSL_MID) {
        f32 t = WCP_HSL_INV * s, k1 = WCP_HSL_MID * cs.C_0, k2 = 1.0f - k1 / f32_max(WCP_EPS, cs.C_mid);
        C = t * k1 / f32_max(WCP_EPS, 1.0f - k2 * t);
    } else {
        f32 t = (s - WCP_HSL_MID) / (1.0f - WCP_HSL_MID);
        f32 k1 = (1.0f - WCP_HSL_MID) * cs.C_mid * cs.C_mid * WCP_HSL_INV * WCP_HSL_INV / f32_max(WCP_EPS, cs.C_0);
        f32 k2 = 1.0f - k1 / f32_max(WCP_EPS, cs.C_max - cs.C_mid);
        C = cs.C_mid + t * k1 / f32_max(WCP_EPS, 1.0f - k2 * t);
    }
    return wcp_lin_to_col(wcp_oklab_to_lin((WcpLab){ L, C * a_, C * b_ }), alpha);
}
static void w_srgb_to_okhsl(Color c, f32 *out_h, f32 *out_s, f32 *out_l) {
    WcpLab lab = wcp_lin_to_oklab(wcp_col_to_lin(c));
    f32 C = wcp_sqrt(lab.a * lab.a + lab.b * lab.b), l = f32_clamp(0.0f, wcp_toe(f32_clamp(0.0f, lab.L, 1.0f)), 1.0f);
    if (C < WCP_EPS || l <= WCP_EPS || l >= 1.0f - WCP_EPS) {
        if (out_h) *out_h = 0.0f;
        if (out_s) *out_s = 0.0f;
        if (out_l) *out_l = l;
        return;
    }
    f32 h = wcp_wrap01(0.5f + 0.5f * wcp_atan2(-lab.b, -lab.a) / WCP_PI), s = 0.0f;
    WcpCs cs = wcp_get_cs(lab.L, lab.a / C, lab.b / C);
    if (C < cs.C_mid) {
        f32 k1 = WCP_HSL_MID * cs.C_0, k2 = 1.0f - k1 / f32_max(WCP_EPS, cs.C_mid);
        s = (C / f32_max(WCP_EPS, k1 + k2 * C)) * WCP_HSL_MID;
    } else {
        f32 k1 = (1.0f - WCP_HSL_MID) * cs.C_mid * cs.C_mid * WCP_HSL_INV * WCP_HSL_INV / f32_max(WCP_EPS, cs.C_0);
        f32 k2 = 1.0f - k1 / f32_max(WCP_EPS, cs.C_max - cs.C_mid), d = C - cs.C_mid;
        s = WCP_HSL_MID + (1.0f - WCP_HSL_MID) * (d / f32_max(WCP_EPS, k1 + k2 * d));
    }
    if (out_h) *out_h = h;
    if (out_s) *out_s = f32_clamp(0.0f, s, 1.0f);
    if (out_l) *out_l = l;
}
static inline f32 wcp_okhsv_scale(f32 a_, f32 b_, f32 L_v, f32 C_v) {
    f32 L_vt = wcp_toe_inv(L_v), C_vt = C_v * L_vt / f32_max(WCP_EPS, L_v);
    WcpRgb sc = wcp_oklab_to_lin((WcpLab){ L_vt, a_ * C_vt, b_ * C_vt });
    return wcp_cbrt(1.0f / f32_max(WCP_EPS, f32_max(sc.r, f32_max(sc.g, sc.b))));
}
static Color w_okhsv_to_srgb(f32 h_turns, f32 s, f32 v, u8 alpha) {
    s = f32_clamp(0.0f, s, 1.0f);
    v = f32_clamp(0.0f, v, 1.0f);
    if (v <= 0.0f) return rgba(0, 0, 0, alpha);
    f32 a_ = wcp_cos(WCP_TAU * h_turns), b_ = wcp_sin(WCP_TAU * h_turns);
    WcpST smax = wcp_to_st(wcp_find_cusp(a_, b_));
    f32 k = 1.0f - WCP_HSV_S0 / f32_max(WCP_EPS, smax.S);
    f32 den = f32_max(WCP_EPS, WCP_HSV_S0 + smax.T - smax.T * k * s);
    f32 L_v = 1.0f - s * WCP_HSV_S0 / den, C_v = s * smax.T * WCP_HSV_S0 / den;
    f32 L = v * L_v, L_new = wcp_toe_inv(L), C = (v * C_v) * L_new / f32_max(WCP_EPS, L);
    f32 sc = wcp_okhsv_scale(a_, b_, L_v, C_v);
    return wcp_lin_to_col(wcp_oklab_to_lin((WcpLab){ L_new * sc, C * sc * a_, C * sc * b_ }), alpha);
}
static void w_srgb_to_okhsv(Color c, f32 *out_h, f32 *out_s, f32 *out_v) {
    WcpLab lab = wcp_lin_to_oklab(wcp_col_to_lin(c));
    f32 C = wcp_sqrt(lab.a * lab.a + lab.b * lab.b);
    if (C < WCP_EPS || lab.L <= WCP_EPS) {
        if (out_h) *out_h = 0.0f;
        if (out_s) *out_s = 0.0f;
        if (out_v) *out_v = f32_clamp(0.0f, wcp_toe(f32_clamp(0.0f, lab.L, 1.0f)), 1.0f);
        return;
    }
    f32 a_ = lab.a / C, b_ = lab.b / C, h = wcp_wrap01(0.5f + 0.5f * wcp_atan2(-lab.b, -lab.a) / WCP_PI);
    WcpST smax = wcp_to_st(wcp_find_cusp(a_, b_));
    f32 k = 1.0f - WCP_HSV_S0 / f32_max(WCP_EPS, smax.S), t = smax.T / f32_max(WCP_EPS, C + lab.L * smax.T);
    f32 L_v = t * lab.L, C_v = t * C, sc = wcp_okhsv_scale(a_, b_, L_v, C_v);
    f32 L_toe = wcp_toe(f32_clamp(0.0f, lab.L / sc, 1.0f));
    if (out_h) *out_h = h;
    if (out_s) *out_s = f32_clamp(0.0f, (WCP_HSV_S0 + smax.T) * C_v / f32_max(WCP_EPS, smax.T * WCP_HSV_S0 + smax.T * k * C_v), 1.0f);
    if (out_v) *out_v = f32_clamp(0.0f, L_toe / f32_max(WCP_EPS, L_v), 1.0f);
}

/* ---- Internal Hex, Checkerboard & Rendering Helpers ---- */

static inline b32 wcp_col_eq(Color a, Color b) { return (a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a) ? 1 : 0; }
static inline i32 wcp_hex_dig(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return WCP_DEC_BASE + (i32)(c - 'a');
    if (c >= 'A' && c <= 'F') return WCP_DEC_BASE + (i32)(c - 'A');
    return IDX_NONE;
}
static inline void wcp_fmt_hex(Color c, b32 show_a, char *buf, isize cap) {
    static const char kH[] = "0123456789ABCDEF";
    u8 ch[WCP_RGBA_CH] = { c.r, c.g, c.b, c.a };
    i32 n = show_a ? WCP_RGBA_CH : WCP_RGB_CH;
    if (!buf || cap < (isize)(n * 2 + 2)) return;
    buf[0] = '#';
    for (i32 i = 0; i < n; ++i) {
        buf[1 + i * 2] = kH[(ch[i] >> WCP_HEX_SHIFT) & WCP_HEX_MASK];
        buf[2 + i * 2] = kH[ch[i] & WCP_HEX_MASK];
    }
    buf[1 + n * 2] = 0;
}
static inline b32 wcp_parse_hex(Str s, u8 def_a, Color *out) {
    s = str_trim(s);
    if (s.len > 0 && s.data[0] == '#') {
        s.data++;
        s.len--;
    }
    if (s.len != WCP_HEX_RGB && s.len != WCP_HEX_RGBA) return 0;
    u8 ch[WCP_RGBA_CH] = { 0, 0, 0, def_a };
    for (isize i = 0; i < s.len / 2; ++i) {
        i32 hi = wcp_hex_dig(s.data[i * 2]), lo = wcp_hex_dig(s.data[i * 2 + 1]);
        if (hi < 0 || lo < 0) return 0;
        ch[i] = (u8)((hi << WCP_HEX_SHIFT) | lo);
    }
    if (out) *out = rgba(ch[0], ch[1], ch[2], ch[WCP_RGB_CH]);
    return 1;
}
static inline void wcp_draw_checker(SwCanvas *c, Rect r) {
    Rect cr = rect_intersect(r, c->clip);
    if (!c || !c->pixels || cr.w <= 0 || cr.h <= 0) return;
    canvas_note_dirty_y(c, cr.y);
    UI_VERIFY_STAMP_R(c, cr);
    u32 c0 = color_pack_xrgb(rgba(WCP_CHK_LO, WCP_CHK_LO, WCP_CHK_LO, RGBA_MAX));
    u32 c1 = color_pack_xrgb(rgba(WCP_CHK_HI, WCP_CHK_HI, WCP_CHK_HI, RGBA_MAX));
    for (i32 y = cr.y; y < cr.y + cr.h; ++y) {
        i32 cy = (y - r.y) / WCP_CHK_PX;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = cr.x; x < cr.x + cr.w; ++x) row[x] = ((((x - r.x) / WCP_CHK_PX + cy) & 1) == 0) ? c1 : c0;
    }
}
static inline void wcp_fill_swatch(SwCanvas *c, Rect r, Color col) {
    if (col.a < RGBA_MAX) wcp_draw_checker(c, r);
    draw_rect_fill(c, r, col);
}
static inline Color wcp_eval_mode(WColorSpace mode, f32 h, f32 s, f32 l, u8 alpha) {
    if (mode == WCP_OKHSV) return w_okhsv_to_srgb(h, s, l, alpha);
    if (mode == WCP_OKLCH) return w_oklch_to_srgb(l, s * WCP_OKLCH_MAX_C, h * WCP_DEG360, alpha);
    return w_okhsl_to_srgb(h, s, l, alpha);
}
static inline void wcp_sync_coords(WColorPicker *cp) {
    f32 nh = cp->h, ns = 0.0f, nl = 0.0f;
    if (cp->mode == WCP_OKHSV) w_srgb_to_okhsv(cp->color, &nh, &ns, &nl);
    else if (cp->mode == WCP_OKLCH) {
        f32 C = 0.0f, hd = 0.0f;
        w_srgb_to_oklch(cp->color, &nl, &C, &hd);
        nh = hd / WCP_DEG360;
        ns = f32_clamp(0.0f, C / WCP_OKLCH_MAX_C, 1.0f);
    } else w_srgb_to_okhsl(cp->color, &nh, &ns, &nl);
    if (ns > WCP_EPS) cp->h = wcp_wrap01(nh);
    cp->s = f32_clamp(0.0f, ns, 1.0f);
    cp->l = f32_clamp(0.0f, nl, 1.0f);
    cp->alpha = cp->color.a;
}
static inline void wcp_sync_hex(WColorPicker *cp) {
    char hb[WCP_HEX_CAP];
    wcp_fmt_hex(cp->color, cp->show_alpha, hb, (isize)sizeof(hb));
    textbox_set(&cp->hex_box, str_from_cstr(hb));
}
static b32 wcp_handle_drag(const UiFrame *uf, Rect r, b32 *drag, b32 *hex_foc, f32 *ox, f32 *oy) {
    b32 hot = uf->allow_input && ui_region_contains(r, uf->inp->mouse_x, uf->inp->mouse_y);
    if (hot && uf->cursor) *uf->cursor = OS_CURSOR_HAND;
    if (hot && uf->inp->btn_pressed[OS_MBTN_LEFT]) {
        *drag = 1;
        *hex_foc = 0;
    }
    if (!*drag) return 0;
    if (ox) *ox = f32_clamp(0.0f, (f32)(uf->inp->mouse_x - r.x) / (f32)i32_max(1, r.w - 1), 1.0f);
    if (oy) *oy = f32_clamp(0.0f, (f32)(uf->inp->mouse_y - r.y) / (f32)i32_max(1, r.h - 1), 1.0f);
    return 1;
}

/* ---- Public Swatch Row & Picker API ---- */

static b32 w_color_swatch_row(UiFrame *f, const UiStyle *st, Rect r, Str label,
                              Color cur, Color def_col, b32 *out_reverted) {
    if (out_reverted) *out_reverted = 0;
    if (!f || !f->c || r.w <= 0 || r.h <= 0) return 0;
    UiFrame uf = *f;
    if (st) uf.style = st;
    const UiStyle *us = uf.style;
    f32 z = (uf.scale > 0.0f) ? uf.scale : 1.0f;
    i32 gap = ui_sc(z, WCP_GAP_DP, WCP_GAP_MIN), sw_sz = i32_min(r.h - 2, ui_sc(z, WCP_SWBOX_DP, WCP_SW_BOX_MIN)), fpx = ui_font_px(z, WCP_FONT_DP);
    b32 mod = !wcp_col_eq(cur, def_col);

    ui_surface_begin(uf.c, STR("color_swatch_row"), r, UI_WF_NONE);
    Rect rem = r, rev_r = rect_make(0, 0, 0, 0);
    if (mod) {
        rev_r = rect_center_y(rect_cut_right(&rem, ui_sc(z, WCP_REV_DP, WCP_REV_MIN)), sw_sz);
        (void)rect_cut_right(&rem, gap);
    }
    Rect hit_r = rem;
    Rect sw_r = rect_center_y(rect_cut_left(&rem, sw_sz), sw_sz);
    (void)rect_cut_left(&rem, gap);

    UI_VERIFY_SCOPE_BEGIN(uf.c, UI_WT_BUTTON, UI_WK_INTERACTIVE, label, hit_r, UI_WF_ENABLED, "base/base_ui.h", __FILE__, __LINE__);
    b32 hot = uf.allow_input && ui_region_contains(hit_r, uf.inp->mouse_x, uf.inp->mouse_y);
    if (hot && uf.cursor) *uf.cursor = OS_CURSOR_HAND;
    if (hot) draw_rect_fill(uf.c, hit_r, us->hover_bg);
    wcp_fill_swatch(uf.c, sw_r, cur);
    draw_rect_outline(uf.c, sw_r, hot ? us->active_border : us->panel_border, 1);
    if (rem.w > WCP_PAD_MIN && label.len > 0) {
        char eb[WCP_ELL_CAP];
        Str fit = ui_ellipsize_text(label, OS_FONT_REGULAR, fpx, rem.w, eb, (isize)sizeof(eb));
        OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, fpx);
        canvas_push_clip(uf.c, rem);
        draw_text(uf.c, OS_FONT_REGULAR, fpx, rem.x, rem.y + (rem.h - fm.line_height) / 2, fit, us->text);
        canvas_pop_clip(uf.c);
    }
    b32 clicked = (hot && uf.inp->btn_pressed[OS_MBTN_LEFT]) ? 1 : 0;
    UI_VERIFY_SCOPE_END(uf.c);

    if (mod && rev_r.w > 0 && rev_r.h > 0 && ui_icon_button(&uf, rev_r, DRAW_ICON_REFRESH, 1, 0, 0, 0).clicked && out_reverted) *out_reverted = 1;
    ui_surface_end(uf.c);
    return clicked;
}

static void w_color_picker_set(WColorPicker *cp, Color c, Color def_col, b32 has_def, b32 show_alpha) {
    if (!cp) return;
    cp->color = c;
    cp->default_color = def_col;
    cp->has_default = has_def ? 1 : 0;
    cp->show_alpha = show_alpha ? 1 : 0;
    cp->initialized = 1;
    cp->drag_plane = cp->drag_hue = cp->drag_alpha = cp->hex_focused = 0;
    wcp_sync_coords(cp);
    wcp_sync_hex(cp);
}

typedef struct {
    b32         valid;
    WColorSpace mode;
    f32         h;
    i32         rw, rh, gw, gh;
    u32        *grid;
    usize       cap;
} WcpPlaneCache;

typedef struct {
    b32  valid;
    i32  rh;
    u32  rows[WCP_HUE_CACHE_MAX_H];
} WcpHueCache;

static WcpPlaneCache g_wcp_plane_cache;
static WcpHueCache   g_wcp_hue_cache;

static void wcp_rebuild_plane_cache(WColorSpace mode, f32 h, i32 rw, i32 rh) {
    i32 gw = i32_clamp(1, (rw + WCP_STEP_PX - 1) / WCP_STEP_PX, WCP_PLANE_CACHE_MAX_G);
    i32 gh = i32_clamp(1, (rh + WCP_STEP_PX - 1) / WCP_STEP_PX, WCP_PLANE_CACHE_MAX_G);
    usize need = (usize)gw * (usize)gh;
    if (need > g_wcp_plane_cache.cap) {
        u32 *nb = (u32 *)os_mem_realloc(g_wcp_plane_cache.grid, need * sizeof(u32));
        if (!nb) return;
        g_wcp_plane_cache.grid = nb;
        g_wcp_plane_cache.cap = need;
    }
    wcp_ensure_srgb_lut();
    f32 inv_w = 1.0f / (f32)i32_max(1, rw - 1), inv_h = 1.0f / (f32)i32_max(1, rh - 1);
    f32 ang = WCP_TAU * wcp_wrap01(h);
    f32 a_ = wcp_cos(ang), b_ = wcp_sin(ang);
    WcpLC cusp = wcp_find_cusp(a_, b_);
    WcpST smax = wcp_to_st(cusp);
    f32 st_s = wcp_eval_st(WCP_STM_S, a_, b_);
    f32 st_t = wcp_eval_st(WCP_STM_T, a_, b_);
    f32 s0 = WCP_HSV_S0;
    f32 k_hsv = (smax.S > WCP_EPS) ? (1.0f - s0 / smax.S) : 0.0f;
    for (i32 gy = 0; gy < gh; ++gy) {
        i32 sy = gy * WCP_STEP_PX;
        f32 l = 1.0f - (f32)sy * inv_h;
        u32 *dst = g_wcp_plane_cache.grid + (usize)gy * (usize)gw;
        f32 L_hsl = 0.0f;
        WcpCs cs = {0};
        if (mode == WCP_OKHSL && l > 0.0f && l < 1.0f) {
            L_hsl = wcp_toe_inv(l);
            f32 cmax = wcp_find_gamut_intersection(a_, b_, L_hsl, 1.0f, L_hsl, cusp);
            f32 kk = cmax / f32_max(WCP_EPS, f32_min(L_hsl * smax.S, (1.0f - L_hsl) * smax.T));
            f32 ca = f32_max(WCP_EPS, L_hsl * st_s), cb = f32_max(WCP_EPS, (1.0f - L_hsl) * st_t);
            f32 cmid = WCP_CS_CMID * kk * wcp_sqrt(wcp_sqrt(1.0f / (1.0f / (ca * ca * ca * ca) + 1.0f / (cb * cb * cb * cb))));
            f32 c0a = f32_max(WCP_EPS, L_hsl * WCP_CS_CA), c0b = f32_max(WCP_EPS, (1.0f - L_hsl) * WCP_CS_CB);
            cs = (WcpCs){ wcp_sqrt(1.0f / (1.0f / (c0a * c0a) + 1.0f / (c0b * c0b))), cmid, cmax };
        }
        for (i32 gx = 0; gx < gw; ++gx) {
            f32 s = f32_clamp(0.0f, (f32)(gx * WCP_STEP_PX) * inv_w, 1.0f);
            WcpLab lab = {0};
            if (mode == WCP_OKHSL) {
                if (l >= 1.0f) {
                    dst[gx] = color_pack_xrgb(rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
                    continue;
                }
                if (l <= 0.0f) {
                    dst[gx] = color_pack_xrgb(rgba(0, 0, 0, RGBA_MAX));
                    continue;
                }
                f32 C = 0.0f;
                if (s < WCP_HSL_MID) {
                    f32 t = WCP_HSL_INV * s, k0 = 0.0f, k1 = WCP_HSL_MID * cs.C_0;
                    f32 k2 = 1.0f - k1 / f32_max(WCP_EPS, cs.C_mid);
                    C = k0 + t * k1 / f32_max(WCP_EPS, 1.0f - k2 * t);
                } else {
                    f32 t = (s - WCP_HSL_MID) / (1.0f - WCP_HSL_MID), k0 = cs.C_mid;
                    f32 k1 = (1.0f - WCP_HSL_MID) * cs.C_mid * cs.C_mid / f32_max(WCP_EPS, WCP_HSL_MID * cs.C_0);
                    f32 k2 = 1.0f - k1 / f32_max(WCP_EPS, cs.C_max - cs.C_mid);
                    C = k0 + t * k1 / f32_max(WCP_EPS, 1.0f - k2 * t);
                }
                lab = (WcpLab){ L_hsl, C * a_, C * b_ };
            } else if (mode == WCP_OKHSV) {
                f32 L_v = 1.0f - s * s0 / f32_max(WCP_EPS, s0 + smax.T - smax.T * k_hsv * s);
                f32 C_v = s * smax.T * s0 / f32_max(WCP_EPS, s0 + smax.T - smax.T * k_hsv * s);
                f32 L = l * L_v, C = l * C_v;
                f32 lv_t = wcp_toe(L_v);
                if (L_v > WCP_EPS) {
                    f32 sc = lv_t / L_v;
                    L *= sc;
                    C *= sc;
                }
                lab = (WcpLab){ wcp_toe_inv(L), C * a_, C * b_ };
            } else {
                f32 C = s * WCP_OKLCH_MAX_C;
                lab = (WcpLab){ f32_clamp(0.0f, l, 1.0f), C * a_, C * b_ };
            }
            dst[gx] = color_pack_xrgb(wcp_lin_to_col(wcp_oklab_to_lin(lab), RGBA_MAX));
        }
    }
    g_wcp_plane_cache.valid = 1;
    g_wcp_plane_cache.mode = mode;
    g_wcp_plane_cache.h = h;
    g_wcp_plane_cache.rw = rw;
    g_wcp_plane_cache.rh = rh;
    g_wcp_plane_cache.gw = gw;
    g_wcp_plane_cache.gh = gh;
}

static void wcp_draw_plane(SwCanvas *c, const WColorPicker *cp, Rect r) {
    Rect cr = rect_intersect(r, c->clip);
    if (!c || !c->pixels || cr.w <= 0 || cr.h <= 0) return;
    canvas_note_dirty_y(c, cr.y);
    UI_VERIFY_STAMP_R(c, cr);
    if (!g_wcp_plane_cache.valid || g_wcp_plane_cache.mode != cp->mode ||
        g_wcp_plane_cache.h != cp->h || g_wcp_plane_cache.rw != r.w || g_wcp_plane_cache.rh != r.h) {
        wcp_rebuild_plane_cache(cp->mode, cp->h, r.w, r.h);
    }
    if (g_wcp_plane_cache.valid && g_wcp_plane_cache.grid) {
        i32 gw = g_wcp_plane_cache.gw, gh = g_wcp_plane_cache.gh;
        for (i32 y = cr.y; y < cr.y + cr.h; ++y) {
            i32 gy = i32_clamp(0, (y - r.y) / WCP_STEP_PX, gh - 1);
            const u32 *src = g_wcp_plane_cache.grid + (usize)gy * (usize)gw;
            u32 *row = c->pixels + (usize)y * (usize)c->w;
            for (i32 x = cr.x; x < cr.x + cr.w; ++x) {
                i32 gx = i32_clamp(0, (x - r.x) / WCP_STEP_PX, gw - 1);
                row[x] = src[gx];
            }
        }
    }
    f32 rpad = (f32)(WCP_RING_OUT + WCP_RING_BDR);
    f32 min_x = (f32)r.x + rpad;
    f32 max_x = (f32)(r.x + r.w - 1) - rpad;
    f32 min_y = (f32)r.y + rpad;
    f32 max_y = (f32)(r.y + r.h - 1) - rpad;
    f32 cx = (f32)r.x + f32_clamp(0.0f, cp->s, 1.0f) * (f32)i32_max(1, r.w - 1);
    f32 cy = (f32)r.y + (1.0f - f32_clamp(0.0f, cp->l, 1.0f)) * (f32)i32_max(1, r.h - 1);
    if (max_x >= min_x) cx = f32_clamp(min_x, cx, max_x);
    if (max_y >= min_y) cy = f32_clamp(min_y, cy, max_y);
    canvas_push_clip(c, r);
    draw_circle_aa(c, cx, cy, (f32)WCP_RING_OUT, rgba(0, 0, 0, 0), rgba(0, 0, 0, RGBA_MAX), (f32)WCP_RING_BDR);
    draw_circle_aa(c, cx, cy, (f32)WCP_RING_IN, rgba(0, 0, 0, 0), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX), 1.0f);
    canvas_pop_clip(c);
}

static b32 wcp_vstrip_widget(const UiFrame *uf, WColorPicker *cp, Rect r, b32 is_alpha) {
    if (r.w <= 2 || r.h <= 2) return 0;
    UI_VERIFY_SCOPE_BEGIN(uf->c, UI_WT_SLIDER, UI_WK_INTERACTIVE, is_alpha ? STR("alpha_strip") : STR("hue_strip"),
                          r, UI_WF_ENABLED, "base/base_ui.h", __FILE__, __LINE__);
    f32 ny = 0.0f;
    b32 ch = wcp_handle_drag(uf, r, is_alpha ? &cp->drag_alpha : &cp->drag_hue, &cp->hex_focused, 0, &ny);
    if (ch) {
        if (is_alpha) {
            cp->alpha = wcp_f2u8(1.0f - ny);
            cp->color.a = cp->alpha;
        } else {
            cp->h = ny;
            cp->color = wcp_eval_mode(cp->mode, cp->h, cp->s, cp->l, cp->alpha);
        }
        wcp_sync_hex(cp);
    }
    Rect cr = rect_intersect(r, uf->c->clip);
    if (uf->c->pixels && cr.w > 0 && cr.h > 0) {
        if (is_alpha) wcp_draw_checker(uf->c, r);
        else {
            canvas_note_dirty_y(uf->c, cr.y);
            UI_VERIFY_STAMP_R(uf->c, cr);
        }
        f32 inv_h = 1.0f / (f32)i32_max(1, r.h - 1);
        if (!is_alpha && r.h <= WCP_HUE_CACHE_MAX_H && (!g_wcp_hue_cache.valid || g_wcp_hue_cache.rh != r.h)) {
            for (i32 hy = 0; hy < r.h; ++hy) {
                g_wcp_hue_cache.rows[hy] = color_pack_xrgb(w_okhsl_to_srgb((f32)hy * inv_h, WCP_HUE_S, WCP_HUE_L, RGBA_MAX));
            }
            g_wcp_hue_cache.rh = r.h;
            g_wcp_hue_cache.valid = 1;
        }
        for (i32 y = cr.y; y < cr.y + cr.h; ++y) {
            i32 ry = y - r.y;
            f32 t = (f32)ry * inv_h;
            u32 *row = uf->c->pixels + (usize)y * (usize)uf->c->w;
            if (is_alpha) {
                u8 a = wcp_f2u8(1.0f - t);
                for (i32 x = cr.x; x < cr.x + cr.w; ++x) row[x] = blend_xrgb(row[x], cp->color.r, cp->color.g, cp->color.b, a);
            } else {
                u32 hcol = (g_wcp_hue_cache.valid && ry >= 0 && ry < g_wcp_hue_cache.rh)
                               ? g_wcp_hue_cache.rows[ry]
                               : color_pack_xrgb(w_okhsl_to_srgb(t, WCP_HUE_S, WCP_HUE_L, RGBA_MAX));
                fill_u32_span(row + (usize)cr.x, (usize)cr.w, hcol);
            }
        }
        f32 ind = is_alpha ? (1.0f - (f32)cp->alpha * WCP_INV255) : cp->h;
        i32 iy = r.y + (i32)(f32_clamp(0.0f, ind, 1.0f) * (f32)i32_max(1, r.h - 1) + 0.5f);
        draw_rect_fill(uf->c, rect_make(r.x, i32_clamp(r.y, iy - 1, r.y + r.h - WCP_IND_H), r.w, WCP_IND_H), rgba(0, 0, 0, RGBA_MAX));
        draw_rect_fill(uf->c, rect_make(r.x + 1, i32_clamp(r.y, iy, r.y + r.h - 1), i32_max(0, r.w - 2), 1), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
    }
    draw_rect_outline(uf->c, r, uf->style->panel_border, 1);
    UI_VERIFY_SCOPE_END(uf->c);
    return ch;
}

static b32 w_color_picker_draw(UiFrame *f, const UiStyle *st, WColorPicker *cp,
                               Rect r, Arena *scratch, b32 *out_reverted) {
    if (out_reverted) *out_reverted = 0;
    if (!f || !f->c || !cp || r.w <= 0 || r.h <= 0) return 0;
    if (!cp->initialized) w_color_picker_set(cp, cp->color, cp->default_color, cp->has_default, cp->show_alpha);
    UiFrame uf = *f;
    if (st) uf.style = st;
    const UiStyle *us = uf.style;
    f32 z = (uf.scale > 0.0f) ? uf.scale : 1.0f;
    b32 changed = 0;
    i32 pad = ui_sc(z, WCP_PAD_DP, WCP_PAD_MIN), gap = ui_sc(z, WCP_GAP_DP, WCP_GAP_MIN);
    i32 strip_w = ui_sc(z, WCP_STRIP_DP, WCP_STRIP_MIN), fpx = ui_font_px(z, WCP_FONT_DP), ifpx = ui_font_px(z, WCP_IFONT_DP);

    ui_surface_begin(uf.c, STR("color_picker"), r, UI_WF_NONE);
    draw_rect_fill(uf.c, r, us->panel_bg);
    draw_rect_outline(uf.c, r, us->panel_border, 1);

    Rect rem = rect_pad(r, pad), tabs_r = rect_cut_top(&rem, ui_sc(z, WCP_TAB_DP, WCP_TAB_MIN));
    (void)rect_cut_top(&rem, gap);
    static const char *const kModes[WCP_MODE_COUNT] = { "Okhsl", "Okhsv", "OKLCH" };
    i32 tw = i32_max(1, (tabs_r.w - gap * (WCP_MODE_COUNT - 1)) / WCP_MODE_COUNT);
    for (i32 i = 0; i < WCP_MODE_COUNT; ++i) {
        Rect br = (i + 1 == WCP_MODE_COUNT) ? tabs_r : rect_cut_left(&tabs_r, tw);
        if (i + 1 < WCP_MODE_COUNT) (void)rect_cut_left(&tabs_r, gap);
        b32 is_cur = (cp->mode == (WColorSpace)i) ? 1 : 0;
        if (ui_button(&uf, br, str_from_cstr(kModes[i]), fpx, 1, is_cur, is_cur, 0).clicked && !is_cur) {
            cp->mode = (WColorSpace)i;
            wcp_sync_coords(cp);
            if (uf.needs_redraw) *uf.needs_redraw = 1;
        }
    }

    Rect info_r = rect_cut_bottom(&rem, ui_sc(z, WCP_INFO_DP, WCP_INFO_MIN));
    (void)rect_cut_bottom(&rem, gap);
    Rect hr = rect_cut_bottom(&rem, ui_sc(z, WCP_ROW_DP, WCP_ROW_MIN));
    (void)rect_cut_bottom(&rem, gap);
    Rect alpha_r = rect_make(0, 0, 0, 0);
    if (cp->show_alpha) {
        alpha_r = rect_cut_right(&rem, strip_w);
        (void)rect_cut_right(&rem, gap);
    }
    Rect hue_r = rect_cut_right(&rem, strip_w);
    (void)rect_cut_right(&rem, gap);
    Rect plane_r = rem;

    if (!uf.inp->btn_down[OS_MBTN_LEFT]) cp->drag_plane = cp->drag_hue = cp->drag_alpha = 0;

    if (plane_r.w > 2 && plane_r.h > 2) {
        UI_VERIFY_SCOPE_BEGIN(uf.c, UI_WT_SLIDER, UI_WK_INTERACTIVE, STR("color_plane"), plane_r, UI_WF_ENABLED, "base/base_ui.h", __FILE__, __LINE__);
        f32 nx = 0.0f, ny = 0.0f;
        if (wcp_handle_drag(&uf, plane_r, &cp->drag_plane, &cp->hex_focused, &nx, &ny)) {
            cp->s = nx;
            cp->l = 1.0f - ny;
            cp->color = wcp_eval_mode(cp->mode, cp->h, cp->s, cp->l, cp->alpha);
            wcp_sync_hex(cp);
            changed = 1;
        }
        wcp_draw_plane(uf.c, cp, plane_r);
        draw_rect_outline(uf.c, plane_r, us->panel_border, 1);
        UI_VERIFY_SCOPE_END(uf.c);
    }
    changed |= wcp_vstrip_widget(&uf, cp, hue_r, 0);
    if (cp->show_alpha) changed |= wcp_vstrip_widget(&uf, cp, alpha_r, 1);

    Rect cmp_r = rect_cut_left(&hr, ui_sc(z, WCP_SW_DP, WCP_SW_MIN));
    (void)rect_cut_left(&hr, gap);
    if (cmp_r.w > 2 && cmp_r.h > 2) {
        if (cp->has_default) {
            i32 hw = cmp_r.w / 2;
            wcp_fill_swatch(uf.c, rect_make(cmp_r.x, cmp_r.y, hw, cmp_r.h), cp->default_color);
            wcp_fill_swatch(uf.c, rect_make(cmp_r.x + hw, cmp_r.y, cmp_r.w - hw, cmp_r.h), cp->color);
        } else wcp_fill_swatch(uf.c, cmp_r, cp->color);
        draw_rect_outline(uf.c, cmp_r, us->panel_border, 1);
    }

    b32 can_rev = (cp->has_default && !wcp_col_eq(cp->color, cp->default_color)) ? 1 : 0;
    Rect rev_r = rect_make(0, 0, 0, 0);
    if (can_rev) {
        rev_r = rect_cut_right(&hr, ui_sc(z, WCP_REV_DP, WCP_REV_MIN));
        (void)rect_cut_right(&hr, gap);
    }

    if (ui_textbox(&uf, hr, &cp->hex_box, STR("#RRGGBB"), cp->hex_focused)) {
        if (!cp->hex_focused) textbox_select_all(&cp->hex_box);
        cp->hex_focused = 1;
    } else if (uf.allow_input && uf.inp->btn_pressed[OS_MBTN_LEFT] && !ui_region_contains(hr, uf.inp->mouse_x, uf.inp->mouse_y)) {
        cp->hex_focused = 0;
    }
    if (cp->hex_focused) {
        b32 sub = 0;
        ArenaTemp tmp = scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
        b32 ch = textbox_handle_input(&cp->hex_box, uf.inp, scratch ? scratch : tmp.arena, &sub);
        if (!scratch) scratch_end(tmp);
        Color pc = cp->color;
        if ((ch || sub) && wcp_parse_hex(textbox_str(&cp->hex_box), cp->alpha, &pc)) {
            if (!cp->show_alpha) pc.a = cp->alpha;
            if (!wcp_col_eq(pc, cp->color)) {
                cp->color = pc;
                wcp_sync_coords(cp);
                changed = 1;
            }
        }
        if (sub) {
            cp->hex_focused = 0;
            wcp_sync_hex(cp);
        }
    }
    if (can_rev && rev_r.w > 0 && ui_icon_button(&uf, rev_r, DRAW_ICON_REFRESH, 1, 0, 0, 0).clicked) {
        cp->color = cp->default_color;
        wcp_sync_coords(cp);
        wcp_sync_hex(cp);
        cp->hex_focused = 0;
        changed = 1;
        if (out_reverted) *out_reverted = 1;
    }

    f32 oL = 0.0f, oC = 0.0f, oH = 0.0f;
    w_srgb_to_oklch(cp->color, &oL, &oC, &oH);
    char ib[WCP_INFO_CAP];
    if (cp->show_alpha) cstr_fmt(ib, (isize)sizeof(ib), "L %.2f  C %.2f  H %.0f\xC2\xB0  A %u", (f64)oL, (f64)oC, (f64)oH, (u32)cp->alpha);
    else cstr_fmt(ib, (isize)sizeof(ib), "L %.2f  C %.2f  H %.0f\xC2\xB0", (f64)oL, (f64)oC, (f64)oH);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, ifpx);
    canvas_push_clip(uf.c, info_r);
    draw_text(uf.c, OS_FONT_MONO, ifpx, info_r.x, info_r.y + (info_r.h - fm.line_height) / 2, str_from_cstr(ib), us->muted);
    canvas_pop_clip(uf.c);
    ui_surface_end(uf.c);
    if (changed && uf.needs_redraw) *uf.needs_redraw = 1;
    return changed;
}
