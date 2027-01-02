#pragma once

/*
 * app/verify_ui_w19.h — Headless UI Verifier Scenarios for Waves 19-21 (Pure C11).
 *
 * Scenarios (all exercised at 1280x720 and 800x600):
 *  1. w19_i18n_japanese_live : Japanese switch, Settings + searchable Language dropdown
 *     (SETTINGS_SUB_LANG), typing "ja", hover live preview + UI pinning, plus File Menu,
 *     About, Export, and First-Run Setup in Japanese
 *  2. w19_i18n_de_ru_layout  : German & Russian Menu bar, Find bar, Settings, Status bar
 *  3. w19_ctx_image_menu     : Markdown tab with inline image -> right-click CTX_IMAGE menu
 *  4. w19_3d_viewer_modes    : .glb / .stl / .obj in VIEW_VISUAL_PREVIEW, View Mode dropdown
 *     (Lit, Cel + Ink, Normals, Wire + Solid), Controls Preset dropdown (Blender, Maya, CAD),
 *     Spin, Grid, and Reset
 *
 * Included by app/verify_ui.c after app/verify_ui_w15.h.
 * Zero libc/POSIX headers, kit scalar types only, Win64 small-stack safe.
 */

#include "app/note_i18n.h"
#include "app/note_v3_ext.h"

static const char *const kW19ScenNames[] = {
    "w19_i18n_japanese_live",
    "w19_i18n_de_ru_layout",
    "w19_ctx_image_menu",
    "w19_3d_viewer_modes",
    "w24_multicursor_fold_banner",
    "w24_spell_and_folder_search",
    "svg_pan_zoom_bg_picker",
    "w19_3d_pick_and_focus",
    "recent_pin_and_viewstate",
};

/* ---- Shared Binary Fixture Builders ---- */

static void vui_w19_put_f32(u8 *b, isize off, f32 v) {
    u32 bits = 0;
    mem_copy(&bits, &v, sizeof(bits));
    vui_w15_put_u32(b, off, bits);
}

static b32 vui_w19_write_minimal_glb(const char *path) {
    static const char kJson[] =
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":[{\"mesh\":0}],"
        "\"materials\":[{\"name\":\"Teal\",\"pbrMetallicRoughness\":{"
        "\"baseColorFactor\":[0.2,0.7,0.8,1.0],\"metallicFactor\":0.2,\"roughnessFactor\":0.4}}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],"
        "\"buffers\":[{\"byteLength\":72}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":48},"
        "{\"buffer\":0,\"byteOffset\":48,\"byteLength\":24}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5123,\"count\":12,\"type\":\"SCALAR\"}]}";
    isize jraw = (isize)sizeof(kJson) - 1;
    isize jpad = (jraw + 3) & ~((isize)3);
    isize blen = 72;
    isize total = 12 + 8 + jpad + 8 + blen;

    ArenaTemp sc = scratch_begin(0, 0);
    u8 *buf = arena_push(sc.arena, u8, total);
    vui_w15_put_u32(buf, 0, 0x46546C67u);
    vui_w15_put_u32(buf, 4, 2u);
    vui_w15_put_u32(buf, 8, (u32)total);

    isize off = 12;
    vui_w15_put_u32(buf, off, (u32)jpad);
    vui_w15_put_u32(buf, off + 4, 0x4E4F534Au);
    off += 8;
    mem_copy(buf + off, kJson, (usize)jraw);
    for (isize i = jraw; i < jpad; ++i) buf[off + i] = ' ';
    off += jpad;

    vui_w15_put_u32(buf, off, (u32)blen);
    vui_w15_put_u32(buf, off + 4, 0x004E4942u);
    off += 8;
    static const f32 kPos[12] = {
        0.0f,  1.0f,  0.0f,
       -1.0f, -0.7f,  0.8f,
        1.0f, -0.7f,  0.8f,
        0.0f, -0.7f, -1.0f,
    };
    static const u16 kIdx[12] = { 0u, 1u, 2u, 0u, 2u, 3u, 0u, 3u, 1u, 1u, 3u, 2u };
    for (i32 i = 0; i < 12; ++i) vui_w19_put_f32(buf, off + (isize)i * 4, kPos[i]);
    for (i32 i = 0; i < 12; ++i) vui_w15_put_u16(buf, off + 48 + (isize)i * 2, kIdx[i]);

    b32 ok = os_fs_write_file_atomic(path, buf, total);
    scratch_end(sc);
    return ok;
}

static b32 vui_w19_write_minimal_stl(const char *path) {
    isize total = 84 + 2 * 50;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *buf = arena_push(sc.arena, u8, total);
    mem_copy(buf, "NoteDesk VUI STL", 16u);
    vui_w15_put_u32(buf, 80, 2u);
    static const f32 kTris[2][9] = {
        { -1.0f, -1.0f, 0.0f,  1.0f, -1.0f, 0.0f,  1.0f, 1.0f, 0.0f },
        { -1.0f, -1.0f, 0.0f,  1.0f,  1.0f, 0.0f, -1.0f, 1.0f, 0.0f },
    };
    for (i32 t = 0; t < 2; ++t) {
        isize base = 84 + (isize)t * 50;
        vui_w19_put_f32(buf, base + 8, 1.0f);
        for (i32 k = 0; k < 9; ++k) vui_w19_put_f32(buf, base + 12 + (isize)k * 4, kTris[t][k]);
    }
    b32 ok = os_fs_write_file_atomic(path, buf, total);
    scratch_end(sc);
    return ok;
}

/* ---- 1. w19_i18n_japanese_live ---- */

static i32 vui_scen_w19_i18n_japanese_live(VuiSession *s, const char *name) {
    i32 viols = 0;
    NoteApp *app = s->app;
    NoteExtUiState *ext = note_ext_ui_mut(app);
    if (!ext || !ext->cat_ready) {
        vui_printf(1, "ASSERT_FAIL %s i18n catalog not ready\n", name);
        return 1;
    }

    i32 ja_idx = base_i18n_match_locale(&ext->cat, STR("ja"));
    if (ja_idx <= 0) {
        vui_printf(1, "ASSERT_FAIL %s could not resolve Japanese locale\n", name);
        return 1;
    }
    note_i18n_load_pref(app, STR("ja"));
    viols += vui_step_frame(s, name);
    if (app->ui_lang_idx != ja_idx) {
        vui_printf(1, "ASSERT_FAIL %s ui_lang_idx=%d want %d\n", name, app->ui_lang_idx, ja_idx);
        viols++;
    }

    /* Open Settings (scrolled to Appearance top) and click Language dropdown */
    note_app_toggle_popover(app, POP_SETTINGS);
    cstr_copy_cstr(app->settings_jump_key, (isize)sizeof(app->settings_jump_key), "theme");
    viols += vui_step_frame(s, name);
    app->settings_jump_key[0] = 0;
    viols += vui_step_frame(s, name);
    viols += vui_click_widget(s, name, STR("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E"));
    if (app->settings_sub_open != SETTINGS_SUB_LANG || app->preview_kind != PREVIEW_LANG ||
        !app->pop_pinned) {
        vui_printf(1, "ASSERT_FAIL %s SETTINGS_SUB_LANG did not open/pin (sub=%d pv=%d pin=%d)\n",
                   name, (i32)app->settings_sub_open, (i32)app->preview_kind, app->pop_pinned);
        viols++;
    }

    Rect pin_pop = app->pop_pin_rect;
    Rect pin_sub = app->pop_sub_pin_rect;

    /* Type "ja" into search box & hover the matching Japanese option */
    viols += vui_send_text(s, name, STR("ja"));
    if (!str_eq(textbox_str(&ext->lang_search_box), STR("ja"))) {
        vui_printf(1, "ASSERT_FAIL %s lang search box did not receive 'ja'\n", name);
        viols++;
    }
    viols += vui_w15_hover_widget(s, name, STR("Japanese"), 0.0);

    /* Clear search and hover another option (Deutsch) to verify live preview + UI pinning */
    textbox_clear(&ext->lang_search_box);
    viols += vui_step_frame(s, name);
    viols += vui_w15_hover_widget(s, name, STR("Deutsch"), 0.0);
    i32 de_idx = base_i18n_match_locale(&ext->cat, STR("de"));
    if (app->ui_lang_idx != de_idx || !app->pop_pinned ||
        !vui_rect_eq(app->pop_pin_rect, pin_pop) || !vui_rect_eq(app->pop_sub_pin_rect, pin_sub)) {
        vui_printf(1, "ASSERT_FAIL %s live preview or UI pinning mismatch (lang=%d want=%d pin=%d)\n",
                   name, app->ui_lang_idx, de_idx, app->pop_pinned);
        viols++;
    }

    /* Escape reverts live preview back to Japanese and closes submenu */
    vui_send_key(s, OS_KEY_ESCAPE, 0);
    viols += vui_step_frame(s, name);
    if (app->settings_sub_open != SETTINGS_SUB_NONE || app->ui_lang_idx != ja_idx) {
        vui_printf(1, "ASSERT_FAIL %s escape did not revert to Japanese (sub=%d lang=%d)\n",
                   name, (i32)app->settings_sub_open, app->ui_lang_idx);
        viols++;
    }
    note_app_close_popover(app, 0);
    viols += vui_step_frame(s, name);

    /* Render File Menu, About, Export, and First-Run Setup in Japanese */
    static const struct { NotePopoverKind pop; const char *id_sub; const char *tag; } kJaPops[] = {
        { POP_MENU_FILE, "menu",              "POP_MENU_FILE(ja)" },
        { POP_ABOUT,     "about_popover",     "POP_ABOUT(ja)" },
        { POP_EXPORT,    "export_popover",    "POP_EXPORT(ja)" },
        { POP_FIRST_RUN, "first_run_popover", "POP_FIRST_RUN(ja)" },
    };
    for (isize k = 0; k < countof(kJaPops); ++k) {
        note_app_toggle_popover(app, kJaPops[k].pop);
        viols += vui_step_frame(s, name);
        if (app->popover != kJaPops[k].pop) {
            vui_printf(1, "ASSERT_FAIL %s %s did not open\n", name, kJaPops[k].tag);
            viols++;
        }
        if (kJaPops[k].pop != POP_MENU_FILE &&
            !vui_has_widget_node(s, NOTE_WT_POPOVER, str_from_cstr(kJaPops[k].id_sub))) {
            vui_printf(1, "ASSERT_FAIL %s %s popover node missing\n", name, kJaPops[k].tag);
            viols++;
        }
        note_app_close_popover(app, 0);
        viols += vui_step_frame(s, name);
    }

    viols += vui_w15_step_light_dark(s, name);
    note_i18n_load_pref(app, STR("en"));
    return viols;
}

/* ---- 2. w19_i18n_de_ru_layout ---- */

static i32 vui_scen_w19_i18n_de_ru_layout(VuiSession *s, const char *name) {
    static const char *const kLangs[] = { "ja", "zh", "ko", "de", "ru" };
    i32 viols = 0;
    NoteApp *app = s->app;

    for (isize li = 0; li < countof(kLangs); ++li) {
        note_i18n_load_pref(app, str_from_cstr(kLangs[li]));
        viols += vui_step_frame(s, name);
        if (app->ui_lang_idx <= 0 || app->anchors.toolbar_rect.w <= 0 ||
            app->anchors.status_rect.w <= 0) {
            vui_printf(1, "ASSERT_FAIL %s chrome invalid for locale '%s'\n", name, kLangs[li]);
            viols++;
        }

        /* Find & Replace bar */
        note_app_open_find(app, 1);
        textbox_set(&app->find_box, STR("int32_t"));
        textbox_set(&app->replace_box, STR("i32"));
        app->find_query_hash = 0;
        viols += vui_step_frame(s, name);
        vui_send_key(s, OS_KEY_ESCAPE, 0);
        viols += vui_step_frame(s, name);
        app->find_open = 0;
        app->replace_open = 0;

        /* Settings popover + Light/Dark */
        note_app_toggle_popover(app, POP_SETTINGS);
        viols += vui_step_frame(s, name);
        viols += vui_w15_step_light_dark(s, name);
        note_app_close_popover(app, 0);
        viols += vui_step_frame(s, name);
    }

    /* Verify Cyrillic glyphs did not drop out after saturating atlas with ja+zh+ko */
    for (u32 cp = 0x0410u; cp <= 0x044Fu; ++cp) {
        OS_Glyph g = os_font_glyph_subpx(OS_FONT_REGULAR, 12, cp, (i32)(cp & 3u));
        if (!g.alpha || g.w <= 0) {
            vui_printf(1, "ASSERT_FAIL %s Cyrillic glyph U+%04X dropped after CJK atlas fill\n", name, cp);
            viols++;
            break;
        }
    }

    note_i18n_load_pref(app, STR("en"));
    return viols;
}

/* ---- 3. w19_ctx_image_menu ---- */

static i32 vui_scen_w19_ctx_image_menu(VuiSession *s, const char *name) {
    static const char kMdImg[] =
        "# Inline Photo\n"
        "\n"
        "![Sample Shot](w19_inline.png)\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    os_fs_mkdir_p(app->config_dir);
    ArenaTemp sc = scratch_begin(0, 0);
    char *img_path = arena_push_raw(sc.arena, char, PATH_CAP);
    char *doc_path = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_fmt(img_path, PATH_CAP, "%s/w19_inline.png", app->config_dir);
    cstr_fmt(doc_path, PATH_CAP, "%s/w19_photo.md", app->config_dir);
    if (!vui_write_stub_png(img_path)) {
        vui_printf(1, "ASSERT_FAIL %s could not write stub PNG\n", name);
        scratch_end(sc);
        return 1;
    }

    NoteTab *tab = vui_tbl_setup_tab(app, doc_path, "w19_photo.md",
                                     SYN_LANG_MARKDOWN, 1, STR(kMdImg));
    if (!tab) {
        (void)os_fs_remove(img_path);
        scratch_end(sc);
        return 1;
    }
    doc_move_cursor(&tab->doc, 0, 0);
    viols += vui_step_frame(s, name);
    viols += vui_step_frame(s, name);

    /* Right-click directly on the centered inline image card */
    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + 4;
    i32 h1_h = os_font_metrics(OS_FONT_BOLD, fpx + 8).line_height + 8;
    i32 gutter_w = vui_ed_gutter_w(app, tab);
    i32 card_x = er.x + gutter_w + 8;
    i32 card_w = i32_max(1, er.w - gutter_w - 16);
    i32 cap_h = os_font_metrics(OS_FONT_REGULAR, i32_max(UI_FONT_PX_MIN, fpx - 2)).line_height + 4;
    i32 img_cy = er.y + 6 + h1_h + lh + (96 + 12 + cap_h) / 2;

    viols += vui_click(s, name, card_x + card_w / 2, img_cy, OS_MBTN_RIGHT);
    if (app->popover != POP_CONTEXT || app->ctx_kind != CTX_IMAGE) {
        vui_printf(1, "ASSERT_FAIL %s right-click on inline image did not open CTX_IMAGE (pop=%d ctx=%d)\n",
                   name, (i32)app->popover, (i32)app->ctx_kind);
        viols++;
    } else {
        viols += vui_w15_hover_widget(s, name, STR("Copy Image"), 0.0);
        viols += vui_w15_hover_widget(s, name, STR("Copy Image Path"), 0.0);
        viols += vui_w15_hover_widget(s, name, STR("Open Image"), 0.0);
        viols += vui_w15_step_light_dark(s, name);
        viols += vui_click_widget(s, name, STR("Copy Image Path"));
        if (app->popover != POP_NONE) {
            vui_printf(1, "ASSERT_FAIL %s CTX_IMAGE did not close after Copy Image Path\n", name);
            viols++;
        }
    }

    (void)os_fs_remove(img_path);
    scratch_end(sc);
    return viols;
}

/* ---- 4. w19_3d_viewer_modes ---- */

static i32 vui_w19_pick_3d_dropdown(VuiSession *s, const char *name, Str btn_lbl, Str item_lbl) {
    i32 viols = 0;
    viols += vui_click_widget(s, name, btn_lbl);
    if (!vui_has_widget_node(s, NOTE_WT_POPOVER, STR("vis_3d_menu"))) {
        vui_printf(1, "ASSERT_FAIL %s 3D dropdown '%.*s' did not open\n",
                   name, (i32)btn_lbl.len, btn_lbl.cdata);
        return viols + 1;
    }
    viols += vui_w15_hover_widget(s, name, item_lbl, 0.0);
    viols += vui_click_widget(s, name, item_lbl);
    return viols;
}

static i32 vui_scen_w19_3d_viewer_modes(VuiSession *s, const char *name) {
    static const char kObj[] =
        "v 0.0 1.0 0.0\nv -1.0 -0.7 0.8\nv 1.0 -0.7 0.8\nv 0.0 -0.7 -1.0\n"
        "f 1 2 3\nf 1 3 4\nf 1 4 2\nf 2 4 3\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    app->show_dir_browser = 0;
    app->show_minimap = 0;
    os_fs_mkdir_p(app->config_dir);

    ArenaTemp sc = scratch_begin(0, 0);
    char *glb_path = arena_push_raw(sc.arena, char, PATH_CAP);
    char *stl_path = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_fmt(glb_path, PATH_CAP, "%s/w19_model.glb", app->config_dir);
    cstr_fmt(stl_path, PATH_CAP, "%s/w19_part.stl", app->config_dir);
    if (!vui_w19_write_minimal_glb(glb_path) || !vui_w19_write_minimal_stl(stl_path)) {
        vui_printf(1, "ASSERT_FAIL %s could not write temp 3D fixtures\n", name);
        scratch_end(sc);
        return 1;
    }

    /* 1. Open .glb in VIEW_VISUAL_PREVIEW & exercise all dropdowns + subbar controls */
    i32 gi = note_app_open_path_ex(app, glb_path, 0, 0);
    NoteTab *gtab = (gi >= 0 && gi < app->tab_count) ? &app->tabs[gi] : 0;
    if (!gtab || (gtab->view_id != VIEW_VISUAL_PREVIEW && !note_tab_set_view(app, gtab, VIEW_VISUAL_PREVIEW))) {
        vui_printf(1, "ASSERT_FAIL %s could not open .glb in VIEW_VISUAL_PREVIEW\n", name);
        viols++;
    } else {
        viols += vui_step_frame(s, name);
        if (!vui_has_widget_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview")) ||
            !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("vis_3d_bar"))) {
            vui_printf(1, "ASSERT_FAIL %s .glb 3D preview or subbar missing\n", name);
            viols++;
        }

        /* View Mode dropdown: Lit (Smooth) -> Cel + Ink -> Normals -> Wire + Solid -> Lit (Smooth) */
        viols += vui_w19_pick_3d_dropdown(s, name, STR("Lit (Smooth)"), STR("Cel + Ink"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("Cel + Ink"), STR("Normals"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("Normals"), STR("Wire + Solid"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("Wire + Solid"), STR("Lit (Smooth)"));

        /* Controls Preset dropdown: Standard -> Blender -> Maya -> CAD -> Standard */
        viols += vui_w19_pick_3d_dropdown(s, name, STR("Standard"), STR("Blender"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("Blender"), STR("Maya"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("Maya"), STR("CAD"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("CAD"), STR("Standard"));

        /* Camera View dropdown: View: Iso -> Front -> Side -> Top -> Iso */
        viols += vui_w19_pick_3d_dropdown(s, name, STR("View: Iso"), STR("Front"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("View: Front"), STR("Side"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("View: Side"), STR("Top"));
        viols += vui_w19_pick_3d_dropdown(s, name, STR("View: Top"), STR("Iso"));

        /* Spin, Grid, and Reset */
        viols += vui_click_widget(s, name, STR("Spin"));
        viols += vui_step_frame(s, name);
        viols += vui_click_widget(s, name, STR("Spin"));
        viols += vui_click_widget(s, name, STR("Grid"));
        viols += vui_click_widget(s, name, STR("Grid"));
        viols += vui_click_widget(s, name, STR("Reset"));
        viols += vui_w15_step_light_dark(s, name);
    }

    /* 2. Open binary .stl in VIEW_VISUAL_PREVIEW */
    i32 si = note_app_open_path_ex(app, stl_path, 0, 0);
    NoteTab *stab = (si >= 0 && si < app->tab_count) ? &app->tabs[si] : 0;
    if (!stab || (stab->view_id != VIEW_VISUAL_PREVIEW && !note_tab_set_view(app, stab, VIEW_VISUAL_PREVIEW))) {
        vui_printf(1, "ASSERT_FAIL %s could not open .stl in VIEW_VISUAL_PREVIEW\n", name);
        viols++;
    } else {
        viols += vui_step_frame(s, name);
        if (!vui_has_widget_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview"))) {
            vui_printf(1, "ASSERT_FAIL %s .stl 3D preview missing\n", name);
            viols++;
        }
    }

    /* 3. Open text .obj in VIEW_VISUAL_PREVIEW & test draggable split bar + double-click reset */
    NoteTab *otab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/w19_tetra.obj",
                                      "w19_tetra.obj", SYN_LANG_OBJ, 0, STR(kObj));
    if (!otab || !note_tab_set_view(app, otab, VIEW_VISUAL_PREVIEW)) {
        vui_printf(1, "ASSERT_FAIL %s could not open .obj in VIEW_VISUAL_PREVIEW\n", name);
        viols++;
    } else {
        viols += vui_step_frame(s, name);
        Rect vp_r = {0};
        Rect div_r = {0};
        if (!vui_w15_find_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview"), 0, &vp_r) ||
            !vui_w15_find_node(s, NOTE_WT_SPLIT_BAR, STR("vis_preview_split"), 0, &div_r)) {
            vui_printf(1, "ASSERT_FAIL %s .obj 3D preview or split bar missing\n", name);
            viols++;
        } else {
            i32 orig_vp_w = vp_r.w;
            i32 dy = div_r.y + div_r.h / 2;
            s->inp.mouse_x = div_r.x + div_r.w / 2;
            s->inp.mouse_y = dy;
            s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
            s->inp.btn_down[OS_MBTN_LEFT] = 1;
            viols += vui_step_frame(s, name);
            s->inp.mouse_x = div_r.x + div_r.w / 2 + 120;
            viols += vui_step_frame(s, name);
            s->inp.btn_down[OS_MBTN_LEFT] = 0;
            viols += vui_step_frame(s, name);
            Rect vp_r2 = {0};
            Rect div_r2 = {0};
            if (!vui_w15_find_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview"), 0, &vp_r2) ||
                vp_r2.w > orig_vp_w - 80) {
                vui_printf(1, "ASSERT_FAIL %s vis_preview_split drag failed (orig=%d after=%d)\n",
                           name, orig_vp_w, vp_r2.w);
                viols++;
            }
            if (vui_w15_find_node(s, NOTE_WT_SPLIT_BAR, STR("vis_preview_split"), 0, &div_r2)) {
                s->now_sec += 0.6;
                i32 rx = div_r2.x + div_r2.w / 2;
                viols += vui_click(s, name, rx, dy, OS_MBTN_LEFT);
                s->now_sec += 0.12;
                viols += vui_click(s, name, rx, dy, OS_MBTN_LEFT);
                Rect vp_rst = {0};
                if (!vui_w15_find_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview"), 0, &vp_rst) ||
                    i32_abs(vp_rst.w - orig_vp_w) > 4) {
                    vui_printf(1, "ASSERT_FAIL %s vis_preview_split double-click reset failed (orig=%d rst=%d)\n",
                               name, orig_vp_w, vp_rst.w);
                    viols++;
                }
            }
        }
    }

    /* 4. Click File -> Recent Files... with codec files in recent[] (regression for probe_meta UAF) */
    note_app_toggle_popover(app, POP_MENU_FILE);
    viols += vui_step_frame(s, name);
    viols += vui_click_widget(s, name, STR("Recent Files\xE2\x80\xA6"));
    viols += vui_step_frame(s, name);
    if (app->popover != POP_RECENT) {
        vui_printf(1, "ASSERT_FAIL %s File->Recent Files did not open POP_RECENT (pop=%d)\n",
                   name, (i32)app->popover);
        viols++;
    }
    note_app_close_popover(app, 0);
    viols += vui_step_frame(s, name);

    if (si >= 0 && si < app->tab_count) note_app_close_tab(app, si, 1);
    if (gi >= 0 && gi < app->tab_count) note_app_close_tab(app, gi, 1);
    (void)os_fs_remove(stl_path);
    (void)os_fs_remove(glb_path);
    scratch_end(sc);
    return viols;
}

/* ---- 5. w24_multicursor_fold_banner ---- */

static i32 vui_scen_w24_multicursor_fold_banner(VuiSession *s, const char *name) {
    static const char kDemoC[] =
        "/* Wave 24 multi-cursor & fold demo */\n"
        "static int compute(int val) {\n"
        "    int acc = val + 1;\n"
        "    if (acc > 0) {\n"
        "        acc = acc + val;\n"
        "    }\n"
        "    return acc;\n"
        "}\n"
        "int entry(void) {\n"
        "    int val = compute(7);\n"
        "    return val;\n"
        "}\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    app->show_dir_browser = 0;
    app->show_minimap = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 0;
    os_fs_mkdir_p(app->config_dir);

    ArenaTemp sc = scratch_begin(0, 0);
    char *c_path = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_fmt(c_path, PATH_CAP, "%s/w24_demo.c", app->config_dir);
    if (!os_fs_write_file_atomic(c_path, (const u8 *)kDemoC, (isize)sizeof(kDemoC) - 1)) {
        vui_printf(1, "ASSERT_FAIL %s could not write temp C fixture\n", name);
        scratch_end(sc);
        return 1;
    }

    i32 ci = note_app_open_path_ex(app, c_path, 0, 0);
    NoteTab *tab = (ci >= 0 && ci < app->tab_count) ? &app->tabs[ci] : 0;
    if (!tab) {
        vui_printf(1, "ASSERT_FAIL %s could not open w24_demo.c\n", name);
        (void)os_fs_remove(c_path);
        scratch_end(sc);
        return 1;
    }

    app->focus = FOCUS_EDITOR;
    viols += vui_step_frame(s, name);

    /* Add multi-cursors via Ctrl+D (next occurrence of 'val') */
    i64 l1 = doc_offset_from_line(&tab->doc, 1);
    doc_move_cursor(&tab->doc, l1 + 23, 0);
    vui_send_key(s, OS_KEY_D, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_D, OS_MOD_CTRL);
    viols += vui_step_frame(s, name);
    if (note_mc_count(tab) < 2) {
        vui_printf(1, "ASSERT_FAIL %s Ctrl+D did not add secondary cursor (cnt=%d)\n",
                   name, note_mc_count(tab));
        viols++;
    }

    /* Add vertical cursors via Ctrl+Alt+Down */
    note_mc_clear(tab);
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, 2) + 4, 0);
    vui_send_key(s, OS_KEY_DOWN, OS_MOD_CTRL | OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    vui_send_key(s, OS_KEY_DOWN, OS_MOD_CTRL | OS_MOD_ALT);
    viols += vui_step_frame(s, name);
    if (note_mc_count(tab) != 3) {
        vui_printf(1, "ASSERT_FAIL %s Ctrl+Alt+Down expected 3 cursors, got %d\n",
                   name, note_mc_count(tab));
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);
    note_mc_clear(tab);

    /* Collapse code fold on line 1 (verifying gutter chevrons & ellipsis pill) */
    doc_move_cursor(&tab->doc, l1, 0);
    note_fold_toggle_cur(app, tab);
    viols += vui_step_frame(s, name);
    const NoteTabV3Ext *ext_ro = note_tab_v3_get(tab);
    if (!ext_ro || !ext_ro->fold.any_collapsed || !note_fold_line_is_hidden(tab, 2) ||
        note_fold_line_is_hidden(tab, 1)) {
        vui_printf(1, "ASSERT_FAIL %s code fold did not collapse line 1 region\n", name);
        viols++;
    }
    viols += vui_w15_step_light_dark(s, name);

    /* External-change file banner (Reload / Compare / Keep Mine) */
    tab->disk_changed_warned = 1;
    app->fast_paint.valid = 0;
    viols += vui_step_frame(s, name);
    if (!vui_has_widget_node(s, NOTE_WT_CHROME_BAR, STR("file_banner"))) {
        vui_printf(1, "ASSERT_FAIL %s external-change file_banner missing\n", name);
        viols++;
    }
    viols += vui_w15_hover_widget(s, name, STR("Reload"), 0.0);
    viols += vui_w15_hover_widget(s, name, STR("Compare"), 0.0);
    viols += vui_w15_hover_widget(s, name, STR("Keep Mine"), 0.0);
    viols += vui_w15_step_light_dark(s, name);
    viols += vui_click_widget(s, name, STR("Keep Mine"));
    if (tab->disk_changed_warned != 0) {
        vui_printf(1, "ASSERT_FAIL %s Keep Mine did not clear disk_changed_warned\n", name);
        viols++;
    }

    /* Recovery banner (recovery_active = 1 -> Keep / Discard & Reload) */
    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (ext) ext->recovery_active = 1;
    app->fast_paint.valid = 0;
    viols += vui_step_frame(s, name);
    if (!vui_has_widget_node(s, NOTE_WT_CHROME_BAR, STR("file_banner"))) {
        vui_printf(1, "ASSERT_FAIL %s recovery file_banner missing\n", name);
        viols++;
    }
    viols += vui_w15_hover_widget(s, name, STR("Discard & Reload"), 0.0);
    viols += vui_w15_hover_widget(s, name, STR("Keep"), 0.0);
    viols += vui_w15_step_light_dark(s, name);
    viols += vui_click_widget(s, name, STR("Keep"));
    if (ext && ext->recovery_active != 0) {
        vui_printf(1, "ASSERT_FAIL %s Keep did not clear recovery_active\n", name);
        viols++;
    }

    note_fold_all(app, tab, 0);
    if (ci >= 0 && ci < app->tab_count) note_app_close_tab(app, ci, 1);
    (void)os_fs_remove(c_path);
    scratch_end(sc);
    return viols;
}

/* ---- 6. w24_spell_and_folder_search ---- */

static i32 vui_scen_w24_spell_and_folder_search(VuiSession *s, const char *name) {
    static const char kProseMd[] =
        "# Weekly Review\n"
        "\n"
        "We should recieve teh final draft before Friday.\n"
        "Also verify WAVE24_FOLDER_HIT across project files.\n";
    static const char kHelperC[] =
        "/* WAVE24_FOLDER_HIT in helper */\n"
        "int helper_fn(void) { return 42; }\n";

    i32 viols = 0;
    NoteApp *app = s->app;
    app->show_dir_browser = 0;
    app->show_minimap = 0;
    app->show_line_numbers = 1;
    app->word_wrap = 0;
    app->wide_margin = NOTE_MARGIN_OFF;

    ArenaTemp sc = scratch_begin(0, 0);
    char *proj_dir = arena_push_raw(sc.arena, char, PATH_CAP);
    char *md_path = arena_push_raw(sc.arena, char, PATH_CAP);
    char *c_path = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_fmt(proj_dir, PATH_CAP, "%s/w24_proj", app->config_dir);
    os_fs_mkdir_p(proj_dir);
    cstr_fmt(md_path, PATH_CAP, "%s/notes.md", proj_dir);
    cstr_fmt(c_path, PATH_CAP, "%s/helper.c", proj_dir);

    if (!os_fs_write_file_atomic(md_path, (const u8 *)kProseMd, (isize)sizeof(kProseMd) - 1) ||
        !os_fs_write_file_atomic(c_path, (const u8 *)kHelperC, (isize)sizeof(kHelperC) - 1)) {
        vui_printf(1, "ASSERT_FAIL %s could not write spell/folder fixtures\n", name);
        scratch_end(sc);
        return 1;
    }

    i32 mi = note_app_open_path_ex(app, md_path, 0, 0);
    NoteTab *tab = (mi >= 0 && mi < app->tab_count) ? &app->tabs[mi] : 0;
    if (!tab) {
        vui_printf(1, "ASSERT_FAIL %s could not open notes.md\n", name);
        (void)os_fs_remove(md_path);
        (void)os_fs_remove(c_path);
        scratch_end(sc);
        return 1;
    }
    tab->md_wysiwyg = 0;
    app->spell_check = 1;
    app->focus = FOCUS_EDITOR;
    viols += vui_step_frame(s, name);

    /* Right-click directly on misspelled 'recieve' (line 2, cols 10..17) */
    Rect er = app->anchors.editor_rect;
    i32 fpx = app->editor_font_size;
    i32 lh = os_font_metrics(OS_FONT_MONO, fpx).line_height + 4;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    i32 fold_extra = (ext && ext->fold.count > 0) ? 12 : 0;
    i32 gutter_w = vui_ed_gutter_w(app, tab) + fold_extra;
    i32 word_x = er.x + gutter_w + 8 + os_text_width(OS_FONT_MONO, fpx, STR("We should rec"));
    i32 word_y = er.y + 6 + 2 * lh + lh / 2;

    viols += vui_click(s, name, word_x, word_y, OS_MBTN_RIGHT);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (app->popover != POP_CONTEXT || app->ctx_kind != CTX_EDITOR ||
        !v3 || !v3->ctx_has_spell || v3->ctx_spell_sug_count <= 0) {
        vui_printf(1, "ASSERT_FAIL %s right-click on 'recieve' did not open spell CTX_EDITOR (pop=%d ctx=%d spell=%d sugs=%d)\n",
                   name, (i32)app->popover, (i32)app->ctx_kind,
                   v3 ? v3->ctx_has_spell : 0, v3 ? v3->ctx_spell_sug_count : 0);
        viols++;
    } else {
        viols += vui_w15_hover_widget(s, name, STR("receive"), 0.0);
        viols += vui_w15_hover_widget(s, name, STR("Add to Dictionary"), 0.0);
        viols += vui_w15_hover_widget(s, name, STR("Ignore Word"), 0.0);
        viols += vui_w15_step_light_dark(s, name);
        viols += vui_click_widget(s, name, STR("receive"));
        if (app->popover != POP_NONE) {
            vui_printf(1, "ASSERT_FAIL %s CTX_EDITOR did not close after picking suggestion\n", name);
            viols++;
        }
    }

    /* Open docked Folder Search Panel via CMD_FIND_IN_FOLDER */
    (void)note_cmd_exec(app, CMD_FIND_IN_FOLDER, s->now_sec);
    viols += vui_step_frame(s, name);
    if (!app->show_search_panel || !vui_has_widget_node(s, NOTE_WT_DOCK_PANEL, STR("proj_search_panel"))) {
        vui_printf(1, "ASSERT_FAIL %s proj_search_panel dock did not open\n", name);
        viols++;
    } else {
        viols += vui_send_text(s, name, STR("WAVE24_FOLDER_HIT"));
        for (i32 w = 0; w < 8; ++w) {
            viols += vui_step_frame(s, name);
        }
        viols += vui_w15_hover_widget(s, name, STR("Folder"), 0.0);
        viols += vui_w15_hover_widget(s, name, STR("Open Tabs"), 0.0);
        viols += vui_w15_hover_widget(s, name, STR("Aa"), 0.0);
        viols += vui_w15_hover_widget(s, name, STR("W"), 0.0);
        viols += vui_w15_step_light_dark(s, name);
        vui_send_key(s, OS_KEY_ESCAPE, 0);
        viols += vui_step_frame(s, name);
    }

    app->spell_check = 0;
    if (mi >= 0 && mi < app->tab_count) note_app_close_tab(app, mi, 1);
    (void)os_fs_remove(c_path);
    (void)os_fs_remove(md_path);
    scratch_end(sc);
    return viols;
}

static i32 vui_scen_svg_pan_zoom_bg_picker(VuiSession *s, const char *name) {
    static const char kSvg[] =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 200 160\" style=\"background:#111827\" color=\"#38bdf8\">"
        "<defs><style>.c { fill: url(#g1); stroke: currentColor; stroke-width: 2; }</style>"
        "<linearGradient id=\"g1\" x1=\"0%\" y1=\"0%\" x2=\"100%\" y2=\"100%\">"
        "<stop offset=\"0%\" stop-color=\"#1e293b\"/><stop offset=\"100%\" stop-color=\"#334155\"/></linearGradient>"
        "<circle id=\"d\" cx=\"0\" cy=\"0\" r=\"10\" fill=\"#34d399\"/></defs>"
        "<rect class=\"c\" x=\"10\" y=\"10\" width=\"180\" height=\"140\" rx=\"10\"/>"
        "<path d=\"M60 80 A24 24 0 01108 80 A24 24 0 1160 80 Z\" fill=\"#fbbf24\"/>"
        "<use href=\"#d\" x=\"140\" y=\"80\"/></svg>";
    NoteApp *app = s->app;
    i32 viols = 0;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/rich.svg",
                                     "rich.svg", SYN_LANG_XML, 0, STR(kSvg));
    if (!tab || !note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW)) {
        vui_printf(1, "ASSERT_FAIL %s could not open .svg in VIEW_VISUAL_PREVIEW\n", name);
        return 1;
    }
    i64 orig_bytes = tab->doc.total_bytes;
    viols += vui_step_frame(s, name);
    if (!vui_has_widget_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview")) ||
        !vui_has_widget_node(s, NOTE_WT_FORMAT_BAR, STR("vis_svg_bar"))) {
        vui_printf(1, "ASSERT_FAIL %s SVG preview or subbar missing\n", name);
        viols++;
    }

    /* Exercise +, -, 1:1, Fit subbar controls */
    viols += vui_click_widget(s, name, STR("+"));
    viols += vui_click_widget(s, name, STR("-"));
    viols += vui_click_widget(s, name, STR("1:1"));
    viols += vui_click_widget(s, name, STR("Fit"));

    /* Wheel zoom & pan drag inside vis_preview body */
    Rect vp_r = {0};
    if (vui_w15_find_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview"), 0, &vp_r)) {
        i32 cx = vp_r.x + vp_r.w / 2;
        i32 cy = vp_r.y + vp_r.h / 2;
        s->inp.mouse_x = cx;
        s->inp.mouse_y = cy;
        s->inp.scroll_y = -2.0f;
        viols += vui_step_frame(s, name);
        s->inp.scroll_y = 0.0f;
        s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
        s->inp.btn_down[OS_MBTN_LEFT] = 1;
        viols += vui_step_frame(s, name);
        s->inp.mouse_x = cx + 30;
        s->inp.mouse_y = cy + 20;
        viols += vui_step_frame(s, name);
        s->inp.btn_down[OS_MBTN_LEFT] = 0;
        viols += vui_step_frame(s, name);
        /* Press 'f' to fit — must NOT type 'f' into the .svg editor */
        vui_send_key(s, OS_KEY_F, 0);
        viols += vui_step_frame(s, name);
    }

    /* Open Bg dropdown, hover options for live preview, open Custom color picker */
    viols += vui_w19_pick_3d_dropdown(s, name, STR("Bg: SVG"), STR("Alpha Tiles"));
    viols += vui_w19_pick_3d_dropdown(s, name, STR("Bg: Alpha"), STR("White"));
    viols += vui_w19_pick_3d_dropdown(s, name, STR("Bg: White"), STR("Dark"));
    viols += vui_click_widget(s, name, STR("Bg: Dark"));
    viols += vui_step_frame(s, name);
    viols += vui_click_widget(s, name, STR("Custom\xE2\x80\xA6"));
    viols += vui_step_frame(s, name);
    if (!vui_has_widget_node(s, NOTE_WT_POPOVER, STR("svg_color_picker"))) {
        vui_printf(1, "ASSERT_FAIL %s svg_color_picker popover did not open\n", name);
        viols++;
    } else {
        viols += vui_w15_step_light_dark(s, name);
        viols += vui_click_widget(s, name, STR("Done"));
        viols += vui_step_frame(s, name);
    }

    if (tab->doc.total_bytes != orig_bytes) {
        vui_printf(1, "ASSERT_FAIL %s SVG preview keys leaked into editor (%lld vs %lld)\n",
                   name, tab->doc.total_bytes, orig_bytes);
        viols++;
    }
    return viols;
}

static i32 vui_scen_w19_3d_pick_and_focus(VuiSession *s, const char *name) {
    static const char kMultiObj[] =
        "o LeftCube\n"
        "v -2.6 -0.5 -0.5\nv -1.6 -0.5 -0.5\nv -1.6 0.5 -0.5\nv -2.6 0.5 -0.5\n"
        "v -2.6 -0.5 0.5\nv -1.6 -0.5 0.5\nv -1.6 0.5 0.5\nv -2.6 0.5 0.5\n"
        "f 1 2 3 4\nf 5 8 7 6\nf 1 5 6 2\nf 2 6 7 3\nf 3 7 8 4\nf 4 8 5 1\n"
        "o RightPyramid\n"
        "v 1.5 -0.5 -0.6\nv 2.7 -0.5 -0.6\nv 2.7 -0.5 0.6\nv 1.5 -0.5 0.6\nv 2.1 0.9 0.0\n"
        "f 9 12 11 10\nf 9 10 13\nf 10 11 13\nf 11 12 13\nf 12 9 13\n";
    NoteApp *app = s->app;
    i32 viols = 0;
    NoteTab *tab = vui_tbl_setup_tab(app, "/tmp/notedesk_vui_demo/multi.obj",
                                     "multi.obj", SYN_LANG_OBJ, 0, STR(kMultiObj));
    if (!tab || !note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW)) {
        vui_printf(1, "ASSERT_FAIL %s could not open multi.obj in VIEW_VISUAL_PREVIEW\n", name);
        return 1;
    }
    i64 orig_bytes = tab->doc.total_bytes;
    viols += vui_step_frame(s, name);

    Rect vp_r = {0};
    if (vui_w15_find_node(s, NOTE_WT_VIS_PREVIEW, STR("vis_preview"), 0, &vp_r)) {
        /* Click right side of 3D viewport to pick RightPyramid, then press Z to focus */
        i32 px = vp_r.x + (vp_r.w * 2) / 3;
        i32 py = vp_r.y + vp_r.h / 2;
        viols += vui_click(s, name, px, py, OS_MBTN_LEFT);
        s->inp.mouse_x = px;
        s->inp.mouse_y = py;
        vui_send_key(s, OS_KEY_Z, 0);
        for (i32 k = 0; k < 6; ++k) viols += vui_step_frame(s, name);
        viols += vui_click_widget(s, name, STR("Focus"));
        for (i32 k = 0; k < 4; ++k) viols += vui_step_frame(s, name);
        vui_send_key(s, OS_KEY_F, OS_MOD_SHIFT);
        viols += vui_step_frame(s, name);
        vui_send_key(s, OS_KEY_ESCAPE, 0);
        viols += vui_step_frame(s, name);
    }
    viols += vui_click_widget(s, name, STR("Reset"));
    viols += vui_w15_step_light_dark(s, name);
    if (tab->doc.total_bytes != orig_bytes) {
        vui_printf(1, "ASSERT_FAIL %s 3D focus keys leaked into .obj editor (%lld vs %lld)\n",
                   name, tab->doc.total_bytes, orig_bytes);
        viols++;
    }
    return viols;
}

static i32 vui_scen_recent_pin_and_viewstate(VuiSession *s, const char *name) {
    NoteApp *app = s->app;
    i32 viols = 0;
    const char *base_dir = app->cache_dir[0] ? app->cache_dir : "/tmp/notedesk_vui_demo";
    (void)os_fs_mkdir_p(base_dir);
    char *paths = (char *)os_mem_calloc(3u, PATH_CAP);
    if (!paths) return 1;
    char *p1 = paths;
    char *p2 = paths + PATH_CAP;
    char *p3 = paths + PATH_CAP * 2;
    cstr_fmt(p1, PATH_CAP, "%s/rec_one.txt", base_dir);
    cstr_fmt(p2, PATH_CAP, "%s/rec_two.txt", base_dir);
    cstr_fmt(p3, PATH_CAP, "%s/rec_three.txt", base_dir);
    {
        ArenaTemp wsc = scratch_begin(0, 0);
        char *buf = arena_push(wsc.arena, char, 8192);
        StrBuf sb = sb_from_buf(buf, 8192);
        for (i32 i = 0; i < 160; ++i) sb_fmt(&sb, "Recent scroll test line %03d\n", i + 1);
        (void)os_fs_write_file_atomic(p1, (const u8 *)sb.buf, sb.len);
        (void)os_fs_write_file_atomic(p2, (const u8 *)sb.buf, sb.len);
        (void)os_fs_write_file_atomic(p3, (const u8 *)sb.buf, sb.len);
        scratch_end(wsc);
    }

    app->recent_count = 0;
    (void)note_app_open_path_ex(app, p1, 0, 0);
    NoteTab *t = note_app_active_tab(app);
    if (t) t->top_line = 64;
    (void)note_app_open_path_ex(app, p2, 0, 1);
    (void)note_app_open_path_ex(app, p3, 0, 1);
    viols += vui_step_frame(s, name);
    note_app_toggle_popover(app, POP_RECENT);
    viols += vui_step_frame(s, name);
    UiVRect pin_r = {0};
    i32 pin_cnt = 0;
    for (i32 i = 1; i <= s->verify->node_count; ++i) {
        const UiWidgetNode *nd = &s->verify->nodes[i];
        if (nd->type_id == (u16)NOTE_WT_RECENT_PIN) {
            pin_cnt++;
            if (pin_cnt == 3) pin_r = nd->rect;
        }
    }
    if (pin_cnt < 3 || pin_r.w <= 0 || pin_r.h <= 0) {
        vui_printf(1, "ASSERT_FAIL %s expected >= 3 recent pin buttons (got %d)\n", name, pin_cnt);
        viols++;
    } else {
        viols += vui_click(s, name, pin_r.x + pin_r.w / 2, pin_r.y + pin_r.h / 2, OS_MBTN_LEFT);
        if (app->popover != POP_RECENT || !app->recent[0].pinned || !cstr_eq(app->recent[0].path, p1)) {
            vui_printf(1, "ASSERT_FAIL %s star click did not pin rec_one.txt to top\n", name);
            viols++;
        }
        viols += vui_w15_step_light_dark(s, name);
    }
    note_app_close_popover(app, 0);
    (void)note_app_open_path_ex(app, p1, 0, 1);
    viols += vui_step_frame(s, name);
    t = note_app_active_tab(app);
    if (!t || t->top_line != 64) {
        vui_printf(1, "ASSERT_FAIL %s rec_one.txt scroll top_line=%lld want 64\n", name, t ? t->top_line : -1LL);
        viols++;
    }
    note_app_toggle_popover(app, POP_SESSIONS);
    viols += vui_step_frame(s, name);
    if (!vui_has_widget_node(s, NOTE_WT_POPOVER, STR("sessions_popover"))) {
        vui_printf(1, "ASSERT_FAIL %s sessions_popover did not open\n", name);
        viols++;
    } else {
        viols += vui_send_text(s, name, STR("vui_demo"));
        viols += vui_click_widget(s, name, STR("Save"));
        viols += vui_w15_step_light_dark(s, name);
        viols += vui_click_widget(s, name, STR("Open Session"));
        if (app->quit_requested || app->tab_count < 1) {
            vui_printf(1, "ASSERT_FAIL %s reload session quit=%d tabs=%d\n", name, app->quit_requested, app->tab_count);
            viols++;
        }
        (void)note_named_sess_delete(app, STR("vui_demo"));
    }
    note_app_close_popover(app, 0);
    i32 miss_ti = note_app_open_missing_tab(app, "/nonexistent/missing_file.c", 0, 0, "vui_demo");
    if (miss_ti >= 0) {
        app->active_tab = miss_ti;
        viols += vui_w15_step_light_dark(s, name);
        note_app_close_tab(app, miss_ti, 1);
    }
    viols += vui_step_frame(s, name);
    if (app->tab_count >= 3) {
        i32 st = app->active_tab;
        s->inp.mouse_x = 40;
        s->inp.mouse_y = 10;
        s->inp.scroll_y = 1.0f;
        viols += vui_step_frame(s, name);
        if (app->active_tab != (st + 1) % app->tab_count) {
            vui_printf(1, "ASSERT_FAIL %s tab wheel\n", name);
            viols++;
        }
        s->inp.mouse_x = 300;
        s->inp.mouse_y = 300;
        s->inp.mods = OS_MOD_ALT;
        s->inp.scroll_y = -1.0f;
        viols += vui_step_frame(s, name);
        s->inp.mods = 0;
        if (app->active_tab != st) {
            vui_printf(1, "ASSERT_FAIL %s Alt+Wheel\n", name);
            viols++;
        }
        vui_send_key(s, OS_KEY_1, OS_MOD_CTRL);
        viols += vui_step_frame(s, name);
        b32 ok_1 = (app->active_tab == 0);
        vui_send_key(s, OS_KEY_9, OS_MOD_CTRL);
        viols += vui_step_frame(s, name);
        b32 ok_9 = (app->active_tab == app->tab_count - 1);
        vui_send_key(s, OS_KEY_PAGE_UP, OS_MOD_CTRL);
        viols += vui_step_frame(s, name);
        if (!ok_1 || !ok_9 || app->active_tab != app->tab_count - 2) {
            vui_printf(1, "ASSERT_FAIL %s tab chords\n", name);
            viols++;
        }
    }
    os_mem_free(paths);
    return viols;
}

static i32 vui_run_w19_scenario(VuiSession *s, const char *name, b32 *out_matched) {
    *out_matched = 1;
    if (cstr_eq(name, "w19_i18n_japanese_live"))       return vui_scen_w19_i18n_japanese_live(s, name);
    if (cstr_eq(name, "w19_i18n_de_ru_layout"))        return vui_scen_w19_i18n_de_ru_layout(s, name);
    if (cstr_eq(name, "w19_ctx_image_menu"))           return vui_scen_w19_ctx_image_menu(s, name);
    if (cstr_eq(name, "w19_3d_viewer_modes"))          return vui_scen_w19_3d_viewer_modes(s, name);
    if (cstr_eq(name, "w24_multicursor_fold_banner"))  return vui_scen_w24_multicursor_fold_banner(s, name);
    if (cstr_eq(name, "w24_spell_and_folder_search"))  return vui_scen_w24_spell_and_folder_search(s, name);
    if (cstr_eq(name, "svg_pan_zoom_bg_picker"))       return vui_scen_svg_pan_zoom_bg_picker(s, name);
    if (cstr_eq(name, "w19_3d_pick_and_focus"))        return vui_scen_w19_3d_pick_and_focus(s, name);
    if (cstr_eq(name, "recent_pin_and_viewstate"))     return vui_scen_recent_pin_and_viewstate(s, name);
    *out_matched = 0;
    return 0;
}
