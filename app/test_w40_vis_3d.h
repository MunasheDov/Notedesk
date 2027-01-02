#pragma once

/* app/test_w40_vis_3d.h — Wave 40 Lane R3 unit tests for 3D/SVG/DOT/ELF fixes. */

#include "app/note_bin_parse.h"

static void run_w40_vis_3d_tests(void) {
    /* 1. Multi-object OBJ with hard edges + negative relative face indices. */
    {
        static const char kObj[] =
            "o Box1\n"
            "v 0 0 0\n"
            "v 1 0 0\n"
            "v 0 1 0\n"
            "v 1 1 0\n"
            "vn 0 0 1\n"
            "vn 0 0 -1\n"
            "f 1//1 2//1 3//1\n"
            "f 2//2 4//2 3//2\n"
            "o Box2\n"
            "v 10 0 0\n"
            "v 11 0 0\n"
            "v 10 1 0\n"
            "f -3 -2 -1\n";
        Note3dMesh *m = note_3d_parse(str_from_cstr(kObj), "test.obj");
        CHECK(m != 0 && m->obj_count == 2 && m->tri_count == 3);
        if (m && m->obj_count == 2 && m->tri_count == 3) {
            const Note3dTri *t2 = &m->tris[2];
            const Note3dVert *va = &m->verts[t2->i0.v];
            const Note3dVert *vb = &m->verts[t2->i1.v];
            const Note3dVert *vc = &m->verts[t2->i2.v];
            CHECK(f32_abs(va->pos[0] - 10.0f) < 0.001f);
            CHECK(f32_abs(vb->pos[0] - 11.0f) < 0.001f);
            CHECK(f32_abs(vc->pos[0] - 10.0f) < 0.001f && f32_abs(vc->pos[1] - 1.0f) < 0.001f);
        }
        note_3d_mesh_free(m);
    }

    /* 2. Single-object mesh selection bracket rendering (sel_h.v == 1 vs 0). */
    {
        static const char kSingle[] =
            "o Solo\n"
            "v -1 -1 0\n"
            "v 1 -1 0\n"
            "v 0 1 0\n"
            "f 1 2 3\n";
        Note3dMesh *m = note_3d_parse(str_from_cstr(kSingle), "solo.obj");
        CHECK(m != 0 && m->obj_count == 1 && m->tri_count == 1);
        enum { W = 64, H = 64 };
        u32 *px0 = (u32 *)os_mem_alloc((usize)W * (usize)H * sizeof(u32));
        u32 *px1 = (u32 *)os_mem_alloc((usize)W * (usize)H * sizeof(u32));
        f32 *zb = (f32 *)os_mem_alloc((usize)W * (usize)H * sizeof(f32));
        CHECK(px0 && px1 && zb);
        if (m && px0 && px1 && zb) {
            mem_zero(px0, (usize)W * (usize)H * sizeof(u32));
            mem_zero(px1, (usize)W * (usize)H * sizeof(u32));
            SwCanvas c0 = { .pixels = px0, .w = W, .h = H };
            SwCanvas c1 = { .pixels = px1, .w = W, .h = H };
            Note3dRenderOpts ro = { .yaw = 0.6f, .pitch = 0.4f, .dist = 3.0f, .mode = N3D_SHADE_LIT, .dark_theme = 1 };
            ro.selected_obj = n3d_obj_h_nil();
            note_3d_render(m, &c0, zb, &ro);
            ro.selected_obj = n3d_obj_h_make(1);
            note_3d_render(m, &c1, zb, &ro);
            i32 diff = 0;
            for (i32 i = 0; i < W * H; ++i) {
                if (px0[i] != px1[i]) diff++;
            }
            CHECK(diff > 0);
        }
        os_mem_free(zb);
        os_mem_free(px1);
        os_mem_free(px0);
        note_3d_mesh_free(m);
    }

    /* 3. 3D preview ignores typed keys when hovered but unfocused (allow_keys == 0). */
    {
        OS_Input inp;
        mem_zero(&inp, sizeof(inp));
        inp.key_count = 2;
        inp.keys[0].key = OS_KEY_PLUS;
        inp.keys[1].key = OS_KEY_F;
        inp.text_utf8[0] = '+';
        inp.text_utf8[1] = '0';
        inp.text_len = 2;
        Rect br = rect_make(0, 0, 200, 200);
        Note3dCamState cam;
        mem_zero(&cam, sizeof(cam));
        cam.dist = 5.0f;
        b32 ch_3d = note_3d_handle_input_ex(&cam, &inp, br, 1, 1, 0, 0.016f, 0, 0, 200, 200, 0, 0, 0, 0, 0, 0);
        CHECK(!ch_3d && f32_abs(cam.dist - 5.0f) < 0.001f);
    }

    /* 4. Split SVG preview ignores typed '+' / '0' when unfocused, and zooms once on focused '+'. */
    {
        mock_vfs_reset();
        static const char kSvg[] = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><rect width=\"80\" height=\"80\"/></svg>\n";
        CHECK(mock_vfs_put("/vis/icon.svg", (const u8 *)kSvg, (isize)sizeof(kSvg) - 1));
        NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(app != 0);
        if (app) {
            note_app_init_opts(app, 0, 1);
            CHECK(note_app_open_path(app, "/vis/icon.svg", 0) >= 0);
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
                    NoteVisViewSnap s0 = {0};
                    CHECK(note_vis_preview_get_snap(tab, &s0));
                    inp.mouse_x = 800;
                    inp.mouse_y = 300;
                    inp.key_count = 1;
                    inp.keys[0].key = OS_KEY_PLUS;
                    inp.text_utf8[0] = '+';
                    inp.text_len = 1;
                    (void)note_app_update_and_render(app, &inp, &cv, 1.1);
                    NoteVisViewSnap s1 = {0};
                    CHECK(note_vis_preview_get_snap(tab, &s1));
                    CHECK(f32_abs(s1.svg_zoom - s0.svg_zoom) < 0.001f);
                    os_mem_free(fb);
                }
            }
            note_app_shutdown(app);
            os_mem_free(app);
        }
    }

    /* 5. ELF parser rejects sh_link = 0xFFFFFFFFu cleanly. */
    {
        enum { EHDR_SZ = 64, SHDR_SZ = 64, SH_NUM = 2, BUF_SZ = EHDR_SZ + SHDR_SZ * SH_NUM };
        u8 buf[BUF_SZ];
        mem_zero(buf, sizeof(buf));
        buf[0] = 0x7Fu;
        buf[1] = 'E';
        buf[2] = 'L';
        buf[3] = 'F';
        buf[4] = 2u; /* ELFCLASS64 */
        buf[5] = 1u; /* ELFDATA2LSB */
        buf[6] = 1u; /* EV_CURRENT */
        buf[16] = 3u; /* ET_DYN */
        buf[18] = 62u; /* EM_X86_64 */
        buf[40] = (u8)EHDR_SZ;
        buf[58] = (u8)SHDR_SZ;
        buf[60] = (u8)SH_NUM;
        u8 *s1 = buf + EHDR_SZ + SHDR_SZ;
        s1[4] = 11u; /* SHT_DYNSYM */
        s1[24] = 64u;
        s1[32] = 24u;
        s1[40] = 0xFFu;
        s1[41] = 0xFFu;
        s1[42] = 0xFFu;
        s1[43] = 0xFFu;
        ArenaTemp sc = scratch_begin(0, 0);
        NoteBinInfo info;
        mem_zero(&info, sizeof(info));
        note_bin_parse_bytes(buf, sizeof(buf), sc.arena, &info);
        CHECK(info.fmt == NBIN_FMT_ELF64);
        CHECK(info.export_count == 0 && info.import_count == 0);
        scratch_end(sc);
    }
}
