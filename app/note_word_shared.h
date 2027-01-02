#pragma once

/*
 * app/note_word_shared.h — Shared Markdown Block/Inline Format Scanners & Dock Header (Pure C11).
 *
 * Included by note_word_fmt.h, note_gdocs.h, note_word_codes.h, and note_word_outline.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

enum {
    WORD_FMT_BOLD         = 1u << 0,
    WORD_FMT_ITALIC       = 1u << 1,
    WORD_FMT_UNDERLINE    = 1u << 2,
    WORD_FMT_STRIKE       = 1u << 3,
    WORD_FMT_HIGHLIGHT    = 1u << 4,
    WORD_FMT_CODE         = 1u << 5,
    WORD_FMT_H1           = 1u << 6,
    WORD_FMT_H2           = 1u << 7,
    WORD_FMT_H3           = 1u << 8,
    WORD_FMT_NORMAL       = 1u << 9,
    WORD_FMT_ALIGN_LEFT   = 1u << 10,
    WORD_FMT_ALIGN_CENTER = 1u << 11,
    WORD_FMT_ALIGN_RIGHT  = 1u << 12,
    WORD_FMT_ALIGN_JUST   = 1u << 13,
    WORD_FMT_BULLET       = 1u << 14,
    WORD_FMT_NUMBERED     = 1u << 15,
    WORD_FMT_CHECKBOX     = 1u << 16,
    WORD_FMT_QUOTE        = 1u << 17,
    WORD_FMT_INLINE_MASK  = (WORD_FMT_BOLD | WORD_FMT_ITALIC | WORD_FMT_UNDERLINE |
                             WORD_FMT_STRIKE | WORD_FMT_HIGHLIGHT | WORD_FMT_CODE),
};

enum {
    WSH_MAX_HEAD_IND = 3,
    WSH_MAX_HEAD_LVL = 6,
    WSH_H3_LVL       = 3,
    WSH_MAX_ORD_DIGS = 6,
    WSH_CHK_LEN      = 3,
};

typedef struct {
    i32   kind;
    isize ind_end;
    isize pfx_end;
    i32   head_lvl;
    b32   check_done;
} NoteWordBlockPrefix;

static inline b32 note_word_find_enclosing_tag(Str line, isize pos, Str open, Str close,
                                               isize *out_s, isize *out_e) {
    if (line.len < open.len + close.len) return 0;
    b32 single_star = (open.len == 1 && open.data[0] == '*' && close.len == 1 && close.data[0] == '*');
    b32 double_star = (open.len == 2 && open.data[0] == '*' && open.data[1] == '*' &&
                       close.len == 2 && close.data[0] == '*' && close.data[1] == '*');
    isize p = 0;
    b32 in_span = 0;
    isize span_s = 0;
    b32 span_triple = 0;
    while (p < line.len) {
        if (line.data[p] == '\\' && p + 1 < line.len) {
            p += 2;
            continue;
        }
        if (!in_span) {
            if (p + open.len <= line.len && str_eq_nocase(str_slice(line, p, p + open.len), open)) {
                b32 is_triple = (p + 2 < line.len && line.data[p] == '*' && line.data[p + 1] == '*' && line.data[p + 2] == '*');
                if (single_star && p + 1 < line.len && line.data[p + 1] == '*' && !is_triple) {
                    p += 2;
                    continue;
                }
                in_span = 1;
                span_s = p;
                span_triple = (single_star || double_star) && is_triple;
                p += open.len;
                continue;
            }
        } else if (p + close.len <= line.len && str_eq_nocase(str_slice(line, p, p + close.len), close)) {
            if (single_star && p + 1 < line.len && line.data[p + 1] == '*') {
                if (span_triple && p + 2 < line.len && line.data[p + 2] == '*') {
                    p += 2;
                } else {
                    p += 2;
                    continue;
                }
            } else if (double_star && span_triple && p + 2 < line.len && line.data[p + 2] == '*') {
                p += 1;
            }
            isize span_e = p + close.len;
            if (pos >= span_s + open.len && pos <= p) {
                if (out_s) *out_s = span_s;
                if (out_e) *out_e = span_e;
                return 1;
            }
            in_span = 0;
            span_triple = 0;
            p = span_e;
            continue;
        }
        p++;
    }
    return 0;
}

static inline b32 note_word_pos_in_tag_pair(Str line, isize pos, Str open, Str close) {
    return note_word_find_enclosing_tag(line, pos, open, close, 0, 0);
}

static inline NoteWordBlockPrefix note_word_parse_block_prefix(Str line, b32 single_space_after) {
    NoteWordBlockPrefix res = {0};
    isize ind = 0;
    while (ind < line.len && (line.data[ind] == ' ' || line.data[ind] == '\t')) ind++;
    res.ind_end = ind;
    res.pfx_end = ind;
    if (ind >= line.len) return res;

    if ((single_space_after || ind <= WSH_MAX_HEAD_IND) && line.data[ind] == '#') {
        isize hp = ind;
        while (hp < line.len && line.data[hp] == '#' && hp - ind < WSH_MAX_HEAD_LVL) hp++;
        i32 lvl = (i32)(hp - ind);
        if (lvl > 0 && (hp == line.len || line.data[hp] == ' ' || line.data[hp] == '\t')) {
            if (single_space_after) {
                if (hp < line.len) hp++;
            } else {
                while (hp < line.len && (line.data[hp] == ' ' || line.data[hp] == '\t')) hp++;
            }
            res.ind_end = 0;
            res.pfx_end = hp;
            res.head_lvl = lvl;
            res.kind = WORD_FMT_H1;
            return res;
        }
    }
    if (line.data[ind] == '>') {
        isize qp = ind + 1;
        if (qp < line.len && line.data[qp] == ' ') qp++;
        res.pfx_end = qp;
        res.kind = WORD_FMT_QUOTE;
        return res;
    }
    if (ind + 1 < line.len && (line.data[ind] == '-' || line.data[ind] == '*' || line.data[ind] == '+') &&
        (line.data[ind + 1] == ' ' || line.data[ind + 1] == '\t')) {
        isize ap = ind + 2;
        if (ap + WSH_CHK_LEN <= line.len && line.data[ap] == '[' && line.data[ap + 2] == ']' &&
            (line.data[ap + 1] == ' ' || line.data[ap + 1] == 'x' || line.data[ap + 1] == 'X')) {
            isize cp = ap + WSH_CHK_LEN;
            if (cp < line.len && (line.data[cp] == ' ' || (!single_space_after && line.data[cp] == '\t'))) cp++;
            res.pfx_end = cp;
            res.check_done = (line.data[ap + 1] != ' ') ? 1 : 0;
            res.kind = WORD_FMT_CHECKBOX;
            return res;
        }
        res.pfx_end = ap;
        res.kind = WORD_FMT_BULLET;
        return res;
    }
    if (ascii_is_digit(line.data[ind])) {
        isize dp = ind;
        while (dp < line.len && ascii_is_digit(line.data[dp]) && dp - ind < WSH_MAX_ORD_DIGS) dp++;
        if (dp > ind && dp + 1 < line.len && (line.data[dp] == '.' || line.data[dp] == ')') &&
            (line.data[dp + 1] == ' ' || line.data[dp + 1] == '\t')) {
            res.pfx_end = dp + 2;
            res.kind = WORD_FMT_NUMBERED;
            return res;
        }
    }
    return res;
}

static inline u32 note_word_scan_inline_flags(Str line, isize pos) {
    u32 fl = 0u;
    if (note_word_pos_in_tag_pair(line, pos, STR("**"), STR("**"))) fl |= WORD_FMT_BOLD;
    if (note_word_pos_in_tag_pair(line, pos, STR("*"), STR("*"))) fl |= WORD_FMT_ITALIC;
    if (note_word_pos_in_tag_pair(line, pos, STR("<u>"), STR("</u>"))) fl |= WORD_FMT_UNDERLINE;
    if (note_word_pos_in_tag_pair(line, pos, STR("~~"), STR("~~"))) fl |= WORD_FMT_STRIKE;
    if (note_word_pos_in_tag_pair(line, pos, STR("=="), STR("=="))) fl |= WORD_FMT_HIGHLIGHT;
    if (note_word_pos_in_tag_pair(line, pos, STR("`"), STR("`"))) fl |= WORD_FMT_CODE;
    return fl;
}

static inline u32 note_word_detect_cursor_fmt(const NoteTab *tab, u8 *lbuf,
                                              b32 normal_on_block, i64 *out_cur_ln) {
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    if (out_cur_ln) *out_cur_ln = cur_ln;
    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    Str line = str_make(lbuf, (isize)lread);
    isize rel = (isize)i64_clamp(0, tab->doc.cursor - lstart, lread);

    u32 fl = 0u;
    NoteWordBlockPrefix bp = note_word_parse_block_prefix(line, 0);
    if (bp.kind == WORD_FMT_H1) {
        if (bp.head_lvl == 1) fl |= WORD_FMT_H1;
        else if (bp.head_lvl == 2) fl |= WORD_FMT_H2;
        else if (bp.head_lvl == WSH_H3_LVL) fl |= WORD_FMT_H3;
        else if (!normal_on_block) fl |= WORD_FMT_NORMAL;
    } else if (bp.kind != 0) {
        fl |= (u32)bp.kind;
        if (normal_on_block) fl |= WORD_FMT_NORMAL;
    } else {
        fl |= WORD_FMT_NORMAL;
    }
    return fl | note_word_scan_inline_flags(line, rel);
}

static inline b32 note_word_draw_dock_hdr(NoteUi *ui, Rect *io_body, f32 hdr_dp, i32 hdr_min,
                                          f32 close_dp, i32 close_min, Str tip, b32 tip_below,
                                          Rect *out_hdr) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 hdr_h = ui_sc(z, hdr_dp, hdr_min);
    Rect hdr = rect_cut_top(io_body, hdr_h);
    draw_rect_fill(c, hdr, th->tab_bg);
    draw_rect_fill(c, rect_cut_top(io_body, 1), th->bar_border);

    b32 closed = 0;
    i32 cw = i32_max(hdr.h, ui_sc(z, close_dp, close_min));
    if (hdr.w >= cw) {
        Rect close_r = rect_cut_right(&hdr, cw);
        UiBtnResult cr = ui_icon_button(&ui->f, close_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
        if (!cr.hovered) {
            draw_rect_fill(c, rect_make(close_r.x, close_r.y, 1, close_r.h), th->bar_border);
        } else {
            i32 ty = tip_below ? (close_r.y + close_r.h) : close_r.y;
            note_set_hover_tooltip(app, tip, close_r.x + close_r.w / 2, ty, tip_below, ui->now_sec);
            app->anchors.hit_tooltip = 1;
        }
        if (cr.clicked) {
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
            closed = 1;
        }
    }
    if (out_hdr) *out_hdr = hdr;
    return closed;
}
