#pragma once

/*
 * app/note_svg_ui.h — SVG Preview Sub-Bar, Pan/Zoom Input, Background Dropdown & Custom Color Picker.
 *
 * Included by app/note_vis_preview.h right after NoteVisPreview is defined.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

enum {
    NVP_SVG_BG_COUNT     = 5,
    NVP_SVG_SWATCH_COLS  = 8,
    NVP_SVG_SWATCH_ROWS  = 2,
    NVP_SVG_SWATCH_COUNT = 16,
    NVP_SVG_SWATCH_MIN   = 18,
    NVP_SVG_SWATCH_GAP   = 4,
    NVP_SVG_SWATCH_PAD   = 2,
    NVP_SVG_PICK_MIN_W   = 212,
    NVP_SVG_PICK_PAD_MIN = 8,
    NVP_SVG_SL_MIN_H     = 18,
    NVP_SVG_HEX_MIN_H    = 22,
    NVP_SVG_LBL_MIN_W    = 14,
    NVP_SVG_VAL_MIN_W    = 26,
    NVP_SVG_HDR_MIN_H    = 20,
    NVP_SVG_BADGE_SW_MIN = 14,
    NVP_SVG_CHECK_SM     = 5,
    NVP_SVG_PCT_MIN      = 1,
    NVP_SVG_PCT_MAX      = 99999,
    NVP_SVG_HEX_CAP      = 16,
    NVP_SVG_SLIDER_CH    = 3,
    NVP_SVG_DEF_CUSTOM   = 0x2B303Cu,
    NVP_SVG_CH_MAX       = 255,
    NVP_SVG_HEX_SHORT    = 3,
    NVP_SVG_HEX_FULL     = 6,
    NVP_SVG_HEX_ALPHA    = 10,
    NVP_SVG_NIB_SCALE    = 17,
    NVP_SVG_NIB_SHIFT    = 4,
    NVP_SVG_BYTE_MASK    = 0xFFu,
    NVP_SVG_SW_INNER_DK  = 96,
    NVP_SVG_SW_INNER_LT  = 56,
    NVP_SVG_SW_AUTO_A    = 148,
    NVP_SVG_SW_DIAG_PAD  = 2,
};

static const f32 NVP_SVG_PICK_W_DP   = 236.0f;
static const f32 NVP_SVG_PICK_PAD_DP = 10.0f;
static const f32 NVP_SVG_SWATCH_DP   = 22.0f;
static const f32 NVP_SVG_SL_H_DP     = 20.0f;
static const f32 NVP_SVG_HEX_H_DP    = 24.0f;
static const f32 NVP_SVG_LBL_W_DP    = 16.0f;
static const f32 NVP_SVG_VAL_W_DP    = 28.0f;
static const f32 NVP_SVG_HDR_H_DP    = 20.0f;
static const f32 NVP_SVG_BADGE_SW_DP = 16.0f;
static const f32 NVP_SVG_ZOOM_STEP   = 1.25f;
static const f32 NVP_SVG_WHEEL_K     = 0.14f;
static const f32 NVP_SVG_FIT_EPS     = 0.005f;
static const f32 NVP_SVG_ONE_EPS     = 0.015f;
static const f32 NVP_SVG_PAN_EPS     = 0.5f;
static const f32 NVP_SVG_PCT_SCALE   = 100.0f;
static const f64 NVP_SVG_DBLCLK_SEC  = 0.35;

static const char *const kNvpSvgBgNames[NVP_SVG_BG_COUNT] = {
    "SVG / Auto",
    "Alpha Tiles",
    "White",
    "Dark",
    "Custom\xE2\x80\xA6",
};

static const char *const kNvpSvgBgShort[NVP_SVG_BG_COUNT] = {
    "Auto",
    "Alpha",
    "White",
    "Dark",
    "Custom",
};

static const u32 kNvpSvgSwatches[NVP_SVG_SWATCH_COUNT] = {
    0xFFFFFFu, 0xF3F4F6u, 0xD1D5DBu, 0x9CA3AFu, 0x4B5563u, 0x252932u, 0x181A20u, 0x000000u,
    0xFFFBEBu, 0xFEF2F2u, 0xEFF6FFu, 0xECFDF5u, 0x1E293Bu, 0x0F172Au, 0x00FF00u, 0xFF00FFu,
};

static const char *const kNvpSvgChLabels[NVP_SVG_SLIDER_CH] = { "R", "G", "B" };

static inline void nvp_svg_fmt_hex(u32 rgb, char *out, isize cap) {
    u32 r = (rgb >> SVG_RGB_SHIFT_R) & NVP_SVG_BYTE_MASK;
    u32 g = (rgb >> SVG_RGB_SHIFT_G) & NVP_SVG_BYTE_MASK;
    u32 b = rgb & NVP_SVG_BYTE_MASK;
    cstr_fmt(out, cap, "#%02X%02X%02X", (u32)r, (u32)g, (u32)b);
}

static inline i32 nvp_svg_hex_val(u8 ch) {
    if (ch >= '0' && ch <= '9') return (i32)(ch - '0');
    if (ch >= 'a' && ch <= 'f') return (i32)(ch - 'a') + NVP_SVG_HEX_ALPHA;
    if (ch >= 'A' && ch <= 'F') return (i32)(ch - 'A') + NVP_SVG_HEX_ALPHA;
    return -1;
}

static inline b32 nvp_svg_parse_hex(Str raw, u32 *out_rgb) {
    Str s = str_trim(raw);
    if (s.len > 0 && s.data[0] == '#') s = str_slice(s, 1, s.len);
    if (s.len == NVP_SVG_HEX_SHORT) {
        i32 r = nvp_svg_hex_val(s.data[0]);
        i32 g = nvp_svg_hex_val(s.data[1]);
        i32 b = nvp_svg_hex_val(s.data[2]);
        if (r < 0 || g < 0 || b < 0) return 0;
        *out_rgb = ((u32)(r * NVP_SVG_NIB_SCALE) << SVG_RGB_SHIFT_R) |
                   ((u32)(g * NVP_SVG_NIB_SCALE) << SVG_RGB_SHIFT_G) |
                   (u32)(b * NVP_SVG_NIB_SCALE);
        return 1;
    }
    if (s.len == NVP_SVG_HEX_FULL) {
        u32 v = 0u;
        for (isize i = 0; i < NVP_SVG_HEX_FULL; ++i) {
            i32 d = nvp_svg_hex_val(s.data[i]);
            if (d < 0) return 0;
            v = (v << NVP_SVG_NIB_SHIFT) | (u32)d;
        }
        *out_rgb = v;
        return 1;
    }
    return 0;
}

static inline void nvp_svg_sync_hex_box(NoteVisPreview *vp) {
    char hbuf[NVP_SVG_HEX_CAP];
    nvp_svg_fmt_hex(vp->svg_custom_bg_rgb, hbuf, NVP_SVG_HEX_CAP);
    textbox_set(&vp->svg_hex_box, str_from_cstr(hbuf));
}

static inline void nvp_svg_fit(NoteVisPreview *vp) {
    vp->svg_zoom = 1.0f;
    vp->svg_pan_x = 0.0f;
    vp->svg_pan_y = 0.0f;
}

static inline void nvp_svg_one_to_one(NoteVisPreview *vp) {
    f32 fs = (vp->svg_fit_scale > VIS_EPS) ? vp->svg_fit_scale : 1.0f;
    vp->svg_zoom = f32_clamp(SVG_ZOOM_MIN, 1.0f / fs, SVG_ZOOM_MAX);
    vp->svg_pan_x = 0.0f;
    vp->svg_pan_y = 0.0f;
}

static inline void nvp_svg_zoom_center(NoteVisPreview *vp, f32 new_zoom) {
    f32 old_z = (vp->svg_zoom > VIS_EPS) ? vp->svg_zoom : 1.0f;
    f32 nz = f32_clamp(SVG_ZOOM_MIN, new_zoom, SVG_ZOOM_MAX);
    if (f32_abs(nz - old_z) < VIS_EPS) return;
    f32 ratio = nz / old_z;
    vp->svg_pan_x *= ratio;
    vp->svg_pan_y *= ratio;
    vp->svg_zoom = nz;
}

static inline void nvp_svg_zoom_at(NoteVisPreview *vp, f32 new_zoom, Rect body_r,
                                   i32 rw, i32 rh, i32 mx, i32 my) {
    f32 old_z = (vp->svg_zoom > VIS_EPS) ? vp->svg_zoom : 1.0f;
    f32 nz = f32_clamp(SVG_ZOOM_MIN, new_zoom, SVG_ZOOM_MAX);
    if (f32_abs(nz - old_z) < VIS_EPS) return;
    if (body_r.w > 0 && body_r.h > 0 && rw > 0 && rh > 0) {
        f32 sx = (f32)rw / (f32)body_r.w;
        f32 sy = (f32)rh / (f32)body_r.h;
        f32 cx = (f32)(mx - body_r.x) * sx - (f32)rw * VIS_ROUND_HALF;
        f32 cy = (f32)(my - body_r.y) * sy - (f32)rh * VIS_ROUND_HALF;
        f32 ratio = nz / old_z;
        vp->svg_pan_x = cx - (cx - vp->svg_pan_x) * ratio;
        vp->svg_pan_y = cy - (cy - vp->svg_pan_y) * ratio;
    }
    vp->svg_zoom = nz;
}

static inline b32 nvp_svg_handle_input(NoteVisPreview *vp, const OS_Input *inp, Rect body_r,
                                       i32 rw, i32 rh, b32 allow_input, b32 in_body,
                                       b32 allow_keys, f64 now_sec, OS_Cursor *out_cursor) {
    if (!vp || !inp) return 0;
    if (!allow_input) {
        vp->svg_dragging = 0;
        return 0;
    }
    b32 changed = 0;
    if (in_body && (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE])) {
        if (inp->btn_pressed[OS_MBTN_LEFT] && vp->svg_last_click_t > 0.0 &&
            (now_sec - vp->svg_last_click_t) <= NVP_SVG_DBLCLK_SEC) {
            nvp_svg_fit(vp);
            vp->svg_dragging = 0;
            vp->svg_last_click_t = 0.0;
            changed = 1;
        } else {
            vp->svg_dragging = 1;
            vp->svg_drag_btn = inp->btn_pressed[OS_MBTN_LEFT] ? OS_MBTN_LEFT : OS_MBTN_MIDDLE;
            vp->svg_drag_x = inp->mouse_x;
            vp->svg_drag_y = inp->mouse_y;
            if (inp->btn_pressed[OS_MBTN_LEFT]) vp->svg_last_click_t = now_sec;
        }
    }
    if (vp->svg_dragging) {
        if (vp->svg_drag_btn >= OS_MBTN_COUNT || !inp->btn_down[vp->svg_drag_btn]) {
            vp->svg_dragging = 0;
        } else {
            i32 dx = inp->mouse_x - vp->svg_drag_x;
            i32 dy = inp->mouse_y - vp->svg_drag_y;
            vp->svg_drag_x = inp->mouse_x;
            vp->svg_drag_y = inp->mouse_y;
            if ((dx != 0 || dy != 0) && body_r.w > 0 && body_r.h > 0 && rw > 0 && rh > 0) {
                vp->svg_pan_x += (f32)dx * ((f32)rw / (f32)body_r.w);
                vp->svg_pan_y += (f32)dy * ((f32)rh / (f32)body_r.h);
                changed = 1;
            }
            if (out_cursor) *out_cursor = OS_CURSOR_HAND;
        }
    } else if (in_body && out_cursor) {
        *out_cursor = OS_CURSOR_HAND;
    }

    if (in_body && ui_wheel_has_y(inp)) {
        /* scroll_y < 0 = wheel up = zoom in */
        f32 mult = f32_clamp(VIS_ROUND_HALF, 1.0f - inp->scroll_y * NVP_SVG_WHEEL_K, VIS_TWO);
        nvp_svg_zoom_at(vp, vp->svg_zoom * mult, body_r, rw, rh, inp->mouse_x, inp->mouse_y);
        changed = 1;
    }

    if (allow_keys) {
        i32 cx = body_r.x + body_r.w / 2;
        i32 cy = body_r.y + body_r.h / 2;
        b32 handled_zoom_key = 0;
        for (isize i = 0; i < inp->key_count; ++i) {
            if ((inp->keys[i].mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_F) {
                nvp_svg_fit(vp);
                changed = 1;
            } else if (k == OS_KEY_PLUS) {
                nvp_svg_zoom_at(vp, vp->svg_zoom * NVP_SVG_ZOOM_STEP, body_r, rw, rh, cx, cy);
                handled_zoom_key = 1;
                changed = 1;
            } else if (k == OS_KEY_MINUS) {
                nvp_svg_zoom_at(vp, vp->svg_zoom / NVP_SVG_ZOOM_STEP, body_r, rw, rh, cx, cy);
                handled_zoom_key = 1;
                changed = 1;
            }
        }
        if ((inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0u) {
            for (isize i = 0; i < inp->text_len; ++i) {
                u8 ch = inp->text_utf8[i];
                if (ch == '0') {
                    nvp_svg_fit(vp);
                    changed = 1;
                } else if (ch == '1') {
                    nvp_svg_one_to_one(vp);
                    changed = 1;
                } else if ((ch == '+' || ch == '=') && !handled_zoom_key) {
                    nvp_svg_zoom_at(vp, vp->svg_zoom * NVP_SVG_ZOOM_STEP, body_r, rw, rh, cx, cy);
                    changed = 1;
                } else if (ch == '-' && !handled_zoom_key) {
                    nvp_svg_zoom_at(vp, vp->svg_zoom / NVP_SVG_ZOOM_STEP, body_r, rw, rh, cx, cy);
                    changed = 1;
                }
            }
        }
    }
    return changed;
}

static i32 nvp_dropdown_btn_w(f32 z, i32 fpx, b32 active, Str lbl, i32 bpad) {
    i32 chev = ui_sc(z, NVP_HDR_GAP_DP * 2, NVP_HDR_GAP_MIN * 2);
    return os_text_width(active ? OS_FONT_BOLD : OS_FONT_REGULAR, fpx, lbl) + bpad + (chev + NVP_HDR_GAP_MIN) * 2;
}

static UiBtnResult nvp_dropdown_btn(NoteUi *ui, Rect br, Str lbl, i32 fpx, b32 active) {
    SwCanvas *c = ui->f.c;
    f32 z = ui->f.scale;
    i32 chev = ui_sc(z, NVP_HDR_GAP_DP * 2, NVP_HDR_GAP_MIN * 2);
    i32 pad = ui_sc(z, NVP_HDR_GAP_DP, NVP_HDR_GAP_MIN);
    UiBtnResult res = ui_button(&ui->f, br, lbl, fpx, 1, active, 0, 0);
    Color fg = active ? ui->th->text : ui->th->muted_text;
    Rect cr = rect_make(br.x + br.w - pad - chev, br.y + (br.h - chev) / 2, chev, chev);
    draw_icon_aa(c, cr, DRAW_ICON_CHEVRON_DOWN, fg);
    return res;
}

static inline void nvp_draw_menu_toggle_btn(NoteUi *ui, NoteVisPreview *vp, Rect *rem,
                                            b32 from_right, i32 fpx, i32 bpad, i32 gap,
                                            Str lbl, b32 is_open, u8 target_menu, Rect *out_anchor) {
    i32 w = nvp_dropdown_btn_w(ui->f.scale, fpx, is_open, lbl, bpad);
    if (rem->w < w) return;
    Rect br = from_right ? rect_cut_right(rem, w) : rect_cut_left(rem, w);
    (void)(from_right ? rect_cut_right(rem, gap) : rect_cut_left(rem, gap));
    if (out_anchor) *out_anchor = br;
    if (nvp_dropdown_btn(ui, br, lbl, fpx, is_open).clicked) {
        vp->open_menu = is_open ? (u8)NVP_MENU_NONE : target_menu;
        vp->has_hover_shade = 0;
        vp->has_hover_cam = 0;
        vp->has_hover_svg_bg = 0;
        vp->has_hover_custom_bg = 0;
        vp->svg_hex_focused = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

static inline void nvp_draw_svg_subbar(NoteUi *ui, NoteVisPreview *vp, Rect bar_r, b32 dark_theme) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("vis_svg_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar_r, 1), th->bar_border);

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad_x = ui_sc(z, NVP_HDR_PAD_DP, NVP_HDR_PAD_MIN);
    i32 gap = ui_sc(z, NVP_HDR_GAP_DP, NVP_HDR_GAP_MIN);
    i32 bpad = ui_sc(z, NVP_BTN_PAD_DP, NVP_BTN_PAD_MIN);
    Rect rem = rect_make(bar_r.x + pad_x, bar_r.y + 2,
                         i32_max(0, bar_r.w - pad_x * 2), i32_max(1, bar_r.h - NVP_HDR_V_PAD));

    /* Left: Fit, 1:1, -, %, + */
    b32 is_fit = (f32_abs(vp->svg_zoom - 1.0f) < NVP_SVG_FIT_EPS &&
                  f32_abs(vp->svg_pan_x) < NVP_SVG_PAN_EPS &&
                  f32_abs(vp->svg_pan_y) < NVP_SVG_PAN_EPS) ? 1 : 0;
    Str fit_lbl = STR("Fit");
    i32 fit_w = os_text_width(is_fit ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, fit_lbl) + bpad;
    if (rem.w >= fit_w) {
        Rect br = rect_cut_left(&rem, fit_w);
        (void)rect_cut_left(&rem, gap);
        if (ui_button(&ui->f, br, fit_lbl, f11, 1, is_fit, 0, 0).clicked) {
            nvp_svg_fit(vp);
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    f32 eff_scale = vp->svg_zoom * ((vp->svg_fit_scale > VIS_EPS) ? vp->svg_fit_scale : 1.0f);
    b32 is_one = (f32_abs(eff_scale - 1.0f) < NVP_SVG_ONE_EPS) ? 1 : 0;
    Str one_lbl = STR("1:1");
    i32 one_w = os_text_width(is_one ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, one_lbl) + bpad;
    if (rem.w >= one_w) {
        Rect br = rect_cut_left(&rem, one_w);
        (void)rect_cut_left(&rem, gap);
        if (ui_button(&ui->f, br, one_lbl, f11, 1, is_one, 0, 0).clicked) {
            nvp_svg_one_to_one(vp);
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    Str minus_lbl = STR("-");
    i32 pm_w = os_text_width(OS_FONT_BOLD, f11, STR("+")) + bpad;
    if (rem.w >= pm_w) {
        Rect br = rect_cut_left(&rem, pm_w);
        (void)rect_cut_left(&rem, gap);
        if (ui_button(&ui->f, br, minus_lbl, f11, 1, 0, 0, 0).clicked) {
            nvp_svg_zoom_center(vp, vp->svg_zoom / NVP_SVG_ZOOM_STEP);
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    char pct_buf[NVP_NUM_CAP];
    i32 pct_val = i32_clamp(NVP_SVG_PCT_MIN, (i32)(eff_scale * NVP_SVG_PCT_SCALE + VIS_ROUND_HALF), NVP_SVG_PCT_MAX);
    cstr_fmt(pct_buf, NVP_NUM_CAP, "%d%%", pct_val);
    Str pct_s = str_from_cstr(pct_buf);
    i32 pct_w = os_text_width(OS_FONT_REGULAR, f11, pct_s) + gap;
    if (rem.w >= pct_w) {
        Rect pr = rect_cut_left(&rem, pct_w);
        (void)rect_cut_left(&rem, gap);
        i32 tx = pr.x + i32_max(0, (pr.w - os_text_width(OS_FONT_REGULAR, f11, pct_s)) / 2);
        draw_text(c, OS_FONT_REGULAR, f11, tx, pr.y + (pr.h - fm11.line_height) / 2, pct_s, th->muted_text);
    }

    Str plus_lbl = STR("+");
    if (rem.w >= pm_w) {
        Rect br = rect_cut_left(&rem, pm_w);
        (void)rect_cut_left(&rem, gap);
        if (ui_button(&ui->f, br, plus_lbl, f11, 1, 0, 0, 0).clicked) {
            nvp_svg_zoom_center(vp, vp->svg_zoom * NVP_SVG_ZOOM_STEP);
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    /* Right: Background dropdown + active swatch indicator (SVG only) */
    vp->svg_bg_btn_r = rect_make(0, 0, 0, 0);
    if (vp->kind != VIS_KIND_SVG) {
        note_surface_end(c);
        return;
    }
    NoteSvgBgMode eff_bg = vp->has_hover_svg_bg ? vp->hover_svg_bg_mode : vp->svg_bg_mode;
    u32 eff_rgb = vp->has_hover_custom_bg ? vp->hover_custom_bg_rgb : vp->svg_custom_bg_rgb;
    if (eff_bg >= NVP_SVG_BG_COUNT) eff_bg = SVG_BG_AUTO;
    char bg_buf[NVP_LBL_CAP];
    if (eff_bg == SVG_BG_AUTO && vp->svg_has_doc_bg) {
        cstr_copy_cstr(bg_buf, NVP_LBL_CAP, "Bg: SVG");
    } else {
        cstr_fmt(bg_buf, NVP_LBL_CAP, "Bg: %s", kNvpSvgBgShort[eff_bg]);
    }
    Str bg_lbl = str_from_cstr(bg_buf);
    b32 bg_open = (vp->open_menu == NVP_MENU_SVG_BG || vp->open_menu == NVP_MENU_SVG_CUSTOM) ? 1 : 0;
    nvp_draw_menu_toggle_btn(ui, vp, &rem, 1, f11, bpad, gap, bg_lbl, bg_open,
                             (u8)NVP_MENU_SVG_BG, &vp->svg_bg_btn_r);

    i32 sw_sz = i32_min(rem.h - 2, ui_sc(z, NVP_SVG_BADGE_SW_DP, NVP_SVG_BADGE_SW_MIN));
    if (sw_sz >= NVP_SVG_CHECK_SM * 2 && rem.w >= sw_sz) {
        Rect sr = rect_cut_right(&rem, sw_sz);
        sr = rect_make(sr.x, sr.y + (sr.h - sw_sz) / 2, sw_sz, sw_sz);
        b32 sw_dark = dark_theme;
        if (eff_bg == SVG_BG_CHECK) {
            u8 ca = (u8)(dark_theme ? SVG_CHECK_DARK_A : SVG_CHECK_LIGHT_A);
            u8 cb = (u8)(dark_theme ? SVG_CHECK_DARK_B : SVG_CHECK_LIGHT_B);
            vis_draw_checkerboard(c, sr, NVP_SVG_CHECK_SM,
                                  rgba(ca, ca, ca, RGBA_MAX), rgba(cb, cb, cb, RGBA_MAX));
        } else {
            u32 show_rgb = dark_theme ? SVG_BG_AUTO_DARK : SVG_BG_AUTO_LIGHT;
            if (eff_bg == SVG_BG_AUTO && vp->svg_has_doc_bg) show_rgb = vp->svg_doc_bg_rgb;
            else if (eff_bg == SVG_BG_WHITE) show_rgb = SVG_BG_WHITE_RGB;
            else if (eff_bg == SVG_BG_DARK) show_rgb = SVG_BG_DARK_RGB;
            else if (eff_bg == SVG_BG_CUSTOM) show_rgb = eff_rgb;
            Color sc = rgb_hex(show_rgb);
            i32 sluma = ((i32)sc.r * DOT_LUMA_R + (i32)sc.g * DOT_LUMA_G + (i32)sc.b * DOT_LUMA_B) >> DOT_LUMA_SHIFT;
            sw_dark = (sluma < NVP_DARK_LUMA_CUT) ? 1 : 0;
            draw_rect_fill(c, sr, sc);
            if (eff_bg == SVG_BG_AUTO && !vp->svg_has_doc_bg) {
                Color diag_c = sw_dark
                                   ? rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, NVP_SVG_SW_AUTO_A)
                                   : rgba(0, 0, 0, NVP_SVG_SW_INNER_DK);
                vis_draw_line_fast(c, (f32)(sr.x + NVP_SVG_SW_DIAG_PAD), (f32)(sr.y + sr.h - 1 - NVP_SVG_SW_DIAG_PAD),
                                   (f32)(sr.x + sr.w - 1 - NVP_SVG_SW_DIAG_PAD), (f32)(sr.y + NVP_SVG_SW_DIAG_PAD),
                                   1.0f, diag_c);
            }
        }
        Rect inner_sr = rect_pad(sr, 1);
        if (inner_sr.w > 0 && inner_sr.h > 0) {
            Color in_bdr = sw_dark ? rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, NVP_SVG_SW_INNER_DK)
                                   : rgba(0, 0, 0, NVP_SVG_SW_INNER_LT);
            draw_rect_outline(c, inner_sr, in_bdr, 1);
        }
        draw_rect_outline(c, sr, dark_theme ? th->muted_text : th->bar_border, 1);
    }

    note_surface_end(c);
}

static inline Rect nvp_svg_picker_rect(const NoteVisPreview *vp, Rect bounds, f32 z) {
    i32 pad = ui_sc(z, NVP_SVG_PICK_PAD_DP, NVP_SVG_PICK_PAD_MIN);
    i32 hdr_h = ui_sc(z, NVP_SVG_HDR_H_DP, NVP_SVG_HDR_MIN_H);
    i32 sw_sz = ui_sc(z, NVP_SVG_SWATCH_DP, NVP_SVG_SWATCH_MIN);
    i32 sl_h = ui_sc(z, NVP_SVG_SL_H_DP, NVP_SVG_SL_MIN_H);
    i32 hex_h = ui_sc(z, NVP_SVG_HEX_H_DP, NVP_SVG_HEX_MIN_H);
    i32 gap = NVP_SVG_SWATCH_GAP;
    i32 grid_w = NVP_SVG_SWATCH_COLS * sw_sz + (NVP_SVG_SWATCH_COLS - 1) * gap;
    i32 mw = i32_max(ui_sc(z, NVP_SVG_PICK_W_DP, NVP_SVG_PICK_MIN_W), grid_w + pad * 2);
    i32 mh = pad * 2 + hdr_h + gap + (NVP_SVG_SWATCH_ROWS * sw_sz + gap) + gap * 2 +
             NVP_SVG_SLIDER_CH * (sl_h + gap) + gap + hex_h;
    Rect anc = vp->svg_bg_btn_r;
    i32 px = (anc.w > 0) ? (anc.x + anc.w - mw) : (bounds.x + bounds.w - mw);
    i32 py = (anc.h > 0) ? (anc.y + anc.h) : bounds.y;
    return rect_clamp_in(rect_make(px, py, mw, mh), bounds, NVP_HDR_GAP_MIN);
}

static inline void nvp_svg_precheck_hover(NoteVisPreview *vp, const OS_Input *inp, Rect bounds, f32 z) {
    vp->has_hover_svg_bg = 0;
    vp->has_hover_custom_bg = 0;
    if (!inp) return;
    if (vp->open_menu == NVP_MENU_SVG_BG) {
        i32 pad = ui_sc(z, NVP_MENU_PAD_DP, NVP_MENU_PAD_MIN);
        i32 row_h = ui_sc(z, NVP_MENU_ROW_DP, NVP_MENU_ROW_MIN_H);
        i32 mw = ui_sc(z, NVP_MENU_W_DP, NVP_MENU_MIN_W);
        i32 mh = NVP_SVG_BG_COUNT * row_h + pad * 2;
        Rect anc = vp->svg_bg_btn_r;
        i32 px = (anc.w > 0) ? (anc.x + anc.w - mw) : (bounds.x + bounds.w - mw);
        i32 py = (anc.h > 0) ? (anc.y + anc.h) : bounds.y;
        Rect pop_r = rect_clamp_in(rect_make(px, py, mw, mh), bounds, NVP_HDR_GAP_MIN);
        Rect inner = rect_pad(pop_r, pad);
        for (i32 i = 0; i < NVP_SVG_BG_COUNT; ++i) {
            Rect rr = rect_cut_top(&inner, row_h);
            if (ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) {
                vp->hover_svg_bg_mode = (NoteSvgBgMode)i;
                vp->has_hover_svg_bg = 1;
                break;
            }
        }
        return;
    }
    if (vp->open_menu == NVP_MENU_SVG_CUSTOM) {
        i32 pad = ui_sc(z, NVP_SVG_PICK_PAD_DP, NVP_SVG_PICK_PAD_MIN);
        i32 hdr_h = ui_sc(z, NVP_SVG_HDR_H_DP, NVP_SVG_HDR_MIN_H);
        i32 sw_sz = ui_sc(z, NVP_SVG_SWATCH_DP, NVP_SVG_SWATCH_MIN);
        i32 gap = NVP_SVG_SWATCH_GAP;
        Rect pop_r = nvp_svg_picker_rect(vp, bounds, z);
        Rect rem = rect_pad(pop_r, pad);
        (void)rect_cut_top(&rem, hdr_h + gap);
        for (i32 row = 0; row < NVP_SVG_SWATCH_ROWS; ++row) {
            Rect rrow = rect_cut_top(&rem, sw_sz);
            (void)rect_cut_top(&rem, gap);
            for (i32 col = 0; col < NVP_SVG_SWATCH_COLS; ++col) {
                Rect sr = rect_make(rrow.x + col * (sw_sz + gap), rrow.y, sw_sz, sw_sz);
                if (ui_region_contains(sr, inp->mouse_x, inp->mouse_y)) {
                    vp->hover_custom_bg_rgb = kNvpSvgSwatches[row * NVP_SVG_SWATCH_COLS + col];
                    vp->has_hover_custom_bg = 1;
                    return;
                }
            }
        }
    }
}

static inline void nvp_draw_svg_custom_picker(NoteUi *ui, NoteVisPreview *vp, Rect bounds) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad = ui_sc(z, NVP_SVG_PICK_PAD_DP, NVP_SVG_PICK_PAD_MIN);
    i32 hdr_h = ui_sc(z, NVP_SVG_HDR_H_DP, NVP_SVG_HDR_MIN_H);
    i32 sw_sz = ui_sc(z, NVP_SVG_SWATCH_DP, NVP_SVG_SWATCH_MIN);
    i32 sl_h = ui_sc(z, NVP_SVG_SL_H_DP, NVP_SVG_SL_MIN_H);
    i32 hex_h = ui_sc(z, NVP_SVG_HEX_H_DP, NVP_SVG_HEX_MIN_H);
    i32 lbl_w = ui_sc(z, NVP_SVG_LBL_W_DP, NVP_SVG_LBL_MIN_W);
    i32 val_w = ui_sc(z, NVP_SVG_VAL_W_DP, NVP_SVG_VAL_MIN_W);
    i32 gap = NVP_SVG_SWATCH_GAP;
    Rect pop_r = nvp_svg_picker_rect(vp, bounds, z);

    b32 close_pop = 0;
    if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) {
        if (!ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y) &&
            !ui_region_contains(vp->svg_bg_btn_r, inp->mouse_x, inp->mouse_y)) {
            close_pop = 1;
        }
    }
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) close_pop = 1;
    }

    if (vp->svg_hex_focused && !close_pop) {
        b32 submit = 0;
        if (textbox_handle_input(&vp->svg_hex_box, inp, &app->frame, &submit)) {
            u32 parsed = 0u;
            if (nvp_svg_parse_hex(textbox_str(&vp->svg_hex_box), &parsed)) {
                vp->svg_custom_bg_rgb = parsed;
                vp->svg_bg_mode = SVG_BG_CUSTOM;
                vp->cache_valid = 0;
            }
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        if (submit) {
            nvp_svg_sync_hex_box(vp);
            vp->svg_hex_focused = 0;
            close_pop = 1;
        }
    }

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("svg_color_picker"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, NVP_MENU_SHAD_LAY, NVP_MENU_SHAD_A);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);

    Rect rem = rect_pad(pop_r, pad);
    Rect hrow = rect_cut_top(&rem, hdr_h);
    (void)rect_cut_top(&rem, gap);
    u32 show_rgb = vp->has_hover_custom_bg ? vp->hover_custom_bg_rgb : vp->svg_custom_bg_rgb;
    Rect prev_sw = rect_cut_right(&hrow, hdr_h);
    draw_rect_fill(c, prev_sw, rgb_hex(show_rgb));
    draw_rect_outline(c, prev_sw, th->bar_border, 1);
    draw_text(c, OS_FONT_BOLD, f11, hrow.x, hrow.y + (hrow.h - fm11.line_height) / 2,
              STR("Custom Background"), th->text);

    for (i32 row = 0; row < NVP_SVG_SWATCH_ROWS; ++row) {
        Rect rrow = rect_cut_top(&rem, sw_sz);
        (void)rect_cut_top(&rem, gap);
        for (i32 col = 0; col < NVP_SVG_SWATCH_COLS; ++col) {
            i32 idx = row * NVP_SVG_SWATCH_COLS + col;
            u32 sw_rgb = kNvpSvgSwatches[idx];
            Rect sr = rect_make(rrow.x + col * (sw_sz + gap), rrow.y, sw_sz, sw_sz);
            b32 is_cur = (vp->svg_custom_bg_rgb == sw_rgb) ? 1 : 0;
            if (ui_button(&ui->f, sr, STR_EMPTY, f11, 1, is_cur, is_cur, 0).clicked) {
                vp->svg_custom_bg_rgb = sw_rgb;
                vp->svg_bg_mode = SVG_BG_CUSTOM;
                vp->svg_hex_focused = 0;
                nvp_svg_sync_hex_box(vp);
                vp->cache_valid = 0;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
            draw_rect_fill(c, rect_pad(sr, NVP_SVG_SWATCH_PAD), rgb_hex(sw_rgb));
        }
    }
    (void)rect_cut_top(&rem, gap);

    u32 ch_vals[NVP_SVG_SLIDER_CH] = {
        (vp->svg_custom_bg_rgb >> SVG_RGB_SHIFT_R) & NVP_SVG_BYTE_MASK,
        (vp->svg_custom_bg_rgb >> SVG_RGB_SHIFT_G) & NVP_SVG_BYTE_MASK,
        vp->svg_custom_bg_rgb & NVP_SVG_BYTE_MASK,
    };
    b32 rgb_changed = 0;
    for (i32 k = 0; k < NVP_SVG_SLIDER_CH; ++k) {
        Rect srow = rect_cut_top(&rem, sl_h);
        (void)rect_cut_top(&rem, gap);
        Rect lr = rect_cut_left(&srow, lbl_w);
        Rect vr = rect_cut_right(&srow, val_w);
        draw_text(c, OS_FONT_BOLD, f11, lr.x, lr.y + (lr.h - fm11.line_height) / 2,
                  str_from_cstr(kNvpSvgChLabels[k]), th->muted_text);
        f32 nv = (f32)ch_vals[k];
        if (ui_slider(&ui->f, srow, (f32)ch_vals[k], 0.0f, (f32)NVP_SVG_CH_MAX,
                      &vp->svg_slider_drag[k], &nv)) {
            ch_vals[k] = (u32)i32_clamp(0, (i32)(nv + VIS_ROUND_HALF), NVP_SVG_CH_MAX);
            rgb_changed = 1;
        }
        char vbuf[NVP_SVG_HEX_CAP];
        cstr_fmt(vbuf, NVP_SVG_HEX_CAP, "%u", ch_vals[k]);
        Str vs = str_from_cstr(vbuf);
        i32 vw = os_text_width(OS_FONT_REGULAR, f11, vs);
        draw_text(c, OS_FONT_REGULAR, f11, vr.x + i32_max(0, vr.w - vw),
                  vr.y + (vr.h - fm11.line_height) / 2, vs, th->muted_text);
    }
    if (rgb_changed) {
        vp->svg_custom_bg_rgb = (ch_vals[0] << SVG_RGB_SHIFT_R) |
                                (ch_vals[1] << SVG_RGB_SHIFT_G) | ch_vals[2];
        vp->svg_bg_mode = SVG_BG_CUSTOM;
        vp->svg_hex_focused = 0;
        nvp_svg_sync_hex_box(vp);
        vp->cache_valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_top(&rem, gap);
    Rect frow = rect_cut_top(&rem, hex_h);
    i32 done_w = os_text_width(OS_FONT_REGULAR, f11, STR("Done")) + ui_sc(z, NVP_BTN_PAD_DP, NVP_BTN_PAD_MIN);
    Rect done_r = rect_cut_right(&frow, done_w);
    (void)rect_cut_right(&frow, gap);
    if (ui_textbox(&ui->f, frow, &vp->svg_hex_box, STR("#RRGGBB"), vp->svg_hex_focused)) {
        vp->svg_hex_focused = 1;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    } else if (inp->btn_pressed[OS_MBTN_LEFT] && !ui_region_contains(frow, inp->mouse_x, inp->mouse_y)) {
        vp->svg_hex_focused = 0;
    }
    if (ui_button(&ui->f, done_r, STR("Done"), f11, 1, 0, 0, 0).clicked) {
        close_pop = 1;
    }

    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    if (close_pop) {
        vp->open_menu = NVP_MENU_NONE;
        vp->has_hover_custom_bg = 0;
        vp->svg_hex_focused = 0;
        for (i32 k = 0; k < NVP_SVG_SLIDER_CH; ++k) vp->svg_slider_drag[k] = 0;
        vp->cache_valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

static inline b32 nvp_handle_3d_focused_keys(NoteVisPreview *vp, const OS_Input *inp, b32 *out_anim) {
    if (!vp || !inp) return 0;
    b32 want_focus = 0;
    b32 want_all = 0;
    b32 changed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        u32 mods = inp->keys[i].mods;
        if ((mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_F) {
            if ((mods & OS_MOD_SHIFT) != 0u) want_all = 1;
            else want_focus = 1;
        } else if (k == OS_KEY_Z && (mods & OS_MOD_SHIFT) == 0u) {
            want_focus = 1;
        } else if (k == OS_KEY_HOME) {
            want_all = 1;
        } else if (k == OS_KEY_ESCAPE && n3d_obj_h_is_valid(vp->selected_obj)) {
            vp->selected_obj = n3d_obj_h_nil();
            changed = 1;
        }
    }
    if ((inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0u) {
        for (isize i = 0; i < inp->text_len; ++i) {
            if (inp->text_utf8[i] == '.') want_focus = 1;
        }
    }
    if (want_all) {
        note_3d_cam_focus_obj(&vp->cam, vp->mesh_3d, n3d_obj_h_nil(), 1);
        if (out_anim) *out_anim = 1;
        changed = 1;
    } else if (want_focus) {
        b32 valid = (vp->mesh_3d && BASE_HANDLE_VALID_IN(vp->selected_obj, vp->mesh_3d->obj_count)) ? 1 : 0;
        note_3d_cam_focus_obj(&vp->cam, vp->mesh_3d, valid ? vp->selected_obj : n3d_obj_h_nil(), 1);
        if (out_anim) *out_anim = 1;
        changed = 1;
    }
    return changed;
}

void note_vis_preview_clear_focus(NoteTab *tab) {
    if (!tab || !tab->vis_preview) return;
    NoteVisPreview *vp = (NoteVisPreview *)tab->vis_preview;
    vp->preview_focused = 0;
    vp->svg_hex_focused = 0;
}

b32 note_vis_preview_wants_keys(const NoteTab *tab, const OS_Input *inp) {
    if (!tab || !tab->vis_preview || !inp) return 0;
    const NoteVisPreview *vp = (const NoteVisPreview *)tab->vis_preview;
    if (vp->open_menu == NVP_MENU_SVG_CUSTOM && vp->svg_hex_focused) return 1;
    if (vp->open_menu != NVP_MENU_NONE) {
        for (isize i = 0; i < inp->key_count; ++i) {
            if (inp->keys[i].key == OS_KEY_ESCAPE) return 1;
        }
    }
    /* In side-by-side split mode (!is_binary), only claim bare hotkeys when preview is focused.
     * In full-preview mode (is_binary, no code editor), allow hover or focus. */
    b32 active = tab->doc.is_binary
        ? ((vp->preview_focused || ui_region_contains(vp->last_body_r, inp->mouse_x, inp->mouse_y)) ? 1 : 0)
        : (vp->preview_focused ? 1 : 0);
    if (!active) return 0;
    if (vp->kind == VIS_KIND_OBJ) {
        for (isize i = 0; i < inp->key_count; ++i) {
            if ((inp->keys[i].mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_F || k == OS_KEY_Z || k == OS_KEY_HOME ||
                (k == OS_KEY_ESCAPE && n3d_obj_h_is_valid(vp->selected_obj))) return 1;
        }
        if ((inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0u) {
            for (isize i = 0; i < inp->text_len; ++i) {
                if (inp->text_utf8[i] == '.') return 1;
            }
        }
    } else if (vp->kind == VIS_KIND_SVG || vp->kind == VIS_KIND_DOT) {
        for (isize i = 0; i < inp->key_count; ++i) {
            if ((inp->keys[i].mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_F || k == OS_KEY_PLUS || k == OS_KEY_MINUS) return 1;
        }
        if ((inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0u) {
            for (isize i = 0; i < inp->text_len; ++i) {
                u8 ch = inp->text_utf8[i];
                if (ch == '0' || ch == '1' || ch == '+' || ch == '=' || ch == '-') return 1;
            }
        }
    } else if (vp->kind == VIS_KIND_MTL && vp->preview_focused) {
        for (isize i = 0; i < inp->key_count; ++i) {
            if ((inp->keys[i].mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP ||
                k == OS_KEY_PAGE_DOWN || k == OS_KEY_HOME || k == OS_KEY_END) return 1;
        }
    }
    return 0;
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
    cstr_fmt(cam_buf, NVP_LBL_CAP, "View: %s", kN3dCamNames[show_cam]);
    Str cam_lbl = str_from_cstr(cam_buf);
    nvp_draw_menu_toggle_btn(ui, vp, &rem, 0, f11, bpad, gap, cam_lbl,
                             (vp->open_menu == NVP_MENU_CAM) ? 1 : 0, (u8)NVP_MENU_CAM, &vp->cam_btn_r);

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

    /* Right: Reset, Focus & Wireframe quick-toggle */
    Str rst_lbl = STR("Reset");
    i32 rst_w = os_text_width(OS_FONT_REGULAR, f11, rst_lbl) + bpad;
    if (rem.w >= rst_w) {
        Rect br = rect_cut_right(&rem, rst_w);
        (void)rect_cut_right(&rem, gap);
        if (ui_button(&ui->f, br, rst_lbl, f11, 1, 0, 0, 0).clicked) {
            vp->cam.cam_preset = N3D_CAM_ISO;
            vp->selected_obj = n3d_obj_h_nil();
            mem_zero(vp->cam.target, sizeof(vp->cam.target));
            vp->cam.focus_anim = 0;
            note_3d_cam_preset_apply(N3D_CAM_ISO, &vp->cam.yaw, &vp->cam.pitch,
                                     &vp->cam.dist, &vp->cam.pan_x, &vp->cam.pan_y);
            vp->cache_valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }

    b32 has_sel = (vp->mesh_3d && BASE_HANDLE_VALID_IN(vp->selected_obj, vp->mesh_3d->obj_count)) ? 1 : 0;
    Str foc_lbl = STR("Focus");
    i32 foc_w = os_text_width(has_sel ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, foc_lbl) + bpad;
    if (rem.w >= foc_w) {
        Rect br = rect_cut_right(&rem, foc_w);
        (void)rect_cut_right(&rem, gap);
        if (ui_button(&ui->f, br, foc_lbl, f11, 1, has_sel, 0, 0).clicked) {
            note_3d_cam_focus_obj(&vp->cam, vp->mesh_3d, has_sel ? vp->selected_obj : n3d_obj_h_nil(), 1);
            app->animating = 1;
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
