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
    NSH_UNDO_PAD_BYTES   = 3,
};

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
} NoteSheetUndoEntry;

typedef struct {
    NoteSheetUndoEntry entries[NSH_UNDO_MAX_ENTRIES];
    i32                count;
    i32                cur;
} NoteSheetUndoStack;

static inline void nsh_undo_entry_free(NoteSheetUndoEntry *e) {
    if (!e) return;
    os_mem_free(e->cells);
    os_mem_free(e->before_conds);
    os_mem_free(e->after_conds);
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
    }
}

static inline b32 nsh_undo_has_style_undo(const NoteTab *tab) {
    if (!tab) return 0;
    const NoteSheetStyles *st = note_sheet_styles_active((NoteTab *)tab);
    if (!st || !st->undo_stack) return 0;
    const NoteSheetUndoStack *u = (const NoteSheetUndoStack *)st->undo_stack;
    if (u->cur <= 0) return 0;
    i32 dpos = note_doc_undo_depth(&tab->doc);
    return (u->entries[u->cur - 1].doc_undo_pos == dpos) ? 1 : 0;
}

static inline b32 nsh_undo_has_style_redo(const NoteTab *tab) {
    if (!tab) return 0;
    const NoteSheetStyles *st = note_sheet_styles_active((NoteTab *)tab);
    if (!st || !st->undo_stack) return 0;
    const NoteSheetUndoStack *u = (const NoteSheetUndoStack *)st->undo_stack;
    if (u->cur >= u->count) return 0;
    i32 dpos = note_doc_undo_depth(&tab->doc);
    const NoteSheetUndoEntry *e = &u->entries[u->cur];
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
            u->cur--;
            nsh_undo_apply_entry(st, &u->entries[u->cur], 0);
            tab->doc.dirty = 1;
            return 1;
        }
    }
    return note_doc_undo(&tab->doc);
}

b32 note_tab_redo(NoteTab *tab) {
    if (!tab) return 0;
    if (nsh_undo_has_style_redo(tab)) {
        NoteSheetStyles *st = note_sheet_styles_active(tab);
        NoteSheetUndoStack *u = st ? (NoteSheetUndoStack *)st->undo_stack : 0;
        if (st && u && u->cur < u->count) {
            nsh_undo_apply_entry(st, &u->entries[u->cur], 1);
            u->cur++;
            tab->doc.dirty = 1;
            return 1;
        }
    }
    return note_doc_redo(&tab->doc);
}
