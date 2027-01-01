#pragma once

#include "app/note_sheet_syn.h"

/*
 * app/note_sheet_help.h — Auto-Populated Spreadsheet & Formula Cheatsheet Card (Pure C11).
 *
 * Included by app/note_popovers.c right before app/note_ctx_pop.h.
 * Reads formula metadata live from note_sheet_fn_specs() (app/note_sheet_eval.h) and
 * table commands live from note_commands_table() (app/note_commands.h) so the card never
 * drifts from the engine. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

enum {
    SHLP_MIN_W      = 560,
    SHLP_MIN_H      = 300,
    SHLP_PAD_MIN    = 10,
    SHLP_ROW_MIN    = 18,
    SHLP_SEC_MIN    = 20,
    SHLP_GAP_MIN    = 6,
    SHLP_SYN_H_MIN  = 40,
    SHLP_MAX_CATS   = 8,
    SHLP_SYN_PAD_X  = 8,
    SHLP_SYN_PAD_Y  = 5,
    SHLP_TITLE_MIN  = 110,
    SHLP_SYN_COL_PC     = 46,
    SHLP_PCT_DIV        = 100,
    SHLP_SB_MIN_W       = 8,
    SHLP_SINGLE_COL_MIN = 460,
};

static const f32 SHLP_W_DP          = 780.0f;
static const f32 SHLP_H_DP          = 540.0f;
static const f32 SHLP_PAD_DP        = 12.0f;
static const f32 SHLP_ROW_H_DP      = 20.0f;
static const f32 SHLP_SEC_H_DP      = 22.0f;
static const f32 SHLP_COL_GAP_DP    = 18.0f;
static const f32 SHLP_SEC_GAP_DP    = 8.0f;
static const f32 SHLP_GAP_DP        = 6.0f;
static const f32 SHLP_SYN_H_DP      = 46.0f;
static const f32 SHLP_WHEEL_DP      = 44.0f;
static const f32 SHLP_ROUND_HALF    = 0.5f;
static const f32 SHLP_KEY_STEP_ROWS = 2.0f;
static const f32 SHLP_SINGLE_COL_DP = 520.0f;

static Rect g_help_float_hdr_r = {0};

typedef struct {
    const char *action;
    const char *keys;
} SheetHelpShortcutRow;

static const SheetHelpShortcutRow kSheetHelpGridKeys[] = {
    { "Edit / Commit / Cancel",  "F2 or Dbl-Click / Enter / Esc" },
    { "Move & Auto-Append Row",  "Arrows, Tab / Shift+Tab" },
    { "Jump to Data Block Edge", "Ctrl+Arrow (+Shift to select)" },
    { "Select Column / Row",     "Ctrl+Space / Shift+Space" },
    { "Fill Down / Fill Right",  "Ctrl+D / Ctrl+R" },
    { "Auto-Fill Series / Copy", "Drag corner (Ctrl=series)" },
    { "Bold / Italic / Underl.", "Ctrl+B / Ctrl+I / Ctrl+U" },
    { "Move / Duplicate Rows",   "Alt+Up/Dn / Alt+Shift+Dn" },
    { "Delete Row / Insert Date", "Ctrl+Shift+K / F5" },
    { "Toggle Grid / Raw Text",  "Ctrl+Shift+M" },
};

static Rect note_sheet_help_calc_rect(i32 win_w, i32 win_h, f32 z) {
    i32 avail_w = i32_max(SHLP_MIN_W, win_w - POP_EDGE_PAD);
    i32 avail_h = i32_max(SHLP_MIN_H, win_h - POP_EDGE_PAD);
    i32 pw = note_pop_fit_dim(z, SHLP_W_DP, SHLP_MIN_W, avail_w);
    i32 ph = note_pop_fit_dim(z, SHLP_H_DP, SHLP_MIN_H, avail_h);
    return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static i32 note_sheet_help_collect_cats(const NoteSheetFnSpec *specs, isize fn_cnt,
                                        const char *out_cats[SHLP_MAX_CATS]) {
    i32 n = 0;
    for (isize i = 0; i < fn_cnt; ++i) {
        b32 seen = 0;
        for (i32 k = 0; k < n; ++k) {
            if (cstr_eq(out_cats[k], specs[i].category)) {
                seen = 1;
                break;
            }
        }
        if (!seen && n < SHLP_MAX_CATS) out_cats[n++] = specs[i].category;
    }
    return n;
}

typedef struct {
    b32                    ready;
    const NoteSheetFnSpec *specs;
    isize                  fn_cnt;
    const char            *cats[SHLP_MAX_CATS];
    i32                    cat_cnt;
    const NoteCmdDef      *cmds;
    isize                  cmd_cnt;
    i32                    tbl_cmd_cnt;
} SheetHelpMetaCache;

static SheetHelpMetaCache g_sheet_help_meta = {0};

static const SheetHelpMetaCache *note_sheet_help_meta(void) {
    if (g_sheet_help_meta.ready) return &g_sheet_help_meta;
    g_sheet_help_meta.specs = note_sheet_fn_specs(&g_sheet_help_meta.fn_cnt);
    g_sheet_help_meta.cat_cnt = note_sheet_help_collect_cats(
        g_sheet_help_meta.specs, g_sheet_help_meta.fn_cnt, g_sheet_help_meta.cats);
    g_sheet_help_meta.cmds = note_commands_table(&g_sheet_help_meta.cmd_cnt);
    i32 tbl_cmds = 0;
    for (isize i = 0; i < g_sheet_help_meta.cmd_cnt; ++i) {
        if (cstr_eq(g_sheet_help_meta.cmds[i].category, "Table")) tbl_cmds++;
    }
    g_sheet_help_meta.tbl_cmd_cnt = tbl_cmds;
    g_sheet_help_meta.ready = 1;
    return &g_sheet_help_meta;
}

static i32 note_sheet_help_content_h(f32 z, b32 single_col) {
    const SheetHelpMetaCache *m = note_sheet_help_meta();
    i32 sec_h = ui_sc(z, SHLP_SEC_H_DP, SHLP_SEC_MIN);
    i32 row_h = ui_sc(z, SHLP_ROW_H_DP, SHLP_ROW_MIN);
    i32 sec_gap = ui_sc(z, SHLP_SEC_GAP_DP, SHLP_GAP_MIN);
    i32 left_h = m->cat_cnt * sec_h + (i32)m->fn_cnt * row_h + i32_max(0, m->cat_cnt - 1) * sec_gap;
    i32 right_h = sec_h + (i32)countof(kSheetHelpGridKeys) * row_h + sec_gap + sec_h + m->tbl_cmd_cnt * row_h;
    return single_col ? (left_h + sec_gap + right_h) : i32_max(left_h, right_h);
}

static i32 note_sheet_help_max_scroll(Rect pop_rect, f32 z, i32 *out_view_h) {
    i32 hdr_h = note_pop_hdr_height(z);
    i32 pad = ui_sc(z, SHLP_PAD_DP, SHLP_PAD_MIN);
    i32 gap = ui_sc(z, SHLP_GAP_DP, SHLP_GAP_MIN);
    i32 syn_h = ui_sc(z, SHLP_SYN_H_DP, SHLP_SYN_H_MIN);
    Rect client = rect_pad(pop_rect, 1);
    (void)rect_cut_top(&client, hdr_h + 1);
    Rect body = rect_pad(client, pad);
    b32 single_col = (body.w < ui_sc(z, SHLP_SINGLE_COL_DP, SHLP_SINGLE_COL_MIN)) ? 1 : 0;
    if (body.h > syn_h + gap + SHLP_SEC_MIN * 2) (void)rect_cut_top(&body, syn_h + gap);
    i32 view_h = i32_max(1, body.h);
    if (out_view_h) *out_view_h = view_h;
    return i32_max(0, note_sheet_help_content_h(z, single_col) - view_h);
}

static void note_draw_sheet_help_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    OS_FontMetrics fm12_b = os_font_metrics(OS_FONT_BOLD, pf.f12);
    OS_FontMetrics fm11_m = os_font_metrics(OS_FONT_MONO, pf.f11);
    i32 pad = ui_sc(z, SHLP_PAD_DP, SHLP_PAD_MIN);
    i32 gap = ui_sc(z, SHLP_GAP_DP, SHLP_GAP_MIN);
    i32 sec_h = ui_sc(z, SHLP_SEC_H_DP, SHLP_SEC_MIN);
    i32 row_h = ui_sc(z, SHLP_ROW_H_DP, SHLP_ROW_MIN);
    i32 col_gap = ui_sc(z, SHLP_COL_GAP_DP, SHLP_PAD_MIN);
    i32 sec_gap = ui_sc(z, SHLP_SEC_GAP_DP, SHLP_GAP_MIN);
    i32 syn_h = ui_sc(z, SHLP_SYN_H_DP, SHLP_SYN_H_MIN);

    Rect client = {0};
    Rect hdr_r = {0};
    if (!note_pop_clipped_hdr_begin(ui, puf, pop_rect, z, &hdr_r, &client)) {
        note_help_float_set_open(app, 0, app->help_sheet_tab);
        return;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, note_tr(app, STR("Shortcuts")), pf.f11, 1, SHLP_TITLE_MIN)) {
        app->help_sheet_tab = 0;
        puf->allow_input = 0;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    if (note_pop_hdr_btn(puf, th, &hdr_r, note_tr(app, STR("Full Guide")), pf.f11, 1, SHLP_TITLE_MIN)) {
        (void)note_help_open_uri(app, STR("help://spreadsheet"), 0);
        note_help_float_set_open(app, 0, app->help_sheet_tab);
        puf->allow_input = 0;
        *ui->f.needs_redraw = 1;
        app->immediate_redraw = 1;
    }
    g_help_float_hdr_r = hdr_r;
    Str raw_title = str_fmt(&app->frame, "NoteDesk v%s \xE2\x80\x94 Spreadsheets & Formulas", NOTE_VERSION_STR);
    note_pop_hdr_title(app, c, th, hdr_r, z, pf.f13, raw_title);

    Rect body = rect_pad(client, pad);
    b32 single_col = (body.w < ui_sc(z, SHLP_SINGLE_COL_DP, SHLP_SINGLE_COL_MIN)) ? 1 : 0;
    if (body.h > syn_h + gap + sec_h * 2) {
        Rect syn_r = rect_cut_top(&body, syn_h);
        (void)rect_cut_top(&body, gap);
        draw_rect_fill(c, syn_r, th->tab_bg);
        draw_rect_outline(c, syn_r, th->bar_border, 1);
        Rect si = rect_make(syn_r.x + SHLP_SYN_PAD_X, syn_r.y + SHLP_SYN_PAD_Y,
                            i32_max(1, syn_r.w - SHLP_SYN_PAD_X * 2),
                            i32_max(1, syn_r.h - SHLP_SYN_PAD_Y * 2));
        i32 lh_top = si.h / 2;
        Str l1 = note_pop_ellipsize(&app->frame, OS_FONT_MONO, pf.f11,
                                    STR("Refs: A1 \xC2\xB7 A1:C10 \xC2\xB7 $A$1 \xC2\xB7 A:A / $A \xC2\xB7 [Header] \xC2\xB7 =2^8 \xC2\xB7 =150*20%"),
                                    si.w);
        Str l2 = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11,
                                    STR("Ops (= <> < <= > >=) return 1/0 \xC2\xB7 =IF(A1>=10, B1*0.9, B1) \xC2\xB7 =SUMIF(A:A, \">0\", B:B)"),
                                    si.w);
        canvas_push_clip(c, si);
        i32 y1 = si.y + (lh_top - fm11_m.line_height) / 2;
        i32 y2 = si.y + lh_top + (si.h - lh_top - pf.fm11.line_height) / 2;
        if (app->syntax_highlight) {
            (void)note_sheet_draw_syn_text(c, th, OS_FONT_MONO, pf.f11, si.x, y1, l1, th->text);
            (void)note_sheet_draw_syn_text(c, th, OS_FONT_REGULAR, pf.f11, si.x, y2, l2, th->muted_text);
        } else {
            draw_text(c, OS_FONT_MONO, pf.f11, si.x, y1, l1, th->text);
            draw_text(c, OS_FONT_REGULAR, pf.f11, si.x, y2, l2, th->muted_text);
        }
        canvas_pop_clip(c);
    }

    i32 content_h = note_sheet_help_content_h(z, single_col);
    i32 view_h = i32_max(1, body.h);
    i32 max_scroll = i32_max(0, content_h - view_h);
    b32 need_sb = (max_scroll > 0) ? 1 : 0;
    i32 sb_w = need_sb ? ui_sc(z, app->tw.sbar_w, SHLP_SB_MIN_W) : 0;
    Rect sb_r = need_sb ? rect_cut_right(&body, sb_w) : rect_make(0, 0, 0, 0);
    if (need_sb && body.w > gap) (void)rect_cut_right(&body, gap);

    f32 max_s = (f32)max_scroll;
    (void)ui_scroll_wheel_step(&app->sheet_help_scroll, inp, client, max_s,
                               SHLP_WHEEL_DP * z, note_effective_scroll_speed(app),
                               ui->f.dt, app->scroll_smooth, puf->allow_input,
                               &app->animating, app->scroll_smooth ? 0 : ui->f.needs_redraw);
    if ((app->sheet_help_scroll.cur_y <= 0.0f && app->sheet_help_scroll.target_y <= 0.0f) ||
        (app->sheet_help_scroll.cur_y >= max_s && app->sheet_help_scroll.target_y >= max_s)) {
        app->sheet_help_scroll.vel_y = 0.0f;
    }
    b32 scroll_moving = (ui_wheel_has_y(inp) || app->sheet_help_scroll.dragging_bar ||
                         app->sheet_help_scroll.cur_y != app->sheet_help_scroll.target_y ||
                         app->sheet_help_scroll.vel_y != 0.0f) ? 1 : 0;
    i32 sy = i32_clamp(0, (i32)f32_floor(app->sheet_help_scroll.cur_y + SHLP_ROUND_HALF), max_scroll);

    Rect left_clip = body;
    Rect right_clip = body;
    if (!single_col) {
        i32 col_w = i32_max(POP_ROW_MIN_SZ, (body.w - col_gap) / 2);
        left_clip = rect_cut_left(&body, col_w);
        (void)rect_cut_left(&body, col_gap);
        right_clip = body;
    }

    /* Left column: Auto-populated formula reference from kNoteSheetFnSpecs[] */
    const SheetHelpMetaCache *meta = note_sheet_help_meta();
    isize fn_cnt = meta->fn_cnt;
    const NoteSheetFnSpec *specs = meta->specs;
    const char *const *cats = meta->cats;
    i32 cat_cnt = meta->cat_cnt;
    i32 syn_col_w = i32_max(POP_ROW_MIN_SZ, (left_clip.w * SHLP_SYN_COL_PC) / SHLP_PCT_DIV);
    i32 desc_col_w = i32_max(POP_ROW_MIN_SZ, left_clip.w - syn_col_w - gap);

    canvas_push_clip(c, left_clip);
    i32 ly = left_clip.y - sy;
    for (i32 ci = 0; ci < cat_cnt; ++ci) {
        if (ci > 0) ly += sec_gap;
        if (ly + sec_h > left_clip.y && ly < left_clip.y + left_clip.h) {
            draw_text(c, OS_FONT_BOLD, pf.f12, left_clip.x, ly + (sec_h - fm12_b.line_height) / 2,
                      str_from_cstr(cats[ci]), th->text);
        }
        ly += sec_h;
        for (isize fi = 0; fi < fn_cnt; ++fi) {
            if (!cstr_eq(specs[fi].category, cats[ci])) continue;
            if (ly + row_h > left_clip.y && ly < left_clip.y + left_clip.h) {
                Rect rr = rect_make(left_clip.x, ly, left_clip.w, row_h);
                Str syn_s = note_pop_ellipsize(&app->frame, OS_FONT_MONO, pf.f11,
                                               str_from_cstr(specs[fi].syntax), syn_col_w);
                Str desc_s = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11,
                                                str_from_cstr(specs[fi].desc), desc_col_w);
                i32 syn_y = rr.y + (row_h - fm11_m.line_height) / 2;
                if (app->syntax_highlight) {
                    (void)note_sheet_draw_syn_text(c, th, OS_FONT_MONO, pf.f11, rr.x, syn_y, syn_s, th->text);
                } else {
                    draw_text(c, OS_FONT_MONO, pf.f11, rr.x, syn_y, syn_s, th->text);
                }
                draw_text(c, OS_FONT_REGULAR, pf.f11, rr.x + syn_col_w + gap,
                          rr.y + (row_h - pf.fm11.line_height) / 2, desc_s, th->muted_text);
                if (!scroll_moving && ui_region_contains(left_clip, inp->mouse_x, inp->mouse_y) &&
                    ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) {
                    Str tip = specs[fi].alias[0]
                                  ? str_fmt(&app->frame, "%s (alias %s)  \xC2\xB7  Ex: %s",
                                            specs[fi].syntax, specs[fi].alias, specs[fi].example)
                                  : str_fmt(&app->frame, "%s  \xC2\xB7  Ex: %s",
                                            specs[fi].syntax, specs[fi].example);
                    note_chrome_set_tooltip(ui, &app->anchors, rr, tip, 1);
                }
            }
            ly += row_h;
        }
    }
    canvas_pop_clip(c);

    /* Right column: Grid shortcuts + live Table commands from kNoteCommands[] */
    canvas_push_clip(c, right_clip);
    i32 ry = single_col ? (ly + sec_gap) : (right_clip.y - sy);
    if (ry + sec_h > right_clip.y && ry < right_clip.y + right_clip.h) {
        draw_text(c, OS_FONT_BOLD, pf.f12, right_clip.x, ry + (sec_h - fm12_b.line_height) / 2,
                  STR("Grid Shortcuts & Mouse"), th->text);
    }
    ry += sec_h;
    for (isize i = 0; i < (isize)countof(kSheetHelpGridKeys); ++i) {
        if (ry + row_h > right_clip.y && ry < right_clip.y + right_clip.h) {
            Str ks = str_from_cstr(kSheetHelpGridKeys[i].keys);
            i32 kw = os_text_width(OS_FONT_BOLD, pf.f11, ks);
            i32 lw_max = i32_max(POP_ROW_MIN_SZ, right_clip.w - kw - gap);
            Str act_s = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11,
                                           str_from_cstr(kSheetHelpGridKeys[i].action), lw_max);
            i32 ty = ry + (row_h - pf.fm11.line_height) / 2;
            draw_text(c, OS_FONT_REGULAR, pf.f11, right_clip.x, ty, act_s, th->muted_text);
            draw_text(c, OS_FONT_BOLD, pf.f11, right_clip.x + right_clip.w - kw, ty, ks, th->text);
        }
        ry += row_h;
    }

    ry += sec_gap;
    if (ry + sec_h > right_clip.y && ry < right_clip.y + right_clip.h) {
        draw_text(c, OS_FONT_BOLD, pf.f12, right_clip.x, ry + (sec_h - fm12_b.line_height) / 2,
                  STR("Table & Column Commands (Ctrl+P)"), th->text);
    }
    ry += sec_h;
    isize cmd_cnt = meta->cmd_cnt;
    const NoteCmdDef *cmds = meta->cmds;
    for (isize i = 0; i < cmd_cnt; ++i) {
        if (!cstr_eq(cmds[i].category, "Table")) continue;
        if (ry + row_h > right_clip.y && ry < right_clip.y + right_clip.h) {
            char kb_buf[NOTE_TITLE_CAP];
            Str ks = note_cmd_shortcut_label(app, cmds[i].id, kb_buf, (isize)sizeof(kb_buf));
            i32 kw = (ks.len > 0) ? os_text_width(OS_FONT_BOLD, pf.f11, ks) : 0;
            i32 lw_max = i32_max(POP_ROW_MIN_SZ, right_clip.w - kw - (kw > 0 ? gap : 0));
            Str lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11,
                                         note_tr_cstr(app, cmds[i].label), lw_max);
            i32 ty = ry + (row_h - pf.fm11.line_height) / 2;
            draw_text(c, OS_FONT_REGULAR, pf.f11, right_clip.x, ty, lbl, th->muted_text);
            if (kw > 0) draw_text(c, OS_FONT_BOLD, pf.f11, right_clip.x + right_clip.w - kw, ty, ks, th->text);
        }
        ry += row_h;
    }
    canvas_pop_clip(c);

    if (need_sb) {
        ui_scrollbar(puf, sb_r, (f32)content_h, (f32)view_h, &app->sheet_help_scroll);
    }
    canvas_pop_clip(c);
}
