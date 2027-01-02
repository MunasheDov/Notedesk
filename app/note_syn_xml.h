#pragma once

/*
 * app/note_syn_xml.h — Shared Multi-Line XML / SVG / HTML State Scanner & Tokenizer (Pure C11).
 *
 * Two inclusion modes:
 *  - NOTE_SYN_XML_TOKENIZER (from app/note_syntax.c): unified XML/SVG/HTML markup tokenizer
 *    with multi-line tags, attributes, CDATA, PI, comments, entities, and embedded <style>/<script>.
 *  - NOTE_SYN_XML_STATE (from app/note_syn_state.h): SSE2 chunk-safe multi-line state scanner
 *    without lookahead rewinding across chunk boundaries.
 * Zero libc/POSIX headers, Power-of-Ten bounded loops, Win64 -Wstack-usage=4096 safe.
 */

enum {
    SYN_XML_SUB_NONE        = 0,
    SYN_XML_SUB_STYLE       = 1,
    SYN_XML_SUB_SCRIPT      = 2,
    SYN_XML_SUB_SCRIPT_JSON = 3,
    SYN_XML_SUB_DECL        = 4,
    SYN_XML_CDATA_OPEN_LEN  = 9,
    SYN_XML_CDATA_END_LEN   = 3,
    SYN_XML_CMT_OPEN_LEN    = 4,
    SYN_XML_ENT_MAX         = 16,
    SYN_XML_JSON_S0         = 1,
    SYN_XML_JSON_S1         = 2,
    SYN_XML_JSON_S2         = 3,
    SYN_XML_JSON_S3         = 4,
};

static inline b32 syn_xml_is_name_ch(u8 c) {
    return ascii_is_alnum(c) || c == '-' || c == '_' || c == ':' || c == '.';
}

static inline b32 syn_xml_match_ci_n(const u8 *d, i32 len, i32 pos, const char *lit, i32 lit_len) {
    if (pos < 0 || pos + lit_len > len) return 0;
    for (i32 k = 0; k < lit_len; ++k) {
        if (ascii_lower(d[pos + k]) != (u8)lit[k]) return 0;
    }
    return 1;
}

static inline u8 syn_xml_classify_open_tag(const u8 *d, i32 len, i32 n0, i32 nlen) {
    if (nlen == SYN_ST_HTML_STYLE_LEN && syn_xml_match_ci_n(d, len, n0, "style", SYN_ST_HTML_STYLE_LEN)) {
        return (u8)SYN_XML_SUB_STYLE;
    }
    if (nlen == SYN_ST_HTML_SCRIPT_LEN && syn_xml_match_ci_n(d, len, n0, "script", SYN_ST_HTML_SCRIPT_LEN)) {
        return (u8)SYN_XML_SUB_SCRIPT;
    }
    return (u8)SYN_XML_SUB_NONE;
}

static inline void syn_xml_json_feed(u8 ch, u8 *io_sub, u8 *io_delim) {
    if (*io_sub != SYN_XML_SUB_SCRIPT || *io_delim == 0u) return;
    u8 lo = ascii_lower(ch);
    u8 st = *io_delim;
    if (st == SYN_XML_JSON_S0 && lo == 'j') *io_delim = (u8)SYN_XML_JSON_S1;
    else if (st == SYN_XML_JSON_S1 && lo == 's') *io_delim = (u8)SYN_XML_JSON_S2;
    else if (st == SYN_XML_JSON_S2 && lo == 'o') *io_delim = (u8)SYN_XML_JSON_S3;
    else if (st == SYN_XML_JSON_S3 && lo == 'n') {
        *io_sub = (u8)SYN_XML_SUB_SCRIPT_JSON;
        *io_delim = 0u;
    } else {
        *io_delim = (lo == 'j') ? (u8)SYN_XML_JSON_S1 : (u8)SYN_XML_JSON_S0;
    }
}

#ifdef NOTE_SYN_XML_TOKENIZER

static i32 syn_xml_scan_attr_val(const u8 *d, i32 len, i32 start, u8 q) {
    i32 i = start;
    for (i32 s = 0; s < len && i < len; ++s) {
        if (d[i] == q) return i + 1;
        i++;
    }
    return len;
}

static b32 syn_xml_try_entity(const u8 *d, i32 len, i32 *io_i, SynSpan *out, i32 *io_n, i32 max_spans) {
    i32 i = *io_i;
    if (d[i] != '&') return 0;
    i32 p = i + 1;
    if (p < len && d[p] == '#') p++;
    for (i32 s = 0; s < SYN_XML_ENT_MAX && p < len && ascii_is_alnum(d[p]); ++s) p++;
    if (p > i + 1 && p < len && d[p] == ';') {
        syn_push_span(out, io_n, max_spans, i, p + 1, SYN_PREPROC, len);
        *io_i = p + 1;
        return 1;
    }
    return 0;
}

static i32 syn_xml_scan_tag_body(const u8 *d, i32 len, i32 start, b32 is_pi, b32 is_xml,
                                 u8 *io_sub, b32 *io_expect_type, b32 *out_closed,
                                 b32 *out_self_close, SynSpan *out, i32 *io_n, i32 max_spans) {
    i32 i = start;
    b32 self_close = 0;
    b32 closed = 0;
    u8 sub = *io_sub;
    b32 expect_type = *io_expect_type;
    SynTokKind close_k = (is_pi || sub == SYN_XML_SUB_DECL) ? SYN_PREPROC : SYN_KEYWORD;

    for (i32 s = 0; s < len && i < len && d[i] != '>' && *io_n < max_spans; ++s) {
        if (is_pi && d[i] == '?' && i + 1 < len && d[i + 1] == '>') break;
        if (!is_pi && d[i] == '/' && i + 1 < len && d[i + 1] == '>') {
            self_close = 1;
            break;
        }
        if (d[i] == '"' || d[i] == '\'') {
            i32 s0 = i;
            i = syn_xml_scan_attr_val(d, len, i + 1, d[i]);
            syn_push_span(out, io_n, max_spans, s0, i, SYN_STRING, len);
            if (expect_type && sub == SYN_XML_SUB_SCRIPT && i > s0 + 1) {
                i32 v_end = (i > s0 + 1 && d[i - 1] == d[s0]) ? (i - 1) : i;
                if (v_end > s0 + 1 &&
                    str_contains_nocase(str_make(d + s0 + 1, v_end - (s0 + 1)), STR("json"))) {
                    sub = (u8)SYN_XML_SUB_SCRIPT_JSON;
                }
            }
            expect_type = 0;
        } else if (syn_is_ident_start(d[i])) {
            i32 a0 = i;
            for (i32 k = 0; k < len && i < len && syn_xml_is_name_ch(d[i]); ++k) i++;
            syn_push_span(out, io_n, max_spans, a0, i, SYN_TYPE, len);
            expect_type = (sub == SYN_XML_SUB_SCRIPT && i - a0 == SYN_ST_HTML_TYPE_LEN &&
                           syn_xml_match_ci_n(d, len, a0, "type", SYN_ST_HTML_TYPE_LEN)) ? 1 : 0;
        } else if (is_xml && d[i] == '=') {
            syn_push_span(out, io_n, max_spans, i, i + 1, SYN_PUNCT, len);
            i++;
        } else {
            if (d[i] != '=' && !ascii_is_space(d[i])) expect_type = 0;
            i++;
        }
    }

    if (is_pi && i + 1 < len && d[i] == '?' && d[i + 1] == '>') {
        syn_push_span(out, io_n, max_spans, i, i + 2, close_k, len);
        i += 2;
        closed = 1;
    } else if (self_close && i + 1 < len && d[i] == '/' && d[i + 1] == '>') {
        syn_push_span(out, io_n, max_spans, i, i + 2, close_k, len);
        i += 2;
        closed = 1;
    } else if (i < len && d[i] == '>') {
        syn_push_span(out, io_n, max_spans, i, i + 1, close_k, len);
        i++;
        closed = 1;
    }

    *io_sub = sub;
    *io_expect_type = expect_type;
    if (out_closed) *out_closed = closed;
    if (out_self_close) *out_self_close = self_close;
    return i;
}

static i32 syn_xml_emit_embed_if_needed(const u8 *d, i32 len, i32 i, u8 sub,
                                        SynSpan *out, i32 *io_n, i32 max_spans) {
    if (i >= len || *io_n >= max_spans) return i;
    if (sub == SYN_XML_SUB_STYLE) {
        NoteSynState st = { SYN_ST_HTML_STYLE, 1u, 0u, 0u };
        return syn_html_tokenize_embed(d, len, i, 0, 0, st, out, io_n, max_spans);
    }
    if (sub == SYN_XML_SUB_SCRIPT || sub == SYN_XML_SUB_SCRIPT_JSON) {
        b32 is_json = (sub == SYN_XML_SUB_SCRIPT_JSON) ? 1 : 0;
        NoteSynState st = { SYN_ST_HTML_SCRIPT, is_json ? (u8)SYN_ST_HTML_JSON_DEPTH : 1u, 0u, 0u };
        return syn_html_tokenize_embed(d, len, i, 1, is_json, st, out, io_n, max_spans);
    }
    return i;
}

static i32 syn_xml_tokenize_markup(const u8 *d, i32 len, NoteSynState init_state,
                                   b32 is_xml, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;

    if (init_state.mode == SYN_ST_BLOCK_CMT) {
        i = syn_scan_delim3(d, len, 0, '-', '-', '>');
        syn_push_span(out, &out_n, max_spans, 0, i, SYN_COMMENT, len);
    } else if (init_state.mode == SYN_ST_XML_CDATA) {
        i32 ce = syn_scan_delim3(d, len, 0, ']', ']', '>');
        if (ce >= SYN_XML_CDATA_END_LEN &&
            d[ce - SYN_XML_CDATA_END_LEN] == ']' && d[ce - 2] == ']' && d[ce - 1] == '>') {
            syn_push_span(out, &out_n, max_spans, 0, ce - SYN_XML_CDATA_END_LEN, SYN_STRING, len);
            syn_push_span(out, &out_n, max_spans, ce - SYN_XML_CDATA_END_LEN, ce, SYN_PREPROC, len);
        } else {
            syn_push_span(out, &out_n, max_spans, 0, ce, SYN_STRING, len);
        }
        i = ce;
    } else if (init_state.mode == SYN_ST_XML_PI) {
        u8 sub = (u8)SYN_XML_SUB_NONE;
        b32 exp_t = 0;
        i = syn_xml_scan_tag_body(d, len, 0, 1, is_xml, &sub, &exp_t, 0, 0, out, &out_n, max_spans);
    } else if (init_state.mode == SYN_ST_XML_ATTR_DQ || init_state.mode == SYN_ST_XML_ATTR_SQ ||
               init_state.mode == SYN_ST_XML_TAG) {
        u8 sub = init_state.sub;
        b32 exp_t = (init_state.delim != 0u) ? 1 : 0;
        b32 closed_attr = 1;
        if (init_state.mode == SYN_ST_XML_ATTR_DQ || init_state.mode == SYN_ST_XML_ATTR_SQ) {
            u8 q = (init_state.mode == SYN_ST_XML_ATTR_DQ) ? '"' : '\'';
            i = syn_xml_scan_attr_val(d, len, 0, q);
            syn_push_span(out, &out_n, max_spans, 0, i, SYN_STRING, len);
            if (sub == SYN_XML_SUB_SCRIPT && exp_t && i > 0) {
                i32 v_end = (d[i - 1] == q) ? (i - 1) : i;
                if (v_end > 0 && str_contains_nocase(str_make(d, v_end), STR("json"))) {
                    sub = (u8)SYN_XML_SUB_SCRIPT_JSON;
                }
            }
            exp_t = 0;
            closed_attr = (i > 0 && d[i - 1] == q) ? 1 : 0;
        }
        if (closed_attr && i < len) {
            b32 closed_tag = 0;
            b32 self_close = 0;
            i = syn_xml_scan_tag_body(d, len, i, 0, is_xml, &sub, &exp_t,
                                      &closed_tag, &self_close, out, &out_n, max_spans);
            if (closed_tag && !self_close) {
                i = syn_xml_emit_embed_if_needed(d, len, i, sub, out, &out_n, max_spans);
            }
        }
    } else if (init_state.mode == SYN_ST_HTML_STYLE || init_state.mode == SYN_ST_HTML_STYLE_CMT) {
        i = syn_html_tokenize_embed(d, len, 0, 0, 0, init_state, out, &out_n, max_spans);
    } else if (init_state.mode == SYN_ST_HTML_SCRIPT ||
               init_state.mode == SYN_ST_HTML_SCRIPT_CMT ||
               init_state.mode == SYN_ST_HTML_SCRIPT_BT) {
        b32 is_json = (init_state.mode == SYN_ST_HTML_SCRIPT &&
                       init_state.depth == SYN_ST_HTML_JSON_DEPTH) ? 1 : 0;
        i = syn_html_tokenize_embed(d, len, 0, 1, is_json, init_state, out, &out_n, max_spans);
    }

    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        if (d[i] == '<') {
            if (i + SYN_XML_CDATA_OPEN_LEN <= len &&
                syn_xml_match_ci_n(d, len, i, "<![cdata[", SYN_XML_CDATA_OPEN_LEN)) {
                i32 open_end = i + SYN_XML_CDATA_OPEN_LEN;
                syn_push_span(out, &out_n, max_spans, i, open_end, SYN_PREPROC, len);
                i32 ce = syn_scan_delim3(d, len, open_end, ']', ']', '>');
                if (ce >= open_end + SYN_XML_CDATA_END_LEN &&
                    d[ce - SYN_XML_CDATA_END_LEN] == ']' && d[ce - 2] == ']' && d[ce - 1] == '>') {
                    syn_push_span(out, &out_n, max_spans, open_end, ce - SYN_XML_CDATA_END_LEN, SYN_STRING, len);
                    syn_push_span(out, &out_n, max_spans, ce - SYN_XML_CDATA_END_LEN, ce, SYN_PREPROC, len);
                } else {
                    syn_push_span(out, &out_n, max_spans, open_end, ce, SYN_STRING, len);
                }
                i = ce;
            } else if (i + SYN_XML_CMT_OPEN_LEN <= len &&
                       d[i + 1] == '!' && d[i + 2] == '-' && d[i + SYN_XML_CDATA_END_LEN] == '-') {
                i32 c0 = i;
                i = syn_scan_delim3(d, len, i + SYN_XML_CMT_OPEN_LEN, '-', '-', '>');
                syn_push_span(out, &out_n, max_spans, c0, i, SYN_COMMENT, len);
            } else if (i + 1 < len && (d[i + 1] == '/' || d[i + 1] == '?' || d[i + 1] == '!' ||
                                       syn_is_ident_start(d[i + 1]))) {
                i32 t0 = i++;
                b32 is_pi = (d[i] == '?') ? 1 : 0;
                b32 is_decl = (d[i] == '!') ? 1 : 0;
                b32 is_open = (!is_pi && !is_decl && d[i] != '/') ? 1 : 0;
                if (d[i] == '/' || is_pi || is_decl) i++;
                i32 n0 = i;
                for (i32 s = 0; s < len && i < len && syn_xml_is_name_ch(d[i]); ++s) i++;
                i32 nlen = i - n0;
                u8 sub = is_decl ? (u8)SYN_XML_SUB_DECL
                                 : (is_open ? syn_xml_classify_open_tag(d, len, n0, nlen) : (u8)SYN_XML_SUB_NONE);
                SynTokKind tk = (is_pi || is_decl) ? SYN_PREPROC : SYN_KEYWORD;
                syn_push_span(out, &out_n, max_spans, t0, i, tk, len);

                b32 exp_t = 0;
                b32 closed_tag = 0;
                b32 self_close = 0;
                i = syn_xml_scan_tag_body(d, len, i, is_pi, is_xml, &sub, &exp_t,
                                          &closed_tag, &self_close, out, &out_n, max_spans);
                if (closed_tag && !self_close && !is_pi) {
                    i = syn_xml_emit_embed_if_needed(d, len, i, sub, out, &out_n, max_spans);
                }
            } else {
                i++;
            }
        } else if (d[i] == '&') {
            if (!syn_xml_try_entity(d, len, &i, out, &out_n, max_spans)) i++;
        } else {
            i++;
        }
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}

static i32 syn_tokenize_xml_ex(const u8 *d, i32 len, NoteSynState init_state,
                               SynSpan *out, i32 max_spans) {
    return syn_xml_tokenize_markup(d, len, init_state, 1, out, max_spans);
}

#endif /* NOTE_SYN_XML_TOKENIZER */

#ifdef NOTE_SYN_XML_STATE

static b32 syn_st_xml_is_close_embed(const u8 *d, i32 buf_len, i32 pos, b32 is_script) {
    i32 need = is_script ? SYN_ST_HTML_CLOSE_SC : SYN_ST_HTML_CLOSE_ST;
    if (pos + need > buf_len || d[pos] != '<' || d[pos + 1] != '/') return 0;
    b32 ok = is_script ? syn_xml_match_ci_n(d, buf_len, pos + 2, "script", SYN_ST_HTML_SCRIPT_LEN)
                       : syn_xml_match_ci_n(d, buf_len, pos + 2, "style", SYN_ST_HTML_STYLE_LEN);
    if (!ok) return 0;
    return (pos + need == buf_len || d[pos + need] == '>' || ascii_is_space(d[pos + need])) ? 1 : 0;
}

static b32 syn_st_xml_step_tag(const u8 *d, i32 lim, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    if (sc->st.sub == SYN_XML_SUB_SCRIPT) {
        u8 c = d[i];
        if (c == '\n' || c == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        if (c == '"' || c == '\'') {
            sc->st.mode = (c == '"') ? SYN_ST_XML_ATTR_DQ : SYN_ST_XML_ATTR_SQ;
            *io_i = i + 1;
            return 0;
        }
        if (c == '/' && i + 1 < buf_len && d[i + 1] == '>') {
            sc->st = syn_state_none();
            *io_i = i + 2;
            return 0;
        }
        if (c == '>') {
            sc->st = (NoteSynState){ SYN_ST_HTML_SCRIPT, 1u, 0u, 0u };
            *io_i = i + 1;
            return 0;
        }
        if (ascii_is_alpha(c) || c == '_') {
            i32 a0 = i;
            while (i < buf_len && syn_xml_is_name_ch(d[i])) i++;
            sc->st.delim = (i - a0 == SYN_ST_HTML_TYPE_LEN &&
                            syn_xml_match_ci_n(d, buf_len, a0, "type", SYN_ST_HTML_TYPE_LEN))
                               ? (u8)SYN_XML_JSON_S0 : 0u;
            *io_i = i;
            return 0;
        }
        if (c != '=' && !ascii_is_space(c)) sc->st.delim = 0u;
        *io_i = i + 1;
        return 0;
    }

    i = syn_sse2_scan_eol5(d, i, lim, '>', '"', '\'', '/', '>');
    *io_i = i;
    if (i >= lim) return 1;
    u8 c = d[i];
    if (c == '\n' || c == '\r') return syn_step_eol(d, buf_len, io_i, sc);
    if (c == '"' || c == '\'') {
        sc->st.mode = (c == '"') ? SYN_ST_XML_ATTR_DQ : SYN_ST_XML_ATTR_SQ;
        *io_i = i + 1;
    } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '>') {
        sc->st = syn_state_none();
        *io_i = i + 2;
    } else if (c == '>') {
        if (sc->st.sub == SYN_XML_SUB_STYLE) {
            sc->st = (NoteSynState){ SYN_ST_HTML_STYLE, 1u, 0u, 0u };
        } else if (sc->st.sub == SYN_XML_SUB_SCRIPT_JSON) {
            sc->st = (NoteSynState){ SYN_ST_HTML_SCRIPT, (u8)SYN_ST_HTML_JSON_DEPTH, 0u, 0u };
        } else {
            sc->st = syn_state_none();
        }
        *io_i = i + 1;
    } else {
        *io_i = i + 1;
    }
    return 0;
}

static b32 syn_st_xml_step_attr(const u8 *d, i32 lim, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    u8 q = (sc->st.mode == SYN_ST_XML_ATTR_DQ) ? '"' : '\'';
    i32 i = *io_i;
    if (sc->st.sub == SYN_XML_SUB_SCRIPT && sc->st.delim != 0u) {
        while (i < lim) {
            u8 c = d[i];
            if (c == '\n' || c == '\r') {
                *io_i = i;
                return syn_step_eol(d, buf_len, io_i, sc);
            }
            if (c == q) {
                sc->st.mode = SYN_ST_XML_TAG;
                sc->st.delim = 0u;
                *io_i = i + 1;
                return 0;
            }
            syn_xml_json_feed(c, &sc->st.sub, &sc->st.delim);
            i++;
        }
        *io_i = i;
        return 1;
    }
    i = syn_sse2_scan_4(d, i, lim, q, q);
    *io_i = i;
    if (i >= lim) return 1;
    if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
    sc->st.mode = SYN_ST_XML_TAG;
    sc->st.delim = 0u;
    *io_i = i + 1;
    return 0;
}

static i32 syn_scan_buf_xml_html_simd(const u8 *d, i32 lim, i32 buf_len, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        SynStateMode m = sc->st.mode;
        if (m == SYN_ST_BLOCK_CMT) {
            if (syn_step_block_cmt(d, lim, buf_len, 0u, 0u, '-', '-', '>', 0, &i, sc)) break;
            continue;
        }
        if (m == SYN_ST_XML_CDATA) {
            if (syn_step_block_cmt(d, lim, buf_len, 0u, 0u, ']', ']', '>', 0, &i, sc)) break;
            continue;
        }
        if (m == SYN_ST_XML_PI) {
            if (syn_step_block_cmt(d, lim, buf_len, 0u, 0u, '?', '>', 0u, 0, &i, sc)) break;
            continue;
        }
        if (m == SYN_ST_XML_TAG) {
            if (syn_st_xml_step_tag(d, lim, buf_len, &i, sc)) break;
            continue;
        }
        if (m == SYN_ST_XML_ATTR_DQ || m == SYN_ST_XML_ATTR_SQ) {
            if (syn_st_xml_step_attr(d, lim, buf_len, &i, sc)) break;
            continue;
        }
        if (m == SYN_ST_HTML_STYLE_CMT || m == SYN_ST_HTML_SCRIPT_CMT) {
            i = syn_sse2_scan_4(d, i, lim, '*', '*');
            if (i >= lim) break;
            if (d[i] == '\n' || d[i] == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (d[i] == '*' && i + 1 < buf_len && d[i + 1] == '/') {
                sc->st.mode = (m == SYN_ST_HTML_STYLE_CMT) ? SYN_ST_HTML_STYLE : SYN_ST_HTML_SCRIPT;
                i += 2;
            } else {
                i++;
            }
            continue;
        }
        if (m == SYN_ST_HTML_SCRIPT_BT) {
            if (sc->esc) {
                sc->esc = 0u;
                if (d[i] == '\n' || d[i] == '\r') {
                    if (syn_step_eol(d, buf_len, &i, sc)) break;
                } else i++;
                continue;
            }
            i = syn_sse2_scan_4(d, i, lim, '`', '\\');
            if (i >= lim) break;
            if (d[i] == '\n' || d[i] == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (d[i] == '\\') {
                sc->esc = 1u;
                i++;
            } else if (d[i] == '`') {
                sc->st.mode = SYN_ST_HTML_SCRIPT;
                i++;
            } else i++;
            continue;
        }
        if (m == SYN_ST_HTML_STYLE || m == SYN_ST_HTML_SCRIPT) {
            if (sc->sub != SYN_SUB_NONE) {
                if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
                continue;
            }
            b32 is_script = (m == SYN_ST_HTML_SCRIPT) ? 1 : 0;
            b32 is_json = (is_script && sc->st.depth == SYN_ST_HTML_JSON_DEPTH) ? 1 : 0;
            u8 bt = (is_script && !is_json) ? '`' : '<';
            i = syn_sse2_scan_eol5(d, i, lim, '<', '/', '"', '\'', bt);
            if (i >= lim) break;
            u8 c = d[i];
            if (c == '\n' || c == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (c == '<' && syn_st_xml_is_close_embed(d, buf_len, i, is_script)) {
                i += is_script ? SYN_ST_HTML_CLOSE_SC : SYN_ST_HTML_CLOSE_ST;
                while (i < buf_len && (d[i] == ' ' || d[i] == '\t')) i++;
                if (i < buf_len && d[i] == '>') i++;
                sc->st = syn_state_none();
            } else if (!is_json && c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
                sc->st.mode = is_script ? SYN_ST_HTML_SCRIPT_CMT : SYN_ST_HTML_STYLE_CMT;
                i += 2;
            } else if (is_script && !is_json && c == '/' && i + 1 < buf_len && d[i + 1] == '/') {
                sc->sub = SYN_SUB_LINE_CMT;
                i += 2;
            } else if (c == '"' || (!is_json && c == '\'')) {
                syn_enter_sub_quote(sc, c);
                i++;
            } else if (is_script && !is_json && c == '`') {
                sc->st.mode = SYN_ST_HTML_SCRIPT_BT;
                sc->esc = 0u;
                i++;
            } else i++;
            continue;
        }

        i = syn_sse2_scan_4(d, i, lim, '<', '<');
        if (i >= lim) break;
        if (d[i] == '\n' || d[i] == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (d[i] == '<') {
            if (i + SYN_XML_CDATA_OPEN_LEN <= buf_len &&
                syn_xml_match_ci_n(d, buf_len, i, "<![cdata[", SYN_XML_CDATA_OPEN_LEN)) {
                sc->st = (NoteSynState){ SYN_ST_XML_CDATA, 1u, 0u, 0u };
                i += SYN_XML_CDATA_OPEN_LEN;
            } else if (i + SYN_XML_CMT_OPEN_LEN <= buf_len &&
                       d[i + 1] == '!' && d[i + 2] == '-' && d[i + SYN_XML_CDATA_END_LEN] == '-') {
                sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u, 0u, 0u };
                i += SYN_XML_CMT_OPEN_LEN;
            } else if (i + 1 < buf_len && d[i + 1] == '?') {
                sc->st = (NoteSynState){ SYN_ST_XML_PI, 1u, 0u, 0u };
                i += 2;
            } else if (i + 1 < buf_len && d[i + 1] == '!') {
                sc->st = (NoteSynState){ SYN_ST_XML_TAG, 1u, (u8)SYN_XML_SUB_DECL, 0u };
                i += 2;
            } else if (i + 1 < buf_len && d[i + 1] == '/') {
                sc->st = (NoteSynState){ SYN_ST_XML_TAG, 1u, (u8)SYN_XML_SUB_NONE, 0u };
                i += 2;
            } else if (i + 1 < buf_len && (ascii_is_alpha(d[i + 1]) || d[i + 1] == '_')) {
                i32 n0 = i + 1;
                i32 p = n0;
                while (p < buf_len && syn_xml_is_name_ch(d[p])) p++;
                u8 sub = syn_xml_classify_open_tag(d, buf_len, n0, p - n0);
                sc->st = (NoteSynState){ SYN_ST_XML_TAG, 1u, sub, 0u };
                i = p;
            } else {
                i++;
            }
        } else {
            i++;
        }
    }
    return i;
}

#endif /* NOTE_SYN_XML_STATE */

#ifdef NOTE_SYN_EXTRA_STATE

static i32 syn_scan_buf_dot_simd(const u8 *d, i32 lim, i32 buf_len, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            if (syn_step_block_cmt(d, lim, buf_len, '/', '*', '*', '/', 0u, 0, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_RAW_STR) {
            if (syn_st_step_raw_str(d, lim, buf_len, &i, sc)) break;
            continue;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '/', '"', '#', '/', '/');
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u, 0u, 0u };
            i += 2;
        } else if ((c == '/' && i + 1 < buf_len && d[i + 1] == '/') || c == '#') {
            sc->sub = SYN_SUB_LINE_CMT;
            i += (c == '#') ? 1 : 2;
        } else if (c == '"') {
            sc->st = (NoteSynState){ SYN_ST_RAW_STR, 1u, (u8)SYN_RAW_DOT_DQ, 0u };
            sc->esc = 0u;
            i++;
        } else i++;
    }
    return i;
}

static i32 syn_scan_buf_shell_simd(const u8 *d, i32 lim, i32 buf_len, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 0, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BACKTICK) {
            if (syn_step_quoted_any(d, lim, buf_len, '`', 1, 0, 0, 0, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_RAW_STR) {
            if (syn_st_step_raw_str(d, lim, buf_len, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_LINE_CONT) sc->st = syn_state_none();
        i = syn_sse2_scan_eol5(d, i, lim, '#', '"', '\'', '`', '\\');
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (sc->esc) sc->st = (NoteSynState){ SYN_ST_LINE_CONT, 1u, (u8)SYN_LC_PREPROC, 0u };
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (c == '\\') {
            if (i + 1 < buf_len && (d[i + 1] == '\n' || d[i + 1] == '\r')) {
                sc->esc = 1u;
                i++;
            } else {
                sc->esc = 0u;
                i += (i + 1 < buf_len) ? 2 : 1;
            }
        } else if (c == '#') {
            sc->esc = 0u;
            sc->sub = SYN_SUB_LINE_CMT;
            i++;
        } else if (c == '`') {
            sc->st = (NoteSynState){ SYN_ST_BACKTICK, 1u, 0u, 0u };
            sc->esc = 0u;
            i++;
        } else if (c == '"' || c == '\'') {
            sc->st = (NoteSynState){ SYN_ST_RAW_STR, 1u,
                                     (c == '"') ? (u8)SYN_RAW_SH_DQ : (u8)SYN_RAW_SH_SQ, 0u };
            sc->esc = 0u;
            i++;
        } else {
            sc->esc = 0u;
            i++;
        }
    }
    return i;
}

static i32 syn_scan_buf_yaml_simd(const u8 *d, i32 lim, i32 buf_len, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub == SYN_SUB_LINE_CMT) {
            i = syn_sse2_scan_4(d, i, lim, '\n', '\r');
            if (i >= lim) break;
            if (syn_step_eol(d, buf_len, &i, sc)) break;
            continue;
        }
        i32 eol = syn_sse2_scan_4(d, i, buf_len, '\n', '\r');
        i32 ls = i;
        i32 ind = 0;
        i32 p = ls;
        while (p < eol && d[p] == ' ') {
            ind++;
            p++;
        }
        if (sc->st.mode == SYN_ST_YAML_BLOCK) {
            if (p < eol && ind < (i32)sc->st.depth) {
                sc->st = syn_state_none();
            } else {
                if (eol < lim) {
                    i = eol;
                    if (syn_step_eol(d, buf_len, &i, sc)) break;
                    continue;
                }
                sc->sub = SYN_SUB_LINE_CMT;
                return lim;
            }
        }
        if (p < eol && d[p] != '#') {
            b32 in_sq = 0;
            b32 in_dq = 0;
            i32 val_p = IDX_NONE;
            for (i32 q = p; q < eol; ++q) {
                u8 c = d[q];
                if (in_dq) {
                    if (c == '\\' && q + 1 < eol) q++;
                    else if (c == '"') in_dq = 0;
                } else if (in_sq) {
                    if (c == '\'') in_sq = 0;
                } else if (c == '"') in_dq = 1;
                else if (c == '\'') in_sq = 1;
                else if (c == '#') break;
                else if ((c == ':' || (c == '-' && q == p)) &&
                         (q + 1 >= eol || d[q + 1] == ' ' || d[q + 1] == '\t')) {
                    val_p = q + 1;
                }
            }
            if (val_p >= 0) {
                while (val_p < eol && (d[val_p] == ' ' || d[val_p] == '\t')) val_p++;
                if (val_p < eol && (d[val_p] == '|' || d[val_p] == '>')) {
                    i32 k = val_p + 1;
                    i32 exp_ind = 0;
                    for (i32 m = 0; m < 2 && k < eol; ++m) {
                        if (d[k] == '-' || d[k] == '+') k++;
                        else if (d[k] >= '1' && d[k] <= '9') {
                            exp_ind = (i32)(d[k] - '0');
                            k++;
                        } else break;
                    }
                    while (k < eol && (d[k] == ' ' || d[k] == '\t')) k++;
                    if (k >= eol || d[k] == '#') {
                        i32 min_ind = ind + ((exp_ind > 0) ? exp_ind : 1);
                        sc->st = (NoteSynState){ SYN_ST_YAML_BLOCK,
                                                 (u8)i32_clamp(1, min_ind, SYN_ST_MAX_DEPTH), 0u, 0u };
                    }
                }
            }
        }
        if (eol < lim) {
            i = eol;
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else {
            sc->sub = SYN_SUB_LINE_CMT;
            return lim;
        }
    }
    return i;
}

static b32 syn_st_match_word_exact(const u8 *d, i32 buf_len, i32 pos, const char *kw, i32 kw_len) {
    if (pos + kw_len > buf_len) return 0;
    if (pos > 0 && (ascii_is_alnum(d[pos - 1]) || d[pos - 1] == '_')) return 0;
    for (i32 k = 0; k < kw_len; ++k) {
        if (d[pos + k] != (u8)kw[k]) return 0;
    }
    if (pos + kw_len < buf_len && (ascii_is_alnum(d[pos + kw_len]) || d[pos + kw_len] == '_')) return 0;
    return 1;
}

static i32 syn_scan_buf_shader_simd(const u8 *d, i32 lim, i32 buf_len, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT || sc->st.mode == SYN_ST_SHADER_CODE_CMT) {
            b32 in_code = (sc->st.mode == SYN_ST_SHADER_CODE_CMT) ? 1 : 0;
            u8 saved_sub = sc->st.sub;
            i = syn_sse2_scan_4(d, i, lim, '*', '*');
            if (i >= lim) break;
            if (d[i] == '\n' || d[i] == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (d[i] == '*' && i + 1 < buf_len && d[i + 1] == '/') {
                sc->st = in_code ? (NoteSynState){ SYN_ST_SHADER_CODE, 1u, saved_sub, 0u }
                                 : syn_state_none();
                i += 2;
            } else i++;
            continue;
        }
        if (sc->st.mode == SYN_ST_SHADER_CODE) {
            i = syn_sse2_scan_eol5(d, i, lim, '/', '"', '\'', 'E', 'E');
            if (i >= lim) break;
            u8 c = d[i];
            if (c == '\n' || c == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
                sc->st.mode = SYN_ST_SHADER_CODE_CMT;
                i += 2;
            } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '/') {
                sc->sub = SYN_SUB_LINE_CMT;
                i += 2;
            } else if (c == '"' || c == '\'') {
                syn_enter_sub_quote(sc, c);
                i++;
            } else if (c == 'E') {
                if (syn_st_match_word_exact(d, buf_len, i, "ENDCG", SYN_SHADER_END_CG_LEN)) {
                    sc->st = syn_state_none();
                    i += SYN_SHADER_END_CG_LEN;
                } else if (syn_st_match_word_exact(d, buf_len, i, "ENDHLSL", SYN_SHADER_END_HL_LEN)) {
                    sc->st = syn_state_none();
                    i += SYN_SHADER_END_HL_LEN;
                } else if (syn_st_match_word_exact(d, buf_len, i, "ENDGLSL", SYN_SHADER_END_HL_LEN)) {
                    sc->st = syn_state_none();
                    i += SYN_SHADER_END_HL_LEN;
                } else i++;
            } else i++;
            continue;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '/', '"', 'C', 'H', 'G');
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u, 0u, 0u };
            i += 2;
        } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '/') {
            sc->sub = SYN_SUB_LINE_CMT;
            i += 2;
        } else if (c == '"') {
            syn_enter_sub_quote(sc, '"');
            i++;
        } else if (c == 'C' && (syn_st_match_word_exact(d, buf_len, i, "CGPROGRAM", SYN_SHADER_CG_LEN) ||
                                syn_st_match_word_exact(d, buf_len, i, "CGINCLUDE", SYN_SHADER_CG_LEN))) {
            sc->st = (NoteSynState){ SYN_ST_SHADER_CODE, 1u, (u8)SYN_SHADER_END_CG, 0u };
            i += SYN_SHADER_CG_LEN;
        } else if (c == 'H' && (syn_st_match_word_exact(d, buf_len, i, "HLSLPROGRAM", SYN_SHADER_HLSL_LEN) ||
                                syn_st_match_word_exact(d, buf_len, i, "HLSLINCLUDE", SYN_SHADER_HLSL_LEN))) {
            sc->st = (NoteSynState){ SYN_ST_SHADER_CODE, 1u, (u8)SYN_SHADER_END_HLSL, 0u };
            i += SYN_SHADER_HLSL_LEN;
        } else if (c == 'G' && (syn_st_match_word_exact(d, buf_len, i, "GLSLPROGRAM", SYN_SHADER_HLSL_LEN) ||
                                syn_st_match_word_exact(d, buf_len, i, "GLSLINCLUDE", SYN_SHADER_HLSL_LEN))) {
            sc->st = (NoteSynState){ SYN_ST_SHADER_CODE, 1u, (u8)SYN_SHADER_END_GLSL, 0u };
            i += SYN_SHADER_HLSL_LEN;
        } else i++;
    }
    return i;
}

#endif /* NOTE_SYN_EXTRA_STATE */
