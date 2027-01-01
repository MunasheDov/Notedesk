#pragma once

/*
 * app/note_3d_pick.h — 3D Object Finalization, Component Splitting & Exact Per-Pixel Picking.
 *
 * Companion to app/note_3d_parse.h and app/note_3d_render.h:
 * - Named object table management (n3d_add_obj, n3d_add_or_find_obj)
 * - Iterative O(V + T) union-find disconnected-component splitting (zero recursion)
 * - Exact per-object bounds (bmin/bmax/center/radius) & 0-triangle object pruning
 * - Exact per-pixel triangle picking matching note_3d_render camera/projection & wireframe edges
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_3d_parse.h"

enum {
    N3D_OBJ_INIT_CAP  = 8,
    N3D_PICK_MAX_CLIP = 4,
};

static const f32 N3D_NEAR_CLIP     = 0.04f;
static const f32 N3D_FOV_SCALE     = 0.92f;
static const f32 N3D_PICK_WIRE_RAD = 6.0f;

typedef u8 Note3dShadingMode;
enum {
    N3D_SHADE_LIT = 0, N3D_SHADE_FLAT = 1, N3D_SHADE_CLAY = 2, N3D_SHADE_NORMALS = 3,
    N3D_SHADE_CEL = 4, N3D_SHADE_WIRE = 5, N3D_SHADE_WIRE_SOLID = 6, N3D_SHADE_COUNT = 7,
};

typedef struct {
    f32               yaw, pitch, dist, pan_x, pan_y;
    f32               target[N3D_RGB_N];
    N3dObjH           selected_obj; /* 0 = none, 1..obj_count => object handle */
    Note3dShadingMode mode;
    b32               show_grid, dark_theme;
} Note3dRenderOpts;

static inline i32 note_3d_opts_sel_idx(const Note3dRenderOpts *opt) {
    return opt ? n3d_obj_h_to_idx0(opt->selected_obj) : IDX_NONE;
}

static inline void note_3d_opts_set_sel(Note3dRenderOpts *opt, i32 obj_idx) {
    if (opt) opt->selected_obj = n3d_obj_h_from_idx0(obj_idx);
}

static inline N3dVec3 n3d_rot_cam(N3dVec3 v, f32 sy, f32 cy, f32 sp, f32 cp) {
    f32 x1 = v.x * cy + v.z * sy, z1 = -v.x * sy + v.z * cy;
    return n3d_v3(x1, v.y * cp - z1 * sp, v.y * sp + z1 * cp);
}

/* ---- Object Table Management ---- */

static N3dObjH n3d_add_obj(Note3dMesh *m, Str name) {
    if (!m) return n3d_obj_h_nil();
    if (m->obj_count >= N3D_MAX_OBJS) return n3d_obj_h_make((u8)N3D_MAX_OBJS);
    if (m->obj_count + 2 > m->obj_cap) {
        b32 was_empty = (m->objs == 0);
        i32 ncap = i32_min(N3D_MAX_OBJS + 1, i32_max(m->obj_count + 2, (m->obj_cap > 0) ? (m->obj_cap * 2) : N3D_OBJ_INIT_CAP));
        Note3dObj *nb = (Note3dObj *)os_mem_realloc(m->objs, (usize)ncap * sizeof(Note3dObj));
        if (!nb) return n3d_obj_h_nil();
        if (was_empty) mem_zero(nb, sizeof(Note3dObj));
        m->objs = nb;
        m->obj_cap = ncap;
    }
    i32 idx = ++m->obj_count;
    Note3dObj *ob = &m->objs[idx];
    mem_zero(ob, sizeof(*ob));
    Str nm = str_trim(name);
    if (nm.len > 0) cstr_copy(ob->name, N3D_OBJ_NAME_CAP, nm);
    else cstr_fmt(ob->name, N3D_OBJ_NAME_CAP, "Object %d", idx);
    return n3d_obj_h_make((u8)idx);
}

static N3dObjH n3d_add_or_find_obj(Note3dMesh *m, Str name) {
    if (!m) return n3d_obj_h_nil();
    Str nm = str_trim(name);
    if (nm.len > 0) {
        for (i32 i = 1; i <= m->obj_count; ++i) {
            if (str_eq_cstr(nm, m->objs[i].name)) return n3d_obj_h_make((u8)i);
        }
    }
    return n3d_add_obj(m, nm);
}

/* ---- Iterative Union-Find & Object Finalization ---- */

static inline N3dVertH n3d_uf_find(N3dVertH *par, N3dVertH x) {
    while (par[x.v].v != x.v) {
        par[x.v] = par[par[x.v].v];
        x = par[x.v];
    }
    return x;
}

static inline void n3d_uf_union(N3dVertH *par, N3dVertH a, N3dVertH b) {
    N3dVertH ra = n3d_uf_find(par, a), rb = n3d_uf_find(par, b);
    if (ra.v != rb.v) {
        if (ra.v < rb.v) par[rb.v] = ra;
        else par[ra.v] = rb;
    }
}

static void n3d_split_components(Note3dMesh *m) {
    i32 vc = m->vert_count, tc = m->tri_count;
    N3dVertH *uf = (N3dVertH *)os_mem_alloc((usize)(vc + 1) * sizeof(N3dVertH));
    N3dObjH *rmap = (N3dObjH *)os_mem_calloc((usize)(vc + 1), sizeof(N3dObjH));
    if (!uf || !rmap) {
        os_mem_free(uf);
        os_mem_free(rmap);
        N3dObjH def_h = (m->obj_count == 0) ? n3d_add_obj(m, STR("Mesh")) : n3d_obj_h_make(1);
        for (i32 i = 0; i < tc; ++i) m->tris[i].obj_h = def_h;
        return;
    }
    uf[0] = n3d_vert_h_nil();
    for (i32 v = 1; v <= vc; ++v) uf[v] = n3d_vert_h_make((u16)v);
    for (i32 i = 0; i < tc; ++i) {
        const Note3dTri *t = &m->tris[i];
        n3d_uf_union(uf, t->i0, t->i1);
        n3d_uf_union(uf, t->i1, t->i2);
    }
    i32 comp_n = 0;
    for (i32 i = 0; i < tc; ++i) {
        N3dVertH r = n3d_uf_find(uf, m->tris[i].i0);
        if (n3d_obj_h_is_nil(rmap[r.v])) {
            if (comp_n < N3D_MAX_OBJS) comp_n++;
            rmap[r.v] = n3d_obj_h_make((u8)comp_n);
        }
    }
    if (comp_n > 1) {
        m->obj_count = 0;
        char pbuf[N3D_OBJ_NAME_CAP];
        for (i32 c = 1; c <= comp_n; ++c) {
            cstr_fmt(pbuf, N3D_OBJ_NAME_CAP, "Part %d", c);
            (void)n3d_add_obj(m, str_from_cstr(pbuf));
        }
        for (i32 i = 0; i < tc; ++i) {
            N3dVertH r = n3d_uf_find(uf, m->tris[i].i0);
            i32 ov = i32_clamp(1, (i32)rmap[r.v].v, i32_max(1, m->obj_count));
            m->tris[i].obj_h = n3d_obj_h_make((u8)ov);
        }
    } else {
        if (m->obj_count == 0) (void)n3d_add_obj(m, STR("Mesh"));
        else if (!m->objs[1].name[0]) cstr_copy_cstr(m->objs[1].name, N3D_OBJ_NAME_CAP, "Mesh");
        N3dObjH first_h = n3d_obj_h_make(1);
        for (i32 i = 0; i < tc; ++i) m->tris[i].obj_h = first_h;
    }
    os_mem_free(rmap);
    os_mem_free(uf);
}

static void n3d_finalize_objects(Note3dMesh *m) {
    if (!m || m->tri_count <= 0 || m->vert_count <= 0) {
        if (m) m->obj_count = 0;
        return;
    }
    /* If named objects coexist with untagged triangles, group untagged tris under "Default" */
    if (m->obj_count >= 1) {
        b32 has_tagged = 0, has_untagged = 0;
        for (i32 i = 0; i < m->tri_count; ++i) {
            if (BASE_HANDLE_VALID_IN(m->tris[i].obj_h, m->obj_count)) has_tagged = 1;
            else has_untagged = 1;
        }
        if (has_tagged && has_untagged) {
            N3dObjH def_o = n3d_add_or_find_obj(m, STR("Default"));
            if (n3d_obj_h_is_valid(def_o)) {
                for (i32 i = 0; i < m->tri_count; ++i) {
                    if (!BASE_HANDLE_VALID_IN(m->tris[i].obj_h, m->obj_count)) m->tris[i].obj_h = def_o;
                }
            }
        }
    }
    if (m->obj_count <= 1) n3d_split_components(m);
    if (m->obj_count <= 0) {
        N3dObjH mh = n3d_add_obj(m, STR("Mesh"));
        if (n3d_obj_h_is_nil(mh)) return;
        for (i32 i = 0; i < m->tri_count; ++i) m->tris[i].obj_h = mh;
    }

    /* Count triangles per object & prune 0-triangle objects with clean index remap */
    for (i32 o = 1; o <= m->obj_count; ++o) m->objs[o].tri_count = 0;
    for (i32 i = 0; i < m->tri_count; ++i) {
        N3dObjH oh = m->tris[i].obj_h;
        if (BASE_HANDLE_VALID_IN(oh, m->obj_count)) m->objs[oh.v].tri_count++;
    }
    N3dObjH remap[N3D_MAX_OBJS + 1];
    mem_zero(remap, sizeof(remap));
    i32 orig_n = i32_min(m->obj_count, N3D_MAX_OBJS), dst_o = 0;
    for (i32 o = 1; o <= orig_n; ++o) {
        if (m->objs[o].tri_count > 0) {
            dst_o++;
            remap[o] = n3d_obj_h_make((u8)dst_o);
            if (dst_o != o) m->objs[dst_o] = m->objs[o];
        }
    }
    m->obj_count = dst_o;
    if (m->obj_count <= 0) {
        N3dObjH mh = n3d_add_obj(m, STR("Mesh"));
        if (n3d_obj_h_is_nil(mh)) return;
        for (i32 i = 0; i < m->tri_count; ++i) m->tris[i].obj_h = mh;
        remap[1] = mh;
        orig_n = 1;
    }

    /* Remap tri->obj_h and compute exact bmin/bmax per object */
    for (i32 o = 1; o <= m->obj_count; ++o) m->objs[o].tri_count = 0;
    for (i32 i = 0; i < m->tri_count; ++i) {
        N3dObjH oi = m->tris[i].obj_h;
        N3dObjH no = (BASE_HANDLE_VALID_IN(oi, orig_n) && n3d_obj_h_is_valid(remap[oi.v])) ? remap[oi.v] : n3d_obj_h_make(1);
        m->tris[i].obj_h = no;
        Note3dObj *ob = &m->objs[no.v];
        N3dVertH ids[N3D_TRI_V_N] = { m->tris[i].i0, m->tris[i].i1, m->tris[i].i2 };
        if (ob->tri_count == 0) {
            mem_copy(ob->bmin, m->verts[ids[0].v].pos, sizeof(ob->bmin));
            mem_copy(ob->bmax, m->verts[ids[0].v].pos, sizeof(ob->bmax));
        }
        ob->tri_count++;
        for (i32 k = 0; k < N3D_TRI_V_N; ++k) {
            const f32 *vp = m->verts[ids[k].v].pos;
            for (i32 c = 0; c < N3D_RGB_N; ++c) {
                ob->bmin[c] = f32_min(ob->bmin[c], vp[c]);
                ob->bmax[c] = f32_max(ob->bmax[c], vp[c]);
            }
        }
    }

    /* Compute exact center & bounding-sphere radius per object */
    for (i32 o = 1; o <= m->obj_count; ++o) {
        Note3dObj *ob = &m->objs[o];
        for (i32 c = 0; c < N3D_RGB_N; ++c) ob->center[c] = (ob->bmin[c] + ob->bmax[c]) * VIS_ROUND_HALF;
        ob->radius = VIS_EPS * VIS_EPS;
    }
    for (i32 i = 0; i < m->tri_count; ++i) {
        Note3dObj *ob = &m->objs[m->tris[i].obj_h.v];
        N3dVertH ids[N3D_TRI_V_N] = { m->tris[i].i0, m->tris[i].i1, m->tris[i].i2 };
        for (i32 k = 0; k < N3D_TRI_V_N; ++k) {
            const f32 *vp = m->verts[ids[k].v].pos;
            f32 dx = vp[0] - ob->center[0], dy = vp[1] - ob->center[1], dz = vp[2] - ob->center[2];
            ob->radius = f32_max(ob->radius, dx * dx + dy * dy + dz * dz);
        }
    }
    for (i32 o = 1; o <= m->obj_count; ++o) m->objs[o].radius = draw_f32_sqrt(m->objs[o].radius);
}

static void n3d_finalize_mesh(Note3dMesh *m) {
    if (!m || m->vert_count <= 0) {
        if (m) {
            m->radius = m->inv_radius = 1.0f;
            m->obj_count = 0;
        }
        return;
    }
    if (!m->has_normals && m->tri_count > 0) {
        for (i32 i = 1; i <= m->vert_count; ++i) mem_zero(m->verts[i].norm, sizeof(m->verts[i].norm));
        for (i32 i = 0; i < m->tri_count; ++i) {
            const Note3dTri *t = &m->tris[i];
            const Note3dVert *v0 = &m->verts[t->i0.v], *v1 = &m->verts[t->i1.v], *v2 = &m->verts[t->i2.v];
            N3dVec3 fn = n3d_v3_cross(n3d_v3(v1->pos[0] - v0->pos[0], v1->pos[1] - v0->pos[1], v1->pos[2] - v0->pos[2]),
                                      n3d_v3(v2->pos[0] - v0->pos[0], v2->pos[1] - v0->pos[1], v2->pos[2] - v0->pos[2]));
            N3dVertH ids[N3D_TRI_V_N] = { t->i0, t->i1, t->i2 };
            for (i32 k = 0; k < N3D_TRI_V_N; ++k) {
                m->verts[ids[k].v].norm[0] += fn.x;
                m->verts[ids[k].v].norm[1] += fn.y;
                m->verts[ids[k].v].norm[2] += fn.z;
            }
        }
        m->has_normals = 1;
    }
    mem_copy(m->bmin, m->verts[1].pos, sizeof(m->bmin));
    mem_copy(m->bmax, m->verts[1].pos, sizeof(m->bmax));
    for (i32 i = 1; i <= m->vert_count; ++i) {
        N3dVec3 n = n3d_v3_norm(n3d_v3(m->verts[i].norm[0], m->verts[i].norm[1], m->verts[i].norm[2]));
        m->verts[i].norm[0] = n.x;
        m->verts[i].norm[1] = n.y;
        m->verts[i].norm[2] = n.z;
        for (i32 k = 0; k < N3D_RGB_N; ++k) {
            m->bmin[k] = f32_min(m->bmin[k], m->verts[i].pos[k]);
            m->bmax[k] = f32_max(m->bmax[k], m->verts[i].pos[k]);
        }
    }
    for (i32 k = 0; k < N3D_RGB_N; ++k) m->center[k] = (m->bmin[k] + m->bmax[k]) * VIS_ROUND_HALF;
    f32 max_r2 = VIS_EPS * VIS_EPS;
    for (i32 i = 1; i <= m->vert_count; ++i) {
        f32 dx = m->verts[i].pos[0] - m->center[0], dy = m->verts[i].pos[1] - m->center[1], dz = m->verts[i].pos[2] - m->center[2];
        max_r2 = f32_max(max_r2, dx * dx + dy * dy + dz * dz);
    }
    m->radius = draw_f32_sqrt(max_r2);
    m->inv_radius = 1.0f / f32_max(VIS_EPS, m->radius);
    n3d_finalize_objects(m);
}

/* ---- Exact Per-Pixel Object Picking ---- */

static inline i32 n3d_pick_clip_near(const N3dVec3 in[N3D_TRI_V_N], f32 dist, N3dVec3 out[N3D_PICK_MAX_CLIP]) {
    i32 n = 0;
    for (i32 i = 0; i < N3D_TRI_V_N; ++i) {
        N3dVec3 cur = in[i], prv = in[(i + 2) % N3D_TRI_V_N];
        f32 dc = (dist - cur.z) - N3D_NEAR_CLIP, dp = (dist - prv.z) - N3D_NEAR_CLIP;
        if ((dc >= 0.0f) != (dp >= 0.0f) && n < N3D_PICK_MAX_CLIP) {
            f32 t = (f32_abs(dc - dp) > VIS_EPS) ? f32_clamp(0.0f, -dp / (dc - dp), 1.0f) : 0.0f;
            out[n++] = n3d_v3(prv.x + (cur.x - prv.x) * t, prv.y + (cur.y - prv.y) * t, prv.z + (cur.z - prv.z) * t);
        }
        if (dc >= 0.0f && n < N3D_PICK_MAX_CLIP) out[n++] = cur;
    }
    return n;
}

static inline void n3d_pick_seg_test(f32 qx, f32 qy, f32 ax, f32 ay, f32 iza, f32 bx, f32 by, f32 izb,
                                     f32 rad, f32 rad2, N3dObjH obj_h, f32 *best_iz, N3dObjH *best_obj) {
    if (qx < f32_min(ax, bx) - rad || qx > f32_max(ax, bx) + rad ||
        qy < f32_min(ay, by) - rad || qy > f32_max(ay, by) + rad) return;
    f32 abx = bx - ax, aby = by - ay, len2 = abx * abx + aby * aby;
    f32 u = (len2 > VIS_EPS) ? f32_clamp(0.0f, ((qx - ax) * abx + (qy - ay) * aby) / len2, 1.0f) : 0.0f;
    f32 dx = qx - (ax + abx * u), dy = qy - (ay + aby * u);
    if (dx * dx + dy * dy <= rad2) {
        f32 iz_hit = iza + (izb - iza) * u;
        if (iz_hit > *best_iz) {
            *best_iz = iz_hit;
            *best_obj = obj_h;
        }
    }
}

static inline void n3d_pick_test_tri(N3dVec3 p0, N3dVec3 p1, N3dVec3 p2, const Note3dRenderOpts *opt,
                                     f32 focal, f32 hw, f32 hh, f32 qx, f32 qy, N3dObjH obj_h,
                                     f32 *best_iz, N3dObjH *best_obj) {
    f32 iz[N3D_TRI_V_N] = { 1.0f / (opt->dist - p0.z), 1.0f / (opt->dist - p1.z), 1.0f / (opt->dist - p2.z) };
    f32 sx[N3D_TRI_V_N] = { hw + (p0.x + opt->pan_x) * focal * iz[0],
                            hw + (p1.x + opt->pan_x) * focal * iz[1],
                            hw + (p2.x + opt->pan_x) * focal * iz[2] };
    f32 sy[N3D_TRI_V_N] = { hh - (p0.y + opt->pan_y) * focal * iz[0],
                            hh - (p1.y + opt->pan_y) * focal * iz[1],
                            hh - (p2.y + opt->pan_y) * focal * iz[2] };
    if (opt->mode == N3D_SHADE_WIRE) {
        f32 r2 = N3D_PICK_WIRE_RAD * N3D_PICK_WIRE_RAD;
        n3d_pick_seg_test(qx, qy, sx[0], sy[0], iz[0], sx[1], sy[1], iz[1], N3D_PICK_WIRE_RAD, r2, obj_h, best_iz, best_obj);
        n3d_pick_seg_test(qx, qy, sx[1], sy[1], iz[1], sx[2], sy[2], iz[2], N3D_PICK_WIRE_RAD, r2, obj_h, best_iz, best_obj);
        n3d_pick_seg_test(qx, qy, sx[2], sy[2], iz[2], sx[0], sy[0], iz[0], N3D_PICK_WIRE_RAD, r2, obj_h, best_iz, best_obj);
        return;
    }
    if (qx < f32_min(sx[0], f32_min(sx[1], sx[2])) || qx > f32_max(sx[0], f32_max(sx[1], sx[2])) ||
        qy < f32_min(sy[0], f32_min(sy[1], sy[2])) || qy > f32_max(sy[0], f32_max(sy[1], sy[2]))) return;
    f32 area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sy[1] - sy[0]) * (sx[2] - sx[0]);
    if (f32_abs(area) < VIS_EPS) return;
    f32 sign = (area > 0.0f) ? -1.0f : 1.0f;
    f32 e0 = ((sx[2] - sx[1]) * (qy - sy[1]) - (sy[2] - sy[1]) * (qx - sx[1])) * sign;
    f32 e1 = ((sx[0] - sx[2]) * (qy - sy[2]) - (sy[0] - sy[2]) * (qx - sx[2])) * sign;
    f32 e2 = ((sx[1] - sx[0]) * (qy - sy[0]) - (sy[1] - sy[0]) * (qx - sx[0])) * sign;
    if (e0 <= 0.0f && e1 <= 0.0f && e2 <= 0.0f) {
        f32 inv_a = 1.0f / ((area > 0.0f) ? -area : area);
        f32 iz_hit = (e0 * iz[0] + e1 * iz[1] + e2 * iz[2]) * inv_a;
        if (iz_hit > *best_iz) {
            *best_iz = iz_hit;
            *best_obj = obj_h;
        }
    }
}

static inline N3dObjH note_3d_pick_object(const Note3dMesh *m, const Note3dRenderOpts *opt,
                                          i32 rw, i32 rh, i32 px, i32 py) {
    if (!m || !opt || m->vert_count <= 0 || m->tri_count <= 0 || m->obj_count <= 0) return n3d_obj_h_nil();
    if (rw <= 0 || rh <= 0 || px < 0 || px >= rw || py < 0 || py >= rh) return n3d_obj_h_nil();
    N3dVec3 *vpos = (N3dVec3 *)os_mem_alloc((usize)(m->vert_count + 1) * sizeof(N3dVec3));
    if (!vpos) return n3d_obj_h_nil();

    f32 sy = 0.0f, cy = 1.0f, sp = 0.0f, cp = 1.0f;
    vis_sincos(opt->yaw, &sy, &cy);
    vis_sincos(opt->pitch, &sp, &cp);
    for (i32 i = 1; i <= m->vert_count; ++i) {
        const f32 *p = m->verts[i].pos;
        N3dVec3 np = n3d_v3((p[0] - m->center[0]) * m->inv_radius - opt->target[0],
                            (p[1] - m->center[1]) * m->inv_radius - opt->target[1],
                            (p[2] - m->center[2]) * m->inv_radius - opt->target[2]);
        vpos[i] = n3d_rot_cam(np, sy, cy, sp, cp);
    }

    f32 focal = (f32)i32_min(rw, rh) * N3D_FOV_SCALE;
    f32 hw = (f32)rw * VIS_ROUND_HALF, hh = (f32)rh * VIS_ROUND_HALF;
    f32 qx = (f32)px + VIS_ROUND_HALF, qy = (f32)py + VIS_ROUND_HALF;
    f32 best_iz = 0.0f;
    N3dObjH best_obj = n3d_obj_h_nil();

    for (i32 i = 0; i < m->tri_count; ++i) {
        const Note3dTri *t = &m->tris[i];
        if (!BASE_HANDLE_VALID_IN(t->i0, m->vert_count) || !BASE_HANDLE_VALID_IN(t->i1, m->vert_count) ||
            !BASE_HANDLE_VALID_IN(t->i2, m->vert_count)) continue;
        N3dObjH oh = BASE_HANDLE_VALID_IN(t->obj_h, m->obj_count) ? t->obj_h : n3d_obj_h_nil();
        N3dVec3 a = vpos[t->i0.v], b = vpos[t->i1.v], c = vpos[t->i2.v];
        f32 za = opt->dist - a.z, zb = opt->dist - b.z, zc = opt->dist - c.z;
        if (za >= N3D_NEAR_CLIP && zb >= N3D_NEAR_CLIP && zc >= N3D_NEAR_CLIP) {
            n3d_pick_test_tri(a, b, c, opt, focal, hw, hh, qx, qy, oh, &best_iz, &best_obj);
            continue;
        }
        if (za < N3D_NEAR_CLIP && zb < N3D_NEAR_CLIP && zc < N3D_NEAR_CLIP) continue;
        N3dVec3 tri_in[N3D_TRI_V_N] = { a, b, c }, clipped[N3D_PICK_MAX_CLIP];
        i32 n = n3d_pick_clip_near(tri_in, opt->dist, clipped);
        for (i32 k = 1; k + 1 < n; ++k) {
            n3d_pick_test_tri(clipped[0], clipped[k], clipped[k + 1], opt, focal, hw, hh, qx, qy, oh, &best_iz, &best_obj);
        }
    }
    os_mem_free(vpos);
    return best_obj;
}
