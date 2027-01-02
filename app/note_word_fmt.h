#pragma once

/*
 * app/note_word_fmt.h — Classic Word Processing Mode Toggles & Undoable Formatting Commands (Pure C11).
 *
 * Included by app/note_views.c (via app/note_views_dock.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_word_shared.h"

enum {
    WFMT_MAX_SEL_BYTES  = 256 * 1024, WFMT_MAX_BLK_LINES  = 4096, WFMT_MAX_BLK_BYTES = 512 * 1024,
    WFMT_EXTRA_CAP      = 64,         WFMT_NUM_PFX_CAP    = 16,   WFMT_ALIGN_SCAN_MAX = 16,
    WFMT_DELIM_BUF_CAP  = 16,         WFMT_H3_LVL         = WSH_H3_LVL,
    WFMT_ALIGN_NONE     = 0,          WFMT_ALIGN_CENTER_V = 1,    WFMT_ALIGN_RIGHT_V = 2,
    WFMT_ALIGN_JUST_V   = 3,          WFMT_ALIGN_LEFT_V   = 4,
    WFMT_DIR_CMT_OPEN   = 4,          WFMT_DIR_CMT_CLOSE  = 3,    WFMT_PRE_STATE_CAP = 64,
};

typedef struct { u64 tab_uid; b32 valid, md_wysiwyg, word_page_layout, prev_lang_manual, word_forced_md; SynLang lang; } WordPreModeState;
static WordPreModeState g_word_pre_state[WFMT_PRE_STATE_CAP];
static i32 g_word_pre_state_next = 0;

static WordPreModeState *word_fmt_pre_state_slot(u64 uid, b32 create) {
    WordPreModeState *empty = 0;
    for (i32 i = 0; i < WFMT_PRE_STATE_CAP; ++i) {
        if (g_word_pre_state[i].valid && g_word_pre_state[i].tab_uid == uid) return &g_word_pre_state[i];
        if (!empty && !g_word_pre_state[i].valid) empty = &g_word_pre_state[i];
    }
    if (!create) return 0;
    WordPreModeState *dst = empty ? empty : &g_word_pre_state[g_word_pre_state_next++ % WFMT_PRE_STATE_CAP];
    mem_zero(dst, sizeof(*dst));
    dst->tab_uid = uid;
    dst->valid = 1;
    return dst;
}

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
    b32 ok = doc_replace_range(&tab->doc, lo, hi, repl, new_cur, new_anc, new_sel, now_sec);
    if (ok && tab->is_scratch && tab->scratch_dirty_since <= 0.0) {
        tab->scratch_dirty_since = now_sec;
    }
    return ok;
}

static Str word_fmt_unwrap_comment(Str line) {
    Str t = str_trim(line);
    if (t.len < WFMT_DIR_CMT_OPEN + WFMT_DIR_CMT_CLOSE ||
        !str_starts_with(t, STR("<!--")) || !str_ends_with(t, STR("-->"))) {
        return STR_EMPTY;
    }
    return str_trim(str_slice(t, WFMT_DIR_CMT_OPEN, t.len - WFMT_DIR_CMT_CLOSE));
}

static i32 word_fmt_parse_align_line(Str line) {
    Str inner = word_fmt_unwrap_comment(line);
    if (inner.len <= 0) return WFMT_ALIGN_NONE;
    if (str_eq_nocase(inner, STR("align:center"))) return WFMT_ALIGN_CENTER_V;
    if (str_eq_nocase(inner, STR("align:right"))) return WFMT_ALIGN_RIGHT_V;
    if (str_eq_nocase(inner, STR("align:justify"))) return WFMT_ALIGN_JUST_V;
    if (str_eq_nocase(inner, STR("align:left"))) return WFMT_ALIGN_LEFT_V;
    return WFMT_ALIGN_NONE;
}

static b32 word_fmt_is_pagebreak_line(Str line) {
    Str inner = word_fmt_unwrap_comment(line);
    return (inner.len > 0 && str_eq_nocase(inner, STR("pagebreak"))) ? 1 : 0;
}

static void word_fmt_append_wrapped(u8 *dst, isize *io_p, Str open, Str body, Str close) {
    isize p = *io_p;
    if (open.len > 0) {
        mem_copy(dst + p, open.data, (usize)open.len);
        p += open.len;
    }
    if (body.len > 0) {
        mem_copy(dst + p, body.data, (usize)body.len);
        p += body.len;
    }
    if (close.len > 0) {
        mem_copy(dst + p, close.data, (usize)close.len);
        p += close.len;
    }
    *io_p = p;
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

static b32 word_fmt_detect_checkbox_prefix(Str line, isize ind_end, isize *out_pfx_end) {
    if (!line.data || ind_end < 0 || ind_end >= line.len) return 0;
    isize p = ind_end;
    u8 ch = line.data[p];
    if (ch == '-' || ch == '*' || ch == '+') {
        if (p + 1 >= line.len) return 0;
        u8 nx = line.data[p + 1];
        if (nx != ' ' && nx != '\t' && nx != '[') return 0;
        p++;
    } else if (ascii_is_digit(ch)) {
        isize d0 = p;
        while (p < line.len && ascii_is_digit(line.data[p]) && p - d0 < WSH_MAX_ORD_DIGS) p++;
        if (p <= d0 || p + 1 >= line.len || (line.data[p] != '.' && line.data[p] != ')') ||
            (line.data[p + 1] != ' ' && line.data[p + 1] != '\t')) {
            return 0;
        }
        p++;
    }
    while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
    if (p + WSH_CHK_LEN > line.len || line.data[p] != '[' || line.data[p + 2] != ']') return 0;
    u8 mk = line.data[p + 1];
    if (mk != ' ' && mk != 'x' && mk != 'X') return 0;
    isize end = p + WSH_CHK_LEN;
    if (end < line.len && (line.data[end] == '(' || line.data[end] == '[')) return 0;
    if (end < line.len && (line.data[end] == ' ' || line.data[end] == '\t')) end++;
    if (out_pfx_end) *out_pfx_end = end;
    return 1;
}

static inline b32 word_fmt_is_wysiwyg(const NoteTab *tab) {
    return (tab && (tab->word_mode || (tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg))) ? 1 : 0;
}

static inline b32 word_fmt_pending_valid(const NoteTab *tab) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    return (ext && ext->pending_fmt_active && !tab->doc.has_sel &&
            ext->pending_fmt_cursor == tab->doc.cursor &&
            ext->pending_fmt_gen == tab->doc.edit_gen) ? 1 : 0;
}

static inline void word_fmt_clear_pending(NoteTab *tab) {
    NoteTabV3Ext *ext = tab ? (NoteTabV3Ext *)tab->v3_ext : 0;
    if (ext) ext->pending_fmt_active = 0;
}

static inline u32 word_fmt_cmd_inline_bit(NoteWordFmtCmd cmd) {
    if (cmd == NOTE_WFMT_BOLD) return WORD_FMT_BOLD;
    if (cmd == NOTE_WFMT_ITALIC) return WORD_FMT_ITALIC;
    if (cmd == NOTE_WFMT_UNDERLINE) return WORD_FMT_UNDERLINE;
    if (cmd == NOTE_WFMT_STRIKE) return WORD_FMT_STRIKE;
    if (cmd == NOTE_WFMT_HIGHLIGHT) return WORD_FMT_HIGHLIGHT;
    if (cmd == NOTE_WFMT_CODE) return WORD_FMT_CODE;
    return 0u;
}

static inline b32 word_fmt_is_word_byte(u8 ch) {
    return (ascii_is_alnum(ch) || ch == '_') ? 1 : 0;
}

typedef struct { u32 bit; const char *open; const char *close; } WordFmtDelim;
static const WordFmtDelim kWordFmtDelims[] = {
    { WORD_FMT_UNDERLINE, "<u>", "</u>" },
    { WORD_FMT_HIGHLIGHT, "==",  "==" },
    { WORD_FMT_STRIKE,    "~~",  "~~" },
    { WORD_FMT_BOLD,      "**",  "**" },
    { WORD_FMT_ITALIC,    "*",   "*" },
    { WORD_FMT_CODE,      "`",   "`" },
};

static void word_fmt_build_delims(u32 flags, u8 *obuf, isize *out_olen, u8 *cbuf, isize *out_clen) {
    isize ol = 0;
    isize cl = 0;
    for (isize i = 0; i < countof(kWordFmtDelims); ++i) {
        if (!(flags & kWordFmtDelims[i].bit)) continue;
        Str o = str_from_cstr(kWordFmtDelims[i].open);
        mem_copy(obuf + ol, o.data, (usize)o.len);
        ol += o.len;
    }
    for (isize i = countof(kWordFmtDelims) - 1; i >= 0; --i) {
        if (!(flags & kWordFmtDelims[i].bit)) continue;
        Str cl_s = str_from_cstr(kWordFmtDelims[i].close);
        mem_copy(cbuf + cl, cl_s.data, (usize)cl_s.len);
        cl += cl_s.len;
    }
    *out_olen = ol;
    *out_clen = cl;
}

static b32 note_word_try_insert_pending_fmt(NoteApp *app, NoteTab *tab, Str typed, f64 now_sec) {
    if (!app || !tab || typed.len <= 0 || !word_fmt_is_wysiwyg(tab) || !word_fmt_pending_valid(tab)) return 0;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (!ext) return 0;
    u32 want = ext->pending_fmt_flags & WORD_FMT_INLINE_MASK;
    ext->pending_fmt_active = 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u32 cur_fl = note_word_detect_cursor_fmt(tab, lbuf, 0, 0) & WORD_FMT_INLINE_MASK;
    if (want == cur_fl) {
        scratch_end(scratch);
        return 0;
    }

    i64 cur = tab->doc.cursor;
    u32 rem = cur_fl & ~want;
    u32 add = want & ~cur_fl;

    i64 rep_lo = cur;
    i64 rep_hi = cur;
    u8 pre_buf[WFMT_EXTRA_CAP];
    u8 post_buf[WFMT_EXTRA_CAP];
    isize pre_len = 0;
    isize post_len = 0;
    if (rem != 0u) {
        i64 lstart = 0;
        i64 cur_ln = doc_line_from_offset(&tab->doc, cur);
        i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        Str line = str_make(lbuf, (isize)lread);
        isize pos = (isize)i64_clamp(0, cur - lstart, lread);
        b32 found_span = 0;
        isize best_s = 0;
        isize best_e = 0;
        isize tot_open_l = 0;
        isize tot_close_l = 0;
        for (isize i = 0; i < countof(kWordFmtDelims); ++i) {
            if (!(rem & kWordFmtDelims[i].bit)) continue;
            Str o = str_from_cstr(kWordFmtDelims[i].open);
            Str cl = str_from_cstr(kWordFmtDelims[i].close);
            isize ss = 0;
            isize se = 0;
            if (note_word_find_enclosing_tag(line, pos, o, cl, &ss, &se)) {
                tot_open_l += o.len;
                tot_close_l += cl.len;
                if (!found_span || ss < best_s) {
                    found_span = 1;
                    best_s = ss;
                    best_e = se;
                }
            }
        }
        if (found_span) {
            isize in_s = best_s + tot_open_l;
            isize in_e = best_e - tot_close_l;
            u32 kept_end = 0u;
            isize adj_e = in_e;
            while (adj_e > pos) {
                b32 matched = 0;
                for (isize k = 0; k < countof(kWordFmtDelims); ++k) {
                    if (rem & kWordFmtDelims[k].bit) continue;
                    Str cl = str_from_cstr(kWordFmtDelims[k].close);
                    if (adj_e >= cl.len && str_eq_nocase(str_slice(line, adj_e - cl.len, adj_e), cl)) {
                        adj_e -= cl.len;
                        kept_end |= kWordFmtDelims[k].bit;
                        matched = 1;
                        break;
                    }
                }
                if (!matched) break;
            }
            isize adj_s = in_s;
            while (adj_s < pos) {
                b32 matched = 0;
                for (isize k = 0; k < countof(kWordFmtDelims); ++k) {
                    if (rem & kWordFmtDelims[k].bit) continue;
                    Str o = str_from_cstr(kWordFmtDelims[k].open);
                    if (adj_s + o.len <= pos && str_eq_nocase(str_slice(line, adj_s, adj_s + o.len), o)) {
                        adj_s += o.len;
                        matched = 1;
                        break;
                    }
                }
                if (!matched) break;
            }
            if (pos >= adj_e) {
                /* Cursor is right at end of styled span: step past closing delimiter */
                rep_lo = lstart + (i64)best_e;
                rep_hi = rep_lo;
            } else if (pos <= adj_s) {
                /* Cursor is right at start of styled span: insert before opening delimiter */
                rep_lo = lstart + (i64)best_s;
                rep_hi = rep_lo;
            } else {
                /* Cursor is mid-span: close removed spans before typed text and reopen after */
                u8 r_open[WFMT_EXTRA_CAP];
                u8 r_close[WFMT_EXTRA_CAP];
                isize rol = 0;
                isize rcl = 0;
                word_fmt_build_delims(rem, r_open, &rol, r_close, &rcl);
                mem_copy(pre_buf, r_close, (usize)rcl);
                pre_len = rcl;
                mem_copy(post_buf, r_open, (usize)rol);
                post_len = rol;
            }
            (void)kept_end;
        }
    }

    u8 add_open[WFMT_EXTRA_CAP];
    u8 add_close[WFMT_EXTRA_CAP];
    isize aol = 0;
    isize acl = 0;
    u32 wrap_fl = (rem != 0u && rep_lo != cur) ? want : add;
    word_fmt_build_delims(wrap_fl, add_open, &aol, add_close, &acl);

    isize tot = pre_len + aol + typed.len + acl + post_len;
    u8 *obuf = arena_push_raw(scratch.arena, u8, (usize)tot);
    b32 ok = 0;
    if (obuf) {
        isize p = 0;
        if (pre_len > 0) {
            mem_copy(obuf + p, pre_buf, (usize)pre_len);
            p += pre_len;
        }
        if (aol > 0) {
            mem_copy(obuf + p, add_open, (usize)aol);
            p += aol;
        }
        mem_copy(obuf + p, typed.data, (usize)typed.len);
        p += typed.len;
        i64 new_cur = rep_lo + (i64)p;
        if (acl > 0) {
            mem_copy(obuf + p, add_close, (usize)acl);
            p += acl;
        }
        if (post_len > 0) {
            mem_copy(obuf + p, post_buf, (usize)post_len);
            p += post_len;
        }
        ok = word_fmt_replace_range(tab, rep_lo, rep_hi, str_make(obuf, p), new_cur, new_cur, 0, now_sec);
    }
    scratch_end(scratch);
    return ok;
}

static void note_word_active_fmt_state(const NoteTab *tab, u32 *out_flags) {
    static u64 s_uid = 0, s_gen = 0;
    static i64 s_cur = -1;
    static b32 s_pend_v = 0;
    static u32 s_pend_f = 0u, s_res = 0u;
    if (!out_flags) return;
    *out_flags = 0u;
    if (!tab || tab->is_diff || tab->doc.is_binary) return;
    b32 pv = word_fmt_pending_valid(tab);
    const NoteTabV3Ext *pext = pv ? note_tab_v3_get(tab) : 0;
    u32 pf = pext ? pext->pending_fmt_flags : 0u;
    if (s_uid == tab->tab_uid && s_gen == tab->doc.edit_gen && s_cur == tab->doc.cursor &&
        s_pend_v == pv && s_pend_f == pf) {
        *out_flags = s_res;
        return;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 cur_ln = 0;
    u32 fl = note_word_detect_cursor_fmt(tab, lbuf, 1, &cur_ln);
    if (!(fl & WORD_FMT_CHECKBOX)) {
        i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str line = str_make(lbuf, (isize)lread);
        isize ind = 0;
        while (ind < line.len && (line.data[ind] == ' ' || line.data[ind] == '\t')) ind++;
        if (word_fmt_detect_checkbox_prefix(line, ind, 0)) {
            fl = (fl & ~(u32)(WORD_FMT_BULLET | WORD_FMT_NUMBERED)) | WORD_FMT_CHECKBOX;
        }
    }

    i32 al = word_fmt_find_para_align(&tab->doc, cur_ln, lbuf, 0, 0);
    if (al == WFMT_ALIGN_CENTER_V) fl |= WORD_FMT_ALIGN_CENTER;
    else if (al == WFMT_ALIGN_RIGHT_V) fl |= WORD_FMT_ALIGN_RIGHT;
    else if (al == WFMT_ALIGN_JUST_V) fl |= WORD_FMT_ALIGN_JUST;
    else fl |= WORD_FMT_ALIGN_LEFT;

    if (pv && pext) {
        fl = (fl & ~WORD_FMT_INLINE_MASK) | (pf & WORD_FMT_INLINE_MASK);
    }

    scratch_end(scratch);
    s_uid = tab->tab_uid;
    s_gen = tab->doc.edit_gen;
    s_cur = tab->doc.cursor;
    s_pend_v = pv;
    s_pend_f = pf;
    s_res = fl;
    *out_flags = fl;
}

static b32 word_fmt_toggle_inline_range(NoteTab *tab, i64 lo, i64 hi, Str open, Str close,
                                        b32 keep_sel, i64 orig_cur, f64 now_sec) {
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
        i64 ncur = keep_sel ? (lo + (i64)inner.len) : i64_clamp(lo, orig_cur - (i64)open.len, lo + (i64)inner.len);
        ok = word_fmt_replace_range(tab, lo, hi, inner, ncur, keep_sel ? lo : ncur, keep_sel, now_sec);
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
            i64 ncur = keep_sel ? (nlo + (i64)sel.len) : i64_clamp(nlo, orig_cur - (i64)open.len, nlo + (i64)sel.len);
            ok = word_fmt_replace_range(tab, nlo, hi + (i64)close.len, sel,
                                        ncur, keep_sel ? nlo : ncur, keep_sel, now_sec);
        } else {
            isize olen = 0;
            word_fmt_append_wrapped(obuf, &olen, open, sel, close);
            i64 inner_lo = lo + (i64)open.len;
            i64 ncur = keep_sel ? (inner_lo + (i64)sel.len) : (orig_cur + (i64)open.len);
            ok = word_fmt_replace_range(tab, lo, hi, str_make(obuf, olen),
                                        ncur, keep_sel ? inner_lo : ncur, keep_sel, now_sec);
        }
    }

    os_mem_free(obuf);
    os_mem_free(sbuf);
    return ok;
}

static b32 word_fmt_toggle_inline(NoteTab *tab, NoteWordFmtCmd cmd, Str open, Str close, f64 now_sec) {
    i64 lo = 0;
    i64 hi = 0;
    b32 has_sel = doc_sel_range(&tab->doc, &lo, &hi);
    if (has_sel) {
        word_fmt_clear_pending(tab);
        return word_fmt_toggle_inline_range(tab, lo, hi, open, close, 1, tab->doc.cursor, now_sec);
    }

    i64 cur = tab->doc.cursor;
    if (cur >= (i64)open.len && cur + (i64)close.len <= tab->doc.total_bytes) {
        u8 b_pre[WFMT_DELIM_BUF_CAP];
        u8 b_post[WFMT_DELIM_BUF_CAP];
        doc_read_bytes(&tab->doc, cur - (i64)open.len, b_pre, (i64)open.len);
        doc_read_bytes(&tab->doc, cur, b_post, (i64)close.len);
        if (str_eq_nocase(str_make(b_pre, open.len), open) &&
            str_eq_nocase(str_make(b_post, close.len), close)) {
            word_fmt_clear_pending(tab);
            return word_fmt_replace_range(tab, cur - (i64)open.len, cur + (i64)close.len,
                                          STR_EMPTY, cur - (i64)open.len, cur - (i64)open.len, 0, now_sec);
        }
    }

    if (word_fmt_is_wysiwyg(tab)) {
        /* Google Docs behavior: if caret is strictly inside a word, toggle style on that word */
        i64 lstart = 0;
        i64 cur_ln = doc_line_from_offset(&tab->doc, cur);
        ArenaTemp scratch = scratch_begin(0, 0);
        u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
        i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        Str line = str_make(lbuf, (isize)lread);
        isize pos = (isize)i64_clamp(0, cur - lstart, lread);
        if (pos > 0 && pos < line.len &&
            word_fmt_is_word_byte(line.data[pos - 1]) && word_fmt_is_word_byte(line.data[pos])) {
            isize w0 = pos;
            isize w1 = pos;
            while (w0 > 0 && word_fmt_is_word_byte(line.data[w0 - 1])) w0--;
            while (w1 < line.len && word_fmt_is_word_byte(line.data[w1])) w1++;
            word_fmt_clear_pending(tab);
            b32 ok = 0;
            isize es = 0;
            isize ee = 0;
            if (note_word_find_enclosing_tag(line, pos, open, close, &es, &ee) &&
                !(es + open.len == w0 && ee - close.len == w1)) {
                /* Word is inside a wider styled span: split the span around this word */
                isize in_s = es + open.len;
                isize in_e = ee - close.len;
                isize left_n = w0 - in_s;
                isize word_n = w1 - w0;
                isize right_n = in_e - w1;
                b32 only_delim = 1;
                for (isize k = in_s; k < w0 && only_delim; ++k) {
                    if (word_fmt_is_word_byte(line.data[k])) only_delim = 0;
                }
                for (isize k = w1; k < in_e && only_delim; ++k) {
                    if (word_fmt_is_word_byte(line.data[k])) only_delim = 0;
                }
                isize cap = (ee - es) + open.len + close.len + WFMT_EXTRA_CAP;
                u8 *ob = arena_push_raw(scratch.arena, u8, (usize)cap);
                if (ob) {
                    isize p = 0;
                    i64 ncur = lstart + (i64)es + (i64)(pos - in_s);
                    if (only_delim) {
                        word_fmt_append_wrapped(ob, &p, STR_EMPTY, str_make(line.data + in_s, in_e - in_s), STR_EMPTY);
                    } else {
                        if (left_n > 0) word_fmt_append_wrapped(ob, &p, open, str_make(line.data + in_s, left_n), close);
                        ncur = lstart + (i64)es + (i64)p + (i64)(pos - w0);
                        word_fmt_append_wrapped(ob, &p, STR_EMPTY, str_make(line.data + w0, word_n), STR_EMPTY);
                        if (right_n > 0) word_fmt_append_wrapped(ob, &p, open, str_make(line.data + w1, right_n), close);
                    }
                    ok = word_fmt_replace_range(tab, lstart + (i64)es, lstart + (i64)ee,
                                                str_make(ob, p), ncur, ncur, 0, now_sec);
                }
            } else {
                ok = word_fmt_toggle_inline_range(tab, lstart + (i64)w0, lstart + (i64)w1,
                                                  open, close, 0, cur, now_sec);
            }
            scratch_end(scratch);
            return ok;
        }

        /* Otherwise toggle pending typing format cleanly without inserting raw markup codes */
        u32 bit = word_fmt_cmd_inline_bit(cmd);
        NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
        if (ext && bit != 0u) {
            u32 base = word_fmt_pending_valid(tab)
                           ? (ext->pending_fmt_flags & WORD_FMT_INLINE_MASK)
                           : (note_word_detect_cursor_fmt(tab, lbuf, 0, 0) & WORD_FMT_INLINE_MASK);
            ext->pending_fmt_active = 1;
            ext->pending_fmt_flags = base ^ bit;
            ext->pending_fmt_cursor = cur;
            ext->pending_fmt_gen = tab->doc.edit_gen;
            scratch_end(scratch);
            return 1;
        }
        scratch_end(scratch);
        return 0;
    }

    u8 pair[WFMT_EXTRA_CAP];
    isize plen = 0;
    if (open.len + close.len > WFMT_EXTRA_CAP) return 0;
    word_fmt_append_wrapped(pair, &plen, open, STR_EMPTY, close);
    return word_fmt_replace_range(tab, cur, cur, str_make(pair, plen),
                                  cur + (i64)open.len, cur + (i64)open.len, 0, now_sec);
}

static void word_fmt_parse_line_blk(Str line, isize *out_ind, isize *out_pfx, i32 *out_blk, i32 *out_hlvl) {
    NoteWordBlockPrefix bp = note_word_parse_block_prefix(line, 0);
    isize ind_end = bp.ind_end;
    isize pfx_end = bp.pfx_end;
    i32 cur_blk = bp.kind;
    if (cur_blk != WORD_FMT_CHECKBOX) {
        isize chk_end = 0;
        if (word_fmt_detect_checkbox_prefix(line, ind_end, &chk_end)) {
            cur_blk = WORD_FMT_CHECKBOX;
            pfx_end = chk_end;
        }
    }
    if (cur_blk == WORD_FMT_CHECKBOX) {
        isize next_end = 0;
        while (word_fmt_detect_checkbox_prefix(line, pfx_end, &next_end) && next_end > pfx_end) {
            pfx_end = next_end;
        }
    }
    if (out_ind) *out_ind = ind_end;
    if (out_pfx) *out_pfx = pfx_end;
    if (out_blk) *out_blk = cur_blk;
    if (out_hlvl) *out_hlvl = bp.head_lvl;
}

static b32 word_fmt_blk_matches_cmd(i32 cur_blk, i32 cur_hlvl, NoteWordFmtCmd cmd) {
    if (cmd == NOTE_WFMT_H1) return cur_blk == WORD_FMT_H1 && cur_hlvl == 1;
    if (cmd == NOTE_WFMT_H2) return cur_blk == WORD_FMT_H1 && cur_hlvl == 2;
    if (cmd == NOTE_WFMT_H3) return cur_blk == WORD_FMT_H1 && cur_hlvl == WFMT_H3_LVL;
    if (cmd == NOTE_WFMT_BULLET) return cur_blk == WORD_FMT_BULLET;
    if (cmd == NOTE_WFMT_NUMBERED) return cur_blk == WORD_FMT_NUMBERED;
    if (cmd == NOTE_WFMT_CHECKBOX) return cur_blk == WORD_FMT_CHECKBOX;
    if (cmd == NOTE_WFMT_QUOTE) return cur_blk == WORD_FMT_QUOTE;
    return 0;
}

static void word_fmt_blk_line_plan(NoteWordFmtCmd cmd, i32 cur_blk, i32 cur_hlvl,
                                   isize ind_end, isize pfx_end, b32 remove_mode, i32 ord_num,
                                   char num_buf[WFMT_NUM_PFX_CAP], isize *out_lo, isize *out_hi, Str *out_tgt) {
    isize lo = ind_end;
    isize hi = pfx_end;
    Str tgt = STR_EMPTY;
    if (cmd == NOTE_WFMT_H1 || cmd == NOTE_WFMT_H2 || cmd == NOTE_WFMT_H3 || cmd == NOTE_WFMT_NORMAL) {
        lo = 0;
        if (cur_blk != WORD_FMT_H1) hi = 0;
        if (cmd != NOTE_WFMT_NORMAL && !remove_mode) {
            if (cmd == NOTE_WFMT_H1) tgt = STR("# ");
            else if (cmd == NOTE_WFMT_H2) tgt = STR("## ");
            else tgt = STR("### ");
        }
    } else if (!remove_mode) {
        if (cmd == NOTE_WFMT_BULLET) tgt = STR("- ");
        else if (cmd == NOTE_WFMT_NUMBERED) {
            cstr_fmt(num_buf, WFMT_NUM_PFX_CAP, "%d. ", i32_max(1, ord_num));
            tgt = str_from_cstr(num_buf);
        } else if (cmd == NOTE_WFMT_CHECKBOX) tgt = STR("- [ ] ");
        else if (cmd == NOTE_WFMT_QUOTE) tgt = STR("> ");
    }
    (void)cur_hlvl;
    *out_lo = lo;
    *out_hi = hi;
    *out_tgt = tgt;
}

static i64 word_fmt_shift_pos(i64 pos, i64 rep_lo, i64 rep_hi, i64 tgt_len) {
    if (pos >= rep_hi) return pos + (tgt_len - (rep_hi - rep_lo));
    if (pos > rep_lo) return rep_lo + tgt_len;
    return pos;
}

static b32 word_fmt_apply_block(NoteTab *tab, NoteWordFmtCmd cmd, f64 now_sec) {
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 sel_lo = 0;
    i64 sel_hi = 0;
    b32 has_sel = doc_sel_range(&tab->doc, &sel_lo, &sel_hi);
    i64 first_ln = doc_line_from_offset(&tab->doc, has_sel ? sel_lo : tab->doc.cursor);
    i64 last_ln = doc_line_from_offset(&tab->doc, has_sel ? sel_hi : tab->doc.cursor);
    if (has_sel && sel_hi > sel_lo && last_ln > first_ln &&
        sel_hi == doc_offset_from_line(&tab->doc, last_ln)) {
        last_ln--;
    }

    i64 orig_cur = tab->doc.cursor;
    i64 orig_anc = tab->doc.sel_anchor;
    char num_buf[WFMT_NUM_PFX_CAP];

    if (last_ln <= first_ln) {
        i64 lstart = 0;
        i64 lread = doc_read_line(&tab->doc, first_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        Str line = str_make(lbuf, (isize)lread);
        isize ind_end = 0;
        isize pfx_end = 0;
        i32 cur_blk = 0;
        i32 cur_hlvl = 0;
        word_fmt_parse_line_blk(line, &ind_end, &pfx_end, &cur_blk, &cur_hlvl);
        b32 rem = word_fmt_blk_matches_cmd(cur_blk, cur_hlvl, cmd);
        isize rel_lo = 0;
        isize rel_hi = 0;
        Str target = STR_EMPTY;
        word_fmt_blk_line_plan(cmd, cur_blk, cur_hlvl, ind_end, pfx_end, rem, 1,
                               num_buf, &rel_lo, &rel_hi, &target);
        i64 rep_lo = lstart + (i64)rel_lo;
        i64 rep_hi = lstart + (i64)rel_hi;
        b32 ok = 0;
        if (rep_hi > rep_lo || target.len > 0) {
            i64 new_cur = word_fmt_shift_pos(orig_cur, rep_lo, rep_hi, (i64)target.len);
            i64 new_anc = has_sel ? word_fmt_shift_pos(orig_anc, rep_lo, rep_hi, (i64)target.len) : new_cur;
            ok = word_fmt_replace_range(tab, rep_lo, rep_hi, target, new_cur, new_anc, has_sel, now_sec);
        }
        scratch_end(scratch);
        return ok;
    }

    i64 line_cnt = last_ln - first_ln + 1;
    if (line_cnt > (i64)WFMT_MAX_BLK_LINES) {
        scratch_end(scratch);
        return 0;
    }
    i64 range_lo = doc_offset_from_line(&tab->doc, first_ln);
    i64 last_end = 0;
    doc_line_bounds(&tab->doc, last_ln, 0, &last_end, 0);
    i64 span_bytes = last_end - range_lo;
    if (span_bytes < 0 || span_bytes > (i64)WFMT_MAX_BLK_BYTES) {
        scratch_end(scratch);
        return 0;
    }

    b32 nonempty_match = 1;
    b32 all_lines_match = 1;
    b32 any_nonempty = 0;
    for (i64 li = first_ln; li <= last_ln; ++li) {
        i64 lr = doc_read_line(&tab->doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str ln = str_make(lbuf, (isize)lr);
        b32 ne = (str_trim(ln).len > 0) ? 1 : 0;
        if (ne) any_nonempty = 1;
        i32 blk = 0;
        i32 hlvl = 0;
        word_fmt_parse_line_blk(ln, 0, 0, &blk, &hlvl);
        if (!word_fmt_blk_matches_cmd(blk, hlvl, cmd)) {
            all_lines_match = 0;
            if (ne) {
                nonempty_match = 0;
                break;
            }
        }
    }
    b32 all_match = any_nonempty ? nonempty_match : all_lines_match;
    b32 remove_mode = (cmd == NOTE_WFMT_NORMAL) ? 1 : all_match;

    i64 out_cap = span_bytes + line_cnt * (i64)WFMT_NUM_PFX_CAP + WFMT_EXTRA_CAP;
    u8 *obuf = (u8 *)os_mem_alloc((usize)out_cap);
    if (!obuf) {
        scratch_end(scratch);
        return 0;
    }

    i64 out_len = 0;
    i64 cur_delta = 0;
    i64 anc_delta = 0;
    b32 cur_done = 0;
    b32 anc_done = 0;
    b32 any_change = 0;
    i32 ord_num = 1;
    for (i64 li = first_ln; li <= last_ln; ++li) {
        i64 ls = 0;
        i64 le = 0;
        i64 lnxt = 0;
        doc_line_bounds(&tab->doc, li, &ls, &le, &lnxt);
        i64 lr = doc_read_line(&tab->doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str ln = str_make(lbuf, (isize)lr);
        isize ind_end = 0;
        isize pfx_end = 0;
        i32 cur_blk = 0;
        i32 cur_hlvl = 0;
        word_fmt_parse_line_blk(ln, &ind_end, &pfx_end, &cur_blk, &cur_hlvl);
        isize rel_lo = 0;
        isize rel_hi = 0;
        Str target = STR_EMPTY;
        word_fmt_blk_line_plan(cmd, cur_blk, cur_hlvl, ind_end, pfx_end, remove_mode, ord_num,
                               num_buf, &rel_lo, &rel_hi, &target);
        if (cmd == NOTE_WFMT_NUMBERED && !remove_mode) ord_num++;
        if (rel_hi > rel_lo || target.len > 0) any_change = 1;

        i64 rep_lo = ls + (i64)rel_lo;
        i64 rep_hi = ls + (i64)rel_hi;
        i64 line_d = (i64)target.len - (rep_hi - rep_lo);
        if (!cur_done && orig_cur <= le) {
            cur_delta += word_fmt_shift_pos(orig_cur, rep_lo, rep_hi, (i64)target.len) - orig_cur;
            cur_done = 1;
        } else if (!cur_done) {
            cur_delta += line_d;
        }
        if (!anc_done && orig_anc <= le) {
            anc_delta += word_fmt_shift_pos(orig_anc, rep_lo, rep_hi, (i64)target.len) - orig_anc;
            anc_done = 1;
        } else if (!anc_done) {
            anc_delta += line_d;
        }

        if (rel_lo > 0 && out_len + (i64)rel_lo <= out_cap) {
            mem_copy(obuf + out_len, ln.data, (usize)rel_lo);
            out_len += (i64)rel_lo;
        }
        if (target.len > 0 && out_len + (i64)target.len <= out_cap) {
            mem_copy(obuf + out_len, target.data, (usize)target.len);
            out_len += (i64)target.len;
        }
        i64 tail_s = ls + (i64)rel_hi;
        i64 tail_e = (li < last_ln) ? lnxt : le;
        i64 tail_n = i64_max(0, tail_e - tail_s);
        if (tail_n > 0 && out_len + tail_n <= out_cap) {
            (void)doc_read_bytes(&tab->doc, tail_s, obuf + out_len, tail_n);
            out_len += tail_n;
        }
    }

    b32 ok = 0;
    if (any_change) {
        i64 new_cur = orig_cur + cur_delta;
        i64 new_anc = has_sel ? (orig_anc + anc_delta) : new_cur;
        ok = word_fmt_replace_range(tab, range_lo, last_end, str_make(obuf, (isize)out_len),
                                    new_cur, new_anc, has_sel, now_sec);
    }
    os_mem_free(obuf);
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
        isize ilen = 0;
        word_fmt_append_wrapped(ins, &ilen, dir_str, eol, STR_EMPTY);
        i64 new_cur = orig_cur + (i64)ilen;
        ok = word_fmt_replace_range(tab, ps, ps, str_make(ins, ilen), new_cur, new_cur, 0, now_sec);
    }

    scratch_end(scratch);
    return ok;
}

void note_word_toggle_mode(NoteApp *app) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return;
    NoteViewId prev_v = tab->view_id;
    tab->word_mode = !tab->word_mode;
    if (tab->word_mode) {
        WordPreModeState *st = word_fmt_pre_state_slot(tab->tab_uid, 1);
        if (st) {
            st->md_wysiwyg = tab->md_wysiwyg;
            st->word_page_layout = tab->word_page_layout;
            st->lang = tab->lang;
        }
        tab->md_wysiwyg = 1;
        if (tab->lang == SYN_LANG_PLAIN) {
            if (st) {
                st->word_forced_md = 1;
                st->prev_lang_manual = tab->lang_manual;
            }
            tab->lang = SYN_LANG_MARKDOWN;
            tab->lang_manual = 1;
            tab->custom_lang_id = 0;
            note_tab_free_syn_cache(tab);
        }
        if (tab->word_margin_l_in <= 0.0f) tab->word_margin_l_in = WFMT_DEF_MARGIN_IN;
        if (tab->word_margin_r_in <= 0.0f) tab->word_margin_r_in = WFMT_DEF_MARGIN_IN;
        tab->word_page_layout = 1;
        note_app_set_status(app, "Word Processing Mode ON");
    } else {
        WordPreModeState *st = word_fmt_pre_state_slot(tab->tab_uid, 0);
        if (st) {
            tab->md_wysiwyg = st->md_wysiwyg;
            tab->word_page_layout = st->word_page_layout;
            if (st->word_forced_md && tab->lang == SYN_LANG_MARKDOWN) {
                tab->lang = st->lang;
                tab->lang_manual = st->prev_lang_manual;
                note_doc_mode_sync(tab);
            }
            st->valid = 0;
        } else {
            tab->word_page_layout = 0;
        }
        note_app_set_status(app, "Word Processing Mode OFF");
    }
    note_tab_sync_view_id(tab);
    if (tab->view_id != prev_v) note_tab_hist_record_view(tab, (u32)prev_v, (u32)tab->view_id);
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
    if (!app->show_outline) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->outline_rect = rect_make(0, 0, 0, 0);
    }
    app->fast_paint.valid = 0;
    note_app_set_status(app, app->show_outline ? "Document Outline ON" : "Document Outline OFF");
}

b32 note_word_exec_fmt(NoteApp *app, NoteWordFmtCmd cmd, f64 now_sec) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;
    if (syn_lang_is_code(tab->lang) && !tab->word_mode) {
        note_app_set_status(app, "Formatting requires a Markdown, Word, or plain text document");
        return 1;
    }

    u64 before_gen = tab->doc.edit_gen;
    b32 ok = 0;
    if (cmd == NOTE_WFMT_BOLD) ok = word_fmt_toggle_inline(tab, cmd, STR("**"), STR("**"), now_sec);
    else if (cmd == NOTE_WFMT_ITALIC) ok = word_fmt_toggle_inline(tab, cmd, STR("*"), STR("*"), now_sec);
    else if (cmd == NOTE_WFMT_UNDERLINE) ok = word_fmt_toggle_inline(tab, cmd, STR("<u>"), STR("</u>"), now_sec);
    else if (cmd == NOTE_WFMT_STRIKE) ok = word_fmt_toggle_inline(tab, cmd, STR("~~"), STR("~~"), now_sec);
    else if (cmd == NOTE_WFMT_HIGHLIGHT) ok = word_fmt_toggle_inline(tab, cmd, STR("=="), STR("=="), now_sec);
    else if (cmd == NOTE_WFMT_CODE) ok = word_fmt_toggle_inline(tab, cmd, STR("`"), STR("`"), now_sec);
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
        word_fmt_append_wrapped(ins, &p, eol, tag, eol);
        i64 lo = 0;
        i64 hi = 0;
        (void)doc_sel_range(&tab->doc, &lo, &hi);
        ok = word_fmt_replace_range(tab, lo, hi, str_make(ins, p), lo + (i64)p, lo + (i64)p, 0, now_sec);
    }

    if (ok) {
        app->fast_paint.valid = 0;
        if (tab->doc.edit_gen != before_gen) {
            tab->max_scroll_valid = 0;
            note_app_ensure_cursor_visible(app, tab);
            note_app_refresh_tab_meta(app, tab);
            note_app_sync_window_title(app);
        }
    }
    return ok;
}
