#pragma once

/*
 * app/note_v3_ext.h — Compact Heap-Allocated v0.3 Extension State for NoteTab & NoteApp (Pure C11).
 * Keeps app/note_types.h compact and zero-overhead until features are used.
 */

#include "app/note_types.h"

enum {
    NOTE_MC_MAX_CURSORS    = 64,
    NOTE_FOLD_MAX_REGIONS  = 4096,
    NOTE_SPELL_MAX_SUGS    = 5,
    NOTE_SPELL_WORD_CAP    = 64,
};

typedef struct {
    i64 cur;
    i64 anc;
    b32 has_sel;
} NoteSubCursor;

typedef struct {
    NoteSubCursor curs[NOTE_MC_MAX_CURSORS];
    i32           count; /* Number of secondary cursors (0 = normal single-cursor mode) */
    u64           mc_edit_gen;
    b32           box_dragging;
    i64           box_start_line;
    i32           box_start_col;
} NoteMultiCursor;

typedef struct {
    i64 start_line;
    i64 end_line;
    u8  depth;
    b32 collapsed;
} NoteFoldRegion;

typedef struct {
    NoteFoldRegion *regions;
    i32             count;
    i32             cap;
    u64             edit_gen;
    SynLang         lang;
    b32             any_collapsed;
} NoteFoldState;

typedef struct {
    NoteMultiCursor mc;
    NoteFoldState   fold;
    b32             recovery_active;
    b32             disk_deleted;
    f64             last_rec_write_sec;
    u64             last_rec_gen;
    i64             recovery_base_mtime;
    char            recovery_path[PATH_CAP];
} NoteTabV3Ext;

typedef struct {
    void           *spell;
    void           *async_find;
    void           *proj_search;
    f64             next_ext_check_sec;
    b32             ctx_has_spell;
    i64             ctx_spell_lo;
    i64             ctx_spell_hi;
    char            ctx_spell_word[NOTE_SPELL_WORD_CAP];
    char            ctx_spell_sugs[NOTE_SPELL_MAX_SUGS][NOTE_SPELL_WORD_CAP];
    i32             ctx_spell_sug_count;
} NoteAppV3State;

static inline NoteTabV3Ext *note_tab_v3_ensure(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->v3_ext) tab->v3_ext = os_mem_calloc(1, sizeof(NoteTabV3Ext));
    return (NoteTabV3Ext *)tab->v3_ext;
}

static inline const NoteTabV3Ext *note_tab_v3_get(const NoteTab *tab) {
    return tab ? (const NoteTabV3Ext *)tab->v3_ext : 0;
}

static inline NoteAppV3State *note_app_v3_ensure(NoteApp *app) {
    if (!app) return 0;
    if (!app->v3_app) app->v3_app = os_mem_calloc(1, sizeof(NoteAppV3State));
    return (NoteAppV3State *)app->v3_app;
}

static inline const NoteAppV3State *note_app_v3_get(const NoteApp *app) {
    return app ? (const NoteAppV3State *)app->v3_app : 0;
}
