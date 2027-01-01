#pragma once

/*
 * app/note_ctx_pop.h — Context Menus (Editor & Tab), Indent Menu, Help Card,
 * Offline Changelog Modal, and Full Popover Keyboard Navigation (Pure C11).
 * Included by app/note_popovers.c. All context/help items derive from kNoteCommands[].
 */

#include "app/note_v3_ext.h"

enum {
    CPOP_MIN_W        = 170,
    CPOP_KEY_GAP_MIN  = 16,
    CPOP_MAX_ROWS     = 32,

    CPOP_TAB_X_NONE   = 0,
    CPOP_TAB_X_ACTIVE = 1,
    CPOP_TAB_X_PICK   = 2,
    CPOP_TAB_X_SAVED  = 3,
    CPOP_TAB_X_MAX    = 2,

    CPOP_OVL_GOTO     = 0,
    CPOP_OVL_DISMISS  = 1,
    CPOP_OVL_AUTHOR   = 2,
    CPOP_OVL_BASE_CNT = 3,
    CPOP_OVL_AUTH_CNT = 4,

    CPOP_IMG_COPY      = 0,
    CPOP_IMG_COPY_PATH = 1,
    CPOP_IMG_OPEN      = 2,
    CPOP_IMG_COUNT     = 3,

    CPOP_SPELL_EXTRA   = 2,

    HELPPOP_MIN_W        = 360,
    HELPPOP_MIN_H        = 200,
    HELPPOP_PAD_MIN      = 10,
    HELPPOP_SEC_H_MIN    = 16,
    HELPPOP_ROW_H_MIN    = 15,
    HELPPOP_TIP_H_MIN    = 14,
    HELPPOP_TIP_COUNT    = 4,
    HELPPOP_TITLE_MIN_W  = 120,
    HELPPOP_GAP_MIN      = 6,
    HELPPOP_COL_GAP_MIN  = 14,
    HELPPOP_SEC_GAP_MIN  = 6,

    CLPOP_MIN_W       = 340,
    CLPOP_MIN_H       = 220,
};

static const f32 CPOP_W_DP        = 216.0f;
static const f32 CPOP_KEY_GAP_DP  = 22.0f;

static const f32 HELPPOP_W_DP        = 560.0f;
static const f32 HELPPOP_PAD_DP      = 14.0f;
static const f32 HELPPOP_SEC_H_DP    = 20.0f;
static const f32 HELPPOP_ROW_H_DP    = 19.0f;
static const f32 HELPPOP_TIP_H_DP    = 17.0f;
static const f32 HELPPOP_GAP_DP      = 8.0f;
static const f32 HELPPOP_COL_GAP_DP  = 20.0f;
static const f32 HELPPOP_SEC_GAP_DP  = 10.0f;

static const f32 CLPOP_W_DP        = 540.0f;
static const f32 CLPOP_H_DP        = 440.0f;
static const f32 CLPOP_KEY_STEP_DP = 48.0f;

static Str note_help_tip_line(NoteApp *app, i32 idx) {
    char kb[NOTE_TITLE_CAP];
    if (idx == 0) {
        Str sc = note_cmd_shortcut_label(app, CMD_OPEN_PALETTE, kb, (isize)sizeof(kb));
        return sc.len > 0
                   ? str_fmt(&app->frame, "%.*s Command Palette \xC2\xB7 Alt+F/E/V/T/H or F10 opens menus",
                             (i32)sc.len, sc.cdata)
                   : STR("Alt+F/E/V/T/H or F10 opens menus \xC2\xB7 View -> Command Palette");
    }
    if (idx == 1) {
        return STR("Ctrl+Click opens file paths & URLs \xC2\xB7 Drag files or images into the window");
    }
    if (idx == 2) {
        Str sc = note_cmd_shortcut_label(app, CMD_TOGGLE_MD_WYSIWYG, kb, (isize)sizeof(kb));
        return sc.len > 0
                   ? str_fmt(&app->frame, "%.*s toggles Markdown WYSIWYG or CSV/TSV Table Grid",
                             (i32)sc.len, sc.cdata)
                   : STR("Toggle Markdown WYSIWYG or CSV/TSV Table Grid from the View menu");
    }
    return STR("Wheel on tab bar or Alt+Wheel switches tabs \xC2\xB7 Middle-click in Recent opens new tab");
}

/* ---- Context Menu Actions & Rendering (Unified Command Table) ---- */

typedef struct {
    const char *label;
    i32         kind;
    NoteCmdId   sc_cmd;
} NoteCtxTabExtra;

static i32 note_ctx_tab_extras(const NoteApp *app, NoteCtxTabExtra *out) {
    if (!app || app->ctx_kind != CTX_TAB || !out) return 0;
    i32 tab_idx = (tab_h_is_valid(app->ctx_tab) && tab_h_to_idx0(app->ctx_tab) < app->tab_count)
                      ? tab_h_to_idx0(app->ctx_tab) : app->active_tab;
    const NoteTab *ctab = (app->tabs && tab_idx >= 0 && tab_idx < app->tab_count)
                              ? &app->tabs[tab_idx] : 0;
    i32 n = 0;
    if (ctab && app->active_tab >= 0 && app->active_tab < app->tab_count &&
        tab_idx != app->active_tab) {
        out[n].label = "Compare with Active Tab";
        out[n].kind = CPOP_TAB_X_ACTIVE;
        out[n].sc_cmd = CMD_NONE;
        n++;
    } else {
        out[n].label = "Compare\xE2\x80\xA6";
        out[n].kind = CPOP_TAB_X_PICK;
        out[n].sc_cmd = CMD_DIFF_COMPARE;
        n++;
    }
    if (ctab && ctab->path[0] && !ctab->is_scratch) {
        out[n].label = "Compare with Saved";
        out[n].kind = CPOP_TAB_X_SAVED;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    return n;
}

static void note_ctx_exec_tab_extra(NoteApp *app, i32 kind, f64 now_sec) {
    if (!app || kind == CPOP_TAB_X_NONE) return;
    i32 tab_idx = (tab_h_is_valid(app->ctx_tab) && tab_h_to_idx0(app->ctx_tab) < app->tab_count)
                      ? tab_h_to_idx0(app->ctx_tab) : app->active_tab;
    note_app_close_popover(app, 0);
    if (kind == CPOP_TAB_X_ACTIVE) {
        (void)note_diff_open_tabs(app, app->active_tab, tab_idx);
    } else if (kind == CPOP_TAB_X_PICK) {
        (void)note_cmd_exec(app, CMD_DIFF_COMPARE, now_sec);
    } else if (kind == CPOP_TAB_X_SAVED) {
        (void)note_diff_open_saved(app, tab_idx);
    }
}

static u32 note_ctx_flag(const NoteApp *app) {
    if (!app) return 0;
    if (app->ctx_kind == CTX_EDITOR) return CMD_F_CTX_EDITOR;
    if (app->ctx_kind == CTX_TAB) return CMD_F_CTX_TAB;
    if (app->ctx_kind == CTX_TABLE) return CMD_F_CTX_TABLE;
    return 0;
}

static const NoteOverlay *note_ctx_overlay_get(const NoteApp *app) {
    if (!app || app->ctx_kind != CTX_OVERLAY || !app->overlays) return 0;
    i32 oi = overlay_h_to_idx0(app->ctx_ovl_idx);
    if (oi < 0 || oi >= app->overlay_count) return 0;
    return &app->overlays[oi];
}

static void note_ctx_exec_overlay(NoteApp *app, i32 idx) {
    const NoteOverlay *ov = note_ctx_overlay_get(app);
    if (!ov) {
        note_app_close_popover(app, 0);
        return;
    }
    i32 ovl_idx = overlay_h_to_idx0(app->ctx_ovl_idx);
    b32 has_author = (ov->author[0] != 0) ? 1 : 0;
    Str author_s = has_author ? str_clone(&app->frame, str_from_cstr(ov->author)) : STR_EMPTY;
    note_app_close_popover(app, 0);
    if (idx == CPOP_OVL_GOTO) {
        (void)note_overlays_goto(app, ovl_idx);
    } else if (idx == CPOP_OVL_DISMISS) {
        (void)note_overlays_remove(app, ovl_idx);
    } else if (has_author && idx == CPOP_OVL_AUTHOR) {
        (void)note_overlays_remove_by_author(app, author_s);
    } else {
        note_overlays_clear(app);
    }
}

static Str note_ctx_overlay_label(const NoteApp *app, const NoteOverlay *ov, i32 idx, b32 has_author,
                                  char *buf, isize cap, Arena *a) {
    if (idx == CPOP_OVL_GOTO) return note_tr(app, STR("Go to Annotation"));
    if (idx == CPOP_OVL_DISMISS) return note_tr(app, STR("Dismiss Annotation"));
    if (has_author && idx == CPOP_OVL_AUTHOR) {
        if (a) return str_fmt(a, "Dismiss All from %s", ov->author);
        cstr_fmt(buf, cap, "Dismiss All from %s", ov->author);
        return str_from_cstr(buf);
    }
    return note_tr(app, STR("Clear All Annotations"));
}

static const char *const kNoteCtxImageLabels[CPOP_IMG_COUNT] = {
    "Copy Image",
    "Copy Image Path",
    "Open Image",
};

static void note_ctx_exec_image(NoteApp *app, i32 idx) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    note_app_close_popover(app, 0);
    if (!tab || !tab->drag_img_path[0]) return;
    Str img_ref = str_from_cstr(tab->drag_img_path);
    if (idx == CPOP_IMG_COPY) {
        (void)note_copy_image_to_clipboard(app, tab, img_ref);
    } else if (idx == CPOP_IMG_COPY_PATH) {
        os_clipboard_set(img_ref);
        note_app_set_status(app, "Copied image path");
    } else if (idx == CPOP_IMG_OPEN) {
        note_open_inline_image(app, tab, img_ref);
    }
}

typedef struct {
    const char *label;
    NoteCmdId   cmd_id;
    b32         div_before;
} NoteCtxColSpec;

static const NoteCtxColSpec kNoteCtxTableCol[] = {
    { "Sort Column Ascending",  CMD_TABLE_SORT_ASC,         0 },
    { "Sort Column Descending", CMD_TABLE_SORT_DESC,        0 },
    { "Format: Auto",           CMD_TBL_COL_FMT_AUTO,       1 },
    { "Format: Text",           CMD_TBL_COL_FMT_TEXT,       0 },
    { "Format: Number",         CMD_TBL_COL_FMT_NUM,        0 },
    { "Format: Currency",       CMD_TBL_COL_FMT_CURRENCY,   0 },
    { "Format: Percent",        CMD_TBL_COL_FMT_PCT,        0 },
    { "Format: Date",           CMD_TBL_COL_FMT_DATE,       0 },
    { "Align Left",             CMD_TBL_COL_ALIGN_LEFT,     1 },
    { "Align Center",           CMD_TBL_COL_ALIGN_CENTER,   0 },
    { "Align Right",            CMD_TBL_COL_ALIGN_RIGHT,    0 },
    { "Trim Whitespace",        CMD_TBL_COL_TRIM,           1 },
    { "Fill Down",              CMD_TBL_COL_FILL_DOWN,      0 },
    { "Deduplicate Rows",       CMD_TBL_COL_DEDUPE,         0 },
    { "Drop Empty Rows",        CMD_TBL_COL_DROP_EMPTY,     0 },
    { "Insert Column Left",     CMD_TABLE_INSERT_COL_LEFT,  1 },
    { "Insert Column Right",    CMD_TABLE_INSERT_COL_RIGHT, 0 },
    { "Delete Column",          CMD_TABLE_DELETE_COL,       0 },
};

static i32 note_ctx_spell_count(const NoteApp *app) {
    if (!app || app->ctx_kind != CTX_EDITOR) return 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->ctx_has_spell) return 0;
    return i32_clamp(0, v3->ctx_spell_sug_count, NOTE_SPELL_MAX_SUGS) + CPOP_SPELL_EXTRA;
}

static void note_ctx_exec_spell(NoteApp *app, i32 idx, f64 now_sec) {
    if (!app || idx < 0) return;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    if (!v3 || !v3->ctx_has_spell) {
        note_app_close_popover(app, 0);
        return;
    }
    i32 sug_cnt = i32_clamp(0, v3->ctx_spell_sug_count, NOTE_SPELL_MAX_SUGS);
    i64 slo = v3->ctx_spell_lo;
    i64 shi = v3->ctx_spell_hi;
    Str word = str_clone(&app->frame, str_from_cstr(v3->ctx_spell_word));
    Str sug = (idx < sug_cnt)
                  ? str_clone(&app->frame, str_from_cstr(v3->ctx_spell_sugs[idx]))
                  : STR_EMPTY;
    v3->ctx_has_spell = 0;
    v3->ctx_spell_sug_count = 0;
    note_app_close_popover(app, 0);
    if (idx < sug_cnt && sug.len > 0) {
        NoteTab *tab = note_app_active_tab(app);
        if (tab && !tab->is_diff && !tab->doc.is_binary) {
            i64 lo = i64_clamp(0, slo, tab->doc.total_bytes);
            i64 hi = i64_clamp(lo, shi, tab->doc.total_bytes);
            if (hi > lo) {
                tab->doc.sel_anchor = lo;
                tab->doc.cursor = hi;
                tab->doc.has_sel = 1;
                if (doc_insert_text(&tab->doc, sug, now_sec, 0)) {
                    note_cmd_mark_tab_edited(app, tab, now_sec);
                    app->fast_paint.valid = 0;
                }
            }
        }
    } else if (idx == sug_cnt) {
        note_spell_add_personal(app, word);
    } else if (idx == sug_cnt + 1) {
        note_spell_ignore_session(app, word);
    }
}

static i32 note_ctx_item_count(const NoteApp *app) {
    if (app && app->ctx_kind == CTX_IMAGE) return CPOP_IMG_COUNT;
    if (app && app->ctx_kind == CTX_TABLE_COL) return (i32)countof(kNoteCtxTableCol);
    if (app && app->ctx_kind == CTX_OVERLAY) {
        const NoteOverlay *ov = note_ctx_overlay_get(app);
        if (!ov) return 0;
        return ov->author[0] ? CPOP_OVL_AUTH_CNT : CPOP_OVL_BASE_CNT;
    }
    i32 spell_cnt = note_ctx_spell_count(app);
    u32 flag = note_ctx_flag(app);
    i32 base = flag ? note_cmd_count_flag(flag) : 0;
    NoteCtxTabExtra ex[CPOP_TAB_X_MAX];
    return spell_cnt + base + note_ctx_tab_extras(app, ex);
}

static void note_exec_context_action(NoteApp *app, i32 idx, f64 now_sec) {
    if (app && app->ctx_kind == CTX_IMAGE) {
        note_ctx_exec_image(app, idx);
        return;
    }
    if (app && app->ctx_kind == CTX_TABLE_COL) {
        if (idx >= 0 && idx < (i32)countof(kNoteCtxTableCol)) {
            (void)note_cmd_exec(app, kNoteCtxTableCol[idx].cmd_id, now_sec);
        }
        return;
    }
    if (app && app->ctx_kind == CTX_OVERLAY) {
        note_ctx_exec_overlay(app, idx);
        return;
    }
    i32 spell_cnt = note_ctx_spell_count(app);
    if (idx >= 0 && idx < spell_cnt) {
        note_ctx_exec_spell(app, idx, now_sec);
        return;
    }
    idx -= spell_cnt;
    u32 flag = note_ctx_flag(app);
    if (!flag) return;
    i32 base = note_cmd_count_flag(flag);
    if (idx < base) {
        const NoteCmdDef *cmd = note_cmd_nth_flag(flag, idx);
        if (cmd) (void)note_cmd_exec(app, cmd->id, now_sec);
        return;
    }
    NoteCtxTabExtra ex[CPOP_TAB_X_MAX];
    i32 ex_n = note_ctx_tab_extras(app, ex);
    i32 ei = idx - base;
    if (ei >= 0 && ei < ex_n) note_ctx_exec_tab_extra(app, ex[ei].kind, now_sec);
}

typedef struct {
    Str       label;
    Str       shortcut;
    b32       div_before;
    NoteCmdId cmd_id;
    i32       tab_extra;
    i32       ovl_idx;
    i32       img_idx;
    i32       spell_idx;
} NoteCtxRow;

static i32 note_ctx_collect_rows(const NoteApp *app, Arena *a, NoteCtxRow *rows, i32 max_rows) {
    i32 n = 0;
    if (!app || !rows || max_rows <= 0) return 0;
    if (app->ctx_kind == CTX_IMAGE) {
        for (i32 i = 0; i < CPOP_IMG_COUNT && n < max_rows; ++i) {
            NoteCtxRow r = {0};
            r.label = note_tr_cstr(app, kNoteCtxImageLabels[i]);
            r.ovl_idx = IDX_NONE;
            r.img_idx = i;
            r.spell_idx = IDX_NONE;
            rows[n++] = r;
        }
        return n;
    }
    if (app->ctx_kind == CTX_TABLE_COL) {
        i32 cnt = (i32)countof(kNoteCtxTableCol);
        for (i32 i = 0; i < cnt && n < max_rows; ++i) {
            NoteCtxRow r = {0};
            r.label = note_tr_cstr(app, kNoteCtxTableCol[i].label);
            r.div_before = kNoteCtxTableCol[i].div_before;
            r.cmd_id = kNoteCtxTableCol[i].cmd_id;
            r.ovl_idx = IDX_NONE;
            r.img_idx = IDX_NONE;
            r.spell_idx = IDX_NONE;
            rows[n++] = r;
        }
        return n;
    }
    if (app->ctx_kind == CTX_OVERLAY) {
        const NoteOverlay *ov = note_ctx_overlay_get(app);
        if (!ov) return 0;
        b32 has_author = (ov->author[0] != 0) ? 1 : 0;
        i32 count = has_author ? CPOP_OVL_AUTH_CNT : CPOP_OVL_BASE_CNT;
        for (i32 i = 0; i < count && n < max_rows; ++i) {
            NoteCtxRow r = {0};
            char abuf[NOTE_TITLE_CAP];
            Str lbl = note_ctx_overlay_label(app, ov, i, has_author, abuf, (isize)sizeof(abuf), a);
            r.label = a ? lbl : str_clone(a, lbl);
            r.div_before = (i == count - 1) ? 1 : 0;
            r.ovl_idx = i;
            r.img_idx = IDX_NONE;
            r.spell_idx = IDX_NONE;
            rows[n++] = r;
        }
        return n;
    }
    b32 next_div = 0;
    if (app->ctx_kind == CTX_EDITOR) {
        const NoteAppV3State *v3 = note_app_v3_get(app);
        if (v3 && v3->ctx_has_spell) {
            i32 sug_cnt = i32_clamp(0, v3->ctx_spell_sug_count, NOTE_SPELL_MAX_SUGS);
            for (i32 si = 0; si < sug_cnt && n < max_rows; ++si) {
                NoteCtxRow r = {0};
                r.label = str_clone(a, str_from_cstr(v3->ctx_spell_sugs[si]));
                r.ovl_idx = IDX_NONE;
                r.img_idx = IDX_NONE;
                r.spell_idx = si;
                rows[n++] = r;
            }
            if (n < max_rows) {
                NoteCtxRow r = {0};
                r.label = note_tr(app, STR("Add to Dictionary"));
                r.ovl_idx = IDX_NONE;
                r.img_idx = IDX_NONE;
                r.spell_idx = sug_cnt;
                rows[n++] = r;
            }
            if (n < max_rows) {
                NoteCtxRow r = {0};
                r.label = note_tr(app, STR("Ignore Word"));
                r.ovl_idx = IDX_NONE;
                r.img_idx = IDX_NONE;
                r.spell_idx = sug_cnt + 1;
                rows[n++] = r;
            }
            next_div = 1;
        }
    }
    u32 flag = note_ctx_flag(app);
    i32 base_count = flag ? note_cmd_count_flag(flag) : 0;
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    i32 seen = 0;
    for (isize i = 0; i < cmd_count && n < max_rows; ++i) {
        const NoteCmdDef *cmd = &table[i];
        if ((cmd->flags & flag) == 0) continue;
        NoteCtxRow r = {0};
        r.label = note_tr_cstr(app, cmd->label);
        char kb_buf[NOTE_TITLE_CAP];
        Str sc = note_cmd_shortcut_label(app, cmd->id, kb_buf, (isize)sizeof(kb_buf));
        r.shortcut = (sc.len > 0) ? str_clone(a, sc) : STR_EMPTY;
        r.div_before = next_div;
        r.cmd_id = cmd->id;
        r.ovl_idx = IDX_NONE;
        r.img_idx = IDX_NONE;
        r.spell_idx = IDX_NONE;
        rows[n++] = r;
        seen++;
        next_div = ((cmd->flags & CMD_F_CTX_DIV_AFTER) != 0 && seen < base_count) ? 1 : 0;
    }
    NoteCtxTabExtra ex[CPOP_TAB_X_MAX];
    i32 ex_count = note_ctx_tab_extras(app, ex);
    for (i32 ei = 0; ei < ex_count && n < max_rows; ++ei) {
        NoteCtxRow r = {0};
        r.label = note_tr_cstr(app, ex[ei].label);
        if (ex[ei].sc_cmd != CMD_NONE) {
            char kb_buf[NOTE_TITLE_CAP];
            Str sc = note_cmd_shortcut_label(app, ex[ei].sc_cmd, kb_buf, (isize)sizeof(kb_buf));
            if (sc.len > 0) r.shortcut = str_clone(a, sc);
        }
        r.div_before = (ei == 0 && base_count > 0) ? 1 : 0;
        r.tab_extra = ex[ei].kind;
        r.ovl_idx = IDX_NONE;
        r.img_idx = IDX_NONE;
        r.spell_idx = IDX_NONE;
        rows[n++] = r;
    }
    return n;
}

static Rect note_ctx_calc_rect(const NoteApp *app, i32 win_w, i32 win_h, f32 z) {
    ArenaTemp sc = scratch_begin(0, 0);
    NoteCtxRow *rows = arena_push(sc.arena, NoteCtxRow, CPOP_MAX_ROWS);
    i32 count = note_ctx_collect_rows(app, sc.arena, rows, CPOP_MAX_ROWS);
    if (count <= 0) {
        scratch_end(sc);
        return rect_make(0, 0, 0, 0);
    }
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    i32 key_gap = ui_sc(z, CPOP_KEY_GAP_DP, CPOP_KEY_GAP_MIN);
    i32 widest = 0;
    i32 divs = 0;
    for (i32 i = 0; i < count; ++i) {
        if (rows[i].div_before) divs++;
        i32 lw = os_text_width(OS_FONT_BOLD, f12, rows[i].label);
        i32 kw = (rows[i].shortcut.len > 0) ? os_text_width(OS_FONT_REGULAR, f12, rows[i].shortcut) : 0;
        i32 rw = lw + (kw > 0 ? (key_gap + kw) : 0);
        if (rw > widest) widest = rw;
    }
    scratch_end(sc);
    i32 need_w = widest + text_pad * 2 + pad * 2;
    i32 pw = i32_min(i32_max(ui_sc(z, CPOP_W_DP, CPOP_MIN_W), need_w),
                     i32_max(CPOP_MIN_W, win_w - POP_EDGE_PAD));
    i32 ph = count * row_h + divs * CPOP_DIV_H + pad * 2;
    return rect_clamp_in(rect_make(app->ctx_x, app->ctx_y, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static void note_draw_context_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    Rect inner = rect_pad(pop_rect, pad);

    NoteCtxRow *rows = arena_push(&app->frame, NoteCtxRow, CPOP_MAX_ROWS);
    i32 count = note_ctx_collect_rows(app, &app->frame, rows, CPOP_MAX_ROWS);
    if (count <= 0) return;

    if (puf->allow_input && app->pop_kbd_idx >= 0 &&
        ui_region_contains(inner, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
        app->pop_kbd_idx = IDX_NONE;
    }

    canvas_push_clip(c, inner);
    for (i32 i = 0; i < count; ++i) {
        if (rows[i].div_before) note_pop_draw_divider(c, th, &inner);
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        if (ui_list_row(puf, rr, rows[i].label, rows[i].shortcut,
                        f12, i == app->pop_kbd_idx, pop_allow_click).clicked) {
            if (rows[i].spell_idx >= 0) note_ctx_exec_spell(app, rows[i].spell_idx, ui->now_sec);
            else if (rows[i].ovl_idx >= 0) note_ctx_exec_overlay(app, rows[i].ovl_idx);
            else if (rows[i].img_idx >= 0) note_ctx_exec_image(app, rows[i].img_idx);
            else if (rows[i].tab_extra != CPOP_TAB_X_NONE) note_ctx_exec_tab_extra(app, rows[i].tab_extra, ui->now_sec);
            else if (rows[i].cmd_id != CMD_NONE) (void)note_cmd_exec(app, rows[i].cmd_id, ui->now_sec);
            *ui->f.needs_redraw = 1;
            break;
        }
    }
    canvas_pop_clip(c);
}

/* ---- Help Card Modal (F1, Unified Command Table) ---- */

static b32 note_help_matches_cat(const NoteCmdDef *cmd, const char *cat_a,
                                 const char *cat_b, const char *cat_c) {
    if ((cmd->flags & CMD_F_HELP) == 0) return 0;
    if (cat_a && cstr_eq(cmd->category, cat_a)) return 1;
    if (cat_b && cstr_eq(cmd->category, cat_b)) return 1;
    if (cat_c && cstr_eq(cmd->category, cat_c)) return 1;
    return 0;
}

static i32 note_help_count_cat(const char *cat_a, const char *cat_b, const char *cat_c) {
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    i32 n = 0;
    for (isize i = 0; i < cmd_count; ++i) {
        if (note_help_matches_cat(&table[i], cat_a, cat_b, cat_c)) n++;
    }
    return n;
}

typedef struct {
    i32 pad;
    i32 gap;
    i32 col_gap;
    i32 sec_h;
    i32 row_h;
    i32 tip_h;
    i32 sec_gap;
} NoteHelpLayout;

static NoteHelpLayout note_help_layout(f32 z) {
    NoteHelpLayout l;
    l.pad = ui_sc(z, HELPPOP_PAD_DP, HELPPOP_PAD_MIN);
    l.gap = ui_sc(z, HELPPOP_GAP_DP, HELPPOP_GAP_MIN);
    l.col_gap = ui_sc(z, HELPPOP_COL_GAP_DP, HELPPOP_COL_GAP_MIN);
    l.sec_h = ui_sc(z, HELPPOP_SEC_H_DP, HELPPOP_SEC_H_MIN);
    l.row_h = ui_sc(z, HELPPOP_ROW_H_DP, HELPPOP_ROW_H_MIN);
    l.tip_h = ui_sc(z, HELPPOP_TIP_H_DP, HELPPOP_TIP_H_MIN);
    l.sec_gap = ui_sc(z, HELPPOP_SEC_GAP_DP, HELPPOP_SEC_GAP_MIN);
    return l;
}

static Rect note_help_calc_rect(i32 win_w, i32 win_h, f32 z) {
    NoteHelpLayout l = note_help_layout(z);
    i32 hdr_h = note_pop_hdr_height(z);
    i32 left_rows = note_help_count_cat("File", 0, 0) + note_help_count_cat("Edit", 0, 0);
    i32 right_rows = note_help_count_cat("Search", 0, 0) +
                     note_help_count_cat("View", "Markdown", "Help");
    i32 col_rows = i32_max(1, i32_max(left_rows, right_rows));
    i32 tips_h = l.gap + 1 + l.gap + l.sec_h + l.tip_h * HELPPOP_TIP_COUNT;
    i32 avail_w = win_w - POP_EDGE_PAD;
    i32 pw = note_pop_fit_dim(z, HELPPOP_W_DP, HELPPOP_MIN_W, avail_w);
    i32 want_h = 2 + hdr_h + 1 + l.pad * 2 + l.sec_h * 2 + l.row_h * col_rows + l.sec_gap + tips_h;
    i32 ph = i32_min(want_h, i32_max(HELPPOP_MIN_H, win_h - POP_EDGE_PAD - hdr_h * 2));
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static void note_draw_help_section(NoteUi *ui, Rect *col, Str title,
                                   const char *cat_a, const char *cat_b, const char *cat_c,
                                   i32 f12, i32 f11, i32 sec_h, i32 row_h, i32 gap) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);

    Rect hr = rect_cut_top(col, sec_h);
    if (hr.h > 0) {
        draw_text(c, OS_FONT_BOLD, f12, hr.x, hr.y + (hr.h - fm12.line_height) / 2,
                  title, th->text);
    }
    for (isize i = 0; i < cmd_count; ++i) {
        const NoteCmdDef *cmd = &table[i];
        if (!note_help_matches_cat(cmd, cat_a, cat_b, cat_c)) continue;
        Rect rr = rect_cut_top(col, row_h);
        if (rr.h <= 0) break;
        char kb_buf[NOTE_TITLE_CAP];
        Str key_s = note_cmd_shortcut_label(ui->app, cmd->id, kb_buf, (isize)sizeof(kb_buf));
        i32 kw = os_text_width(OS_FONT_BOLD, f11, key_s);
        i32 lbl_max = i32_max(POP_ROW_MIN_SZ, rr.w - kw - gap);
        Str lbl = note_pop_ellipsize(&ui->app->frame, OS_FONT_REGULAR, f11,
                                     note_tr_cstr(ui->app, cmd->label), lbl_max);
        i32 ty = rr.y + (rr.h - fm11.line_height) / 2;
        draw_text(c, OS_FONT_REGULAR, f11, rr.x, ty, lbl, th->muted_text);
        draw_text(c, OS_FONT_BOLD, f11, rr.x + rr.w - kw, ty, key_s, th->text);
    }
}

static void note_draw_help_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    if (app->help_sheet_tab) {
        note_draw_sheet_help_popover(ui, puf, pop_rect);
        return;
    }
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    OS_FontMetrics fm12_b = os_font_metrics(OS_FONT_BOLD, pf.f12);
    NoteHelpLayout l = note_help_layout(z);

    Rect client = {0};
    Rect hdr_r = {0};
    if (!note_pop_clipped_hdr_begin(ui, puf, pop_rect, z, &hdr_r, &client)) {
        note_help_float_set_open(app, 0, app->help_sheet_tab);
        return;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, note_tr(app, STR("Changelog")), pf.f11, 1, HELPPOP_TITLE_MIN_W)) {
        note_help_float_set_open(app, 0, app->help_sheet_tab);
        note_app_toggle_popover(app, POP_CHANGELOG);
        puf->allow_input = 0;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, note_tr(app, STR("Keybindings")), pf.f11, 1, HELPPOP_TITLE_MIN_W)) {
        note_help_float_set_open(app, 0, app->help_sheet_tab);
        note_app_toggle_popover(app, POP_KEYBINDS);
        puf->allow_input = 0;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, note_tr(app, STR("Formulas")), pf.f11, 1, HELPPOP_TITLE_MIN_W)) {
        app->help_sheet_tab = 1;
        puf->allow_input = 0;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    g_help_float_hdr_r = hdr_r;
    Str raw_title = str_fmt(&app->frame, "NoteDesk v%s \xE2\x80\x94 %.*s", NOTE_VERSION_STR,
                            (i32)note_tr(app, STR("Keyboard Shortcuts")).len,
                            note_tr(app, STR("Keyboard Shortcuts")).cdata);
    note_pop_hdr_title(app, c, th, hdr_r, z, pf.f13, raw_title);
    Rect body = rect_pad(client, l.pad);

    i32 tips_inner_h = l.sec_h + l.tip_h * HELPPOP_TIP_COUNT;
    if (body.h > tips_inner_h + l.gap * 2 + 1 + l.sec_h * 2) {
        Rect tips_r = rect_cut_bottom(&body, tips_inner_h);
        (void)rect_cut_bottom(&body, l.gap);
        draw_rect_fill(c, rect_cut_bottom(&body, 1), th->bar_border);
        (void)rect_cut_bottom(&body, l.gap);

        Rect thdr = rect_cut_top(&tips_r, l.sec_h);
        draw_text(c, OS_FONT_BOLD, pf.f12, thdr.x, thdr.y + (thdr.h - fm12_b.line_height) / 2,
                  note_tr(app, STR("Quick Tips")), th->text);
        for (i32 ti = 0; ti < HELPPOP_TIP_COUNT; ++ti) {
            Rect tr = rect_cut_top(&tips_r, l.tip_h);
            if (tr.h <= 0) break;
            Str tip_s = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11,
                                           note_help_tip_line(app, ti), i32_max(1, tr.w));
            draw_text(c, OS_FONT_REGULAR, pf.f11, tr.x, tr.y + (tr.h - pf.fm11.line_height) / 2,
                      tip_s, th->muted_text);
        }
    }

    i32 col_w = i32_max(POP_ROW_MIN_SZ, (body.w - l.col_gap) / 2);
    Rect left_col = rect_cut_left(&body, col_w);
    (void)rect_cut_left(&body, l.col_gap);
    Rect right_col = body;

    canvas_push_clip(c, left_col);
    note_draw_help_section(ui, &left_col, note_tr_ctx(app, STR("menu"), STR("File")), "File", 0, 0,
                           pf.f12, pf.f11, l.sec_h, l.row_h, l.gap);
    (void)rect_cut_top(&left_col, l.sec_gap);
    note_draw_help_section(ui, &left_col, note_tr_ctx(app, STR("menu"), STR("Edit")), "Edit", 0, 0,
                           pf.f12, pf.f11, l.sec_h, l.row_h, l.gap);
    canvas_pop_clip(c);

    canvas_push_clip(c, right_col);
    note_draw_help_section(ui, &right_col, note_tr(app, STR("Search")), "Search", 0, 0,
                           pf.f12, pf.f11, l.sec_h, l.row_h, l.gap);
    (void)rect_cut_top(&right_col, l.sec_gap);
    note_draw_help_section(ui, &right_col, note_tr(app, STR("View, Markdown & Help")),
                           "View", "Markdown", "Help", pf.f12, pf.f11, l.sec_h, l.row_h, l.gap);
    canvas_pop_clip(c);

    canvas_pop_clip(c);
}

/* ---- Offline-Ready Changelog Modal ---- */

static Str note_changelog_source(const NoteApp *app) {
    if (app && app->updater.changelog[0] != 0) {
        return str_from_cstr(app->updater.changelog);
    }
    return note_bundled_changelog();
}

static Rect note_changelog_calc_rect(i32 win_w, i32 win_h, f32 z) {
    i32 avail_w = win_w - POP_EDGE_PAD;
    i32 avail_h = win_h - POP_EDGE_PAD;
    i32 pw = note_pop_fit_dim(z, CLPOP_W_DP, CLPOP_MIN_W, avail_w);
    i32 ph = note_pop_fit_dim(z, CLPOP_H_DP, CLPOP_MIN_H, avail_h);
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static i32 note_changelog_measure_max_scroll(NoteApp *app, Rect box_r, f32 z, i32 *out_view_h) {
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, UPOP_WRAP_SEG_CAP);
    if (!segs) return 0;
    Rect inner = {0};
    i32 ch = note_changelog_measure_box(app, note_app_theme(app), note_changelog_source(app),
                                        box_r, f12, f11, z, segs, &inner, 0);
    if (out_view_h) *out_view_h = inner.h;
    return i32_max(0, ch - inner.h);
}

static void note_draw_changelog_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    i32 pad = ui_sc(z, HELPPOP_PAD_DP, HELPPOP_PAD_MIN);

    Rect client = {0};
    Rect hdr_r = {0};
    if (!note_pop_clipped_hdr_begin(ui, puf, pop_rect, z, &hdr_r, &client)) return;
    if (note_pop_hdr_btn(puf, th, &hdr_r, note_tr(app, STR("Check for Updates")), pf.f11, 1, HELPPOP_TITLE_MIN_W)) {
        note_app_toggle_popover(app, POP_UPDATER);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }
    Str cl_lbl = note_tr(app, STR("Changelog"));
    Str raw_title = str_fmt(&app->frame, "NoteDesk %.*s \xE2\x80\x94 v%s", (i32)cl_lbl.len, cl_lbl.cdata, NOTE_VERSION_STR);
    note_pop_hdr_title(app, c, th, hdr_r, z, pf.f13, raw_title);

    note_draw_changelog_box(ui, puf, rect_pad(client, pad), note_changelog_source(app),
                            STR_EMPTY, &app->changelog_scroll, pf.f12, pf.f11, z);
    canvas_pop_clip(c);
}

/* ---- Full Keyboard Navigation Across All Popovers ---- */

static b32 note_handle_settings_sub_keys(NoteApp *app, const OS_Input *inp, f64 now_sec,
                                         b32 *out_redraw) {
    if (note_settings_is_font_sub(app->settings_sub_open)) {
        if (inp->text_len > 0) return 0;
        return note_settings_font_kbd_step(app, inp, now_sec, out_redraw);
    }

    const SettingsSubSpec *sp = note_settings_sub_spec(app->settings_sub_open);
    if (!sp) return 0;

    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        i32 nav = note_pop_list_nav_key(app, inp->keys[i].key, sp->count, 0, 0, 0, 0, out_redraw);
        if (nav == POP_NAV_MOVED) {
            if (app->pop_kbd_idx >= 0 && app->preview_kind == sp->pv) {
                note_settings_sub_apply(app, sp->sub, app->pop_kbd_idx, 0, 0);
            }
            consumed = 1;
        } else if (nav == POP_NAV_COMMIT) {
            if (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < sp->count) {
                note_settings_sub_apply(app, sp->sub, app->pop_kbd_idx, 1, 0);
                note_settings_sub_close(app);
                if (out_redraw) *out_redraw = 1;
            }
            consumed = 1;
        }
    }
    return consumed;
}

static i32 note_pop_kbd_count(const NoteApp *app) {
    if (app->popover == POP_EOL) return NOTE_EOL_COUNT;
    if (app->popover == POP_LANG) return 1 + SYN_LANG_COUNT;
    if (app->popover == POP_TOOLS) return note_cmd_count_flag(CMD_F_TOOLS);
    if (app->popover == POP_RECENT) return app->recent_count;
    if (app->popover == POP_CONTEXT) return note_ctx_item_count(app);
    if (app->popover == POP_INDENT) return IND_OPT_COUNT;
    return 0;
}

static void note_pop_kbd_autoscroll(NoteApp *app, const OS_Input *inp, i32 count) {
    f32 z = note_app_effective_scale(app);
    i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);

    if (app->popover == POP_LANG) {
        i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
        i32 max_h = note_pop_fit_dim(z, POP_LANG_H_DP, POP_LANG_MIN_H,
                                     win_h - app->anchors.status_h - POP_EDGE_PAD);
        i32 want_h = count * row_h + pad * 2;
        i32 view_h = i32_max(row_h, i32_min(want_h, max_h) - pad * 2);
        note_pop_scroll_to_idx(&app->lang_pop_scroll, app->pop_kbd_idx, count,
                               row_h, view_h, app->scroll_smooth);
    } else if (app->popover == POP_RECENT) {
        i32 rrow_h = ui_sc(z, REC_POP_ROW_H_DP, REC_POP_ROW_MIN);
        i32 chrome_h = note_recent_chrome_h(z, count);
        i32 nav_bot = app->anchors.tabs_h + app->anchors.tool_h;
        i32 pop_top = i32_max(0, nav_bot - 1);
        i32 avail_h = i32_max(1, win_h - pop_top);
        i32 max_h = i32_min(avail_h, note_pop_fit_dim(z, REC_POP_H_DP, REC_POP_MIN_H,
                                                      avail_h - POP_EDGE_PAD));
        i32 want_h = chrome_h + i32_max(1, count) * rrow_h;
        i32 view_h = i32_max(rrow_h, i32_min(want_h, max_h) - chrome_h);
        note_pop_scroll_to_idx(&app->recent_pop_scroll, app->pop_kbd_idx, count,
                               rrow_h, view_h, app->scroll_smooth);
    }
}

static void note_pop_kbd_commit(NoteApp *app, f64 now_sec) {
    i32 idx = app->pop_kbd_idx;
    if (idx < 0) return;
    if (app->popover == POP_EOL) note_exec_eol_action(app, idx, now_sec);
    else if (app->popover == POP_LANG) note_exec_lang_action(app, idx);
    else if (app->popover == POP_TOOLS) {
        const NoteCmdDef *cmd = note_cmd_nth_flag(CMD_F_TOOLS, idx);
        if (cmd) (void)note_cmd_exec(app, cmd->id, now_sec);
    } else if (app->popover == POP_RECENT) note_exec_recent_action(app, idx);
    else if (app->popover == POP_CONTEXT) note_exec_context_action(app, idx, now_sec);
    else if (app->popover == POP_INDENT) note_exec_indent_action(app, idx, now_sec);
}

b32 note_handle_popover_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp) return 0;
    if (app->popover == POP_NONE) {
        if (app->show_search_panel && app->focus == FOCUS_SEARCH_PANEL) {
            for (isize i = 0; i < inp->key_count; ++i) {
                if (inp->keys[i].key == OS_KEY_ESCAPE) {
                    app->show_search_panel = 0;
                    app->focus = FOCUS_EDITOR;
                    if (out_redraw) *out_redraw = 1;
                    return 1;
                }
            }
        }
        return 0;
    }

    if (app->popover == POP_LINK || app->popover == POP_COMMENT || app->popover == POP_HISTORY) {
        return note_handle_gdocs_popover_keys(app, inp, now_sec, out_redraw);
    }
    if (app->popover == POP_COMPARE) return note_compare_handle_keys(app, inp, now_sec, out_redraw);
    if (app->popover == POP_KEYBINDS) return note_keybinds_handle_keys(app, inp, now_sec, out_redraw);
    if (note_is_menu_popover(app->popover)) return note_menu_handle_inp(app, inp, now_sec, out_redraw);
    if (inp->key_count <= 0) return 0;

    if (app->popover == POP_PALETTE) {
        return note_palette_handle_keys(app, inp, now_sec, out_redraw);
    }

    if (app->popover == POP_CONFIRM_CLOSE) {
        b32 consumed = 0;
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_RETURN || k == OS_KEY_S || k == OS_KEY_D) {
                note_exec_confirm_close(app, (k != OS_KEY_D) ? 1 : 0);
                if (out_redraw) *out_redraw = 1;
                consumed = 1;
                break;
            } else if (k == OS_KEY_ESCAPE) {
                note_confirm_close_cancel(app, out_redraw);
                consumed = 1;
                break;
            }
        }
        return consumed;
    }

    if (app->popover == POP_HELP) {
        b32 consumed = 0;
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_ESCAPE || k == OS_KEY_F1) {
                note_help_float_set_open(app, 0, app->help_sheet_tab);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if (app->help_sheet_tab &&
                (k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP ||
                 k == OS_KEY_PAGE_DOWN || k == OS_KEY_HOME || k == OS_KEY_END)) {
                f32 z = note_app_effective_scale(app);
                i32 win_w = (inp->win_w > 0) ? inp->win_w : app->tw.default_win_w;
                i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
                const NoteAppV3State *v3 = note_app_v3_get(app);
                Rect hr = (v3 && v3->help_win.has_rect) ? v3->help_win.rect : note_sheet_help_calc_rect(win_w, win_h, z);
                i32 vh = 0;
                f32 max_s = (f32)note_sheet_help_max_scroll(hr, z, &vh);
                f32 step = (f32)ui_sc(z, SHLP_ROW_H_DP, SHLP_ROW_MIN) * SHLP_KEY_STEP_ROWS;
                f32 page = f32_max(step, (f32)vh - step);
                f32 tgt = app->sheet_help_scroll.target_y;
                if (k == OS_KEY_UP)             tgt -= step;
                else if (k == OS_KEY_DOWN)      tgt += step;
                else if (k == OS_KEY_PAGE_UP)   tgt -= page;
                else if (k == OS_KEY_PAGE_DOWN) tgt += page;
                else if (k == OS_KEY_HOME)      tgt = 0.0f;
                else                            tgt = max_s;
                smooth_scroll_jump(&app->sheet_help_scroll, tgt, max_s, app->scroll_smooth);
                if (out_redraw) *out_redraw = 1;
                consumed = 1;
            }
        }
        return consumed;
    }

    if (app->popover == POP_CHANGELOG) {
        f32 z = note_app_effective_scale(app);
        i32 win_w = (inp->win_w > 0) ? inp->win_w : app->tw.default_win_w;
        i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
        Rect pop_r = note_changelog_calc_rect(win_w, win_h, z);
        i32 pad = ui_sc(z, HELPPOP_PAD_DP, HELPPOP_PAD_MIN);
        i32 hdr_h = note_pop_hdr_height(z);
        Rect client = rect_pad(pop_r, 1);
        (void)rect_cut_top(&client, hdr_h + 1);
        Rect box_r = rect_pad(client, pad);
        if (box_r.h < UPOP_BOX_EMPTY_MIN) box_r.h = UPOP_BOX_EMPTY_MIN;
        i32 view_h = box_r.h;
        f32 max_s = (f32)note_changelog_measure_max_scroll(app, box_r, z, &view_h);
        f32 step = (f32)ui_sc(z, CLPOP_KEY_STEP_DP, HELPPOP_ROW_H_MIN);
        f32 page = f32_max(step, (f32)view_h - step);
        b32 consumed = 0;
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_ESCAPE || k == OS_KEY_RETURN) {
                note_app_close_popover(app, 0);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if (k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP ||
                k == OS_KEY_PAGE_DOWN || k == OS_KEY_HOME || k == OS_KEY_END) {
                f32 tgt = app->changelog_scroll.target_y;
                if (k == OS_KEY_UP)             tgt -= step;
                else if (k == OS_KEY_DOWN)      tgt += step;
                else if (k == OS_KEY_PAGE_UP)   tgt -= page;
                else if (k == OS_KEY_PAGE_DOWN) tgt += page;
                else if (k == OS_KEY_HOME)      tgt = 0.0f;
                else                            tgt = max_s;
                smooth_scroll_jump(&app->changelog_scroll, tgt, max_s, app->scroll_smooth);
                if (out_redraw) *out_redraw = 1;
                consumed = 1;
            }
        }
        return consumed;
    }

    if (app->popover == POP_SETTINGS) {
        return note_handle_settings_sub_keys(app, inp, now_sec, out_redraw);
    }

    i32 count = note_pop_kbd_count(app);
    if (count <= 0) return 0;

    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        i32 nav = note_pop_list_nav_key(app, inp->keys[i].key, count, 0, 0, 0, 0, out_redraw);
        if (nav == POP_NAV_MOVED) {
            note_pop_kbd_autoscroll(app, inp, count);
            consumed = 1;
        } else if (nav == POP_NAV_COMMIT) {
            if (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count) {
                note_pop_kbd_commit(app, now_sec);
                if (out_redraw) *out_redraw = 1;
            }
            consumed = 1;
            break;
        }
    }
    return consumed;
}
