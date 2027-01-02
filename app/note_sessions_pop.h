#pragma once

/*
 * app/note_sessions_pop.h — Rich Master-Detail Named Sessions Manager (Pure C11).
 *
 * Included by app/note_popovers.c after app/note_export_pop.h.
 * Features save/update current workspace, live search filter, active & missing-file
 * health badges, 2-line session cards, and a live Session Details Inspector showing
 * all tabs, paths, modes, and settings. Zero libc/POSIX, Win64 <=4 KiB stack safe.
 */

enum {
    SESSPOP_MIN_W         = 340,
    SESSPOP_MIN_H         = 240,
    SESSPOP_PAD_MIN       = 10,
    SESSPOP_GAP_MIN       = 6,
    SESSPOP_INP_MIN_H     = 24,
    SESSPOP_COL_HDR_MIN   = 18,
    SESSPOP_ROW_MIN_H     = 38,
    SESSPOP_TAB_ROW_MIN_H = 32,
    SESSPOP_FTR_MIN_H     = 16,
    SESSPOP_DEL_MIN_W     = 22,
    SESSPOP_DEL_MIN_SZ    = 18,
    SESSPOP_BTN_PAD_MN    = 10,
    SESSPOP_SB_MIN_W      = 6,
    SESSPOP_ROW_GAP_MN    = 4,
    SESSPOP_PILL_PAD_MN   = 4,
    SESSPOP_PILL_GAP_MN   = 4,
    SESSPOP_PILL_PAD_Y    = 2,
    SESSPOP_ALT_ROW_A     = 10,
    SESSPOP_PILL_BG_A     = 36,
    SESSPOP_SEL_PILL_A    = 52,
    SESSPOP_DOT_MIN_D     = 6,
    SESSPOP_LEFT_PCT      = 52,
    SESSPOP_PCT_TOTAL     = 100,
    SESSPOP_WARN_DARK_HEX = 0xE89B2Du,
    SESSPOP_WARN_LT_HEX   = 0xC26A0Au,
    SESSPOP_VF_WRAP       = 1u << 0,
    SESSPOP_VF_LINES      = 1u << 1,
    SESSPOP_VF_SYN        = 1u << 3,
    SESSPOP_VF_MAP        = 1u << 4,
    SESSPOP_VF_DIR        = 1u << 5,
    SESSPOP_ZOOM_PCT_MUL  = 100,
};

static const f32 SESSPOP_W_DP         = 720.0f;
static const f32 SESSPOP_H_DP         = 470.0f;
static const f32 SESSPOP_SPLIT_MIN_DP = 520.0f;
static const f32 SESSPOP_PAD_DP       = 12.0f;
static const f32 SESSPOP_GAP_DP       = 8.0f;
static const f32 SESSPOP_INP_H_DP     = 26.0f;
static const f32 SESSPOP_COL_HDR_DP   = 22.0f;
static const f32 SESSPOP_ROW_H_DP     = 46.0f;
static const f32 SESSPOP_TAB_ROW_DP   = 36.0f;
static const f32 SESSPOP_FTR_H_DP     = 20.0f;
static const f32 SESSPOP_DEL_W_DP     = 26.0f;
static const f32 SESSPOP_DEL_SZ_DP    = 22.0f;
static const f32 SESSPOP_BTN_PAD_DP   = 12.0f;
static const f32 SESSPOP_SB_W_DP      = 8.0f;
static const f32 SESSPOP_ROW_GAP_DP   = 4.0f;
static const f32 SESSPOP_PILL_PAD_DP  = 5.0f;
static const f32 SESSPOP_PILL_GAP_DP  = 5.0f;
static const f32 SESSPOP_DOT_R_DP     = 3.2f;
static const f32 SESSPOP_DOT_R_MIN    = 2.5f;
static const f32 SESSPOP_HALF         = 0.5f;
static const f32 SESSPOP_ZOOM_MIN     = 0.1f;

typedef struct {
    TextBox             name_box;
    TextBox             filter_box;
    b32                 filter_focused;
    ScrollState         scroll;
    ScrollState         detail_scroll;
    NoteNamedSessInfo   items[NOTE_NAMED_SESS_MAX_LIST];
    i32                 count;
    i32                 filtered[NOTE_NAMED_SESS_MAX_LIST];
    i32                 filtered_count;
    i32                 inspect_idx;
    char                inspect_name[NOTE_NAMED_SESS_NAME_CAP];
    NoteNamedSessDetail detail;
    b32                 dirty;
    b32                 ctx_open;
    b32                 ctx_just_opened;
    i32                 ctx_x;
    i32                 ctx_y;
    Rect                ctx_rect;
    b32                 ctx_pinned;
    char                ctx_name[NOTE_NAMED_SESS_NAME_CAP];
} NoteSessionsUi;

static NoteSessionsUi *note_sessions_ui_ensure(NoteApp *app) {
    if (!app) return 0;
    if (!app->sessions_ui) {
        app->sessions_ui = os_mem_calloc(1u, sizeof(NoteSessionsUi));
        if (app->sessions_ui) {
            NoteSessionsUi *s = (NoteSessionsUi *)app->sessions_ui;
            s->dirty = 1;
            s->inspect_idx = IDX_NONE;
        }
    }
    return (NoteSessionsUi *)app->sessions_ui;
}

static Color note_sessions_warn_color(const ThemePalette *th) {
    return rgb_hex(note_recent_is_light_theme(th) ? (u32)SESSPOP_WARN_LT_HEX
                                                  : (u32)SESSPOP_WARN_DARK_HEX);
}

static void note_sessions_rebuild_filter(NoteApp *app, NoteSessionsUi *s) {
    Str q = str_trim(textbox_str(&s->filter_box));
    s->filtered_count = 0;
    for (i32 i = 0; i < s->count && i < NOTE_NAMED_SESS_MAX_LIST; ++i) {
        const NoteNamedSessInfo *it = &s->items[i];
        b32 match = (q.len <= 0 ||
                     str_contains_nocase(str_from_cstr(it->name), q) ||
                     str_contains_nocase(str_from_cstr(it->preview), q)) ? 1 : 0;
        if (match) s->filtered[s->filtered_count++] = i;
    }
    if (s->filtered_count <= 0) {
        app->pop_kbd_idx = IDX_NONE;
        s->inspect_idx = IDX_NONE;
    } else {
        if (app->pop_kbd_idx >= s->filtered_count) app->pop_kbd_idx = s->filtered_count - 1;
        b32 insp_visible = 0;
        for (i32 i = 0; i < s->filtered_count; ++i) {
            if (s->filtered[i] == s->inspect_idx) {
                insp_visible = 1;
                break;
            }
        }
        if (!insp_visible) s->inspect_idx = s->filtered[0];
    }
}

static void note_sessions_ensure_detail(const NoteApp *app, NoteSessionsUi *s) {
    if (!app || !s) return;
    if (s->inspect_idx < 0 || s->inspect_idx >= s->count) {
        s->inspect_name[0] = 0;
        s->detail.valid = 0;
        return;
    }
    const char *want = s->items[s->inspect_idx].name;
    if (!want[0]) {
        s->inspect_name[0] = 0;
        s->detail.valid = 0;
        return;
    }
    if (s->detail.valid && cstr_eq(s->inspect_name, want)) return;
    cstr_copy_cstr(s->inspect_name, (isize)sizeof(s->inspect_name), want);
    mem_zero(&s->detail_scroll, sizeof(s->detail_scroll));
    (void)note_named_sess_inspect(app, str_from_cstr(want), &s->detail);
}

static void note_sessions_refresh(NoteApp *app, NoteSessionsUi *s) {
    if (!app || !s) return;
    s->count = note_named_sess_list(app, s->items, NOTE_NAMED_SESS_MAX_LIST);
    s->dirty = 0;
    s->detail.valid = 0;
    s->inspect_name[0] = 0;
    i32 act_match = IDX_NONE;
    if (app->active_session_name[0]) {
        for (i32 i = 0; i < s->count; ++i) {
            if (cstr_eq(s->items[i].name, app->active_session_name)) {
                act_match = i;
                break;
            }
        }
    }
    s->inspect_idx = (act_match >= 0) ? act_match : ((s->count > 0) ? 0 : IDX_NONE);
    note_sessions_rebuild_filter(app, s);
    note_sessions_ensure_detail(app, s);
}

static i32 note_sessions_open_tab_count(const NoteApp *app) {
    if (!app || !app->tabs) return 0;
    i32 n = 0;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        if (!app->tabs[i].is_diff) n++;
    }
    return n;
}

static b32 note_sessions_name_exists(const NoteSessionsUi *s, Str nm) {
    if (!s || nm.len <= 0) return 0;
    for (i32 i = 0; i < s->count; ++i) {
        if (str_eq_nocase(str_from_cstr(s->items[i].name), nm)) return 1;
    }
    return 0;
}

static void note_sessions_pop_on_open(NoteApp *app) {
    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s) return;
    s->dirty = 1;
    s->filter_focused = 0;
    s->ctx_open = 0;
    s->ctx_just_opened = 0;
    s->ctx_name[0] = 0;
    mem_zero(&s->scroll, sizeof(s->scroll));
    mem_zero(&s->detail_scroll, sizeof(s->detail_scroll));
    textbox_clear(&s->name_box);
    textbox_clear(&s->filter_box);
    app->focus = FOCUS_SESSION_NAME;
    app->pop_kbd_idx = IDX_NONE;
}

static void note_sessions_do_save_str(NoteApp *app, NoteSessionsUi *s, Str nm, b32 clear_box) {
    if (!app || !s) return;
    Str clean = str_trim(nm);
    if (clean.len <= 0) return;
    if (note_named_sess_save(app, clean)) {
        if (clear_box) textbox_clear(&s->name_box);
        s->dirty = 1;
        note_sessions_refresh(app, s);
        app->pop_kbd_idx = (s->filtered_count > 0) ? 0 : IDX_NONE;
    }
}

static void note_sessions_do_load(NoteApp *app, const NoteNamedSessInfo *it) {
    if (!app || !it || !it->name[0]) return;
    char nm[NOTE_NAMED_SESS_NAME_CAP] = {0};
    cstr_copy_cstr(nm, (isize)sizeof(nm), it->name);
    note_app_close_popover(app, 0);
    app->focus = FOCUS_EDITOR;
    (void)note_named_sess_load(app, str_from_cstr(nm));
}

static void note_sessions_do_delete(NoteApp *app, NoteSessionsUi *s, const char *name) {
    if (!app || !s || !name || !name[0]) return;
    char dname[NOTE_NAMED_SESS_NAME_CAP];
    cstr_copy_cstr(dname, (isize)sizeof(dname), name);
    if (note_named_sess_delete(app, str_from_cstr(dname))) {
        if (cstr_eq(app->active_session_name, dname)) app->active_session_name[0] = 0;
        note_app_set_status_fmt(app, "Deleted session '%s' \xE2\x80\x94 Ctrl+Z or Undo to restore", dname);
        s->dirty = 1;
        note_sessions_refresh(app, s);
    }
}

static b32 note_sessions_draw_pin_star(NoteUi *ui, Rect star_r, b32 pinned,
                                       b32 allow_input, b32 row_hovered, b32 sel_only) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    Color star_gold = rgb_hex(note_recent_is_light_theme(th) ? (u32)REC_STAR_LIGHT_HEX
                                                             : (u32)REC_STAR_DARK_HEX);
    b32 star_hov = note_recent_pin_begin(c, inp, allow_input, star_r);
    b32 row_pressed = (row_hovered && allow_input && inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    b32 star_pressed = (star_hov && inp->btn_down[OS_MBTN_LEFT]) ? 1 : 0;
    if (row_pressed || star_pressed) draw_rect_fill(c, star_r, th->active_bg);
    else if (row_hovered || star_hov) draw_rect_fill(c, star_r, th->hover_bg);
    else if (sel_only) draw_rect_fill(c, star_r, th->accent_bg);

    Color scol = rgba(th->muted_text.r, th->muted_text.g, th->muted_text.b, REC_STAR_IDLE_ALPHA);
    if (pinned) scol = sel_only ? th->accent_fg : star_gold;
    else if (star_hov) scol = star_gold;
    else if (sel_only) scol = rgba(th->accent_fg.r, th->accent_fg.g, th->accent_fg.b, REC_STAR_HOV_ALPHA);
    else if (row_hovered) scol = rgba(th->muted_text.r, th->muted_text.g, th->muted_text.b, REC_STAR_HOV_ALPHA);
    note_recent_draw_star(c, star_r, z, pinned, scol);
    b32 clicked = 0;
    if (star_hov) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        Str tip = note_tr(app, pinned ? STR("Unpin session (remove from taskbar)")
                                      : STR("Pin session to top & taskbar"));
        note_chrome_set_tooltip(ui, &app->anchors, star_r, tip, 1);
        if (inp->btn_pressed[OS_MBTN_LEFT]) clicked = 1;
    }
    note_recent_pin_end(c);
    return clicked;
}

static void note_sessions_do_toggle_pin(NoteApp *app, NoteSessionsUi *s, const char *name) {
    if (!app || !s || !name || !name[0]) return;
    char pname[NOTE_NAMED_SESS_NAME_CAP];
    cstr_copy_cstr(pname, (isize)sizeof(pname), name);
    if (note_named_sess_toggle_pin(app, str_from_cstr(pname))) {
        s->dirty = 1;
        note_sessions_refresh(app, s);
    }
}

#include "app/note_sess_ctx.h"

static void note_sessions_handle_text_input(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s || !inp || s->ctx_open) return;
    TextBox *tb = s->filter_focused ? &s->filter_box : &s->name_box;
    b32 changed = textbox_handle_input(tb, inp, &app->frame, 0);
    if (changed && s->filter_focused) {
        note_sessions_rebuild_filter(app, s);
        note_sessions_ensure_detail(app, s);
        mem_zero(&s->scroll, sizeof(s->scroll));
    }
    if ((changed || inp->key_count > 0 || inp->text_len > 0) && out_redraw) {
        *out_redraw = 1;
    }
}

static b32 note_sessions_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_SESSIONS || inp->key_count <= 0) return 0;
    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s) return 0;
    note_sessions_sync_dirty(app, s);
    if (note_sess_ctx_handle_keys(s, inp, out_redraw)) return 1;

    f32 z = note_app_effective_scale(app);
    i32 row_h = ui_sc(z, SESSPOP_ROW_H_DP, SESSPOP_ROW_MIN_H);
    i32 view_h = ui_sc(z, SESSPOP_H_DP, SESSPOP_MIN_H) / 2;
    b32 consumed = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 mods = inp->keys[i].mods;
        if (k == OS_KEY_Z && (mods & OS_MOD_CTRL) != 0u) {
            TextBox *atb = s->filter_focused ? &s->filter_box : &s->name_box;
            if (textbox_str(atb).len == 0 && note_sess_do_undo_delete(app, s)) {
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
        }
        if (k == OS_KEY_TAB) {
            s->filter_focused = !s->filter_focused;
            app->focus = FOCUS_SESSION_NAME;
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        i32 nav = note_pop_list_nav_key(app, k, s->filtered_count, &s->scroll,
                                        row_h, view_h, 1, out_redraw);
        if (nav == POP_NAV_ESCAPE) {
            note_app_close_popover(app, 0);
            app->focus = FOCUS_EDITOR;
            return 1;
        }
        if (nav == POP_NAV_MOVED) {
            if (s->filtered_count > 0 && app->pop_kbd_idx >= 0 && app->pop_kbd_idx < s->filtered_count) {
                s->inspect_idx = s->filtered[app->pop_kbd_idx];
                note_sessions_ensure_detail(app, s);
            }
            consumed = 1;
        } else if (nav == POP_NAV_COMMIT) {
            Str nm = str_trim(textbox_str(&s->name_box));
            if (!s->filter_focused && app->focus == FOCUS_SESSION_NAME && nm.len > 0) {
                note_sessions_do_save_str(app, s, nm, 1);
                if (out_redraw) *out_redraw = 1;
            } else if (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < s->filtered_count) {
                note_sessions_do_load(app, &s->items[s->filtered[app->pop_kbd_idx]]);
                if (out_redraw) *out_redraw = 1;
            } else if (s->inspect_idx >= 0 && s->inspect_idx < s->count) {
                note_sessions_do_load(app, &s->items[s->inspect_idx]);
                if (out_redraw) *out_redraw = 1;
            }
            return 1;
        }
    }
    return consumed;
}

static i32 note_sessions_draw_pill(SwCanvas *c, i32 x, i32 row_y, i32 row_h, i32 f11,
                                   OS_FontMetrics fm11, i32 pad_x, Str lbl,
                                   Color bg, Color bdr, Color fg) {
    i32 pw = os_text_width(OS_FONT_BOLD, f11, lbl) + pad_x * 2;
    i32 ph = i32_min(i32_max(1, row_h - SESSPOP_PILL_PAD_Y * 2),
                     fm11.line_height + SESSPOP_PILL_PAD_Y);
    Rect pb = rect_make(x, row_y + (row_h - ph) / 2, pw, ph);
    draw_rect_fill(c, pb, bg);
    draw_rect_outline(c, pb, bdr, 1);
    draw_text(c, OS_FONT_BOLD, f11, pb.x + pad_x, pb.y + (pb.h - fm11.line_height) / 2, lbl, fg);
    return pw;
}

static Str note_sessions_view_badge(u32 view_id) {
    switch (view_id) {
        case VIEW_MD_HYBRID:      return STR("WYSIWYG");
        case VIEW_HTML_WYSIWYG:   return STR("HTML");
        case VIEW_WORD:           return STR("Word");
        case VIEW_TABLE:          return STR("Table");
        case VIEW_HEX:            return STR("Hex");
        case VIEW_JSON_TREE:      return STR("JSON");
        case VIEW_VISUAL_PREVIEW: return STR("Preview");
        case VIEW_SQLITE:         return STR("SQLite");
        case VIEW_BIN_INFO:       return STR("Binary");
        default:                  return STR_EMPTY;
    }
}

static Str note_sessions_theme_label(u32 theme_id) {
    switch (theme_id) {
        case THEME_LIGHT:         return STR("Light");
        case THEME_MIDNIGHT:      return STR("Midnight");
        case THEME_HIGH_CONTRAST: return STR("High Contrast");
        default:                  return STR("Dark");
    }
}

static void note_sessions_draw_detail_pane(NoteUi *ui, UiFrame *puf, NoteSessionsUi *s,
                                           Rect pane, const NotePopFonts *pf,
                                           Str home_s, Color warn_col, b32 allow_click,
                                           i32 *io_load_idx, i32 *io_upd_idx, i32 *io_del_idx) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 gap = ui_sc(z, SESSPOP_GAP_DP, SESSPOP_GAP_MIN);
    i32 bpad = ui_sc(z, SESSPOP_BTN_PAD_DP, SESSPOP_BTN_PAD_MN);
    i32 inp_h = ui_sc(z, SESSPOP_INP_H_DP, SESSPOP_INP_MIN_H);
    i32 tab_rh = ui_sc(z, SESSPOP_TAB_ROW_DP, SESSPOP_TAB_ROW_MIN_H);
    i32 sb_w = ui_sc(z, SESSPOP_SB_W_DP, SESSPOP_SB_MIN_W);
    i32 pill_px = ui_sc(z, SESSPOP_PILL_PAD_DP, SESSPOP_PILL_PAD_MN);
    i32 pill_gap = ui_sc(z, SESSPOP_PILL_GAP_DP, SESSPOP_PILL_GAP_MN);
    f32 dot_r = f32_max(SESSPOP_DOT_R_MIN, SESSPOP_DOT_R_DP * z);
    i32 dot_d = i32_max(SESSPOP_DOT_MIN_D, (i32)(dot_r + dot_r + SESSPOP_HALF));

    draw_rect_fill(c, pane, th->tab_bg);
    Rect inner = rect_pad(pane, gap);
    if (inner.w <= 0 || inner.h <= 0) return;

    if (s->inspect_idx < 0 || s->inspect_idx >= s->count || !s->detail.valid) {
        Str msg = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf->f12,
                                     note_tr(app, STR("Select or hover a session to inspect its tabs.")),
                                     inner.w);
        canvas_push_clip(c, inner);
        draw_text(c, OS_FONT_REGULAR, pf->f12, inner.x, inner.y + gap, msg, th->muted_text);
        canvas_pop_clip(c);
        return;
    }

    const NoteNamedSessDetail *det = &s->detail;
    const NoteNamedSessInfo *info = &det->info;
    b32 is_active_sess = (app->active_session_name[0] &&
                          cstr_eq(app->active_session_name, info->name)) ? 1 : 0;

    /* Bottom action bar: Open Session (accent) | Update | Delete */
    Rect act_row = rect_cut_bottom(&inner, inp_h);
    (void)rect_cut_bottom(&inner, gap);
    draw_rect_fill(c, rect_cut_bottom(&inner, 1), th->bar_border);
    (void)rect_cut_bottom(&inner, gap);

    Str del_lbl = note_tr(app, STR("Delete"));
    Str upd_lbl = note_tr(app, STR("Update"));
    Str open_lbl = note_tr(app, STR("Open Session"));
    i32 del_bw = os_text_width(OS_FONT_BOLD, pf->f12, del_lbl) + bpad * 2;
    i32 upd_bw = os_text_width(OS_FONT_BOLD, pf->f12, upd_lbl) + bpad * 2;
    i32 open_bw = os_text_width(OS_FONT_BOLD, pf->f12, open_lbl) + bpad * 2;

    if (act_row.w >= open_bw) {
        Rect open_r = rect_cut_left(&act_row, open_bw);
        if (ui_button(puf, open_r, open_lbl, pf->f12, 1, 1, 1, 0).clicked && allow_click) {
            *io_load_idx = s->inspect_idx;
        }
        (void)rect_cut_left(&act_row, gap);
    }
    if (act_row.w >= upd_bw && note_sessions_open_tab_count(app) > 0) {
        Rect upd_r = rect_cut_left(&act_row, upd_bw);
        UiBtnResult ures = ui_button(puf, upd_r, upd_lbl, pf->f12, 1, 0, 0, 0);
        if (ures.hovered) {
            note_chrome_set_tooltip(ui, &app->anchors, upd_r,
                                    note_tr(app, STR("Overwrite this session with currently open tabs")), 0);
        }
        if (ures.clicked && allow_click) *io_upd_idx = s->inspect_idx;
        (void)rect_cut_left(&act_row, gap);
    }
    if (act_row.w >= del_bw) {
        Rect del_r = rect_cut_right(&act_row, del_bw);
        if (ui_button(puf, del_r, del_lbl, pf->f12, 1, 0, 0, 0).clicked && allow_click) {
            *io_del_idx = s->inspect_idx;
        }
    }

    /* Top summary block: Title + Active pill + Health + Settings */
    OS_FontMetrics fm13 = os_font_metrics(OS_FONT_BOLD, pf->f13);
    Rect title_r = rect_cut_top(&inner, fm13.line_height + 2);
    canvas_push_clip(c, title_r);
    i32 tx = title_r.x;
    Str act_lbl = note_tr(app, STR("Active"));
    i32 act_pw = is_active_sess ? (os_text_width(OS_FONT_BOLD, pf->f11, act_lbl) + pill_px * 2 + pill_gap) : 0;
    Str fit_title = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, pf->f13,
                                       str_from_cstr(info->name), i32_max(1, title_r.w - act_pw));
    draw_text(c, OS_FONT_BOLD, pf->f13, tx, title_r.y, fit_title, th->text);
    if (is_active_sess) {
        i32 tw = os_text_width(OS_FONT_BOLD, pf->f13, fit_title);
        (void)note_sessions_draw_pill(c, tx + tw + pill_gap, title_r.y, title_r.h, pf->f11, pf->fm11,
                                      pill_px, act_lbl,
                                      rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, SESSPOP_PILL_BG_A),
                                      th->accent_bg, th->accent_bg);
    }
    canvas_pop_clip(c);

    Rect health_r = rect_cut_top(&inner, pf->fm11.line_height + 2);
    char dt_buf[NPREV_FMT_CAP];
    note_format_date_short(info->saved_unix, os_unix_time_sec(), os_utc_offset_sec(),
                           dt_buf, (isize)sizeof(dt_buf));
    Str health_s = (info->missing_count > 0)
                       ? str_fmt(&app->frame, "%d of %d files missing (self-healing) \xC2\xB7 %s",
                                 info->missing_count, info->tab_count, dt_buf)
                       : str_fmt(&app->frame, "%d %s ready \xC2\xB7 Saved %s",
                                 info->tab_count, (info->tab_count == 1) ? "tab" : "tabs", dt_buf);
    Color health_col = (info->missing_count > 0) ? warn_col : th->success_fg;
    canvas_push_clip(c, health_r);
    draw_text(c, OS_FONT_BOLD, pf->f11, health_r.x, health_r.y,
              note_pop_ellipsize(&app->frame, OS_FONT_BOLD, pf->f11, health_s, health_r.w),
              health_col);
    canvas_pop_clip(c);

    Rect meta_r = rect_cut_top(&inner, pf->fm11.line_height + 2);
    Str th_lbl = note_sessions_theme_label(info->theme_id);
    const char *wrap_s = ((info->view_flags & (u32)SESSPOP_VF_WRAP) != 0u) ? "Wrap" : "No Wrap";
    i32 zpct = (info->zoom > SESSPOP_ZOOM_MIN) ? (i32)(info->zoom * (f32)SESSPOP_ZOOM_PCT_MUL + SESSPOP_HALF) : SESSPOP_ZOOM_PCT_MUL;
    i32 fpt = (info->editor_font_size > 0) ? info->editor_font_size : NOTE_FONT_SIZE_DEF;
    Str cfg_s = str_fmt(&app->frame, "%.*s \xC2\xB7 %s \xC2\xB7 %d%% \xC2\xB7 %dpt",
                        (i32)th_lbl.len, th_lbl.cdata, wrap_s, zpct, fpt);
    canvas_push_clip(c, meta_r);
    draw_text(c, OS_FONT_REGULAR, pf->f11, meta_r.x, meta_r.y,
              note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf->f11, cfg_s, meta_r.w),
              th->muted_text);
    canvas_pop_clip(c);

    (void)rect_cut_top(&inner, gap / 2);
    draw_rect_fill(c, rect_cut_top(&inner, 1), th->bar_border);
    (void)rect_cut_top(&inner, gap / 2);

    Rect lbl_r = rect_cut_top(&inner, pf->fm11.line_height + 2);
    canvas_push_clip(c, lbl_r);
    draw_text(c, OS_FONT_BOLD, pf->f11, lbl_r.x, lbl_r.y,
              note_tr(app, STR("Tabs in session")), th->muted_text);
    canvas_pop_clip(c);
    (void)rect_cut_top(&inner, SESSPOP_ROW_GAP_MN);

    f32 tot_h = (f32)(det->count * tab_rh);
    Rect det_sb = {0};
    b32 need_sb = 0;
    UiFrame det_f = {0};
    if (!note_pop_begin_scroll_list(ui, puf, &inner, tot_h, sb_w, puf->allow_input,
                                    &s->detail_scroll, &det_sb, &need_sb, &det_f)) {
        return;
    }
    Rect list_r = inner;
    Color alt_bg = rgba(th->text.r, th->text.g, th->text.b, SESSPOP_ALT_ROW_A);
    canvas_push_clip(c, list_r);
    Rect rem = rect_make(list_r.x, list_r.y - (i32)s->detail_scroll.cur_y, list_r.w, (i32)tot_h);
    for (i32 i = 0; i < det->count; ++i) {
        Rect tr = rect_cut_top(&rem, tab_rh);
        if (tr.y + tr.h < list_r.y || tr.y > list_r.y + list_r.h) continue;
        const NoteNamedSessTabSummary *ts = &det->tabs[i];
        if ((i & 1) != 0) draw_rect_fill(c, tr, alt_bg);
        if (ts->is_missing) {
            draw_rect_fill(c, tr, rgba(warn_col.r, warn_col.g, warn_col.b, SESSPOP_PILL_BG_A / 2));
        }

        i32 lx = tr.x + SESSPOP_ROW_GAP_MN;
        Color dcol = ts->is_missing ? warn_col : (ts->is_active ? th->accent_bg : th->muted_text);
        draw_circle_aa(c, (f32)lx + dot_r, (f32)tr.y + (f32)tr.h * SESSPOP_HALF,
                       dot_r, dcol, rgba(0, 0, 0, 0), 0.0f);
        lx += dot_d + gap;

        i32 line1_h = pf->fm12.line_height;
        i32 line2_h = pf->fm11.line_height;
        i32 blk_y = tr.y + i32_max(0, (tr.h - (line1_h + line2_h + 1)) / 2);
        i32 rx = tr.x + tr.w - SESSPOP_ROW_GAP_MN;

        /* Right-aligned badges on line 1 */
        if (ts->is_missing) {
            Str ml = note_tr(app, STR("Missing"));
            i32 pw = os_text_width(OS_FONT_BOLD, pf->f11, ml) + pill_px * 2;
            if (rx - pw > lx + POP_ROW_MIN_SZ) {
                rx -= pw;
                (void)note_sessions_draw_pill(c, rx, blk_y, line1_h, pf->f11, pf->fm11, pill_px, ml,
                                              rgba(warn_col.r, warn_col.g, warn_col.b, SESSPOP_PILL_BG_A),
                                              warn_col, warn_col);
                rx -= pill_gap;
            }
        } else if (ts->is_scratch) {
            Str sl = note_tr(app, STR("Scratch"));
            i32 pw = os_text_width(OS_FONT_BOLD, pf->f11, sl) + pill_px * 2;
            if (rx - pw > lx + POP_ROW_MIN_SZ) {
                rx -= pw;
                (void)note_sessions_draw_pill(c, rx, blk_y, line1_h, pf->f11, pf->fm11, pill_px, sl,
                                              th->active_bg, th->bar_border, th->muted_text);
                rx -= pill_gap;
            }
        } else if (ts->is_dirty) {
            Str dl = note_tr(app, STR("Unsaved"));
            i32 pw = os_text_width(OS_FONT_BOLD, pf->f11, dl) + pill_px * 2;
            if (rx - pw > lx + POP_ROW_MIN_SZ) {
                rx -= pw;
                (void)note_sessions_draw_pill(c, rx, blk_y, line1_h, pf->f11, pf->fm11, pill_px, dl,
                                              th->active_bg, th->bar_border, th->muted_text);
                rx -= pill_gap;
            }
        }
        Str vlbl = note_sessions_view_badge(ts->view_id);
        if (vlbl.len > 0) {
            i32 pw = os_text_width(OS_FONT_BOLD, pf->f11, vlbl) + pill_px * 2;
            if (rx - pw > lx + POP_ROW_MIN_SZ) {
                rx -= pw;
                (void)note_sessions_draw_pill(c, rx, blk_y, line1_h, pf->f11, pf->fm11, pill_px, vlbl,
                                              th->active_bg, th->bar_border, th->muted_text);
                rx -= pill_gap;
            }
        }

        OS_FontStyle tst = ts->is_active ? OS_FONT_BOLD : OS_FONT_REGULAR;
        Color tcol = ts->is_missing ? warn_col : th->text;
        Str fit_t = note_pop_ellipsize(&app->frame, tst, pf->f12,
                                       str_from_cstr(ts->title), i32_max(1, rx - lx));
        draw_text(c, tst, pf->f12, lx, blk_y, fit_t, tcol);

        Str raw_loc = ts->is_scratch
                          ? note_tr(app, STR("Auto-saved scratch"))
                          : note_recent_shorten_parent(&app->frame, str_from_cstr(ts->path), home_s);
        Str fit_loc = note_recent_ellipsize_loc(&app->frame, OS_FONT_REGULAR, pf->f11,
                                                raw_loc, i32_max(1, tr.x + tr.w - SESSPOP_ROW_GAP_MN - lx));
        if (fit_loc.len > 0) {
            draw_text(c, OS_FONT_REGULAR, pf->f11, lx, blk_y + line1_h + 1, fit_loc, th->muted_text);
        }
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, det_sb, tot_h, (f32)list_r.h, &s->detail_scroll);
}

static void note_draw_sessions_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NoteSessionsUi *s = note_sessions_ui_ensure(app);
    if (!s) return;
    note_sessions_sync_dirty(app, s);
    note_sessions_ensure_detail(app, s);

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    i32 pad = ui_sc(z, SESSPOP_PAD_DP, SESSPOP_PAD_MIN);
    i32 gap = ui_sc(z, SESSPOP_GAP_DP, SESSPOP_GAP_MIN);
    i32 inp_h = ui_sc(z, SESSPOP_INP_H_DP, SESSPOP_INP_MIN_H);
    i32 col_hdr_h = ui_sc(z, SESSPOP_COL_HDR_DP, SESSPOP_COL_HDR_MIN);
    i32 row_h = ui_sc(z, SESSPOP_ROW_H_DP, SESSPOP_ROW_MIN_H);
    i32 ftr_h = ui_sc(z, SESSPOP_FTR_H_DP, SESSPOP_FTR_MIN_H);
    i32 del_w = ui_sc(z, SESSPOP_DEL_W_DP, SESSPOP_DEL_MIN_W);
    i32 del_sz = i32_min(row_h, ui_sc(z, SESSPOP_DEL_SZ_DP, SESSPOP_DEL_MIN_SZ));
    i32 row_gap = ui_sc(z, SESSPOP_ROW_GAP_DP, SESSPOP_ROW_GAP_MN);
    i32 bpad = ui_sc(z, SESSPOP_BTN_PAD_DP, SESSPOP_BTN_PAD_MN);
    i32 sb_w = ui_sc(z, SESSPOP_SB_W_DP, SESSPOP_SB_MIN_W);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    i32 pill_px = ui_sc(z, SESSPOP_PILL_PAD_DP, SESSPOP_PILL_PAD_MN);
    i32 pill_gap = ui_sc(z, SESSPOP_PILL_GAP_DP, SESSPOP_PILL_GAP_MN);
    Color warn_col = note_sessions_warn_color(th);

    i32 pw = note_pop_fit_dim(z, SESSPOP_W_DP, SESSPOP_MIN_W, c->w - POP_EDGE_PAD);
    i32 ph = note_pop_fit_dim(z, SESSPOP_H_DP, SESSPOP_MIN_H, c->h - POP_EDGE_PAD);

    UiFrame puf = {0};
    Rect body = {0};
    if (!note_pop_centered_modal_begin(ui, STR("sessions_popover"), note_tr(app, STR("Sessions")),
                                       pw, ph, pf.f12, pad, &puf, &body)) {
        return;
    }

    i32 open_cnt = note_sessions_open_tab_count(app);
    b32 upd_active_clicked = 0;
    const NoteAppV3State *v3_pr0 = note_app_v3_get(app);
    Rect modal_r = (v3_pr0 && v3_pr0->last_pop_rect.w > 0) ? v3_pr0->last_pop_rect : body;
    b32 over_ctx = note_sess_ctx_mouse_over(app, s, modal_r, c->w, c->h, z,
                                            ui->f.inp->mouse_x, ui->f.inp->mouse_y);
    UiFrame bg_f = puf;
    if (over_ctx) bg_f.allow_input = 0;

    /* Workspace status row + 1-click Update Active button */
    Rect sub_r = rect_cut_top(&body, i32_max(pf.fm11.line_height, inp_h - SESSPOP_ROW_GAP_MN));
    if (app->active_session_name[0] && open_cnt > 0) {
        Str ua_lbl = note_tr(app, STR("Update Active"));
        i32 ua_w = os_text_width(OS_FONT_BOLD, pf.f11, ua_lbl) + bpad * 2;
        if (sub_r.w > ua_w + POP_ROW_MIN_SZ * 2) {
            Rect ua_r = rect_cut_right(&sub_r, ua_w);
            (void)rect_cut_right(&sub_r, gap);
            UiBtnResult ures = ui_button(&bg_f, ua_r, ua_lbl, pf.f11, 1, 0, 0, 0);
            if (ures.hovered) {
                Str tip = str_fmt(&app->frame, "Update '%s' with current tabs", app->active_session_name);
                note_chrome_set_tooltip(ui, &app->anchors, ua_r, tip, 1);
            }
            if (ures.clicked && !s->ctx_open) upd_active_clicked = 1;
        }
    }
    Str sub_txt = app->active_session_name[0]
                      ? str_fmt(&app->frame, "Active: %s \xC2\xB7 %d %s open",
                                app->active_session_name, open_cnt,
                                (open_cnt == 1) ? "tab" : "tabs")
                      : str_fmt(&app->frame, "Unsaved workspace \xC2\xB7 %d %s open",
                                open_cnt, (open_cnt == 1) ? "tab" : "tabs");
    canvas_push_clip(c, sub_r);
    draw_text(c, OS_FONT_REGULAR, pf.f11, sub_r.x, sub_r.y + (sub_r.h - pf.fm11.line_height) / 2,
              note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11, sub_txt, sub_r.w),
              th->muted_text);
    canvas_pop_clip(c);
    (void)rect_cut_top(&body, row_gap);

    /* Top input row: Save-As session name TextBox + Save/Update accent button */
    Rect inp_row = rect_cut_top(&body, inp_h);
    Str typed_name = str_trim(textbox_str(&s->name_box));
    b32 will_overwrite = note_sessions_name_exists(s, typed_name);
    Str save_lbl = note_tr(app, will_overwrite ? STR("Update") : STR("Save"));
    i32 save_w = os_text_width(OS_FONT_BOLD, pf.f12, save_lbl) + bpad * 2;
    Rect save_r = rect_cut_right(&inp_row, save_w);
    (void)rect_cut_right(&inp_row, gap);

    b32 can_save = (typed_name.len > 0 && open_cnt > 0) ? 1 : 0;
    if (ui_textbox(&bg_f, inp_row, &s->name_box, note_tr(app, STR("Save current workspace as\xE2\x80\xA6")),
                   app->focus == FOCUS_SESSION_NAME && !s->filter_focused)) {
        app->focus = FOCUS_SESSION_NAME;
        s->filter_focused = 0;
        app->anchors.textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }
    b32 save_clicked = (!s->ctx_open && ui_button(&bg_f, save_r, save_lbl, pf.f12, can_save, can_save, 1, 0).clicked) ? 1 : 0;

    (void)rect_cut_top(&body, gap);
    draw_rect_fill(c, rect_cut_top(&body, 1), th->bar_border);
    (void)rect_cut_top(&body, gap);

    /* Bottom footer hint + optional Undo-Delete banner */
    if (body.h > row_h + ftr_h + gap) {
        Rect ftr_r = rect_cut_bottom(&body, ftr_h);
        draw_rect_fill(c, rect_cut_bottom(&body, 1), th->bar_border);
        (void)rect_cut_bottom(&body, row_gap);
        Str hint_s = note_pop_ellipsize(
            &app->frame, OS_FONT_REGULAR, pf.f11,
            note_tr(app, STR("Click/Enter: open \xC2\xB7 Right-click: menu/delete \xC2\xB7 Ctrl+Z: undo delete \xC2\xB7 Esc: close")),
            ftr_r.w);
        canvas_push_clip(c, ftr_r);
        draw_text(c, OS_FONT_REGULAR, pf.f11, ftr_r.x, ftr_r.y + (ftr_r.h - pf.fm11.line_height) / 2,
                  hint_s, th->muted_text);
        canvas_pop_clip(c);
    }
    note_sess_draw_undo_bar(ui, &bg_f, s, &body, &pf, bg_f.allow_input && !s->ctx_open);

    char *home_buf = arena_push_raw(&app->frame, char, PATH_CAP);
    Str home_s = STR_EMPTY;
    if (home_buf && os_get_home_dir(home_buf, PATH_CAP)) home_s = str_from_cstr(home_buf);

    b32 show_split = (body.w >= (i32)(SESSPOP_SPLIT_MIN_DP * z)) ? 1 : 0;
    Rect left_pane = body;
    Rect right_pane = {0};
    if (show_split) {
        i32 lw = (body.w * SESSPOP_LEFT_PCT) / SESSPOP_PCT_TOTAL;
        left_pane = rect_cut_left(&body, lw);
        (void)rect_cut_left(&body, row_gap);
        draw_rect_fill(c, rect_cut_left(&body, 1), th->bar_border);
        (void)rect_cut_left(&body, row_gap);
        right_pane = body;
    }

    i32 load_idx = IDX_NONE;
    i32 upd_idx = IDX_NONE;
    i32 del_idx = IDX_NONE;
    i32 pin_idx = IDX_NONE;
    i32 rclick_idx = IDX_NONE;
    i32 star_w = ui_sc(z, REC_STAR_COL_W_DP, REC_STAR_COL_W_MIN);
    b32 row_allow = (bg_f.allow_input && !s->ctx_open) ? 1 : 0;

    /* Left pane: Filter bar + Column header + Scrollable 2-line session cards */
    if (s->count > 0 && left_pane.h > inp_h + row_h + gap) {
        Rect flt_row = rect_cut_top(&left_pane, inp_h);
        b32 has_flt = (textbox_str(&s->filter_box).len > 0) ? 1 : 0;
        if (has_flt && flt_row.w > del_w + POP_ROW_MIN_SZ) {
            Rect clr_r = rect_cut_right(&flt_row, del_w);
            (void)rect_cut_right(&flt_row, row_gap);
            if (ui_icon_button(&bg_f, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked && !s->ctx_open) {
                textbox_clear(&s->filter_box);
                note_sessions_rebuild_filter(app, s);
                note_sessions_ensure_detail(app, s);
                *ui->f.needs_redraw = 1;
            }
        }
        if (ui_textbox(&bg_f, flt_row, &s->filter_box,
                       note_tr(app, STR("Filter sessions\xE2\x80\xA6")),
                       app->focus == FOCUS_SESSION_NAME && s->filter_focused)) {
            app->focus = FOCUS_SESSION_NAME;
            s->filter_focused = 1;
            app->anchors.textbox_clicked = 1;
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_top(&left_pane, row_gap);
    }

    if (s->count <= 0) {
        Str empty_msg = note_tr(app, STR("No saved sessions yet. Enter a name above and click Save."));
        Str fit_empty = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12, empty_msg, left_pane.w);
        canvas_push_clip(c, left_pane);
        draw_text(c, OS_FONT_REGULAR, pf.f12, left_pane.x, left_pane.y + gap, fit_empty, th->muted_text);
        canvas_pop_clip(c);
    } else if (s->filtered_count <= 0) {
        Str no_m = note_tr(app, STR("No sessions match the filter."));
        canvas_push_clip(c, left_pane);
        draw_text(c, OS_FONT_REGULAR, pf.f12, left_pane.x, left_pane.y + gap,
                  note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12, no_m, left_pane.w),
                  th->muted_text);
        canvas_pop_clip(c);
    } else {
        if (left_pane.h > col_hdr_h + row_h + 2) {
            Rect hdr_r = rect_cut_top(&left_pane, col_hdr_h);
            draw_rect_fill(c, hdr_r, th->tab_bg);
            draw_rect_fill(c, rect_cut_top(&left_pane, 1), th->bar_border);
            i32 hy = hdr_r.y + (hdr_r.h - pf.fm11.line_height) / 2;
            Str right_h = note_tr(app, STR("Tabs \xC2\xB7 Saved"));
            i32 rhw = os_text_width(OS_FONT_BOLD, pf.f11, right_h);
            i32 right_x = hdr_r.x + hdr_r.w - del_w - row_gap - text_pad - rhw;
            canvas_push_clip(c, hdr_r);
            draw_text(c, OS_FONT_BOLD, pf.f11, hdr_r.x + star_w + text_pad, hy,
                      note_tr(app, STR("Session")), th->muted_text);
            if (right_x > hdr_r.x + star_w + text_pad + POP_ROW_MIN_SZ) {
                draw_text(c, OS_FONT_BOLD, pf.f11, right_x, hy, right_h, th->muted_text);
            }
            canvas_pop_clip(c);
        }

        f32 tot_h = (f32)(s->filtered_count * row_h);
        Rect list_sb = {0};
        b32 need_sb = 0;
        UiFrame list_f = {0};
        if (note_pop_begin_scroll_list(ui, &bg_f, &left_pane, tot_h, sb_w, bg_f.allow_input,
                                       &s->scroll, &list_sb, &need_sb, &list_f)) {
            Rect list_r = left_pane;
            i64 now_unix = os_unix_time_sec();
            i32 utc_off = os_utc_offset_sec();
            Color alt_bg = rgba(th->text.r, th->text.g, th->text.b, SESSPOP_ALT_ROW_A);

            canvas_push_clip(c, list_r);
            Rect row_rem = rect_make(list_r.x, list_r.y - (i32)s->scroll.cur_y, list_r.w, (i32)tot_h);
            for (i32 fi = 0; fi < s->filtered_count; ++fi) {
                Rect rr = rect_cut_top(&row_rem, row_h);
                if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;
                i32 idx = s->filtered[fi];
                const NoteNamedSessInfo *it = &s->items[idx];
                if ((fi & 1) != 0) draw_rect_fill(c, rr, alt_bg);

                Rect full_rr = rr;
                b32 can_rc = (puf.allow_input && !over_ctx &&
                              ui_region_contains(list_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) ? 1 : 0;
                if (can_rc && ui->f.inp->btn_pressed[OS_MBTN_RIGHT] &&
                    ui_region_contains(full_rr, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
                    rclick_idx = idx;
                }

                Rect del_slot = rect_cut_right(&rr, del_w);
                (void)rect_cut_right(&rr, row_gap);
                Rect del_r = rect_center_y(del_slot, del_sz);
                Rect star_r = rect_cut_left(&rr, star_w);

                b32 is_kbd = (fi == app->pop_kbd_idx) ? 1 : 0;
                b32 is_insp = (idx == s->inspect_idx) ? 1 : 0;
                b32 is_active = (app->active_session_name[0] &&
                                 cstr_eq(app->active_session_name, it->name)) ? 1 : 0;

                UiBtnResult rres = ui_list_row(&list_f, rr, STR_EMPTY, STR_EMPTY,
                                               pf.f12, is_kbd || (show_split && is_insp),
                                               row_allow);
                if (rres.hovered) {
                    if (s->inspect_idx != idx) {
                        s->inspect_idx = idx;
                        note_sessions_ensure_detail(app, s);
                        *ui->f.needs_redraw = 1;
                    }
                    if (!show_split && it->preview[0]) {
                        note_chrome_set_tooltip(ui, &app->anchors, rr, str_from_cstr(it->preview), 1);
                    }
                }
                if (rres.clicked && row_allow) load_idx = idx;

                b32 sel_only = ((is_kbd || (show_split && is_insp)) && !rres.hovered) ? 1 : 0;
                if (note_sessions_draw_pin_star(ui, star_r, it->pinned,
                                                list_f.allow_input,
                                                rres.hovered, sel_only) && row_allow) {
                    pin_idx = idx;
                }
                Color fg_main = sel_only ? th->accent_fg : th->text;
                Color fg_sub = sel_only ? th->accent_fg : th->muted_text;
                i32 lh1 = pf.fm12.line_height;
                i32 lh2 = pf.fm11.line_height;
                i32 top_y = rr.y + i32_max(1, (rr.h - (lh1 + lh2 + 2)) / 2);
                i32 lx = rr.x + text_pad;
                i32 rx = rr.x + rr.w - text_pad;

                canvas_push_clip(c, rr);
                /* Line 1 right: tab count */
                Str tc_s = str_fmt(&app->frame, "%d %s", it->tab_count,
                                   (it->tab_count == 1) ? "tab" : "tabs");
                i32 tcw = os_text_width(OS_FONT_REGULAR, pf.f11, tc_s);
                draw_text(c, OS_FONT_REGULAR, pf.f11, rx - tcw,
                          top_y + i32_max(0, (lh1 - lh2) / 2), tc_s, fg_sub);
                i32 name_lim = rx - tcw - pill_gap;

                /* Optional Missing badge & Active badge */
                Str miss_s = (it->missing_count > 0)
                                 ? str_fmt(&app->frame, "%d missing", it->missing_count)
                                 : STR_EMPTY;
                i32 miss_pw = (miss_s.len > 0) ? (os_text_width(OS_FONT_BOLD, pf.f11, miss_s) + pill_px * 2) : 0;
                Str act_s = is_active ? note_tr(app, STR("Active")) : STR_EMPTY;
                i32 act_pw = (act_s.len > 0) ? (os_text_width(OS_FONT_BOLD, pf.f11, act_s) + pill_px * 2) : 0;
                i32 badges_w = (miss_pw > 0 ? miss_pw + pill_gap : 0) + (act_pw > 0 ? act_pw + pill_gap : 0);

                OS_FontStyle nst = (is_active || is_kbd || is_insp) ? OS_FONT_BOLD : OS_FONT_REGULAR;
                i32 name_max = i32_max(POP_ROW_MIN_SZ, name_lim - lx - badges_w);
                Str fit_nm = note_pop_ellipsize(&app->frame, nst, pf.f12,
                                                str_from_cstr(it->name), name_max);
                draw_text(c, nst, pf.f12, lx, top_y, fit_nm, fg_main);

                i32 bx = lx + os_text_width(nst, pf.f12, fit_nm) + pill_gap;
                if (act_pw > 0 && bx + act_pw <= name_lim) {
                    Color pbg = sel_only ? rgba(th->accent_fg.r, th->accent_fg.g, th->accent_fg.b, SESSPOP_SEL_PILL_A)
                                         : rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, SESSPOP_PILL_BG_A);
                    Color pfg = sel_only ? th->accent_fg : th->accent_bg;
                    bx += note_sessions_draw_pill(c, bx, top_y, lh1, pf.f11, pf.fm11, pill_px,
                                                  act_s, pbg, pfg, pfg) + pill_gap;
                }
                if (miss_pw > 0 && bx + miss_pw <= name_lim) {
                    Color mbg = sel_only ? rgba(th->accent_fg.r, th->accent_fg.g, th->accent_fg.b, SESSPOP_SEL_PILL_A)
                                         : rgba(warn_col.r, warn_col.g, warn_col.b, SESSPOP_PILL_BG_A);
                    Color mfg = sel_only ? th->accent_fg : warn_col;
                    (void)note_sessions_draw_pill(c, bx, top_y, lh1, pf.f11, pf.fm11, pill_px,
                                                  miss_s, mbg, mfg, mfg);
                }

                /* Line 2: Tab preview (left) + Short saved date (right) */
                char dt_buf[NPREV_FMT_CAP];
                note_format_date_short(it->saved_unix, now_unix, utc_off, dt_buf, (isize)sizeof(dt_buf));
                Str dt_s = str_from_cstr(dt_buf);
                i32 dtw = os_text_width(OS_FONT_REGULAR, pf.f11, dt_s);
                i32 y2 = top_y + lh1 + 2;
                draw_text(c, OS_FONT_REGULAR, pf.f11, rx - dtw, y2, dt_s, fg_sub);
                i32 prev_max = i32_max(1, rx - dtw - pill_gap - lx);
                Str prev_s = it->preview[0] ? str_from_cstr(it->preview) : note_tr(app, STR("Saved session"));
                draw_text(c, OS_FONT_REGULAR, pf.f11, lx, y2,
                          note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f11, prev_s, prev_max),
                          fg_sub);
                canvas_pop_clip(c);

                UiBtnResult dres = ui_icon_button(&list_f, del_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
                if (dres.hovered) {
                    note_chrome_set_tooltip(ui, &app->anchors, del_r,
                                            note_tr(app, STR("Delete session")), 1);
                }
                if (dres.clicked && row_allow) del_idx = idx;
            }
            canvas_pop_clip(c);
            if (need_sb) ui_scrollbar(&bg_f, list_sb, tot_h, (f32)list_r.h, &s->scroll);
        }
    }

    if (show_split && right_pane.w > 0 && right_pane.h > 0) {
        note_sessions_draw_detail_pane(ui, &bg_f, s, right_pane, &pf, home_s, warn_col,
                                       row_allow, &load_idx, &upd_idx, &del_idx);
    }

    if (rclick_idx >= 0 && rclick_idx < s->count) {
        note_sess_ctx_open(s, ui->f.inp->mouse_x, ui->f.inp->mouse_y, &s->items[rclick_idx]);
        *ui->f.needs_redraw = 1;
    }
    note_sess_ctx_draw_and_handle(ui, &puf, s, modal_r, pf.f12, puf.allow_input);

    note_surface_end(c);

    if (upd_active_clicked && app->active_session_name[0]) {
        note_sessions_do_save_str(app, s, str_from_cstr(app->active_session_name), 0);
        *ui->f.needs_redraw = 1;
    } else if (save_clicked) {
        note_sessions_do_save_str(app, s, typed_name, 1);
        *ui->f.needs_redraw = 1;
    } else if (upd_idx >= 0 && upd_idx < s->count) {
        char unm[NOTE_NAMED_SESS_NAME_CAP];
        cstr_copy_cstr(unm, (isize)sizeof(unm), s->items[upd_idx].name);
        note_sessions_do_save_str(app, s, str_from_cstr(unm), 0);
        *ui->f.needs_redraw = 1;
    } else if (del_idx >= 0 && del_idx < s->count) {
        note_sessions_do_delete(app, s, s->items[del_idx].name);
        *ui->f.needs_redraw = 1;
    } else if (pin_idx >= 0 && pin_idx < s->count) {
        note_sessions_do_toggle_pin(app, s, s->items[pin_idx].name);
        *ui->f.needs_redraw = 1;
    } else if (load_idx >= 0 && load_idx < s->count) {
        note_sessions_do_load(app, &s->items[load_idx]);
        *ui->f.needs_redraw = 1;
    }
}
