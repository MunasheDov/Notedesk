#pragma once

/*
 * app/note_md_img.h — Markdown Local Image Parsing, Bounded LRU Cache, Rendering & Embed (Pure C11).
 *
 * Included by app/note_md_wysiwyg.h.
 * Define NOTE_MD_IMG_IMPL in exactly one translation unit (app/note_views.c) for external symbols.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

enum {
    MD_IMG_CACHE_SLOTS      = 16, MD_IMG_MAX_FILE_BYTES  = 16 * 1024 * 1024,
    MD_IMG_MAX_W            = 1280, MD_IMG_MAX_H         = 720, MD_IMG_MAX_TOTAL_BYTES = 32 * 1024 * 1024,
    MD_IMG_DISP_MIN_H       = 140, MD_IMG_CARD_PAD       = 6, MD_IMG_CARD_PAD_MIN      = 4,
    MD_IMG_PLACEHOLDER_H    = 36, MD_IMG_PLACEHOLDER_MIN = 28, MD_IMG_CAP_FONT_SUB     = 2,
    MD_IMG_CAP_GAP          = 4, MD_IMG_CAP_GAP_MIN      = 2, MD_IMG_MIN_SYNTAX_LEN    = 5,
    MD_IMG_BYTES_PER_PX     = 4, MD_IMG_FILE_SCHEME_LEN  = 7, MD_IMG_LOCALHOST_LEN     = 9,
    MD_IMG_WIN_URI_MIN_LEN  = 4, MD_IMG_DRIVE_PREFIX_LEN = 3, MD_IMG_URI_ESC_LEN       = 3,
    MD_IMG_HEX_SHIFT        = 4, MD_IMG_HEX_DEC_BASE     = 10, MD_IMG_EMBED_BUF_CAP    = PATH_CAP * 2,
};

static const f32 MD_IMG_DISP_MAX_H_DP = 260.0f;

typedef struct {
    b32             used;
    b32             failed;
    char            path[PATH_CAP];
    i64             mtime_sec;
    u64             last_use;
    usize           bytes;
    OS_DecodedImage img;
} MdImageEntry;

typedef struct {
    MdImageEntry slots[MD_IMG_CACHE_SLOTS];
    u64          clock;
    usize        total_bytes;
} MdImageCache;

static inline b32 md_img_is_sep(u8 c) { return c == '/' || c == '\\'; }
static inline b32 md_img_is_remote_url(Str s) {
    return str_starts_with_nocase(s, STR("http://")) ||
           str_starts_with_nocase(s, STR("https://")) ||
           str_starts_with_nocase(s, STR("data:"));
}
static inline isize md_img_last_sep(Str s) {
    for (isize i = s.len - 1; i >= 0; --i) {
        if (md_img_is_sep(s.data[i])) return i;
    }
    return IDX_NONE;
}
static inline b32 md_img_is_abs_path(Str s) {
    if (s.len <= 0) return 0;
    if (md_img_is_sep(s.data[0])) return 1;
    return s.len >= MD_IMG_DRIVE_PREFIX_LEN && ascii_is_alpha(s.data[0]) &&
           s.data[1] == ':' && md_img_is_sep(s.data[2]);
}
static inline i32 md_img_hex_val(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + MD_IMG_HEX_DEC_BASE;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + MD_IMG_HEX_DEC_BASE;
    return IDX_NONE;
}
static b32 md_img_valid_title_tail(Str tail) {
    while (tail.len > 0 && (tail.data[0] == ' ' || tail.data[0] == '\t')) {
        tail.data++;
        tail.len--;
    }
    if (tail.len == 0) return 1;
    return tail.len >= 2 && (tail.data[0] == '"' || tail.data[0] == '\'') &&
           tail.data[tail.len - 1] == tail.data[0];
}

static b32 md_parse_image_line(Str line, Str *out_alt, Str *out_path) {
    if (out_alt) *out_alt = STR_EMPTY;
    if (out_path) *out_path = STR_EMPTY;
    if (!line.data || line.len < MD_IMG_MIN_SYNTAX_LEN) return 0;
    Str s = str_trim(line);
    if (s.len < MD_IMG_MIN_SYNTAX_LEN || s.data[0] != '!' || s.data[1] != '[' || s.data[s.len - 1] != ')') {
        return 0;
    }
    isize rb = IDX_NONE;
    for (isize i = 2; i < s.len && rb == IDX_NONE; ++i) {
        if (s.data[i] == '\\' && i + 1 < s.len) i++;
        else if (s.data[i] == '[') return 0;
        else if (s.data[i] == ']') rb = i;
    }
    if (rb == IDX_NONE || rb + 2 >= s.len || s.data[rb + 1] != '(') return 0;
    Str inner = str_trim(str_slice(s, rb + 2, s.len - 1));
    if (inner.len <= 0) return 0;

    Str dest = STR_EMPTY;
    if (inner.data[0] == '<') {
        isize gt = IDX_NONE;
        for (isize i = 1; i < inner.len && gt == IDX_NONE; ++i) {
            if (inner.data[i] == '<') return 0;
            if (inner.data[i] == '>') gt = i;
        }
        if (gt == IDX_NONE || gt <= 1) return 0;
        if (!md_img_valid_title_tail(str_slice(inner, gt + 1, inner.len))) return 0;
        dest = str_slice(inner, 1, gt);
    } else {
        i32 depth = 0;
        isize p = 0;
        while (p < inner.len && inner.data[p] != ' ' && inner.data[p] != '\t') {
            if (inner.data[p] == '(') depth++;
            else if (inner.data[p] == ')') {
                if (depth <= 0) return 0;
                depth--;
            }
            p++;
        }
        if (depth != 0 || p <= 0) return 0;
        if (!md_img_valid_title_tail(str_slice(inner, p, inner.len))) return 0;
        dest = str_slice(inner, 0, p);
    }
    if (dest.len <= 0) return 0;
    if (out_alt) *out_alt = str_slice(s, 2, rb);
    if (out_path) *out_path = dest;
    return 1;
}

static b32 md_resolve_local_image_path(const NoteApp *app, const NoteTab *tab, Str raw_path,
                                       char *out, isize out_cap) {
    if (!out || out_cap <= 0) return 0;
    out[0] = 0;
    Str s = str_trim(raw_path);
    if (s.len <= 0 || md_img_is_remote_url(s)) return 0;

    if (str_starts_with_nocase(s, STR("file://"))) {
        s = str_slice(s, MD_IMG_FILE_SCHEME_LEN, s.len);
        if (str_starts_with_nocase(s, STR("localhost/"))) s = str_slice(s, MD_IMG_LOCALHOST_LEN, s.len);
        if (s.len >= MD_IMG_WIN_URI_MIN_LEN && s.data[0] == '/' && ascii_is_alpha(s.data[1]) &&
            s.data[2] == ':' && md_img_is_sep(s.data[MD_IMG_DRIVE_PREFIX_LEN])) {
            s = str_slice(s, 1, s.len);
        }
    }
    if (s.len <= 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *dec_buf = arena_push_raw(scratch.arena, char, PATH_CAP);
    StrBuf db = sb_from_buf(dec_buf, PATH_CAP);
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '%' && i + MD_IMG_URI_ESC_LEN <= s.len) {
            i32 hi = md_img_hex_val(s.data[i + 1]);
            i32 lo = md_img_hex_val(s.data[i + 2]);
            if (hi >= 0 && lo >= 0) {
                u8 ch = (u8)((hi << MD_IMG_HEX_SHIFT) | lo);
                if (ch != 0) {
                    sb_char(&db, (char)ch);
                    i += 2;
                    continue;
                }
            }
        }
        sb_char(&db, (char)s.data[i]);
    }
    Str decoded = str_make(db.buf, db.len);
    if (decoded.len <= 0) {
        scratch_end(scratch);
        return 0;
    }
    if (md_img_is_abs_path(decoded)) {
        cstr_copy(out, out_cap, decoded);
        scratch_end(scratch);
        return out[0] != 0;
    }

    Str base_dir = STR_EMPTY;
    if (tab && !tab->is_scratch && tab->path[0]) {
        Str tp = str_from_cstr(tab->path);
        isize sep = md_img_last_sep(tp);
        if (sep > 0) base_dir = str_slice(tp, 0, sep);
        else if (sep == 0) base_dir = str_slice(tp, 0, 1);
    } else if (app && app->last_open_dir[0]) {
        base_dir = str_from_cstr(app->last_open_dir);
    }
    if (str_starts_with(decoded, STR("./")) || str_starts_with(decoded, STR(".\\"))) {
        decoded = str_slice(decoded, 2, decoded.len);
    }
    StrBuf ob = sb_from_buf(out, out_cap);
    if (base_dir.len > 0) {
        sb_str(&ob, base_dir);
        if (!md_img_is_sep(base_dir.data[base_dir.len - 1])) sb_char(&ob, '/');
    }
    sb_str(&ob, decoded);
    scratch_end(scratch);
    return ob.len > 0;
}

static void md_image_display_size(i32 src_w, i32 src_h, i32 max_w, f32 dpi, i32 *out_w, i32 *out_h) {
    if (src_w <= 0 || src_h <= 0) {
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;
        return;
    }
    i32 lim_w = i32_max(1, max_w);
    i32 lim_h = i32_max(1, ui_sc(dpi, MD_IMG_DISP_MAX_H_DP, MD_IMG_DISP_MIN_H));
    i32 dw = src_w;
    i32 dh = src_h;
    if (dw > lim_w) {
        dh = i32_max(1, (i32)(((i64)dh * (i64)lim_w + (i64)(dw / 2)) / (i64)dw));
        dw = lim_w;
    }
    if (dh > lim_h) {
        dw = i32_max(1, (i32)(((i64)dw * (i64)lim_h + (i64)(dh / 2)) / (i64)dh));
        dh = lim_h;
    }
    if (out_w) *out_w = dw;
    if (out_h) *out_h = dh;
}

static void md_img_slot_release(MdImageCache *cache, MdImageEntry *slot) {
    if (!slot) return;
    if (slot->img.pixels) os_decoded_image_free(&slot->img);
    cache->total_bytes = (cache->total_bytes >= slot->bytes) ? (cache->total_bytes - slot->bytes) : 0;
    slot->bytes = 0;
}

static const OS_DecodedImage *md_img_cache_get(NoteApp *app, const NoteTab *tab, Str raw_path) {
    if (!app || raw_path.len <= 0) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *resolved = arena_push_raw(scratch.arena, char, PATH_CAP);
    if (!md_resolve_local_image_path(app, tab, raw_path, resolved, PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }
    if (!app->md_img_cache) {
        app->md_img_cache = os_mem_calloc(1, sizeof(MdImageCache));
        if (!app->md_img_cache) {
            scratch_end(scratch);
            return 0;
        }
    }
    MdImageCache *cache = (MdImageCache *)app->md_img_cache;
    i64 mtime = os_fs_mtime_sec(resolved);

    MdImageEntry *slot = 0;
    MdImageEntry *empty = 0;
    MdImageEntry *oldest = 0;
    for (i32 i = 0; i < MD_IMG_CACHE_SLOTS; ++i) {
        MdImageEntry *e = &cache->slots[i];
        if (!e->used) {
            if (!empty) empty = e;
            continue;
        }
        if (cstr_eq(e->path, resolved)) {
            slot = e;
            break;
        }
        if (!oldest || e->last_use < oldest->last_use) oldest = e;
    }
    if (slot && slot->mtime_sec == mtime) {
        slot->last_use = ++cache->clock;
        scratch_end(scratch);
        return (!slot->failed && slot->img.pixels && slot->img.w > 0 && slot->img.h > 0) ? &slot->img : 0;
    }
    if (slot) md_img_slot_release(cache, slot);
    else if (empty) slot = empty;
    else {
        slot = oldest;
        md_img_slot_release(cache, slot);
    }

    mem_zero(slot, sizeof(*slot));
    slot->used = 1;
    slot->failed = 1;
    slot->mtime_sec = mtime;
    slot->last_use = ++cache->clock;
    cstr_copy_cstr(slot->path, PATH_CAP, resolved);

    if (mtime != 0) {
        u8 *raw = 0;
        isize raw_len = 0;
        if (os_fs_read_file(resolved, MD_IMG_MAX_FILE_BYTES, &raw, &raw_len) && raw && raw_len > 0) {
            OS_DecodedImage dec;
            mem_zero(&dec, sizeof(dec));
            if (os_decode_image(raw, raw_len, MD_IMG_MAX_W, MD_IMG_MAX_H, &dec) && dec.pixels && dec.w > 0 && dec.h > 0) {
                usize frames = (dec.frame_count > 1) ? (usize)dec.frame_count : 1u;
                usize img_bytes = (usize)dec.w * (usize)dec.h * (usize)MD_IMG_BYTES_PER_PX * frames;
                if (img_bytes <= (usize)MD_IMG_MAX_TOTAL_BYTES) {
                    while (cache->total_bytes + img_bytes > (usize)MD_IMG_MAX_TOTAL_BYTES) {
                        MdImageEntry *ev = 0;
                        for (i32 i = 0; i < MD_IMG_CACHE_SLOTS; ++i) {
                            MdImageEntry *e = &cache->slots[i];
                            if (e != slot && e->used && e->bytes > 0 && (!ev || e->last_use < ev->last_use)) ev = e;
                        }
                        if (!ev) break;
                        md_img_slot_release(cache, ev);
                        mem_zero(ev, sizeof(*ev));
                    }
                    slot->img = dec;
                    slot->bytes = img_bytes;
                    slot->failed = 0;
                    cache->total_bytes += img_bytes;
                } else {
                    os_decoded_image_free(&dec);
                }
            }
        }
        if (raw) os_mem_free(raw);
    }
    scratch_end(scratch);
    return (!slot->failed && slot->img.pixels && slot->img.w > 0 && slot->img.h > 0) ? &slot->img : 0;
}

static i32 md_image_row_height(NoteApp *app, const NoteTab *tab, Str alt, Str raw_path,
                               i32 lh, i32 fpx, f32 dpi, i32 wrap_w) {
    i32 pad = ui_sc(dpi, (f32)MD_IMG_CARD_PAD, MD_IMG_CARD_PAD_MIN);
    const OS_DecodedImage *img = md_img_cache_get(app, tab, raw_path);
    if (img && img->pixels && img->w > 0 && img->h > 0) {
        i32 dw = 0;
        i32 dh = 0;
        md_image_display_size(img->w, img->h, i32_max(1, wrap_w - pad * 2), dpi, &dw, &dh);
        i32 cap_h = 0;
        if (alt.len > 0) {
            i32 cpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_IMG_CAP_FONT_SUB, 1));
            cap_h = os_font_metrics(OS_FONT_REGULAR, cpx).line_height +
                    ui_sc(dpi, (f32)MD_IMG_CAP_GAP, MD_IMG_CAP_GAP_MIN);
        }
        return dh + pad * 2 + cap_h;
    }
    return i32_max(lh + pad * 2, ui_sc(dpi, (f32)MD_IMG_PLACEHOLDER_H, MD_IMG_PLACEHOLDER_MIN));
}

static void md_draw_image_row(NoteUi *ui, const NoteTab *tab, const VisRowInfo *vr, Str lstr,
                              Rect text_r, i32 card_x, i32 card_w, i32 fpx, f32 dpi, Color card_bg) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    Str alt = STR_EMPTY;
    Str raw_path = STR_EMPTY;
    (void)md_parse_image_line(lstr, &alt, &raw_path);
    i32 pad = ui_sc(dpi, (f32)MD_IMG_CARD_PAD, MD_IMG_CARD_PAD_MIN);
    i32 cpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_IMG_CAP_FONT_SUB, 1));
    const OS_DecodedImage *img = md_img_cache_get(ui->app, tab, raw_path);
    b32 ok = (img && img->pixels && img->w > 0 && img->h > 0);
    i32 dw = 0;
    i32 dh = 0;
    i32 frame_w = card_w;
    if (ok) {
        md_image_display_size(img->w, img->h, i32_max(1, card_w - pad * 2), dpi, &dw, &dh);
        i32 cap_w = (alt.len > 0) ? (os_text_width(OS_FONT_REGULAR, cpx, alt) + pad * 2) : 0;
        frame_w = i32_min(card_w, i32_max(dw + pad * 2, cap_w));
    }
    Rect card_r = rect_make(card_x, vr->y + 1, i32_max(1, frame_w), i32_max(1, vr->row_h - 2));
    draw_rect_fill(c, card_r, card_bg);
    draw_rect_outline(c, card_r, th->bar_border, 1);
    canvas_push_clip(c, rect_intersect(text_r, rect_pad(card_r, 1)));
    if (ok) {
        Rect img_r = rect_make(card_x + pad, vr->y + pad, dw, dh);
        draw_image_scaled(c, img->pixels, img->w, img->h, img_r);
        if (alt.len > 0) {
            draw_text(c, OS_FONT_REGULAR, cpx, card_x + pad,
                      img_r.y + img_r.h + ui_sc(dpi, (f32)MD_IMG_CAP_GAP_MIN, 1), alt, th->muted_text);
        }
    } else {
        Str shown = (raw_path.len > 0) ? raw_path : alt;
        const char *pfx = md_img_is_remote_url(raw_path) ? "Remote image (local only): " : "Image not found: ";
        Str msg = str_fmt(&ui->app->frame, "%s%.*s", pfx, (i32)shown.len, shown.cdata ? shown.cdata : "");
        i32 lh_c = os_font_metrics(OS_FONT_REGULAR, cpx).line_height;
        draw_text(c, OS_FONT_REGULAR, cpx, card_r.x + pad, card_r.y + (card_r.h - lh_c) / 2, msg, th->muted_text);
    }
    canvas_pop_clip(c);
}

#ifdef NOTE_MD_IMG_IMPL

void note_md_img_cache_free(NoteApp *app) {
    if (!app || !app->md_img_cache) return;
    MdImageCache *cache = (MdImageCache *)app->md_img_cache;
    for (i32 i = 0; i < MD_IMG_CACHE_SLOTS; ++i) {
        if (cache->slots[i].used && cache->slots[i].img.pixels) os_decoded_image_free(&cache->slots[i].img);
    }
    os_mem_free(cache);
    app->md_img_cache = 0;
}

b32 note_path_is_image(const char *path) {
    if (!path || !path[0]) return 0;
    Str s = str_from_cstr(path);
    return str_ends_with_nocase(s, STR(".png")) || str_ends_with_nocase(s, STR(".jpg")) ||
           str_ends_with_nocase(s, STR(".jpeg")) || str_ends_with_nocase(s, STR(".bmp")) ||
           str_ends_with_nocase(s, STR(".gif")) || str_ends_with_nocase(s, STR(".webp"));
}

b32 note_app_embed_md_image(NoteApp *app, NoteTab *tab, const char *img_path, f64 now_sec) {
    if (!app || !tab || !img_path || !img_path[0] || tab->doc.is_binary) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    Str ip = str_from_cstr(img_path);
    isize sep = md_img_last_sep(ip);
    isize fname_start = (sep != IDX_NONE) ? (sep + 1) : 0;
    isize dot_pos = ip.len;
    for (isize i = ip.len - 1; i > fname_start && dot_pos == ip.len; --i) {
        if (ip.data[i] == '.') dot_pos = i;
    }
    Str raw_alt = str_slice(ip, fname_start, dot_pos);
    if (raw_alt.len <= 0) raw_alt = STR("image");

    Str disp_path = ip;
    if (!tab->is_scratch && tab->path[0]) {
        Str tp = str_from_cstr(tab->path);
        isize dir_len = md_img_last_sep(tp);
        if (dir_len > 0 && ip.len > dir_len + 1 && md_img_is_sep(ip.data[dir_len])) {
            b32 same_dir = 1;
            for (isize i = 0; i < dir_len && same_dir; ++i) {
                if (tp.data[i] != ip.data[i] && !(md_img_is_sep(tp.data[i]) && md_img_is_sep(ip.data[i]))) same_dir = 0;
            }
            if (same_dir) {
                isize rel_s = dir_len + 1;
                while (rel_s < ip.len && md_img_is_sep(ip.data[rel_s])) rel_s++;
                if (rel_s < ip.len) disp_path = str_slice(ip, rel_s, ip.len);
            }
        }
    }
    b32 need_angles = 0;
    for (isize i = 0; i < disp_path.len && !need_angles; ++i) {
        u8 ch = disp_path.data[i];
        if (ch == ' ' || ch == '\t' || ch == '(' || ch == ')') need_angles = 1;
    }

    i64 sel_lo = 0;
    i64 sel_hi = 0;
    i64 ins_pos = doc_sel_range(&tab->doc, &sel_lo, &sel_hi) ? sel_lo : tab->doc.cursor;
    u8 pb = (ins_pos > 0) ? doc_byte_at(&tab->doc, ins_pos - 1) : (u8)'\n';
    b32 need_lead_nl = (ins_pos > 0 && pb != '\n' && pb != '\r');
    Str eol = (tab->doc.eol == NOTE_EOL_CRLF) ? STR("\r\n")
            : ((tab->doc.eol == NOTE_EOL_CR) ? STR("\r") : STR("\n"));
    char *out_buf = arena_push_raw(scratch.arena, char, MD_IMG_EMBED_BUF_CAP);
    StrBuf sb = sb_from_buf(out_buf, MD_IMG_EMBED_BUF_CAP);
    if (need_lead_nl) sb_str(&sb, eol);
    sb_str(&sb, STR("!["));
    for (isize i = 0; i < raw_alt.len; ++i) {
        u8 ch = raw_alt.data[i];
        sb_char(&sb, (ch == '[' || ch == ']') ? '-' : (char)ch);
    }
    sb_str(&sb, STR("]("));
    if (need_angles) sb_char(&sb, '<');
    for (isize i = 0; i < disp_path.len; ++i) {
        u8 ch = disp_path.data[i];
        sb_char(&sb, (ch == '\\' && disp_path.data != ip.data) ? '/' : (char)ch);
    }
    if (need_angles) sb_char(&sb, '>');
    sb_char(&sb, ')');
    sb_str(&sb, eol);
    b32 ok = doc_insert_text(&tab->doc, str_make(sb.buf, sb.len), now_sec, 0);
    if (ok && tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    scratch_end(scratch);
    return ok;
}
#endif
