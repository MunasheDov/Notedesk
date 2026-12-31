#pragma once

/*
 * app/note_table.h — Pure-C RFC-4180 CSV / TSV Table Data Engine (Pure C11).
 *
 * - Virtual-scroll friendly O(1) column layout measurement on arbitrary-size docs.
 * - Direct piece-table cell splicing with single-step & grouped Undo/Redo.
 * - Iterative O(N log N) stable bottom-up merge sort (zero recursion, empty-last).
 * - Excel / Google Sheets tab-delimited clipboard copy & auto-detected paste.
 * - Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_types.h"

enum {
    NOTE_TBL_EOL_MAX          = 2,
    NOTE_TBL_SCRATCH_EDIT_MAX = 65536,
    NOTE_TBL_SAMPLE_ROWS      = 64,
    NOTE_TBL_CELL_TEXT_CAP    = 16384,
    NOTE_TBL_ALPHA_BASE       = 26,
    NOTE_TBL_ALPHA_BUF_CAP    = 16,
    NOTE_TBL_GROW_INIT_CAP    = 4096,
    NOTE_TBL_GROW_FACTOR      = 2,
    NOTE_TBL_KEY_ARENA_KB     = 64,
    NOTE_TBL_MAX_BATCH_BYTES  = 32 * 1024 * 1024,
    NOTE_TBL_SORT_MAX_ROWS    = 1048576,
    NOTE_TBL_COL_PAD_DP       = 24,
    NOTE_TBL_COL_MIN_DP       = 72,
    NOTE_TBL_COL_MAX_DP       = 320,
    NOTE_TBL_HDR_SORT_ICON_DP = 18,
    NOTE_TBL_QUOTE_WRAP_EXTRA = 3,
};

static const f32 NOTE_TBL_ROUND_HALF = 0.5f;
static const f32 NOTE_TBL_MIN_DPI    = 0.5f;

typedef struct {
    i32 raw_s;
    i32 raw_e;
    i32 text_off;
    i32 text_len;
    b32 quoted;
} NoteTblCell;

static inline u8 note_tbl_delim(SynLang lang) {
    return (lang == SYN_LANG_TSV) ? (u8)'\t' : (u8)',';
}

/* ---- Internal Buffer, EOL & Undoable Piece-Table Helpers ---- */

typedef struct {
    u8 *data;
    i64 len;
    i64 cap;
    i64 max_cap;
    b32 failed;
} NoteTblBuf;

typedef struct {
    u8   *src;
    i64   src_len;
    Str  *lines;
    isize line_count;
    b32   has_trailing_eol;
} NoteTblDocLines;

typedef struct {
    Str   line;
    Str   key;
    f64   num_val;
    b32   is_num;
    b32   is_empty;
    isize orig_idx;
} NoteTblSortRow;

static i64 note_tbl_eol_bytes(NoteEol eol, u8 out[NOTE_TBL_EOL_MAX]) {
    if (eol == NOTE_EOL_CRLF) {
        out[0] = '\r';
        out[1] = '\n';
        return NOTE_TBL_EOL_MAX;
    }
    out[0] = (eol == NOTE_EOL_CR) ? '\r' : '\n';
    return 1;
}

static b32 note_tbl_buf_reserve(NoteTblBuf *b, i64 add) {
    if (b->failed || add < 0 || add > b->max_cap - b->len) {
        b->failed = 1;
        return 0;
    }
    i64 need = b->len + add;
    if (need <= b->cap) return 1;
    i64 cap = (b->cap > 0) ? b->cap : (i64)NOTE_TBL_GROW_INIT_CAP;
    while (cap < need) {
        cap = (cap >= b->max_cap / NOTE_TBL_GROW_FACTOR) ? b->max_cap : (cap * NOTE_TBL_GROW_FACTOR);
    }
    u8 *nb = (u8 *)os_mem_realloc(b->data, (usize)cap);
    if (!nb) {
        b->failed = 1;
        return 0;
    }
    b->data = nb;
    b->cap = cap;
    return 1;
}

static NoteTblBuf note_tbl_buf_init(i64 hint_cap) {
    NoteTblBuf b = { 0, 0, 0, (i64)NOTE_TBL_MAX_BATCH_BYTES, 0 };
    if (hint_cap > 0) (void)note_tbl_buf_reserve(&b, hint_cap);
    return b;
}

static u8 *note_tbl_buf_grow(NoteTblBuf *b, i64 n) {
    if (n <= 0 || !note_tbl_buf_reserve(b, n)) return 0;
    u8 *dst = b->data + b->len;
    b->len += n;
    return dst;
}

static inline void note_tbl_buf_push(NoteTblBuf *b, const u8 *src, i64 len) {
    u8 *dst = note_tbl_buf_grow(b, len);
    if (dst) mem_copy(dst, src, (usize)len);
}

static inline void note_tbl_buf_push_byte(NoteTblBuf *b, u8 ch) {
    u8 *dst = note_tbl_buf_grow(b, 1);
    if (dst) dst[0] = ch;
}

static inline void note_tbl_buf_push_rep(NoteTblBuf *b, u8 ch, i64 count) {
    u8 *dst = note_tbl_buf_grow(b, count);
    if (dst) mem_set(dst, ch, (usize)count);
}

static inline void note_tbl_buf_push_cell(NoteTblBuf *b, Str line, NoteTblCell cell) {
    if (cell.raw_e > cell.raw_s) {
        note_tbl_buf_push(b, line.data + cell.raw_s, (i64)(cell.raw_e - cell.raw_s));
    }
}

static inline void note_tbl_buf_push_tail(NoteTblBuf *b, Str line, const NoteTblCell *cells, i32 ncells) {
    if (!b->failed && ncells > 0 && cells[ncells - 1].raw_e < (i32)line.len) {
        i32 tail_s = cells[ncells - 1].raw_e;
        note_tbl_buf_push(b, line.data + tail_s, (i64)line.len - (i64)tail_s);
    }
}

static inline void note_tbl_buf_free(NoteTblBuf *b) {
    if (b && b->data) os_mem_free(b->data);
    if (b) mem_zero(b, sizeof(*b));
}

static Str note_tbl_next_line(const u8 *src, i64 len, i64 *io_pos) {
    i64 ls = *io_pos;
    i64 p = ls;
    while (p < len && src[p] != '\r' && src[p] != '\n') p++;
    Str res = str_make(src + ls, (isize)(p - ls));
    if (p < len) {
        p += (src[p] == '\r' && p + 1 < len && src[p + 1] == '\n') ? NOTE_TBL_EOL_MAX : 1;
    }
    *io_pos = p;
    return res;
}

static b32 note_tbl_norm_range(const NoteDoc *doc, i64 *r0, i32 *c0, i64 *r1, i32 *c1) {
    if (!doc) return 0;
    i64 ra = i64_min(*r0, *r1);
    i64 rb = i64_max(*r0, *r1);
    i32 ca = i32_clamp(0, i32_min(*c0, *c1), NOTE_TBL_MAX_COLS - 1);
    i32 cb = i32_clamp(ca, i32_max(*c0, *c1), NOTE_TBL_MAX_COLS - 1);
    i64 total = doc_total_lines(doc);
    if (ra >= total) return 0;
    *r0 = i64_max(0, ra);
    *r1 = i64_min(rb, total - 1);
    *c0 = ca;
    *c1 = cb;
    return 1;
}

static b32 note_tbl_replace_span(NoteDoc *d, i64 off, i64 del_len,
                                 const u8 *ins, i64 ins_len, f64 now_sec) {
    if (!d || (ins_len > 0 && !ins)) return 0;
    if (ins_len < 0) ins_len = 0;
    off = i64_clamp(0, off, d->total_bytes);
    del_len = i64_clamp(0, del_len, d->total_bytes - off);
    if (del_len == 0 && ins_len == 0) return 1;

    i64 cur_b = d->cursor;
    i64 anc_b = d->sel_anchor;
    b32 sel_b = d->has_sel;
    b32 can_undo = (del_len <= (i64)UNDO_MAX_BLOB_BYTES &&
                    ins_len <= (i64)UNDO_MAX_BLOB_BYTES &&
                    del_len + ins_len <= (i64)UNDO_MAX_BLOB_BYTES);

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *del_buf = 0;
    b32 heap_del = 0;
    if (can_undo && del_len > 0) {
        heap_del = (del_len > (i64)NOTE_TBL_SCRATCH_EDIT_MAX);
        del_buf = heap_del ? (u8 *)os_mem_alloc((usize)del_len)
                           : arena_push_raw(scratch.arena, u8, (isize)del_len);
        if (!del_buf) {
            scratch_end(scratch);
            return 0;
        }
        doc_read_bytes(d, off, del_buf, del_len);
    }

    b32 ok = (del_len > 0) ? doc_raw_delete(d, off, del_len) : 1;
    if (ok && ins_len > 0) {
        ok = doc_raw_insert(d, off, ins, ins_len);
        if (!ok && del_len > 0 && del_buf) {
            (void)doc_raw_insert(d, off, del_buf, del_len);
            if (d->undo) note_undo_clear(d->undo);
        }
    }
    if (ok) {
        i64 after = i64_clamp(0, off + ins_len, d->total_bytes);
        d->cursor = after;
        d->sel_anchor = after;
        d->has_sel = 0;
        d->preferred_x = IDX_NONE;
        doc_mark_edited(d);
        if (can_undo) {
            note_undo_record(d, UNDO_OP_OTHER, off, del_buf, del_len, ins, ins_len,
                             cur_b, anc_b, sel_b, after, after, 0, now_sec, 0.0);
        } else {
            if (d->undo) note_undo_clear(d->undo);
            if (d->undo_dirty_since == 0.0) d->undo_dirty_since = now_sec;
        }
    }
    if (heap_del) os_mem_free(del_buf);
    scratch_end(scratch);
    return ok;
}

static Str note_tbl_read_line_arena(Arena *a, const NoteDoc *doc, i64 row,
                                    i64 *out_start, i64 *out_end) {
    i64 ls = 0;
    i64 le = 0;
    doc_line_bounds(doc, row, &ls, &le, 0);
    if (out_start) *out_start = ls;
    if (out_end) *out_end = le;
    i64 len = le - ls;
    if (len <= 0 || len > (i64)NOTE_TBL_MAX_BATCH_BYTES) return STR_EMPTY;
    u8 *buf = arena_push_raw(a, u8, (isize)len);
    return str_make(buf, (isize)doc_read_bytes(doc, ls, buf, len));
}

static b32 note_tbl_load_doc_lines(const NoteDoc *doc, NoteTblDocLines *out) {
    mem_zero(out, sizeof(*out));
    if (!doc || doc->total_bytes <= 0 || doc->total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) return 0;

    u8 *src = (u8 *)os_mem_alloc((usize)doc->total_bytes);
    if (!src) return 0;
    i64 got = doc_read_bytes(doc, 0, src, doc->total_bytes);
    isize nlines = 0;
    if (got == doc->total_bytes) {
        for (i64 p = 0; p < got; ) {
            (void)note_tbl_next_line(src, got, &p);
            nlines++;
        }
    }
    Str *lines = (nlines > 0 && nlines <= (isize)NOTE_TBL_SORT_MAX_ROWS)
                 ? (Str *)os_mem_alloc((usize)nlines * sizeof(Str)) : 0;
    if (!lines) {
        os_mem_free(src);
        return 0;
    }
    isize li = 0;
    for (i64 p = 0; p < got && li < nlines; ) lines[li++] = note_tbl_next_line(src, got, &p);

    out->src = src;
    out->src_len = got;
    out->lines = lines;
    out->line_count = li;
    out->has_trailing_eol = (src[got - 1] == '\n' || src[got - 1] == '\r');
    return 1;
}

static inline void note_tbl_free_doc_lines(NoteTblDocLines *dl) {
    if (!dl) return;
    if (dl->src) os_mem_free(dl->src);
    if (dl->lines) os_mem_free(dl->lines);
    mem_zero(dl, sizeof(*dl));
}

/* ---- Column Labels & Strict Numeric Classification ---- */

static Str note_tbl_col_alpha_label(i32 col, char *buf, isize cap) {
    if (!buf || cap <= 0) return STR_EMPTY;
    if (col < 0) col = 0;
    char tmp[NOTE_TBL_ALPHA_BUF_CAP];
    isize n = 0;
    for (i32 v = col; v >= 0; v = (v / NOTE_TBL_ALPHA_BASE) - 1) {
        if (n < (isize)NOTE_TBL_ALPHA_BUF_CAP) tmp[n++] = (char)('A' + (v % NOTE_TBL_ALPHA_BASE));
    }
    isize out_n = isize_min(n, cap - 1);
    for (isize i = 0; i < out_n; ++i) buf[i] = tmp[n - 1 - i];
    buf[out_n] = 0;
    return str_make(buf, out_n);
}

static b32 note_tbl_str_is_numeric(Str s, f64 *out_val) {
    s = str_trim(s);
    if (!s.data || s.len <= 0) return 0;

    isize i = (s.data[0] == '-' || s.data[0] == '+') ? 1 : 0;
    isize d0 = i;
    while (i < s.len && ascii_is_digit(s.data[i])) i++;
    b32 any = (i > d0);
    if (i < s.len && s.data[i] == '.') {
        i++;
        isize d1 = i;
        while (i < s.len && ascii_is_digit(s.data[i])) i++;
        if (i > d1) any = 1;
    }
    if (!any) return 0;
    if (i < s.len && (s.data[i] == 'e' || s.data[i] == 'E')) {
        i++;
        if (i < s.len && (s.data[i] == '-' || s.data[i] == '+')) i++;
        isize de = i;
        while (i < s.len && ascii_is_digit(s.data[i])) i++;
        if (i == de) return 0;
    }
    return (i == s.len) ? str_parse_f64(s, out_val) : 0;
}

/* ---- RFC-4180 CSV & TSV Row Parser + Formatter ---- */

static i32 note_tbl_parse_row(Str line, u8 delim, NoteTblCell *out_cells, i32 max_cells,
                              u8 *text_buf, i32 text_cap, i32 *out_text_used) {
    if (out_text_used) *out_text_used = 0;
    if (!line.data || line.len <= 0 || (out_cells && max_cells <= 0)) return 0;

    i32 len = (line.len > (isize)I32_MAX) ? I32_MAX : (i32)line.len;
    b32 use_quotes = (delim == (u8)',');
    i32 pos = 0;
    i32 count = 0;
    i32 t_used = 0;

    for (;;) {
        i32 s = pos;
        i32 t_off = t_used;
        b32 quoted = 0;
        if (use_quotes && pos < len && line.data[pos] == '"') {
            quoted = 1;
            pos++;
            while (pos < len) {
                u8 c = line.data[pos++];
                if (c == '"') {
                    if (pos < len && line.data[pos] == '"') {
                        if (text_buf && t_used < text_cap) text_buf[t_used++] = '"';
                        pos++;
                    } else {
                        break;
                    }
                } else if (text_buf && t_used < text_cap) {
                    text_buf[t_used++] = c;
                }
            }
            while (pos < len && line.data[pos] != delim) pos++;
        } else {
            while (pos < len && line.data[pos] != delim) pos++;
            i32 flen = pos - s;
            if (text_buf && text_cap > t_used && flen > 0) {
                i32 copy_n = i32_min(flen, text_cap - t_used);
                mem_copy(text_buf + t_used, line.data + s, (usize)copy_n);
                t_used += copy_n;
            }
        }
        if (out_cells) {
            NoteTblCell cell = { s, pos, t_off, t_used - t_off, quoted };
            out_cells[count] = cell;
        }
        count++;
        if (out_cells && count >= max_cells) break;
        if (pos < len && line.data[pos] == delim) {
            pos++;
            continue;
        }
        break;
    }

    if (out_text_used) *out_text_used = t_used;
    return count;
}

static Str note_tbl_format_cell(Arena *a, Str raw_val, u8 delim) {
    if (!a || !raw_val.data || raw_val.len <= 0) return STR_EMPTY;

    if (delim != (u8)',') {
        u8 *out = arena_push_raw(a, u8, raw_val.len + 1);
        for (isize i = 0; i < raw_val.len; ++i) {
            u8 c = raw_val.data[i];
            out[i] = (c == '\t' || c == '\r' || c == '\n' || c == delim) ? (u8)' ' : c;
        }
        out[raw_val.len] = 0;
        return str_make(out, raw_val.len);
    }

    b32 needs_quote = 0;
    isize quotes = 0;
    for (isize i = 0; i < raw_val.len; ++i) {
        u8 c = raw_val.data[i];
        if (c == '"') quotes++;
        if (c == '"' || c == delim || c == '\r' || c == '\n') needs_quote = 1;
    }
    if (!needs_quote) return str_clone(a, raw_val);

    u8 *out = arena_push_raw(a, u8, raw_val.len + quotes + NOTE_TBL_QUOTE_WRAP_EXTRA);
    isize p = 0;
    out[p++] = '"';
    for (isize i = 0; i < raw_val.len; ++i) {
        u8 c = raw_val.data[i];
        if (c == '"') out[p++] = '"';
        out[p++] = c;
    }
    out[p++] = '"';
    out[p] = 0;
    return str_make(out, p);
}

/* ---- Virtual-Scroll O(1) Column Layout Measurement ---- */

static void note_tbl_measure_layout(const NoteDoc *doc, u8 delim, NoteTableState *ts,
                                    i32 fpx, f32 dpi) {
    if (!doc || !ts) return;

    f32 sc = (dpi > NOTE_TBL_MIN_DPI) ? dpi : 1.0f;
    i32 pad_x = (i32)((f32)NOTE_TBL_COL_PAD_DP * sc + NOTE_TBL_ROUND_HALF);
    i32 min_w = (i32)((f32)NOTE_TBL_COL_MIN_DP * sc + NOTE_TBL_ROUND_HALF);
    i32 max_w = (i32)((f32)NOTE_TBL_COL_MAX_DP * sc + NOTE_TBL_ROUND_HALF);
    i32 sort_w = (i32)((f32)NOTE_TBL_HDR_SORT_ICON_DP * sc + NOTE_TBL_ROUND_HALF);

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *line_buf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u8 *text_buf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i32 *best_w = arena_push(scratch.arena, i32, NOTE_TBL_MAX_COLS);

    i64 total_rows = doc_total_lines(doc);
    i64 first_end = i64_min(total_rows, (i64)NOTE_TBL_SAMPLE_ROWS);
    i64 win_s = i64_max(first_end, ts->scroll_row - (i64)(NOTE_TBL_SAMPLE_ROWS / 2));
    i64 win_e = i64_min(total_rows, win_s + (i64)NOTE_TBL_SAMPLE_ROWS);
    i64 seg_s[2] = { 0, win_s };
    i64 seg_e[2] = { first_end, win_e };
    i32 max_cols = 1;

    for (i32 seg = 0; seg < 2; ++seg) {
        for (i64 r = seg_s[seg]; r < seg_e[seg]; ++r) {
            i64 got = doc_read_line(doc, r, line_buf, NOTE_LINE_READ_CAP, 0, 0);
            if (got <= 0) continue;
            i32 ncells = note_tbl_parse_row(str_make(line_buf, (isize)got), delim,
                                            cells, NOTE_TBL_MAX_COLS,
                                            text_buf, NOTE_TBL_CELL_TEXT_CAP, 0);
            if (ncells > max_cols) max_cols = ncells;
            OS_FontStyle fstyle = (r == 0 && ts->has_header) ? OS_FONT_BOLD : OS_FONT_MONO;
            i32 extra = (r == 0 && ts->has_header) ? sort_w : 0;
            for (i32 c = 0; c < ncells; ++c) {
                if (ts->col_manual[c] || best_w[c] >= max_w) continue;
                Str txt = str_make(text_buf + cells[c].text_off, cells[c].text_len);
                i32 tw = (fpx > 0 && txt.len > 0) ? os_text_width(fstyle, fpx, txt) : 0;
                if (tw + pad_x + extra > best_w[c]) best_w[c] = tw + pad_x + extra;
            }
        }
    }

    ts->col_count = i32_clamp(1, max_cols, NOTE_TBL_MAX_COLS);
    for (i32 c = 0; c < ts->col_count; ++c) {
        if (ts->col_manual[c]) continue;
        char abuf[NOTE_TBL_ALPHA_BUF_CAP];
        Str albl = note_tbl_col_alpha_label(c, abuf, (isize)sizeof(abuf));
        i32 hdr_w = ((fpx > 0) ? os_text_width(OS_FONT_BOLD, fpx, albl) : 0) + pad_x + sort_w;
        ts->col_widths[c] = i32_clamp(min_w, i32_max(best_w[c], hdr_w), max_w);
    }

    ts->layout_gen = doc->edit_gen;
    ts->layout_fpx = fpx;
    scratch_end(scratch);
}

/* ---- Direct Piece-Table Cell & Range Mutations ---- */

static i32 note_tbl_parse_row_arena(Arena *a, Str line, u8 delim, NoteTblCell *cells, u8 **out_text) {
    i32 tcap = (line.len > (isize)NOTE_TBL_CELL_TEXT_CAP)
               ? (i32)line.len : (i32)NOTE_TBL_CELL_TEXT_CAP;
    u8 *text_buf = arena_push_raw(a, u8, (isize)tcap);
    *out_text = text_buf;
    return note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, text_buf, tcap, 0);
}

static inline void note_tbl_buf_push_fmt(Arena *a, NoteTblBuf *b, Str raw_val, u8 delim) {
    Str fmt = note_tbl_format_cell(a, raw_val, delim);
    note_tbl_buf_push(b, fmt.data, (i64)fmt.len);
}

static b32 note_tbl_append_row_cells(NoteDoc *doc, u8 delim, i64 row, i32 start_col,
                                     const Str *vals, i32 val_count, f64 now_sec) {
    i64 missing = row - doc_total_lines(doc) + 1;
    if (missing <= 0) return 0;

    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblBuf out = note_tbl_buf_init(0);
    for (i64 i = 0; i < missing && !out.failed; ++i) note_tbl_buf_push(&out, eol_b, eol_len);
    note_tbl_buf_push_rep(&out, delim, (i64)start_col);
    for (i32 i = 0; i < val_count && !out.failed; ++i) {
        if (i > 0) note_tbl_buf_push_byte(&out, delim);
        note_tbl_buf_push_fmt(scratch.arena, &out, vals[i], delim);
    }
    b32 ok = !out.failed && note_tbl_replace_span(doc, doc->total_bytes, 0,
                                                  out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    return ok;
}

static b32 note_tbl_set_row_cells(NoteDoc *doc, u8 delim, i64 row, i32 start_col,
                                  const Str *vals, i32 val_count, f64 now_sec) {
    if (!doc || row < 0 || start_col < 0 || start_col >= NOTE_TBL_MAX_COLS || val_count <= 0) return 0;
    i32 count = i32_min(val_count, NOTE_TBL_MAX_COLS - start_col);
    if (row >= doc_total_lines(doc)) {
        return vals ? note_tbl_append_row_cells(doc, delim, row, start_col, vals, count, now_sec) : 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i64 lstart = 0;
    i64 lend = 0;
    Str line = note_tbl_read_line_arena(scratch.arena, doc, row, &lstart, &lend);
    i32 ncells = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0);

    if (vals && count == 1) {
        Str fmt = note_tbl_format_cell(scratch.arena, vals[0], delim);
        b32 ok = 0;
        if (start_col < ncells) {
            i64 rep_del = (i64)(cells[start_col].raw_e - cells[start_col].raw_s);
            ok = (rep_del == (i64)fmt.len &&
                  (rep_del == 0 || mem_eq(line.data + cells[start_col].raw_s, fmt.data, (usize)rep_del)))
                 ? 1 : note_tbl_replace_span(doc, lstart + (i64)cells[start_col].raw_s, rep_del,
                                             fmt.data, (i64)fmt.len, now_sec);
        } else {
            i32 pad = (ncells == 0) ? start_col : (start_col - ncells + 1);
            isize ins_len = (isize)pad + fmt.len;
            u8 *ins = arena_push_raw(scratch.arena, u8, ins_len > 0 ? ins_len : 1);
            if (pad > 0) mem_set(ins, delim, (usize)pad);
            if (fmt.len > 0) mem_copy(ins + pad, fmt.data, (usize)fmt.len);
            ok = note_tbl_replace_span(doc, lend, 0, ins, (i64)ins_len, now_sec);
        }
        scratch_end(scratch);
        return ok;
    }

    i32 end_col = start_col + count;
    if (!vals) {
        i32 hi_c = i32_min(end_col - 1, ncells - 1);
        b32 dirty = 0;
        for (i32 c = start_col; c <= hi_c && !dirty; ++c) dirty = (cells[c].raw_e > cells[c].raw_s);
        if (!dirty) {
            scratch_end(scratch);
            return 0;
        }
    }

    i32 final_cols = vals ? i32_max(ncells, end_col) : ncells;
    NoteTblBuf out = note_tbl_buf_init(0);
    for (i32 c = 0; c < final_cols && !out.failed; ++c) {
        if (c > 0) note_tbl_buf_push_byte(&out, delim);
        if (c >= start_col && c < end_col) {
            if (vals) note_tbl_buf_push_fmt(scratch.arena, &out, vals[c - start_col], delim);
        } else if (c < ncells) {
            note_tbl_buf_push_cell(&out, line, cells[c]);
        }
    }
    note_tbl_buf_push_tail(&out, line, cells, ncells);
    b32 ok = !out.failed && note_tbl_replace_span(doc, lstart, lend - lstart,
                                                  out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    return ok;
}

static inline b32 note_tbl_set_cell(NoteDoc *doc, u8 delim, i64 row, i32 col, Str new_val, f64 now_sec) {
    return note_tbl_set_row_cells(doc, delim, row, col, &new_val, 1, now_sec);
}

static b32 note_tbl_clear_range(NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1, f64 now_sec) {
    if (!note_tbl_norm_range(doc, &r0, &c0, &r1, &c1)) return 0;
    b32 any_changed = 0;
    note_undo_begin_group(doc);
    for (i64 r = r0; r <= r1; ++r) {
        if (note_tbl_set_row_cells(doc, delim, r, c0, 0, c1 - c0 + 1, now_sec)) any_changed = 1;
    }
    note_undo_end_group(doc);
    return any_changed;
}

/* ---- Row & Column Structural Edits ---- */

static b32 note_tbl_insert_row(NoteDoc *doc, u8 delim, i64 at_row, i32 col_count, f64 now_sec) {
    if (!doc) return 0;
    i64 total = doc_total_lines(doc);
    at_row = i64_clamp(0, at_row, total);
    i32 ndelims = i32_clamp(0, col_count - 1, NOTE_TBL_MAX_COLS - 1);

    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    u8 row_buf[NOTE_TBL_MAX_COLS + NOTE_TBL_EOL_MAX];
    i64 ins_off = (at_row < total) ? doc_offset_from_line(doc, at_row) : doc->total_bytes;

    u8 last_b = (at_row == total && doc->total_bytes > 0) ? doc_byte_at(doc, doc->total_bytes - 1) : 0;
    b32 prepend_eol = (at_row == total && last_b != '\n' && last_b != '\r');
    if (prepend_eol) {
        mem_copy(row_buf, eol_b, (usize)eol_len);
        if (ndelims > 0) mem_set(row_buf + eol_len, delim, (usize)ndelims);
    } else {
        if (ndelims > 0) mem_set(row_buf, delim, (usize)ndelims);
        mem_copy(row_buf + ndelims, eol_b, (usize)eol_len);
    }
    return note_tbl_replace_span(doc, ins_off, 0, row_buf, (i64)ndelims + eol_len, now_sec);
}

static b32 note_tbl_delete_row(NoteDoc *doc, i64 row, f64 now_sec) {
    if (!doc || doc->total_bytes <= 0 || row < 0 || row >= doc_total_lines(doc)) return 0;

    i64 ls = 0;
    i64 le = 0;
    i64 next_l = 0;
    doc_line_bounds(doc, row, &ls, &le, &next_l);
    i64 del_lo = ls;
    i64 del_hi = next_l;
    if (next_l == le && ls > 0) {
        doc_line_bounds(doc, row - 1, 0, &del_lo, 0);
        del_hi = le;
    }
    return (del_hi > del_lo) ? note_tbl_replace_span(doc, del_lo, del_hi - del_lo, 0, 0, now_sec) : 0;
}

static b32 note_tbl_edit_col(NoteDoc *doc, u8 delim, i32 col, b32 is_insert, f64 now_sec) {
    if (!doc || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    NoteTblDocLines dl;
    if (!note_tbl_load_doc_lines(doc, &dl)) return 0;

    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    NoteTblBuf out = note_tbl_buf_init(dl.src_len + (is_insert ? (i64)dl.line_count : 0));

    b32 changed = 0;
    for (isize r = 0; r < dl.line_count && !out.failed; ++r) {
        if (r > 0) note_tbl_buf_push(&out, eol_b, eol_len);
        Str line = dl.lines[r];
        if (line.len <= 0) continue;

        i32 ncells = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0);
        if (is_insert) {
            changed = 1;
            if (col <= ncells) {
                for (i32 c = 0; c <= ncells && !out.failed; ++c) {
                    if (c > 0) note_tbl_buf_push_byte(&out, delim);
                    if (c != col) note_tbl_buf_push_cell(&out, line, cells[(c < col) ? c : (c - 1)]);
                }
                note_tbl_buf_push_tail(&out, line, cells, ncells);
            } else {
                note_tbl_buf_push(&out, line.data, (i64)line.len);
                note_tbl_buf_push_rep(&out, delim, (i64)(col - ncells + 1));
            }
        } else if (col >= ncells) {
            note_tbl_buf_push(&out, line.data, (i64)line.len);
        } else {
            changed = 1;
            b32 emitted = 0;
            for (i32 c = 0; c < ncells && !out.failed; ++c) {
                if (c == col) continue;
                if (emitted) note_tbl_buf_push_byte(&out, delim);
                note_tbl_buf_push_cell(&out, line, cells[c]);
                emitted = 1;
            }
            note_tbl_buf_push_tail(&out, line, cells, ncells);
        }
    }
    if (!out.failed && dl.has_trailing_eol) note_tbl_buf_push(&out, eol_b, eol_len);

    b32 ok = (changed && !out.failed)
             ? note_tbl_replace_span(doc, 0, doc->total_bytes, out.data, out.len, now_sec) : 0;
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    note_tbl_free_doc_lines(&dl);
    return ok;
}

static inline b32 note_tbl_insert_col(NoteDoc *doc, u8 delim, i32 at_col, f64 now_sec) {
    return note_tbl_edit_col(doc, delim, at_col, 1, now_sec);
}

static inline b32 note_tbl_delete_col(NoteDoc *doc, u8 delim, i32 col, f64 now_sec) {
    return note_tbl_edit_col(doc, delim, col, 0, now_sec);
}

/* ---- Stable Iterative O(N log N) Column Sort ---- */

static i32 note_tbl_sort_cmp(const NoteTblSortRow *a, const NoteTblSortRow *b, b32 desc) {
    if (a->is_empty != b->is_empty) return a->is_empty ? 1 : -1;
    i32 cmp = 0;
    if (!a->is_empty) {
        if (a->is_num && b->is_num) {
            cmp = (a->num_val < b->num_val) ? -1 : ((a->num_val > b->num_val) ? 1 : 0);
        } else {
            isize m = isize_min(a->key.len, b->key.len);
            for (isize i = 0; i < m; ++i) {
                u8 ca = ascii_lower(a->key.data[i]);
                u8 cb = ascii_lower(b->key.data[i]);
                if (ca != cb) {
                    cmp = (i32)ca - (i32)cb;
                    break;
                }
            }
            if (cmp == 0 && a->key.len != b->key.len) cmp = (a->key.len < b->key.len) ? -1 : 1;
        }
        if (desc) cmp = -cmp;
    }
    if (cmp != 0) return cmp;
    return (a->orig_idx < b->orig_idx) ? -1 : ((a->orig_idx > b->orig_idx) ? 1 : 0);
}

static void note_tbl_merge_sort_rows(NoteTblSortRow *arr, NoteTblSortRow *tmp,
                                     isize count, b32 desc) {
    for (isize w = 1; w < count; w *= NOTE_TBL_GROW_FACTOR) {
        for (isize i = 0; i < count; i += w * NOTE_TBL_GROW_FACTOR) {
            isize mid = isize_min(i + w, count);
            isize right = isize_min(i + w * NOTE_TBL_GROW_FACTOR, count);
            isize a = i;
            isize b = mid;
            isize k = i;
            while (a < mid && b < right) {
                tmp[k++] = (note_tbl_sort_cmp(&arr[a], &arr[b], desc) <= 0) ? arr[a++] : arr[b++];
            }
            while (a < mid) tmp[k++] = arr[a++];
            while (b < right) tmp[k++] = arr[b++];
        }
        mem_copy(arr, tmp, (usize)count * sizeof(NoteTblSortRow));
    }
}

static b32 note_tbl_sort_by_col(NoteDoc *doc, u8 delim, i32 col, b32 desc, b32 has_header, f64 now_sec) {
    if (!doc || col < 0 || col >= NOTE_TBL_MAX_COLS ||
        doc->total_bytes <= 0 || doc->total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) {
        return 0;
    }
    NoteTblDocLines dl;
    if (!note_tbl_load_doc_lines(doc, &dl)) return 0;

    isize start_row = has_header ? 1 : 0;
    isize sort_count = (dl.line_count > start_row) ? (dl.line_count - start_row) : 0;
    if (sort_count <= 1) {
        note_tbl_free_doc_lines(&dl);
        return 1;
    }

    NoteTblSortRow *rows = (NoteTblSortRow *)os_mem_alloc(
        (usize)sort_count * NOTE_TBL_GROW_FACTOR * sizeof(NoteTblSortRow));
    if (!rows) {
        note_tbl_free_doc_lines(&dl);
        return 0;
    }
    NoteTblSortRow *tmp = rows + sort_count;

    Arena key_arena = arena_create(KB(NOTE_TBL_KEY_ARENA_KB));
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    u8 *text_buf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);

    for (isize i = 0; i < sort_count; ++i) {
        Str line = dl.lines[start_row + i];
        i32 ncells = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS,
                                        text_buf, NOTE_TBL_CELL_TEXT_CAP, 0);
        Str key = STR_EMPTY;
        if (col < ncells) {
            key = cells[col].quoted
                  ? str_clone(&key_arena, str_make(text_buf + cells[col].text_off, cells[col].text_len))
                  : str_make(line.data + cells[col].raw_s, (isize)(cells[col].raw_e - cells[col].raw_s));
        }
        f64 nv = 0.0;
        b32 empty = (str_trim(key).len == 0);
        b32 is_num = !empty && note_tbl_str_is_numeric(key, &nv);
        NoteTblSortRow sr = { line, key, nv, is_num, empty, i };
        rows[i] = sr;
    }

    note_tbl_merge_sort_rows(rows, tmp, sort_count, desc);

    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    NoteTblBuf out = note_tbl_buf_init(dl.src_len + (i64)dl.line_count);
    for (isize i = 0; i < dl.line_count && !out.failed; ++i) {
        if (i > 0) note_tbl_buf_push(&out, eol_b, eol_len);
        Str ln = (i < start_row) ? dl.lines[i] : rows[i - start_row].line;
        note_tbl_buf_push(&out, ln.data, (i64)ln.len);
    }
    if (!out.failed && dl.has_trailing_eol) note_tbl_buf_push(&out, eol_b, eol_len);

    b32 ok = (!out.failed && out.len == dl.src_len && mem_eq(out.data, dl.src, (usize)out.len))
             ? 1 : (!out.failed && note_tbl_replace_span(doc, 0, doc->total_bytes,
                                                         out.data, out.len, now_sec));
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    arena_destroy(&key_arena);
    os_mem_free(rows);
    note_tbl_free_doc_lines(&dl);
    return ok;
}

/* ---- Spreadsheet Clipboard Copy & Auto-Detected Paste ---- */

static Str note_tbl_copy_range(Arena *a, const NoteDoc *doc, u8 delim,
                               i64 r0, i32 c0, i64 r1, i32 c1) {
    if (!a || !note_tbl_norm_range(doc, &r0, &c0, &r1, &c1)) return STR_EMPTY;

    ArenaTemp scratch = scratch_begin(&a, 1);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    NoteTblBuf out = note_tbl_buf_init(0);

    for (i64 r = r0; r <= r1 && !out.failed; ++r) {
        if (r > r0) note_tbl_buf_push_byte(&out, '\n');
        ArenaTemp row_tmp = arena_temp_begin(scratch.arena);
        Str line = note_tbl_read_line_arena(scratch.arena, doc, r, 0, 0);
        u8 *text_buf = 0;
        i32 ncells = note_tbl_parse_row_arena(scratch.arena, line, delim, cells, &text_buf);
        for (i32 c = c0; c <= c1 && !out.failed; ++c) {
            if (c > c0) note_tbl_buf_push_byte(&out, '\t');
            if (c < ncells && cells[c].text_len > 0) {
                note_tbl_buf_push(&out, text_buf + cells[c].text_off, (i64)cells[c].text_len);
            }
        }
        arena_temp_end(row_tmp);
    }

    Str res = (!out.failed && out.len > 0)
              ? str_clone(a, str_make(out.data, (isize)out.len)) : STR_EMPTY;
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    return res;
}

static b32 note_tbl_paste_range(NoteDoc *doc, u8 delim, i64 start_row, i32 start_col,
                                Str clip_text, f64 now_sec) {
    if (!doc || start_row < 0 || start_col < 0 || start_col >= NOTE_TBL_MAX_COLS ||
        !clip_text.data || clip_text.len <= 0) {
        return 0;
    }

    i64 clip_len = (i64)clip_text.len;
    if (clip_len > 0 && clip_text.data[clip_len - 1] == '\n') clip_len--;
    if (clip_len > 0 && clip_text.data[clip_len - 1] == '\r') clip_len--;
    if (clip_len <= 0) return 0;

    b32 has_tab = 0;
    b32 has_comma = 0;
    for (i64 i = 0; i < clip_len; ++i) {
        if (clip_text.data[i] == '\t') has_tab = 1;
        else if (clip_text.data[i] == ',') has_comma = 1;
    }
    b32 split_cells = has_tab || (delim == (u8)',' && has_comma);
    u8 clip_delim = has_tab ? (u8)'\t' : delim;

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *pcells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    Str *vals = arena_push_raw(scratch.arena, Str, NOTE_TBL_MAX_COLS);
    b32 any_ok = 0;

    note_undo_begin_group(doc);
    i64 p = 0;
    for (i64 row = start_row; ; ++row) {
        i64 prev_p = p;
        Str line = note_tbl_next_line(clip_text.data, clip_len, &p);
        b32 had_eol = (p > prev_p + (i64)line.len);
        ArenaTemp line_tmp = arena_temp_begin(scratch.arena);
        if (!split_cells) {
            if (note_tbl_set_cell(doc, delim, row, start_col, line, now_sec)) any_ok = 1;
        } else {
            u8 *ptext = 0;
            i32 ncells = note_tbl_parse_row_arena(scratch.arena, line, clip_delim, pcells, &ptext);
            i32 n = i32_min(ncells, NOTE_TBL_MAX_COLS - start_col);
            for (i32 c = 0; c < n; ++c) vals[c] = str_make(ptext + pcells[c].text_off, pcells[c].text_len);
            if (n <= 0) {
                if (note_tbl_set_cell(doc, delim, row, start_col, STR_EMPTY, now_sec)) any_ok = 1;
            } else if (note_tbl_set_row_cells(doc, delim, row, start_col, vals, n, now_sec)) {
                any_ok = 1;
            }
        }
        arena_temp_end(line_tmp);
        if (!had_eol) break;
    }
    note_undo_end_group(doc);
    scratch_end(scratch);
    return any_ok;
}
