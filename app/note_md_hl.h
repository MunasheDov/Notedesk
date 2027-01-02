#pragma once

/*
 * app/note_md_hl.h — Exact Rendered-Geometry Highlighting (Agent Overlays & Find Matches)
 *                    for WYSIWYG Markdown Inline Prose, Fenced Code Blocks, GFM Pipe Tables,
 *                    and CSV/TSV Spreadsheet Table View (Pure C11).
 *
 * Included by app/note_md_wysiwyg.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_table.h"

enum {
    MD_HL_MAX_RECTS      = 64,
    MD_HL_MIN_W          = 2,
    MD_HL_HEAD_MARK_W    = 8,
    MD_HL_ELLIPSIS_BYTES = 3,
    MD_HL_BULLET_STYLES  = 3,
    MD_HL_BULLET_SQ_MIN  = 4,
    MD_HL_SEL_TINT_ALPHA = 96,
    MD_WORD_FI_DIV       = 3,
    MD_WORD_H1_PAD_TOP   = 10,
    MD_WORD_HN_PAD_TOP   = 6,
    MD_WORD_H_PAD_BOT    = 4,
    MD_WORD_P_PAD_BOT    = 3,
    MD_WORD_PAD_MIN      = 2,
};

static const f32 MD_HL_RING_RAD_ADD   = 0.3f;
static const f32 MD_HL_RING_BORDER_W  = 1.15f;
static const f32 MD_HL_SQ_SIZE_MULT   = 1.75f;
static const f32 MD_HL_ROUND_HALF     = 0.5f;

typedef struct {
    i32   x0;
    i32   x1;
    i32   y;
    i32   h;
    Color fill;
    Color edge;
    i32   under_h;
    b32   is_ovl;
} MdHlRect;

typedef struct {
    b32   active;
    isize q_lo;
    isize q_hi;
    b32   has_lo;
    b32   has_hi;
    i32   x0;
    i32   x1;
} MdSpanQuery;

typedef struct {
    b32             hit;
    Str             url;
    Rect            rect;
    b32             want_offset;
    b32             found_offset;
    i32             target_x_26_6;
    isize           hit_byte;
    MdSpanQuery     span_q;
    const MdHlRect *hls;
    i32             hl_count;
    i32             just_sp_26_6;
} MdLinkHit;

typedef struct {
    Str raw;
    i32 raw_s;
    i32 raw_e;
} MdTblCellSpan;

static i32 md_draw_inline_runs(SwCanvas *c, const ThemePalette *th, Str seg, i32 base_x, i32 text_y,
                               i32 row_y, i32 row_h, OS_FontStyle base_style, i32 px, f32 dpi, i32 tab_w,
                               Color base_col, TextDeco base_deco, b32 has_bg, u32 bg_px,
                               const OS_Input *inp, MdLinkHit *out_link);

/* ---- Shared Selection Clipping & Styled Multi-Cursor Selection ---- */

static inline b32 md_wy_clip_sel_row(i64 line_doc_start, i32 seg_start, i32 seg_end,
                                     b32 is_last_subrow, i64 slo, i64 shi,
                                     i64 *out_lo, i64 *out_hi, b32 *out_past_eol) {
    if (shi <= slo) return 0;
    i64 row_lo = line_doc_start + (i64)seg_start;
    i64 row_hi = line_doc_start + (i64)seg_end;
    i64 ov_lo = i64_max(slo, row_lo);
    i64 ov_hi = i64_min(shi, row_hi);
    b32 past_eol = is_last_subrow && slo <= row_hi && shi > row_hi;
    if (ov_hi <= ov_lo && !past_eol) return 0;
    *out_lo = ov_lo;
    *out_hi = ov_hi;
    *out_past_eol = past_eol;
    return 1;
}

static b32 note_draw_sel_span_style(SwCanvas *c, const ThemePalette *th, Str lstr,
                                    i64 line_doc_start, i32 seg_start, i32 seg_end,
                                    b32 is_last_subrow, i64 slo, i64 shi,
                                    i32 base_x, i32 row_y, i32 lh,
                                    OS_FontStyle font_st, i32 fpx, i32 eff_tab_w) {
    i64 ov_lo = 0;
    i64 ov_hi = 0;
    b32 past_eol = 0;
    if (!md_wy_clip_sel_row(line_doc_start, seg_start, seg_end, is_last_subrow,
                            slo, shi, &ov_lo, &ov_hi, &past_eol)) {
        return 0;
    }
    i32 bx0 = (ov_hi > ov_lo) ? (i32)(ov_lo - line_doc_start) : seg_end;
    i32 bx1 = (ov_hi > ov_lo) ? (i32)(ov_hi - line_doc_start) : seg_end;
    i32 sx0 = base_x + note_measure_span_px(lstr, seg_start, bx0, 0, font_st, fpx, eff_tab_w);
    i32 sx1 = base_x + note_measure_span_px(lstr, seg_start, bx1, 0, font_st, fpx, eff_tab_w);
    if (past_eol) sx1 += i32_max(NE_SEL_EOL_MIN_W, fpx / 2);
    draw_rect_fill(c, rect_make(sx0, row_y, i32_max(MD_HL_MIN_W, sx1 - sx0), lh), th->sel_bg);
    return 1;
}

static b32 note_draw_sel_row_style(SwCanvas *c, const ThemePalette *th, const NoteTab *tab,
                                   Str lstr, i64 line_doc_start, i32 seg_start, i32 seg_end,
                                   b32 is_last_subrow, b32 has_sel, i64 sel_lo, i64 sel_hi,
                                   i32 base_x, i32 row_y, i32 lh,
                                   OS_FontStyle font_st, i32 fpx, i32 eff_tab_w) {
    b32 hit = 0;
    if (has_sel && note_draw_sel_span_style(c, th, lstr, line_doc_start, seg_start, seg_end,
                                            is_last_subrow, sel_lo, sel_hi,
                                            base_x, row_y, lh, font_st, fpx, eff_tab_w)) {
        hit = 1;
    }
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return hit;
    i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
    for (i32 k = 0; k < cnt; ++k) {
        NoteSubCursor sc = ext->mc.curs[k];
        if (!sc.has_sel || sc.cur == sc.anc) continue;
        if (note_draw_sel_span_style(c, th, lstr, line_doc_start, seg_start, seg_end,
                                     is_last_subrow, i64_min(sc.cur, sc.anc), i64_max(sc.cur, sc.anc),
                                     base_x, row_y, lh, font_st, fpx, eff_tab_w)) {
            hit = 1;
        }
    }
    return hit;
}

static isize md_find_closing_delim(Str s, isize from, u8 ch, i32 count, b32 word_boundary) {
    for (isize i = from; i + (isize)count <= s.len; ++i) {
        if (s.data[i] == '\\' && i + 1 < s.len) {
            i++;
            continue;
        }
        i32 k = 0;
        while (k < count && s.data[i + k] == ch) k++;
        if (k < count || i == from || (ch == '*' && s.data[i - 1] == ' ')) continue;
        if (word_boundary && i + (isize)count < s.len && ascii_is_alnum(s.data[i + count])) continue;
        return i;
    }
    return IDX_NONE;
}

static b32 md_parse_emph_delim(Str s, isize pos, OS_FontStyle base_st,
                               isize *out_i0, isize *out_i1, isize *out_next,
                               OS_FontStyle *out_st) {
    u8 ch = s.data[pos];
    if ((ch != '*' && ch != '_') || (ch == '_' && pos > 0 && ascii_is_alnum(s.data[pos - 1]))) {
        return 0;
    }
    i32 rd = 1;
    while (rd < MD_INLINE_DELIM_TRIPLE && pos + (isize)rd < s.len && s.data[pos + rd] == ch) rd++;
    if (pos + (isize)rd >= s.len || s.data[pos + rd] == ' ') return 0;
    isize ed = md_find_closing_delim(s, pos + (isize)rd, ch, rd, ch == '_');
    if (ed == IDX_NONE) return 0;
    *out_st = (rd == MD_INLINE_DELIM_TRIPLE)
                  ? OS_FONT_BOLD_ITALIC
                  : ((rd == 2) ? OS_FONT_BOLD
                               : ((base_st == OS_FONT_BOLD) ? OS_FONT_BOLD_ITALIC : OS_FONT_ITALIC));
    *out_i0 = pos + (isize)rd;
    *out_i1 = ed;
    *out_next = ed + (isize)rd;
    return 1;
}

/* ---- Shared Find Matcher & Styled Mono/Code Row Find Highlighter ---- */

static i32 md_hl_find_next(Str hay, i32 from, i32 end, Str query, b32 case_sens, b32 whole_word) {
    if (!hay.data || !query.data || query.len <= 0) return IDX_NONE;
    i32 lim = i32_min(end, (i32)hay.len) - (i32)query.len;
    for (i32 p = i32_max(0, from); p <= lim; ++p) {
        b32 ok = 1;
        for (isize k = 0; k < query.len; ++k) {
            u8 a = case_sens ? hay.data[p + k] : ascii_lower(hay.data[p + k]);
            u8 b = case_sens ? query.data[k] : ascii_lower(query.data[k]);
            if (a != b) {
                ok = 0;
                break;
            }
        }
        if (ok && whole_word) {
            b32 left_ok = (p == 0) || !note_polish_is_word_byte(hay.data[p - 1]);
            b32 right_ok = (p + (i32)query.len >= (i32)hay.len) ||
                           !note_polish_is_word_byte(hay.data[p + (i32)query.len]);
            if (!left_ok || !right_ok) ok = 0;
        }
        if (ok) return p;
    }
    return IDX_NONE;
}

static b32 md_hl_find_on_styled_row(SwCanvas *c, const ThemePalette *th, Str line,
                                    i32 seg_start, i32 seg_end, i64 line_doc_start,
                                    Str query, b32 case_sens, b32 whole_word,
                                    i64 sel_lo, i64 sel_hi, b32 has_sel,
                                    i32 base_x, i32 row_y, i32 lh,
                                    OS_FontStyle font_style, i32 fpx, i32 tab_w) {
    if (query.len <= 0 || query.len > seg_end - seg_start) return 0;
    b32 hit = 0;
    for (i32 p = seg_start; p <= seg_end - (i32)query.len; ) {
        i32 m = md_hl_find_next(line, p, seg_end, query, case_sens, whole_word);
        if (m < 0) break;
        i32 x0 = base_x + note_measure_span_px(line, seg_start, m, 0, font_style, fpx, tab_w);
        i32 x1 = base_x + note_measure_span_px(line, seg_start, m + (i32)query.len, 0, font_style, fpx, tab_w);
        i64 doc_lo = line_doc_start + (i64)m;
        b32 is_cur = has_sel && doc_lo == sel_lo && (doc_lo + (i64)query.len) == sel_hi;
        draw_rect_fill(c, rect_make(x0, row_y, i32_max(MD_HL_MIN_W, x1 - x0), lh),
                       is_cur ? th->find_cur_bg : th->find_match_bg);
        hit = 1;
        p = m + (i32)query.len;
    }
    return hit;
}

/* ---- Inline Span Recorder, Hit-Testing & Code-Pill Highlight Re-Applier ---- */

static inline b32 md_hit_finish(MdLinkHit *q, isize byte_off) {
    q->hit_byte = byte_off;
    q->found_offset = 1;
    return 1;
}

static b32 md_hit_valid_run(Str seg, isize r0, isize r1, OS_FontStyle style, i32 px,
                            i32 tab_w, i32 base_26_6, i32 *io_pen, MdLinkHit *q) {
    if (q->found_offset) return 1;
    if (q->target_x_26_6 <= *io_pen) return md_hit_finish(q, r0);
    if (r1 <= r0) return 0;
    i32 sp_adv = note_space_adv_26_6(os_font_page(style, px), style, px);
    i32 jsp = q->just_sp_26_6;
    isize p = r0;
    while (p < r1) {
        if (seg.data[p] == '\t') {
            i32 adv = note_tab_advance_26_6(*io_pen - base_26_6, sp_adv, tab_w);
            if (q->target_x_26_6 < *io_pen + adv) {
                return md_hit_finish(q, ((q->target_x_26_6 - *io_pen) * 2 < adv) ? p : (p + 1));
            }
            *io_pen += adv;
            p++;
            continue;
        }
        if (jsp > 0 && seg.data[p] == ' ') {
            i32 adv = sp_adv + jsp;
            if (q->target_x_26_6 < *io_pen + adv) {
                return md_hit_finish(q, ((q->target_x_26_6 - *io_pen) * 2 < adv) ? p : (p + 1));
            }
            *io_pen += adv;
            p++;
            continue;
        }
        isize c0 = p;
        while (p < r1 && seg.data[p] != '\t' && !(jsp > 0 && seg.data[p] == ' ')) p++;
        i32 adv = note_measure_span_26_6(seg, c0, p, 0, style, px, tab_w);
        if (q->target_x_26_6 < *io_pen + adv) {
            i32 rel_px = (q->target_x_26_6 - *io_pen + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            return md_hit_finish(q, note_byte_from_x_px(seg, c0, p, rel_px, style, px, tab_w));
        }
        *io_pen += adv;
    }
    return 0;
}

static inline void md_hl_span_mark_pt(MdSpanQuery *sq, isize byte_off, i32 pen_26_6, b32 allow_lo, b32 allow_hi) {
    i32 px = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
    if (allow_lo && !sq->has_lo && sq->q_lo <= byte_off) {
        sq->x0 = px;
        sq->has_lo = 1;
    }
    if (allow_hi && !sq->has_hi && sq->q_hi <= byte_off) {
        sq->x1 = px;
        sq->has_hi = 1;
    }
}

static void md_hl_span_valid_run(Str seg, isize r0, isize r1, OS_FontStyle style, i32 px,
                                 i32 tab_w, i32 base_26_6, i32 jsp, i32 *io_pen, MdSpanQuery *sq) {
    md_hl_span_mark_pt(sq, r0, *io_pen, 1, 1);
    if (r1 <= r0) return;
    i32 sp_adv = note_space_adv_26_6(os_font_page(style, px), style, px);
    isize p = r0;
    while (p < r1) {
        md_hl_span_mark_pt(sq, p, *io_pen, 1, 1);
        if (seg.data[p] == '\t') {
            *io_pen += note_tab_advance_26_6(*io_pen - base_26_6, sp_adv, tab_w);
            p++;
            continue;
        }
        if (jsp > 0 && seg.data[p] == ' ') {
            *io_pen += sp_adv + jsp;
            p++;
            continue;
        }
        isize c0 = p;
        while (p < r1 && seg.data[p] != '\t' && !(jsp > 0 && seg.data[p] == ' ')) p++;
        isize c1 = p;
        if (!sq->has_lo && sq->q_lo > c0 && sq->q_lo < c1) {
            *io_pen += note_measure_span_26_6(seg, c0, sq->q_lo, 0, style, px, tab_w);
            md_hl_span_mark_pt(sq, sq->q_lo, *io_pen, 1, 0);
            c0 = sq->q_lo;
        }
        if (!sq->has_hi && sq->q_hi > c0 && sq->q_hi < c1) {
            *io_pen += note_measure_span_26_6(seg, c0, sq->q_hi, 0, style, px, tab_w);
            md_hl_span_mark_pt(sq, sq->q_hi, *io_pen, 0, 1);
            c0 = sq->q_hi;
        }
        if (c1 > c0) {
            *io_pen += note_measure_span_26_6(seg, c0, c1, 0, style, px, tab_w);
        }
    }
    md_hl_span_mark_pt(sq, r1, *io_pen, 0, 1);
}

static inline void md_emit_piece(SwCanvas *c, OS_FontStyle style, i32 px, i32 *io_pen, u32 *io_prev,
                                 i32 y, Str s, Color col, TextDeco deco, b32 has_bg, u32 bg_px) {
    if (c) (void)draw_text_pen_26_6(c, style, px, io_pen, io_prev, y, s, col, deco, has_bg, bg_px);
    else {
        *io_pen += os_text_width(style, px, s) << OS_FONT_ADV_SHIFT;
        *io_prev = 0u;
    }
}

static void md_emit_valid_run(SwCanvas *c, OS_FontStyle style, i32 px, i32 *io_pen, u32 *io_prev,
                              i32 y, Str text, Color col, TextDeco deco, b32 has_bg, u32 bg_px, i32 tab_w, i32 base_26_6, i32 jsp) {
    if (text.len <= 0) return;
    i32 sp_adv = note_space_adv_26_6(os_font_page(style, px), style, px);
    isize pos = 0;
    while (pos < text.len) {
        u8 b = text.data[pos];
        if (b == '\t') {
            *io_pen += note_tab_advance_26_6(*io_pen - base_26_6, sp_adv, tab_w);
            *io_prev = 0u;
            pos++;
            continue;
        }
        if (jsp > 0 && b == ' ') {
            md_emit_piece(c, style, px, io_pen, io_prev, y, STR(" "), col, deco, has_bg, bg_px);
            *io_pen += jsp;
            *io_prev = 0u;
            pos++;
            continue;
        }
        if (b < NE_ASCII_CTRL_MAX || b == NE_ASCII_DEL ||
            (b >= UTF8_ASCII_LIMIT && editor_utf8_strict_len(text.data + pos, text.data + text.len, 0) <= 0)) {
            md_emit_piece(c, style, px, io_pen, io_prev, y, (b >= UTF8_ASCII_LIMIT) ? STR("\xEF\xBF\xBD") : STR("\xC2\xB7"), col, deco, has_bg, bg_px);
            *io_prev = 0u;
            pos++;
            continue;
        }
        isize r0 = pos;
        while (pos < text.len) {
            u8 ch = text.data[pos];
            if (ch < NE_ASCII_CTRL_MAX || ch == NE_ASCII_DEL || (jsp > 0 && ch == ' ')) break;
            i32 step = (ch >= UTF8_ASCII_LIMIT) ? editor_utf8_strict_len(text.data + pos, text.data + text.len, 0) : 1;
            if (step <= 0) break;
            pos += step;
        }
        if (pos > r0) md_emit_piece(c, style, px, io_pen, io_prev, y, str_slice(text, r0, pos), col, deco, has_bg, bg_px);
    }
}

static inline void md_run_or_hit(SwCanvas *c, OS_FontStyle style, i32 px, i32 *io_pen, u32 *io_prev,
                                 i32 y, Str seg, isize r0, isize r1, Color col, TextDeco deco,
                                 b32 has_bg, u32 bg_px, i32 tab_w, i32 base_26_6, MdLinkHit *out_link) {
    i32 jsp = out_link ? out_link->just_sp_26_6 : 0;
    if (out_link && out_link->want_offset) {
        (void)md_hit_valid_run(seg, r0, r1, style, px, tab_w, base_26_6, io_pen, out_link);
        *io_prev = 0u;
    } else if (out_link && out_link->span_q.active) {
        md_hl_span_valid_run(seg, r0, r1, style, px, tab_w, base_26_6, jsp, io_pen, &out_link->span_q);
        *io_prev = 0u;
    } else {
        md_emit_valid_run(c, style, px, io_pen, io_prev, y, str_slice(seg, r0, r1), col, deco, has_bg, bg_px, tab_w, base_26_6, jsp);
    }
}

static inline Color md_blend_color(Color a, Color b, i32 pct_b) {
    i32 pa = MD_BLEND_DEN - pct_b;
    return rgba((u8)(((i32)a.r * pa + (i32)b.r * pct_b + MD_BLEND_ROUND) / MD_BLEND_DEN),
                (u8)(((i32)a.g * pa + (i32)b.g * pct_b + MD_BLEND_ROUND) / MD_BLEND_DEN),
                (u8)(((i32)a.b * pa + (i32)b.b * pct_b + MD_BLEND_ROUND) / MD_BLEND_DEN), RGBA_MAX);
}

static inline i32 md_fence_card_x(Rect text_r, i32 text_pad_x, i32 *out_w) {
    if (out_w) *out_w = i32_max(1, text_r.w - text_pad_x * 2);
    return text_r.x + text_pad_x;
}

static Rect md_fence_copy_rect(Rect text_r, i32 text_pad_x, i32 row_y, i32 row_h, i32 fpx, f32 dpi) {
    i32 lpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_PAD_XS, 1));
    i32 px = ui_sc(dpi, (f32)MD_COPY_BTN_PAD_X, MD_COPY_BTN_PAD_MIN);
    i32 py = ui_sc(dpi, (f32)MD_PAD_XS, 1);
    i32 mx = ui_sc(dpi, (f32)MD_PAD_MD, MD_PAD_SM);
    i32 bw = os_text_width(OS_FONT_REGULAR, lpx, STR("Copy")) + px * 2;
    i32 bh = i32_min(i32_max(UI_FONT_PX_MIN, row_h - py * 2), os_font_metrics(OS_FONT_REGULAR, lpx).line_height + py * 2);
    i32 cw = 0;
    i32 cx = md_fence_card_x(text_r, text_pad_x, &cw);
    return rect_make(i32_max(cx + mx, cx + cw - mx - bw), row_y + (row_h - bh) / 2, bw, bh);
}

static inline void md_draw_card_strip(SwCanvas *c, i32 x, i32 y, i32 w, i32 h, Color bg, Color border, b32 draw_top, b32 draw_bot) {
    draw_rect_fill(c, rect_make(x, y, w, h), bg);
    if (draw_top) draw_rect_fill(c, rect_make(x, y, w, 1), border);
    draw_rect_fill(c, rect_make(x, y, 1, h), border);
    draw_rect_fill(c, rect_make(x + w - 1, y, 1, h), border);
    if (draw_bot) draw_rect_fill(c, rect_make(x, y + h - 1, w, 1), border);
}

static i32 md_draw_code_text_row(SwCanvas *c, const ThemePalette *th, Str line, i32 seg_start, i32 seg_end,
                                 i32 base_x, i32 row_y, i32 lh, i32 fpx, f32 dpi, i32 tab_w, b32 show_ws,
                                 const SynSpan *spans, i32 span_count, i32 syn_base_off, b32 is_last_subrow,
                                 NoteEol eol, b32 has_bg, u32 bg_px) {
    const OS_FontPage *pg = os_font_page(OS_FONT_CODE, fpx);
    OS_FontMetrics cfm = pg ? pg->metrics : os_font_metrics(OS_FONT_CODE, fpx);
    i32 text_y = row_y + (lh - cfm.line_height) / 2;
    i32 sp_adv = note_space_adv_26_6(pg, OS_FONT_CODE, fpx);
    i32 span_i = 0;
    if (spans && span_count > 0) {
        i32 lo = 0, hi = span_count, want = syn_base_off + seg_start;
        while (lo < hi) {
            i32 mid = lo + (hi - lo) / 2;
            if (spans[mid].end <= want) lo = mid + 1;
            else hi = mid;
        }
        span_i = lo;
    }
    i32 base_26_6 = base_x * (1 << OS_FONT_ADV_SHIFT);
    i32 pen_26_6 = base_26_6;
    i32 pos = seg_start;
    u32 prev_cp = 0u;
    while (pos < seg_end) {
        i32 abs_p = syn_base_off + pos;
        i32 lim = seg_end;
        while (span_i < span_count && spans[span_i].end <= abs_p) span_i++;
        Color col = th->text;
        if (span_i < span_count) {
            if (abs_p >= spans[span_i].start && abs_p < spans[span_i].end) {
                col = (spans[span_i].kind < SYN_KIND_COUNT) ? th->syn[spans[span_i].kind] : th->text;
                lim = i32_min(lim, spans[span_i].end - syn_base_off);
            } else if (spans[span_i].start > abs_p) {
                lim = i32_min(lim, spans[span_i].start - syn_base_off);
            }
        }
        if (lim <= pos) lim = pos + 1;
        if (show_ws && (line.data[pos] == '\t' || line.data[pos] == ' ')) {
            u8 b = line.data[pos++];
            i32 px0 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            pen_26_6 += (b == '\t') ? note_tab_advance_26_6(pen_26_6 - base_26_6, sp_adv, tab_w) : sp_adv;
            i32 pw = i32_max(1, ((pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT) - px0);
            if (b == '\t') editor_draw_ws_tab(c, px0, row_y, pw, lh, dpi, th->ws_glyph);
            else editor_draw_ws_space(c, px0, row_y, pw, lh, dpi, th->ws_glyph);
            prev_cp = (b == ' ') ? (u32)ASCII_SPACE : 0u;
            continue;
        }
        i32 r0 = pos;
        if (show_ws) {
            while (pos < lim && line.data[pos] != ' ' && line.data[pos] != '\t') pos++;
        } else {
            pos = lim;
        }
        md_emit_valid_run(c, OS_FONT_CODE, fpx, &pen_26_6, &prev_cp, text_y, str_slice(line, r0, pos), col, DECO_NONE, has_bg, bg_px, tab_w, base_26_6, 0);
    }
    i32 end_x = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
    if (show_ws && is_last_subrow) {
        Str em = (eol == NOTE_EOL_CRLF) ? STR("CRLF") : ((eol == NOTE_EOL_CR) ? STR("CR") : STR("LF"));
        i32 epx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)NE_EOL_FONT_SUB, NE_EOL_FONT_SUB));
        i32 ex = end_x + ui_sc(dpi, (f32)NE_EOL_GAP_X, NE_EOL_GAP_X);
        end_x = ex + draw_text(c, OS_FONT_REGULAR, epx, ex, row_y + (lh - os_font_metrics(OS_FONT_REGULAR, epx).line_height) / 2, em, th->ws_glyph);
    }
    return end_x;
}

static i32 md_draw_fence_row(NoteUi *ui, const NoteTab *tab, const VisRowInfo *vr, Str lstr, Rect text_r,
                             i32 text_pad_x, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w, b32 hot,
                             const SynSpan *spans, i32 span_count, Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 card_w = 0;
    i32 card_x = md_fence_card_x(text_r, text_pad_x, &card_w);
    Color card_bg = md_blend_color(th->bg, th->bar_bg, MD_BLEND_CARD_PCT);
    if (vr->md_kind != MD_ROW_FENCE_BODY) {
        if (vr->md_kind == MD_ROW_FENCE_OPEN) {
            md_draw_card_strip(c, card_x, vr->y, card_w, vr->row_h, md_blend_color(th->bg, th->bar_bg, MD_BLEND_HDR_PCT), th->bar_border, 1, 1);
            (void)ovl_draw_line_tint_rect(app, c, th, vr->line_idx, rect_make(card_x + 1, vr->y + 1, i32_max(0, card_w - 2), i32_max(0, vr->row_h - 2)), dpi, 0, 0);
            i32 lpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_PAD_XS, 1));
            Str lbl = (vr->md_fence_lang != SYN_LANG_PLAIN) ? syn_lang_label((SynLang)vr->md_fence_lang) : STR("Code");
            draw_text(c, OS_FONT_BOLD, lpx, card_x + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN),
                      vr->y + (vr->row_h - os_font_metrics(OS_FONT_BOLD, lpx).line_height) / 2, lbl, th->muted_text);
            Rect cr = md_fence_copy_rect(text_r, text_pad_x, vr->y, vr->row_h, fpx, dpi);
            b32 chot = hot && ui_region_contains(cr, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
            draw_rect_fill(c, cr, chot ? th->hover_bg : md_blend_color(th->bar_bg, th->active_bg, MD_BLEND_PILL_PCT));
            draw_rect_outline(c, cr, chot ? th->accent_bg : th->bar_border, 1);
            Str ctxt = STR("Copy");
            draw_text(c, OS_FONT_REGULAR, lpx, cr.x + (cr.w - os_text_width(OS_FONT_REGULAR, lpx, ctxt)) / 2,
                      cr.y + (cr.h - os_font_metrics(OS_FONT_REGULAR, lpx).line_height) / 2, ctxt, chot ? th->text : th->muted_text);
        } else {
            i32 sh = i32_clamp(MD_PAD_MD, vr->row_h / 2, i32_max(MD_PAD_MD, vr->row_h - MD_PAD_SM));
            md_draw_card_strip(c, card_x, vr->y, card_w, sh, card_bg, th->bar_border, 0, 1);
            (void)ovl_draw_line_tint_rect(app, c, th, vr->line_idx, rect_make(card_x + 1, vr->y, i32_max(0, card_w - 2), i32_max(0, sh - 1)), dpi, 0, 0);
        }
        if (has_sel && sel_lo <= vr->line_doc_start + (i64)lstr.len && sel_hi > vr->line_doc_start) {
            Color tint = rgba(th->sel_bg.r, th->sel_bg.g, th->sel_bg.b, MD_HL_SEL_TINT_ALPHA);
            draw_rect_fill(c, rect_make(card_x + 1, vr->y, i32_max(0, card_w - 2), vr->row_h), tint);
        }
        return card_x + card_w;
    }
    md_draw_card_strip(c, card_x, vr->y, card_w, vr->row_h, card_bg, th->bar_border, 0, 0);
    i32 code_x = card_x + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) - (app->word_wrap ? 0 : tab->scroll_x);
    i32 body_y = vr->y + vr->md_pad_top;
    Rect clip_r = rect_make(card_x + 1, vr->y, i32_max(0, card_w - 2), vr->row_h);
    canvas_push_clip(c, clip_r);
    b32 row_hl = editor_draw_row_overlay_bg_style(app, c, th, lstr, vr->line_idx, vr->seg_start, vr->seg_end,
                                                  body_y, lh, clip_r, code_x, OS_FONT_CODE, fpx, dpi, eff_tab_w);
    if (find_q.len > 0 && md_hl_find_on_styled_row(c, th, lstr, vr->seg_start, vr->seg_end, vr->line_doc_start,
                                                   find_q, app->find_case_sensitive, app->find_whole_word,
                                                   sel_lo, sel_hi, has_sel, code_x, body_y, lh, OS_FONT_CODE, fpx, eff_tab_w)) {
        row_hl = 1;
    }
    if (note_draw_sel_row_style(c, th, tab, lstr, vr->line_doc_start, vr->seg_start, vr->seg_end,
                                vr->is_last_subrow, has_sel, sel_lo, sel_hi,
                                code_x, body_y, lh, OS_FONT_CODE, fpx, eff_tab_w)) {
        row_hl = 1;
    }
    const SynSpan *use_sp = (vr->syn_base_off >= 0) ? spans : 0;
    i32 use_n = (vr->syn_base_off >= 0) ? span_count : 0;
    i32 use_b = (vr->syn_base_off >= 0) ? vr->syn_base_off : 0;
    if (app->syntax_highlight && vr->md_level == 1u && vr->md_fence_lang != SYN_LANG_PLAIN && lstr.len > 0) {
        b32 cov = 0;
        for (i32 i = 0; use_sp && i < use_n && use_sp[i].start < use_b + (i32)lstr.len; ++i) {
            if (use_sp[i].end > use_b) cov = 1;
        }
        if (!cov) {
            SynSpan *ls = arena_push_raw(&app->frame, SynSpan, MD_LINE_SPAN_CAP);
            use_n = syn_tokenize(lstr, (SynLang)vr->md_fence_lang, ls, MD_LINE_SPAN_CAP);
            use_sp = ls;
            use_b = 0;
        }
    }
    i32 end_x = md_draw_code_text_row(c, th, lstr, vr->seg_start, vr->seg_end, code_x, body_y, lh, fpx, dpi, eff_tab_w,
                                      app->show_whitespace, use_sp, use_n, use_b, vr->is_last_subrow, tab->doc.eol, !row_hl, color_pack_xrgb(card_bg));
    canvas_pop_clip(c);
    return end_x;
}

static b32 md_hl_draw_in_clip(SwCanvas *c, Rect clip_r, const MdHlRect *hls, i32 hl_count) {
    if (!c || !hls || hl_count <= 0 || clip_r.w <= 0 || clip_r.h <= 0) return 0;
    b32 any = 0;
    for (i32 i = 0; i < hl_count; ++i) {
        const MdHlRect *h = &hls[i];
        i32 rx0 = i32_max(clip_r.x, h->x0);
        i32 rx1 = i32_min(clip_r.x + clip_r.w, i32_max(h->x0 + MD_HL_MIN_W, h->x1));
        if (rx1 <= rx0) continue;
        if (!any) {
            canvas_push_clip(c, clip_r);
            any = 1;
        }
        draw_rect_fill(c, rect_make(rx0, clip_r.y, rx1 - rx0, clip_r.h), h->fill);
        if (h->is_ovl && h->under_h > 0) {
            i32 uh = i32_min(h->under_h, clip_r.h);
            draw_rect_fill(c, rect_make(rx0, clip_r.y + clip_r.h - uh, rx1 - rx0, uh), h->edge);
        }
    }
    if (any) canvas_pop_clip(c);
    return any;
}

static void md_hl_push_rect(MdHlRect *hls, i32 *io_n, i32 x0, i32 x1, i32 y, i32 h,
                            Color fill, Color edge, i32 under_h, b32 is_ovl) {
    if (!hls || !io_n || *io_n >= MD_HL_MAX_RECTS) return;
    MdHlRect *dst = &hls[(*io_n)++];
    dst->x0 = x0;
    dst->x1 = x1;
    dst->y = y;
    dst->h = h;
    dst->fill = fill;
    dst->edge = edge;
    dst->under_h = under_h;
    dst->is_ovl = is_ovl;
}

static void md_hl_map_inline_span(const ThemePalette *th, Str seg, i32 tx, i32 row_y, i32 row_h,
                                  OS_FontStyle st, i32 use_px, f32 dpi, i32 tab_w, i32 jsp,
                                  isize q_lo, isize q_hi, i32 *out_x0, i32 *out_x1) {
    MdLinkHit q;
    mem_zero(&q, sizeof(q));
    q.span_q.active = 1;
    q.span_q.q_lo = isize_clamp(0, q_lo, seg.len);
    q.span_q.q_hi = isize_clamp(q.span_q.q_lo, q_hi, seg.len);
    q.just_sp_26_6 = jsp;
    (void)md_draw_inline_runs(0, th, seg, tx, row_y, row_y, row_h, st, use_px, dpi, tab_w,
                              rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, &q);
    *out_x0 = q.span_q.has_lo ? q.span_q.x0 : tx;
    *out_x1 = q.span_q.has_hi ? q.span_q.x1 : *out_x0;
}

/* ---- Inline WYSIWYG Row Overlay + Find Highlight Pass & Bullet Renderer ---- */

static b32 md_hl_inline_row_highlights(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                       const VisRowInfo *vr, Str lstr, Str seg, Rect text_r,
                                       i32 base_x, i32 card_x, i32 tx, i32 content_y, i32 content_h,
                                       i32 hl_h, OS_FontStyle st, i32 use_px, f32 dpi, i32 tab_w, i32 jsp,
                                       Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel,
                                       MdHlRect *hls, i32 *out_hl_n) {
    b32 had_hl = 0;
    i32 hl_n = 0;
    i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);

    if (app && app->overlays && app->overlay_count > 0) {
        for (i32 oi = 0; oi < app->overlay_count; ++oi) {
            const NoteOverlay *ov = &app->overlays[oi];
            if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
            if (ov->line != vr->line_idx) continue;

            b32 is_cur = (oi == overlay_h_to_idx0(app->overlay_cur)) ? 1 : 0;
            Color base_c = ovl_kind_color(th, ov->kind);
            Color fill_c = ovl_with_alpha(base_c, is_cur ? OVL_FILL_CUR_ALPHA : OVL_FILL_ALPHA);
            Color edge_c = ovl_with_alpha(base_c, is_cur ? RGBA_MAX : OVL_EDGE_ALPHA);
            i32 uh = is_cur ? OVL_UNDER_H : 1;

            if (ov->col_end > ov->col_start) {
                if (ov->col_end > vr->seg_start && ov->col_start < vr->seg_end) {
                    i32 c0 = i32_clamp(vr->seg_start, ov->col_start, vr->seg_end);
                    i32 c1 = i32_clamp(vr->seg_start, ov->col_end, vr->seg_end);
                    if (c1 > c0) {
                        i32 x0 = tx;
                        i32 x1 = tx;
                        md_hl_map_inline_span(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w, jsp,
                                              (isize)(c0 - vr->seg_start), (isize)(c1 - vr->seg_start),
                                              &x0, &x1);
                        ovl_draw_span_box(c, x0, x1, content_y, hl_h, base_c, is_cur);
                        md_hl_push_rect(hls, &hl_n, x0, x1, content_y, hl_h, fill_c, edge_c, uh, 1);
                        had_hl = 1;
                    }
                } else if (ov->col_end <= vr->seg_start && vr->subrow == 0 && vr->seg_start > 0) {
                    i32 mx0 = tx;
                    i32 mx1 = tx + ui_sc(dpi, (f32)MD_HL_HEAD_MARK_W, MD_HL_HEAD_MARK_W);
                    if (vr->md_kind == MD_ROW_LIST || vr->md_kind == MD_ROW_TASK_UNCHECKED ||
                        vr->md_kind == MD_ROW_TASK_CHECKED) {
                        i32 ind = (i32)vr->md_level * ui_sc(dpi, (f32)MD_LIST_INDENT_UNIT, MD_LIST_INDENT_MIN);
                        mx0 = base_x + ind;
                        mx1 = i32_max(mx0 + MD_HL_HEAD_MARK_W, tx - ui_sc(dpi, (f32)MD_PAD_XS, 1));
                    } else if (vr->md_kind == MD_ROW_QUOTE) {
                        mx0 = card_x;
                        mx1 = i32_max(mx0 + MD_HL_HEAD_MARK_W, tx);
                    }
                    ovl_draw_span_box(c, mx0, mx1, content_y, hl_h, base_c, is_cur);
                    had_hl = 1;
                }
            } else {
                ovl_draw_row_tint(c, rect_make(text_r.x, content_y, text_r.w, content_h), bar_w, base_c, is_cur);
                md_hl_push_rect(hls, &hl_n, text_r.x, text_r.x + text_r.w, content_y, hl_h,
                                fill_c, edge_c, 0, 0);
                had_hl = 1;
            }
        }
    }

    if (find_q.len > 0 && vr->seg_end - vr->seg_start >= (i32)find_q.len) {
        for (i32 p = vr->seg_start; p <= vr->seg_end - (i32)find_q.len; ) {
            i32 m = md_hl_find_next(lstr, p, vr->seg_end, find_q,
                                    app->find_case_sensitive, app->find_whole_word);
            if (m < 0) break;
            i32 x0 = tx;
            i32 x1 = tx;
            md_hl_map_inline_span(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w, jsp,
                                  (isize)(m - vr->seg_start),
                                  (isize)(m + (i32)find_q.len - vr->seg_start), &x0, &x1);
            i64 doc_lo = vr->line_doc_start + (i64)m;
            b32 is_cur = has_sel && doc_lo == sel_lo && (doc_lo + (i64)find_q.len) == sel_hi;
            Color fc = is_cur ? th->find_cur_bg : th->find_match_bg;
            draw_rect_fill(c, rect_make(x0, content_y, i32_max(MD_HL_MIN_W, x1 - x0), hl_h), fc);
            md_hl_push_rect(hls, &hl_n, x0, x1, content_y, hl_h, fc, rgba(0, 0, 0, 0), 0, 0);
            had_hl = 1;
            p = m + (i32)find_q.len;
        }
    }

    if (out_hl_n) *out_hl_n = hl_n;
    return had_hl;
}

static void md_hl_draw_bullet(SwCanvas *c, i32 base_x, i32 ind, i32 content_y, i32 content_h,
                              u8 level, i32 fpx, f32 dpi, Color bul_col) {
    f32 rad = f32_max(MD_BULLET_RAD_MIN, (f32)fpx * MD_BULLET_RAD_RATIO);
    f32 bx = (f32)(base_x + ind) + (f32)ui_sc(dpi, (f32)MD_BULLET_SLOT_W, MD_BULLET_SLOT_MIN) * MD_HALF_F32;
    f32 by = (f32)content_y + (f32)content_h * MD_HALF_F32;
    i32 style = (i32)level % MD_HL_BULLET_STYLES;
    if (style == 0) {
        draw_circle_aa(c, bx, by, rad, bul_col, rgba(0, 0, 0, 0), 0.0f);
    } else if (style == 1) {
        f32 bw = f32_max(MD_HL_RING_BORDER_W, dpi);
        draw_circle_aa(c, bx, by, rad + MD_HL_RING_RAD_ADD, rgba(0, 0, 0, 0), bul_col, bw);
    } else {
        i32 sz = i32_max(MD_HL_BULLET_SQ_MIN, (i32)(rad * MD_HL_SQ_SIZE_MULT + MD_HL_ROUND_HALF));
        draw_rect_fill(c, rect_make((i32)(bx + MD_HL_ROUND_HALF) - sz / 2,
                                    (i32)(by + MD_HL_ROUND_HALF) - sz / 2, sz, sz), bul_col);
    }
}

/* ---- Shared Cell Span Measurement (GFM Tables & CSV/TSV Grid) ---- */

static void md_hl_cell_span_px(Str txt, Str fit, isize u0, isize u1,
                               OS_FontStyle st, i32 fpx, i32 tx, Rect inner,
                               i32 *out_x0, i32 *out_x1) {
    b32 truncated = (fit.len != txt.len || (fit.len > 0 && !mem_eq(fit.data, txt.data, (usize)fit.len)));
    isize vis_len = truncated ? isize_max(0, fit.len - (isize)MD_HL_ELLIPSIS_BYTES) : txt.len;
    i32 fit_w = (fit.len > 0) ? os_text_width(st, fpx, fit) : 0;
    i32 x0 = tx;
    i32 x1 = tx;
    if (fit.len <= 0) {
        x0 = inner.x;
        x1 = inner.x + inner.w;
    } else if (u0 >= vis_len) {
        i32 ell_w = os_text_width(st, fpx, STR("\xE2\x80\xA6"));
        x0 = tx + i32_max(0, fit_w - ell_w);
        x1 = tx + fit_w;
    } else {
        x0 = tx + note_measure_span_px(fit, 0, u0, 0, st, fpx, 1);
        x1 = (u1 > vis_len) ? (tx + fit_w) : (tx + note_measure_span_px(fit, 0, u1, 0, st, fpx, 1));
    }
    x0 = i32_clamp(inner.x, x0, inner.x + inner.w);
    x1 = i32_clamp(x0, x1, inner.x + inner.w);
    if (x1 - x0 < MD_HL_MIN_W && inner.w >= MD_HL_MIN_W) {
        if (x0 + MD_HL_MIN_W <= inner.x + inner.w) x1 = x0 + MD_HL_MIN_W;
        else x0 = i32_max(inner.x, x1 - MD_HL_MIN_W);
    }
    *out_x0 = x0;
    *out_x1 = x1;
}

static void md_hl_draw_cell_find(SwCanvas *c, const ThemePalette *th, Str txt, Str fit,
                                 OS_FontStyle st, i32 fpx, i32 tx, Rect inner, Rect clip_r,
                                 Str find_q, b32 case_sens, b32 whole_word, b32 is_cur_cell) {
    if (find_q.len <= 0 || txt.len < find_q.len || clip_r.w <= 0 || clip_r.h <= 0) return;
    b32 clipped = 0;
    for (i32 p = 0; p <= (i32)txt.len - (i32)find_q.len; ) {
        i32 m = md_hl_find_next(txt, p, (i32)txt.len, find_q, case_sens, whole_word);
        if (m < 0) break;
        i32 x0 = inner.x;
        i32 x1 = inner.x;
        md_hl_cell_span_px(txt, fit, (isize)m, (isize)(m + (i32)find_q.len), st, fpx, tx, inner, &x0, &x1);
        if (!clipped) {
            canvas_push_clip(c, clip_r);
            clipped = 1;
        }
        draw_rect_fill(c, rect_make(x0, inner.y, i32_max(MD_HL_MIN_W, x1 - x0), inner.h),
                       is_cur_cell ? th->find_cur_bg : th->find_match_bg);
        p = m + (i32)find_q.len;
    }
    if (clipped) canvas_pop_clip(c);
}

/* ---- GFM Markdown Table Cell Mapping & Overlay/Find Highlights ---- */

static isize md_tbl_raw_rel_to_clean(Str raw, i32 r_rel, isize clean_len) {
    if (r_rel <= 0 || raw.len <= 0) return 0;
    isize target = isize_min((isize)r_rel, raw.len);
    isize n = 0;
    for (isize i = 0; i < target; ) {
        u8 b = raw.data[i];
        if (b == '\\' && i + 1 < raw.len && raw.data[i + 1] == '|') {
            if (i + 1 == target) return isize_min(n, clean_len);
            n++;
            i += 2;
        } else if (b < NE_ASCII_CTRL_MAX || b == NE_ASCII_DEL) {
            n++;
            i++;
        } else if (b >= UTF8_ASCII_LIMIT) {
            i32 step = editor_utf8_strict_len(raw.data + i, raw.data + raw.len, 0);
            if (step <= 0) {
                n++;
                i++;
            } else {
                isize take = isize_min((isize)step, target - i);
                n += take;
                i += take;
            }
        } else {
            n++;
            i++;
        }
    }
    return isize_min(n, clean_len);
}

static inline void md_hl_draw_cell_box(SwCanvas *c, Rect clip_r, b32 *io_clipped,
                                       i32 x0, i32 x1, Rect inner, Color base_c, b32 is_cur) {
    if (!*io_clipped) {
        canvas_push_clip(c, clip_r);
        *io_clipped = 1;
    }
    ovl_draw_span_box(c, x0, x1, inner.y, inner.h, base_c, is_cur);
}

typedef struct {
    const MdTblCellSpan *md_spans;
    const NoteTblCell   *csv_cells;
    Str                  csv_line;
    i32                  nc;
    i32                  ncols;
    i64                  row_idx;
    b32                  draw_row_tint;
    f32                  dpi;
} MdHlTblRowCtx;

static i32 md_hl_csv_read_parse(const NoteDoc *doc, i64 row, u8 delim,
                                u8 *lbuf, NoteTblCell *cells, u8 *tbuf, Str *out_line) {
    i64 lr = doc_read_line(doc, row, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    Str line = str_make(lbuf, (isize)lr);
    if (out_line) *out_line = line;
    return note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
}

static isize md_hl_csv_raw_to_clean(Str line, NoteTblCell cell, i32 raw_off) {
    if (raw_off <= cell.raw_s) return 0;
    if (!cell.quoted) return (isize)i32_clamp(0, raw_off - cell.raw_s, cell.text_len);
    i32 p = cell.raw_s + 1;
    i32 lim = i32_min(cell.raw_e, (i32)line.len);
    i32 target = i32_min(raw_off, lim);
    i32 u = 0;
    while (p < target && u < cell.text_len) {
        u8 ch = line.data[p++];
        if (ch == '"') {
            if (p < lim && line.data[p] == '"') {
                if (p == target) break;
                u++;
                p++;
            } else {
                break;
            }
        } else {
            u++;
        }
    }
    return (isize)i32_clamp(0, u, cell.text_len);
}

static i32 md_hl_tbl_fallback_col(const MdHlTblRowCtx *rc, i32 col_s, i32 col_e) {
    if (rc->ncols <= 0) return IDX_NONE;
    i32 lim = i32_min(i32_min(rc->nc, rc->ncols), NOTE_TBL_MAX_COLS);
    for (i32 c = 0; c < lim; ++c) {
        i32 rs = rc->md_spans ? rc->md_spans[c].raw_s : rc->csv_cells[c].raw_s;
        i32 re = rc->md_spans ? rc->md_spans[c].raw_e : rc->csv_cells[c].raw_e;
        if (re > rs && col_s < re && col_e > rs) return IDX_NONE;
    }
    i32 best = 0;
    i32 best_d = I32_MAX;
    for (i32 c = 0; c < lim; ++c) {
        i32 rs = rc->md_spans ? rc->md_spans[c].raw_s : rc->csv_cells[c].raw_s;
        i32 re = rc->md_spans ? rc->md_spans[c].raw_e : rc->csv_cells[c].raw_e;
        i32 d = (col_s < rs) ? (rs - col_s) : ((col_s > re) ? (col_s - re) : 0);
        if (d < best_d) {
            best_d = d;
            best = c;
        }
    }
    return i32_clamp(0, best, rc->ncols - 1);
}

static void md_hl_tbl_cell_common(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                  const MdHlTblRowCtx *rc, i32 col, Str txt, Str fit,
                                  OS_FontStyle st, i32 fpx, i32 tx, Rect cr, Rect clip_r,
                                  Str find_q, b32 is_cur_cell) {
    Rect inner = rect_pad(cr, 1);
    if (inner.w <= 0 || inner.h <= 0 || clip_r.w <= 0 || clip_r.h <= 0) return;

    if (app && app->overlays && app->overlay_count > 0) {
        i32 bar_w = rc->draw_row_tint ? ui_sc(rc->dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN) : 0;
        b32 clipped = 0;
        for (i32 oi = 0; oi < app->overlay_count; ++oi) {
            const NoteOverlay *ov = &app->overlays[oi];
            if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
            if (ov->line != rc->row_idx) continue;

            b32 is_cur = (oi == overlay_h_to_idx0(app->overlay_cur)) ? 1 : 0;
            Color base_c = ovl_kind_color(th, ov->kind);
            if (ov->col_end <= ov->col_start) {
                if (rc->draw_row_tint) {
                    if (!clipped) {
                        canvas_push_clip(c, clip_r);
                        clipped = 1;
                    }
                    ovl_draw_row_tint(c, inner, (col == 0) ? bar_w : 0, base_c, is_cur);
                }
                continue;
            }
            i32 rs = (col < rc->nc) ? (rc->md_spans ? rc->md_spans[col].raw_s : rc->csv_cells[col].raw_s) : 0;
            i32 re = (col < rc->nc) ? (rc->md_spans ? rc->md_spans[col].raw_e : rc->csv_cells[col].raw_e) : 0;
            if (col < rc->nc && re > rs && ov->col_start < re && ov->col_end > rs) {
                i32 c0 = i32_max(ov->col_start, rs);
                i32 c1 = i32_min(ov->col_end, re);
                isize u0 = rc->md_spans
                               ? md_tbl_raw_rel_to_clean(rc->md_spans[col].raw, c0 - rs, txt.len)
                               : md_hl_csv_raw_to_clean(rc->csv_line, rc->csv_cells[col], c0);
                isize u1 = rc->md_spans
                               ? md_tbl_raw_rel_to_clean(rc->md_spans[col].raw, c1 - rs, txt.len)
                               : md_hl_csv_raw_to_clean(rc->csv_line, rc->csv_cells[col], c1);
                i32 x0 = inner.x;
                i32 x1 = inner.x;
                md_hl_cell_span_px(txt, fit, u0, u1, st, fpx, tx, inner, &x0, &x1);
                md_hl_draw_cell_box(c, clip_r, &clipped, x0, x1, inner, base_c, is_cur);
            } else if (col == md_hl_tbl_fallback_col(rc, ov->col_start, ov->col_end)) {
                md_hl_draw_cell_box(c, clip_r, &clipped, inner.x, inner.x + inner.w, inner, base_c, is_cur);
            }
        }
        if (clipped) canvas_pop_clip(c);
    }

    md_hl_draw_cell_find(c, th, txt, fit, st, fpx, tx, inner, clip_r,
                         find_q, app->find_case_sensitive, app->find_whole_word, is_cur_cell);
}

static void md_hl_md_tbl_cell(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                              const VisRowInfo *vr, const MdTblCellSpan *spans, i32 nc, i32 ncols,
                              i32 col, Str txt, Str fit, OS_FontStyle st, i32 fpx, f32 dpi,
                              i32 tx, Rect cr, Rect clip_r, Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel) {
    MdHlTblRowCtx rc = { spans, 0, STR_EMPTY, nc, ncols, vr->line_idx, 1, dpi };
    b32 cur_cell = (has_sel && col < nc &&
                    sel_lo < vr->line_doc_start + (i64)spans[col].raw_e &&
                    sel_hi > vr->line_doc_start + (i64)spans[col].raw_s);
    md_hl_tbl_cell_common(app, c, th, &rc, col, txt, fit, st, fpx, tx, cr, clip_r, find_q, cur_cell);
}

static void md_hl_csv_row_tint(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                               i64 row_idx, Rect band_r, f32 dpi) {
    if (!app || !app->overlays || app->overlay_count <= 0 || band_r.w <= 0 || band_r.h <= 0) return;
    i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
        if (ov->line != row_idx || ov->col_end > ov->col_start) continue;
        b32 is_cur = (oi == overlay_h_to_idx0(app->overlay_cur)) ? 1 : 0;
        ovl_draw_row_tint(c, band_r, bar_w, ovl_kind_color(th, ov->kind), is_cur);
    }
}

static void md_hl_csv_cell_hl(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                              i64 row_idx, Str line, const NoteTblCell *cells, i32 nc, i32 col_count,
                              i32 col, Str txt, Str fit, OS_FontStyle st, i32 fpx,
                              i32 tx, Rect cr, Rect row_clip, Str find_q, b32 is_cur_cell) {
    MdHlTblRowCtx rc = { 0, cells, line, nc, col_count, row_idx, 0, 1.0f };
    Rect clip_r = rect_intersect(row_clip, rect_pad(cr, 1));
    md_hl_tbl_cell_common(app, c, th, &rc, col, txt, fit, st, fpx, tx, cr, clip_r, find_q, is_cur_cell);
}

static void md_hl_csv_row_badges(NoteUi *ui, i64 row_idx, i32 ry, i32 rh, Rect clip_r,
                                 i32 fpx, f32 dpi, b32 hot, OvlHoverTip *out_tip) {
    NoteApp *app = ui->app;
    if (!app || !app->overlays || app->overlay_count <= 0 || clip_r.w <= 0 || clip_r.h <= 0) return;
    i32 ppx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)OVL_PILL_FONT_SUB, OVL_PILL_FONT_SUB));
    OS_FontMetrics pfm = os_font_metrics(OS_FONT_REGULAR, ppx);
    i32 pad_x = ui_sc(dpi, (f32)OVL_PILL_PAD_X, OVL_PILL_PAD_X_MIN);
    i32 pad_y = ui_sc(dpi, (f32)OVL_PILL_PAD_Y, OVL_PILL_PAD_Y);
    i32 next_gap = ui_sc(dpi, (f32)OVL_PILL_NEXT_GAP, OVL_PILL_NEXT_MIN);
    i32 ph = i32_min(i32_max(1, rh - 2), pfm.line_height + pad_y * 2);
    i32 py = ry + (rh - ph) / 2;
    i32 badge_r = clip_r.x + clip_r.w - pad_x;

    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (tab_h_is_valid(ov->tab) && tab_h_to_idx0(ov->tab) != app->active_tab) continue;
        if (ov->line != row_idx || !ov->label[0]) continue;
        if (!ovl_draw_compact_badge(ui, oi, ov, py, ph, ppx, pfm.line_height, pad_x, next_gap,
                                    clip_r, &badge_r, hot, out_tip)) {
            break;
        }
    }
}
