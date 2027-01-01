#pragma once

/*
 * app/note_undo_coalesce.h — Smart Prose & Code Undo Coalescing Helpers (Pure C11).
 * Included by app/note_undo.c.
 */

typedef u8 UndoCharClass;
enum {
    UNDO_CLS_NEWLINE = 0,
    UNDO_CLS_SPACE   = 1,
    UNDO_CLS_WORD    = 2,
    UNDO_CLS_PUNCT   = 3,
};

enum {
    UNDO_UCP_NBSP           = 0x00A0u,
    UNDO_UCP_LATIN_EXT_LO   = 0x00C0u,
    UNDO_UCP_LATIN_EXT_HI   = 0x02AFu,
    UNDO_UCP_GREEK_LO       = 0x0370u,
    UNDO_UCP_CYRILLIC_HI    = 0x052Fu,
    UNDO_UCP_HANGUL_JAMO_LO = 0x1100u,
    UNDO_UCP_HANGUL_JAMO_HI = 0x11FFu,
    UNDO_UCP_IDEO_SPACE     = 0x3000u,
    UNDO_UCP_HIRAGANA_LO    = 0x3040u,
    UNDO_UCP_HIRAGANA_HI    = 0x309Fu,
    UNDO_UCP_KATAKANA_LO    = 0x30A0u,
    UNDO_UCP_KATAKANA_HI    = 0x30FFu,
    UNDO_UCP_HANGUL_COMP_LO = 0x3130u,
    UNDO_UCP_HANGUL_COMP_HI = 0x318Fu,
    UNDO_UCP_KATA_EXT_LO    = 0x31F0u,
    UNDO_UCP_KATA_EXT_HI    = 0x31FFu,
    UNDO_UCP_HAN_EXTA_LO    = 0x3400u,
    UNDO_UCP_HAN_EXTA_HI    = 0x4DBFu,
    UNDO_UCP_HAN_LO         = 0x4E00u,
    UNDO_UCP_HAN_HI         = 0x9FFFu,
    UNDO_UCP_HANGUL_SYL_LO  = 0xAC00u,
    UNDO_UCP_HANGUL_SYL_HI  = 0xD7AFu,
    UNDO_UCP_HAN_COMP_LO    = 0xF900u,
    UNDO_UCP_HAN_COMP_HI    = 0xFAFFu,
    UNDO_UCP_HALF_KATA_LO   = 0xFF66u,
    UNDO_UCP_HALF_KATA_HI   = 0xFF9Fu,
    UNDO_UCP_HAN_EXTB_LO    = 0x20000u,
    UNDO_UCP_HAN_EXTB_HI    = 0x2A6DFu,
};

static UndoCharClass undo_cp_class(u32 cp) {
    if (cp == '\n' || cp == '\r') return UNDO_CLS_NEWLINE;
    if (cp == ' ' || cp == '\t' || cp == '\v' || cp == '\f' ||
        cp == UNDO_UCP_NBSP || cp == UNDO_UCP_IDEO_SPACE) {
        return UNDO_CLS_SPACE;
    }
    if (cp < UTF8_ASCII_LIMIT) {
        return (ascii_is_alnum((u8)cp) || cp == '_') ? UNDO_CLS_WORD : UNDO_CLS_PUNCT;
    }
    if ((cp >= UNDO_UCP_LATIN_EXT_LO && cp <= UNDO_UCP_LATIN_EXT_HI) ||
        (cp >= UNDO_UCP_GREEK_LO && cp <= UNDO_UCP_CYRILLIC_HI) ||
        (cp >= UNDO_UCP_HANGUL_JAMO_LO && cp <= UNDO_UCP_HANGUL_JAMO_HI) ||
        (cp >= UNDO_UCP_HIRAGANA_LO && cp <= UNDO_UCP_HIRAGANA_HI) ||
        (cp >= UNDO_UCP_KATAKANA_LO && cp <= UNDO_UCP_KATAKANA_HI) ||
        (cp >= UNDO_UCP_HANGUL_COMP_LO && cp <= UNDO_UCP_HANGUL_COMP_HI) ||
        (cp >= UNDO_UCP_KATA_EXT_LO && cp <= UNDO_UCP_KATA_EXT_HI) ||
        (cp >= UNDO_UCP_HAN_EXTA_LO && cp <= UNDO_UCP_HAN_EXTA_HI) ||
        (cp >= UNDO_UCP_HAN_LO && cp <= UNDO_UCP_HAN_HI) ||
        (cp >= UNDO_UCP_HANGUL_SYL_LO && cp <= UNDO_UCP_HANGUL_SYL_HI) ||
        (cp >= UNDO_UCP_HAN_COMP_LO && cp <= UNDO_UCP_HAN_COMP_HI) ||
        (cp >= UNDO_UCP_HALF_KATA_LO && cp <= UNDO_UCP_HALF_KATA_HI) ||
        (cp >= UNDO_UCP_HAN_EXTB_LO && cp <= UNDO_UCP_HAN_EXTB_HI)) {
        return UNDO_CLS_WORD;
    }
    return UNDO_CLS_PUNCT;
}

static UndoCharClass undo_first_cp_class(const u8 *bytes, i64 len) {
    if (!bytes || len <= 0) return UNDO_CLS_NEWLINE;
    const u8 *p = bytes;
    return undo_cp_class(utf8_next(&p, bytes + len));
}

static UndoCharClass undo_last_cp_class(const u8 *bytes, i64 len) {
    if (!bytes || len <= 0) return UNDO_CLS_NEWLINE;
    i64 pos = len - 1;
    i64 min_pos = i64_max(0, len - (i64)UTF8_LEN_4);
    while (pos > min_pos && (bytes[pos] & (u8)UTF8_CONT_MASK) == (u8)UTF8_CONT_TAG) pos--;
    const u8 *p = bytes + pos;
    return undo_cp_class(utf8_next(&p, bytes + len));
}

static b32 undo_type_allows(UndoCharClass prev_cls, UndoCharClass next_cls) {
    if (prev_cls == UNDO_CLS_NEWLINE || next_cls == UNDO_CLS_NEWLINE) return 0;
    if (next_cls == UNDO_CLS_SPACE) return 1;
    return prev_cls == next_cls;
}

static b32 undo_can_coalesce_type(const u8 *prev_bytes, i64 prev_len,
                                  const u8 *ins_bytes, i64 ins_len) {
    if (!prev_bytes || prev_len <= 0 || !ins_bytes || ins_len <= 0) return 0;
    UndoCharClass cur = undo_last_cp_class(prev_bytes, prev_len);
    if (cur == UNDO_CLS_NEWLINE) return 0;
    const u8 *p = ins_bytes;
    const u8 *end = ins_bytes + ins_len;
    while (p < end) {
        UndoCharClass nxt = undo_cp_class(utf8_next(&p, end));
        if (!undo_type_allows(cur, nxt)) return 0;
        cur = nxt;
    }
    return 1;
}

static b32 undo_can_coalesce_del(const u8 *prev_bytes, i64 prev_len,
                                 const u8 *del_bytes, i64 del_len, b32 is_bs) {
    if (!prev_bytes || prev_len <= 0 || !del_bytes || del_len <= 0) return 0;
    UndoCharClass edge = is_bs ? undo_first_cp_class(prev_bytes, prev_len)
                               : undo_last_cp_class(prev_bytes, prev_len);
    if (edge == UNDO_CLS_NEWLINE) return 0;
    const u8 *p = del_bytes;
    const u8 *end = del_bytes + del_len;
    while (p < end) {
        UndoCharClass cls = undo_cp_class(utf8_next(&p, end));
        if (cls == UNDO_CLS_NEWLINE || cls != edge) return 0;
    }
    return 1;
}

static b32 undo_blob_extend(NoteUndoLog *u, i64 *io_off, i64 *io_len,
                            const u8 *bytes, i64 add_len, b32 prepend) {
    i64 cur_off = *io_off;
    i64 cur_len = *io_len;
    if (add_len <= 0 || cur_len > (i64)UNDO_COALESCE_ENTRY_MAX - add_len) return 0;
    b32 at_tail = (cur_off + cur_len == u->blob_len);
    i64 need = at_tail ? (u->blob_len + add_len) : (u->blob_len + cur_len + add_len);
    if (!undo_ensure_blob(u, need)) return 0;

    i64 dst_off = at_tail ? cur_off : u->blob_len;
    if (prepend) {
        mem_move(u->blob + dst_off + add_len, u->blob + cur_off, (usize)cur_len);
        mem_copy(u->blob + dst_off, bytes, (usize)add_len);
    } else {
        if (!at_tail) mem_copy(u->blob + dst_off, u->blob + cur_off, (usize)cur_len);
        mem_copy(u->blob + dst_off + cur_len, bytes, (usize)add_len);
    }
    *io_off = dst_off;
    *io_len = cur_len + add_len;
    u->blob_len = dst_off + *io_len;
    return 1;
}

static b32 undo_try_coalesce(NoteUndoLog *u, NoteUndoKind kind, i64 offset,
                             const u8 *del_bytes, i64 del_len,
                             const u8 *ins_bytes, i64 ins_len,
                             i64 cur_after, i64 anc_after, b32 has_sel_after,
                             f64 now_sec, f64 coalesce_window_sec) {
    if (u->group_depth != 0 || u->break_coalesce || u->cursor <= 0 ||
        u->saved_pos.v == (u32)u->cursor + 1u || kind == UNDO_OP_OTHER || coalesce_window_sec <= 0.0) {
        return 0;
    }

    NoteUndoEntry *prev = &u->entries[u->cursor - 1];
    f64 dt = now_sec - prev->time_sec;
    if (prev->kind != kind || dt < 0.0 || dt > coalesce_window_sec) return 0;

    if (kind == UNDO_OP_TYPE) {
        if (del_len != 0 || prev->del_len != 0 || prev->ins_len <= 0 ||
            ins_len <= 0 || ins_len > UNDO_COALESCE_MAX_BYTES) return 0;
        if (offset != prev->offset + prev->ins_len) return 0;
        if (!undo_can_coalesce_type(u->blob + prev->ins_off, prev->ins_len,
                                    ins_bytes, ins_len)) return 0;
        if (!undo_blob_extend(u, &prev->ins_off, &prev->ins_len, ins_bytes, ins_len, 0)) return 0;
    } else if (kind == UNDO_OP_BACKSPACE || kind == UNDO_OP_DELETE) {
        b32 is_bs = (kind == UNDO_OP_BACKSPACE);
        if (ins_len != 0 || prev->ins_len != 0 || prev->del_len <= 0 ||
            del_len <= 0 || del_len > UNDO_COALESCE_MAX_BYTES) return 0;
        if (is_bs ? (offset + del_len != prev->offset) : (offset != prev->offset)) return 0;
        if (!undo_can_coalesce_del(u->blob + prev->del_off, prev->del_len,
                                   del_bytes, del_len, is_bs)) return 0;
        if (!undo_blob_extend(u, &prev->del_off, &prev->del_len, del_bytes, del_len, is_bs)) return 0;
        if (is_bs) prev->offset = offset;
    } else {
        return 0;
    }

    prev->cur_after = cur_after;
    prev->anc_after = anc_after;
    prev->has_sel_after = has_sel_after ? 1 : 0;
    prev->time_sec = now_sec;
    return 1;
}
