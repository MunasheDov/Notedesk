#pragma once

/*
 * app/note_setup_pop.h — First-Run Setup Modal & OS Default Apps Registration (Pure C11).
 *
 * Included by app/note_popovers.c after note_pop_centered_modal_begin.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

enum {
    SETUP_MIN_W      = 360,
    SETUP_MIN_H      = 210,
    SETUP_PAD_MIN    = 12,
    SETUP_GAP_MIN    = 6,
    SETUP_CHK_MIN_H  = 22,
    SETUP_BTN_MIN_H  = 24,
    SETUP_BTN_PAD_M  = 10,
    SETUP_WRAP_CAP   = 8,
    SETUP_BTN_GAPS   = 3,
};

static const f32 SETUP_W_DP       = 460.0f;
static const f32 SETUP_PAD_DP     = 16.0f;
static const f32 SETUP_GAP_DP     = 8.0f;
static const f32 SETUP_SEC_GAP_DP = 12.0f;
static const f32 SETUP_CHK_H_DP   = 26.0f;
static const f32 SETUP_BTN_H_DP   = 26.0f;
static const f32 SETUP_BTN_PAD_DP = 12.0f;
static const f32 SETUP_TITLE_DP   = 17.0f;

static const char *const kNoteAssocExts[] = {
    ".txt", ".md", ".log", ".json", ".xml", ".xaml", ".csproj", ".html", ".css",
    ".csv", ".tsv", ".c", ".h", ".cpp", ".py", ".rs", ".js", ".ts", ".go",
    ".gd", ".tscn", ".svg", ".dot", ".obj", ".mtl", ".docx", ".odt", ".rtf",
    ".xlsx", ".ods", ".epub", ".pdf", ".mobi", ".sqlite", ".db", ".ini", ".toml", ".sql",
};

static b32 g_setup_opt_ctx_menu = 1;
static b32 g_setup_opt_file_types = 1;

static void note_setup_pop_on_open(void) {
    g_setup_opt_ctx_menu = 1;
    g_setup_opt_file_types = 1;
}

static b32 note_default_apps_register_ex(NoteApp *app, b32 register_types, b32 add_context_menu) {
    ArenaTemp scratch = scratch_begin(0, 0);
    char *exe = arena_push(scratch.arena, char, PATH_CAP);
    if (!os_get_exe_path(exe, PATH_CAP) || !exe[0]) {
        if (app) note_app_set_status(app, "Could not locate NoteDesk executable");
        scratch_end(scratch);
        return 0;
    }

    u8 *png = 0;
    isize png_len = 0;
    isize ic_cnt = 0;
    const OS_IconImage *icons = note_window_icons(&ic_cnt);
    const OS_IconImage *ic = (icons && ic_cnt > 0) ? &icons[ic_cnt - 1] : 0;
    if (ic && ic->argb && ic->w > 0 && ic->h > 0) {
        if (!os_encode_png(ic->argb, ic->w, ic->h, &png, &png_len)) {
            os_mem_free(png);
            png = 0;
            png_len = 0;
        }
    }

    const char *const *exts = register_types ? kNoteAssocExts : 0;
    isize ext_count = register_types ? countof(kNoteAssocExts) : 0;
    b32 ok = os_register_default_apps("NoteDesk", exe, exts, ext_count,
                                      add_context_menu, png, png_len);
    os_mem_free(png);
    scratch_end(scratch);

    if (app) {
        note_app_set_status(app, note_tr_c(app, ok ? "System setup updated"
                                                   : "Could not register NoteDesk with the system"));
    }
    return ok;
}

b32 note_default_apps_register(NoteApp *app, b32 add_context_menu) {
    return note_default_apps_register_ex(app, 1, add_context_menu);
}

static void note_setup_apply(NoteApp *app, f64 now_sec) {
    if (!app) return;
    if (g_setup_opt_file_types || g_setup_opt_ctx_menu) {
        (void)note_default_apps_register_ex(app, g_setup_opt_file_types, g_setup_opt_ctx_menu);
    } else {
        note_app_set_status(app, note_tr_c(app, "Setup saved"));
    }
    app->first_run_done = 1;
    note_app_mark_config_dirty(app, 1, now_sec);
    note_app_close_popover(app, 0);
    app->focus = FOCUS_EDITOR;
}

static void note_setup_skip(NoteApp *app, f64 now_sec) {
    if (!app) return;
    app->first_run_done = 1;
    note_app_mark_config_dirty(app, 1, now_sec);
    note_app_close_popover(app, 0);
    app->focus = FOCUS_EDITOR;
}

static b32 note_setup_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_FIRST_RUN) return 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if (k == OS_KEY_ESCAPE) {
            note_setup_skip(app, now_sec);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_RETURN) {
            note_setup_apply(app, now_sec);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}

static void note_draw_first_run_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 f17 = ui_font_px(z, SETUP_TITLE_DP);
    i32 pad = ui_sc(z, SETUP_PAD_DP, SETUP_PAD_MIN);
    i32 gap = ui_sc(z, SETUP_GAP_DP, SETUP_GAP_MIN);
    i32 sgap = ui_sc(z, SETUP_SEC_GAP_DP, SETUP_GAP_MIN);
    i32 chk_h = ui_sc(z, SETUP_CHK_H_DP, SETUP_CHK_MIN_H);
    i32 btn_h = ui_sc(z, SETUP_BTN_H_DP, SETUP_BTN_MIN_H);
    i32 bpad = ui_sc(z, SETUP_BTN_PAD_DP, SETUP_BTN_PAD_M);
    i32 hdr_h = note_pop_hdr_height(z);

    Str lbl_apply = note_tr(app, STR("Apply Setup"));
    Str lbl_skip = note_tr(app, STR("Skip for Now"));
    Str lbl_sys = note_tr(app, STR("Open System Default Apps\xE2\x80\xA6"));
    i32 w_apply = os_text_width(OS_FONT_BOLD, f12, lbl_apply) + bpad * 2;
    i32 w_skip = os_text_width(OS_FONT_REGULAR, f12, lbl_skip) + bpad * 2;
    i32 w_sys = os_text_width(OS_FONT_REGULAR, f12, lbl_sys) + bpad * 2;
    i32 min_btn_row_w = w_sys + w_skip + w_apply + gap * SETUP_BTN_GAPS;

    i32 base_w = ui_sc(z, SETUP_W_DP, SETUP_MIN_W);
    i32 need_w = i32_max(base_w, min_btn_row_w + pad * 2 + 2);
    i32 pw = i32_min(need_w, i32_max(SETUP_MIN_W, c->w - POP_EDGE_PAD));

    Str intro = note_tr(app, STR("Choose how NoteDesk integrates with your system. You can change these options anytime in Settings."));
    Rect meas = rect_make(0, 0, i32_max(1, pw - 2 - pad * 2), c->h);
    i32 intro_h = note_about_wrap_draw(0, OS_FONT_REGULAR, f13, intro, &meas, th->muted_text, 0);
    i32 title_lh = os_font_metrics(OS_FONT_BOLD, f17).line_height;
    i32 want_h = 2 + hdr_h + 1 + pad * 2 + title_lh + gap + intro_h + sgap +
                 chk_h + gap + chk_h + sgap + 1 + sgap + btn_h;
    i32 ph = i32_min(i32_max(SETUP_MIN_H, want_h), i32_max(SETUP_MIN_H, c->h - POP_EDGE_PAD));

    UiFrame puf = {0};
    Rect body = {0};
    if (!note_pop_centered_modal_begin(ui, STR("first_run_popover"), note_tr(app, STR("Welcome to NoteDesk")),
                                       pw, ph, f12, pad, &puf, &body)) {
        return;
    }

    Rect title_r = rect_cut_top(&body, title_lh);
    draw_text(c, OS_FONT_BOLD, f17, title_r.x, title_r.y, note_tr(app, STR("Set up NoteDesk")), th->text);
    (void)rect_cut_top(&body, gap);

    (void)note_about_wrap_draw(c, OS_FONT_REGULAR, f13, intro, &body, th->muted_text, 1);
    (void)rect_cut_top(&body, sgap);

    Rect chk1_r = rect_cut_top(&body, chk_h);
    if (ui_checkbox(&puf, chk1_r, note_tr(app, STR("Add \"Edit with NoteDesk\" to the right-click menu")),
                    f12, g_setup_opt_ctx_menu)) {
        g_setup_opt_ctx_menu = !g_setup_opt_ctx_menu;
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_top(&body, gap);

    Rect chk2_r = rect_cut_top(&body, chk_h);
    if (ui_checkbox(&puf, chk2_r, note_tr(app, STR("Register supported file types with the system")),
                    f12, g_setup_opt_file_types)) {
        g_setup_opt_file_types = !g_setup_opt_file_types;
        *ui->f.needs_redraw = 1;
    }

    Rect btn_row = rect_cut_bottom(&body, btn_h);
    (void)rect_cut_bottom(&body, sgap);
    draw_rect_fill(c, rect_cut_bottom(&body, 1), th->bar_border);

    Rect r_apply = rect_cut_right(&btn_row, w_apply);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_skip = rect_cut_right(&btn_row, w_skip);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_sys = rect_cut_left(&btn_row, i32_min(w_sys, btn_row.w));

    if (r_sys.w > 0 && ui_button(&puf, r_sys, lbl_sys, f12, 1, 0, 0, 0).clicked) {
        os_open_default_apps_ui();
        note_app_set_status(app, "Opened system Default Apps");
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&puf, r_skip, lbl_skip, f12, 1, 0, 0, 0).clicked) {
        note_setup_skip(app, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&puf, r_apply, lbl_apply, f12, 1, 1, 1, 0).clicked) {
        note_setup_apply(app, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    note_surface_end(c);
}
