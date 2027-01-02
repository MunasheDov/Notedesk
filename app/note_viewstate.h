#pragma once

/*
 * app/note_viewstate.h — Per-File Scroll Offset & Viewer State Persistence (Pure C11).
 *
 * Included once by app/note_views_dock.h (via app/note_views.c) right after
 * app/note_bincache.h and app/note_nav_hist.h.
 * Stores a versioned, CRC-32 checked binary LRU cache in <cache_dir>/viewstate.ndbin
 * covering Text, Markdown, Word, Hex, 3D/SVG/MTL Visual Preview, Spreadsheet Table,
 * JSON Tree, Binary Inspector, and SQLite Workbench state.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NVS_VERSION_V1         = 1u,
    NVS_VERSION_V2         = 2u,
    NVS_VERSION            = 3u,
    NVS_HDR_BYTES          = 16,
    NVS_HDR_LEN_OFF        = 8,
    NVS_HDR_CRC_OFF        = 12,
    NVS_MAGIC_B3           = 3,
    NVS_MAX_ENTRIES        = 128,
    NVS_MAX_MC             = NOTE_MC_MAX_CURSORS,
    NVS_MAX_FILE_BYTES     = 1024 * 1024,
    NVS_WRITE_BUF_CAP      = 1024 * 1024,
    NVS_RGB_MASK           = 0x00FFFFFFu,

    NVS_F_HAS_SEL          = 1u << 0,
    NVS_F_HAS_VIEW_ID      = 1u << 1,
    NVS_F_MD_WYSIWYG       = 1u << 2,
    NVS_F_WORD_MODE        = 1u << 3,
    NVS_F_WORD_PAGE_LAYOUT = 1u << 4,
    NVS_F_WORD_PAPER_A4    = 1u << 5,
    NVS_F_HEX_MODE         = 1u << 6,
    NVS_F_DOC_MODE_MANUAL  = 1u << 7,
    NVS_F_HAS_VIS          = 1u << 8,
    NVS_F_VIS_GRID         = 1u << 9,
    NVS_F_VIS_SPIN         = 1u << 10,
    NVS_F_VIS_FOCUSED      = 1u << 11,
    NVS_F_HAS_TABLE        = 1u << 12,
    NVS_F_TBL_HEADER       = 1u << 13,
    NVS_F_TBL_SORT_DESC    = 1u << 14,
    NVS_F_HAS_JSON         = 1u << 15,
    NVS_F_HAS_BIN          = 1u << 16,
    NVS_F_HAS_SQL          = 1u << 17,
    NVS_F_SQL_SIDEBAR      = 1u << 18,
    NVS_F_SQL_DDL          = 1u << 19,
    NVS_F_SQL_CONSOLE      = 1u << 20,
    NVS_F_HAS_MC           = 1u << 21,
    NVS_F_LANG_MANUAL      = 1u << 22,
};

typedef struct {
    i64 cur;
    i64 anc;
    u8  has_sel;
} NoteMcSnap;

typedef struct {
    char            path[PATH_CAP];
    u64             path_hash;
    u32             flags;
    u8              view_id;
    u8              doc_mode;
    u8              lang;
    u16             mc_count;
    i64             top_line;
    i32             top_subrow;
    f32             scroll_px_off;
    i32             scroll_x;
    i64             cursor;
    i64             sel_anchor;
    f32             word_margin_l_in;
    f32             word_margin_r_in;
    f32             word_first_indent_in;
    i64             hex_scroll_row;
    i64             hex_sel_off;
    NoteVisViewSnap vis;
    i64             tbl_scroll_row;
    i32             tbl_scroll_x;
    i64             tbl_cur_row;
    i32             tbl_cur_col;
    i64             tbl_anc_row;
    i32             tbl_anc_col;
    i32             tbl_sort_col;
    i32             active_sheet_idx;
    i32             json_scroll_row;
    i32             json_sel_node;
    NoteBinViewSnap bin;
    NoteSqlViewSnap sql;
    NoteMcSnap      mc_curs[NVS_MAX_MC];
} NoteFileViewState;

typedef struct {
    NoteFileViewState entries[NVS_MAX_ENTRIES];
    i32               count;
    u64               last_saved_hash;
    b32               loaded;
} NoteViewStateCache;

static inline void nvs_wr_f32(NdbcWriter *w, f32 v) {
    u32 bits = 0u;
    f32 safe = (v == v) ? v : 0.0f;
    mem_copy(&bits, &safe, sizeof(bits));
    ndbc_wr_u32(w, bits);
}

static inline f32 nvs_rd_f32(NdbcReader *r) {
    u32 bits = ndbc_rd_u32(r);
    f32 v = 0.0f;
    mem_copy(&v, &bits, sizeof(v));
    return (v == v) ? v : 0.0f;
}

static inline f32 nvs_safe_nonneg_f32(f32 v) {
    return (v == v && v > 0.0f) ? v : 0.0f;
}

static NoteViewStateCache *nvs_ensure_cache(NoteApp *app) {
    if (!app) return 0;
    if (!app->viewstate_cache) {
        app->viewstate_cache = os_mem_calloc(1u, sizeof(NoteViewStateCache));
    }
    return (NoteViewStateCache *)app->viewstate_cache;
}

static i32 nvs_find_entry(const NoteViewStateCache *c, const char *path, u64 phash) {
    if (!c || !path || !path[0]) return IDX_NONE;
    for (i32 i = 0; i < c->count && i < NVS_MAX_ENTRIES; ++i) {
        if (c->entries[i].path_hash == phash && cstr_eq(c->entries[i].path, path)) {
            return i;
        }
    }
    return IDX_NONE;
}

static b32 nvs_make_path(const NoteApp *app, char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    out[0] = 0;
    if (!app || !app->cache_dir[0]) return 0;
    isize dlen = cstr_len(app->cache_dir);
    while (dlen > 1 && (app->cache_dir[dlen - 1] == '/' || app->cache_dir[dlen - 1] == '\\')) {
        dlen--;
    }
    isize n = cstr_fmt(out, cap, "%.*s/viewstate.ndbin", (i32)dlen, app->cache_dir);
    if (n <= 0 || n >= cap) {
        out[0] = 0;
        return 0;
    }
    return 1;
}

static void nvs_write_entry_core(NdbcWriter *w, const NoteFileViewState *e, b32 with_path) {
    isize plen = 0;
    if (with_path) {
        plen = cstr_len(e->path);
        if (plen <= 0 || plen >= PATH_CAP) return;
    }

    u32 fl = e->flags;
    if (e->mc_count == 0u) fl &= ~(u32)NVS_F_HAS_MC;
    ndbc_wr_u32(w, fl);
    ndbc_wr_u8(w, e->view_id);
    ndbc_wr_u8(w, e->doc_mode);
    if (with_path) {
        ndbc_wr_u16(w, (u16)plen);
        ndbc_wr_bytes(w, e->path, plen);
    }

    ndbc_wr_u64(w, (u64)i64_max(0, e->top_line));
    ndbc_wr_u32(w, (u32)i32_max(0, e->top_subrow));
    nvs_wr_f32(w, nvs_safe_nonneg_f32(e->scroll_px_off));
    ndbc_wr_u32(w, (u32)i32_max(0, e->scroll_x));
    ndbc_wr_u64(w, (u64)i64_max(0, e->cursor));
    ndbc_wr_u64(w, (u64)i64_max(0, e->sel_anchor));
    nvs_wr_f32(w, e->word_margin_l_in);
    nvs_wr_f32(w, e->word_margin_r_in);
    nvs_wr_f32(w, e->word_first_indent_in);
    ndbc_wr_u64(w, (u64)i64_max(0, e->hex_scroll_row));
    ndbc_wr_u64(w, (u64)i64_max(0, e->hex_sel_off));

    if ((fl & (u32)NVS_F_HAS_VIS) != 0u) {
        nvs_wr_f32(w, e->vis.yaw);
        nvs_wr_f32(w, e->vis.pitch);
        nvs_wr_f32(w, e->vis.dist);
        nvs_wr_f32(w, e->vis.pan_x);
        nvs_wr_f32(w, e->vis.pan_y);
        nvs_wr_f32(w, e->vis.target_x);
        nvs_wr_f32(w, e->vis.target_y);
        nvs_wr_f32(w, e->vis.target_z);
        ndbc_wr_u32(w, (u32)e->vis.selected_obj);
        ndbc_wr_u8(w, e->vis.shade_mode);
        ndbc_wr_u8(w, e->vis.prev_solid_mode);
        ndbc_wr_u8(w, e->vis.cam_preset);
        ndbc_wr_u8(w, e->vis.ctrl_preset);
        nvs_wr_f32(w, e->vis.svg_zoom);
        nvs_wr_f32(w, e->vis.svg_pan_x);
        nvs_wr_f32(w, e->vis.svg_pan_y);
        ndbc_wr_u8(w, e->vis.svg_bg_mode);
        ndbc_wr_u32(w, e->vis.svg_custom_bg_rgb & (u32)NVS_RGB_MASK);
        ndbc_wr_u32(w, (u32)i32_max(0, e->vis.mtl_scroll_y));
    }

    if ((fl & (u32)NVS_F_HAS_TABLE) != 0u) {
        ndbc_wr_u64(w, (u64)i64_max(0, e->tbl_scroll_row));
        ndbc_wr_u32(w, (u32)i32_max(0, e->tbl_scroll_x));
        ndbc_wr_u64(w, (u64)i64_max(0, e->tbl_cur_row));
        ndbc_wr_u32(w, (u32)i32_max(0, e->tbl_cur_col));
        ndbc_wr_u64(w, (u64)i64_max(0, e->tbl_anc_row));
        ndbc_wr_u32(w, (u32)i32_max(0, e->tbl_anc_col));
        ndbc_wr_u32(w, (u32)e->tbl_sort_col);
        ndbc_wr_u32(w, (u32)i32_max(0, e->active_sheet_idx));
    }

    if ((fl & (u32)NVS_F_HAS_JSON) != 0u) {
        ndbc_wr_u32(w, (u32)i32_max(0, e->json_scroll_row));
        ndbc_wr_u32(w, (u32)e->json_sel_node);
    }

    if ((fl & (u32)NVS_F_HAS_BIN) != 0u) {
        ndbc_wr_u8(w, e->bin.active_tab);
        nvs_wr_f32(w, nvs_safe_nonneg_f32(e->bin.scroll_y));
        ndbc_wr_u32(w, (u32)e->bin.sel_row);
    }

    if ((fl & (u32)NVS_F_HAS_SQL) != 0u) {
        ndbc_wr_u32(w, (u32)e->sql.sel_obj);
        nvs_wr_f32(w, nvs_safe_nonneg_f32(e->sql.sidebar_scroll_y));
        ndbc_wr_u64(w, (u64)i64_max(0, e->sql.grid_scroll_row));
        ndbc_wr_u32(w, (u32)i32_max(0, e->sql.grid_scroll_x));
        ndbc_wr_u64(w, (u64)i64_max(0, e->sql.grid_cur_row));
        ndbc_wr_u32(w, (u32)i32_max(0, e->sql.grid_cur_col));
    }

    if ((fl & (u32)NVS_F_HAS_MC) != 0u) {
        u16 mc_n = (u16)i32_clamp(0, (i32)e->mc_count, NVS_MAX_MC);
        ndbc_wr_u16(w, mc_n);
        for (u16 i = 0u; i < mc_n; ++i) {
            ndbc_wr_u64(w, (u64)i64_max(0, e->mc_curs[i].cur));
            ndbc_wr_u64(w, (u64)i64_max(0, e->mc_curs[i].anc));
            ndbc_wr_u8(w, e->mc_curs[i].has_sel ? 1u : 0u);
        }
    }

    if ((fl & (u32)NVS_F_LANG_MANUAL) != 0u) {
        ndbc_wr_u8(w, e->lang);
    }
}

static void nvs_write_entry(NdbcWriter *w, const NoteFileViewState *e) {
    nvs_write_entry_core(w, e, 1);
}

static b32 nvs_read_entry_core(NdbcReader *r, NoteFileViewState *e, u32 version, b32 with_path) {
    mem_zero(e, sizeof(*e));
    u32 fl = ndbc_rd_u32(r);
    e->flags = fl;
    e->view_id = ndbc_rd_u8(r);
    e->doc_mode = ndbc_rd_u8(r);
    if (with_path) {
        u16 plen = ndbc_rd_u16(r);
        if (r->failed || plen == 0u || (isize)plen >= PATH_CAP || r->pos + (isize)plen > r->len) {
            r->failed = 1;
            return 0;
        }
        mem_copy(e->path, r->buf + r->pos, (usize)plen);
        e->path[plen] = 0;
        r->pos += (isize)plen;
        e->path_hash = hash64_str(str_make(e->path, (isize)plen));
    }

    e->top_line = (i64)ndbc_rd_u64(r);
    e->top_subrow = (i32)ndbc_rd_u32(r);
    e->scroll_px_off = nvs_rd_f32(r);
    e->scroll_x = (i32)ndbc_rd_u32(r);
    e->cursor = (i64)ndbc_rd_u64(r);
    e->sel_anchor = (i64)ndbc_rd_u64(r);
    e->word_margin_l_in = nvs_rd_f32(r);
    e->word_margin_r_in = nvs_rd_f32(r);
    e->word_first_indent_in = nvs_rd_f32(r);
    e->hex_scroll_row = (i64)ndbc_rd_u64(r);
    e->hex_sel_off = (i64)ndbc_rd_u64(r);

    if ((fl & (u32)NVS_F_HAS_VIS) != 0u) {
        e->vis.yaw = nvs_rd_f32(r);
        e->vis.pitch = nvs_rd_f32(r);
        e->vis.dist = nvs_rd_f32(r);
        e->vis.pan_x = nvs_rd_f32(r);
        e->vis.pan_y = nvs_rd_f32(r);
        e->vis.target_x = nvs_rd_f32(r);
        e->vis.target_y = nvs_rd_f32(r);
        e->vis.target_z = nvs_rd_f32(r);
        e->vis.selected_obj = (i32)ndbc_rd_u32(r);
        e->vis.shade_mode = ndbc_rd_u8(r);
        e->vis.prev_solid_mode = ndbc_rd_u8(r);
        e->vis.cam_preset = ndbc_rd_u8(r);
        e->vis.ctrl_preset = ndbc_rd_u8(r);
        e->vis.show_grid = ((fl & (u32)NVS_F_VIS_GRID) != 0u) ? 1 : 0;
        e->vis.spin_active = ((fl & (u32)NVS_F_VIS_SPIN) != 0u) ? 1 : 0;
        e->vis.preview_focused = ((fl & (u32)NVS_F_VIS_FOCUSED) != 0u) ? 1 : 0;
        e->vis.svg_zoom = nvs_rd_f32(r);
        e->vis.svg_pan_x = nvs_rd_f32(r);
        e->vis.svg_pan_y = nvs_rd_f32(r);
        e->vis.svg_bg_mode = ndbc_rd_u8(r);
        e->vis.svg_custom_bg_rgb = ndbc_rd_u32(r) & (u32)NVS_RGB_MASK;
        e->vis.mtl_scroll_y = (i32)ndbc_rd_u32(r);
    }

    if ((fl & (u32)NVS_F_HAS_TABLE) != 0u) {
        e->tbl_scroll_row = (i64)ndbc_rd_u64(r);
        e->tbl_scroll_x = (i32)ndbc_rd_u32(r);
        e->tbl_cur_row = (i64)ndbc_rd_u64(r);
        e->tbl_cur_col = (i32)ndbc_rd_u32(r);
        e->tbl_anc_row = (i64)ndbc_rd_u64(r);
        e->tbl_anc_col = (i32)ndbc_rd_u32(r);
        e->tbl_sort_col = (i32)ndbc_rd_u32(r);
        e->active_sheet_idx = (i32)ndbc_rd_u32(r);
    }

    if ((fl & (u32)NVS_F_HAS_JSON) != 0u) {
        e->json_scroll_row = (i32)ndbc_rd_u32(r);
        e->json_sel_node = (i32)ndbc_rd_u32(r);
    }

    if ((fl & (u32)NVS_F_HAS_BIN) != 0u) {
        e->bin.active_tab = ndbc_rd_u8(r);
        e->bin.scroll_y = nvs_rd_f32(r);
        e->bin.sel_row = (i32)ndbc_rd_u32(r);
    }

    if ((fl & (u32)NVS_F_HAS_SQL) != 0u) {
        e->sql.sel_obj = (i32)ndbc_rd_u32(r);
        e->sql.show_sidebar = ((fl & (u32)NVS_F_SQL_SIDEBAR) != 0u) ? 1 : 0;
        e->sql.show_ddl = ((fl & (u32)NVS_F_SQL_DDL) != 0u) ? 1 : 0;
        e->sql.show_sql = ((fl & (u32)NVS_F_SQL_CONSOLE) != 0u) ? 1 : 0;
        e->sql.sidebar_scroll_y = nvs_rd_f32(r);
        e->sql.grid_scroll_row = (i64)ndbc_rd_u64(r);
        e->sql.grid_scroll_x = (i32)ndbc_rd_u32(r);
        e->sql.grid_cur_row = (i64)ndbc_rd_u64(r);
        e->sql.grid_cur_col = (i32)ndbc_rd_u32(r);
    }

    if (version >= (u32)NVS_VERSION_V2 && (fl & (u32)NVS_F_HAS_MC) != 0u) {
        u16 mc_n = ndbc_rd_u16(r);
        if (r->failed || mc_n > (u16)NVS_MAX_MC) {
            r->failed = 1;
            return 0;
        }
        e->mc_count = mc_n;
        for (u16 i = 0u; i < mc_n; ++i) {
            e->mc_curs[i].cur = (i64)ndbc_rd_u64(r);
            e->mc_curs[i].anc = (i64)ndbc_rd_u64(r);
            e->mc_curs[i].has_sel = ndbc_rd_u8(r) ? 1u : 0u;
        }
    } else {
        e->flags &= ~(u32)NVS_F_HAS_MC;
        e->mc_count = 0u;
    }

    if (version >= (u32)NVS_VERSION && (fl & (u32)NVS_F_LANG_MANUAL) != 0u) {
        u8 lg = ndbc_rd_u8(r);
        e->lang = (lg < (u8)SYN_LANG_COUNT) ? lg : (u8)SYN_LANG_PLAIN;
    } else {
        e->flags &= ~(u32)NVS_F_LANG_MANUAL;
        e->lang = (u8)SYN_LANG_PLAIN;
    }

    return r->failed ? 0 : 1;
}

static b32 nvs_read_entry(NdbcReader *r, NoteFileViewState *e, u32 version) {
    return nvs_read_entry_core(r, e, version, 1);
}

static b32 nvs_read_file_into(const char *fpath, NoteViewStateCache *dst, u64 *out_payload_hash) {
    if (out_payload_hash) *out_payload_hash = 0u;
    if (!fpath || !fpath[0] || !dst) return 0;

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(fpath, NVS_MAX_FILE_BYTES, &data, &len) ||
        !data || len < NVS_HDR_BYTES + (isize)sizeof(u32)) {
        os_mem_free(data);
        return 0;
    }

    NdbcReader hr = { .buf = data, .len = len, .pos = 0, .failed = 0 };
    b32 magic_ok = (data[0] == 'N' && data[1] == 'D' && data[2] == 'V' && data[NVS_MAGIC_B3] == 'S') ? 1 : 0;
    hr.pos = (isize)sizeof(u32);
    u32 version = ndbc_rd_u32(&hr);
    u32 payload_len = ndbc_rd_u32(&hr);
    u32 stored_crc = ndbc_rd_u32(&hr);
    b32 ver_ok = (version == (u32)NVS_VERSION ||
                  version == (u32)NVS_VERSION_V2 ||
                  version == (u32)NVS_VERSION_V1) ? 1 : 0;
    if (!magic_ok || !ver_ok ||
        (isize)payload_len != len - NVS_HDR_BYTES ||
        base_crc32(data + NVS_HDR_BYTES, (usize)payload_len) != stored_crc) {
        os_mem_free(data);
        return 0;
    }

    NdbcReader pr = { .buf = data + NVS_HDR_BYTES, .len = (isize)payload_len, .pos = 0, .failed = 0 };
    u32 count = ndbc_rd_u32(&pr);
    if (pr.failed || count > (u32)NVS_MAX_ENTRIES) {
        os_mem_free(data);
        return 0;
    }

    dst->count = 0;
    for (u32 i = 0u; i < count; ++i) {
        NoteFileViewState *slot = &dst->entries[dst->count];
        if (!nvs_read_entry(&pr, slot, version)) break;
        if (nvs_find_entry(dst, slot->path, slot->path_hash) < 0) {
            dst->count++;
        }
    }

    b32 ok = (!pr.failed && pr.pos == pr.len) ? 1 : 0;
    if (ok && out_payload_hash) {
        *out_payload_hash = hash64_bytes(data + NVS_HDR_BYTES, (isize)payload_len);
    }
    os_mem_free(data);
    return ok;
}

void note_viewstate_free(NoteApp *app) {
    if (!app) return;
    note_named_sess_trash_free(app);
    if (app->viewstate_cache) {
        os_mem_free(app->viewstate_cache);
        app->viewstate_cache = 0;
    }
    if (app->sessions_ui) {
        os_mem_free(app->sessions_ui);
        app->sessions_ui = 0;
    }
}

b32 note_viewstate_load_disk(NoteApp *app) {
    if (!app || app->no_config || !app->cache_dir[0]) return 0;
    NoteViewStateCache *c = nvs_ensure_cache(app);
    if (!c) return 0;
    c->loaded = 1;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *fpath = arena_push(scratch.arena, char, PATH_CAP);
    if (!nvs_make_path(app, fpath, PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }

    NoteViewStateCache *tmp = arena_new(scratch.arena, NoteViewStateCache);
    u64 phash = 0u;
    b32 ok = nvs_read_file_into(fpath, tmp, &phash);
    if (ok) {
        if (tmp->count > 0) {
            mem_copy(c->entries, tmp->entries, (usize)tmp->count * sizeof(NoteFileViewState));
        }
        c->count = tmp->count;
        c->last_saved_hash = phash;
    }
    scratch_end(scratch);
    return ok;
}

b32 note_viewstate_save_disk(NoteApp *app) {
    if (!app || app->no_config || !app->cache_dir[0]) return 0;
    NoteViewStateCache *c = (NoteViewStateCache *)app->viewstate_cache;
    if (!c || c->count <= 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *fpath = arena_push(scratch.arena, char, PATH_CAP);
    if (!nvs_make_path(app, fpath, PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }

    u64 disk_hash = 0u;
    if (app->is_secondary_instance) {
        NoteViewStateCache *disk = arena_new(scratch.arena, NoteViewStateCache);
        if (nvs_read_file_into(fpath, disk, &disk_hash)) {
            for (i32 i = 0; i < disk->count && c->count < NVS_MAX_ENTRIES; ++i) {
                const NoteFileViewState *de = &disk->entries[i];
                if (nvs_find_entry(c, de->path, de->path_hash) < 0) {
                    c->entries[c->count++] = *de;
                }
            }
        }
    }

    u8 *raw = arena_push_raw(scratch.arena, u8, NVS_WRITE_BUF_CAP);
    NdbcWriter w = { .buf = raw, .len = 0, .cap = NVS_WRITE_BUF_CAP, .overflow = 0 };

    ndbc_wr_bytes(&w, "NDVS", (isize)sizeof(u32));
    ndbc_wr_u32(&w, (u32)NVS_VERSION);
    ndbc_wr_u32(&w, 0u);
    ndbc_wr_u32(&w, 0u);

    i32 cnt = i32_clamp(0, c->count, NVS_MAX_ENTRIES);
    ndbc_wr_u32(&w, (u32)cnt);
    for (i32 i = 0; i < cnt; ++i) {
        nvs_write_entry(&w, &c->entries[i]);
    }

    b32 ok = 0;
    if (!w.overflow && w.len >= NVS_HDR_BYTES) {
        u32 payload_len = (u32)(w.len - NVS_HDR_BYTES);
        u64 payload_hash = hash64_bytes(raw + NVS_HDR_BYTES, (isize)payload_len);
        b32 unchanged = app->is_secondary_instance
                            ? (disk_hash != 0u && payload_hash == disk_hash)
                            : (c->last_saved_hash != 0u && payload_hash == c->last_saved_hash);
        if (unchanged) {
            ok = 1;
        } else {
            os_fs_mkdir_p(app->cache_dir);
            u32 crc = base_crc32(raw + NVS_HDR_BYTES, (usize)payload_len);
            ndbc_wr_u32_at(raw + NVS_HDR_LEN_OFF, payload_len);
            ndbc_wr_u32_at(raw + NVS_HDR_CRC_OFF, crc);
            ok = os_fs_write_file_atomic(fpath, raw, w.len);
            if (ok) c->last_saved_hash = payload_hash;
        }
    }
    scratch_end(scratch);
    return ok;
}

static void nvs_capture_tab_into(const NoteTab *tab, NoteFileViewState *e) {
    mem_zero(e, sizeof(*e));
    if (!tab) return;
    if (tab->path[0]) {
        cstr_copy_cstr(e->path, PATH_CAP, tab->path);
        e->path_hash = hash64_str(str_from_cstr(e->path));
    }

    u32 fl = (u32)NVS_F_HAS_VIEW_ID;
    e->view_id = (u8)note_tab_derive_view_id(tab);
    e->doc_mode = (u8)tab->doc_mode;
    if (tab->lang_manual && tab->lang < SYN_LANG_COUNT) {
        fl |= (u32)NVS_F_LANG_MANUAL;
        e->lang = (u8)tab->lang;
    }
    if (tab->doc_mode_manual) fl |= (u32)NVS_F_DOC_MODE_MANUAL;
    if (tab->doc.has_sel) fl |= (u32)NVS_F_HAS_SEL;
    if (tab->md_wysiwyg) fl |= (u32)NVS_F_MD_WYSIWYG;
    if (tab->word_mode) fl |= (u32)NVS_F_WORD_MODE;
    if (tab->word_page_layout) fl |= (u32)NVS_F_WORD_PAGE_LAYOUT;
    if (tab->word_paper_a4) fl |= (u32)NVS_F_WORD_PAPER_A4;
    if (tab->hex_mode) fl |= (u32)NVS_F_HEX_MODE;

    e->top_line = i64_max(0, tab->top_line);
    e->top_subrow = i32_max(0, tab->top_subrow);
    e->scroll_px_off = nvs_safe_nonneg_f32(tab->scroll_px_off);
    e->scroll_x = i32_max(0, tab->scroll_x);
    e->cursor = i64_max(0, tab->doc.cursor);
    e->sel_anchor = i64_max(0, tab->doc.sel_anchor);
    e->word_margin_l_in = tab->word_margin_l_in;
    e->word_margin_r_in = tab->word_margin_r_in;
    e->word_first_indent_in = tab->word_first_indent_in;
    e->hex_scroll_row = i64_max(0, tab->hex_scroll_row);
    e->hex_sel_off = i64_max(0, tab->hex_sel_off);

    if (note_vis_preview_get_snap(tab, &e->vis)) {
        fl |= (u32)NVS_F_HAS_VIS;
        if (e->vis.show_grid) fl |= (u32)NVS_F_VIS_GRID;
        if (e->vis.spin_active) fl |= (u32)NVS_F_VIS_SPIN;
        if (e->vis.preview_focused) fl |= (u32)NVS_F_VIS_FOCUSED;
    }

    if (tab->table || tab->sheets) {
        fl |= (u32)NVS_F_HAS_TABLE;
        if (tab->table) {
            if (tab->table->has_header) fl |= (u32)NVS_F_TBL_HEADER;
            if (tab->table->sort_desc) fl |= (u32)NVS_F_TBL_SORT_DESC;
            e->tbl_scroll_row = i64_max(0, tab->table->scroll_row);
            e->tbl_scroll_x = i32_max(0, tab->table->scroll_x);
            e->tbl_cur_row = i64_max(0, tab->table->cur_row);
            e->tbl_cur_col = i32_max(0, tab->table->cur_col);
            e->tbl_anc_row = i64_max(0, tab->table->sel_anchor_row);
            e->tbl_anc_col = i32_max(0, tab->table->sel_anchor_col);
            e->tbl_sort_col = table_col_h_to_idx0(tab->table->sort_col);
        } else {
            fl |= (u32)NVS_F_TBL_HEADER;
            e->tbl_sort_col = IDX_NONE;
        }
        e->active_sheet_idx = tab->sheets ? i32_max(0, sheet_h_to_idx0(tab->sheets->active_sheet)) : 0;
    }

    if (note_json_tree_get_snap(tab, &e->json_scroll_row, &e->json_sel_node)) {
        fl |= (u32)NVS_F_HAS_JSON;
    }

    if (note_bin_view_get_snap(tab, &e->bin)) {
        fl |= (u32)NVS_F_HAS_BIN;
    }

    if (note_sqlite_view_get_snap(tab, &e->sql)) {
        fl |= (u32)NVS_F_HAS_SQL;
        if (e->sql.show_sidebar) fl |= (u32)NVS_F_SQL_SIDEBAR;
        if (e->sql.show_ddl) fl |= (u32)NVS_F_SQL_DDL;
        if (e->sql.show_sql) fl |= (u32)NVS_F_SQL_CONSOLE;
    }

    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (ext && ext->mc.count > 0 && ext->mc.mc_edit_gen == tab->doc.edit_gen) {
        i32 mc_n = i32_clamp(0, ext->mc.count, NVS_MAX_MC);
        if (mc_n > 0) {
            fl |= (u32)NVS_F_HAS_MC;
            e->mc_count = (u16)mc_n;
            for (i32 i = 0; i < mc_n; ++i) {
                e->mc_curs[i].cur = i64_max(0, ext->mc.curs[i].cur);
                e->mc_curs[i].anc = i64_max(0, ext->mc.curs[i].anc);
                e->mc_curs[i].has_sel = ext->mc.curs[i].has_sel ? 1u : 0u;
            }
        }
    }

    e->flags = fl;
}

void note_viewstate_capture_tab(NoteApp *app, const NoteTab *tab) {
    if (!app || !tab || tab->is_diff || tab->missing_file || !tab->path[0]) return;
    if (tab->is_scratch && !tab->scratch_has_file) return;
    isize plen = cstr_len(tab->path);
    if (plen <= 0 || plen >= PATH_CAP) return;

    NoteViewStateCache *c = nvs_ensure_cache(app);
    if (!c) return;

    u64 phash = hash64_str(str_make(tab->path, plen));
    i32 idx = nvs_find_entry(c, tab->path, phash);
    if (idx > 0) {
        mem_move(&c->entries[1], &c->entries[0], (usize)idx * sizeof(NoteFileViewState));
    } else if (idx < 0) {
        i32 keep = (c->count < NVS_MAX_ENTRIES) ? c->count : (NVS_MAX_ENTRIES - 1);
        if (keep > 0) {
            mem_move(&c->entries[1], &c->entries[0], (usize)keep * sizeof(NoteFileViewState));
        }
        c->count = keep + 1;
    }

    nvs_capture_tab_into(tab, &c->entries[0]);
}

static void nvs_seed_entry(NoteApp *app, const char *path, const NoteFileViewState *src) {
    if (!app || !path || !path[0] || !src) return;
    isize plen = cstr_len(path);
    if (plen <= 0 || plen >= PATH_CAP) return;
    NoteViewStateCache *c = nvs_ensure_cache(app);
    if (!c) return;

    u64 phash = hash64_str(str_make(path, plen));
    i32 idx = nvs_find_entry(c, path, phash);
    if (idx > 0) {
        mem_move(&c->entries[1], &c->entries[0], (usize)idx * sizeof(NoteFileViewState));
    } else if (idx < 0) {
        i32 keep = (c->count < NVS_MAX_ENTRIES) ? c->count : (NVS_MAX_ENTRIES - 1);
        if (keep > 0) {
            mem_move(&c->entries[1], &c->entries[0], (usize)keep * sizeof(NoteFileViewState));
        }
        c->count = keep + 1;
    }
    c->entries[0] = *src;
    cstr_copy_cstr(c->entries[0].path, PATH_CAP, path);
    c->entries[0].path_hash = phash;
}

void note_viewstate_capture_all(NoteApp *app) {
    if (!app || !app->tabs) return;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        if (i == app->active_tab) continue;
        note_viewstate_capture_tab(app, &app->tabs[i]);
    }
    if (app->active_tab >= 0 && app->active_tab < app->tab_count) {
        note_viewstate_capture_tab(app, &app->tabs[app->active_tab]);
    }
}

static void nvs_apply_view_mode(NoteTab *tab, const NoteFileViewState *e) {
    u32 fl = e->flags;
    b32 set_ok = 0;
    if ((fl & (u32)NVS_F_HAS_VIEW_ID) != 0u &&
        e->view_id < (u8)VIEW_COUNT && e->view_id != (u8)VIEW_DIFF) {
        set_ok = note_tab_set_view(0, tab, (NoteViewId)e->view_id);
    }
    if (!set_ok) {
        tab->hex_mode = ((fl & (u32)NVS_F_HEX_MODE) != 0u) ? 1 : 0;
        tab->word_mode = (!tab->doc.is_binary && (fl & (u32)NVS_F_WORD_MODE) != 0u) ? 1 : 0;
        tab->md_wysiwyg = (!tab->doc.is_binary && syn_lang_has_wysiwyg(tab->lang) &&
                           (fl & (u32)NVS_F_MD_WYSIWYG) != 0u) ? 1 : 0;
        note_tab_sync_view_id(tab);
    }

    tab->word_page_layout = ((fl & (u32)NVS_F_WORD_PAGE_LAYOUT) != 0u) ? 1 : 0;
    tab->word_paper_a4 = ((fl & (u32)NVS_F_WORD_PAPER_A4) != 0u) ? 1 : 0;
    if (e->word_margin_l_in == e->word_margin_l_in && e->word_margin_l_in > 0.0f) {
        tab->word_margin_l_in = f32_clamp(WRUL_MARGIN_MIN_IN, e->word_margin_l_in, WRUL_MARGIN_MAX_IN);
    }
    if (e->word_margin_r_in == e->word_margin_r_in && e->word_margin_r_in > 0.0f) {
        tab->word_margin_r_in = f32_clamp(WRUL_MARGIN_MIN_IN, e->word_margin_r_in, WRUL_MARGIN_MAX_IN);
    }
    if (e->word_first_indent_in == e->word_first_indent_in && e->word_first_indent_in >= 0.0f) {
        tab->word_first_indent_in = f32_clamp(0.0f, e->word_first_indent_in, WRUL_MARGIN_MAX_IN);
    }

    if ((fl & (u32)NVS_F_DOC_MODE_MANUAL) != 0u && e->doc_mode < (u8)NOTE_MODE_COUNT) {
        tab->doc_mode = (NoteDocMode)e->doc_mode;
        tab->doc_mode_manual = 1;
    } else {
        note_doc_mode_sync(tab);
    }
}

static void nvs_apply_entry_to_tab(NoteTab *tab, const NoteFileViewState *e) {
    if (!tab || !e) return;
    u32 fl = e->flags;

    /* Restore manual language override BEFORE applying view mode so VIEW_MD_HYBRID / VIEW_TABLE succeed */
    if (!tab->lang_manual && (fl & (u32)NVS_F_LANG_MANUAL) != 0u &&
        e->lang < (u8)SYN_LANG_COUNT) {
        tab->lang = (SynLang)e->lang;
        tab->lang_manual = 1;
        tab->custom_lang_id = 0;
        note_tab_free_syn_cache(tab);
    }

    /* Switch active sheet BEFORE applying view mode, scroll, cursor, or table state */
    if ((fl & (u32)NVS_F_HAS_TABLE) != 0u && tab->sheets &&
        e->active_sheet_idx >= 0 && e->active_sheet_idx < tab->sheets->count) {
        (void)note_sheet_book_switch(0, tab, e->active_sheet_idx);
    }

    nvs_apply_view_mode(tab, e);

    /* Text / Markdown / Word scroll & selection */
    i64 max_line = i64_max(0, doc_total_lines(&tab->doc) - 1);
    tab->top_line = i64_clamp(0, e->top_line, max_line);
    tab->top_subrow = i32_max(0, e->top_subrow);
    tab->scroll_px_off = nvs_safe_nonneg_f32(e->scroll_px_off);
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    tab->scroll_x = i32_max(0, e->scroll_x);
    tab->max_scroll_valid = 0;

    i64 cur = i64_clamp(0, e->cursor, tab->doc.total_bytes);
    tab->doc.cursor = cur;
    if ((fl & (u32)NVS_F_HAS_SEL) != 0u) {
        i64 anc = i64_clamp(0, e->sel_anchor, tab->doc.total_bytes);
        tab->doc.sel_anchor = anc;
        tab->doc.has_sel = (anc != cur) ? 1 : 0;
    } else {
        tab->doc.sel_anchor = cur;
        tab->doc.has_sel = 0;
    }
    tab->preferred_x_px = IDX_NONE;

    /* Multi-cursor secondary cursors & selections */
    if ((fl & (u32)NVS_F_HAS_MC) != 0u && e->mc_count > 0u) {
        NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
        if (ext) {
            i32 cnt = i32_clamp(0, (i32)e->mc_count, NOTE_MC_MAX_CURSORS);
            for (i32 i = 0; i < cnt; ++i) {
                i64 mc_cur = i64_clamp(0, e->mc_curs[i].cur, tab->doc.total_bytes);
                i64 mc_anc = e->mc_curs[i].has_sel
                                 ? i64_clamp(0, e->mc_curs[i].anc, tab->doc.total_bytes)
                                 : mc_cur;
                ext->mc.curs[i].cur = mc_cur;
                ext->mc.curs[i].anc = mc_anc;
                ext->mc.curs[i].has_sel = (e->mc_curs[i].has_sel && mc_anc != mc_cur) ? 1 : 0;
            }
            ext->mc.count = cnt;
            ext->mc.mc_edit_gen = tab->doc.edit_gen;
        }
    } else if (tab->v3_ext) {
        NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
        ext->mc.count = 0;
    }

    /* Hex viewer scroll & selection */
    i64 hex_max_row = (tab->doc.total_bytes > 0) ? ((tab->doc.total_bytes - 1) / (i64)NHEX_COLS) : 0;
    tab->hex_scroll_row = i64_clamp(0, e->hex_scroll_row, hex_max_row);
    tab->hex_sel_off = (tab->doc.total_bytes > 0) ? i64_clamp(0, e->hex_sel_off, tab->doc.total_bytes - 1) : 0;

    /* Spreadsheet / Table state */
    if ((fl & (u32)NVS_F_HAS_TABLE) != 0u) {
        NoteTableState *ts = note_tab_ensure_table_state(tab);
        if (ts) {
            i64 tmax_r = i64_max(0, doc_total_lines(&tab->doc) - 1);
            ts->has_header = ((fl & (u32)NVS_F_TBL_HEADER) != 0u) ? 1 : 0;
            ts->scroll_row = i64_clamp(0, e->tbl_scroll_row, tmax_r);
            ts->scroll_x = i32_max(0, e->tbl_scroll_x);
            ts->cur_row = i64_clamp(0, e->tbl_cur_row, tmax_r);
            ts->cur_col = i32_clamp(0, e->tbl_cur_col, NOTE_TBL_MAX_COLS - 1);
            ts->sel_anchor_row = i64_clamp(0, e->tbl_anc_row, tmax_r);
            ts->sel_anchor_col = i32_clamp(0, e->tbl_anc_col, NOTE_TBL_MAX_COLS - 1);
            ts->sort_col = (e->tbl_sort_col >= 0 && e->tbl_sort_col < NOTE_TBL_MAX_COLS) ? table_col_h_from_idx0(e->tbl_sort_col) : table_col_h_nil();
            ts->sort_desc = ((fl & (u32)NVS_F_TBL_SORT_DESC) != 0u) ? 1 : 0;
        }
    }

    /* Visual Preview (3D / SVG / MTL) */
    if ((fl & (u32)NVS_F_HAS_VIS) != 0u) {
        NoteVisViewSnap vs = e->vis;
        vs.show_grid = ((fl & (u32)NVS_F_VIS_GRID) != 0u) ? 1 : 0;
        vs.spin_active = ((fl & (u32)NVS_F_VIS_SPIN) != 0u) ? 1 : 0;
        vs.preview_focused = ((fl & (u32)NVS_F_VIS_FOCUSED) != 0u) ? 1 : 0;
        note_vis_preview_set_snap(tab, &vs);
    }

    /* JSON Tree */
    if ((fl & (u32)NVS_F_HAS_JSON) != 0u) {
        note_json_tree_set_snap(tab, e->json_scroll_row, e->json_sel_node);
    }

    /* Binary Inspector */
    if ((fl & (u32)NVS_F_HAS_BIN) != 0u) {
        note_bin_view_set_snap(tab, &e->bin);
    }

    /* SQLite Workbench */
    if ((fl & (u32)NVS_F_HAS_SQL) != 0u) {
        NoteSqlViewSnap ss = e->sql;
        ss.show_sidebar = ((fl & (u32)NVS_F_SQL_SIDEBAR) != 0u) ? 1 : 0;
        ss.show_ddl = ((fl & (u32)NVS_F_SQL_DDL) != 0u) ? 1 : 0;
        ss.show_sql = ((fl & (u32)NVS_F_SQL_CONSOLE) != 0u) ? 1 : 0;
        note_sqlite_view_set_snap(tab, &ss);
    }
}

b32 note_viewstate_apply_tab(NoteApp *app, NoteTab *tab) {
    if (!app || !tab || tab->is_diff || !tab->path[0]) return 0;
    NoteViewStateCache *c = (NoteViewStateCache *)app->viewstate_cache;
    if (!c) {
        (void)note_viewstate_load_disk(app);
        c = (NoteViewStateCache *)app->viewstate_cache;
    }
    if (!c || c->count <= 0) return 0;

    u64 phash = hash64_str(str_from_cstr(tab->path));
    i32 idx = nvs_find_entry(c, tab->path, phash);
    if (idx < 0) return 0;

    nvs_apply_entry_to_tab(tab, &c->entries[idx]);
    return 1;
}

void note_viewstate_transfer(NoteApp *app, const char *old_path, const char *new_path) {
    if (!app || !old_path || !old_path[0] || !new_path || !new_path[0]) return;
    if (cstr_eq(old_path, new_path)) return;
    isize nlen = cstr_len(new_path);
    if (nlen <= 0 || nlen >= PATH_CAP) return;

    NoteViewStateCache *c = (NoteViewStateCache *)app->viewstate_cache;
    if (!c || c->count <= 0) return;

    u64 ohash = hash64_str(str_from_cstr(old_path));
    i32 oidx = nvs_find_entry(c, old_path, ohash);
    if (oidx < 0) return;

    u64 nhash = hash64_str(str_make(new_path, nlen));
    i32 nidx = nvs_find_entry(c, new_path, nhash);
    if (nidx >= 0 && nidx != oidx) {
        if (nidx + 1 < c->count) {
            mem_move(&c->entries[nidx], &c->entries[nidx + 1],
                     (usize)(c->count - nidx - 1) * sizeof(NoteFileViewState));
        }
        c->count--;
        if (oidx > nidx) oidx--;
    }

    cstr_copy_cstr(c->entries[oidx].path, PATH_CAP, new_path);
    c->entries[oidx].path_hash = nhash;
    if (oidx > 0) {
        ArenaTemp scratch = scratch_begin(0, 0);
        NoteFileViewState *moved = arena_new(scratch.arena, NoteFileViewState);
        *moved = c->entries[oidx];
        mem_move(&c->entries[1], &c->entries[0], (usize)oidx * sizeof(NoteFileViewState));
        c->entries[0] = *moved;
        scratch_end(scratch);
    }
}

b32 note_viewstate_lookup_view(const NoteApp *app, const char *path,
                               NoteViewId *out_view, b32 *out_wysiwyg, b32 *out_word) {
    if (!app || !path || !path[0]) return 0;
    const NoteViewStateCache *c = (const NoteViewStateCache *)app->viewstate_cache;
    if (!c || c->count <= 0) return 0;
    u64 phash = hash64_str(str_from_cstr(path));
    i32 idx = nvs_find_entry(c, path, phash);
    if (idx < 0) return 0;
    const NoteFileViewState *e = &c->entries[idx];
    if (out_view) *out_view = ((e->flags & NVS_F_HAS_VIEW_ID) != 0u) ? (NoteViewId)e->view_id : VIEW_RAW;
    if (out_wysiwyg) *out_wysiwyg = ((e->flags & NVS_F_MD_WYSIWYG) != 0u) ? 1 : 0;
    if (out_word) *out_word = ((e->flags & NVS_F_WORD_MODE) != 0u) ? 1 : 0;
    return 1;
}
