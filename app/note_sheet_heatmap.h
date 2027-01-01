#pragma once

/*
 * app/note_sheet_heatmap.h — Live Formula-Aware Column Stats, Color Scales (Heatmaps) & Auto-Coloring (Pure C11).
 *
 * Included by app/note_sheet_cond.h. Evaluates both static and formula cells in target columns/ranges
 * (cached per doc edit_gen) to power Google Sheets-style heatmaps (Red-Yellow-Green, White-Green,
 * White-Blue), Above/Below Average rules, and automatic pastel category coloring.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NCOND_STATS_SLOTS     = 64,
    NCOND_STATS_MAX_ROWS  = 4096,
    NCOND_AUTOCAT_COUNT   = 12,
    NCOND_EVAL_TMP_CAP    = 64,
    NCOND_RGB_SHIFT_R     = 16,
    NCOND_RGB_SHIFT_G     = 8,
    NCOND_RGB_BYTE_MASK   = 0xFF,
    NCOND_HEAT_RYG_LO     = 0xF4B6B2u,
    NCOND_HEAT_RYG_MID    = 0xFCE8B2u,
    NCOND_HEAT_RYG_HI     = 0xB7E1CDu,
    NCOND_HEAT_GRN_LO     = 0xF2F9F4u,
    NCOND_HEAT_GRN_HI     = 0x57BB8Au,
    NCOND_HEAT_BLU_LO     = 0xEFF6FCu,
    NCOND_HEAT_BLU_HI     = 0x5B9BD5u,
};

static const f64 NCOND_PCT_DIV  = 100.0;
static const f64 NCOND_HALF_F64 = 0.5;
static const f64 NCOND_TWO_F64  = 2.0;
static const f64 NCOND_SPAN_EPS = 1e-12;
static const u64 NCOND_FNV_OFF  = 14695981039346656037ULL;
static const u64 NCOND_FNV_PRM  = 1099511628211ULL;

typedef struct {
    u32 bg_rgb;
    u32 fg_rgb;
} NoteAutoCatColor;

static const NoteAutoCatColor kNcondAutoCatColors[NCOND_AUTOCAT_COUNT] = {
    { 0xD9EAD3u, 0x165326u }, /* Soft Green */
    { 0xCFE2F3u, 0x144A86u }, /* Soft Blue */
    { 0xFFF2CCu, 0x7A4F01u }, /* Soft Yellow */
    { 0xF4CCCCu, 0x8C1D18u }, /* Soft Red */
    { 0xD9D2E9u, 0x4A257Au }, /* Soft Purple */
    { 0xD0E0E3u, 0x0E525Bu }, /* Soft Teal */
    { 0xFCE5CDu, 0x7F3F00u }, /* Soft Orange */
    { 0xEAD1DCu, 0x741B47u }, /* Soft Rose */
    { 0xC9DAF8u, 0x1C4587u }, /* Soft Indigo */
    { 0xE6F4CBu, 0x3A5F0Bu }, /* Soft Lime */
    { 0xD0F0F5u, 0x0B5369u }, /* Soft Cyan */
    { 0xFFE5B4u, 0x7B4B00u }, /* Soft Amber */
};

typedef struct {
    b32       used;
    u64       last_use;
    u64            edit_gen;
    const NoteDoc *doc_ptr;
    i64            doc_total_bytes;
    u8        delim;
    b32       has_header;
    i32       col_lo, col_hi;
    i64       row_lo, row_hi;
    f64       min_v, max_v, avg_v;
    i32       count;
} NoteCondStatsSlot;

static NoteCondStatsSlot g_ncond_stats[NCOND_STATS_SLOTS];
static u64 g_ncond_stats_clock = 0;

static inline b32 ncond_op_is_auto(NoteCondOp op) {
    return (op >= NCOND_HEATMAP_RYG && op < NCOND_OP_COUNT) ? 1 : 0;
}

static inline b32 ncond_op_is_heatmap(NoteCondOp op) {
    return (op == NCOND_HEATMAP_RYG || op == NCOND_HEATMAP_GREEN || op == NCOND_HEATMAP_BLUE) ? 1 : 0;
}

static inline b32 ncond_parse_cmp_num(Str s, f64 *out_v) {
    Str t = str_trim(s);
    if (t.len <= 0) return 0;
    b32 is_pct = (t.data[t.len - 1] == '%') ? 1 : 0;
    f64 v = 0.0;
    if (!note_tbl_str_is_numeric(t, &v)) return 0;
    if (is_pct) v /= NCOND_PCT_DIV;
    if (out_v) *out_v = v;
    return 1;
}

static inline u32 ncond_lerp_rgb(u32 a, u32 b, f64 t) {
    f64 u = f64_clamp(0.0, t, 1.0);
    i32 ar = (i32)((a >> NCOND_RGB_SHIFT_R) & NCOND_RGB_BYTE_MASK);
    i32 ag = (i32)((a >> NCOND_RGB_SHIFT_G) & NCOND_RGB_BYTE_MASK);
    i32 ab = (i32)(a & NCOND_RGB_BYTE_MASK);
    i32 br = (i32)((b >> NCOND_RGB_SHIFT_R) & NCOND_RGB_BYTE_MASK);
    i32 bg = (i32)((b >> NCOND_RGB_SHIFT_G) & NCOND_RGB_BYTE_MASK);
    i32 bb = (i32)(b & NCOND_RGB_BYTE_MASK);
    u32 r = (u32)i32_clamp(0, (i32)((f64)ar + ((f64)(br - ar)) * u + NCOND_HALF_F64), NCOND_RGB_BYTE_MASK);
    u32 g = (u32)i32_clamp(0, (i32)((f64)ag + ((f64)(bg - ag)) * u + NCOND_HALF_F64), NCOND_RGB_BYTE_MASK);
    u32 bl = (u32)i32_clamp(0, (i32)((f64)ab + ((f64)(bb - ab)) * u + NCOND_HALF_F64), NCOND_RGB_BYTE_MASK);
    return (r << NCOND_RGB_SHIFT_R) | (g << NCOND_RGB_SHIFT_G) | bl;
}

static b32 ncond_get_range_stats(const NoteDoc *doc, u8 delim, b32 has_header,
                                 const NoteSheetCondRule *r, f64 *out_min, f64 *out_max, f64 *out_avg) {
    if (!doc || !r) return 0;
    for (i32 i = 0; i < NCOND_STATS_SLOTS; ++i) {
        NoteCondStatsSlot *s = &g_ncond_stats[i];
        if (s->used && s->edit_gen == doc->edit_gen && s->doc_ptr == doc &&
            s->doc_total_bytes == doc->total_bytes && s->delim == delim && s->has_header == has_header &&
            s->col_lo == r->col_lo && s->col_hi == r->col_hi &&
            s->row_lo == r->row_lo && s->row_hi == r->row_hi) {
            s->last_use = ++g_ncond_stats_clock;
            if (s->count <= 0) return 0;
            if (out_min) *out_min = s->min_v;
            if (out_max) *out_max = s->max_v;
            if (out_avg) *out_avg = s->avg_v;
            return 1;
        }
    }

    i64 total_rows = doc_total_lines(doc);
    i64 r0 = i64_clamp(0, r->row_lo, i64_max(0, total_rows - 1));
    i64 r1 = (r->row_hi < 0) ? (total_rows - 1) : i64_min(r->row_hi, total_rows - 1);
    if (r1 - r0 + 1 > (i64)NCOND_STATS_MAX_ROWS) r1 = r0 + (i64)NCOND_STATS_MAX_ROWS - 1;
    i32 c0 = i32_clamp(0, r->col_lo, NOTE_TBL_MAX_COLS - 1);
    i32 c1 = i32_clamp(c0, r->col_hi, NOTE_TBL_MAX_COLS - 1);

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u8 *tbuf = arena_push_raw(scratch.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cells = arena_push_raw(scratch.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    char ev_buf[NCOND_EVAL_TMP_CAP];

    f64 min_v = 0.0;
    f64 max_v = 0.0;
    f64 sum_v = 0.0;
    i32 cnt = 0;
    for (i64 ri = r0; ri <= r1 && ri < total_rows; ++ri) {
        i64 lr = doc_read_line(doc, ri, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nc = note_tbl_parse_row(str_make(lbuf, (isize)lr), delim, cells, NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
        for (i32 ci = c0; ci <= c1 && ci < nc; ++ci) {
            if (cells[ci].text_len <= 0) continue;
            Str cs = str_make(tbuf + cells[ci].text_off, cells[ci].text_len);
            if (note_sheet_str_is_formula(cs)) {
                Str ev = note_sheet_eval_cell_at_pub(doc, delim, note_sheet_trim_lead(cs),
                                                     ri, ci, has_header, ev_buf, (isize)sizeof(ev_buf));
                if (ev.len <= 0) continue;
                cs = ev;
            }
            f64 v = 0.0;
            if (!ncond_parse_cmp_num(cs, &v)) continue;
            if (cnt == 0 || v < min_v) min_v = v;
            if (cnt == 0 || v > max_v) max_v = v;
            sum_v += v;
            cnt++;
        }
    }
    scratch_end(scratch);

    NoteCondStatsSlot *dst = &g_ncond_stats[0];
    for (i32 i = 0; i < NCOND_STATS_SLOTS; ++i) {
        if (!g_ncond_stats[i].used) {
            dst = &g_ncond_stats[i];
            break;
        }
        if (g_ncond_stats[i].last_use < dst->last_use) dst = &g_ncond_stats[i];
    }
    dst->used = 1;
    dst->last_use = ++g_ncond_stats_clock;
    dst->edit_gen = doc->edit_gen;
    dst->doc_ptr = doc;
    dst->doc_total_bytes = doc->total_bytes;
    dst->delim = delim;
    dst->has_header = has_header;
    dst->col_lo = r->col_lo;
    dst->col_hi = r->col_hi;
    dst->row_lo = r->row_lo;
    dst->row_hi = r->row_hi;
    dst->min_v = min_v;
    dst->max_v = max_v;
    dst->avg_v = (cnt > 0) ? (sum_v / (f64)cnt) : 0.0;
    dst->count = cnt;
    if (cnt <= 0) return 0;
    if (out_min) *out_min = dst->min_v;
    if (out_max) *out_max = dst->max_v;
    if (out_avg) *out_avg = dst->avg_v;
    return 1;
}

static inline u64 ncond_hash_nocase(Str s) {
    u64 h = NCOND_FNV_OFF;
    for (isize i = 0; i < s.len; ++i) {
        h ^= (u64)ascii_lower(s.data[i]);
        h *= NCOND_FNV_PRM;
    }
    return h;
}

static inline b32 ncond_eval_auto_rule(const NoteDoc *doc, u8 delim, b32 has_header,
                                       const NoteSheetCondRule *r, i64 row, i32 col,
                                       Str raw_val, Str display_val,
                                       NoteCellStyle *io_cs, b32 *io_has_cs) {
    if (!r || !io_cs || col < r->col_lo || col > r->col_hi || row < r->row_lo) return 0;
    if (r->row_hi >= 0 && row > r->row_hi) return 0;

    if (r->op == NCOND_AUTO_COLOR) {
        Str key = str_trim(display_val);
        if (key.len <= 0) return 0;
        u64 h = ncond_hash_nocase(key);
        const NoteAutoCatColor *ac = &kNcondAutoCatColors[(usize)(h % (u64)NCOND_AUTOCAT_COUNT)];
        if (io_has_cs && !*io_has_cs) mem_zero(io_cs, sizeof(*io_cs));
        io_cs->bg_rgb = ac->bg_rgb;
        io_cs->fg_rgb = ac->fg_rgb;
        io_cs->flags |= (u16)(NCELL_F_HAS_BG | NCELL_F_HAS_FG);
        if ((r->flags & (u16)NCELL_F_BOLD) != 0u) io_cs->flags |= (u16)NCELL_F_BOLD;
        if (io_has_cs) *io_has_cs = 1;
        return 1;
    }

    f64 cv = 0.0;
    if (!ncond_parse_cmp_num(raw_val.len > 0 ? raw_val : display_val, &cv)) return 0;
    f64 min_v = 0.0;
    f64 max_v = 0.0;
    f64 avg_v = 0.0;
    if (!ncond_get_range_stats(doc, delim, has_header, r, &min_v, &max_v, &avg_v)) return 0;

    if (r->op == NCOND_ABOVE_AVG || r->op == NCOND_BELOW_AVG) {
        b32 hit = (r->op == NCOND_ABOVE_AVG) ? (cv > avg_v) : (cv < avg_v);
        if (!hit) return 0;
        if (io_has_cs && !*io_has_cs) mem_zero(io_cs, sizeof(*io_cs));
        if ((r->flags & (u16)NCELL_F_HAS_BG) != 0u) {
            io_cs->bg_rgb = r->bg_rgb & (u32)NSH_RGB_MASK;
            io_cs->flags |= (u16)NCELL_F_HAS_BG;
        }
        if ((r->flags & (u16)NCELL_F_HAS_FG) != 0u) {
            io_cs->fg_rgb = r->fg_rgb & (u32)NSH_RGB_MASK;
            io_cs->flags |= (u16)NCELL_F_HAS_FG;
        }
        if ((r->flags & (u16)NCELL_F_BOLD) != 0u) io_cs->flags |= (u16)NCELL_F_BOLD;
        if (io_has_cs) *io_has_cs = 1;
        return 1;
    }

    if (ncond_op_is_heatmap(r->op)) {
        f64 span = max_v - min_v;
        f64 t = (span > NCOND_SPAN_EPS) ? f64_clamp(0.0, (cv - min_v) / span, 1.0) : NCOND_HALF_F64;
        u32 bg = 0u;
        if (r->op == NCOND_HEATMAP_RYG) {
            bg = (t <= NCOND_HALF_F64)
                     ? ncond_lerp_rgb(NCOND_HEAT_RYG_LO, NCOND_HEAT_RYG_MID, t * NCOND_TWO_F64)
                     : ncond_lerp_rgb(NCOND_HEAT_RYG_MID, NCOND_HEAT_RYG_HI, (t - NCOND_HALF_F64) * NCOND_TWO_F64);
        } else if (r->op == NCOND_HEATMAP_GREEN) {
            bg = ncond_lerp_rgb(NCOND_HEAT_GRN_LO, NCOND_HEAT_GRN_HI, t);
        } else {
            bg = ncond_lerp_rgb(NCOND_HEAT_BLU_LO, NCOND_HEAT_BLU_HI, t);
        }
        if (io_has_cs && !*io_has_cs) mem_zero(io_cs, sizeof(*io_cs));
        io_cs->bg_rgb = bg & (u32)NSH_RGB_MASK;
        io_cs->flags |= (u16)NCELL_F_HAS_BG;
        io_cs->flags &= (u16)~((u16)NCELL_F_HAS_FG);
        io_cs->fg_rgb = 0u;
        if ((r->flags & (u16)NCELL_F_BOLD) != 0u) io_cs->flags |= (u16)NCELL_F_BOLD;
        if (io_has_cs) *io_has_cs = 1;
        return 1;
    }
    return 0;
}
