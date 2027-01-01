#pragma once

/*
 * app/note_sheet_syn.h — Spreadsheet Formula Syntax Highlighter (Pure C11).
 *
 * Shared across the formula bar, inline cell editor, grid error/raw-formula display,
 * floating spreadsheet cheatsheet card (note_sheet_help.h), and help://spreadsheet tables.
 * Zero libc/POSIX headers, O(N) bounded, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_syntax.h"
#include "base/base_draw.h"

enum {
    NSH_SYN_MAX_SPANS = 96,
    NSH_SYN_MAX_COL_L = 2,
    NSH_SYN_MIN_ERR_L = 3,
    NSH_SYN_MAX_ERR_L = 10,
};

static inline Str note_sheet_trim_lead(Str s) {
    isize p = 0;
    while (p < s.len && (s.data[p] == ' ' || s.data[p] == '\t')) p++;
    return (p < s.len) ? str_slice(s, p, s.len) : STR_EMPTY;
}

static inline b32 note_sheet_str_is_formula(Str s) {
    Str t = note_sheet_trim_lead(s);
    return (t.len >= 1 && t.data[0] == '=') ? 1 : 0;
}

static inline b32 note_sheet_str_is_error(Str s) {
    Str t = str_trim(s);
    if (t.len < NSH_SYN_MIN_ERR_L || t.len > NSH_SYN_MAX_ERR_L || t.data[0] != '#') return 0;
    u8 last = t.data[t.len - 1];
    if (last == '!' || last == '?') return 1;
    return str_eq_nocase(t, STR("#N/A"));
}

static inline b32 nsh_syn_is_upper(u8 ch) {
    return (ch >= 'A' && ch <= 'Z') ? 1 : 0;
}

static inline b32 nsh_syn_is_ident_ch(u8 ch) {
    return (ascii_is_alnum(ch) || ch == '_' || ch == '.') ? 1 : 0;
}

static b32 nsh_syn_match_ref(Str s, isize pos, isize *out_end) {
    isize p = pos;
    b32 has_dlr1 = 0;
    if (p < s.len && s.data[p] == '$') {
        has_dlr1 = 1;
        p++;
    }
    isize c0 = p;
    while (p < s.len && ascii_is_alpha(s.data[p]) && p - c0 < NSH_SYN_MAX_COL_L) p++;
    isize clen = p - c0;
    if (clen <= 0) return 0;
    if (p < s.len && ascii_is_alpha(s.data[p])) return 0;

    b32 has_dlr2 = 0;
    if (p < s.len && s.data[p] == '$') {
        has_dlr2 = 1;
        p++;
    }
    isize d0 = p;
    while (p < s.len && ascii_is_digit(s.data[p])) p++;
    isize dlen = p - d0;

    if (dlen > 0) {
        if (p < s.len && (ascii_is_alpha(s.data[p]) || s.data[p] == '_')) return 0;
        if (p < s.len && s.data[p] == '(') return 0;
        if (out_end) *out_end = p;
        return 1;
    }
    if (has_dlr2) return 0;
    if (p < s.len && (s.data[p] == '(' || ascii_is_alpha(s.data[p]) || s.data[p] == '_')) return 0;
    /* Whole-column ref: $A, $AA, or A:A / A2:A */
    if (has_dlr1) {
        if (out_end) *out_end = p;
        return 1;
    }
    if (p < s.len && s.data[p] == ':' && p + 1 < s.len && (ascii_is_alpha(s.data[p + 1]) || s.data[p + 1] == '$')) {
        if (out_end) *out_end = p;
        return 1;
    }
    if (pos > 0 && s.data[pos - 1] == ':') {
        if (out_end) *out_end = p;
        return 1;
    }
    return 0;
}

static b32 note_sheet_str_is_doc_formula(Str s) {
    Str t = str_trim(s);
    if (t.len <= 0) return 0;
    if (t.data[0] == '=' || note_sheet_str_is_error(t)) return 1;
    if (t.data[0] == '[' && t.data[t.len - 1] == ']' && t.len >= NSH_SYN_MIN_ERR_L) return 1;
    isize ref_end = 0;
    if (nsh_syn_match_ref(t, 0, &ref_end) &&
        (ref_end == t.len || t.data[ref_end] == ':' || t.data[ref_end] == ',' || t.data[ref_end] == ' ')) {
        return 1;
    }
    /* Uppercase function signature like SUM(A1:A10) or IF(cond, yes, [no]) */
    isize p = 0;
    while (p < t.len && (nsh_syn_is_upper(t.data[p]) || ascii_is_digit(t.data[p]) || t.data[p] == '_' || t.data[p] == '.')) p++;
    if (p >= 2 && p < t.len && t.data[p] == '(' && nsh_syn_is_upper(t.data[0])) return 1;
    return 0;
}

static inline void nsh_syn_push(SynSpan *out, i32 *io_n, i32 cap, isize s, isize e, SynTokKind k) {
    if (!out || !io_n || *io_n >= cap || e <= s) return;
    out[*io_n].start = (i32)s;
    out[*io_n].end = (i32)e;
    out[*io_n].kind = k;
    (*io_n)++;
}

static i32 note_sheet_tokenize_formula(Str src, SynSpan *out, i32 cap) {
    if (!src.data || src.len <= 0 || !out || cap <= 0) return 0;
    i32 n = 0;
    isize p = 0;
    while (p < src.len && n < cap) {
        u8 ch = src.data[p];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            p++;
            continue;
        }
        if (ch == '"') {
            isize s0 = p++;
            while (p < src.len) {
                if (src.data[p] == '"') {
                    p++;
                    if (p < src.len && src.data[p] == '"') {
                        p++;
                        continue;
                    }
                    break;
                }
                p++;
            }
            nsh_syn_push(out, &n, cap, s0, p, SYN_STRING);
            continue;
        }
        if (ch == '#') {
            isize s0 = p++;
            while (p < src.len && (ascii_is_alnum(src.data[p]) || src.data[p] == '/' ||
                                   src.data[p] == '_' || src.data[p] == '!' || src.data[p] == '?')) {
                p++;
                if (src.data[p - 1] == '!' || src.data[p - 1] == '?') break;
            }
            nsh_syn_push(out, &n, cap, s0, p, SYN_PREPROC);
            continue;
        }
        if (ch == '[') {
            isize s0 = p++;
            while (p < src.len && src.data[p] != ']') p++;
            if (p < src.len) p++;
            b32 is_opt = (p > s0 + 2 && src.data[s0 + 1] >= 'a' && src.data[s0 + 1] <= 'z') ? 1 : 0;
            nsh_syn_push(out, &n, cap, s0, p, is_opt ? SYN_COMMENT : SYN_TYPE);
            continue;
        }
        if (ascii_is_digit(ch) || (ch == '.' && p + 1 < src.len && ascii_is_digit(src.data[p + 1]))) {
            isize s0 = p;
            while (p < src.len && ascii_is_digit(src.data[p])) p++;
            if (p < src.len && src.data[p] == '.') {
                p++;
                while (p < src.len && ascii_is_digit(src.data[p])) p++;
            }
            if (p < src.len && (src.data[p] == 'e' || src.data[p] == 'E')) {
                isize ep = p + 1;
                if (ep < src.len && (src.data[ep] == '+' || src.data[ep] == '-')) ep++;
                if (ep < src.len && ascii_is_digit(src.data[ep])) {
                    p = ep;
                    while (p < src.len && ascii_is_digit(src.data[p])) p++;
                }
            }
            if (p < src.len && src.data[p] == '%') p++;
            nsh_syn_push(out, &n, cap, s0, p, SYN_NUMBER);
            continue;
        }
        if (ch == '$' || ascii_is_alpha(ch) || ch == '_') {
            isize ref_end = 0;
            if (nsh_syn_match_ref(src, p, &ref_end)) {
                nsh_syn_push(out, &n, cap, p, ref_end, SYN_TYPE);
                p = ref_end;
                continue;
            }
            if (ch == '$') {
                nsh_syn_push(out, &n, cap, p, p + 1, SYN_PUNCT);
                p++;
                continue;
            }
            isize s0 = p++;
            while (p < src.len && nsh_syn_is_ident_ch(src.data[p])) p++;
            Str id = str_slice(src, s0, p);
            if (p < src.len && src.data[p] == '(') {
                nsh_syn_push(out, &n, cap, s0, p, SYN_FUNC);
            } else if (p < src.len && src.data[p] == '!') {
                nsh_syn_push(out, &n, cap, s0, p + 1, SYN_TYPE);
                p++;
            } else if (str_eq_nocase(id, STR("TRUE")) || str_eq_nocase(id, STR("FALSE"))) {
                nsh_syn_push(out, &n, cap, s0, p, SYN_KEYWORD);
            } else {
                nsh_syn_push(out, &n, cap, s0, p, SYN_PLAIN);
            }
            continue;
        }
        if (ch == '=' || ch == '<' || ch == '>') {
            isize s0 = p++;
            if (p < src.len && ((ch == '<' && (src.data[p] == '=' || src.data[p] == '>')) ||
                                (ch == '>' && src.data[p] == '='))) {
                p++;
            }
            nsh_syn_push(out, &n, cap, s0, p, SYN_KEYWORD);
            continue;
        }
        if (ch == '+' || ch == '-' || ch == '*' || ch == '/' || ch == '^' || ch == '&' ||
            ch == '%' || ch == ':' || ch == '!' || ch == '(' || ch == ')' || ch == ',' || ch == ';') {
            nsh_syn_push(out, &n, cap, p, p + 1, SYN_PUNCT);
            p++;
            continue;
        }
        p++;
    }
    return n;
}

static i32 note_sheet_draw_syn_text_deco(SwCanvas *c, const ThemePalette *th, OS_FontStyle font,
                                         i32 fpx, i32 x, i32 y, Str s, Color fallback, TextDeco deco) {
    if (!c || !th || !s.data || s.len <= 0) return x;
    SynSpan spans[NSH_SYN_MAX_SPANS];
    i32 scnt = note_sheet_tokenize_formula(s, spans, NSH_SYN_MAX_SPANS);
    if (scnt <= 0) return x + draw_text_deco(c, font, fpx, x, y, s, fallback, deco);

    i32 pen_26_6 = x * (1 << OS_FONT_ADV_SHIFT);
    u32 prev_cp = 0u;
    isize cur = 0;
    for (i32 i = 0; i <= scnt; ++i) {
        isize seg_s = (i < scnt) ? (isize)spans[i].start : s.len;
        if (seg_s > cur) {
            (void)draw_text_pen_26_6(c, font, fpx, &pen_26_6, &prev_cp, y,
                                     str_slice(s, cur, seg_s), fallback, deco, 0, 0u);
        }
        if (i < scnt) {
            isize se = isize_clamp(seg_s, (isize)spans[i].end, s.len);
            if (se > seg_s) {
                SynTokKind k = spans[i].kind;
                Color col = (k != SYN_PLAIN && k < SYN_KIND_COUNT) ? th->syn[k] : fallback;
                (void)draw_text_pen_26_6(c, font, fpx, &pen_26_6, &prev_cp, y,
                                         str_slice(s, seg_s, se), col, deco, 0, 0u);
            }
            cur = se;
        }
    }
    return (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
}

static inline i32 note_sheet_draw_syn_text(SwCanvas *c, const ThemePalette *th, OS_FontStyle font,
                                           i32 fpx, i32 x, i32 y, Str s, Color fallback) {
    return note_sheet_draw_syn_text_deco(c, th, font, fpx, x, y, s, fallback, DECO_NONE);
}
