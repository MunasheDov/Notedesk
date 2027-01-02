#pragma once

/*
 * app/note_named_sess.h — Named Sessions Persistence Engine (.ndsess) (Pure C11).
 *
 * Included once by app/note_views_dock.h right after app/note_viewstate.h.
 * Saves & loads complete named workspace snapshots in <config_dir>/sessions/<name>.ndsess:
 * open tabs, active tab, paths, embedded scratch/dirty document contents, language/EOL/indent,
 * full NoteFileViewState (scroll, cursor, selection, multi-cursor, all viewer states),
 * and key app view settings. Versioned & CRC-32 verified. Zero libc/POSIX, Win64 stack safe.
 */

enum {
    NDS_VERSION             = 1u,
    NDS_HDR_BYTES           = 16,
    NDS_HDR_LEN_OFF         = 8,
    NDS_HDR_CRC_OFF         = 12,
    NDS_MAGIC_B3            = 3,
    NDS_MAX_CONTENT_BYTES   = 8 * 1024 * 1024,
    NDS_MAX_FILE_BYTES      = 132 * 1024 * 1024,
    NDS_PER_TAB_OVERHEAD    = 8192,
    NDS_BASE_OVERHEAD       = 4096,
    NDS_READ_CHUNK          = 64 * 1024,
    NDS_DIR_LIST_MAX        = 256,
    NDS_PREVIEW_MAX_NAMES   = 3,
    NDS_EXT_LEN             = 7,
    NDS_STR16_MAX           = 0xFFFFu,

    NDS_VF_WORD_WRAP        = 1u << 0,
    NDS_VF_LINE_NUMS        = 1u << 1,
    NDS_VF_WHITESPACE       = 1u << 2,
    NDS_VF_SYNTAX           = 1u << 3,
    NDS_VF_MINIMAP          = 1u << 4,
    NDS_VF_DIR_BROWSER      = 1u << 5,

    NDS_TF_SCRATCH          = 1u << 0,
    NDS_TF_SCRATCH_HAS_FILE = 1u << 1,
    NDS_TF_DIRTY            = 1u << 2,
    NDS_TF_LANG_MANUAL      = 1u << 3,
    NDS_TF_MD_WYSIWYG       = 1u << 4,
    NDS_TF_WORD_MODE        = 1u << 5,
    NDS_TF_HEX_MODE         = 1u << 6,
    NDS_TF_DOC_MODE_MANUAL  = 1u << 7,
    NDS_TF_USE_SPACES       = 1u << 8,
    NDS_TF_INDENT_DETECTED  = 1u << 9,
    NDS_TF_INDENT_MANUAL    = 1u << 10,
    NDS_TF_HAS_CONTENT      = 1u << 11,
    NDS_TF_HAS_BOM          = 1u << 12,
};

typedef struct {
    u32               flags;
    u32               lang;
    u32               view_id;
    u8                doc_mode;
    u8                eol;
    u16               tab_width;
    char              path[PATH_CAP];
    char              display_title[NOTE_TITLE_CAP];
    const u8         *content_ptr;
    isize             content_len;
    NoteFileViewState vs;
} NoteNamedSessTab;

typedef struct {
    i64  saved_unix;
    char name[NOTE_NAMED_SESS_NAME_CAP];
    char preview[NOTE_NAMED_SESS_PREVIEW_CAP];
    i32  active_tab;
    i32  tab_count;
    u32  theme_id;
    char custom_theme_id[NOTE_TITLE_CAP];
    u32  view_flags;
    f32  zoom;
    i32  editor_font_size;
    u32  wide_margin;
} NoteNamedSessHdr;

static b32 nds_sanitize_name(Str raw_name, char *out_safe, isize cap) {
    if (!out_safe || cap <= 1) return 0;
    out_safe[0] = 0;
    Str s = str_trim(raw_name);
    if (s.len <= 0) return 0;
    if (str_eq(s, STR(".")) || str_eq(s, STR(".."))) return 0;

    isize max_n = isize_min(cap - 1, (isize)NOTE_NAMED_SESS_NAME_CAP - 1);
    isize w = 0;
    b32 has_non_dot = 0;
    for (isize i = 0; i < s.len && w < max_n; ++i) {
        u8 ch = s.data[i];
        if (ch == '/' || ch == '\\') return 0;
        b32 ok = (ascii_is_alnum(ch) || ch == ' ' || ch == '_' || ch == '-' || ch == '.') ? 1 : 0;
        u8 out_c = ok ? ch : (u8)'_';
        if (out_c == '.' && w == 0) out_c = '_';
        if (out_c == '.' && w > 0 && out_safe[w - 1] == '.') out_c = '_';
        if (out_c != '.' && out_c != ' ') has_non_dot = 1;
        out_safe[w++] = (char)out_c;
    }
    while (w > 0 && (out_safe[w - 1] == ' ' || out_safe[w - 1] == '.')) w--;
    out_safe[w] = 0;
    if (w <= 0 || !has_non_dot) {
        out_safe[0] = 0;
        return 0;
    }
    return 1;
}

static b32 nds_make_dir(const NoteApp *app, char *out_dir, isize cap) {
    if (!out_dir || cap <= 1) return 0;
    out_dir[0] = 0;
    if (!app) return 0;
    const char *base = app->config_dir[0]
                           ? app->config_dir
                           : (app->cache_dir[0] ? app->cache_dir : app->scratch_dir);
    if (!base || !base[0]) return 0;
    isize dlen = cstr_len(base);
    while (dlen > 1 && (base[dlen - 1] == '/' || base[dlen - 1] == '\\')) dlen--;
    isize n = cstr_fmt(out_dir, cap, "%.*s/sessions", (i32)dlen, base);
    if (n <= 0 || n >= cap) {
        out_dir[0] = 0;
        return 0;
    }
    return 1;
}

static void nds_match_existing_stem(const char *sdir, Str safe, char *out_stem, isize cap) {
    if (!sdir || !sdir[0] || safe.len <= 0 || !out_stem || cap <= 1) return;
    ArenaTemp sc = scratch_begin(0, 0);
    OS_DirEntry *entries = arena_push(sc.arena, OS_DirEntry, NDS_DIR_LIST_MAX);
    isize cnt = os_fs_list_dir(sdir, entries, NDS_DIR_LIST_MAX);
    for (isize i = 0; i < cnt; ++i) {
        if (entries[i].is_dir) continue;
        Str fn = str_from_cstr(entries[i].name);
        if (!str_ends_with(fn, STR(".ndsess")) || fn.len <= (isize)NDS_EXT_LEN) continue;
        Str stem = str_slice(fn, 0, fn.len - (isize)NDS_EXT_LEN);
        if (str_eq(stem, safe)) {
            cstr_copy(out_stem, cap, stem);
            scratch_end(sc);
            return;
        }
    }
    for (isize i = 0; i < cnt; ++i) {
        if (entries[i].is_dir) continue;
        Str fn = str_from_cstr(entries[i].name);
        if (!str_ends_with(fn, STR(".ndsess")) || fn.len <= (isize)NDS_EXT_LEN) continue;
        Str stem = str_slice(fn, 0, fn.len - (isize)NDS_EXT_LEN);
        if (str_eq_nocase(stem, safe)) {
            cstr_copy(out_stem, cap, stem);
            scratch_end(sc);
            return;
        }
    }
    scratch_end(sc);
}

static b32 nds_make_file_path(const NoteApp *app, Str name, char *out_dir, isize dir_cap,
                              char *out_path, isize path_cap) {
    if (!out_path || path_cap <= 1) return 0;
    out_path[0] = 0;
    char safe[NOTE_NAMED_SESS_NAME_CAP];
    if (!nds_sanitize_name(name, safe, (isize)sizeof(safe))) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *dbuf = out_dir ? out_dir : arena_push_raw(sc.arena, char, PATH_CAP);
    isize dcap = out_dir ? dir_cap : (isize)PATH_CAP;
    if (!nds_make_dir(app, dbuf, dcap)) {
        scratch_end(sc);
        return 0;
    }
    nds_match_existing_stem(dbuf, str_from_cstr(safe), safe, (isize)sizeof(safe));
    isize n = cstr_fmt(out_path, path_cap, "%s/%s.ndsess", dbuf, safe);
    scratch_end(sc);
    if (n <= 0 || n >= path_cap) {
        out_path[0] = 0;
        return 0;
    }
    return 1;
}

static void nds_wr_str16(NdbcWriter *w, Str s) {
    isize n = isize_min(s.len, (isize)NDS_STR16_MAX);
    if (n < 0) n = 0;
    ndbc_wr_u16(w, (u16)n);
    if (n > 0) ndbc_wr_bytes(w, s.data, n);
}

static b32 nds_rd_str16(NdbcReader *r, char *dst, isize cap) {
    u16 len = ndbc_rd_u16(r);
    if (r->failed || r->pos + (isize)len > r->len) {
        r->failed = 1;
        if (dst && cap > 0) dst[0] = 0;
        return 0;
    }
    if (dst && cap > 0) {
        isize copy_n = isize_min((isize)len, cap - 1);
        if (copy_n > 0) mem_copy(dst, r->buf + r->pos, (usize)copy_n);
        dst[copy_n] = 0;
    }
    r->pos += (isize)len;
    return 1;
}

static void nds_build_preview(const NoteApp *app, char *out, isize cap) {
    if (!out || cap <= 1) return;
    out[0] = 0;
    if (!app || !app->tabs) return;
    StrBuf sb = sb_from_buf(out, cap);
    i32 shown = 0;
    i32 total = 0;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (t->is_diff) continue;
        total++;
        if (shown < NDS_PREVIEW_MAX_NAMES) {
            const char *lbl = t->display_title[0] ? t->display_title : "Scratch";
            if (shown > 0) sb_cstr(&sb, ", ");
            sb_cstr(&sb, lbl);
            shown++;
        }
    }
    if (total > shown) {
        sb_fmt(&sb, ", +%d more", total - shown);
    }
}

static b32 nds_tab_wants_content(const NoteTab *t) {
    if (!t || t->is_diff || t->doc.is_binary) return 0;
    if (t->missing_file && !t->doc.dirty) return 0;
    if (t->doc.total_bytes < 0 || t->doc.total_bytes > (i64)NDS_MAX_CONTENT_BYTES) return 0;
    return (t->is_scratch || t->doc.dirty || !t->path[0]) ? 1 : 0;
}

static b32 nds_write_doc_content(NdbcWriter *w, const NoteDoc *doc) {
    i64 total = i64_max(0, doc->total_bytes);
    if (total > (i64)NDS_MAX_CONTENT_BYTES) return 0;
    ndbc_wr_u32(w, (u32)total);
    if (total <= 0) return w->overflow ? 0 : 1;
    if (w->overflow || w->len + (isize)total > w->cap) {
        w->overflow = 1;
        return 0;
    }
    i64 off = 0;
    while (off < total) {
        i64 chunk = i64_min((i64)NDS_READ_CHUNK, total - off);
        i64 got = doc_read_bytes(doc, off, w->buf + w->len, chunk);
        if (got != chunk) {
            w->overflow = 1;
            return 0;
        }
        w->len += (isize)got;
        off += got;
    }
    return 1;
}

static b32 nds_parse_header(NdbcReader *pr, NoteNamedSessHdr *hdr) {
    mem_zero(hdr, sizeof(*hdr));
    hdr->saved_unix = (i64)ndbc_rd_u64(pr);
    if (!nds_rd_str16(pr, hdr->name, (isize)sizeof(hdr->name))) return 0;
    hdr->active_tab = (i32)ndbc_rd_u32(pr);
    hdr->tab_count = (i32)ndbc_rd_u32(pr);
    if (!nds_rd_str16(pr, hdr->preview, (isize)sizeof(hdr->preview))) return 0;
    hdr->theme_id = ndbc_rd_u32(pr);
    if (!nds_rd_str16(pr, hdr->custom_theme_id, (isize)sizeof(hdr->custom_theme_id))) return 0;
    hdr->view_flags = ndbc_rd_u32(pr);
    hdr->zoom = nvs_rd_f32(pr);
    hdr->editor_font_size = (i32)ndbc_rd_u32(pr);
    hdr->wide_margin = ndbc_rd_u32(pr);
    if (pr->failed || hdr->tab_count < 0 || hdr->tab_count > NOTE_MAX_TABS) return 0;
    return 1;
}

static b32 nds_validate_outer(const u8 *data, isize len, b32 verify_crc,
                              const u8 **out_payload, isize *out_plen) {
    if (!data || len < NDS_HDR_BYTES) return 0;
    b32 magic_ok = (data[0] == 'N' && data[1] == 'D' && data[2] == 'S' &&
                    data[NDS_MAGIC_B3] == 'N') ? 1 : 0;
    NdbcReader hr = { .buf = data, .len = len, .pos = (isize)sizeof(u32), .failed = 0 };
    u32 version = ndbc_rd_u32(&hr);
    u32 payload_len = ndbc_rd_u32(&hr);
    u32 stored_crc = ndbc_rd_u32(&hr);
    if (!magic_ok || version != (u32)NDS_VERSION || (isize)payload_len != len - NDS_HDR_BYTES) {
        return 0;
    }
    if (verify_crc && base_crc32(data + NDS_HDR_BYTES, (usize)payload_len) != stored_crc) {
        return 0;
    }
    if (out_payload) *out_payload = data + NDS_HDR_BYTES;
    if (out_plen) *out_plen = (isize)payload_len;
    return 1;
}

static b32 nds_read_tab_rec(NdbcReader *pr, NoteNamedSessTab *rec) {
    mem_zero(rec, sizeof(*rec));
    rec->flags = ndbc_rd_u32(pr);
    rec->lang = ndbc_rd_u32(pr);
    rec->view_id = ndbc_rd_u32(pr);
    rec->doc_mode = ndbc_rd_u8(pr);
    rec->eol = ndbc_rd_u8(pr);
    rec->tab_width = ndbc_rd_u16(pr);
    if (!nds_rd_str16(pr, rec->path, (isize)sizeof(rec->path))) return 0;
    if (!nds_rd_str16(pr, rec->display_title, (isize)sizeof(rec->display_title))) return 0;

    u32 clen = ndbc_rd_u32(pr);
    if (pr->failed || clen > (u32)NDS_MAX_CONTENT_BYTES || pr->pos + (isize)clen > pr->len) {
        pr->failed = 1;
        return 0;
    }
    if ((rec->flags & (u32)NDS_TF_HAS_CONTENT) != 0u && clen > 0u) {
        rec->content_ptr = pr->buf + pr->pos;
        rec->content_len = (isize)clen;
    }
    pr->pos += (isize)clen;

    if (!nvs_read_entry_core(pr, &rec->vs, (u32)NVS_VERSION, 0)) return 0;
    return pr->failed ? 0 : 1;
}

static b32  nds_pin_is_pinned(const NoteApp *app, Str name);
static void nds_trash_evict_name(NoteApp *app, Str name);

b32 note_named_sess_save(NoteApp *app, Str name) {
    if (!app || !app->tabs) return 0;
    Str clean = str_trim(name);
    if (clean.len > (isize)NOTE_NAMED_SESS_NAME_CAP - 1) {
        clean.len = (isize)NOTE_NAMED_SESS_NAME_CAP - 1;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    char *sdir = arena_push_raw(sc.arena, char, PATH_CAP);
    char *fpath = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!nds_make_file_path(app, clean, sdir, PATH_CAP, fpath, PATH_CAP)) {
        note_app_set_status(app, "Invalid session name");
        scratch_end(sc);
        return 0;
    }

    note_viewstate_capture_all(app);

    i32 saved_count = 0;
    i32 saved_active = 0;
    isize total_content = 0;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (t->is_diff) continue;
        if (i == app->active_tab) saved_active = saved_count;
        if (nds_tab_wants_content(t)) total_content += (isize)i64_max(0, t->doc.total_bytes);
        saved_count++;
    }
    if (saved_count <= 0) {
        note_app_set_status(app, "No tabs to save in session");
        scratch_end(sc);
        return 0;
    }

    isize buf_cap = (isize)NDS_BASE_OVERHEAD + (isize)saved_count * (isize)NDS_PER_TAB_OVERHEAD + total_content;
    if (buf_cap > (isize)NDS_MAX_FILE_BYTES) {
        note_app_set_status(app, "Session exceeds maximum size limit");
        scratch_end(sc);
        return 0;
    }

    u8 *raw = (u8 *)os_mem_alloc((usize)buf_cap);
    if (!raw) {
        scratch_end(sc);
        return 0;
    }
    NdbcWriter w = { .buf = raw, .len = 0, .cap = buf_cap, .overflow = 0 };

    /* 16-byte outer header: magic "NDSN", version, payload_len, crc32 */
    ndbc_wr_bytes(&w, "NDSN", (isize)sizeof(u32));
    ndbc_wr_u32(&w, (u32)NDS_VERSION);
    ndbc_wr_u32(&w, 0u);
    ndbc_wr_u32(&w, 0u);

    /* Session header & app view settings */
    char *preview = arena_push_raw(sc.arena, char, NOTE_NAMED_SESS_PREVIEW_CAP);
    nds_build_preview(app, preview, NOTE_NAMED_SESS_PREVIEW_CAP);
    ndbc_wr_u64(&w, (u64)os_unix_time_sec());
    nds_wr_str16(&w, clean);
    ndbc_wr_u32(&w, (u32)saved_active);
    ndbc_wr_u32(&w, (u32)saved_count);
    nds_wr_str16(&w, str_from_cstr(preview));

    ndbc_wr_u32(&w, (u32)app->theme_id);
    nds_wr_str16(&w, str_from_cstr(app->custom_theme_id));
    u32 vfl = 0u;
    if (app->word_wrap) vfl |= (u32)NDS_VF_WORD_WRAP;
    if (app->show_line_numbers) vfl |= (u32)NDS_VF_LINE_NUMS;
    if (app->show_whitespace) vfl |= (u32)NDS_VF_WHITESPACE;
    if (app->syntax_highlight) vfl |= (u32)NDS_VF_SYNTAX;
    if (app->show_minimap) vfl |= (u32)NDS_VF_MINIMAP;
    if (app->show_dir_browser) vfl |= (u32)NDS_VF_DIR_BROWSER;
    ndbc_wr_u32(&w, vfl);
    nvs_wr_f32(&w, app->zoom);
    ndbc_wr_u32(&w, (u32)app->editor_font_size);
    ndbc_wr_u32(&w, (u32)app->wide_margin);

    NoteFileViewState *vs = arena_new(sc.arena, NoteFileViewState);
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (t->is_diff) continue;
        b32 has_content = nds_tab_wants_content(t);
        u32 tfl = 0u;
        if (t->is_scratch) tfl |= (u32)NDS_TF_SCRATCH;
        if (t->scratch_has_file) tfl |= (u32)NDS_TF_SCRATCH_HAS_FILE;
        if (t->doc.dirty) tfl |= (u32)NDS_TF_DIRTY;
        if (t->lang_manual) tfl |= (u32)NDS_TF_LANG_MANUAL;
        if (t->md_wysiwyg) tfl |= (u32)NDS_TF_MD_WYSIWYG;
        if (t->word_mode) tfl |= (u32)NDS_TF_WORD_MODE;
        if (t->hex_mode) tfl |= (u32)NDS_TF_HEX_MODE;
        if (t->doc_mode_manual) tfl |= (u32)NDS_TF_DOC_MODE_MANUAL;
        if (note_tab_effective_use_spaces(app, t)) tfl |= (u32)NDS_TF_USE_SPACES;
        if (t->indent_detected) tfl |= (u32)NDS_TF_INDENT_DETECTED;
        if (t->indent_manual) tfl |= (u32)NDS_TF_INDENT_MANUAL;
        if (has_content) tfl |= (u32)NDS_TF_HAS_CONTENT;
        if (t->doc.has_bom) tfl |= (u32)NDS_TF_HAS_BOM;

        ndbc_wr_u32(&w, tfl);
        ndbc_wr_u32(&w, (u32)t->lang);
        ndbc_wr_u32(&w, (u32)note_tab_derive_view_id(t));
        ndbc_wr_u8(&w, (u8)t->doc_mode);
        ndbc_wr_u8(&w, (u8)t->doc.eol);
        ndbc_wr_u16(&w, (u16)note_tab_effective_tab_width(app, t));
        nds_wr_str16(&w, str_from_cstr(t->path));
        nds_wr_str16(&w, str_from_cstr(t->display_title));

        if (has_content) {
            (void)nds_write_doc_content(&w, &t->doc);
        } else {
            ndbc_wr_u32(&w, 0u);
        }

        if (t->missing_file && !t->doc.dirty && t->path[0] && app->viewstate_cache) {
            const NoteViewStateCache *vc = (const NoteViewStateCache *)app->viewstate_cache;
            i32 vi = nvs_find_entry(vc, t->path, hash64_str(str_from_cstr(t->path)));
            if (vi >= 0) *vs = vc->entries[vi];
            else nvs_capture_tab_into(t, vs);
        } else {
            nvs_capture_tab_into(t, vs);
        }
        nvs_write_entry_core(&w, vs, 0);
    }

    b32 ok = 0;
    if (!w.overflow && w.len >= NDS_HDR_BYTES) {
        u32 payload_len = (u32)(w.len - NDS_HDR_BYTES);
        u32 crc = base_crc32(raw + NDS_HDR_BYTES, (usize)payload_len);
        ndbc_wr_u32_at(raw + NDS_HDR_LEN_OFF, payload_len);
        ndbc_wr_u32_at(raw + NDS_HDR_CRC_OFF, crc);
        os_fs_mkdir_p(sdir);
        ok = os_fs_write_file_atomic(fpath, raw, w.len);
    }
    os_mem_free(raw);
    if (ok) {
        nds_trash_evict_name(app, clean);
        cstr_copy(app->active_session_name, (isize)sizeof(app->active_session_name), clean);
        if (nds_pin_is_pinned(app, clean)) note_named_sess_sync_taskbar(app);
        note_app_set_status_fmt(app, "Saved session '%.*s' (%d %s)",
                                (i32)clean.len, clean.cdata,
                                saved_count, (saved_count == 1) ? "tab" : "tabs");
    } else {
        note_app_set_status(app, "Failed to save session");
    }
    scratch_end(sc);
    return ok;
}

static void nds_apply_app_settings(NoteApp *app, const NoteNamedSessHdr *hdr) {
    if (!app || !hdr) return;
    b32 applied_theme = 0;
    if (hdr->custom_theme_id[0]) {
        i32 tcnt = note_theme_total_count(app);
        for (i32 i = 0; i < tcnt; ++i) {
            const ThemePalette *tp = note_theme_at(app, i);
            if (tp && tp->id && cstr_eq(tp->id, hdr->custom_theme_id)) {
                note_app_set_theme_idx(app, i);
                applied_theme = 1;
                break;
            }
        }
    }
    if (!applied_theme && hdr->theme_id < (u32)THEME_COUNT) {
        note_app_set_theme(app, (ThemeId)hdr->theme_id);
    }

    app->word_wrap = ((hdr->view_flags & (u32)NDS_VF_WORD_WRAP) != 0u) ? 1 : 0;
    app->show_line_numbers = ((hdr->view_flags & (u32)NDS_VF_LINE_NUMS) != 0u) ? 1 : 0;
    app->show_whitespace = ((hdr->view_flags & (u32)NDS_VF_WHITESPACE) != 0u) ? 1 : 0;
    app->syntax_highlight = ((hdr->view_flags & (u32)NDS_VF_SYNTAX) != 0u) ? 1 : 0;
    app->show_minimap = ((hdr->view_flags & (u32)NDS_VF_MINIMAP) != 0u) ? 1 : 0;
    app->show_dir_browser = ((hdr->view_flags & (u32)NDS_VF_DIR_BROWSER) != 0u) ? 1 : 0;
    if (hdr->zoom == hdr->zoom && hdr->zoom >= app->tw.zoom_min && hdr->zoom <= app->tw.zoom_max) {
        app->zoom = hdr->zoom;
    }
    if (hdr->editor_font_size >= NOTE_FONT_SIZE_MIN && hdr->editor_font_size <= NOTE_FONT_SIZE_MAX) {
        note_app_set_editor_font_size(app, hdr->editor_font_size);
    }
    if (hdr->wide_margin < (u32)NOTE_MARGIN_COUNT) {
        note_app_set_margin(app, (NoteMarginMode)hdr->wide_margin);
    }
}

static void nds_apply_tab_extras(NoteApp *app, NoteTab *t, const NoteNamedSessTab *rec) {
    if (!app || !t || !rec) return;
    u32 tfl = rec->flags;
    if ((tfl & (u32)NDS_TF_LANG_MANUAL) != 0u && rec->lang < (u32)SYN_LANG_COUNT) {
        t->lang = (SynLang)rec->lang;
        t->lang_manual = 1;
    }
    if ((tfl & (u32)NDS_TF_INDENT_DETECTED) != 0u || (tfl & (u32)NDS_TF_INDENT_MANUAL) != 0u) {
        t->indent_detected = ((tfl & (u32)NDS_TF_INDENT_DETECTED) != 0u) ? 1 : 0;
        t->indent_manual = ((tfl & (u32)NDS_TF_INDENT_MANUAL) != 0u) ? 1 : 0;
        t->tab_use_spaces = ((tfl & (u32)NDS_TF_USE_SPACES) != 0u) ? 1 : 0;
        t->tab_indent_width = i32_clamp(NOTE_TAB_MIN, (i32)rec->tab_width, NOTE_TAB_MAX);
    }
    nvs_apply_entry_to_tab(t, &rec->vs);
    if (t->is_scratch && rec->display_title[0]) {
        cstr_copy_cstr(t->display_title, (isize)sizeof(t->display_title), rec->display_title);
    }
}

#include "app/note_missing_tab.h"

b32 note_named_sess_load(NoteApp *app, Str name) {
    if (!app || !app->tabs) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *fpath = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!nds_make_file_path(app, name, 0, 0, fpath, PATH_CAP)) {
        note_app_set_status(app, "Invalid session name");
        scratch_end(sc);
        return 0;
    }

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(fpath, NDS_MAX_FILE_BYTES, &data, &len) || !data) {
        os_mem_free(data);
        note_app_set_status(app, "Session file not found");
        scratch_end(sc);
        return 0;
    }

    const u8 *payload = 0;
    isize plen = 0;
    if (!nds_validate_outer(data, len, 1, &payload, &plen)) {
        os_mem_free(data);
        note_app_set_status(app, "Session file is corrupted");
        scratch_end(sc);
        return 0;
    }

    NdbcReader pr = { .buf = payload, .len = plen, .pos = 0, .failed = 0 };
    NoteNamedSessHdr *hdr = arena_new(sc.arena, NoteNamedSessHdr);
    if (!nds_parse_header(&pr, hdr) || hdr->tab_count <= 0) {
        os_mem_free(data);
        note_app_set_status(app, "Session file is invalid");
        scratch_end(sc);
        return 0;
    }

    NoteNamedSessTab *recs = arena_push(sc.arena, NoteNamedSessTab, hdr->tab_count);
    for (i32 i = 0; i < hdr->tab_count; ++i) {
        if (!nds_read_tab_rec(&pr, &recs[i])) break;
    }
    if (pr.failed || pr.pos != pr.len) {
        os_mem_free(data);
        note_app_set_status(app, "Session file is truncated");
        scratch_end(sc);
        return 0;
    }

    /* Flush & capture current workspace before replacing tabs (never triggers app quit!) */
    note_viewstate_capture_all(app);
    note_app_flush_scratches_and_undo(app, os_now_sec(), 1);
    nds_clear_all_tabs(app);

    Str disp = hdr->name[0] ? str_from_cstr(hdr->name) : str_trim(name);
    const char *disp_c = str_to_cstr(sc.arena, disp);

    i32 idx_map[NOTE_MAX_TABS];
    for (i32 i = 0; i < NOTE_MAX_TABS; ++i) idx_map[i] = IDX_NONE;
    i32 opened = 0;
    i32 missing_opened = 0;

    for (i32 i = 0; i < hdr->tab_count && app->tab_count < NOTE_MAX_TABS; ++i) {
        const NoteNamedSessTab *rec = &recs[i];
        b32 is_scr = ((rec->flags & (u32)NDS_TF_SCRATCH) != 0u) ? 1 : 0;
        b32 has_content = ((rec->flags & (u32)NDS_TF_HAS_CONTENT) != 0u) ? 1 : 0;
        b32 is_dirty = ((rec->flags & (u32)NDS_TF_DIRTY) != 0u) ? 1 : 0;
        b32 disk_exists = (!is_scr && rec->path[0] && os_fs_mtime_sec(rec->path) > 0) ? 1 : 0;
        i32 ti = IDX_NONE;

        if (!is_scr && rec->path[0]) {
            for (i32 j = 0; j < app->tab_count; ++j) {
                if (!app->tabs[j].is_diff && cstr_eq(app->tabs[j].path, rec->path)) {
                    idx_map[i] = j;
                    ti = j;
                    break;
                }
            }
            if (ti >= 0) continue;
        }

        if (disk_exists) {
            ti = note_app_open_path_ex(app, rec->path, 0, 0);
            if (ti >= 0) {
                NoteTab *t = &app->tabs[ti];
                if (has_content) {
                    Str body = (rec->content_ptr && rec->content_len > 0)
                                   ? str_make(rec->content_ptr, rec->content_len)
                                   : STR_EMPTY;
                    NoteEncoding orig_enc = t->doc.encoding;
                    doc_set_text_mem_with_encoding(&t->doc, body, NOTE_ENC_UTF8, 1);
                    t->doc.encoding = orig_enc;
                    cstr_copy_cstr(t->doc.orig_path, (isize)sizeof(t->doc.orig_path), t->path);
                    t->doc.eol = (rec->eol < (u8)NOTE_EOL_COUNT) ? (NoteEol)rec->eol : NOTE_EOL_LF;
                    t->doc.has_bom = ((rec->flags & (u32)NDS_TF_HAS_BOM) != 0u) ? 1 : 0;
                    if (is_dirty) {
                        t->doc.clean_bytes = IDX_NONE;
                        t->doc.has_clean_hash = 0;
                        t->doc.edit_gen++;
                        t->doc.dirty = 1;
                        t->doc.saved_gen = 0;
                    } else {
                        t->doc.dirty = 0;
                        t->doc.saved_gen = t->doc.edit_gen;
                    }
                    note_app_refresh_tab_meta(app, t);
                }
                nds_apply_tab_extras(app, t, rec);
                idx_map[i] = ti;
                opened++;
            } else {
                nvs_seed_entry(app, rec->path, &rec->vs);
                ti = note_app_open_missing_tab(app, rec->path, rec->display_title,
                                               "File could not be opened (unreadable or access denied)",
                                               disp_c);
                if (ti >= 0) {
                    idx_map[i] = ti;
                    opened++;
                    missing_opened++;
                }
            }
        } else if (!is_scr && rec->path[0]) {
            nvs_seed_entry(app, rec->path, &rec->vs);
            ti = note_app_open_missing_tab(app, rec->path, rec->display_title,
                                           "File not found on disk", disp_c);
            if (ti >= 0) {
                NoteTab *t = &app->tabs[ti];
                if (has_content && rec->content_ptr && rec->content_len > 0) {
                    doc_set_text_mem(&t->doc, str_make(rec->content_ptr, rec->content_len));
                    t->doc.eol = (rec->eol < (u8)NOTE_EOL_COUNT) ? (NoteEol)rec->eol : NOTE_EOL_LF;
                    t->doc.has_bom = ((rec->flags & (u32)NDS_TF_HAS_BOM) != 0u) ? 1 : 0;
                    t->doc.clean_bytes = IDX_NONE;
                    t->doc.has_clean_hash = 0;
                    t->doc.edit_gen++;
                    t->doc.dirty = 1;
                    t->doc.saved_gen = 0;
                    note_app_refresh_tab_meta(app, t);
                    nds_apply_tab_extras(app, t, rec);
                }
                idx_map[i] = ti;
                opened++;
                missing_opened++;
            }
        } else if (is_scr || !rec->path[0] || has_content) {
            ti = note_app_new_scratch_tab(app, 0);
            if (ti >= 0) {
                NoteTab *t = &app->tabs[ti];
                if (has_content && rec->content_ptr && rec->content_len > 0) {
                    doc_set_text_mem(&t->doc, str_make(rec->content_ptr, rec->content_len));
                }
                t->doc.eol = (rec->eol < (u8)NOTE_EOL_COUNT) ? (NoteEol)rec->eol : NOTE_EOL_LF;
                t->doc.has_bom = ((rec->flags & (u32)NDS_TF_HAS_BOM) != 0u) ? 1 : 0;
                b32 need_autosave = (is_dirty || (!t->scratch_has_file && t->doc.total_bytes > 0)) ? 1 : 0;
                if (need_autosave) {
                    t->doc.clean_bytes = IDX_NONE;
                    t->doc.has_clean_hash = 0;
                    t->doc.edit_gen++;
                    t->doc.dirty = 1;
                    t->doc.saved_gen = 0;
                } else {
                    t->doc.dirty = 0;
                    t->doc.saved_gen = t->doc.edit_gen;
                }
                if (need_autosave && t->scratch_dirty_since == 0.0) t->scratch_dirty_since = app->last_time_sec;
                note_app_refresh_tab_meta(app, t);
                nds_apply_tab_extras(app, t, rec);
                idx_map[i] = ti;
                opened++;
            }
        }
    }

    if (app->tab_count <= 0) {
        (void)note_app_new_scratch_tab(app, 1);
    }
    if (app->tab_count > 0) {
        i32 mapped = (hdr->active_tab >= 0 && hdr->active_tab < hdr->tab_count)
                         ? idx_map[hdr->active_tab]
                         : IDX_NONE;
        i32 want_act = (mapped >= 0) ? mapped : hdr->active_tab;
        app->active_tab = i32_clamp(0, want_act, app->tab_count - 1);
        if (!app->tabs[app->active_tab].is_scratch && !app->tabs[app->active_tab].missing_file) {
            note_dir_browser_sync_root(app);
        }
    }

    nds_apply_app_settings(app, hdr);
    cstr_copy(app->active_session_name, (isize)sizeof(app->active_session_name), disp);
    app->fast_paint.valid = 0;
    note_app_sync_window_title(app);
    note_app_mark_config_dirty(app, 0, app->last_time_sec);

    if (missing_opened > 0) {
        note_app_set_status_fmt(app, "Loaded session '%.*s' (%d %s, %d missing)",
                                (i32)disp.len, disp.cdata,
                                opened, (opened == 1) ? "tab" : "tabs", missing_opened);
    } else {
        note_app_set_status_fmt(app, "Loaded session '%.*s' (%d %s)",
                                (i32)disp.len, disp.cdata,
                                opened, (opened == 1) ? "tab" : "tabs");
    }
    os_mem_free(data);
    scratch_end(sc);
    return 1;
}

static b32 nds_probe_file_full(const char *fpath, const char *fname, b32 verify_crc,
                               NoteNamedSessInfo *out_info, NoteNamedSessDetail *out_det) {
    if (out_info) mem_zero(out_info, sizeof(*out_info));
    if (out_det) mem_zero(out_det, sizeof(*out_det));
    OS_FileMap fm = {0};
    u8 *heap_buf = 0;
    const u8 *data = 0;
    isize len = 0;
    if (os_fs_mmap_ro(fpath, &fm)) {
        data = fm.data;
        len = (isize)fm.size;
    } else if (os_fs_read_file(fpath, NDS_MAX_FILE_BYTES, &heap_buf, &len)) {
        data = heap_buf;
    }

    b32 ok = 0;
    const u8 *payload = 0;
    isize plen = 0;
    if (data && nds_validate_outer(data, len, verify_crc, &payload, &plen)) {
        NdbcReader pr = { .buf = payload, .len = plen, .pos = 0, .failed = 0 };
        ArenaTemp sc = scratch_begin(0, 0);
        NoteNamedSessHdr *hdr = arena_new(sc.arena, NoteNamedSessHdr);
        if (nds_parse_header(&pr, hdr)) {
            NoteNamedSessInfo info;
            mem_zero(&info, sizeof(info));
            if (hdr->name[0]) {
                cstr_copy_cstr(info.name, (isize)sizeof(info.name), hdr->name);
            } else if (fname && fname[0]) {
                isize flen = cstr_len(fname);
                isize stem = (flen > (isize)NDS_EXT_LEN) ? (flen - (isize)NDS_EXT_LEN) : flen;
                cstr_copy(info.name, (isize)sizeof(info.name), str_make(fname, stem));
            }
            cstr_copy_cstr(info.preview, (isize)sizeof(info.preview), hdr->preview);
            info.saved_unix = hdr->saved_unix;
            info.tab_count = hdr->tab_count;
            info.theme_id = hdr->theme_id;
            info.view_flags = hdr->view_flags;
            info.zoom = hdr->zoom;
            info.editor_font_size = hdr->editor_font_size;

            NoteNamedSessTab *rec = arena_new(sc.arena, NoteNamedSessTab);
            i32 parsed_tabs = 0;
            for (i32 i = 0; i < hdr->tab_count && i < NOTE_MAX_TABS; ++i) {
                if (!nds_read_tab_rec(&pr, rec)) break;
                b32 is_scr = ((rec->flags & (u32)NDS_TF_SCRATCH) != 0u) ? 1 : 0;
                b32 is_dirty = ((rec->flags & (u32)NDS_TF_DIRTY) != 0u) ? 1 : 0;
                b32 has_cnt = ((rec->flags & (u32)NDS_TF_HAS_CONTENT) != 0u) ? 1 : 0;
                b32 is_miss = (!is_scr && rec->path[0] && os_fs_mtime_sec(rec->path) <= 0) ? 1 : 0;
                if (is_scr) info.scratch_count++;
                if (is_dirty) info.dirty_count++;
                if (is_miss) info.missing_count++;
                if (out_det) {
                    NoteNamedSessTabSummary *ts = &out_det->tabs[parsed_tabs];
                    cstr_copy_cstr(ts->path, (isize)sizeof(ts->path), rec->path);
                    Str lbl = rec->display_title[0]
                                  ? str_from_cstr(rec->display_title)
                                  : (rec->path[0] ? note_prev_path_part(str_from_cstr(rec->path), 1)
                                                  : STR("Scratch"));
                    cstr_copy(ts->title, (isize)sizeof(ts->title), lbl.len > 0 ? lbl : STR("Scratch"));
                    ts->flags = rec->flags;
                    ts->view_id = rec->view_id;
                    ts->lang = rec->lang;
                    ts->is_scratch = is_scr;
                    ts->is_dirty = is_dirty;
                    ts->is_missing = is_miss;
                    ts->is_active = (i == hdr->active_tab) ? 1 : 0;
                    ts->has_content = has_cnt;
                }
                parsed_tabs++;
            }
            if (!pr.failed) {
                info.tab_count = parsed_tabs;
                if (out_info) *out_info = info;
                if (out_det) {
                    out_det->info = info;
                    out_det->count = parsed_tabs;
                    out_det->valid = 1;
                }
                ok = 1;
            }
        }
        scratch_end(sc);
    }

    if (fm.mapped || fm.data) os_fs_munmap(&fm);
    os_mem_free(heap_buf);
    return ok;
}

#include "app/note_sess_pin.h"

b32 note_named_sess_inspect(const NoteApp *app, Str name, NoteNamedSessDetail *out) {
    if (!app || !out) return 0;
    mem_zero(out, sizeof(*out));
    ArenaTemp sc = scratch_begin(0, 0);
    char *fpath = arena_push_raw(sc.arena, char, PATH_CAP);
    b32 ok = nds_make_file_path(app, name, 0, 0, fpath, PATH_CAP) &&
             nds_probe_file_full(fpath, 0, 0, 0, out);
    if (ok) {
        out->info.pinned = nds_pin_is_pinned(app, str_from_cstr(out->info.name));
    }
    scratch_end(sc);
    return ok;
}

static b32 nds_info_comes_before(const NoteNamedSessInfo *a, const NoteNamedSessInfo *b) {
    if (a->pinned != b->pinned) return a->pinned ? 1 : 0;
    if (a->saved_unix != b->saved_unix) return (a->saved_unix > b->saved_unix) ? 1 : 0;
    isize i = 0;
    while (a->name[i] && b->name[i]) {
        u8 ca = ascii_lower((u8)a->name[i]);
        u8 cb = ascii_lower((u8)b->name[i]);
        if (ca != cb) return (ca < cb) ? 1 : 0;
        i++;
    }
    return (a->name[i] == 0 && b->name[i] != 0) ? 1 : 0;
}

i32 note_named_sess_list(const NoteApp *app, NoteNamedSessInfo *out, i32 cap) {
    if (!app || !out || cap <= 0) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *sdir = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!nds_make_dir(app, sdir, PATH_CAP)) {
        scratch_end(sc);
        return 0;
    }

    OS_DirEntry *entries = arena_push(sc.arena, OS_DirEntry, NDS_DIR_LIST_MAX);
    isize n = os_fs_list_dir(sdir, entries, NDS_DIR_LIST_MAX);
    if (n <= 0) {
        scratch_end(sc);
        return 0;
    }

    char *fpath = arena_push_raw(sc.arena, char, PATH_CAP);
    NdsPinName *pins = arena_push(sc.arena, NdsPinName, NOTE_NAMED_SESS_MAX_LIST);
    i32 pin_cnt = nds_pin_load_list(app, pins, NOTE_NAMED_SESS_MAX_LIST);
    i32 count = 0;
    i32 limit = i32_min(cap, NOTE_NAMED_SESS_MAX_LIST);
    for (isize i = 0; i < n && count < limit; ++i) {
        if (entries[i].is_dir) continue;
        Str fn = str_from_cstr(entries[i].name);
        if (!str_ends_with(fn, STR(".ndsess"))) continue;
        isize plen = cstr_fmt(fpath, PATH_CAP, "%s/%s", sdir, entries[i].name);
        if (plen <= 0 || plen >= PATH_CAP) continue;
        if (nds_probe_file_full(fpath, entries[i].name, 0, &out[count], 0)) {
            out[count].pinned =
                (nds_pin_find_idx(pins, pin_cnt, str_from_cstr(out[count].name)) >= 0) ? 1 : 0;
            count++;
        }
    }

    /* Sort newest saved_unix first */
    for (i32 i = 1; i < count; ++i) {
        NoteNamedSessInfo key = out[i];
        i32 j = i - 1;
        while (j >= 0 && nds_info_comes_before(&key, &out[j])) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }

    scratch_end(sc);
    return count;
}

b32 note_named_sess_delete(NoteApp *app, Str name) {
    if (!app) return 0;
    Str clean = str_trim(name);
    if (clean.len <= 0) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *fpath = arena_push_raw(sc.arena, char, PATH_CAP);
    b32 ok = 0;
    if (nds_make_file_path(app, clean, 0, 0, fpath, PATH_CAP)) {
        u8 *backup = 0;
        isize backup_len = 0;
        (void)os_fs_read_file(fpath, NDS_MAX_FILE_BYTES, &backup, &backup_len);
        b32 was_pinned = nds_pin_is_pinned(app, clean);
        b32 was_active = (app->active_session_name[0] &&
                          str_eq_nocase(str_from_cstr(app->active_session_name), clean)) ? 1 : 0;
        ok = os_fs_remove(fpath);
        if (ok) {
            nds_trash_push(app, clean, backup, backup_len, was_pinned, was_active);
            if (was_active) app->active_session_name[0] = 0;
            if (nds_pin_remove_name(app, clean)) note_named_sess_sync_taskbar(app);
        } else {
            os_mem_free(backup);
        }
    }
    scratch_end(sc);
    return ok;
}
