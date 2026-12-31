/*
 * app/note_undo.c — Persistent Cache-Backed Delta Undo/Redo Log (Pure C11).
 *
 * Stores compact delta entries + append-only byte blob, supports timed coalescing
 * for typing/backspace/delete, grouped atomic multi-edit undo/redo, bounded memory
 * compaction, atomic disk persistence with content-signature verification, and
 * age/size-bounded cache pruning.
 */

#include "app/note_undo.h"
#include "base/base_lz.h"

enum {
    UNDO_INIT_ENTRY_CAP     = 64,
    UNDO_INIT_BLOB_CAP      = 4096,
    UNDO_GROW_FACTOR        = 2,
    UNDO_COMPACT_DIV        = 2,
    UNDO_COALESCE_MAX_BYTES = 4,
    UNDO_COALESCE_ENTRY_MAX = 65536,
    UNDO_REF_MULT           = 2,
    UNDO_PRUNE_MAX_ENTRIES  = 1024,
    UNDO_BITS_PER_BYTE      = 8,
    UNDO_U32_BYTES          = 4,
    UNDO_U64_BYTES          = 8,
    UNDO_DISK_MAGIC         = 0x55444E4Eu, /* 'NNDU' */
    UNDO_DISK_VERSION       = 1u,
    UNDO_DISK_VERSION_V2    = 2u,
    UNDO_DISK_HDR_SIZE      = 40,
    UNDO_DISK_V2_HDR_SIZE   = 64,          /* 4*u32 + 2*u64 + 2*u32 + 3*u64 */
    UNDO_DISK_ENTRY_SIZE    = 88,
    UNDO_FLAG_LZ_COMPRESSED = 1u << 0,
    UNDO_VARINT_MASK        = 0x7Fu,
    UNDO_VARINT_CONT        = 0x80u,
    UNDO_VARINT_SHIFT       = 7,
    UNDO_VARINT_LAST_SHIFT  = 63,
    UNDO_TAG_KIND_MASK      = 0x03u,
    UNDO_TAG_SEL_BEFORE     = 1u << 2,
    UNDO_TAG_SEL_AFTER      = 1u << 3,
    UNDO_TAG_SAME_GROUP     = 1u << 4,
    UNDO_TAG_HAS_DEL        = 1u << 5,
    UNDO_TAG_HAS_INS        = 1u << 6,
    UNDO_TAG_VALID_MASK     = 0x7Fu,
};

static const f64 UNDO_MAX_TIME_SEC = 1e15;
static const f64 UNDO_MS_PER_SEC   = 1000.0;
static const f64 UNDO_ROUND_HALF   = 0.5;
static const i64 UNDO_MAX_TIME_MS  = 1000000000000000000ll;
static const u64 UNDO_U32_MAX_U64  = 0xFFFFFFFFull;

typedef struct {
    u32          group_id;
    NoteUndoKind kind;
    i64          offset;
    i64          del_off;
    i64          del_len;
    i64          ins_off;
    i64          ins_len;
    i64          cur_before;
    i64          anc_before;
    b32          has_sel_before;
    i64          cur_after;
    i64          anc_after;
    b32          has_sel_after;
    f64          time_sec;
} NoteUndoEntry;

struct NoteUndoLog {
    NoteUndoEntry *entries;
    i32            count;
    i32            cap;
    i32            cursor;
    i32            saved_cursor;
    u8            *blob;
    i64            blob_len;
    i64            blob_cap;
    u32            next_group_id;
    i32            group_depth;
    u32            active_group_id;
    b32            break_coalesce;
};

/* ---- Little-Endian Alignment-Safe Serialization Helpers ---- */

static void undo_wr_le(u8 *dst, i64 *pos, u64 v, i32 nbytes) {
    u8 *p = dst + *pos;
    for (i32 i = 0; i < nbytes; ++i) p[i] = (u8)((v >> (u32)(i * UNDO_BITS_PER_BYTE)) & (u64)BYTE_MASK);
    *pos += (i64)nbytes;
}
static u64 undo_rd_le(const u8 *src, i64 *pos, i32 nbytes) {
    const u8 *p = src + *pos;
    u64 v = 0u;
    for (i32 i = 0; i < nbytes; ++i) v |= ((u64)p[i]) << (u32)(i * UNDO_BITS_PER_BYTE);
    *pos += (i64)nbytes;
    return v;
}
static u64 undo_zigzag_enc(i64 v) { return (v >= 0) ? ((u64)v << 1) : ((((u64)(-(v + 1))) << 1) | 1u); }
static i64 undo_zigzag_dec(u64 z) { return (z & 1u) ? (-(i64)(z >> 1) - 1) : (i64)(z >> 1); }
static b32 undo_add_i64(i64 a, i64 b, i64 *out) {
    if ((b > 0 && a > I64_MAX - b) || (b < 0 && a < I64_MIN - b)) return 0;
    *out = a + b;
    return 1;
}

static void undo_wr_uvarint(u8 *dst, i64 *pos, u64 v) {
    i64 p = *pos;
    while (v >= (u64)UNDO_VARINT_CONT) {
        if (dst) dst[p] = (u8)((v & (u64)UNDO_VARINT_MASK) | (u64)UNDO_VARINT_CONT);
        p++;
        v >>= (u32)UNDO_VARINT_SHIFT;
    }
    if (dst) dst[p] = (u8)v;
    *pos = p + 1;
}

static void undo_wr_svarint(u8 *dst, i64 *pos, i64 v) { undo_wr_uvarint(dst, pos, undo_zigzag_enc(v)); }

static b32 undo_rd_uvarint(const u8 *src, i64 len, i64 *pos, u64 *out) {
    u64 v = 0u;
    u32 shift = 0u;
    i64 p = *pos;
    while (p < len) {
        u8 b = src[p++];
        if (shift == (u32)UNDO_VARINT_LAST_SHIFT && b > 1u) return 0;
        v |= ((u64)(b & (u8)UNDO_VARINT_MASK)) << shift;
        if ((b & (u8)UNDO_VARINT_CONT) == 0u) {
            *pos = p;
            *out = v;
            return 1;
        }
        shift += (u32)UNDO_VARINT_SHIFT;
        if (shift > (u32)UNDO_VARINT_LAST_SHIFT) return 0;
    }
    return 0;
}

static b32 undo_rd_svarint(const u8 *src, i64 len, i64 *pos, i64 *out) {
    u64 z = 0u;
    if (!undo_rd_uvarint(src, len, pos, &z)) return 0;
    *out = undo_zigzag_dec(z);
    return 1;
}

/* ---- Internal Buffer, Compaction & Coalescing ---- */

static u32 undo_alloc_group_id(NoteUndoLog *u) {
    if (u->next_group_id == 0u) u->next_group_id = 1u;
    u32 id = u->next_group_id++;
    if (u->next_group_id == 0u) u->next_group_id = 1u;
    return id;
}
static b32 undo_ensure_entries(NoteUndoLog *u, i32 need) {
    if (need <= u->cap) return 1;
    i32 ncap = u->cap > 0 ? u->cap : UNDO_INIT_ENTRY_CAP;
    while (ncap < need) ncap = (ncap > UNDO_MAX_ENTRIES / UNDO_GROW_FACTOR) ? need : (ncap * UNDO_GROW_FACTOR);
    NoteUndoEntry *ne = (NoteUndoEntry *)os_mem_realloc(u->entries, (usize)ncap * sizeof(NoteUndoEntry));
    if (!ne) return 0;
    u->entries = ne;
    u->cap = ncap;
    return 1;
}
static b32 undo_ensure_blob(NoteUndoLog *u, i64 need) {
    if (need <= u->blob_cap) return 1;
    i64 ncap = u->blob_cap > 0 ? u->blob_cap : (i64)UNDO_INIT_BLOB_CAP;
    while (ncap < need) ncap = (ncap > (i64)UNDO_MAX_BLOB_BYTES / (i64)UNDO_GROW_FACTOR) ? need : (ncap * (i64)UNDO_GROW_FACTOR);
    u8 *nb = (u8 *)os_mem_realloc(u->blob, (usize)ncap);
    if (!nb) return 0;
    u->blob = nb;
    u->blob_cap = ncap;
    return 1;
}
static i64 undo_append_span(NoteUndoLog *u, const u8 *bytes, i64 len) {
    if (len <= 0) return 0;
    i64 off = u->blob_len;
    mem_copy(u->blob + off, bytes, (usize)len);
    u->blob_len += len;
    return off;
}
static void undo_copy_span(u8 *dst, i64 *pos, const u8 *src, i64 *io_off, i64 len) {
    if (len <= 0) {
        *io_off = 0;
        return;
    }
    mem_copy(dst + *pos, src + *io_off, (usize)len);
    *io_off = *pos;
    *pos += len;
}
static void undo_reclaim_blob_tail(NoteUndoLog *u) {
    i64 max_end = 0;
    for (i32 i = 0; i < u->count; ++i) {
        const NoteUndoEntry *e = &u->entries[i];
        if (e->del_len > 0) max_end = i64_max(max_end, e->del_off + e->del_len);
        if (e->ins_len > 0) max_end = i64_max(max_end, e->ins_off + e->ins_len);
    }
    u->blob_len = max_end;
}
static i64 undo_live_bytes(const NoteUndoLog *u, i32 from) {
    i64 live = 0;
    for (i32 i = from; i < u->count; ++i) live += u->entries[i].del_len + u->entries[i].ins_len;
    return live;
}

static void undo_compact(NoteUndoLog *u) {
    if (!u || u->count <= 0) return;
    /* Reclaim dead blob fragmentation without dropping entries unless limits are genuinely exceeded */
    i32 drop = (u->count >= UNDO_MAX_ENTRIES) ? (u->count / UNDO_COMPACT_DIV) : 0;

    if (drop > 0 && drop < u->count && u->entries[drop - 1].group_id == u->entries[drop].group_id) {
        u32 split_gid = u->entries[drop].group_id;
        i32 aligned = drop;
        while (aligned < u->count && u->entries[aligned].group_id == split_gid) aligned++;
        if (aligned < u->count) {
            drop = aligned;
        } else {
            i32 back = drop;
            while (back > 0 && u->entries[back - 1].group_id == split_gid) back--;
            if (back > 0) drop = back;
            else if (u->count >= UNDO_MAX_ENTRIES || undo_live_bytes(u, 0) > (i64)UNDO_MAX_BLOB_BYTES) drop = u->count;
            else drop = 0;
        }
    }

    i64 live = undo_live_bytes(u, drop);
    while (drop < u->count && live > (i64)UNDO_MAX_BLOB_BYTES) {
        u32 gid = u->entries[drop].group_id;
        while (drop < u->count && u->entries[drop].group_id == gid) {
            live -= (u->entries[drop].del_len + u->entries[drop].ins_len);
            drop++;
        }
    }

    i32 remain = u->count - drop;
    if (remain <= 0) {
        u->count = 0;
        u->cursor = 0;
        u->saved_cursor = IDX_NONE;
        u->blob_len = 0;
        return;
    }

    i64 new_cap = i64_max(live, (i64)UNDO_INIT_BLOB_CAP);
    u8 *new_blob = (u8 *)os_mem_alloc((usize)new_cap);
    if (!new_blob) {
        note_undo_clear(u);
        u->saved_cursor = IDX_NONE;
        os_mem_free(u->blob);
        u->blob = 0;
        u->blob_cap = 0;
        return;
    }

    i64 pos = 0;
    for (i32 i = drop; i < u->count; ++i) {
        NoteUndoEntry *e = &u->entries[i];
        undo_copy_span(new_blob, &pos, u->blob, &e->del_off, e->del_len);
        undo_copy_span(new_blob, &pos, u->blob, &e->ins_off, e->ins_len);
    }
    os_mem_free(u->blob);
    u->blob = new_blob;
    u->blob_len = pos;
    u->blob_cap = new_cap;

    if (drop > 0) {
        mem_move(u->entries, u->entries + drop, (usize)remain * sizeof(NoteUndoEntry));
        u->count = remain;
        u->cursor = i32_max(0, u->cursor - drop);
        if (u->saved_cursor >= 0) u->saved_cursor = (u->saved_cursor >= drop) ? (u->saved_cursor - drop) : IDX_NONE;
    }
}

static b32 undo_has_type_break_byte(const u8 *bytes, i64 len) {
    for (i64 i = 0; i < len; ++i) {
        if (bytes[i] == ' ' || bytes[i] == '\t' || bytes[i] == '\n' || bytes[i] == '\r') return 1;
    }
    return 0;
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
        u->saved_cursor == u->cursor || kind == UNDO_OP_OTHER || coalesce_window_sec <= 0.0) return 0;

    NoteUndoEntry *prev = &u->entries[u->cursor - 1];
    f64 dt = now_sec - prev->time_sec;
    if (prev->kind != kind || dt < 0.0 || dt > coalesce_window_sec) return 0;

    if (kind == UNDO_OP_TYPE) {
        if (del_len != 0 || prev->del_len != 0 || ins_len <= 0 || ins_len > UNDO_COALESCE_MAX_BYTES) return 0;
        if (offset != prev->offset + prev->ins_len || undo_has_type_break_byte(ins_bytes, ins_len)) return 0;
        if (!undo_blob_extend(u, &prev->ins_off, &prev->ins_len, ins_bytes, ins_len, 0)) return 0;
    } else if (kind == UNDO_OP_BACKSPACE || kind == UNDO_OP_DELETE) {
        b32 is_bs = (kind == UNDO_OP_BACKSPACE);
        if (ins_len != 0 || prev->ins_len != 0 || del_len <= 0 || del_len > UNDO_COALESCE_MAX_BYTES) return 0;
        if (is_bs ? (offset + del_len != prev->offset) : (offset != prev->offset)) return 0;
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

static void undo_mark_dirty(NoteDoc *d, f64 now_sec) {
    d->undo_dirty = 1;
    if (d->undo_dirty_since == 0.0) d->undo_dirty_since = now_sec;
    doc_refresh_dirty(d);
}
static i32 undo_count_groups(const NoteUndoLog *u, i32 lo, i32 hi) {
    i32 groups = 0;
    u32 last_gid = 0u;
    for (i32 i = lo; i < hi; ++i) {
        if (i == lo || u->entries[i].group_id != last_gid) {
            groups++;
            last_gid = u->entries[i].group_id;
        }
    }
    return groups;
}
/* ---- Public Lifecycle & Recording API ---- */
NoteUndoLog *note_undo_create(void) {
    NoteUndoLog *u = (NoteUndoLog *)os_mem_calloc(1, sizeof(NoteUndoLog));
    if (u) note_undo_clear(u);
    return u;
}
void note_undo_destroy(NoteUndoLog *u) {
    if (!u) return;
    os_mem_free(u->entries);
    os_mem_free(u->blob);
    os_mem_free(u);
}
void note_undo_clear(NoteUndoLog *u) {
    if (!u) return;
    u->count = 0;
    u->cursor = 0;
    u->saved_cursor = 0;
    u->blob_len = 0;
    u->group_depth = 0;
    u->active_group_id = 0u;
    u->break_coalesce = 1;
    u->next_group_id = 1u;
}
void note_undo_mark_saved(NoteUndoLog *u) { if (u) u->saved_cursor = u->cursor; }
b32 note_undo_is_at_saved(const NoteUndoLog *u) { return (u && u->saved_cursor >= 0 && u->cursor == u->saved_cursor) ? 1 : 0; }
void note_undo_begin_group(NoteDoc *d) {
    if (!d || !d->undo) return;
    NoteUndoLog *u = d->undo;
    if (u->group_depth == 0) {
        u->active_group_id = undo_alloc_group_id(u);
        u->break_coalesce = 1;
    }
    u->group_depth++;
}
void note_undo_end_group(NoteDoc *d) {
    if (!d || !d->undo || d->undo->group_depth <= 0) return;
    NoteUndoLog *u = d->undo;
    u->group_depth--;
    if (u->group_depth == 0) {
        u->active_group_id = 0u;
        u->break_coalesce = 1;
    }
}
void note_undo_break_coalesce(NoteDoc *d) { if (d && d->undo) d->undo->break_coalesce = 1; }
static b32 undo_prepare_slot(NoteUndoLog *u, i64 need_bytes) {
    if (u->count > u->cursor) {
        u->count = u->cursor;
        if (u->saved_cursor > u->cursor) u->saved_cursor = IDX_NONE;
        undo_reclaim_blob_tail(u);
    }
    if (u->count >= UNDO_MAX_ENTRIES || u->blob_len > (i64)UNDO_MAX_BLOB_BYTES - need_bytes) undo_compact(u);
    return undo_ensure_entries(u, u->count + 1) && undo_ensure_blob(u, u->blob_len + need_bytes);
}

static void undo_push_entry(NoteDoc *d, NoteUndoLog *u, NoteUndoKind kind, i64 offset,
                            i64 del_off, i64 del_len, i64 ins_off, i64 ins_len,
                            i64 cur_before, i64 anc_before, b32 has_sel_before,
                            i64 cur_after,  i64 anc_after,  b32 has_sel_after, f64 now_sec) {
    u32 gid = (u->group_depth > 0 && u->active_group_id != 0u) ? u->active_group_id : undo_alloc_group_id(u);
    NoteUndoEntry e = {
        gid, kind, offset, del_off, del_len, ins_off, ins_len,
        cur_before, anc_before, has_sel_before ? 1 : 0, cur_after, anc_after, has_sel_after ? 1 : 0, now_sec,
    };
    u->entries[u->count++] = e;
    u->cursor = u->count;
    if (u->group_depth == 0) u->break_coalesce = 0;
    if (u->count >= UNDO_MAX_ENTRIES || u->blob_len > (i64)UNDO_MAX_BLOB_BYTES) undo_compact(u);
    undo_mark_dirty(d, now_sec);
}

void note_undo_record(NoteDoc *d, NoteUndoKind kind, i64 offset,
                      const u8 *del_bytes, i64 del_len, const u8 *ins_bytes, i64 ins_len,
                      i64 cur_before, i64 anc_before, b32 has_sel_before,
                      i64 cur_after,  i64 anc_after,  b32 has_sel_after,
                      f64 now_sec, f64 coalesce_window_sec) {
    if (!d || !d->undo || del_len < 0 || ins_len < 0 || (del_len == 0 && ins_len == 0)) return;
    if ((del_len > 0 && !del_bytes) || (ins_len > 0 && !ins_bytes)) return;
    NoteUndoLog *u = d->undo;
    if (del_len > (i64)UNDO_MAX_BLOB_BYTES || ins_len > (i64)UNDO_MAX_BLOB_BYTES ||
        del_len + ins_len > (i64)UNDO_MAX_BLOB_BYTES) {
        note_undo_clear(u);
        u->saved_cursor = IDX_NONE;
        undo_mark_dirty(d, now_sec);
        return;
    }
    if (u->count > u->cursor) {
        u->count = u->cursor;
        if (u->saved_cursor > u->cursor) u->saved_cursor = IDX_NONE;
        undo_reclaim_blob_tail(u);
    }
    if (undo_try_coalesce(u, kind, offset, del_bytes, del_len, ins_bytes, ins_len,
                          cur_after, anc_after, has_sel_after, now_sec, coalesce_window_sec)) {
        if (u->blob_len > (i64)UNDO_MAX_BLOB_BYTES) undo_compact(u);
        undo_mark_dirty(d, now_sec);
        return;
    }
    if (!undo_prepare_slot(u, del_len + ins_len)) {
        note_undo_clear(u);
        u->saved_cursor = IDX_NONE;
        undo_mark_dirty(d, now_sec);
        return;
    }
    i64 del_off = undo_append_span(u, del_bytes, del_len);
    i64 ins_off = undo_append_span(u, ins_bytes, ins_len);
    undo_push_entry(d, u, kind, offset, del_off, del_len, ins_off, ins_len,
                    cur_before, anc_before, has_sel_before, cur_after, anc_after, has_sel_after, now_sec);
}

b32 note_undo_stage_del_from_doc(NoteDoc *d, i64 offset, i64 del_len, i64 ins_len, i64 *out_del_off) {
    if (out_del_off) *out_del_off = 0;
    if (!d || !d->undo || del_len <= 0 || ins_len < 0) return 0;
    if (del_len > (i64)UNDO_MAX_BLOB_BYTES || ins_len > (i64)UNDO_MAX_BLOB_BYTES ||
        del_len + ins_len > (i64)UNDO_MAX_BLOB_BYTES) return 0;
    NoteUndoLog *u = d->undo;
    if (!undo_prepare_slot(u, del_len + ins_len)) return 0;
    i64 stage_off = u->blob_len;
    if (doc_read_bytes(d, offset, u->blob + stage_off, del_len) != del_len) return 0;
    if (out_del_off) *out_del_off = stage_off;
    return 1;
}

void note_undo_commit_staged(NoteDoc *d, NoteUndoKind kind, i64 offset,
                             i64 staged_del_off, i64 del_len, const u8 *ins_bytes, i64 ins_len,
                             i64 cur_before, i64 anc_before, b32 has_sel_before,
                             i64 cur_after,  i64 anc_after,  b32 has_sel_after, f64 now_sec) {
    if (!d || !d->undo || del_len <= 0 || ins_len < 0 || (ins_len > 0 && !ins_bytes)) return;
    NoteUndoLog *u = d->undo;
    if (staged_del_off != u->blob_len ||
        staged_del_off > u->blob_cap - (del_len + ins_len) || u->count >= u->cap) {
        note_undo_clear(u);
        u->saved_cursor = IDX_NONE;
        undo_mark_dirty(d, now_sec);
        return;
    }
    u->blob_len += del_len;
    i64 ins_off = undo_append_span(u, ins_bytes, ins_len);
    undo_push_entry(d, u, kind, offset, staged_del_off, del_len, ins_off, ins_len,
                    cur_before, anc_before, has_sel_before, cur_after, anc_after, has_sel_after, now_sec);
}

/* ---- Undo / Redo Replay API ---- */

b32 note_doc_can_undo(const NoteDoc *d) { return d && d->undo && d->undo->cursor > 0; }
b32 note_doc_can_redo(const NoteDoc *d) { return d && d->undo && d->undo->cursor < d->undo->count; }
i32 note_doc_undo_depth(const NoteDoc *d) { return note_doc_can_undo(d) ? undo_count_groups(d->undo, 0, d->undo->cursor) : 0; }
i32 note_doc_redo_depth(const NoteDoc *d) { return note_doc_can_redo(d) ? undo_count_groups(d->undo, d->undo->cursor, d->undo->count) : 0; }

static b32 undo_apply_group(NoteDoc *d, b32 is_redo) {
    if (!d || !d->undo) return 0;
    NoteUndoLog *u = d->undo;
    if (is_redo ? (u->cursor >= u->count) : (u->cursor <= 0)) return 0;

    u32 gid = u->entries[is_redo ? u->cursor : (u->cursor - 1)].group_id;
    i64 sim_bytes = d->total_bytes;
    i32 chk = u->cursor;
    while (is_redo ? (chk < u->count && u->entries[chk].group_id == gid)
                   : (chk > 0 && u->entries[chk - 1].group_id == gid)) {
        const NoteUndoEntry *e = &u->entries[is_redo ? chk : (chk - 1)];
        i64 rm_len  = is_redo ? e->del_len : e->ins_len;
        i64 add_len = is_redo ? e->ins_len : e->del_len;
        i64 add_off = is_redo ? e->ins_off : e->del_off;
        if (e->offset < 0 || e->offset > sim_bytes || rm_len < 0 || rm_len > sim_bytes - e->offset) return 0;
        if (add_len < 0 || add_off < 0 || add_len > u->blob_len || add_off > u->blob_len - add_len) return 0;
        sim_bytes = sim_bytes - rm_len + add_len;
        chk += is_redo ? 1 : -1;
    }

    i32 applied = 0;
    while (is_redo ? (u->cursor < u->count && u->entries[u->cursor].group_id == gid)
                   : (u->cursor > 0 && u->entries[u->cursor - 1].group_id == gid)) {
        const NoteUndoEntry *e = &u->entries[is_redo ? u->cursor : (u->cursor - 1)];
        i64 rm_len  = is_redo ? e->del_len : e->ins_len;
        i64 rm_off  = is_redo ? e->del_off : e->ins_off;
        i64 add_len = is_redo ? e->ins_len : e->del_len;
        i64 add_off = is_redo ? e->ins_off : e->del_off;
        b32 ok = 1;
        if (rm_len > 0) ok = doc_raw_delete(d, e->offset, rm_len);
        if (ok && add_len > 0) {
            ok = doc_raw_insert(d, e->offset, u->blob + add_off, add_len);
            if (!ok && rm_len > 0 && rm_off >= 0 && rm_off <= u->blob_len - rm_len) {
                (void)doc_raw_insert(d, e->offset, u->blob + rm_off, rm_len);
            }
        }
        if (!ok) {
            u->break_coalesce = 1;
            if (applied > 0) {
                doc_mark_edited(d);
                undo_mark_dirty(d, os_now_sec());
            }
            return 0;
        }
        d->cursor     = i64_clamp(0, is_redo ? e->cur_after : e->cur_before, d->total_bytes);
        d->sel_anchor = i64_clamp(0, is_redo ? e->anc_after : e->anc_before, d->total_bytes);
        d->has_sel    = is_redo ? e->has_sel_after : e->has_sel_before;
        u->cursor    += is_redo ? 1 : -1;
        applied++;
    }
    u->break_coalesce = 1;
    doc_mark_edited(d);
    undo_mark_dirty(d, os_now_sec());
    return 1;
}

b32 note_doc_undo(NoteDoc *d) { return undo_apply_group(d, 0); }
b32 note_doc_redo(NoteDoc *d) { return undo_apply_group(d, 1); }

/* ---- Disk Persistence & Cache Pruning ---- */

static isize undo_trim_dir_len(const char *dir) {
    isize len = cstr_len(dir);
    while (len > 1 && (dir[len - 1] == '/' || dir[len - 1] == '\\')) len--;
    return len;
}

static void undo_ensure_parent_dir(const char *path) {
    const char *sl1 = cstr_find_last_char(path, '/');
    const char *sl2 = cstr_find_last_char(path, '\\');
    const char *sep = (sl2 && (!sl1 || sl2 > sl1)) ? sl2 : sl1;
    if (!sep || sep <= path) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    isize dlen = (isize)(sep - path);
    char *dir = arena_push_raw(scratch.arena, char, dlen + 1);
    mem_copy(dir, path, (usize)dlen);
    dir[dlen] = 0;
    os_fs_mkdir_p(dir);
    scratch_end(scratch);
}

static b32 undo_span_valid(i64 off, i64 len, i64 blob_len) { return len >= 0 && off >= 0 && len <= blob_len && off <= blob_len - len; }
static b32 undo_unpack_entry_v1(const u8 *buf, i64 *pos, i64 blob_len, NoteUndoEntry *out) {
    NoteUndoEntry e = {0};
    e.group_id       = (u32)undo_rd_le(buf, pos, UNDO_U32_BYTES);
    e.kind           = (NoteUndoKind)buf[(*pos)++];
    e.has_sel_before = buf[(*pos)++] ? 1 : 0;
    e.has_sel_after  = buf[(*pos)++] ? 1 : 0;
    (*pos)++;
    i64 *dsts[] = {
        &e.offset, &e.del_off, &e.del_len, &e.ins_off, &e.ins_len,
        &e.cur_before, &e.anc_before, &e.cur_after, &e.anc_after,
    };
    for (isize i = 0; i < countof(dsts); ++i) *dsts[i] = (i64)undo_rd_le(buf, pos, UNDO_U64_BYTES);
    u64 tbits = undo_rd_le(buf, pos, UNDO_U64_BYTES);
    mem_copy(&e.time_sec, &tbits, sizeof(e.time_sec));

    if (e.group_id == 0u || e.kind > UNDO_OP_DELETE || e.offset < 0) return 0;
    if (!undo_span_valid(e.del_off, e.del_len, blob_len) ||
        !undo_span_valid(e.ins_off, e.ins_len, blob_len)) return 0;
    if (e.cur_before < 0 || e.anc_before < 0 || e.cur_after < 0 || e.anc_after < 0) return 0;
    if (!(e.time_sec == e.time_sec) || e.time_sec < 0.0 || e.time_sec > UNDO_MAX_TIME_SEC) return 0;
    *out = e;
    return 1;
}

static i64 undo_pack_v2_entries(const NoteUndoLog *u, u8 *dst) {
    i64 pos = 0;
    u32 prev_gid = 0u;
    i64 prev_off = 0;
    i64 prev_blob_end = 0;
    i64 prev_time_ms = 0;

    for (i32 i = 0; i < u->count; ++i) {
        const NoteUndoEntry *e = &u->entries[i];
        b32 same_gid = (i > 0 && e->group_id == prev_gid);
        u8 tag = (u8)((u32)e->kind & (u32)UNDO_TAG_KIND_MASK);
        if (e->has_sel_before) tag |= (u8)UNDO_TAG_SEL_BEFORE;
        if (e->has_sel_after)  tag |= (u8)UNDO_TAG_SEL_AFTER;
        if (same_gid)          tag |= (u8)UNDO_TAG_SAME_GROUP;
        if (e->del_len > 0)    tag |= (u8)UNDO_TAG_HAS_DEL;
        if (e->ins_len > 0)    tag |= (u8)UNDO_TAG_HAS_INS;
        if (dst) dst[pos] = tag;
        pos++;

        if (!same_gid) undo_wr_svarint(dst, &pos, (i64)e->group_id - (i64)prev_gid);
        undo_wr_svarint(dst, &pos, e->offset - prev_off);
        if (e->del_len > 0) {
            undo_wr_svarint(dst, &pos, e->del_off - prev_blob_end);
            undo_wr_uvarint(dst, &pos, (u64)e->del_len);
            prev_blob_end = e->del_off + e->del_len;
        }
        if (e->ins_len > 0) {
            undo_wr_svarint(dst, &pos, e->ins_off - prev_blob_end);
            undo_wr_uvarint(dst, &pos, (u64)e->ins_len);
            prev_blob_end = e->ins_off + e->ins_len;
        }
        undo_wr_svarint(dst, &pos, e->cur_before - e->offset);
        if (e->has_sel_before) undo_wr_svarint(dst, &pos, e->anc_before - e->cur_before);
        undo_wr_svarint(dst, &pos, e->cur_after - e->offset);
        if (e->has_sel_after) undo_wr_svarint(dst, &pos, e->anc_after - e->cur_after);

        f64 t = (e->time_sec == e->time_sec) ? f64_clamp(0.0, e->time_sec, UNDO_MAX_TIME_SEC) : 0.0;
        i64 time_ms = (i64)(t * UNDO_MS_PER_SEC + UNDO_ROUND_HALF);
        undo_wr_svarint(dst, &pos, time_ms - prev_time_ms);

        prev_gid = e->group_id;
        prev_off = e->offset;
        prev_time_ms = time_ms;
    }
    return pos;
}

static b32 undo_rd_v2_span(const u8 *src, i64 len, i64 *pos, i64 blob_len,
                           i64 *io_prev_end, i64 *out_off, i64 *out_len) {
    i64 d_off = 0;
    u64 ulen = 0u;
    if (!undo_rd_svarint(src, len, pos, &d_off) || !undo_rd_uvarint(src, len, pos, &ulen) ||
        ulen == 0u || ulen > (u64)blob_len || !undo_add_i64(*io_prev_end, d_off, out_off)) return 0;
    *out_len = (i64)ulen;
    if (!undo_span_valid(*out_off, *out_len, blob_len)) return 0;
    *io_prev_end = *out_off + *out_len;
    return 1;
}

static b32 undo_rd_v2_cursor(const u8 *src, i64 len, i64 *pos, i64 base_off,
                             b32 has_sel, i64 *out_cur, i64 *out_anc) {
    i64 d_cur = 0;
    if (!undo_rd_svarint(src, len, pos, &d_cur) ||
        !undo_add_i64(base_off, d_cur, out_cur) || *out_cur < 0) return 0;
    if (!has_sel) {
        *out_anc = *out_cur;
        return 1;
    }
    i64 d_anc = 0;
    return undo_rd_svarint(src, len, pos, &d_anc) &&
           undo_add_i64(*out_cur, d_anc, out_anc) && *out_anc >= 0;
}

static b32 undo_unpack_v2_entries(const u8 *src, i64 entries_len, i32 count, i64 blob_len,
                                  NoteUndoEntry *out, u32 *out_max_gid) {
    i64 pos = 0;
    u32 prev_gid = 0u;
    i64 prev_off = 0;
    i64 prev_blob_end = 0;
    i64 prev_time_ms = 0;
    u32 max_gid = 0u;
    i64 total_ref_bytes = 0;
    i64 max_ref_bytes = (i64)UNDO_MAX_BLOB_BYTES * (i64)UNDO_REF_MULT;

    for (i32 i = 0; i < count; ++i) {
        if (pos >= entries_len) return 0;
        u8 tag = src[pos++];
        if ((tag & (u8)~UNDO_TAG_VALID_MASK) != 0u) return 0;
        NoteUndoEntry e = {0};
        e.kind           = (NoteUndoKind)(tag & (u8)UNDO_TAG_KIND_MASK);
        e.has_sel_before = (tag & (u8)UNDO_TAG_SEL_BEFORE) ? 1 : 0;
        e.has_sel_after  = (tag & (u8)UNDO_TAG_SEL_AFTER)  ? 1 : 0;

        if (tag & (u8)UNDO_TAG_SAME_GROUP) {
            if (i == 0 || prev_gid == 0u) return 0;
            e.group_id = prev_gid;
        } else {
            i64 d_gid = 0;
            i64 gid64 = 0;
            if (!undo_rd_svarint(src, entries_len, &pos, &d_gid) ||
                !undo_add_i64((i64)prev_gid, d_gid, &gid64) ||
                gid64 <= 0 || (u64)gid64 > UNDO_U32_MAX_U64) return 0;
            e.group_id = (u32)gid64;
        }

        i64 d_off = 0;
        if (!undo_rd_svarint(src, entries_len, &pos, &d_off) ||
            !undo_add_i64(prev_off, d_off, &e.offset) || e.offset < 0) return 0;
        if ((tag & (u8)UNDO_TAG_HAS_DEL) &&
            !undo_rd_v2_span(src, entries_len, &pos, blob_len, &prev_blob_end, &e.del_off, &e.del_len)) return 0;
        if ((tag & (u8)UNDO_TAG_HAS_INS) &&
            !undo_rd_v2_span(src, entries_len, &pos, blob_len, &prev_blob_end, &e.ins_off, &e.ins_len)) return 0;
        if (!undo_rd_v2_cursor(src, entries_len, &pos, e.offset, e.has_sel_before, &e.cur_before, &e.anc_before) ||
            !undo_rd_v2_cursor(src, entries_len, &pos, e.offset, e.has_sel_after,  &e.cur_after,  &e.anc_after)) return 0;

        i64 d_tms = 0;
        i64 time_ms = 0;
        if (!undo_rd_svarint(src, entries_len, &pos, &d_tms) ||
            !undo_add_i64(prev_time_ms, d_tms, &time_ms) ||
            time_ms < 0 || time_ms > UNDO_MAX_TIME_MS) return 0;
        e.time_sec = (f64)time_ms / UNDO_MS_PER_SEC;

        i64 entry_ref = e.del_len + e.ins_len;
        if (entry_ref > max_ref_bytes - total_ref_bytes) return 0;
        total_ref_bytes += entry_ref;
        max_gid = u32_max(max_gid, e.group_id);
        out[i] = e;
        prev_gid = e.group_id;
        prev_off = e.offset;
        prev_time_ms = time_ms;
    }
    if (pos != entries_len) return 0;
    *out_max_gid = max_gid;
    return 1;
}

void note_undo_make_cache_path(const char *cache_dir, const char *file_path, u64 session_id, char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!cache_dir || !cache_dir[0]) return;
    isize dlen = undo_trim_dir_len(cache_dir);
    if (file_path && file_path[0]) {
        cstr_fmt(out, cap, "%.*s/undo/f_%016llx.ndundo", (i32)dlen, cache_dir, hash64_bytes(file_path, cstr_len(file_path)));
    } else {
        cstr_fmt(out, cap, "%.*s/undo/s_%016llx.ndundo", (i32)dlen, cache_dir, session_id);
    }
}

static b32 undo_meta_basic_valid(i32 count, i32 cursor, i64 blob_len) {
    return count >= 0 && count <= UNDO_MAX_ENTRIES && cursor >= 0 && cursor <= count && blob_len >= 0 && blob_len <= (i64)UNDO_MAX_BLOB_BYTES;
}
static b32 undo_alloc_loaded(i32 count, i64 blob_len, NoteUndoEntry **out_e, u8 **out_b) {
    if (count > 0 && !(*out_e = (NoteUndoEntry *)os_mem_alloc((usize)count * sizeof(NoteUndoEntry)))) return 0;
    if (blob_len > 0 && !(*out_b = (u8 *)os_mem_alloc((usize)blob_len))) return 0;
    return 1;
}
void note_undo_free_snapshot(NoteUndoSnapshot *snap) {
    if (!snap) return;
    os_mem_free(snap->raw_buf);
    mem_zero(snap, sizeof(*snap));
}
b32 note_undo_pack_snapshot(const NoteDoc *d, NoteUndoSnapshot *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!d || !d->undo) return 0;
    const NoteUndoLog *u = d->undo;
    if (!undo_meta_basic_valid(u->count, u->cursor, u->blob_len)) return 0;

    i64 entries_len = undo_pack_v2_entries(u, 0);
    if (entries_len < 0 || u->blob_len > (i64)UNDO_CACHE_MAX_BYTES - entries_len) return 0;
    i64 raw_len = entries_len + u->blob_len;
    if (raw_len > (i64)UNDO_CACHE_MAX_BYTES - (i64)UNDO_DISK_V2_HDR_SIZE) return 0;

    u8 *raw_buf = 0;
    if (raw_len > 0) {
        raw_buf = (u8 *)os_mem_alloc((usize)raw_len);
        if (!raw_buf) return 0;
        (void)undo_pack_v2_entries(u, raw_buf);
        if (u->blob_len > 0) mem_copy(raw_buf + entries_len, u->blob, (usize)u->blob_len);
    }
    out->raw_buf = raw_buf;
    out->raw_len = raw_len;
    out->doc_total_bytes = d->total_bytes;
    out->doc_sig = doc_content_signature(d);
    out->count = u->count;
    out->cursor = u->cursor;
    out->blob_len = u->blob_len;
    return 1;
}
b32 note_undo_write_snapshot(NoteUndoSnapshot *snap, const char *cache_path) {
    if (!snap || !cache_path || !cache_path[0]) {
        note_undo_free_snapshot(snap);
        return 0;
    }
    i64 raw_len = snap->raw_len;
    undo_ensure_parent_dir(cache_path);
    u64 payload_hash = hash64_bytes(snap->raw_buf, (isize)raw_len);
    u8 *out_buf = (u8 *)os_mem_alloc((usize)((i64)UNDO_DISK_V2_HDR_SIZE + raw_len));
    if (!out_buf) {
        note_undo_free_snapshot(snap);
        return 0;
    }
    u32 flags = 0u;
    i64 disk_payload_len = raw_len;
    if (raw_len > 1 && snap->raw_buf) {
        ArenaTemp scratch = scratch_begin(0, 0);
        isize comp_len = lz_compress(snap->raw_buf, (isize)raw_len,
                                     out_buf + UNDO_DISK_V2_HDR_SIZE, (isize)(raw_len - 1), scratch.arena);
        scratch_end(scratch);
        if (comp_len > 0 && (i64)comp_len < raw_len) {
            flags |= (u32)UNDO_FLAG_LZ_COMPRESSED;
            disk_payload_len = (i64)comp_len;
        }
    }
    if ((flags & (u32)UNDO_FLAG_LZ_COMPRESSED) == 0u && raw_len > 0 && snap->raw_buf) {
        mem_copy(out_buf + UNDO_DISK_V2_HDR_SIZE, snap->raw_buf, (usize)raw_len);
    }
    struct { u64 v; i32 n; } hdr[] = {
        { (u64)UNDO_DISK_MAGIC, UNDO_U32_BYTES }, { (u64)UNDO_DISK_VERSION_V2, UNDO_U32_BYTES },
        { (u64)flags, UNDO_U32_BYTES }, { 0u, UNDO_U32_BYTES },
        { (u64)snap->doc_total_bytes, UNDO_U64_BYTES }, { snap->doc_sig, UNDO_U64_BYTES },
        { (u64)snap->count, UNDO_U32_BYTES }, { (u64)snap->cursor, UNDO_U32_BYTES },
        { (u64)snap->blob_len, UNDO_U64_BYTES }, { (u64)raw_len, UNDO_U64_BYTES }, { payload_hash, UNDO_U64_BYTES },
    };
    note_undo_free_snapshot(snap);
    i64 pos = 0;
    for (isize i = 0; i < countof(hdr); ++i) undo_wr_le(out_buf, &pos, hdr[i].v, hdr[i].n);
    b32 ok = os_fs_write_file_atomic(cache_path, out_buf, (isize)((i64)UNDO_DISK_V2_HDR_SIZE + disk_payload_len));
    os_mem_free(out_buf);
    return ok;
}
b32 note_undo_save_disk(const NoteDoc *d, const char *cache_path) {
    if (!cache_path || !cache_path[0]) return 0;
    NoteUndoSnapshot snap = {0};
    return note_undo_pack_snapshot(d, &snap) && note_undo_write_snapshot(&snap, cache_path);
}

b32 note_undo_load_disk(NoteDoc *d, const char *cache_path) {
    if (!d || !cache_path || !cache_path[0]) return 0;
    if (!d->undo) {
        d->undo = note_undo_create();
        if (!d->undo) return 0;
    }

    u8 *buf = 0;
    u8 *decomp_buf = 0;
    isize len = 0;
    NoteUndoEntry *new_entries = 0;
    u8 *new_blob = 0;
    if (!os_fs_read_file(cache_path, UNDO_CACHE_MAX_BYTES, &buf, &len) || !buf ||
        len < (isize)UNDO_DISK_HDR_SIZE) goto fail;

    i64 pos = 0;
    u32 magic   = (u32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    u32 version = (u32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    if (magic != (u32)UNDO_DISK_MAGIC ||
        (version != (u32)UNDO_DISK_VERSION_V2 && version != (u32)UNDO_DISK_VERSION)) goto fail;

    u32 flags = 0u;
    u32 reserved = 0u;
    if (version == (u32)UNDO_DISK_VERSION_V2) {
        if (len < (isize)UNDO_DISK_V2_HDR_SIZE) goto fail;
        flags    = (u32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
        reserved = (u32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
        if ((flags & ~(u32)UNDO_FLAG_LZ_COMPRESSED) != 0u || reserved != 0u) goto fail;
    }

    i64 doc_bytes = (i64)undo_rd_le(buf, &pos, UNDO_U64_BYTES);
    u64 doc_sig   = undo_rd_le(buf, &pos, UNDO_U64_BYTES);
    i32 count     = (i32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    i32 cursor    = (i32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    i64 blob_len  = (i64)undo_rd_le(buf, &pos, UNDO_U64_BYTES);
    if (doc_bytes != d->total_bytes || doc_sig != doc_content_signature(d) ||
        !undo_meta_basic_valid(count, cursor, blob_len)) goto fail;

    u32 max_gid = 0u;
    if (version == (u32)UNDO_DISK_VERSION_V2) {
        i64 raw_len      = (i64)undo_rd_le(buf, &pos, UNDO_U64_BYTES);
        u64 payload_hash = undo_rd_le(buf, &pos, UNDO_U64_BYTES);
        if (raw_len < blob_len || raw_len > (i64)UNDO_CACHE_MAX_BYTES) goto fail;

        const u8 *disk_payload = buf + UNDO_DISK_V2_HDR_SIZE;
        i64 disk_payload_len = (i64)len - (i64)UNDO_DISK_V2_HDR_SIZE;
        const u8 *raw_ptr = disk_payload;
        if (flags & (u32)UNDO_FLAG_LZ_COMPRESSED) {
            if (raw_len <= 0 || disk_payload_len <= 0) goto fail;
            decomp_buf = (u8 *)os_mem_alloc((usize)raw_len);
            if (!decomp_buf) goto fail;
            if ((i64)lz_decompress(disk_payload, (isize)disk_payload_len,
                                   decomp_buf, (isize)raw_len) != raw_len) goto fail;
            raw_ptr = decomp_buf;
        } else if (disk_payload_len != raw_len) {
            goto fail;
        }
        if (hash64_bytes(raw_ptr, (isize)raw_len) != payload_hash) goto fail;
        if (!undo_alloc_loaded(count, blob_len, &new_entries, &new_blob)) goto fail;
        i64 entries_len = raw_len - blob_len;
        if (!undo_unpack_v2_entries(raw_ptr, entries_len, count, blob_len, new_entries, &max_gid)) goto fail;
        if (blob_len > 0) mem_copy(new_blob, raw_ptr + entries_len, (usize)blob_len);
    } else {
        i64 expected = (i64)UNDO_DISK_HDR_SIZE + (i64)count * (i64)UNDO_DISK_ENTRY_SIZE + blob_len;
        if (expected > (i64)UNDO_CACHE_MAX_BYTES || (i64)len != expected) goto fail;
        if (!undo_alloc_loaded(count, blob_len, &new_entries, &new_blob)) goto fail;
        i64 total_ref_bytes = 0;
        i64 max_ref_bytes = (i64)UNDO_MAX_BLOB_BYTES * (i64)UNDO_REF_MULT;
        for (i32 i = 0; i < count; ++i) {
            if (!undo_unpack_entry_v1(buf, &pos, blob_len, &new_entries[i])) goto fail;
            i64 entry_ref = new_entries[i].del_len + new_entries[i].ins_len;
            if (entry_ref > max_ref_bytes - total_ref_bytes) goto fail;
            total_ref_bytes += entry_ref;
            max_gid = u32_max(max_gid, new_entries[i].group_id);
        }
        if (blob_len > 0) mem_copy(new_blob, buf + pos, (usize)blob_len);
    }

    os_mem_free(decomp_buf);
    os_mem_free(buf);
    NoteUndoLog *u = d->undo;
    os_mem_free(u->entries);
    os_mem_free(u->blob);
    note_undo_clear(u);
    u->entries = new_entries;
    u->count = count;
    u->cap = count;
    u->cursor = cursor;
    u->saved_cursor = d->dirty ? IDX_NONE : cursor;
    u->blob = new_blob;
    u->blob_len = blob_len;
    u->blob_cap = blob_len;
    u->next_group_id = (max_gid + 1u == 0u) ? 1u : (max_gid + 1u);
    d->undo_dirty = 0;
    d->undo_dirty_since = 0.0;
    return 1;

fail:
    os_mem_free(new_entries);
    os_mem_free(new_blob);
    os_mem_free(decomp_buf);
    os_mem_free(buf);
    return 0;
}

void note_undo_prune_cache(const char *cache_dir) {
    if (!cache_dir || !cache_dir[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    isize dlen = undo_trim_dir_len(cache_dir);
    char *undo_dir = arena_push(scratch.arena, char, PATH_CAP);
    isize ulen = cstr_fmt(undo_dir, PATH_CAP, "%.*s/undo", (i32)dlen, cache_dir);
    OS_DirEntry *entries = arena_push(scratch.arena, OS_DirEntry, UNDO_PRUNE_MAX_ENTRIES);
    isize n = (ulen > 0 && ulen < PATH_CAP) ? os_fs_list_dir(undo_dir, entries, UNDO_PRUNE_MAX_ENTRIES) : 0;
    if (n <= 0) {
        scratch_end(scratch);
        return;
    }

    char *full_path = arena_push(scratch.arena, char, PATH_CAP);
    i32 *keep_idx = arena_push(scratch.arena, i32, n);
    isize keep_count = 0;
    i64 total_bytes = 0;
    i64 now_unix = os_unix_time_sec();
    for (isize i = 0; i < n; ++i) {
        if (entries[i].is_dir || !str_ends_with(str_from_cstr(entries[i].name), STR(".ndundo"))) continue;
        if (now_unix > 0 && entries[i].mtime_sec > 0 &&
            (now_unix - entries[i].mtime_sec) > (i64)UNDO_CACHE_MAX_AGE_S) {
            isize plen = cstr_fmt(full_path, PATH_CAP, "%s/%s", undo_dir, entries[i].name);
            if (plen > 0 && plen < PATH_CAP) os_fs_remove(full_path);
            continue;
        }
        keep_idx[keep_count++] = (i32)i;
        if (entries[i].size > 0) {
            total_bytes = (entries[i].size > I64_MAX - total_bytes) ? I64_MAX : (total_bytes + entries[i].size);
        }
    }
    if (total_bytes > (i64)UNDO_CACHE_MAX_BYTES) {
        for (isize i = 1; i < keep_count; ++i) {
            i32 cur = keep_idx[i];
            i64 cur_mtime = entries[cur].mtime_sec;
            isize j = i - 1;
            while (j >= 0 && entries[keep_idx[j]].mtime_sec > cur_mtime) {
                keep_idx[j + 1] = keep_idx[j];
                j--;
            }
            keep_idx[j + 1] = cur;
        }
        for (isize i = 0; i < keep_count && total_bytes > (i64)UNDO_CACHE_MAX_BYTES; ++i) {
            const OS_DirEntry *e = &entries[keep_idx[i]];
            isize plen = cstr_fmt(full_path, PATH_CAP, "%s/%s", undo_dir, e->name);
            if (plen > 0 && plen < PATH_CAP) os_fs_remove(full_path);
            if (e->size > 0) total_bytes -= e->size;
        }
    }
    scratch_end(scratch);
}
