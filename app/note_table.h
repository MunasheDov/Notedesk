#pragma once

/*
 * app/note_table.h — Pure-C RFC-4180 CSV / TSV Table Data Engine (Pure C11).
 *
 * - Virtual-scroll O(1) column layout measurement & exact piece indexing before splice.
 * - Single-span O(N) bulk clear/paste, multi-line quoted-field guards, iterative O(N log N)
 *   stable merge sort, and atomic column auto-formatting & cleanup rules engine.
 * - Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_types.h"
#include "app/note_sheet_date.h"

enum {
    NOTE_TBL_EOL_MAX = 2, NOTE_TBL_SCRATCH_EDIT_MAX = 65536, NOTE_TBL_SAMPLE_ROWS = 64,
    NOTE_TBL_CELL_TEXT_CAP = 16384, NOTE_TBL_ALPHA_BASE = 26, NOTE_TBL_ALPHA_BUF_CAP = 16,
    NOTE_TBL_GROW_INIT_CAP = 4096, NOTE_TBL_GROW_FACTOR = 2, NOTE_TBL_KEY_ARENA_KB = 64,
    NOTE_TBL_MAX_BATCH_BYTES = 32 * 1024 * 1024, NOTE_TBL_SORT_MAX_ROWS = 1048576,
    NOTE_TBL_COL_PAD_DP = 24, NOTE_TBL_COL_MIN_DP = 72, NOTE_TBL_COL_MAX_DP = 320,
    NOTE_TBL_HDR_SORT_ICON_DP = 18, NOTE_TBL_QUOTE_WRAP_EXTRA = 3, NOTE_TBL_NUM_BUF_CAP = 64,
    NOTE_TBL_DATE_YEAR_MIN = 1000, NOTE_TBL_DATE_YEAR_MAX = 9999, NOTE_TBL_DATE_MON_MAX = 12,
    NOTE_TBL_DATE_DAY_MAX = 31, NOTE_TBL_DEC_BASE = 10, NOTE_TBL_DEC_GROUP = 3,
    NOTE_TBL_FMT_DEC_NUM = 2, NOTE_TBL_FMT_DEC_PCT = 1, NOTE_TBL_HASH_MIN_CAP = 16,
    NOTE_TBL_UTF8_EUR_B0 = 0xE2, NOTE_TBL_UTF8_EUR_B1 = 0x82, NOTE_TBL_UTF8_EUR_B2 = 0xAC,
    NOTE_TBL_UTF8_GBP_B0 = 0xC2, NOTE_TBL_UTF8_GBP_B1 = 0xA3, NOTE_TBL_UTF8_JPY_B1 = 0xA5,
    NOTE_TBL_RULE_TRIM = 0, NOTE_TBL_RULE_UPPER = 1, NOTE_TBL_RULE_LOWER = 2,
    NOTE_TBL_RULE_TITLE = 3, NOTE_TBL_RULE_FILL_DOWN = 4, NOTE_TBL_RULE_DEDUPE_ROW = 5,
    NOTE_TBL_RULE_DROP_EMPTY = 6, NOTE_TBL_EVAL_CAP = 128,
};

typedef u8 NoteTblSortStatus;
enum {
    NOTE_TBL_SORT_ERR = 0, NOTE_TBL_SORT_CHANGED = 1, NOTE_TBL_SORT_UNCHANGED = 2,
    NOTE_TBL_SORT_ML_QUOTES = 3, NOTE_TBL_SORT_TOO_BIG = 4,
};

static const f32 NOTE_TBL_ROUND_HALF = 0.5f, NOTE_TBL_MIN_DPI = 0.5f;
static const f64 NOTE_TBL_FMT_MAX_V = 1.0e13, NOTE_TBL_PCT_SCALE = 100.0, NOTE_TBL_ROUND_F64 = 0.5;

typedef struct { i32 raw_s, raw_e, text_off, text_len; b32 quoted; } NoteTblCell;
typedef struct { u8 *data; i64 len, cap, max_cap; b32 failed; } NoteTblBuf;
typedef struct { u8 *src; i64 src_len; Str *lines; isize line_count; b32 has_trailing_eol; } NoteTblDocLines;
typedef struct { Str line, key; f64 num_val; b32 is_num, is_empty; isize orig_idx; } NoteTblSortRow;
typedef struct { u64 hash; Str key; b32 used; } NoteTblDedupeSlot;

static inline u8 note_tbl_delim(SynLang lang) { return (lang == SYN_LANG_TSV) ? (u8)'\t' : (u8)','; }

/* ---- Internal Buffer, EOL & Undoable Piece-Table Helpers ---- */

static inline b32 note_tbl_fail_flag(b32 *f) { return (f ? (*f = 1) : 0), 0; }
static i64 note_tbl_eol_bytes(NoteEol eol, u8 out[NOTE_TBL_EOL_MAX]) {
    out[0] = (eol == NOTE_EOL_LF) ? '\n' : '\r';
    out[1] = '\n';
    return (eol == NOTE_EOL_CRLF) ? NOTE_TBL_EOL_MAX : 1;
}
static b32 note_tbl_buf_reserve(NoteTblBuf *b, i64 add) {
    if (b->failed || add < 0 || add > b->max_cap - b->len) return note_tbl_fail_flag(&b->failed);
    i64 need = b->len + add;
    if (need <= b->cap) return 1;
    i64 cap = (b->cap > 0) ? b->cap : (i64)NOTE_TBL_GROW_INIT_CAP;
    while (cap < need) cap = (cap >= b->max_cap / NOTE_TBL_GROW_FACTOR) ? b->max_cap : (cap * NOTE_TBL_GROW_FACTOR);
    u8 *nb = (u8 *)os_mem_realloc(b->data, (usize)cap);
    if (!nb) return note_tbl_fail_flag(&b->failed);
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
    u8 *d = note_tbl_buf_grow(b, len);
    if (d) mem_copy(d, src, (usize)len);
}
static inline void note_tbl_buf_push_str(NoteTblBuf *b, Str s) { note_tbl_buf_push(b, s.data, (i64)s.len); }
static inline void note_tbl_buf_push_byte(NoteTblBuf *b, u8 ch) { note_tbl_buf_push(b, &ch, 1); }
static inline void note_tbl_buf_push_rep(NoteTblBuf *b, u8 ch, i64 count) {
    u8 *d = note_tbl_buf_grow(b, count);
    if (d) mem_set(d, ch, (usize)count);
}
static inline void note_tbl_buf_push_cell(NoteTblBuf *b, Str line, NoteTblCell cell) { if (cell.raw_e > cell.raw_s) note_tbl_buf_push(b, line.data + cell.raw_s, (i64)(cell.raw_e - cell.raw_s)); }
static inline void note_tbl_buf_push_tail(NoteTblBuf *b, Str line, const NoteTblCell *cells, i32 nc) {
    if (!b->failed && nc > 0 && cells[nc - 1].raw_e < (i32)line.len) note_tbl_buf_push(b, line.data + cells[nc - 1].raw_e, (i64)line.len - (i64)cells[nc - 1].raw_e);
}
static inline void note_tbl_buf_free(NoteTblBuf *b) {
    if (b) os_mem_free(b->data);
    if (b) mem_zero(b, sizeof(*b));
}
static Str note_tbl_next_line(const u8 *src, i64 len, i64 *io_pos) {
    i64 ls = *io_pos, p = ls;
    while (p < len && src[p] != '\r' && src[p] != '\n') p++;
    Str res = str_make(src + ls, (isize)(p - ls));
    if (p < len) p += (src[p] == '\r' && p + 1 < len && src[p + 1] == '\n') ? NOTE_TBL_EOL_MAX : 1;
    *io_pos = p;
    return res;
}
static void note_tbl_ensure_row_indexed(NoteDoc *doc, i64 row) {
    if (!doc || doc->fully_indexed || row < 0) return;
    while (!doc->fully_indexed) {
        i64 known = 0;
        b32 unidx = 0;
        for (i32 i = 0; i < doc->piece_count; ++i) {
            if (!doc->pieces[i].lf_known) {
                unidx = 1;
                break;
            }
            known += doc->pieces[i].lf_count;
            if (known > row + 1) return;
        }
        if (!unidx || !doc_index_step(doc, (i64)NOTE_PIECE_CHUNK_BYTES)) break;
    }
}
static b32 note_tbl_norm_range(const NoteDoc *doc, i64 *r0, i32 *c0, i64 *r1, i32 *c1) {
    if (!doc) return 0;
    i64 ra = i64_min(*r0, *r1), rb = i64_max(*r0, *r1), total = doc_total_lines(doc);
    i32 ca = i32_clamp(0, i32_min(*c0, *c1), NOTE_TBL_MAX_COLS - 1);
    i32 cb = i32_clamp(ca, i32_max(*c0, *c1), NOTE_TBL_MAX_COLS - 1);
    if (ra >= total) return 0;
    *r0 = i64_max(0, ra);
    *r1 = i64_min(rb, total - 1);
    *c0 = ca;
    *c1 = cb;
    return 1;
}
static b32 note_tbl_replace_span(NoteDoc *d, i64 off, i64 del_len, const u8 *ins, i64 ins_len, f64 now_sec) {
    if (!d || (ins_len > 0 && !ins)) return 0;
    if (ins_len < 0) ins_len = 0;
    off = i64_clamp(0, off, d->total_bytes);
    del_len = i64_clamp(0, del_len, d->total_bytes - off);
    if (del_len == 0 && ins_len == 0) return 1;
    i64 cur_b = d->cursor, anc_b = d->sel_anchor;
    b32 sel_b = d->has_sel, heap_del = 0;
    b32 can_undo = (del_len <= (i64)UNDO_MAX_BLOB_BYTES && ins_len <= (i64)UNDO_MAX_BLOB_BYTES &&
                    del_len + ins_len <= (i64)UNDO_MAX_BLOB_BYTES);
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *del_buf = 0;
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
static Str note_tbl_read_line_arena(Arena *a, const NoteDoc *doc, i64 row, i64 *out_s, i64 *out_e) {
    i64 ls = 0, le = 0;
    doc_line_bounds(doc, row, &ls, &le, 0);
    if (out_s) *out_s = ls;
    if (out_e) *out_e = le;
    i64 len = le - ls;
    if (len <= 0 || len > (i64)NOTE_TBL_MAX_BATCH_BYTES) return STR_EMPTY;
    u8 *buf = arena_push_raw(a, u8, (isize)len);
    return str_make(buf, (isize)doc_read_bytes(doc, ls, buf, len));
}
static inline void note_tbl_free_doc_lines(NoteTblDocLines *dl) {
    if (!dl) return;
    os_mem_free(dl->src);
    os_mem_free(dl->lines);
    mem_zero(dl, sizeof(*dl));
}
static b32 note_tbl_load_doc_checked(const NoteDoc *doc, u8 delim, NoteTblDocLines *out, b32 *out_ml_q) {
    mem_zero(out, sizeof(*out));
    if (out_ml_q) *out_ml_q = 0;
    if (!doc || doc->total_bytes <= 0 || doc->total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) return 0;
    u8 *src = (u8 *)os_mem_alloc((usize)doc->total_bytes);
    if (!src) return 0;
    i64 got = doc_read_bytes(doc, 0, src, doc->total_bytes);
    isize nlines = 0, li = 0;
    if (got == doc->total_bytes) for (i64 p = 0; p < got; nlines++) (void)note_tbl_next_line(src, got, &p);
    Str *lines = (nlines > 0 && nlines <= (isize)NOTE_TBL_SORT_MAX_ROWS) ? (Str *)os_mem_alloc((usize)nlines * sizeof(Str)) : 0;
    if (!lines) {
        os_mem_free(src);
        return 0;
    }
    for (i64 p = 0; p < got && li < nlines; ) lines[li++] = note_tbl_next_line(src, got, &p);
    *out = (NoteTblDocLines){ src, got, lines, li, (src[got - 1] == '\n' || src[got - 1] == '\r') };
    for (isize r = 0; delim == (u8)',' && r < li; ++r) {
        isize q = 0;
        for (isize i = 0; i < lines[r].len; ++i) q += (lines[r].data[i] == '"') ? 1 : 0;
        if ((q & 1) != 0) {
            note_tbl_free_doc_lines(out);
            return note_tbl_fail_flag(out_ml_q);
        }
    }
    return 1;
}
static u8 *note_tbl_read_row_span(NoteDoc *doc, i64 r0, i64 r1, i64 max_total,
                                  i64 *out_s, i64 *out_len, b32 *out_too_big) {
    *out_s = doc->total_bytes;
    *out_len = 0;
    if (r1 < r0) return 0;
    note_tbl_ensure_row_indexed(doc, r1);
    i64 ss = 0, se = 0;
    doc_line_bounds(doc, r0, &ss, 0, 0);
    doc_line_bounds(doc, r1, 0, &se, 0);
    i64 slen = se - ss;
    *out_s = ss;
    *out_len = slen;
    if (slen <= 0) return 0;
    if (slen > (i64)NOTE_TBL_SORT_MAX_BYTES || slen > max_total) return (u8 *)(uptr)note_tbl_fail_flag(out_too_big);
    u8 *src = (u8 *)os_mem_alloc((usize)slen);
    if (!src || doc_read_bytes(doc, ss, src, slen) != slen) {
        os_mem_free(src);
        *out_len = -1;
        return 0;
    }
    return src;
}

/* ---- Column Labels, Strict Numeric & RFC-4180 Parser / Formatter ---- */

static inline Str note_tbl_col_alpha_label(i32 col, char *buf, isize cap) {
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
static inline b32 note_tbl_num_push(char *dst, isize *len, u8 ch) {
    if (*len + 1 >= (isize)NOTE_TBL_NUM_BUF_CAP) return 0;
    dst[(*len)++] = (char)ch;
    return 1;
}
static b32 note_tbl_parse_loose_num(Str s, f64 *out_val, b32 *out_was_pct) {
    if (out_was_pct) *out_was_pct = 0;
    s = str_trim(s);
    if (!s.data || s.len <= 0) return 0;
    b32 neg = 0, has_sign = 0, has_curr = 0, any = 0, used_comma = 0;
    isize lo = 0, hi = s.len;
    if (hi - lo >= NOTE_TBL_EOL_MAX && s.data[lo] == '(' && s.data[hi - 1] == ')') {
        neg = has_sign = 1;
        lo++;
        hi--;
    }
    for (i32 pass = 0; pass < NOTE_TBL_EOL_MAX; ++pass) {
        while (lo < hi && ascii_is_space(s.data[lo])) lo++;
        if (!has_sign && lo < hi && (s.data[lo] == '-' || s.data[lo] == '+')) {
            neg = (s.data[lo++] == '-') ? 1 : 0;
            has_sign = 1;
            while (lo < hi && ascii_is_space(s.data[lo])) lo++;
        }
        if (!has_curr && lo < hi) {
            isize cskip = (s.data[lo] == '$') ? 1
                        : ((lo + NOTE_TBL_EOL_MAX <= hi && s.data[lo] == NOTE_TBL_UTF8_GBP_B0 &&
                            (s.data[lo + 1] == NOTE_TBL_UTF8_GBP_B1 || s.data[lo + 1] == NOTE_TBL_UTF8_JPY_B1)) ? NOTE_TBL_EOL_MAX
                        : ((lo + NOTE_TBL_DEC_GROUP <= hi && s.data[lo] == NOTE_TBL_UTF8_EUR_B0 &&
                            s.data[lo + 1] == NOTE_TBL_UTF8_EUR_B1 && s.data[lo + 2] == NOTE_TBL_UTF8_EUR_B2) ? NOTE_TBL_DEC_GROUP : 0));
            lo += cskip;
            if (cskip > 0) has_curr = 1;
        }
    }
    while (hi > lo && ascii_is_space(s.data[hi - 1])) hi--;
    if (hi > lo && s.data[hi - 1] == '%' && !has_curr) {
        if (out_was_pct) *out_was_pct = 1;
        for (hi--; hi > lo && ascii_is_space(s.data[hi - 1]); ) hi--;
    }
    char clean[NOTE_TBL_NUM_BUF_CAP];
    isize clen = 0, i = lo, grp = 0;
    if (neg) clean[clen++] = '-';
    for (; i < hi && (ascii_is_digit(s.data[i]) || s.data[i] == ','); ++i) {
        if (s.data[i] == ',') {
            if (grp == 0 || (!used_comma && grp > NOTE_TBL_DEC_GROUP) || (used_comma && grp != NOTE_TBL_DEC_GROUP)) return 0;
            used_comma = 1;
            grp = 0;
        } else {
            if (!note_tbl_num_push(clean, &clen, s.data[i])) return 0;
            any = 1;
            grp++;
        }
    }
    if (used_comma && grp != NOTE_TBL_DEC_GROUP) return 0;
    if (i < hi && s.data[i] == '.') {
        if (!note_tbl_num_push(clean, &clen, s.data[i++])) return 0;
        for (; i < hi && ascii_is_digit(s.data[i]); any = 1) if (!note_tbl_num_push(clean, &clen, s.data[i++])) return 0;
    }
    if (!any) return 0;
    if (i < hi && (s.data[i] == 'e' || s.data[i] == 'E')) {
        if (!note_tbl_num_push(clean, &clen, s.data[i++])) return 0;
        if (i < hi && (s.data[i] == '-' || s.data[i] == '+') && !note_tbl_num_push(clean, &clen, s.data[i++])) return 0;
        isize de = i;
        while (i < hi && ascii_is_digit(s.data[i])) if (!note_tbl_num_push(clean, &clen, s.data[i++])) return 0;
        if (i == de) return 0;
    }
    if (i != hi) return 0;
    clean[clen] = 0;
    return str_parse_f64(str_make(clean, clen), out_val);
}
static inline b32 note_tbl_str_is_numeric(Str s, f64 *out_val) { return note_tbl_parse_loose_num(s, out_val, 0); }
static i32 note_tbl_parse_row(Str line, u8 delim, NoteTblCell *out_cells, i32 max_cells,
                              u8 *text_buf, i32 text_cap, i32 *out_text_used) {
    if (out_text_used) *out_text_used = 0;
    if (!line.data || line.len <= 0 || (out_cells && max_cells <= 0)) return 0;
    i32 len = (line.len > (isize)I32_MAX) ? I32_MAX : (i32)line.len, pos = 0, count = 0, t_used = 0;
    b32 use_quotes = (delim == (u8)',');
    for (;;) {
        i32 s = pos, t_off = t_used;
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
                    } else break;
                } else if (text_buf && t_used < text_cap) text_buf[t_used++] = c;
            }
            while (pos < len && line.data[pos] != delim) pos++;
        } else {
            while (pos < len && line.data[pos] != delim) pos++;
            if (text_buf && text_cap > t_used && pos > s) {
                i32 cn = i32_min(pos - s, text_cap - t_used);
                mem_copy(text_buf + t_used, line.data + s, (usize)cn);
                t_used += cn;
            }
        }
        if (out_cells) out_cells[count] = (NoteTblCell){ s, pos, t_off, t_used - t_off, quoted };
        count++;
        if (out_cells && count >= max_cells) break;
        if (pos >= len || line.data[pos] != delim) break;
        pos++;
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
        if (raw_val.data[i] == '"') out[p++] = '"';
        out[p++] = raw_val.data[i];
    }
    out[p++] = '"';
    out[p] = 0;
    return str_make(out, p);
}

/* ---- Virtual-Scroll O(1) Column Layout Measurement ---- */

static void note_tbl_measure_layout(const NoteDoc *doc, u8 delim, NoteTableState *ts, i32 fpx, f32 dpi) {
    if (!doc || !ts) return;
    f32 sc = (dpi > NOTE_TBL_MIN_DPI) ? dpi : 1.0f;
    i32 pad_x = (i32)((f32)NOTE_TBL_COL_PAD_DP * sc + NOTE_TBL_ROUND_HALF), min_w = (i32)((f32)NOTE_TBL_COL_MIN_DP * sc + NOTE_TBL_ROUND_HALF);
    i32 max_w = (i32)((f32)NOTE_TBL_COL_MAX_DP * sc + NOTE_TBL_ROUND_HALF), sort_w = (i32)((f32)NOTE_TBL_HDR_SORT_ICON_DP * sc + NOTE_TBL_ROUND_HALF);
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *line_buf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP), *text_buf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    char *ev_buf = arena_push_raw(scratch.arena, char, NOTE_TBL_EVAL_CAP);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i32 *best_w = arena_push(scratch.arena, i32, NOTE_TBL_MAX_COLS), max_cols = 1;
    i64 total_rows = doc_total_lines(doc), first_end = i64_min(total_rows, (i64)NOTE_TBL_SAMPLE_ROWS);
    i64 win_s = i64_max(first_end, ts->scroll_row - (i64)(NOTE_TBL_SAMPLE_ROWS / 2));
    i64 seg_s[2] = { 0, win_s }, seg_e[2] = { first_end, i64_min(total_rows, win_s + (i64)NOTE_TBL_SAMPLE_ROWS) };
    for (i32 seg = 0; seg < 2; ++seg) {
        for (i64 r = seg_s[seg]; r < seg_e[seg]; ++r) {
            i64 got = doc_read_line(doc, r, line_buf, NOTE_LINE_READ_CAP, 0, 0);
            if (got <= 0) continue;
            i32 nc = note_tbl_parse_row(str_make(line_buf, (isize)got), delim,
                                        cells, NOTE_TBL_MAX_COLS, text_buf, NOTE_TBL_CELL_TEXT_CAP, 0);
            if (nc > max_cols) max_cols = nc;
            OS_FontStyle fs = (r == 0 && ts->has_header) ? OS_FONT_BOLD : OS_FONT_MONO;
            i32 extra = (r == 0 && ts->has_header) ? sort_w : 0;
            for (i32 c = 0; c < nc; ++c) {
                if (ts->col_manual[c] || best_w[c] >= max_w) continue;
                Str txt = str_make(text_buf + cells[c].text_off, cells[c].text_len);
                if (!(r == 0 && ts->has_header) && txt.len >= 2 && txt.data[0] == '=') {
                    Str ev = note_sheet_eval_cell_at_pub(doc, delim, txt, r, c, ts->has_header, ev_buf, (isize)NOTE_TBL_EVAL_CAP);
                    if (ev.len > 0) txt = note_sheet_format_eval_pub(ev, ts->col_fmt[c], ev_buf, (isize)NOTE_TBL_EVAL_CAP);
                }
                i32 tw = (fpx > 0 && txt.len > 0) ? os_text_width(fs, fpx, txt) : 0;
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

/* ---- Direct Piece-Table Cell & Single-Span Range Mutations ---- */

static i32 note_tbl_parse_row_arena(Arena *a, Str line, u8 delim, NoteTblCell *cells, u8 **out_text) {
    i32 tcap = (line.len > (isize)NOTE_TBL_CELL_TEXT_CAP) ? (i32)line.len : (i32)NOTE_TBL_CELL_TEXT_CAP;
    *out_text = arena_push_raw(a, u8, (isize)tcap);
    return note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, *out_text, tcap, 0);
}
static void note_tbl_emit_row_merged(Arena *a, NoteTblBuf *out, Str orig_line, u8 delim,
                                     const NoteTblCell *orig_cells, i32 orig_ncells,
                                     i32 start_col, const Str *vals, i32 val_count) {
    i32 end_col = start_col + val_count, final_cols = vals ? i32_max(orig_ncells, end_col) : orig_ncells;
    for (i32 c = 0; c < final_cols && !out->failed; ++c) {
        if (c > 0) note_tbl_buf_push_byte(out, delim);
        if (c >= start_col && c < end_col) {
            if (vals) note_tbl_buf_push_str(out, note_tbl_format_cell(a, vals[c - start_col], delim));
        } else if (c < orig_ncells) note_tbl_buf_push_cell(out, orig_line, orig_cells[c]);
    }
    note_tbl_buf_push_tail(out, orig_line, orig_cells, orig_ncells);
}
static b32 note_tbl_set_cell(NoteDoc *doc, u8 delim, i64 row, i32 col, Str new_val, f64 now_sec) {
    if (!doc || row < 0 || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    note_tbl_ensure_row_indexed(doc, row);
    ArenaTemp scratch = scratch_begin(0, 0);
    i64 total = doc_total_lines(doc);
    if (row >= total) {
        u8 eol_b[NOTE_TBL_EOL_MAX];
        i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
        NoteTblBuf out = note_tbl_buf_init(0);
        for (i64 i = 0; i < row - total + 1 && !out.failed; ++i) note_tbl_buf_push(&out, eol_b, eol_len);
        note_tbl_buf_push_rep(&out, delim, (i64)col);
        note_tbl_buf_push_str(&out, note_tbl_format_cell(scratch.arena, new_val, delim));
        b32 ok = !out.failed && note_tbl_replace_span(doc, doc->total_bytes, 0, out.data, out.len, now_sec);
        note_tbl_buf_free(&out);
        scratch_end(scratch);
        return ok;
    }
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i64 lstart = 0, lend = 0;
    Str line = note_tbl_read_line_arena(scratch.arena, doc, row, &lstart, &lend);
    i32 ncells = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0);
    Str fmt = note_tbl_format_cell(scratch.arena, new_val, delim);
    b32 ok = 0;
    if (col < ncells) {
        i64 rep_del = (i64)(cells[col].raw_e - cells[col].raw_s);
        ok = (rep_del == (i64)fmt.len &&
              (rep_del == 0 || mem_eq(line.data + cells[col].raw_s, fmt.data, (usize)rep_del)))
             ? 1 : note_tbl_replace_span(doc, lstart + (i64)cells[col].raw_s, rep_del, fmt.data, (i64)fmt.len, now_sec);
    } else {
        i32 pad = (ncells == 0) ? col : (col - ncells + 1);
        isize ins_len = (isize)pad + fmt.len;
        u8 *ins = arena_push_raw(scratch.arena, u8, ins_len > 0 ? ins_len : 1);
        if (pad > 0) mem_set(ins, delim, (usize)pad);
        if (fmt.len > 0) mem_copy(ins + pad, fmt.data, (usize)fmt.len);
        ok = note_tbl_replace_span(doc, lend, 0, ins, (i64)ins_len, now_sec);
    }
    scratch_end(scratch);
    return ok;
}
static b32 note_tbl_clear_range_ex(NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1,
                                   f64 now_sec, b32 *out_too_big) {
    if (out_too_big) *out_too_big = 0;
    if (!note_tbl_norm_range(doc, &r0, &c0, &r1, &c1)) return 0;
    if (r1 - r0 + 1 > (i64)NOTE_TBL_SORT_MAX_ROWS) return note_tbl_fail_flag(out_too_big);
    i64 span_s = 0, span_len = 0, pos = 0;
    u8 *src = note_tbl_read_row_span(doc, r0, r1, (i64)NOTE_TBL_SORT_MAX_BYTES, &span_s, &span_len, out_too_big);
    if (!src) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    NoteTblBuf out = note_tbl_buf_init(span_len);
    b32 any_changed = 0;
    for (i64 r = r0; r <= r1 && !out.failed; ++r) {
        i64 ls = pos;
        Str line = note_tbl_next_line(src, span_len, &pos);
        i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0), hi_c = i32_min(c1, nc - 1);
        b32 dirty = 0;
        for (i32 c = c0; c <= hi_c && !dirty; ++c) dirty = (cells[c].raw_e > cells[c].raw_s);
        if (dirty) {
            any_changed = 1;
            note_tbl_emit_row_merged(scratch.arena, &out, line, delim, cells, nc, c0, 0, c1 - c0 + 1);
        } else note_tbl_buf_push_str(&out, line);
        i64 eol_s = ls + (i64)line.len;
        if (pos > eol_s) note_tbl_buf_push(&out, src + eol_s, pos - eol_s);
    }
    b32 ok = (any_changed && !out.failed) ? note_tbl_replace_span(doc, span_s, span_len, out.data, out.len, now_sec) : 0;
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    os_mem_free(src);
    return ok;
}
static inline b32 note_tbl_clear_range(NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1, f64 now_sec) { return note_tbl_clear_range_ex(doc, delim, r0, c0, r1, c1, now_sec, 0); }

/* ---- Row & Column Structural Edits ---- */

static b32 note_tbl_insert_row(NoteDoc *doc, u8 delim, i64 at_row, i32 col_count, f64 now_sec) {
    if (!doc) return 0;
    note_tbl_ensure_row_indexed(doc, at_row);
    i64 total = doc_total_lines(doc);
    at_row = i64_clamp(0, at_row, total);
    i32 ndelims = i32_clamp(0, col_count - 1, NOTE_TBL_MAX_COLS - 1);
    u8 eol_b[NOTE_TBL_EOL_MAX], row_buf[NOTE_TBL_MAX_COLS + NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    i64 ins_off = (at_row < total) ? doc_offset_from_line(doc, at_row) : doc->total_bytes;
    u8 last_b = (at_row == total && doc->total_bytes > 0) ? doc_byte_at(doc, doc->total_bytes - 1) : 0;
    if (at_row == total && last_b != '\n' && last_b != '\r') {
        mem_copy(row_buf, eol_b, (usize)eol_len);
        if (ndelims > 0) mem_set(row_buf + eol_len, delim, (usize)ndelims);
    } else {
        if (ndelims > 0) mem_set(row_buf, delim, (usize)ndelims);
        mem_copy(row_buf + ndelims, eol_b, (usize)eol_len);
    }
    return note_tbl_replace_span(doc, ins_off, 0, row_buf, (i64)ndelims + eol_len, now_sec);
}
static b32 note_tbl_delete_row(NoteDoc *doc, i64 row, f64 now_sec) {
    if (!doc || doc->total_bytes <= 0 || row < 0) return 0;
    note_tbl_ensure_row_indexed(doc, row);
    if (row >= doc_total_lines(doc)) return 0;
    i64 ls = 0, le = 0, next_l = 0;
    doc_line_bounds(doc, row, &ls, &le, &next_l);
    i64 del_lo = ls, del_hi = next_l;
    if (next_l == le && ls > 0) {
        doc_line_bounds(doc, row - 1, 0, &del_lo, 0);
        del_hi = le;
    }
    return (del_hi > del_lo) ? note_tbl_replace_span(doc, del_lo, del_hi - del_lo, 0, 0, now_sec) : 0;
}
static b32 note_tbl_edit_col_ex(NoteDoc *doc, u8 delim, i32 col, b32 is_insert, f64 now_sec, b32 *out_ml_q) {
    NoteTblDocLines dl;
    if (!doc || col < 0 || col >= NOTE_TBL_MAX_COLS || !note_tbl_load_doc_checked(doc, delim, &dl, out_ml_q)) return 0;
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
        i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0);
        if (is_insert && col > nc) {
            changed = 1;
            note_tbl_buf_push_str(&out, line);
            note_tbl_buf_push_rep(&out, delim, (i64)(col - nc + 1));
        } else if (!is_insert && col >= nc) {
            note_tbl_buf_push_str(&out, line);
        } else {
            changed = 1;
            i32 lim = is_insert ? (nc + 1) : nc;
            b32 emitted = 0;
            for (i32 c = 0; c < lim && !out.failed; ++c) {
                if (!is_insert && c == col) continue;
                if (emitted) note_tbl_buf_push_byte(&out, delim);
                if (!is_insert || c != col) note_tbl_buf_push_cell(&out, line, cells[(is_insert && c > col) ? (c - 1) : c]);
                emitted = 1;
            }
            note_tbl_buf_push_tail(&out, line, cells, nc);
        }
    }
    if (!out.failed && dl.has_trailing_eol) note_tbl_buf_push(&out, eol_b, eol_len);
    b32 ok = (changed && !out.failed) ? note_tbl_replace_span(doc, 0, doc->total_bytes, out.data, out.len, now_sec) : 0;
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    note_tbl_free_doc_lines(&dl);
    return ok;
}
static inline b32 note_tbl_insert_col(NoteDoc *doc, u8 delim, i32 at_col, f64 now_sec) { return note_tbl_edit_col_ex(doc, delim, at_col, 1, now_sec, 0); }
static inline b32 note_tbl_delete_col(NoteDoc *doc, u8 delim, i32 col, f64 now_sec) { return note_tbl_edit_col_ex(doc, delim, col, 0, now_sec, 0); }

/* ---- Stable Iterative O(N log N) Column Sort ---- */

static i32 note_tbl_sort_cmp(const NoteTblSortRow *a, const NoteTblSortRow *b, b32 desc) {
    if (a->is_empty != b->is_empty) return a->is_empty ? 1 : -1;
    i32 cmp = 0;
    if (!a->is_empty) {
        if (a->is_num && b->is_num) cmp = (a->num_val < b->num_val) ? -1 : ((a->num_val > b->num_val) ? 1 : 0);
        else {
            isize m = isize_min(a->key.len, b->key.len);
            for (isize i = 0; i < m; ++i) {
                u8 ca = ascii_lower(a->key.data[i]), cb = ascii_lower(b->key.data[i]);
                if (ca != cb) {
                    cmp = (i32)ca - (i32)cb;
                    break;
                }
            }
            if (cmp == 0 && a->key.len != b->key.len) cmp = (a->key.len < b->key.len) ? -1 : 1;
        }
        if (desc) cmp = -cmp;
    }
    return (cmp != 0) ? cmp : ((a->orig_idx < b->orig_idx) ? -1 : ((a->orig_idx > b->orig_idx) ? 1 : 0));
}
static void note_tbl_merge_sort_rows(NoteTblSortRow *arr, NoteTblSortRow *tmp, isize count, b32 desc) {
    for (isize w = 1; w < count; w *= NOTE_TBL_GROW_FACTOR) {
        for (isize i = 0; i < count; i += w * NOTE_TBL_GROW_FACTOR) {
            isize mid = isize_min(i + w, count), right = isize_min(i + w * NOTE_TBL_GROW_FACTOR, count);
            isize a = i, b = mid, k = i;
            while (a < mid && b < right) tmp[k++] = (note_tbl_sort_cmp(&arr[a], &arr[b], desc) <= 0) ? arr[a++] : arr[b++];
            while (a < mid) tmp[k++] = arr[a++];
            while (b < right) tmp[k++] = arr[b++];
        }
        mem_copy(arr, tmp, (usize)count * sizeof(NoteTblSortRow));
    }
}
static NoteTblSortRow *note_tbl_sort_build_rows(const NoteDoc *doc, u8 delim, i32 col, b32 desc, b32 has_header,
                                                const NoteTblDocLines *dl, isize start_row, isize sort_count,
                                                b32 eval_formulas, Arena *key_arena, NoteTblCell *cells, u8 *text_buf) {
    NoteTblSortRow *rows = (NoteTblSortRow *)os_mem_alloc((usize)sort_count * NOTE_TBL_GROW_FACTOR * sizeof(NoteTblSortRow));
    if (!rows) return 0;
    for (isize i = 0; i < sort_count; ++i) {
        Str line = dl->lines[start_row + i], key = STR_EMPTY;
        i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, text_buf, NOTE_TBL_CELL_TEXT_CAP, 0);
        if (col < nc) {
            key = cells[col].quoted ? str_clone(key_arena, str_make(text_buf + cells[col].text_off, cells[col].text_len))
                                    : str_make(line.data + cells[col].raw_s, (isize)(cells[col].raw_e - cells[col].raw_s));
        }
        Str kt = eval_formulas ? str_trim(key) : STR_EMPTY;
        if (kt.len >= 2 && kt.data[0] == '=') {
            char ev_buf[NOTE_TBL_EVAL_CAP];
            Str ev = note_sheet_eval_cell_at_pub(doc, delim, kt, (i64)(start_row + i), col, has_header, ev_buf, (isize)sizeof(ev_buf));
            if (ev.len > 0) key = str_clone(key_arena, ev);
        }
        f64 nv = 0.0;
        b32 empty = (str_trim(key).len == 0) ? 1 : 0, is_num = (!empty && note_tbl_str_is_numeric(key, &nv)) ? 1 : 0;
        rows[i] = (NoteTblSortRow){ line, key, nv, is_num, empty, i };
    }
    note_tbl_merge_sort_rows(rows, rows + sort_count, sort_count, desc);
    return rows;
}
static NoteTblSortStatus note_tbl_sort_commit_buf(NoteDoc *doc, const NoteTblDocLines *dl, NoteTblBuf *out,
                                                  const u8 *eol_b, i64 eol_len, f64 now_sec) {
    if (!out->failed && dl->has_trailing_eol) note_tbl_buf_push(out, eol_b, eol_len);
    if (out->failed) return NOTE_TBL_SORT_ERR;
    if (out->len == dl->src_len && mem_eq(out->data, dl->src, (usize)out->len)) return NOTE_TBL_SORT_UNCHANGED;
    return note_tbl_replace_span(doc, 0, doc->total_bytes, out->data, out->len, now_sec) ? NOTE_TBL_SORT_CHANGED : NOTE_TBL_SORT_ERR;
}
static NoteTblSortStatus note_tbl_sort_by_col_ex(NoteDoc *doc, u8 delim, i32 col, b32 desc, b32 has_header, f64 now_sec) {
    if (!doc || col < 0 || col >= NOTE_TBL_MAX_COLS || doc->total_bytes <= 0) return NOTE_TBL_SORT_ERR;
    if (doc->total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) return NOTE_TBL_SORT_TOO_BIG;
    NoteTblDocLines dl;
    b32 ml_q = 0;
    if (!note_tbl_load_doc_checked(doc, delim, &dl, &ml_q)) return ml_q ? NOTE_TBL_SORT_ML_QUOTES : NOTE_TBL_SORT_TOO_BIG;
    isize start_row = has_header ? 1 : 0, sort_count = (dl.line_count > start_row) ? (dl.line_count - start_row) : 0;
    NoteTblSortStatus status = (sort_count <= 1) ? NOTE_TBL_SORT_UNCHANGED : NOTE_TBL_SORT_ERR;
    if (sort_count > 1) {
        Arena key_arena = arena_create(KB(NOTE_TBL_KEY_ARENA_KB));
        ArenaTemp scratch = scratch_begin(0, 0);
        NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        u8 *text_buf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        NoteTblSortRow *rows = note_tbl_sort_build_rows(doc, delim, col, desc, has_header, &dl, start_row, sort_count, 0, &key_arena, cells, text_buf);
        if (rows) {
            u8 eol_b[NOTE_TBL_EOL_MAX];
            i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
            NoteTblBuf out = note_tbl_buf_init(dl.src_len + (i64)dl.line_count);
            for (isize i = 0; i < dl.line_count && !out.failed; ++i) {
                if (i > 0) note_tbl_buf_push(&out, eol_b, eol_len);
                note_tbl_buf_push_str(&out, (i < start_row) ? dl.lines[i] : rows[i - start_row].line);
            }
            status = note_tbl_sort_commit_buf(doc, &dl, &out, eol_b, eol_len, now_sec);
            note_tbl_buf_free(&out);
            os_mem_free(rows);
        }
        scratch_end(scratch);
        arena_destroy(&key_arena);
    }
    note_tbl_free_doc_lines(&dl);
    return status;
}
static inline b32 note_tbl_sort_by_col(NoteDoc *doc, u8 delim, i32 col, b32 desc, b32 has_header, f64 now_sec) {
    NoteTblSortStatus st = note_tbl_sort_by_col_ex(doc, delim, col, desc, has_header, now_sec);
    return (st == NOTE_TBL_SORT_CHANGED || st == NOTE_TBL_SORT_UNCHANGED) ? 1 : 0;
}

/* ---- Spreadsheet Clipboard Copy & Single-Span O(N) Paste ---- */

static Str note_tbl_copy_range_ex(Arena *a, const NoteDoc *doc, u8 delim,
                                  i64 r0, i32 c0, i64 r1, i32 c1, b32 *out_truncated) {
    if (out_truncated) *out_truncated = 0;
    if (!a || !note_tbl_norm_range(doc, &r0, &c0, &r1, &c1)) return STR_EMPTY;
    if ((r1 - r0 + 1) > (i64)NOTE_TBL_MAX_BATCH_BYTES / i64_max(1, (i64)(c1 - c0 + 1))) {
        (void)note_tbl_fail_flag(out_truncated);
        return STR_EMPTY;
    }
    ArenaTemp scratch = scratch_begin(&a, 1);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    NoteTblBuf out = note_tbl_buf_init(0);
    for (i64 r = r0; r <= r1 && !out.failed; ++r) {
        if (r > r0) note_tbl_buf_push_byte(&out, '\n');
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        u8 *tbuf = 0;
        i32 nc = note_tbl_parse_row_arena(scratch.arena, note_tbl_read_line_arena(scratch.arena, doc, r, 0, 0),
                                          delim, cells, &tbuf);
        for (i32 c = c0; c <= c1 && !out.failed; ++c) {
            if (c > c0) note_tbl_buf_push_byte(&out, '\t');
            if (c < nc && cells[c].text_len > 0) note_tbl_buf_push(&out, tbuf + cells[c].text_off, (i64)cells[c].text_len);
        }
        arena_temp_end(rt);
    }
    if (out.failed && out_truncated) *out_truncated = 1;
    Str res = (!out.failed && out.len > 0) ? str_clone(a, str_make(out.data, (isize)out.len)) : STR_EMPTY;
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    return res;
}
static inline Str note_tbl_copy_range(Arena *a, const NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1) { return note_tbl_copy_range_ex(a, doc, delim, r0, c0, r1, c1, 0); }

static b32 note_tbl_paste_should_split(const u8 *data, i64 len, u8 delim, b32 has_tab, b32 has_comma, i64 paste_rows);
static b32 note_tbl_paste_range_ex(NoteDoc *doc, u8 delim, i64 start_row, i32 start_col,
                                   Str clip_text, f64 now_sec, b32 *out_too_big) {
    if (out_too_big) *out_too_big = 0;
    if (!doc || start_row < 0 || start_col < 0 || start_col >= NOTE_TBL_MAX_COLS || !clip_text.data || clip_text.len <= 0) return 0;
    i64 clip_len = (i64)clip_text.len;
    if (clip_len > 0 && clip_text.data[clip_len - 1] == '\n') clip_len--;
    if (clip_len > 0 && clip_text.data[clip_len - 1] == '\r') clip_len--;
    if (clip_len <= 0) return 0;
    if (clip_len > (i64)NOTE_TBL_SORT_MAX_BYTES) return note_tbl_fail_flag(out_too_big);
    b32 has_tab = 0, has_comma = 0;
    i64 paste_rows = 1;
    for (i64 i = 0; i < clip_len; ++i) {
        u8 ch = clip_text.data[i];
        if (ch == '\t') has_tab = 1;
        else if (ch == ',') has_comma = 1;
        else if (ch == '\n' || (ch == '\r' && (i + 1 >= clip_len || clip_text.data[i + 1] != '\n'))) paste_rows++;
    }
    if (paste_rows > (i64)NOTE_TBL_SORT_MAX_ROWS) return note_tbl_fail_flag(out_too_big);
    b32 split_cells = note_tbl_paste_should_split(clip_text.data, clip_len, delim, has_tab, has_comma, paste_rows);
    u8 clip_delim = has_tab ? (u8)'\t' : delim;
    i64 total_rows = doc_total_lines(doc), span_s = doc->total_bytes, span_len = 0;
    i64 exist_end = (start_row < total_rows) ? i64_min(start_row + paste_rows - 1, total_rows - 1) : -1;
    u8 *src = note_tbl_read_row_span(doc, start_row, exist_end, (i64)NOTE_TBL_MAX_BATCH_BYTES - clip_len, &span_s, &span_len, out_too_big);
    if (span_len < 0 || (out_too_big && *out_too_big)) {
        os_mem_free(src);
        return 0;
    }
    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b), cp = 0, sp = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *ocells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS), *pcells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    Str *vals = arena_push_raw(scratch.arena, Str, NOTE_TBL_MAX_COLS);
    NoteTblBuf out = note_tbl_buf_init(span_len + clip_len);
    if (start_row >= total_rows) for (i64 m = 0; m < start_row - total_rows + 1 && !out.failed; ++m) note_tbl_buf_push(&out, eol_b, eol_len);
    for (i64 ri = 0; ri < paste_rows && !out.failed; ++ri) {
        i64 prev_cp = cp, oeol_s = 0, oeol_len = 0;
        Str cline = note_tbl_next_line(clip_text.data, clip_len, &cp), oline = STR_EMPTY;
        b32 had_eol = (cp > prev_cp + (i64)cline.len);
        if (exist_end >= 0 && start_row + ri <= exist_end) {
            i64 ls = sp;
            oline = note_tbl_next_line(src, span_len, &sp);
            oeol_s = ls + (i64)oline.len;
            oeol_len = sp - oeol_s;
        }
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        i32 onc = note_tbl_parse_row(oline, delim, ocells, NOTE_TBL_MAX_COLS, 0, 0, 0), vn = 1;
        if (!split_cells) vals[0] = cline;
        else {
            u8 *ptext = 0;
            i32 pnc = note_tbl_parse_row_arena(scratch.arena, cline, clip_delim, pcells, &ptext);
            vn = i32_min(pnc, NOTE_TBL_MAX_COLS - start_col);
            if (vn <= 0) {
                vals[0] = STR_EMPTY;
                vn = 1;
            } else for (i32 c = 0; c < vn; ++c) vals[c] = str_make(ptext + pcells[c].text_off, pcells[c].text_len);
        }
        note_tbl_emit_row_merged(scratch.arena, &out, oline, delim, ocells, onc, start_col, vals, vn);
        arena_temp_end(rt);
        if (ri + 1 < paste_rows) note_tbl_buf_push(&out, oeol_len > 0 ? (src + oeol_s) : eol_b, oeol_len > 0 ? oeol_len : eol_len);
        if (!had_eol) break;
    }
    b32 ok = !out.failed && note_tbl_replace_span(doc, span_s, span_len, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    os_mem_free(src);
    return ok;
}
static inline b32 note_tbl_paste_range(NoteDoc *doc, u8 delim, i64 start_row, i32 start_col, Str clip_text, f64 now_sec) { return note_tbl_paste_range_ex(doc, delim, start_row, start_col, clip_text, now_sec, 0); }

/* ---- Column Auto-Format & Atomic Cleanup Rules Engine ---- */

static Str note_tbl_fmt_scaled_num(Arena *a, f64 val, i32 decimals, Str prefix, Str suffix) {
    b32 neg = (val < 0.0) ? 1 : 0;
    f64 abs_v = neg ? -val : val;
    if (abs_v >= NOTE_TBL_FMT_MAX_V) return STR_EMPTY;
    u64 scale = 1;
    for (i32 i = 0; i < decimals; ++i) scale *= (u64)NOTE_TBL_DEC_BASE;
    u64 scaled = (u64)(abs_v * (f64)scale + NOTE_TBL_ROUND_F64), ipart = scaled / scale, fpart = scaled % scale;
    if (scaled == 0) neg = 0;
    char rev[NOTE_TBL_NUM_BUF_CAP];
    isize rlen = 0, p = 0;
    i32 grp = 0;
    do {
        if (grp == NOTE_TBL_DEC_GROUP && rlen + 1 < (isize)NOTE_TBL_NUM_BUF_CAP) {
            rev[rlen++] = ',';
            grp = 0;
        }
        if (rlen + 1 < (isize)NOTE_TBL_NUM_BUF_CAP) rev[rlen++] = (char)('0' + (ipart % (u64)NOTE_TBL_DEC_BASE));
        ipart /= (u64)NOTE_TBL_DEC_BASE;
        grp++;
    } while (ipart > 0);
    char *out = arena_push_raw(a, char, 1 + prefix.len + rlen + 1 + (isize)decimals + suffix.len + 1);
    if (neg) out[p++] = '-';
    if (prefix.len > 0) mem_copy(out + p, prefix.data, (usize)prefix.len);
    p += prefix.len;
    for (isize i = 0; i < rlen; ++i) out[p++] = rev[rlen - 1 - i];
    if (decimals > 0) {
        out[p++] = '.';
        for (i32 d = decimals - 1; d >= 0; --d) {
            out[p + d] = (char)('0' + (fpart % (u64)NOTE_TBL_DEC_BASE));
            fpart /= (u64)NOTE_TBL_DEC_BASE;
        }
        p += decimals;
    }
    if (suffix.len > 0) mem_copy(out + p, suffix.data, (usize)suffix.len);
    p += suffix.len;
    out[p] = 0;
    return str_make(out, p);
}
static Str note_tbl_fmt_cell_val(Arena *a, Str cur, NoteColFmt fmt) {
    if (fmt == COL_FMT_DATE) {
        i64 y = 0, m = 0, d = 0;
        return note_sheet_parse_date(cur, &y, &m, &d, 0) ? note_sheet_fmt_date(a, y, m, d, NDATE_STYLE_MDY) : STR_EMPTY;
    }
    f64 nv = 0.0;
    b32 was_pct = 0;
    if (!note_tbl_parse_loose_num(cur, &nv, &was_pct)) return STR_EMPTY;
    if (fmt == COL_FMT_NUMBER) return note_tbl_fmt_scaled_num(a, nv, NOTE_TBL_FMT_DEC_NUM, STR_EMPTY, STR_EMPTY);
    if (fmt == COL_FMT_CURRENCY) return note_tbl_fmt_scaled_num(a, nv, NOTE_TBL_FMT_DEC_NUM, STR("$"), STR_EMPTY);
    if (fmt == COL_FMT_PERCENT) {
        f64 av = (nv < 0.0) ? -nv : nv;
        if (!was_pct && av > 0.0 && av <= 1.0) nv *= NOTE_TBL_PCT_SCALE;
        return note_tbl_fmt_scaled_num(a, nv, NOTE_TBL_FMT_DEC_PCT, STR_EMPTY, STR("%"));
    }
    return STR_EMPTY;
}
static Str note_tbl_case_cell_val(Arena *a, Str s, u32 rule_kind) {
    if (s.len <= 0) return STR_EMPTY;
    if (rule_kind == NOTE_TBL_RULE_TRIM) return str_trim(s);
    u8 *dst = arena_push_raw(a, u8, s.len + 1);
    b32 new_word = 1;
    for (isize i = 0; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (rule_kind == NOTE_TBL_RULE_UPPER) dst[i] = ascii_upper(ch);
        else if (rule_kind == NOTE_TBL_RULE_LOWER) dst[i] = ascii_lower(ch);
        else if (ascii_is_alpha(ch)) {
            dst[i] = new_word ? ascii_upper(ch) : ascii_lower(ch);
            new_word = 0;
        } else {
            dst[i] = ch;
            new_word = (!ascii_is_digit(ch) && ch != '\'') ? 1 : 0;
        }
    }
    dst[s.len] = 0;
    return str_make(dst, s.len);
}
static b32 note_tbl_dedupe_insert(NoteTblDedupeSlot *ht, usize mask, Str key) {
    u64 h = hash64_bytes(key.data, key.len);
    for (usize idx = (usize)h & mask; ; idx = (idx + 1) & mask) {
        if (!ht[idx].used) {
            ht[idx] = (NoteTblDedupeSlot){ h, key, 1 };
            return 1;
        }
        if (ht[idx].hash == h && str_eq(ht[idx].key, key)) return 0;
    }
}
static b32 note_tbl_transform_col_doc(NoteDoc *doc, u8 delim, i32 col, b32 is_fmt, u32 mode,
                                      b32 has_header, f64 now_sec, i32 *out_affected, b32 *out_ml_q) {
    if (out_affected) *out_affected = 0;
    if (out_ml_q) *out_ml_q = 0;
    if (!doc || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    if (is_fmt && (mode == COL_FMT_AUTO || mode == COL_FMT_TEXT)) return 1;
    NoteTblDocLines dl;
    if (!note_tbl_load_doc_checked(doc, delim, &dl, out_ml_q)) return 0;
    b32 use_dedupe = (!is_fmt && mode == NOTE_TBL_RULE_DEDUPE_ROW) ? 1 : 0;
    b32 use_fill = (!is_fmt && mode == NOTE_TBL_RULE_FILL_DOWN) ? 1 : 0, emitted_any = 0;
    NoteTblDedupeSlot *ht = 0;
    usize ht_mask = 0;
    Arena aux_arena = {0};
    if (use_dedupe) {
        usize cap = (usize)NOTE_TBL_HASH_MIN_CAP;
        while (cap < (usize)dl.line_count * NOTE_TBL_GROW_FACTOR) cap *= NOTE_TBL_GROW_FACTOR;
        ht = (NoteTblDedupeSlot *)os_mem_calloc(cap, sizeof(NoteTblDedupeSlot));
        if (!ht) {
            note_tbl_free_doc_lines(&dl);
            return 0;
        }
        ht_mask = cap - 1;
    }
    if (use_dedupe || use_fill) aux_arena = arena_create(KB(NOTE_TBL_KEY_ARENA_KB));
    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    NoteTblBuf out = note_tbl_buf_init(dl.src_len + (i64)dl.line_count * NOTE_TBL_DEC_GROUP);
    isize start_r = has_header ? 1 : 0;
    i32 affected = 0;
    Str last_nonempty = STR_EMPTY;
    for (isize r = 0; r < dl.line_count && !out.failed; ++r) {
        Str line = dl.lines[r];
        if (r < start_r) {
            if (emitted_any) note_tbl_buf_push(&out, eol_b, eol_len);
            note_tbl_buf_push_str(&out, line);
            emitted_any = 1;
            continue;
        }
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        u8 *tbuf = 0;
        i32 nc = note_tbl_parse_row_arena(scratch.arena, line, delim, cells, &tbuf);
        Str cur = (col < nc && cells[col].text_len > 0) ? str_make(tbuf + cells[col].text_off, cells[col].text_len) : STR_EMPTY;
        if ((!is_fmt && mode == NOTE_TBL_RULE_DROP_EMPTY && str_trim(cur).len == 0) ||
            (use_dedupe && !note_tbl_dedupe_insert(ht, ht_mask, (cur.len > 0) ? str_clone(&aux_arena, cur) : STR_EMPTY))) {
            affected++;
            arena_temp_end(rt);
            continue;
        }
        if (emitted_any) note_tbl_buf_push(&out, eol_b, eol_len);
        emitted_any = 1;
        b32 rewrite = 0;
        Str next = STR_EMPTY;
        if (use_fill) {
            if (str_trim(cur).len > 0) last_nonempty = str_clone(&aux_arena, cur);
            else if (last_nonempty.len > 0) {
                next = last_nonempty;
                rewrite = 1;
            }
        } else if (col < nc && cur.len > 0) {
            Str tcur = str_trim(cur);
            if (!(tcur.len > 0 && tcur.data[0] == '=')) {
                next = is_fmt ? note_tbl_fmt_cell_val(scratch.arena, cur, (NoteColFmt)mode)
                              : ((mode <= NOTE_TBL_RULE_TITLE) ? note_tbl_case_cell_val(scratch.arena, cur, mode) : STR_EMPTY);
                if ((next.len > 0 && !str_eq(next, cur)) || (!is_fmt && mode == NOTE_TBL_RULE_TRIM && next.len == 0)) rewrite = 1;
            }
        }
        if (rewrite) {
            affected++;
            note_tbl_emit_row_merged(scratch.arena, &out, line, delim, cells, nc, col, &next, 1);
        } else note_tbl_buf_push_str(&out, line);
        arena_temp_end(rt);
    }
    if (!out.failed && emitted_any && dl.has_trailing_eol) note_tbl_buf_push(&out, eol_b, eol_len);
    b32 ok = !out.failed;
    if (ok && affected > 0) ok = note_tbl_replace_span(doc, 0, doc->total_bytes, out.data, out.len, now_sec);
    if (out_affected) *out_affected = affected;
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    if (use_dedupe || use_fill) arena_destroy(&aux_arena);
    os_mem_free(ht);
    note_tbl_free_doc_lines(&dl);
    return ok;
}
