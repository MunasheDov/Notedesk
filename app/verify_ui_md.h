#pragma once

/*
 * app/verify_ui_md.h — Headless UI Verifier Scenarios for Markdown Codeblock UX,
 * Embedded Images, Active-Line Checkboxes, Drag-Text, Keep-In-View,
 * Tufte Margin Inlays, Dirty Tab Dots, Keybindings Modal, Diff & Overlays.
 * Included by app/verify_ui_extra.h.
 */

#include "app/note_commands.h"

static void vui_set_overlay(NoteApp *app, i32 idx, i64 line, i32 col_start, i32 col_end,
                            NoteOverlayKind kind, const char *label) {
    if (!app || !app->overlays || idx < 0 || idx >= NOTE_MAX_OVERLAYS) return;
    NoteOverlay *ov = &app->overlays[idx];
    mem_zero(ov, sizeof(*ov));
    ov->tab = tab_h_from_idx0(app->active_tab);
    ov->line = line;
    ov->col_start = col_start;
    ov->col_end = col_end;
    ov->kind = kind;
    if (label) cstr_copy_cstr(ov->label, (isize)sizeof(ov->label), label);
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
        "```c\nstatic i32 compute_sum(i32 a, i32 b) { return a + b; }\n```\n";
    static const char kLblInfo[] =
        "INFO: Long architectural review note exceeding one hundred and eighty characters to verify multi-line word wrapping, clean truncation ellipsis, and hover card rendering in the Tufte right margin panel.";
    static const char kLblWarn[] =
        "WARN: Adjacent line warning note exceeding one hundred and eighty characters to force vertical anti-overlap stacking with stepped elbow leader lines connecting the source row to the right margin card.";
    static const char kLblErr[] =
        "ERR: Third adjacent diagnostic card exceeding one hundred and eighty characters to validate danger-colored accents, clip bounds, and zero widget overlap violations under ultrawide balanced margins.";
    static const char kLblHint[] =
        "HINT: Consider caching wrapped metric lines across unchanged edit generations so rapid scrolling remains allocation-free and stays well below the per-frame budget.";

    i32 viols = 0;
    NoteApp *app = s->app;
    app->wide_margin = NOTE_MARGIN_BALANCED;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/tufte_review.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "tufte_review.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    doc_set_text_mem(&tab->doc, str_from_cstr(kMdDoc));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    app->overlay_count = 4;
    app->overlay_cur = overlay_h_from_idx0(0);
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

    /* Hover top margin card (truncated -> hover card tooltip), then click 2nd stacked card */
    s->inp.mouse_x = card_x;
    s->inp.mouse_y = er.y + 84;
    viols += vui_step_frame(s, name);

    static const i32 kCardY[] = { 180, 240, 310 };
    for (isize k = 0; k < countof(kCardY) && overlay_h_to_idx0(app->overlay_cur) == 0; ++k) {
        viols += vui_click(s, name, card_x, er.y + kCardY[k], OS_MBTN_LEFT);
    }
    if (overlay_h_to_idx0(app->overlay_cur) <= 0) {
        vui_printf(1, "ASSERT_FAIL %s clicking stacked Tufte margin card did not change overlay_cur\n", name);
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

    i32 viols = 0;
    NoteApp *app = s->app;
    app->wide_margin = NOTE_MARGIN_OFF;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/live_md.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "live_md.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->lang_manual = 1;
    tab->md_wysiwyg = 1;
    doc_set_text_mem(&tab->doc, str_from_cstr(kMdNarrow));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);

    app->overlay_count = 3;
    app->overlay_cur = overlay_h_from_idx0(0);
    vui_set_overlay(app, 0, 1, 2, 14, OVL_INFO, "inline pill ok");
    vui_set_overlay(app, 1, 2, 0, 24, OVL_WARN,
                    "WARN: Long diagnostic attached to wrapped line forcing compact right-edge badge.");
    vui_set_overlay(app, 2, 2, 25, 48, OVL_ERR,
                    "ERR: Compact right-edge indicator badge with full floating hover card.");
    viols += vui_step_frame(s, name);

    /* Hover right edge on wrapped line 2 rows to exercise compact badge + hover tooltip */
    Rect er = app->anchors.editor_rect;
    i32 lh = os_font_metrics(OS_FONT_MONO, app->editor_font_size).line_height + 4;
    i32 h1_h = os_font_metrics(OS_FONT_BOLD, app->editor_font_size + 8).line_height + 8;
    s->inp.mouse_x = er.x + er.w - 28;
    s->inp.mouse_y = er.y + 6 + h1_h + lh * 2 + lh / 2;
    viols += vui_step_frame(s, name);
    s->inp.mouse_y += lh;
    viols += vui_step_frame(s, name);
    note_overlays_clear(app);
    return viols;
}

static i32 vui_scen_dirty_tab_dot_all_themes(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    if (app->tab_count < 3) return 1;
    app->tabs[0].is_scratch = 0;
    app->tabs[0].doc.dirty = 0;
    app->tabs[1].is_scratch = 0;
    app->tabs[1].doc.dirty = 1;
    app->tabs[2].is_scratch = 1;
    app->tabs[2].doc.dirty = 1;

    static const ThemeId kThemes[] = { THEME_DARK, THEME_LIGHT };
    for (isize ti = 0; ti < countof(kThemes); ++ti) {
        app->theme_id = kThemes[ti];
        app->active_tab = 1;
        viols += vui_step_frame(s, name);

        const ThemePalette *th = note_app_theme(app);
        u32 dot_px = color_pack_xrgb(rgba(th->find_cur_bg.r, th->find_cur_bg.g, th->find_cur_bg.b, RGBA_MAX));
        Rect r0 = app->anchors.tab_rects[0];
        Rect r1 = app->anchors.tab_rects[1];
        Rect r2 = app->anchors.tab_rects[2];
        Rect p0 = rect_make(r0.x, r0.y + 4, i32_min(24, r0.w), i32_max(1, r0.h - 8));
        Rect p1 = rect_make(r1.x, r1.y + 4, i32_min(24, r1.w), i32_max(1, r1.h - 8));
        Rect p2 = rect_make(r2.x, r2.y + 4, i32_min(24, r2.w), i32_max(1, r2.h - 8));
        if (!vui_has_pixel_in_rect(s, p1, dot_px) ||
            vui_has_pixel_in_rect(s, p0, dot_px) ||
            vui_has_pixel_in_rect(s, p2, dot_px)) {
            vui_printf(1, "ASSERT_FAIL %s dirty tab dot mismatch in theme %u\n", name, (u32)kThemes[ti]);
            viols++;
        }
        app->active_tab = 0;
        s->inp.mouse_x = r1.x + r1.w - 8;
        s->inp.mouse_y = r1.y + r1.h / 2;
        viols += vui_step_frame(s, name);
        s->inp.mouse_x = -1;
        s->inp.mouse_y = -1;
    }
    return viols;
}

static i32 vui_scen_keybindings_modal_normal_and_conflict(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    viols += vui_step_frame(s, name);

    /* Open POP_SETTINGS -> click "Keybindings…" -> POP_KEYBINDS */
    note_app_toggle_popover(app, POP_SETTINGS);
    viols += vui_step_frame(s, name);
    viols += vui_click_widget(s, name, STR("Keybindings…"));
    if (app->popover != POP_KEYBINDS) {
        vui_printf(1, "ASSERT_FAIL %s clicking Keybindings did not open POP_KEYBINDS\n", name);
        viols++;
    }

    /* Inject Ctrl+S conflict, search, hover conflict pill, enter & cancel recording */
    note_keybinds_set(app, CMD_OPEN_FILE, OS_KEY_S, OS_MOD_CTRL, 0);
    if (note_keybinds_conflict_count(app, CMD_OPEN_FILE, 0) <= 0) viols++;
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
            vui_printf(1, "ASSERT_FAIL %s conflict tooltip did not activate\n", name);
            viols++;
        }
    } else {
        vui_printf(1, "ASSERT_FAIL %s could not locate 'btn:Ctrl+S'\n", name);
        viols++;
    }

    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    app->keybind_rec_cmd = CMD_SAVE;
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->keybind_rec_cmd != 0 || app->popover != POP_KEYBINDS) viols++;

    note_keybinds_reset_all(app);
    note_app_close_popover(app, 0);
    viols += vui_step_frame(s, name);
    return viols;
}

static i32 vui_scen_md_codeblock_images_and_checkbox(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->wide_margin = NOTE_MARGIN_OFF;
    os_fs_mkdir_p(app->config_dir);

    char img_path[PATH_CAP];
    cstr_fmt(img_path, PATH_CAP, "%s/vui_demo_pic.png", app->config_dir);
    static const u8 kFakePng[16] = { 0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au, 0, 0, 0, 0, 0, 0, 0, 0 };
    (void)os_fs_write_file_atomic(img_path, kFakePng, (isize)sizeof(kFakePng));

    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/notedesk_vui_demo/live_md.md");
    cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "live_md.md");
    tab->is_scratch = 0;
    tab->lang = SYN_LANG_MARKDOWN;
    tab->lang_manual = 1;
    tab->md_wysiwyg = 1;

    /* 1. Fenced code block auto-close on Enter + Shift+Enter escape */
    doc_set_text_mem(&tab->doc, STR("```c"));
    doc_move_cursor(&tab->doc, 4, 0);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_RETURN, 0);
    viols += vui_step_frame(s, name);
    if (tab->doc.cursor != 5 || doc_total_lines(&tab->doc) != 3) {
        vui_printf(1, "ASSERT_FAIL %s opening fence did not auto-close\n", name);
        viols++;
    }
    vui_send_key(s, OS_KEY_RETURN, OS_MOD_SHIFT);
    viols += vui_step_frame(s, name);
    if (doc_line_from_offset(&tab->doc, tab->doc.cursor) != 3) viols++;

    /* 2. Embedded local image + exact 1-click active-line raw checkbox toggle */
    ArenaTemp tmp = scratch_begin(0, 0);
    Str doc_s = str_fmt(tmp.arena, "- [ ] active task\n- [ ] inactive task\n![Demo Pic](%s)\n```c\nint k = 7;\n```\n", img_path);
    doc_set_text_mem(&tab->doc, doc_s);
    scratch_end(tmp);
    tab->top_line = 0;
    tab->scroll_px_off = 0.0f;
    doc_move_cursor(&tab->doc, 8, 0);
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + 4;
    i32 base_x = er.x + vui_ed_gutter_w(app, tab) + 8;
    i32 chk_x = base_x + 6;
    viols += vui_click(s, name, chk_x, er.y + 6 + lh / 2, OS_MBTN_LEFT);
    viols += vui_expect_line(&tab->doc, 0, STR("- [x] active task"), name, "active_chk");

    (void)os_fs_remove(img_path);
    return viols;
}

static i32 vui_scen_drag_text_and_keep_in_view(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->wide_margin = NOTE_MARGIN_OFF;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    /* 1. Mouse drag selected text right -> atomic move + single Ctrl+Z undo */
    tab->lang = SYN_LANG_PLAIN;
    tab->md_wysiwyg = 0;
    doc_set_text_mem(&tab->doc, STR("FIRST SECOND THIRD\n"));
    tab->doc.sel_anchor = 0;
    tab->doc.cursor = 6;
    tab->doc.has_sel = 1;
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    i32 row_y = er.y + 16;
    s->inp.mouse_x = er.x + 76;
    s->inp.mouse_y = row_y;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.mouse_x = er.x + 260;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 0, STR("SECOND THIRDFIRST "), name, "drag_move");

    vui_send_key(s, OS_KEY_Z, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    viols += vui_expect_line(&tab->doc, 0, STR("FIRST SECOND THIRD"), name, "drag_undo");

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
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    viols += vui_step_frame(s, name);
    for (i32 k = 0; k < 8; ++k) {
        vui_send_key(s, OS_KEY_RETURN, 0);
        viols += vui_step_frame(s, name);
    }
    if (tab->top_line <= 0) {
        vui_printf(1, "ASSERT_FAIL %s typing past tall WYSIWYG headings did not scroll top_line\n", name);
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
    doc_set_text_mem(&tab->doc, STR(
        "# Heading **Bold**\n\n- Bullet **bold** and `code`\n  - Nested\n"
        "> Quote **bold**\n\n| Name | Value |\n| --- | ---: |\n| Alpha | 12345 |\n\n"
        "```c\nint main(void) { return 0; }\n```\n"));
    doc_move_cursor(&tab->doc, 19, 0);
    if (!app->overlays) app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
    app->overlay_count = 4;
    app->overlay_cur = overlay_h_from_idx0(0);
    vui_set_overlay(app, 0, 0, 10, 18, OVL_HINT, "Heading");
    vui_set_overlay(app, 1, 2, 9, 17, OVL_WARN, "Bullet bold");
    vui_set_overlay(app, 2, 8, 10, 15, OVL_ERR, "Tbl num");
    vui_set_overlay(app, 3, 11, 4, 8, OVL_INFO, "Code fn");
    app->find_open = 1;
    textbox_set(&app->find_box, STR("bold"));
    viols += vui_step_frame(s, name);

    tab->lang = SYN_LANG_CSV;
    doc_set_text_mem(&tab->doc, STR("Name,Score,Notes\nAlpha,12345,First\nBeta,999,\"Quoted, cell\"\n"));
    app->overlay_count = 3;
    vui_set_overlay(app, 0, 0, 5, 10, OVL_INFO, "Hdr");
    vui_set_overlay(app, 1, 1, 6, 11, OVL_WARN, "Num");
    vui_set_overlay(app, 2, 2, 10, 22, OVL_ERR, "Quoted");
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

    note_diff_set_opts(app, 1, 0, 1);
    viols += vui_step_frame(s, name);
    note_app_toggle_popover(app, POP_COMPARE);
    viols += vui_step_frame(s, name);
    note_app_close_popover(app, 1);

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
    cstr_copy_cstr(t->path, PATH_CAP, "/tmp/notedesk_vui_demo/dirty_test.c");
    cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "dirty_test.c");
    doc_set_text_mem(&t->doc, STR("int x = 1;\n"));
    (void)doc_insert_text(&t->doc, STR("// edit\n"), 1.0, 0);
    app->active_tab = 1;
    viols += vui_step_frame(s, name);

    /* Click tab 1 close X -> POP_CONFIRM_CLOSE -> press D to discard */
    Rect tr1 = app->anchors.tab_rects[1];
    viols += vui_click(s, name, tr1.x + tr1.w - 8, tr1.y + tr1.h / 2, OS_MBTN_LEFT);
    if (app->popover != POP_CONFIRM_CLOSE) {
        vui_printf(1, "ASSERT_FAIL %s clicking dirty tab X did not open POP_CONFIRM_CLOSE\n", name);
        viols++;
    }
    i32 prev_cnt = app->tab_count;
    vui_send_key(s, OS_KEY_D, 0);
    viols += vui_step_frame(s, name);
    if (app->popover != POP_NONE || app->tab_count != prev_cnt - 1) viols++;

    /* Author-tagged Tufte margin cards + CTX_OVERLAY menu */
    app->wide_margin = NOTE_MARGIN_COMPACT;
    if (!app->overlays) app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
    app->overlay_count = 2;
    app->overlay_cur = overlay_h_from_idx0(0);
    vui_set_overlay(app, 0, 0, 0, 5, OVL_WARN, "Author tagged warning card");
    cstr_copy_cstr(app->overlays[0].author, NOTE_OVL_AUTHOR_CAP, "SecurityBot");
    vui_set_overlay(app, 1, 0, 0, 0, OVL_INFO, "Plain untagged note");
    viols += vui_step_frame(s, name);
    note_app_open_overlay_menu(app, 0, i32_min(s->w - 40, 980), 180);
    viols += vui_step_frame(s, name);
    note_app_close_popover(app, 0);
    note_overlays_clear(app);
    return viols;
}

static i32 vui_scen_md_click_hscroll_and_overlays(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    app->wide_margin = NOTE_MARGIN_OFF;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return 1;

    /* 1. Stationary click on WYSIWYG heading must NOT accidentally select text */
    tab->lang = SYN_LANG_MARKDOWN;
    tab->md_wysiwyg = 1;
    doc_set_text_mem(&tab->doc, STR("# Heading One\n**Bold** prose line\n- Neutral bullet\n"));
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    viols += vui_step_frame(s, name);

    Rect er = app->anchors.editor_rect;
    s->inp.mouse_x = er.x + 120;
    s->inp.mouse_y = er.y + 18;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    viols += vui_step_frame(s, name);
    if (tab->doc.has_sel) {
        vui_printf(1, "ASSERT_FAIL %s stationary click on WYSIWYG heading created selection\n", name);
        viols++;
    }

    /* 2. Manual language + unwrapped horizontal scroll End/Home */
    tab->lang = SYN_LANG_RUST;
    tab->lang_manual = 1;
    tab->md_wysiwyg = 0;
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
    if (tab->scroll_x <= 0) viols++;
    vui_send_key(s, OS_KEY_HOME, 0);
    viols += vui_step_frame(s, name);
    if (tab->scroll_x != 0) viols++;

    /* 3. Overlays cycle (Alt+]) & clear (Alt+Escape) */
    app->word_wrap = 1;
    doc_set_text_mem(&tab->doc, STR("let alpha = 1;\nlet beta = 2;\nlet gamma = 3;\n"));
    app->overlay_count = 3;
    app->overlay_cur = overlay_h_from_idx0(0);
    vui_set_overlay(app, 0, 0, 4, 9, OVL_INFO, "var alpha");
    vui_set_overlay(app, 1, 1, 4, 8, OVL_WARN, "unused beta");
    vui_set_overlay(app, 2, 2, 4, 9, OVL_HINT, "hint gamma");
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_RBRACKET, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    if (overlay_h_to_idx0(app->overlay_cur) != 1) viols++;
    vui_send_key(s, OS_KEY_ESCAPE, OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    if (app->overlay_count != 0) viols++;
    return viols;
}
