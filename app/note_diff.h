#pragma once

/*
 * app/note_diff.h — High-Speed Patience + Myers Side-by-Side & Unified Diff Engine (Pure C11).
 *
 * Pure C11, zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 * Supports comparing two open tabs, active tab vs saved disk file, file on disk,
 * or clipboard; live auto-rediff on tab edits; intra-line word/char emphasis;
 * collapsed unchanged context folds; and single-click undoable hunk merging.
 */

#include "app/note_handles.h"
#include "app/note_types.h"

enum {
    NOTE_DIFF_MAX_FILE_BYTES  = 16 * 1024 * 1024,
    NOTE_DIFF_CONTEXT_LINES   = 3,
    NOTE_DIFF_COLLAPSE_MIN    = 8,
    NOTE_DIFF_MAX_INTRA_SPANS = 32,
    NOTE_DIFF_INTRA_MAX_LEN   = 2048,
    NOTE_DIFF_TITLE_CAP       = 128,
    NOTE_DIFF_MAX_FOLDS       = 4096,
};

typedef u8 NoteDiffSrcKind;
enum {
    DIFF_SRC_NONE      = 0,
    DIFF_SRC_TAB       = 1,
    DIFF_SRC_SAVED     = 2,
    DIFF_SRC_FILE      = 3,
    DIFF_SRC_CLIPBOARD = 4,
};

typedef u8 NoteDiffRowKind;
enum {
    DIFF_ROW_NONE = 0,
    DIFF_ROW_EQ   = 1,
    DIFF_ROW_DEL  = 2,
    DIFF_ROW_INS  = 3,
    DIFF_ROW_MOD  = 4,
    DIFF_ROW_FOLD = 5, /* visual-only collapsed unchanged region */
};

typedef struct {
    NoteDiffSrcKind kind;
    i32             tab_idx;
    u64             tab_uid;
    u64             tab_edit_gen;
    SynLang         lang;
    b32             is_binary;
    b32             truncated;
    char            title[NOTE_DIFF_TITLE_CAP];
    char            path[PATH_CAP];
    u8             *buf;
    isize           len;
    i32            *line_offs; /* line_count + 1 byte offsets (line text excludes CR/LF) */
    i32            *line_lens; /* line_count byte lengths (excluding CR/LF) */
    u64            *line_hashes;
    i32             line_count;
} NoteDiffSide;

typedef struct {
    NoteDiffRowKind kind;
    DiffLineH       left_line;  /* 1-based line handle, or 0 for blank/none */
    DiffLineH       right_line; /* 1-based line handle, or 0 for blank/none */
    DiffHunkH       hunk_h;     /* 1-based hunk handle, or 0 for EQ/FOLD */
} NoteDiffRow;

typedef struct {
    i32 first_row;   /* index into raw rows[] */
    i32 row_count;
    i32 left_start;  /* 0-based start line in left */
    i32 left_count;
    i32 right_start; /* 0-based start line in right */
    i32 right_count;
    b32 has_del;
    b32 has_ins;
} NoteDiffHunk;

typedef struct {
    u32             raw_row;     /* index into rows[] (or first hidden row for FOLD) */
    u32             fold_cnt;    /* number of hidden rows when kind == DIFF_ROW_FOLD */
    DiffLineH       left_line;   /* 1-based line handle, or 0 for blank/none */
    DiffLineH       right_line;  /* 1-based line handle, or 0 for blank/none */
    DiffHunkH       hunk_h;      /* 1-based hunk handle, or 0 for none */
    DiffFoldH       fold_h;      /* 1-based fold handle when kind == DIFF_ROW_FOLD, else 0 */
    NoteDiffRowKind kind;        /* NONE / EQ / DEL / INS / MOD / FOLD */
    u8              is_hunk_hdr; /* Unified view: optional @@ header row */
} NoteDiffVisRow;
BASE_STATIC_ASSERT(sizeof(NoteDiffVisRow) <= 24, "NoteDiffVisRow compact");

typedef struct {
    i32 start;
    i32 end;
} NoteDiffIntraSpan;

typedef struct {
    b32            active;
    b32            unified;
    b32            ignore_ws;
    b32            changes_only;
    b32            dirty_recompute;

    NoteDiffSide   left;
    NoteDiffSide   right;

    NoteDiffRow   *rows;
    i32            row_count;
    i32            row_cap;

    NoteDiffHunk  *hunks;
    i32            hunk_count;
    i32            hunk_cap;

    /* Display rows built for current view mode (Split vs Unified, Changes Only + expanded folds) */
    NoteDiffVisRow *vis;
    i32             vis_count;
    i32             vis_cap;
    u8             *fold_expanded; /* bitset/bytes indexed by fold_idx */
    i32             fold_count;

    i32            stat_added;
    i32            stat_removed;
    i32            stat_modified;
    DiffHunkH      cur_hunk;

    /* Viewport & interaction state */
    f32            split_ratio;
    b32            dragging_split;
    f64            last_split_click_t;

    i32            scroll_row;
    f32            scroll_px_off;
    f32            scroll_rem_px;
    f32            scroll_vel_px;
    i32            scroll_x;
    i32            max_vis_line_px;
    b32            dragging_vbar;
    i32            vbar_grab_y;
    b32            dragging_hbar;
    i32            hbar_grab_x;

    i32            last_click_row;
    i32            last_click_side;
    f64            last_click_t;
    i32            last_vis_rows;
} NoteDiffView;

static inline NoteDiffView *note_diff_get(const NoteApp *app) {
    return (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count &&
            app->tabs[app->active_tab].is_diff)
               ? (NoteDiffView *)app->tabs[app->active_tab].diff_view
               : 0;
}

static inline Str note_diff_side_line(const NoteDiffSide *s, i32 line_idx) {
    if (!s || !s->buf || line_idx < 0 || line_idx >= s->line_count) return STR_EMPTY;
    return str_make(s->buf + s->line_offs[line_idx], (isize)s->line_lens[line_idx]);
}

/* Core engine API (implemented in app/note_diff.c) */
NoteDiffView *note_diff_ensure(NoteApp *app);
i32           note_diff_resolve_base_tab(const NoteApp *app, i32 tab_idx, i32 pick_side);
void          note_diff_sync_live(NoteApp *app);
void          note_diff_rebuild_vis(NoteDiffView *dv);
void          note_diff_toggle_fold(NoteDiffView *dv, i32 fold_idx);
void          note_diff_scroll_to_hunk(NoteDiffView *dv, i32 hunk_idx, i32 vis_rows);

/* Pure intra-line word/character diff for modified row pairs */
void note_diff_compute_intraline(Str left, Str right, b32 ignore_ws,
                                 NoteDiffIntraSpan *out_l, i32 max_l, i32 *out_nl,
                                 NoteDiffIntraSpan *out_r, i32 max_r, i32 *out_nr);

/* Pure line-level diff entry point (also directly unit-testable) */
b32  note_diff_compute_buffers(NoteDiffView *dv);

#ifdef NOTE_DIFF_IMPL

enum {
    NOTE_DIFF_PAIR_MAX_SIDE = 24,
    NOTE_DIFF_SIM_MIN_PAIR  = 38,
    NOTE_DIFF_SIM_SCALE     = 100,
    NOTE_DIFF_SIM_ASCII     = 128,
    NOTE_DIFF_SIM_TIE_BONUS = 1,
    NOTE_DIFF_BAG_NUM       = 3,
    NOTE_DIFF_BAG_DEN       = 4,
    NOTE_DIFF_ACT_DEL       = 1,
    NOTE_DIFF_ACT_INS       = 2,
    NOTE_DIFF_ACT_MOD       = 3,
};

static i32 diff_pair_line_sim(Str a, Str b) {
    isize a0 = 0;
    isize b0 = 0;
    while (a0 < a.len && (a.data[a0] == ' ' || a.data[a0] == '\t')) a0++;
    while (b0 < b.len && (b.data[b0] == ' ' || b.data[b0] == '\t')) b0++;
    Str ta = str_slice(a, a0, a.len);
    Str tb = str_slice(b, b0, b.len);
    if (ta.len <= 0 || tb.len <= 0) return (ta.len == tb.len) ? NOTE_DIFF_SIM_SCALE : 0;
    isize max_l = (ta.len > tb.len) ? ta.len : tb.len;
    isize pre = 0;
    while (pre < ta.len && pre < tb.len && ta.data[pre] == tb.data[pre]) pre++;
    isize suf = 0;
    while (suf < ta.len - pre && suf < tb.len - pre &&
           ta.data[ta.len - 1 - suf] == tb.data[tb.len - 1 - suf]) {
        suf++;
    }
    u16 ca[NOTE_DIFF_SIM_ASCII];
    u16 cb[NOTE_DIFF_SIM_ASCII];
    mem_zero(ca, sizeof(ca));
    mem_zero(cb, sizeof(cb));
    for (isize i = pre; i < ta.len - suf; ++i) {
        u8 ch = ta.data[i];
        if (ch > ' ' && ch < NOTE_DIFF_SIM_ASCII) ca[ch]++;
    }
    for (isize i = pre; i < tb.len - suf; ++i) {
        u8 ch = tb.data[i];
        if (ch > ' ' && ch < NOTE_DIFF_SIM_ASCII) cb[ch]++;
    }
    isize bag = 0;
    for (i32 k = '!' ; k < NOTE_DIFF_SIM_ASCII; ++k) {
        bag += (ca[k] < cb[k]) ? (isize)ca[k] : (isize)cb[k];
    }
    isize matched = pre + suf + (bag * (isize)NOTE_DIFF_BAG_NUM) / (isize)NOTE_DIFF_BAG_DEN;
    if (matched > max_l) matched = max_l;
    return (i32)((matched * (isize)NOTE_DIFF_SIM_SCALE) / max_l);
}

static i32 diff_pair_hunk_sim(Arena *a, const NoteDiffView *dv, i32 ls, i32 dn, i32 rs, i32 rn,
                              i32 hi, NoteDiffRow *out_rows, i32 *out_nmod) {
    i32 cols = rn + 1;
    i32 *dp = arena_push_raw(a, i32, (isize)(dn + 1) * (isize)cols);
    u8 *dir = arena_push_raw(a, u8, (isize)(dn + 1) * (isize)cols);
    mem_zero(dp, (usize)((dn + 1) * cols) * sizeof(i32));
    mem_zero(dir, (usize)((dn + 1) * cols));
    for (i32 i = dn - 1; i >= 0; --i) {
        Str sa = note_diff_side_line(&dv->left, ls + i);
        for (i32 j = rn - 1; j >= 0; --j) {
            i32 best = dp[(i + 1) * cols + j];
            u8 act = (u8)NOTE_DIFF_ACT_DEL;
            i32 ins_v = dp[i * cols + (j + 1)];
            if (ins_v > best) {
                best = ins_v;
                act = (u8)NOTE_DIFF_ACT_INS;
            }
            i32 sim = diff_pair_line_sim(sa, note_diff_side_line(&dv->right, rs + j));
            if (sim >= NOTE_DIFF_SIM_MIN_PAIR) {
                i32 mod_v = dp[(i + 1) * cols + (j + 1)] + sim + NOTE_DIFF_SIM_TIE_BONUS;
                if (mod_v > best) {
                    best = mod_v;
                    act = (u8)NOTE_DIFF_ACT_MOD;
                }
            }
            dp[i * cols + j] = best;
            dir[i * cols + j] = act;
        }
    }
    i32 cnt = 0;
    i32 nmod = 0;
    i32 i = 0;
    i32 j = 0;
    while (i < dn || j < rn) {
        u8 act = (i < dn && j < rn) ? dir[i * cols + j] : (u8)((i < dn) ? NOTE_DIFF_ACT_DEL : NOTE_DIFF_ACT_INS);
        if (act == (u8)NOTE_DIFF_ACT_MOD) {
            NoteDiffRow r = { DIFF_ROW_MOD, diff_line_h_from_idx0(ls + i), diff_line_h_from_idx0(rs + j), diff_hunk_h_from_idx0(hi) };
            out_rows[cnt++] = r;
            nmod++;
            i++;
            j++;
        } else if (act == (u8)NOTE_DIFF_ACT_DEL) {
            NoteDiffRow r = { DIFF_ROW_DEL, diff_line_h_from_idx0(ls + i), diff_line_h_nil(), diff_hunk_h_from_idx0(hi) };
            out_rows[cnt++] = r;
            i++;
        } else {
            NoteDiffRow r = { DIFF_ROW_INS, diff_line_h_nil(), diff_line_h_from_idx0(rs + j), diff_hunk_h_from_idx0(hi) };
            out_rows[cnt++] = r;
            j++;
        }
    }
    if (out_nmod) *out_nmod = nmod;
    return cnt;
}

#endif

