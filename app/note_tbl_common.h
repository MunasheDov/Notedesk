#pragma once

/*
 * app/note_tbl_common.h — Shared Cell Editor, Ellipsizing, Sort Icon & Edit-Key Primitives (Pure C11).
 *
 * Included by app/note_md_table.h and app/note_table_view.h to eliminate duplicated inline
 * cell editing, ellipsizing, sort-triangle drawing, and type-to-edit filtering across
 * GFM Markdown pipe tables and the CSV/TSV spreadsheet grid.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_ui.h"
#include "app/note_ime.h"
#include "app/note_sheet_syn.h"

enum {
    NTBL_CMN_SEL_BORDER_W   = 2,
    NTBL_CMN_EDIT_PAD_X_DP  = 6,
    NTBL_CMN_EDIT_PAD_MIN   = 3,
    NTBL_CMN_SORT_TRI_SZ    = 4,
    NTBL_CMN_ELL_EXTRA      = 4,
    NTBL_CMN_MIN_CLIP_PX    = 2,
    NTBL_CMN_CARET_W_MIN    = 2,
    NTBL_CMN_ASCII_CTRL_MAX = 0x20u,
    NTBL_CMN_ASCII_DEL      = 0x7Fu,
    NTBL_CMN_ALPHA_BASE     = 26,
    NTBL_CMN_ALPHA_CAP      = 16,
    NTBL_CMN_SBAR_MIN_H     = 4,
    NTBL_CMN_SBAR_THUMB_MIN = 24,
    NTBL_CMN_SBAR_INSET     = 2,
    NTBL_CMN_BUF_INIT_CAP   = 4096,
    NTBL_CMN_BUF_GROW       = 2,
};

static const f64 NTBL_CMN_HALF_F64 = 0.5;

typedef u8 NoteTblEditAction;
enum {
    NTBL_EDIT_CONTINUE     = 0,
    NTBL_EDIT_CANCEL       = 1,
    NTBL_EDIT_COMMIT_ENTER = 2,
    NTBL_EDIT_COMMIT_TAB   = 3,
};

static inline Str note_tbl_common_fit_cell(Arena *a, OS_FontStyle style, i32 fpx, Str s, i32 max_w) {
    if (!a || s.len <= 0 || max_w <= 0) return STR_EMPTY;
    isize cap = s.len + (isize)NTBL_CMN_ELL_EXTRA;
    char *buf = arena_push_raw(a, char, cap);
    return ui_ellipsize_text(s, style, fpx, max_w, buf, cap);
}

static inline Str md_tbl_fit_cell(Arena *a, OS_FontStyle style, i32 fpx, Str s, i32 max_w) {
    return note_tbl_common_fit_cell(a, style, fpx, s, max_w);
}

static inline void note_tbl_common_draw_sort_tri(SwCanvas *c, i32 cx, i32 cy, b32 desc, Color col) {
    i32 y0 = cy - NTBL_CMN_SORT_TRI_SZ / 2;
    for (i32 r = 0; r < NTBL_CMN_SORT_TRI_SZ; ++r) {
        i32 span = desc ? (NTBL_CMN_SORT_TRI_SZ - 1 - r) : r;
        draw_rect_fill(c, rect_make(cx - span, y0 + r, 1 + span * 2, 1), col);
    }
}

static void note_tbl_common_draw_cell_editor(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                             const OS_Input *inp, TextBox *tb, Rect cr,
                                             Rect outer_clip, OS_FontStyle font, i32 fpx, f32 dpi) {
    draw_rect_fill(c, cr, th->input_bg);
    draw_rect_outline(c, cr, th->accent_bg, NTBL_CMN_SEL_BORDER_W);
    i32 pad_x = ui_sc(dpi, (f32)NTBL_CMN_EDIT_PAD_X_DP, NTBL_CMN_EDIT_PAD_MIN);
    i32 caret_w = ui_sc(dpi, (f32)NTBL_CMN_CARET_W_MIN, NTBL_CMN_CARET_W_MIN);
    Rect inner = rect_pad_xy(cr, pad_x, NTBL_CMN_SEL_BORDER_W);
    Rect clip_r = rect_intersect(outer_clip, inner);
    if (clip_r.w <= NTBL_CMN_MIN_CLIP_PX || clip_r.h <= NTBL_CMN_MIN_CLIP_PX) return;
    OS_FontMetrics fm = os_font_metrics(font, fpx);
    i32 cur_x = os_text_width(font, fpx, str_make(tb->buf, tb->cursor));
    if (cur_x - tb->scroll_x > inner.w - caret_w) tb->scroll_x = i32_max(0, cur_x - (inner.w - caret_w));
    else if (cur_x < tb->scroll_x) tb->scroll_x = cur_x;
    i32 tx = inner.x - tb->scroll_x;
    canvas_push_clip(c, clip_r);
    isize slo = 0;
    isize shi = 0;
    if (textbox_sel_range(tb, &slo, &shi)) {
        i32 sx0 = tx + os_text_width(font, fpx, str_make(tb->buf, slo));
        i32 sx1 = tx + os_text_width(font, fpx, str_make(tb->buf, shi));
        draw_rect_fill(c, rect_make(sx0, inner.y, i32_max(NTBL_CMN_MIN_CLIP_PX, sx1 - sx0), inner.h), th->sel_bg);
    }
    if (tb->len > 0) {
        Str tstr = textbox_str(tb);
        i32 ty = inner.y + (inner.h - fm.line_height) / 2;
        if (app->syntax_highlight && note_sheet_str_is_formula(tstr)) {
            (void)note_sheet_draw_syn_text(c, th, font, fpx, tx, ty, tstr, th->text);
        } else {
            draw_text(c, font, fpx, tx, ty, tstr, th->text);
        }
    }
    if (app->focus == FOCUS_EDITOR && app->popover == POP_NONE && inp->focused) {
        note_ime_draw_and_spot(app, c, th, inp, font, fpx, tx + cur_x, inner.y, inner.h, clip_r, caret_w, th->input_bg);
    }
    canvas_pop_clip(c);
}

static NoteTblEditAction note_tbl_common_handle_edit_keys(NoteApp *app, TextBox *tb,
                                                          const OS_Input *inp, f64 now_sec,
                                                          b32 *out_shift, b32 *out_redraw) {
    if (out_shift) *out_shift = 0;
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        if (k == OS_KEY_ESCAPE) {
            textbox_clear(tb);
            *out_redraw = 1;
            return NTBL_EDIT_CANCEL;
        }
        if (k == OS_KEY_RETURN && (m & OS_MOD_ALT) == 0) {
            if (out_shift) *out_shift = shift;
            return NTBL_EDIT_COMMIT_ENTER;
        }
        if (k == OS_KEY_TAB && (m & (OS_MOD_CTRL | OS_MOD_ALT)) == 0) {
            if (out_shift) *out_shift = shift;
            return NTBL_EDIT_COMMIT_TAB;
        }
    }
    (void)textbox_handle_input(tb, inp, &app->frame, 0);
    if (inp->key_count > 0 || inp->text_len > 0) {
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
    }
    return NTBL_EDIT_CONTINUE;
}

static inline i32 note_tbl_common_hit_col(const i32 *col_w, i32 ncols, i32 base_x, i32 mx, i32 *out_col_x) {
    i32 acc = base_x;
    for (i32 c = 0; c < ncols; ++c) {
        if (mx >= acc && mx < acc + col_w[c]) {
            if (out_col_x) *out_col_x = acc;
            return c;
        }
        acc += col_w[c];
    }
    return IDX_NONE;
}

static inline void note_tbl_common_set_caret_anchor(NoteApp *app, Rect clip_r, Rect cell_r) {
    Rect vis_r = rect_intersect(clip_r, cell_r);
    if (vis_r.w > 0 && vis_r.h > 0) {
        app->caret_anchor_rect = vis_r;
        app->caret_anchor_tab = tab_h_from_idx0(app->active_tab);
        app->caret_anchor_valid = 1;
    }
}

static inline void note_tbl_common_sync_doc_cursor(NoteTab *tab, i64 line_idx) {
    i64 total = doc_total_lines(&tab->doc);
    if (total <= 0) return;
    tab->doc.cursor = doc_offset_from_line(&tab->doc, i64_clamp(0, line_idx, total - 1));
    tab->doc.sel_anchor = tab->doc.cursor;
    tab->doc.has_sel = 0;
    tab->doc.preferred_x = IDX_NONE;
}

static inline void note_tbl_common_after_mut_chrome(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    app->fast_paint.valid = 0;
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
}

static Str note_tbl_common_filter_typed_text(Arena *a, const OS_Input *inp) {
    if (!a || !inp || inp->text_len <= 0 || (inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0) {
        return STR_EMPTY;
    }
    u8 *clean = arena_push_raw(a, u8, (usize)inp->text_len + 1);
    isize clen = 0;
    for (isize i = 0; i < inp->text_len; ++i) {
        u8 b = inp->text_utf8[i];
        if (b >= NTBL_CMN_ASCII_CTRL_MAX && b != NTBL_CMN_ASCII_DEL) clean[clen++] = b;
    }
    return (clen > 0) ? str_make(clean, clen) : STR_EMPTY;
}

static inline Str note_tbl_common_alpha_label(i32 col, char *buf, isize cap) {
    if (!buf || cap <= 0) return STR_EMPTY;
    i32 v = (col < 0) ? 0 : col;
    char rev[NTBL_CMN_ALPHA_CAP];
    isize n = 0;
    while (v >= 0 && n < (isize)NTBL_CMN_ALPHA_CAP) {
        rev[n++] = (char)('A' + (v % NTBL_CMN_ALPHA_BASE));
        v = (v / NTBL_CMN_ALPHA_BASE) - 1;
    }
    isize out_n = isize_min(n, cap - 1);
    for (isize k = 0; k < out_n; ++k) buf[k] = rev[n - 1 - k];
    buf[out_n] = 0;
    return str_make(buf, out_n);
}

static inline b32 note_tbl_common_is_numeric(Str s) {
    Str t = str_trim(s);
    if (!t.data || t.len <= 0) return 0;
    isize p = (t.data[0] == '-' || t.data[0] == '+') ? 1 : 0;
    isize digs = 0;
    while (p < t.len && ascii_is_digit(t.data[p])) {
        p++;
        digs++;
    }
    if (p < t.len && t.data[p] == '.') {
        p++;
        while (p < t.len && ascii_is_digit(t.data[p])) {
            p++;
            digs++;
        }
    }
    if (digs == 0) return 0;
    if (p < t.len && (t.data[p] == 'e' || t.data[p] == 'E')) {
        p++;
        if (p < t.len && (t.data[p] == '-' || t.data[p] == '+')) p++;
        isize ed = 0;
        while (p < t.len && ascii_is_digit(t.data[p])) {
            p++;
            ed++;
        }
        if (ed == 0) return 0;
    }
    return (p == t.len) ? 1 : 0;
}

static inline void note_tbl_common_draw_sbar(NoteUi *ui, Rect sr, b32 horiz, i32 corner_h,
                                             f64 vis_ratio, f64 cur_frac, b32 enabled,
                                             b32 *dragging, i32 *grab_off,
                                             b32 *out_dragged, f64 *out_frac) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    if (out_dragged) *out_dragged = 0;
    b32 hot = note_vscrollbar_begin(c, inp, ui->f.allow_input, sr);
    draw_rect_fill(c, sr, ui->th->scroll_track);
    Rect trk = horiz ? sr : rect_make(sr.x, sr.y, sr.w, i32_max(0, sr.h - corner_h));
    b32 hot_trk = hot && ui_region_contains(trk, inp->mouse_x, inp->mouse_y);
    i32 trk_len = horiz ? trk.w : trk.h;
    if (!enabled || trk_len <= NTBL_CMN_SBAR_MIN_H) {
        if (dragging) *dragging = 0;
        note_vscrollbar_end(c);
        return;
    }
    i32 tmin = i32_min(trk_len, ui_sc(ui->f.scale, (f32)NTBL_CMN_SBAR_THUMB_MIN, UI_SCROLL_THUMB_MIN));
    i32 inset = ui_sc(ui->f.scale, (f32)NTBL_CMN_SBAR_INSET, 1);
    i32 tlen = i32_clamp(tmin, (i32)((f64)trk_len * vis_ratio + NTBL_CMN_HALF_F64), trk_len);
    i32 travel = i32_max(1, trk_len - tlen);
    i32 tbase = horiz ? trk.x : trk.y;
    i32 tpos = tbase + (i32)(f64_clamp(0.0, cur_frac, 1.0) * (f64)travel + NTBL_CMN_HALF_F64);
    i32 axis = horiz ? inp->mouse_x : inp->mouse_y;
    if (hot_trk) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT] && dragging && grab_off) {
            *dragging = 1;
            b32 on_t = (axis >= tpos && axis < tpos + tlen) ? 1 : 0;
            *grab_off = on_t ? (axis - tpos) : (tlen / 2);
        }
    }
    if (dragging && !inp->btn_down[OS_MBTN_LEFT]) *dragging = 0;
    if (dragging && *dragging && grab_off) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        tpos = i32_clamp(tbase, axis - *grab_off, tbase + travel);
        if (out_dragged) *out_dragged = 1;
        if (out_frac) *out_frac = (f64)(tpos - tbase) / (f64)travel;
    }
    Color tc = (dragging && *dragging) ? ui->th->accent_bg
                                       : (hot_trk ? ui->th->scroll_thumb_hot : ui->th->scroll_thumb);
    Rect thumb_r = horiz
        ? rect_make(tpos, trk.y + inset, tlen, i32_max(NTBL_CMN_MIN_CLIP_PX, trk.h - inset * 2))
        : rect_make(trk.x + inset, tpos, i32_max(NTBL_CMN_MIN_CLIP_PX, trk.w - inset * 2), tlen);
    draw_rect_fill(c, thumb_r, tc);
    note_vscrollbar_end(c);
}

typedef struct {
    u8   *data;
    isize len, cap, max_cap;
    b32   failed;
} NoteTblDynBuf;

static inline b32 note_tbl_common_buf_reserve(NoteTblDynBuf *b, isize add) {
    if (b->failed || add < 0 || add > b->max_cap - b->len) {
        b->failed = 1;
        return 0;
    }
    isize need = b->len + add;
    if (need <= b->cap) return 1;
    isize ncap = (b->cap > 0) ? b->cap : (isize)NTBL_CMN_BUF_INIT_CAP;
    while (ncap < need) ncap = (ncap >= b->max_cap / NTBL_CMN_BUF_GROW) ? b->max_cap : (ncap * NTBL_CMN_BUF_GROW);
    u8 *nb = (u8 *)os_mem_realloc(b->data, (usize)ncap);
    if (!nb) {
        b->failed = 1;
        return 0;
    }
    b->data = nb;
    b->cap = ncap;
    return 1;
}

static inline void note_tbl_common_buf_push(NoteTblDynBuf *b, const u8 *src, isize n) {
    if (n > 0 && note_tbl_common_buf_reserve(b, n)) {
        mem_copy(b->data + b->len, src, (usize)n);
        b->len += n;
    }
}

static inline void note_tbl_common_buf_byte(NoteTblDynBuf *b, u8 ch) {
    if (note_tbl_common_buf_reserve(b, 1)) b->data[b->len++] = ch;
}

static inline void note_tbl_common_buf_csv_field(NoteTblDynBuf *b, Str s) {
    if (s.len <= 0) return;
    b32 quote = 0;
    for (isize i = 0; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (ch == ',' || ch == '"' || ch == '\r' || ch == '\n') {
            quote = 1;
            break;
        }
    }
    if (!quote) {
        note_tbl_common_buf_push(b, s.data, s.len);
        return;
    }
    note_tbl_common_buf_byte(b, '"');
    for (isize i = 0; i < s.len && !b->failed; ++i) {
        if (s.data[i] == '"') note_tbl_common_buf_byte(b, '"');
        note_tbl_common_buf_byte(b, s.data[i]);
    }
    note_tbl_common_buf_byte(b, '"');
}
