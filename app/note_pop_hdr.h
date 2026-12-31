#pragma once

/*
 * app/note_pop_hdr.h — Window-Chrome-Style Full-Bleed Popup Header Bar (Pure C11).
 * Included by app/note_popovers.c before modal/popover headers.
 * Zero libc headers, zero OS headers, Win64 stack safe.
 */

enum {
    POP_HDR_MIN_H       = 22,
    POP_HDR_CLOSE_MIN_W = 24,
    POP_HDR_BTN_PAD_MIN = 8,
    POP_HDR_TITLE_PAD_M = 8,
    POP_HDR_ICON_MIN    = 8,
    POP_HDR_CLOSE_HEX   = 0xE81123u,
    POP_HDR_CLOSE_DN    = 0xC4101Eu,
    POP_HDR_CLOSE_FG    = 0xFFFFFFu,
};

static const f32 POP_HDR_H_DP        = 28.0f;
static const f32 POP_HDR_CLOSE_W_DP  = 32.0f;
static const f32 POP_HDR_BTN_PAD_DP  = 10.0f;
static const f32 POP_HDR_TITLE_PAD_D = 12.0f;
static const f32 POP_HDR_ICON_DP     = 10.0f;
static const f32 POP_HDR_STROKE_BIAS = 0.25f;
static const f32 POP_HDR_CLOSE_THICK = 1.25f;
static const f32 POP_HDR_HALF        = 0.5f;

static i32 note_pop_hdr_height(f32 z) {
    return ui_sc(z, POP_HDR_H_DP, POP_HDR_MIN_H);
}

static Rect note_pop_hdr_begin(SwCanvas *c, const ThemePalette *th, Rect pop_rect,
                               f32 z, Rect *out_body) {
    Rect client = rect_pad(pop_rect, 1);
    i32 hdr_h = note_pop_hdr_height(z);
    Rect hdr = rect_cut_top(&client, hdr_h);
    draw_rect_fill(c, hdr, th->tab_bg);
    draw_rect_fill(c, rect_cut_top(&client, 1), th->bar_border);
    if (out_body) *out_body = client;
    return hdr;
}

static b32 note_pop_hdr_close(const UiFrame *puf, const ThemePalette *th, Rect *hdr) {
    i32 cw = i32_max(hdr->h, ui_sc(puf->scale, POP_HDR_CLOSE_W_DP, POP_HDR_CLOSE_MIN_W));
    if (hdr->w < cw) return 0;
    Rect cr = rect_cut_right(hdr, cw);
    b32 hot = note_win_btn_begin(puf->c, puf->inp, puf->allow_input, STR("close"), cr);
    b32 pressed = (hot && puf->inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    b32 clicked = 0;

    if (hot) {
        if (puf->cursor) *puf->cursor = OS_CURSOR_HAND;
        draw_rect_fill(puf->c, cr, rgb_hex(pressed ? POP_HDR_CLOSE_DN : POP_HDR_CLOSE_HEX));
        if (puf->inp->btn_pressed[OS_MBTN_LEFT]) clicked = 1;
    } else {
        draw_rect_fill(puf->c, rect_make(cr.x, cr.y, 1, cr.h), th->bar_border);
    }

    Color fg = hot ? rgb_hex(POP_HDR_CLOSE_FG) : th->text;
    f32 z = puf->scale;
    i32 icon_sz = ui_sc(z, POP_HDR_ICON_DP, POP_HDR_ICON_MIN);
    i32 stroke = i32_max(1, (i32)(z + POP_HDR_STROKE_BIAS));
    i32 cx = cr.x + cr.w / 2;
    i32 cy = cr.y + cr.h / 2;
    i32 half = icon_sz / 2;
    f32 x0 = (f32)(cx - half) + POP_HDR_HALF;
    f32 y0 = (f32)(cy - half) + POP_HDR_HALF;
    f32 x1 = (f32)(cx - half + icon_sz - 1) + POP_HDR_HALF;
    f32 y1 = (f32)(cy - half + icon_sz - 1) + POP_HDR_HALF;
    f32 lth = f32_max(POP_HDR_CLOSE_THICK, (f32)stroke);
    draw_line_aa(puf->c, x0, y0, x1, y1, lth, fg);
    draw_line_aa(puf->c, x1, y0, x0, y1, lth, fg);

    note_win_btn_end(puf->c);
    return clicked;
}

static b32 note_pop_hdr_btn(const UiFrame *puf, const ThemePalette *th, Rect *hdr,
                            Str lbl, i32 font_px, b32 enabled, i32 min_title_w) {
    i32 pad_x = ui_sc(puf->scale, POP_HDR_BTN_PAD_DP, POP_HDR_BTN_PAD_MIN);
    i32 bw = os_text_width(OS_FONT_REGULAR, font_px, lbl) + pad_x * 2;
    if (hdr->w < bw + min_title_w) return 0;
    Rect br = rect_cut_right(hdr, bw);
    UiBtnResult res = ui_button(puf, br, lbl, font_px, enabled, 0, 0, 1);
    if (!res.hovered) {
        draw_rect_fill(puf->c, rect_make(br.x, br.y, 1, br.h), th->bar_border);
    }
    return res.clicked;
}

static void note_pop_hdr_title(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                               Rect hdr, f32 z, i32 font_px, Str title) {
    i32 pad_x = ui_sc(z, POP_HDR_TITLE_PAD_D, POP_HDR_TITLE_PAD_M);
    Rect tr = rect_pad_xy(hdr, pad_x, 0);
    if (tr.w <= 0) return;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, font_px);
    Str fit = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, font_px, title, tr.w);
    draw_text(c, OS_FONT_BOLD, font_px, tr.x, tr.y + (tr.h - fm.line_height) / 2, fit, th->text);
}
