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
    NHEX_COLS = 16, NHEX_HALF_COLS = 8, NHEX_ADDR_DIGS_32 = 8, NHEX_ADDR_DIGS_48 = 12,
    NHEX_ADDR_DIGS_64 = 16, NHEX_ADDR_BUF_CAP = 24, NHEX_BADGE_CAP = 128, NHEX_SIZE_CAP = 48,
    NHEX_FONT_PX_MIN = 8, NHEX_FONT_PX_MAX = 72, NHEX_LINE_PAD_Y = 4, NHEX_HDR_PAD_Y = 6,
    NHEX_PAD_X = 10, NHEX_PAD_X_MIN = 6, NHEX_MIN_CW = 6, NHEX_HEX_CELL_CHARS = 3,
    NHEX_HEX_DIGS = 2, NHEX_SHIFT_NIB = 4, NHEX_MASK_NIB = 0x0F, NHEX_ASCII_PRINT_LO = 0x20,
    NHEX_ASCII_PRINT_HI = 0x7E, NHEX_ZERO_ALPHA = 115, NHEX_ZEBRA_ALPHA = 10, NHEX_VBAR_MIN_W = 8,
    NHEX_VBAR_MIN_H = 4, NHEX_VBAR_THUMB_MIN = 24, NHEX_VBAR_INSET = 2, NHEX_WHEEL_ROWS = 3,
    NHEX_PAGE_MIN_ROWS = 4, NHEX_CENTER_OFFSET = 4, NHEX_KB_UNIT = 1024, NHEX_SEP_PAD = 2,
    NHEX_UX_SLOTS = 4, NHEX_BAR_NONE = 0, NHEX_BAR_FIND = 1, NHEX_BAR_GOTO = 2,
    NHEX_BAR_MIN_H = 24, NHEX_BAR_TB_MIN_W = 110, NHEX_BAR_TB_MAX_W = 260, NHEX_BAR_GAP_MIN = 4,
    NHEX_PAT_CAP = 256, NHEX_COPY_MAX_BYTES = 1024 * 1024, NHEX_HEX_DEC_BASE = 10,
    NHEX_HEX_BASE = 16, NHEX_HEX_ALPHA_OFF = 10, NHEX_MATCH_ALPHA = 96,
    NHEX_TEST_W = 800, NHEX_TEST_H = 480,
};
static const f32 NHEX_HALF_ROUND = 0.5f, NHEX_BAR_H_DP = 28.0f, NHEX_BAR_TB_W_DP = 210.0f;
static const i64 NHEX_LIM_32BIT = 0xFFFFFFFFll, NHEX_LIM_48BIT = 0xFFFFFFFFFFFFll;

typedef struct {
    u64     tab_uid, use_seq;
    u8      bar_mode;
    b32     bar_focused, has_sel, ascii_pane, dragging_sel;
    TextBox bar_box;
    i64     sel_anchor, last_match_off;
    i32     last_match_len;
    char    bar_status[NHEX_SIZE_CAP];
} NoteHexUxState;

static NoteHexUxState g_nhex_ux_slots[NHEX_UX_SLOTS];
static u64            g_nhex_ux_seq = 0u;

static NoteHexUxState *nhex_ux_get(const NoteTab *tab, b32 create) {
    if (!tab) return 0;
    u64 uid = tab->tab_uid;
    i32 free_i = IDX_NONE;
    i32 old_i = 0;
    for (i32 i = 0; i < NHEX_UX_SLOTS; ++i) {
        if (g_nhex_ux_slots[i].tab_uid == uid && uid != 0u) {
            g_nhex_ux_slots[i].use_seq = ++g_nhex_ux_seq;
            return &g_nhex_ux_slots[i];
        }
        if (g_nhex_ux_slots[i].tab_uid == 0u && free_i < 0) free_i = i;
        if (g_nhex_ux_slots[i].use_seq < g_nhex_ux_slots[old_i].use_seq) old_i = i;
    }
    if (!create) return 0;
    i32 idx = (free_i >= 0) ? free_i : old_i;
    mem_zero(&g_nhex_ux_slots[idx], sizeof(NoteHexUxState));
    g_nhex_ux_slots[idx].tab_uid = uid;
    g_nhex_ux_slots[idx].use_seq = ++g_nhex_ux_seq;
    g_nhex_ux_slots[idx].last_match_off = IDX_NONE;
    return &g_nhex_ux_slots[idx];
}

static inline i32 nhex_nib_val(u8 ch) {
    if (ch >= '0' && ch <= '9') return (i32)(ch - '0');
    if (ch >= 'A' && ch <= 'F') return (i32)(ch - 'A') + NHEX_HEX_ALPHA_OFF;
    if (ch >= 'a' && ch <= 'f') return (i32)(ch - 'a') + NHEX_HEX_ALPHA_OFF;
    return IDX_NONE;
}

static i32 nhex_parse_find_pattern(Str raw, u8 *out_pat, i32 cap) {
    Str q = str_trim(raw);
    if (q.len <= 0 || !out_pat || cap <= 0) return 0;
    if (q.len >= 2 && q.data[0] == '"' && q.data[q.len - 1] == '"') {
        isize n = isize_min(q.len - 2, (isize)cap);
        if (n > 0) mem_copy(out_pat, q.data + 1, (usize)n);
        return (i32)n;
    }
    b32 force_hex = (q.len >= 2 && q.data[0] == '0' && (q.data[1] == 'x' || q.data[1] == 'X')) ? 1 : 0;
    Str hex_s = force_hex ? str_slice(q, 2, q.len) : q;
    b32 all_hex = 1;
    b32 has_sp = 0;
    b32 has_dig_or_up = 0;
    i32 nib_cnt = 0;
    i32 tok_nibs = 0;
    b32 even_toks = 1;
    for (isize i = 0; i < hex_s.len; ++i) {
        u8 ch = hex_s.data[i];
        if (ch == ' ' || ch == '\t') {
            has_sp = 1;
            if (tok_nibs > 0 && (tok_nibs & 1) != 0) even_toks = 0;
            tok_nibs = 0;
            continue;
        }
        if (nhex_nib_val(ch) < 0) {
            all_hex = 0;
            break;
        }
        if ((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F')) has_dig_or_up = 1;
        nib_cnt++;
        tok_nibs++;
    }
    if (tok_nibs > 0 && (tok_nibs & 1) != 0) even_toks = 0;
    b32 as_hex = (all_hex && nib_cnt >= 2 && (nib_cnt & 1) == 0 &&
                  (force_hex || (has_sp && even_toks) || (!has_sp && has_dig_or_up))) ? 1 : 0;
    if (as_hex) {
        i32 out_n = 0;
        i32 hi = IDX_NONE;
        for (isize i = 0; i < hex_s.len && out_n < cap; ++i) {
            i32 v = nhex_nib_val(hex_s.data[i]);
            if (v < 0) continue;
            if (hi < 0) hi = v;
            else {
                out_pat[out_n++] = (u8)((hi << NHEX_SHIFT_NIB) | v);
                hi = IDX_NONE;
            }
        }
        return out_n;
    }
    isize n = isize_min(raw.len, (isize)cap);
    mem_copy(out_pat, raw.data, (usize)n);
    return (i32)n;
}

static b32 nhex_parse_offset(Str raw, i64 *out_off) {
    Str s = str_trim(raw);
    if (s.len <= 0) return 0;
    b32 is_hex = 0;
    if (s.len >= 2 && s.data[0] == '0' && (s.data[1] == 'x' || s.data[1] == 'X')) {
        is_hex = 1;
        s = str_slice(s, 2, s.len);
    } else if (s.len >= 2 && (s.data[s.len - 1] == 'h' || s.data[s.len - 1] == 'H')) {
        is_hex = 1;
        s = str_slice(s, 0, s.len - 1);
    } else {
        for (isize i = 0; i < s.len; ++i) {
            u8 ch = s.data[i];
            if ((ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')) is_hex = 1;
        }
    }
    if (s.len <= 0) return 0;
    u64 acc = 0u;
    u64 base = (u64)(is_hex ? NHEX_HEX_BASE : NHEX_HEX_DEC_BASE);
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '_') continue;
        i32 d = nhex_nib_val(s.data[i]);
        if (d < 0 || (u64)d >= base) return 0;
        if (acc > ((u64)I64_MAX - (u64)d) / base) return 0;
        acc = acc * base + (u64)d;
    }
    if (out_off) *out_off = (i64)acc;
    return 1;
}

static inline void nhex_fmt_byte(u8 b, char out[NHEX_HEX_DIGS]);
static b32 nhex_copy_range(NoteApp *app, const NoteTab *tab, i64 lo, i64 hi, b32 ascii_pane) {
    if (!tab || tab->doc.total_bytes <= 0) return 0;
    i64 max_off = tab->doc.total_bytes - 1;
    lo = i64_clamp(0, lo, max_off);
    hi = i64_clamp(lo, hi, max_off);
    i64 count = i64_min(hi - lo + 1, (i64)NHEX_COPY_MAX_BYTES);
    if (count <= 0) return 0;
    u8 *raw = (u8 *)os_mem_alloc((usize)count);
    if (!raw) return 0;
    i64 got = doc_read_bytes(&tab->doc, lo, raw, count);
    if (got <= 0) {
        os_mem_free(raw);
        return 0;
    }
    if (ascii_pane) {
        char *out = (char *)os_mem_alloc((usize)got + 1);
        if (out) {
            for (i64 i = 0; i < got; ++i) {
                u8 b = raw[i];
                out[i] = (b >= NHEX_ASCII_PRINT_LO && b <= NHEX_ASCII_PRINT_HI) ? (char)b : '.';
            }
            out[got] = 0;
            os_clipboard_set(str_make(out, (isize)got));
            os_mem_free(out);
        }
    } else {
        isize out_len = (isize)(got * NHEX_HEX_CELL_CHARS - 1);
        char *out = (char *)os_mem_alloc((usize)out_len + 1);
        if (out) {
            isize w = 0;
            for (i64 i = 0; i < got; ++i) {
                if (i > 0) out[w++] = ' ';
                nhex_fmt_byte(raw[i], out + w);
                w += NHEX_HEX_DIGS;
            }
            out[w] = 0;
            os_clipboard_set(str_make(out, w));
            os_mem_free(out);
        }
    }
    os_mem_free(raw);
    if (app) {
        note_app_set_status_fmt(app, "Copied %lld byte%s (%s)", got, got == 1 ? "" : "s",
                                ascii_pane ? "ASCII" : "Hex");
    }
    return 1;
}

typedef struct {
    Rect hdr_r, bar_r, body_r, vbar_r;
    i32  fpx, lh, hdr_h, text_dy, cw, pad_x, addr_digs, off_x, off_w, sep1_x;
    i32  hex_x, hex_cell_w, grp_gap, sep2_x, ascii_x, ascii_w, vis_rows;
    i64  total_bytes, total_rows, max_scroll_row;
} NoteHexGeom;

static inline f32 nhex_dpi(const NoteApp *app) { return (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f; }
static inline i32 nhex_font_px(const NoteApp *app) {
    i32 base = app ? i32_clamp(NOTE_FONT_SIZE_MIN, app->editor_font_size, NOTE_FONT_SIZE_MAX) : NOTE_FONT_SIZE_DEF;
    return i32_clamp(NHEX_FONT_PX_MIN, (i32)((f32)base * nhex_dpi(app) + NHEX_HALF_ROUND), NHEX_FONT_PX_MAX);
}
static inline i32 nhex_hex_col_x(const NoteHexGeom *g, i32 col) {
    return g->hex_x + col * g->hex_cell_w + ((col >= NHEX_HALF_COLS) ? g->grp_gap : 0);
}
static inline Str nhex_fmt_addr(u64 val, i32 digs, char *buf, isize cap) {
    static const char kHexDigits[NHEX_COLS] = "0123456789ABCDEF";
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
    static const char kHexDigits[NHEX_COLS] = "0123456789ABCDEF";
    out[0] = kHexDigits[(b >> NHEX_SHIFT_NIB) & NHEX_MASK_NIB];
    out[1] = kHexDigits[b & NHEX_MASK_NIB];
}
static Str nhex_fmt_size(i64 bytes, char *buf, isize cap) {
    if (bytes < (i64)NHEX_KB_UNIT) cstr_fmt(buf, cap, "%lld B", (i64)bytes);
    else if ((f64)bytes / (f64)NHEX_KB_UNIT < (f64)NHEX_KB_UNIT) cstr_fmt(buf, cap, "%.1f KiB", (f64)bytes / (f64)NHEX_KB_UNIT);
    else if ((f64)bytes / ((f64)NHEX_KB_UNIT * (f64)NHEX_KB_UNIT) < (f64)NHEX_KB_UNIT) cstr_fmt(buf, cap, "%.1f MiB", (f64)bytes / ((f64)NHEX_KB_UNIT * (f64)NHEX_KB_UNIT));
    else cstr_fmt(buf, cap, "%.2f GiB", (f64)bytes / ((f64)NHEX_KB_UNIT * (f64)NHEX_KB_UNIT * (f64)NHEX_KB_UNIT));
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
    const NoteHexUxState *ux = nhex_ux_get(tab, 0);
    if (ux && ux->bar_mode != NHEX_BAR_NONE) {
        i32 bh = ui_sc(z, NHEX_BAR_H_DP, NHEX_BAR_MIN_H);
        if (rem.h > bh + g.lh) g.bar_r = rect_cut_top(&rem, bh);
    }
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

static b32 nhex_run_find(NoteApp *app, NoteTab *tab, NoteHexUxState *ux, const NoteHexGeom *g,
                         b32 backward, b32 advance) {
    if (!tab || !ux || tab->doc.total_bytes <= 0) return 0;
    u8 pat[NHEX_PAT_CAP];
    i32 pat_len = nhex_parse_find_pattern(textbox_str(&ux->bar_box), pat, NHEX_PAT_CAP);
    if (pat_len <= 0) {
        ux->last_match_off = IDX_NONE;
        ux->last_match_len = 0;
        ux->bar_status[0] = 0;
        return 0;
    }
    i64 from = tab->hex_sel_off;
    if (advance) {
        if (!backward) from = i64_min(tab->doc.total_bytes, tab->hex_sel_off + 1);
        else from = i64_max(0, tab->hex_sel_off);
    }
    i64 lo = 0;
    i64 hi = 0;
    if (doc_find_next(&tab->doc, str_make(pat, (isize)pat_len), from, 1, backward, &lo, &hi)) {
        tab->hex_sel_off = lo;
        ux->has_sel = 0;
        ux->sel_anchor = lo;
        ux->last_match_off = lo;
        ux->last_match_len = pat_len;
        if (g) nhex_ensure_sel_visible(tab, g);
        else tab->hex_scroll_row = i64_max(0, lo / NHEX_COLS - NHEX_CENTER_OFFSET);
        cstr_fmt(ux->bar_status, (isize)sizeof(ux->bar_status), "0x%llX (%d B)", (u64)lo, pat_len);
        if (app) note_app_set_status_fmt(app, "Found %d-byte match at 0x%llX", pat_len, (u64)lo);
        return 1;
    }
    ux->last_match_off = IDX_NONE;
    ux->last_match_len = 0;
    cstr_copy_cstr(ux->bar_status, (isize)sizeof(ux->bar_status), "Not found");
    if (app) note_app_set_status(app, "Hex pattern not found");
    return 0;
}

static b32 nhex_run_goto(NoteApp *app, NoteTab *tab, NoteHexUxState *ux, const NoteHexGeom *g) {
    if (!tab || !ux || tab->doc.total_bytes <= 0) return 0;
    i64 off = 0;
    if (!nhex_parse_offset(textbox_str(&ux->bar_box), &off)) {
        cstr_copy_cstr(ux->bar_status, (isize)sizeof(ux->bar_status), "Invalid offset");
        return 0;
    }
    i64 max_off = i64_max(0, tab->doc.total_bytes - 1);
    off = i64_clamp(0, off, max_off);
    tab->hex_sel_off = off;
    ux->has_sel = 0;
    ux->sel_anchor = off;
    if (g) nhex_ensure_sel_visible(tab, g);
    else tab->hex_scroll_row = i64_max(0, off / NHEX_COLS - NHEX_CENTER_OFFSET);
    ux->bar_mode = NHEX_BAR_NONE;
    ux->bar_focused = 0;
    ux->bar_status[0] = 0;
    if (app) note_app_set_status_fmt(app, "Jumped to offset 0x%llX (%lld)", (u64)off, off);
    return 1;
}

static void nhex_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                             const NoteHexGeom *g, b32 *out_redraw) {
    if (!app || !tab || !inp || app->focus != FOCUS_EDITOR || inp->ime_active) return;
    if (inp->key_count <= 0 && inp->text_len <= 0) return;
    NoteHexUxState *ux = nhex_ux_get(tab, 1);

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u;
        b32 shift = (m & OS_MOD_SHIFT) != 0u;
        b32 alt = (m & OS_MOD_ALT) != 0u;
        if (ctrl && !shift && !alt && k == OS_KEY_F && ux) {
            if (ux->bar_mode == NHEX_BAR_FIND && ux->bar_focused) {
                ux->bar_mode = NHEX_BAR_NONE;
                ux->bar_focused = 0;
            } else {
                ux->bar_mode = NHEX_BAR_FIND;
                ux->bar_focused = 1;
                ux->bar_status[0] = 0;
                textbox_select_all(&ux->bar_box);
            }
            if (out_redraw) *out_redraw = 1;
            return;
        }
        if (ctrl && !shift && !alt && k == OS_KEY_G && ux) {
            if (ux->bar_mode == NHEX_BAR_GOTO && ux->bar_focused) {
                ux->bar_mode = NHEX_BAR_NONE;
                ux->bar_focused = 0;
            } else {
                ux->bar_mode = NHEX_BAR_GOTO;
                ux->bar_focused = 1;
                ux->bar_status[0] = 0;
                textbox_clear(&ux->bar_box);
            }
            if (out_redraw) *out_redraw = 1;
            return;
        }
        if (k == OS_KEY_ESCAPE && ux && ux->bar_mode != NHEX_BAR_NONE) {
            ux->bar_mode = NHEX_BAR_NONE;
            ux->bar_focused = 0;
            if (out_redraw) *out_redraw = 1;
            return;
        }
        if (k == OS_KEY_F3 && !ctrl && !alt && ux && ux->bar_mode == NHEX_BAR_FIND) {
            (void)nhex_run_find(app, tab, ux, g, shift, 1);
            if (out_redraw) *out_redraw = 1;
            return;
        }
    }

    if (ux && ux->bar_mode != NHEX_BAR_NONE && ux->bar_focused) {
        b32 submit = 0;
        b32 ch = textbox_handle_input(&ux->bar_box, inp, &app->frame, &submit);
        if (ch) ux->bar_status[0] = 0;
        if (submit) {
            b32 shift = 0;
            for (isize i = 0; i < inp->key_count; ++i) {
                if (inp->keys[i].key == OS_KEY_RETURN && (inp->keys[i].mods & OS_MOD_SHIFT) != 0u) shift = 1;
            }
            if (ux->bar_mode == NHEX_BAR_FIND) (void)nhex_run_find(app, tab, ux, g, shift, 1);
            else (void)nhex_run_goto(app, tab, ux, g);
        }
        if ((ch || submit) && out_redraw) *out_redraw = 1;
        return;
    }

    if (g->total_bytes <= 0 || inp->key_count <= 0) return;
    i64 max_off = g->total_bytes - 1;
    i64 page_rows = (i64)i32_max(NHEX_PAGE_MIN_ROWS, g->vis_rows - 1);
    b32 moved = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u;
        b32 shift = (m & OS_MOD_SHIFT) != 0u;
        b32 alt = (m & OS_MOD_ALT) != 0u;
        if (alt) continue;

        if (ctrl && !shift && k == OS_KEY_C) {
            i64 lo = (ux && ux->has_sel) ? i64_min(ux->sel_anchor, tab->hex_sel_off) : tab->hex_sel_off;
            i64 hi = (ux && ux->has_sel) ? i64_max(ux->sel_anchor, tab->hex_sel_off) : tab->hex_sel_off;
            (void)nhex_copy_range(app, tab, lo, hi, ux ? ux->ascii_pane : 0);
            if (out_redraw) *out_redraw = 1;
            continue;
        }
        if (k == OS_KEY_TAB && !ctrl && ux) {
            ux->ascii_pane = !ux->ascii_pane;
            if (out_redraw) *out_redraw = 1;
            continue;
        }

        i64 next = tab->hex_sel_off;
        b32 is_nav = 0;
        if (k == OS_KEY_LEFT) {
            next = i64_max(0, next - 1);
            is_nav = 1;
        } else if (k == OS_KEY_RIGHT) {
            next = i64_min(max_off, next + 1);
            is_nav = 1;
        } else if (k == OS_KEY_UP) {
            next = i64_max(0, next - NHEX_COLS);
            is_nav = 1;
        } else if (k == OS_KEY_DOWN) {
            next = i64_min(max_off, next + NHEX_COLS);
            is_nav = 1;
        } else if (k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) {
            i64 dir = (k == OS_KEY_PAGE_DOWN) ? 1 : -1;
            i64 sel_row = next / NHEX_COLS;
            b32 sel_vis = (sel_row >= tab->hex_scroll_row && sel_row < tab->hex_scroll_row + (i64)g->vis_rows) ? 1 : 0;
            i64 prev_top = tab->hex_scroll_row;
            tab->hex_scroll_row = i64_clamp(0, prev_top + dir * page_rows, g->max_scroll_row);
            if (sel_vis) {
                next = i64_clamp(0, next + dir * page_rows * NHEX_COLS, max_off);
            } else {
                i64 row = (dir > 0 && tab->hex_scroll_row == prev_top) ? (g->total_rows - 1) : tab->hex_scroll_row;
                next = i64_clamp(0, row * NHEX_COLS + (next % NHEX_COLS), max_off);
            }
            is_nav = 1;
        } else if (k == OS_KEY_HOME) {
            next = ctrl ? 0 : (next - (next % NHEX_COLS));
            is_nav = 1;
        } else if (k == OS_KEY_END) {
            next = ctrl ? max_off : i64_min(max_off, next - (next % NHEX_COLS) + (NHEX_COLS - 1));
            is_nav = 1;
        }
        if (is_nav) {
            if (ux) {
                if (shift) {
                    if (!ux->has_sel) ux->sel_anchor = tab->hex_sel_off;
                    ux->has_sel = 1;
                } else {
                    ux->has_sel = 0;
                    ux->sel_anchor = next;
                }
            }
            tab->hex_sel_off = next;
            moved = 1;
        }
    }

    if (moved) {
        nhex_ensure_sel_visible(tab, g);
        if (out_redraw) *out_redraw = 1;
    }
}

static b32 nhex_hit_byte_cell_ex(const NoteHexGeom *g, const NoteTab *tab, i32 mx, i32 my,
                                 i64 *out_off, b32 *out_ascii) {
    if (g->total_bytes <= 0 || !ui_region_contains(g->body_r, mx, my)) return 0;
    i64 row = tab->hex_scroll_row + (i64)((my - g->body_r.y) / g->lh);
    if (row < 0 || row >= g->total_rows) return 0;

    i32 col = IDX_NONE;
    b32 is_asc = 0;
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
        is_asc = 1;
    }

    if (col < 0 || col >= NHEX_COLS) return 0;
    i64 off = row * NHEX_COLS + (i64)col;
    if (off < 0 || off >= g->total_bytes) return 0;
    if (out_off) *out_off = off;
    if (out_ascii) *out_ascii = is_asc;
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

static void nhex_draw_ux_bar(NoteUi *ui, NoteTab *tab, const NoteHexGeom *g) {
    NoteHexUxState *ux = nhex_ux_get(tab, 0);
    if (!ux || ux->bar_mode == NHEX_BAR_NONE || g->bar_r.w <= 0 || g->bar_r.h <= 0) return;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs);
    i32 gap = ui_sc(z, (f32)NHEX_BAR_GAP_MIN, NHEX_BAR_GAP_MIN);
    i32 bpad = ui_sc(z, (f32)NHEX_PAD_X, NHEX_PAD_X_MIN);

    draw_rect_fill(c, g->bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(g->bar_r, 1), th->bar_border);
    Rect rem = rect_pad_xy(rect_make(g->bar_r.x, g->bar_r.y, g->bar_r.w, i32_max(1, g->bar_r.h - 1)), g->pad_x, 2);

    i32 close_w = i32_max(rem.h, NHEX_BAR_MIN_H);
    if (rem.w >= close_w) {
        if (ui_icon_button(&ui->f, rect_cut_right(&rem, close_w), DRAW_ICON_CLOSE, 1, 0, 0, 0).clicked) {
            ux->bar_mode = NHEX_BAR_NONE;
            ux->bar_focused = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            return;
        }
        (void)rect_cut_right(&rem, gap);
    }

    Str lbl = (ux->bar_mode == NHEX_BAR_FIND) ? STR("Find:") : STR("Offset:");
    i32 lw = os_text_width(OS_FONT_BOLD, f11, lbl) + gap;
    if (rem.w > lw) {
        Rect lr = rect_cut_left(&rem, lw);
        OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, f11);
        draw_text(c, OS_FONT_BOLD, f11, lr.x, lr.y + (lr.h - fm.line_height) / 2, lbl, th->text);
    }

    i32 tb_w = i32_clamp(NHEX_BAR_TB_MIN_W, ui_sc(z, NHEX_BAR_TB_W_DP, NHEX_BAR_TB_MIN_W),
                         i32_min(NHEX_BAR_TB_MAX_W, i32_max(NHEX_BAR_TB_MIN_W, rem.w / 2)));
    if (rem.w >= tb_w) {
        Str ph = (ux->bar_mode == NHEX_BAR_FIND) ? STR("4D 5A / 0x4D5A / ASCII\xE2\x80\xA6") : STR("0x1A0 / 1a0h / decimal");
        if (ui_textbox(&ui->f, rect_cut_left(&rem, tb_w), &ux->bar_box, ph, ux->bar_focused)) {
            ux->bar_focused = 1;
            ui->app->focus = FOCUS_EDITOR;
            ui->app->anchors.textbox_clicked = 1;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&rem, gap);
    }

    if (ux->bar_mode == NHEX_BAR_FIND) {
        i32 pw = os_text_width(OS_FONT_REGULAR, f11, STR("Prev")) + bpad;
        if (rem.w >= pw && ui_button(&ui->f, rect_cut_left(&rem, pw), STR("Prev"), f11, ux->bar_box.len > 0, 0, 0, 0).clicked) {
            (void)nhex_run_find(ui->app, tab, ux, g, 1, 1);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&rem, gap);
        i32 nw = os_text_width(OS_FONT_REGULAR, f11, STR("Next")) + bpad;
        if (rem.w >= nw && ui_button(&ui->f, rect_cut_left(&rem, nw), STR("Next"), f11, ux->bar_box.len > 0, 0, 0, 0).clicked) {
            (void)nhex_run_find(ui->app, tab, ux, g, 0, 1);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&rem, gap);
    } else {
        i32 gw = os_text_width(OS_FONT_REGULAR, f11, STR("Go")) + bpad;
        if (rem.w >= gw && ui_button(&ui->f, rect_cut_left(&rem, gw), STR("Go"), f11, ux->bar_box.len > 0, 0, 1, 0).clicked) {
            (void)nhex_run_goto(ui->app, tab, ux, g);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&rem, gap);
    }

    if (ux->bar_status[0] && rem.w > gap * 2) {
        OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, f11);
        canvas_push_clip(c, rem);
        draw_text(c, OS_FONT_REGULAR, f11, rem.x, rem.y + (rem.h - fm.line_height) / 2,
                  str_from_cstr(ux->bar_status),
                  (ux->bar_status[0] == 'N' || ux->bar_status[0] == 'I') ? th->danger_fg : th->muted_text);
        canvas_pop_clip(c);
    }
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
    const NoteHexUxState *ux = nhex_ux_get(tab, 0);
    i64 rng_lo = (ux && ux->has_sel) ? i64_min(ux->sel_anchor, tab->hex_sel_off) : tab->hex_sel_off;
    i64 rng_hi = (ux && ux->has_sel) ? i64_max(ux->sel_anchor, tab->hex_sel_off) : tab->hex_sel_off;
    b32 has_rng = (ux && ux->has_sel && rng_hi > rng_lo) ? 1 : 0;
    b32 has_m = (ux && ux->bar_mode == NHEX_BAR_FIND && ux->last_match_off >= 0 && ux->last_match_len > 0) ? 1 : 0;
    i64 m_lo = has_m ? ux->last_match_off : IDX_NONE;
    i64 m_hi = has_m ? (ux->last_match_off + (i64)ux->last_match_len - 1) : IDX_NONE;
    Color match_bg = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, NHEX_MATCH_ALPHA);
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
            i64 boff = row_off + (i64)col;
            b32 is_sel = (boff == tab->hex_sel_off) ? 1 : 0;
            b32 in_rng = (has_rng && boff >= rng_lo && boff <= rng_hi) ? 1 : 0;
            b32 in_m = (has_m && boff >= m_lo && boff <= m_hi) ? 1 : 0;
            i32 hx_x = nhex_hex_col_x(g, col);
            i32 as_x = g->ascii_x + col * g->cw;

            char hx[NHEX_HEX_DIGS];
            nhex_fmt_byte(b, hx);

            Color hx_fg = th->text;
            if (is_sel) {
                draw_rect_fill(c, rect_make(hx_x - 1, ry, g->cw * NHEX_HEX_DIGS + NHEX_SEP_PAD, g->lh), th->accent_bg);
                hx_fg = th->accent_fg;
            } else {
                if (in_rng) draw_rect_fill(c, rect_make(hx_x - 1, ry, g->hex_cell_w, g->lh), th->sel_bg);
                else if (in_m) draw_rect_fill(c, rect_make(hx_x - 1, ry, g->cw * NHEX_HEX_DIGS + NHEX_SEP_PAD, g->lh), match_bg);
                if (b == 0u) hx_fg = zero_fg;
                else if (b < NHEX_ASCII_PRINT_LO || b > NHEX_ASCII_PRINT_HI) hx_fg = th->syn[SYN_NUMBER];
            }
            draw_text(c, OS_FONT_MONO, g->fpx, hx_x, ty, str_make(hx, NHEX_HEX_DIGS), hx_fg);

            b32 printable = (b >= NHEX_ASCII_PRINT_LO && b <= NHEX_ASCII_PRINT_HI) ? 1 : 0;
            char ch = printable ? (char)b : '.';
            Color as_fg = printable ? th->text : zero_fg;
            if (is_sel) {
                draw_rect_fill(c, rect_make(as_x, ry, g->cw, g->lh), th->accent_bg);
                as_fg = th->accent_fg;
            } else if (in_rng) {
                draw_rect_fill(c, rect_make(as_x, ry, g->cw, g->lh), th->sel_bg);
            } else if (in_m) {
                draw_rect_fill(c, rect_make(as_x, ry, g->cw, g->lh), match_bg);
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
    NoteHexUxState *ux = nhex_ux_get(tab, 1);
    if (ui->f.allow_input) {
        nhex_handle_keys(app, tab, inp, &g, ui->f.needs_redraw);
        g = nhex_calc_geom(app, tab, ed_r);

        if (ui_region_contains(ed_r, inp->mouse_x, inp->mouse_y) &&
            ui_wheel_scroll_i64(&tab->hex_scroll_row, g.max_scroll_row, inp,
                                (f32)NHEX_WHEEL_ROWS, note_effective_scroll_speed(app))) {
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }

        i64 hit_off = 0;
        b32 hit_asc = 0;
        if (nhex_hit_byte_cell_ex(&g, tab, inp->mouse_x, inp->mouse_y, &hit_off, &hit_asc)) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                app->focus = FOCUS_EDITOR;
                if (ux) {
                    ux->bar_focused = 0;
                    ux->ascii_pane = hit_asc;
                    if ((inp->mods & OS_MOD_SHIFT) != 0u) {
                        if (!ux->has_sel) ux->sel_anchor = tab->hex_sel_off;
                        ux->has_sel = 1;
                    } else {
                        ux->sel_anchor = hit_off;
                        ux->has_sel = 0;
                        ux->dragging_sel = 1;
                    }
                }
                tab->hex_sel_off = hit_off;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
        if (ux && ux->dragging_sel) {
            if (!inp->btn_down[OS_MBTN_LEFT]) {
                ux->dragging_sel = 0;
            } else if (nhex_hit_byte_cell_ex(&g, tab, inp->mouse_x, inp->mouse_y, &hit_off, 0) &&
                       hit_off != tab->hex_sel_off) {
                ux->has_sel = 1;
                tab->hex_sel_off = hit_off;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    }

    nhex_vbar_update_and_draw(ui, tab, &g, 0);
    nhex_draw_header(ui, tab, &g);
    if (g.bar_r.h > 0) nhex_draw_ux_bar(ui, tab, &g);
    nhex_draw_body(ui, tab, &g);
    nhex_vbar_update_and_draw(ui, tab, &g, 1);

    note_surface_end(c);
}

/* ---- Public Test Hooks ---- */

i32 note_hex_parse_pattern_pub(Str query, u8 *out_buf, i32 cap) {
    return nhex_parse_find_pattern(query, out_buf, cap);
}

b32 note_hex_parse_offset_pub(Str query, i64 *out_off) {
    return nhex_parse_offset(query, out_off);
}

b32 note_hex_find_pub(NoteApp *app, NoteTab *tab, Str query, b32 backward, i64 *out_off) {
    NoteHexUxState *ux = nhex_ux_get(tab, 1);
    if (!tab || !ux) return 0;
    ux->bar_mode = NHEX_BAR_FIND;
    textbox_set(&ux->bar_box, query);
    b32 ok = nhex_run_find(app, tab, ux, 0, backward, 0);
    if (ok && out_off) *out_off = tab->hex_sel_off;
    return ok;
}

b32 note_hex_copy_range_pub(NoteApp *app, const NoteTab *tab, i64 lo, i64 hi, b32 ascii_pane) {
    return nhex_copy_range(app, tab, lo, hi, ascii_pane);
}

void note_hex_handle_keys_pub(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw) {
    NoteHexGeom g = nhex_calc_geom(app, tab, rect_make(0, 0, NHEX_TEST_W, NHEX_TEST_H));
    nhex_handle_keys(app, tab, inp, &g, out_redraw);
}
