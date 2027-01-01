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
    NOTE_MC_TOTAL_MAX    = NOTE_MC_MAX_CURSORS + 1,
    NOTE_MC_OCC_MAX_LEN  = 256,
    NOTE_MC_SEARCH_EXTRA = 2,
    NOTE_MC_MOVE_LEFT    = 0,
    NOTE_MC_MOVE_RIGHT   = 1,
    NOTE_MC_MOVE_HOME    = 2,
    NOTE_MC_MOVE_END     = 3,
    NOTE_MC_COPY_MAX_LEN = 16 * 1024 * 1024,
};

typedef struct {
    i64 cur;
    i64 anc;
    b32 has_sel;
    b32 is_primary;
} NoteMcSlot;

static inline i64 note_mc_slot_lo(NoteMcSlot s) {
    return s.has_sel ? i64_min(s.cur, s.anc) : s.cur;
}

static inline i64 note_mc_slot_hi(NoteMcSlot s) {
    return s.has_sel ? i64_max(s.cur, s.anc) : s.cur;
}

static inline void note_mc_slot_clamp(NoteMcSlot *s, i64 max_bytes) {
    s->cur = i64_clamp(0, s->cur, max_bytes);
    s->anc = s->has_sel ? i64_clamp(0, s->anc, max_bytes) : s->cur;
    if (s->cur == s->anc) {
        s->has_sel = 0;
    }
}

static inline b32 note_mc_is_word_byte(u8 c) {
    return (ascii_is_alnum(c) || c == '_' || c >= UTF8_ASCII_LIMIT) ? 1 : 0;
}

static i32 note_mc_collect(const NoteTab *tab, NoteMcSlot *out, i32 cap) {
    if (!tab || !out || cap <= 0) return 0;
    i64 max_b = tab->doc.total_bytes;
    i32 n = 0;
    NoteMcSlot prim = {0};
    prim.cur = tab->doc.cursor;
    prim.anc = tab->doc.has_sel ? tab->doc.sel_anchor : tab->doc.cursor;
    prim.has_sel = tab->doc.has_sel ? 1 : 0;
    prim.is_primary = 1;
    note_mc_slot_clamp(&prim, max_b);
    out[n++] = prim;

    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (ext && ext->mc.count > 0 && ext->mc.mc_edit_gen == tab->doc.edit_gen) {
        i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
        for (i32 i = 0; i < cnt && n < cap; ++i) {
            NoteMcSlot sc = {0};
            sc.cur = ext->mc.curs[i].cur;
            sc.anc = ext->mc.curs[i].has_sel ? ext->mc.curs[i].anc : ext->mc.curs[i].cur;
            sc.has_sel = ext->mc.curs[i].has_sel ? 1 : 0;
            sc.is_primary = 0;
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
        if (tab->v3_ext) {
            NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
            ext->mc.count = 0;
        }
        return;
    }

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return;
    i32 out_cnt = 0;
    for (i32 i = 0; i < n && out_cnt < NOTE_MC_MAX_CURSORS; ++i) {
        if (i == prim_idx) continue;
        NoteSubCursor sc = {0};
        sc.cur = slots[i].cur;
        sc.anc = slots[i].has_sel ? slots[i].anc : slots[i].cur;
        sc.has_sel = slots[i].has_sel ? 1 : 0;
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
    if (a.has_sel && b.has_sel) {
        return (blo < ahi && alo < bhi) ? 1 : 0;
    }
    if (a.has_sel && !b.has_sel) {
        return (blo >= alo && blo <= ahi) ? 1 : 0;
    }
    if (!a.has_sel && b.has_sel) {
        return (alo >= blo && alo <= bhi) ? 1 : 0;
    }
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
        m.has_sel = 0;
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
    if (tab->doc.cursor == tab->doc.sel_anchor) {
        tab->doc.has_sel = 0;
    }

    const NoteTabV3Ext *ext_ro = note_tab_v3_get(tab);
    if (!ext_ro || ext_ro->mc.count <= 0 || ext_ro->mc.mc_edit_gen != tab->doc.edit_gen) {
        if (tab->v3_ext) {
            ((NoteTabV3Ext *)tab->v3_ext)->mc.count = 0;
        }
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

/* ---- Public Multi-Cursor API (declared in app/note_ui.h) ---- */

void note_mc_clear(NoteTab *tab) {
    if (!tab || !tab->v3_ext) return;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    ext->mc.count = 0;
    ext->mc.box_dragging = 0;
}

i32 note_mc_count(const NoteTab *tab) {
    if (!tab) return 0;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return 1;
    i32 sec = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
    return 1 + sec;
}

b32 note_mc_add_next_occurrence(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    NoteDoc *d = &tab->doc;
    if (d->total_bytes <= 0) return 0;

    i64 plo = 0;
    i64 phi = 0;
    if (!doc_sel_range(d, &plo, &phi)) {
        i64 pos = i64_clamp(0, d->cursor, d->total_bytes);
        if ((pos >= d->total_bytes || !note_mc_is_word_byte(doc_byte_at(d, pos))) && pos > 0) {
            i64 prev = doc_step_left(d, pos);
            if (prev < pos && note_mc_is_word_byte(doc_byte_at(d, prev))) {
                pos = prev;
            }
        }
        i64 wlo = 0;
        i64 whi = 0;
        doc_expand_word_at(d, pos, &wlo, &whi);
        if (whi <= wlo) return 0;
        d->sel_anchor = wlo;
        d->cursor = whi;
        d->has_sel = 1;
        d->preferred_x = IDX_NONE;
        return 1;
    }

    i64 qlen = phi - plo;
    if (qlen <= 0 || qlen > NOTE_MC_OCC_MAX_LEN) return 0;

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return 0;
    if (ext->mc.count > 0 && ext->mc.mc_edit_gen != d->edit_gen) {
        ext->mc.count = 0;
    }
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
    i32 n = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);

    i64 search_from = phi;
    for (i32 i = 0; i < n; ++i) {
        i64 hi = note_mc_slot_hi(slots[i]);
        if (hi > search_from) search_from = hi;
    }
    if (search_from >= d->total_bytes) search_from = 0;

    b32 added = 0;
    i64 first_seen = IDX_NONE;
    i32 max_tries = n + NOTE_MC_SEARCH_EXTRA;
    for (i32 tries = 0; tries < max_tries; ++tries) {
        i64 flo = 0;
        i64 fhi = 0;
        if (!doc_find_next_ex(d, query, search_from, 1, 0, 0, &flo, &fhi)) break;
        if (first_seen >= 0 && flo == first_seen) break;
        if (first_seen < 0) first_seen = flo;

        b32 occupied = 0;
        for (i32 i = 0; i < n; ++i) {
            i64 elo = note_mc_slot_lo(slots[i]);
            i64 ehi = note_mc_slot_hi(slots[i]);
            if ((flo < ehi && fhi > elo) || (flo == elo && fhi == ehi)) {
                occupied = 1;
                break;
            }
        }
        if (!occupied) {
            NoteSubCursor sc = {0};
            sc.anc = flo;
            sc.cur = fhi;
            sc.has_sel = 1;
            ext->mc.curs[ext->mc.count++] = sc;
            added = 1;
            break;
        }
        search_from = (fhi < d->total_bytes) ? fhi : 0;
    }

    scratch_end(scratch);
    if (added) {
        ext->mc.mc_edit_gen = d->edit_gen;
        note_mc_normalize(tab);
    }
    return added;
}

b32 note_mc_add_vertical(NoteApp *app, NoteTab *tab, i32 dir) {
    (void)app;
    if (!tab || tab->is_diff || dir == 0) return 0;
    NoteDoc *d = &tab->doc;
    i64 total_lines = doc_total_lines(d);
    if (total_lines <= 1) return 0;

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return 0;
    if (ext->mc.count > 0 && ext->mc.mc_edit_gen != d->edit_gen) {
        ext->mc.count = 0;
    }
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

    NoteSubCursor sc = {0};
    sc.cur = target_off;
    sc.anc = target_off;
    sc.has_sel = 0;
    ext->mc.curs[ext->mc.count++] = sc;
    ext->mc.mc_edit_gen = d->edit_gen;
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

    i64 line_lo = i64_min(ln0, ln1);
    i64 line_hi = i64_max(ln0, ln1);
    if (line_lo == line_hi) {
        if (tab->v3_ext) {
            ((NoteTabV3Ext *)tab->v3_ext)->mc.count = 0;
        }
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
        NoteSubCursor sc = {0};
        sc.anc = rev ? ohi : olo;
        sc.cur = rev ? olo : ohi;
        sc.has_sel = (sc.cur != sc.anc) ? 1 : 0;
        ext->mc.curs[ext->mc.count++] = sc;
    }
    ext->mc.mc_edit_gen = d->edit_gen;
    note_mc_normalize(tab);
}

/* ---- Multi-Cursor Edit & Navigation Helpers (called by app/note_views.c) ---- */

static b32 note_mc_split_smart_lines(Str text, i32 expected, Str *out_parts) {
    if (expected <= 1 || !text.data || text.len <= 0) return 0;
    i32 count = 0;
    isize start = 0;
    b32 any_nonempty = 0;
    for (isize i = 0; i <= text.len; ++i) {
        if (i == text.len || text.data[i] == '\n') {
            if (count >= expected) return 0;
            isize end = i;
            if (end > start && text.data[end - 1] == '\r') {
                end--;
            }
            Str part = str_make(text.data + start, end - start);
            if (part.len > 0) any_nonempty = 1;
            out_parts[count++] = part;
            start = i + 1;
        }
    }
    return (count == expected && any_nonempty) ? 1 : 0;
}

static void note_mc_finish_edits(NoteTab *tab, NoteMcSlot *slots,
                                 const i64 *local_pos, const i64 *deltas, i32 total) {
    i64 shift = 0;
    for (i32 i = 0; i < total; ++i) {
        i64 pos = local_pos[i] + shift;
        slots[i].cur = pos;
        slots[i].anc = pos;
        slots[i].has_sel = 0;
        shift += deltas[i];
    }
    note_mc_write_back(tab, slots, total);
}

static b32 note_mc_insert_text(NoteApp *app, NoteTab *tab, Str text, f64 now_sec) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    if (note_mc_count(tab) <= 1) {
        return doc_insert_text(&tab->doc, text, now_sec, 1);
    }

    note_mc_normalize(tab);
    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *local_pos = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    Str *parts = arena_push_raw(scratch.arena, Str, NOTE_MC_TOTAL_MAX);

    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    note_mc_sort_asc(slots, total);
    b32 smart = note_mc_split_smart_lines(text, total, parts);

    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 i = total - 1; i >= 0; --i) {
        Str piece = smart ? parts[i] : text;
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        i64 before_b = d->total_bytes;
        d->sel_anchor = lo;
        d->cursor = hi;
        d->has_sel = (hi > lo) ? 1 : 0;
        if (piece.len > 0 || d->has_sel) {
            if (doc_insert_text(d, piece, now_sec, 0)) {
                any_edit = 1;
            }
        }
        local_pos[i] = d->cursor;
        deltas[i] = d->total_bytes - before_b;
    }
    note_undo_end_group(d);

    note_mc_finish_edits(tab, slots, local_pos, deltas, total);
    scratch_end(scratch);
    note_mc_normalize(tab);
    return any_edit;
}

static b32 note_mc_delete_common(NoteTab *tab, b32 is_backspace, f64 now_sec) {
    if (!tab || tab->is_diff) return 0;
    if (note_mc_count(tab) <= 1) {
        return is_backspace
            ? doc_backspace(&tab->doc, 0, 0, now_sec)
            : doc_delete(&tab->doc, 0, now_sec);
    }

    note_mc_normalize(tab);
    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i64 *local_pos = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);
    i64 *deltas = arena_push_raw(scratch.arena, i64, NOTE_MC_TOTAL_MAX);

    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    note_mc_sort_asc(slots, total);

    b32 any_edit = 0;
    note_undo_begin_group(d);
    for (i32 i = total - 1; i >= 0; --i) {
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        i64 before_b = d->total_bytes;
        i64 del_lo = lo;
        i64 del_hi = hi;

        if (hi <= lo) {
            if (is_backspace) {
                i64 target = doc_step_left(d, lo);
                if (i > 0) {
                    i64 prev_hi = note_mc_slot_hi(slots[i - 1]);
                    if (target < prev_hi) target = prev_hi;
                }
                del_lo = target;
            } else {
                i64 target = doc_step_right(d, lo);
                if (i + 1 < total) {
                    i64 next_lo = note_mc_slot_lo(slots[i + 1]);
                    if (target > next_lo) target = next_lo;
                }
                del_hi = target;
            }
        }

        if (del_hi > del_lo) {
            d->sel_anchor = del_lo;
            d->cursor = del_hi;
            d->has_sel = 1;
            b32 ok = is_backspace
                ? doc_backspace(d, 0, 0, now_sec)
                : doc_delete(d, 0, now_sec);
            if (ok) any_edit = 1;
        } else {
            d->cursor = lo;
            d->sel_anchor = lo;
            d->has_sel = 0;
        }

        local_pos[i] = d->cursor;
        deltas[i] = d->total_bytes - before_b;
    }
    note_undo_end_group(d);

    note_mc_finish_edits(tab, slots, local_pos, deltas, total);
    scratch_end(scratch);
    note_mc_normalize(tab);
    return any_edit;
}

static b32 note_mc_backspace(NoteApp *app, NoteTab *tab, f64 now_sec) {
    (void)app;
    return note_mc_delete_common(tab, 1, now_sec);
}

static b32 note_mc_delete(NoteApp *app, NoteTab *tab, f64 now_sec) {
    (void)app;
    return note_mc_delete_common(tab, 0, now_sec);
}

static void note_mc_move_slot(const NoteDoc *d, NoteMcSlot *s, i32 move_kind, b32 extend) {
    i64 lo = note_mc_slot_lo(*s);
    i64 hi = note_mc_slot_hi(*s);
    i64 target = s->cur;
    if (move_kind == NOTE_MC_MOVE_LEFT) {
        target = (!extend && s->has_sel) ? lo : doc_step_left(d, s->cur);
    } else if (move_kind == NOTE_MC_MOVE_RIGHT) {
        target = (!extend && s->has_sel) ? hi : doc_step_right(d, s->cur);
    } else if (move_kind == NOTE_MC_MOVE_HOME) {
        i64 ls = 0;
        i64 le = 0;
        doc_line_bounds(d, doc_line_from_offset(d, s->cur), &ls, &le, 0);
        i64 ind = ls;
        i64 lim = i64_min(le, ls + (i64)NOTE_LINE_READ_CAP);
        while (ind < lim) {
            u8 c = doc_byte_at(d, ind);
            if (c != ' ' && c != '\t') break;
            ind++;
        }
        target = (s->cur != ind && ind < le) ? ind : ls;
    } else if (move_kind == NOTE_MC_MOVE_END) {
        i64 le = 0;
        doc_line_bounds(d, doc_line_from_offset(d, s->cur), 0, &le, 0);
        target = le;
    }

    target = i64_clamp(0, target, d->total_bytes);
    if (extend) {
        if (!s->has_sel) {
            s->anc = s->cur;
            s->has_sel = 1;
        }
        s->cur = target;
        if (s->cur == s->anc) s->has_sel = 0;
    } else {
        s->cur = target;
        s->anc = target;
        s->has_sel = 0;
    }
}

static void note_mc_move(NoteTab *tab, i32 move_kind, b32 extend) {
    if (!tab || tab->is_diff) return;
    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    for (i32 i = 0; i < total; ++i) {
        note_mc_move_slot(d, &slots[i], move_kind, extend);
    }
    note_mc_write_back(tab, slots, total);
    scratch_end(scratch);
    note_mc_normalize(tab);
}

static void note_mc_copy(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || tab->is_diff) return;
    NoteDoc *d = &tab->doc;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteMcSlot *slots = arena_push_raw(scratch.arena, NoteMcSlot, NOTE_MC_TOTAL_MAX);
    i32 total = note_mc_collect(tab, slots, NOTE_MC_TOTAL_MAX);
    note_mc_sort_asc(slots, total);

    b32 any_sel = 0;
    i64 out_cap = 0;
    for (i32 i = 0; i < total; ++i) {
        i64 span = note_mc_slot_hi(slots[i]) - note_mc_slot_lo(slots[i]);
        if (span > 0) any_sel = 1;
        if (out_cap > (i64)NOTE_MC_COPY_MAX_LEN - span - 1) {
            scratch_end(scratch);
            return;
        }
        out_cap += span + ((i > 0) ? 1 : 0);
    }
    if (!any_sel || out_cap <= 0) {
        scratch_end(scratch);
        return;
    }

    u8 *buf = (u8 *)os_mem_alloc((usize)(out_cap + 1));
    if (!buf) {
        scratch_end(scratch);
        return;
    }

    i64 pos = 0;
    for (i32 i = 0; i < total; ++i) {
        if (i > 0) buf[pos++] = '\n';
        i64 lo = note_mc_slot_lo(slots[i]);
        i64 hi = note_mc_slot_hi(slots[i]);
        i64 span = hi - lo;
        if (span > 0) {
            i64 got = doc_read_bytes(d, lo, buf + pos, span);
            pos += got;
        }
    }
    buf[pos] = 0;
    os_clipboard_set(str_make(buf, (isize)pos));
    os_mem_free(buf);
    scratch_end(scratch);
}
