/*
 * app/note_popovers.c — NoteDesk Popovers: Settings, Tools, Recent, Language, EOL,
 * Updater, and Confirm-Close Modal (Pure C11, zero libc, zero OS headers).
 */

#include "app/note_ui.h"
#include "app/note_i18n.h"
#include "app/note_jobs.h"
#include "app/note_preview.h"
#include "app/note_modes.h"
#define NOTE_COMMANDS_IMPL
#include "app/note_commands.h"

enum {
    POP_PAD_MIN          = 3,   POP_CLAMP_MARGIN     = 6,   POP_EDGE_PAD         = 12,
    POP_MIN_CLAMP_H      = 100, POP_SHADOW_LAYERS    = 3,   POP_SHADOW_ALPHA     = 52,
    POP_SCRIM_ALPHA      = 110, POP_BYTES_PER_KB     = 1024,

    POP_SET_PAD_X_MIN    = 6,   POP_SET_PAD_Y_MIN    = 5,   POP_SET_HDR_MIN      = 14,
    POP_SET_SPD_MIN      = 13,  POP_SET_BTN_MIN_H    = 16,  POP_SET_MIN_W        = 224,
    POP_SET_BOT_PAD      = 10,

    POP_SEARCH_MIN_H     = 16,  POP_SEARCH_GAP_MIN   = 4,   POP_SB_MIN_W         = 6,
    POP_ROW_MIN_SZ       = 16,  POP_ROW_PAD_MIN      = 4,   POP_ROW_TEXT_GAP_MUL = 3,

    POP_LANG_MIN_W       = 150, POP_LANG_MIN_H       = 140, POP_EOL_MIN_W        = 150,
    POP_EOL_ROW_MIN      = 17,  POP_EOL_EXTRA_PAD    = 16,

    POP_CONF_MIN_W       = 340, POP_CONF_MIN_H       = 100, POP_CONF_PAD_MIN     = 10,
    POP_CONF_BTN_MIN_H   = 22,  POP_CONF_BTN_PAD_MIN = 10,  POP_CONF_BTN_SIDES   = 6,
    POP_CONF_GAP_MIN     = 6,   POP_CONF_MSG_GAP_MIN = 8,   POP_CONF_DANGER_BDR  = 160,
    POP_CONF_DANGER_HOV  = 38,  POP_CONF_DANGER_ACT  = 64,

    IND_OPT_SPACES       = 0,   IND_OPT_TABS         = 1,   IND_OPT_W2           = 2,
    IND_OPT_W4           = 3,   IND_OPT_W8           = 4,   IND_OPT_COUNT        = 5,
    IND_OPT_DIV_AFTER    = 1,   IND_W_2              = 2,   IND_W_4              = 4,
    IND_W_8              = 8,   IND_WIDTH_COUNT      = 3,   CPOP_DIV_H           = 5,
    CPOP_DIV_PAD         = 2,   CPOP_IND_MIN_W       = 150, CPOP_CHECK_MIN       = 8,
};

static const f32 POP_PAD_DP          = 4.0f;
static const f32 POP_EPS_TINY        = 0.001f;
static const f32 POP_SPD_SNAP        = 20.0f;
static const f32 POP_WHEEL_STEP_DP   = 96.0f;

static const f32 POP_SET_PAD_X_DP    = 12.0f;
static const f32 POP_SET_PAD_Y_DP    = 7.0f;
static const f32 POP_SET_HDR_DP      = 19.0f;
static const f32 POP_SET_SPD_DP      = 17.0f;
static const f32 POP_SET_BTN_H_DP    = 21.0f;
static const f32 POP_SET_W_DP        = 286.0f;
static const f32 POP_UPD_BTN_W_DP    = 96.0f;

static const f32 POP_LIST_PAD_DP     = 6.0f;
static const f32 POP_SEARCH_H_DP     = 22.0f;
static const f32 POP_LIST_GAP_DP     = 5.0f;
static const f32 POP_SB_W_DP         = 8.0f;
static const f32 POP_ROW_H_DP        = 22.0f;
static const f32 POP_ROW_PAD_DP      = 8.0f;

static const f32 POP_LANG_W_DP       = 190.0f;
static const f32 POP_LANG_H_DP       = 300.0f;
static const f32 POP_EOL_W_DP        = 176.0f;
static const f32 POP_EOL_ROW_DP      = 23.0f;

static const f32 POP_CONF_W_DP       = 440.0f;
static const f32 POP_CONF_PAD_DP     = 16.0f;
static const f32 POP_CONF_BTN_H_DP   = 26.0f;
static const f32 POP_CONF_BTN_PAD_DP = 14.0f;
static const f32 POP_CONF_GAP_DP     = 8.0f;
static const f32 POP_CONF_MSG_GAP_DP = 14.0f;
static const f32 CPOP_IND_W_DP       = 188.0f;
static const f32 CPOP_CHECK_DP       = 10.0f;

static const char *const kIndentLabels[IND_OPT_COUNT] = {
    "Indent with Spaces",
    "Indent with Tabs",
    "Width: 2",
    "Width: 4",
    "Width: 8",
};

static const char *const kNoteEolMenuLabels[NOTE_EOL_COUNT] = {
    "LF (Unix \\n)", "CRLF (Windows \\r\\n)", "CR (Classic \\r)",
};

/* ---- Shared Popover Helpers ---- */
static Str note_pop_ellipsize(Arena *a, OS_FontStyle style, i32 px, Str s, i32 max_w) { return note_prev_ellipsize(a, style, px, s, max_w); }
static Str note_pop_path_basename(Str path) { return note_prev_path_part(path, 1); }
static i32 note_pop_fit_dim(f32 z, f32 dp, i32 min_px, i32 avail_px) { return i32_min(ui_sc(z, dp, min_px), i32_max(min_px, avail_px)); }
static i32 note_pop_menu_width(const char *const *labels, i32 count, i32 font_px,
                               i32 pad_s, f32 z, i32 base_w, i32 max_w, i32 min_w) {
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    i32 widest = 0;
    for (i32 i = 0; i < count; ++i) {
        i32 tw = os_text_width(OS_FONT_BOLD, font_px, str_from_cstr(labels[i]));
        if (tw > widest) widest = tw;
    }
    i32 need = widest + text_pad * 2 + pad_s * 2 + POP_EOL_EXTRA_PAD;
    return i32_min(i32_max(base_w, need), i32_max(min_w, max_w));
}
static Rect note_pop_anchor_below(Rect btn, b32 right_align, i32 pw, i32 ph,
                                  i32 nav_bot, i32 win_w, i32 win_h) {
    i32 px = (btn.w > 0) ? (right_align ? (btn.x + btn.w - pw) : btn.x)
                         : (right_align ? (win_w - pw) : 0);
    i32 py = i32_max(0, nav_bot - 1);
    px = i32_clamp(0, px, i32_max(0, win_w - pw));
    py = i32_clamp(0, py, i32_max(0, win_h - ph));
    return rect_make(px, py, pw, ph);
}
static Rect note_pop_anchor_above(Rect btn, i32 pw, i32 ph, i32 win_w, i32 win_h, i32 status_h) {
    i32 px = (btn.w > 0) ? (btn.x + btn.w - pw) : (win_w - pw);
    i32 py = (btn.w > 0 ? btn.y : (win_h - status_h)) - ph;
    px = i32_clamp(0, px, i32_max(0, win_w - pw));
    py = i32_clamp(0, py, i32_max(0, win_h - ph));
    return rect_make(px, py, pw, ph);
}

#include "app/note_pop_hdr.h"

typedef struct {
    i32            f11;
    i32            f12;
    i32            f13;
    OS_FontMetrics fm11;
    OS_FontMetrics fm12;
} NotePopFonts;

static NotePopFonts note_pop_fonts_calc(const NoteApp *app, f32 z) {
    NotePopFonts f;
    f.f11 = ui_font_px(z, app->tw.font_ui_xs);
    f.f12 = ui_font_px(z, app->tw.font_ui_sm);
    f.f13 = ui_font_px(z, app->tw.font_ui_md);
    f.fm11 = os_font_metrics(OS_FONT_REGULAR, f.f11);
    f.fm12 = os_font_metrics(OS_FONT_REGULAR, f.f12);
    return f;
}

static b32 note_pop_clipped_hdr_begin(NoteUi *ui, UiFrame *puf, Rect pop_rect, f32 z,
                                      Rect *out_hdr, Rect *out_client) {
    canvas_push_clip(ui->f.c, rect_pad(pop_rect, 1));
    *out_hdr = note_pop_hdr_begin(ui->f.c, ui->th, pop_rect, z, out_client);
    if (note_pop_hdr_close(puf, ui->th, out_hdr)) {
        note_app_close_popover(ui->app, 0);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(ui->f.c);
        return 0;
    }
    return 1;
}

static b32 note_pop_centered_modal_begin(NoteUi *ui, Str surf_name, Str title, i32 pw, i32 ph,
                                         i32 f12, i32 pad, UiFrame *out_puf, Rect *out_body) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect pop_rect = rect_clamp_in(rect_make((c->w - pw) / 2, (c->h - ph) / 2, pw, ph),
                                  bounds, POP_CLAMP_MARGIN);
    b32 allow = !app->anchors.clicked_chrome_toggle;
    if (allow && !ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y) &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        return 0;
    }

    *out_puf = ui->f;
    out_puf->allow_input = allow;

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, surf_name, bounds, UI_WF_NONE);
    draw_rect_fill(c, bounds, rgba(0, 0, 0, POP_SCRIM_ALPHA));
    draw_soft_shadow(c, pop_rect, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, pop_rect, th->bar_bg);
    draw_rect_outline(c, pop_rect, th->bar_border, 1);

    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(out_puf, th, &hdr_r)) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        note_surface_end(c);
        return 0;
    }
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, title);
    *out_body = rect_pad(client, pad);
    return 1;
}

static i32 note_pop_two_btn_row(const UiFrame *puf, Rect *row, i32 f12, i32 gap, i32 bpad,
                                Str pri_lbl, Str sec_lbl, b32 pri_en, b32 sec_en) {
    i32 w_pri = os_text_width(OS_FONT_BOLD, f12, pri_lbl) + bpad * 2;
    i32 w_sec = os_text_width(OS_FONT_REGULAR, f12, sec_lbl) + bpad * 2;
    Rect r_pri = rect_cut_right(row, w_pri);
    (void)rect_cut_right(row, gap);
    Rect r_sec = rect_cut_right(row, w_sec);
    if (ui_button(puf, r_pri, pri_lbl, f12, pri_en, pri_en, 1, 0).clicked) return 1;
    if (ui_button(puf, r_sec, sec_lbl, f12, sec_en, 0, 0, 0).clicked) return -1;
    return 0;
}

#include "app/note_format.h"
#include "app/note_print.h"
#include "app/note_gdocs.h"
#include "app/note_history_pop.h"
#include "app/note_recent_pop.h"
#include "app/note_nav_hist_pop.h"
#include "app/note_compare_pop.h"
#include "app/note_settings_pop.h"
#include "app/note_updater_pop.h"
#include "app/note_palette.h"
#include "app/note_keybinds_pop.h"
#include "app/note_theme_studio.h"
#include "app/note_plugins_pop.h"
#define NOTE_MENU_IMPL
#include "app/note_menu.h"
#include "app/note_about_pop.h"
#include "app/note_setup_pop.h"
#include "app/note_export_pop.h"
#include "app/note_sessions_pop.h"
#include "app/note_margin_ui.h"
/* ---- Public Popover Lifecycle & Focused Text Input ---- */
void note_app_close_popover(NoteApp *app, b32 revert_preview) {
    if (!app) return;
    if (revert_preview) note_settings_revert_preview(app, 0);
    else {
        note_settings_clear_font_debounce(app);
        app->preview_kind = PREVIEW_NONE;
    }
    note_margin_pop_on_close(app, revert_preview);
    note_nav_hist_pop_on_close(app);
    app->settings_sub_open = SETTINGS_SUB_NONE;
    app->pop_pinned = 0;
    app->pop_fast_paint.valid = 0;
    app->pop_kbd_idx = IDX_NONE;
    app->menu_sel_idx = IDX_NONE;
    app->menu_kb_active = 0;
    app->menu_prev_valid = 0;
    app->ctx_kind = CTX_NONE;
    app->ctx_tab = tab_h_nil();
    app->ctx_ovl_idx = overlay_h_nil();
    app->dragging_scroll_slider = 0;
    app->recent_hover = recent_h_nil();
    app->recent_hover_since_sec = 0.0;
    app->keybind_rec_cmd = 0;
    if (app->focus == FOCUS_FONT_SEARCH || app->focus == FOCUS_LANG_SEARCH ||
        app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK ||
        app->focus == FOCUS_PALETTE || app->focus == FOCUS_KEYBIND_SEARCH ||
        app->focus == FOCUS_LINK_LABEL || app->focus == FOCUS_LINK_URL ||
        app->focus == FOCUS_COMMENT || app->focus == FOCUS_SESSION_NAME) {
        app->focus = FOCUS_EDITOR;
    }
    if (app->popover == POP_CONFIRM_CLOSE) {
        app->confirm_close_tab = tab_h_nil();
        app->confirm_quit_after = 0;
        app->confirm_replace_path[0] = 0;
        app->confirm_replace_scratch = 0;
    }
    if (note_kbd_assign_is_open(app)) note_kbd_assign_close(app);
    note_updater_sel_clear(app);
    app->popover = POP_NONE;
}

void note_app_toggle_popover(NoteApp *app, NotePopoverKind kind) {
    if (!app) return;
    if (kind == POP_HELP) {
        b32 open = !note_help_float_is_open(app);
        if (open && app->popover != POP_NONE && app->popover != POP_HELP) note_app_close_popover(app, 1);
        note_help_float_set_open(app, open, app->help_sheet_tab);
        return;
    }
    if (app->popover == kind) {
        note_app_close_popover(app, 1);
        return;
    }
    note_app_close_popover(app, 1);
    app->popover = kind;
    app->pop_kbd_idx = IDX_NONE;
    app->menu_sel_idx = IDX_NONE;
    app->menu_kb_active = 0;
    if (note_is_menu_popover(kind)) {
        app->menu_prev_mx = app->last_mouse_x;
        app->menu_prev_my = app->last_mouse_y;
        app->menu_prev_valid = 1;
    }
    if (kind == POP_SETTINGS) app->settings_sub_open = SETTINGS_SUB_NONE;
    else if (kind == POP_RECENT) {
        note_app_prune_missing_recent(app);
        mem_zero(&app->recent_pop_scroll, sizeof(app->recent_pop_scroll));
    } else if (kind == POP_LANG || kind == POP_COMPARE) mem_zero(&app->lang_pop_scroll, sizeof(app->lang_pop_scroll));
    else if (kind == POP_UPDATER) {
        mem_zero(&app->updater_pop_scroll, sizeof(app->updater_pop_scroll));
        const char *ref = app->update_url[0] ? app->update_url : NOTE_DEFAULT_UPDATE_URL;
        textbox_set(&app->updater_url_box, str_from_cstr(ref));
        textbox_set(&app->updater_fallback_box, str_from_cstr(app->update_fallback_url));
        if (app->updater.stage != UPD_STAGE_CHECKING &&
            app->updater.stage != UPD_STAGE_DOWNLOADING &&
            app->updater.stage != UPD_STAGE_AVAILABLE &&
            app->updater.stage != UPD_STAGE_READY_RESTART) {
            app->updater.stage = UPD_STAGE_CHECKING;
            app->updater.error[0] = 0;
            note_jobs_start_update_check(app);
        }
    } else if (kind == POP_CHANGELOG) mem_zero(&app->changelog_scroll, sizeof(app->changelog_scroll));
    else if (kind == POP_KEYBINDS) {
        app->keybind_rec_cmd = 0;
        textbox_clear(&app->keybind_search_box);
        mem_zero(&app->keybind_scroll, sizeof(app->keybind_scroll));
        app->focus = FOCUS_KEYBIND_SEARCH;
    } else if (kind == POP_THEME_STUDIO) (void)note_ts_ensure(app);
    else if (kind == POP_PLUGINS) mem_zero(&app->plugins_scroll, sizeof(app->plugins_scroll));
    else if (kind == POP_FIRST_RUN) note_setup_pop_on_open();
    else if (kind == POP_SESSIONS) note_sessions_pop_on_open(app);
}
void note_app_open_context_menu(NoteApp *app, NoteContextKind kind, i32 x, i32 y, i32 tab_idx) {
    if (!app || kind == CTX_NONE) return;
    note_app_close_popover(app, 1);
    app->popover = POP_CONTEXT;
    app->ctx_kind = kind;
    app->ctx_x = x;
    app->ctx_y = y;
    app->ctx_tab = tab_h_from_idx0(tab_idx);
    app->pop_kbd_idx = IDX_NONE;
}

void note_app_open_overlay_menu(NoteApp *app, i32 ovl_idx, i32 x, i32 y) {
    if (!app || !app->overlays || ovl_idx < 0 || ovl_idx >= app->overlay_count) return;
    note_app_close_popover(app, 1);
    app->popover = POP_CONTEXT;
    app->ctx_kind = CTX_OVERLAY;
    app->ctx_ovl_idx = overlay_h_from_idx0(ovl_idx);
    app->ctx_x = x;
    app->ctx_y = y;
    app->pop_kbd_idx = IDX_NONE;
}

void note_app_tick_font_preview(NoteApp *app, f64 now_sec) {
    if (!app || app->font_preview_due_sec <= 0.0) return;
    b32 is_editor = (app->settings_sub_open == SETTINGS_SUB_FONT &&
                     app->preview_kind == PREVIEW_FONT);
    b32 is_code = (app->settings_sub_open == SETTINGS_SUB_CODE_FONT &&
                   app->preview_kind == PREVIEW_CODE_FONT);
    if (app->popover != POP_SETTINGS || (!is_editor && !is_code)) {
        note_settings_clear_font_debounce(app);
        return;
    }
    if (now_sec < app->font_preview_due_sec) return;
    app->font_preview_due_sec = 0.0;
    const char *cur = is_code ? app->code_font : app->editor_font;
    if (app->font_preview_pending[0] && !cstr_eq(app->font_preview_pending, cur)) {
        if (is_code) note_app_apply_code_font_live(app, app->font_preview_pending);
        else note_app_apply_editor_font_live(app, app->font_preview_pending);
        app->immediate_redraw = 1;
    }
    app->font_preview_pending[0] = 0;
}

static void note_pop_handle_updater_url_input(NoteApp *app, const OS_Input *inp,
                                              TextBox *tb, char *dst, isize dst_cap,
                                              b32 *out_needs_redraw) {
    b32 submit = 0;
    if (textbox_handle_input(tb, inp, &app->frame, &submit)) {
        cstr_copy(dst, dst_cap, textbox_str(tb));
        note_app_mark_config_dirty(app, 1, app->last_time_sec);
        if (out_needs_redraw) *out_needs_redraw = 1;
    }
    if (submit) {
        app->updater.stage = UPD_STAGE_CHECKING;
        app->updater.error[0] = 0;
        note_jobs_start_update_check(app);
        if (out_needs_redraw) *out_needs_redraw = 1;
    }
}

void note_handle_popover_text_input(NoteApp *app, const OS_Input *inp, b32 *out_needs_redraw) {
    if (!app || !inp || app->focus == FOCUS_SEARCH_PANEL) return;
    if (app->focus == FOCUS_FONT_SEARCH &&
        (app->popover != POP_SETTINGS || !note_settings_is_font_sub(app->settings_sub_open))) app->focus = FOCUS_EDITOR;
    if (app->focus == FOCUS_LANG_SEARCH &&
        (app->popover != POP_SETTINGS || app->settings_sub_open != SETTINGS_SUB_LANG)) app->focus = FOCUS_EDITOR;
    if ((app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK) &&
        app->popover != POP_UPDATER) app->focus = FOCUS_EDITOR;
    if (app->focus == FOCUS_PALETTE && app->popover != POP_PALETTE) app->focus = FOCUS_EDITOR;
    if (app->focus == FOCUS_KEYBIND_SEARCH && app->popover != POP_KEYBINDS) app->focus = FOCUS_EDITOR;
    if ((app->focus == FOCUS_LINK_LABEL || app->focus == FOCUS_LINK_URL) &&
        app->popover != POP_LINK) app->focus = FOCUS_EDITOR;
    if (app->focus == FOCUS_COMMENT && app->popover != POP_COMMENT) app->focus = FOCUS_EDITOR;
    if (app->focus == FOCUS_SESSION_NAME && app->popover != POP_SESSIONS) app->focus = FOCUS_EDITOR;
    if (app->focus == FOCUS_FONT_SEARCH) {
        note_settings_handle_font_search_input(app, inp, out_needs_redraw);
    } else if (app->focus == FOCUS_LANG_SEARCH) {
        (void)note_i18n_handle_lang_input(app, inp, app->last_time_sec, out_needs_redraw);
    } else if (app->focus == FOCUS_PALETTE) {
        note_palette_handle_text_input(app, inp, out_needs_redraw);
    } else if (app->focus == FOCUS_KEYBIND_SEARCH) {
        note_keybinds_handle_text_input(app, inp, out_needs_redraw);
    } else if (app->focus == FOCUS_LINK_LABEL || app->focus == FOCUS_LINK_URL ||
               app->focus == FOCUS_COMMENT) {
        TextBox *tb = (app->focus == FOCUS_COMMENT)
                          ? &app->comment_box
                          : ((app->focus == FOCUS_LINK_URL) ? &app->link_url_box : &app->link_label_box);
        b32 submit = 0;
        if (textbox_handle_input(tb, inp, &app->frame, &submit) && out_needs_redraw) *out_needs_redraw = 1;
    } else if (app->focus == FOCUS_UPDATER_URL) {
        note_pop_handle_updater_url_input(app, inp, &app->updater_url_box,
                                          app->update_url, (isize)sizeof(app->update_url),
                                          out_needs_redraw);
    } else if (app->focus == FOCUS_UPDATER_FALLBACK) {
        note_pop_handle_updater_url_input(app, inp, &app->updater_fallback_box,
                                          app->update_fallback_url,
                                          (isize)sizeof(app->update_fallback_url),
                                          out_needs_redraw);
    } else if (app->focus == FOCUS_SESSION_NAME) {
        note_sessions_handle_text_input(app, inp, out_needs_redraw);
    }
}
/* ---- Language Picker Popover ---- */
static void note_exec_lang_action(NoteApp *app, i32 row_idx) {
    NoteTab *tab = note_app_active_tab(app);
    if (!app || !tab || row_idx < 0 || row_idx > SYN_LANG_COUNT) return;
    if (row_idx == 0) {
        tab->lang_manual = 0;
        note_app_clear_file_pref_field(app, tab, FPREF_LANG);
        note_app_refresh_tab_meta(app, tab);
        note_app_set_status(app, "Language set to Auto-detect");
    } else {
        SynLang li = (SynLang)(row_idx - 1);
        tab->lang = li;
        tab->lang_manual = 1;
        note_app_save_file_pref(app, tab, FPREF_LANG);
        note_tab_detect_indent(app, tab);
        Str lstr = syn_lang_label(li);
        note_app_set_status_fmt(app, "Language set to %.*s", (i32)lstr.len, lstr.cdata);
    }
    note_app_close_popover(app, 0);
}
static void note_draw_lang_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);

    Rect inner = rect_pad(pop_rect, pad);
    i32 total_rows = 1 + SYN_LANG_COUNT;
    f32 tot_h = (f32)(total_rows * row_h);
    Rect list_sb = {0};
    b32 need_sb = 0;
    UiFrame list_f = {0};
    if (!note_pop_begin_scroll_list(ui, puf, &inner, tot_h, sb_w, pop_allow_click,
                                    &app->lang_pop_scroll, &list_sb, &need_sb, &list_f)) {
        return;
    }
    Rect list_r = inner;
    NoteTab *tab = note_app_active_tab(app);
    i32 clicked_row = IDX_NONE;

    canvas_push_clip(c, list_r);
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->lang_pop_scroll.cur_y, list_r.w, (i32)tot_h);
    for (i32 i = 0; i < total_rows; ++i) {
        Rect rr = rect_cut_top(&row_rem, row_h);
        if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
        Str lbl = (i == 0) ? note_tr(app, STR("Auto-detect")) : syn_lang_label((SynLang)(i - 1));
        b32 is_cur = tab && ((i == 0) ? !tab->lang_manual
                                      : (tab->lang_manual && tab->lang == (SynLang)(i - 1)));
        b32 is_sel = (app->pop_kbd_idx >= 0) ? (i == app->pop_kbd_idx) : is_cur;
        if (ui_list_row(&list_f, rr, lbl, STR_EMPTY, f12, is_sel, pop_allow_click).clicked) {
            clicked_row = i;
        }
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->lang_pop_scroll);

    if (clicked_row >= 0 && tab) {
        note_exec_lang_action(app, clicked_row);
        *ui->f.needs_redraw = 1;
    }
}

/* ---- EOL Selector Popover ---- */
static void note_exec_eol_action(NoteApp *app, i32 idx, f64 now_sec) {
    NoteTab *tab = note_app_active_tab(app);
    if (!app || !tab || idx < 0 || idx >= NOTE_EOL_COUNT) return;
    NoteEol eol = (NoteEol)idx;
    (void)doc_convert_eol(&tab->doc, eol, now_sec);
    Str elbl = doc_eol_label(eol);
    note_app_set_status_fmt(app, "Line endings set to %.*s", (i32)elbl.len, elbl.cdata);
    note_app_close_popover(app, 0);
}
static void note_draw_eol_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_EOL_ROW_DP, POP_EOL_ROW_MIN);
    NoteTab *tab = note_app_active_tab(app);
    i32 cur_idx = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < NOTE_EOL_COUNT)
                      ? app->pop_kbd_idx : (tab ? (i32)tab->doc.eol : 0);

    UiMenuResult mr = ui_menu_list(puf, pop_rect, pad, row_h, f12,
                                   kNoteEolMenuLabels, NOTE_EOL_COUNT, cur_idx, pop_allow_click);
    if (mr.clicked_idx >= 0 && mr.clicked_idx < NOTE_EOL_COUNT && tab) {
        note_exec_eol_action(app, mr.clicked_idx, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
}

/* ---- Indent Menu Popover ---- */
static void note_exec_indent_action(NoteApp *app, i32 idx, f64 now_sec) {
    if (!app || idx < 0 || idx >= IND_OPT_COUNT) return;
    NoteTab *tab = note_app_active_tab(app);
    static const i32 kIndWidths[IND_WIDTH_COUNT] = { IND_W_2, IND_W_4, IND_W_8 };

    if (idx == IND_OPT_SPACES) {
        app->use_spaces = 1;
        if (tab) tab->tab_use_spaces = 1;
        note_app_set_status(app, "Indentation: Spaces");
    } else if (idx == IND_OPT_TABS) {
        app->use_spaces = 0;
        if (tab) tab->tab_use_spaces = 0;
        note_app_set_status(app, "Indentation: Tabs");
    } else {
        i32 w = kIndWidths[idx - IND_OPT_W2];
        app->tab_width = w;
        if (tab) tab->tab_indent_width = w;
        note_app_set_status_fmt(app, "Tab width: %d", w);
    }
    if (tab) {
        tab->indent_detected = 1;
        tab->indent_manual = 1;
        note_app_save_file_pref(app, tab, FPREF_INDENT);
    }
    note_app_mark_config_dirty(app, 1, now_sec);
    note_app_close_popover(app, 0);
}
static Rect note_indent_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                  i32 win_w, i32 win_h, f32 z) {
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 avail_w = win_w - POP_EDGE_PAD;
    const char *tr_ind[IND_OPT_COUNT];
    for (i32 i = 0; i < IND_OPT_COUNT; ++i) tr_ind[i] = note_tr_c(app, kIndentLabels[i]);
    i32 pw = note_pop_menu_width(tr_ind, IND_OPT_COUNT, f12, pad, z,
                                 ui_sc(z, CPOP_IND_W_DP, CPOP_IND_MIN_W),
                                 avail_w, CPOP_IND_MIN_W);
    i32 ph = IND_OPT_COUNT * row_h + CPOP_DIV_H + pad * 2;
    return note_pop_anchor_above(ca->indent_btn, pw, ph, win_w, win_h, ca->status_h);
}

static void note_draw_indent_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    NoteTab *tab = note_app_active_tab(app);
    b32 eff_sp = note_tab_effective_use_spaces(app, tab);
    i32 eff_tw = note_tab_effective_tab_width(app, tab);

    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 chk_sz = ui_sc(z, CPOP_CHECK_DP, CPOP_CHECK_MIN);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    Rect inner = rect_pad(pop_rect, pad);

    canvas_push_clip(c, inner);
    for (i32 i = 0; i < IND_OPT_COUNT; ++i) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        b32 is_cur = (i == IND_OPT_SPACES) ? eff_sp
                   : (i == IND_OPT_TABS)   ? !eff_sp
                   : (i == IND_OPT_W2)     ? (eff_tw == IND_W_2)
                   : (i == IND_OPT_W4)     ? (eff_tw == IND_W_4)
                                           : (eff_tw == IND_W_8);
        b32 is_sel = (app->pop_kbd_idx >= 0) ? (i == app->pop_kbd_idx) : is_cur;
        UiBtnResult rres = ui_list_row(puf, rr, note_tr_cstr(app, kIndentLabels[i]), STR_EMPTY,
                                       f12, is_sel, pop_allow_click);
        if (is_cur) {
            Rect ck_r = rect_make(rr.x + rr.w - text_pad - chk_sz,
                                  rr.y + (rr.h - chk_sz) / 2, chk_sz, chk_sz);
            Color ck_col = (is_sel && !rres.hovered) ? th->accent_fg : th->text;
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, ck_col);
        }
        if (rres.clicked) {
            note_exec_indent_action(app, i, ui->now_sec);
            *ui->f.needs_redraw = 1;
            break;
        }
        if (i == IND_OPT_DIV_AFTER) note_pop_draw_divider(c, th, &inner);
    }
    canvas_pop_clip(c);
}

/* ---- Unsaved Changes Confirm-Close Modal ---- */

static void note_exec_confirm_close(NoteApp *app, b32 do_save) {
    if (!app) return;
    i32 idx = tab_h_to_idx0(app->confirm_close_tab);
    b32 quit_after = app->confirm_quit_after;
    b32 has_replace = (app->confirm_replace_path[0] != 0) ? 1 : 0;
    const char *rpath = has_replace
                            ? str_to_cstr(&app->frame, str_from_cstr(app->confirm_replace_path))
                            : 0;
    b32 rscr = app->confirm_replace_scratch;
    app->confirm_replace_path[0] = 0;
    app->confirm_replace_scratch = 0;
    note_app_close_popover(app, 0);

    if (has_replace && rpath && rpath[0]) {
        if (do_save) {
            if (idx >= 0 && idx < app->tab_count && note_app_save_tab(app, idx, 0)) {
                (void)note_app_open_path_ex(app, rpath, rscr, 1);
            }
        } else {
            if (idx >= 0 && idx < app->tab_count) {
                app->tabs[idx].doc.dirty = 0;
            }
            (void)note_app_open_path_ex(app, rpath, rscr, 1);
        }
        return;
    }

    b32 ok = (idx >= 0 && idx < app->tab_count) && (!do_save || note_app_save_tab(app, idx, 0));
    if (ok) note_app_close_tab(app, idx, 1);
    if (quit_after && (!do_save || ok)) note_app_request_quit(app);
}

static void note_confirm_close_cancel(NoteApp *app, b32 *out_redraw) {
    app->confirm_quit_after = 0;
    app->confirm_replace_path[0] = 0;
    app->confirm_replace_scratch = 0;
    note_app_close_popover(app, 0);
    if (out_redraw) *out_redraw = 1;
}

static void note_draw_confirm_close_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm14 = os_font_metrics(OS_FONT_BOLD, f14);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, POP_CONF_PAD_DP, POP_CONF_PAD_MIN);
    i32 btn_h = ui_sc(z, POP_CONF_BTN_H_DP, POP_CONF_BTN_MIN_H);
    i32 gap = ui_sc(z, POP_CONF_GAP_DP, POP_CONF_GAP_MIN);
    i32 msg_gap = ui_sc(z, POP_CONF_MSG_GAP_DP, POP_CONF_MSG_GAP_MIN);

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(puf, th, &hdr_r)) {
        note_confirm_close_cancel(app, ui->f.needs_redraw);
        canvas_pop_clip(c);
        return;
    }
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, note_tr(app, STR("Unsaved Changes")));
    Rect body = rect_pad(client, pad);

    const char *tab_title = "document";
    if (tab_h_is_valid(app->confirm_close_tab) && tab_h_to_idx0(app->confirm_close_tab) < app->tab_count) {
        const NoteTab *ct = &app->tabs[tab_h_to_idx0(app->confirm_close_tab)];
        if (ct->display_title[0]) tab_title = ct->display_title;
    }
    Str raw_title = note_tr_fmt1(app, I18N_KEY_CONFIRM_SAVE_CHANGES_TO, str_from_cstr(tab_title));
    Str fit_title = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, f14, raw_title, body.w);
    Rect title_r = rect_cut_top(&body, fm14.line_height);
    draw_text(c, OS_FONT_BOLD, f14, title_r.x, title_r.y, fit_title, th->text);

    (void)rect_cut_top(&body, gap);
    Rect sub_r = rect_cut_top(&body, fm12.line_height);
    Str raw_sub = note_tr(app, app->confirm_replace_path[0]
                                   ? STR("Save changes before opening another file, or discard them?")
                                   : STR("Save changes before closing this tab, or discard them?"));
    Str sub_txt = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_sub, sub_r.w);
    draw_text(c, OS_FONT_REGULAR, f12, sub_r.x, sub_r.y, sub_txt, th->muted_text);

    (void)rect_cut_top(&body, msg_gap);
    Rect btn_row = rect_cut_bottom(&body, btn_h);

    Str lbl_save = note_tr(app, STR("Save"));
    Str lbl_discard = note_tr(app, STR("Discard Changes"));
    Str lbl_cancel = note_tr(app, STR("Cancel"));
    i32 bpad = ui_sc(z, POP_CONF_BTN_PAD_DP, POP_CONF_BTN_PAD_MIN);
    i32 tw_save = os_text_width(OS_FONT_BOLD, f12, lbl_save);
    i32 tw_discard = os_text_width(OS_FONT_REGULAR, f12, lbl_discard);
    i32 tw_cancel = os_text_width(OS_FONT_REGULAR, f12, lbl_cancel);
    i32 total_tw = tw_save + tw_discard + tw_cancel + gap * 2;
    i32 max_bpad = i32_max(POP_ROW_PAD_MIN, (btn_row.w - total_tw) / POP_CONF_BTN_SIDES);
    if (bpad > max_bpad) bpad = max_bpad;
    i32 w_save = tw_save + bpad * 2;
    i32 w_discard = tw_discard + bpad * 2;
    i32 w_cancel = tw_cancel + bpad * 2;

    Rect r_cancel = rect_cut_right(&btn_row, w_cancel);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_discard = rect_cut_right(&btn_row, w_discard);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_save = rect_cut_right(&btn_row, w_save);

    UiStyle danger_st = *puf->style;
    danger_st.text = th->danger_fg;
    danger_st.panel_border = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b,
                                  POP_CONF_DANGER_BDR);
    danger_st.active_border = th->danger_fg;
    danger_st.hover_bg = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b,
                              POP_CONF_DANGER_HOV);
    danger_st.active_bg = rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b,
                               POP_CONF_DANGER_ACT);
    UiFrame danger_f = *puf;
    danger_f.style = &danger_st;

    b32 hit_save = ui_button(puf, r_save, lbl_save, f12, 1, 1, 1, 0).clicked;
    b32 hit_discard = ui_button(&danger_f, r_discard, lbl_discard, f12, 1, 0, 0, 0).clicked;
    b32 hit_cancel = ui_button(puf, r_cancel, lbl_cancel, f12, 1, 0, 0, 0).clicked;
    if (hit_save || hit_discard) {
        note_exec_confirm_close(app, hit_save);
        *ui->f.needs_redraw = 1;
    } else if (hit_cancel) {
        note_confirm_close_cancel(app, ui->f.needs_redraw);
    }
    canvas_pop_clip(c);
}

#include "app/note_img_clip.h"
b32 note_handle_popover_keys_inner(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw);
#define note_handle_popover_keys note_handle_popover_keys_inner
#include "app/note_sheet_help.h"
#include "app/note_ctx_pop.h"
#undef note_handle_popover_keys
#include "app/note_help_float.h"

b32 note_handle_popover_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (note_kbd_assign_handle_key(app, inp, out_redraw)) return 1;
    if (app && app->popover == POP_SETTINGS && app->settings_sub_open == SETTINGS_SUB_LANG) {
        return note_i18n_handle_lang_input(app, inp, now_sec, out_redraw);
    }
    if (app && app->popover == POP_THEME_STUDIO) return note_theme_studio_handle_keys(app, inp, out_redraw);
    if (app && app->popover == POP_MODE) return note_mode_pop_handle_keys(app, inp, out_redraw);
    if (app && app->popover == POP_PLUGINS) return note_plugins_pop_handle_keys(app, inp, out_redraw);
    if (app && app->popover == POP_EXPORT) return note_export_pop_handle_keys(app, inp, now_sec, out_redraw);
    if (app && app->popover == POP_FIRST_RUN) return note_setup_handle_keys(app, inp, now_sec, out_redraw);
    if (app && app->popover == POP_SESSIONS) return note_sessions_handle_keys(app, inp, out_redraw);
    if (app && app->popover == POP_MARGIN) return note_margin_pop_handle_keys(app, inp, now_sec, out_redraw);
    if (app && app->popover == POP_NAV_HIST) return note_nav_hist_pop_handle_keys(app, inp, out_redraw);
    if (note_about_handle_keys(app, inp, out_redraw)) return 1;
    if (note_updater_handle_keys(app, inp, out_redraw)) return 1;
    return note_handle_popover_keys_inner(app, inp, now_sec, out_redraw);
}
/* ---- Top-Level Popover Rect Calculation & Dispatcher ---- */
static Rect note_calc_popover_rect(const NoteApp *app, const ChromeAnchors *ca,
                                   i32 win_w, i32 win_h, f32 z) {
    i32 nav_bot = ca->tabs_h + ca->tool_h;
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    i32 avail_w = win_w - POP_EDGE_PAD;

    switch (app->popover) {
        case POP_SETTINGS: {
            i32 pop_top = i32_max(0, nav_bot - 1);
            i32 avail_h = i32_max(1, win_h - pop_top);
            i32 max_h = i32_min(avail_h, i32_max(POP_MIN_CLAMP_H, avail_h - POP_SET_BOT_PAD));
            i32 pw = note_pop_fit_dim(z, POP_SET_W_DP, POP_SET_MIN_W, avail_w);
            i32 ph = i32_min(note_settings_popover_calc_h(z), max_h);
            return note_pop_anchor_below(ca->settings_btn, 1, pw, ph, nav_bot, win_w, win_h);
        }
        case POP_MENU_FILE:
        case POP_MENU_EDIT:
        case POP_MENU_VIEW:
        case POP_TOOLS:
        case POP_MENU_HELP:
            return note_menu_calc_rect(app, ca, win_w, win_h, z);
        case POP_RECENT:
            return note_recent_calc_rect(app, ca, win_w, win_h, z);
        case POP_LANG: {
            i32 want_h = (1 + SYN_LANG_COUNT) * row_h + pad * 2;
            i32 max_h = note_pop_fit_dim(z, POP_LANG_H_DP, POP_LANG_MIN_H,
                                         win_h - ca->status_h - POP_EDGE_PAD);
            i32 pw = note_pop_fit_dim(z, POP_LANG_W_DP, POP_LANG_MIN_W, avail_w);
            return note_pop_anchor_above(ca->lang_btn, pw, i32_min(want_h, max_h),
                                         win_w, win_h, ca->status_h);
        }
        case POP_EOL: {
            i32 eol_row_h = ui_sc(z, POP_EOL_ROW_DP, POP_EOL_ROW_MIN);
            i32 pw = note_pop_menu_width(kNoteEolMenuLabels, NOTE_EOL_COUNT, f12, pad, z,
                                         ui_sc(z, POP_EOL_W_DP, POP_EOL_MIN_W),
                                         avail_w, POP_EOL_MIN_W);
            return note_pop_anchor_above(ca->eol_btn, pw, NOTE_EOL_COUNT * eol_row_h + pad * 2,
                                         win_w, win_h, ca->status_h);
        }
        case POP_UPDATER:
            return note_updater_calc_rect(app, ca, win_w, win_h, z);
        case POP_CONFIRM_CLOSE: {
            i32 hdr_h = note_pop_hdr_height(z);
            i32 lh14 = os_font_metrics(OS_FONT_BOLD, f14).line_height;
            i32 lh12 = os_font_metrics(OS_FONT_REGULAR, f12).line_height;
            i32 cpad = ui_sc(z, POP_CONF_PAD_DP, POP_CONF_PAD_MIN);
            i32 btn_h = ui_sc(z, POP_CONF_BTN_H_DP, POP_CONF_BTN_MIN_H);
            i32 gap = ui_sc(z, POP_CONF_GAP_DP, POP_CONF_GAP_MIN);
            i32 msg_gap = ui_sc(z, POP_CONF_MSG_GAP_DP, POP_CONF_MSG_GAP_MIN);
            i32 pw = note_pop_fit_dim(z, POP_CONF_W_DP, POP_CONF_MIN_W, avail_w);
            i32 ph = i32_max(POP_CONF_MIN_H,
                             2 + hdr_h + 1 + cpad * 2 + lh14 + gap + lh12 + msg_gap + btn_h);
            ph = i32_min(ph, i32_max(POP_CONF_MIN_H, win_h - POP_EDGE_PAD));
            return rect_clamp_in(rect_make((win_w - pw) / 2, (win_h - ph) / 2, pw, ph),
                                 rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
        }
        case POP_CONTEXT:
            return note_ctx_calc_rect(app, win_w, win_h, z);
        case POP_INDENT:
            return note_indent_calc_rect(app, ca, win_w, win_h, z);
        case POP_HELP:
            return app->help_sheet_tab ? note_sheet_help_calc_rect(win_w, win_h, z)
                                       : note_help_calc_rect(win_w, win_h, z);
        case POP_CHANGELOG:
            return note_changelog_calc_rect(win_w, win_h, z);
        case POP_PALETTE:
            return note_palette_calc_rect(app, ca, win_w, win_h, z);
        case POP_KEYBINDS:
            return note_keybinds_calc_rect(win_w, win_h, z);
        case POP_COMPARE:
            return note_compare_calc_rect(app, win_w, win_h, z);
        case POP_THEME_STUDIO:
            return note_theme_studio_calc_rect(win_w, win_h, z);
        case POP_MODE:
            return note_mode_pop_calc_rect(app, ca, win_w, win_h, z);
        case POP_MARGIN:
            return note_margin_pop_calc_rect(app, ca, win_w, win_h, z);
        default:
            return rect_make(0, 0, 0, 0);
    }
}

static b32 note_draw_standalone_popover(NoteUi *ui) {
    NotePopoverKind p = ui->app->popover;
    if (p == POP_LINK) note_draw_link_popover(ui);
    else if (p == POP_COMMENT) note_draw_comment_popover(ui);
    else if (p == POP_HISTORY) note_draw_history_popover(ui);
    else if (p == POP_PLUGINS) note_draw_plugins_popover(ui);
    else if (p == POP_ABOUT) note_draw_about_popover(ui);
    else if (p == POP_EXPORT) note_draw_export_popover(ui);
    else if (p == POP_FIRST_RUN) note_draw_first_run_popover(ui);
    else if (p == POP_SESSIONS) note_draw_sessions_popover(ui);
    else if (p == POP_NAV_HIST) note_draw_nav_hist_popover(ui);
    else return 0;
    return 1;
}
static void note_dispatch_popover_content(NoteUi *ui, ChromeAnchors *ca, UiFrame *puf,
                                          Rect pop_rect, NotePopoverKind dp, b32 allow_click) {
    NoteApp *app = ui->app;
    if (dp == POP_SETTINGS) note_draw_settings_popover(ui, ca, pop_rect, puf, allow_click);
    else if (note_is_menu_popover(dp)) note_menu_draw(ui, puf, pop_rect, allow_click);
    else if (dp == POP_RECENT) note_draw_recent_popover(ui, puf, pop_rect, allow_click);
    else if (dp == POP_LANG) note_draw_lang_popover(ui, puf, pop_rect, allow_click);
    else if (dp == POP_EOL) note_draw_eol_popover(ui, puf, pop_rect, allow_click);
    else if (dp == POP_UPDATER) note_draw_updater_popover(ui, puf, ca, pop_rect);
    else if (dp == POP_CONFIRM_CLOSE) note_draw_confirm_close_popover(ui, puf, pop_rect);
    else if (dp == POP_CONTEXT) note_draw_context_popover(ui, puf, pop_rect, allow_click);
    else if (dp == POP_INDENT) {
        NoteTab *itab = note_app_active_tab(app);
        if (itab && !itab->indent_detected && !itab->indent_manual) {
            itab->tab_use_spaces = app->use_spaces;
            itab->tab_indent_width = i32_clamp(NOTE_TAB_MIN, app->tab_width, NOTE_TAB_MAX);
        }
        note_draw_indent_popover(ui, puf, pop_rect, allow_click);
        if (app->popover == POP_NONE && itab) {
            itab->indent_detected = itab->indent_manual = 1;
            itab->tab_indent_width = i32_clamp(NOTE_TAB_MIN, (itab->tab_indent_width > 0) ? itab->tab_indent_width : app->tab_width, NOTE_TAB_MAX);
            note_app_save_file_pref(app, itab, FPREF_INDENT);
        }
    } else if (dp == POP_CHANGELOG) note_draw_changelog_popover(ui, puf, pop_rect);
    else if (dp == POP_PALETTE) note_draw_palette_popover(ui, puf, pop_rect, allow_click);
    else if (dp == POP_KEYBINDS) note_draw_keybinds_popover(ui, puf, ca, pop_rect, allow_click);
    else if (dp == POP_COMPARE) note_draw_compare_popover(ui, puf, pop_rect, allow_click);
    else if (dp == POP_THEME_STUDIO) note_draw_theme_studio_popover(ui, puf, pop_rect, allow_click);
    else if (dp == POP_MODE) note_mode_pop_draw(ui, puf, pop_rect, allow_click);
    else if (dp == POP_MARGIN) note_draw_margin_popover(ui, puf, pop_rect, allow_click);
}
static void note_draw_popovers_body(NoteUi *ui, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    if (app->popover == POP_HELP) return;
    if (note_draw_standalone_popover(ui)) return;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    b32 use_pin = (app->pop_pinned && app->popover == POP_SETTINGS &&
                   app->settings_sub_open != SETTINGS_SUB_NONE &&
                   app->pop_pin_rect.w > 0 && app->pop_pin_rect.h > 0 &&
                   app->pop_pin_scale > 0.0f);
    f32 pop_z = use_pin ? app->pop_pin_scale : z;

    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect pop_rect = use_pin ? app->pop_pin_rect
                            : note_calc_popover_rect(app, ca, c->w, c->h, pop_z);
    if (pop_rect.w <= 0 || pop_rect.h <= 0) return;

    b32 click_in_popover = ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y);
    if (app->popover == POP_SETTINGS && app->settings_sub_open != SETTINGS_SUB_NONE) {
        Rect sub_rect = (use_pin && app->pop_sub_pin_rect.w > 0)
                            ? app->pop_sub_pin_rect
                            : note_settings_sub_rect(app, pop_rect, bounds, pop_z, c->w);
        if (sub_rect.w > 0 && ui_region_contains(sub_rect, inp->mouse_x, inp->mouse_y)) {
            click_in_popover = 1;
        }
    }

    b32 pop_allow_click = !ca->clicked_chrome_toggle;
    if (pop_allow_click && !click_in_popover &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_app_close_popover(app, 1);
        *ui->f.needs_redraw = 1;
        return;
    }

    UiFrame puf = ui->f;
    puf.scale = pop_z;
    puf.allow_input = pop_allow_click;

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    b32 is_modal = (app->popover == POP_CONFIRM_CLOSE ||
                    app->popover == POP_CHANGELOG || app->popover == POP_PALETTE ||
                    app->popover == POP_KEYBINDS || app->popover == POP_COMPARE ||
                    app->popover == POP_THEME_STUDIO);
    Rect surf_r = is_modal ? bounds : pop_rect;
    note_surface_begin(c, NOTE_WT_POPOVER, STR("popover"), surf_r, UI_WF_NONE);
    if (is_modal) {
        draw_rect_fill(c, bounds, rgba(0, 0, 0, POP_SCRIM_ALPHA));
    }
    draw_soft_shadow(c, pop_rect, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, pop_rect, th->bar_bg);
    draw_rect_outline(c, pop_rect, th->bar_border, 1);

    NotePopoverKind drawn_pop = app->popover;
    note_dispatch_popover_content(ui, ca, &puf, pop_rect, drawn_pop, pop_allow_click);
    note_surface_end(c);
    if (app->popover == drawn_pop) note_pop_fast_paint_capture(app, inp, c, pop_rect, ca->hit_tooltip);
    if (drawn_pop == POP_RECENT && app->popover == POP_RECENT) note_draw_recent_preview_card(ui);
}
void note_draw_popovers(NoteUi *ui, ChromeAnchors *ca) {
    if (!ui || !ui->app || !ca) return;
    if (note_kbd_assign_is_open(ui->app)) {
        note_kbd_assign_draw(ui);
        return;
    }
    if (ui->app->popover != POP_NONE) note_draw_popovers_body(ui, ca);
    if (note_kbd_assign_is_open(ui->app)) note_kbd_assign_draw(ui);
}
b32 note_try_popover_fast_paint(NoteUi *ui, ChromeAnchors *ca) {
    if (!ui || !ui->app || !ca) return 0;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    Rect pop_rect = note_calc_popover_rect(app, ca, c->w, c->h, ui->f.scale);
    if (!note_pop_fast_paint_eligible(app, inp, c, pop_rect)) return 0;
    UiFrame puf = ui->f;
    puf.allow_input = 1;
    draw_rect_fill(c, pop_rect, ui->th->bar_bg);
    draw_rect_outline(c, pop_rect, ui->th->bar_border, 1);
    NotePopoverKind dp = app->popover;
    u64 ts_h0 = (dp == POP_THEME_STUDIO && app->theme_studio)
                    ? hash64_bytes(&((const NoteThemeStudio *)app->theme_studio)->live, sizeof(ThemePalette)) : 0;
    note_dispatch_popover_content(ui, ca, &puf, pop_rect, dp, 1);
    u64 ts_h1 = (dp == POP_THEME_STUDIO && app->theme_studio)
                    ? hash64_bytes(&((const NoteThemeStudio *)app->theme_studio)->live, sizeof(ThemePalette)) : 0;
    if (ca->hit_tooltip || note_kbd_assign_is_open(app) || app->popover != app->pop_fast_paint.popover ||
        ts_h0 != ts_h1 || app->theme_id != app->pop_fast_paint.theme_id ||
        (app->popover == POP_SETTINGS && (app->settings_sub_open != SETTINGS_SUB_NONE || app->settings_show_diag))) {
        app->pop_fast_paint.valid = 0;
        app->present_rect_count = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    } else {
        app->hover_tooltip.hover_hash = 0;
        app->hover_tooltip.hover_since_sec = 0.0;
        app->hover_tooltip.visible_now = 0;
        app->present_rects[0] = (OS_Rect){ pop_rect.x, pop_rect.y, pop_rect.w, pop_rect.h };
        app->present_rect_count = 1;
    }
    return 1;
}
