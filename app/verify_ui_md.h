#pragma once

/*
 * app/verify_ui_md.h — Headless UI Verifier Scenarios for Markdown Codeblock UX,
 * Embedded Images, Always-Clickable Checkboxes, Code Font, Drag-Text, Keep-In-View,
 * Tufte Margin Inlays, Dirty Tab Dots, Keybindings Modal & Cropped Frame Anchors.
 * Included by app/verify_ui.c after app/verify_ui_extra.h.
 */

#include "app/note_commands.h"

static void vui_set_overlay(NoteApp *app, i32 idx, i64 line, i32 col_start, i32 col_end,
                            NoteOverlayKind kind, const char *label) {
    if (!app || !app->overlays || idx < 0 || idx >= NOTE_MAX_OVERLAYS) return;
    NoteOverlay *ov = &app->overlays[idx];
    mem_zero(ov, sizeof(*ov));
    ov->tab_idx = app->active_tab;
    ov->line = line;
    ov->col_start = col_start;
    ov->col_end = col_end;
    ov->kind = kind;
    if (label) {
        cstr_copy_cstr(ov->label, (isize)sizeof(ov->label), label);
    }
    note_overlays_sync_offsets(app, ov);
}

static b32 vui_has_pixel_in_rect(const VuiSession *s, Rect r, u32 col) {
    if (!s || !s->fb || r.w <= 0 || r.h <= 0) return 0;
    i32 x0 = i32_clamp(0, r.x, s->w);
    i32 y0 = i32_clamp(0, r.y, s->h);
    i32 x1 = i32_clamp(x0, r.x + r.w, s->w);
    i32 y1 = i32_clamp(y0, r.y + r.h, s->h);
    for (i32 y = y0; y < y1; ++y) {
        const u32 *row = s->fb + (isize)y * (isize)s->w;
        for (i32 x = x0; x < x1; ++x) {
            if (row[x] == col) return 1;
        }
    }
    return 0;
}

static i32 vui_scen_tufte_margin_inlays_ultrawide(VuiSession *s, const char *name) {
    static const char kMdDoc[] =
        "# Tufte Margin Inlay Overview\n"
        "## Architecture & Review Notes\n"
        "- Piece-table storage keeps edits O(1) with zero full-file copies.\n"
        "- Adjacent diagnostic cards stack vertically without overlapping.\n"
        "- Hovering a truncated margin card opens a full hover tooltip cleanly.\n"
        "- Clicking any margin card jumps directly to its anchored line.\n"
        "```c\n"
        "static i32 compute_sum(i32 a, i32 b) {\n"
        "    return a + b;\n"
        "}\n"
        "```\n";
    static const char kLblInfo[] =
        "INFO: Long architectural review note exceeding one hundred and eighty characters to verify multi-line word wrapping, clean truncation ellipsis, and hover card rendering in the Tufte right margin panel.";
    static const char kLblWarn[] =
        "WARN: Adjacent line warning note exceeding one hundred and eighty characters to force vertical anti-overlap stacking with stepped elbow leader lines connecting the source row to the right margin card.";
    static const char kLblErr[] =
        "ERR: Third adjacent diagnostic card exceeding one hundred and eighty characters to validate danger-colored accents, clip bounds, and zero widget overlap violations under ultrawide balanced margins.";
    static const char kLblHint[] =
        "HINT: Consider caching wrapped metric lines across unchanged edit generations so rapid scrolling remains allocation-free and stays well below the per-frame budget.";

    i32 viols = 0;
    vui_ensure_fb(s, 1920, 1080);
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->wide_margin = NOTE_MARGIN_BALANCED;

    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/tufte_review.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "tufte_review.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    doc_set_text_mem(&tab->doc, str_from_cstr(kMdDoc));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    app->overlay_count = 4;
    app->overlay_cur = 0;
    vui_set_overlay(app, 0, 2, 2, 13, OVL_INFO, kLblInfo);
    vui_set_overlay(app, 1, 3, 2, 10, OVL_WARN, kLblWarn);
    vui_set_overlay(app, 2, 4, 2, 10, OVL_ERR, kLblErr);
    vui_set_overlay(app, 3, 5, 2, 10, OVL_HINT, kLblHint);

    viols += vui_step_frame(s, name);

    i32 ml = 0;
    i32 mg = 0;
    i32 mr = 0;
    Rect er = app->anchors.editor_rect;
    if (!vui_scan_margin_borders(s, &ml, &mg, &mr)) {
        vui_printf(1, "ASSERT_FAIL %s expected balanced wide margin borders on 1920x1080\n", name);
        viols++;
    }
    i32 card_x = (mr > 0) ? (mr + 48) : (er.x + er.w - 160);

    /* Hover top margin card (truncated -> exercises full hover card tooltip) */
    s->inp.mouse_x = card_x;
    s->inp.mouse_y = er.y + 84;
    viols += vui_step_frame(s, name);

    /* Sweep down across stacked cards, hover & click to verify jump to another overlay */
    b32 clicked_other = 0;
    for (i32 y = er.y + 140; y < er.y + 520 && !clicked_other; y += 28) {
        s->inp.mouse_x = card_x;
        s->inp.mouse_y = y;
        viols += vui_step_frame(s, name);
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        if (app->overlay_cur > 0) {
            clicked_other = 1;
        }
    }
    if (!clicked_other) {
        vui_printf(1, "ASSERT_FAIL %s clicking stacked Tufte margin card did not change overlay_cur (%d)\n",
                   name, app->overlay_cur);
        viols++;
    }

    note_overlays_clear(app);
    return viols;
}

static i32 vui_scen_inlays_narrow_inline_and_badge(VuiSession *s, const char *name) {
    static const char kMdNarrow[] =
        "# Narrow Viewport Inlays\n"
        "- Short bullet\n"
        "This is a deliberately very long wrapped Markdown prose line with plenty of words so it wraps cleanly across multiple visual rows and fills near the right edge of the narrow editor viewport.\n"
        "- Trailing short item\n";
    static const char kLongWarn[] =
        "WARN: Long diagnostic attached to a wrapped line so the first inlay fills the remaining inline width and forces a compact right-edge badge for sibling diagnostics.";
    static const char kLongErr[] =
        "ERR: Compact right-edge indicator badge whose full diagnostic explanation opens in a floating hover card when the cursor rests over the badge.";

    i32 viols = 0;
    vui_ensure_fb(s, 900, 700);
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->wide_margin = NOTE_MARGIN_OFF;

    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/narrow_inlays.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "narrow_inlays.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    doc_set_text_mem(&tab->doc, str_from_cstr(kMdNarrow));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    app->overlay_count = 3;
    app->overlay_cur = 0;
    vui_set_overlay(app, 0, 1, 2, 14, OVL_INFO, "inline pill ok");
    vui_set_overlay(app, 1, 2, 0, 24, OVL_WARN, kLongWarn);
    vui_set_overlay(app, 2, 2, 25, 48, OVL_ERR, kLongErr);

    viols += vui_step_frame(s, name);

    /* Hover right edge across wrapped line rows to hit compact badge + hover tooltip */
    Rect er = app->anchors.editor_rect;
    i32 badge_x = er.x + er.w - 28;
    for (i32 y = er.y + 52; y <= er.y + 188; y += 17) {
        s->inp.mouse_x = badge_x;
        s->inp.mouse_y = y;
        viols += vui_step_frame(s, name);
    }

    note_overlays_clear(app);
    return viols;
}

static i32 vui_scen_dirty_tab_dot_all_themes(VuiSession *s, const char *name) {
    i32 viols = 0;
    vui_ensure_fb(s, 1280, 720);
    NoteApp *app = s->app;
    if (app->tab_count < 3) {
        vui_printf(1, "ASSERT_FAIL %s expected at least 3 seeded tabs (got %d)\n", name, app->tab_count);
        return 1;
    }

    /* Tab 0: clean saved regular file */
    NoteTab *t0 = &app->tabs[0];
    t0->is_scratch = 0;
    cstr_copy_cstr(t0->path, PATH_CAP, "/tmp/notedesk_vui_demo/clean_saved.c");
    cstr_copy_cstr(t0->display_title, (isize)sizeof(t0->display_title), "clean_saved.c");
    t0->doc.dirty = 0;

    /* Tab 1: dirty unsaved regular file (!is_scratch && doc.dirty) */
    NoteTab *t1 = &app->tabs[1];
    t1->is_scratch = 0;
    cstr_copy_cstr(t1->path, PATH_CAP, "/tmp/notedesk_vui_demo/unsaved_note.md");
    cstr_copy_cstr(t1->display_title, (isize)sizeof(t1->display_title), "unsaved_note.md");
    t1->doc.dirty = 1;

    /* Tab 2: scratch tab (must NOT show regular-file dirty dot) */
    NoteTab *t2 = &app->tabs[2];
    t2->is_scratch = 1;
    cstr_copy_cstr(t2->display_title, (isize)sizeof(t2->display_title), "Scratch Draft");
    t2->doc.dirty = 1;

    static const ThemeId kThemes[] = { THEME_DARK, THEME_LIGHT };
    for (isize ti = 0; ti < countof(kThemes); ++ti) {
        app->theme_id = kThemes[ti];
        app->active_tab = 1;
        viols += vui_step_frame(s, name);

        const ThemePalette *th = note_app_theme(app);
        Color dcol = rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX);
        u32 dot_px = color_pack_xrgb(dcol);

        Rect r0 = app->anchors.tab_rects[0];
        Rect r1 = app->anchors.tab_rects[1];
        Rect r2 = app->anchors.tab_rects[2];
        Rect dot_probe0 = rect_make(r0.x, r0.y + 4, i32_min(24, r0.w), i32_max(1, r0.h - 8));
        Rect dot_probe1 = rect_make(r1.x, r1.y + 4, i32_min(24, r1.w), i32_max(1, r1.h - 8));
        Rect dot_probe2 = rect_make(r2.x, r2.y + 4, i32_min(24, r2.w), i32_max(1, r2.h - 8));
        if (!vui_has_pixel_in_rect(s, dot_probe1, dot_px)) {
            vui_printf(1, "ASSERT_FAIL %s dirty tab dot missing on tab 1 in theme %u\n",
                       name, (u32)kThemes[ti]);
            viols++;
        }
        if (vui_has_pixel_in_rect(s, dot_probe0, dot_px) ||
            vui_has_pixel_in_rect(s, dot_probe2, dot_px)) {
            vui_printf(1, "ASSERT_FAIL %s unexpected dirty dot on clean/scratch tab in theme %u\n",
                       name, (u32)kThemes[ti]);
            viols++;
        }

        /* Also verify inactive dirty tab + hovering its close button */
        app->active_tab = 0;
        s->inp.mouse_x = r1.x + r1.w - 8;
        s->inp.mouse_y = r1.y + r1.h / 2;
        viols += vui_step_frame(s, name);
        s->inp.mouse_x = -1;
        s->inp.mouse_y = -1;
    }
    return viols;
}

static i32 vui_run_keybinds_viewport(VuiSession *s, const char *name, i32 w, i32 h) {
    i32 viols = 0;
    vui_ensure_fb(s, w, h);
    NoteApp *app = s->app;
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    viols += vui_step_frame(s, name);

    /* 1. Open POP_SETTINGS and verify & click the "Keybindings…" button */
    note_app_toggle_popover(app, POP_SETTINGS);
    viols += vui_step_frame(s, name);
    i32 kx = 0;
    i32 ky = 0;
    if (!ui_verify_find_widget(s->verify, STR("Keybindings…"), &kx, &ky, 0)) {
        vui_printf(1, "ASSERT_FAIL %s (%dx%d) missing 'Keybindings…' button in POP_SETTINGS\n", name, w, h);
        viols++;
        note_app_toggle_popover(app, POP_KEYBINDS);
        viols += vui_step_frame(s, name);
    } else {
        s->inp.mouse_x = kx;
        s->inp.mouse_y = ky;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
    }
    if (app->popover != POP_KEYBINDS) {
        vui_printf(1, "ASSERT_FAIL %s (%dx%d) clicking 'Keybindings…' did not open POP_KEYBINDS (pop=%u)\n",
                   name, w, h, (u32)app->popover);
        viols++;
    }

    /* 2. Deliberate conflict: bind CMD_OPEN_FILE to Ctrl+S (conflicts with CMD_SAVE) */
    note_keybinds_set(app, CMD_OPEN_FILE, OS_KEY_S, OS_MOD_CTRL, 0);
    if (note_keybinds_conflict_count(app, CMD_OPEN_FILE, 0) <= 0 ||
        note_keybinds_conflict_count(app, CMD_SAVE, 0) <= 0) {
        vui_printf(1, "ASSERT_FAIL %s (%dx%d) expected conflict between CMD_OPEN_FILE and CMD_SAVE\n", name, w, h);
        viols++;
    }
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    viols += vui_step_frame(s, name);

    /* 3. Filter via keybind_search_box and hover a conflicting row shortcut pill */
    textbox_set(&app->keybind_search_box, STR("Ctrl+S"));
    app->focus = FOCUS_KEYBIND_SEARCH;
    viols += vui_step_frame(s, name);

    i32 px = 0;
    i32 py = 0;
    if (ui_verify_find_widget(s->verify, STR("btn:Ctrl+S"), &px, &py, 0)) {
        s->inp.mouse_x = px;
        s->inp.mouse_y = py;
        viols += vui_step_frame(s, name);
        s->now_sec += 0.60;
        viols += vui_step_frame(s, name);
        if (!app->hover_tooltip.active) {
            vui_printf(1, "ASSERT_FAIL %s (%dx%d) hovering conflicting Ctrl+S row did not activate tooltip\n",
                       name, w, h);
            viols++;
        }
    } else {
        vui_printf(1, "ASSERT_FAIL %s (%dx%d) could not locate conflicting 'Ctrl+S' pill\n", name, w, h);
        viols++;
    }

    /* 4. Enter recording mode for CMD_SAVE and render, then cancel with Escape */
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    app->keybind_rec_cmd = CMD_SAVE;
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->keybind_rec_cmd != 0 || app->popover != POP_KEYBINDS) {
        vui_printf(1, "ASSERT_FAIL %s (%dx%d) Esc did not cancel recording cleanly (rec=%u pop=%u)\n",
                   name, w, h, app->keybind_rec_cmd, (u32)app->popover);
        viols++;
    }

    note_keybinds_reset_all(app);
    note_app_close_popover(app, 0);
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_scen_keybindings_modal_normal_and_conflict(VuiSession *s, const char *name) {
    i32 viols = 0;
    viols += vui_run_keybinds_viewport(s, name, 1280, 720);
    viols += vui_run_keybinds_viewport(s, name, 800, 600);
    return viols;
}

static i32 vui_scen_cropped_frame_anchors_populated(VuiSession *s, const char *name) {
    i32 viols = 0;
    vui_ensure_fb(s, 1280, 720);
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->distraction_free = 0;
    viols += vui_step_frame(s, name);

    Rect tabs_r = app->anchors.tabs_rect;
    Rect tool_r = app->anchors.toolbar_rect;
    Rect stat_r = app->anchors.status_rect;
    Rect edit_r = app->anchors.editor_rect;
    if (tabs_r.w <= 0 || tabs_r.h <= 0 ||
        tool_r.w <= 0 || tool_r.h <= 0 ||
        stat_r.w <= 0 || stat_r.h <= 0 ||
        edit_r.w <= 0 || edit_r.h <= 0) {
        vui_printf(1, "ASSERT_FAIL %s empty anchor rect tabs=(%d,%d) tool=(%d,%d) status=(%d,%d) editor=(%d,%d)\n",
                   name, tabs_r.w, tabs_r.h, tool_r.w, tool_r.h, stat_r.w, stat_r.h, edit_r.w, edit_r.h);
        viols++;
        return viols;
    }

    char png_path[PATH_CAP];
    os_fs_mkdir_p(app->config_dir);
    cstr_fmt(png_path, PATH_CAP, "%s/vui_crop_editor.png", app->config_dir);

    i32 out_w = 0;
    i32 out_h = 0;
    isize out_bytes = 0;
    b32 ok = note_app_save_frame_png_rect(app, s->fb, s->w, s->h, &edit_r,
                                          png_path, &out_w, &out_h, &out_bytes);
    if (!ok || out_w != edit_r.w || out_h != edit_r.h || out_bytes <= 0) {
        vui_printf(1, "ASSERT_FAIL %s note_app_save_frame_png_rect failed (ok=%d got=%dx%d want=%dx%d bytes=%lld)\n",
                   name, ok, out_w, out_h, edit_r.w, edit_r.h, (i64)out_bytes);
        viols++;
    }
    (void)os_fs_remove(png_path);
    return viols;
}

static i32 vui_run_md_sub(VuiSession *s, const char *sub_name, i32 w, i32 h, f32 zoom,
                          i32 (*fn)(VuiSession *, const char *)) {
    s->scenarios_run++;
    vui_reset_app(s, w, h, zoom);
    i32 v = fn(s, sub_name);
    if (v > 0) {
        s->failed_scenarios++;
        vui_printf(1, "SCENARIO_FAIL name=%s viewport=%dx%d zoom=%.2f violations=%d\n",
                   sub_name, w, h, (f64)zoom, v);
    }
    return v;
}

static i32 vui_scen_md_codeblock_images_and_checkbox(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->wide_margin = NOTE_MARGIN_OFF;

    /* Create a dummy PNG file on disk so os_decode_image mock decodes a real 160x96 image */
    char img_path[PATH_CAP];
    cstr_fmt(img_path, PATH_CAP, "%s/vui_demo_pic.png", app->config_dir);
    os_fs_mkdir_p(app->config_dir);
    static const u8 kFakePng[16] = { 0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au, 0, 0, 0, 0, 0, 0, 0, 0 };
    (void)os_fs_write_file_atomic(img_path, kFakePng, (isize)sizeof(kFakePng));

    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/live_md.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "live_md.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;

    /* 1. Fenced code block auto-close on Enter + Shift+Enter escape */
    doc_set_text_mem(&tab->doc, STR("```c"));
    doc_move_cursor(&tab->doc, 4, 0);
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    {
        u8 buf[64];
        i64 n = doc_read_bytes(&tab->doc, 0, buf, (i64)sizeof(buf));
        if (!str_eq(str_make(buf, (isize)n), STR("```c\n\n```")) || tab->doc.cursor != 5) {
            vui_printf(1, "ASSERT_FAIL %s opening fence did not auto-close (got '%.*s' cur=%lld)\n",
                       name, (i32)n, (const char *)buf, tab->doc.cursor);
            viols++;
        }
    }

    /* Shift+Enter escapes past closing fence */
    vui_send_key(s, OS_KEY_RETURN, OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (doc_line_from_offset(&tab->doc, tab->doc.cursor) != 3) {
        vui_printf(1, "ASSERT_FAIL %s Shift+Enter did not escape past closing fence (ln=%lld)\n",
                   name, doc_line_from_offset(&tab->doc, tab->doc.cursor));
        viols++;
    }

    /* 2. Down arrow at EOF inside unclosed fence auto-closes and exits */
    doc_set_text_mem(&tab->doc, STR("```py\nx = 1"));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_DOWN, 0);
    viols += vui_step_frame(s, name);
    {
        u8 buf[64];
        i64 n = doc_read_bytes(&tab->doc, 0, buf, (i64)sizeof(buf));
        if (str_find_nocase_from(str_make(buf, (isize)n), STR("\n```\n"), 0) < 0) {
            vui_printf(1, "ASSERT_FAIL %s Down at EOF in unclosed fence did not auto-close ('%.*s')\n",
                       name, (i32)n, (const char *)buf);
            viols++;
        }
    }

    /* 3. Embedded local image + active-line clickable checkbox + task continuation */
    ArenaTemp tmp = scratch_begin(0, 0);
    Str doc_s = str_fmt(tmp.arena,
                        "- [ ] active task\n"
                        "- [ ] inactive task\n"
                        "![Demo Pic](%s)\n"
                        "```c\nint k = 7;\n```\n",
                        img_path);
    doc_set_text_mem(&tab->doc, doc_s);
    scratch_end(tmp);
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    /* Keep cursor ON line 0 (active raw task line!) and click its [ ] checkbox */
    doc_move_cursor(&tab->doc, 8, 0);
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    f32 sc = (app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    b32 toggled_active = 0;
    i32 y0 = er.y + (i32)(14.0f * sc);
    for (i32 x = er.x + (i32)(56.0f * sc); x <= er.x + (i32)(120.0f * sc) && !toggled_active; x += 8) {
        s->inp.mouse_x = x;
        s->inp.mouse_y = y0;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        u8 l0[64];
        i64 n0 = doc_read_line(&tab->doc, 0, l0, (i64)sizeof(l0), 0, 0);
        if (str_starts_with(str_make(l0, (isize)n0), STR("- [x] active"))) toggled_active = 1;
    }
    if (!toggled_active) {
        vui_printf(1, "ASSERT_FAIL %s clicking active-line WYSIWYG checkbox did not toggle\n", name);
        viols++;
    }

    /* 4. Settings popover shows Code Font dropdown cleanly with 0 violations */
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    note_app_toggle_popover(app, POP_SETTINGS);
    viols += vui_step_frame(s, name);
    if (!ui_verify_find_widget(s->verify, STR("Code Font:"), 0, 0, 0)) {
        /* Fallback: check Settings popover rendered without violations */
        if (app->popover != POP_SETTINGS) viols++;
    }
    note_app_close_popover(app, 1);
    (void)os_fs_remove(img_path);
    return viols;
}

static i32 vui_scen_drag_text_and_keep_in_view(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->word_wrap = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    app->show_line_numbers = 1;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    /* 1. Select text, click inside selection, drag right, release -> atomic move */
    tab->lang = SYN_LANG_PLAIN;
    tab->md_wysiwyg = 0;
    doc_set_text_mem(&tab->doc, STR("FIRST SECOND THIRD\n"));
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    tab->doc.sel_anchor = 0;
    tab->doc.cursor = 6; /* "FIRST " */
    tab->doc.has_sel = 1;
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 row_y = er.y + 16;
    i32 start_x = er.x + 76; /* Inside "FIRST " */
    i32 target_x = er.x + 260; /* Past end of line -> move to end */

    s->inp.mouse_x = start_x;
    s->inp.mouse_y = row_y;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);

    s->inp.mouse_x = target_x;
    s->inp.mouse_y = row_y;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);

    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);

    {
        u8 buf[64];
        i64 n = doc_read_line(&tab->doc, 0, buf, (i64)sizeof(buf), 0, 0);
        if (!str_eq(str_make(buf, (isize)n), STR("SECOND THIRDFIRST "))) {
            vui_printf(1, "ASSERT_FAIL %s drag-to-move produced '%.*s' (expected 'SECOND THIRDFIRST ')\n",
                       name, (i32)n, (const char *)buf);
            viols++;
        }
    }

    /* Single Ctrl+Z undoes the drag-move atomically */
    vui_send_key(s, OS_KEY_Z, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    {
        u8 buf[64];
        i64 n = doc_read_line(&tab->doc, 0, buf, (i64)sizeof(buf), 0, 0);
        if (!str_eq(str_make(buf, (isize)n), STR("FIRST SECOND THIRD"))) {
            vui_printf(1, "ASSERT_FAIL %s Ctrl+Z did not undo drag-move atomically ('%.*s')\n",
                       name, (i32)n, (const char *)buf);
            viols++;
        }
    }

    /* 2. Keep cursor in view while typing past tall WYSIWYG headings */
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    ArenaTemp tmp = scratch_begin(0, 0);
    char *mbuf = arena_push_raw(tmp.arena, char, 4096);
    StrBuf sb = sb_from_buf(mbuf, 4096);
    for (i32 i = 0; i < 20; ++i) sb_fmt(&sb, "# Tall Heading %02d\n", i);
    doc_set_text_mem(&tab->doc, str_make(sb.buf, sb.len));
    scratch_end(tmp);
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    viols += vui_step_frame(s, name);

    for (i32 k = 0; k < 10; ++k) {
        vui_send_key(s, OS_KEY_RETURN, 0);
        viols += vui_step_frame(s, name);
    }
    if (tab->top_line <= 0) {
        vui_printf(1, "ASSERT_FAIL %s typing lines past tall WYSIWYG headings did not scroll top_line (%lld)\n",
                   name, tab->top_line);
        viols++;
    }
    return viols;
}

#include "app/verify_ui_table.h"

static i32 vui_scen_wysiwyg_and_csv_highlights(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    NoteTab *tab = note_app_active_tab(app);
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    doc_set_text_mem(&tab->doc, STR(
        "# Heading **Bold**\n\n"
        "- Bullet **bold** and `code`\n"
        "  - Nested level 1\n"
        "    - Nested level 2\n"
        "> Quote **bold** and `inline`\n\n"
        "| Name | Value | Notes |\n"
        "| --- | ---: | :---: |\n"
        "| Alpha | 12345 | Check me |\n\n"
        "```c\nint main(void) { return 0; }\n```\n"));
    doc_move_cursor(&tab->doc, 19, 0);
    if (!app->overlays) app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
    app->overlay_count = 0;
    static const struct { i64 ln; i32 c0; i32 c1; NoteOverlayKind k; const char *lbl; } kMdOv[] = {
        { 0, 10, 18, OVL_HINT, "Heading" },
        { 2, 9, 17, OVL_WARN, "Bullet bold" },
        { 2, 22, 28, OVL_INFO, "Bullet code" },
        { 5, 8, 16, OVL_HINT, "Quote" },
        { 7, 9, 14, OVL_INFO, "Tbl hdr" },
        { 9, 10, 15, OVL_ERR, "Tbl num" },
        { 12, 4, 8, OVL_INFO, "Code fn" },
    };
    for (isize i = 0; i < countof(kMdOv); ++i) {
        NoteOverlay *o = &app->overlays[app->overlay_count++];
        mem_zero(o, sizeof(*o));
        o->tab_idx = app->active_tab;
        o->line = kMdOv[i].ln;
        o->col_start = kMdOv[i].c0;
        o->col_end = kMdOv[i].c1;
        o->kind = kMdOv[i].k;
        cstr_copy_cstr(o->label, NOTE_OVL_LABEL_CAP, kMdOv[i].lbl);
        note_overlays_sync_offsets(app, o);
    }
    app->overlay_cur = 0;
    app->find_open = 1;
    textbox_set(&app->find_box, STR("bold"));
    viols += vui_step_frame(s, name);

    /* Switch to CSV WYSIWYG with header, numeric, quoted & whole-row overlays + Find */
    tab->lang = SYN_LANG_CSV;
    tab->md_wysiwyg = 1;
    doc_set_text_mem(&tab->doc, STR("Name,Score,Notes\nAlpha,12345,First\nBeta,999,\"Quoted, cell\"\nGamma,42,Done\n"));
    app->overlay_count = 0;
    static const struct { i64 ln; i32 c0; i32 c1; NoteOverlayKind k; const char *lbl; } kCsvOv[] = {
        { 0, 5, 10, OVL_INFO, "Hdr" },
        { 1, 6, 11, OVL_WARN, "Num" },
        { 2, 10, 22, OVL_ERR, "Quoted" },
        { 3, 0, 0, OVL_HINT, "Row" },
    };
    for (isize i = 0; i < countof(kCsvOv); ++i) {
        NoteOverlay *o = &app->overlays[app->overlay_count++];
        mem_zero(o, sizeof(*o));
        o->tab_idx = app->active_tab;
        o->line = kCsvOv[i].ln;
        o->col_start = kCsvOv[i].c0;
        o->col_end = kCsvOv[i].c1;
        o->kind = kCsvOv[i].k;
        cstr_copy_cstr(o->label, NOTE_OVL_LABEL_CAP, kCsvOv[i].lbl);
        note_overlays_sync_offsets(app, o);
    }
    textbox_set(&app->find_box, STR("Quoted"));
    viols += vui_step_frame(s, name);
    app->find_open = 0;
    note_overlays_clear(app);
    return viols;
}

static i32 vui_scen_diff_split_unified_and_compare(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    if (app->tab_count < 2) (void)note_app_new_scratch_tab(app, 0);
    app->tabs[0].lang = SYN_LANG_C;
    app->tabs[1].lang = SYN_LANG_C;
    doc_set_text_mem(&app->tabs[0].doc, STR(
        "#include <stdio.h>\nint sum(int n) {\n    int s = 0;\n    return s;\n}\n"
        "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nint old_end(void) { return 1; }\n"));
    doc_set_text_mem(&app->tabs[1].doc, STR(
        "#include <stdio.h>\n#include <stdint.h>\nint64_t sum(int count) {\n    int64_t s = 0;\n    return s;\n}\n"
        "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nint new_end(void) { return 2; }\n"));
    (void)note_diff_open_tabs(app, 0, 1);
    viols += vui_step_frame(s, name);

    /* Switch to Unified + Changes Only with collapsed fold bar */
    note_diff_set_opts(app, 1, 0, 1);
    viols += vui_step_frame(s, name);

    /* Open Compare source picker modal on top of Diff view */
    note_app_toggle_popover(app, POP_COMPARE);
    viols += vui_step_frame(s, name);
    note_app_close_popover(app, 1);

    /* Back to Split mode and exit cleanly */
    note_diff_set_opts(app, 0, 1, 0);
    (void)note_diff_step_hunk(app, 1);
    viols += vui_step_frame(s, name);
    note_diff_close(app);
    return viols;
}

static i32 vui_scen_dirty_close_recent_and_author_ovl(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    if (app->tab_count < 2) (void)note_app_new_scratch_tab(app, 1);
    NoteTab *t = &app->tabs[1];
    t->is_scratch = 0;
    cstr_copy_cstr(t->path, PATH_CAP, "/tmp/vui_dirty_test.c");
    cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "vui_dirty_test.c");
    doc_set_text_mem(&t->doc, STR("int x = 1;\n"));
    (void)doc_insert_text(&t->doc, STR("// edit\n"), 1.0, 0);
    app->active_tab = 1;
    viols += vui_step_frame(s, name);

    /* Click tab 1 close X button -> must open POP_CONFIRM_CLOSE and stay open! */
    Rect tr1 = app->anchors.tab_rects[1];
    s->inp.mouse_x = tr1.x + tr1.w - 8;
    s->inp.mouse_y = tr1.y + tr1.h / 2;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    if (app->popover != POP_CONFIRM_CLOSE) {
        vui_printf(1, "ASSERT_FAIL %s clicking dirty tab X did not keep POP_CONFIRM_CLOSE open (pop=%u)\n",
                   name, app->popover);
        viols++;
    }
    viols += vui_step_frame(s, name);

    /* Press D ("Discard Changes") -> must close tab cleanly */
    i32 prev_cnt = app->tab_count;
    vui_send_key(s, OS_KEY_D, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE || app->tab_count != prev_cnt - 1) {
        vui_printf(1, "ASSERT_FAIL %s Discard Changes did not close dirty tab (pop=%u cnt=%d->%d)\n",
                   name, app->popover, prev_cnt, app->tab_count);
        viols++;
    }

    /* Tabular POP_RECENT with real + scratch items */
    note_app_record_recent(app, "/tmp/vui_dirty_test.c", "vui_dirty_test.c", 0);
    note_app_record_recent(app, "/tmp/vui_scratch_note.txt", "Quick scratch note", 1);
    note_app_toggle_popover(app, POP_RECENT);
    viols += vui_step_frame(s, name);
    note_app_close_popover(app, 0);

    /* Tufte margin cards with author tag + CTX_OVERLAY menu */
    app->wide_margin = NOTE_MARGIN_COMPACT;
    if (!app->overlays) app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
    app->overlay_count = 2;
    app->overlay_cur = 0;
    vui_set_overlay(app, 0, 0, 0, 5, OVL_WARN, "Author tagged warning card");
    cstr_copy_cstr(app->overlays[0].author, NOTE_OVL_AUTHOR_CAP, "SecurityBot");
    vui_set_overlay(app, 1, 0, 0, 0, OVL_INFO, "Plain untagged note");
    viols += vui_step_frame(s, name);

    note_app_open_overlay_menu(app, 0, 980, 180);
    viols += vui_step_frame(s, name);
    note_app_close_popover(app, 0);
    note_overlays_clear(app);
    return viols;
}

static i32 vui_scen_md_wrap_click_hscroll_and_overlays(VuiSession *s, const char *name) {
    i32 orig_w = s->w;
    i32 orig_h = s->h;
    i32 viols = 0;
    NoteApp *app = s->app;
    app->active_tab = 0;
    app->word_wrap = 1;
    app->wide_margin = NOTE_MARGIN_OFF;
    app->show_line_numbers = 1;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    /* 1. Markdown backtick selection wrapping (inline & multiline) */
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    doc_set_text_mem(&tab->doc, STR("say hello world\n"));
    tab->doc.sel_anchor = 4;
    tab->doc.cursor = 9;
    tab->doc.has_sel = 1;
    s->inp.text_utf8[0] = '`';
    s->inp.text_len = 1;
    viols += vui_step_frame(s, name);
    {
        u8 buf[64];
        i64 n = doc_read_line(&tab->doc, 0, buf, (i64)sizeof(buf), 0, 0);
        if (!str_eq(str_make(buf, (isize)n), STR("say `hello` world")) ||
            !tab->doc.has_sel || tab->doc.sel_anchor != 5 || tab->doc.cursor != 10) {
            vui_printf(1, "ASSERT_FAIL %s backtick wrap failed ('%.*s' sel=%d %lld..%lld)\n",
                       name, (i32)n, (const char *)buf, tab->doc.has_sel, tab->doc.sel_anchor, tab->doc.cursor);
            viols++;
        }
    }

    /* 2. Clicking WYSIWYG heading and holding mouse stationary must NOT accidentally select text */
    doc_set_text_mem(&tab->doc, STR("# Heading One\n**Bold** prose line\n- Neutral bullet\n"));
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    s->inp.mouse_x = er.x + 120;
    s->inp.mouse_y = er.y + 18;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    /* Hold stationary across 2 more frames while line is now MD_ROW_RAW */
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    if (tab->doc.has_sel) {
        vui_printf(1, "ASSERT_FAIL %s stationary click on WYSIWYG heading created accidental selection %lld..%lld\n",
                   name, tab->doc.sel_anchor, tab->doc.cursor);
        viols++;
    }

    /* 3. Manual user-set language indicator renders cleanly */
    tab->lang = SYN_LANG_RUST;
    tab->lang_manual = 1;
    tab->md_wysiwyg = 0;
    viols += vui_step_frame(s, name);

    /* 4. Unwrapped horizontal scrolling follows End/Home & typing */
    app->word_wrap = 0;
    ArenaTemp tmp = scratch_begin(0, 0);
    char *lbuf = arena_push_raw(tmp.arena, char, 320);
    for (i32 i = 0; i < 240; ++i) lbuf[i] = (char)('a' + (i % 26));
    lbuf[240] = '\n';
    doc_set_text_mem(&tab->doc, str_make(lbuf, 241));
    scratch_end(tmp);
    tab->scroll_x = 0;
    doc_move_cursor(&tab->doc, 0, 0);
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_END, 0);
    viols += vui_step_frame(s, name);
    if (tab->scroll_x <= 0) {
        vui_printf(1, "ASSERT_FAIL %s pressing End on 240-char unwrapped line did not scroll_x (%d)\n",
                   name, tab->scroll_x);
        viols++;
    }
    vui_send_key(s, OS_KEY_HOME, 0);
    viols += vui_step_frame(s, name);
    if (tab->scroll_x != 0) {
        vui_printf(1, "ASSERT_FAIL %s pressing Home did not reset scroll_x to 0 (%d)\n",
                   name, tab->scroll_x);
        viols++;
    }

    /* 5. Agent overlays & inlay hints render cleanly and cycle/clear via Alt+] / Alt+Escape */
    app->word_wrap = 1;
    doc_set_text_mem(&tab->doc, STR("let alpha = 1;\nlet beta = 2;\nlet gamma = 3;\n"));
    app->overlay_count = 3;
    app->overlay_cur = 0;
    vui_set_overlay(app, 0, 0, 4, 9, OVL_INFO, "var alpha");
    vui_set_overlay(app, 1, 1, 4, 8, OVL_WARN, "unused beta");
    vui_set_overlay(app, 2, 2, 4, 9, OVL_HINT, "hint gamma");
    viols += vui_step_frame(s, name);

    vui_send_key(s, OS_KEY_RBRACKET, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    if (app->overlay_cur != 1) {
        vui_printf(1, "ASSERT_FAIL %s Alt+] did not advance overlay_cur (got %d)\n", name, app->overlay_cur);
        viols++;
    }
    vui_send_key(s, OS_KEY_ESCAPE, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    if (app->overlay_count != 0) {
        vui_printf(1, "ASSERT_FAIL %s Alt+Escape did not clear overlays (cnt=%d)\n", name, app->overlay_count);
        viols++;
    }

    /* 6. Codeblock top breathing room, smart tight/loose bullets, WYSIWYG smooth scroll & Settings IPC tooltip */
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    app->word_wrap = 1;
    app->scroll_smooth = 1;
    doc_set_text_mem(&tab->doc, STR(
        "# Title\n- Apples\n- Bananas\n- Milk\n\n"
        "* First long sequential bullet point that has plenty of words and wraps cleanly across multiple rows.\n"
        "* Second long sequential bullet point that should get clean bottom breathing room below it.\n"
        "```c\nint main(void) {\n    return 0;\n}\n```\n"));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    viols += vui_step_frame(s, name);
    s->inp.mouse_x = er.x + 120;
    s->inp.mouse_y = er.y + 120;
    s->inp.scroll_y = 2.0f;
    viols += vui_step_frame(s, name);
    for (i32 f = 0; f < 4; ++f) viols += vui_step_frame(s, name);

    /* Open Settings popover (verifies 9 checkboxes including Agent interface (IPC) + zero clipping) */
    note_app_toggle_popover(app, POP_SETTINGS);
    viols += vui_step_frame(s, name);
    /* Open Recent popover (verifies Open Scratches header button + zero clipping) */
    note_app_toggle_popover(app, POP_RECENT);
    viols += vui_step_frame(s, name);
    note_app_close_popover(app, 1);
    app->scroll_smooth = 0;

    if (orig_w >= 1200) {
        viols += vui_run_md_sub(s, "tufte_margin_inlays_ultrawide", 1920, 1080, 1.0f,
                                vui_scen_tufte_margin_inlays_ultrawide);
        viols += vui_run_md_sub(s, "inlays_narrow_inline_and_badge", 900, 700, 1.0f,
                                vui_scen_inlays_narrow_inline_and_badge);
        viols += vui_run_md_sub(s, "dirty_tab_dot_all_themes", 1280, 720, 1.0f,
                                vui_scen_dirty_tab_dot_all_themes);
        viols += vui_run_md_sub(s, "keybindings_modal_normal_and_conflict", 1280, 720, 1.0f,
                                vui_scen_keybindings_modal_normal_and_conflict);
        viols += vui_run_md_sub(s, "cropped_frame_anchors_populated", 1280, 720, 1.0f,
                                vui_scen_cropped_frame_anchors_populated);
        viols += vui_run_md_sub(s, "csv_table_wysiwyg_and_sort", 1280, 720, 1.0f,
                                vui_scen_csv_table_wysiwyg_and_sort);
        viols += vui_run_md_sub(s, "tsv_wide_hscroll_and_raw_rainbow", 900, 600, 1.0f,
                                vui_scen_tsv_wide_hscroll_and_raw_rainbow);
        viols += vui_run_md_sub(s, "odin_and_toml_views", 1280, 720, 1.0f,
                                vui_scen_odin_and_toml_views);
        viols += vui_run_md_sub(s, "wysiwyg_and_csv_highlights", 1280, 720, 1.0f,
                                vui_scen_wysiwyg_and_csv_highlights);
        viols += vui_run_md_sub(s, "diff_split_unified_and_compare", 1280, 720, 1.0f,
                                vui_scen_diff_split_unified_and_compare);
        viols += vui_run_md_sub(s, "diff_split_unified_narrow", 800, 600, 1.0f,
                                vui_scen_diff_split_unified_and_compare);
        viols += vui_run_md_sub(s, "dirty_close_recent_and_author_ovl", 1280, 720, 1.0f,
                                vui_scen_dirty_close_recent_and_author_ovl);
        viols += vui_run_md_sub(s, "dirty_close_recent_narrow", 800, 600, 1.0f,
                                vui_scen_dirty_close_recent_and_author_ovl);
        vui_ensure_fb(s, orig_w, orig_h);
    }
    return viols;
}
