#pragma once

/*
 * app/test_oracle.h — SQLite-Style Differential Oracles for NoteDesk Core (Pure C11).
 *
 * Included by app/test_core.c. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 * - Oracle 1: Piece-table / line-cache / undo-redo / dirty / overlay differential fuzzing
 *             across 3 small seeds (250 ops each) + 1 large lazily-indexed mmap VFS seed.
 * - Oracle 2: Diff engine reconstruction, changes-only fold toggling & UTF-8 intra-line spans.
 */

#include "app/note_diff.h"

/* ---- Deterministic xorshift64 PRNG ---- */

static u64 oracle_rng_next(u64 *state) {
    u64 x = *state;
    if (x == 0ull) x = 0x9E3779B97F4A7C15ull;
    x ^= x << 13u;
    x ^= x >> 7u;
    x ^= x << 17u;
    *state = x;
    return x;
}

static i64 oracle_rng_range(u64 *state, i64 lo, i64 hi) {
    if (hi <= lo) return lo;
    return lo + (i64)(oracle_rng_next(state) % (u64)(hi - lo + 1));
}

/* ---- Piece-Table / Line-Cache / Undo / Dirty / Overlay Reference Model ---- */

typedef struct {
    u8   *buf;
    isize len;
} OracleSnap;

typedef struct {
    i64 s;
    i64 e;
    b32 whole_line;
} OracleOvl;

typedef struct {
    u8         *buf;
    isize       len;
    isize       cap;
    i64        *lines;
    isize       line_cnt;
    isize       line_cap;
    u8         *saved_buf;
    isize       saved_len;
    NoteEol     saved_eol;
    OracleSnap *snaps;
    i32         snap_cnt;
    i32         snap_cur;
    i32         snap_cap;
    i32         saved_cur;
    OracleOvl   ovls[8];
    i32         ovl_cnt;
} OracleRef;

static b32 oracle_ref_reserve(OracleRef *r, isize need) {
    if (need <= r->cap) return 1;
    isize ncap = r->cap > 0 ? r->cap : 256;
    while (ncap < need) ncap *= 2;
    u8 *nb = (u8 *)os_mem_realloc(r->buf, (usize)ncap);
    if (!nb) return 0;
    r->buf = nb;
    r->cap = ncap;
    return 1;
}

static b32 oracle_ref_rebuild_lines(OracleRef *r) {
    isize cnt = 1;
    for (isize i = 0; i < r->len; ++i) {
        u8 c = r->buf[i];
        if (c == '\n') cnt++;
        else if (c == '\r' && (i + 1 >= r->len || r->buf[i + 1] != '\n')) cnt++;
    }
    if (cnt > r->line_cap) {
        isize ncap = r->line_cap > 0 ? r->line_cap : 64;
        while (ncap < cnt) ncap *= 2;
        i64 *nl = (i64 *)os_mem_realloc(r->lines, (usize)ncap * sizeof(i64));
        if (!nl) return 0;
        r->lines = nl;
        r->line_cap = ncap;
    }
    isize k = 0;
    r->lines[k++] = 0;
    for (isize i = 0; i < r->len; ++i) {
        u8 c = r->buf[i];
        if (c == '\n') r->lines[k++] = (i64)(i + 1);
        else if (c == '\r' && (i + 1 >= r->len || r->buf[i + 1] != '\n')) r->lines[k++] = (i64)(i + 1);
    }
    r->line_cnt = k;
    return 1;
}

static void oracle_ref_line_bounds(const OracleRef *r, i64 line_idx,
                                   i64 *out_s, i64 *out_e, i64 *out_nx) {
    i64 li = i64_clamp(0, line_idx, (i64)r->line_cnt - 1);
    i64 s = r->lines[li];
    i64 nx = (li + 1 < (i64)r->line_cnt) ? r->lines[li + 1] : (i64)r->len;
    i64 e = nx;
    if (li + 1 < (i64)r->line_cnt && e > s) {
        if (r->buf[e - 1] == '\n') {
            e--;
            if (e > s && r->buf[e - 1] == '\r') e--;
        } else if (r->buf[e - 1] == '\r') {
            e--;
        }
    }
    *out_s = s;
    *out_e = e;
    *out_nx = nx;
}

static i64 oracle_ref_line_from_off(const OracleRef *r, i64 off) {
    if (off <= 0 || r->line_cnt <= 1) return 0;
    if (off >= (i64)r->len) return (i64)r->line_cnt - 1;
    isize lo = 0;
    isize hi = r->line_cnt - 1;
    while (lo < hi) {
        isize mid = lo + (hi - lo + 1) / 2;
        if (r->lines[mid] <= off) lo = mid;
        else hi = mid - 1;
    }
    return (i64)lo;
}

static void oracle_ref_clear_snaps(OracleRef *r) {
    for (i32 i = 0; i < r->snap_cnt; ++i) os_mem_free(r->snaps[i].buf);
    r->snap_cnt = 0;
    r->snap_cur = 0;
    r->saved_cur = IDX_NONE;
}

static void oracle_ref_free(OracleRef *r) {
    if (!r) return;
    oracle_ref_clear_snaps(r);
    os_mem_free(r->snaps);
    os_mem_free(r->buf);
    os_mem_free(r->lines);
    os_mem_free(r->saved_buf);
    mem_zero(r, sizeof(*r));
}

static b32 oracle_ref_push_snap(OracleRef *r) {
    for (i32 i = r->snap_cur + 1; i < r->snap_cnt; ++i) os_mem_free(r->snaps[i].buf);
    if (r->snap_cnt > 0) r->snap_cnt = r->snap_cur + 1;
    if (r->saved_cur >= r->snap_cnt) r->saved_cur = IDX_NONE;
    if (r->snap_cnt >= r->snap_cap) {
        i32 ncap = r->snap_cap > 0 ? (r->snap_cap * 2) : 64;
        OracleSnap *ns = (OracleSnap *)os_mem_realloc(r->snaps, (usize)ncap * sizeof(OracleSnap));
        if (!ns) return 0;
        r->snaps = ns;
        r->snap_cap = ncap;
    }
    u8 *copy = 0;
    if (r->len > 0) {
        copy = (u8 *)os_mem_alloc((usize)r->len);
        if (!copy) return 0;
        mem_copy(copy, r->buf, (usize)r->len);
    }
    r->snaps[r->snap_cnt].buf = copy;
    r->snaps[r->snap_cnt].len = r->len;
    r->snap_cur = r->snap_cnt;
    r->snap_cnt++;
    return 1;
}

static b32 oracle_ref_mark_saved(OracleRef *r, NoteEol eol) {
    os_mem_free(r->saved_buf);
    r->saved_buf = 0;
    r->saved_len = r->len;
    r->saved_eol = eol;
    r->saved_cur = r->snap_cur;
    if (r->len > 0) {
        r->saved_buf = (u8 *)os_mem_alloc((usize)r->len);
        if (!r->saved_buf) return 0;
        mem_copy(r->saved_buf, r->buf, (usize)r->len);
    }
    return 1;
}

static b32 oracle_ref_replace_ex(OracleRef *r, i64 off, i64 del_len, const u8 *ins, i64 ins_len,
                                 b32 rebuild_lines) {
    off = i64_clamp(0, off, (i64)r->len);
    del_len = i64_clamp(0, del_len, (i64)r->len - off);
    isize new_len = r->len - (isize)del_len + (isize)ins_len;
    if (!oracle_ref_reserve(r, new_len)) return 0;
    isize tail = r->len - (isize)(off + del_len);
    if (tail > 0 && del_len != ins_len) {
        mem_move(r->buf + off + ins_len, r->buf + off + del_len, (usize)tail);
    }
    if (ins_len > 0 && ins) mem_copy(r->buf + off, ins, (usize)ins_len);
    r->len = new_len;
    return rebuild_lines ? oracle_ref_rebuild_lines(r) : 1;
}

static b32 oracle_ref_replace(OracleRef *r, i64 off, i64 del_len, const u8 *ins, i64 ins_len) {
    return oracle_ref_replace_ex(r, off, del_len, ins, ins_len, 1);
}

static void oracle_ovl_sync_from_app(OracleRef *r, const NoteApp *app) {
    r->ovl_cnt = 0;
    if (!app || !app->overlays) return;
    for (i32 i = 0; i < app->overlay_count && r->ovl_cnt < 8; ++i) {
        r->ovls[r->ovl_cnt].s = app->overlays[i].start_off;
        r->ovls[r->ovl_cnt].e = app->overlays[i].end_off;
        r->ovls[r->ovl_cnt].whole_line =
            (app->overlays[i].col_start == 0 && app->overlays[i].col_end == 0) ? 1 : 0;
        r->ovl_cnt++;
    }
}

static void oracle_ovl_sync_lines(OracleRef *r) {
    for (i32 i = 0; i < r->ovl_cnt; ++i) {
        OracleOvl *ov = &r->ovls[i];
        ov->s = i64_clamp(0, ov->s, (i64)r->len);
        ov->e = i64_clamp(ov->s, ov->e, (i64)r->len);
        i64 ln = oracle_ref_line_from_off(r, ov->s);
        i64 ls = 0;
        i64 le = 0;
        i64 nx = 0;
        oracle_ref_line_bounds(r, ln, &ls, &le, &nx);
        if (ov->whole_line) {
            ov->s = ls;
            ov->e = le;
        } else {
            i64 c0 = ov->s - ls;
            i64 c1 = i64_max(c0, i64_min(ov->e, le) - ls);
            if (c0 == 0 && c1 == 0) ov->whole_line = 1;
        }
    }
}

static void oracle_ovl_apply_edit(OracleRef *r, i64 off, i64 del_len, i64 ins_len) {
    i64 del_end = off + del_len;
    i64 delta = ins_len - del_len;
    for (i32 i = r->ovl_cnt - 1; i >= 0; --i) {
        OracleOvl *ov = &r->ovls[i];
        if (ov->e < off) continue;
        b32 swallowed = (del_len > 0 && off <= ov->s && del_end >= ov->e &&
                         (ov->e > ov->s || off < ov->s || del_end > ov->e));
        if (swallowed) {
            for (i32 j = i; j + 1 < r->ovl_cnt; ++j) r->ovls[j] = r->ovls[j + 1];
            r->ovl_cnt--;
            continue;
        }
        if (del_end <= ov->s) ov->s += delta;
        else if (off < ov->s) ov->s = off + ins_len;
        if (del_end < ov->e || (del_end == ov->e && (del_len > 0 || off <= ov->s))) ov->e += delta;
        else if (off < ov->e) ov->e = off + ins_len;
        if (ov->e < ov->s) ov->e = ov->s;
    }
    oracle_ovl_sync_lines(r);
}

static void oracle_ovl_apply_swap(OracleRef *r, i64 a_s, i64 a_e, i64 b_s, i64 b_e) {
    i64 a_sh = (b_e - b_s) + (b_s - a_e);
    i64 b_sh = -((a_e - a_s) + (b_s - a_e));
    for (i32 i = 0; i < r->ovl_cnt; ++i) {
        OracleOvl *ov = &r->ovls[i];
        if (ov->s >= a_s && ov->e <= a_e) {
            ov->s += a_sh;
            ov->e += a_sh;
        } else if (ov->s >= b_s && ov->e <= b_e) {
            ov->s += b_sh;
            ov->e += b_sh;
        } else if (ov->s < b_e && ov->e > a_s) {
            i64 sn = ov->s;
            if (sn >= a_s && sn <= a_e) sn += a_sh;
            else if (sn >= b_s && sn <= b_e) sn += b_sh;
            i64 span = ov->e - ov->s;
            ov->s = sn;
            ov->e = sn + i64_max(0, span);
        }
    }
    oracle_ovl_sync_lines(r);
}

static void oracle_seed_overlays(NoteApp *app, NoteTab *tab, OracleRef *r, u64 *rng) {
    (void)tab;
    note_overlays_clear(app);
    r->ovl_cnt = 0;
    if (r->len < 8 || r->line_cnt <= 0 || !app->overlays) return;
    i32 want = 3;
    for (i32 i = 0; i < want && app->overlay_count < NOTE_MAX_OVERLAYS; ++i) {
        i64 ln = oracle_rng_range(rng, 0, (i64)r->line_cnt - 1);
        i64 ls = 0;
        i64 le = 0;
        i64 nx = 0;
        oracle_ref_line_bounds(r, ln, &ls, &le, &nx);
        if (le - ls < 2) continue;
        i64 c0 = oracle_rng_range(rng, 0, le - ls - 2);
        i64 c1 = oracle_rng_range(rng, c0 + 1, le - ls);
        NoteOverlay *ov = &app->overlays[app->overlay_count++];
        mem_zero(ov, sizeof(*ov));
        ov->tab = tab_h_from_idx0(app->active_tab);
        ov->line = ln;
        ov->col_start = (i32)c0;
        ov->col_end = (i32)c1;
        ov->kind = (NoteOverlayKind)(i % 4);
        cstr_copy_cstr(ov->label, (isize)sizeof(ov->label), "ora");
        note_overlays_sync_offsets(app, ov);
        r->ovls[r->ovl_cnt].s = ov->start_off;
        r->ovls[r->ovl_cnt].e = ov->end_off;
        r->ovls[r->ovl_cnt].whole_line = 0;
        r->ovl_cnt++;
    }
    if (app->overlay_count > 0) app->overlay_cur = overlay_h_from_idx0(0);
}

static b32 oracle_verify_state(const OracleRef *r, const NoteApp *app, const NoteDoc *d,
                               u64 *rng, b32 check_full, b32 check_ovl_exact) {
    if (d->total_bytes != (i64)r->len) return 0;
    i64 piece_sum = 0;
    for (i32 i = 0; i < d->piece_count; ++i) {
        if (d->pieces[i].len <= 0 || d->pieces[i].off < 0) return 0;
        piece_sum += d->pieces[i].len;
    }
    if (piece_sum != d->total_bytes) return 0;

    if (check_full && r->len > 0) {
        u8 *tmp = (u8 *)os_mem_alloc((usize)r->len);
        if (!tmp) return 0;
        i64 got = doc_read_bytes(d, 0, tmp, (i64)r->len);
        b32 eq = (got == (i64)r->len) && mem_eq(tmp, r->buf, (usize)r->len);
        os_mem_free(tmp);
        if (!eq) return 0;
    }

    if (d->fully_indexed && check_full) {
        if (doc_total_lines(d) != (i64)r->line_cnt) return 0;
        for (i32 q = 0; q < 10; ++q) {
            i64 li = (q == 0) ? 0
                     : ((q == 1) ? ((i64)r->line_cnt - 1)
                                 : oracle_rng_range(rng, 0, (i64)r->line_cnt - 1));
            i64 rs = 0;
            i64 re = 0;
            i64 rnx = 0;
            oracle_ref_line_bounds(r, li, &rs, &re, &rnx);
            if (doc_offset_from_line(d, li) != rs) return 0;
            i64 ds = 0;
            i64 de = 0;
            i64 dnx = 0;
            doc_line_bounds(d, li, &ds, &de, &dnx);
            if (ds != rs || de != re || dnx != rnx) return 0;
            if (doc_line_from_offset(d, rs) != li) return 0;
            if (doc_line_from_offset(d, re) != li) return 0;
            if (re + 1 < rnx && doc_line_from_offset(d, re + 1) != li) return 0;
        }
        i64 roff = (r->len > 0) ? oracle_rng_range(rng, 0, (i64)r->len) : 0;
        if (doc_line_from_offset(d, roff) != oracle_ref_line_from_off(r, roff)) return 0;
    }

    if (d->has_clean_hash && r->len <= (isize)NOTE_CLEAN_HASH_MAX_BYTES) {
        b32 ref_dirty = (d->eol != r->saved_eol || r->len != r->saved_len ||
                         (r->len > 0 && !mem_eq(r->buf, r->saved_buf, (usize)r->len))) ? 1 : 0;
        if ((d->dirty ? 1 : 0) != ref_dirty) return 0;
    }

    if (app) {
        for (i32 i = 0; i < app->overlay_count; ++i) {
            const NoteOverlay *ov = &app->overlays[i];
            if (ov->start_off < 0 || ov->end_off < ov->start_off || ov->end_off > d->total_bytes) {
                return 0;
            }
            if (ov->col_start < 0 || ov->col_end < ov->col_start) return 0;
        }
        if (check_ovl_exact) {
            if (app->overlay_count != r->ovl_cnt) return 0;
            for (i32 i = 0; i < r->ovl_cnt; ++i) {
                if (app->overlays[i].start_off != r->ovls[i].s ||
                    app->overlays[i].end_off != r->ovls[i].e) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static b32 oracle_normalize_ref_eol(OracleRef *r, NoteEol eol, b32 *out_changed) {
    u8 eb[2];
    isize elen = (eol == NOTE_EOL_CRLF) ? 2 : 1;
    eb[0] = (eol == NOTE_EOL_LF) ? '\n' : '\r';
    eb[1] = '\n';
    u8 *dst = (u8 *)os_mem_alloc((usize)(r->len * 2 + 4));
    if (!dst) return 0;
    isize n = 0;
    b32 changed = 0;
    for (isize i = 0; i < r->len; ++i) {
        u8 c = r->buf[i];
        if (c == '\r' || c == '\n') {
            NoteEol orig = NOTE_EOL_LF;
            if (c == '\r') {
                if (i + 1 < r->len && r->buf[i + 1] == '\n') {
                    orig = NOTE_EOL_CRLF;
                    i++;
                } else {
                    orig = NOTE_EOL_CR;
                }
            }
            if (orig != eol) changed = 1;
            for (isize k = 0; k < elen; ++k) dst[n++] = eb[k];
        } else {
            dst[n++] = c;
        }
    }
    b32 ok = oracle_ref_replace(r, 0, (i64)r->len, dst, (i64)n);
    os_mem_free(dst);
    if (out_changed) *out_changed = changed;
    return ok;
}

static void oracle_run_small_seed(u64 seed, i32 ops, b32 *io_ok) {
    static const char *const kTokens[] = {
        "abc", "foo", "bar", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E",
        "\xF0\x9F\x9A\x80", "\r", "\n", "\r\n", "foo\r\nbar\r", "  \t"
    };
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    OracleRef *r = (OracleRef *)os_mem_calloc(1, sizeof(OracleRef));
    if (!app || !r) {
        os_mem_free(app);
        os_mem_free(r);
        *io_ok = 0;
        return;
    }
    note_app_init(app);
    NoteTab *tab = note_app_active_tab(app);
    NoteDoc *d = &tab->doc;
    const char *init_s = "foo one\r\nbar two\rthird\n\xE6\x97\xA5\xE6\x9C\xAC\n";
    doc_set_text_mem(d, str_from_cstr(init_s));
    if (!oracle_ref_replace(r, 0, 0, (const u8 *)init_s, (i64)cstr_len(init_s)) ||
        !oracle_ref_push_snap(r) || !oracle_ref_mark_saved(r, d->eol)) {
        *io_ok = 0;
    }

    u64 rng = seed;
    f64 now_t = 10.0;
    char err[ERR_CAP];
    oracle_seed_overlays(app, tab, r, &rng);

    for (i32 step = 0; step < ops && *io_ok; ++step) {
        now_t += 2.0;
        if (app->overlay_count == 0 && r->len >= 12 && (step % 15) == 0) {
            oracle_seed_overlays(app, tab, r, &rng);
        }
        i32 op = (i32)(oracle_rng_next(&rng) % 100u);
        b32 check_ovl = 1;

        if (op < 30) {
            /* Random insert — explicitly split existing \r\n boundaries when present */
            i64 pos = oracle_rng_range(&rng, 0, (i64)r->len);
            if ((op % 4) == 0 && r->len >= 2) {
                for (isize k = 0; k + 1 < r->len; ++k) {
                    if (r->buf[k] == '\r' && r->buf[k + 1] == '\n') {
                        pos = (i64)(k + 1);
                        break;
                    }
                }
            }
            Str tok = str_from_cstr(kTokens[oracle_rng_next(&rng) % countof(kTokens)]);
            doc_move_cursor(d, pos, 0);
            if (!doc_insert_text(d, tok, now_t, 0) ||
                !oracle_ref_replace(r, pos, 0, tok.data, (i64)tok.len) ||
                !oracle_ref_push_snap(r)) {
                *io_ok = 0;
            }
            oracle_ovl_apply_edit(r, pos, 0, (i64)tok.len);
        } else if (op < 44 && r->len > 0) {
            /* Random range delete via selection */
            i64 a = oracle_rng_range(&rng, 0, (i64)r->len - 1);
            i64 b = oracle_rng_range(&rng, a + 1, i64_min((i64)r->len, a + 16));
            doc_move_cursor(d, a, 0);
            doc_move_cursor(d, b, 1);
            if (!doc_delete(d, 0, now_t) ||
                !oracle_ref_replace(r, a, b - a, 0, 0) || !oracle_ref_push_snap(r)) {
                *io_ok = 0;
            }
            oracle_ovl_apply_edit(r, a, b - a, 0);
        } else if (op < 54 && r->len > 0) {
            /* Cursor backspace (single step left) */
            i64 pos = oracle_rng_range(&rng, 1, (i64)r->len);
            i64 prev = doc_step_left(d, pos);
            doc_move_cursor(d, pos, 0);
            if (prev < 0 || prev >= pos || !doc_backspace(d, 0, 0, now_t) ||
                !oracle_ref_replace(r, prev, pos - prev, 0, 0) || !oracle_ref_push_snap(r)) {
                *io_ok = 0;
            }
            oracle_ovl_apply_edit(r, prev, pos - prev, 0);
        } else if (op < 64 && r->line_cnt >= 2) {
            /* doc_move_lines up/down */
            i32 dir = (oracle_rng_next(&rng) & 1u) ? 1 : -1;
            i64 ln = (dir < 0) ? oracle_rng_range(&rng, 1, (i64)r->line_cnt - 1)
                               : oracle_rng_range(&rng, 0, (i64)r->line_cnt - 2);
            i64 ls = 0;
            i64 le = 0;
            i64 lnx = 0;
            oracle_ref_line_bounds(r, ln, &ls, &le, &lnx);
            i64 a_first = (dir < 0) ? (ln - 1) : ln;
            i64 b_first = (dir < 0) ? ln : (ln + 1);
            i64 as = 0;
            i64 ae = 0;
            i64 bs = 0;
            i64 be = 0;
            oracle_ref_line_bounds(r, a_first, &as, &ae, &lnx);
            oracle_ref_line_bounds(r, b_first, &bs, &be, &lnx);
            i64 span = be - as;
            u8 *sw = (u8 *)os_mem_alloc((usize)i64_max(1, span));
            if (sw && span > 0) {
                i64 al = ae - as;
                i64 sl = bs - ae;
                i64 bl = be - bs;
                if (bl > 0) mem_copy(sw, r->buf + bs, (usize)bl);
                if (sl > 0) mem_copy(sw + bl, r->buf + ae, (usize)sl);
                if (al > 0) mem_copy(sw + bl + sl, r->buf + as, (usize)al);
                doc_move_cursor(d, ls, 0);
                if (!doc_move_lines(d, dir, now_t) ||
                    !oracle_ref_replace(r, as, span, sw, span) || !oracle_ref_push_snap(r)) {
                    *io_ok = 0;
                }
                oracle_ovl_apply_swap(r, as, ae, bs, be);
            }
            os_mem_free(sw);
        } else if (op < 74 && r->len >= 6) {
            /* doc_move_range (move or copy) */
            i64 slo = oracle_rng_range(&rng, 0, (i64)r->len - 2);
            i64 shi = oracle_rng_range(&rng, slo + 1, i64_min((i64)r->len, slo + 8));
            b32 copy_only = (oracle_rng_next(&rng) & 1u) ? 1 : 0;
            i64 dst = oracle_rng_range(&rng, 0, (i64)r->len);
            if (!copy_only && dst >= slo && dst <= shi) dst = (slo > 0) ? 0 : (i64)r->len;
            if (copy_only || dst < slo || dst > shi) {
                i64 mlen = shi - slo;
                u8 *mv = (u8 *)os_mem_alloc((usize)mlen);
                if (mv) {
                    mem_copy(mv, r->buf + slo, (usize)mlen);
                    if (!doc_move_range(d, slo, shi, dst, copy_only, now_t)) {
                        *io_ok = 0;
                    } else if (copy_only) {
                        if (!oracle_ref_replace(r, dst, 0, mv, mlen) || !oracle_ref_push_snap(r)) {
                            *io_ok = 0;
                        }
                        oracle_ovl_apply_edit(r, dst, 0, mlen);
                    } else {
                        i64 nlo = (dst > shi) ? (dst - mlen) : dst;
                        if (!oracle_ref_replace(r, slo, mlen, 0, 0) ||
                            !oracle_ref_replace(r, nlo, 0, mv, mlen) || !oracle_ref_push_snap(r)) {
                            *io_ok = 0;
                        }
                        if (dst > shi) oracle_ovl_apply_swap(r, slo, shi, shi, dst);
                        else oracle_ovl_apply_swap(r, dst, slo, slo, shi);
                    }
                }
                os_mem_free(mv);
            }
        } else if (op < 80) {
            /* doc_replace_all */
            Str q = STR("foo");
            Str rep = STR("qux");
            i32 cnt = doc_replace_all(d, q, rep, 1, now_t);
            i32 ref_cnt = 0;
            u8 *nb = (u8 *)os_mem_alloc((usize)(r->len + 16));
            if (nb) {
                isize np = 0;
                isize i = 0;
                while (i < r->len) {
                    if (i + q.len <= r->len && mem_eq(r->buf + i, q.data, (usize)q.len)) {
                        mem_copy(nb + np, rep.data, (usize)rep.len);
                        np += rep.len;
                        i += q.len;
                        ref_cnt++;
                    } else {
                        nb[np++] = r->buf[i++];
                    }
                }
                if (cnt != ref_cnt) *io_ok = 0;
                if (ref_cnt > 0) {
                    if (!oracle_ref_replace(r, 0, (i64)r->len, nb, (i64)np) ||
                        !oracle_ref_push_snap(r)) {
                        *io_ok = 0;
                    }
                    r->ovl_cnt = 0;
                }
                os_mem_free(nb);
            }
            check_ovl = 0;
        } else if (op < 85) {
            /* doc_convert_eol */
            NoteEol neol = (NoteEol)((d->eol + 1) % NOTE_EOL_COUNT);
            b32 changed = 0;
            if (!doc_convert_eol(d, neol, now_t) || !oracle_normalize_ref_eol(r, neol, &changed)) {
                *io_ok = 0;
            }
            if (changed) {
                if (!oracle_ref_push_snap(r)) *io_ok = 0;
                r->ovl_cnt = 0;
            }
            check_ovl = 0;
        } else if (op < 92) {
            /* Undo */
            if (r->snap_cur > 0) {
                if (!note_doc_undo(d)) *io_ok = 0;
                r->snap_cur--;
                if (!oracle_ref_replace(r, 0, (i64)r->len, r->snaps[r->snap_cur].buf,
                                        (i64)r->snaps[r->snap_cur].len)) {
                    *io_ok = 0;
                }
            } else {
                if (note_doc_undo(d)) *io_ok = 0;
            }
            oracle_ovl_sync_from_app(r, app);
            check_ovl = 0;
        } else if (op < 97) {
            /* Redo */
            if (r->snap_cur + 1 < r->snap_cnt) {
                if (!note_doc_redo(d)) *io_ok = 0;
                r->snap_cur++;
                if (!oracle_ref_replace(r, 0, (i64)r->len, r->snaps[r->snap_cur].buf,
                                        (i64)r->snaps[r->snap_cur].len)) {
                    *io_ok = 0;
                }
            } else {
                if (note_doc_redo(d)) *io_ok = 0;
            }
            oracle_ovl_sync_from_app(r, app);
            check_ovl = 0;
        } else {
            /* Save file (normalizes EOLs & clears undo if EOL changed) */
            b32 eol_ch = 0;
            if (!doc_save_file(d, "/oracle/small.txt", err, ERR_CAP) ||
                !oracle_normalize_ref_eol(r, d->eol, &eol_ch)) {
                *io_ok = 0;
            }
            if (eol_ch) {
                oracle_ref_clear_snaps(r);
                if (!oracle_ref_push_snap(r)) *io_ok = 0;
                note_overlays_clear(app);
            }
            if (!oracle_ref_mark_saved(r, d->eol)) *io_ok = 0;
            oracle_ovl_sync_from_app(r, app);
            check_ovl = 0;
        }

        if (*io_ok && !oracle_verify_state(r, app, d, &rng, 1, check_ovl)) *io_ok = 0;
    }

    oracle_ref_free(r);
    os_mem_free(r);
    note_app_shutdown(app);
    os_mem_free(app);
    if (g_mock_open_maps != 0) *io_ok = 0;
    mock_vfs_reset();
}

static void oracle_run_lazy_mmap_seed(b32 *io_ok) {
    mock_vfs_reset();
    /* >4 MiB so doc_open_file enters genuine lazy chunk indexing (fully_indexed == 0) */
    const isize big_len = (isize)NOTE_SYNC_INDEX_LIMIT + 65536;
    u8 *init_buf = (u8 *)os_mem_alloc((usize)big_len);
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    OracleRef *r = (OracleRef *)os_mem_calloc(1, sizeof(OracleRef));
    if (!init_buf || !d || !r) {
        os_mem_free(init_buf);
        os_mem_free(d);
        os_mem_free(r);
        *io_ok = 0;
        return;
    }

    isize pos = 0;
    i32 ln = 0;
    while (pos < big_len) {
        isize rem = big_len - pos;
        isize body = isize_min(rem, 30);
        mem_set(init_buf + pos, (u8)('a' + (ln % 26)), (usize)body);
        pos += body;
        if (pos < big_len) {
            i32 em = ln % 3;
            if (em == 0) init_buf[pos++] = '\n';
            else if (em == 1 && pos + 1 < big_len) {
                init_buf[pos++] = '\r';
                init_buf[pos++] = '\n';
            } else {
                init_buf[pos++] = '\r';
            }
        }
        ln++;
    }
    if (!mock_vfs_put("/oracle/lazy.txt", init_buf, big_len)) *io_ok = 0;
    doc_init(d);
    char err[ERR_CAP];
    if (!doc_open_file(d, "/oracle/lazy.txt", err, ERR_CAP) || d->fully_indexed != 0) *io_ok = 0;
    if (!oracle_ref_replace_ex(r, 0, 0, init_buf, (i64)big_len, 0)) *io_ok = 0;
    os_mem_free(init_buf);

    u64 rng = 0x51A2B3C4D5E6F701ull;
    f64 now_t = 20.0;
    for (i32 step = 0; step < 36 && *io_ok; ++step) {
        now_t += 2.0;
        i32 mode = step % 6;
        if (mode == 0) {
            i64 off = oracle_rng_range(&rng, 0, (i64)r->len);
            Str ins = (step & 1) ? STR("XYZ\r\n") : STR("\xE6\x97\xA5\r");
            doc_move_cursor(d, off, 0);
            if (!doc_insert_text(d, ins, now_t, 0) ||
                !oracle_ref_replace_ex(r, off, 0, ins.data, (i64)ins.len, 0)) {
                *io_ok = 0;
            }
        } else if (mode == 1 && r->len > 16) {
            i64 off = oracle_rng_range(&rng, 0, (i64)r->len - 16);
            doc_move_cursor(d, off, 0);
            doc_move_cursor(d, off + 9, 1);
            if (!doc_delete(d, 0, now_t) || !oracle_ref_replace_ex(r, off, 9, 0, 0, 0)) *io_ok = 0;
        } else if (mode == 2) {
            (void)doc_index_step(d, NOTE_PIECE_CHUNK_BYTES);
        } else if (mode == 3) {
            /* Edit right at start & EOF */
            doc_move_cursor(d, 0, 0);
            if (!doc_insert_text(d, STR("H\n"), now_t, 0) ||
                !oracle_ref_replace_ex(r, 0, 0, (const u8 *)"H\n", 2, 0)) {
                *io_ok = 0;
            }
        } else if (mode == 4) {
            doc_move_cursor(d, d->total_bytes, 0);
            if (!doc_insert_text(d, STR("\r\nT"), now_t, 0) ||
                !oracle_ref_replace_ex(r, (i64)r->len, 0, (const u8 *)"\r\nT", 3, 0)) {
                *io_ok = 0;
            }
        } else {
            /* Undo then immediately redo -> ref unchanged */
            if (note_doc_can_undo(d)) {
                if (!note_doc_undo(d) || !note_doc_redo(d)) *io_ok = 0;
            }
        }
        b32 check_full = (step % 12 == 0) || (step == 35);
        if (check_full && d->fully_indexed && !oracle_ref_rebuild_lines(r)) *io_ok = 0;
        if (*io_ok && !oracle_verify_state(r, 0, d, &rng, check_full, 0)) *io_ok = 0;
    }

    i32 guard = 0;
    while (!d->fully_indexed && guard++ < 64) (void)doc_index_step(d, NOTE_PIECE_CHUNK_BYTES);
    if (!d->fully_indexed || !oracle_ref_rebuild_lines(r) ||
        !oracle_verify_state(r, 0, d, &rng, 1, 0)) *io_ok = 0;
    if (!doc_save_file(d, "/oracle/lazy_out.txt", err, ERR_CAP)) *io_ok = 0;

    doc_free(d);
    os_mem_free(d);
    oracle_ref_free(r);
    os_mem_free(r);
    if (g_mock_open_maps != 0) *io_ok = 0;
    mock_vfs_reset();
}

/* ---- Diff Engine Differential Oracle ---- */

static void oracle_diff_free_view(NoteDiffView *dv) {
    if (!dv) return;
    os_mem_free(dv->left.buf);
    os_mem_free(dv->left.line_offs);
    os_mem_free(dv->left.line_lens);
    os_mem_free(dv->left.line_hashes);
    os_mem_free(dv->right.buf);
    os_mem_free(dv->right.line_offs);
    os_mem_free(dv->right.line_lens);
    os_mem_free(dv->right.line_hashes);
    os_mem_free(dv->rows);
    os_mem_free(dv->hunks);
    os_mem_free(dv->vis);
    os_mem_free(dv->fold_expanded);
    os_mem_free(dv);
}

static b32 oracle_intra_spans_valid(Str s, const NoteDiffIntraSpan *sp, i32 n) {
    i32 prev = 0;
    for (i32 i = 0; i < n; ++i) {
        if (sp[i].start < prev || sp[i].start >= sp[i].end || sp[i].end > (i32)s.len) return 0;
        if ((s.data[sp[i].start] & UTF8_CONT_MASK) == UTF8_CONT_TAG) return 0;
        if (sp[i].end < (i32)s.len && (s.data[sp[i].end] & UTF8_CONT_MASK) == UTF8_CONT_TAG) return 0;
        prev = sp[i].end;
    }
    return 1;
}

static void oracle_build_diff_buf(u64 *rng, i32 nlines, b32 repeated, u8 **out_buf, isize *out_len) {
    static const char *const kVocab[] = {
        "alpha beta gamma", "repeated line", "  indented\tcode()",
        "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88",
        "rocket \xF0\x9F\x9A\x80 launch", "x = y + 1;", "", "unique_tok_"
    };
    isize cap = 256;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)cap);
    for (i32 i = 0; i < nlines && buf; ++i) {
        const char *base = repeated ? kVocab[oracle_rng_next(rng) % 2u]
                                    : kVocab[oracle_rng_next(rng) % countof(kVocab)];
        isize bl = cstr_len(base);
        isize need = len + bl + 16;
        if (need > cap) {
            while (cap < need) cap *= 2;
            u8 *nb = (u8 *)os_mem_realloc(buf, (usize)cap);
            if (!nb) {
                os_mem_free(buf);
                *out_buf = 0;
                *out_len = 0;
                return;
            }
            buf = nb;
        }
        if (bl > 0) mem_copy(buf + len, base, (usize)bl);
        len += bl;
        if (!repeated && (oracle_rng_next(rng) % 3u) == 0u) {
            buf[len++] = (u8)('0' + (oracle_rng_next(rng) % 10u));
        }
        buf[len++] = '\n';
    }
    *out_buf = buf;
    *out_len = len;
}

static void oracle_run_diff_tests(b32 *io_ok) {
    u64 rng = 0xD1FF024C1E55A9B3ull;
    NoteDiffIntraSpan l_sp[NOTE_DIFF_MAX_INTRA_SPANS];
    NoteDiffIntraSpan r_sp[NOTE_DIFF_MAX_INTRA_SPANS];

    for (i32 tc = 0; tc < 40 && *io_ok; ++tc) {
        NoteDiffView *dv = (NoteDiffView *)os_mem_calloc(1, sizeof(NoteDiffView));
        if (!dv) {
            *io_ok = 0;
            break;
        }
        i32 ln = (tc == 0) ? 0 : ((tc == 1) ? 0 : (i32)oracle_rng_range(&rng, 1, 50));
        i32 rn = (tc == 0) ? 0 : ((tc == 2) ? 0 : (i32)oracle_rng_range(&rng, 1, 50));
        b32 rep = (tc == 4 || tc == 5) ? 1 : 0;
        oracle_build_diff_buf(&rng, ln, rep, &dv->left.buf, &dv->left.len);
        if (tc == 3 && dv->left.len > 0) {
            dv->right.buf = (u8 *)os_mem_alloc((usize)dv->left.len);
            if (dv->right.buf) mem_copy(dv->right.buf, dv->left.buf, (usize)dv->left.len);
            dv->right.len = dv->left.len;
        } else {
            oracle_build_diff_buf(&rng, rn, rep, &dv->right.buf, &dv->right.len);
        }

        if (!note_diff_compute_buffers(dv)) {
            *io_ok = 0;
        } else {
            /* 1. Verify applying hunks reconstructs Right from Left identically */
            i32 lc = dv->left.line_count;
            i32 rc = dv->right.line_count;
            i32 cur_l = 0;
            i32 cur_r = 0;
            for (i32 hi = 0; hi < dv->hunk_count && *io_ok; ++hi) {
                const NoteDiffHunk *h = &dv->hunks[hi];
                if (h->left_start < cur_l || h->left_start + h->left_count > lc ||
                    h->right_start != cur_r + (h->left_start - cur_l) ||
                    h->right_start + h->right_count > rc) {
                    *io_ok = 0;
                    break;
                }
                while (cur_l < h->left_start) {
                    if (!str_eq(note_diff_side_line(&dv->left, cur_l),
                                note_diff_side_line(&dv->right, cur_r))) {
                        *io_ok = 0;
                        break;
                    }
                    cur_l++;
                    cur_r++;
                }
                cur_l += h->left_count;
                cur_r += h->right_count;
            }
            while (*io_ok && cur_l < lc) {
                if (cur_r >= rc || !str_eq(note_diff_side_line(&dv->left, cur_l),
                                           note_diff_side_line(&dv->right, cur_r))) {
                    *io_ok = 0;
                    break;
                }
                cur_l++;
                cur_r++;
            }
            if (cur_l != lc || cur_r != rc) *io_ok = 0;

            /* 2. Verify changes_only=1 + fold toggling + unified view */
            dv->changes_only = 1;
            note_diff_rebuild_vis(dv);
            i32 fcnt = dv->fold_count;
            for (i32 f = -1; f <= fcnt; ++f) note_diff_toggle_fold(dv, f);
            dv->unified = 1;
            note_diff_rebuild_vis(dv);
            for (i32 v = 0; v < dv->vis_count && *io_ok; ++v) {
                const NoteDiffVisRow *vr = &dv->vis[v];
                if (vr->is_hunk_hdr) {
                    if (diff_line_h_to_idx0(vr->left_line) > lc || diff_line_h_to_idx0(vr->right_line) > rc) *io_ok = 0;
                } else {
                    if (diff_line_h_to_idx0(vr->left_line) >= lc || diff_line_h_to_idx0(vr->right_line) >= rc) *io_ok = 0;
                }
            }

            /* 3. Verify intra-line spans on modified rows */
            for (i32 ri = 0; ri < dv->row_count && *io_ok; ++ri) {
                if (dv->rows[ri].kind != DIFF_ROW_MOD) continue;
                Str sl = note_diff_side_line(&dv->left, diff_line_h_to_idx0(dv->rows[ri].left_line));
                Str sr = note_diff_side_line(&dv->right, diff_line_h_to_idx0(dv->rows[ri].right_line));
                i32 nl = 0;
                i32 nr = 0;
                note_diff_compute_intraline(sl, sr, 0, l_sp, NOTE_DIFF_MAX_INTRA_SPANS, &nl,
                                            r_sp, NOTE_DIFF_MAX_INTRA_SPANS, &nr);
                if (!oracle_intra_spans_valid(sl, l_sp, nl) ||
                    !oracle_intra_spans_valid(sr, r_sp, nr)) {
                    *io_ok = 0;
                }
            }
        }
        oracle_diff_free_view(dv);
    }

    /* Dedicated UTF-8 multibyte shared-lead-byte intra-line boundary test */
    Str ul = STR("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xF0\x9F\x9A\x80");
    Str ur = STR("\xE6\x97\xA5\xE6\x9C\xAC\xE4\xBA\xBA\xF0\x9F\x9A\x81");
    i32 nl = 0;
    i32 nr = 0;
    note_diff_compute_intraline(ul, ur, 0, l_sp, NOTE_DIFF_MAX_INTRA_SPANS, &nl,
                                r_sp, NOTE_DIFF_MAX_INTRA_SPANS, &nr);
    if (!oracle_intra_spans_valid(ul, l_sp, nl) || !oracle_intra_spans_valid(ur, r_sp, nr)) {
        *io_ok = 0;
    }
}

static void run_oracle_tests(void) {
    static const u64 kSeeds[3] = {
        0x123456789ABCDEF1ull,
        0xCAFEBABEDEADBEEFull,
        0x0F1E2D3C4B5A6978ull
    };
    b32 pt_ok = 1;
    for (isize i = 0; i < countof(kSeeds); ++i) oracle_run_small_seed(kSeeds[i], 250, &pt_ok);
    CHECK(pt_ok);

    b32 lazy_ok = 1;
    oracle_run_lazy_mmap_seed(&lazy_ok);
    CHECK(lazy_ok);

    b32 diff_ok = 1;
    oracle_run_diff_tests(&diff_ok);
    CHECK(diff_ok);
}
