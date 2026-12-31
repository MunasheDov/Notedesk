#pragma once

/*
 * app/note_md_img.h — Markdown Local Image Parsing, Bounded LRU Cache, Rendering & Embed (Pure C11).
 *
 * Included by app/note_md_wysiwyg.h.
 * Define NOTE_MD_IMG_IMPL in exactly one translation unit (app/note_views.c) for external symbols.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_jobs.h"

enum {
    MD_IMG_CACHE_SLOTS      = 16, MD_IMG_MAX_FILE_BYTES  = 16 * 1024 * 1024,
    MD_IMG_MAX_W            = 1280, MD_IMG_MAX_H         = 1080, MD_IMG_MAX_TOTAL_BYTES = 64 * 1024 * 1024,
    MD_IMG_DISP_MIN_H       = 140, MD_IMG_CARD_PAD       = 6, MD_IMG_CARD_PAD_MIN       = 4,
    MD_IMG_PLACEHOLDER_H    = 36, MD_IMG_PLACEHOLDER_MIN = 28, MD_IMG_CAP_FONT_SUB      = 2,
    MD_IMG_CAP_GAP          = 4, MD_IMG_CAP_GAP_MIN      = 2, MD_IMG_MIN_SYNTAX_LEN     = 5,
    MD_IMG_BYTES_PER_PX     = 4, MD_IMG_DRIVE_PREFIX_LEN = 3, MD_IMG_DEC_BASE           = 10,
    MD_IMG_KIB              = 1024, MD_IMG_MIB           = 1024 * 1024,
    MD_IMG_PCT_DEN          = 100, MD_IMG_SIZE_BUF_CAP   = 32, MD_IMG_EMBED_BUF_CAP     = PATH_CAP * 2,
};

static const f32 MD_IMG_DISP_MAX_H_DP = 500.0f;
static const f64 MD_IMG_STAT_TTL_SEC  = 2.0;

typedef struct {
    b32             used;
    b32             failed;
    b32             pending;
    b32             stat_ok;
    b32             is_asset;
    u64             req_id;
    u64             asset_tab_uid;
    u64             asset_hash;
    char            path[PATH_CAP];
    i64             mtime_sec;
    i64             file_bytes;
    f64             last_stat_sec;
    u64             last_use;
    usize           bytes;
    OS_DecodedImage img;
} MdImageEntry;

typedef struct {
    MdImageEntry slots[MD_IMG_CACHE_SLOTS];
    u64          clock;
    u64          next_req_id;
    usize        total_bytes;
} MdImageCache;

static inline b32 md_img_is_sep(u8 c) { return c == '/' || c == '\\'; }
static inline b32 md_img_is_http_url(Str s) {
    return str_starts_with_nocase(s, STR("http://")) ||
           str_starts_with_nocase(s, STR("https://"));
}
static inline b32 md_img_is_remote_url(Str s) {
    return md_img_is_http_url(s) || str_starts_with_nocase(s, STR("data:"));
}
static inline b32 md_img_is_asset_uri(Str s) {
    return str_starts_with_nocase(str_trim(s), STR("asset://"));
}
static inline isize md_img_last_sep(Str s) {
    for (isize i = s.len - 1; i >= 0; --i) {
        if (md_img_is_sep(s.data[i])) return i;
    }
    return IDX_NONE;
}
static inline Str md_img_basename(Str s) {
    isize sep = md_img_last_sep(s);
    return (sep != IDX_NONE && sep + 1 < s.len) ? str_slice(s, sep + 1, s.len) : s;
}
static inline b32 md_img_is_abs_path(Str s) {
    if (s.len <= 0) return 0;
    if (md_img_is_sep(s.data[0])) return 1;
    return s.len >= MD_IMG_DRIVE_PREFIX_LEN && ascii_is_alpha(s.data[0]) &&
           s.data[1] == ':' && md_img_is_sep(s.data[2]);
}
static inline isize md_find_close_bracket(Str s, isize from) {
    for (isize i = from; i < s.len; ++i) {
        if (s.data[i] == '\\' && i + 1 < s.len) i++;
        else if (s.data[i] == '[') return IDX_NONE;
        else if (s.data[i] == ']') return i;
    }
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
    isize rb = md_find_close_bracket(s, 2);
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
    if (s.len <= 0 || md_img_is_remote_url(s) || md_img_is_asset_uri(s)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *dec_buf = arena_push_raw(scratch.arena, char, PATH_CAP);
    isize dec_len = str_uri_decode_file_path(s, dec_buf, PATH_CAP);
    Str decoded = str_make(dec_buf, dec_len);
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

static b32 md_img_commit_decoded(MdImageCache *cache, MdImageEntry *slot, OS_DecodedImage *dec, i64 fsize) {
    if (!cache || !slot || !dec || !dec->pixels || dec->w <= 0 || dec->h <= 0) {
        if (dec && dec->pixels) os_decoded_image_free(dec);
        return 0;
    }
    usize frames = (dec->frame_count > 1) ? (usize)dec->frame_count : 1u;
    usize img_bytes = (usize)dec->w * (usize)dec->h * (usize)MD_IMG_BYTES_PER_PX * frames;
    if (img_bytes > (usize)MD_IMG_MAX_TOTAL_BYTES) {
        os_decoded_image_free(dec);
        return 0;
    }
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
    slot->img = *dec;
    mem_zero(dec, sizeof(*dec));
    slot->bytes = img_bytes;
    slot->failed = 0;
    slot->pending = 0;
    if (fsize > 0) slot->file_bytes = fsize;
    cache->total_bytes += img_bytes;
    return 1;
}

static const MdImageEntry *md_img_cache_get_asset(NoteApp *app, const NoteTab *tab, Str raw_path) {
    if (!app || !tab || !tab->assets) return 0;
    const NoteAsset *asset = note_asset_store_find(tab->assets, raw_path);
    if (!asset || !asset->bytes || asset->len <= 0) return 0;
    if (!app->md_img_cache) {
        app->md_img_cache = os_mem_calloc(1, sizeof(MdImageCache));
        if (!app->md_img_cache) return 0;
    }
    MdImageCache *cache = (MdImageCache *)app->md_img_cache;
    MdImageEntry *stale = 0;
    MdImageEntry *empty = 0;
    MdImageEntry *oldest = 0;
    MdImageEntry *oldest_idle = 0;
    for (i32 i = 0; i < MD_IMG_CACHE_SLOTS; ++i) {
        MdImageEntry *e = &cache->slots[i];
        if (!e->used) {
            if (!empty) empty = e;
            continue;
        }
        if (e->is_asset && e->asset_tab_uid == tab->tab_uid && cstr_eq(e->path, asset->name)) {
            if (e->asset_hash == asset->content_hash) {
                e->last_use = ++cache->clock;
                return e;
            }
            stale = e;
            break;
        }
        if (!oldest || e->last_use < oldest->last_use) oldest = e;
        if (!e->pending && (!oldest_idle || e->last_use < oldest_idle->last_use)) oldest_idle = e;
    }
    MdImageEntry *slot = stale ? stale : (empty ? empty : (oldest_idle ? oldest_idle : oldest));
    if (slot->used) md_img_slot_release(cache, slot);
    mem_zero(slot, sizeof(*slot));
    slot->used = 1;
    slot->failed = 1;
    slot->is_asset = 1;
    slot->asset_tab_uid = tab->tab_uid;
    slot->asset_hash = asset->content_hash;
    slot->file_bytes = (i64)asset->len;
    slot->last_use = ++cache->clock;
    cstr_copy_cstr(slot->path, PATH_CAP, asset->name);

    OS_DecodedImage dec;
    mem_zero(&dec, sizeof(dec));
    if (os_decode_image(asset->bytes, asset->len, MD_IMG_MAX_W, MD_IMG_MAX_H, &dec)) {
        (void)md_img_commit_decoded(cache, slot, &dec, (i64)asset->len);
    }
    return slot;
}

static const MdImageEntry *md_img_cache_get_entry(NoteApp *app, const NoteTab *tab, Str raw_path) {
    if (!app || raw_path.len <= 0) return 0;
    if (md_img_is_asset_uri(raw_path)) return md_img_cache_get_asset(app, tab, raw_path);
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
    f64 now_sec = app->last_time_sec;
    MdImageEntry *slot = 0;
    MdImageEntry *empty = 0;
    MdImageEntry *oldest = 0;
    MdImageEntry *oldest_idle = 0;
    for (i32 i = 0; i < MD_IMG_CACHE_SLOTS; ++i) {
        MdImageEntry *e = &cache->slots[i];
        if (!e->used) {
            if (!empty) empty = e;
            continue;
        }
        if (!e->is_asset && cstr_eq(e->path, resolved)) {
            slot = e;
            break;
        }
        if (!oldest || e->last_use < oldest->last_use) oldest = e;
        if (!e->pending && (!oldest_idle || e->last_use < oldest_idle->last_use)) oldest_idle = e;
    }
    if (slot) {
        b32 ttl_fresh = (now_sec > 0.0 && slot->last_stat_sec > 0.0 &&
                         now_sec >= slot->last_stat_sec &&
                         (now_sec - slot->last_stat_sec) < MD_IMG_STAT_TTL_SEC) ? 1 : 0;
        if (slot->pending || ttl_fresh) {
            slot->last_use = ++cache->clock;
            scratch_end(scratch);
            return slot;
        }
    }

    i64 stat_size = 0;
    i64 mtime = 0;
    b32 is_dir = 0;
    b32 stat_ok = os_fs_stat(resolved, &stat_size, &mtime, &is_dir) && !is_dir;
    if (!stat_ok) {
        mtime = 0;
        stat_size = 0;
    }
    if (slot) {
        slot->last_stat_sec = now_sec;
        slot->stat_ok = stat_ok;
        if (slot->mtime_sec == mtime &&
            (stat_ok ? (!slot->failed || slot->file_bytes == stat_size) : slot->failed)) {
            slot->last_use = ++cache->clock;
            scratch_end(scratch);
            return slot;
        }
        md_img_slot_release(cache, slot);
    } else if (empty) {
        slot = empty;
    } else {
        slot = oldest_idle ? oldest_idle : oldest;
        md_img_slot_release(cache, slot);
    }

    mem_zero(slot, sizeof(*slot));
    slot->used = 1;
    slot->failed = 1;
    slot->stat_ok = stat_ok;
    slot->mtime_sec = mtime;
    slot->file_bytes = stat_size;
    slot->last_stat_sec = now_sec;
    slot->last_use = ++cache->clock;
    cstr_copy_cstr(slot->path, PATH_CAP, resolved);

    if (stat_ok) {
        u64 req_id = ++cache->next_req_id;
        if (!app->skip_bg_in_render && note_jobs_decode_img_async(resolved, MD_IMG_MAX_W, MD_IMG_MAX_H, req_id)) {
            slot->pending = 1;
            slot->failed = 0;
            slot->req_id = req_id;
        } else {
            u8 *raw = 0;
            isize raw_len = 0;
            if (os_fs_read_file(resolved, MD_IMG_MAX_FILE_BYTES, &raw, &raw_len) && raw && raw_len > 0) {
                slot->file_bytes = (i64)raw_len;
                OS_DecodedImage dec;
                mem_zero(&dec, sizeof(dec));
                if (os_decode_image(raw, raw_len, MD_IMG_MAX_W, MD_IMG_MAX_H, &dec)) {
                    (void)md_img_commit_decoded(cache, slot, &dec, (i64)raw_len);
                }
            }
            if (raw) os_mem_free(raw);
        }
    }
    scratch_end(scratch);
    return slot;
}

static const OS_DecodedImage *md_img_cache_get(NoteApp *app, const NoteTab *tab, Str raw_path) {
    const MdImageEntry *slot = md_img_cache_get_entry(app, tab, raw_path);
    return (slot && !slot->failed && !slot->pending && slot->img.pixels && slot->img.w > 0 && slot->img.h > 0) ? &slot->img : 0;
}

static void md_image_layout_rects(i32 img_w, i32 img_h, Str alt, i32 vr_y, i32 vr_h, i32 card_x, i32 card_w,
                                  i32 cpx, f32 dpi, Rect *out_card_r, Rect *out_img_r, i32 *out_dw, i32 *out_dh) {
    i32 pad = ui_sc(dpi, (f32)MD_IMG_CARD_PAD, MD_IMG_CARD_PAD_MIN), dw = 0, dh = 0, frame_w = i32_max(1, card_w);
    if (img_w > 0 && img_h > 0) {
        md_image_display_size(img_w, img_h, i32_max(1, card_w - pad * 2), dpi, &dw, &dh);
        i32 cap_w = (alt.len > 0) ? (os_text_width(OS_FONT_REGULAR, cpx, alt) + pad * 2) : 0;
        frame_w = i32_max(1, i32_min(card_w, i32_max(dw + pad * 2, cap_w)));
    }
    i32 draw_x = card_x + i32_max(0, (card_w - frame_w) / 2);
    if (out_card_r) *out_card_r = rect_make(draw_x, vr_y + 1, frame_w, i32_max(1, vr_h - 2));
    if (out_img_r) *out_img_r = rect_make(draw_x + i32_max(pad, (frame_w - dw) / 2), vr_y + pad, dw, dh);
    if (out_dw) *out_dw = dw;
    if (out_dh) *out_dh = dh;
}

static void md_image_format_size(i64 bytes, char *buf, isize cap) {
    if (!buf || cap <= 0) return;
    if (bytes < 0) bytes = 0;
    if (bytes < (i64)MD_IMG_KIB) cstr_fmt(buf, cap, "%lld B", bytes);
    else if (bytes < (i64)MD_IMG_MIB) cstr_fmt(buf, cap, "%lld KB", (bytes + (i64)MD_IMG_KIB / 2) / (i64)MD_IMG_KIB);
    else {
        i64 tenths = (bytes * (i64)MD_IMG_DEC_BASE + (i64)MD_IMG_MIB / 2) / (i64)MD_IMG_MIB;
        cstr_fmt(buf, cap, "%lld.%lld MB", tenths / (i64)MD_IMG_DEC_BASE, tenths % (i64)MD_IMG_DEC_BASE);
    }
}

static Str md_image_format_tooltip(NoteApp *app, const NoteTab *tab, Str raw_path,
                                   i32 disp_w, i32 disp_h, char *buf, isize cap) {
    (void)disp_h;
    if (!buf || cap <= 0) return STR_EMPTY;
    StrBuf sb = sb_from_buf(buf, cap);
    Str trimmed = str_trim(raw_path);
    if (trimmed.len <= 0) return STR_EMPTY;
    if (md_img_is_http_url(trimmed)) {
        sb_fmt(&sb, "%.*s — Remote image · Ctrl+Click to open in browser", (i32)trimmed.len, trimmed.cdata);
        return str_make(sb.buf, sb.len);
    }
    Str name = md_img_basename(trimmed);
    const MdImageEntry *slot = md_img_cache_get_entry(app, tab, trimmed);
    if (slot && slot->pending) {
        sb_fmt(&sb, "%.*s — Loading image...", (i32)name.len, name.cdata);
        return str_make(sb.buf, sb.len);
    }
    if (slot && !slot->failed && slot->img.pixels && slot->img.w > 0 && slot->img.h > 0) {
        char sz[MD_IMG_SIZE_BUF_CAP];
        md_image_format_size(slot->file_bytes, sz, (isize)sizeof(sz));
        const char *tail = slot->is_asset ? " · Embedded asset" : " · Ctrl+Click to open";
        if (disp_w > 0 && disp_w < slot->img.w) {
            i32 pct = i32_max(1, (disp_w * MD_IMG_PCT_DEN + slot->img.w / 2) / slot->img.w);
            sb_fmt(&sb, "%.*s — %dx%d @ %d%% (%s)%s",
                   (i32)name.len, name.cdata, slot->img.w, slot->img.h, pct, sz, tail);
        } else {
            sb_fmt(&sb, "%.*s — %dx%d (%s)%s",
                   (i32)name.len, name.cdata, slot->img.w, slot->img.h, sz, tail);
        }
        return str_make(sb.buf, sb.len);
    }
    sb_fmt(&sb, "%s%.*s", md_img_is_asset_uri(trimmed) ? "Embedded image not found: " : "Image not found: ",
           (i32)trimmed.len, trimmed.cdata);
    return str_make(sb.buf, sb.len);
}

static i32 md_image_row_height(NoteApp *app, const NoteTab *tab, Str alt, Str raw_path,
                               i32 lh, i32 fpx, f32 dpi, i32 wrap_w) {
    i32 pad = ui_sc(dpi, (f32)MD_IMG_CARD_PAD, MD_IMG_CARD_PAD_MIN);
    const OS_DecodedImage *img = md_img_cache_get(app, tab, raw_path);
    if (img && img->pixels && img->w > 0 && img->h > 0) {
        i32 dw = 0, dh = 0, cap_h = 0;
        md_image_display_size(img->w, img->h, i32_max(1, wrap_w - pad * 2), dpi, &dw, &dh);
        if (alt.len > 0) {
            i32 cpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_IMG_CAP_FONT_SUB, 1));
            cap_h = os_font_metrics(OS_FONT_REGULAR, cpx).line_height +
                    ui_sc(dpi, (f32)MD_IMG_CAP_GAP, MD_IMG_CAP_GAP_MIN);
        }
        return dh + pad * 2 + cap_h;
    }
    return i32_max(lh + pad * 2, ui_sc(dpi, (f32)MD_IMG_PLACEHOLDER_H, MD_IMG_PLACEHOLDER_MIN));
}

static b32 md_image_handle_hover_and_click(NoteUi *ui, NoteTab *tab, const VisRowInfo *vr, Str lstr,
                                           i32 card_x, i32 card_w, i32 fpx, f32 dpi, b32 clicked) {
    if (!ui || !ui->app || !ui->f.inp || !tab || !vr) return 0;
    Str img_alt = STR_EMPTY, img_raw = STR_EMPTY;
    if (!md_parse_image_line(lstr, &img_alt, &img_raw)) return 0;

    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    i32 cpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_IMG_CAP_FONT_SUB, 1)), dw = 0, dh = 0;
    const MdImageEntry *slot = md_img_cache_get_entry(app, tab, img_raw);
    b32 ok_img = (slot && !slot->failed && !slot->pending && slot->img.pixels && slot->img.w > 0 && slot->img.h > 0);
    Rect card_r = {0};
    md_image_layout_rects(ok_img ? slot->img.w : 0, ok_img ? slot->img.h : 0, img_alt,
                          vr->y, vr->row_h, card_x, card_w, cpx, dpi, &card_r, 0, &dw, &dh);
    if (!ui_region_contains(card_r, inp->mouse_x, inp->mouse_y)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    if (!inp->btn_down[OS_MBTN_LEFT] && !inp->btn_down[OS_MBTN_RIGHT] && !inp->btn_down[OS_MBTN_MIDDLE]) {
        char *tip_buf = arena_push_raw(scratch.arena, char, NOTE_TIP_CAP);
        Str tip = md_image_format_tooltip(app, tab, img_raw, dw, dh, tip_buf, NOTE_TIP_CAP);
        if (tip.len > 0) {
            note_set_hover_tooltip(app, tip, inp->mouse_x, card_r.y, 0, ui->now_sec);
        }
    }

    Str trimmed = str_trim(img_raw);
    b32 is_http = md_img_is_http_url(trimmed);
    char *rpath = arena_push_raw(scratch.arena, char, PATH_CAP);
    b32 ok_path = (!is_http && slot && !slot->is_asset && slot->stat_ok && slot->path[0] != 0) ? 1 : 0;
    if (ok_path) cstr_copy_cstr(rpath, PATH_CAP, slot->path);

    if ((inp->mods & OS_MOD_CTRL) != 0u) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        Str opened_name = STR_EMPTY;
        if (clicked) {
            if (is_http && trimmed.len < URL_CAP) {
                char *ubuf = arena_push_raw(scratch.arena, char, URL_CAP);
                cstr_copy(ubuf, URL_CAP, trimmed);
                os_open_url(ubuf);
                opened_name = md_img_basename(trimmed);
            } else if (ok_path) {
                os_open_path(rpath);
                opened_name = md_img_basename(str_from_cstr(rpath));
            }
            if (opened_name.len > 0) {
                note_app_set_status_fmt(app, "Opened image externally: %.*s", (i32)opened_name.len, opened_name.cdata);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
        scratch_end(scratch);
        return opened_name.len > 0;
    }

    i32 dbl_d = ui_sc(dpi, (f32)NE_DBLCLK_DIST, NE_DBLCLK_DIST);
    b32 dbl = (tab->click_count > 0 && i32_abs(inp->mouse_x - tab->last_click_x) <= dbl_d &&
               i32_abs(inp->mouse_y - tab->last_click_y) <= dbl_d &&
               (ui->now_sec - tab->last_click_t) >= 0.0 && (ui->now_sec - tab->last_click_t) <= NE_DBLCLK_SEC);
    b32 taken = 0;
    if (ok_path && !dbl) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (clicked) {
            note_app_close_popover(app, 1);
            app->focus = FOCUS_EDITOR;
            tab->selecting_text = 0;
            tab->selecting_dragged = 0;
            tab->drag_text_state = DRAG_TEXT_IDLE;
            tab->drag_img_pending = 1;
            tab->drag_img_start_x = inp->mouse_x;
            tab->drag_img_start_y = inp->mouse_y;
            cstr_copy_cstr(tab->drag_img_path, PATH_CAP, rpath);
            tab->last_click_t = ui->now_sec;
            tab->last_click_x = inp->mouse_x;
            tab->last_click_y = inp->mouse_y;
            tab->click_count = 1;
            taken = 1;
        }
    }
    scratch_end(scratch);
    return taken;
}

static void md_draw_image_row(NoteUi *ui, const NoteTab *tab, const VisRowInfo *vr, Str lstr,
                              Rect text_r, i32 card_x, i32 card_w, i32 fpx, f32 dpi,
                              Color card_bg, b32 selected) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    Str alt = STR_EMPTY, raw_path = STR_EMPTY;
    (void)md_parse_image_line(lstr, &alt, &raw_path);
    i32 pad = ui_sc(dpi, (f32)MD_IMG_CARD_PAD, MD_IMG_CARD_PAD_MIN);
    i32 cpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_IMG_CAP_FONT_SUB, 1));
    const MdImageEntry *slot = md_img_cache_get_entry(ui->app, tab, raw_path);
    const OS_DecodedImage *img = (slot && !slot->failed && !slot->pending &&
                                  slot->img.pixels && slot->img.w > 0 && slot->img.h > 0) ? &slot->img : 0;
    b32 ok = (img != 0);
    b32 pending = (slot && slot->pending) ? 1 : 0;
    Rect card_r = {0}, img_r = {0};
    md_image_layout_rects(ok ? img->w : 0, ok ? img->h : 0, alt, vr->y, vr->row_h, card_x, card_w,
                          cpx, dpi, &card_r, &img_r, 0, 0);
    b32 ctrl_hot = (ui->f.allow_input && ui->f.inp && ui->f.inp->mouse_in_window &&
                    (!slot || !slot->is_asset) &&
                    (ui->f.inp->mods & OS_MOD_CTRL) != 0u &&
                    ui_region_contains(card_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y));
    draw_rect_fill(c, card_r, card_bg);
    b32 ovl_cur = 0;
    Color ovl_col = th->bar_border;
    b32 ovl_hit = ovl_draw_line_tint_rect(ui->app, c, th, vr->line_idx, card_r, dpi, &ovl_cur, &ovl_col);
    Color bd_col = (ctrl_hot || selected) ? th->accent_bg
                 : (ovl_hit ? (ovl_cur ? ovl_col : ovl_with_alpha(ovl_col, OVL_EDGE_ALPHA)) : th->bar_border);
    draw_rect_outline(c, card_r, bd_col, (selected || ovl_cur) ? 2 : 1);
    canvas_push_clip(c, rect_intersect(text_r, rect_pad(card_r, 1)));
    if (ok) {
        draw_image_scaled(c, img->pixels, img->w, img->h, img_r);
        if (alt.len > 0) {
            i32 cap_tw = os_text_width(OS_FONT_REGULAR, cpx, alt);
            i32 cap_x = card_r.x + i32_max(pad, (card_r.w - cap_tw) / 2);
            draw_text(c, OS_FONT_REGULAR, cpx, cap_x,
                      img_r.y + img_r.h + ui_sc(dpi, (f32)MD_IMG_CAP_GAP_MIN, 1), alt, th->muted_text);
        }
    } else if (pending) {
        Str shown = (alt.len > 0) ? alt : md_img_basename(str_trim(raw_path));
        Str msg = (shown.len > 0)
                      ? str_fmt(&ui->app->frame, "Loading image: %.*s...", (i32)shown.len, shown.cdata)
                      : STR("Loading image...");
        i32 lh_c = os_font_metrics(OS_FONT_REGULAR, cpx).line_height;
        draw_text(c, OS_FONT_REGULAR, cpx, card_r.x + pad, card_r.y + (card_r.h - lh_c) / 2, msg, th->muted_text);
    } else {
        Str shown = (raw_path.len > 0) ? raw_path : alt;
        const char *pfx = md_img_is_remote_url(raw_path)
                          ? "Remote image (local only): "
                          : (md_img_is_asset_uri(raw_path) ? "Embedded image not found: " : "Image not found: ");
        Str msg = str_fmt(&ui->app->frame, "%s%.*s", pfx, (i32)shown.len, shown.cdata ? shown.cdata : "");
        i32 lh_c = os_font_metrics(OS_FONT_REGULAR, cpx).line_height;
        draw_text(c, OS_FONT_REGULAR, cpx, card_r.x + pad, card_r.y + (card_r.h - lh_c) / 2, msg, th->muted_text);
    }
    if (selected) {
        draw_rect_fill(c, card_r, th->sel_bg);
    }
    canvas_pop_clip(c);
}

#ifdef NOTE_MD_IMG_IMPL

void note_md_img_poll_async(NoteApp *app) {
    if (!app) return;
    b32 any = 0;
    for (;;) {
        u64 req_id = 0;
        b32 ok = 0;
        OS_DecodedImage dec;
        mem_zero(&dec, sizeof(dec));
        i64 mtime = 0;
        i64 fsize = 0;
        if (!note_jobs_poll_img(&req_id, &ok, &dec, &mtime, &fsize)) break;
        MdImageCache *cache = (MdImageCache *)app->md_img_cache;
        MdImageEntry *slot = 0;
        if (cache) {
            for (i32 i = 0; i < MD_IMG_CACHE_SLOTS; ++i) {
                if (cache->slots[i].used && cache->slots[i].pending && cache->slots[i].req_id == req_id) {
                    slot = &cache->slots[i];
                    break;
                }
            }
        }
        if (!slot) {
            if (dec.pixels) os_decoded_image_free(&dec);
            continue;
        }
        slot->pending = 0;
        slot->req_id = 0;
        if (mtime != 0) slot->mtime_sec = mtime;
        if (fsize > 0) slot->file_bytes = fsize;
        slot->last_stat_sec = app->last_time_sec;
        if (!ok || !md_img_commit_decoded(cache, slot, &dec, fsize)) {
            if (dec.pixels) os_decoded_image_free(&dec);
            slot->failed = 1;
        }
        any = 1;
    }
    if (any) {
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }
}

void note_md_img_cache_free(NoteApp *app) {
    if (!app) return;
    note_link_meta_cache_free(app);
    if (!app->md_img_cache) return;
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
