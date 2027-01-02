#pragma once

/*
 * app/note_ime.h — Inline IME Preedit Glue, Caret Spot Tracking & OS Frame Theme Sync (Pure C11).
 * Included by app/note_views.c right before app/note_editor_view.h.
 */

enum {
    NOTE_IME_LUMA_R     = 299,
    NOTE_IME_LUMA_G     = 587,
    NOTE_IME_LUMA_B     = 114,
    NOTE_IME_DARK_CUT   = 128000,
    NOTE_IME_R_SHIFT    = 16,
    NOTE_IME_G_SHIFT    = 8,
    NOTE_IME_NDB_FOCUS  = 0x100,
};

static inline b32 note_ime_color_is_dark(Color c) {
    i32 luma = (i32)c.r * NOTE_IME_LUMA_R + (i32)c.g * NOTE_IME_LUMA_G + (i32)c.b * NOTE_IME_LUMA_B;
    return (luma < NOTE_IME_DARK_CUT) ? 1 : 0;
}

static inline void note_ime_sync_frame_theme(NoteApp *app, const ThemePalette *th) {
    if (!app || !th) return;
    if (app->frame_theme_synced && app->last_frame_theme_id == app->theme_id) return;
    app->frame_theme_synced = 1;
    app->last_frame_theme_id = app->theme_id;
    b32 is_dark = note_ime_color_is_dark(th->bar_bg);
    u32 border_rgb = ((u32)th->bar_border.r << NOTE_IME_R_SHIFT) |
                     ((u32)th->bar_border.g << NOTE_IME_G_SHIFT) |
                     (u32)th->bar_border.b;
    u32 bg_rgb = ((u32)th->bg.r << NOTE_IME_R_SHIFT) |
                 ((u32)th->bg.g << NOTE_IME_G_SHIFT) |
                 (u32)th->bg.b;
    os_window_set_frame_theme(is_dark, border_rgb);
    os_window_set_bg_color(bg_rgb);
}

static inline b32 note_ime_has_text_focus(const NoteApp *app, const OS_Input *inp) {
    if (!app || !inp || !inp->focused) return 0;
    if (app->popover != POP_NONE) {
        if (app->focus == FOCUS_FONT_SEARCH && app->popover == POP_SETTINGS &&
            (app->settings_sub_open == SETTINGS_SUB_FONT ||
             app->settings_sub_open == SETTINGS_SUB_CODE_FONT)) {
            return 1;
        }
        if (app->focus == FOCUS_UPDATER_URL && app->popover == POP_UPDATER &&
            app->updater_source_open) {
            return 1;
        }
        if (app->focus == FOCUS_UPDATER_FALLBACK && app->popover == POP_UPDATER) return 1;
        if (app->focus == FOCUS_PALETTE && app->popover == POP_PALETTE) return 1;
        if (app->focus == FOCUS_KEYBIND_SEARCH && app->popover == POP_KEYBINDS &&
            app->keybind_rec_cmd == 0) {
            return 1;
        }
        if (app->focus == FOCUS_LANG_SEARCH || app->focus == FOCUS_SESSION_NAME ||
            app->focus == FOCUS_LINK_LABEL || app->focus == FOCUS_LINK_URL ||
            app->focus == FOCUS_COMMENT) {
            return 1;
        }
        return 0;
    }
    if (app->focus == FOCUS_FIND) return app->find_open ? 1 : 0;
    if (app->focus == FOCUS_REPLACE) return (app->find_open && app->replace_open) ? 1 : 0;
    if (app->focus == FOCUS_GOTO) return app->goto_open ? 1 : 0;
    if (app->focus == FOCUS_SEARCH_PANEL || app->focus == FOCUS_ADDRESS ||
        app->focus == FOCUS_LANG_SEARCH || app->focus == FOCUS_SESSION_NAME ||
        app->focus == FOCUS_LINK_LABEL || app->focus == FOCUS_LINK_URL ||
        app->focus == FOCUS_COMMENT || app->focus == FOCUS_CONSOLE ||
        app->focus == FOCUS_UPDATER_FALLBACK ||
        app->focus == (NoteFocusKind)NOTE_IME_NDB_FOCUS) {
        return 1;
    }
    return (app->focus == FOCUS_EDITOR) ? 1 : 0;
}

static inline void note_ime_draw_and_spot(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                          const OS_Input *inp, OS_FontStyle font, i32 fpx,
                                          i32 cx, i32 y, i32 lh, Rect clip_r, i32 caret_w, Color bg) {
    i32 spot_x = cx;
    i32 spot_w = caret_w;
    if (inp && inp->ime_active && inp->ime_len > 0) {
        UiImeStyle ist = { bg, th->bar_border, th->text, th->muted_text, th->accent_bg, th->caret, caret_w };
        i32 pre_w = 0;
        Rect box = ui_draw_ime_preedit(c, font, fpx, cx, y, lh, clip_r, inp, &ist, &pre_w);
        spot_x = box.x;
        spot_w = i32_max(caret_w, pre_w);
    } else if (app->caret_visible) {
        draw_rect_fill(c, rect_make(cx, y + 1, caret_w, i32_max(UI_IME_CARET_MIN_H, lh - 2)), th->caret);
    }
    os_window_set_ime_spot(spot_x, y, spot_w, lh);
    app->caret_anchor_rect = rect_make(spot_x, y, i32_max(2, spot_w), lh);
    app->caret_anchor_tab = tab_h_from_idx0(app->active_tab);
    app->caret_anchor_valid = 1;
}

static inline void note_ime_draw_editor_caret(NoteApp *app, const NoteTab *tab,
                                              SwCanvas *c, const ThemePalette *th,
                                              const OS_Input *inp, Str lstr,
                                              i64 line_doc_start, i32 seg_start, i32 seg_end,
                                              b32 is_last_subrow, i32 base_x, i32 row_y,
                                              i32 lh, i32 fpx, i32 eff_tab_w,
                                              Rect text_r, i32 caret_w) {
    if (app->focus != FOCUS_EDITOR || app->popover != POP_NONE || !inp->focused) return;
    i64 rel_cur = tab->doc.cursor - line_doc_start;
    b32 on_seg = (rel_cur >= seg_start && rel_cur < seg_end) ||
                 (is_last_subrow && rel_cur == seg_end);
    if (!on_seg) return;
    OS_FontStyle fstyle = editor_tab_font_style(tab);
    i32 cx = base_x + note_measure_span_px(lstr, seg_start, (i32)rel_cur, 0,
                                           fstyle, fpx, eff_tab_w);
    note_ime_draw_and_spot(app, c, th, inp, fstyle, fpx, cx, row_y, lh,
                           text_r, caret_w, th->cur_line_bg);
}

typedef struct {
    NoteFocusKind   focus;
    i32             tab;
    NotePopoverKind popover;
} NoteImeSnap;

static inline NoteImeSnap note_ime_snap(const NoteApp *app) {
    NoteImeSnap s = { app->focus, app->active_tab, app->popover };
    return s;
}

static inline void note_ime_finish_frame(const NoteApp *app, const OS_Input *inp,
                                         NoteImeSnap pre) {
    if (inp->ime_active &&
        (app->focus != pre.focus || app->active_tab != pre.tab || app->popover != pre.popover)) {
        os_window_ime_commit();
    }
    if (!note_ime_has_text_focus(app, inp)) {
        os_window_set_ime_spot(0, 0, 0, 0);
    }
}
