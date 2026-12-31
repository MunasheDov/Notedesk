#pragma once

/*
 * app/note_md_edit.h — Markdown Smart Editing: Selection-Wrapping, Fenced Code Block
 * Auto-Close/Escape & List/Task Continuation (Pure C11).
 *
 * Included at the bottom of app/note_md_wysiwyg.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    MD_WRAP_MAX_BYTES = 256 * 1024,
    MD_WRAP_EXTRA_CAP = 32,
};

static inline Str md_doc_eol_str(const NoteDoc *doc) {
    return (doc->eol == NOTE_EOL_CRLF) ? STR("\r\n") : ((doc->eol == NOTE_EOL_CR) ? STR("\r") : STR("\n"));
}

static void md_sb_fence(StrBuf *sb, char fch, i32 flen) {
    for (i32 i = 0; i < i32_clamp(MD_FENCE_MIN_LEN, flen, MD_FENCE_MAX_CLOSE); ++i) sb_char(sb, fch);
}

static i64 md_find_closing_fence_ahead(const NoteDoc *doc, i64 from_ln, char fch, i32 flen, i32 max_scan, u8 *lbuf) {
    i64 lim = i64_min(doc_total_lines(doc), from_ln + (i64)max_scan);
    for (i64 li = from_ln; li < lim; ++li) {
        if (md_parse_fence_line(str_make(lbuf, (isize)doc_read_line(doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0)), 1, fch, flen, 0, 0, 0)) {
            return li;
        }
    }
    return IDX_NONE;
}

static b32 md_replace_range_doc(NoteTab *tab, i64 lo, i64 hi, Str text, f64 now_sec) {
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = (hi != lo);
    return doc_insert_text(&tab->doc, text, now_sec, 0);
}

static b32 md_close_fence_and_exit(NoteTab *tab, i64 pos, char fch, i32 flen, Str eol, f64 now_sec) {
    char cbuf[MD_FENCE_CLOSE_BUF_CAP];
    StrBuf sb = sb_from_buf(cbuf, (isize)sizeof(cbuf));
    sb_str(&sb, eol);
    md_sb_fence(&sb, fch, flen);
    sb_str(&sb, eol);
    doc_move_cursor(&tab->doc, pos, 0);
    return doc_insert_text(&tab->doc, str_make(sb.buf, sb.len), now_sec, 0);
}

static b32 md_exit_past_fence(NoteTab *tab, i64 close_ln, Str eol, u8 *lbuf, f64 now_sec) {
    if (close_ln + 1 < doc_total_lines(&tab->doc)) {
        i64 ns = 0;
        if (doc_read_line(&tab->doc, close_ln + 1, lbuf, NOTE_LINE_READ_CAP, &ns, 0) == 0) {
            doc_move_cursor(&tab->doc, ns, 0);
            return 1;
        }
    }
    i64 ce = 0;
    doc_line_bounds(&tab->doc, close_ln, 0, &ce, 0);
    doc_move_cursor(&tab->doc, ce, 0);
    return doc_insert_text(&tab->doc, eol, now_sec, 0);
}

static b32 md_handle_list_enter(NoteTab *tab, Str lstr, i64 lstart, Str eol, u8 *sbuf, f64 now_sec) {
    isize ind_e = md_skip_ws(lstr, 0);
    isize pfx_end = IDX_NONE;
    isize ws_from = IDX_NONE;
    Str ind = str_slice(lstr, 0, ind_e);
    Str ord = md_ordered_marker_slice(lstr);
    i32 chk_b = md_task_check_byte(lstr);
    b32 is_task = (chk_b != IDX_NONE);
    b32 is_ord = 0;
    char bul = 0;
    if (is_task) {
        pfx_end = (isize)chk_b + 2;
        if (pfx_end < lstr.len && (lstr.data[pfx_end] == ' ' || lstr.data[pfx_end] == '\t')) pfx_end++;
        ws_from = pfx_end;
        is_ord = (ord.len > 0);
        bul = is_ord ? 0 : (char)lstr.data[ind_e];
    } else if (!md_is_hr_line(lstr) && ind_e + 1 < lstr.len &&
               (lstr.data[ind_e] == '-' || lstr.data[ind_e] == '*' || lstr.data[ind_e] == '+') &&
               (lstr.data[ind_e + 1] == ' ' || lstr.data[ind_e + 1] == '\t')) {
        pfx_end = ind_e + 2;
        ws_from = ind_e + 1;
        bul = (char)lstr.data[ind_e];
    } else if (ord.len > 0) {
        isize mp = (isize)(ord.data - lstr.data) + ord.len;
        if (mp < lstr.len && (lstr.data[mp] == ' ' || lstr.data[mp] == '\t')) {
            pfx_end = mp + 1;
            ws_from = mp;
            is_ord = 1;
        }
    }
    if (pfx_end == IDX_NONE || tab->doc.cursor < lstart + (i64)pfx_end) return 0;
    if (md_skip_ws(lstr, ws_from) == lstr.len) {
        return md_replace_range_doc(tab, lstart, lstart + (i64)lstr.len, STR_EMPTY, now_sec);
    }
    StrBuf sb = sb_from_buf((char *)sbuf, NOTE_LINE_READ_CAP);
    sb_str(&sb, eol);
    sb_str(&sb, ind);
    if (is_ord) {
        i64 n = 0;
        (void)str_parse_i64(str_slice(ord, 0, ord.len - 1), &n);
        sb_fmt(&sb, is_task ? "%lld%c [ ] " : "%lld%c ", n + 1, (char)ord.data[ord.len - 1]);
    } else {
        sb_char(&sb, bul);
        sb_str(&sb, is_task ? STR(" [ ] ") : STR(" "));
    }
    return doc_insert_text(&tab->doc, str_make(sb.buf, sb.len), now_sec, 0);
}

static b32 md_handle_enter_key(NoteApp *app, NoteTab *tab, b32 shift, b32 ctrl, f64 now_sec) {
    if (!app || !tab || tab->lang != SYN_LANG_MARKDOWN || tab->doc.is_binary || tab->doc.has_sel) return 0;
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 total_ln = doc_total_lines(&tab->doc);
    i64 lstart = 0;
    MdFenceState fs;
    md_scan_fence_state_before(&tab->doc, cur_ln, &fs);
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u8 *sbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    Str lstr = str_make(lbuf, (isize)doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0));
    b32 at_eol = (tab->doc.cursor == lstart + (i64)lstr.len);
    b32 handled = 0;
    Str eol = md_doc_eol_str(&tab->doc);
    char fch = 0;
    i32 flen = 0;
    if (!fs.in_fence && at_eol && md_parse_fence_line(lstr, 0, 0, 0, &fch, &flen, 0)) {
        if (md_find_closing_fence_ahead(&tab->doc, cur_ln + 1, fch, flen, MD_FENCE_SCAN_CLOSE, sbuf) == IDX_NONE) {
            StrBuf sb = sb_from_buf((char *)sbuf, NOTE_LINE_READ_CAP);
            sb_str(&sb, eol);
            sb_str(&sb, eol);
            sb_str(&sb, str_slice(lstr, 0, md_skip_spaces(lstr, 0, MD_FENCE_MAX_INDENT)));
            md_sb_fence(&sb, fch, flen);
            i64 inner_cur = tab->doc.cursor + (i64)eol.len;
            handled = doc_insert_text(&tab->doc, str_make(sb.buf, sb.len), now_sec, 0);
            if (handled) doc_move_cursor(&tab->doc, inner_cur, 0);
        }
    } else if (fs.in_fence) {
        if (md_parse_fence_line(lstr, 1, fs.ch, fs.len, 0, 0, 0)) {
            if (at_eol) handled = doc_insert_text(&tab->doc, eol, now_sec, 0);
        } else if (shift || ctrl) {
            i64 cln = md_find_closing_fence_ahead(&tab->doc, cur_ln + 1, fs.ch, fs.len, MD_FENCE_ESCAPE_SCAN, sbuf);
            handled = (cln != IDX_NONE) ? md_exit_past_fence(tab, cln, eol, sbuf, now_sec)
                                        : md_close_fence_and_exit(tab, lstart + (i64)lstr.len, fs.ch, fs.len, eol, now_sec);
        } else if (lstr.len == 0 && cur_ln > fs.open_line + 1) {
            i64 prev_s = 0;
            if (doc_read_line(&tab->doc, cur_ln - 1, sbuf, NOTE_LINE_READ_CAP, &prev_s, 0) == 0) {
                b32 next_close = (cur_ln + 1 < total_ln) &&
                    md_parse_fence_line(str_make(sbuf, (isize)doc_read_line(&tab->doc, cur_ln + 1, sbuf, NOTE_LINE_READ_CAP, 0, 0)), 1, fs.ch, fs.len, 0, 0, 0);
                if (next_close) {
                    i64 cs = 0;
                    i64 cn = 0;
                    doc_line_bounds(&tab->doc, cur_ln, &cs, 0, &cn);
                    if (cn > cs) (void)md_replace_range_doc(tab, cs, cn, STR_EMPTY, now_sec);
                    handled = md_exit_past_fence(tab, cur_ln, eol, sbuf, now_sec);
                } else if (md_find_closing_fence_ahead(&tab->doc, cur_ln + 1, fs.ch, fs.len, MD_FENCE_ESCAPE_SCAN, sbuf) == IDX_NONE) {
                    StrBuf sb = sb_from_buf((char *)sbuf, NOTE_LINE_READ_CAP);
                    md_sb_fence(&sb, fs.ch, fs.len);
                    sb_str(&sb, eol);
                    handled = md_replace_range_doc(tab, prev_s, lstart, str_make(sb.buf, sb.len), now_sec);
                }
            }
        }
    } else if (!shift && !ctrl) {
        handled = md_handle_list_enter(tab, lstr, lstart, eol, sbuf, now_sec);
    }
    scratch_end(scratch);
    return handled;
}

static b32 md_handle_down_escape_eof(NoteTab *tab, f64 now_sec) {
    if (!tab || tab->lang != SYN_LANG_MARKDOWN || !tab->md_wysiwyg || tab->doc.is_binary) return 0;
    i64 total_ln = doc_total_lines(&tab->doc);
    i64 cur_ln = (total_ln > 0) ? doc_line_from_offset(&tab->doc, tab->doc.cursor) : IDX_NONE;
    if (total_ln <= 0 || cur_ln != total_ln - 1) return 0;
    MdFenceState fs;
    md_scan_fence_state_before(&tab->doc, cur_ln, &fs);
    if (!fs.in_fence) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    Str cur_str = str_make(lbuf, (isize)doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, 0, 0));
    Str eol = md_doc_eol_str(&tab->doc);
    b32 ok = 0;
    if (md_parse_fence_line(cur_str, 1, fs.ch, fs.len, 0, 0, 0)) {
        doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
        ok = doc_insert_text(&tab->doc, eol, now_sec, 0);
    } else {
        ok = md_close_fence_and_exit(tab, tab->doc.total_bytes, fs.ch, fs.len, eol, now_sec);
    }
    scratch_end(scratch);
    return ok;
}

static b32 note_wrap_pair_for_char(SynLang lang, u8 ch, u8 *out_open, u8 *out_close) {
    u8 open = ch;
    u8 close = ch;
    if (ch == '(') close = ')';
    else if (ch == '[') close = ']';
    else if (ch == '{') close = '}';
    else if (ch == '"' || ch == '\'' || ch == '`') close = ch;
    else if (lang == SYN_LANG_MARKDOWN && (ch == '*' || ch == '_' || ch == '~')) close = ch;
    else return 0;
    *out_open = open;
    *out_close = close;
    return 1;
}

static b32 note_handle_wrap_selection(const NoteApp *app, NoteTab *tab, Str typed, f64 now_sec) {
    if (!app || !app->smart_wrap_selection || !tab || tab->doc.is_binary ||
        !tab->doc.has_sel || typed.len != 1) {
        return 0;
    }
    u8 ch = typed.data[0];
    u8 open_ch = 0;
    u8 close_ch = 0;
    if (!note_wrap_pair_for_char(tab->lang, ch, &open_ch, &close_ch)) return 0;

    i64 lo = 0;
    i64 hi = 0;
    if (!doc_sel_range(&tab->doc, &lo, &hi) || hi <= lo) return 0;
    i64 sel_len = hi - lo;
    if (sel_len > (i64)MD_WRAP_MAX_BYTES) return 0;
    if (ch == '\'' && sel_len == 1) return 0;

    u8 *sel_buf = (u8 *)os_mem_alloc((usize)sel_len);
    u8 *out_buf = (u8 *)os_mem_alloc((usize)(sel_len + MD_WRAP_EXTRA_CAP));
    if (!sel_buf || !out_buf) {
        os_mem_free(sel_buf);
        os_mem_free(out_buf);
        return 0;
    }

    i64 got = doc_read_bytes(&tab->doc, lo, sel_buf, sel_len);
    b32 ok = 0;
    if (got > 0) {
        b32 has_nl = 0;
        b32 has_non_ws = 0;
        for (i64 i = 0; i < got; ++i) {
            u8 b = sel_buf[i];
            if (b == '\n' || (tab->doc.eol == NOTE_EOL_CR && b == '\r')) has_nl = 1;
            if (b != ' ' && b != '\t' && b != '\r' && b != '\n') has_non_ws = 1;
        }
        if (!has_non_ws || (has_nl && (ch == '"' || ch == '\''))) {
            os_mem_free(out_buf);
            os_mem_free(sel_buf);
            return 0;
        }

        isize pfx_len = 0;
        isize out_len = 0;
        if (tab->lang == SYN_LANG_MARKDOWN && ch == '`' && has_nl) {
            Str eol = md_doc_eol_str(&tab->doc);
            for (i32 k = 0; k < MD_FENCE_MIN_LEN; ++k) out_buf[out_len++] = '`';
            mem_copy(out_buf + out_len, eol.data, (usize)eol.len);
            out_len += eol.len;
            pfx_len = out_len;

            mem_copy(out_buf + out_len, sel_buf, (usize)got);
            out_len += (isize)got;

            u8 last_b = sel_buf[got - 1];
            b32 ends_nl = (last_b == '\n') || (tab->doc.eol == NOTE_EOL_CR && last_b == '\r');
            if (!ends_nl) {
                mem_copy(out_buf + out_len, eol.data, (usize)eol.len);
                out_len += eol.len;
            }
            for (i32 k = 0; k < MD_FENCE_MIN_LEN; ++k) out_buf[out_len++] = '`';
        } else {
            out_buf[out_len++] = open_ch;
            pfx_len = 1;
            mem_copy(out_buf + out_len, sel_buf, (usize)got);
            out_len += (isize)got;
            out_buf[out_len++] = close_ch;
        }

        ok = doc_insert_text(&tab->doc, str_make(out_buf, out_len), now_sec, 0);
        if (ok) {
            tab->doc.sel_anchor = lo + (i64)pfx_len;
            tab->doc.cursor = lo + (i64)pfx_len + got;
            tab->doc.has_sel = 1;
        }
    }

    os_mem_free(out_buf);
    os_mem_free(sel_buf);
    return ok;
}
