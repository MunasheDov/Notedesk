#pragma once

/*
 * app/note_unity_view.h — Unity Scene/Prefab Hierarchy Inspector, .mat Material Visual
 *                         Preview & Generic Asset Inspector Pane (Pure C11).
 *
 * Included by app/note_views.c right before app/note_views_ext.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

#include "app/note_unity_parse.h"

enum {
    NUV_HDR_MIN_H       = 26,
    NUV_FLT_MIN_H       = 26,
    NUV_ROW_MIN_H       = 22,
    NUV_DETAIL_MIN_H    = 112,
    NUV_DETAIL_MAX_H    = 220,
    NUV_PAD_MIN         = 6,
    NUV_GAP_MIN         = 4,
    NUV_INDENT_MIN      = 12,
    NUV_CHEV_MIN        = 3,
    NUV_DOT_SIZE        = 6,
    NUV_SCROLL_STEP     = 36,
    NUV_TREE_DFS_CAP    = 64,
    NUV_MAX_INLINE_COMP = 3,
    NUV_PILL_PAD_X      = 5,
    NUV_PILL_ALPHA      = 36,
    NUV_ACT_BG_ALPHA    = 76,
    NUV_SEL_BAR_W       = 2,
    NUV_SWATCH_MIN      = 42,
    NUV_CHECK_CELL      = 6,
    NUV_CARD_MIN_H      = 54,
    NUV_METER_MIN_H     = 8,
    NUV_METER_W_MAX     = 140,
    NUV_BTN_PAD_X       = 10,
    NUV_TITLE_CAP       = 128,
    NUV_LABEL_CAP       = 160,
    NUV_BYTE_MAX        = 255,
    NUV_CHECK_LIGHT     = 208,
    NUV_CHECK_DARK      = 152,
    NUV_CS_EXT_LEN      = 3,
    NUV_MAT_HDR_ROWS    = 4,
    NUV_LINE_GAP        = 6,
    NUV_METER_DIV       = 3,
    NUV_METER_MIN_W     = 4,
    NUV_TEX_ROW_TRIM    = 4,
    NUV_TEX_TOP_PAD     = 3,
};

static const f32 NUV_HDR_H_DP      = 28.0f;
static const f32 NUV_FLT_H_DP      = 28.0f;
static const f32 NUV_ROW_H_DP      = 23.0f;
static const f32 NUV_PAD_DP        = 8.0f;
static const f32 NUV_GAP_DP        = 5.0f;
static const f32 NUV_INDENT_DP     = 14.0f;
static const f32 NUV_DETAIL_RATIO  = 0.36f;
static const f32 NUV_SWATCH_DP     = 44.0f;
static const f32 NUV_CARD_H_DP     = 58.0f;

/* ---- Lifecycle, Lazy Sync & Editor Jump Helpers ---- */

void note_unity_view_free(NoteTab *tab) {
    if (!tab || !tab->v3_ext) return;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (ext->unity_view) {
        note_unity_view_destroy((NoteUnityView *)ext->unity_view);
        ext->unity_view = 0;
    }
}

u64 note_unity_ram_bytes(const NoteApp *app) {
    if (!app) return 0;
    u64 total = note_unity_meta_ram_bytes(app);
    for (i32 i = 0; i < app->tab_count; ++i) {
        const NoteTabV3Ext *ext = note_tab_v3_get(&app->tabs[i]);
        if (ext && ext->unity_view) {
            total += ((const NoteUnityView *)ext->unity_view)->ram_bytes;
        }
    }
    return total;
}

static NoteUnityView *nuv_ensure_synced(NoteTab *tab) {
    if (!tab) return 0;
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return 0;
    NoteUnityView *uv = (NoteUnityView *)ext->unity_view;
    if (!uv) {
        uv = (NoteUnityView *)os_mem_calloc(1, sizeof(NoteUnityView));
        if (!uv) return 0;
        ext->unity_view = uv;
        nuv_recompute_ram(uv);
    }
    Str path = tab->path[0] ? str_from_cstr(tab->path) : STR_EMPTY;
    u64 ph = (path.len > 0) ? hash64_str(path) : 0u;
    if (!uv->parsed_ok || uv->parsed_edit_gen != tab->doc.edit_gen ||
        uv->parsed_bytes != tab->doc.total_bytes || uv->parsed_path_hash != ph) {
        note_unity_parse_doc(uv, &tab->doc, path);
    }
    return uv;
}

static void nuv_jump_editor_line(NoteUi *ui, NoteTab *tab, i64 line_no) {
    if (!ui || !ui->app || !tab || line_no < 0) return;
    i64 total = doc_total_lines(&tab->doc);
    i64 ln = i64_clamp(0, line_no, i64_max(0, total - 1));
    i64 off = doc_offset_from_line(&tab->doc, ln);
    doc_move_cursor(&tab->doc, off, 0);
    tab->preferred_x_px = IDX_NONE;
    note_app_center_cursor(ui->app, tab);
    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
}

static void nuv_open_asset_guid(NoteUi *ui, NoteTab *tab, Str guid32) {
    if (!ui || !ui->app || guid32.len != NUM_GUID_LEN) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *rel = arena_push_raw(sc.arena, char, NUM_REL_CAP);
    char *abs_p = arena_push_raw(sc.arena, char, PATH_CAP);
    if (note_unity_meta_lookup_guid(ui->app, tab, guid32, rel, NUM_REL_CAP, abs_p, PATH_CAP, 0) &&
        abs_p[0] && os_fs_stat(abs_p, 0, 0, 0)) {
        i32 ti = note_app_open_path_ex(ui->app, abs_p, 0, 0);
        if (ti >= 0) note_app_set_status_fmt(ui->app, "Opened Unity asset: %s", rel);
    } else {
        note_app_set_status(ui->app, "Unity asset GUID not found in .meta index");
    }
    scratch_end(sc);
    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
}

static Str nuv_basename(Str path) {
    isize sep = IDX_NONE;
    for (isize i = path.len - 1; i >= 0; --i) {
        if (path.data[i] == '/' || path.data[i] == '\\') {
            sep = i;
            break;
        }
    }
    return (sep >= 0 && sep + 1 < path.len) ? str_slice(path, sep + 1, path.len) : path;
}

static Str nuv_comp_display_label(NoteApp *app, const NoteTab *tab, const UnitySceneObj *comp,
                                  char *buf, isize cap) {
    if (!comp || !buf || cap <= 1) return STR_EMPTY;
    buf[0] = 0;
    if (comp->class_id == NUV_CID_MONOBEHAV && comp->asset_guid[0]) {
        char rel[NUM_REL_CAP];
        if (note_unity_meta_lookup_guid(app, tab, str_from_cstr(comp->asset_guid),
                                        rel, NUM_REL_CAP, 0, 0, 0)) {
            Str bn = nuv_basename(str_from_cstr(rel));
            if (str_ends_with_nocase(bn, STR(".cs"))) bn.len -= NUV_CS_EXT_LEN;
            cstr_copy(buf, cap, bn);
            return str_from_cstr(buf);
        }
    }
    Str cls = note_unity_class_name(comp->class_id);
    if (cls.len > 0) {
        cstr_copy(buf, cap, cls);
    } else {
        cstr_fmt(buf, cap, "Class#%d", comp->class_id);
    }
    return str_from_cstr(buf);
}

static void nuv_draw_chevron(SwCanvas *c, Rect cr, b32 expanded, Color fg, i32 r) {
    i32 cx = cr.x + cr.w / 2;
    i32 cy = cr.y + cr.h / 2;
    if (!expanded) {
        for (i32 dx = 0; dx <= r; ++dx) {
            i32 hh = r - dx;
            draw_rect_fill(c, rect_make(cx - r / 2 + dx, cy - hh, 1, hh * 2 + 1), fg);
        }
    } else {
        for (i32 dy = 0; dy <= r; ++dy) {
            i32 hw = r - dy;
            draw_rect_fill(c, rect_make(cx - hw, cy - r / 2 + dy, hw * 2 + 1, 1), fg);
        }
    }
}

static b32 nuv_draw_inline_action(NoteUi *ui, Rect r, Str label, i32 fpx, b32 accent) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    b32 hov = ui->f.allow_input && ui_region_contains(r, inp->mouse_x, inp->mouse_y);
    OS_FontStyle fst = accent ? OS_FONT_BOLD : OS_FONT_REGULAR;
    Color bg = accent
        ? (hov ? th->accent_bg : rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NUV_ACT_BG_ALPHA))
        : (hov ? th->hover_bg : th->bar_bg);
    Color fg = (accent && hov) ? th->accent_fg : th->text;
    draw_rect_fill(c, r, bg);
    draw_rect_outline(c, r, accent ? th->accent_bg : th->bar_border, 1);
    OS_FontMetrics fm = os_font_metrics(fst, fpx);
    i32 tw = os_text_width(fst, fpx, label);
    draw_text(c, fst, fpx, r.x + (r.w - tw) / 2, r.y + (r.h - fm.line_height) / 2, label, fg);
    if (hov) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) return 1;
    }
    return 0;
}

static void nuv_handle_scroll(NoteUi *ui, Rect r, i32 *io_scroll, i32 content_h) {
    const OS_Input *inp = ui->f.inp;
    i32 max_sc = i32_max(0, content_h - r.h);
    if (ui->f.allow_input && inp->scroll_y != 0.0f && ui_region_contains(r, inp->mouse_x, inp->mouse_y)) {
        *io_scroll -= (i32)(inp->scroll_y * (f32)NUV_SCROLL_STEP);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    *io_scroll = i32_clamp(0, *io_scroll, max_sc);
}

/* ---- Mode A: Scene / Prefab Hierarchy Tree & Bottom Inspector Detail Card ---- */

typedef struct {
    UnityObjH h;
    i32       depth;
} NuvVisNode;

static b32 nuv_obj_matches_filter(NoteApp *app, const NoteTab *tab, const NoteUnityView *uv,
                                  UnityObjH h, Str q) {
    if (q.len <= 0 || unity_obj_h_is_nil(h)) return 1;
    const UnitySceneObj *o = &uv->objs[h.v];
    if (o->name[0] && str_contains_nocase(str_from_cstr(o->name), q)) return 1;
    if (o->tag[0] && str_contains_nocase(str_from_cstr(o->tag), q)) return 1;
    char cbuf[NUV_NAME_CAP];
    for (i32 ci = o->comp_first; ci != IDX_NONE; ci = uv->comps[ci].next_idx) {
        UnityObjH ch = uv->comps[ci].comp_obj;
        Str cl = nuv_comp_display_label(app, tab, &uv->objs[ch.v], cbuf, NUV_NAME_CAP);
        if (cl.len > 0 && str_contains_nocase(cl, q)) return 1;
    }
    return 0;
}

static void nuv_collect_visible_tree(NoteApp *app, const NoteTab *tab, const NoteUnityView *uv,
                                     Str q, Arena *sc, NuvVisNode **out_nodes, i32 *out_cnt) {
    *out_nodes = 0;
    *out_cnt = 0;
    if (!uv || uv->obj_count <= 0) return;

    u8 *keep = 0;
    if (q.len > 0) {
        keep = arena_push(sc, u8, uv->obj_count + 1);
        for (i32 i = 1; i <= uv->obj_count; ++i) {
            if (uv->objs[i].class_id != NUV_CID_GAMEOBJECT) continue;
            if (nuv_obj_matches_filter(app, tab, uv, (UnityObjH){ (u16)i }, q)) {
                UnityObjH cur = { (u16)i };
                for (i32 g = 0; g < NUV_CYCLE_GUARD && unity_obj_h_is_valid(cur); ++g) {
                    keep[cur.v] = 1u;
                    cur = uv->objs[cur.v].parent_go;
                }
            }
        }
    }

    NuvVisNode *list = arena_push_raw(sc, NuvVisNode, uv->obj_count);
    NuvVisNode *stk = arena_push_raw(sc, NuvVisNode, NUV_TREE_DFS_CAP);
    i32 n = 0;

    for (i32 ri = 0; ri < uv->root_count && n < uv->obj_count; ++ri) {
        UnityObjH rh = uv->roots[ri];
        if (keep && !keep[rh.v]) continue;
        i32 sp = 0;
        stk[sp++] = (NuvVisNode){ rh, 0 };
        while (sp > 0 && n < uv->obj_count) {
            NuvVisNode cur = stk[--sp];
            list[n++] = cur;
            const UnitySceneObj *o = &uv->objs[cur.h.v];
            if (o->child_count <= 0 || (!o->expanded && !keep)) continue;
            /* Collect children in reverse onto DFS stack to preserve document order */
            i32 ch_start = sp;
            for (UnityObjH ch = o->first_child; unity_obj_h_is_valid(ch); ch = uv->objs[ch.v].next_sibling) {
                if (keep && !keep[ch.v]) continue;
                if (sp < NUV_TREE_DFS_CAP) {
                    stk[sp++] = (NuvVisNode){ ch, cur.depth + 1 };
                }
            }
            for (i32 a = ch_start, b = sp - 1; a < b; ++a, --b) {
                NuvVisNode tmp = stk[a];
                stk[a] = stk[b];
                stk[b] = tmp;
            }
        }
    }
    *out_nodes = list;
    *out_cnt = n;
}

static void nuv_draw_detail_card(NoteUi *ui, NoteTab *tab, NoteUnityView *uv, Rect card_r,
                                 i32 f11, i32 f12, f32 z) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 pad = ui_sc(z, NUV_PAD_DP, NUV_PAD_MIN);
    i32 gap = ui_sc(z, NUV_GAP_DP, NUV_GAP_MIN);
    i32 row_h = ui_sc(z, NUV_ROW_H_DP, NUV_ROW_MIN_H);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);

    draw_rect_fill(c, card_r, th->bar_bg);
    draw_rect_fill(c, rect_get_top(card_r, 1), th->bar_border);
    if (unity_obj_h_is_nil(uv->selected_obj) || (i32)uv->selected_obj.v > uv->obj_count) return;

    const UnitySceneObj *go = &uv->objs[uv->selected_obj.v];
    Rect inner = rect_pad_xy(card_r, pad, gap);
    Rect hdr = rect_cut_top(&inner, i32_max(row_h, fm12.line_height + 2));

    char tbuf[NUV_TITLE_CAP];
    const char *nm = go->name[0] ? go->name : "(unnamed GameObject)";
    const char *tag = go->tag[0] ? go->tag : "Untagged";
    cstr_fmt(tbuf, NUV_TITLE_CAP, "%s  \xC2\xB7  Tag: %s  \xC2\xB7  Layer: %d", nm, tag, go->layer);
    i32 jw = os_text_width(OS_FONT_REGULAR, f11, STR("YAML")) + NUV_BTN_PAD_X * 2;
    Rect jbtn = rect_cut_right(&hdr, jw);
    if (nuv_draw_inline_action(ui, jbtn, STR("YAML"), f11, 0)) {
        nuv_jump_editor_line(ui, tab, go->line_no);
    }
    char ell[NUV_TITLE_CAP];
    Str title = ui_ellipsize_text(str_from_cstr(tbuf), OS_FONT_BOLD, f12,
                                  i32_max(1, hdr.w - gap), ell, NUV_TITLE_CAP);
    draw_text(c, OS_FONT_BOLD, f12, hdr.x, hdr.y + (hdr.h - fm12.line_height) / 2, title, th->text);

    Rect tf_r = rect_cut_top(&inner, fm11.line_height + gap);
    char tfbuf[NUV_LABEL_CAP];
    cstr_fmt(tfbuf, NUV_LABEL_CAP, "Pos (%.2f, %.2f, %.2f)  Scale (%.2f, %.2f, %.2f)",
             (f64)go->pos[0], (f64)go->pos[1], (f64)go->pos[2],
             (f64)go->scale[0], (f64)go->scale[1], (f64)go->scale[2]);
    Str tfs = ui_ellipsize_text(str_from_cstr(tfbuf), OS_FONT_MONO, f11,
                                i32_max(1, tf_r.w), ell, NUV_TITLE_CAP);
    draw_text(c, OS_FONT_MONO, f11, tf_r.x, tf_r.y, tfs, th->muted_text);

    if (inner.h < fm11.line_height) return;
    i32 content_h = go->comp_count * row_h;
    nuv_handle_scroll(ui, inner, &uv->detail_scroll_y, content_h);
    canvas_push_clip(c, inner);

    i32 y = inner.y - uv->detail_scroll_y;
    for (i32 ci = go->comp_first; ci != IDX_NONE; ci = uv->comps[ci].next_idx) {
        if (y + row_h >= inner.y && y < inner.y + inner.h) {
            const UnitySceneObj *cp = &uv->objs[uv->comps[ci].comp_obj.v];
            Rect rr = rect_make(inner.x, y, inner.w, row_h - 2);
            Rect jb = rect_cut_right(&rr, jw);
            if (nuv_draw_inline_action(ui, jb, STR("YAML"), f11, 0)) {
                nuv_jump_editor_line(ui, tab, cp->line_no);
            }
            if (cp->asset_guid[0]) {
                (void)rect_cut_right(&rr, gap);
                i32 ow = os_text_width(OS_FONT_BOLD, f11, STR("Open")) + NUV_BTN_PAD_X * 2;
                Rect ob = rect_cut_right(&rr, ow);
                if (nuv_draw_inline_action(ui, ob, STR("Open"), f11, 1)) {
                    nuv_open_asset_guid(ui, tab, str_from_cstr(cp->asset_guid));
                }
            }
            char cbuf[NUV_NAME_CAP];
            Str clbl = nuv_comp_display_label(ui->app, tab, cp, cbuf, NUV_NAME_CAP);
            char cl_full[NUV_LABEL_CAP];
            if (cp->class_id == NUV_CID_MONOBEHAV && cp->asset_guid[0]) {
                cstr_fmt(cl_full, NUV_LABEL_CAP, "MonoBehaviour \xC2\xB7 %.*s", (i32)clbl.len, clbl.cdata);
            } else {
                cstr_copy(cl_full, NUV_LABEL_CAP, clbl);
            }
            Str cs = ui_ellipsize_text(str_from_cstr(cl_full), OS_FONT_REGULAR, f11,
                                       i32_max(1, rr.w - gap), ell, NUV_TITLE_CAP);
            draw_text(c, OS_FONT_REGULAR, f11, rr.x, rr.y + (rr.h - fm11.line_height) / 2, cs, th->text);
        }
        y += row_h;
    }
    canvas_pop_clip(c);
}

static void nuv_draw_hierarchy_body(NoteUi *ui, NoteTab *tab, NoteUnityView *uv, Rect body_r,
                                    i32 f11, i32 f12, f32 z) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    i32 pad = ui_sc(z, NUV_PAD_DP, NUV_PAD_MIN);
    i32 gap = ui_sc(z, NUV_GAP_DP, NUV_GAP_MIN);
    i32 row_h = ui_sc(z, NUV_ROW_H_DP, NUV_ROW_MIN_H);
    i32 indent_px = ui_sc(z, NUV_INDENT_DP, NUV_INDENT_MIN);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    Rect detail_r = {0};
    Rect tree_r = body_r;
    if (unity_obj_h_is_valid(uv->selected_obj) && body_r.h >= NUV_DETAIL_MIN_H * 2) {
        i32 dh = i32_clamp(NUV_DETAIL_MIN_H, (i32)((f32)body_r.h * NUV_DETAIL_RATIO), NUV_DETAIL_MAX_H);
        detail_r = rect_cut_bottom(&tree_r, dh);
    }

    ArenaTemp sc = scratch_begin(0, 0);
    Str q = textbox_str(&uv->filter_box);
    NuvVisNode *nodes = 0;
    i32 ncount = 0;
    nuv_collect_visible_tree(ui->app, tab, uv, q, sc.arena, &nodes, &ncount);

    nuv_handle_scroll(ui, tree_r, &uv->scroll_y, ncount * row_h + pad * 2);
    canvas_push_clip(c, tree_r);

    if (ncount == 0) {
        Str msg = (q.len > 0) ? STR("No matching GameObjects") : STR("No GameObjects found");
        draw_text(c, OS_FONT_REGULAR, f12, tree_r.x + pad, tree_r.y + pad, msg, th->muted_text);
    }

    i32 y = tree_r.y + pad - uv->scroll_y;
    for (i32 i = 0; i < ncount; ++i) {
        if (y + row_h >= tree_r.y && y < tree_r.y + tree_r.h) {
            UnityObjH h = nodes[i].h;
            UnitySceneObj *o = &uv->objs[h.v];
            Rect rr = rect_make(tree_r.x, y, tree_r.w, row_h);
            b32 sel = unity_obj_h_eq(uv->selected_obj, h);
            b32 hov = ui->f.allow_input && ui_region_contains(rr, inp->mouse_x, inp->mouse_y) &&
                      ui_region_contains(tree_r, inp->mouse_x, inp->mouse_y);
            if (sel) {
                draw_rect_fill(c, rr, th->sel_bg);
                draw_rect_fill(c, rect_get_left(rr, NUV_SEL_BAR_W), th->accent_bg);
            } else if (hov) {
                draw_rect_fill(c, rr, th->hover_bg);
            }

            i32 x = tree_r.x + pad + nodes[i].depth * indent_px;
            Rect chev_r = rect_make(x, y, indent_px, row_h);
            b32 chev_click = 0;
            if (o->child_count > 0) {
                nuv_draw_chevron(c, chev_r, o->expanded, th->muted_text, NUV_CHEV_MIN);
                if (hov && ui_region_contains(chev_r, inp->mouse_x, inp->mouse_y) &&
                    inp->btn_pressed[OS_MBTN_LEFT]) {
                    o->expanded = o->expanded ? 0 : 1;
                    chev_click = 1;
                    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
                }
            }
            x += indent_px + 2;

            Color dot_col = o->is_active ? th->accent_bg : th->muted_text;
            draw_rect_fill(c, rect_make(x, y + (row_h - NUV_DOT_SIZE) / 2, NUV_DOT_SIZE, NUV_DOT_SIZE), dot_col);
            x += NUV_DOT_SIZE + gap;

            /* Inline component pills on the right */
            i32 right_x = tree_r.x + tree_r.w - pad;
            i32 pills = 0;
            char cbuf[NUV_NAME_CAP];
            for (i32 ci = o->comp_first; ci != IDX_NONE && pills < NUV_MAX_INLINE_COMP; ci = uv->comps[ci].next_idx) {
                const UnitySceneObj *cp = &uv->objs[uv->comps[ci].comp_obj.v];
                if (cp->class_id == NUV_CID_TRANSFORM || cp->class_id == NUV_CID_RECTTF) continue;
                Str cl = nuv_comp_display_label(ui->app, tab, cp, cbuf, NUV_NAME_CAP);
                if (cl.len <= 0) continue;
                i32 pw = os_text_width(OS_FONT_REGULAR, f11, cl) + NUV_PILL_PAD_X * 2;
                if (right_x - pw <= x + indent_px * 2) break;
                Rect pr = rect_make(right_x - pw, y + (row_h - (fm11.line_height + 2)) / 2,
                                    pw, fm11.line_height + 2);
                draw_rect_fill(c, pr, rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NUV_PILL_ALPHA));
                draw_text(c, OS_FONT_REGULAR, f11, pr.x + NUV_PILL_PAD_X, pr.y + 1, cl, th->muted_text);
                right_x -= pw + gap;
                pills++;
            }

            char lbl[NUV_LABEL_CAP];
            const char *nm = o->name[0] ? o->name : "(unnamed)";
            if (o->child_count > 0) cstr_fmt(lbl, NUV_LABEL_CAP, "%s [%d]", nm, o->child_count);
            else cstr_copy_cstr(lbl, NUV_LABEL_CAP, nm);
            char ell[NUV_LABEL_CAP];
            OS_FontStyle nfst = sel ? OS_FONT_BOLD : OS_FONT_REGULAR;
            Str disp = ui_ellipsize_text(str_from_cstr(lbl), nfst, f12,
                                         i32_max(1, right_x - x - gap), ell, NUV_LABEL_CAP);
            draw_text(c, nfst, f12, x, y + (row_h - fm12.line_height) / 2, disp,
                      o->is_active ? th->text : th->muted_text);

            if (hov) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (!chev_click && inp->btn_pressed[OS_MBTN_LEFT]) {
                    uv->selected_obj = h;
                    uv->detail_scroll_y = 0;
                    nuv_jump_editor_line(ui, tab, o->line_no);
                }
            }
        }
        y += row_h;
    }

    canvas_pop_clip(c);
    scratch_end(sc);

    if (detail_r.h > 0) {
        nuv_draw_detail_card(ui, tab, uv, detail_r, f11, f12, z);
    }
}

/* ---- Mode B: Unity .mat Material Visual Preview ---- */

static u8 nuv_f01_to_u8(f32 v) {
    return (u8)(f32_clamp(0.0f, v, 1.0f) * (f32)NUV_BYTE_MAX + 0.5f);
}

static void nuv_draw_checker_swatch(SwCanvas *c, Rect r, const f32 rgba_v[NUV_VEC4_N], Color border) {
    u8 sr = nuv_f01_to_u8(rgba_v[0]);
    u8 sg = nuv_f01_to_u8(rgba_v[1]);
    u8 sb = nuv_f01_to_u8(rgba_v[2]);
    u8 sa = nuv_f01_to_u8(rgba_v[NUV_VEC3_N]);
    for (i32 cy = 0; cy < r.h; cy += NUV_CHECK_CELL) {
        for (i32 cx = 0; cx < r.w; cx += NUV_CHECK_CELL) {
            b32 alt = (((cx / NUV_CHECK_CELL) + (cy / NUV_CHECK_CELL)) & 1) ? 1 : 0;
            u8 bg = alt ? (u8)NUV_CHECK_DARK : (u8)NUV_CHECK_LIGHT;
            i32 cw = i32_min(NUV_CHECK_CELL, r.w - cx);
            i32 ch = i32_min(NUV_CHECK_CELL, r.h - cy);
            draw_rect_fill(c, rect_make(r.x + cx, r.y + cy, cw, ch), rgba(bg, bg, bg, NUV_BYTE_MAX));
        }
    }
    draw_rect_fill(c, r, rgba(sr, sg, sb, sa));
    draw_rect_outline(c, r, border, 1);
}

static void nuv_draw_material_body(NoteUi *ui, NoteTab *tab, NoteUnityView *uv, Rect body_r,
                                   i32 f11, i32 f12, f32 z) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    const UnityMatData *mat = uv->mat;
    if (!mat) return;

    i32 pad = ui_sc(z, NUV_PAD_DP, NUV_PAD_MIN);
    i32 gap = ui_sc(z, NUV_GAP_DP, NUV_GAP_MIN);
    i32 row_h = ui_sc(z, NUV_ROW_H_DP, NUV_ROW_MIN_H);
    i32 card_h = ui_sc(z, NUV_CARD_H_DP, NUV_CARD_MIN_H);
    i32 sw_sz = ui_sc(z, NUV_SWATCH_DP, NUV_SWATCH_MIN);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);

    i32 est_h = pad * 2 + row_h * NUV_MAT_HDR_ROWS + mat->color_count * (card_h + gap) +
                mat->float_count * (row_h + 2) + mat->tex_count * (row_h * 2 + gap);
    nuv_handle_scroll(ui, body_r, &uv->scroll_y, est_h);
    canvas_push_clip(c, body_r);

    i32 x = body_r.x + pad;
    i32 w = i32_max(1, body_r.w - pad * 2);
    i32 y = body_r.y + pad - uv->scroll_y;
    char buf[NUV_LABEL_CAP];
    char ell[NUV_LABEL_CAP];

    /* Shader & Queue summary row */
    if (mat->shader_guid[0]) {
        char rel[NUM_REL_CAP];
        b32 found = note_unity_meta_lookup_guid(ui->app, tab, str_from_cstr(mat->shader_guid),
                                                rel, NUM_REL_CAP, 0, 0, 0);
        Rect sr = rect_make(x, y, w, row_h);
        if (found) {
            i32 ow = os_text_width(OS_FONT_BOLD, f11, STR("Open Shader")) + NUV_BTN_PAD_X * 2;
            Rect ob = rect_cut_right(&sr, ow);
            if (nuv_draw_inline_action(ui, ob, STR("Open Shader"), f11, 1)) {
                nuv_open_asset_guid(ui, tab, str_from_cstr(mat->shader_guid));
            }
            cstr_fmt(buf, NUV_LABEL_CAP, "Shader: %s", rel);
        } else {
            cstr_fmt(buf, NUV_LABEL_CAP, "Shader GUID: %s", mat->shader_guid);
        }
        Str s = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_REGULAR, f12, i32_max(1, sr.w - gap), ell, NUV_LABEL_CAP);
        draw_text(c, OS_FONT_REGULAR, f12, sr.x, sr.y + (sr.h - fm12.line_height) / 2, s, th->text);
        y += row_h + 2;
    }
    if (mat->render_queue >= 0 || mat->keywords[0]) {
        cstr_fmt(buf, NUV_LABEL_CAP, "Queue: %d%s%s", mat->render_queue,
                 mat->keywords[0] ? "  \xC2\xB7  Keywords: " : "", mat->keywords);
        Str s = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_MONO, f11, w, ell, NUV_LABEL_CAP);
        draw_text(c, OS_FONT_MONO, f11, x, y, s, th->muted_text);
        y += fm11.line_height + gap * 2;
    }

    /* Color Swatches */
    if (mat->color_count > 0) {
        draw_text(c, OS_FONT_BOLD, f12, x, y, STR("Colors"), th->text);
        y += fm12.line_height + gap;
        for (i32 i = 0; i < mat->color_count; ++i) {
            const UnityMatColor *mc = &mat->colors[i];
            Rect cr = rect_make(x, y, w, card_h);
            if (cr.y + cr.h >= body_r.y && cr.y < body_r.y + body_r.h) {
                b32 hov = ui->f.allow_input && ui_region_contains(cr, inp->mouse_x, inp->mouse_y) &&
                          ui_region_contains(body_r, inp->mouse_x, inp->mouse_y);
                draw_rect_fill(c, cr, hov ? th->hover_bg : th->bar_bg);
                draw_rect_outline(c, cr, th->bar_border, 1);
                Rect sw = rect_make(cr.x + gap, cr.y + (cr.h - sw_sz) / 2, sw_sz, sw_sz);
                nuv_draw_checker_swatch(c, sw, mc->rgba, th->bar_border);
                i32 tx = sw.x + sw.w + pad;
                i32 tw = i32_max(1, cr.x + cr.w - tx - gap);
                u8 r8 = nuv_f01_to_u8(mc->rgba[0]);
                u8 g8 = nuv_f01_to_u8(mc->rgba[1]);
                u8 b8 = nuv_f01_to_u8(mc->rgba[2]);
                u8 a8 = nuv_f01_to_u8(mc->rgba[NUV_VEC3_N]);
                cstr_fmt(buf, NUV_LABEL_CAP, "%s   #%02X%02X%02X%02X", mc->name, r8, g8, b8, a8);
                Str l1 = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_BOLD, f12, tw, ell, NUV_LABEL_CAP);
                draw_text(c, OS_FONT_BOLD, f12, tx, cr.y + gap + 2, l1, th->text);
                cstr_fmt(buf, NUV_LABEL_CAP, "rgba(%.3f, %.3f, %.3f, %.3f)",
                         (f64)mc->rgba[0], (f64)mc->rgba[1], (f64)mc->rgba[2], (f64)mc->rgba[NUV_VEC3_N]);
                Str l2 = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_MONO, f11, tw, ell, NUV_LABEL_CAP);
                draw_text(c, OS_FONT_MONO, f11, tx, cr.y + gap + fm12.line_height + NUV_LINE_GAP, l2, th->muted_text);
                if (hov) {
                    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                    if (inp->btn_pressed[OS_MBTN_LEFT]) nuv_jump_editor_line(ui, tab, mc->line_no);
                }
            }
            y += card_h + gap;
        }
        y += gap;
    }

    /* Float / Range Properties */
    if (mat->float_count > 0) {
        draw_text(c, OS_FONT_BOLD, f12, x, y, STR("Float Properties"), th->text);
        y += fm12.line_height + gap;
        for (i32 i = 0; i < mat->float_count; ++i) {
            const UnityMatFloat *mf = &mat->floats[i];
            Rect rr = rect_make(x, y, w, row_h);
            if (rr.y + rr.h >= body_r.y && rr.y < body_r.y + body_r.h) {
                b32 hov = ui->f.allow_input && ui_region_contains(rr, inp->mouse_x, inp->mouse_y) &&
                          ui_region_contains(body_r, inp->mouse_x, inp->mouse_y);
                if (hov) draw_rect_fill(c, rr, th->hover_bg);
                cstr_fmt(buf, NUV_LABEL_CAP, "%.3f", (f64)mf->val);
                i32 vw = os_text_width(OS_FONT_MONO, f11, str_from_cstr(buf)) + gap;
                i32 mw = i32_min(NUV_METER_W_MAX, w / NUV_METER_DIV);
                Rect vr = rect_cut_right(&rr, vw);
                Rect mr = rect_cut_right(&rr, mw);
                draw_text(c, OS_FONT_MONO, f11, vr.x + gap / 2, vr.y + (vr.h - fm11.line_height) / 2,
                          str_from_cstr(buf), th->text);
                Rect bar = rect_make(mr.x, mr.y + (mr.h - NUV_METER_MIN_H) / 2, i32_max(NUV_METER_MIN_W, mr.w - gap), NUV_METER_MIN_H);
                draw_rect_fill(c, bar, th->bar_bg);
                f32 frac = f32_clamp(0.0f, mf->val, 1.0f);
                i32 fw = (i32)((f32)bar.w * frac + 0.5f);
                if (fw > 0) draw_rect_fill(c, rect_make(bar.x, bar.y, fw, bar.h), th->accent_bg);
                draw_rect_outline(c, bar, th->bar_border, 1);
                Str nm = ui_ellipsize_text(str_from_cstr(mf->name), OS_FONT_REGULAR, f11,
                                           i32_max(1, rr.w - gap), ell, NUV_LABEL_CAP);
                draw_text(c, OS_FONT_REGULAR, f11, rr.x, rr.y + (rr.h - fm11.line_height) / 2, nm, th->text);
                if (hov) {
                    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                    if (inp->btn_pressed[OS_MBTN_LEFT]) nuv_jump_editor_line(ui, tab, mf->line_no);
                }
            }
            y += row_h + 2;
        }
        y += gap;
    }

    /* Texture Slots */
    if (mat->tex_count > 0) {
        draw_text(c, OS_FONT_BOLD, f12, x, y, STR("Texture Slots"), th->text);
        y += fm12.line_height + gap;
        for (i32 i = 0; i < mat->tex_count; ++i) {
            const UnityMatTex *mt = &mat->texs[i];
            Rect tr = rect_make(x, y, w, row_h * 2 - NUV_TEX_ROW_TRIM);
            if (tr.y + tr.h >= body_r.y && tr.y < body_r.y + body_r.h) {
                draw_rect_fill(c, tr, th->bar_bg);
                draw_rect_outline(c, tr, th->bar_border, 1);
                Rect top = rect_make(tr.x + gap, tr.y + NUV_TEX_TOP_PAD, i32_max(1, tr.w - gap * 2), row_h - NUV_TEX_ROW_TRIM);
                char rel[NUM_REL_CAP];
                b32 has_meta = (mt->guid[0] && note_unity_meta_lookup_guid(
                    ui->app, tab, str_from_cstr(mt->guid), rel, NUM_REL_CAP, 0, 0, 0)) ? 1 : 0;
                if (has_meta) {
                    i32 ow = os_text_width(OS_FONT_BOLD, f11, STR("Open")) + NUV_BTN_PAD_X * 2;
                    Rect ob = rect_cut_right(&top, ow);
                    if (nuv_draw_inline_action(ui, ob, STR("Open"), f11, 1)) {
                        nuv_open_asset_guid(ui, tab, str_from_cstr(mt->guid));
                    }
                }
                cstr_fmt(buf, NUV_LABEL_CAP, "%s \xC2\xB7 %s", mt->name,
                         has_meta ? rel : (mt->guid[0] ? mt->guid : "(none)"));
                Str l1 = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_BOLD, f11,
                                           i32_max(1, top.w - gap), ell, NUV_LABEL_CAP);
                draw_text(c, OS_FONT_BOLD, f11, top.x, top.y, l1, th->text);
                cstr_fmt(buf, NUV_LABEL_CAP, "Tiling (%.2f, %.2f)  Offset (%.2f, %.2f)",
                         (f64)mt->scale[0], (f64)mt->scale[1], (f64)mt->offset[0], (f64)mt->offset[1]);
                Str l2 = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_MONO, f11,
                                           i32_max(1, tr.w - gap * 2), ell, NUV_LABEL_CAP);
                draw_text(c, OS_FONT_MONO, f11, tr.x + gap, tr.y + row_h - 1, l2, th->muted_text);
            }
            y += row_h * 2 + gap;
        }
    }

    canvas_pop_clip(c);
}

/* ---- Mode C: Generic Unity Asset / ScriptableObject / Animator Inspector ---- */

static void nuv_draw_generic_body(NoteUi *ui, NoteTab *tab, NoteUnityView *uv, Rect body_r,
                                  i32 f11, i32 f12, f32 z) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    i32 pad = ui_sc(z, NUV_PAD_DP, NUV_PAD_MIN);
    i32 gap = ui_sc(z, NUV_GAP_DP, NUV_GAP_MIN);
    i32 row_h = ui_sc(z, NUV_ROW_H_DP, NUV_ROW_MIN_H);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    Str q = textbox_str(&uv->filter_box);

    i32 est_h = pad * 2 + (uv->obj_count + uv->gprop_count) * row_h;
    nuv_handle_scroll(ui, body_r, &uv->scroll_y, est_h);
    canvas_push_clip(c, body_r);

    i32 x = body_r.x + pad;
    i32 w = i32_max(1, body_r.w - pad * 2);
    i32 y = body_r.y + pad - uv->scroll_y;
    char buf[NUV_LABEL_CAP];
    char ell[NUV_LABEL_CAP];

    for (i32 i = 1; i <= uv->obj_count; ++i) {
        UnityObjH h = { (u16)i };
        const UnitySceneObj *o = &uv->objs[i];
        char cbuf[NUV_NAME_CAP];
        Str clbl = nuv_comp_display_label(ui->app, tab, o, cbuf, NUV_NAME_CAP);
        if (q.len > 0 && !str_contains_nocase(clbl, q) &&
            !(o->name[0] && str_contains_nocase(str_from_cstr(o->name), q))) {
            continue;
        }
        Rect rr = rect_make(x, y, w, row_h);
        if (rr.y + rr.h >= body_r.y && rr.y < body_r.y + body_r.h) {
            b32 hov = ui->f.allow_input && ui_region_contains(rr, inp->mouse_x, inp->mouse_y) &&
                      ui_region_contains(body_r, inp->mouse_x, inp->mouse_y);
            draw_rect_fill(c, rr, hov ? th->hover_bg : th->bar_bg);
            if (o->asset_guid[0]) {
                i32 ow = os_text_width(OS_FONT_BOLD, f11, STR("Open")) + NUV_BTN_PAD_X * 2;
                Rect ob = rect_cut_right(&rr, ow);
                if (nuv_draw_inline_action(ui, ob, STR("Open"), f11, 1)) {
                    nuv_open_asset_guid(ui, tab, str_from_cstr(o->asset_guid));
                }
            }
            cstr_fmt(buf, NUV_LABEL_CAP, "%.*s  &%lld%s%s", (i32)clbl.len, clbl.cdata, o->file_id,
                     o->name[0] ? " \xC2\xB7 " : "", o->name);
            Str s = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_BOLD, f12, i32_max(1, rr.w - gap), ell, NUV_LABEL_CAP);
            draw_text(c, OS_FONT_BOLD, f12, rr.x + gap, rr.y + (rr.h - fm12.line_height) / 2, s, th->text);
            if (hov) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (inp->btn_pressed[OS_MBTN_LEFT]) nuv_jump_editor_line(ui, tab, o->line_no);
            }
        }
        y += row_h + 2;

        for (i32 pi = 0; pi < uv->gprop_count; ++pi) {
            const UnityGenericProp *gp = &uv->gprops[pi];
            if (!unity_obj_h_eq(gp->owner_obj, h)) continue;
            Rect pr = rect_make(x + pad, y, i32_max(1, w - pad), row_h - 2);
            if (pr.y + pr.h >= body_r.y && pr.y < body_r.y + body_r.h) {
                b32 hov = ui->f.allow_input && ui_region_contains(pr, inp->mouse_x, inp->mouse_y) &&
                          ui_region_contains(body_r, inp->mouse_x, inp->mouse_y);
                if (hov) draw_rect_fill(c, pr, th->hover_bg);
                cstr_fmt(buf, NUV_LABEL_CAP, "%s: %s", gp->key, gp->val);
                Str s = ui_ellipsize_text(str_from_cstr(buf), OS_FONT_MONO, f11, pr.w, ell, NUV_LABEL_CAP);
                draw_text(c, OS_FONT_MONO, f11, pr.x, pr.y + (pr.h - fm11.line_height) / 2, s, th->muted_text);
                if (hov) {
                    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                    if (inp->btn_pressed[OS_MBTN_LEFT]) nuv_jump_editor_line(ui, tab, gp->line_no);
                }
            }
            y += row_h - 2;
        }
        y += gap;
    }

    canvas_pop_clip(c);
}

/* ---- Main Entrypoint Called by note_views_ext.h ---- */

void note_unity_view_draw_pane(NoteUi *ui, NoteTab *tab, Rect preview_r) {
    if (!ui || !ui->f.c || !ui->th || !tab || preview_r.w <= 0 || preview_r.h <= 0) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app ? ui->app->tw.font_ui_xs : (f32)UI_FONT_PX_MIN);
    i32 f12 = ui_font_px(z, ui->app ? ui->app->tw.font_ui_sm : (f32)UI_FONT_PX_MIN);
    i32 pad = ui_sc(z, NUV_PAD_DP, NUV_PAD_MIN);
    i32 gap = ui_sc(z, NUV_GAP_DP, NUV_GAP_MIN);

    draw_rect_fill(c, preview_r, th->bg);
    NoteUnityView *uv = nuv_ensure_synced(tab);
    if (!uv) return;

    Rect rem = preview_r;
    i32 hdr_h = ui_sc(z, NUV_HDR_H_DP, NUV_HDR_MIN_H);
    if (rem.h > hdr_h) {
        Rect hdr_r = rect_cut_top(&rem, hdr_h);
        note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("unity_vis_hdr"), hdr_r, UI_WF_NONE);
        draw_rect_fill(c, hdr_r, th->bar_bg);
        draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);
        Rect hr = rect_pad_xy(hdr_r, pad, gap / 2);

        if (uv->mode == UVM_HIERARCHY) {
            i32 cw = os_text_width(OS_FONT_REGULAR, f11, STR("Collapse")) + NUV_BTN_PAD_X * 2;
            i32 ew = os_text_width(OS_FONT_REGULAR, f11, STR("Expand")) + NUV_BTN_PAD_X * 2;
            Rect cb = rect_cut_right(&hr, cw);
            (void)rect_cut_right(&hr, gap);
            Rect eb = rect_cut_right(&hr, ew);
            if (ui_button(&ui->f, cb, STR("Collapse"), f11, 1, 0, 0, 0).clicked) {
                for (i32 i = 1; i <= uv->obj_count; ++i) uv->objs[i].expanded = 0;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
            if (ui_button(&ui->f, eb, STR("Expand"), f11, 1, 0, 0, 0).clicked) {
                for (i32 i = 1; i <= uv->obj_count; ++i) uv->objs[i].expanded = 1;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }

        char tbuf[NUV_TITLE_CAP];
        char ell[NUV_TITLE_CAP];
        if (uv->mode == UVM_MATERIAL && uv->mat) {
            cstr_fmt(tbuf, NUV_TITLE_CAP, "Unity Material \xC2\xB7 %s",
                     uv->mat->name[0] ? uv->mat->name : "Material");
        } else if (uv->mode == UVM_HIERARCHY) {
            cstr_fmt(tbuf, NUV_TITLE_CAP, "Unity Hierarchy \xC2\xB7 %d objects", uv->go_count);
        } else {
            cstr_fmt(tbuf, NUV_TITLE_CAP, "Unity Asset \xC2\xB7 %d objects", uv->obj_count);
        }
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
        Str title = ui_ellipsize_text(str_from_cstr(tbuf), OS_FONT_BOLD, f12,
                                      i32_max(1, hr.w - gap), ell, NUV_TITLE_CAP);
        draw_text(c, OS_FONT_BOLD, f12, hr.x, hr.y + (hr.h - fm12.line_height) / 2, title, th->text);
        note_surface_end(c);
    }

    i32 flt_h = ui_sc(z, NUV_FLT_H_DP, NUV_FLT_MIN_H);
    if ((uv->mode == UVM_HIERARCHY || uv->mode == UVM_GENERIC) && rem.h > flt_h + NUV_ROW_MIN_H) {
        Rect flt_r = rect_cut_top(&rem, flt_h);
        note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("unity_vis_filter"), flt_r, UI_WF_NONE);
        draw_rect_fill(c, flt_r, th->bg);
        draw_rect_fill(c, rect_get_bottom(flt_r, 1), th->bar_border);
        Rect tb_r = rect_pad_xy(flt_r, pad, gap / 2);
        if (ui->f.allow_input && ui->f.inp->btn_pressed[OS_MBTN_LEFT]) {
            uv->filter_focused = ui_region_contains(tb_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y) ? 1 : 0;
        }
        if (ui_textbox(&ui->f, tb_r, &uv->filter_box, STR("Filter GameObjects, components..."), uv->filter_focused)) {
            uv->scroll_y = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        note_surface_end(c);
    }

    if (rem.w <= 0 || rem.h <= 0) return;

    UI_VERIFY_SCOPE_BEGIN(c, NOTE_WT_VIS_PREVIEW, UI_WK_INTERACTIVE, STR("vis_preview"),
                          rem, UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP,
                          "app/note_widget_reg.h", __FILE__, __LINE__);
    if (uv->mode == UVM_HIERARCHY) {
        nuv_draw_hierarchy_body(ui, tab, uv, rem, f11, f12, z);
    } else if (uv->mode == UVM_MATERIAL) {
        nuv_draw_material_body(ui, tab, uv, rem, f11, f12, z);
    } else {
        nuv_draw_generic_body(ui, tab, uv, rem, f11, f12, z);
    }
    UI_VERIFY_SCOPE_END(c);
}
