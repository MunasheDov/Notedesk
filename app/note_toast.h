#pragma once

/*
 * app/note_toast.h — Cursor-Anchored Concise Save Toast & Shared Hover Tooltip Helper (Pure C11).
 *
 * Included by app/note_views.c. Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe,
 * zero idle CPU during hold window (animating only during the brief fade-out tail).
 */

enum {
    NTOAST_PAD_X          = 8,
    NTOAST_PAD_X_MIN      = 5,
    NTOAST_PAD_Y          = 4,
    NTOAST_PAD_Y_MIN      = 2,
    NTOAST_GAP            = 6,
    NTOAST_GAP_MIN        = 4,
    NTOAST_MARGIN         = 8,
    NTOAST_MARGIN_MIN     = 4,
    NTOAST_ICON_SZ        = 10,
    NTOAST_ICON_MIN       = 8,
    NTOAST_ICON_GAP       = 5,
    NTOAST_ICON_GAP_MIN   = 3,
    NTOAST_SHAD_LAYERS    = 3,
    NTOAST_SHAD_ALPHA     = 44,
    NTOAST_BG_ALPHA       = 232,
    NTOAST_BORDER_ALPHA   = 235,
    NTOAST_TIP_HASH_SHIFT = 32,
    NTOAST_HDR_GUARD_MIN  = 110,
};

static const f64 NTOAST_HOLD_SEC     = 0.85;
static const f64 NTOAST_FADE_SEC     = 0.25;
static const f32 NTOAST_HDR_GUARD_DP = 140.0f;
static const f32 NTOAST_ROUND_HALF   = 0.5f;
static const f32 NTOAST_CHK_THK_MIN  = 1.35f;
static const f32 NTOAST_CHK_THK_BASE = 1.5f;
static const f32 NTOAST_CHK_X0       = 0.15f;
static const f32 NTOAST_CHK_Y0       = 0.55f;
static const f32 NTOAST_CHK_X1       = 0.40f;
static const f32 NTOAST_CHK_Y1       = 0.80f;
static const f32 NTOAST_CHK_X2       = 0.88f;
static const f32 NTOAST_CHK_Y2       = 0.22f;
static const f32 NTOAST_MARK_X       = 0.50f;
static const f32 NTOAST_INFO_DOT_Y0  = 0.16f;
static const f32 NTOAST_INFO_DOT_Y1  = 0.28f;
static const f32 NTOAST_INFO_STEM_Y0 = 0.44f;
static const f32 NTOAST_INFO_STEM_Y1 = 0.86f;
static const f32 NTOAST_ERR_STEM_Y0  = 0.14f;
static const f32 NTOAST_ERR_STEM_Y1  = 0.60f;
static const f32 NTOAST_ERR_DOT_Y0   = 0.76f;
static const f32 NTOAST_ERR_DOT_Y1   = 0.88f;

void note_set_hover_tooltip(NoteApp *app, Str text, i32 ax, i32 ay, b32 below, f64 now_sec) {
    if (!app || text.len <= 0) return;
    u64 h = hash64_bytes(text.data, text.len) ^
            ((u64)(u32)ax << NTOAST_TIP_HASH_SHIFT) ^ (u64)(u32)ay;
    if (h != app->hover_tooltip.hover_hash) {
        app->hover_tooltip.hover_hash = h;
        app->hover_tooltip.hover_since_sec = now_sec;
    }
    app->hover_tooltip.active = 1;
    app->hover_tooltip.anchor_x = ax;
    app->hover_tooltip.anchor_y = ay;
    app->hover_tooltip.place_below = below ? 1 : 0;
    cstr_copy(app->hover_tooltip.text, (isize)sizeof(app->hover_tooltip.text), text);
    app->anchors.hit_tooltip = 1;
}

void note_app_show_toast_ex(NoteApp *app, i32 tab_idx, const char *text, u8 kind, f64 hold_sec, f64 now_sec) {
    if (!app || !text || !text[0] || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return;
    NoteSaveToast *st = &app->save_toast;
    mem_zero(st, sizeof(*st));

    Rect ed = app->anchors.editor_rect;
    Rect inter = rect_intersect(app->caret_anchor_rect, ed);
    if (app->caret_anchor_valid && tab_h_to_idx0(app->caret_anchor_tab) == tab_idx && inter.w > 0 && inter.h > 0) {
        st->anchor_x = app->caret_anchor_rect.x;
        st->anchor_y = app->caret_anchor_rect.y;
        st->anchor_h = app->caret_anchor_rect.h;
    } else {
        st->anchor_x = ed.x + ed.w;
        st->anchor_y = ed.y;
        st->anchor_h = 0;
    }

    f64 t0 = (now_sec > 0.0) ? now_sec : ((app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec());
    f64 hold = (hold_sec > 0.0) ? hold_sec : NTOAST_HOLD_SEC;
    st->active = 1;
    st->kind = kind;
    st->tab = tab_h_from_idx0(tab_idx);
    st->start_sec = t0;
    st->fade_sec = t0 + hold;
    st->until_sec = st->fade_sec + NTOAST_FADE_SEC;
    st->edit_gen = app->tabs[tab_idx].doc.edit_gen;
    cstr_copy_cstr(st->text, (isize)sizeof(st->text), text);
    app->immediate_redraw = 1;
    app->fast_paint.valid = 0;
}

void note_app_show_save_toast(NoteApp *app, i32 tab_idx, const char *text, f64 now_sec) {
    note_app_show_toast_ex(app, tab_idx, text, NOTE_TOAST_OK, NTOAST_HOLD_SEC, now_sec);
}

static inline Color note_toast_scale_alpha(Color col, u8 base_a, f32 alpha) {
    u32 a = (u32)((f32)base_a * alpha + NTOAST_ROUND_HALF);
    if (a > (u32)RGBA_MAX) a = (u32)RGBA_MAX;
    return rgba(col.r, col.g, col.b, (u8)a);
}

static b32 note_toast_should_dismiss(const NoteApp *app, f64 now_sec) {
    const NoteSaveToast *st = &app->save_toast;
    if (!st->active) return 0;
    if (tab_h_is_nil(st->tab) || tab_h_to_idx0(st->tab) >= app->tab_count) return 1;
    if (tab_h_to_idx0(st->tab) != app->active_tab) return 1;
    if (app->popover != POP_NONE) return 1;
    if (now_sec >= st->until_sec) return 1;
    if (app->tabs[tab_h_to_idx0(st->tab)].doc.edit_gen != st->edit_gen) return 1;
    return 0;
}

static void note_toast_tick_dismiss(NoteApp *app, f64 now_sec) {
    if (app && note_toast_should_dismiss(app, now_sec)) {
        app->save_toast.active = 0;
    }
}

static void note_toast_tick_and_draw(NoteApp *app, SwCanvas *c, const ThemePalette *th, f64 now_sec) {
    if (!app || !c || !th || !app->save_toast.active) return;
    if (note_toast_should_dismiss(app, now_sec)) {
        app->save_toast.active = 0;
        return;
    }

    const NoteSaveToast *st = &app->save_toast;
    f32 alpha = 1.0f;
    if (now_sec >= st->fade_sec) {
        f64 fade_dur = st->until_sec - st->fade_sec;
        f32 u = (fade_dur > 0.0) ? f32_clamp(0.0f, (f32)((now_sec - st->fade_sec) / fade_dur), 1.0f) : 1.0f;
        f32 inv = 1.0f - u;
        alpha = inv * inv;
        app->animating = 1;
    }

    f32 z = note_app_effective_scale(app);
    i32 fpx = ui_font_px(z, app->tw.font_ui_xs);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, fpx);
    i32 pad_x = ui_sc(z, (f32)NTOAST_PAD_X, NTOAST_PAD_X_MIN);
    i32 pad_y = ui_sc(z, (f32)NTOAST_PAD_Y, NTOAST_PAD_Y_MIN);
    i32 gap = ui_sc(z, (f32)NTOAST_GAP, NTOAST_GAP_MIN);
    i32 margin = ui_sc(z, (f32)NTOAST_MARGIN, NTOAST_MARGIN_MIN);
    i32 icon_sz = ui_sc(z, (f32)NTOAST_ICON_SZ, NTOAST_ICON_MIN);
    i32 icon_gap = ui_sc(z, (f32)NTOAST_ICON_GAP, NTOAST_ICON_GAP_MIN);

    Str label = str_from_cstr(st->text);
    i32 text_w = os_text_width(OS_FONT_REGULAR, fpx, label);
    i32 pill_w = pad_x * 2 + icon_sz + icon_gap + text_w;
    i32 pill_h = i32_max(icon_sz, fm.line_height) + pad_y * 2;

    Rect ed = app->anchors.editor_rect;
    if (ed.w <= 0 || ed.h <= 0) ed = rect_make(0, 0, c->w, c->h);
    if (app->anchors.status_h > 0 && app->anchors.status_rect.y > ed.y &&
        ed.y + ed.h > app->anchors.status_rect.y) {
        ed.h = app->anchors.status_rect.y - ed.y;
    }

    const NoteTab *atab = note_app_active_tab(app);
    b32 hdr_view = (atab && (atab->view_id == VIEW_TABLE || atab->view_id == VIEW_SQLITE ||
                             (atab->md_wysiwyg && syn_lang_is_table(atab->lang)))) ? 1 : 0;
    i32 hdr_guard = ui_sc(z, NTOAST_HDR_GUARD_DP, NTOAST_HDR_GUARD_MIN);

    i32 px = 0;
    i32 py = 0;
    if (hdr_view || st->anchor_h <= 0) {
        px = ed.x + ed.w - pill_w - margin;
        py = ed.y + ed.h - pill_h - margin;
    } else {
        px = st->anchor_x - pill_w / 2;
        py = st->anchor_y - pill_h - gap;
        if (py < ed.y + margin) py = st->anchor_y + st->anchor_h + gap;
        if (py < ed.y + hdr_guard && ed.h > hdr_guard + pill_h + margin * 2) {
            px = ed.x + ed.w - pill_w - margin;
            py = ed.y + ed.h - pill_h - margin;
        }
    }
    Rect r = rect_clamp_in(rect_make(px, py, pill_w, pill_h), ed, margin);

    u32 shad_u = (u32)((f32)NTOAST_SHAD_ALPHA * alpha + NTOAST_ROUND_HALF);
    u8 shad_a = (u8)u32_min(shad_u, (u32)RGBA_MAX);
    Color bg_c = note_toast_scale_alpha(th->bar_bg, NTOAST_BG_ALPHA, alpha);
    Color bd_base = (st->kind == NOTE_TOAST_ERR) ? th->danger_fg
                  : ((st->kind == NOTE_TOAST_INFO) ? th->accent_bg : th->bar_border);
    Color ic_base = (st->kind == NOTE_TOAST_ERR) ? th->danger_fg
                  : ((st->kind == NOTE_TOAST_INFO) ? th->accent_bg : th->success_fg);
    Color bd_c = note_toast_scale_alpha(bd_base, NTOAST_BORDER_ALPHA, alpha);
    Color ic_c = note_toast_scale_alpha(ic_base, RGBA_MAX, alpha);
    Color txt_c = note_toast_scale_alpha(th->text, RGBA_MAX, alpha);

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 2);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("save_toast"), r, UI_WF_NONE);
    draw_soft_shadow(c, r, NTOAST_SHAD_LAYERS, shad_a);
    draw_rect_fill(c, r, bg_c);
    draw_rect_outline(c, r, bd_c, 1);
    canvas_push_clip(c, r);
    f32 ix = (f32)(r.x + pad_x);
    f32 iy = (f32)(r.y + (r.h - icon_sz) / 2);
    f32 isz = (f32)icon_sz;
    f32 thk = f32_max(NTOAST_CHK_THK_MIN, z * NTOAST_CHK_THK_BASE);
    if (st->kind == NOTE_TOAST_ERR) {
        draw_line_aa(c, ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_ERR_STEM_Y0,
                     ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_ERR_STEM_Y1, thk, ic_c);
        draw_line_aa(c, ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_ERR_DOT_Y0,
                     ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_ERR_DOT_Y1, thk, ic_c);
    } else if (st->kind == NOTE_TOAST_INFO) {
        draw_line_aa(c, ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_INFO_DOT_Y0,
                     ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_INFO_DOT_Y1, thk, ic_c);
        draw_line_aa(c, ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_INFO_STEM_Y0,
                     ix + isz * NTOAST_MARK_X, iy + isz * NTOAST_INFO_STEM_Y1, thk, ic_c);
    } else {
        draw_line_aa(c, ix + isz * NTOAST_CHK_X0, iy + isz * NTOAST_CHK_Y0,
                     ix + isz * NTOAST_CHK_X1, iy + isz * NTOAST_CHK_Y1, thk, ic_c);
        draw_line_aa(c, ix + isz * NTOAST_CHK_X1, iy + isz * NTOAST_CHK_Y1,
                     ix + isz * NTOAST_CHK_X2, iy + isz * NTOAST_CHK_Y2, thk, ic_c);
    }
    draw_text(c, OS_FONT_REGULAR, fpx, r.x + pad_x + icon_sz + icon_gap,
              r.y + (r.h - fm.line_height) / 2, label, txt_c);
    canvas_pop_clip(c);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
}
