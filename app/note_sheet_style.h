#pragma once

/*
 * app/note_sheet_style.h — Sparse Spreadsheet Cell Styling & Formula Helpers (Pure C11).
 *
 * Stores deduplicated cell styles (background fill, text color, bold/italic/underline/strike,
 * alignment, borders), column defaults, sparse row defaults, and column widths per sheet.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_types.h"
#include "app/note_handles.h"

enum {
    NCELL_F_HAS_BG       = 1u << 0,
    NCELL_F_HAS_FG       = 1u << 1,
    NCELL_F_BOLD         = 1u << 2,
    NCELL_F_ITALIC       = 1u << 3,
    NCELL_F_UNDERLINE    = 1u << 4,
    NCELL_F_STRIKE       = 1u << 5,
    NCELL_F_BORDER_T     = 1u << 6,
    NCELL_F_BORDER_B     = 1u << 7,
    NCELL_F_BORDER_L     = 1u << 8,
    NCELL_F_BORDER_R     = 1u << 9,
    NCELL_F_BORDER_ALL   = NCELL_F_BORDER_T | NCELL_F_BORDER_B | NCELL_F_BORDER_L | NCELL_F_BORDER_R,

    NCELL_ALIGN_AUTO     = 0,
    NCELL_ALIGN_LEFT     = 1,
    NCELL_ALIGN_CENTER   = 2,
    NCELL_ALIGN_RIGHT    = 3,

    NSH_PAL_INIT_CAP     = 16,
    NSH_PAL_MAX_CAP      = 1024,
    NSH_CELL_INIT_CAP    = 64,
    NSH_CELL_MAX_CAP     = 131072,
    NSH_ROW_INIT_CAP     = 32,
    NSH_ROW_MAX_CAP      = 16384,
    NSH_LOAD_NUM         = 2,
    NSH_LOAD_DEN         = 3,
    NSH_HEX_SHORT_LEN    = 3,
    NSH_HEX_RGB_LEN      = 6,
    NSH_HEX_ARGB_LEN     = 8,
    NSH_LUMA_R           = 77,
    NSH_LUMA_G           = 150,
    NSH_LUMA_B           = 29,
    NSH_LUMA_SHIFT       = 8,
    NSH_LUMA_MID         = 136,
    NSH_LUMA_DIFF_MIN    = 58,
    NSH_INK_DARK_RGB     = 0x16181Du,
    NSH_INK_LIGHT_RGB    = 0xF5F7FAu,
    NSH_COL_MIN_PX       = 36,
    NSH_COL_MAX_PX       = 640,
    NSH_MENU_NONE        = 0,
    NSH_MENU_FILL        = 1,
    NSH_MENU_FG          = 2,
    NSH_MENU_COND        = 3,
    NSH_RANGE_MAX_CELLS  = 8192,
    NSH_RGB_MASK         = 0xFFFFFFu,
    NSH_HASH_SH1         = 30,
    NSH_HASH_SH2         = 27,
    NSH_HASH_SH3         = 31,
    NSH_HEX_EXPAND_MUL   = 17,
    NSH_SLOT_EMPTY       = 0,
    NSH_SLOT_USED        = 1,
    NSH_SLOT_TOMB        = 2,
    NSH_HEX_NIBBLE_SH    = 4,
};

static const u64 NSH_HASH_MUL1 = 0x9E3779B97F4A7C15ull;
static const u64 NSH_HASH_MUL2 = 0xBF58476D1CE4E5B9ull;
static const f32 NSH_DPI_CSS   = 96.0f;
static const f32 NSH_CM_PER_IN = 2.54f;
static const f32 NSH_MM_PER_IN = 25.4f;
static const f32 NSH_PT_PER_IN = 72.0f;

typedef struct {
    u32 bg_rgb;
    u32 fg_rgb;
    u16 flags;
    u8  align;
    u8  pad;
} NoteCellStyle;

typedef struct {
    u32         row;
    SheetStyleH style_h;
    u8          col;
    u8          state;
} NoteCellStyleSlot;
BASE_STATIC_ASSERT(sizeof(NoteCellStyleSlot) == 8, "NoteCellStyleSlot compact");

typedef struct {
    i32         row;
    SheetStyleH style_h;
    u8          used;
    u8          pad;
} NoteRowStyleSlot;

typedef u8 NoteCondOp;
enum {
    NCOND_GT        = 0,
    NCOND_GE        = 1,
    NCOND_LT        = 2,
    NCOND_LE        = 3,
    NCOND_EQ        = 4,
    NCOND_NE        = 5,
    NCOND_BETWEEN   = 6,
    NCOND_CONTAINS  = 7,
    NCOND_TEXT_EQ   = 8,
    NCOND_EMPTY         = 9,
    NCOND_NON_EMPTY     = 10,
    NCOND_HEATMAP_RYG   = 11,
    NCOND_HEATMAP_GREEN = 12,
    NCOND_HEATMAP_BLUE  = 13,
    NCOND_AUTO_COLOR    = 14,
    NCOND_ABOVE_AVG     = 15,
    NCOND_BELOW_AVG     = 16,
    NCOND_OP_COUNT      = 17,
    NCOND_VAL_CAP       = 64,
    NCOND_INIT_CAP  = 8,
    NCOND_MAX_RULES = 64,
};

typedef struct {
    i32        col_lo;
    i32        col_hi;
    i64        row_lo;
    i64        row_hi; /* < 0 means whole column down to EOF */
    u32        bg_rgb;
    u32        fg_rgb;
    u16        flags;
    NoteCondOp op;
    u8         pad;
    char       val_a[NCOND_VAL_CAP];
    char       val_b[NCOND_VAL_CAP];
} NoteSheetCondRule;

typedef struct {
    NoteCellStyle     *palette;
    i32                palette_count;
    i32                palette_cap;
    NoteCellStyleSlot *cells;
    i32                cell_cap;
    i32                cell_count;
    NoteRowStyleSlot  *rows;
    i32                row_cap;
    i32                row_count;
    SheetStyleH        col_default[NOTE_TBL_MAX_COLS];
    u16                col_width_px[NOTE_TBL_MAX_COLS];
    i32                max_styled_row;
    i32                max_styled_col;
    u8                 color_menu;
    Rect               fill_btn_r;
    Rect               fg_btn_r;
    Rect               cond_btn_r;
    i32                hover_swatch; /* 0 = none, 1..count */
    NoteSheetCondRule *cond_rules;
    i32                cond_count;
    i32                cond_cap;
    void              *cond_ui;
    void             (*free_cond_ui)(void *);
    void              *undo_stack;
    void             (*free_undo_stack)(void *);
} NoteSheetStyles;

static inline b32 note_cell_style_is_empty(const NoteCellStyle *s) {
    if (!s) return 1;
    return (s->flags == 0u && s->align == (u8)NCELL_ALIGN_AUTO) ? 1 : 0;
}

static inline b32 note_cell_style_eq(const NoteCellStyle *a, const NoteCellStyle *b) {
    return (a->bg_rgb == b->bg_rgb && a->fg_rgb == b->fg_rgb &&
            a->flags == b->flags && a->align == b->align) ? 1 : 0;
}

static inline NoteSheetStyles *note_sheet_styles_new(void) {
    NoteSheetStyles *st = (NoteSheetStyles *)os_mem_calloc(1, sizeof(NoteSheetStyles));
    if (!st) return 0;
    st->palette = (NoteCellStyle *)os_mem_calloc((usize)NSH_PAL_INIT_CAP, sizeof(NoteCellStyle));
    if (!st->palette) {
        os_mem_free(st);
        return 0;
    }
    st->palette_cap = NSH_PAL_INIT_CAP;
    st->palette_count = 1; /* index 0 = empty/default style */
    st->max_styled_row = IDX_NONE;
    st->max_styled_col = IDX_NONE;
    st->hover_swatch = 0;
    return st;
}

static inline void note_sheet_styles_free(NoteSheetStyles *st) {
    if (!st) return;
    if (st->cond_ui && st->free_cond_ui) {
        st->free_cond_ui(st->cond_ui);
        st->cond_ui = 0;
    }
    if (st->undo_stack && st->free_undo_stack) {
        st->free_undo_stack(st->undo_stack);
        st->undo_stack = 0;
    }
    os_mem_free(st->cond_rules);
    os_mem_free(st->palette);
    os_mem_free(st->cells);
    os_mem_free(st->rows);
    os_mem_free(st);
}

static inline void note_sheet_styles_free_void(void *p) {
    note_sheet_styles_free((NoteSheetStyles *)p);
}

static inline u16 note_sheet_styles_intern(NoteSheetStyles *st, NoteCellStyle s) {
    if (!st || note_cell_style_is_empty(&s)) return 0u;
    if ((s.flags & (u16)NCELL_F_HAS_BG) == 0u) s.bg_rgb = 0u;
    else s.bg_rgb &= (u32)NSH_RGB_MASK;
    if ((s.flags & (u16)NCELL_F_HAS_FG) == 0u) s.fg_rgb = 0u;
    else s.fg_rgb &= (u32)NSH_RGB_MASK;
    s.pad = 0u;
    for (i32 i = 1; i < st->palette_count; ++i) {
        if (note_cell_style_eq(&st->palette[i], &s)) return (u16)i;
    }
    if (st->palette_count >= st->palette_cap) {
        if (st->palette_cap >= NSH_PAL_MAX_CAP) return 0u;
        i32 ncap = i32_min(NSH_PAL_MAX_CAP, st->palette_cap * 2);
        NoteCellStyle *np = (NoteCellStyle *)os_mem_realloc(st->palette, (usize)ncap * sizeof(NoteCellStyle));
        if (!np) return 0u;
        st->palette = np;
        st->palette_cap = ncap;
    }
    i32 id = st->palette_count++;
    st->palette[id] = s;
    return (u16)id;
}

static inline u64 nsh_hash_rc(i32 row, i32 col) {
    u64 k = ((u64)(u32)row << 32) | (u64)(u32)col;
    k ^= k >> NSH_HASH_SH1;
    k *= NSH_HASH_MUL1;
    k ^= k >> NSH_HASH_SH2;
    k *= NSH_HASH_MUL2;
    return k ^ (k >> NSH_HASH_SH3);
}

static inline b32 nsh_cells_grow(NoteSheetStyles *st) {
    i32 ncap = (st->cell_cap > 0) ? (st->cell_cap * 2) : NSH_CELL_INIT_CAP;
    if (ncap > NSH_CELL_MAX_CAP) return 0;
    NoteCellStyleSlot *ns = (NoteCellStyleSlot *)os_mem_calloc((usize)ncap, sizeof(NoteCellStyleSlot));
    if (!ns) return 0;
    u32 mask = (u32)(ncap - 1);
    for (i32 i = 0; i < st->cell_cap; ++i) {
        if (st->cells[i].state != NSH_SLOT_USED || sheet_style_h_is_nil(st->cells[i].style_h)) continue;
        u32 idx = (u32)nsh_hash_rc((i32)st->cells[i].row, (i32)st->cells[i].col) & mask;
        while (ns[idx].state == NSH_SLOT_USED) idx = (idx + 1u) & mask;
        ns[idx] = st->cells[i];
    }
    os_mem_free(st->cells);
    st->cells = ns;
    st->cell_cap = ncap;
    return 1;
}

static inline b32 nsh_rows_grow(NoteSheetStyles *st) {
    i32 ncap = (st->row_cap > 0) ? (st->row_cap * 2) : NSH_ROW_INIT_CAP;
    if (ncap > NSH_ROW_MAX_CAP) return 0;
    NoteRowStyleSlot *ns = (NoteRowStyleSlot *)os_mem_calloc((usize)ncap, sizeof(NoteRowStyleSlot));
    if (!ns) return 0;
    u32 mask = (u32)(ncap - 1);
    for (i32 i = 0; i < st->row_cap; ++i) {
        if (!st->rows[i].used || sheet_style_h_is_nil(st->rows[i].style_h)) continue;
        u32 idx = (u32)nsh_hash_rc(st->rows[i].row, 0) & mask;
        while (ns[idx].used) idx = (idx + 1u) & mask;
        ns[idx] = st->rows[i];
    }
    os_mem_free(st->rows);
    st->rows = ns;
    st->row_cap = ncap;
    return 1;
}

static inline void note_sheet_styles_set_cell_id(NoteSheetStyles *st, i64 row, i32 col, u16 sid) {
    if (!st || row < 0 || row > (i64)I32_MAX || col < 0 || col >= NOTE_TBL_MAX_COLS) return;
    if (sid == 0u && st->cell_cap == 0) return;
    if (st->cell_cap == 0 || (st->cell_count + 1) * NSH_LOAD_DEN >= st->cell_cap * NSH_LOAD_NUM) {
        if (!nsh_cells_grow(st)) return;
    }
    u32 mask = (u32)(st->cell_cap - 1);
    u32 idx = (u32)nsh_hash_rc((i32)row, col) & mask;
    for (;;) {
        NoteCellStyleSlot *sl = &st->cells[idx];
        if (sl->state != NSH_SLOT_USED) {
            if (sid == 0u) return;
            sl->row = (u32)row;
            sl->style_h = sheet_style_h_make(sid);
            sl->col = (u8)col;
            sl->state = NSH_SLOT_USED;
            st->cell_count++;
            if ((i32)row > st->max_styled_row) st->max_styled_row = (i32)row;
            if (col > st->max_styled_col) st->max_styled_col = col;
            return;
        }
        if (sl->row == (u32)row && (i32)sl->col == col) {
            sl->style_h = sheet_style_h_make(sid);
            if (sid != 0u) {
                if ((i32)row > st->max_styled_row) st->max_styled_row = (i32)row;
                if (col > st->max_styled_col) st->max_styled_col = col;
            }
            return;
        }
        idx = (idx + 1u) & mask;
    }
}

static inline void note_sheet_styles_set_cell(NoteSheetStyles *st, i64 row, i32 col, NoteCellStyle s) {
    if (!st) return;
    note_sheet_styles_set_cell_id(st, row, col, note_sheet_styles_intern(st, s));
}

static inline void note_sheet_styles_set_row_id(NoteSheetStyles *st, i64 row, u16 sid) {
    if (!st || row < 0 || row > (i64)I32_MAX || sid == 0u) return;
    if (st->row_cap == 0 || (st->row_count + 1) * NSH_LOAD_DEN >= st->row_cap * NSH_LOAD_NUM) {
        if (!nsh_rows_grow(st)) return;
    }
    u32 mask = (u32)(st->row_cap - 1);
    u32 idx = (u32)nsh_hash_rc((i32)row, 0) & mask;
    for (;;) {
        NoteRowStyleSlot *sl = &st->rows[idx];
        if (!sl->used) {
            sl->row = (i32)row;
            sl->style_h = sheet_style_h_make(sid);
            sl->used = 1u;
            st->row_count++;
            if ((i32)row > st->max_styled_row) st->max_styled_row = (i32)row;
            return;
        }
        if (sl->row == (i32)row) {
            sl->style_h = sheet_style_h_make(sid);
            return;
        }
        idx = (idx + 1u) & mask;
    }
}

static inline void note_sheet_styles_set_col_id(NoteSheetStyles *st, i32 col, u16 sid) {
    if (!st || col < 0 || col >= NOTE_TBL_MAX_COLS) return;
    st->col_default[col] = sheet_style_h_make(sid);
    if (sid != 0u && col > st->max_styled_col) st->max_styled_col = col;
}

static inline void note_sheet_styles_set_col_width(NoteSheetStyles *st, i32 col, i32 px) {
    if (!st || col < 0 || col >= NOTE_TBL_MAX_COLS || px <= 0) return;
    st->col_width_px[col] = (u16)i32_clamp(NSH_COL_MIN_PX, px, NSH_COL_MAX_PX);
}

static inline u16 note_sheet_styles_get_id(const NoteSheetStyles *st, i64 row, i32 col) {
    if (!st || row < 0 || row > (i64)I32_MAX || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0u;
    if (st->cell_cap > 0 && st->cells) {
        u32 mask = (u32)(st->cell_cap - 1);
        u32 idx = (u32)nsh_hash_rc((i32)row, col) & mask;
        for (i32 probe = 0; probe < st->cell_cap; ++probe) {
            const NoteCellStyleSlot *sl = &st->cells[idx];
            if (sl->state == NSH_SLOT_EMPTY) break;
            if (sl->state == NSH_SLOT_USED && sl->row == (u32)row && (i32)sl->col == col) {
                u16 sid = sheet_style_h_raw(sl->style_h);
                if (sid > 0u) return sid;
                break;
            }
            idx = (idx + 1u) & mask;
        }
    }
    if (st->row_cap > 0 && st->rows) {
        u32 mask = (u32)(st->row_cap - 1);
        u32 idx = (u32)nsh_hash_rc((i32)row, 0) & mask;
        for (i32 probe = 0; probe < st->row_cap; ++probe) {
            const NoteRowStyleSlot *sl = &st->rows[idx];
            if (!sl->used) break;
            if (sl->row == (i32)row) {
                u16 sid = sheet_style_h_raw(sl->style_h);
                if (sid > 0u) return sid;
                break;
            }
            idx = (idx + 1u) & mask;
        }
    }
    return sheet_style_h_raw(st->col_default[col]);
}

static inline b32 note_sheet_styles_get(const NoteSheetStyles *st, i64 row, i32 col, NoteCellStyle *out) {
    if (out) mem_zero(out, sizeof(*out));
    u16 sid = note_sheet_styles_get_id(st, row, col);
    if (sid == 0u || !st || (i32)sid >= st->palette_count) return 0;
    if (out) *out = st->palette[sid];
    return 1;
}

static inline void note_sheet_styles_shift_rows(NoteSheetStyles *st, i64 at_row, i64 delta) {
    if (!st || delta == 0 || (st->cell_count == 0 && st->row_count == 0 && st->cond_count == 0)) return;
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
            if (delta < 0 && nr >= at_row && nr < at_row - delta) continue;
            if (nr >= at_row) nr += delta;
            if (nr < 0 || nr > (i64)I32_MAX) continue;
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
            if (delta < 0 && nr >= at_row && nr < at_row - delta) continue;
            if (nr >= at_row) nr += delta;
            if (nr < 0 || nr > (i64)I32_MAX) continue;
            u32 idx = (u32)nsh_hash_rc((i32)nr, 0) & mask;
            while (st->rows[idx].used) idx = (idx + 1u) & mask;
            st->rows[idx] = (NoteRowStyleSlot){ (i32)nr, old[i].style_h, 1u, 0u };
            st->row_count++;
        }
        os_mem_free(old);
    }
    if (st->cond_count > 0 && st->cond_rules) {
        i32 out_n = 0;
        for (i32 i = 0; i < st->cond_count; ++i) {
            NoteSheetCondRule r = st->cond_rules[i];
            if (r.row_hi < 0) {
                if (r.row_lo > 1) {
                    if (delta > 0 && r.row_lo >= at_row) r.row_lo += delta;
                    else if (delta < 0 && r.row_lo > at_row) r.row_lo = i64_max(at_row, r.row_lo + delta);
                }
                st->cond_rules[out_n++] = r;
                continue;
            }
            if (delta > 0) {
                if (r.row_lo >= at_row) r.row_lo += delta;
                if (r.row_hi >= at_row) r.row_hi += delta;
            } else {
                i64 rm = -delta;
                i64 del_end = at_row + rm - 1;
                if (r.row_lo >= at_row && r.row_hi <= del_end) continue;
                if (r.row_lo > del_end) r.row_lo -= rm;
                else if (r.row_lo >= at_row) r.row_lo = at_row;
                if (r.row_hi > del_end) r.row_hi -= rm;
                else if (r.row_hi >= at_row) r.row_hi = at_row - 1;
                if (r.row_hi < r.row_lo) continue;
            }
            st->cond_rules[out_n++] = r;
        }
        st->cond_count = out_n;
    }
}

static inline void note_sheet_styles_shift_cols(NoteSheetStyles *st, i32 at_col, i32 delta) {
    if (!st || delta == 0 || at_col < 0 || at_col >= NOTE_TBL_MAX_COLS) return;
    if (delta > 0) {
        for (i32 c = NOTE_TBL_MAX_COLS - 1; c >= at_col + delta; --c) {
            st->col_default[c] = st->col_default[c - delta];
            st->col_width_px[c] = st->col_width_px[c - delta];
        }
        for (i32 c = at_col; c < at_col + delta && c < NOTE_TBL_MAX_COLS; ++c) {
            st->col_default[c] = sheet_style_h_nil();
            st->col_width_px[c] = 0u;
        }
    } else {
        i32 rm = -delta;
        for (i32 c = at_col; c < NOTE_TBL_MAX_COLS - rm; ++c) {
            st->col_default[c] = st->col_default[c + rm];
            st->col_width_px[c] = st->col_width_px[c + rm];
        }
        for (i32 c = NOTE_TBL_MAX_COLS - rm; c < NOTE_TBL_MAX_COLS; ++c) {
            st->col_default[c] = sheet_style_h_nil();
            st->col_width_px[c] = 0u;
        }
    }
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
            i32 nc = (i32)old[i].col;
            if (delta < 0 && nc >= at_col && nc < at_col - delta) continue;
            if (nc >= at_col) nc += delta;
            if (nc < 0 || nc >= NOTE_TBL_MAX_COLS) continue;
            u32 idx = (u32)nsh_hash_rc((i32)old[i].row, nc) & mask;
            while (st->cells[idx].state == NSH_SLOT_USED) idx = (idx + 1u) & mask;
            st->cells[idx] = (NoteCellStyleSlot){ old[i].row, old[i].style_h, (u8)nc, NSH_SLOT_USED };
            st->cell_count++;
        }
        os_mem_free(old);
    }
    if (st->cond_count > 0 && st->cond_rules) {
        i32 out_n = 0;
        for (i32 i = 0; i < st->cond_count; ++i) {
            NoteSheetCondRule r = st->cond_rules[i];
            if (delta > 0) {
                if (r.col_lo >= at_col) r.col_lo += delta;
                if (r.col_hi >= at_col) r.col_hi += delta;
                if (r.col_lo >= NOTE_TBL_MAX_COLS) continue;
                if (r.col_hi >= NOTE_TBL_MAX_COLS) r.col_hi = NOTE_TBL_MAX_COLS - 1;
            } else {
                i32 rm = -delta;
                i32 del_end = at_col + rm - 1;
                if (r.col_lo >= at_col && r.col_hi <= del_end) continue;
                if (r.col_lo > del_end) r.col_lo -= rm;
                else if (r.col_lo >= at_col) r.col_lo = at_col;
                if (r.col_hi > del_end) r.col_hi -= rm;
                else if (r.col_hi >= at_col) r.col_hi = at_col - 1;
                if (r.col_hi < r.col_lo) continue;
            }
            st->cond_rules[out_n++] = r;
        }
        st->cond_count = out_n;
    }
}

static inline NoteSheetStyles *note_sheet_styles_active(const NoteTab *tab) {
    if (!tab) return 0;
    if (tab->sheets && tab->sheets->sheets &&
        sheet_h_is_valid(tab->sheets->active_sheet) && sheet_h_to_idx0(tab->sheets->active_sheet) < tab->sheets->count) {
        return (NoteSheetStyles *)tab->sheets->sheets[sheet_h_to_idx0(tab->sheets->active_sheet)].styles;
    }
    if (tab->table) return (NoteSheetStyles *)tab->table->local_styles;
    return 0;
}

static inline NoteSheetStyles *note_sheet_styles_ensure(NoteTab *tab) {
    if (!tab) return 0;
    if (tab->sheets && tab->sheets->sheets &&
        sheet_h_is_valid(tab->sheets->active_sheet) && sheet_h_to_idx0(tab->sheets->active_sheet) < tab->sheets->count) {
        NoteSheetEntry *se = &tab->sheets->sheets[sheet_h_to_idx0(tab->sheets->active_sheet)];
        if (!se->styles) {
            se->styles = note_sheet_styles_new();
            se->free_styles = note_sheet_styles_free_void;
        }
        return (NoteSheetStyles *)se->styles;
    }
    if (tab->table) {
        if (!tab->table->local_styles) {
            tab->table->local_styles = note_sheet_styles_new();
            tab->table->free_local_styles = note_sheet_styles_free_void;
        }
        return (NoteSheetStyles *)tab->table->local_styles;
    }
    return 0;
}

static inline i32 nsh_rgb_luma(u32 rgb) {
    i32 r = (i32)((rgb >> 16) & (u32)BYTE_MASK);
    i32 g = (i32)((rgb >> 8) & (u32)BYTE_MASK);
    i32 b = (i32)(rgb & (u32)BYTE_MASK);
    return (r * NSH_LUMA_R + g * NSH_LUMA_G + b * NSH_LUMA_B) >> NSH_LUMA_SHIFT;
}

static inline void note_sheet_cell_colors(const ThemePalette *th, const NoteCellStyle *cs,
                                          b32 *out_has_bg, Color *out_bg, Color *out_fg) {
    b32 has_bg = (cs && (cs->flags & (u16)NCELL_F_HAS_BG) != 0u) ? 1 : 0;
    Color bg = has_bg ? rgb_hex(cs->bg_rgb) : th->bg;
    Color fg = th->text;
    i32 bg_luma = nsh_rgb_luma(((u32)bg.r << 16) | ((u32)bg.g << 8) | (u32)bg.b);

    if (cs && (cs->flags & (u16)NCELL_F_HAS_FG) != 0u) {
        fg = rgb_hex(cs->fg_rgb);
        /* Guard against unreadable dark-on-dark or light-on-light when cell has no bg fill */
        if (!has_bg) {
            i32 fg_luma = nsh_rgb_luma(cs->fg_rgb);
            if (i32_abs(fg_luma - bg_luma) < NSH_LUMA_DIFF_MIN) fg = th->text;
        }
    } else if (has_bg) {
        /* Automatically pick readable ink against explicit cell background fill */
        fg = (bg_luma >= NSH_LUMA_MID) ? rgb_hex(NSH_INK_DARK_RGB) : rgb_hex(NSH_INK_LIGHT_RGB);
    }
    if (out_has_bg) *out_has_bg = has_bg;
    if (out_bg) *out_bg = bg;
    if (out_fg) *out_fg = fg;
}

static inline b32 note_sheet_parse_hex_rgb(Str s, u32 *out_rgb) {
    Str t = str_trim(s);
    if (t.len > 0 && t.data[0] == '#') t = str_slice(t, 1, t.len);
    if (t.len == NSH_HEX_SHORT_LEN) {
        i32 r = str_hex_val(t.data[0]);
        i32 g = str_hex_val(t.data[1]);
        i32 b = str_hex_val(t.data[2]);
        if (r < 0 || g < 0 || b < 0) return 0;
        if (out_rgb) {
            *out_rgb = ((u32)(r * NSH_HEX_EXPAND_MUL) << 16) |
                       ((u32)(g * NSH_HEX_EXPAND_MUL) << 8) |
                       (u32)(b * NSH_HEX_EXPAND_MUL);
        }
        return 1;
    }
    if (t.len == NSH_HEX_ARGB_LEN) t = str_slice(t, 2, t.len);
    if (t.len != NSH_HEX_RGB_LEN) return 0;
    u32 val = 0u;
    for (isize i = 0; i < NSH_HEX_RGB_LEN; ++i) {
        i32 d = str_hex_val(t.data[i]);
        if (d < 0) return 0;
        val = (val << NSH_HEX_NIBBLE_SH) | (u32)d;
    }
    if (out_rgb) *out_rgb = val;
    return 1;
}

static inline i32 note_sheet_parse_css_len_px(Str s) {
    Str t = str_trim(s);
    if (t.len <= 0) return 0;
    isize num_end = 0;
    while (num_end < t.len && (ascii_is_digit(t.data[num_end]) || t.data[num_end] == '.' ||
                               t.data[num_end] == '-' || t.data[num_end] == '+')) {
        num_end++;
    }
    if (num_end <= 0) return 0;
    f64 val = 0.0;
    if (!str_parse_f64(str_slice(t, 0, num_end), &val) || val <= 0.0) return 0;
    Str unit = str_trim(str_slice(t, num_end, t.len));
    f64 px = val;
    if (str_eq_nocase(unit, STR("cm"))) px = (val / (f64)NSH_CM_PER_IN) * (f64)NSH_DPI_CSS;
    else if (str_eq_nocase(unit, STR("mm"))) px = (val / (f64)NSH_MM_PER_IN) * (f64)NSH_DPI_CSS;
    else if (str_eq_nocase(unit, STR("in"))) px = val * (f64)NSH_DPI_CSS;
    else if (str_eq_nocase(unit, STR("pt"))) px = (val / (f64)NSH_PT_PER_IN) * (f64)NSH_DPI_CSS;
    return i32_clamp(NSH_COL_MIN_PX, (i32)(px + 0.5), NSH_COL_MAX_PX);
}

static inline void note_sheet_styles_move_rows(NoteSheetStyles *st, i64 r0, i64 r1, i64 dir) {
    if (!st || dir == 0 || r1 < r0 || (st->cell_count == 0 && st->row_count == 0)) return;
    i64 span = r1 - r0 + 1;
    i64 swap_src = (dir < 0) ? (r0 - 1) : (r1 + 1);
    i64 swap_dst = (dir < 0) ? r1 : r0;
    if (swap_src < 0) return;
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
            if (nr >= r0 && nr <= r1) nr += (dir < 0) ? -1 : 1;
            else if (nr == swap_src) nr = swap_dst;
            if (nr < 0 || nr > (i64)I32_MAX) continue;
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
            if (nr >= r0 && nr <= r1) nr += (dir < 0) ? -1 : 1;
            else if (nr == swap_src) nr = swap_dst;
            if (nr < 0 || nr > (i64)I32_MAX) continue;
            u32 idx = (u32)nsh_hash_rc((i32)nr, 0) & mask;
            while (st->rows[idx].used) idx = (idx + 1u) & mask;
            st->rows[idx] = (NoteRowStyleSlot){ (i32)nr, old[i].style_h, 1u, 0u };
            st->row_count++;
        }
        os_mem_free(old);
    }
    (void)span;
}

static inline void note_sheet_styles_dup_rows(NoteSheetStyles *st, i64 r0, i64 r1) {
    if (!st || r1 < r0 || (st->cell_count == 0 && st->row_count == 0)) return;
    i64 span = r1 - r0 + 1;
    note_sheet_styles_shift_rows(st, r1 + 1, span);
    if (st->cell_cap > 0 && st->cells) {
        i32 ocap = st->cell_cap;
        NoteCellStyleSlot *snap = (NoteCellStyleSlot *)os_mem_alloc((usize)ocap * sizeof(NoteCellStyleSlot));
        if (snap) {
            mem_copy(snap, st->cells, (usize)ocap * sizeof(NoteCellStyleSlot));
            for (i32 i = 0; i < ocap; ++i) {
                if (snap[i].state != NSH_SLOT_USED || sheet_style_h_is_nil(snap[i].style_h)) continue;
                i64 sr = (i64)snap[i].row;
                u16 sid = sheet_style_h_raw(snap[i].style_h);
                if (sr >= r0 && sr <= r1 && (i32)sid < st->palette_count) {
                    note_sheet_styles_set_cell(st, sr + span, (i32)snap[i].col, st->palette[sid]);
                }
            }
            os_mem_free(snap);
        }
    }
}
