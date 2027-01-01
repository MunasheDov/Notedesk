#pragma once

/*
 * app/note_recent_pop.h — Tabular Recent Files & Scratches Popover (Pure C11).
 * Included by app/note_popovers.c. Zero libc headers, zero OS headers, Win64 stack safe.
 */

enum {
    REC_POP_MIN_W         = 360,
    REC_POP_MIN_H         = 140,
    REC_POP_FTR_MIN       = 16,
    REC_POP_COL_HDR_MIN   = 18,
    REC_POP_ROW_MIN       = 18,
    REC_POP_TITLE_MIN     = 80,
    REC_COL_GAP_MIN       = 6,
    REC_PILL_PAD_X_MIN    = 4,
    REC_PILL_GAP_MIN      = 4,
    REC_PILL_PAD_Y        = 2,
    REC_ALT_ROW_ALPHA     = 10,
    REC_SEL_PILL_ALPHA    = 46,
    REC_PCT_TOTAL         = 100,
    REC_COL_LOC_PCT       = 34,
    REC_COL_LINES_PCT     = 13,
    REC_COL_MOD_PCT       = 17,
    REC_COL_LINES_NRW_PCT = 15,
    REC_COL_MOD_NRW_PCT   = 19,
    REC_HOME_PREFIX_LEN   = 2,
    REC_STAR_COL_W_MIN    = 18,
    REC_STAR_VERTS        = 10,
    REC_STAR_IDLE_ALPHA   = 96,
    REC_STAR_HOV_ALPHA    = 210,
    REC_STAR_DARK_HEX     = 0xE5B33Eu,
    REC_STAR_LIGHT_HEX    = 0xC5880Au,
    REC_LUMA_R            = 299,
    REC_LUMA_G            = 587,
    REC_LUMA_B            = 114,
    REC_LUMA_DIV          = 1000,
    REC_LUMA_LIGHT        = 128,
};

static const f32 REC_POP_W_DP        = 640.0f;
static const f32 REC_POP_H_DP        = 330.0f;
static const f32 REC_POP_FTR_DP      = 20.0f;
static const f32 REC_POP_COL_HDR_DP  = 22.0f;
static const f32 REC_POP_ROW_H_DP    = 24.0f;
static const f32 REC_LOC_MIN_W_DP    = 420.0f;
static const f32 REC_COL_GAP_DP      = 8.0f;
static const f32 REC_PILL_PAD_X_DP   = 5.0f;
static const f32 REC_PILL_GAP_DP     = 6.0f;
static const f32 REC_STAR_COL_W_DP   = 24.0f;
static const f32 REC_STAR_FILL_R_DP  = 6.0f;
static const f32 REC_STAR_LINE_R_DP  = 5.5f;
static const f32 REC_STAR_FIT_RATIO  = 0.36f;
static const f32 REC_STAR_MIN_R      = 2.0f;
static const f32 REC_STAR_STROKE_DP  = 1.1f;
static const f32 REC_STAR_STROKE_MIN = 1.05f;
static const f32 REC_STAR_Y_BIAS     = 0.08f;
static const f32 REC_STAR_SDF_INIT   = 100.0f;

static const f32 REC_STAR_VX[REC_STAR_VERTS] = {
    0.0f, 0.2468698f, 0.9510565f, 0.3994437f, 0.5877853f,
    0.0f, -0.5877853f, -0.3994437f, -0.9510565f, -0.2468698f,
};
static const f32 REC_STAR_VY[REC_STAR_VERTS] = {
    -1.0f, -0.3397871f, -0.3090170f, 0.1297871f, 0.8090170f,
    0.42f, 0.8090170f, 0.1297871f, -0.3090170f, -0.3397871f,
};

typedef struct {
    b32 show_loc;
    i32 star_w;
    i32 name_x;
    i32 name_w;
    i32 loc_x;
    i32 loc_w;
    i32 lines_x;
    i32 lines_w;
    i32 mod_x;
    i32 mod_w;
} NoteRecentCols;

static void note_exec_recent_action_ex(NoteApp *app, i32 idx, b32 replace_current) {
    if (!app || idx < 0 || idx >= app->recent_count) return;
    const NoteRecentItem *item = &app->recent[idx];
    const char *open_path = str_to_cstr(&app->frame, str_from_cstr(item->path));
    b32 is_scr = item->is_scratch;
    note_app_close_popover(app, 0);
    if (note_app_open_path_ex(app, open_path, is_scr, replace_current) < 0 &&
        os_fs_mtime_sec(open_path) <= 0) {
        note_app_prune_missing_recent(app);
        note_app_set_status(app, note_tr_c(app, "Removed missing file from Recent"));
    }
}

static void note_exec_recent_action(NoteApp *app, i32 idx) {
    note_exec_recent_action_ex(app, idx, 1);
}

static i32 note_recent_chrome_h(f32 z, i32 count) {
    i32 hdr_h = note_pop_hdr_height(z);
    i32 lpad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
    i32 col_hdr_h = ui_sc(z, REC_POP_COL_HDR_DP, REC_POP_COL_HDR_MIN);
    i32 ftr_h = ui_sc(z, REC_POP_FTR_DP, REC_POP_FTR_MIN);
    i32 extra_col = (count > 0) ? (col_hdr_h + 1) : 0;
    i32 extra_ftr = (count > 0) ? (1 + ftr_h) : 0;
    return 2 + hdr_h + 1 + extra_col + lpad * 2 + extra_ftr;
}

static Rect note_recent_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                  i32 win_w, i32 win_h, f32 z) {
    i32 nav_bot = ca->tabs_h + ca->tool_h;
    i32 row_h = ui_sc(z, REC_POP_ROW_H_DP, REC_POP_ROW_MIN);
    i32 want_h = note_recent_chrome_h(z, app->recent_count) +
                 i32_max(1, app->recent_count) * row_h;
    i32 pop_top = i32_max(0, nav_bot - 1);
    i32 avail_h = i32_max(1, win_h - pop_top);
    i32 max_h = i32_min(avail_h, note_pop_fit_dim(z, REC_POP_H_DP, REC_POP_MIN_H,
                                                  avail_h - POP_EDGE_PAD));
    i32 avail_w = win_w - POP_EDGE_PAD;
    i32 pw = note_pop_fit_dim(z, REC_POP_W_DP, REC_POP_MIN_W, avail_w);
    Rect recent_anc = (ca->recent_btn.w > 0) ? ca->recent_btn : ca->menu_file_btn;
    return note_pop_anchor_below(recent_anc, 0, pw, i32_min(want_h, max_h),
                                 nav_bot, win_w, win_h);
}

static Str note_recent_shorten_parent(Arena *a, Str path, Str home) {
    Str dir = note_prev_path_part(path, 0);
    if (dir.len <= 0) {
        return (path.len > 0 && (path.data[0] == '/' || path.data[0] == '\\'))
                   ? str_slice(path, 0, 1) : STR_EMPTY;
    }
    while (home.len > 1 &&
           (home.data[home.len - 1] == '/' || home.data[home.len - 1] == '\\')) {
        home.len--;
    }
    if (home.len > 0) {
        if (str_eq(dir, home)) return STR("~");
        if (dir.len > home.len && str_starts_with(dir, home) &&
            (dir.data[home.len] == '/' || dir.data[home.len] == '\\')) {
            Str tail = str_slice(dir, home.len, dir.len);
            return str_fmt(a, "~%.*s", (i32)tail.len, tail.cdata);
        }
    }
    return dir;
}

static Str note_recent_ellipsize_loc(Arena *a, OS_FontStyle style, i32 px, Str s, i32 max_w) {
    if (s.len <= 0 || max_w <= 0) return STR_EMPTY;
    if (os_text_width(style, px, s) <= max_w) return s;
    b32 has_tilde = (s.len > REC_HOME_PREFIX_LEN && s.data[0] == '~' &&
                     (s.data[1] == '/' || s.data[1] == '\\')) ? 1 : 0;
    Str pfx = has_tilde ? STR("~/\xE2\x80\xA6") : STR("\xE2\x80\xA6");
    i32 pfx_w = os_text_width(style, px, pfx);
    if (pfx_w >= max_w) return note_pop_ellipsize(a, style, px, s, max_w);
    isize min_pos = has_tilde ? (isize)REC_HOME_PREFIX_LEN : 0;
    for (isize pos = min_pos; pos < s.len; ++pos) {
        if (s.data[pos] != '/' && s.data[pos] != '\\') continue;
        Str tail = str_slice(s, pos, s.len);
        if (pfx_w + os_text_width(style, px, tail) <= max_w) {
            return str_fmt(a, "%.*s%.*s", (i32)pfx.len, pfx.cdata, (i32)tail.len, tail.cdata);
        }
    }
    isize best = s.len;
    isize pos = s.len;
    while (pos > min_pos) {
        isize prev = pos - 1;
        while (prev > min_pos && (s.data[prev] & UTF8_CONT_MASK) == UTF8_CONT_TAG) prev--;
        if (pfx_w + os_text_width(style, px, str_slice(s, prev, s.len)) > max_w) break;
        best = prev;
        pos = prev;
    }
    Str tail = str_slice(s, best, s.len);
    return str_fmt(a, "%.*s%.*s", (i32)pfx.len, pfx.cdata, (i32)tail.len, tail.cdata);
}

static void note_recent_format_lines(const NoteApp *app, const NoteRecentMeta *meta,
                                     char *dst, isize cap, b32 *out_missing) {
    if (out_missing) *out_missing = 0;
    if (!dst || cap <= 0) return;
    dst[0] = 0;
    if (!meta) return;
    if (meta->missing) {
        if (out_missing) *out_missing = 1;
        cstr_copy_cstr(dst, cap, note_tr_c(app, "Missing"));
        return;
    }
    if (meta->is_binary) {
        cstr_copy_cstr(dst, cap, note_tr_c(app, "Binary"));
        return;
    }
    if (!meta->loaded) return;
    i64 lines = (meta->line_count < 0) ? 0 : meta->line_count;
    const char *pfx = meta->line_approx ? "~" : "";
    if (lines < (i64)NPREV_KILO_DEC) {
        cstr_fmt(dst, cap, "%s%lldL", pfx, lines);
    } else if (lines < (i64)NPREV_MEGA_DEC) {
        note_prev_fmt_scaled(lines, (i64)NPREV_KILO_DEC, (i64)NPREV_DEC_HUNDRED,
                             1, pfx, "kL", dst, cap);
    } else {
        note_prev_fmt_scaled(lines, (i64)NPREV_MEGA_DEC, (i64)NPREV_DEC_HUNDRED,
                             1, pfx, "ML", dst, cap);
    }
}

static b32 note_recent_is_light_theme(const ThemePalette *th) {
    u32 luma = ((u32)th->bg.r * (u32)REC_LUMA_R + (u32)th->bg.g * (u32)REC_LUMA_G +
                (u32)th->bg.b * (u32)REC_LUMA_B) / (u32)REC_LUMA_DIV;
    return (luma >= (u32)REC_LUMA_LIGHT) ? 1 : 0;
}

static f32 note_recent_star_sdf(f32 u, f32 v) {
    f32 min_d = REC_STAR_SDF_INIT;
    b32 inside = 0;
    for (i32 i = 0; i < REC_STAR_VERTS; ++i) {
        i32 j = (i + 1 < REC_STAR_VERTS) ? (i + 1) : 0;
        f32 ax = REC_STAR_VX[i];
        f32 ay = REC_STAR_VY[i];
        f32 bx = REC_STAR_VX[j];
        f32 by = REC_STAR_VY[j];
        f32 d = draw_sdf_seg(u, v, ax, ay, bx, by);
        if (d < min_d) min_d = d;
        if ((ay > v) != (by > v)) {
            f32 ix = ax + (v - ay) * (bx - ax) / (by - ay);
            if (u < ix) inside = !inside;
        }
    }
    return inside ? -min_d : min_d;
}

static void note_recent_draw_star(SwCanvas *c, Rect r, f32 z, b32 filled, Color col) {
    if (!c || !c->pixels || col.a == 0 || r.w <= 2 || r.h <= 2) return;
    Rect box = rect_intersect(r, c->clip);
    if (box.w <= 0 || box.h <= 0) return;
    f32 max_r = (f32)i32_min(r.w, r.h) * REC_STAR_FIT_RATIO;
    f32 rad = f32_min(max_r, (filled ? REC_STAR_FILL_R_DP : REC_STAR_LINE_R_DP) * z);
    if (rad < REC_STAR_MIN_R) return;
    f32 stroke_half = f32_max(REC_STAR_STROKE_MIN, REC_STAR_STROKE_DP * z) * DRAW_AA_HALF;
    f32 cx = (f32)r.x + (f32)r.w * DRAW_AA_HALF;
    f32 cy = (f32)r.y + (f32)r.h * DRAW_AA_HALF + rad * REC_STAR_Y_BIAS;
    f32 pad = rad + (filled ? 0.0f : stroke_half) + DRAW_AA_PAD;

    i32 x0 = i32_max(box.x, (i32)f32_floor(cx - pad));
    i32 y0 = i32_max(box.y, (i32)f32_floor(cy - pad));
    i32 x1 = i32_min(box.x + box.w, (i32)f32_floor(cx + pad) + 1);
    i32 y1 = i32_min(box.y + box.h, (i32)f32_floor(cy + pad) + 1);
    if (x0 >= x1 || y0 >= y1) return;

    canvas_note_dirty_y(c, y0);
    UI_VERIFY_STAMP_R(c, rect_make(x0, y0, x1 - x0, y1 - y0));

    f32 inv_r = 1.0f / rad;
    for (i32 y = y0; y < y1; ++y) {
        f32 v = ((f32)y + DRAW_AA_HALF - cy) * inv_r;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x < x1; ++x) {
            f32 u = ((f32)x + DRAW_AA_HALF - cx) * inv_r;
            f32 sd_px = note_recent_star_sdf(u, v) * rad;
            f32 d = filled ? sd_px : (f32_abs(sd_px) - stroke_half);
            f32 cov = f32_clamp(0.0f, DRAW_AA_HALF - d, 1.0f);
            if (cov > 0.0f) draw_blend_aa_px(&row[x], col, cov);
        }
    }
}

static void note_recent_cols_layout(Rect list_r, f32 z, i32 text_pad, NoteRecentCols *out) {
    i32 star_w = ui_sc(z, REC_STAR_COL_W_DP, REC_STAR_COL_W_MIN);
    i32 row_w = i32_max(1, list_r.w - star_w);
    i32 content_w = i32_max(1, row_w - text_pad * 2);
    i32 col_gap = ui_sc(z, REC_COL_GAP_DP, REC_COL_GAP_MIN);
    b32 show_loc = (list_r.w >= (i32)(REC_LOC_MIN_W_DP * z)) ? 1 : 0;
    i32 mod_pct = show_loc ? REC_COL_MOD_PCT : REC_COL_MOD_NRW_PCT;
    i32 ln_pct = show_loc ? REC_COL_LINES_PCT : REC_COL_LINES_NRW_PCT;
    i32 w_mod = (content_w * mod_pct) / REC_PCT_TOTAL;
    i32 w_lines = (content_w * ln_pct) / REC_PCT_TOTAL;
    i32 w_loc = show_loc ? ((content_w * REC_COL_LOC_PCT) / REC_PCT_TOTAL) : 0;
    i32 w_name = i32_max(1, content_w - w_loc - w_lines - w_mod);

    out->show_loc = show_loc;
    out->star_w = star_w;
    out->name_x = list_r.x + star_w + text_pad;
    out->name_w = i32_max(1, w_name - col_gap);
    out->loc_x = out->name_x + w_name;
    out->loc_w = show_loc ? i32_max(1, w_loc - col_gap) : 0;
    out->lines_x = out->loc_x + w_loc;
    out->lines_w = i32_max(1, w_lines - col_gap);
    out->mod_x = out->lines_x + w_lines;
    out->mod_w = i32_max(1, w_mod);
}

static void note_recent_draw_col_r(SwCanvas *c, i32 f11, i32 x, i32 w, i32 hy,
                                   Str lbl, Color col) {
    i32 tw = os_text_width(OS_FONT_BOLD, f11, lbl);
    if (w >= tw) draw_text(c, OS_FONT_BOLD, f11, x + w - tw, hy, lbl, col);
}

static void note_recent_draw_col_hdr(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                     Rect col_hdr_r, Rect col_rule_r, const NoteRecentCols *cols,
                                     i32 f11, OS_FontMetrics fm11) {
    draw_rect_fill(c, col_hdr_r, th->tab_bg);
    draw_rect_fill(c, col_rule_r, th->bar_border);
    i32 hy = col_hdr_r.y + (col_hdr_r.h - fm11.line_height) / 2;
    canvas_push_clip(c, col_hdr_r);
    draw_text(c, OS_FONT_BOLD, f11, cols->name_x, hy, note_tr(app, STR("Name")), th->muted_text);
    if (cols->show_loc && cols->loc_w > POP_ROW_MIN_SZ) {
        draw_text(c, OS_FONT_BOLD, f11, cols->loc_x, hy, note_tr(app, STR("Location")), th->muted_text);
    }
    note_recent_draw_col_r(c, f11, cols->lines_x, cols->lines_w, hy, note_tr_ctx(app, STR("col"), STR("Lines")), th->muted_text);
    note_recent_draw_col_r(c, f11, cols->mod_x, cols->mod_w, hy, note_tr(app, STR("Modified")), th->muted_text);
    canvas_pop_clip(c);
}

static void note_draw_recent_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    app->recent_pop_rect = pop_rect;
    NotePopFonts pf = note_pop_fonts_calc(app, z);
    i32 pad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
    i32 col_hdr_h = ui_sc(z, REC_POP_COL_HDR_DP, REC_POP_COL_HDR_MIN);
    i32 ftr_h = ui_sc(z, REC_POP_FTR_DP, REC_POP_FTR_MIN);
    i32 row_h = ui_sc(z, REC_POP_ROW_H_DP, REC_POP_ROW_MIN);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (app->scratch_dir[0] &&
        note_pop_hdr_btn(puf, th, &hdr_r, note_tr(app, STR("Open Scratches")), pf.f11, 1, REC_POP_TITLE_MIN)) {
        note_app_open_scratch_folder(app);
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        return;
    }
    note_pop_hdr_title(app, c, th, hdr_r, z, pf.f13, note_tr(app, STR("Recent Files & Scratches")));

    if (app->recent_count <= 0) {
        Rect inner = rect_pad(client, pad);
        app->recent_hover = recent_h_nil();
        app->recent_hover_since_sec = 0.0;
        draw_text(c, OS_FONT_REGULAR, pf.f12, inner.x + text_pad,
                  inner.y + (row_h - pf.fm12.line_height) / 2,
                  note_tr(app, STR("No recent files yet")), th->muted_text);
        return;
    }

    b32 has_col_hdr = (client.h > col_hdr_h + row_h + 2) ? 1 : 0;
    Rect col_hdr_r = {0};
    Rect col_rule_r = {0};
    if (has_col_hdr) {
        col_hdr_r = rect_cut_top(&client, col_hdr_h);
        col_rule_r = rect_cut_top(&client, 1);
    }

    Rect inner = rect_pad(client, pad);
    if (inner.h > row_h + ftr_h + 2) {
        Rect ftr_r = rect_cut_bottom(&inner, ftr_h);
        draw_rect_fill(c, rect_cut_bottom(&inner, 1), th->bar_border);
        Str hint_s = note_pop_ellipsize(
            &app->frame, OS_FONT_REGULAR, pf.f11,
            note_tr(app, STR("Left-click: replace tab \xC2\xB7 Middle-click: new tab \xC2\xB7 Star: pin")),
            i32_max(1, ftr_r.w - POP_ROW_PAD_MIN * 2));
        canvas_push_clip(c, ftr_r);
        draw_text(c, OS_FONT_REGULAR, pf.f11, ftr_r.x + POP_ROW_PAD_MIN,
                  ftr_r.y + (ftr_r.h - pf.fm11.line_height) / 2, hint_s, th->muted_text);
        canvas_pop_clip(c);
    }

    f32 tot_h = (f32)(app->recent_count * row_h);
    Rect list_sb = {0};
    b32 need_sb = 0;
    UiFrame list_f = {0};
    if (!note_pop_begin_scroll_list(ui, puf, &inner, tot_h, sb_w, pop_allow_click,
                                    &app->recent_pop_scroll, &list_sb, &need_sb, &list_f)) {
        app->recent_hover = recent_h_nil();
        app->recent_hover_since_sec = 0.0;
        return;
    }
    Rect list_r = inner;

    NoteRecentCols cols = {0};
    note_recent_cols_layout(list_r, z, text_pad, &cols);
    if (has_col_hdr) {
        note_recent_draw_col_hdr(app, c, th, col_hdr_r, col_rule_r, &cols, pf.f11, pf.fm11);
    }

    if (list_f.allow_input && app->pop_kbd_idx >= 0) {
        i32 rel_y = inp->mouse_y - (list_r.y - (i32)app->recent_pop_scroll.cur_y);
        if (rel_y >= 0 && rel_y < app->recent_count * row_h) {
            app->pop_kbd_idx = IDX_NONE;
        }
    }

    char *home_buf = arena_push_raw(&app->frame, char, PATH_CAP);
    Str home_s = STR_EMPTY;
    if (home_buf && os_get_home_dir(home_buf, PATH_CAP)) {
        home_s = str_from_cstr(home_buf);
    }

    i32 pill_pad_x = ui_sc(z, REC_PILL_PAD_X_DP, REC_PILL_PAD_X_MIN);
    i32 pill_gap = ui_sc(z, REC_PILL_GAP_DP, REC_PILL_GAP_MIN);
    Str pill_lbl = note_tr(app, STR("Scratch"));
    i32 pill_w = os_text_width(OS_FONT_BOLD, pf.f11, pill_lbl) + pill_pad_x * 2;
    Color alt_bg = rgba(th->text.r, th->text.g, th->text.b, REC_ALT_ROW_ALPHA);
    Color star_gold = rgb_hex(note_recent_is_light_theme(th) ? REC_STAR_LIGHT_HEX : REC_STAR_DARK_HEX);
    i64 now_unix = os_unix_time_sec();
    i32 utc_off = os_utc_offset_sec();
    i32 clicked_idx = IDX_NONE;
    b32 clicked_replace = 1;
    i32 pin_toggle_idx = IDX_NONE;
    i32 hovered_idx = IDX_NONE;
    Rect hovered_rect = rect_make(0, 0, 0, 0);

    canvas_push_clip(c, list_r);
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->recent_pop_scroll.cur_y,
                             list_r.w, (i32)tot_h);
    for (i32 i = 0; i < app->recent_count; ++i) {
        Rect rr = rect_cut_top(&row_rem, row_h);
        if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
        Rect row_r = rr;
        Rect star_r = rect_cut_left(&row_r, cols.star_w);
        if ((i & 1) != 0) draw_rect_fill(c, rr, alt_bg);

        const NoteRecentItem *item = &app->recent[i];
        const NoteRecentMeta *meta = note_recent_ensure_meta(app, i);
        b32 is_kbd = (i == app->pop_kbd_idx);
        OS_FontStyle name_st = is_kbd ? OS_FONT_BOLD : OS_FONT_REGULAR;

        Str path_s = str_from_cstr(item->path);
        Str raw_name = item->label[0] ? str_from_cstr(item->label) : note_pop_path_basename(path_s);
        b32 show_pill = (item->is_scratch && cols.name_w > pill_w + pill_gap + POP_ROW_MIN_SZ) ? 1 : 0;
        i32 name_max_w = show_pill ? i32_max(POP_ROW_MIN_SZ, cols.name_w - pill_w - pill_gap)
                                   : cols.name_w;
        Str fit_name = note_pop_ellipsize(&app->frame, name_st, pf.f12, raw_name, name_max_w);

        char dt_buf[NPREV_FMT_CAP];
        i64 use_mt = (meta && meta->mtime_sec > 0) ? meta->mtime_sec : item->mtime_sec;
        note_format_date_short(use_mt, now_unix, utc_off, dt_buf, (isize)sizeof(dt_buf));
        Str fit_mod = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12,
                                         str_from_cstr(dt_buf), cols.mod_w);

        UiBtnResult res = ui_list_row(&list_f, row_r, fit_name, fit_mod, pf.f12, is_kbd, pop_allow_click);
        b32 sel_only = (is_kbd && !res.hovered) ? 1 : 0;
        b32 row_pressed = (res.hovered && pop_allow_click && inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
        Color muted_col = sel_only ? th->accent_fg : th->muted_text;
        i32 ty12 = rr.y + (rr.h - pf.fm12.line_height) / 2;

        b32 star_hov = note_recent_pin_begin(c, inp, list_f.allow_input && pop_allow_click, star_r);
        b32 star_pressed = (star_hov && inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
        if (row_pressed || star_pressed) draw_rect_fill(c, star_r, th->active_bg);
        else if (res.hovered || star_hov) draw_rect_fill(c, star_r, th->hover_bg);
        else if (sel_only) draw_rect_fill(c, star_r, th->accent_bg);

        Color star_col = rgba(th->muted_text.r, th->muted_text.g, th->muted_text.b, REC_STAR_IDLE_ALPHA);
        if (item->pinned) {
            star_col = sel_only ? th->accent_fg : star_gold;
        } else if (star_hov) {
            star_col = star_gold;
        } else if (sel_only) {
            star_col = rgba(th->accent_fg.r, th->accent_fg.g, th->accent_fg.b, REC_STAR_HOV_ALPHA);
        } else if (res.hovered) {
            star_col = rgba(th->muted_text.r, th->muted_text.g, th->muted_text.b, REC_STAR_HOV_ALPHA);
        }
        note_recent_draw_star(c, star_r, z, item->pinned, star_col);
        if (star_hov) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            Str tip = note_tr(app, item->pinned ? STR("Unpin from top") : STR("Pin to top"));
            note_set_hover_tooltip(app, tip, star_r.x + star_r.w / 2, star_r.y, 0, ui->now_sec);
            if (inp->btn_pressed[OS_MBTN_LEFT]) pin_toggle_idx = i;
        }
        note_recent_pin_end(c);

        if (show_pill) {
            i32 name_px = os_text_width(name_st, pf.f12, fit_name);
            i32 px = cols.name_x + name_px + pill_gap;
            i32 ph = i32_min(rr.h - REC_PILL_PAD_Y * 2, pf.fm11.line_height + REC_PILL_PAD_Y);
            Rect pb = rect_make(px, rr.y + (rr.h - ph) / 2, pill_w, ph);
            Color pbg = sel_only ? rgba(th->accent_fg.r, th->accent_fg.g, th->accent_fg.b,
                                        REC_SEL_PILL_ALPHA)
                                 : th->active_bg;
            Color pbdr = sel_only ? th->accent_fg : th->bar_border;
            canvas_push_clip(c, rect_make(cols.name_x, rr.y, cols.name_w, rr.h));
            draw_rect_fill(c, pb, pbg);
            draw_rect_outline(c, pb, pbdr, 1);
            draw_text(c, OS_FONT_BOLD, pf.f11, pb.x + pill_pad_x,
                      pb.y + (pb.h - pf.fm11.line_height) / 2, pill_lbl, muted_col);
            canvas_pop_clip(c);
        }

        if (cols.show_loc && cols.loc_w > POP_ROW_MIN_SZ) {
            Str raw_loc = item->is_scratch
                              ? note_tr(app, STR("Auto-saved"))
                              : note_recent_shorten_parent(&app->frame, path_s, home_s);
            Str fit_loc = note_recent_ellipsize_loc(&app->frame, OS_FONT_REGULAR, pf.f12,
                                                    raw_loc, cols.loc_w);
            if (fit_loc.len > 0) {
                canvas_push_clip(c, rect_make(cols.loc_x, rr.y, cols.loc_w, rr.h));
                draw_text(c, OS_FONT_REGULAR, pf.f12, cols.loc_x, ty12, fit_loc, muted_col);
                canvas_pop_clip(c);
            }
        }

        char ln_buf[NPREV_FMT_CAP];
        b32 is_missing = 0;
        note_recent_format_lines(app, meta, ln_buf, (isize)sizeof(ln_buf), &is_missing);
        Str fit_ln = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12,
                                        str_from_cstr(ln_buf), cols.lines_w);
        if (fit_ln.len > 0) {
            i32 lw = os_text_width(OS_FONT_REGULAR, pf.f12, fit_ln);
            Color ln_col = is_missing ? (sel_only ? th->accent_fg : th->danger_fg) : muted_col;
            canvas_push_clip(c, rect_make(cols.lines_x, rr.y, cols.lines_w, rr.h));
            draw_text(c, OS_FONT_REGULAR, pf.f12, cols.lines_x + cols.lines_w - lw,
                      ty12, fit_ln, ln_col);
            canvas_pop_clip(c);
        }

        if (item->pinned && i + 1 < app->recent_count && !app->recent[i + 1].pinned) {
            draw_rect_fill(c, rect_make(rr.x, rr.y + rr.h - 1, rr.w, 1), th->bar_border);
        }

        if (res.clicked) {
            clicked_idx = i;
            clicked_replace = 1;
        } else if (res.middle_clicked) {
            clicked_idx = i;
            clicked_replace = 0;
        }
        if (res.hovered && !star_hov) {
            hovered_idx = i;
            hovered_rect = rr;
        }
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->recent_pop_scroll);

    if (hovered_idx >= 0) {
        if (recent_h_to_idx0(app->recent_hover) != hovered_idx) {
            app->recent_hover = recent_h_from_idx0(hovered_idx);
            app->recent_hover_since_sec = ui->now_sec;
        }
        app->recent_hover_rect = hovered_rect;
    } else {
        app->recent_hover = recent_h_nil();
        app->recent_hover_since_sec = 0.0;
    }

    if (pin_toggle_idx >= 0 && pin_toggle_idx < app->recent_count) {
        note_app_toggle_recent_pin(app, pin_toggle_idx);
        *ui->f.needs_redraw = 1;
    } else if (clicked_idx >= 0 && clicked_idx < app->recent_count) {
        note_exec_recent_action_ex(app, clicked_idx, clicked_replace);
        *ui->f.needs_redraw = 1;
    }
}
