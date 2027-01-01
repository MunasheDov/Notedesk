#pragma once

/*
 * app/note_multicursor_ext.h — Multi-Cursor Editing, Line Ops, Navigation & Key Dispatch (Pure C11).
 * Included at the end of app/note_multicursor.h.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

/* ---- Shared Line, EOL, Clipboard & Slot Shift Helpers ---- */

static i64 note_mc_line_indent_end(const NoteDoc *d, i64 ls, i64 le) {
    i64 ind = ls;
    i64 lim = i64_min(le, ls + (i64)NOTE_LINE_READ_CAP);
    while (ind < lim) {
        u8 c = doc_byte_at(d, ind);
        if (c != ' ' && c != '\t') break;
        ind++;
    }
    return ind;
}

static b32 note_mc_split_smart_lines(Str text, i32 expected, Str *out_parts) {
    if (expected <= 1 || !text.data || text.len <= 0) return 0;
    i32 count = 0;
    isize start = 0;
    b32 any_nonempty = 0;
    for (isize i = 0; i <= text.len; ++i) {
        b32 is_end = (i == text.len) ? 1 : 0;
        b32 is_nl = (!is_end && (text.data[i] == '\n' || text.data[i] == '\r')) ? 1 : 0;
        if (is_end || is_nl) {
            if (count >= expected) return 0;
            Str part = str_make(text.data + start, i - start);
            if (part.len > 0) any_nonempty = 1;
            out_parts[count++] = part;
            if (!is_end && text.data[i] == '\r' && i + 1 < text.len && text.data[i + 1] == '\n') i++;
            start = i + 1;
        }
    }
    return (count == expected && any_nonempty) ? 1 : 0;
}

static u8 *note_mc_normalize_eol_alloc(Str src, NoteEol eol, i64 *out_len) {
    if (out_len) *out_len = 0;
    if (!src.data || src.len <= 0) return 0;
    if ((i64)src.len > (I64_MAX - NOTE_MC_SEARCH_EXTRA) / 2) return 0;
    Str eol_s = note_mc_eol_str(eol);
    i64 cap = (eol == NOTE_EOL_CRLF) ? ((i64)src.len * 2 + 2) : ((i64)src.len + 2);
    u8 *dst = (u8 *)os_mem_alloc((usize)cap);
    if (!dst) return 0;
    i64 n = 0;
    for (isize i = 0; i < src.len; ++i) {
        u8 c = src.data[i];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < src.len && src.data[i + 1] == '\n') i++;
            for (isize k = 0; k < eol_s.len; ++k) dst[n++] = eol_s.data[k];
        } else {
            dst[n++] = c;
        }
    }
    if (out_len) *out_len = n;
    return dst;
}

static void note_mc_finish_edits(NoteTab *tab, NoteMcSlot *slots,
                                 const i64 *local_pos, const i64 *deltas, i32 total) {
    i64 shift = 0;
    for (i32 i = 0; i < total; ++i) {
        i64 pos = local_pos[i] + shift;
        slots[i].cur = pos;
        slots[i].anc = pos;
        slots[i].has_sel = 0;
        shift += deltas[i];
    }
    note_mc_commit_slots(tab, slots, total);
}

static void note_mc_shift_slots_ins(NoteMcSlot *slots, i32 total, i64 off, i64 ins_len) {
    for (i32 i = 0; i < total; ++i) {
        if (slots[i].cur >= off) slots[i].cur += ins_len;
        if (slots[i].has_sel) {
            if (slots[i].anc >= off) slots[i].anc += ins_len;
        } else {
            slots[i].anc = slots[i].cur;
        }
    }
}

static void note_mc_shift_slots_del(NoteMcSlot *slots, i32 total, i64 off, i64 del_len) {
    for (i32 i = 0; i < total; ++i) {
        if (slots[i].cur > off) slots[i].cur -= i64_min(slots[i].cur - off, del_len);
        if (slots[i].has_sel) {
            if (slots[i].anc > off) slots[i].anc -= i64_min(slots[i].anc - off, del_len);
            if (slots[i].cur == slots[i].anc) slots[i].has_sel = 0;
        } else {
            slots[i].anc = slots[i].cur;
        }
    }
}

static b32 note_mc_copy_ranges_to_clip(const NoteDoc *d, const i64 *los, const i64 *his, i32 total) {
    i64 out_cap = 0;
    b32 any_nonempty = 0;
    for (i32 i = 0; i < total; ++i) {
        i64 span = his[i] - los[i];
        if (span > 0) any_nonempty = 1;
        if (out_cap > (i64)NOTE_MC_COPY_MAX_LEN - span - 1) return 0;
        out_cap += span + ((i > 0) ? 1 : 0);
    }
    if (!any_nonempty || out_cap <= 0) return 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)(out_cap + 1));
    if (!buf) return 0;
    i64 pos = 0;
    for (i32 i = 0; i < total; ++i) {
        if (i > 0) buf[pos++] = '\n';
        i64 span = his[i] - los[i];
        if (span > 0) pos += doc_read_bytes(d, los[i], buf + pos, span);
    }
    buf[pos] = 0;
    os_clipboard_set(str_make(buf, (isize)pos));
    os_mem_free(buf);
    return 1;
}

/* ---- Smart-Wrap, Insert, Paste, Enter & Delete ---- */

static b32 note_mc_wrap_pair_char(SynLang lang, u8 ch, u8 *out_open, u8 *out_close) {
    u8 close = ch;
    if (ch == '(') close = ')';
    else if (ch == '[') close = ']';
    else if (ch == '{') close = '}';
    else if (ch != '"' && ch != '\'' && ch != '`' &&
             !(lang == SYN_LANG_MARKDOWN && (ch == '*' || ch == '_' || ch == '~'))) {
        return 0;
    }
    *out_open = ch;
    *out_close = close;
    return 1;
}

static b32 note_mc_try_smart_wrap(const NoteApp *app, NoteTab *tab, Str text, f64 now_sec) {
    if (!app || !app->smart_wrap_selection || !tab || tab->doc.is_binary || text.len != 1) return 0;
    u8 open_ch = 0;
    u8 close_ch = 0;
    if (!note_mc_wrap_pair_char(tab->lang, text.data[0], &open_ch, &close_ch)) return 0;

    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *new_lo = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *new_hi = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    b32 *fwd = arena_push_raw(scratch.arena, b32, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);

    b32 any_sel = 0;
    for (i32 i = 0; i < total; ++i) {
        if (slots[i].has_sel && note_mc_slot_hi(slots[i]) > note_mc_slot_lo(slots[i])) {
            any_sel = 1;
            break;
        }
    }
    if (!any_sel) {
        scratch_end(scratch);
        return 0;
    }

    Str s_open = str_make(&open_ch, 1);
    Str s_close = str_make(&close_ch, 1);
    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 i = total - 1; i >= 0; --i) {
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        fwd[i] = (slots[i].cur >= slots[i].anc) ? 1 : 0;
        i64 before_b = d->total_bytes;
        if (slots[i].has_sel && hi > lo) {
            if (doc_replace_range(d, hi, hi, s_close, hi + 1, hi + 1, 0, now_sec)) any_edit = 1;
            if (doc_replace_range(d, lo, lo, s_open, hi + 1, lo + 1, 1, now_sec)) any_edit = 1;
            new_lo[i] = lo + 1;
            new_hi[i] = hi + 1;
        } else {
            if (doc_replace_range(d, lo, lo, s_open, lo + 1, lo + 1, 0, now_sec)) any_edit = 1;
            new_lo[i] = lo + 1;
            new_hi[i] = lo + 1;
        }
        deltas[i] = d->total_bytes - before_b;
    }
    note_undo_end_group(d);

    i64 shift = 0;
    for (i32 i = 0; i < total; ++i) {
        i64 lo = new_lo[i] + shift;
        i64 hi = new_hi[i] + shift;
        slots[i].anc = (hi > lo) ? (fwd[i] ? lo : hi) : lo;
        slots[i].cur = (hi > lo) ? (fwd[i] ? hi : lo) : lo;
        slots[i].has_sel = (hi > lo) ? 1 : 0;
        shift += deltas[i];
    }
    note_mc_commit_slots(tab, slots, total);
    scratch_end(scratch);
    return any_edit;
}

static b32 note_mc_insert_raw(NoteTab *tab, Str text, b32 normalize_eol, f64 now_sec) {
    if (!tab || tab->is_diff) return 0;
    if (note_mc_count(tab) <= 1) {
        return normalize_eol
            ? doc_paste_text(&tab->doc, text, now_sec)
            : doc_insert_text(&tab->doc, text, now_sec, 1);
    }

    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *local_pos = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    Str *parts = arena_push_raw(scratch.arena, Str, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);
    b32 smart = note_mc_split_smart_lines(text, total, parts);

    u8 *norm_buf = 0;
    Str full_piece = text;
    if (!smart && normalize_eol && !d->is_binary && text.len > 0) {
        i64 norm_len = 0;
        norm_buf = note_mc_normalize_eol_alloc(text, d->eol, &norm_len);
        if (norm_buf) full_piece = str_make(norm_buf, (isize)norm_len);
    }

    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 i = total - 1; i >= 0; --i) {
        Str piece = smart ? parts[i] : full_piece;
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        i64 before_b = d->total_bytes;
        d->sel_anchor = lo;
        d->cursor = hi;
        d->has_sel = (hi > lo) ? 1 : 0;
        if ((piece.len > 0 || d->has_sel) && doc_insert_text(d, piece, now_sec, 0)) any_edit = 1;
        local_pos[i] = d->cursor;
        deltas[i] = d->total_bytes - before_b;
    }
    note_undo_end_group(d);

    os_mem_free(norm_buf);
    note_mc_finish_edits(tab, slots, local_pos, deltas, total);
    scratch_end(scratch);
    return any_edit;
}

static b32 note_mc_insert_text(NoteApp *app, NoteTab *tab, Str text, f64 now_sec) {
    if (!tab || tab->is_diff) return 0;
    if (note_mc_count(tab) > 1 && note_mc_try_smart_wrap(app, tab, text, now_sec)) return 1;
    return note_mc_insert_raw(tab, text, 0, now_sec);
}

static b32 note_mc_paste_text(NoteApp *app, NoteTab *tab, Str text, f64 now_sec) {
    (void)app;
    return note_mc_insert_raw(tab, text, 1, now_sec);
}

static b32 note_mc_enter(NoteApp *app, NoteTab *tab, b32 ctrl, b32 shift, f64 now_sec) {
    if (!app || !tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    b32 code_mode = (tab->lang != SYN_LANG_PLAIN && !d->is_binary) ? 1 : 0;
    b32 colon_ind = (tab->lang == SYN_LANG_PYTHON) ? 1 : 0;
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    b32 eff_sp = note_tab_effective_use_spaces(app, tab);

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *local_pos = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);

    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 i = total - 1; i >= 0; --i) {
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        i64 before_b = d->total_bytes;
        d->sel_anchor = lo;
        d->cursor = hi;
        d->has_sel = (hi > lo) ? 1 : 0;
        b32 ok = 0;
        if (ctrl) {
            ok = doc_insert_line_rel(d, shift, app->auto_indent, now_sec);
        } else {
            b32 allow_code = code_mode;
            if (allow_code && i > 0) {
                i64 ls = doc_offset_from_line(d, doc_line_from_offset(d, lo));
                if (note_mc_slot_hi(slots[i - 1]) > ls) allow_code = 0;
            }
            ok = doc_insert_newline_code(d, app->auto_indent, allow_code, colon_ind,
                                         eff_tw, eff_sp, now_sec);
        }
        if (ok) any_edit = 1;
        local_pos[i] = d->cursor;
        deltas[i] = d->total_bytes - before_b;
    }
    note_undo_end_group(d);

    note_mc_finish_edits(tab, slots, local_pos, deltas, total);
    scratch_end(scratch);
    return any_edit;
}

static b32 note_mc_delete_common(NoteTab *tab, b32 is_backspace, b32 by_word,
                                 b32 to_line_start, f64 now_sec) {
    if (!tab || tab->is_diff) return 0;
    if (note_mc_count(tab) <= 1) {
        return is_backspace
            ? doc_backspace(&tab->doc, by_word, to_line_start, now_sec)
            : doc_delete(&tab->doc, by_word, now_sec);
    }

    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *local_pos = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);

    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 i = total - 1; i >= 0; --i) {
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        i64 before_b = d->total_bytes;
        i64 del_lo = lo;
        i64 del_hi = hi;

        if (hi <= lo) {
            if (is_backspace) {
                i64 target = lo;
                if (to_line_start) {
                    i64 ls = doc_offset_from_line(d, doc_line_from_offset(d, lo));
                    target = (lo == ls) ? doc_step_left(d, lo) : ls;
                } else {
                    target = by_word ? doc_word_left(d, lo) : doc_step_left(d, lo);
                }
                if (i > 0 && target < note_mc_slot_hi(slots[i - 1])) target = note_mc_slot_hi(slots[i - 1]);
                del_lo = target;
            } else {
                i64 target = by_word ? doc_word_right(d, lo) : doc_step_right(d, lo);
                if (i + 1 < total && target > note_mc_slot_lo(slots[i + 1])) target = note_mc_slot_lo(slots[i + 1]);
                del_hi = target;
            }
        }

        if (del_hi > del_lo) {
            d->sel_anchor = del_lo;
            d->cursor = del_hi;
            d->has_sel = 1;
            if (is_backspace ? doc_backspace(d, 0, 0, now_sec) : doc_delete(d, 0, now_sec)) any_edit = 1;
        } else {
            d->cursor = lo;
            d->sel_anchor = lo;
            d->has_sel = 0;
        }
        local_pos[i] = d->cursor;
        deltas[i] = d->total_bytes - before_b;
    }
    note_undo_end_group(d);

    note_mc_finish_edits(tab, slots, local_pos, deltas, total);
    scratch_end(scratch);
    return any_edit;
}

/* ---- Clipboard Copy & Cut ---- */

static void note_mc_copy(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *los = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *his = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    note_mc_sort_asc(slots, total);
    for (i32 i = 0; i < total; ++i) {
        los[i] = note_mc_slot_lo(slots[i]);
        his[i] = note_mc_slot_hi(slots[i]);
    }
    (void)note_mc_copy_ranges_to_clip(&tab->doc, los, his, total);
    scratch_end(scratch);
}

static b32 note_mc_cut(NoteApp *app, NoteTab *tab, f64 now_sec) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *clip_lo = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *clip_hi = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *del_lo = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *del_hi = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *local_pos = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);

    b32 any_del = 0;
    for (i32 i = 0; i < total; ++i) {
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        if (slots[i].has_sel && hi > lo) {
            clip_lo[i] = lo;
            clip_hi[i] = hi;
            del_lo[i] = lo;
            del_hi[i] = hi;
        } else {
            i64 ln = doc_line_from_offset(d, lo);
            i64 ls = 0;
            i64 le = 0;
            i64 lnext = 0;
            doc_line_bounds(d, ln, &ls, &le, &lnext);
            clip_lo[i] = ls;
            clip_hi[i] = le;
            del_lo[i] = ls;
            del_hi[i] = lnext;
            if (lnext == le && ls > 0) {
                doc_line_bounds(d, ln - 1, 0, &del_lo[i], 0);
                del_hi[i] = le;
            }
        }
        if (i > 0 && del_lo[i] < del_hi[i - 1]) {
            del_lo[i] = del_hi[i - 1];
            if (del_hi[i] < del_lo[i]) del_hi[i] = del_lo[i];
        }
        if (del_hi[i] > del_lo[i]) any_del = 1;
    }

    (void)note_mc_copy_ranges_to_clip(d, clip_lo, clip_hi, total);

    b32 any_edit = 0;
    if (any_del) {
        note_undo_begin_group(d);
        for (i32 i = total - 1; i >= 0; --i) {
            i64 before_b = d->total_bytes;
            if (del_hi[i] > del_lo[i]) {
                if (doc_replace_range(d, del_lo[i], del_hi[i], STR_EMPTY,
                                      del_lo[i], del_lo[i], 0, now_sec)) any_edit = 1;
                local_pos[i] = del_lo[i];
            } else {
                local_pos[i] = note_mc_slot_lo(slots[i]);
            }
            deltas[i] = d->total_bytes - before_b;
        }
        note_undo_end_group(d);
        note_mc_finish_edits(tab, slots, local_pos, deltas, total);
    }

    scratch_end(scratch);
    return any_edit;
}

/* ---- Multi-Cursor Line Operations (Indent, Comment, Delete, Move, Duplicate) ---- */

static b32 note_mc_indent(NoteApp *app, NoteTab *tab, b32 outdent, f64 now_sec) {
    if (!app || !tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    i32 tw = i32_clamp(NOTE_TAB_MIN, note_tab_effective_tab_width(app, tab), NOTE_TAB_MAX);
    b32 use_sp = note_tab_effective_use_spaces(app, tab);

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);

    b32 any_sel = 0;
    for (i32 i = 0; i < total; ++i) {
        if (slots[i].has_sel && note_mc_slot_hi(slots[i]) > note_mc_slot_lo(slots[i])) {
            any_sel = 1;
            break;
        }
    }

    u8 tab_buf[NOTE_TAB_MAX];
    b32 any_edit = 0;
    if (!outdent && !any_sel) {
        i64 *local_pos = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
        i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
        note_undo_begin_group(d);
        for (i32 i = total - 1; i >= 0; --i) {
            i64 lo = slots[i].cur;
            i64 ins_len = 1;
            if (use_sp) {
                i32 sp = tw - (i32)(doc_col_from_offset(d, lo) % (i64)tw);
                if (sp <= 0) sp = tw;
                mem_set(tab_buf, ' ', (usize)sp);
                ins_len = sp;
            } else {
                tab_buf[0] = '\t';
            }
            i64 before_b = d->total_bytes;
            if (doc_replace_range(d, lo, lo, str_make(tab_buf, (isize)ins_len),
                                  lo + ins_len, lo + ins_len, 0, now_sec)) any_edit = 1;
            local_pos[i] = lo + ins_len;
            deltas[i] = d->total_bytes - before_b;
        }
        note_undo_end_group(d);
        note_mc_finish_edits(tab, slots, local_pos, deltas, total);
        scratch_end(scratch);
        return any_edit;
    }

    NoteMcLineSpan *spans = arena_push_raw(scratch.arena, NoteMcLineSpan, NOTE_MC_TOTAL_MAX);
    i32 scnt = note_mc_collect_line_spans(d, slots, total, spans, NOTE_MC_TOTAL_MAX, 1);
    i64 ind_len = use_sp ? (i64)tw : 1;
    if (use_sp) mem_set(tab_buf, ' ', (usize)tw);
    else tab_buf[0] = '\t';
    Str ind_str = str_make(tab_buf, (isize)ind_len);

    note_undo_begin_group(d);
    for (i32 si = scnt - 1; si >= 0; --si) {
        for (i64 ln = spans[si].last; ln >= spans[si].first; --ln) {
            i64 ls = 0;
            i64 le = 0;
            doc_line_bounds(d, ln, &ls, &le, 0);
            if (outdent) {
                i64 del = 0;
                if (ls < le && doc_byte_at(d, ls) == '\t') {
                    del = 1;
                } else {
                    while (ls + del < le && del < (i64)tw && doc_byte_at(d, ls + del) == ' ') del++;
                }
                if (del > 0 && doc_replace_range(d, ls, ls + del, STR_EMPTY, ls, ls, 0, now_sec)) {
                    note_mc_shift_slots_del(slots, total, ls, del);
                    any_edit = 1;
                }
            } else if (doc_replace_range(d, ls, ls, ind_str, ls + ind_len, ls + ind_len, 0, now_sec)) {
                note_mc_shift_slots_ins(slots, total, ls, ind_len);
                any_edit = 1;
            }
        }
    }
    note_undo_end_group(d);

    note_mc_commit_slots(tab, slots, total);
    scratch_end(scratch);
    return any_edit;
}

static b32 note_mc_line_has_prefix(const NoteDoc *d, i64 ind, i64 le, Str pfx) {
    if (le - ind < (i64)pfx.len) return 0;
    for (isize k = 0; k < pfx.len; ++k) {
        if (doc_byte_at(d, ind + (i64)k) != pfx.data[k]) return 0;
    }
    return 1;
}

static b32 note_mc_toggle_comment(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!app || !tab || tab->is_diff) return 0;
    Str cpfx = (tab->custom_lang_id > 0) ? note_data_lang_comment_prefix(app, tab->custom_lang_id) : STR_EMPTY;
    Str pfx = (cpfx.len > 0) ? cpfx : syn_line_comment_prefix(tab->lang);
    if (pfx.len == 0) pfx = STR("//");
    if (pfx.len > NOTE_MC_MAX_PREFIX_LEN) return 0;

    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    NoteMcLineSpan *spans = arena_push_raw(scratch.arena, NoteMcLineSpan, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);
    i32 scnt = note_mc_collect_line_spans(d, slots, total, spans, NOTE_MC_TOTAL_MAX, 1);

    b32 all_cmt = 1;
    b32 any_ne = 0;
    for (i32 si = 0; si < scnt && all_cmt; ++si) {
        b32 single_ln = (spans[si].first == spans[si].last) ? 1 : 0;
        for (i64 ln = spans[si].first; ln <= spans[si].last; ++ln) {
            i64 ls = 0;
            i64 le = 0;
            doc_line_bounds(d, ln, &ls, &le, 0);
            i64 ind = note_mc_line_indent_end(d, ls, le);
            if (ind < le || single_ln) {
                any_ne = 1;
                if (!note_mc_line_has_prefix(d, ind, le, pfx)) {
                    all_cmt = 0;
                    break;
                }
            }
        }
    }
    if (!any_ne) all_cmt = 0;

    b32 add_sp = (pfx.data[pfx.len - 1] != ' ') ? 1 : 0;
    u8 *ins_buf = arena_push_raw(scratch.arena, u8, NOTE_MC_MAX_PREFIX_LEN + 1);
    mem_copy(ins_buf, pfx.data, (usize)pfx.len);
    isize ins_len = pfx.len + (add_sp ? 1 : 0);
    if (add_sp) ins_buf[pfx.len] = ' ';
    Str ins_str = str_make(ins_buf, ins_len);

    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 si = scnt - 1; si >= 0; --si) {
        b32 single_ln = (spans[si].first == spans[si].last) ? 1 : 0;
        for (i64 ln = spans[si].last; ln >= spans[si].first; --ln) {
            i64 ls = 0;
            i64 le = 0;
            doc_line_bounds(d, ln, &ls, &le, 0);
            i64 ind = note_mc_line_indent_end(d, ls, le);
            if (all_cmt) {
                if (note_mc_line_has_prefix(d, ind, le, pfx)) {
                    i64 del = (i64)pfx.len;
                    if (add_sp && ind + del < le && doc_byte_at(d, ind + del) == ' ') del++;
                    if (doc_replace_range(d, ind, ind + del, STR_EMPTY, ind, ind, 0, now_sec)) {
                        note_mc_shift_slots_del(slots, total, ind, del);
                        any_edit = 1;
                    }
                }
            } else if ((ind < le || single_ln) &&
                       doc_replace_range(d, ind, ind, ins_str, ind + ins_len, ind + ins_len, 0, now_sec)) {
                note_mc_shift_slots_ins(slots, total, ind, (i64)ins_len);
                any_edit = 1;
            }
        }
    }
    note_undo_end_group(d);

    note_mc_commit_slots(tab, slots, total);
    scratch_end(scratch);
    return any_edit;
}

static b32 note_mc_delete_lines(NoteApp *app, NoteTab *tab, f64 now_sec) {
    (void)app;
    if (!tab || tab->is_diff || tab->doc.total_bytes <= 0) return 0;
    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    NoteMcLineSpan *spans = arena_push_raw(scratch.arena, NoteMcLineSpan, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);
    i32 scnt = note_mc_collect_line_spans(d, slots, total, spans, NOTE_MC_TOTAL_MAX, 1);

    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 si = scnt - 1; si >= 0; --si) {
        i64 s0 = doc_offset_from_line(d, spans[si].first);
        i64 e1 = 0;
        i64 n1 = 0;
        doc_line_bounds(d, spans[si].last, 0, &e1, &n1);
        i64 del_lo = s0;
        i64 del_hi = n1;
        if (n1 == e1 && s0 > 0) {
            doc_line_bounds(d, spans[si].first - 1, 0, &del_lo, 0);
            del_hi = e1;
        }
        if (del_hi > del_lo && doc_replace_range(d, del_lo, del_hi, STR_EMPTY, del_lo, del_lo, 0, now_sec)) {
            note_mc_shift_slots_del(slots, total, del_lo, del_hi - del_lo);
            any_edit = 1;
        }
    }
    note_undo_end_group(d);

    for (i32 i = 0; i < total; ++i) {
        slots[i].anc = slots[i].cur;
        slots[i].has_sel = 0;
    }
    note_mc_commit_slots(tab, slots, total);
    scratch_end(scratch);
    return any_edit;
}

static b32 note_mc_move_lines(NoteApp *app, NoteTab *tab, i32 dir, f64 now_sec) {
    (void)app;
    if (!tab || tab->is_diff || dir == 0) return 0;
    NoteDoc *d = &tab->doc;
    i64 total_lines = doc_total_lines(d);
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    NoteMcLineSpan *spans = arena_push_raw(scratch.arena, NoteMcLineSpan, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);
    i32 scnt = note_mc_collect_line_spans(d, slots, total, spans, NOTE_MC_TOTAL_MAX, 1);

    if (scnt <= 0 ||
        (dir < 0 && spans[0].first <= 0) ||
        (dir > 0 && spans[scnt - 1].last >= total_lines - 1)) {
        scratch_end(scratch);
        return 0;
    }

    b32 any_edit = 0;
    note_undo_begin_group(d);
    i32 start_si = (dir < 0) ? 0 : (scnt - 1);
    i32 end_si = (dir < 0) ? scnt : -1;
    i32 step = (dir < 0) ? 1 : -1;
    for (i32 si = start_si; si != end_si; si += step) {
        i64 first = spans[si].first;
        i64 last = spans[si].last;
        i64 a_s = doc_offset_from_line(d, (dir < 0) ? (first - 1) : first);
        i64 a_e = 0;
        doc_line_bounds(d, (dir < 0) ? (first - 1) : last, 0, &a_e, 0);
        i64 b_s = doc_offset_from_line(d, (dir < 0) ? first : (last + 1));
        i64 b_e = 0;
        doc_line_bounds(d, (dir < 0) ? last : (last + 1), 0, &b_e, 0);

        i64 span = b_e - a_s;
        if (span <= 0 || span > (i64)NOTE_MC_LINE_BATCH_MAX) continue;
        i64 a_len = a_e - a_s;
        i64 sep_len = b_s - a_e;
        i64 b_len = b_e - b_s;
        u8 *buf = (u8 *)os_mem_alloc((usize)span);
        if (!buf) continue;
        if (b_len > 0) doc_read_bytes(d, b_s, buf, b_len);
        if (sep_len > 0) doc_read_bytes(d, a_e, buf + b_len, sep_len);
        if (a_len > 0) doc_read_bytes(d, a_s, buf + b_len + sep_len, a_len);

        i64 blk_lo = (dir < 0) ? b_s : a_s;
        i64 blk_hi = (dir < 0) ? b_e : a_e;
        i64 delta = (dir < 0) ? -(a_len + sep_len) : (b_len + sep_len);
        if (doc_replace_range(d, a_s, b_e, str_make(buf, (isize)span), a_s, a_s, 0, now_sec)) {
            any_edit = 1;
            for (i32 i = 0; i < total; ++i) {
                if (note_mc_slot_lo(slots[i]) >= blk_lo && note_mc_slot_hi(slots[i]) <= blk_hi) {
                    slots[i].cur += delta;
                    slots[i].anc += delta;
                }
            }
        }
        os_mem_free(buf);
    }
    note_undo_end_group(d);

    note_mc_commit_slots(tab, slots, total);
    scratch_end(scratch);
    return any_edit;
}

static b32 note_mc_duplicate_lines(NoteApp *app, NoteTab *tab, f64 now_sec) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect_sorted(tab, slots);

    Str eol_s = note_mc_eol_str(d->eol);
    b32 any_edit = 0;
    i64 last_dup_ln = IDX_NONE;
    note_undo_begin_group(d);
    for (i32 i = total - 1; i >= 0; --i) {
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        if (slots[i].has_sel && hi > lo) {
            i64 len = hi - lo;
            if (len > (i64)NOTE_MC_LINE_BATCH_MAX) continue;
            u8 *buf = (u8 *)os_mem_alloc((usize)len);
            if (!buf) continue;
            doc_read_bytes(d, lo, buf, len);
            if (doc_replace_range(d, hi, hi, str_make(buf, (isize)len), hi + len, hi, 1, now_sec)) {
                b32 fwd = (slots[i].cur >= slots[i].anc) ? 1 : 0;
                note_mc_shift_slots_ins(slots, total, hi, len);
                slots[i].anc = fwd ? hi : (hi + len);
                slots[i].cur = fwd ? (hi + len) : hi;
                slots[i].has_sel = 1;
                any_edit = 1;
            }
            os_mem_free(buf);
        } else {
            i64 ln = doc_line_from_offset(d, lo);
            if (ln == last_dup_ln) continue;
            last_dup_ln = ln;
            i64 ls = 0;
            i64 le = 0;
            doc_line_bounds(d, ln, &ls, &le, 0);
            i64 llen = le - ls;
            if (llen < 0 || llen > (i64)NOTE_MC_LINE_BATCH_MAX - (i64)eol_s.len) continue;
            i64 ins_len = (i64)eol_s.len + llen;
            u8 *buf = (u8 *)os_mem_alloc((usize)ins_len);
            if (!buf) continue;
            mem_copy(buf, eol_s.data, (usize)eol_s.len);
            if (llen > 0) doc_read_bytes(d, ls, buf + eol_s.len, llen);
            if (doc_replace_range(d, le, le, str_make(buf, (isize)ins_len),
                                  lo + ins_len, lo + ins_len, 0, now_sec)) {
                note_mc_shift_slots_ins(slots, total, ls, ins_len);
                any_edit = 1;
            }
            os_mem_free(buf);
        }
    }
    note_undo_end_group(d);

    note_mc_commit_slots(tab, slots, total);
    scratch_end(scratch);
    return any_edit;
}

/* ---- Multi-Cursor Navigation (Horizontal, Word & Vertical) ---- */

static void note_mc_apply_slot_target(NoteMcSlot *s, i64 target, i64 max_b, b32 extend) {
    target = i64_clamp(0, target, max_b);
    if (extend) {
        if (!s->has_sel) {
            s->anc = s->cur;
            s->has_sel = 1;
        }
        s->cur = target;
        if (s->cur == s->anc) s->has_sel = 0;
    } else {
        s->cur = target;
        s->anc = target;
        s->has_sel = 0;
    }
}

static void note_mc_move_slot(const NoteDoc *d, NoteMcSlot *s, i32 move_kind, b32 extend) {
    i64 target = s->cur;
    if (move_kind == NOTE_MC_MOVE_LEFT) {
        target = (!extend && s->has_sel) ? note_mc_slot_lo(*s) : doc_step_left(d, s->cur);
    } else if (move_kind == NOTE_MC_MOVE_RIGHT) {
        target = (!extend && s->has_sel) ? note_mc_slot_hi(*s) : doc_step_right(d, s->cur);
    } else if (move_kind == NOTE_MC_MOVE_WORD_LEFT) {
        target = doc_word_left(d, s->cur);
    } else if (move_kind == NOTE_MC_MOVE_WORD_RIGHT) {
        target = doc_word_right(d, s->cur);
    } else if (move_kind == NOTE_MC_MOVE_HOME) {
        i64 ls = 0;
        i64 le = 0;
        doc_line_bounds(d, doc_line_from_offset(d, s->cur), &ls, &le, 0);
        i64 ind = note_mc_line_indent_end(d, ls, le);
        target = (s->cur != ind && ind < le) ? ind : ls;
    } else if (move_kind == NOTE_MC_MOVE_END) {
        i64 le = 0;
        doc_line_bounds(d, doc_line_from_offset(d, s->cur), 0, &le, 0);
        target = le;
    } else if (move_kind == NOTE_MC_MOVE_DOC_HOME) {
        target = 0;
    } else if (move_kind == NOTE_MC_MOVE_DOC_END) {
        target = d->total_bytes;
    }
    note_mc_apply_slot_target(s, target, d->total_bytes, extend);
}

static void note_mc_move(NoteTab *tab, i32 move_kind, b32 extend) {
    if (!tab || tab->is_diff) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    for (i32 i = 0; i < total; ++i) note_mc_move_slot(&tab->doc, &slots[i], move_kind, extend);
    note_mc_commit_slots(tab, slots, total);
    scratch_end(scratch);
}

static void note_mc_move_vertical(NoteTab *tab, i64 delta_lines, b32 extend) {
    if (!tab || tab->is_diff || delta_lines == 0) return;
    NoteDoc *d = &tab->doc;
    i64 total_lines = doc_total_lines(d);
    if (total_lines <= 0) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    note_mc_sort_asc(slots, total);

    b32 reuse_pref = (note_mc_meta_matches(tab) &&
                      g_note_mc_meta.pref_cols_valid &&
                      g_note_mc_meta.pref_cols_count == total) ? 1 : 0;
    if (!reuse_pref) {
        note_mc_meta_sync(tab);
        for (i32 i = 0; i < total; ++i) g_note_mc_meta.pref_cols[i] = doc_col_from_offset(d, slots[i].cur);
        g_note_mc_meta.pref_cols_count = total;
        g_note_mc_meta.pref_cols_valid = 1;
    }

    for (i32 i = 0; i < total; ++i) {
        i64 cur_ln = doc_line_from_offset(d, slots[i].cur);
        i64 new_ln = cur_ln + i64_clamp(-cur_ln, delta_lines, (total_lines - 1) - cur_ln);
        i64 target = note_mc_offset_at_line_col(d, new_ln, g_note_mc_meta.pref_cols[i]);
        note_mc_apply_slot_target(&slots[i], target, d->total_bytes, extend);
    }

    note_mc_write_back(tab, slots, total);
    scratch_end(scratch);
    note_mc_normalize(tab);
    if (note_mc_count(tab) != total) g_note_mc_meta.pref_cols_valid = 0;
}

/* ---- Unified Multi-Cursor Key Dispatch (called by note_v3_mc_handle_key) ---- */

static b32 note_mc_handle_key_ext(NoteApp *app, NoteTab *tab, OS_Key k, u32 m,
                                  i32 page_lines, f64 now_sec,
                                  b32 *io_edited, b32 *io_moved) {
    if (note_mc_count(tab) <= 1) return 0;
    b32 ctrl  = (m & OS_MOD_CTRL) != 0;
    b32 shift = (m & OS_MOD_SHIFT) != 0;
    b32 alt   = (m & OS_MOD_ALT) != 0;

    if (k == OS_KEY_ESCAPE) {
        note_mc_clear(tab);
        doc_clear_sel(&tab->doc);
        tab->preferred_x_px = IDX_NONE;
        app->fast_paint.valid = 0;
        *io_moved = 1;
        return 1;
    }
    if (ctrl && !shift && !alt && k == OS_KEY_C) {
        note_mc_copy(app, tab);
        return 1;
    }
    if (ctrl && !shift && !alt && k == OS_KEY_X) {
        if (note_mc_cut(app, tab, now_sec)) *io_edited = 1;
        return 1;
    }
    if (ctrl && !shift && !alt && k == OS_KEY_V) {
        Str clip = os_clipboard_get(&app->frame);
        if (clip.len > 0 && note_mc_paste_text(app, tab, clip, now_sec)) *io_edited = 1;
        return 1;
    }
    if (k == OS_KEY_TAB && !ctrl && !alt) {
        if (note_mc_indent(app, tab, shift, now_sec)) *io_edited = 1;
        return 1;
    }
    if (k == OS_KEY_RETURN && !alt) {
        if (note_mc_enter(app, tab, ctrl, shift, now_sec)) *io_edited = 1;
        return 1;
    }
    if (k == OS_KEY_BACKSPACE && !alt) {
        if (note_mc_delete_common(tab, 1, ctrl && !shift, ctrl && shift, now_sec)) *io_edited = 1;
        return 1;
    }
    if (k == OS_KEY_DELETE && !alt) {
        if (note_mc_delete_common(tab, 0, ctrl, 0, now_sec)) *io_edited = 1;
        return 1;
    }
    if (ctrl && !shift && !alt && k == OS_KEY_SLASH) {
        if (note_mc_toggle_comment(app, tab, now_sec)) *io_edited = 1;
        return 1;
    }
    if (ctrl && shift && !alt && k == OS_KEY_K) {
        if (note_mc_delete_lines(app, tab, now_sec)) *io_edited = 1;
        return 1;
    }
    if (alt && !ctrl && !shift && (k == OS_KEY_UP || k == OS_KEY_DOWN)) {
        if (note_mc_move_lines(app, tab, (k == OS_KEY_UP) ? -1 : 1, now_sec)) *io_edited = 1;
        return 1;
    }
    if (alt && shift && !ctrl && k == OS_KEY_DOWN) {
        if (note_mc_duplicate_lines(app, tab, now_sec)) *io_edited = 1;
        return 1;
    }
    if (!alt) {
        i32 mk = IDX_NONE;
        if (k == OS_KEY_LEFT) mk = ctrl ? NOTE_MC_MOVE_WORD_LEFT : NOTE_MC_MOVE_LEFT;
        else if (k == OS_KEY_RIGHT) mk = ctrl ? NOTE_MC_MOVE_WORD_RIGHT : NOTE_MC_MOVE_RIGHT;
        else if (k == OS_KEY_HOME) mk = ctrl ? NOTE_MC_MOVE_DOC_HOME : NOTE_MC_MOVE_HOME;
        else if (k == OS_KEY_END) mk = ctrl ? NOTE_MC_MOVE_DOC_END : NOTE_MC_MOVE_END;
        if (mk >= 0) {
            note_mc_move(tab, mk, shift);
            tab->preferred_x_px = IDX_NONE;
            app->fast_paint.valid = 0;
            *io_moved = 1;
            return 1;
        }
    }
    if (!ctrl && !alt) {
        i64 vdelta = 0;
        if (k == OS_KEY_UP) vdelta = -1;
        else if (k == OS_KEY_DOWN) vdelta = 1;
        else if (k == OS_KEY_PAGE_UP) vdelta = -(i64)i32_max(NOTE_MC_PAGE_MIN_LINES, page_lines);
        else if (k == OS_KEY_PAGE_DOWN) vdelta = (i64)i32_max(NOTE_MC_PAGE_MIN_LINES, page_lines);
        if (vdelta != 0) {
            note_mc_move_vertical(tab, vdelta, shift);
            tab->preferred_x_px = IDX_NONE;
            app->fast_paint.valid = 0;
            *io_moved = 1;
            return 1;
        }
    }
    return 0;
}
