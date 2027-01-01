#pragma once

/*
 * app/note_about_pop.h — Concise Help > About Modal (Pure C11).
 * Included by app/note_popovers.c after note_pop_centered_modal_begin.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

enum {
    ABOUT_MIN_W      = 320,
    ABOUT_MIN_H      = 156,
    ABOUT_PAD_MIN    = 12,
    ABOUT_GAP_MIN    = 6,
    ABOUT_BTN_MIN_H  = 24,
    ABOUT_BTN_PAD_M  = 10,
    ABOUT_WRAP_CAP   = 8,
};

static const f32 ABOUT_W_DP       = 410.0f;
static const f32 ABOUT_PAD_DP     = 16.0f;
static const f32 ABOUT_GAP_DP     = 8.0f;
static const f32 ABOUT_SEC_GAP_DP = 12.0f;
static const f32 ABOUT_BTN_H_DP   = 26.0f;
static const f32 ABOUT_BTN_PAD_DP = 14.0f;
static const f32 ABOUT_TITLE_DP   = 18.0f;

static i32 note_about_wrap_draw(SwCanvas *c, OS_FontStyle st, i32 fpx, Str text,
                                Rect *body, Color col, b32 do_draw) {
    OS_FontMetrics fm = os_font_metrics(st, fpx);
    i32 lh = fm.line_height;
    i32 lines = 0;
    Str rem = text;
    while (rem.len > 0 && lines < ABOUT_WRAP_CAP) {
        isize fit = rem.len;
        if (os_text_width(st, fpx, rem) > body->w) {
            isize best = 0;
            isize last_cp = 0;
            const u8 *p = rem.data;
            const u8 *end = rem.data + rem.len;
            while (p < end) {
                isize pos = (isize)(p - rem.data);
                const u8 *next = p;
                (void)utf8_next(&next, end);
                if (next <= p) break;
                if (*p == ' ') {
                    if (os_text_width(st, fpx, str_slice(rem, 0, pos)) <= body->w) best = pos;
                    else break;
                }
                isize nlen = (isize)(next - rem.data);
                if (os_text_width(st, fpx, str_slice(rem, 0, nlen)) <= body->w) last_cp = nlen;
                else break;
                p = next;
            }
            if (best > 0) fit = best;
            else if (last_cp > 0) fit = last_cp;
        }
        Str seg = str_trim(str_slice(rem, 0, fit));
        if (do_draw && c) {
            Rect lr = rect_cut_top(body, lh);
            if (seg.len > 0) draw_text(c, st, fpx, lr.x, lr.y, seg, col);
        }
        lines++;
        rem = str_trim(str_slice(rem, fit, rem.len));
    }
    return lines * lh;
}

static void note_draw_about_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 f18 = ui_font_px(z, ABOUT_TITLE_DP);
    i32 pad = ui_sc(z, ABOUT_PAD_DP, ABOUT_PAD_MIN);
    i32 gap = ui_sc(z, ABOUT_GAP_DP, ABOUT_GAP_MIN);
    i32 sgap = ui_sc(z, ABOUT_SEC_GAP_DP, ABOUT_GAP_MIN);
    i32 btn_h = ui_sc(z, ABOUT_BTN_H_DP, ABOUT_BTN_MIN_H);
    i32 bpad = ui_sc(z, ABOUT_BTN_PAD_DP, ABOUT_BTN_PAD_M);
    i32 hdr_h = note_pop_hdr_height(z);

    i32 pw = note_pop_fit_dim(z, ABOUT_W_DP, ABOUT_MIN_W, c->w - POP_EDGE_PAD);
    Str desc = note_tr(app, STR("A fast editor for plain text, documents, tables, code, and databases."));
    Str hint = note_tr(app, STR("Press F1 anytime for keyboard shortcuts and help."));
    Rect meas = rect_make(0, 0, i32_max(1, pw - 2 - pad * 2), c->h);
    i32 desc_h = note_about_wrap_draw(0, OS_FONT_REGULAR, f13, desc, &meas, th->text, 0);
    i32 hint_h = note_about_wrap_draw(0, OS_FONT_REGULAR, f11, hint, &meas, th->muted_text, 0);
    i32 title_lh = os_font_metrics(OS_FONT_BOLD, f18).line_height;
    i32 ver_lh = os_font_metrics(OS_FONT_REGULAR, f12).line_height;
    i32 want_h = 2 + hdr_h + 1 + pad * 2 + title_lh + 2 + ver_lh + gap + desc_h +
                 gap + hint_h + sgap + 1 + sgap + btn_h;
    i32 ph = i32_min(i32_max(ABOUT_MIN_H, want_h), i32_max(ABOUT_MIN_H, c->h - POP_EDGE_PAD));

    UiFrame puf = {0};
    Rect body = {0};
    if (!note_pop_centered_modal_begin(ui, STR("about_popover"), note_tr(app, STR("About NoteDesk")),
                                       pw, ph, f12, pad, &puf, &body)) {
        return;
    }

    Rect title_r = rect_cut_top(&body, title_lh);
    draw_text(c, OS_FONT_BOLD, f18, title_r.x, title_r.y, STR("NoteDesk"), th->text);
    (void)rect_cut_top(&body, 2);

    Rect ver_r = rect_cut_top(&body, ver_lh);
    Str ver_s = note_tr_fmt1(app, I18N_KEY_ABOUT_VERSION, STR(NOTE_VERSION_STR));
    draw_text(c, OS_FONT_REGULAR, f12, ver_r.x, ver_r.y, ver_s, th->muted_text);
    (void)rect_cut_top(&body, gap);

    (void)note_about_wrap_draw(c, OS_FONT_REGULAR, f13, desc, &body, th->text, 1);
    (void)rect_cut_top(&body, gap);
    (void)note_about_wrap_draw(c, OS_FONT_REGULAR, f11, hint, &body, th->muted_text, 1);

    Rect btn_row = rect_cut_bottom(&body, btn_h);
    (void)rect_cut_bottom(&body, sgap);
    draw_rect_fill(c, rect_cut_bottom(&body, 1), th->bar_border);

    i32 act = note_pop_two_btn_row(&puf, &btn_row, f12, gap, bpad,
                                   note_tr(app, STR("Close")), note_tr(app, STR("Check for Updates")), 1, 1);
    if (act > 0) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    } else if (act < 0) {
        note_app_toggle_popover(app, POP_UPDATER);
        *ui->f.needs_redraw = 1;
    }
    note_surface_end(c);
}

static b32 note_about_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || app->popover != POP_ABOUT || !inp) return 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE || inp->keys[i].key == OS_KEY_RETURN) {
            note_app_close_popover(app, 0);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}
