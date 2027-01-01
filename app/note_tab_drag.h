#pragma once

/*
 * app/note_tab_drag.h — Single-Instance CLI Forwarding & Cross-Window Tab Drag/Tear-Off (Pure C11).
 *
 * Implements:
 *   1. Binary `.ndtab` transfer snapshots (path-only zero-copy for clean real files,
 *      CRC-32 verified payload for dirty/scratch buffers up to 64 MiB).
 *   2. Cross-window IPC handlers (`QUERY_WINDOW_RECT`, `OPEN_CLI_FILES`, `TAB_ADOPT`).
 *   3. Single-instance CLI file forwarding (`note_single_inst_try_forward_cli`).
 *   4. Tab bar drag state machine with horizontal reorder, vertical tear-off, sibling
 *      window hit-testing, and in-bar detached ghost pill rendering.
 *
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_inflate.h"
#include "app/note_ui.h"
#include "app/note_instances.h"

enum {
    NTX_MAGIC              = 0x3154444Eu, /* "NDT1" little-endian */
    NTX_VERSION            = 1u,
    NTX_HDR_BYTES          = 52,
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
    NTX_F_SCRATCH          = 1u << 0,
    NTX_F_DIRTY            = 1u << 1,
    NTX_F_LANG_MANUAL      = 1u << 2,
    NTX_F_MD_WYSIWYG       = 1u << 3,
    NTX_F_WORD_MODE        = 1u << 4,
    NTX_F_HEX_MODE         = 1u << 5,
    NTX_F_HAS_PAYLOAD      = 1u << 6,
    NTD_DRAG_THRESH        = 6,
    NTD_DETACH_PAD_Y       = 18,
    NTD_DETACH_MIN_Y       = 40,
    NTD_DETACH_TOP_Y       = 12,
    NTD_DETACH_SIDE_X      = 16,
    NTD_REATTACH_PAD_Y     = 6,
    NTD_GHOST_MIN_W        = 72,
    NTD_GHOST_MAX_W        = 220,
    NTD_GHOST_PAD_X        = 10,
    NTD_GHOST_SHADOW_OFF   = 2,
    NTD_GHOST_SHADOW_A     = 90,
    NTD_GHOST_BG_A         = 225,
    NTD_GHOST_DETACH_A     = 240,
    NTD_TAB_IND_W          = 3,
    NTD_TAB_IND_CAP_W      = 7,
    NTD_TAB_IND_CAP_H      = 3,
    NTD_IPC_REPLY_CAP      = 512,
    NTD_IPC_REQ_CAP        = 32768,
    NTD_MAX_CAND_EPS       = 24,
    NTD_ADOPT_PFX_LEN      = 10,
    NTD_FILE_PFX_LEN       = 5,
    NTD_POS_BUF_CAP        = 64,
    NTD_SPAWN_ARGC         = 5,
    NTD_RECT_PFX_LEN       = 8,
    NTD_GAP_M_MIN          = 4,
    NTD_GAP_M_DEF          = 6,
    NTD_DIRTY_DOT_MIN_D    = 6,
    NTD_BADGE_PAD          = 6,
    NTD_CLI_MAX_FILES      = 128,
    NTD_RECT_FIELDS        = 4,
};

static const f32 NTD_DETACH_Y_DP    = 44.0f;
static const f32 NTD_GHOST_MAX_DP   = 210.0f;
static const f32 NTD_GHOST_MIN_DP   = 88.0f;
static const f32 NTD_DIRTY_DOT_R_DP = 3.5f;
static const f32 NTD_DIRTY_DOT_MIN  = 3.0f;
static const f32 NTD_HALF_F32       = 0.5f;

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

/* ---- Tab Transfer File (.ndtab) Write & Adopt ---- */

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
    if (!read_ok || !raw || raw_len < (isize)NTX_HDR_BYTES) {
        os_mem_free(raw);
        return IDX_NONE;
    }

    u32 magic = ntx_rd_u32(raw + NTX_OFF_MAGIC);
    u32 ver = ntx_rd_u32(raw + NTX_OFF_VER);
    u32 flags = ntx_rd_u32(raw + NTX_OFF_FLAGS);
    u32 lang = ntx_rd_u32(raw + NTX_OFF_LANG);
    u32 view_id = ntx_rd_u32(raw + NTX_OFF_VIEW_ID);
    u32 path_len = ntx_rd_u32(raw + NTX_OFF_PATH_LEN);
    i64 cursor = (i64)ntx_rd_u64(raw + NTX_OFF_CURSOR);
    i64 top_line = (i64)ntx_rd_u64(raw + NTX_OFF_TOP_LINE);
    u64 payload_u64 = ntx_rd_u64(raw + NTX_OFF_PAYLOAD_LEN);
    u32 stored_crc = ntx_rd_u32(raw + NTX_OFF_CRC32);

    if (magic != (u32)NTX_MAGIC || ver != (u32)NTX_VERSION ||
        path_len >= (u32)PATH_CAP || payload_u64 > (u64)NTX_MAX_PAYLOAD_BYTES) {
        os_mem_free(raw);
        return IDX_NONE;
    }

    isize body_len = (isize)path_len + (isize)payload_u64;
    if ((isize)NTX_HDR_BYTES + body_len != raw_len ||
        base_crc32(raw + NTX_HDR_BYTES, (usize)body_len) != stored_crc) {
        os_mem_free(raw);
        return IDX_NONE;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    char *path = arena_push(sc.arena, char, PATH_CAP);
    if (path_len > 0) {
        mem_copy(path, raw + NTX_HDR_BYTES, (usize)path_len);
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
            Str payload = str_make(raw + NTX_HDR_BYTES + (isize)path_len, (isize)payload_u64);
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
            (void)note_tab_set_view(app, t, (NoteViewId)view_id);
        }

        i64 cur_pos = i64_clamp(0, cursor, t->doc.total_bytes);
        t->doc.cursor = cur_pos;
        t->doc.sel_anchor = cur_pos;
        t->doc.has_sel = 0;

        i64 max_ln = doc_total_lines(&t->doc) - 1;
        if (max_ln < 0) max_ln = 0;
        t->top_line = i64_clamp(0, top_line, max_ln);
        t->top_subrow = 0;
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
        if (os_window_get_screen_rect(&wx, &wy, &ww, &wh)) {
            sb_fmt(out_reply, "OK RECT %d %d %d %d\nEND\n", wx, wy, ww, wh);
        } else {
            sb_cstr(out_reply, "ERR RECT\nEND\n");
        }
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
        if (os_ipc_connect_send(cands[i], req.buf, req.len, &resp, &resp_len) &&
            resp && resp_len > 0 &&
            str_find(str_make(resp, resp_len), STR("OK OPEN_CLI_FILES")) >= 0) {
            forwarded = 1;
        }
        os_mem_free(resp);
        if (forwarded) break;
    }

    scratch_end(sc);
    os_mem_free(req_mem);
    return forwarded;
}

/* ---- Cross-Window Sibling Hit-Test & Tear-Off Execution ---- */

static inline b32 note_tab_drag_parse_rect_reply(Str resp, i32 *ox, i32 *oy, i32 *ow, i32 *oh) {
    Cut ln = str_cut(str_trim(resp), '\n');
    Str l0 = str_trim(ln.head);
    if (!str_starts_with(l0, STR("OK RECT ")) || l0.len <= (isize)NTD_RECT_PFX_LEN) return 0;
    Str rem = str_trim(str_slice(l0, (isize)NTD_RECT_PFX_LEN, l0.len));
    i64 vals[NTD_RECT_FIELDS];
    for (i32 k = 0; k < NTD_RECT_FIELDS; ++k) {
        Cut sp = str_cut(rem, ' ');
        Str tok = str_trim(sp.head);
        if (!str_parse_i64(tok, &vals[k])) return 0;
        rem = sp.ok ? str_trim(sp.tail) : STR_EMPTY;
    }
    if (ox) *ox = (i32)vals[0];
    if (oy) *oy = (i32)vals[1];
    if (ow) *ow = (i32)vals[2];
    if (oh) *oh = (i32)vals[NTX_B3_OFF];
    return 1;
}

static inline b32 note_tab_drag_find_target_window(const NoteApp *app, i32 sx, i32 sy,
                                                   char *out_ep, isize ep_cap, i32 *out_rel_x) {
    if (out_ep && ep_cap > 0) out_ep[0] = 0;
    if (out_rel_x) *out_rel_x = IDX_NONE;
    if (!app || !app->cache_dir[0]) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    if (!note_instances_dir(app->cache_dir, dir, PATH_CAP)) {
        scratch_end(sc);
        return 0;
    }

    OS_DirEntry *ents = arena_push(sc.arena, OS_DirEntry, NOTE_INST_MAX_ENTRIES);
    isize n = os_fs_list_dir(dir, ents, NOTE_INST_MAX_ENTRIES);
    char *fpath = arena_push(sc.arena, char, PATH_CAP);
    NoteInstRecord *rec = arena_new(sc.arena, NoteInstRecord);
    u32 self_pid = os_get_pid();
    Str qreq = STR("QUERY_WINDOW_RECT\nEND\n");
    b32 found = 0;

    for (isize i = 0; i < n; ++i) {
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
            i32 wx = 0;
            i32 wy = 0;
            i32 ww = 0;
            i32 wh = 0;
            if (note_tab_drag_parse_rect_reply(str_make(resp, resp_len), &wx, &wy, &ww, &wh) &&
                ww > 0 && wh > 0 &&
                sx >= wx && sx < wx + ww && sy >= wy && sy < wy + wh) {
                if (out_ep && ep_cap > 0) cstr_copy_cstr(out_ep, ep_cap, rec->ipc_ep);
                if (out_rel_x) *out_rel_x = sx - wx;
                found = 1;
            }
        }
        os_mem_free(resp);
        if (found) break;
    }

    scratch_end(sc);
    return found;
}

static inline void note_tab_drag_complete_detached(NoteApp *app, i32 tab_idx) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return;
    if (app->tabs[tab_idx].is_diff) return;

    i32 sx = 0;
    i32 sy = 0;
    b32 have_pos = os_cursor_screen_pos(&sx, &sy);

    ArenaTemp sc = scratch_begin(0, 0);
    char *target_ep = arena_push(sc.arena, char, PATH_CAP);
    char *xfer_path = arena_push(sc.arena, char, PATH_CAP);
    i32 rel_x = IDX_NONE;

    if (have_pos &&
        note_tab_drag_find_target_window(app, sx, sy, target_ep, PATH_CAP, &rel_x) &&
        target_ep[0]) {
        if (note_tab_xfer_write(app, &app->tabs[tab_idx], xfer_path, PATH_CAP)) {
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
                (void)os_fs_remove(xfer_path);
            }
        }
        scratch_end(sc);
        return;
    }

    if (app->tab_count > 1) {
        char *exe = arena_push(sc.arena, char, PATH_CAP);
        if (os_get_exe_path(exe, PATH_CAP) && exe[0] &&
            note_tab_xfer_write(app, &app->tabs[tab_idx], xfer_path, PATH_CAP)) {
            char *pos_arg = arena_push(sc.arena, char, NTD_POS_BUF_CAP);
            cstr_fmt(pos_arg, NTD_POS_BUF_CAP, "%d,%d", sx, sy);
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

/* ---- Tab Drag UI Interaction & Ghost Pill Rendering ---- */

static inline void note_tab_drag_begin(NoteApp *app, i32 ti, i32 mx, i32 my) {
    if (!app) return;
    app->dragging_tab_idx = ti;
    app->drag_tab_start_x = mx;
    app->tab_drag_state = TAB_DRAG_PRESSED;
    app->drag_tab_target_idx = ti;
    app->fast_paint.valid = 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) {
        v3->tab_drag_start_y = my;
        v3->tab_drag_detached = 0;
        v3->tab_drag_over_window = 0;
    }
}

static inline void note_tab_drag_draw_ghost(NoteUi *ui, Rect tab_bar_r, const NoteTab *tab) {
    if (!ui || !ui->app || !ui->f.c || !tab || tab_bar_r.w <= 0 || tab_bar_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad_x = ui_sc(z, (f32)NTD_GHOST_PAD_X, NTD_BADGE_PAD);
    const char *base_t = tab->display_title[0] ? tab->display_title : "Scratch";
    Str tlabel = str_from_cstr(base_t);
    Str badge = (app->tab_count > 1) ? STR(" [+]") : STR(" [->]");
    i32 min_w = ui_sc(z, NTD_GHOST_MIN_DP, NTD_GHOST_MIN_W);
    i32 max_w = i32_min(tab_bar_r.w, ui_sc(z, NTD_GHOST_MAX_DP, NTD_GHOST_MAX_W));
    i32 text_w = os_text_width(OS_FONT_BOLD, f12, tlabel) + os_text_width(OS_FONT_REGULAR, f12, badge);
    i32 pw = i32_clamp(i32_min(min_w, max_w), text_w + pad_x * 2, max_w);
    i32 ph = i32_max(1, tab_bar_r.h - NTD_GHOST_SHADOW_OFF);
    i32 gx = i32_clamp(tab_bar_r.x, inp->mouse_x - pw / 2,
                       i32_max(tab_bar_r.x, tab_bar_r.x + tab_bar_r.w - pw));
    Rect gr = rect_make(gx, tab_bar_r.y + 1, pw, ph);

    draw_rect_fill(c, rect_make(gr.x + NTD_GHOST_SHADOW_OFF, gr.y + NTD_GHOST_SHADOW_OFF, gr.w, gr.h),
                   rgba(0, 0, 0, NTD_GHOST_SHADOW_A));
    Color gbg = th->bar_bg;
    gbg.a = NTD_GHOST_DETACH_A;
    draw_rect_fill(c, gr, gbg);
    draw_rect_outline(c, gr, th->accent_bg, 2);

    i32 gty = gr.y + (gr.h - fm12.line_height) / 2;
    i32 badge_w = os_text_width(OS_FONT_REGULAR, f12, badge);
    i32 avail_t = i32_max(0, gr.w - pad_x * 2 - badge_w);
    if (avail_t > 0) {
        canvas_push_clip(c, rect_make(gr.x + pad_x, gr.y, avail_t, gr.h));
        draw_text(c, OS_FONT_BOLD, f12, gr.x + pad_x, gty, tlabel, th->text);
        canvas_pop_clip(c);
    }
    if (badge_w > 0 && gr.w >= badge_w + pad_x) {
        draw_text(c, OS_FONT_REGULAR, f12, gr.x + gr.w - pad_x - badge_w, gty, badge, th->accent_bg);
    }
}

static inline void note_tab_drag_update_and_draw(NoteUi *ui, ChromeAnchors *ca, i32 tabs_h,
                                                 i32 win_ctrl_x0, const Str *tab_labels) {
    if (!ui || !ui->app || !ca) return;
    NoteApp *app = ui->app;
    if (app->tab_drag_state == TAB_DRAG_IDLE) return;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    i32 from = app->dragging_tab_idx;

    if (from < 0 || from >= app->tab_count) {
        app->tab_drag_state = TAB_DRAG_IDLE;
        app->dragging_tab_idx = IDX_NONE;
        app->drag_tab_target_idx = IDX_NONE;
        if (v3) v3->tab_drag_detached = 0;
        return;
    }

    if (!inp->btn_down[OS_MBTN_LEFT]) {
        b32 was_active = (app->tab_drag_state == TAB_DRAG_ACTIVE) ? 1 : 0;
        b32 was_detached = (v3 && v3->tab_drag_detached) ? 1 : 0;
        i32 target = app->drag_tab_target_idx;
        app->tab_drag_state = TAB_DRAG_IDLE;
        app->dragging_tab_idx = IDX_NONE;
        app->drag_tab_target_idx = IDX_NONE;
        if (v3) {
            v3->tab_drag_detached = 0;
            v3->tab_drag_over_window = 0;
        }
        if (was_active) {
            if (was_detached && !app->tabs[from].is_diff) {
                note_tab_drag_complete_detached(app, from);
                *ui->f.needs_redraw = 1;
            } else if (!was_detached && app->tab_count > 1 && target >= 0 && target != from) {
                note_app_reorder_tab(app, from, target);
                *ui->f.needs_redraw = 1;
            }
        }
        return;
    }

    i32 dx = i32_abs(inp->mouse_x - app->drag_tab_start_x);
    i32 dy = v3 ? i32_abs(inp->mouse_y - v3->tab_drag_start_y) : 0;
    if (dx >= NTD_DRAG_THRESH || dy >= NTD_DRAG_THRESH) {
        app->tab_drag_state = TAB_DRAG_ACTIVE;
    }
    if (app->tab_drag_state != TAB_DRAG_ACTIVE) return;

    app->fast_paint.valid = 0;
    b32 can_detach = !app->tabs[from].is_diff ? 1 : 0;
    if (v3 && can_detach) {
        i32 detach_y = i32_max(tabs_h + NTD_DETACH_PAD_Y, ui_sc(z, NTD_DETACH_Y_DP, NTD_DETACH_MIN_Y));
        b32 outside_win = (!inp->mouse_in_window || inp->mouse_y > detach_y ||
                           inp->mouse_y < -NTD_DETACH_TOP_Y ||
                           inp->mouse_x < -NTD_DETACH_SIDE_X ||
                           inp->mouse_x > c->w + NTD_DETACH_SIDE_X) ? 1 : 0;
        b32 back_in_bar = (inp->mouse_in_window && inp->mouse_y >= 0 &&
                           inp->mouse_y <= tabs_h + NTD_REATTACH_PAD_Y &&
                           inp->mouse_x >= 0 && inp->mouse_x < c->w) ? 1 : 0;
        if (outside_win) v3->tab_drag_detached = 1;
        else if (back_in_bar) v3->tab_drag_detached = 0;
    } else if (v3) {
        v3->tab_drag_detached = 0;
    }

    if (v3 && v3->tab_drag_detached) {
        Rect ghost_zone = rect_make(0, 0, i32_max(1, win_ctrl_x0), tabs_h);
        note_tab_drag_draw_ghost(ui, ghost_zone, &app->tabs[from]);
        *ui->f.cursor = OS_CURSOR_HAND;
        *ui->f.needs_redraw = 1;
        return;
    }

    if (app->tab_count <= 1) {
        *ui->f.cursor = OS_CURSOR_HAND;
        *ui->f.needs_redraw = 1;
        return;
    }

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 gap_m = ui_sc(z, (f32)NTD_GAP_M_DEF, NTD_GAP_M_MIN);
    f32 dot_r = f32_max(NTD_DIRTY_DOT_MIN, NTD_DIRTY_DOT_R_DP * z);
    i32 dot_d = i32_max(NTD_DIRTY_DOT_MIN_D, (i32)(dot_r + dot_r + NTD_HALF_F32));
    Color dirty_dot_col = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);

    i32 gap = app->tab_count;
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        if (ca->tab_rects[ti].w <= 0 || inp->mouse_x < ca->tab_rects[ti].x + ca->tab_rects[ti].w / 2) {
            gap = ti;
            break;
        }
    }
    i32 target = (gap < from) ? gap : ((gap > from + 1) ? (gap - 1) : from);
    app->drag_tab_target_idx = target;

    Rect src_r = ca->tab_rects[from];
    if (src_r.w > 0 && src_r.h > 0) {
        i32 max_gx = i32_max(0, win_ctrl_x0 - src_r.w);
        i32 gx = i32_clamp(0, src_r.x + (inp->mouse_x - app->drag_tab_start_x), max_gx);
        Rect gr = rect_make(gx, 0, src_r.w, src_r.h);
        draw_rect_fill(c, rect_make(gr.x + NTD_GHOST_SHADOW_OFF, gr.y + NTD_GHOST_SHADOW_OFF, gr.w, gr.h),
                       rgba(0, 0, 0, NTD_GHOST_SHADOW_A));
        Color gbg = th->bar_bg;
        gbg.a = NTD_GHOST_BG_A;
        draw_rect_fill(c, gr, gbg);
        draw_rect_outline(c, gr, th->accent_bg, 1);

        i32 gty = gr.y + (gr.h - fm12.line_height) / 2;
        i32 gtx = gr.x + gap_m;
        canvas_push_clip(c, rect_pad_xy(gr, gap_m, 0));
        if (app->tabs[from].is_diff || (!app->tabs[from].is_scratch && app->tabs[from].doc.dirty)) {
            Color dcol = app->tabs[from].is_diff ? th->accent_bg : dirty_dot_col;
            draw_circle_aa(c, (f32)gtx + dot_r, (f32)gr.y + (f32)gr.h * NTD_HALF_F32,
                           dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
            gtx += dot_d + gap_m;
        }
        draw_text(c, OS_FONT_BOLD, f12, gtx, gty, tab_labels[from], th->text);
        canvas_pop_clip(c);
    }

    if (target != from && (gap <= 0 || (gap <= app->tab_count && ca->tab_rects[gap - 1].w > 0))) {
        i32 ind_x = 0;
        if (gap <= 0) ind_x = 0;
        else if (gap >= app->tab_count || ca->tab_rects[gap].w <= 0) {
            Rect lr = ca->tab_rects[gap - 1];
            ind_x = lr.x + lr.w - NTD_TAB_IND_W / 2;
        } else {
            ind_x = ca->tab_rects[gap].x - NTD_TAB_IND_W / 2;
        }
        draw_rect_fill(c, rect_make(ind_x, 0, NTD_TAB_IND_W, tabs_h), th->accent_bg);
        draw_rect_fill(c, rect_make(i32_max(0, ind_x - (NTD_TAB_IND_CAP_W - NTD_TAB_IND_W) / 2),
                                    0, NTD_TAB_IND_CAP_W, NTD_TAB_IND_CAP_H), th->accent_bg);
    }
    *ui->f.cursor = OS_CURSOR_HAND;
    *ui->f.needs_redraw = 1;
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
            str_eq(arg, STR("--script")) || str_eq(arg, STR("--endpoint"))) {
            i += 1;
            continue;
        }
        if (arg.len <= 0 || arg.data[0] == '-') continue;
        out_files[n++] = str_to_cstr(a, arg);
    }
    return n;
}

static inline b32 note_single_inst_try_forward_current_cli(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *cdir = arena_push(sc.arena, char, PATH_CAP);
    os_get_app_dir(OS_DIR_CACHE, "notedesk", cdir, PATH_CAP);
    const char **files = arena_push(sc.arena, const char *, NTD_CLI_MAX_FILES);
    isize cnt = note_cli_collect_files(sc.arena, files, NTD_CLI_MAX_FILES);
    b32 ok = (cnt > 0 && note_single_inst_try_forward_cli(cdir, files, cnt)) ? 1 : 0;
    scratch_end(sc);
    return ok;
}
