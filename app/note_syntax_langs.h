#pragma once

/*
 * app/note_syntax_langs.h — Dedicated Tokenizers & Heuristic Detectors for TOML, CSV & TSV.
 * Included by app/note_syntax.c after app/note_syntax_ext.h.
 * Pure C11, zero libc, zero recursion, Power-of-Ten bounded loops, small stack footprint.
 */

enum {
    SYN_TOML_TRIPLE_LEN      = 3,  SYN_TOML_DATE_LEN        = 10, SYN_TOML_TIME_LEN        = 8,
    SYN_TOML_TZ_OFF_LEN      = 6,  SYN_TOML_DATE_Y_LEN      = 4,  SYN_TOML_DATE_D2_OFF     = 5,
    SYN_TOML_DATE_D3_OFF     = 8,  SYN_TOML_TIME_M_OFF      = 3,  SYN_TOML_TIME_S_OFF      = 6,
    SYN_TOML_STACK_MAX       = 31, SYN_TOML_MIN_NOSEC_TYPED = 2,  SYN_TABLE_PALETTE_N      = 6,
    SYN_TABLE_DETECT_LINES   = 64, SYN_TABLE_MIN_LINES      = 3,  SYN_TABLE_MIN_COLS       = 2,
    SYN_TABLE_MATCH_PCT      = 80, SYN_TABLE_PCT_BASE       = 100, SYN_TABLE_PROSE_WORDS   = 4,
};

/* ---- TOML Tokenizer ---- */

static b32 syn_toml_is_bare_key_char(u8 c) {
    return ascii_is_alnum(c) || c == '_' || c == '-';
}

static b32 syn_toml_is_digits(const u8 *d, i32 len, i32 pos, i32 count) {
    if (pos + count > len) return 0;
    for (i32 k = 0; k < count; ++k) {
        if (!ascii_is_digit(d[pos + k])) return 0;
    }
    return 1;
}

static i32 syn_toml_scan_time_part(const u8 *d, i32 len, i32 pos) {
    if (pos + SYN_TOML_TIME_LEN > len) return pos;
    if (!syn_toml_is_digits(d, len, pos, 2) || d[pos + 2] != ':' ||
        !syn_toml_is_digits(d, len, pos + SYN_TOML_TIME_M_OFF, 2) ||
        d[pos + SYN_TOML_DATE_D2_OFF] != ':' ||
        !syn_toml_is_digits(d, len, pos + SYN_TOML_TIME_S_OFF, 2)) {
        return pos;
    }
    i32 p = pos + SYN_TOML_TIME_LEN;
    if (p + 1 < len && d[p] == '.' && ascii_is_digit(d[p + 1])) {
        p++;
        for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < len && ascii_is_digit(d[p]); ++s) p++;
    }
    return p;
}

static i32 syn_toml_scan_datetime(const u8 *d, i32 len, i32 pos) {
    if (pos + SYN_TOML_DATE_LEN <= len &&
        syn_toml_is_digits(d, len, pos, SYN_TOML_DATE_Y_LEN) &&
        d[pos + SYN_TOML_DATE_Y_LEN] == '-' &&
        syn_toml_is_digits(d, len, pos + SYN_TOML_DATE_D2_OFF, 2) &&
        d[pos + SYN_TOML_DATE_D3_OFF - 1] == '-' &&
        syn_toml_is_digits(d, len, pos + SYN_TOML_DATE_D3_OFF, 2)) {
        i32 p = pos + SYN_TOML_DATE_LEN;
        if (p + 1 < len && (d[p] == 'T' || d[p] == 't' || d[p] == ' ')) {
            i32 tp = syn_toml_scan_time_part(d, len, p + 1);
            if (tp > p + 1) {
                p = tp;
                if (p < len && (d[p] == 'Z' || d[p] == 'z')) {
                    p++;
                } else if (p + SYN_TOML_TZ_OFF_LEN <= len && (d[p] == '+' || d[p] == '-') &&
                           syn_toml_is_digits(d, len, p + 1, 2) &&
                           d[p + SYN_TOML_TIME_M_OFF] == ':' &&
                           syn_toml_is_digits(d, len, p + SYN_TOML_DATE_Y_LEN, 2)) {
                    p += SYN_TOML_TZ_OFF_LEN;
                }
            }
        }
        return p;
    }
    return syn_toml_scan_time_part(d, len, pos);
}

static i32 syn_toml_scan_number(const u8 *d, i32 len, i32 start) {
    i32 dt = syn_toml_scan_datetime(d, len, start);
    if (dt > start) return dt;

    i32 p = start;
    if (d[p] == '+' || d[p] == '-') p++;
    if (p >= len) return start;

    if ((SYN_AT(d, len, p, "inf") || SYN_AT(d, len, p, "nan")) &&
        syn_is_word_boundary(d, len, p, p + SYN_TOML_TRIPLE_LEN)) {
        return p + SYN_TOML_TRIPLE_LEN;
    }
    if (!ascii_is_digit(d[p])) return start;

    b32 is_hex = 0;
    if (p == start && d[p] == '0' && p + 1 < len) {
        if (d[p + 1] == 'x') {
            is_hex = 1;
            p += 2;
        } else if (d[p + 1] == 'o' || d[p + 1] == 'b') {
            p += 2;
        }
    }
    for (i32 s = 0; s < len && p < len; ++s) {
        u8 c = d[p];
        if (ascii_is_digit(c) || c == '_' || c == '.') p++;
        else if (is_hex && ascii_is_xdigit(c)) p++;
        else if (!is_hex && (c == 'e' || c == 'E')) {
            p++;
            if (p < len && (d[p] == '+' || d[p] == '-')) p++;
        } else break;
    }
    return p;
}

static i32 syn_toml_scan_key_seg(const u8 *d, i32 len, i32 pos) {
    if (pos >= len) return pos;
    if (d[pos] == '"' || d[pos] == '\'') {
        if (pos + 2 < len && d[pos + 1] == d[pos] && d[pos + 2] == d[pos]) return pos;
        return syn_scan_quoted(d, len, pos, d[pos], 0, d[pos] == '"');
    }
    if (syn_toml_is_bare_key_char(d[pos])) {
        i32 p = pos;
        for (i32 s = 0; s < len && p < len && syn_toml_is_bare_key_char(d[p]); ++s) p++;
        return p;
    }
    return pos;
}

static b32 syn_toml_try_key_assign(const u8 *d, i32 len, i32 *io_i,
                                   SynSpan *out, i32 *io_n, i32 cap) {
    i32 p = *io_i, segs = 0;
    for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < len; ++s) {
        i32 e = syn_toml_scan_key_seg(d, len, p);
        if (e <= p) return 0;
        segs++;
        p = syn_skip_hws(d, len, e);
        if (p < len && d[p] == '.') {
            p = syn_skip_hws(d, len, p + 1);
            continue;
        }
        break;
    }
    if (segs == 0 || p >= len || d[p] != '=') return 0;
    i32 eq_pos = p;

    p = *io_i;
    for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < eq_pos; ++s) {
        i32 e = syn_toml_scan_key_seg(d, len, p);
        if (e <= p) break;
        syn_push_span(out, io_n, cap, p, e, SYN_KEYWORD, len);
        p = syn_skip_hws(d, len, e);
        if (p < eq_pos && d[p] == '.') {
            syn_push_span(out, io_n, cap, p, p + 1, SYN_PUNCT, len);
            p = syn_skip_hws(d, len, p + 1);
        }
    }
    syn_push_span(out, io_n, cap, eq_pos, eq_pos + 1, SYN_PUNCT, len);
    *io_i = eq_pos + 1;
    return 1;
}

static i32 syn_toml_scan_header(const u8 *d, i32 len, i32 start) {
    b32 is_arr = (start + 1 < len && d[start + 1] == '[');
    i32 p = start + (is_arr ? 2 : 1);
    for (i32 s = 0; s < len && p < len && d[p] != '\n'; ++s) {
        u8 c = d[p];
        if (c == '"' || c == '\'') p = syn_scan_quoted(d, len, p, c, 0, c == '"');
        else if (c == ']') {
            p++;
            if (is_arr && p < len && d[p] == ']') p++;
            return p;
        } else if (c == '#') return p;
        else p++;
    }
    return p;
}

static i32 syn_tokenize_toml(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0, i = 0, val_depth = 0;
    u32 table_mask = 0u;
    b32 at_line_start = 1, expect_key = 1;

    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        u8 c = d[i];
        if (c == '\n') {
            at_line_start = 1;
            if (val_depth == 0) expect_key = 1;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        if (c == '#') {
            i32 e = syn_scan_to_eol(d, len, i + 1);
            syn_push_span(out, &out_n, max_spans, i, e, SYN_COMMENT, len);
            i = e;
            at_line_start = 0;
            continue;
        }
        if (at_line_start && val_depth == 0 && c == '[') {
            i32 e = syn_toml_scan_header(d, len, i);
            syn_push_span(out, &out_n, max_spans, i, e, SYN_PREPROC, len);
            i = e;
            at_line_start = expect_key = 0;
            continue;
        }
        if (expect_key && syn_toml_try_key_assign(d, len, &i, out, &out_n, max_spans)) {
            at_line_start = expect_key = 0;
            continue;
        }

        if ((c == '"' || c == '\'') && i + 2 < len && d[i + 1] == c && d[i + 2] == c) {
            i32 e = syn_scan_triple_end(d, len, i + SYN_TOML_TRIPLE_LEN, c, c == '"', 1);
            syn_push_span(out, &out_n, max_spans, i, e, SYN_STRING, len);
            i = e;
        } else if (c == '"' || c == '\'') {
            i32 e = syn_scan_quoted(d, len, i, c, 0, c == '"');
            syn_push_span(out, &out_n, max_spans, i, e, SYN_STRING, len);
            i = e;
        } else if (c == '{' || c == '[') {
            syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
            if (val_depth < SYN_TOML_STACK_MAX) {
                if (c == '{') table_mask |= (1u << (u32)val_depth);
                else table_mask &= ~(1u << (u32)val_depth);
            }
            val_depth++;
            expect_key = (c == '{') ? 1 : 0;
            i++;
        } else if (c == '}' || c == ']') {
            syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
            if (val_depth > 0) val_depth--;
            expect_key = 0;
            i++;
        } else if (c == ',') {
            syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
            if (val_depth > 0 && val_depth <= SYN_TOML_STACK_MAX &&
                ((table_mask >> (u32)(val_depth - 1)) & 1u) != 0u) expect_key = 1;
            i++;
        } else if (c == '=' || c == '.') {
            syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
            i++;
        } else if (ascii_is_digit(c) || c == '+' || c == '-') {
            i32 ne = syn_toml_scan_number(d, len, i);
            if (ne > i) {
                syn_push_span(out, &out_n, max_spans, i, ne, SYN_NUMBER, len);
                i = ne;
            } else i++;
        } else if (syn_is_ident_start(c)) {
            i32 w0 = i;
            for (i32 s = 0; s < len && i < len && (ascii_is_alnum(d[i]) || d[i] == '_'); ++s) i++;
            i32 wlen = i - w0;
            if (syn_cmp_word(d + w0, wlen, "true", 0) == 0 || syn_cmp_word(d + w0, wlen, "false", 0) == 0) {
                syn_push_span(out, &out_n, max_spans, w0, i, SYN_TYPE, len);
            } else if (syn_cmp_word(d + w0, wlen, "inf", 0) == 0 || syn_cmp_word(d + w0, wlen, "nan", 0) == 0) {
                syn_push_span(out, &out_n, max_spans, w0, i, SYN_NUMBER, len);
            }
        } else {
            i++;
        }
        at_line_start = 0;
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}

/* ---- CSV & TSV Rainbow Column Tokenizer ---- */

static i32 syn_tokenize_delim_table(const u8 *d, i32 len, u8 delim, SynSpan *out, i32 max_spans) {
    static const SynTokKind kPalette[SYN_TABLE_PALETTE_N] = {
        SYN_KEYWORD, SYN_STRING, SYN_TYPE, SYN_FUNC, SYN_NUMBER, SYN_PREPROC,
    };
    i32 out_n = 0, pos = 0;
    for (i32 iter = 0; iter < len && pos < len && out_n < max_spans; ++iter) {
        i32 prev_pos = pos;
        i32 ls = 0, content_end = 0;
        syn_next_line(d, len, &pos, &ls, &content_end);
        i32 col = 0, p = ls;
        for (i32 c_iter = 0; c_iter <= content_end - ls && p < content_end && out_n < max_spans; ++c_iter) {
            i32 prev_p = p, f0 = p;
            if (delim == ',') {
                i32 q = syn_skip_hws(d, content_end, p);
                if (q < content_end && d[q] == '"') {
                    p = q + 1;
                    for (i32 s = 0; s < content_end - q && p < content_end; ++s) {
                        if (d[p] == '"') {
                            if (p + 1 < content_end && d[p + 1] == '"') {
                                p += 2;
                                continue;
                            }
                            p++;
                            break;
                        }
                        p++;
                    }
                }
            }
            for (i32 s = 0; s < content_end - f0 && p < content_end && d[p] != delim; ++s) p++;
            if (p > f0) syn_push_span(out, &out_n, max_spans, f0, p, kPalette[col % SYN_TABLE_PALETTE_N], len);
            if (p < content_end && d[p] == delim) {
                syn_push_span(out, &out_n, max_spans, p, p + 1, SYN_PUNCT, len);
                p++;
                col++;
            }
            if (p <= prev_p) p = prev_p + 1;
        }
        if (pos <= prev_pos) pos = prev_pos + 1;
    }
    return out_n;
}

/* ---- TOML Auto-Detection Helper ---- */

static i32 syn_toml_strip_comment(const u8 *d, i32 start, i32 end) {
    u8 q = 0;
    for (i32 p = start; p < end; ++p) {
        u8 c = d[p];
        if (q != 0) {
            if (q == '"' && c == '\\' && p + 1 < end) p++;
            else if (c == q) q = 0;
        } else {
            if (c == '"' || c == '\'') q = c;
            else if (c == '#') return p;
        }
    }
    return end;
}

static i32 syn_toml_classify_val(const u8 *d, i32 v0, i32 v1) {
    while (v1 > v0 && (d[v1 - 1] == ' ' || d[v1 - 1] == '\t' || d[v1 - 1] == '\r')) v1--;
    if (v0 >= v1) return IDX_NONE;
    u8 c = d[v0];
    if (c == '"' || c == '\'' || c == '[') return 1;
    if (c == '{') {
        for (i32 p = v0 + 1; p < v1; ++p) {
            if (d[p] == '=') return 1;
        }
        return IDX_NONE;
    }
    i32 vlen = v1 - v0;
    if (syn_cmp_word(d + v0, vlen, "true", 0) == 0 || syn_cmp_word(d + v0, vlen, "false", 0) == 0) return 1;
    if (syn_toml_scan_datetime(d, v1, v0) == v1) return 1;
    if (syn_toml_scan_number(d, v1, v0) == v1) {
        if (vlen >= 2 && d[v0] == '0' && (d[v0 + 1] == 'x' || d[v0 + 1] == 'o' || d[v0 + 1] == 'b')) return 1;
        return 0;
    }
    return IDX_NONE;
}

static b32 syn_toml_line_has_triple(const u8 *d, i32 start, i32 end, u8 q) {
    for (i32 p = start; p + 2 < end; ++p) {
        if (q == '"' && d[p] == '\\') {
            p++;
            continue;
        }
        if (d[p] == q && d[p + 1] == q && d[p + 2] == q) return 1;
    }
    return 0;
}

static void syn_toml_update_brackets(const u8 *d, i32 start, i32 end, i32 *io_depth) {
    u8 q = 0;
    for (i32 p = start; p < end; ++p) {
        if (q != 0) {
            if (q == '"' && d[p] == '\\' && p + 1 < end) p++;
            else if (d[p] == q) q = 0;
        } else if (d[p] == '"' || d[p] == '\'') q = d[p];
        else if (d[p] == '[') (*io_depth)++;
        else if (d[p] == ']' && *io_depth > 0) (*io_depth)--;
    }
}

static void syn_score_toml(const u8 *d, i32 len,
                           i32 scores[SYN_LANG_COUNT], u8 structural[SYN_LANG_COUNT]) {
    i32 sections = 0, array_tables = 0, kv_lines = 0, typed_vals = 0, dotted_keys = 0;
    i32 bare_str_vals = 0, semi_comments = 0, other_lines = 0, bracket_depth = 0, pos = 0;
    u8 ml_q = 0;

    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len; ++ln) {
        i32 ls = 0, le = 0;
        syn_next_line(d, len, &pos, &ls, &le);

        if (ml_q != 0) {
            if (syn_toml_line_has_triple(d, ls, le, ml_q)) ml_q = 0;
            continue;
        }
        i32 s = syn_skip_hws(d, le, ls);
        while (le > s && (d[le - 1] == ' ' || d[le - 1] == '\t')) le--;
        if (s >= le || d[s] == '#') continue;
        if (d[s] == ';') {
            semi_comments++;
            continue;
        }

        i32 ce = syn_toml_strip_comment(d, s, le);
        if (bracket_depth > 0) {
            syn_toml_update_brackets(d, s, ce, &bracket_depth);
            continue;
        }
        while (ce > s && (d[ce - 1] == ' ' || d[ce - 1] == '\t')) ce--;
        if (s >= ce) continue;

        if (d[s] == '[' && ce - s >= SYN_TOML_TRIPLE_LEN && d[ce - 1] == ']') {
            if (d[s + 1] == '[' && ce - s >= SYN_TOML_DATE_D2_OFF && d[ce - 2] == ']') array_tables++;
            else sections++;
            continue;
        }

        i32 p = s, segs = 0;
        b32 has_dot = 0;
        for (i32 k = 0; k < SYN_MAX_IDENT_LEN && p < ce; ++k) {
            i32 e = syn_toml_scan_key_seg(d, ce, p);
            if (e <= p) break;
            segs++;
            p = syn_skip_hws(d, ce, e);
            if (p < ce && d[p] == '.') {
                has_dot = 1;
                p = syn_skip_hws(d, ce, p + 1);
                continue;
            }
            break;
        }
        if (segs > 0 && p < ce && d[p] == '=' && (p + 1 >= ce || d[p + 1] != '=') && d[ce - 1] != ';') {
            i32 v0 = syn_skip_hws(d, ce, p + 1);
            i32 cls = syn_toml_classify_val(d, v0, ce);
            if (cls < 0) bare_str_vals++;
            else {
                kv_lines++;
                if (cls > 0) typed_vals++;
                if (has_dot) dotted_keys++;
                if (v0 + 2 < ce && (d[v0] == '"' || d[v0] == '\'') &&
                    d[v0 + 1] == d[v0] && d[v0 + 2] == d[v0]) {
                    if (!syn_toml_line_has_triple(d, v0 + SYN_TOML_TRIPLE_LEN, ce, d[v0])) ml_q = d[v0];
                } else if (v0 < ce && d[v0] == '[') {
                    syn_toml_update_brackets(d, v0, ce, &bracket_depth);
                }
            }
        } else {
            other_lines++;
        }
    }

    if (semi_comments > 0 || bare_str_vals > 0) return;
    if (array_tables >= 1 && kv_lines >= 1 && other_lines == 0) {
        syn_add_struct(scores, structural, SYN_LANG_TOML, SYN_W_DECISIVE + SYN_W_HIGH);
    } else if (sections >= 1 && kv_lines >= 1 && typed_vals >= 1 && other_lines == 0) {
        syn_add_struct(scores, structural, SYN_LANG_TOML, SYN_W_DECISIVE);
    } else if (kv_lines >= SYN_DET_INI_MIN_KV_NOSEC && other_lines == 0 &&
               (typed_vals >= SYN_TOML_MIN_NOSEC_TYPED || (typed_vals >= 1 && dotted_keys >= 1))) {
        syn_add_struct(scores, structural, SYN_LANG_TOML, SYN_W_DECISIVE);
    }
}

/* ---- CSV & TSV Auto-Detection Helper ---- */

static b32 syn_table_line_is_code_or_md(const u8 *d, i32 ls, i32 le) {
    i32 s = syn_skip_hws(d, le, ls);
    if (s >= le) return 0;
    static const char *const kPref[] = {
        "# ", "##", "* ", "- ", "> ", "```", "~~~", "//", "/*", "#include", "#define",
    };
    for (isize k = 0; k < (isize)countof(kPref); ++k) {
        if (syn_starts_lit(d, le, s, kPref[k], (i32)cstr_len(kPref[k]), 0)) return 1;
    }
    i32 tr = le;
    while (tr > s && (d[tr - 1] == ' ' || d[tr - 1] == '\t')) tr--;
    return (tr > s && d[tr - 1] == ';') ? 1 : 0;
}

static b32 syn_check_delim_table(const u8 *d, i32 len, u8 delim) {
    i32 col_counts[SYN_TABLE_DETECT_LINES];
    i32 line_n = 0, total_commas = 0, space_after_comma = 0, sentence_end_lines = 0, long_cell_lines = 0, pos = 0;

    for (i32 ln = 0; ln < SYN_DETECT_MAX_LINES && pos < len && line_n < SYN_TABLE_DETECT_LINES; ++ln) {
        i32 ls = 0, le = 0;
        syn_next_line(d, len, &pos, &ls, &le);

        i32 s = syn_skip_hws(d, le, ls);
        if (s >= le) continue;
        if (line_n == 0 && (d[s] == '{' || d[s] == '[')) return 0;
        if (syn_table_line_is_code_or_md(d, ls, le)) return 0;

        if (delim == '\t') {
            if (d[ls] == '\t') return 0;
            i32 tabs = 0;
            for (i32 p = ls; p < le; ++p) {
                if (d[p] == '\t') tabs++;
                else if (d[p] == '{' || d[p] == '}') return 0;
            }
            col_counts[line_n++] = tabs + 1;
        } else {
            b32 in_q = 0, in_word = 0, line_long_cell = 0, cell_quoted = 0;
            i32 paren_depth = 0, commas = 0, cell_words = 0;
            for (i32 p = ls; p < le; ++p) {
                u8 c = d[p];
                if (in_q) {
                    if (c == '"') {
                        if (p + 1 < le && d[p + 1] == '"') p++;
                        else in_q = 0;
                    }
                } else if (c == '"') {
                    in_q = cell_quoted = 1;
                } else if (c == '{' || c == '}') {
                    return 0;
                } else if (c == '(') {
                    paren_depth++;
                } else if (c == ')' && paren_depth > 0) {
                    paren_depth--;
                } else if (c == ',') {
                    if (paren_depth > 0) return 0;
                    if (!cell_quoted && cell_words >= SYN_TABLE_PROSE_WORDS) line_long_cell = 1;
                    commas++;
                    total_commas++;
                    if (p + 1 < le && (d[p + 1] == ' ' || d[p + 1] == '\t')) space_after_comma++;
                    cell_words = 0;
                    in_word = cell_quoted = 0;
                } else if (ascii_is_alnum(c)) {
                    if (!in_word) {
                        cell_words++;
                        in_word = 1;
                    }
                } else if (c == ' ' || c == '\t') {
                    in_word = 0;
                }
            }
            if (!in_q && !cell_quoted && cell_words >= SYN_TABLE_PROSE_WORDS) line_long_cell = 1;
            if (line_long_cell) long_cell_lines++;
            i32 tr = le;
            while (tr > ls && (d[tr - 1] == ' ' || d[tr - 1] == '\t')) tr--;
            if (!in_q && tr > ls && (d[tr - 1] == '.' || d[tr - 1] == '!' || d[tr - 1] == '?')) {
                sentence_end_lines++;
            }
            col_counts[line_n++] = in_q ? 0 : (commas + 1);
        }
    }

    if (line_n < SYN_TABLE_MIN_LINES) return 0;
    i32 mode_cols = 0, mode_freq = 0;
    for (i32 a = 0; a < line_n; ++a) {
        i32 c = col_counts[a];
        if (c < SYN_TABLE_MIN_COLS) continue;
        i32 freq = 0;
        for (i32 b = 0; b < line_n; ++b) {
            if (col_counts[b] == c) freq++;
        }
        if (freq > mode_freq || (freq == mode_freq && c > mode_cols)) {
            mode_freq = freq;
            mode_cols = c;
        }
    }
    if (mode_cols < SYN_TABLE_MIN_COLS || mode_freq * SYN_TABLE_PCT_BASE < line_n * SYN_TABLE_MATCH_PCT) return 0;
    if (delim == ',') {
        if (total_commas > 0 && space_after_comma == total_commas &&
            (sentence_end_lines * 2 >= line_n || long_cell_lines >= line_n)) return 0;
        if (mode_cols == SYN_TABLE_MIN_COLS && long_cell_lines >= line_n && sentence_end_lines >= 2) return 0;
    }
    return 1;
}

static SynLang syn_detect_table_lang(const u8 *d, i32 len) {
    if (syn_check_delim_table(d, len, '\t')) return SYN_LANG_TSV;
    if (syn_check_delim_table(d, len, ',')) return SYN_LANG_CSV;
    return SYN_LANG_PLAIN;
}
