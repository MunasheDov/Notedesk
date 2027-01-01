#pragma once

/*
 * app/verify_ui_w15.h — Headless UI Verifier Scenarios for Waves 15-17 (Pure C11).
 * Included by app/verify_ui.c after app/verify_ui_extra.h.
 * Zero libc/POSIX headers, kit scalar types only, Win64 small-stack safe.
 */

static const char *const kW15ScenNames[] = {
    "w15_about_and_first_run",
    "w15_export_popover",
    "w15_settings_diagnostics",
    "w15_sqlite_console_eval",
    "w16_minimap_and_dir_browser",
    "w17_bin_inspector",
    "w17_visual_previews",
    "w17_log_table",
    "sheet_help_and_formulas",
    "floating_help_drag_resize_nonmodal",
    "word_vector_icons_and_no_ln",
    "true_wysiwyg_md_table_and_html_links",
    "sqlite_ac_and_blob_ui",
};

static i32 vui_w15_hover_widget(VuiSession *s, const char *name, Str label, f64 dwell_sec) {
    i32 bx = 0;
    i32 by = 0;
    if (!ui_verify_find_widget(s->verify, label, &bx, &by, 0)) {
        vui_printf(1, "ASSERT_FAIL %s could not locate hover widget '%.*s'\n",
                   name, (i32)label.len, label.cdata);
        return 1;
    }
    s->inp.mouse_x = bx;
    s->inp.mouse_y = by;
    i32 viols = vui_step_frame(s, name);
    if (dwell_sec > 0.0) {
        s->now_sec += dwell_sec;
        viols += vui_step_frame(s, name);
    }
    return viols;
}

static i32 vui_w15_step_light_dark(VuiSession *s, const char *name) {
    i32 viols = 0;
    s->app->theme_id = THEME_LIGHT;
    viols += vui_step_frame(s, name);
    s->app->theme_id = THEME_DARK;
    viols += vui_step_frame(s, name);
    return viols;
}

static b32 vui_w15_find_node(const VuiSession *s, UiWidgetType wt, Str id_sub,
                             const Rect *in_bounds, Rect *out_r) {
    if (!s || !s->verify) return 0;
    for (i32 i = s->verify->node_count; i >= 1; --i) {
        const UiWidgetNode *nd = &s->verify->nodes[i];
        if (nd->type_id != wt || nd->clipped_rect.w <= 0 || nd->clipped_rect.h <= 0) continue;
        if (id_sub.len > 0 && !str_contains_nocase(str_from_cstr(nd->id), id_sub)) continue;
        if (in_bounds) {
            i32 cx = nd->clipped_rect.x + nd->clipped_rect.w / 2;
            i32 cy = nd->clipped_rect.y + nd->clipped_rect.h / 2;
            if (cx < in_bounds->x || cx >= in_bounds->x + in_bounds->w ||
                cy < in_bounds->y || cy >= in_bounds->y + in_bounds->h) continue;
        }
        if (out_r) {
            *out_r = rect_make(nd->clipped_rect.x, nd->clipped_rect.y,
                               nd->clipped_rect.w, nd->clipped_rect.h);
        }
        return 1;
    }
    return 0;
}

static i32 vui_w15_open_pop_check(VuiSession *s, const char *name, NotePopoverKind pop,
                                  Str id_sub, const char *tag) {
    note_app_toggle_popover(s->app, pop);
    i32 viols = vui_step_frame(s, name);
    if (s->app->popover != pop || !vui_has_widget_node(s, NOTE_WT_POPOVER, id_sub)) {
        vui_printf(1, "ASSERT_FAIL %s %s did not open\n", name, tag);
        viols++;
    }
    return viols;
}

/* ---- 1. w15_about_and_first_run ---- */

static i32 vui_scen_w15_about_and_first_run(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    /* POP_ABOUT modal + button hovers + Light/Dark + Close */
    viols += vui_w15_open_pop_check(s, name, POP_ABOUT, STR("about_popover"), "POP_ABOUT");
    viols += vui_w15_hover_widget(s, name, STR("Check for Updates"), 0.0);
    viols += vui_w15_hover_widget(s, name, STR("Close"), 0.0);
    viols += vui_w15_step_light_dark(s, name);
    viols += vui_click_widget(s, name, STR("Close"));
    if (app->popover != POP_NONE) {
        vui_printf(1, "ASSERT_FAIL %s POP_ABOUT did not close\n", name);
        viols++;
    }

    /* POP_FIRST_RUN modal + checkbox toggles + button hovers + Skip for Now */
    viols += vui_w15_open_pop_check(s, name, POP_FIRST_RUN, STR("first_run_popover"), "POP_FIRST_RUN");
    viols += vui_click_widget(s, name, STR("Edit with NoteDesk"));
    viols += vui_click_widget(s, name, STR("Register supported"));
    viols += vui_click_widget(s, name, STR("Edit with NoteDesk"));
    viols += vui_w15_hover_widget(s, name, STR("Apply Setup"), 0.0);
    viols += vui_w15_hover_widget(s, name, STR("Open System Default Apps"), 0.0);
    viols += vui_w15_hover_widget(s, name, STR("Skip for Now"), 0.0);
    viols += vui_w15_step_light_dark(s, name);
    viols += vui_click_widget(s, name, STR("Skip for Now"));
    if (app->popover != POP_NONE || !app->first_run_done) {
        vui_printf(1, "ASSERT_FAIL %s POP_FIRST_RUN skip did not finalize\n", name);
        viols++;
    }
    return viols;
}

/* ---- 2. w15_export_popover ---- */

static i32 vui_scen_w15_export_popover(VuiSession *s, const char *name) {
    static const char kDocMd[] =
        "# Quarterly Proposal\n\n"
        "Summary with **bold**, *italic*, [Reference](https://example.invalid), and ![Chart](chart.png).\n\n"
        "| Region | Revenue |\n| --- | --- |\n| North | 120 |\n";
    static const char kSheetCsv[] =
        "Item,Qty,Price,Total\n"
        "Widget,4,12.50,=B2*C2\n"
        "Gadget,2,35.00,=B3*C3\n";

    i32 viols = 0;
    NoteApp *app = s->app;

    /* Document mode export popover + hover compatibility tooltips */
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/proposal.md",
                                     "proposal.md", SYN_LANG_MARKDOWN, 0, STR(kDocMd));
    if (!tab) return 1;
    tab->doc_mode = NOTE_MODE_DOCUMENT;
    viols += vui_step_frame(s, name);
    viols += vui_w15_open_pop_check(s, name, POP_EXPORT, STR("export_popover"), "POP_EXPORT(doc)");
    viols += vui_w15_hover_widget(s, name, STR("PDF Document"), 0.42);
    if (!app->hover_tooltip.visible_now) {
        vui_printf(1, "ASSERT_FAIL %s PDF compatibility tooltip did not appear\n", name);
        viols++;
    }
    viols += vui_w15_hover_widget(s, name, STR("Word Document"), 0.42);
    viols += vui_w15_hover_widget(s, name, STR("Plain Text"), 0.42);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) viols++;

    /* Spreadsheet mode export popover + hover compatibility tooltips */
    NoteTab *stab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/budget.csv",
                                      "budget.csv", SYN_LANG_CSV, 1, STR(kSheetCsv));
    if (!stab) return viols + 1;
    stab->doc_mode = NOTE_MODE_SPREADSHEET;
    (void)note_tab_set_view(app, stab, VIEW_TABLE);
    viols += vui_step_frame(s, name);
    viols += vui_w15_open_pop_check(s, name, POP_EXPORT, STR("export_popover"), "POP_EXPORT(sheet)");
    viols += vui_w15_hover_widget(s, name, STR("CSV Spreadsheet"), 0.42);
    if (!app->hover_tooltip.visible_now) {
        vui_printf(1, "ASSERT_FAIL %s CSV compatibility tooltip did not appear\n", name);
        viols++;
    }
    viols += vui_w15_hover_widget(s, name, STR("Excel Workbook"), 0.42);
    viols += vui_w15_hover_widget(s, name, STR("Plain Text"), 0.42);
    viols += vui_w15_step_light_dark(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) viols++;
    return viols;
}

/* ---- 3. w15_settings_diagnostics ---- */

static i32 vui_scen_w15_settings_diagnostics(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    note_app_toggle_popover(app, POP_SETTINGS);
    app->settings_show_diag = 1;
    viols += vui_step_frame(s, name);
    if (app->popover != POP_SETTINGS || !app->settings_show_diag) {
        vui_printf(1, "ASSERT_FAIL %s POP_SETTINGS diagnostics did not open\n", name);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);

    /* Cross-link jump highlight to "word_wrap" */
    app->settings_show_diag = 0;
    cstr_copy_cstr(app->settings_jump_key, (isize)sizeof(app->settings_jump_key), "word_wrap");
    viols += vui_step_frame(s, name);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_SETTINGS || app->settings_show_diag ||
        !cstr_eq(app->settings_jump_key, "word_wrap")) {
        vui_printf(1, "ASSERT_FAIL %s POP_SETTINGS word_wrap jump state mismatch\n", name);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);

    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE) viols++;
    return viols;
}

/* ---- 4. w15_sqlite_console_eval ---- */

static b32 vui_w15_region_has_color_tint(const VuiSession *s, Rect r, Color want) {
    if (!s || !s->fb || r.w <= 0 || r.h <= 0) return 0;
    i32 x0 = i32_clamp(0, r.x, s->w);
    i32 y0 = i32_clamp(0, r.y, s->h);
    i32 x1 = i32_clamp(x0, r.x + r.w, s->w);
    i32 y1 = i32_clamp(y0, r.y + r.h, s->h);
    i32 hits = 0;
    for (i32 y = y0; y < y1; ++y) {
        const u32 *row = s->fb + (isize)y * (isize)s->w;
        for (i32 x = x0; x < x1; ++x) {
            u32 px = row[x];
            i32 dr = i32_abs((i32)((px >> 16) & 0xFFu) - (i32)want.r);
            i32 dg = i32_abs((i32)((px >> 8) & 0xFFu) - (i32)want.g);
            i32 db = i32_abs((i32)(px & 0xFFu) - (i32)want.b);
            if (dr + dg + db < 48) {
                hits++;
                if (hits >= 4) return 1;
            }
        }
    }
    return 0;
}

static i32 vui_scen_w15_sqlite_console_eval(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    ArenaTemp sc = scratch_begin(0, 0);
    char *db_path = arena_push(sc.arena, char, PATH_CAP);
    os_fs_mkdir_p(app->config_dir);
    cstr_fmt(db_path, PATH_CAP, "%s/w15_eval.sqlite", app->config_dir);
    if (!vui_write_minimal_sqlite_db(db_path)) {
        vui_printf(1, "ASSERT_FAIL %s could not write temp sqlite db\n", name);
        scratch_end(sc);
        return viols + 1;
    }

    i32 si = note_app_open_path_ex(app, db_path, 0, 0);
    viols += vui_step_frame(s, name);
    NoteTab *sq_tab = (si >= 0 && si < app->tab_count) ? &app->tabs[si] : 0;
    if (!sq_tab || sq_tab->view_id != VIEW_SQLITE) {
        vui_printf(1, "ASSERT_FAIL %s VIEW_SQLITE did not open\n", name);
        viols++;
    }

    /* Open SQL Console via toolbar btn:SQL */
    Rect top_half = rect_make(0, 0, s->w, s->h / 2);
    Rect sql_btn = {0};
    if (!vui_w15_find_node(s, UI_WT_BUTTON, STR("btn:SQL"), &top_half, &sql_btn)) {
        vui_printf(1, "ASSERT_FAIL %s missing SQL console toggle button\n", name);
        viols++;
    } else {
        viols += vui_click(s, name, sql_btn.x + sql_btn.w / 2, sql_btn.y + sql_btn.h / 2, OS_MBTN_LEFT);
    }

    Rect sql_r = {0};
    if (!vui_w15_find_node(s, NOTE_WT_DOCK_PANEL, STR("sqlite_sql"), 0, &sql_r)) {
        vui_printf(1, "ASSERT_FAIL %s sqlite_sql panel missing\n", name);
        viols++;
    } else {
        Rect tb_r = {0};
        if (!vui_w15_find_node(s, UI_WT_TEXTBOX, STR_EMPTY, &sql_r, &tb_r)) {
            vui_printf(1, "ASSERT_FAIL %s SQL input textbox missing\n", name);
            viols++;
        } else {
            if (tb_r.h < 20 || tb_r.h > 40) {
                vui_printf(1, "ASSERT_FAIL %s SQL input height %d out of range [20..40]\n", name, tb_r.h);
                viols++;
            }
            /* Focus SQL input, type "1 + 2 * 3", advance past 0.12s debounce */
            viols += vui_click(s, name, tb_r.x + 16, tb_r.y + tb_r.h / 2, OS_MBTN_LEFT);
            viols += vui_send_text(s, name, STR("1 + 2 * 3"));
            s->now_sec += 0.25;
            viols += vui_step_frame(s, name);
            viols += vui_step_frame(s, name);

            Rect prev_r = rect_make(sql_r.x, tb_r.y + tb_r.h,
                                    sql_r.w, i32_max(0, sql_r.y + sql_r.h - (tb_r.y + tb_r.h)));
            const ThemePalette *th = note_app_theme(app);
            if (prev_r.h < 20 || !vui_w15_region_has_color_tint(s, prev_r, th->success_fg)) {
                vui_printf(1, "ASSERT_FAIL %s live '= 7' scalar preview strip not rendered\n", name);
                viols++;
            }
            viols += vui_w15_step_light_dark(s, name);
        }
    }

    if (si >= 0 && si < app->tab_count) note_app_close_tab(app, si, 1);
    (void)os_fs_remove(db_path);
    scratch_end(sc);
    return viols;
}

/* ---- 5. w16_minimap_and_dir_browser ---- */

static i32 vui_scen_w16_minimap_and_dir_browser(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;

    ArenaTemp sc = scratch_begin(0, 0);
    char *root = arena_push(sc.arena, char, PATH_CAP);
    char *sub = arena_push(sc.arena, char, PATH_CAP);
    char *p_main = arena_push(sc.arena, char, PATH_CAP);
    char *p_hdr = arena_push(sc.arena, char, PATH_CAP);
    char *p_sub = arena_push(sc.arena, char, PATH_CAP);
    cstr_fmt(root, PATH_CAP, "%s/w16_dir", app->config_dir);
    cstr_fmt(sub, PATH_CAP, "%s/sub", root);
    cstr_fmt(p_main, PATH_CAP, "%s/main.c", root);
    cstr_fmt(p_hdr, PATH_CAP, "%s/util.h", root);
    cstr_fmt(p_sub, PATH_CAP, "%s/helper.c", sub);
    os_fs_mkdir_p(sub);

    char *big = arena_push_raw(sc.arena, char, 16384);
    StrBuf sb = sb_from_buf(big, 16384);
    sb_cstr(&sb, "/* Wave 16 minimap + folder sidebar fixture */\n#include \"util.h\"\n");
    for (i32 li = 0; li < 120; ++li) {
        sb_fmt(&sb, "static int fn_%03d(int a) { return a * %d + %d; } /* code line */\n",
               li, (li % 7) + 1, li);
    }
    (void)os_fs_write_file_atomic(p_main, (const u8 *)sb.buf, sb.len);
    (void)os_fs_write_file_atomic(p_hdr, (const u8 *)"#pragma once\nint util_add(int a, int b);\n", 41);
    (void)os_fs_write_file_atomic(p_sub, (const u8 *)"int helper_id(void) { return 7; }\n", 34);
    char *p_ex = arena_push(sc.arena, char, PATH_CAP);
    for (i32 fi = 0; fi < 45; ++fi) {
        cstr_fmt(p_ex, PATH_CAP, "%s/item_%02d.txt", root, fi);
        (void)os_fs_write_file_atomic(p_ex, (const u8 *)"x\n", 2);
    }

    i32 ti = note_app_open_path_ex(app, p_main, 0, 0);
    app->show_minimap = 1;
    app->show_dir_browser = 1;
    app->word_wrap = 0;
    app->scroll_smooth = 0;
    viols += vui_step_frame(s, name);

    Rect db_r = {0};
    Rect div_r = {0};
    Rect mm_r = {0};
    if (!vui_w15_find_node(s, NOTE_WT_DOCK_PANEL, STR("dir_browser"), 0, &db_r)) {
        vui_printf(1, "ASSERT_FAIL %s dir_browser sidebar missing\n", name);
        viols++;
    }
    if (!vui_w15_find_node(s, NOTE_WT_SPLIT_BAR, STR("dir_browser_resize"), 0, &div_r)) {
        vui_printf(1, "ASSERT_FAIL %s dir_browser_resize divider missing\n", name);
        viols++;
    }
    if (!vui_w15_find_node(s, NOTE_WT_MINIMAP, STR("minimap"), 0, &mm_r)) {
        vui_printf(1, "ASSERT_FAIL %s minimap missing\n", name);
        viols++;
    }

    /* Drag folder sidebar resize divider wider, narrower, then double-click to reset */
    if (db_r.w > 0 && div_r.w > 0) {
        i32 orig_w = db_r.w;
        i32 dy = div_r.y + div_r.h / 2;
        s->inp.mouse_x = div_r.x + div_r.w / 2;
        s->inp.mouse_y = dy;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        s->inp.btn_down[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        s->inp.mouse_x = div_r.x + div_r.w / 2 + 100;
        viols += vui_step_frame(s, name);
        s->inp.btn_down[OS_MBTN_LEFT] = 0;
        viols += vui_step_frame(s, name);

        Rect db_wide = {0};
        Rect div_wide = {0};
        if (!vui_w15_find_node(s, NOTE_WT_DOCK_PANEL, STR("dir_browser"), 0, &db_wide) ||
            db_wide.w < orig_w + 80) {
            vui_printf(1, "ASSERT_FAIL %s dir_browser drag widen failed (orig=%d wide=%d)\n",
                       name, orig_w, db_wide.w);
            viols++;
        }
        if (vui_w15_find_node(s, NOTE_WT_SPLIT_BAR, STR("dir_browser_resize"), 0, &div_wide)) {
            s->now_sec += 0.6;
            s->inp.mouse_x = div_wide.x + div_wide.w / 2;
            s->inp.mouse_y = dy;
            s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
            s->inp.btn_down[OS_MBTN_LEFT] = 1;
            viols += vui_step_frame(s, name);
            s->inp.mouse_x = 12;
            viols += vui_step_frame(s, name);
            s->inp.btn_down[OS_MBTN_LEFT] = 0;
            viols += vui_step_frame(s, name);

            Rect db_narrow = {0};
            Rect div_narrow = {0};
            if (!vui_w15_find_node(s, NOTE_WT_DOCK_PANEL, STR("dir_browser"), 0, &db_narrow) ||
                db_narrow.w < 138 || db_narrow.w >= orig_w) {
                vui_printf(1, "ASSERT_FAIL %s dir_browser drag narrow clamp failed (orig=%d narrow=%d)\n",
                           name, orig_w, db_narrow.w);
                viols++;
            }
            if (vui_w15_find_node(s, NOTE_WT_SPLIT_BAR, STR("dir_browser_resize"), 0, &div_narrow)) {
                s->now_sec += 0.6;
                i32 rx = div_narrow.x + div_narrow.w / 2;
                viols += vui_click(s, name, rx, dy, OS_MBTN_LEFT);
                s->now_sec += 0.12;
                viols += vui_click(s, name, rx, dy, OS_MBTN_LEFT);
                Rect db_rst = {0};
                if (!vui_w15_find_node(s, NOTE_WT_DOCK_PANEL, STR("dir_browser"), 0, &db_rst) ||
                    i32_abs(db_rst.w - orig_w) > 2) {
                    vui_printf(1, "ASSERT_FAIL %s dir_browser double-click reset failed (orig=%d rst=%d)\n",
                               name, orig_w, db_rst.w);
                    viols++;
                }
                db_r = db_rst;
            }
        }
    }

    /* Verify folder sidebar wheel scroll sign: scroll_y < 0 at top does not scroll, scroll_y > 0 scrolls down */
    if (db_r.w > 20 && db_r.h > 80) {
        s->inp.mouse_x = db_r.x + 24;
        s->inp.mouse_y = db_r.y + 44;
        viols += vui_step_frame(s, name);
        u64 h_top = 0u;
        for (i32 y = db_r.y; y < db_r.y + db_r.h && y < s->h; ++y) {
            h_top ^= hash64_bytes(s->fb + (isize)y * (isize)s->w + db_r.x, (isize)db_r.w * (isize)sizeof(u32));
        }

        s->inp.scroll_y = -2.0f;
        viols += vui_step_frame(s, name);
        u64 h_up = 0u;
        for (i32 y = db_r.y; y < db_r.y + db_r.h && y < s->h; ++y) {
            h_up ^= hash64_bytes(s->fb + (isize)y * (isize)s->w + db_r.x, (isize)db_r.w * (isize)sizeof(u32));
        }
        if (h_up != h_top) {
            vui_printf(1, "ASSERT_FAIL %s dir_browser wheel UP at top unexpectedly scrolled (inverted)\n", name);
            viols++;
        }

        s->inp.scroll_y = 3.0f;
        viols += vui_step_frame(s, name);
        u64 h_down = 0u;
        for (i32 y = db_r.y; y < db_r.y + db_r.h && y < s->h; ++y) {
            h_down ^= hash64_bytes(s->fb + (isize)y * (isize)s->w + db_r.x, (isize)db_r.w * (isize)sizeof(u32));
        }
        if (h_down == h_top) {
            vui_printf(1, "ASSERT_FAIL %s dir_browser wheel DOWN did not scroll\n", name);
            viols++;
        }

        s->inp.scroll_y = -3.0f;
        viols += vui_step_frame(s, name);
        u64 h_back = 0u;
        for (i32 y = db_r.y; y < db_r.y + db_r.h && y < s->h; ++y) {
            h_back ^= hash64_bytes(s->fb + (isize)y * (isize)s->w + db_r.x, (isize)db_r.w * (isize)sizeof(u32));
        }
        if (h_back != h_top) {
            vui_printf(1, "ASSERT_FAIL %s dir_browser wheel UP did not return to top\n", name);
            viols++;
        }
    }

    /* Click-scrub near bottom of minimap and verify top_line advances */
    NoteTab *tab = (ti >= 0 && ti < app->tab_count) ? &app->tabs[ti] : note_app_active_tab(app);
    if (tab && mm_r.w > 0 && mm_r.h > 20) {
        tab->top_line = 0;
        viols += vui_step_frame(s, name);
        viols += vui_click(s, name, mm_r.x + mm_r.w / 2, mm_r.y + (mm_r.h * 3) / 4, OS_MBTN_LEFT);
        if (tab->top_line <= 0) {
            vui_printf(1, "ASSERT_FAIL %s minimap click-scrub did not scroll (top_line=%lld)\n",
                       name, tab->top_line);
            viols++;
        }
    }

    /* Hover folder sidebar & verify Light/Dark */
    if (db_r.w > 20 && db_r.h > 60) {
        s->inp.mouse_x = db_r.x + 24;
        s->inp.mouse_y = db_r.y + 44;
        viols += vui_step_frame(s, name);
    }
    viols += vui_w15_step_light_dark(s, name);

    /* Reset persisted toggles so subsequent scenarios in this worker start clean */
    app->show_minimap = 0;
    app->show_dir_browser = 0;
    if (ti >= 0 && ti < app->tab_count) note_app_close_tab(app, ti, 1);
    for (i32 fi = 0; fi < 45; ++fi) {
        cstr_fmt(p_ex, PATH_CAP, "%s/item_%02d.txt", root, fi);
        (void)os_fs_remove(p_ex);
    }
    (void)os_fs_remove(p_sub);
    (void)os_fs_remove(p_hdr);
    (void)os_fs_remove(p_main);
    scratch_end(sc);
    return viols;
}

/* ---- 6. w17_bin_inspector ---- */

static void vui_w15_put_u16(u8 *b, isize off, u16 v) {
    b[off] = (u8)(v & 0xFFu);
    b[off + 1] = (u8)((v >> 8) & 0xFFu);
}

static void vui_w15_put_u32(u8 *b, isize off, u32 v) {
    b[off] = (u8)(v & 0xFFu);
    b[off + 1] = (u8)((v >> 8) & 0xFFu);
    b[off + 2] = (u8)((v >> 16) & 0xFFu);
    b[off + 3] = (u8)((v >> 24) & 0xFFu);
}

static void vui_w15_put_u64(u8 *b, isize off, u64 v) {
    vui_w15_put_u32(b, off, (u32)(v & 0xFFFFFFFFull));
    vui_w15_put_u32(b, off + 4, (u32)((v >> 32) & 0xFFFFFFFFull));
}

static u8 *vui_w15_build_pe32p(Arena *a, isize *out_len) {
    enum { PE_SZ = 0x600 };
    u8 *b = arena_push(a, u8, PE_SZ);
    *out_len = PE_SZ;

    b[0] = 'M';
    b[1] = 'Z';
    vui_w15_put_u32(b, 0x3C, 0x40u);

    b[0x40] = 'P';
    b[0x41] = 'E';
    vui_w15_put_u16(b, 0x44, 0x8664u);
    vui_w15_put_u16(b, 0x46, 2u);
    vui_w15_put_u16(b, 0x54, 240u);
    vui_w15_put_u16(b, 0x56, 0x2000u);

    vui_w15_put_u16(b, 0x58, 0x020Bu);
    vui_w15_put_u32(b, 0x58 + 16, 0x1000u);
    vui_w15_put_u64(b, 0x58 + 24, 0x0000000140000000ull);
    vui_w15_put_u16(b, 0x58 + 68, 2u);
    vui_w15_put_u16(b, 0x58 + 70, 0x4160u);
    vui_w15_put_u32(b, 0x58 + 108, 16u);
    vui_w15_put_u32(b, 0x58 + 112, 0x2100u);
    vui_w15_put_u32(b, 0x58 + 116, 0x80u);
    vui_w15_put_u32(b, 0x58 + 120, 0x2000u);
    vui_w15_put_u32(b, 0x58 + 124, 0x40u);

    /* Section 0: .text */
    mem_copy(b + 0x148, ".text", 5u);
    vui_w15_put_u32(b, 0x148 + 8, 0x200u);
    vui_w15_put_u32(b, 0x148 + 12, 0x1000u);
    vui_w15_put_u32(b, 0x148 + 16, 0x200u);
    vui_w15_put_u32(b, 0x148 + 20, 0x200u);
    vui_w15_put_u32(b, 0x148 + 36, 0x60000020u);

    /* Section 1: .rdata */
    mem_copy(b + 0x170, ".rdata", 6u);
    vui_w15_put_u32(b, 0x170 + 8, 0x200u);
    vui_w15_put_u32(b, 0x170 + 12, 0x2000u);
    vui_w15_put_u32(b, 0x170 + 16, 0x200u);
    vui_w15_put_u32(b, 0x170 + 20, 0x400u);
    vui_w15_put_u32(b, 0x170 + 36, 0x40000040u);

    /* .text code + printable strings */
    b[0x200] = 0xC3u;
    mem_copy(b + 0x210, "NoteDeskBinarySampleString", 26u);
    mem_copy(b + 0x240, "VerifyUiBinInspector", 20u);

    /* .rdata Import Directory (RVA 0x2000 -> off 0x400) */
    vui_w15_put_u32(b, 0x400, 0x2030u);
    vui_w15_put_u32(b, 0x400 + 12, 0x2050u);
    vui_w15_put_u32(b, 0x400 + 16, 0x2030u);
    vui_w15_put_u64(b, 0x430, 0x2060ull);
    vui_w15_put_u64(b, 0x438, 0x2070ull);
    mem_copy(b + 0x450, "KERNEL32.dll", 12u);
    vui_w15_put_u16(b, 0x460, 1u);
    mem_copy(b + 0x462, "CreateFileW", 11u);
    vui_w15_put_u16(b, 0x470, 2u);
    mem_copy(b + 0x472, "ExitProcess", 11u);

    /* .rdata Export Directory (RVA 0x2100 -> off 0x500) */
    vui_w15_put_u32(b, 0x500 + 16, 1u);
    vui_w15_put_u32(b, 0x500 + 20, 2u);
    vui_w15_put_u32(b, 0x500 + 24, 2u);
    vui_w15_put_u32(b, 0x500 + 28, 0x2130u);
    vui_w15_put_u32(b, 0x500 + 32, 0x2140u);
    vui_w15_put_u32(b, 0x500 + 36, 0x2148u);
    vui_w15_put_u32(b, 0x530, 0x1010u);
    vui_w15_put_u32(b, 0x534, 0x1040u);
    vui_w15_put_u32(b, 0x540, 0x2150u);
    vui_w15_put_u32(b, 0x544, 0x2160u);
    vui_w15_put_u16(b, 0x548, 0u);
    vui_w15_put_u16(b, 0x54A, 1u);
    mem_copy(b + 0x550, "NoteInit", 8u);
    mem_copy(b + 0x560, "NoteRun", 7u);
    return b;
}

static i32 vui_scen_w17_bin_inspector(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    ArenaTemp sc = scratch_begin(0, 0);
    isize pe_len = 0;
    u8 *pe = vui_w15_build_pe32p(sc.arena, &pe_len);
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/sample.dll");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "sample.dll");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_PLAIN;
    doc_set_text_mem(&tab->doc, str_make(pe, pe_len));
    tab->doc.is_binary = 1;
    tab->codec_id = CODEC_ID_BIN;
    (void)note_tab_set_view(app, tab, VIEW_BIN_INFO);
    scratch_end(sc);

    viols += vui_step_frame(s, name);
    Rect bin_r = {0};
    if (tab->view_id != VIEW_BIN_INFO ||
        !vui_w15_find_node(s, NOTE_WT_DOCK_PANEL, STR("bin_inspector"), 0, &bin_r)) {
        vui_printf(1, "ASSERT_FAIL %s VIEW_BIN_INFO did not render\n", name);
        return viols + 1;
    }

    /* Cycle Overview -> Libraries -> Sections -> Exports -> Imports -> Strings */
    static const char *const kBinTabs[] = {
        "Libraries (1)", "Sections (2)", "Exports (2)", "Imports (2)", "Strings (",
    };
    for (isize k = 0; k < countof(kBinTabs); ++k) {
        viols += vui_click_widget(s, name, str_from_cstr(kBinTabs[k]));
        if (k == 3 || k == 4) {
            Rect fbox = {0};
            if (!vui_w15_find_node(s, UI_WT_TEXTBOX, STR_EMPTY, &bin_r, &fbox)) {
                vui_printf(1, "ASSERT_FAIL %s filter textbox missing on '%s'\n", name, kBinTabs[k]);
                viols++;
            } else {
                viols += vui_click(s, name, fbox.x + 16, fbox.y + fbox.h / 2, OS_MBTN_LEFT);
                viols += vui_send_text(s, name, (k == 3) ? STR("Create") : STR("Note"));
                viols += vui_click_widget(s, name, STR("Clear"));
            }
        }
    }

    viols += vui_click_widget(s, name, STR("Overview"));
    viols += vui_w15_step_light_dark(s, name);
    return viols;
}

/* ---- 7. w17_visual_previews ---- */

static i32 vui_w15_check_vis_kind(VuiSession *s, const char *name, const char *path,
                                  const char *title, SynLang lang, Str body, b32 is_obj) {
    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = vui_tbl_setup_tab(app, path, title, lang, 0, body);
    if (!tab) return 1;
    if (!note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW)) {
        vui_printf(1, "ASSERT_FAIL %s note_tab_set_view failed for %s\n", name, title);
        return 1;
    }
    viols += vui_step_frame(s, name);
    if (tab->view_id != VIEW_VISUAL_PREVIEW ||
        !vui_has_widget_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview")) ||
        !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("vis_preview_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s visual preview missing for %s\n", name, title);
        viols++;
    }
    if (s->w >= 640 && !vui_has_widget_node(s, NOTE_WT_EDITOR_CANVAS, STR("editor"))) {
        vui_printf(1, "ASSERT_FAIL %s expected side-by-side editor for %s at w=%d\n", name, title, s->w);
        viols++;
    }
    if (is_obj) {
        viols += vui_click_widget(s, name, STR("Wireframe"));
        viols += vui_click_widget(s, name, STR("Reset"));
        viols += vui_click_widget(s, name, STR("Wireframe"));
    }
    return viols;
}

static i32 vui_scen_w17_visual_previews(VuiSession *s, const char *name) {
    static const char kSvg[] =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 120 80\">\n"
        "  <rect x=\"8\" y=\"8\" width=\"104\" height=\"64\" rx=\"6\" fill=\"#3B82F6\"/>\n"
        "  <circle cx=\"60\" cy=\"40\" r=\"20\" fill=\"#F59E0B\"/>\n"
        "</svg>\n";
    static const char kDot[] =
        "digraph Pipeline {\n"
        "  A [label=\"Parse\"];\n  B [label=\"Layout\"];\n  C [label=\"Paint\"];\n"
        "  A -> B;\n  B -> C;\n  A -> C;\n"
        "}\n";
    static const char kObj[] =
        "# Tetrahedron\n"
        "v 0.0 1.0 0.0\nv -1.0 -0.7 0.8\nv 1.0 -0.7 0.8\nv 0.0 -0.7 -1.0\n"
        "f 1 2 3\nf 1 3 4\nf 1 4 2\nf 2 4 3\n";
    static const char kMtl[] =
        "newmtl Gold\nKd 0.85 0.65 0.20\nKs 0.90 0.85 0.50\nNs 96.0\n\n"
        "newmtl Cobalt\nKd 0.15 0.40 0.85\nKs 0.60 0.70 0.95\nNs 48.0\n";

    i32 viols = 0;
    i32 orig_w = s->w;
    i32 orig_h = s->h;
    s->app->show_dir_browser = 0;
    s->app->show_minimap = 0;

    viols += vui_w15_check_vis_kind(s, name, "/tmp/notedesk_vui_demo/icon.svg",
                                    "icon.svg", SYN_LANG_XML, STR(kSvg), 0);
    viols += vui_w15_check_vis_kind(s, name, "/tmp/notedesk_vui_demo/graph.dot",
                                    "graph.dot", SYN_LANG_DOT, STR(kDot), 0);
    viols += vui_w15_check_vis_kind(s, name, "/tmp/notedesk_vui_demo/tetra.obj",
                                    "tetra.obj", SYN_LANG_OBJ, STR(kObj), 1);
    viols += vui_w15_check_vis_kind(s, name, "/tmp/notedesk_vui_demo/mats.mtl",
                                    "mats.mtl", SYN_LANG_OBJ, STR(kMtl), 0);

    /* Compact/narrow fallback check (< 640px pane width -> preview-only without split) */
    if (orig_w <= 800) {
        vui_ensure_fb(s, 560, orig_h);
        viols += vui_step_frame(s, name);
        if (!vui_has_widget_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview")) ||
            vui_has_widget_node(s, NOTE_WT_EDITOR_CANVAS, STR("editor"))) {
            vui_printf(1, "ASSERT_FAIL %s narrow fallback did not collapse editor pane\n", name);
            viols++;
        }
        viols += vui_w15_check_vis_kind(s, name, "/tmp/notedesk_vui_demo/tetra.obj",
                                        "tetra.obj", SYN_LANG_OBJ, STR(kObj), 1);
        vui_ensure_fb(s, orig_w, orig_h);
    }

    viols += vui_w15_step_light_dark(s, name);
    return viols;
}

/* ---- 8. w17_log_table ---- */

static i32 vui_scen_w17_log_table(VuiSession *s, const char *name) {
    static const char kLogDoc[] =
        "2026-04-12 09:15:01.120 INFO  [auth] Session initialized for user=demo\n"
        "2026-04-12 09:15:02.450 WARN  [cache] High memory watermark reached (82%)\n"
        "2026-04-12 09:15:03.890 ERROR [db] Connection timeout after 5000ms\n"
        "2026-04-12 09:15:04.012 DEBUG [http] GET /api/v1/health -> 200 OK\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    app->syntax_highlight = 1;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/server.log",
                                     "server.log", SYN_LANG_LOG, 0, STR(kLogDoc));
    if (!tab) return 1;

    /* 1. Highlighted raw log text view */
    viols += vui_step_frame(s, name);
    if (tab->view_id != VIEW_RAW || tab->lang != SYN_LANG_LOG) {
        vui_printf(1, "ASSERT_FAIL %s raw .log view state mismatch\n", name);
        viols++;
    }

    /* 2. Switch to structured Timestamp/Level/Source/Message VIEW_TABLE */
    if (!note_tab_set_view(app, tab, VIEW_TABLE)) {
        vui_printf(1, "ASSERT_FAIL %s note_tab_set_view(VIEW_TABLE) failed for .log\n", name);
        return viols + 1;
    }
    viols += vui_step_frame(s, name);
    if (tab->view_id != VIEW_TABLE || !tab->table || tab->table->col_count != 4) {
        vui_printf(1, "ASSERT_FAIL %s .log VIEW_TABLE expected 4 cols (got %d)\n",
                   name, tab->table ? tab->table->col_count : -1);
        viols++;
    }
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    viols += vui_w15_step_light_dark(s, name);

    /* 3. Return to highlighted text view */
    (void)note_tab_set_view(app, tab, VIEW_RAW);
    viols += vui_step_frame(s, name);
    if (tab->view_id != VIEW_RAW) viols++;
    return viols;
}

static i32 vui_scen_sheet_help_and_formulas(VuiSession *s, const char *name) {
    static const char kCsvDoc[] =
        "Status,Amount,Formula\n"
        "Paid,10,=IF(B2>=10, B2*20%, 0)\n"
        "Draft,20,=MEDIAN(B2:B4)\n"
        "Paid,30,=SUMIF(A2:A4, \"Paid\", B2:B4)\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/budget.csv",
                                     "budget.csv", SYN_LANG_CSV, 1, STR(kCsvDoc));
    if (!tab) return 1;

    /* 1. Table view + formula bar (? button, summary, and live fx hint) */
    viols += vui_step_frame(s, name);
    if (tab->view_id != VIEW_TABLE || !tab->table) {
        vui_printf(1, "ASSERT_FAIL %s expected VIEW_TABLE for budget.csv\n", name);
        return viols + 1;
    }
    NoteTableState *ts = tab->table;
    ts->cur_row = 1;
    ts->cur_col = 2;
    ts->editing = 1;
    ts->edit_row = 1;
    ts->edit_col = 2;
    textbox_set(&ts->edit_box, STR("=SUMIF(A2:A4, "));
    viols += vui_step_frame(s, name);
    ts->editing = 0;
    viols += vui_step_frame(s, name);

    /* 2. Context-aware F1 opens Spreadsheet & Formula Cheatsheet Card */
    vui_send_key(s, OS_KEY_F1, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_HELP || !app->help_sheet_tab) {
        vui_printf(1, "ASSERT_FAIL %s F1 in table mode did not open spreadsheet cheatsheet\n", name);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);

    /* Scroll cheatsheet via keyboard & mouse wheel */
    vui_send_key(s, OS_KEY_PAGE_DOWN, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_HOME, 0);
    viols += vui_step_frame(s, name);

    /* Flip to Keyboard Shortcuts card & back to Formulas card via header buttons */
    viols += vui_click_widget(s, name, STR("Shortcuts"));
    if (app->popover != POP_HELP || app->help_sheet_tab) {
        vui_printf(1, "ASSERT_FAIL %s Shortcuts toggle did not switch help card\n", name);
        viols++;
    }
    viols += vui_click_widget(s, name, STR("Formulas"));
    if (app->popover != POP_HELP || !app->help_sheet_tab) {
        vui_printf(1, "ASSERT_FAIL %s Formulas toggle did not return to spreadsheet card\n", name);
        viols++;
    }

    /* Open Full Guide -> auto-generated help://spreadsheet tab */
    viols += vui_click_widget(s, name, STR("Full Guide"));
    NoteTab *htab = note_app_active_tab(app);
    if (!htab || !htab->is_virtual_doc || !str_eq(str_from_cstr(htab->virtual_uri), STR("help://spreadsheet"))) {
        vui_printf(1, "ASSERT_FAIL %s Full Guide did not open help://spreadsheet\n", name);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);
    return viols;
}

#include "app/verify_ui_w26.h"

static i32 vui_run_w15_scenario(VuiSession *s, const char *name, b32 *out_matched) {
    *out_matched = 1;
    if (cstr_eq(name, "w15_about_and_first_run"))     return vui_scen_w15_about_and_first_run(s, name);
    if (cstr_eq(name, "w15_export_popover"))          return vui_scen_w15_export_popover(s, name);
    if (cstr_eq(name, "w15_settings_diagnostics"))    return vui_scen_w15_settings_diagnostics(s, name);
    if (cstr_eq(name, "w15_sqlite_console_eval"))     return vui_scen_w15_sqlite_console_eval(s, name);
    if (cstr_eq(name, "w16_minimap_and_dir_browser")) return vui_scen_w16_minimap_and_dir_browser(s, name);
    if (cstr_eq(name, "w17_bin_inspector"))           return vui_scen_w17_bin_inspector(s, name);
    if (cstr_eq(name, "w17_visual_previews"))         return vui_scen_w17_visual_previews(s, name);
    if (cstr_eq(name, "w17_log_table"))               return vui_scen_w17_log_table(s, name);
    if (cstr_eq(name, "sheet_help_and_formulas"))     return vui_scen_sheet_help_and_formulas(s, name);
    return vui_run_w26_scenario(s, name, out_matched);
}
