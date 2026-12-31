#pragma once

/*
 * app/note_md_syn.h — Power-of-Ten Bounded Markdown Syntax Tokenizer.
 * Included by app/note_syntax.c before syn_tokenize().
 * Pure C11, zero libc, zero recursion, zero large stack allocations, O(N) bounded.
 */

enum {
    MD_MAX_INDENT        = 3,
    MD_FENCE_MIN_LEN     = 3,
    MD_MAX_HEADING_LEVEL = 6,
    MD_HR_MIN_CHARS      = 3,
    MD_MAX_OLIST_DIGITS  = 9,
    MD_CHECKBOX_LEN      = 3,
    MD_INLINE_MAX_SCAN   = 2048,
};

static b32 md_is_word_char(u8 c) {
    return ascii_is_alnum(c) || c == '_';
}

static b32 md_is_ascii_punct(u8 c) {
    return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') ||
           (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
}

static i32 md_skip_indent(const u8 *d, i32 start, i32 end) {
    i32 p = start;
    for (i32 indent = 0; indent < MD_MAX_INDENT && p < end && d[p] == ' '; ++indent) {
        p++;
    }
    return p;
}

static i32 md_count_run(const u8 *d, i32 start, i32 end, u8 ch) {
    i32 p = start;
    for (i32 s = 0; s < end - start && p < end && d[p] == ch; ++s) {
        p++;
    }
    return p - start;
}

static b32 md_parse_open_fence(const u8 *d, i32 line_start, i32 content_end,
                               u8 *out_ch, i32 *out_len, SynLang *out_lang) {
    i32 p = md_skip_indent(d, line_start, content_end);
    if (p >= content_end || (d[p] != '`' && d[p] != '~')) return 0;

    u8 ch = d[p];
    i32 flen = md_count_run(d, p, content_end, ch);
    if (flen < MD_FENCE_MIN_LEN) return 0;
    p += flen;

    /* CommonMark: backtick fence info string cannot contain backticks */
    if (ch == '`') {
        for (i32 q = p; q < content_end; ++q) {
            if (d[q] == '`') return 0;
        }
    }

    while (p < content_end && (d[p] == ' ' || d[p] == '\t')) p++;
    i32 t0 = p;
    while (p < content_end && d[p] != ' ' && d[p] != '\t' && d[p] != ',' && d[p] != '{') {
        p++;
    }
    Str tag = str_make(d + t0, p - t0);

    *out_ch = ch;
    *out_len = flen;
    *out_lang = syn_lang_from_tag(tag);
    return 1;
}

static b32 md_is_close_fence(const u8 *d, i32 line_start, i32 content_end,
                             u8 fence_ch, i32 fence_len) {
    i32 p = md_skip_indent(d, line_start, content_end);
    if (p >= content_end || d[p] != fence_ch) return 0;

    i32 flen = md_count_run(d, p, content_end, fence_ch);
    if (flen < fence_len) return 0;
    p += flen;
    while (p < content_end && (d[p] == ' ' || d[p] == '\t')) p++;
    return p == content_end;
}

static void md_flush_fence_body(const u8 *d, i32 body_start, i32 body_end,
                                SynLang fence_lang, SynSpan *out, i32 *io_n, i32 cap) {
    if (body_end <= body_start || *io_n >= cap) return;

    Str body = str_make(d + body_start, body_end - body_start);
    SynLang lang = fence_lang;
    if (lang == SYN_LANG_PLAIN) {
        SynLang detected = syn_detect_lang(body);
        if (detected != SYN_LANG_MARKDOWN) {
            lang = detected;
        }
    }
    if (lang == SYN_LANG_PLAIN || lang == SYN_LANG_MARKDOWN || lang >= SYN_LANG_COUNT) {
        return;
    }

    i32 base_n = *io_n;
    i32 remain = cap - base_n;
    i32 sub_n = syn_tokenize(body, lang, out + base_n, remain);
    i32 prev_end = (base_n > 0) ? out[base_n - 1].end : 0;
    i32 write_idx = base_n;
    for (i32 k = 0; k < sub_n; ++k) {
        SynSpan sp = out[base_n + k];
        i32 s = sp.start + body_start;
        i32 e = sp.end + body_start;
        if (s >= prev_end && s < e && e <= body_end &&
            sp.kind != SYN_PLAIN && sp.kind < SYN_KIND_COUNT) {
            out[write_idx].start = s;
            out[write_idx].end = e;
            out[write_idx].kind = sp.kind;
            write_idx++;
            prev_end = e;
        }
    }
    *io_n = write_idx;
}

static b32 md_is_horiz_rule(const u8 *d, i32 p, i32 content_end) {
    if (p >= content_end) return 0;
    u8 ch = d[p];
    if (ch != '-' && ch != '*' && ch != '_') return 0;
    i32 count = 0;
    for (i32 q = p; q < content_end; ++q) {
        if (d[q] == ch) {
            count++;
        } else if (d[q] != ' ' && d[q] != '\t') {
            return 0;
        }
    }
    return count >= MD_HR_MIN_CHARS;
}

static b32 md_try_inline_code(const u8 *d, i32 len, i32 end, i32 *io_i,
                              SynSpan *out, i32 *io_n, i32 cap) {
    i32 i = *io_i;
    if (d[i] != '`') return 0;

    i32 bt_len = md_count_run(d, i, end, '`');
    i32 bt_end = i + bt_len;
    i32 lim = i32_min(end, bt_end + MD_INLINE_MAX_SCAN);
    i32 q = bt_end;
    for (i32 s = 0; s < lim - bt_end && q < lim; ++s) {
        if (d[q] == '`') {
            i32 rlen = md_count_run(d, q, end, '`');
            if (rlen == bt_len) {
                syn_push_span(out, io_n, cap, i, q + rlen, SYN_STRING, len);
                *io_i = q + rlen;
                return 1;
            }
            q += rlen;
        } else {
            q++;
        }
    }
    *io_i = bt_end;
    return 1;
}

static i32 md_scan_balanced(const u8 *d, i32 start, i32 lim, u8 open_ch, u8 close_ch) {
    i32 depth = 1;
    i32 q = start;
    for (i32 s = 0; s < lim - start && q < lim && depth > 0; ++s) {
        if (d[q] == '\\' && q + 1 < lim) {
            q += 2;
            continue;
        }
        if (d[q] == open_ch) {
            depth++;
        } else if (d[q] == close_ch) {
            depth--;
            if (depth == 0) return q;
        }
        q++;
    }
    return IDX_NONE;
}

static b32 md_try_link(const u8 *d, i32 len, i32 end, i32 *io_i,
                       SynSpan *out, i32 *io_n, i32 cap) {
    i32 i = *io_i;
    i32 br_open = i;
    if (d[i] == '!') {
        if (i + 1 >= end || d[i + 1] != '[') return 0;
        br_open = i + 1;
    } else if (d[i] != '[') {
        return 0;
    }

    i32 br_lim = i32_min(end, br_open + MD_INLINE_MAX_SCAN);
    i32 br_close = md_scan_balanced(d, br_open + 1, br_lim, '[', ']');
    if (br_close < 0 || br_close + 1 >= end || d[br_close + 1] != '(') return 0;

    i32 paren_open = br_close + 1;
    i32 url_lim = i32_min(end, paren_open + MD_INLINE_MAX_SCAN);
    i32 paren_close = md_scan_balanced(d, paren_open + 1, url_lim, '(', ')');
    if (paren_close < 0) return 0;

    syn_push_span(out, io_n, cap, i, br_close + 1, SYN_FUNC, len);
    syn_push_span(out, io_n, cap, paren_open, paren_close + 1, SYN_STRING, len);
    *io_i = paren_close + 1;
    return 1;
}

static b32 md_try_double_delim(const u8 *d, i32 len, i32 seg_start, i32 end, i32 *io_i,
                               u8 ch, SynTokKind kind, SynSpan *out, i32 *io_n, i32 cap) {
    i32 i = *io_i;
    if (i + 2 >= end || d[i] != ch || d[i + 1] != ch) return 0;
    if (ch == '_' && i > seg_start && md_is_word_char(d[i - 1])) return 0;
    if (d[i + 2] == ' ' || d[i + 2] == '\t') return 0;
    if (ch != '*' && d[i + 2] == ch) return 0;

    i32 lim = i32_min(end, i + MD_INLINE_MAX_SCAN);
    i32 q = i + 2;
    b32 has_content = 0;
    for (i32 s = 0; s < lim - (i + 2) && q + 1 < lim; ++s) {
        if (d[q] == '\\' && q + 1 < lim) {
            has_content = 1;
            q += 2;
            continue;
        }
        if (d[q] == ch && d[q + 1] == ch && has_content &&
            d[q - 1] != ' ' && d[q - 1] != '\t') {
            if (ch == '*' && d[i + 2] == '*' && q + 2 < lim && d[q + 2] == '*') {
                q++;
                continue;
            }
            if (ch == '_' && q + 2 < end && md_is_word_char(d[q + 2])) {
                q++;
                continue;
            }
            syn_push_span(out, io_n, cap, i, q + 2, kind, len);
            *io_i = q + 2;
            return 1;
        }
        if (d[q] != ch) has_content = 1;
        q++;
    }
    return 0;
}

static b32 md_try_single_delim(const u8 *d, i32 len, i32 seg_start, i32 end, i32 *io_i,
                               u8 ch, SynTokKind kind, SynSpan *out, i32 *io_n, i32 cap) {
    i32 i = *io_i;
    if (i + 1 >= end || d[i] != ch) return 0;
    if (ch == '_' && i > seg_start && md_is_word_char(d[i - 1])) return 0;
    if (d[i + 1] == ' ' || d[i + 1] == '\t' || d[i + 1] == ch) return 0;

    i32 lim = i32_min(end, i + MD_INLINE_MAX_SCAN);
    i32 q = i + 1;
    for (i32 s = 0; s < lim - (i + 1) && q < lim; ++s) {
        if (d[q] == '\\' && q + 1 < lim) {
            q += 2;
            continue;
        }
        if (d[q] == ch && q > i + 1 && d[q - 1] != ' ' && d[q - 1] != '\t') {
            if (ch == '_' && q + 1 < end && md_is_word_char(d[q + 1])) {
                q++;
                continue;
            }
            syn_push_span(out, io_n, cap, i, q + 1, kind, len);
            *io_i = q + 1;
            return 1;
        }
        q++;
    }
    return 0;
}

static void md_tokenize_inline(const u8 *d, i32 len, i32 seg_start, i32 end,
                               SynSpan *out, i32 *io_n, i32 cap) {
    i32 i = seg_start;
    for (i32 iter = 0; iter < end - seg_start && i < end && *io_n < cap; ++iter) {
        i32 prev = i;
        u8 c = d[i];
        if (c == '\\' && i + 1 < end && md_is_ascii_punct(d[i + 1])) {
            i += 2;
        } else if (c == '`') {
            md_try_inline_code(d, len, end, &i, out, io_n, cap);
        } else if (c == '[' || c == '!') {
            if (!md_try_link(d, len, end, &i, out, io_n, cap)) {
                i++;
            }
        } else if (c == '*' || c == '_') {
            if (!md_try_double_delim(d, len, seg_start, end, &i, c, SYN_TYPE, out, io_n, cap) &&
                !md_try_single_delim(d, len, seg_start, end, &i, c, SYN_KEYWORD, out, io_n, cap)) {
                i++;
            }
        } else if (c == '~') {
            if (!md_try_double_delim(d, len, seg_start, end, &i, '~', SYN_COMMENT, out, io_n, cap)) {
                i++;
            }
        } else {
            i++;
        }
        if (i <= prev) i = prev + 1;
    }
}

static i32 md_try_list_marker(const u8 *d, i32 len, i32 lp, i32 content_end,
                              SynSpan *out, i32 *io_n, i32 cap) {
    i32 p = lp;
    b32 matched = 0;
    if ((d[p] == '-' || d[p] == '*' || d[p] == '+') &&
        p + 1 < content_end && (d[p + 1] == ' ' || d[p + 1] == '\t')) {
        syn_push_span(out, io_n, cap, p, p + 1, SYN_PREPROC, len);
        p += 2;
        matched = 1;
    } else if (ascii_is_digit(d[p])) {
        i32 q = p;
        for (i32 k = 0; k < MD_MAX_OLIST_DIGITS && q < content_end && ascii_is_digit(d[q]); ++k) {
            q++;
        }
        if (q > p && q + 1 < content_end &&
            (d[q] == '.' || d[q] == ')') &&
            (d[q + 1] == ' ' || d[q + 1] == '\t')) {
            syn_push_span(out, io_n, cap, p, q + 1, SYN_PREPROC, len);
            p = q + 2;
            matched = 1;
        }
    }
    if (!matched) return lp;

    while (p < content_end && (d[p] == ' ' || d[p] == '\t')) p++;
    if (p + MD_CHECKBOX_LEN <= content_end &&
        d[p] == '[' &&
        (d[p + 1] == ' ' || d[p + 1] == 'x' || d[p + 1] == 'X') &&
        d[p + 2] == ']' &&
        (p + MD_CHECKBOX_LEN == content_end ||
         d[p + MD_CHECKBOX_LEN] == ' ' || d[p + MD_CHECKBOX_LEN] == '\t')) {
        syn_push_span(out, io_n, cap, p, p + MD_CHECKBOX_LEN, SYN_KEYWORD, len);
        p += MD_CHECKBOX_LEN;
    }
    return p;
}

static void md_tokenize_prose_line(const u8 *d, i32 len, i32 line_start, i32 content_end,
                                   SynSpan *out, i32 *io_n, i32 cap) {
    if (line_start >= content_end || *io_n >= cap) return;

    i32 p = md_skip_indent(d, line_start, content_end);
    if (p >= content_end) return;

    /* 1. ATX Headings: <= 3 spaces + 1..6 '#' + space/tab/EOL */
    if (d[p] == '#') {
        i32 hlen = md_count_run(d, p, content_end, '#');
        i32 after_h = p + hlen;
        if (hlen >= 1 && hlen <= MD_MAX_HEADING_LEVEL &&
            (after_h == content_end || d[after_h] == ' ' || d[after_h] == '\t')) {
            syn_push_span(out, io_n, cap, p, after_h, SYN_KEYWORD, len);
            p = after_h;
            while (p < content_end && (d[p] == ' ' || d[p] == '\t')) p++;
            if (p < content_end) {
                syn_push_span(out, io_n, cap, p, content_end, SYN_FUNC, len);
            }
            return;
        }
    }

    /* 2. Horizontal Rules: ---, ***, ___ (>= 3 matching chars with optional spaces) */
    if (md_is_horiz_rule(d, p, content_end)) {
        syn_push_span(out, io_n, cap, p, content_end, SYN_COMMENT, len);
        return;
    }

    /* 3. Blockquote prefix: '>' markers + inline tokenize remainder */
    if (d[p] == '>') {
        for (i32 q = 0; q < content_end - line_start && p < content_end && d[p] == '>'; ++q) {
            syn_push_span(out, io_n, cap, p, p + 1, SYN_COMMENT, len);
            p++;
            if (p < content_end && (d[p] == ' ' || d[p] == '\t')) p++;
            p = md_skip_indent(d, p, content_end);
        }
        if (p < content_end) {
            md_tokenize_inline(d, len, p, content_end, out, io_n, cap);
        }
        return;
    }

    /* 4. List markers (unordered/ordered) + optional task checkbox */
    i32 lp = line_start;
    while (lp < content_end && (d[lp] == ' ' || d[lp] == '\t')) lp++;
    if (lp < content_end) {
        i32 after_marker = md_try_list_marker(d, len, lp, content_end, out, io_n, cap);
        if (after_marker > lp) {
            md_tokenize_inline(d, len, after_marker, content_end, out, io_n, cap);
            return;
        }
    }

    /* 5. Inline Markdown prose */
    md_tokenize_inline(d, len, line_start, content_end, out, io_n, cap);
}

i32 syn_tokenize_markdown(Str src, b32 start_in_fence, SynLang start_fence_lang,
                          char start_fence_ch, i32 start_fence_len,
                          SynSpan *out_spans, i32 max_spans) {
    if (!src.data || src.len <= 0 || !out_spans || max_spans <= 0) return 0;

    i32 len = (src.len > SYN_MAX_INPUT_BYTES) ? SYN_MAX_INPUT_BYTES : (i32)src.len;
    i32 cap = i32_min(max_spans, SYN_MAX_SPANS);
    const u8 *d = src.data;

    b32 in_fence = start_in_fence ? 1 : 0;
    SynLang fence_lang = (in_fence && start_fence_lang < SYN_LANG_COUNT) ? start_fence_lang : SYN_LANG_PLAIN;
    u8 fence_ch = 0;
    i32 fence_len = 0;
    i32 body_start = 0;
    if (in_fence) {
        fence_ch = (start_fence_ch == '~') ? (u8)'~' : (u8)'`';
        fence_len = (start_fence_len >= MD_FENCE_MIN_LEN) ? start_fence_len : MD_FENCE_MIN_LEN;
    }

    i32 out_n = 0;
    i32 pos = 0;
    for (i32 iter = 0; iter < len && pos < len && out_n < cap; ++iter) {
        i32 prev = pos;
        i32 line_end = syn_scan_to_eol(d, len, pos);
        i32 content_end = (line_end > pos && d[line_end - 1] == '\r') ? (line_end - 1) : line_end;
        i32 next_line = (line_end < len) ? (line_end + 1) : len;

        if (in_fence) {
            if (md_is_close_fence(d, pos, content_end, fence_ch, fence_len)) {
                md_flush_fence_body(d, body_start, pos, fence_lang, out_spans, &out_n, cap);
                syn_push_span(out_spans, &out_n, cap, pos, content_end, SYN_PREPROC, len);
                in_fence = 0;
                fence_lang = SYN_LANG_PLAIN;
                fence_ch = 0;
                fence_len = 0;
            }
        } else {
            u8 open_ch = 0;
            i32 open_len = 0;
            SynLang open_lang = SYN_LANG_PLAIN;
            if (md_parse_open_fence(d, pos, content_end, &open_ch, &open_len, &open_lang)) {
                syn_push_span(out_spans, &out_n, cap, pos, content_end, SYN_PREPROC, len);
                in_fence = 1;
                fence_ch = open_ch;
                fence_len = open_len;
                fence_lang = open_lang;
                body_start = next_line;
            } else {
                md_tokenize_prose_line(d, len, pos, content_end, out_spans, &out_n, cap);
            }
        }

        pos = next_line;
        if (pos <= prev) pos = prev + 1;
    }

    if (in_fence && body_start < len && out_n < cap) {
        md_flush_fence_body(d, body_start, len, fence_lang, out_spans, &out_n, cap);
    }

    return out_n;
}
