#pragma once

/*
 * app/note_recovery.h — Unsaved-Edit Crash Recovery Journal (.ndrec) (Pure C11).
 *
 * Debounced (3s) atomic dirty-buffer snapshots for real files, CRC-32 verified on open,
 * zero overhead when clean, zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_inflate.h"
#include "app/note_v3_ext.h"
#include "app/note_ui.h"

enum {
    NREC_MAGIC          = 0x3152444Eu, /* "NDR1" little-endian */
    NREC_VERSION        = 1u,
    NREC_HDR_BYTES      = 36,
    NREC_MAX_DOC_BYTES  = 16 * 1024 * 1024,
    NREC_MAX_FILE_BYTES = NREC_MAX_DOC_BYTES + PATH_CAP + NREC_HDR_BYTES,
    NREC_CMP_CHUNK_SZ   = 4096,
    NREC_SHIFT_8        = 8u,
    NREC_SHIFT_16       = 16u,
    NREC_SHIFT_24       = 24u,
    NREC_SHIFT_32       = 32u,
    NREC_BYTE_MASK      = 0xFFu,
    NREC_U32_MASK       = 0xFFFFFFFFu,
    NREC_B3_OFF         = 3,
    NREC_OFF_MAGIC      = 0,
    NREC_OFF_VER        = 4,
    NREC_OFF_MTIME      = 8,
    NREC_OFF_CURSOR     = 16,
    NREC_OFF_PATH_LEN   = 24,
    NREC_OFF_DATA_LEN   = 28,
    NREC_OFF_CRC32      = 32,
};

static const f64 NREC_DEBOUNCE_SEC = 3.0;

static inline void nrec_wr_u32(u8 *dst, u32 v) {
    dst[0] = (u8)(v & (u32)NREC_BYTE_MASK);
    dst[1] = (u8)((v >> NREC_SHIFT_8) & (u32)NREC_BYTE_MASK);
    dst[2] = (u8)((v >> NREC_SHIFT_16) & (u32)NREC_BYTE_MASK);
    dst[NREC_B3_OFF] = (u8)((v >> NREC_SHIFT_24) & (u32)NREC_BYTE_MASK);
}

static inline void nrec_wr_u64(u8 *dst, u64 v) {
    nrec_wr_u32(dst, (u32)(v & (u64)NREC_U32_MASK));
    nrec_wr_u32(dst + sizeof(u32), (u32)(v >> NREC_SHIFT_32));
}

static inline u32 nrec_rd_u32(const u8 *src) {
    return (u32)src[0] |
           ((u32)src[1] << NREC_SHIFT_8) |
           ((u32)src[2] << NREC_SHIFT_16) |
           ((u32)src[NREC_B3_OFF] << NREC_SHIFT_24);
}

static inline u64 nrec_rd_u64(const u8 *src) {
    u64 lo = (u64)nrec_rd_u32(src);
    u64 hi = (u64)nrec_rd_u32(src + sizeof(u32));
    return lo | (hi << NREC_SHIFT_32);
}

static b32 nrec_tab_eligible(const NoteTab *tab) {
    if (!tab) return 0;
    if (tab->is_scratch || tab->is_diff || tab->is_virtual_doc) return 0;
    if (tab->doc.is_binary || !tab->path[0]) return 0;
    if (tab->doc.total_bytes < 0 || tab->doc.total_bytes > (i64)NREC_MAX_DOC_BYTES) return 0;
    return 1;
}

static b32 nrec_make_paths(const NoteApp *app, const char *file_path,
                           char *out_dir, isize dir_cap,
                           char *out_file, isize file_cap) {
    if (out_dir && dir_cap > 0) out_dir[0] = 0;
    if (out_file && file_cap > 0) out_file[0] = 0;
    if (!app || !app->cache_dir[0] || !file_path || !file_path[0]) return 0;

    isize dlen = cstr_len(app->cache_dir);
    while (dlen > 1 && (app->cache_dir[dlen - 1] == '/' || app->cache_dir[dlen - 1] == '\\')) {
        dlen--;
    }
    if (out_dir && dir_cap > 1) {
        isize dn = cstr_fmt(out_dir, dir_cap, "%.*s/recovery", (i32)dlen, app->cache_dir);
        if (dn <= 0 || dn >= dir_cap) {
            out_dir[0] = 0;
            return 0;
        }
    }
    if (out_file && file_cap > 1) {
        u64 h = hash64_bytes(file_path, cstr_len(file_path));
        isize fn = cstr_fmt(out_file, file_cap, "%.*s/recovery/rec_%016llx.ndrec",
                            (i32)dlen, app->cache_dir, (u64)h);
        if (fn <= 0 || fn >= file_cap) {
            out_file[0] = 0;
            return 0;
        }
    }
    return 1;
}

static b32 nrec_doc_differs_from_bytes(const NoteDoc *doc, const u8 *buf, i64 len) {
    if (!doc) return 1;
    if (doc->total_bytes != len) return 1;
    if (len <= 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *chunk = arena_push_raw(scratch.arena, u8, NREC_CMP_CHUNK_SZ);
    b32 diff = 0;
    i64 pos = 0;
    while (pos < len) {
        i64 to_read = i64_min((i64)NREC_CMP_CHUNK_SZ, len - pos);
        i64 got = doc_read_bytes(doc, pos, chunk, to_read);
        if (got != to_read || !mem_eq(chunk, buf + pos, (usize)got)) {
            diff = 1;
            break;
        }
        pos += got;
    }
    scratch_end(scratch);
    return diff;
}

static b32 nrec_write_tab(const NoteApp *app, NoteTab *tab, NoteTabV3Ext *ext,
                          const char *rec_dir, const char *rec_path,
                          b32 *io_dir_made, f64 now_sec) {
    isize path_len = cstr_len(tab->path);
    i64 data_len = tab->doc.total_bytes;
    if (path_len <= 0 || path_len >= PATH_CAP ||
        data_len < 0 || data_len > (i64)NREC_MAX_DOC_BYTES) {
        return 0;
    }

    isize payload_len = path_len + (isize)data_len;
    isize total_len = (isize)NREC_HDR_BYTES + payload_len;
    u8 *raw = (u8 *)os_mem_alloc((usize)total_len);
    if (!raw) return 0;

    nrec_wr_u32(raw + NREC_OFF_MAGIC, (u32)NREC_MAGIC);
    nrec_wr_u32(raw + NREC_OFF_VER, (u32)NREC_VERSION);
    nrec_wr_u64(raw + NREC_OFF_MTIME, (u64)tab->disk_mtime_sec);
    nrec_wr_u64(raw + NREC_OFF_CURSOR, (u64)i64_max(0, tab->doc.cursor));
    nrec_wr_u32(raw + NREC_OFF_PATH_LEN, (u32)path_len);
    nrec_wr_u32(raw + NREC_OFF_DATA_LEN, (u32)data_len);
    nrec_wr_u32(raw + NREC_OFF_CRC32, 0u);

    mem_copy(raw + NREC_HDR_BYTES, tab->path, (usize)path_len);
    if (data_len > 0) {
        i64 got = doc_read_bytes(&tab->doc, 0, raw + NREC_HDR_BYTES + path_len, data_len);
        if (got != data_len) {
            os_mem_free(raw);
            return 0;
        }
    }

    u32 crc = base_crc32(raw + NREC_HDR_BYTES, (usize)payload_len);
    nrec_wr_u32(raw + NREC_OFF_CRC32, crc);

    if (io_dir_made && !*io_dir_made) {
        os_fs_mkdir_p(rec_dir);
        *io_dir_made = 1;
    }
    b32 ok = os_fs_write_file_atomic_fast(rec_path, raw, total_len);
    os_mem_free(raw);

    ext->last_rec_write_sec = now_sec;
    if (ok) {
        ext->last_rec_gen = tab->doc.edit_gen;
        ext->recovery_base_mtime = tab->disk_mtime_sec;
        cstr_copy_cstr(ext->recovery_path, (isize)sizeof(ext->recovery_path), rec_path);
    }
    (void)app;
    return ok;
}

void note_recovery_poll(NoteApp *app, f64 now_sec) {
    if (!app || !app->tabs || app->tab_count <= 0 || !app->cache_dir[0]) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *rec_dir = 0;
    char *rec_path = 0;
    b32 dir_made = 0;

    for (i32 i = 0; i < app->tab_count; ++i) {
        NoteTab *tab = &app->tabs[i];
        if (!tab->doc.dirty) continue;
        if (!nrec_tab_eligible(tab)) continue;

        NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
        if (!ext) continue;
        if (tab->doc.edit_gen == ext->last_rec_gen && ext->recovery_path[0]) continue;
        if (now_sec - ext->last_rec_write_sec < NREC_DEBOUNCE_SEC) continue;

        if (!rec_dir) {
            rec_dir = arena_push(scratch.arena, char, PATH_CAP);
            rec_path = arena_push(scratch.arena, char, PATH_CAP);
            if (!rec_dir || !rec_path) break;
        }
        if (!nrec_make_paths(app, tab->path, rec_dir, PATH_CAP, rec_path, PATH_CAP)) continue;
        (void)nrec_write_tab(app, tab, ext, rec_dir, rec_path, &dir_made, now_sec);
    }
    scratch_end(scratch);
}

void note_recovery_clear_tab(NoteApp *app, NoteTab *tab) {
    if (!tab) return;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *rec_path = arena_push(scratch.arena, char, PATH_CAP);
    if (ext && ext->recovery_path[0]) {
        (void)os_fs_remove(ext->recovery_path);
    }
    if (rec_path && app && app->cache_dir[0] && tab->path[0] &&
        !tab->is_scratch && !tab->is_diff &&
        nrec_make_paths(app, tab->path, 0, 0, rec_path, PATH_CAP)) {
        if (!ext || !ext->recovery_path[0] || !cstr_eq(ext->recovery_path, rec_path)) {
            (void)os_fs_remove(rec_path);
        }
    }
    scratch_end(scratch);

    if (ext) {
        ext->recovery_active = 0;
        ext->recovery_base_mtime = 0;
        ext->last_rec_gen = tab->doc.edit_gen;
        ext->recovery_path[0] = 0;
    }
}

b32 note_recovery_try_restore(NoteApp *app, NoteTab *tab) {
    if (!app || !tab || !app->cache_dir[0] || !nrec_tab_eligible(tab)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *rec_path = arena_push(scratch.arena, char, PATH_CAP);
    if (!rec_path || !nrec_make_paths(app, tab->path, 0, 0, rec_path, PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }

    u8 *raw = 0;
    isize raw_len = 0;
    if (!os_fs_read_file(rec_path, NREC_MAX_FILE_BYTES, &raw, &raw_len) || !raw) {
        scratch_end(scratch);
        return 0;
    }

    b32 valid = 0;
    i64 base_mtime = 0;
    i64 saved_cursor = 0;
    u32 path_len = 0u;
    u32 data_len = 0u;
    if (raw_len >= (isize)NREC_HDR_BYTES) {
        u32 magic = nrec_rd_u32(raw + NREC_OFF_MAGIC);
        u32 ver = nrec_rd_u32(raw + NREC_OFF_VER);
        base_mtime = (i64)nrec_rd_u64(raw + NREC_OFF_MTIME);
        saved_cursor = (i64)nrec_rd_u64(raw + NREC_OFF_CURSOR);
        path_len = nrec_rd_u32(raw + NREC_OFF_PATH_LEN);
        data_len = nrec_rd_u32(raw + NREC_OFF_DATA_LEN);
        u32 stored_crc = nrec_rd_u32(raw + NREC_OFF_CRC32);

        isize tab_plen = cstr_len(tab->path);
        if (magic == (u32)NREC_MAGIC && ver == (u32)NREC_VERSION &&
            path_len > 0u && path_len < (u32)PATH_CAP &&
            (isize)path_len == tab_plen &&
            data_len <= (u32)NREC_MAX_DOC_BYTES) {
            isize payload_len = (isize)path_len + (isize)data_len;
            if ((isize)NREC_HDR_BYTES + payload_len == raw_len &&
                mem_eq(raw + NREC_HDR_BYTES, tab->path, (usize)path_len)) {
                u32 calc_crc = base_crc32(raw + NREC_HDR_BYTES, (usize)payload_len);
                if (calc_crc == stored_crc) valid = 1;
            }
        }
    }

    if (!valid) {
        os_mem_free(raw);
        scratch_end(scratch);
        return 0;
    }

    const u8 *rec_data = raw + NREC_HDR_BYTES + (isize)path_len;
    if (!nrec_doc_differs_from_bytes(&tab->doc, rec_data, (i64)data_len)) {
        (void)os_fs_remove(rec_path);
        os_mem_free(raw);
        scratch_end(scratch);
        return 0;
    }

    b32 had_bom = tab->doc.has_bom;
    NoteEol orig_eol = tab->doc.eol;
    NoteEncoding orig_enc = tab->doc.encoding;
    doc_set_text_mem_with_encoding(&tab->doc, str_make(rec_data, (isize)data_len), NOTE_ENC_UTF8, 1);
    cstr_copy_cstr(tab->doc.orig_path, (isize)sizeof(tab->doc.orig_path), tab->path);
    tab->doc.encoding = orig_enc;
    tab->doc.has_bom = had_bom;
    if (data_len == 0u) tab->doc.eol = orig_eol;

    tab->doc.clean_bytes = IDX_NONE;
    tab->doc.has_clean_hash = 0;
    tab->doc.edit_gen++;
    tab->doc.dirty = 1;

    i64 cur = i64_clamp(0, saved_cursor, tab->doc.total_bytes);
    tab->doc.cursor = cur;
    tab->doc.sel_anchor = cur;
    tab->doc.has_sel = 0;
    tab->doc.preferred_x = IDX_NONE;

    tab->sel_stat_gen = 0;
    tab->brk_cache_gen = 0;
    tab->max_scroll_valid = 0;
    app->fast_paint.valid = 0;
    app->find_query_hash = 0;

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (ext) {
        ext->recovery_active = 1;
        ext->recovery_base_mtime = base_mtime;
        ext->last_rec_gen = tab->doc.edit_gen;
        ext->last_rec_write_sec = os_now_sec();
        cstr_copy_cstr(ext->recovery_path, (isize)sizeof(ext->recovery_path), rec_path);
    }

    os_mem_free(raw);
    scratch_end(scratch);
    return 1;
}

void note_recovery_discard_tab(NoteApp *app, NoteTab *tab) {
    if (!app || !tab) return;
    note_recovery_clear_tab(app, tab);

    i32 idx = IDX_NONE;
    if (app->tabs) {
        for (i32 i = 0; i < app->tab_count; ++i) {
            if (&app->tabs[i] == tab) {
                idx = i;
                break;
            }
        }
    }
    if (idx >= 0) {
        if (idx == app->active_tab) {
            (void)note_app_reload_active_tab(app);
        } else {
            i32 prev = app->active_tab;
            app->active_tab = idx;
            (void)note_app_reload_active_tab(app);
            app->active_tab = prev;
        }
    }
    app->fast_paint.valid = 0;
}
