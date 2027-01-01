#pragma once

/*
 * app/note_doc_batch.h — Atomic Stream Save & Single-Pass Batch Line/Replace Operations.
 * Included by app/note_doc_ops.h (within app/note_doc.c translation unit).
 */

enum {
    DOC_BATCH_MAX_BYTES    = 64 * 1024 * 1024,
    DOC_SORT_MAX_LINES     = 262144,
    DOC_BATCH_INIT_OUT_CAP = 4096,
};

/* ---- Atomic Stream Save ---- */

typedef struct {
    OS_FileWriter *w;
    u8            *buf;
    isize          len;
    b32            ok;
} DocSaveStream;

static void doc_stream_flush(DocSaveStream *s) {
    if (!s->ok || s->len <= 0) return;
    if (!os_fs_writer_write(s->w, s->buf, s->len)) s->ok = 0;
    s->len = 0;
}

static void doc_stream_byte(DocSaveStream *s, u8 b) {
    if (!s->ok) return;
    if (s->len >= DOC_SAVE_CHUNK_BYTES) doc_stream_flush(s);
    if (s->ok) s->buf[s->len++] = b;
}

static void doc_stream_bytes(DocSaveStream *s, const u8 *src, i64 len) {
    if (!s->ok || len <= 0) return;
    if (s->len > 0) doc_stream_flush(s);
    i64 off = 0;
    while (off < len && s->ok) {
        isize chunk = (isize)i64_min(len - off, (i64)DOC_SAVE_CHUNK_BYTES);
        if (!os_fs_writer_write(s->w, src + off, chunk)) s->ok = 0;
        off += (i64)chunk;
    }
}

static void doc_stream_eol(DocSaveStream *s, NoteEol eol) {
    if (!s->ok) return;
    if (s->len + DOC_EOL_MAX_LEN > DOC_SAVE_CHUNK_BYTES) doc_stream_flush(s);
    if (!s->ok) return;
    if (eol == NOTE_EOL_CRLF) {
        s->buf[s->len++] = '\r';
        s->buf[s->len++] = '\n';
    } else if (eol == NOTE_EOL_CR) {
        s->buf[s->len++] = '\r';
    } else {
        s->buf[s->len++] = '\n';
    }
}

static void doc_validate_orig_pieces(NoteDoc *d) {
    for (i32 i = 0; i < d->piece_count; ++i) {
        const NotePiece *p = &d->pieces[i];
        if (p->src == NOTE_SRC_ORIG) {
            if (!d->orig_map.data || p->off < 0 || p->len < 0 ||
                p->off > d->orig_map.size || p->len > d->orig_map.size - p->off) {
                d->piece_count = 0;
                d->total_bytes = 0;
                d->known_lf_count = 0;
                d->indexed_bytes = 0;
                d->fully_indexed = 1;
                d->cursor = 0;
                d->sel_anchor = 0;
                d->has_sel = 0;
                d->orig_path[0] = 0;
                doc_invalidate_cache(d);
                if (d->undo) note_undo_clear(d->undo);
                return;
            }
        }
    }
}

b32 doc_save_file(NoteDoc *d, const char *path, char *err, isize err_cap) {
    if (!d || !path || !path[0]) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid save path");
        return 0;
    }
    ArenaTemp scratch = scratch_begin(0, 0);
    OS_FileWriter *w = arena_new(scratch.arena, OS_FileWriter);
    if (!os_fs_writer_open(w, path)) {
        if (err && err_cap > 0) cstr_fmt(err, err_cap, "%s: %s", os_fs_err_str(os_fs_last_error()), path);
        scratch_end(scratch);
        return 0;
    }

    DocSaveStream st = { w, arena_push_raw(scratch.arena, u8, DOC_SAVE_CHUNK_BYTES), 0, 1 };
    if (d->has_bom) {
        doc_stream_byte(&st, (u8)DOC_BOM_B0);
        doc_stream_byte(&st, (u8)DOC_BOM_B1);
        doc_stream_byte(&st, (u8)DOC_BOM_B2);
    }

    b32 eol_changed = 0;
    if (d->is_binary) {
        for (i32 pi = 0; pi < d->piece_count && st.ok; ++pi) {
            const NotePiece *p = &d->pieces[pi];
            doc_stream_bytes(&st, doc_piece_ptr(d, p), p->len);
        }
    } else {
        b32 pending_cr = 0;
        for (i32 pi = 0; pi < d->piece_count && st.ok; ++pi) {
            const NotePiece *p = &d->pieces[pi];
            const u8 *src = doc_piece_ptr(d, p);
            for (i64 k = 0; k < p->len && st.ok; ++k) {
                u8 b = src[k];
                if (b == '\r') {
                    if (pending_cr) {
                        if (d->eol != NOTE_EOL_CR) eol_changed = 1;
                        doc_stream_eol(&st, d->eol);
                    }
                    pending_cr = 1;
                } else if (b == '\n') {
                    NoteEol orig_eol = pending_cr ? NOTE_EOL_CRLF : NOTE_EOL_LF;
                    if (d->eol != orig_eol) eol_changed = 1;
                    doc_stream_eol(&st, d->eol);
                    pending_cr = 0;
                } else {
                    if (pending_cr) {
                        if (d->eol != NOTE_EOL_CR) eol_changed = 1;
                        doc_stream_eol(&st, d->eol);
                        pending_cr = 0;
                    }
                    doc_stream_byte(&st, b);
                }
            }
        }
        if (pending_cr) {
            if (d->eol != NOTE_EOL_CR) eol_changed = 1;
            doc_stream_eol(&st, d->eol);
        }
    }
    doc_stream_flush(&st);

    if (!st.ok) {
        OS_FsErr werr = os_fs_last_error();
        os_fs_writer_abort(w);
        if (err && err_cap > 0) cstr_fmt(err, err_cap, "Write failed (%s): %s", os_fs_err_str(werr), path);
        scratch_end(scratch);
        return 0;
    }

    b32 pre_unmapped = 0;
#ifdef _WIN32
    if (d->orig_map.mapped && d->orig_path[0] &&
        str_eq_nocase(str_from_cstr(d->orig_path), str_from_cstr(path))) {
        os_fs_munmap(&d->orig_map);
        pre_unmapped = 1;
    }
#endif

    if (!os_fs_writer_commit(w)) {
        OS_FsErr cerr = os_fs_last_error();
        if (pre_unmapped) {
            if (!os_fs_mmap_ro(d->orig_path, &d->orig_map)) os_fs_munmap(&d->orig_map);
            doc_validate_orig_pieces(d);
        }
        if (err && err_cap > 0) cstr_fmt(err, err_cap, "Save failed (%s): %s", os_fs_err_str(cerr), path);
        scratch_end(scratch);
        return 0;
    }

    OS_FileMap new_map = {0};
    if (!os_fs_mmap_ro(path, &new_map)) {
        if (pre_unmapped) doc_validate_orig_pieces(d);
        if (err && err_cap > 0) cstr_fmt(err, err_cap, "Saved but could not remap: %s", path);
        scratch_end(scratch);
        return 0;
    }

    i64 saved_cur = d->cursor;
    i64 saved_anc = d->sel_anchor;
    b32 saved_sel = d->has_sel;
    i32 saved_pref = d->preferred_x;
    u64 saved_gen = d->edit_gen;
    i64 saved_total = d->total_bytes;

    OS_FileMap old_map = d->orig_map;
    d->orig_map = new_map;
    i64 start_off = (d->has_bom && doc_has_utf8_bom(new_map.data, new_map.size))
                    ? DOC_UTF8_BOM_LEN : 0;
    if (!doc_build_chunk_pieces(d, NOTE_SRC_ORIG, new_map.data, start_off, new_map.size)) {
        os_fs_munmap(&d->orig_map);
        d->orig_map = old_map;
        if (pre_unmapped) doc_validate_orig_pieces(d);
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory remapping saved file");
        scratch_end(scratch);
        return 0;
    }

    os_fs_munmap(&old_map);
    d->add_len = 0;
    doc_restore_sel(d, saved_cur, saved_anc, saved_sel);
    d->preferred_x = saved_pref;
    d->edit_gen = saved_gen;
    cstr_copy_cstr(d->orig_path, PATH_CAP, path);
    if (eol_changed) {
        if (d->undo) note_undo_clear(d->undo);
        if (d->on_edit && !d->suppress_edit_cb) {
            d->on_edit(d->on_edit_ctx, d, 0, saved_total, d->total_bytes);
        }
    }
    doc_mark_clean(d);
    scratch_end(scratch);
    return 1;
}

/* ---- Bounded Growable Output Buffer & Cursor Tracking Helpers ---- */

typedef struct {
    u8 *data;
    i64 len;
    i64 cap;
    i64 max_cap;
    b32 failed;
} DocGrowBuf;

static b32 doc_gb_reserve(DocGrowBuf *gb, i64 add) {
    if (gb->failed || add < 0) {
        gb->failed = 1;
        return 0;
    }
    if (add == 0) return 1;
    if (add > gb->max_cap - gb->len) {
        gb->failed = 1;
        return 0;
    }
    i64 need = gb->len + add;
    if (need <= gb->cap) return 1;
    i64 cap = gb->cap > 0 ? gb->cap : (i64)DOC_BATCH_INIT_OUT_CAP;
    while (cap < need) {
        if (cap >= gb->max_cap / 2) {
            cap = gb->max_cap;
            break;
        }
        cap *= 2;
    }
    if (cap < need) cap = need;
    u8 *nb = (u8 *)os_mem_realloc(gb->data, (usize)cap);
    if (!nb) {
        gb->failed = 1;
        return 0;
    }
    gb->data = nb;
    gb->cap = cap;
    return 1;
}

static b32 doc_gb_append(DocGrowBuf *gb, const u8 *src, i64 len) {
    if (len <= 0) return !gb->failed;
    if (!doc_gb_reserve(gb, len)) return 0;
    mem_copy(gb->data + gb->len, src, (usize)len);
    gb->len += len;
    return 1;
}

static b32 doc_gb_append_doc(DocGrowBuf *gb, const NoteDoc *d, i64 off, i64 len) {
    if (len <= 0) return !gb->failed;
    if (!doc_gb_reserve(gb, len)) return 0;
    i64 got = doc_read_bytes(d, off, gb->data + gb->len, len);
    if (got != len) {
        gb->failed = 1;
        return 0;
    }
    gb->len += len;
    return 1;
}

static void doc_track_pos_ins(i64 orig_pos, i64 *io_new_pos, i64 orig_off, i64 len) {
    if (orig_pos >= orig_off) *io_new_pos += len;
}

static void doc_track_pos_del(i64 orig_pos, i64 *io_new_pos, i64 orig_off, i64 len) {
    if (orig_pos > orig_off) {
        *io_new_pos -= i64_min(orig_pos - orig_off, len);
    }
}

static b32 doc_read_line_span(NoteDoc *d, i64 first, i64 last, i64 max_span,
                              i64 *out_start, i64 *out_span, u8 **out_src) {
    doc_ensure_indexed_through_line(d, last);
    i64 r_start = doc_offset_from_line(d, first);
    i64 r_end = 0;
    doc_line_bounds(d, last, 0, &r_end, 0);
    i64 span = r_end - r_start;
    if (span < 0 || span > max_span) return 0;
    u8 *src = 0;
    if (span > 0) {
        src = (u8 *)os_mem_alloc((usize)span);
        if (!src) return 0;
        doc_read_bytes(d, r_start, src, span);
    }
    *out_start = r_start;
    *out_span = span;
    *out_src = src;
    return 1;
}

static i64 doc_buf_next_line(const u8 *src, i64 span, i64 p, i64 *out_le, i64 *out_eol_len) {
    while (p < span && src[p] != '\r' && src[p] != '\n') p++;
    *out_le = p;
    i64 eol_len = 0;
    if (p < span) {
        eol_len = (src[p] == '\r' && p + 1 < span && src[p + 1] == '\n') ? 2 : 1;
        p += eol_len;
    }
    *out_eol_len = eol_len;
    return p;
}

typedef u8 DocLineScope;
enum {
    DOC_SCOPE_SEL_OR_CURSOR = 0,
    DOC_SCOPE_SEL_OR_ALL    = 1,
    DOC_SCOPE_MULTISEL_ALL  = 2,
    DOC_SCOPE_SEL_OR_PAIR   = 3,
};

typedef struct {
    i64        first;
    i64        last;
    i64        r_start;
    i64        span;
    u8        *src;
    DocGrowBuf out;
    i64        orig_cur;
    i64        orig_anc;
    i64        new_cur;
    i64        new_anc;
    b32        had_sel;
} DocBatchSpan;

static b32 doc_batch_begin_lines(NoteDoc *d, i64 first, i64 last, i64 max_span,
                                 b32 reserve_out, DocBatchSpan *b) {
    mem_zero(b, sizeof(*b));
    b->first = first;
    b->last = last;
    if (!doc_read_line_span(d, first, last, max_span, &b->r_start, &b->span, &b->src)) return 0;
    b->out.max_cap = max_span;
    b->orig_cur = d->cursor;
    b->orig_anc = d->sel_anchor;
    b->new_cur = d->cursor;
    b->new_anc = d->sel_anchor;
    b->had_sel = doc_sel_range(d, 0, 0);
    if (reserve_out && b->span > 0) (void)doc_gb_reserve(&b->out, b->span);
    return 1;
}

static b32 doc_batch_begin(NoteDoc *d, DocLineScope scope, i64 max_span,
                           b32 reserve_out, DocBatchSpan *b) {
    i64 first = 0;
    i64 last = 0;
    b32 has_sel = doc_sel_range(d, 0, 0);
    if (scope == DOC_SCOPE_SEL_OR_CURSOR || (scope == DOC_SCOPE_SEL_OR_ALL && has_sel)) {
        doc_ensure_indexed_through_off(d, i64_max(d->cursor, d->sel_anchor));
        doc_selected_line_range(d, &first, &last);
    } else if (scope == DOC_SCOPE_SEL_OR_PAIR) {
        doc_ensure_indexed_through_off(d, i64_max(d->cursor, d->sel_anchor));
        doc_selected_line_range(d, &first, &last);
        if (first == last) {
            doc_ensure_indexed_through_line(d, first + 1);
            if (first + 1 >= doc_total_lines(d)) return 0;
            last = first + 1;
        }
    } else {
        b32 use_sel = 0;
        if (scope == DOC_SCOPE_MULTISEL_ALL && has_sel) {
            doc_ensure_indexed_through_off(d, i64_max(d->cursor, d->sel_anchor));
            doc_selected_line_range(d, &first, &last);
            use_sel = (last > first);
        }
        if (!use_sel) {
            doc_ensure_indexed_through_line(d, I64_MAX);
            first = 0;
            last = doc_total_lines(d) - 1;
        }
    }
    return doc_batch_begin_lines(d, first, last, max_span, reserve_out, b);
}

static void doc_batch_end(DocBatchSpan *b) {
    os_mem_free(b->src);
    os_mem_free(b->out.data);
    b->src = 0;
    b->out.data = 0;
}

static b32 doc_batch_commit(NoteDoc *d, DocBatchSpan *b, b32 changed,
                            i64 cur, i64 anc, b32 has_sel, f64 now_sec) {
    b32 ok = 0;
    if (changed && !b->out.failed &&
        (b->out.len != b->span || (b->out.len > 0 && !mem_eq(b->src, b->out.data, (usize)b->out.len)))) {
        ok = doc_apply_edit(d, UNDO_OP_OTHER, b->r_start, b->span, b->out.data, b->out.len,
                            cur, anc, has_sel, now_sec, 0.0);
    }
    doc_batch_end(b);
    return ok;
}

static i64 doc_trailing_eol_len(const u8 *src, i64 span) {
    if (!src || span <= 0) return 0;
    if (src[span - 1] == '\n') return (span >= 2 && src[span - 2] == '\r') ? 2 : 1;
    return (src[span - 1] == '\r') ? 1 : 0;
}

static b32 doc_line_is_blank(const u8 *s, i64 len) {
    for (i64 i = 0; i < len; ++i) {
        u8 c = s[i];
        if (c != ' ' && c != '\t' && c != '\v' && c != '\f') return 0;
    }
    return 1;
}

static b32 doc_split_buf_lines(const u8 *src, i64 span, i64 max_lines,
                               Str **out_lines, isize *out_count) {
    i64 count = 1;
    for (i64 i = 0; i < span; ++i) {
        if (src[i] == '\r' || src[i] == '\n') {
            if (src[i] == '\r' && i + 1 < span && src[i + 1] == '\n') i++;
            count++;
        }
    }
    if (count > max_lines) return 0;
    Str *lines = (Str *)os_mem_alloc((usize)count * sizeof(Str));
    if (!lines) return 0;
    isize li = 0;
    i64 p = 0;
    while (li < count) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(src, span, p, &le, &eol_len);
        lines[li++] = str_make(src ? (src + ls) : 0, (isize)(le - ls));
        if (eol_len == 0) break;
    }
    *out_lines = lines;
    *out_count = li;
    return 1;
}

static void doc_gb_append_lines_joined(DocGrowBuf *out, const Str *lines, isize count, NoteEol eol) {
    u8 eol_b[DOC_EOL_MAX_LEN];
    i64 eol_n = doc_eol_bytes(eol, eol_b);
    for (isize i = 0; i < count && !out->failed; ++i) {
        if (i > 0) doc_gb_append(out, eol_b, eol_n);
        if (lines[i].len > 0) doc_gb_append(out, lines[i].data, (i64)lines[i].len);
    }
}

/* ---- Single-Pass Line & Block Editing Operations ---- */

b32 doc_indent_selection(NoteDoc *d, b32 outdent, i32 tab_width, b32 use_spaces, f64 now_sec) {
    if (!d) return 0;
    tab_width = i32_clamp(NOTE_TAB_MIN, tab_width, NOTE_TAB_MAX);

    b32 has_sel = doc_sel_range(d, 0, 0);
    u8 tab_buf[NOTE_TAB_MAX];
    if (!has_sel && !outdent) {
        i64 ins_len = 1;
        if (use_spaces) {
            i32 sp = tab_width - (i32)(doc_col_from_offset(d, d->cursor) % (i64)tab_width);
            if (sp <= 0) sp = tab_width;
            mem_set(tab_buf, ' ', (usize)sp);
            ins_len = sp;
        } else {
            tab_buf[0] = '\t';
        }
        i64 after = d->cursor + ins_len;
        return doc_apply_edit(d, UNDO_OP_OTHER, d->cursor, 0, tab_buf, ins_len,
                              after, after, 0, now_sec, 0.0);
    }

    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_CURSOR, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;

    i64 ind_len = use_spaces ? (i64)tab_width : 1;
    if (use_spaces) mem_set(tab_buf, ' ', (usize)tab_width);
    else tab_buf[0] = '\t';

    b32 changed = 0;
    i64 p = 0;
    while (!b.out.failed) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(b.src, b.span, p, &le, &eol_len);
        if (outdent) {
            i64 del = 0;
            if (ls < le && b.src[ls] == '\t') {
                del = 1;
            } else {
                while (ls + del < le && del < (i64)tab_width && b.src[ls + del] == ' ') del++;
            }
            if (del > 0) {
                doc_track_pos_del(b.orig_cur, &b.new_cur, b.r_start + ls, del);
                doc_track_pos_del(b.orig_anc, &b.new_anc, b.r_start + ls, del);
                changed = 1;
            }
            if ((le - ls) > del) doc_gb_append(&b.out, b.src + ls + del, (le - ls) - del);
        } else {
            doc_track_pos_ins(b.orig_cur, &b.new_cur, b.r_start + ls, ind_len);
            doc_track_pos_ins(b.orig_anc, &b.new_anc, b.r_start + ls, ind_len);
            changed = 1;
            doc_gb_append(&b.out, tab_buf, ind_len);
            if (le > ls) doc_gb_append(&b.out, b.src + ls, le - ls);
        }
        if (eol_len > 0) doc_gb_append(&b.out, b.src + le, eol_len);
        else break;
    }

    return doc_batch_commit(d, &b, changed, b.new_cur, b.new_anc, b.had_sel, now_sec);
}

b32 doc_duplicate_selection_or_line(NoteDoc *d, f64 now_sec) {
    if (!d) return 0;
    i64 lo = 0;
    i64 hi = 0;
    if (doc_sel_range(d, &lo, &hi)) {
        i64 len = hi - lo;
        if (len <= 0 || len > DOC_BATCH_MAX_BYTES) return 0;
        u8 *buf = (u8 *)os_mem_alloc((usize)len);
        if (!buf) return 0;
        doc_read_bytes(d, lo, buf, len);
        b32 ok = doc_apply_edit(d, UNDO_OP_OTHER, hi, 0, buf, len,
                                hi + len, hi, 1, now_sec, 0.0);
        os_mem_free(buf);
        return ok;
    }

    doc_ensure_indexed_through_off(d, d->cursor);
    i64 ln = doc_line_from_offset(d, d->cursor);
    doc_ensure_indexed_through_line(d, ln);
    i64 s = 0;
    i64 e = 0;
    doc_line_bounds(d, ln, &s, &e, 0);
    u8 eol_b[DOC_EOL_MAX_LEN];
    i64 eol_len = doc_eol_bytes(d->eol, eol_b);
    i64 line_len = e - s;
    if (line_len < 0 || line_len > (i64)DOC_BATCH_MAX_BYTES - eol_len) return 0;
    i64 ins_len = eol_len + line_len;
    u8 *buf = (u8 *)os_mem_alloc((usize)ins_len);
    if (!buf) return 0;
    mem_copy(buf, eol_b, (usize)eol_len);
    if (line_len > 0) doc_read_bytes(d, s, buf + eol_len, line_len);
    i64 after = d->cursor + ins_len;
    b32 ok = doc_apply_edit(d, UNDO_OP_OTHER, e, 0, buf, ins_len,
                            after, after, 0, now_sec, 0.0);
    os_mem_free(buf);
    return ok;
}

b32 doc_delete_line(NoteDoc *d, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    doc_ensure_indexed_through_off(d, i64_max(d->cursor, d->sel_anchor));
    i64 first = 0;
    i64 last = 0;
    doc_selected_line_range(d, &first, &last);
    doc_ensure_indexed_through_line(d, last);

    i64 s0 = doc_offset_from_line(d, first);
    i64 e1 = 0;
    i64 n1 = 0;
    doc_line_bounds(d, last, 0, &e1, &n1);
    i64 del_lo = s0;
    i64 del_hi = n1;
    if (n1 == e1 && s0 > 0) {
        doc_line_bounds(d, first - 1, 0, &del_lo, 0);
        del_hi = e1;
    }
    if (del_hi <= del_lo) return 0;
    return doc_apply_edit(d, UNDO_OP_OTHER, del_lo, del_hi - del_lo, 0, 0,
                          del_lo, del_lo, 0, now_sec, 0.0);
}

b32 doc_move_lines(NoteDoc *d, i32 dir, f64 now_sec) {
    if (!d || dir == 0) return 0;
    doc_ensure_indexed_through_off(d, i64_max(d->cursor, d->sel_anchor));
    i64 first = 0;
    i64 last = 0;
    doc_selected_line_range(d, &first, &last);
    doc_ensure_indexed_through_line(d, (dir > 0) ? (last + 1) : last);
    if ((dir < 0 && first <= 0) || (dir > 0 && last >= doc_total_lines(d) - 1)) return 0;

    i64 a_first = (dir < 0) ? (first - 1) : first;
    i64 a_last = (dir < 0) ? (first - 1) : last;
    i64 b_first = (dir < 0) ? first : (last + 1);
    i64 b_last = (dir < 0) ? last : (last + 1);

    i64 a_s = doc_offset_from_line(d, a_first);
    i64 a_e = 0;
    doc_line_bounds(d, a_last, 0, &a_e, 0);
    i64 b_s = doc_offset_from_line(d, b_first);
    i64 b_e = 0;
    doc_line_bounds(d, b_last, 0, &b_e, 0);

    i64 span = b_e - a_s;
    if (span <= 0 || span > DOC_BATCH_MAX_BYTES) return 0;
    i64 a_len = a_e - a_s;
    i64 sep_len = b_s - a_e;
    i64 b_len = b_e - b_s;
    if (a_len < 0 || sep_len < 0 || b_len < 0) return 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)span);
    if (!buf) return 0;
    if (b_len > 0) doc_read_bytes(d, b_s, buf, b_len);
    if (sep_len > 0) doc_read_bytes(d, a_e, buf + b_len, sep_len);
    if (a_len > 0) doc_read_bytes(d, a_s, buf + b_len + sep_len, a_len);

    i64 delta = (dir < 0) ? -(a_len + sep_len) : (b_len + sep_len);
    b32 can_swap = (d->on_swap != 0);
    d->suppress_edit_cb = can_swap;
    b32 ok = doc_apply_edit(d, UNDO_OP_OTHER, a_s, span, buf, span,
                            d->cursor + delta, d->sel_anchor + delta, d->has_sel, now_sec, 0.0);
    d->suppress_edit_cb = 0;
    if (ok && can_swap) d->on_swap(d->on_edit_ctx, d, a_s, a_e, b_s, b_e);
    os_mem_free(buf);
    return ok;
}

b32 doc_toggle_line_comment(NoteDoc *d, Str prefix, f64 now_sec) {
    if (!d || !prefix.data || prefix.len <= 0 || prefix.len > DOC_MAX_AUTO_INDENT) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_CURSOR, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;

    b32 all_cmt = 1;
    b32 any_ne = 0;
    i64 p = 0;
    for (;;) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(b.src, b.span, p, &le, &eol_len);
        i64 ind_lim = i64_min(le, ls + (i64)NOTE_LINE_READ_CAP);
        i64 ind = ls;
        while (ind < ind_lim && (b.src[ind] == ' ' || b.src[ind] == '\t')) ind++;
        if (ind < le || b.first == b.last) {
            any_ne = 1;
            if (le - ind < (i64)prefix.len || !mem_eq(b.src + ind, prefix.data, (usize)prefix.len)) {
                all_cmt = 0;
                break;
            }
        }
        if (eol_len == 0) break;
    }
    if (!any_ne) all_cmt = 0;

    b32 add_sp = (prefix.data[prefix.len - 1] != ' ');
    i64 ins_len = (i64)prefix.len + (add_sp ? 1 : 0);
    u8 ins_buf[DOC_MAX_AUTO_INDENT + 1];
    mem_copy(ins_buf, prefix.data, (usize)prefix.len);
    if (add_sp) ins_buf[prefix.len] = ' ';

    b32 changed = 0;
    p = 0;
    while (!b.out.failed) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(b.src, b.span, p, &le, &eol_len);
        i64 ind_lim = i64_min(le, ls + (i64)NOTE_LINE_READ_CAP);
        i64 ind = ls;
        while (ind < ind_lim && (b.src[ind] == ' ' || b.src[ind] == '\t')) ind++;
        if (ind > ls) doc_gb_append(&b.out, b.src + ls, ind - ls);
        if (all_cmt) {
            if (le - ind >= (i64)prefix.len && mem_eq(b.src + ind, prefix.data, (usize)prefix.len)) {
                i64 del = (i64)prefix.len;
                if (ind + del < le && b.src[ind + del] == ' ') del++;
                doc_track_pos_del(b.orig_cur, &b.new_cur, b.r_start + ind, del);
                doc_track_pos_del(b.orig_anc, &b.new_anc, b.r_start + ind, del);
                changed = 1;
                if ((le - ind) > del) doc_gb_append(&b.out, b.src + ind + del, (le - ind) - del);
            } else if (le > ind) {
                doc_gb_append(&b.out, b.src + ind, le - ind);
            }
        } else {
            if (ind < le || b.first == b.last) {
                doc_track_pos_ins(b.orig_cur, &b.new_cur, b.r_start + ind, ins_len);
                doc_track_pos_ins(b.orig_anc, &b.new_anc, b.r_start + ind, ins_len);
                changed = 1;
                doc_gb_append(&b.out, ins_buf, ins_len);
            }
            if (le > ind) doc_gb_append(&b.out, b.src + ind, le - ind);
        }
        if (eol_len > 0) doc_gb_append(&b.out, b.src + le, eol_len);
        else break;
    }

    return doc_batch_commit(d, &b, changed, b.new_cur, b.new_anc, b.had_sel, now_sec);
}

b32 doc_trim_trailing_whitespace(NoteDoc *d, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_ALL, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    if (b.span <= 0) {
        doc_batch_end(&b);
        return 0;
    }

    b32 changed = 0;
    i64 p = 0;
    while (!b.out.failed) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(b.src, b.span, p, &le, &eol_len);
        i64 trim = le;
        while (trim > ls && (b.src[trim - 1] == ' ' || b.src[trim - 1] == '\t')) trim--;
        if (trim < le) {
            i64 del = le - trim;
            doc_track_pos_del(b.orig_cur, &b.new_cur, b.r_start + trim, del);
            doc_track_pos_del(b.orig_anc, &b.new_anc, b.r_start + trim, del);
            changed = 1;
        }
        doc_gb_append(&b.out, b.src + ls, trim - ls);
        if (eol_len > 0) doc_gb_append(&b.out, b.src + le, eol_len);
        else break;
    }

    return doc_batch_commit(d, &b, changed, b.new_cur, b.new_anc, b.had_sel, now_sec);
}

static i32 doc_str_cmp_lex(Str a, Str b) {
    isize m = isize_min(a.len, b.len);
    for (isize i = 0; i < m; ++i) {
        if (a.data[i] != b.data[i]) return (i32)a.data[i] - (i32)b.data[i];
    }
    return (a.len < b.len) ? -1 : ((a.len > b.len) ? 1 : 0);
}

static void doc_merge_sort_lines(Str *arr, Str *tmp, isize count, b32 descending) {
    for (isize w = 1; w < count; w *= 2) {
        for (isize i = 0; i < count; i += w * 2) {
            isize mid = isize_min(i + w, count);
            isize right = isize_min(i + w * 2, count);
            isize a = i;
            isize b = mid;
            isize k = i;
            while (a < mid && b < right) {
                i32 c = doc_str_cmp_lex(arr[a], arr[b]);
                if (descending) c = -c;
                tmp[k++] = (c <= 0) ? arr[a++] : arr[b++];
            }
            while (a < mid) tmp[k++] = arr[a++];
            while (b < right) tmp[k++] = arr[b++];
        }
        mem_copy(arr, tmp, (usize)count * sizeof(Str));
    }
}

b32 doc_sort_lines(NoteDoc *d, b32 descending, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_MULTISEL_ALL, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    if (b.span <= 0 || b.last - b.first + 1 <= 1 || b.last - b.first + 1 > DOC_SORT_MAX_LINES) {
        doc_batch_end(&b);
        return 0;
    }

    Str *lines = 0;
    isize li = 0;
    if (!doc_split_buf_lines(b.src, b.span, (i64)DOC_SORT_MAX_LINES, &lines, &li) || li <= 1) {
        os_mem_free(lines);
        doc_batch_end(&b);
        return 0;
    }
    Str *tmp = (Str *)os_mem_alloc((usize)li * sizeof(Str));
    if (!tmp) {
        os_mem_free(lines);
        doc_batch_end(&b);
        return 0;
    }

    doc_merge_sort_lines(lines, tmp, li, descending);
    doc_gb_append_lines_joined(&b.out, lines, li, d->eol);
    os_mem_free(lines);
    os_mem_free(tmp);
    return doc_batch_commit(d, &b, 1, b.r_start, b.r_start, 0, now_sec);
}

/* ---- Preserve Case & Scoped Single-Pass Find/Replace ---- */

static void doc_preserve_case_buf(Str matched, const u8 *src, i64 len, u8 *dst) {
    if (len <= 0) return;
    i32 alpha_n = 0, word_n = 0;
    b32 all_up = 1, all_lo = 1, title_ok = 1, in_word = 0;
    for (isize i = 0; i < matched.len; ++i) {
        u8 c = matched.data[i];
        if (ascii_is_alpha(c)) {
            b32 is_up = (c >= 'A' && c <= 'Z') ? 1 : 0;
            alpha_n++;
            if (is_up) all_lo = 0;
            else all_up = 0;
            if (!in_word) {
                word_n++;
                if (!is_up) title_ok = 0;
                in_word = 1;
            } else if (is_up) title_ok = 0;
        } else if (!ascii_is_digit(c)) in_word = 0;
    }
    if (alpha_n > 0 && all_lo) {
        for (i64 i = 0; i < len; ++i) dst[i] = ascii_lower(src[i]);
    } else if (alpha_n > 1 && all_up) {
        for (i64 i = 0; i < len; ++i) dst[i] = ascii_upper(src[i]);
    } else if (alpha_n > 0 && title_ok) {
        b32 cap_next = 1, multi_w = (word_n > 1) ? 1 : 0;
        for (i64 i = 0; i < len; ++i) {
            u8 c = src[i];
            if (ascii_is_alpha(c)) {
                dst[i] = cap_next ? ascii_upper(c) : ascii_lower(c);
                cap_next = 0;
            } else {
                dst[i] = c;
                if (multi_w && !ascii_is_digit(c)) cap_next = 1;
            }
        }
    } else {
        mem_copy(dst, src, (usize)len);
    }
}

static b32 doc_gb_append_repl_case(DocGrowBuf *gb, Str matched, const u8 *repl, i64 rlen,
                                   b32 preserve_case) {
    if (rlen <= 0) return !gb->failed;
    if (!preserve_case || matched.len <= 0) return doc_gb_append(gb, repl, rlen);
    if (!doc_gb_reserve(gb, rlen)) return 0;
    doc_preserve_case_buf(matched, repl, rlen, gb->data + gb->len);
    gb->len += rlen;
    return 1;
}

b32 doc_find_next_range_ex(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                           b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                           i64 *out_lo, i64 *out_hi) {
    if (!d || !query.data || query.len <= 0) return 0;
    i64 r_lo = i64_clamp(0, range_lo, d->total_bytes);
    i64 r_hi = (range_hi < 0) ? d->total_bytes : i64_clamp(r_lo, range_hi, d->total_bytes);
    i64 qlen = (i64)query.len;
    if (qlen > r_hi - r_lo) return 0;
    from_off = i64_clamp(r_lo, from_off, r_hi);

    ArenaTemp scratch = scratch_begin(0, 0);
    i64 chunk_cap = 0;
    b32 heap_chunk = 0;
    u8 *chunk = doc_find_chunk_alloc(scratch.arena, query.len, &chunk_cap, &heap_chunk);
    if (!chunk) {
        scratch_end(scratch);
        return 0;
    }
    i64 found_pos = 0;
    b32 found = 0;
    if (!backward) {
        found = doc_find_range_ex(d, query, from_off, r_hi, case_sensitive, whole_word, 0,
                                  chunk, chunk_cap, &found_pos);
        if (!found && from_off > r_lo) {
            i64 wrap_end = i64_min(r_hi, from_off + qlen - 1);
            found = doc_find_range_ex(d, query, r_lo, wrap_end, case_sensitive, whole_word, 0,
                                      chunk, chunk_cap, &found_pos);
        }
    } else {
        i64 max_hi = r_hi - qlen + 1;
        found = doc_find_range_ex(d, query, r_lo, i64_min(from_off, max_hi), case_sensitive,
                                  whole_word, 1, chunk, chunk_cap, &found_pos);
        if (!found && from_off < max_hi) {
            found = doc_find_range_ex(d, query, from_off, max_hi, case_sensitive,
                                      whole_word, 1, chunk, chunk_cap, &found_pos);
        }
    }
    if (heap_chunk) os_mem_free(chunk);
    scratch_end(scratch);
    if (!found) return 0;
    if (out_lo) *out_lo = found_pos;
    if (out_hi) *out_hi = found_pos + qlen;
    return 1;
}

i32 doc_replace_all_range_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                             b32 whole_word, b32 preserve_case, i64 range_lo, i64 range_hi,
                             f64 now_sec) {
    if (!d || !query.data || query.len <= 0) return 0;
    if (replacement.len < 0 || (replacement.len > 0 && !replacement.data)) return 0;
    i64 r_lo = i64_clamp(0, range_lo, d->total_bytes);
    i64 r_hi = (range_hi < 0) ? d->total_bytes : i64_clamp(r_lo, range_hi, d->total_bytes);
    i64 qlen = (i64)query.len;
    if (qlen > r_hi - r_lo) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    i64 chunk_cap = 0;
    b32 heap_chunk = 0;
    u8 *chunk = doc_find_chunk_alloc(scratch.arena, query.len, &chunk_cap, &heap_chunk);
    if (!chunk) {
        scratch_end(scratch);
        return 0;
    }
    i64 rlen = (i64)replacement.len;
    i64 overlap = qlen - 1;
    u8 first = case_sensitive ? query.data[0] : ascii_lower(query.data[0]);
    i64 pos = r_lo;
    i64 emitted = r_lo;
    i64 last_after = 0;
    i32 count = 0;
    DocGrowBuf out = { 0, 0, 0, (i64)DOC_BATCH_MAX_BYTES, 0 };

    while (pos + qlen <= r_hi && !out.failed) {
        i64 to_read = i64_min(chunk_cap, r_hi - pos);
        i64 got = doc_read_bytes(d, pos, chunk, to_read);
        if (got < qlen) break;
        i64 lim = got - qlen;
        i64 i = 0;
        while (i <= lim && !out.failed) {
            if (doc_find_match_ww(d, chunk, pos, i, query, first, case_sensitive, whole_word)) {
                i64 moff = pos + i;
                if (count == 0) {
                    (void)doc_gb_reserve(&out, i64_min(r_hi - r_lo, (i64)DOC_BATCH_MAX_BYTES));
                    if (out.failed) break;
                }
                if (!doc_gb_append_doc(&out, d, emitted, moff - emitted)) break;
                if (!doc_gb_append_repl_case(&out, str_make(chunk + i, query.len),
                                             replacement.data, rlen, preserve_case)) break;
                last_after = out.len;
                emitted = moff + qlen;
                if (count < I32_MAX) count++;
                i += qlen;
            } else {
                i++;
            }
        }
        if (pos + got >= r_hi) break;
        pos = i64_max(pos + i, pos + got - overlap);
    }
    if (heap_chunk) os_mem_free(chunk);
    scratch_end(scratch);
    if (count <= 0 || out.failed || !doc_gb_append_doc(&out, d, emitted, r_hi - emitted)) {
        os_mem_free(out.data);
        return 0;
    }
    b32 ok = doc_apply_edit(d, UNDO_OP_OTHER, r_lo, r_hi - r_lo, out.data, out.len,
                            r_lo + last_after, r_lo + last_after, 0, now_sec, 0.0);
    os_mem_free(out.data);
    return ok ? count : 0;
}

i32 doc_replace_all_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                       b32 whole_word, f64 now_sec) {
    return doc_replace_all_range_ex(d, query, replacement, case_sensitive, whole_word, 0,
                                    0, IDX_NONE, now_sec);
}

i32 doc_replace_all(NoteDoc *d, Str query, Str replacement, b32 case_sensitive, f64 now_sec) {
    return doc_replace_all_ex(d, query, replacement, case_sensitive, 0, now_sec);
}
