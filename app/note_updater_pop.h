#pragma once

/*
 * app/note_updater_pop.h — NoteDesk Updater Popover with Multi-Version Changelog (Pure C11).
 * Included by app/note_popovers.c. Zero libc, zero OS headers.
 */

#include "app/note_updater_guard.h"
#include "app/note_instances.h"
#include "gen/changelog_data.h"

enum {
    UPOP_W_MIN          = 300,
    UPOP_BOX_H_MIN      = 110,
    UPOP_BOX_EMPTY_MIN  = 38,
    UPOP_BOX_PAD_MIN    = 5,
    UPOP_BULLET_IND_MIN = 10,
    UPOP_LINE_GAP_MIN   = 2,
    UPOP_SEC_GAP_MIN    = 6,
    UPOP_BADGE_PAD_MIN  = 4,
    UPOP_SBAR_MIN_W     = 8,
    UPOP_SRC_ROW_MIN    = 16,
    UPOP_CHK_ROW_MIN    = 16,
    UPOP_GAP_MIN        = 4,
    UPOP_WRAP_SEG_CAP   = 64,
    UPOP_BTN_PAD_X      = 16,
    UPOP_CHECK_MIN_W    = 80,
};

static const f32 UPOP_W_DP          = 440.0f;
static const f32 UPOP_BOX_H_DP      = 210.0f;
static const f32 UPOP_BOX_EMPTY_DP  = 44.0f;
static const f32 UPOP_BOX_PAD_DP    = 8.0f;
static const f32 UPOP_BULLET_IND_DP = 12.0f;
static const f32 UPOP_LINE_GAP_DP   = 3.0f;
static const f32 UPOP_SEC_GAP_DP    = 8.0f;
static const f32 UPOP_BADGE_PAD_DP  = 5.0f;
static const f32 UPOP_SBAR_W_DP     = 10.0f;
static const f32 UPOP_SRC_ROW_DP    = 18.0f;
static const f32 UPOP_CHK_ROW_DP    = 20.0f;
static const f32 UPOP_GAP_DP        = 6.0f;
static const f32 UPOP_WHEEL_STEP    = 84.0f;

static b32 note_updater_source_visible(const NoteApp *app) {
    if (!app) return 0;
    if (app->updater_source_open || app->focus == FOCUS_UPDATER_URL ||
        app->focus == FOCUS_UPDATER_FALLBACK) {
        return 1;
    }
    if (app->updater.stage == UPD_STAGE_ERROR) return 1;
    if (app->update_url[0] && !str_eq_nocase(str_from_cstr(app->update_url),
                                             str_from_cstr(NOTE_DEFAULT_UPDATE_URL))) {
        return 1;
    }
    if (app->update_fallback_url[0]) return 1;
    return 0;
}

typedef struct {
    i32 pad_x;
    i32 pad_y;
    i32 spd_s;
    i32 btn_h;
    i32 gap;
    i32 src_h;
    i32 chk_h;
} NoteUpdLayout;

static NoteUpdLayout note_updater_layout(f32 z) {
    NoteUpdLayout l;
    l.pad_x = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    l.pad_y = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    l.spd_s = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    l.btn_h = ui_sc(z, POP_SET_BTN_H_DP, POP_SET_BTN_MIN_H);
    l.gap   = ui_sc(z, UPOP_GAP_DP, UPOP_GAP_MIN);
    l.src_h = ui_sc(z, UPOP_SRC_ROW_DP, UPOP_SRC_ROW_MIN);
    l.chk_h = ui_sc(z, UPOP_CHK_ROW_DP, UPOP_CHK_ROW_MIN);
    return l;
}

static Rect note_updater_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                   i32 win_w, i32 win_h, f32 z) {
    NoteUpdLayout l = note_updater_layout(z);
    i32 hdr_h    = note_pop_hdr_height(z);
    b32 has_cl   = (app->updater.changelog[0] != 0 || kNoteBundledChangelogLen > 0);
    i32 box_h    = has_cl ? ui_sc(z, UPOP_BOX_H_DP, UPOP_BOX_H_MIN)
                          : ui_sc(z, UPOP_BOX_EMPTY_DP, UPOP_BOX_EMPTY_MIN);
    b32 show_src = note_updater_source_visible(app);

    i32 src_extra = show_src ? ((l.gap + l.btn_h) * 2) : 0;
    i32 total_h = 2 + hdr_h + 1 + l.pad_y + l.spd_s + l.gap + box_h + l.gap + l.chk_h + l.gap + l.src_h +
                  src_extra + l.gap + l.btn_h + l.pad_y;
    i32 pw = i32_min(ui_sc(z, UPOP_W_DP, UPOP_W_MIN), i32_max(UPOP_W_MIN, win_w - POP_EDGE_PAD));
    i32 ph = i32_min(total_h, i32_max(POP_MIN_CLAMP_H, win_h - ca->status_h - POP_EDGE_PAD));
    return note_pop_anchor_above(ca->updater_btn, pw, ph, win_w, win_h, ca->status_h);
}

/* Measures or renders markdown changelog lines inside inner_r, returning total content height. */
static i32 note_updater_changelog_layout(SwCanvas *c, const ThemePalette *th, Str changelog,
                                         const char *cur_ver, i32 f12, i32 f11, f32 z,
                                         Rect inner_r, i32 scroll_px, b32 draw,
                                         NoteWrapSeg *segs, i32 seg_cap) {
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    i32 line_step = fm12.line_height + ui_sc(z, UPOP_LINE_GAP_DP, UPOP_LINE_GAP_MIN);
    i32 sec_gap   = ui_sc(z, UPOP_SEC_GAP_DP, UPOP_SEC_GAP_MIN);
    i32 bul_ind   = ui_sc(z, UPOP_BULLET_IND_DP, UPOP_BULLET_IND_MIN);
    i32 badge_pad = ui_sc(z, UPOP_BADGE_PAD_DP, UPOP_BADGE_PAD_MIN);

    i32 y = 0;
    i32 cur_tier = 1;
    b32 saw_newer = 0;
    b32 drew_prev_div = 0;
    b32 first_sec = 1;

    Str rem = changelog;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str raw = ln.head;
        if (raw.len > 0 && raw.data[raw.len - 1] == '\r') raw.len--;
        Str line = str_trim(raw);
        if (line.len == 0) continue;
        if (line.len >= 2 && line.data[0] == '#' && line.data[1] == ' ') continue;

        char ver_buf[UPD_VER_CAP] = {0};
        Str hdr_lbl = STR_EMPTY;
        if (upd_changelog_parse_header(line, ver_buf, &hdr_lbl)) {
            i32 cmp = upd_semver_cmp(ver_buf, cur_ver);
            cur_tier = (cmp > 0) ? 1 : ((cmp == 0) ? 0 : -1);
            if (cur_tier > 0) saw_newer = 1;

            if (!first_sec) {
                y += sec_gap;
                if (saw_newer && cur_tier <= 0 && !drew_prev_div) {
                    drew_prev_div = 1;
                    i32 dy = inner_r.y + y - scroll_px;
                    if (draw && dy >= inner_r.y - 2 && dy <= inner_r.y + inner_r.h + 2) {
                        draw_rect_fill(c, rect_make(inner_r.x, dy, inner_r.w, 1), th->bar_border);
                    }
                    y += sec_gap;
                }
            }
            first_sec = 0;

            i32 dy = inner_r.y + y - scroll_px;
            if (draw && dy + line_step > inner_r.y && dy < inner_r.y + inner_r.h) {
                Color hcol = (cur_tier > 0) ? th->success_fg
                                            : ((cur_tier == 0) ? th->text : th->muted_text);
                i32 hw = draw_text(c, OS_FONT_BOLD, f12, inner_r.x, dy, hdr_lbl, hcol);
                if (cur_tier > 0) {
                    Str tag = STR("NEW");
                    i32 tw = os_text_width(OS_FONT_BOLD, f11, tag) + badge_pad * 2;
                    i32 th_b = fm11.line_height + 2;
                    i32 bx = inner_r.x + hw + badge_pad;
                    i32 by = dy + (fm12.line_height - th_b) / 2;
                    if (bx + tw <= inner_r.x + inner_r.w) {
                        draw_rect_fill(c, rect_make(bx, by, tw, th_b), th->accent_bg);
                        draw_text(c, OS_FONT_BOLD, f11, bx + badge_pad, by + 1, tag, th->accent_fg);
                    }
                }
            }
            y += line_step;
            continue;
        }

        b32 is_bullet = (line.len >= 2 && (line.data[0] == '-' || line.data[0] == '*') && line.data[1] == ' ');
        Str body = is_bullet ? str_trim(str_slice(line, 2, line.len)) : line;
        i32 tx = inner_r.x + (is_bullet ? bul_ind : 0);
        i32 wrap_w = i32_max(UPOP_BOX_EMPTY_MIN, inner_r.w - (is_bullet ? bul_ind : 0));
        Color bcol = (cur_tier >= 0) ? th->text : th->muted_text;

        isize pos = 0;
        b32 first_line = 1;
        while (pos < body.len) {
            Str slice = str_slice(body, pos, body.len);
            i32 nseg = note_wrap_line(slice, OS_FONT_REGULAR, f12, NOTE_TAB_WIDTH_DEF,
                                      wrap_w, segs, seg_cap);
            if (nseg <= 0) break;
            for (i32 si = 0; si < nseg; ++si) {
                Str seg = str_trim(str_slice(slice, segs[si].start, segs[si].end));
                i32 dy = inner_r.y + y - scroll_px;
                if (draw && dy + line_step > inner_r.y && dy < inner_r.y + inner_r.h) {
                    if (is_bullet && first_line) {
                        draw_text(c, OS_FONT_BOLD, f12, inner_r.x + 1, dy, STR("•"), th->muted_text);
                    }
                    if (seg.len > 0) {
                        draw_text(c, OS_FONT_REGULAR, f12, tx, dy, seg, bcol);
                    }
                }
                y += line_step;
                first_line = 0;
            }
            isize adv = segs[nseg - 1].end;
            if (adv <= 0) break;
            pos += adv;
        }
    }
    return y;
}

/* Measures changelog content height inside box_r, shrinking inner if scrollbar is needed. */
static i32 note_changelog_measure_box(NoteApp *app, const ThemePalette *th, Str cl,
                                      Rect box_r, i32 f12, i32 f11, f32 z, NoteWrapSeg *segs,
                                      Rect *out_inner, b32 *out_need_sb) {
    i32 box_pad = ui_sc(z, UPOP_BOX_PAD_DP, UPOP_BOX_PAD_MIN);
    i32 sbar_w  = ui_sc(z, UPOP_SBAR_W_DP, UPOP_SBAR_MIN_W);
    Rect inner = rect_pad(box_r, box_pad);
    if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
    if (inner.h < 1) inner.h = 1;
    i32 ch = note_updater_changelog_layout(0, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                           inner, 0, 0, segs, UPOP_WRAP_SEG_CAP);
    b32 need_sb = (ch > inner.h) ? 1 : 0;
    if (need_sb) {
        (void)rect_cut_right(&inner, sbar_w + 2);
        if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
        ch = note_updater_changelog_layout(0, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                           inner, 0, 0, segs, UPOP_WRAP_SEG_CAP);
    }
    if (out_inner) *out_inner = inner;
    if (out_need_sb) *out_need_sb = need_sb;
    return ch;
}

/* Shared scrollable changelog box used by both Updater popover and Changelog modal. */
static void note_draw_changelog_box(NoteUi *ui, UiFrame *puf, Rect box_r, Str cl,
                                    Str empty_fallback, ScrollState *sc,
                                    i32 f12, i32 f11, f32 z) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    if (box_r.h < UPOP_BOX_EMPTY_MIN) box_r.h = UPOP_BOX_EMPTY_MIN;
    draw_rect_fill(c, box_r, th->input_bg);
    draw_rect_outline(c, box_r, th->bar_border, 1);

    if (cl.len > 0) {
        NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, UPOP_WRAP_SEG_CAP);
        Rect inner = {0};
        b32 need_sb = 0;
        i32 content_h = note_changelog_measure_box(app, th, cl, box_r, f12, f11, z,
                                                   segs, &inner, &need_sb);
        note_pop_step_scroll_ex(ui, box_r, (f32)content_h, (f32)inner.h,
                                UPOP_WHEEL_STEP, puf->allow_input, sc);
        i32 sc_px = (i32)(sc->cur_y + 0.5f);
        canvas_push_clip(c, inner);
        (void)note_updater_changelog_layout(c, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                            inner, sc_px, 1, segs, UPOP_WRAP_SEG_CAP);
        canvas_pop_clip(c);
        if (need_sb) {
            i32 sbar_w = ui_sc(z, UPOP_SBAR_W_DP, UPOP_SBAR_MIN_W);
            Rect sbr = rect_get_right(rect_pad(box_r, 1), sbar_w);
            ui_scrollbar(puf, sbr, (f32)content_h, (f32)inner.h, sc);
        }
    } else if (empty_fallback.len > 0) {
        i32 box_pad = ui_sc(z, UPOP_BOX_PAD_DP, UPOP_BOX_PAD_MIN);
        Rect inner = rect_pad(box_r, box_pad);
        if (inner.w < 1) inner.w = 1;
        if (inner.h < 1) inner.h = 1;
        canvas_push_clip(c, inner);
        draw_text(c, OS_FONT_REGULAR, f12, inner.x, inner.y, empty_fallback, th->muted_text);
        canvas_pop_clip(c);
    }
}

static void note_pop_draw_url_row(NoteUi *ui, UiFrame *puf, ChromeAnchors *ca, Rect r,
                                  TextBox *tb, Str placeholder, NoteFocusKind focus_kind) {
    if (ui_textbox(puf, r, tb, placeholder, ui->app->focus == focus_kind)) {
        ca->textbox_clicked = 1;
        ui->app->focus = focus_kind;
        *ui->f.needs_redraw = 1;
    }
}

static void note_draw_updater_popover(NoteUi *ui, UiFrame *puf, ChromeAnchors *ca, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    NoteUpdLayout l = note_updater_layout(z);

    Rect client = {0};
    Rect hdr_r = {0};
    if (!note_pop_clipped_hdr_begin(ui, puf, pop_rect, z, &hdr_r, &client)) return;
    Str title = str_fmt(&app->frame, "NoteDesk Updates \xE2\x80\x94 v%s", NOTE_VERSION_STR);
    note_pop_hdr_title(app, c, th, hdr_r, z, pf.f13, title);
    Rect body = rect_pad_xy(client, l.pad_x, l.pad_y);

    Str st_txt = STR("Idle");
    Color st_col = th->muted_text;
    switch (app->updater.stage) {
        case UPD_STAGE_CHECKING:
            st_txt = STR("Checking for updates…");
            break;
        case UPD_STAGE_UP_TO_DATE:
            st_txt = STR("Up to date");
            st_col = th->success_fg;
            break;
        case UPD_STAGE_AVAILABLE: {
            const char *ver_tag = app->updater.sig_verified ? " · Verified" : "";
            if (app->updater.delta_available && app->updater.delta_size > 0) {
                i64 kb = (app->updater.delta_size + POP_BYTES_PER_KB - 1) / POP_BYTES_PER_KB;
                if (kb < 1) kb = 1;
                st_txt = str_fmt(&app->frame, "v%s available (%lld KB delta)%s",
                                 app->updater.available_version, kb, ver_tag);
            } else if (app->updater.expected_size > 0) {
                i64 kb = (app->updater.expected_size + POP_BYTES_PER_KB - 1) / POP_BYTES_PER_KB;
                if (kb < 1) kb = 1;
                st_txt = str_fmt(&app->frame, "v%s available (%lld KB)%s",
                                 app->updater.available_version, kb, ver_tag);
            } else {
                st_txt = str_fmt(&app->frame, "v%s available%s",
                                 app->updater.available_version, ver_tag);
            }
            st_col = th->success_fg;
            break;
        }
        case UPD_STAGE_DOWNLOADING:
            st_txt = STR("Downloading update…");
            break;
        case UPD_STAGE_READY_RESTART:
            st_txt = app->updater.used_delta ? STR("Ready (delta applied) — Restart to apply")
                                             : STR("Ready — Restart to apply");
            st_col = th->success_fg;
            break;
        case UPD_STAGE_ERROR:
            st_txt = app->updater.error[0] ? str_from_cstr(app->updater.error) : STR("Update error");
            st_col = th->danger_fg;
            break;
        default:
            break;
    }
    b32 st_bold = (app->updater.stage == UPD_STAGE_AVAILABLE ||
                   app->updater.stage == UPD_STAGE_READY_RESTART);
    Rect st_r = rect_cut_top(&body, l.spd_s);
    Str st_fit = note_pop_ellipsize(&app->frame, st_bold ? OS_FONT_BOLD : OS_FONT_REGULAR,
                                    pf.f12, st_txt, st_r.w);
    draw_text(c, st_bold ? OS_FONT_BOLD : OS_FONT_REGULAR, pf.f12, st_r.x, st_r.y, st_fit, st_col);
    (void)rect_cut_top(&body, l.gap);

    b32 show_src = note_updater_source_visible(app);
    Rect act_row = rect_cut_bottom(&body, l.btn_h);
    (void)rect_cut_bottom(&body, l.gap);
    Rect fb_r = {0};
    Rect url_r = {0};
    if (show_src) {
        fb_r = rect_cut_bottom(&body, l.btn_h);
        (void)rect_cut_bottom(&body, l.gap);
        url_r = rect_cut_bottom(&body, l.btn_h);
        (void)rect_cut_bottom(&body, l.gap);
    }
    Rect src_toggle_r = rect_cut_bottom(&body, l.src_h);
    (void)rect_cut_bottom(&body, l.gap);
    Rect chk_r = rect_cut_bottom(&body, l.chk_h);
    (void)rect_cut_bottom(&body, l.gap);

    Str cl = str_from_cstr(app->updater.changelog);
    if (cl.len <= 0 && kNoteBundledChangelogLen > 0) {
        cl = str_make(kNoteBundledChangelog, kNoteBundledChangelogLen);
    }
    Str fallback = (app->updater.stage == UPD_STAGE_CHECKING)
                       ? STR("Checking for release notes…")
                       : (app->updater.notes[0] ? str_from_cstr(app->updater.notes)
                                                : STR("No changelog available."));
    note_draw_changelog_box(ui, puf, body, cl, fallback, &app->updater_pop_scroll, pf.f12, pf.f11, z);

    if (ui_checkbox(puf, chk_r, STR("Auto-check for updates"), pf.f12, app->update_auto_check)) {
        app->update_auto_check = !app->update_auto_check;
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }

    Str src_lbl = show_src ? STR("▾ Update source") : STR("▸ Update source");
    if (ui_link_text(puf, src_toggle_r.x, src_toggle_r.y + (src_toggle_r.h - pf.fm12.line_height) / 2,
                     pf.f12, src_lbl, th->muted_text, th->text, 0, 0)) {
        app->updater_source_open = !app->updater_source_open;
        if (!app->updater_source_open &&
            (app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK)) {
            app->focus = FOCUS_EDITOR;
        }
        *ui->f.needs_redraw = 1;
    }

    if (show_src) {
        note_pop_draw_url_row(ui, puf, ca, url_r, &app->updater_url_box,
                              STR("Primary manifest URL…"), FOCUS_UPDATER_URL);
        note_pop_draw_url_row(ui, puf, ca, fb_r, &app->updater_fallback_box,
                              STR("Fallback manifest URL (optional)…"), FOCUS_UPDATER_FALLBACK);
    }

    b32 busy = (app->updater.stage == UPD_STAGE_CHECKING ||
                app->updater.stage == UPD_STAGE_DOWNLOADING);
    i32 check_w = i32_max(ui_sc(z, POP_UPD_BTN_W_DP, UPOP_CHECK_MIN_W),
                          os_text_width(OS_FONT_REGULAR, pf.f12, STR("Check Now")) + UPOP_BTN_PAD_X);
    Rect check_r = rect_cut_left(&act_row, check_w);
    (void)rect_cut_left(&act_row, l.gap);

    if (ui_button(puf, check_r, STR("Check Now"), pf.f12, !busy, 0, 0, 0).clicked) {
        app->updater.stage = UPD_STAGE_CHECKING;
        app->updater.error[0] = 0;
        note_jobs_start_update_check(app);
        *ui->f.needs_redraw = 1;
    }
    if (app->updater.stage == UPD_STAGE_AVAILABLE && act_row.w > 0) {
        Str dl_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12, STR("Download"),
                                        act_row.w - POP_ROW_PAD_MIN * 2);
        if (ui_button(puf, act_row, dl_lbl, pf.f12, 1, 0, 1, 0).clicked) {
            note_jobs_start_update_download(app);
            *ui->f.needs_redraw = 1;
        }
    } else if (app->updater.stage == UPD_STAGE_READY_RESTART && act_row.w > 0) {
        Str rs_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12, STR("Restart & Update"),
                                        act_row.w - POP_ROW_PAD_MIN * 2);
        if (ui_button(puf, act_row, rs_lbl, pf.f12, 1, 0, 1, 0).clicked) {
            OS_WindowPlacement cur_wp = {0};
            if (os_window_get_placement(&cur_wp)) app->saved_win = cur_wp;
            note_jobs_wait_undo_save();
            note_app_flush_scratches_and_undo(app, ui->now_sec, 1);
            note_jobs_flush_io();
            note_app_save_config(app);
            for (i32 ti = 0; app->tabs && ti < app->tab_count; ++ti) {
                note_tab_free_vis_preview(&app->tabs[ti]);
            }
            (void)note_instances_prepare_update_restart(app, 0, 0, 0);
            note_instances_unregister(app);
            b32 was_primary = !app->is_secondary_instance;
            note_upd_arm_backup_ex(app->cache_dir, app->updater.available_version,
                                   NOTE_VERSION_STR, was_primary);
            os_window_hide();
            if (app->agent_ipc_active) {
                os_window_set_extra_wait_fd_ex(IDX_NONE, 0);
                os_window_set_extra_wait_handle(0);
                os_ipc_close(&app->agent_ipc);
                app->agent_ipc_active = 0;
            }
            os_instance_release(&app->instance_lock);
            if (!os_self_replace_and_restart(app->updater.staged_path)) {
                os_window_show();
                note_upd_clear_pending(app->cache_dir);
                if (app->cache_dir[0]) {
                    ArenaTemp lscr = scratch_begin(0, 0);
                    char *lpath = arena_push(lscr.arena, char, PATH_CAP);
                    isize ln = cstr_fmt(lpath, PATH_CAP, "%s/instance.lock", app->cache_dir);
                    if (ln > 0 && ln < PATH_CAP) (void)os_instance_acquire(lpath, &app->instance_lock);
                    scratch_end(lscr);
                }
                note_instances_register(app, 0);
                app->updater.stage = UPD_STAGE_ERROR;
                cstr_copy_cstr(app->updater.error, (isize)sizeof(app->updater.error),
                               "Could not replace executable (check permissions or close other instances)");
                *ui->f.needs_redraw = 1;
            }
        }
    }
    canvas_pop_clip(c);
}
