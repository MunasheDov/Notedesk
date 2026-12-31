/*
 * app/note_undo.c — Persistent Cache-Backed Delta Undo/Redo Log (Pure C11).
 *
 * Stores compact delta entries + append-only byte blob, supports timed coalescing
 * for typing/backspace/delete, grouped atomic multi-edit undo/redo, bounded memory
 * compaction, atomic disk persistence with content-signature verification, and
 * age/size-bounded cache pruning.
 */

#include "app/note_undo.h"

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
    UNDO_DISK_HDR_SIZE      = 40,
    UNDO_DISK_ENTRY_SIZE    = 88,
};

static const f64 UNDO_MAX_TIME_SEC = 1e15;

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

static void undo_wr_f64(u8 *dst, i64 *pos, f64 v) {
    u64 bits = 0u;
    mem_copy(&bits, &v, sizeof(bits));
    undo_wr_le(dst, pos, bits, UNDO_U64_BYTES);
}

static f64 undo_rd_f64(const u8 *src, i64 *pos) {
    u64 bits = undo_rd_le(src, pos, UNDO_U64_BYTES);
    f64 v = 0.0;
    mem_copy(&v, &bits, sizeof(v));
    return v;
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
    while (ncap < need) ncap = (ncap > UNDO_MAX_ENTRIES) ? need : (ncap * UNDO_GROW_FACTOR);
    NoteUndoEntry *ne = (NoteUndoEntry *)os_mem_realloc(u->entries, (usize)ncap * sizeof(NoteUndoEntry));
    if (!ne) return 0;
    u->entries = ne;
    u->cap = ncap;
    return 1;
}

static b32 undo_ensure_blob(NoteUndoLog *u, i64 need) {
    if (need <= u->blob_cap) return 1;
    i64 ncap = u->blob_cap > 0 ? u->blob_cap : (i64)UNDO_INIT_BLOB_CAP;
    while (ncap < need) ncap = (ncap > (i64)UNDO_MAX_BLOB_BYTES) ? need : (ncap * (i64)UNDO_GROW_FACTOR);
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
    i32 drop = (u->count >= UNDO_MAX_ENTRIES) ? (u->count / UNDO_COMPACT_DIV) : 0;
    if (u->blob_len > (i64)UNDO_MAX_BLOB_BYTES &&
        undo_live_bytes(u, 0) > (i64)(UNDO_MAX_BLOB_BYTES / UNDO_COMPACT_DIV)) {
        drop = i32_max(drop, u->count / UNDO_COMPACT_DIV);
    }

    if (drop > 0 && drop < u->count && u->entries[drop - 1].group_id == u->entries[drop].group_id) {
        u32 split_gid = u->entries[drop].group_id;
        i32 aligned = drop;
        while (aligned < u->count && u->entries[aligned].group_id == split_gid) aligned++;
        if (aligned < u->count) {
            drop = aligned;
        } else {
            i32 back = drop;
            while (back > 0 && u->entries[back - 1].group_id == split_gid) back--;
            if (back > 0) {
                drop = back;
            } else if (u->count >= UNDO_MAX_ENTRIES ||
                       undo_live_bytes(u, 0) > (i64)UNDO_MAX_BLOB_BYTES) {
                drop = u->count;
            } else {
                drop = 0;
            }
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
        u->blob_len = 0;
        return;
    }

    i64 new_cap = i64_max(live, (i64)UNDO_INIT_BLOB_CAP);
    u8 *new_blob = (u8 *)os_mem_alloc((usize)new_cap);
    if (!new_blob) {
        note_undo_clear(u);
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
    }
}

static b32 undo_has_type_break_byte(const u8 *bytes, i64 len) {
    for (i64 i = 0; i < len; ++i) {
        u8 c = bytes[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') return 1;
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
    if (u->group_depth != 0 || u->break_coalesce || u->cursor <= 0 || kind == UNDO_OP_OTHER) return 0;
    if (coalesce_window_sec <= 0.0) return 0;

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
    u->blob_len = 0;
    u->group_depth = 0;
    u->active_group_id = 0u;
    u->break_coalesce = 1;
    u->next_group_id = 1u;
}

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
    if (!d || !d->undo) return;
    NoteUndoLog *u = d->undo;
    if (u->group_depth > 0) {
        u->group_depth--;
        if (u->group_depth == 0) {
            u->active_group_id = 0u;
            u->break_coalesce = 1;
        }
    }
}

void note_undo_break_coalesce(NoteDoc *d) { if (d && d->undo) d->undo->break_coalesce = 1; }

void note_undo_record(NoteDoc *d, NoteUndoKind kind, i64 offset,
                      const u8 *del_bytes, i64 del_len,
                      const u8 *ins_bytes, i64 ins_len,
                      i64 cur_before, i64 anc_before, b32 has_sel_before,
                      i64 cur_after,  i64 anc_after,  b32 has_sel_after,
                      f64 now_sec, f64 coalesce_window_sec) {
    if (!d || !d->undo) return;
    if (del_len < 0 || ins_len < 0 || (del_len == 0 && ins_len == 0)) return;
    if ((del_len > 0 && !del_bytes) || (ins_len > 0 && !ins_bytes)) return;

    NoteUndoLog *u = d->undo;
    if (del_len > (i64)UNDO_MAX_BLOB_BYTES || ins_len > (i64)UNDO_MAX_BLOB_BYTES ||
        del_len + ins_len > (i64)UNDO_MAX_BLOB_BYTES) {
        note_undo_clear(u);
        undo_mark_dirty(d, now_sec);
        return;
    }

    if (u->count > u->cursor) {
        u->count = u->cursor;
        undo_reclaim_blob_tail(u);
    }

    if (undo_try_coalesce(u, kind, offset, del_bytes, del_len, ins_bytes, ins_len,
                          cur_after, anc_after, has_sel_after, now_sec, coalesce_window_sec)) {
        if (u->blob_len > (i64)UNDO_MAX_BLOB_BYTES) undo_compact(u);
        undo_mark_dirty(d, now_sec);
        return;
    }

    if (u->count >= UNDO_MAX_ENTRIES || u->blob_len > (i64)UNDO_MAX_BLOB_BYTES) undo_compact(u);
    if (!undo_ensure_entries(u, u->count + 1) ||
        !undo_ensure_blob(u, u->blob_len + del_len + ins_len)) {
        note_undo_clear(u);
        undo_mark_dirty(d, now_sec);
        return;
    }

    NoteUndoEntry e = {
        .group_id       = (u->group_depth > 0 && u->active_group_id != 0u)
                          ? u->active_group_id : undo_alloc_group_id(u),
        .kind           = kind,
        .offset         = offset,
        .del_off        = undo_append_span(u, del_bytes, del_len),
        .del_len        = del_len,
        .ins_off        = undo_append_span(u, ins_bytes, ins_len),
        .ins_len        = ins_len,
        .cur_before     = cur_before,
        .anc_before     = anc_before,
        .has_sel_before = has_sel_before ? 1 : 0,
        .cur_after      = cur_after,
        .anc_after      = anc_after,
        .has_sel_after  = has_sel_after ? 1 : 0,
        .time_sec       = now_sec,
    };

    u->entries[u->count++] = e;
    u->cursor = u->count;
    if (u->group_depth == 0) u->break_coalesce = 0;

    if (u->count >= UNDO_MAX_ENTRIES || u->blob_len > (i64)UNDO_MAX_BLOB_BYTES) undo_compact(u);
    undo_mark_dirty(d, now_sec);
}

/* ---- Undo / Redo Replay API ---- */

b32 note_doc_can_undo(const NoteDoc *d) { return d && d->undo && d->undo->cursor > 0; }
b32 note_doc_can_redo(const NoteDoc *d) { return d && d->undo && d->undo->cursor < d->undo->count; }

i32 note_doc_undo_depth(const NoteDoc *d) {
    return (d && d->undo && d->undo->cursor > 0) ? undo_count_groups(d->undo, 0, d->undo->cursor) : 0;
}

i32 note_doc_redo_depth(const NoteDoc *d) {
    return (d && d->undo && d->undo->cursor < d->undo->count)
        ? undo_count_groups(d->undo, d->undo->cursor, d->undo->count) : 0;
}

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
        if (e->offset < 0 || e->offset > sim_bytes || rm_len < 0 || rm_len > sim_bytes - e->offset) {
            return 0;
        }
        if (add_len < 0 || add_off < 0 || add_len > u->blob_len || add_off > u->blob_len - add_len) {
            return 0;
        }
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

static b32 undo_span_valid(i64 off, i64 len, i64 blob_len) {
    return len >= 0 && off >= 0 && len <= blob_len && off <= blob_len - len;
}

static void undo_pack_entry(u8 *buf, i64 *pos, const NoteUndoEntry *e) {
    undo_wr_le(buf, pos, (u64)e->group_id, UNDO_U32_BYTES);
    buf[(*pos)++] = (u8)e->kind;
    buf[(*pos)++] = e->has_sel_before ? 1u : 0u;
    buf[(*pos)++] = e->has_sel_after ? 1u : 0u;
    buf[(*pos)++] = 0u;
    i64 f[] = {
        e->offset, e->del_off, e->del_len, e->ins_off, e->ins_len,
        e->cur_before, e->anc_before, e->cur_after, e->anc_after,
    };
    for (isize i = 0; i < countof(f); ++i) undo_wr_le(buf, pos, (u64)f[i], UNDO_U64_BYTES);
    undo_wr_f64(buf, pos, e->time_sec);
}

static b32 undo_unpack_entry(const u8 *buf, i64 *pos, i64 blob_len, NoteUndoEntry *out) {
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
    e.time_sec = undo_rd_f64(buf, pos);

    if (e.group_id == 0u || e.kind > UNDO_OP_DELETE || e.offset < 0) return 0;
    if (!undo_span_valid(e.del_off, e.del_len, blob_len) ||
        !undo_span_valid(e.ins_off, e.ins_len, blob_len)) return 0;
    if (e.cur_before < 0 || e.anc_before < 0 || e.cur_after < 0 || e.anc_after < 0) return 0;
    if (!(e.time_sec == e.time_sec) || e.time_sec < 0.0 || e.time_sec > UNDO_MAX_TIME_SEC) return 0;
    *out = e;
    return 1;
}

void note_undo_make_cache_path(const char *cache_dir, const char *file_path,
                               u64 session_id, char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!cache_dir || !cache_dir[0]) return;
    isize dlen = undo_trim_dir_len(cache_dir);
    if (file_path && file_path[0]) {
        u64 h = hash64_bytes(file_path, cstr_len(file_path));
        cstr_fmt(out, cap, "%.*s/undo/f_%016llx.ndundo", (i32)dlen, cache_dir, h);
    } else {
        cstr_fmt(out, cap, "%.*s/undo/s_%016llx.ndundo", (i32)dlen, cache_dir, session_id);
    }
}

static b32 undo_meta_valid(i32 count, i32 cursor, i64 blob_len, i64 *out_total) {
    if (count < 0 || count > UNDO_MAX_ENTRIES || cursor < 0 || cursor > count ||
        blob_len < 0 || blob_len > (i64)UNDO_MAX_BLOB_BYTES) {
        return 0;
    }
    i64 total = (i64)UNDO_DISK_HDR_SIZE + (i64)count * (i64)UNDO_DISK_ENTRY_SIZE + blob_len;
    if (total > (i64)UNDO_CACHE_MAX_BYTES) return 0;
    if (out_total) *out_total = total;
    return 1;
}

b32 note_undo_save_disk(const NoteDoc *d, const char *cache_path) {
    if (!d || !d->undo || !cache_path || !cache_path[0]) return 0;
    const NoteUndoLog *u = d->undo;
    i64 total_len = 0;
    if (!undo_meta_valid(u->count, u->cursor, u->blob_len, &total_len)) return 0;

    undo_ensure_parent_dir(cache_path);
    u8 *buf = (u8 *)os_mem_alloc((usize)total_len);
    if (!buf) return 0;

    i64 pos = 0;
    undo_wr_le(buf, &pos, (u64)UNDO_DISK_MAGIC,     UNDO_U32_BYTES);
    undo_wr_le(buf, &pos, (u64)UNDO_DISK_VERSION,   UNDO_U32_BYTES);
    undo_wr_le(buf, &pos, (u64)d->total_bytes,      UNDO_U64_BYTES);
    undo_wr_le(buf, &pos, doc_content_signature(d), UNDO_U64_BYTES);
    undo_wr_le(buf, &pos, (u64)u->count,            UNDO_U32_BYTES);
    undo_wr_le(buf, &pos, (u64)u->cursor,           UNDO_U32_BYTES);
    undo_wr_le(buf, &pos, (u64)u->blob_len,         UNDO_U64_BYTES);

    for (i32 i = 0; i < u->count; ++i) undo_pack_entry(buf, &pos, &u->entries[i]);
    if (u->blob_len > 0) mem_copy(buf + pos, u->blob, (usize)u->blob_len);

    b32 ok = os_fs_write_file_atomic(cache_path, buf, (isize)total_len);
    os_mem_free(buf);
    return ok;
}

b32 note_undo_load_disk(NoteDoc *d, const char *cache_path) {
    if (!d || !cache_path || !cache_path[0]) return 0;
    if (!d->undo) {
        d->undo = note_undo_create();
        if (!d->undo) return 0;
    }

    u8 *buf = 0;
    isize len = 0;
    NoteUndoEntry *new_entries = 0;
    u8 *new_blob = 0;
    if (!os_fs_read_file(cache_path, UNDO_CACHE_MAX_BYTES, &buf, &len) || !buf ||
        len < (isize)UNDO_DISK_HDR_SIZE) {
        goto fail;
    }

    i64 pos = 0;
    u32 magic     = (u32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    u32 version   = (u32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    i64 doc_bytes = (i64)undo_rd_le(buf, &pos, UNDO_U64_BYTES);
    u64 doc_sig   = undo_rd_le(buf, &pos, UNDO_U64_BYTES);
    i32 count     = (i32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    i32 cursor    = (i32)undo_rd_le(buf, &pos, UNDO_U32_BYTES);
    i64 blob_len  = (i64)undo_rd_le(buf, &pos, UNDO_U64_BYTES);
    i64 expected  = 0;

    if (magic != (u32)UNDO_DISK_MAGIC || version != (u32)UNDO_DISK_VERSION ||
        doc_bytes != d->total_bytes || doc_sig != doc_content_signature(d) ||
        !undo_meta_valid(count, cursor, blob_len, &expected) || (i64)len != expected) {
        goto fail;
    }

    if (count > 0) {
        new_entries = (NoteUndoEntry *)os_mem_alloc((usize)count * sizeof(NoteUndoEntry));
        if (!new_entries) goto fail;
    }
    if (blob_len > 0) {
        new_blob = (u8 *)os_mem_alloc((usize)blob_len);
        if (!new_blob) goto fail;
    }

    u32 max_gid = 0u;
    i64 total_ref_bytes = 0;
    i64 max_ref_bytes = (i64)UNDO_MAX_BLOB_BYTES * (i64)UNDO_REF_MULT;
    for (i32 i = 0; i < count; ++i) {
        if (!undo_unpack_entry(buf, &pos, blob_len, &new_entries[i])) goto fail;
        i64 entry_ref = new_entries[i].del_len + new_entries[i].ins_len;
        if (entry_ref > max_ref_bytes - total_ref_bytes) goto fail;
        total_ref_bytes += entry_ref;
        max_gid = u32_max(max_gid, new_entries[i].group_id);
    }
    if (blob_len > 0) mem_copy(new_blob, buf + pos, (usize)blob_len);
    os_mem_free(buf);

    NoteUndoLog *u = d->undo;
    os_mem_free(u->entries);
    os_mem_free(u->blob);
    u->entries         = new_entries;
    u->count           = count;
    u->cap             = count;
    u->cursor          = cursor;
    u->blob            = new_blob;
    u->blob_len        = blob_len;
    u->blob_cap        = blob_len;
    u->next_group_id   = (max_gid + 1u == 0u) ? 1u : (max_gid + 1u);
    u->group_depth     = 0;
    u->active_group_id = 0u;
    u->break_coalesce  = 1;
    d->undo_dirty       = 0;
    d->undo_dirty_since = 0.0;
    return 1;

fail:
    os_mem_free(new_entries);
    os_mem_free(new_blob);
    os_mem_free(buf);
    return 0;
}

void note_undo_prune_cache(const char *cache_dir) {
    if (!cache_dir || !cache_dir[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    isize dlen = undo_trim_dir_len(cache_dir);
    char *undo_dir = arena_push(scratch.arena, char, PATH_CAP);
    isize ulen = cstr_fmt(undo_dir, PATH_CAP, "%.*s/undo", (i32)dlen, cache_dir);
    if (ulen <= 0 || ulen >= PATH_CAP) {
        scratch_end(scratch);
        return;
    }

    OS_DirEntry *entries = arena_push(scratch.arena, OS_DirEntry, UNDO_PRUNE_MAX_ENTRIES);
    isize n = os_fs_list_dir(undo_dir, entries, UNDO_PRUNE_MAX_ENTRIES);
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
        if (entries[i].is_dir || !str_ends_with(str_from_cstr(entries[i].name), STR(".ndundo"))) {
            continue;
        }
        if (now_unix > 0 && entries[i].mtime_sec > 0 &&
            (now_unix - entries[i].mtime_sec) > (i64)UNDO_CACHE_MAX_AGE_S) {
            isize plen = cstr_fmt(full_path, PATH_CAP, "%s/%s", undo_dir, entries[i].name);
            if (plen > 0 && plen < PATH_CAP) os_fs_remove(full_path);
            continue;
        }
        keep_idx[keep_count++] = (i32)i;
        if (entries[i].size > 0) {
            total_bytes = (entries[i].size > I64_MAX - total_bytes)
                ? I64_MAX : (total_bytes + entries[i].size);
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
