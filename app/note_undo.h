#pragma once

/*
 * app/note_undo.h — Persistent Cache-Backed Delta Undo/Redo Log (Pure C11).
 *
 * Stores compact edit deltas (only deleted/inserted bytes + cursor/selection state)
 * so undo/redo works seamlessly even on multi-hundred-MB mmap'd files, and persists
 * across restarts in `<cache_dir>/undo/<hash>.ndundo` with signature validation and LRU cleanup.
 */

#include "app/note_doc.h"

typedef u8 NoteUndoKind;
enum {
    UNDO_OP_OTHER     = 0,
    UNDO_OP_TYPE      = 1,
    UNDO_OP_BACKSPACE = 2,
    UNDO_OP_DELETE    = 3,
};

enum {
    UNDO_CACHE_MAX_BYTES   = 512 * 1024 * 1024,
    UNDO_CACHE_MAX_AGE_S   = 30 * 24 * 3600,
    UNDO_MAX_ENTRIES       = 1000000,
    UNDO_MAX_BLOB_BYTES    = 256 * 1024 * 1024,
    UNDO_VARINT_MASK       = 0x7Fu,
    UNDO_VARINT_CONT       = 0x80u,
    UNDO_VARINT_SHIFT      = 7,
    UNDO_VARINT_LAST_SHIFT = 63,
    UNDO_TAG_KIND_MASK     = 0x03u,
    UNDO_TAG_SEL_BEFORE    = 1u << 2,
    UNDO_TAG_SEL_AFTER     = 1u << 3,
    UNDO_TAG_SAME_GROUP    = 1u << 4,
    UNDO_TAG_HAS_DEL       = 1u << 5,
    UNDO_TAG_HAS_INS       = 1u << 6,
    UNDO_TAG_VALID_MASK    = 0x7Fu,
};

static inline b32 note_undo_rd_uvarint(const u8 *src, i64 len, i64 *pos, u64 *out) {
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

static inline b32 note_undo_rd_svarint(const u8 *src, i64 len, i64 *pos, i64 *out) {
    u64 z = 0u;
    if (!note_undo_rd_uvarint(src, len, pos, &z)) return 0;
    *out = (z & 1u) ? (-(i64)(z >> 1) - 1) : (i64)(z >> 1);
    return 1;
}

static inline void note_undo_ensure_parent_dir(const char *path) {
    if (!path || !path[0]) return;
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    const char *sep = (s2 && (!s1 || s2 > s1)) ? s2 : s1;
    if (!sep || sep <= path) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    isize dlen = (isize)(sep - path);
    char *dir = arena_push_raw(scratch.arena, char, dlen + 1);
    mem_copy(dir, path, (usize)dlen);
    dir[dlen] = 0;
    os_fs_mkdir_p(dir);
    scratch_end(scratch);
}

NoteUndoLog *note_undo_create(void);
void         note_undo_destroy(NoteUndoLog *u);
void         note_undo_clear(NoteUndoLog *u);
void         note_undo_mark_saved(NoteUndoLog *u);
b32          note_undo_is_at_saved(const NoteUndoLog *u);
u64          note_undo_ram_bytes(const NoteUndoLog *u);

void         note_undo_begin_group(NoteDoc *d);
void         note_undo_end_group(NoteDoc *d);
void         note_undo_break_coalesce(NoteDoc *d);

void         note_undo_record(NoteDoc *d, NoteUndoKind kind, i64 offset,
                              const u8 *del_bytes, i64 del_len,
                              const u8 *ins_bytes, i64 ins_len,
                              i64 cur_before, i64 anc_before, b32 has_sel_before,
                              i64 cur_after,  i64 anc_after,  b32 has_sel_after,
                              f64 now_sec, f64 coalesce_window_sec);
b32          note_undo_stage_del_from_doc(NoteDoc *d, i64 offset, i64 del_len, i64 ins_len,
                                          i64 *out_del_off);
void         note_undo_commit_staged(NoteDoc *d, NoteUndoKind kind, i64 offset,
                                     i64 staged_del_off, i64 del_len,
                                     const u8 *ins_bytes, i64 ins_len,
                                     i64 cur_before, i64 anc_before, b32 has_sel_before,
                                     i64 cur_after,  i64 anc_after,  b32 has_sel_after,
                                     f64 now_sec);

b32          note_doc_can_undo(const NoteDoc *d);
b32          note_doc_can_redo(const NoteDoc *d);
i32          note_doc_undo_depth(const NoteDoc *d);
i32          note_doc_redo_depth(const NoteDoc *d);
b32          note_doc_undo(NoteDoc *d);
b32          note_doc_redo(NoteDoc *d);

typedef struct {
    u8  *raw_buf;
    i64  raw_len;
    i64  doc_total_bytes;
    u64  doc_sig;
    i32  count;
    i32  cursor;
    i64  blob_len;
} NoteUndoSnapshot;

void         note_undo_make_cache_path(const char *cache_dir, const char *file_path,
                                       u64 session_id, char *out, isize cap);
b32          note_undo_pack_snapshot(const NoteDoc *d, NoteUndoSnapshot *out);
b32          note_undo_write_snapshot(NoteUndoSnapshot *snap, const char *cache_path);
void         note_undo_free_snapshot(NoteUndoSnapshot *snap);
b32          note_undo_save_disk(const NoteDoc *d, const char *cache_path);
b32          note_undo_load_disk(NoteDoc *d, const char *cache_path);
void         note_undo_prune_cache(const char *cache_dir);
