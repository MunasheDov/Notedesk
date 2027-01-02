#pragma once

/*
 * app/note_dir_browser.h — Toggleable Left Directory Browser Sidebar (Pure C11).
 *
 * Reuses widgets/w_tree.h (WTreeState, WTreeModel, w_tree_draw, w_tree_handle_keys)
 * with lazy directory loading via os_fs_list_dir, noise-dir filtering, quick filter,
 * inline file/folder CRUD & right-click menu (app/note_dir_ops.h), workspace-root
 * preservation, and Reveal Active File.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_ui.h"
#include "app/note_i18n.h"
#include "app/note_handles.h"
#include "widgets/w_tree.h"

enum {
    NDB_MAX_NODES      = 2047,
    NDB_INIT_NODE_CAP  = 128,
    NDB_DIR_SCAN_CAP   = 512,
    NDB_MAX_DEPTH      = 64,
    NDB_FILTER_DEPTH   = 6,
    NDB_MIN_MAIN_W_MIN = 640,
    NDB_SIDEBAR_W_MIN  = 140,
    NDB_EDITOR_MIN_W   = 280,
    NDB_HDR_H_MIN      = 24,
    NDB_BTN_W_MIN      = 22,
    NDB_PAD_X_MIN      = 6,
    NDB_NODE_PAD       = 2,
    NDB_WIN_DRIVE_LEN  = 3,
    NDB_KB_BYTES       = 1024,
    NDB_MB_BYTES       = 1024 * 1024,
    NDB_GB_BYTES       = 1024 * 1024 * 1024,
    NDB_SHELL_GAP_MULT = 3,
    NDB_SIZE_DEC_DIV   = 10,
    NDB_APP_FOCUS_ID   = 0x100,
    NDB_KEEP_NONE      = 0,
    NDB_KEEP_MATCH     = 1,
    NDB_KEEP_ANCESTOR  = 2,
};

typedef u32 NdbPromptMode;
enum {
    NDB_PROMPT_NONE       = 0,
    NDB_PROMPT_NEW_FILE   = 1,
    NDB_PROMPT_NEW_FOLDER = 2,
    NDB_PROMPT_RENAME     = 3,
    NDB_PROMPT_DELETE     = 4,
};

typedef u32 NdbFocusKind;
enum {
    NDB_FOCUS_NONE   = 0,
    NDB_FOCUS_TREE   = 1,
    NDB_FOCUS_FILTER = 2,
    NDB_FOCUS_PROMPT = 3,
};

static const f32 NDB_MIN_MAIN_W_DP    = 640.0f;
static const f32 NDB_SIDEBAR_W_DP     = 224.0f;
static const f32 NDB_SIDEBAR_MIN_W_DP = 140.0f;
static const f32 NDB_SIDEBAR_MAX_W_DP = 520.0f;
static const f32 NDB_HDR_H_DP         = 26.0f;
static const f32 NDB_BTN_W_DP         = 22.0f;
static const f32 NDB_PAD_X_DP         = 8.0f;
static const f32 NDB_TREE_FONT_DP     = 12.0f;

typedef struct {
    NdbNodeH parent;
    NdbNodeH first_child;
    NdbNodeH last_child;
    NdbNodeH next_sibling;
    u16      depth;
    u8       is_dir;
    u8       expanded;
    u8       children_loaded;
    u8       is_hidden;
    u8       _pad[NDB_NODE_PAD];
    i64      size;
    char     name[OS_DIR_NAME_CAP];
} NoteDirNode;

typedef struct {
    char          root_dir[PATH_CAP]; /* MUST stay at offset 0 (read by quick_open & proj_search) */
    char          last_tab_dir[PATH_CAP];
    b32           loaded;
    b32           vis_dirty;
    b32           truncated;
    b32           toggled_in_frame;
    b32           activated_in_frame;
    b32           show_hidden;
    NdbFocusKind  focus_kind;
    NdbPromptMode prompt_mode;
    char          prompt_dir[PATH_CAP];
    char          prompt_target[PATH_CAP];
    char          prompt_name[OS_DIR_NAME_CAP];
    TextBox       filter_box;
    TextBox       prompt_box;
    b32           ctx_open;
    i32           ctx_x;
    i32           ctx_y;
    i32           ctx_row;
    NdbNodeH      ctx_node;
    NdbNodeH      first_root_child;
    NdbNodeH      last_root_child;
    NoteDirNode  *nodes;
    i32           node_count;
    i32           node_cap;
    NdbNodeH     *vis_rows;
    i32           vis_count;
    i32           vis_cap;
    WTreeState    tree;
} NoteDirBrowser;

typedef struct {
    NoteApp            *app;
    NoteDirBrowser     *db;
    const ThemePalette *th;
    const char         *active_path;
} NdbModelCtx;

/* ---- Path Helpers ---- */

static inline b32 ndb_is_sep(char ch) { return (ch == '/' || ch == '\\') ? 1 : 0; }

static inline char ndb_dir_sep(const char *path) {
    return (path && cstr_find_char(path, '\\') && !cstr_find_char(path, '/')) ? '\\' : '/';
}

static isize ndb_trimmed_len(const char *path) {
    isize n = cstr_len(path);
    while (n > 1 && ndb_is_sep(path[n - 1])) {
        if (n == NDB_WIN_DRIVE_LEN && ascii_is_alpha((u8)path[0]) && path[1] == ':') break;
        n--;
    }
    return n;
}

static isize ndb_last_sep_before(const char *path, isize n) {
    for (isize i = n - 1; i >= 0; --i) if (ndb_is_sep(path[i])) return i;
    return IDX_NONE;
}

static void ndb_normalize_dir(char *path) { if (path) path[ndb_trimmed_len(path)] = 0; }

static b32 ndb_parent_dir(const char *path, char *out, isize out_cap) {
    if (!path || !path[0] || !out || out_cap <= 1) return 0;
    isize n = ndb_trimmed_len(path);
    isize last = ndb_last_sep_before(path, n);
    if (last < 0) return 0;
    if (last == 0) {
        if (n <= 1) return 0;
        out[0] = path[0];
        out[1] = 0;
        return 1;
    }
    if (last == 2 && ascii_is_alpha((u8)path[0]) && path[1] == ':') {
        if (n <= NDB_WIN_DRIVE_LEN) return 0;
        cstr_copy(out, out_cap, str_make(path, NDB_WIN_DRIVE_LEN));
        return 1;
    }
    cstr_copy(out, out_cap, str_make(path, last));
    return 1;
}

static b32 ndb_join_path(const char *dir, const char *name, char *out, isize out_cap) {
    if (!dir || !dir[0] || !name || !name[0] || !out || out_cap <= 1) return 0;
    StrBuf sb = sb_from_buf(out, out_cap);
    sb_cstr(&sb, dir);
    if (sb.len > 0 && !ndb_is_sep(out[sb.len - 1])) sb_char(&sb, ndb_dir_sep(dir));
    sb_cstr(&sb, name);
    return (sb.len > 0 && sb.len < out_cap) ? 1 : 0;
}

static b32 ndb_path_under_root(const char *path, const char *root) {
    if (!path || !path[0] || !root || !root[0]) return 0;
    isize rlen = ndb_trimmed_len(root);
    isize plen = cstr_len(path);
    if (plen < rlen) return 0;
    if (cstr_ncmp(path, root, rlen) != 0) return 0;
    if (plen == rlen) return 1;
    if (ndb_is_sep(root[rlen - 1])) return 1;
    return ndb_is_sep(path[rlen]) ? 1 : 0;
}

static Str ndb_dir_display_name(const NoteApp *app, const char *dir) {
    if (!dir || !dir[0]) return note_tr(app, STR("Folder"));
    isize n = ndb_trimmed_len(dir);
    isize last = ndb_last_sep_before(dir, n);
    if (last >= 0 && last + 1 < n) return str_make(dir + last + 1, n - last - 1);
    return str_make(dir, n);
}

static const char *ndb_active_file_path(const NoteApp *app) {
    if (!app || !app->tabs || app->active_tab < 0 || app->active_tab >= app->tab_count) return 0;
    const NoteTab *tab = &app->tabs[app->active_tab];
    if (tab->is_scratch || tab->is_diff || tab->is_virtual_doc || !tab->path[0]) return 0;
    return tab->path;
}

static b32 ndb_extract_tab_dir(const NoteApp *app, char *out, isize out_cap) {
    if (!app || !out || out_cap <= 1) return 0;
    out[0] = 0;
    const char *fpath = ndb_active_file_path(app);
    if (fpath && ndb_parent_dir(fpath, out, out_cap)) {
        ndb_normalize_dir(out);
        return 1;
    }
    return 0;
}

static void ndb_resolve_default_root(const NoteApp *app, char *out, isize out_cap) {
    out[0] = 0;
    if (ndb_extract_tab_dir(app, out, out_cap) && out[0]) return;
    if (app && app->last_open_dir[0]) {
        cstr_copy_cstr(out, out_cap, app->last_open_dir);
        ndb_normalize_dir(out);
        if (out[0]) return;
    }
    if (os_get_home_dir(out, out_cap) && out[0]) {
        ndb_normalize_dir(out);
        return;
    }
    cstr_copy_cstr(out, out_cap, ".");
}

/* ---- Noise Filtering, Sorting & Tree Building ---- */

static b32 ndb_is_noise_entry(const char *name, b32 is_dir) {
    if (!name || !name[0]) return 0;
    if (name[0] == '.') return 1;
    if (!is_dir) return 0;
    Str s = str_from_cstr(name);
    return (str_eq(s, STR("node_modules")) || str_eq(s, STR("build")) ||
            str_eq(s, STR("dist")) || str_eq(s, STR("__pycache__"))) ? 1 : 0;
}

static b32 ndb_name_matches_filter(const char *name, Str query) {
    if (query.len <= 0) return 1;
    return (name && name[0] && str_find_nocase_from(str_from_cstr(name), query, 0) >= 0) ? 1 : 0;
}

static i32 ndb_cmp_entry(const OS_DirEntry *a, const OS_DirEntry *b) {
    if (a->is_dir != b->is_dir) return a->is_dir ? -1 : 1;
    b32 ad = (a->name[0] == '.') ? 1 : 0;
    b32 bd = (b->name[0] == '.') ? 1 : 0;
    if (ad != bd) return ad ? 1 : -1;

    const char *pa = a->name;
    const char *pb = b->name;
    while (*pa && *pb) {
        u8 ca = ascii_lower((u8)*pa);
        u8 cb = ascii_lower((u8)*pb);
        if (ca != cb) return (i32)ca - (i32)cb;
        pa++;
        pb++;
    }
    if (*pa != *pb) return (i32)(u8)*pa - (i32)(u8)*pb;
    return cstr_cmp(a->name, b->name);
}

static void ndb_sort_entries(OS_DirEntry *ents, isize count) {
    isize gap = 1;
    while (gap < count / NDB_SHELL_GAP_MULT) gap = gap * NDB_SHELL_GAP_MULT + 1;
    while (gap >= 1) {
        for (isize i = gap; i < count; ++i) {
            OS_DirEntry tmp = ents[i];
            isize j = i;
            while (j >= gap && ndb_cmp_entry(&ents[j - gap], &tmp) > 0) {
                ents[j] = ents[j - gap];
                j -= gap;
            }
            ents[j] = tmp;
        }
        gap /= NDB_SHELL_GAP_MULT;
    }
}

static NdbNodeH ndb_add_node(NoteDirBrowser *db, NdbNodeH parent, u16 depth, const OS_DirEntry *e) {
    if (db->node_count >= NDB_MAX_NODES) {
        db->truncated = 1;
        return ndb_node_h_nil();
    }
    i32 need_slots = db->node_count + 2;
    if (need_slots > db->node_cap) {
        i32 old_cap = db->node_cap;
        i32 ncap = i32_min(NDB_MAX_NODES + 1, (old_cap > 0) ? (old_cap * 2) : NDB_INIT_NODE_CAP);
        if (ncap < need_slots) ncap = need_slots;
        NoteDirNode *nn = (NoteDirNode *)os_mem_realloc(db->nodes, (usize)ncap * sizeof(NoteDirNode));
        if (!nn) return ndb_node_h_nil();
        if (old_cap == 0) mem_zero(&nn[0], sizeof(NoteDirNode));
        db->nodes = nn;
        db->node_cap = ncap;
    }
    NdbNodeH h = ndb_node_h_make((u16)(++db->node_count));
    NoteDirNode *nd = &db->nodes[h.v];
    mem_zero(nd, sizeof(*nd));
    nd->parent = parent;
    nd->depth = depth;
    nd->is_dir = e->is_dir ? 1u : 0u;
    nd->is_hidden = (e->name[0] == '.') ? 1u : 0u;
    nd->size = e->size;
    cstr_copy_cstr(nd->name, OS_DIR_NAME_CAP, e->name);

    if (ndb_node_h_is_nil(parent)) {
        if (ndb_node_h_is_nil(db->first_root_child)) db->first_root_child = h;
        else db->nodes[db->last_root_child.v].next_sibling = h;
        db->last_root_child = h;
    } else if (parent.v < h.v) {
        NoteDirNode *p = &db->nodes[parent.v];
        if (ndb_node_h_is_nil(p->first_child)) p->first_child = h;
        else db->nodes[p->last_child.v].next_sibling = h;
        p->last_child = h;
    }
    return h;
}

static b32 ndb_build_node_path(const NoteDirBrowser *db, NdbNodeH node_h, char *out, isize out_cap) {
    if (!db || !out || out_cap <= 1 || !BASE_HANDLE_VALID_IN(node_h, db->node_count)) return 0;
    NdbNodeH chain[NDB_MAX_DEPTH];
    i32 len = 0;
    NdbNodeH cur = node_h;
    while (BASE_HANDLE_VALID_IN(cur, db->node_count) && len < NDB_MAX_DEPTH) {
        chain[len++] = cur;
        cur = db->nodes[cur.v].parent;
    }
    if (len <= 0) return 0;

    StrBuf sb = sb_from_buf(out, out_cap);
    sb_cstr(&sb, db->root_dir);
    char sep = ndb_dir_sep(db->root_dir);
    for (i32 i = len - 1; i >= 0; --i) {
        if (sb.len > 0 && !ndb_is_sep(out[sb.len - 1])) sb_char(&sb, sep);
        sb_cstr(&sb, db->nodes[chain[i].v].name);
    }
    return (sb.len > 0 && sb.len < out_cap) ? 1 : 0;
}

static void ndb_load_children_dir(NoteDirBrowser *db, NdbNodeH parent_h, const char *dir_path, u16 depth) {
    if (!db || !dir_path || !dir_path[0]) return;
    ArenaTemp sc = scratch_begin(0, 0);
    OS_DirEntry *ents = arena_push_raw(sc.arena, OS_DirEntry, NDB_DIR_SCAN_CAP);
    isize raw_n = os_fs_list_dir(dir_path, ents, NDB_DIR_SCAN_CAP);
    if (raw_n >= (isize)NDB_DIR_SCAN_CAP) db->truncated = 1;
    isize kept = 0;
    for (isize i = 0; i < raw_n; ++i) {
        Str nm = str_from_cstr(ents[i].name);
        if (nm.len <= 0 || str_eq(nm, STR(".")) || str_eq(nm, STR(".."))) continue;
        if (!db->show_hidden && ndb_is_noise_entry(ents[i].name, ents[i].is_dir)) continue;
        if (kept != i) ents[kept] = ents[i];
        kept++;
    }
    if (kept > 1) ndb_sort_entries(ents, kept);
    for (isize i = 0; i < kept; ++i) {
        if (ndb_node_h_is_nil(ndb_add_node(db, parent_h, depth, &ents[i]))) break;
    }
    scratch_end(sc);
}

static void ndb_reload_root(NoteDirBrowser *db) {
    if (!db) return;
    db->node_count = 0;
    db->vis_count = 0;
    db->first_root_child = ndb_node_h_nil();
    db->last_root_child = ndb_node_h_nil();
    db->truncated = 0;
    db->vis_dirty = 1;
    db->loaded = 1;
    db->ctx_open = 0;
    db->tree.scroll_row = 0;
    db->tree.sel_row = IDX_NONE;
    db->tree.last_click_row = IDX_NONE;
    if (db->root_dir[0]) {
        ndb_load_children_dir(db, ndb_node_h_nil(), db->root_dir, 0u);
    }
}

static void ndb_populate_for_filter(NoteDirBrowser *db) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *sub_path = arena_push_raw(sc.arena, char, PATH_CAP);
    for (i32 i = 1; sub_path && i <= db->node_count && db->node_count < NDB_MAX_NODES; ++i) {
        NoteDirNode *nd = &db->nodes[i];
        if (!nd->is_dir || nd->children_loaded || nd->depth >= (u16)NDB_FILTER_DEPTH) continue;
        if (ndb_is_noise_entry(nd->name, 1)) continue;
        u16 cdepth = (u16)(nd->depth + 1u);
        nd->children_loaded = 1u;
        NdbNodeH nh = ndb_node_h_make((u16)i);
        if (ndb_build_node_path(db, nh, sub_path, PATH_CAP)) ndb_load_children_dir(db, nh, sub_path, cdepth);
    }
    scratch_end(sc);
}

static void ndb_ensure_vis(NoteDirBrowser *db) {
    if (!db || !db->vis_dirty) return;
    db->vis_dirty = 0;
    db->vis_count = 0;
    if (ndb_node_h_is_nil(db->first_root_child) || db->node_count <= 0) return;

    Str query = textbox_str(&db->filter_box);
    b32 filtering = (query.len > 0) ? 1 : 0;
    if (filtering) ndb_populate_for_filter(db);
    if (db->vis_cap < db->node_count) {
        NdbNodeH *nv = (NdbNodeH *)os_mem_realloc(db->vis_rows, (usize)db->node_count * sizeof(NdbNodeH));
        if (!nv) return;
        db->vis_rows = nv;
        db->vis_cap = db->node_count;
    }

    ArenaTemp sc = filtering ? scratch_begin(0, 0) : (ArenaTemp){0};
    u8 *keep = 0;
    if (filtering) {
        keep = arena_push(sc.arena, u8, db->node_count + 1);
        for (i32 i = 1; i <= db->node_count; ++i) {
            if (ndb_name_matches_filter(db->nodes[i].name, query)) {
                keep[i] = (u8)NDB_KEEP_MATCH;
            }
        }
        for (i32 i = 1; i <= db->node_count; ++i) {
            if (keep[i] != (u8)NDB_KEEP_MATCH) continue;
            NdbNodeH p = db->nodes[i].parent;
            while (BASE_HANDLE_VALID_IN(p, db->node_count)) {
                if (keep[p.v] != (u8)NDB_KEEP_NONE) break;
                keep[p.v] = (u8)NDB_KEEP_ANCESTOR;
                p = db->nodes[p.v].parent;
            }
        }
    }

    NdbNodeH cur = db->first_root_child;
    while (BASE_HANDLE_VALID_IN(cur, db->node_count) && db->vis_count < db->node_count) {
        const NoteDirNode *nd = &db->nodes[cur.v];
        if (!filtering || keep[cur.v] != (u8)NDB_KEEP_NONE) {
            db->vis_rows[db->vis_count++] = cur;
        }
        b32 descend = 0;
        if (nd->is_dir && ndb_node_h_is_valid(nd->first_child)) {
            if (!filtering) descend = nd->expanded ? 1 : 0;
            else if (keep[cur.v] != (u8)NDB_KEEP_NONE) descend = 1;
        }
        if (descend) {
            cur = nd->first_child;
            continue;
        }
        while (BASE_HANDLE_VALID_IN(cur, db->node_count)) {
            if (ndb_node_h_is_valid(db->nodes[cur.v].next_sibling)) {
                cur = db->nodes[cur.v].next_sibling;
                break;
            }
            cur = db->nodes[cur.v].parent;
        }
    }
    if (filtering) scratch_end(sc);
}

static b32 ndb_toggle_node(NoteDirBrowser *db, NdbNodeH node_h) {
    if (!db || !BASE_HANDLE_VALID_IN(node_h, db->node_count)) return 0;
    NoteDirNode *nd = &db->nodes[node_h.v];
    if (!nd->is_dir) return 0;
    if (nd->expanded) {
        nd->expanded = 0u;
        db->vis_dirty = 1;
        return 1;
    }
    if (!nd->children_loaded && nd->depth + 1u < (u16)NDB_MAX_DEPTH) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *sub_path = arena_push_raw(sc.arena, char, PATH_CAP);
        if (ndb_build_node_path(db, node_h, sub_path, PATH_CAP)) {
            u16 child_depth = (u16)(nd->depth + 1u);
            ndb_load_children_dir(db, node_h, sub_path, child_depth);
        }
        scratch_end(sc);
        nd = &db->nodes[node_h.v];
        nd->children_loaded = 1u;
    }
    nd->expanded = 1u;
    db->vis_dirty = 1;
    return 1;
}

static NdbNodeH ndb_find_child_by_name(const NoteDirBrowser *db, NdbNodeH parent_h, Str name) {
    NdbNodeH cur = ndb_node_h_is_nil(parent_h)
                       ? db->first_root_child
                       : (BASE_HANDLE_VALID_IN(parent_h, db->node_count) ? db->nodes[parent_h.v].first_child
                                                                          : ndb_node_h_nil());
    while (BASE_HANDLE_VALID_IN(cur, db->node_count)) {
        if (str_eq(str_from_cstr(db->nodes[cur.v].name), name)) return cur;
        cur = db->nodes[cur.v].next_sibling;
    }
    return ndb_node_h_nil();
}

static i32 ndb_find_vis_row(NoteDirBrowser *db, NdbNodeH node_h) {
    ndb_ensure_vis(db);
    for (i32 r = 0; r < db->vis_count; ++r) {
        if (ndb_node_h_eq(db->vis_rows[r], node_h)) return r;
    }
    return IDX_NONE;
}

static b32 ndb_reveal_path(NoteDirBrowser *db, const char *target_path, b32 clear_filter_if_hidden) {
    if (!db || !target_path || !target_path[0] || !db->root_dir[0]) return 0;
    if (!ndb_path_under_root(target_path, db->root_dir)) return 0;

    isize rlen = ndb_trimmed_len(db->root_dir);
    const char *p = target_path + rlen;
    while (*p && ndb_is_sep(*p)) p++;
    if (!*p) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *cur_path = arena_push_raw(sc.arena, char, PATH_CAP);
    char *comp_c = arena_push_raw(sc.arena, char, OS_DIR_NAME_CAP);
    cstr_copy_cstr(cur_path, PATH_CAP, db->root_dir);
    ndb_normalize_dir(cur_path);

    NdbNodeH parent = ndb_node_h_nil();
    NdbNodeH target_node = ndb_node_h_nil();
    u16 depth = 0u;
    while (*p && depth < (u16)NDB_MAX_DEPTH) {
        const char *seg_start = p;
        while (*p && !ndb_is_sep(*p)) p++;
        isize seg_len = (isize)(p - seg_start);
        while (*p && ndb_is_sep(*p)) p++;
        b32 has_more = (*p != 0) ? 1 : 0;
        if (seg_len <= 0 || seg_len >= (isize)OS_DIR_NAME_CAP) break;

        Str comp = str_make(seg_start, seg_len);
        cstr_copy(comp_c, OS_DIR_NAME_CAP, comp);
        char *next_path = arena_push_raw(sc.arena, char, PATH_CAP);
        if (!ndb_join_path(cur_path, comp_c, next_path, PATH_CAP)) break;
        cstr_copy_cstr(cur_path, PATH_CAP, next_path);

        NdbNodeH found = ndb_find_child_by_name(db, parent, comp);
        if (ndb_node_h_is_nil(found)) {
            i64 fsz = 0;
            i64 fmt = 0;
            b32 fis_dir = 0;
            if (!os_fs_stat(cur_path, &fsz, &fmt, &fis_dir)) break;
            OS_DirEntry e;
            mem_zero(&e, sizeof(e));
            cstr_copy_cstr(e.name, OS_DIR_NAME_CAP, comp_c);
            e.is_dir = (has_more || fis_dir) ? 1 : 0;
            e.size = fsz;
            e.mtime_sec = fmt;
            found = ndb_add_node(db, parent, depth, &e);
            if (ndb_node_h_is_nil(found)) break;
            db->vis_dirty = 1;
        }
        if (has_more) {
            if (!db->nodes[found.v].is_dir) break;
            if (!db->nodes[found.v].expanded) {
                (void)ndb_toggle_node(db, found);
            }
            parent = found;
            depth++;
        } else {
            target_node = found;
            break;
        }
    }
    scratch_end(sc);

    if (!BASE_HANDLE_VALID_IN(target_node, db->node_count)) return 0;
    i32 row = ndb_find_vis_row(db, target_node);
    if (row < 0 && clear_filter_if_hidden && db->filter_box.len > 0) {
        textbox_clear(&db->filter_box);
        db->vis_dirty = 1;
        row = ndb_find_vis_row(db, target_node);
    }
    if (row < 0) return 0;

    db->tree.sel_row = row;
    i32 vr = i32_max(1, db->tree.last_vis_rows);
    if (row < db->tree.scroll_row) db->tree.scroll_row = row;
    else if (row >= db->tree.scroll_row + vr) db->tree.scroll_row = row - vr + 1;
    db->tree.scroll_row = i32_clamp(0, db->tree.scroll_row, i32_max(0, db->vis_count - vr));
    return 1;
}

static void ndb_open_node(NoteApp *app, NoteDirBrowser *db, NdbNodeH node_h, b32 replace_current) {
    if (!app || !db || !BASE_HANDLE_VALID_IN(node_h, db->node_count)) return;
    if (db->nodes[node_h.v].is_dir) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *full_path = arena_push_raw(sc.arena, char, PATH_CAP);
    if (ndb_build_node_path(db, node_h, full_path, PATH_CAP)) {
        i32 tidx = note_app_open_path_ex(app, full_path, 0, replace_current);
        if (tidx >= 0) {
            db->focus_kind = NDB_FOCUS_NONE;
            app->focus = FOCUS_EDITOR;
            char *tdir = arena_push_raw(sc.arena, char, PATH_CAP);
            if (ndb_parent_dir(full_path, tdir, PATH_CAP)) {
                ndb_normalize_dir(tdir);
                cstr_copy_cstr(db->last_tab_dir, PATH_CAP, tdir);
            }
        }
        app->fast_paint.valid = 0;
    }
    scratch_end(sc);
}

/* ---- WTreeModel Callbacks ---- */

static Str ndb_fmt_size(Arena *a, i64 bytes) {
    if (bytes < 0) return STR_EMPTY;
    if (bytes < (i64)NDB_KB_BYTES) return str_fmt(a, "%lld B", (i64)bytes);
    if (bytes < (i64)NDB_MB_BYTES) {
        i64 whole = bytes / (i64)NDB_KB_BYTES;
        if (whole >= NDB_SIZE_DEC_DIV) return str_fmt(a, "%lldK", whole);
        i64 dec = ((bytes % (i64)NDB_KB_BYTES) * (i64)NDB_SIZE_DEC_DIV) / (i64)NDB_KB_BYTES;
        return str_fmt(a, "%lld.%lldK", whole, dec);
    }
    if (bytes < (i64)NDB_GB_BYTES) {
        i64 whole = bytes / (i64)NDB_MB_BYTES;
        i64 dec = ((bytes % (i64)NDB_MB_BYTES) * (i64)NDB_SIZE_DEC_DIV) / (i64)NDB_MB_BYTES;
        return str_fmt(a, "%lld.%lldM", whole, dec);
    }
    i64 whole = bytes / (i64)NDB_GB_BYTES;
    return str_fmt(a, "%lldG", whole);
}

static i32 ndb_model_row_count(void *ctx) {
    NdbModelCtx *mc = (NdbModelCtx *)ctx;
    if (!mc || !mc->db) return 0;
    ndb_ensure_vis(mc->db);
    return mc->db->vis_count;
}

static b32 ndb_model_row_info(void *ctx, i32 row, Arena *a, WTreeRow *out) {
    NdbModelCtx *mc = (NdbModelCtx *)ctx;
    if (!mc || !mc->db || !out) return 0;
    ndb_ensure_vis(mc->db);
    if (row < 0 || row >= mc->db->vis_count) return 0;
    NdbNodeH nh = mc->db->vis_rows[row];
    if (!BASE_HANDLE_VALID_IN(nh, mc->db->node_count)) return 0;
    const NoteDirNode *nd = &mc->db->nodes[nh.v];
    const ThemePalette *th = mc->th;

    out->depth = (i32)nd->depth;
    out->has_children = nd->is_dir ? 1 : 0;
    out->expanded = (nd->expanded || (mc->db->filter_box.len > 0 && ndb_node_h_is_valid(nd->first_child))) ? 1 : 0;
    if (nd->is_dir) {
        out->key = str_fmt(a, "%s/", nd->name);
        out->key_color = nd->is_hidden ? th->muted_text : th->syn[SYN_FUNC];
        if (nd->children_loaded && ndb_node_h_is_nil(nd->first_child)) {
            out->badge = note_tr(mc->app, STR("(empty)"));
            out->badge_color = th->muted_text;
        }
    } else {
        out->key = str_from_cstr(nd->name);
        b32 is_active = 0;
        if (mc->active_path && mc->active_path[0]) {
            char *pbuf = arena_push_raw(a, char, PATH_CAP);
            if (ndb_build_node_path(mc->db, nh, pbuf, PATH_CAP) &&
                cstr_eq(pbuf, mc->active_path)) {
                is_active = 1;
            }
        }
        out->key_color = is_active ? th->syn[SYN_TYPE] : (nd->is_hidden ? th->muted_text : th->text);
        out->badge = ndb_fmt_size(a, nd->size);
        out->badge_color = th->muted_text;
    }
    return 1;
}

static b32 ndb_model_on_toggle(void *ctx, i32 row, b32 expand) {
    (void)expand;
    NdbModelCtx *mc = (NdbModelCtx *)ctx;
    if (!mc || !mc->db) return 0;
    ndb_ensure_vis(mc->db);
    if (row < 0 || row >= mc->db->vis_count) return 0;
    mc->db->toggled_in_frame = 1;
    return ndb_toggle_node(mc->db, mc->db->vis_rows[row]);
}

static i32 ndb_model_parent_row(void *ctx, i32 row) {
    NdbModelCtx *mc = (NdbModelCtx *)ctx;
    if (!mc || !mc->db) return IDX_NONE;
    ndb_ensure_vis(mc->db);
    if (row < 0 || row >= mc->db->vis_count) return IDX_NONE;
    NdbNodeH nh = mc->db->vis_rows[row];
    NdbNodeH ph = BASE_HANDLE_VALID_IN(nh, mc->db->node_count) ? mc->db->nodes[nh.v].parent : ndb_node_h_nil();
    if (ndb_node_h_is_nil(ph)) return IDX_NONE;
    for (i32 r = row - 1; r >= 0; --r) {
        if (ndb_node_h_eq(mc->db->vis_rows[r], ph)) return r;
    }
    return IDX_NONE;
}

static void ndb_model_on_activate(void *ctx, i32 row) {
    NdbModelCtx *mc = (NdbModelCtx *)ctx;
    if (!mc || !mc->app || !mc->db) return;
    ndb_ensure_vis(mc->db);
    if (row < 0 || row >= mc->db->vis_count) return;
    mc->db->activated_in_frame = 1;
    ndb_open_node(mc->app, mc->db, mc->db->vis_rows[row], 1);
}

/* ---- State Initialization & CRUD Extension Include ---- */

static NoteDirBrowser *ndb_ensure_state(NoteApp *app) {
    if (!app) return 0;
    NoteDirBrowser *db = (NoteDirBrowser *)app->dir_browser;
    if (!db) {
        db = (NoteDirBrowser *)os_mem_alloc(sizeof(NoteDirBrowser));
        if (!db) return 0;
        mem_zero(db, sizeof(*db));
        db->first_root_child = ndb_node_h_nil();
        db->last_root_child = ndb_node_h_nil();
        db->ctx_node = ndb_node_h_nil();
        db->ctx_row = IDX_NONE;
        w_tree_state_init(&db->tree);
        db->tree.font_px = NDB_TREE_FONT_DP;
        app->dir_browser = db;
    }
    return db;
}

b32 note_dir_browser_reveal_active(NoteApp *app);
#include "app/note_dir_ops.h"

/* ---- Public Lifecycle & Rendering API ---- */

void note_dir_browser_free(NoteApp *app) {
    if (!app || !app->dir_browser) return;
    NoteDirBrowser *db = (NoteDirBrowser *)app->dir_browser;
    ndb_release_focus(app, db);
    os_mem_free(db->nodes);
    os_mem_free(db->vis_rows);
    os_mem_free(db);
    app->dir_browser = 0;
}

void note_dir_browser_sync_root(NoteApp *app) {
    if (!app) return;
    NoteDirBrowser *db = ndb_ensure_state(app);
    if (!db) return;

    const char *active_path = ndb_active_file_path(app);
    ArenaTemp sc = scratch_begin(0, 0);
    char *want = arena_push_raw(sc.arena, char, PATH_CAP);
    ndb_resolve_default_root(app, want, PATH_CAP);

    if (db->loaded && db->root_dir[0] && active_path && ndb_path_under_root(active_path, db->root_dir)) {
        cstr_copy_cstr(db->last_tab_dir, PATH_CAP, want);
        (void)ndb_reveal_path(db, active_path, 0);
    } else if (!db->loaded || !cstr_eq(db->root_dir, want)) {
        cstr_copy_cstr(db->root_dir, PATH_CAP, want);
        ndb_reload_root(db);
        cstr_copy_cstr(db->last_tab_dir, PATH_CAP, want);
    } else {
        cstr_copy_cstr(db->last_tab_dir, PATH_CAP, want);
    }
    scratch_end(sc);
}

static void note_dir_browser_draw(NoteUi *ui, Rect r);

static b32 note_dir_browser_layout_and_draw(NoteUi *ui, Rect *io_ed_r) {
    if (!ui || !ui->app || !io_ed_r) return 0;
    NoteAppV3State *v3 = (NoteAppV3State *)ui->app->v3_app;
    if (v3) v3->last_sidebar_rect = rect_make(0, 0, 0, 0);
    if (!ui->app->show_dir_browser || ui->app->distraction_free) return 0;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;
    i32 min_main = ui_sc(z, NDB_MIN_MAIN_W_DP, NDB_MIN_MAIN_W_MIN);
    if (io_ed_r->w < min_main) return 0;
    v3 = note_app_v3_ensure(ui->app);
    if (!v3) return 0;
    Rect db_r = {0};
    b32 committed = 0;
    if (!note_sidebar_cut_with_resize(ui, io_ed_r, &v3->dir_browser_resize,
                                      STR("dir_browser_resize"),
                                      NDB_SIDEBAR_W_DP, NDB_SIDEBAR_MIN_W_DP, NDB_SIDEBAR_MAX_W_DP,
                                      NDB_SIDEBAR_W_MIN, NDB_EDITOR_MIN_W, &db_r, &committed)) {
        return 0;
    }
    v3->last_sidebar_rect = db_r;
    if (committed) note_app_mark_config_dirty(ui->app, 0, ui->now_sec);
    NoteUi side_ui = *ui;
    if (v3->dir_browser_resize.dragging || committed) side_ui.f.allow_input = 0;
    note_dir_browser_draw(&side_ui, db_r);
    return (v3->dir_browser_resize.dragging || committed) ? 1 : 0;
}

static b32 ndb_hdr_icon_btn(NoteUi *ui, Rect *io_hdr, i32 btn_w, DrawIconId icon, b32 enabled, Str tip) {
    if (io_hdr->w < btn_w) return 0;
    Rect br = rect_cut_right(io_hdr, btn_w);
    UiBtnResult res = ui_icon_button(&ui->f, br, icon, enabled, 0, 0, 1);
    if (res.hovered) {
        note_set_hover_tooltip(ui->app, tip, br.x + br.w / 2, br.y + br.h, 1, ui->now_sec);
        ui->app->anchors.hit_tooltip = 1;
    }
    if (res.clicked && enabled) {
        ui->app->fast_paint.valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        return 1;
    }
    return 0;
}

static void note_dir_browser_draw(NoteUi *ui, Rect r) {
    if (!ui || !ui->app || !ui->f.c || r.w <= 0 || r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;

    NoteDirBrowser *db = ndb_ensure_state(app);
    if (!db) return;
    if (app->popover != POP_NONE) db->ctx_open = 0;

    if (!db->loaded || !db->root_dir[0]) {
        note_dir_browser_sync_root(app);
    } else {
        ArenaTemp sc = scratch_begin(0, 0);
        char *tdir = arena_push_raw(sc.arena, char, PATH_CAP);
        if (ndb_extract_tab_dir(app, tdir, PATH_CAP) && !cstr_eq(tdir, db->last_tab_dir)) {
            cstr_copy_cstr(db->last_tab_dir, PATH_CAP, tdir);
            const char *act_path = ndb_active_file_path(app);
            if (act_path && ndb_path_under_root(act_path, db->root_dir)) {
                (void)ndb_reveal_path(db, act_path, 0);
            } else {
                cstr_copy_cstr(db->root_dir, PATH_CAP, tdir);
                ndb_reload_root(db);
            }
        }
        scratch_end(sc);
    }

    if (ui->f.allow_input &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) &&
        !ui_region_contains(r, inp->mouse_x, inp->mouse_y)) {
        db->ctx_open = 0;
        ndb_release_focus(app, db);
    }

    const char *active_path = ndb_active_file_path(app);
    NdbModelCtx mctx = { .app = app, .db = db, .th = th, .active_path = active_path };
    WTreeModel model = {
        .ctx = &mctx, .row_count = ndb_model_row_count, .row_info = ndb_model_row_info,
        .on_toggle = ndb_model_on_toggle, .parent_row = ndb_model_parent_row,
        .on_select = 0, .on_activate = ndb_model_on_activate,
    };
    if (ui->f.allow_input) ndb_handle_keyboard(app, db, &model, inp, ui->f.needs_redraw);

    NoteUi base_ui = *ui;
    if (db->ctx_open) base_ui.f.allow_input = 0;

    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("dir_browser"), r, UI_WF_ALLOW_TEXT_CLIP);
    draw_rect_fill(c, r, th->bar_bg);

    Rect body = r;
    i32 hdr_h = ui_sc(z, NDB_HDR_H_DP, NDB_HDR_H_MIN);
    Rect hdr = rect_cut_top(&body, hdr_h);
    draw_rect_fill(c, hdr, th->tab_bg);
    draw_rect_fill(c, rect_cut_top(&body, 1), th->bar_border);

    i32 btn_w = i32_max(hdr.h, ui_sc(z, NDB_BTN_W_DP, NDB_BTN_W_MIN));
    if (ndb_hdr_icon_btn(&base_ui, &hdr, btn_w, DRAW_ICON_CLOSE, 1, note_tr(app, STR("Close Folder Sidebar")))) {
        ndb_cancel_prompt(app, db, 0);
        db->ctx_open = 0;
        app->show_dir_browser = 0;
        note_app_mark_config_dirty(app, 0, ui->now_sec);
    }
    if (ndb_hdr_icon_btn(&base_ui, &hdr, btn_w, DRAW_ICON_REFRESH, 1, note_tr(app, STR("Refresh Folder")))) {
        ndb_reload_root(db);
    }

    ArenaTemp psc = scratch_begin(0, 0);
    char *up_dir = arena_push_raw(psc.arena, char, PATH_CAP);
    b32 can_up = ndb_parent_dir(db->root_dir, up_dir, PATH_CAP);
    if (ndb_hdr_icon_btn(&base_ui, &hdr, btn_w, DRAW_ICON_ARROW_UP, can_up, note_tr(app, STR("Parent Folder (..)")))) {
        cstr_copy_cstr(db->root_dir, PATH_CAP, up_dir);
        ndb_reload_root(db);
    }
    scratch_end(psc);

    i32 pad_x = ui_sc(z, NDB_PAD_X_DP, NDB_PAD_X_MIN);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    Rect title_r = rect_pad_xy(hdr, pad_x, 0);
    if (title_r.w > 2) {
        char *tbuf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
        Str tname = ui_ellipsize_text(ndb_dir_display_name(app, db->root_dir), OS_FONT_BOLD, f12,
                                      title_r.w, tbuf, NOTE_TIP_CAP);
        if (tname.len > 0) {
            i32 ty = hdr.y + (hdr.h - fm12.line_height) / 2;
            canvas_push_clip(c, title_r);
            draw_text(c, OS_FONT_BOLD, f12, title_r.x, ty, tname, th->text);
            canvas_pop_clip(c);
        }
        if (base_ui.f.allow_input && db->root_dir[0] &&
            ui_region_contains(hdr, inp->mouse_x, inp->mouse_y)) {
            note_set_hover_tooltip(app, str_from_cstr(db->root_dir),
                                   hdr.x + hdr.w / 2, hdr.y + hdr.h, 1, ui->now_sec);
            app->anchors.hit_tooltip = 1;
        }
    }

    ndb_draw_action_strip(&base_ui, db, &body);
    ndb_draw_filter_bar(&base_ui, db, &body);
    ndb_draw_prompt_bar(&base_ui, db, &body);
    ndb_draw_truncation_banner(&base_ui, db, &body);

    if (body.h <= 2 || body.w <= 2) {
        note_surface_end(c);
        ndb_draw_ctx_overlay(ui, db, r);
        return;
    }

    ndb_ensure_vis(db);
    db->tree.font_px = NDB_TREE_FONT_DP;
    i32 tfpx = ui_font_px(z, db->tree.font_px);
    OS_FontMetrics tfm = os_font_metrics(OS_FONT_MONO, tfpx);
    i32 lh = i32_max(1, tfm.line_height + ui_sc(z, WTREE_LINE_PAD_DP, WTREE_LINE_PAD_MIN));
    i32 sb_w = ui_sc(z, WTREE_SBAR_W_DP, WTREE_SBAR_MIN_W);
    Rect tree_body = rect_make(body.x, body.y, i32_max(0, body.w - sb_w), body.h);

    /* Forward mouse wheel over upper sidebar chrome into tree scroll without double-scrolling */
    if (base_ui.f.allow_input && ui_wheel_has_y(inp) &&
        ui_region_contains(r, inp->mouse_x, inp->mouse_y) &&
        !ui_region_contains(body, inp->mouse_x, inp->mouse_y)) {
        i32 vr = i32_max(1, tree_body.h / lh);
        i32 max_sr = i32_max(0, db->vis_count - vr);
        if (ui_wheel_scroll_i32(&db->tree.scroll_row, max_sr, inp->scroll_y, (f32)WTREE_WHEEL_ROWS, 1.0f)) {
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    b32 body_hot = base_ui.f.allow_input && ui_region_contains(tree_body, inp->mouse_x, inp->mouse_y);
    i32 pre_row = IDX_NONE;
    NdbNodeH pre_node = ndb_node_h_nil();
    if (body_hot && db->vis_count > 0 &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        i32 hr = db->tree.scroll_row + (inp->mouse_y - tree_body.y) / lh;
        if (hr >= 0 && hr < db->vis_count) {
            pre_row = hr;
            pre_node = db->vis_rows[hr];
        }
    }

    UiStyle tree_st = *base_ui.f.style;
    tree_st.input_bg = th->bar_bg;
    db->toggled_in_frame = 0;
    db->activated_in_frame = 0;
    w_tree_draw(&base_ui.f, &tree_st, &model, &db->tree, body, &app->frame);

    if (BASE_HANDLE_VALID_IN(pre_node, db->node_count)) {
        if (inp->btn_pressed[OS_MBTN_RIGHT]) {
            db->tree.sel_row = pre_row;
            db->prompt_mode = NDB_PROMPT_NONE;
            db->ctx_open = 1;
            db->ctx_x = inp->mouse_x;
            db->ctx_y = inp->mouse_y;
            db->ctx_row = pre_row;
            db->ctx_node = pre_node;
            ndb_claim_focus(app, db, NDB_FOCUS_TREE);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
            if (db->nodes[pre_node.v].is_dir) {
                ndb_claim_focus(app, db, NDB_FOCUS_TREE);
                if (!db->toggled_in_frame && ndb_toggle_node(db, pre_node)) {
                    ndb_ensure_vis(db);
                    i32 vis_r = i32_max(1, db->tree.last_vis_rows);
                    db->tree.scroll_row = i32_clamp(0, db->tree.scroll_row,
                                                    i32_max(0, db->vis_count - vis_r));
                    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
                }
            } else if (!db->activated_in_frame) {
                ndb_open_node(app, db, pre_node, 1);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        } else if (inp->btn_pressed[OS_MBTN_MIDDLE] && !db->nodes[pre_node.v].is_dir) {
            db->tree.sel_row = pre_row;
            ndb_open_node(app, db, pre_node, 0);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    if (db->vis_count == 0) {
        Str empty_msg = note_tr(app, (db->filter_box.len > 0) ? STR("(No matching files)") : STR("(Empty folder)"));
        OS_FontMetrics efm = os_font_metrics(OS_FONT_REGULAR, f12);
        i32 ew = os_text_width(OS_FONT_REGULAR, f12, empty_msg);
        i32 ex = tree_body.x + i32_max(pad_x, (tree_body.w - ew) / 2);
        i32 ey = tree_body.y + pad_x * 2;
        if (ey + efm.line_height <= tree_body.y + tree_body.h) {
            canvas_push_clip(c, tree_body);
            draw_text(c, OS_FONT_REGULAR, f12, ex, ey, empty_msg, th->muted_text);
            canvas_pop_clip(c);
        }
    }

    note_surface_end(c);
    ndb_draw_ctx_overlay(ui, db, r);
}
