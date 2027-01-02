#pragma once

/*
 * app/note_unity_parse.h — UnityYAML Scene/Prefab Hierarchy, Component & .mat Material Parser (Pure C11).
 *
 * Included by app/note_unity_view.h (and directly by unit tests).
 * Zero libc/POSIX headers, zero recursion, Win64 -Wstack-usage=4096 safe,
 * typed handle UnityObjH (zero-is-empty, slot 0 = nil sentinel).
 */

#include "app/note_unity_meta.h"

enum {
    NUV_MAX_OBJS        = 4095,
    NUV_MAX_COMPS       = 8192,
    NUV_MAX_MAT_PROPS   = 96,
    NUV_MAX_GEN_PROPS   = 256,
    NUV_INIT_OBJ_CAP    = 32,
    NUV_INIT_COMP_CAP   = 64,
    NUV_GROW_FACTOR     = 2,
    NUV_NAME_CAP        = 64,
    NUV_VAL_CAP         = 96,
    NUV_STR_CAP         = 256,
    NUV_MAX_SCAN_LINES  = 65536,
    NUV_VEC3_N          = 3,
    NUV_VEC4_N          = 4,
    NUV_VEC2_N          = 2,
    NUV_CYCLE_GUARD     = 64,
    NUV_CID_GAMEOBJECT  = 1,
    NUV_CID_TRANSFORM   = 4,
    NUV_CID_MATERIAL    = 21,
    NUV_CID_MONOBEHAV   = 114,
    NUV_CID_RECTTF      = 224,
    NUV_FID_HT_CAP      = 8192,
    NUV_FID_HT_MASK     = 8191,
};

typedef u8 UnityViewMode;
enum {
    UVM_NONE      = 0,
    UVM_HIERARCHY = 1,
    UVM_MATERIAL  = 2,
    UVM_GENERIC   = 3,
};

typedef u8 UnityMatSec;
enum {
    UMSEC_NONE   = 0,
    UMSEC_TEX    = 1,
    UMSEC_FLOATS = 2,
    UMSEC_COLORS = 3,
};

typedef struct {
    i64       file_id;
    i64       line_no;
    i32       class_id;
    i32       layer;
    b32       is_active;
    b32       is_rect_tf;
    b32       expanded;
    char      name[NUV_NAME_CAP];
    char      tag[NUV_NAME_CAP];
    char      asset_guid[NUM_GUID_LEN + 1];
    i64       go_file_id;
    i64       father_tf_id;
    UnityObjH parent_go;
    UnityObjH first_child;
    UnityObjH last_child;
    UnityObjH next_sibling;
    UnityObjH tf_obj;
    i32       comp_first;
    i32       comp_last;
    i32       comp_count;
    i32       child_count;
    f32       pos[NUV_VEC3_N];
    f32       rot[NUV_VEC4_N];
    f32       scale[NUV_VEC3_N];
} UnitySceneObj;

typedef struct {
    UnityObjH comp_obj;
    i32       next_idx;
} UnityCompRef;

typedef struct {
    char name[NUV_NAME_CAP];
    f32  rgba[NUV_VEC4_N];
    i64  line_no;
} UnityMatColor;

typedef struct {
    char name[NUV_NAME_CAP];
    f32  val;
    i64  line_no;
} UnityMatFloat;

typedef struct {
    char name[NUV_NAME_CAP];
    char guid[NUM_GUID_LEN + 1];
    i64  file_id;
    f32  scale[NUV_VEC2_N];
    f32  offset[NUV_VEC2_N];
    i64  line_no;
} UnityMatTex;

typedef struct {
    char          name[NUV_NAME_CAP];
    char          shader_guid[NUM_GUID_LEN + 1];
    i64           shader_file_id;
    char          keywords[NUV_STR_CAP];
    i32           render_queue;
    i64           mat_line_no;
    UnityMatColor colors[NUV_MAX_MAT_PROPS];
    i32           color_count;
    UnityMatFloat floats[NUV_MAX_MAT_PROPS];
    i32           float_count;
    UnityMatTex   texs[NUV_MAX_MAT_PROPS];
    i32           tex_count;
} UnityMatData;

typedef struct {
    UnityObjH owner_obj;
    i64       line_no;
    char      key[NUV_NAME_CAP];
    char      val[NUV_VAL_CAP];
    char      guid[NUM_GUID_LEN + 1];
} UnityGenericProp;

typedef struct {
    u64               parsed_edit_gen;
    i64               parsed_bytes;
    u64               parsed_path_hash;
    b32               parsed_ok;
    UnityViewMode     mode;
    UnitySceneObj    *objs;       /* slot 0 = nil sentinel, 1..obj_count = real objects */
    i32               obj_count;
    i32               obj_cap;
    UnityCompRef     *comps;
    i32               comp_count;
    i32               comp_cap;
    UnityObjH        *roots;
    i32               root_count;
    i32               root_cap;
    i32               go_count;
    UnityMatData     *mat;
    UnityGenericProp *gprops;
    i32               gprop_count;
    i32               gprop_cap;
    TextBox           filter_box;
    b32               filter_focused;
    i32               scroll_y;
    i32               detail_scroll_y;
    UnityObjH         selected_obj;
    u64               ram_bytes;
} NoteUnityView;

/* ---- Allocation & RAM Accounting Helpers ---- */

static void nuv_recompute_ram(NoteUnityView *uv) {
    if (!uv) return;
    u64 b = (u64)sizeof(NoteUnityView);
    if (uv->objs && uv->obj_cap > 0) b += (u64)uv->obj_cap * (u64)sizeof(UnitySceneObj);
    if (uv->comps && uv->comp_cap > 0) b += (u64)uv->comp_cap * (u64)sizeof(UnityCompRef);
    if (uv->roots && uv->root_cap > 0) b += (u64)uv->root_cap * (u64)sizeof(UnityObjH);
    if (uv->mat) b += (u64)sizeof(UnityMatData);
    if (uv->gprops && uv->gprop_cap > 0) b += (u64)uv->gprop_cap * (u64)sizeof(UnityGenericProp);
    uv->ram_bytes = b;
}

static void note_unity_view_reset_data(NoteUnityView *uv) {
    if (!uv) return;
    uv->obj_count = 0;
    uv->comp_count = 0;
    uv->root_count = 0;
    uv->go_count = 0;
    uv->gprop_count = 0;
    uv->mode = UVM_NONE;
    uv->selected_obj = unity_obj_h_nil();
    if (uv->mat) {
        os_mem_free(uv->mat);
        uv->mat = 0;
    }
    nuv_recompute_ram(uv);
}

static void note_unity_view_destroy(NoteUnityView *uv) {
    if (!uv) return;
    os_mem_free(uv->objs);
    os_mem_free(uv->comps);
    os_mem_free(uv->roots);
    os_mem_free(uv->mat);
    os_mem_free(uv->gprops);
    os_mem_free(uv);
}

static UnityObjH nuv_add_obj(NoteUnityView *uv, i32 class_id, i64 file_id, i64 line_no) {
    if (!uv || uv->obj_count >= NUV_MAX_OBJS) return unity_obj_h_nil();
    i32 need = uv->obj_count + 2;
    if (need > uv->obj_cap) {
        i32 ncap = (uv->obj_cap > 0) ? (uv->obj_cap * NUV_GROW_FACTOR) : NUV_INIT_OBJ_CAP;
        if (ncap < need) ncap = need;
        if (ncap > NUV_MAX_OBJS + 1) ncap = NUV_MAX_OBJS + 1;
        UnitySceneObj *no = (UnitySceneObj *)os_mem_realloc(uv->objs, (usize)ncap * sizeof(UnitySceneObj));
        if (!no) return unity_obj_h_nil();
        if (uv->obj_cap == 0) mem_zero(&no[0], sizeof(UnitySceneObj));
        uv->objs = no;
        uv->obj_cap = ncap;
    }
    i32 sv = ++uv->obj_count;
    UnitySceneObj *o = &uv->objs[sv];
    mem_zero(o, sizeof(*o));
    o->file_id = file_id;
    o->line_no = line_no;
    o->class_id = class_id;
    o->is_active = 1;
    o->expanded = 1;
    o->is_rect_tf = (class_id == NUV_CID_RECTTF) ? 1 : 0;
    o->comp_first = IDX_NONE;
    o->comp_last = IDX_NONE;
    o->rot[NUV_VEC3_N] = 1.0f;
    o->scale[0] = 1.0f;
    o->scale[1] = 1.0f;
    o->scale[2] = 1.0f;
    return (UnityObjH){ (u16)sv };
}

static void nuv_attach_comp(NoteUnityView *uv, UnityObjH go_h, UnityObjH comp_h) {
    if (!uv || unity_obj_h_is_nil(go_h) || unity_obj_h_is_nil(comp_h)) return;
    if (uv->comp_count >= NUV_MAX_COMPS) return;
    if (uv->comp_count + 1 > uv->comp_cap) {
        i32 ncap = (uv->comp_cap > 0) ? (uv->comp_cap * NUV_GROW_FACTOR) : NUV_INIT_COMP_CAP;
        if (ncap > NUV_MAX_COMPS) ncap = NUV_MAX_COMPS;
        UnityCompRef *nc = (UnityCompRef *)os_mem_realloc(uv->comps, (usize)ncap * sizeof(UnityCompRef));
        if (!nc) return;
        uv->comps = nc;
        uv->comp_cap = ncap;
    }
    i32 idx = uv->comp_count++;
    uv->comps[idx].comp_obj = comp_h;
    uv->comps[idx].next_idx = IDX_NONE;
    UnitySceneObj *go = &uv->objs[go_h.v];
    if (go->comp_first == IDX_NONE) {
        go->comp_first = idx;
        go->comp_last = idx;
    } else {
        uv->comps[go->comp_last].next_idx = idx;
        go->comp_last = idx;
    }
    go->comp_count++;
}

static void nuv_push_root(NoteUnityView *uv, UnityObjH go_h) {
    if (!uv || unity_obj_h_is_nil(go_h)) return;
    if (uv->root_count + 1 > uv->root_cap) {
        i32 ncap = (uv->root_cap > 0) ? (uv->root_cap * NUV_GROW_FACTOR) : NUV_INIT_OBJ_CAP;
        UnityObjH *nr = (UnityObjH *)os_mem_realloc(uv->roots, (usize)ncap * sizeof(UnityObjH));
        if (!nr) return;
        uv->roots = nr;
        uv->root_cap = ncap;
    }
    uv->roots[uv->root_count++] = go_h;
}

static void nuv_push_gprop(NoteUnityView *uv, UnityObjH owner, i64 line_no, Str key, Str val, Str guid) {
    if (!uv || uv->gprop_count >= NUV_MAX_GEN_PROPS) return;
    if (uv->gprop_count + 1 > uv->gprop_cap) {
        i32 ncap = (uv->gprop_cap > 0) ? (uv->gprop_cap * NUV_GROW_FACTOR) : NUV_INIT_OBJ_CAP;
        if (ncap > NUV_MAX_GEN_PROPS) ncap = NUV_MAX_GEN_PROPS;
        UnityGenericProp *ng = (UnityGenericProp *)os_mem_realloc(
            uv->gprops, (usize)ncap * sizeof(UnityGenericProp));
        if (!ng) return;
        uv->gprops = ng;
        uv->gprop_cap = ncap;
    }
    UnityGenericProp *gp = &uv->gprops[uv->gprop_count++];
    mem_zero(gp, sizeof(*gp));
    gp->owner_obj = owner;
    gp->line_no = line_no;
    cstr_copy(gp->key, NUV_NAME_CAP, key);
    cstr_copy(gp->val, NUV_VAL_CAP, val);
    if (guid.len == NUM_GUID_LEN) cstr_copy(gp->guid, NUM_GUID_LEN + 1, guid);
}

/* ---- Inline YAML Field Extractors ---- */

static Str nuv_unquote(Str s) {
    s = str_trim(s);
    if (s.len >= 2 && ((s.data[0] == '"' && s.data[s.len - 1] == '"') ||
                       (s.data[0] == '\'' && s.data[s.len - 1] == '\''))) {
        return str_slice(s, 1, s.len - 1);
    }
    return s;
}

static b32 nuv_parse_f32_field(Str flow, Str field_key, f32 *out) {
    isize p = str_find(flow, field_key);
    if (p < 0) return 0;
    p += field_key.len;
    while (p < flow.len && (flow.data[p] == ' ' || flow.data[p] == '\t')) p++;
    isize e = p;
    while (e < flow.len && flow.data[e] != ',' && flow.data[e] != '}' &&
           flow.data[e] != ' ' && flow.data[e] != '\t') e++;
    if (e <= p) return 0;
    f32 v = 0.0f;
    if (!str_parse_f32(str_slice(flow, p, e), &v)) return 0;
    if (out) *out = v;
    return 1;
}

static void nuv_parse_vec2(Str flow, f32 out[NUV_VEC2_N]) {
    (void)nuv_parse_f32_field(flow, STR("x:"), &out[0]);
    (void)nuv_parse_f32_field(flow, STR("y:"), &out[1]);
}

static void nuv_parse_vec3(Str flow, f32 out[NUV_VEC3_N]) {
    (void)nuv_parse_f32_field(flow, STR("x:"), &out[0]);
    (void)nuv_parse_f32_field(flow, STR("y:"), &out[1]);
    (void)nuv_parse_f32_field(flow, STR("z:"), &out[2]);
}

static void nuv_parse_vec4(Str flow, f32 out[NUV_VEC4_N]) {
    (void)nuv_parse_f32_field(flow, STR("x:"), &out[0]);
    (void)nuv_parse_f32_field(flow, STR("y:"), &out[1]);
    (void)nuv_parse_f32_field(flow, STR("z:"), &out[2]);
    (void)nuv_parse_f32_field(flow, STR("w:"), &out[NUV_VEC3_N]);
}

static b32 nuv_parse_rgba(Str flow, f32 out[NUV_VEC4_N]) {
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    out[NUV_VEC3_N] = 1.0f;
    b32 ok = nuv_parse_f32_field(flow, STR("r:"), &out[0]);
    ok |= nuv_parse_f32_field(flow, STR("g:"), &out[1]);
    ok |= nuv_parse_f32_field(flow, STR("b:"), &out[2]);
    (void)nuv_parse_f32_field(flow, STR("a:"), &out[NUV_VEC3_N]);
    return ok;
}

static void nuv_parse_material_line(UnityMatData *mat, Str trimmed, i32 ind, i64 line_no,
                                    UnityMatSec *io_sec, i32 *io_cur_tex) {
    if (!mat || trimmed.len <= 0) return;
    if (str_starts_with(trimmed, STR("m_Name:"))) {
        Str v = nuv_unquote(str_slice(trimmed, (isize)sizeof("m_Name:") - 1, trimmed.len));
        if (v.len > 0) cstr_copy(mat->name, NUV_NAME_CAP, v);
        return;
    }
    if (str_starts_with(trimmed, STR("m_Shader:"))) {
        UnityYamlRef r = {0};
        if (note_unity_parse_ref_str(str_slice(trimmed, (isize)sizeof("m_Shader:") - 1, trimmed.len), &r)) {
            mat->shader_file_id = r.file_id;
            if (r.has_guid) mem_copy(mat->shader_guid, r.guid, NUM_GUID_LEN + 1);
        }
        return;
    }
    if (str_starts_with(trimmed, STR("m_ShaderKeywords:"))) {
        Str v = nuv_unquote(str_slice(trimmed, (isize)sizeof("m_ShaderKeywords:") - 1, trimmed.len));
        if (v.len > 0) cstr_copy(mat->keywords, NUV_STR_CAP, v);
        return;
    }
    if (str_starts_with(trimmed, STR("m_CustomRenderQueue:"))) {
        i64 rq = 0;
        if (num_parse_signed_i64(str_slice(trimmed, (isize)sizeof("m_CustomRenderQueue:") - 1, trimmed.len), &rq)) {
            mat->render_queue = (i32)rq;
        }
        return;
    }
    if (str_starts_with(trimmed, STR("m_TexEnvs:"))) {
        *io_sec = UMSEC_TEX;
        *io_cur_tex = IDX_NONE;
        return;
    }
    if (str_starts_with(trimmed, STR("m_Floats:"))) {
        *io_sec = UMSEC_FLOATS;
        *io_cur_tex = IDX_NONE;
        return;
    }
    if (str_starts_with(trimmed, STR("m_Colors:"))) {
        *io_sec = UMSEC_COLORS;
        *io_cur_tex = IDX_NONE;
        return;
    }
    if (ind <= 2 && str_starts_with(trimmed, STR("m_"))) {
        *io_sec = UMSEC_NONE;
        *io_cur_tex = IDX_NONE;
        return;
    }

    if (*io_sec == UMSEC_TEX) {
        if (str_starts_with(trimmed, STR("- "))) {
            Str rest = str_trim(str_slice(trimmed, 2, trimmed.len));
            isize col = str_find(rest, STR(":"));
            if (col > 0 && mat->tex_count < NUV_MAX_MAT_PROPS) {
                i32 idx = mat->tex_count++;
                UnityMatTex *t = &mat->texs[idx];
                mem_zero(t, sizeof(*t));
                cstr_copy(t->name, NUV_NAME_CAP, str_trim(str_slice(rest, 0, col)));
                t->scale[0] = 1.0f;
                t->scale[1] = 1.0f;
                t->line_no = line_no;
                *io_cur_tex = idx;
            }
        } else if (*io_cur_tex >= 0 && *io_cur_tex < mat->tex_count) {
            UnityMatTex *t = &mat->texs[*io_cur_tex];
            if (str_starts_with(trimmed, STR("m_Texture:"))) {
                UnityYamlRef r = {0};
                if (note_unity_parse_ref_str(str_slice(trimmed, (isize)sizeof("m_Texture:") - 1, trimmed.len), &r)) {
                    t->file_id = r.file_id;
                    if (r.has_guid) mem_copy(t->guid, r.guid, NUM_GUID_LEN + 1);
                }
            } else if (str_starts_with(trimmed, STR("m_Scale:"))) {
                nuv_parse_vec2(str_slice(trimmed, (isize)sizeof("m_Scale:") - 1, trimmed.len), t->scale);
            } else if (str_starts_with(trimmed, STR("m_Offset:"))) {
                nuv_parse_vec2(str_slice(trimmed, (isize)sizeof("m_Offset:") - 1, trimmed.len), t->offset);
            }
        }
    } else if (*io_sec == UMSEC_FLOATS && str_starts_with(trimmed, STR("- "))) {
        Str rest = str_trim(str_slice(trimmed, 2, trimmed.len));
        isize col = str_find(rest, STR(":"));
        if (col > 0 && mat->float_count < NUV_MAX_MAT_PROPS) {
            f32 fv = 0.0f;
            if (str_parse_f32(str_trim(str_slice(rest, col + 1, rest.len)), &fv)) {
                UnityMatFloat *mf = &mat->floats[mat->float_count++];
                mem_zero(mf, sizeof(*mf));
                cstr_copy(mf->name, NUV_NAME_CAP, str_trim(str_slice(rest, 0, col)));
                mf->val = fv;
                mf->line_no = line_no;
            }
        }
    } else if (*io_sec == UMSEC_COLORS && str_starts_with(trimmed, STR("- "))) {
        Str rest = str_trim(str_slice(trimmed, 2, trimmed.len));
        isize col = str_find(rest, STR(":"));
        if (col > 0 && mat->color_count < NUV_MAX_MAT_PROPS) {
            f32 rgba_v[NUV_VEC4_N];
            if (nuv_parse_rgba(str_slice(rest, col + 1, rest.len), rgba_v)) {
                UnityMatColor *mc = &mat->colors[mat->color_count++];
                mem_zero(mc, sizeof(*mc));
                cstr_copy(mc->name, NUV_NAME_CAP, str_trim(str_slice(rest, 0, col)));
                mem_copy(mc->rgba, rgba_v, sizeof(rgba_v));
                mc->line_no = line_no;
            }
        }
    }
}

/* ---- FileID -> UnityObjH Scratch Hash Map & Hierarchy Linker ---- */

typedef struct {
    i64       file_id;
    UnityObjH handle;
} NuvFidSlot;

static void nuv_fid_insert(NuvFidSlot *ht, i64 fid, UnityObjH h) {
    if (fid == 0 || unity_obj_h_is_nil(h)) return;
    u64 hash = hash64_bytes(&fid, sizeof(fid));
    u32 idx = (u32)(hash & (u64)NUV_FID_HT_MASK);
    for (i32 p = 0; p < NUV_FID_HT_CAP; ++p) {
        if (unity_obj_h_is_nil(ht[idx].handle) || ht[idx].file_id == fid) {
            ht[idx].file_id = fid;
            ht[idx].handle = h;
            return;
        }
        idx = (idx + 1u) & (u32)NUV_FID_HT_MASK;
    }
}

static UnityObjH nuv_fid_lookup(const NuvFidSlot *ht, i64 fid) {
    if (fid == 0) return unity_obj_h_nil();
    u64 hash = hash64_bytes(&fid, sizeof(fid));
    u32 idx = (u32)(hash & (u64)NUV_FID_HT_MASK);
    for (i32 p = 0; p < NUV_FID_HT_CAP; ++p) {
        if (unity_obj_h_is_nil(ht[idx].handle)) return unity_obj_h_nil();
        if (ht[idx].file_id == fid) return ht[idx].handle;
        idx = (idx + 1u) & (u32)NUV_FID_HT_MASK;
    }
    return unity_obj_h_nil();
}

static b32 nuv_is_ancestor(const NoteUnityView *uv, UnityObjH cand_anc, UnityObjH node) {
    UnityObjH cur = node;
    for (i32 step = 0; step < NUV_CYCLE_GUARD && unity_obj_h_is_valid(cur); ++step) {
        if (unity_obj_h_eq(cur, cand_anc)) return 1;
        cur = uv->objs[cur.v].parent_go;
    }
    return 0;
}

static void nuv_link_hierarchy(NoteUnityView *uv) {
    if (!uv || uv->obj_count <= 0) return;
    ArenaTemp sc = scratch_begin(0, 0);
    NuvFidSlot *ht = arena_push(sc.arena, NuvFidSlot, NUV_FID_HT_CAP);
    for (i32 i = 1; i <= uv->obj_count; ++i) {
        nuv_fid_insert(ht, uv->objs[i].file_id, (UnityObjH){ (u16)i });
    }

    /* Pass 1: Attach Transforms and Components to their owning GameObjects */
    for (i32 i = 1; i <= uv->obj_count; ++i) {
        UnityObjH h = { (u16)i };
        UnitySceneObj *o = &uv->objs[i];
        if (o->class_id == NUV_CID_GAMEOBJECT) {
            uv->go_count++;
            continue;
        }
        if (o->go_file_id == 0) continue;
        UnityObjH go_h = nuv_fid_lookup(ht, o->go_file_id);
        if (unity_obj_h_is_nil(go_h) || uv->objs[go_h.v].class_id != NUV_CID_GAMEOBJECT) continue;
        if (o->class_id == NUV_CID_TRANSFORM || o->class_id == NUV_CID_RECTTF) {
            UnitySceneObj *go = &uv->objs[go_h.v];
            go->tf_obj = h;
            go->is_rect_tf = (o->class_id == NUV_CID_RECTTF) ? 1 : 0;
            mem_copy(go->pos, o->pos, sizeof(go->pos));
            mem_copy(go->rot, o->rot, sizeof(go->rot));
            mem_copy(go->scale, o->scale, sizeof(go->scale));
        }
        nuv_attach_comp(uv, go_h, h);
    }

    /* Pass 2: Link Parent/Child GameObject hierarchy via Transform m_Father */
    for (i32 i = 1; i <= uv->obj_count; ++i) {
        UnitySceneObj *tf = &uv->objs[i];
        if (tf->class_id != NUV_CID_TRANSFORM && tf->class_id != NUV_CID_RECTTF) continue;
        if (tf->go_file_id == 0 || tf->father_tf_id == 0) continue;
        UnityObjH child_go = nuv_fid_lookup(ht, tf->go_file_id);
        UnityObjH father_tf = nuv_fid_lookup(ht, tf->father_tf_id);
        if (unity_obj_h_is_nil(child_go) || unity_obj_h_is_nil(father_tf)) continue;
        UnityObjH parent_go = nuv_fid_lookup(ht, uv->objs[father_tf.v].go_file_id);
        if (unity_obj_h_is_nil(parent_go) || unity_obj_h_eq(parent_go, child_go)) continue;
        if (nuv_is_ancestor(uv, child_go, parent_go)) continue;

        UnitySceneObj *cg = &uv->objs[child_go.v];
        UnitySceneObj *pg = &uv->objs[parent_go.v];
        cg->parent_go = parent_go;
        if (unity_obj_h_is_nil(pg->first_child)) {
            pg->first_child = child_go;
            pg->last_child = child_go;
        } else {
            uv->objs[pg->last_child.v].next_sibling = child_go;
            pg->last_child = child_go;
        }
        pg->child_count++;
    }

    /* Pass 3: Collect root GameObjects in document order */
    for (i32 i = 1; i <= uv->obj_count; ++i) {
        if (uv->objs[i].class_id == NUV_CID_GAMEOBJECT && unity_obj_h_is_nil(uv->objs[i].parent_go)) {
            nuv_push_root(uv, (UnityObjH){ (u16)i });
        }
    }
    scratch_end(sc);
}

/* ---- Main Single-Pass Bounded Document Parser ---- */

static void note_unity_parse_doc(NoteUnityView *uv, const NoteDoc *doc, Str path) {
    if (!uv || !doc) return;
    note_unity_view_reset_data(uv);

    b32 path_is_mat = (path.len > 0 && str_ends_with_nocase(path, STR(".mat"))) ? 1 : 0;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    i64 total = i64_min(doc_total_lines(doc), (i64)NUV_MAX_SCAN_LINES);

    UnityObjH cur_h = unity_obj_h_nil();
    UnityMatSec mat_sec = UMSEC_NONE;
    i32 cur_tex = IDX_NONE;
    b32 in_mat = 0;

    for (i64 li = 0; li < total; ++li) {
        i64 lread = doc_read_line(doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        if (lread <= 0) continue;
        Str line = str_make(lbuf, (isize)lread);

        if (lbuf[0] == '-') {
            i32 cid = 0;
            i64 fid = 0;
            if (note_unity_parse_doc_header_line(line, &cid, &fid)) {
                cur_h = nuv_add_obj(uv, cid, fid, li);
                in_mat = (cid == NUV_CID_MATERIAL) ? 1 : 0;
                mat_sec = UMSEC_NONE;
                cur_tex = IDX_NONE;
                if (in_mat && !uv->mat) {
                    uv->mat = (UnityMatData *)os_mem_calloc(1, sizeof(UnityMatData));
                    if (uv->mat) {
                        uv->mat->render_queue = IDX_NONE;
                        uv->mat->mat_line_no = li;
                    }
                }
                continue;
            }
        }

        i32 ind = 0;
        while ((isize)ind < line.len && (line.data[ind] == ' ' || line.data[ind] == '\t')) ind++;
        Str tr = str_trim(str_slice(line, ind, line.len));
        if (tr.len <= 0 || tr.data[0] == '#') continue;

        if (in_mat && uv->mat) {
            nuv_parse_material_line(uv->mat, tr, ind, li, &mat_sec, &cur_tex);
        }

        if (unity_obj_h_is_nil(cur_h)) {
            if (path_is_mat && !uv->mat && str_starts_with(tr, STR("Material:"))) {
                in_mat = 1;
                uv->mat = (UnityMatData *)os_mem_calloc(1, sizeof(UnityMatData));
                if (uv->mat) {
                    uv->mat->render_queue = IDX_NONE;
                    uv->mat->mat_line_no = li;
                }
            }
            continue;
        }

        UnitySceneObj *o = &uv->objs[cur_h.v];
        if (str_starts_with(tr, STR("m_Name:"))) {
            Str v = nuv_unquote(str_slice(tr, (isize)sizeof("m_Name:") - 1, tr.len));
            if (v.len > 0 && !o->name[0]) cstr_copy(o->name, NUV_NAME_CAP, v);
        } else if (o->class_id == NUV_CID_GAMEOBJECT) {
            if (str_starts_with(tr, STR("m_IsActive:"))) {
                i64 act = 1;
                if (num_parse_signed_i64(str_slice(tr, (isize)sizeof("m_IsActive:") - 1, tr.len), &act)) {
                    o->is_active = (act != 0) ? 1 : 0;
                }
            } else if (str_starts_with(tr, STR("m_Layer:"))) {
                i64 lyr = 0;
                if (num_parse_signed_i64(str_slice(tr, (isize)sizeof("m_Layer:") - 1, tr.len), &lyr)) {
                    o->layer = (i32)lyr;
                }
            } else if (str_starts_with(tr, STR("m_TagString:"))) {
                Str v = nuv_unquote(str_slice(tr, (isize)sizeof("m_TagString:") - 1, tr.len));
                cstr_copy(o->tag, NUV_NAME_CAP, v);
            }
        } else if (o->class_id == NUV_CID_TRANSFORM || o->class_id == NUV_CID_RECTTF) {
            if (str_starts_with(tr, STR("m_GameObject:"))) {
                UnityYamlRef r = {0};
                if (note_unity_parse_ref_str(str_slice(tr, (isize)sizeof("m_GameObject:") - 1, tr.len), &r)) {
                    o->go_file_id = r.file_id;
                }
            } else if (str_starts_with(tr, STR("m_Father:"))) {
                UnityYamlRef r = {0};
                if (note_unity_parse_ref_str(str_slice(tr, (isize)sizeof("m_Father:") - 1, tr.len), &r)) {
                    o->father_tf_id = r.file_id;
                }
            } else if (str_starts_with(tr, STR("m_LocalPosition:"))) {
                nuv_parse_vec3(str_slice(tr, (isize)sizeof("m_LocalPosition:") - 1, tr.len), o->pos);
            } else if (str_starts_with(tr, STR("m_LocalRotation:"))) {
                nuv_parse_vec4(str_slice(tr, (isize)sizeof("m_LocalRotation:") - 1, tr.len), o->rot);
            } else if (str_starts_with(tr, STR("m_LocalScale:"))) {
                nuv_parse_vec3(str_slice(tr, (isize)sizeof("m_LocalScale:") - 1, tr.len), o->scale);
            }
        } else {
            if (str_starts_with(tr, STR("m_GameObject:"))) {
                UnityYamlRef r = {0};
                if (note_unity_parse_ref_str(str_slice(tr, (isize)sizeof("m_GameObject:") - 1, tr.len), &r)) {
                    o->go_file_id = r.file_id;
                }
            } else if (str_starts_with(tr, STR("m_Script:")) || str_starts_with(tr, STR("m_Mesh:")) ||
                       str_starts_with(tr, STR("m_Material:")) || str_starts_with(tr, STR("m_Shader:")) ||
                       str_starts_with(tr, STR("m_Sprite:")) || str_starts_with(tr, STR("m_Controller:"))) {
                isize col = str_find(tr, STR(":"));
                UnityYamlRef r = {0};
                if (col > 0 && note_unity_parse_ref_str(str_slice(tr, col + 1, tr.len), &r) && r.has_guid &&
                    !o->asset_guid[0]) {
                    mem_copy(o->asset_guid, r.guid, NUM_GUID_LEN + 1);
                }
            }
        }

        /* Record concise top-level properties for generic asset mode */
        if (ind == 2 && !in_mat && uv->gprop_count < NUV_MAX_GEN_PROPS) {
            isize col = str_find(tr, STR(":"));
            if (col > 0 && col + 1 < tr.len) {
                Str k = str_trim(str_slice(tr, 0, col));
                Str v = str_trim(str_slice(tr, col + 1, tr.len));
                if (k.len > 0 && v.len > 0 && !str_eq(k, STR("m_ObjectHideFlags")) &&
                    !str_eq(k, STR("serializedVersion"))) {
                    UnityYamlRef r = {0};
                    Str g = STR_EMPTY;
                    if (note_unity_parse_ref_str(v, &r) && r.has_guid) {
                        g = str_make(r.guid, NUM_GUID_LEN);
                    }
                    nuv_push_gprop(uv, cur_h, li, k, v, g);
                }
            }
        }
    }

    scratch_end(sc);
    nuv_link_hierarchy(uv);

    if (uv->mat && (path_is_mat || uv->go_count == 0)) {
        uv->mode = UVM_MATERIAL;
    } else if (uv->go_count > 0) {
        uv->mode = UVM_HIERARCHY;
        if (uv->root_count > 0) uv->selected_obj = uv->roots[0];
    } else {
        uv->mode = UVM_GENERIC;
        if (uv->obj_count > 0) uv->selected_obj = (UnityObjH){ 1u };
    }

    uv->parsed_edit_gen = doc->edit_gen;
    uv->parsed_bytes = doc->total_bytes;
    uv->parsed_path_hash = (path.len > 0) ? hash64_str(path) : 0u;
    uv->parsed_ok = 1;
    nuv_recompute_ram(uv);
}
