#pragma once

/*
 * app/note_sheet_cache.h — Per-edit_gen Formula Result Memo Cache & Row-0 Header Cache (Pure C11).
 *
 * Included by app/note_sheet_eval.h right before app/note_sheet_refs.h.
 * Eliminates O(V * R^depth) per-frame formula re-evaluation and per-reference row-0 CSV parsing.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NSH_MEMO_SLOTS      = 4096,
    NSH_MEMO_MASK       = NSH_MEMO_SLOTS - 1,
    NSH_MEMO_PROBE_MAX  = 16,
    NSH_MEMO_STR_CAP    = 64,
    NSH_CV_NONE         = 0,
    NSH_CV_NUM          = 1,
    NSH_CV_STR          = 2,
    NSH_CV_DIV0         = 3,
    NSH_CV_NAME         = 4,
    NSH_CV_EMPTY        = 5,
    NSH_HASH_ROW_SH     = 17,
    NSH_HASH_COL_SH     = 5,
    NSH_HDR_CACHE_BYTES = 4096,
};

typedef struct {
    u32  row;
    u8   col;
    u8   status;
    u16  pad;
    u64  raw_hash;
    f64  val;
    char text[NSH_MEMO_STR_CAP];
} NshMemoSlot;
BASE_STATIC_ASSERT(sizeof(NshMemoSlot) <= 88, "NshMemoSlot compact");

typedef struct {
    const NoteDoc *doc;
    u64            edit_gen;
    i64            total_bytes;
    u8             delim;
    b32            has_header;
    NshMemoSlot   *slots;
} NshMemoCache;

typedef struct {
    const NoteDoc *doc;
    u64            edit_gen;
    i64            total_bytes;
    u8             delim;
    i32            col_count;
    u16            off[NOTE_TBL_MAX_COLS];
    u16            len[NOTE_TBL_MAX_COLS];
    u8             buf[NSH_HDR_CACHE_BYTES];
} NshHdrCache;

static NshMemoCache g_nsh_memo;
static NshHdrCache *g_nsh_hdr_cache = 0;

static const u64 NSH_HASH_KNUTH = 2654435761ULL;
static const f64 NSH_PCT_SCALE = 0.01;

static inline b32 note_tbl_str_to_sheet_num(Str s, f64 *out_val) {
    b32 was_pct = 0;
    f64 v = 0.0;
    if (!note_tbl_parse_loose_num(s, &v, &was_pct)) return 0;
    if (was_pct) v *= NSH_PCT_SCALE;
    if (out_val) *out_val = v;
    return 1;
}

static inline u64 nsh_memo_hash(i64 row, i32 col, u64 raw_hash) {
    u64 h = raw_hash ^ ((u64)row * NSH_HASH_KNUTH) ^ ((u64)(u32)col << NSH_HASH_ROW_SH);
    h ^= (h >> NSH_HASH_ROW_SH);
    return h ^ (h >> NSH_HASH_COL_SH);
}

static NshMemoSlot *nsh_memo_prepare(const NoteDoc *doc, u8 delim, b32 has_header) {
    if (!doc) return 0;
    if (!g_nsh_memo.slots) {
        g_nsh_memo.slots = (NshMemoSlot *)os_mem_calloc(NSH_MEMO_SLOTS, sizeof(NshMemoSlot));
        if (!g_nsh_memo.slots) return 0;
    }
    if (g_nsh_memo.doc != doc || g_nsh_memo.edit_gen != doc->edit_gen ||
        g_nsh_memo.total_bytes != doc->total_bytes || g_nsh_memo.delim != delim ||
        g_nsh_memo.has_header != has_header) {
        mem_zero(g_nsh_memo.slots, (usize)NSH_MEMO_SLOTS * sizeof(NshMemoSlot));
        g_nsh_memo.doc = doc;
        g_nsh_memo.edit_gen = doc->edit_gen;
        g_nsh_memo.total_bytes = doc->total_bytes;
        g_nsh_memo.delim = delim;
        g_nsh_memo.has_header = has_header;
    }
    return g_nsh_memo.slots;
}

static void nsh_cache_release_for_doc(const NoteDoc *doc) {
    if (g_nsh_memo.slots && (!doc || g_nsh_memo.doc == doc)) {
        os_mem_free(g_nsh_memo.slots);
        mem_zero(&g_nsh_memo, sizeof(g_nsh_memo));
    }
    if (g_nsh_hdr_cache && (!doc || g_nsh_hdr_cache->doc == doc)) {
        os_mem_free(g_nsh_hdr_cache);
        g_nsh_hdr_cache = 0;
    }
}

static const NshMemoSlot *nsh_memo_lookup(const NoteDoc *doc, u8 delim, b32 has_header,
                                          i64 row, i32 col, Str raw_text) {
    if (!doc || row < 0 || col < 0 || raw_text.len <= 0) return 0;
    NshMemoSlot *slots = nsh_memo_prepare(doc, delim, has_header);
    if (!slots) return 0;
    u64 rh = hash64_str(raw_text);
    u32 idx = (u32)(nsh_memo_hash(row, col, rh) & (u64)NSH_MEMO_MASK);
    for (i32 p = 0; p < NSH_MEMO_PROBE_MAX; ++p) {
        const NshMemoSlot *s = &slots[(idx + (u32)p) & (u32)NSH_MEMO_MASK];
        if (s->status == NSH_CV_NONE) return 0;
        if (s->row == (u32)row && (i32)s->col == col && s->raw_hash == rh) return s;
    }
    return 0;
}

static void nsh_memo_store(const NoteDoc *doc, u8 delim, b32 has_header,
                           i64 row, i32 col, Str raw_text, u8 status, f64 num_val, Str str_val) {
    if (!doc || row < 0 || col < 0 || raw_text.len <= 0) return;
    NshMemoSlot *slots = nsh_memo_prepare(doc, delim, has_header);
    if (!slots) return;
    u64 rh = hash64_str(raw_text);
    u32 idx = (u32)(nsh_memo_hash(row, col, rh) & (u64)NSH_MEMO_MASK);
    NshMemoSlot *dst = &slots[idx];
    for (i32 p = 0; p < NSH_MEMO_PROBE_MAX; ++p) {
        NshMemoSlot *s = &slots[(idx + (u32)p) & (u32)NSH_MEMO_MASK];
        if (s->status == NSH_CV_NONE || (s->row == (u32)row && (i32)s->col == col && s->raw_hash == rh)) {
            dst = s;
            break;
        }
    }
    dst->row = (u32)row;
    dst->col = (u8)col;
    dst->status = status;
    dst->pad = 0u;
    dst->raw_hash = rh;
    dst->val = num_val;
    if (status == NSH_CV_STR && str_val.len > 0) {
        cstr_copy(dst->text, NSH_MEMO_STR_CAP, str_val);
    } else {
        dst->text[0] = 0;
    }
}

static b32 nsh_memo_try_f64(const NoteDoc *doc, u8 delim, b32 has_header, i64 row, i32 col,
                            Str s, f64 *out_v, b32 *out_div0, b32 *out_name_err, b32 *out_ok) {
    const NshMemoSlot *ms = nsh_memo_lookup(doc, delim, has_header, row, col, s);
    if (!ms) return 0;
    if (ms->status == NSH_CV_NUM) {
        if (out_v) *out_v = ms->val;
        *out_ok = 1;
    } else {
        if (ms->status == NSH_CV_DIV0 && out_div0) *out_div0 = 1;
        if (ms->status == NSH_CV_NAME && out_name_err) *out_name_err = 1;
        *out_ok = 0;
    }
    return 1;
}

static void nsh_memo_store_f64(const NoteDoc *doc, u8 delim, b32 has_header, i64 row, i32 col,
                               Str s, b32 ok, b32 div0, b32 name_err, f64 val) {
    if (ok) nsh_memo_store(doc, delim, has_header, row, col, s, NSH_CV_NUM, val, STR_EMPTY);
    else if (div0) nsh_memo_store(doc, delim, has_header, row, col, s, NSH_CV_DIV0, 0.0, STR_EMPTY);
    else if (name_err) nsh_memo_store(doc, delim, has_header, row, col, s, NSH_CV_NAME, 0.0, STR_EMPTY);
}

static b32 nsh_memo_try_fmt(const NoteDoc *doc, u8 delim, b32 has_header, i64 row, i32 col,
                            Str raw_text, char *out_buf, isize out_cap, Str *out_res) {
    Str s = str_trim(raw_text);
    const NshMemoSlot *ms = nsh_memo_lookup(doc, delim, has_header, row, col, s);
    if (!ms) return 0;
    if (ms->status == NSH_CV_NUM) {
        *out_res = nsh_fmt_f64(ms->val, out_buf, out_cap);
    } else if (ms->status == NSH_CV_STR) {
        cstr_copy(out_buf, out_cap, str_from_cstr(ms->text));
        *out_res = str_from_cstr(out_buf);
    } else if (ms->status == NSH_CV_DIV0) {
        cstr_copy(out_buf, out_cap, STR("#DIV/0!"));
        *out_res = str_from_cstr(out_buf);
    } else if (ms->status == NSH_CV_NAME) {
        cstr_copy(out_buf, out_cap, STR("#NAME?"));
        *out_res = str_from_cstr(out_buf);
    } else {
        *out_res = STR_EMPTY;
    }
    return 1;
}

static i32 nsh_cached_find_header_col(const NoteDoc *doc, u8 delim, Str name) {
    if (!doc || name.len <= 0 || doc_total_lines(doc) <= 0) return IDX_NONE;
    if (!g_nsh_hdr_cache) {
        g_nsh_hdr_cache = (NshHdrCache *)os_mem_calloc(1, sizeof(NshHdrCache));
        if (!g_nsh_hdr_cache) return IDX_NONE;
    }
    NshHdrCache *hc = g_nsh_hdr_cache;
    if (hc->doc != doc || hc->edit_gen != doc->edit_gen ||
        hc->total_bytes != doc->total_bytes || hc->delim != delim) {
        hc->doc = doc;
        hc->edit_gen = doc->edit_gen;
        hc->total_bytes = doc->total_bytes;
        hc->delim = delim;
        hc->col_count = 0;
        ArenaTemp sc = scratch_begin(0, 0);
        u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
        u8 *tbuf = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        i64 got = doc_read_line(doc, 0, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        if (got > 0) {
            i32 nc = note_tbl_parse_row(str_make(lbuf, (isize)got), delim, cells,
                                        NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
            i32 pos = 0;
            for (i32 c = 0; c < nc && c < NOTE_TBL_MAX_COLS; ++c) {
                Str hdr = str_trim(str_make(tbuf + cells[c].text_off, cells[c].text_len));
                hc->off[c] = (u16)pos;
                i32 take = (i32)isize_min(hdr.len, (isize)(NSH_HDR_CACHE_BYTES - pos));
                if (take > 0) mem_copy(hc->buf + pos, hdr.data, (usize)take);
                hc->len[c] = (u16)take;
                pos += take;
                hc->col_count = c + 1;
            }
        }
        scratch_end(sc);
    }
    for (i32 c = 0; c < hc->col_count; ++c) {
        if (hc->len[c] > 0 && str_eq_nocase(str_make(hc->buf + hc->off[c], hc->len[c]), name)) {
            return c;
        }
    }
    return IDX_NONE;
}
