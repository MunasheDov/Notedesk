#pragma once

/*
 * app/note_word_pages.h — Google-Docs-Style Paginated Page Layout Engine for Document Mode (Pure C11).
 *
 * Included by app/note_editor_view.h right after app/note_md_wysiwyg.h.
 * Renders real US Letter (8.5x11") and A4 (8.27x11.69") paper sheet rectangles floating on a
 * recessed desk canvas with soft drop shadows, crisp borders, full-margin paper fills, automatic
 * multi-page text flow, explicit `<!-- pagebreak -->` page starts, running title & "Page N of M"
 * footers, live ruler drag guides, and pixel-accurate smooth scrolling + scrollbar sync.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

enum {
    NWP_MAX_EXACT_LINES  = 16384,
    NWP_INIT_ROW_CAP     = 256,
    NWP_INIT_PAGE_CAP    = 16,
    NWP_MIN_TEXT_W       = 140,
    NWP_MIN_SHEET_W      = 160,
    NWP_MIN_BODY_LINES   = 4,
    NWP_MIN_PAGE_LINES   = 8,
    NWP_DESK_PAD_X_MIN   = 12,
    NWP_DESK_PAD_Y_MIN   = 12,
    NWP_PAGE_GAP_MIN     = 14,
    NWP_MARGIN_Y_MIN     = 20,
    NWP_SHAD_LT_LAYERS   = 4,
    NWP_SHAD_LT_ALPHA    = 34,
    NWP_SHAD_DK_LAYERS   = 5,
    NWP_SHAD_DK_ALPHA    = 78,
    NWP_LUMA_LIGHT       = 384,
    NWP_DESK_DK_PCT      = 72,
    NWP_DESK_LT_BLEND    = 38,
    NWP_BDR_DK_BLEND     = 26,
    NWP_PCT_DEN          = 100,
    NWP_CORNER_TICK_MIN  = 5,
    NWP_CORNER_TICK_A    = 42,
    NWP_GUIDE_ALPHA      = 170,
    NWP_HDR_TITLE_A      = 140,
    NWP_FTR_FONT_MIN     = 9,
    NWP_CUR_PAD_LINES    = 2,
    NWP_DESK_LT_R        = 196,
    NWP_DESK_LT_G        = 202,
    NWP_DESK_LT_B        = 212,
    NWP_GUIDE_DASH_ON    = 5,
    NWP_GUIDE_DASH_STEP  = 8,
    NWP_FIRST_IND_DIV    = 3,
    NWP_QUARTER_DIV      = 4,
    NWP_HDR_PAD_Y        = 6,
    NWP_FTR_PAD_Y        = 4,
    NWP_FTR_PAD_X        = 8,
    NWP_HASH_SEP         = 0xFFu,
};

static const u64 NWP_FNV_OFFSET     = 14695981039346656037ULL;
static const u64 NWP_FNV_PRIME      = 1099511628211ULL;

static const f32 NWP_LTR_W_IN       = 8.50f;
static const f32 NWP_LTR_H_IN       = 11.00f;
static const f32 NWP_A4_W_IN        = 8.27f;
static const f32 NWP_A4_H_IN        = 11.69f;
static const f32 NWP_MARGIN_MIN_IN  = 0.25f;
static const f32 NWP_MARGIN_MAX_IN  = 2.50f;
static const f32 NWP_MARGIN_DEF_IN  = 1.00f;
static const f32 NWP_MARGIN_Y_IN    = 0.80f;
static const f32 NWP_MIN_PX_PER_IN  = 28.0f;
static const f32 NWP_DESK_PAD_X_DP  = 20.0f;
static const f32 NWP_DESK_PAD_Y_DP  = 20.0f;
static const f32 NWP_PAGE_GAP_DP    = 22.0f;
static const f32 NWP_MARGIN_Y_DP    = 28.0f;
static const f32 NWP_CORNER_TICK_DP = 6.0f;
static const f32 NWP_FTR_FONT_DP    = 10.5f;
static const f32 NWP_HALF           = 0.5f;
static const f32 NWP_SMOOTH_MIN_DT  = 0.001f;
static const f32 NWP_SMOOTH_MAX_DT  = 0.050f;
static const f32 NWP_SMOOTH_STOP_PX = 0.4f;
static const f32 NWP_SMOOTH_RATE    = 16.0f;
static const f32 NWP_SMOOTH_MIN_K   = 0.12f;
static const f32 NWP_SMOOTH_MAX_K   = 0.85f;

typedef struct {
    i32 page_x;
    i32 page_w;
    i32 page_h;
    f32 px_per_in;
    i32 ml_px;
    i32 mr_px;
    i32 mt_px;
    i32 mb_px;
    i32 gutter_w;
    i32 text_x;
    i32 text_w;
    i32 body_h;
    i32 page_gap;
    i32 desk_pad_y;
    i32 first_indent_px;
} NoteWordPageGeom;

typedef struct {
    i64 line_idx;
    i64 line_doc_start;
    i32 subrow;
    i32 page_idx;
    i32 y_in_page;
    i32 row_h;
    i32 pad_top;
    i32 pad_bot;
    i32 seg_start;
    i32 seg_end;
    i32 marker_len;
    i32 first_ind;
    u8  md_kind;
    u8  md_level;
    u8  md_fence_lang;
    u8  is_last_subrow;
} NoteWordPageRow;

typedef struct {
    NoteWordPageRow *rows;
    i32              row_count;
    i32              row_cap;
    i32             *page_first_row;
    i32              page_count;
    i32              page_cap;

    const u8        *key_orig_ptr;
    u64              key_edit_gen;
    i64              key_total_bytes;
    i64              key_total_lines;
    i32              key_wrap_w;
    i32              key_body_h;
    i32              key_lh;
    i32              key_mt_px;
    i32              key_fpx;
    f32              key_dpi;
    i32              key_tab_w;
    i32              key_first_ind;
    b32              key_wrap;
    b32              key_md_wy;
    b32              key_paper_a4;
    u64              key_font_hash;
    u64              key_fold_hash;
    b32              valid;

    i64              sync_cursor;
    u64              sync_gen;
    i64              sync_top_line;
    b32              sync_init;
} NoteWordPageCache;

static NoteWordPageGeom note_word_calc_page_geom(const NoteApp *app, const NoteTab *tab,
                                                 i32 er_x, i32 avail_w, i32 gutter_w, i32 lh) {
    NoteWordPageGeom g;
    mem_zero(&g, sizeof(g));
    f32 dpi = editor_dpi(app);
    f32 base_ppi = editor_physical_ppi(app);
    f32 pw_in = (tab && tab->word_paper_a4) ? NWP_A4_W_IN : NWP_LTR_W_IN;
    f32 ph_in = (tab && tab->word_paper_a4) ? NWP_A4_H_IN : NWP_LTR_H_IN;
    i32 desk_x = ui_sc(dpi, NWP_DESK_PAD_X_DP, NWP_DESK_PAD_X_MIN);
    i32 max_sheet_w = i32_max(NWP_MIN_SHEET_W, avail_w - desk_x * 2);
    f32 nat_w = pw_in * base_ppi;
    g.px_per_in = (nat_w <= (f32)max_sheet_w)
                      ? base_ppi
                      : f32_max(NWP_MIN_PX_PER_IN, (f32)max_sheet_w / pw_in);
    g.page_w = i32_clamp(i32_min(avail_w, NWP_MIN_SHEET_W),
                         (i32)(pw_in * g.px_per_in + NWP_HALF),
                         i32_max(1, avail_w));
    g.page_h = i32_max(lh * NWP_MIN_PAGE_LINES, (i32)(ph_in * g.px_per_in + NWP_HALF));
    g.page_x = er_x + i32_max(0, (avail_w - g.page_w) / 2);

    f32 ml_in = f32_clamp(NWP_MARGIN_MIN_IN,
                          (tab && tab->word_margin_l_in > 0.0f) ? tab->word_margin_l_in : NWP_MARGIN_DEF_IN,
                          NWP_MARGIN_MAX_IN);
    f32 mr_in = f32_clamp(NWP_MARGIN_MIN_IN,
                          (tab && tab->word_margin_r_in > 0.0f) ? tab->word_margin_r_in : NWP_MARGIN_DEF_IN,
                          NWP_MARGIN_MAX_IN);
    g.ml_px = (i32)(ml_in * g.px_per_in + NWP_HALF);
    g.mr_px = (i32)(mr_in * g.px_per_in + NWP_HALF);
    i32 max_sum = i32_max(0, g.page_w - gutter_w - NWP_MIN_TEXT_W);
    if (g.ml_px + g.mr_px > max_sum && g.ml_px + g.mr_px > 0) {
        g.ml_px = (g.ml_px * max_sum) / (g.ml_px + g.mr_px);
        g.mr_px = max_sum - g.ml_px;
    }

    i32 my_min = ui_sc(dpi, NWP_MARGIN_Y_DP, NWP_MARGIN_Y_MIN);
    g.mt_px = i32_max(my_min, (i32)(NWP_MARGIN_Y_IN * g.px_per_in + NWP_HALF));
    g.mb_px = i32_max(my_min, (i32)(NWP_MARGIN_Y_IN * g.px_per_in + NWP_HALF));
    if (g.mt_px + g.mb_px > g.page_h / 2) {
        g.mt_px = g.page_h / NWP_QUARTER_DIV;
        g.mb_px = g.page_h / NWP_QUARTER_DIV;
    }
    g.gutter_w = gutter_w;
    g.text_x = g.page_x + g.ml_px + gutter_w;
    g.text_w = i32_max(NE_WRAP_MIN_W, g.page_w - g.ml_px - g.mr_px - gutter_w);
    g.body_h = i32_max(lh * NWP_MIN_BODY_LINES, g.page_h - g.mt_px - g.mb_px);
    g.page_gap = ui_sc(dpi, NWP_PAGE_GAP_DP, NWP_PAGE_GAP_MIN);
    g.desk_pad_y = ui_sc(dpi, NWP_DESK_PAD_Y_DP, NWP_DESK_PAD_Y_MIN);
    if (tab && tab->word_first_indent_in > 0.0f) {
        i32 fi = (i32)(tab->word_first_indent_in * g.px_per_in + NWP_HALF);
        g.first_indent_px = i32_clamp(0, fi, i32_max(0, g.text_w / NWP_FIRST_IND_DIV));
    }
    return g;
}

static inline b32 note_word_is_page_mode(const NoteTab *tab) {
    return (tab && tab->word_mode && tab->word_page_layout && !tab->is_diff && !tab->doc.is_binary) ? 1 : 0;
}

static void note_word_pages_free(NoteTabV3Ext *ext) {
    if (!ext || !ext->word_pages) return;
    NoteWordPageCache *pc = (NoteWordPageCache *)ext->word_pages;
    os_mem_free(pc->rows);
    os_mem_free(pc->page_first_row);
    os_mem_free(pc);
    ext->word_pages = 0;
}

static NoteWordPageCache *nwp_ensure_cache(NoteTab *tab) {
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return 0;
    if (!ext->word_pages) {
        ext->word_pages = os_mem_calloc(1u, sizeof(NoteWordPageCache));
    }
    return (NoteWordPageCache *)ext->word_pages;
}

static b32 nwp_push_row(NoteWordPageCache *pc, const NoteWordPageRow *row) {
    if (pc->row_count >= pc->row_cap) {
        i32 ncap = (pc->row_cap > 0) ? (pc->row_cap * 2) : NWP_INIT_ROW_CAP;
        NoteWordPageRow *nb = (NoteWordPageRow *)os_mem_realloc(pc->rows, (usize)ncap * sizeof(NoteWordPageRow));
        if (!nb) return 0;
        pc->rows = nb;
        pc->row_cap = ncap;
    }
    pc->rows[pc->row_count++] = *row;
    return 1;
}

static b32 nwp_set_page_start(NoteWordPageCache *pc, i32 page_idx, i32 first_row) {
    if (page_idx + 1 >= pc->page_cap) {
        i32 ncap = (pc->page_cap > 0) ? pc->page_cap : NWP_INIT_PAGE_CAP;
        while (ncap <= page_idx + 1) ncap *= 2;
        i32 *nb = (i32 *)os_mem_realloc(pc->page_first_row, (usize)ncap * sizeof(i32));
        if (!nb) return 0;
        pc->page_first_row = nb;
        pc->page_cap = ncap;
    }
    pc->page_first_row[page_idx] = first_row;
    return 1;
}

static i32 md_wrap_and_pad_line(const NoteDoc *doc, i64 line_idx, Str line, MdLineInfo *info,
                                b32 word_wrap, i32 fpx, f32 dpi, i32 eff_tab_w, i32 wrap_w,
                                NoteWrapSeg *segs, i32 max_segs);

static u64 nwp_hash_bytes(u64 h, const u8 *p, isize len) {
    for (isize i = 0; i < len; ++i) {
        h ^= (u64)p[i];
        h *= NWP_FNV_PRIME;
    }
    return h;
}

static u64 nwp_font_state_hash(const NoteApp *app, const NoteTab *tab) {
    u64 h = NWP_FNV_OFFSET;
    if (app) {
        Str ef = str_from_cstr(app->editor_font);
        Str cf = str_from_cstr(app->code_font);
        h = nwp_hash_bytes(h, ef.data, ef.len);
        h ^= (u64)NWP_HASH_SEP;
        h *= NWP_FNV_PRIME;
        h = nwp_hash_bytes(h, cf.data, cf.len);
        h ^= (u64)app->font_render_mode;
        h *= NWP_FNV_PRIME;
    }
    h ^= (u64)editor_tab_font_style(tab);
    h *= NWP_FNV_PRIME;
    return h;
}

static u64 nwp_fold_state_hash(const NoteTab *tab) {
    u64 h = NWP_FNV_OFFSET;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->fold.count <= 0 || !ext->fold.regions) return h;
    h ^= (u64)ext->fold.count;
    h *= NWP_FNV_PRIME;
    h ^= (u64)(ext->fold.any_collapsed ? 1u : 0u);
    h *= NWP_FNV_PRIME;
    if (!ext->fold.any_collapsed) return h;
    for (i32 i = 0; i < ext->fold.count; ++i) {
        if (!ext->fold.regions[i].collapsed) continue;
        h ^= (u64)ext->fold.regions[i].start_line;
        h *= NWP_FNV_PRIME;
        h ^= (u64)ext->fold.regions[i].end_line;
        h *= NWP_FNV_PRIME;
    }
    return h;
}

static void nwp_rebuild_cache(NoteApp *app, NoteTab *tab, NoteWordPageCache *pc,
                              const NoteWordPageGeom *g, i32 wrap_w, i32 lh, i32 fpx,
                              f32 dpi, i32 eff_tab_w, b32 wrap, b32 md_wy, b32 force_rebuild) {
    i64 total_lines = doc_total_lines(&tab->doc);
    u64 font_hash = nwp_font_state_hash(app, tab);
    u64 fold_hash = nwp_fold_state_hash(tab);
    b32 same_key = (!force_rebuild && pc->valid &&
                    pc->key_orig_ptr == tab->doc.orig_map.data &&
                    pc->key_edit_gen == tab->doc.edit_gen &&
                    pc->key_total_bytes == tab->doc.total_bytes &&
                    pc->key_total_lines == total_lines &&
                    pc->key_wrap_w == wrap_w &&
                    pc->key_body_h == g->body_h &&
                    pc->key_lh == lh &&
                    pc->key_mt_px == g->mt_px &&
                    pc->key_fpx == fpx &&
                    pc->key_dpi == dpi &&
                    pc->key_tab_w == eff_tab_w &&
                    pc->key_first_ind == g->first_indent_px &&
                    pc->key_wrap == wrap &&
                    pc->key_md_wy == md_wy &&
                    pc->key_paper_a4 == tab->word_paper_a4 &&
                    pc->key_font_hash == font_hash &&
                    pc->key_fold_hash == fold_hash) ? 1 : 0;
    if (same_key) return;

    pc->row_count = 0;
    pc->page_count = 0;
    (void)nwp_set_page_start(pc, 0, 0);

    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(sc.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);

    MdFenceState fs;
    md_fence_state_reset(&fs);
    i32 cur_page = 0;
    i32 cur_y = 0;
    i64 lim_lines = i64_min(total_lines, (i64)NWP_MAX_EXACT_LINES);

    for (i64 li = 0; li < lim_lines; ++li) {
        if (note_fold_line_is_hidden(tab, li)) continue;
        i64 lstart = 0;
        i64 lread = doc_read_line(&tab->doc, li, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        Str lstr = str_make(lbuf, (isize)lread);

        MdLineInfo inf;
        mem_zero(&inf, sizeof(inf));
        inf.kind = MD_ROW_RAW;
        inf.row_h = lh;
        i32 nseg = 1;
        if (md_wy) {
            inf = md_classify_line(app, tab, li, lstr, 0, &fs, lh, fpx, dpi, wrap_w);
            nseg = md_wrap_and_pad_line(&tab->doc, li, lstr, &inf, wrap, fpx, dpi,
                                        eff_tab_w, wrap_w, segs, NOTE_WRAP_MAX_SEGS);
        } else if (wrap) {
            nseg = i32_max(1, note_wrap_line(lstr, editor_tab_font_style(tab), fpx, eff_tab_w,
                                             wrap_w, segs, NOTE_WRAP_MAX_SEGS));
        } else {
            segs[0].start = 0;
            segs[0].end = (i32)lstr.len;
            segs[0].width_px = 0;
        }

        if (md_wy && inf.kind == MD_ROW_PAGE_BREAK) {
            NoteWordPageRow pr;
            mem_zero(&pr, sizeof(pr));
            pr.line_idx = li;
            pr.line_doc_start = lstart;
            pr.subrow = 0;
            pr.page_idx = cur_page;
            pr.y_in_page = g->mt_px + cur_y;
            pr.row_h = i32_min(inf.row_h, i32_max(1, g->body_h - cur_y));
            pr.seg_start = 0;
            pr.seg_end = (i32)lstr.len;
            pr.md_kind = inf.kind;
            pr.is_last_subrow = 1u;
            (void)nwp_push_row(pc, &pr);
            cur_page++;
            cur_y = 0;
            (void)nwp_set_page_start(pc, cur_page, pc->row_count);
            continue;
        }

        for (i32 si = 0; si < nseg; ++si) {
            i32 pt = (si == 0) ? inf.pad_top : 0;
            i32 pb = (si == nseg - 1) ? inf.pad_bot : 0;
            if (cur_y == 0) pt = 0;
            i32 rh = i32_max(1, inf.row_h + pt + pb);
            if (cur_y > 0 && cur_y + rh > g->body_h) {
                cur_page++;
                cur_y = 0;
                pt = 0;
                rh = i32_max(1, inf.row_h + pb);
                (void)nwp_set_page_start(pc, cur_page, pc->row_count);
            }
            NoteWordPageRow pr;
            mem_zero(&pr, sizeof(pr));
            pr.line_idx = li;
            pr.line_doc_start = lstart;
            pr.subrow = si;
            pr.page_idx = cur_page;
            pr.y_in_page = g->mt_px + cur_y;
            pr.row_h = rh;
            pr.pad_top = pt;
            pr.pad_bot = pb;
            pr.seg_start = segs[si].start;
            pr.seg_end = segs[si].end;
            pr.marker_len = inf.marker_len;
            pr.first_ind = (si == 0) ? inf.first_ind : 0;
            pr.md_kind = inf.kind;
            pr.md_level = inf.level;
            pr.md_fence_lang = (u8)inf.fence_lang;
            pr.is_last_subrow = (si == nseg - 1) ? 1u : 0u;
            (void)nwp_push_row(pc, &pr);
            cur_y += rh;
        }
    }

    pc->page_count = cur_page + 1;
    (void)nwp_set_page_start(pc, pc->page_count, pc->row_count);
    pc->key_orig_ptr = tab->doc.orig_map.data;
    pc->key_edit_gen = tab->doc.edit_gen;
    pc->key_total_bytes = tab->doc.total_bytes;
    pc->key_total_lines = total_lines;
    pc->key_wrap_w = wrap_w;
    pc->key_body_h = g->body_h;
    pc->key_lh = lh;
    pc->key_mt_px = g->mt_px;
    pc->key_fpx = fpx;
    pc->key_dpi = dpi;
    pc->key_tab_w = eff_tab_w;
    pc->key_first_ind = g->first_indent_px;
    pc->key_wrap = wrap;
    pc->key_md_wy = md_wy;
    pc->key_paper_a4 = tab->word_paper_a4;
    pc->key_font_hash = font_hash;
    pc->key_fold_hash = fold_hash;
    pc->valid = 1;
    scratch_end(sc);
}

static i32 nwp_page_doc_y(const NoteWordPageGeom *g, i32 page_idx) {
    return g->desk_pad_y + page_idx * (g->page_h + g->page_gap);
}

static i32 nwp_total_doc_h(const NoteWordPageGeom *g, i32 page_count) {
    i32 n = i32_max(1, page_count);
    return g->desk_pad_y * 2 + n * g->page_h + (n - 1) * g->page_gap;
}

static i32 nwp_find_cursor_row(const NoteWordPageCache *pc, i64 cur_line, i64 cursor) {
    if (!pc || pc->row_count <= 0) return IDX_NONE;
    i32 lo = 0;
    i32 hi = pc->row_count - 1;
    i32 first = IDX_NONE;
    while (lo <= hi) {
        i32 mid = lo + (hi - lo) / 2;
        if (pc->rows[mid].line_idx < cur_line) {
            lo = mid + 1;
        } else {
            if (pc->rows[mid].line_idx == cur_line) first = mid;
            hi = mid - 1;
        }
    }
    if (first < 0) return i32_clamp(0, lo, pc->row_count - 1);
    i32 best = first;
    for (i32 i = first; i < pc->row_count && pc->rows[i].line_idx == cur_line; ++i) {
        i64 rel = cursor - pc->rows[i].line_doc_start;
        best = i;
        if ((pc->rows[i].subrow == 0 && rel < (i64)pc->rows[i].seg_start) ||
            (rel >= (i64)pc->rows[i].seg_start && rel < (i64)pc->rows[i].seg_end) ||
            (pc->rows[i].is_last_subrow && rel <= (i64)pc->rows[i].seg_end)) {
            return i;
        }
    }
    return best;
}

static void nwp_theme_colors(const ThemePalette *th, Color *out_desk, Color *out_paper_bdr, b32 *out_light) {
    b32 is_light = (((i32)th->bg.r + (i32)th->bg.g + (i32)th->bg.b) > NWP_LUMA_LIGHT) ? 1 : 0;
    if (out_light) *out_light = is_light;
    if (is_light) {
        *out_desk = md_blend_color(th->gutter_bg, rgba(NWP_DESK_LT_R, NWP_DESK_LT_G, NWP_DESK_LT_B, RGBA_MAX),
                                   NWP_DESK_LT_BLEND);
        *out_paper_bdr = th->bar_border;
    } else {
        *out_desk = rgba((u8)((i32)th->tab_bg.r * NWP_DESK_DK_PCT / NWP_PCT_DEN),
                         (u8)((i32)th->tab_bg.g * NWP_DESK_DK_PCT / NWP_PCT_DEN),
                         (u8)((i32)th->tab_bg.b * NWP_DESK_DK_PCT / NWP_PCT_DEN), RGBA_MAX);
        *out_paper_bdr = md_blend_color(th->bar_border, th->muted_text, NWP_BDR_DK_BLEND);
    }
}

static void nwp_draw_corner_ticks(SwCanvas *c, Rect body_r, i32 tick, Color col) {
    if (body_r.w < tick * NWP_FIRST_IND_DIV || body_r.h < tick * NWP_FIRST_IND_DIV) return;
    i32 x0 = body_r.x;
    i32 y0 = body_r.y;
    i32 x1 = body_r.x + body_r.w - 1;
    i32 y1 = body_r.y + body_r.h - 1;
    draw_rect_fill(c, rect_make(x0 - tick, y0, tick, 1), col);
    draw_rect_fill(c, rect_make(x0, y0 - tick, 1, tick), col);
    draw_rect_fill(c, rect_make(x1 + 1, y0, tick, 1), col);
    draw_rect_fill(c, rect_make(x1, y0 - tick, 1, tick), col);
    draw_rect_fill(c, rect_make(x0 - tick, y1, tick, 1), col);
    draw_rect_fill(c, rect_make(x0, y1 + 1, 1, tick), col);
    draw_rect_fill(c, rect_make(x1 + 1, y1, tick, 1), col);
    draw_rect_fill(c, rect_make(x1, y1 + 1, 1, tick), col);
}

static void nwp_draw_desk_and_sheets(NoteUi *ui, const NoteTab *tab, const NoteWordPageGeom *g,
                                     const NoteWordPageCache *pc, Rect er, i32 scroll_y, f32 dpi) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    Color desk_bg = {0};
    Color paper_bdr = {0};
    b32 is_light = 0;
    nwp_theme_colors(th, &desk_bg, &paper_bdr, &is_light);

    canvas_push_clip(c, er);
    draw_rect_fill(c, er, desk_bg);

    i32 fpx_ftr = i32_max(NWP_FTR_FONT_MIN, ui_font_px(dpi, NWP_FTR_FONT_DP));
    OS_FontMetrics fm_ftr = os_font_metrics(OS_FONT_REGULAR, fpx_ftr);
    i32 tick = ui_sc(dpi, NWP_CORNER_TICK_DP, NWP_CORNER_TICK_MIN);
    Color tick_col = rgba(th->muted_text.r, th->muted_text.g, th->muted_text.b, NWP_CORNER_TICK_A);
    Color hdr_col = rgba(th->muted_text.r, th->muted_text.g, th->muted_text.b, NWP_HDR_TITLE_A);
    const NoteAppV3State *v3 = note_app_v3_get(ui->app);
    b32 show_guide = (v3 && v3->word_ruler_dragging &&
                      v3->word_ruler_guide_x >= g->page_x &&
                      v3->word_ruler_guide_x <= g->page_x + g->page_w) ? 1 : 0;

    i32 stride = g->page_h + g->page_gap;
    i32 first_p = i32_clamp(0, (scroll_y - g->desk_pad_y) / i32_max(1, stride), i32_max(0, pc->page_count - 1));
    for (i32 p = first_p; p < pc->page_count; ++p) {
        i32 sy = er.y + nwp_page_doc_y(g, p) - scroll_y;
        if (sy > er.y + er.h) break;
        if (sy + g->page_h < er.y) continue;

        Rect sheet_r = rect_make(g->page_x, sy, g->page_w, g->page_h);
        draw_soft_shadow(c, sheet_r,
                         is_light ? NWP_SHAD_LT_LAYERS : NWP_SHAD_DK_LAYERS,
                         is_light ? NWP_SHAD_LT_ALPHA : NWP_SHAD_DK_ALPHA);
        draw_rect_fill(c, sheet_r, th->bg);
        draw_rect_outline(c, sheet_r, paper_bdr, 1);

        if (g->gutter_w > 0) {
            Rect gut_r = rect_make(g->page_x + g->ml_px, sy + g->mt_px, g->gutter_w, g->body_h);
            draw_rect_fill(c, gut_r, th->gutter_bg);
            draw_rect_fill(c, rect_get_right(gut_r, 1), th->gutter_border);
        }

        Rect body_r = rect_make(g->text_x, sy + g->mt_px, g->text_w, g->body_h);
        nwp_draw_corner_ticks(c, body_r, tick, tick_col);

        /* Subtle running title in top margin on pages 2+ */
        if (p > 0 && tab && !tab->is_scratch && tab->display_title[0] && g->mt_px >= fm_ftr.line_height + NWP_HDR_PAD_Y) {
            Str ttl = str_from_cstr(tab->display_title);
            i32 tw = os_text_width(OS_FONT_REGULAR, fpx_ftr, ttl);
            if (tw <= g->text_w) {
                i32 hy = sy + (g->mt_px - fm_ftr.line_height) / 2;
                draw_text(c, OS_FONT_REGULAR, fpx_ftr, g->text_x + g->text_w - tw, hy, ttl, hdr_col);
            }
        }

        /* Centered "Page N of M" footer in bottom margin */
        if (g->mb_px >= fm_ftr.line_height + NWP_FTR_PAD_Y) {
            Str ftr = str_fmt(&ui->app->frame, "Page %d of %d", p + 1, pc->page_count);
            i32 fw = os_text_width(OS_FONT_REGULAR, fpx_ftr, ftr);
            if (fw <= g->page_w - NWP_FTR_PAD_X) {
                i32 fy = sy + g->page_h - g->mb_px + (g->mb_px - fm_ftr.line_height) / 2;
                draw_text(c, OS_FONT_REGULAR, fpx_ftr, g->page_x + (g->page_w - fw) / 2, fy, ftr, th->muted_text);
            }
        }

        /* Live vertical dashed guide while dragging ruler margins / indent */
        if (show_guide) {
            Color gc = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NWP_GUIDE_ALPHA);
            i32 gy0 = i32_max(er.y, sy + 2);
            i32 gy1 = i32_min(er.y + er.h, sy + g->page_h - 2);
            for (i32 gy = gy0; gy < gy1; gy += NWP_GUIDE_DASH_STEP) {
                draw_rect_fill(c, rect_make(v3->word_ruler_guide_x, gy, 1,
                                            i32_min(NWP_GUIDE_DASH_ON, gy1 - gy)), gc);
            }
        }
    }
    canvas_pop_clip(c);
}

static void nwp_step_vbar(NoteUi *ui, NoteTab *tab, NoteTabV3Ext *ext, Rect vbar_r,
                          i32 view_h, i32 total_h, i32 corner_h, b32 is_draw) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    b32 hot = is_draw ? note_vscrollbar_begin(c, inp, ui->f.allow_input, vbar_r)
                      : (ui->f.allow_input && ui_region_contains(vbar_r, inp->mouse_x, inp->mouse_y));
    if (is_draw) draw_rect_fill(c, vbar_r, ui->th->scroll_track);

    Rect trk = rect_make(vbar_r.x, vbar_r.y, vbar_r.w, i32_max(0, vbar_r.h - corner_h));
    b32 hot_trk = hot && ui_region_contains(trk, inp->mouse_x, inp->mouse_y);
    i32 max_sy = i32_max(0, total_h - view_h);
    if (max_sy <= 0 || trk.h <= NE_VBAR_MIN_H) {
        tab->dragging_vbar = 0;
        if (is_draw) note_vscrollbar_end(c);
        return;
    }

    f64 ratio_vis = (f64)view_h / (f64)i32_max(1, total_h);
    f64 pos_frac = f64_clamp(0.0, (f64)ext->word_page_scroll_y / (f64)max_sy, 1.0);
    NoteVbarGeom vg = note_vbar_thumb_geom(trk, z, ratio_vis, pos_frac);

    if (!is_draw) {
        f64 drag_frac = 0.0;
        if (editor_sbar_drag_1d(ui, hot_trk, trk.y, trk.h, vg.thumb_r.h, &vg.thumb_r.y,
                                &tab->dragging_vbar, &tab->vbar_grab_y, inp->mouse_y, &drag_frac)) {
            ext->word_page_scroll_y = (f32)(drag_frac * (f64)max_sy);
            ext->word_page_scroll_rem = 0.0f;
            ext->word_page_scroll_vel = 0.0f;
            *ui->f.needs_redraw = 1;
        }
    } else {
        b32 hot_th = hot_trk && ui_region_contains(vg.thumb_r, inp->mouse_x, inp->mouse_y);
        draw_rect_fill(c, vg.thumb_r, editor_sbar_thumb_color(ui->th, tab->dragging_vbar, hot_th));
        note_vscrollbar_end(c);
    }
}

static void nwp_step_scroll_and_sync(NoteUi *ui, NoteTab *tab, NoteTabV3Ext *ext,
                                     NoteWordPageCache *pc, const NoteWordPageGeom *g,
                                     Rect er, i32 wrap_w, i32 text_pad_x, i32 lh, f32 dpi, b32 hot) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    i32 total_h = nwp_total_doc_h(g, pc->page_count);
    i32 max_sy = i32_max(0, total_h - er.h);
    ext->word_page_scroll_y = f32_clamp(0.0f, ext->word_page_scroll_y, (f32)max_sy);

    /* Detect cursor / edit / external top_line jump (Outline, Find, GoTo, Arrow keys, typing) */
    i64 cur_line = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i32 cur_row_i = nwp_find_cursor_row(pc, cur_line, tab->doc.cursor);
    i32 cur_pg = (cur_row_i >= 0 && cur_row_i < pc->row_count) ? pc->rows[cur_row_i].page_idx : 0;
    ext->word_cur_page = cur_pg + 1;
    ext->word_page_count = pc->page_count;

    b32 center_req = ext->word_page_center_req;
    ext->word_page_center_req = 0;
    b32 cursor_changed = (!pc->sync_init || pc->sync_cursor != tab->doc.cursor ||
                          pc->sync_gen != tab->doc.edit_gen) ? 1 : 0;
    b32 ext_jump = (pc->sync_init && tab->top_line != pc->sync_top_line && !tab->dragging_vbar) ? 1 : 0;
    if (!tab->dragging_vbar && !tab->selecting_text && cur_row_i >= 0 && cur_row_i < pc->row_count) {
        const NoteWordPageRow *cr = &pc->rows[cur_row_i];
        i32 doc_y = nwp_page_doc_y(g, cr->page_idx) + cr->y_in_page;
        if (center_req) {
            ext->word_page_scroll_y = f32_clamp(0.0f, (f32)(doc_y + cr->row_h / 2 - er.h / 2), (f32)max_sy);
            ext->word_page_scroll_rem = 0.0f;
            ext->word_page_scroll_vel = 0.0f;
        } else if (ext_jump && !cursor_changed) {
            i32 jump_ri = nwp_find_cursor_row(pc, tab->top_line, doc_offset_from_line(&tab->doc, tab->top_line));
            if (jump_ri >= 0 && jump_ri < pc->row_count) {
                i32 jy = nwp_page_doc_y(g, pc->rows[jump_ri].page_idx) + pc->rows[jump_ri].y_in_page - g->mt_px / 2;
                ext->word_page_scroll_y = f32_clamp(0.0f, (f32)jy, (f32)max_sy);
                ext->word_page_scroll_rem = 0.0f;
                ext->word_page_scroll_vel = 0.0f;
            }
        } else if (cursor_changed) {
            i32 pad = i32_min(er.h / NWP_QUARTER_DIV, lh * NWP_CUR_PAD_LINES + g->mt_px / 2);
            pad = i32_min(pad, i32_max(0, (er.h - cr->row_h) / 2));
            if ((f32)doc_y < ext->word_page_scroll_y + (f32)pad) {
                ext->word_page_scroll_y = f32_clamp(0.0f, (f32)(doc_y - pad), (f32)max_sy);
                ext->word_page_scroll_rem = 0.0f;
                ext->word_page_scroll_vel = 0.0f;
            } else if ((f32)(doc_y + cr->row_h) > ext->word_page_scroll_y + (f32)(er.h - pad)) {
                ext->word_page_scroll_y = f32_clamp(0.0f, (f32)(doc_y + cr->row_h - (er.h - pad)), (f32)max_sy);
                ext->word_page_scroll_rem = 0.0f;
                ext->word_page_scroll_vel = 0.0f;
            }
        }
    }

    /* Wheel scrolling across pages (vertical + horizontal) */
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
            if (ui_wheel_scroll_i32(&tab->scroll_x, hlim, h_axis, (f32)hstep, eff_spd)) {
                *ui->f.needs_redraw = 1;
            }
        } else if (ui_wheel_has_y(inp)) {
            f32 step = inp->scroll_is_smooth ? (NE_SCROLL_SMOOTH_STEP * dpi) : (app->tw.scroll_step_px * dpi);
            f32 delta_px = ui_wheel_step_px(inp->scroll_y, step, eff_spd);
            ext->word_page_scroll_rem = f32_clamp(-(f32)NE_SCROLL_MAX_REM_PX,
                                                  ext->word_page_scroll_rem + delta_px,
                                                  (f32)NE_SCROLL_MAX_REM_PX);
        }
    }

    f32 as_dpx = 0.0f;
    if (note_autoscroll_step_delta(ui, max_sy > 0, &as_dpx)) {
        ext->word_page_scroll_y = f32_clamp(0.0f, ext->word_page_scroll_y + as_dpx, (f32)max_sy);
        app->animating = 1;
    }

    /* Smooth spring-damped vertical step */
    if (f32_abs(ext->word_page_scroll_rem) > NWP_SMOOTH_STOP_PX) {
        f32 dt = f32_clamp(NWP_SMOOTH_MIN_DT, ui->f.dt, NWP_SMOOTH_MAX_DT);
        f32 frac = f32_clamp(NWP_SMOOTH_MIN_K, 1.0f - (1.0f / (1.0f + NWP_SMOOTH_RATE * dt)), NWP_SMOOTH_MAX_K);
        f32 move = ext->word_page_scroll_rem * frac;
        ext->word_page_scroll_y = f32_clamp(0.0f, ext->word_page_scroll_y + move, (f32)max_sy);
        ext->word_page_scroll_rem -= move;
        if (ext->word_page_scroll_y <= 0.0f && ext->word_page_scroll_rem < 0.0f) ext->word_page_scroll_rem = 0.0f;
        if (ext->word_page_scroll_y >= (f32)max_sy && ext->word_page_scroll_rem > 0.0f) ext->word_page_scroll_rem = 0.0f;
        if (f32_abs(ext->word_page_scroll_rem) > NWP_SMOOTH_STOP_PX) app->animating = 1;
    } else if (ext->word_page_scroll_rem != 0.0f) {
        ext->word_page_scroll_y = f32_clamp(0.0f, ext->word_page_scroll_y + ext->word_page_scroll_rem, (f32)max_sy);
        ext->word_page_scroll_rem = 0.0f;
    }

    /* Edge autoscroll while drag-selecting */
    if (((tab->selecting_text && tab->selecting_dragged) || tab->drag_text_state == DRAG_TEXT_ACTIVE) &&
        inp->btn_down[OS_MBTN_LEFT] && app->focus == FOCUS_EDITOR) {
        f32 over = 0.0f;
        if (inp->mouse_y < er.y) over = -(f32)(er.y - inp->mouse_y);
        else if (inp->mouse_y > er.y + er.h) over = (f32)(inp->mouse_y - (er.y + er.h));
        if (over != 0.0f) {
            f32 dt = f32_clamp(NWP_SMOOTH_MIN_DT, ui->f.dt, NWP_SMOOTH_MAX_DT);
            f32 spd = editor_autoscroll_speed(f32_abs(over), dpi) * dt;
            ext->word_page_scroll_y = f32_clamp(0.0f, ext->word_page_scroll_y + (over < 0.0f ? -spd : spd), (f32)max_sy);
            app->animating = 1;
        }
    }

    pc->sync_cursor = tab->doc.cursor;
    pc->sync_gen = tab->doc.edit_gen;
    pc->sync_init = 1;
}

static i32 nwp_collect_vis_rows(NoteApp *app, NoteTab *tab, const NoteWordPageCache *pc,
                                const NoteWordPageGeom *g, Rect er, i32 scroll_y,
                                i32 fpx, f32 dpi, i32 eff_tab_w, b32 wrap,
                                b32 do_syn, u8 *syn_buf, u8 *tmp_lbuf,
                                VisRowInfo *rows, Str *row_lines,
                                i32 *out_syn_len, i32 *out_vis_max_px) {
    i32 syn_len = 0;
    i32 vis_max_px = 0;
    i32 row_count = 0;
    if (!pc || pc->page_count <= 0) {
        if (out_syn_len) *out_syn_len = 0;
        if (out_vis_max_px) *out_vis_max_px = 0;
        return 0;
    }

    i32 stride = g->page_h + g->page_gap;
    i32 first_p = i32_clamp(0, (scroll_y - g->desk_pad_y) / i32_max(1, stride), pc->page_count - 1);
    i64 cached_li = IDX_NONE;
    Str cached_str = STR_EMPTY;
    i32 cached_syn = IDX_NONE;

    for (i32 p = first_p; p < pc->page_count && row_count < NE_MAX_VIS_ROWS; ++p) {
        i32 sy = er.y + nwp_page_doc_y(g, p) - scroll_y;
        if (sy > er.y + er.h) break;
        if (sy + g->page_h < er.y) continue;

        i32 r0 = pc->page_first_row[p];
        i32 r1 = pc->page_first_row[p + 1];
        for (i32 ri = r0; ri < r1 && row_count < NE_MAX_VIS_ROWS; ++ri) {
            const NoteWordPageRow *pr = &pc->rows[ri];
            i32 ry = sy + pr->y_in_page;
            if (ry + pr->row_h < er.y) continue;
            if (ry > er.y + er.h) break;

            if (pr->line_idx != cached_li) {
                i64 lread = doc_read_line(&tab->doc, pr->line_idx, tmp_lbuf, NOTE_LINE_READ_CAP, 0, 0);
                u8 *lcopy = 0;
                if (lread > 0) {
                    lcopy = arena_push_raw(&app->frame, u8, (usize)lread);
                    mem_copy(lcopy, tmp_lbuf, (usize)lread);
                }
                cached_str = str_make(lcopy, (isize)lread);
                cached_li = pr->line_idx;
                cached_syn = IDX_NONE;
                if (!wrap && cached_str.len > 0) {
                    i32 lw = note_measure_span_px(cached_str, 0, cached_str.len, 0,
                                                  editor_tab_font_style(tab), fpx, eff_tab_w);
                    if (pr->md_kind == MD_ROW_HEADING) {
                        i32 hpx = md_heading_font_px(fpx, dpi, pr->md_level);
                        i32 hw = note_measure_span_px(cached_str, pr->seg_start, pr->seg_end, 0,
                                                      OS_FONT_BOLD, hpx, eff_tab_w);
                        if (hw > lw) lw = hw;
                    }
                    if (lw > vis_max_px) vis_max_px = lw;
                }
                if (do_syn && syn_buf && syn_len + (i32)lread + 1 < NE_SYN_BUF_CAP) {
                    cached_syn = syn_len;
                    if (lread > 0) mem_copy(syn_buf + syn_len, tmp_lbuf, (usize)lread);
                    syn_len += (i32)lread;
                    syn_buf[syn_len++] = '\n';
                }
            }

            VisRowInfo *vr = &rows[row_count];
            vr->line_idx = pr->line_idx;
            vr->line_doc_start = pr->line_doc_start;
            vr->subrow = pr->subrow;
            vr->seg_start = pr->seg_start;
            vr->seg_end = pr->seg_end;
            vr->y = ry;
            vr->row_h = pr->row_h;
            vr->syn_base_off = cached_syn;
            vr->md_marker_len = pr->marker_len;
            vr->md_pad_top = pr->pad_top;
            vr->md_pad_bot = pr->pad_bot;
            vr->md_first_ind = pr->first_ind;
            vr->md_kind = pr->md_kind;
            vr->md_level = pr->md_level;
            vr->md_fence_lang = pr->md_fence_lang;
            vr->is_last_subrow = pr->is_last_subrow ? 1 : 0;
            row_lines[row_count] = cached_str;
            row_count++;
        }
    }

    if (out_syn_len) *out_syn_len = syn_len;
    if (out_vis_max_px) *out_vis_max_px = vis_max_px;
    return row_count;
}

typedef struct {
    b32                active;
    NoteWordPageGeom   g;
    NoteTabV3Ext      *ext;
    NoteWordPageCache *pc;
    i32                scroll_y;
    i32                total_h;
} NoteWordPageFrame;

static void nwp_viewport_begin(NoteUi *ui, NoteTab *tab, Rect er, Rect vbar_r, i32 corner_h,
                               i32 gutter_w, i32 text_pad_x, i32 lh, i32 fpx, f32 dpi,
                               i32 eff_tab_w, b32 wrap, b32 md_wy,
                               NoteWordPageFrame *out_pf, b32 *out_hot,
                               Rect *out_right_m, Rect *out_gutter_r, Rect *out_text_r, i32 *out_wrap_w) {
    mem_zero(out_pf, sizeof(*out_pf));
    out_pf->active = 1;
    out_pf->g = note_word_calc_page_geom(ui->app, tab, er.x, er.w, gutter_w, lh);
    out_pf->ext = note_tab_v3_ensure(tab);
    out_pf->pc = nwp_ensure_cache(tab);

    *out_gutter_r = rect_make(out_pf->g.page_x + out_pf->g.ml_px, er.y, gutter_w, er.h);
    *out_text_r = rect_make(out_pf->g.text_x, er.y, out_pf->g.text_w, er.h);
    i32 rm_x = out_pf->g.page_x + out_pf->g.page_w;
    *out_right_m = rect_make(rm_x, er.y, i32_max(0, er.x + er.w - rm_x), er.h);
    *out_wrap_w = i32_max(NE_WRAP_MIN_W, out_pf->g.text_w - text_pad_x * 2);

    if (out_pf->pc && out_pf->ext) {
        nwp_rebuild_cache(ui->app, tab, out_pf->pc, &out_pf->g, *out_wrap_w, lh, fpx, dpi, eff_tab_w, wrap, md_wy, 0);
        out_pf->total_h = nwp_total_doc_h(&out_pf->g, out_pf->pc->page_count);
        nwp_step_vbar(ui, tab, out_pf->ext, vbar_r, er.h, out_pf->total_h, corner_h, 0);
    }

    b32 allow_ed = ui->f.allow_input && !tab->dragging_vbar && !tab->dragging_hbar;
    *out_hot = note_editor_canvas_begin(ui->f.c, ui->f.inp, allow_ed, er);
    if (*out_hot && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;

    if (out_pf->pc && out_pf->ext) {
        nwp_step_scroll_and_sync(ui, tab, out_pf->ext, out_pf->pc, &out_pf->g, er, *out_wrap_w, text_pad_x, lh, dpi, *out_hot);
        out_pf->scroll_y = (i32)(out_pf->ext->word_page_scroll_y + NWP_HALF);
        nwp_draw_desk_and_sheets(ui, tab, &out_pf->g, out_pf->pc, er, out_pf->scroll_y, dpi);
    }
}

static i32 nwp_viewport_collect(NoteApp *app, NoteTab *tab, NoteWordPageFrame *pf, Rect er,
                                i32 wrap_w, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w, b32 wrap,
                                b32 md_wy, b32 do_syn, u8 *syn_buf, u8 *tmp_lbuf, b32 rebuild,
                                VisRowInfo *rows, Str *row_lines,
                                i32 *out_syn_len, i32 *out_vis_max_px) {
    if (!pf || !pf->pc || !pf->ext) return 0;
    if (rebuild) {
        nwp_rebuild_cache(app, tab, pf->pc, &pf->g, wrap_w, lh, fpx, dpi, eff_tab_w, wrap, md_wy, 1);
        pf->total_h = nwp_total_doc_h(&pf->g, pf->pc->page_count);
    }
    i32 n = nwp_collect_vis_rows(app, tab, pf->pc, &pf->g, er, pf->scroll_y,
                                 fpx, dpi, eff_tab_w, wrap,
                                 do_syn, syn_buf, tmp_lbuf, rows, row_lines,
                                 out_syn_len, out_vis_max_px);
    if (n > 0) {
        tab->top_line = rows[0].line_idx;
        tab->top_subrow = rows[0].subrow;
        pf->pc->sync_top_line = tab->top_line;
    }
    return n;
}

