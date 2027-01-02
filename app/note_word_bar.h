#pragma once

/*
 * app/note_word_bar.h — Slim 1-Row Word 95 Contextual Formatting Bar (Pure C11).
 *
 * Included by app/note_views.c (via app/note_views_dock.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_word_fmt.h"

enum {
    WBAR_MIN_BTN_H    = 18,
    WBAR_PAD_MIN      = 8,
    WBAR_ICON_MIN_W   = 22,
    WBAR_SEP_MIN      = 5,
    WBAR_SEP_PAD_DIV  = 4,
    WBAR_SEP_PAD_MIN  = 4,
    WBAR_STRIPE_H     = 2,
    WBAR_STYLE_COUNT  = 4,
    WBAR_INLINE_COUNT = 5,
    WBAR_ALIGN_COUNT  = 4,
    WBAR_BLOCK_COUNT  = 4,
    WBAR_EXPORT_COUNT = 3,
    WBAR_OVF_MIN_W    = 18,
};

static const f32 WBAR_BTN_PAD_DP = 14.0f;
static const f32 WBAR_ICON_W_DP  = 26.0f;
static const f32 WBAR_SEP_W_DP   = 7.0f;
static const f32 WBAR_OVF_W_DP   = 22.0f;
static const f64 WBAR_DBLCLK_SEC = 0.45;

static f64 g_wbar_fmt_click_t = 0.0;

typedef struct {
    const char    *label;
    const char    *tip;
    DrawIconId     icon;
    OS_FontStyle   font_style;
    NoteWordFmtCmd cmd;
    u32            flag;
} WordBarCmdSpec;

static const WordBarCmdSpec kWordBarStyles[WBAR_STYLE_COUNT] = {
    { "P",  "Normal Paragraph", DRAW_ICON_NONE, OS_FONT_REGULAR, NOTE_WFMT_NORMAL, WORD_FMT_NORMAL },
    { "H1", "Heading 1",        DRAW_ICON_NONE, OS_FONT_REGULAR, NOTE_WFMT_H1,     WORD_FMT_H1 },
    { "H2", "Heading 2",        DRAW_ICON_NONE, OS_FONT_REGULAR, NOTE_WFMT_H2,     WORD_FMT_H2 },
    { "H3", "Heading 3",        DRAW_ICON_NONE, OS_FONT_REGULAR, NOTE_WFMT_H3,     WORD_FMT_H3 },
};

static const WordBarCmdSpec kWordBarInline[WBAR_INLINE_COUNT] = {
    { "B", "Bold (**text**) \xC2\xB7 Ctrl+B",         DRAW_ICON_NONE,      OS_FONT_BOLD,    NOTE_WFMT_BOLD,      WORD_FMT_BOLD },
    { "I", "Italic (*text*) \xC2\xB7 Ctrl+I",         DRAW_ICON_NONE,      OS_FONT_ITALIC,  NOTE_WFMT_ITALIC,    WORD_FMT_ITALIC },
    { "U", "Underline (<u>text</u>) \xC2\xB7 Ctrl+U", DRAW_ICON_UNDERLINE, OS_FONT_REGULAR, NOTE_WFMT_UNDERLINE, WORD_FMT_UNDERLINE },
    { "S", "Strikethrough (~~text~~)",                DRAW_ICON_STRIKE,    OS_FONT_REGULAR, NOTE_WFMT_STRIKE,    WORD_FMT_STRIKE },
    { "H", "Highlight (==text==)",                    DRAW_ICON_HIGHLIGHT, OS_FONT_REGULAR, NOTE_WFMT_HIGHLIGHT, WORD_FMT_HIGHLIGHT },
};

static const WordBarCmdSpec kWordBarAlign[WBAR_ALIGN_COUNT] = {
    { "L", "Align Left",   DRAW_ICON_ALIGN_LEFT,    OS_FONT_REGULAR, NOTE_WFMT_ALIGN_LEFT,   WORD_FMT_ALIGN_LEFT },
    { "C", "Align Center", DRAW_ICON_ALIGN_CENTER,  OS_FONT_REGULAR, NOTE_WFMT_ALIGN_CENTER, WORD_FMT_ALIGN_CENTER },
    { "R", "Align Right",  DRAW_ICON_ALIGN_RIGHT,   OS_FONT_REGULAR, NOTE_WFMT_ALIGN_RIGHT,  WORD_FMT_ALIGN_RIGHT },
    { "J", "Justify",      DRAW_ICON_ALIGN_JUSTIFY, OS_FONT_REGULAR, NOTE_WFMT_ALIGN_JUST,   WORD_FMT_ALIGN_JUST },
};

static const WordBarCmdSpec kWordBarBlocks[WBAR_BLOCK_COUNT] = {
    { "-",  "Bullet List (- )",       DRAW_ICON_LIST_BULLET, OS_FONT_REGULAR, NOTE_WFMT_BULLET,   WORD_FMT_BULLET },
    { "1.", "Numbered List (1. )",    DRAW_ICON_LIST_NUMBER, OS_FONT_REGULAR, NOTE_WFMT_NUMBERED, WORD_FMT_NUMBERED },
    { "x",  "Task Checkbox (- [ ] )", DRAW_ICON_LIST_CHECK,  OS_FONT_REGULAR, NOTE_WFMT_CHECKBOX, WORD_FMT_CHECKBOX },
    { ">",  "Blockquote (> )",        DRAW_ICON_QUOTE,       OS_FONT_REGULAR, NOTE_WFMT_QUOTE,    WORD_FMT_QUOTE },
};

typedef struct {
    const char   *label;
    const char   *tip;
    NoteExportFmt fmt;
} WordBarExportSpec;

static const WordBarExportSpec kWordBarExports[WBAR_EXPORT_COUNT] = {
    { "PDF",  "Export Document as PDF",  NOTE_EXPORT_PDF },
    { "RTF",  "Export Document as RTF",  NOTE_EXPORT_RTF },
    { "HTML", "Export Document as HTML", NOTE_EXPORT_HTML },
};

static i32 word_bar_btn_w(f32 z, i32 fpx, Str lbl) {
    return os_text_width(OS_FONT_BOLD, fpx, lbl) + ui_sc(z, WBAR_BTN_PAD_DP, WBAR_PAD_MIN);
}

static void word_bar_draw_sep(SwCanvas *c, const ThemePalette *th, Rect *row, i32 sep_w, b32 *io_ovf) {
    if (row->w < sep_w) {
        if (io_ovf) *io_ovf = 1;
        row->w = 0;
        return;
    }
    Rect sr = rect_cut_left(row, sep_w);
    i32 pad = i32_max(WBAR_SEP_PAD_MIN, sr.h / WBAR_SEP_PAD_DIV);
    i32 h = i32_max(2, sr.h - pad * 2);
    draw_rect_fill(c, rect_make(sr.x + sr.w / 2, sr.y + pad, 1, h), th->bar_border);
}

static b32 word_bar_slot(NoteUi *ui, Rect *row, i32 fpx, Str lbl, Str tip,
                         b32 enabled, b32 active, b32 *io_ovf) {
    i32 w = word_bar_btn_w(ui->f.scale, fpx, lbl);
    if (row->w < w) {
        if (io_ovf) *io_ovf = 1;
        row->w = 0;
        return 0;
    }
    Rect r = rect_cut_left(row, w);
    UiBtnResult res = ui_button(&ui->f, r, lbl, fpx, enabled, active, 0, 1);
    if (active && r.w > 2) {
        draw_rect_fill(ui->f.c, rect_get_bottom(r, WBAR_STRIPE_H), ui->th->accent_bg);
    }
    if (res.hovered && tip.len > 0) {
        note_set_hover_tooltip(ui->app, tip, r.x + r.w / 2, r.y + r.h, 1, ui->now_sec);
        ui->app->anchors.hit_tooltip = 1;
    }
    return res.clicked;
}

static b32 word_bar_icon_slot(NoteUi *ui, Rect *row, DrawIconId icon, Str tip,
                              b32 enabled, b32 active, b32 *io_ovf) {
    i32 w = i32_max(row->h, ui_sc(ui->f.scale, WBAR_ICON_W_DP, WBAR_ICON_MIN_W));
    if (row->w < w) {
        if (io_ovf) *io_ovf = 1;
        row->w = 0;
        return 0;
    }
    Rect r = rect_cut_left(row, w);
    UiBtnResult res = ui_icon_button(&ui->f, r, icon, enabled, active, 0, 1);
    if (active && r.w > 2) {
        draw_rect_fill(ui->f.c, rect_get_bottom(r, WBAR_STRIPE_H), ui->th->accent_bg);
    }
    if (res.hovered && tip.len > 0) {
        note_set_hover_tooltip(ui->app, tip, r.x + r.w / 2, r.y + r.h, 1, ui->now_sec);
        ui->app->anchors.hit_tooltip = 1;
    }
    return res.clicked;
}

static b32 word_bar_styled_slot(NoteUi *ui, Rect *row, i32 fpx, OS_FontStyle fst,
                                Str lbl, Str tip, b32 enabled, b32 active, b32 *io_ovf) {
    i32 w = i32_max(row->h, ui_sc(ui->f.scale, WBAR_ICON_W_DP, WBAR_ICON_MIN_W));
    if (row->w < w) {
        if (io_ovf) *io_ovf = 1;
        row->w = 0;
        return 0;
    }
    Rect r = rect_cut_left(row, w);
    UiBtnResult res = ui_button(&ui->f, r, STR_EMPTY, fpx, enabled, active, 0, 1);
    OS_FontMetrics fm = os_font_metrics(fst, fpx);
    i32 tw = os_text_width(fst, fpx, lbl);
    Color fg = ui->th->text;
    if (!enabled) fg.a = UI_BTN_DISABLED_A;
    canvas_push_clip(ui->f.c, r);
    draw_text(ui->f.c, fst, fpx, r.x + (r.w - tw) / 2, r.y + (r.h - fm.line_height) / 2, lbl, fg);
    canvas_pop_clip(ui->f.c);
    if (active && r.w > 2) {
        draw_rect_fill(ui->f.c, rect_get_bottom(r, WBAR_STRIPE_H), ui->th->accent_bg);
    }
    if (res.hovered && tip.len > 0) {
        note_set_hover_tooltip(ui->app, tip, r.x + r.w / 2, r.y + r.h, 1, ui->now_sec);
        ui->app->anchors.hit_tooltip = 1;
    }
    return res.clicked;
}

static void word_bar_draw_cmd_group(NoteUi *ui, Rect *row, i32 fpx,
                                    const WordBarCmdSpec *specs, i32 count,
                                    b32 enabled, u32 fmt_flags, b32 *io_ovf) {
    for (i32 i = 0; i < count; ++i) {
        b32 act = ((fmt_flags & specs[i].flag) != 0u) ? 1 : 0;
        b32 clicked = 0;
        if (specs[i].icon != DRAW_ICON_NONE) {
            clicked = word_bar_icon_slot(ui, row, specs[i].icon, str_from_cstr(specs[i].tip), enabled, act, io_ovf);
        } else if (specs[i].font_style != OS_FONT_REGULAR) {
            clicked = word_bar_styled_slot(ui, row, fpx, specs[i].font_style,
                                           str_from_cstr(specs[i].label),
                                           str_from_cstr(specs[i].tip), enabled, act, io_ovf);
        } else {
            clicked = word_bar_slot(ui, row, fpx, str_from_cstr(specs[i].label),
                                    str_from_cstr(specs[i].tip), enabled, act, io_ovf);
        }
        if (clicked) {
            if (note_word_exec_fmt(ui->app, specs[i].cmd, ui->now_sec)) {
                ui->app->focus = FOCUS_EDITOR;
                *ui->f.needs_redraw = 1;
            }
        }
    }
}

static void word_bar_draw_gdocs_group(NoteUi *ui, Rect *row, i32 fpx,
                                      NoteTab *tab, b32 can_edit, b32 *io_ovf) {
    NoteApp *app = ui->app;
    if (word_bar_icon_slot(ui, row, DRAW_ICON_CLEAR_FMT,
                           STR("Clear Formatting (Ctrl+\\)"), can_edit, 0, io_ovf) && can_edit) {
        if (note_gdocs_clear_formatting(app, ui->now_sec)) {
            app->focus = FOCUS_EDITOR;
            *ui->f.needs_redraw = 1;
        }
    }

    Str fmt_tip = app->paint_fmt_locked
                      ? STR("Paint Format LOCKED (Ctrl+Alt+V to apply, click to stop)")
                      : (app->paint_fmt_active
                             ? STR("Paint Format Active (Ctrl+Alt+V to apply, double-click to lock)")
                             : STR("Paint Format (Ctrl+Alt+C to copy, double-click to lock)"));
    if (word_bar_icon_slot(ui, row, DRAW_ICON_PAINT_FMT, fmt_tip, can_edit, app->paint_fmt_active, io_ovf) && can_edit) {
        f64 dt = ui->now_sec - g_wbar_fmt_click_t;
        b32 is_dbl = (g_wbar_fmt_click_t > 0.0 && dt >= 0.0 && dt <= WBAR_DBLCLK_SEC) ? 1 : 0;
        if (app->paint_fmt_active && !app->paint_fmt_locked && is_dbl) {
            note_gdocs_paint_format_copy(app, 1);
            g_wbar_fmt_click_t = 0.0;
        } else if (app->paint_fmt_active && app->paint_fmt_locked) {
            app->paint_fmt_active = 0;
            app->paint_fmt_locked = 0;
            app->fast_paint.valid = 0;
            note_app_set_status(app, "Paint Format OFF");
            g_wbar_fmt_click_t = ui->now_sec;
        } else if (app->paint_fmt_active) {
            if (tab && doc_sel_range(&tab->doc, 0, 0)) {
                (void)note_gdocs_paint_format_apply(app, ui->now_sec);
            } else {
                app->paint_fmt_active = 0;
                app->fast_paint.valid = 0;
                note_app_set_status(app, "Paint Format OFF");
            }
            g_wbar_fmt_click_t = ui->now_sec;
        } else {
            note_gdocs_paint_format_copy(app, 0);
            g_wbar_fmt_click_t = ui->now_sec;
        }
        *ui->f.needs_redraw = 1;
    }

    if (word_bar_icon_slot(ui, row, DRAW_ICON_LINK,
                           STR("Insert Link (Ctrl+K)"), can_edit, app->popover == POP_LINK, io_ovf) && can_edit) {
        note_gdocs_open_link_popover(app);
        app->anchors.clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    if (word_bar_slot(ui, row, fpx, STR("Note"),
                      STR("Add Margin Comment (Ctrl+Alt+M)"),
                      can_edit, app->popover == POP_COMMENT, io_ovf) && can_edit) {
        note_gdocs_open_comment_popover(app);
        app->anchors.clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    if (word_bar_slot(ui, row, fpx, STR("Hist"),
                      STR("Local Version History"),
                      can_edit, app->popover == POP_HISTORY, io_ovf) && can_edit) {
        note_gdocs_open_history_popover(app);
        app->anchors.clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }
}

void note_word_draw_format_bar(NoteUi *ui, Rect bar_r) {
    if (!ui || !ui->app || bar_r.w <= 0 || bar_r.h <= 0) return;
    NoteApp *app = ui->app;
    NoteTab *tab = note_app_active_tab(app);
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("word_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar_r, 1), th->bar_border);

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 sep_w = ui_sc(z, WBAR_SEP_W_DP, WBAR_SEP_MIN);
    i32 ovf_w = ui_sc(z, WBAR_OVF_W_DP, WBAR_OVF_MIN_W);
    Rect row_full = rect_make(bar_r.x, bar_r.y, bar_r.w, i32_max(WBAR_MIN_BTN_H, bar_r.h - 1));
    Rect row = row_full;
    b32 overflow = 0;
    b32 can_edit = (tab && !tab->is_diff && !tab->doc.is_binary) ? 1 : 0;

    u32 fmt_flags = 0u;
    if (can_edit) note_word_active_fmt_state(tab, &fmt_flags);

    /* Group 1: Paragraph & Heading Styles */
    word_bar_draw_cmd_group(ui, &row, f12, kWordBarStyles, WBAR_STYLE_COUNT, can_edit, fmt_flags, &overflow);

    /* Group 2: Inline Formatting */
    word_bar_draw_sep(c, th, &row, sep_w, &overflow);
    word_bar_draw_cmd_group(ui, &row, f12, kWordBarInline, WBAR_INLINE_COUNT, can_edit, fmt_flags, &overflow);

    /* Group 3: Google Docs Quick Tools (Clear, Paint Format, Link, Comment, History) */
    word_bar_draw_sep(c, th, &row, sep_w, &overflow);
    word_bar_draw_gdocs_group(ui, &row, f12, tab, can_edit, &overflow);

    /* Group 4: Paragraph Alignment */
    word_bar_draw_sep(c, th, &row, sep_w, &overflow);
    word_bar_draw_cmd_group(ui, &row, f12, kWordBarAlign, WBAR_ALIGN_COUNT, can_edit, fmt_flags, &overflow);

    /* Group 5: Lists & Blockquote */
    word_bar_draw_sep(c, th, &row, sep_w, &overflow);
    word_bar_draw_cmd_group(ui, &row, f12, kWordBarBlocks, WBAR_BLOCK_COUNT, can_edit, fmt_flags, &overflow);

    /* Group 6: Page Layout, Paper Size, Page Break, Reveal Codes & Document Map */
    word_bar_draw_sep(c, th, &row, sep_w, &overflow);
    b32 page_on = (can_edit && tab->word_page_layout) ? 1 : 0;
    if (word_bar_slot(ui, &row, f12, STR("Page"),
                      page_on ? STR("Page Layout (Paginated) \xE2\x80\x94 Click for Pageless")
                              : STR("Pageless View \xE2\x80\x94 Click for Page Layout"),
                      can_edit, page_on, &overflow)) {
        note_word_toggle_page_layout(app);
        *ui->f.needs_redraw = 1;
    }
    b32 is_a4 = (can_edit && tab->word_paper_a4) ? 1 : 0;
    if (word_bar_slot(ui, &row, f12, is_a4 ? STR("A4") : STR("Ltr"),
                      is_a4 ? STR("Paper Size: A4 (click for US Letter)")
                            : STR("Paper Size: US Letter (click for A4)"),
                      can_edit, 0, &overflow) && can_edit) {
        tab->word_paper_a4 = !tab->word_paper_a4;
        tab->max_scroll_valid = 0;
        app->fast_paint.valid = 0;
        note_app_set_status(app, tab->word_paper_a4 ? "Paper Size: A4 (210x297mm)"
                                                    : "Paper Size: US Letter (8.5x11in)");
        *ui->f.needs_redraw = 1;
    }
    if (word_bar_slot(ui, &row, f12, STR("Break"), STR("Insert Page Break"), can_edit, 0, &overflow) && can_edit) {
        if (note_word_exec_fmt(app, NOTE_WFMT_PAGE_BREAK, ui->now_sec)) {
            app->focus = FOCUS_EDITOR;
            *ui->f.needs_redraw = 1;
        }
    }
    if (word_bar_icon_slot(ui, &row, DRAW_ICON_CODE,
                           STR("Toggle WordPerfect Reveal Codes (Alt+F3)"),
                           1, app->show_reveal_codes, &overflow)) {
        note_word_toggle_reveal_codes(app);
        *ui->f.needs_redraw = 1;
    }
    if (word_bar_icon_slot(ui, &row, DRAW_ICON_OUTLINE,
                           STR("Toggle Document Map / Outline (Ctrl+Shift+O)"),
                           1, app->show_outline, &overflow)) {
        note_word_toggle_outline(app);
        *ui->f.needs_redraw = 1;
    }

    /* Group 7: Export (PDF / RTF / HTML) */
    word_bar_draw_sep(c, th, &row, sep_w, &overflow);
    for (i32 i = 0; i < WBAR_EXPORT_COUNT; ++i) {
        if (word_bar_slot(ui, &row, f12, str_from_cstr(kWordBarExports[i].label),
                          str_from_cstr(kWordBarExports[i].tip), can_edit, 0, &overflow) && can_edit) {
            (void)note_app_export_doc(app, app->active_tab, kWordBarExports[i].fmt, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }

    if (overflow && row_full.w > ovf_w) {
        Rect ovf_r = rect_get_right(row_full, ovf_w);
        Str glyphs = STR("\xC2\xBB");
        OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, f12);
        i32 gw = os_text_width(OS_FONT_BOLD, f12, glyphs);
        draw_rect_fill(c, ovf_r, th->bar_bg);
        draw_rect_fill(c, rect_make(ovf_r.x, ovf_r.y + WBAR_SEP_PAD_MIN, 1,
                                    i32_max(2, ovf_r.h - WBAR_SEP_PAD_MIN * 2)), th->bar_border);
        draw_text(c, OS_FONT_BOLD, f12, ovf_r.x + (ovf_r.w - gw) / 2,
                  ovf_r.y + (ovf_r.h - fm.line_height) / 2, glyphs, th->muted_text);
        if (ui->f.allow_input && ui_region_contains(ovf_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
            note_set_hover_tooltip(app, STR("More Word Bar tools (widen window or use Ctrl+P)"),
                                   ovf_r.x + ovf_r.w / 2, ovf_r.y + ovf_r.h, 1, ui->now_sec);
            app->anchors.hit_tooltip = 1;
        }
    }

    note_surface_end(c);
}
