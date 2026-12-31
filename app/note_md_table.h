#pragma once

/*
 * app/note_md_table.h — Inline GFM Markdown Pipe Table Engine & Grid Widget (Pure C11).
 *
 * Included by app/note_md_wysiwyg.h. Shares numeric classification, merge sort,
 * buffer builders, EOL encoding, and undoable piece-table splicing from app/note_table.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_table.h"

typedef u8 MdTblAlign;
enum { MD_TBL_ALIGN_DEF = 0, MD_TBL_ALIGN_LEFT = 1, MD_TBL_ALIGN_CENTER = 2, MD_TBL_ALIGN_RIGHT = 3 };

enum {
    MD_TBL_MAX_COLS        = 32,  MD_TBL_SCAN_LIMIT      = 64,
    MD_TBL_HDR_EXTRA_DP    = 8,   MD_TBL_HDR_EXTRA_MIN   = 4,
    MD_TBL_ROW_EXTRA_DP    = 6,   MD_TBL_ROW_EXTRA_MIN   = 4,
    MD_TBL_SEP_H           = 2,   MD_TBL_CELL_PAD_X_DP   = 8,
    MD_TBL_CELL_PAD_MIN    = 4,   MD_TBL_MIN_COL_W_DP    = 44,
    MD_TBL_MIN_COL_W_MIN   = 28,  MD_TBL_SORT_IND_W_DP   = 14,
    MD_TBL_SORT_IND_MIN    = 10,  MD_TBL_SORT_TRI_SZ     = 4,
    MD_TBL_HDR_BLEND_PCT   = 65,  MD_TBL_HOVER_BLEND_PCT = 45,
    MD_TBL_ZEBRA_ALPHA     = 14,  MD_TBL_SEL_BORDER_W    = 2,
    MD_TBL_EDIT_PAD_X_DP   = 6,   MD_TBL_EDIT_PAD_MIN    = 3,
    MD_TBL_KEY_ARENA_KB    = 32,  MD_TBL_ROW_SLACK       = 16,
    MD_TBL_ROW_COL_BYTES   = 4,   MD_TBL_EMPTY_CELL_LEN  = 3,
};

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
    Str s = md_tbl_trim_ws(line);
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
static i32 md_tbl_parse_pipe_row_spans(Str line, MdTblCellSpan *out, i32 max_cells) {
    Str s = STR_EMPTY;
    if (!md_tbl_strip_outer_pipes(line, &s)) return 0;
    isize base_off = (s.data && line.data) ? (isize)(s.data - line.data) : 0;
    i32 count = 0;
    isize seg0 = 0;
    for (isize i = 0; i <= s.len; ++i) {
        if (i < s.len && !(s.data[i] == '|' && !md_tbl_is_escaped(s, i))) continue;
        if (out && count < max_cells) {
            Str trimmed = md_tbl_trim_ws(str_slice(s, seg0, i));
            i32 rs = (trimmed.len > 0 && trimmed.data && line.data)
                         ? (i32)(trimmed.data - line.data) : (i32)(base_off + seg0);
            out[count] = (MdTblCellSpan){ trimmed, rs, rs + (i32)trimmed.len };
        }
        count++;
        seg0 = i + 1;
        if (count >= MD_TBL_MAX_COLS) break;
    }
    return count;
}
static i32 md_tbl_parse_pipe_row(Str line, Str *out_cells, i32 max_cells) {
    Str s = STR_EMPTY;
    if (!md_tbl_strip_outer_pipes(line, &s)) return 0;
    i32 count = 0;
    isize seg0 = 0;
    for (isize i = 0; i <= s.len; ++i) {
        if (i < s.len && !(s.data[i] == '|' && !md_tbl_is_escaped(s, i))) continue;
        if (out_cells && count < max_cells) out_cells[count] = md_tbl_trim_ws(str_slice(s, seg0, i));
        count++;
        seg0 = i + 1;
        if (count >= MD_TBL_MAX_COLS) break;
    }
    return count;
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
    if (out_start) *out_start = start_ln;
    if (out_end) *out_end = end_ln;
    if (out_ncols) *out_ncols = ncols;
    if (out_aligns) mem_copy(out_aligns, aligns, (usize)ncols * sizeof(MdTblAlign));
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

static Str md_tbl_fit_cell(Arena *a, OS_FontStyle style, i32 fpx, Str s, i32 max_w) {
    if (s.len <= 0 || max_w <= 0) return STR_EMPTY;
    if (os_text_width(style, fpx, s) <= max_w) return s;
    Str ell = STR("\xE2\x80\xA6");
    i32 ell_w = os_text_width(style, fpx, ell);
    if (ell_w >= max_w) return STR_EMPTY;
    isize lo = 0;
    for (isize i = 0; i < s.len;) {
        isize nxt = i + 1;
        while (nxt < s.len && (s.data[nxt] & UTF8_CONT_MASK) == UTF8_CONT_TAG) nxt++;
        if (os_text_width(style, fpx, str_slice(s, 0, nxt)) + ell_w > max_w) break;
        lo = nxt;
        i = nxt;
    }
    return (lo <= 0) ? ell : str_fmt(a, "%.*s\xE2\x80\xA6", (i32)lo, s.cdata);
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
    for (i64 r = start_ln; r <= end_ln; ++r) {
        if (r == start_ln + 1) continue;
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        i32 nc = md_tbl_parse_pipe_row(str_make(lbuf, (isize)doc_read_line(doc, r, lbuf, NOTE_LINE_READ_CAP, 0, 0)),
                                       cells, ncols);
        b32 is_hdr = (r == start_ln);
        for (i32 c = 0; c < nc && c < ncols; ++c) {
            Str txt = md_tbl_unescape_clean(scratch.arena, cells[c]);
            if (txt.len <= 0) continue;
            OS_FontStyle st = is_hdr ? OS_FONT_BOLD
                                     : (note_tbl_str_is_numeric(txt, 0) ? OS_FONT_MONO : OS_FONT_REGULAR);
            i32 w = os_text_width(st, fpx, txt) + pad_x * 2 + (is_hdr ? sort_w : 0);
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

/* ---- Classification & Undoable GFM Mutations ---- */

static b32 md_tbl_classify_line(const NoteTab *tab, i64 line_idx, Str line,
                                b32 is_active, i32 lh, f32 dpi, MdLineInfo *out_info) {
    if (!tab || !out_info || (is_active && !md_tbl_is_line_in_active_tbl(tab, line_idx))) return 0;
    if (md_tbl_parse_pipe_row(line, 0, MD_TBL_MAX_COLS) <= 0) return 0;
    i64 start_ln = 0;
    i64 end_ln = 0;
    if (!md_tbl_find_block(&tab->doc, line_idx, &start_ln, &end_ln, 0, 0)) return 0;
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
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    app->fast_paint.valid = 0;
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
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
    i64 lstart = 0;
    i64 lend = 0;
    Str line = note_tbl_read_line_arena(scratch.arena, doc, line_idx, &lstart, &lend);
    Str *cells = arena_push_raw(scratch.arena, Str, MD_TBL_MAX_COLS);
    i32 old_nc = md_tbl_parse_pipe_row(line, cells, MD_TBL_MAX_COLS);
    i32 out_nc = i32_min(MD_TBL_MAX_COLS, i32_max(ncols, i32_max(old_nc, col + 1)));

    NoteTblBuf out = note_tbl_buf_init((i64)line.len + (i64)new_val.len + (i64)MD_TBL_ROW_SLACK);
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
    i64 span_s = 0;
    i64 span_e = 0;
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

static void md_tbl_sync_doc_cursor(NoteTab *tab, i64 line_idx) {
    i64 total = doc_total_lines(&tab->doc);
    if (total <= 0) return;
    tab->doc.cursor = doc_offset_from_line(&tab->doc, i64_clamp(0, line_idx, total - 1));
    tab->doc.sel_anchor = tab->doc.cursor;
    tab->doc.has_sel = 0;
}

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
    if (!md_tbl_find_block(&tab->doc, ed->cur_row, 0, 0, 0, &ncols)) return 0;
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

static isize md_tbl_edit_pos_from_x(const TextBox *tb, i32 fpx, i32 rel_x) {
    if (rel_x <= 0 || tb->len <= 0) return 0;
    isize pos = 0;
    i32 prev_w = 0;
    while (pos < tb->len) {
        isize nxt = textbox_step_right(tb, pos);
        i32 cw = os_text_width(OS_FONT_REGULAR, fpx, str_make(tb->buf, nxt));
        if (rel_x < (prev_w + cw) / 2) return pos;
        prev_w = cw;
        pos = nxt;
    }
    return tb->len;
}

/* ---- Grid Visual Rendering ---- */

static void md_tbl_draw_sort_tri(SwCanvas *c, i32 cx, i32 cy, b32 desc, Color col) {
    i32 y0 = cy - MD_TBL_SORT_TRI_SZ / 2;
    for (i32 r = 0; r < MD_TBL_SORT_TRI_SZ; ++r) {
        i32 span = desc ? (MD_TBL_SORT_TRI_SZ - 1 - r) : r;
        draw_rect_fill(c, rect_make(cx - span, y0 + r, 1 + span * 2, 1), col);
    }
}

static void md_tbl_draw_cell_editor(const NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                    const OS_Input *inp, TextBox *tb, Rect cr, Rect text_r, i32 fpx, f32 dpi) {
    draw_rect_fill(c, cr, th->input_bg);
    draw_rect_outline(c, cr, th->accent_bg, MD_TBL_SEL_BORDER_W);
    i32 pad_x = ui_sc(dpi, (f32)MD_TBL_EDIT_PAD_X_DP, MD_TBL_EDIT_PAD_MIN);
    i32 caret_w = ui_sc(dpi, (f32)NE_CARET_W_MIN, NE_CARET_W_MIN);
    Rect inner = rect_pad_xy(cr, pad_x, MD_TBL_SEL_BORDER_W);
    Rect clip_r = rect_intersect(text_r, inner);
    if (clip_r.w <= 2 || clip_r.h <= 2) return;
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, fpx);
    i32 cur_x = os_text_width(OS_FONT_REGULAR, fpx, str_make(tb->buf, tb->cursor));
    if (cur_x - tb->scroll_x > inner.w - caret_w) tb->scroll_x = i32_max(0, cur_x - (inner.w - caret_w));
    else if (cur_x < tb->scroll_x) tb->scroll_x = cur_x;
    i32 tx = inner.x - tb->scroll_x;
    canvas_push_clip(c, clip_r);
    isize slo = 0;
    isize shi = 0;
    if (textbox_sel_range(tb, &slo, &shi)) {
        i32 sx0 = tx + os_text_width(OS_FONT_REGULAR, fpx, str_make(tb->buf, slo));
        i32 sx1 = tx + os_text_width(OS_FONT_REGULAR, fpx, str_make(tb->buf, shi));
        draw_rect_fill(c, rect_make(sx0, inner.y, i32_max(2, sx1 - sx0), inner.h), th->sel_bg);
    }
    if (tb->len > 0) draw_text(c, OS_FONT_REGULAR, fpx, tx, inner.y + (inner.h - fm.line_height) / 2, textbox_str(tb), th->text);
    if (app->focus == FOCUS_EDITOR && app->popover == POP_NONE && inp->focused) {
        note_ime_draw_and_spot(app, c, th, inp, OS_FONT_REGULAR, fpx, tx + cur_x, inner.y, inner.h, clip_r, caret_w, th->input_bg);
    }
    canvas_pop_clip(c);
}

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
    i64 start_ln = 0;
    i64 end_ln = 0;
    i32 ncols = 0;
    MdTblAlign aligns[MD_TBL_MAX_COLS];
    if (!md_tbl_find_block(&tab->doc, vr->line_idx, &start_ln, &end_ln, aligns, &ncols)) return card_x;

    i32 col_w[MD_TBL_MAX_COLS];
    i32 tbl_w = md_tbl_compute_col_widths(&tab->doc, start_ln, end_ln, ncols, card_w, fpx, dpi, col_w);
    if (vr->md_kind == MD_ROW_TABLE_SEP) {
        Rect sep_r = rect_make(card_x, vr->y, tbl_w, vr->row_h);
        draw_rect_fill(c, sep_r, th->bar_border);
        (void)ovl_draw_line_tint_rect(app, c, th, vr->line_idx, sep_r, dpi, 0, 0);
        return card_x + tbl_w;
    }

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
        if (is_cur && ed->editing) {
            md_tbl_draw_cell_editor(app, c, th, ui->f.inp, &ed->edit_box, cr, text_r, fpx, dpi);
            continue;
        }
        Str txt = (col < nc) ? md_tbl_unescape_clean(&app->frame, spans[col].raw) : STR_EMPTY;
        b32 is_num = !is_hdr && txt.len > 0 && note_tbl_str_is_numeric(txt, 0);
        OS_FontStyle st = is_hdr ? OS_FONT_BOLD : (is_num ? OS_FONT_MONO : OS_FONT_REGULAR);
        i32 fh = is_hdr ? fh_bold : (is_num ? fh_mono : fh_reg);
        i32 rextra = is_sorted ? sort_w : 0;
        Str fit = (txt.len > 0) ? md_tbl_fit_cell(&app->frame, st, fpx, txt, i32_max(0, cr.w - pad_x * 2 - rextra))
                                : STR_EMPTY;
        MdTblAlign al = (!is_hdr && aligns[col] == MD_TBL_ALIGN_DEF && is_num) ? MD_TBL_ALIGN_RIGHT : aligns[col];
        i32 tx = md_tbl_aligned_x(cr, pad_x, rextra, (fit.len > 0) ? os_text_width(st, fpx, fit) : 0, al);
        Rect clip_r = rect_intersect(text_r, rect_pad(cr, 1));
        md_hl_md_tbl_cell(app, c, th, vr, spans, nc, ncols, col, txt, fit, st, fpx, dpi,
                          tx, cr, clip_r, find_q, sel_lo, sel_hi, has_sel);
        if (fit.len > 0 && clip_r.w > 0 && clip_r.h > 0) {
            canvas_push_clip(c, clip_r);
            draw_text(c, st, fpx, tx, cr.y + (cr.h - fh) / 2, fit, th->text);
            canvas_pop_clip(c);
        }
        if (is_sorted && cr.w > sort_w + pad_x) {
            md_tbl_draw_sort_tri(c, cr.x + cr.w - sort_w / 2 - pad_x / 2, cr.y + cr.h / 2, ed->sort_desc, th->accent_bg);
        }
        if (is_cur) draw_rect_outline(c, cr, th->accent_bg, MD_TBL_SEL_BORDER_W);
    }
    return card_x + tbl_w;
}

/* ---- Interactive Mouse & Keyboard Handlers ---- */

static i32 md_tbl_hit_col(const i32 *col_w, i32 ncols, i32 card_x, i32 mx, i32 *out_col_x) {
    i32 acc = card_x;
    for (i32 c = 0; c < ncols; ++c) {
        if (mx >= acc && mx < acc + col_w[c]) {
            if (out_col_x) *out_col_x = acc;
            return c;
        }
        acc += col_w[c];
    }
    return IDX_NONE;
}

static b32 md_tbl_handle_mouse(NoteUi *ui, NoteTab *tab, const VisRowInfo *vr, Str lstr,
                               i32 card_x, i32 card_w, i32 fpx, f32 dpi, b32 clicked) {
    (void)lstr;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    i64 start_ln = 0;
    i64 end_ln = 0;
    i32 ncols = 0;
    if (!md_tbl_find_block(&tab->doc, vr->line_idx, &start_ln, &end_ln, 0, &ncols)) return 0;

    i32 col_w[MD_TBL_MAX_COLS];
    (void)md_tbl_compute_col_widths(&tab->doc, start_ln, end_ln, ncols, card_w, fpx, dpi, col_w);
    i32 cell_x = card_x;
    i32 hc = md_tbl_hit_col(col_w, ncols, card_x, inp->mouse_x, &cell_x);
    if (hc == IDX_NONE) {
        if (clicked && md_tbl_is_active(tab)) md_tbl_commit_and_exit(app, tab, ui->now_sec);
        return 0;
    }
    if (vr->md_kind == MD_ROW_TABLE_SEP) return clicked ? 1 : 0;

    NoteMdTblEdit *ed_cur = md_tbl_get_edit(tab);
    b32 on_edit = (ed_cur && ed_cur->active && ed_cur->editing &&
                   ed_cur->cur_row == vr->line_idx && ed_cur->cur_col == hc);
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
        i32 pad_x = ui_sc(dpi, (f32)MD_TBL_EDIT_PAD_X_DP, MD_TBL_EDIT_PAD_MIN);
        isize pos = md_tbl_edit_pos_from_x(&ed->edit_box, fpx, inp->mouse_x - (cell_x + pad_x) + ed->edit_box.scroll_x);
        textbox_move_cursor(&ed->edit_box, pos, (inp->mods & OS_MOD_SHIFT) != 0);
        app->caret_blink_epoch = ui->now_sec;
        app->caret_visible = 1;
        *ui->f.needs_redraw = 1;
        return 1;
    }
    if (ed->editing) (void)md_tbl_commit_edit(app, tab, ui->now_sec);
    if (!md_tbl_find_block(&tab->doc, vr->line_idx, &start_ln, &end_ln, 0, &ncols)) {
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
        md_tbl_sync_doc_cursor(tab, start_ln);
        note_app_set_status_fmt(app, chg ? "Sorted column %d %s" : "Column %d already sorted%s",
                                hc + 1, chg ? (desc ? "(descending)" : "(ascending)") : "");
        *ui->f.needs_redraw = 1;
        return 1;
    }

    f64 dt = ui->now_sec - ed->last_click_t;
    b32 dbl = (ed->last_click_line == vr->line_idx && ed->last_click_col == hc && dt >= 0.0 && dt <= NE_DBLCLK_SEC);
    md_tbl_sync_doc_cursor(tab, vr->line_idx);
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

static void md_tbl_exit_to_line(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed,
                                i64 dst_line, f64 now_sec, b32 *out_redraw) {
    ed->active = 0;
    ed->editing = 0;
    i64 total = doc_total_lines(&tab->doc);
    if (total > 0) {
        doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, i64_clamp(0, dst_line, total - 1)), 0);
        note_app_ensure_cursor_visible(app, tab);
    }
    app->fast_paint.valid = 0;
    app->caret_blink_epoch = now_sec;
    app->caret_visible = 1;
    *out_redraw = 1;
}

static b32 md_tbl_step_tab(NoteTab *tab, NoteMdTblEdit *ed, i64 start_ln, i64 *io_end_ln,
                           i32 ncols, b32 shift, f64 now_sec, b32 *out_edited) {
    i64 end_ln = *io_end_ln;
    if (!shift) {
        if (ed->cur_col + 1 < ncols) {
            ed->cur_col++;
            return 1;
        }
        if ((ed->cur_row == start_ln && start_ln + 2 <= end_ln) || (ed->cur_row >= start_ln + 2 && ed->cur_row < end_ln)) {
            ed->cur_row = (ed->cur_row == start_ln) ? (start_ln + 2) : (ed->cur_row + 1);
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
    if (ed->cur_row >= start_ln + 2) {
        ed->cur_row = (ed->cur_row == start_ln + 2) ? start_ln : (ed->cur_row - 1);
        ed->cur_col = ncols - 1;
        return 1;
    }
    return 0;
}

static void md_tbl_handle_edit_keys(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed,
                                    const OS_Input *inp, i64 start_ln, i64 end_ln,
                                    i32 ncols, f64 now_sec, b32 *out_redraw) {
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        if (k == OS_KEY_ESCAPE) {
            ed->editing = 0;
            textbox_clear(&ed->edit_box);
            *out_redraw = 1;
            return;
        }
        if ((k == OS_KEY_RETURN && (m & OS_MOD_ALT) == 0) ||
            (k == OS_KEY_TAB && (m & (OS_MOD_CTRL | OS_MOD_ALT)) == 0)) {
            (void)md_tbl_commit_edit(app, tab, now_sec);
            b32 added = 0;
            if (k == OS_KEY_RETURN) {
                if (!shift && ed->cur_row == start_ln && start_ln + 2 <= end_ln) ed->cur_row = start_ln + 2;
                else if (!shift && ed->cur_row >= start_ln + 2 && ed->cur_row < end_ln) ed->cur_row++;
                else if (shift && ed->cur_row >= start_ln + 2) ed->cur_row = (ed->cur_row == start_ln + 2) ? start_ln : (ed->cur_row - 1);
            } else {
                (void)md_tbl_step_tab(tab, ed, start_ln, &end_ln, ncols, shift, now_sec, &added);
            }
            if (added) md_tbl_after_mut(app, tab, ed, 1, now_sec);
            md_tbl_sync_doc_cursor(tab, ed->cur_row);
            note_app_ensure_cursor_visible(app, tab);
            app->caret_blink_epoch = now_sec;
            app->caret_visible = 1;
            *out_redraw = 1;
            return;
        }
    }
    (void)textbox_handle_input(&ed->edit_box, inp, &app->frame, 0);
    if (inp->key_count > 0 || inp->text_len > 0) {
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
    }
}

static void md_tbl_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                               f64 now_sec, b32 *out_redraw) {
    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (!ed || !ed->active || !inp) return;
    i64 start_ln = 0;
    i64 end_ln = 0;
    i32 ncols = 0;
    if (!md_tbl_find_block(&tab->doc, ed->cur_row, &start_ln, &end_ln, 0, &ncols)) {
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
    if (inp->text_len > 0 && (inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0) {
        u8 *clean = arena_push_raw(&app->frame, u8, (usize)inp->text_len + 1);
        isize clen = 0;
        for (isize i = 0; i < inp->text_len; ++i) {
            u8 b = inp->text_utf8[i];
            if (b >= NE_ASCII_CTRL_MAX && b != NE_ASCII_DEL) clean[clen++] = b;
        }
        if (clen > 0) {
            md_tbl_begin_edit(app, tab, ed, ed->cur_row, ed->cur_col, str_make(clean, clen), 1);
            *out_redraw = 1;
            return;
        }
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
        } else if (k == OS_KEY_UP && !alt) {
            if (ed->cur_row == start_ln) {
                md_tbl_exit_to_line(app, tab, ed, i64_max(0, start_ln - 1), now_sec, out_redraw);
                return;
            }
            ed->cur_row = (ed->cur_row == start_ln + 2) ? start_ln : (ed->cur_row - 1);
            moved = 1;
        } else if (k == OS_KEY_DOWN && !alt) {
            if ((ed->cur_row == start_ln && start_ln + 2 <= end_ln) || (ed->cur_row >= start_ln + 2 && ed->cur_row < end_ln)) {
                ed->cur_row = (ed->cur_row == start_ln) ? (start_ln + 2) : (ed->cur_row + 1);
                moved = 1;
            } else {
                md_tbl_exit_to_line(app, tab, ed, end_ln + 1, now_sec, out_redraw);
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
    if (edited || moved) {
        if (edited) md_tbl_after_mut(app, tab, ed, 1, now_sec);
        md_tbl_sync_doc_cursor(tab, ed->cur_row);
        note_app_ensure_cursor_visible(app, tab);
        app->fast_paint.valid = 0;
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
    }
}
