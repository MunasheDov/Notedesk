#pragma once

/*
 * app/note_sheet_undo.h — Spreadsheet Cell Style & Conditional Rule Undo/Redo Stack (Pure C11).
 *
 * Interleaves cell formatting (Bold/Italic/Underline/Align/Fill/Text Color) and conditional
 * rule mutations cleanly with NoteDoc text undo/redo via note_doc_undo_depth(&tab->doc).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_sheet_style.h"
#include "app/note_undo.h"

enum {
    NSH_UNDO_MAX_ENTRIES = 128,
    NSH_UNDO_KIND_NONE   = 0,
    NSH_UNDO_KIND_CELLS  = 1,
    NSH_UNDO_KIND_CONDS  = 2,
    NSH_UNDO_KIND_SHIFT  = 3,
    NSH_UNDO_KIND_SORT   = 4,
    NSH_UNDO_PAD_BYTES   = 3,
};

typedef struct {
    NoteCellStyleSlot *cells;
    i32                cell_count;
    NoteRowStyleSlot  *rows;
    i32                row_count;
    NoteSheetCondRule *conds;
    i32                cond_count;
    b32                has_cols;
    SheetStyleH       *col_default;
    u16               *col_width_px;
} NoteSheetStyleSnap;

typedef struct {
    u32         row;
    SheetStyleH before_h;
    SheetStyleH after_h;
    u8          col;
    u8          pad[NSH_UNDO_PAD_BYTES];
} NoteSheetUndoCell;
BASE_STATIC_ASSERT(sizeof(NoteSheetUndoCell) <= 12, "NoteSheetUndoCell compact");

typedef struct {
    i32                doc_undo_pos;
    u64                doc_edit_gen;
    u8                 kind;
    u8                 pad[NSH_UNDO_PAD_BYTES];
    NoteSheetUndoCell *cells;
    i32                cell_count;
    NoteSheetCondRule *before_conds;
    i32                before_cond_count;
    NoteSheetCondRule *after_conds;
    i32                after_cond_count;
    NoteSheetStyleSnap before_snap;
    NoteSheetStyleSnap after_snap;
} NoteSheetUndoEntry;

typedef struct {
    NoteSheetUndoEntry entries[NSH_UNDO_MAX_ENTRIES];
    i32                count;
    i32                cur;
} NoteSheetUndoStack;

static inline void nsh_undo_snap_free(NoteSheetStyleSnap *s) {
    if (!s) return;
    os_mem_free(s->cells);
    os_mem_free(s->rows);
    os_mem_free(s->conds);
    os_mem_free(s->col_default);
    os_mem_free(s->col_width_px);
    mem_zero(s, sizeof(*s));
}

static inline void nsh_undo_entry_free(NoteSheetUndoEntry *e) {
    if (!e) return;
    os_mem_free(e->cells);
    os_mem_free(e->before_conds);
    os_mem_free(e->after_conds);
    nsh_undo_snap_free(&e->before_snap);
    nsh_undo_snap_free(&e->after_snap);
    mem_zero(e, sizeof(*e));
}

static inline void nsh_undo_stack_free_void(void *p) {
    NoteSheetUndoStack *u = (NoteSheetUndoStack *)p;
    if (!u) return;
    for (i32 i = 0; i < u->count; ++i) nsh_undo_entry_free(&u->entries[i]);
    os_mem_free(u);
}

static inline NoteSheetUndoStack *nsh_undo_ensure(NoteSheetStyles *st) {
    if (!st) return 0;
    if (!st->undo_stack) {
        NoteSheetUndoStack *u = (NoteSheetUndoStack *)os_mem_calloc(1, sizeof(NoteSheetUndoStack));
        if (!u) return 0;
        st->undo_stack = u;
        st->free_undo_stack = nsh_undo_stack_free_void;
    }
    return (NoteSheetUndoStack *)st->undo_stack;
}

static inline void nsh_undo_prepare_push(NoteSheetUndoStack *u, i32 dpos) {
    if (!u) return;
    for (i32 i = u->cur; i < u->count; ++i) nsh_undo_entry_free(&u->entries[i]);
    u->count = u->cur;
    while (u->count > 0 && u->entries[u->count - 1].doc_undo_pos > dpos) {
        nsh_undo_entry_free(&u->entries[u->count - 1]);
        u->count--;
    }
    u->cur = u->count;
    if (u->count >= NSH_UNDO_MAX_ENTRIES) {
        nsh_undo_entry_free(&u->entries[0]);
        mem_move(&u->entries[0], &u->entries[1],
                 (usize)(NSH_UNDO_MAX_ENTRIES - 1) * sizeof(NoteSheetUndoEntry));
        mem_zero(&u->entries[NSH_UNDO_MAX_ENTRIES - 1], sizeof(NoteSheetUndoEntry));
        u->count = NSH_UNDO_MAX_ENTRIES - 1;
        u->cur = u->count;
    }
}

static inline void note_sheet_undo_push_cells(const NoteTab *tab, NoteSheetStyles *st,
                                              const NoteSheetUndoCell *cells, i32 count) {
    if (!tab || !st || !cells || count <= 0) return;
    NoteSheetUndoStack *u = nsh_undo_ensure(st);
    if (!u) return;
    i32 dpos = note_doc_undo_depth(&tab->doc);
    nsh_undo_prepare_push(u, dpos);
    NoteSheetUndoCell *copy = (NoteSheetUndoCell *)os_mem_alloc((usize)count * sizeof(NoteSheetUndoCell));
    if (!copy) return;
    mem_copy(copy, cells, (usize)count * sizeof(NoteSheetUndoCell));
    NoteSheetUndoEntry *e = &u->entries[u->count++];
    mem_zero(e, sizeof(*e));
    e->doc_undo_pos = dpos;
    e->doc_edit_gen = tab->doc.edit_gen;
    e->kind = NSH_UNDO_KIND_CELLS;
    e->cells = copy;
    e->cell_count = count;
    u->cur = u->count;
}

static inline void note_sheet_undo_push_conds(const NoteTab *tab, NoteSheetStyles *st,
                                              const NoteSheetCondRule *before, i32 before_cnt) {
    if (!tab || !st) return;
    NoteSheetUndoStack *u = nsh_undo_ensure(st);
    if (!u) return;
    i32 dpos = note_doc_undo_depth(&tab->doc);
    nsh_undo_prepare_push(u, dpos);
    NoteSheetCondRule *bc = 0;
    NoteSheetCondRule *ac = 0;
    if (before && before_cnt > 0) {
        bc = (NoteSheetCondRule *)os_mem_alloc((usize)before_cnt * sizeof(NoteSheetCondRule));
        if (!bc) return;
        mem_copy(bc, before, (usize)before_cnt * sizeof(NoteSheetCondRule));
    }
    if (st->cond_rules && st->cond_count > 0) {
        ac = (NoteSheetCondRule *)os_mem_alloc((usize)st->cond_count * sizeof(NoteSheetCondRule));
        if (!ac) {
            os_mem_free(bc);
            return;
        }
        mem_copy(ac, st->cond_rules, (usize)st->cond_count * sizeof(NoteSheetCondRule));
    }
    NoteSheetUndoEntry *e = &u->entries[u->count++];
    mem_zero(e, sizeof(*e));
    e->doc_undo_pos = dpos;
    e->doc_edit_gen = tab->doc.edit_gen;
    e->kind = NSH_UNDO_KIND_CONDS;
    e->before_conds = bc;
    e->before_cond_count = before_cnt;
    e->after_conds = ac;
    e->after_cond_count = st->cond_count;
    u->cur = u->count;
}

static inline void nsh_undo_apply_conds(NoteSheetStyles *st, const NoteSheetCondRule *rules, i32 cnt) {
    if (!st) return;
    if (cnt <= 0 || !rules) {
        st->cond_count = 0;
        return;
    }
    if (cnt > st->cond_cap) {
        i32 ncap = i32_min(NCOND_MAX_RULES, i32_max(cnt, NCOND_INIT_CAP));
        NoteSheetCondRule *nr = (NoteSheetCondRule *)os_mem_realloc(st->cond_rules,
                                                                    (usize)ncap * sizeof(NoteSheetCondRule));
        if (!nr) return;
        st->cond_rules = nr;
        st->cond_cap = ncap;
    }
    i32 n = i32_min(cnt, st->cond_cap);
    mem_copy(st->cond_rules, rules, (usize)n * sizeof(NoteSheetCondRule));
    st->cond_count = n;
}

static inline b32 nsh_undo_kind_is_coupled(u8 kind) {
    return (kind == NSH_UNDO_KIND_SHIFT || kind == NSH_UNDO_KIND_SORT) ? 1 : 0;
}

static inline b32 nsh_undo_styles_has_cols(const NoteSheetStyles *st) {
    if (!st) return 0;
    for (i32 c = 0; c < NOTE_TBL_MAX_COLS; ++c) {
        if (!sheet_style_h_is_nil(st->col_default[c]) || st->col_width_px[c] != 0u) return 1;
    }
    return 0;
}

static inline b32 nsh_undo_snap_capture(const NoteSheetStyles *st, b32 include_cols, NoteSheetStyleSnap *out) {
    mem_zero(out, sizeof(*out));
    if (!st) return 1;
    if (st->cell_cap > 0 && st->cells && st->cell_count > 0) {
        out->cells = (NoteCellStyleSlot *)os_mem_alloc((usize)st->cell_count * sizeof(NoteCellStyleSlot));
        if (!out->cells) return 0;
        i32 n = 0;
        for (i32 i = 0; i < st->cell_cap && n < st->cell_count; ++i) {
            if (st->cells[i].state == NSH_SLOT_USED && !sheet_style_h_is_nil(st->cells[i].style_h)) {
                out->cells[n++] = st->cells[i];
            }
        }
        out->cell_count = n;
    }
    if (st->row_cap > 0 && st->rows && st->row_count > 0) {
        out->rows = (NoteRowStyleSlot *)os_mem_alloc((usize)st->row_count * sizeof(NoteRowStyleSlot));
        if (!out->rows) {
            nsh_undo_snap_free(out);
            return 0;
        }
        i32 n = 0;
        for (i32 i = 0; i < st->row_cap && n < st->row_count; ++i) {
            if (st->rows[i].used && !sheet_style_h_is_nil(st->rows[i].style_h)) {
                out->rows[n++] = st->rows[i];
            }
        }
        out->row_count = n;
    }
    if (st->cond_rules && st->cond_count > 0) {
        out->conds = (NoteSheetCondRule *)os_mem_alloc((usize)st->cond_count * sizeof(NoteSheetCondRule));
        if (!out->conds) {
            nsh_undo_snap_free(out);
            return 0;
        }
        mem_copy(out->conds, st->cond_rules, (usize)st->cond_count * sizeof(NoteSheetCondRule));
        out->cond_count = st->cond_count;
    }
    if (include_cols) {
        out->col_default = (SheetStyleH *)os_mem_alloc((usize)NOTE_TBL_MAX_COLS * sizeof(SheetStyleH));
        out->col_width_px = (u16 *)os_mem_alloc((usize)NOTE_TBL_MAX_COLS * sizeof(u16));
        if (!out->col_default || !out->col_width_px) {
            nsh_undo_snap_free(out);
            return 0;
        }
        mem_copy(out->col_default, st->col_default, (usize)NOTE_TBL_MAX_COLS * sizeof(SheetStyleH));
        mem_copy(out->col_width_px, st->col_width_px, (usize)NOTE_TBL_MAX_COLS * sizeof(u16));
        out->has_cols = 1;
    }
    return 1;
}

static inline void nsh_undo_snap_restore(NoteSheetStyles *st, const NoteSheetStyleSnap *snap) {
    if (!st || !snap) return;
    if (st->cells && st->cell_cap > 0) {
        mem_zero(st->cells, (usize)st->cell_cap * sizeof(NoteCellStyleSlot));
        st->cell_count = 0;
    }
    for (i32 i = 0; i < snap->cell_count; ++i) {
        note_sheet_styles_set_cell_id(st, (i64)snap->cells[i].row, (i32)snap->cells[i].col,
                                      sheet_style_h_raw(snap->cells[i].style_h));
    }
    if (st->rows && st->row_cap > 0) {
        mem_zero(st->rows, (usize)st->row_cap * sizeof(NoteRowStyleSlot));
        st->row_count = 0;
    }
    for (i32 i = 0; i < snap->row_count; ++i) {
        note_sheet_styles_set_row_id(st, (i64)snap->rows[i].row, sheet_style_h_raw(snap->rows[i].style_h));
    }
    nsh_undo_apply_conds(st, snap->conds, snap->cond_count);
    if (snap->has_cols && snap->col_default && snap->col_width_px) {
        mem_copy(st->col_default, snap->col_default, (usize)NOTE_TBL_MAX_COLS * sizeof(SheetStyleH));
        mem_copy(st->col_width_px, snap->col_width_px, (usize)NOTE_TBL_MAX_COLS * sizeof(u16));
    }
}

static inline void note_sheet_styles_permute_rows(NoteSheetStyles *st, isize start_row,
                                                  const isize *old_to_new, isize sort_count) {
    if (!st || !old_to_new || sort_count <= 0 || (st->cell_count == 0 && st->row_count == 0)) return;
    i64 sr = (i64)start_row;
    i64 er = sr + (i64)sort_count;
    if (st->cell_cap > 0 && st->cells) {
        NoteCellStyleSlot *old = st->cells;
        i32 ocap = st->cell_cap;
        st->cells = (NoteCellStyleSlot *)os_mem_calloc((usize)ocap, sizeof(NoteCellStyleSlot));
        if (!st->cells) {
            st->cells = old;
            return;
        }
        st->cell_count = 0;
        u32 mask = (u32)(ocap - 1);
        for (i32 i = 0; i < ocap; ++i) {
            if (old[i].state != NSH_SLOT_USED || sheet_style_h_is_nil(old[i].style_h)) continue;
            i64 nr = (i64)old[i].row;
            if (nr >= sr && nr < er) nr = sr + (i64)old_to_new[nr - sr];
            u32 idx = (u32)nsh_hash_rc((i32)nr, (i32)old[i].col) & mask;
            while (st->cells[idx].state == NSH_SLOT_USED) idx = (idx + 1u) & mask;
            st->cells[idx] = (NoteCellStyleSlot){ (u32)nr, old[i].style_h, old[i].col, NSH_SLOT_USED };
            st->cell_count++;
        }
        os_mem_free(old);
    }
    if (st->row_cap > 0 && st->rows) {
        NoteRowStyleSlot *old = st->rows;
        i32 ocap = st->row_cap;
        st->rows = (NoteRowStyleSlot *)os_mem_calloc((usize)ocap, sizeof(NoteRowStyleSlot));
        if (!st->rows) {
            st->rows = old;
            return;
        }
        st->row_count = 0;
        u32 mask = (u32)(ocap - 1);
        for (i32 i = 0; i < ocap; ++i) {
            if (!old[i].used || sheet_style_h_is_nil(old[i].style_h)) continue;
            i64 nr = (i64)old[i].row;
            if (nr >= sr && nr < er) nr = sr + (i64)old_to_new[nr - sr];
            u32 idx = (u32)nsh_hash_rc((i32)nr, 0) & mask;
            while (st->rows[idx].used) idx = (idx + 1u) & mask;
            st->rows[idx] = (NoteRowStyleSlot){ (i32)nr, old[i].style_h, 1u, 0u };
            st->row_count++;
        }
        os_mem_free(old);
    }
}

static inline void nsh_undo_push_coupled(const NoteTab *tab, NoteSheetStyles *st, u8 kind,
                                         NoteSheetStyleSnap *before, NoteSheetStyleSnap *after) {
    if (!tab || !st || !before || !after) {
        nsh_undo_snap_free(before);
        nsh_undo_snap_free(after);
        return;
    }
    NoteSheetUndoStack *u = nsh_undo_ensure(st);
    if (!u) {
        nsh_undo_snap_free(before);
        nsh_undo_snap_free(after);
        return;
    }
    i32 dpos = note_doc_undo_depth(&tab->doc);
    nsh_undo_prepare_push(u, dpos);
    NoteSheetUndoEntry *e = &u->entries[u->count++];
    mem_zero(e, sizeof(*e));
    e->doc_undo_pos = dpos;
    e->doc_edit_gen = tab->doc.edit_gen;
    e->kind = kind;
    e->before_snap = *before;
    e->after_snap = *after;
    mem_zero(before, sizeof(*before));
    mem_zero(after, sizeof(*after));
    u->cur = u->count;
}

static inline void note_sheet_undo_exec_sort_perm(NoteTab *tab, isize start_row,
                                                  const isize *old_to_new, isize sort_count) {
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || !old_to_new || sort_count <= 0 || (st->cell_count == 0 && st->row_count == 0)) return;
    NoteSheetStyleSnap bef = {0}, aft = {0};
    b32 ok_b = nsh_undo_snap_capture(st, 0, &bef);
    note_sheet_styles_permute_rows(st, start_row, old_to_new, sort_count);
    if (ok_b && nsh_undo_snap_capture(st, 0, &aft)) {
        nsh_undo_push_coupled(tab, st, NSH_UNDO_KIND_SORT, &bef, &aft);
    } else {
        nsh_undo_snap_free(&bef);
        nsh_undo_snap_free(&aft);
    }
}

static inline void note_sheet_undo_exec_shift_rows(NoteTab *tab, i64 at_row, i64 delta) {
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || delta == 0 || (st->cell_count == 0 && st->row_count == 0 && st->cond_count == 0)) return;
    NoteSheetStyleSnap bef = {0}, aft = {0};
    b32 ok_b = nsh_undo_snap_capture(st, 0, &bef);
    note_sheet_styles_shift_rows(st, at_row, delta);
    if (ok_b && nsh_undo_snap_capture(st, 0, &aft)) {
        nsh_undo_push_coupled(tab, st, NSH_UNDO_KIND_SHIFT, &bef, &aft);
    } else {
        nsh_undo_snap_free(&bef);
        nsh_undo_snap_free(&aft);
    }
}

static inline void note_sheet_undo_exec_shift_cols(NoteTab *tab, i32 at_col, i32 delta) {
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || delta == 0) return;
    b32 has_cols = nsh_undo_styles_has_cols(st);
    if (st->cell_count == 0 && st->cond_count == 0 && !has_cols) return;
    NoteSheetStyleSnap bef = {0}, aft = {0};
    b32 ok_b = nsh_undo_snap_capture(st, has_cols, &bef);
    note_sheet_styles_shift_cols(st, at_col, delta);
    if (ok_b && nsh_undo_snap_capture(st, has_cols, &aft)) {
        nsh_undo_push_coupled(tab, st, NSH_UNDO_KIND_SHIFT, &bef, &aft);
    } else {
        nsh_undo_snap_free(&bef);
        nsh_undo_snap_free(&aft);
    }
}

static inline void note_sheet_undo_exec_move_rows(NoteTab *tab, i64 r0, i64 r1, i64 dir) {
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || dir == 0 || (st->cell_count == 0 && st->row_count == 0)) return;
    NoteSheetStyleSnap bef = {0}, aft = {0};
    b32 ok_b = nsh_undo_snap_capture(st, 0, &bef);
    note_sheet_styles_move_rows(st, r0, r1, dir);
    if (ok_b && nsh_undo_snap_capture(st, 0, &aft)) {
        nsh_undo_push_coupled(tab, st, NSH_UNDO_KIND_SHIFT, &bef, &aft);
    } else {
        nsh_undo_snap_free(&bef);
        nsh_undo_snap_free(&aft);
    }
}

static inline void note_sheet_undo_exec_dup_rows(NoteTab *tab, i64 r0, i64 r1) {
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || r1 < r0 || (st->cell_count == 0 && st->row_count == 0)) return;
    NoteSheetStyleSnap bef = {0}, aft = {0};
    b32 ok_b = nsh_undo_snap_capture(st, 0, &bef);
    note_sheet_styles_dup_rows(st, r0, r1);
    if (ok_b && nsh_undo_snap_capture(st, 0, &aft)) {
        nsh_undo_push_coupled(tab, st, NSH_UNDO_KIND_SHIFT, &bef, &aft);
    } else {
        nsh_undo_snap_free(&bef);
        nsh_undo_snap_free(&aft);
    }
}

static inline void nsh_undo_prune_stale_redo(NoteTab *tab) {
    NoteSheetStyles *st = note_sheet_styles_active(tab);
    if (!st || !st->undo_stack || note_doc_redo_depth(&tab->doc) > 0) return;
    NoteSheetUndoStack *u = (NoteSheetUndoStack *)st->undo_stack;
    if (u->cur < u->count) {
        for (i32 i = u->cur; i < u->count; ++i) nsh_undo_entry_free(&u->entries[i]);
        u->count = u->cur;
    }
}

static inline void nsh_undo_apply_entry(NoteSheetStyles *st, const NoteSheetUndoEntry *e, b32 is_redo) {
    if (!st || !e) return;
    if (e->kind == NSH_UNDO_KIND_CELLS) {
        for (i32 i = 0; i < e->cell_count; ++i) {
            SheetStyleH sh = is_redo ? e->cells[i].after_h : e->cells[i].before_h;
            note_sheet_styles_set_cell_id(st, (i64)e->cells[i].row, (i32)e->cells[i].col, sheet_style_h_raw(sh));
        }
    } else if (e->kind == NSH_UNDO_KIND_CONDS) {
        nsh_undo_apply_conds(st, is_redo ? e->after_conds : e->before_conds,
                             is_redo ? e->after_cond_count : e->before_cond_count);
    } else if (nsh_undo_kind_is_coupled(e->kind)) {
        nsh_undo_snap_restore(st, is_redo ? &e->after_snap : &e->before_snap);
    }
}

static inline b32 nsh_undo_has_style_undo(const NoteTab *tab) {
    if (!tab) return 0;
    const NoteSheetStyles *st = note_sheet_styles_active((NoteTab *)tab);
    if (!st || !st->undo_stack) return 0;
    const NoteSheetUndoStack *u = (const NoteSheetUndoStack *)st->undo_stack;
    if (u->cur <= 0) return 0;
    i32 dpos = note_doc_undo_depth(&tab->doc);
    const NoteSheetUndoEntry *e = &u->entries[u->cur - 1];
    if (e->doc_undo_pos != dpos) return 0;
    if (nsh_undo_kind_is_coupled(e->kind) && !note_doc_can_undo(&tab->doc)) return 0;
    return 1;
}

static inline b32 nsh_undo_has_style_redo(const NoteTab *tab) {
    if (!tab) return 0;
    const NoteSheetStyles *st = note_sheet_styles_active((NoteTab *)tab);
    if (!st || !st->undo_stack) return 0;
    const NoteSheetUndoStack *u = (const NoteSheetUndoStack *)st->undo_stack;
    if (u->cur >= u->count) return 0;
    i32 dpos = note_doc_undo_depth(&tab->doc);
    const NoteSheetUndoEntry *e = &u->entries[u->cur];
    if (nsh_undo_kind_is_coupled(e->kind)) {
        return (e->doc_undo_pos == dpos + 1 && note_doc_can_redo(&tab->doc)) ? 1 : 0;
    }
    if (e->doc_undo_pos != dpos) return 0;
    if (note_doc_redo_depth(&tab->doc) == 0 && e->doc_edit_gen != tab->doc.edit_gen) return 0;
    return 1;
}

b32 note_tab_can_undo(const NoteTab *tab) {
    if (!tab) return 0;
    if (nsh_undo_has_style_undo(tab)) return 1;
    return note_doc_can_undo(&tab->doc);
}

b32 note_tab_can_redo(const NoteTab *tab) {
    if (!tab) return 0;
    if (nsh_undo_has_style_redo(tab)) return 1;
    return note_doc_can_redo(&tab->doc);
}

b32 note_tab_undo(NoteTab *tab) {
    if (!tab) return 0;
    if (nsh_undo_has_style_undo(tab)) {
        NoteSheetStyles *st = note_sheet_styles_active(tab);
        NoteSheetUndoStack *u = st ? (NoteSheetUndoStack *)st->undo_stack : 0;
        if (st && u && u->cur > 0) {
            const NoteSheetUndoEntry *e = &u->entries[u->cur - 1];
            if (nsh_undo_kind_is_coupled(e->kind)) {
                if (!note_doc_undo(&tab->doc)) return 0;
                if (tab->table) {
                    tab->table->layout_gen = 0;
                    tab->table->sort_col = table_col_h_nil();
                }
            }
            u->cur--;
            nsh_undo_apply_entry(st, e, 0);
            tab->doc.dirty = 1;
            return 1;
        }
    }
    b32 ok = note_doc_undo(&tab->doc);
    if (ok && tab->table) tab->table->layout_gen = 0;
    return ok;
}

b32 note_tab_redo(NoteTab *tab) {
    if (!tab) return 0;
    if (nsh_undo_has_style_redo(tab)) {
        NoteSheetStyles *st = note_sheet_styles_active(tab);
        NoteSheetUndoStack *u = st ? (NoteSheetUndoStack *)st->undo_stack : 0;
        if (st && u && u->cur < u->count) {
            const NoteSheetUndoEntry *e = &u->entries[u->cur];
            if (nsh_undo_kind_is_coupled(e->kind)) {
                if (!note_doc_redo(&tab->doc)) return 0;
                if (tab->table) {
                    tab->table->layout_gen = 0;
                    tab->table->sort_col = table_col_h_nil();
                }
            }
            nsh_undo_apply_entry(st, e, 1);
            u->cur++;
            tab->doc.dirty = 1;
            return 1;
        }
    }
    b32 ok = note_doc_redo(&tab->doc);
    if (ok && tab->table) tab->table->layout_gen = 0;
    return ok;
}
