#pragma once

/*
 * app/note_autoscroll.h — ChanDesk-Style Middle-Mouse Autoscroll & Premul-AA Anchor Icon.
 * Pure C11, zero libc, zero OS headers, Win64 <=4 KiB stack safe.
 * Included by app/note_views.c before app/note_editor_view.h.
 */

enum {
    NAS_DEAD_MIN    = 8,
    NAS_BG_A        = 240,
    NAS_BORDER_A    = 175,
    NAS_SHADOW_A    = 32,
    NAS_CACHE_MAX   = 96,
    NAS_CACHE_PAD   = 4,
    NAS_KEY_SCALE   = 100,
    NAS_DIV255_MUL  = 257u,
    NAS_RGB_MASK    = 0x00FFFFFFu,
    NAS_SHIFT_A     = 24,
    NAS_SHIFT_R     = 16,
    NAS_SHIFT_G     = 8,
};

static const f32 NAS_DEAD_DP       = 12.0f;
static const f32 NAS_RAD_DP        = 14.0f;
static const f32 NAS_RAD_MIN_F     = 11.0f;
static const f32 NAS_BORDER_DP     = 1.35f;
static const f32 NAS_BORDER_MIN_F  = 1.15f;
static const f32 NAS_DOT_R_DP      = 2.25f;
static const f32 NAS_DOT_R_MIN_F   = 1.8f;
static const f32 NAS_TRI_W_FRAC    = 0.34f;
static const f32 NAS_TRI_H_FRAC    = 0.26f;
static const f32 NAS_TRI_OFF_FRAC  = 0.35f;
static const f32 NAS_SHAD_RAD_PAD  = 1.4f;
static const f32 NAS_SHAD_Y_OFF    = 1.0f;
static const f32 NAS_LIN_SPD       = 4.5f;
static const f32 NAS_QUAD_SPD      = 0.045f;
static const f32 NAS_MAX_SPD       = 16000.0f;
static const f32 NAS_EPS           = 0.01f;
static const f32 NAS_WHEEL_EPS     = 0.001f;

typedef struct {
    i32 scale_key;
    u32 bg_key;
    u32 txt_key;
    i32 sz;
    u32 pixels[NAS_CACHE_MAX * NAS_CACHE_MAX];
} NoteAutoScrollSpriteCache;

static NoteAutoScrollSpriteCache g_note_as_sprite = {0};

static b32 note_tick_autoscroll(NoteApp *app, const NoteTab *tab, const OS_Input *inp,
                                b32 *out_needs_redraw) {
    if (!app || !inp || app->autoscroll.mode == NOTE_AUTOSCROLL_IDLE) return 0;
    if (!inp->focused || !tab || app->active_tab != tab_h_to_idx0(app->autoscroll.tab) ||
        app->popover != POP_NONE) {
        app->autoscroll.mode = NOTE_AUTOSCROLL_IDLE;
        if (out_needs_redraw) *out_needs_redraw = 1;
        return 0;
    }
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) {
            app->autoscroll.mode = NOTE_AUTOSCROLL_IDLE;
            if (out_needs_redraw) *out_needs_redraw = 1;
            return 1;
        }
    }
    if (app->autoscroll.mode == NOTE_AUTOSCROLL_PRESSED) {
        if (!inp->btn_down[OS_MBTN_MIDDLE]) {
            app->autoscroll.mode = app->autoscroll.dragged ? NOTE_AUTOSCROLL_IDLE
                                                           : NOTE_AUTOSCROLL_LOCKED;
            if (out_needs_redraw) *out_needs_redraw = 1;
        } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) {
            app->autoscroll.mode = NOTE_AUTOSCROLL_IDLE;
            if (out_needs_redraw) *out_needs_redraw = 1;
            return 1;
        }
    } else if (app->autoscroll.mode == NOTE_AUTOSCROLL_LOCKED) {
        if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE] ||
            inp->btn_pressed[OS_MBTN_RIGHT] || inp->btn_pressed[OS_MBTN_BACK] ||
            inp->btn_pressed[OS_MBTN_FWD]) {
            app->autoscroll.mode = NOTE_AUTOSCROLL_IDLE;
            if (out_needs_redraw) *out_needs_redraw = 1;
            return 1;
        }
        if (f32_abs(inp->scroll_y) > NAS_WHEEL_EPS) {
            app->autoscroll.mode = NOTE_AUTOSCROLL_IDLE;
            if (out_needs_redraw) *out_needs_redraw = 1;
        }
    }
    return 0;
}

static void note_maybe_start_autoscroll(NoteUi *ui, NoteTab *tab, Rect viewport, b32 can_scroll) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (!tab || !ui->f.allow_input || app->autoscroll.mode != NOTE_AUTOSCROLL_IDLE) return;
    if (!can_scroll || !inp->btn_pressed[OS_MBTN_MIDDLE]) return;
    if (!ui_region_contains(viewport, inp->mouse_x, inp->mouse_y)) return;
    if (ui->f.cursor && *ui->f.cursor == OS_CURSOR_HAND) return;

    app->autoscroll.mode = NOTE_AUTOSCROLL_PRESSED;
    app->autoscroll.anchor_x = inp->mouse_x;
    app->autoscroll.anchor_y = inp->mouse_y;
    app->autoscroll.dragged = 0;
    app->autoscroll.tab = tab_h_from_idx0(app->active_tab);
    app->hover_tooltip.active = 0;
    app->tab_hover = tab_h_nil();
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_NS;
    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
}

static b32 note_autoscroll_step_delta(NoteUi *ui, b32 can_scroll, f32 *out_delta_px) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (out_delta_px) *out_delta_px = 0.0f;
    if (app->autoscroll.mode == NOTE_AUTOSCROLL_IDLE) return 0;
    if (!can_scroll) {
        app->autoscroll.mode = NOTE_AUTOSCROLL_IDLE;
        return 0;
    }
    i32 dy = inp->mouse_y - app->autoscroll.anchor_y;
    i32 dead = ui_sc(ui->f.scale, NAS_DEAD_DP, NAS_DEAD_MIN);
    b32 moved = 0;
    if (i32_abs(dy) > dead) {
        if (app->autoscroll.mode == NOTE_AUTOSCROLL_PRESSED) app->autoscroll.dragged = 1;
        f32 eff = (f32)(i32_abs(dy) - dead);
        f32 spd = f32_min(NAS_MAX_SPD, eff * NAS_LIN_SPD + eff * eff * NAS_QUAD_SPD);
        f32 dir = (dy > 0) ? 1.0f : -1.0f;
        f32 dpx = dir * spd * ui->f.dt;
        if (f32_abs(dpx) > NAS_EPS) {
            if (out_delta_px) *out_delta_px = dpx;
            moved = 1;
        }
    }
    if (ui->f.cursor) {
        if (dy < -dead) *ui->f.cursor = OS_CURSOR_SCROLL_UP;
        else if (dy > dead) *ui->f.cursor = OS_CURSOR_SCROLL_DOWN;
        else *ui->f.cursor = OS_CURSOR_NS;
    }
    return moved;
}

static void note_draw_autoscroll_anchor(NoteUi *ui, Rect viewport) {
    NoteApp *app = ui->app;
    if (app->autoscroll.mode == NOTE_AUTOSCROLL_IDLE) return;
    f32 z = ui->f.scale;
    i32 dead = ui_sc(z, NAS_DEAD_DP, NAS_DEAD_MIN);
    i32 mdy = ui->f.inp->mouse_y - app->autoscroll.anchor_y;
    /* Hide the origin badge once the cursor leaves the deadzone and is actively scrolling */
    if (i32_abs(mdy) > dead) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 scale_key = (i32)(z * (f32)NAS_KEY_SCALE + DRAW_AA_ROUND);
    u32 bg_key = color_pack_xrgb(th->bar_bg);
    u32 txt_key = color_pack_xrgb(th->text);

    if (g_note_as_sprite.sz <= 0 || g_note_as_sprite.scale_key != scale_key ||
        g_note_as_sprite.bg_key != bg_key || g_note_as_sprite.txt_key != txt_key) {
        f32 r = f32_max(NAS_RAD_MIN_F, NAS_RAD_DP * z);
        i32 half_sz = (i32)f32_floor(r) + NAS_CACHE_PAD;
        i32 sz = i32_min(NAS_CACHE_MAX, half_sz * 2 + 1);
        if ((sz & 1) == 0) sz--;
        mem_zero(g_note_as_sprite.pixels, (usize)sz * (usize)sz * sizeof(u32));

        f32 cx = (f32)(sz / 2) + DRAW_AA_HALF;
        f32 cy = (f32)(sz / 2) + DRAW_AA_HALF;
        f32 bw = f32_max(NAS_BORDER_MIN_F, NAS_BORDER_DP * z);
        f32 dot_r = f32_max(NAS_DOT_R_MIN_F, NAS_DOT_R_DP * z);
        Color bg = th->bar_bg;
        bg.a = NAS_BG_A;
        Color bd = th->text;
        bd.a = NAS_BORDER_A;
        Color shadow = rgba(0, 0, 0, NAS_SHADOW_A);
        Color clear = rgba(0, 0, 0, 0);
        f32 tw = r * NAS_TRI_W_FRAC;
        f32 th_a = r * NAS_TRI_H_FRAC;
        f32 y_off = r * NAS_TRI_OFF_FRAC;

        SwCanvas sc;
        canvas_init(&sc, g_note_as_sprite.pixels, sz, sz);
        draw_circle_premul_aa(&sc, cx, cy + NAS_SHAD_Y_OFF, r + NAS_SHAD_RAD_PAD, shadow, clear, 0.0f);
        draw_circle_premul_aa(&sc, cx, cy, r, bg, bd, bw);
        draw_circle_premul_aa(&sc, cx, cy, dot_r, th->text, clear, 0.0f);
        draw_tri_premul_aa(&sc, cx, cy - y_off - th_a, cx - tw, cy - y_off, cx + tw, cy - y_off, th->text);
        draw_tri_premul_aa(&sc, cx, cy + y_off + th_a, cx - tw, cy + y_off, cx + tw, cy + y_off, th->text);

        g_note_as_sprite.scale_key = scale_key;
        g_note_as_sprite.bg_key = bg_key;
        g_note_as_sprite.txt_key = txt_key;
        g_note_as_sprite.sz = sz;
    }

    i32 sz = g_note_as_sprite.sz;
    i32 ox = app->autoscroll.anchor_x - sz / 2;
    i32 oy = app->autoscroll.anchor_y - sz / 2;
    canvas_push_clip(c, viewport);
    i32 x0 = i32_max(c->clip.x, ox);
    i32 y0 = i32_max(c->clip.y, oy);
    i32 x1 = i32_min(c->clip.x + c->clip.w, ox + sz);
    i32 y1 = i32_min(c->clip.y + c->clip.h, oy + sz);
    if (x0 < x1 && y0 < y1) canvas_note_dirty_y(c, y0);
    for (i32 y = y0; y < y1; ++y) {
        const u32 *srow = g_note_as_sprite.pixels + (usize)(y - oy) * (usize)sz;
        u32 *drow = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x < x1; ++x) {
            u32 sp = srow[x - ox];
            u32 sa = (sp >> NAS_SHIFT_A) & BYTE_MASK;
            if (sa == 0u) continue;
            if (sa >= RGBA_MAX) {
                drow[x] = ARGB_ALPHA_MASK | (sp & NAS_RGB_MASK);
            } else {
                u32 inv = RGBA_MAX - sa;
                u32 dp = drow[x];
                u32 sr = (sp >> NAS_SHIFT_R) & BYTE_MASK;
                u32 sg = (sp >> NAS_SHIFT_G) & BYTE_MASK;
                u32 sb = sp & BYTE_MASK;
                u32 dr = (dp >> NAS_SHIFT_R) & BYTE_MASK;
                u32 dg = (dp >> NAS_SHIFT_G) & BYTE_MASK;
                u32 db = dp & BYTE_MASK;
                u32 rr = sr + (((dr * inv + SWAR_ROUND) * NAS_DIV255_MUL) >> NAS_SHIFT_R);
                u32 rg = sg + (((dg * inv + SWAR_ROUND) * NAS_DIV255_MUL) >> NAS_SHIFT_R);
                u32 rb = sb + (((db * inv + SWAR_ROUND) * NAS_DIV255_MUL) >> NAS_SHIFT_R);
                if (rr > RGBA_MAX) rr = RGBA_MAX;
                if (rg > RGBA_MAX) rg = RGBA_MAX;
                if (rb > RGBA_MAX) rb = RGBA_MAX;
                drow[x] = ARGB_ALPHA_MASK | (rr << NAS_SHIFT_R) | (rg << NAS_SHIFT_G) | rb;
            }
        }
    }
    canvas_pop_clip(c);
}
