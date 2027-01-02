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

f32 note_dot_clamp_zoom(f32 z) {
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

Str note_vis_export_png_bytes(Arena *a, const u32 *fb, i32 stride, Rect r) {
    if (!a || !fb || stride <= 0 || r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0) return STR_EMPTY;
    if (r.x + r.w > stride) return STR_EMPTY;
    usize cap = png_encode_stored_size(r.w, r.h, 0);
    if (cap == 0u) return STR_EMPTY;
    u8 *out = arena_push_raw(a, u8, (isize)cap);
    if (!out) return STR_EMPTY;
    usize len = 0u;
    if (!png_encode_stored_buf(out, cap, fb, stride, r.x, r.y, r.w, r.h, 0, &len)) return STR_EMPTY;
    return str_make(out, (isize)len);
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

/* ---- Viewstate Snapshot Persistence ---- */

static inline f32 nvp_clamp_f32(f32 v, f32 lo, f32 hi, f32 def) {
    return (v == v && f32_abs(v) <= N3D_F32_MAX) ? f32_clamp(lo, v, hi) : def;
}

b32 note_vis_preview_get_snap(const NoteTab *tab, NoteVisViewSnap *out) {
    if (!tab || !out || !tab->vis_preview) return 0;
    const NoteVisPreview *vp = (const NoteVisPreview *)tab->vis_preview;
    *out = (NoteVisViewSnap){
        .yaw = vp->cam.yaw, .pitch = vp->cam.pitch, .dist = vp->cam.dist,
        .pan_x = vp->cam.pan_x, .pan_y = vp->cam.pan_y,
        .target_x = vp->cam.target[0], .target_y = vp->cam.target[1], .target_z = vp->cam.target[2],
        .selected_obj = n3d_obj_h_to_idx0(vp->selected_obj),
        .shade_mode = (u8)vp->shade_mode, .prev_solid_mode = (u8)vp->prev_solid_mode,
        .cam_preset = (u8)vp->cam.cam_preset, .ctrl_preset = (u8)vp->cam.ctrl_preset,
        .show_grid = vp->show_grid ? 1 : 0, .spin_active = vp->cam.spin_active ? 1 : 0,
        .preview_focused = vp->preview_focused ? 1 : 0,
        .svg_zoom = vp->svg_zoom, .svg_pan_x = vp->svg_pan_x, .svg_pan_y = vp->svg_pan_y,
        .svg_bg_mode = (u8)vp->svg_bg_mode, .svg_custom_bg_rgb = vp->svg_custom_bg_rgb & (u32)N3D_WHITE_RGB,
        .mtl_scroll_y = i32_max(0, vp->mtl_scroll_y),
    };
    return 1;
}

void note_vis_preview_set_snap(NoteTab *tab, const NoteVisViewSnap *in) {
    NoteVisPreview *vp = (tab && in) ? nvp_ensure_state(tab) : 0;
    if (!vp) return;
    vp->cam.yaw = nvp_clamp_f32(in->yaw, -VIS_COORD_MAX, VIS_COORD_MAX, N3D_DEF_YAW);
    vp->cam.pitch = nvp_clamp_f32(in->pitch, -N3D_PITCH_LIMIT, N3D_PITCH_LIMIT, N3D_DEF_PITCH);
    vp->cam.dist = nvp_clamp_f32(in->dist, N3D_DIST_MIN, N3D_DIST_MAX, N3D_DEF_DIST);
    vp->cam.pan_x = nvp_clamp_f32(in->pan_x, -N3D_PAN_LIMIT, N3D_PAN_LIMIT, 0.0f);
    vp->cam.pan_y = nvp_clamp_f32(in->pan_y, -N3D_PAN_LIMIT, N3D_PAN_LIMIT, 0.0f);
    vp->cam.target[0] = nvp_clamp_f32(in->target_x, -N3D_PAN_LIMIT, N3D_PAN_LIMIT, 0.0f);
    vp->cam.target[1] = nvp_clamp_f32(in->target_y, -N3D_PAN_LIMIT, N3D_PAN_LIMIT, 0.0f);
    vp->cam.target[2] = nvp_clamp_f32(in->target_z, -N3D_PAN_LIMIT, N3D_PAN_LIMIT, 0.0f);
    vp->cam.cam_preset = (in->cam_preset < (u8)N3D_CAM_COUNT) ? (Note3dCamPreset)in->cam_preset : N3D_CAM_ISO;
    vp->cam.ctrl_preset = (in->ctrl_preset < (u8)N3D_CTRL_COUNT) ? (Note3dCtrlPreset)in->ctrl_preset : N3D_CTRL_STANDARD;
    vp->cam.spin_active = in->spin_active ? 1 : 0;
    vp->cam.focus_anim = 0;
    vp->selected_obj = n3d_obj_h_from_idx0(in->selected_obj);
    vp->shade_mode = (in->shade_mode < (u8)N3D_SHADE_COUNT) ? (Note3dShadingMode)in->shade_mode : N3D_SHADE_LIT;
    vp->prev_solid_mode = (in->prev_solid_mode < (u8)N3D_SHADE_COUNT && in->prev_solid_mode != (u8)N3D_SHADE_WIRE)
                              ? (Note3dShadingMode)in->prev_solid_mode : N3D_SHADE_LIT;
    vp->show_grid = in->show_grid ? 1 : 0;
    vp->preview_focused = in->preview_focused ? 1 : 0;
    vp->svg_zoom = nvp_clamp_f32(in->svg_zoom, SVG_ZOOM_MIN, SVG_ZOOM_MAX, 1.0f);
    vp->svg_pan_x = nvp_clamp_f32(in->svg_pan_x, -VIS_COORD_MAX, VIS_COORD_MAX, 0.0f);
    vp->svg_pan_y = nvp_clamp_f32(in->svg_pan_y, -VIS_COORD_MAX, VIS_COORD_MAX, 0.0f);
    vp->svg_bg_mode = (in->svg_bg_mode < (u8)NVP_SVG_BG_COUNT) ? (NoteSvgBgMode)in->svg_bg_mode : SVG_BG_AUTO;
    vp->svg_custom_bg_rgb = in->svg_custom_bg_rgb & (u32)N3D_WHITE_RGB;
    vp->mtl_scroll_y = i32_max(0, in->mtl_scroll_y);
    vp->state_restored = 1;
    vp->model_path_hash = hash64_str(str_from_cstr(tab->path));
    vp->cache_valid = 0;
    nvp_svg_sync_hex_box(vp);
}
