#pragma once

/*
 * app/note_minimap.h — Optional Right-Side File Minimap (Pure C11).
 *
 * Strictly O(visible_minimap_rows) rendering using a sliding line window so
 * 500 MB+ files stay instant and constant-RAM. Supports syntax-tinted micro-bars,
 * bookmark/find/overlay markers, translucent viewport slider, and click+drag scrubbing.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_ui.h"

enum {
    NMM_MIN_VIEW_MIN      = 480,
    NMM_WIDTH_MIN         = 64,
    NMM_MAX_WIDTH_DIV     = 4,
    NMM_LINE_H            = 2,
    NMM_LINE_GAP          = 1,
    NMM_PITCH             = NMM_LINE_H + NMM_LINE_GAP,
    NMM_PAD_X             = 4,
    NMM_PAD_Y             = 3,
    NMM_BAR_MIN_W         = 4,
    NMM_MARKER_W          = 4,
    NMM_MARKER_GAP        = 2,
    NMM_SLIDER_MIN_H      = 16,
    NMM_LINE_SCAN_CAP     = 512,
    NMM_SPAN_CAP          = 64,
    NMM_MAX_COLS          = 100,
    NMM_BAR_ALPHA         = 148,
    NMM_PLAIN_ALPHA       = 112,
    NMM_CUR_LINE_A        = 88,
    NMM_SLIDER_A          = 34,
    NMM_SLIDER_HOT_A      = 58,
    NMM_SLIDER_EDGE_A     = 96,
    NMM_SLIDER_EDGE_HOT_A = 156,
    NMM_FIND_MARKER_A     = 225,
    NMM_BMK_MARKER_A      = 230,
    NMM_WHEEL_LINES       = 12,
    NMM_WARN_R            = 229,
    NMM_WARN_G            = 169,
    NMM_WARN_B            = 59,
    NMM_MIN_RUN_GAP_COLS  = 2,
};

static const f32 NMM_MIN_VIEW_DP = 480.0f;
static const f32 NMM_WIDTH_DP    = 84.0f;
static const u64 NMM_FNV_BASIS   = 14695981039346656037ull;
static const u64 NMM_FNV_PRIME   = 1099511628211ull;

static b32 g_minimap_drag   = 0;
static i32 g_minimap_grab_y = 0;

/* ---- Fold-Aware Visible-Row Mapping Helpers ---- */

static inline const NoteFoldState *nmm_active_fold(const NoteTab *tab) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || !ext->fold.any_collapsed || !ext->fold.regions || ext->fold.count <= 0) return 0;
    return &ext->fold;
}

static u64 nmm_fold_hash(const NoteTab *tab) {
    const NoteFoldState *fold = nmm_active_fold(tab);
    if (!fold) return 0u;
    u64 h = NMM_FNV_BASIS;
    i32 col_cnt = 0;
    for (i32 i = 0; i < fold->count; ++i) {
        const NoteFoldRegion *rg = &fold->regions[i];
        if (!rg->collapsed) continue;
        col_cnt++;
        h = (h ^ (u64)rg->start_line) * NMM_FNV_PRIME;
        h = (h ^ (u64)rg->end_line) * NMM_FNV_PRIME;
    }
    h = (h ^ (u64)col_cnt) * NMM_FNV_PRIME;
    return (h == 0u) ? 1u : h;
}

static i64 nmm_hidden_before(const NoteFoldState *fold, i64 total_lines, i64 target_line) {
    if (!fold || target_line <= 0 || total_lines <= 1) return 0;
    i64 hidden = 0;
    i64 cur_lo = 0;
    i64 cur_hi = IDX_NONE;
    for (i32 i = 0; i < fold->count; ++i) {
        const NoteFoldRegion *rg = &fold->regions[i];
        if (!rg->collapsed) continue;
        i64 lo = rg->start_line + 1;
        i64 hi = i64_min(rg->end_line, total_lines - 1);
        if (lo >= target_line) break;
        if (hi >= target_line) hi = target_line - 1;
        if (hi < lo) continue;
        if (cur_hi < cur_lo) {
            cur_lo = lo;
            cur_hi = hi;
        } else if (lo <= cur_hi + 1) {
            if (hi > cur_hi) cur_hi = hi;
        } else {
            hidden += (cur_hi - cur_lo + 1);
            cur_lo = lo;
            cur_hi = hi;
        }
    }
    if (cur_hi >= cur_lo) hidden += (cur_hi - cur_lo + 1);
    return hidden;
}

static i64 nmm_total_vis_lines(const NoteTab *tab, i64 total_lines) {
    const NoteFoldState *fold = nmm_active_fold(tab);
    if (!fold) return i64_max(1, total_lines);
    return i64_max(1, total_lines - nmm_hidden_before(fold, total_lines, total_lines));
}

static i64 nmm_doc_to_vis_row(const NoteTab *tab, i64 total_lines, i64 doc_line) {
    if (total_lines <= 1) return 0;
    i64 ln = i64_clamp(0, doc_line, total_lines - 1);
    const NoteFoldState *fold = nmm_active_fold(tab);
    if (!fold) return ln;
    return i64_max(0, ln - nmm_hidden_before(fold, total_lines, ln));
}

static i64 nmm_vis_row_to_doc(const NoteTab *tab, i64 total_lines, i64 vis_row) {
    if (total_lines <= 1) return 0;
    i64 max_ln = total_lines - 1;
    const NoteFoldState *fold = nmm_active_fold(tab);
    if (!fold) return i64_clamp(0, vis_row, max_ln);
    i64 doc_ln = i64_max(0, vis_row);
    i64 cur_lo = 0;
    i64 cur_hi = IDX_NONE;
    for (i32 i = 0; i < fold->count; ++i) {
        const NoteFoldRegion *rg = &fold->regions[i];
        if (!rg->collapsed) continue;
        i64 lo = rg->start_line + 1;
        i64 hi = i64_min(rg->end_line, max_ln);
        if (hi < lo) continue;
        if (cur_hi < cur_lo) {
            cur_lo = lo;
            cur_hi = hi;
        } else if (lo <= cur_hi + 1) {
            if (hi > cur_hi) cur_hi = hi;
        } else {
            if (cur_lo <= doc_ln) doc_ln += (cur_hi - cur_lo + 1);
            else {
                cur_hi = IDX_NONE;
                break;
            }
            cur_lo = lo;
            cur_hi = hi;
        }
    }
    if (cur_hi >= cur_lo && cur_lo <= doc_ln) doc_ln += (cur_hi - cur_lo + 1);
    return i64_clamp(0, doc_ln, max_ln);
}

static i64 nmm_next_vis_after(const NoteTab *tab, i64 total_lines, i64 prev_li) {
    i64 next = prev_li + 1;
    if (next >= total_lines) return total_lines;
    if (!nmm_active_fold(tab)) return next;
    i64 vis = note_fold_next_visible_line(tab, next, 1);
    return (vis <= prev_li) ? total_lines : vis;
}

typedef struct {
    i32 inner_y;
    i32 inner_h;
    i32 max_slots;
    i64 total_lines;
    i64 total_vis;
    i64 vis_span;
    i64 top_vis;
    i64 max_top_vis;
    b32 fits_all;
    i32 track_h;
    i32 slider_h;
    i32 travel;
    i32 slider_y;
    i64 win_start_vis;
    i32 draw_rows;
} NoteMinimapMetrics;

static void nmm_calc_metrics(const NoteApp *app, const NoteTab *tab, Rect r, NoteMinimapMetrics *m) {
    mem_zero(m, sizeof(*m));
    m->inner_y = r.y + NMM_PAD_Y;
    m->inner_h = i32_max(1, r.h - NMM_PAD_Y * 2);
    m->max_slots = i32_max(1, m->inner_h / NMM_PITCH);
    m->total_lines = i64_max(1, doc_total_lines(&tab->doc));
    m->total_vis = nmm_total_vis_lines(tab, m->total_lines);
    i64 vis_start = i64_clamp(0, app->last_vis_start_line, m->total_lines - 1);
    i64 vis_end = i64_clamp(vis_start, app->last_vis_end_line, m->total_lines - 1);
    i64 vis_start_r = nmm_doc_to_vis_row(tab, m->total_lines, vis_start);
    i64 vis_end_r = nmm_doc_to_vis_row(tab, m->total_lines, vis_end);
    m->vis_span = i64_clamp(1, vis_end_r - vis_start_r + 1, m->total_vis);
    m->max_top_vis = i64_max(0, m->total_vis - m->vis_span);
    m->top_vis = i64_clamp(0, nmm_doc_to_vis_row(tab, m->total_lines, tab->top_line), m->max_top_vis);
    m->fits_all = (m->total_vis <= (i64)m->max_slots) ? 1 : 0;
    m->track_h = m->fits_all ? i32_min(m->inner_h, (i32)m->total_vis * NMM_PITCH) : m->inner_h;
    i32 min_sh = i32_min(m->track_h, NMM_SLIDER_MIN_H);
    i32 raw_sh = (i32)i64_min((i64)m->track_h, m->vis_span * (i64)NMM_PITCH);
    m->slider_h = i32_clamp(min_sh, raw_sh, i32_max(1, m->track_h));
    m->travel = i32_max(1, m->track_h - m->slider_h);
    f64 frac = (m->max_top_vis > 0) ? f64_clamp(0.0, (f64)m->top_vis / (f64)m->max_top_vis, 1.0) : 0.0;
    i64 max_win = i64_max(0, m->total_vis - (i64)m->max_slots);
    m->win_start_vis = m->fits_all ? 0 : i64_clamp(0, (i64)(frac * (f64)max_win + 0.5), max_win);
    m->draw_rows = (i32)i64_min((i64)m->max_slots, i64_max(0, m->total_vis - m->win_start_vis));
    i32 sy = m->fits_all
                 ? (m->inner_y + (i32)((m->top_vis - m->win_start_vis) * (i64)NMM_PITCH))
                 : (m->inner_y + (i32)(frac * (f64)m->travel + 0.5));
    m->slider_y = i32_clamp(m->inner_y, sy, m->inner_y + i32_max(0, m->track_h - m->slider_h));
}

static i64 nmm_rel_y_to_doc_top(const NoteTab *tab, const NoteMinimapMetrics *m, i32 rel_y) {
    if (m->max_top_vis <= 0) return 0;
    i64 want_vis = 0;
    if (m->fits_all) {
        want_vis = i64_clamp(0, (i64)((f64)rel_y / (f64)NMM_PITCH + 0.5), m->max_top_vis);
    } else {
        f64 dfrac = f64_clamp(0.0, (f64)rel_y / (f64)m->travel, 1.0);
        want_vis = i64_clamp(0, (i64)(dfrac * (f64)m->max_top_vis + 0.5), m->max_top_vis);
    }
    return nmm_vis_row_to_doc(tab, m->total_lines, want_vis);
}

void note_minimap_query_metrics_pub(const NoteApp *app, const NoteTab *tab, Rect r,
                                    i64 *out_total_vis, i64 *out_vis_span,
                                    i32 *out_slider_h, i32 *out_slider_y, i32 *out_track_h) {
    if (!app || !tab) return;
    NoteMinimapMetrics m;
    nmm_calc_metrics(app, tab, r, &m);
    if (out_total_vis) *out_total_vis = m.total_vis;
    if (out_vis_span) *out_vis_span = m.vis_span;
    if (out_slider_h) *out_slider_h = m.slider_h;
    if (out_slider_y) *out_slider_y = m.slider_y;
    if (out_track_h) *out_track_h = m.track_h;
}

i64 note_minimap_click_doc_line_pub(const NoteApp *app, const NoteTab *tab, Rect r, i32 mouse_y) {
    if (!app || !tab) return 0;
    NoteMinimapMetrics m;
    nmm_calc_metrics(app, tab, r, &m);
    i32 rel_y = i32_clamp(0, (mouse_y - m.inner_y) - (m.slider_h / 2), i32_max(0, m.track_h - m.slider_h));
    return nmm_rel_y_to_doc_top(tab, &m, rel_y);
}

static inline Color nmm_with_alpha(Color col, u8 alpha) {
    return rgba(col.r, col.g, col.b, alpha);
}

static inline Color nmm_overlay_color(const ThemePalette *th, NoteOverlayKind kind) {
    if (kind == OVL_WARN) return rgba(NMM_WARN_R, NMM_WARN_G, NMM_WARN_B, RGBA_MAX);
    if (kind == OVL_ERR) return th->danger_fg;
    if (kind == OVL_HINT) return th->success_fg;
    return th->accent_bg;
}

static inline SynTokKind nmm_span_kind_at(const SynSpan *spans, i32 span_count, i32 byte_off, i32 *io_si) {
    if (!spans || span_count <= 0) return SYN_PLAIN;
    i32 si = io_si ? *io_si : 0;
    while (si < span_count && spans[si].end <= byte_off) si++;
    if (io_si) *io_si = si;
    if (si < span_count && byte_off >= spans[si].start && byte_off < spans[si].end) {
        return spans[si].kind;
    }
    return SYN_PLAIN;
}

static inline void nmm_flush_run(SwCanvas *c, const ThemePalette *th,
                                 i32 x0, i32 x1, i32 py, SynTokKind kind) {
    if (x0 < 0 || x1 <= x0) return;
    b32 is_plain = (kind == SYN_PLAIN || kind >= SYN_KIND_COUNT) ? 1 : 0;
    Color base = is_plain ? th->muted_text : th->syn[kind];
    u8 alpha = is_plain ? (u8)NMM_PLAIN_ALPHA : (u8)NMM_BAR_ALPHA;
    draw_rect_fill(c, rect_make(x0, py, i32_max(1, x1 - x0), NMM_LINE_H),
                   nmm_with_alpha(base, alpha));
}

static void nmm_draw_line_bars(SwCanvas *c, const ThemePalette *th, Str line,
                               const SynSpan *spans, i32 span_count,
                               i32 tab_w, i32 bar_x, i32 py, i32 bar_w) {
    if (line.len <= 0 || bar_w <= 1) return;
    i32 col = 0;
    i32 si = 0;
    i32 run_x0 = IDX_NONE;
    i32 run_x1 = IDX_NONE;
    SynTokKind run_kind = SYN_PLAIN;
    i32 ws_gap = 0;

    for (isize bi = 0; bi < line.len && col < NMM_MAX_COLS; ++bi) {
        u8 ch = line.data[bi];
        if (ch == '\t') {
            i32 step = tab_w - (col % tab_w);
            col += step;
            ws_gap += step;
            continue;
        }
        if (ch == ' ' || ch == '\r' || ch == '\n') {
            col++;
            ws_gap++;
            continue;
        }
        if ((ch & UTF8_CONT_MASK) == UTF8_CONT_TAG) continue;

        SynTokKind kind = nmm_span_kind_at(spans, span_count, (i32)bi, &si);
        i32 px0 = bar_x + (col * bar_w) / NMM_MAX_COLS;
        i32 px1 = bar_x + ((col + 1) * bar_w) / NMM_MAX_COLS;
        if (px1 <= px0) px1 = px0 + 1;
        if (px1 > bar_x + bar_w) px1 = bar_x + bar_w;

        if (run_x0 >= 0 && (ws_gap >= NMM_MIN_RUN_GAP_COLS || kind != run_kind || px0 > run_x1 + 1)) {
            nmm_flush_run(c, th, run_x0, run_x1, py, run_kind);
            run_x0 = IDX_NONE;
            run_x1 = IDX_NONE;
        }

        if (run_x0 < 0) {
            run_x0 = px0;
            run_x1 = px1;
            run_kind = kind;
        } else if (px1 > run_x1) {
            run_x1 = px1;
        }
        ws_gap = 0;
        col++;
    }

    nmm_flush_run(c, th, run_x0, run_x1, py, run_kind);
}

static inline void nmm_jump_top_line(NoteUi *ui, NoteTab *tab, i64 want_top) {
    if (want_top == tab->top_line && tab->top_subrow == 0 && tab->scroll_px_off == 0.0f) return;
    tab->top_line = want_top;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    tab->max_scroll_valid = 0;
    ui->app->fast_paint.valid = 0;
    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
}

static i32 note_minimap_width(const NoteUi *ui, Rect editor_r) {
    if (!ui || !ui->app || !ui->app->show_minimap) return 0;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;
    i32 min_w = ui_sc(z, NMM_MIN_VIEW_DP, NMM_MIN_VIEW_MIN);
    if (editor_r.w < min_w) return 0;
    i32 w = ui_sc(z, NMM_WIDTH_DP, NMM_WIDTH_MIN);
    return i32_min(w, editor_r.w / NMM_MAX_WIDTH_DIV);
}

static void note_minimap_draw(NoteUi *ui, NoteTab *tab, Rect r) {
    if (!ui || !ui->app || !ui->f.c || !tab || r.w <= 0 || r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;

    UI_VERIFY_SCOPE_BEGIN(c, NOTE_WT_MINIMAP, UI_WK_INTERACTIVE, STR("minimap"),
                          r, UI_WF_ENABLED, "app/note_widget_reg.h", __FILE__, __LINE__);

    draw_rect_fill(c, r, th->bar_bg);
    draw_rect_fill(c, rect_get_left(r, 1), th->bar_border);

    NoteMinimapMetrics m;
    nmm_calc_metrics(app, tab, r, &m);

    b32 hot = ui->f.allow_input && ui_region_contains(r, inp->mouse_x, inp->mouse_y);
    if (!ui->f.allow_input || !inp->btn_down[OS_MBTN_LEFT]) {
        g_minimap_drag = 0;
    }
    if (hot) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            g_minimap_drag = 1;
            b32 on_slider = (inp->mouse_y >= m.slider_y && inp->mouse_y < m.slider_y + m.slider_h) ? 1 : 0;
            g_minimap_grab_y = on_slider ? (inp->mouse_y - m.slider_y) : (m.slider_h / 2);
        }
        if (ui_wheel_has_y(inp) && m.max_top_vis > 0) {
            i64 step = ui_wheel_step_rows(inp->scroll_y, (f32)NMM_WHEEL_LINES, note_effective_scroll_speed(app));
            i64 want_vis = i64_clamp(0, m.top_vis + step, m.max_top_vis);
            nmm_jump_top_line(ui, tab, nmm_vis_row_to_doc(tab, m.total_lines, want_vis));
        }
    }
    if (g_minimap_drag && inp->btn_down[OS_MBTN_LEFT]) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (m.max_top_vis > 0) {
            i32 rel_y = i32_clamp(0, (inp->mouse_y - m.inner_y) - g_minimap_grab_y, i32_max(0, m.track_h - m.slider_h));
            nmm_jump_top_line(ui, tab, nmm_rel_y_to_doc_top(tab, &m, rel_y));
        }
    }

    /* Recompute window and slider position after any drag scrub */
    nmm_calc_metrics(app, tab, r, &m);
    i32 inner_y = m.inner_y;
    i64 win_start = m.win_start_vis;
    i32 draw_rows = m.draw_rows;
    i32 slider_h = m.slider_h;
    i32 slider_y = m.slider_y;

    i32 bar_x = r.x + 1 + NMM_PAD_X;
    i32 marker_x = r.x + r.w - NMM_MARKER_W - 1;
    i32 bar_w = i32_max(NMM_BAR_MIN_W, marker_x - NMM_MARKER_GAP - bar_x);
    i32 eff_tw = i32_max(1, note_tab_effective_tab_width(app, tab));
    b32 do_syn = (app->syntax_highlight && !tab->doc.is_binary &&
                  (tab->lang != SYN_LANG_PLAIN || tab->custom_lang_id > 0)) ? 1 : 0;
    Str find_q = app->find_open ? textbox_str(&app->find_box) : STR_EMPTY;
    i64 cur_line = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 cur_vis = nmm_doc_to_vis_row(tab, m.total_lines, cur_line);
    u64 fold_hash = nmm_fold_hash(tab);

    PROF_BEGIN("note_minimap");
    canvas_push_clip(c, r);

    /* Cache static code-bar rasterization in a small offscreen canvas so scroll-idle/hover/caret frames blit in O(1) */
    static struct {
        u32    *pixels;
        i32     w, h, cap;
        u64     tab_uid, edit_gen, find_hash, fold_hash;
        i64     win_start;
        i32     draw_rows, eff_tw, custom_id;
        ThemeId theme_id;
        SynLang lang;
        b32     do_syn, find_cs;
    } s_mm;

    u64 fhash = (find_q.len > 0) ? hash64_str(find_q) : 0u;
    b32 mm_hit = (s_mm.pixels && s_mm.w == r.w && s_mm.h == r.h && s_mm.tab_uid == tab->tab_uid &&
                  s_mm.edit_gen == tab->doc.edit_gen && s_mm.win_start == win_start &&
                  s_mm.draw_rows == draw_rows && s_mm.theme_id == app->theme_id &&
                  s_mm.do_syn == do_syn && s_mm.lang == tab->lang && s_mm.custom_id == tab->custom_lang_id &&
                  s_mm.eff_tw == eff_tw && s_mm.find_hash == fhash && s_mm.find_cs == app->find_case_sensitive &&
                  s_mm.fold_hash == fold_hash) ? 1 : 0;

    i32 need_px = r.w * r.h;
    if (!mm_hit && need_px > 0) {
        if (need_px > s_mm.cap) {
            u32 *np = (u32 *)os_mem_alloc((usize)need_px * sizeof(u32));
            if (np) {
                os_mem_free(s_mm.pixels);
                s_mm.pixels = np;
                s_mm.cap = need_px;
            }
        }
        if (s_mm.pixels && need_px <= s_mm.cap) {
            SwCanvas mc = {0};
            canvas_init(&mc, s_mm.pixels, r.w, r.h);
            draw_rect_fill(&mc, rect_make(0, 0, r.w, r.h), th->gutter_bg);
            draw_rect_fill(&mc, rect_make(0, 0, 1, r.h), th->bar_border);
            ArenaTemp sc = scratch_begin(0, 0);
            u8 *lbuf = arena_push_raw(sc.arena, u8, NMM_LINE_SCAN_CAP);
            SynSpan *spans = do_syn ? arena_push_raw(sc.arena, SynSpan, NMM_SPAN_CAP) : 0;
            i64 li = nmm_vis_row_to_doc(tab, m.total_lines, win_start);
            for (i32 i = 0; i < draw_rows && li < m.total_lines; ++i) {
                i32 py = (inner_y - r.y) + i * NMM_PITCH;
                if (py >= r.h) break;
                i64 lread = doc_read_line(&tab->doc, li, lbuf, NMM_LINE_SCAN_CAP, 0, 0);
                Str lstr = str_make(lbuf, (isize)lread);
                if (lstr.len > 0) {
                    i32 span_count = 0;
                    if (do_syn && spans) {
                        span_count = (tab->custom_lang_id > 0)
                                         ? note_data_lang_tokenize(app, tab->custom_lang_id, lstr, spans, NMM_SPAN_CAP)
                                         : syn_tokenize(lstr, tab->lang, spans, NMM_SPAN_CAP);
                    }
                    nmm_draw_line_bars(&mc, th, lstr, spans, span_count, eff_tw, bar_x - r.x, py, bar_w);
                    if (find_q.len > 0) {
                        b32 matched = app->find_case_sensitive
                                          ? (str_find(lstr, find_q) >= 0)
                                          : str_contains_nocase(lstr, find_q);
                        if (matched) {
                            draw_rect_fill(&mc, rect_make(marker_x - r.x, py, NMM_MARKER_W, NMM_LINE_H),
                                           nmm_with_alpha(th->find_cur_bg, NMM_FIND_MARKER_A));
                        }
                    }
                }
                li = nmm_next_vis_after(tab, m.total_lines, li);
            }
            scratch_end(sc);
            s_mm.w = r.w;
            s_mm.h = r.h;
            s_mm.tab_uid = tab->tab_uid;
            s_mm.edit_gen = tab->doc.edit_gen;
            s_mm.win_start = win_start;
            s_mm.draw_rows = draw_rows;
            s_mm.theme_id = app->theme_id;
            s_mm.do_syn = do_syn;
            s_mm.lang = tab->lang;
            s_mm.custom_id = tab->custom_lang_id;
            s_mm.eff_tw = eff_tw;
            s_mm.find_hash = fhash;
            s_mm.find_cs = app->find_case_sensitive;
            s_mm.fold_hash = fold_hash;
            mm_hit = 1;
        }
    }

    if (mm_hit && s_mm.pixels) {
        Rect cr = rect_intersect(r, c->clip);
        if (cr.w > 0 && cr.h > 0) {
            canvas_note_dirty_y(c, cr.y);
            canvas_note_dirty_y(c, cr.y + cr.h - 1);
            UI_VERIFY_STAMP_R(c, cr);
            for (i32 y = cr.y; y < cr.y + cr.h; ++y) {
                i32 sx = cr.x - r.x;
                i32 sy = y - r.y;
                mem_copy(c->pixels + (usize)y * (usize)c->w + (usize)cr.x,
                         s_mm.pixels + (usize)sy * (usize)s_mm.w + (usize)sx,
                         (usize)cr.w * sizeof(u32));
            }
        }
    }
    if (tab->bookmarks) {
        i64 bli = nmm_vis_row_to_doc(tab, m.total_lines, win_start);
        for (i32 i = 0; i < draw_rows && bli < m.total_lines; ++i) {
            i32 py = inner_y + i * NMM_PITCH;
            if (py >= r.y + r.h) break;
            if (note_bookmarks_has(tab, bli)) {
                draw_rect_fill(c, rect_make(r.x + 2, py, NMM_MARKER_W - 1, NMM_LINE_H),
                               nmm_with_alpha(th->accent_bg, NMM_BMK_MARKER_A));
            }
            bli = nmm_next_vis_after(tab, m.total_lines, bli);
        }
    }

    if (cur_vis >= win_start && cur_vis < win_start + (i64)draw_rows) {
        i32 py = inner_y + (i32)(cur_vis - win_start) * NMM_PITCH;
        if (py < r.y + r.h) {
            draw_rect_fill(c, rect_make(r.x + 1, py, i32_max(1, r.w - 1), NMM_LINE_H),
                           nmm_with_alpha(th->caret, NMM_CUR_LINE_A));
        }
    }

    /* Accent markers for active-tab overlays visible in this minimap window */
    if (app->overlay_count > 0 && app->overlays) {
        i64 win_end = win_start + (i64)draw_rows;
        for (i32 oi = 0; oi < app->overlay_count; ++oi) {
            const NoteOverlay *ov = &app->overlays[oi];
            if (tab_h_to_idx0(ov->tab) != app->active_tab) continue;
            i64 ov_doc = note_fold_line_is_hidden(tab, ov->line)
                             ? note_fold_next_visible_line(tab, ov->line, -1)
                             : ov->line;
            i64 ov_vis = nmm_doc_to_vis_row(tab, m.total_lines, ov_doc);
            if (ov_vis < win_start || ov_vis >= win_end) continue;
            i32 py = inner_y + (i32)(ov_vis - win_start) * NMM_PITCH;
            draw_rect_fill(c, rect_make(marker_x, py, NMM_MARKER_W, NMM_LINE_H),
                           nmm_overlay_color(th, ov->kind));
        }
    }

    /* Translucent viewport highlight slider */
    b32 slider_hot = (hot || g_minimap_drag) ? 1 : 0;
    Rect sl_r = rect_make(r.x + 1, slider_y, i32_max(1, r.w - 1), slider_h);
    draw_rect_fill(c, sl_r, nmm_with_alpha(th->accent_bg, slider_hot ? NMM_SLIDER_HOT_A : NMM_SLIDER_A));
    Color edge_c = nmm_with_alpha(th->accent_bg, slider_hot ? NMM_SLIDER_EDGE_HOT_A : NMM_SLIDER_EDGE_A);
    draw_rect_fill(c, rect_get_top(sl_r, 1), edge_c);
    draw_rect_fill(c, rect_get_bottom(sl_r, 1), edge_c);

    canvas_pop_clip(c);
    UI_VERIFY_SCOPE_END(c);
    PROF_END();
}
