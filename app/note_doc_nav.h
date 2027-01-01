#pragma once

/*
 * app/note_doc_nav.h — UTF-8 + CJK Stepping, Word Classes & Cursor/Selection Navigation.
 * Included by app/note_doc.c.
 */

enum {
    DOC_UCP_NBSP            = 0x00A0u,
    DOC_UCP_LATIN_EXT_LO    = 0x00C0u,
    DOC_UCP_LATIN_EXT_HI    = 0x02AFu,
    DOC_UCP_GREEK_LO        = 0x0370u,
    DOC_UCP_CYRILLIC_HI     = 0x052Fu,
    DOC_UCP_HANGUL_JAMO_LO  = 0x1100u,
    DOC_UCP_HANGUL_JAMO_HI  = 0x11FFu,
    DOC_UCP_IDEO_SPACE      = 0x3000u,
    DOC_UCP_HIRAGANA_LO     = 0x3040u,
    DOC_UCP_HIRAGANA_HI     = 0x309Fu,
    DOC_UCP_KATAKANA_LO     = 0x30A0u,
    DOC_UCP_KATAKANA_HI     = 0x30FFu,
    DOC_UCP_HANGUL_COMP_LO  = 0x3130u,
    DOC_UCP_HANGUL_COMP_HI  = 0x318Fu,
    DOC_UCP_KATA_EXT_LO     = 0x31F0u,
    DOC_UCP_KATA_EXT_HI     = 0x31FFu,
    DOC_UCP_HAN_EXTA_LO     = 0x3400u,
    DOC_UCP_HAN_EXTA_HI     = 0x4DBFu,
    DOC_UCP_HAN_LO          = 0x4E00u,
    DOC_UCP_HAN_HI          = 0x9FFFu,
    DOC_UCP_HANGUL_SYL_LO   = 0xAC00u,
    DOC_UCP_HANGUL_SYL_HI   = 0xD7AFu,
    DOC_UCP_HAN_COMP_LO     = 0xF900u,
    DOC_UCP_HAN_COMP_HI     = 0xFAFFu,
    DOC_UCP_HALF_KATA_LO    = 0xFF66u,
    DOC_UCP_HALF_KATA_HI    = 0xFF9Fu,
    DOC_UCP_HAN_EXTB_LO     = 0x20000u,
    DOC_UCP_HAN_EXTB_HI     = 0x2A6DFu,

    /* Strict RFC 3629 UTF-8 validation bounds & search caps */
    DOC_UTF8_2B_MIN         = 0xC2u,
    DOC_UTF8_2B_MAX         = 0xDFu,
    DOC_UTF8_3B_MIN         = 0xE0u,
    DOC_UTF8_3B_MAX         = 0xEFu,
    DOC_UTF8_3B_E0_MIN      = 0xA0u,
    DOC_UTF8_3B_SURR        = 0xEDu,
    DOC_UTF8_4B_MIN         = 0xF0u,
    DOC_UTF8_4B_MAX         = 0xF4u,
    DOC_UTF8_4B_F0_MIN      = 0x90u,
    DOC_UTF8_BYTE3_OFF      = 3,
    DOC_SIG_QUARTERS        = 4,
    DOC_SIG_MID_COUNT       = 3,
    DOC_FIND_COUNT_MAX_BYTES = 64 * 1024 * 1024,
};

typedef u8 DocWordClass;
enum {
    DOC_WC_NEWLINE  = 0,
    DOC_WC_SPACE    = 1,
    DOC_WC_WORD     = 2,
    DOC_WC_HAN      = 3,
    DOC_WC_HIRAGANA = 4,
    DOC_WC_KATAKANA = 5,
    DOC_WC_HANGUL   = 6,
    DOC_WC_PUNCT    = 7,
};

static DocWordClass doc_cp_word_class(u32 cp) {
    if (cp == '\n' || cp == '\r') return DOC_WC_NEWLINE;
    if (cp == ' ' || cp == '\t' || cp == '\v' || cp == '\f' ||
        cp == DOC_UCP_NBSP || cp == DOC_UCP_IDEO_SPACE) {
        return DOC_WC_SPACE;
    }
    if (cp < UTF8_ASCII_LIMIT) {
        return (ascii_is_alnum((u8)cp) || cp == '_') ? DOC_WC_WORD : DOC_WC_PUNCT;
    }
    if ((cp >= DOC_UCP_HAN_LO && cp <= DOC_UCP_HAN_HI) ||
        (cp >= DOC_UCP_HAN_EXTA_LO && cp <= DOC_UCP_HAN_EXTA_HI) ||
        (cp >= DOC_UCP_HAN_COMP_LO && cp <= DOC_UCP_HAN_COMP_HI) ||
        (cp >= DOC_UCP_HAN_EXTB_LO && cp <= DOC_UCP_HAN_EXTB_HI)) {
        return DOC_WC_HAN;
    }
    if (cp >= DOC_UCP_HIRAGANA_LO && cp <= DOC_UCP_HIRAGANA_HI) return DOC_WC_HIRAGANA;
    if ((cp >= DOC_UCP_KATAKANA_LO && cp <= DOC_UCP_KATAKANA_HI) ||
        (cp >= DOC_UCP_KATA_EXT_LO && cp <= DOC_UCP_KATA_EXT_HI) ||
        (cp >= DOC_UCP_HALF_KATA_LO && cp <= DOC_UCP_HALF_KATA_HI)) {
        return DOC_WC_KATAKANA;
    }
    if ((cp >= DOC_UCP_HANGUL_SYL_LO && cp <= DOC_UCP_HANGUL_SYL_HI) ||
        (cp >= DOC_UCP_HANGUL_JAMO_LO && cp <= DOC_UCP_HANGUL_JAMO_HI) ||
        (cp >= DOC_UCP_HANGUL_COMP_LO && cp <= DOC_UCP_HANGUL_COMP_HI)) {
        return DOC_WC_HANGUL;
    }
    if ((cp >= DOC_UCP_LATIN_EXT_LO && cp <= DOC_UCP_LATIN_EXT_HI) ||
        (cp >= DOC_UCP_GREEK_LO && cp <= DOC_UCP_CYRILLIC_HI)) {
        return DOC_WC_WORD;
    }
    return DOC_WC_PUNCT;
}

static u32 doc_utf8_decode_strict(const u8 *buf, i64 len, i64 *out_step) {
    if (!buf || len <= 0) {
        if (out_step) *out_step = 0;
        return 0;
    }
    u8 b0 = buf[0];
    if (b0 < UTF8_ASCII_LIMIT) {
        if (out_step) *out_step = 1;
        return (u32)b0;
    }
    if (b0 >= DOC_UTF8_2B_MIN && b0 <= DOC_UTF8_2B_MAX && len >= UTF8_LEN_2) {
        u8 b1 = buf[1];
        if ((b1 & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
            if (out_step) *out_step = UTF8_LEN_2;
            return ((u32)(b0 & UTF8_LEAD2_VAL) << UTF8_SHIFT_1) | (u32)(b1 & UTF8_CONT_VAL);
        }
    } else if (b0 >= DOC_UTF8_3B_MIN && b0 <= DOC_UTF8_3B_MAX && len >= UTF8_LEN_3) {
        u8 b1 = buf[1];
        u8 b2 = buf[UTF8_LEN_2];
        if ((b1 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            (b2 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            !(b0 == DOC_UTF8_3B_MIN && b1 < DOC_UTF8_3B_E0_MIN) &&
            !(b0 == DOC_UTF8_3B_SURR && b1 >= DOC_UTF8_3B_E0_MIN)) {
            if (out_step) *out_step = UTF8_LEN_3;
            return ((u32)(b0 & UTF8_LEAD3_VAL) << UTF8_SHIFT_2) |
                   ((u32)(b1 & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(b2 & UTF8_CONT_VAL);
        }
    } else if (b0 >= DOC_UTF8_4B_MIN && b0 <= DOC_UTF8_4B_MAX && len >= UTF8_LEN_4) {
        u8 b1 = buf[1];
        u8 b2 = buf[UTF8_LEN_2];
        u8 b3 = buf[DOC_UTF8_BYTE3_OFF];
        if ((b1 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            (b2 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            (b3 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            !(b0 == DOC_UTF8_4B_MIN && b1 < DOC_UTF8_4B_F0_MIN) &&
            !(b0 == DOC_UTF8_4B_MAX && b1 >= DOC_UTF8_4B_F0_MIN)) {
            if (out_step) *out_step = UTF8_LEN_4;
            return ((u32)(b0 & UTF8_LEAD4_VAL) << UTF8_SHIFT_3) |
                   ((u32)(b1 & UTF8_CONT_VAL) << UTF8_SHIFT_2) |
                   ((u32)(b2 & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(b3 & UTF8_CONT_VAL);
        }
    }
    if (out_step) *out_step = 1;
    return UTF8_REPLACEMENT;
}

static u32 doc_decode_cp_at(const NoteDoc *d, i64 pos, i64 *out_next) {
    u8 buf[UTF8_LEN_4];
    i64 n = doc_read_bytes(d, pos, buf, UTF8_LEN_4);
    if (n <= 0) {
        if (out_next) *out_next = pos;
        return 0;
    }
    if (buf[0] == '\r' && n >= 2 && buf[1] == '\n') {
        if (out_next) *out_next = pos + 2;
        return '\n';
    }
    i64 step = 1;
    u32 cp = doc_utf8_decode_strict(buf, n, &step);
    if (step <= 0) step = 1;
    if (out_next) *out_next = pos + step;
    return cp;
}

static i64 doc_skip_class_left(const NoteDoc *d, i64 pos, DocWordClass cls) {
    i64 min_pos = i64_max(0, pos - (i64)NOTE_LINE_READ_CAP);
    while (pos > min_pos) {
        i64 prev = doc_step_left(d, pos);
        if (prev >= pos) break;
        if (doc_cp_word_class(doc_decode_cp_at(d, prev, 0)) != cls) break;
        pos = prev;
    }
    return pos;
}

static i64 doc_skip_class_right(const NoteDoc *d, i64 pos, DocWordClass cls) {
    i64 max_pos = i64_min(d->total_bytes, pos + (i64)NOTE_LINE_READ_CAP);
    while (pos < max_pos) {
        i64 nxt = pos;
        if (doc_cp_word_class(doc_decode_cp_at(d, pos, &nxt)) != cls) break;
        if (nxt <= pos) break;
        pos = nxt;
    }
    return pos;
}

static i64 doc_line_indent_end(const NoteDoc *d, i64 s, i64 e) {
    i64 lim = i64_min(e, s + (i64)NOTE_LINE_READ_CAP);
    i64 ind = s;
    while (ind < lim) {
        u8 c = doc_byte_at(d, ind);
        if (c != ' ' && c != '\t') break;
        ind++;
    }
    return ind;
}

static void doc_cursor_line_bounds(const NoteDoc *d, i64 *out_s, i64 *out_e, i64 *out_next) {
    doc_line_bounds(d, doc_line_from_offset(d, d->cursor), out_s, out_e, out_next);
}

i64 doc_step_right(const NoteDoc *d, i64 pos) {
    if (!d) return 0;
    pos = i64_clamp(0, pos, d->total_bytes);
    if (pos >= d->total_bytes) return d->total_bytes;
    i64 next = pos;
    (void)doc_decode_cp_at(d, pos, &next);
    return (next > pos) ? next : (pos + 1);
}

i64 doc_step_left(const NoteDoc *d, i64 pos) {
    if (!d) return 0;
    pos = i64_clamp(0, pos, d->total_bytes);
    if (pos <= 0) return 0;
    i64 start = i64_max(0, pos - UTF8_LEN_4);
    u8 buf[UTF8_LEN_4];
    i64 n = doc_read_bytes(d, start, buf, pos - start);
    if (n <= 0) return pos - 1;
    if (n >= 2 && buf[n - 1] == '\n' && buf[n - 2] == '\r') return pos - 2;
    if (buf[n - 1] < UTF8_ASCII_LIMIT) return pos - 1;
    for (i64 k = UTF8_LEN_2; k <= n; ++k) {
        i64 step = 0;
        (void)doc_utf8_decode_strict(buf + n - k, k, &step);
        if (step == k) return pos - k;
    }
    return pos - 1;
}

i64 doc_word_left(const NoteDoc *d, i64 pos) {
    if (!d) return 0;
    pos = i64_clamp(0, pos, d->total_bytes);
    if (pos <= 0) return 0;
    i64 p = doc_step_left(d, pos);
    DocWordClass cls = doc_cp_word_class(doc_decode_cp_at(d, p, 0));
    if (cls == DOC_WC_NEWLINE) return p;
    if (cls == DOC_WC_SPACE) {
        p = doc_skip_class_left(d, p, DOC_WC_SPACE);
        if (p <= 0) return 0;
        i64 prev = doc_step_left(d, p);
        DocWordClass pc = doc_cp_word_class(doc_decode_cp_at(d, prev, 0));
        if (pc == DOC_WC_NEWLINE) return p;
        p = prev;
        cls = pc;
    }
    return doc_skip_class_left(d, p, cls);
}

i64 doc_word_right(const NoteDoc *d, i64 pos) {
    if (!d) return 0;
    pos = i64_clamp(0, pos, d->total_bytes);
    if (pos >= d->total_bytes) return d->total_bytes;
    i64 next = pos;
    DocWordClass cls = doc_cp_word_class(doc_decode_cp_at(d, pos, &next));
    if (cls == DOC_WC_NEWLINE) return next;
    i64 p = next;
    if (cls == DOC_WC_SPACE) {
        p = doc_skip_class_right(d, p, DOC_WC_SPACE);
        if (p >= d->total_bytes) return d->total_bytes;
        i64 nxt = p;
        DocWordClass nc = doc_cp_word_class(doc_decode_cp_at(d, p, &nxt));
        if (nc == DOC_WC_NEWLINE) return p;
        cls = nc;
        p = nxt;
    }
    return doc_skip_class_right(d, p, cls);
}

void doc_expand_word_at(const NoteDoc *d, i64 pos, i64 *out_lo, i64 *out_hi) {
    if (!d || d->total_bytes <= 0) {
        if (out_lo) *out_lo = 0;
        if (out_hi) *out_hi = 0;
        return;
    }
    pos = i64_clamp(0, pos, d->total_bytes);
    if (pos == d->total_bytes || doc_cp_word_class(doc_decode_cp_at(d, pos, 0)) == DOC_WC_NEWLINE) {
        if (pos > 0) {
            i64 prev = doc_step_left(d, pos);
            if (doc_cp_word_class(doc_decode_cp_at(d, prev, 0)) != DOC_WC_NEWLINE) pos = prev;
        }
    }
    i64 hi = pos;
    DocWordClass cls = (pos < d->total_bytes)
        ? doc_cp_word_class(doc_decode_cp_at(d, pos, &hi)) : DOC_WC_NEWLINE;
    if (cls == DOC_WC_NEWLINE) {
        if (out_lo) *out_lo = pos;
        if (out_hi) *out_hi = pos;
        return;
    }
    if (out_lo) *out_lo = doc_skip_class_left(d, pos, cls);
    if (out_hi) *out_hi = doc_skip_class_right(d, hi, cls);
}

b32 doc_sel_range(const NoteDoc *d, i64 *out_lo, i64 *out_hi) {
    if (!d) {
        if (out_lo) *out_lo = 0;
        if (out_hi) *out_hi = 0;
        return 0;
    }
    if (d->has_sel && d->sel_anchor != d->cursor) {
        if (out_lo) *out_lo = i64_min(d->cursor, d->sel_anchor);
        if (out_hi) *out_hi = i64_max(d->cursor, d->sel_anchor);
        return 1;
    }
    if (out_lo) *out_lo = d->cursor;
    if (out_hi) *out_hi = d->cursor;
    return 0;
}

void doc_clear_sel(NoteDoc *d) {
    if (!d) return;
    d->has_sel = 0;
    d->sel_anchor = d->cursor;
}

void doc_move_cursor(NoteDoc *d, i64 target, b32 extend_sel) {
    if (!d) return;
    target = i64_clamp(0, target, d->total_bytes);
    if (extend_sel) {
        if (!d->has_sel) {
            d->sel_anchor = d->cursor;
            d->has_sel = 1;
        }
        d->cursor = target;
        if (d->cursor == d->sel_anchor) d->has_sel = 0;
    } else {
        d->cursor = target;
        d->sel_anchor = target;
        d->has_sel = 0;
    }
    d->preferred_x = IDX_NONE;
}

void doc_select_all(NoteDoc *d) {
    if (!d) return;
    d->sel_anchor = 0;
    d->cursor = d->total_bytes;
    d->has_sel = (d->total_bytes > 0);
    d->preferred_x = IDX_NONE;
}

void doc_select_line(NoteDoc *d) {
    if (!d) return;
    i64 s = 0;
    i64 next = 0;
    doc_cursor_line_bounds(d, &s, 0, &next);
    d->sel_anchor = s;
    d->cursor = next;
    d->has_sel = (next != s);
    d->preferred_x = IDX_NONE;
}

void doc_move_home(NoteDoc *d, b32 extend_sel) {
    if (!d) return;
    i64 s = 0;
    i64 e = 0;
    doc_cursor_line_bounds(d, &s, &e, 0);
    i64 ind = doc_line_indent_end(d, s, e);
    doc_move_cursor(d, (d->cursor != ind && ind < e) ? ind : s, extend_sel);
}

void doc_move_end(NoteDoc *d, b32 extend_sel) {
    if (!d) return;
    i64 e = 0;
    doc_cursor_line_bounds(d, 0, &e, 0);
    doc_move_cursor(d, e, extend_sel);
}

void doc_move_vertical_logical(NoteDoc *d, i64 delta_lines, b32 extend_sel) {
    if (!d) return;
    i64 total = doc_total_lines(d);
    i64 cur_line = doc_line_from_offset(d, d->cursor);
    i64 target_col = (d->preferred_x >= 0) ? (i64)d->preferred_x : doc_col_from_offset(d, d->cursor);
    target_col = i64_clamp(0, target_col, (i64)I32_MAX);
    i64 min_delta = -cur_line;
    i64 max_delta = (total - 1) - cur_line;
    i64 new_line = cur_line + i64_clamp(min_delta, delta_lines, max_delta);
    i64 ns = 0;
    i64 ne = 0;
    doc_line_bounds(d, new_line, &ns, &ne, 0);

    i64 pos = ns;
    i64 col = 0;
    while (pos < ne && col < target_col) {
        i64 next = doc_step_right(d, pos);
        if (next <= pos) break;
        pos = next;
        col++;
    }
    i32 saved_pref = (i32)target_col;
    doc_move_cursor(d, pos, extend_sel);
    d->preferred_x = saved_pref;
}

/* ---- Fast Content Signature, Line Helpers & Streaming Search ---- */

static u64 doc_fnv_feed(u64 h, const u8 *buf, i64 len) {
    for (i64 i = 0; i < len; ++i) {
        h ^= (u64)buf[i];
        h *= FNV1A_64_PRIME;
    }
    return h;
}

u64 doc_content_signature(const NoteDoc *d) {
    if (!d) return 0;
    u64 h = FNV1A_64_OFFSET;
    u8 tb_bytes[DOC_U64_BYTES];
    u64 tb = (u64)d->total_bytes;
    for (i32 i = 0; i < DOC_U64_BYTES; ++i) {
        tb_bytes[i] = (u8)((tb >> (i * DOC_BYTE_BITS)) & BYTE_MASK);
    }
    h = doc_fnv_feed(h, tb_bytes, DOC_U64_BYTES);
    if (d->total_bytes <= 0) return h;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, NOTE_SAMPLE_BYTES);
    i64 head_n = doc_read_bytes(d, 0, buf, NOTE_SAMPLE_BYTES);
    h = doc_fnv_feed(h, buf, head_n);
    if (d->total_bytes > NOTE_SAMPLE_BYTES) {
        if (d->total_bytes > (i64)NOTE_SAMPLE_BYTES * 2) {
            i64 q = d->total_bytes / DOC_SIG_QUARTERS;
            i64 mids[DOC_SIG_MID_COUNT] = { q, d->total_bytes / 2, d->total_bytes - q };
            for (i32 i = 0; i < DOC_SIG_MID_COUNT; ++i) {
                i64 off = i64_clamp(0, mids[i], d->total_bytes - (i64)NOTE_SAMPLE_BYTES);
                i64 mid_n = doc_read_bytes(d, off, buf, NOTE_SAMPLE_BYTES);
                h = doc_fnv_feed(h, buf, mid_n);
            }
        }
        i64 tail_n = doc_read_bytes(d, d->total_bytes - NOTE_SAMPLE_BYTES, buf, NOTE_SAMPLE_BYTES);
        h = doc_fnv_feed(h, buf, tail_n);
    }
    scratch_end(scratch);
    return h;
}

i64 doc_col_from_offset(const NoteDoc *d, i64 offset) {
    enum { DOC_COL_FAST_WIN = 256 };
    if (!d || offset <= 0) return 0;
    offset = i64_clamp(0, offset, d->total_bytes);
    i64 fast_start = i64_max(0, offset - (i64)DOC_COL_FAST_WIN);
    i64 fast_len = offset - fast_start;
    if (fast_len > 0) {
        u8 sbuf[DOC_COL_FAST_WIN];
        i64 got = doc_read_bytes(d, fast_start, sbuf, fast_len);
        i64 col = 0;
        for (i64 i = got - 1; i >= 0; --i) {
            u8 b = sbuf[i];
            if (b == '\n' || b == '\r') return col;
            if ((b & UTF8_CONT_MASK) != UTF8_CONT_TAG) col++;
        }
        if (fast_start == 0) return col;
    }
    i64 win_start = i64_max(0, offset - (i64)NOTE_LINE_READ_CAP);
    i64 len = offset - win_start;
    if (len <= 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, (isize)len);
    i64 got = buf ? doc_read_bytes(d, win_start, buf, len) : 0;
    i64 col = 0;
    for (i64 i = got - 1; i >= 0; --i) {
        u8 b = buf[i];
        if (b == '\n' || b == '\r') break;
        if ((b & UTF8_CONT_MASK) != UTF8_CONT_TAG) col++;
    }
    scratch_end(scratch);
    return col;
}

i64 doc_read_line(const NoteDoc *d, i64 line_idx, u8 *dst, i64 dst_cap,
                  i64 *out_start, i64 *out_full_len) {
    if (!d) {
        if (out_start) *out_start = 0;
        if (out_full_len) *out_full_len = 0;
        return 0;
    }
    i64 total = doc_total_lines(d);
    line_idx = i64_clamp(0, line_idx, total - 1);
    i64 s = doc_offset_from_line(d, line_idx);
    if (out_start) *out_start = s;
    if (s >= d->total_bytes) {
        if (out_full_len) *out_full_len = 0;
        return 0;
    }

    i64 copy_cap = (dst && dst_cap > 0) ? dst_cap : 0;
    i64 scan_cap = out_full_len ? i64_max(copy_cap, (i64)DOC_LINE_SCAN_LIMIT) : copy_cap;
    i64 scan_lim = i64_min(d->total_bytes - s, scan_cap);

    i64 copied = 0;
    i64 scanned = 0;
    i64 p_off = 0;
    i32 pi = doc_find_piece_for_offset(d, s, &p_off);
    i64 cur = s;
    b32 hit_eol = 0;

    while (pi < d->piece_count && scanned < scan_lim && !hit_eol) {
        const NotePiece *p = &d->pieces[pi];
        const u8 *ptr = doc_piece_ptr(d, p);
        i64 local = cur - p_off;
        i64 avail = i64_min(p->len - local, scan_lim - scanned);
        i64 seg_len = avail;
        for (i64 k = 0; k < avail; ++k) {
            u8 c = ptr[local + k];
            if (c == '\n' || c == '\r') {
                seg_len = k;
                hit_eol = 1;
                break;
            }
        }
        if (copied < copy_cap && seg_len > 0) {
            i64 take = i64_min(seg_len, copy_cap - copied);
            mem_copy(dst + copied, ptr + local, (usize)take);
            copied += take;
        }
        scanned += seg_len;
        p_off += p->len;
        cur = p_off;
        pi++;
    }

    if (out_full_len) *out_full_len = scanned;
    return copied;
}

Str doc_eol_label(NoteEol eol) {
    if (eol == NOTE_EOL_CRLF) return STR("CRLF");
    if (eol == NOTE_EOL_CR) return STR("CR");
    return STR("LF");
}

static b32 doc_buf_match_at(const u8 *hay, const u8 *needle, isize nlen, b32 case_sensitive) {
    if (case_sensitive) return mem_eq(hay, needle, (usize)nlen);
    for (isize i = 0; i < nlen; ++i) {
        if (ascii_lower(hay[i]) != ascii_lower(needle[i])) return 0;
    }
    return 1;
}

static u8 *doc_find_chunk_alloc(Arena *a, isize qlen, i64 *out_cap, b32 *out_heap) {
    if (qlen <= 0 || (i64)qlen > I64_MAX / 2 || (i64)qlen > (i64)(ISIZE_MAX / 2)) {
        *out_cap = 0;
        *out_heap = 0;
        return 0;
    }
    i64 cap = i64_max((i64)NOTE_FIND_CHUNK_BYTES, (i64)qlen * 2);
    b32 heap = (cap > NOTE_FIND_CHUNK_BYTES);
    *out_cap = cap;
    *out_heap = heap;
    return heap ? (u8 *)os_mem_alloc((usize)cap) : arena_push_raw(a, u8, (isize)cap);
}

static inline b32 doc_find_is_word_byte(u8 b) {
    return ascii_is_alnum(b) || b == '_' || b >= UTF8_ASCII_LIMIT;
}

static b32 doc_find_whole_word_ok(const NoteDoc *d, i64 lo, i64 hi, Str query) {
    if (!query.data || query.len <= 0) return 1;
    if (doc_find_is_word_byte(query.data[0]) && lo > 0 &&
        doc_find_is_word_byte(doc_byte_at(d, lo - 1))) {
        return 0;
    }
    if (doc_find_is_word_byte(query.data[query.len - 1]) && hi < d->total_bytes &&
        doc_find_is_word_byte(doc_byte_at(d, hi))) {
        return 0;
    }
    return 1;
}

static inline b32 doc_find_match_ww(const NoteDoc *d, const u8 *chunk, i64 chunk_off, i64 idx,
                                    Str query, u8 first, b32 case_sensitive, b32 whole_word) {
    u8 c = case_sensitive ? chunk[idx] : ascii_lower(chunk[idx]);
    if (c != first || !doc_buf_match_at(chunk + idx, query.data, query.len, case_sensitive)) {
        return 0;
    }
    return !whole_word ||
           doc_find_whole_word_ok(d, chunk_off + idx, chunk_off + idx + (i64)query.len, query);
}

static b32 doc_find_range_ex(const NoteDoc *d, Str query, i64 lo, i64 hi,
                             b32 case_sensitive, b32 whole_word, b32 backward,
                             u8 *chunk, i64 chunk_cap, i64 *out_pos) {
    i64 qlen = (i64)query.len;
    u8 first = case_sensitive ? query.data[0] : ascii_lower(query.data[0]);
    if (!backward) {
        if (hi - lo < qlen) return 0;
        i64 pos = lo;
        while (pos < hi) {
            i64 to_read = i64_min(chunk_cap, hi - pos);
            if (to_read < qlen) break;
            i64 got = doc_read_bytes(d, pos, chunk, to_read);
            if (got < qlen) break;
            for (i64 i = 0; i <= got - qlen; ++i) {
                if (doc_find_match_ww(d, chunk, pos, i, query, first, case_sensitive, whole_word)) {
                    *out_pos = pos + i;
                    return 1;
                }
            }
            if (pos + got >= hi) break;
            pos += got - (qlen - 1);
        }
        return 0;
    }
    i64 last_start = i64_min(hi - 1, d->total_bytes - qlen);
    if (hi <= lo || last_start < lo) return 0;
    i64 step = chunk_cap - (qlen - 1);
    i64 cur_end = last_start + qlen;
    while (cur_end - qlen >= lo) {
        i64 win_start = i64_max(lo, cur_end - chunk_cap);
        i64 got = doc_read_bytes(d, win_start, chunk, cur_end - win_start);
        for (i64 i = got - qlen; i >= 0; --i) {
            if (win_start + i >= hi) continue;
            if (doc_find_match_ww(d, chunk, win_start, i, query, first, case_sensitive, whole_word)) {
                *out_pos = win_start + i;
                return 1;
            }
        }
        if (win_start <= lo) break;
        cur_end -= step;
    }
    return 0;
}

b32 doc_find_next_ex(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                     b32 whole_word, b32 backward, i64 *out_lo, i64 *out_hi) {
    if (!d || !query.data || query.len <= 0 || (i64)query.len > d->total_bytes) return 0;
    from_off = i64_clamp(0, from_off, d->total_bytes);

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
        found = doc_find_range_ex(d, query, from_off, d->total_bytes,
                                  case_sensitive, whole_word, 0, chunk, chunk_cap, &found_pos);
        if (!found && from_off > 0) {
            i64 wrap_end = i64_min(d->total_bytes, from_off + (i64)query.len - 1);
            found = doc_find_range_ex(d, query, 0, wrap_end,
                                      case_sensitive, whole_word, 0, chunk, chunk_cap, &found_pos);
        }
    } else {
        found = doc_find_range_ex(d, query, 0, from_off,
                                  case_sensitive, whole_word, 1, chunk, chunk_cap, &found_pos);
        if (!found) {
            found = doc_find_range_ex(d, query, from_off, d->total_bytes,
                                      case_sensitive, whole_word, 1, chunk, chunk_cap, &found_pos);
        }
    }

    if (heap_chunk) os_mem_free(chunk);
    scratch_end(scratch);
    if (!found) return 0;
    if (out_lo) *out_lo = found_pos;
    if (out_hi) *out_hi = found_pos + (i64)query.len;
    return 1;
}

i32 doc_count_matches_ex2(const NoteDoc *d, Str query, b32 case_sensitive,
                          b32 whole_word, i32 cap, b32 *out_capped) {
    if (out_capped) *out_capped = 0;
    if (!d || !query.data || query.len <= 0 || (i64)query.len > d->total_bytes) return 0;
    if (cap <= 0) cap = NOTE_MAX_FIND_COUNT;

    ArenaTemp scratch = scratch_begin(0, 0);
    i64 chunk_cap = 0;
    b32 heap_chunk = 0;
    u8 *chunk = doc_find_chunk_alloc(scratch.arena, query.len, &chunk_cap, &heap_chunk);
    if (!chunk) {
        scratch_end(scratch);
        return 0;
    }

    b32 byte_capped = (d->total_bytes > (i64)DOC_FIND_COUNT_MAX_BYTES) ? 1 : 0;
    i64 scan_end = byte_capped ? (i64)DOC_FIND_COUNT_MAX_BYTES : d->total_bytes;
    i64 qlen = (i64)query.len;
    i64 pos = 0;
    u8 first = case_sensitive ? query.data[0] : ascii_lower(query.data[0]);
    i32 count = 0;
    while (count < cap && pos + qlen <= scan_end) {
        i64 got = doc_read_bytes(d, pos, chunk, i64_min(chunk_cap, scan_end - pos));
        if (got < qlen) break;
        i64 lim = got - qlen;
        i64 i = 0;
        while (i <= lim && count < cap) {
            if (doc_find_match_ww(d, chunk, pos, i, query, first, case_sensitive, whole_word)) {
                count++;
                i += qlen;
            } else {
                i++;
            }
        }
        if (pos + got >= scan_end) break;
        pos = i64_max(pos + i, pos + got - (qlen - 1));
    }

    b32 capped = (count >= cap) ? 1 : 0;
    if (byte_capped) {
        if (count > 0) {
            capped = 1;
        } else {
            i64 probe_from = i64_max(0, scan_end - (qlen - 1));
            i64 found_pos = 0;
            if (doc_find_range_ex(d, query, probe_from, d->total_bytes,
                                  case_sensitive, whole_word, 0, chunk, chunk_cap, &found_pos)) {
                count = 1;
                capped = 1;
            }
        }
    }

    if (heap_chunk) os_mem_free(chunk);
    scratch_end(scratch);
    if (out_capped) *out_capped = capped;
    return count;
}

i32 doc_count_matches_ex(const NoteDoc *d, Str query, b32 case_sensitive,
                         b32 whole_word, i32 cap) {
    return doc_count_matches_ex2(d, query, case_sensitive, whole_word, cap, 0);
}

b32 doc_find_next(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                  b32 backward, i64 *out_lo, i64 *out_hi) {
    return doc_find_next_ex(d, query, from_off, case_sensitive, 0, backward, out_lo, out_hi);
}

i32 doc_count_matches(const NoteDoc *d, Str query, b32 case_sensitive, i32 cap) {
    return doc_count_matches_ex(d, query, case_sensitive, 0, cap);
}
