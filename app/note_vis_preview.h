#pragma once

/*
 * app/note_vis_preview.h — Unified Bounded Visual Preview Pane Coordinator (Pure C11).
 *
 * Manages per-tab heap-allocated NoteVisPreview cache and renders side-by-side / pane previews
 * for .svg (vector rasterizer), .dot/.gv (Sugiyama graph layout), .obj (software 3D Z-buffer
 * renderer with orbit/zoom/wireframe), and .mtl (Blinn-Phong shaded material sphere grid).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

#include "app/note_ui.h"
#include "app/note_svg_preview.h"
#include "app/note_dot_preview.h"
#include "app/note_obj_preview.h"

enum {
    NVP_MAX_DIM_2D      = 1024,
    NVP_HDR_MIN_H       = 24,
    NVP_HDR_PAD_MIN     = 6,
    NVP_HDR_GAP_MIN     = 4,
    NVP_BTN_PAD_MIN     = 10,
    NVP_HDR_V_PAD       = 4,
    NVP_MIN_BODY_H      = 24,
    NVP_BADGE_CAP       = 96,
    NVP_NUM_CAP         = 32,
    NVP_SAMPLE_CAP      = 512,
    NVP_MTL_SCROLL_STEP = 36,
    NVP_COMMAS_GROUP    = 3,
    NVP_DARK_LUMA_CUT   = 128,
    NVP_LUMA_R_SHIFT    = 16,
    NVP_LUMA_G_SHIFT    = 8,
};

static const f32 NVP_HDR_H_DP    = 28.0f;
static const f32 NVP_HDR_PAD_DP  = 8.0f;
static const f32 NVP_HDR_GAP_DP  = 6.0f;
static const f32 NVP_BTN_PAD_DP  = 14.0f;
static const f32 NVP_ORBIT_SENS  = 0.010f;
static const f32 NVP_ZOOM_FACTOR = 0.09f;
static const f32 NVP_EMPTY_MSG_Y = 0.45f;

typedef u8 NoteVisKind;
enum {
    VIS_KIND_NONE = 0,
    VIS_KIND_SVG  = 1,
    VIS_KIND_DOT  = 2,
    VIS_KIND_OBJ  = 3,
    VIS_KIND_MTL  = 4,
};

typedef struct {
    NoteVisKind  kind;
    u32         *pixels;
    i32          pix_w;
    i32          pix_h;
    usize        pix_cap;
    f32         *zbuf;
    usize        zbuf_cap;

    NoteObjMesh *obj_mesh;
    NoteMtlLib  *mtl_lib;
    b32          model_valid;
    NoteVisKind  model_kind;
    u64          model_edit_gen;
    i64          model_doc_bytes;
    u64          model_path_hash;

    b32          cache_valid;
    NoteVisKind  cache_kind;
    u64          cache_edit_gen;
    i64          cache_doc_bytes;
    i32          cache_w;
    i32          cache_h;
    f32          cache_yaw;
    f32          cache_pitch;
    f32          cache_zoom;
    b32          cache_wireframe;
    i32          cache_scroll_y;
    u32          cache_theme_px;

    f32          yaw;
    f32          pitch;
    f32          zoom;
    b32          wireframe;
    b32          dragging;
    i32          drag_last_x;
    i32          drag_last_y;
    i32          mtl_scroll_y;
    i32          mtl_content_h;

    char         badge[NVP_BADGE_CAP];
    b32          was_capped;
} NoteVisPreview;

void note_tab_free_vis_preview(NoteTab *tab) {
    if (!tab || !tab->vis_preview) return;
    NoteVisPreview *vp = (NoteVisPreview *)tab->vis_preview;
    tab->vis_preview = 0;
    os_mem_free(vp->pixels);
    os_mem_free(vp->zbuf);
    note_obj_mesh_free(vp->obj_mesh);
    os_mem_free(vp->mtl_lib);
    os_mem_free(vp);
}

static NoteVisPreview *nvp_ensure_state(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->vis_preview) {
        NoteVisPreview *vp = (NoteVisPreview *)os_mem_calloc(1, sizeof(NoteVisPreview));
        if (!vp) return 0;
        vp->yaw = OBJ_DEF_YAW;
        vp->pitch = OBJ_DEF_PITCH;
        vp->zoom = OBJ_DEF_ZOOM;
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
        if (str_ends_with_nocase(p, STR(".obj"))) return VIS_KIND_OBJ;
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

static Str nvp_title_for_kind(NoteVisKind kind) {
    if (kind == VIS_KIND_SVG) return STR("SVG Preview");
    if (kind == VIS_KIND_DOT) return STR("Graph Preview");
    if (kind == VIS_KIND_OBJ) return STR("3D Model Preview");
    if (kind == VIS_KIND_MTL) return STR("Material Preview");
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
    note_obj_mesh_free(vp->obj_mesh);
    vp->obj_mesh = 0;
    os_mem_free(vp->mtl_lib);
    vp->mtl_lib = 0;

    if (kind == VIS_KIND_OBJ) {
        isize len = 0;
        b32 capped = 0;
        u8 *buf = nvp_read_doc_capped(&tab->doc, OBJ_MAX_INPUT, &len, &capped);
        if (buf) {
            vp->obj_mesh = note_obj_parse(str_make(buf, len), tab->path);
            if (vp->obj_mesh && capped) vp->obj_mesh->was_capped = 1;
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

static void nvp_rebuild_cache(NoteVisPreview *vp, const NoteTab *tab, NoteVisKind kind,
                              i32 rw, i32 rh, b32 dark_theme, u32 theme_px) {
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
        note_obj_render(vp->obj_mesh, off, vp->zbuf, vp->yaw, vp->pitch, vp->zoom,
                        vp->wireframe, dark_theme);
        if (vp->obj_mesh) {
            vp->was_capped = vp->obj_mesh->was_capped;
            if (vp->was_capped) {
                cstr_copy_cstr(vp->badge, NVP_BADGE_CAP, "Simplified mesh preview");
            } else {
                char nbuf[NVP_NUM_CAP];
                nvp_fmt_commas((i64)vp->obj_mesh->tri_count, nbuf, NVP_NUM_CAP);
                if (vp->obj_mesh->has_mtl) {
                    cstr_fmt(vp->badge, NVP_BADGE_CAP, "%s tris \xC2\xB7 %d mtls",
                             nbuf, vp->obj_mesh->mtls.count);
                } else {
                    cstr_fmt(vp->badge, NVP_BADGE_CAP, "%s tris", nbuf);
                }
            }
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
    vp->cache_yaw = vp->yaw;
    vp->cache_pitch = vp->pitch;
    vp->cache_zoom = vp->zoom;
    vp->cache_wireframe = vp->wireframe;
    vp->cache_scroll_y = vp->mtl_scroll_y;
    vp->cache_theme_px = theme_px;
}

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

    Str code_lbl = STR("Code Only");
    i32 code_w = os_text_width(OS_FONT_REGULAR, f11, code_lbl) + bpad;
    if (rem.w >= code_w) {
        Rect br = rect_cut_right(&rem, code_w);
        (void)rect_cut_right(&rem, gap);
        if (ui_button(&ui->f, br, code_lbl, f11, 1, 0, 0, 0).clicked) {
            (void)note_tab_set_view(app, tab, VIEW_RAW);
            app->fast_paint.valid = 0;
            app->immediate_redraw = 1;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    if (kind == VIS_KIND_OBJ) {
        Str rst_lbl = STR("Reset");
        i32 rst_w = os_text_width(OS_FONT_REGULAR, f11, rst_lbl) + bpad;
        if (rem.w >= rst_w) {
            Rect br = rect_cut_right(&rem, rst_w);
            (void)rect_cut_right(&rem, gap);
            if (ui_button(&ui->f, br, rst_lbl, f11, 1, 0, 0, 0).clicked) {
                vp->yaw = OBJ_DEF_YAW;
                vp->pitch = OBJ_DEF_PITCH;
                vp->zoom = OBJ_DEF_ZOOM;
                vp->cache_valid = 0;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
        Str wire_lbl = STR("Wireframe");
        i32 wire_w = os_text_width(vp->wireframe ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, wire_lbl) + bpad;
        if (rem.w >= wire_w) {
            Rect br = rect_cut_right(&rem, wire_w);
            (void)rect_cut_right(&rem, gap);
            if (ui_button(&ui->f, br, wire_lbl, f11, 1, vp->wireframe, 0, 0).clicked) {
                vp->wireframe = !vp->wireframe;
                vp->cache_valid = 0;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    }

    if (rem.w > gap) {
        Str title = nvp_title_for_kind(kind);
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
        if (vp->badge[0] && rem.w > tw + gap * 2) {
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

static void note_vis_preview_draw_pane(NoteUi *ui, NoteTab *tab, Rect preview_r) {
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

    Rect body_r = preview_r;
    Rect hdr_r = rect_make(0, 0, 0, 0);
    i32 hdr_h = ui_sc(z, NVP_HDR_H_DP, NVP_HDR_MIN_H);
    if (body_r.h > hdr_h + NVP_MIN_BODY_H) {
        hdr_r = rect_cut_top(&body_r, hdr_h);
    }

    b32 in_body = (ui->f.allow_input && ui_region_contains(body_r, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
    if (kind == VIS_KIND_OBJ) {
        if (in_body && inp->btn_pressed[OS_MBTN_LEFT]) {
            vp->dragging = 1;
            vp->drag_last_x = inp->mouse_x;
            vp->drag_last_y = inp->mouse_y;
        }
        if (vp->dragging) {
            if (!inp->btn_down[OS_MBTN_LEFT]) {
                vp->dragging = 0;
            } else {
                i32 dx = inp->mouse_x - vp->drag_last_x;
                i32 dy = inp->mouse_y - vp->drag_last_y;
                vp->drag_last_x = inp->mouse_x;
                vp->drag_last_y = inp->mouse_y;
                if (dx != 0 || dy != 0) {
                    vp->yaw += (f32)dx * NVP_ORBIT_SENS;
                    vp->pitch = f32_clamp(-OBJ_PITCH_LIMIT, vp->pitch + (f32)dy * NVP_ORBIT_SENS, OBJ_PITCH_LIMIT);
                    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
                }
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            }
        } else if (in_body && ui->f.cursor) {
            *ui->f.cursor = OS_CURSOR_HAND;
        }
        if (in_body && f32_abs(inp->scroll_y) > OS_SCROLL_EPS) {
            f32 scale_step = 1.0f - inp->scroll_y * NVP_ZOOM_FACTOR;
            vp->zoom = f32_clamp(OBJ_ZOOM_MIN, vp->zoom * scale_step, OBJ_ZOOM_MAX);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    } else if (kind == VIS_KIND_MTL) {
        vp->dragging = 0;
        if (in_body && f32_abs(inp->scroll_y) > OS_SCROLL_EPS) {
            i32 max_s = i32_max(0, vp->mtl_content_h - body_r.h);
            i32 next_s = i32_clamp(0, vp->mtl_scroll_y - (i32)(inp->scroll_y * (f32)NVP_MTL_SCROLL_STEP), max_s);
            if (next_s != vp->mtl_scroll_y) {
                vp->mtl_scroll_y = next_s;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    } else {
        vp->dragging = 0;
    }

    i32 max_w = (kind == VIS_KIND_OBJ) ? OBJ_MAX_RENDER_W : NVP_MAX_DIM_2D;
    i32 max_h = (kind == VIS_KIND_OBJ) ? OBJ_MAX_RENDER_H : NVP_MAX_DIM_2D;
    i32 rw = i32_clamp(1, body_r.w, max_w);
    i32 rh = i32_clamp(1, body_r.h, max_h);
    u32 theme_px = color_pack_xrgb(th->bg);
    i32 luma = ((i32)th->bg.r * DOT_LUMA_R + (i32)th->bg.g * DOT_LUMA_G + (i32)th->bg.b * DOT_LUMA_B) >> DOT_LUMA_SHIFT;
    b32 dark_theme = (luma < NVP_DARK_LUMA_CUT) ? 1 : 0;

    b32 cache_hit = (vp->cache_valid && vp->cache_kind == kind &&
                     vp->cache_edit_gen == tab->doc.edit_gen &&
                     vp->cache_doc_bytes == tab->doc.total_bytes &&
                     vp->cache_w == rw && vp->cache_h == rh &&
                     vp->cache_theme_px == theme_px &&
                     vp->cache_wireframe == vp->wireframe &&
                     vp->cache_scroll_y == vp->mtl_scroll_y &&
                     vp->cache_yaw == vp->yaw &&
                     vp->cache_pitch == vp->pitch &&
                     vp->cache_zoom == vp->zoom) ? 1 : 0;
    if (!cache_hit && kind != VIS_KIND_NONE) {
        nvp_rebuild_cache(vp, tab, kind, rw, rh, dark_theme, theme_px);
    }

    if (hdr_r.h > 0) nvp_draw_header(ui, tab, vp, kind, hdr_r);

    UI_VERIFY_SCOPE_BEGIN(c, NOTE_WT_VIS_PREVIEW, UI_WK_INTERACTIVE, STR("vis_preview"),
                          body_r, UI_WF_ENABLED, "app/note_widget_reg.h", __FILE__, __LINE__);
    if (kind != VIS_KIND_NONE && vp->pixels && vp->pix_w > 0 && vp->pix_h > 0) {
        draw_image_scaled_uncached(c, vp->pixels, vp->pix_w, vp->pix_h, body_r);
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
}
