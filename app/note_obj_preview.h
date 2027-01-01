#pragma once

/*
 * app/note_obj_preview.h — Pure-C11 Software 3D (.obj + .mtl) Mesh Renderer & Material Swatch Viewer.
 *
 * Parses Wavefront .obj (v, vn, f with fan triangulation + negative indices, mtllib, usemtl)
 * and .mtl (newmtl, Ka, Kd, Ks, Ke, Ns, d/Tr, map_Kd). Renders shaded 3D meshes onto a SwCanvas
 * with a heap f32 Z-buffer, backface culling, warm key + cool fill + ambient lighting, wireframe
 * toggle, and interactive orbit/zoom; also renders standalone .mtl files as a scrollable grid
 * of Blinn-Phong shaded 3D material spheres.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_ui.h"
#include "app/note_svg_preview.h"

enum {
    OBJ_MAX_VERTS       = 24000,
    OBJ_MAX_TRIS        = 32000,
    OBJ_MAX_MTLS        = 64,
    OBJ_MAX_INPUT       = 16 * 1024 * 1024,
    OBJ_MAX_MTL_BYTES   = 1024 * 1024,
    OBJ_MTL_NAME_CAP    = 64,
    OBJ_FACE_VERTS_CAP  = 32,
    OBJ_INIT_CAP        = 256,
    OBJ_MAX_RENDER_W    = 960,
    OBJ_MAX_RENDER_H    = 720,
    OBJ_BG_TOP_DARK     = 0x22262Fu,
    OBJ_BG_BOT_DARK     = 0x16181Eu,
    OBJ_BG_TOP_LIGHT    = 0xECEFF4u,
    OBJ_BG_BOT_LIGHT    = 0xD6DCE6u,
    OBJ_WIRE_DARK       = 0x7AB8FFu,
    OBJ_WIRE_LIGHT      = 0x285694u,
    OBJ_CARD_BG_DARK    = 0x252933u,
    OBJ_CARD_BDR_DARK   = 0x383E4Du,
    OBJ_CARD_TXT_DARK   = 0xE6EAF2u,
    OBJ_CARD_SUB_DARK   = 0x9AA4B8u,
    OBJ_CARD_BG_LIGHT   = 0xFFFFFFu,
    OBJ_CARD_BDR_LIGHT  = 0xD0D6E0u,
    OBJ_CARD_TXT_LIGHT  = 0x1E2430u,
    OBJ_CARD_SUB_LIGHT  = 0x5E687Cu,
    OBJ_MTL_CARD_W      = 156,
    OBJ_MTL_CARD_H      = 164,
    OBJ_MTL_GAP         = 12,
    OBJ_MTL_PAD         = 16,
    OBJ_MTL_SPHERE_R    = 44,
    OBJ_MTL_SPHERE_TOP  = 14,
    OBJ_MTL_NAME_F      = 12,
    OBJ_MTL_SUB_F       = 10,
    OBJ_MTL_SUB_CAP     = 64,
    OBJ_MTL_CHK_CELL    = 8,
    OBJ_MTL_NS_DEF      = 32,
    OBJ_MTL_NS_MIN      = 2,
    OBJ_MTL_NS_MAX      = 128,
    OBJ_SHADE_RGB_N     = 3,
    OBJ_TRI_V_N         = 3,
    OBJ_TEXT_PAD_X      = 8,
    OBJ_TEXT_GAP_Y      = 6,
};

static const f32 OBJ_CLAY_R         = 0.784f;
static const f32 OBJ_CLAY_G         = 0.769f;
static const f32 OBJ_CLAY_B         = 0.737f;
static const f32 OBJ_DEF_YAW        = 0.60f;
static const f32 OBJ_DEF_PITCH      = 0.35f;
static const f32 OBJ_DEF_ZOOM       = 2.80f;
static const f32 OBJ_PITCH_LIMIT    = 1.45f;
static const f32 OBJ_ZOOM_MIN       = 1.25f;
static const f32 OBJ_ZOOM_MAX       = 10.0f;
static const f32 OBJ_NEAR_CLIP      = 0.18f;
static const f32 OBJ_FOV_SCALE      = 0.92f;
static const f32 OBJ_AMB_WEIGHT     = 0.22f;
static const f32 OBJ_KEY_WEIGHT     = 0.76f;
static const f32 OBJ_FILL_WEIGHT    = 0.28f;
static const f32 OBJ_KEY_LX         = 0.500f;
static const f32 OBJ_KEY_LY         = 0.715f;
static const f32 OBJ_KEY_LZ         = 0.488f;
static const f32 OBJ_KEY_TR         = 1.00f;
static const f32 OBJ_KEY_TG         = 0.97f;
static const f32 OBJ_KEY_TB         = 0.93f;
static const f32 OBJ_FILL_LX        = -0.650f;
static const f32 OBJ_FILL_LY        = 0.180f;
static const f32 OBJ_FILL_LZ        = 0.738f;
static const f32 OBJ_FILL_TR        = 0.76f;
static const f32 OBJ_FILL_TG        = 0.87f;
static const f32 OBJ_FILL_TB        = 1.00f;
static const f32 OBJ_SPHERE_L1X     = 0.447f;
static const f32 OBJ_SPHERE_L1Y     = 0.632f;
static const f32 OBJ_SPHERE_L1Z     = 0.632f;
static const f32 OBJ_SPHERE_KA_W    = 0.24f;
static const f32 OBJ_SPHERE_AMB_W   = 0.16f;
static const f32 OBJ_SPHERE_OPA_CUT = 0.99f;
static const f32 OBJ_WIRE_NEAR_A    = 0.92f;
static const f32 OBJ_WIRE_FAR_A     = 0.35f;

typedef struct {
    f32 x, y, z;
} ObjVec3;

typedef struct {
    char name[OBJ_MTL_NAME_CAP];
    char map_kd[OBJ_MTL_NAME_CAP];
    f32  ka[OBJ_SHADE_RGB_N];
    f32  kd[OBJ_SHADE_RGB_N];
    f32  ks[OBJ_SHADE_RGB_N];
    f32  ke[OBJ_SHADE_RGB_N];
    f32  ns;
    f32  opacity;
    b32  has_kd;
    b32  has_ks;
} NoteMtl;

typedef struct {
    NoteMtl items[OBJ_MAX_MTLS];
    i32     count;
    b32     was_capped;
} NoteMtlLib;

typedef struct {
    u32 v[OBJ_TRI_V_N];
    i32 n[OBJ_TRI_V_N];
    i16 mtl_idx;
} ObjTri;

typedef struct {
    ObjVec3    *verts;
    i32         vert_count;
    i32         vert_cap;
    ObjVec3    *norms;
    i32         norm_count;
    i32         norm_cap;
    ObjTri     *tris;
    i32         tri_count;
    i32         tri_cap;
    NoteMtlLib  mtls;
    ObjVec3     center;
    f32         inv_radius;
    b32         was_capped;
    b32         has_mtl;
} NoteObjMesh;

/* ---- Vector & Token Helpers ---- */

static inline ObjVec3 obj_v3(f32 x, f32 y, f32 z) {
    ObjVec3 v = { x, y, z };
    return v;
}

static inline ObjVec3 obj_v3_sub(ObjVec3 a, ObjVec3 b) {
    return obj_v3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline ObjVec3 obj_v3_cross(ObjVec3 a, ObjVec3 b) {
    return obj_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static inline f32 obj_v3_dot(ObjVec3 a, ObjVec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline ObjVec3 obj_v3_norm(ObjVec3 v) {
    f32 l2 = v.x * v.x + v.y * v.y + v.z * v.z;
    if (l2 <= VIS_EPS * VIS_EPS) return obj_v3(0.0f, 0.0f, 1.0f);
    f32 inv = 1.0f / draw_f32_sqrt(l2);
    return obj_v3(v.x * inv, v.y * inv, v.z * inv);
}

static inline Str obj_next_ws_tok(Str *rem) {
    while (rem->len > 0 && ascii_is_space(rem->data[0])) {
        rem->data++;
        rem->len--;
    }
    isize n = 0;
    while (n < rem->len && !ascii_is_space(rem->data[n])) n++;
    Str tok = str_make(rem->data, n);
    rem->data += n;
    rem->len -= n;
    return tok;
}

static inline b32 obj_parse_f32_tok(Str *rem, f32 *out) {
    Str t = obj_next_ws_tok(rem);
    if (t.len <= 0) return 0;
    return str_parse_f32(t, out);
}

static inline u8 obj_f32_to_u8(f32 v) {
    return (u8)i32_clamp(0, (i32)(f32_clamp(0.0f, v, 1.0f) * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX);
}

/* ---- .mtl Parser ---- */

static void note_mtl_parse(Str src, NoteMtlLib *lib) {
    if (!lib) return;
    isize use_len = src.len;
    if (use_len > OBJ_MAX_MTL_BYTES) {
        use_len = OBJ_MAX_MTL_BYTES;
        lib->was_capped = 1;
    }
    NoteMtl *cur = 0;
    Str rem = str_make(src.data, use_len);

    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len <= 0 || line.data[0] == '#') continue;

        Str kw = obj_next_ws_tok(&line);
        if (str_eq_nocase(kw, STR("newmtl"))) {
            Str nm = str_trim(line);
            if (nm.len <= 0) continue;
            if (lib->count >= OBJ_MAX_MTLS) {
                lib->was_capped = 1;
                cur = 0;
                continue;
            }
            cur = &lib->items[lib->count++];
            mem_zero(cur, sizeof(*cur));
            cstr_copy(cur->name, OBJ_MTL_NAME_CAP, nm);
            cur->kd[0] = OBJ_CLAY_R;
            cur->kd[1] = OBJ_CLAY_G;
            cur->kd[2] = OBJ_CLAY_B;
            cur->ns = (f32)OBJ_MTL_NS_DEF;
            cur->opacity = 1.0f;
            continue;
        }
        if (!cur) continue;
        if (str_eq_nocase(kw, STR("Ka")) || str_eq_nocase(kw, STR("Kd")) ||
            str_eq_nocase(kw, STR("Ks")) || str_eq_nocase(kw, STR("Ke"))) {
            f32 r = 0.0f;
            f32 g = 0.0f;
            f32 b = 0.0f;
            if (!obj_parse_f32_tok(&line, &r)) continue;
            if (!obj_parse_f32_tok(&line, &g)) g = r;
            if (!obj_parse_f32_tok(&line, &b)) b = g;
            f32 *dst = cur->kd;
            if (ascii_lower(kw.data[1]) == 'a') dst = cur->ka;
            else if (ascii_lower(kw.data[1]) == 's') {
                dst = cur->ks;
                cur->has_ks = 1;
            } else if (ascii_lower(kw.data[1]) == 'e') dst = cur->ke;
            else cur->has_kd = 1;
            dst[0] = f32_clamp(0.0f, r, 1.0f);
            dst[1] = f32_clamp(0.0f, g, 1.0f);
            dst[2] = f32_clamp(0.0f, b, 1.0f);
        } else if (str_eq_nocase(kw, STR("Ns"))) {
            f32 ns = (f32)OBJ_MTL_NS_DEF;
            if (obj_parse_f32_tok(&line, &ns)) {
                cur->ns = f32_clamp((f32)OBJ_MTL_NS_MIN, ns, (f32)OBJ_MTL_NS_MAX);
            }
        } else if (str_eq_nocase(kw, STR("d"))) {
            f32 d = 1.0f;
            if (obj_parse_f32_tok(&line, &d)) cur->opacity = f32_clamp(0.0f, d, 1.0f);
        } else if (str_eq_nocase(kw, STR("Tr"))) {
            f32 tr = 0.0f;
            if (obj_parse_f32_tok(&line, &tr)) cur->opacity = f32_clamp(0.0f, 1.0f - tr, 1.0f);
        } else if (str_eq_nocase(kw, STR("map_Kd"))) {
            Str tex = str_trim(line);
            if (tex.len > 0) {
                const char *s1 = cstr_find_last_char((const char *)tex.data, '/');
                (void)s1;
                isize slash = IDX_NONE;
                for (isize i = 0; i < tex.len; ++i) {
                    if (tex.data[i] == '/' || tex.data[i] == '\\') slash = i;
                }
                if (slash >= 0 && slash + 1 < tex.len) tex = str_slice(tex, slash + 1, tex.len);
                cstr_copy(cur->map_kd, OBJ_MTL_NAME_CAP, tex);
            }
        }
    }
}

static i16 note_mtl_find(const NoteMtlLib *lib, Str name) {
    if (!lib || name.len <= 0) return (i16)IDX_NONE;
    for (i32 i = 0; i < lib->count; ++i) {
        if (str_eq_cstr(name, lib->items[i].name)) return (i16)i;
    }
    return (i16)IDX_NONE;
}

/* ---- Standalone .mtl Shaded 3D Material Sphere Swatch Grid ---- */

static void note_mtl_draw_sphere(SwCanvas *c, i32 cx, i32 cy, i32 rad, const NoteMtl *m, b32 dark_theme) {
    if (!c || !c->pixels || rad <= 2 || !m) return;
    if (m->opacity < OBJ_SPHERE_OPA_CUT) {
        Color ck0 = dark_theme ? rgba(SVG_CHECK_DARK_A, SVG_CHECK_DARK_A, SVG_CHECK_DARK_A, RGBA_MAX)
                               : rgba(SVG_CHECK_LIGHT_A, SVG_CHECK_LIGHT_A, SVG_CHECK_LIGHT_A, RGBA_MAX);
        Color ck1 = dark_theme ? rgba(SVG_CHECK_DARK_B, SVG_CHECK_DARK_B, SVG_CHECK_DARK_B, RGBA_MAX)
                               : rgba(SVG_CHECK_LIGHT_B, SVG_CHECK_LIGHT_B, SVG_CHECK_LIGHT_B, RGBA_MAX);
        vis_draw_checkerboard(c, rect_make(cx - rad, cy - rad, rad * 2, rad * 2), OBJ_MTL_CHK_CELL, ck0, ck1);
    }

    ObjVec3 l1 = obj_v3(OBJ_SPHERE_L1X, OBJ_SPHERE_L1Y, OBJ_SPHERE_L1Z);
    ObjVec3 l2 = obj_v3(OBJ_FILL_LX, OBJ_FILL_LY, OBJ_FILL_LZ);
    ObjVec3 h1 = obj_v3_norm(obj_v3(l1.x, l1.y, l1.z + 1.0f));
    i32 ns_i = i32_clamp(OBJ_MTL_NS_MIN, (i32)(m->ns + VIS_ROUND_HALF), OBJ_MTL_NS_MAX);
    f32 inv_r = 1.0f / (f32)rad;
    i32 y0 = i32_max(c->clip.y, cy - rad - 1);
    i32 y1 = i32_min(c->clip.y + c->clip.h - 1, cy + rad + 1);
    i32 x0 = i32_max(c->clip.x, cx - rad - 1);
    i32 x1 = i32_min(c->clip.x + c->clip.w - 1, cx + rad + 1);

    for (i32 y = y0; y <= y1; ++y) {
        f32 ny = -((f32)(y - cy) + VIS_ROUND_HALF) * inv_r;
        f32 ny2 = ny * ny;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x <= x1; ++x) {
            f32 nx = ((f32)(x - cx) + VIS_ROUND_HALF) * inv_r;
            f32 r2 = nx * nx + ny2;
            f32 dist_px = draw_f32_sqrt(r2) * (f32)rad;
            f32 cov = f32_clamp(0.0f, (f32)rad - dist_px + VIS_ROUND_HALF, 1.0f);
            if (cov <= 0.0f) continue;

            f32 nz = draw_f32_sqrt(f32_max(0.0f, 1.0f - r2));
            ObjVec3 n = obj_v3(nx, ny, nz);
            f32 d1 = f32_max(0.0f, obj_v3_dot(n, l1));
            f32 d2 = f32_max(0.0f, obj_v3_dot(n, l2));
            f32 ndh = f32_max(0.0f, obj_v3_dot(n, h1));
            f32 sp = (m->has_ks && ndh > 0.0f) ? vis_f32_pow_int(ndh, ns_i) : 0.0f;

            f32 cr = m->ka[0] * OBJ_SPHERE_KA_W +
                     m->kd[0] * (OBJ_SPHERE_AMB_W + OBJ_KEY_WEIGHT * d1 * OBJ_KEY_TR + OBJ_FILL_WEIGHT * d2 * OBJ_FILL_TR) +
                     m->ks[0] * sp + m->ke[0];
            f32 cg = m->ka[1] * OBJ_SPHERE_KA_W +
                     m->kd[1] * (OBJ_SPHERE_AMB_W + OBJ_KEY_WEIGHT * d1 * OBJ_KEY_TG + OBJ_FILL_WEIGHT * d2 * OBJ_FILL_TG) +
                     m->ks[1] * sp + m->ke[1];
            f32 cb = m->ka[2] * OBJ_SPHERE_KA_W +
                     m->kd[2] * (OBJ_SPHERE_AMB_W + OBJ_KEY_WEIGHT * d1 * OBJ_KEY_TB + OBJ_FILL_WEIGHT * d2 * OBJ_FILL_TB) +
                     m->ks[2] * sp + m->ke[2];

            Color sc = rgba(obj_f32_to_u8(cr), obj_f32_to_u8(cg), obj_f32_to_u8(cb), RGBA_MAX);
            draw_blend_aa_px(&row[x], sc, cov * m->opacity);
        }
    }
}

static i32 note_mtl_render_swatches(const NoteMtlLib *lib, SwCanvas *dst, i32 scroll_y, b32 dark_theme) {
    if (!dst || !dst->pixels || dst->w <= 0 || dst->h <= 0) return 0;
    Color bg = rgb_hex(dark_theme ? OBJ_BG_BOT_DARK : OBJ_BG_TOP_LIGHT);
    Color card_bg = rgb_hex(dark_theme ? OBJ_CARD_BG_DARK : OBJ_CARD_BG_LIGHT);
    Color card_bdr = rgb_hex(dark_theme ? OBJ_CARD_BDR_DARK : OBJ_CARD_BDR_LIGHT);
    Color txt_col = rgb_hex(dark_theme ? OBJ_CARD_TXT_DARK : OBJ_CARD_TXT_LIGHT);
    Color sub_col = rgb_hex(dark_theme ? OBJ_CARD_SUB_DARK : OBJ_CARD_SUB_LIGHT);
    canvas_clear(dst, bg);

    if (!lib || lib->count <= 0) return 0;
    i32 inner_w = i32_max(OBJ_MTL_CARD_W, dst->w - OBJ_MTL_PAD * 2);
    i32 cols = i32_max(1, (inner_w + OBJ_MTL_GAP) / (OBJ_MTL_CARD_W + OBJ_MTL_GAP));
    i32 rows = (lib->count + cols - 1) / cols;
    i32 content_h = OBJ_MTL_PAD * 2 + rows * OBJ_MTL_CARD_H + i32_max(0, rows - 1) * OBJ_MTL_GAP;
    i32 grid_w = cols * OBJ_MTL_CARD_W + (cols - 1) * OBJ_MTL_GAP;
    i32 start_x = i32_max(OBJ_MTL_PAD, (dst->w - grid_w) / 2);

    OS_FontMetrics fm_n = os_font_metrics(OS_FONT_BOLD, OBJ_MTL_NAME_F);
    OS_FontMetrics fm_s = os_font_metrics(OS_FONT_REGULAR, OBJ_MTL_SUB_F);
    char nbuf[OBJ_MTL_NAME_CAP];
    char sbuf[OBJ_MTL_SUB_CAP];
    char ebuf[OBJ_MTL_SUB_CAP];

    for (i32 i = 0; i < lib->count; ++i) {
        i32 col_i = i % cols;
        i32 row_i = i / cols;
        i32 cx = start_x + col_i * (OBJ_MTL_CARD_W + OBJ_MTL_GAP);
        i32 cy = OBJ_MTL_PAD + row_i * (OBJ_MTL_CARD_H + OBJ_MTL_GAP) - scroll_y;
        if (cy + OBJ_MTL_CARD_H < 0 || cy >= dst->h) continue;

        Rect cr = rect_make(cx, cy, OBJ_MTL_CARD_W, OBJ_MTL_CARD_H);
        draw_rect_fill(dst, cr, card_bg);
        draw_rect_outline(dst, cr, card_bdr, 1);

        const NoteMtl *m = &lib->items[i];
        i32 sp_cx = cr.x + cr.w / 2;
        i32 sp_cy = cr.y + OBJ_MTL_SPHERE_TOP + OBJ_MTL_SPHERE_R;
        note_mtl_draw_sphere(dst, sp_cx, sp_cy, OBJ_MTL_SPHERE_R, m, dark_theme);

        i32 max_tw = cr.w - OBJ_TEXT_PAD_X * 2;
        Str name_fit = ui_ellipsize_text(str_from_cstr(m->name), OS_FONT_BOLD, OBJ_MTL_NAME_F,
                                         max_tw, nbuf, OBJ_MTL_NAME_CAP);
        i32 ny = sp_cy + OBJ_MTL_SPHERE_R + OBJ_TEXT_GAP_Y + 2;
        if (name_fit.len > 0) {
            i32 nw = os_text_width(OS_FONT_BOLD, OBJ_MTL_NAME_F, name_fit);
            draw_text(dst, OS_FONT_BOLD, OBJ_MTL_NAME_F, cr.x + (cr.w - nw) / 2, ny, name_fit, txt_col);
        }

        if (m->map_kd[0]) {
            cstr_fmt(sbuf, OBJ_MTL_SUB_CAP, "map: %s", m->map_kd);
        } else {
            u32 hex = ((u32)obj_f32_to_u8(m->kd[0]) << DRAW_SHIFT_R) |
                      ((u32)obj_f32_to_u8(m->kd[1]) << DRAW_SHIFT_G) |
                      (u32)obj_f32_to_u8(m->kd[2]);
            cstr_fmt(sbuf, OBJ_MTL_SUB_CAP, "#%06X  Ns %d", hex, (i32)(m->ns + VIS_ROUND_HALF));
        }
        Str sub_fit = ui_ellipsize_text(str_from_cstr(sbuf), OS_FONT_REGULAR, OBJ_MTL_SUB_F,
                                        max_tw, ebuf, OBJ_MTL_SUB_CAP);
        if (sub_fit.len > 0) {
            i32 sw = os_text_width(OS_FONT_REGULAR, OBJ_MTL_SUB_F, sub_fit);
            draw_text(dst, OS_FONT_REGULAR, OBJ_MTL_SUB_F, cr.x + (cr.w - sw) / 2,
                      ny + fm_n.line_height + 2, sub_fit, sub_col);
        }
        (void)fm_s;
    }
    return content_h;
}

/* ---- .obj Mesh Lifecycle & Parser ---- */

static void note_obj_mesh_free(NoteObjMesh *m) {
    if (!m) return;
    os_mem_free(m->verts);
    os_mem_free(m->norms);
    os_mem_free(m->tris);
    os_mem_free(m);
}

static b32 obj_push_vec3(ObjVec3 **arr, i32 *cnt, i32 *cap, i32 max_n, ObjVec3 v) {
    if (*cnt >= max_n) return 0;
    if (*cnt >= *cap) {
        i32 ncap = (*cap > 0) ? (*cap * 2) : OBJ_INIT_CAP;
        if (ncap > max_n) ncap = max_n;
        ObjVec3 *na = (ObjVec3 *)os_mem_realloc(*arr, (usize)ncap * sizeof(ObjVec3));
        if (!na) return 0;
        *arr = na;
        *cap = ncap;
    }
    (*arr)[(*cnt)++] = v;
    return 1;
}

static b32 obj_push_tri(NoteObjMesh *m, ObjTri tri) {
    if (m->tri_count >= OBJ_MAX_TRIS) {
        m->was_capped = 1;
        return 0;
    }
    if (m->tri_count >= m->tri_cap) {
        i32 ncap = (m->tri_cap > 0) ? (m->tri_cap * 2) : OBJ_INIT_CAP;
        if (ncap > OBJ_MAX_TRIS) ncap = OBJ_MAX_TRIS;
        ObjTri *nt = (ObjTri *)os_mem_realloc(m->tris, (usize)ncap * sizeof(ObjTri));
        if (!nt) return 0;
        m->tris = nt;
        m->tri_cap = ncap;
    }
    m->tris[m->tri_count++] = tri;
    return 1;
}

static b32 obj_parse_face_idx(Str tok, i32 vcnt, i32 ncnt, i32 *out_v, i32 *out_n) {
    *out_v = IDX_NONE;
    *out_n = IDX_NONE;
    Cut c1 = str_cut(tok, '/');
    i64 vi = 0;
    if (!str_parse_i64(c1.head, &vi) || vi == 0) return 0;
    i64 rv = (vi > 0) ? (vi - 1) : ((i64)vcnt + vi);
    if (rv < 0 || rv >= (i64)vcnt) return 0;
    *out_v = (i32)rv;
    if (c1.ok) {
        Cut c2 = str_cut(c1.tail, '/');
        if (c2.ok && c2.tail.len > 0) {
            i64 ni = 0;
            if (str_parse_i64(c2.tail, &ni) && ni != 0) {
                i64 rn = (ni > 0) ? (ni - 1) : ((i64)ncnt + ni);
                if (rn >= 0 && rn < (i64)ncnt) *out_n = (i32)rn;
            }
        }
    }
    return 1;
}

static void obj_try_load_mtllib(NoteObjMesh *m, const char *obj_path, Str mtl_rel) {
    if (!obj_path || !obj_path[0] || mtl_rel.len <= 0) return;
    const char *s1 = cstr_find_last_char(obj_path, '/');
    const char *s2 = cstr_find_last_char(obj_path, '\\');
    const char *sep = (s1 && (!s2 || s1 > s2)) ? s1 : s2;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *full = arena_push_raw(scratch.arena, char, PATH_CAP);
    StrBuf sb = sb_from_buf(full, PATH_CAP);
    if (sep) {
        sb_str(&sb, str_make(obj_path, (isize)(sep - obj_path) + 1));
    }
    sb_str(&sb, mtl_rel);
    u8 *data = 0;
    isize len = 0;
    if (os_fs_read_file(full, OBJ_MAX_MTL_BYTES, &data, &len) && data && len > 0) {
        note_mtl_parse(str_make(data, len), &m->mtls);
        if (m->mtls.count > 0) m->has_mtl = 1;
        os_mem_free(data);
    }
    scratch_end(scratch);
}

static NoteObjMesh *note_obj_parse(Str src, const char *obj_path) {
    NoteObjMesh *m = (NoteObjMesh *)os_mem_calloc(1, sizeof(NoteObjMesh));
    if (!m) return 0;

    isize use_len = src.len;
    if (use_len > OBJ_MAX_INPUT) {
        use_len = OBJ_MAX_INPUT;
        m->was_capped = 1;
    }

    i16 cur_mtl = (i16)IDX_NONE;
    Str rem = str_make(src.data, use_len);
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len <= 0 || line.data[0] == '#') continue;

        Str kw = obj_next_ws_tok(&line);
        if (str_eq(kw, STR("v"))) {
            f32 x = 0.0f;
            f32 y = 0.0f;
            f32 z = 0.0f;
            if (obj_parse_f32_tok(&line, &x) && obj_parse_f32_tok(&line, &y) &&
                obj_parse_f32_tok(&line, &z)) {
                if (!obj_push_vec3(&m->verts, &m->vert_count, &m->vert_cap, OBJ_MAX_VERTS, obj_v3(x, y, z))) {
                    m->was_capped = 1;
                }
            }
        } else if (str_eq(kw, STR("vn"))) {
            f32 x = 0.0f;
            f32 y = 0.0f;
            f32 z = 0.0f;
            if (obj_parse_f32_tok(&line, &x) && obj_parse_f32_tok(&line, &y) &&
                obj_parse_f32_tok(&line, &z)) {
                (void)obj_push_vec3(&m->norms, &m->norm_count, &m->norm_cap, OBJ_MAX_VERTS,
                                    obj_v3_norm(obj_v3(x, y, z)));
            }
        } else if (str_eq(kw, STR("f"))) {
            if (m->tri_count >= OBJ_MAX_TRIS) {
                m->was_capped = 1;
                continue;
            }
            i32 fv[OBJ_FACE_VERTS_CAP];
            i32 fn[OBJ_FACE_VERTS_CAP];
            i32 fc = 0;
            while (fc < OBJ_FACE_VERTS_CAP) {
                Str vt = obj_next_ws_tok(&line);
                if (vt.len <= 0) break;
                if (obj_parse_face_idx(vt, m->vert_count, m->norm_count, &fv[fc], &fn[fc])) fc++;
            }
            for (i32 i = 1; i + 1 < fc; ++i) {
                ObjTri t;
                t.v[0] = (u32)fv[0];
                t.v[1] = (u32)fv[i];
                t.v[2] = (u32)fv[i + 1];
                t.n[0] = fn[0];
                t.n[1] = fn[i];
                t.n[2] = fn[i + 1];
                t.mtl_idx = cur_mtl;
                if (!obj_push_tri(m, t)) break;
            }
        } else if (str_eq(kw, STR("mtllib"))) {
            Str mf = str_trim(line);
            if (mf.len > 0) obj_try_load_mtllib(m, obj_path, mf);
        } else if (str_eq(kw, STR("usemtl"))) {
            cur_mtl = note_mtl_find(&m->mtls, str_trim(line));
        }
    }

    if (m->vert_count > 0) {
        ObjVec3 vmin = m->verts[0];
        ObjVec3 vmax = m->verts[0];
        for (i32 i = 1; i < m->vert_count; ++i) {
            ObjVec3 v = m->verts[i];
            vmin.x = f32_min(vmin.x, v.x);
            vmin.y = f32_min(vmin.y, v.y);
            vmin.z = f32_min(vmin.z, v.z);
            vmax.x = f32_max(vmax.x, v.x);
            vmax.y = f32_max(vmax.y, v.y);
            vmax.z = f32_max(vmax.z, v.z);
        }
        m->center = obj_v3((vmin.x + vmax.x) * VIS_ROUND_HALF,
                           (vmin.y + vmax.y) * VIS_ROUND_HALF,
                           (vmin.z + vmax.z) * VIS_ROUND_HALF);
        f32 max_r2 = VIS_EPS;
        for (i32 i = 0; i < m->vert_count; ++i) {
            ObjVec3 d = obj_v3_sub(m->verts[i], m->center);
            f32 r2 = obj_v3_dot(d, d);
            if (r2 > max_r2) max_r2 = r2;
        }
        m->inv_radius = 1.0f / draw_f32_sqrt(max_r2);
    } else {
        m->inv_radius = 1.0f;
    }
    return m;
}

/* ---- Software 3D Rasterizer (Heap Z-Buffer, Backface Culling, Directional Key+Fill Lighting) ---- */

static void obj_draw_bg_gradient(SwCanvas *dst, b32 dark_theme) {
    Color top = rgb_hex(dark_theme ? OBJ_BG_TOP_DARK : OBJ_BG_TOP_LIGHT);
    Color bot = rgb_hex(dark_theme ? OBJ_BG_BOT_DARK : OBJ_BG_BOT_LIGHT);
    f32 inv_h = (dst->h > 1) ? (1.0f / (f32)(dst->h - 1)) : 0.0f;
    for (i32 y = 0; y < dst->h; ++y) {
        f32 t = (f32)y * inv_h;
        u8 r = (u8)((f32)top.r + ((f32)bot.r - (f32)top.r) * t + VIS_ROUND_HALF);
        u8 g = (u8)((f32)top.g + ((f32)bot.g - (f32)top.g) * t + VIS_ROUND_HALF);
        u8 b = (u8)((f32)top.b + ((f32)bot.b - (f32)top.b) * t + VIS_ROUND_HALF);
        fill_u32_span(dst->pixels + (usize)y * (usize)dst->w, (usize)dst->w, color_pack_xrgb(rgba(r, g, b, RGBA_MAX)));
    }
}

static inline ObjVec3 obj_rot_vec(ObjVec3 v, f32 sy, f32 cy, f32 sp, f32 cp) {
    f32 x1 = v.x * cy + v.z * sy;
    f32 z1 = -v.x * sy + v.z * cy;
    f32 y2 = v.y * cp - z1 * sp;
    f32 z2 = v.y * sp + z1 * cp;
    return obj_v3(x1, y2, z2);
}

static void obj_raster_tri_zbuf(SwCanvas *dst, f32 *zbuf,
                                f32 x0, f32 y0, f32 iz0,
                                f32 x1, f32 y1, f32 iz1,
                                f32 x2, f32 y2, f32 iz2,
                                f32 inv_area, u32 px_col) {
    i32 min_x = i32_max(0, (i32)f32_floor(f32_min(x0, f32_min(x1, x2))));
    i32 max_x = i32_min(dst->w - 1, (i32)f32_ceil(f32_max(x0, f32_max(x1, x2))));
    i32 min_y = i32_max(0, (i32)f32_floor(f32_min(y0, f32_min(y1, y2))));
    i32 max_y = i32_min(dst->h - 1, (i32)f32_ceil(f32_max(y0, f32_max(y1, y2))));
    if (min_x > max_x || min_y > max_y) return;

    f32 a12 = y1 - y2;
    f32 b12 = x2 - x1;
    f32 a20 = y2 - y0;
    f32 b20 = x0 - x2;
    f32 a01 = y0 - y1;
    f32 b01 = x1 - x0;

    f32 sx = (f32)min_x + VIS_ROUND_HALF;
    f32 sy = (f32)min_y + VIS_ROUND_HALF;
    f32 w0_row = (x2 - x1) * (sy - y1) - (y2 - y1) * (sx - x1);
    f32 w1_row = (x0 - x2) * (sy - y2) - (y0 - y2) * (sx - x2);
    f32 w2_row = (x1 - x0) * (sy - y0) - (y1 - y0) * (sx - x0);

    for (i32 y = min_y; y <= max_y; ++y) {
        f32 w0 = w0_row;
        f32 w1 = w1_row;
        f32 w2 = w2_row;
        usize row_off = (usize)y * (usize)dst->w;
        for (i32 x = min_x; x <= max_x; ++x) {
            if (w0 <= 0.0f && w1 <= 0.0f && w2 <= 0.0f) {
                f32 iz = (w0 * iz0 + w1 * iz1 + w2 * iz2) * inv_area;
                usize idx = row_off + (usize)x;
                if (iz > zbuf[idx]) {
                    zbuf[idx] = iz;
                    dst->pixels[idx] = px_col;
                }
            }
            w0 += a12;
            w1 += a20;
            w2 += a01;
        }
        w0_row += b12;
        w1_row += b20;
        w2_row += b01;
    }
}

static void note_obj_render(const NoteObjMesh *m, SwCanvas *dst, f32 *zbuf,
                            f32 yaw, f32 pitch, f32 zoom, b32 wireframe, b32 dark_theme) {
    if (!dst || !dst->pixels || dst->w <= 0 || dst->h <= 0) return;
    obj_draw_bg_gradient(dst, dark_theme);
    if (!m || m->vert_count <= 0 || m->tri_count <= 0 || !zbuf) return;

    usize npix = (usize)dst->w * (usize)dst->h;
    mem_zero(zbuf, npix * sizeof(f32));

    f32 sy = 0.0f;
    f32 cy = 1.0f;
    f32 sp = 0.0f;
    f32 cp = 1.0f;
    vis_sincos(yaw, &sy, &cy);
    vis_sincos(pitch, &sp, &cp);

    f32 focal = (f32)i32_min(dst->w, dst->h) * OBJ_FOV_SCALE;
    f32 half_w = (f32)dst->w * VIS_ROUND_HALF;
    f32 half_h = (f32)dst->h * VIS_ROUND_HALF;
    ObjVec3 l_key = obj_v3(OBJ_KEY_LX, OBJ_KEY_LY, OBJ_KEY_LZ);
    ObjVec3 l_fill = obj_v3(OBJ_FILL_LX, OBJ_FILL_LY, OBJ_FILL_LZ);
    ObjVec3 h_key = obj_v3_norm(obj_v3(l_key.x, l_key.y, l_key.z + 1.0f));
    Color wire_base = rgb_hex(dark_theme ? OBJ_WIRE_DARK : OBJ_WIRE_LIGHT);

    for (i32 i = 0; i < m->tri_count; ++i) {
        const ObjTri *t = &m->tris[i];
        ObjVec3 p[OBJ_TRI_V_N];
        f32 sx[OBJ_TRI_V_N];
        f32 sy_p[OBJ_TRI_V_N];
        f32 iz[OBJ_TRI_V_N];
        b32 clipped = 0;

        for (i32 k = 0; k < OBJ_TRI_V_N; ++k) {
            ObjVec3 v = obj_v3_sub(m->verts[t->v[k]], m->center);
            v.x *= m->inv_radius;
            v.y *= m->inv_radius;
            v.z *= m->inv_radius;
            p[k] = obj_rot_vec(v, sy, cy, sp, cp);
            f32 zc = zoom - p[k].z;
            if (zc < OBJ_NEAR_CLIP) {
                clipped = 1;
                break;
            }
            iz[k] = 1.0f / zc;
            sx[k] = half_w + p[k].x * focal * iz[k];
            sy_p[k] = half_h - p[k].y * focal * iz[k];
        }
        if (clipped) continue;

        if (wireframe) {
            f32 avg_z = (p[0].z + p[1].z + p[2].z) / (f32)OBJ_TRI_V_N;
            f32 depth_t = f32_clamp(0.0f, (avg_z + 1.0f) * VIS_ROUND_HALF, 1.0f);
            u8 wa = (u8)((OBJ_WIRE_FAR_A + (OBJ_WIRE_NEAR_A - OBJ_WIRE_FAR_A) * depth_t) * VIS_RGBA_MAX_F);
            Color wc = rgba(wire_base.r, wire_base.g, wire_base.b, wa);
            vis_draw_line_fast(dst, sx[0], sy_p[0], sx[1], sy_p[1], 1.0f, wc);
            vis_draw_line_fast(dst, sx[1], sy_p[1], sx[2], sy_p[2], 1.0f, wc);
            vis_draw_line_fast(dst, sx[2], sy_p[2], sx[0], sy_p[0], 1.0f, wc);
            continue;
        }

        f32 area2 = (sx[1] - sx[0]) * (sy_p[2] - sy_p[0]) - (sy_p[1] - sy_p[0]) * (sx[2] - sx[0]);
        if (area2 >= -VIS_EPS) continue;

        ObjVec3 fn = obj_v3_norm(obj_v3_cross(obj_v3_sub(p[1], p[0]), obj_v3_sub(p[2], p[0])));
        f32 kd_r = OBJ_CLAY_R;
        f32 kd_g = OBJ_CLAY_G;
        f32 kd_b = OBJ_CLAY_B;
        f32 ks_r = 0.0f;
        f32 ks_g = 0.0f;
        f32 ks_b = 0.0f;
        f32 ke_r = 0.0f;
        f32 ke_g = 0.0f;
        f32 ke_b = 0.0f;
        i32 ns_i = OBJ_MTL_NS_DEF;
        if (t->mtl_idx >= 0 && t->mtl_idx < m->mtls.count) {
            const NoteMtl *mt = &m->mtls.items[t->mtl_idx];
            kd_r = mt->kd[0];
            kd_g = mt->kd[1];
            kd_b = mt->kd[2];
            if (mt->has_ks) {
                ks_r = mt->ks[0];
                ks_g = mt->ks[1];
                ks_b = mt->ks[2];
                ns_i = i32_clamp(OBJ_MTL_NS_MIN, (i32)(mt->ns + VIS_ROUND_HALF), OBJ_MTL_NS_MAX);
            }
            ke_r = mt->ke[0];
            ke_g = mt->ke[1];
            ke_b = mt->ke[2];
        }

        f32 d1 = f32_max(0.0f, obj_v3_dot(fn, l_key));
        f32 d2 = f32_max(0.0f, obj_v3_dot(fn, l_fill));
        f32 ndh = f32_max(0.0f, obj_v3_dot(fn, h_key));
        f32 sp_f = ((ks_r + ks_g + ks_b) > VIS_EPS && ndh > 0.0f) ? vis_f32_pow_int(ndh, ns_i) : 0.0f;

        f32 cr = kd_r * (OBJ_AMB_WEIGHT + OBJ_KEY_WEIGHT * d1 * OBJ_KEY_TR + OBJ_FILL_WEIGHT * d2 * OBJ_FILL_TR) + ks_r * sp_f + ke_r;
        f32 cg = kd_g * (OBJ_AMB_WEIGHT + OBJ_KEY_WEIGHT * d1 * OBJ_KEY_TG + OBJ_FILL_WEIGHT * d2 * OBJ_FILL_TG) + ks_g * sp_f + ke_g;
        f32 cb = kd_b * (OBJ_AMB_WEIGHT + OBJ_KEY_WEIGHT * d1 * OBJ_KEY_TB + OBJ_FILL_WEIGHT * d2 * OBJ_FILL_TB) + ks_b * sp_f + ke_b;
        u32 px_col = color_pack_xrgb(rgba(obj_f32_to_u8(cr), obj_f32_to_u8(cg), obj_f32_to_u8(cb), RGBA_MAX));

        obj_raster_tri_zbuf(dst, zbuf, sx[0], sy_p[0], iz[0], sx[1], sy_p[1], iz[1],
                            sx[2], sy_p[2], iz[2], 1.0f / area2, px_col);
    }
}
