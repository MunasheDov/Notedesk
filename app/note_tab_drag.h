#pragma once

/*
 * app/note_tab_drag.h — Single-Instance CLI Forwarding & Cross-Window Tab Transfer/IPC (Pure C11).
 *
 * Implements:
 *   1. Binary `.ndtab` transfer snapshots (NDT2 with backwards-compatible NDT1 reader:
 *      path-only zero-copy for clean real files, CRC-32 payload for dirty/scratch up to 64 MiB,
 *      preserving selection, scroll_x, top_subrow, codec_id, view_id, language, and flags).
 *   2. Cross-window IPC handlers (`QUERY_WINDOW_RECT`, `OPEN_CLI_FILES`, `TAB_DRAG_HOVER`,
 *      `TAB_DRAG_LEAVE`, `TAB_ADOPT`).
 *   3. Cached sibling discovery + OS Z-order-aware drop targeting & live hover sync.
 *   4. Single-instance CLI file forwarding (`note_single_inst_try_forward_current_cli`).
 *
 * UI state machine, live animated reorder, 1-tab live window move, and floating OS preview card
 * live in app/note_tab_drag_ui.h. Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_inflate.h"
#include "app/note_ui.h"
#include "app/note_instances.h"

enum {
    NTX_MAGIC              = 0x3154444Eu, /* "NDT1" little-endian */
    NTX_VERSION_V1         = 1u,
    NTX_VERSION            = 2u,
    NTX_HDR_BYTES_V1       = 52,
    NTX_HDR_BYTES          = 72,
    NTX_MAX_PAYLOAD_BYTES  = 64 * 1024 * 1024,
    NTX_MAX_FILE_BYTES     = NTX_MAX_PAYLOAD_BYTES + PATH_CAP + NTX_HDR_BYTES,
    NTX_SHIFT_8            = 8u,
    NTX_SHIFT_16           = 16u,
    NTX_SHIFT_24           = 24u,
    NTX_SHIFT_32           = 32u,
    NTX_BYTE_MASK          = 0xFFu,
    NTX_U32_MASK           = 0xFFFFFFFFu,
    NTX_B3_OFF             = 3,
    NTX_OFF_MAGIC          = 0,
    NTX_OFF_VER            = 4,
    NTX_OFF_FLAGS          = 8,
    NTX_OFF_LANG           = 12,
    NTX_OFF_VIEW_ID        = 16,
    NTX_OFF_PATH_LEN       = 20,
    NTX_OFF_CURSOR         = 24,
    NTX_OFF_TOP_LINE       = 32,
    NTX_OFF_PAYLOAD_LEN    = 40,
    NTX_OFF_CRC32          = 48,
    NTX_OFF_SEL_ANCHOR     = 52,
    NTX_OFF_SCROLL_X       = 60,
    NTX_OFF_TOP_SUBROW     = 64,
    NTX_OFF_CODEC_ID       = 68,
    NTX_F_SCRATCH          = 1u << 0,
    NTX_F_DIRTY            = 1u << 1,
    NTX_F_LANG_MANUAL      = 1u << 2,
    NTX_F_MD_WYSIWYG       = 1u << 3,
    NTX_F_WORD_MODE        = 1u << 4,
    NTX_F_HEX_MODE         = 1u << 5,
    NTX_F_HAS_PAYLOAD      = 1u << 6,
    NTX_F_HAS_SEL          = 1u << 7,
    NTD_IPC_REPLY_CAP      = 512,
    NTD_IPC_REQ_CAP        = 32768,
    NTD_MAX_CAND_EPS       = 24,
    NTD_ADOPT_PFX_LEN      = 10,
    NTD_HOVER_PFX_LEN      = 15,
    NTD_FILE_PFX_LEN       = 5,
    NTD_SESS_PFX_LEN       = 13,
    NTD_CLI_SESS_PFX_LEN   = 10,
    NTD_POS_BUF_CAP        = 64,
    NTD_SPAWN_ARGC         = 5,
    NTD_RECT_PFX_LEN       = 8,
    NTD_CLI_MAX_FILES      = 128,
    NTD_RECT_MIN_FIELDS    = 4,
    NTD_RECT_MAX_FIELDS    = 6,
    NTD_RECT_IDX_TABS_H    = 4,
    NTD_RECT_IDX_PID       = 5,
    NTD_SIB_BAR_PAD_TOP    = 16,
    NTD_SIB_BAR_PAD_BOT    = 28,
    NTD_SIB_BAR_MIN_H      = 48,
    NTD_HOVER_MIN_DX       = 4,
    NTD_HOVER_REQ_CAP      = 160,
    NTD_DEF_TABS_H         = 34,
};

static const f64 NTD_SIB_REFRESH_SEC    = 0.60;
static const f64 NTD_HOVER_THROTTLE_SEC = 0.032;
static const f64 NTD_INCOMING_TTL_SEC   = 0.65;
static const f64 NTD_HOVER_HEARTBEAT_S  = 0.30;

static u32 g_note_tab_xfer_seq = 0u;

/* ---- Little-Endian Serialization Helpers ---- */

static inline void ntx_wr_u32(u8 *dst, u32 v) {
    dst[0] = (u8)(v & (u32)NTX_BYTE_MASK);
    dst[1] = (u8)((v >> NTX_SHIFT_8) & (u32)NTX_BYTE_MASK);
    dst[2] = (u8)((v >> NTX_SHIFT_16) & (u32)NTX_BYTE_MASK);
    dst[NTX_B3_OFF] = (u8)((v >> NTX_SHIFT_24) & (u32)NTX_BYTE_MASK);
}

static inline void ntx_wr_u64(u8 *dst, u64 v) {
    ntx_wr_u32(dst, (u32)(v & (u64)NTX_U32_MASK));
    ntx_wr_u32(dst + sizeof(u32), (u32)(v >> NTX_SHIFT_32));
}

static inline u32 ntx_rd_u32(const u8 *src) {
    return (u32)src[0] |
           ((u32)src[1] << NTX_SHIFT_8) |
           ((u32)src[2] << NTX_SHIFT_16) |
           ((u32)src[NTX_B3_OFF] << NTX_SHIFT_24);
}

static inline u64 ntx_rd_u64(const u8 *src) {
    u64 lo = (u64)ntx_rd_u32(src);
    u64 hi = (u64)ntx_rd_u32(src + sizeof(u32));
    return lo | (hi << NTX_SHIFT_32);
}

static inline b32 note_tab_xfer_is_empty_scratch(const NoteTab *t) {
    return (t && !t->is_diff && t->is_scratch && !t->scratch_has_file &&
            t->doc.total_bytes == 0 && !t->doc.dirty) ? 1 : 0;
}

static inline void note_tab_drag_default_ep(const char *cache_dir, char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
#ifdef _WIN32
    (void)cache_dir;
    cstr_copy_cstr(out, cap, "\\\\.\\pipe\\notedesk_agent");
#else
    if (cache_dir && cache_dir[0]) {
        isize n = cstr_fmt(out, cap, "%s/agent.sock", cache_dir);
        if (n <= 0 || n >= cap) cstr_copy_cstr(out, cap, "/tmp/notedesk_agent.sock");
    } else {
        cstr_copy_cstr(out, cap, "/tmp/notedesk_agent.sock");
    }
#endif
}

/* ---- Tab Transfer File (.ndtab NDT2/NDT1) Write & Adopt ---- */

static inline b32 note_tab_xfer_write(NoteApp *app, const NoteTab *tab,
                                      char *out_xfer_path, isize cap) {
    if (out_xfer_path && cap > 0) out_xfer_path[0] = 0;
    if (!app || !tab || tab->is_diff || !out_xfer_path || cap <= 1) return 0;

    b32 has_payload = 0;
    if (!tab->doc.dirty && !tab->is_scratch && tab->path[0]) {
        has_payload = 0;
    } else if (tab->doc.total_bytes >= 0 && tab->doc.total_bytes <= (i64)NTX_MAX_PAYLOAD_BYTES) {
        has_payload = 1;
    } else if (tab->path[0]) {
        has_payload = 0;
    } else {
        return 0;
    }

    const char *store_path = (tab->is_scratch && has_payload) ? "" : tab->path;
    isize path_len = cstr_len(store_path);
    if (path_len < 0 || path_len >= PATH_CAP) return 0;
    if (!has_payload && path_len <= 0) return 0;

    isize payload_len = has_payload ? (isize)tab->doc.total_bytes : 0;
    isize body_len = path_len + payload_len;
    isize total_len = (isize)NTX_HDR_BYTES + body_len;

    u8 *raw = (u8 *)os_mem_alloc((usize)total_len);
    if (!raw) return 0;

    u32 flags = 0u;
    if (tab->is_scratch) flags |= (u32)NTX_F_SCRATCH;
    if (tab->doc.dirty) flags |= (u32)NTX_F_DIRTY;
    if (tab->lang_manual) flags |= (u32)NTX_F_LANG_MANUAL;
    if (tab->md_wysiwyg) flags |= (u32)NTX_F_MD_WYSIWYG;
    if (tab->word_mode) flags |= (u32)NTX_F_WORD_MODE;
    if (tab->hex_mode) flags |= (u32)NTX_F_HEX_MODE;
    if (has_payload) flags |= (u32)NTX_F_HAS_PAYLOAD;
    if (tab->doc.has_sel) flags |= (u32)NTX_F_HAS_SEL;

    ntx_wr_u32(raw + NTX_OFF_MAGIC, (u32)NTX_MAGIC);
    ntx_wr_u32(raw + NTX_OFF_VER, (u32)NTX_VERSION);
    ntx_wr_u32(raw + NTX_OFF_FLAGS, flags);
    ntx_wr_u32(raw + NTX_OFF_LANG, (u32)tab->lang);
    ntx_wr_u32(raw + NTX_OFF_VIEW_ID, (u32)tab->view_id);
    ntx_wr_u32(raw + NTX_OFF_PATH_LEN, (u32)path_len);
    ntx_wr_u64(raw + NTX_OFF_CURSOR, (u64)i64_max(0, tab->doc.cursor));
    ntx_wr_u64(raw + NTX_OFF_TOP_LINE, (u64)i64_max(0, tab->top_line));
    ntx_wr_u64(raw + NTX_OFF_PAYLOAD_LEN, (u64)payload_len);
    ntx_wr_u32(raw + NTX_OFF_CRC32, 0u);
    ntx_wr_u64(raw + NTX_OFF_SEL_ANCHOR, (u64)i64_max(0, tab->doc.sel_anchor));
    ntx_wr_u32(raw + NTX_OFF_SCROLL_X, (u32)i32_max(0, tab->scroll_x));
    ntx_wr_u32(raw + NTX_OFF_TOP_SUBROW, (u32)i32_max(0, tab->top_subrow));
    ntx_wr_u32(raw + NTX_OFF_CODEC_ID, (u32)tab->codec_id);

    if (path_len > 0) mem_copy(raw + NTX_HDR_BYTES, store_path, (usize)path_len);
    if (has_payload && payload_len > 0) {
        i64 got = doc_read_bytes(&tab->doc, 0, raw + NTX_HDR_BYTES + path_len, (i64)payload_len);
        if (got != (i64)payload_len) {
            os_mem_free(raw);
            return 0;
        }
    }

    u32 crc = base_crc32(raw + NTX_HDR_BYTES, (usize)body_len);
    ntx_wr_u32(raw + NTX_OFF_CRC32, crc);

    u32 seq = ++g_note_tab_xfer_seq;
    u32 pid = os_get_pid();
    if (app->cache_dir[0]) os_fs_mkdir_p(app->cache_dir);
    isize pn = app->cache_dir[0]
                   ? cstr_fmt(out_xfer_path, cap, "%s/tab_xfer_%u_%u.ndtab",
                              app->cache_dir, pid, seq)
                   : cstr_fmt(out_xfer_path, cap, "tab_xfer_%u_%u.ndtab", pid, seq);
    if (pn <= 0 || pn >= cap) {
        out_xfer_path[0] = 0;
        os_mem_free(raw);
        return 0;
    }

    b32 ok = os_fs_write_file_atomic_fast(out_xfer_path, raw, total_len);
    os_mem_free(raw);
    if (!ok) out_xfer_path[0] = 0;
    return ok;
}

static inline i32 note_tab_xfer_adopt(NoteApp *app, const char *xfer_path,
                                      i32 drop_rel_x, b32 delete_file) {
    if (!app || !app->tabs || !xfer_path || !xfer_path[0]) return IDX_NONE;

    u8 *raw = 0;
    isize raw_len = 0;
    b32 read_ok = os_fs_read_file(xfer_path, NTX_MAX_FILE_BYTES, &raw, &raw_len);
    if (delete_file) (void)os_fs_remove(xfer_path);
    if (!read_ok || !raw || raw_len < (isize)NTX_HDR_BYTES_V1) {
        os_mem_free(raw);
        return IDX_NONE;
    }

    u32 magic = ntx_rd_u32(raw + NTX_OFF_MAGIC);
    u32 ver = ntx_rd_u32(raw + NTX_OFF_VER);
    isize hdr_len = (ver == (u32)NTX_VERSION) ? (isize)NTX_HDR_BYTES : (isize)NTX_HDR_BYTES_V1;
    if (magic != (u32)NTX_MAGIC || (ver != (u32)NTX_VERSION_V1 && ver != (u32)NTX_VERSION) ||
        raw_len < hdr_len) {
        os_mem_free(raw);
        return IDX_NONE;
    }

    u32 flags = ntx_rd_u32(raw + NTX_OFF_FLAGS);
    u32 lang = ntx_rd_u32(raw + NTX_OFF_LANG);
    u32 view_id = ntx_rd_u32(raw + NTX_OFF_VIEW_ID);
    u32 path_len = ntx_rd_u32(raw + NTX_OFF_PATH_LEN);
    i64 cursor = (i64)ntx_rd_u64(raw + NTX_OFF_CURSOR);
    i64 top_line = (i64)ntx_rd_u64(raw + NTX_OFF_TOP_LINE);
    u64 payload_u64 = ntx_rd_u64(raw + NTX_OFF_PAYLOAD_LEN);
    u32 stored_crc = ntx_rd_u32(raw + NTX_OFF_CRC32);
    i64 sel_anchor = cursor;
    i32 scroll_x = 0;
    i32 top_subrow = 0;
    if (ver >= (u32)NTX_VERSION) {
        sel_anchor = (i64)ntx_rd_u64(raw + NTX_OFF_SEL_ANCHOR);
        scroll_x = (i32)ntx_rd_u32(raw + NTX_OFF_SCROLL_X);
        top_subrow = (i32)ntx_rd_u32(raw + NTX_OFF_TOP_SUBROW);
    }

    if (path_len >= (u32)PATH_CAP || payload_u64 > (u64)NTX_MAX_PAYLOAD_BYTES) {
        os_mem_free(raw);
        return IDX_NONE;
    }

    isize body_len = (isize)path_len + (isize)payload_u64;
    if (hdr_len + body_len != raw_len ||
        base_crc32(raw + hdr_len, (usize)body_len) != stored_crc) {
        os_mem_free(raw);
        return IDX_NONE;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    char *path = arena_push(sc.arena, char, PATH_CAP);
    if (path_len > 0) {
        mem_copy(path, raw + hdr_len, (usize)path_len);
        path[path_len] = 0;
    } else {
        path[0] = 0;
    }

    b32 is_scratch = (flags & (u32)NTX_F_SCRATCH) != 0u ? 1 : 0;
    b32 is_dirty = (flags & (u32)NTX_F_DIRTY) != 0u ? 1 : 0;
    b32 lang_manual = (flags & (u32)NTX_F_LANG_MANUAL) != 0u ? 1 : 0;
    b32 md_wysiwyg = (flags & (u32)NTX_F_MD_WYSIWYG) != 0u ? 1 : 0;
    b32 word_mode = (flags & (u32)NTX_F_WORD_MODE) != 0u ? 1 : 0;
    b32 hex_mode = (flags & (u32)NTX_F_HEX_MODE) != 0u ? 1 : 0;
    b32 has_payload = (flags & (u32)NTX_F_HAS_PAYLOAD) != 0u ? 1 : 0;
    b32 has_sel = (flags & (u32)NTX_F_HAS_SEL) != 0u ? 1 : 0;

    i32 idx = IDX_NONE;
    if (!has_payload) {
        if (path[0]) idx = note_app_open_path_ex(app, path, is_scratch, 0);
    } else {
        NoteTab *cur = note_app_active_tab(app);
        if (note_tab_xfer_is_empty_scratch(cur)) {
            idx = app->active_tab;
        } else {
            idx = note_app_new_scratch_tab(app, 1);
        }
        if (idx >= 0 && idx < app->tab_count) {
            NoteTab *t = &app->tabs[idx];
            Str payload = str_make(raw + hdr_len + (isize)path_len, (isize)payload_u64);
            doc_set_text_mem(&t->doc, payload);
            if (!is_scratch && path[0]) {
                t->is_scratch = 0;
                t->scratch_has_file = 0;
                cstr_copy_cstr(t->path, (isize)sizeof(t->path), path);
                t->disk_mtime_sec = os_fs_mtime_sec(path);
                note_undo_make_cache_path(app->cache_dir, path, 0,
                                          t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
                note_app_record_recent(app, t->path, 0, 0);
            } else {
                t->is_scratch = 1;
                t->scratch_has_file = 0;
            }
            if (is_dirty || (is_scratch && t->doc.total_bytes > 0)) {
                t->doc.dirty = 1;
                t->doc.clean_bytes = IDX_NONE;
                t->doc.has_clean_hash = 0;
                t->doc.edit_gen++;
                if (is_scratch) t->scratch_dirty_since = os_now_sec();
            }
        }
    }

    if (idx >= 0 && idx < app->tab_count) {
        NoteTab *t = &app->tabs[idx];
        if (lang < (u32)SYN_LANG_COUNT) {
            if (lang_manual) {
                t->lang = (SynLang)lang;
                t->lang_manual = 1;
            } else if (has_payload) {
                t->lang = (SynLang)lang;
                t->lang_manual = 0;
            }
        }
        note_app_refresh_tab_meta(app, t);
        note_doc_mode_sync(t);

        t->md_wysiwyg = (syn_lang_has_wysiwyg(t->lang) && md_wysiwyg && !t->doc.is_binary) ? 1 : 0;
        t->word_mode = (word_mode && !t->doc.is_binary) ? 1 : 0;
        t->hex_mode = hex_mode ? 1 : 0;
        note_tab_sync_view_id(t);
        if (view_id < (u32)VIEW_COUNT && t->view_id != (NoteViewId)view_id) {
            NoteAppV3State *v3_sup = note_app_v3_ensure(app);
            b32 prev_sup = v3_sup ? v3_sup->hist_suppress_view : 0;
            if (v3_sup) v3_sup->hist_suppress_view = 1;
            (void)note_tab_set_view(app, t, (NoteViewId)view_id);
            if (v3_sup) v3_sup->hist_suppress_view = prev_sup;
        }

        i64 cur_pos = i64_clamp(0, cursor, t->doc.total_bytes);
        i64 anc_pos = has_sel ? i64_clamp(0, sel_anchor, t->doc.total_bytes) : cur_pos;
        t->doc.cursor = cur_pos;
        t->doc.sel_anchor = anc_pos;
        t->doc.has_sel = (has_sel && anc_pos != cur_pos) ? 1 : 0;

        i64 max_ln = doc_total_lines(&t->doc) - 1;
        if (max_ln < 0) max_ln = 0;
        t->top_line = i64_clamp(0, top_line, max_ln);
        t->top_subrow = i32_max(0, top_subrow);
        t->scroll_x = i32_max(0, scroll_x);
        t->scroll_px_off = 0.0f;
        t->max_scroll_valid = 0;

        if (drop_rel_x >= 0 && app->tab_count > 1) {
            i32 target = app->tab_count - 1;
            for (i32 ti = 0; ti < app->tab_count; ++ti) {
                if (ti == idx) continue;
                Rect tr = app->anchors.tab_rects[ti];
                if (tr.w > 0 && drop_rel_x < tr.x + tr.w / 2) {
                    target = ti;
                    break;
                }
            }
            if (target != idx) {
                note_app_reorder_tab(app, idx, target);
                idx = target;
            }
        }

        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->incoming_tab_active = 0;

        app->active_tab = idx;
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
        app->pop_fast_paint.valid = 0;
        note_app_sync_window_title(app);
        note_app_mark_config_dirty(app, 0, app->last_time_sec);
    }

    scratch_end(sc);
    os_mem_free(raw);
    return idx;
}

/* ---- Cross-Window IPC Protocol Handler ---- */

static inline b32 note_tab_drag_kw_match(Str line, Str kw) {
    if (line.len < kw.len || !str_starts_with_nocase(line, kw)) return 0;
    if (line.len == kw.len) return 1;
    u8 ch = line.data[kw.len];
    return (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == ';') ? 1 : 0;
}

static inline b32 note_tab_drag_handle_ipc_str(NoteApp *app, Str req_view,
                                               StrBuf *out_reply, b32 *out_dirty) {
    if (!app || !out_reply || req_view.len <= 0) return 0;
    Str trimmed = str_trim(req_view);
    if (trimmed.len <= 0) return 0;
    Cut first = str_cut(trimmed, '\n');
    Str line0 = str_trim(first.head);

    if (note_tab_drag_kw_match(line0, STR("QUERY_WINDOW_RECT"))) {
        i32 wx = 0;
        i32 wy = 0;
        i32 ww = 0;
        i32 wh = 0;
        i32 th = (app->anchors.tabs_h > 0) ? app->anchors.tabs_h : (i32)NTD_DEF_TABS_H;
        if (os_window_get_screen_rect(&wx, &wy, &ww, &wh)) {
            sb_fmt(out_reply, "OK RECT %d %d %d %d %d %u\nEND\n",
                   wx, wy, ww, wh, th, os_get_pid());
        } else {
            sb_cstr(out_reply, "ERR RECT\nEND\n");
        }
        return 1;
    }

    if (note_tab_drag_kw_match(line0, STR("TAB_DRAG_HOVER"))) {
        Str rest = (line0.len > (isize)NTD_HOVER_PFX_LEN)
                       ? str_trim(str_slice(line0, (isize)NTD_HOVER_PFX_LEN, line0.len))
                       : STR_EMPTY;
        Cut sp = str_cut(rest, ' ');
        i64 rel_x = 0;
        if (str_parse_i64(str_trim(sp.head), &rel_x)) {
            NoteAppV3State *v3 = note_app_v3_ensure(app);
            if (v3) {
                Str title = sp.ok ? str_trim(sp.tail) : STR("Tab");
                if (title.len <= 0) title = STR("Tab");
                v3->incoming_tab_active = 1;
                v3->incoming_tab_rel_x = (i32)rel_x;
                v3->incoming_tab_until_sec = os_now_sec() + NTD_INCOMING_TTL_SEC;
                cstr_copy(v3->incoming_tab_title, (isize)sizeof(v3->incoming_tab_title), title);
                app->fast_paint.valid = 0;
                app->immediate_redraw = 1;
                if (out_dirty) *out_dirty = 1;
            }
            sb_cstr(out_reply, "OK TAB_DRAG_HOVER\nEND\n");
            return 1;
        }
        sb_cstr(out_reply, "ERR TAB_DRAG_HOVER\nEND\n");
        return 1;
    }

    if (note_tab_drag_kw_match(line0, STR("TAB_DRAG_LEAVE"))) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3 && v3->incoming_tab_active) {
            v3->incoming_tab_active = 0;
            app->fast_paint.valid = 0;
            app->immediate_redraw = 1;
            if (out_dirty) *out_dirty = 1;
        }
        sb_cstr(out_reply, "OK TAB_DRAG_LEAVE\nEND\n");
        return 1;
    }

    if (note_tab_drag_kw_match(line0, STR("OPEN_CLI_FILES"))) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *pbuf = arena_push(sc.arena, char, PATH_CAP);
        i32 opened = 0;
        Str rem = first.ok ? first.tail : STR_EMPTY;
        while (rem.len > 0) {
            Cut lc = str_cut(rem, '\n');
            rem = lc.ok ? lc.tail : STR_EMPTY;
            Str ln = str_trim(lc.head);
            if (ln.len <= 0 || str_eq_nocase(ln, STR("END"))) break;
            if (str_starts_with(ln, STR("FILE ")) && ln.len > (isize)NTD_FILE_PFX_LEN) {
                Str fp = str_trim(str_slice(ln, (isize)NTD_FILE_PFX_LEN, ln.len));
                if (fp.len > 0) {
                    cstr_copy(pbuf, PATH_CAP, fp);
                    if (note_app_open_path_ex(app, pbuf, 0, 0) >= 0) opened++;
                }
            }
        }
        os_window_focus();
        if (opened > 0) {
            app->focus = FOCUS_EDITOR;
            app->fast_paint.valid = 0;
            app->pop_fast_paint.valid = 0;
            if (out_dirty) *out_dirty = 1;
        }
        sb_fmt(out_reply, "OK OPEN_CLI_FILES count=%d\nEND\n", opened);
        scratch_end(sc);
        return 1;
    }

    if (note_tab_drag_kw_match(line0, STR("LOAD_SESSION")) &&
        line0.len > (isize)NTD_SESS_PFX_LEN) {
        Str sname = str_trim(str_slice(line0, (isize)NTD_SESS_PFX_LEN, line0.len));
        if (sname.len > 0 && note_named_sess_load(app, sname)) {
            note_app_close_popover(app, 0);
            os_window_focus();
            app->focus = FOCUS_EDITOR;
            app->fast_paint.valid = 0;
            app->pop_fast_paint.valid = 0;
            if (out_dirty) *out_dirty = 1;
            sb_cstr(out_reply, "OK LOAD_SESSION\nEND\n");
        } else {
            sb_cstr(out_reply, "ERR LOAD_SESSION\nEND\n");
        }
        return 1;
    }

    if (note_tab_drag_kw_match(line0, STR("TAB_ADOPT")) &&
        line0.len > (isize)NTD_ADOPT_PFX_LEN) {
        Str rest = str_trim(str_slice(line0, (isize)NTD_ADOPT_PFX_LEN, line0.len));
        Cut sp = str_cut(rest, ' ');
        i64 rel_x = IDX_NONE;
        if (sp.ok && str_parse_i64(str_trim(sp.head), &rel_x)) {
            Str xp = str_trim(sp.tail);
            if (xp.len > 0) {
                ArenaTemp sc = scratch_begin(0, 0);
                char *xbuf = arena_push(sc.arena, char, PATH_CAP);
                cstr_copy(xbuf, PATH_CAP, xp);
                i32 idx = note_tab_xfer_adopt(app, xbuf, (i32)rel_x, 1);
                scratch_end(sc);
                if (idx >= 0) {
                    os_window_focus();
                    if (out_dirty) *out_dirty = 1;
                    sb_fmt(out_reply, "OK TAB_ADOPT tab=%d\nEND\n", idx);
                    return 1;
                }
            }
        }
        sb_cstr(out_reply, "ERR TAB_ADOPT\nEND\n");
        return 1;
    }

    return 0;
}

static inline b32 note_tab_drag_handle_ipc(NoteApp *app, Str req_view, f64 now, b32 *out_dirty) {
    if (!app) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *rbuf = arena_push_raw(sc.arena, char, NTD_IPC_REPLY_CAP);
    StrBuf rsb = sb_from_buf(rbuf, NTD_IPC_REPLY_CAP);
    b32 handled = note_tab_drag_handle_ipc_str(app, req_view, &rsb, out_dirty);
    if (handled && rsb.len > 0) {
        (void)os_ipc_reply(&app->agent_ipc, rsb.buf, rsb.len);
        (void)os_ipc_tick_tx(&app->agent_ipc, now);
    }
    scratch_end(sc);
    return handled;
}

/* ---- Single-Instance CLI Forwarding ---- */

static inline b32 note_single_inst_ep_seen(char *const *seen, i32 count, const char *ep) {
    if (!ep || !ep[0]) return 1;
    Str es = str_from_cstr(ep);
    for (i32 i = 0; i < count; ++i) {
        if (seen[i] && str_eq_nocase(str_from_cstr(seen[i]), es)) return 1;
    }
    return 0;
}

static inline b32 note_single_inst_send_to_any(const char *cache_dir, const u8 *req_buf,
                                               isize req_len, Str ok_marker) {
    ArenaTemp sc = scratch_begin(0, 0);
    char **cands = arena_push(sc.arena, char *, NTD_MAX_CAND_EPS);
    i32 cand_n = 0;
    char *def_ep = arena_push(sc.arena, char, PATH_CAP);
    note_tab_drag_default_ep(cache_dir, def_ep, PATH_CAP);
    if (def_ep[0]) cands[cand_n++] = def_ep;

    char *dir = arena_push(sc.arena, char, PATH_CAP);
    if (cache_dir && cache_dir[0] && note_instances_dir(cache_dir, dir, PATH_CAP)) {
        OS_DirEntry *ents = arena_push(sc.arena, OS_DirEntry, NOTE_INST_MAX_ENTRIES);
        isize n = os_fs_list_dir(dir, ents, NOTE_INST_MAX_ENTRIES);
        char *fpath = arena_push(sc.arena, char, PATH_CAP);
        NoteInstRecord *rec = arena_new(sc.arena, NoteInstRecord);
        u32 self_pid = os_get_pid();
        for (isize i = 0; i < n && cand_n < (i32)NTD_MAX_CAND_EPS; ++i) {
            if (!note_instances_read_entry(dir, &ents[i], self_pid, fpath, rec)) continue;
            if (!rec->ipc_ep[0] || note_single_inst_ep_seen(cands, cand_n, rec->ipc_ep)) continue;
            char *copy = arena_push(sc.arena, char, PATH_CAP);
            cstr_copy_cstr(copy, PATH_CAP, rec->ipc_ep);
            cands[cand_n++] = copy;
        }
    }

    b32 forwarded = 0;
    for (i32 i = 0; i < cand_n; ++i) {
        u8 *resp = 0;
        isize resp_len = 0;
        if (os_ipc_connect_send(cands[i], req_buf, req_len, &resp, &resp_len) &&
            resp && resp_len > 0 &&
            str_find(str_make(resp, resp_len), ok_marker) >= 0) {
            forwarded = 1;
        }
        os_mem_free(resp);
        if (forwarded) break;
    }
    scratch_end(sc);
    return forwarded;
}

static inline b32 note_single_inst_try_forward_cli(const char *cache_dir,
                                                   const char *const *files,
                                                   isize file_count) {
    if (!files || file_count <= 0) return 0;
    os_allow_focus_handoff();

    char *req_mem = (char *)os_mem_alloc((usize)NTD_IPC_REQ_CAP);
    if (!req_mem) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    StrBuf req = sb_from_buf(req_mem, NTD_IPC_REQ_CAP);
    char *abs_p = arena_push(sc.arena, char, PATH_CAP);
    sb_cstr(&req, "OPEN_CLI_FILES\n");
    for (isize i = 0; i < file_count; ++i) {
        if (!files[i] || !files[i][0]) continue;
        const char *use_p = files[i];
        if (os_fs_abs_path(files[i], abs_p, PATH_CAP) && abs_p[0]) use_p = abs_p;
        sb_fmt(&req, "FILE %s\n", use_p);
    }
    sb_cstr(&req, "END\n");
    b32 forwarded = note_single_inst_send_to_any(cache_dir, req.buf, req.len, STR("OK OPEN_CLI_FILES"));
    scratch_end(sc);
    os_mem_free(req_mem);
    return forwarded;
}

/* ---- Cached Sibling Discovery, Z-Order Hit-Test & Hover Sync ---- */

static inline b32 note_tab_drag_parse_rect_reply(Str resp, i32 *ox, i32 *oy, i32 *ow, i32 *oh,
                                                 i32 *otabs_h, u32 *opid) {
    Cut ln = str_cut(str_trim(resp), '\n');
    Str l0 = str_trim(ln.head);
    if (!str_starts_with(l0, STR("OK RECT ")) || l0.len <= (isize)NTD_RECT_PFX_LEN) return 0;
    Str rem = str_trim(str_slice(l0, (isize)NTD_RECT_PFX_LEN, l0.len));
    i64 vals[NTD_RECT_MAX_FIELDS] = {0};
    i32 got = 0;
    for (i32 k = 0; k < NTD_RECT_MAX_FIELDS && rem.len > 0; ++k) {
        Cut sp = str_cut(rem, ' ');
        Str tok = str_trim(sp.head);
        if (!str_parse_i64(tok, &vals[k])) break;
        got++;
        rem = sp.ok ? str_trim(sp.tail) : STR_EMPTY;
    }
    if (got < NTD_RECT_MIN_FIELDS) return 0;
    if (ox) *ox = (i32)vals[0];
    if (oy) *oy = (i32)vals[1];
    if (ow) *ow = (i32)vals[2];
    if (oh) *oh = (i32)vals[NTX_B3_OFF];
    if (otabs_h) *otabs_h = (got > NTD_RECT_IDX_TABS_H && vals[NTD_RECT_IDX_TABS_H] > 0)
                                ? (i32)vals[NTD_RECT_IDX_TABS_H] : (i32)NTD_DEF_TABS_H;
    if (opid) *opid = (got > NTD_RECT_IDX_PID && vals[NTD_RECT_IDX_PID] > 0)
                          ? (u32)vals[NTD_RECT_IDX_PID] : 0u;
    return 1;
}

static inline void note_tab_drag_refresh_sibs(const NoteApp *app, NoteAppV3State *v3, f64 now) {
    if (!app || !v3 || !app->cache_dir[0]) return;
    if (v3->tab_drag_sibs && now - v3->tab_drag_sibs_sec < NTD_SIB_REFRESH_SEC) return;
    if (!v3->tab_drag_sibs) {
        v3->tab_drag_sibs = (NoteTabDragSib *)os_mem_calloc((usize)NOTE_TAB_DRAG_MAX_SIBS,
                                                            sizeof(NoteTabDragSib));
        if (!v3->tab_drag_sibs) return;
    }
    v3->tab_drag_sibs_sec = now;
    v3->tab_drag_sib_count = 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    if (!note_instances_dir(app->cache_dir, dir, PATH_CAP)) {
        scratch_end(sc);
        return;
    }

    OS_DirEntry *ents = arena_push(sc.arena, OS_DirEntry, NOTE_INST_MAX_ENTRIES);
    isize n = os_fs_list_dir(dir, ents, NOTE_INST_MAX_ENTRIES);
    char *fpath = arena_push(sc.arena, char, PATH_CAP);
    NoteInstRecord *rec = arena_new(sc.arena, NoteInstRecord);
    u32 self_pid = os_get_pid();
    Str qreq = STR("QUERY_WINDOW_RECT\nEND\n");

    for (isize i = 0; i < n && v3->tab_drag_sib_count < NOTE_TAB_DRAG_MAX_SIBS; ++i) {
        if (!note_instances_read_entry(dir, &ents[i], self_pid, fpath, rec)) continue;
        if (!rec->ipc_ep[0]) continue;
        if (app->agent_ipc_active && app->agent_ipc.endpoint[0] &&
            str_eq_nocase(str_from_cstr(rec->ipc_ep),
                          str_from_cstr(app->agent_ipc.endpoint))) {
            continue;
        }
        u8 *resp = 0;
        isize resp_len = 0;
        if (os_ipc_connect_send(rec->ipc_ep, qreq.data, qreq.len, &resp, &resp_len) &&
            resp && resp_len > 0) {
            NoteTabDragSib s = {0};
            if (note_tab_drag_parse_rect_reply(str_make(resp, resp_len),
                                               &s.wx, &s.wy, &s.ww, &s.wh, &s.tabs_h, &s.pid) &&
                s.ww > 0 && s.wh > 0) {
                if (s.pid == 0u) s.pid = rec->pid;
                cstr_copy_cstr(s.ipc_ep, PATH_CAP, rec->ipc_ep);
                v3->tab_drag_sibs[v3->tab_drag_sib_count++] = s;
            }
        }
        os_mem_free(resp);
    }
    scratch_end(sc);
}

static inline i32 note_tab_drag_hit_sib(const NoteAppV3State *v3, i32 sx, i32 sy,
                                        b32 tab_bar_only, i32 *out_rel_x) {
    if (out_rel_x) *out_rel_x = IDX_NONE;
    if (!v3 || !v3->tab_drag_sibs || v3->tab_drag_sib_count <= 0) return IDX_NONE;
    u32 top_pid = os_window_other_pid_at_screen_pos(sx, sy);
    for (i32 i = 0; i < v3->tab_drag_sib_count; ++i) {
        const NoteTabDragSib *s = &v3->tab_drag_sibs[i];
        if (top_pid != 0u && s->pid != 0u && s->pid != top_pid) continue;
        if (sx < s->wx || sx >= s->wx + s->ww) continue;
        if (tab_bar_only) {
            i32 zone_h = i32_max(NTD_SIB_BAR_MIN_H, s->tabs_h + NTD_SIB_BAR_PAD_BOT);
            if (sy < s->wy - NTD_SIB_BAR_PAD_TOP || sy > s->wy + zone_h) continue;
        } else {
            if (sy < s->wy || sy >= s->wy + s->wh) continue;
        }
        if (out_rel_x) *out_rel_x = i32_clamp(0, sx - s->wx, i32_max(0, s->ww - 1));
        return i;
    }
    return IDX_NONE;
}

static inline void note_tab_drag_send_leave_ep(const char *ep) {
    if (!ep || !ep[0]) return;
    Str req = STR("TAB_DRAG_LEAVE\nEND\n");
    u8 *resp = 0;
    isize resp_len = 0;
    (void)os_ipc_connect_send(ep, req.data, req.len, &resp, &resp_len);
    os_mem_free(resp);
}

static inline void note_tab_drag_clear_hover(NoteAppV3State *v3) {
    if (!v3) return;
    if (drag_sib_h_is_valid(v3->tab_drag_hover_sib) && v3->tab_drag_sibs &&
        (i32)v3->tab_drag_hover_sib.v - 1 < v3->tab_drag_sib_count) {
        note_tab_drag_send_leave_ep(v3->tab_drag_sibs[v3->tab_drag_hover_sib.v - 1].ipc_ep);
    }
    v3->tab_drag_hover_sib = drag_sib_h_nil();
    v3->tab_drag_hover_rel_x = IDX_NONE;
    v3->tab_drag_over_window = 0;
}

static inline void note_tab_drag_sync_hover(NoteAppV3State *v3, i32 sib_idx, i32 rel_x,
                                            const char *title, f64 now) {
    if (!v3) return;
    if (sib_idx < 0 || !v3->tab_drag_sibs || sib_idx >= v3->tab_drag_sib_count) {
        note_tab_drag_clear_hover(v3);
        return;
    }
    DragSibH sib_h = drag_sib_h_from_idx0(sib_idx);
    if (drag_sib_h_is_valid(v3->tab_drag_hover_sib) && !drag_sib_h_eq(v3->tab_drag_hover_sib, sib_h) &&
        (i32)v3->tab_drag_hover_sib.v - 1 < v3->tab_drag_sib_count) {
        note_tab_drag_send_leave_ep(v3->tab_drag_sibs[v3->tab_drag_hover_sib.v - 1].ipc_ep);
    }
    b32 changed_sib = !drag_sib_h_eq(v3->tab_drag_hover_sib, sib_h) ? 1 : 0;
    b32 moved_x = (i32_abs(rel_x - v3->tab_drag_hover_rel_x) >= NTD_HOVER_MIN_DX) ? 1 : 0;
    b32 heartbeat = (now - v3->tab_drag_hover_sent_sec >= NTD_HOVER_HEARTBEAT_S) ? 1 : 0;
    v3->tab_drag_hover_sib = sib_h;
    v3->tab_drag_over_window = 1;
    if (!changed_sib && !heartbeat && (!moved_x || now - v3->tab_drag_hover_sent_sec < NTD_HOVER_THROTTLE_SEC)) {
        return;
    }
    v3->tab_drag_hover_rel_x = rel_x;
    v3->tab_drag_hover_sent_sec = now;

    char clean_t[NOTE_TAB_DRAG_TITLE_CAP];
    isize ci = 0;
    const char *src = (title && title[0]) ? title : "Scratch";
    for (isize k = 0; src[k] && ci < (isize)sizeof(clean_t) - 1; ++k) {
        u8 ch = (u8)src[k];
        if (ch == '\r' || ch == '\n') continue;
        clean_t[ci++] = (char)ch;
    }
    clean_t[ci] = 0;

    char req_buf[NTD_HOVER_REQ_CAP];
    isize rlen = cstr_fmt(req_buf, (isize)sizeof(req_buf),
                          "TAB_DRAG_HOVER %d %s\nEND\n", rel_x, clean_t);
    if (rlen > 0) {
        u8 *resp = 0;
        isize resp_len = 0;
        (void)os_ipc_connect_send(v3->tab_drag_sibs[sib_idx].ipc_ep,
                                  (const u8 *)req_buf, rlen, &resp, &resp_len);
        os_mem_free(resp);
    }
}

static inline void note_tab_drag_complete_detached(NoteApp *app, NoteAppV3State *v3,
                                                   i32 tab_idx, b32 tab_bar_only) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return;
    if (app->tabs[tab_idx].is_diff) return;

    i32 sx = 0;
    i32 sy = 0;
    b32 have_pos = os_cursor_screen_pos(&sx, &sy);
    if (v3) note_tab_drag_refresh_sibs(app, v3, app->last_time_sec);

    ArenaTemp sc = scratch_begin(0, 0);
    char *xfer_path = arena_push(sc.arena, char, PATH_CAP);
    i32 rel_x = IDX_NONE;
    i32 sib_idx = (have_pos && v3) ? note_tab_drag_hit_sib(v3, sx, sy, tab_bar_only, &rel_x) : IDX_NONE;

    if (sib_idx >= 0 && v3 && v3->tab_drag_sibs && sib_idx < v3->tab_drag_sib_count) {
        const char *target_ep = v3->tab_drag_sibs[sib_idx].ipc_ep;
        if (target_ep[0] && note_tab_xfer_write(app, &app->tabs[tab_idx], xfer_path, PATH_CAP)) {
            os_allow_focus_handoff();
            char *req_buf = arena_push(sc.arena, char, PATH_CAP + NTD_POS_BUF_CAP);
            isize rlen = cstr_fmt(req_buf, PATH_CAP + NTD_POS_BUF_CAP,
                                  "TAB_ADOPT %d %s\nEND\n", rel_x, xfer_path);
            u8 *resp = 0;
            isize resp_len = 0;
            b32 adopted = 0;
            if (rlen > 0 &&
                os_ipc_connect_send(target_ep, (const u8 *)req_buf, rlen, &resp, &resp_len) &&
                resp && resp_len > 0 &&
                str_find(str_make(resp, resp_len), STR("OK TAB_ADOPT")) >= 0) {
                adopted = 1;
            }
            os_mem_free(resp);
            if (adopted) {
                b32 was_last = (app->tab_count == 1) ? 1 : 0;
                note_app_close_tab(app, tab_idx, 1);
                if (was_last) os_window_request_quit();
            } else {
                note_tab_drag_send_leave_ep(target_ep);
                (void)os_fs_remove(xfer_path);
            }
        }
        scratch_end(sc);
        return;
    }

    if (v3) note_tab_drag_clear_hover(v3);

    if (!tab_bar_only && app->tab_count > 1) {
        char *exe = arena_push(sc.arena, char, PATH_CAP);
        if (os_get_exe_path(exe, PATH_CAP) && exe[0] &&
            note_tab_xfer_write(app, &app->tabs[tab_idx], xfer_path, PATH_CAP)) {
            i32 grab_x = v3 ? v3->tab_drag_grab_x : 0;
            i32 grab_y = v3 ? v3->tab_drag_grab_y : 0;
            char *pos_arg = arena_push(sc.arena, char, NTD_POS_BUF_CAP);
            cstr_fmt(pos_arg, NTD_POS_BUF_CAP, "%d,%d", sx - grab_x, sy - grab_y);
            const char *argv[NTD_SPAWN_ARGC] = {
                "--new-window", "--pos", pos_arg, "--adopt-tab", xfer_path
            };
            os_allow_focus_handoff();
            if (os_spawn_detached(exe, argv, (isize)NTD_SPAWN_ARGC)) {
                note_app_close_tab(app, tab_idx, 1);
            } else {
                (void)os_fs_remove(xfer_path);
            }
        }
    }

    scratch_end(sc);
}

static inline b32 note_cli_parse_pos(const char *s, i32 *out_x, i32 *out_y) {
    if (!s || !s[0]) return 0;
    Cut c = str_cut(str_trim(str_from_cstr(s)), ',');
    i64 px = 0;
    i64 py = 0;
    if (!c.ok || !str_parse_i64(str_trim(c.head), &px) ||
        !str_parse_i64(str_trim(c.tail), &py)) {
        return 0;
    }
    if (out_x) *out_x = (i32)px;
    if (out_y) *out_y = (i32)py;
    return 1;
}

static inline isize note_cli_collect_files(Arena *a, const char **out_files, isize max_files) {
    if (!a || !out_files || max_files <= 0) return 0;
    Str *args = arena_push(a, Str, NTD_CLI_MAX_FILES);
    isize argc = os_get_cli_args(a, args, NTD_CLI_MAX_FILES);
    isize n = 0;
    for (isize i = 0; i < argc && n < max_files; ++i) {
        Str arg = str_trim(args[i]);
        if (str_eq(arg, STR("--diff"))) {
            i += 2;
            continue;
        }
        if (str_eq(arg, STR("--pos")) || str_eq(arg, STR("--adopt-tab")) ||
            str_eq(arg, STR("--script")) || str_eq(arg, STR("--endpoint")) ||
            str_eq(arg, STR("--session")) || str_eq(arg, STR("--size"))) {
            i += 1;
            continue;
        }
        if (arg.len <= 0 || arg.data[0] == '-') continue;
        out_files[n++] = str_to_cstr(a, arg);
    }
    return n;
}

static inline const char *note_cli_find_session(Arena *a) {
    if (!a) return 0;
    Str *args = arena_push(a, Str, NTD_CLI_MAX_FILES);
    isize argc = os_get_cli_args(a, args, NTD_CLI_MAX_FILES);
    for (isize i = 0; i < argc; ++i) {
        Str arg = str_trim(args[i]);
        if (str_eq(arg, STR("--session")) && i + 1 < argc) {
            Str nm = str_trim(args[i + 1]);
            if (nm.len > 0) return str_to_cstr(a, nm);
        } else if (str_starts_with(arg, STR("--session=")) &&
                   arg.len > (isize)NTD_CLI_SESS_PFX_LEN) {
            Str nm = str_trim(str_slice(arg, (isize)NTD_CLI_SESS_PFX_LEN, arg.len));
            if (nm.len > 0) return str_to_cstr(a, nm);
        }
    }
    return 0;
}

static inline b32 note_single_inst_try_forward_session(const char *cache_dir,
                                                       const char *session_name) {
    if (!session_name || !session_name[0]) return 0;
    os_allow_focus_handoff();
    ArenaTemp sc = scratch_begin(0, 0);
    char *req_buf = arena_push_raw(sc.arena, char, NTD_IPC_REPLY_CAP);
    StrBuf req = sb_from_buf(req_buf, NTD_IPC_REPLY_CAP);
    sb_cstr(&req, "LOAD_SESSION ");
    for (const char *p = session_name; *p; ++p) {
        if (*p != '\r' && *p != '\n') sb_char(&req, *p);
    }
    sb_cstr(&req, "\nEND\n");
    b32 forwarded = note_single_inst_send_to_any(cache_dir, req.buf, req.len, STR("OK LOAD_SESSION"));
    scratch_end(sc);
    return forwarded;
}

static inline b32 note_single_inst_try_forward_current_cli(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *cdir = arena_push(sc.arena, char, PATH_CAP);
    os_get_app_dir(OS_DIR_CACHE, "notedesk", cdir, PATH_CAP);
    const char *sess = note_cli_find_session(sc.arena);
    const char **files = arena_push(sc.arena, const char *, NTD_CLI_MAX_FILES);
    isize cnt = note_cli_collect_files(sc.arena, files, NTD_CLI_MAX_FILES);
    if (sess && sess[0] && note_single_inst_try_forward_session(cdir, sess)) {
        if (cnt > 0) (void)note_single_inst_try_forward_cli(cdir, files, cnt);
        scratch_end(sc);
        return 1;
    }
    b32 ok = (cnt > 0 && note_single_inst_try_forward_cli(cdir, files, cnt)) ? 1 : 0;
    scratch_end(sc);
    return ok;
}
