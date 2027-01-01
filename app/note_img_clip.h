#pragma once

/*
 * app/note_img_clip.h — Inline Image Clipboard (PNG + 32-bit DIB/BMP), External Open,
 * and Right-Click Card Hit-Test (Pure C11, zero libc/POSIX, Win64 stack-safe).
 *
 * Included by app/note_popovers.c (clipboard & open actions) and by
 * app/note_editor_view.h with NOTE_IMG_EDITOR_HIT defined (right-click hit-test).
 */

#ifdef NOTE_IMG_EDITOR_HIT

static b32 editor_try_rclick_md_image(NoteApp *app, NoteTab *tab, const VisRowInfo *rows,
                                      const Str *row_lines, i32 row_count, Rect text_r,
                                      i32 text_pad_x, i32 fpx, f32 dpi, i32 mx, i32 my) {
    if (!app || !tab || !rows || !row_lines || row_count <= 0) return 0;
    i32 hit_r = editor_row_from_y(rows, row_count, my);
    if (hit_r < 0 || hit_r >= row_count) return 0;
    const VisRowInfo *vr = &rows[hit_r];
    if (vr->md_kind != MD_ROW_IMAGE) return 0;
    if (my < vr->y || my >= vr->y + vr->row_h) return 0;

    Str alt = STR_EMPTY;
    Str raw = STR_EMPTY;
    if (!md_parse_image_line(row_lines[hit_r], &alt, &raw)) return 0;

    i32 card_w = 0;
    i32 card_x = md_fence_card_x(text_r, text_pad_x, &card_w);
    i32 cpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_IMG_CAP_FONT_SUB, 1));
    const MdImageEntry *slot = md_img_cache_get_entry(app, tab, raw);
    b32 ok_img = (slot && !slot->failed && !slot->pending &&
                  slot->img.pixels && slot->img.w > 0 && slot->img.h > 0) ? 1 : 0;
    Rect card_r = {0};
    md_image_layout_rects(ok_img ? slot->img.w : 0, ok_img ? slot->img.h : 0, alt,
                          vr->y, vr->row_h, card_x, card_w, cpx, dpi, &card_r, 0, 0, 0);
    if (!ui_region_contains(card_r, mx, my)) return 0;

    Str trimmed = str_trim(raw);
    if (trimmed.len <= 0) return 0;
    tab->drag_img_path[0] = 0;
    if (md_img_is_asset_uri(trimmed) || md_img_is_http_url(trimmed)) {
        cstr_copy(tab->drag_img_path, PATH_CAP, trimmed);
    } else if (!md_resolve_local_image_path(app, tab, trimmed, tab->drag_img_path, PATH_CAP)) {
        cstr_copy(tab->drag_img_path, PATH_CAP, trimmed);
    }
    return tab->drag_img_path[0] != 0;
}

#else

enum {
    NIMG_CLIP_MAX_FILE_BYTES = 32 * 1024 * 1024,
    NIMG_CLIP_MAX_DIM        = 8192,
    NIMG_CLIP_MAX_PIXELS     = 32 * 1024 * 1024,

    NIMG_BMP_FILE_HDR_SZ     = 14,
    NIMG_BMP_INFO_HDR_SZ     = 40,
    NIMG_BMP_HDR_SZ          = 54,
    NIMG_BMP_OFF_SIZE        = 2,
    NIMG_BMP_OFF_BITS        = 10,
    NIMG_BMP_OFF_ISIZE       = 14,
    NIMG_BMP_OFF_WIDTH       = 18,
    NIMG_BMP_OFF_HEIGHT      = 22,
    NIMG_BMP_OFF_PLANES      = 26,
    NIMG_BMP_OFF_BPP         = 28,
    NIMG_BMP_OFF_IMG_SZ      = 34,
    NIMG_BMP_PLANES          = 1,
    NIMG_BMP_BPP             = 32,
    NIMG_BMP_PX_BYTES        = 4,

    NIMG_SIG_PNG_LEN         = 8,
    NIMG_SIG_JPEG_LEN        = 3,
    NIMG_SIG_GIF_LEN         = 4,
    NIMG_SIG_BMP_LEN         = 2,
    NIMG_SIG_WEBP_LEN        = 12,
    NIMG_SIG_WEBP_OFF        = 8,
    NIMG_JPEG_B0             = 0xFFu,
    NIMG_JPEG_B1             = 0xD8u,
    NIMG_JPEG_B2             = 0xFFu,

    NIMG_DRIVE_PREFIX_LEN    = 3,
    NIMG_SHIFT_8             = 8,
    NIMG_SHIFT_16            = 16,
    NIMG_SHIFT_24            = 24,
    NIMG_BYTE_MASK           = 0xFFu,
    NIMG_PX_B_IDX            = 0,
    NIMG_PX_G_IDX            = 1,
    NIMG_PX_R_IDX            = 2,
    NIMG_PX_A_IDX            = 3,
};

static inline b32 nimg_is_sep(u8 c) {
    return (c == '/' || c == '\\') ? 1 : 0;
}

static inline b32 nimg_is_http(Str s) {
    return (str_starts_with_nocase(s, STR("http://")) ||
            str_starts_with_nocase(s, STR("https://"))) ? 1 : 0;
}

static inline b32 nimg_is_remote(Str s) {
    return (nimg_is_http(s) || str_starts_with_nocase(s, STR("data:"))) ? 1 : 0;
}

static inline b32 nimg_is_asset(Str s) {
    return str_starts_with_nocase(s, STR("asset://"));
}

static inline isize nimg_last_sep(Str s) {
    isize idx = IDX_NONE;
    for (isize i = 0; i < s.len; ++i) {
        if (nimg_is_sep(s.data[i])) idx = i;
    }
    return idx;
}

static inline Str nimg_basename(Str s) {
    isize sep = nimg_last_sep(s);
    if (sep != IDX_NONE && sep + 1 < s.len) return str_slice(s, sep + 1, s.len);
    return s;
}

static inline b32 nimg_is_abs(Str s) {
    if (s.len <= 0) return 0;
    if (nimg_is_sep(s.data[0])) return 1;
    if (s.len >= NIMG_DRIVE_PREFIX_LEN && ascii_is_alpha(s.data[0]) &&
        s.data[1] == ':' && nimg_is_sep(s.data[2])) {
        return 1;
    }
    return 0;
}

static Str nimg_tab_parent_dir(const NoteApp *app, const NoteTab *tab) {
    if (tab && !tab->is_scratch && tab->path[0]) {
        Str tp = str_from_cstr(tab->path);
        isize sep = nimg_last_sep(tp);
        if (sep > 0) return str_slice(tp, 0, sep);
        if (sep == 0) return str_slice(tp, 0, 1);
    }
    if (app && app->last_open_dir[0]) return str_from_cstr(app->last_open_dir);
    return STR_EMPTY;
}

static b32 nimg_resolve_local_path(const NoteApp *app, const NoteTab *tab, Str img_ref,
                                   char *out, isize out_cap) {
    if (!out || out_cap <= 0) return 0;
    out[0] = 0;
    Str trimmed = str_trim(img_ref);
    if (trimmed.len <= 0 || nimg_is_remote(trimmed) || nimg_is_asset(trimmed)) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *decoded_buf = arena_push_raw(sc.arena, char, PATH_CAP);
    isize decoded_len = str_uri_decode_file_path(trimmed, decoded_buf, PATH_CAP);
    Str rel = str_make(decoded_buf, decoded_len);
    b32 ok = 0;
    if (rel.len > 0) {
        if (nimg_is_abs(rel)) {
            cstr_copy(out, out_cap, rel);
            ok = (out[0] != 0) ? 1 : 0;
        } else {
            if (str_starts_with(rel, STR("./")) || str_starts_with(rel, STR(".\\"))) {
                rel = str_slice(rel, 2, rel.len);
            }
            Str base_dir = nimg_tab_parent_dir(app, tab);
            StrBuf sb = sb_from_buf(out, out_cap);
            if (base_dir.len > 0) {
                sb_str(&sb, base_dir);
                if (!nimg_is_sep(base_dir.data[base_dir.len - 1])) sb_char(&sb, '/');
            }
            sb_str(&sb, rel);
            ok = (sb.len > 0) ? 1 : 0;
        }
    }
    scratch_end(sc);
    return ok;
}

static OS_MediaMime nimg_detect_mime(const u8 *data, isize len) {
    if (!data || len <= 0) return OS_MIME_NONE;
    static const u8 kPngSig[NIMG_SIG_PNG_LEN] = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au,
    };
    if (len >= NIMG_SIG_PNG_LEN && mem_eq(data, kPngSig, NIMG_SIG_PNG_LEN)) return OS_MIME_PNG;
    if (len >= NIMG_SIG_JPEG_LEN && data[0] == NIMG_JPEG_B0 &&
        data[1] == NIMG_JPEG_B1 && data[2] == NIMG_JPEG_B2) {
        return OS_MIME_JPEG;
    }
    if (len >= NIMG_SIG_GIF_LEN && mem_eq(data, "GIF8", NIMG_SIG_GIF_LEN)) return OS_MIME_GIF;
    if (len >= NIMG_SIG_BMP_LEN && data[0] == 'B' && data[1] == 'M') return OS_MIME_BMP;
    return OS_MIME_NONE;
}

static const char *nimg_asset_ext(const u8 *data, isize len, Str mime) {
    OS_MediaMime detected = nimg_detect_mime(data, len);
    if (detected == OS_MIME_PNG) return ".png";
    if (detected == OS_MIME_JPEG) return ".jpg";
    if (detected == OS_MIME_GIF) return ".gif";
    if (detected == OS_MIME_BMP) return ".bmp";
    if (data && len >= NIMG_SIG_WEBP_LEN &&
        mem_eq(data, "RIFF", NIMG_SIG_GIF_LEN) &&
        mem_eq(data + NIMG_SIG_WEBP_OFF, "WEBP", NIMG_SIG_GIF_LEN)) {
        return ".webp";
    }
    if (str_contains_nocase(mime, STR("jpeg")) || str_contains_nocase(mime, STR("jpg"))) return ".jpg";
    if (str_contains_nocase(mime, STR("gif"))) return ".gif";
    if (str_contains_nocase(mime, STR("bmp"))) return ".bmp";
    if (str_contains_nocase(mime, STR("webp"))) return ".webp";
    return ".png";
}

static inline void nimg_put_u16_le(u8 *dst, u16 v) {
    dst[0] = (u8)(v & NIMG_BYTE_MASK);
    dst[1] = (u8)((v >> NIMG_SHIFT_8) & NIMG_BYTE_MASK);
}

static inline void nimg_put_u32_le(u8 *dst, u32 v) {
    dst[NIMG_PX_B_IDX] = (u8)(v & NIMG_BYTE_MASK);
    dst[NIMG_PX_G_IDX] = (u8)((v >> NIMG_SHIFT_8) & NIMG_BYTE_MASK);
    dst[NIMG_PX_R_IDX] = (u8)((v >> NIMG_SHIFT_16) & NIMG_BYTE_MASK);
    dst[NIMG_PX_A_IDX] = (u8)((v >> NIMG_SHIFT_24) & NIMG_BYTE_MASK);
}

static b32 nimg_encode_bmp32(const u32 *pixels, i32 w, i32 h, u8 **out_buf, isize *out_len) {
    if (out_buf) *out_buf = 0;
    if (out_len) *out_len = 0;
    if (!pixels || !out_buf || !out_len || w <= 0 || h <= 0) return 0;
    if (w > NIMG_CLIP_MAX_DIM || h > NIMG_CLIP_MAX_DIM) return 0;
    u64 px_count = (u64)w * (u64)h;
    if (px_count > (u64)NIMG_CLIP_MAX_PIXELS) return 0;

    u64 img_bytes = px_count * (u64)NIMG_BMP_PX_BYTES;
    u64 total_bytes = (u64)NIMG_BMP_HDR_SZ + img_bytes;
    u8 *buf = (u8 *)os_mem_alloc((usize)total_bytes);
    if (!buf) return 0;
    mem_zero(buf, NIMG_BMP_HDR_SZ);

    /* 14-byte BITMAPFILEHEADER */
    buf[0] = 'B';
    buf[1] = 'M';
    nimg_put_u32_le(buf + NIMG_BMP_OFF_SIZE, (u32)total_bytes);
    nimg_put_u32_le(buf + NIMG_BMP_OFF_BITS, (u32)NIMG_BMP_HDR_SZ);

    /* 40-byte BITMAPINFOHEADER (positive biHeight -> bottom-up BGRA DIB) */
    nimg_put_u32_le(buf + NIMG_BMP_OFF_ISIZE, (u32)NIMG_BMP_INFO_HDR_SZ);
    nimg_put_u32_le(buf + NIMG_BMP_OFF_WIDTH, (u32)w);
    nimg_put_u32_le(buf + NIMG_BMP_OFF_HEIGHT, (u32)h);
    nimg_put_u16_le(buf + NIMG_BMP_OFF_PLANES, (u16)NIMG_BMP_PLANES);
    nimg_put_u16_le(buf + NIMG_BMP_OFF_BPP, (u16)NIMG_BMP_BPP);
    nimg_put_u32_le(buf + NIMG_BMP_OFF_IMG_SZ, (u32)img_bytes);

    usize row_bytes = (usize)w * (usize)NIMG_BMP_PX_BYTES;
    for (i32 y = 0; y < h; ++y) {
        const u32 *src = pixels + (usize)(h - 1 - y) * (usize)w;
        u8 *dst = buf + NIMG_BMP_HDR_SZ + (usize)y * row_bytes;
        for (i32 x = 0; x < w; ++x) {
            u32 p = src[x];
            usize off = (usize)x * (usize)NIMG_BMP_PX_BYTES;
            dst[off + NIMG_PX_B_IDX] = (u8)(p & NIMG_BYTE_MASK);
            dst[off + NIMG_PX_G_IDX] = (u8)((p >> NIMG_SHIFT_8) & NIMG_BYTE_MASK);
            dst[off + NIMG_PX_R_IDX] = (u8)((p >> NIMG_SHIFT_16) & NIMG_BYTE_MASK);
            dst[off + NIMG_PX_A_IDX] = (u8)((p >> NIMG_SHIFT_24) & NIMG_BYTE_MASK);
        }
    }

    *out_buf = buf;
    *out_len = (isize)total_bytes;
    return 1;
}

static const NoteAsset *nimg_find_asset(NoteApp *app, const NoteTab *tab, Str ref) {
    const NoteAsset *asset = (tab && tab->assets)
                                 ? note_asset_store_find(tab->assets, ref) : 0;
    if (!asset || !asset->bytes || asset->len <= 0) {
        note_app_set_status(app, "Embedded image not found");
        return 0;
    }
    return asset;
}

static b32 nimg_load_raw_bytes(NoteApp *app, const NoteTab *tab, Str img_ref,
                               u8 **out_raw, isize *out_len) {
    *out_raw = 0;
    *out_len = 0;
    Str trimmed = str_trim(img_ref);
    if (trimmed.len <= 0) {
        note_app_set_status(app, "No image selected");
        return 0;
    }
    if (nimg_is_remote(trimmed)) {
        note_app_set_status(app, "Cannot copy remote image to clipboard");
        return 0;
    }
    if (nimg_is_asset(trimmed)) {
        const NoteAsset *asset = nimg_find_asset(app, tab, trimmed);
        if (!asset) return 0;
        if (asset->len > NIMG_CLIP_MAX_FILE_BYTES) {
            note_app_set_status(app, "Image is too large to copy");
            return 0;
        }
        u8 *copy = (u8 *)os_mem_alloc((usize)asset->len);
        if (!copy) {
            note_app_set_status(app, "Out of memory copying image");
            return 0;
        }
        mem_copy(copy, asset->bytes, (usize)asset->len);
        *out_raw = copy;
        *out_len = asset->len;
        return 1;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    char *resolved = arena_push_raw(sc.arena, char, PATH_CAP);
    b32 has_path = nimg_resolve_local_path(app, tab, trimmed, resolved, PATH_CAP);
    b32 ok = 0;
    if (has_path) {
        ok = os_fs_read_file(resolved, NIMG_CLIP_MAX_FILE_BYTES, out_raw, out_len);
        if (!ok || !*out_raw || *out_len <= 0) {
            os_mem_free(*out_raw);
            *out_raw = 0;
            *out_len = 0;
            ok = 0;
        }
    }
    scratch_end(sc);
    if (!ok) {
        note_app_set_status(app, "Could not read image file");
        return 0;
    }
    return 1;
}

static b32 note_copy_image_to_clipboard(NoteApp *app, NoteTab *tab, Str img_ref) {
    if (!app) return 0;
    u8 *raw = 0;
    isize raw_len = 0;
    if (!nimg_load_raw_bytes(app, tab, img_ref, &raw, &raw_len)) return 0;

    OS_MediaMime raw_mime = nimg_detect_mime(raw, raw_len);
    OS_DecodedImage dec;
    mem_zero(&dec, sizeof(dec));
    b32 dec_ok = os_decode_image(raw, raw_len, NIMG_CLIP_MAX_DIM, NIMG_CLIP_MAX_DIM, &dec) &&
                 dec.pixels && dec.w > 0 && dec.h > 0;

    u8 *png = 0;
    isize png_len = 0;
    u8 *bmp = 0;
    isize bmp_len = 0;
    u8 *orig = 0;
    isize orig_len = 0;
    OS_MediaMime orig_mime = OS_MIME_NONE;

    if (raw_mime == OS_MIME_PNG) {
        png = raw;
        png_len = raw_len;
        raw = 0;
        if (dec_ok) (void)nimg_encode_bmp32(dec.pixels, dec.w, dec.h, &bmp, &bmp_len);
    } else if (raw_mime == OS_MIME_BMP) {
        if (dec_ok) {
            (void)os_encode_png(dec.pixels, dec.w, dec.h, &png, &png_len);
            (void)nimg_encode_bmp32(dec.pixels, dec.w, dec.h, &bmp, &bmp_len);
        }
        if (!bmp) {
            bmp = raw;
            bmp_len = raw_len;
            raw = 0;
        }
    } else {
        if (dec_ok) {
            (void)os_encode_png(dec.pixels, dec.w, dec.h, &png, &png_len);
            (void)nimg_encode_bmp32(dec.pixels, dec.w, dec.h, &bmp, &bmp_len);
        }
        if (raw_mime == OS_MIME_JPEG || raw_mime == OS_MIME_GIF) {
            orig = raw;
            orig_len = raw_len;
            orig_mime = raw_mime;
            raw = 0;
        }
    }

    os_decoded_image_free(&dec);
    os_mem_free(raw);

    if (!png && !bmp && !orig) {
        note_app_set_status(app, "Could not decode image");
        return 0;
    }

    os_clipboard_set_media(png, png_len, bmp, bmp_len, orig, orig_len, orig_mime);
    note_app_set_status(app, "Copied image to clipboard");
    return 1;
}

static void note_open_inline_image(NoteApp *app, NoteTab *tab, Str img_ref) {
    if (!app) return;
    Str trimmed = str_trim(img_ref);
    if (trimmed.len <= 0) {
        note_app_set_status(app, "No image selected");
        return;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    if (nimg_is_http(trimmed)) {
        if (trimmed.len < URL_CAP) {
            char *ubuf = arena_push_raw(sc.arena, char, URL_CAP);
            cstr_copy(ubuf, URL_CAP, trimmed);
            os_open_url(ubuf);
            note_app_set_status(app, "Opened image URL");
        } else {
            note_app_set_status(app, "Image URL is too long");
        }
        scratch_end(sc);
        return;
    }

    if (nimg_is_asset(trimmed)) {
        const NoteAsset *asset = nimg_find_asset(app, tab, trimmed);
        if (!asset) {
            scratch_end(sc);
            return;
        }
        char *cdir = arena_push_raw(sc.arena, char, PATH_CAP);
        cdir[0] = 0;
        if (app->cache_dir[0]) cstr_copy_cstr(cdir, PATH_CAP, app->cache_dir);
        else os_get_app_dir(OS_DIR_CACHE, "notedesk", cdir, PATH_CAP);
        if (!cdir[0]) {
            note_app_set_status(app, "Could not locate cache directory");
            scratch_end(sc);
            return;
        }
        isize dlen = cstr_len(cdir);
        while (dlen > 1 && nimg_is_sep((u8)cdir[dlen - 1])) dlen--;
        char *vdir = arena_push_raw(sc.arena, char, PATH_CAP);
        cstr_fmt(vdir, PATH_CAP, "%.*s/img_view", (i32)dlen, cdir);
        os_fs_mkdir_p(vdir);

        u64 h = asset->content_hash ? asset->content_hash : hash64_bytes(asset->bytes, asset->len);
        const char *ext = nimg_asset_ext(asset->bytes, asset->len, str_from_cstr(asset->mime));
        char *out_path = arena_push_raw(sc.arena, char, PATH_CAP);
        cstr_fmt(out_path, PATH_CAP, "%s/img_%016llx%s", vdir, h, ext);
        if (!os_fs_write_file_atomic(out_path, asset->bytes, asset->len)) {
            note_app_set_status(app, "Could not write temporary image");
            scratch_end(sc);
            return;
        }
        os_open_path(out_path);
        Str name = nimg_basename(str_from_cstr(asset->name));
        if (name.len <= 0) name = nimg_basename(str_from_cstr(out_path));
        note_app_set_status_fmt(app, "Opened image externally: %.*s", (i32)name.len, name.cdata);
        scratch_end(sc);
        return;
    }

    char *resolved = arena_push_raw(sc.arena, char, PATH_CAP);
    b32 is_dir = 0;
    if (!nimg_resolve_local_path(app, tab, trimmed, resolved, PATH_CAP) ||
        !os_fs_stat(resolved, 0, 0, &is_dir) || is_dir) {
        note_app_set_status(app, "Image file not found");
        scratch_end(sc);
        return;
    }
    os_open_path(resolved);
    Str name = nimg_basename(str_from_cstr(resolved));
    note_app_set_status_fmt(app, "Opened image externally: %.*s", (i32)name.len, name.cdata);
    scratch_end(sc);
}

#endif
