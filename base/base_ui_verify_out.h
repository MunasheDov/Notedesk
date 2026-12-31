#pragma once

/*
 * Widget-Tree Introspection, Violation Formatting & Visual G-Buffer PNG Export.
 * Included by base/base_ui_verify.h when BASE_UI_VERIFY is enabled.
 */

enum {
    UIV_HEAT_LOW         = 4,
    UIV_HEAT_MID         = 8,
    UIV_HEAT_HIGH        = 14,
    UIV_COLOR_HASH_MUL   = 2654435761u,
    UIV_COLOR_MIN_CH     = 64,
    UIV_COLOR_RANGE_CH   = 180,
    UIV_XRGB_ALPHA       = 0xFF000000u,
    UIV_XRGB_BG_DARK     = 0xFF101318u,
    UIV_XRGB_UNOFFICIAL  = 0xFFFF1040u,
    UIV_XRGB_SURFACE_DIM = 0xFF2A3240u,
    UIV_HEAT_C0          = 0xFF10141Cu,
    UIV_HEAT_C1          = 0xFF1D4ED8u,
    UIV_HEAT_C2          = 0xFF16A34Au,
    UIV_HEAT_C3          = 0xFFEAB308u,
    UIV_HEAT_C4          = 0xFFDC2626u,
    UIV_HEAT_C5          = 0xFFFF00FFu,
    UIV_TREE_DUMP_KB     = 256,
};

static inline b32 ui_verify_find_widget(const UiVerify *v, Str query, i32 *out_cx, i32 *out_cy,
                                        UiVRect *out_rect) {
    if (!v || query.len <= 0) return 0;
    for (i32 pass = 0; pass < 2; ++pass) {
        for (i32 i = v->node_count; i >= 1; --i) {
            const UiWidgetNode *nd = &v->nodes[i];
            if (nd->clipped_rect.w <= 0 || nd->clipped_rect.h <= 0) continue;
            Str id_s = str_from_cstr(nd->id);
            b32 hit = (pass == 0) ? str_eq_nocase(id_s, query) : str_contains_nocase(id_s, query);
            if (hit) {
                if (out_cx) *out_cx = nd->clipped_rect.x + nd->clipped_rect.w / 2;
                if (out_cy) *out_cy = nd->clipped_rect.y + nd->clipped_rect.h / 2;
                if (out_rect) *out_rect = nd->clipped_rect;
                return 1;
            }
        }
    }
    return 0;
}

static inline isize ui_verify_format_violation(const UiViolation *vl, char *buf, isize cap) {
    if (!vl || !buf || cap <= 0) return 0;
    return cstr_fmt(buf, cap,
        "UI_VIOLATION frame=%d code=%s layer=%s widget=%s other=%s pixels=%d bbox=%d,%d,%d,%d src=%s:%d detail=%s\n",
        vl->frame, ui_viol_code_name(vl->code), ui_layer_name(vl->layer),
        vl->widget_id, vl->other_id, vl->pixels,
        vl->bbox.x, vl->bbox.y, vl->bbox.w, vl->bbox.h,
        vl->src_file ? vl->src_file : "-", vl->src_line, vl->detail);
}

static inline isize ui_verify_dump_tree(const UiVerify *v, char *buf, isize cap) {
    if (!v || !buf || cap <= 0) return 0;
    StrBuf sb = { (u8 *)buf, cap, 0 };
    sb_fmt(&sb, "WIDGET_TREE frame=%d viewport=%dx%d nodes=%d max_overdraw=%d violations=%d\n",
           v->frames_checked, v->w, v->h, v->node_count, v->last_frame_max_overdraw, v->frame_violations);
    for (i32 i = 1; i <= v->node_count; ++i) {
        const UiWidgetNode *nd = &v->nodes[i];
        i32 depth = 0;
        i32 cur = nd->parent_idx;
        while (cur > 0 && cur <= v->node_count && depth < UIV_MAX_SCOPE_DEPTH) {
            depth++;
            cur = v->nodes[cur].parent_idx;
        }
        for (i32 d = 0; d < depth; ++d) sb_cstr(&sb, "  ");
        sb_fmt(&sb, "[%d] %s %s \"%s\" rect=(%d,%d,%d,%d) vis=%d/%d src=%s:%d\n",
               i, ui_kind_name(nd->kind), ui_layer_name(nd->layer), nd->id,
               nd->rect.x, nd->rect.y, nd->rect.w, nd->rect.h,
               nd->visible_px, nd->expected_px,
               nd->src_file ? nd->src_file : "-", nd->src_line);
    }
    return sb.len;
}

static inline u32 uiv_slot_color(const UiVerify *v, u32 packed) {
    UiPixClass cls = (UiPixClass)((packed >> UIV_PCLS_SHIFT) & UIV_PCLS_MASK);
    i32 slot = (i32)((packed >> UIV_SLOT_SHIFT) & UIV_SLOT_MASK);
    if (cls == UI_PCLS_EMPTY) return UIV_XRGB_BG_DARK;
    if (cls == UI_PCLS_UNOFFICIAL) return UIV_XRGB_UNOFFICIAL;
    if (cls == UI_PCLS_SURFACE) return UIV_XRGB_SURFACE_DIM;
    u32 h = (u32)slot * UIV_COLOR_HASH_MUL;
    if (slot > 0 && slot <= v->node_count) h ^= (u32)v->nodes[slot].id_hash;
    u32 r = (u32)UIV_COLOR_MIN_CH + ((h >> PNG_SHIFT_16) % (u32)UIV_COLOR_RANGE_CH);
    u32 g = (u32)UIV_COLOR_MIN_CH + ((h >> PNG_SHIFT_8)  % (u32)UIV_COLOR_RANGE_CH);
    u32 b = (u32)UIV_COLOR_MIN_CH + (h % (u32)UIV_COLOR_RANGE_CH);
    return UIV_XRGB_ALPHA | (r << PNG_SHIFT_16) | (g << PNG_SHIFT_8) | b;
}

static inline u32 uiv_overdraw_color(u8 od) {
    if (od == 0u) return UIV_HEAT_C0;
    if (od <= 1u) return UIV_HEAT_C1;
    if (od <= (u8)UIV_HEAT_LOW) return UIV_HEAT_C2;
    if (od <= (u8)UIV_HEAT_MID) return UIV_HEAT_C3;
    if (od <= (u8)UIV_HEAT_HIGH) return UIV_HEAT_C4;
    return UIV_HEAT_C5;
}

static inline b32 ui_verify_dump_debug_bundle(const UiVerify *v, const u32 *fb_pixels,
                                              const char *dir, const char *prefix) {
    if (!v || !dir || !dir[0] || !prefix || !prefix[0] || v->w <= 0 || v->h <= 0) return 0;
    os_fs_mkdir_p(dir);
    char path[PATH_CAP];
    b32 ok = 1;

    if (fb_pixels) {
        cstr_fmt(path, (isize)sizeof(path), "%s/%s_frame.png", dir, prefix);
        ok &= png_write_xrgb_file(path, fb_pixels, v->w, v->h);
    }

    usize npix = (usize)v->w * (usize)v->h;
    u32 *tmp = (u32 *)os_mem_alloc(npix * sizeof(u32));
    if (tmp && v->id_buf && v->overdraw_buf) {
        for (usize i = 0; i < npix; ++i) tmp[i] = uiv_slot_color(v, v->id_buf[i]);
        cstr_fmt(path, (isize)sizeof(path), "%s/%s_widgets.png", dir, prefix);
        ok &= png_write_xrgb_file(path, tmp, v->w, v->h);

        for (usize i = 0; i < npix; ++i) tmp[i] = uiv_overdraw_color(v->overdraw_buf[i]);
        cstr_fmt(path, (isize)sizeof(path), "%s/%s_overdraw.png", dir, prefix);
        ok &= png_write_xrgb_file(path, tmp, v->w, v->h);
    }
    os_mem_free(tmp);

    isize tcap = KB(UIV_TREE_DUMP_KB);
    char *tbuf = (char *)os_mem_alloc((usize)tcap);
    if (tbuf) {
        isize tlen = ui_verify_dump_tree(v, tbuf, tcap);
        cstr_fmt(path, (isize)sizeof(path), "%s/%s_tree.txt", dir, prefix);
        ok &= os_fs_write_file_atomic(path, (const u8 *)tbuf, tlen);
        os_mem_free(tbuf);
    }
    return ok;
}
