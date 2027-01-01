#pragma once

/*
 * app/note_syn_html.h — HTML Tokenizer with Embedded CSS (<style>) & JS/JSON (<script>) Support.
 *
 * Included by app/note_syntax.c right before syn_tokenize_ex().
 * Supports both single-line and multi-line embedded blocks via NoteSynState modes:
 * SYN_ST_HTML_STYLE, SYN_ST_HTML_SCRIPT, SYN_ST_HTML_STYLE_CMT,
 * SYN_ST_HTML_SCRIPT_CMT, and SYN_ST_HTML_SCRIPT_BT.
 * Zero libc/POSIX headers, Power-of-Ten bounded loops, Win64 -Wstack-usage=4096 safe.
 */

enum {
    SYN_HTML_STYLE_LEN   = 5,
    SYN_HTML_SCRIPT_LEN  = 6,
    SYN_HTML_CLOSE_STYLE = 7,
    SYN_HTML_CLOSE_SCR   = 8,
    SYN_HTML_TYPE_LEN    = 4,
    SYN_HTML_JSON_DEPTH  = 2,
};

static b32 syn_html_match_ci(const u8 *d, i32 len, i32 pos, const char *lit, i32 lit_len) {
    if (pos < 0 || pos + lit_len > len) return 0;
    for (i32 k = 0; k < lit_len; ++k) {
        if (ascii_lower(d[pos + k]) != (u8)lit[k]) return 0;
    }
    return 1;
}

static b32 syn_html_is_close_tag_at(const u8 *d, i32 len, i32 pos, b32 is_script) {
    i32 need = is_script ? SYN_HTML_CLOSE_SCR : SYN_HTML_CLOSE_STYLE;
    if (pos + need > len || d[pos] != '<' || d[pos + 1] != '/') return 0;
    b32 ok = is_script ? syn_html_match_ci(d, len, pos + 2, "script", SYN_HTML_SCRIPT_LEN)
                       : syn_html_match_ci(d, len, pos + 2, "style", SYN_HTML_STYLE_LEN);
    if (!ok) return 0;
    return (pos + need == len || d[pos + need] == '>' || ascii_is_space(d[pos + need])) ? 1 : 0;
}

static i32 syn_html_find_close_tag(const u8 *d, i32 len, i32 start, b32 is_script,
                                   b32 is_json, SynStateMode init_mode) {
    b32 in_blk_cmt = (init_mode == SYN_ST_HTML_STYLE_CMT || init_mode == SYN_ST_HTML_SCRIPT_CMT) ? 1 : 0;
    b32 in_bt = (init_mode == SYN_ST_HTML_SCRIPT_BT) ? 1 : 0;
    b32 in_line_cmt = 0;
    u8 quote = 0u;
    i32 i = start;

    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (in_blk_cmt) {
            if (c == '*' && i + 1 < len && d[i + 1] == '/') {
                in_blk_cmt = 0;
                i += 2;
            } else {
                i++;
            }
        } else if (in_line_cmt) {
            if (c == '\n') in_line_cmt = 0;
            i++;
        } else if (in_bt) {
            if (c == '\\' && i + 1 < len) {
                i += 2;
            } else if (c == '`') {
                in_bt = 0;
                i++;
            } else {
                i++;
            }
        } else if (quote != 0u) {
            if (c == '\\' && i + 1 < len) {
                i += 2;
            } else if (c == quote || c == '\n') {
                quote = 0u;
                i++;
            } else {
                i++;
            }
        } else {
            if (c == '<' && syn_html_is_close_tag_at(d, len, i, is_script)) return i;
            if (!is_json && c == '/' && i + 1 < len && d[i + 1] == '*') {
                in_blk_cmt = 1;
                i += 2;
            } else if (is_script && !is_json && c == '/' && i + 1 < len && d[i + 1] == '/') {
                in_line_cmt = 1;
                i += 2;
            } else if (c == '"' || (!is_json && c == '\'')) {
                quote = c;
                i++;
            } else if (is_script && !is_json && c == '`') {
                in_bt = 1;
                i++;
            } else {
                i++;
            }
        }
    }
    return len;
}

static i32 syn_html_tokenize_embed(const u8 *d, i32 len, i32 start, b32 is_script,
                                   b32 is_json, SynStateMode init_mode,
                                   SynSpan *out, i32 *io_out_n, i32 max_spans) {
    i32 end = syn_html_find_close_tag(d, len, start, is_script, is_json, init_mode);
    if (end > start && *io_out_n < max_spans) {
        SynLang sub_lang = is_script ? (is_json ? SYN_LANG_JSON : SYN_LANG_JS) : SYN_LANG_CSS;
        NoteSynState sub_st = { SYN_ST_NONE, 0u };
        if (init_mode == SYN_ST_HTML_STYLE_CMT || init_mode == SYN_ST_HTML_SCRIPT_CMT) {
            sub_st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u };
        } else if (init_mode == SYN_ST_HTML_SCRIPT_BT) {
            sub_st = (NoteSynState){ SYN_ST_BACKTICK, 1u };
        }
        i32 sub_n = syn_tokenize_ex(str_make(d + start, end - start), sub_lang, sub_st,
                                    out + *io_out_n, max_spans - *io_out_n);
        syn_shift_spans(out + *io_out_n, sub_n, start);
        *io_out_n += sub_n;
    }
    return end;
}

static i32 syn_tokenize_html_ex(const u8 *d, i32 len, NoteSynState init_state,
                                SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;

    if (init_state.mode == SYN_ST_BLOCK_CMT) {
        i = syn_scan_delim3(d, len, 0, '-', '-', '>');
        syn_push_span(out, &out_n, max_spans, 0, i, SYN_COMMENT, len);
    } else if (init_state.mode == SYN_ST_HTML_STYLE || init_state.mode == SYN_ST_HTML_STYLE_CMT) {
        i = syn_html_tokenize_embed(d, len, 0, 0, 0, init_state.mode, out, &out_n, max_spans);
    } else if (init_state.mode == SYN_ST_HTML_SCRIPT ||
               init_state.mode == SYN_ST_HTML_SCRIPT_CMT ||
               init_state.mode == SYN_ST_HTML_SCRIPT_BT) {
        b32 is_json = (init_state.mode == SYN_ST_HTML_SCRIPT &&
                       init_state.depth == SYN_HTML_JSON_DEPTH) ? 1 : 0;
        i = syn_html_tokenize_embed(d, len, 0, 1, is_json, init_state.mode, out, &out_n, max_spans);
    }

    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        if (d[i] == '<') {
            if (i + SYN_MIN_HTML_CMT_LEN <= len &&
                d[i + 1] == '!' && d[i + 2] == '-' && d[i + SYN_MIN_TRIPLE_LEN] == '-') {
                i32 c0 = i;
                i = syn_scan_delim3(d, len, i + SYN_MIN_HTML_CMT_LEN, '-', '-', '>');
                syn_push_span(out, &out_n, max_spans, c0, i, SYN_COMMENT, len);
            } else {
                i32 t0 = i;
                i++;
                b32 is_open = 1;
                if (i < len && (d[i] == '/' || d[i] == '!')) {
                    is_open = 0;
                    i++;
                }
                i32 n0 = i;
                for (i32 s = 0; s < len && i < len &&
                     (ascii_is_alnum(d[i]) || d[i] == '-' || d[i] == ':'); ++s) {
                    i++;
                }
                i32 nlen = i - n0;
                b32 is_style = (is_open && nlen == SYN_HTML_STYLE_LEN &&
                                syn_html_match_ci(d, len, n0, "style", SYN_HTML_STYLE_LEN)) ? 1 : 0;
                b32 is_script = (is_open && nlen == SYN_HTML_SCRIPT_LEN &&
                                 syn_html_match_ci(d, len, n0, "script", SYN_HTML_SCRIPT_LEN)) ? 1 : 0;
                syn_push_span(out, &out_n, max_spans, t0, i,
                              (n0 > t0 + 1 && d[t0 + 1] == '!') ? SYN_PREPROC : SYN_KEYWORD, len);

                b32 expect_type_val = 0;
                b32 script_json = 0;
                b32 self_close = 0;
                for (i32 s = 0; s < len && i < len && d[i] != '>'; ++s) {
                    if (d[i] == '/' && i + 1 < len && d[i + 1] == '>') {
                        self_close = 1;
                        break;
                    }
                    if (d[i] == '"' || d[i] == '\'') {
                        i32 s0 = i;
                        i = syn_scan_quoted(d, len, i, d[i], 0, 1);
                        if (out_n < max_spans) {
                            syn_push_span(out, &out_n, max_spans, s0, i, SYN_STRING, len);
                        }
                        if (expect_type_val && is_script && i > s0 + 2) {
                            Str v = str_make(d + s0 + 1, i - s0 - 2);
                            if (str_contains_nocase(v, STR("json"))) script_json = 1;
                        }
                        expect_type_val = 0;
                    } else if (syn_is_ident_start(d[i])) {
                        i32 a0 = i;
                        for (i32 k = 0; k < len && i < len &&
                             (ascii_is_alnum(d[i]) || d[i] == '-' || d[i] == '_' || d[i] == ':'); ++k) {
                            i++;
                        }
                        if (out_n < max_spans) {
                            syn_push_span(out, &out_n, max_spans, a0, i, SYN_TYPE, len);
                        }
                        expect_type_val = (is_script && i - a0 == SYN_HTML_TYPE_LEN &&
                                           syn_html_match_ci(d, len, a0, "type", SYN_HTML_TYPE_LEN)) ? 1 : 0;
                    } else {
                        if (d[i] != '=' && !ascii_is_space(d[i])) expect_type_val = 0;
                        i++;
                    }
                }

                b32 closed_tag = 0;
                if (self_close && i + 1 < len && d[i] == '/' && d[i + 1] == '>') {
                    syn_push_span(out, &out_n, max_spans, i, i + 2, SYN_KEYWORD, len);
                    i += 2;
                    closed_tag = 1;
                } else if (i < len && d[i] == '>') {
                    syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_KEYWORD, len);
                    i++;
                    closed_tag = 1;
                }

                if (closed_tag && !self_close && (is_style || is_script) && i < len) {
                    SynStateMode emb_mode = is_script ? SYN_ST_HTML_SCRIPT : SYN_ST_HTML_STYLE;
                    i = syn_html_tokenize_embed(d, len, i, is_script, script_json, emb_mode,
                                                out, &out_n, max_spans);
                }
            }
        } else {
            i++;
        }
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}
