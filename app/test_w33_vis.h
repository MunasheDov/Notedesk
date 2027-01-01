#pragma once

/*
 * app/test_w33_vis.h — Wave 4C Visual Previews Unit Tests.
 *
 * Tests freestanding PNG export (signature, IHDR dimensions, IDAT, IEND),
 * DOT pan/zoom clamping & Fit reset, and note_vis_preview_wants_keys()
 * split-mode focus guard.
 */

static void test_w33_vis_png_export(void) {
    Arena *a = arena_create(MB(1));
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

    Str png = note_vis_export_png_bytes(a, fb, W33_PNG_STRIDE, sub);
    EXPECT(png.len > (isize)(W33_IHDR_OFF + W33_IEND_LEN));

    static const u8 kSig[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
    for (isize i = 0; i < 8; ++i) EXPECT(png.data[i] == kSig[i]);

    EXPECT(png.data[W33_IHDR_OFF + 4] == 'I');
    EXPECT(png.data[W33_IHDR_OFF + 5] == 'H');
    EXPECT(png.data[W33_IHDR_OFF + 6] == 'D');
    EXPECT(png.data[W33_IHDR_OFF + 7] == 'R');

    u32 pw = ((u32)png.data[W33_IHDR_W_OFF] << 24) | ((u32)png.data[W33_IHDR_W_OFF + 1] << 16) |
             ((u32)png.data[W33_IHDR_W_OFF + 2] << 8) | (u32)png.data[W33_IHDR_W_OFF + 3];
    u32 ph = ((u32)png.data[W33_IHDR_H_OFF] << 24) | ((u32)png.data[W33_IHDR_H_OFF + 1] << 16) |
             ((u32)png.data[W33_IHDR_H_OFF + 2] << 8) | (u32)png.data[W33_IHDR_H_OFF + 3];
    EXPECT(pw == (u32)W33_PNG_W);
    EXPECT(ph == (u32)W33_PNG_H);

    EXPECT(str_find(png, STR("IDAT")) > 0);
    EXPECT(str_find(png, STR("IEND")) > 0);

    Str bad = note_vis_export_png_bytes(a, fb, W33_PNG_STRIDE, rect_make(0, 0, 0, 0));
    EXPECT(bad.len == 0);
    arena_destroy(a);
}

static void test_w33_vis_dot_pan_zoom_fit(void) {
    NoteVisPreview *vp = (NoteVisPreview *)os_mem_calloc(1, sizeof(NoteVisPreview));
    EXPECT(vp != 0);
    if (!vp) return;

    EXPECT(note_dot_clamp_zoom(0.0f) == 1.0f);
    EXPECT(note_dot_clamp_zoom(-2.0f) == 1.0f);
    EXPECT(note_dot_clamp_zoom(SVG_ZOOM_MIN * 0.1f) == SVG_ZOOM_MIN);
    EXPECT(note_dot_clamp_zoom(SVG_ZOOM_MAX * 2.0f) == SVG_ZOOM_MAX);

    vp->svg_zoom = 2.5f;
    vp->svg_pan_x = 40.0f;
    vp->svg_pan_y = -25.0f;
    note_dot_fit(vp);
    EXPECT(vp->svg_zoom == 1.0f);
    EXPECT(vp->svg_pan_x == 0.0f);
    EXPECT(vp->svg_pan_y == 0.0f);
    os_mem_free(vp);
}

static void test_w33_vis_wants_keys_split_guard(void) {
    NoteTab *tab = (NoteTab *)os_mem_calloc(1, sizeof(NoteTab));
    NoteVisPreview *vp = (NoteVisPreview *)os_mem_calloc(1, sizeof(NoteVisPreview));
    EXPECT(tab != 0 && vp != 0);
    if (!tab || !vp) {
        os_mem_free(tab);
        os_mem_free(vp);
        return;
    }

    tab->vis_preview = vp;
    tab->doc.is_binary = 0;
    vp->kind = VIS_KIND_DOT;
    vp->last_body_r = rect_make(100, 100, 300, 300);
    vp->preview_focused = 0;

    OS_Input inp = {0};
    inp.mouse_x = 200;
    inp.mouse_y = 200;
    inp.key_count = 1;
    inp.keys[0].key = OS_KEY_F;
    inp.keys[0].mods = 0u;

    /* In split mode (!is_binary), hovering without focus MUST NOT steal 'F'. */
    EXPECT(!note_vis_preview_wants_keys(tab, &inp));

    /* When preview is focused, 'F' IS claimed. */
    vp->preview_focused = 1;
    EXPECT(note_vis_preview_wants_keys(tab, &inp));

    os_mem_free(vp);
    os_mem_free(tab);
}

static void run_w33_vis_tests(void) {
    test_w33_vis_png_export();
    test_w33_vis_dot_pan_zoom_fit();
    test_w33_vis_wants_keys_split_guard();
}
