#pragma once

/*
 * app/note_3d_render.h — Pure-C11 Multithreaded Binned Software 3D Rasterizer.
 *
 * Inspired by LoGH's horizontal-strip worker pool: persistent 3-worker thread pool
 * (lazily initialized, 0% idle CPU via os_cond_wait), near-plane clipping, horizontal
 * strip binning (zero lock contention), 7 shading modes (Lit Smooth, Flat, Clay, Normals,
 * Cel + Ink with parallel outline pass, Wireframe, Wire + Solid), Z-tested perspective
 * ground grid, and 3D orientation axis gizmo.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_3d_parse.h"

enum {
    N3D_WORKER_COUNT   = 3,          N3D_STRIP_H        = 32,         N3D_MAX_BINS       = 32,
    N3D_INIT_TRI_CAP   = 2048,       N3D_INIT_BIN_CAP   = 4096,       N3D_MAX_CLIP_VERTS = 4,
    N3D_MAX_RENDER_W   = 1280,       N3D_MAX_RENDER_H   = 960,        N3D_JOB_RASTER     = 0,
    N3D_JOB_OUTLINE    = 1,          N3D_GRID_HALF_N    = 8,          N3D_GIZMO_RAD      = 24,
    N3D_GIZMO_PAD      = 36,         N3D_GIZMO_MIN_DIM  = 110,        N3D_GIZMO_FONT_PX  = 10,
    N3D_GIZMO_LBL_OFF  = 6,          N3D_NORM_PACK_BIAS = 128,        N3D_INK_DOT_THRESH = 11200,
    N3D_SPEC_EXP_MIN   = 4,          N3D_SPEC_EXP_MAX   = 128,        N3D_STRIP_ALIGN    = 3,
    N3D_NBR_COUNT      = 4,
    N3D_BG_TOP_DARK    = 0x22262Fu,  N3D_BG_BOT_DARK    = 0x15171Du,
    N3D_BG_TOP_LIGHT   = 0xECEFF4u,  N3D_BG_BOT_LIGHT   = 0xD4DAE5u,
    N3D_WIRE_DARK      = 0x7AB8FFu,  N3D_WIRE_LIGHT     = 0x285694u,
    N3D_WIRESOL_DARK   = 0x1A202Cu,  N3D_WIRESOL_LIGHT  = 0x2C3546u,
    N3D_INK_DARK       = 0x0E1118u,  N3D_INK_LIGHT      = 0x181E29u,
    N3D_AXIS_X_COL     = 0xE05552u,  N3D_AXIS_Y_COL     = 0x4EC26Bu,  N3D_AXIS_Z_COL     = 0x4A96E8u,
    N3D_GRID_DARK_COL  = 0x464E60u,  N3D_GRID_LIGHT_COL = 0x99A3B5u,
    N3D_SEL_DARK_COL   = 0xFFAD3Bu,  N3D_SEL_LIGHT_COL  = 0xE07400u,
};

static const f32 N3D_DEF_YAW = 0.62f, N3D_DEF_PITCH = 0.36f, N3D_DEF_DIST = 2.85f;
static const f32 N3D_PITCH_LIMIT = 1.48f, N3D_DIST_MIN = 0.15f, N3D_DIST_MAX = 12.0f;
static const f32 N3D_PAN_LIMIT = 2.5f;
static const f32 N3D_SEL_TINT_R = 1.00f, N3D_SEL_TINT_G = 0.78f, N3D_SEL_TINT_B = 0.38f, N3D_SEL_TINT_K = 0.22f;
static const f32 N3D_SEL_EMIS_R = 0.11f, N3D_SEL_EMIS_G = 0.07f, N3D_SEL_EMIS_B = 0.02f;
static const f32 N3D_SEL_WIRE_A = 0.74f, N3D_SEL_BRACKET_A = 0.95f, N3D_SEL_BRACKET_OCC_A = 0.36f;
static const f32 N3D_SEL_PAD_MIN = 0.012f, N3D_SEL_PAD_FRAC = 0.03f;
static const f32 N3D_SEL_LEG_MIN = 0.035f, N3D_SEL_LEG_FRAC = 0.24f, N3D_SEL_LEG_MAX_FRAC = 0.45f;
static const f32 N3D_KEY_LX = 0.495f, N3D_KEY_LY = 0.715f, N3D_KEY_LZ = 0.493f;
static const f32 N3D_HALF_LX = 0.2864912f, N3D_HALF_LY = 0.4138206f, N3D_HALF_LZ = 0.8641037f;
static const f32 N3D_KEY_TR = 1.00f, N3D_KEY_TG = 0.97f, N3D_KEY_TB = 0.92f;
static const f32 N3D_FILL_LX = -0.650f, N3D_FILL_LY = 0.180f, N3D_FILL_LZ = 0.738f;
static const f32 N3D_FILL_TR = 0.74f, N3D_FILL_TG = 0.86f, N3D_FILL_TB = 1.00f;
static const f32 N3D_HEMI_LO = 0.18f, N3D_HEMI_HI = 0.32f, N3D_KEY_WEIGHT = 0.76f;
static const f32 N3D_FILL_WEIGHT = 0.28f, N3D_RIM_WEIGHT = 0.16f, N3D_METAL_DIFF_CUT = 0.55f;
static const f32 N3D_SPEC_BASE = 0.16f, N3D_SPEC_METAL_ADD = 0.68f, N3D_SPEC_POW_SCALE = 96.0f;
static const f32 N3D_CEL_HI_CUT = 0.54f, N3D_CEL_MID_CUT = 0.14f, N3D_CEL_HI_K = 1.04f;
static const f32 N3D_CEL_MID_K = 0.76f, N3D_CEL_LO_K = 0.48f, N3D_CEL_SHAD_R = 0.88f;
static const f32 N3D_CEL_SHAD_G = 0.94f, N3D_CEL_SHAD_B = 1.12f, N3D_CEL_RIM_CUT = 0.62f;
static const f32 N3D_CEL_RIM_ADD = 0.16f, N3D_CEL_SPEC_CUT = 0.88f, N3D_CEL_SPEC_ADD = 0.42f;
static const f32 N3D_INK_DEPTH_RATIO = 0.055f, N3D_INK_CREASE_A = 0.62f, N3D_WIRE_BIAS = 0.0045f;
static const f32 N3D_WIRE_NEAR_A = 0.92f, N3D_WIRE_FAR_A = 0.34f, N3D_WIRESOL_ALPHA = 0.34f;
static const f32 N3D_GRID_STEP = 0.25f, N3D_GRID_ALPHA_BASE = 0.42f, N3D_GRID_AXIS_ALPHA = 0.72f;
static const f32 N3D_GRID_Z_BIAS = 0.0005f, N3D_FLAT_NORM_DOT = 0.999f, N3D_NORM_PACK_SCALE = 127.0f;
static const f32 N3D_CAM_SIDE_YAW = 1.5707963f, N3D_CAM_TOP_PITCH = 1.46f, N3D_SPIN_SPEED = 0.35f;
static const f32 N3D_CLAY_ROUGH = 0.85f, N3D_DEF_GRID_Y = -0.5f;

typedef u8 Note3dCamPreset;
enum { N3D_CAM_ISO = 0, N3D_CAM_FRONT = 1, N3D_CAM_SIDE = 2, N3D_CAM_TOP = 3, N3D_CAM_COUNT = 4 };

static const char *const kN3dShadeNames[N3D_SHADE_COUNT] = {
    "Lit (Smooth)", "Flat", "Clay", "Normals", "Cel + Ink", "Wireframe", "Wire + Solid",
};
static const char *const kN3dCamNames[N3D_CAM_COUNT] = { "Iso", "Front", "Side", "Top" };

static inline void note_3d_cam_preset_apply(Note3dCamPreset preset, f32 *yaw, f32 *pitch,
                                            f32 *dist, f32 *pan_x, f32 *pan_y) {
    if (dist) *dist = N3D_DEF_DIST;
    if (pan_x) *pan_x = 0.0f;
    if (pan_y) *pan_y = 0.0f;
    if (preset == N3D_CAM_FRONT) {
        if (yaw) *yaw = 0.0f;
        if (pitch) *pitch = 0.0f;
    } else if (preset == N3D_CAM_SIDE) {
        if (yaw) *yaw = N3D_CAM_SIDE_YAW;
        if (pitch) *pitch = 0.0f;
    } else if (preset == N3D_CAM_TOP) {
        if (yaw) *yaw = 0.0f;
        if (pitch) *pitch = N3D_CAM_TOP_PITCH;
    } else {
        if (yaw) *yaw = N3D_DEF_YAW;
        if (pitch) *pitch = N3D_DEF_PITCH;
    }
}

/* ---- Projected Triangle & Persistent 3-Worker Pool ---- */

typedef struct { N3dVec3 vpos, vnorm; f32 r, g, b; } N3dXformVert;

typedef struct {
    i32 x0, x1, y0, y1, spec_exp;
    f32 de0_dx, de0_dy, de1_dx, de1_dy, de2_dx, de2_dy, e0_row, e1_row, e2_row;
    f32 diz_dx, diz_dy, iz_row;
    f32 dnx_dx, dnx_dy, nx_row, dny_dx, dny_dy, ny_row, dnz_dx, dnz_dy, nz_row;
    f32 kd[N3D_RGB_N], ke[N3D_RGB_N], metallic;
    u32 flat_col, flat_norm_pk;
    u8  is_flat, pad0[N3D_BYTE_3];
} N3dProjTri;

typedef struct N3dPool N3dPool;
typedef struct { N3dPool *pool; i32 id; } N3dWorkerArg;

struct N3dPool {
    OS_Mutex          lock;
    OS_Cond           work_cv, done_cv;
    OS_Thread         threads[N3D_WORKER_COUNT];
    N3dWorkerArg      args[N3D_WORKER_COUNT];
    b32               started, threads_ok, shutdown, dark_theme, binned;
    u32               job_gen;
    i32               job_kind, active_workers, next_chunk, chunk_count, chunk_grain;
    i32               x_min, x_max, y_min, y_max, tri_count, tri_cap, bin_cap, vcache_cap;
    i32               vp_x, vp_y, vp_w, vp_h;
    SwCanvas         *dst;
    f32              *zbuf;
    u32              *norm_buf;
    u8               *fg_buf;
    usize             aux_cap;
    Note3dShadingMode mode;
    N3dProjTri       *tris;
    i32              *bin_idx;
    i32               bin_off[N3D_MAX_BINS + 1];
    N3dXformVert     *vcache;
};

static N3dPool g_n3d_pool = {0};
static i32     g_n3d_pool_refs = 0;

/* ---- Pixel Shading & Packing ---- */

static inline u32 n3d_pack_xrgb_f32(f32 r, f32 g, f32 b) {
    return ARGB_ALPHA_MASK | ((u32)n3d_f32_to_u8(r) << N3D_SHIFT_16) |
           ((u32)n3d_f32_to_u8(g) << N3D_SHIFT_8) | (u32)n3d_f32_to_u8(b);
}

static inline u32 n3d_pack_unit_norm(f32 nx, f32 ny, f32 nz) {
    u32 px = (u32)i32_clamp(0, (i32)(nx * N3D_NORM_PACK_SCALE) + N3D_NORM_PACK_BIAS, RGBA_MAX);
    u32 py = (u32)i32_clamp(0, (i32)(ny * N3D_NORM_PACK_SCALE) + N3D_NORM_PACK_BIAS, RGBA_MAX);
    u32 pz = (u32)i32_clamp(0, (i32)(nz * N3D_NORM_PACK_SCALE) + N3D_NORM_PACK_BIAS, RGBA_MAX);
    return (px << N3D_SHIFT_16) | (py << N3D_SHIFT_8) | pz;
}

static inline u32 n3d_blend_rgb_u32(u32 dst, u32 src, f32 a) {
    u32 ia = (u32)i32_clamp(0, (i32)(a * VIS_RGBA_MAX_F + VIS_ROUND_HALF), RGBA_MAX);
    return blend_xrgb(dst, (src >> N3D_SHIFT_16) & (u32)BYTE_MASK,
                      (src >> N3D_SHIFT_8) & (u32)BYTE_MASK, src & (u32)BYTE_MASK, ia);
}

static inline u32 n3d_shade_unit(Note3dShadingMode mode, f32 nx, f32 ny, f32 nz,
                                 const f32 kd[N3D_RGB_N], const f32 ke[N3D_RGB_N],
                                 f32 metallic, i32 spec_exp) {
    if (mode == N3D_SHADE_NORMALS) {
        return n3d_pack_xrgb_f32(nx * VIS_ROUND_HALF + VIS_ROUND_HALF,
                                 ny * VIS_ROUND_HALF + VIS_ROUND_HALF,
                                 nz * VIS_ROUND_HALF + VIS_ROUND_HALF);
    }
    f32 d1 = nx * N3D_KEY_LX + ny * N3D_KEY_LY + nz * N3D_KEY_LZ;
    f32 d2 = f32_max(0.0f, nx * N3D_FILL_LX + ny * N3D_FILL_LY + nz * N3D_FILL_LZ);
    f32 ndotv = f32_clamp(0.0f, nz, 1.0f);
    f32 ndoth = f32_clamp(0.0f, nx * N3D_HALF_LX + ny * N3D_HALF_LY + nz * N3D_HALF_LZ, 1.0f);

    if (mode == N3D_SHADE_CEL) {
        f32 k = (d1 > N3D_CEL_HI_CUT) ? N3D_CEL_HI_K : ((d1 > N3D_CEL_MID_CUT) ? N3D_CEL_MID_K : N3D_CEL_LO_K);
        f32 cr = kd[0] * ((d1 > N3D_CEL_MID_CUT) ? k : (k * N3D_CEL_SHAD_R)) + ke[0];
        f32 cg = kd[1] * ((d1 > N3D_CEL_MID_CUT) ? k : (k * N3D_CEL_SHAD_G)) + ke[1];
        f32 cb = kd[2] * ((d1 > N3D_CEL_MID_CUT) ? k : (k * N3D_CEL_SHAD_B)) + ke[2];
        if ((1.0f - ndotv) > N3D_CEL_RIM_CUT && d1 > -N3D_CEL_MID_CUT) {
            cr += N3D_CEL_RIM_ADD;
            cg += N3D_CEL_RIM_ADD;
            cb += N3D_CEL_RIM_ADD;
        }
        if (ndoth > N3D_CEL_SPEC_CUT && metallic > N3D_HEMI_LO) {
            cr += N3D_CEL_SPEC_ADD;
            cg += N3D_CEL_SPEC_ADD;
            cb += N3D_CEL_SPEC_ADD;
        }
        return n3d_pack_xrgb_f32(cr, cg, cb);
    }

    f32 l1 = f32_max(0.0f, d1);
    f32 hemi = N3D_HEMI_LO + (N3D_HEMI_HI - N3D_HEMI_LO) * (ny * VIS_ROUND_HALF + VIS_ROUND_HALF);
    f32 rim = (1.0f - ndotv) * (1.0f - ndotv) * N3D_RIM_WEIGHT;
    f32 diff_k = 1.0f - metallic * N3D_METAL_DIFF_CUT;
    f32 sp_f = (ndoth > 0.0f) ? vis_f32_pow_int(ndoth, spec_exp) : 0.0f;
    f32 sp_str = sp_f * (N3D_SPEC_BASE + metallic * N3D_SPEC_METAL_ADD);
    f32 cr = kd[0] * diff_k * (hemi + N3D_KEY_WEIGHT * l1 * N3D_KEY_TR + N3D_FILL_WEIGHT * d2 * N3D_FILL_TR) +
             sp_str * (1.0f - metallic + metallic * kd[0]) + rim * N3D_FILL_TR + ke[0];
    f32 cg = kd[1] * diff_k * (hemi + N3D_KEY_WEIGHT * l1 * N3D_KEY_TG + N3D_FILL_WEIGHT * d2 * N3D_FILL_TG) +
             sp_str * (1.0f - metallic + metallic * kd[1]) + rim * N3D_FILL_TG + ke[1];
    f32 cb = kd[2] * diff_k * (hemi + N3D_KEY_WEIGHT * l1 * N3D_KEY_TB + N3D_FILL_WEIGHT * d2 * N3D_FILL_TB) +
             sp_str * (1.0f - metallic + metallic * kd[2]) + rim * N3D_FILL_TB + ke[2];
    return n3d_pack_xrgb_f32(cr, cg, cb);
}

/* ---- Strip Rasterizer & Parallel Cel Ink Outline Pass ---- */

static void n3d_raster_strip(const N3dPool *p, i32 sy0, i32 sy1, i32 chunk) {
    SwCanvas *dst = p->dst;
    f32 *zbuf = p->zbuf;
    u32 *norm_buf = p->norm_buf;
    u8 *fg_buf = p->fg_buf;
    i32 w = p->vp_w, ox = p->vp_x, oy = p->vp_y, stride = dst->w;
    Note3dShadingMode mode = p->mode;
    b32 store_cel = (mode == N3D_SHADE_CEL && norm_buf && fg_buf && ((usize)p->vp_w * (usize)p->vp_h) <= p->aux_cap) ? 1 : 0;
    i32 b_start = (chunk >= 0) ? p->bin_off[chunk] : 0;
    i32 b_end = (chunk >= 0) ? p->bin_off[chunk + 1] : p->tri_count;
    const N3dProjTri *tris = p->tris;

    for (i32 bi = b_start; bi < b_end; ++bi) {
        const N3dProjTri *t = &tris[(chunk >= 0) ? p->bin_idx[bi] : bi];
        if (t->y1 < sy0 || t->y0 > sy1) continue;
        i32 py0 = i32_max(t->y0, sy0), py1 = i32_min(t->y1, sy1);
        f32 dy_skip = (f32)(py0 - t->y0);
        f32 e0_r = t->e0_row + t->de0_dy * dy_skip, e1_r = t->e1_row + t->de1_dy * dy_skip;
        f32 e2_r = t->e2_row + t->de2_dy * dy_skip, iz_r = t->iz_row + t->diz_dy * dy_skip;
        f32 nx_r = t->nx_row + t->dnx_dy * dy_skip, ny_r = t->ny_row + t->dny_dy * dy_skip;
        f32 nz_r = t->nz_row + t->dnz_dy * dy_skip;

        for (i32 py = py0; py <= py1; ++py) {
            usize ro = (usize)py * (usize)w;
            f32 *zr = zbuf + ro;
            u32 *pr = dst->pixels + (usize)(oy + py) * (usize)stride + (usize)ox;
            u32 *nr = store_cel ? (norm_buf + ro) : 0;
            u8 *fr = store_cel ? (fg_buf + ro) : 0;
            f32 e0 = e0_r, e1 = e1_r, e2 = e2_r, iz = iz_r, nx = nx_r, ny = ny_r, nz = nz_r;
            for (i32 px = t->x0; px <= t->x1; ++px) {
                if (e0 <= 0.0f && e1 <= 0.0f && e2 <= 0.0f && iz > zr[px]) {
                    zr[px] = iz;
                    if (t->is_flat) {
                        pr[px] = t->flat_col;
                        if (store_cel) {
                            nr[px] = t->flat_norm_pk;
                            fr[px] = 1u;
                        }
                    } else {
                        f32 l2 = nx * nx + ny * ny + nz * nz;
                        f32 inv_l = (l2 > VIS_EPS * VIS_EPS) ? (1.0f / draw_f32_sqrt(l2)) : 0.0f;
                        f32 ux = nx * inv_l, uy = ny * inv_l, uz = nz * inv_l;
                        pr[px] = n3d_shade_unit(mode, ux, uy, uz, t->kd, t->ke, t->metallic, t->spec_exp);
                        if (store_cel) {
                            nr[px] = n3d_pack_unit_norm(ux, uy, uz);
                            fr[px] = 1u;
                        }
                    }
                }
                e0 += t->de0_dx;
                e1 += t->de1_dx;
                e2 += t->de2_dx;
                iz += t->diz_dx;
                if (!t->is_flat) {
                    nx += t->dnx_dx;
                    ny += t->dny_dx;
                    nz += t->dnz_dx;
                }
            }
            e0_r += t->de0_dy;
            e1_r += t->de1_dy;
            e2_r += t->de2_dy;
            iz_r += t->diz_dy;
            if (!t->is_flat) {
                nx_r += t->dnx_dy;
                ny_r += t->dny_dy;
                nz_r += t->dnz_dy;
            }
        }
    }
}

static void n3d_outline_strip(const N3dPool *p, i32 sy0, i32 sy1) {
    SwCanvas *dst = p->dst;
    const f32 *zbuf = p->zbuf;
    const u32 *norm_buf = p->norm_buf;
    const u8 *fg_buf = p->fg_buf;
    if (!dst || !zbuf || !norm_buf || !fg_buf) return;
    i32 w = p->vp_w, h = p->vp_h, ox = p->vp_x, oy = p->vp_y, stride = dst->w;
    sy0 = i32_max(1, sy0);
    sy1 = i32_min(h - 2, sy1);
    i32 x_start = i32_max(1, p->x_min), x_end = i32_min(w - 2, p->x_max);
    if (sy0 > sy1 || x_start > x_end) return;
    u32 ink = ARGB_ALPHA_MASK | (u32)(p->dark_theme ? N3D_INK_DARK : N3D_INK_LIGHT);

    for (i32 y = sy0; y <= sy1; ++y) {
        usize row = (usize)y * (usize)w;
        u32 *prow = dst->pixels + (usize)(oy + y) * (usize)stride + (usize)ox;
        for (i32 x = x_start; x <= x_end; ++x) {
            usize idx = row + (usize)x;
            if (!fg_buf[idx]) continue;
            f32 iz = zbuf[idx], iz_th = iz * N3D_INK_DEPTH_RATIO;
            u32 np = norm_buf[idx];
            i32 nx = (i32)((np >> N3D_SHIFT_16) & (u32)BYTE_MASK) - N3D_NORM_PACK_BIAS;
            i32 ny = (i32)((np >> N3D_SHIFT_8) & (u32)BYTE_MASK) - N3D_NORM_PACK_BIAS;
            i32 nz = (i32)(np & (u32)BYTE_MASK) - N3D_NORM_PACK_BIAS;
            b32 hard_edge = 0, crease_edge = 0;
            usize nbrs[N3D_NBR_COUNT] = { idx - 1u, idx + 1u, idx - (usize)w, idx + (usize)w };
            for (i32 k = 0; k < N3D_NBR_COUNT; ++k) {
                usize ni = nbrs[k];
                if (!fg_buf[ni] || f32_abs(iz - zbuf[ni]) > iz_th) {
                    hard_edge = 1;
                    break;
                }
                u32 nnp = norm_buf[ni];
                i32 nnx = (i32)((nnp >> N3D_SHIFT_16) & (u32)BYTE_MASK) - N3D_NORM_PACK_BIAS;
                i32 nny = (i32)((nnp >> N3D_SHIFT_8) & (u32)BYTE_MASK) - N3D_NORM_PACK_BIAS;
                i32 nnz = (i32)(nnp & (u32)BYTE_MASK) - N3D_NORM_PACK_BIAS;
                if (nx * nnx + ny * nny + nz * nnz < N3D_INK_DOT_THRESH) crease_edge = 1;
            }
            if (hard_edge) prow[x] = ink;
            else if (crease_edge) prow[x] = n3d_blend_rgb_u32(prow[x], ink, N3D_INK_CREASE_A);
        }
    }
}

/* ---- Worker Thread Pool Lifecycle & Binned Strip Dispatch ---- */

static void n3d_run_job(N3dPool *p) {
    i32 kind = p->job_kind, grain = p->chunk_grain;
    i32 base_y = (kind == N3D_JOB_RASTER) ? (p->y_min & ~N3D_STRIP_ALIGN) : p->y_min;
    for (;;) {
        i32 chunk = __atomic_fetch_add(&p->next_chunk, 1, __ATOMIC_RELAXED);
        if (chunk >= p->chunk_count) break;
        i32 sy0 = i32_max(p->y_min, base_y + chunk * grain);
        i32 sy1 = i32_min(p->y_max, base_y + (chunk + 1) * grain - 1);
        if (sy0 > sy1) continue;
        if (kind == N3D_JOB_RASTER) n3d_raster_strip(p, sy0, sy1, p->binned ? chunk : IDX_NONE);
        else n3d_outline_strip(p, sy0, sy1);
    }
}

static void n3d_worker_main(void *arg) {
    N3dPool *p = ((N3dWorkerArg *)arg)->pool;
    u32 seen_gen = 0;
    for (;;) {
        os_mutex_lock(p->lock);
        while (!p->shutdown && p->job_gen == seen_gen) os_cond_wait(p->work_cv, p->lock);
        if (p->shutdown) {
            os_mutex_unlock(p->lock);
            return;
        }
        seen_gen = p->job_gen;
        os_mutex_unlock(p->lock);
        n3d_run_job(p);
        os_mutex_lock(p->lock);
        if (--p->active_workers == 0) os_cond_signal(p->done_cv);
        os_mutex_unlock(p->lock);
    }
}

static void n3d_pool_stop_threads(N3dPool *p) {
    if (!p->lock.h) return;
    os_mutex_lock(p->lock);
    p->shutdown = 1;
    os_cond_broadcast(p->work_cv);
    os_mutex_unlock(p->lock);
    for (i32 i = 0; i < N3D_WORKER_COUNT; ++i) {
        if (p->threads[i].h) os_thread_join(p->threads[i]);
        p->threads[i].h = 0;
    }
    os_cond_destroy(p->done_cv);
    os_cond_destroy(p->work_cv);
    os_mutex_destroy(p->lock);
    p->lock.h = 0;
    p->work_cv.h = 0;
    p->done_cv.h = 0;
    p->threads_ok = 0;
    p->shutdown = 0;
}

static b32 n3d_pool_ensure(void) {
    N3dPool *p = &g_n3d_pool;
    if (p->started) return 1;
    p->tris = (N3dProjTri *)os_mem_alloc((usize)N3D_INIT_TRI_CAP * sizeof(N3dProjTri));
    if (!p->tris) return 0;
    p->tri_cap = N3D_INIT_TRI_CAP;
    p->started = 1;
    p->lock = os_mutex_create();
    p->work_cv = os_cond_create();
    p->done_cv = os_cond_create();
    if (p->lock.h && p->work_cv.h && p->done_cv.h) {
        b32 all_ok = 1;
        for (i32 i = 0; i < N3D_WORKER_COUNT; ++i) {
            p->args[i] = (N3dWorkerArg){ p, i };
            p->threads[i] = os_thread_spawn(n3d_worker_main, &p->args[i]);
            if (!p->threads[i].h) all_ok = 0;
        }
        if (all_ok) p->threads_ok = 1;
        else n3d_pool_stop_threads(p);
    }
    return 1;
}

static void note_3d_pool_shutdown(void) {
    N3dPool *p = &g_n3d_pool;
    if (p->threads_ok) n3d_pool_stop_threads(p);
    os_mem_free(p->tris);
    os_mem_free(p->bin_idx);
    os_mem_free(p->vcache);
    os_mem_free(p->norm_buf);
    os_mem_free(p->fg_buf);
    mem_zero(p, sizeof(*p));
}

static void note_3d_pool_acquire(void) { g_n3d_pool_refs++; }

static void note_3d_pool_release(void) {
    if (g_n3d_pool_refs > 0) g_n3d_pool_refs--;
    if (g_n3d_pool_refs == 0 && g_n3d_pool.started) note_3d_pool_shutdown();
}

static void n3d_bin_tris(N3dPool *p, i32 base_y, i32 grain, i32 chunks) {
    p->binned = 0;
    if (chunks <= 1 || chunks > N3D_MAX_BINS || p->tri_count <= 0) return;
    i32 cnt[N3D_MAX_BINS], cur[N3D_MAX_BINS], total = 0, acc = 0;
    mem_zero(cnt, (usize)chunks * sizeof(i32));
    for (i32 ti = 0; ti < p->tri_count; ++ti) {
        i32 b0 = i32_clamp(0, (p->tris[ti].y0 - base_y) / grain, chunks - 1);
        i32 b1 = i32_clamp(0, (p->tris[ti].y1 - base_y) / grain, chunks - 1);
        for (i32 b = b0; b <= b1; ++b) {
            cnt[b]++;
            total++;
        }
    }
    if (total > p->bin_cap) {
        i32 nc = (p->bin_cap > 0) ? p->bin_cap : N3D_INIT_BIN_CAP;
        while (nc < total) nc *= 2;
        i32 *nb = (i32 *)os_mem_alloc((usize)nc * sizeof(i32));
        if (!nb) return;
        os_mem_free(p->bin_idx);
        p->bin_idx = nb;
        p->bin_cap = nc;
    }
    for (i32 b = 0; b < chunks; ++b) {
        p->bin_off[b] = acc;
        cur[b] = acc;
        acc += cnt[b];
    }
    p->bin_off[chunks] = acc;
    for (i32 ti = 0; ti < p->tri_count; ++ti) {
        i32 b0 = i32_clamp(0, (p->tris[ti].y0 - base_y) / grain, chunks - 1);
        i32 b1 = i32_clamp(0, (p->tris[ti].y1 - base_y) / grain, chunks - 1);
        for (i32 b = b0; b <= b1; ++b) p->bin_idx[cur[b]++] = ti;
    }
    p->binned = 1;
}

static void n3d_pool_dispatch(N3dPool *p, i32 job_kind, i32 x0, i32 x1, i32 y0, i32 y1) {
    if (y0 > y1 || x0 > x1) return;
    i32 grain = N3D_STRIP_H, base_y = (job_kind == N3D_JOB_RASTER) ? (y0 & ~N3D_STRIP_ALIGN) : y0;
    i32 span_h = y1 - base_y + 1;
    if (span_h > grain * N3D_MAX_BINS) {
        grain = ((span_h + N3D_MAX_BINS - 1) / N3D_MAX_BINS + N3D_STRIP_ALIGN) & ~N3D_STRIP_ALIGN;
    }
    i32 chunks = (y1 - base_y + grain) / grain;
    p->x_min = x0;
    p->x_max = x1;
    p->y_min = y0;
    p->y_max = y1;
    if (!p->threads_ok || chunks <= 1) {
        p->binned = 0;
        if (job_kind == N3D_JOB_RASTER) n3d_raster_strip(p, y0, y1, IDX_NONE);
        else n3d_outline_strip(p, y0, y1);
        return;
    }
    if (job_kind == N3D_JOB_RASTER) n3d_bin_tris(p, base_y, grain, chunks);
    os_mutex_lock(p->lock);
    p->job_kind = job_kind;
    p->chunk_grain = grain;
    p->chunk_count = chunks;
    p->next_chunk = 0;
    p->active_workers = N3D_WORKER_COUNT;
    p->job_gen++;
    os_cond_broadcast(p->work_cv);
    os_mutex_unlock(p->lock);
    n3d_run_job(p);
    os_mutex_lock(p->lock);
    while (p->active_workers > 0) os_cond_wait(p->done_cv, p->lock);
    os_mutex_unlock(p->lock);
}

/* ---- View Transform, Z-Tested Lines, Ground Grid & Axis Gizmo ---- */

typedef struct {
    SwCanvas *dst;
    i32       ox, oy, w, h;
} N3dTarget;

static void n3d_draw_bg_gradient(const N3dTarget *tg, b32 dark_theme) {
    Color top = rgb_hex(dark_theme ? N3D_BG_TOP_DARK : N3D_BG_TOP_LIGHT);
    Color bot = rgb_hex(dark_theme ? N3D_BG_BOT_DARK : N3D_BG_BOT_LIGHT);
    f32 inv_h = (tg->h > 1) ? (1.0f / (f32)(tg->h - 1)) : 0.0f;
    for (i32 y = 0; y < tg->h; ++y) {
        f32 t = (f32)y * inv_h;
        u8 r = (u8)((f32)top.r + ((f32)bot.r - (f32)top.r) * t + VIS_ROUND_HALF);
        u8 g = (u8)((f32)top.g + ((f32)bot.g - (f32)top.g) * t + VIS_ROUND_HALF);
        u8 b = (u8)((f32)top.b + ((f32)bot.b - (f32)top.b) * t + VIS_ROUND_HALF);
        u32 *row = tg->dst->pixels + (usize)(tg->oy + y) * (usize)tg->dst->w + (usize)tg->ox;
        fill_u32_span(row, (usize)tg->w, color_pack_xrgb(rgba(r, g, b, RGBA_MAX)));
    }
}

static b32 n3d_clip_line_2d(f32 *x0, f32 *y0, f32 *iz0, f32 *x1, f32 *y1, f32 *iz1, f32 max_x, f32 max_y) {
    f32 dx = *x1 - *x0, dy = *y1 - *y0, dz = *iz1 - *iz0, t0 = 0.0f, t1 = 1.0f;
    f32 pv[N3D_RGBA_N] = { -dx, dx, -dy, dy }, qv[N3D_RGBA_N] = { *x0, max_x - *x0, *y0, max_y - *y0 };
    for (i32 i = 0; i < N3D_RGBA_N; ++i) {
        if (f32_abs(pv[i]) < VIS_EPS) {
            if (qv[i] < 0.0f) return 0;
        } else {
            f32 t = qv[i] / pv[i];
            if (pv[i] < 0.0f) {
                if (t > t1) return 0;
                if (t > t0) t0 = t;
            } else {
                if (t < t0) return 0;
                if (t < t1) t1 = t;
            }
        }
    }
    f32 nx0 = *x0 + t0 * dx, ny0 = *y0 + t0 * dy, nz0 = *iz0 + t0 * dz;
    *x1 = *x0 + t1 * dx;
    *y1 = *y0 + t1 * dy;
    *iz1 = *iz0 + t1 * dz;
    *x0 = nx0;
    *y0 = ny0;
    *iz0 = nz0;
    return 1;
}

static void n3d_draw_line_z(const N3dTarget *tg, const f32 *zbuf,
                            f32 x0, f32 y0, f32 iz0, f32 x1, f32 y1, f32 iz1,
                            u32 rgb, f32 alpha, f32 bias, b32 test_z) {
    if (!n3d_clip_line_2d(&x0, &y0, &iz0, &x1, &y1, &iz1, (f32)(tg->w - 1), (f32)(tg->h - 1))) return;
    i32 steps = i32_max(i32_abs((i32)x1 - (i32)x0), i32_abs((i32)y1 - (i32)y0));
    if (steps <= 0) return;
    f32 inv_s = 1.0f / (f32)steps, sx = (x1 - x0) * inv_s, sy = (y1 - y0) * inv_s, sz = (iz1 - iz0) * inv_s;
    f32 fx = x0 + VIS_ROUND_HALF, fy = y0 + VIS_ROUND_HALF, fiz = iz0;
    i32 stride = tg->dst->w;
    for (i32 i = 0; i <= steps; ++i) {
        i32 px = (i32)fx, py = (i32)fy;
        if (px >= 0 && px < tg->w && py >= 0 && py < tg->h) {
            usize zidx = (usize)py * (usize)tg->w + (usize)px;
            if (!test_z || (fiz + bias) >= zbuf[zidx]) {
                usize pidx = (usize)(tg->oy + py) * (usize)stride + (usize)(tg->ox + px);
                tg->dst->pixels[pidx] = n3d_blend_rgb_u32(tg->dst->pixels[pidx], rgb, alpha);
            }
        }
        fx += sx;
        fy += sy;
        fiz += sz;
    }
}

static void n3d_draw_tri_wire(const N3dTarget *tg, const f32 *zbuf,
                              const f32 sx[N3D_TRI_V_N], const f32 sy[N3D_TRI_V_N], const f32 iz[N3D_TRI_V_N],
                              u32 rgb, f32 alpha, f32 bias, b32 test_z) {
    n3d_draw_line_z(tg, zbuf, sx[0], sy[0], iz[0], sx[1], sy[1], iz[1], rgb, alpha, bias, test_z);
    n3d_draw_line_z(tg, zbuf, sx[1], sy[1], iz[1], sx[2], sy[2], iz[2], rgb, alpha, bias, test_z);
    n3d_draw_line_z(tg, zbuf, sx[2], sy[2], iz[2], sx[0], sy[0], iz[0], rgb, alpha, bias, test_z);
}

static void n3d_draw_seg_3d(const N3dTarget *tg, const f32 *zbuf, N3dVec3 a, N3dVec3 b,
                            f32 sy, f32 cy, f32 sp, f32 cp,
                            const Note3dRenderOpts *opt, f32 focal, u32 rgb, f32 alpha, b32 test_z) {
    N3dVec3 ta = n3d_v3(a.x - opt->target[0], a.y - opt->target[1], a.z - opt->target[2]);
    N3dVec3 tb = n3d_v3(b.x - opt->target[0], b.y - opt->target[1], b.z - opt->target[2]);
    N3dVec3 pa = n3d_rot_cam(ta, sy, cy, sp, cp), pb = n3d_rot_cam(tb, sy, cy, sp, cp);
    f32 za = opt->dist - pa.z, zb = opt->dist - pb.z;
    if (za < N3D_NEAR_CLIP && zb < N3D_NEAR_CLIP) return;
    if (za < N3D_NEAR_CLIP) {
        f32 t = (N3D_NEAR_CLIP - za) / f32_max(VIS_EPS, zb - za);
        pa = n3d_v3(pa.x + (pb.x - pa.x) * t, pa.y + (pb.y - pa.y) * t, pa.z + (pb.z - pa.z) * t);
        za = N3D_NEAR_CLIP;
    } else if (zb < N3D_NEAR_CLIP) {
        f32 t = (N3D_NEAR_CLIP - zb) / f32_max(VIS_EPS, za - zb);
        pb = n3d_v3(pb.x + (pa.x - pb.x) * t, pb.y + (pa.y - pb.y) * t, pb.z + (pa.z - pb.z) * t);
        zb = N3D_NEAR_CLIP;
    }
    f32 iza = 1.0f / za, izb = 1.0f / zb;
    f32 hw = (f32)tg->w * VIS_ROUND_HALF, hh = (f32)tg->h * VIS_ROUND_HALF;
    n3d_draw_line_z(tg, zbuf,
                    hw + (pa.x + opt->pan_x) * focal * iza, hh - (pa.y + opt->pan_y) * focal * iza, iza,
                    hw + (pb.x + opt->pan_x) * focal * izb, hh - (pb.y + opt->pan_y) * focal * izb, izb,
                    rgb, alpha, N3D_GRID_Z_BIAS, test_z);
}

static void n3d_draw_ground_grid(const N3dTarget *tg, const f32 *zbuf, f32 grid_y,
                                 f32 sy, f32 cy, f32 sp, f32 cp,
                                 const Note3dRenderOpts *opt, f32 focal, b32 test_z) {
    f32 ext = (f32)N3D_GRID_HALF_N * N3D_GRID_STEP;
    u32 gcol = opt->dark_theme ? (u32)N3D_GRID_DARK_COL : (u32)N3D_GRID_LIGHT_COL;
    for (i32 i = -N3D_GRID_HALF_N; i <= N3D_GRID_HALF_N; ++i) {
        f32 c = (f32)i * N3D_GRID_STEP;
        f32 fade = 1.0f - ((f32)i32_abs(i) / (f32)(N3D_GRID_HALF_N + 2)) * VIS_ROUND_HALF;
        f32 al = (i == 0) ? N3D_GRID_AXIS_ALPHA : (N3D_GRID_ALPHA_BASE * fade);
        n3d_draw_seg_3d(tg, zbuf, n3d_v3(-ext, grid_y, c), n3d_v3(ext, grid_y, c),
                        sy, cy, sp, cp, opt, focal, (i == 0) ? (u32)N3D_AXIS_X_COL : gcol, al, test_z);
        n3d_draw_seg_3d(tg, zbuf, n3d_v3(c, grid_y, -ext), n3d_v3(c, grid_y, ext),
                        sy, cy, sp, cp, opt, focal, (i == 0) ? (u32)N3D_AXIS_Z_COL : gcol, al, test_z);
    }
}

static void n3d_draw_sel_brackets(const N3dTarget *tg, const f32 *zbuf, const Note3dMesh *m, i32 sel_idx,
                                  f32 sy, f32 cy, f32 sp, f32 cp, const Note3dRenderOpts *opt, f32 focal) {
    if (!m || sel_idx < 1 || sel_idx > m->obj_count) return;
    const Note3dObj *ob = &m->objs[sel_idx];
    f32 pad = f32_max(N3D_SEL_PAD_MIN, ob->radius * m->inv_radius * N3D_SEL_PAD_FRAC);
    f32 lo[N3D_RGB_N], hi[N3D_RGB_N], leg[N3D_RGB_N];
    for (i32 k = 0; k < N3D_RGB_N; ++k) {
        lo[k] = (ob->bmin[k] - m->center[k]) * m->inv_radius - pad;
        hi[k] = (ob->bmax[k] - m->center[k]) * m->inv_radius + pad;
        f32 span = f32_max(0.0f, hi[k] - lo[k]);
        leg[k] = f32_min(span * N3D_SEL_LEG_MAX_FRAC, f32_max(N3D_SEL_LEG_MIN, span * N3D_SEL_LEG_FRAC));
    }
    u32 col = opt->dark_theme ? (u32)N3D_SEL_DARK_COL : (u32)N3D_SEL_LIGHT_COL;
    b32 wire_only = (opt->mode == N3D_SHADE_WIRE) ? 1 : 0;
    for (i32 pass = 0; pass < (wire_only ? 1 : 2); ++pass) {
        b32 tz = (!wire_only && pass == 1) ? 1 : 0;
        f32 al = (wire_only || pass == 1) ? N3D_SEL_BRACKET_A : N3D_SEL_BRACKET_OCC_A;
        for (i32 ix = 0; ix <= 1; ++ix) {
            for (i32 iy = 0; iy <= 1; ++iy) {
                for (i32 iz = 0; iz <= 1; ++iz) {
                    N3dVec3 p = n3d_v3(ix ? hi[0] : lo[0], iy ? hi[1] : lo[1], iz ? hi[2] : lo[2]);
                    f32 dx = ix ? -leg[0] : leg[0], dy = iy ? -leg[1] : leg[1], dz = iz ? -leg[2] : leg[2];
                    n3d_draw_seg_3d(tg, zbuf, p, n3d_v3(p.x + dx, p.y, p.z), sy, cy, sp, cp, opt, focal, col, al, tz);
                    n3d_draw_seg_3d(tg, zbuf, p, n3d_v3(p.x, p.y + dy, p.z), sy, cy, sp, cp, opt, focal, col, al, tz);
                    n3d_draw_seg_3d(tg, zbuf, p, n3d_v3(p.x, p.y, p.z + dz), sy, cy, sp, cp, opt, focal, col, al, tz);
                }
            }
        }
    }
}

static void n3d_draw_axis_gizmo(const N3dTarget *tg, f32 sy, f32 cy, f32 sp, f32 cp) {
    if (tg->w < N3D_GIZMO_MIN_DIM || tg->h < N3D_GIZMO_MIN_DIM) return;
    f32 cx = (f32)(tg->ox + tg->w - N3D_GIZMO_PAD), cy_p = (f32)(tg->oy + tg->h - N3D_GIZMO_PAD);
    N3dVec3 axes[N3D_RGB_N] = { n3d_v3(1.0f, 0.0f, 0.0f), n3d_v3(0.0f, 1.0f, 0.0f), n3d_v3(0.0f, 0.0f, 1.0f) };
    u32 cols[N3D_RGB_N] = { (u32)N3D_AXIS_X_COL, (u32)N3D_AXIS_Y_COL, (u32)N3D_AXIS_Z_COL };
    const char *lbls[N3D_RGB_N] = { "X", "Y", "Z" };
    N3dVec3 rot[N3D_RGB_N];
    i32 ord[N3D_RGB_N] = { 0, 1, 2 };
    for (i32 i = 0; i < N3D_RGB_N; ++i) rot[i] = n3d_rot_cam(axes[i], sy, cy, sp, cp);
    for (i32 i = 0; i < N3D_RGB_N; ++i) {
        for (i32 j = i + 1; j < N3D_RGB_N; ++j) {
            if (rot[ord[j]].z < rot[ord[i]].z) {
                i32 tmp = ord[i];
                ord[i] = ord[j];
                ord[j] = tmp;
            }
        }
    }
    canvas_push_clip(tg->dst, rect_make(tg->ox, tg->oy, tg->w, tg->h));
    for (i32 k = 0; k < N3D_RGB_N; ++k) {
        i32 i = ord[k];
        Color col = rgb_hex(cols[i]);
        vis_draw_line_fast(tg->dst, cx, cy_p, cx + rot[i].x * (f32)N3D_GIZMO_RAD,
                           cy_p - rot[i].y * (f32)N3D_GIZMO_RAD, VIS_TWO, col);
        i32 lx = (i32)(cx + rot[i].x * (f32)(N3D_GIZMO_RAD + N3D_GIZMO_LBL_OFF)) - N3D_BYTE_3;
        i32 ly = (i32)(cy_p - rot[i].y * (f32)(N3D_GIZMO_RAD + N3D_GIZMO_LBL_OFF)) - N3D_BYTE_5;
        draw_text(tg->dst, OS_FONT_BOLD, N3D_GIZMO_FONT_PX, lx, ly, str_from_cstr(lbls[i]), col);
    }
    canvas_pop_clip(tg->dst);
}

/* ---- Near-Plane Clipping, Triangle Queueing & Main Render ---- */

static N3dXformVert n3d_lerp_xv(const N3dXformVert *a, const N3dXformVert *b, f32 t) {
    return (N3dXformVert){
        .vpos = n3d_v3(a->vpos.x + (b->vpos.x - a->vpos.x) * t,
                       a->vpos.y + (b->vpos.y - a->vpos.y) * t,
                       a->vpos.z + (b->vpos.z - a->vpos.z) * t),
        .vnorm = n3d_v3_norm(n3d_v3(a->vnorm.x + (b->vnorm.x - a->vnorm.x) * t,
                                    a->vnorm.y + (b->vnorm.y - a->vnorm.y) * t,
                                    a->vnorm.z + (b->vnorm.z - a->vnorm.z) * t)),
        .r = a->r + (b->r - a->r) * t,
        .g = a->g + (b->g - a->g) * t,
        .b = a->b + (b->b - a->b) * t,
    };
}

static i32 n3d_clip_near_tri(const N3dXformVert in[N3D_TRI_V_N], f32 dist,
                             N3dXformVert out[N3D_MAX_CLIP_VERTS]) {
    i32 n = 0;
    for (i32 i = 0; i < N3D_TRI_V_N; ++i) {
        const N3dXformVert *cur = &in[i], *prv = &in[(i + 2) % N3D_TRI_V_N];
        f32 dc = (dist - cur->vpos.z) - N3D_NEAR_CLIP, dp = (dist - prv->vpos.z) - N3D_NEAR_CLIP;
        if ((dc >= 0.0f) != (dp >= 0.0f) && n < N3D_MAX_CLIP_VERTS) {
            f32 t = (f32_abs(dc - dp) > VIS_EPS) ? f32_clamp(0.0f, -dp / (dc - dp), 1.0f) : 0.0f;
            out[n++] = n3d_lerp_xv(prv, cur, t);
        }
        if (dc >= 0.0f && n < N3D_MAX_CLIP_VERTS) out[n++] = *cur;
    }
    return n;
}

static void n3d_setup_attr_grad(const N3dProjTri *t, f32 inv_area, f32 v0, f32 v1, f32 v2,
                                f32 *out_dx, f32 *out_dy, f32 *out_row) {
    *out_dx = (t->de0_dx * v0 + t->de1_dx * v1 + t->de2_dx * v2) * inv_area;
    *out_dy = (t->de0_dy * v0 + t->de1_dy * v1 + t->de2_dy * v2) * inv_area;
    *out_row = (t->e0_row * v0 + t->e1_row * v1 + t->e2_row * v2) * inv_area;
}

static void n3d_queue_tri(N3dPool *p, const Note3dMesh *m, const Note3dRenderOpts *opt,
                          const N3dXformVert *v0, const N3dXformVert *v1, const N3dXformVert *v2,
                          N3dMatH mat_h, b32 is_sel, f32 focal, f32 hw, f32 hh,
                          i32 *fg_x0, i32 *fg_y0, i32 *fg_x1, i32 *fg_y1) {
    f32 iz[N3D_TRI_V_N] = { 1.0f / (opt->dist - v0->vpos.z), 1.0f / (opt->dist - v1->vpos.z), 1.0f / (opt->dist - v2->vpos.z) };
    f32 sx[N3D_TRI_V_N] = { hw + (v0->vpos.x + opt->pan_x) * focal * iz[0],
                            hw + (v1->vpos.x + opt->pan_x) * focal * iz[1],
                            hw + (v2->vpos.x + opt->pan_x) * focal * iz[2] };
    f32 sy[N3D_TRI_V_N] = { hh - (v0->vpos.y + opt->pan_y) * focal * iz[0],
                            hh - (v1->vpos.y + opt->pan_y) * focal * iz[1],
                            hh - (v2->vpos.y + opt->pan_y) * focal * iz[2] };

    if (opt->mode == N3D_SHADE_WIRE) {
        f32 dt = f32_clamp(0.0f, ((v0->vpos.z + v1->vpos.z + v2->vpos.z) * N3D_THIRD + 1.0f) * VIS_ROUND_HALF, 1.0f);
        u32 wc = is_sel ? (opt->dark_theme ? (u32)N3D_SEL_DARK_COL : (u32)N3D_SEL_LIGHT_COL)
                        : (opt->dark_theme ? (u32)N3D_WIRE_DARK : (u32)N3D_WIRE_LIGHT);
        f32 wa = is_sel ? N3D_WIRE_NEAR_A : (N3D_WIRE_FAR_A + (N3D_WIRE_NEAR_A - N3D_WIRE_FAR_A) * dt);
        N3dTarget tg = { p->dst, p->vp_x, p->vp_y, p->vp_w, p->vp_h };
        n3d_draw_tri_wire(&tg, p->zbuf, sx, sy, iz, wc, wa, 0.0f, 0);
        return;
    }

    f32 area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sy[1] - sy[0]) * (sx[2] - sx[0]);
    if (f32_abs(area) < VIS_EPS) return;
    f32 sign = (area > 0.0f) ? -1.0f : 1.0f;
    if (area > 0.0f) area = -area;
    f32 min_xf = f32_min(sx[0], f32_min(sx[1], sx[2])), max_xf = f32_max(sx[0], f32_max(sx[1], sx[2]));
    f32 min_yf = f32_min(sy[0], f32_min(sy[1], sy[2])), max_yf = f32_max(sy[0], f32_max(sy[1], sy[2]));
    if (max_xf < 0.0f || min_xf >= (f32)p->vp_w || max_yf < 0.0f || min_yf >= (f32)p->vp_h) return;

    if (!n3d_grow_arr((void **)&p->tris, &p->tri_cap, p->tri_count + 1, N3D_MAX_TRIS * 2, sizeof(N3dProjTri))) return;
    N3dProjTri *t = &p->tris[p->tri_count++];
    t->x0 = i32_clamp(0, (i32)f32_floor(min_xf), p->vp_w - 1);
    t->x1 = i32_clamp(0, (i32)f32_ceil(max_xf), p->vp_w - 1);
    t->y0 = i32_clamp(0, (i32)f32_floor(min_yf), p->vp_h - 1);
    t->y1 = i32_clamp(0, (i32)f32_ceil(max_yf), p->vp_h - 1);
    *fg_x0 = i32_min(*fg_x0, t->x0);
    *fg_y0 = i32_min(*fg_y0, t->y0);
    *fg_x1 = i32_max(*fg_x1, t->x1);
    *fg_y1 = i32_max(*fg_y1, t->y1);

    f32 inv_area = 1.0f / area, px0 = (f32)t->x0 + VIS_ROUND_HALF, py0 = (f32)t->y0 + VIS_ROUND_HALF;
    t->de0_dx = -(sy[2] - sy[1]) * sign;
    t->de0_dy = (sx[2] - sx[1]) * sign;
    t->de1_dx = -(sy[0] - sy[2]) * sign;
    t->de1_dy = (sx[0] - sx[2]) * sign;
    t->de2_dx = -(sy[1] - sy[0]) * sign;
    t->de2_dy = (sx[1] - sx[0]) * sign;
    t->e0_row = ((sx[2] - sx[1]) * (py0 - sy[1]) - (sy[2] - sy[1]) * (px0 - sx[1])) * sign;
    t->e1_row = ((sx[0] - sx[2]) * (py0 - sy[2]) - (sy[0] - sy[2]) * (px0 - sx[2])) * sign;
    t->e2_row = ((sx[1] - sx[0]) * (py0 - sy[0]) - (sy[1] - sy[0]) * (px0 - sx[0])) * sign;
    n3d_setup_attr_grad(t, inv_area, iz[0], iz[1], iz[2], &t->diz_dx, &t->diz_dy, &t->iz_row);

    t->kd[0] = N3D_CLAY_R;
    t->kd[1] = N3D_CLAY_G;
    t->kd[2] = N3D_CLAY_B;
    mem_zero(t->ke, sizeof(t->ke));
    f32 metal = N3D_DEF_METAL, rough = N3D_DEF_ROUGH;
    if (opt->mode == N3D_SHADE_CLAY) {
        metal = 0.0f;
        rough = N3D_CLAY_ROUGH;
    } else {
        if (BASE_HANDLE_VALID_IN(mat_h, m->mat_count)) {
            const Note3dMat *mt = &m->mats[mat_h.v];
            mem_copy(t->kd, mt->kd, sizeof(t->kd));
            mem_copy(t->ke, mt->ke, sizeof(t->ke));
            metal = mt->metallic;
            rough = mt->roughness;
        }
        if (m->has_vcolors) {
            t->kd[0] *= (v0->r + v1->r + v2->r) * N3D_THIRD;
            t->kd[1] *= (v0->g + v1->g + v2->g) * N3D_THIRD;
            t->kd[2] *= (v0->b + v1->b + v2->b) * N3D_THIRD;
        }
    }
    if (is_sel) {
        t->kd[0] = f32_clamp(0.0f, t->kd[0] + (N3D_SEL_TINT_R - t->kd[0]) * N3D_SEL_TINT_K, 1.0f);
        t->kd[1] = f32_clamp(0.0f, t->kd[1] + (N3D_SEL_TINT_G - t->kd[1]) * N3D_SEL_TINT_K, 1.0f);
        t->kd[2] = f32_clamp(0.0f, t->kd[2] + (N3D_SEL_TINT_B - t->kd[2]) * N3D_SEL_TINT_K, 1.0f);
        t->ke[0] = f32_clamp(0.0f, t->ke[0] + N3D_SEL_EMIS_R, 1.0f);
        t->ke[1] = f32_clamp(0.0f, t->ke[1] + N3D_SEL_EMIS_G, 1.0f);
        t->ke[2] = f32_clamp(0.0f, t->ke[2] + N3D_SEL_EMIS_B, 1.0f);
    }
    t->metallic = metal;
    f32 sm = 1.0f - rough;
    t->spec_exp = i32_clamp(N3D_SPEC_EXP_MIN, (i32)(sm * sm * N3D_SPEC_POW_SCALE + VIS_ROUND_HALF), N3D_SPEC_EXP_MAX);

    N3dVec3 fn = n3d_v3_norm(n3d_v3_cross(n3d_v3_sub(v1->vpos, v0->vpos), n3d_v3_sub(v2->vpos, v0->vpos)));
    if (sign < 0.0f) fn = n3d_v3(-fn.x, -fn.y, -fn.z);
    N3dVec3 n0 = n3d_v3(v0->vnorm.x * sign, v0->vnorm.y * sign, v0->vnorm.z * sign);
    N3dVec3 n1 = n3d_v3(v1->vnorm.x * sign, v1->vnorm.y * sign, v1->vnorm.z * sign);
    N3dVec3 n2 = n3d_v3(v2->vnorm.x * sign, v2->vnorm.y * sign, v2->vnorm.z * sign);

    b32 same_n = (n3d_v3_dot(n0, n1) > N3D_FLAT_NORM_DOT && n3d_v3_dot(n0, n2) > N3D_FLAT_NORM_DOT) ? 1 : 0;
    t->is_flat = (u8)((opt->mode == N3D_SHADE_FLAT || same_n) ? 1 : 0);
    if (t->is_flat) {
        N3dVec3 un = (opt->mode == N3D_SHADE_FLAT) ? fn : n0;
        t->flat_col = n3d_shade_unit(p->mode, un.x, un.y, un.z, t->kd, t->ke, metal, t->spec_exp);
        t->flat_norm_pk = n3d_pack_unit_norm(un.x, un.y, un.z);
    } else {
        n3d_setup_attr_grad(t, inv_area, n0.x, n1.x, n2.x, &t->dnx_dx, &t->dnx_dy, &t->nx_row);
        n3d_setup_attr_grad(t, inv_area, n0.y, n1.y, n2.y, &t->dny_dx, &t->dny_dy, &t->ny_row);
        n3d_setup_attr_grad(t, inv_area, n0.z, n1.z, n2.z, &t->dnz_dx, &t->dnz_dy, &t->nz_row);
    }
}

static void note_3d_render_rect(const Note3dMesh *m, SwCanvas *dst, Rect vp_r,
                                f32 *zbuf, const Note3dRenderOpts *opt) {
    if (!dst || !dst->pixels || dst->w <= 0 || dst->h <= 0 || !opt) return;
    Rect vr = rect_intersect(vp_r, rect_make(0, 0, dst->w, dst->h));
    if (vr.w <= 0 || vr.h <= 0) return;
    N3dTarget tg = { dst, vr.x, vr.y, vr.w, vr.h };
    n3d_draw_bg_gradient(&tg, opt->dark_theme);

    f32 sy = 0.0f, cy = 1.0f, sp = 0.0f, cp = 1.0f;
    vis_sincos(opt->yaw, &sy, &cy);
    vis_sincos(opt->pitch, &sp, &cp);
    f32 focal = (f32)i32_min(tg.w, tg.h) * N3D_FOV_SCALE;
    f32 hw = (f32)tg.w * VIS_ROUND_HALF, hh = (f32)tg.h * VIS_ROUND_HALF;
    f32 grid_y = (m && m->vert_count > 0) ? ((m->bmin[1] - m->center[1]) * m->inv_radius) : N3D_DEF_GRID_Y;

    if (!m || m->vert_count <= 0 || m->tri_count <= 0 || !zbuf || !n3d_pool_ensure()) {
        if (opt->show_grid) n3d_draw_ground_grid(&tg, zbuf, grid_y, sy, cy, sp, cp, opt, focal, 0);
        n3d_draw_axis_gizmo(&tg, sy, cy, sp, cp);
        return;
    }
    N3dPool *p = &g_n3d_pool;
    usize npix = (usize)tg.w * (usize)tg.h;
    mem_zero(zbuf, npix * sizeof(f32));
    if (opt->mode == N3D_SHADE_CEL) {
        if (npix > p->aux_cap) {
            u32 *nb = (u32 *)os_mem_realloc(p->norm_buf, npix * sizeof(u32));
            if (nb) p->norm_buf = nb;
            u8 *fb = (u8 *)os_mem_realloc(p->fg_buf, npix * sizeof(u8));
            if (fb) p->fg_buf = fb;
            if (nb && fb) p->aux_cap = npix;
            else p->aux_cap = 0;
        }
        if (p->fg_buf && npix <= p->aux_cap) mem_zero(p->fg_buf, npix * sizeof(u8));
    }
    if (!n3d_grow_arr((void **)&p->vcache, &p->vcache_cap, m->vert_count + 1, N3D_MAX_VERTS + 1, sizeof(N3dXformVert))) return;
    if (opt->show_grid && opt->mode == N3D_SHADE_WIRE) {
        n3d_draw_ground_grid(&tg, zbuf, grid_y, sy, cy, sp, cp, opt, focal, 0);
    }

    N3dXformVert *vc = p->vcache;
    for (i32 i = 1; i <= m->vert_count; ++i) {
        const Note3dVert *v = &m->verts[i];
        N3dVec3 np = n3d_v3((v->pos[0] - m->center[0]) * m->inv_radius - opt->target[0],
                            (v->pos[1] - m->center[1]) * m->inv_radius - opt->target[1],
                            (v->pos[2] - m->center[2]) * m->inv_radius - opt->target[2]);
        vc[i].vpos = n3d_rot_cam(np, sy, cy, sp, cp);
        vc[i].vnorm = n3d_rot_cam(n3d_v3(v->norm[0], v->norm[1], v->norm[2]), sy, cy, sp, cp);
        b32 hvc = n3d_vert_has_vcol(v);
        vc[i].r = hvc ? ((f32)((v->color_rgb >> N3D_SHIFT_16) & (u32)BYTE_MASK) * N3D_INV_U8) : 1.0f;
        vc[i].g = hvc ? ((f32)((v->color_rgb >> N3D_SHIFT_8) & (u32)BYTE_MASK) * N3D_INV_U8) : 1.0f;
        vc[i].b = hvc ? ((f32)(v->color_rgb & (u32)BYTE_MASK) * N3D_INV_U8) : 1.0f;
    }

    N3dObjH sel_h = BASE_HANDLE_VALID_IN(opt->selected_obj, m->obj_count) ? opt->selected_obj : n3d_obj_h_nil();
    p->dst = dst;
    p->vp_x = tg.ox;
    p->vp_y = tg.oy;
    p->vp_w = tg.w;
    p->vp_h = tg.h;
    p->zbuf = zbuf;
    p->mode = (opt->mode == N3D_SHADE_WIRE_SOLID) ? N3D_SHADE_LIT : opt->mode;
    p->dark_theme = opt->dark_theme;
    p->tri_count = 0;
    i32 fg_x0 = tg.w, fg_y0 = tg.h, fg_x1 = IDX_NONE, fg_y1 = IDX_NONE;

    for (i32 i = 0; i < m->tri_count; ++i) {
        const Note3dTri *t = &m->tris[i];
        const N3dXformVert *a = &vc[t->i0.v], *b = &vc[t->i1.v], *c = &vc[t->i2.v];
        b32 is_sel = (n3d_obj_h_is_valid(sel_h) && n3d_obj_h_eq(t->obj_h, sel_h)) ? 1 : 0;
        f32 za = opt->dist - a->vpos.z, zb = opt->dist - b->vpos.z, zc = opt->dist - c->vpos.z;
        if (za >= N3D_NEAR_CLIP && zb >= N3D_NEAR_CLIP && zc >= N3D_NEAR_CLIP) {
            n3d_queue_tri(p, m, opt, a, b, c, t->mat_h, is_sel, focal, hw, hh, &fg_x0, &fg_y0, &fg_x1, &fg_y1);
            continue;
        }
        if (za < N3D_NEAR_CLIP && zb < N3D_NEAR_CLIP && zc < N3D_NEAR_CLIP) continue;
        N3dXformVert tri_in[N3D_TRI_V_N] = { *a, *b, *c }, clipped[N3D_MAX_CLIP_VERTS];
        i32 n = n3d_clip_near_tri(tri_in, opt->dist, clipped);
        for (i32 k = 1; k + 1 < n; ++k) {
            n3d_queue_tri(p, m, opt, &clipped[0], &clipped[k], &clipped[k + 1], t->mat_h, is_sel,
                          focal, hw, hh, &fg_x0, &fg_y0, &fg_x1, &fg_y1);
        }
    }

    if (opt->mode != N3D_SHADE_WIRE && p->tri_count > 0 && fg_x0 <= fg_x1 && fg_y0 <= fg_y1) {
        n3d_pool_dispatch(p, N3D_JOB_RASTER, fg_x0, fg_x1, fg_y0, fg_y1);
        if (opt->mode == N3D_SHADE_CEL && p->norm_buf && p->fg_buf && npix <= p->aux_cap) {
            n3d_pool_dispatch(p, N3D_JOB_OUTLINE, fg_x0, fg_x1, fg_y0, fg_y1);
        }
    }

    if (opt->mode == N3D_SHADE_WIRE_SOLID) {
        u32 wc = opt->dark_theme ? (u32)N3D_WIRESOL_DARK : (u32)N3D_WIRESOL_LIGHT;
        u32 sc = opt->dark_theme ? (u32)N3D_SEL_DARK_COL : (u32)N3D_SEL_LIGHT_COL;
        for (i32 i = 0; i < m->tri_count; ++i) {
            const Note3dTri *t = &m->tris[i];
            const N3dXformVert *a = &vc[t->i0.v], *b = &vc[t->i1.v], *c = &vc[t->i2.v];
            f32 za = opt->dist - a->vpos.z, zb = opt->dist - b->vpos.z, zc = opt->dist - c->vpos.z;
            if (za < N3D_NEAR_CLIP || zb < N3D_NEAR_CLIP || zc < N3D_NEAR_CLIP) continue;
            b32 is_sel = (n3d_obj_h_is_valid(sel_h) && n3d_obj_h_eq(t->obj_h, sel_h)) ? 1 : 0;
            f32 iz[N3D_TRI_V_N] = { 1.0f / za, 1.0f / zb, 1.0f / zc };
            f32 sx[N3D_TRI_V_N] = { hw + (a->vpos.x + opt->pan_x) * focal * iz[0],
                                    hw + (b->vpos.x + opt->pan_x) * focal * iz[1],
                                    hw + (c->vpos.x + opt->pan_x) * focal * iz[2] };
            f32 sy_p[N3D_TRI_V_N] = { hh - (a->vpos.y + opt->pan_y) * focal * iz[0],
                                      hh - (b->vpos.y + opt->pan_y) * focal * iz[1],
                                      hh - (c->vpos.y + opt->pan_y) * focal * iz[2] };
            n3d_draw_tri_wire(&tg, zbuf, sx, sy_p, iz, is_sel ? sc : wc,
                              is_sel ? N3D_SEL_WIRE_A : N3D_WIRESOL_ALPHA, N3D_WIRE_BIAS, 1);
        }
    }

    if (opt->show_grid && opt->mode != N3D_SHADE_WIRE) {
        n3d_draw_ground_grid(&tg, zbuf, grid_y, sy, cy, sp, cp, opt, focal, 1);
    }
    if (n3d_obj_h_is_valid(sel_h)) n3d_draw_sel_brackets(&tg, zbuf, m, (i32)sel_h.v, sy, cy, sp, cp, opt, focal);
    n3d_draw_axis_gizmo(&tg, sy, cy, sp, cp);
}

static void note_3d_render(const Note3dMesh *m, SwCanvas *dst, f32 *zbuf, const Note3dRenderOpts *opt) {
    if (!dst) return;
    note_3d_render_rect(m, dst, rect_make(0, 0, dst->w, dst->h), zbuf, opt);
}
