#pragma once

/*
 * app/note_hex_view.h — O(viewport) Binary Hex + ASCII Viewer (Pure C11).
 *
 * Reads ONLY visible 16-byte rows on demand via doc_read_bytes(), enabling
 * instantaneous inspection of multi-gigabyte mmap'd files with zero extra RAM.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_ui.h"

enum {
    NHEX_COLS           = 16,
    NHEX_HALF_COLS      = 8,
    NHEX_ADDR_DIGS_32   = 8,
    NHEX_ADDR_DIGS_48   = 12,
    NHEX_ADDR_DIGS_64   = 16,
    NHEX_ADDR_BUF_CAP   = 24,
    NHEX_BADGE_CAP      = 128,
    NHEX_SIZE_CAP       = 48,
    NHEX_FONT_PX_MIN    = 8,
    NHEX_FONT_PX_MAX    = 72,
    NHEX_LINE_PAD_Y     = 4,
    NHEX_HDR_PAD_Y      = 6,
    NHEX_PAD_X          = 10,
    NHEX_PAD_X_MIN      = 6,
    NHEX_MIN_CW         = 6,
    NHEX_HEX_CELL_CHARS = 3,
    NHEX_HEX_DIGS       = 2,
    NHEX_SHIFT_NIB      = 4,
    NHEX_MASK_NIB       = 0x0F,
    NHEX_ASCII_PRINT_LO = 0x20,
    NHEX_ASCII_PRINT_HI = 0x7E,
    NHEX_ZERO_ALPHA     = 115,
    NHEX_ZEBRA_ALPHA    = 10,
    NHEX_VBAR_MIN_W     = 8,
    NHEX_VBAR_MIN_H     = 4,
    NHEX_VBAR_THUMB_MIN = 24,
    NHEX_VBAR_INSET     = 2,
    NHEX_WHEEL_ROWS     = 3,
    NHEX_PAGE_MIN_ROWS  = 4,
    NHEX_CENTER_OFFSET  = 4,
    NHEX_KB_UNIT        = 1024,
    NHEX_SEP_PAD        = 2,
};

static const f32 NHEX_HALF_ROUND = 0.5f;
static const i64 NHEX_LIM_32BIT  = 0xFFFFFFFFll;
static const i64 NHEX_LIM_48BIT  = 0xFFFFFFFFFFFFll;

typedef struct {
    Rect hdr_r;
    Rect body_r;
    Rect vbar_r;
    i32  fpx;
    i32  lh;
    i32  hdr_h;
    i32  text_dy;
    i32  cw;
    i32  pad_x;
    i32  addr_digs;
    i32  off_x;
    i32  off_w;
    i32  sep1_x;
    i32  hex_x;
    i32  hex_cell_w;
    i32  grp_gap;
    i32  sep2_x;
    i32  ascii_x;
    i32  ascii_w;
    i32  vis_rows;
    i64  total_bytes;
    i64  total_rows;
    i64  max_scroll_row;
} NoteHexGeom;

static inline f32 nhex_dpi(const NoteApp *app) {
    return (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
}

static inline i32 nhex_font_px(const NoteApp *app) {
    i32 base = app ? i32_clamp(NOTE_FONT_SIZE_MIN, app->editor_font_size, NOTE_FONT_SIZE_MAX)
                   : NOTE_FONT_SIZE_DEF;
    return i32_clamp(NHEX_FONT_PX_MIN, (i32)((f32)base * nhex_dpi(app) + NHEX_HALF_ROUND), NHEX_FONT_PX_MAX);
}

static inline i32 nhex_hex_col_x(const NoteHexGeom *g, i32 col) {
    return g->hex_x + col * g->hex_cell_w + ((col >= NHEX_HALF_COLS) ? g->grp_gap : 0);
}

static inline Str nhex_fmt_addr(u64 val, i32 digs, char *buf, isize cap) {
    static const char kHexDigits[NHEX_COLS] = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
    };
    i32 n = i32_clamp(NHEX_ADDR_DIGS_32, digs, NHEX_ADDR_DIGS_64);
    if (n + 1 > (i32)cap) n = (i32)cap - 1;
    if (n <= 0) return STR_EMPTY;
    for (i32 i = n - 1; i >= 0; --i) {
        buf[i] = kHexDigits[val & (u64)NHEX_MASK_NIB];
        val >>= NHEX_SHIFT_NIB;
    }
    buf[n] = 0;
    return str_make(buf, (isize)n);
}

static inline void nhex_fmt_byte(u8 b, char out[NHEX_HEX_DIGS]) {
    static const char kHexDigits[NHEX_COLS] = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
    };
    out[0] = kHexDigits[(b >> NHEX_SHIFT_NIB) & NHEX_MASK_NIB];
    out[1] = kHexDigits[b & NHEX_MASK_NIB];
}

static Str nhex_fmt_size(i64 bytes, char *buf, isize cap) {
    if (bytes < (i64)NHEX_KB_UNIT) {
        cstr_fmt(buf, cap, "%lld B", (i64)bytes);
        return str_from_cstr(buf);
    }
    f64 kb = (f64)bytes / (f64)NHEX_KB_UNIT;
    if (kb < (f64)NHEX_KB_UNIT) {
        cstr_fmt(buf, cap, "%.1f KiB", kb);
        return str_from_cstr(buf);
    }
    f64 mb = kb / (f64)NHEX_KB_UNIT;
    if (mb < (f64)NHEX_KB_UNIT) {
        cstr_fmt(buf, cap, "%.1f MiB", mb);
        return str_from_cstr(buf);
    }
    f64 gb = mb / (f64)NHEX_KB_UNIT;
    cstr_fmt(buf, cap, "%.2f GiB", gb);
    return str_from_cstr(buf);
}

static NoteHexGeom nhex_calc_geom(const NoteApp *app, const NoteTab *tab, Rect ed_r) {
    NoteHexGeom g;
    mem_zero(&g, sizeof(g));
    f32 dpi = nhex_dpi(app);
    f32 z = note_app_effective_scale(app);
    g.fpx = nhex_font_px(app);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, g.fpx);
    i32 pad_y = ui_sc(dpi, (f32)NHEX_LINE_PAD_Y, NHEX_LINE_PAD_Y);
    g.lh = i32_max(1, fm.line_height + pad_y);
    g.text_dy = (g.lh - fm.line_height) / 2;
    g.hdr_h = fm.line_height + ui_sc(dpi, (f32)NHEX_HDR_PAD_Y, NHEX_LINE_PAD_Y) * 2;
    g.cw = i32_max(NHEX_MIN_CW, os_text_width(OS_FONT_MONO, g.fpx, STR("0")));
    g.pad_x = ui_sc(dpi, (f32)NHEX_PAD_X, NHEX_PAD_X_MIN);

    i32 sb_w = ui_sc(z, app->tw.sbar_w, NHEX_VBAR_MIN_W);
    Rect rem = ed_r;
    g.vbar_r = rect_cut_right(&rem, sb_w);
    g.hdr_r = rect_cut_top(&rem, g.hdr_h);
    g.body_r = rem;

    g.total_bytes = tab ? i64_max(0, tab->doc.total_bytes) : 0;
    g.total_rows = (g.total_bytes > 0) ? ((g.total_bytes + NHEX_COLS - 1) / NHEX_COLS) : 1;
    g.vis_rows = i32_max(1, g.body_r.h / g.lh);
    g.max_scroll_row = i64_max(0, g.total_rows - (i64)g.vis_rows);

    if (g.total_bytes > NHEX_LIM_48BIT) g.addr_digs = NHEX_ADDR_DIGS_64;
    else if (g.total_bytes > NHEX_LIM_32BIT) g.addr_digs = NHEX_ADDR_DIGS_48;
    else g.addr_digs = NHEX_ADDR_DIGS_32;

    g.off_x = g.body_r.x + g.pad_x;
    g.off_w = g.addr_digs * g.cw;
    g.sep1_x = g.off_x + g.off_w + g.cw;
    g.hex_x = g.sep1_x + g.cw;
    g.hex_cell_w = g.cw * NHEX_HEX_CELL_CHARS;
    g.grp_gap = g.cw;
    i32 hex_end = g.hex_x + NHEX_COLS * g.hex_cell_w + g.grp_gap;
    g.sep2_x = hex_end;
    g.ascii_x = g.sep2_x + g.cw;
    g.ascii_w = NHEX_COLS * g.cw;
    return g;
}

static void nhex_ensure_sel_visible(NoteTab *tab, const NoteHexGeom *g) {
    if (!tab || !g) return;
    i64 sel_row = tab->hex_sel_off / NHEX_COLS;
    if (sel_row < tab->hex_scroll_row) {
        tab->hex_scroll_row = sel_row;
    } else if (sel_row >= tab->hex_scroll_row + (i64)g->vis_rows) {
        tab->hex_scroll_row = sel_row - (i64)g->vis_rows + 1;
    }
    tab->hex_scroll_row = i64_clamp(0, tab->hex_scroll_row, g->max_scroll_row);
}

static void nhex_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                             const NoteHexGeom *g, b32 *out_redraw) {
    if (!app || !tab || !inp || app->focus != FOCUS_EDITOR || inp->ime_active) return;
    if (g->total_bytes <= 0 || inp->key_count <= 0) return;
    i64 max_off = g->total_bytes - 1;
    i64 page_rows = (i64)i32_max(NHEX_PAGE_MIN_ROWS, g->vis_rows - 1);
    b32 moved = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0;
        b32 alt = (m & OS_MOD_ALT) != 0;
        if (alt) continue;

        i64 next = tab->hex_sel_off;
        if (k == OS_KEY_LEFT) {
            next = i64_max(0, next - 1);
            moved = 1;
        } else if (k == OS_KEY_RIGHT) {
            next = i64_min(max_off, next + 1);
            moved = 1;
        } else if (k == OS_KEY_UP) {
            next = i64_max(0, next - NHEX_COLS);
            moved = 1;
        } else if (k == OS_KEY_DOWN) {
            next = i64_min(max_off, next + NHEX_COLS);
            moved = 1;
        } else if (k == OS_KEY_PAGE_UP) {
            next = i64_max(0, next - page_rows * NHEX_COLS);
            tab->hex_scroll_row = i64_clamp(0, tab->hex_scroll_row - page_rows, g->max_scroll_row);
            moved = 1;
        } else if (k == OS_KEY_PAGE_DOWN) {
            next = i64_min(max_off, next + page_rows * NHEX_COLS);
            tab->hex_scroll_row = i64_clamp(0, tab->hex_scroll_row + page_rows, g->max_scroll_row);
            moved = 1;
        } else if (k == OS_KEY_HOME) {
            next = ctrl ? 0 : (next - (next % NHEX_COLS));
            moved = 1;
        } else if (k == OS_KEY_END) {
            next = ctrl ? max_off : i64_min(max_off, next - (next % NHEX_COLS) + (NHEX_COLS - 1));
            moved = 1;
        }
        tab->hex_sel_off = next;
    }

    if (moved) {
        nhex_ensure_sel_visible(tab, g);
        if (out_redraw) *out_redraw = 1;
    }
}

static b32 nhex_hit_byte_cell(const NoteHexGeom *g, const NoteTab *tab, i32 mx, i32 my, i64 *out_off) {
    if (g->total_bytes <= 0 || !ui_region_contains(g->body_r, mx, my)) return 0;
    i64 row = tab->hex_scroll_row + (i64)((my - g->body_r.y) / g->lh);
    if (row < 0 || row >= g->total_rows) return 0;

    i32 col = IDX_NONE;
    if (mx >= g->hex_x && mx < g->sep2_x) {
        for (i32 c = 0; c < NHEX_COLS; ++c) {
            i32 cx = nhex_hex_col_x(g, c);
            if (mx >= cx && mx < cx + g->hex_cell_w) {
                col = c;
                break;
            }
        }
    } else if (mx >= g->ascii_x && mx < g->ascii_x + g->ascii_w) {
        col = (mx - g->ascii_x) / g->cw;
    }

    if (col < 0 || col >= NHEX_COLS) return 0;
    i64 off = row * NHEX_COLS + (i64)col;
    if (off < 0 || off >= g->total_bytes) return 0;
    if (out_off) *out_off = off;
    return 1;
}

static void nhex_vbar_update_and_draw(NoteUi *ui, NoteTab *tab, const NoteHexGeom *g, b32 is_draw) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    Rect sr = g->vbar_r;

    b32 hot = is_draw ? note_vscrollbar_begin(c, inp, ui->f.allow_input, sr)
                      : (ui->f.allow_input && ui_region_contains(sr, inp->mouse_x, inp->mouse_y));
    if (is_draw) draw_rect_fill(c, sr, th->scroll_track);

    if (g->max_scroll_row <= 0 || sr.h <= NHEX_VBAR_MIN_H) {
        tab->hex_dragging_vbar = 0;
        if (is_draw) note_vscrollbar_end(c);
        return;
    }

    i32 thumb_min = i32_min(sr.h, ui_sc(z, (f32)NHEX_VBAR_THUMB_MIN, UI_SCROLL_THUMB_MIN));
    i32 inset = ui_sc(z, (f32)NHEX_VBAR_INSET, 1);
    i32 thumb_w = i32_max(2, sr.w - inset * 2);
    i32 thumb_x = sr.x + (sr.w - thumb_w) / 2;
    f64 ratio = (f64)g->vis_rows / (f64)i64_max(1, g->total_rows);
    i32 thumb_h = i32_clamp(thumb_min, (i32)((f64)sr.h * ratio + (f64)NHEX_HALF_ROUND), sr.h);
    i32 travel = i32_max(1, sr.h - thumb_h);
    f64 pos_frac = f64_clamp(0.0, (f64)tab->hex_scroll_row / (f64)g->max_scroll_row, 1.0);
    i32 thumb_y = sr.y + (i32)(pos_frac * (f64)travel + (f64)NHEX_HALF_ROUND);

    if (!is_draw) {
        if (hot && inp->btn_pressed[OS_MBTN_LEFT]) {
            tab->hex_dragging_vbar = 1;
            b32 on_thumb = (inp->mouse_y >= thumb_y && inp->mouse_y < thumb_y + thumb_h);
            tab->hex_vbar_grab_y = on_thumb ? (inp->mouse_y - thumb_y) : (thumb_h / 2);
        }
        if (!inp->btn_down[OS_MBTN_LEFT]) {
            tab->hex_dragging_vbar = 0;
        } else if (tab->hex_dragging_vbar) {
            i32 np = i32_clamp(0, inp->mouse_y - sr.y - tab->hex_vbar_grab_y, travel);
            f64 frac = (f64)np / (f64)travel;
            tab->hex_scroll_row = i64_clamp(0, (i64)(frac * (f64)g->max_scroll_row + (f64)NHEX_HALF_ROUND),
                                            g->max_scroll_row);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        return;
    }

    if ((hot || tab->hex_dragging_vbar) && ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    Color tc = tab->hex_dragging_vbar ? th->accent_bg
                                      : (hot ? th->scroll_thumb_hot : th->scroll_thumb);
    draw_rect_fill(c, rect_make(thumb_x, thumb_y, thumb_w, thumb_h), tc);
    note_vscrollbar_end(c);
}

static void nhex_draw_header(NoteUi *ui, NoteTab *tab, const NoteHexGeom *g) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, g->fpx);
    i32 ty = g->hdr_r.y + (g->hdr_r.h - fm.line_height) / 2;

    draw_rect_fill(c, g->hdr_r, th->gutter_bg);
    draw_rect_fill(c, rect_get_bottom(g->hdr_r, 1), th->bar_border);

    i32 right_limit = g->hdr_r.x + g->hdr_r.w - g->pad_x;
    i32 btn_fpx = ui_font_px(ui->f.scale, app->tw.font_ui_xs);
    i32 btn_pad_x = i32_max(g->pad_x, ui_sc(ui->f.scale, (f32)NHEX_PAD_X, NHEX_VBAR_MIN_W));
    i32 btn_h = i32_max(1, g->hdr_r.h - NHEX_LINE_PAD_Y);
    i32 btn_y = g->hdr_r.y + (g->hdr_r.h - btn_h) / 2;
    i32 ascii_hdr_end = g->ascii_x + os_text_width(OS_FONT_MONO, g->fpx, STR("ASCII")) + g->cw * 2;

    Str act_lbl = STR_EMPTY;
    NoteViewId act_view = VIEW_RAW;
    if (note_tab_supports_visual_preview(tab)) {
        act_lbl = note_tab_vis_toggle_label(tab);
        act_view = VIEW_VISUAL_PREVIEW;
    } else if (note_tab_can_view(tab, VIEW_BIN_INFO)) {
        act_lbl = STR("Inspector");
        act_view = VIEW_BIN_INFO;
    } else if (!tab->doc.is_binary) {
        act_lbl = STR("Raw Text");
        act_view = VIEW_RAW;
    }
    if (act_lbl.len > 0) {
        i32 bw = os_text_width(OS_FONT_REGULAR, btn_fpx, act_lbl) + btn_pad_x * 2;
        if (right_limit - bw > ascii_hdr_end + g->cw) {
            Rect br = rect_make(right_limit - bw, btn_y, bw, btn_h);
            if (ui_button(&ui->f, br, act_lbl, btn_fpx, 1, 0, act_view == VIEW_VISUAL_PREVIEW, 0).clicked) {
                (void)note_tab_set_view(app, tab, act_view);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
            right_limit = br.x - g->pad_x;
        }
    }

    canvas_push_clip(c, rect_make(g->hdr_r.x, g->hdr_r.y, i32_max(0, right_limit - g->hdr_r.x), g->hdr_r.h));
    draw_text(c, OS_FONT_MONO, g->fpx, g->off_x, ty, STR("Offset"), th->muted_text);

    i32 sel_col = (g->total_bytes > 0) ? (i32)(tab->hex_sel_off % NHEX_COLS) : IDX_NONE;
    for (i32 col = 0; col < NHEX_COLS; ++col) {
        char hx[NHEX_HEX_DIGS];
        nhex_fmt_byte((u8)col, hx);
        Color col_fg = (col == sel_col) ? th->gutter_cur_fg : th->muted_text;
        draw_text(c, OS_FONT_MONO, g->fpx, nhex_hex_col_x(g, col), ty,
                  str_make(hx, NHEX_HEX_DIGS), col_fg);
    }

    draw_text(c, OS_FONT_MONO, g->fpx, g->ascii_x, ty, STR("ASCII"), th->muted_text);

    char sz_buf[NHEX_SIZE_CAP];
    Str sz_s = nhex_fmt_size(g->total_bytes, sz_buf, (isize)sizeof(sz_buf));
    char badge_buf[NHEX_BADGE_CAP];
    if (g->total_bytes > 0) {
        char addr_buf[NHEX_ADDR_BUF_CAP];
        Str addr_s = nhex_fmt_addr((u64)tab->hex_sel_off, g->addr_digs, addr_buf, (isize)sizeof(addr_buf));
        u8 b = doc_byte_at(&tab->doc, tab->hex_sel_off);
        char ch = (b >= NHEX_ASCII_PRINT_LO && b <= NHEX_ASCII_PRINT_HI) ? (char)b : '.';
        cstr_fmt(badge_buf, (isize)sizeof(badge_buf), "Off 0x%.*s | 0x%02X '%c' (%u) | %.*s",
                 (i32)addr_s.len, addr_s.cdata, (u32)b, ch, (u32)b, (i32)sz_s.len, sz_s.cdata);
    } else {
        cstr_fmt(badge_buf, (isize)sizeof(badge_buf), "Empty (0 B)");
    }

    Str badge = str_from_cstr(badge_buf);
    i32 max_badge_w = right_limit - ascii_hdr_end;
    if (max_badge_w > g->cw * NHEX_HALF_COLS) {
        char ell_buf[NHEX_BADGE_CAP];
        Str show = ui_ellipsize_text(badge, OS_FONT_MONO, g->fpx, max_badge_w, ell_buf, (isize)sizeof(ell_buf));
        if (show.len > 0) {
            i32 bw = os_text_width(OS_FONT_MONO, g->fpx, show);
            i32 bx = right_limit - bw;
            draw_text(c, OS_FONT_MONO, g->fpx, bx, ty, show, th->text);
        }
    }
    canvas_pop_clip(c);
}

static void nhex_draw_body(NoteUi *ui, const NoteTab *tab, const NoteHexGeom *g) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    draw_rect_fill(c, g->body_r, th->bg);

    canvas_push_clip(c, g->body_r);

    if (g->total_bytes <= 0) {
        Str msg = STR("Empty file (0 bytes)");
        OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, g->fpx);
        i32 mw = os_text_width(OS_FONT_MONO, g->fpx, msg);
        i32 mx = g->body_r.x + i32_max(g->pad_x, (g->body_r.w - mw) / 2);
        i32 my = g->body_r.y + (g->body_r.h - fm.line_height) / 2;
        draw_text(c, OS_FONT_MONO, g->fpx, mx, my, msg, th->muted_text);
        canvas_pop_clip(c);
        return;
    }

    Color sep_col = th->gutter_border;
    draw_rect_fill(c, rect_make(g->sep1_x, g->body_r.y, 1, g->body_r.h), sep_col);
    draw_rect_fill(c, rect_make(g->sep2_x, g->body_r.y, 1, g->body_r.h), sep_col);

    Color zero_fg = th->muted_text;
    zero_fg.a = NHEX_ZERO_ALPHA;
    Color zebra_bg = rgba(th->text.r, th->text.g, th->text.b, NHEX_ZEBRA_ALPHA);

    i64 sel_row = tab->hex_sel_off / NHEX_COLS;
    i32 max_vis = g->vis_rows + 1;
    u8 row_buf[NHEX_COLS];
    char addr_buf[NHEX_ADDR_BUF_CAP];

    for (i32 r = 0; r < max_vis; ++r) {
        i64 row_idx = tab->hex_scroll_row + (i64)r;
        i64 row_off = row_idx * NHEX_COLS;
        if (row_off >= g->total_bytes) break;

        i32 ry = g->body_r.y + r * g->lh;
        if (ry >= g->body_r.y + g->body_r.h) break;
        i32 ty = ry + g->text_dy;

        Rect row_rect = rect_make(g->body_r.x, ry, g->body_r.w, g->lh);
        if (row_idx == sel_row) {
            draw_rect_fill(c, row_rect, th->cur_line_bg);
        } else if ((row_idx & 1) != 0) {
            draw_rect_fill(c, row_rect, zebra_bg);
        }

        Str addr_s = nhex_fmt_addr((u64)row_off, g->addr_digs, addr_buf, (isize)sizeof(addr_buf));
        draw_text(c, OS_FONT_MONO, g->fpx, g->off_x, ty, addr_s,
                  (row_idx == sel_row) ? th->gutter_cur_fg : th->gutter_fg);

        i64 to_read = i64_min((i64)NHEX_COLS, g->total_bytes - row_off);
        i64 got = doc_read_bytes(&tab->doc, row_off, row_buf, to_read);

        for (i32 col = 0; col < (i32)got; ++col) {
            u8 b = row_buf[col];
            b32 is_sel = ((row_off + (i64)col) == tab->hex_sel_off) ? 1 : 0;
            i32 hx_x = nhex_hex_col_x(g, col);
            i32 as_x = g->ascii_x + col * g->cw;

            char hx[NHEX_HEX_DIGS];
            nhex_fmt_byte(b, hx);

            Color hx_fg = th->text;
            if (is_sel) {
                draw_rect_fill(c, rect_make(hx_x - 1, ry, g->cw * NHEX_HEX_DIGS + NHEX_SEP_PAD, g->lh), th->accent_bg);
                hx_fg = th->accent_fg;
            } else if (b == 0u) {
                hx_fg = zero_fg;
            } else if (b < NHEX_ASCII_PRINT_LO || b > NHEX_ASCII_PRINT_HI) {
                hx_fg = th->syn[SYN_NUMBER];
            }
            draw_text(c, OS_FONT_MONO, g->fpx, hx_x, ty, str_make(hx, NHEX_HEX_DIGS), hx_fg);

            b32 printable = (b >= NHEX_ASCII_PRINT_LO && b <= NHEX_ASCII_PRINT_HI) ? 1 : 0;
            char ch = printable ? (char)b : '.';
            Color as_fg = printable ? th->text : zero_fg;
            if (is_sel) {
                draw_rect_fill(c, rect_make(as_x, ry, g->cw, g->lh), th->accent_bg);
                as_fg = th->accent_fg;
            }
            draw_text(c, OS_FONT_MONO, g->fpx, as_x, ty, str_make(&ch, 1), as_fg);
        }
    }

    canvas_pop_clip(c);
}

void note_hex_toggle(NoteApp *app) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return;

    NoteViewId prev_v = tab->view_id;
    if (tab->hex_mode && tab->doc.is_binary && note_tab_supports_visual_preview(tab)) {
        (void)note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW);
        note_app_set_status(app, note_path_is_3d_model(tab->path) ? "3D Preview: On" : "Visual Preview: On");
        return;
    }
    tab->hex_mode = !tab->hex_mode;
    tab->hex_dragging_vbar = 0;
    if (tab->hex_mode) {
        i64 max_off = i64_max(0, tab->doc.total_bytes - 1);
        tab->hex_sel_off = i64_clamp(0, tab->doc.cursor, max_off);
        i64 sel_row = tab->hex_sel_off / NHEX_COLS;
        tab->hex_scroll_row = i64_max(0, sel_row - NHEX_CENTER_OFFSET);
        note_app_set_status(app, "Hex view enabled");
    } else {
        i64 off = i64_clamp(0, tab->hex_sel_off, tab->doc.total_bytes);
        doc_move_cursor(&tab->doc, off, 0);
        tab->preferred_x_px = IDX_NONE;
        note_app_center_cursor(app, tab);
        note_app_set_status(app, "Hex view disabled");
    }
    note_tab_sync_view_id(tab);
    if (tab->view_id != prev_v) note_tab_hist_record_view(tab, (u32)prev_v, (u32)tab->view_id);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

void note_hex_draw_viewport(NoteUi *ui, Rect ed_r) {
    if (!ui || !ui->app || !ui->f.c || ed_r.w <= 0 || ed_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    NoteTab *tab = note_app_active_tab(app);

    note_surface_begin(c, NOTE_WT_HEX_VIEW, STR("hex_view"), ed_r,
                       UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP);

    if (!tab || tab->is_diff) {
        draw_rect_fill(c, ed_r, ui->th->bg);
        note_surface_end(c);
        return;
    }

    NoteHexGeom g = nhex_calc_geom(app, tab, ed_r);
    i64 max_off = i64_max(0, g.total_bytes - 1);
    tab->hex_sel_off = i64_clamp(0, tab->hex_sel_off, max_off);
    tab->hex_scroll_row = i64_clamp(0, tab->hex_scroll_row, g.max_scroll_row);

    /* Process input before drawing so this frame already reflects user interaction */
    if (ui->f.allow_input) {
        nhex_handle_keys(app, tab, inp, &g, ui->f.needs_redraw);

        if (ui_region_contains(ed_r, inp->mouse_x, inp->mouse_y) &&
            ui_wheel_scroll_i64(&tab->hex_scroll_row, g.max_scroll_row, inp,
                                (f32)NHEX_WHEEL_ROWS, note_effective_scroll_speed(app))) {
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }

        i64 hit_off = 0;
        if (nhex_hit_byte_cell(&g, tab, inp->mouse_x, inp->mouse_y, &hit_off)) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                app->focus = FOCUS_EDITOR;
                tab->hex_sel_off = hit_off;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    }

    nhex_vbar_update_and_draw(ui, tab, &g, 0);
    nhex_draw_header(ui, tab, &g);
    nhex_draw_body(ui, tab, &g);
    nhex_vbar_update_and_draw(ui, tab, &g, 1);

    note_surface_end(c);
}
