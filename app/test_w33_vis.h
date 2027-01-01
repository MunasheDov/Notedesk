#pragma once

/*
 * app/test_w33_vis.h — Wave 4C Visual Previews Unit Tests.
 *
 * Tests freestanding PNG export (signature, IHDR dimensions, IDAT, IEND),
 * DOT zoom clamping, and note_vis_preview_wants_keys() split-mode focus guard.
 */

static void test_w33_vis_png_export(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    enum {
        W33_PNG_W      = 4,
        W33_PNG_H      = 3,
        W33_PNG_STRIDE = 6,
        W33_PNG_X      = 1,
        W33_PNG_Y      = 0,
        W33_IHDR_OFF   = 8,
        W33_IHDR_W_OFF = 16,
        W33_IHDR_H_OFF = 20,
        W33_IEND_LEN   = 12,
    };
    u32 fb[W33_PNG_STRIDE * W33_PNG_H];
    for (i32 i = 0; i < W33_PNG_STRIDE * W33_PNG_H; ++i) fb[i] = 0x00336699u;
    Rect sub = rect_make(W33_PNG_X, W33_PNG_Y, W33_PNG_W, W33_PNG_H);

    Str png = note_vis_export_png_bytes(sc.arena, fb, W33_PNG_STRIDE, sub);
    CHECK(png.len > (isize)(W33_IHDR_OFF + W33_IEND_LEN));

    static const u8 kSig[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    for (isize i = 0; i < 8; ++i) CHECK(png.data[i] == kSig[i]);

    CHECK(png.data[W33_IHDR_OFF + 4] == 'I');
    CHECK(png.data[W33_IHDR_OFF + 5] == 'H');
    CHECK(png.data[W33_IHDR_OFF + 6] == 'D');
    CHECK(png.data[W33_IHDR_OFF + 7] == 'R');

    u32 pw = ((u32)png.data[W33_IHDR_W_OFF] << 24) | ((u32)png.data[W33_IHDR_W_OFF + 1] << 16) |
             ((u32)png.data[W33_IHDR_W_OFF + 2] << 8) | (u32)png.data[W33_IHDR_W_OFF + 3];
    u32 ph = ((u32)png.data[W33_IHDR_H_OFF] << 24) | ((u32)png.data[W33_IHDR_H_OFF + 1] << 16) |
             ((u32)png.data[W33_IHDR_H_OFF + 2] << 8) | (u32)png.data[W33_IHDR_H_OFF + 3];
    CHECK(pw == (u32)W33_PNG_W);
    CHECK(ph == (u32)W33_PNG_H);

    CHECK(str_find_nocase_from(png, STR("IDAT"), 0) > 0);
    CHECK(str_find_nocase_from(png, STR("IEND"), 0) > 0);

    Str bad = note_vis_export_png_bytes(sc.arena, fb, W33_PNG_STRIDE, rect_make(0, 0, 0, 0));
    CHECK(bad.len == 0);
    scratch_end(sc);
}

static void test_w33_vis_dot_zoom_and_focus_guard(void) {
    CHECK(note_dot_clamp_zoom(0.0f) == 1.0f);
    CHECK(note_dot_clamp_zoom(-2.0f) == 1.0f);
    CHECK(note_dot_clamp_zoom(0.01f) == SVG_ZOOM_MIN);
    CHECK(note_dot_clamp_zoom(999.0f) == SVG_ZOOM_MAX);

    /* Split-mode .dot preview: hovering without focus must NOT steal bare 'F' key */
    mock_vfs_reset();
    static const char kDot[] = "digraph G { A -> B; B -> C; }\n";
    CHECK(mock_vfs_put("/vis/graph.dot", (const u8 *)kDot, (isize)sizeof(kDot) - 1));
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (app) {
        note_app_init_opts(app, 0, 1);
        CHECK(note_app_open_path(app, "/vis/graph.dot", 0) >= 0);
        NoteTab *tab = note_app_active_tab(app);
        CHECK(tab != 0);
        if (tab) {
            tab->view_id = VIEW_VISUAL_PREVIEW;
            u32 *fb = (u32 *)os_mem_calloc((usize)(960 * 600), sizeof(u32));
            CHECK(fb != 0);
            if (fb) {
                SwCanvas cv = {0};
                canvas_init(&cv, fb, 960, 600);
                OS_Input inp = {0};
                inp.focused = 1;
                inp.mouse_in_window = 1;
                (void)note_app_update_and_render(app, &inp, &cv, 1.0);
                note_vis_preview_clear_focus(tab);
                inp.mouse_x = 760;
                inp.mouse_y = 300;
                inp.key_count = 1;
                inp.keys[0].key = OS_KEY_F;
                inp.keys[0].mods = 0u;
                CHECK(!note_vis_preview_wants_keys(tab, &inp));
                os_mem_free(fb);
            }
        }
        note_app_shutdown(app);
        os_mem_free(app);
    }
    mock_vfs_reset();
}

static void run_w33_vis_tests(void) {
    test_w33_vis_png_export();
    test_w33_vis_dot_zoom_and_focus_guard();
}
