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
        isize c0 = p;
        while (p < r1 && seg.data[p] != '\t') p++;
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
                                 i32 tab_w, i32 base_26_6, i32 *io_pen, MdSpanQuery *sq) {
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
        isize c0 = p;
        while (p < r1 && seg.data[p] != '\t') p++;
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
                                  OS_FontStyle st, i32 use_px, f32 dpi, i32 tab_w,
                                  isize q_lo, isize q_hi, i32 *out_x0, i32 *out_x1) {
    MdLinkHit q;
    mem_zero(&q, sizeof(q));
    q.span_q.active = 1;
    q.span_q.q_lo = isize_clamp(0, q_lo, seg.len);
    q.span_q.q_hi = isize_clamp(q.span_q.q_lo, q_hi, seg.len);
    (void)md_draw_inline_runs(0, th, seg, tx, row_y, row_y, row_h, st, use_px, dpi, tab_w,
                              rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, &q);
    *out_x0 = q.span_q.has_lo ? q.span_q.x0 : tx;
    *out_x1 = q.span_q.has_hi ? q.span_q.x1 : *out_x0;
}

/* ---- Inline WYSIWYG Row Overlay + Find Highlight Pass & Bullet Renderer ---- */

static b32 md_hl_inline_row_highlights(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                       const VisRowInfo *vr, Str lstr, Str seg, Rect text_r,
                                       i32 base_x, i32 card_x, i32 tx, i32 content_y, i32 content_h,
                                       i32 hl_h, OS_FontStyle st, i32 use_px, f32 dpi, i32 tab_w,
                                       Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel,
                                       MdHlRect *hls, i32 *out_hl_n) {
    b32 had_hl = 0;
    i32 hl_n = 0;
    i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);

    if (app && app->overlays && app->overlay_count > 0) {
        for (i32 oi = 0; oi < app->overlay_count; ++oi) {
            const NoteOverlay *ov = &app->overlays[oi];
            if (ov->tab_idx >= 0 && ov->tab_idx != app->active_tab) continue;
            if (ov->line != vr->line_idx) continue;

            b32 is_cur = (oi == app->overlay_cur) ? 1 : 0;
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
                        md_hl_map_inline_span(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w,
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
            md_hl_map_inline_span(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w,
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

static i32 md_hl_nearest_col_span(const i32 *rs_arr, const i32 *re_arr, i32 lim,
                                  i32 ncols, i32 col_s, i32 col_e) {
    if (ncols <= 0) return IDX_NONE;
    for (i32 c = 0; c < lim; ++c) {
        if (re_arr[c] > rs_arr[c] && col_s < re_arr[c] && col_e > rs_arr[c]) return IDX_NONE;
    }
    i32 best = 0;
    i32 best_d = I32_MAX;
    for (i32 c = 0; c < lim; ++c) {
        i32 d = (col_s < rs_arr[c]) ? (rs_arr[c] - col_s)
              : ((col_s > re_arr[c]) ? (col_s - re_arr[c]) : 0);
        if (d < best_d) {
            best_d = d;
            best = c;
        }
    }
    return i32_clamp(0, best, ncols - 1);
}

static i32 md_hl_md_tbl_fallback_col(const MdTblCellSpan *spans, i32 nc, i32 ncols,
                                     i32 col_s, i32 col_e) {
    i32 lim = i32_min(i32_min(nc, ncols), NOTE_TBL_MAX_COLS);
    i32 rs[NOTE_TBL_MAX_COLS];
    i32 re[NOTE_TBL_MAX_COLS];
    for (i32 c = 0; c < lim; ++c) {
        rs[c] = spans[c].raw_s;
        re[c] = spans[c].raw_e;
    }
    return md_hl_nearest_col_span(rs, re, lim, ncols, col_s, col_e);
}

static void md_hl_md_tbl_cell(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                              const VisRowInfo *vr, const MdTblCellSpan *spans, i32 nc, i32 ncols,
                              i32 col, Str txt, Str fit, OS_FontStyle st, i32 fpx, f32 dpi,
                              i32 tx, Rect cr, Rect clip_r, Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel) {
    Rect inner = rect_pad(cr, 1);
    if (inner.w <= 0 || inner.h <= 0 || clip_r.w <= 0 || clip_r.h <= 0) return;

    if (app && app->overlays && app->overlay_count > 0) {
        i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
        b32 clipped = 0;
        for (i32 oi = 0; oi < app->overlay_count; ++oi) {
            const NoteOverlay *ov = &app->overlays[oi];
            if (ov->tab_idx >= 0 && ov->tab_idx != app->active_tab) continue;
            if (ov->line != vr->line_idx) continue;

            b32 is_cur = (oi == app->overlay_cur) ? 1 : 0;
            Color base_c = ovl_kind_color(th, ov->kind);
            if (ov->col_end <= ov->col_start) {
                if (!clipped) {
                    canvas_push_clip(c, clip_r);
                    clipped = 1;
                }
                ovl_draw_row_tint(c, inner, (col == 0) ? bar_w : 0, base_c, is_cur);
                continue;
            }
            if (col < nc && spans[col].raw_e > spans[col].raw_s &&
                ov->col_start < spans[col].raw_e && ov->col_end > spans[col].raw_s) {
                isize u0 = md_tbl_raw_rel_to_clean(spans[col].raw, i32_max(ov->col_start, spans[col].raw_s) - spans[col].raw_s, txt.len);
                isize u1 = md_tbl_raw_rel_to_clean(spans[col].raw, i32_min(ov->col_end, spans[col].raw_e) - spans[col].raw_s, txt.len);
                i32 x0 = inner.x;
                i32 x1 = inner.x;
                md_hl_cell_span_px(txt, fit, u0, u1, st, fpx, tx, inner, &x0, &x1);
                md_hl_draw_cell_box(c, clip_r, &clipped, x0, x1, inner, base_c, is_cur);
            } else if (col == md_hl_md_tbl_fallback_col(spans, nc, ncols, ov->col_start, ov->col_end)) {
                md_hl_draw_cell_box(c, clip_r, &clipped, inner.x, inner.x + inner.w, inner, base_c, is_cur);
            }
        }
        if (clipped) canvas_pop_clip(c);
    }

    b32 cur_cell = (has_sel && col < nc &&
                    sel_lo < vr->line_doc_start + (i64)spans[col].raw_e &&
                    sel_hi > vr->line_doc_start + (i64)spans[col].raw_s);
    md_hl_draw_cell_find(c, th, txt, fit, st, fpx, tx, inner, clip_r,
                         find_q, app->find_case_sensitive, app->find_whole_word, cur_cell);
}

/* ---- CSV/TSV Spreadsheet Table Overlay, Find & Badge Helpers ---- */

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

static i32 md_hl_csv_fallback_col(const NoteTblCell *cells, i32 nc, i32 col_count,
                                  i32 col_s, i32 col_e) {
    i32 lim = i32_min(i32_min(nc, col_count), NOTE_TBL_MAX_COLS);
    i32 rs[NOTE_TBL_MAX_COLS];
    i32 re[NOTE_TBL_MAX_COLS];
    for (i32 c = 0; c < lim; ++c) {
        rs[c] = cells[c].raw_s;
        re[c] = cells[c].raw_e;
    }
    return md_hl_nearest_col_span(rs, re, lim, col_count, col_s, col_e);
}

static void md_hl_csv_row_tint(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                               i64 row_idx, Rect band_r, f32 dpi) {
    if (!app || !app->overlays || app->overlay_count <= 0 || band_r.w <= 0 || band_r.h <= 0) return;
    i32 bar_w = ui_sc(dpi, (f32)OVL_BAR_W, OVL_BAR_W_MIN);
    for (i32 oi = 0; oi < app->overlay_count; ++oi) {
        const NoteOverlay *ov = &app->overlays[oi];
        if (ov->tab_idx >= 0 && ov->tab_idx != app->active_tab) continue;
        if (ov->line != row_idx || ov->col_end > ov->col_start) continue;
        b32 is_cur = (oi == app->overlay_cur) ? 1 : 0;
        ovl_draw_row_tint(c, band_r, bar_w, ovl_kind_color(th, ov->kind), is_cur);
    }
}

static void md_hl_csv_cell_hl(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                              i64 row_idx, Str line, const NoteTblCell *cells, i32 nc, i32 col_count,
                              i32 col, Str txt, Str fit, OS_FontStyle st, i32 fpx,
                              i32 tx, Rect cr, Rect row_clip, Str find_q, b32 is_cur_cell) {
    Rect inner = rect_pad(cr, 1);
    Rect clip_r = rect_intersect(row_clip, inner);
    if (inner.w <= 0 || inner.h <= 0 || clip_r.w <= 0 || clip_r.h <= 0) return;

    if (app && app->overlays && app->overlay_count > 0) {
        b32 clipped = 0;
        for (i32 oi = 0; oi < app->overlay_count; ++oi) {
            const NoteOverlay *ov = &app->overlays[oi];
            if (ov->tab_idx >= 0 && ov->tab_idx != app->active_tab) continue;
            if (ov->line != row_idx || ov->col_end <= ov->col_start) continue;
            b32 is_cur = (oi == app->overlay_cur) ? 1 : 0;
            Color base_c = ovl_kind_color(th, ov->kind);
            if (col < nc && cells[col].raw_e > cells[col].raw_s &&
                ov->col_start < cells[col].raw_e && ov->col_end > cells[col].raw_s) {
                isize u0 = md_hl_csv_raw_to_clean(line, cells[col], i32_max(ov->col_start, cells[col].raw_s));
                isize u1 = md_hl_csv_raw_to_clean(line, cells[col], i32_min(ov->col_end, cells[col].raw_e));
                i32 x0 = inner.x;
                i32 x1 = inner.x;
                md_hl_cell_span_px(txt, fit, u0, u1, st, fpx, tx, inner, &x0, &x1);
                md_hl_draw_cell_box(c, clip_r, &clipped, x0, x1, inner, base_c, is_cur);
            } else if (col == md_hl_csv_fallback_col(cells, nc, col_count, ov->col_start, ov->col_end)) {
                md_hl_draw_cell_box(c, clip_r, &clipped, inner.x, inner.x + inner.w, inner, base_c, is_cur);
            }
        }
        if (clipped) canvas_pop_clip(c);
    }

    md_hl_draw_cell_find(c, th, txt, fit, st, fpx, tx, inner, clip_r,
                         find_q, app->find_case_sensitive, app->find_whole_word, is_cur_cell);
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
        if (ov->tab_idx >= 0 && ov->tab_idx != app->active_tab) continue;
        if (ov->line != row_idx || !ov->label[0]) continue;
        if (!ovl_draw_compact_badge(ui, oi, ov, py, ph, ppx, pfm.line_height, pad_x, next_gap,
                                    clip_r, &badge_r, hot, out_tip)) {
            break;
        }
    }
}
