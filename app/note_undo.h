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
    UNDO_CACHE_MAX_BYTES = 512 * 1024 * 1024,
    UNDO_CACHE_MAX_AGE_S = 30 * 24 * 3600,
    UNDO_MAX_ENTRIES     = 1000000,
    UNDO_MAX_BLOB_BYTES  = 256 * 1024 * 1024,
};

NoteUndoLog *note_undo_create(void);
void         note_undo_destroy(NoteUndoLog *u);
void         note_undo_clear(NoteUndoLog *u);

void         note_undo_begin_group(NoteDoc *d);
void         note_undo_end_group(NoteDoc *d);
void         note_undo_break_coalesce(NoteDoc *d);

void         note_undo_record(NoteDoc *d, NoteUndoKind kind, i64 offset,
                              const u8 *del_bytes, i64 del_len,
                              const u8 *ins_bytes, i64 ins_len,
                              i64 cur_before, i64 anc_before, b32 has_sel_before,
                              i64 cur_after,  i64 anc_after,  b32 has_sel_after,
                              f64 now_sec, f64 coalesce_window_sec);

b32          note_doc_can_undo(const NoteDoc *d);
b32          note_doc_can_redo(const NoteDoc *d);
i32          note_doc_undo_depth(const NoteDoc *d);
i32          note_doc_redo_depth(const NoteDoc *d);
b32          note_doc_undo(NoteDoc *d);
b32          note_doc_redo(NoteDoc *d);

void         note_undo_make_cache_path(const char *cache_dir, const char *file_path,
                                       u64 session_id, char *out, isize cap);
b32          note_undo_save_disk(const NoteDoc *d, const char *cache_path);
b32          note_undo_load_disk(NoteDoc *d, const char *cache_path);
void         note_undo_prune_cache(const char *cache_dir);
