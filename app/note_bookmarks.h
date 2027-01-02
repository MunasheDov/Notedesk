#pragma once

/*
 * app/note_bookmarks.h — Per-Tab Sorted Line Bookmarks Engine (F2 / Ctrl+F2).
 * Pure C11, zero libc/POSIX, -Wstack-usage=4096 safe.
 * Maintains sorted, unique 0-based line indices with O(log N) lookup and edit tracking.
 */

#include "app/note_ui.h"

enum {
    NOTE_BM_INIT_CAP = 16,
    NOTE_BM_GROW     = 2,
    NOTE_BM_MAX_CAP  = 65536,
};

typedef struct {
    i64 *lines;
    i32  count;
    i32  cap;
    i64  tracked_lines;
} NoteBookmarkSet;

static inline i32 note_bm_lower_bound(const NoteBookmarkSet *bm, i64 line) {
    i32 lo = 0;
    i32 hi = bm->count;
    while (lo < hi) {
        i32 mid = lo + (hi - lo) / 2;
        if (bm->lines[mid] < line) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static b32 note_bm_reserve(NoteBookmarkSet *bm, i32 needed) {
    if (needed <= bm->cap) return 1;
    if (needed > NOTE_BM_MAX_CAP) return 0;
    i32 ncap = (bm->cap > 0) ? (bm->cap * NOTE_BM_GROW) : NOTE_BM_INIT_CAP;
    if (ncap < needed) ncap = needed;
    if (ncap > NOTE_BM_MAX_CAP) ncap = NOTE_BM_MAX_CAP;
    i64 *nl = (i64 *)os_mem_realloc(bm->lines, (usize)ncap * sizeof(i64));
    if (!nl) return 0;
    bm->lines = nl;
    bm->cap = ncap;
    return 1;
}

static NoteBookmarkSet *note_bm_ensure(NoteTab *tab) {
    if (!tab) return 0;
    NoteBookmarkSet *bm = (NoteBookmarkSet *)tab->bookmarks;
    if (!bm) {
        bm = (NoteBookmarkSet *)os_mem_calloc(1, sizeof(NoteBookmarkSet));
        if (!bm) return 0;
        bm->tracked_lines = doc_total_lines(&tab->doc);
        tab->bookmarks = bm;
    }
    return bm;
}

static inline i32 note_bookmarks_count(const NoteTab *tab) {
    if (!tab || !tab->bookmarks) return 0;
    return ((const NoteBookmarkSet *)tab->bookmarks)->count;
}

void note_bookmarks_free(NoteTab *tab) {
    if (!tab || !tab->bookmarks) return;
    NoteBookmarkSet *bm = (NoteBookmarkSet *)tab->bookmarks;
    os_mem_free(bm->lines);
    os_mem_free(bm);
    tab->bookmarks = 0;
}

void note_bookmarks_clear(NoteTab *tab) {
    if (!tab || !tab->bookmarks) return;
    NoteBookmarkSet *bm = (NoteBookmarkSet *)tab->bookmarks;
    bm->count = 0;
    bm->tracked_lines = doc_total_lines(&tab->doc);
}

b32 note_bookmarks_has(const NoteTab *tab, i64 line) {
    if (!tab || !tab->bookmarks || line < 0) return 0;
    const NoteBookmarkSet *bm = (const NoteBookmarkSet *)tab->bookmarks;
    if (bm->count <= 0) return 0;
    i32 idx = note_bm_lower_bound(bm, line);
    return (idx < bm->count && bm->lines[idx] == line) ? 1 : 0;
}

b32 note_bookmarks_toggle(NoteTab *tab, i64 line) {
    if (!tab || tab->is_diff || line < 0) return 0;
    i64 total = doc_total_lines(&tab->doc);
    i64 max_ln = i64_max(0, total - 1);
    if (line > max_ln) line = max_ln;

    NoteBookmarkSet *bm = note_bm_ensure(tab);
    if (!bm) return 0;
    bm->tracked_lines = total;

    i32 idx = note_bm_lower_bound(bm, line);
    if (idx < bm->count && bm->lines[idx] == line) {
        i32 tail = bm->count - idx - 1;
        if (tail > 0) {
            mem_move(bm->lines + idx, bm->lines + idx + 1, (usize)tail * sizeof(i64));
        }
        bm->count--;
        return 0;
    }

    if (!note_bm_reserve(bm, bm->count + 1)) return 0;
    i32 tail = bm->count - idx;
    if (tail > 0) {
        mem_move(bm->lines + idx + 1, bm->lines + idx, (usize)tail * sizeof(i64));
    }
    bm->lines[idx] = line;
    bm->count++;
    return 1;
}

b32 note_bookmarks_step(NoteApp *app, NoteTab *tab, i32 dir) {
    if (!app || !tab || tab->is_diff || !tab->bookmarks) return 0;
    const NoteBookmarkSet *bm = (const NoteBookmarkSet *)tab->bookmarks;
    if (bm->count <= 0) return 0;

    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 target = bm->lines[0];
    if (dir >= 0) {
        i64 next_key = (cur_ln < I64_MAX) ? (cur_ln + 1) : I64_MAX;
        i32 idx = note_bm_lower_bound(bm, next_key);
        target = (idx < bm->count) ? bm->lines[idx] : bm->lines[0];
    } else {
        i32 idx = note_bm_lower_bound(bm, cur_ln);
        target = (idx > 0) ? bm->lines[idx - 1] : bm->lines[bm->count - 1];
    }

    i64 max_ln = i64_max(0, doc_total_lines(&tab->doc) - 1);
    target = i64_clamp(0, target, max_ln);
    i64 off = doc_offset_from_line(&tab->doc, target);
    doc_move_cursor(&tab->doc, off, 0);
    note_app_center_cursor(app, tab);
    return 1;
}

void note_bookmarks_on_edit(NoteTab *tab, i64 off, i64 del_len, i64 ins_len) {
    if (!tab || !tab->bookmarks) return;
    NoteBookmarkSet *bm = (NoteBookmarkSet *)tab->bookmarks;
    i64 new_total = doc_total_lines(&tab->doc);
    i64 max_ln = i64_max(0, new_total - 1);
    if (bm->count <= 0 || (del_len == 0 && ins_len == 0)) {
        bm->tracked_lines = new_total;
        return;
    }

    i64 clamped_off = i64_clamp(0, off, tab->doc.total_bytes);
    i64 edit_line = doc_line_from_offset(&tab->doc, clamped_off);
    i64 delta = (bm->tracked_lines > 0) ? (new_total - bm->tracked_lines) : 0;
    if (bm->tracked_lines <= 0 && ins_len > 0 && del_len == 0) {
        i64 end_off = i64_clamp(0, off + ins_len, tab->doc.total_bytes);
        delta = doc_line_from_offset(&tab->doc, end_off) - edit_line;
    }
    bm->tracked_lines = new_total;

    b32 at_bol = (delta > 0 && clamped_off == doc_offset_from_line(&tab->doc, edit_line)) ? 1 : 0;
    for (i32 i = 0; i < bm->count; ++i) {
        i64 ln = bm->lines[i];
        if (delta > 0) {
            if (ln > edit_line || (at_bol && ln == edit_line)) ln += delta;
        } else if (delta < 0) {
            if (ln > edit_line) {
                ln += delta;
                if (ln < edit_line) ln = edit_line;
            }
        }
        bm->lines[i] = i64_clamp(0, ln, max_ln);
    }

    i32 out = 0;
    for (i32 i = 0; i < bm->count; ++i) {
        if (out == 0 || bm->lines[i] != bm->lines[out - 1]) {
            bm->lines[out++] = bm->lines[i];
        }
    }
    bm->count = out;
}

void note_bookmarks_on_swap(NoteTab *tab, const NoteDoc *doc,
                            i64 a_s, i64 a_e, i64 b_s, i64 b_e) {
    if (!tab || !doc || !tab->bookmarks) return;
    if (a_e < a_s || b_s < a_e || b_e < b_s) return;
    NoteBookmarkSet *bm = (NoteBookmarkSet *)tab->bookmarks;
    if (bm->count <= 0) return;

    i64 a_shift = (b_e - b_s) + (b_s - a_e);
    i64 b_shift = -((a_e - a_s) + (b_s - a_e));
    i64 total = doc_total_lines(doc);
    i64 max_ln = i64_max(0, total - 1);
    bm->tracked_lines = total;

    i64 base_ln = doc_line_from_offset(doc, i64_clamp(0, a_s, doc->total_bytes));
    i64 new_a_ln = doc_line_from_offset(doc, i64_clamp(0, a_s + a_shift, doc->total_bytes));
    i64 a_end_ln = (a_e > a_s)
        ? doc_line_from_offset(doc, i64_clamp(0, a_e + a_shift - 1, doc->total_bytes))
        : new_a_ln;
    i64 b_end_ln = (b_e > b_s)
        ? doc_line_from_offset(doc, i64_clamp(0, b_e + b_shift - 1, doc->total_bytes))
        : base_ln;
    i64 n_a = a_end_ln - new_a_ln + 1;
    i64 n_b = b_end_ln - base_ln + 1;
    i64 n_gap = (new_a_ln - base_ln) - n_b;
    i64 old_a0 = base_ln;
    i64 old_a1 = base_ln + n_a - 1;
    i64 old_b0 = base_ln + n_a + n_gap;
    i64 old_b1 = old_b0 + n_b - 1;

    for (i32 i = 0; i < bm->count; ++i) {
        i64 ln = bm->lines[i];
        if (ln >= old_a0 && ln <= old_a1) ln += (n_b + n_gap);
        else if (ln >= old_b0 && ln <= old_b1) ln -= (n_a + n_gap);
        bm->lines[i] = i64_clamp(0, ln, max_ln);
    }

    for (i32 i = 1; i < bm->count; ++i) {
        i64 key = bm->lines[i];
        i32 j = i - 1;
        while (j >= 0 && bm->lines[j] > key) {
            bm->lines[j + 1] = bm->lines[j];
            j--;
        }
        bm->lines[j + 1] = key;
    }

    i32 out = 0;
    for (i32 i = 0; i < bm->count; ++i) {
        if (out == 0 || bm->lines[i] != bm->lines[out - 1]) {
            bm->lines[out++] = bm->lines[i];
        }
    }
    bm->count = out;
}
