/*
 * app/note_popovers.c — NoteDesk Popovers: Settings, Tools, Recent, Language, EOL,
 * Updater, and Confirm-Close Modal (Pure C11, zero libc, zero OS headers).
 */

#include "app/note_ui.h"
#include "app/note_jobs.h"
#include "app/note_preview.h"
#define NOTE_COMMANDS_IMPL
#include "app/note_commands.h"

enum {
    POP_PAD_MIN          = 3,
    POP_CLAMP_MARGIN     = 6,
    POP_EDGE_PAD         = 12,
    POP_MIN_CLAMP_H      = 100,
    POP_SHADOW_LAYERS    = 3,
    POP_SHADOW_ALPHA     = 52,
    POP_SCRIM_ALPHA      = 110,
    POP_BYTES_PER_KB     = 1024,

    POP_SET_PAD_X_MIN    = 6,
    POP_SET_PAD_Y_MIN    = 5,
    POP_SET_HDR_MIN      = 14,
    POP_SET_SPD_MIN      = 13,
    POP_SET_BTN_MIN_H    = 16,
    POP_SET_MIN_W        = 224,
    POP_SET_BOT_PAD      = 10,

    POP_SEARCH_MIN_H     = 16,
    POP_SEARCH_GAP_MIN   = 4,
    POP_SB_MIN_W         = 6,
    POP_ROW_MIN_SZ       = 16,
    POP_ROW_PAD_MIN      = 4,

    POP_RECENT_MIN_W     = 240,
    POP_RECENT_MIN_H     = 140,
    POP_RECENT_FTR_MIN   = 16,
    POP_RECENT_TAG_NUM   = 3,
    POP_RECENT_TAG_DEN   = 5,
    POP_RECENT_TITLE_MIN = 80,
    POP_LANG_MIN_W       = 150,
    POP_LANG_MIN_H       = 140,
    POP_EOL_MIN_W        = 150,
    POP_EOL_ROW_MIN      = 17,
    POP_EOL_EXTRA_PAD    = 16,

    POP_CONF_MIN_W       = 290,
    POP_CONF_MIN_H       = 100,
    POP_CONF_PAD_MIN     = 10,
    POP_CONF_BTN_MIN_H   = 22,
    POP_CONF_BTN_PAD     = 18,
    POP_CONF_GAP_MIN     = 6,
    POP_CONF_MSG_GAP_MIN = 8,
    POP_ROW_TEXT_GAP_MUL = 3,
};

static const f32 POP_PAD_DP          = 4.0f;
static const f32 POP_EPS_TINY        = 0.001f;
static const f32 POP_SPD_SNAP        = 20.0f;
static const f32 POP_WHEEL_STEP_DP   = 56.0f;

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

static const f32 POP_RECENT_W_DP     = 460.0f;
static const f32 POP_RECENT_H_DP     = 310.0f;
static const f32 POP_RECENT_FTR_DP   = 20.0f;
static const f32 POP_LANG_W_DP       = 190.0f;
static const f32 POP_LANG_H_DP       = 300.0f;
static const f32 POP_EOL_W_DP        = 176.0f;
static const f32 POP_EOL_ROW_DP      = 23.0f;

static const f32 POP_CONF_W_DP       = 380.0f;
static const f32 POP_CONF_PAD_DP     = 16.0f;
static const f32 POP_CONF_BTN_H_DP   = 26.0f;
static const f32 POP_CONF_GAP_DP     = 8.0f;
static const f32 POP_CONF_MSG_GAP_DP = 14.0f;

static const char *const kNoteEolMenuLabels[NOTE_EOL_COUNT] = {
    "LF (Unix \\n)",
    "CRLF (Windows \\r\\n)",
    "CR (Classic \\r)",
};

/* ---- Shared Popover Helpers ---- */

static Str note_pop_ellipsize(Arena *a, OS_FontStyle style, i32 px, Str s, i32 max_w) {
    if (s.len <= 0 || max_w <= 0) return STR_EMPTY;
    if (os_text_width(style, px, s) <= max_w) return s;
    Str ell = STR("…");
    i32 ell_w = os_text_width(style, px, ell);
    if (ell_w >= max_w) return STR_EMPTY;
    isize best = 0;
    isize pos = 0;
    while (pos < s.len) {
        isize next = pos + 1;
        while (next < s.len && (s.data[next] & UTF8_CONT_MASK) == UTF8_CONT_TAG) next++;
        if (os_text_width(style, px, str_slice(s, 0, next)) + ell_w > max_w) break;
        best = next;
        pos = next;
    }
    return str_fmt(a, "%.*s…", (i32)best, s.cdata);
}

static Str note_pop_path_basename(Str path) {
    isize sep = IDX_NONE;
    for (isize i = 0; i < path.len; ++i) {
        if (path.data[i] == '/' || path.data[i] == '\\') sep = i;
    }
    return (sep >= 0 && sep + 1 < path.len) ? str_slice(path, sep + 1, path.len) : path;
}

static Str note_pop_path_parent_hint(Str path) {
    isize last = IDX_NONE;
    isize prev = IDX_NONE;
    for (isize i = 0; i < path.len; ++i) {
        if (path.data[i] == '/' || path.data[i] == '\\') {
            prev = last;
            last = i;
        }
    }
    isize start = (prev >= 0) ? (prev + 1) : 0;
    return (last > start) ? str_slice(path, start, last) : STR_EMPTY;
}

static i32 note_pop_fit_dim(f32 z, f32 dp, i32 min_px, i32 avail_px) {
    return i32_min(ui_sc(z, dp, min_px), i32_max(min_px, avail_px));
}

static void note_pop_step_scroll(NoteUi *ui, Rect list_r, f32 tot_h, ScrollState *sc) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 max_s = f32_max(0.0f, tot_h - (f32)list_r.h);
    if (ui_region_contains(list_r, inp->mouse_x, inp->mouse_y) && f32_abs(inp->scroll_y) > POP_EPS_TINY) {
        f32 step = inp->scroll_y * POP_WHEEL_STEP_DP * ui->f.scale * note_effective_scroll_speed(app);
        sc->target_y = f32_clamp(0.0f, sc->target_y + step, max_s);
        *ui->f.needs_redraw = 1;
    }
    if (smooth_scroll_step(sc, max_s, ui->f.dt, app->scroll_smooth)) {
        app->animating = 1;
    }
}

static i32 note_pop_step_kbd_idx(i32 cur, i32 delta, i32 count) {
    if (count <= 0) return IDX_NONE;
    if (cur < 0 || cur >= count) return (delta > 0) ? 0 : (count - 1);
    return (cur + delta + count) % count;
}

static void note_pop_scroll_to_idx(ScrollState *sc, i32 idx, i32 total_rows,
                                   i32 row_h, i32 view_h, b32 smooth) {
    if (!sc || idx < 0 || total_rows <= 0 || row_h <= 0 || view_h <= 0) return;
    f32 tot_h = (f32)(total_rows * row_h);
    f32 max_s = f32_max(0.0f, tot_h - (f32)view_h);
    f32 row_top = (f32)(idx * row_h);
    f32 row_bot = row_top + (f32)row_h;
    f32 cur = sc->target_y;
    if (row_top < cur) {
        smooth_scroll_jump(sc, row_top, max_s, smooth);
    } else if (row_bot > cur + (f32)view_h) {
        smooth_scroll_jump(sc, row_bot - (f32)view_h, max_s, smooth);
    }
}

static b32 note_pop_split_sb(Rect *inner, f32 tot_h, i32 sb_w, Rect *out_sb) {
    mem_zero(out_sb, sizeof(*out_sb));
    if (tot_h <= (f32)inner->h + 1.0f) return 0;
    *out_sb = rect_cut_right(inner, sb_w);
    (void)rect_cut_right(inner, 2);
    return 1;
}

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
#include "app/note_settings_pop.h"
#include "app/note_updater_pop.h"
#include "app/note_palette.h"
#include "app/note_keybinds_pop.h"
#define NOTE_MENU_IMPL
#include "app/note_menu.h"

/* ---- Public Popover Lifecycle & Focused Text Input ---- */

void note_app_close_popover(NoteApp *app, b32 revert_preview) {
    if (!app) return;
    if (revert_preview) note_settings_revert_preview(app, 0);
    else {
        note_settings_clear_font_debounce(app);
        app->preview_kind = PREVIEW_NONE;
    }
    app->settings_sub_open = SETTINGS_SUB_NONE;
    app->pop_pinned = 0;
    app->pop_kbd_idx = IDX_NONE;
    app->menu_sel_idx = IDX_NONE;
    app->menu_kb_active = 0;
    app->menu_prev_valid = 0;
    app->ctx_kind = CTX_NONE;
    app->ctx_tab_idx = IDX_NONE;
    app->dragging_scroll_slider = 0;
    app->recent_hover_idx = IDX_NONE;
    app->recent_hover_since_sec = 0.0;
    app->keybind_rec_cmd = 0;
    if (app->focus == FOCUS_FONT_SEARCH || app->focus == FOCUS_UPDATER_URL ||
        app->focus == FOCUS_UPDATER_FALLBACK || app->focus == FOCUS_PALETTE ||
        app->focus == FOCUS_KEYBIND_SEARCH) {
        app->focus = FOCUS_EDITOR;
    }
    if (app->popover == POP_CONFIRM_CLOSE) {
        app->confirm_close_tab = IDX_NONE;
        app->confirm_quit_after = 0;
        app->confirm_replace_path[0] = 0;
        app->confirm_replace_scratch = 0;
    }
    app->popover = POP_NONE;
}

void note_app_toggle_popover(NoteApp *app, NotePopoverKind kind) {
    if (!app) return;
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
    if (kind == POP_SETTINGS) {
        app->settings_sub_open = SETTINGS_SUB_NONE;
    } else if (kind == POP_RECENT) {
        note_app_prune_missing_recent(app);
        mem_zero(&app->recent_pop_scroll, sizeof(app->recent_pop_scroll));
    } else if (kind == POP_LANG) {
        mem_zero(&app->lang_pop_scroll, sizeof(app->lang_pop_scroll));
    } else if (kind == POP_UPDATER) {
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
    } else if (kind == POP_CHANGELOG) {
        mem_zero(&app->changelog_scroll, sizeof(app->changelog_scroll));
    } else if (kind == POP_KEYBINDS) {
        app->keybind_rec_cmd = 0;
        textbox_clear(&app->keybind_search_box);
        mem_zero(&app->keybind_scroll, sizeof(app->keybind_scroll));
        app->focus = FOCUS_KEYBIND_SEARCH;
    }
}

void note_app_open_context_menu(NoteApp *app, NoteContextKind kind, i32 x, i32 y, i32 tab_idx) {
    if (!app || kind == CTX_NONE) return;
    note_app_close_popover(app, 1);
    app->popover = POP_CONTEXT;
    app->ctx_kind = kind;
    app->ctx_x = x;
    app->ctx_y = y;
    app->ctx_tab_idx = tab_idx;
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

void note_handle_popover_text_input(NoteApp *app, const OS_Input *inp, b32 *out_needs_redraw) {
    if (!app || !inp) return;
    if (app->focus == FOCUS_FONT_SEARCH &&
        (app->popover != POP_SETTINGS || !note_settings_is_font_sub(app->settings_sub_open))) {
        app->focus = FOCUS_EDITOR;
    }
    if ((app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK) &&
        app->popover != POP_UPDATER) {
        app->focus = FOCUS_EDITOR;
    }
    if (app->focus == FOCUS_PALETTE && app->popover != POP_PALETTE) {
        app->focus = FOCUS_EDITOR;
    }
    if (app->focus == FOCUS_KEYBIND_SEARCH && app->popover != POP_KEYBINDS) {
        app->focus = FOCUS_EDITOR;
    }

    if (app->focus == FOCUS_FONT_SEARCH) {
        note_settings_handle_font_search_input(app, inp, out_needs_redraw);
    } else if (app->focus == FOCUS_PALETTE) {
        note_palette_handle_text_input(app, inp, out_needs_redraw);
    } else if (app->focus == FOCUS_KEYBIND_SEARCH) {
        note_keybinds_handle_text_input(app, inp, out_needs_redraw);
    } else if (app->focus == FOCUS_UPDATER_URL) {
        b32 submit = 0;
        if (textbox_handle_input(&app->updater_url_box, inp, &app->frame, &submit)) {
            cstr_copy(app->update_url, (isize)sizeof(app->update_url),
                      textbox_str(&app->updater_url_box));
            note_app_mark_config_dirty(app, 1, app->last_time_sec);
            if (out_needs_redraw) *out_needs_redraw = 1;
        }
        if (submit) {
            app->updater.stage = UPD_STAGE_CHECKING;
            app->updater.error[0] = 0;
            note_jobs_start_update_check(app);
            if (out_needs_redraw) *out_needs_redraw = 1;
        }
    } else if (app->focus == FOCUS_UPDATER_FALLBACK) {
        b32 submit = 0;
        if (textbox_handle_input(&app->updater_fallback_box, inp, &app->frame, &submit)) {
            cstr_copy(app->update_fallback_url, (isize)sizeof(app->update_fallback_url),
                      textbox_str(&app->updater_fallback_box));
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
}

/* ---- Recent Files & Scratches Popover ---- */

static void note_exec_recent_action_ex(NoteApp *app, i32 idx, b32 replace_current) {
    if (!app || idx < 0 || idx >= app->recent_count) return;
    const NoteRecentItem *item = &app->recent[idx];
    const char *open_path = str_to_cstr(&app->frame, str_from_cstr(item->path));
    b32 is_scr = item->is_scratch;
    note_app_close_popover(app, 0);
    if (note_app_open_path_ex(app, open_path, is_scr, replace_current) < 0 &&
        os_fs_mtime_sec(open_path) <= 0) {
        note_app_prune_missing_recent(app);
        note_app_set_status(app, "Removed missing file from Recent");
    }
}

static void note_exec_recent_action(NoteApp *app, i32 idx) {
    note_exec_recent_action_ex(app, idx, 1);
}

static Str note_recent_row_tag(Arena *a, const NoteRecentItem *item, const NoteRecentMeta *meta,
                               i64 now_unix, i32 utc_off) {
    char ln_buf[NPREV_FMT_CAP];
    char dt_buf[NPREV_FMT_CAP];
    ln_buf[0] = 0;
    dt_buf[0] = 0;
    if (meta && meta->missing) {
        cstr_copy_cstr(ln_buf, (isize)sizeof(ln_buf), "Missing");
    } else if (meta && meta->is_binary) {
        cstr_copy_cstr(ln_buf, (isize)sizeof(ln_buf), "Binary");
    } else if (meta && meta->loaded) {
        note_format_lines_short(meta->line_count, meta->line_approx, ln_buf, (isize)sizeof(ln_buf));
    }
    i64 use_mt = (meta && meta->mtime_sec > 0) ? meta->mtime_sec : item->mtime_sec;
    note_format_date_short(use_mt, now_unix, utc_off, dt_buf, (isize)sizeof(dt_buf));

    const char *parts[POP_ROW_TEXT_GAP_MUL];
    i32 np = 0;
    if (item->is_scratch) parts[np++] = "Scratch";
    if (ln_buf[0]) parts[np++] = ln_buf;
    if (dt_buf[0]) parts[np++] = dt_buf;

    if (np == 0) return note_pop_path_parent_hint(str_from_cstr(item->path));
    if (np == 1) return str_clone(a, str_from_cstr(parts[0]));
    if (np == 2) return str_fmt(a, "%s · %s", parts[0], parts[1]);
    return str_fmt(a, "%s · %s · %s", parts[0], parts[1], parts[2]);
}

static void note_draw_recent_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    app->recent_pop_rect = pop_rect;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
    i32 ftr_h = ui_sc(z, POP_RECENT_FTR_DP, POP_RECENT_FTR_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (app->scratch_dir[0] &&
        note_pop_hdr_btn(puf, th, &hdr_r, STR("Open Scratches"), f11, 1, POP_RECENT_TITLE_MIN)) {
        note_app_open_scratch_folder(app);
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        return;
    }
    note_pop_hdr_title(app, c, th, hdr_r, z, f13, STR("Recent Files & Scratches"));
    Rect inner = rect_pad(client, pad);

    if (app->recent_count <= 0) {
        app->recent_hover_idx = IDX_NONE;
        app->recent_hover_since_sec = 0.0;
        draw_text(c, OS_FONT_REGULAR, f12, inner.x + text_pad,
                  inner.y + (row_h - fm12.line_height) / 2, STR("No recent files yet"), th->muted_text);
        return;
    }

    /* Footer hint bar */
    if (inner.h > row_h + ftr_h + 2) {
        Rect ftr_r = rect_cut_bottom(&inner, ftr_h);
        draw_rect_fill(c, rect_cut_bottom(&inner, 1), th->bar_border);
        Str hint_s = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11,
                                        STR("Left-click: replace tab · Middle-click: new tab"),
                                        i32_max(1, ftr_r.w - POP_ROW_PAD_MIN * 2));
        canvas_push_clip(c, ftr_r);
        draw_text(c, OS_FONT_REGULAR, f11, ftr_r.x + POP_ROW_PAD_MIN,
                  ftr_r.y + (ftr_r.h - fm11.line_height) / 2, hint_s, th->muted_text);
        canvas_pop_clip(c);
    }

    f32 tot_h = (f32)(app->recent_count * row_h);
    Rect list_sb = {0};
    b32 need_sb = note_pop_split_sb(&inner, tot_h, sb_w, &list_sb);
    Rect list_r = inner;
    if (list_r.w < 1 || list_r.h < 1) {
        app->recent_hover_idx = IDX_NONE;
        app->recent_hover_since_sec = 0.0;
        return;
    }

    note_pop_step_scroll(ui, list_r, tot_h, &app->recent_pop_scroll);
    UiFrame list_f = *puf;
    list_f.allow_input = pop_allow_click && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);
    if (list_f.allow_input && app->pop_kbd_idx >= 0) {
        i32 rel_y = inp->mouse_y - (list_r.y - (i32)app->recent_pop_scroll.cur_y);
        if (rel_y >= 0 && rel_y < app->recent_count * row_h) {
            app->pop_kbd_idx = IDX_NONE;
        }
    }
    i32 clicked_idx = IDX_NONE;
    b32 clicked_replace = 1;
    i32 hovered_idx = IDX_NONE;
    Rect hovered_rect = rect_make(0, 0, 0, 0);
    i64 now_unix = os_unix_time_sec();
    i32 utc_off = os_utc_offset_sec();
    i32 tag_max_w = i32_max(POP_ROW_MIN_SZ, (list_r.w * POP_RECENT_TAG_NUM) / POP_RECENT_TAG_DEN);

    canvas_push_clip(c, list_r);
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->recent_pop_scroll.cur_y, list_r.w, (i32)tot_h);
    for (i32 i = 0; i < app->recent_count; ++i) {
        Rect rr = rect_cut_top(&row_rem, row_h);
        if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
        const NoteRecentItem *item = &app->recent[i];
        const NoteRecentMeta *meta = note_recent_ensure_meta(app, i);
        Str path_s = str_from_cstr(item->path);
        Str raw_lbl = item->label[0] ? str_from_cstr(item->label) : note_pop_path_basename(path_s);
        Str raw_tag = note_recent_row_tag(&app->frame, item, meta, now_unix, utc_off);
        Str tag = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_tag, tag_max_w);
        i32 tag_w = (tag.len > 0) ? os_text_width(OS_FONT_REGULAR, f12, tag) : 0;
        i32 lbl_max_w = i32_max(POP_ROW_MIN_SZ, list_r.w - tag_w - text_pad * POP_ROW_TEXT_GAP_MUL);
        Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_lbl, lbl_max_w);
        b32 is_kbd = (i == app->pop_kbd_idx);
        UiBtnResult res = ui_list_row(&list_f, rr, fit_lbl, tag, f12, is_kbd, pop_allow_click);
        if (res.clicked) {
            clicked_idx = i;
            clicked_replace = 1;
        } else if (res.hovered && list_f.allow_input && inp->btn_pressed[OS_MBTN_MIDDLE]) {
            clicked_idx = i;
            clicked_replace = 0;
        }
        if (res.hovered) {
            hovered_idx = i;
            hovered_rect = rr;
        }
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->recent_pop_scroll);

    if (hovered_idx >= 0) {
        if (app->recent_hover_idx != hovered_idx) {
            app->recent_hover_idx = hovered_idx;
            app->recent_hover_since_sec = ui->now_sec;
        }
        app->recent_hover_rect = hovered_rect;
    } else {
        app->recent_hover_idx = IDX_NONE;
        app->recent_hover_since_sec = 0.0;
    }

    if (clicked_idx >= 0 && clicked_idx < app->recent_count) {
        note_exec_recent_action_ex(app, clicked_idx, clicked_replace);
        *ui->f.needs_redraw = 1;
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
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);

    Rect inner = rect_pad(pop_rect, pad);
    i32 total_rows = 1 + SYN_LANG_COUNT;
    f32 tot_h = (f32)(total_rows * row_h);
    Rect list_sb = {0};
    b32 need_sb = note_pop_split_sb(&inner, tot_h, sb_w, &list_sb);
    Rect list_r = inner;
    if (list_r.w < 1 || list_r.h < 1) return;

    note_pop_step_scroll(ui, list_r, tot_h, &app->lang_pop_scroll);
    NoteTab *tab = note_app_active_tab(app);
    UiFrame list_f = *puf;
    list_f.allow_input = pop_allow_click && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);
    i32 clicked_row = IDX_NONE;

    canvas_push_clip(c, list_r);
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->lang_pop_scroll.cur_y, list_r.w, (i32)tot_h);
    for (i32 i = 0; i < total_rows; ++i) {
        Rect rr = rect_cut_top(&row_rem, row_h);
        if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
        Str lbl = (i == 0) ? STR("Auto-detect") : syn_lang_label((SynLang)(i - 1));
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

/* ---- Unsaved Changes Confirm-Close Modal ---- */

static void note_exec_confirm_close(NoteApp *app, b32 do_save) {
    if (!app) return;
    i32 idx = app->confirm_close_tab;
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
        app->confirm_replace_path[0] = 0;
        app->confirm_replace_scratch = 0;
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        canvas_pop_clip(c);
        return;
    }
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, STR("Unsaved Changes"));
    Rect body = rect_pad(client, pad);

    const char *tab_title = "document";
    if (app->confirm_close_tab >= 0 && app->confirm_close_tab < app->tab_count) {
        const NoteTab *ct = &app->tabs[app->confirm_close_tab];
        if (ct->display_title[0]) tab_title = ct->display_title;
    }
    Str raw_title = str_fmt(&app->frame, "Unsaved changes in %s", tab_title);
    Str fit_title = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, f14, raw_title, body.w);
    Rect title_r = rect_cut_top(&body, fm14.line_height);
    draw_text(c, OS_FONT_BOLD, f14, title_r.x, title_r.y, fit_title, th->text);

    (void)rect_cut_top(&body, gap);
    Rect sub_r = rect_cut_top(&body, fm12.line_height);
    Str raw_sub = app->confirm_replace_path[0]
                      ? STR("Save changes before opening another file?")
                      : STR("Save changes before closing this tab?");
    Str sub_txt = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_sub, sub_r.w);
    draw_text(c, OS_FONT_REGULAR, f12, sub_r.x, sub_r.y, sub_txt, th->muted_text);

    (void)rect_cut_top(&body, msg_gap);
    Rect btn_row = rect_cut_bottom(&body, btn_h);

    Str lbl_save = STR("Save");
    Str lbl_dont = STR("Don't Save");
    Str lbl_cancel = STR("Cancel");
    i32 w_save = os_text_width(OS_FONT_BOLD, f12, lbl_save) + POP_CONF_BTN_PAD * 2;
    i32 w_dont = os_text_width(OS_FONT_REGULAR, f12, lbl_dont) + POP_CONF_BTN_PAD * 2;
    i32 w_cancel = os_text_width(OS_FONT_REGULAR, f12, lbl_cancel) + POP_CONF_BTN_PAD * 2;

    Rect r_cancel = rect_cut_right(&btn_row, w_cancel);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_dont = rect_cut_right(&btn_row, w_dont);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_save = rect_cut_right(&btn_row, w_save);

    b32 hit_save = ui_button(puf, r_save, lbl_save, f12, 1, 1, 1, 0).clicked;
    b32 hit_dont = ui_button(puf, r_dont, lbl_dont, f12, 1, 0, 0, 0).clicked;
    b32 hit_cancel = ui_button(puf, r_cancel, lbl_cancel, f12, 1, 0, 0, 0).clicked;
    if (hit_save || hit_dont) {
        note_exec_confirm_close(app, hit_save);
        *ui->f.needs_redraw = 1;
    } else if (hit_cancel) {
        app->confirm_replace_path[0] = 0;
        app->confirm_replace_scratch = 0;
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
    }
    canvas_pop_clip(c);
}

b32 note_handle_popover_keys_inner(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw);
#define note_handle_popover_keys note_handle_popover_keys_inner
#include "app/note_ctx_pop.h"
#undef note_handle_popover_keys

b32 note_handle_popover_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (app && app->popover == POP_KEYBINDS) {
        return note_keybinds_handle_keys(app, inp, now_sec, out_redraw);
    }
    if (app && note_is_menu_popover(app->popover)) {
        return note_menu_handle_inp(app, inp, now_sec, out_redraw);
    }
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
        case POP_RECENT: {
            i32 hdr_h = note_pop_hdr_height(z);
            i32 ftr_h = ui_sc(z, POP_RECENT_FTR_DP, POP_RECENT_FTR_MIN);
            i32 lpad = ui_sc(z, POP_LIST_PAD_DP, POP_SEARCH_GAP_MIN);
            i32 extra_ftr = (app->recent_count > 0) ? (1 + ftr_h) : 0;
            i32 want_h = 2 + hdr_h + 1 + lpad * 2 +
                         i32_max(1, app->recent_count) * row_h + extra_ftr;
            i32 pop_top = i32_max(0, nav_bot - 1);
            i32 avail_h = i32_max(1, win_h - pop_top);
            i32 max_h = i32_min(avail_h, note_pop_fit_dim(z, POP_RECENT_H_DP, POP_RECENT_MIN_H,
                                                          avail_h - POP_EDGE_PAD));
            i32 pw = note_pop_fit_dim(z, POP_RECENT_W_DP, POP_RECENT_MIN_W, avail_w);
            Rect recent_anc = (ca->recent_btn.w > 0) ? ca->recent_btn : ca->menu_file_btn;
            return note_pop_anchor_below(recent_anc, 0, pw, i32_min(want_h, max_h),
                                         nav_bot, win_w, win_h);
        }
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
            return note_help_calc_rect(win_w, win_h, z);
        case POP_CHANGELOG:
            return note_changelog_calc_rect(win_w, win_h, z);
        case POP_PALETTE:
            return note_palette_calc_rect(app, ca, win_w, win_h, z);
        case POP_KEYBINDS:
            return note_keybinds_calc_rect(win_w, win_h, z);
        default:
            return rect_make(0, 0, 0, 0);
    }
}

void note_draw_popovers(NoteUi *ui, ChromeAnchors *ca) {
    if (!ui || !ui->app || !ca || ui->app->popover == POP_NONE) return;
    NoteApp *app = ui->app;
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
    b32 is_modal = (app->popover == POP_CONFIRM_CLOSE || app->popover == POP_HELP ||
                    app->popover == POP_CHANGELOG || app->popover == POP_PALETTE ||
                    app->popover == POP_KEYBINDS);
    Rect surf_r = is_modal ? bounds : pop_rect;
    note_surface_begin(c, NOTE_WT_POPOVER, STR("popover"), surf_r, UI_WF_NONE);
    if (is_modal) {
        draw_rect_fill(c, bounds, rgba(0, 0, 0, POP_SCRIM_ALPHA));
    }
    draw_soft_shadow(c, pop_rect, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, pop_rect, th->bar_bg);
    draw_rect_outline(c, pop_rect, th->bar_border, 1);

    if (app->popover == POP_SETTINGS) note_draw_settings_popover(ui, ca, pop_rect, &puf, pop_allow_click);
    else if (note_is_menu_popover(app->popover)) note_menu_draw(ui, &puf, pop_rect, pop_allow_click);
    else if (app->popover == POP_RECENT) note_draw_recent_popover(ui, &puf, pop_rect, pop_allow_click);
    else if (app->popover == POP_LANG) note_draw_lang_popover(ui, &puf, pop_rect, pop_allow_click);
    else if (app->popover == POP_EOL) note_draw_eol_popover(ui, &puf, pop_rect, pop_allow_click);
    else if (app->popover == POP_UPDATER) note_draw_updater_popover(ui, &puf, ca, pop_rect);
    else if (app->popover == POP_CONFIRM_CLOSE) note_draw_confirm_close_popover(ui, &puf, pop_rect);
    else if (app->popover == POP_CONTEXT) note_draw_context_popover(ui, &puf, pop_rect, pop_allow_click);
    else if (app->popover == POP_INDENT) {
        NoteTab *itab = note_app_active_tab(app);
        if (itab && !itab->indent_detected && !itab->indent_manual) {
            itab->tab_use_spaces = app->use_spaces;
            itab->tab_indent_width = i32_clamp(NOTE_TAB_MIN, app->tab_width, NOTE_TAB_MAX);
        }
        note_draw_indent_popover(ui, &puf, pop_rect, pop_allow_click);
        if (app->popover == POP_NONE && itab) {
            itab->indent_detected = 1;
            itab->indent_manual = 1;
            i32 tw = (itab->tab_indent_width > 0) ? itab->tab_indent_width : app->tab_width;
            itab->tab_indent_width = i32_clamp(NOTE_TAB_MIN, tw, NOTE_TAB_MAX);
            note_app_save_file_pref(app, itab, FPREF_INDENT);
        }
    }
    else if (app->popover == POP_HELP) note_draw_help_popover(ui, &puf, pop_rect);
    else if (app->popover == POP_CHANGELOG) note_draw_changelog_popover(ui, &puf, pop_rect);
    else if (app->popover == POP_PALETTE) note_draw_palette_popover(ui, &puf, pop_rect, pop_allow_click);
    else if (app->popover == POP_KEYBINDS) note_draw_keybinds_popover(ui, &puf, ca, pop_rect, pop_allow_click);
    note_surface_end(c);

    if (app->popover == POP_RECENT) {
        note_draw_recent_preview_card(ui);
    }
}
