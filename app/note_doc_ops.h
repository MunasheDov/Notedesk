#pragma once

/*
 * app/note_doc_ops.h — High-Level Undoable Editing Chords, Utilities & Streaming Find/Replace.
 * Included by app/note_doc.c.
 */

enum {
    DOC_COALESCE_MAX_BYTES = 16, DOC_MAX_AUTO_INDENT = 256, DOC_SCRATCH_EDIT_LIMIT = 65536,
    DOC_APPLY_PIECES_RESERVE = 4, DOC_NEWLINE_WS_SCAN_MAX = 4096, DOC_INDENT_SCAN_BYTES = 32768,
    DOC_INDENT_SCAN_LINES = 256, DOC_INDENT_CAND_COUNT = 4, DOC_INDENT_DELTA_WT = 4,
    DOC_INDENT_MAX_SPACES = 64, DOC_DEFAULT_TAB_WIDTH = 4,
    DOC_DRAG_MOVE_MAX_BYTES = 16 * 1024 * 1024,
    DOC_CHK_BOX_LEN = 3, DOC_CHK_BOX_INS_LEN = 4, DOC_CHK_FULL_INS_LEN = 6,
};

static const f64 DOC_COALESCE_SEC = 1.25;

/* ---- Internal Editing Helpers ---- */

static i64 doc_eol_bytes(NoteEol eol, u8 out[DOC_EOL_MAX_LEN]) {
    if (eol == NOTE_EOL_CRLF) {
        out[0] = '\r';
        out[1] = '\n';
        return 2;
    }
    out[0] = (eol == NOTE_EOL_CR) ? '\r' : '\n';
    return 1;
}

static b32 doc_apply_edit(NoteDoc *d, NoteUndoKind kind, i64 offset, i64 del_len,
                          const u8 *ins_bytes, i64 ins_len,
                          i64 cur_after, i64 anc_after, b32 has_sel_after,
                          f64 now_sec, f64 coalesce_win) {
    if (!d) return 0;
    if (ins_len < 0) ins_len = 0;
    if (ins_len > 0 && !ins_bytes) return 0;
    offset = i64_clamp(0, offset, d->total_bytes);
    del_len = i64_clamp(0, del_len, d->total_bytes - offset);

    i64 ins_chunks = (ins_len > 0) ? ((ins_len - 1) / (i64)NOTE_PIECE_CHUNK_BYTES + 1) : 0;
    if (ins_chunks > (i64)I32_MAX - DOC_APPLY_PIECES_RESERVE) return 0;
    i32 piece_need = (i32)ins_chunks + DOC_APPLY_PIECES_RESERVE;
    if (d->piece_count > I32_MAX - piece_need) return 0;
    if (!doc_pieces_reserve(d, d->piece_count + piece_need)) return 0;
    if (ins_len > 0 && !doc_add_reserve(d, ins_len)) return 0;

    i64 cur_before = d->cursor, anc_before = d->sel_anchor;
    b32 sel_before = d->has_sel;
    b32 can_undo = (del_len <= (i64)UNDO_MAX_BLOB_BYTES &&
                    ins_len <= (i64)UNDO_MAX_BLOB_BYTES &&
                    del_len + ins_len <= (i64)UNDO_MAX_BLOB_BYTES);

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *del_buf = 0;
    b32 staged_del = 0;
    i64 staged_off = 0;
    if (can_undo && del_len > 0) {
        if (del_len > DOC_SCRATCH_EDIT_LIMIT) {
            if (note_undo_stage_del_from_doc(d, offset, del_len, ins_len, &staged_off)) staged_del = 1;
            else can_undo = 0;
        } else {
            del_buf = arena_push_raw(scratch.arena, u8, (isize)del_len);
            if (!del_buf) {
                scratch_end(scratch);
                return 0;
            }
            doc_read_bytes(d, offset, del_buf, del_len);
        }
    }

    b32 ok = 1;
    if (del_len > 0) ok = doc_raw_delete(d, offset, del_len);
    if (ok && ins_len > 0) ok = doc_raw_insert(d, offset, ins_bytes, ins_len);

    if (ok) {
        doc_restore_sel(d, cur_after, anc_after, has_sel_after);
        d->preferred_x = IDX_NONE;
        doc_mark_edited(d);
        if (staged_del) {
            note_undo_commit_staged(d, kind, offset, staged_off, del_len, ins_bytes, ins_len,
                                    cur_before, anc_before, sel_before,
                                    d->cursor, d->sel_anchor, d->has_sel, now_sec);
        } else if (can_undo) {
            note_undo_record(d, kind, offset, del_buf, del_len, ins_bytes, ins_len,
                             cur_before, anc_before, sel_before,
                             d->cursor, d->sel_anchor, d->has_sel,
                             now_sec, coalesce_win);
        } else {
            if (d->undo) note_undo_clear(d->undo);
            d->clean_bytes = IDX_NONE;
            d->dirty = 1;
            if (d->undo_dirty_since == 0.0) d->undo_dirty_since = now_sec;
        }
    }

    scratch_end(scratch);
    return ok;
}

static void doc_selected_line_range(const NoteDoc *d, i64 *out_first, i64 *out_last) {
    i64 lo = 0, hi = 0;
    b32 has_sel = doc_sel_range(d, &lo, &hi);
    i64 first = doc_line_from_offset(d, lo), last = doc_line_from_offset(d, hi);
    if (has_sel && hi > lo && last > first && hi == doc_offset_from_line(d, last)) last--;
    *out_first = first;
    *out_last = last;
}

static b32 doc_str_has_cr(Str s) {
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '\r') return 1;
    }
    return 0;
}

static u8 *doc_normalize_eol_alloc(Str src, NoteEol eol, i64 *out_len) {
    if (out_len) *out_len = 0;
    if (!src.data || src.len <= 0) return 0;
    if ((i64)src.len > (I64_MAX - DOC_EOL_MAX_LEN) / 2 ||
        (i64)src.len > ((i64)ISIZE_MAX - DOC_EOL_MAX_LEN) / 2) {
        return 0;
    }
    i64 alloc_n = (eol == NOTE_EOL_CRLF) ? ((i64)src.len * 2 + DOC_EOL_MAX_LEN)
                                         : ((i64)src.len + DOC_EOL_MAX_LEN);
    u8 *dst = (u8 *)os_mem_alloc((usize)alloc_n);
    if (!dst) return 0;
    u8 eol_b[DOC_EOL_MAX_LEN];
    i64 eol_n = doc_eol_bytes(eol, eol_b);

    i64 n = 0;
    for (isize i = 0; i < src.len; ++i) {
        u8 c = src.data[i];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < src.len && src.data[i + 1] == '\n') i++;
            for (i64 k = 0; k < eol_n; ++k) dst[n++] = eol_b[k];
        } else {
            dst[n++] = c;
        }
    }
    if (out_len) *out_len = n;
    return dst;
}

static i64 doc_collect_indent(const NoteDoc *d, i64 s, i64 lim, u8 *dst, i64 cap) {
    i64 ind_end = doc_line_indent_end(d, s, lim);
    i64 n = i64_min(ind_end - s, cap);
    return (n > 0) ? doc_read_bytes(d, s, dst, n) : 0;
}

/* ---- High-Level Undoable Editing Chords ---- */

b32 doc_detect_indent(const NoteDoc *d, b32 *out_use_spaces, i32 *out_tab_width) {
    if (!d || d->total_bytes <= 0 || d->is_binary) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    i64 scan_n = i64_min(d->total_bytes, (i64)DOC_INDENT_SCAN_BYTES);
    u8 *buf = arena_push_raw(scratch.arena, u8, (isize)scan_n);
    i64 got = doc_read_bytes(d, 0, buf, scan_n);

    static const i32 kCands[DOC_INDENT_CAND_COUNT] = { 4, 2, 8, 3 };
    i32 delta_hits[DOC_INDENT_CAND_COUNT] = { 0, 0, 0, 0 };
    i32 div_hits[DOC_INDENT_CAND_COUNT] = { 0, 0, 0, 0 };
    i32 tab_lines = 0, space_lines = 0, prev_sp = 0, lines_seen = 0;

    i64 pos = 0;
    while (pos < got && lines_seen < DOC_INDENT_SCAN_LINES) {
        i64 ls = pos;
        while (pos < got && buf[pos] != '\n' && buf[pos] != '\r') pos++;
        i64 le = pos;
        if (pos < got && buf[pos] == '\r' && pos + 1 < got && buf[pos + 1] == '\n') pos += 2;
        else if (pos < got) pos++;

        i64 p = ls;
        while (p < le && (buf[p] == ' ' || buf[p] == '\t')) p++;
        if (p >= le) continue; /* blank line */
        lines_seen++;

        if (buf[ls] == '\t') {
            tab_lines++;
            prev_sp = 0;
            continue;
        }
        i32 sp = 0;
        while (ls + sp < le && buf[ls + sp] == ' ') sp++;
        if (sp == 0 || sp > DOC_INDENT_MAX_SPACES) {
            prev_sp = sp;
            continue;
        }
        if ((sp & 1) == 1 && ls + sp < le && buf[ls + sp] == '*') continue;
        if (sp >= 2) {
            space_lines++;
            i32 diff = (sp > prev_sp) ? (sp - prev_sp) : (prev_sp - sp);
            for (i32 k = 0; k < DOC_INDENT_CAND_COUNT; ++k) {
                i32 w = kCands[k];
                if (diff == w) delta_hits[k]++;
                if ((sp % w) == 0) div_hits[k]++;
            }
        }
        prev_sp = sp;
    }
    scratch_end(scratch);

    if (tab_lines == 0 && space_lines == 0) return 0;
    if (tab_lines > space_lines) {
        if (out_use_spaces) *out_use_spaces = 0;
        if (out_tab_width) *out_tab_width = 0;
        return 1;
    }

    i32 best_w = kCands[0], best_score = -1;
    for (i32 k = 0; k < DOC_INDENT_CAND_COUNT; ++k) {
        i32 score = delta_hits[k] * DOC_INDENT_DELTA_WT + div_hits[k];
        if (score > best_score) {
            best_score = score;
            best_w = kCands[k];
        }
    }
    if (out_use_spaces) *out_use_spaces = 1;
    if (out_tab_width) *out_tab_width = best_w;
    return 1;
}

static i64 doc_leading_ws_dedent_bytes(const NoteDoc *d, i64 line_start, i64 cursor, i32 indent_width) {
    if (!d || cursor <= line_start) return 0;
    i32 sw = i32_clamp(NOTE_TAB_MIN, indent_width, NOTE_TAB_MAX);
    if (cursor - line_start > NOTE_LINE_READ_CAP) return 0;
    i64 vis_col = 0, trail_sp = 0;
    for (i64 p = line_start; p < cursor; ++p) {
        u8 ch = doc_byte_at(d, p);
        if (ch == ' ') {
            vis_col++;
            trail_sp++;
        } else if (ch == '\t') {
            vis_col += (i64)sw - (vis_col % (i64)sw);
            trail_sp = 0;
        } else return 0;
    }
    if (trail_sp == 0) return (doc_byte_at(d, cursor - 1) == '\t') ? 1 : 0;
    i64 rem = vis_col % (i64)sw;
    return i64_min((rem == 0) ? (i64)sw : rem, trail_sp);
}

b32 doc_insert_text(NoteDoc *d, Str text, f64 now_sec, b32 allow_coalesce) {
    if (!d) return 0;
    i64 lo = 0, hi = 0;
    b32 has_sel = doc_sel_range(d, &lo, &hi);
    if (text.len <= 0 && !has_sel) return 0;
    b32 can_coal = allow_coalesce && !has_sel && text.len <= DOC_COALESCE_MAX_BYTES;
    i64 after = lo + (i64)text.len;
    return doc_apply_edit(d, can_coal ? UNDO_OP_TYPE : UNDO_OP_OTHER, lo, hi - lo,
                          text.data, (i64)text.len, after, after, 0,
                          now_sec, can_coal ? DOC_COALESCE_SEC : 0.0);
}

b32 doc_replace_range(NoteDoc *d, i64 lo, i64 hi, Str repl,
                      i64 cur_after, i64 anc_after, b32 has_sel_after, f64 now_sec) {
    if (!d) return 0;
    lo = i64_clamp(0, lo, d->total_bytes);
    hi = i64_clamp(lo, hi, d->total_bytes);
    if (hi == lo && repl.len <= 0) return 0;
    return doc_apply_edit(d, UNDO_OP_OTHER, lo, hi - lo,
                          repl.data, (i64)repl.len,
                          cur_after, anc_after, has_sel_after, now_sec, 0.0);
}

b32 doc_insert_text_code(NoteDoc *d, Str text, b32 code_mode, i32 indent_width, f64 now_sec) {
    if (!d) return 0;
    if (code_mode && text.len == 1 && !doc_sel_range(d, 0, 0)) {
        u8 ch = text.data[0];
        if (ch == '}' || ch == ']' || ch == ')') {
            i64 s = doc_offset_from_line(d, doc_line_from_offset(d, d->cursor));
            i64 del = doc_leading_ws_dedent_bytes(d, s, d->cursor, indent_width);
            if (del > 0) {
                i64 off = d->cursor - del, after = off + 1;
                return doc_apply_edit(d, UNDO_OP_OTHER, off, del, text.data, 1,
                                      after, after, 0, now_sec, 0.0);
            }
        }
    }
    return doc_insert_text(d, text, now_sec, 1);
}

b32 doc_paste_text(NoteDoc *d, Str text, f64 now_sec) {
    if (!d) return 0;
    i64 lo = 0, hi = 0;
    b32 has_sel = doc_sel_range(d, &lo, &hi);
    if (text.len <= 0 && !has_sel) return 0;
    if (text.len <= 0 || d->is_binary || (d->eol == NOTE_EOL_LF && !doc_str_has_cr(text))) {
        i64 after = lo + (i64)text.len;
        return doc_apply_edit(d, UNDO_OP_OTHER, lo, hi - lo, text.data, (i64)text.len,
                              after, after, 0, now_sec, 0.0);
    }
    i64 norm_len = 0;
    u8 *norm = doc_normalize_eol_alloc(text, d->eol, &norm_len);
    if (!norm) return 0;
    i64 after = lo + norm_len;
    b32 ok = doc_apply_edit(d, UNDO_OP_OTHER, lo, hi - lo, norm, norm_len,
                            after, after, 0, now_sec, 0.0);
    os_mem_free(norm);
    return ok;
}

b32 doc_backspace_smart(NoteDoc *d, b32 by_word, b32 to_line_start,
                        b32 smart_indent, i32 indent_width, f64 now_sec) {
    if (!d) return 0;
    i64 lo = 0, hi = 0;
    if (doc_sel_range(d, &lo, &hi)) {
        return doc_apply_edit(d, UNDO_OP_OTHER, lo, hi - lo, 0, 0, lo, lo, 0, now_sec, 0.0);
    }
    if (d->cursor <= 0) return 0;

    i64 target = d->cursor;
    b32 did_smart = 0;
    if (to_line_start) {
        i64 s = doc_offset_from_line(d, doc_line_from_offset(d, d->cursor));
        target = (d->cursor == s) ? doc_step_left(d, d->cursor) : s;
    } else if (by_word) {
        target = doc_word_left(d, d->cursor);
    } else {
        if (smart_indent && doc_byte_at(d, d->cursor - 1) == ' ') {
            i64 s = doc_offset_from_line(d, doc_line_from_offset(d, d->cursor));
            i64 del = doc_leading_ws_dedent_bytes(d, s, d->cursor, indent_width);
            if (del > 1) {
                target = d->cursor - del;
                did_smart = 1;
            }
        }
        if (!did_smart) target = doc_step_left(d, d->cursor);
    }
    if (target >= d->cursor) return 0;

    NoteUndoKind kind = (!by_word && !to_line_start && !did_smart) ? UNDO_OP_BACKSPACE : UNDO_OP_OTHER;
    return doc_apply_edit(d, kind, target, d->cursor - target, 0, 0, target, target, 0,
                          now_sec, (kind == UNDO_OP_BACKSPACE) ? DOC_COALESCE_SEC : 0.0);
}

b32 doc_backspace(NoteDoc *d, b32 by_word, b32 to_line_start, f64 now_sec) {
    return doc_backspace_smart(d, by_word, to_line_start, 0, DOC_DEFAULT_TAB_WIDTH, now_sec);
}

b32 doc_delete(NoteDoc *d, b32 by_word, f64 now_sec) {
    if (!d) return 0;
    i64 lo = 0, hi = 0;
    if (doc_sel_range(d, &lo, &hi)) {
        return doc_apply_edit(d, UNDO_OP_OTHER, lo, hi - lo, 0, 0, lo, lo, 0, now_sec, 0.0);
    }
    if (d->cursor >= d->total_bytes) return 0;

    i64 target = by_word ? doc_word_right(d, d->cursor) : doc_step_right(d, d->cursor);
    if (target <= d->cursor) return 0;
    NoteUndoKind kind = !by_word ? UNDO_OP_DELETE : UNDO_OP_OTHER;
    return doc_apply_edit(d, kind, d->cursor, target - d->cursor, 0, 0, d->cursor, d->cursor, 0,
                          now_sec, (kind == UNDO_OP_DELETE) ? DOC_COALESCE_SEC : 0.0);
}

b32 doc_insert_newline_code(NoteDoc *d, b32 auto_indent, b32 code_mode, b32 colon_indent,
                            i32 indent_width, b32 use_spaces, f64 now_sec) {
    if (!d) return 0;
    i64 lo = 0, hi = 0;
    doc_sel_range(d, &lo, &hi);

    u8 eol_b[DOC_EOL_MAX_LEN], indent[DOC_MAX_AUTO_INDENT];
    i64 eol_len = doc_eol_bytes(d->eol, eol_b), ind_len = 0, del_from = lo;
    b32 opens_block = 0, pair_split = 0;

    if (auto_indent) {
        i64 s = 0, e = 0;
        doc_line_bounds(d, doc_line_from_offset(d, lo), &s, &e, 0);
        ind_len = doc_collect_indent(d, s, lo, indent, DOC_MAX_AUTO_INDENT);

        if (code_mode) {
            i64 ind_end = doc_line_indent_end(d, s, e);
            if (lo > s && lo <= ind_end && hi == e) {
                del_from = s;
            } else {
                i64 prev_lim = i64_max(s, lo - (i64)DOC_NEWLINE_WS_SCAN_MAX), prev_p = lo;
                while (prev_p > prev_lim) {
                    u8 c = doc_byte_at(d, prev_p - 1);
                    if (c != ' ' && c != '\t') break;
                    prev_p--;
                }
                u8 prev_ch = (prev_p > s && prev_p > prev_lim) ? doc_byte_at(d, prev_p - 1) : 0;
                i64 next_lim = i64_min(e, hi + (i64)DOC_NEWLINE_WS_SCAN_MAX), next_p = hi;
                while (next_p < next_lim) {
                    u8 c = doc_byte_at(d, next_p);
                    if (c != ' ' && c != '\t') break;
                    next_p++;
                }
                u8 next_ch = (next_p < e && next_p < next_lim) ? doc_byte_at(d, next_p) : 0;
                if (prev_ch == '{' || prev_ch == '[' || prev_ch == '(' || (colon_indent && prev_ch == ':')) {
                    opens_block = 1;
                }
                if ((prev_ch == '{' && next_ch == '}') || (prev_ch == '[' && next_ch == ']') ||
                    (prev_ch == '(' && next_ch == ')')) {
                    pair_split = 1;
                }
            }
        }
    }

    i32 sw = i32_clamp(NOTE_TAB_MIN, indent_width, NOTE_TAB_MAX);
    i64 step_len = opens_block ? (use_spaces ? (i64)sw : 1) : 0;
    if (ind_len + step_len > DOC_MAX_AUTO_INDENT) step_len = 0;

    u8 buf[DOC_MAX_AUTO_INDENT * 2 + DOC_EOL_MAX_LEN * 2 + NOTE_TAB_MAX];
    i64 len = 0;
    mem_copy(buf + len, eol_b, (usize)eol_len);
    len += eol_len;
    if (ind_len > 0) {
        mem_copy(buf + len, indent, (usize)ind_len);
        len += ind_len;
    }
    if (step_len > 0) {
        if (use_spaces) mem_set(buf + len, ' ', (usize)step_len);
        else buf[len] = '\t';
        len += step_len;
    }
    i64 cur_after = del_from + len;
    if (pair_split) {
        mem_copy(buf + len, eol_b, (usize)eol_len);
        len += eol_len;
        if (ind_len > 0) {
            mem_copy(buf + len, indent, (usize)ind_len);
            len += ind_len;
        }
    }

    return doc_apply_edit(d, UNDO_OP_OTHER, del_from, hi - del_from, buf, len,
                          cur_after, cur_after, 0, now_sec, 0.0);
}

b32 doc_insert_newline(NoteDoc *d, b32 auto_indent, f64 now_sec) {
    return doc_insert_newline_code(d, auto_indent, 0, 0, DOC_DEFAULT_TAB_WIDTH, 1, now_sec);
}

b32 doc_insert_line_rel(NoteDoc *d, b32 above, b32 auto_indent, f64 now_sec) {
    if (!d) return 0;
    i64 s = 0, e = 0;
    doc_cursor_line_bounds(d, &s, &e, 0);

    u8 indent[DOC_MAX_AUTO_INDENT], eol_b[DOC_EOL_MAX_LEN], buf[DOC_MAX_AUTO_INDENT + DOC_EOL_MAX_LEN];
    i64 ind_len = auto_indent ? doc_collect_indent(d, s, e, indent, DOC_MAX_AUTO_INDENT) : 0;
    i64 eol_len = doc_eol_bytes(d->eol, eol_b);
    if (above) {
        if (ind_len > 0) mem_copy(buf, indent, (usize)ind_len);
        mem_copy(buf + ind_len, eol_b, (usize)eol_len);
        return doc_apply_edit(d, UNDO_OP_OTHER, s, 0, buf, ind_len + eol_len,
                              s + ind_len, s + ind_len, 0, now_sec, 0.0);
    }
    mem_copy(buf, eol_b, (usize)eol_len);
    if (ind_len > 0) mem_copy(buf + eol_len, indent, (usize)ind_len);
    i64 after = e + eol_len + ind_len;
    return doc_apply_edit(d, UNDO_OP_OTHER, e, 0, buf, eol_len + ind_len,
                          after, after, 0, now_sec, 0.0);
}

/* ---- Utilities ---- */

b32 doc_convert_eol(NoteDoc *d, NoteEol new_eol, f64 now_sec) {
    if (!d || new_eol >= NOTE_EOL_COUNT) return 0;
    if (d->total_bytes <= 0) {
        d->eol = new_eol;
        return 1;
    }
    if (d->total_bytes > UNDO_MAX_BLOB_BYTES) {
        d->eol = new_eol;
        doc_mark_edited(d);
        return 1;
    }

    u8 *raw = (u8 *)os_mem_alloc((usize)d->total_bytes);
    if (!raw) return 0;
    doc_read_bytes(d, 0, raw, d->total_bytes);
    i64 norm_len = 0;
    u8 *norm = doc_normalize_eol_alloc(str_make(raw, (isize)d->total_bytes), new_eol, &norm_len);
    if (!norm) {
        os_mem_free(raw);
        return 0;
    }

    b32 ok = 1;
    if (norm_len != d->total_bytes || !mem_eq(raw, norm, (usize)norm_len)) {
        i64 nc = i64_clamp(0, d->cursor, norm_len);
        while (nc > 0 && nc < norm_len && (norm[nc] & UTF8_CONT_MASK) == UTF8_CONT_TAG) nc--;
        if (nc > 0 && nc < norm_len && norm[nc - 1] == '\r' && norm[nc] == '\n') nc--;
        ok = doc_apply_edit(d, UNDO_OP_OTHER, 0, d->total_bytes, norm, norm_len,
                            nc, nc, 0, now_sec, 0.0);
    } else if (d->eol != new_eol) {
        d->eol = new_eol;
        d->edit_gen++;
        doc_refresh_dirty(d);
    }
    if (ok) d->eol = new_eol;
    os_mem_free(raw);
    os_mem_free(norm);
    return ok;
}

b32 doc_transform_case(NoteDoc *d, NoteCaseMode mode, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    i64 lo = 0, hi = 0;
    if (!doc_sel_range(d, &lo, &hi)) doc_expand_word_at(d, d->cursor, &lo, &hi);
    i64 len = hi - lo;
    if (len <= 0 || len > UNDO_MAX_BLOB_BYTES) return 0;

    u8 *buf = (u8 *)os_mem_alloc((usize)len);
    if (!buf) return 0;
    doc_read_bytes(d, lo, buf, len);

    b32 changed = 0, word_start = 1;
    for (i64 i = 0; i < len; ++i) {
        u8 c = buf[i], nc = c;
        if (mode == NOTE_CASE_UPPER) nc = ascii_upper(c);
        else if (mode == NOTE_CASE_LOWER) nc = ascii_lower(c);
        else if (ascii_is_alpha(c)) {
            nc = word_start ? ascii_upper(c) : ascii_lower(c);
            word_start = 0;
        } else word_start = !ascii_is_digit(c);
        if (nc != c) {
            buf[i] = nc;
            changed = 1;
        }
    }
    b32 ok = changed ? doc_apply_edit(d, UNDO_OP_OTHER, lo, len, buf, len,
                                      hi, lo, 1, now_sec, 0.0) : 0;
    os_mem_free(buf);
    return ok;
}

b32 doc_move_range(NoteDoc *d, i64 src_lo, i64 src_hi, i64 dst_off, b32 copy_only, f64 now_sec) {
    if (!d) return 0;
    src_lo = i64_clamp(0, src_lo, d->total_bytes);
    src_hi = i64_clamp(0, src_hi, d->total_bytes);
    dst_off = i64_clamp(0, dst_off, d->total_bytes);
    if (src_hi <= src_lo) return 0;
    if (!copy_only && dst_off >= src_lo && dst_off <= src_hi) {
        doc_restore_sel(d, dst_off, dst_off, 0);
        d->preferred_x = IDX_NONE;
        return 0;
    }

    i64 len = src_hi - src_lo;
    if (len > (i64)DOC_DRAG_MOVE_MAX_BYTES) return 0;
    i32 piece_need = DOC_APPLY_PIECES_RESERVE * (copy_only ? 1 : 2);
    if (d->piece_count > I32_MAX - piece_need) return 0;
    if (!doc_pieces_reserve(d, d->piece_count + piece_need)) return 0;
    if (!doc_add_reserve(d, len)) return 0;

    u8 *buf = (u8 *)os_mem_alloc((usize)len);
    if (!buf) return 0;
    i64 got = doc_read_bytes(d, src_lo, buf, len);
    if (got != len) {
        os_mem_free(buf);
        return 0;
    }

    b32 ok = 0;
    if (copy_only) {
        ok = doc_apply_edit(d, UNDO_OP_OTHER, dst_off, 0, buf, len,
                            dst_off + len, dst_off, 1, now_sec, 0.0);
    } else {
        i64 new_lo = (dst_off > src_hi) ? (dst_off - len) : dst_off;
        b32 can_swap = (d->on_swap != 0);
        d->suppress_edit_cb = can_swap;
        note_undo_begin_group(d);
        ok = doc_apply_edit(d, UNDO_OP_OTHER, src_lo, len, 0, 0,
                            src_lo, src_lo, 0, now_sec, 0.0);
        if (ok) {
            ok = doc_apply_edit(d, UNDO_OP_OTHER, new_lo, 0, buf, len,
                                new_lo + len, new_lo, 1, now_sec, 0.0);
            if (!ok) {
                (void)doc_raw_insert(d, src_lo, buf, len);
                if (d->undo) note_undo_clear(d->undo);
            }
        }
        note_undo_end_group(d);
        d->suppress_edit_cb = 0;
        if (ok && can_swap) {
            if (dst_off > src_hi) {
                d->on_swap(d->on_edit_ctx, d, src_lo, src_hi, src_hi, dst_off);
            } else {
                d->on_swap(d->on_edit_ctx, d, dst_off, src_lo, src_lo, src_hi);
            }
        }
    }
    os_mem_free(buf);
    return ok;
}

b32 doc_toggle_markdown_checkbox(NoteDoc *d, i64 line_idx, f64 now_sec) {
    if (!d) return 0;
    i64 total = doc_total_lines(d);
    if (line_idx < 0 || line_idx >= total) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 lstart = 0, lfull = 0;
    i64 lread = lbuf ? doc_read_line(d, line_idx, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull) : 0;
    if (!lbuf) {
        scratch_end(scratch);
        return 0;
    }

    i64 p = 0, after_marker = 0;
    while (p < lread && (lbuf[p] == ' ' || lbuf[p] == '\t')) p++;
    b32 has_list = 0;
    after_marker = p;
    if (p + 1 < lread && (lbuf[p] == '-' || lbuf[p] == '*' || lbuf[p] == '+') &&
        (lbuf[p + 1] == ' ' || lbuf[p + 1] == '\t' || lbuf[p + 1] == '[')) {
        has_list = 1;
        after_marker = (lbuf[p + 1] == '[') ? (p + 1) : (p + 2);
    } else {
        i64 d_end = p;
        while (d_end < lread && ascii_is_digit(lbuf[d_end])) d_end++;
        if (d_end > p && d_end + 1 < lread &&
            (lbuf[d_end] == '.' || lbuf[d_end] == ')') &&
            (lbuf[d_end + 1] == ' ' || lbuf[d_end + 1] == '\t')) {
            has_list = 1;
            after_marker = d_end + 2;
        }
    }

    b32 ok = 0, toggled = 0;
    i64 box = after_marker;
    while (box < lread && (lbuf[box] == ' ' || lbuf[box] == '\t')) box++;
    if (box + DOC_CHK_BOX_LEN <= lread && lbuf[box] == '[' && lbuf[box + 2] == ']' &&
        (lbuf[box + 1] == ' ' || lbuf[box + 1] == 'x' || lbuf[box + 1] == 'X') &&
        (box + DOC_CHK_BOX_LEN == lfull ||
         (box + DOC_CHK_BOX_LEN < lread &&
          lbuf[box + DOC_CHK_BOX_LEN] != '(' && lbuf[box + DOC_CHK_BOX_LEN] != '['))) {
        u8 repl = (lbuf[box + 1] == ' ') ? 'x' : ' ';
        ok = doc_apply_edit(d, UNDO_OP_OTHER, lstart + box + 1, 1, &repl, 1,
                            d->cursor, d->sel_anchor, d->has_sel, now_sec, 0.0);
        toggled = 1;
    }
    if (!toggled) {
        if (has_list && after_marker == p + 1) has_list = 0;
        static const u8 kFullIns[DOC_CHK_FULL_INS_LEN] = { '-', ' ', '[', ' ', ']', ' ' };
        i64 ins_off = lstart + (has_list ? after_marker : p);
        i64 ins_len = has_list ? DOC_CHK_BOX_INS_LEN : DOC_CHK_FULL_INS_LEN;
        i64 new_cur = d->cursor + ((d->cursor >= ins_off) ? ins_len : 0);
        i64 new_anc = d->sel_anchor + ((d->sel_anchor >= ins_off) ? ins_len : 0);
        ok = doc_apply_edit(d, UNDO_OP_OTHER, ins_off, 0, has_list ? (kFullIns + 2) : kFullIns,
                            ins_len, new_cur, new_anc, d->has_sel, now_sec, 0.0);
    }
    scratch_end(scratch);
    return ok;
}

#include "app/note_doc_batch.h"
#include "base/base_regex.h"

static void doc_clamp_scope(const NoteDoc *d, i64 range_lo, i64 range_hi, i64 *out_lo, i64 *out_hi) {
    *out_lo = i64_clamp(0, range_lo, d->total_bytes);
    *out_hi = (range_hi < 0) ? d->total_bytes : i64_clamp(*out_lo, range_hi, d->total_bytes);
}

b32 doc_replace_current_range_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                                 b32 whole_word, b32 preserve_case, i64 range_lo, i64 range_hi,
                                 f64 now_sec) {
    if (!d || !query.data || query.len <= 0) return 0;
    i64 r_lo = 0, r_hi = 0, lo = 0, hi = 0;
    doc_clamp_scope(d, range_lo, range_hi, &r_lo, &r_hi);
    b32 matched = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *sel = arena_push_raw(scratch.arena, u8, query.len);
    if (sel && doc_sel_range(d, &lo, &hi) && lo >= r_lo && hi <= r_hi && (hi - lo) == (i64)query.len) {
        doc_read_bytes(d, lo, sel, (i64)query.len);
        matched = doc_buf_match_at(sel, query.data, query.len, case_sensitive) &&
                  (!whole_word || doc_find_whole_word_ok(d, lo, hi, query));
    }
    if (!matched) {
        if (!doc_find_next_range_ex(d, query, d->cursor, case_sensitive, whole_word, 0, r_lo, r_hi, &lo, &hi)) {
            scratch_end(scratch);
            return 0;
        }
        if (sel && preserve_case) doc_read_bytes(d, lo, sel, (i64)query.len);
    }
    const u8 *ins_ptr = replacement.data;
    u8 *heap_rep = 0;
    if (preserve_case && sel && replacement.len > 0) {
        u8 *rb = (replacement.len <= DOC_SCRATCH_EDIT_LIMIT)
                     ? arena_push_raw(scratch.arena, u8, replacement.len)
                     : (heap_rep = (u8 *)os_mem_alloc((usize)replacement.len));
        if (rb) {
            doc_preserve_case_buf(str_make(sel, query.len), replacement.data, (i64)replacement.len, rb);
            ins_ptr = rb;
        }
    }
    i64 after = lo + (i64)replacement.len;
    b32 ok = doc_apply_edit(d, UNDO_OP_OTHER, lo, hi - lo, ins_ptr, (i64)replacement.len,
                            after, after, 0, now_sec, 0.0);
    if (heap_rep) os_mem_free(heap_rep);
    scratch_end(scratch);
    return ok;
}

b32 doc_replace_current_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive, b32 whole_word, f64 now_sec) {
    return doc_replace_current_range_ex(d, query, replacement, case_sensitive, whole_word, 0, 0, IDX_NONE, now_sec);
}
b32 doc_replace_current(NoteDoc *d, Str query, Str replacement, b32 case_sensitive, f64 now_sec) {
    return doc_replace_current_ex(d, query, replacement, case_sensitive, 0, now_sec);
}

/* ---- Streaming Line-by-Line Regex Find & Replace (PikeVM NFA) ---- */

static b32 doc_regex_compile(const NoteDoc *d, BaseRegex *re, Str pattern,
                             b32 case_sensitive, b32 *out_bad, char *err_out, isize err_cap) {
    if (out_bad) *out_bad = 0;
    if (err_out && err_cap > 0) err_out[0] = 0;
    if (!d || !pattern.data || pattern.len <= 0) return 0;
    if (!base_regex_compile(re, pattern, !case_sensitive, err_out, err_cap)) {
        if (out_bad) *out_bad = 1;
        return 0;
    }
    return 1;
}

static b32 doc_regex_word_ok(const NoteDoc *d, Str line, i64 lstart, i64 lfull, isize m0, isize m1) {
    if (m1 <= m0) return 1;
    if (doc_find_is_word_byte(line.data[m0]) && m0 > 0 && doc_find_is_word_byte(line.data[m0 - 1])) return 0;
    if (doc_find_is_word_byte(line.data[m1 - 1])) {
        if (m1 < line.len && doc_find_is_word_byte(line.data[m1])) return 0;
        if (m1 == line.len && (i64)m1 < lfull && doc_find_is_word_byte(doc_byte_at(d, lstart + m1))) return 0;
    }
    return 1;
}

static isize doc_regex_step_fail(Str line, isize m0) {
    if (m0 >= line.len) return line.len + 1;
    isize p = m0 + 1;
    while (p < line.len && (line.data[p] & UTF8_CONT_MASK) == UTF8_CONT_TAG) p++;
    return p;
}

static b32 doc_regex_find_line_fwd(const NoteDoc *d, const BaseRegex *re, Str line,
                                   i64 lstart, i64 lfull, isize pos, isize end_lim,
                                   b32 whole_word, BaseRegexSpan *caps, i32 *out_cnt) {
    while (pos <= line.len && pos <= end_lim) {
        if (!base_regex_find(re, line, pos, 1, (i64)line.len == lfull, caps, out_cnt)) return 0;
        if (caps[0].start > end_lim) return 0;
        if (caps[0].end <= end_lim &&
            (!whole_word || doc_regex_word_ok(d, line, lstart, lfull, caps[0].start, caps[0].end))) return 1;
        pos = doc_regex_step_fail(line, caps[0].start);
    }
    return 0;
}

static b32 doc_regex_line_last(const NoteDoc *d, const BaseRegex *re, Str line,
                               i64 lstart, i64 lfull, isize pos, isize start_lim,
                               isize end_lim, b32 whole_word, BaseRegexSpan *out_span) {
    b32 found = 0;
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    while (pos <= line.len && pos < start_lim && pos <= end_lim) {
        if (!doc_regex_find_line_fwd(d, re, line, lstart, lfull, pos, end_lim, whole_word, caps, 0)) break;
        if (caps[0].start >= start_lim) break;
        *out_span = caps[0];
        found = 1;
        pos = (caps[0].end > caps[0].start) ? caps[0].end : doc_regex_step_fail(line, caps[0].start);
    }
    return found;
}

static b32 doc_regex_find_re(const NoteDoc *d, const BaseRegex *re, i64 from_off,
                             b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                             u8 *lbuf, i64 *out_lo, i64 *out_hi) {
    i64 r_lo = 0, r_hi = 0;
    doc_clamp_scope(d, range_lo, range_hi, &r_lo, &r_hi);
    if (r_hi <= r_lo && r_hi < d->total_bytes) return 0;
    from_off = i64_clamp(r_lo, from_off, r_hi);
    doc_ensure_indexed_through_off((NoteDoc *)d, r_hi);
    i64 first_ln = doc_line_from_offset(d, r_lo), last_ln = doc_line_from_offset(d, r_hi);
    i64 start_ln = doc_line_from_offset(d, from_off);
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    for (i32 pass = 0; pass < 2; ++pass) {
        if (!backward && pass == 1 && from_off <= r_lo) break;
        i64 ln = !backward ? (pass == 0 ? start_ln : first_ln) : (pass == 0 ? start_ln : last_ln);
        i64 end_ln = !backward ? (pass == 0 ? last_ln + 1 : start_ln + 1)
                               : (pass == 0 ? first_ln - 1 : start_ln - 1);
        for (; ln != end_ln; ln += (backward ? -1 : 1)) {
            i64 lstart = 0, lfull = 0;
            i64 lread = doc_read_line(d, ln, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
            if (ln == last_ln && r_hi == lstart && r_hi > r_lo) continue;
            isize r_s = (isize)i64_clamp(0, r_lo - lstart, lread + 1);
            isize r_e = (isize)i64_clamp(0, r_hi - lstart, lread);
            if (r_s > r_e) continue;
            Str line = str_make(lbuf, (isize)lread);
            b32 hit = 0;
            if (!backward) {
                if (pass == 0 && ln == start_ln && from_off > lstart + r_e) continue;
                isize s_off = (pass == 0 && ln == start_ln) ? (isize)i64_clamp(r_s, from_off - lstart, r_e + 1) : r_s;
                hit = doc_regex_find_line_fwd(d, re, line, lstart, lfull, s_off, r_e, whole_word, caps, 0) &&
                      !(pass == 1 && ln == start_ln && lstart + caps[0].start >= from_off);
            } else {
                if (pass == 1 && ln == start_ln && from_off > lstart + r_e) continue;
                isize s_off = (pass == 1 && ln == start_ln) ? (isize)i64_clamp(r_s, from_off - lstart, r_e + 1) : r_s;
                isize s_lim = (pass == 0 && ln == start_ln) ? (isize)i64_clamp(0, from_off - lstart, r_e + 1) : (r_e + 1);
                hit = doc_regex_line_last(d, re, line, lstart, lfull, s_off, s_lim, r_e, whole_word, &caps[0]);
            }
            if (hit) {
                *out_lo = lstart + caps[0].start;
                *out_hi = lstart + caps[0].end;
                return 1;
            }
        }
    }
    return 0;
}

static b32 doc_regex_match_line(const NoteDoc *d, const BaseRegex *re, i64 lo, i64 hi,
                                b32 whole_word, b32 exact, u8 *lbuf, i64 *out_lread,
                                BaseRegexSpan *caps, i32 *out_cnt) {
    i64 lstart = 0, lfull = 0;
    i64 lread = doc_read_line(d, doc_line_from_offset(d, lo), lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
    *out_lread = lread;
    Str line = str_make(lbuf, (isize)lread);
    if (lo < lstart || hi > lstart + lread) return 0;
    if (!base_regex_find(re, line, (isize)(lo - lstart), 1, lread == lfull, caps, out_cnt)) return 0;
    if (exact && (caps[0].start != (isize)(lo - lstart) || caps[0].end != (isize)(hi - lstart))) return 0;
    return (!whole_word || doc_regex_word_ok(d, line, lstart, lfull, caps[0].start, caps[0].end)) ? 1 : 0;
}

static b32 doc_regex_expand_gb(DocGrowBuf *gb, Str repl, Str text,
                               const BaseRegexSpan *caps, i32 cnt, b32 preserve_case) {
    isize need = base_regex_expand_replace(repl, text, caps, cnt, 0, 0);
    if (need <= 0) return 1;
    if (!doc_gb_reserve(gb, (i64)need + 1)) return 0;
    i64 base_len = gb->len;
    isize got = base_regex_expand_replace(repl, text, caps, cnt,
                                          (char *)(gb->data + base_len), need + 1);
    if (preserve_case && got > 0 && caps && cnt > 0 && caps[0].start >= 0 &&
        caps[0].end > caps[0].start && caps[0].end <= text.len) {
        doc_preserve_case_buf(str_slice(text, caps[0].start, caps[0].end),
                              gb->data + base_len, (i64)got, gb->data + base_len);
    }
    gb->len = base_len + (i64)got;
    return 1;
}

b32 doc_find_next_regex_ex(const NoteDoc *d, Str pattern, i64 from_off, b32 case_sensitive,
                           b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                           i64 *out_lo, i64 *out_hi, b32 *out_bad_regex,
                           char *err_out, isize err_cap) {
    BaseRegex re;
    if (!doc_regex_compile(d, &re, pattern, case_sensitive, out_bad_regex, err_out, err_cap)) return 0;
    ArenaTemp scr = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scr.arena, u8, NOTE_LINE_READ_CAP);
    i64 lo = 0, hi = 0;
    b32 found = lbuf ? doc_regex_find_re(d, &re, from_off, whole_word, backward, range_lo, range_hi,
                                         lbuf, &lo, &hi) : 0;
    base_regex_free(&re);
    scratch_end(scr);
    if (!found) return 0;
    if (out_lo) *out_lo = lo;
    if (out_hi) *out_hi = hi;
    return 1;
}
b32 doc_find_next_regex(const NoteDoc *d, Str pattern, i64 from_off, b32 case_sensitive,
                        b32 backward, i64 *out_lo, i64 *out_hi, b32 *out_bad_regex) {
    return doc_find_next_regex_ex(d, pattern, from_off, case_sensitive, 0, backward, 0, IDX_NONE,
                                  out_lo, out_hi, out_bad_regex, 0, 0);
}

i32 doc_count_matches_regex_ex(const NoteDoc *d, Str pattern, b32 case_sensitive,
                               b32 whole_word, i64 range_lo, i64 range_hi, i32 cap,
                               b32 *out_bad_regex, char *err_out, isize err_cap) {
    BaseRegex re;
    if (!doc_regex_compile(d, &re, pattern, case_sensitive, out_bad_regex, err_out, err_cap)) return 0;
    if (cap <= 0) cap = NOTE_MAX_FIND_COUNT;
    i64 r_lo = 0, r_hi = 0;
    doc_clamp_scope(d, range_lo, range_hi, &r_lo, &r_hi);
    if (r_hi <= r_lo && r_hi < d->total_bytes) {
        base_regex_free(&re);
        return 0;
    }
    ArenaTemp scr = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scr.arena, u8, NOTE_LINE_READ_CAP);
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    doc_ensure_indexed_through_off((NoteDoc *)d, r_hi);
    i64 first_ln = doc_line_from_offset(d, r_lo), last_ln = doc_line_from_offset(d, r_hi), scanned = 0;
    i32 count = 0;
    for (i64 ln = first_ln; lbuf && ln <= last_ln && count < cap && scanned < DOC_FIND_COUNT_MAX_BYTES; ++ln) {
        i64 lstart = 0, lfull = 0;
        i64 lread = doc_read_line(d, ln, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
        scanned += lfull + 1;
        if (ln == last_ln && r_hi == lstart && r_hi > r_lo) break;
        isize r_s = (isize)i64_clamp(0, r_lo - lstart, lread + 1);
        isize r_e = (isize)i64_clamp(0, r_hi - lstart, lread);
        Str line = str_make(lbuf, (isize)lread);
        for (isize pos = r_s; pos <= r_e && count < cap;) {
            if (!doc_regex_find_line_fwd(d, &re, line, lstart, lfull, pos, r_e, whole_word, caps, 0)) break;
            count++;
            pos = (caps[0].end > caps[0].start) ? caps[0].end : doc_regex_step_fail(line, caps[0].start);
        }
    }
    base_regex_free(&re);
    scratch_end(scr);
    return count;
}
i32 doc_count_matches_regex(const NoteDoc *d, Str pattern, b32 case_sensitive, i32 cap, b32 *out_bad_regex) {
    return doc_count_matches_regex_ex(d, pattern, case_sensitive, 0, 0, IDX_NONE, cap, out_bad_regex, 0, 0);
}

b32 doc_replace_current_regex_ex(NoteDoc *d, Str pattern, Str replacement,
                                 b32 case_sensitive, b32 whole_word, b32 preserve_case,
                                 i64 range_lo, i64 range_hi, f64 now_sec,
                                 b32 *out_bad_regex, char *err_out, isize err_cap) {
    BaseRegex re;
    if (!doc_regex_compile(d, &re, pattern, case_sensitive, out_bad_regex, err_out, err_cap)) return 0;
    i64 r_lo = 0, r_hi = 0, lo = 0, hi = 0, lread = 0;
    doc_clamp_scope(d, range_lo, range_hi, &r_lo, &r_hi);
    ArenaTemp scr = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scr.arena, u8, NOTE_LINE_READ_CAP);
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    i32 cnt = 0;
    b32 matched = (lbuf && doc_sel_range(d, &lo, &hi) && lo >= r_lo && hi <= r_hi &&
                   doc_regex_match_line(d, &re, lo, hi, whole_word, 1, lbuf, &lread, caps, &cnt));
    if (!matched && lbuf && doc_regex_find_re(d, &re, d->cursor, whole_word, 0, r_lo, r_hi, lbuf, &lo, &hi)) {
        matched = doc_regex_match_line(d, &re, lo, hi, whole_word, 0, lbuf, &lread, caps, &cnt);
    }
    b32 ok = 0;
    if (matched) {
        DocGrowBuf gb = { 0, 0, 0, (i64)DOC_BATCH_MAX_BYTES, 0 };
        if (doc_regex_expand_gb(&gb, replacement, str_make(lbuf, (isize)lread), caps, cnt, preserve_case)) {
            ok = doc_apply_edit(d, UNDO_OP_OTHER, lo, hi - lo, gb.data, gb.len,
                                lo + gb.len, lo + gb.len, 0, now_sec, 0.0);
        }
        os_mem_free(gb.data);
    }
    base_regex_free(&re);
    scratch_end(scr);
    return ok;
}
b32 doc_replace_current_regex(NoteDoc *d, Str pattern, Str replacement,
                              b32 case_sensitive, f64 now_sec, b32 *out_bad_regex) {
    return doc_replace_current_regex_ex(d, pattern, replacement, case_sensitive, 0, 0,
                                        0, IDX_NONE, now_sec, out_bad_regex, 0, 0);
}

i32 doc_replace_all_regex_ex(NoteDoc *d, Str pattern, Str replacement,
                             b32 case_sensitive, b32 whole_word, b32 preserve_case,
                             i64 range_lo, i64 range_hi, f64 now_sec,
                             b32 *out_bad_regex, char *err_out, isize err_cap) {
    BaseRegex re;
    if (!doc_regex_compile(d, &re, pattern, case_sensitive, out_bad_regex, err_out, err_cap)) return 0;
    i64 r_lo = 0, r_hi = 0;
    doc_clamp_scope(d, range_lo, range_hi, &r_lo, &r_hi);
    if ((r_hi - r_lo) > DOC_BATCH_MAX_BYTES || (r_hi <= r_lo && r_hi < d->total_bytes) ||
        replacement.len < 0 || (replacement.len > 0 && !replacement.data)) {
        base_regex_free(&re);
        return 0;
    }
    ArenaTemp scr = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scr.arena, u8, NOTE_LINE_READ_CAP);
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    DocGrowBuf out = { 0, 0, 0, (i64)DOC_BATCH_MAX_BYTES, 0 };
    doc_ensure_indexed_through_off((NoteDoc *)d, r_hi);
    i64 first_ln = doc_line_from_offset(d, r_lo), last_ln = doc_line_from_offset(d, r_hi);
    i64 emitted = r_lo, last_after = 0;
    i32 count = 0;
    for (i64 ln = first_ln; lbuf && ln <= last_ln && !out.failed; ++ln) {
        i64 lstart = 0, lfull = 0;
        i64 lread = doc_read_line(d, ln, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
        if (ln == last_ln && r_hi == lstart && r_hi > r_lo) break;
        isize r_s = (isize)i64_clamp(0, r_lo - lstart, lread + 1);
        isize r_e = (isize)i64_clamp(0, r_hi - lstart, lread);
        Str line = str_make(lbuf, (isize)lread);
        for (isize pos = r_s; pos <= r_e && !out.failed;) {
            i32 cnt = 0;
            if (!doc_regex_find_line_fwd(d, &re, line, lstart, lfull, pos, r_e, whole_word, caps, &cnt)) break;
            i64 mlo = lstart + caps[0].start, mhi = lstart + caps[0].end;
            if (count == 0 && !doc_gb_reserve(&out, i64_min(r_hi - r_lo, (i64)DOC_BATCH_MAX_BYTES))) break;
            if (!doc_gb_append_doc(&out, d, emitted, mlo - emitted) ||
                !doc_regex_expand_gb(&out, replacement, line, caps, cnt, preserve_case)) break;
            last_after = out.len;
            emitted = mhi;
            if (count < I32_MAX) count++;
            pos = (caps[0].end > caps[0].start) ? caps[0].end : doc_regex_step_fail(line, caps[0].start);
        }
    }
    b32 ok = (count > 0 && !out.failed && doc_gb_append_doc(&out, d, emitted, r_hi - emitted))
        ? doc_apply_edit(d, UNDO_OP_OTHER, r_lo, r_hi - r_lo, out.data, out.len,
                         r_lo + last_after, r_lo + last_after, 0, now_sec, 0.0) : 0;
    os_mem_free(out.data);
    base_regex_free(&re);
    scratch_end(scr);
    return ok ? count : 0;
}
i32 doc_replace_all_regex(NoteDoc *d, Str pattern, Str replacement,
                          b32 case_sensitive, f64 now_sec, b32 *out_bad_regex) {
    return doc_replace_all_regex_ex(d, pattern, replacement, case_sensitive, 0, 0,
                                    0, IDX_NONE, now_sec, out_bad_regex, 0, 0);
}
