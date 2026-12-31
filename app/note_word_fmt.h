#pragma once

/*
 * app/note_word_fmt.h — Classic Word Processing Mode Toggles & Undoable Formatting Commands (Pure C11).
 *
 * Included by app/note_views.c (via app/note_views_dock.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

enum {
    WORD_FMT_BOLD         = 1u << 0,
    WORD_FMT_ITALIC       = 1u << 1,
    WORD_FMT_UNDERLINE    = 1u << 2,
    WORD_FMT_STRIKE       = 1u << 3,
    WORD_FMT_HIGHLIGHT    = 1u << 4,
    WORD_FMT_CODE         = 1u << 5,
    WORD_FMT_H1           = 1u << 6,
    WORD_FMT_H2           = 1u << 7,
    WORD_FMT_H3           = 1u << 8,
    WORD_FMT_NORMAL       = 1u << 9,
    WORD_FMT_ALIGN_LEFT   = 1u << 10,
    WORD_FMT_ALIGN_CENTER = 1u << 11,
    WORD_FMT_ALIGN_RIGHT  = 1u << 12,
    WORD_FMT_ALIGN_JUST   = 1u << 13,
    WORD_FMT_BULLET       = 1u << 14,
    WORD_FMT_NUMBERED     = 1u << 15,
    WORD_FMT_CHECKBOX     = 1u << 16,
    WORD_FMT_QUOTE        = 1u << 17,
};

enum {
    WFMT_MAX_SEL_BYTES  = 256 * 1024,
    WFMT_EXTRA_CAP      = 64,
    WFMT_ALIGN_SCAN_MAX = 16,
    WFMT_MAX_HEAD_IND   = 3,
    WFMT_MAX_HEAD_LVL   = 6,
    WFMT_MAX_ORD_DIGS   = 6,
    WFMT_CHK_LEN        = 3,
    WFMT_DELIM_BUF_CAP  = 16,
    WFMT_H3_LVL         = 3,
    WFMT_ALIGN_NONE     = 0,
    WFMT_ALIGN_CENTER_V = 1,
    WFMT_ALIGN_RIGHT_V  = 2,
    WFMT_ALIGN_JUST_V   = 3,
    WFMT_ALIGN_LEFT_V   = 4,
    WFMT_DIR_CMT_OPEN   = 4,
    WFMT_DIR_CMT_CLOSE  = 3,
};

static const f32 WFMT_DEF_MARGIN_IN = 1.0f;

static inline Str word_fmt_eol_str(const NoteDoc *doc) {
    if (!doc) return STR("\n");
    if (doc->eol == NOTE_EOL_CRLF) return STR("\r\n");
    if (doc->eol == NOTE_EOL_CR) return STR("\r");
    return STR("\n");
}

static b32 word_fmt_replace_range(NoteTab *tab, i64 lo, i64 hi, Str repl,
                                  i64 new_cur, i64 new_anc, b32 new_sel, f64 now_sec) {
    if (!tab) return 0;
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = (hi != lo) ? 1 : 0;
    b32 ok = doc_insert_text(&tab->doc, repl, now_sec, 0);
    if (ok) {
        tab->doc.cursor = i64_clamp(0, new_cur, tab->doc.total_bytes);
        tab->doc.sel_anchor = i64_clamp(0, new_anc, tab->doc.total_bytes);
        tab->doc.has_sel = (new_sel && tab->doc.cursor != tab->doc.sel_anchor) ? 1 : 0;
        if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) {
            tab->scratch_dirty_since = now_sec;
        }
    }
    return ok;
}

static i32 word_fmt_parse_align_line(Str line) {
    Str t = str_trim(line);
    if (t.len < WFMT_DIR_CMT_OPEN + WFMT_DIR_CMT_CLOSE) return WFMT_ALIGN_NONE;
    if (!str_starts_with(t, STR("<!--")) || !str_ends_with(t, STR("-->"))) return WFMT_ALIGN_NONE;
    Str inner = str_trim(str_slice(t, WFMT_DIR_CMT_OPEN, t.len - WFMT_DIR_CMT_CLOSE));
    if (str_eq_nocase(inner, STR("align:center"))) return WFMT_ALIGN_CENTER_V;
    if (str_eq_nocase(inner, STR("align:right"))) return WFMT_ALIGN_RIGHT_V;
    if (str_eq_nocase(inner, STR("align:justify"))) return WFMT_ALIGN_JUST_V;
    if (str_eq_nocase(inner, STR("align:left"))) return WFMT_ALIGN_LEFT_V;
    return WFMT_ALIGN_NONE;
}

static b32 word_fmt_is_pagebreak_line(Str line) {
    Str t = str_trim(line);
    if (t.len < WFMT_DIR_CMT_OPEN + WFMT_DIR_CMT_CLOSE) return 0;
    if (!str_starts_with(t, STR("<!--")) || !str_ends_with(t, STR("-->"))) return 0;
    Str inner = str_trim(str_slice(t, WFMT_DIR_CMT_OPEN, t.len - WFMT_DIR_CMT_CLOSE));
    return str_eq_nocase(inner, STR("pagebreak"));
}

static b32 word_fmt_is_blank_line(Str line) {
    return str_trim(line).len == 0;
}

static i32 word_fmt_find_para_align(const NoteDoc *doc, i64 cur_ln, u8 *lbuf,
                                    i64 *out_para_top, i64 *out_dir_line) {
    if (out_para_top) *out_para_top = cur_ln;
    if (out_dir_line) *out_dir_line = IDX_NONE;
    if (!doc || cur_ln < 0) return WFMT_ALIGN_NONE;

    i64 cur_len = doc_read_line(doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    i32 cur_al = word_fmt_parse_align_line(str_make(lbuf, (isize)cur_len));
    if (cur_al != WFMT_ALIGN_NONE) {
        if (out_dir_line) *out_dir_line = cur_ln;
        if (out_para_top) *out_para_top = cur_ln;
        return cur_al;
    }

    i64 top = cur_ln;
    for (i32 step = 0; step < WFMT_ALIGN_SCAN_MAX && top > 0; ++step) {
        i64 pl = doc_read_line(doc, top - 1, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str ps = str_make(lbuf, (isize)pl);
        i32 pal = word_fmt_parse_align_line(ps);
        if (pal != WFMT_ALIGN_NONE) {
            if (out_para_top) *out_para_top = top;
            if (out_dir_line) *out_dir_line = top - 1;
            return pal;
        }
        if (word_fmt_is_blank_line(ps) || word_fmt_is_pagebreak_line(ps)) break;
        top--;
    }
    if (out_para_top) *out_para_top = top;
    return WFMT_ALIGN_NONE;
}

static b32 word_fmt_pos_in_tag_pair(Str line, isize pos, Str open, Str close) {
    if (line.len < open.len + close.len) return 0;
    b32 is_single_star = (open.len == 1 && open.data[0] == '*' && close.len == 1 && close.data[0] == '*');
    isize p = 0;
    b32 in_span = 0;
    isize span_s = 0;
    while (p < line.len) {
        if (line.data[p] == '\\' && p + 1 < line.len) {
            p += 2;
            continue;
        }
        if (!in_span) {
            if (p + open.len <= line.len && str_eq_nocase(str_slice(line, p, p + open.len), open)) {
                if (is_single_star && p + 1 < line.len && line.data[p + 1] == '*') {
                    p += 2;
                    continue;
                }
                in_span = 1;
                span_s = p;
                p += open.len;
                continue;
            }
        } else {
            if (p + close.len <= line.len && str_eq_nocase(str_slice(line, p, p + close.len), close)) {
                if (is_single_star && p + 1 < line.len && line.data[p + 1] == '*') {
                    p += 2;
                    continue;
                }
                isize span_e = p + close.len;
                if (pos >= span_s && pos <= span_e) return 1;
                in_span = 0;
                p = span_e;
                continue;
            }
        }
        p++;
    }
    return 0;
}

static i32 word_fmt_detect_block(Str line, isize *out_ind_end, isize *out_pfx_end, i32 *out_hlvl) {
    isize ind = 0;
    while (ind < line.len && (line.data[ind] == ' ' || line.data[ind] == '\t')) ind++;
    if (out_ind_end) *out_ind_end = ind;
    if (out_pfx_end) *out_pfx_end = ind;
    if (out_hlvl) *out_hlvl = 0;
    if (ind >= line.len) return 0;

    if (ind <= WFMT_MAX_HEAD_IND && line.data[ind] == '#') {
        isize hp = ind;
        while (hp < line.len && line.data[hp] == '#' && hp - ind < WFMT_MAX_HEAD_LVL) hp++;
        i32 lvl = (i32)(hp - ind);
        if (lvl > 0 && (hp == line.len || line.data[hp] == ' ' || line.data[hp] == '\t')) {
            while (hp < line.len && (line.data[hp] == ' ' || line.data[hp] == '\t')) hp++;
            if (out_ind_end) *out_ind_end = 0;
            if (out_pfx_end) *out_pfx_end = hp;
            if (out_hlvl) *out_hlvl = lvl;
            return WORD_FMT_H1;
        }
    }
    if (line.data[ind] == '>') {
        isize qp = ind + 1;
        if (qp < line.len && line.data[qp] == ' ') qp++;
        if (out_pfx_end) *out_pfx_end = qp;
        return WORD_FMT_QUOTE;
    }
    if (ind + 1 < line.len && (line.data[ind] == '-' || line.data[ind] == '*' || line.data[ind] == '+') &&
        (line.data[ind + 1] == ' ' || line.data[ind + 1] == '\t')) {
        isize ap = ind + 2;
        if (ap + WFMT_CHK_LEN <= line.len && line.data[ap] == '[' && line.data[ap + 2] == ']' &&
            (line.data[ap + 1] == ' ' || line.data[ap + 1] == 'x' || line.data[ap + 1] == 'X')) {
            isize cp = ap + WFMT_CHK_LEN;
            if (cp < line.len && (line.data[cp] == ' ' || line.data[cp] == '\t')) cp++;
            if (out_pfx_end) *out_pfx_end = cp;
            return WORD_FMT_CHECKBOX;
        }
        if (out_pfx_end) *out_pfx_end = ap;
        return WORD_FMT_BULLET;
    }
    if (ascii_is_digit(line.data[ind])) {
        isize dp = ind;
        while (dp < line.len && ascii_is_digit(line.data[dp]) && dp - ind < WFMT_MAX_ORD_DIGS) dp++;
        if (dp > ind && dp + 1 < line.len && (line.data[dp] == '.' || line.data[dp] == ')') &&
            (line.data[dp + 1] == ' ' || line.data[dp + 1] == '\t')) {
            if (out_pfx_end) *out_pfx_end = dp + 2;
            return WORD_FMT_NUMBERED;
        }
    }
    return 0;
}

static void note_word_active_fmt_state(const NoteTab *tab, u32 *out_flags) {
    if (!out_flags) return;
    *out_flags = 0u;
    if (!tab || tab->is_diff || tab->doc.is_binary) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    Str line = str_make(lbuf, (isize)lread);
    isize rel = (isize)i64_clamp(0, tab->doc.cursor - lstart, lread);

    u32 fl = 0u;
    i32 hlvl = 0;
    i32 blk = word_fmt_detect_block(line, 0, 0, &hlvl);
    if (blk == WORD_FMT_H1) {
        if (hlvl == 1) fl |= WORD_FMT_H1;
        else if (hlvl == 2) fl |= WORD_FMT_H2;
        else if (hlvl == WFMT_H3_LVL) fl |= WORD_FMT_H3;
    } else {
        fl |= WORD_FMT_NORMAL;
        if (blk != 0) fl |= (u32)blk;
    }

    if (word_fmt_pos_in_tag_pair(line, rel, STR("**"), STR("**"))) fl |= WORD_FMT_BOLD;
    if (word_fmt_pos_in_tag_pair(line, rel, STR("*"), STR("*"))) fl |= WORD_FMT_ITALIC;
    if (word_fmt_pos_in_tag_pair(line, rel, STR("<u>"), STR("</u>"))) fl |= WORD_FMT_UNDERLINE;
    if (word_fmt_pos_in_tag_pair(line, rel, STR("~~"), STR("~~"))) fl |= WORD_FMT_STRIKE;
    if (word_fmt_pos_in_tag_pair(line, rel, STR("=="), STR("=="))) fl |= WORD_FMT_HIGHLIGHT;
    if (word_fmt_pos_in_tag_pair(line, rel, STR("`"), STR("`"))) fl |= WORD_FMT_CODE;

    i32 al = word_fmt_find_para_align(&tab->doc, cur_ln, lbuf, 0, 0);
    if (al == WFMT_ALIGN_CENTER_V) fl |= WORD_FMT_ALIGN_CENTER;
    else if (al == WFMT_ALIGN_RIGHT_V) fl |= WORD_FMT_ALIGN_RIGHT;
    else if (al == WFMT_ALIGN_JUST_V) fl |= WORD_FMT_ALIGN_JUST;
    else fl |= WORD_FMT_ALIGN_LEFT;

    scratch_end(scratch);
    *out_flags = fl;
}

static b32 word_fmt_toggle_inline(NoteTab *tab, Str open, Str close, f64 now_sec) {
    i64 lo = 0;
    i64 hi = 0;
    b32 has_sel = doc_sel_range(&tab->doc, &lo, &hi);
    if (!has_sel) {
        i64 cur = tab->doc.cursor;
        if (cur >= (i64)open.len && cur + (i64)close.len <= tab->doc.total_bytes) {
            u8 b_pre[WFMT_DELIM_BUF_CAP];
            u8 b_post[WFMT_DELIM_BUF_CAP];
            doc_read_bytes(&tab->doc, cur - (i64)open.len, b_pre, (i64)open.len);
            doc_read_bytes(&tab->doc, cur, b_post, (i64)close.len);
            if (str_eq_nocase(str_make(b_pre, open.len), open) &&
                str_eq_nocase(str_make(b_post, close.len), close)) {
                return word_fmt_replace_range(tab, cur - (i64)open.len, cur + (i64)close.len,
                                              STR_EMPTY, cur - (i64)open.len, cur - (i64)open.len, 0, now_sec);
            }
        }
        u8 pair[WFMT_EXTRA_CAP];
        isize plen = open.len + close.len;
        if (plen > WFMT_EXTRA_CAP) return 0;
        mem_copy(pair, open.data, (usize)open.len);
        mem_copy(pair + open.len, close.data, (usize)close.len);
        return word_fmt_replace_range(tab, cur, cur, str_make(pair, plen),
                                      cur + (i64)open.len, cur + (i64)open.len, 0, now_sec);
    }

    i64 sel_len = hi - lo;
    if (sel_len <= 0 || sel_len > (i64)WFMT_MAX_SEL_BYTES) return 0;

    u8 *sbuf = (u8 *)os_mem_alloc((usize)sel_len);
    u8 *obuf = (u8 *)os_mem_alloc((usize)(sel_len + WFMT_EXTRA_CAP));
    if (!sbuf || !obuf) {
        os_mem_free(sbuf);
        os_mem_free(obuf);
        return 0;
    }

    i64 got = doc_read_bytes(&tab->doc, lo, sbuf, sel_len);
    Str sel = str_make(sbuf, (isize)got);
    b32 ok = 0;

    if (sel.len >= open.len + close.len &&
        str_starts_with_nocase(sel, open) && str_ends_with_nocase(sel, close)) {
        Str inner = str_slice(sel, open.len, sel.len - close.len);
        ok = word_fmt_replace_range(tab, lo, hi, inner, lo + (i64)inner.len, lo, 1, now_sec);
    } else {
        b32 wrapped_out = 0;
        if (lo >= (i64)open.len && hi + (i64)close.len <= tab->doc.total_bytes) {
            u8 b_pre[WFMT_DELIM_BUF_CAP];
            u8 b_post[WFMT_DELIM_BUF_CAP];
            doc_read_bytes(&tab->doc, lo - (i64)open.len, b_pre, (i64)open.len);
            doc_read_bytes(&tab->doc, hi, b_post, (i64)close.len);
            if (str_eq_nocase(str_make(b_pre, open.len), open) &&
                str_eq_nocase(str_make(b_post, close.len), close)) {
                wrapped_out = 1;
                if (open.len == 1 && open.data[0] == '*' && lo >= 2 && hi + 2 <= tab->doc.total_bytes) {
                    u8 prev2 = doc_byte_at(&tab->doc, lo - 2);
                    u8 next2 = doc_byte_at(&tab->doc, hi + 1);
                    if (prev2 == '*' && next2 == '*') {
                        b32 has_triple = (lo >= WFMT_H3_LVL && doc_byte_at(&tab->doc, lo - WFMT_H3_LVL) == '*');
                        if (!has_triple) wrapped_out = 0;
                    }
                }
            }
        }
        if (wrapped_out) {
            i64 nlo = lo - (i64)open.len;
            ok = word_fmt_replace_range(tab, nlo, hi + (i64)close.len, sel,
                                        nlo + (i64)sel.len, nlo, 1, now_sec);
        } else {
            mem_copy(obuf, open.data, (usize)open.len);
            mem_copy(obuf + open.len, sel.data, (usize)sel.len);
            mem_copy(obuf + open.len + sel.len, close.data, (usize)close.len);
            isize olen = open.len + sel.len + close.len;
            i64 inner_lo = lo + (i64)open.len;
            ok = word_fmt_replace_range(tab, lo, hi, str_make(obuf, olen),
                                        inner_lo + (i64)sel.len, inner_lo, 1, now_sec);
        }
    }

    os_mem_free(obuf);
    os_mem_free(sbuf);
    return ok;
}

static b32 word_fmt_apply_block(NoteTab *tab, NoteWordFmtCmd cmd, f64 now_sec) {
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    Str line = str_make(lbuf, (isize)lread);

    isize ind_end = 0;
    isize pfx_end = 0;
    i32 cur_hlvl = 0;
    i32 cur_blk = word_fmt_detect_block(line, &ind_end, &pfx_end, &cur_hlvl);
    i64 orig_cur = tab->doc.cursor;

    Str target = STR_EMPTY;
    i64 rep_lo = lstart + (i64)ind_end;
    i64 rep_hi = lstart + (i64)pfx_end;

    if (cmd == NOTE_WFMT_H1 || cmd == NOTE_WFMT_H2 || cmd == NOTE_WFMT_H3 || cmd == NOTE_WFMT_NORMAL) {
        rep_lo = lstart;
        if (cur_blk != WORD_FMT_H1) rep_hi = lstart;
        i32 want_lvl = (cmd == NOTE_WFMT_H1) ? 1 : ((cmd == NOTE_WFMT_H2) ? 2 : ((cmd == NOTE_WFMT_H3) ? WFMT_H3_LVL : 0));
        if (want_lvl > 0 && !(cur_blk == WORD_FMT_H1 && cur_hlvl == want_lvl)) {
            if (want_lvl == 1) target = STR("# ");
            else if (want_lvl == 2) target = STR("## ");
            else target = STR("### ");
        }
    } else if (cmd == NOTE_WFMT_BULLET) {
        if (cur_blk != WORD_FMT_BULLET) target = STR("- ");
    } else if (cmd == NOTE_WFMT_NUMBERED) {
        if (cur_blk != WORD_FMT_NUMBERED) target = STR("1. ");
    } else if (cmd == NOTE_WFMT_CHECKBOX) {
        if (cur_blk != WORD_FMT_CHECKBOX) target = STR("- [ ] ");
    } else if (cmd == NOTE_WFMT_QUOTE) {
        if (cur_blk != WORD_FMT_QUOTE) target = STR("> ");
    }

    b32 ok = 0;
    if (rep_hi > rep_lo || target.len > 0) {
        i64 delta = (i64)target.len - (rep_hi - rep_lo);
        i64 new_cur = (orig_cur >= rep_hi) ? (orig_cur + delta) : (rep_lo + (i64)target.len);
        ok = word_fmt_replace_range(tab, rep_lo, rep_hi, target, new_cur, new_cur, 0, now_sec);
    }
    scratch_end(scratch);
    return ok;
}

static b32 word_fmt_apply_align(NoteTab *tab, NoteWordFmtCmd cmd, f64 now_sec) {
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 para_top = cur_ln;
    i64 dir_ln = IDX_NONE;
    (void)word_fmt_find_para_align(&tab->doc, cur_ln, lbuf, &para_top, &dir_ln);

    Str dir_str = STR_EMPTY;
    if (cmd == NOTE_WFMT_ALIGN_CENTER) dir_str = STR("<!-- align:center -->");
    else if (cmd == NOTE_WFMT_ALIGN_RIGHT) dir_str = STR("<!-- align:right -->");
    else if (cmd == NOTE_WFMT_ALIGN_JUST) dir_str = STR("<!-- align:justify -->");

    i64 orig_cur = tab->doc.cursor;
    b32 ok = 0;
    if (dir_ln >= 0) {
        i64 ds = 0;
        i64 de = 0;
        i64 dn = 0;
        doc_line_bounds(&tab->doc, dir_ln, &ds, &de, &dn);
        if (dir_str.len == 0) {
            i64 del_len = dn - ds;
            i64 new_cur = (orig_cur >= dn) ? (orig_cur - del_len) : ds;
            ok = word_fmt_replace_range(tab, ds, dn, STR_EMPTY, new_cur, new_cur, 0, now_sec);
        } else {
            i64 delta = (i64)dir_str.len - (de - ds);
            i64 new_cur = (orig_cur >= de) ? (orig_cur + delta) : (ds + (i64)dir_str.len);
            ok = word_fmt_replace_range(tab, ds, de, dir_str, new_cur, new_cur, 0, now_sec);
        }
    } else if (dir_str.len > 0) {
        i64 ps = doc_offset_from_line(&tab->doc, para_top);
        Str eol = word_fmt_eol_str(&tab->doc);
        u8 ins[WFMT_EXTRA_CAP];
        mem_copy(ins, dir_str.data, (usize)dir_str.len);
        mem_copy(ins + dir_str.len, eol.data, (usize)eol.len);
        isize ilen = dir_str.len + eol.len;
        i64 new_cur = orig_cur + (i64)ilen;
        ok = word_fmt_replace_range(tab, ps, ps, str_make(ins, ilen), new_cur, new_cur, 0, now_sec);
    }

    scratch_end(scratch);
    return ok;
}

void note_word_toggle_mode(NoteApp *app) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return;
    tab->word_mode = !tab->word_mode;
    if (tab->word_mode) {
        tab->md_wysiwyg = 1;
        if (tab->lang == SYN_LANG_PLAIN) tab->lang = SYN_LANG_MARKDOWN;
        if (tab->word_margin_l_in <= 0.0f) tab->word_margin_l_in = WFMT_DEF_MARGIN_IN;
        if (tab->word_margin_r_in <= 0.0f) tab->word_margin_r_in = WFMT_DEF_MARGIN_IN;
        note_app_set_status(app, "Word Processing Mode ON");
    } else {
        note_app_set_status(app, "Word Processing Mode OFF");
    }
    tab->max_scroll_valid = 0;
    app->fast_paint.valid = 0;
    note_app_refresh_tab_meta(app, tab);
}

void note_word_toggle_page_layout(NoteApp *app) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return;
    if (!tab->word_mode) {
        note_word_toggle_mode(app);
        tab->word_page_layout = 1;
    } else {
        tab->word_page_layout = !tab->word_page_layout;
    }
    tab->max_scroll_valid = 0;
    app->fast_paint.valid = 0;
    note_app_set_status(app, tab->word_page_layout ? "Page Layout View ON" : "Page Layout View OFF");
}

void note_word_toggle_reveal_codes(NoteApp *app) {
    if (!app) return;
    app->show_reveal_codes = !app->show_reveal_codes;
    if (app->show_reveal_codes) {
        app->show_search_panel = 0;
        if (app->focus == FOCUS_SEARCH_PANEL) app->focus = FOCUS_EDITOR;
    }
    app->fast_paint.valid = 0;
    note_app_set_status(app, app->show_reveal_codes ? "Reveal Codes ON" : "Reveal Codes OFF");
}

void note_word_toggle_outline(NoteApp *app) {
    if (!app) return;
    app->show_outline = !app->show_outline;
    app->fast_paint.valid = 0;
    note_app_set_status(app, app->show_outline ? "Document Map ON" : "Document Map OFF");
}

b32 note_word_exec_fmt(NoteApp *app, NoteWordFmtCmd cmd, f64 now_sec) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;

    b32 ok = 0;
    if (cmd == NOTE_WFMT_BOLD) ok = word_fmt_toggle_inline(tab, STR("**"), STR("**"), now_sec);
    else if (cmd == NOTE_WFMT_ITALIC) ok = word_fmt_toggle_inline(tab, STR("*"), STR("*"), now_sec);
    else if (cmd == NOTE_WFMT_UNDERLINE) ok = word_fmt_toggle_inline(tab, STR("<u>"), STR("</u>"), now_sec);
    else if (cmd == NOTE_WFMT_STRIKE) ok = word_fmt_toggle_inline(tab, STR("~~"), STR("~~"), now_sec);
    else if (cmd == NOTE_WFMT_HIGHLIGHT) ok = word_fmt_toggle_inline(tab, STR("=="), STR("=="), now_sec);
    else if (cmd == NOTE_WFMT_CODE) ok = word_fmt_toggle_inline(tab, STR("`"), STR("`"), now_sec);
    else if (cmd == NOTE_WFMT_H1 || cmd == NOTE_WFMT_H2 || cmd == NOTE_WFMT_H3 ||
             cmd == NOTE_WFMT_NORMAL || cmd == NOTE_WFMT_BULLET || cmd == NOTE_WFMT_NUMBERED ||
             cmd == NOTE_WFMT_CHECKBOX || cmd == NOTE_WFMT_QUOTE) {
        ok = word_fmt_apply_block(tab, cmd, now_sec);
    } else if (cmd == NOTE_WFMT_ALIGN_LEFT || cmd == NOTE_WFMT_ALIGN_CENTER ||
               cmd == NOTE_WFMT_ALIGN_RIGHT || cmd == NOTE_WFMT_ALIGN_JUST) {
        ok = word_fmt_apply_align(tab, cmd, now_sec);
    } else if (cmd == NOTE_WFMT_PAGE_BREAK) {
        Str eol = word_fmt_eol_str(&tab->doc);
        Str tag = STR("<!-- pagebreak -->");
        u8 ins[WFMT_EXTRA_CAP];
        isize p = 0;
        mem_copy(ins + p, eol.data, (usize)eol.len);
        p += eol.len;
        mem_copy(ins + p, tag.data, (usize)tag.len);
        p += tag.len;
        mem_copy(ins + p, eol.data, (usize)eol.len);
        p += eol.len;
        i64 lo = 0;
        i64 hi = 0;
        (void)doc_sel_range(&tab->doc, &lo, &hi);
        ok = word_fmt_replace_range(tab, lo, hi, str_make(ins, p), lo + (i64)p, lo + (i64)p, 0, now_sec);
    }

    if (ok) {
        tab->max_scroll_valid = 0;
        app->fast_paint.valid = 0;
        note_app_ensure_cursor_visible(app, tab);
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
    }
    return ok;
}
