#pragma once

/*
 * app/note_multicursor.h — Multi-Cursor & Rectangular/Column Selection Engine (Pure C11).
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 *
 * Primary cursor always lives in tab->doc.{cursor, sel_anchor, has_sel};
 * secondary cursors live in ext->mc.curs[0..ext->mc.count - 1].
 * When ext == 0 or ext->mc.count == 0, single-cursor paths incur zero overhead.
 */

#include "app/note_ui.h"
#include "app/note_v3_ext.h"

enum {
    NOTE_MC_TOTAL_MAX        = NOTE_MC_MAX_CURSORS + 1,
    NOTE_MC_OCC_MAX_LEN      = 256,
    NOTE_MC_SEARCH_EXTRA     = 2,
    NOTE_MC_MOVE_LEFT        = 0,
    NOTE_MC_MOVE_RIGHT       = 1,
    NOTE_MC_MOVE_HOME        = 2,
    NOTE_MC_MOVE_END         = 3,
    NOTE_MC_MOVE_WORD_LEFT   = 4,
    NOTE_MC_MOVE_WORD_RIGHT  = 5,
    NOTE_MC_MOVE_DOC_HOME    = 6,
    NOTE_MC_MOVE_DOC_END     = 7,
    NOTE_MC_COPY_MAX_LEN     = 16 * 1024 * 1024,
    NOTE_MC_BOX_DRAG_PX      = 4,
    NOTE_MC_PAGE_MIN_LINES   = 5,
    NOTE_MC_MAX_PREFIX_LEN   = 256,
    NOTE_MC_LINE_BATCH_MAX   = 16 * 1024 * 1024,
};

typedef struct {
    i64 cur;
    i64 anc;
    b32 has_sel;
    b32 is_primary;
} NoteMcSlot;

typedef struct {
    i64 first;
    i64 last;
} NoteMcLineSpan;

typedef struct {
    ArenaTemp   scratch;
    NoteMcSlot *slots;
    i64        *local_pos;
    i64        *deltas;
    i32         total;
} NoteMcWork;

typedef struct {
    u64           tab_uid;
    u64           edit_gen;
    i64           doc_bytes;
    NoteSubCursor added_stack[NOTE_MC_MAX_CURSORS];
    i32           added_count;
    b32           ww_active;
    i64           ww_prim_lo;
    i64           ww_prim_hi;
    u64           ww_qhash;
    b32           pref_cols_valid;
    i32           pref_cols_count;
    i64           pref_cols[NOTE_MC_TOTAL_MAX];
    u64           alt_tab_uid;
    i32           alt_press_x;
    i32           alt_press_y;
    b32           alt_box_active;
} NoteMcMeta;

static NoteMcMeta g_note_mc_meta;

/* Public Wave 2A multi-cursor helpers (prototypes for Gather 2 wiring) */
b32 note_mc_select_all_occurrences(NoteApp *app, NoteTab *tab);
b32 note_mc_add_line_ends(NoteApp *app, NoteTab *tab);
b32 note_mc_skip_last_occurrence(NoteApp *app, NoteTab *tab);
b32 note_mc_undo_last_cursor(NoteApp *app, NoteTab *tab);

static inline Str note_mc_eol_str(NoteEol eol) {
    if (eol == NOTE_EOL_CRLF) return STR("\r\n");
    if (eol == NOTE_EOL_CR) return STR("\r");
    return STR("\n");
}

static inline i64 note_mc_slot_lo(NoteMcSlot s) {
    return s.has_sel ? i64_min(s.cur, s.anc) : s.cur;
}

static inline i64 note_mc_slot_hi(NoteMcSlot s) {
    return s.has_sel ? i64_max(s.cur, s.anc) : s.cur;
}

static inline void note_mc_slot_clamp(NoteMcSlot *s, i64 max_bytes) {
    s->cur = i64_clamp(0, s->cur, max_bytes);
    s->anc = s->has_sel ? i64_clamp(0, s->anc, max_bytes) : s->cur;
    if (s->cur == s->anc) s->has_sel = 0;
}

static inline b32 note_mc_is_word_byte(u8 c) {
    return (ascii_is_alnum(c) || c == '_' || c >= UTF8_ASCII_LIMIT) ? 1 : 0;
}

static inline u64 note_mc_hash_str(Str s) {
    u64 h = FNV1A_64_OFFSET;
    for (isize i = 0; i < s.len; ++i) {
        h ^= (u64)s.data[i];
        h *= FNV1A_64_PRIME;
    }
    return h;
}

static void note_mc_meta_reset(const NoteTab *tab) {
    g_note_mc_meta.tab_uid = tab ? tab->tab_uid : 0;
    g_note_mc_meta.edit_gen = tab ? tab->doc.edit_gen : 0;
    g_note_mc_meta.doc_bytes = tab ? tab->doc.total_bytes : 0;
    g_note_mc_meta.added_count = 0;
    g_note_mc_meta.ww_active = 0;
    g_note_mc_meta.ww_prim_lo = 0;
    g_note_mc_meta.ww_prim_hi = 0;
    g_note_mc_meta.ww_qhash = 0;
    g_note_mc_meta.pref_cols_valid = 0;
    g_note_mc_meta.pref_cols_count = 0;
}

static b32 note_mc_meta_matches(const NoteTab *tab) {
    if (!tab) return 0;
    return (g_note_mc_meta.tab_uid == tab->tab_uid &&
            g_note_mc_meta.edit_gen == tab->doc.edit_gen &&
            g_note_mc_meta.doc_bytes == tab->doc.total_bytes) ? 1 : 0;
}

static void note_mc_meta_sync(const NoteTab *tab) {
    if (!note_mc_meta_matches(tab)) note_mc_meta_reset(tab);
}

static void note_mc_meta_push_added(const NoteTab *tab, NoteSubCursor sc) {
    if (!tab) return;
    note_mc_meta_sync(tab);
    if (g_note_mc_meta.added_count >= NOTE_MC_MAX_CURSORS) {
        for (i32 i = 1; i < NOTE_MC_MAX_CURSORS; ++i) {
            g_note_mc_meta.added_stack[i - 1] = g_note_mc_meta.added_stack[i];
        }
        g_note_mc_meta.added_count = NOTE_MC_MAX_CURSORS - 1;
    }
    g_note_mc_meta.added_stack[g_note_mc_meta.added_count++] = sc;
}

static void note_mc_meta_set_ww(const NoteTab *tab, i64 lo, i64 hi, Str query) {
    if (!tab) return;
    note_mc_meta_reset(tab);
    g_note_mc_meta.ww_active = 1;
    g_note_mc_meta.ww_prim_lo = lo;
    g_note_mc_meta.ww_prim_hi = hi;
    g_note_mc_meta.ww_qhash = note_mc_hash_str(query);
}

static b32 note_mc_meta_is_whole_word(const NoteTab *tab, i64 plo, i64 phi, Str query) {
    if (!note_mc_meta_matches(tab) || !g_note_mc_meta.ww_active) return 0;
    if (g_note_mc_meta.ww_prim_lo != plo || g_note_mc_meta.ww_prim_hi != phi ||
        g_note_mc_meta.ww_qhash != note_mc_hash_str(query)) {
        g_note_mc_meta.ww_active = 0;
        return 0;
    }
    return 1;
}

static i32 note_mc_meta_pop_matching_idx(const NoteTab *tab, const NoteTabV3Ext *ext) {
    if (!tab || !ext || ext->mc.count <= 0) return IDX_NONE;
    if (!note_mc_meta_matches(tab)) return ext->mc.count - 1;
    while (g_note_mc_meta.added_count > 0) {
        NoteSubCursor top = g_note_mc_meta.added_stack[--g_note_mc_meta.added_count];
        i64 tlo = top.has_sel ? i64_min(top.cur, top.anc) : top.cur;
        i64 thi = top.has_sel ? i64_max(top.cur, top.anc) : top.cur;
        for (i32 i = ext->mc.count - 1; i >= 0; --i) {
            NoteSubCursor sc = ext->mc.curs[i];
            i64 slo = sc.has_sel ? i64_min(sc.cur, sc.anc) : sc.cur;
            i64 shi = sc.has_sel ? i64_max(sc.cur, sc.anc) : sc.cur;
            if (slo == tlo && shi == thi && sc.has_sel == top.has_sel) return i;
        }
    }
    return ext->mc.count - 1;
}

static i32 note_mc_collect(const NoteTab *tab, NoteMcSlot *out, i32 cap) {
    if (!tab || !out || cap <= 0) return 0;
    i64 max_b = tab->doc.total_bytes;
    i32 n = 0;
    NoteMcSlot prim = { tab->doc.cursor, tab->doc.has_sel ? tab->doc.sel_anchor : tab->doc.cursor,
                        tab->doc.has_sel ? 1 : 0, 1 };
    note_mc_slot_clamp(&prim, max_b);
    out[n++] = prim;

    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (ext && ext->mc.count > 0 && ext->mc.mc_edit_gen == tab->doc.edit_gen) {
        i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
        for (i32 i = 0; i < cnt && n < cap; ++i) {
            NoteSubCursor raw = ext->mc.curs[i];
            NoteMcSlot sc = { raw.cur, raw.has_sel ? raw.anc : raw.cur, raw.has_sel ? 1 : 0, 0 };
            note_mc_slot_clamp(&sc, max_b);
            out[n++] = sc;
        }
    }
    return n;
}

static void note_mc_sort_asc(NoteMcSlot *arr, i32 n) {
    for (i32 i = 1; i < n; ++i) {
        NoteMcSlot key = arr[i];
        i64 klo = note_mc_slot_lo(key);
        i64 khi = note_mc_slot_hi(key);
        i32 j = i - 1;
        while (j >= 0) {
            i64 jlo = note_mc_slot_lo(arr[j]);
            i64 jhi = note_mc_slot_hi(arr[j]);
            b32 gt = (jlo > klo) ||
                     (jlo == klo && jhi > khi) ||
                     (jlo == klo && jhi == khi && !arr[j].is_primary && key.is_primary);
            if (!gt) break;
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;
    }
}

static void note_mc_write_back(NoteTab *tab, const NoteMcSlot *slots, i32 n) {
    if (!tab || !slots || n <= 0) return;
    i32 prim_idx = 0;
    for (i32 i = 0; i < n; ++i) {
        if (slots[i].is_primary) {
            prim_idx = i;
            break;
        }
    }
    tab->doc.cursor = slots[prim_idx].cur;
    tab->doc.sel_anchor = slots[prim_idx].has_sel ? slots[prim_idx].anc : slots[prim_idx].cur;
    tab->doc.has_sel = slots[prim_idx].has_sel ? 1 : 0;
    tab->doc.preferred_x = IDX_NONE;

    if (n <= 1) {
        if (tab->v3_ext) ((NoteTabV3Ext *)tab->v3_ext)->mc.count = 0;
        return;
    }

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return;
    i32 out_cnt = 0;
    for (i32 i = 0; i < n && out_cnt < NOTE_MC_MAX_CURSORS; ++i) {
        if (i == prim_idx) continue;
        NoteSubCursor sc = { slots[i].cur, slots[i].has_sel ? slots[i].anc : slots[i].cur,
                             slots[i].has_sel ? 1 : 0 };
        ext->mc.curs[out_cnt++] = sc;
    }
    ext->mc.count = out_cnt;
    ext->mc.mc_edit_gen = tab->doc.edit_gen;
}

static i64 note_mc_offset_at_line_col(const NoteDoc *d, i64 line, i64 target_col) {
    if (!d) return 0;
    i64 total = doc_total_lines(d);
    if (total <= 0) return 0;
    line = i64_clamp(0, line, total - 1);
    if (target_col < 0) target_col = 0;
    i64 ls = 0;
    i64 le = 0;
    doc_line_bounds(d, line, &ls, &le, 0);
    i64 pos = ls;
    i64 col = 0;
    while (pos < le && col < target_col) {
        i64 next = doc_step_right(d, pos);
        if (next <= pos) break;
        pos = next;
        col++;
    }
    return pos;
}

static b32 note_mc_slots_overlap(NoteMcSlot a, NoteMcSlot b) {
    i64 alo = note_mc_slot_lo(a);
    i64 ahi = note_mc_slot_hi(a);
    i64 blo = note_mc_slot_lo(b);
    i64 bhi = note_mc_slot_hi(b);
    if (a.has_sel && b.has_sel) return (blo < ahi && alo < bhi) ? 1 : 0;
    if (a.has_sel && !b.has_sel) return (blo >= alo && blo <= ahi) ? 1 : 0;
    if (!a.has_sel && b.has_sel) return (alo >= blo && alo <= bhi) ? 1 : 0;
    return (alo == blo) ? 1 : 0;
}

static NoteMcSlot note_mc_merge_pair(NoteMcSlot a, NoteMcSlot b) {
    i64 lo = i64_min(note_mc_slot_lo(a), note_mc_slot_lo(b));
    i64 hi = i64_max(note_mc_slot_hi(a), note_mc_slot_hi(b));
    NoteMcSlot dir_src = b.is_primary ? b : a;
    b32 fwd = (dir_src.cur >= dir_src.anc) ? 1 : 0;
    NoteMcSlot m = {0};
    m.is_primary = (a.is_primary || b.is_primary) ? 1 : 0;
    if (hi > lo) {
        m.anc = fwd ? lo : hi;
        m.cur = fwd ? hi : lo;
        m.has_sel = 1;
    } else {
        m.anc = lo;
        m.cur = lo;
    }
    return m;
}

static void note_mc_normalize(NoteTab *tab) {
    if (!tab) return;
    i64 max_b = tab->doc.total_bytes;
    tab->doc.cursor = i64_clamp(0, tab->doc.cursor, max_b);
    tab->doc.sel_anchor = tab->doc.has_sel
        ? i64_clamp(0, tab->doc.sel_anchor, max_b)
        : tab->doc.cursor;
    if (tab->doc.cursor == tab->doc.sel_anchor) tab->doc.has_sel = 0;

    const NoteTabV3Ext *ext_ro = note_tab_v3_get(tab);
    if (!ext_ro || ext_ro->mc.count <= 0 || ext_ro->mc.mc_edit_gen != tab->doc.edit_gen) {
        if (tab->v3_ext) ((NoteTabV3Ext *)tab->v3_ext)->mc.count = 0;
        return;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i32 n = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    note_mc_sort_asc(slots, n);

    i32 out = 0;
    for (i32 i = 0; i < n; ++i) {
        if (out > 0 && note_mc_slots_overlap(slots[out - 1], slots[i])) {
            slots[out - 1] = note_mc_merge_pair(slots[out - 1], slots[i]);
        } else {
            slots[out++] = slots[i];
        }
    }
    note_mc_write_back(tab, slots, out);
    scratch_end(scratch);
}

static i32 note_mc_collect_sorted(NoteTab *tab, NoteMcSlot *slots) {
    note_mc_normalize(tab);
    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    note_mc_sort_asc(slots, total);
    return total;
}

static void note_mc_commit_slots(NoteTab *tab, const NoteMcSlot *slots, i32 total) {
    note_mc_write_back(tab, slots, total);
    g_note_mc_meta.pref_cols_valid = 0;
    note_mc_normalize(tab);
}

static void note_mc_work_begin(NoteMcWork *w, NoteTab *tab, b32 need_pos_deltas) {
    w->scratch = scratch_begin(0, 0);
    w->slots = arena_push_raw(w->scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    w->local_pos = need_pos_deltas ? arena_push_raw(w->scratch.arena, i64, NOTE_MC_TOTAL_MAX) : 0;
    w->deltas = need_pos_deltas ? arena_push_raw(w->scratch.arena, i64, NOTE_MC_TOTAL_MAX) : 0;
    w->total = note_mc_collect_sorted(tab, w->slots);
}

static void note_mc_work_end(NoteMcWork *w) {
    scratch_end(w->scratch);
}

static b32 note_mc_any_sel(const NoteMcSlot *slots, i32 total) {
    for (i32 i = 0; i < total; ++i) {
        if (slots[i].has_sel && note_mc_slot_hi(slots[i]) > note_mc_slot_lo(slots[i])) return 1;
    }
    return 0;
}

static inline void note_mc_load_slot_to_doc(NoteDoc *d, i64 lo, i64 hi) {
    d->sel_anchor = lo;
    d->cursor = hi;
    d->has_sel = (hi > lo) ? 1 : 0;
}

static inline void note_mc_record_delta(NoteMcWork *w, i32 idx, const NoteDoc *d, i64 before_b) {
    w->local_pos[idx] = d->cursor;
    w->deltas[idx] = d->total_bytes - before_b;
}

static b32 note_mc_push_subcursor(NoteTab *tab, NoteTabV3Ext *ext, NoteSubCursor sc) {
    if (!ext || ext->mc.count >= NOTE_MC_MAX_CURSORS) return 0;
    ext->mc.curs[ext->mc.count++] = sc;
    ext->mc.mc_edit_gen = tab->doc.edit_gen;
    note_mc_meta_push_added(tab, sc);
    return 1;
}

static i32 note_mc_collect_line_spans(const NoteDoc *d, const NoteMcSlot *slots, i32 total,
                                      NoteMcLineSpan *out, i32 cap, b32 merge_adjacent) {
    if (!d || !slots || !out || total <= 0 || cap <= 0) return 0;
    i32 n = 0;
    for (i32 i = 0; i < total && n < cap; ++i) {
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        i64 first = doc_line_from_offset(d, lo);
        i64 last = doc_line_from_offset(d, hi);
        if (slots[i].has_sel && hi > lo && last > first && hi == doc_offset_from_line(d, last)) {
            last--;
        }
        if (n > 0) {
            i64 prev_lim = merge_adjacent ? (out[n - 1].last + 1) : out[n - 1].last;
            if (first <= prev_lim) {
                if (last > out[n - 1].last) out[n - 1].last = last;
                continue;
            }
        }
        out[n].first = first;
        out[n].last = last;
        n++;
    }
    return n;
}

static b32 note_mc_auto_expand_word(NoteTab *tab, i64 *out_lo, i64 *out_hi) {
    NoteDoc *d = &tab->doc;
    i64 pos = i64_clamp(0, d->cursor, d->total_bytes);
    if ((pos >= d->total_bytes || !note_mc_is_word_byte(doc_byte_at(d, pos))) && pos > 0) {
        i64 prev = doc_step_left(d, pos);
        if (prev < pos && note_mc_is_word_byte(doc_byte_at(d, prev))) pos = prev;
    }
    i64 wlo = 0;
    i64 whi = 0;
    doc_expand_word_at(d, pos, &wlo, &whi);
    if (whi <= wlo) return 0;
    d->sel_anchor = wlo;
    d->cursor = whi;
    d->has_sel = 1;
    d->preferred_x = IDX_NONE;
    if (whi - wlo <= NOTE_MC_OCC_MAX_LEN) {
        ArenaTemp scratch = scratch_begin(0, 0);
        u8 *qbuf = arena_push_raw(scratch.arena, u8, NOTE_MC_OCC_MAX_LEN);
        i64 got = doc_read_bytes(d, wlo, qbuf, whi - wlo);
        if (got == whi - wlo) note_mc_meta_set_ww(tab, wlo, whi, str_make(qbuf, (isize)got));
        scratch_end(scratch);
    }
    if (out_lo) *out_lo = wlo;
    if (out_hi) *out_hi = whi;
    return 1;
}

static b32 note_mc_range_occupied(const NoteMcSlot *slots, i32 n, i64 flo, i64 fhi) {
    for (i32 i = 0; i < n; ++i) {
        i64 elo = note_mc_slot_lo(slots[i]);
        i64 ehi = note_mc_slot_hi(slots[i]);
        if ((flo < ehi && fhi > elo) || (flo == elo && fhi == ehi)) return 1;
    }
    return 0;
}

static b32 note_mc_find_unoccupied_occ(const NoteDoc *d, Str query, b32 whole_word,
                                       i64 search_from, const NoteMcSlot *slots, i32 n,
                                       i64 excl_lo, i64 excl_hi, i32 max_tries,
                                       i64 *out_lo, i64 *out_hi) {
    i64 first_seen = IDX_NONE;
    for (i32 tries = 0; tries < max_tries; ++tries) {
        i64 flo = 0;
        i64 fhi = 0;
        if (!doc_find_next_ex(d, query, search_from, 1, whole_word, 0, &flo, &fhi)) break;
        if (first_seen >= 0 && flo == first_seen) break;
        if (first_seen < 0) first_seen = flo;
        b32 excluded = (excl_lo >= 0 && flo == excl_lo && fhi == excl_hi) ? 1 : 0;
        if (!excluded && !note_mc_range_occupied(slots, n, flo, fhi)) {
            *out_lo = flo;
            *out_hi = fhi;
            return 1;
        }
        search_from = (fhi < d->total_bytes) ? fhi : 0;
    }
    return 0;
}

/* ---- Public Multi-Cursor API (declared in app/note_ui.h) ---- */

void note_mc_clear(NoteTab *tab) {
    if (!tab) return;
    if (tab->v3_ext) {
        NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
        ext->mc.count = 0;
        ext->mc.box_dragging = 0;
    }
    if (g_note_mc_meta.tab_uid == tab->tab_uid) note_mc_meta_reset(tab);
    if (g_note_mc_meta.alt_tab_uid == tab->tab_uid) g_note_mc_meta.alt_box_active = 0;
}

i32 note_mc_count(const NoteTab *tab) {
    if (!tab) return 0;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return 1;
    return 1 + i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
}

b32 note_mc_add_next_occurrence(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    if (d->total_bytes <= 0) return 0;

    i64 plo = 0;
    i64 phi = 0;
    if (!doc_sel_range(d, &plo, &phi)) return note_mc_auto_expand_word(tab, 0, 0);

    i64 qlen = phi - plo;
    if (qlen <= 0 || qlen > NOTE_MC_OCC_MAX_LEN) return 0;

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return 0;
    if (ext->mc.count > 0 && ext->mc.mc_edit_gen != d->edit_gen) ext->mc.count = 0;
    if (ext->mc.count >= NOTE_MC_MAX_CURSORS) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *qbuf = arena_push_raw(scratch.arena, u8, NOTE_MC_OCC_MAX_LEN);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 got = doc_read_bytes(d, plo, qbuf, qlen);
    if (got != qlen) {
        scratch_end(scratch);
        return 0;
    }
    Str query = str_make(qbuf, (isize)got);
    b32 whole_word = note_mc_meta_is_whole_word(tab, plo, phi, query);
    i32 n = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);

    i64 search_from = phi;
    for (i32 i = 0; i < n; ++i) {
        i64 hi = note_mc_slot_hi(slots[i]);
        if (hi > search_from) search_from = hi;
    }
    if (search_from >= d->total_bytes) search_from = 0;

    i64 flo = 0;
    i64 fhi = 0;
    b32 added = 0;
    if (note_mc_find_unoccupied_occ(d, query, whole_word, search_from, slots, n,
                                    IDX_NONE, IDX_NONE, n + NOTE_MC_SEARCH_EXTRA, &flo, &fhi)) {
        added = note_mc_push_subcursor(tab, ext, (NoteSubCursor){ fhi, flo, 1 });
    }

    scratch_end(scratch);
    if (added) {
        g_note_mc_meta.pref_cols_valid = 0;
        note_mc_normalize(tab);
    }
    return added;
}

b32 note_mc_select_all_occurrences(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    if (d->total_bytes <= 0) return 0;

    b32 expanded = 0;
    i64 plo = 0;
    i64 phi = 0;
    if (!doc_sel_range(d, &plo, &phi)) {
        if (!note_mc_auto_expand_word(tab, &plo, &phi)) return 0;
        expanded = 1;
    }
    i64 qlen = phi - plo;
    if (qlen <= 0 || qlen > NOTE_MC_OCC_MAX_LEN) return expanded;

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return expanded;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *qbuf = arena_push_raw(scratch.arena, u8, NOTE_MC_OCC_MAX_LEN);
    i64 got = doc_read_bytes(d, plo, qbuf, qlen);
    if (got != qlen) {
        scratch_end(scratch);
        return expanded;
    }
    Str query = str_make(qbuf, (isize)got);
    b32 whole_word = expanded ? 1 : note_mc_meta_is_whole_word(tab, plo, phi, query);

    ext->mc.count = 0;
    g_note_mc_meta.added_count = 0;
    g_note_mc_meta.pref_cols_valid = 0;

    i64 pos = 0;
    i32 added = 0;
    while (pos < d->total_bytes && ext->mc.count < NOTE_MC_MAX_CURSORS) {
        i64 flo = 0;
        i64 fhi = 0;
        if (!doc_find_next_ex(d, query, pos, 1, whole_word, 0, &flo, &fhi)) break;
        if (flo < pos) break;
        if (!(flo < phi && fhi > plo)) {
            if (note_mc_push_subcursor(tab, ext, (NoteSubCursor){ fhi, flo, 1 })) added++;
        }
        if (fhi <= pos) break;
        pos = fhi;
    }

    scratch_end(scratch);
    if (added > 0) {
        note_mc_normalize(tab);
        return 1;
    }
    return expanded;
}

b32 note_mc_add_line_ends(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    if (note_mc_count(tab) <= 1 && !doc_sel_range(d, 0, 0)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    NoteMcLineSpan *spans = arena_push_raw(scratch.arena, NoteMcLineSpan, NOTE_MC_TOTAL_MAX);
    NoteMcSlot *out_slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);

    i32 n = note_mc_collect_sorted(tab, slots);
    i32 scnt = note_mc_collect_line_spans(d, slots, n, spans, NOTE_MC_TOTAL_MAX, 1);

    i32 out_n = 0;
    for (i32 si = 0; si < scnt && out_n < NOTE_MC_TOTAL_MAX; ++si) {
        for (i64 ln = spans[si].first; ln <= spans[si].last && out_n < NOTE_MC_TOTAL_MAX; ++ln) {
            i64 le = 0;
            doc_line_bounds(d, ln, 0, &le, 0);
            out_slots[out_n++] = (NoteMcSlot){ le, le, 0, 0 };
        }
    }
    if (out_n <= 0) {
        scratch_end(scratch);
        return 0;
    }
    out_slots[out_n - 1].is_primary = 1;
    note_mc_meta_reset(tab);
    note_mc_write_back(tab, out_slots, out_n);
    for (i32 i = 0; i < out_n - 1; ++i) {
        note_mc_meta_push_added(tab, (NoteSubCursor){ out_slots[i].cur, out_slots[i].anc, 0 });
    }
    scratch_end(scratch);
    note_mc_normalize(tab);
    return 1;
}

b32 note_mc_undo_last_cursor(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff || note_mc_count(tab) <= 1) return 0;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (!ext || ext->mc.count <= 0) return 0;

    i32 rem = note_mc_meta_pop_matching_idx(tab, ext);
    if (rem < 0 || rem >= ext->mc.count) return 0;
    for (i32 i = rem + 1; i < ext->mc.count; ++i) ext->mc.curs[i - 1] = ext->mc.curs[i];
    ext->mc.count--;
    g_note_mc_meta.pref_cols_valid = 0;
    return 1;
}

b32 note_mc_skip_last_occurrence(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    i64 plo = 0;
    i64 phi = 0;
    if (!doc_sel_range(d, &plo, &phi)) return 0;
    i64 qlen = phi - plo;
    if (qlen <= 0 || qlen > NOTE_MC_OCC_MAX_LEN) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *qbuf = arena_push_raw(scratch.arena, u8, NOTE_MC_OCC_MAX_LEN);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 got = doc_read_bytes(d, plo, qbuf, qlen);
    if (got != qlen) {
        scratch_end(scratch);
        return 0;
    }
    Str query = str_make(qbuf, (isize)got);
    b32 whole_word = note_mc_meta_is_whole_word(tab, plo, phi, query);

    if (note_mc_count(tab) <= 1) {
        i64 search_from = (phi < d->total_bytes) ? phi : 0;
        i64 flo = 0;
        i64 fhi = 0;
        b32 found = doc_find_next_ex(d, query, search_from, 1, whole_word, 0, &flo, &fhi);
        scratch_end(scratch);
        if (found && (flo != plo || fhi != phi)) {
            d->sel_anchor = flo;
            d->cursor = fhi;
            d->has_sel = 1;
            d->preferred_x = IDX_NONE;
            if (whole_word) {
                g_note_mc_meta.ww_prim_lo = flo;
                g_note_mc_meta.ww_prim_hi = fhi;
            }
            return 1;
        }
        return 0;
    }

    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    i32 rem = note_mc_meta_pop_matching_idx(tab, ext);
    if (rem < 0 || rem >= ext->mc.count) {
        scratch_end(scratch);
        return 0;
    }
    NoteSubCursor skipped = ext->mc.curs[rem];
    i64 skip_lo = skipped.has_sel ? i64_min(skipped.cur, skipped.anc) : skipped.cur;
    i64 skip_hi = skipped.has_sel ? i64_max(skipped.cur, skipped.anc) : skipped.cur;
    for (i32 i = rem + 1; i < ext->mc.count; ++i) ext->mc.curs[i - 1] = ext->mc.curs[i];
    ext->mc.count--;

    i32 n = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    i64 search_from = (skip_hi < d->total_bytes) ? skip_hi : 0;
    i64 flo = 0;
    i64 fhi = 0;
    if (note_mc_find_unoccupied_occ(d, query, whole_word, search_from, slots, n,
                                    skip_lo, skip_hi, n + NOTE_MC_SEARCH_EXTRA + 1, &flo, &fhi)) {
        (void)note_mc_push_subcursor(tab, ext, (NoteSubCursor){ fhi, flo, 1 });
    }

    scratch_end(scratch);
    g_note_mc_meta.pref_cols_valid = 0;
    note_mc_normalize(tab);
    return 1;
}

b32 note_mc_add_vertical(NoteApp *app, NoteTab *tab, i32 dir) {
    (void)app;
    if (!tab || tab->is_diff || dir == 0) return 0;
    NoteDoc *d = &tab->doc;
    i64 total_lines = doc_total_lines(d);
    if (total_lines <= 1) return 0;

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return 0;
    if (ext->mc.count > 0 && ext->mc.mc_edit_gen != d->edit_gen) ext->mc.count = 0;
    if (ext->mc.count >= NOTE_MC_MAX_CURSORS) return 0;

    i64 best_line = doc_line_from_offset(d, d->cursor);
    i64 best_col = doc_col_from_offset(d, d->cursor);
    for (i32 i = 0; i < ext->mc.count; ++i) {
        i64 c = ext->mc.curs[i].cur;
        i64 ln = doc_line_from_offset(d, c);
        if ((dir < 0 && ln < best_line) || (dir > 0 && ln > best_line)) {
            best_line = ln;
            best_col = doc_col_from_offset(d, c);
        }
    }

    i64 target_line = best_line + ((dir < 0) ? -1 : 1);
    if (target_line < 0 || target_line >= total_lines) return 0;

    i64 target_off = note_mc_offset_at_line_col(d, target_line, best_col);
    if (!d->has_sel && d->cursor == target_off) return 0;
    for (i32 i = 0; i < ext->mc.count; ++i) {
        if (!ext->mc.curs[i].has_sel && ext->mc.curs[i].cur == target_off) return 0;
    }

    if (!note_mc_push_subcursor(tab, ext, (NoteSubCursor){ target_off, target_off, 0 })) return 0;
    g_note_mc_meta.pref_cols_valid = 0;
    note_mc_normalize(tab);
    return 1;
}

void note_mc_set_box_sel(NoteApp *app, NoteTab *tab, i64 ln0, i32 col0, i64 ln1, i32 col1) {
    (void)app;
    if (!tab || tab->is_diff) return;
    NoteDoc *d = &tab->doc;
    i64 total = doc_total_lines(d);
    if (total <= 0) return;

    ln0 = i64_clamp(0, ln0, total - 1);
    ln1 = i64_clamp(0, ln1, total - 1);
    if (col0 < 0) col0 = 0;
    if (col1 < 0) col1 = 0;

    i32 col_lo = i32_min(col0, col1);
    i32 col_hi = i32_max(col0, col1);
    b32 rev = (col1 < col0) ? 1 : 0;

    i64 plo = note_mc_offset_at_line_col(d, ln1, (i64)col_lo);
    i64 phi = note_mc_offset_at_line_col(d, ln1, (i64)col_hi);
    d->sel_anchor = rev ? phi : plo;
    d->cursor = rev ? plo : phi;
    d->has_sel = (d->cursor != d->sel_anchor) ? 1 : 0;
    d->preferred_x = IDX_NONE;
    note_mc_meta_reset(tab);

    i64 line_lo = i64_min(ln0, ln1);
    i64 line_hi = i64_max(ln0, ln1);
    if (line_lo == line_hi) {
        if (tab->v3_ext) ((NoteTabV3Ext *)tab->v3_ext)->mc.count = 0;
        return;
    }

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return;
    ext->mc.count = 0;
    for (i64 ln = line_lo; ln <= line_hi; ++ln) {
        if (ln == ln1) continue;
        if (ext->mc.count >= NOTE_MC_MAX_CURSORS) break;
        i64 olo = note_mc_offset_at_line_col(d, ln, (i64)col_lo);
        i64 ohi = note_mc_offset_at_line_col(d, ln, (i64)col_hi);
        NoteSubCursor sc = { rev ? olo : ohi, rev ? ohi : olo, (olo != ohi) ? 1 : 0 };
        (void)note_mc_push_subcursor(tab, ext, sc);
    }
    note_mc_normalize(tab);
}

/* ---- Alt+Click Cursor Toggle & Alt+Drag Box Selection ---- */

static b32 note_mc_toggle_cursor_at(NoteTab *tab, i64 off) {
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    off = i64_clamp(0, off, d->total_bytes);

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return 0;
    if (ext->mc.count > 0 && ext->mc.mc_edit_gen != d->edit_gen) ext->mc.count = 0;

    for (i32 i = 0; i < ext->mc.count; ++i) {
        NoteSubCursor sc = ext->mc.curs[i];
        i64 slo = sc.has_sel ? i64_min(sc.cur, sc.anc) : sc.cur;
        i64 shi = sc.has_sel ? i64_max(sc.cur, sc.anc) : sc.cur;
        if (sc.has_sel ? (off >= slo && off <= shi) : (off == sc.cur)) {
            for (i32 j = i + 1; j < ext->mc.count; ++j) ext->mc.curs[j - 1] = ext->mc.curs[j];
            ext->mc.count--;
            g_note_mc_meta.pref_cols_valid = 0;
            return 1;
        }
    }

    i64 plo = 0;
    i64 phi = 0;
    b32 p_sel = doc_sel_range(d, &plo, &phi);
    if (p_sel ? (off >= plo && off <= phi) : (off == d->cursor)) {
        if (ext->mc.count > 0) {
            NoteSubCursor prom = ext->mc.curs[--ext->mc.count];
            d->cursor = prom.cur;
            d->sel_anchor = prom.has_sel ? prom.anc : prom.cur;
            d->has_sel = prom.has_sel ? 1 : 0;
            d->preferred_x = IDX_NONE;
            g_note_mc_meta.pref_cols_valid = 0;
            return 1;
        }
        return 0;
    }

    if (!note_mc_push_subcursor(tab, ext, (NoteSubCursor){ off, off, 0 })) return 0;
    g_note_mc_meta.pref_cols_valid = 0;
    note_mc_normalize(tab);
    return 1;
}

static void note_mc_alt_press(NoteApp *app, NoteTab *tab, const OS_Input *inp, i64 hit_off) {
    (void)app;
    if (!tab || tab->is_diff || !inp) return;
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return;
    ext->mc.box_dragging = 1;
    ext->mc.box_start_line = doc_line_from_offset(&tab->doc, hit_off);
    ext->mc.box_start_col = (i32)doc_col_from_offset(&tab->doc, hit_off);
    g_note_mc_meta.alt_tab_uid = tab->tab_uid;
    g_note_mc_meta.alt_press_x = inp->mouse_x;
    g_note_mc_meta.alt_press_y = inp->mouse_y;
    g_note_mc_meta.alt_box_active = 0;
    (void)note_mc_toggle_cursor_at(tab, hit_off);
    tab->selecting_text = 0;
    tab->selecting_dragged = 0;
    tab->drag_text_state = DRAG_TEXT_IDLE;
}

static void note_mc_alt_drag(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                             i64 drag_off, b32 has_rows) {
    if (!app || !tab || !inp) return;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (!ext || !ext->mc.box_dragging) return;
    if (!inp->btn_down[OS_MBTN_LEFT] || app->focus != FOCUS_EDITOR) {
        ext->mc.box_dragging = 0;
        if (g_note_mc_meta.alt_tab_uid == tab->tab_uid) g_note_mc_meta.alt_box_active = 0;
        return;
    }
    if (!has_rows) return;
    if (g_note_mc_meta.alt_tab_uid == tab->tab_uid && !g_note_mc_meta.alt_box_active) {
        i32 dx = i32_abs(inp->mouse_x - g_note_mc_meta.alt_press_x);
        i32 dy = i32_abs(inp->mouse_y - g_note_mc_meta.alt_press_y);
        if (dx <= NOTE_MC_BOX_DRAG_PX && dy <= NOTE_MC_BOX_DRAG_PX) return;
        g_note_mc_meta.alt_box_active = 1;
    }
    i64 cln = doc_line_from_offset(&tab->doc, drag_off);
    i32 ccol = (i32)doc_col_from_offset(&tab->doc, drag_off);
    note_mc_set_box_sel(app, tab, ext->mc.box_start_line, ext->mc.box_start_col, cln, ccol);
}

#include "app/note_multicursor_ext.h"
