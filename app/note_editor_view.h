#pragma once

#include "base/base_prof.h"

/*
 * app/note_editor_view.h — Virtual Viewport Editor Canvas (Pure C11, zero libc/OS headers).
 *
 * Renders ONLY visible lines from the piece-table document (O(viewport_rows), constant RAM
 * regardless of file size), with syntax highlighting, intelligent CJK-aware word wrap,
 * line-number gutter, show-whitespace glyphs, selection & find highlights, and virtual scrollbar.
 */

enum {
    NE_MAX_VIS_ROWS    = 256,   NE_FONT_PX_MIN     = 8,      NE_FONT_PX_MAX     = 72,
    NE_LINE_PAD_Y      = 4,     NE_GUTTER_PAD_X    = 10,     NE_TEXT_PAD_X      = 8,
    NE_TEXT_PAD_Y      = 6,     NE_GUTTER_MIN_DIGS = 4,      NE_CARET_W_MIN     = 2,
    NE_SCROLL_LINES_WHL = 3,    NE_DBLCLK_DIST     = 6,      NE_CLICK_WORD      = 2,
    NE_CLICK_LINE      = 3,     NE_VBAR_THUMB_MIN  = 24,     NE_VBAR_INSET      = 2,
    NE_WS_DOT_MIN      = 2,     NE_WS_IDEO_SPACE   = 0x3000u, NE_SYN_BUF_CAP    = 65536,
    NE_SYN_SPAN_CAP    = 4096,  NE_HSCROLL_STEP_PX = 48,     NE_DEC_BASE        = 10,
    NE_MIN_DIGIT_W     = 6,     NE_WS_DOT_DIV      = 9,      NE_WS_TAB_IN_L     = 3,
    NE_WS_TAB_IN_R     = 4,     NE_WS_TAB_MIN_ADV  = 6,      NE_WS_TAB_TIP      = 3,
    NE_WS_IDEO_DIV     = 6,     NE_WS_IDEO_MIN     = 4,      NE_EOL_FONT_SUB    = 4,
    NE_EOL_GAP_X       = 4,     NE_VBAR_MIN_H      = 4,      NE_VBAR_MIN_W      = 8,
    NE_WRAP_MIN_W      = 40,    NE_SEL_EOL_MIN_W   = 6,      NE_CARET_MIN_H     = 4,
    NE_PPI_MIN         = 48,    NE_PPI_MAX         = 600,    NE_SCROLL_MAX_REM_PX = 4096,
    NE_ASCII_CTRL_MAX  = 0x20u, NE_ASCII_DEL       = 0x7Fu,
    NE_UTF8_SURR_LO    = 0xD800u, NE_UTF8_SURR_HI  = 0xDFFFu,
};

static inline b32 note_tab_wants_line_numbers(const NoteApp *app, const NoteTab *tab);

static const f64 NE_DBLCLK_SEC           = 0.45;
static const f32 NE_HALF_ROUND           = 0.5f;
static const f32 NE_STROKE_BIAS          = 0.25f;
static const f32 NE_DEFAULT_PPI          = 96.0f;
static const f32 NE_MARGIN_IN_AUTO       = 10.0f;
static const f32 NE_MARGIN_IN_COMPACT    = 7.5f;
static const f32 NE_MARGIN_IN_BALANCED   = 9.5f;
static const f32 NE_MARGIN_IN_WIDE       = 12.0f;
static const f32 NE_MARGIN_AUTO_SLACK_IN = 1.25f;
static const f32 NE_SCROLL_SMOOTH_STEP   = 44.0f;

typedef struct {
    i64 line_idx;
    i64 line_doc_start;
    i32 subrow;
    i32 seg_start;
    i32 seg_end;
    i32 y;
    i32 row_h;
    i32 syn_base_off;
    i32 md_marker_len;
    i32 md_pad_top;
    i32 md_pad_bot;
    i32 md_first_ind;
    u8  md_kind;
    u8  md_level;
    u8  md_fence_lang;
    b32 is_last_subrow;
} VisRowInfo;

static inline f32 editor_dpi(const NoteApp *app) {
    return (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
}
static i32 editor_font_px(const NoteApp *app) {
    i32 base = app ? i32_clamp(NOTE_FONT_SIZE_MIN, app->editor_font_size, NOTE_FONT_SIZE_MAX)
                   : NOTE_FONT_SIZE_DEF;
    f32 dpi = editor_dpi(app);
    return i32_clamp(NE_FONT_PX_MIN, (i32)((f32)base * dpi + NE_HALF_ROUND), NE_FONT_PX_MAX);
}
static inline i32 editor_line_pad_y(const NoteApp *app) {
    return ui_sc(editor_dpi(app), (f32)NE_LINE_PAD_Y, NE_LINE_PAD_Y);
}
static inline i32 editor_gutter_pad_x(const NoteApp *app) {
    return ui_sc(editor_dpi(app), (f32)NE_GUTTER_PAD_X, NE_GUTTER_PAD_X);
}
static inline i32 editor_text_pad_x(const NoteApp *app) {
    return ui_sc(editor_dpi(app), (f32)NE_TEXT_PAD_X, NE_TEXT_PAD_X);
}
static inline i32 editor_text_pad_y(const NoteApp *app) {
    return ui_sc(editor_dpi(app), (f32)NE_TEXT_PAD_Y, NE_TEXT_PAD_Y);
}
static i32 editor_line_height_style(const NoteApp *app, OS_FontStyle style) {
    return os_font_metrics(style, editor_font_px(app)).line_height + editor_line_pad_y(app);
}
static inline i32 editor_line_height_for(const NoteApp *app, const NoteTab *tab) {
    return editor_line_height_style(app, editor_tab_font_style(tab));
}
static inline i32 editor_line_height(const NoteApp *app) {
    return editor_line_height_style(app, OS_FONT_MONO);
}

static i32 editor_gutter_width(const NoteApp *app, const NoteTab *tab) {
    if (!note_tab_wants_line_numbers(app, tab)) return 0;
    i32 fpx = editor_font_px(app);
    i64 tot = doc_total_lines(&tab->doc);
    i32 digits = 1;
    i64 v = tot;
    while (v >= NE_DEC_BASE) {
        v /= NE_DEC_BASE;
        digits++;
    }
    if (digits < NE_GUTTER_MIN_DIGS) digits = NE_GUTTER_MIN_DIGS;
    i32 dw = os_text_width(editor_tab_font_style(tab), fpx, STR("0"));
    if (dw < NE_MIN_DIGIT_W) dw = NE_MIN_DIGIT_W;
    return digits * dw + editor_gutter_pad_x(app) * 2 + note_v3_fold_gutter_extra(app, tab);
}

static f32 editor_physical_ppi(const NoteApp *app) {
    OS_ScreenFontInfo si = os_font_screen_info();
    if (si.ppi >= NE_PPI_MIN && si.ppi <= NE_PPI_MAX) return (f32)si.ppi;
    return NE_DEFAULT_PPI * editor_dpi(app);
}

static i32 editor_margin_px(const NoteApp *app, const NoteTab *tab, i32 avail_w, i32 fpx, i32 gutter_w) {
    (void)fpx;
    if (tab && tab->word_mode && tab->word_page_layout) return note_word_page_margin_px(app, tab, avail_w, gutter_w);
    return note_app_wide_margin_px(app, avail_w, gutter_w, editor_text_pad_x(app));
}

typedef struct {
    Rect         text_r;
    i32          base_x;
    i32          text_pad_x;
    i32          hscroll;
    i32          fpx;
    f32          dpi;
    i32          eff_tab_w;
    b32          md_wy;
    OS_FontStyle font_style;
} EditorHitCtx;

static i64 md_hit_doc_offset(const VisRowInfo *vr, Str lstr, i32 mouse_x, const EditorHitCtx *hc);
static void editor_line_visual_metrics(NoteApp *app, const NoteTab *tab, i64 line_idx,
                                       i64 active_ln, i32 lh, i32 fpx, f32 dpi,
                                       i32 wrap_w, i32 tab_w, i32 *out_nseg,
                                       i32 *out_base_h, i32 *out_pad_top, i32 *out_pad_bot);
static void editor_calc_max_scroll_md(NoteApp *app, const NoteTab *tab, i64 total_lines,
                                      i32 view_h, i32 lh, i32 fpx, f32 dpi,
                                      i32 wrap_w, i32 eff_tw,
                                      i64 *out_max_line, i32 *out_max_sub);

#include "app/note_editor_bars.h"
#include "app/note_links.h"
#include "app/note_md_wysiwyg.h"
#include "app/note_word_pages.h"
#define NOTE_IMG_EDITOR_HIT
#include "app/note_img_clip.h"
#undef NOTE_IMG_EDITOR_HIT

static i32 md_wrap_and_pad_line(const NoteDoc *doc, i64 line_idx, Str line, MdLineInfo *info,
                                b32 word_wrap, i32 fpx, f32 dpi, i32 eff_tab_w, i32 wrap_w,
                                NoteWrapSeg *segs, i32 max_segs) {
    i32 nseg = i32_max(1, md_wrap_line_segs(line, info, word_wrap, fpx, dpi,
                                            eff_tab_w, wrap_w, segs, max_segs));
    if ((info->kind == MD_ROW_LIST || info->kind == MD_ROW_TASK_UNCHECKED ||
         info->kind == MD_ROW_TASK_CHECKED) &&
        md_list_needs_loose_gap(doc, line_idx, line, info->marker_len, nseg)) {
        info->pad_bot = ui_sc(dpi, (f32)MD_LIST_LOOSE_GAP, MD_LIST_LOOSE_GAP_MIN);
    }
    return nseg;
}

static void editor_line_visual_metrics(NoteApp *app, const NoteTab *tab, i64 line_idx,
                                       i64 active_ln, i32 lh, i32 fpx, f32 dpi,
                                       i32 wrap_w, i32 tab_w, i32 *out_nseg,
                                       i32 *out_base_h, i32 *out_pad_top, i32 *out_pad_bot) {
    i32 nseg = 1;
    i32 base_h = i32_max(1, lh);
    i32 pad_top = 0;
    i32 pad_bot = 0;
    (void)active_ln;
    b32 md_wy = (tab && (tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) && tab->md_wysiwyg) ? 1 : 0;
    if (md_wy) {
        ArenaTemp scratch = scratch_begin(0, 0);
        u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
        NoteWrapSeg *segs = arena_push_raw(scratch.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
        MdFenceState fs;
        md_scan_fence_state_before(&tab->doc, line_idx, &fs);
        i64 lread = doc_read_line(&tab->doc, line_idx, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str ls = str_make(lbuf, (isize)lread);
        MdLineInfo inf = md_classify_line(app, tab, line_idx, ls, 0, &fs, lh, fpx, dpi, wrap_w);
        nseg = md_wrap_and_pad_line(&tab->doc, line_idx, ls, &inf, note_tab_effective_word_wrap(app, tab), fpx, dpi,
                                    tab_w, wrap_w, segs, NOTE_WRAP_MAX_SEGS);
        base_h = i32_max(1, inf.row_h);
        pad_top = inf.pad_top;
        pad_bot = inf.pad_bot;
        scratch_end(scratch);
    } else if (app && note_tab_effective_word_wrap(app, tab) && tab) {
        nseg = editor_line_subrow_count(app, tab, line_idx, fpx, wrap_w, tab_w);
    }
    if (out_nseg) *out_nseg = nseg;
    if (out_base_h) *out_base_h = base_h;
    if (out_pad_top) *out_pad_top = pad_top;
    if (out_pad_bot) *out_pad_bot = pad_bot;
}

static void editor_walk_back_px(NoteApp *app, const NoteTab *tab,
                                i64 start_ln, i32 start_sub, i64 active_ln,
                                i32 max_h, i32 lh, i32 fpx, f32 dpi,
                                i32 wrap_w, i32 eff_tw,
                                i64 *out_ln, i32 *out_sub) {
    if (!app || !tab || start_ln < 0) {
        if (out_ln) *out_ln = 0;
        if (out_sub) *out_sub = 0;
        return;
    }
    b32 md_wy = ((tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) && tab->md_wysiwyg) ? 1 : 0;
    i32 budget = i32_max(1, max_h);
    if (!md_wy) {
        i32 fit_rows = i32_max(1, budget / i32_max(1, lh));
        i32 s_sub = start_sub;
        if (s_sub < 0) {
            s_sub = note_tab_effective_word_wrap(app, tab)
                        ? i32_max(0, editor_line_subrow_count(app, tab, start_ln, fpx, wrap_w, eff_tw) - 1)
                        : 0;
        }
        if (!note_tab_effective_word_wrap(app, tab)) {
            i64 ln = start_ln;
            for (i32 r = fit_rows - 1; r > 0 && ln > 0; --r) ln = note_fold_next_visible_line(tab, ln - 1, -1);
            if (out_ln) *out_ln = ln;
            if (out_sub) *out_sub = 0;
        } else {
            editor_walk_back_subrows(app, tab, start_ln, s_sub, fit_rows - 1,
                                     fpx, wrap_w, eff_tw, out_ln, out_sub);
        }
        return;
    }

    i32 max_back = i32_min(NE_MAX_VIS_ROWS - 1, (budget / i32_max(1, lh / 2)) + 2);
    i64 scan_lo = i64_max(0, start_ln - (i64)max_back);
    i32 count = (i32)(start_ln - scan_lo) + 1;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(scratch.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i32 *row_hs = arena_push_raw(scratch.arena, i32, (usize)count);
    i32 *pad_ts = arena_push_raw(scratch.arena, i32, (usize)count);
    i32 *pad_bs = arena_push_raw(scratch.arena, i32, (usize)count);
    i32 *nsegs = arena_push_raw(scratch.arena, i32, (usize)count);

    MdFenceState fs;
    md_fence_state_reset(&fs);
    md_scan_fence_state_before(&tab->doc, scan_lo, &fs);

    (void)active_ln;
    for (i32 i = 0; i < count; ++i) {
        i64 li = scan_lo + (i64)i;
        i64 lr = doc_read_line(&tab->doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str ls = str_make(lbuf, (isize)lr);
        MdLineInfo inf = md_classify_line(app, tab, li, ls, 0, &fs,
                                          lh, fpx, dpi, wrap_w);
        nsegs[i] = md_wrap_and_pad_line(&tab->doc, li, ls, &inf, note_tab_effective_word_wrap(app, tab), fpx, dpi,
                                        eff_tw, wrap_w, segs, NOTE_WRAP_MAX_SEGS);
        row_hs[i] = i32_max(1, inf.row_h);
        pad_ts[i] = inf.pad_top;
        pad_bs[i] = inf.pad_bot;
    }

    i32 idx = count - 1;
    i32 sub = (start_sub < 0) ? i32_max(0, nsegs[idx] - 1) : i32_clamp(0, start_sub, nsegs[idx] - 1);
    i32 accum_h = editor_subrow_h(row_hs[idx], pad_ts[idx], pad_bs[idx], sub, nsegs[idx]);
    for (;;) {
        if (sub > 0) {
            i32 ph = editor_subrow_h(row_hs[idx], pad_ts[idx], pad_bs[idx], sub - 1, nsegs[idx]);
            if (accum_h + ph > budget) break;
            sub--;
            accum_h += ph;
        } else {
            if (idx <= 0) break;
            i32 psub = nsegs[idx - 1] - 1;
            i32 prev_h = editor_subrow_h(row_hs[idx - 1], pad_ts[idx - 1], pad_bs[idx - 1], psub, nsegs[idx - 1]);
            if (accum_h + prev_h > budget) break;
            idx--;
            sub = psub;
            accum_h += prev_h;
        }
    }

    if (out_ln) *out_ln = scan_lo + (i64)idx;
    if (out_sub) *out_sub = note_tab_effective_word_wrap(app, tab) ? sub : 0;
    scratch_end(scratch);
}

static void editor_calc_max_scroll_md(NoteApp *app, const NoteTab *tab, i64 total_lines,
                                      i32 view_h, i32 lh, i32 fpx, f32 dpi,
                                      i32 wrap_w, i32 eff_tw,
                                      i64 *out_max_line, i32 *out_max_sub) {
    if (!app || !tab || total_lines <= 0) {
        if (out_max_line) *out_max_line = 0;
        if (out_max_sub) *out_max_sub = 0;
        return;
    }
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    editor_walk_back_px(app, tab, total_lines - 1, IDX_NONE, cur_ln, i32_max(lh, view_h - lh),
                        lh, fpx, dpi, wrap_w, eff_tw, out_max_line, out_max_sub);
}

typedef struct {
    Rect text_r;
    i32  text_pad_y;
    i32  lh;
    i32  fpx;
    f32  dpi;
    i32  wrap_w;
    i32  eff_tab_w;
    b32  do_syn;
    b32  md_wy;
    i64  total_lines;
    u8  *syn_buf;
    u8  *tmp_lbuf;
    NoteWrapSeg *segs;
} EditorVisCtx;

static i32 editor_collect_vis_rows(NoteApp *app, const NoteTab *tab, const EditorVisCtx *vc,
                                   const MdFenceState *start_fs, i64 cur_line,
                                   b32 has_sel, i64 sel_lo, i64 sel_hi,
                                   VisRowInfo *rows, Str *row_lines,
                                   i32 *out_syn_len, i32 *out_vis_max_px) {
    (void)cur_line;
    (void)has_sel;
    (void)sel_lo;
    (void)sel_hi;
    MdFenceState run_fs = *start_fs;
    i32 syn_len = 0;
    i32 vis_max_px = 0;
    i32 row_count = 0;
    i32 sub_px = (i32)(tab->scroll_px_off + NE_HALF_ROUND);
    i32 cur_y = vc->text_r.y + vc->text_pad_y - sub_px;
    i64 li = tab->top_line;
    i32 skip_sub = note_tab_effective_word_wrap(app, tab) ? i32_max(0, tab->top_subrow) : 0;

    PROF_BEGIN("note_editor_read_wrap");
    while (li < vc->total_lines && cur_y < vc->text_r.y + vc->text_r.h && row_count < NE_MAX_VIS_ROWS) {
        if (note_fold_line_is_hidden(tab, li)) {
            i64 next_li = note_fold_next_visible_line(tab, li, 1);
            if (next_li <= li) break;
            li = next_li;
            skip_sub = 0;
            continue;
        }
        i64 lstart = 0;
        i64 lread = doc_read_line(&tab->doc, li, vc->tmp_lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        u8 *lcopy = 0;
        if (lread > 0) {
            lcopy = arena_push_raw(&app->frame, u8, (usize)lread);
            mem_copy(lcopy, vc->tmp_lbuf, (usize)lread);
        }
        Str lstr = str_make(lcopy, (isize)lread);
        if (!note_tab_effective_word_wrap(app, tab) && lstr.len > 0) {
            i32 lw = note_measure_span_px(lstr, 0, lstr.len, 0, editor_tab_font_style(tab), vc->fpx, vc->eff_tab_w);
            if (lw > vis_max_px) vis_max_px = lw;
        }

        i32 syn_off = -1;
        if (vc->do_syn && vc->syn_buf && syn_len + (i32)lread + 1 < NE_SYN_BUF_CAP) {
            syn_off = syn_len;
            if (lread > 0) mem_copy(vc->syn_buf + syn_len, vc->tmp_lbuf, (usize)lread);
            syn_len += (i32)lread;
            vc->syn_buf[syn_len++] = '\n';
        }

        MdLineInfo md_inf;
        mem_zero(&md_inf, sizeof(md_inf));
        md_inf.kind = MD_ROW_RAW;
        md_inf.row_h = vc->lh;
        i32 nseg = 1;
        if (vc->md_wy) {
            md_inf = md_classify_line(app, tab, li, lstr, 0, &run_fs,
                                      vc->lh, vc->fpx, vc->dpi, vc->wrap_w);
            nseg = md_wrap_and_pad_line(&tab->doc, li, lstr, &md_inf, note_tab_effective_word_wrap(app, tab),
                                        vc->fpx, vc->dpi, vc->eff_tab_w, vc->wrap_w,
                                        vc->segs, NOTE_WRAP_MAX_SEGS);
        } else if (note_tab_effective_word_wrap(app, tab)) {
            nseg = note_wrap_line(lstr, editor_tab_font_style(tab), vc->fpx, vc->eff_tab_w,
                                  vc->wrap_w, vc->segs, NOTE_WRAP_MAX_SEGS);
        } else {
            vc->segs[0].start = 0;
            vc->segs[0].end = (i32)lstr.len;
            vc->segs[0].width_px = 0;
        }
        if (skip_sub >= nseg) skip_sub = i32_max(0, nseg - 1);

        for (i32 si = skip_sub; si < nseg && cur_y < vc->text_r.y + vc->text_r.h && row_count < NE_MAX_VIS_ROWS; ++si) {
            i32 pt = (si == 0) ? md_inf.pad_top : 0;
            i32 pb = (si == nseg - 1) ? md_inf.pad_bot : 0;
            i32 rh = md_inf.row_h + pt + pb;
            rows[row_count].line_idx = li;
            rows[row_count].line_doc_start = lstart;
            rows[row_count].subrow = si;
            rows[row_count].seg_start = vc->segs[si].start;
            rows[row_count].seg_end = vc->segs[si].end;
            rows[row_count].y = cur_y;
            rows[row_count].row_h = rh;
            rows[row_count].syn_base_off = syn_off;
            rows[row_count].md_marker_len = md_inf.marker_len;
            rows[row_count].md_pad_top = pt;
            rows[row_count].md_pad_bot = pb;
            rows[row_count].md_first_ind = (si == 0) ? md_inf.first_ind : 0;
            rows[row_count].md_kind = md_inf.kind;
            rows[row_count].md_level = md_inf.level;
            rows[row_count].md_fence_lang = md_inf.fence_lang;
            rows[row_count].is_last_subrow = (si == nseg - 1) ? 1 : 0;
            row_lines[row_count] = lstr;
            row_count++;
            cur_y += rh;
        }
        skip_sub = 0;
        li++;
    }
    PROF_END();
    if (out_syn_len) *out_syn_len = syn_len;
    if (out_vis_max_px) *out_vis_max_px = vis_max_px;
    return row_count;
}

#include "app/note_syn_state.h"

static void draw_editor_viewport(NoteUi *ui, NoteTab *tab, Rect er) {
    PROF_BEGIN("note_editor_viewport");
    NoteApp *app = ui->app;
    app->caret_anchor_valid = 0;
    if (app->distraction_free) {
        app->anchors.tabs_rect = rect_make(0, 0, 0, 0);
        app->anchors.toolbar_rect = rect_make(0, 0, 0, 0);
        app->anchors.status_rect = rect_make(0, 0, 0, 0);
    }
    if (tab && (tab->view_id == VIEW_TABLE || (syn_lang_is_table(tab->lang) && tab->md_wysiwyg)) &&
        !tab->doc.is_binary && !tab->is_diff) {
        PROF_BEGIN("note_table_view");
        note_table_draw_viewport(ui, tab, er);
        PROF_END();
        PROF_END();
        return;
    }
    if (note_diff_is_active(app)) {
        PROF_BEGIN("note_diff_view");
        note_diff_draw_viewport(ui, er);
        PROF_END();
        PROF_END();
        return;
    }
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 sb_w = ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W);
    Rect vbar_r = rect_cut_right(&er, sb_w);
    f32 dpi = editor_dpi(app);
    i32 fpx = editor_font_px(app);
    i32 text_pad_x = editor_text_pad_x(app);
    i32 text_pad_y = editor_text_pad_y(app);
    i32 gutter_pad_x = editor_gutter_pad_x(app);
    OS_FontStyle fstyle = editor_tab_font_style(tab);
    OS_FontMetrics fm = os_font_metrics(fstyle, fpx);
    i32 lh = editor_line_height_style(app, fstyle);
    i32 vis_rows = i32_max(1, (er.h - text_pad_y) / lh);

    if (!tab) {
        app->last_vis_start_line = 0;
        app->last_vis_end_line = 0;
        editor_draw_empty_state(ui, er, vbar_r);
        PROF_END();
        return;
    }

    b32 allow_mm = (!tab->word_mode && !tab->hex_mode && !tab->is_diff && !tab->doc.is_binary &&
                    tab->view_id != VIEW_TABLE && tab->view_id != VIEW_BIN_INFO &&
                    tab->view_id != VIEW_WORD && tab->view_id != VIEW_HEX &&
                    tab->view_id != VIEW_DIFF) ? 1 : 0;
    i32 mm_w = allow_mm ? note_minimap_width(ui, er) : 0;
    Rect mm_r = (mm_w > 0) ? rect_cut_right(&er, mm_w) : rect_make(0, 0, 0, 0);

    i32 eff_tab_w = note_tab_effective_tab_width(app, tab);
    i64 total_lines = doc_total_lines(&tab->doc);
    note_fold_sync_viewport(app, tab, ui->now_sec);
    i32 orig_er_h = er.h;

    b32 page_mode = note_word_is_page_mode(tab);
    i32 gutter_w = editor_gutter_width(app, tab);
    i32 margin_x = page_mode ? 0 : editor_margin_px(app, tab, er.w, fpx, gutter_w);
    b32 margin_consumed = 0, margin_rail_hot = 0;
    if (!page_mode) {
        note_editor_margin_rails_step(ui, tab, er, gutter_w, text_pad_x, dpi, &margin_x, &margin_consumed, &margin_rail_hot);
    }
    i32 est_page_w = page_mode ? note_word_calc_page_geom(app, tab, er.x, er.w, gutter_w, lh).text_w
                               : ((margin_x > 0) ? i32_max(1, er.w - margin_x * 2) : er.w);
    i32 est_wrap_w = i32_max(NE_WRAP_MIN_W, i32_max(1, est_page_w - (page_mode ? 0 : gutter_w)) - text_pad_x * 2);

    b32 show_hbar = 0;
    i32 hbar_content_w = 0;
    if (note_tab_effective_word_wrap(app, tab)) {
        tab->max_vis_line_px = 0;
        tab->dragging_hbar = 0;
    } else {
        hbar_content_w = (tab->max_vis_line_px > 0) ? (tab->max_vis_line_px + text_pad_x) : 0;
        show_hbar = (orig_er_h > sb_w * 2 && (tab->scroll_x > 0 || tab->max_vis_line_px > est_wrap_w));
    }
    Rect hbar_r = {0};
    if (show_hbar) {
        hbar_r = rect_cut_bottom(&er, sb_w);
        vis_rows = i32_max(1, (er.h - text_pad_y) / lh);
    }

    b32 md_wy = ((tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) && tab->md_wysiwyg) ? 1 : 0;
    i64 cur_line = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 max_top_line = 0;
    i32 max_top_sub = 0;
    b32 hot = 0;
    Rect right_m = rect_make(0, 0, 0, 0), gutter_r = rect_make(0, 0, 0, 0), text_r = er;
    i32 wrap_w = est_wrap_w;
    EditorVbarCtx vb_ctx = { vbar_r, total_lines, 0, cur_line, 0, vis_rows, lh, fpx, est_wrap_w, eff_tab_w, show_hbar ? sb_w : 0, dpi, md_wy };
    NoteWordPageFrame wp_frame = {0};

    if (page_mode) {
        nwp_viewport_begin(ui, tab, er, vbar_r, show_hbar ? sb_w : 0, gutter_w, text_pad_x, lh, fpx, dpi,
                           eff_tab_w, note_tab_effective_word_wrap(app, tab), md_wy,
                           &wp_frame, &hot, &right_m, &gutter_r, &text_r, &wrap_w);
        if (show_hbar) editor_hbar_step(ui, tab, hbar_r, hbar_content_w, wrap_w, text_pad_x, 0);
        else tab->dragging_hbar = 0;
    } else {
        editor_get_max_scroll(app, tab, total_lines, cur_line, i32_max(lh, er.h - text_pad_y), vis_rows, lh, fpx, dpi, est_wrap_w, eff_tab_w, md_wy, &max_top_line, &max_top_sub);
        editor_clamp_scroll_pos(tab, max_top_line, max_top_sub);
        i64 pre_scroll_top = tab->top_line;
        vb_ctx.max_top_line = max_top_line;
        vb_ctx.max_top_sub = max_top_sub;
        editor_vbar_step(ui, tab, &vb_ctx, 0);
        if (show_hbar) editor_hbar_step(ui, tab, hbar_r, hbar_content_w, est_wrap_w, text_pad_x, 0);
        else tab->dragging_hbar = 0;
        hot = note_editor_canvas_begin(c, inp, ui->f.allow_input && !tab->dragging_vbar && !tab->dragging_hbar, er);
        if (hot && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
        Rect page_r = er;
        if (margin_x > 0) {
            Rect left_m = rect_make(er.x, er.y, margin_x, er.h);
            right_m = rect_make(er.x + er.w - margin_x, er.y, margin_x, er.h);
            draw_rect_fill(c, left_m, th->gutter_bg);
            draw_rect_fill(c, right_m, th->gutter_bg);
            note_editor_margin_draw_rails(c, th, left_m, right_m, margin_rail_hot);
            page_r = rect_make(er.x + margin_x, er.y, i32_max(1, er.w - margin_x * 2), er.h);
        }
        draw_rect_fill(c, page_r, th->bg);
        note_word_apply_page_margins(app, tab, &page_r);
        gutter_r = rect_make(page_r.x, page_r.y, gutter_w, page_r.h);
        text_r = rect_make(page_r.x + gutter_w, page_r.y, i32_max(1, page_r.w - gutter_w), page_r.h);
        if (gutter_w > 0) {
            draw_rect_fill(c, gutter_r, th->gutter_bg);
            draw_rect_fill(c, rect_get_right(gutter_r, 1), th->gutter_border);
        }
        wrap_w = i32_max(NE_WRAP_MIN_W, text_r.w - text_pad_x * 2);
        f32 eff_spd = note_effective_scroll_speed(app);
        if (hot && (ui_wheel_has_y(inp) || ui_wheel_has_x(inp))) {
            b32 ctrl = (inp->mods & OS_MOD_CTRL) != 0;
            f32 h_axis = ui_wheel_horiz_axis(inp);
            if (ctrl && ui_wheel_has_y(inp)) {
                note_app_set_editor_font_size(app, app->editor_font_size + ui_wheel_zoom_step(inp));
                *ui->f.needs_redraw = 1;
            } else if (!note_tab_effective_word_wrap(app, tab) && f32_abs(h_axis) > OS_SCROLL_EPS) {
                i32 hstep = ui_sc(dpi, (f32)NE_HSCROLL_STEP_PX, NE_HSCROLL_STEP_PX);
                i32 hlim = i32_max(tab->scroll_x, i32_max(0, tab->max_vis_line_px + text_pad_x - wrap_w));
                (void)ui_wheel_scroll_i32(&tab->scroll_x, hlim, h_axis, (f32)hstep, eff_spd);
            } else if (ui_wheel_has_y(inp)) {
                f32 step = inp->scroll_is_smooth ? (NE_SCROLL_SMOOTH_STEP * dpi) : (app->tw.scroll_step_px * dpi);
                f32 delta_px = ui_wheel_step_px(inp->scroll_y, step, eff_spd);
                b32 at_top_bound = (delta_px < 0.0f && editor_at_top(tab->top_line, tab->top_subrow) && tab->scroll_px_off <= 0.0f && tab->scroll_rem_px <= 0.0f);
                b32 at_bot_bound = (delta_px > 0.0f && editor_at_bottom(tab->top_line, tab->top_subrow, max_top_line, max_top_sub) && tab->scroll_px_off <= 0.0f && tab->scroll_rem_px >= 0.0f);
                if (at_top_bound || at_bot_bound) {
                    tab->scroll_rem_px = 0.0f;
                    tab->scroll_vel_px = 0.0f;
                } else {
                    tab->scroll_rem_px = f32_clamp(-(f32)NE_SCROLL_MAX_REM_PX, tab->scroll_rem_px + delta_px, (f32)NE_SCROLL_MAX_REM_PX);
                }
            }
        }
        f32 as_dpx = 0.0f;
        if (note_autoscroll_step_delta(ui, max_top_line > 0 || max_top_sub > 0, &as_dpx)) {
            if (!editor_scroll_shift_px(app, tab, as_dpx, lh, max_top_line, max_top_sub, fpx, wrap_w, eff_tab_w)) app->animating = 1;
        }
        if (editor_smooth_scroll_step(app, tab, ui->f.dt, lh, max_top_line, max_top_sub, fpx, wrap_w, eff_tab_w)) app->animating = 1;
        if (((tab->selecting_text && tab->selecting_dragged) || tab->drag_text_state == DRAG_TEXT_ACTIVE) &&
            inp->btn_down[OS_MBTN_LEFT] && app->focus == FOCUS_EDITOR) {
            if (editor_edge_autoscroll(ui, tab, text_r, lh, max_top_line, max_top_sub, fpx, wrap_w, eff_tab_w)) app->animating = 1;
        }
        if (note_fold_line_is_hidden(tab, tab->top_line)) {
            tab->top_line = note_fold_next_visible_line(tab, tab->top_line, tab->top_line >= pre_scroll_top ? 1 : -1);
            tab->top_subrow = 0;
        }
    }
    b32 tufte_mode = (app->overlay_count > 0 && right_m.w >= ui_sc(dpi, (f32)OVL_TUFTE_MIN_W_DP, OVL_TUFTE_MIN_W_MIN));
    b32 in_right_m = (tufte_mode && hot && ui_region_contains(right_m, inp->mouse_x, inp->mouse_y));
    if (in_right_m && ui->f.cursor) *ui->f.cursor = OS_CURSOR_ARROW;
    if (margin_rail_hot && ui->f.cursor) *ui->f.cursor = OS_CURSOR_EW;

    i32 base_x = text_r.x + text_pad_x - (note_tab_effective_word_wrap(app, tab) ? 0 : tab->scroll_x);

    /* Collect visible lines into frame arena for single-pass syntax tokenization + rendering */
    u8 *syn_buf = 0;
    i32 syn_len = 0;
    if (!tab->lang_manual && tab->custom_lang_id <= 0 && tab->path[0] && note_data_lang_count(app) > 0) {
        tab->custom_lang_id = note_data_lang_find_by_path(app, tab->path);
    }
    b32 do_syn = app->syntax_highlight && (tab->lang != SYN_LANG_PLAIN || tab->custom_lang_id > 0);
    if (do_syn) syn_buf = arena_push_raw(&app->frame, u8, NE_SYN_BUF_CAP);

    i64 sel_lo = 0;
    i64 sel_hi = 0;
    b32 has_sel = doc_sel_range(&tab->doc, &sel_lo, &sel_hi);
    u64 pre_click_gen = tab->doc.edit_gen;

    MdFenceState md_fs;
    mem_zero(&md_fs, sizeof(md_fs));
    md_fs.open_line = IDX_NONE;
    if (!page_mode && tab->lang == SYN_LANG_MARKDOWN && (do_syn || md_wy)) {
        md_scan_fence_state_before(&tab->doc, tab->top_line, &md_fs);
    }

    VisRowInfo *rows = arena_push_raw(&app->frame, VisRowInfo, NE_MAX_VIS_ROWS);
    Str *row_lines = arena_push_raw(&app->frame, Str, NE_MAX_VIS_ROWS);
    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    u8 *tmp_lbuf = arena_push_raw(&app->frame, u8, NOTE_LINE_READ_CAP);
    EditorVisCtx vis_ctx = {
        text_r, text_pad_y, lh, fpx, dpi, wrap_w, eff_tab_w,
        do_syn, md_wy, total_lines, syn_buf, tmp_lbuf, segs,
    };
    i32 vis_max_px = 0;
    i32 row_count = page_mode
                        ? nwp_viewport_collect(app, tab, &wp_frame, er, wrap_w, lh, fpx, dpi, eff_tab_w,
                                               note_tab_effective_word_wrap(app, tab), md_wy, do_syn, syn_buf, tmp_lbuf, 0,
                                               rows, row_lines, &syn_len, &vis_max_px)
                        : editor_collect_vis_rows(app, tab, &vis_ctx, &md_fs, cur_line, has_sel, sel_lo, sel_hi, rows, row_lines, &syn_len, &vis_max_px);
    if (page_mode && row_count > 0 && tab->lang == SYN_LANG_MARKDOWN && do_syn) {
        md_scan_fence_state_before(&tab->doc, rows[0].line_idx, &md_fs);
    }

    if (!note_tab_effective_word_wrap(app, tab)) {
        tab->max_vis_line_px = tab->dragging_hbar
                                   ? i32_max(tab->max_vis_line_px, vis_max_px)
                                   : vis_max_px;
        b32 next_show_hbar = (orig_er_h > sb_w * 2 && (tab->scroll_x > 0 || tab->max_vis_line_px > wrap_w));
        if (next_show_hbar != show_hbar) *ui->f.needs_redraw = 1;
    }

    if (row_count > 0) {
        app->last_vis_start_line = rows[0].line_idx;
        app->last_vis_end_line = rows[row_count - 1].line_idx;
    } else {
        app->last_vis_start_line = tab->top_line;
        app->last_vis_end_line = tab->top_line;
    }

    EditorHitCtx hit_ctx = {
        text_r, base_x, text_pad_x, note_tab_effective_word_wrap(app, tab) ? 0 : tab->scroll_x, fpx, dpi, eff_tab_w, md_wy, fstyle,
    };

    b32 md_consumed = margin_consumed;
    if (md_wy && hot && !md_consumed && !in_right_m && row_count > 0) {
        md_consumed = md_handle_interactions(ui, tab, rows, row_lines, row_count, text_r,
                                             base_x, text_pad_x, fpx, dpi, eff_tab_w);
    }
    NoteLinkSpan link_hl = {0};
    i64 link_hl_line = IDX_NONE;
    if (hot && !md_consumed && !in_right_m) {
        md_consumed = note_links_editor_hover_and_click(ui, tab, rows, row_lines, row_count,
                                                        &hit_ctx, hot, md_wy,
                                                        &link_hl, &link_hl_line);
    }
    b32 fold_toggled = 0;
    if (hot && !md_consumed && !in_right_m && row_count > 0) {
        fold_toggled = note_v3_fold_interact(ui, tab, rows, row_lines, row_count, gutter_r,
                                             text_r, base_x, lh, fpx, dpi, eff_tab_w);
        if (fold_toggled) md_consumed = 1;
    }
    if (hot && !md_consumed && !in_right_m && link_hl_line == IDX_NONE) {
        editor_drag_text_hover_cursor(ui, tab, rows, row_lines, row_count, has_sel, sel_lo, sel_hi, &hit_ctx);
    }

    if (hot && !md_consumed) note_maybe_start_autoscroll(ui, tab, er, page_mode ? (wp_frame.total_h > er.h) : (max_top_line > 0 || max_top_sub > 0));
    /* Handle mouse click / double-click / triple-click / drag selection & right-click menu */
    if (hot && inp->btn_pressed[OS_MBTN_RIGHT]) {
        if (inp->ime_active) os_window_ime_commit();
        app->focus = FOCUS_EDITOR;
        app->caret_blink_epoch = ui->now_sec;
        app->caret_visible = 1;
        tab->selecting_text = 0;
        tab->selecting_dragged = 0;
        tab->drag_text_state = DRAG_TEXT_IDLE;
        tab->drag_img_pending = 0;
        NoteContextKind rctx = CTX_EDITOR;
        if (md_wy && !in_right_m && row_count > 0 &&
            editor_try_rclick_md_image(app, tab, rows, row_lines, row_count, text_r,
                                       text_pad_x, fpx, dpi, inp->mouse_x, inp->mouse_y)) {
            rctx = CTX_IMAGE;
        }
        if (rctx == CTX_EDITOR && !in_right_m && row_count > 0) {
            i64 r_off = editor_hit_doc_offset(rows, row_lines, row_count, inp->mouse_x,
                                              inp->mouse_y, &hit_ctx, 0);
            if (!tab->doc.has_sel) {
                doc_move_cursor(&tab->doc, r_off, 0);
                note_undo_break_coalesce(&tab->doc);
                tab->preferred_x_px = IDX_NONE;
            }
            (void)note_spell_prepare_ctx(app, tab, r_off);
        } else {
            (void)note_spell_prepare_ctx(app, 0, 0);
        }
        note_app_open_context_menu(app, rctx, inp->mouse_x, inp->mouse_y, app->active_tab);
        *ui->f.needs_redraw = 1;
    }

    if (hot && !md_consumed && !in_right_m && inp->btn_pressed[OS_MBTN_LEFT] && row_count > 0) {
        if (inp->ime_active) os_window_ime_commit();
        note_undo_break_coalesce(&tab->doc);
        b32 had_pop = (app->popover != POP_NONE);
        note_app_close_popover(app, 1);
        app->focus = FOCUS_EDITOR;
        app->caret_blink_epoch = ui->now_sec;
        app->caret_visible = 1;
        tab->preferred_x_px = IDX_NONE;
        if (had_pop) *ui->f.needs_redraw = 1;

        i32 hit_r = 0;
        i64 hit_off = editor_hit_doc_offset(rows, row_lines, row_count, inp->mouse_x,
                                            inp->mouse_y, &hit_ctx, &hit_r);
        note_v3_editor_lclick(ui, tab, dpi, has_sel, sel_lo, sel_hi, hit_off, rows[hit_r].line_idx);
    }

    editor_drag_text_update(ui, tab, rows, row_lines, row_count, &hit_ctx);
    editor_drag_img_update(ui, tab, rows, row_count, dpi);
    editor_sel_drag_update(ui, tab, rows, row_lines, row_count, &hit_ctx);
    if (tab->v3_ext && ((const NoteTabV3Ext *)tab->v3_ext)->mc.box_dragging) {
        i64 boff = (row_count > 0) ? editor_hit_doc_offset(rows, row_lines, row_count, inp->mouse_x, inp->mouse_y, &hit_ctx, 0) : 0;
        note_v3_box_sel_drag(app, tab, inp, boff, row_count > 0);
    }

    i64 new_cur_line = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 new_sel_lo = 0;
    i64 new_sel_hi = 0;
    b32 new_has_sel = doc_sel_range(&tab->doc, &new_sel_lo, &new_sel_hi);
    if (fold_toggled || (md_wy && (new_cur_line != cur_line || new_has_sel != has_sel ||
                                   new_sel_lo != sel_lo || new_sel_hi != sel_hi ||
                                   tab->doc.edit_gen != pre_click_gen))) {
        vis_ctx.total_lines = doc_total_lines(&tab->doc);
        if (tab->doc.edit_gen != pre_click_gen) {
            md_scan_fence_state_before(&tab->doc, tab->top_line, &md_fs);
        }
        cur_line = new_cur_line;
        has_sel = new_has_sel;
        sel_lo = new_sel_lo;
        sel_hi = new_sel_hi;
        row_count = page_mode
                        ? nwp_viewport_collect(app, tab, &wp_frame, er, wrap_w, lh, fpx, dpi, eff_tab_w,
                                               note_tab_effective_word_wrap(app, tab), md_wy, do_syn, syn_buf, tmp_lbuf,
                                               (fold_toggled || tab->doc.edit_gen != pre_click_gen) ? 1 : 0,
                                               rows, row_lines, &syn_len, 0)
                        : editor_collect_vis_rows(app, tab, &vis_ctx, &md_fs, cur_line, has_sel, sel_lo, sel_hi, rows, row_lines, &syn_len, 0);
        if (page_mode && row_count > 0 && tab->lang == SYN_LANG_MARKDOWN && do_syn) {
            md_scan_fence_state_before(&tab->doc, rows[0].line_idx, &md_fs);
        }
        app->last_vis_start_line = (row_count > 0) ? rows[0].line_idx : tab->top_line;
        app->last_vis_end_line = (row_count > 0) ? rows[row_count - 1].line_idx : tab->top_line;
    } else {
        cur_line = new_cur_line;
        has_sel = new_has_sel;
        sel_lo = new_sel_lo;
        sel_hi = new_sel_hi;
    }

    /* Tokenize visible window once (splitting across collapsed fold gaps so state never bleeds) */
    SynSpan *spans = 0;
    i32 span_count = 0;
    if (do_syn && syn_buf && syn_len > 0) {
        PROF_BEGIN("note_editor_syn");
        spans = arena_push_raw(&app->frame, SynSpan, NE_SYN_SPAN_CAP);
        if (tab->custom_lang_id > 0) {
            span_count = note_data_lang_tokenize(app, tab->custom_lang_id, str_make(syn_buf, syn_len),
                                                 spans, NE_SYN_SPAN_CAP);
        } else if (tab->lang == SYN_LANG_MARKDOWN) {
            span_count = syn_tokenize_markdown(str_make(syn_buf, syn_len), md_fs.in_fence, md_fs.lang,
                                               md_fs.ch, md_fs.len, spans, NE_SYN_SPAN_CAP);
        } else {
            for (i32 ri = 0; ri < row_count && span_count < NE_SYN_SPAN_CAP; ) {
                if (rows[ri].syn_base_off < 0) {
                    ri++;
                    continue;
                }
                i64 run_ln = rows[ri].line_idx, prev_ln = run_ln;
                i32 run_s = rows[ri].syn_base_off, run_e = run_s + (i32)row_lines[ri].len + 1;
                ri++;
                while (ri < row_count && rows[ri].syn_base_off >= 0 &&
                       (rows[ri].line_idx == prev_ln || rows[ri].line_idx == prev_ln + 1)) {
                    prev_ln = rows[ri].line_idx;
                    run_e = i32_max(run_e, rows[ri].syn_base_off + (i32)row_lines[ri].len + 1);
                    ri++;
                }
                span_count += note_syn_tokenize_run(app, tab, syn_buf, run_s, i32_min(run_e, syn_len),
                                                    run_ln, spans + span_count, NE_SYN_SPAN_CAP - span_count);
            }
        }
        PROF_END();
    }

    Str find_q = app->find_open ? textbox_str(&app->find_box) : STR_EMPTY;
    BaseRegex find_re;
    mem_zero(&find_re, sizeof(find_re));
    b32 find_re_ok = (find_q.len > 0 && app->find_regex)
        ? base_regex_compile(&find_re, find_q, !app->find_case_sensitive, 0, 0) : 0;
    app->has_bracket_match = note_tab_matching_bracket(tab, &app->bracket_a_off, &app->bracket_b_off);

    i32 caret_w = ui_sc(dpi, (f32)NE_CARET_W_MIN, NE_CARET_W_MIN);
    i32 text_dy = (lh - fm.line_height) / 2;
    u32 bg_norm_px = color_pack_xrgb(th->bg);
    u32 bg_cur_px = color_pack_xrgb(th->cur_line_bg);
    u32 bg_gut_px = color_pack_xrgb(th->gutter_bg);

    i32 fp_cur_y = IDX_NONE;
    i32 fp_cur_nseg = 0;
    i32 fp_cur_syn_off = IDX_NONE;
    Str fp_cur_str = STR_EMPTY;

    OvlMarginItem *m_items = tufte_mode
                                 ? arena_push_raw(&app->frame, OvlMarginItem, (usize)app->overlay_count)
                                 : 0;
    i32 m_count = 0;
    OvlHoverTip ovl_tip = { 0 };

    PROF_BEGIN("note_editor_draw_rows");
    for (i32 ri = 0; ri < row_count; ++ri) {
        const VisRowInfo *vr = &rows[ri];
        Str lstr = row_lines[ri];
        b32 is_cur_ln = (vr->line_idx == cur_line);
        if (is_cur_ln) {
            if (fp_cur_nseg == 0) {
                fp_cur_y = vr->y;
                fp_cur_syn_off = vr->syn_base_off;
                fp_cur_str = lstr;
            }
            fp_cur_nseg++;
        }

        if (is_cur_ln && vr->md_kind == MD_ROW_RAW) {
            canvas_push_clip(c, text_r);
            draw_rect_fill(c, rect_make(text_r.x, vr->y, text_r.w, lh), th->cur_line_bg);
            canvas_pop_clip(c);
        }

        /* Gutter line number */
        if (gutter_w > 0 && vr->subrow == 0 &&
            vr->md_kind != MD_ROW_TABLE_SEP && vr->md_kind != MD_ROW_DIRECTIVE) {
            Str num_s = str_fmt(&app->frame, "%lld", vr->line_idx + 1);
            i32 nw = os_text_width(fstyle, fpx, num_s);
            i32 nx = gutter_r.x + gutter_r.w - gutter_pad_x - note_v3_fold_gutter_extra(app, tab) - nw;
            i32 ch = i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot);
            i32 gut_y = vr->y + vr->md_pad_top + (ch - fm.line_height) / 2;
            canvas_push_clip(c, gutter_r);
            if (note_bookmarks_has(tab, vr->line_idx)) {
                note_gutter_draw_bookmark(c, th, gutter_r, vr->y + vr->md_pad_top, ch, dpi);
            }
            note_v3_draw_fold_gutter(c, th, inp, hot, tab, vr->line_idx, gutter_r, vr->y + vr->md_pad_top, ch, dpi);
            i32 pen_g = nx * (1 << OS_FONT_ADV_SHIFT);
            u32 prev_g = 0u;
            (void)draw_text_pen_26_6(c, fstyle, fpx, &pen_g, &prev_g, gut_y,
                                     num_s, is_cur_ln ? th->gutter_cur_fg : th->gutter_fg,
                                     DECO_NONE, 1, bg_gut_px);
            canvas_pop_clip(c);
        }

        canvas_push_clip(c, text_r);
        if (md_wy && vr->md_kind != MD_ROW_RAW) {
            i32 content_y = vr->y + vr->md_pad_top;
            i32 content_h = i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot);
            i32 md_end_x = md_draw_row(ui, tab, vr, lstr, text_r, base_x, text_pad_x, lh, fpx,
                                       dpi, eff_tab_w, hot, spans, span_count, find_q,
                                       sel_lo, sel_hi, has_sel, bg_norm_px);
            if (is_cur_ln) {
                md_wy_draw_caret(app, tab, c, th, inp, vr, lstr, text_r, base_x, text_pad_x,
                                 lh, fpx, dpi, eff_tab_w, caret_w);
            }
            if (vr->is_last_subrow) {
                note_v3_draw_fold_pill_at(c, th, inp, hot, tab, vr->line_idx, md_end_x, content_y, content_h, fpx, dpi);
            }
            if (tufte_mode) {
                ovl_collect_margin_items(app, vr->line_idx, content_y, content_h,
                                         m_items, &m_count, app->overlay_count);
            } else {
                editor_draw_row_overlays(ui, vr->line_idx, content_y, content_h,
                                         vr->is_last_subrow, text_r, md_end_x, fpx, dpi, hot, &ovl_tip);
            }
        } else {
            b32 row_hl = 0;

            /* Agent overlay highlights */
            if (editor_draw_row_overlay_bg(app, tab, c, th, lstr, vr->line_idx, vr->seg_start, vr->seg_end,
                                           vr->y, lh, text_r, base_x, fpx, dpi, eff_tab_w)) {
                row_hl = 1;
            }

            /* Find match highlights */
            if (find_q.len > 0) {
                b32 hl_hit = app->find_regex
                    ? (find_re_ok && editor_highlight_find_regex_on_row(
                          c, th, lstr, vr->seg_start, vr->seg_end, vr->line_doc_start, &find_re,
                          app->find_whole_word, sel_lo, sel_hi, has_sel, base_x, vr->y, lh, fpx, eff_tab_w, fstyle))
                    : editor_highlight_find_on_row_ex(
                          c, th, lstr, vr->seg_start, vr->seg_end, vr->line_doc_start, find_q,
                          app->find_case_sensitive, app->find_whole_word, sel_lo, sel_hi, has_sel,
                          base_x, vr->y, lh, fpx, eff_tab_w, fstyle);
                if (hl_hit) row_hl = 1;
            }

            /* Primary & multi-cursor selection highlights */
            if (note_v3_draw_sel_row(c, th, tab, lstr, vr->line_doc_start, vr->seg_start, vr->seg_end,
                                     vr->is_last_subrow, has_sel, sel_lo, sel_hi,
                                     base_x, vr->y, lh, fpx, eff_tab_w)) row_hl = 1;

            /* Bracket match highlight */
            if (note_draw_bracket_match_row(app, tab, c, th, lstr, vr->line_doc_start, vr->seg_start, vr->seg_end, base_x, vr->y, lh, fpx, eff_tab_w)) row_hl = 1;

            /* Text + syntax + whitespace */
            editor_draw_text_row_style(c, th, lstr, vr->seg_start, vr->seg_end, base_x,
                                       vr->y + text_dy, vr->y, lh, fpx, dpi, eff_tab_w,
                                       note_tab_effective_show_ws(app, tab),
                                       vr->syn_base_off >= 0 ? spans : 0,
                                       vr->syn_base_off >= 0 ? span_count : 0,
                                       vr->syn_base_off >= 0 ? vr->syn_base_off : 0,
                                       vr->is_last_subrow, tab->doc.eol,
                                       !row_hl, is_cur_ln ? bg_cur_px : bg_norm_px, fstyle);
            if (link_hl_line == vr->line_idx) {
                note_links_draw_row_underline(c, th, tab, vr, lstr, &link_hl, link_hl_line,
                                              base_x, vr->y, lh, fpx, eff_tab_w);
            }

            /* Agent inlay hint pills / Tufte margin capture */
            if (tufte_mode) {
                ovl_collect_margin_items(app, vr->line_idx, vr->y, lh,
                                         m_items, &m_count, app->overlay_count);
            } else if (app->overlay_count > 0 && vr->is_last_subrow) {
                i32 raw_end_x = base_x + note_measure_span_px(lstr, vr->seg_start, vr->seg_end, 0,
                                                              fstyle, fpx, eff_tab_w);
                editor_draw_row_overlays(ui, vr->line_idx, vr->y, lh,
                                         vr->is_last_subrow, text_r, raw_end_x, fpx, dpi, hot, &ovl_tip);
            }

            /* Caret, inline IME preedit, spell waves, fold pill & secondary carets */
            if (is_cur_ln) {
                note_ime_draw_editor_caret(app, tab, c, th, inp, lstr, vr->line_doc_start,
                                           vr->seg_start, vr->seg_end, vr->is_last_subrow,
                                           base_x, vr->y, lh, fpx, eff_tab_w, text_r, caret_w);
            }
            note_v3_draw_row_decor(app, tab, c, th, inp, hot, vr->line_idx, lstr, vr->line_doc_start,
                                   vr->seg_start, vr->seg_end, vr->is_last_subrow, base_x, vr->y,
                                   text_dy, fm.ascent, lh, fpx, dpi, eff_tab_w, caret_w);
        }
        editor_draw_drop_caret(c, th, tab, vr, lstr, base_x, fpx, eff_tab_w, caret_w);
        canvas_pop_clip(c);
    }
    if (find_re_ok) base_regex_free(&find_re);
    PROF_END();

    if (overlay_h_is_valid(ovl_tip.rclick_ov)) {
        note_app_open_overlay_menu(app, overlay_h_to_idx0(ovl_tip.rclick_ov), inp->mouse_x, inp->mouse_y);
        *ui->f.needs_redraw = 1;
    }
    if (tufte_mode && m_count > 0) ovl_draw_tufte_margin(ui, right_m, m_items, m_count, fpx, dpi, hot, &ovl_tip);
    if (ovl_tip.active) ovl_draw_hover_card(ui, er, &ovl_tip, fpx, dpi);
    note_fast_paint_capture(app, tab, inp, c, text_r, base_x, wrap_w, lh, fpx, text_dy,
                            eff_tab_w, cur_line, has_sel, fp_cur_y, fp_cur_nseg,
                            fp_cur_syn_off, fp_cur_str, spans, span_count);
    if (app->fast_paint.valid) {
        const NoteTabV3Ext *v3e = note_tab_v3_get(tab);
        app->fast_paint.code_line_numbers = note_tab_wants_line_numbers(app, tab);
        app->fast_paint.show_minimap = app->show_minimap;
        app->fast_paint.show_dir_browser = app->show_dir_browser;
        if (app->show_minimap || tab->view_id != VIEW_RAW || margin_rail_hot ||
            (v3e && (v3e->mc.count > 0 || v3e->fold.any_collapsed))) app->fast_paint.valid = 0;
    }
    note_editor_margin_draw_hud(ui, er, dpi);
    note_draw_autoscroll_anchor(ui, er);
    note_editor_canvas_end(c);
    if (mm_w > 0) note_minimap_draw(ui, tab, mm_r);
    if (page_mode && wp_frame.ext) {
        nwp_step_vbar(ui, tab, wp_frame.ext, vbar_r, er.h, wp_frame.total_h, show_hbar ? sb_w : 0, 1);
    } else {
        vb_ctx.total_lines = doc_total_lines(&tab->doc);
        vb_ctx.cur_line = cur_line;
        editor_get_max_scroll(app, tab, vb_ctx.total_lines, cur_line, i32_max(lh, er.h - text_pad_y), vis_rows, lh, fpx, dpi, wrap_w, eff_tab_w, md_wy, &vb_ctx.max_top_line, &vb_ctx.max_top_sub);
        editor_vbar_step(ui, tab, &vb_ctx, 1);
    }
    if (show_hbar) {
        i32 draw_hcw = (tab->max_vis_line_px > 0) ? (tab->max_vis_line_px + text_pad_x) : 0;
        editor_hbar_step(ui, tab, hbar_r, draw_hcw, wrap_w, text_pad_x, 1);
    }
    tab->doc.min_dirty_off = I64_MAX;
    PROF_END();
}
