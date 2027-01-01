#pragma once

/*
 * app/note_bincache.h — Versioned CRC-32 Binary Session Cache (.ndbin) (Pure C11).
 * Included once by app/note_views_dock.h (via app/note_views.c).
 * Keeps non-user-editable session tabs & split state in <cache_dir>/session.ndbin
 * so config.ini stays clean and human-editable. Zero libc/POSIX, Win64 stack safe.
 */

#include "base/base_inflate.h"

enum {
    NDBC_VERSION           = 1u,
    NDBC_HDR_BYTES         = 16,
    NDBC_SESS_HDR_BYTES    = 36,
    NDBC_TAB_FIXED_BYTES   = 32,
    NDBC_MAX_FILE_BYTES    = 512 * 1024,
    NDBC_WRITE_BUF_CAP     = 128 * 1024,
    NDBC_SHIFT_8           = 8u,
    NDBC_SHIFT_16          = 16u,
    NDBC_SHIFT_24          = 24u,
    NDBC_SHIFT_32          = 32u,
    NDBC_BYTE_MASK         = 0xFFu,
    NDBC_U32_MASK          = 0xFFFFFFFFu,
    NDBC_B3_OFF            = 3,
    NDBC_HDR_LEN_OFF       = 8,
    NDBC_HDR_CRC_OFF       = 12,
    NDBC_F_SCRATCH         = 1u << 0,
    NDBC_F_MD_WYSIWYG      = 1u << 1,
    NDBC_F_WORD_MODE       = 1u << 2,
    NDBC_F_HEX_MODE        = 1u << 3,
    NDBC_F_LANG_MANUAL     = 1u << 4,
};

static const f32 NDBC_SPLIT_MIN_RATIO = 0.2f;
static const f32 NDBC_SPLIT_MAX_RATIO = 0.8f;

typedef struct {
    u8   *buf;
    isize len;
    isize cap;
    b32   overflow;
} NdbcWriter;

typedef struct {
    const u8 *buf;
    isize     len;
    isize     pos;
    b32       failed;
} NdbcReader;

typedef struct {
    char path[PATH_CAP];
    u32  flags;
    u32  view_id;
    u32  lang;
    i64  cursor;
    i64  top_line;
} NdbcTabRec;

static inline void ndbc_wr_u8(NdbcWriter *w, u8 v) {
    if (w->overflow || w->len + 1 > w->cap) {
        w->overflow = 1;
        return;
    }
    w->buf[w->len++] = v;
}

static inline void ndbc_wr_u16(NdbcWriter *w, u16 v) {
    ndbc_wr_u8(w, (u8)(v & (u16)NDBC_BYTE_MASK));
    ndbc_wr_u8(w, (u8)((v >> NDBC_SHIFT_8) & (u16)NDBC_BYTE_MASK));
}

static inline void ndbc_wr_u32_at(u8 *dst, u32 v) {
    dst[0] = (u8)(v & (u32)NDBC_BYTE_MASK);
    dst[1] = (u8)((v >> NDBC_SHIFT_8) & (u32)NDBC_BYTE_MASK);
    dst[2] = (u8)((v >> NDBC_SHIFT_16) & (u32)NDBC_BYTE_MASK);
    dst[NDBC_B3_OFF] = (u8)((v >> NDBC_SHIFT_24) & (u32)NDBC_BYTE_MASK);
}

static inline void ndbc_wr_u32(NdbcWriter *w, u32 v) {
    if (w->overflow || w->len + (isize)sizeof(u32) > w->cap) {
        w->overflow = 1;
        return;
    }
    ndbc_wr_u32_at(w->buf + w->len, v);
    w->len += (isize)sizeof(u32);
}

static inline void ndbc_wr_u64(NdbcWriter *w, u64 v) {
    ndbc_wr_u32(w, (u32)(v & (u64)NDBC_U32_MASK));
    ndbc_wr_u32(w, (u32)(v >> NDBC_SHIFT_32));
}

static inline void ndbc_wr_bytes(NdbcWriter *w, const void *src, isize n) {
    if (n <= 0) return;
    if (w->overflow || w->len + n > w->cap) {
        w->overflow = 1;
        return;
    }
    mem_copy(w->buf + w->len, src, (usize)n);
    w->len += n;
}

static inline u8 ndbc_rd_u8(NdbcReader *r) {
    if (r->failed || r->pos + 1 > r->len) {
        r->failed = 1;
        return 0;
    }
    return r->buf[r->pos++];
}

static inline u16 ndbc_rd_u16(NdbcReader *r) {
    u16 b0 = (u16)ndbc_rd_u8(r);
    u16 b1 = (u16)ndbc_rd_u8(r);
    return (u16)(b0 | (u16)(b1 << NDBC_SHIFT_8));
}

static inline u32 ndbc_rd_u32(NdbcReader *r) {
    if (r->failed || r->pos + (isize)sizeof(u32) > r->len) {
        r->failed = 1;
        return 0;
    }
    const u8 *p = r->buf + r->pos;
    r->pos += (isize)sizeof(u32);
    return (u32)p[0] |
           ((u32)p[1] << NDBC_SHIFT_8) |
           ((u32)p[2] << NDBC_SHIFT_16) |
           ((u32)p[NDBC_B3_OFF] << NDBC_SHIFT_24);
}

static inline u64 ndbc_rd_u64(NdbcReader *r) {
    u64 lo = (u64)ndbc_rd_u32(r);
    u64 hi = (u64)ndbc_rd_u32(r);
    return lo | (hi << NDBC_SHIFT_32);
}

static b32 ndbc_make_session_path(const NoteApp *app, char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    out[0] = 0;
    if (!app || !app->cache_dir[0]) return 0;
    isize dlen = cstr_len(app->cache_dir);
    while (dlen > 1 && (app->cache_dir[dlen - 1] == '/' || app->cache_dir[dlen - 1] == '\\')) {
        dlen--;
    }
    isize n = cstr_fmt(out, cap, "%.*s/session.ndbin", (i32)dlen, app->cache_dir);
    if (n <= 0 || n >= cap) {
        out[0] = 0;
        return 0;
    }
    return 1;
}

static b32 ndbc_tab_is_persistable(const NoteTab *t) {
    if (!t || t->is_diff || !t->path[0]) return 0;
    return (!t->is_scratch || t->scratch_has_file) ? 1 : 0;
}

b32 note_bincache_save_session(const NoteApp *app) {
    if (!app || app->no_config || app->is_secondary_instance || !app->cache_dir[0]) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *sess_path = arena_push(scratch.arena, char, PATH_CAP);
    if (!ndbc_make_session_path(app, sess_path, PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }
    os_fs_mkdir_p(app->cache_dir);

    i32 saved_count = 0;
    i32 saved_active = 0;
    i32 saved_split = IDX_NONE;
    for (i32 i = 0; app->tabs && i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        if (!ndbc_tab_is_persistable(&app->tabs[i])) continue;
        if (i == app->active_tab) saved_active = saved_count;
        if (app->split_active && i == tab_h_to_idx0(app->split_tab)) saved_split = saved_count;
        saved_count++;
    }

    u8 *raw = arena_push_raw(scratch.arena, u8, NDBC_WRITE_BUF_CAP);
    NdbcWriter w = { .buf = raw, .len = 0, .cap = NDBC_WRITE_BUF_CAP, .overflow = 0 };

    /* 16-byte file header: magic "NDBC", version, payload_len (patched), crc32 (patched) */
    ndbc_wr_bytes(&w, "NDBC", (isize)sizeof(u32));
    ndbc_wr_u32(&w, (u32)NDBC_VERSION);
    ndbc_wr_u32(&w, 0u);
    ndbc_wr_u32(&w, 0u);

    /* 36-byte session header */
    ndbc_wr_u32(&w, (u32)saved_active);
    ndbc_wr_u32(&w, (u32)saved_count);
    ndbc_wr_u8(&w, (u8)((app->split_active && saved_split >= 0) ? 1u : 0u));
    ndbc_wr_u8(&w, (u8)(app->split_focus_right ? 1u : 0u));
    ndbc_wr_u16(&w, 0u);
    ndbc_wr_u32(&w, (u32)saved_split);
    u32 ratio_bits = 0u;
    f32 ratio_clamped = f32_clamp(NDBC_SPLIT_MIN_RATIO, app->split_ratio, NDBC_SPLIT_MAX_RATIO);
    mem_copy(&ratio_bits, &ratio_clamped, sizeof(ratio_bits));
    ndbc_wr_u32(&w, ratio_bits);
    ndbc_wr_u64(&w, (u64)i64_max(0, app->split_top_line));
    ndbc_wr_u64(&w, (u64)i64_max(0, app->split_cursor));

    /* Variable-length per-tab records */
    for (i32 i = 0; app->tabs && i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!ndbc_tab_is_persistable(t)) continue;
        isize plen = cstr_len(t->path);
        if (plen <= 0 || plen >= PATH_CAP) continue;
        u32 flags = 0u;
        if (t->is_scratch) flags |= (u32)NDBC_F_SCRATCH;
        if (syn_lang_has_wysiwyg(t->lang) && t->md_wysiwyg) flags |= (u32)NDBC_F_MD_WYSIWYG;
        if (t->word_mode) flags |= (u32)NDBC_F_WORD_MODE;
        if (t->hex_mode) flags |= (u32)NDBC_F_HEX_MODE;
        if (t->lang_manual) flags |= (u32)NDBC_F_LANG_MANUAL;

        ndbc_wr_u32(&w, flags);
        ndbc_wr_u32(&w, (u32)t->view_id);
        ndbc_wr_u32(&w, (u32)t->lang);
        ndbc_wr_u32(&w, (u32)plen);
        ndbc_wr_u64(&w, (u64)i64_max(0, t->doc.cursor));
        ndbc_wr_u64(&w, (u64)i64_max(0, t->top_line));
        ndbc_wr_bytes(&w, t->path, plen);
    }

    b32 ok = 0;
    if (!w.overflow && w.len >= NDBC_HDR_BYTES) {
        u32 payload_len = (u32)(w.len - NDBC_HDR_BYTES);
        u32 crc = base_crc32(raw + NDBC_HDR_BYTES, (usize)payload_len);
        ndbc_wr_u32_at(raw + NDBC_HDR_LEN_OFF, payload_len);
        ndbc_wr_u32_at(raw + NDBC_HDR_CRC_OFF, crc);
        ok = os_fs_write_file_atomic(sess_path, raw, w.len);
    }
    scratch_end(scratch);
    return ok;
}

i32 note_bincache_open_restored_tab(NoteApp *app, const char *path, b32 is_scratch,
                                    b32 md_wysiwyg, b32 word_mode, b32 hex_mode,
                                    b32 lang_manual, b32 restore_modes, u32 view_id,
                                    u32 lang, i64 cursor, i64 top_line) {
    if (!app || !app->tabs || !path || !path[0] || app->tab_count >= NOTE_MAX_TABS) return IDX_NONE;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTab *tmp = arena_new(scratch.arena, NoteTab);
    char *err = arena_push(scratch.arena, char, ERR_CAP);
    doc_init(&tmp->doc);
    cstr_copy_cstr(tmp->path, (isize)sizeof(tmp->path), path);
    b32 scr = (is_scratch || note_path_is_app_scratch(app, path)) ? 1 : 0;
    tmp->is_scratch = scr;
    i32 prev_ovl = app->overlay_count;
    if (!note_codec_open_into_tab(app, tmp, path, err, ERR_CAP)) {
        note_asset_store_free(&tmp->assets);
        note_sheet_book_free(&tmp->sheets);
        doc_free(&tmp->doc);
        scratch_end(scratch);
        return IDX_NONE;
    }

    i32 idx = app->tab_count++;
    for (i32 oi = prev_ovl; app->overlays && oi < app->overlay_count; ++oi) {
        if (tab_h_is_nil(app->overlays[oi].tab)) app->overlays[oi].tab = tab_h_from_idx0(idx);
    }
    NoteTab *t = &app->tabs[idx];
    *t = *tmp;
    t->tab_uid = ++app->next_tab_uid;
    cstr_copy_cstr(t->path, (isize)sizeof(t->path), path);
    t->is_scratch = scr;
    t->scratch_has_file = scr;
    t->disk_mtime_sec = scr ? 0 : os_fs_mtime_sec(path);
    t->preferred_x_px = IDX_NONE;

    note_undo_make_cache_path(app->cache_dir, path, 0,
                              t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
    (void)note_undo_load_disk(&t->doc, t->undo_cache_path);
    note_undo_mark_saved(t->doc.undo);

    b32 foreign = (t->codec_id != CODEC_ID_RAW_TEXT) ? 1 : 0;
    if (!foreign) note_app_apply_file_prefs(app, t);
    note_app_refresh_tab_meta(app, t);
    note_tab_detect_indent(app, t);

    if (lang_manual && lang < (u32)SYN_LANG_COUNT) {
        t->lang = (SynLang)lang;
        t->lang_manual = 1;
    }
    i64 cur_pos = i64_clamp(0, cursor, t->doc.total_bytes);
    t->doc.cursor = cur_pos;
    t->doc.sel_anchor = cur_pos;
    t->doc.has_sel = 0;

    i64 max_line = doc_total_lines(&t->doc) - 1;
    if (max_line < 0) max_line = 0;
    t->top_line = i64_clamp(0, top_line, max_line);

    if (!foreign) {
        t->md_wysiwyg = (syn_lang_has_wysiwyg(t->lang) && md_wysiwyg) ? 1 : 0;
        if (restore_modes) t->word_mode = (!t->doc.is_binary && word_mode) ? 1 : 0;
        note_app_apply_file_prefs(app, t);
    }
    if (restore_modes) t->hex_mode = hex_mode ? 1 : 0;
    note_tab_sync_view_id(t);
    if (restore_modes && view_id < (u32)VIEW_COUNT &&
        (view_id == (u32)VIEW_JSON_TREE || view_id == (u32)VIEW_VISUAL_PREVIEW ||
         view_id == (u32)VIEW_SQLITE || view_id == (u32)VIEW_BIN_INFO)) {
        (void)note_tab_set_view(0, t, (NoteViewId)view_id);
    }
    (void)note_viewstate_apply_tab(app, t);
    scratch_end(scratch);
    return idx;
}

static i32 ndbc_open_restored_tab(NoteApp *app, const NdbcTabRec *rec) {
    if (!rec) return IDX_NONE;
    return note_bincache_open_restored_tab(
        app, rec->path,
        (rec->flags & (u32)NDBC_F_SCRATCH) != 0u,
        (rec->flags & (u32)NDBC_F_MD_WYSIWYG) != 0u,
        (rec->flags & (u32)NDBC_F_WORD_MODE) != 0u,
        (rec->flags & (u32)NDBC_F_HEX_MODE) != 0u,
        (rec->flags & (u32)NDBC_F_LANG_MANUAL) != 0u,
        1, rec->view_id, rec->lang, rec->cursor, rec->top_line);
}

b32 note_bincache_load_session(NoteApp *app) {
    if (!app || app->no_config || !app->tabs || !app->cache_dir[0]) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *sess_path = arena_push(scratch.arena, char, PATH_CAP);
    if (!ndbc_make_session_path(app, sess_path, PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(sess_path, NDBC_MAX_FILE_BYTES, &data, &len) ||
        !data || len < NDBC_HDR_BYTES + NDBC_SESS_HDR_BYTES) {
        os_mem_free(data);
        scratch_end(scratch);
        return 0;
    }

    NdbcReader hr = { .buf = data, .len = len, .pos = 0, .failed = 0 };
    b32 magic_ok = (data[0] == 'N' && data[1] == 'D' && data[2] == 'B' && data[NDBC_B3_OFF] == 'C') ? 1 : 0;
    hr.pos = (isize)sizeof(u32);
    u32 version = ndbc_rd_u32(&hr);
    u32 payload_len = ndbc_rd_u32(&hr);
    u32 stored_crc = ndbc_rd_u32(&hr);
    if (!magic_ok || version != (u32)NDBC_VERSION ||
        (isize)payload_len != len - NDBC_HDR_BYTES ||
        base_crc32(data + NDBC_HDR_BYTES, (usize)payload_len) != stored_crc) {
        os_mem_free(data);
        scratch_end(scratch);
        return 0;
    }

    NdbcReader pr = { .buf = data + NDBC_HDR_BYTES, .len = (isize)payload_len, .pos = 0, .failed = 0 };
    i32 active_tab = (i32)ndbc_rd_u32(&pr);
    u32 tab_count = ndbc_rd_u32(&pr);
    b32 split_active = ndbc_rd_u8(&pr) ? 1 : 0;
    b32 split_focus_right = ndbc_rd_u8(&pr) ? 1 : 0;
    (void)ndbc_rd_u16(&pr);
    i32 split_tab_idx = (i32)ndbc_rd_u32(&pr);
    u32 ratio_bits = ndbc_rd_u32(&pr);
    f32 split_ratio = 0.0f;
    mem_copy(&split_ratio, &ratio_bits, sizeof(split_ratio));
    i64 split_top_line = (i64)ndbc_rd_u64(&pr);
    i64 split_cursor = (i64)ndbc_rd_u64(&pr);

    if (pr.failed || tab_count > (u32)NOTE_MAX_TABS) {
        os_mem_free(data);
        scratch_end(scratch);
        return 0;
    }

    NdbcTabRec *recs = (tab_count > 0u) ? arena_push(scratch.arena, NdbcTabRec, (isize)tab_count) : 0;
    for (u32 i = 0u; i < tab_count; ++i) {
        NdbcTabRec *rec = &recs[i];
        rec->flags = ndbc_rd_u32(&pr);
        rec->view_id = ndbc_rd_u32(&pr);
        rec->lang = ndbc_rd_u32(&pr);
        u32 plen = ndbc_rd_u32(&pr);
        rec->cursor = (i64)ndbc_rd_u64(&pr);
        rec->top_line = (i64)ndbc_rd_u64(&pr);
        if (pr.failed || plen == 0u || plen >= (u32)PATH_CAP || pr.pos + (isize)plen > pr.len) {
            pr.failed = 1;
            break;
        }
        mem_copy(rec->path, pr.buf + pr.pos, (usize)plen);
        rec->path[plen] = 0;
        pr.pos += (isize)plen;
    }
    os_mem_free(data);
    if (pr.failed || pr.pos != pr.len) {
        scratch_end(scratch);
        return 0;
    }

    i32 *idx_map = (tab_count > 0u) ? arena_push(scratch.arena, i32, (isize)tab_count) : 0;
    for (u32 i = 0u; i < tab_count; ++i) idx_map[i] = IDX_NONE;

    for (u32 i = 0u; i < tab_count && app->tab_count < NOTE_MAX_TABS; ++i) {
        const NdbcTabRec *rec = &recs[i];
        if (!rec->path[0]) continue;
        b32 is_scr = ((rec->flags & (u32)NDBC_F_SCRATCH) != 0u) ? 1 : 0;
        i32 dup_idx = IDX_NONE;
        for (i32 j = 0; j < app->tab_count; ++j) {
            if (cstr_eq(app->tabs[j].path, rec->path)) {
                dup_idx = j;
                break;
            }
        }
        if (dup_idx >= 0) {
            idx_map[i] = dup_idx;
            continue;
        }
        if (os_fs_mtime_sec(rec->path) <= 0) {
            if (!is_scr) {
                idx_map[i] = note_app_open_missing_tab(app, rec->path, 0,
                                                       "File not found on disk", 0);
            }
            continue;
        }
        idx_map[i] = ndbc_open_restored_tab(app, rec);
        if (idx_map[i] < 0 && !is_scr) {
            idx_map[i] = note_app_open_missing_tab(app, rec->path, 0,
                                                   "File could not be opened", 0);
        }
    }

    if (app->tab_count > 0) {
        i32 mapped_act = (active_tab >= 0 && (u32)active_tab < tab_count) ? idx_map[active_tab] : IDX_NONE;
        i32 want_act = (mapped_act >= 0) ? mapped_act : active_tab;
        app->active_tab = i32_clamp(0, want_act, app->tab_count - 1);
        note_app_apply_file_prefs(app, &app->tabs[app->active_tab]);

        i32 mapped_split = (split_tab_idx >= 0 && (u32)split_tab_idx < tab_count) ? idx_map[split_tab_idx] : IDX_NONE;
        if (split_active && mapped_split >= 0 && mapped_split < app->tab_count) {
            app->split_active = 1;
            app->split_tab = tab_h_from_idx0(mapped_split);
            app->split_focus_right = split_focus_right;
            app->split_ratio = f32_clamp(NDBC_SPLIT_MIN_RATIO, split_ratio, NDBC_SPLIT_MAX_RATIO);
            app->split_top_line = i64_max(0, split_top_line);
            app->split_cursor = i64_max(0, split_cursor);
        }
        note_app_sync_window_title(app);
    }

    scratch_end(scratch);
    return 1;
}
