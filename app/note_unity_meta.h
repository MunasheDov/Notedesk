#pragma once

/*
 * app/note_unity_meta.h — Lazy Unity Project .meta GUID Index, ClassID Table,
 *                         YAML Ref Parser & Log Stacktrace Resolver (Pure C11).
 *
 * Included by app/note_views.c before note_editor_view.h / note_links.h and note_unity_view.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, typed handle UnityMetaH (zero-is-empty).
 */

#include "app/note_ui.h"
#include "app/note_v3_ext.h"

#define NOTE_UNITY_META_INCLUDED 1

enum {
    NUM_GUID_LEN          = 32,
    NUM_MAX_ENTRIES       = 8191,
    NUM_INIT_CAP          = 64,
    NUM_GROW_FACTOR       = 2,
    NUM_HASH_CAP          = 16384,
    NUM_HASH_MASK         = 16383,
    NUM_REL_CAP           = 256,
    NUM_META_READ_BYTES   = 256,
    NUM_META_EXT_LEN      = 5,
    NUM_MAX_WALK_DEPTH    = 12,
    NUM_MAX_DIR_QUEUE     = 1024,
    NUM_DIR_LIST_CAP      = 512,
    NUM_ROOT_UP_MAX       = 16,
    NUM_FID_SCAN_LINES    = 131072,
    NUM_HDR_MIN_LEN       = 8,
    NUM_FID_KEY_LEN       = 6,
    NUM_GUID_KEY_LEN      = 4,
    NUM_TYPE_KEY_LEN      = 4,
    NUM_ENTRY_PAD         = 3,
};

typedef u8 UnityAssetKind;
enum {
    UAK_UNKNOWN  = 0,
    UAK_SCRIPT   = 1,
    UAK_PREFAB   = 2,
    UAK_SCENE    = 3,
    UAK_MATERIAL = 4,
    UAK_SHADER   = 5,
    UAK_TEXTURE  = 6,
    UAK_AUDIO    = 7,
    UAK_MODEL    = 8,
    UAK_ANIM     = 9,
    UAK_ASSET    = 10,
    UAK_FOLDER   = 11,
};

typedef struct {
    i32         class_id;
    const char *name;
} UnityClassEntry;

typedef struct {
    char guid[NUM_GUID_LEN + 1];
    char rel_path[NUM_REL_CAP];
    u8   asset_kind;
    u8   _pad[NUM_ENTRY_PAD];
} UnityMetaEntry;

typedef struct {
    char            project_root[PATH_CAP];
    u64             root_hash;
    b32             scanned;
    UnityMetaEntry *entries;   /* slot 0 = nil sentinel, 1..count = real entries */
    i32             count;
    i32             cap;
    UnityMetaH     *buckets;   /* open-addressed table of NUM_HASH_CAP slots */
    u64             ram_bytes;
} NoteUnityMetaCache;

typedef struct {
    i32  span_s;
    i32  span_e;
    i64  file_id;
    b32  has_file_id;
    b32  has_guid;
    char guid[NUM_GUID_LEN + 1];
    i32  ref_type;
} UnityYamlRef;

typedef struct {
    i32 span_s;
    i32 span_e;
    Str rel_path;
    i64 line;
    i32 col;
} UnityLogFrame;

/* ---- Unity ClassID Lookup Table (Strictly Sorted Ascending by class_id) ---- */

static const UnityClassEntry kUnityClassTable[] = {
    { 1,          "GameObject" },
    { 2,          "Component" },
    { 3,          "LevelGameManager" },
    { 4,          "Transform" },
    { 5,          "TimeManager" },
    { 6,          "GlobalGameManager" },
    { 8,          "Behaviour" },
    { 9,          "GameManager" },
    { 11,         "AudioManager" },
    { 12,         "ParticleAnimator" },
    { 13,         "InputManager" },
    { 18,         "EditorExtension" },
    { 19,         "Physics2DSettings" },
    { 20,         "Camera" },
    { 21,         "Material" },
    { 23,         "MeshRenderer" },
    { 25,         "Renderer" },
    { 28,         "Texture2D" },
    { 29,         "OcclusionCullingSettings" },
    { 30,         "GraphicsSettings" },
    { 33,         "MeshFilter" },
    { 41,         "OcclusionPortal" },
    { 43,         "Mesh" },
    { 45,         "Skybox" },
    { 47,         "QualitySettings" },
    { 48,         "Shader" },
    { 49,         "TextAsset" },
    { 50,         "Rigidbody2D" },
    { 54,         "Rigidbody" },
    { 56,         "Collider" },
    { 58,         "CircleCollider2D" },
    { 59,         "HingeJoint" },
    { 60,         "PolygonCollider2D" },
    { 61,         "BoxCollider2D" },
    { 62,         "PhysicsMaterial2D" },
    { 64,         "MeshCollider" },
    { 65,         "BoxCollider" },
    { 68,         "EdgeCollider2D" },
    { 70,         "CapsuleCollider2D" },
    { 74,         "AnimationClip" },
    { 78,         "TagManager" },
    { 81,         "AudioListener" },
    { 82,         "AudioSource" },
    { 83,         "AudioClip" },
    { 84,         "RenderTexture" },
    { 89,         "Cubemap" },
    { 90,         "Avatar" },
    { 91,         "AnimatorController" },
    { 95,         "Animator" },
    { 96,         "TrailRenderer" },
    { 102,        "TextMesh" },
    { 104,        "RenderSettings" },
    { 108,        "Light" },
    { 111,        "Animation" },
    { 114,        "MonoBehaviour" },
    { 115,        "MonoScript" },
    { 120,        "LineRenderer" },
    { 124,        "Behaviour" },
    { 128,        "Font" },
    { 129,        "PlayerSettings" },
    { 134,        "PhysicMaterial" },
    { 135,        "SphereCollider" },
    { 136,        "CapsuleCollider" },
    { 137,        "SkinnedMeshRenderer" },
    { 142,        "AssetBundle" },
    { 143,        "CharacterController" },
    { 150,        "PreloadData" },
    { 154,        "TerrainCollider" },
    { 157,        "LightmapSettings" },
    { 195,        "NavMeshAgent" },
    { 196,        "NavMeshSettings" },
    { 198,        "ParticleSystem" },
    { 199,        "ParticleSystemRenderer" },
    { 200,        "ShaderVariantCollection" },
    { 205,        "LODGroup" },
    { 208,        "NavMeshObstacle" },
    { 212,        "SpriteRenderer" },
    { 213,        "Sprite" },
    { 218,        "Terrain" },
    { 220,        "LightProbeGroup" },
    { 221,        "AnimatorOverrideController" },
    { 222,        "CanvasRenderer" },
    { 223,        "Canvas" },
    { 224,        "RectTransform" },
    { 225,        "CanvasGroup" },
    { 226,        "BillboardAsset" },
    { 227,        "BillboardRenderer" },
    { 228,        "SpeedTreeWindAsset" },
    { 240,        "AudioMixer" },
    { 241,        "AudioMixerController" },
    { 243,        "AudioMixerGroupController" },
    { 244,        "AudioMixerEffectController" },
    { 258,        "LightProbes" },
    { 319,        "AvatarMask" },
    { 320,        "PlayableDirector" },
    { 328,        "VideoPlayer" },
    { 329,        "VideoClip" },
    { 1001,       "PrefabInstance" },
    { 1101,       "AnimatorStateTransition" },
    { 1102,       "AnimatorState" },
    { 1105,       "HumanTemplate" },
    { 1107,       "AnimatorStateMachine" },
    { 1109,       "AnimatorTransition" },
    { 1113,       "LightmapParameters" },
    { 156049354,  "Grid" },
    { 483693784,  "TilemapRenderer" },
    { 1839735485, "Tilemap" },
    { 1953259897, "TerrainLayer" },
    { 2089858483, "NavMeshAgent" },
};

static Str note_unity_class_name(i32 class_id) {
    isize lo = 0;
    isize hi = (isize)countof(kUnityClassTable);
    while (lo < hi) {
        isize mid = lo + (hi - lo) / 2;
        if (kUnityClassTable[mid].class_id == class_id) {
            return str_from_cstr(kUnityClassTable[mid].name);
        }
        if (kUnityClassTable[mid].class_id < class_id) lo = mid + 1;
        else hi = mid;
    }
    return STR_EMPTY;
}

static UnityAssetKind note_unity_classify_asset_path(Str path) {
    if (str_ends_with_nocase(path, STR(".cs"))) return UAK_SCRIPT;
    if (str_ends_with_nocase(path, STR(".prefab"))) return UAK_PREFAB;
    if (str_ends_with_nocase(path, STR(".unity"))) return UAK_SCENE;
    if (str_ends_with_nocase(path, STR(".mat"))) return UAK_MATERIAL;
    if (str_ends_with_nocase(path, STR(".shader")) || str_ends_with_nocase(path, STR(".hlsl")) ||
        str_ends_with_nocase(path, STR(".cginc")) || str_ends_with_nocase(path, STR(".compute")) ||
        str_ends_with_nocase(path, STR(".shadergraph"))) return UAK_SHADER;
    if (str_ends_with_nocase(path, STR(".png")) || str_ends_with_nocase(path, STR(".jpg")) ||
        str_ends_with_nocase(path, STR(".jpeg")) || str_ends_with_nocase(path, STR(".tga")) ||
        str_ends_with_nocase(path, STR(".psd")) || str_ends_with_nocase(path, STR(".exr")) ||
        str_ends_with_nocase(path, STR(".tif")) || str_ends_with_nocase(path, STR(".bmp"))) return UAK_TEXTURE;
    if (str_ends_with_nocase(path, STR(".wav")) || str_ends_with_nocase(path, STR(".ogg")) ||
        str_ends_with_nocase(path, STR(".mp3"))) return UAK_AUDIO;
    if (str_ends_with_nocase(path, STR(".fbx")) || str_ends_with_nocase(path, STR(".obj")) ||
        str_ends_with_nocase(path, STR(".blend")) || str_ends_with_nocase(path, STR(".glb")) ||
        str_ends_with_nocase(path, STR(".gltf"))) return UAK_MODEL;
    if (str_ends_with_nocase(path, STR(".anim")) || str_ends_with_nocase(path, STR(".controller"))) return UAK_ANIM;
    if (str_ends_with_nocase(path, STR(".asset"))) return UAK_ASSET;
    return UAK_UNKNOWN;
}

static Str note_unity_asset_kind_label(u8 kind) {
    switch (kind) {
        case UAK_SCRIPT:   return STR("MonoScript");
        case UAK_PREFAB:   return STR("Prefab");
        case UAK_SCENE:    return STR("Scene");
        case UAK_MATERIAL: return STR("Material");
        case UAK_SHADER:   return STR("Shader");
        case UAK_TEXTURE:  return STR("Texture2D");
        case UAK_AUDIO:    return STR("AudioClip");
        case UAK_MODEL:    return STR("Model");
        case UAK_ANIM:     return STR("Animation");
        case UAK_ASSET:    return STR("Asset");
        case UAK_FOLDER:   return STR("Folder");
        default:           return STR("Asset");
    }
}

/* ---- Unity Project Root Detection ---- */

static inline b32 num_is_sep(u8 c) {
    return (c == '/' || c == '\\') ? 1 : 0;
}

static b32 num_dir_has_subdir(Arena *sc, Str dir, const char *sub) {
    char *probe = arena_push_raw(sc, char, PATH_CAP);
    StrBuf sb = sb_from_buf(probe, PATH_CAP);
    sb_str(&sb, dir);
    if (dir.len > 0 && !num_is_sep(dir.data[dir.len - 1])) sb_char(&sb, '/');
    sb_cstr(&sb, sub);
    b32 is_dir = 0;
    return (os_fs_stat(probe, 0, 0, &is_dir) && is_dir) ? 1 : 0;
}

static b32 note_unity_find_project_root(Str file_path, char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    out[0] = 0;
    if (!file_path.data || file_path.len <= 0) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *cur = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_copy(cur, PATH_CAP, file_path);
    isize len = cstr_len(cur);
    while (len > 1 && num_is_sep((u8)cur[len - 1])) cur[--len] = 0;

    b32 cur_is_dir = 0;
    if (!os_fs_stat(cur, 0, 0, &cur_is_dir) || !cur_is_dir) {
        isize sep = IDX_NONE;
        for (isize i = len - 1; i >= 0; --i) {
            if (num_is_sep((u8)cur[i])) {
                sep = i;
                break;
            }
        }
        if (sep < 0) {
            scratch_end(sc);
            return 0;
        }
        len = (sep == 0) ? 1 : sep;
        cur[len] = 0;
    }

    char *fallback = arena_push_raw(sc.arena, char, PATH_CAP);
    fallback[0] = 0;

    for (i32 up = 0; up < NUM_ROOT_UP_MAX && len > 0; ++up) {
        Str dir = str_make(cur, len);
        if (num_dir_has_subdir(sc.arena, dir, "Assets")) {
            if (num_dir_has_subdir(sc.arena, dir, "ProjectSettings") ||
                num_dir_has_subdir(sc.arena, dir, "Packages")) {
                cstr_copy(out, cap, dir);
                scratch_end(sc);
                return 1;
            }
            if (!fallback[0]) cstr_copy(fallback, PATH_CAP, dir);
        }
        isize sep = IDX_NONE;
        for (isize i = len - 1; i >= 0; --i) {
            if (num_is_sep((u8)cur[i])) {
                sep = i;
                break;
            }
        }
        if (sep <= 0) break;
        len = sep;
        cur[len] = 0;
    }

    if (fallback[0]) {
        cstr_copy_cstr(out, cap, fallback);
        scratch_end(sc);
        return 1;
    }
    scratch_end(sc);
    return 0;
}

/* ---- Lazy .meta GUID Index (Typed Handle UnityMetaH, Open-Addressed Hash Table) ---- */

static b32 num_normalize_guid32(Str raw, char out_guid[NUM_GUID_LEN + 1]) {
    if (!raw.data || raw.len != NUM_GUID_LEN) return 0;
    for (i32 i = 0; i < NUM_GUID_LEN; ++i) {
        u8 c = raw.data[i];
        if (!ascii_is_xdigit(c)) return 0;
        out_guid[i] = (char)ascii_lower(c);
    }
    out_guid[NUM_GUID_LEN] = 0;
    return 1;
}

static void num_recompute_ram(NoteUnityMetaCache *mc) {
    if (!mc) return;
    u64 bytes = (u64)sizeof(NoteUnityMetaCache);
    if (mc->entries && mc->cap > 0) bytes += (u64)mc->cap * (u64)sizeof(UnityMetaEntry);
    if (mc->buckets) bytes += (u64)NUM_HASH_CAP * (u64)sizeof(UnityMetaH);
    mc->ram_bytes = bytes;
}

static void num_cache_reset(NoteUnityMetaCache *mc) {
    if (!mc) return;
    mc->count = 0;
    mc->scanned = 0;
    mc->project_root[0] = 0;
    mc->root_hash = 0;
    if (mc->buckets) mem_zero(mc->buckets, (usize)NUM_HASH_CAP * sizeof(UnityMetaH));
    num_recompute_ram(mc);
}

static NoteUnityMetaCache *note_unity_meta_ensure(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    if (!v3->unity_meta) {
        NoteUnityMetaCache *mc = (NoteUnityMetaCache *)os_mem_calloc(1, sizeof(NoteUnityMetaCache));
        if (!mc) return 0;
        num_recompute_ram(mc);
        v3->unity_meta = mc;
    }
    return (NoteUnityMetaCache *)v3->unity_meta;
}

static u64 note_unity_meta_ram_bytes(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->unity_meta) return 0;
    const NoteUnityMetaCache *mc = (const NoteUnityMetaCache *)v3->unity_meta;
    return mc->ram_bytes;
}

static UnityMetaH note_unity_meta_lookup_cache_only(const NoteUnityMetaCache *mc, Str guid32) {
    if (!mc || !mc->buckets || !mc->entries || mc->count <= 0) return unity_meta_h_nil();
    char norm[NUM_GUID_LEN + 1];
    if (!num_normalize_guid32(guid32, norm)) return unity_meta_h_nil();
    u64 h = hash64_str(str_make(norm, NUM_GUID_LEN));
    u32 idx = (u32)(h & (u64)NUM_HASH_MASK);
    for (i32 probe = 0; probe < NUM_HASH_CAP; ++probe) {
        UnityMetaH slot = mc->buckets[idx];
        if (unity_meta_h_is_nil(slot)) return unity_meta_h_nil();
        if ((i32)slot.v <= mc->count && mem_eq(mc->entries[slot.v].guid, norm, NUM_GUID_LEN)) {
            return slot;
        }
        idx = (idx + 1u) & (u32)NUM_HASH_MASK;
    }
    return unity_meta_h_nil();
}

static b32 nuv_pool_grow_sentinel(void **io_buf, i32 *io_cap, i32 count, i32 max_items,
                                  i32 init_cap, i32 grow_factor, usize elem_sz) {
    if (count >= max_items) return 0;
    i32 need = count + 2; /* slot 0 sentinel + 1..count+1 */
    if (need <= *io_cap) return 1;
    i32 ncap = (*io_cap > 0) ? (*io_cap * grow_factor) : init_cap;
    if (ncap < need) ncap = need;
    if (ncap > max_items + 1) ncap = max_items + 1;
    void *nb = os_mem_realloc(*io_buf, (usize)ncap * elem_sz);
    if (!nb) return 0;
    if (*io_cap == 0) mem_zero(nb, elem_sz);
    *io_buf = nb;
    *io_cap = ncap;
    return 1;
}

static UnityMetaH note_unity_meta_index_memory_entry(NoteUnityMetaCache *mc, Str guid32, Str rel_path) {
    if (!mc || !rel_path.data || rel_path.len <= 0) return unity_meta_h_nil();
    char norm[NUM_GUID_LEN + 1];
    if (!num_normalize_guid32(guid32, norm)) return unity_meta_h_nil();

    if (!mc->buckets) {
        mc->buckets = (UnityMetaH *)os_mem_calloc(NUM_HASH_CAP, sizeof(UnityMetaH));
        if (!mc->buckets) return unity_meta_h_nil();
    }

    UnityMetaH existing = note_unity_meta_lookup_cache_only(mc, str_make(norm, NUM_GUID_LEN));
    if (unity_meta_h_is_valid(existing)) {
        UnityMetaEntry *e = &mc->entries[existing.v];
        cstr_copy(e->rel_path, NUM_REL_CAP, rel_path);
        e->asset_kind = (u8)note_unity_classify_asset_path(rel_path);
        return existing;
    }

    void *ebuf = mc->entries;
    if (!nuv_pool_grow_sentinel(&ebuf, &mc->cap, mc->count, NUM_MAX_ENTRIES,
                                NUM_INIT_CAP, NUM_GROW_FACTOR, sizeof(UnityMetaEntry))) {
        return unity_meta_h_nil();
    }
    mc->entries = (UnityMetaEntry *)ebuf;

    i32 slot_v = ++mc->count;
    UnityMetaEntry *dst = &mc->entries[slot_v];
    mem_zero(dst, sizeof(*dst));
    mem_copy(dst->guid, norm, NUM_GUID_LEN + 1);
    cstr_copy(dst->rel_path, NUM_REL_CAP, rel_path);
    dst->asset_kind = (u8)note_unity_classify_asset_path(rel_path);

    UnityMetaH mh = { (u16)slot_v };
    u64 h = hash64_str(str_make(norm, NUM_GUID_LEN));
    u32 idx = (u32)(h & (u64)NUM_HASH_MASK);
    for (i32 probe = 0; probe < NUM_HASH_CAP; ++probe) {
        if (unity_meta_h_is_nil(mc->buckets[idx])) {
            mc->buckets[idx] = mh;
            break;
        }
        idx = (idx + 1u) & (u32)NUM_HASH_MASK;
    }
    num_recompute_ram(mc);
    return mh;
}

static b32 note_unity_extract_meta_guid(Str meta_head, char out_guid[NUM_GUID_LEN + 1]) {
    if (!meta_head.data || meta_head.len < NUM_GUID_LEN + NUM_GUID_KEY_LEN + 1) return 0;
    isize pos = 0;
    while (pos < meta_head.len) {
        isize ls = pos;
        while (pos < meta_head.len && meta_head.data[pos] != '\n') pos++;
        isize le = pos;
        if (pos < meta_head.len) pos++;
        while (le > ls && (meta_head.data[le - 1] == '\r' || meta_head.data[le - 1] == ' ' ||
                           meta_head.data[le - 1] == '\t')) le--;
        while (ls < le && (meta_head.data[ls] == ' ' || meta_head.data[ls] == '\t')) ls++;
        Str line = str_slice(meta_head, ls, le);
        if (str_starts_with(line, STR("guid:"))) {
            Str val = str_trim(str_slice(line, NUM_GUID_KEY_LEN + 1, line.len));
            if (val.len >= NUM_GUID_LEN && num_normalize_guid32(str_slice(val, 0, NUM_GUID_LEN), out_guid)) {
                return 1;
            }
        }
    }
    return 0;
}

static b32 num_skip_walk_dir(Str name) {
    return (str_eq(name, STR(".")) || str_eq(name, STR("..")) || str_eq(name, STR(".git")) ||
            str_eq_nocase(name, STR("Library")) || str_eq_nocase(name, STR("Temp")) ||
            str_eq_nocase(name, STR("Obj")) || str_eq_nocase(name, STR("Logs"))) ? 1 : 0;
}

static void note_unity_meta_scan_project(NoteUnityMetaCache *mc, Str project_root) {
    if (!mc || !project_root.data || project_root.len <= 0) return;
    u64 rh = hash64_str(project_root);
    if (mc->scanned && mc->root_hash == rh && str_eq_cstr(project_root, mc->project_root)) return;

    num_cache_reset(mc);
    cstr_copy(mc->project_root, PATH_CAP, project_root);
    mc->root_hash = rh;
    mc->scanned = 1;

    char *q_rel = (char *)os_mem_alloc((usize)NUM_MAX_DIR_QUEUE * (usize)NUM_REL_CAP);
    u8 *q_depth = (u8 *)os_mem_alloc((usize)NUM_MAX_DIR_QUEUE);
    if (!q_rel || !q_depth) {
        os_mem_free(q_rel);
        os_mem_free(q_depth);
        return;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    OS_DirEntry *ents = arena_push_raw(sc.arena, OS_DirEntry, NUM_DIR_LIST_CAP);
    char *abs_dir = arena_push_raw(sc.arena, char, PATH_CAP);
    char *abs_file = arena_push_raw(sc.arena, char, PATH_CAP);
    char *child_rel = arena_push_raw(sc.arena, char, NUM_REL_CAP);

    i32 q_head = 0;
    i32 q_tail = 0;
    static const char *const kRoots[2] = { "Assets", "Packages" };
    for (i32 ri = 0; ri < 2 && q_tail < NUM_MAX_DIR_QUEUE; ++ri) {
        if (num_dir_has_subdir(sc.arena, project_root, kRoots[ri])) {
            cstr_copy_cstr(q_rel + (usize)q_tail * (usize)NUM_REL_CAP, NUM_REL_CAP, kRoots[ri]);
            q_depth[q_tail] = 0u;
            q_tail++;
        }
    }

    while (q_head < q_tail && mc->count < NUM_MAX_ENTRIES) {
        const char *cur_rel = q_rel + (usize)q_head * (usize)NUM_REL_CAP;
        u8 depth = q_depth[q_head];
        q_head++;

        cstr_fmt(abs_dir, PATH_CAP, "%.*s/%s", (i32)project_root.len, project_root.cdata, cur_rel);
        isize n = os_fs_list_dir(abs_dir, ents, NUM_DIR_LIST_CAP);
        for (isize i = 0; i < n && mc->count < NUM_MAX_ENTRIES; ++i) {
            Str nm = str_from_cstr(ents[i].name);
            if (nm.len <= 0 || num_skip_walk_dir(nm)) continue;
            if (ents[i].is_dir) {
                if ((i32)depth + 1 < NUM_MAX_WALK_DEPTH && q_tail < NUM_MAX_DIR_QUEUE) {
                    cstr_fmt(q_rel + (usize)q_tail * (usize)NUM_REL_CAP, NUM_REL_CAP,
                             "%s/%s", cur_rel, ents[i].name);
                    q_depth[q_tail] = (u8)(depth + 1u);
                    q_tail++;
                }
            } else if (nm.len > NUM_META_EXT_LEN && str_ends_with_nocase(nm, STR(".meta"))) {
                cstr_fmt(abs_file, PATH_CAP, "%s/%s", abs_dir, ents[i].name);
                u8 *raw = 0;
                isize raw_len = 0;
                if (os_fs_read_file(abs_file, NUM_META_READ_BYTES, &raw, &raw_len) && raw) {
                    char guid[NUM_GUID_LEN + 1];
                    if (note_unity_extract_meta_guid(str_make(raw, raw_len), guid)) {
                        Str stem = str_slice(nm, 0, nm.len - NUM_META_EXT_LEN);
                        cstr_fmt(child_rel, NUM_REL_CAP, "%s/%.*s", cur_rel, (i32)stem.len, stem.cdata);
                        (void)note_unity_meta_index_memory_entry(mc, str_make(guid, NUM_GUID_LEN),
                                                                 str_from_cstr(child_rel));
                    }
                }
                if (raw) os_mem_free(raw);
            }
        }
    }

    scratch_end(sc);
    os_mem_free(q_rel);
    os_mem_free(q_depth);
    num_recompute_ram(mc);
}

static b32 note_unity_meta_lookup_guid(NoteApp *app, const NoteTab *tab, Str guid32,
                                       char *out_rel, isize rel_cap,
                                       char *out_abs, isize abs_cap, u8 *out_kind) {
    if (out_rel && rel_cap > 0) out_rel[0] = 0;
    if (out_abs && abs_cap > 0) out_abs[0] = 0;
    if (out_kind) *out_kind = UAK_UNKNOWN;
    if (!app || guid32.len != NUM_GUID_LEN) return 0;

    NoteUnityMetaCache *mc = note_unity_meta_ensure(app);
    if (!mc) return 0;

    if (!mc->scanned) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *root = arena_push_raw(sc.arena, char, PATH_CAP);
        b32 ok_root = 0;
        if (tab && !tab->is_scratch && tab->path[0]) {
            ok_root = note_unity_find_project_root(str_from_cstr(tab->path), root, PATH_CAP);
        }
        if (!ok_root && app->last_open_dir[0]) {
            ok_root = note_unity_find_project_root(str_from_cstr(app->last_open_dir), root, PATH_CAP);
        }
        if (ok_root) note_unity_meta_scan_project(mc, str_from_cstr(root));
        scratch_end(sc);
    }

    UnityMetaH mh = note_unity_meta_lookup_cache_only(mc, guid32);
    if (unity_meta_h_is_nil(mh)) return 0;
    const UnityMetaEntry *e = &mc->entries[mh.v];
    if (out_rel && rel_cap > 0) cstr_copy_cstr(out_rel, rel_cap, e->rel_path);
    if (out_abs && abs_cap > 0) {
        if (mc->project_root[0]) cstr_fmt(out_abs, abs_cap, "%s/%s", mc->project_root, e->rel_path);
        else cstr_copy_cstr(out_abs, abs_cap, e->rel_path);
    }
    if (out_kind) *out_kind = e->asset_kind;
    return 1;
}

/* ---- UnityYAML Ref Parser, Local &fileID Scanner & Editor.log Stacktrace Parser ---- */

static b32 num_parse_signed_i64(Str s, i64 *out) {
    s = str_trim(s);
    if (s.len <= 0) return 0;
    b32 neg = (s.data[0] == '-') ? 1 : 0;
    isize p = neg ? 1 : 0;
    if (p >= s.len) return 0;
    for (isize i = p; i < s.len; ++i) {
        if (!ascii_is_digit(s.data[i])) return 0;
    }
    i64 val = 0;
    if (!str_parse_i64(str_slice(s, p, s.len), &val)) return 0;
    if (out) *out = neg ? -val : val;
    return 1;
}

static b32 note_unity_parse_ref_str(Str s, UnityYamlRef *out) {
    if (out) mem_zero(out, sizeof(*out));
    s = str_trim(s);
    if (!s.data || s.len < NUM_FID_KEY_LEN + 2) return 0;

    UnityYamlRef r = {0};
    if (s.data[0] == '{' && s.data[s.len - 1] == '}') {
        Str body = str_slice(s, 1, s.len - 1);
        isize p = 0;
        while (p < body.len) {
            isize seg_s = p;
            while (p < body.len && body.data[p] != ',') p++;
            Str kv = str_trim(str_slice(body, seg_s, p));
            if (p < body.len && body.data[p] == ',') p++;
            isize col = str_find(kv, STR(":"));
            if (col <= 0) continue;
            Str k = str_trim(str_slice(kv, 0, col));
            Str v = str_trim(str_slice(kv, col + 1, kv.len));
            if (str_eq(k, STR("fileID"))) {
                if (num_parse_signed_i64(v, &r.file_id)) r.has_file_id = 1;
            } else if (str_eq(k, STR("guid"))) {
                if (num_normalize_guid32(v, r.guid)) r.has_guid = 1;
            } else if (str_eq(k, STR("type"))) {
                i64 tv = 0;
                if (num_parse_signed_i64(v, &tv)) r.ref_type = (i32)tv;
            }
        }
        if (r.has_guid || (r.has_file_id && r.file_id != 0)) {
            if (out) *out = r;
            return 1;
        }
        return 0;
    }

    if (str_starts_with(s, STR("guid:"))) {
        Str v = str_trim(str_slice(s, NUM_GUID_KEY_LEN + 1, s.len));
        if (v.len >= NUM_GUID_LEN && num_normalize_guid32(str_slice(v, 0, NUM_GUID_LEN), r.guid)) {
            r.has_guid = 1;
            if (out) *out = r;
            return 1;
        }
    }
    return 0;
}

static b32 note_unity_parse_ref_at_col(Str line, i32 byte_col, UnityYamlRef *out) {
    if (out) mem_zero(out, sizeof(*out));
    if (!line.data || line.len <= 0 || byte_col < 0 || (isize)byte_col >= line.len) return 0;

    /* 1. Check {fileID: ..., guid: ..., type: ...} or {fileID: <nonzero>} covering byte_col */
    isize ob = IDX_NONE;
    for (isize i = (isize)byte_col; i >= 0; --i) {
        if (line.data[i] == '}') {
            if (i < (isize)byte_col) break;
        } else if (line.data[i] == '{') {
            ob = i;
            break;
        }
    }
    if (ob >= 0) {
        isize cb = IDX_NONE;
        for (isize i = ob + 1; i < line.len; ++i) {
            if (line.data[i] == '{') break;
            if (line.data[i] == '}') {
                cb = i;
                break;
            }
        }
        if (cb > ob && (isize)byte_col >= ob && (isize)byte_col <= cb) {
            UnityYamlRef r = {0};
            if (note_unity_parse_ref_str(str_slice(line, ob, cb + 1), &r)) {
                r.span_s = (i32)ob;
                r.span_e = (i32)(cb + 1);
                if (out) *out = r;
                return 1;
            }
        }
    }

    /* 2. Check bare `guid: <32hex>` on line covering byte_col */
    isize gp = str_find(line, STR("guid:"));
    if (gp >= 0) {
        isize v = gp + NUM_GUID_KEY_LEN + 1;
        while (v < line.len && (line.data[v] == ' ' || line.data[v] == '\t')) v++;
        if (v + NUM_GUID_LEN <= line.len && (isize)byte_col >= gp && (isize)byte_col < v + NUM_GUID_LEN) {
            UnityYamlRef r = {0};
            if (num_normalize_guid32(str_slice(line, v, v + NUM_GUID_LEN), r.guid)) {
                r.has_guid = 1;
                r.span_s = (i32)gp;
                r.span_e = (i32)(v + NUM_GUID_LEN);
                if (out) *out = r;
                return 1;
            }
        }
    }
    return 0;
}

static b32 note_unity_parse_doc_header_line(Str line, i32 *out_class_id, i64 *out_file_id) {
    if (!line.data || line.len < NUM_HDR_MIN_LEN) return 0;
    if (!str_starts_with(line, STR("--- !u!"))) return 0;
    isize p = (isize)sizeof("--- !u!") - 1;
    isize cs = p;
    while (p < line.len && ascii_is_digit(line.data[p])) p++;
    if (p == cs) return 0;
    i64 cid = 0;
    if (!str_parse_i64(str_slice(line, cs, p), &cid)) return 0;
    while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
    if (p >= line.len || line.data[p] != '&') return 0;
    p++;
    isize fs = p;
    if (p < line.len && line.data[p] == '-') p++;
    while (p < line.len && ascii_is_digit(line.data[p])) p++;
    i64 fid = 0;
    if (!num_parse_signed_i64(str_slice(line, fs, p), &fid)) return 0;
    if (out_class_id) *out_class_id = (i32)cid;
    if (out_file_id) *out_file_id = fid;
    return 1;
}

static i64 note_unity_find_file_id_line(const NoteDoc *doc, i64 file_id, i32 *out_class_id) {
    if (out_class_id) *out_class_id = 0;
    if (!doc || file_id == 0) return IDX_NONE;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    i64 total = i64_min(doc_total_lines(doc), (i64)NUM_FID_SCAN_LINES);
    i64 found = IDX_NONE;
    for (i64 li = 0; li < total; ++li) {
        i64 lread = doc_read_line(doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        if (lread < NUM_HDR_MIN_LEN || lbuf[0] != '-') continue;
        i32 cid = 0;
        i64 fid = 0;
        if (note_unity_parse_doc_header_line(str_make(lbuf, (isize)lread), &cid, &fid) && fid == file_id) {
            found = li;
            if (out_class_id) *out_class_id = cid;
            break;
        }
    }
    scratch_end(sc);
    return found;
}

static b32 note_unity_parse_log_frame(Str line, i32 byte_col, UnityLogFrame *out) {
    if (out) mem_zero(out, sizeof(*out));
    if (!line.data || line.len <= 0) return 0;
    static const char *const kPfx[2] = { "Assets/", "Packages/" };
    for (i32 pi = 0; pi < 2; ++pi) {
        Str pfx = str_from_cstr(kPfx[pi]);
        isize start = 0;
        while (start < line.len) {
            isize pos = str_find_nocase_from(line, pfx, start);
            if (pos < 0) break;
            isize p = pos + pfx.len;
            while (p < line.len && line.data[p] != ':' && line.data[p] != '(' &&
                   !ascii_is_space(line.data[p]) && line.data[p] != ')' &&
                   line.data[p] != '"' && line.data[p] != '\'') {
                p++;
            }
            Str rel = str_slice(line, pos, p);
            i64 ln = 0;
            i32 col = 0;
            isize end_p = p;
            if (p < line.len && line.data[p] == ':') {
                isize n0 = p + 1;
                isize n1 = n0;
                while (n1 < line.len && ascii_is_digit(line.data[n1])) n1++;
                if (n1 > n0 && str_parse_i64(str_slice(line, n0, n1), &ln) && ln > 0) {
                    end_p = n1;
                    if (n1 < line.len && line.data[n1] == ':') {
                        isize c0 = n1 + 1;
                        isize c1 = c0;
                        while (c1 < line.len && ascii_is_digit(line.data[c1])) c1++;
                        i64 cn = 0;
                        if (c1 > c0 && str_parse_i64(str_slice(line, c0, c1), &cn) && cn > 0) {
                            col = (i32)i64_clamp(1, cn, (i64)I32_MAX);
                            end_p = c1;
                        }
                    }
                }
            } else if (p < line.len && line.data[p] == '(') {
                isize n0 = p + 1;
                isize n1 = n0;
                while (n1 < line.len && ascii_is_digit(line.data[n1])) n1++;
                if (n1 > n0 && str_parse_i64(str_slice(line, n0, n1), &ln) && ln > 0) {
                    isize q = n1;
                    if (q < line.len && line.data[q] == ',') {
                        isize c0 = q + 1;
                        isize c1 = c0;
                        while (c1 < line.len && ascii_is_digit(line.data[c1])) c1++;
                        i64 cn = 0;
                        if (c1 > c0 && str_parse_i64(str_slice(line, c0, c1), &cn) && cn > 0) {
                            col = (i32)i64_clamp(1, cn, (i64)I32_MAX);
                            q = c1;
                        }
                    }
                    if (q < line.len && line.data[q] == ')') end_p = q + 1;
                }
            }
            if (rel.len > pfx.len && ln > 0) {
                if (byte_col < 0 || ((isize)byte_col >= pos && (isize)byte_col < end_p)) {
                    if (out) {
                        out->span_s = (i32)pos;
                        out->span_e = (i32)end_p;
                        out->rel_path = rel;
                        out->line = ln;
                        out->col = col;
                    }
                    return 1;
                }
            }
            start = pos + 1;
        }
    }
    return 0;
}

/* ---- Link Hover Tooltip, Project-Root Path Resolution & Ctrl+Click Dispatch ---- */

static b32 note_unity_link_resolve_project_path(const NoteApp *app, const NoteTab *tab, Str rel_base,
                                                char *out_path, isize out_cap) {
    if (!out_path || out_cap <= 1 || !rel_base.data || rel_base.len <= 0) return 0;
    if (!str_starts_with_nocase(rel_base, STR("Assets/")) &&
        !str_starts_with_nocase(rel_base, STR("Assets\\")) &&
        !str_starts_with_nocase(rel_base, STR("Packages/")) &&
        !str_starts_with_nocase(rel_base, STR("Packages\\"))) {
        return 0;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    char *root = arena_push_raw(sc.arena, char, PATH_CAP);
    b32 ok_root = 0;
    if (tab && !tab->is_scratch && tab->path[0]) {
        ok_root = note_unity_find_project_root(str_from_cstr(tab->path), root, PATH_CAP);
    }
    if (!ok_root && app && app->last_open_dir[0]) {
        ok_root = note_unity_find_project_root(str_from_cstr(app->last_open_dir), root, PATH_CAP);
    }
    if (!ok_root) {
        const NoteAppV3State *v3 = note_app_v3_get(app);
        const NoteUnityMetaCache *mc = (v3 && v3->unity_meta) ? (const NoteUnityMetaCache *)v3->unity_meta : 0;
        if (mc && mc->project_root[0]) {
            cstr_copy_cstr(root, PATH_CAP, mc->project_root);
            ok_root = 1;
        }
    }
    b32 found = 0;
    if (ok_root) {
        char *cand = arena_push_raw(sc.arena, char, PATH_CAP);
        cstr_fmt(cand, PATH_CAP, "%s/%.*s", root, (i32)rel_base.len, rel_base.cdata);
        for (isize i = 0; cand[i]; ++i) {
            if (cand[i] == '\\') cand[i] = '/';
        }
        if (os_fs_stat(cand, 0, 0, 0)) {
            cstr_copy_cstr(out_path, out_cap, cand);
            found = 1;
        }
    }
    scratch_end(sc);
    return found;
}

static b32 note_unity_link_format_tooltip(NoteApp *app, const NoteTab *tab, Str target,
                                          char *out, isize cap) {
    if (!out || cap <= 1 || !target.data || target.len <= 0) return 0;
    UnityYamlRef ref = {0};
    if (!note_unity_parse_ref_str(target, &ref)) return 0;

    StrBuf sb = sb_from_buf(out, cap);
    if (ref.has_guid) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *rel = arena_push_raw(sc.arena, char, NUM_REL_CAP);
        u8 kind = UAK_UNKNOWN;
        if (note_unity_meta_lookup_guid(app, tab, str_make(ref.guid, NUM_GUID_LEN),
                                        rel, NUM_REL_CAP, 0, 0, &kind)) {
            Str klbl = note_unity_asset_kind_label(kind);
            sb_fmt(&sb, "Unity Asset \xC2\xB7 %s (%.*s) \xE2\x80\x94 Ctrl+Click to open",
                   rel, (i32)klbl.len, klbl.cdata);
        } else {
            sb_fmt(&sb, "Unity Asset \xC2\xB7 guid:%s (not in .meta index)", ref.guid);
        }
        scratch_end(sc);
        return sb.len > 0;
    }

    if (ref.has_file_id && ref.file_id != 0) {
        i32 cid = 0;
        i64 ln = tab ? note_unity_find_file_id_line(&tab->doc, ref.file_id, &cid) : IDX_NONE;
        if (ln >= 0) {
            Str cls = note_unity_class_name(cid);
            if (cls.len > 0) {
                sb_fmt(&sb, "Unity Local Ref \xC2\xB7 &%lld (%.*s) \xE2\x80\x94 Ctrl+Click to jump",
                       ref.file_id, (i32)cls.len, cls.cdata);
            } else {
                sb_fmt(&sb, "Unity Local Ref \xC2\xB7 &%lld (Class #%d) \xE2\x80\x94 Ctrl+Click to jump",
                       ref.file_id, cid);
            }
        } else {
            sb_fmt(&sb, "Unity Local Ref \xC2\xB7 &%lld (not found in file)", ref.file_id);
        }
        return sb.len > 0;
    }
    return 0;
}

static b32 note_unity_link_open_target(NoteApp *app, NoteTab *tab, Str target) {
    if (!app || !target.data || target.len <= 0) return 0;
    UnityYamlRef ref = {0};
    if (!note_unity_parse_ref_str(target, &ref)) return 0;

    if (ref.has_guid) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *rel = arena_push_raw(sc.arena, char, NUM_REL_CAP);
        char *abs_p = arena_push_raw(sc.arena, char, PATH_CAP);
        if (note_unity_meta_lookup_guid(app, tab, str_make(ref.guid, NUM_GUID_LEN),
                                        rel, NUM_REL_CAP, abs_p, PATH_CAP, 0) &&
            abs_p[0] && os_fs_stat(abs_p, 0, 0, 0)) {
            i32 ti = note_app_open_path_ex(app, abs_p, 0, 0);
            if (ti >= 0) note_app_set_status_fmt(app, "Opened Unity asset: %s", rel);
            scratch_end(sc);
            return (ti >= 0) ? 1 : 0;
        }
        note_app_set_status_fmt(app, "Unity GUID not found: %s", ref.guid);
        scratch_end(sc);
        return 1;
    }

    if (ref.has_file_id && ref.file_id != 0 && tab) {
        i32 cid = 0;
        i64 ln = note_unity_find_file_id_line(&tab->doc, ref.file_id, &cid);
        if (ln >= 0) {
            i64 off = doc_offset_from_line(&tab->doc, ln);
            doc_move_cursor(&tab->doc, off, 0);
            tab->preferred_x_px = IDX_NONE;
            note_app_center_cursor(app, tab);
            note_app_set_status_fmt(app, "Jumped to Unity &%lld (line %lld)", ref.file_id, ln + 1);
            return 1;
        }
        note_app_set_status_fmt(app, "Unity local ref &%lld not found", ref.file_id);
        return 1;
    }
    return 0;
}

#ifndef NOTE_UNITY_META_NO_IMPL
void note_unity_meta_free(NoteApp *app) {
    NoteAppV3State *v3 = app ? (NoteAppV3State *)app->v3_app : 0;
    if (!v3 || !v3->unity_meta) return;
    NoteUnityMetaCache *mc = (NoteUnityMetaCache *)v3->unity_meta;
    os_mem_free(mc->entries);
    os_mem_free(mc->buckets);
    os_mem_free(mc);
    v3->unity_meta = 0;
}
#endif
