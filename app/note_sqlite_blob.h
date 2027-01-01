#pragma once

/*
 * app/note_sqlite_blob.h — SQLite BLOB Inspector & Editable Tab Round-Trip (Pure C11).
 * Included by app/note_sqlite_ui.c. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NSQLB_MAX_BYTES        = 16 * 1024 * 1024,
    NSQLB_CHUNK_BYTES      = 1024 * 1024,
    NSQLB_HEX_NIBBLE_SHIFT = 4,
    NSQLB_HEX_NIBBLE_MASK  = 0x0F,
    NSQLB_HEX_ALPHA_OFF    = 10,
    NSQLB_IMG_MIN_BYTES    = 4,
    NSQLB_IDX_3            = 3,
    NSQLB_WEBP_MIN_BYTES   = 12,
    NSQLB_WEBP_OFF         = 8,
    NSQLB_PNG_B0           = 0x89,
    NSQLB_JPG_B0           = 0xFF,
    NSQLB_JPG_B1           = 0xD8,
    NSQLB_JPG_B2           = 0xFF,
    NSQLB_JPG_MIN_BYTES    = 3,
    NSQLB_UTF8_ASCII_MAX   = 0x7F,
    NSQLB_UTF8_2_MIN       = 0xC2,
    NSQLB_UTF8_2_MAX       = 0xDF,
    NSQLB_UTF8_3_MIN       = 0xE0,
    NSQLB_UTF8_3_MAX       = 0xEF,
    NSQLB_UTF8_4_MIN       = 0xF0,
    NSQLB_UTF8_4_MAX       = 0xF4,
    NSQLB_UTF8_E0_MIN      = 0xA0,
    NSQLB_UTF8_3_SURR      = 0xED,
    NSQLB_UTF8_ED_MAX      = 0x9F,
    NSQLB_UTF8_F0_MIN      = 0x90,
    NSQLB_UTF8_F4_MAX      = 0x8F,
    NSQLB_UTF8_CONT_MASK   = 0xC0,
    NSQLB_UTF8_CONT_VAL    = 0x80,
    NSQLB_UTF8_3_LEN       = 3,
    NSQLB_UTF8_4_LEN       = 4,
    NSQLB_IMG_MD_CAP       = 512,
    NSQLB_ASSET_NAME_CAP   = 32,
};

static const f64 NSQLB_DBL_CLICK_SEC = 0.45;

/* ---- BLOB Cell Detection & Hex / UTF-8 / Image Sniffing Helpers ---- */

static b32 nsql_parse_blob_marker(Str s, i64 *out_size) {
    if (out_size) *out_size = 0;
    if (!str_starts_with(s, STR("<BLOB ")) || !str_ends_with(s, STR(" bytes>"))) return 0;
    isize pfx = (isize)sizeof("<BLOB ") - 1;
    isize sfx = (isize)sizeof(" bytes>") - 1;
    if (s.len <= pfx + sfx) return 0;
    i64 sz = 0;
    if (!str_parse_i64(str_slice(s, pfx, s.len - sfx), &sz) || sz < 0) return 0;
    if (out_size) *out_size = sz;
    return 1;
}

static b32 nsql_cell_is_blob(const NoteSqliteState *sv, i64 row, i32 col) {
    if (!sv || row < 0 || row >= sv->res.row_count || col < 0 || col >= sv->res.col_count) return 0;
    b32 is_n = 0, is_d = 0;
    Str cell = nsql_effective_cell(sv, row, col, &is_n, &is_d);
    return (!is_n && nsql_parse_blob_marker(cell, 0)) ? 1 : 0;
}

static i32 nsqlb_hex_digit(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + NSQLB_HEX_ALPHA_OFF;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + NSQLB_HEX_ALPHA_OFF;
    return IDX_NONE;
}

static isize nsqlb_hex_decode(Str hex, u8 *dst, isize cap) {
    isize w = 0;
    for (isize i = 0; i + 1 < hex.len && w < cap; i += 2) {
        i32 hi = nsqlb_hex_digit(hex.data[i]);
        i32 lo = nsqlb_hex_digit(hex.data[i + 1]);
        if (hi < 0 || lo < 0) return IDX_NONE;
        dst[w++] = (u8)((hi << NSQLB_HEX_NIBBLE_SHIFT) | lo);
    }
    return w;
}

static void nsqlb_append_hex(NoteExpBuf *b, const u8 *bytes, isize len) {
    static const char kHex[] = "0123456789ABCDEF";
    for (isize i = 0; i < len && !b->oom; ++i) {
        note_exp_buf_char(b, (u8)kHex[(bytes[i] >> NSQLB_HEX_NIBBLE_SHIFT) & NSQLB_HEX_NIBBLE_MASK]);
        note_exp_buf_char(b, (u8)kHex[bytes[i] & NSQLB_HEX_NIBBLE_MASK]);
    }
}

static b32 nsqlb_sniff_image(const u8 *b, isize len, const char **out_ext, const char **out_mime) {
    if (!b || len < NSQLB_JPG_MIN_BYTES) return 0;
    if (len >= NSQLB_IMG_MIN_BYTES && b[0] == NSQLB_PNG_B0 && b[1] == 'P' && b[2] == 'N' && b[NSQLB_IDX_3] == 'G') {
        *out_ext = "png";
        *out_mime = "image/png";
        return 1;
    }
    if (b[0] == NSQLB_JPG_B0 && b[1] == NSQLB_JPG_B1 && b[2] == NSQLB_JPG_B2) {
        *out_ext = "jpg";
        *out_mime = "image/jpeg";
        return 1;
    }
    if (len >= NSQLB_IMG_MIN_BYTES && b[0] == 'G' && b[1] == 'I' && b[2] == 'F' && b[NSQLB_IDX_3] == '8') {
        *out_ext = "gif";
        *out_mime = "image/gif";
        return 1;
    }
    if (len >= NSQLB_WEBP_MIN_BYTES && b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[NSQLB_IDX_3] == 'F' &&
        b[NSQLB_WEBP_OFF] == 'W' && b[NSQLB_WEBP_OFF + 1] == 'E' &&
        b[NSQLB_WEBP_OFF + 2] == 'B' && b[NSQLB_WEBP_OFF + NSQLB_IDX_3] == 'P') {
        *out_ext = "webp";
        *out_mime = "image/webp";
        return 1;
    }
    return 0;
}

static inline b32 nsqlb_is_cont(u8 c) {
    return (c & NSQLB_UTF8_CONT_MASK) == NSQLB_UTF8_CONT_VAL;
}

static b32 nsqlb_is_valid_utf8_text(const u8 *b, isize len) {
    if (!b || len <= 0) return 1;
    for (isize i = 0; i < len;) {
        u8 c0 = b[i];
        if (c0 == 0u) return 0;
        if (c0 <= NSQLB_UTF8_ASCII_MAX) {
            i++;
        } else if (c0 >= NSQLB_UTF8_2_MIN && c0 <= NSQLB_UTF8_2_MAX) {
            if (i + 1 >= len || !nsqlb_is_cont(b[i + 1])) return 0;
            i += 2;
        } else if (c0 >= NSQLB_UTF8_3_MIN && c0 <= NSQLB_UTF8_3_MAX) {
            if (i + 2 >= len || !nsqlb_is_cont(b[i + 1]) || !nsqlb_is_cont(b[i + 2])) return 0;
            if (c0 == NSQLB_UTF8_3_MIN && b[i + 1] < NSQLB_UTF8_E0_MIN) return 0;
            if (c0 == NSQLB_UTF8_3_SURR && b[i + 1] > NSQLB_UTF8_ED_MAX) return 0;
            i += NSQLB_UTF8_3_LEN;
        } else if (c0 >= NSQLB_UTF8_4_MIN && c0 <= NSQLB_UTF8_4_MAX) {
            if (i + NSQLB_IDX_3 >= len || !nsqlb_is_cont(b[i + 1]) || !nsqlb_is_cont(b[i + 2]) || !nsqlb_is_cont(b[i + NSQLB_IDX_3])) return 0;
            if (c0 == NSQLB_UTF8_4_MIN && b[i + 1] < NSQLB_UTF8_F0_MIN) return 0;
            if (c0 == NSQLB_UTF8_4_MAX && b[i + 1] > NSQLB_UTF8_F4_MAX) return 0;
            i += NSQLB_UTF8_4_LEN;
        } else {
            return 0;
        }
    }
    return 1;
}

/* ---- Raw BLOB Fetchers (Live Plugin Hex Query & B-Tree Fallback Reader) ---- */

static void nsqlb_append_where(NoteExpBuf *q, b32 has_rowid, i64 rowid, Str pk_col, Str pk_val) {
    if (has_rowid) {
        note_exp_buf_fmt(q, " WHERE rowid = %lld", rowid);
    } else {
        note_exp_buf_cstr(q, " WHERE ");
        nsql_sql_quoted(q, pk_col, '"');
        note_exp_buf_cstr(q, " = ");
        nsql_sql_quoted(q, pk_val, '\'');
    }
}

static b32 nsqlb_extract_single_hex(Str reply, Str *out_hex) {
    *out_hex = STR_EMPTY;
    for (Str rem = reply; rem.len > 0;) {
        Cut lc = str_cut(rem, '\n');
        Str ln = nsql_strip_cr(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (str_starts_with(ln, STR("ROW\t"))) {
            Str body = str_slice(ln, (isize)sizeof("ROW\t") - 1, ln.len);
            Cut tc = str_cut(body, '\t');
            if (tc.head.len == 2 && tc.head.data[0] == '\\' && tc.head.data[1] == 'N') return 0;
            *out_hex = tc.head;
            return 1;
        }
    }
    return 0;
}

static b32 nsqlb_fetch_plugin(NoteApp *app, const char *db_path, Str table, Str col,
                              b32 has_rowid, i64 rowid, Str pk_col, Str pk_val, i64 est_len,
                              u8 **out_bytes, isize *out_len, char *err, isize err_cap) {
    *out_bytes = 0;
    *out_len = 0;
    if (est_len > NSQLB_MAX_BYTES) {
        cstr_copy_cstr(err, err_cap, "BLOB exceeds 16 MiB limit");
        return 0;
    }
    if (est_len == 0) return 1;

    NoteExpBuf raw = {0};
    ArenaTemp sc = scratch_begin(0, 0);
    i64 total = (est_len > 0) ? est_len : NSQLB_CHUNK_BYTES;
    b32 chunked = (est_len > NSQLB_CHUNK_BYTES) ? 1 : 0;
    b32 ok = 1;
    for (i64 off = 0; ok && off < total;) {
        i64 take = chunked ? i64_min((i64)NSQLB_CHUNK_BYTES, total - off) : total;
        NoteExpBuf pay = {0};
        note_exp_buf_fmt(&pay, "%s\n1\nSELECT ", db_path);
        if (chunked) {
            note_exp_buf_cstr(&pay, "hex(substr(");
            nsql_sql_quoted(&pay, col, '"');
            note_exp_buf_fmt(&pay, ", %lld, %lld)) FROM ", off + 1, take);
        } else {
            note_exp_buf_cstr(&pay, "hex(");
            nsql_sql_quoted(&pay, col, '"');
            note_exp_buf_cstr(&pay, ") FROM ");
        }
        nsql_sql_quoted(&pay, table, '"');
        nsqlb_append_where(&pay, has_rowid, rowid, pk_col, pk_val);
        ArenaTemp ct = arena_temp_begin(sc.arena);
        Str reply = STR_EMPTY;
        ok = !pay.oom && nsql_plugin_call(app, STR("query"), str_make(pay.data, pay.len), sc.arena, &reply, err, err_cap);
        note_exp_buf_free(&pay);
        Str hex = STR_EMPTY;
        if (ok && nsqlb_extract_single_hex(reply, &hex)) {
            isize nbytes = hex.len / 2;
            if (nbytes > 0) {
                u8 *tmp = arena_push_raw(sc.arena, u8, nbytes);
                isize dec = nsqlb_hex_decode(hex, tmp, nbytes);
                if (dec < 0 || raw.len + dec > NSQLB_MAX_BYTES) ok = 0;
                else note_exp_buf_put(&raw, tmp, dec);
            }
            if (!chunked || nbytes < take) break;
            off += nbytes;
        } else {
            ok = 0;
        }
        arena_temp_end(ct);
    }
    scratch_end(sc);
    if (!ok || raw.oom) {
        note_exp_buf_free(&raw);
        if (err && err_cap > 0 && !err[0]) cstr_copy_cstr(err, err_cap, "Failed to read BLOB from SQLite plugin");
        return 0;
    }
    *out_bytes = raw.data;
    *out_len = raw.len;
    return 1;
}

typedef struct {
    i64    target_rowid;
    i32    target_col;
    b32    found;
    u8    *out_bytes;
    isize  out_len;
} NsqlBtBlobFind;

static void nsqlb_bt_walk(const SqlBtDb *db, u32 page_no, i32 depth, SqlBtScanCtx *ctx, NsqlBtBlobFind *f) {
    if (f->found || depth >= SQLBT_MAX_DEPTH) return;
    const u8 *page = sqlbt_page_ptr(db, page_no);
    if (!page || !sqlbt_vis_mark(ctx->visited, page_no)) return;

    isize hdr_off = (page_no == 1u) ? SQLBT_FILE_HDR_LEN : 0;
    isize usable = (isize)db->usable_size;
    if (hdr_off + SQLBT_BTREE_LEAF_HDR > usable) return;
    u8 ptype = page[hdr_off];
    if (ptype != SQLBT_PTYPE_INT_TBL && ptype != SQLBT_PTYPE_LEAF_TBL) return;
    i32 cell_cnt = (i32)sqlbt_rd16(page + hdr_off + SQLBT_OFF_CELL_CNT);
    isize ptr_off = hdr_off + ((ptype == SQLBT_PTYPE_INT_TBL) ? SQLBT_BTREE_INT_HDR : SQLBT_BTREE_LEAF_HDR);
    if (ptr_off + (isize)cell_cnt * 2 > usable) return;

    if (ptype == SQLBT_PTYPE_INT_TBL) {
        for (i32 i = 0; i < cell_cnt && !f->found; ++i) {
            isize coff = sqlbt_cell_off(page, ptr_off, i, usable - SQLBT_U32_BYTES + 1);
            if (coff < 0) continue;
            u32 child = sqlbt_rd32(page + coff);
            u64 key_u = 0;
            isize kn = sqlbt_varint(page + coff + SQLBT_U32_BYTES, usable - (coff + SQLBT_U32_BYTES), &key_u);
            if (kn > 0 && f->target_rowid <= (i64)key_u) {
                nsqlb_bt_walk(db, child, depth + 1, ctx, f);
                return;
            }
        }
        nsqlb_bt_walk(db, sqlbt_rd32(page + hdr_off + SQLBT_OFF_RIGHT_CHILD), depth + 1, ctx, f);
        return;
    }

    isize x_lim = usable - SQLBT_LEAF_X_SUB, ovf_span = usable - SQLBT_OVF_NEXT_BYTES;
    isize m_lim = ((usable - SQLBT_LEAF_M_SUB1) * SQLBT_LEAF_M_MUL / SQLBT_LEAF_M_DIV) - SQLBT_LEAF_M_SUB2;
    if (x_lim <= 0 || m_lim <= 0 || ovf_span <= 0) return;
    for (i32 i = 0; i < cell_cnt && !f->found; ++i) {
        isize coff = sqlbt_cell_off(page, ptr_off, i, usable);
        if (coff < 0) continue;
        u64 plen_u = 0, rowid_u = 0;
        isize n1 = sqlbt_varint(page + coff, usable - coff, &plen_u);
        if (n1 <= 0 || plen_u == 0 || plen_u > (u64)SQLBT_MAX_PAYLOAD || plen_u > (u64)db->len) continue;
        isize n2 = sqlbt_varint(page + coff + n1, usable - (coff + n1), &rowid_u);
        if (n2 <= 0 || (i64)rowid_u != f->target_rowid) continue;
        isize plen = (isize)plen_u, local_off = coff + n1 + n2, local_len = plen;
        if (plen > x_lim) {
            isize k_lim = m_lim + ((plen - m_lim) % ovf_span);
            local_len = (k_lim <= x_lim) ? k_lim : m_lim;
        }
        if (local_len < 0 || local_off + local_len > usable) return;
        const u8 *pay = sqlbt_assemble_payload(db, page, local_off, local_len, plen, ctx);
        i32 ncols = 0;
        if (!pay || !sqlbt_parse_record_hdr(pay, plen, ctx, &ncols)) return;
        if (f->target_col < 0 || f->target_col >= ncols) return;
        isize vlen = ctx->vlens[f->target_col];
        if (vlen < 0 || vlen > NSQLB_MAX_BYTES) return;
        if (vlen > 0) {
            f->out_bytes = (u8 *)os_mem_alloc((usize)vlen);
            if (!f->out_bytes) return;
            mem_copy(f->out_bytes, pay + ctx->voffs[f->target_col], (usize)vlen);
        }
        f->out_len = vlen;
        f->found = 1;
        return;
    }
}

static b32 nsqlb_fetch_btree(const SqlBtDb *db, Str table, i64 rowid, i32 col_idx, u8 **out_bytes, isize *out_len) {
    *out_bytes = 0;
    *out_len = 0;
    if (!db || !db->objs) return 0;
    i32 oi = IDX_NONE;
    for (i32 i = 0; i < db->obj_count; ++i) {
        if (cstr_eq(db->objs[i].type, "table") && str_eq_nocase(str_from_cstr(db->objs[i].name), table)) {
            oi = i;
            break;
        }
    }
    if (oi < 0) return 0;
    SqlBtScanCtx *ctx = sqlbt_ctx_alloc(db);
    if (!ctx) return 0;
    NsqlBtBlobFind f = { rowid, col_idx, 0, 0, 0 };
    nsqlb_bt_walk(db, db->objs[oi].root_page, 0, ctx, &f);
    sqlbt_ctx_free(ctx);
    if (!f.found) {
        os_mem_free(f.out_bytes);
        return 0;
    }
    *out_bytes = f.out_bytes;
    *out_len = f.out_len;
    return 1;
}

/* ---- Public BLOB Open & Save Round-Trip APIs ---- */

b32 note_sqlite_open_blob_tab(NoteApp *app, const char *db_path, Str table, Str col, i64 rowid,
                              b32 has_rowid, Str pk_col, Str pk_val, const u8 *bytes, isize len, b32 is_readonly) {
    if (!app || table.len <= 0 || col.len <= 0 || len < 0 || len > NSQLB_MAX_BYTES) return 0;
    i32 ti = note_app_new_scratch_tab(app, 1);
    if (ti < 0 || ti >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[ti];
    NoteTabV3Ext *v3 = note_tab_v3_ensure(tab);
    if (!v3) return 0;

    tab->is_virtual_doc = 1;
    tab->is_scratch = 0;
    tab->scratch_has_file = 0;
    tab->scratch_dirty_since = 0.0;
    tab->path[0] = 0;
    if (has_rowid || pk_val.len <= 0) {
        cstr_fmt(tab->virtual_uri, PATH_CAP, "sqlite://%.*s.%.*s#%lld",
                 (i32)table.len, table.cdata, (i32)col.len, col.cdata, rowid);
        cstr_fmt(tab->display_title, NOTE_TITLE_CAP, "%.*s.%.*s[%lld]",
                 (i32)table.len, table.cdata, (i32)col.len, col.cdata, rowid);
    } else {
        cstr_fmt(tab->virtual_uri, PATH_CAP, "sqlite://%.*s.%.*s#%.*s",
                 (i32)table.len, table.cdata, (i32)col.len, col.cdata, (i32)pk_val.len, pk_val.cdata);
        cstr_fmt(tab->display_title, NOTE_TITLE_CAP, "%.*s.%.*s[%.*s]",
                 (i32)table.len, table.cdata, (i32)col.len, col.cdata, (i32)pk_val.len, pk_val.cdata);
    }

    mem_zero(&v3->blob_link, sizeof(v3->blob_link));
    v3->blob_link.active = 1;
    v3->blob_link.is_readonly = is_readonly ? 1 : 0;
    v3->blob_link.has_rowid = has_rowid ? 1 : 0;
    v3->blob_link.rowid = rowid;
    cstr_copy_cstr(v3->blob_link.db_path, PATH_CAP, db_path ? db_path : "");
    cstr_copy(v3->blob_link.table, NSQL_BLOB_NAME_CAP, table);
    cstr_copy(v3->blob_link.column, NSQL_BLOB_NAME_CAP, col);
    cstr_copy(v3->blob_link.pk_col, NSQL_BLOB_NAME_CAP, pk_col);
    cstr_copy(v3->blob_link.pk_val, NSQL_BLOB_PK_CAP, pk_val);

    const char *img_ext = 0, *img_mime = 0;
    if (nsqlb_sniff_image(bytes, len, &img_ext, &img_mime)) {
        char aname[NSQLB_ASSET_NAME_CAP];
        cstr_fmt(aname, (isize)sizeof(aname), "blob.%s", img_ext);
        (void)note_asset_store_add(&tab->assets, str_from_cstr(aname), str_from_cstr(img_mime), bytes, len);
        char md_buf[NSQLB_IMG_MD_CAP];
        isize md_len = has_rowid || pk_val.len <= 0
            ? cstr_fmt(md_buf, (isize)sizeof(md_buf), "# %.*s.%.*s (row %lld)\n\n![blob](asset://%s)\n",
                       (i32)table.len, table.cdata, (i32)col.len, col.cdata, rowid, aname)
            : cstr_fmt(md_buf, (isize)sizeof(md_buf), "# %.*s.%.*s (row %.*s)\n\n![blob](asset://%s)\n",
                       (i32)table.len, table.cdata, (i32)col.len, col.cdata, (i32)pk_val.len, pk_val.cdata, aname);
        doc_set_text_mem(&tab->doc, str_make(md_buf, md_len));
        tab->lang = SYN_LANG_MARKDOWN;
        tab->lang_manual = 1;
        tab->md_wysiwyg = 1;
        tab->hex_mode = 0;
        tab->word_mode = 0;
        tab->doc_mode = NOTE_MODE_MARKDOWN;
        tab->doc_mode_manual = 0;
        v3->blob_link.is_readonly = 1;
        doc_mark_clean(&tab->doc);
        tab->doc.dirty = 0;
        note_tab_sync_view_id(tab);
    } else if (nsqlb_is_valid_utf8_text(bytes, len)) {
        doc_set_text_mem(&tab->doc, (bytes && len > 0) ? str_make(bytes, len) : STR_EMPTY);
        tab->doc.is_binary = 0;
        Str sample = (bytes && len > 0) ? str_make(bytes, isize_min(len, SYN_MAX_DETECT_BYTES)) : STR_EMPTY;
        SynLang det = syn_detect_lang(sample);
        tab->lang = det;
        tab->lang_manual = (det != SYN_LANG_PLAIN) ? 1 : 0;
        tab->custom_lang_id = 0;
        tab->md_wysiwyg = 0;
        tab->word_mode = 0;
        tab->hex_mode = 0;
        tab->doc_mode_manual = 0;
        doc_mark_clean(&tab->doc);
        tab->doc.dirty = 0;
        note_tab_sync_view_id(tab);
        note_doc_mode_sync(tab);
    } else {
        doc_set_text_mem(&tab->doc, STR_EMPTY);
        if (bytes && len > 0) (void)doc_raw_insert(&tab->doc, 0, bytes, len);
        tab->doc.is_binary = 1;
        tab->hex_mode = 1;
        tab->md_wysiwyg = 0;
        tab->word_mode = 0;
        tab->view_id = VIEW_HEX;
        tab->doc_mode = NOTE_MODE_BINARY;
        tab->doc_mode_manual = 0;
        v3->blob_link.is_hex_bin = 1;
        doc_mark_clean(&tab->doc);
        tab->doc.dirty = 0;
    }

    tab->doc.cursor = tab->doc.sel_anchor = 0;
    tab->doc.has_sel = 0;
    tab->top_line = tab->hex_scroll_row = tab->hex_sel_off = 0;
    tab->max_scroll_valid = 0;
    note_app_sync_window_title(app);
    note_app_set_status_fmt(app, "Opened BLOB %.*s.%.*s (%lld bytes)%s",
                            (i32)table.len, table.cdata, (i32)col.len, col.cdata, (i64)len,
                            v3->blob_link.is_readonly ? " [Read-Only]" : "");
    return 1;
}

b32 note_sqlite_save_blob_tab(NoteApp *app, NoteTab *tab) {
    if (!app || !tab) return 0;
    const NoteTabV3Ext *v3 = note_tab_v3_get(tab);
    if (!v3 || !v3->blob_link.active) return 0;
    const NoteSqliteBlobLink *bl = &v3->blob_link;
    if (bl->is_readonly || !bl->db_path[0] || !bl->table[0] || !bl->column[0] ||
        (!bl->has_rowid && !bl->pk_col[0])) {
        note_app_set_status(app, "SQLite BLOB is read-only (DB read-only or no rowid/PK)");
        return 0;
    }
    i64 nbytes = tab->doc.total_bytes;
    if (nbytes < 0 || nbytes > NSQLB_MAX_BYTES) {
        note_app_set_status(app, "SQLite BLOB exceeds 16 MiB save limit");
        return 0;
    }

    u8 *raw = (nbytes > 0) ? (u8 *)os_mem_alloc((usize)nbytes) : 0;
    if (nbytes > 0 && (!raw || doc_read_bytes(&tab->doc, 0, raw, nbytes) != nbytes)) {
        os_mem_free(raw);
        note_app_set_status(app, "Failed to read BLOB buffer for save");
        return 0;
    }

    NoteExpBuf sql = {0};
    note_exp_buf_cstr(&sql, "UPDATE ");
    nsql_sql_quoted(&sql, str_from_cstr(bl->table), '"');
    note_exp_buf_cstr(&sql, " SET ");
    nsql_sql_quoted(&sql, str_from_cstr(bl->column), '"');
    note_exp_buf_cstr(&sql, " = X'");
    if (raw && nbytes > 0) nsqlb_append_hex(&sql, raw, (isize)nbytes);
    note_exp_buf_char(&sql, '\'');
    nsqlb_append_where(&sql, bl->has_rowid, bl->rowid, str_from_cstr(bl->pk_col), str_from_cstr(bl->pk_val));
    os_mem_free(raw);

    NoteExpBuf pay = {0};
    note_exp_buf_cstr(&pay, bl->db_path);
    note_exp_buf_char(&pay, '\n');
    if (!sql.oom) nsql_escape_line(&pay, str_make(sql.data, sql.len));
    note_exp_buf_free(&sql);

    ArenaTemp sc = scratch_begin(0, 0);
    Str reply = STR_EMPTY;
    char *err = arena_push(sc.arena, char, NSQL_ERR_CAP);
    b32 ok = !pay.oom && nsql_plugin_call(app, STR("commit"), str_make(pay.data, pay.len), sc.arena, &reply, err, NSQL_ERR_CAP);
    note_exp_buf_free(&pay);
    if (!ok) {
        note_app_set_status_fmt(app, "Failed to save SQLite BLOB: %s", err[0] ? err : "plugin error");
        scratch_end(sc);
        return 0;
    }

    doc_mark_clean(&tab->doc);
    tab->doc.dirty = 0;

    for (i32 i = 0; i < app->tab_count; ++i) {
        NoteTab *st = &app->tabs[i];
        if (st->view_id != VIEW_SQLITE || !st->sqlite_view) continue;
        NoteSqliteState *sv = (NoteSqliteState *)st->sqlite_view;
        if (cstr_eq(sv->db_path, bl->db_path)) {
            if (sv->is_custom_query) nsql_run_sql(app, sv);
            else {
                (void)nsql_load_schema(app, sv);
                (void)nsql_load_table(app, sv);
            }
        }
    }

    note_app_set_status_fmt(app, "Saved BLOB to %s.%s (%lld bytes)", bl->table, bl->column, nbytes);
    scratch_end(sc);
    return 1;
}

/* ---- Grid Trigger Helpers (Toolbar Button & Double-Click / Enter) ---- */

static b32 nsql_open_active_blob(NoteApp *app, NoteSqliteState *sv, i64 row, i32 col) {
    if (!app || !sv || row < 0 || row >= sv->res.row_count || col < 0 || col >= sv->res.col_count) return 0;
    b32 is_n = 0, is_d = 0;
    Str cell = nsql_effective_cell(sv, row, col, &is_n, &is_d);
    i64 est_len = 0;
    if (is_n || !nsql_parse_blob_marker(cell, &est_len)) return 0;
    if (sv->is_custom_query || !sql_obj_h_is_valid(sv->sel_obj) || (i32)sv->sel_obj.v - 1 >= sv->obj_count) {
        note_app_set_status(app, "Select a table in the Schema sidebar to inspect BLOB cells");
        return 0;
    }
    const SqlBtObject *obj = &sv->objs[sv->sel_obj.v - 1];
    Str table = str_from_cstr(obj->name);
    Str cname = sv->res.col_names[col];
    b32 has_rid = (sv->has_hidden_rowid && sv->res.rowids && row < sv->res.row_count) ? 1 : 0;
    i64 rowid = has_rid ? sv->res.rowids[row] : 0;
    Str pk_col = STR_EMPTY, pk_val = STR_EMPTY;
    for (i32 c = 0; c < sv->res.col_count; ++c) {
        if (sv->res.col_pk && sv->res.col_pk[c]) {
            b32 pn = 0, pd = 0;
            Str pv = nsql_effective_cell(sv, row, c, &pn, &pd);
            if (!pn) {
                pk_col = sv->res.col_names[c];
                pk_val = pv;
                break;
            }
        }
    }
    if (!has_rid && pk_col.len <= 0) {
        note_app_set_status(app, "Cannot inspect BLOB without rowid or primary key");
        return 0;
    }

    u8 *bytes = 0;
    isize blen = 0;
    b32 fetched = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *err = arena_push(sc.arena, char, NSQL_ERR_CAP);
    if (sv->live_plugin) {
        fetched = nsqlb_fetch_plugin(app, sv->db_path, table, cname, has_rid, rowid, pk_col, pk_val,
                                     est_len, &bytes, &blen, err, NSQL_ERR_CAP);
    } else if (sv->bt_open && has_rid) {
        fetched = nsqlb_fetch_btree(&sv->bt_db, table, rowid, col, &bytes, &blen);
    }
    if (!fetched) {
        note_app_set_status_fmt(app, "Open BLOB failed: %s", err[0] ? err : "could not read BLOB bytes");
        scratch_end(sc);
        return 0;
    }
    b32 is_ro = (!sv->live_plugin || sv->is_readonly || !cstr_eq(obj->type, "table")) ? 1 : 0;
    b32 ok = note_sqlite_open_blob_tab(app, sv->db_path, table, cname, rowid, has_rid, pk_col, pk_val, bytes, blen, is_ro);
    os_mem_free(bytes);
    scratch_end(sc);
    return ok;
}

static b32 nsql_blob_on_grid_click(NoteApp *app, NoteSqliteState *sv, i64 row, i32 col, b32 rc) {
    if (!app || !sv || rc) return 0;
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (!ev) return 0;
    if (!nsql_cell_is_blob(sv, row, col)) {
        ev->blob_click_row = IDX_NONE;
        ev->blob_click_col = IDX_NONE;
        return 0;
    }
    f64 now = os_now_sec();
    if (ev->blob_click_row == row && ev->blob_click_col == col && (now - ev->blob_click_t) <= NSQLB_DBL_CLICK_SEC) {
        ev->blob_click_row = IDX_NONE;
        ev->blob_click_col = IDX_NONE;
        return nsql_open_active_blob(app, sv, row, col);
    }
    ev->blob_click_row = row;
    ev->blob_click_col = col;
    ev->blob_click_t = now;
    return 0;
}
