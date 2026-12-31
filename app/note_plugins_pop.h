#pragma once

/*
 * app/note_plugins_pop.h — Plugins & Diagnostics Modal Popover (POP_PLUGINS, Pure C11).
 *
 * Included by app/note_popovers.c. Uses note_pop_centered_modal_begin, ui_button,
 * ui_scrollbar, and public note_plugins_* APIs from app/note_ui.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

enum {
    PLGPOP_MIN_W          = 460,
    PLGPOP_MIN_H          = 320,
    PLGPOP_PAD_MIN        = 8,
    PLGPOP_GAP_MIN        = 5,
    PLGPOP_ROW_MIN_H      = 26,
    PLGPOP_ERR_MIN_H      = 22,
    PLGPOP_BTN_MIN_H      = 20,
    PLGPOP_HDR_MIN_H      = 22,
    PLGPOP_SB_MIN_W       = 8,
    PLGPOP_BADGE_PAD_X    = 5,
    PLGPOP_BADGE_MIN_H    = 16,
    PLGPOP_BTN_PAD_MIN    = 7,
    PLGPOP_LIST_BUF_CAP   = 16384,
    PLGPOP_ERR_BUF_CAP    = 32768,
    PLGPOP_MAX_PLUGINS    = 32,
    PLGPOP_MAX_ERRORS     = 64,
    PLGPOP_BADGE_BG_A     = 42,
    PLGPOP_ALT_ROW_A      = 14,
    PLGPOP_SPLIT_NUM      = 54,
    PLGPOP_SPLIT_DEN      = 100,
    PLGPOP_MIN_ERR_LIST_H = 60,
    PLGPOP_MIN_PLG_LIST_H = 72,
    PLGPOP_MSG_HDR_PAD    = 6,
};

static const f32 PLGPOP_W_DP        = 640.0f;
static const f32 PLGPOP_H_DP        = 480.0f;
static const f32 PLGPOP_PAD_DP      = 10.0f;
static const f32 PLGPOP_GAP_DP      = 6.0f;
static const f32 PLGPOP_ROW_H_DP    = 30.0f;
static const f32 PLGPOP_ERR_H_DP    = 24.0f;
static const f32 PLGPOP_BTN_H_DP    = 22.0f;
static const f32 PLGPOP_HDR_H_DP    = 24.0f;
static const f32 PLGPOP_SB_W_DP     = 8.0f;
static const f32 PLGPOP_BTN_PAD_DP  = 8.0f;

static ScrollState g_note_plugins_err_scroll;

typedef struct {
    Str name;
    Str runtime;
    Str state;
    b32 enabled;
    i64 traps;
    i64 calls;
} NotePlgPopRow;

typedef struct {
    Str seq;
    Str plugin;
    Str runtime;
    Str phase;
    Str code;
    Str msg;
} NotePlgErrRow;

static b32 note_plugins_pop_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_PLUGINS) return 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            app->focus = FOCUS_EDITOR;
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}

static Str plgpop_kv_val(Str line, Str key_eq) {
    isize pos = str_find(line, key_eq);
    if (pos < 0) return STR_EMPTY;
    isize start = pos + key_eq.len;
    if (start >= line.len) return STR_EMPTY;
    if (line.data[start] == '"') {
        start++;
        isize p = start;
        while (p < line.len) {
            if (line.data[p] == '\\' && p + 1 < line.len) {
                p += 2;
                continue;
            }
            if (line.data[p] == '"') break;
            p++;
        }
        return str_slice(line, start, p);
    }
    isize end = start;
    while (end < line.len && !ascii_is_space(line.data[end])) end++;
    return str_slice(line, start, end);
}

static i32 plgpop_parse_plugins(Str raw, NotePlgPopRow *rows, i32 max_rows) {
    i32 n = 0;
    Str rem = raw;
    while (rem.len > 0 && n < max_rows) {
        Cut lc = str_cut(rem, '\n');
        Str ln = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (!str_starts_with(ln, STR("PLUGIN "))) continue;
        NotePlgPopRow *r = &rows[n];
        mem_zero(r, sizeof(*r));
        r->name = plgpop_kv_val(ln, STR("name="));
        r->runtime = plgpop_kv_val(ln, STR("runtime="));
        r->state = plgpop_kv_val(ln, STR("state="));
        Str en_s = plgpop_kv_val(ln, STR("enabled="));
        r->enabled = (en_s.len > 0 && en_s.data[0] == '1') ? 1 : 0;
        (void)str_parse_i64(plgpop_kv_val(ln, STR("traps=")), &r->traps);
        (void)str_parse_i64(plgpop_kv_val(ln, STR("calls=")), &r->calls);
        if (r->name.len > 0) n++;
    }
    return n;
}

static i32 plgpop_parse_errors(Str raw, NotePlgErrRow *rows, i32 max_rows) {
    i32 n = 0;
    Str rem = raw;
    while (rem.len > 0 && n < max_rows) {
        Cut lc = str_cut(rem, '\n');
        Str ln = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (!str_starts_with(ln, STR("ERROR "))) continue;
        NotePlgErrRow *r = &rows[n];
        mem_zero(r, sizeof(*r));
        Cut c1 = str_cut(str_slice(ln, PLGPOP_MSG_HDR_PAD, ln.len), ' ');
        r->seq = str_trim(c1.head);
        r->plugin = plgpop_kv_val(ln, STR("plugin="));
        r->runtime = plgpop_kv_val(ln, STR("runtime="));
        r->phase = plgpop_kv_val(ln, STR("phase="));
        r->code = plgpop_kv_val(ln, STR("code="));
        r->msg = plgpop_kv_val(ln, STR("msg="));
        n++;
    }
    return n;
}

static void plgpop_draw_badge(SwCanvas *c, Rect *io_row, Str text, i32 fpx,
                              Color fg, Color bg_tint, i32 gap) {
    OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, fpx);
    i32 tw = os_text_width(OS_FONT_BOLD, fpx, text);
    i32 bw = tw + PLGPOP_BADGE_PAD_X * 2;
    i32 bh = i32_max(PLGPOP_BADGE_MIN_H, fm.line_height + 2);
    if (io_row->w < bw) return;
    Rect slot = rect_cut_left(io_row, bw);
    Rect pill = rect_center_y(slot, bh);
    Color fill = rgba(bg_tint.r, bg_tint.g, bg_tint.b, PLGPOP_BADGE_BG_A);
    draw_rect_fill(c, pill, fill);
    draw_rect_outline(c, pill, fg, 1);
    draw_text(c, OS_FONT_BOLD, fpx, pill.x + PLGPOP_BADGE_PAD_X,
              pill.y + (pill.h - fm.line_height) / 2, text, fg);
    (void)rect_cut_left(io_row, gap);
}

static b32 plgpop_row_btn(const UiFrame *f, Rect *io_row, Str lbl, i32 fpx,
                          i32 btn_h, i32 bpad, i32 gap, b32 accent) {
    i32 bw = os_text_width(OS_FONT_REGULAR, fpx, lbl) + bpad * 2;
    if (io_row->w < bw + gap) return 0;
    Rect slot = rect_cut_right(io_row, bw);
    (void)rect_cut_right(io_row, gap);
    Rect br = rect_center_y(slot, btn_h);
    return ui_button(f, br, lbl, fpx, 1, 0, accent, 0).clicked;
}

static void plgpop_draw_plugin_row(NoteUi *ui, const UiFrame *list_f, Rect rr,
                                   const NotePlgPopRow *r, i32 idx, i32 f11, i32 f12,
                                   i32 btn_h, i32 bpad, i32 gap) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    if ((idx & 1) != 0) {
        draw_rect_fill(c, rr, rgba(th->text.r, th->text.g, th->text.b, PLGPOP_ALT_ROW_A));
    }
    draw_rect_fill(c, rect_get_bottom(rr, 1), th->bar_border);

    Rect cur = rect_pad_xy(rr, gap, 0);
    b32 is_quar = str_eq_nocase(r->state, STR("quarantined"));
    b32 is_err = str_eq_nocase(r->state, STR("error"));
    b32 is_dis = str_eq_nocase(r->state, STR("disabled"));

    if (plgpop_row_btn(list_f, &cur, r->enabled ? STR("Disable") : STR("Enable"),
                       f11, btn_h, bpad, gap, !r->enabled)) {
        (void)note_plugins_set_enabled(app, r->name, !r->enabled);
        *ui->f.needs_redraw = 1;
    }
    if (plgpop_row_btn(list_f, &cur, STR("Reload"), f11, btn_h, bpad, gap, 0)) {
        (void)note_plugins_reload_one(app, r->name);
        *ui->f.needs_redraw = 1;
    }
    if (is_quar && plgpop_row_btn(list_f, &cur, STR("Unquarantine"), f11, btn_h, bpad, gap, 1)) {
        (void)note_plugins_unquarantine(app, r->name);
        *ui->f.needs_redraw = 1;
    }

    Str rt_lbl = STR("[WASM]");
    Color rt_col = th->accent_bg;
    if (str_eq_nocase(r->runtime, STR("native"))) {
        rt_lbl = STR("[NATIVE]");
        rt_col = th->muted_text;
    } else if (str_eq_nocase(r->runtime, STR("c-auto"))) {
        rt_lbl = STR("[C-AUTO]");
        rt_col = th->success_fg;
    }
    plgpop_draw_badge(c, &cur, rt_lbl, f11, rt_col, rt_col, gap);

    Str st_lbl = is_quar ? STR("QUARANTINED")
               : (is_err ? STR("ERROR") : (is_dis ? STR("DISABLED") : STR("OK")));
    Color st_col = (is_quar || is_err) ? th->danger_fg
                 : (is_dis ? th->muted_text : th->success_fg);
    plgpop_draw_badge(c, &cur, st_lbl, f11, st_col, st_col, gap);

    if (cur.w > 0) {
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
        Str fit_nm = note_pop_ellipsize(&app->frame, OS_FONT_BOLD, f12, r->name, cur.w);
        draw_text(c, OS_FONT_BOLD, f12, cur.x, cur.y + (cur.h - fm12.line_height) / 2,
                  fit_nm, is_dis ? th->muted_text : th->text);
    }
}

static void plgpop_open_dir(NoteApp *app) {
    if (!app || !app->config_dir[0]) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *dir = arena_push(sc.arena, char, PATH_CAP);
    const char *sep = cstr_find_last_char(app->config_dir, '\\') ? "\\" : "/";
    cstr_fmt(dir, PATH_CAP, "%s%splugins", app->config_dir, sep);
    os_fs_mkdir_p(dir);
    os_open_folder(dir);
    scratch_end(sc);
}

static void note_draw_plugins_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    i32 f11 = pf.f11;
    i32 f12 = pf.f12;
    i32 pad = ui_sc(z, PLGPOP_PAD_DP, PLGPOP_PAD_MIN);
    i32 gap = ui_sc(z, PLGPOP_GAP_DP, PLGPOP_GAP_MIN);
    i32 row_h = ui_sc(z, PLGPOP_ROW_H_DP, PLGPOP_ROW_MIN_H);
    i32 err_h = ui_sc(z, PLGPOP_ERR_H_DP, PLGPOP_ERR_MIN_H);
    i32 btn_h = ui_sc(z, PLGPOP_BTN_H_DP, PLGPOP_BTN_MIN_H);
    i32 hdr_h = ui_sc(z, PLGPOP_HDR_H_DP, PLGPOP_HDR_MIN_H);
    i32 sb_w = ui_sc(z, PLGPOP_SB_W_DP, PLGPOP_SB_MIN_W);
    i32 bpad = ui_sc(z, PLGPOP_BTN_PAD_DP, PLGPOP_BTN_PAD_MIN);

    i32 pw = note_pop_fit_dim(z, PLGPOP_W_DP, PLGPOP_MIN_W, c->w - POP_EDGE_PAD);
    i32 ph = note_pop_fit_dim(z, PLGPOP_H_DP, PLGPOP_MIN_H, c->h - POP_EDGE_PAD);
    i32 p_cnt = note_plugins_count(app);
    i32 e_cnt = note_plugins_error_count(app);
    Str title = str_fmt(&app->frame, "Plugins & Diagnostics (%d loaded, %d errors)", p_cnt, e_cnt);

    UiFrame puf = {0};
    Rect body = {0};
    if (!note_pop_centered_modal_begin(ui, STR("plugins_popover"), title, pw, ph, f12, pad, &puf, &body)) {
        return;
    }

    char *list_mem = arena_push_raw(&app->frame, char, PLGPOP_LIST_BUF_CAP);
    StrBuf list_sb = sb_from_buf(list_mem, PLGPOP_LIST_BUF_CAP);
    note_plugins_format_list(app, &list_sb);
    NotePlgPopRow *prows = arena_push(&app->frame, NotePlgPopRow, PLGPOP_MAX_PLUGINS);
    i32 p_n = plgpop_parse_plugins(str_make(list_sb.buf, list_sb.len), prows, PLGPOP_MAX_PLUGINS);

    char *err_mem = arena_push_raw(&app->frame, char, PLGPOP_ERR_BUF_CAP);
    StrBuf err_sb = sb_from_buf(err_mem, PLGPOP_ERR_BUF_CAP);
    note_plugins_format_errors(app, &err_sb);
    NotePlgErrRow *erows = arena_push(&app->frame, NotePlgErrRow, PLGPOP_MAX_ERRORS);
    i32 e_n = plgpop_parse_errors(str_make(err_sb.buf, err_sb.len), erows, PLGPOP_MAX_ERRORS);

    /* Top action bar */
    Rect top_bar = rect_cut_top(&body, hdr_h);
    (void)rect_cut_top(&body, gap);
    if (plgpop_row_btn(&puf, &top_bar, STR("Open Folder"), f11, btn_h, bpad, gap, 0)) {
        plgpop_open_dir(app);
    }
    if (plgpop_row_btn(&puf, &top_bar, STR("Rescan"), f11, btn_h, bpad, gap, 1)) {
        (void)note_plugins_poll_reload(app, ui->now_sec);
        note_app_set_status(app, "Rescanned plugins directory");
        *ui->f.needs_redraw = 1;
    }
    draw_text(c, OS_FONT_BOLD, f12, top_bar.x, top_bar.y + (top_bar.h - pf.fm12.line_height) / 2,
              STR("Installed Plugins"), th->text);

    i32 plg_h = i32_max(PLGPOP_MIN_PLG_LIST_H, (body.h * PLGPOP_SPLIT_NUM) / PLGPOP_SPLIT_DEN);
    i32 max_plg_h = i32_max(PLGPOP_MIN_PLG_LIST_H, body.h - hdr_h - gap * 2 - PLGPOP_MIN_ERR_LIST_H);
    if (plg_h > max_plg_h) plg_h = max_plg_h;

    Rect plg_box = rect_cut_top(&body, plg_h);
    draw_rect_fill(c, plg_box, th->input_bg);
    draw_rect_outline(c, plg_box, th->bar_border, 1);
    Rect plg_in = rect_pad(plg_box, 1);

    if (p_n <= 0) {
        Str empty_s = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11,
                                         STR("No plugins found. Drop .wasm, .so/.dll, or .c files into plugins/"),
                                         i32_max(1, plg_in.w - pad * 2));
        draw_text(c, OS_FONT_REGULAR, f11, plg_in.x + pad, plg_in.y + pad, empty_s, th->muted_text);
    } else {
        f32 ptot_h = (f32)(p_n * row_h);
        Rect psb = {0};
        b32 pneed = 0;
        UiFrame plist_f = {0};
        if (note_pop_begin_scroll_list(ui, &puf, &plg_in, ptot_h, sb_w, puf.allow_input,
                                       &app->plugins_scroll, &psb, &pneed, &plist_f)) {
            canvas_push_clip(c, plg_in);
            Rect rem = rect_make(plg_in.x, plg_in.y - (i32)app->plugins_scroll.cur_y,
                                 plg_in.w, (i32)ptot_h);
            for (i32 i = 0; i < p_n; ++i) {
                Rect rr = rect_cut_top(&rem, row_h);
                if (rr.y + rr.h < plg_in.y || rr.y > plg_in.y + plg_in.h) continue;
                plgpop_draw_plugin_row(ui, &plist_f, rr, &prows[i], i, f11, f12, btn_h, bpad, gap);
            }
            canvas_pop_clip(c);
            if (pneed) ui_scrollbar(&puf, psb, ptot_h, (f32)plg_in.h, &app->plugins_scroll);
        }
    }

    (void)rect_cut_top(&body, gap);
    Rect err_bar = rect_cut_top(&body, hdr_h);
    (void)rect_cut_top(&body, gap);
    if (plgpop_row_btn(&puf, &err_bar, STR("Clear"), f11, btn_h, bpad, gap, 0)) {
        note_plugins_clear_errors(app);
        mem_zero(&g_note_plugins_err_scroll, sizeof(g_note_plugins_err_scroll));
        *ui->f.needs_redraw = 1;
    }
    if (plgpop_row_btn(&puf, &err_bar, STR("Copy Log"), f11, btn_h, bpad, gap, 0)) {
        os_clipboard_set(str_make(err_sb.buf, err_sb.len));
        note_app_set_status(app, "Copied plugin error log to clipboard");
        *ui->f.needs_redraw = 1;
    }
    Str err_hdr = str_fmt(&app->frame, "Error Log (%d)", e_n);
    draw_text(c, OS_FONT_BOLD, f12, err_bar.x, err_bar.y + (err_bar.h - pf.fm12.line_height) / 2,
              err_hdr, (e_n > 0) ? th->danger_fg : th->text);

    Rect err_box = body;
    draw_rect_fill(c, err_box, th->input_bg);
    draw_rect_outline(c, err_box, th->bar_border, 1);
    Rect err_in = rect_pad(err_box, 1);

    if (e_n <= 0) {
        draw_text(c, OS_FONT_REGULAR, f11, err_in.x + pad, err_in.y + pad,
                  STR("No plugin errors recorded."), th->muted_text);
    } else {
        f32 etot_h = (f32)(e_n * err_h);
        Rect esb = {0};
        b32 eneed = 0;
        UiFrame elist_f = {0};
        if (note_pop_begin_scroll_list(ui, &puf, &err_in, etot_h, sb_w, puf.allow_input,
                                       &g_note_plugins_err_scroll, &esb, &eneed, &elist_f)) {
            canvas_push_clip(c, err_in);
            Rect rem = rect_make(err_in.x, err_in.y - (i32)g_note_plugins_err_scroll.cur_y,
                                 err_in.w, (i32)etot_h);
            for (i32 i = 0; i < e_n; ++i) {
                Rect rr = rect_cut_top(&rem, err_h);
                if (rr.y + rr.h < err_in.y || rr.y > err_in.y + err_in.h) continue;
                const NotePlgErrRow *er = &erows[i];
                if ((i & 1) != 0) {
                    draw_rect_fill(c, rr, rgba(th->text.r, th->text.g, th->text.b, PLGPOP_ALT_ROW_A));
                }
                Str tag = str_fmt(&app->frame, "#%.*s [%.*s/%.*s] ",
                                  (i32)er->seq.len, er->seq.cdata,
                                  (i32)er->plugin.len, er->plugin.cdata,
                                  (i32)er->phase.len, er->phase.cdata);
                i32 tw = os_text_width(OS_FONT_BOLD, f11, tag);
                i32 ty = rr.y + (rr.h - pf.fm11.line_height) / 2;
                draw_text(c, OS_FONT_BOLD, f11, rr.x + gap, ty, tag, th->danger_fg);
                i32 msg_w = i32_max(1, rr.w - gap * 2 - tw);
                Str fit_m = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11, er->msg, msg_w);
                draw_text(c, OS_FONT_REGULAR, f11, rr.x + gap + tw, ty, fit_m, th->text);
            }
            canvas_pop_clip(c);
            if (eneed) ui_scrollbar(&puf, esb, etot_h, (f32)err_in.h, &g_note_plugins_err_scroll);
        }
    }

    note_surface_end(c);
}
