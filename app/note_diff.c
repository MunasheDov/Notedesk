/*
 * app/note_diff.c — High-Speed Patience + Myers Diff Engine, Intra-Line Highlighter & Hunk Merger.
 * Pure C11, zero libc/POSIX headers, zero recursion, Win64 -Wstack-usage=4096 safe.
 */

#define NOTE_DIFF_IMPL
#include "app/note_diff.h"
#include "app/note_ui.h"

enum {
    DIFF_INIT_ROW_CAP      = 256, DIFF_INIT_HUNK_CAP     = 64,   DIFF_INIT_VIS_CAP      = 256,
    DIFF_MYERS_MAX_D       = 512, DIFF_MYERS_MAX_SPAN    = 8192, DIFF_WIN_RAD           = 96,
    DIFF_HASH_LOAD_MULT    = 2,   DIFF_HASH_MIN_CAP      = 64,   DIFF_FOLD_MIN_HIDDEN   = 4,
    DIFF_INTRA_MAX_TOKENS  = 192, DIFF_SCROLL_CENTER_DIV = 3,    DIFF_DEFAULT_VIS_ROWS  = 24,
    DIFF_BOM_LEN           = 3,   DIFF_BOM_B0            = 0xEF, DIFF_BOM_B1            = 0xBB,
    DIFF_BOM_B2            = 0xBF, DIFF_EOL_BUF_CAP      = 4,    DIFF_INTRA_TOK_PAD     = 3,
    DIFF_OP_EQ             = 0,   DIFF_OP_DEL            = 1,    DIFF_OP_INS            = 2,
    DIFF_TOK_WS            = 1,   DIFF_TOK_WORD          = 2,    DIFF_TOK_PUNCT         = 3,
};

static const f32 DIFF_DEFAULT_SPLIT_RATIO = 0.5f;

/* ---- Core Helpers & Line Indexing ---- */

static inline b32 diff_is_hws(u8 c) { return c == ' ' || c == '\t'; }
static inline b32 diff_is_cont(u8 c) { return (c & UTF8_CONT_MASK) == UTF8_CONT_TAG; }
static inline i32 diff_trace_get(const i32 *tr, i32 d, i32 k) { return tr[(d * (d + 1)) / 2 + (k + d) / 2]; }
static inline b32 diff_side_ends_eol(const NoteDiffSide *s) {
    return (s->len > 0 && (s->buf[s->len - 1] == '\n' || s->buf[s->len - 1] == '\r')) ? 1 : 0;
}
static b32 diff_vec_grow(void **ptr, i32 *cap, i32 count, usize elem_sz, i32 init_cap) {
    if (count < *cap) return 1;
    i32 ncap = (*cap > 0) ? (*cap * 2) : init_cap;
    void *np = os_mem_realloc(*ptr, (usize)ncap * elem_sz);
    if (!np) return 0;
    *ptr = np;
    *cap = ncap;
    return 1;
}
static Str diff_path_basename(const char *path) {
    if (!path || !path[0]) return STR("Untitled");
    const char *sl = cstr_find_last_char(path, '/'), *bs = cstr_find_last_char(path, '\\');
    const char *sep = (bs && (!sl || bs > sl)) ? bs : sl;
    const char *base = sep ? (sep + 1) : path;
    return base[0] ? str_from_cstr(base) : str_from_cstr(path);
}
static void diff_side_free_idx(NoteDiffSide *s) {
    os_mem_free(s->line_offs);
    os_mem_free(s->line_lens);
    os_mem_free(s->line_hashes);
    s->line_offs = s->line_lens = 0;
    s->line_hashes = 0;
    s->line_count = 0;
}
static void diff_side_clear(NoteDiffSide *s) {
    if (!s) return;
    os_mem_free(s->buf);
    diff_side_free_idx(s);
    mem_zero(s, sizeof(*s));
    s->tab_idx = IDX_NONE;
}
static void diff_trim_hws(const u8 *p, i32 len, i32 *out_lo, i32 *out_hi) {
    i32 lo = 0, hi = len;
    while (lo < hi && diff_is_hws(p[lo])) lo++;
    while (hi > lo && diff_is_hws(p[hi - 1])) hi--;
    *out_lo = lo;
    *out_hi = hi;
}
static u64 diff_hash_line(const u8 *p, i32 len, b32 iws) {
    u64 h = FNV1A_64_OFFSET;
    i32 i = 0, hi = len;
    if (iws) diff_trim_hws(p, len, &i, &hi);
    while (i < hi) {
        u8 b = p[i];
        if (iws && diff_is_hws(b)) {
            while (i < hi && diff_is_hws(p[i])) i++;
            b = ' ';
        } else {
            i++;
        }
        h = (h ^ (u64)b) * FNV1A_64_PRIME;
    }
    return h;
}
static b32 diff_line_eq(const NoteDiffSide *a, i32 ai, const NoteDiffSide *b, i32 bi, b32 iws) {
    if (a->line_hashes[ai] != b->line_hashes[bi]) return 0;
    const u8 *pa = a->buf + a->line_offs[ai], *pb = b->buf + b->line_offs[bi];
    i32 la = a->line_lens[ai], lb = b->line_lens[bi];
    if (!iws) return (la == lb) && (la == 0 || mem_eq(pa, pb, (usize)la));
    i32 ia = 0, ea = 0, ib = 0, eb = 0;
    diff_trim_hws(pa, la, &ia, &ea);
    diff_trim_hws(pb, lb, &ib, &eb);
    while (ia < ea && ib < eb) {
        b32 wa = diff_is_hws(pa[ia]);
        if (wa != diff_is_hws(pb[ib])) return 0;
        if (wa) {
            while (ia < ea && diff_is_hws(pa[ia])) ia++;
            while (ib < eb && diff_is_hws(pb[ib])) ib++;
        } else if (pa[ia++] != pb[ib++]) {
            return 0;
        }
    }
    return (ia == ea && ib == eb) ? 1 : 0;
}
static isize diff_scan_line(const u8 *buf, isize len, isize pos, isize *out_end) {
    while (pos < len && buf[pos] != '\n' && buf[pos] != '\r') pos++;
    if (out_end) *out_end = pos;
    if (pos < len) pos += (buf[pos] == '\r' && pos + 1 < len && buf[pos + 1] == '\n') ? 2 : 1;
    return pos;
}
static b32 diff_side_index_lines(NoteDiffSide *s, b32 iws) {
    if (!s) return 0;
    diff_side_free_idx(s);
    if (s->kind == DIFF_SRC_NONE) s->is_binary = 0;
    isize samp = isize_min(s->len, (isize)NOTE_SAMPLE_BYTES);
    for (isize i = 0; i < samp && s->buf; ++i) {
        if (s->buf[i] == 0) {
            s->is_binary = 1;
            break;
        }
    }
    if (!s->buf || s->len <= 0) {
        s->line_offs = (i32 *)os_mem_calloc(1, sizeof(i32));
        return s->line_offs != 0;
    }
    i32 count = 0;
    for (isize pos = 0; pos < s->len; pos = diff_scan_line(s->buf, s->len, pos, 0)) count++;
    s->line_offs = (i32 *)os_mem_alloc((usize)(count + 1) * sizeof(i32));
    s->line_lens = (i32 *)os_mem_alloc((usize)count * sizeof(i32));
    s->line_hashes = (u64 *)os_mem_alloc((usize)count * sizeof(u64));
    if (!s->line_offs || !s->line_lens || !s->line_hashes) {
        diff_side_free_idx(s);
        return 0;
    }
    i32 idx = 0;
    for (isize pos = 0; pos < s->len && idx < count;) {
        isize start = pos, end = pos;
        pos = diff_scan_line(s->buf, s->len, pos, &end);
        s->line_offs[idx] = (i32)start;
        s->line_lens[idx] = (i32)(end - start);
        s->line_hashes[idx] = diff_hash_line(s->buf + start, s->line_lens[idx], iws);
        idx++;
    }
    s->line_offs[idx] = (i32)s->len;
    s->line_count = idx;
    return 1;
}

/* ---- Side Loaders ---- */

static b32 diff_read_disk(const char *path, u8 **out_buf, isize *out_len, b32 *out_trunc) {
    *out_buf = 0;
    *out_len = 0;
    *out_trunc = 0;
    if (!path || !path[0]) return 0;
    u8 *buf = 0;
    isize len = 0;
    b32 trunc = 0;
    if (!os_fs_read_file(path, (isize)NOTE_DIFF_MAX_FILE_BYTES, &buf, &len)) {
        i64 fsize = 0;
        b32 is_dir = 0;
        OS_FileMap fm = {0};
        if (!os_fs_stat(path, &fsize, 0, &is_dir) || is_dir || fsize <= (i64)NOTE_DIFF_MAX_FILE_BYTES ||
            !os_fs_mmap_ro(path, &fm) || !fm.data || fm.size <= 0) return 0;
        len = (isize)i64_min(fm.size, (i64)NOTE_DIFF_MAX_FILE_BYTES);
        buf = (u8 *)os_mem_alloc((usize)len);
        if (buf) mem_copy(buf, fm.data, (usize)len);
        os_fs_munmap(&fm);
        if (!buf) return 0;
        trunc = 1;
    }
    if (buf && len >= DIFF_BOM_LEN && buf[0] == DIFF_BOM_B0 && buf[1] == DIFF_BOM_B1 && buf[2] == DIFF_BOM_B2) {
        len -= DIFF_BOM_LEN;
        if (len > 0) mem_move(buf, buf + DIFF_BOM_LEN, (usize)len);
    }
    *out_buf = buf;
    *out_len = len;
    *out_trunc = trunc;
    return 1;
}
static b32 diff_side_load_tab(NoteApp *app, NoteDiffSide *s, i32 tab_idx) {
    if (!app || !s || tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    diff_side_clear(s);
    const NoteTab *t = &app->tabs[tab_idx];
    s->kind = DIFF_SRC_TAB;
    s->tab_idx = tab_idx;
    s->tab_edit_gen = t->doc.edit_gen;
    s->lang = t->lang;
    s->is_binary = t->doc.is_binary;
    cstr_copy_cstr(s->title, (isize)sizeof(s->title), t->display_title[0] ? t->display_title : "Untitled");
    cstr_copy_cstr(s->path, (isize)sizeof(s->path), t->path);
    s->truncated = (t->doc.total_bytes > (i64)NOTE_DIFF_MAX_FILE_BYTES) ? 1 : 0;
    isize want = (isize)i64_min(t->doc.total_bytes, (i64)NOTE_DIFF_MAX_FILE_BYTES);
    if (want > 0) {
        s->buf = (u8 *)os_mem_alloc((usize)want);
        if (!s->buf) return 0;
        s->len = (isize)doc_read_bytes(&t->doc, 0, s->buf, (i64)want);
    }
    return 1;
}
static b32 diff_side_load_disk(NoteDiffSide *s, NoteDiffSrcKind kind, i32 tab_idx,
                               const char *path, SynLang lang, b32 detect_lang) {
    u8 *buf = 0;
    isize len = 0;
    b32 trunc = 0;
    if (!diff_read_disk(path, &buf, &len, &trunc)) return 0;
    diff_side_clear(s);
    s->kind = kind;
    s->tab_idx = tab_idx;
    s->truncated = trunc;
    s->buf = buf;
    s->len = len;
    cstr_copy_cstr(s->path, (isize)sizeof(s->path), path);
    isize samp = isize_min(len, (isize)SYN_MAX_DETECT_BYTES);
    s->lang = detect_lang ? syn_detect_lang_by_path(str_from_cstr(path), str_make(buf, samp)) : lang;
    return 1;
}
static b32 diff_side_load_saved(NoteApp *app, NoteDiffSide *s, i32 tab_idx) {
    if (!app || !s || tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    const NoteTab *t = &app->tabs[tab_idx];
    if (!t->path[0] || !diff_side_load_disk(s, DIFF_SRC_SAVED, tab_idx, t->path, t->lang, 0)) return 0;
    cstr_fmt(s->title, (isize)sizeof(s->title), "%s (Saved)", t->display_title[0] ? t->display_title : "Untitled");
    return 1;
}
static b32 diff_side_load_file(NoteDiffSide *s, const char *path) {
    if (!s || !diff_side_load_disk(s, DIFF_SRC_FILE, IDX_NONE, path, SYN_LANG_PLAIN, 1)) return 0;
    cstr_copy(s->title, (isize)sizeof(s->title), diff_path_basename(path));
    return 1;
}
static b32 diff_side_load_clipboard(NoteDiffSide *s) {
    if (!s) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    Str clip = os_clipboard_get(sc.arena);
    diff_side_clear(s);
    s->kind = DIFF_SRC_CLIPBOARD;
    cstr_copy_cstr(s->title, (isize)sizeof(s->title), "Clipboard");
    s->truncated = (clip.len > (isize)NOTE_DIFF_MAX_FILE_BYTES) ? 1 : 0;
    isize want = isize_min(clip.len, (isize)NOTE_DIFF_MAX_FILE_BYTES);
    b32 ok = 1;
    if (want > 0 && clip.data) {
        s->buf = (u8 *)os_mem_alloc((usize)want);
        ok = s->buf != 0;
        if (ok) {
            mem_copy(s->buf, clip.data, (usize)want);
            s->len = want;
            s->lang = syn_detect_lang(str_make(s->buf, isize_min(want, (isize)SYN_MAX_DETECT_BYTES)));
        }
    }
    scratch_end(sc);
    return ok;
}

/* ---- Streaming Hunk-Grouping Emitter ---- */

typedef struct {
    NoteDiffView *dv;
    Arena        *conflict_arena;
    i32           del_start, del_cnt, ins_start, ins_cnt;
    b32           oom;
} DiffEmit;

static void diff_emit_row(DiffEmit *e, NoteDiffRowKind kind, i32 l, i32 r, i32 hi) {
    NoteDiffView *dv = e->dv;
    if (e->oom || !diff_vec_grow((void **)&dv->rows, &dv->row_cap, dv->row_count,
                                 sizeof(NoteDiffRow), DIFF_INIT_ROW_CAP)) {
        e->oom = 1;
        return;
    }
    NoteDiffRow row = { kind, l, r, hi };
    dv->rows[dv->row_count++] = row;
}
static void diff_emit_flush(DiffEmit *e, i32 cur_l, i32 cur_r) {
    if (e->oom || (e->del_cnt == 0 && e->ins_cnt == 0)) return;
    NoteDiffView *dv = e->dv;
    i32 hi = dv->hunk_count, first_row = dv->row_count;
    i32 ls = (e->del_cnt > 0) ? e->del_start : cur_l;
    i32 rs = (e->ins_cnt > 0) ? e->ins_start : cur_r;
    i32 nmod = 0;
    if (e->del_cnt > 0 && e->ins_cnt > 0 && e->del_cnt <= NOTE_DIFF_PAIR_MAX_SIDE && e->ins_cnt <= NOTE_DIFF_PAIR_MAX_SIDE) {
        ArenaTemp sc = scratch_begin(&e->conflict_arena, e->conflict_arena ? 1 : 0);
        NoteDiffRow *pr = arena_push_raw(sc.arena, NoteDiffRow, (isize)(e->del_cnt + e->ins_cnt));
        i32 pcnt = diff_pair_hunk_sim(sc.arena, dv, ls, e->del_cnt, rs, e->ins_cnt, hi, pr, &nmod);
        for (i32 k = 0; k < pcnt; ++k) diff_emit_row(e, pr[k].kind, pr[k].left_line, pr[k].right_line, hi);
        scratch_end(sc);
    } else {
        nmod = i32_min(e->del_cnt, e->ins_cnt);
        for (i32 k = 0; k < nmod; ++k) diff_emit_row(e, DIFF_ROW_MOD, ls + k, rs + k, hi);
        for (i32 k = nmod; k < e->del_cnt; ++k) diff_emit_row(e, DIFF_ROW_DEL, ls + k, IDX_NONE, hi);
        for (i32 k = nmod; k < e->ins_cnt; ++k) diff_emit_row(e, DIFF_ROW_INS, IDX_NONE, rs + k, hi);
    }
    if (!diff_vec_grow((void **)&dv->hunks, &dv->hunk_cap, dv->hunk_count, sizeof(NoteDiffHunk), DIFF_INIT_HUNK_CAP)) e->oom = 1;
    else {
        NoteDiffHunk h = { first_row, dv->row_count - first_row, ls, e->del_cnt, rs, e->ins_cnt, e->del_cnt > 0 ? 1 : 0, e->ins_cnt > 0 ? 1 : 0 };
        dv->hunks[dv->hunk_count++] = h;
    }
    dv->stat_removed += e->del_cnt;
    dv->stat_added += e->ins_cnt;
    dv->stat_modified += nmod;
    e->del_cnt = e->ins_cnt = 0;
}
static void diff_emit_eq(DiffEmit *e, i32 li, i32 ri) {
    diff_emit_flush(e, li, ri);
    diff_emit_row(e, DIFF_ROW_EQ, li, ri, IDX_NONE);
}
static void diff_emit_del(DiffEmit *e, i32 li) {
    if (e->del_cnt++ == 0) e->del_start = li;
}
static void diff_emit_ins(DiffEmit *e, i32 ri) {
    if (e->ins_cnt++ == 0) e->ins_start = ri;
}

/* ---- Bounded Myers O((N+M)D) + Linear Window Fallback ---- */

static b32 diff_try_myers(DiffEmit *e, i32 a0, i32 n, i32 b0, i32 m) {
    if (n + m > DIFF_MYERS_MAX_SPAN) return 0;
    NoteDiffView *dv = e->dv;
    i32 d_max = i32_min(DIFF_MYERS_MAX_D, n + m), found_d = IDX_NONE;
    ArenaTemp sc = scratch_begin(&e->conflict_arena, e->conflict_arena ? 1 : 0);
    i32 *v = arena_push_raw(sc.arena, i32, (isize)(2 * d_max + 1));
    i32 *tr = arena_push_raw(sc.arena, i32, ((isize)(d_max + 1) * (isize)(d_max + 2)) / 2);
    for (i32 d = 0; d <= d_max && found_d < 0; ++d) {
        i32 base = (d * (d + 1)) / 2;
        for (i32 k = -d; k <= d; k += 2) {
            i32 x = 0;
            if (d > 0) {
                b32 dn = (k == -d || (k != d && v[d_max + k - 1] < v[d_max + k + 1]));
                x = dn ? v[d_max + k + 1] : (v[d_max + k - 1] + 1);
            }
            i32 y = x - k;
            while (x < n && y < m && diff_line_eq(&dv->left, a0 + x, &dv->right, b0 + y, dv->ignore_ws)) {
                x++;
                y++;
            }
            v[d_max + k] = x;
            tr[base + (k + d) / 2] = x;
            if (x >= n && y >= m) {
                found_d = d;
                break;
            }
        }
    }
    if (found_d < 0) {
        scratch_end(sc);
        return 0;
    }
    u8 *ops = arena_push_raw(sc.arena, u8, (isize)(n + m));
    i32 op_cnt = 0, x = n, y = m;
    for (i32 d = found_d; d > 0; --d) {
        i32 k = x - y;
        b32 dn = (k == -d || (k != d && diff_trace_get(tr, d - 1, k - 1) < diff_trace_get(tr, d - 1, k + 1)));
        i32 pk = dn ? (k + 1) : (k - 1), px = diff_trace_get(tr, d - 1, pk), py = px - pk;
        while (x > px && y > py) {
            ops[op_cnt++] = DIFF_OP_EQ;
            x--;
            y--;
        }
        ops[op_cnt++] = (x == px) ? DIFF_OP_INS : DIFF_OP_DEL;
        if (x == px) y--;
        else x--;
    }
    while (x-- > 0 && y-- > 0) ops[op_cnt++] = DIFF_OP_EQ;
    i32 lx = a0, ry = b0;
    for (i32 i = op_cnt - 1; i >= 0; --i) {
        if (ops[i] == DIFF_OP_EQ) diff_emit_eq(e, lx++, ry++);
        else if (ops[i] == DIFF_OP_DEL) diff_emit_del(e, lx++);
        else diff_emit_ins(e, ry++);
    }
    scratch_end(sc);
    return 1;
}
static void diff_window_fallback(DiffEmit *e, i32 a0, i32 a1, i32 b0, i32 b1) {
    const NoteDiffSide *l = &e->dv->left, *r = &e->dv->right;
    b32 iws = e->dv->ignore_ws;
    i32 i = a0, j = b0;
    while (i < a1 && j < b1) {
        if (diff_line_eq(l, i, r, j, iws)) {
            diff_emit_eq(e, i++, j++);
            continue;
        }
        i32 sd = 0, si = 0;
        for (i32 d = 1; d <= DIFF_WIN_RAD && sd == 0 && si == 0; ++d) {
            if (i + d < a1 && diff_line_eq(l, i + d, r, j, iws)) sd = d;
            else if (j + d < b1 && diff_line_eq(l, i, r, j + d, iws)) si = d;
            else if (i + d < a1 && j + d < b1 && diff_line_eq(l, i + d, r, j + d, iws)) sd = si = d;
        }
        if (sd == 0 && si == 0) sd = si = 1;
        for (i32 k = 0; k < sd; ++k) diff_emit_del(e, i++);
        for (i32 k = 0; k < si; ++k) diff_emit_ins(e, j++);
    }
    while (i < a1) diff_emit_del(e, i++);
    while (j < b1) diff_emit_ins(e, j++);
}
static void diff_trim_common(const NoteDiffView *dv, i32 a0, i32 a1, i32 b0, i32 b1,
                             i32 *out_pre, i32 *out_suf) {
    i32 pre = 0, suf = 0;
    while (a0 + pre < a1 && b0 + pre < b1 &&
           diff_line_eq(&dv->left, a0 + pre, &dv->right, b0 + pre, dv->ignore_ws)) pre++;
    while (a0 + pre + suf < a1 && b0 + pre + suf < b1 &&
           diff_line_eq(&dv->left, a1 - 1 - suf, &dv->right, b1 - 1 - suf, dv->ignore_ws)) suf++;
    *out_pre = pre;
    *out_suf = suf;
}
static void diff_solve_gap(DiffEmit *e, i32 a0, i32 a1, i32 b0, i32 b1) {
    i32 pre = 0, suf = 0;
    diff_trim_common(e->dv, a0, a1, b0, b1, &pre, &suf);
    for (i32 k = 0; k < pre; ++k) diff_emit_eq(e, a0 + k, b0 + k);
    a0 += pre;
    b0 += pre;
    i32 am = a1 - suf, bm = b1 - suf;
    if (am == a0) {
        for (i32 j = b0; j < bm; ++j) diff_emit_ins(e, j);
    } else if (bm == b0) {
        for (i32 i = a0; i < am; ++i) diff_emit_del(e, i);
    } else if (!diff_try_myers(e, a0, am - a0, b0, bm - b0)) {
        diff_window_fallback(e, a0, am, b0, bm);
    }
    for (i32 k = 0; k < suf; ++k) diff_emit_eq(e, am + k, bm + k);
}

/* ---- Patience Unique-Line Anchor Splitting + LIS ---- */

typedef struct {
    u64 hash;
    i32 l_idx;
    u8  l_cnt, r_cnt, used, _pad;
} DiffPatSlot;
typedef struct { i32 l, r; } DiffAnchor;

static DiffPatSlot *diff_pat_find(DiffPatSlot *tab, usize mask, const NoteDiffSide *left,
                                  const NoteDiffSide *probe, i32 line_idx, b32 iws) {
    u64 h = probe->line_hashes[line_idx];
    for (usize idx = (usize)h & mask;; idx = (idx + 1) & mask) {
        DiffPatSlot *sl = &tab[idx];
        if (!sl->used || (sl->hash == h && diff_line_eq(left, sl->l_idx, probe, line_idx, iws))) return sl;
    }
}
static i32 diff_find_patience_anchors(const NoteDiffView *dv, Arena *out_a,
                                      i32 a0, i32 a1, i32 b0, i32 b1, DiffAnchor **out_anc) {
    *out_anc = 0;
    i32 an = a1 - a0, bn = b1 - b0;
    if (an <= 0 || bn <= 0) return 0;
    usize need = (usize)(an + bn) * (usize)DIFF_HASH_LOAD_MULT, cap = DIFF_HASH_MIN_CAP;
    while (cap < need && cap <= (usize)ISIZE_MAX / 2) cap <<= 1;
    usize mask = cap - 1;
    ArenaTemp sc = scratch_begin(&out_a, 1);
    DiffPatSlot *tab = arena_push(sc.arena, DiffPatSlot, (isize)cap);
    i32 *uniq_r = arena_push_raw(sc.arena, i32, (isize)an);
    for (i32 k = 0; k < an; ++k) uniq_r[k] = IDX_NONE;
    b32 iws = dv->ignore_ws;
    for (i32 i = a0; i < a1; ++i) {
        DiffPatSlot *sl = diff_pat_find(tab, mask, &dv->left, &dv->left, i, iws);
        if (!sl->used) {
            sl->used = 1;
            sl->hash = dv->left.line_hashes[i];
            sl->l_idx = i;
            sl->l_cnt = 1;
        } else if (sl->l_cnt < 2) {
            sl->l_cnt++;
        }
    }
    for (i32 j = b0; j < b1; ++j) {
        DiffPatSlot *sl = diff_pat_find(tab, mask, &dv->left, &dv->right, j, iws);
        if (sl->used && sl->l_cnt == 1) {
            uniq_r[sl->l_idx - a0] = (sl->r_cnt == 0) ? j : IDX_NONE;
            if (sl->r_cnt < 2) sl->r_cnt++;
        }
    }
    DiffAnchor *pairs = arena_push_raw(sc.arena, DiffAnchor, (isize)i32_min(an, bn));
    i32 u_cnt = 0;
    for (i32 k = 0; k < an; ++k) {
        if (uniq_r[k] >= 0) {
            DiffAnchor pa = { a0 + k, uniq_r[k] };
            pairs[u_cnt++] = pa;
        }
    }
    if (u_cnt <= 0) {
        scratch_end(sc);
        return 0;
    }
    i32 *tails = arena_push_raw(sc.arena, i32, (isize)u_cnt);
    i32 *prev = arena_push_raw(sc.arena, i32, (isize)u_cnt);
    i32 lis_len = 0;
    for (i32 k = 0; k < u_cnt; ++k) {
        i32 lo = 0, hi = lis_len;
        while (lo < hi) {
            i32 mid = lo + (hi - lo) / 2;
            if (pairs[tails[mid]].r < pairs[k].r) lo = mid + 1;
            else hi = mid;
        }
        prev[k] = (lo > 0) ? tails[lo - 1] : IDX_NONE;
        tails[lo] = k;
        if (lo == lis_len) lis_len++;
    }
    DiffAnchor *anc = arena_push_raw(out_a, DiffAnchor, (isize)lis_len);
    for (i32 k = lis_len - 1, cur = tails[lis_len - 1]; k >= 0 && cur >= 0; --k) {
        anc[k] = pairs[cur];
        cur = prev[cur];
    }
    scratch_end(sc);
    *out_anc = anc;
    return lis_len;
}

/* ---- Core Line-Level Diff Entry Point ---- */

b32 note_diff_compute_buffers(NoteDiffView *dv) {
    if (!dv || !diff_side_index_lines(&dv->left, dv->ignore_ws) ||
        !diff_side_index_lines(&dv->right, dv->ignore_ws)) return 0;
    dv->row_count = dv->hunk_count = dv->dirty_recompute = 0;
    dv->stat_added = dv->stat_removed = dv->stat_modified = 0;
    if (dv->fold_expanded) mem_zero(dv->fold_expanded, (usize)NOTE_DIFF_MAX_FOLDS);
    i32 n = dv->left.line_count, m = dv->right.line_count;
    if (dv->left.is_binary || dv->right.is_binary || (n == 0 && m == 0)) {
        dv->cur_hunk = IDX_NONE;
        note_diff_rebuild_vis(dv);
        return 1;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    DiffEmit em = { dv, sc.arena, 0, 0, 0, 0, 0 };
    i32 pre = 0, suf = 0;
    diff_trim_common(dv, 0, n, 0, m, &pre, &suf);
    for (i32 i = 0; i < pre; ++i) diff_emit_eq(&em, i, i);
    i32 a1 = n - suf, b1 = m - suf;
    if (pre < a1 || pre < b1) {
        DiffAnchor *anc = 0;
        i32 anc_cnt = diff_find_patience_anchors(dv, sc.arena, pre, a1, pre, b1, &anc);
        i32 la = pre, ra = pre;
        for (i32 k = 0; k < anc_cnt; ++k) {
            diff_solve_gap(&em, la, anc[k].l, ra, anc[k].r);
            diff_emit_eq(&em, anc[k].l, anc[k].r);
            la = anc[k].l + 1;
            ra = anc[k].r + 1;
        }
        diff_solve_gap(&em, la, a1, ra, b1);
    }
    scratch_end(sc);
    diff_emit_flush(&em, a1, b1);
    for (i32 k = 0; k < suf; ++k) diff_emit_eq(&em, a1 + k, b1 + k);
    diff_emit_flush(&em, n, m);
    dv->cur_hunk = (dv->hunk_count > 0) ? i32_clamp(0, dv->cur_hunk, dv->hunk_count - 1) : IDX_NONE;
    note_diff_rebuild_vis(dv);
    return !em.oom;
}

/* ---- Display Row Builder & Folds ---- */

static void diff_vis_push(NoteDiffView *dv, NoteDiffVisRow vr) {
    if (diff_vec_grow((void **)&dv->vis, &dv->vis_cap, dv->vis_count,
                      sizeof(NoteDiffVisRow), DIFF_INIT_VIS_CAP)) dv->vis[dv->vis_count++] = vr;
}
static void diff_vis_push_eq(NoteDiffView *dv, i32 lo, i32 hi) {
    for (i32 k = lo; k < hi; ++k) {
        const NoteDiffRow *r = &dv->rows[k];
        NoteDiffVisRow vr = { DIFF_ROW_EQ, k, IDX_NONE, 0, r->left_line, r->right_line, IDX_NONE, 0 };
        diff_vis_push(dv, vr);
    }
}
static void diff_vis_emit_eq_run(NoteDiffView *dv, i32 start, i32 len, b32 has_prev, b32 has_next) {
    i32 top = has_prev ? NOTE_DIFF_CONTEXT_LINES : 0, bot = has_next ? NOTE_DIFF_CONTEXT_LINES : 0;
    i32 hidden = len - top - bot;
    if (!dv->changes_only || dv->hunk_count == 0 || hidden < DIFF_FOLD_MIN_HIDDEN) {
        diff_vis_push_eq(dv, start, start + len);
        return;
    }
    diff_vis_push_eq(dv, start, start + top);
    i32 fidx = dv->fold_count, hs = start + top;
    b32 exp = (fidx < NOTE_DIFF_MAX_FOLDS && dv->fold_expanded && dv->fold_expanded[fidx]) ? 1 : 0;
    if (fidx < NOTE_DIFF_MAX_FOLDS) dv->fold_count++;
    if (exp) {
        diff_vis_push_eq(dv, hs, hs + hidden);
    } else {
        const NoteDiffRow *hr = &dv->rows[hs];
        NoteDiffVisRow vr = { DIFF_ROW_FOLD, hs, (fidx < NOTE_DIFF_MAX_FOLDS) ? fidx : IDX_NONE,
                              hidden, hr->left_line, hr->right_line, IDX_NONE, 0 };
        diff_vis_push(dv, vr);
    }
    diff_vis_push_eq(dv, start + len - bot, start + len);
}
void note_diff_rebuild_vis(NoteDiffView *dv) {
    if (!dv) return;
    if (!dv->fold_expanded) dv->fold_expanded = (u8 *)os_mem_calloc((usize)NOTE_DIFF_MAX_FOLDS, 1);
    dv->vis_count = dv->fold_count = 0;
    for (i32 i = 0; i < dv->row_count;) {
        if (dv->rows[i].kind == DIFF_ROW_EQ) {
            i32 start = i;
            while (i < dv->row_count && dv->rows[i].kind == DIFF_ROW_EQ) i++;
            diff_vis_emit_eq_run(dv, start, i - start, start > 0, i < dv->row_count);
            continue;
        }
        i32 hi = dv->rows[i].hunk_idx, start = i;
        while (i < dv->row_count && dv->rows[i].kind != DIFF_ROW_EQ && dv->rows[i].hunk_idx == hi) i++;
        if (!dv->unified) {
            for (i32 k = start; k < i; ++k) {
                const NoteDiffRow *r = &dv->rows[k];
                NoteDiffVisRow vr = { r->kind, k, IDX_NONE, 0, r->left_line, r->right_line, hi, 0 };
                diff_vis_push(dv, vr);
            }
            continue;
        }
        if (hi >= 0 && hi < dv->hunk_count) {
            const NoteDiffHunk *h = &dv->hunks[hi];
            NoteDiffVisRow hdr = { DIFF_ROW_EQ, start, IDX_NONE, 0, h->left_start, h->right_start, hi, 1 };
            diff_vis_push(dv, hdr);
        }
        for (i32 pass = 0; pass < 2; ++pass) {
            NoteDiffRowKind want = (pass == 0) ? DIFF_ROW_DEL : DIFF_ROW_INS;
            for (i32 k = start; k < i; ++k) {
                const NoteDiffRow *r = &dv->rows[k];
                if (r->kind != want && r->kind != DIFF_ROW_MOD) continue;
                i32 ll = (pass == 0 || r->kind == DIFF_ROW_MOD) ? r->left_line : IDX_NONE;
                i32 rl = (pass == 1 || r->kind == DIFF_ROW_MOD) ? r->right_line : IDX_NONE;
                NoteDiffVisRow vr = { want, k, IDX_NONE, 0, ll, rl, hi, 0 };
                diff_vis_push(dv, vr);
            }
        }
    }
}
void note_diff_toggle_fold(NoteDiffView *dv, i32 fold_idx) {
    if (!dv || !dv->fold_expanded || fold_idx < 0 || fold_idx >= NOTE_DIFF_MAX_FOLDS) return;
    dv->fold_expanded[fold_idx] = dv->fold_expanded[fold_idx] ? 0 : 1;
    note_diff_rebuild_vis(dv);
}

/* ---- Intra-Line Word/Character Diff ---- */

typedef struct {
    i32 start, end;
    u64 hash;
    u8  cls, _pad[DIFF_INTRA_TOK_PAD];
} DiffIntraTok;

static i32 diff_intra_toks(const u8 *buf, i32 start, i32 end, b32 iws, DiffIntraTok *toks) {
    i32 nt = 0;
    for (i32 p = start; p < end;) {
        if (nt >= DIFF_INTRA_MAX_TOKENS) return IDX_NONE;
        i32 ts = p;
        u8 c = buf[p], cls = DIFF_TOK_PUNCT;
        if (diff_is_hws(c)) {
            cls = DIFF_TOK_WS;
            while (p < end && diff_is_hws(buf[p])) p++;
        } else if (c >= (u8)UTF8_ASCII_LIMIT) {
            cls = DIFF_TOK_WORD;
            p++;
            while (p < end && diff_is_cont(buf[p])) p++;
        } else if (ascii_is_alnum(c) || c == '_') {
            cls = DIFF_TOK_WORD;
            while (p < end && (ascii_is_alnum(buf[p]) || buf[p] == '_')) p++;
        } else {
            p++;
        }
        u64 h = FNV1A_64_OFFSET;
        if (iws && cls == DIFF_TOK_WS) h = (h ^ (u64)' ') * FNV1A_64_PRIME;
        else for (i32 k = ts; k < p; ++k) h = (h ^ (u64)buf[k]) * FNV1A_64_PRIME;
        DiffIntraTok tk = { ts, p, h, cls, {0} };
        toks[nt++] = tk;
    }
    return nt;
}
static b32 diff_intra_eq(const u8 *lb, const DiffIntraTok *a, const u8 *rb, const DiffIntraTok *b, b32 iws) {
    if (a->hash != b->hash || a->cls != b->cls) return 0;
    if (iws && a->cls == DIFF_TOK_WS) return 1;
    i32 la = a->end - a->start;
    return (la == b->end - b->start) && mem_eq(lb + a->start, rb + b->start, (usize)la);
}
static void diff_intra_push(NoteDiffIntraSpan *out, i32 max_n, i32 *io_n, i32 s, i32 e) {
    if (!out || max_n <= 0 || !io_n || e <= s) return;
    if (*io_n > 0 && out[*io_n - 1].end == s) out[*io_n - 1].end = e;
    else if (*io_n < max_n) {
        NoteDiffIntraSpan sp = { s, e };
        out[(*io_n)++] = sp;
    }
}
static i32 diff_intra_cap(Str s) {
    i32 n = (i32)isize_min(s.len, (isize)NOTE_DIFF_INTRA_MAX_LEN);
    while (n < s.len && n > 0 && diff_is_cont(s.data[n])) n--;
    return n;
}
void note_diff_compute_intraline(Str left, Str right, b32 ignore_ws,
                                 NoteDiffIntraSpan *out_l, i32 max_l, i32 *out_nl,
                                 NoteDiffIntraSpan *out_r, i32 max_r, i32 *out_nr) {
    i32 nl_out = 0, nr_out = 0;
    if (out_nl) *out_nl = 0;
    if (out_nr) *out_nr = 0;
    i32 l_len = diff_intra_cap(left), r_len = diff_intra_cap(right), pre = 0, suf = 0;
    while (pre < l_len && pre < r_len && left.data[pre] == right.data[pre]) pre++;
    while (pre > 0 && ((pre < l_len && diff_is_cont(left.data[pre])) ||
                       (pre < r_len && diff_is_cont(right.data[pre])))) pre--;
    while (pre + suf < l_len && pre + suf < r_len &&
           left.data[l_len - 1 - suf] == right.data[r_len - 1 - suf]) suf++;
    while (suf > 0 && (diff_is_cont(left.data[l_len - suf]) || diff_is_cont(right.data[r_len - suf]))) suf--;
    i32 l_end = l_len - suf, r_end = r_len - suf;
    if (l_end <= pre && r_end <= pre) return;
    if (l_end <= pre || r_end <= pre) {
        diff_intra_push(out_l, max_l, &nl_out, pre, l_end);
        diff_intra_push(out_r, max_r, &nr_out, pre, r_end);
        if (out_nl) *out_nl = nl_out;
        if (out_nr) *out_nr = nr_out;
        return;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    DiffIntraTok *tl = arena_push_raw(sc.arena, DiffIntraTok, DIFF_INTRA_MAX_TOKENS);
    DiffIntraTok *tr = arena_push_raw(sc.arena, DiffIntraTok, DIFF_INTRA_MAX_TOKENS);
    i32 nl = diff_intra_toks(left.data, pre, l_end, ignore_ws, tl);
    i32 nr = diff_intra_toks(right.data, pre, r_end, ignore_ws, tr);
    if (nl < 0 || nr < 0) {
        diff_intra_push(out_l, max_l, &nl_out, pre, l_end);
        diff_intra_push(out_r, max_r, &nr_out, pre, r_end);
    } else {
        i32 cols = nr + 1;
        u16 *dp = arena_push(sc.arena, u16, (isize)(nl + 1) * (isize)cols);
        for (i32 i = nl - 1; i >= 0; --i) {
            for (i32 j = nr - 1; j >= 0; --j) {
                if (diff_intra_eq(left.data, &tl[i], right.data, &tr[j], ignore_ws)) {
                    dp[i * cols + j] = (u16)(dp[(i + 1) * cols + (j + 1)] + 1u);
                } else {
                    u16 a = dp[(i + 1) * cols + j], b = dp[i * cols + (j + 1)];
                    dp[i * cols + j] = (a >= b) ? a : b;
                }
            }
        }
        i32 i = 0, j = 0;
        while (i < nl || j < nr) {
            if (i < nl && j < nr && diff_intra_eq(left.data, &tl[i], right.data, &tr[j], ignore_ws)) {
                i++;
                j++;
            } else if (i < nl && (j >= nr || dp[(i + 1) * cols + j] >= dp[i * cols + (j + 1)])) {
                diff_intra_push(out_l, max_l, &nl_out, tl[i].start, tl[i].end);
                i++;
            } else {
                diff_intra_push(out_r, max_r, &nr_out, tr[j].start, tr[j].end);
                j++;
            }
        }
    }
    scratch_end(sc);
    if (out_nl) *out_nl = nl_out;
    if (out_nr) *out_nr = nr_out;
}

/* ---- Lifecycle, Entry Points, Live Sync & Navigation ---- */

NoteDiffView *note_diff_ensure(NoteApp *app) {
    if (!app) return 0;
    if (app->diff_view) return (NoteDiffView *)app->diff_view;
    NoteDiffView *dv = (NoteDiffView *)os_mem_calloc(1, sizeof(NoteDiffView));
    if (!dv) return 0;
    dv->split_ratio = DIFF_DEFAULT_SPLIT_RATIO;
    dv->cur_hunk = dv->last_click_row = dv->last_click_side = IDX_NONE;
    dv->left.tab_idx = dv->right.tab_idx = IDX_NONE;
    app->diff_view = dv;
    return dv;
}
void note_diff_free(NoteApp *app) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv) return;
    diff_side_clear(&dv->left);
    diff_side_clear(&dv->right);
    os_mem_free(dv->rows);
    os_mem_free(dv->hunks);
    os_mem_free(dv->vis);
    os_mem_free(dv->fold_expanded);
    os_mem_free(dv);
    app->diff_view = 0;
}
b32 note_diff_is_active(const NoteApp *app) {
    const NoteDiffView *dv = note_diff_get(app);
    return (dv && dv->active) ? 1 : 0;
}
void note_diff_close(NoteApp *app) {
    NoteDiffView *dv = note_diff_get(app);
    if (dv) dv->active = 0;
    if (app) app->fast_paint.valid = 0;
}
static b32 diff_activate(NoteApp *app, NoteDiffView *dv) {
    if (!app || !dv) return 0;
    dv->scroll_row = dv->scroll_x = dv->cur_hunk = 0;
    dv->scroll_px_off = dv->scroll_rem_px = dv->scroll_vel_px = 0.0f;
    if (!note_diff_compute_buffers(dv)) return 0;
    dv->active = 1;
    app->fast_paint.valid = 0;
    if (dv->left.is_binary || dv->right.is_binary) {
        note_app_set_status(app, "Binary file detected (line diff unavailable)");
    } else if (dv->left.truncated || dv->right.truncated) {
        note_app_set_status_fmt(app, "Diff truncated to 16 MiB (+%d -%d, %d hunks)",
                                dv->stat_added, dv->stat_removed, dv->hunk_count);
    } else if (dv->hunk_count == 0) {
        note_app_set_status(app, "Files are identical");
    } else {
        note_app_set_status_fmt(app, "Diff: +%d -%d (%d hunks)",
                                dv->stat_added, dv->stat_removed, dv->hunk_count);
    }
    return 1;
}
b32 note_diff_open_tabs(NoteApp *app, i32 left_tab, i32 right_tab) {
    NoteDiffView *dv = note_diff_ensure(app);
    if (!dv || !diff_side_load_tab(app, &dv->left, left_tab) ||
        !diff_side_load_tab(app, &dv->right, right_tab)) return 0;
    return diff_activate(app, dv);
}
b32 note_diff_open_saved(NoteApp *app, i32 tab_idx) {
    if (!app) return 0;
    if (tab_idx < 0) tab_idx = app->active_tab;
    if (tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    if (!app->tabs[tab_idx].path[0]) {
        note_app_set_status(app, "Tab has no saved file on disk");
        return 0;
    }
    NoteDiffView *dv = note_diff_ensure(app);
    if (!dv || !diff_side_load_saved(app, &dv->left, tab_idx)) {
        note_app_set_status(app, "Could not read saved file from disk");
        return 0;
    }
    return diff_side_load_tab(app, &dv->right, tab_idx) ? diff_activate(app, dv) : 0;
}
b32 note_diff_open_file(NoteApp *app, i32 tab_idx, const char *path, i32 side) {
    if (!app || !path || !path[0]) return 0;
    if (tab_idx < 0) tab_idx = app->active_tab;
    NoteDiffView *dv = note_diff_ensure(app);
    if (!dv) return 0;
    NoteDiffSide *dst = (side == 0) ? &dv->left : &dv->right;
    NoteDiffSide *other = (side == 0) ? &dv->right : &dv->left;
    if (!diff_side_load_file(dst, path)) {
        note_app_set_status(app, "Could not open file for diff");
        return 0;
    }
    if ((!dv->active || other->kind == DIFF_SRC_NONE) && !diff_side_load_tab(app, other, tab_idx)) return 0;
    return diff_activate(app, dv);
}
b32 note_diff_open_files(NoteApp *app, const char *left_path, const char *right_path) {
    if (!app || !left_path || !left_path[0] || !right_path || !right_path[0]) return 0;
    i32 lt = note_app_open_path_ex(app, left_path, 0, 0), rt = note_app_open_path_ex(app, right_path, 0, 0);
    if (lt >= 0 && rt >= 0) return note_diff_open_tabs(app, lt, rt);
    NoteDiffView *dv = note_diff_ensure(app);
    if (!dv) return 0;
    b32 ok_l = (lt >= 0) ? diff_side_load_tab(app, &dv->left, lt) : diff_side_load_file(&dv->left, left_path);
    b32 ok_r = (rt >= 0) ? diff_side_load_tab(app, &dv->right, rt) : diff_side_load_file(&dv->right, right_path);
    return (ok_l && ok_r) ? diff_activate(app, dv) : 0;
}
b32 note_diff_open_clipboard(NoteApp *app, i32 tab_idx) {
    if (!app) return 0;
    if (tab_idx < 0) tab_idx = app->active_tab;
    NoteDiffView *dv = note_diff_ensure(app);
    if (!dv || !diff_side_load_tab(app, &dv->left, tab_idx) ||
        !diff_side_load_clipboard(&dv->right)) return 0;
    return diff_activate(app, dv);
}
void note_diff_sync_live(NoteApp *app) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active) return;
    NoteDiffSide *sides[2] = { &dv->left, &dv->right };
    b32 need = dv->dirty_recompute;
    for (i32 k = 0; k < 2; ++k) {
        NoteDiffSide *s = sides[k];
        if (s->kind != DIFF_SRC_TAB) continue;
        if (s->tab_idx < 0 || s->tab_idx >= app->tab_count) {
            note_diff_close(app);
            return;
        }
        if (app->tabs[s->tab_idx].doc.edit_gen != s->tab_edit_gen) {
            diff_side_load_tab(app, s, s->tab_idx);
            need = 1;
        }
    }
    if (need) {
        note_diff_compute_buffers(dv);
        app->fast_paint.valid = 0;
    }
}
void note_diff_swap_sides(NoteApp *app) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active) return;
    NoteDiffSide tmp = dv->left;
    dv->left = dv->right;
    dv->right = tmp;
    note_diff_compute_buffers(dv);
    app->fast_paint.valid = 0;
}
static b32 diff_opt_set(b32 *f, i32 v) {
    if (v < 0 || *f == (v ? 1 : 0)) return 0;
    *f = v ? 1 : 0;
    return 1;
}
void note_diff_set_opts(NoteApp *app, i32 unified, i32 ignore_ws, i32 changes_only) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv) return;
    b32 vc = diff_opt_set(&dv->unified, unified), ic = diff_opt_set(&dv->ignore_ws, ignore_ws);
    vc |= diff_opt_set(&dv->changes_only, changes_only);
    if (ic) {
        note_diff_compute_buffers(dv);
        app->fast_paint.valid = 0;
    } else if (vc) {
        note_diff_rebuild_vis(dv);
        dv->scroll_row = i32_clamp(0, dv->scroll_row, i32_max(0, dv->vis_count - 1));
        app->fast_paint.valid = 0;
    }
}
static i32 diff_find_hunk_vis(const NoteDiffView *dv, i32 hi) {
    for (i32 v = 0; v < dv->vis_count; ++v) if (dv->vis[v].hunk_idx == hi) return v;
    return IDX_NONE;
}
void note_diff_scroll_to_hunk(NoteDiffView *dv, i32 hunk_idx, i32 vis_rows) {
    if (!dv || dv->hunk_count <= 0) return;
    dv->cur_hunk = i32_clamp(0, hunk_idx, dv->hunk_count - 1);
    i32 tv = diff_find_hunk_vis(dv, dv->cur_hunk);
    if (tv < 0 && dv->fold_expanded) {
        mem_set(dv->fold_expanded, 1, (usize)NOTE_DIFF_MAX_FOLDS);
        note_diff_rebuild_vis(dv);
        tv = diff_find_hunk_vis(dv, dv->cur_hunk);
    }
    if (tv < 0) return;
    if (vis_rows <= 0) vis_rows = (dv->last_vis_rows > 0) ? dv->last_vis_rows : DIFF_DEFAULT_VIS_ROWS;
    dv->scroll_row = i32_clamp(0, tv - vis_rows / DIFF_SCROLL_CENTER_DIV,
                               i32_max(0, dv->vis_count - vis_rows));
    dv->scroll_px_off = dv->scroll_rem_px = dv->scroll_vel_px = 0.0f;
}
b32 note_diff_step_hunk(NoteApp *app, i32 delta) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active || dv->hunk_count <= 0) return 0;
    i32 next = (dv->cur_hunk < 0 || dv->cur_hunk >= dv->hunk_count)
                   ? ((delta >= 0) ? 0 : (dv->hunk_count - 1))
                   : ((dv->cur_hunk + delta) % dv->hunk_count);
    if (next < 0) next += dv->hunk_count;
    note_diff_scroll_to_hunk(dv, next, dv->last_vis_rows);
    app->fast_paint.valid = 0;
    return 1;
}

/* ---- Single-Click Undoable Hunk Merging ---- */

static isize diff_copy_chunk(u8 *dst, isize p, const void *src, isize len) {
    if (len > 0) mem_copy(dst + p, src, (usize)len);
    return p + len;
}
b32 note_diff_apply_hunk(NoteApp *app, i32 hunk_idx, b32 left_to_right, f64 now_sec) {
    NoteDiffView *dv = note_diff_get(app);
    if (!dv || !dv->active || hunk_idx < 0 || hunk_idx >= dv->hunk_count) return 0;
    const NoteDiffSide *src = left_to_right ? &dv->left : &dv->right;
    const NoteDiffSide *dst = left_to_right ? &dv->right : &dv->left;
    if (dst->kind != DIFF_SRC_TAB || dst->tab_idx < 0 || dst->tab_idx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[dst->tab_idx];
    if (tab->doc.is_binary || dst->truncated) return 0;
    if (tab->doc.edit_gen != dst->tab_edit_gen) {
        note_diff_sync_live(app);
        return 0;
    }
    const NoteDiffHunk *h = &dv->hunks[hunk_idx];
    i32 s_beg = left_to_right ? h->left_start : h->right_start;
    i32 s_cnt = left_to_right ? h->left_count : h->right_count;
    i32 d_beg = left_to_right ? h->right_start : h->left_start;
    i32 d_cnt = left_to_right ? h->right_count : h->left_count;
    if ((s_cnt == 0 && d_cnt == 0) || s_beg < 0 || s_beg + s_cnt > src->line_count ||
        d_beg < 0 || d_beg + d_cnt > dst->line_count) return 0;
    u8 eol_b[DIFF_EOL_BUF_CAP];
    i32 eol_n = (tab->doc.eol == NOTE_EOL_CRLF) ? 2 : 1;
    eol_b[0] = (tab->doc.eol == NOTE_EOL_LF) ? '\n' : '\r';
    eol_b[1] = '\n';
    b32 dst_eol = diff_side_ends_eol(dst), lead_eol = 0, trail_eol = 0;
    i64 off0 = (i64)dst->line_offs[d_beg], off1 = (i64)dst->line_offs[d_beg + d_cnt];
    if (s_cnt > 0 && d_cnt > 0) {
        i32 last = d_beg + d_cnt - 1;
        trail_eol = (dst->line_offs[last + 1] > dst->line_offs[last] + dst->line_lens[last]) ? 1 : 0;
    } else if (s_cnt > 0) {
        if (dst->line_count == 0) trail_eol = diff_side_ends_eol(src);
        else if (d_beg < dst->line_count) trail_eol = 1;
        else {
            lead_eol = !dst_eol;
            trail_eol = dst_eol;
        }
    } else if (d_beg > 0 && d_beg + d_cnt == dst->line_count && !dst_eol) {
        off0 = (i64)dst->line_offs[d_beg - 1] + (i64)dst->line_lens[d_beg - 1];
    }
    isize cap = lead_eol ? (isize)eol_n : 0;
    for (i32 k = 0; k < s_cnt; ++k) {
        cap += (isize)src->line_lens[s_beg + k] + ((k + 1 < s_cnt || trail_eol) ? (isize)eol_n : 0);
    }
    u8 *repl = (cap > 0) ? (u8 *)os_mem_alloc((usize)cap) : 0;
    if (cap > 0 && !repl) return 0;
    if (repl) {
        isize p = lead_eol ? diff_copy_chunk(repl, 0, eol_b, (isize)eol_n) : 0;
        for (i32 k = 0; k < s_cnt; ++k) {
            Str ln = note_diff_side_line(src, s_beg + k);
            p = diff_copy_chunk(repl, p, ln.data, ln.len);
            if (k + 1 < s_cnt || trail_eol) p = diff_copy_chunk(repl, p, eol_b, (isize)eol_n);
        }
    }
    tab->doc.sel_anchor = off0;
    tab->doc.cursor = off1;
    tab->doc.has_sel = (off1 > off0) ? 1 : 0;
    b32 ok = doc_insert_text(&tab->doc, str_make(repl, cap), now_sec, 0);
    os_mem_free(repl);
    if (!ok) return 0;
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    note_app_refresh_tab_meta(app, tab);
    note_diff_sync_live(app);
    return 1;
}
