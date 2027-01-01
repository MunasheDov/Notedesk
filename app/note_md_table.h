#pragma once
/* app/note_md_table.h — Inline GFM Markdown Pipe Table Engine & Grid Widget (Pure C11).
 * Included by app/note_md_wysiwyg.h. Zero libc/POSIX headers, Win64 stack safe, zero verify-ui violations. */
#include "app/note_table.h"
#include "app/note_tbl_common.h"

typedef u8 MdTblAlign;
enum { MD_TBL_ALIGN_DEF = 0, MD_TBL_ALIGN_LEFT = 1, MD_TBL_ALIGN_CENTER = 2, MD_TBL_ALIGN_RIGHT = 3 };
static Str md_tbl_strip_list_prefix(Str line, b32 *out_has_chk, b32 *out_chk, isize *out_mark_off);
static i32 md_tbl_apply_row_chk_slot(const NoteTab *tab, i64 start_ln, i64 end_ln, i32 fpx, f32 dpi, i32 *io_card_x, i32 *io_card_w);
static void md_tbl_draw_row_checkbox(SwCanvas *c, const ThemePalette *th, const OS_Input *inp, Str lstr, i32 card_x, i32 row_y, i32 row_h, i32 fpx, f32 dpi, b32 hot);
static b32 md_tbl_try_toggle_row_checkbox(NoteUi *ui, NoteTab *tab, const VisRowInfo *vr, Str lstr, i32 card_x, i32 fpx, f32 dpi, b32 clicked);
static i32 md_tbl_measure_cell_rich(Str txt, OS_FontStyle base_st, i32 fpx, f32 dpi, b32 is_hdr);
static void md_tbl_draw_cell_rich(SwCanvas *c, const ThemePalette *th, Str txt, Str fit_plain, OS_FontStyle base_st, i32 fh, i32 fpx, f32 dpi, Rect cr, Rect clip_r, i32 pad_x, i32 rextra, i32 plain_tx, MdTblAlign al, b32 is_hdr, b32 hot, const OS_Input *inp);
static b32 md_tbl_try_toggle_checkbox(NoteUi *ui, NoteTab *tab, const VisRowInfo *vr, Str lstr, i32 col, i32 ncols, Rect cr, MdTblAlign al, i32 pad_x, i32 fpx, f32 dpi, b32 clicked);
enum {
    MD_TBL_MAX_COLS        = 32,  MD_TBL_SCAN_LIMIT      = 256,
    MD_TBL_CACHE_SLOTS     = 16,  MD_TBL_DPI_BUCKET_M    = 100,
    MD_TBL_FONT_SIG_MUL    = 4096, MD_TBL_WIDTH_SAMPLE_MAX = 64,
    MD_TBL_WIDTH_HEAD_ROWS = 24,   MD_TBL_WIDTH_TAIL_ROWS  = 4,
    MD_TBL_HDR_EXTRA_DP    = 8,   MD_TBL_HDR_EXTRA_MIN   = 4,
    MD_TBL_ROW_EXTRA_DP    = 6,   MD_TBL_ROW_EXTRA_MIN   = 4,
    MD_TBL_SEP_H           = 2,   MD_TBL_CELL_PAD_X_DP   = 8,
    MD_TBL_CELL_PAD_MIN    = 4,   MD_TBL_MIN_COL_W_DP    = 44,
    MD_TBL_MIN_COL_W_MIN   = 28,  MD_TBL_SORT_IND_W_DP   = 14,
    MD_TBL_SORT_IND_MIN    = 10,  MD_TBL_HDR_BLEND_PCT   = 65,
    MD_TBL_HOVER_BLEND_PCT = 45,  MD_TBL_ZEBRA_ALPHA     = 14,
    MD_TBL_KEY_ARENA_KB    = 32,  MD_TBL_ROW_SLACK       = 16,
    MD_TBL_ROW_COL_BYTES   = 4,   MD_TBL_EMPTY_CELL_LEN  = 3,
};

typedef struct {
    b32        used, has_widths, has_chk_info, has_row_chk;
    u64        last_use;
    i64        start_line, end_line;
    i32        ncols, fpx, wrap_w, dpi_bucket, font_sig, total_w;
    MdTblAlign aligns[MD_TBL_MAX_COLS];
    i32        col_widths[MD_TBL_MAX_COLS];
} MdTblCacheSlot;

typedef struct {
    MdTblCacheSlot slots[MD_TBL_CACHE_SLOTS];
    u64            clock, edit_gen;
    const u8      *doc_orig_ptr;
    i64            doc_total_bytes, miss_lines[MD_TBL_CACHE_SLOTS];
    i32            miss_cnt, miss_next;
} MdTblLayoutCache;

typedef struct {
    b32     active, editing, sort_desc;
    i64     tbl_start_line, tbl_end_line, cur_row, last_click_line;
    i32     cur_col, sort_col, last_click_col;
    u64     edit_start_gen;
    f64     last_click_t;
    TextBox edit_box;
} NoteMdTblEdit;

/* ---- Heap State Lifecycle ---- */

static inline NoteMdTblEdit *md_tbl_get_edit(const NoteTab *tab) {
    return tab ? (NoteMdTblEdit *)tab->md_tbl_edit : 0;
}
static inline b32 md_tbl_is_active(const NoteTab *tab) {
    const NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    return (ed && ed->active) ? 1 : 0;
}
static inline b32 md_tbl_is_line_in_active_tbl(const NoteTab *tab, i64 line_idx) {
    const NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    return (ed && ed->active && line_idx >= ed->tbl_start_line && line_idx <= ed->tbl_end_line) ? 1 : 0;
}
static NoteMdTblEdit *md_tbl_ensure_edit(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->md_tbl_edit) {
        NoteMdTblEdit *ed = (NoteMdTblEdit *)os_mem_calloc(1, sizeof(NoteMdTblEdit));
        if (!ed) return 0;
        ed->tbl_start_line = IDX_NONE;
        ed->tbl_end_line = IDX_NONE;
        ed->cur_row = IDX_NONE;
        ed->sort_col = IDX_NONE;
        ed->last_click_line = IDX_NONE;
        ed->last_click_col = IDX_NONE;
        tab->md_tbl_edit = ed;
    }
    return (NoteMdTblEdit *)tab->md_tbl_edit;
}
static inline void md_tbl_deactivate(NoteTab *tab) {
    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (!ed) return;
    ed->active = 0;
    ed->editing = 0;
}

#ifdef NOTE_MD_IMG_IMPL
void note_tab_free_md_tbl_edit(NoteTab *tab) {
    if (!tab || !tab->md_tbl_edit) return;
    os_mem_free(tab->md_tbl_edit);
    tab->md_tbl_edit = 0;
}
#endif

/* ---- GFM Pipe Table Parser & Bounded Block Finder ---- */

static inline b32 md_tbl_is_escaped(Str s, isize idx) {
    isize bs = 0;
    for (isize k = idx - 1; k >= 0 && s.data[k] == '\\'; --k) bs++;
    return (bs & 1) != 0;
}
static Str md_tbl_trim_ws(Str s) {
    isize a = 0;
    isize b = s.len;
    while (a < b && (s.data[a] == ' ' || s.data[a] == '\t' || s.data[a] == '\r')) a++;
    while (b > a && (s.data[b - 1] == ' ' || s.data[b - 1] == '\t' || s.data[b - 1] == '\r')) b--;
    return str_slice(s, a, b);
}
static b32 md_tbl_strip_outer_pipes(Str line, Str *out_inner) {
    Str s = md_tbl_trim_ws(md_tbl_strip_list_prefix(line, 0, 0, 0));
    if (s.len <= 1) return 0;
    b32 has_pipe = 0;
    for (isize i = 0; i < s.len && !has_pipe; ++i) {
        if (s.data[i] == '|' && !md_tbl_is_escaped(s, i)) has_pipe = 1;
    }
    if (!has_pipe) return 0;
    if (s.data[0] == '|') s = str_slice(s, 1, s.len);
    if (s.len > 0 && s.data[s.len - 1] == '|' && !md_tbl_is_escaped(s, s.len - 1)) {
        s = str_slice(s, 0, s.len - 1);
    }
    *out_inner = s;
    return 1;
}
static i32 md_tbl_parse_pipe_row_ex(Str line, Str *out_cells, MdTblCellSpan *out_spans, i32 max_cells) {
    Str s = STR_EMPTY;
    if (!md_tbl_strip_outer_pipes(line, &s)) return 0;
    isize base_off = (s.data && line.data) ? (isize)(s.data - line.data) : 0;
    i32 count = 0;
    isize seg0 = 0;
    for (isize i = 0; i <= s.len; ++i) {
        if (i < s.len && !(s.data[i] == '|' && !md_tbl_is_escaped(s, i))) continue;
        if (count < max_cells && (out_cells || out_spans)) {
            Str trimmed = md_tbl_trim_ws(str_slice(s, seg0, i));
            if (out_cells) out_cells[count] = trimmed;
            if (out_spans) {
                i32 rs = (trimmed.len > 0 && trimmed.data && line.data)
                             ? (i32)(trimmed.data - line.data) : (i32)(base_off + seg0);
                out_spans[count] = (MdTblCellSpan){ trimmed, rs, rs + (i32)trimmed.len };
            }
        }
        count++;
        seg0 = i + 1;
        if (count >= MD_TBL_MAX_COLS) break;
    }
    return count;
}
static inline i32 md_tbl_parse_pipe_row_spans(Str line, MdTblCellSpan *out, i32 max_cells) {
    return md_tbl_parse_pipe_row_ex(line, 0, out, max_cells);
}
static inline i32 md_tbl_parse_pipe_row(Str line, Str *out_cells, i32 max_cells) {
    return md_tbl_parse_pipe_row_ex(line, out_cells, 0, max_cells);
}
static b32 md_tbl_is_sep_line(Str line, MdTblAlign *out_aligns, i32 max_cols, i32 *out_ncols) {
    if (out_ncols) *out_ncols = 0;
    Str s = STR_EMPTY;
    if (!md_tbl_strip_outer_pipes(line, &s)) return 0;
    i32 ncols = 0;
    isize seg0 = 0;
    for (isize i = 0; i <= s.len; ++i) {
        if (i < s.len && s.data[i] != '|') continue;
        Str cell = md_tbl_trim_ws(str_slice(s, seg0, i));
        if (cell.len <= 0) return 0;
        b32 lc = (cell.data[0] == ':');
        b32 rc = (cell.len > 1 && cell.data[cell.len - 1] == ':');
        isize d0 = lc ? 1 : 0;
        isize d1 = rc ? (cell.len - 1) : cell.len;
        if (d1 <= d0) return 0;
        for (isize k = d0; k < d1; ++k) {
            if (cell.data[k] != '-') return 0;
        }
        MdTblAlign al = (lc && rc) ? MD_TBL_ALIGN_CENTER : (lc ? MD_TBL_ALIGN_LEFT : (rc ? MD_TBL_ALIGN_RIGHT : MD_TBL_ALIGN_DEF));
        if (out_aligns && ncols < max_cols) out_aligns[ncols] = al;
        ncols++;
        if (ncols > MD_TBL_MAX_COLS) return 0;
        seg0 = i + 1;
    }
    if (ncols <= 0) return 0;
    if (out_ncols) *out_ncols = ncols;
    return 1;
}
static b32 md_tbl_header_matches_sep(const NoteDoc *doc, i64 hdr_ln, i32 sep_cols, u8 *lbuf) {
    if (hdr_ln < 0) return 0;
    Str hline = str_make(lbuf, (isize)doc_read_line(doc, hdr_ln, lbuf, NOTE_LINE_READ_CAP, 0, 0));
    return !md_tbl_is_sep_line(hline, 0, 0, 0) && md_tbl_parse_pipe_row(hline, 0, MD_TBL_MAX_COLS) == sep_cols;
}
static inline void md_tbl_store_block_out(i64 start_ln, i64 end_ln, i32 ncols, const MdTblAlign *aligns,
                                          i64 *out_start, i64 *out_end, MdTblAlign *out_aligns, i32 *out_ncols) {
    if (out_start) *out_start = start_ln;
    if (out_end) *out_end = end_ln;
    if (out_ncols) *out_ncols = ncols;
    if (out_aligns && aligns) mem_copy(out_aligns, aligns, (usize)ncols * sizeof(MdTblAlign));
}

static b32 md_tbl_find_block(const NoteDoc *doc, i64 line_idx, i64 *out_start, i64 *out_end,
                             MdTblAlign *out_aligns, i32 *out_ncols) {
    if (!doc || line_idx < 0) return 0;
    i64 total = doc_total_lines(doc);
    if (line_idx >= total) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    Str cur_s = str_make(lbuf, (isize)doc_read_line(doc, line_idx, lbuf, NOTE_LINE_READ_CAP, 0, 0));
    if (md_tbl_parse_pipe_row(cur_s, 0, MD_TBL_MAX_COLS) <= 0) {
        scratch_end(scratch);
        return 0;
    }
    i64 sep_ln = IDX_NONE;
    i32 ncols = 0;
    MdTblAlign aligns[MD_TBL_MAX_COLS];
    mem_zero(aligns, sizeof(aligns));
    if (md_tbl_is_sep_line(cur_s, aligns, MD_TBL_MAX_COLS, &ncols)) {
        if (md_tbl_header_matches_sep(doc, line_idx - 1, ncols, lbuf)) sep_ln = line_idx;
    } else if (line_idx + 1 < total) {
        Str ns = str_make(lbuf, (isize)doc_read_line(doc, line_idx + 1, lbuf, NOTE_LINE_READ_CAP, 0, 0));
        if (md_tbl_is_sep_line(ns, aligns, MD_TBL_MAX_COLS, &ncols) &&
            md_tbl_header_matches_sep(doc, line_idx, ncols, lbuf)) {
            sep_ln = line_idx + 1;
        }
    }
    if (sep_ln == IDX_NONE) {
        i64 lo = i64_max(1, line_idx - (i64)MD_TBL_SCAN_LIMIT);
        for (i64 r = line_idx - 1; r >= lo; --r) {
            Str rs = str_make(lbuf, (isize)doc_read_line(doc, r, lbuf, NOTE_LINE_READ_CAP, 0, 0));
            if (md_tbl_is_sep_line(rs, aligns, MD_TBL_MAX_COLS, &ncols)) {
                if (md_tbl_header_matches_sep(doc, r - 1, ncols, lbuf)) sep_ln = r;
                break;
            }
            if (md_tbl_parse_pipe_row(rs, 0, MD_TBL_MAX_COLS) <= 0) break;
        }
    }
    if (sep_ln == IDX_NONE || sep_ln < 1 || ncols <= 0) {
        scratch_end(scratch);
        return 0;
    }
    i64 start_ln = sep_ln - 1;
    i64 end_ln = sep_ln;
    i64 hi = i64_min(total - 1, sep_ln + (i64)MD_TBL_SCAN_LIMIT);
    for (i64 r = sep_ln + 1; r <= hi; ++r) {
        Str rs = str_make(lbuf, (isize)doc_read_line(doc, r, lbuf, NOTE_LINE_READ_CAP, 0, 0));
        if (md_tbl_parse_pipe_row(rs, 0, MD_TBL_MAX_COLS) <= 0 || md_tbl_is_sep_line(rs, 0, 0, 0)) break;
        end_ln = r;
    }
    scratch_end(scratch);
    if (line_idx < start_ln || line_idx > end_ln) return 0;
    md_tbl_store_block_out(start_ln, end_ln, ncols, aligns, out_start, out_end, out_aligns, out_ncols);
    return 1;
}

/* ---- Cell Text Unescaping, UTF-8 Cleaning & Column Sizing ---- */

static Str md_tbl_unescape_clean(Arena *a, Str raw) {
    raw = md_tbl_trim_ws(raw);
    if (!a || raw.len <= 0) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, raw.len + 1);
    isize n = 0;
    for (isize i = 0; i < raw.len;) {
        u8 b = raw.data[i];
        if (b == '\\' && i + 1 < raw.len && raw.data[i + 1] == '|') {
            dst[n++] = '|';
            i += 2;
        } else if (b < NE_ASCII_CTRL_MAX || b == NE_ASCII_DEL) {
            dst[n++] = ' ';
            i++;
        } else if (b >= UTF8_ASCII_LIMIT) {
            i32 step = editor_utf8_strict_len(raw.data + i, raw.data + raw.len, 0);
            if (step <= 0) {
                dst[n++] = '?';
                i++;
            } else {
                mem_copy(dst + n, raw.data + i, (usize)step);
                n += step;
                i += step;
            }
        } else {
            dst[n++] = b;
            i++;
        }
    }
    dst[n] = 0;
    return str_make(dst, n);
}

static inline i32 md_tbl_dpi_bucket(f32 dpi) {
    return (i32)(dpi * (f32)MD_TBL_DPI_BUCKET_M + MD_HALF_F32);
}

static MdTblLayoutCache *md_tbl_ensure_cache(const NoteTab *tab) {
    if (!tab) return 0;
    NoteTab *mtab = (NoteTab *)tab;
    MdTblLayoutCache *c = (MdTblLayoutCache *)mtab->md_tbl_cache;
    if (!c) {
        c = (MdTblLayoutCache *)os_mem_calloc(1, sizeof(MdTblLayoutCache));
        if (!c) return 0;
        mtab->md_tbl_cache = c;
    }
    if (c->edit_gen != tab->doc.edit_gen ||
        c->doc_orig_ptr != tab->doc.orig_map.data ||
        c->doc_total_bytes != tab->doc.total_bytes) {
        mem_zero(c->slots, sizeof(c->slots));
        c->edit_gen = tab->doc.edit_gen;
        c->doc_orig_ptr = tab->doc.orig_map.data;
        c->doc_total_bytes = tab->doc.total_bytes;
        c->miss_cnt = c->miss_next = 0;
    }
    return c;
}

static b32 md_tbl_find_block_cached(const NoteTab *tab, i64 line_idx, i64 *out_start, i64 *out_end,
                                    MdTblAlign *out_aligns, i32 *out_ncols) {
    if (!tab) return 0;
    MdTblLayoutCache *c = md_tbl_ensure_cache(tab);
    for (i32 mi = 0; c && mi < c->miss_cnt; ++mi) if (c->miss_lines[mi] == line_idx) return 0;
    for (i32 i = 0; c && i < MD_TBL_CACHE_SLOTS; ++i) {
        MdTblCacheSlot *s = &c->slots[i];
        if (s->used && line_idx >= s->start_line && line_idx <= s->end_line) {
            s->last_use = ++c->clock;
            md_tbl_store_block_out(s->start_line, s->end_line, s->ncols, s->aligns, out_start, out_end, out_aligns, out_ncols);
            return 1;
        }
    }
    i64 start_ln = 0, end_ln = 0;
    i32 ncols = 0;
    MdTblAlign aligns[MD_TBL_MAX_COLS];
    mem_zero(aligns, sizeof(aligns));
    if (!md_tbl_find_block(&tab->doc, line_idx, &start_ln, &end_ln, aligns, &ncols)) {
        if (c) {
            c->miss_lines[c->miss_next] = line_idx;
            c->miss_next = (c->miss_next + 1) % MD_TBL_CACHE_SLOTS;
            if (c->miss_cnt < MD_TBL_CACHE_SLOTS) c->miss_cnt++;
        }
        return 0;
    }
    if (c) {
        MdTblCacheSlot *dst = 0, *empty = 0, *oldest = &c->slots[0];
        for (i32 i = 0; i < MD_TBL_CACHE_SLOTS; ++i) {
            MdTblCacheSlot *s = &c->slots[i];
            if (!s->used) {
                if (!empty) empty = s;
            } else if (!dst && s->start_line == start_ln) {
                dst = s;
            } else if (s->last_use < oldest->last_use) {
                oldest = s;
            }
        }
        if (!dst) dst = empty ? empty : oldest;
        mem_zero(dst, sizeof(*dst));
        dst->used = 1;
        dst->start_line = start_ln;
        dst->end_line = end_ln;
        dst->ncols = ncols;
        dst->last_use = ++c->clock;
        mem_copy(dst->aligns, aligns, (usize)ncols * sizeof(MdTblAlign));
    }
    md_tbl_store_block_out(start_ln, end_ln, ncols, aligns, out_start, out_end, out_aligns, out_ncols);
    return 1;
}

static i32 md_tbl_compute_col_widths(const NoteDoc *doc, i64 start_ln, i64 end_ln,
                                     i32 ncols, i32 card_w, i32 fpx, f32 dpi, i32 *out_widths) {
    ncols = i32_clamp(1, ncols, MD_TBL_MAX_COLS);
    i32 pad_x = ui_sc(dpi, (f32)MD_TBL_CELL_PAD_X_DP, MD_TBL_CELL_PAD_MIN);
    i32 sort_w = ui_sc(dpi, (f32)MD_TBL_SORT_IND_W_DP, MD_TBL_SORT_IND_MIN);
    i32 min_w = ui_sc(dpi, (f32)MD_TBL_MIN_COL_W_DP, MD_TBL_MIN_COL_W_MIN);
    for (i32 c = 0; c < ncols; ++c) out_widths[c] = min_w;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    Str *cells = arena_push_raw(scratch.arena, Str, MD_TBL_MAX_COLS);
    i64 nrows = end_ln - start_ln + 1;
    i64 step = (nrows > MD_TBL_WIDTH_SAMPLE_MAX) ? ((nrows + MD_TBL_WIDTH_SAMPLE_MAX - 1) / MD_TBL_WIDTH_SAMPLE_MAX) : 1;
    for (i64 r = start_ln; r <= end_ln; ++r) {
        if (r == start_ln + 1) continue;
        if (step > 1 && r > start_ln + MD_TBL_WIDTH_HEAD_ROWS && r < end_ln - MD_TBL_WIDTH_TAIL_ROWS && ((r - start_ln) % step) != 0) continue;
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        i32 nc = md_tbl_parse_pipe_row(str_make(lbuf, (isize)doc_read_line(doc, r, lbuf, NOTE_LINE_READ_CAP, 0, 0)),
                                       cells, ncols);
        b32 is_hdr = (r == start_ln);
        for (i32 c = 0; c < nc && c < ncols; ++c) {
            Str txt = md_tbl_unescape_clean(scratch.arena, cells[c]);
            if (txt.len <= 0) continue;
            OS_FontStyle st = is_hdr ? OS_FONT_BOLD
                                     : (note_tbl_str_is_numeric(txt, 0) ? OS_FONT_MONO : OS_FONT_REGULAR);
            i32 w = md_tbl_measure_cell_rich(txt, st, fpx, dpi, is_hdr) + pad_x * 2 + (is_hdr ? sort_w : 0);
            if (w > out_widths[c]) out_widths[c] = w;
        }
        arena_temp_end(rt);
    }
    scratch_end(scratch);

    i32 total_w = 0;
    for (i32 c = 0; c < ncols; ++c) total_w += out_widths[c];
    if (card_w > 0 && total_w > card_w) {
        i32 floor_w = i32_min(min_w, i32_max(1, card_w / ncols));
        i32 sum = 0;
        for (i32 c = 0; c < ncols; ++c) {
            out_widths[c] = i32_max(floor_w, (i32)(((i64)out_widths[c] * (i64)card_w) / (i64)total_w));
            sum += out_widths[c];
        }
        while (sum > card_w) {
            i32 best = 0;
            for (i32 c = 1; c < ncols; ++c) {
                if (out_widths[c] > out_widths[best]) best = c;
            }
            if (out_widths[best] <= 1) break;
            out_widths[best]--;
            sum--;
        }
        if (sum < card_w) {
            out_widths[ncols - 1] += (card_w - sum);
            sum = card_w;
        }
        return sum;
    }
    return total_w;
}

static i32 md_tbl_compute_col_widths_cached(const NoteTab *tab, i64 start_ln, i64 end_ln,
                                            i32 ncols, i32 card_w, i32 fpx, f32 dpi, i32 *out_widths) {
    ncols = i32_clamp(1, ncols, MD_TBL_MAX_COLS);
    MdTblLayoutCache *c = md_tbl_ensure_cache(tab);
    i32 db = md_tbl_dpi_bucket(dpi);
    i32 fsig = os_text_width(OS_FONT_REGULAR, fpx, STR("Mg")) +
               os_text_width(OS_FONT_MONO, fpx, STR("0")) * MD_TBL_FONT_SIG_MUL;
    MdTblCacheSlot *match = 0;
    if (c) {
        for (i32 i = 0; i < MD_TBL_CACHE_SLOTS; ++i) {
            MdTblCacheSlot *s = &c->slots[i];
            if (!s->used || s->start_line != start_ln || s->end_line != end_ln || s->ncols != ncols) continue;
            match = s;
            if (s->has_widths && s->fpx == fpx && s->wrap_w == card_w &&
                s->dpi_bucket == db && s->font_sig == fsig) {
                s->last_use = ++c->clock;
                mem_copy(out_widths, s->col_widths, (usize)ncols * sizeof(i32));
                return s->total_w;
            }
            break;
        }
    }
    i32 total_w = md_tbl_compute_col_widths(&tab->doc, start_ln, end_ln, ncols, card_w, fpx, dpi, out_widths);
    if (match) {
        match->has_widths = 1;
        match->fpx = fpx;
        match->wrap_w = card_w;
        match->dpi_bucket = db;
        match->font_sig = fsig;
        match->total_w = total_w;
        match->last_use = ++c->clock;
        mem_copy(match->col_widths, out_widths, (usize)ncols * sizeof(i32));
    }
    return total_w;
}

/* ---- Classification & Undoable GFM Mutations ---- */

static b32 md_tbl_classify_line(const NoteTab *tab, i64 line_idx, Str line,
                                b32 is_active, i32 lh, f32 dpi, MdLineInfo *out_info) {
    if (!tab || !out_info || (is_active && !md_tbl_is_line_in_active_tbl(tab, line_idx))) return 0;
    if (md_tbl_parse_pipe_row(line, 0, MD_TBL_MAX_COLS) <= 0) return 0;
    i64 start_ln = 0, end_ln = 0;
    if (!md_tbl_find_block_cached(tab, line_idx, &start_ln, &end_ln, 0, 0)) return 0;
    if (line_idx == start_ln) {
        out_info->kind = MD_ROW_TABLE_HDR;
        out_info->row_h = lh + ui_sc(dpi, (f32)MD_TBL_HDR_EXTRA_DP, MD_TBL_HDR_EXTRA_MIN);
    } else if (line_idx == start_ln + 1) {
        out_info->kind = MD_ROW_TABLE_SEP;
        out_info->row_h = MD_TBL_SEP_H;
    } else {
        out_info->kind = MD_ROW_TABLE_ROW;
        out_info->row_h = lh + ui_sc(dpi, (f32)MD_TBL_ROW_EXTRA_DP, MD_TBL_ROW_EXTRA_MIN);
    }
    return 1;
}

static void md_tbl_after_mut(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed, b32 clear_sort, f64 now_sec) {
    if (ed && clear_sort) ed->sort_col = IDX_NONE;
    note_tbl_common_after_mut_chrome(app, tab, now_sec);
}

static void md_tbl_push_escaped_cell(NoteTblBuf *out, Str val) {
    Str t = md_tbl_trim_ws(val);
    for (isize i = 0; i < t.len && !out->failed; ++i) {
        u8 b = t.data[i];
        if (b == '|') {
            note_tbl_buf_push_byte(out, '\\');
            note_tbl_buf_push_byte(out, '|');
        } else {
            note_tbl_buf_push_byte(out, (b == '\r' || b == '\n') ? (u8)' ' : b);
        }
    }
}

static b32 md_tbl_set_cell(NoteDoc *doc, i64 line_idx, i32 col, i32 ncols, Str new_val, f64 now_sec) {
    if (!doc || line_idx < 0 || line_idx >= doc_total_lines(doc) || col < 0 || col >= MD_TBL_MAX_COLS) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    i64 lstart = 0, lend = 0;
    Str line = note_tbl_read_line_arena(scratch.arena, doc, line_idx, &lstart, &lend);
    Str *cells = arena_push_raw(scratch.arena, Str, MD_TBL_MAX_COLS);
    i32 old_nc = md_tbl_parse_pipe_row(line, cells, MD_TBL_MAX_COLS);
    i32 out_nc = i32_min(MD_TBL_MAX_COLS, i32_max(ncols, i32_max(old_nc, col + 1)));

    Str rest = md_tbl_strip_list_prefix(line, 0, 0, 0);
    isize pfx_len = (rest.data && line.data && rest.data > line.data) ? (isize)(rest.data - line.data) : 0;
    NoteTblBuf out = note_tbl_buf_init((i64)line.len + (i64)new_val.len + (i64)MD_TBL_ROW_SLACK);
    if (pfx_len > 0) note_tbl_buf_push(&out, line.data, (i64)pfx_len);
    note_tbl_buf_push_byte(&out, '|');
    for (i32 c = 0; c < out_nc && !out.failed; ++c) {
        note_tbl_buf_push_byte(&out, ' ');
        if (c == col) md_tbl_push_escaped_cell(&out, new_val);
        else if (c < old_nc && cells[c].len > 0) note_tbl_buf_push(&out, cells[c].data, (i64)cells[c].len);
        note_tbl_buf_push(&out, (const u8 *)" |", 2);
    }
    b32 same = (!out.failed && out.len == lend - lstart && (out.len == 0 || mem_eq(out.data, line.data, (usize)out.len)));
    b32 ok = same ? 0 : (!out.failed && note_tbl_replace_span(doc, lstart, lend - lstart, out.data, out.len, now_sec));
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    return ok;
}

static b32 md_tbl_append_empty_row(NoteDoc *doc, i64 after_line, i32 ncols, f64 now_sec) {
    if (!doc || after_line < 0 || after_line >= doc_total_lines(doc)) return 0;
    ncols = i32_clamp(1, ncols, MD_TBL_MAX_COLS);
    i64 lend = 0;
    doc_line_bounds(doc, after_line, 0, &lend, 0);
    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    NoteTblBuf out = note_tbl_buf_init((i64)ncols * MD_TBL_ROW_COL_BYTES + MD_TBL_ROW_SLACK);
    note_tbl_buf_push(&out, eol_b, eol_len);
    note_tbl_buf_push_byte(&out, '|');
    for (i32 c = 0; c < ncols && !out.failed; ++c) {
        note_tbl_buf_push(&out, (const u8 *)"  |", MD_TBL_EMPTY_CELL_LEN);
    }
    b32 ok = !out.failed && note_tbl_replace_span(doc, lend, 0, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    return ok;
}

static b32 md_tbl_sort_block(NoteDoc *doc, i64 start_ln, i64 end_ln, i32 col, b32 desc, f64 now_sec) {
    i64 first_data = start_ln + 2;
    if (!doc || col < 0 || col >= MD_TBL_MAX_COLS || first_data > end_ln) return 0;
    isize count = (isize)(end_ln - first_data + 1);
    if (count <= 1) return 0;
    i64 span_s = 0, span_e = 0;
    doc_line_bounds(doc, first_data, &span_s, 0, 0);
    doc_line_bounds(doc, end_ln, 0, &span_e, 0);
    i64 span_len = span_e - span_s;
    if (span_len <= 0 || span_len > (i64)NOTE_TBL_SORT_MAX_BYTES) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *src = (u8 *)os_mem_alloc((usize)span_len);
    NoteTblSortRow *rows = (NoteTblSortRow *)os_mem_alloc((usize)count * 2 * sizeof(NoteTblSortRow));
    if (!src || !rows) {
        os_mem_free(src);
        os_mem_free(rows);
        scratch_end(scratch);
        return 0;
    }
    i64 got = doc_read_bytes(doc, span_s, src, span_len);
    Arena key_arena = arena_create(KB(MD_TBL_KEY_ARENA_KB));
    Str *cells = arena_push_raw(scratch.arena, Str, MD_TBL_MAX_COLS);
    i64 pos = 0;
    isize actual = 0;
    for (isize i = 0; i < count && pos <= got; ++i) {
        Str ln = note_tbl_next_line(src, got, &pos);
        i32 nc = md_tbl_parse_pipe_row(ln, cells, MD_TBL_MAX_COLS);
        Str key = (col < nc) ? md_tbl_unescape_clean(&key_arena, cells[col]) : STR_EMPTY;
        f64 nv = 0.0;
        b32 empty = (key.len <= 0);
        b32 is_num = !empty && note_tbl_str_is_numeric(key, &nv);
        NoteTblSortRow sr = { ln, key, nv, is_num, empty, i };
        rows[actual++] = sr;
    }
    note_tbl_merge_sort_rows(rows, rows + count, actual, desc);

    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    NoteTblBuf out = note_tbl_buf_init(span_len + (i64)actual);
    for (isize i = 0; i < actual && !out.failed; ++i) {
        if (i > 0) note_tbl_buf_push(&out, eol_b, eol_len);
        note_tbl_buf_push(&out, rows[i].line.data, (i64)rows[i].line.len);
    }
    b32 same = (!out.failed && out.len == span_len && mem_eq(out.data, src, (usize)span_len));
    b32 ok = same ? 0 : (!out.failed && note_tbl_replace_span(doc, span_s, span_len, out.data, out.len, now_sec));
    note_tbl_buf_free(&out);
    arena_destroy(&key_arena);
    os_mem_free(rows);
    os_mem_free(src);
    scratch_end(scratch);
    return ok;
}

/* ---- In-Cell Editing Helpers ---- */

static Str md_tbl_read_cell_clean(Arena *a, const NoteDoc *doc, i64 line_idx, i32 col) {
    u8 *lbuf = arena_push_raw(a, u8, NOTE_LINE_READ_CAP);
    Str *cells = arena_push_raw(a, Str, MD_TBL_MAX_COLS);
    i32 nc = md_tbl_parse_pipe_row(str_make(lbuf, (isize)doc_read_line(doc, line_idx, lbuf, NOTE_LINE_READ_CAP, 0, 0)),
                                   cells, MD_TBL_MAX_COLS);
    return (col >= 0 && col < nc) ? md_tbl_unescape_clean(a, cells[col]) : STR_EMPTY;
}

static void md_tbl_begin_edit(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed,
                              i64 line_idx, i32 col, Str replace_text, b32 use_replace) {
    ed->editing = 1;
    ed->edit_start_gen = tab->doc.edit_gen;
    ed->cur_row = line_idx;
    ed->cur_col = col;
    if (use_replace) {
        textbox_set(&ed->edit_box, replace_text);
    } else {
        ArenaTemp scratch = scratch_begin(0, 0);
        textbox_set(&ed->edit_box, md_tbl_read_cell_clean(scratch.arena, &tab->doc, line_idx, col));
        scratch_end(scratch);
    }
    app->caret_blink_epoch = app->last_time_sec;
    app->caret_visible = 1;
}

static b32 md_tbl_commit_edit(NoteApp *app, NoteTab *tab, f64 now_sec) {
    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (!ed || !ed->editing) return 0;
    ed->editing = 0;
    if (ed->edit_start_gen != tab->doc.edit_gen) return 0;
    i32 ncols = 0;
    if (!md_tbl_find_block_cached(tab, ed->cur_row, 0, 0, 0, &ncols)) return 0;
    b32 changed = md_tbl_set_cell(&tab->doc, ed->cur_row, ed->cur_col, ncols, textbox_str(&ed->edit_box), now_sec);
    if (changed) md_tbl_after_mut(app, tab, ed, 1, now_sec);
    return changed;
}

static void md_tbl_commit_and_exit(NoteApp *app, NoteTab *tab, f64 now_sec) {
    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (!ed || !ed->active) return;
    if (ed->editing) (void)md_tbl_commit_edit(app, tab, now_sec);
    ed->active = 0;
    ed->editing = 0;
    app->fast_paint.valid = 0;
}

/* ---- Grid Visual Rendering ---- */

static i32 md_tbl_aligned_x(Rect cr, i32 pad_x, i32 right_extra, i32 tw, MdTblAlign al) {
    i32 avail = i32_max(0, cr.w - pad_x * 2 - right_extra);
    if (al == MD_TBL_ALIGN_RIGHT) return cr.x + cr.w - pad_x - right_extra - tw;
    if (al == MD_TBL_ALIGN_CENTER) return cr.x + pad_x + (avail - tw) / 2;
    return cr.x + pad_x;
}

static i32 md_tbl_draw_row(NoteUi *ui, const NoteTab *tab, const VisRowInfo *vr, Str lstr,
                           Rect text_r, i32 card_x, i32 card_w, i32 fpx, f32 dpi, b32 hot,
                           Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i64 start_ln = 0, end_ln = 0;
    i32 ncols = 0;
    MdTblAlign aligns[MD_TBL_MAX_COLS];
    if (!md_tbl_find_block_cached(tab, vr->line_idx, &start_ln, &end_ln, aligns, &ncols)) return card_x;

    i32 chk_slot = md_tbl_apply_row_chk_slot(tab, start_ln, end_ln, fpx, dpi, &card_x, &card_w);
    i32 col_w[MD_TBL_MAX_COLS];
    i32 tbl_w = md_tbl_compute_col_widths_cached(tab, start_ln, end_ln, ncols, card_w, fpx, dpi, col_w);
    if (vr->md_kind == MD_ROW_TABLE_SEP) {
        Rect sep_r = rect_make(card_x, vr->y, tbl_w, vr->row_h);
        draw_rect_fill(c, sep_r, th->bar_border);
        (void)ovl_draw_line_tint_rect(app, c, th, vr->line_idx, sep_r, dpi, 0, 0);
        return card_x + tbl_w;
    }
    if (chk_slot > 0 && vr->md_kind == MD_ROW_TABLE_ROW) md_tbl_draw_row_checkbox(c, th, ui->f.inp, lstr, card_x - chk_slot, vr->y, vr->row_h, fpx, dpi, hot);

    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (ed && ed->editing && ed->edit_start_gen != tab->doc.edit_gen) ed->editing = 0;
    b32 tbl_act = (ed && ed->active && ed->tbl_start_line == start_ln) ? 1 : 0;
    b32 is_hdr = (vr->md_kind == MD_ROW_TABLE_HDR);
    i32 pad_x = ui_sc(dpi, (f32)MD_TBL_CELL_PAD_X_DP, MD_TBL_CELL_PAD_MIN);
    i32 sort_w = ui_sc(dpi, (f32)MD_TBL_SORT_IND_W_DP, MD_TBL_SORT_IND_MIN);
    Color hdr_bg = md_blend_color(th->bg, th->bar_bg, MD_TBL_HDR_BLEND_PCT);
    Color hdr_hot = md_blend_color(hdr_bg, th->hover_bg, MD_TBL_HOVER_BLEND_PCT);
    if (!is_hdr && (((vr->line_idx - (start_ln + 2)) & 1) != 0)) {
        draw_rect_fill(c, rect_make(card_x, vr->y, tbl_w, vr->row_h),
                       rgba(th->text.r, th->text.g, th->text.b, MD_TBL_ZEBRA_ALPHA));
    }

    MdTblCellSpan *spans = arena_push_raw(&app->frame, MdTblCellSpan, MD_TBL_MAX_COLS);
    i32 nc = md_tbl_parse_pipe_row_spans(lstr, spans, ncols);
    i32 fh_bold = os_font_metrics(OS_FONT_BOLD, fpx).line_height;
    i32 fh_reg = os_font_metrics(OS_FONT_REGULAR, fpx).line_height;
    i32 fh_mono = os_font_metrics(OS_FONT_MONO, fpx).line_height;
    i32 cx = card_x;

    for (i32 col = 0; col < ncols; ++col) {
        Rect cr = rect_make(cx, vr->y, col_w[col], vr->row_h);
        cx += col_w[col];
        b32 is_cur = tbl_act && ed->cur_row == vr->line_idx && ed->cur_col == col;
        b32 is_sorted = is_hdr && tbl_act && ed->sort_col == col;
        if (is_hdr) {
            b32 chot = hot && ui_region_contains(cr, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
            draw_rect_fill(c, cr, chot ? hdr_hot : hdr_bg);
            draw_rect_fill(c, rect_make(cr.x, cr.y, cr.w, 1), th->bar_border);
        } else {
            draw_rect_fill(c, rect_make(cr.x, cr.y + cr.h - 1, cr.w, 1), th->bar_border);
        }
        if (col == 0) draw_rect_fill(c, rect_make(cr.x, cr.y, 1, cr.h), th->bar_border);
        draw_rect_fill(c, rect_make(cr.x + cr.w - 1, cr.y, 1, cr.h), th->bar_border);
        if (is_cur) note_tbl_common_set_caret_anchor(app, text_r, cr);
        if (is_cur && ed->editing) {
            note_tbl_common_draw_cell_editor(app, c, th, ui->f.inp, &ed->edit_box, cr, text_r, OS_FONT_REGULAR, fpx, dpi);
            continue;
        }
        Str txt = (col < nc) ? md_tbl_unescape_clean(&app->frame, spans[col].raw) : STR_EMPTY;
        b32 is_num = !is_hdr && txt.len > 0 && note_tbl_str_is_numeric(txt, 0);
        OS_FontStyle st = is_hdr ? OS_FONT_BOLD : (is_num ? OS_FONT_MONO : OS_FONT_REGULAR);
        i32 fh = is_hdr ? fh_bold : (is_num ? fh_mono : fh_reg);
        i32 rextra = is_sorted ? sort_w : 0;
        Str fit = (txt.len > 0)
                      ? note_tbl_common_fit_cell(&app->frame, st, fpx, txt, i32_max(0, cr.w - pad_x * 2 - rextra))
                      : STR_EMPTY;
        MdTblAlign al = (!is_hdr && aligns[col] == MD_TBL_ALIGN_DEF && is_num) ? MD_TBL_ALIGN_RIGHT : aligns[col];
        i32 tx = md_tbl_aligned_x(cr, pad_x, rextra, (fit.len > 0) ? os_text_width(st, fpx, fit) : 0, al);
        Rect clip_r = rect_intersect(text_r, rect_pad(cr, 1));
        md_hl_md_tbl_cell(app, c, th, vr, spans, nc, ncols, col, txt, fit, st, fpx, dpi,
                          tx, cr, clip_r, find_q, sel_lo, sel_hi, has_sel);
        md_tbl_draw_cell_rich(c, th, txt, fit, st, fh, fpx, dpi, cr, clip_r, pad_x, rextra, tx, al, is_hdr, hot, ui->f.inp);
        if (is_sorted && cr.w > sort_w + pad_x) {
            note_tbl_common_draw_sort_tri(c, cr.x + cr.w - sort_w / 2 - pad_x / 2, cr.y + cr.h / 2, ed->sort_desc, th->accent_bg);
        }
        if (is_cur) draw_rect_outline(c, cr, th->accent_bg, NTBL_CMN_SEL_BORDER_W);
    }
    return card_x + tbl_w;
}

/* ---- Interactive Mouse & Keyboard Handlers ---- */

static b32 md_tbl_handle_mouse(NoteUi *ui, NoteTab *tab, const VisRowInfo *vr, Str lstr,
                               i32 card_x, i32 card_w, i32 fpx, f32 dpi, b32 clicked) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    i64 start_ln = 0, end_ln = 0;
    i32 ncols = 0;
    MdTblAlign aligns[MD_TBL_MAX_COLS];
    mem_zero(aligns, sizeof(aligns));
    if (!md_tbl_find_block_cached(tab, vr->line_idx, &start_ln, &end_ln, aligns, &ncols)) return 0;

    i32 chk_slot = md_tbl_apply_row_chk_slot(tab, start_ln, end_ln, fpx, dpi, &card_x, &card_w);
    if (chk_slot > 0 && md_tbl_try_toggle_row_checkbox(ui, tab, vr, lstr, card_x - chk_slot, fpx, dpi, clicked)) return 1;
    i32 col_w[MD_TBL_MAX_COLS];
    (void)md_tbl_compute_col_widths_cached(tab, start_ln, end_ln, ncols, card_w, fpx, dpi, col_w);
    i32 cell_x = card_x;
    i32 hc = note_tbl_common_hit_col(col_w, ncols, card_x, inp->mouse_x, &cell_x);
    if (hc == IDX_NONE) {
        if (clicked && md_tbl_is_active(tab)) md_tbl_commit_and_exit(app, tab, ui->now_sec);
        return 0;
    }
    if (vr->md_kind == MD_ROW_TABLE_SEP) return clicked ? 1 : 0;

    NoteMdTblEdit *ed_cur = md_tbl_get_edit(tab);
    b32 on_edit = (ed_cur && ed_cur->active && ed_cur->editing &&
                   ed_cur->cur_row == vr->line_idx && ed_cur->cur_col == hc);
    if (!on_edit && vr->md_kind == MD_ROW_TABLE_ROW) {
        Rect cell_r = rect_make(cell_x, vr->y, col_w[hc], vr->row_h);
        i32 cpad_x = ui_sc(dpi, (f32)MD_TBL_CELL_PAD_X_DP, MD_TBL_CELL_PAD_MIN);
        if (md_tbl_try_toggle_checkbox(ui, tab, vr, lstr, hc, ncols, cell_r, aligns[hc], cpad_x, fpx, dpi, clicked)) {
            return 1;
        }
    }
    if (ui->f.cursor) {
        *ui->f.cursor = on_edit ? OS_CURSOR_IBEAM : ((vr->md_kind == MD_ROW_TABLE_HDR) ? OS_CURSOR_HAND : OS_CURSOR_ARROW);
    }
    if (!clicked) return 0;
    if (inp->ime_active) os_window_ime_commit();

    note_app_close_popover(app, 1);
    app->focus = FOCUS_EDITOR;
    tab->selecting_text = 0;
    tab->selecting_dragged = 0;
    tab->drag_text_state = DRAG_TEXT_IDLE;
    tab->drag_img_pending = 0;

    NoteMdTblEdit *ed = md_tbl_ensure_edit(tab);
    if (!ed) return 0;
    if (on_edit) {
        i32 pad_x = ui_sc(dpi, (f32)NTBL_CMN_EDIT_PAD_X_DP, NTBL_CMN_EDIT_PAD_MIN);
        isize pos = textbox_pos_from_x_style(textbox_str(&ed->edit_box),
                                             inp->mouse_x - (cell_x + pad_x) + ed->edit_box.scroll_x,
                                             OS_FONT_REGULAR, fpx);
        textbox_move_cursor(&ed->edit_box, pos, (inp->mods & OS_MOD_SHIFT) != 0);
        app->caret_blink_epoch = ui->now_sec;
        app->caret_visible = 1;
        *ui->f.needs_redraw = 1;
        return 1;
    }
    if (ed->editing) (void)md_tbl_commit_edit(app, tab, ui->now_sec);
    if (!md_tbl_find_block_cached(tab, vr->line_idx, &start_ln, &end_ln, 0, &ncols)) {
        md_tbl_deactivate(tab);
        return 0;
    }
    hc = i32_clamp(0, hc, ncols - 1);
    if (!ed->active || ed->tbl_start_line != start_ln) ed->sort_col = IDX_NONE;
    ed->active = 1;
    ed->tbl_start_line = start_ln;
    ed->tbl_end_line = end_ln;
    ed->cur_row = vr->line_idx;
    ed->cur_col = hc;

    if (vr->md_kind == MD_ROW_TABLE_HDR) {
        b32 desc = (ed->sort_col == hc) ? !ed->sort_desc : 0;
        ed->sort_col = hc;
        ed->sort_desc = desc;
        ed->last_click_line = IDX_NONE;
        b32 chg = md_tbl_sort_block(&tab->doc, start_ln, end_ln, hc, desc, ui->now_sec);
        if (chg) md_tbl_after_mut(app, tab, ed, 0, ui->now_sec);
        note_tbl_common_sync_doc_cursor(tab, start_ln);
        note_app_set_status_fmt(app, chg ? "Sorted column %d %s" : "Column %d already sorted%s",
                                hc + 1, chg ? (desc ? "(descending)" : "(ascending)") : "");
        *ui->f.needs_redraw = 1;
        return 1;
    }

    f64 dt = ui->now_sec - ed->last_click_t;
    b32 dbl = (ed->last_click_line == vr->line_idx && ed->last_click_col == hc && dt >= 0.0 && dt <= NE_DBLCLK_SEC);
    note_tbl_common_sync_doc_cursor(tab, vr->line_idx);
    if (dbl) {
        md_tbl_begin_edit(app, tab, ed, vr->line_idx, hc, STR_EMPTY, 0);
        ed->last_click_line = IDX_NONE;
    } else {
        ed->last_click_line = vr->line_idx;
        ed->last_click_col = hc;
        ed->last_click_t = ui->now_sec;
    }
    app->fast_paint.valid = 0;
    *ui->f.needs_redraw = 1;
    return 1;
}

static b32 md_tbl_step_row(i64 cur_row, i64 start_ln, i64 end_ln, b32 up, i64 *out_row) {
    if (up) {
        if (cur_row < start_ln + 2) return 0;
        *out_row = (cur_row == start_ln + 2) ? start_ln : (cur_row - 1);
        return 1;
    }
    if (cur_row == start_ln && start_ln + 2 <= end_ln) *out_row = start_ln + 2;
    else if (cur_row >= start_ln + 2 && cur_row < end_ln) *out_row = cur_row + 1;
    else return 0;
    return 1;
}

static void md_tbl_finish_nav(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed,
                              b32 edited, f64 now_sec, b32 *out_redraw) {
    if (edited) md_tbl_after_mut(app, tab, ed, 1, now_sec);
    note_tbl_common_sync_doc_cursor(tab, ed->cur_row);
    note_app_ensure_cursor_visible(app, tab);
    app->fast_paint.valid = 0;
    app->caret_blink_epoch = now_sec;
    app->caret_visible = 1;
    *out_redraw = 1;
}

static void md_tbl_exit_to_line(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed,
                                i64 dst_line, f64 now_sec, b32 *out_redraw) {
    ed->active = 0;
    ed->editing = 0;
    ed->cur_row = dst_line;
    md_tbl_finish_nav(app, tab, ed, 0, now_sec, out_redraw);
}

static b32 md_tbl_step_tab(NoteTab *tab, NoteMdTblEdit *ed, i64 start_ln, i64 *io_end_ln,
                           i32 ncols, b32 shift, f64 now_sec, b32 *out_edited) {
    i64 end_ln = *io_end_ln;
    i64 next_r = 0;
    if (!shift) {
        if (ed->cur_col + 1 < ncols) {
            ed->cur_col++;
            return 1;
        }
        if (md_tbl_step_row(ed->cur_row, start_ln, end_ln, 0, &next_r)) {
            ed->cur_row = next_r;
            ed->cur_col = 0;
            return 1;
        }
        if (md_tbl_append_empty_row(&tab->doc, end_ln, ncols, now_sec)) {
            *io_end_ln = end_ln + 1;
            ed->tbl_end_line = end_ln + 1;
            ed->cur_row = end_ln + 1;
            ed->cur_col = 0;
            if (out_edited) *out_edited = 1;
            return 1;
        }
        return 0;
    }
    if (ed->cur_col > 0) {
        ed->cur_col--;
        return 1;
    }
    if (md_tbl_step_row(ed->cur_row, start_ln, end_ln, 1, &next_r)) {
        ed->cur_row = next_r;
        ed->cur_col = ncols - 1;
        return 1;
    }
    return 0;
}

static void md_tbl_handle_edit_keys(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed,
                                    const OS_Input *inp, i64 start_ln, i64 end_ln,
                                    i32 ncols, f64 now_sec, b32 *out_redraw) {
    b32 shift = 0;
    NoteTblEditAction act = note_tbl_common_handle_edit_keys(app, &ed->edit_box, inp, now_sec, &shift, out_redraw);
    if (act == NTBL_EDIT_CONTINUE) return;
    if (act == NTBL_EDIT_CANCEL) {
        ed->editing = 0;
        return;
    }
    (void)md_tbl_commit_edit(app, tab, now_sec);
    b32 added = 0;
    if (act == NTBL_EDIT_COMMIT_ENTER) {
        i64 nr = ed->cur_row;
        if (md_tbl_step_row(ed->cur_row, start_ln, end_ln, shift, &nr)) ed->cur_row = nr;
    } else {
        (void)md_tbl_step_tab(tab, ed, start_ln, &end_ln, ncols, shift, now_sec, &added);
    }
    md_tbl_finish_nav(app, tab, ed, added, now_sec, out_redraw);
}

static void md_tbl_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                               f64 now_sec, b32 *out_redraw) {
    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (!ed || !ed->active || !inp) return;
    i64 start_ln = 0, end_ln = 0;
    i32 ncols = 0;
    if (!md_tbl_find_block_cached(tab, ed->cur_row, &start_ln, &end_ln, 0, &ncols)) {
        md_tbl_deactivate(tab);
        *out_redraw = 1;
        return;
    }
    ed->tbl_start_line = start_ln;
    ed->tbl_end_line = end_ln;
    ed->cur_col = i32_clamp(0, ed->cur_col, i32_max(0, ncols - 1));
    if (ed->editing) {
        md_tbl_handle_edit_keys(app, tab, ed, inp, start_ln, end_ln, ncols, now_sec, out_redraw);
        return;
    }
    Str typed = note_tbl_common_filter_typed_text(&app->frame, inp);
    if (typed.len > 0) {
        md_tbl_begin_edit(app, tab, ed, ed->cur_row, ed->cur_col, typed, 1);
        *out_redraw = 1;
        return;
    }
    b32 moved = 0;
    b32 edited = 0;
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        b32 alt = (m & OS_MOD_ALT) != 0;
        if (k == OS_KEY_ESCAPE) {
            md_tbl_exit_to_line(app, tab, ed, ed->cur_row, now_sec, out_redraw);
            return;
        }
        if (k == OS_KEY_LEFT && !alt && ed->cur_col > 0) {
            ed->cur_col--;
            moved = 1;
        } else if (k == OS_KEY_RIGHT && !alt && ed->cur_col + 1 < ncols) {
            ed->cur_col++;
            moved = 1;
        } else if ((k == OS_KEY_UP || k == OS_KEY_DOWN) && !alt) {
            i64 nr = ed->cur_row;
            if (md_tbl_step_row(ed->cur_row, start_ln, end_ln, k == OS_KEY_UP, &nr)) {
                ed->cur_row = nr;
                moved = 1;
            } else {
                md_tbl_exit_to_line(app, tab, ed, (k == OS_KEY_UP) ? i64_max(0, start_ln - 1) : (end_ln + 1), now_sec, out_redraw);
                return;
            }
        } else if (k == OS_KEY_TAB && !ctrl && !alt) {
            if (md_tbl_step_tab(tab, ed, start_ln, &end_ln, ncols, shift, now_sec, &edited)) moved = 1;
        } else if ((k == OS_KEY_F2 || k == OS_KEY_RETURN) && !ctrl && !alt) {
            md_tbl_begin_edit(app, tab, ed, ed->cur_row, ed->cur_col, STR_EMPTY, 0);
            *out_redraw = 1;
            return;
        } else if (k == OS_KEY_DELETE || k == OS_KEY_BACKSPACE) {
            if (md_tbl_set_cell(&tab->doc, ed->cur_row, ed->cur_col, ncols, STR_EMPTY, now_sec)) edited = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            ed->cur_col = (k == OS_KEY_END) ? (ncols - 1) : 0;
            moved = 1;
        } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X)) {
            ArenaTemp scratch = scratch_begin(0, 0);
            os_clipboard_set(md_tbl_read_cell_clean(scratch.arena, &tab->doc, ed->cur_row, ed->cur_col));
            scratch_end(scratch);
            if (k == OS_KEY_X && md_tbl_set_cell(&tab->doc, ed->cur_row, ed->cur_col, ncols, STR_EMPTY, now_sec)) edited = 1;
            moved = 1;
        }
    }
    if (edited || moved) md_tbl_finish_nav(app, tab, ed, edited, now_sec, out_redraw);
}
