#pragma once

/*
 * app/note_sheet_refs.h — Whole-Column References, Header-Name Resolution,
 * Formula Display Formatting & Live Header-Rename Refactoring (Pure C11).
 *
 * Included by app/note_sheet_eval.h (compiled via app/note_views.c).
 * Zero libc/POSIX/libm, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NSH_REF_MAX_COL_CH       = 2,
    NSH_REF_RENAME_MAX_ROWS  = 65536,
    NSH_REF_EXCEL_EPOCH      = 25569,
    NSH_REF_EXCEL_SERIAL_MAX = 2958465,
    NSH_REF_REWRITE_PAD      = 16,
    NSH_REF_BRACKET_EXTRA    = 4,
};

typedef struct {
    i64 r0, r1;
    i32 c0, c1;
    b32 skip_self;
    b32 empty;
} NshRangeRef;

static inline void nsh_skip_ws(Str s, isize *io_pos) {
    while (*io_pos < s.len && ascii_is_space(s.data[*io_pos])) (*io_pos)++;
}

static inline b32 nsh_at_arg_end(Str s, isize pos) {
    nsh_skip_ws(s, &pos);
    return (pos < s.len && (s.data[pos] == ',' || s.data[pos] == ';' || s.data[pos] == ')')) ? 1 : 0;
}

/* ---- A1 Cell, Whole-Column & Header-Name Parsers ---- */

static b32 nsh_parse_a1_ref(Str s, isize *io_pos, i64 *out_row, i32 *out_col) {
    isize p = *io_pos;
    nsh_skip_ws(s, &p);
    b32 ods = 0;
    if (p + 1 < s.len && s.data[p] == '[' && s.data[p + 1] == '.') {
        p += 2;
        ods = 1;
    } else if (p < s.len && s.data[p] == '.') {
        p++;
        ods = 1;
    }
    if (p < s.len && s.data[p] == '$') p++;
    i32 col = 0;
    i32 letters = 0;
    while (p < s.len && ascii_is_alpha(s.data[p]) && letters < NSH_REF_MAX_COL_CH) {
        col = col * NOTE_TBL_ALPHA_BASE + (i32)(ascii_upper(s.data[p++]) - 'A' + 1);
        letters++;
    }
    if (letters <= 0 || (p < s.len && ascii_is_alpha(s.data[p]))) return 0;
    if (p < s.len && s.data[p] == '$') p++;
    isize d0 = p;
    i64 row1 = 0;
    while (p < s.len && ascii_is_digit(s.data[p])) {
        if (row1 < (i64)NOTE_TBL_SORT_MAX_ROWS) row1 = row1 * NSH_EVAL_DEC_BASE + (i64)(s.data[p] - '0');
        p++;
    }
    col -= 1;
    if (p == d0 || row1 <= 0 || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    if (p < s.len && (ascii_is_alpha(s.data[p]) || s.data[p] == '_')) return 0;
    if (ods && p < s.len && s.data[p] == ']') p++;
    *io_pos = p;
    *out_row = row1 - 1;
    *out_col = col;
    return 1;
}

static b32 nsh_parse_col_letters(Str s, isize *io_pos, i32 *out_col, b32 *out_had_dollar) {
    isize p = *io_pos;
    nsh_skip_ws(s, &p);
    b32 had_dollar = 0;
    if (p < s.len && s.data[p] == '$') {
        had_dollar = 1;
        p++;
    }
    i32 col = 0;
    i32 letters = 0;
    while (p < s.len && ascii_is_alpha(s.data[p]) && letters < NSH_REF_MAX_COL_CH) {
        col = col * NOTE_TBL_ALPHA_BASE + (i32)(ascii_upper(s.data[p++]) - 'A' + 1);
        letters++;
    }
    if (letters <= 0) return 0;
    if (p < s.len && (ascii_is_alnum(s.data[p]) || s.data[p] == '_')) return 0;
    col -= 1;
    if (col < 0 || col >= NOTE_TBL_MAX_COLS) return 0;
    *io_pos = p;
    if (out_col) *out_col = col;
    if (out_had_dollar) *out_had_dollar = had_dollar;
    return 1;
}

static b32 nsh_parse_bracket_hdr(Str s, isize *io_pos, Str *out_name) {
    isize p = *io_pos;
    nsh_skip_ws(s, &p);
    if (p >= s.len || s.data[p] != '[') return 0;
    if (p + 1 < s.len && s.data[p + 1] == '.') return 0;
    isize q = p + 1;
    while (q < s.len && s.data[q] != ']' && s.data[q] != '\r' && s.data[q] != '\n') q++;
    if (q >= s.len || s.data[q] != ']') return 0;
    Str name = str_trim(str_slice(s, p + 1, q));
    if (name.len <= 0) return 0;
    *io_pos = q + 1;
    if (out_name) *out_name = name;
    return 1;
}

static i32 nsh_find_header_col(Arena *arena, const NoteDoc *doc, u8 delim, Str name) {
    name = str_trim(name);
    if (!arena || !doc || name.len <= 0 || doc_total_lines(doc) <= 0) return IDX_NONE;
    ArenaTemp tmp = arena_temp_begin(arena);
    u8 *lbuf = arena_push_raw(arena, u8, NOTE_LINE_READ_CAP);
    u8 *tbuf = arena_push_raw(arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i64 got = doc_read_line(doc, 0, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    i32 found = IDX_NONE;
    if (got > 0) {
        i32 nc = note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells,
                                    NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
        for (i32 c = 0; c < nc; ++c) {
            Str hdr = str_trim(str_make(tbuf + cells[c].text_off, cells[c].text_len));
            if (hdr.len > 0 && str_eq_nocase(hdr, name)) {
                found = c;
                break;
            }
        }
    }
    arena_temp_end(tmp);
    return found;
}

static b32 nsh_parse_range_ref(Arena *arena, const NoteDoc *doc, u8 delim, Str expr, isize *io_pos,
                               b32 has_header, b32 allow_single_cell, b32 require_range,
                               NshRangeRef *out, b32 *out_name_err, b32 *out_err) {
    isize p = *io_pos;
    nsh_skip_ws(expr, &p);
    if (p >= expr.len) return 0;
    i64 total_rows = doc_total_lines(doc);
    i64 first_data = has_header ? 1 : 0;

    /* 1. Bracketed header reference: [Header Name] or [Header1]:[Header2] */
    if (expr.data[p] == '[' && !(p + 1 < expr.len && expr.data[p + 1] == '.')) {
        isize p1 = p;
        Str h0 = STR_EMPTY;
        if (!nsh_parse_bracket_hdr(expr, &p1, &h0)) {
            if (out_err) *out_err = 1;
            return 0;
        }
        isize pa = p1;
        nsh_skip_ws(expr, &pa);
        if (pa < expr.len && expr.data[pa] == ':') {
            isize p2 = pa + 1;
            Str h1 = STR_EMPTY;
            if (!nsh_parse_bracket_hdr(expr, &p2, &h1)) {
                if (out_err) *out_err = 1;
                return 0;
            }
            i32 c0 = nsh_find_header_col(arena, doc, delim, h0);
            i32 c1 = nsh_find_header_col(arena, doc, delim, h1);
            if (c0 < 0 || c1 < 0) {
                if (out_name_err) *out_name_err = 1;
                if (out_err) *out_err = 1;
                return 0;
            }
            *out = (NshRangeRef){ 1, total_rows - 1, c0, c1, 1, (1 >= total_rows) ? 1 : 0 };
            *io_pos = p2;
            return 1;
        }
        if (require_range || nsh_at_arg_end(expr, p1)) {
            i32 c0 = nsh_find_header_col(arena, doc, delim, h0);
            if (c0 < 0) {
                if (out_name_err) *out_name_err = 1;
                if (out_err) *out_err = 1;
                return 0;
            }
            *out = (NshRangeRef){ 1, total_rows - 1, c0, c0, 1, (1 >= total_rows) ? 1 : 0 };
            *io_pos = p1;
            return 1;
        }
        return 0;
    }

    /* 2. A1 cell ref, A1:B2 rect range, or open-ended A2:A / $A$2:$A / A2:C */
    {
        isize p1 = p;
        i64 r0 = 0, r1 = 0;
        i32 c0 = 0, c1 = 0;
        if (nsh_parse_a1_ref(expr, &p1, &r0, &c0)) {
            nsh_skip_ws(expr, &p1);
            if (p1 < expr.len && expr.data[p1] == ':') {
                p1++;
                if (nsh_parse_a1_ref(expr, &p1, &r1, &c1)) {
                    *out = (NshRangeRef){ r0, r1, c0, c1, 0, 0 };
                    *io_pos = p1;
                    return 1;
                }
                if (nsh_parse_col_letters(expr, &p1, &c1, 0)) {
                    *out = (NshRangeRef){ r0, total_rows - 1, c0, c1, 1, (r0 >= total_rows) ? 1 : 0 };
                    *io_pos = p1;
                    return 1;
                }
                if (out_err) *out_err = 1;
                return 0;
            }
            if (allow_single_cell && (require_range || nsh_at_arg_end(expr, p1))) {
                *out = (NshRangeRef){ r0, r0, c0, c0, 0, 0 };
                *io_pos = p1;
                return 1;
            }
            return 0;
        }
    }

    /* 3. Whole-column A:A / $A:$A / A:C / $A:$C and shorthand $A / $AB */
    {
        isize p1 = p;
        i32 c0 = 0, c1 = 0;
        b32 had_dollar = 0;
        if (nsh_parse_col_letters(expr, &p1, &c0, &had_dollar)) {
            nsh_skip_ws(expr, &p1);
            if (p1 < expr.len && expr.data[p1] == ':') {
                p1++;
                if (!nsh_parse_col_letters(expr, &p1, &c1, 0)) {
                    if (out_err) *out_err = 1;
                    return 0;
                }
                *out = (NshRangeRef){ first_data, total_rows - 1, c0, c1, 1, (first_data >= total_rows) ? 1 : 0 };
                *io_pos = p1;
                return 1;
            }
            if (had_dollar && (require_range || nsh_at_arg_end(expr, p1))) {
                *out = (NshRangeRef){ first_data, total_rows - 1, c0, c0, 1, (first_data >= total_rows) ? 1 : 0 };
                *io_pos = p1;
                return 1;
            }
        }
    }

    /* 4. Bare single-word header name: Subtotal, Qty, Unit_Price */
    if (ascii_is_alpha(expr.data[p]) || expr.data[p] == '_') {
        isize p1 = p;
        while (p1 < expr.len && (ascii_is_alnum(expr.data[p1]) || expr.data[p1] == '_')) p1++;
        Str ident = str_slice(expr, p, p1);
        isize p2 = p1;
        nsh_skip_ws(expr, &p2);
        b32 is_call = (p2 < expr.len && expr.data[p2] == '(') ? 1 : 0;
        b32 is_bool = (str_eq_nocase(ident, STR("TRUE")) || str_eq_nocase(ident, STR("FALSE"))) ? 1 : 0;
        if (!is_call && !is_bool && (require_range || nsh_at_arg_end(expr, p2))) {
            i32 hcol = nsh_find_header_col(arena, doc, delim, ident);
            if (hcol >= 0) {
                *out = (NshRangeRef){ 1, total_rows - 1, hcol, hcol, 1, (1 >= total_rows) ? 1 : 0 };
                *io_pos = p1;
                return 1;
            }
            if (require_range) {
                if (out_name_err) *out_name_err = 1;
                if (out_err) *out_err = 1;
                return 0;
            }
        }
    }
    return 0;
}

/* ---- Formula Display Formatting (100% parity with note_tbl_fmt_cell_val) ---- */

Str note_sheet_format_eval_pub(Str raw_val, u8 col_fmt, char *out_buf, isize out_cap) {
    if (!raw_val.data || raw_val.len <= 0 || raw_val.data[0] == '#' ||
        col_fmt == (u8)COL_FMT_AUTO || col_fmt == (u8)COL_FMT_TEXT ||
        !out_buf || out_cap <= 2) {
        return raw_val;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    Str fmt = note_tbl_fmt_cell_val(sc.arena, raw_val, (NoteColFmt)col_fmt);
    if (fmt.len <= 0 && col_fmt == (u8)COL_FMT_DATE) {
        f64 nv = 0.0;
        if (note_tbl_parse_loose_num(raw_val, &nv, 0) &&
            nv >= 1.0 && nv <= (f64)NSH_REF_EXCEL_SERIAL_MAX) {
            i64 serial = (i64)nsh_f64_floor(nv + NSH_EVAL_ROUND);
            fmt = note_sheet_fmt_days(sc.arena, serial - (i64)NSH_REF_EXCEL_EPOCH, NDATE_STYLE_MDY);
        }
    }
    Str res = raw_val;
    if (fmt.len > 0) {
        isize n = isize_min(fmt.len, out_cap - 1);
        mem_copy(out_buf, fmt.data, (usize)n);
        out_buf[n] = 0;
        res = str_make(out_buf, n);
    }
    scratch_end(sc);
    return res;
}

/* ---- Live Header Rename Formula Refactoring ---- */

static b32 nsh_is_simple_hdr_ident(Str s) {
    if (!s.data || s.len <= 0) return 0;
    if (!ascii_is_alpha(s.data[0]) && s.data[0] != '_') return 0;
    for (isize i = 1; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (!ascii_is_alnum(ch) && ch != '_') return 0;
    }
    if (str_eq_nocase(s, STR("TRUE")) || str_eq_nocase(s, STR("FALSE"))) return 0;
    isize p = 0;
    i64 rr = 0;
    i32 rc = 0;
    if (nsh_parse_a1_ref(s, &p, &rr, &rc) && p == s.len) return 0;
    return 1;
}

static Str nsh_rewrite_formula_hdr(Arena *a, Str formula, Str old_hdr, Str new_hdr,
                                   b32 new_is_ident, b32 *out_changed) {
    *out_changed = 0;
    if (!a || formula.len < 2 || formula.data[0] != '=' || old_hdr.len <= 0 || new_hdr.len <= 0) {
        return formula;
    }
    isize max_occ = (formula.len / isize_max(1, old_hdr.len)) + 1;
    isize cap = formula.len + max_occ * (new_hdr.len + NSH_REF_BRACKET_EXTRA) + NSH_REF_REWRITE_PAD;
    char *buf = arena_push_raw(a, char, cap);
    StrBuf sb = sb_from_buf(buf, cap);
    isize p = 0;
    b32 in_quote = 0;
    while (p < formula.len) {
        u8 ch = formula.data[p];
        if (ch == '"') {
            in_quote = !in_quote;
            sb_char(&sb, (char)ch);
            p++;
            continue;
        }
        if (in_quote) {
            sb_char(&sb, (char)ch);
            p++;
            continue;
        }
        if (ch == '[' && !(p + 1 < formula.len && formula.data[p + 1] == '.')) {
            isize q = p + 1;
            while (q < formula.len && formula.data[q] != ']' &&
                   formula.data[q] != '\r' && formula.data[q] != '\n') q++;
            if (q < formula.len && formula.data[q] == ']') {
                Str inner = str_trim(str_slice(formula, p + 1, q));
                if (str_eq_nocase(inner, old_hdr)) {
                    sb_char(&sb, '[');
                    sb_str(&sb, new_hdr);
                    sb_char(&sb, ']');
                    *out_changed = 1;
                } else {
                    sb_str(&sb, str_slice(formula, p, q + 1));
                }
                p = q + 1;
                continue;
            }
        }
        if (ascii_is_alpha(ch) || ch == '_') {
            u8 prev = (p > 0) ? formula.data[p - 1] : 0u;
            b32 prev_ok = (p == 0 || (!ascii_is_alnum(prev) && prev != '_' &&
                                      prev != '.' && prev != '$' && prev != ':')) ? 1 : 0;
            isize q = p;
            while (q < formula.len && (ascii_is_alnum(formula.data[q]) || formula.data[q] == '_')) q++;
            Str tok = str_slice(formula, p, q);
            isize q_ns = q;
            nsh_skip_ws(formula, &q_ns);
            b32 next_ok = (q_ns >= formula.len || (formula.data[q_ns] != '(' && formula.data[q_ns] != ':')) ? 1 : 0;
            if (prev_ok && next_ok && str_eq_nocase(tok, old_hdr)) {
                if (new_is_ident) {
                    sb_str(&sb, new_hdr);
                } else {
                    sb_char(&sb, '[');
                    sb_str(&sb, new_hdr);
                    sb_char(&sb, ']');
                }
                *out_changed = 1;
            } else {
                sb_str(&sb, tok);
            }
            p = q;
            continue;
        }
        sb_char(&sb, (char)ch);
        p++;
    }
    return *out_changed ? str_make(sb.buf, sb.len) : formula;
}

i32 note_sheet_rename_header_refs_pub(NoteDoc *doc, u8 delim, i32 col, Str old_hdr, Str new_hdr, f64 now_sec) {
    (void)col;
    old_hdr = str_trim(old_hdr);
    new_hdr = str_trim(new_hdr);
    if (!doc || old_hdr.len <= 0 || new_hdr.len <= 0 || str_eq(old_hdr, new_hdr)) return 0;
    if (doc->total_bytes <= 0 || doc->total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) return 0;
    NoteTblDocLines dl;
    if (!note_tbl_load_doc_checked(doc, delim, &dl, 0)) return 0;

    b32 new_is_ident = nsh_is_simple_hdr_ident(new_hdr);
    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    Str *new_vals = arena_push_raw(scratch.arena, Str, NOTE_TBL_MAX_COLS);
    b32 *cell_dirty = arena_push_raw(scratch.arena, b32, NOTE_TBL_MAX_COLS);
    NoteTblBuf out = note_tbl_buf_init(dl.src_len + (i64)dl.line_count);
    isize max_r = isize_min(dl.line_count, (isize)NSH_REF_RENAME_MAX_ROWS);
    i32 updated_cells = 0;

    for (isize r = 0; r < dl.line_count && !out.failed; ++r) {
        if (r > 0) note_tbl_buf_push(&out, eol_b, eol_len);
        Str line = dl.lines[r];
        if (r == 0 || r >= max_r || line.len < 2 || str_find(line, STR("=")) < 0) {
            note_tbl_buf_push_str(&out, line);
            continue;
        }
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        u8 *tbuf = 0;
        i32 nc = note_tbl_parse_row_arena(scratch.arena, line, delim, cells, &tbuf);
        b32 row_dirty = 0;
        for (i32 c = 0; c < nc; ++c) {
            cell_dirty[c] = 0;
            if (cells[c].text_len < 2) continue;
            Str raw = str_make(tbuf + cells[c].text_off, cells[c].text_len);
            Str tr = str_trim(raw);
            if (tr.len < 2 || tr.data[0] != '=') continue;
            b32 chg = 0;
            Str rew = nsh_rewrite_formula_hdr(scratch.arena, tr, old_hdr, new_hdr, new_is_ident, &chg);
            if (chg) {
                cell_dirty[c] = 1;
                new_vals[c] = rew;
                row_dirty = 1;
                updated_cells++;
            }
        }
        if (row_dirty) {
            for (i32 c = 0; c < nc && !out.failed; ++c) {
                if (c > 0) note_tbl_buf_push_byte(&out, delim);
                if (cell_dirty[c]) note_tbl_buf_push_str(&out, note_tbl_format_cell(scratch.arena, new_vals[c], delim));
                else note_tbl_buf_push_cell(&out, line, cells[c]);
            }
            note_tbl_buf_push_tail(&out, line, cells, nc);
        } else {
            note_tbl_buf_push_str(&out, line);
        }
        arena_temp_end(rt);
    }
    if (!out.failed && dl.has_trailing_eol) note_tbl_buf_push(&out, eol_b, eol_len);
    if (updated_cells > 0) {
        if (out.failed || !note_tbl_replace_span(doc, 0, doc->total_bytes, out.data, out.len, now_sec)) {
            updated_cells = 0;
        }
    }
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    note_tbl_free_doc_lines(&dl);
    return updated_cells;
}
