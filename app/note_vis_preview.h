#pragma once

/*
 * app/note_vis_preview.h — Unified Bounded Visual Preview Pane Coordinator (Pure C11).
 *
 * Manages per-tab heap-allocated NoteVisPreview cache and renders side-by-side or full-pane
 * previews for .svg (vector rasterizer), .dot/.gv (Sugiyama graph layout), .mtl (Blinn-Phong
 * material sphere grid), and 3D models (.obj, .glb, .gltf, .stl, .ply) via the multithreaded
 * binned software rasterizer with View Mode dropdown + live hover preview, Orbit Control
 * Binding Presets (Standard/Blender/Maya/CAD), Gentle Spin, Camera Presets, and Ground Grid.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

#include "app/note_ui.h"
#include "app/note_svg_preview.h"
#include "app/note_dot_preview.h"
#include "app/note_obj_preview.h"

enum {
    NVP_MAX_DIM_2D      = 1024,
    NVP_HDR_MIN_H       = 24,
    NVP_HDR2_MIN_H      = 22,
    NVP_HDR_PAD_MIN     = 6,
    NVP_HDR_GAP_MIN     = 4,
    NVP_BTN_PAD_MIN     = 10,
    NVP_HDR_V_PAD       = 4,
    NVP_MIN_BODY_H      = 24,
    NVP_BADGE_CAP       = 112,
    NVP_LBL_CAP         = 48,
    NVP_NUM_CAP         = 32,
    NVP_SAMPLE_CAP      = 512,
    NVP_MTL_SCROLL_STEP = 36,
    NVP_COMMAS_GROUP    = 3,
    NVP_DARK_LUMA_CUT   = 128,
    NVP_MENU_NONE       = 0,
    NVP_MENU_SHADE      = 1,
    NVP_MENU_CTRL       = 2,
    NVP_MENU_CAM        = 3,
    NVP_MENU_PAD_MIN    = 4,
    NVP_MENU_ROW_MIN_H  = 22,
    NVP_MENU_MIN_W      = 128,
    NVP_MENU_SHAD_LAY   = 3,
    NVP_MENU_SHAD_A     = 52,
    NVP_PILL_MIN_W      = 160,
    NVP_PILL_MIN_H      = 84,
    NVP_PILL_PAD_X      = 8,
    NVP_PILL_PAD_Y      = 5,
    NVP_PILL_MARGIN     = 10,
    NVP_PILL_DARK_A     = 196,
    NVP_PILL_LIGHT_A    = 216,
    NVP_PILL_BG_DARK    = 0x161922u,
    NVP_PILL_BG_LIGHT   = 0xF7F9FCu,
    NVP_PILL_BDR_DARK   = 0x353C4Du,
    NVP_PILL_BDR_LIGHT  = 0xC8D0DCu,
};

static const f32 NVP_HDR_H_DP     = 28.0f;
static const f32 NVP_HDR2_H_DP    = 25.0f;
static const f32 NVP_HDR_PAD_DP   = 8.0f;
static const f32 NVP_HDR_GAP_DP   = 5.0f;
static const f32 NVP_BTN_PAD_DP   = 12.0f;
static const f32 NVP_MENU_PAD_DP  = 4.0f;
static const f32 NVP_MENU_ROW_DP  = 24.0f;
static const f32 NVP_MENU_W_DP    = 148.0f;
static const f32 NVP_EMPTY_MSG_Y  = 0.45f;

typedef u8 NoteVisKind;
enum {
    VIS_KIND_NONE = 0,
    VIS_KIND_SVG  = 1,
    VIS_KIND_DOT  = 2,
    VIS_KIND_OBJ  = 3,
    VIS_KIND_MTL  = 4,
};

typedef struct {
    NoteVisKind       kind;
    u32              *pixels;
    i32               pix_w;
    i32               pix_h;
    usize             pix_cap;
    f32              *zbuf;
    usize             zbuf_cap;

    Note3dMesh       *mesh_3d;
    NoteMtlLib       *mtl_lib;
    b32               model_valid;
    NoteVisKind       model_kind;
    u64               model_edit_gen;
    i64               model_doc_bytes;
    u64               model_path_hash;
    b32               using_3d_pool;

    b32               cache_valid;
    NoteVisKind       cache_kind;
    u64               cache_edit_gen;
    i64               cache_doc_bytes;
    i32               cache_w;
    i32               cache_h;
    f32               cache_yaw;
    f32               cache_pitch;
    f32               cache_dist;
    f32               cache_pan_x;
    f32               cache_pan_y;
    Note3dShadingMode cache_shade;
    b32               cache_grid;
    i32               cache_scroll_y;
    u32               cache_theme_px;

    Note3dCamState    cam;
    Note3dShadingMode shade_mode;
    Note3dShadingMode prev_solid_mode;
    Note3dShadingMode hover_shade_mode;
    b32               has_hover_shade;
    Note3dCamPreset   hover_cam_preset;
    b32               has_hover_cam;
    b32               show_grid;
    u8                open_menu;
    Rect              view_btn_r;
    Rect              ctrl_btn_r;
    Rect              cam_btn_r;

    i32               mtl_scroll_y;
    i32               mtl_content_h;

    char              badge[NVP_BADGE_CAP];
    b32               was_capped;
} NoteVisPreview;

void note_tab_free_vis_preview(NoteTab *tab) {
    if (!tab || !tab->vis_preview) return;
    NoteVisPreview *vp = (NoteVisPreview *)tab->vis_preview;
    tab->vis_preview = 0;
    if (vp->using_3d_pool) note_3d_pool_release();
    os_mem_free(vp->pixels);
    os_mem_free(vp->zbuf);
    note_3d_mesh_free(vp->mesh_3d);
    os_mem_free(vp->mtl_lib);
    os_mem_free(vp);
}

static NoteVisPreview *nvp_ensure_state(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->vis_preview) {
        NoteVisPreview *vp = (NoteVisPreview *)os_mem_calloc(1, sizeof(NoteVisPreview));
        if (!vp) return 0;
        note_3d_cam_init(&vp->cam);
        vp->shade_mode = N3D_SHADE_LIT;
        vp->prev_solid_mode = N3D_SHADE_LIT;
        vp->show_grid = 1;
        tab->vis_preview = vp;
    }
    return (NoteVisPreview *)tab->vis_preview;
}

static NoteVisKind nvp_detect_kind(const NoteTab *tab) {
    if (!tab) return VIS_KIND_NONE;
    if (tab->path[0]) {
        Str p = str_from_cstr(tab->path);
        if (str_ends_with_nocase(p, STR(".svg"))) return VIS_KIND_SVG;
        if (str_ends_with_nocase(p, STR(".dot")) || str_ends_with_nocase(p, STR(".gv"))) return VIS_KIND_DOT;
        if (str_ends_with_nocase(p, STR(".mtl"))) return VIS_KIND_MTL;
        if (str_ends_with_nocase(p, STR(".obj")) ||
            str_ends_with_nocase(p, STR(".glb")) ||
            str_ends_with_nocase(p, STR(".gltf")) ||
            str_ends_with_nocase(p, STR(".stl")) ||
            str_ends_with_nocase(p, STR(".ply"))) {
            return VIS_KIND_OBJ;
        }
    }
    if (tab->lang == SYN_LANG_DOT) return VIS_KIND_DOT;
    if (tab->lang == SYN_LANG_OBJ) {
        u8 smp[NVP_SAMPLE_CAP];
        i64 n = doc_read_bytes(&tab->doc, 0, smp, NVP_SAMPLE_CAP);
        Str s = str_make(smp, (isize)n);
        if (str_contains_nocase(s, STR("newmtl ")) && str_find(s, STR("\nf ")) < 0 && str_find(s, STR("\nv ")) < 0) {
            return VIS_KIND_MTL;
        }
        return VIS_KIND_OBJ;
    }
    if (tab->lang == SYN_LANG_XML) {
        u8 smp[NVP_SAMPLE_CAP];
        i64 n = doc_read_bytes(&tab->doc, 0, smp, NVP_SAMPLE_CAP);
        if (str_contains_nocase(str_make(smp, (isize)n), STR("<svg"))) return VIS_KIND_SVG;
    }
    return VIS_KIND_NONE;
}

static Str nvp_title_for_kind(const NoteVisPreview *vp, NoteVisKind kind, char *buf, isize cap) {
    if (kind == VIS_KIND_SVG) return STR("SVG Preview");
    if (kind == VIS_KIND_DOT) return STR("Graph Preview");
    if (kind == VIS_KIND_MTL) return STR("Material Preview");
    if (kind == VIS_KIND_OBJ) {
        if (vp && vp->mesh_3d && vp->mesh_3d->fmt_label[0] && buf && cap > 0) {
            cstr_fmt(buf, cap, "3D \xC2\xB7 %s", vp->mesh_3d->fmt_label);
            return str_from_cstr(buf);
        }
        return STR("3D Preview");
    }
    return STR("Visual Preview");
}

static void nvp_fmt_commas(i64 val, char *out, isize cap) {
    char raw[NVP_NUM_CAP];
    cstr_fmt(raw, NVP_NUM_CAP, "%lld", val);
    isize rlen = cstr_len(raw);
    StrBuf sb = sb_from_buf(out, cap);
    isize start = (raw[0] == '-') ? 1 : 0;
    if (start) sb_char(&sb, '-');
    isize digs = rlen - start;
    for (isize i = 0; i < digs; ++i) {
        if (i > 0 && ((digs - i) % NVP_COMMAS_GROUP) == 0) sb_char(&sb, ',');
        sb_char(&sb, raw[start + i]);
    }
}

static b32 nvp_ensure_buffers(NoteVisPreview *vp, i32 w, i32 h, b32 need_zbuf) {
    if (!vp || w <= 0 || h <= 0) return 0;
    usize need_px = (usize)w * (usize)h;
    if (need_px > vp->pix_cap) {
        u32 *np = (u32 *)os_mem_realloc(vp->pixels, need_px * sizeof(u32));
        if (!np) return 0;
        vp->pixels = np;
        vp->pix_cap = need_px;
    }
    vp->pix_w = w;
    vp->pix_h = h;
    if (need_zbuf && need_px > vp->zbuf_cap) {
        f32 *nz = (f32 *)os_mem_realloc(vp->zbuf, need_px * sizeof(f32));
        if (!nz) return 0;
        vp->zbuf = nz;
        vp->zbuf_cap = need_px;
    }
    return 1;
}

static u8 *nvp_read_doc_capped(const NoteDoc *doc, i64 max_bytes, isize *out_len, b32 *out_capped) {
    *out_len = 0;
    if (out_capped) *out_capped = 0;
    if (!doc || doc->total_bytes <= 0) return 0;
    i64 rn = doc->total_bytes;
    if (rn > max_bytes) {
        rn = max_bytes;
        if (out_capped) *out_capped = 1;
    }
    u8 *buf = (u8 *)os_mem_alloc((usize)rn);
    if (!buf) return 0;
    i64 got = doc_read_bytes(doc, 0, buf, rn);
    *out_len = (isize)got;
    return buf;
}

static void nvp_sync_model(NoteVisPreview *vp, const NoteTab *tab, NoteVisKind kind) {
    u64 phash = hash64_str(str_from_cstr(tab->path));
    if (vp->model_valid && vp->model_kind == kind && vp->model_edit_gen == tab->doc.edit_gen &&
        vp->model_doc_bytes == tab->doc.total_bytes && vp->model_path_hash == phash) {
        return;
    }
    note_3d_mesh_free(vp->mesh_3d);
    vp->mesh_3d = 0;
    os_mem_free(vp->mtl_lib);
    vp->mtl_lib = 0;

    if (kind == VIS_KIND_OBJ) {
        if (!vp->using_3d_pool) {
            note_3d_pool_acquire();
            vp->using_3d_pool = 1;
        }
        isize len = 0;
        b32 capped = 0;
        u8 *buf = nvp_read_doc_capped(&tab->doc, N3D_MAX_INPUT, &len, &capped);
        if (buf) {
            vp->mesh_3d = note_3d_parse(str_make(buf, len), tab->path);
            if (vp->mesh_3d && capped) vp->mesh_3d->was_capped = 1;
            os_mem_free(buf);
        }
    } else if (kind == VIS_KIND_MTL) {
        vp->mtl_lib = (NoteMtlLib *)os_mem_calloc(1, sizeof(NoteMtlLib));
        if (vp->mtl_lib) {
            isize len = 0;
            b32 capped = 0;
            u8 *buf = nvp_read_doc_capped(&tab->doc, OBJ_MAX_MTL_BYTES, &len, &capped);
            if (buf) {
                note_mtl_parse(str_make(buf, len), vp->mtl_lib);
                if (capped) vp->mtl_lib->was_capped = 1;
                os_mem_free(buf);
            }
        }
        vp->mtl_scroll_y = 0;
    }

    vp->model_valid = 1;
    vp->model_kind = kind;
    vp->model_edit_gen = tab->doc.edit_gen;
    vp->model_doc_bytes = tab->doc.total_bytes;
    vp->model_path_hash = phash;
}

static void nvp_format_3d_stats(const Note3dMesh *m, char *out, isize cap) {
    if (!m || m->tri_count <= 0) {
        cstr_copy_cstr(out, cap, "Empty 3D mesh");
        return;
    }
    char tbuf[NVP_NUM_CAP];
    char vbuf[NVP_NUM_CAP];
    nvp_fmt_commas((i64)m->tri_count, tbuf, NVP_NUM_CAP);
    nvp_fmt_commas((i64)m->vert_count, vbuf, NVP_NUM_CAP);
    if (m->was_capped) {
        cstr_fmt(out, cap, "Simplified \xC2\xB7 %s tris \xC2\xB7 %s verts", tbuf, vbuf);
    } else if (m->mat_count > 0) {
        cstr_fmt(out, cap, "%s tris \xC2\xB7 %s verts \xC2\xB7 %d %s",
                 tbuf, vbuf, m->mat_count, (m->mat_count == 1) ? "mat" : "mats");
    } else {
        cstr_fmt(out, cap, "%s tris \xC2\xB7 %s verts", tbuf, vbuf);
    }
}

static void nvp_rebuild_cache(NoteVisPreview *vp, const NoteTab *tab, NoteVisKind kind,
                              i32 rw, i32 rh, b32 dark_theme, u32 theme_px,
                              const Note3dRenderOpts *ro_3d) {
    if (!nvp_ensure_buffers(vp, rw, rh, kind == VIS_KIND_OBJ)) return;
    SwCanvas *off = (SwCanvas *)os_mem_calloc(1, sizeof(SwCanvas));
    if (!off) return;
    canvas_init(off, vp->pixels, rw, rh);

    vp->was_capped = 0;
    vp->badge[0] = 0;

    if (kind == VIS_KIND_SVG) {
        isize len = 0;
        b32 capped = 0;
        u8 *buf = nvp_read_doc_capped(&tab->doc, SVG_MAX_INPUT, &len, &capped);
        NoteSvgStats st = {0};
        note_svg_render(buf ? str_make(buf, len) : STR_EMPTY, off, dark_theme, &st);
        os_mem_free(buf);
        vp->was_capped = (capped || st.was_capped) ? 1 : 0;
        if (vp->was_capped) {
            cstr_copy_cstr(vp->badge, NVP_BADGE_CAP, "Simplified preview (complex file)");
        } else {
            cstr_fmt(vp->badge, NVP_BADGE_CAP, "%d\xC3\x97%d",
                     (i32)(st.vb_w + VIS_ROUND_HALF), (i32)(st.vb_h + VIS_ROUND_HALF));
        }
    } else if (kind == VIS_KIND_DOT) {
        isize len = 0;
        b32 capped = 0;
        u8 *buf = nvp_read_doc_capped(&tab->doc, DOT_MAX_INPUT, &len, &capped);
        NoteDotStats st = {0};
        note_dot_render(buf ? str_make(buf, len) : STR_EMPTY, off, dark_theme, &st);
        os_mem_free(buf);
        vp->was_capped = (capped || st.was_capped) ? 1 : 0;
        if (vp->was_capped) {
            cstr_copy_cstr(vp->badge, NVP_BADGE_CAP, "Simplified preview (complex file)");
        } else {
            cstr_fmt(vp->badge, NVP_BADGE_CAP, "%d nodes, %d edges", st.node_count, st.edge_count);
        }
    } else if (kind == VIS_KIND_OBJ) {
        nvp_sync_model(vp, tab, kind);
        note_3d_render(vp->mesh_3d, off, vp->zbuf, ro_3d);
        if (vp->mesh_3d) {
            vp->was_capped = vp->mesh_3d->was_capped;
            nvp_format_3d_stats(vp->mesh_3d, vp->badge, NVP_BADGE_CAP);
        }
    } else if (kind == VIS_KIND_MTL) {
        nvp_sync_model(vp, tab, kind);
        vp->mtl_content_h = note_mtl_render_swatches(vp->mtl_lib, off, vp->mtl_scroll_y, dark_theme);
        if (vp->mtl_lib) {
            vp->was_capped = vp->mtl_lib->was_capped;
            if (vp->was_capped) {
                cstr_copy_cstr(vp->badge, NVP_BADGE_CAP, "Simplified preview (complex file)");
            } else {
                cstr_fmt(vp->badge, NVP_BADGE_CAP, "%d materials", vp->mtl_lib->count);
            }
        }
    }

    os_mem_free(off);
    vp->cache_valid = 1;
    vp->cache_kind = kind;
    vp->cache_edit_gen = tab->doc.edit_gen;
    vp->cache_doc_bytes = tab->doc.total_bytes;
    vp->cache_w = rw;
    vp->cache_h = rh;
    vp->cache_yaw = ro_3d->yaw;
    vp->cache_pitch = ro_3d->pitch;
    vp->cache_dist = ro_3d->dist;
    vp->cache_pan_x = ro_3d->pan_x;
    vp->cache_pan_y = ro_3d->pan_y;
    vp->cache_shade = ro_3d->mode;
    vp->cache_grid = vp->show_grid;
    vp->cache_scroll_y = vp->mtl_scroll_y;
    vp->cache_theme_px = theme_px;
}

/* ---- Dropdown Menu Geometry & Overlay ---- */

static Rect nvp_menu_anchor(const NoteVisPreview *vp) {
    if (vp->open_menu == NVP_MENU_SHADE) return vp->view_btn_r;
    if (vp->open_menu == NVP_MENU_CAM) return vp->cam_btn_r;
    return vp->ctrl_btn_r;
}

static Rect nvp_calc_menu_rect(const NoteVisPreview *vp, Rect bounds, f32 z, i32 item_count) {
    i32 pad = ui_sc(z, NVP_MENU_PAD_DP, NVP_MENU_PAD_MIN);
    i32 row_h = ui_sc(z, NVP_MENU_ROW_DP, NVP_MENU_ROW_MIN_H);
    i32 mw = ui_sc(z, NVP_MENU_W_DP, NVP_MENU_MIN_W);
    i32 mh = item_count * row_h + pad * 2;
    Rect anc = nvp_menu_anchor(vp);
    i32 px = (vp->open_menu == NVP_MENU_CAM)
                 ? ((anc.w > 0) ? anc.x : bounds.x)
                 : ((anc.w > 0) ? (anc.x + anc.w - mw) : (bounds.x + bounds.w - mw));
    i32 py = (anc.h > 0) ? (anc.y + anc.h) : bounds.y;
    return rect_clamp_in(rect_make(px, py, mw, mh), bounds, NVP_HDR_GAP_MIN);
}

static void nvp_precheck_menu_hover(NoteVisPreview *vp, const OS_Input *inp, Rect bounds, f32 z) {
    vp->has_hover_shade = 0;
    vp->has_hover_cam = 0;
    if (!inp || (vp->open_menu != NVP_MENU_SHADE && vp->open_menu != NVP_MENU_CAM)) return;
    i32 cnt = (vp->open_menu == NVP_MENU_SHADE) ? N3D_SHADE_COUNT : N3D_CAM_COUNT;
    i32 pad = ui_sc(z, NVP_MENU_PAD_DP, NVP_MENU_PAD_MIN);
    i32 row_h = ui_sc(z, NVP_MENU_ROW_DP, NVP_MENU_ROW_MIN_H);
    Rect pop_r = nvp_calc_menu_rect(vp, bounds, z, cnt);
    Rect inner = rect_pad(pop_r, pad);
    for (i32 i = 0; i < cnt; ++i) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) {
            if (vp->open_menu == NVP_MENU_SHADE) {
                vp->hover_shade_mode = (Note3dShadingMode)i;
                vp->has_hover_shade = 1;
            } else {
                vp->hover_cam_preset = (Note3dCamPreset)i;
                vp->has_hover_cam = 1;
            }
            break;
        }
    }
}

static void nvp_draw_dropdown_overlay(NoteUi *ui, NoteVisPreview *vp, Rect bounds) {
    if (vp->open_menu == NVP_MENU_NONE) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;

    u8 mkind = vp->open_menu;
    i32 cnt = (mkind == NVP_MENU_SHADE) ? N3D_SHADE_COUNT
                                        : ((mkind == NVP_MENU_CAM) ? N3D_CAM_COUNT : N3D_CTRL_COUNT);
    const char *const *labels = (mkind == NVP_MENU_SHADE)
                                    ? kN3dShadeNames
                                    : ((mkind == NVP_MENU_CAM) ? kN3dCamNames : kN3dCtrlNames);
    i32 cur_idx = (mkind == NVP_MENU_SHADE)
                      ? (i32)vp->shade_mode
                      : ((mkind == NVP_MENU_CAM) ? (i32)vp->cam.cam_preset : (i32)vp->cam.ctrl_preset);

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad = ui_sc(z, NVP_MENU_PAD_DP, NVP_MENU_PAD_MIN);
    i32 row_h = ui_sc(z, NVP_MENU_ROW_DP, NVP_MENU_ROW_MIN_H);
    Rect pop_r = nvp_calc_menu_rect(vp, bounds, z, cnt);

    b32 close_menu = 0;
    if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) {
        Rect anc = nvp_menu_anchor(vp);
        if (!ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y) &&
            !ui_region_contains(anc, inp->mouse_x, inp->mouse_y)) {
            close_menu = 1;
        }
    }
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) close_menu = 1;
    }

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("vis_3d_menu"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, NVP_MENU_SHAD_LAY, NVP_MENU_SHAD_A);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);

    UiMenuResult mr = ui_menu_list(&ui->f, pop_r, pad, row_h, f11, labels, cnt, cur_idx, 1);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    if (mr.clicked_idx >= 0 && mr.clicked_idx < cnt) {
        if (mkind == NVP_MENU_SHADE) {
            vp->shade_mode = (Note3dShadingMode)mr.clicked_idx;
            if (vp->shade_mode != N3D_SHADE_WIRE) vp->prev_solid_mode = vp->shade_mode;
            vp->has_hover_shade = 0;
        } else if (mkind == NVP_MENU_CAM) {
            vp->cam.cam_preset = (Note3dCamPreset)mr.clicked_idx;
            note_3d_cam_preset_apply(vp->cam.cam_preset, &vp->cam.yaw, &vp->cam.pitch,
                                     &vp->cam.dist, &vp->cam.pan_x, &vp->cam.pan_y);
            vp->has_hover_cam = 0;
        } else {
            vp->cam.ctrl_preset = (Note3dCtrlPreset)mr.clicked_idx;
        }
        vp->open_menu = NVP_MENU_NONE;
        vp->cache_valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    } else if (close_menu) {
        vp->open_menu = NVP_MENU_NONE;
        vp->has_hover_shade = 0;
        vp->has_hover_cam = 0;
        vp->cache_valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

/* ---- Headers & Bottom-Left Stats/Hint Pill ---- */

static void nvp_draw_header(NoteUi *ui, NoteTab *tab, NoteVisPreview *vp,
                            NoteVisKind kind, Rect hdr_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("vis_preview_bar"), hdr_r, UI_WF_NONE);
    draw_rect_fill(c, hdr_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad_x = ui_sc(z, NVP_HDR_PAD_DP, NVP_HDR_PAD_MIN);
    i32 gap = ui_sc(z, NVP_HDR_GAP_DP, NVP_HDR_GAP_MIN);
    i32 bpad = ui_sc(z, NVP_BTN_PAD_DP, NVP_BTN_PAD_MIN);
    Rect rem = rect_make(hdr_r.x + pad_x, hdr_r.y + 2,
                         i32_max(0, hdr_r.w - pad_x * 2), i32_max(1, hdr_r.h - NVP_HDR_V_PAD));

    Str code_lbl = tab->doc.is_binary ? STR("Hex View") : STR("Code Only");
    i32 code_w = os_text_width(OS_FONT_REGULAR, f11, code_lbl) + bpad;
    if (rem.w >= code_w) {
        Rect br = rect_cut_right(&rem, code_w);
        (void)rect_cut_right(&rem, gap);
        if (ui_button(&ui->f, br, code_lbl, f11, 1, 0, 0, 0).clicked) {
            vp->open_menu = NVP_MENU_NONE;
            (void)note_tab_set_view(app, tab, tab->doc.is_binary ? VIEW_HEX : VIEW_RAW);
            app->fast_paint.valid = 0;
            app->immediate_redraw = 1;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    vp->ctrl_btn_r = rect_make(0, 0, 0, 0);
    vp->view_btn_r = rect_make(0, 0, 0, 0);
    if (kind == VIS_KIND_OBJ) {
        char clbl_buf[NVP_LBL_CAP];
        cstr_fmt(clbl_buf, NVP_LBL_CAP, "%s \xE2\x96\xBE", kN3dCtrlNames[vp->cam.ctrl_preset]);
        Str clbl = str_from_cstr(clbl_buf);
        b32 ctrl_open = (vp->open_menu == NVP_MENU_CTRL) ? 1 : 0;
        i32 cw = os_text_width(ctrl_open ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, clbl) + bpad;
        if (rem.w >= cw) {
            Rect br = rect_cut_right(&rem, cw);
            (void)rect_cut_right(&rem, gap);
            vp->ctrl_btn_r = br;
            if (ui_button(&ui->f, br, clbl, f11, 1, ctrl_open, 0, 0).clicked) {
                vp->open_menu = ctrl_open ? (u8)NVP_MENU_NONE : (u8)NVP_MENU_CTRL;
                vp->has_hover_shade = 0;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }

        char vlbl_buf[NVP_LBL_CAP];
        Note3dShadingMode show_m = vp->has_hover_shade ? vp->hover_shade_mode : vp->shade_mode;
        cstr_fmt(vlbl_buf, NVP_LBL_CAP, "%s \xE2\x96\xBE", kN3dShadeNames[show_m]);
        Str vlbl = str_from_cstr(vlbl_buf);
        b32 view_open = (vp->open_menu == NVP_MENU_SHADE) ? 1 : 0;
        i32 vw = os_text_width(view_open ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, vlbl) + bpad;
        if (rem.w >= vw) {
            Rect br = rect_cut_right(&rem, vw);
            (void)rect_cut_right(&rem, gap);
            vp->view_btn_r = br;
            if (ui_button(&ui->f, br, vlbl, f11, 1, view_open, 0, 0).clicked) {
                vp->open_menu = view_open ? (u8)NVP_MENU_NONE : (u8)NVP_MENU_SHADE;
                vp->has_hover_shade = 0;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    }

    if (rem.w > gap) {
        char title_raw[NVP_LBL_CAP];
        Str title = nvp_title_for_kind(vp, kind, title_raw, NVP_LBL_CAP);
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
        OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
        char *tbuf = arena_push_raw(&app->frame, char, NVP_BADGE_CAP);
        Str fit_t = ui_ellipsize_text(title, OS_FONT_BOLD, f12, rem.w, tbuf, NVP_BADGE_CAP);
        canvas_push_clip(c, rem);
        i32 tw = 0;
        if (fit_t.len > 0) {
            tw = draw_text(c, OS_FONT_BOLD, f12, rem.x, hdr_r.y + (hdr_r.h - fm12.line_height) / 2,
                           fit_t, th->text);
        }
        if (kind != VIS_KIND_OBJ && vp->badge[0] && rem.w > tw + gap * 2) {
            i32 bx = rem.x + tw + gap * 2;
            i32 bw = rem.w - (tw + gap * 2);
            char *bbuf = arena_push_raw(&app->frame, char, NVP_BADGE_CAP);
            Str fit_b = ui_ellipsize_text(str_from_cstr(vp->badge), OS_FONT_REGULAR, f11,
                                          bw, bbuf, NVP_BADGE_CAP);
            if (fit_b.len > 0) {
                draw_text(c, OS_FONT_REGULAR, f11, bx, hdr_r.y + (hdr_r.h - fm11.line_height) / 2,
                          fit_b, vp->was_capped ? th->danger_fg : th->muted_text);
            }
        }
        canvas_pop_clip(c);
    }

    note_surface_end(c);
}

static void nvp_draw_3d_subbar(NoteUi *ui, NoteVisPreview *vp, Rect bar_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("vis_3d_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar_r, 1), th->bar_border);

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad_x = ui_sc(z, NVP_HDR_PAD_DP, NVP_HDR_PAD_MIN);
    i32 gap = ui_sc(z, NVP_HDR_GAP_DP, NVP_HDR_GAP_MIN);
    i32 bpad = ui_sc(z, NVP_BTN_PAD_DP, NVP_BTN_PAD_MIN);
    Rect rem = rect_make(bar_r.x + pad_x, bar_r.y + 2,
                         i32_max(0, bar_r.w - pad_x * 2), i32_max(1, bar_r.h - NVP_HDR_V_PAD));

    /* Left: Camera preset dropdown, Grid, Spin */
    vp->cam_btn_r = rect_make(0, 0, 0, 0);
    char cam_buf[NVP_LBL_CAP];
    Note3dCamPreset show_cam = vp->has_hover_cam ? vp->hover_cam_preset : vp->cam.cam_preset;
    cstr_fmt(cam_buf, NVP_LBL_CAP, "View: %s \xE2\x96\xBE", kN3dCamNames[show_cam]);
    Str cam_lbl = str_from_cstr(cam_buf);
    b32 cam_open = (vp->open_menu == NVP_MENU_CAM) ? 1 : 0;
    i32 cam_w = os_text_width(cam_open ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, cam_lbl) + bpad;
    if (rem.w >= cam_w) {
        Rect br = rect_cut_left(&rem, cam_w);
        (void)rect_cut_left(&rem, gap);
        vp->cam_btn_r = br;
        if (ui_button(&ui->f, br, cam_lbl, f11, 1, cam_open, 0, 0).clicked) {
            vp->open_menu = cam_open ? (u8)NVP_MENU_NONE : (u8)NVP_MENU_CAM;
            vp->has_hover_shade = 0;
            vp->has_hover_cam = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    Str grid_lbl = STR("Grid");
    i32 grid_w = os_text_width(vp->show_grid ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, grid_lbl) + bpad;
    if (rem.w >= grid_w) {
        Rect br = rect_cut_left(&rem, grid_w);
        (void)rect_cut_left(&rem, gap);
        if (ui_button(&ui->f, br, grid_lbl, f11, 1, vp->show_grid, 0, 0).clicked) {
            vp->show_grid = !vp->show_grid;
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    Str spin_lbl = STR("Spin");
    i32 spin_w = os_text_width(vp->cam.spin_active ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, spin_lbl) + bpad;
    if (rem.w >= spin_w) {
        Rect br = rect_cut_left(&rem, spin_w);
        (void)rect_cut_left(&rem, gap);
        if (ui_button(&ui->f, br, spin_lbl, f11, 1, vp->cam.spin_active, 0, 0).clicked) {
            vp->cam.spin_active = !vp->cam.spin_active;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    /* Right: Reset & Wireframe quick-toggle */
    Str rst_lbl = STR("Reset");
    i32 rst_w = os_text_width(OS_FONT_REGULAR, f11, rst_lbl) + bpad;
    if (rem.w >= rst_w) {
        Rect br = rect_cut_right(&rem, rst_w);
        (void)rect_cut_right(&rem, gap);
        if (ui_button(&ui->f, br, rst_lbl, f11, 1, 0, 0, 0).clicked) {
            vp->cam.cam_preset = N3D_CAM_ISO;
            note_3d_cam_preset_apply(N3D_CAM_ISO, &vp->cam.yaw, &vp->cam.pitch,
                                     &vp->cam.dist, &vp->cam.pan_x, &vp->cam.pan_y);
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    b32 is_wire = (vp->shade_mode == N3D_SHADE_WIRE) ? 1 : 0;
    Str wire_lbl = STR("Wireframe");
    i32 wire_w = os_text_width(is_wire ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, wire_lbl) + bpad;
    if (rem.w >= wire_w) {
        Rect br = rect_cut_right(&rem, wire_w);
        (void)rect_cut_right(&rem, gap);
        if (ui_button(&ui->f, br, wire_lbl, f11, 1, is_wire, 0, 0).clicked) {
            if (is_wire) {
                vp->shade_mode = (vp->prev_solid_mode != N3D_SHADE_WIRE) ? vp->prev_solid_mode : N3D_SHADE_LIT;
            } else {
                vp->prev_solid_mode = vp->shade_mode;
                vp->shade_mode = N3D_SHADE_WIRE;
            }
            vp->has_hover_shade = 0;
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    note_surface_end(c);
}

static void nvp_draw_3d_stats_pill(NoteUi *ui, const NoteVisPreview *vp, Rect body_r, b32 dark_theme) {
    if (body_r.w < NVP_PILL_MIN_W || body_r.h < NVP_PILL_MIN_H) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 max_tw = i32_max(1, body_r.w - NVP_PILL_MARGIN * 2 - NVP_PILL_PAD_X * 2 - N3D_GIZMO_PAD * 2);

    char *s1_buf = arena_push_raw(&ui->app->frame, char, NVP_BADGE_CAP);
    char *s2_buf = arena_push_raw(&ui->app->frame, char, NVP_BADGE_CAP);
    Str line1 = ui_ellipsize_text(vp->badge[0] ? str_from_cstr(vp->badge) : STR("3D Viewport"),
                                  OS_FONT_BOLD, f11, max_tw, s1_buf, NVP_BADGE_CAP);
    Str line2 = ui_ellipsize_text(str_from_cstr(kN3dCtrlHints[vp->cam.ctrl_preset]),
                                  OS_FONT_REGULAR, f11, max_tw, s2_buf, NVP_BADGE_CAP);
    if (line1.len <= 0) return;

    i32 w1 = os_text_width(OS_FONT_BOLD, f11, line1);
    i32 w2 = (line2.len > 0) ? os_text_width(OS_FONT_REGULAR, f11, line2) : 0;
    i32 pw = i32_max(w1, w2) + NVP_PILL_PAD_X * 2;
    i32 ph = fm.line_height * ((line2.len > 0) ? 2 : 1) + NVP_PILL_PAD_Y * 2 + ((line2.len > 0) ? 2 : 0);
    Rect pr = rect_make(body_r.x + NVP_PILL_MARGIN,
                        body_r.y + body_r.h - ph - NVP_PILL_MARGIN, pw, ph);
    if (pr.y < body_r.y + NVP_HDR_GAP_MIN) return;

    Color bg = rgb_hex(dark_theme ? NVP_PILL_BG_DARK : NVP_PILL_BG_LIGHT);
    bg.a = dark_theme ? NVP_PILL_DARK_A : NVP_PILL_LIGHT_A;
    Color bdr = rgb_hex(dark_theme ? NVP_PILL_BDR_DARK : NVP_PILL_BDR_LIGHT);
    canvas_push_clip(c, body_r);
    draw_rect_fill(c, pr, bg);
    draw_rect_outline(c, pr, bdr, 1);
    draw_text(c, OS_FONT_BOLD, f11, pr.x + NVP_PILL_PAD_X, pr.y + NVP_PILL_PAD_Y,
              line1, vp->was_capped ? th->danger_fg : th->text);
    if (line2.len > 0) {
        draw_text(c, OS_FONT_REGULAR, f11, pr.x + NVP_PILL_PAD_X,
                  pr.y + NVP_PILL_PAD_Y + fm.line_height + 2, line2, th->muted_text);
    }
    canvas_pop_clip(c);
}

/* ---- Main Visual Preview Pane Entrypoint ---- */

void note_vis_preview_draw_pane(NoteUi *ui, NoteTab *tab, Rect preview_r) {
    if (!ui || !ui->app || !ui->f.c || !tab || preview_r.w <= 0 || preview_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;

    NoteVisPreview *vp = nvp_ensure_state(tab);
    if (!vp) return;
    NoteVisKind kind = nvp_detect_kind(tab);
    vp->kind = kind;
    if (kind != VIS_KIND_OBJ) {
        vp->open_menu = NVP_MENU_NONE;
        vp->has_hover_shade = 0;
        vp->has_hover_cam = 0;
    }

    Rect body_r = preview_r;
    Rect hdr_r = rect_make(0, 0, 0, 0);
    Rect hdr2_r = rect_make(0, 0, 0, 0);
    i32 hdr_h = ui_sc(z, NVP_HDR_H_DP, NVP_HDR_MIN_H);
    i32 hdr2_h = ui_sc(z, NVP_HDR2_H_DP, NVP_HDR2_MIN_H);
    if (body_r.h > hdr_h + NVP_MIN_BODY_H) {
        hdr_r = rect_cut_top(&body_r, hdr_h);
    }
    if (kind == VIS_KIND_OBJ && body_r.h > hdr2_h + NVP_MIN_BODY_H) {
        hdr2_r = rect_cut_top(&body_r, hdr2_h);
    }

    /* Draw header bars first so dropdown anchors & button clicks take effect immediately */
    if (hdr_r.h > 0) nvp_draw_header(ui, tab, vp, kind, hdr_r);
    if (hdr2_r.h > 0) nvp_draw_3d_subbar(ui, vp, hdr2_r);

    /* Pre-check shade/camera dropdown hover so live preview updates on the very same frame */
    nvp_precheck_menu_hover(vp, inp, preview_r, z);

    b32 in_body = (ui->f.allow_input && vp->open_menu == NVP_MENU_NONE &&
                   ui_region_contains(body_r, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
    if (kind == VIS_KIND_OBJ) {
        b32 spin_anim = 0;
        b32 allow_3d = (ui->f.allow_input && vp->open_menu == NVP_MENU_NONE) ? 1 : 0;
        if (note_3d_handle_input(&vp->cam, inp, body_r, allow_3d, in_body, ui->f.dt,
                                 ui->f.cursor, &spin_anim)) {
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        if (spin_anim) app->animating = 1;
    } else if (kind == VIS_KIND_MTL) {
        vp->cam.drag_mode = N3D_DRAG_NONE;
        if (in_body && f32_abs(inp->scroll_y) > OS_SCROLL_EPS) {
            i32 max_s = i32_max(0, vp->mtl_content_h - body_r.h);
            i32 next_s = i32_clamp(0, vp->mtl_scroll_y - (i32)(inp->scroll_y * (f32)NVP_MTL_SCROLL_STEP), max_s);
            if (next_s != vp->mtl_scroll_y) {
                vp->mtl_scroll_y = next_s;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    } else {
        vp->cam.drag_mode = N3D_DRAG_NONE;
    }

    i32 max_w = (kind == VIS_KIND_OBJ) ? N3D_MAX_RENDER_W : NVP_MAX_DIM_2D;
    i32 max_h = (kind == VIS_KIND_OBJ) ? N3D_MAX_RENDER_H : NVP_MAX_DIM_2D;
    i32 rw = i32_max(1, body_r.w);
    i32 rh = i32_max(1, body_r.h);
    if (rw > max_w || rh > max_h) {
        /* Preserve exact viewport aspect ratio when downscaling to offscreen render cap */
        f32 sc = f32_min((f32)max_w / (f32)rw, (f32)max_h / (f32)rh);
        rw = i32_clamp(1, (i32)((f32)rw * sc + VIS_ROUND_HALF), max_w);
        rh = i32_clamp(1, (i32)((f32)rh * sc + VIS_ROUND_HALF), max_h);
    }
    u32 theme_px = color_pack_xrgb(th->bg);
    i32 luma = ((i32)th->bg.r * DOT_LUMA_R + (i32)th->bg.g * DOT_LUMA_G + (i32)th->bg.b * DOT_LUMA_B) >> DOT_LUMA_SHIFT;
    b32 dark_theme = (luma < NVP_DARK_LUMA_CUT) ? 1 : 0;
    Note3dShadingMode eff_shade = vp->has_hover_shade ? vp->hover_shade_mode : vp->shade_mode;
    Note3dRenderOpts ro_3d = {
        .yaw = vp->cam.yaw,
        .pitch = vp->cam.pitch,
        .dist = vp->cam.dist,
        .pan_x = vp->cam.pan_x,
        .pan_y = vp->cam.pan_y,
        .mode = eff_shade,
        .show_grid = vp->show_grid,
        .dark_theme = dark_theme,
    };
    if (vp->has_hover_cam) {
        note_3d_cam_preset_apply(vp->hover_cam_preset, &ro_3d.yaw, &ro_3d.pitch,
                                 &ro_3d.dist, &ro_3d.pan_x, &ro_3d.pan_y);
    }

    b32 cache_hit = (vp->cache_valid && vp->cache_kind == kind &&
                     vp->cache_edit_gen == tab->doc.edit_gen &&
                     vp->cache_doc_bytes == tab->doc.total_bytes &&
                     vp->cache_w == rw && vp->cache_h == rh &&
                     vp->cache_theme_px == theme_px &&
                     vp->cache_shade == eff_shade &&
                     vp->cache_grid == vp->show_grid &&
                     vp->cache_scroll_y == vp->mtl_scroll_y &&
                     vp->cache_yaw == ro_3d.yaw &&
                     vp->cache_pitch == ro_3d.pitch &&
                     vp->cache_dist == ro_3d.dist &&
                     vp->cache_pan_x == ro_3d.pan_x &&
                     vp->cache_pan_y == ro_3d.pan_y) ? 1 : 0;
    if (!cache_hit && kind != VIS_KIND_NONE) {
        nvp_rebuild_cache(vp, tab, kind, rw, rh, dark_theme, theme_px, &ro_3d);
    }

    UI_VERIFY_SCOPE_BEGIN(c, NOTE_WT_VIS_PREVIEW, UI_WK_INTERACTIVE, STR("vis_preview"),
                          body_r, UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP,
                          "app/note_widget_reg.h", __FILE__, __LINE__);
    if (kind != VIS_KIND_NONE && vp->pixels && vp->pix_w > 0 && vp->pix_h > 0) {
        draw_image_scaled_uncached(c, vp->pixels, vp->pix_w, vp->pix_h, body_r);
        if (kind == VIS_KIND_OBJ) nvp_draw_3d_stats_pill(ui, vp, body_r, dark_theme);
    } else {
        draw_rect_fill(c, body_r, th->bg);
        i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
        Str msg = STR("No visual preview available");
        i32 tw = os_text_width(OS_FONT_REGULAR, f12, msg);
        canvas_push_clip(c, body_r);
        draw_text(c, OS_FONT_REGULAR, f12, body_r.x + i32_max(0, (body_r.w - tw) / 2),
                  body_r.y + (i32)((f32)body_r.h * NVP_EMPTY_MSG_Y), msg, th->muted_text);
        canvas_pop_clip(c);
    }
    UI_VERIFY_SCOPE_END(c);

    if (kind == VIS_KIND_OBJ && vp->open_menu != NVP_MENU_NONE) {
        nvp_draw_dropdown_overlay(ui, vp, preview_r);
    }
}
