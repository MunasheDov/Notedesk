#pragma once

/*
 * app/note_syn_html.h — HTML & SVG Embedded CSS (<style>) / JS / JSON (<script>) Helpers.
 *
 * Included by app/note_syntax.c right before syn_tokenize_ex().
 * Delegates markup tokenization (HTML & XML/SVG) to app/note_syn_xml.h so multi-line tags,
 * attributes, comments, CDATA, PI, entities, and embedded blocks share one code path.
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
                                   b32 is_json, NoteSynState init_state,
                                   SynSpan *out, i32 *io_out_n, i32 max_spans) {
    i32 end = syn_html_find_close_tag(d, len, start, is_script, is_json, init_state.mode);
    if (end > start && *io_out_n < max_spans) {
        SynLang sub_lang = is_script ? (is_json ? SYN_LANG_JSON : SYN_LANG_JS) : SYN_LANG_CSS;
        NoteSynState sub_st = syn_state_none();
        if (init_state.mode == SYN_ST_HTML_STYLE_CMT || init_state.mode == SYN_ST_HTML_SCRIPT_CMT) {
            sub_st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u, 0u, 0u };
        } else if (init_state.mode == SYN_ST_HTML_SCRIPT_BT) {
            sub_st = (NoteSynState){ SYN_ST_BACKTICK, init_state.depth ? init_state.depth : 1u,
                                     init_state.sub, init_state.delim };
        }
        i32 sub_n = syn_tokenize_ex(str_make(d + start, end - start), sub_lang, sub_st,
                                    out + *io_out_n, max_spans - *io_out_n);
        syn_shift_spans(out + *io_out_n, sub_n, start);
        *io_out_n += sub_n;
    }
    return end;
}

#define NOTE_SYN_XML_TOKENIZER
#include "app/note_syn_xml.h"
#undef NOTE_SYN_XML_TOKENIZER

static i32 syn_tokenize_html_ex(const u8 *d, i32 len, NoteSynState init_state,
                                SynSpan *out, i32 max_spans) {
    return syn_xml_tokenize_markup(d, len, init_state, 0, out, max_spans);
}
