#pragma once

/*
 * app/note_3d_parse.h — Pure-C11 Bounded 3D Mesh Parsers (.obj+.mtl, .stl, .ply, .glb/.gltf).
 *
 * Unified heap-allocated Note3dMesh (pos, norm, color_rgb, mat_idx; triangles; PBR materials;
 * exact bmin/bmax/center/radius; auto-computed smooth normals).
 * Zero libc/POSIX headers, zero recursion, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_ui.h"
#include "app/note_svg_preview.h"
#include "app/note_handles.h"

enum {
    N3D_MAX_VERTS = 65535, N3D_MAX_TRIS = 96000, N3D_MAX_INPUT = 32 * 1024 * 1024, N3D_MAX_MTLS = 64,
    N3D_MAX_OBJS = 255, N3D_OBJ_NAME_CAP = 64,
    N3D_MAX_MTL_BYTES = 1024 * 1024, N3D_MTL_NAME_CAP = 64, N3D_FMT_LABEL_CAP = 16, N3D_INIT_CAP = 256,
    N3D_FACE_VERTS_CAP = 32, N3D_RGB_N = 3, N3D_RGBA_N = 4, N3D_TRI_V_N = 3, N3D_MAT4_N = 16,
    N3D_STL_HDR_BYTES = 80, N3D_STL_MIN_BIN = 84, N3D_STL_REC_BYTES = 50, N3D_STL_WELD_SLOTS = 131072,
    N3D_STL_WELD_MASK = 131071, N3D_PLY_MAX_PROPS = 32, N3D_GLB_HDR_BYTES = 12, N3D_GLB_CHUNK_HDR = 8,
    N3D_GLB_VERSION = 2, N3D_GLB_MAGIC = 0x46546C67u, N3D_GLB_CHUNK_JSON = 0x4E4F534Au, N3D_GLB_CHUNK_BIN = 0x004E4942u,
    N3D_JSON_MAX_NODES = 32768, N3D_JSON_MAX_DEPTH = 64, N3D_GLTF_MAX_BUFS = 16, N3D_GLTF_NODE_STK = 64, N3D_MAX_NODE_VISITS = 4096, N3D_MAX_NODE_DEPTH = 64,
    N3D_GLTF_COMP_I8 = 5120, N3D_GLTF_COMP_U8 = 5121, N3D_GLTF_COMP_I16 = 5122, N3D_GLTF_COMP_U16 = 5123,
    N3D_GLTF_COMP_U32 = 5125, N3D_GLTF_COMP_F32 = 5126, N3D_GLTF_MODE_TRIS = 4, N3D_GLTF_MODE_STRIP = 5,
    N3D_GLTF_MODE_FAN = 6, N3D_SHIFT_8 = 8, N3D_SHIFT_16 = 16, N3D_SHIFT_24 = 24,
    N3D_B64_SHIFT_A = 2, N3D_B64_SHIFT_B = 4, N3D_B64_SHIFT_C = 6, N3D_B64_LO4_MASK = 0x0Fu,
    N3D_B64_LO2_MASK = 0x03u, N3D_B64_ALPHA_OFF = 26, N3D_B64_DIGIT_OFF = 52, N3D_B64_PLUS_VAL = 62,
    N3D_B64_SLASH_VAL = 63, N3D_WHITE_RGB = 0x00FFFFFFu, N3D_VCOL_BIT = 0x01000000u, N3D_HASH_P1 = 73856093u, N3D_HASH_P2 = 19349663u,
    N3D_HASH_P3 = 83492791u, N3D_PLY_DT_NONE = 0, N3D_PLY_DT_I8 = 1, N3D_PLY_DT_U8 = 2,
    N3D_PLY_DT_I16 = 3, N3D_PLY_DT_U16 = 4, N3D_PLY_DT_I32 = 5, N3D_PLY_DT_U32 = 6,
    N3D_PLY_DT_F32 = 7, N3D_PLY_DT_F64 = 8, N3D_PLY_FMT_ASCII = 0, N3D_PLY_FMT_BIN_LE = 1,
    N3D_PLY_FMT_BIN_BE = 2, N3D_MAT_NS_SCALE = 128, N3D_SIGN_BIT_F32 = 0x80000000u,
    N3D_BYTE_3 = 3, N3D_BYTE_4 = 4, N3D_BYTE_5 = 5, N3D_BYTE_6 = 6, N3D_BYTE_7 = 7, N3D_BYTE_8 = 8,
    N3D_MAT4_C1 = 4, N3D_MAT4_C2 = 8, N3D_MAT4_C3 = 12, N3D_STL_V1_OFF = 24, N3D_STL_V2_OFF = 36, N3D_PLY_ROLE_N = 9,
};

static const f32 N3D_CLAY_R = 0.824f, N3D_CLAY_G = 0.808f, N3D_CLAY_B = 0.776f;
static const f32 N3D_DEF_ROUGH = 0.58f, N3D_DEF_METAL = 0.08f, N3D_MIN_ROUGH = 0.12f;
static const f32 N3D_ROUGH_SPEC_GAIN = 0.82f, N3D_MAX_COORD = 1.0e9f, N3D_F32_MAX = 3.4e38f, N3D_SMOOTH_DOT_MIN = 0.99f;
static const f32 N3D_INV_U16 = 1.0f / 65535.0f, N3D_INV_U8 = 1.0f / 255.0f, N3D_THIRD = 1.0f / 3.0f;

typedef struct { f32 x, y, z; } N3dVec3;
typedef struct { f32 m[N3D_MAT4_N]; } N3dMat4;
typedef struct { f32 pos[N3D_RGB_N], norm[N3D_RGB_N]; u32 color_rgb; } Note3dVert;
typedef struct { N3dVertH i0, i1, i2; N3dMatH mat_h; N3dObjH obj_h; } Note3dTri;
BASE_STATIC_ASSERT(sizeof(Note3dVert) <= 28, "Note3dVert compact");
BASE_STATIC_ASSERT(sizeof(Note3dTri) == 8, "Note3dTri compact");
static inline b32 n3d_vert_has_vcol(const Note3dVert *v) { return (v->color_rgb & (u32)N3D_VCOL_BIT) != 0u; }
typedef struct { char name[N3D_MTL_NAME_CAP]; f32 kd[N3D_RGB_N], ke[N3D_RGB_N], metallic, roughness; } Note3dMat;
typedef struct {
    char name[N3D_OBJ_NAME_CAP];
    i32  tri_count;
    f32  bmin[N3D_RGB_N], bmax[N3D_RGB_N], center[N3D_RGB_N], radius;
} Note3dObj;

typedef struct {
    Note3dVert *verts;
    i32         vert_count, vert_cap;
    Note3dTri  *tris;
    i32         tri_count, tri_cap;
    Note3dObj  *objs;
    i32         obj_count, obj_cap;
    Note3dMat   mats[N3D_MAX_MTLS + 1];
    i32         mat_count;
    f32         bmin[N3D_RGB_N], bmax[N3D_RGB_N], center[N3D_RGB_N], radius, inv_radius;
    b32         was_capped, has_normals, has_vcolors;
    char        fmt_label[N3D_FMT_LABEL_CAP];
} Note3dMesh;

static N3dObjH n3d_add_obj(Note3dMesh *m, Str name);
static N3dObjH n3d_add_or_find_obj(Note3dMesh *m, Str name);
static void n3d_finalize_mesh(Note3dMesh *m);

/* ---- Scalar, Vector, Matrix & Endian Helpers ---- */

static inline f32 n3d_sanitize_f32(f32 v) { return (v == v && f32_abs(v) <= N3D_F32_MAX) ? f32_clamp(-N3D_MAX_COORD, v, N3D_MAX_COORD) : 0.0f; }
static inline N3dVec3 n3d_v3(f32 x, f32 y, f32 z) { return (N3dVec3){ x, y, z }; }
static inline N3dVec3 n3d_v3_sub(N3dVec3 a, N3dVec3 b) { return n3d_v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline f32 n3d_v3_dot(N3dVec3 a, N3dVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline N3dVec3 n3d_v3_cross(N3dVec3 a, N3dVec3 b) { return n3d_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline N3dVec3 n3d_v3_norm(N3dVec3 v) {
    v = n3d_v3(n3d_sanitize_f32(v.x), n3d_sanitize_f32(v.y), n3d_sanitize_f32(v.z));
    f32 l2 = n3d_v3_dot(v, v);
    if (!(l2 > VIS_EPS * VIS_EPS && l2 <= N3D_F32_MAX)) return n3d_v3(0.0f, 1.0f, 0.0f);
    f32 inv = 1.0f / draw_f32_sqrt(l2);
    return n3d_v3(v.x * inv, v.y * inv, v.z * inv);
}
static inline u8 n3d_f32_to_u8(f32 v) { return (u8)i32_clamp(0, (i32)(f32_clamp(0.0f, (v == v) ? v : 0.0f, 1.0f) * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX); }
static inline u32 n3d_pack_rgb_f32(f32 r, f32 g, f32 b) { return ((u32)n3d_f32_to_u8(r) << N3D_SHIFT_16) | ((u32)n3d_f32_to_u8(g) << N3D_SHIFT_8) | (u32)n3d_f32_to_u8(b); }
static inline u16 n3d_rd_u16(const u8 *p, b32 be) { return be ? (u16)(((u16)p[0] << N3D_SHIFT_8) | (u16)p[1]) : (u16)((u16)p[0] | ((u16)p[1] << N3D_SHIFT_8)); }
static inline u32 n3d_rd_u32(const u8 *p, b32 be) {
    return be ? (((u32)p[0] << N3D_SHIFT_24) | ((u32)p[1] << N3D_SHIFT_16) | ((u32)p[2] << N3D_SHIFT_8) | (u32)p[N3D_BYTE_3])
              : ((u32)p[0] | ((u32)p[1] << N3D_SHIFT_8) | ((u32)p[2] << N3D_SHIFT_16) | ((u32)p[N3D_BYTE_3] << N3D_SHIFT_24));
}
static inline f32 n3d_rd_f32(const u8 *p, b32 be) {
    u32 bits = n3d_rd_u32(p, be);
    f32 out = 0.0f;
    mem_copy(&out, &bits, sizeof(out));
    return n3d_sanitize_f32(out);
}
static inline f32 n3d_rd_f64_as_f32(const u8 *p, b32 be) {
    u8 tmp[N3D_BYTE_8];
    for (i32 i = 0; i < N3D_BYTE_8; ++i) tmp[i] = p[be ? (N3D_BYTE_7 - i) : i];
    f64 d = 0.0;
    mem_copy(&d, tmp, sizeof(d));
    return (d == d && f64_abs(d) <= (f64)N3D_F32_MAX) ? n3d_sanitize_f32((f32)f64_clamp(-(f64)N3D_MAX_COORD, d, (f64)N3D_MAX_COORD)) : 0.0f;
}
static inline N3dMat4 n3d_m4_identity(void) {
    return (N3dMat4){ .m = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f } };
}
static N3dMat4 n3d_m4_mul(N3dMat4 a, N3dMat4 b) {
    N3dMat4 r;
    for (i32 c = 0; c < N3D_RGBA_N; ++c) {
        for (i32 row = 0; row < N3D_RGBA_N; ++row) {
            r.m[c * N3D_RGBA_N + row] = a.m[row] * b.m[c * N3D_RGBA_N] + a.m[N3D_MAT4_C1 + row] * b.m[c * N3D_RGBA_N + 1] +
                a.m[N3D_MAT4_C2 + row] * b.m[c * N3D_RGBA_N + 2] + a.m[N3D_MAT4_C3 + row] * b.m[c * N3D_RGBA_N + N3D_BYTE_3];
        }
    }
    return r;
}
static N3dMat4 n3d_m4_trs(const f32 *t, const f32 *q, const f32 *s) {
    f32 ql = draw_f32_sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[N3D_BYTE_3] * q[N3D_BYTE_3]);
    f32 inv = (ql > VIS_EPS) ? (1.0f / ql) : 0.0f;
    f32 x = q[0] * inv, y = q[1] * inv, z = q[2] * inv, w = (inv > 0.0f) ? (q[N3D_BYTE_3] * inv) : 1.0f;
    f32 xx = x * x, yy = y * y, zz = z * z, xy = x * y, xz = x * z, yz = y * z, wx = w * x, wy = w * y, wz = w * z;
    return (N3dMat4){ .m = {
        (1.0f - VIS_TWO * (yy + zz)) * s[0], (VIS_TWO * (xy + wz)) * s[0], (VIS_TWO * (xz - wy)) * s[0], 0.0f,
        (VIS_TWO * (xy - wz)) * s[1], (1.0f - VIS_TWO * (xx + zz)) * s[1], (VIS_TWO * (yz + wx)) * s[1], 0.0f,
        (VIS_TWO * (xz + wy)) * s[2], (VIS_TWO * (yz - wx)) * s[2], (1.0f - VIS_TWO * (xx + yy)) * s[2], 0.0f,
        t[0], t[1], t[2], 1.0f,
    } };
}
static inline N3dVec3 n3d_m4_xform_pt(const N3dMat4 *m, N3dVec3 p) {
    return n3d_v3(m->m[0] * p.x + m->m[N3D_MAT4_C1] * p.y + m->m[N3D_MAT4_C2] * p.z + m->m[N3D_MAT4_C3],
                  m->m[1] * p.x + m->m[N3D_MAT4_C1 + 1] * p.y + m->m[N3D_MAT4_C2 + 1] * p.z + m->m[N3D_MAT4_C3 + 1],
                  m->m[2] * p.x + m->m[N3D_MAT4_C1 + 2] * p.y + m->m[N3D_MAT4_C2 + 2] * p.z + m->m[N3D_MAT4_C3 + 2]);
}
static inline N3dVec3 n3d_m4_xform_norm(const N3dMat4 *m, N3dVec3 n) {
    f32 a00 = m->m[0], a10 = m->m[1], a20 = m->m[2], a01 = m->m[N3D_MAT4_C1], a11 = m->m[N3D_MAT4_C1 + 1];
    f32 a21 = m->m[N3D_MAT4_C1 + 2], a02 = m->m[N3D_MAT4_C2], a12 = m->m[N3D_MAT4_C2 + 1], a22 = m->m[N3D_MAT4_C2 + 2];
    return n3d_v3_norm(n3d_v3(
        (a11 * a22 - a12 * a21) * n.x + (a12 * a20 - a10 * a22) * n.y + (a10 * a21 - a11 * a20) * n.z,
        (a02 * a21 - a01 * a22) * n.x + (a00 * a22 - a02 * a20) * n.y + (a01 * a20 - a00 * a21) * n.z,
        (a01 * a12 - a02 * a11) * n.x + (a02 * a10 - a00 * a12) * n.y + (a00 * a11 - a01 * a10) * n.z));
}

/* ---- Mesh Lifecycle, Token & File Helpers ---- */

static void note_3d_mesh_free(Note3dMesh *m) {
    if (!m) return;
    os_mem_free(m->verts);
    os_mem_free(m->tris);
    os_mem_free(m->objs);
    os_mem_free(m);
}
static b32 n3d_grow_arr(void **ptr, i32 *cap, i32 need, i32 max_n, usize elem_sz) {
    if (need <= *cap) return 1;
    if (need > max_n) return 0;
    b32 was_empty = (*ptr == 0);
    i32 ncap = i32_min(max_n, i32_max(need, (*cap > 0) ? (*cap * 2) : N3D_INIT_CAP));
    void *nb = os_mem_realloc(*ptr, (usize)ncap * elem_sz);
    if (!nb) return 0;
    if (was_empty) mem_zero(nb, elem_sz);
    *ptr = nb;
    *cap = ncap;
    return 1;
}
static N3dVertH n3d_push_vert(Note3dMesh *m, N3dVec3 pos, N3dVec3 norm, u32 rgb, b32 has_vcol) {
    if (m->vert_count >= N3D_MAX_VERTS) {
        m->was_capped = 1;
        return n3d_vert_h_nil();
    }
    if (!n3d_grow_arr((void **)&m->verts, &m->vert_cap, m->vert_count + 2, N3D_MAX_VERTS + 1, sizeof(Note3dVert))) return n3d_vert_h_nil();
    i32 idx = ++m->vert_count;
    m->verts[idx] = (Note3dVert){
        .pos = { n3d_sanitize_f32(pos.x), n3d_sanitize_f32(pos.y), n3d_sanitize_f32(pos.z) },
        .norm = { n3d_sanitize_f32(norm.x), n3d_sanitize_f32(norm.y), n3d_sanitize_f32(norm.z) },
        .color_rgb = (rgb & (u32)N3D_WHITE_RGB) | (has_vcol ? (u32)N3D_VCOL_BIT : 0u),
    };
    if (has_vcol) m->has_vcolors = 1;
    return n3d_vert_h_make((u16)idx);
}
static b32 n3d_push_tri(Note3dMesh *m, N3dVertH i0, N3dVertH i1, N3dVertH i2, N3dMatH mat_h, N3dObjH obj_h) {
    if (m->tri_count >= N3D_MAX_TRIS) {
        m->was_capped = 1;
        return 0;
    }
    if (!BASE_HANDLE_VALID_IN(i0, m->vert_count) || !BASE_HANDLE_VALID_IN(i1, m->vert_count) ||
        !BASE_HANDLE_VALID_IN(i2, m->vert_count)) return 0;
    if (!n3d_grow_arr((void **)&m->tris, &m->tri_cap, m->tri_count + 1, N3D_MAX_TRIS, sizeof(Note3dTri))) return 0;
    m->tris[m->tri_count++] = (Note3dTri){ i0, i1, i2, mat_h, obj_h };
    return 1;
}
static N3dMatH n3d_add_mat(Note3dMesh *m, Str name, f32 r, f32 g, f32 b, f32 metal, f32 rough) {
    if (m->mat_count >= N3D_MAX_MTLS) return n3d_mat_h_nil();
    i32 idx = ++m->mat_count;
    Note3dMat *mt = &m->mats[idx];
    mem_zero(mt, sizeof(*mt));
    cstr_copy(mt->name, N3D_MTL_NAME_CAP, name);
    mt->kd[0] = f32_clamp(0.0f, n3d_sanitize_f32(r), 1.0f);
    mt->kd[1] = f32_clamp(0.0f, n3d_sanitize_f32(g), 1.0f);
    mt->kd[2] = f32_clamp(0.0f, n3d_sanitize_f32(b), 1.0f);
    mt->metallic = f32_clamp(0.0f, n3d_sanitize_f32(metal), 1.0f);
    mt->roughness = f32_clamp(N3D_MIN_ROUGH, n3d_sanitize_f32(rough), 1.0f);
    return n3d_mat_h_make((u8)idx);
}
static Str n3d_next_ws_tok(Str *rem) {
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
static b32 n3d_parse_f32_tok(Str *rem, f32 *out) {
    Str t = n3d_next_ws_tok(rem);
    return (t.len > 0 && str_parse_f32(t, out)) ? 1 : 0;
}
static b32 n3d_parse_v3_tok(Str *rem, N3dVec3 *out) { return (n3d_parse_f32_tok(rem, &out->x) && n3d_parse_f32_tok(rem, &out->y) && n3d_parse_f32_tok(rem, &out->z)) ? 1 : 0; }
static N3dVec3 n3d_rd_v3_le(const u8 *p) { return n3d_v3(n3d_rd_f32(p, 0), n3d_rd_f32(p + N3D_BYTE_4, 0), n3d_rd_f32(p + N3D_BYTE_8, 0)); }
static Str n3d_next_line_trim(Str *rem) {
    Cut lc = str_cut(*rem, '\n');
    *rem = lc.ok ? lc.tail : STR_EMPTY;
    return str_trim(lc.head);
}
static b32 n3d_read_sibling_file(const char *base_path, Str rel, isize max_bytes, u8 **out_data, isize *out_len) {
    *out_data = 0;
    *out_len = 0;
    if (!base_path || !base_path[0] || rel.len <= 0) return 0;
    const char *s1 = cstr_find_last_char(base_path, '/'), *s2 = cstr_find_last_char(base_path, '\\');
    const char *sep = (s1 && (!s2 || s1 > s2)) ? s1 : s2;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *full = arena_push_raw(scratch.arena, char, PATH_CAP);
    StrBuf sb = sb_from_buf(full, PATH_CAP);
    if (sep) sb_str(&sb, str_make(base_path, (isize)(sep - base_path) + 1));
    sb_str(&sb, rel);
    b32 ok = os_fs_read_file(full, max_bytes, out_data, out_len);
    scratch_end(scratch);
    return ok && *out_data && *out_len > 0;
}

/* ---- 1. Wavefront .obj + Linked .mtl Parser ---- */

static void n3d_parse_obj_mtl(Note3dMesh *m, Str src) {
    Note3dMat *cur = 0;
    for (Str rem = src; rem.len > 0;) {
        Str line = n3d_next_line_trim(&rem);
        if (line.len <= 0 || line.data[0] == '#') continue;
        Str kw = n3d_next_ws_tok(&line);
        if (str_eq_nocase(kw, STR("newmtl"))) {
            Str nm = str_trim(line);
            N3dMatH mh = (nm.len > 0) ? n3d_add_mat(m, nm, N3D_CLAY_R, N3D_CLAY_G, N3D_CLAY_B, N3D_DEF_METAL, N3D_DEF_ROUGH) : n3d_mat_h_nil();
            cur = n3d_mat_h_is_valid(mh) ? &m->mats[mh.v] : 0;
        } else if (cur && (str_eq_nocase(kw, STR("Kd")) || str_eq_nocase(kw, STR("Ks")) || str_eq_nocase(kw, STR("Ke")))) {
            f32 r = 0.0f, g = 0.0f, b = 0.0f;
            if (!n3d_parse_f32_tok(&line, &r)) continue;
            if (!n3d_parse_f32_tok(&line, &g)) g = r;
            if (!n3d_parse_f32_tok(&line, &b)) b = g;
            u8 c1 = ascii_lower(kw.data[1]);
            if (c1 == 's') cur->metallic = f32_clamp(0.0f, (r + g + b) * N3D_THIRD, 1.0f);
            else {
                f32 *dst = (c1 == 'e') ? cur->ke : cur->kd;
                dst[0] = f32_clamp(0.0f, r, 1.0f);
                dst[1] = f32_clamp(0.0f, g, 1.0f);
                dst[2] = f32_clamp(0.0f, b, 1.0f);
            }
        } else if (cur && str_eq_nocase(kw, STR("Ns"))) {
            f32 ns = 0.0f;
            if (n3d_parse_f32_tok(&line, &ns)) cur->roughness = f32_clamp(N3D_MIN_ROUGH, 1.0f - f32_clamp(0.0f, ns / (f32)N3D_MAT_NS_SCALE, 1.0f) * N3D_ROUGH_SPEC_GAIN, 1.0f);
        }
    }
}
static b32 n3d_obj_face_idx(Str tok, i32 vcnt, i32 ncnt, i32 *out_v, i32 *out_n) {
    *out_v = IDX_NONE;
    *out_n = IDX_NONE;
    Cut c1 = str_cut(tok, '/');
    i64 vi = 0, ni = 0;
    if (!str_parse_i64(c1.head, &vi) || vi == 0) return 0;
    i64 rv = (vi > 0) ? (vi - 1) : ((i64)vcnt + vi);
    if (rv < 0 || rv >= (i64)vcnt) return 0;
    *out_v = (i32)rv;
    if (c1.ok) {
        Cut c2 = str_cut(c1.tail, '/');
        if (c2.ok && c2.tail.len > 0 && str_parse_i64(c2.tail, &ni) && ni != 0) {
            i64 rn = (ni > 0) ? (ni - 1) : ((i64)ncnt + ni);
            if (rn >= 0 && rn < (i64)ncnt) *out_n = (i32)rn;
        }
    }
    return 1;
}

static void n3d_parse_obj(Note3dMesh *m, Str src, const char *path) {
    cstr_copy_cstr(m->fmt_label, N3D_FMT_LABEL_CAP, "OBJ");
    N3dVec3 *norms = 0;
    N3dVertH *obj_vmap = 0;
    i32 norm_count = 0, norm_cap = 0, obj_v_count = 0, obj_v_cap = 0;
    N3dMatH cur_mtl = n3d_mat_h_nil();
    N3dObjH cur_obj = n3d_obj_h_nil();
    Str rem = src;
    while (rem.len > 0) {
        Str line = n3d_next_line_trim(&rem);
        if (line.len <= 0 || line.data[0] == '#') continue;
        Str kw = n3d_next_ws_tok(&line);
        if (str_eq(kw, STR("v"))) {
            N3dVec3 vp = {0}, vc = {0};
            if (n3d_parse_v3_tok(&line, &vp)) {
                b32 has_c = n3d_parse_v3_tok(&line, &vc);
                N3dVertH vh = n3d_push_vert(m, vp, n3d_v3(0.0f, 0.0f, 0.0f),
                                            has_c ? n3d_pack_rgb_f32(vc.x, vc.y, vc.z) : (u32)N3D_WHITE_RGB, has_c);
                if (n3d_vert_h_is_valid(vh) && n3d_grow_arr((void **)&obj_vmap, &obj_v_cap, obj_v_count + 1, N3D_MAX_VERTS, sizeof(N3dVertH))) {
                    obj_vmap[obj_v_count++] = vh;
                }
            }
        } else if (str_eq(kw, STR("vn"))) {
            N3dVec3 vn = {0};
            if (n3d_parse_v3_tok(&line, &vn) && n3d_grow_arr((void **)&norms, &norm_cap, norm_count + 1, N3D_MAX_VERTS, sizeof(N3dVec3))) {
                norms[norm_count++] = n3d_v3_norm(vn);
            }
        } else if (str_eq(kw, STR("o")) || str_eq(kw, STR("g"))) {
            Str nm = str_trim(line);
            cur_obj = n3d_add_or_find_obj(m, (nm.len > 0) ? nm : STR("Default"));
        } else if (str_eq(kw, STR("f"))) {
            if (m->tri_count >= N3D_MAX_TRIS) {
                m->was_capped = 1;
                continue;
            }
            N3dVertH fv[N3D_FACE_VERTS_CAP];
            i32 fn[N3D_FACE_VERTS_CAP], fc = 0;
            while (fc < N3D_FACE_VERTS_CAP) {
                Str vt = n3d_next_ws_tok(&line);
                if (vt.len <= 0) break;
                i32 v0 = IDX_NONE;
                if (!n3d_obj_face_idx(vt, obj_v_count, norm_count, &v0, &fn[fc])) continue;
                fv[fc] = obj_vmap[v0];
                if (fn[fc] >= 0) {
                    Note3dVert *vv = &m->verts[fv[fc].v];
                    N3dVec3 n = norms[fn[fc]];
                    f32 l2 = vv->norm[0] * vv->norm[0] + vv->norm[1] * vv->norm[1] + vv->norm[2] * vv->norm[2];
                    if (l2 <= VIS_EPS) {
                        vv->norm[0] = n.x;
                        vv->norm[1] = n.y;
                        vv->norm[2] = n.z;
                        m->has_normals = 1;
                    } else if (vv->norm[0] * n.x + vv->norm[1] * n.y + vv->norm[2] * n.z < N3D_SMOOTH_DOT_MIN && m->vert_count < N3D_MAX_VERTS) {
                        N3dVertH dup = n3d_push_vert(m, n3d_v3(vv->pos[0], vv->pos[1], vv->pos[2]), n, vv->color_rgb, n3d_vert_has_vcol(vv));
                        if (n3d_vert_h_is_valid(dup)) fv[fc] = dup;
                    }
                }
                fc++;
            }
            for (i32 i = 1; i + 1 < fc; ++i) {
                if (!n3d_push_tri(m, fv[0], fv[i], fv[i + 1], cur_mtl, cur_obj)) break;
            }
        } else if (str_eq(kw, STR("mtllib"))) {
            u8 *mdata = 0;
            isize mlen = 0;
            if (n3d_read_sibling_file(path, str_trim(line), N3D_MAX_MTL_BYTES, &mdata, &mlen)) {
                n3d_parse_obj_mtl(m, str_make(mdata, mlen));
                os_mem_free(mdata);
            }
        } else if (str_eq(kw, STR("usemtl"))) {
            Str nm = str_trim(line);
            cur_mtl = n3d_mat_h_nil();
            for (i32 i = 1; i <= m->mat_count; ++i) if (str_eq_cstr(nm, m->mats[i].name)) cur_mtl = n3d_mat_h_make((u8)i);
        }
    }
    os_mem_free(obj_vmap);
    os_mem_free(norms);
}

/* ---- 2. STL Parser (Auto Binary vs ASCII with Spatial Vertex Welding) ---- */

static u32 n3d_f32_bits_clean(f32 v) {
    u32 b = 0;
    mem_copy(&b, &v, sizeof(b));
    return (b == (u32)N3D_SIGN_BIT_F32) ? 0u : b;
}
static N3dVertH n3d_weld_vert(Note3dMesh *m, N3dVertH *htbl, N3dVec3 p) {
    p = n3d_v3(n3d_sanitize_f32(p.x), n3d_sanitize_f32(p.y), n3d_sanitize_f32(p.z));
    u32 slot = ((n3d_f32_bits_clean(p.x) * (u32)N3D_HASH_P1) ^ (n3d_f32_bits_clean(p.y) * (u32)N3D_HASH_P2) ^
                (n3d_f32_bits_clean(p.z) * (u32)N3D_HASH_P3)) & (u32)N3D_STL_WELD_MASK;
    for (i32 probe = 0; probe < N3D_STL_WELD_SLOTS; ++probe) {
        N3dVertH vh = htbl[slot];
        if (n3d_vert_h_is_nil(vh)) {
            N3dVertH nv = n3d_push_vert(m, p, n3d_v3(0.0f, 0.0f, 0.0f), (u32)N3D_WHITE_RGB, 0);
            if (n3d_vert_h_is_valid(nv)) htbl[slot] = nv;
            return nv;
        }
        if (m->verts[vh.v].pos[0] == p.x && m->verts[vh.v].pos[1] == p.y && m->verts[vh.v].pos[2] == p.z) return vh;
        slot = (slot + 1u) & (u32)N3D_STL_WELD_MASK;
    }
    return n3d_push_vert(m, p, n3d_v3(0.0f, 0.0f, 0.0f), (u32)N3D_WHITE_RGB, 0);
}
static void n3d_parse_stl(Note3dMesh *m, Str src) {
    cstr_copy_cstr(m->fmt_label, N3D_FMT_LABEL_CAP, "STL");
    b32 is_bin = 0;
    u32 bin_tris = 0;
    if (src.len >= N3D_STL_MIN_BIN) {
        bin_tris = n3d_rd_u32(src.data + N3D_STL_HDR_BYTES, 0);
        u64 exp = (u64)N3D_STL_MIN_BIN + (u64)bin_tris * (u64)N3D_STL_REC_BYTES;
        if (bin_tris > 0u &&
            (exp == (u64)src.len || (exp <= (u64)src.len && !str_starts_with_nocase(str_trim(str_slice(src, 0, N3D_STL_HDR_BYTES)), STR("solid"))))) {
            is_bin = 1;
        }
    }
    N3dVertH *htbl = (N3dVertH *)os_mem_calloc((usize)N3D_STL_WELD_SLOTS, sizeof(N3dVertH));
    if (!htbl) return;
    if (is_bin) {
        u32 n = (bin_tris > (u32)N3D_MAX_TRIS) ? (u32)N3D_MAX_TRIS : bin_tris;
        if (bin_tris > (u32)N3D_MAX_TRIS) m->was_capped = 1;
        const u8 *p = src.data + N3D_STL_MIN_BIN;
        for (u32 i = 0; i < n; ++i) {
            const u8 *r = p + (usize)i * (usize)N3D_STL_REC_BYTES;
            N3dVertH v0 = n3d_weld_vert(m, htbl, n3d_rd_v3_le(r + N3D_MAT4_C3));
            N3dVertH v1 = n3d_weld_vert(m, htbl, n3d_rd_v3_le(r + N3D_STL_V1_OFF));
            N3dVertH v2 = n3d_weld_vert(m, htbl, n3d_rd_v3_le(r + N3D_STL_V2_OFF));
            if (n3d_vert_h_is_valid(v0) && n3d_vert_h_is_valid(v1) && n3d_vert_h_is_valid(v2)) (void)n3d_push_tri(m, v0, v1, v2, n3d_mat_h_nil(), n3d_obj_h_nil());
        }
    } else {
        Str rem = src;
        N3dVertH fv[N3D_TRI_V_N];
        i32 vc = 0;
        N3dObjH cur_obj = n3d_obj_h_nil();
        while (rem.len > 0) {
            Str line = n3d_next_line_trim(&rem), kw = n3d_next_ws_tok(&line);
            if (str_eq_nocase(kw, STR("solid"))) {
                cur_obj = n3d_add_obj(m, str_trim(line));
            } else if (str_eq_nocase(kw, STR("endsolid"))) {
                cur_obj = n3d_obj_h_nil();
            } else if (str_eq_nocase(kw, STR("vertex"))) {
                N3dVec3 vp = {0};
                if (n3d_parse_v3_tok(&line, &vp) && vc < N3D_TRI_V_N) fv[vc++] = n3d_weld_vert(m, htbl, vp);
            } else if (str_eq_nocase(kw, STR("endfacet"))) {
                if (vc == N3D_TRI_V_N && n3d_vert_h_is_valid(fv[0]) && n3d_vert_h_is_valid(fv[1]) && n3d_vert_h_is_valid(fv[2])) {
                    (void)n3d_push_tri(m, fv[0], fv[1], fv[2], n3d_mat_h_nil(), cur_obj);
                }
                vc = 0;
            }
        }
    }
    os_mem_free(htbl);
}

/* ---- 3. PLY Parser (ASCII & Binary Little/Big Endian) ---- */

static u8 n3d_ply_type(Str s) {
    static const char *const kNm[] = {
        "char", "int8", "uchar", "uint8", "short", "int16", "ushort", "uint16",
        "int", "int32", "uint", "uint32", "float", "float32", "double", "float64",
    };
    static const u8 kCd[] = {
        N3D_PLY_DT_I8, N3D_PLY_DT_I8, N3D_PLY_DT_U8, N3D_PLY_DT_U8, N3D_PLY_DT_I16, N3D_PLY_DT_I16,
        N3D_PLY_DT_U16, N3D_PLY_DT_U16, N3D_PLY_DT_I32, N3D_PLY_DT_I32, N3D_PLY_DT_U32, N3D_PLY_DT_U32,
        N3D_PLY_DT_F32, N3D_PLY_DT_F32, N3D_PLY_DT_F64, N3D_PLY_DT_F64,
    };
    for (isize i = 0; i < countof(kNm); ++i) if (str_eq_cstr(s, kNm[i])) return kCd[i];
    return N3D_PLY_DT_NONE;
}
static i32 n3d_ply_type_size(u8 dt) {
    static const u8 kSz[] = { 0, 1, 1, 2, 2, N3D_BYTE_4, N3D_BYTE_4, N3D_BYTE_4, N3D_BYTE_8 };
    return (dt < countof(kSz)) ? (i32)kSz[dt] : 0;
}
static f32 n3d_ply_rd_num(const u8 *p, u8 dt, b32 be) {
    if (dt == N3D_PLY_DT_F32) return n3d_rd_f32(p, be);
    if (dt == N3D_PLY_DT_F64) return n3d_rd_f64_as_f32(p, be);
    if (dt == N3D_PLY_DT_U8) return (f32)p[0];
    if (dt == N3D_PLY_DT_I8) return (f32)(i8)p[0];
    if (dt == N3D_PLY_DT_U16) return (f32)n3d_rd_u16(p, be);
    if (dt == N3D_PLY_DT_I16) return (f32)(i16)n3d_rd_u16(p, be);
    if (dt == N3D_PLY_DT_U32) return (f32)n3d_rd_u32(p, be);
    return (dt == N3D_PLY_DT_I32) ? (f32)(i32)n3d_rd_u32(p, be) : 0.0f;
}
static i32 n3d_ply_rd_i32(const u8 *p, u8 dt, b32 be) {
    if (dt == N3D_PLY_DT_U8) return (i32)p[0];
    if (dt == N3D_PLY_DT_I8) return (i32)(i8)p[0];
    if (dt == N3D_PLY_DT_U16) return (i32)n3d_rd_u16(p, be);
    if (dt == N3D_PLY_DT_I16) return (i32)(i16)n3d_rd_u16(p, be);
    if (dt == N3D_PLY_DT_U32) return (i32)u64_min((u64)n3d_rd_u32(p, be), (u64)I32_MAX);
    if (dt == N3D_PLY_DT_I32) return (i32)n3d_rd_u32(p, be);
    f64 d = (f64)n3d_ply_rd_num(p, dt, be);
    return (d == d) ? (i32)f64_clamp(0.0, d, (f64)I32_MAX) : 0;
}
static N3dVertH n3d_ply_push_vals(Note3dMesh *m, const f32 *vals, const i32 *role, b32 has_n, b32 has_c, f32 csc) {
    N3dVec3 pos = n3d_v3(vals[role[0]], vals[role[1]], vals[role[2]]);
    N3dVec3 nrm = has_n ? n3d_v3_norm(n3d_v3(vals[role[N3D_BYTE_3]], vals[role[N3D_BYTE_4]], vals[role[N3D_BYTE_5]]))
                        : n3d_v3(0.0f, 0.0f, 0.0f);
    u32 rgb = has_c ? n3d_pack_rgb_f32(vals[role[N3D_BYTE_6]] * csc, vals[role[N3D_BYTE_7]] * csc, vals[role[N3D_BYTE_8]] * csc)
                    : (u32)N3D_WHITE_RGB;
    return n3d_push_vert(m, pos, nrm, rgb, has_c);
}
static void n3d_ply_emit_face(Note3dMesh *m, const i32 *fv, i32 take) {
    for (i32 k = 1; k + 1 < take; ++k) {
        if (!n3d_push_tri(m, n3d_vert_h_from_idx0(fv[0]), n3d_vert_h_from_idx0(fv[k]), n3d_vert_h_from_idx0(fv[k + 1]), n3d_mat_h_nil(), n3d_obj_h_nil())) break;
    }
}
static void n3d_parse_ply(Note3dMesh *m, Str src) {
    cstr_copy_cstr(m->fmt_label, N3D_FMT_LABEL_CAP, "PLY");
    u8 fmt = N3D_PLY_FMT_ASCII, f_cnt_dt = N3D_PLY_DT_U8, f_idx_dt = N3D_PLY_DT_I32, v_dt[N3D_PLY_MAX_PROPS];
    i32 v_off[N3D_PLY_MAX_PROPS], role[N3D_PLY_ROLE_N], v_count = 0, f_count = 0, cur_elem = 0, v_prop_n = 0, v_stride = 0;
    for (i32 i = 0; i < N3D_PLY_ROLE_N; ++i) role[i] = IDX_NONE;
    static const char *const kRA[N3D_PLY_ROLE_N] = { "x", "y", "z", "nx", "ny", "nz", "red", "green", "blue" };
    static const char *const kRB[N3D_PLY_ROLE_N] = { "x", "y", "z", "nx", "ny", "nz", "r", "g", "b" };
    Str rem = src;
    b32 found_end = 0;
    while (rem.len > 0) {
        Str line = n3d_next_line_trim(&rem);
        if (str_eq(line, STR("end_header"))) {
            found_end = 1;
            break;
        }
        Str kw = n3d_next_ws_tok(&line);
        if (str_eq(kw, STR("format"))) {
            Str ft = n3d_next_ws_tok(&line);
            if (str_eq(ft, STR("binary_little_endian"))) fmt = N3D_PLY_FMT_BIN_LE;
            else if (str_eq(ft, STR("binary_big_endian"))) fmt = N3D_PLY_FMT_BIN_BE;
        } else if (str_eq(kw, STR("element"))) {
            Str en = n3d_next_ws_tok(&line);
            i64 cnt = 0;
            (void)str_parse_i64(n3d_next_ws_tok(&line), &cnt);
            cur_elem = str_eq(en, STR("vertex")) ? 1 : (str_eq(en, STR("face")) ? 2 : 0);
            if (cur_elem == 1) v_count = (i32)i64_clamp(0, cnt, (i64)N3D_MAX_VERTS * N3D_BYTE_4);
            else if (cur_elem == 2) f_count = (i32)i64_clamp(0, cnt, (i64)N3D_MAX_TRIS * N3D_BYTE_4);
        } else if (str_eq(kw, STR("property"))) {
            Str t1 = n3d_next_ws_tok(&line);
            if (cur_elem == 1 && !str_eq(t1, STR("list")) && v_prop_n < N3D_PLY_MAX_PROPS) {
                u8 dt = n3d_ply_type(t1);
                Str nm = n3d_next_ws_tok(&line);
                i32 sz = n3d_ply_type_size(dt);
                if (sz > 0) {
                    i32 pi = v_prop_n++;
                    v_dt[pi] = dt;
                    v_off[pi] = v_stride;
                    v_stride += sz;
                    for (i32 r = 0; r < N3D_PLY_ROLE_N; ++r) {
                        if (str_eq_cstr(nm, kRA[r]) || str_eq_cstr(nm, kRB[r])) role[r] = pi;
                    }
                }
            } else if (cur_elem == 2 && str_eq(t1, STR("list"))) {
                f_cnt_dt = n3d_ply_type(n3d_next_ws_tok(&line));
                f_idx_dt = n3d_ply_type(n3d_next_ws_tok(&line));
            }
        }
    }
    if (!found_end || v_count <= 0 || role[0] < 0 || role[1] < 0 || role[2] < 0) return;
    b32 has_n = (role[N3D_BYTE_3] >= 0 && role[N3D_BYTE_4] >= 0 && role[N3D_BYTE_5] >= 0) ? 1 : 0;
    b32 has_c = (role[N3D_BYTE_6] >= 0 && role[N3D_BYTE_7] >= 0 && role[N3D_BYTE_8] >= 0) ? 1 : 0;
    f32 csc = (has_c && (v_dt[role[N3D_BYTE_6]] == N3D_PLY_DT_F32 || v_dt[role[N3D_BYTE_6]] == N3D_PLY_DT_F64)) ? 1.0f : N3D_INV_U8;
    f32 vals[N3D_PLY_MAX_PROPS];
    if (fmt == N3D_PLY_FMT_ASCII) {
        for (i32 vi = 0; vi < v_count && rem.len > 0; ++vi) {
            Str line = n3d_next_line_trim(&rem);
            for (i32 p = 0; p < v_prop_n; ++p) vals[p] = n3d_parse_f32_tok(&line, &vals[p]) ? vals[p] : 0.0f;
            if (n3d_vert_h_is_nil(n3d_ply_push_vals(m, vals, role, has_n, has_c, csc))) break;
        }
        if (has_n) m->has_normals = 1;
        for (i32 fi = 0; fi < f_count && rem.len > 0; ++fi) {
            Str line = n3d_next_line_trim(&rem);
            i64 nv = 0, idx = 0;
            if (!str_parse_i64(n3d_next_ws_tok(&line), &nv) || nv < N3D_TRI_V_N) continue;
            i32 fv[N3D_FACE_VERTS_CAP], take = (i32)i64_min(nv, (i64)N3D_FACE_VERTS_CAP);
            for (i32 k = 0; k < take; ++k) fv[k] = str_parse_i64(n3d_next_ws_tok(&line), &idx) ? (i32)i64_clamp((i64)IDX_NONE, idx, (i64)I32_MAX) : 0;
            n3d_ply_emit_face(m, fv, take);
        }
        return;
    }
    b32 be = (fmt == N3D_PLY_FMT_BIN_BE) ? 1 : 0;
    const u8 *cur = rem.data, *end = rem.data + rem.len;
    for (i32 vi = 0; vi < v_count && cur + v_stride <= end; ++vi) {
        for (i32 p = 0; p < v_prop_n; ++p) vals[p] = n3d_ply_rd_num(cur + v_off[p], v_dt[p], be);
        cur += v_stride;
        if (n3d_vert_h_is_nil(n3d_ply_push_vals(m, vals, role, has_n, has_c, csc))) {
            usize skip = (usize)(v_count - 1 - vi) * (usize)v_stride;
            cur = (skip <= (usize)(end - cur)) ? (cur + skip) : end;
            break;
        }
    }
    if (has_n) m->has_normals = 1;
    i32 csz = n3d_ply_type_size(f_cnt_dt), isz = n3d_ply_type_size(f_idx_dt);
    if (csz <= 0 || isz <= 0) return;
    for (i32 fi = 0; fi < f_count && cur + csz <= end; ++fi) {
        i32 nv = n3d_ply_rd_i32(cur, f_cnt_dt, be);
        cur += csz;
        if (nv <= 0 || (usize)nv > (usize)(end - cur) / (usize)isz) break;
        i32 fv[N3D_FACE_VERTS_CAP], take = i32_min(nv, N3D_FACE_VERTS_CAP);
        for (i32 k = 0; k < take; ++k) fv[k] = n3d_ply_rd_i32(cur + (usize)k * (usize)isz, f_idx_dt, be);
        cur += (usize)nv * (usize)isz;
        n3d_ply_emit_face(m, fv, take);
    }
}

/* ---- 4. Mini Iterative JSON Parser & Base64 Decoder (for glTF 2.0 / GLB) ---- */

typedef u8 N3dJsonKind;
enum { N3DJ_NONE = 0, N3DJ_OBJ = 1, N3DJ_ARR = 2, N3DJ_STR = 3, N3DJ_NUM = 4, N3DJ_BOOL = 5, N3DJ_NULL = 6 };
typedef struct { N3dJsonKind kind; u8 pad0; N3djNodeH first_child, last_child, next_sib; i32 key_off, key_len, val_off, val_len; } N3dJsonNode;
BASE_STATIC_ASSERT(sizeof(N3dJsonNode) == 24, "N3dJsonNode compact");
typedef struct { const u8 *src; i32 len, count, cap; N3dJsonNode *nodes; } N3dJson;

static void n3dj_skip_ws(const u8 *d, i32 len, i32 *p) { while (*p < len && ascii_is_space(d[*p])) (*p)++; }
static b32 n3dj_scan_str(const u8 *d, i32 len, i32 *p, i32 *off, i32 *slen) {
    if (*p >= len || d[*p] != '"') return 0;
    i32 s0 = ++(*p);
    while (*p < len) {
        if (d[*p] == '"') {
            if (off) *off = s0;
            if (slen) *slen = *p - s0;
            (*p)++;
            return 1;
        }
        (*p) += (d[*p] == '\\') ? 2 : 1;
    }
    return 0;
}
static N3djNodeH n3dj_add(N3dJson *j, N3dJsonKind k, N3djNodeH par, i32 ko, i32 kl, i32 vo, i32 vl) {
    if (!n3d_grow_arr((void **)&j->nodes, &j->cap, j->count + 2, N3D_JSON_MAX_NODES, sizeof(N3dJsonNode))) return n3dj_node_h_nil();
    i32 idx = ++j->count;
    N3djNodeH h = n3dj_node_h_make((u16)idx);
    j->nodes[idx] = (N3dJsonNode){
        .kind = k, .key_off = ko, .key_len = kl, .val_off = vo, .val_len = vl,
    };
    if (n3dj_node_h_is_valid(par)) {
        N3dJsonNode *pn = &j->nodes[par.v];
        if (n3dj_node_h_is_nil(pn->first_child)) pn->first_child = h;
        else j->nodes[pn->last_child.v].next_sib = h;
        pn->last_child = h;
    }
    return h;
}
static b32 n3dj_parse(N3dJson *j, Str src) {
    mem_zero(j, sizeof(*j));
    j->src = src.data;
    j->len = (i32)i64_min(src.len, (i64)N3D_MAX_INPUT);
    N3djNodeH stk_idx[N3D_JSON_MAX_DEPTH];
    i32 sp = 0, p = 0;
    u8 stk_st[N3D_JSON_MAX_DEPTH];
    n3dj_skip_ws(j->src, j->len, &p);
    if (p >= j->len || (j->src[p] != '{' && j->src[p] != '[')) return 0;
    N3djNodeH root = n3dj_add(j, (j->src[p] == '{') ? N3DJ_OBJ : N3DJ_ARR, n3dj_node_h_nil(), 0, 0, p, 1);
    if (n3dj_node_h_is_nil(root)) return 0;
    stk_idx[0] = root;
    stk_st[sp++] = (j->src[p++] == '{') ? 2u : 0u;
    for (i32 iter = 0; iter < N3D_JSON_MAX_NODES * N3D_BYTE_4 && sp > 0 && p < j->len; ++iter) {
        n3dj_skip_ws(j->src, j->len, &p);
        if (p >= j->len) break;
        N3djNodeH par = stk_idx[sp - 1];
        i32 ko = 0, kl = 0;
        u8 st = stk_st[sp - 1], c = j->src[p];
        if ((st <= 1u && c == ']') || (st >= 2u && c == '}')) {
            p++;
            sp--;
            continue;
        }
        if (st == 1u || st == N3D_BYTE_3) {
            if (c != ',') break;
            p++;
            n3dj_skip_ws(j->src, j->len, &p);
        }
        if (st >= 2u) {
            if (!n3dj_scan_str(j->src, j->len, &p, &ko, &kl)) break;
            n3dj_skip_ws(j->src, j->len, &p);
            if (p >= j->len || j->src[p++] != ':') break;
            n3dj_skip_ws(j->src, j->len, &p);
            stk_st[sp - 1] = N3D_BYTE_3;
        } else stk_st[sp - 1] = 1u;
        if (p >= j->len) break;
        c = j->src[p];
        if (c == '{' || c == '[') {
            if (sp >= N3D_JSON_MAX_DEPTH) break;
            N3djNodeH ni = n3dj_add(j, (c == '{') ? N3DJ_OBJ : N3DJ_ARR, par, ko, kl, p, 1);
            if (n3dj_node_h_is_nil(ni)) break;
            stk_idx[sp] = ni;
            stk_st[sp++] = (c == '{') ? 2u : 0u;
            p++;
        } else if (c == '"') {
            i32 vo = 0, vl = 0;
            if (!n3dj_scan_str(j->src, j->len, &p, &vo, &vl) || n3dj_node_h_is_nil(n3dj_add(j, N3DJ_STR, par, ko, kl, vo, vl))) break;
        } else {
            i32 v0 = p;
            while (p < j->len && j->src[p] != ',' && j->src[p] != '}' && j->src[p] != ']' && !ascii_is_space(j->src[p])) p++;
            N3dJsonKind k = (c == 't' || c == 'f') ? N3DJ_BOOL : ((c == 'n') ? N3DJ_NULL : N3DJ_NUM);
            if (n3dj_node_h_is_nil(n3dj_add(j, k, par, ko, kl, v0, p - v0))) break;
        }
    }
    return (j->count > 0) ? 1 : 0;
}
static N3djNodeH n3dj_get(const N3dJson *j, N3djNodeH obj, Str key) {
    if (!BASE_HANDLE_VALID_IN(obj, j->count) || j->nodes[obj.v].kind != N3DJ_OBJ) return n3dj_node_h_nil();
    for (N3djNodeH ch = j->nodes[obj.v].first_child; n3dj_node_h_is_valid(ch); ch = j->nodes[ch.v].next_sib) {
        if (str_eq(str_make(j->src + j->nodes[ch.v].key_off, j->nodes[ch.v].key_len), key)) return ch;
    }
    return n3dj_node_h_nil();
}
static N3djNodeH n3dj_at(const N3dJson *j, N3djNodeH arr, i32 target) {
    if (!BASE_HANDLE_VALID_IN(arr, j->count) || j->nodes[arr.v].kind != N3DJ_ARR || target < 0) return n3dj_node_h_nil();
    i32 idx = 0;
    for (N3djNodeH ch = j->nodes[arr.v].first_child; n3dj_node_h_is_valid(ch); ch = j->nodes[ch.v].next_sib) {
        if (idx++ == target) return ch;
    }
    return n3dj_node_h_nil();
}
static Str n3dj_str(const N3dJson *j, N3djNodeH nd) {
    return BASE_HANDLE_VALID_IN(nd, j->count) ? str_make(j->src + j->nodes[nd.v].val_off, j->nodes[nd.v].val_len) : STR_EMPTY;
}
static b32 n3dj_i32(const N3dJson *j, N3djNodeH nd, i32 *out) {
    i64 v = 0;
    if (!BASE_HANDLE_VALID_IN(nd, j->count) || j->nodes[nd.v].kind != N3DJ_NUM || !str_parse_i64(n3dj_str(j, nd), &v)) return 0;
    *out = (i32)i64_clamp((i64)I32_MIN, v, (i64)I32_MAX);
    return 1;
}
static b32 n3dj_f32(const N3dJson *j, N3djNodeH nd, f32 *out) {
    f32 v = 0.0f;
    if (!BASE_HANDLE_VALID_IN(nd, j->count) || j->nodes[nd.v].kind != N3DJ_NUM || !str_parse_f32(n3dj_str(j, nd), &v)) return 0;
    *out = n3d_sanitize_f32(v);
    return 1;
}
static b32 n3dj_f32_arr(const N3dJson *j, N3djNodeH obj, Str key, f32 *dst, i32 n) {
    N3djNodeH arr = n3dj_get(j, obj, key);
    i32 k = 0;
    if (!BASE_HANDLE_VALID_IN(arr, j->count) || j->nodes[arr.v].kind != N3DJ_ARR) return 0;
    for (N3djNodeH ch = j->nodes[arr.v].first_child; n3dj_node_h_is_valid(ch) && k < n; ch = j->nodes[ch.v].next_sib) (void)n3dj_f32(j, ch, &dst[k++]);
    return (k > 0) ? 1 : 0;
}
static u8 *n3d_decode_b64(Str b64, isize *out_len) {
    *out_len = 0;
    if (b64.len <= 0) return 0;
    isize cap = isize_min((b64.len / N3D_BYTE_4 + 1) * N3D_TRI_V_N, (isize)N3D_MAX_INPUT), w = 0;
    u8 *dst = (u8 *)os_mem_alloc((usize)cap);
    if (!dst) return 0;
    i32 q[N3D_BYTE_4], qn = 0;
    for (isize i = 0; i < b64.len && w + N3D_TRI_V_N <= cap; ++i) {
        u8 c = b64.data[i];
        i32 v = (c >= 'A' && c <= 'Z') ? (i32)(c - 'A') : ((c >= 'a' && c <= 'z') ? ((i32)(c - 'a') + N3D_B64_ALPHA_OFF)
              : ((c >= '0' && c <= '9') ? ((i32)(c - '0') + N3D_B64_DIGIT_OFF)
              : ((c == '+') ? N3D_B64_PLUS_VAL : ((c == '/') ? N3D_B64_SLASH_VAL : IDX_NONE))));
        if (v < 0) continue;
        q[qn++] = v;
        if (qn == N3D_BYTE_4) {
            dst[w++] = (u8)((q[0] << N3D_B64_SHIFT_A) | (q[1] >> N3D_B64_SHIFT_B));
            dst[w++] = (u8)(((q[1] & N3D_B64_LO4_MASK) << N3D_B64_SHIFT_B) | (q[2] >> N3D_B64_SHIFT_A));
            dst[w++] = (u8)(((q[2] & N3D_B64_LO2_MASK) << N3D_B64_SHIFT_C) | q[N3D_BYTE_3]);
            qn = 0;
        }
    }
    if (qn >= 2 && w < cap) dst[w++] = (u8)((q[0] << N3D_B64_SHIFT_A) | (q[1] >> N3D_B64_SHIFT_B));
    if (qn >= N3D_TRI_V_N && w < cap) dst[w++] = (u8)(((q[1] & N3D_B64_LO4_MASK) << N3D_B64_SHIFT_B) | (q[2] >> N3D_B64_SHIFT_A));
    *out_len = w;
    return dst;
}

/* ---- 5. glTF 2.0 & GLB Parser ---- */

typedef struct { const u8 *data; isize len; b32 owned; } N3dGltfBuf;
typedef struct { const u8 *base; isize avail; i32 stride, count, comp_type, num_comps; } N3dGltfAcc;
typedef struct { i32 node_idx, depth; N3dMat4 xf; } N3dNodeFrame;

static b32 n3d_gltf_open_acc(const N3dJson *j, const N3dGltfBuf *bufs, i32 buf_cnt,
                             N3djNodeH accs_arr, N3djNodeH bvs_arr, i32 acc_idx, N3dGltfAcc *out) {
    mem_zero(out, sizeof(*out));
    N3djNodeH acc = n3dj_at(j, accs_arr, acc_idx);
    i32 bv_idx = IDX_NONE, ct = 0, cnt = 0, a_off = 0;
    if (n3dj_node_h_is_nil(acc) || !n3dj_i32(j, n3dj_get(j, acc, STR("bufferView")), &bv_idx) ||
        !n3dj_i32(j, n3dj_get(j, acc, STR("componentType")), &ct) ||
        !n3dj_i32(j, n3dj_get(j, acc, STR("count")), &cnt) || cnt <= 0) return 0;
    (void)n3dj_i32(j, n3dj_get(j, acc, STR("byteOffset")), &a_off);
    Str tp = n3dj_str(j, n3dj_get(j, acc, STR("type")));
    i32 nc = str_eq(tp, STR("VEC3")) ? N3D_RGB_N : (str_eq(tp, STR("VEC4")) ? N3D_RGBA_N : (str_eq(tp, STR("VEC2")) ? 2 : 1));
    i32 csz = (ct == N3D_GLTF_COMP_U8 || ct == N3D_GLTF_COMP_I8) ? 1 : ((ct == N3D_GLTF_COMP_U16 || ct == N3D_GLTF_COMP_I16) ? 2 : N3D_BYTE_4);
    N3djNodeH bv = n3dj_at(j, bvs_arr, bv_idx);
    i32 bi = 0, bv_off = 0, bv_len = 0, stride = 0;
    if (n3dj_node_h_is_nil(bv) || !n3dj_i32(j, n3dj_get(j, bv, STR("byteLength")), &bv_len)) return 0;
    (void)n3dj_i32(j, n3dj_get(j, bv, STR("buffer")), &bi);
    (void)n3dj_i32(j, n3dj_get(j, bv, STR("byteOffset")), &bv_off);
    (void)n3dj_i32(j, n3dj_get(j, bv, STR("byteStride")), &stride);
    if (bi < 0 || bi >= buf_cnt || !bufs[bi].data || a_off < 0 || bv_off < 0 || bv_len <= 0) return 0;
    i64 off = (i64)bv_off + (i64)a_off, bv_rem = (i64)bv_len - (i64)a_off;
    if (off < 0 || off >= (i64)bufs[bi].len || bv_rem <= 0) return 0;
    isize avail = (isize)i64_min((i64)bufs[bi].len - off, bv_rem);
    i32 esz = nc * csz, eff_s = (stride >= esz) ? stride : esz;
    if (avail < (isize)esz) return 0;
    u64 max_el = 1u + (u64)(avail - (isize)esz) / (u64)eff_s;
    i32 use_cnt = (i32)u64_min(u64_min((u64)cnt, max_el), (u64)I32_MAX);
    *out = (N3dGltfAcc){ bufs[bi].data + off, avail, eff_s, use_cnt, ct, nc };
    return 1;
}
static u32 n3d_gltf_rd_idx(const N3dGltfAcc *a, i32 i) {
    isize off = (isize)i * (isize)a->stride;
    if (a->comp_type == N3D_GLTF_COMP_U8 && off + 1 <= a->avail) return (u32)a->base[off];
    if (a->comp_type == N3D_GLTF_COMP_U16 && off + 2 <= a->avail) return (u32)n3d_rd_u16(a->base + off, 0);
    return (a->comp_type == N3D_GLTF_COMP_U32 && off + N3D_BYTE_4 <= a->avail) ? n3d_rd_u32(a->base + off, 0) : 0u;
}
static f32 n3d_gltf_rd_comp(const N3dGltfAcc *a, i32 elem, i32 c) {
    i32 csz = (a->comp_type == N3D_GLTF_COMP_U8) ? 1 : ((a->comp_type == N3D_GLTF_COMP_U16) ? 2 : N3D_BYTE_4);
    isize off = (isize)elem * (isize)a->stride + (isize)c * (isize)csz;
    if (off + csz > a->avail) return 0.0f;
    if (a->comp_type == N3D_GLTF_COMP_F32) return n3d_rd_f32(a->base + off, 0);
    if (a->comp_type == N3D_GLTF_COMP_U8) return (f32)a->base[off] * N3D_INV_U8;
    return (a->comp_type == N3D_GLTF_COMP_U16) ? ((f32)n3d_rd_u16(a->base + off, 0) * N3D_INV_U16) : 0.0f;
}
static N3dVec3 n3d_gltf_rd_v3(const N3dGltfAcc *a, i32 elem) {
    return n3d_v3(n3d_gltf_rd_comp(a, elem, 0), n3d_gltf_rd_comp(a, elem, 1), n3d_gltf_rd_comp(a, elem, 2));
}
static void n3d_gltf_emit_mesh(Note3dMesh *m, const N3dJson *j, const N3dGltfBuf *bufs, i32 buf_cnt,
                               N3djNodeH meshes_arr, N3djNodeH accs_arr, N3djNodeH bvs_arr, i32 mesh_idx, const N3dMat4 *xf, N3dObjH obj_h) {
    N3djNodeH prims = n3dj_get(j, n3dj_at(j, meshes_arr, mesh_idx), STR("primitives"));
    if (n3dj_node_h_is_nil(prims)) return;
    for (N3djNodeH pr = j->nodes[prims.v].first_child; n3dj_node_h_is_valid(pr); pr = j->nodes[pr.v].next_sib) {
        i32 mode = N3D_GLTF_MODE_TRIS, pos_ai = IDX_NONE, nrm_ai = IDX_NONE, col_ai = IDX_NONE, mat_i = IDX_NONE, idx_ai = IDX_NONE;
        (void)n3dj_i32(j, n3dj_get(j, pr, STR("mode")), &mode);
        if (mode != N3D_GLTF_MODE_TRIS && mode != N3D_GLTF_MODE_STRIP && mode != N3D_GLTF_MODE_FAN) continue;
        N3djNodeH attrs = n3dj_get(j, pr, STR("attributes"));
        N3dGltfAcc pos_a, nrm_a, col_a, idx_a;
        if (!n3dj_i32(j, n3dj_get(j, attrs, STR("POSITION")), &pos_ai) || !n3d_gltf_open_acc(j, bufs, buf_cnt, accs_arr, bvs_arr, pos_ai, &pos_a)) continue;
        b32 has_n = (n3dj_i32(j, n3dj_get(j, attrs, STR("NORMAL")), &nrm_ai) && n3d_gltf_open_acc(j, bufs, buf_cnt, accs_arr, bvs_arr, nrm_ai, &nrm_a)) ? 1 : 0;
        b32 has_c = (n3dj_i32(j, n3dj_get(j, attrs, STR("COLOR_0")), &col_ai) && n3d_gltf_open_acc(j, bufs, buf_cnt, accs_arr, bvs_arr, col_ai, &col_a)) ? 1 : 0;
        (void)n3dj_i32(j, n3dj_get(j, pr, STR("material")), &mat_i);
        N3dMatH mat_h = (mat_i >= 0 && mat_i < m->mat_count) ? n3d_mat_h_from_idx0(mat_i) : n3d_mat_h_nil();
        i32 base_v = m->vert_count, rem_v = i32_max(0, N3D_MAX_VERTS - base_v);
        i32 vtake = (i32)i64_min((i64)pos_a.count, (i64)rem_v);
        if ((i64)pos_a.count > (i64)rem_v) m->was_capped = 1;
        for (i32 vi = 0; vi < vtake; ++vi) {
            N3dVec3 wp = n3d_m4_xform_pt(xf, n3d_gltf_rd_v3(&pos_a, vi));
            N3dVec3 wn = (has_n && vi < nrm_a.count) ? n3d_m4_xform_norm(xf, n3d_gltf_rd_v3(&nrm_a, vi)) : n3d_v3(0.0f, 0.0f, 0.0f);
            N3dVec3 vc = (has_c && vi < col_a.count) ? n3d_gltf_rd_v3(&col_a, vi) : n3d_v3(1.0f, 1.0f, 1.0f);
            (void)n3d_push_vert(m, wp, wn, has_c ? n3d_pack_rgb_f32(vc.x, vc.y, vc.z) : (u32)N3D_WHITE_RGB, has_c);
        }
        if (has_n && vtake > 0) m->has_normals = 1;
        if (vtake <= 0) continue;
        b32 has_idx = (n3dj_i32(j, n3dj_get(j, pr, STR("indices")), &idx_ai) && n3d_gltf_open_acc(j, bufs, buf_cnt, accs_arr, bvs_arr, idx_ai, &idx_a)) ? 1 : 0;
        i32 max_inds = N3D_MAX_TRIS * N3D_TRI_V_N, raw_inds = has_idx ? idx_a.count : vtake;
        if (raw_inds > max_inds) m->was_capped = 1;
        i32 n_inds = i32_min(raw_inds, max_inds), step = (mode == N3D_GLTF_MODE_TRIS) ? N3D_TRI_V_N : 1;
        i32 k0 = (mode == N3D_GLTF_MODE_FAN) ? 1 : 0;
        for (i32 k = k0; k <= n_inds - N3D_TRI_V_N + k0; k += step) {
            i32 i_a = (mode == N3D_GLTF_MODE_FAN) ? 0 : k, i_b = (mode == N3D_GLTF_MODE_FAN) ? k : (k + 1), i_c = (mode == N3D_GLTF_MODE_FAN) ? (k + 1) : (k + 2);
            u32 a = has_idx ? n3d_gltf_rd_idx(&idx_a, i_a) : (u32)i_a, b = has_idx ? n3d_gltf_rd_idx(&idx_a, i_b) : (u32)i_b, c = has_idx ? n3d_gltf_rd_idx(&idx_a, i_c) : (u32)i_c;
            if (mode == N3D_GLTF_MODE_STRIP && (k & 1)) {
                u32 tmp = b;
                b = c;
                c = tmp;
            }
            if (vtake > 0 && a < (u32)vtake && b < (u32)vtake && c < (u32)vtake &&
                !n3d_push_tri(m, n3d_vert_h_from_idx0(base_v + (i32)a), n3d_vert_h_from_idx0(base_v + (i32)b), n3d_vert_h_from_idx0(base_v + (i32)c), mat_h, obj_h)) break;
        }
    }
}
static N3dMat4 n3d_gltf_node_local(const N3dJson *j, N3djNodeH nd) {
    N3dMat4 mat = n3d_m4_identity();
    if (n3dj_f32_arr(j, nd, STR("matrix"), mat.m, N3D_MAT4_N)) return mat;
    f32 tr[N3D_RGB_N] = { 0.0f, 0.0f, 0.0f }, rot[N3D_RGBA_N] = { 0.0f, 0.0f, 0.0f, 1.0f }, sc[N3D_RGB_N] = { 1.0f, 1.0f, 1.0f };
    (void)n3dj_f32_arr(j, nd, STR("translation"), tr, N3D_RGB_N);
    (void)n3dj_f32_arr(j, nd, STR("rotation"), rot, N3D_RGBA_N);
    (void)n3dj_f32_arr(j, nd, STR("scale"), sc, N3D_RGB_N);
    return n3d_m4_trs(tr, rot, sc);
}
static void n3d_gltf_push_children(const N3dJson *j, N3djNodeH arr, N3dNodeFrame *nstk, i32 *sp, i32 depth, N3dMat4 xf) {
    if (n3dj_node_h_is_nil(arr) || depth >= N3D_MAX_NODE_DEPTH) return;
    for (N3djNodeH ch = j->nodes[arr.v].first_child; n3dj_node_h_is_valid(ch) && *sp < N3D_GLTF_NODE_STK; ch = j->nodes[ch.v].next_sib) {
        i32 ci = IDX_NONE;
        if (n3dj_i32(j, ch, &ci) && ci >= 0) nstk[(*sp)++] = (N3dNodeFrame){ ci, depth, xf };
    }
}
static void n3d_parse_gltf_json(Note3dMesh *m, Str json_src, Str glb_bin, const char *path) {
    N3dJson *j = (N3dJson *)os_mem_calloc(1, sizeof(N3dJson));
    N3dNodeFrame *nstk = (N3dNodeFrame *)os_mem_alloc((usize)N3D_GLTF_NODE_STK * sizeof(N3dNodeFrame));
    if (!j || !nstk || !n3dj_parse(j, json_src)) {
        if (j) os_mem_free(j->nodes);
        os_mem_free(j);
        os_mem_free(nstk);
        return;
    }
    N3dGltfBuf bufs[N3D_GLTF_MAX_BUFS];
    mem_zero(bufs, sizeof(bufs));
    N3djNodeH root = n3dj_node_h_make(1);
    i32 buf_cnt = 0;
    N3djNodeH bufs_arr = n3dj_get(j, root, STR("buffers"));
    for (N3djNodeH b = n3dj_node_h_is_valid(bufs_arr) ? j->nodes[bufs_arr.v].first_child : n3dj_node_h_nil();
         n3dj_node_h_is_valid(b) && buf_cnt < N3D_GLTF_MAX_BUFS; b = j->nodes[b.v].next_sib) {
        i32 idx = buf_cnt++;
        N3djNodeH uri_n = n3dj_get(j, b, STR("uri"));
        if (n3dj_node_h_is_nil(uri_n)) {
            if (idx == 0 && glb_bin.data && glb_bin.len > 0) bufs[idx] = (N3dGltfBuf){ glb_bin.data, glb_bin.len, 0 };
            continue;
        }
        Str uri = n3dj_str(j, uri_n);
        u8 *fdata = 0;
        isize flen = 0;
        if (str_starts_with_nocase(uri, STR("data:"))) {
            isize b64_pos = str_find(uri, STR(";base64,"));
            if (b64_pos >= 0) fdata = n3d_decode_b64(str_slice(uri, b64_pos + N3D_BYTE_8, uri.len), &flen);
        } else (void)n3d_read_sibling_file(path, uri, N3D_MAX_INPUT, &fdata, &flen);
        if (fdata && flen > 0) bufs[idx] = (N3dGltfBuf){ fdata, flen, 1 };
        else os_mem_free(fdata);
    }
    N3djNodeH mats_arr = n3dj_get(j, root, STR("materials"));
    for (N3djNodeH mt = n3dj_node_h_is_valid(mats_arr) ? j->nodes[mats_arr.v].first_child : n3dj_node_h_nil();
         n3dj_node_h_is_valid(mt) && m->mat_count < N3D_MAX_MTLS; mt = j->nodes[mt.v].next_sib) {
        f32 col[N3D_RGB_N] = { N3D_CLAY_R, N3D_CLAY_G, N3D_CLAY_B }, metal = N3D_DEF_METAL, rough = N3D_DEF_ROUGH;
        N3djNodeH pbr = n3dj_get(j, mt, STR("pbrMetallicRoughness"));
        if (n3dj_node_h_is_valid(pbr)) {
            col[0] = col[1] = col[2] = 1.0f;
            (void)n3dj_f32_arr(j, pbr, STR("baseColorFactor"), col, N3D_RGB_N);
            (void)n3dj_f32(j, n3dj_get(j, pbr, STR("metallicFactor")), &metal);
            (void)n3dj_f32(j, n3dj_get(j, pbr, STR("roughnessFactor")), &rough);
        }
        N3dMatH mh = n3d_add_mat(m, n3dj_str(j, n3dj_get(j, mt, STR("name"))), col[0], col[1], col[2], metal, rough);
        if (n3d_mat_h_is_valid(mh)) (void)n3dj_f32_arr(j, mt, STR("emissiveFactor"), m->mats[mh.v].ke, N3D_RGB_N);
    }
    N3djNodeH meshes_arr = n3dj_get(j, root, STR("meshes")), accs_arr = n3dj_get(j, root, STR("accessors"));
    N3djNodeH bvs_arr = n3dj_get(j, root, STR("bufferViews")), nodes_arr = n3dj_get(j, root, STR("nodes"));
    N3djNodeH scenes_arr = n3dj_get(j, root, STR("scenes"));
    i32 sp = 0, sc_i = 0;
    if (n3dj_node_h_is_valid(nodes_arr) && n3dj_node_h_is_valid(scenes_arr)) {
        (void)n3dj_i32(j, n3dj_get(j, root, STR("scene")), &sc_i);
        n3d_gltf_push_children(j, n3dj_get(j, n3dj_at(j, scenes_arr, sc_i), STR("nodes")), nstk, &sp, 0, n3d_m4_identity());
    }
    if (sp > 0) {
        i32 visits = 0, anc[N3D_MAX_NODE_DEPTH];
        while (sp > 0 && visits < N3D_MAX_NODE_VISITS) {
            N3dNodeFrame cur = nstk[--sp];
            if (cur.depth < 0 || cur.depth >= N3D_MAX_NODE_DEPTH) continue;
            b32 cyc = 0;
            for (i32 a = 0; a < cur.depth; ++a) if (anc[a] == cur.node_idx) cyc = 1;
            if (cyc) continue;
            anc[cur.depth] = cur.node_idx;
            visits++;
            N3djNodeH nd = n3dj_at(j, nodes_arr, cur.node_idx);
            i32 mi = IDX_NONE;
            if (n3dj_node_h_is_nil(nd)) continue;
            N3dMat4 world = n3d_m4_mul(cur.xf, n3d_gltf_node_local(j, nd));
            if (n3dj_i32(j, n3dj_get(j, nd, STR("mesh")), &mi) && mi >= 0) {
                Str onm = n3dj_str(j, n3dj_get(j, nd, STR("name")));
                if (onm.len <= 0) onm = n3dj_str(j, n3dj_get(j, n3dj_at(j, meshes_arr, mi), STR("name")));
                N3dObjH oi = n3d_add_obj(m, onm);
                n3d_gltf_emit_mesh(m, j, bufs, buf_cnt, meshes_arr, accs_arr, bvs_arr, mi, &world, oi);
            }
            n3d_gltf_push_children(j, n3dj_get(j, nd, STR("children")), nstk, &sp, cur.depth + 1, world);
        }
    } else if (n3dj_node_h_is_valid(meshes_arr)) {
        N3dMat4 id = n3d_m4_identity();
        i32 mi = 0;
        for (N3djNodeH ch = j->nodes[meshes_arr.v].first_child; n3dj_node_h_is_valid(ch); ch = j->nodes[ch.v].next_sib) {
            N3dObjH oi = n3d_add_obj(m, n3dj_str(j, n3dj_get(j, ch, STR("name"))));
            n3d_gltf_emit_mesh(m, j, bufs, buf_cnt, meshes_arr, accs_arr, bvs_arr, mi++, &id, oi);
        }
    }
    for (i32 i = 0; i < buf_cnt; ++i) if (bufs[i].owned) os_mem_free((void *)bufs[i].data);
    os_mem_free(j->nodes);
    os_mem_free(j);
    os_mem_free(nstk);
}
static void n3d_parse_glb(Note3dMesh *m, Str src, const char *path) {
    cstr_copy_cstr(m->fmt_label, N3D_FMT_LABEL_CAP, "GLB");
    if (src.len < N3D_GLB_HDR_BYTES || n3d_rd_u32(src.data, 0) != (u32)N3D_GLB_MAGIC ||
        n3d_rd_u32(src.data + N3D_BYTE_4, 0) != (u32)N3D_GLB_VERSION) return;
    Str json_chunk = STR_EMPTY, bin_chunk = STR_EMPTY;
    isize off = N3D_GLB_HDR_BYTES;
    while (off + N3D_GLB_CHUNK_HDR <= src.len) {
        u32 clen = n3d_rd_u32(src.data + off, 0), ctype = n3d_rd_u32(src.data + off + N3D_BYTE_4, 0);
        off += N3D_GLB_CHUNK_HDR;
        if (off + (isize)clen > src.len) break;
        if (ctype == (u32)N3D_GLB_CHUNK_JSON && json_chunk.len == 0) json_chunk = str_make(src.data + off, (isize)clen);
        else if (ctype == (u32)N3D_GLB_CHUNK_BIN && bin_chunk.len == 0) bin_chunk = str_make(src.data + off, (isize)clen);
        off += (isize)clen;
    }
    if (json_chunk.len > 0) n3d_parse_gltf_json(m, json_chunk, bin_chunk, path);
}

static Note3dMesh *note_3d_parse(Str src, const char *path) {
    Note3dMesh *m = (Note3dMesh *)os_mem_calloc(1, sizeof(Note3dMesh));
    if (!m) return 0;
    m->mats[0] = (Note3dMat){ .kd = { N3D_CLAY_R, N3D_CLAY_G, N3D_CLAY_B }, .metallic = N3D_DEF_METAL, .roughness = N3D_DEF_ROUGH };
    isize use_len = src.len;
    if (use_len > N3D_MAX_INPUT) {
        use_len = N3D_MAX_INPUT;
        m->was_capped = 1;
    }
    Str data = str_make(src.data, use_len), pstr = path ? str_from_cstr(path) : STR_EMPTY;
    if (str_ends_with_nocase(pstr, STR(".glb")) ||
        (data.len >= N3D_GLB_HDR_BYTES && n3d_rd_u32(data.data, 0) == (u32)N3D_GLB_MAGIC)) n3d_parse_glb(m, data, path);
    else if (str_ends_with_nocase(pstr, STR(".gltf"))) {
        cstr_copy_cstr(m->fmt_label, N3D_FMT_LABEL_CAP, "glTF");
        n3d_parse_gltf_json(m, data, STR_EMPTY, path);
    } else if (str_ends_with_nocase(pstr, STR(".stl"))) n3d_parse_stl(m, data);
    else if (str_ends_with_nocase(pstr, STR(".ply")) || (data.len >= N3D_BYTE_4 && str_starts_with(data, STR("ply")))) n3d_parse_ply(m, data);
    else n3d_parse_obj(m, data, path);
    n3d_finalize_mesh(m);
    return m;
}

#include "app/note_3d_pick.h"
