#pragma once

/*
 * app/note_table_ops.h — Spreadsheet Data Operations, Ctrl+Arrow Navigation & Smart Auto-Fill (Pure C11).
 *
 * Included by app/note_table_view.h right after app/note_table.h.
 * Provides atomic single-Undo multi-row delete/duplicate/move, Ctrl+Arrow block-edge jump,
 * relative A1 formula reference shifting, Ctrl+Enter batch fill, Ctrl+D/Ctrl+R directional fill,
 * and Excel/Sheets-grade linear/date/text/formula Auto-Fill series extrapolation.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NTBL_OPS_JUMP_SCAN_MAX = 8192, NTBL_OPS_AUTOFILL_MAX_R = 65536, NTBL_OPS_FILL_DBL_MAX = 16384,
    NTBL_OPS_FILL_HINT_PAD = 8, NTBL_OPS_NUM_DIG_CAP = 32, NTBL_OPS_FORMULA_CAP = 2048,
};

typedef u8 NoteTblFillMode;
enum { NTBL_FILL_COPY = 0, NTBL_FILL_SMART = 1, NTBL_FILL_SERIES = 2 };

static const f64 NTBL_OPS_SERIES_EPS = 1.0e-9;

/* ---- Row-Level Checks & Atomic Multi-Row Structural Edits ---- */

static b32 note_tbl_row_is_empty(const NoteDoc *doc, u8 delim, i64 row) {
    if (!doc || row < 0 || row >= doc_total_lines(doc)) return 1;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP), *tbuf = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i64 got = doc_read_line(doc, row, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    b32 empty = 1;
    if (got > 0) {
        i32 nc = note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells, NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
        for (i32 c = 0; c < nc; ++c) {
            if (str_trim(str_make(tbuf + cells[c].text_off, cells[c].text_len)).len > 0) {
                empty = 0;
                break;
            }
        }
    }
    scratch_end(sc);
    return empty;
}

static b32 note_tbl_cell_nonempty(const NoteDoc *doc, u8 delim, i64 row, i32 col,
                                  u8 *lbuf, NoteTblCell *cells, u8 *tbuf) {
    i64 got = doc_read_line(doc, row, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    i32 nc = (got > 0) ? note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells, NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0) : 0;
    return (col >= 0 && col < nc && cells[col].text_len > 0 && str_trim(str_make(tbuf + cells[col].text_off, cells[col].text_len)).len > 0) ? 1 : 0;
}

static b32 note_tbl_delete_rows(NoteDoc *doc, i64 r0, i64 r1, f64 now_sec) {
    if (!doc || doc->total_bytes <= 0) return 0;
    i64 ra = i64_max(0, i64_min(r0, r1)), rb = i64_max(ra, i64_max(r0, r1));
    note_tbl_ensure_row_indexed(doc, rb);
    i64 total = doc_total_lines(doc);
    if (ra >= total) return 0;
    rb = i64_min(rb, total - 1);
    i64 ls = 0, le = 0, next_l = 0;
    doc_line_bounds(doc, ra, &ls, 0, 0);
    doc_line_bounds(doc, rb, 0, &le, &next_l);
    i64 del_lo = ls, del_hi = next_l;
    if (next_l == le && ls > 0 && ra > 0) {
        doc_line_bounds(doc, ra - 1, 0, &del_lo, 0);
        del_hi = le;
    }
    return (del_hi > del_lo) ? note_tbl_replace_span(doc, del_lo, del_hi - del_lo, 0, 0, now_sec) : 0;
}

static b32 note_tbl_duplicate_rows(NoteDoc *doc, i64 r0, i64 r1, f64 now_sec) {
    if (!doc) return 0;
    i64 ra = i64_max(0, i64_min(r0, r1)), rb = i64_max(ra, i64_max(r0, r1));
    note_tbl_ensure_row_indexed(doc, rb);
    i64 total = doc_total_lines(doc);
    if (ra >= total) return 0;
    rb = i64_min(rb, total - 1);
    i64 span_s = 0, span_len = 0, le = 0, next_l = 0;
    b32 too_big = 0;
    u8 *src = note_tbl_read_row_span(doc, ra, rb, (i64)NOTE_TBL_SORT_MAX_BYTES, &span_s, &span_len, &too_big);
    if (too_big || span_len < 0) {
        os_mem_free(src);
        return 0;
    }
    doc_line_bounds(doc, rb, 0, &le, &next_l);
    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    NoteTblBuf out = note_tbl_buf_init(span_len + eol_len * 2);
    if (next_l > le) {
        if (src && span_len > 0) note_tbl_buf_push(&out, src, span_len);
        note_tbl_buf_push(&out, eol_b, eol_len);
    } else {
        note_tbl_buf_push(&out, eol_b, eol_len);
        if (src && span_len > 0) note_tbl_buf_push(&out, src, span_len);
    }
    b32 ok = !out.failed && note_tbl_replace_span(doc, next_l, 0, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    os_mem_free(src);
    return ok;
}

static b32 note_tbl_move_rows(NoteDoc *doc, i64 r0, i64 r1, i64 min_row, i64 dir, f64 now_sec) {
    if (!doc || dir == 0) return 0;
    i64 ra = i64_min(r0, r1), rb = i64_max(r0, r1);
    note_tbl_ensure_row_indexed(doc, rb + 1);
    i64 total = doc_total_lines(doc), lo = (dir < 0) ? (ra - 1) : ra, hi = (dir < 0) ? rb : (rb + 1);
    if (ra < min_row || rb >= total || lo < min_row || hi >= total) return 0;
    i64 span_s = 0, span_len = 0;
    b32 too_big = 0;
    u8 *src = note_tbl_read_row_span(doc, lo, hi, (i64)NOTE_TBL_SORT_MAX_BYTES, &span_s, &span_len, &too_big);
    i64 split_off = (src && !too_big && span_len > 0) ? (doc_offset_from_line(doc, (dir < 0) ? ra : (rb + 1)) - span_s) : 0;
    if (split_off <= 0 || split_off >= span_len) {
        os_mem_free(src);
        return 0;
    }
    i64 a_end = split_off;
    while (a_end > 0 && (src[a_end - 1] == '\n' || src[a_end - 1] == '\r')) a_end--;
    NoteTblBuf out = note_tbl_buf_init(span_len + NOTE_TBL_EOL_MAX);
    note_tbl_buf_push(&out, src + split_off, span_len - split_off);
    note_tbl_buf_push(&out, src + a_end, split_off - a_end);
    note_tbl_buf_push(&out, src, a_end);
    b32 ok = !out.failed && note_tbl_replace_span(doc, span_s, span_len, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    os_mem_free(src);
    return ok;
}

/* ---- Excel/Sheets Ctrl+Arrow Data-Edge Jump ---- */

static void note_tbl_ctrl_jump(const NoteDoc *doc, u8 delim, i64 cur_row, i32 cur_col,
                               i64 min_row, i64 max_row, i32 max_col, i32 dr, i32 dc,
                               i64 *out_r, i32 *out_c) {
    *out_r = cur_row;
    *out_c = cur_col;
    if (!doc || (dr == 0 && dc == 0)) return;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    u8 *tbuf = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    if (dc != 0) {
        i64 got = doc_read_line(doc, cur_row, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nc = (got > 0) ? note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells,
                                                NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0) : 0;
        b32 cur_ne = (cur_col < nc && str_trim(str_make(tbuf + cells[cur_col].text_off, cells[cur_col].text_len)).len > 0);
        i32 next_c = cur_col + dc;
        if (next_c < 0 || next_c > max_col) {
            scratch_end(sc);
            return;
        }
        b32 next_ne = (next_c < nc && str_trim(str_make(tbuf + cells[next_c].text_off, cells[next_c].text_len)).len > 0);
        i32 c = next_c;
        if (cur_ne && next_ne) {
            while (c + dc >= 0 && c + dc <= max_col) {
                i32 probe = c + dc;
                b32 p_ne = (probe < nc && str_trim(str_make(tbuf + cells[probe].text_off, cells[probe].text_len)).len > 0);
                if (!p_ne) break;
                c = probe;
            }
        } else {
            while (c >= 0 && c <= max_col) {
                b32 c_ne = (c < nc && str_trim(str_make(tbuf + cells[c].text_off, cells[c].text_len)).len > 0);
                if (c_ne) break;
                if (c + dc < 0 || c + dc > max_col) break;
                c += dc;
            }
        }
        *out_c = i32_clamp(0, c, max_col);
    } else if (dr != 0) {
        i64 next_r = cur_row + (i64)dr;
        if (next_r < min_row || next_r > max_row) {
            scratch_end(sc);
            return;
        }
        b32 cur_ne = note_tbl_cell_nonempty(doc, delim, cur_row, cur_col, lbuf, cells, tbuf);
        b32 next_ne = note_tbl_cell_nonempty(doc, delim, next_r, cur_col, lbuf, cells, tbuf);
        i64 r = next_r;
        i32 steps = 0;
        if (cur_ne && next_ne) {
            while (r + (i64)dr >= min_row && r + (i64)dr <= max_row && steps < NTBL_OPS_JUMP_SCAN_MAX) {
                if (!note_tbl_cell_nonempty(doc, delim, r + (i64)dr, cur_col, lbuf, cells, tbuf)) break;
                r += (i64)dr;
                steps++;
            }
        } else {
            while (r >= min_row && r <= max_row && steps < NTBL_OPS_JUMP_SCAN_MAX) {
                if (note_tbl_cell_nonempty(doc, delim, r, cur_col, lbuf, cells, tbuf)) break;
                if (r + (i64)dr < min_row || r + (i64)dr > max_row) break;
                r += (i64)dr;
                steps++;
            }
        }
        *out_r = i64_clamp(min_row, r, max_row);
    }
    scratch_end(sc);
}

/* ---- Formula Relative A1 Reference Shifting & Sort Row Rewriting ---- */

typedef struct {
    i32 col;
    i64 row1;
    b32 abs_c, abs_r;
    isize end_pos;
} NoteTblA1Tok;

static b32 note_tbl_parse_a1_tok(Str s, isize p, NoteTblA1Tok *out) {
    isize q = p;
    b32 abs_c = (q < s.len && s.data[q] == '$') ? 1 : 0;
    if (abs_c) q++;
    i32 col = 0, letters = 0;
    while (q < s.len && ascii_is_alpha(s.data[q]) && letters < 2) {
        col = col * NOTE_TBL_ALPHA_BASE + (i32)(ascii_upper(s.data[q++]) - 'A' + 1);
        letters++;
    }
    if (letters <= 0 || (q < s.len && ascii_is_alpha(s.data[q]))) return 0;
    b32 abs_r = (q < s.len && s.data[q] == '$') ? 1 : 0;
    if (abs_r) q++;
    isize d0 = q;
    i64 row1 = 0;
    while (q < s.len && ascii_is_digit(s.data[q])) {
        if (row1 < (i64)NOTE_TBL_SORT_MAX_ROWS) row1 = row1 * NOTE_TBL_DEC_BASE + (i64)(s.data[q] - '0');
        q++;
    }
    b32 next_ok = (q >= s.len || (!ascii_is_alnum(s.data[q]) && s.data[q] != '(' && s.data[q] != '_'));
    if (q <= d0 || row1 <= 0 || !next_ok) return 0;
    *out = (NoteTblA1Tok){ col - 1, row1, abs_c, abs_r, q };
    return 1;
}

static void note_tbl_sb_emit_a1(StrBuf *sb, i32 col, i64 row1, b32 abs_c, b32 abs_r) {
    char abuf[NOTE_TBL_ALPHA_BUF_CAP];
    if (abs_c) sb_char(sb, '$');
    sb_str(sb, note_tbl_col_alpha_label(col, abuf, (isize)sizeof(abuf)));
    if (abs_r) sb_char(sb, '$');
    sb_fmt(sb, "%lld", row1);
}

static Str note_tbl_rewrite_formula_ex(Arena *a, Str formula, b32 sort_mode, i64 p1, i64 p2) {
    if (!a || formula.len < 2 || formula.data[0] != '=' || (!sort_mode ? (p1 == 0 && p2 == 0) : (p1 == p2))) return formula;
    char *out = arena_push_raw(a, char, NTBL_OPS_FORMULA_CAP);
    StrBuf sb = sb_from_buf(out, NTBL_OPS_FORMULA_CAP);
    isize p = 0;
    b32 in_quote = 0;
    while (p < formula.len) {
        u8 ch = formula.data[p];
        if (ch == '"' || in_quote) {
            if (ch == '"') in_quote = !in_quote;
            sb_char(&sb, (char)ch);
            p++;
            continue;
        }
        if (ch == '[' && !(p + 1 < formula.len && formula.data[p + 1] == '.')) {
            isize q = p + 1;
            while (q < formula.len && formula.data[q] != ']' && formula.data[q] != '\r' && formula.data[q] != '\n') q++;
            if (q < formula.len && formula.data[q] == ']') {
                sb_str(&sb, str_slice(formula, p, q + 1));
                p = q + 1;
                continue;
            }
        }
        b32 prev_ok = (p == 0 || (!ascii_is_alnum(formula.data[p - 1]) && formula.data[p - 1] != '_'));
        NoteTblA1Tok t1;
        if (prev_ok && (ch == '$' || ascii_is_alpha(ch)) && note_tbl_parse_a1_tok(formula, p, &t1)) {
            if (!sort_mode) {
                i32 nc = t1.abs_c ? t1.col : i32_clamp(0, t1.col + (i32)p2, NOTE_TBL_MAX_COLS - 1);
                note_tbl_sb_emit_a1(&sb, nc, t1.abs_r ? t1.row1 : i64_max(1, t1.row1 + p1), t1.abs_c, t1.abs_r);
                p = t1.end_pos;
                continue;
            }
            isize cp = t1.end_pos;
            while (cp < formula.len && ascii_is_space(formula.data[cp])) cp++;
            if (cp < formula.len && formula.data[cp] == ':') {
                isize rp = cp + 1;
                while (rp < formula.len && ascii_is_space(formula.data[rp])) rp++;
                NoteTblA1Tok t2;
                if (note_tbl_parse_a1_tok(formula, rp, &t2)) {
                    if (t1.row1 != t2.row1) sb_str(&sb, str_slice(formula, p, t2.end_pos));
                    else {
                        note_tbl_sb_emit_a1(&sb, t1.col, (!t1.abs_r && t1.row1 == p1) ? p2 : t1.row1, t1.abs_c, t1.abs_r);
                        sb_char(&sb, ':');
                        note_tbl_sb_emit_a1(&sb, t2.col, (!t2.abs_r && t2.row1 == p1) ? p2 : t2.row1, t2.abs_c, t2.abs_r);
                    }
                    p = t2.end_pos;
                    continue;
                }
                isize ec = rp + ((rp < formula.len && formula.data[rp] == '$') ? 1 : 0);
                i32 lc = 0;
                while (ec < formula.len && ascii_is_alpha(formula.data[ec]) && lc < 2) {
                    ec++;
                    lc++;
                }
                if (lc > 0 && (ec >= formula.len || !ascii_is_alnum(formula.data[ec]))) {
                    sb_str(&sb, str_slice(formula, p, ec));
                    p = ec;
                    continue;
                }
            }
            note_tbl_sb_emit_a1(&sb, t1.col, (!t1.abs_r && t1.row1 == p1) ? p2 : t1.row1, t1.abs_c, t1.abs_r);
            p = t1.end_pos;
            continue;
        }
        sb_char(&sb, (char)ch);
        p++;
    }
    return str_make(sb.buf, sb.len);
}

static Str note_tbl_shift_formula(Arena *a, Str formula, i64 drow, i32 dcol) { return note_tbl_rewrite_formula_ex(a, formula, 0, drow, (i64)dcol); }

/* ---- Committed Cell Auto-Formatting (Google Sheets parity) ---- */

static Str note_tbl_format_committed_val(Arena *a, const NoteTableState *ts, i64 erow, i32 ecol, Str val) {
    if (!a || !ts || (erow == 0 && ts->has_header) || val.len <= 0 ||
        val.data[0] == '=' || val.data[0] == '\'' || ecol < 0 || ecol >= NOTE_TBL_MAX_COLS) {
        return val;
    }
    NoteColFmt cfmt = (NoteColFmt)ts->col_fmt[ecol];
    if (cfmt == COL_FMT_NUMBER || cfmt == COL_FMT_CURRENCY ||
        cfmt == COL_FMT_PERCENT || cfmt == COL_FMT_DATE) {
        Str fval = note_tbl_fmt_cell_val(a, val, cfmt);
        if (fval.len > 0) return fval;
    } else if (cfmt == COL_FMT_AUTO) {
        i64 dy = 0, dm = 0, dd = 0;
        NoteDateStyle dsty = NDATE_STYLE_MDY;
        if (note_sheet_parse_date(val, &dy, &dm, &dd, &dsty)) {
            return note_sheet_fmt_date(a, dy, dm, dd, dsty);
        }
    }
    return val;
}

static b32 note_tbl_split_trailing_num(Str s, Str *out_pfx, i64 *out_num, i32 *out_digs) {
    if (s.len <= 1 || !ascii_is_digit(s.data[s.len - 1])) return 0;
    isize p = s.len;
    while (p > 0 && ascii_is_digit(s.data[p - 1])) p--;
    if (p == 0) return 0; /* Pure number handled by numeric series */
    i64 nv = 0;
    if (!str_parse_i64(str_slice(s, p, s.len), &nv)) return 0;
    *out_pfx = str_slice(s, 0, p);
    *out_num = nv;
    *out_digs = (i32)(s.len - p);
    return 1;
}

static Str note_tbl_fmt_series_num(Arena *a, f64 v) {
    f64 rv = (v >= 0.0) ? (f64)(i64)(v + NOTE_TBL_ROUND_F64) : (f64)(i64)(v - NOTE_TBL_ROUND_F64);
    f64 diff = v - rv;
    if (diff < 0.0) diff = -diff;
    if (diff < NTBL_OPS_SERIES_EPS && v > -NOTE_TBL_FMT_MAX_V && v < NOTE_TBL_FMT_MAX_V) {
        return str_fmt(a, "%lld", (i64)rv);
    }
    char buf[NOTE_TBL_NUM_BUF_CAP];
    Str s = note_tbl_fmt_scaled_num(a, v, NOTE_TBL_FMT_DEC_NUM, STR_EMPTY, STR_EMPTY);
    (void)buf;
    if (s.len <= 0) return STR_EMPTY;
    /* Strip commas & trailing zeros for clean numeric values */
    u8 *clean = arena_push_raw(a, u8, s.len + 1);
    isize cl = 0;
    for (isize i = 0; i < s.len; ++i) if (s.data[i] != ',') clean[cl++] = s.data[i];
    if (str_find(str_make(clean, cl), STR(".")) >= 0) {
        while (cl > 0 && clean[cl - 1] == '0') cl--;
        if (cl > 0 && clean[cl - 1] == '.') cl--;
    }
    clean[cl] = 0;
    return str_make(clean, cl);
}

/* ---- Smart Auto-Fill Series Extrapolation for 1D Sequence ---- */

static Str note_tbl_autofill_gen(Arena *a, const Str *src, i32 src_n, i64 step_idx,
                                 i64 drow, i32 dcol, NoteTblFillMode mode) {
    if (src_n <= 0) return STR_EMPTY;
    /* 1. Formula relative shift */
    i32 base_i = (i32)(((step_idx % (i64)src_n) + (i64)src_n) % (i64)src_n);
    Str base = src[base_i];
    if (base.len >= 2 && base.data[0] == '=') {
        return note_tbl_shift_formula(a, base, drow, dcol);
    }
    if (mode == NTBL_FILL_COPY) return base;
    /* 2. Date linear series (M/D/YYYY, M/D, YYYY-MM-DD, named months; preserves style) */
    i64 d0 = 0, d1 = 0;
    NoteDateStyle dsty = NDATE_STYLE_MDY;
    if (src_n == 1 && note_sheet_parse_date_days(src[0], &d0, &dsty)) {
        return note_sheet_fmt_days(a, d0 + step_idx, dsty);
    }
    if (src_n >= 2 && note_sheet_parse_date_days(src[0], &d0, &dsty) &&
        note_sheet_parse_date_days(src[1], &d1, 0)) {
        i64 dstep = d1 - d0;
        b32 all_d = 1;
        for (i32 i = 2; i < src_n; ++i) {
            i64 di = 0;
            if (!note_sheet_parse_date_days(src[i], &di, 0) || di != d0 + (i64)i * dstep) {
                all_d = 0;
                break;
            }
        }
        if (all_d) return note_sheet_fmt_days(a, d0 + step_idx * dstep, dsty);
    }
    /* 3. Pure numeric linear progression */
    f64 n0 = 0.0, n1 = 0.0;
    if (src_n == 1 && mode == NTBL_FILL_SERIES && note_tbl_str_is_numeric(src[0], &n0)) {
        return note_tbl_fmt_series_num(a, n0 + (f64)step_idx);
    }
    if (src_n >= 2 && note_tbl_str_is_numeric(src[0], &n0) && note_tbl_str_is_numeric(src[1], &n1)) {
        f64 nstep = n1 - n0;
        b32 all_n = 1;
        for (i32 i = 2; i < src_n; ++i) {
            f64 ni = 0.0, expect = n0 + (f64)i * nstep;
            if (!note_tbl_str_is_numeric(src[i], &ni) || f64_abs(ni - expect) > NTBL_OPS_SERIES_EPS) {
                all_n = 0;
                break;
            }
        }
        if (all_n) return note_tbl_fmt_series_num(a, n0 + (f64)step_idx * nstep);
    }
    /* 4. Trailing integer text series ("Item 1" -> "Item 2", "Q1" -> "Q2") */
    Str pfx0 = STR_EMPTY;
    i64 tn0 = 0;
    i32 digs0 = 0;
    if (note_tbl_split_trailing_num(src[0], &pfx0, &tn0, &digs0)) {
        i64 tstep = 1;
        b32 ok_t = 1;
        if (src_n >= 2) {
            Str pfx1 = STR_EMPTY;
            i64 tn1 = 0;
            i32 digs1 = 0;
            if (!note_tbl_split_trailing_num(src[1], &pfx1, &tn1, &digs1) || !str_eq(pfx0, pfx1)) ok_t = 0;
            else {
                tstep = tn1 - tn0;
                for (i32 i = 2; i < src_n; ++i) {
                    Str pfxi = STR_EMPTY;
                    i64 tni = 0;
                    i32 digsi = 0;
                    if (!note_tbl_split_trailing_num(src[i], &pfxi, &tni, &digsi) ||
                        !str_eq(pfx0, pfxi) || tni != tn0 + (i64)i * tstep) {
                        ok_t = 0;
                        break;
                    }
                }
            }
        }
        if (ok_t) {
            i64 val = tn0 + step_idx * tstep;
            if (val >= 0) return str_fmt(a, "%.*s%0*lld", (i32)pfx0.len, pfx0.cdata, digs0, val);
            return str_fmt(a, "%.*s%lld", (i32)pfx0.len, pfx0.cdata, val);
        }
    }
    return base;
}

/* ---- Atomic Batch Fill (Ctrl+Enter), Directional Fill (Ctrl+D / Ctrl+R) & Auto-Fill ---- */

static b32 note_tbl_fill_batch_value_ts(NoteDoc *doc, u8 delim, const NoteTableState *ts,
                                        i64 r0, i32 c0, i64 r1, i32 c1, Str val, f64 now_sec) {
    if (!note_tbl_norm_range(doc, &r0, &c0, &r1, &c1)) return 0;
    if (r1 - r0 + 1 > (i64)NTBL_OPS_AUTOFILL_MAX_R) return 0;
    i64 span_s = 0, span_len = 0, pos = 0;
    b32 too_big = 0;
    u8 *src = note_tbl_read_row_span(doc, r0, r1, (i64)NOTE_TBL_SORT_MAX_BYTES, &span_s, &span_len, &too_big);
    if (too_big || span_len < 0) {
        os_mem_free(src);
        return 0;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i32 vcount = c1 - c0 + 1;
    Str *vals = arena_push_raw(sc.arena, Str, vcount);
    NoteTblBuf out = note_tbl_buf_init(span_len + (r1 - r0 + 1) * (i64)vcount * (val.len + NTBL_OPS_FILL_HINT_PAD));
    for (i64 r = r0; r <= r1 && !out.failed; ++r) {
        i64 ls = pos;
        Str line = (src && span_len > 0) ? note_tbl_next_line(src, span_len, &pos) : STR_EMPTY;
        i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0);
        ArenaTemp rt = arena_temp_begin(sc.arena);
        for (i32 i = 0; i < vcount; ++i) {
            vals[i] = ts ? note_tbl_format_committed_val(sc.arena, ts, r, c0 + i, val) : val;
        }
        note_tbl_emit_row_merged(sc.arena, &out, line, delim, cells, nc, c0, vals, vcount);
        arena_temp_end(rt);
        i64 eol_s = ls + (i64)line.len;
        if (src && pos > eol_s) note_tbl_buf_push(&out, src + eol_s, pos - eol_s);
    }
    b32 ok = !out.failed && note_tbl_replace_span(doc, span_s, span_len, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    scratch_end(sc);
    os_mem_free(src);
    return ok;
}

static b32 note_tbl_fill_batch_value(NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1,
                                     Str val, f64 now_sec) {
    return note_tbl_fill_batch_value_ts(doc, delim, 0, r0, c0, r1, c1, val, now_sec);
}

static b32 note_tbl_autofill_range_ts(NoteDoc *doc, u8 delim, const NoteTableState *ts,
                                      i64 sr0, i32 sc0, i64 sr1, i32 sc1,
                                      i64 dr0, i32 dc0, i64 dr1, i32 dc1,
                                      NoteTblFillMode mode, f64 now_sec) {
    if (!doc) return 0;
    i64 sra = i64_max(0, i64_min(sr0, sr1)), srb = i64_max(sra, i64_max(sr0, sr1));
    i32 sca = i32_clamp(0, i32_min(sc0, sc1), NOTE_TBL_MAX_COLS - 1);
    i32 scb = i32_clamp(sca, i32_max(sc0, sc1), NOTE_TBL_MAX_COLS - 1);
    i64 dra = i64_max(0, i64_min(dr0, dr1)), drb = i64_max(dra, i64_max(dr0, dr1));
    i32 dca = i32_clamp(0, i32_min(dc0, dc1), NOTE_TBL_MAX_COLS - 1);
    i32 dcb = i32_clamp(dca, i32_max(dc0, dc1), NOTE_TBL_MAX_COLS - 1);
    if (sra == dra && srb == drb && sca == dca && scb == dcb) return 0;
    if (drb - dra + 1 > (i64)NTBL_OPS_AUTOFILL_MAX_R) return 0;
    b32 vert = (dra < sra || drb > srb) ? 1 : 0;
    i32 src_rows = (i32)i64_clamp(1, srb - sra + 1, (i64)NOTE_TBL_MAX_COLS);
    i32 src_cols = i32_clamp(1, scb - sca + 1, NOTE_TBL_MAX_COLS);
    i64 total_rows = doc_total_lines(doc);
    if (srb >= total_rows) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    Arena src_arena = arena_create(KB(NOTE_TBL_KEY_ARENA_KB));
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    u8 *tbuf = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    Str *src_grid = arena_push(sc.arena, Str, (usize)src_rows * (usize)src_cols);
    for (i32 r = 0; r < src_rows; ++r) {
        i64 got = doc_read_line(doc, sra + (i64)r, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nc = (got > 0) ? note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells,
                                                NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0) : 0;
        for (i32 c = 0; c < src_cols; ++c) {
            i32 gc = sca + c;
            Str v = (gc < nc && cells[gc].text_len > 0)
                        ? str_clone(&src_arena, str_make(tbuf + cells[gc].text_off, cells[gc].text_len))
                        : STR_EMPTY;
            src_grid[(usize)r * (usize)src_cols + (usize)c] = v;
        }
    }

    i64 exist_end = (dra < total_rows) ? i64_min(drb, total_rows - 1) : -1;
    i64 span_s = doc->total_bytes, span_len = 0, pos = 0;
    b32 too_big = 0;
    u8 *raw_span = (exist_end >= dra)
                       ? note_tbl_read_row_span(doc, dra, exist_end, (i64)NOTE_TBL_SORT_MAX_BYTES, &span_s, &span_len, &too_big)
                       : 0;
    if (too_big || span_len < 0) {
        os_mem_free(raw_span);
        arena_destroy(&src_arena);
        scratch_end(sc);
        return 0;
    }

    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    i32 dst_cols = dcb - dca + 1;
    Str *row_vals = arena_push_raw(sc.arena, Str, dst_cols);
    Str *seq_tmp = arena_push_raw(sc.arena, Str, i32_max(src_rows, src_cols));
    NoteTblBuf out = note_tbl_buf_init(span_len + (drb - dra + 1) * (i64)dst_cols * NTBL_OPS_FILL_HINT_PAD);
    if (dra >= total_rows && doc->total_bytes > 0) {
        u8 lb = doc_byte_at(doc, doc->total_bytes - 1);
        if (lb != '\n' && lb != '\r') note_tbl_buf_push(&out, eol_b, eol_len);
    }
    for (i64 r = dra; r <= drb && !out.failed; ++r) {
        i64 ls = pos, oeol_s = 0, oeol_len = 0;
        Str oline = STR_EMPTY;
        if (raw_span && r <= exist_end) {
            oline = note_tbl_next_line(raw_span, span_len, &pos);
            oeol_s = ls + (i64)oline.len;
            oeol_len = pos - oeol_s;
        }
        i32 onc = note_tbl_parse_row(oline, delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0);
        ArenaTemp rt = arena_temp_begin(sc.arena);
        for (i32 ci = 0; ci < dst_cols; ++ci) {
            i32 gc = dca + ci;
            if (r >= sra && r <= srb && gc >= sca && gc <= scb) {
                row_vals[ci] = src_grid[(usize)(r - sra) * (usize)src_cols + (usize)(gc - sca)];
            } else if (vert) {
                i32 sc_i = i32_clamp(0, gc - sca, src_cols - 1);
                for (i32 si = 0; si < src_rows; ++si) seq_tmp[si] = src_grid[(usize)si * (usize)src_cols + (usize)sc_i];
                i64 step_i = r - sra;
                i64 base_r = sra + (((step_i % (i64)src_rows) + (i64)src_rows) % (i64)src_rows);
                row_vals[ci] = note_tbl_autofill_gen(sc.arena, seq_tmp, src_rows, step_i, r - base_r, 0, mode);
            } else {
                i32 sr_i = (i32)i64_clamp(0, r - sra, (i64)(src_rows - 1));
                for (i32 si = 0; si < src_cols; ++si) seq_tmp[si] = src_grid[(usize)sr_i * (usize)src_cols + (usize)si];
                i64 step_i = (i64)(gc - sca);
                i32 base_c = sca + (i32)(((step_i % (i64)src_cols) + (i64)src_cols) % (i64)src_cols);
                row_vals[ci] = note_tbl_autofill_gen(sc.arena, seq_tmp, src_cols, step_i, 0, gc - base_c, mode);
            }
            if (ts && !(r >= sra && r <= srb && gc >= sca && gc <= scb)) {
                row_vals[ci] = note_tbl_format_committed_val(sc.arena, ts, r, gc, row_vals[ci]);
            }
        }
        note_tbl_emit_row_merged(sc.arena, &out, oline, delim, cells, onc, dca, row_vals, dst_cols);
        arena_temp_end(rt);
        if (r < drb) note_tbl_buf_push(&out, oeol_len > 0 ? (raw_span + oeol_s) : eol_b, oeol_len > 0 ? oeol_len : eol_len);
    }
    b32 ok = !out.failed && note_tbl_replace_span(doc, span_s, span_len, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    os_mem_free(raw_span);
    arena_destroy(&src_arena);
    scratch_end(sc);
    return ok;
}

static b32 note_tbl_autofill_range(NoteDoc *doc, u8 delim,
                                   i64 sr0, i32 sc0, i64 sr1, i32 sc1,
                                   i64 dr0, i32 dc0, i64 dr1, i32 dc1,
                                   NoteTblFillMode mode, f64 now_sec) {
    return note_tbl_autofill_range_ts(doc, delim, 0, sr0, sc0, sr1, sc1, dr0, dc0, dr1, dc1, mode, now_sec);
}

static b32 note_tbl_fill_dir(NoteDoc *doc, u8 delim, i64 r0, i32 c0, i64 r1, i32 c1,
                             i64 min_row, b32 is_right, f64 now_sec) {
    if (!note_tbl_norm_range(doc, &r0, &c0, &r1, &c1)) return 0;
    if (!is_right) {
        if (r1 > r0) return note_tbl_autofill_range(doc, delim, r0, c0, r0, c1, r0, c0, r1, c1, NTBL_FILL_COPY, now_sec);
        if (r0 > min_row) return note_tbl_autofill_range(doc, delim, r0 - 1, c0, r0 - 1, c1, r0 - 1, c0, r0, c1, NTBL_FILL_COPY, now_sec);
        return 0;
    }
    if (c1 > c0) return note_tbl_autofill_range(doc, delim, r0, c0, r1, c0, r0, c0, r1, c1, NTBL_FILL_COPY, now_sec);
    if (c0 > 0) return note_tbl_autofill_range(doc, delim, r0, c0 - 1, r1, c0 - 1, r0, c0 - 1, r1, c0, NTBL_FILL_COPY, now_sec);
    return 0;
}

static b32 note_tbl_append_col_empty_doc(NoteDoc *doc, u8 delim, i32 cur_cols, f64 now_sec) {
    if (!doc || doc->total_bytes > 0) return 0;
    i32 nd = i32_clamp(1, cur_cols, NOTE_TBL_MAX_COLS - 1);
    u8 buf[NOTE_TBL_MAX_COLS];
    mem_set(buf, delim, (usize)nd);
    return note_tbl_replace_span(doc, 0, 0, buf, (i64)nd, now_sec);
}

static i64 note_tbl_autofill_dblclick_target(const NoteDoc *doc, u8 delim,
                                             i64 r0, i32 c0, i64 r1, i32 c1, i64 total_rows) {
    if (!doc || r1 + 1 >= total_rows) return r1;
    i32 adj_cols[2] = { c0 - 1, c1 + 1 };
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    u8 *tbuf = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i64 best = r1;
    for (i32 ai = 0; ai < 2; ++ai) {
        i32 ac = adj_cols[ai];
        if (ac < 0 || ac >= NOTE_TBL_MAX_COLS) continue;
        if (!note_tbl_cell_nonempty(doc, delim, r1 + 1, ac, lbuf, cells, tbuf)) continue;
        i64 r = r1 + 1;
        i32 steps = 0;
        while (r + 1 < total_rows && steps < NTBL_OPS_FILL_DBL_MAX) {
            if (!note_tbl_cell_nonempty(doc, delim, r + 1, ac, lbuf, cells, tbuf)) break;
            r++;
            steps++;
        }
        if (r > best) {
            best = r;
            break;
        }
    }
    scratch_end(sc);
    (void)r0;
    return best;
}

/* ---- Summary Footer Detection & Formula-Aware Sort with Row Permutation Map ---- */

static b32 note_tbl_is_summary_label(Str s) {
    if (s.len <= 0) return 0;
    static const char *const kKw[] = { "GRAND TOTAL", "SUBTOTAL", "SUMMARY", "TOTALS", "TOTAL", "SUM" };
    for (isize i = 0; i < (isize)countof(kKw); ++i) {
        Str kw = str_from_cstr(kKw[i]);
        if (s.len >= kw.len && str_eq_nocase(str_slice(s, 0, kw.len), kw) &&
            (s.len == kw.len || !ascii_is_alpha(s.data[kw.len]))) {
            return 1;
        }
    }
    return 0;
}

static b32 note_tbl_cell_has_vert_agg(Str f, isize row_idx) {
    static const char *const kAgg[] = { "SUM", "AVERAGE", "AVG", "MIN", "MAX", "COUNT" };
    b32 in_q = 0;
    for (isize p = 1; p < f.len; ++p) {
        if (f.data[p] == '"') {
            in_q = !in_q;
            continue;
        }
        if (in_q || ascii_is_alnum(f.data[p - 1]) || f.data[p - 1] == '_') continue;
        isize open_p = IDX_NONE;
        for (isize ai = 0; ai < (isize)countof(kAgg); ++ai) {
            Str fn = str_from_cstr(kAgg[ai]);
            if (p + fn.len < f.len && str_eq_nocase(str_slice(f, p, p + fn.len), fn)) {
                isize q = p + fn.len;
                while (q < f.len && ascii_is_space(f.data[q])) q++;
                if (q < f.len && f.data[q] == '(') {
                    open_p = q + 1;
                    break;
                }
            }
        }
        if (open_p < 0) continue;
        i32 depth = 1;
        b32 aq = 0;
        for (isize q = open_p; q < f.len && depth > 0; ++q) {
            u8 ch = f.data[q];
            if (ch == '"') aq = !aq;
            else if (!aq && ch == '(') depth++;
            else if (!aq && ch == ')') depth--;
            else if (!aq && depth == 1 && (ch == '$' || ascii_is_alpha(ch)) &&
                     (q == open_p || (!ascii_is_alnum(f.data[q - 1]) && f.data[q - 1] != '_'))) {
                NoteTblA1Tok t1, t2;
                if (note_tbl_parse_a1_tok(f, q, &t1)) {
                    isize cp = t1.end_pos;
                    while (cp < f.len && ascii_is_space(f.data[cp])) cp++;
                    if (cp < f.len && f.data[cp] == ':') {
                        isize rp = cp + 1;
                        while (rp < f.len && ascii_is_space(f.data[rp])) rp++;
                        if (note_tbl_parse_a1_tok(f, rp, &t2)) {
                            i64 rlo = i64_min(t1.row1, t2.row1) - 1, rhi = i64_max(t1.row1, t2.row1) - 1;
                            if (rhi < (i64)row_idx && (rhi - rlo + 1) >= 2) return 1;
                            q = t2.end_pos - 1;
                        } else if (t1.row1 - 1 < (i64)row_idx && (i64)row_idx - (t1.row1 - 1) >= 2) return 1;
                    }
                }
            }
        }
    }
    return 0;
}

static b32 note_tbl_row_is_summary_footer(Str line, isize row_idx, u8 delim,
                                          NoteTblCell *cells, u8 *text_buf, b32 *out_empty) {
    *out_empty = 1;
    i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, text_buf, NOTE_TBL_CELL_TEXT_CAP, 0);
    b32 lbl_ok = 0, has_val = 0;
    for (i32 c = 0; c < nc; ++c) {
        Str cv = str_trim(str_make(text_buf + cells[c].text_off, cells[c].text_len));
        if (cv.len <= 0) continue;
        *out_empty = 0;
        if (c == 0 && note_tbl_is_summary_label(cv)) lbl_ok = 1;
        if (cv.len >= 2 && cv.data[0] == '=') {
            has_val = 1;
            if (note_tbl_cell_has_vert_agg(cv, row_idx)) return 1;
        } else if (note_tbl_str_is_numeric(cv, 0)) has_val = 1;
    }
    return (lbl_ok && has_val) ? 1 : 0;
}

static void note_tbl_emit_sort_row(Arena *a, NoteTblBuf *out, Str line, u8 delim,
                                   i64 old_r, i64 new_r, NoteTblCell *cells, u8 *text_buf) {
    if (old_r == new_r || str_find(line, STR("=")) < 0) {
        note_tbl_buf_push_str(out, line);
        return;
    }
    i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, text_buf, NOTE_TBL_CELL_TEXT_CAP, 0);
    b32 any_f = 0;
    for (i32 c = 0; c < nc; ++c) {
        Str cv = str_trim(str_make(text_buf + cells[c].text_off, cells[c].text_len));
        if (cv.len >= 2 && cv.data[0] == '=') {
            any_f = 1;
            break;
        }
    }
    if (!any_f) {
        note_tbl_buf_push_str(out, line);
        return;
    }
    for (i32 c = 0; c < nc && !out->failed; ++c) {
        if (c > 0) note_tbl_buf_push_byte(out, delim);
        Str raw = str_make(text_buf + cells[c].text_off, cells[c].text_len), tr = str_trim(raw);
        if (tr.len >= 2 && tr.data[0] == '=') {
            note_tbl_buf_push_str(out, note_tbl_format_cell(a, note_tbl_rewrite_formula_ex(a, raw, 1, old_r + 1, new_r + 1), delim));
        } else note_tbl_buf_push_cell(out, line, cells[c]);
    }
    note_tbl_buf_push_tail(out, line, cells, nc);
}

static NoteTblSortStatus note_tbl_sort_by_col_perm(NoteDoc *doc, u8 delim, i32 col, b32 desc,
                                                   b32 has_header, f64 now_sec,
                                                   isize **out_old_to_new, isize *out_sort_count,
                                                   isize *out_start_row) {
    if (out_old_to_new) *out_old_to_new = 0;
    if (out_sort_count) *out_sort_count = 0;
    if (out_start_row) *out_start_row = 0;
    if (!doc || col < 0 || col >= NOTE_TBL_MAX_COLS || doc->total_bytes <= 0) return NOTE_TBL_SORT_ERR;
    if (doc->total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) return NOTE_TBL_SORT_TOO_BIG;
    NoteTblDocLines dl;
    b32 ml_q = 0;
    if (!note_tbl_load_doc_checked(doc, delim, &dl, &ml_q)) return ml_q ? NOTE_TBL_SORT_ML_QUOTES : NOTE_TBL_SORT_TOO_BIG;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    u8 *text_buf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    isize start_row = has_header ? 1 : 0, scan = dl.line_count;
    b32 found_sum = 0;
    while (scan > start_row) {
        b32 is_empty = 0;
        b32 is_sum = note_tbl_row_is_summary_footer(dl.lines[scan - 1], scan - 1, delim, cells, text_buf, &is_empty);
        if (!is_empty && !is_sum) break;
        if (is_sum) found_sum = 1;
        scan--;
    }
    isize end_row = found_sum ? scan : dl.line_count;
    isize sort_count = (end_row > start_row) ? (end_row - start_row) : 0;
    if (sort_count <= 1) {
        scratch_end(scratch);
        note_tbl_free_doc_lines(&dl);
        return NOTE_TBL_SORT_UNCHANGED;
    }
    NoteTblSortRow *rows = (NoteTblSortRow *)os_mem_alloc((usize)sort_count * NOTE_TBL_GROW_FACTOR * sizeof(NoteTblSortRow));
    if (!rows) {
        scratch_end(scratch);
        note_tbl_free_doc_lines(&dl);
        return NOTE_TBL_SORT_ERR;
    }
    NoteTblSortRow *tmp = rows + sort_count;
    Arena key_arena = arena_create(KB(NOTE_TBL_KEY_ARENA_KB));
    for (isize i = 0; i < sort_count; ++i) {
        Str line = dl.lines[start_row + i], key = STR_EMPTY;
        i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, text_buf, NOTE_TBL_CELL_TEXT_CAP, 0);
        if (col < nc) {
            key = cells[col].quoted ? str_clone(&key_arena, str_make(text_buf + cells[col].text_off, cells[col].text_len))
                                    : str_make(line.data + cells[col].raw_s, (isize)(cells[col].raw_e - cells[col].raw_s));
        }
        Str kt = str_trim(key);
        if (kt.len >= 2 && kt.data[0] == '=') {
            char ev_buf[NTBL_OPS_NUM_DIG_CAP * 2];
            Str ev = note_sheet_eval_cell_at_pub(doc, delim, kt, (i64)(start_row + i), col, has_header,
                                                 ev_buf, (isize)sizeof(ev_buf));
            if (ev.len > 0) key = str_clone(&key_arena, ev);
        }
        f64 nv = 0.0;
        b32 empty = (str_trim(key).len == 0) ? 1 : 0;
        b32 is_num = (!empty && note_tbl_str_is_numeric(key, &nv)) ? 1 : 0;
        rows[i] = (NoteTblSortRow){ line, key, nv, is_num, empty, i };
    }
    note_tbl_merge_sort_rows(rows, tmp, sort_count, desc);
    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    NoteTblBuf out = note_tbl_buf_init(dl.src_len + (i64)dl.line_count);
    for (isize i = 0; i < dl.line_count && !out.failed; ++i) {
        if (i > 0) note_tbl_buf_push(&out, eol_b, eol_len);
        if (i < start_row || i >= end_row) {
            note_tbl_buf_push_str(&out, dl.lines[i]);
        } else {
            ArenaTemp rt = arena_temp_begin(scratch.arena);
            isize si = i - start_row;
            note_tbl_emit_sort_row(scratch.arena, &out, rows[si].line, delim,
                                   (i64)(start_row + rows[si].orig_idx), (i64)i, cells, text_buf);
            arena_temp_end(rt);
        }
    }
    if (!out.failed && dl.has_trailing_eol) note_tbl_buf_push(&out, eol_b, eol_len);
    NoteTblSortStatus status = NOTE_TBL_SORT_ERR;
    if (!out.failed) {
        if (out.len == dl.src_len && mem_eq(out.data, dl.src, (usize)out.len)) status = NOTE_TBL_SORT_UNCHANGED;
        else if (note_tbl_replace_span(doc, 0, doc->total_bytes, out.data, out.len, now_sec)) status = NOTE_TBL_SORT_CHANGED;
    }
    if (status == NOTE_TBL_SORT_CHANGED && out_old_to_new) {
        isize *map = (isize *)os_mem_alloc((usize)sort_count * sizeof(isize));
        if (map) {
            for (isize i = 0; i < sort_count; ++i) map[rows[i].orig_idx] = i;
            *out_old_to_new = map;
            if (out_sort_count) *out_sort_count = sort_count;
            if (out_start_row) *out_start_row = start_row;
        }
    }
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    arena_destroy(&key_arena);
    os_mem_free(rows);
    note_tbl_free_doc_lines(&dl);
    return status;
}

/* ---- Case-Insensitive Row Filter Matching ---- */

static b32 note_tbl_str_contains_nocase(Str hay, Str needle) {
    if (needle.len <= 0) return 1;
    if (hay.len < needle.len) return 0;
    u8 n0 = ascii_lower(needle.data[0]);
    for (isize i = 0; i <= hay.len - needle.len; ++i) {
        if (ascii_lower(hay.data[i]) != n0) continue;
        if (str_eq_nocase(str_slice(hay, i, i + needle.len), needle)) return 1;
    }
    return 0;
}

static b32 note_tbl_ops_row_matches_filter(const NoteDoc *doc, i64 row, u8 delim, Str query) {
    if (query.len <= 0) return 1;
    if (!doc || row < 0 || row >= doc_total_lines(doc)) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP), *tbuf = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i64 got = doc_read_line(doc, row, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    b32 matched = 0;
    if (got > 0) {
        i32 nc = note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells, NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
        for (i32 c = 0; c < nc; ++c) {
            if (cells[c].text_len > 0 && note_tbl_str_contains_nocase(str_make(tbuf + cells[c].text_off, cells[c].text_len), query)) {
                matched = 1;
                break;
            }
        }
    }
    scratch_end(sc);
    return matched;
}

/* ---- Pure Table Ops Helpers (Column Shift, Find Offset Map, Formula Ref Check & Datetime) ---- */

static void note_tbl_shift_cols(NoteTableState *ts, i32 at_col, b32 is_ins) {
    if (at_col < 0 || at_col >= NOTE_TBL_MAX_COLS) return;
    i32 tail = NOTE_TBL_MAX_COLS - 1 - at_col, clr = is_ins ? at_col : (NOTE_TBL_MAX_COLS - 1);
    if (tail > 0) {
        i32 dst = is_ins ? (at_col + 1) : at_col, src = is_ins ? at_col : (at_col + 1);
        mem_move(&ts->col_widths[dst], &ts->col_widths[src], (usize)tail * sizeof(ts->col_widths[0]));
        mem_move(&ts->col_manual[dst], &ts->col_manual[src], (usize)tail * sizeof(ts->col_manual[0]));
        mem_move(&ts->col_fmt[dst], &ts->col_fmt[src], (usize)tail * sizeof(ts->col_fmt[0]));
        mem_move(&ts->col_align[dst], &ts->col_align[src], (usize)tail * sizeof(ts->col_align[0]));
    }
    ts->col_widths[clr] = 0;
    ts->col_manual[clr] = 0;
    ts->col_fmt[clr] = COL_FMT_AUTO;
    ts->col_align[clr] = COL_ALIGN_AUTO;
    if (is_ins && table_col_h_is_valid(ts->col_selected) && table_col_h_to_idx0(ts->col_selected) >= at_col) {
        ts->col_selected = table_col_h_from_idx0(i32_min(table_col_h_to_idx0(ts->col_selected) + 1, NOTE_TBL_MAX_COLS - 1));
    } else if (!is_ins && table_col_h_to_idx0(ts->col_selected) == at_col) ts->col_selected = table_col_h_nil();
    else if (!is_ins && table_col_h_to_idx0(ts->col_selected) > at_col) ts->col_selected = table_col_h_from_idx0(table_col_h_to_idx0(ts->col_selected) - 1);
}

static b32 note_tbl_ops_offset_to_rc(const NoteDoc *doc, u8 delim, i64 match_off, i64 *out_row, i32 *out_col) {
    if (!doc) return 0;
    i64 off = i64_clamp(0, match_off, doc->total_bytes), row = doc_line_from_offset(doc, off), lstart = 0, lend = 0;
    doc_line_bounds(doc, row, &lstart, &lend, 0);
    i64 rel = i64_clamp(0, off - lstart, i64_max(0, lend - lstart));
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i32 nc = note_tbl_parse_row(note_tbl_read_line_arena(sc.arena, doc, row, 0, 0), delim, cells, NOTE_TBL_MAX_COLS, 0, 0, 0);
    i32 col = (nc > 0) ? (nc - 1) : 0;
    for (i32 c = 0; c < nc; ++c) {
        if (rel <= (i64)cells[c].raw_e) {
            col = c;
            break;
        }
    }
    scratch_end(sc);
    if (out_row) *out_row = row;
    if (out_col) *out_col = col;
    return 1;
}

static b32 note_tbl_ops_can_insert_ref(Str s, isize cursor) {
    isize lead = 0;
    while (lead < s.len && (s.data[lead] == ' ' || s.data[lead] == '\t')) lead++;
    if (lead >= s.len || s.data[lead] != '=') return 0;
    b32 in_q = 0;
    for (isize i = 0; i < cursor && i < s.len; ++i) if (s.data[i] == '"') in_q = !in_q;
    if (in_q) return 0;
    isize p = isize_clamp(0, cursor, s.len);
    while (p > 0 && (s.data[p - 1] == ' ' || s.data[p - 1] == '\t')) p--;
    if (p <= 0) return 0;
    u8 ch = s.data[p - 1];
    return (ch == '=' || ch == '(' || ch == ',' || ch == ';' || ch == ':' || ch == '+' ||
            ch == '-' || ch == '*' || ch == '/' || ch == '&' || ch == '^' || ch == '<' || ch == '>') ? 1 : 0;
}

static b32 note_tbl_ops_paste_sel(NoteDoc *doc, u8 delim, const NoteTableState *ts,
                                  i64 r0, i32 c0, i64 r1, i32 c1, Str clip, f64 now_sec, b32 *out_too_big) {
    if (out_too_big) *out_too_big = 0;
    if (!doc || clip.len <= 0) return 0;
    if (str_find(clip, STR("\n")) < 0 && str_find(clip, STR("\r")) < 0 && str_find(clip, STR("\t")) < 0) {
        if (r1 > r0 || c1 > c0) return note_tbl_fill_batch_value_ts(doc, delim, ts, r0, c0, r1, c1, clip, now_sec);
        ArenaTemp sc = scratch_begin(0, 0);
        b32 ok = note_tbl_set_cell(doc, delim, r0, c0, ts ? note_tbl_format_committed_val(sc.arena, ts, r0, c0, clip) : clip, now_sec);
        scratch_end(sc);
        return ok;
    }
    return note_tbl_paste_range_ex(doc, delim, r0, c0, clip, now_sec, out_too_big);
}

static Str note_tbl_ops_fmt_now_datetime(b32 is_date_col, char *dt_buf, isize dt_cap) {
    enum { NTBL_SECS_HR = 3600, NTBL_SECS_MIN = 60 };
    dt_buf[0] = 0;
    i64 sec = os_unix_time_sec(), loc = (sec > 0) ? (sec + (i64)os_utc_offset_sec()) : 0;
    i64 days = (loc >= 0) ? (loc / NSD_SECS_PER_DAY) : ((loc - (NSD_SECS_PER_DAY - 1)) / NSD_SECS_PER_DAY);
    i64 rem = loc - days * NSD_SECS_PER_DAY, y = NSD_YEAR_FALLBACK, m = 1, d = 1;
    if (sec > 0) note_sheet_days_to_ymd(days, &y, &m, &d);
    if (is_date_col) cstr_fmt(dt_buf, dt_cap, "%lld/%lld/%04lld", m, d, y);
    else cstr_fmt(dt_buf, dt_cap, "%04lld-%02lld-%02lld %02lld:%02lld", y, m, d, rem / NTBL_SECS_HR, (rem % NTBL_SECS_HR) / NTBL_SECS_MIN);
    return str_from_cstr(dt_buf);
}
