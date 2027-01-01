/*
 * app/note_doc.c — Arbitrary-Size Memory-Mapped Piece-Table Document Engine (Pure C11).
 *
 * Backed by read-only OS_FileMap (zero full-file RAM copy) + append-only add buffer.
 * UTF-8/CJK navigation lives in app/note_doc_nav.h; high-level undoable chords,
 * utilities, and streaming Find/Replace live in app/note_doc_ops.h.
 */

#include "app/note_doc.h"
#include "app/note_undo.h"
#include "app/note_wrap.h"

enum {
    DOC_UTF8_BOM_LEN        = 3,
    DOC_BOM_B0              = 0xEF,
    DOC_BOM_B1              = 0xBB,
    DOC_BOM_B2              = 0xBF,
    DOC_INIT_ADD_CAP        = 4096,
    DOC_INIT_PIECE_CAP      = 64,
    DOC_RESET_MAX_ADD_CAP   = 256 * 1024,
    DOC_RESET_MAX_PIECE_CAP = 1024,
    DOC_SAVE_CHUNK_BYTES    = 65536,
    DOC_EOL_MAX_LEN         = 4,
    DOC_FALLBACK_LINE_BYTES = 64,
    DOC_U64_BYTES           = 8,
    DOC_BYTE_BITS           = 8,
    DOC_SPLIT_PIECES_ADD    = 2,
    DOC_FIRST_LAST_COUNT    = 2,
    DOC_ASCII_CTRL_LIMIT    = 0x20,
    DOC_ASCII_DEL           = 0x7F,
    DOC_BIN_CTRL_RATIO_DIV  = 10,
    DOC_LINE_SCAN_MULT      = 4,
    DOC_LINE_SCAN_LIMIT     = NOTE_LINE_READ_CAP * DOC_LINE_SCAN_MULT,
    DOC_MAX_LAZY_PIECES     = 2,
};

static i32 g_doc_lazy_budget = 0;
static b32 g_doc_lazy_budget_active = 0;

void doc_begin_frame_budget(i32 max_pieces) {
    g_doc_lazy_budget = (max_pieces > 0) ? max_pieces : 0;
    g_doc_lazy_budget_active = (max_pieces > 0) ? 1 : 0;
}

/* ---- Internal Piece-Table Helpers ---- */

static inline NotePiece doc_make_piece(i64 off, i64 len, i64 lf_count, NotePieceSrc src, b32 lf_known) {
    NotePiece p = { off, len, lf_count, src, lf_known };
    return p;
}
static inline const u8 *doc_piece_ptr(const NoteDoc *d, const NotePiece *p) {
    return (p->src == NOTE_SRC_ORIG) ? (d->orig_map.data + p->off) : (d->add_buf + p->off);
}
static inline u8 doc_piece_first_byte(const NoteDoc *d, i32 idx) {
    return doc_piece_ptr(d, &d->pieces[idx])[0];
}
static inline void doc_invalidate_cache(NoteDoc *d) {
    d->cache_piece = piece_h_nil();
    d->cache_piece_doc_off = 0;
    d->cache_piece_line = IDX_NONE;
    d->cache_exact = piece_h_nil();
    d->cache_exact_piece_off = 0;
    d->cache_exact_line = IDX_NONE;
    d->cache_exact_off = 0;
}
static inline void doc_update_exact_cache(const NoteDoc *d, i32 pi, i64 p_off, i64 line, i64 off) {
    if (!d || pi < 0 || pi >= d->piece_count || !d->pieces[pi].lf_known) return;
    NoteDoc *md = (NoteDoc *)d;
    md->cache_exact = piece_h_from_idx0(pi);
    md->cache_exact_piece_off = p_off;
    md->cache_exact_line = line;
    md->cache_exact_off = off;
}
static inline b32 doc_is_break_at(const u8 *buf, i64 len, i64 k, b32 next_is_lf) {
    u8 c = buf[k];
    if (c == '\n') return 1;
    if (c == '\r') {
        b32 fol_lf = (k + 1 < len) ? (buf[k + 1] == '\n') : next_is_lf;
        return !fol_lf;
    }
    return 0;
}
#include "app/note_doc_simd.h"
static i64 doc_count_breaks_buf(const u8 *buf, i64 len, b32 next_is_lf) {
    return (buf && len > 0) ? doc_count_breaks_simd(buf, len, next_is_lf) : 0;
}

static void doc_ensure_piece_indexed(NoteDoc *d, i32 idx) {
    if (idx < 0 || idx >= d->piece_count) return;
    NotePiece *p = &d->pieces[idx];
    if (p->lf_known) return;
    b32 next_is_lf = (idx + 1 < d->piece_count && doc_piece_first_byte(d, idx + 1) == '\n');
    p->lf_count = doc_count_breaks_buf(doc_piece_ptr(d, p), p->len, next_is_lf);
    p->lf_known = 1;
    d->known_lf_count += p->lf_count;
    d->indexed_bytes += p->len;
    if (d->indexed_bytes >= d->total_bytes) d->fully_indexed = 1;
    doc_invalidate_cache(d);
}

static i64 doc_piece_lines(const NoteDoc *d, i32 idx) {
    const NotePiece *p = &d->pieces[idx];
    if (p->lf_known) return p->lf_count;
    i64 est = 0;
    if (d->indexed_bytes > 0) {
        if (d->known_lf_count == 0) return 0;
        est = (p->len * d->known_lf_count + d->indexed_bytes / 2) / d->indexed_bytes;
    } else {
        est = p->len / DOC_FALLBACK_LINE_BYTES;
    }
    return (est < 1 && p->len > 0) ? 1 : est;
}

static void doc_piece_trailing_cr_adjust(NoteDoc *d, i32 idx, b32 old_next_is_lf) {
    if (idx < 0 || idx >= d->piece_count) return;
    NotePiece *p = &d->pieces[idx];
    if (!p->lf_known || p->len <= 0) return;
    if (doc_piece_ptr(d, p)[p->len - 1] != '\r') return;
    b32 new_next_is_lf = (idx + 1 < d->piece_count && doc_piece_first_byte(d, idx + 1) == '\n');
    if (old_next_is_lf && !new_next_is_lf) {
        p->lf_count++;
        d->known_lf_count++;
    } else if (!old_next_is_lf && new_next_is_lf) {
        p->lf_count--;
        d->known_lf_count--;
    }
}

static b32 doc_pieces_reserve(NoteDoc *d, i32 needed) {
    if (needed < 0) return 0;
    if (needed <= d->piece_cap) return 1;
    i32 cap = d->piece_cap > 0 ? d->piece_cap : DOC_INIT_PIECE_CAP;
    while (cap < needed) {
        if (cap > I32_MAX / 2) {
            cap = needed;
            break;
        }
        cap *= 2;
    }
    if ((usize)cap > (usize)ISIZE_MAX / sizeof(NotePiece)) return 0;
    NotePiece *np = (NotePiece *)os_mem_realloc(d->pieces, (usize)cap * sizeof(NotePiece));
    if (!np) return 0;
    d->pieces = np;
    d->piece_cap = cap;
    return 1;
}

static b32 doc_add_reserve(NoteDoc *d, i64 extra) {
    if (extra <= 0) return 1;
    if (extra > I64_MAX - d->add_len) return 0;
    i64 need = d->add_len + extra;
    if (need > (i64)ISIZE_MAX) return 0;
    if (need <= d->add_cap) return 1;
    i64 cap = d->add_cap > 0 ? d->add_cap : DOC_INIT_ADD_CAP;
    while (cap < need) {
        if (cap > I64_MAX / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    if (cap > (i64)ISIZE_MAX) cap = need;
    u8 *nb = (u8 *)os_mem_realloc(d->add_buf, (usize)cap);
    if (!nb) return 0;
    d->add_buf = nb;
    d->add_cap = cap;
    return 1;
}

static i64 doc_add_append(NoteDoc *d, const u8 *bytes, i64 len) {
    if (len <= 0) return d->add_len;
    if (!doc_add_reserve(d, len)) return IDX_NONE;
    i64 off = d->add_len;
    mem_copy(d->add_buf + off, bytes, (usize)len);
    d->add_len += len;
    return off;
}

static i32 doc_find_piece_for_offset(const NoteDoc *d, i64 offset, i64 *out_piece_off) {
    if (d->piece_count <= 0) {
        if (out_piece_off) *out_piece_off = 0;
        return 0;
    }
    if (BASE_HANDLE_VALID_IN(d->cache_exact, d->piece_count) &&
        offset >= d->cache_exact_piece_off &&
        offset < d->cache_exact_piece_off + d->pieces[d->cache_exact.v - 1].len) {
        if (out_piece_off) *out_piece_off = d->cache_exact_piece_off;
        return (i32)(d->cache_exact.v - 1);
    }
    i32 start_i = 0;
    i64 cur_off = 0;
    i64 cur_line = d->fully_indexed ? 0 : IDX_NONE;
    if (BASE_HANDLE_VALID_IN(d->cache_piece, d->piece_count) &&
        d->cache_piece_doc_off <= offset) {
        start_i = (i32)(d->cache_piece.v - 1);
        cur_off = d->cache_piece_doc_off;
        cur_line = d->fully_indexed ? d->cache_piece_line : IDX_NONE;
    }
    for (i32 i = start_i; i < d->piece_count; ++i) {
        i64 plen = d->pieces[i].len;
        if (offset < cur_off + plen) {
            NoteDoc *md = (NoteDoc *)d;
            md->cache_piece = piece_h_from_idx0(i);
            md->cache_piece_doc_off = cur_off;
            md->cache_piece_line = (d->fully_indexed && cur_line >= 0) ? cur_line : IDX_NONE;
            if (out_piece_off) *out_piece_off = cur_off;
            return i;
        }
        cur_off += plen;
        if (cur_line >= 0) cur_line += d->pieces[i].lf_count;
    }
    if (out_piece_off) *out_piece_off = cur_off;
    return d->piece_count;
}

static b32 doc_has_utf8_bom(const u8 *data, i64 size) {
    return data && size >= DOC_UTF8_BOM_LEN &&
           data[0] == DOC_BOM_B0 && data[1] == DOC_BOM_B1 && data[2] == DOC_BOM_B2;
}

static b32 doc_detect_binary(const u8 *data, i64 len) {
    if (!data || len <= 0) return 0;
    i64 sample = i64_min(len, (i64)NOTE_SAMPLE_BYTES);
    i64 ctrl_cnt = 0;
    for (i64 i = 0; i < sample; ++i) {
        u8 b = data[i];
        if (b == 0) return 1;
        if ((b < DOC_ASCII_CTRL_LIMIT &&
             b != '\t' && b != '\n' && b != '\r' && b != '\f' && b != '\v') ||
            b == DOC_ASCII_DEL) {
            ctrl_cnt++;
        }
    }
    return (ctrl_cnt * DOC_BIN_CTRL_RATIO_DIV) > sample;
}

static NoteEol doc_detect_eol_buf(const u8 *buf, i64 len) {
    if (!buf || len <= 0) return NOTE_EOL_LF;
    i64 sample = i64_min(len, (i64)NOTE_SAMPLE_BYTES);
    i64 crlf_cnt = 0;
    i64 lf_cnt = 0;
    i64 cr_cnt = 0;
    for (i32 pass = 0; pass < 2; ++pass) {
        i64 lim = (pass == 0) ? sample : i64_min(len, (i64)NOTE_PREFETCH_BYTES);
        i64 beg = (pass == 0) ? 0 : sample;
        for (i64 i = beg; i < lim; ++i) {
            if (buf[i] == '\r') {
                if (i + 1 < len && buf[i + 1] == '\n') {
                    crlf_cnt++;
                    i++;
                } else {
                    cr_cnt++;
                }
            } else if (buf[i] == '\n') {
                lf_cnt++;
            }
        }
        if (crlf_cnt > 0 || lf_cnt > 0 || cr_cnt > 0 || lim >= len) break;
    }
    if (crlf_cnt > 0 && crlf_cnt >= lf_cnt && crlf_cnt >= cr_cnt) return NOTE_EOL_CRLF;
    if (cr_cnt > 0 && cr_cnt > lf_cnt) return NOTE_EOL_CR;
    return NOTE_EOL_LF;
}

static b32 doc_build_chunk_pieces(NoteDoc *d, NotePieceSrc src, const u8 *base_ptr,
                                  i64 start_off, i64 total_end) {
    i64 span = total_end - start_off;
    if (span > 0 && base_ptr) {
        i64 chunks = (span - 1) / (i64)NOTE_PIECE_CHUNK_BYTES + 1;
        if (chunks > (i64)I32_MAX - 1 || !doc_pieces_reserve(d, (i32)chunks)) return 0;
    }

    d->piece_count = 0;
    d->total_bytes = 0;
    d->known_lf_count = 0;
    d->indexed_bytes = 0;
    d->fully_indexed = 1;
    doc_invalidate_cache(d);
    if (span <= 0 || !base_ptr) return 1;

    i64 cur = start_off;
    while (cur < total_end) {
        i64 end = i64_min(cur + NOTE_PIECE_CHUNK_BYTES, total_end);
        d->pieces[d->piece_count++] = doc_make_piece(cur, end - cur, 0, src, 0);
        cur = end;
    }
    d->total_bytes = span;

    if (d->total_bytes <= NOTE_SYNC_INDEX_LIMIT) {
        for (i32 i = 0; i < d->piece_count; ++i) doc_ensure_piece_indexed(d, i);
        d->fully_indexed = 1;
    } else if (d->piece_count > 0) {
        d->fully_indexed = 0;
        doc_ensure_piece_indexed(d, 0);
        if (d->piece_count > 1) doc_ensure_piece_indexed(d, d->piece_count - 1);
        if (d->piece_count <= DOC_FIRST_LAST_COUNT) d->fully_indexed = 1;
    }
    return 1;
}

static void doc_restore_sel(NoteDoc *d, i64 cur, i64 anc, b32 had_sel) {
    d->cursor = i64_clamp(0, cur, d->total_bytes);
    d->sel_anchor = i64_clamp(0, anc, d->total_bytes);
    d->has_sel = had_sel && (d->cursor != d->sel_anchor);
}

static void doc_reset_buffers(NoteDoc *d, b32 clear_undo) {
    os_fs_munmap(&d->orig_map);
    d->orig_path[0] = 0;
    d->add_len = 0;
    d->piece_count = 0;
    if (d->add_cap > DOC_RESET_MAX_ADD_CAP) {
        os_mem_free(d->add_buf);
        d->add_buf = 0;
        d->add_cap = 0;
    }
    if (d->piece_cap > DOC_RESET_MAX_PIECE_CAP) {
        os_mem_free(d->pieces);
        d->pieces = 0;
        d->piece_cap = 0;
    }
    d->total_bytes = 0;
    d->known_lf_count = 0;
    d->indexed_bytes = 0;
    d->fully_indexed = 1;
    d->eol = NOTE_EOL_LF;
    d->has_bom = 0;
    d->is_binary = 0;
    d->dirty = 0;
    d->edit_gen = 0;
    d->saved_gen = 0;
    d->clean_hash = 0;
    d->clean_bytes = 0;
    d->has_clean_hash = 0;
    d->clean_eol = NOTE_EOL_LF;
    d->clean_bom = 0;
    d->min_dirty_off = I64_MAX;
    d->cursor = 0;
    d->sel_anchor = 0;
    d->has_sel = 0;
    d->preferred_x = IDX_NONE;
    doc_invalidate_cache(d);
    if (clear_undo) {
        if (d->undo) note_undo_clear(d->undo);
        else d->undo = note_undo_create();
        d->undo_dirty = 0;
        d->undo_dirty_since = 0.0;
    }
}

/* ---- Lifecycle & File I/O ---- */

void doc_init(NoteDoc *d) {
    if (!d) return;
    mem_zero(d, sizeof(*d));
    d->eol = NOTE_EOL_LF;
    d->fully_indexed = 1;
    d->min_dirty_off = I64_MAX;
    d->preferred_x = IDX_NONE;
    doc_invalidate_cache(d);
    d->undo = note_undo_create();
    doc_mark_clean(d);
}

void doc_free(NoteDoc *d) {
    if (!d) return;
    os_fs_munmap(&d->orig_map);
    os_mem_free(d->add_buf);
    os_mem_free(d->pieces);
    if (d->undo) note_undo_destroy(d->undo);
    mem_zero(d, sizeof(*d));
}

void doc_set_text_mem(NoteDoc *d, Str text) {
    if (!d) return;
    doc_reset_buffers(d, 1);
    if (text.data && text.len > 0) {
        i64 start_off = 0;
        if (doc_has_utf8_bom(text.data, (i64)text.len)) {
            d->has_bom = 1;
            start_off = DOC_UTF8_BOM_LEN;
        }
        i64 logical_len = (i64)text.len - start_off;
        d->is_binary = doc_detect_binary(text.data + start_off, logical_len);
        d->eol = doc_detect_eol_buf(text.data + start_off, logical_len);
        if (logical_len > 0) {
            i64 add_off = doc_add_append(d, text.data + start_off, logical_len);
            if (add_off >= 0 &&
                !doc_build_chunk_pieces(d, NOTE_SRC_ADD, d->add_buf, add_off, add_off + logical_len)) {
                d->add_len = 0;
            }
        }
    }
    doc_mark_clean(d);
}

b32 doc_open_file(NoteDoc *d, const char *path, char *err, isize err_cap) {
    if (!d || !path || !path[0]) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid file path");
        return 0;
    }
    OS_FileMap fm = {0};
    if (!os_fs_mmap_ro(path, &fm)) {
        if (err && err_cap > 0) cstr_fmt(err, err_cap, "%s: %s", os_fs_err_str(os_fs_last_error()), path);
        return 0;
    }
    if (fm.size > 0) {
        os_fs_mmap_prefetch(&fm, 0, NOTE_PREFETCH_BYTES);
        if (fm.size > NOTE_PREFETCH_BYTES) {
            i64 tail = i64_max((i64)NOTE_PREFETCH_BYTES, fm.size - NOTE_PREFETCH_BYTES);
            os_fs_mmap_prefetch(&fm, tail, fm.size - tail);
        }
    }

    doc_reset_buffers(d, 1);
    d->orig_map = fm;

    i64 start_off = 0;
    if (doc_has_utf8_bom(fm.data, fm.size)) {
        d->has_bom = 1;
        start_off = DOC_UTF8_BOM_LEN;
    }
    const u8 *head = fm.data ? (fm.data + start_off) : 0;
    i64 logical_len = fm.size - start_off;
    d->is_binary = doc_detect_binary(head, logical_len);
    d->eol = doc_detect_eol_buf(head, logical_len);
    if (!doc_build_chunk_pieces(d, NOTE_SRC_ORIG, fm.data, start_off, fm.size)) {
        doc_reset_buffers(d, 1);
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory opening file");
        return 0;
    }
    cstr_copy_cstr(d->orig_path, PATH_CAP, path);
    doc_mark_clean(d);
    return 1;
}

static void doc_ensure_indexed_through_off(NoteDoc *d, i64 offset) {
    if (!d || d->fully_indexed) return;
    i64 cur = 0;
    for (i32 i = 0; i < d->piece_count; ++i) {
        if (!d->pieces[i].lf_known) doc_ensure_piece_indexed(d, i);
        cur += d->pieces[i].len;
        if (cur > offset) break;
    }
}

static void doc_ensure_indexed_through_line(NoteDoc *d, i64 line_idx) {
    if (!d || d->fully_indexed) return;
    i64 lines = 0;
    for (i32 i = 0; i < d->piece_count; ++i) {
        if (!d->pieces[i].lf_known) doc_ensure_piece_indexed(d, i);
        lines += d->pieces[i].lf_count;
        if (line_idx >= 0 && line_idx < I64_MAX - 1 && lines > line_idx + 1) break;
    }
}

b32 doc_index_step(NoteDoc *d, i64 budget_bytes) {
    if (!d || d->fully_indexed) return 0;
    if (budget_bytes <= 0) budget_bytes = NOTE_PIECE_CHUNK_BYTES;

    i64 scanned = 0;
    b32 any_left = 0;
    for (i32 i = 0; i < d->piece_count; ++i) {
        if (d->pieces[i].lf_known) continue;
        if (scanned >= budget_bytes) {
            any_left = 1;
            break;
        }
        doc_ensure_piece_indexed(d, i);
        scanned += d->pieces[i].len;
    }
    if (!any_left) {
        for (i32 i = 0; i < d->piece_count; ++i) {
            if (!d->pieces[i].lf_known) {
                any_left = 1;
                break;
            }
        }
    }
    if (!any_left) d->fully_indexed = 1;
    return scanned > 0;
}

/* ---- Random-Access Read & Line Queries ---- */

i64 doc_total_lines(const NoteDoc *d) {
    if (!d) return 1;
    if (d->fully_indexed) return d->known_lf_count + 1;
    i64 total = 0;
    for (i32 i = 0; i < d->piece_count; ++i) total += doc_piece_lines(d, i);
    return total + 1;
}

i64 doc_read_bytes(const NoteDoc *d, i64 offset, u8 *dst, i64 max_len) {
    if (!d || !dst || max_len <= 0 || offset >= d->total_bytes) return 0;
    if (offset < 0) {
        max_len += offset;
        offset = 0;
        if (max_len <= 0) return 0;
    }
    max_len = i64_min(max_len, d->total_bytes - offset);

    i64 p_off = 0;
    i32 pi = doc_find_piece_for_offset(d, offset, &p_off);
    i64 copied = 0;
    i64 cur = offset;
    while (copied < max_len && pi < d->piece_count) {
        const NotePiece *p = &d->pieces[pi];
        i64 local = cur - p_off;
        i64 take = i64_min(p->len - local, max_len - copied);
        if (take > 0) {
            mem_copy(dst + copied, doc_piece_ptr(d, p) + local, (usize)take);
            copied += take;
            cur += take;
        }
        p_off += p->len;
        pi++;
    }
    return copied;
}

u8 doc_byte_at(const NoteDoc *d, i64 offset) {
    if (!d || offset < 0 || offset >= d->total_bytes) return 0;
    i64 p_off = 0;
    i32 pi = doc_find_piece_for_offset(d, offset, &p_off);
    if (pi >= d->piece_count) return 0;
    return doc_piece_ptr(d, &d->pieces[pi])[offset - p_off];
}

static inline void doc_update_line_cache(const NoteDoc *d, i32 pi, i64 doc_off, i64 line) {
    if (!d || pi < 0 || pi >= d->piece_count) return;
    NoteDoc *md = (NoteDoc *)d;
    md->cache_piece = piece_h_from_idx0(pi);
    md->cache_piece_doc_off = doc_off;
    md->cache_piece_line = line;
}

i64 doc_offset_from_line(const NoteDoc *d, i64 line_idx) {
    if (!d || line_idx <= 0 || d->piece_count <= 0) return 0;

    i64 rem = line_idx;
    i64 doc_off = 0;
    i32 start_i = 0;

    /* O(1) intra-piece exact cache: exact hit, forward step, or backward step */
    if (BASE_HANDLE_VALID_IN(d->cache_exact, d->piece_count) &&
        d->cache_exact_line >= 0) {
        if (line_idx == d->cache_exact_line) return d->cache_exact_off;
        i32 pi = (i32)(d->cache_exact.v - 1);
        i64 p_off = d->cache_exact_piece_off;
        const NotePiece *p = &d->pieces[pi];
        i64 local = d->cache_exact_off - p_off;
        if (p->lf_known && local >= 0 && local <= p->len) {
            const u8 *ptr = doc_piece_ptr(d, p);
            b32 next_is_lf = (pi + 1 < d->piece_count && doc_piece_first_byte(d, pi + 1) == '\n');
            if (line_idx > d->cache_exact_line) {
                i64 need = line_idx - d->cache_exact_line;
                i64 seen = 0;
                i64 k = doc_scan_fwd_lines_simd(ptr, p->len, local, need, next_is_lf, &seen);
                if (k >= 0) {
                    i64 res = p_off + k + 1;
                    doc_update_exact_cache(d, pi, p_off, line_idx, res);
                    return res;
                }
                start_i = pi + 1;
                doc_off = p_off + p->len;
                rem = need - seen;
            } else if (local > 0 && (d->cache_exact_line - line_idx) < line_idx) {
                i64 back = d->cache_exact_line - line_idx;
                i64 k = doc_scan_bwd_lines_simd(ptr, p->len, local - 2, back, next_is_lf, &back);
                if (k >= 0) {
                    i64 res = p_off + k + 1;
                    doc_update_exact_cache(d, pi, p_off, line_idx, res);
                    return res;
                }
                if (back == 1 && p_off == 0) {
                    doc_update_exact_cache(d, 0, 0, 0, 0);
                    return 0;
                }
            }
        }
    }

    if (start_i == 0 && BASE_HANDLE_VALID_IN(d->cache_piece, d->piece_count) &&
        d->cache_piece_line >= 0 && d->cache_piece_line < line_idx) {
        start_i = (i32)(d->cache_piece.v - 1);
        doc_off = d->cache_piece_doc_off;
        rem = line_idx - d->cache_piece_line;
    }

    i32 lazy_indexed = 0;
    for (i32 i = start_i; i < d->piece_count; ++i) {
        i64 plines = doc_piece_lines(d, i);
        if (rem > plines) {
            rem -= plines;
            doc_off += d->pieces[i].len;
            continue;
        }
        if (!d->pieces[i].lf_known) {
            if (lazy_indexed >= DOC_MAX_LAZY_PIECES ||
                (g_doc_lazy_budget_active && g_doc_lazy_budget <= 0)) {
                return doc_off;
            }
            doc_ensure_piece_indexed((NoteDoc *)d, i);
            lazy_indexed++;
            if (g_doc_lazy_budget_active && g_doc_lazy_budget > 0) g_doc_lazy_budget--;
            plines = d->pieces[i].lf_count;
            if (rem > plines) {
                rem -= plines;
                doc_off += d->pieces[i].len;
                continue;
            }
        }
        doc_update_line_cache(d, i, doc_off, line_idx - rem);
        const NotePiece *p = &d->pieces[i];
        const u8 *ptr = doc_piece_ptr(d, p);
        b32 next_is_lf = (i + 1 < d->piece_count && doc_piece_first_byte(d, i + 1) == '\n');
        i64 k = doc_scan_fwd_lines_simd(ptr, p->len, 0, rem, next_is_lf, 0);
        if (k >= 0) {
            i64 res = doc_off + k + 1;
            doc_update_exact_cache(d, i, doc_off, line_idx, res);
            return res;
        }
        doc_off += p->len;
    }
    return d->total_bytes;
}

i64 doc_line_from_offset(const NoteDoc *d, i64 offset) {
    if (!d || offset <= 0 || d->piece_count <= 0) return 0;
    if (offset >= d->total_bytes) return doc_total_lines(d) - 1;

    if ((d->fully_indexed || d->cache_exact.v == 1u) &&
        BASE_HANDLE_VALID_IN(d->cache_exact, d->piece_count) &&
        d->cache_exact_line >= 0) {
        if (offset == d->cache_exact_off) return d->cache_exact_line;
        i32 pi = (i32)(d->cache_exact.v - 1);
        i64 p_off = d->cache_exact_piece_off;
        const NotePiece *p = &d->pieces[pi];
        if (p->lf_known && offset > d->cache_exact_off && offset < p_off + p->len) {
            const u8 *ptr = doc_piece_ptr(d, p);
            b32 next_is_lf = (pi + 1 < d->piece_count && doc_piece_first_byte(d, pi + 1) == '\n');
            i64 local_beg = d->cache_exact_off - p_off;
            i64 local_end = offset - p_off;
            b32 slice_next_lf = (local_end < p->len) ? (ptr[local_end] == '\n') : next_is_lf;
            return d->cache_exact_line +
                   doc_count_breaks_buf(ptr + local_beg, local_end - local_beg, slice_next_lf);
        }
    }

    i64 line = 0;
    i64 doc_off = 0;
    i32 start_i = 0;
    if (d->fully_indexed && BASE_HANDLE_VALID_IN(d->cache_piece, d->piece_count) &&
        d->cache_piece_line >= 0 && d->cache_piece_doc_off <= offset) {
        start_i = (i32)(d->cache_piece.v - 1);
        doc_off = d->cache_piece_doc_off;
        line = d->cache_piece_line;
    }

    for (i32 i = start_i; i < d->piece_count; ++i) {
        i64 plen = d->pieces[i].len;
        if (offset >= doc_off + plen) {
            line += doc_piece_lines(d, i);
            doc_off += plen;
            continue;
        }
        if (!d->pieces[i].lf_known) doc_ensure_piece_indexed((NoteDoc *)d, i);
        doc_update_line_cache(d, i, doc_off, line);
        const NotePiece *p = &d->pieces[i];
        if (p->lf_count == 0) return line;
        const u8 *ptr = doc_piece_ptr(d, p);
        i64 local = offset - doc_off;
        b32 next_is_lf = (i + 1 < d->piece_count && doc_piece_first_byte(d, i + 1) == '\n');
        b32 slice_next_lf = (local < p->len) ? (ptr[local] == '\n') : next_is_lf;
        return line + doc_count_breaks_buf(ptr, local, slice_next_lf);
    }
    return line;
}

void doc_line_bounds(const NoteDoc *d, i64 line_idx, i64 *out_start,
                     i64 *out_end_no_eol, i64 *out_next_line) {
    if (!d) {
        if (out_start) *out_start = 0;
        if (out_end_no_eol) *out_end_no_eol = 0;
        if (out_next_line) *out_next_line = 0;
        return;
    }
    i64 total = doc_total_lines(d);
    line_idx = i64_clamp(0, line_idx, total - 1);

    i64 start = doc_offset_from_line(d, line_idx);
    i64 end_no_eol = d->total_bytes;
    i64 next_line = d->total_bytes;

    if (out_end_no_eol || out_next_line) {
        if (start < d->total_bytes) {
            i64 p_off = 0;
            i32 pi = doc_find_piece_for_offset(d, start, &p_off);
            i64 cur = start;
            b32 found = 0;
            i64 unidx_scan = 0;
            while (pi < d->piece_count && !found) {
                const NotePiece *p = &d->pieces[pi];
                const u8 *ptr = doc_piece_ptr(d, p);
                if (p->lf_known && p->lf_count == 0) {
                    if (p->len > 0 && cur < p_off + p->len && ptr[p->len - 1] == '\r') {
                        end_no_eol = p_off + p->len - 1;
                        b32 is_crlf = (end_no_eol + 1 < d->total_bytes &&
                                       doc_byte_at(d, end_no_eol + 1) == '\n');
                        next_line = end_no_eol + (is_crlf ? 2 : 1);
                        found = 1;
                        break;
                    }
                } else if (p->lf_known || unidx_scan < DOC_LINE_SCAN_LIMIT) {
                    i64 k_end = p->len;
                    if (!p->lf_known) {
                        i64 rem_scan = (i64)DOC_LINE_SCAN_LIMIT - unidx_scan;
                        k_end = i64_min(p->len, (cur - p_off) + rem_scan);
                    }
                    for (i64 k = cur - p_off; k < k_end; ++k) {
                        u8 c = ptr[k];
                        if (c == '\n' || c == '\r') {
                            end_no_eol = p_off + k;
                            b32 is_crlf = (c == '\r' && end_no_eol + 1 < d->total_bytes &&
                                           doc_byte_at(d, end_no_eol + 1) == '\n');
                            next_line = end_no_eol + (is_crlf ? 2 : 1);
                            found = 1;
                            break;
                        }
                    }
                    if (!p->lf_known) {
                        unidx_scan += k_end - (cur - p_off);
                        if (!found && unidx_scan >= DOC_LINE_SCAN_LIMIT) break;
                    }
                } else {
                    break;
                }
                p_off += p->len;
                cur = p_off;
                pi++;
            }
        } else {
            end_no_eol = start;
            next_line = start;
        }
    }

    if (out_start) *out_start = start;
    if (out_end_no_eol) *out_end_no_eol = end_no_eol;
    if (out_next_line) *out_next_line = next_line;
}

/* ---- Raw Piece-Table Mutations ---- */

static i64 doc_fill_add_chunks(NoteDoc *d, i32 dst_idx, i64 add_off, i64 len, b32 after_is_lf) {
    const u8 *src = d->add_buf + add_off;
    i64 added_lf = 0;
    i64 pos = 0;
    i32 ci = 0;
    while (pos < len) {
        i64 clen = i64_min((i64)NOTE_PIECE_CHUNK_BYTES, len - pos);
        b32 c_next_lf = (pos + clen < len) ? (src[pos + clen] == '\n') : after_is_lf;
        i64 clf = doc_count_breaks_buf(src + pos, clen, c_next_lf);
        d->pieces[dst_idx + ci] = doc_make_piece(add_off + pos, clen, clf, NOTE_SRC_ADD, 1);
        added_lf += clf;
        pos += clen;
        ci++;
    }
    return added_lf;
}

b32 doc_raw_insert(NoteDoc *d, i64 offset, const u8 *bytes, i64 len) {
    if (!d || len < 0) return 0;
    if (len == 0) return 1;
    if (!bytes) return 0;
    offset = i64_clamp(0, offset, d->total_bytes);

    i64 p_off = 0;
    i32 pi = doc_find_piece_for_offset(d, offset, &p_off);
    i64 local = offset - p_off;

    i64 chunks64 = (len - 1) / (i64)NOTE_PIECE_CHUNK_BYTES + 1;
    if (chunks64 > (i64)I32_MAX - DOC_SPLIT_PIECES_ADD) return 0;
    i32 chunks = (i32)chunks64;

    b32 can_merge = 0;
    if (local == 0 && pi > 0 && len <= NOTE_PIECE_CHUNK_BYTES) {
        const NotePiece *prev = &d->pieces[pi - 1];
        if (prev->src == NOTE_SRC_ADD && prev->lf_known &&
            prev->off + prev->len == d->add_len &&
            prev->len <= NOTE_PIECE_CHUNK_BYTES - len) {
            can_merge = 1;
        }
    }
    if (!can_merge) {
        i32 add_p = (local == 0) ? chunks : (chunks + 1);
        if (d->piece_count > I32_MAX - add_p) return 0;
        if (!doc_pieces_reserve(d, d->piece_count + add_p)) return 0;
    }

    i64 add_off = doc_add_append(d, bytes, len);
    if (add_off < 0) return 0;

    if (can_merge) {
        NotePiece *prev = &d->pieces[pi - 1];
        b32 next_lf = (pi < d->piece_count && doc_piece_first_byte(d, pi) == '\n');
        if (prev->len > 0 && d->add_buf[prev->off + prev->len - 1] == '\r') {
            if (!next_lf && bytes[0] == '\n') {
                prev->lf_count--;
                d->known_lf_count--;
            } else if (next_lf && bytes[0] != '\n') {
                prev->lf_count++;
                d->known_lf_count++;
            }
        }
        i64 added_lf = doc_count_breaks_buf(bytes, len, next_lf);
        prev->len += len;
        prev->lf_count += added_lf;
        d->known_lf_count += added_lf;
        d->indexed_bytes += len;
        d->total_bytes += len;
        d->min_dirty_off = i64_min(d->min_dirty_off, offset);
        doc_invalidate_cache(d);
        if (d->on_edit && !d->suppress_edit_cb) d->on_edit(d->on_edit_ctx, d, offset, 0, len);
        return 1;
    }

    if (local == 0) {
        b32 next_lf = (pi < d->piece_count && doc_piece_first_byte(d, pi) == '\n');
        if (pi < d->piece_count) {
            mem_move(&d->pieces[pi + chunks], &d->pieces[pi],
                     (usize)(d->piece_count - pi) * sizeof(NotePiece));
        }
        i64 added_lf = doc_fill_add_chunks(d, pi, add_off, len, next_lf);
        d->piece_count += chunks;
        d->known_lf_count += added_lf;
        d->indexed_bytes += len;
        d->total_bytes += len;
        d->min_dirty_off = i64_min(d->min_dirty_off, offset);
        doc_piece_trailing_cr_adjust(d, pi - 1, next_lf);
        doc_invalidate_cache(d);
        if (d->on_edit && !d->suppress_edit_cb) d->on_edit(d->on_edit_ctx, d, offset, 0, len);
        return 1;
    }

    doc_ensure_piece_indexed(d, pi);
    NotePiece orig = d->pieces[pi];
    b32 orig_next_lf = (pi + 1 < d->piece_count && doc_piece_first_byte(d, pi + 1) == '\n');
    const u8 *op = doc_piece_ptr(d, &orig);
    d->known_lf_count -= orig.lf_count;

    NotePiece left = doc_make_piece(orig.off, local,
        doc_count_breaks_buf(op, local, d->add_buf[add_off] == '\n'), orig.src, 1);
    NotePiece right = doc_make_piece(orig.off + local, orig.len - local,
        doc_count_breaks_buf(op + local, orig.len - local, orig_next_lf), orig.src, 1);

    if (pi + 1 < d->piece_count) {
        mem_move(&d->pieces[pi + chunks + DOC_SPLIT_PIECES_ADD], &d->pieces[pi + 1],
                 (usize)(d->piece_count - (pi + 1)) * sizeof(NotePiece));
    }
    d->pieces[pi] = left;
    i64 mid_lf = doc_fill_add_chunks(d, pi + 1, add_off, len, op[local] == '\n');
    d->pieces[pi + chunks + 1] = right;
    d->piece_count += chunks + 1;
    d->known_lf_count += left.lf_count + mid_lf + right.lf_count;
    d->indexed_bytes += len;
    d->total_bytes += len;
    d->min_dirty_off = i64_min(d->min_dirty_off, offset);
    doc_invalidate_cache(d);
    if (d->on_edit && !d->suppress_edit_cb) d->on_edit(d->on_edit_ctx, d, offset, 0, len);
    return 1;
}

b32 doc_raw_delete(NoteDoc *d, i64 offset, i64 len) {
    if (!d || len < 0) return 0;
    if (len == 0) return 1;
    offset = i64_clamp(0, offset, d->total_bytes);
    len = i64_min(len, d->total_bytes - offset);
    if (len <= 0) return 1;

    i64 del_end = offset + len;
    i64 p0_off = 0;
    i32 p0 = doc_find_piece_for_offset(d, offset, &p0_off);
    i64 p1_off = 0;
    i32 p1 = doc_find_piece_for_offset(d, del_end - 1, &p1_off);

    i64 loc0 = offset - p0_off;
    i64 loc1_end = del_end - p1_off;
    NotePiece orig0 = d->pieces[p0];
    NotePiece orig1 = d->pieces[p1];
    b32 prev_old_lf = (doc_piece_first_byte(d, p0) == '\n');
    b32 after_lf = (p1 + 1 < d->piece_count && doc_piece_first_byte(d, p1 + 1) == '\n');

    b32 has_left = (loc0 > 0);
    b32 has_right = (loc1_end < orig1.len);
    i32 repl_cnt = (has_left ? 1 : 0) + (has_right ? 1 : 0);
    i32 new_count = d->piece_count - (p1 - p0 + 1) + repl_cnt;
    if (new_count > d->piece_cap && !doc_pieces_reserve(d, new_count)) return 0;

    NotePiece repl[2];
    i32 r_idx = 0;
    NotePiece right = {0};

    if (has_right) {
        right = doc_make_piece(orig1.off + loc1_end, orig1.len - loc1_end, 0, orig1.src, 1);
        right.lf_count = doc_count_breaks_buf(doc_piece_ptr(d, &right), right.len, after_lf);
    }
    if (has_left) {
        b32 left_lf = has_right ? (doc_piece_ptr(d, &right)[0] == '\n') : after_lf;
        NotePiece left = doc_make_piece(orig0.off, loc0, 0, orig0.src, 1);
        left.lf_count = doc_count_breaks_buf(doc_piece_ptr(d, &left), left.len, left_lf);
        repl[r_idx++] = left;
    }
    if (has_right) repl[r_idx++] = right;

    for (i32 k = p0; k <= p1; ++k) {
        if (d->pieces[k].lf_known) {
            d->known_lf_count -= d->pieces[k].lf_count;
            d->indexed_bytes -= d->pieces[k].len;
        }
    }

    i32 tail_cnt = d->piece_count - (p1 + 1);
    if (tail_cnt > 0 && p0 + repl_cnt != p1 + 1) {
        mem_move(&d->pieces[p0 + repl_cnt], &d->pieces[p1 + 1],
                 (usize)tail_cnt * sizeof(NotePiece));
    }
    for (i32 r = 0; r < repl_cnt; ++r) {
        d->pieces[p0 + r] = repl[r];
        d->known_lf_count += repl[r].lf_count;
        d->indexed_bytes += repl[r].len;
    }
    d->piece_count = new_count;
    d->total_bytes -= len;

    if (!has_left && p0 > 0) doc_piece_trailing_cr_adjust(d, p0 - 1, prev_old_lf);
    if (d->indexed_bytes >= d->total_bytes) d->fully_indexed = 1;
    d->min_dirty_off = i64_min(d->min_dirty_off, offset);
    doc_invalidate_cache(d);
    if (d->on_edit && !d->suppress_edit_cb) d->on_edit(d->on_edit_ctx, d, offset, len, 0);
    return 1;
}

static u64 doc_hash_content(const NoteDoc *d) {
    u64 h = FNV1A_64_OFFSET;
    if (!d) return h;
    for (i32 i = 0; i < d->piece_count; ++i) {
        const NotePiece *p = &d->pieces[i];
        if (p->len <= 0) continue;
        const u8 *src = doc_piece_ptr(d, p);
        for (i64 k = 0; k < p->len; ++k) {
            h ^= (u64)src[k];
            h *= FNV1A_64_PRIME;
        }
    }
    return h;
}
void doc_mark_clean(NoteDoc *d) {
    if (!d) return;
    d->dirty = 0;
    d->saved_gen = d->edit_gen;
    d->clean_bytes = d->total_bytes;
    d->clean_eol = d->eol;
    d->clean_bom = d->has_bom;
    note_undo_mark_saved(d->undo);
    d->has_clean_hash = (d->total_bytes <= (i64)NOTE_CLEAN_HASH_MAX_BYTES) ? 1 : 0;
    d->clean_hash = d->has_clean_hash ? doc_hash_content(d) : 0;
}
void doc_refresh_dirty(NoteDoc *d) {
    if (!d) return;
    if (d->total_bytes == d->clean_bytes &&
        d->eol == d->clean_eol && d->has_bom == d->clean_bom) {
        if (note_undo_is_at_saved(d->undo)) {
            d->dirty = 0;
            return;
        }
        if (d->has_clean_hash && d->total_bytes <= (i64)NOTE_CLEAN_HASH_MAX_BYTES) {
            d->dirty = (doc_hash_content(d) == d->clean_hash) ? 0 : 1;
            return;
        }
    }
    d->dirty = 1;
}
void doc_mark_edited(NoteDoc *d) {
    if (!d) return;
    d->edit_gen++;
    d->undo_dirty = 1;
    doc_refresh_dirty(d);
}

#include "app/note_doc_nav.h"
#include "app/note_doc_ops.h"
#include "app/note_doc_xform.h"
