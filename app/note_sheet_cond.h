#pragma once

/*
 * app/note_sheet_cond.h — Spreadsheet Conditional Coloring Rule Engine & Popover UI (Pure C11).
 *
 * Evaluates numeric/text/empty conditional rules on static and formula cells, supports live
 * hover/typing preview from the anchored Conditional Coloring popover, and manages rule CRUD.
 * Included by app/note_table_view.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_sheet_style.h"
#include "app/note_sheet_undo.h"
#include "app/note_sheet_heatmap.h"

enum {
    NCOND_PRESET_COUNT = 6, NCOND_MAX_VIS_RULES = 6, NCOND_NUM_OP_COUNT = 7, NCOND_TXT_OP_COUNT = 4,
    NCOND_AUTO_OP_COUNT = 6, NCOND_POP_W_DP = 356, NCOND_POP_MIN_W = 290, NCOND_POP_PAD_DP = 10,
    NCOND_POP_PAD_MIN = 8, NCOND_GAP_DP = 6, NCOND_GAP_MIN = 4, NCOND_SGAP_DP = 4, NCOND_SGAP_MIN = 3,
    NCOND_HDR_H_DP = 24, NCOND_HDR_MIN_H = 20, NCOND_CTRL_H_DP = 24, NCOND_CTRL_MIN_H = 20,
    NCOND_PILL_H_DP = 22, NCOND_PILL_MIN_H = 18, NCOND_CHIP_SZ_DP = 22, NCOND_CHIP_MIN_SZ = 18,
    NCOND_RULE_H_DP = 22, NCOND_RULE_MIN_H = 18, NCOND_DOT_SZ_DP = 10, NCOND_DOT_MIN_SZ = 8,
    NCOND_BTN_PAD_DP = 12, NCOND_BTN_PAD_MIN = 8, NCOND_SHAD_LAY = 4, NCOND_SHAD_ALPHA = 44,
    NCOND_RULE_STR_CAP = 96, NCOND_VAL_DISP_MAX = 18, NCOND_AND_W_DP = 28, NCOND_AND_MIN_W = 22,
    NCOND_FOOTER_H_DP = 16, NCOND_FOOTER_MIN_H = 14, NCOND_CHEV_DP = 10, NCOND_CHEV_MIN = 8,
    NCOND_CHEV_GAP_DP = 3, NCOND_CHEV_GAP_MIN = 2, NCOND_FILTER_W_DP = 118, NCOND_FILTER_MIN_W = 72,
    NCOND_COL_LBL_W_DP = 72, NCOND_COL_LBL_MIN_W = 56,
};

static const f64 NCOND_EQ_EPS = 1e-9;

typedef struct {
    u32         bg_rgb;
    u32         fg_rgb;
    const char *name;
} NoteCondPreset;

static const NoteCondPreset kNcondPresets[NCOND_PRESET_COUNT] = {
    { 0xD9EAD3u, 0x165326u, "Soft Green"  },
    { 0xFFF2CCu, 0x7A4F01u, "Soft Yellow" },
    { 0xF4CCCCu, 0x8C1D18u, "Soft Red"    },
    { 0xCFE2F3u, 0x144A86u, "Soft Blue"   },
    { 0xD9D2E9u, 0x4A257Au, "Soft Purple" },
    { 0xD0E0E3u, 0x0E525Bu, "Soft Teal"   },
};

static const char *const kNcondOpLabels[NCOND_OP_COUNT] = {
    ">", ">=", "<", "<=", "=", "!=", "Between", "Contains", "Text =", "Empty", "Not Empty",
    "Heatmap", "Green", "Blue", "Auto-Color", "> Avg", "< Avg",
};

typedef struct {
    NoteCondOp op;
    u8         scope_sel, preset_idx, pad;
    b32        bold, has_header;
    i32        hover_chip, focus_box, target_col, sel_c0, sel_c1;
    i64        sel_r0, sel_r1;
    TextBox    val_a, val_b;
} NoteCondUiState;

static inline void ncond_ui_free(void *p) { os_mem_free(p); }

static inline NoteCondUiState *note_sheet_cond_ui_ensure(NoteSheetStyles *st) {
    if (!st) return 0;
    if (!st->cond_ui) {
        NoteCondUiState *cui = (NoteCondUiState *)os_mem_calloc(1, sizeof(NoteCondUiState));
        if (!cui) return 0;
        cui->op = NCOND_GT;
        cui->hover_chip = IDX_NONE;
        st->cond_ui = cui;
        st->free_cond_ui = ncond_ui_free;
    }
    return (NoteCondUiState *)st->cond_ui;
}

/* ---- Rule Engine Helpers ---- */

static inline b32 ncond_op_needs_val(NoteCondOp op) { return (op != NCOND_EMPTY && op != NCOND_NON_EMPTY && !ncond_op_is_auto(op)) ? 1 : 0; }
static inline b32 ncond_op_is_numeric(NoteCondOp op) { return (op <= NCOND_BETWEEN) ? 1 : 0; }
static inline b32 ncond_op_uses_own_colors(NoteCondOp op) { return (ncond_op_is_heatmap(op) || op == NCOND_AUTO_COLOR) ? 1 : 0; }

static inline void ncond_copy_val(char *dst, isize cap, Str src) {
    if (!dst || cap <= 0) return;
    isize n = isize_clamp(0, src.len, cap - 1);
    if (n > 0 && src.data) mem_copy(dst, src.data, (usize)n);
    dst[n] = 0;
}

static inline b32 note_sheet_cond_add_rule(NoteSheetStyles *st, const NoteSheetCondRule *rule) {
    if (!st || !rule || rule->op >= NCOND_OP_COUNT) return 0;
    if (st->cond_count >= NCOND_MAX_RULES) return 0;
    if (st->cond_count >= st->cond_cap) {
        i32 ncap = (st->cond_cap > 0) ? i32_min(NCOND_MAX_RULES, st->cond_cap * 2) : NCOND_INIT_CAP;
        NoteSheetCondRule *nr = (NoteSheetCondRule *)os_mem_realloc(st->cond_rules,
                                                                    (usize)ncap * sizeof(NoteSheetCondRule));
        if (!nr) return 0;
        st->cond_rules = nr;
        st->cond_cap = ncap;
    }
    NoteSheetCondRule r = *rule;
    i32 c0 = i32_clamp(0, i32_min(r.col_lo, r.col_hi), NOTE_TBL_MAX_COLS - 1);
    i32 c1 = i32_clamp(c0, i32_max(r.col_lo, r.col_hi), NOTE_TBL_MAX_COLS - 1);
    r.col_lo = c0;
    r.col_hi = c1;
    if (r.row_lo < 0) r.row_lo = 0;
    if (r.row_hi >= 0 && r.row_hi < r.row_lo) {
        i64 t = r.row_lo;
        r.row_lo = r.row_hi;
        r.row_hi = t;
    }
    r.bg_rgb &= (u32)NSH_RGB_MASK;
    r.fg_rgb &= (u32)NSH_RGB_MASK;
    r.flags &= (u16)(NCELL_F_HAS_BG | NCELL_F_HAS_FG | NCELL_F_BOLD);
    r.val_a[NCOND_VAL_CAP - 1] = 0;
    r.val_b[NCOND_VAL_CAP - 1] = 0;
    st->cond_rules[st->cond_count++] = r;
    return 1;
}

static inline b32 note_sheet_cond_remove_rule(NoteSheetStyles *st, i32 idx) {
    if (!st || !st->cond_rules || idx < 0 || idx >= st->cond_count) return 0;
    i32 tail = st->cond_count - 1 - idx;
    if (tail > 0) {
        mem_move(&st->cond_rules[idx], &st->cond_rules[idx + 1], (usize)tail * sizeof(NoteSheetCondRule));
    }
    st->cond_count--;
    return 1;
}

static inline i32 note_sheet_cond_clear_col(NoteSheetStyles *st, i32 col) {
    if (!st || !st->cond_rules || st->cond_count <= 0) return 0;
    i32 out_n = 0;
    i32 removed = 0;
    for (i32 i = 0; i < st->cond_count; ++i) {
        const NoteSheetCondRule *r = &st->cond_rules[i];
        if (col >= r->col_lo && col <= r->col_hi) {
            removed++;
            continue;
        }
        st->cond_rules[out_n++] = *r;
    }
    st->cond_count = out_n;
    return removed;
}

static inline i32 note_sheet_cond_count_for_col(const NoteSheetStyles *st, i32 col) {
    if (!st || !st->cond_rules || st->cond_count <= 0 || col < 0) return 0;
    i32 cnt = 0;
    for (i32 i = 0; i < st->cond_count; ++i) {
        if (col >= st->cond_rules[i].col_lo && col <= st->cond_rules[i].col_hi) cnt++;
    }
    return cnt;
}

static inline b32 ncond_rule_matches(const NoteSheetCondRule *r, i64 row, i32 col, Str display_val) {
    if (!r) return 0;
    if (col < r->col_lo || col > r->col_hi) return 0;
    if (row < r->row_lo) return 0;
    if (r->row_hi >= 0 && row > r->row_hi) return 0;
    if (r->op == NCOND_EMPTY) return (str_trim(display_val).len == 0) ? 1 : 0;
    if (r->op == NCOND_NON_EMPTY) return (str_trim(display_val).len > 0) ? 1 : 0;
    Str va = str_from_cstr(r->val_a);
    if (r->op == NCOND_CONTAINS) {
        if (va.len <= 0) return 0;
        return str_contains_nocase(display_val, va);
    }
    if (r->op == NCOND_TEXT_EQ) {
        Str vt = str_trim(va);
        if (vt.len <= 0) return 0;
        return str_eq_nocase(str_trim(display_val), vt);
    }
    f64 cv = 0.0;
    f64 a = 0.0;
    if (!ncond_parse_cmp_num(display_val, &cv) || !ncond_parse_cmp_num(va, &a)) return 0;
    if (r->op == NCOND_GT) return (cv > a) ? 1 : 0;
    if (r->op == NCOND_GE) return (cv >= a - NCOND_EQ_EPS) ? 1 : 0;
    if (r->op == NCOND_LT) return (cv < a) ? 1 : 0;
    if (r->op == NCOND_LE) return (cv <= a + NCOND_EQ_EPS) ? 1 : 0;
    if (r->op == NCOND_EQ) {
        f64 d = cv - a;
        return (d >= -NCOND_EQ_EPS && d <= NCOND_EQ_EPS) ? 1 : 0;
    }
    if (r->op == NCOND_NE) {
        f64 d = cv - a;
        return (d < -NCOND_EQ_EPS || d > NCOND_EQ_EPS) ? 1 : 0;
    }
    if (r->op == NCOND_BETWEEN) {
        f64 b = 0.0;
        if (!ncond_parse_cmp_num(str_from_cstr(r->val_b), &b)) return 0;
        f64 lo = (a <= b) ? a : b;
        f64 hi = (a <= b) ? b : a;
        return (cv >= lo - NCOND_EQ_EPS && cv <= hi + NCOND_EQ_EPS) ? 1 : 0;
    }
    return 0;
}

static inline void ncond_apply_rule(const NoteSheetCondRule *r, NoteCellStyle *io_cs, b32 *io_has_cs) {
    if (!r || !io_cs) return;
    if (io_has_cs && !*io_has_cs) mem_zero(io_cs, sizeof(*io_cs));
    if ((r->flags & (u16)NCELL_F_HAS_BG) != 0u) {
        io_cs->bg_rgb = r->bg_rgb & (u32)NSH_RGB_MASK;
        io_cs->flags |= (u16)NCELL_F_HAS_BG;
        if ((r->flags & (u16)NCELL_F_HAS_FG) == 0u) {
            io_cs->flags &= (u16)~((u16)NCELL_F_HAS_FG);
            io_cs->fg_rgb = 0u;
        }
    }
    if ((r->flags & (u16)NCELL_F_HAS_FG) != 0u) {
        io_cs->fg_rgb = r->fg_rgb & (u32)NSH_RGB_MASK;
        io_cs->flags |= (u16)NCELL_F_HAS_FG;
    }
    if ((r->flags & (u16)NCELL_F_BOLD) != 0u) {
        io_cs->flags |= (u16)NCELL_F_BOLD;
    }
    if (io_has_cs) *io_has_cs = 1;
}

static inline b32 ncond_build_ui_rule(const NoteCondUiState *cui, b32 use_hover, NoteSheetCondRule *out) {
    if (!cui || !out) return 0;
    mem_zero(out, sizeof(*out));
    out->op = cui->op;
    if (cui->scope_sel) {
        out->col_lo = cui->sel_c0;
        out->col_hi = cui->sel_c1;
        out->row_lo = cui->sel_r0;
        out->row_hi = cui->sel_r1;
    } else {
        out->col_lo = cui->target_col;
        out->col_hi = cui->target_col;
        out->row_lo = cui->has_header ? 1 : 0;
        out->row_hi = -1;
    }
    i32 pi = (use_hover && !ncond_op_uses_own_colors(cui->op) && cui->hover_chip >= 0 && cui->hover_chip < NCOND_PRESET_COUNT)
             ? cui->hover_chip : i32_clamp(0, (i32)cui->preset_idx, NCOND_PRESET_COUNT - 1);
    if (cui->op == NCOND_HEATMAP_RYG) {
        out->bg_rgb = NCOND_HEAT_RYG_HI;
        out->fg_rgb = NSH_INK_DARK_RGB;
    } else if (cui->op == NCOND_HEATMAP_GREEN) {
        out->bg_rgb = NCOND_HEAT_GRN_HI;
        out->fg_rgb = NSH_INK_DARK_RGB;
    } else if (cui->op == NCOND_HEATMAP_BLUE) {
        out->bg_rgb = NCOND_HEAT_BLU_HI;
        out->fg_rgb = NSH_INK_DARK_RGB;
    } else if (cui->op == NCOND_AUTO_COLOR) {
        out->bg_rgb = kNcondAutoCatColors[0].bg_rgb;
        out->fg_rgb = kNcondAutoCatColors[0].fg_rgb;
    } else {
        out->bg_rgb = kNcondPresets[pi].bg_rgb;
        out->fg_rgb = kNcondPresets[pi].fg_rgb;
    }
    out->flags = (u16)(NCELL_F_HAS_BG | NCELL_F_HAS_FG | (cui->bold ? NCELL_F_BOLD : 0u));
    Str va = textbox_str(&cui->val_a);
    Str vb = textbox_str(&cui->val_b);
    ncond_copy_val(out->val_a, NCOND_VAL_CAP, va);
    ncond_copy_val(out->val_b, NCOND_VAL_CAP, vb);

    if (cui->op == NCOND_EMPTY || cui->op == NCOND_NON_EMPTY || ncond_op_is_auto(cui->op)) return 1;
    if (cui->op == NCOND_CONTAINS || cui->op == NCOND_TEXT_EQ) {
        return (str_trim(va).len > 0) ? 1 : 0;
    }
    f64 na = 0.0;
    if (!ncond_parse_cmp_num(va, &na)) return 0;
    if (cui->op == NCOND_BETWEEN) {
        f64 nb = 0.0;
        if (!ncond_parse_cmp_num(vb, &nb)) return 0;
    }
    return 1;
}

static inline b32 note_sheet_cond_eval_cell_ex(const NoteDoc *doc, u8 delim, b32 has_header,
                                               const NoteSheetStyles *st, i64 row, i32 col,
                                               Str raw_val, Str display_val,
                                               NoteCellStyle *io_cs, b32 *io_has_cs) {
    if (!st || !io_cs) return 0;
    Str cmp_val = (raw_val.len > 0) ? raw_val : display_val;
    b32 matched = 0;
    for (i32 i = 0; i < st->cond_count; ++i) {
        const NoteSheetCondRule *r = &st->cond_rules[i];
        if (ncond_op_is_auto(r->op)) {
            if (ncond_eval_auto_rule(doc, delim, has_header, r, row, col, cmp_val, display_val, io_cs, io_has_cs)) {
                matched = 1;
            }
        } else {
            Str v = ncond_op_is_numeric(r->op) ? cmp_val : display_val;
            if (ncond_rule_matches(r, row, col, v)) {
                ncond_apply_rule(r, io_cs, io_has_cs);
                matched = 1;
            }
        }
    }
    if (st->color_menu == NSH_MENU_COND && st->cond_ui) {
        NoteSheetCondRule prev;
        if (ncond_build_ui_rule((const NoteCondUiState *)st->cond_ui, 1, &prev)) {
            if (ncond_op_is_auto(prev.op)) {
                if (ncond_eval_auto_rule(doc, delim, has_header, &prev, row, col, cmp_val, display_val, io_cs, io_has_cs)) {
                    matched = 1;
                }
            } else {
                Str v = ncond_op_is_numeric(prev.op) ? cmp_val : display_val;
                if (ncond_rule_matches(&prev, row, col, v)) {
                    ncond_apply_rule(&prev, io_cs, io_has_cs);
                    matched = 1;
                }
            }
        }
    }
    return matched;
}

static inline b32 note_sheet_cond_eval_cell(const NoteSheetStyles *st, i64 row, i32 col, Str display_val,
                                            NoteCellStyle *io_cs, b32 *io_has_cs) {
    return note_sheet_cond_eval_cell_ex(0, ',', 1, st, row, col, display_val, display_val, io_cs, io_has_cs);
}

/* ---- Summary Formatting & UI Sync ---- */

static Str ncond_format_rule_summary(Arena *a, const NoteSheetCondRule *r) {
    char a0[NOTE_TBL_ALPHA_BUF_CAP];
    char a1[NOTE_TBL_ALPHA_BUF_CAP];
    Str c0 = note_tbl_col_alpha_label(r->col_lo, a0, (isize)sizeof(a0));
    Str scope = STR_EMPTY;
    if (r->row_hi < 0) {
        if (r->col_lo == r->col_hi) {
            scope = str_fmt(a, "Col %.*s", (i32)c0.len, c0.cdata);
        } else {
            Str c1 = note_tbl_col_alpha_label(r->col_hi, a1, (isize)sizeof(a1));
            scope = str_fmt(a, "Cols %.*s:%.*s", (i32)c0.len, c0.cdata, (i32)c1.len, c1.cdata);
        }
    } else {
        Str c1 = note_tbl_col_alpha_label(r->col_hi, a1, (isize)sizeof(a1));
        if (r->row_lo == r->row_hi && r->col_lo == r->col_hi) {
            scope = str_fmt(a, "%.*s%lld", (i32)c0.len, c0.cdata, r->row_lo + 1);
        } else {
            scope = str_fmt(a, "%.*s%lld:%.*s%lld", (i32)c0.len, c0.cdata, r->row_lo + 1,
                            (i32)c1.len, c1.cdata, r->row_hi + 1);
        }
    }
    if (r->op == NCOND_EMPTY) return str_fmt(a, "%.*s is empty", (i32)scope.len, scope.cdata);
    if (r->op == NCOND_NON_EMPTY) return str_fmt(a, "%.*s not empty", (i32)scope.len, scope.cdata);
    if (ncond_op_is_auto(r->op)) {
        return str_fmt(a, "%.*s %s", (i32)scope.len, scope.cdata, kNcondOpLabels[r->op]);
    }
    Str va = str_from_cstr(r->val_a);
    if (va.len > NCOND_VAL_DISP_MAX) va = str_slice(va, 0, NCOND_VAL_DISP_MAX);
    if (r->op == NCOND_BETWEEN) {
        Str vb = str_from_cstr(r->val_b);
        if (vb.len > NCOND_VAL_DISP_MAX) vb = str_slice(vb, 0, NCOND_VAL_DISP_MAX);
        return str_fmt(a, "%.*s %.*s..%.*s", (i32)scope.len, scope.cdata,
                       (i32)va.len, va.cdata, (i32)vb.len, vb.cdata);
    }
    if (r->op == NCOND_CONTAINS) {
        return str_fmt(a, "%.*s contains \"%.*s\"", (i32)scope.len, scope.cdata, (i32)va.len, va.cdata);
    }
    if (r->op == NCOND_TEXT_EQ) {
        return str_fmt(a, "%.*s = \"%.*s\"", (i32)scope.len, scope.cdata, (i32)va.len, va.cdata);
    }
    const char *op_s = (r->op < NCOND_OP_COUNT) ? kNcondOpLabels[r->op] : "=";
    return str_fmt(a, "%.*s %s %.*s", (i32)scope.len, scope.cdata, op_s, (i32)va.len, va.cdata);
}

static void note_sheet_cond_sync_scope(NoteCondUiState *cui, const NoteTableState *ts,
                                       i32 active_col, i64 r0, i32 c0, i64 r1, i32 c1) {
    if (!cui || !ts) return;
    cui->target_col = i32_clamp(0, active_col, i32_max(0, ts->col_count - 1));
    cui->sel_r0 = r0;
    cui->sel_c0 = c0;
    cui->sel_r1 = r1;
    cui->sel_c1 = c1;
    cui->has_header = ts->has_header;
}

static void note_sheet_cond_sync_open(NoteSheetStyles *st, const NoteTab *tab,
                                      const NoteTableState *ts, i32 active_col) {
    NoteCondUiState *cui = note_sheet_cond_ui_ensure(st);
    if (!cui || !ts) return;
    const NoteDoc *doc = note_tbl_doc_const(tab);
    i64 total_rows = i64_max(1, doc ? doc_total_lines(doc) : 1);
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
    note_sheet_cond_sync_scope(cui, ts, active_col, r0, c0, r1, c1);
    b32 multi_cell = ((r1 > r0 || c1 > c0) && table_col_h_is_nil(ts->col_selected)) ? 1 : 0;
    cui->scope_sel = multi_cell ? 1u : 0u;
    cui->hover_chip = IDX_NONE;
    cui->focus_box = 0;
}

static b32 ncond_commit_ui_rule(NoteApp *app, NoteTab *tab, NoteSheetStyles *st, NoteCondUiState *cui) {
    if (!tab || !st || !cui) return 0;
    NoteSheetCondRule rule;
    if (!ncond_build_ui_rule(cui, 0, &rule)) return 0;
    i32 prev_cnt = st->cond_count;
    NoteSheetCondRule *prev_snap = (prev_cnt > 0 && st->cond_rules)
                                       ? (NoteSheetCondRule *)os_mem_alloc((usize)prev_cnt * sizeof(NoteSheetCondRule)) : 0;
    if (prev_snap) mem_copy(prev_snap, st->cond_rules, (usize)prev_cnt * sizeof(NoteSheetCondRule));
    if (!note_sheet_cond_add_rule(st, &rule)) {
        os_mem_free(prev_snap);
        if (app) note_app_set_status(app, "Conditional rule limit reached (64)");
        return 0;
    }
    note_sheet_undo_push_conds(tab, st, prev_snap, prev_cnt);
    os_mem_free(prev_snap);
    textbox_clear(&cui->val_a);
    textbox_clear(&cui->val_b);
    cui->focus_box = 0;
    tab->doc.dirty = 1;
    if (app) {
        Str sum = ncond_format_rule_summary(&app->frame, &rule);
        note_app_set_status_fmt(app, "Added conditional rule: %.*s", (i32)sum.len, sum.cdata);
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
    }
    return 1;
}

/* ---- Keyboard Input Routing When Cond Popover Is Open ---- */

static void note_sheet_cond_handle_keys(NoteApp *app, NoteTab *tab, const NoteTableState *ts,
                                        NoteSheetStyles *st, const OS_Input *inp, i64 total_rows,
                                        b32 *out_redraw) {
    if (!app || !tab || !st || !inp) return;
    NoteCondUiState *cui = note_sheet_cond_ui_ensure(st);
    if (!cui) return;
    i64 r0 = 0, r1 = 0;
    i32 c0 = 0, c1 = 0;
    note_tbl_sel_bounds(ts, total_rows, &r0, &c0, &r1, &c1);
    i32 act_col = (table_col_h_is_valid(ts->col_selected) && table_col_h_to_idx0(ts->col_selected) < ts->col_count) ? table_col_h_to_idx0(ts->col_selected) : ts->cur_col;
    note_sheet_cond_sync_scope(cui, ts, act_col, r0, c0, r1, c1);

    for (isize ki = 0; ki < inp->key_count; ++ki) {
        OS_Key k = inp->keys[ki].key;
        if (k == OS_KEY_ESCAPE) {
            st->color_menu = NSH_MENU_NONE;
            st->hover_swatch = 0;
            cui->hover_chip = IDX_NONE;
            *out_redraw = 1;
            return;
        }
        if (k == OS_KEY_TAB && cui->op == NCOND_BETWEEN) {
            cui->focus_box = 1 - cui->focus_box;
            app->caret_blink_epoch = app->last_time_sec;
            app->caret_visible = 1;
            *out_redraw = 1;
            return;
        }
    }

    if (!ncond_op_needs_val(cui->op)) {
        for (isize ki = 0; ki < inp->key_count; ++ki) {
            if (inp->keys[ki].key == OS_KEY_RETURN) {
                (void)ncond_commit_ui_rule(app, tab, st, cui);
                *out_redraw = 1;
                return;
            }
        }
        return;
    }

    TextBox *tb = (cui->op == NCOND_BETWEEN && cui->focus_box == 1) ? &cui->val_b : &cui->val_a;
    b32 submit = 0;
    b32 chg = textbox_handle_input(tb, inp, &app->frame, &submit);
    if (chg || inp->key_count > 0) {
        app->caret_blink_epoch = app->last_time_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
        if (chg) app->immediate_redraw = 1;
    }
    if (submit) {
        (void)ncond_commit_ui_rule(app, tab, st, cui);
        *out_redraw = 1;
    }
}

/* ---- Popover Layout & Rendering ---- */

static void ncond_draw_op_row(NoteUi *ui, NoteCondUiState *cui, Rect row, i32 f11, i32 sgap,
                              i32 start_op, i32 count) {
    if (count <= 0 || row.w <= 0) return;
    i32 total_w = 0;
    i32 widths[NCOND_NUM_OP_COUNT];
    i32 btn_pad = ui_sc(ui->f.scale, (f32)NCOND_BTN_PAD_DP, NCOND_BTN_PAD_MIN);
    for (i32 i = 0; i < count && i < NCOND_NUM_OP_COUNT; ++i) {
        Str lbl = str_from_cstr(kNcondOpLabels[start_op + i]);
        widths[i] = os_text_width(OS_FONT_BOLD, f11, lbl) + btn_pad;
        total_w += widths[i];
    }
    i32 gaps_w = sgap * i32_max(0, count - 1);
    i32 avail = i32_max(1, row.w - gaps_w);
    i32 extra = i32_max(0, avail - total_w);
    i32 x = row.x;
    for (i32 i = 0; i < count && i < NCOND_NUM_OP_COUNT; ++i) {
        i32 op_id = start_op + i;
        i32 w = widths[i] + extra / count + ((i < (extra % count)) ? 1 : 0);
        if (total_w > avail) w = (widths[i] * avail) / i32_max(1, total_w);
        if (i == count - 1) w = i32_max(1, row.x + row.w - x);
        Rect pr = rect_make(x, row.y, i32_max(1, w), row.h);
        x += w + sgap;
        b32 is_cur = (cui->op == (NoteCondOp)op_id) ? 1 : 0;
        if (ui_button(&ui->f, pr, str_from_cstr(kNcondOpLabels[op_id]), f11, 1, is_cur, is_cur, 0).clicked) {
            cui->op = (NoteCondOp)op_id;
            if (cui->op != NCOND_BETWEEN) cui->focus_box = 0;
            ui->app->focus = FOCUS_EDITOR;
            *ui->f.needs_redraw = 1;
            ui->app->immediate_redraw = 1;
        }
    }
}

static void note_sheet_cond_draw_popover(NoteUi *ui, NoteTab *tab, NoteTableState *ts,
                                         NoteSheetStyles *st, Rect ed_r,
                                         i64 r0, i32 c0, i64 r1, i32 c1) {
    if (!ui || !tab || !ts || !st) return;
    NoteCondUiState *cui = note_sheet_cond_ui_ensure(st);
    if (!cui) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;

    i32 act_col = (table_col_h_is_valid(ts->col_selected) && table_col_h_to_idx0(ts->col_selected) < ts->col_count) ? table_col_h_to_idx0(ts->col_selected) : ts->cur_col;
    note_sheet_cond_sync_scope(cui, ts, act_col, r0, c0, r1, c1);

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, (f32)NCOND_POP_PAD_DP, NCOND_POP_PAD_MIN), gap = ui_sc(z, (f32)NCOND_GAP_DP, NCOND_GAP_MIN);
    i32 sgap = ui_sc(z, (f32)NCOND_SGAP_DP, NCOND_SGAP_MIN), hdr_h = ui_sc(z, (f32)NCOND_HDR_H_DP, NCOND_HDR_MIN_H);
    i32 ctrl_h = ui_sc(z, (f32)NCOND_CTRL_H_DP, NCOND_CTRL_MIN_H), pill_h = ui_sc(z, (f32)NCOND_PILL_H_DP, NCOND_PILL_MIN_H);
    i32 chip_sz = ui_sc(z, (f32)NCOND_CHIP_SZ_DP, NCOND_CHIP_MIN_SZ), rule_h = ui_sc(z, (f32)NCOND_RULE_H_DP, NCOND_RULE_MIN_H);
    i32 foot_h = ui_sc(z, (f32)NCOND_FOOTER_H_DP, NCOND_FOOTER_MIN_H);
    i32 pop_w = i32_min(ui_sc(z, (f32)NCOND_POP_W_DP, NCOND_POP_MIN_W), i32_max(NCOND_POP_MIN_W, ed_r.w - pad * 2));
    b32 has_val = ncond_op_needs_val(cui->op);

    i32 base_h = pad * 2 + hdr_h + gap + pill_h + sgap + pill_h + sgap + pill_h + gap +
                 (has_val ? (ctrl_h + gap) : 0) + chip_sz + gap + ctrl_h;
    i32 vis_rules = i32_min(st->cond_count, NCOND_MAX_VIS_RULES);
    i32 max_pop_h = i32_max(base_h, ed_r.h - pad * 2);
    while (vis_rules > 0) {
        i32 extra_more = (st->cond_count > vis_rules) ? (sgap + foot_h) : 0;
        i32 rules_h = gap + 1 + gap + vis_rules * rule_h + i32_max(0, vis_rules - 1) * 2 + extra_more;
        if (base_h + rules_h <= max_pop_h) break;
        vis_rules--;
    }
    b32 show_more = (st->cond_count > vis_rules && vis_rules > 0) ? 1 : 0;
    i32 rules_block_h = (vis_rules > 0)
                        ? (gap + 1 + gap + vis_rules * rule_h + i32_max(0, vis_rules - 1) * 2 +
                           (show_more ? (sgap + foot_h) : 0)) : 0;
    i32 pop_h = base_h + rules_block_h;

    Rect anc = st->cond_btn_r;
    i32 min_x = ed_r.x + NCOND_SGAP_MIN;
    i32 max_x = i32_max(min_x, ed_r.x + ed_r.w - pop_w - NCOND_SGAP_MIN);
    i32 pref_x = (anc.w > 0) ? (anc.x + anc.w - pop_w) : max_x;
    i32 px = i32_clamp(min_x, pref_x, max_x);
    /* Shift popover clear of active column / selection X span when space allows */
    {
        f32 dpi = editor_dpi(app);
        i32 fpx = editor_font_px(app);
        const NoteDoc *doc = note_tbl_doc_const(tab);
        i64 total_rows = i64_max(1, doc ? doc_total_lines(doc) : 1);
        i32 gutter_w = note_table_calc_gutter_w(total_rows, fpx, dpi, NTBL_GUTTER_W_DP, NTBL_GUTTER_MIN_W,
                                                NTBL_GUTTER_PAD_X_DP, NTBL_GUTTER_PAD_MIN, NTBL_GUTTER_MIN_DIGS);
        i32 col_lo = cui->scope_sel ? i32_clamp(0, c0, i32_max(0, ts->col_count - 1)) : cui->target_col;
        i32 col_hi = cui->scope_sel ? i32_clamp(col_lo, c1, i32_max(0, ts->col_count - 1)) : cui->target_col;
        NoteTblUxExt *ux = note_tbl_ux_ext_get(ts);
        b32 pin0 = (ux && ux->freeze_col0 && ts->col_count > 1 && ts->scroll_x > 0 && col_lo == 0) ? 1 : 0;
        i32 def_cw = ui_sc(dpi, (f32)NTBL_DEF_COL_W_DP, NTBL_MIN_COL_W_DP);
        i32 cx0 = ed_r.x + gutter_w + (pin0 ? 0 : (note_table_col_x(ts->col_widths, ts->col_count, col_lo) - ts->scroll_x));
        i32 hi_w = (col_hi < ts->col_count && ts->col_widths[col_hi] > 0) ? ts->col_widths[col_hi] : def_cw;
        i32 cx1 = ed_r.x + gutter_w + ((pin0 && col_hi == 0) ? 0 : (note_table_col_x(ts->col_widths, ts->col_count, col_hi) - ts->scroll_x)) + hi_w;
        if (px < cx1 && px + pop_w > cx0) {
            i32 right_x = cx1 + gap;
            i32 left_x = cx0 - gap - pop_w;
            if (right_x <= max_x) px = i32_max(min_x, right_x);
            else if (left_x >= min_x) px = i32_min(max_x, left_x);
        }
    }
    i32 min_y = ed_r.y + NCOND_SGAP_MIN;
    i32 max_y = i32_max(min_y, ed_r.y + ed_r.h - pop_h - NCOND_SGAP_MIN);
    i32 pref_y = (anc.h > 0) ? (anc.y + anc.h + NCOND_SGAP_MIN) : min_y;
    i32 py = i32_clamp(min_y, pref_y, max_y);
    Rect pop_r = rect_make(px, py, pop_w, pop_h);

    b32 close_menu = ((inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) &&
                      !ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y) &&
                      !ui_region_contains(anc, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
    for (isize ki = 0; ki < inp->key_count; ++ki) {
        if (inp->keys[ki].key == OS_KEY_ESCAPE) close_menu = 1;
    }

    i32 new_hover_chip = IDX_NONE;
    i32 remove_idx = IDX_NONE;
    b32 do_add = 0;
    b32 do_clear_col = 0;

    UI_VERIFY_LAYER(c, UI_LAYER_OVERLAY);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("sheet_cond_pop"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, NCOND_SHAD_LAY, NCOND_SHAD_ALPHA);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);

    Rect body = rect_pad(pop_r, pad);

    /* Row 1: Header + Column / Selection scope toggle */
    Rect hdr_r = rect_cut_top(&body, hdr_h);
    (void)rect_cut_top(&body, gap);
    i32 bpad = ui_sc(z, (f32)NCOND_BTN_PAD_DP, NCOND_BTN_PAD_MIN);
    i32 sel_bw = os_text_width(OS_FONT_BOLD, f11, STR("Selection")) + bpad;
    i32 col_bw = os_text_width(OS_FONT_BOLD, f11, STR("Column")) + bpad;
    Rect sel_r = rect_cut_right(&hdr_r, sel_bw);
    (void)rect_cut_right(&hdr_r, sgap);
    Rect col_r = rect_cut_right(&hdr_r, col_bw);
    (void)rect_cut_right(&hdr_r, gap);

    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    Str title = note_tbl_common_fit_cell(&app->frame, OS_FONT_BOLD, f12, STR("Conditional Coloring"), i32_max(0, hdr_r.w));
    canvas_push_clip(c, hdr_r);
    draw_text(c, OS_FONT_BOLD, f12, hdr_r.x, hdr_r.y + (hdr_r.h - fm12.line_height) / 2, title, th->text);
    canvas_pop_clip(c);

    if (ui_button(&ui->f, col_r, STR("Column"), f11, 1, !cui->scope_sel, !cui->scope_sel, 0).clicked) {
        cui->scope_sel = 0u;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    if (ui_button(&ui->f, sel_r, STR("Selection"), f11, 1, cui->scope_sel, cui->scope_sel, 0).clicked) {
        cui->scope_sel = 1u;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }

    /* Row 2: Operator pills (2a = numeric, 2b = text/empty, 2c = heatmaps/auto-color/avg) */
    Rect op_r1 = rect_cut_top(&body, pill_h);
    (void)rect_cut_top(&body, sgap);
    Rect op_r2 = rect_cut_top(&body, pill_h);
    (void)rect_cut_top(&body, sgap);
    Rect op_r3 = rect_cut_top(&body, pill_h);
    (void)rect_cut_top(&body, gap);
    ncond_draw_op_row(ui, cui, op_r1, f11, sgap, 0, NCOND_NUM_OP_COUNT);
    ncond_draw_op_row(ui, cui, op_r2, f11, sgap, NCOND_NUM_OP_COUNT, NCOND_TXT_OP_COUNT);
    ncond_draw_op_row(ui, cui, op_r3, f11, sgap, NCOND_NUM_OP_COUNT + NCOND_TXT_OP_COUNT, NCOND_AUTO_OP_COUNT);

    /* Row 3: Value input TextBox(es) */
    if (has_val) {
        Rect val_r = rect_cut_top(&body, ctrl_h);
        (void)rect_cut_top(&body, gap);
        b32 pop_foc = (app->focus == FOCUS_EDITOR && app->popover == POP_NONE) ? 1 : 0;
        if (cui->op == NCOND_BETWEEN) {
            i32 and_w = ui_sc(z, (f32)NCOND_AND_W_DP, NCOND_AND_MIN_W);
            i32 box_w = i32_max(1, (val_r.w - and_w - sgap * 2) / 2);
            Rect ra = rect_cut_left(&val_r, box_w);
            (void)rect_cut_left(&val_r, sgap);
            Rect mid_r = rect_cut_left(&val_r, and_w);
            (void)rect_cut_left(&val_r, sgap);
            Rect rb = val_r;
            if (ui_textbox(&ui->f, ra, &cui->val_a, STR("Min"), pop_foc && cui->focus_box == 0)) {
                cui->focus_box = 0;
                app->focus = FOCUS_EDITOR;
                *ui->f.needs_redraw = 1;
            }
            OS_FontMetrics fm11_r = os_font_metrics(OS_FONT_REGULAR, f11);
            Str and_s = STR("and");
            i32 aw = os_text_width(OS_FONT_REGULAR, f11, and_s);
            canvas_push_clip(c, mid_r);
            draw_text(c, OS_FONT_REGULAR, f11, mid_r.x + (mid_r.w - aw) / 2,
                      mid_r.y + (mid_r.h - fm11_r.line_height) / 2, and_s, th->muted_text);
            canvas_pop_clip(c);
            if (ui_textbox(&ui->f, rb, &cui->val_b, STR("Max"), pop_foc && cui->focus_box == 1)) {
                cui->focus_box = 1;
                app->focus = FOCUS_EDITOR;
                *ui->f.needs_redraw = 1;
            }
        } else {
            Str ph = ncond_op_is_numeric(cui->op) ? STR("Value (e.g. 100 or $50)") : STR("Text to match");
            if (ui_textbox(&ui->f, val_r, &cui->val_a, ph, pop_foc)) {
                cui->focus_box = 0;
                app->focus = FOCUS_EDITOR;
                *ui->f.needs_redraw = 1;
            }
        }
    }

    /* Row 4: 6 Semantic color chips (hidden for Heatmap / Auto-Color) + Bold toggle */
    b32 show_swatches = !ncond_op_uses_own_colors(cui->op);
    Rect col_row = rect_cut_top(&body, chip_sz);
    (void)rect_cut_top(&body, gap);
    i32 bold_w = os_text_width(OS_FONT_BOLD, f11, STR("Bold")) + bpad;
    Rect bold_r = rect_cut_right(&col_row, bold_w);
    if (ui_button(&ui->f, bold_r, STR("Bold"), f11, 1, cui->bold, cui->bold, 0).clicked) {
        cui->bold = !cui->bold;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    if (show_swatches) {
        for (i32 i = 0; i < NCOND_PRESET_COUNT; ++i) {
            if (col_row.w < chip_sz) break;
            Rect sr = rect_cut_left(&col_row, chip_sz);
            if (col_row.w >= sgap) (void)rect_cut_left(&col_row, sgap);
            b32 is_cur = ((i32)cui->preset_idx == i) ? 1 : 0;
            UiBtnResult res = ui_button(&ui->f, sr, STR_EMPTY, f11, 1, is_cur, 0, 1);
            Rect sw = rect_pad(sr, 2);
            draw_rect_fill(c, sw, rgb_hex(kNcondPresets[i].bg_rgb));
            draw_rect_outline(c, sw, (res.hovered || is_cur) ? th->accent_bg : th->bar_border, 1);
            if (res.hovered) {
                new_hover_chip = i;
                chrome_set_tooltip(ui, &app->anchors, sr, str_from_cstr(kNcondPresets[i].name), 1);
            }
            if (res.clicked) {
                cui->preset_idx = (u8)i;
                app->focus = FOCUS_EDITOR;
                *ui->f.needs_redraw = 1;
                app->immediate_redraw = 1;
            }
        }
    } else if (col_row.w > gap) {
        Str hint = ncond_op_is_heatmap(cui->op) ? STR("Auto gradient scale") : STR("Auto category colors");
        OS_FontMetrics fm11_h = os_font_metrics(OS_FONT_REGULAR, f11);
        Str hfit = note_tbl_common_fit_cell(&app->frame, OS_FONT_REGULAR, f11, hint, i32_max(0, col_row.w - gap));
        canvas_push_clip(c, col_row);
        draw_text(c, OS_FONT_REGULAR, f11, col_row.x, col_row.y + (col_row.h - fm11_h.line_height) / 2, hfit, th->muted_text);
        canvas_pop_clip(c);
    }

    /* Row 5: Add Rule (primary) + Clear Col */
    Rect act_r = rect_cut_top(&body, ctrl_h);
    NoteSheetCondRule chk;
    b32 can_add = (st->cond_count < NCOND_MAX_RULES && ncond_build_ui_rule(cui, 0, &chk)) ? 1 : 0;
    i32 col_cnt = note_sheet_cond_count_for_col(st, cui->target_col);
    i32 clr_w = os_text_width(OS_FONT_BOLD, f11, STR("Clear Col")) + bpad;
    Rect clr_r = rect_cut_right(&act_r, clr_w);
    (void)rect_cut_right(&act_r, gap);
    if (ui_button(&ui->f, act_r, STR("Add Rule"), f11, can_add, can_add, 1, 0).clicked) do_add = 1;
    if (ui_button(&ui->f, clr_r, STR("Clear Col"), f11, col_cnt > 0, 0, 0, 0).clicked) do_clear_col = 1;

    /* Row 6+: Active rules list (up to 6 visible) */
    if (vis_rules > 0) {
        (void)rect_cut_top(&body, gap);
        draw_rect_fill(c, rect_cut_top(&body, 1), th->bar_border);
        (void)rect_cut_top(&body, gap);
        i32 dot_sz = ui_sc(z, (f32)NCOND_DOT_SZ_DP, NCOND_DOT_MIN_SZ);
        OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, f11);
        OS_FontMetrics fm_bld = os_font_metrics(OS_FONT_BOLD, f11);
        i32 start_idx = i32_max(0, st->cond_count - vis_rules);
        for (i32 vi = 0; vi < vis_rules; ++vi) {
            i32 ridx = start_idx + vi;
            const NoteSheetCondRule *r = &st->cond_rules[ridx];
            Rect rr = rect_cut_top(&body, rule_h);
            if (vi + 1 < vis_rules && body.h >= 2) (void)rect_cut_top(&body, 2);

            Rect xr = rect_cut_right(&rr, rule_h);
            if (ui_icon_button(&ui->f, xr, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) remove_idx = ridx;
            (void)rect_cut_right(&rr, sgap);

            Rect dot_box = rect_cut_left(&rr, dot_sz + sgap);
            Rect dot_r = rect_make(dot_box.x, dot_box.y + (dot_box.h - dot_sz) / 2, dot_sz, dot_sz);
            draw_rect_fill(c, dot_r, rgb_hex(r->bg_rgb));
            draw_rect_outline(c, dot_r, th->bar_border, 1);

            OS_FontStyle rfst = ((r->flags & (u16)NCELL_F_BOLD) != 0u) ? OS_FONT_BOLD : OS_FONT_REGULAR;
            OS_FontMetrics rfm = (rfst == OS_FONT_BOLD) ? fm_bld : fm_reg;
            Str sum = ncond_format_rule_summary(&app->frame, r);
            Str fit = note_tbl_common_fit_cell(&app->frame, rfst, f11, sum, i32_max(0, rr.w));
            canvas_push_clip(c, rr);
            draw_text(c, rfst, f11, rr.x, rr.y + (rr.h - rfm.line_height) / 2, fit, th->text);
            canvas_pop_clip(c);
        }
        if (show_more && body.h >= sgap + foot_h) {
            (void)rect_cut_top(&body, sgap);
            Rect fr = rect_cut_top(&body, foot_h);
            Str ms = str_fmt(&app->frame, "+%d earlier rule%s", st->cond_count - vis_rules,
                             (st->cond_count - vis_rules) == 1 ? "" : "s");
            canvas_push_clip(c, fr);
            draw_text(c, OS_FONT_REGULAR, f11, fr.x, fr.y + (fr.h - fm_reg.line_height) / 2, ms, th->muted_text);
            canvas_pop_clip(c);
        }
    }

    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);

    if (new_hover_chip != cui->hover_chip) {
        cui->hover_chip = new_hover_chip;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    if (do_add) {
        (void)ncond_commit_ui_rule(app, tab, st, cui);
        *ui->f.needs_redraw = 1;
    } else if (do_clear_col || remove_idx >= 0) {
        i32 prev_cnt = st->cond_count;
        NoteSheetCondRule *prev_snap = (prev_cnt > 0 && st->cond_rules)
                                           ? (NoteSheetCondRule *)os_mem_alloc((usize)prev_cnt * sizeof(NoteSheetCondRule)) : 0;
        if (prev_snap) mem_copy(prev_snap, st->cond_rules, (usize)prev_cnt * sizeof(NoteSheetCondRule));
        i32 nrm = do_clear_col ? note_sheet_cond_clear_col(st, cui->target_col)
                               : (note_sheet_cond_remove_rule(st, remove_idx) ? 1 : 0);
        if (nrm > 0) {
            note_sheet_undo_push_conds(tab, st, prev_snap, prev_cnt);
            tab->doc.dirty = 1;
            app->fast_paint.valid = 0;
            app->immediate_redraw = 1;
            if (do_clear_col) note_app_set_status_fmt(app, "Cleared %d conditional rule%s", nrm, nrm == 1 ? "" : "s");
        }
        os_mem_free(prev_snap);
        *ui->f.needs_redraw = 1;
    }
    if (close_menu) {
        st->color_menu = NSH_MENU_NONE;
        st->hover_swatch = 0;
        cui->hover_chip = IDX_NONE;
        *ui->f.needs_redraw = 1;
    }
}

/* ---- Palette / Toolbar Helper & Stable Column Action Strip ---- */

b32 note_sheet_cond_toggle_active(NoteApp *app, NoteTab *tab) {
    if (!app || !tab || (!syn_lang_is_table(tab->lang) && !tab->sheets) || tab->doc.is_binary) {
        if (app) note_app_set_status(app, "Conditional coloring requires a spreadsheet or CSV/TSV tab");
        return 0;
    }
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 0;
    note_tbl_ensure_layout(app, tab, ts);
    if (ts->editing) (void)note_tbl_commit_edit(app, tab, ts, app->last_time_sec);
    i32 col = (table_col_h_is_valid(ts->col_selected) && table_col_h_to_idx0(ts->col_selected) < ts->col_count)
              ? table_col_h_to_idx0(ts->col_selected) : i32_clamp(0, ts->cur_col, i32_max(0, ts->col_count - 1));
    NoteSheetStyles *st = note_sheet_styles_ensure(tab);
    if (!st) return 0;
    if (st->color_menu == NSH_MENU_COND) {
        st->color_menu = NSH_MENU_NONE;
    } else {
        st->color_menu = NSH_MENU_COND;
        st->hover_swatch = 0;
        note_sheet_cond_sync_open(st, tab, ts, col);
    }
    app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}

static void note_sheet_draw_col_bar(NoteUi *ui, NoteTab *tab, NoteTableState *ts, Rect bar_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    b32 col_explicit = (table_col_h_is_valid(ts->col_selected) && table_col_h_to_idx0(ts->col_selected) < ts->col_count) ? 1 : 0;
    i32 col = col_explicit ? table_col_h_to_idx0(ts->col_selected) : i32_clamp(0, ts->cur_col, i32_max(0, ts->col_count - 1));
    if (col < 0 || col >= ts->col_count) return;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), gap = ui_sc(z, (f32)NTBL_BAR_GAP_DP, NTBL_BAR_GAP_MIN);
    i32 sep_w = ui_sc(z, (f32)NTBL_COL_SEP_W_DP, NTBL_COL_SEP_MIN_W);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("col_action_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar_r, 1), th->bar_border);
    Rect row = rect_make(bar_r.x + gap, bar_r.y, i32_max(0, bar_r.w - gap * 2), i32_max(1, bar_r.h - 1));
    if (col_explicit && row.w >= row.h) {
        Rect cls_r = rect_cut_right(&row, row.h);
        UiBtnResult cr = ui_icon_button(&ui->f, cls_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
        if (cr.clicked) {
            ts->col_selected = table_col_h_nil();
            *ui->f.needs_redraw = 1;
        }
        if (cr.hovered) chrome_set_tooltip(ui, &app->anchors, cls_r, STR("Clear column selection"), 1);
    }
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
    if (ux) {
        i32 frz_w = os_text_width(OS_FONT_BOLD, f11, STR("Freeze A")) + ui_sc(z, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN);
        if (row.w >= frz_w + gap) {
            Rect fr = rect_cut_right(&row, frz_w);
            UiBtnResult fres = ui_button(&ui->f, fr, STR("Freeze A"), f11, 1, ux->freeze_col0, 0, 1);
            if (ux->freeze_col0 && fr.w > 2) draw_rect_fill(c, rect_get_bottom(fr, NTBL_STRIPE_H), th->accent_bg);
            if (fres.hovered) chrome_set_tooltip(ui, &app->anchors, fr, STR("Pin Column A while scrolling horizontally"), 1);
            if (fres.clicked) {
                ux->freeze_col0 = !ux->freeze_col0;
                *ui->f.needs_redraw = 1;
                app->immediate_redraw = 1;
            }
            if (row.w >= gap) (void)rect_cut_right(&row, gap);
        }
        if (ux->filter_box.len > 0 && row.w >= row.h) {
            Rect fx_r = rect_cut_right(&row, row.h);
            UiBtnResult fxres = ui_icon_button(&ui->f, fx_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
            if (fxres.hovered) chrome_set_tooltip(ui, &app->anchors, fx_r, STR("Clear row filter"), 1);
            if (fxres.clicked) {
                textbox_clear(&ux->filter_box);
                ts->scroll_row = 0;
                *ui->f.needs_redraw = 1;
            }
        }
        i32 fw = ui_sc(z, (f32)NCOND_FILTER_W_DP, NCOND_FILTER_MIN_W);
        if (row.w >= fw + gap) {
            Rect flt_r = rect_cut_right(&row, fw);
            b32 f_foc = (ux->filter_focused && app->focus == FOCUS_EDITOR && app->popover == POP_NONE) ? 1 : 0;
            if (ui_textbox(&ui->f, flt_r, &ux->filter_box, STR("Filter\xE2\x80\xA6"), f_foc)) {
                ux->filter_focused = 1;
                ts->editing = 0;
                ts->editing_in_fx = 0;
                app->focus = FOCUS_EDITOR;
                *ui->f.needs_redraw = 1;
            }
            if (row.w >= gap) (void)rect_cut_right(&row, gap);
        }
    }
    char abuf[NOTE_TBL_ALPHA_BUF_CAP];
    Str hname = note_tbl_col_alpha_label(col, abuf, (isize)sizeof(abuf));
    if (ts->has_header) {
        ArenaTemp st_tmp = scratch_begin(0, 0);
        u8 *lb = arena_push_raw(st_tmp.arena, u8, NOTE_LINE_READ_CAP), *tb = arena_push_raw(st_tmp.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
        NoteTblCell *cs = arena_push_raw(st_tmp.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
        const NoteDoc *hdoc = note_tbl_doc_const(tab);
        i32 nc = hdoc ? note_tbl_read_parse(hdoc, 0, note_tbl_delim(tab->lang), lb, cs, tb) : 0;
        if (col < nc && cs[col].text_len > 0) hname = str_clone(&app->frame, str_make(tb + cs[col].text_off, cs[col].text_len));
        scratch_end(st_tmp);
    }
    /* Fixed-width Col label slot so action buttons never jump horizontally across columns */
    i32 slot_w = i32_min(ui_sc(z, (f32)NCOND_COL_LBL_W_DP, NCOND_COL_LBL_MIN_W), row.w);
    if (slot_w > gap) {
        Str full_lbl = str_fmt(&app->frame, "Col: %.*s", (i32)hname.len, hname.cdata);
        Str fit_lbl = note_tbl_common_fit_cell(&app->frame, OS_FONT_BOLD, f11, full_lbl, i32_max(0, slot_w - gap));
        Rect lr = rect_cut_left(&row, slot_w);
        canvas_push_clip(c, lr);
        if (fit_lbl.len > 0) {
            draw_text(c, OS_FONT_BOLD, f11, lr.x, lr.y + (lr.h - fm11.line_height) / 2,
                      fit_lbl, col_explicit ? th->accent_bg : th->muted_text);
        }
        canvas_pop_clip(c);
        if (!str_eq(fit_lbl, full_lbl) && ui_region_contains(lr, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
            chrome_set_tooltip(ui, &app->anchors, lr, full_lbl, 1);
        }
        nsh_bar_sep(c, th, &row, sep_w);
    }
    static const char *const kSortLbls[] = { "Sort \xE2\x86\x91", "Sort \xE2\x86\x93" };
    static const u32 kSortCmds[] = { CMD_TABLE_SORT_ASC, CMD_TABLE_SORT_DESC };
    for (i32 si = 0; si < (i32)countof(kSortCmds); ++si) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kSortLbls[si]), STR("Sort column"),
                        table_col_h_to_idx0(ts->sort_col) == col && ts->sort_desc == si)) {
            ts->ctx_col = table_col_h_from_idx0(col);
            (void)note_table_exec_cmd(app, kSortCmds[si], ui->now_sec);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);
    static const char *const kFmtLbls[] = { "Auto", "Text", "Num", "$", "%", "Date" };
    for (u32 fi = 0; fi <= COL_FMT_DATE; ++fi) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kFmtLbls[fi]),
                        str_fmt(&app->frame, "Format column as %s", kFmtLbls[fi]), ts->col_fmt[col] == (u8)fi)) {
            (void)note_tbl_apply_col_fmt(app, tab, col, (NoteColFmt)fi, ui->now_sec);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);
    static const char *const kRuleLbls[] = { "Trim", "Fill \xE2\x86\x93", "Dedupe" };
    static const u32 kRuleIds[] = { TBL_COL_RULE_TRIM, TBL_COL_RULE_FILL_DOWN, TBL_COL_RULE_DEDUPE_ROW };
    for (i32 ri = 0; ri < (i32)countof(kRuleIds); ++ri) {
        if (nsh_bar_btn(ui, &row, gap, f11, str_from_cstr(kRuleLbls[ri]), STR("Apply rule to column"), 0)) {
            (void)note_tbl_apply_col_rule(app, tab, col, kRuleIds[ri], ui->now_sec);
        }
    }
    nsh_bar_sep(c, th, &row, sep_w);
    NoteSheetStyles *cst = note_sheet_styles_active(tab);
    i32 ccnt = note_sheet_cond_count_for_col(cst, col);
    Str clbl = (ccnt > 0) ? str_fmt(&app->frame, "Cond (%d)", ccnt) : STR("Cond");
    i32 chev_sz = ui_sc(z, (f32)NCOND_CHEV_DP, NCOND_CHEV_MIN);
    i32 hpad = ui_sc(z, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN) / 2;
    i32 cgap = ui_sc(z, (f32)NCOND_CHEV_GAP_DP, NCOND_CHEV_GAP_MIN);
    i32 cbw = hpad * 2 + os_text_width(OS_FONT_BOLD, f11, clbl) + cgap + chev_sz;
    if (row.w >= cbw) {
        Rect cr = rect_cut_left(&row, cbw);
        b32 copen = (cst && cst->color_menu == NSH_MENU_COND) ? 1 : 0;
        b32 cact = (copen || ccnt > 0) ? 1 : 0;
        UiStyle trans_st = *ui->f.style;
        trans_st.text = rgba(0, 0, 0, 0);
        trans_st.accent_fg = rgba(0, 0, 0, 0);
        UiFrame bf = ui->f;
        bf.style = &trans_st;
        UiBtnResult cres = ui_button(&bf, cr, clbl, f11, 1, copen, 0, 1);
        OS_FontStyle cfst = copen ? OS_FONT_BOLD : OS_FONT_REGULAR;
        OS_FontMetrics cfm = os_font_metrics(cfst, f11);
        canvas_push_clip(c, cr);
        draw_text(c, cfst, f11, cr.x + hpad, cr.y + (cr.h - cfm.line_height) / 2, clbl, th->text);
        Rect chev_r = rect_make(cr.x + cr.w - hpad - chev_sz, cr.y + (cr.h - chev_sz) / 2, chev_sz, chev_sz);
        draw_icon_aa(c, chev_r, DRAW_ICON_CHEVRON_DOWN, copen ? th->accent_bg : th->muted_text);
        canvas_pop_clip(c);
        if (cact && cr.w > 2) draw_rect_fill(c, rect_get_bottom(cr, NTBL_STRIPE_H), th->accent_bg);
        if (cres.hovered) chrome_set_tooltip(ui, &app->anchors, cr, STR("Conditional cell & column coloring"), 1);
        if (cres.clicked) {
            (void)note_sheet_cond_toggle_active(app, tab);
            cst = note_sheet_styles_active(tab);
            *ui->f.needs_redraw = 1;
        }
        if (cst) cst->cond_btn_r = cr;
    }
    note_surface_end(c);
}
