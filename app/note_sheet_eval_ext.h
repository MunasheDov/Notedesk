#pragma once

/*
 * app/note_sheet_eval_ext.h — String Formula Evaluator (& Concatenation, CONCAT, LEN,
 * LEFT, RIGHT, TRIM, UPPER, LOWER, String IF / IFERROR) (Pure C11).
 *
 * Included by app/note_sheet_eval.h (compiled via app/note_views.c).
 * Zero libc/POSIX/libm, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NSH_FN_CONCAT          = 27,
    NSH_FN_LEN             = 28,
    NSH_FN_LEFT            = 29,
    NSH_FN_RIGHT           = 30,
    NSH_FN_TRIM            = 31,
    NSH_FN_UPPER           = 32,
    NSH_FN_LOWER           = 33,
    NSH_STR_BUF_CAP        = 2048,
    NSH_STR_UTF8_CONT_MASK = 0xC0u,
    NSH_STR_UTF8_CONT_VAL  = 0x80u,
};

static const NoteSheetFnSpec kNoteSheetStrFnSpecs[] = {
    { NSH_FN_CONCAT, "CONCAT", "CONCATENATE", "Text", "CONCAT(a, b, ...)",  "=CONCAT(\"Hi \", A1)", "Join text values, cells, or ranges" },
    { NSH_FN_LEN,    "LEN",    "",            "Text", "LEN(s)",             "=LEN(A1)",             "Character length of text" },
    { NSH_FN_LEFT,   "LEFT",   "",            "Text", "LEFT(s, [n])",       "=LEFT(A1, 3)",         "First N characters of text (default 1)" },
    { NSH_FN_RIGHT,  "RIGHT",  "",            "Text", "RIGHT(s, [n])",      "=RIGHT(A1, 2)",        "Last N characters of text (default 1)" },
    { NSH_FN_TRIM,   "TRIM",   "",            "Text", "TRIM(s)",            "=TRIM(A1)",            "Remove extra leading, trailing & inner spaces" },
    { NSH_FN_UPPER,  "UPPER",  "",            "Text", "UPPER(s)",           "=UPPER(A1)",           "Convert text to uppercase" },
    { NSH_FN_LOWER,  "LOWER",  "",            "Text", "LOWER(s)",           "=LOWER(A1)",           "Convert text to lowercase" },
};

static const NoteSheetFnSpec *nsh_ext_fn_find(Str name) {
    if (name.len <= 0) return 0;
    for (isize i = 0; i < (isize)countof(kNoteSheetStrFnSpecs); ++i) {
        const NoteSheetFnSpec *sp = &kNoteSheetStrFnSpecs[i];
        if (str_eq_nocase(name, str_from_cstr(sp->name))) return sp;
        if (sp->alias[0] && str_eq_nocase(name, str_from_cstr(sp->alias))) return sp;
    }
    return 0;
}

typedef struct {
    const NoteDoc *doc;
    Arena         *arena;
    Str            expr;
    isize          pos;
    u8            *lbuf;
    NoteTblCell   *cells;
    u8            *tbuf;
    u8             delim;
    i64            cur_row;
    i32            cur_col;
    b32            has_header;
    i32            depth;
    i32            cell_depth;
    b32            div0;
    b32            name_err;
    b32            err;
} NshStrCtx;

static isize nsh_str_cp_count(Str s) {
    isize cnt = 0;
    for (isize i = 0; i < s.len; ++i) {
        if ((s.data[i] & (u8)NSH_STR_UTF8_CONT_MASK) != (u8)NSH_STR_UTF8_CONT_VAL) cnt++;
    }
    return cnt;
}

static Str nsh_str_left_cp(Str s, i64 n) {
    if (n <= 0 || s.len <= 0) return STR_EMPTY;
    i64 cp = 0;
    isize i = 0;
    while (i < s.len) {
        if ((s.data[i] & (u8)NSH_STR_UTF8_CONT_MASK) != (u8)NSH_STR_UTF8_CONT_VAL) {
            if (cp >= n) break;
            cp++;
        }
        i++;
    }
    return str_slice(s, 0, i);
}

static Str nsh_str_right_cp(Str s, i64 n) {
    if (n <= 0 || s.len <= 0) return STR_EMPTY;
    isize total = nsh_str_cp_count(s);
    if (n >= (i64)total) return s;
    i64 skip = (i64)total - n;
    i64 cp = 0;
    isize i = 0;
    while (i < s.len) {
        if ((s.data[i] & (u8)NSH_STR_UTF8_CONT_MASK) != (u8)NSH_STR_UTF8_CONT_VAL) {
            if (cp >= skip) break;
            cp++;
        }
        i++;
    }
    return str_slice(s, i, s.len);
}

static Str nsh_str_case(Arena *a, Str s, b32 to_upper) {
    if (!a || s.len <= 0) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, s.len + 1);
    for (isize i = 0; i < s.len; ++i) {
        dst[i] = to_upper ? ascii_upper(s.data[i]) : ascii_lower(s.data[i]);
    }
    dst[s.len] = 0;
    return str_make(dst, s.len);
}

static Str nsh_str_trim_spaces(Arena *a, Str s) {
    if (!a || s.len <= 0) return STR_EMPTY;
    Str t = str_trim(s);
    if (t.len <= 0) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, t.len + 1);
    isize o = 0;
    b32 in_sp = 0;
    for (isize i = 0; i < t.len; ++i) {
        u8 ch = t.data[i];
        if (ch == ' ' || ch == '\t') {
            if (!in_sp) {
                dst[o++] = ' ';
                in_sp = 1;
            }
        } else {
            dst[o++] = ch;
            in_sp = 0;
        }
    }
    dst[o] = 0;
    return str_make(dst, o);
}

static b32 nsh_str_consume_sep(NshStrCtx *sc) {
    nsh_skip_ws(sc->expr, &sc->pos);
    if (sc->pos < sc->expr.len && (sc->expr.data[sc->pos] == ',' || sc->expr.data[sc->pos] == ';')) {
        sc->pos++;
        return 1;
    }
    return 0;
}

static b32 nsh_str_expect_rparen(NshStrCtx *sc) {
    nsh_skip_ws(sc->expr, &sc->pos);
    if (sc->pos >= sc->expr.len || sc->expr.data[sc->pos] != ')') {
        sc->err = 1;
        return 0;
    }
    sc->pos++;
    return 1;
}

static isize nsh_str_scan_arg_end(Str expr, isize pos, b32 stop_on_amp) {
    i32 depth = 0;
    b32 in_q = 0;
    while (pos < expr.len) {
        u8 ch = expr.data[pos];
        if (ch == '"') {
            in_q = !in_q;
            pos++;
            continue;
        }
        if (!in_q) {
            if (ch == '(') depth++;
            else if (ch == ')') {
                if (depth == 0) return pos;
                depth--;
            } else if (depth == 0 && (ch == ',' || ch == ';' || (stop_on_amp && ch == '&'))) {
                return pos;
            }
        }
        pos++;
    }
    return pos;
}

static Str nsh_str_eval_expr(NshStrCtx *sc);

static b32 nsh_eval_string_formula_ex(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                      i64 cur_row, i32 cur_col, b32 has_header, i32 cell_depth,
                                      Str *out_str, b32 *out_div0, b32 *out_name_err);

static Str nsh_str_read_cell(NshStrCtx *sc, i64 rr, i32 rc) {
    if (!sc->doc || rr < 0 || rr >= doc_total_lines(sc->doc) || rc < 0 || rc >= NOTE_TBL_MAX_COLS) {
        return STR_EMPTY;
    }
    i64 got = doc_read_line(sc->doc, rr, sc->lbuf, NOTE_LINE_READ_CAP, 0, 0);
    if (got <= 0) return STR_EMPTY;
    i32 nc = note_tbl_parse_row(str_make(sc->lbuf, (isize)got), sc->delim, sc->cells,
                                NOTE_TBL_MAX_COLS, sc->tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
    if (rc >= nc || sc->cells[rc].text_len <= 0) return STR_EMPTY;
    Str raw = str_make(sc->tbuf + sc->cells[rc].text_off, sc->cells[rc].text_len);
    Str trimmed = str_trim(raw);
    if (trimmed.len >= 2 && trimmed.data[0] == '=' && sc->cell_depth < NSH_EVAL_MAX_CDEPTH) {
        Str formula = str_clone(sc->arena, trimmed);
        f64 nv = 0.0;
        b32 d0 = 0, ne = 0;
        if (nsh_eval_formula_f64(sc->arena, sc->doc, sc->delim, formula, rr, rc,
                                 sc->has_header, sc->cell_depth + 1, &nv, &d0, &ne)) {
            char nbuf[NSH_EVAL_BUF_CAP];
            return str_clone(sc->arena, nsh_fmt_f64(nv, nbuf, (isize)sizeof(nbuf)));
        }
        if (d0) {
            sc->div0 = 1;
            return STR_EMPTY;
        }
        if (ne) {
            sc->name_err = 1;
            sc->err = 1;
            return STR_EMPTY;
        }
        Str ev_s = STR_EMPTY;
        if (nsh_eval_string_formula_ex(sc->arena, sc->doc, sc->delim, formula, rr, rc,
                                       sc->has_header, sc->cell_depth + 1, &ev_s, &d0, &ne)) {
            return ev_s;
        }
        if (d0) sc->div0 = 1;
        if (ne) sc->name_err = 1;
        return STR_EMPTY;
    }
    return str_clone(sc->arena, raw);
}

static b32 nsh_str_eval_num_arg(NshStrCtx *sc, f64 *out_v) {
    isize start = sc->pos;
    isize end = nsh_str_scan_arg_end(sc->expr, start, 0);
    Str sub = str_trim(str_slice(sc->expr, start, end));
    sc->pos = end;
    if (sub.len <= 0) {
        sc->err = 1;
        return 0;
    }
    Str fexpr = str_fmt(sc->arena, "=%.*s", (i32)sub.len, sub.cdata);
    b32 d0 = 0, ne = 0;
    if (!nsh_eval_formula_f64(sc->arena, sc->doc, sc->delim, fexpr, sc->cur_row, sc->cur_col,
                              sc->has_header, sc->cell_depth, out_v, &d0, &ne)) {
        if (d0) sc->div0 = 1;
        if (ne) sc->name_err = 1;
        sc->err = 1;
        return 0;
    }
    return 1;
}

static Str nsh_str_eval_fn(NshStrCtx *sc, NoteSheetFnKind fn, isize fn_start) {
    if (fn == NSH_FN_CONCAT) {
        char *buf = arena_push_raw(sc->arena, char, NSH_STR_BUF_CAP);
        StrBuf sb = sb_from_buf(buf, NSH_STR_BUF_CAP);
        nsh_skip_ws(sc->expr, &sc->pos);
        if (sc->pos < sc->expr.len && sc->expr.data[sc->pos] != ')') {
            while (!sc->err && !sc->div0) {
                nsh_skip_ws(sc->expr, &sc->pos);
                isize save = sc->pos;
                NshRangeRef rng = {0};
                b32 dummy_ne = 0, dummy_err = 0;
                b32 is_rng = nsh_parse_range_ref(sc->arena, sc->doc, sc->delim, sc->expr, &sc->pos,
                                                 sc->has_header, 0, 0, &rng, &dummy_ne, &dummy_err);
                if (is_rng && !dummy_err && !rng.empty) {
                    i64 ra = i64_max(0, i64_min(rng.r0, rng.r1));
                    i64 rb = i64_min(i64_max(rng.r0, rng.r1), doc_total_lines(sc->doc) - 1);
                    i32 ca = i32_clamp(0, i32_min(rng.c0, rng.c1), NOTE_TBL_MAX_COLS - 1);
                    i32 cb = i32_clamp(ca, i32_max(rng.c0, rng.c1), NOTE_TBL_MAX_COLS - 1);
                    i32 scanned = 0;
                    for (i64 r = ra; r <= rb && scanned < NSH_EVAL_MAX_CELLS; ++r) {
                        for (i32 c = ca; c <= cb && scanned < NSH_EVAL_MAX_CELLS; ++c) {
                            if (rng.skip_self && sc->cur_row >= 0 && r == sc->cur_row && c == sc->cur_col) continue;
                            scanned++;
                            Str cv = nsh_str_read_cell(sc, r, c);
                            if (cv.len > 0) sb_str(&sb, cv);
                        }
                    }
                } else {
                    sc->pos = save;
                    Str part = nsh_str_eval_expr(sc);
                    if (sc->err || sc->div0) break;
                    if (part.len > 0) sb_str(&sb, part);
                }
                if (!nsh_str_consume_sep(sc)) break;
            }
        }
        if (!nsh_str_expect_rparen(sc)) return STR_EMPTY;
        return str_make(sb.buf, sb.len);
    }
    if (fn == NSH_FN_UPPER || fn == NSH_FN_LOWER || fn == NSH_FN_TRIM || fn == NSH_FN_LEN) {
        Str arg = nsh_str_eval_expr(sc);
        if (sc->err || sc->div0 || !nsh_str_expect_rparen(sc)) return STR_EMPTY;
        if (fn == NSH_FN_UPPER) return nsh_str_case(sc->arena, arg, 1);
        if (fn == NSH_FN_LOWER) return nsh_str_case(sc->arena, arg, 0);
        if (fn == NSH_FN_TRIM) return nsh_str_trim_spaces(sc->arena, arg);
        return str_fmt(sc->arena, "%lld", (i64)nsh_str_cp_count(arg));
    }
    if (fn == NSH_FN_LEFT || fn == NSH_FN_RIGHT) {
        Str arg = nsh_str_eval_expr(sc);
        if (sc->err || sc->div0) return STR_EMPTY;
        i64 count = 1;
        if (nsh_str_consume_sep(sc)) {
            f64 nv = 0.0;
            if (!nsh_str_eval_num_arg(sc, &nv)) return STR_EMPTY;
            count = (nv > 0.0) ? (i64)nsh_f64_floor(nv + NSH_EVAL_ROUND) : 0;
        }
        if (!nsh_str_expect_rparen(sc)) return STR_EMPTY;
        return (fn == NSH_FN_LEFT) ? nsh_str_left_cp(arg, count) : nsh_str_right_cp(arg, count);
    }
    if (fn == NSH_FN_IF) {
        f64 cv = 0.0;
        if (!nsh_str_eval_num_arg(sc, &cv) || !nsh_str_consume_sep(sc)) {
            sc->err = 1;
            return STR_EMPTY;
        }
        b32 truthy = (f64_abs(cv) > NSH_EVAL_ZERO_EPS) ? 1 : 0;
        Str res = STR_EMPTY;
        if (truthy) {
            res = nsh_str_eval_expr(sc);
            if (sc->err || sc->div0) return STR_EMPTY;
            if (nsh_str_consume_sep(sc)) sc->pos = nsh_str_scan_arg_end(sc->expr, sc->pos, 0);
        } else {
            sc->pos = nsh_str_scan_arg_end(sc->expr, sc->pos, 0);
            if (nsh_str_consume_sep(sc)) {
                res = nsh_str_eval_expr(sc);
                if (sc->err || sc->div0) return STR_EMPTY;
            } else {
                res = STR("FALSE");
            }
        }
        return nsh_str_expect_rparen(sc) ? res : STR_EMPTY;
    }
    if (fn == NSH_FN_IFERROR) {
        Str primary = nsh_str_eval_expr(sc);
        b32 failed = (sc->err || sc->div0 || sc->name_err) ? 1 : 0;
        sc->err = 0;
        sc->div0 = 0;
        sc->name_err = 0;
        if (failed) sc->pos = nsh_str_scan_arg_end(sc->expr, sc->pos, 0);
        if (!nsh_str_consume_sep(sc)) {
            sc->err = 1;
            return STR_EMPTY;
        }
        Str res = primary;
        if (failed) {
            res = nsh_str_eval_expr(sc);
            if (sc->err || sc->div0) return STR_EMPTY;
        } else {
            sc->pos = nsh_str_scan_arg_end(sc->expr, sc->pos, 0);
        }
        return nsh_str_expect_rparen(sc) ? res : STR_EMPTY;
    }
    /* Numeric function embedded inside a string formula (e.g. "Total: " & SUM(A1:A3)) */
    i32 depth = 1;
    b32 in_q = 0;
    while (sc->pos < sc->expr.len && depth > 0) {
        u8 ch = sc->expr.data[sc->pos++];
        if (ch == '"') in_q = !in_q;
        else if (!in_q && ch == '(') depth++;
        else if (!in_q && ch == ')') depth--;
    }
    if (depth != 0) {
        sc->err = 1;
        return STR_EMPTY;
    }
    Str sub = str_slice(sc->expr, fn_start, sc->pos);
    Str fexpr = str_fmt(sc->arena, "=%.*s", (i32)sub.len, sub.cdata);
    f64 nv = 0.0;
    b32 d0 = 0, ne = 0;
    if (!nsh_eval_formula_f64(sc->arena, sc->doc, sc->delim, fexpr, sc->cur_row, sc->cur_col,
                              sc->has_header, sc->cell_depth, &nv, &d0, &ne)) {
        if (d0) sc->div0 = 1;
        if (ne) sc->name_err = 1;
        sc->err = 1;
        return STR_EMPTY;
    }
    char nbuf[NSH_EVAL_BUF_CAP];
    return str_clone(sc->arena, nsh_fmt_f64(nv, nbuf, (isize)sizeof(nbuf)));
}

static Str nsh_str_eval_atom(NshStrCtx *sc) {
    nsh_skip_ws(sc->expr, &sc->pos);
    if (sc->pos >= sc->expr.len) {
        sc->err = 1;
        return STR_EMPTY;
    }
    u8 ch = sc->expr.data[sc->pos];
    if (ch == '"') {
        sc->pos++;
        char *buf = arena_push_raw(sc->arena, char, NSH_STR_BUF_CAP);
        StrBuf sb = sb_from_buf(buf, NSH_STR_BUF_CAP);
        b32 closed = 0;
        while (sc->pos < sc->expr.len) {
            u8 c = sc->expr.data[sc->pos++];
            if (c == '"') {
                if (sc->pos < sc->expr.len && sc->expr.data[sc->pos] == '"') {
                    sb_char(&sb, '"');
                    sc->pos++;
                    continue;
                }
                closed = 1;
                break;
            }
            sb_char(&sb, (char)c);
        }
        if (!closed) {
            sc->err = 1;
            return STR_EMPTY;
        }
        return str_make(sb.buf, sb.len);
    }
    if (ch == '(') {
        isize start = sc->pos;
        isize end = nsh_str_scan_arg_end(sc->expr, start, 1);
        Str sub = str_trim(str_slice(sc->expr, start, end));
        f64 nv = 0.0;
        b32 d0 = 0, ne = 0;
        Str fexpr = str_fmt(sc->arena, "=%.*s", (i32)sub.len, sub.cdata);
        if (nsh_eval_formula_f64(sc->arena, sc->doc, sc->delim, fexpr, sc->cur_row, sc->cur_col,
                                 sc->has_header, sc->cell_depth, &nv, &d0, &ne)) {
            sc->pos = end;
            char nbuf[NSH_EVAL_BUF_CAP];
            return str_clone(sc->arena, nsh_fmt_f64(nv, nbuf, (isize)sizeof(nbuf)));
        }
        sc->pos = start + 1;
        Str inner = nsh_str_eval_expr(sc);
        if (sc->err || sc->div0 || !nsh_str_expect_rparen(sc)) return STR_EMPTY;
        return inner;
    }
    if (ch == '[' && !(sc->pos + 1 < sc->expr.len && sc->expr.data[sc->pos + 1] == '.')) {
        isize bp = sc->pos;
        Str hname = STR_EMPTY;
        if (!nsh_parse_bracket_hdr(sc->expr, &bp, &hname)) {
            sc->err = 1;
            return STR_EMPTY;
        }
        i32 hcol = nsh_find_header_col(sc->arena, sc->doc, sc->delim, hname);
        if (hcol < 0 || sc->cur_row < 0) {
            if (hcol < 0) sc->name_err = 1;
            sc->err = 1;
            return STR_EMPTY;
        }
        sc->pos = bp;
        return nsh_str_read_cell(sc, sc->cur_row, hcol);
    }
    isize p0 = sc->pos;
    isize p1 = p0;
    if (ascii_is_alpha(ch) || ch == '_') {
        while (p1 < sc->expr.len && (ascii_is_alnum(sc->expr.data[p1]) ||
                                     sc->expr.data[p1] == '.' || sc->expr.data[p1] == '_')) {
            p1++;
        }
        isize p2 = p1;
        nsh_skip_ws(sc->expr, &p2);
        if (p2 < sc->expr.len && sc->expr.data[p2] == '(') {
            const NoteSheetFnSpec *sp = note_sheet_fn_find(str_slice(sc->expr, p0, p1));
            if (!sp) {
                sc->name_err = 1;
                sc->err = 1;
                return STR_EMPTY;
            }
            sc->pos = p2 + 1;
            return nsh_str_eval_fn(sc, (NoteSheetFnKind)sp->id, p0);
        }
        Str kw = str_slice(sc->expr, p0, p1);
        if (str_eq_nocase(kw, STR("TRUE"))) {
            sc->pos = p1;
            return STR("TRUE");
        }
        if (str_eq_nocase(kw, STR("FALSE"))) {
            sc->pos = p1;
            return STR("FALSE");
        }
    }
    {
        i64 rr = 0;
        i32 rc = 0;
        isize ref_p = sc->pos;
        if (nsh_parse_a1_ref(sc->expr, &ref_p, &rr, &rc)) {
            isize after = ref_p;
            nsh_skip_ws(sc->expr, &after);
            if (after >= sc->expr.len || sc->expr.data[after] == '&' ||
                sc->expr.data[after] == ',' || sc->expr.data[after] == ';' ||
                sc->expr.data[after] == ')') {
                sc->pos = ref_p;
                return nsh_str_read_cell(sc, rr, rc);
            }
        }
    }
    if (p1 > p0) {
        Str ident = str_slice(sc->expr, p0, p1);
        i32 hcol = nsh_find_header_col(sc->arena, sc->doc, sc->delim, ident);
        if (hcol >= 0 && sc->cur_row >= 0) {
            isize after = p1;
            nsh_skip_ws(sc->expr, &after);
            if (after >= sc->expr.len || sc->expr.data[after] == '&' ||
                sc->expr.data[after] == ',' || sc->expr.data[after] == ';' ||
                sc->expr.data[after] == ')') {
                sc->pos = p1;
                return nsh_str_read_cell(sc, sc->cur_row, hcol);
            }
        }
    }
    /* Fallback: numeric subexpression terminated by '&', ',', ';', ')' or EOF */
    isize num_end = nsh_str_scan_arg_end(sc->expr, sc->pos, 1);
    Str nsub = str_trim(str_slice(sc->expr, sc->pos, num_end));
    if (nsub.len <= 0) {
        sc->err = 1;
        return STR_EMPTY;
    }
    Str fexpr = str_fmt(sc->arena, "=%.*s", (i32)nsub.len, nsub.cdata);
    f64 nv = 0.0;
    b32 d0 = 0, ne = 0;
    if (!nsh_eval_formula_f64(sc->arena, sc->doc, sc->delim, fexpr, sc->cur_row, sc->cur_col,
                              sc->has_header, sc->cell_depth, &nv, &d0, &ne)) {
        if (d0) sc->div0 = 1;
        if (ne) sc->name_err = 1;
        sc->err = 1;
        return STR_EMPTY;
    }
    sc->pos = num_end;
    char nbuf[NSH_EVAL_BUF_CAP];
    return str_clone(sc->arena, nsh_fmt_f64(nv, nbuf, (isize)sizeof(nbuf)));
}

static Str nsh_str_eval_expr(NshStrCtx *sc) {
    if (sc->depth >= NSH_EVAL_MAX_DEPTH) {
        sc->err = 1;
        return STR_EMPTY;
    }
    sc->depth++;
    Str first = nsh_str_eval_atom(sc);
    if (sc->err || sc->div0) {
        sc->depth--;
        return STR_EMPTY;
    }
    nsh_skip_ws(sc->expr, &sc->pos);
    if (sc->pos >= sc->expr.len || sc->expr.data[sc->pos] != '&') {
        sc->depth--;
        return first;
    }
    char *buf = arena_push_raw(sc->arena, char, NSH_STR_BUF_CAP);
    StrBuf sb = sb_from_buf(buf, NSH_STR_BUF_CAP);
    sb_str(&sb, first);
    while (!sc->err && !sc->div0) {
        nsh_skip_ws(sc->expr, &sc->pos);
        if (sc->pos >= sc->expr.len || sc->expr.data[sc->pos] != '&') break;
        sc->pos++;
        Str rhs = nsh_str_eval_atom(sc);
        if (sc->err || sc->div0) break;
        sb_str(&sb, rhs);
    }
    sc->depth--;
    return str_make(sb.buf, sb.len);
}

static f64 nsh_ext_eval_num_fn(NshEvalCtx *ctx, NoteSheetFnKind fn) {
    if (fn != NSH_FN_LEN) {
        ctx->err = 1;
        nsh_skip_to_rparen(ctx);
        return 0.0;
    }
    NshStrCtx sc;
    mem_zero(&sc, sizeof(sc));
    sc.doc = ctx->doc;
    sc.arena = ctx->arena;
    sc.expr = ctx->expr;
    sc.pos = ctx->pos;
    sc.lbuf = ctx->lbuf;
    sc.cells = ctx->cells;
    sc.tbuf = ctx->tbuf;
    sc.delim = ctx->delim;
    sc.cur_row = ctx->cur_row;
    sc.cur_col = ctx->cur_col;
    sc.has_header = ctx->has_header;
    sc.depth = ctx->depth;
    sc.cell_depth = ctx->cell_depth;
    Str s = nsh_str_eval_expr(&sc);
    if (!sc.err && !sc.div0) (void)nsh_str_expect_rparen(&sc);
    ctx->pos = sc.pos;
    if (sc.div0) ctx->div0 = 1;
    if (sc.name_err) ctx->name_err = 1;
    if (sc.err) {
        ctx->err = 1;
        nsh_skip_to_rparen(ctx);
        return 0.0;
    }
    return (f64)nsh_str_cp_count(s);
}

static b32 nsh_eval_string_formula_ex(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                      i64 cur_row, i32 cur_col, b32 has_header, i32 cell_depth,
                                      Str *out_str, b32 *out_div0, b32 *out_name_err) {
    if (out_str) *out_str = STR_EMPTY;
    if (out_div0) *out_div0 = 0;
    if (out_name_err) *out_name_err = 0;
    if (!arena || !doc || cell_depth > NSH_EVAL_MAX_CDEPTH) return 0;
    Str s = str_trim(raw_text);
    if (s.len < 2 || s.data[0] != '=') return 0;
    Str ex = str_trim(str_slice(s, 1, s.len));
    if (ex.len <= 0) return 0;
    NshStrCtx sc;
    mem_zero(&sc, sizeof(sc));
    sc.doc = doc;
    sc.arena = arena;
    sc.expr = ex;
    sc.delim = delim;
    sc.cur_row = cur_row;
    sc.cur_col = cur_col;
    sc.has_header = has_header;
    sc.cell_depth = cell_depth;
    sc.lbuf = arena_push_raw(arena, u8, NOTE_LINE_READ_CAP);
    sc.tbuf = arena_push_raw(arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    sc.cells = arena_push_raw(arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    Str res = nsh_str_eval_expr(&sc);
    nsh_skip_ws(sc.expr, &sc.pos);
    b32 ok = (!sc.err && !sc.div0 && !sc.name_err && sc.pos == sc.expr.len) ? 1 : 0;
    if (out_div0) *out_div0 = sc.div0;
    if (out_name_err) *out_name_err = sc.name_err;
    if (ok && out_str) *out_str = res;
    return ok;
}

static Str nsh_eval_string_formula(Arena *arena, const NoteDoc *doc, u8 delim, Str raw_text,
                                   i64 cur_row, i32 cur_col, b32 has_header,
                                   char *out_buf, isize out_cap,
                                   b32 *out_ok, b32 *out_div0, b32 *out_name_err) {
    if (out_ok) *out_ok = 0;
    Str res = STR_EMPTY;
    if (!nsh_eval_string_formula_ex(arena, doc, delim, raw_text, cur_row, cur_col,
                                    has_header, 0, &res, out_div0, out_name_err)) {
        return STR_EMPTY;
    }
    if (out_ok) *out_ok = 1;
    cstr_copy(out_buf, out_cap, res);
    return str_from_cstr(out_buf);
}
