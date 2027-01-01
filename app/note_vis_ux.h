#pragma once

/*
 * app/note_vis_ux.h — Visual Preview UX Polish (Wave 4C).
 *
 * DOT pan/zoom/fit helpers, MTL interactive scrollbar & keyboard scroll,
 * preview focus ring, and freestanding PNG export (stored DEFLATE via base_png.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_png.h"

enum {
    NVP_UX_SB_WIDTH_DP    = 10,
    NVP_UX_SB_MIN_W       = 8,
    NVP_UX_SB_MIN_THUMB   = 20,
    NVP_UX_SB_PAD         = 2,
    NVP_UX_FOCUS_PX       = 2,
    NVP_UX_MTL_STEP_KEY   = 48,
    NVP_UX_MTL_PAGE_FRAC  = 4,
    NVP_UX_MTL_PAGE_KEEP  = 3,
    NVP_UX_PNG_PATH_CAP   = 512,
    NVP_UX_PNG_STATUS_CAP = 192,
};

/* ---- DOT Pan / Zoom Helpers ---- */

static inline f32 note_dot_clamp_zoom(f32 z) {
    if (z != z || z <= 0.0f) return 1.0f;
    return f32_clamp(SVG_ZOOM_MIN, z, SVG_ZOOM_MAX);
}

static inline void note_dot_fit(NoteVisPreview *vp) {
    if (!vp) return;
    vp->svg_zoom = 1.0f;
    vp->svg_pan_x = 0.0f;
    vp->svg_pan_y = 0.0f;
}

/* ---- MTL Keyboard Scroll & Interactive Scrollbar ---- */

static inline b32 nvp_ux_mtl_handle_keys(NoteVisPreview *vp, const OS_Input *inp, i32 view_h) {
    if (!vp || !inp || !vp->preview_focused) return 0;
    i32 max_scroll = i32_max(0, vp->mtl_content_h - view_h);
    if (max_scroll <= 0) return 0;
    i32 page = i32_max(NVP_UX_MTL_STEP_KEY, (view_h * NVP_UX_MTL_PAGE_KEEP) / NVP_UX_MTL_PAGE_FRAC);
    i32 next = vp->mtl_scroll_y;
    for (isize i = 0; i < inp->key_count; ++i) {
        if ((inp->keys[i].mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_DOWN) next += NVP_UX_MTL_STEP_KEY;
        else if (k == OS_KEY_UP) next -= NVP_UX_MTL_STEP_KEY;
        else if (k == OS_KEY_PAGE_DOWN) next += page;
        else if (k == OS_KEY_PAGE_UP) next -= page;
        else if (k == OS_KEY_HOME) next = 0;
        else if (k == OS_KEY_END) next = max_scroll;
    }
    next = i32_clamp(0, next, max_scroll);
    if (next == vp->mtl_scroll_y) return 0;
    vp->mtl_scroll_y = next;
    vp->cache_valid = 0;
    return 1;
}

static inline void nvp_ux_mtl_scrollbar(SwCanvas *c, NoteVisPreview *vp, const OS_Input *inp,
                                        const ThemePalette *th, Rect body_r, f32 scale,
                                        b32 allow_input, b32 *out_redraw) {
    if (!c || !vp || !inp || !th) return;
    i32 max_scroll = vp->mtl_content_h - body_r.h;
    if (max_scroll <= 0 || body_r.h <= NVP_UX_SB_MIN_THUMB) {
        vp->svg_dragging = 0;
        return;
    }

    i32 sb_w = ui_sc(scale, (f32)NVP_UX_SB_WIDTH_DP, NVP_UX_SB_MIN_W);
    Rect track = rect_make(body_r.x + body_r.w - sb_w, body_r.y, sb_w, body_r.h);
    i32 thumb_h = (i32)(((i64)body_r.h * (i64)body_r.h) / (i64)i32_max(1, vp->mtl_content_h));
    thumb_h = i32_clamp(NVP_UX_SB_MIN_THUMB, thumb_h, body_r.h);
    i32 avail = i32_max(1, body_r.h - thumb_h);
    i32 cur = i32_clamp(0, vp->mtl_scroll_y, max_scroll);
    i32 thumb_y = body_r.y + (i32)(((i64)cur * (i64)avail) / (i64)max_scroll);
    Rect thumb = rect_make(track.x + NVP_UX_SB_PAD, thumb_y, i32_max(2, sb_w - NVP_UX_SB_PAD * 2), thumb_h);

    if (allow_input) {
        if (inp->btn_pressed[OS_MBTN_LEFT] && ui_region_contains(track, inp->mouse_x, inp->mouse_y)) {
            if (ui_region_contains(thumb, inp->mouse_x, inp->mouse_y)) {
                vp->svg_dragging = 1;
                vp->svg_drag_y = inp->mouse_y;
                vp->svg_drag_x = cur;
            } else {
                i32 target_y = i32_clamp(0, inp->mouse_y - body_r.y - thumb_h / 2, avail);
                vp->mtl_scroll_y = (i32)(((i64)target_y * (i64)max_scroll) / (i64)avail);
                vp->svg_dragging = 1;
                vp->svg_drag_y = inp->mouse_y;
                vp->svg_drag_x = vp->mtl_scroll_y;
                vp->cache_valid = 0;
                if (out_redraw) *out_redraw = 1;
            }
        }
        if (vp->svg_dragging) {
            if (!inp->btn_down[OS_MBTN_LEFT]) {
                vp->svg_dragging = 0;
            } else {
                i32 dy = inp->mouse_y - vp->svg_drag_y;
                i32 next = vp->svg_drag_x + (i32)(((i64)dy * (i64)max_scroll) / (i64)avail);
                next = i32_clamp(0, next, max_scroll);
                if (next != vp->mtl_scroll_y) {
                    vp->mtl_scroll_y = next;
                    vp->cache_valid = 0;
                    if (out_redraw) *out_redraw = 1;
                }
            }
        }
    }

    draw_rect_fill(c, track, th->bar_bg);
    Color tcol = vp->svg_dragging ? th->accent_bg : th->muted_text;
    draw_rect_fill(c, thumb, tcol);
}

/* ---- Focus Border ---- */

static inline void nvp_ux_draw_focus_ring(SwCanvas *c, const ThemePalette *th,
                                          Rect body_r, b32 focused) {
    if (!c || !th || !focused || body_r.w <= NVP_UX_FOCUS_PX * 2 || body_r.h <= NVP_UX_FOCUS_PX * 2) return;
    Color col = th->accent_bg;
    draw_rect_outline(c, body_r, col, NVP_UX_FOCUS_PX);
}

/* ---- Freestanding PNG Export (Stored DEFLATE via base_png.h) ---- */

static inline Str note_vis_export_png_bytes(Arena *a, const u32 *fb, i32 stride, Rect r) {
    if (!a || !fb || stride <= 0 || r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0) return STR_EMPTY;
    if (r.x + r.w > stride) return STR_EMPTY;

    usize row_bytes = 1u + (usize)r.w * (usize)PNG_RGB_CHANNELS;
    usize raw_len = row_bytes * (usize)r.h;
    usize n_blocks = (raw_len + (usize)PNG_STORED_BLK_MAX - 1u) / (usize)PNG_STORED_BLK_MAX;
    if (n_blocks == 0u) n_blocks = 1u;
    usize zlib_len = (usize)PNG_ZLIB_HDR_BYTES + raw_len + n_blocks * (usize)PNG_STORED_BLK_HDR +
                     (usize)PNG_ZLIB_ADLER_LEN;
    usize total_cap = (usize)PNG_SIG_BYTES +
                      ((usize)PNG_CHUNK_OVERHEAD + (usize)PNG_IHDR_DATA_LEN) +
                      ((usize)PNG_CHUNK_OVERHEAD + zlib_len) +
                      (usize)PNG_CHUNK_OVERHEAD;

    u8 *out = arena_push_raw(a, u8, (isize)total_cap);
    if (!out) return STR_EMPTY;

    static const u8 kPngSig[PNG_SIG_BYTES] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    mem_copy(out, kPngSig, PNG_SIG_BYTES);
    usize off = PNG_SIG_BYTES;

    u8 ihdr[PNG_IHDR_DATA_LEN];
    mem_zero(ihdr, sizeof(ihdr));
    png_put_be32(ihdr, (u32)r.w);
    png_put_be32(ihdr + PNG_IHDR_H_OFF, (u32)r.h);
    ihdr[PNG_IHDR_DEPTH_OFF] = PNG_BIT_DEPTH_8;
    ihdr[PNG_IHDR_COLOR_OFF] = PNG_COLOR_TYPE_RGB;
    ihdr[PNG_IHDR_COMP_OFF] = 0;
    ihdr[PNG_IHDR_FILT_OFF] = 0;
    ihdr[PNG_IHDR_INTER_OFF] = 0;
    off += png_write_chunk(out + off, "IHDR", ihdr, sizeof(ihdr));

    ArenaTemp sc = scratch_begin(&a, 1);
    u8 *raw = arena_push_raw(sc.arena, u8, (isize)raw_len);
    u8 *zbuf = arena_push_raw(sc.arena, u8, (isize)zlib_len);
    if (!raw || !zbuf) {
        scratch_end(sc);
        return STR_EMPTY;
    }

    u32 a1 = 1u;
    u32 a2 = 0u;
    u8 *rp = raw;
    for (i32 y = 0; y < r.h; ++y) {
        *rp++ = 0u;
        png_adler_step(&a1, &a2, 0u);
        const u32 *src = fb + (usize)(r.y + y) * (usize)stride + (usize)r.x;
        for (i32 x = 0; x < r.w; ++x) {
            u32 px = src[x];
            u8 cr = (u8)((px >> PNG_SHIFT_16) & BYTE_MASK);
            u8 cg = (u8)((px >> PNG_SHIFT_8) & BYTE_MASK);
            u8 cb = (u8)(px & BYTE_MASK);
            *rp++ = cr;
            *rp++ = cg;
            *rp++ = cb;
            png_adler_step(&a1, &a2, cr);
            png_adler_step(&a1, &a2, cg);
            png_adler_step(&a1, &a2, cb);
        }
    }

    usize zoff = 0u;
    zbuf[zoff++] = (u8)PNG_ZLIB_CMF;
    zbuf[zoff++] = (u8)PNG_ZLIB_FLG;
    usize rem = raw_len;
    usize rpos = 0u;
    while (rem > 0u) {
        usize chunk = (rem > (usize)PNG_STORED_BLK_MAX) ? (usize)PNG_STORED_BLK_MAX : rem;
        u8 bfinal = (chunk == rem) ? 1u : 0u;
        u16 len16 = (u16)chunk;
        u16 nlen16 = (u16)(~len16);
        zbuf[zoff++] = bfinal;
        zbuf[zoff++] = (u8)(len16 & BYTE_MASK);
        zbuf[zoff++] = (u8)((len16 >> PNG_SHIFT_8) & BYTE_MASK);
        zbuf[zoff++] = (u8)(nlen16 & BYTE_MASK);
        zbuf[zoff++] = (u8)((nlen16 >> PNG_SHIFT_8) & BYTE_MASK);
        mem_copy(zbuf + zoff, raw + rpos, chunk);
        zoff += chunk;
        rpos += chunk;
        rem -= chunk;
    }
    u32 adler = (a2 << PNG_SHIFT_16) | a1;
    png_put_be32(zbuf + zoff, adler);
    zoff += PNG_ZLIB_ADLER_LEN;

    off += png_write_chunk(out + off, "IDAT", zbuf, zoff);
    off += png_write_chunk(out + off, "IEND", 0, 0u);
    scratch_end(sc);

    return str_make(out, (isize)off);
}

static inline void nvp_ux_build_png_path(const NoteTab *tab, char *out, isize cap) {
    if (!out || cap <= 0) return;
    if (!tab || tab->is_scratch || tab->is_diff || tab->is_virtual_doc || !tab->path[0]) {
        cstr_copy_cstr(out, cap, "preview.png");
        return;
    }
    Str p = str_from_cstr(tab->path);
    isize dot = -1;
    for (isize i = p.len - 1; i >= 0; --i) {
        u8 ch = p.data[i];
        if (ch == '/' || ch == '\\') break;
        if (ch == '.') {
            dot = i;
            break;
        }
    }
    Str stem = (dot > 0) ? str_slice(p, 0, dot) : p;
    StrBuf sb = sb_from_buf(out, cap);
    sb_str(&sb, stem);
    sb_cstr(&sb, "_preview.png");
}

static inline void nvp_ux_export_png(NoteUi *ui, NoteTab *tab, Rect body_r) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.c->pixels) return;
    SwCanvas *c = ui->f.c;
    Rect cr = rect_intersect(body_r, rect_make(0, 0, c->w, c->h));
    if (cr.w <= 0 || cr.h <= 0) return;

    char path[NVP_UX_PNG_PATH_CAP];
    nvp_ux_build_png_path(tab, path, NVP_UX_PNG_PATH_CAP);

    ArenaTemp sc = scratch_begin(0, 0);
    Str png = note_vis_export_png_bytes(sc.arena, c->pixels, c->w, cr);
    b32 ok = (png.len > 0) ? os_fs_write_file_atomic(path, png.data, png.len) : 0;
    scratch_end(sc);

    if (ok) {
        cstr_fmt(ui->app->status_msg, sizeof(ui->app->status_msg), "Exported preview PNG: %s", path);
    } else {
        cstr_copy_cstr(ui->app->status_msg, sizeof(ui->app->status_msg), "Failed to export preview PNG");
    }
    ui->app->immediate_redraw = 1;
    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
}

static inline void nvp_ux_draw_png_btn(NoteUi *ui, NoteTab *tab, NoteVisKind kind,
                                       Rect *rem, i32 f11, i32 bpad, i32 gap, Rect body_r) {
    if (kind != VIS_KIND_SVG && kind != VIS_KIND_DOT && kind != VIS_KIND_OBJ) return;
    Str png_lbl = STR("PNG");
    i32 png_w = os_text_width(OS_FONT_REGULAR, f11, png_lbl) + bpad;
    if (rem->w < png_w) return;
    Rect br = rect_cut_right(rem, png_w);
    (void)rect_cut_right(rem, gap);
    if (ui_button(&ui->f, br, png_lbl, f11, 1, 0, 0, 0).clicked) nvp_ux_export_png(ui, tab, body_r);
}
