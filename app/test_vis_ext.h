#pragma once

/*
 * app/test_vis_ext.h — Unit Tests for Chained Sheet Formulas, SVG Rendering Fixes
 * (Arcs, Nonzero vs Evenodd, Gradients, <style>, <use>, display:none, currentColor,
 * Doc BG, Pan/Zoom/BG Modes), and 3D Multi-Object Picking & Camera Focus.
 */

#include "app/note_table_common.h"
#include "app/note_svg_preview.h"
#include "app/note_obj_preview.h"

enum {
    TVE_CANVAS_SZ     = 160,
    TVE_STL_HDR_BYTES = 80,
    TVE_STL_TRI_BYTES = 50,
    TVE_STL_COUNT_OFF = 80,
    TVE_STL_FIRST_TRI = 84,
    TVE_FOCUS_STEPS   = 40,
    TVE_HEX_BLUE_BG   = 0x112233u,
    TVE_HEX_RECT_BG   = 0x223344u,
    TVE_HEX_CUSTOM_BG = 0x336699u,
    TVE_COL_TOL       = 12,
    TVE_LUMA_DARK_CUT = 40,
    TVE_LUMA_LITE_CUT = 210,
};

static const f32 TVE_DT_STEP = 0.016f;

static b32 tve_px_near(u32 px, u8 r, u8 g, u8 b, i32 tol) {
    i32 pr = (i32)((px >> 16) & 0xFFu);
    i32 pg = (i32)((px >> 8) & 0xFFu);
    i32 pb = (i32)(px & 0xFFu);
    return (i32_abs(pr - (i32)r) <= tol &&
            i32_abs(pg - (i32)g) <= tol &&
            i32_abs(pb - (i32)b) <= tol) ? 1 : 0;
}

static void test_sheet_formula_chain(void) {
    NoteDoc doc = {0};
    doc_init(&doc);
    const char *csv =
        "Item,Qty,Price,Total\n"
        "Apples,5,2.50,=B2*C2\n"
        "Bread,2,4.00,=B3*C3\n"
        "Coffee,3,6.00,=B4*C4\n"
        "Subtotal,,,=SUM(D2:D4)\n"
        "Tax,,,=D5*0.08\n"
        "Grand,,,=D5+D6\n"
        "Cycle,,,=D8+1\n";
    doc_set_text_mem(&doc, str_from_cstr(csv));

    char out[64];
    Str res = note_sheet_eval_cell_pub(&doc, ',', STR("=B2*C2"), out, (isize)sizeof(out));
    CHECK(str_eq(res, STR("12.5")));
    res = note_sheet_eval_cell_pub(&doc, ',', STR("=SUM(D2:D4)"), out, (isize)sizeof(out));
    CHECK(str_eq(res, STR("38.5")));
    res = note_sheet_eval_cell_pub(&doc, ',', STR("=D5*0.08"), out, (isize)sizeof(out));
    CHECK(str_eq(res, STR("3.08")));
    res = note_sheet_eval_cell_pub(&doc, ',', STR("=D5+D6"), out, (isize)sizeof(out));
    CHECK(str_eq(res, STR("41.58")));
    /* Self-referential cycle must terminate safely at max depth without crashing */
    res = note_sheet_eval_cell_pub(&doc, ',', STR("=D8+1"), out, (isize)sizeof(out));
    CHECK(res.len > 0);
    doc_free(&doc);
}

static void test_svg_bugs_and_view(void) {
    u32 *px = (u32 *)os_mem_calloc((usize)TVE_CANVAS_SZ * (usize)TVE_CANVAS_SZ, sizeof(u32));
    CHECK(px != 0);
    SwCanvas c = {0};
    canvas_init(&c, px, TVE_CANVAS_SZ, TVE_CANVAS_SZ);

    /* 1. Nonzero vs Evenodd fill rule on self-intersecting 5-point star */
    const char *star_nz =
        "<svg viewBox=\"0 0 100 100\">"
        "<polygon fill=\"#ff0000\" points=\"50,5 65,95 5,38 95,38 35,95\"/>"
        "</svg>";
    NoteSvgDoc *doc = note_svg_doc_parse(str_from_cstr(star_nz));
    CHECK(doc != 0 && doc->shape_count == 1);
    NoteSvgViewOpts opt = { .zoom = 1.0f, .bg_mode = SVG_BG_WHITE, .dark_theme = 0 };
    NoteSvgStats st = {0};
    note_svg_doc_render(doc, &c, &opt, &st);
    u32 center_nz = px[(TVE_CANVAS_SZ / 2) * TVE_CANVAS_SZ + (TVE_CANVAS_SZ / 2)];
    CHECK(tve_px_near(center_nz, 255, 0, 0, TVE_COL_TOL));
    note_svg_doc_free(doc);

    const char *star_eo =
        "<svg viewBox=\"0 0 100 100\">"
        "<polygon fill=\"#ff0000\" fill-rule=\"evenodd\" points=\"50,5 65,95 5,38 95,38 35,95\"/>"
        "</svg>";
    doc = note_svg_doc_parse(str_from_cstr(star_eo));
    CHECK(doc != 0);
    note_svg_doc_render(doc, &c, &opt, &st);
    u32 center_eo = px[(TVE_CANVAS_SZ / 2) * TVE_CANVAS_SZ + (TVE_CANVAS_SZ / 2)];
    CHECK(tve_px_near(center_eo, 255, 255, 255, TVE_COL_TOL));
    note_svg_doc_free(doc);

    /* 2. Compact elliptical arc flags, linearGradient, <style>, <use>, display:none, currentColor, doc bg */
    const char *rich =
        "<svg viewBox=\"0 0 100 100\" style=\"background:#112233\" color=\"#00ff00\">"
        "<defs>"
        "  <style>.gbox { fill: url(#lg); } .hide { display: none; fill: #ff00ff; }</style>"
        "  <linearGradient id=\"lg\" x1=\"0%\" y1=\"0%\" x2=\"100%\" y2=\"0%\">"
        "    <stop offset=\"0%\" stop-color=\"#ff0000\"/>"
        "    <stop offset=\"100%\" stop-color=\"#0000ff\"/>"
        "  </linearGradient>"
        "  <circle id=\"u1\" cx=\"0\" cy=\"0\" r=\"10\" fill=\"currentColor\"/>"
        "</defs>"
        "<rect class=\"gbox\" x=\"10\" y=\"10\" width=\"80\" height=\"30\"/>"
        "<rect class=\"hide\" x=\"0\" y=\"0\" width=\"100\" height=\"100\"/>"
        "<path d=\"M20 70 A20 20 0 0160 70 A20 20 0 1120 70 Z\" fill=\"#ffff00\"/>"
        "<use href=\"#u1\" x=\"80\" y=\"75\"/>"
        "</svg>";
    doc = note_svg_doc_parse(str_from_cstr(rich));
    CHECK(doc != 0 && doc->has_doc_bg && doc->doc_bg_rgb == TVE_HEX_BLUE_BG);
    CHECK(doc->grad_count == 1 && doc->shape_count == 3); /* hidden rect skipped! */

    /* Auto bg honors SVG style="background:#112233" */
    opt.bg_mode = SVG_BG_AUTO;
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(st.has_doc_bg && st.doc_bg_rgb == TVE_HEX_BLUE_BG);
    CHECK(tve_px_near(px[2 * TVE_CANVAS_SZ + 2], 0x11, 0x22, 0x33, 2));

    /* Linear gradient left is red-dominant, right is blue-dominant */
    u32 gl = px[36 * TVE_CANVAS_SZ + 36];
    u32 gr = px[36 * TVE_CANVAS_SZ + 124];
    CHECK(((gl >> 16) & 0xFFu) > ((gl) & 0xFFu));
    CHECK(((gr) & 0xFFu) > ((gr >> 16) & 0xFFu));

    /* Compact arc circle center is yellow */
    u32 arc_px = px[110 * TVE_CANVAS_SZ + 68];
    CHECK(tve_px_near(arc_px, 255, 255, 0, TVE_COL_TOL));

    /* <use> with inherited currentColor is green */
    u32 use_px = px[116 * TVE_CANVAS_SZ + 124];
    CHECK(tve_px_near(use_px, 0, 255, 0, TVE_COL_TOL));

    /* Background override modes: White, Dark, Alpha Tiles, Custom */
    opt.bg_mode = SVG_BG_WHITE;
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(tve_px_near(px[2 * TVE_CANVAS_SZ + 2], 255, 255, 255, 2));

    opt.bg_mode = SVG_BG_DARK;
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK((((px[2 * TVE_CANVAS_SZ + 2] >> 16) & 0xFFu) < TVE_LUMA_DARK_CUT));

    opt.bg_mode = SVG_BG_CHECK;
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(px[2 * TVE_CANVAS_SZ + 2] != px[2 * TVE_CANVAS_SZ + (SVG_CHECK_CELL + 2)]);

    opt.bg_mode = SVG_BG_CUSTOM;
    opt.custom_bg_rgb = TVE_HEX_CUSTOM_BG;
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(tve_px_near(px[2 * TVE_CANVAS_SZ + 2], 0x33, 0x66, 0x99, 2));

    /* Zoom & Pan shift renders cleanly without NaN */
    opt.zoom = 2.0f;
    opt.pan_x = 30.0f;
    opt.pan_y = -15.0f;
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(st.fit_scale > 0.0f);
    note_svg_doc_free(doc);

    /* Root <rect width="100%" height="100%"> doc background detection */
    const char *root_bg =
        "<svg viewBox=\"0 0 100 100\"><rect width=\"100%\" height=\"100%\" fill=\"#223344\"/></svg>";
    doc = note_svg_doc_parse(str_from_cstr(root_bg));
    CHECK(doc != 0 && doc->has_doc_bg && doc->doc_bg_rgb == TVE_HEX_RECT_BG);
    note_svg_doc_free(doc);

    os_mem_free(px);
}

static void tve_write_f32_le(u8 *dst, f32 v) {
    u32 u = 0;
    mem_copy(&u, &v, sizeof(u));
    dst[0] = (u8)(u & 0xFFu);
    dst[1] = (u8)((u >> 8) & 0xFFu);
    dst[2] = (u8)((u >> 16) & 0xFFu);
    dst[3] = (u8)((u >> 24) & 0xFFu);
}

static void tve_write_stl_tri(u8 *dst, f32 ax, f32 ay, f32 az,
                              f32 bx, f32 by, f32 bz, f32 cx, f32 cy, f32 cz) {
    mem_zero(dst, TVE_STL_TRI_BYTES);
    tve_write_f32_le(dst + 12, ax);
    tve_write_f32_le(dst + 16, ay);
    tve_write_f32_le(dst + 20, az);
    tve_write_f32_le(dst + 24, bx);
    tve_write_f32_le(dst + 28, by);
    tve_write_f32_le(dst + 32, bz);
    tve_write_f32_le(dst + 36, cx);
    tve_write_f32_le(dst + 40, cy);
    tve_write_f32_le(dst + 44, cz);
}

static void test_3d_objects_pick_focus(void) {
    /* 1. Multi-object OBJ with 2 separated quads */
    const char *obj_src =
        "o LeftPanel\n"
        "v -3.0 -0.5 0.0\n"
        "v -1.5 -0.5 0.0\n"
        "v -1.5  0.5 0.0\n"
        "v -3.0  0.5 0.0\n"
        "f 1 2 3 4\n"
        "o RightPanel\n"
        "v  1.5 -0.5 0.0\n"
        "v  3.0 -0.5 0.0\n"
        "v  3.0  0.5 0.0\n"
        "v  1.5  0.5 0.0\n"
        "f 5 6 7 8\n";
    Note3dMesh *m = note_3d_parse(str_from_cstr(obj_src), "panels.obj");
    CHECK(m != 0 && m->obj_count == 2);
    CHECK(cstr_eq(m->objs[1].name, "LeftPanel") && m->objs[1].tri_count == 2);
    CHECK(cstr_eq(m->objs[2].name, "RightPanel") && m->objs[2].tri_count == 2);

    /* Front view (yaw=0, pitch=0): LeftPanel is on left side, RightPanel is on right side, center is gap */
    Note3dRenderOpts ro = {
        .yaw = 0.0f, .pitch = 0.0f, .dist = N3D_DEF_DIST,
        .mode = N3D_SHADE_LIT, .show_grid = 0, .dark_theme = 1,
    };
    N3dObjH hit_l = note_3d_pick_object(m, &ro, TVE_CANVAS_SZ, TVE_CANVAS_SZ, 44, TVE_CANVAS_SZ / 2);
    N3dObjH hit_c = note_3d_pick_object(m, &ro, TVE_CANVAS_SZ, TVE_CANVAS_SZ, TVE_CANVAS_SZ / 2, TVE_CANVAS_SZ / 2);
    N3dObjH hit_r = note_3d_pick_object(m, &ro, TVE_CANVAS_SZ, TVE_CANVAS_SZ, 116, TVE_CANVAS_SZ / 2);
    CHECK(n3d_obj_h_eq(hit_l, n3d_obj_h_make(1)));
    CHECK(n3d_obj_h_is_nil(hit_c));
    CHECK(n3d_obj_h_eq(hit_r, n3d_obj_h_make(2)));

    /* Focus camera onto RightPanel (obj handle 2) and tick smooth focus animation */
    Note3dCamState cam = {0};
    note_3d_cam_init(&cam);
    cam.yaw = 0.0f;
    cam.pitch = 0.0f;
    note_3d_cam_focus_obj(&cam, m, n3d_obj_h_make(2), 1);
    CHECK(cam.focus_anim == 1);
    for (i32 s = 0; s < TVE_FOCUS_STEPS && cam.focus_anim; ++s) {
        b32 anim = 0;
        (void)note_3d_cam_tick_focus(&cam, TVE_DT_STEP, &anim);
    }
    CHECK(cam.focus_anim == 0);
    CHECK(cam.target[0] > 0.5f);
    CHECK(cam.dist < N3D_DEF_DIST);

    /* Now center pixel hits RightPanel because camera is focused squarely on it! */
    mem_copy(ro.target, cam.target, sizeof(ro.target));
    ro.dist = cam.dist;
    CHECK(n3d_obj_h_eq(note_3d_pick_object(m, &ro, TVE_CANVAS_SZ, TVE_CANVAS_SZ, TVE_CANVAS_SZ / 2, TVE_CANVAS_SZ / 2), n3d_obj_h_make(2)));

    /* Selected highlight render produces distinct pixels from unselected */
    u32 *fb1 = (u32 *)os_mem_calloc((usize)TVE_CANVAS_SZ * (usize)TVE_CANVAS_SZ, sizeof(u32));
    u32 *fb2 = (u32 *)os_mem_calloc((usize)TVE_CANVAS_SZ * (usize)TVE_CANVAS_SZ, sizeof(u32));
    f32 *zb = (f32 *)os_mem_alloc((usize)TVE_CANVAS_SZ * (usize)TVE_CANVAS_SZ * sizeof(f32));
    CHECK(fb1 && fb2 && zb);
    SwCanvas c1 = {0}, c2 = {0};
    canvas_init(&c1, fb1, TVE_CANVAS_SZ, TVE_CANVAS_SZ);
    canvas_init(&c2, fb2, TVE_CANVAS_SZ, TVE_CANVAS_SZ);
    note_3d_opts_set_sel(&ro, IDX_NONE);
    note_3d_render(m, &c1, zb, &ro);
    note_3d_opts_set_sel(&ro, 1);
    note_3d_render(m, &c2, zb, &ro);
    i32 diff_px = 0;
    for (i32 i = 0; i < TVE_CANVAS_SZ * TVE_CANVAS_SZ; ++i) {
        if (fb1[i] != fb2[i]) diff_px++;
    }
    CHECK(diff_px > 20);
    os_mem_free(fb1);
    os_mem_free(fb2);
    os_mem_free(zb);
    note_3d_mesh_free(m);

    /* 2. Binary STL with 2 disconnected triangles splits into 2 connected-component parts */
    isize stl_sz = TVE_STL_FIRST_TRI + 2 * TVE_STL_TRI_BYTES;
    u8 *stl = (u8 *)os_mem_calloc(1, (usize)stl_sz);
    CHECK(stl != 0);
    stl[TVE_STL_COUNT_OFF] = 2u;
    tve_write_stl_tri(stl + TVE_STL_FIRST_TRI, -3.0f, 0.0f, 0.0f, -2.0f, 0.0f, 0.0f, -2.5f, 1.0f, 0.0f);
    tve_write_stl_tri(stl + TVE_STL_FIRST_TRI + TVE_STL_TRI_BYTES, 2.0f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 2.5f, 1.0f, 0.0f);
    Note3dMesh *sm = note_3d_parse(str_make(stl, stl_sz), "two_parts.stl");
    CHECK(sm != 0 && sm->obj_count == 2);
    CHECK(sm->objs[0].name[0] == '\0' && cstr_eq(sm->objs[1].name, "Part 1") && cstr_eq(sm->objs[2].name, "Part 2"));
    note_3d_mesh_free(sm);
    os_mem_free(stl);
}

static void test_sheet_dates_google_sheets(void) {
    i64 saved_unix = g_mock_unix_time;
    g_mock_unix_time = 1798704000; /* 2026-12-31 08:00:00 UTC */
    ArenaTemp scratch = scratch_begin(0, 0);
    /* 12/31 -> M/D/YYYY with current year (2026 fallback when mock clock=0) */
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("12/31"), COL_FMT_DATE), STR("12/31/2026")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("1/5"), COL_FMT_DATE), STR("1/5/2026")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("12-31"), COL_FMT_DATE), STR("12/31/2026")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("1/5/26"), COL_FMT_DATE), STR("1/5/2026")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("12/31/99"), COL_FMT_DATE), STR("12/31/1999")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("2026-12-31"), COL_FMT_DATE), STR("12/31/2026")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("Dec 31"), COL_FMT_DATE), STR("12/31/2026")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("December 31, 2025"), COL_FMT_DATE), STR("12/31/2025")));
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("31 Dec 2026"), COL_FMT_DATE), STR("12/31/2026")));
    /* Invalid calendar dates rejected */
    CHECK(note_tbl_fmt_cell_val(scratch.arena, STR("2/30/2026"), COL_FMT_DATE).len == 0);
    CHECK(note_tbl_fmt_cell_val(scratch.arena, STR("2/29/2026"), COL_FMT_DATE).len == 0);
    CHECK(str_eq(note_tbl_fmt_cell_val(scratch.arena, STR("2/29/2024"), COL_FMT_DATE), STR("2/29/2024")));
    CHECK(note_tbl_fmt_cell_val(scratch.arena, STR("4/31"), COL_FMT_DATE).len == 0);
    CHECK(note_tbl_fmt_cell_val(scratch.arena, STR("'12/31"), COL_FMT_DATE).len == 0);

    /* Auto-fill on 12/31/2026 rolls cleanly across year boundary into 1/1/2027, 1/2/2027 */
    NoteDoc doc = {0};
    doc_init(&doc);
    doc_set_text_mem(&doc, STR("index,date,price\n1,12/31/2026,$67.00\n2,,\n3,,"));
    CHECK(note_tbl_autofill_range(&doc, ',', 1, 1, 1, 1, 1, 1, 3, 1, NTBL_FILL_SMART, 1.0));
    u8 lb[128];
    i64 gl = doc_read_line(&doc, 2, lb, sizeof(lb), 0, 0);
    CHECK(str_eq(str_make(lb, (isize)gl), STR("2,1/1/2027,")));
    gl = doc_read_line(&doc, 3, lb, sizeof(lb), 0, 0);
    CHECK(str_eq(str_make(lb, (isize)gl), STR("3,1/2/2027,")));

    /* Committed cell auto-formatting in Auto & Currency/Date columns */
    NoteTableState ts = {0};
    ts.has_header = 1;
    ts.col_fmt[1] = COL_FMT_AUTO;
    ts.col_fmt[2] = COL_FMT_CURRENCY;
    CHECK(str_eq(note_tbl_format_committed_val(scratch.arena, &ts, 1, 1, STR("12/31")), STR("12/31/2026")));
    CHECK(str_eq(note_tbl_format_committed_val(scratch.arena, &ts, 1, 1, STR("2026-12-31")), STR("2026-12-31")));
    CHECK(str_eq(note_tbl_format_committed_val(scratch.arena, &ts, 1, 2, STR("67")), STR("$67.00")));
    CHECK(str_eq(note_tbl_format_committed_val(scratch.arena, &ts, 0, 1, STR("12/31")), STR("12/31")));

    /* Batch fill (Ctrl+Enter) & auto-fill respect column formats */
    CHECK(note_tbl_fill_batch_value_ts(&doc, ',', &ts, 2, 2, 3, 2, STR("42"), 2.0));
    gl = doc_read_line(&doc, 2, lb, sizeof(lb), 0, 0);
    CHECK(str_eq(str_make(lb, (isize)gl), STR("2,1/1/2027,$42.00")));

    /* F5 Date/Time respects highlighted cell & active edit box + Date column format */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    tab->lang = SYN_LANG_CSV;
    tab->md_wysiwyg = 1;
    tab->view_id = VIEW_TABLE;
    doc_set_text_mem(&tab->doc, STR("index,date,note\n1,,hello\n2,,world"));
    NoteTableState *tts = note_tab_ensure_table_state(tab);
    tts->has_header = 1;
    tts->col_fmt[1] = COL_FMT_DATE;
    tts->cur_row = 1;
    tts->cur_col = 1;
    CHECK(note_table_insert_datetime(app, tab, 3.0));
    gl = doc_read_line(&tab->doc, 1, lb, sizeof(lb), 0, 0);
    CHECK(str_eq(str_make(lb, (isize)gl), STR("1,12/31/2026,hello")));
    /* Active cell edit mode: F5 inserts into edit_box at cursor */
    tts->editing = 1;
    tts->edit_row = 2;
    tts->edit_col = 2;
    textbox_set(&tts->edit_box, STR("ts: "));
    CHECK(note_table_insert_datetime(app, tab, 4.0));
    CHECK(str_starts_with(textbox_str(&tts->edit_box), STR("ts: 2026-12-31")));
    /* Full cell text selection: double-click word, triple-click all, drag-select */
    textbox_set(&tts->edit_box, STR("alpha beta gamma"));
    tts->edit_box.click_count = 0;
    note_table_edit_box_click(app, &tts->edit_box, 0, 60, 14, 1.0f, 0, 5.0);
    CHECK(!tts->edit_box.has_sel && tts->edit_box.dragging == 1);
    note_table_edit_box_click(app, &tts->edit_box, 0, 60, 14, 1.0f, 0, 5.1);
    isize slo = 0, shi = 0;
    CHECK(textbox_sel_range(&tts->edit_box, &slo, &shi) && shi > slo);
    note_table_edit_box_click(app, &tts->edit_box, 0, 60, 14, 1.0f, 0, 5.2);
    CHECK(textbox_sel_range(&tts->edit_box, &slo, &shi) && slo == 0 && shi == tts->edit_box.len);
    OS_Input drag_inp = {0};
    drag_inp.btn_down[OS_MBTN_LEFT] = 1;
    note_table_edit_box_click(app, &tts->edit_box, 0, 10, 14, 1.0f, 0, 6.0);
    drag_inp.mouse_x = 90;
    CHECK(note_table_edit_box_drag(app, &tts->edit_box, 0, &drag_inp, 14, 1.0f, 6.05));
    CHECK(textbox_sel_range(&tts->edit_box, &slo, &shi) && shi > slo);
    note_app_shutdown(app);
    os_mem_free(app);

    doc_free(&doc);
    scratch_end(scratch);
    g_mock_unix_time = saved_unix;
}

static void test_sheet_formulas_and_help(void) {
    /* 1. Single-source-of-truth formula catalog & alias lookup */
    isize fn_cnt = 0;
    const NoteSheetFnSpec *specs = note_sheet_fn_specs(&fn_cnt);
    CHECK(specs != 0 && fn_cnt == 26);
    for (isize i = 0; i < fn_cnt; ++i) {
        CHECK(specs[i].name && specs[i].name[0] != 0);
        CHECK(specs[i].category && specs[i].category[0] != 0);
        CHECK(specs[i].syntax && specs[i].syntax[0] != 0);
        CHECK(specs[i].example && specs[i].example[0] != 0);
        CHECK(specs[i].desc && specs[i].desc[0] != 0);
        const NoteSheetFnSpec *found = note_sheet_fn_find(str_from_cstr(specs[i].name));
        CHECK(found != 0 && found->id == specs[i].id);
    }
    CHECK(note_sheet_fn_find(STR("avg")) != 0 && note_sheet_fn_find(STR("avg"))->id == note_sheet_fn_find(STR("AVERAGE"))->id);
    CHECK(note_sheet_fn_find(STR("STDEV.S")) != 0 && note_sheet_fn_find(STR("stdev.s"))->id == note_sheet_fn_find(STR("STDEV"))->id);
    CHECK(note_sheet_fn_find(STR("VAR.S")) != 0 && note_sheet_fn_find(STR("var.s"))->id == note_sheet_fn_find(STR("VAR"))->id);
    CHECK(note_sheet_fn_find(STR("CEILING")) != 0 && note_sheet_fn_find(STR("ceiling"))->id == note_sheet_fn_find(STR("CEIL"))->id);
    CHECK(note_sheet_fn_find(STR("POWER")) != 0 && note_sheet_fn_find(STR("power"))->id == note_sheet_fn_find(STR("POW"))->id);
    CHECK(note_sheet_fn_find(STR("NOTAFUNC")) == 0);

    /* 2. Formula evaluator: operators, stats, math, logic, conditional aggregates */
    NoteDoc doc;
    doc_init(&doc);
    doc_set_text_mem(&doc, STR(
        "Status,Amount,Notes\n"
        "Paid,10,alpha\n"
        "Draft,20,beta\n"
        "Paid,30,gamma\n"
        "Paid,40,=B2+5\n"
    ));
    char buf[64];

    /* Power (^ right-associative), unary precedence, postfix %, comparisons, TRUE/FALSE */
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=2^3^2"), buf, sizeof(buf)), STR("512")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=-2^2"), buf, sizeof(buf)), STR("-4")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=(-2)^2"), buf, sizeof(buf)), STR("4")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=2^-2"), buf, sizeof(buf)), STR("0.25")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=0^-1"), buf, sizeof(buf)), STR("#DIV/0!")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=150*20%"), buf, sizeof(buf)), STR("30")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=50%+50%"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=5>3"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=5>=5"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=5<3"), buf, sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=5<=4"), buf, sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=5<>3"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=5!=5"), buf, sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=5=5"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=TRUE+TRUE"), buf, sizeof(buf)), STR("2")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=FALSE"), buf, sizeof(buf)), STR("0")));

    /* Statistics: MEDIAN, STDEV/STDEV.S, VAR/VAR.S, SUMSQ */
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=MEDIAN(B2:B4)"), buf, sizeof(buf)), STR("20")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=MEDIAN(B2:B5)"), buf, sizeof(buf)), STR("25")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=MEDIAN(A1:C4)"), buf, sizeof(buf)), STR("20")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=STDEV(B2:B4)"), buf, sizeof(buf)), STR("10")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=STDEV.S(B2:B4)"), buf, sizeof(buf)), STR("10")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=VAR(B2:B4)"), buf, sizeof(buf)), STR("100")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=VAR.S(B2:B4)"), buf, sizeof(buf)), STR("100")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=SUMSQ(3, 4)"), buf, sizeof(buf)), STR("25")));

    /* Math: ABS, ROUND, FLOOR, CEIL/CEILING, SQRT, MOD, POW/POWER, CLAMP */
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=ABS(-7.5)"), buf, sizeof(buf)), STR("7.5")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=ROUND(3.14159, 2)"), buf, sizeof(buf)), STR("3.14")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=ROUND(3.6)"), buf, sizeof(buf)), STR("4")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=ROUND(127, -1)"), buf, sizeof(buf)), STR("130")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=ROUND(-2.6)"), buf, sizeof(buf)), STR("-3")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=FLOOR(3.9)"), buf, sizeof(buf)), STR("3")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=FLOOR(-1.2)"), buf, sizeof(buf)), STR("-2")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=CEIL(3.1)"), buf, sizeof(buf)), STR("4")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=CEILING(-1.2)"), buf, sizeof(buf)), STR("-1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=SQRT(81)"), buf, sizeof(buf)), STR("9")));
    CHECK(note_sheet_eval_cell_pub(&doc, ',', STR("=SQRT(-4)"), buf, sizeof(buf)).len == 0);
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=MOD(17, 5)"), buf, sizeof(buf)), STR("2")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=MOD(5, 0)"), buf, sizeof(buf)), STR("#DIV/0!")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=POW(2, 10)"), buf, sizeof(buf)), STR("1024")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=POWER(27, 1/3)"), buf, sizeof(buf)), STR("3")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=CLAMP(150, 0, 100)"), buf, sizeof(buf)), STR("100")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=CLAMP(-5, 0, 100)"), buf, sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=CLAMP(42, 0, 100)"), buf, sizeof(buf)), STR("42")));

    /* Logic: IF (with short-circuit), IFERROR, AND, OR, NOT */
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IF(B3>=20, B3*2, 0)"), buf, sizeof(buf)), STR("40")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IF(B2>=20, B2*2, 99)"), buf, sizeof(buf)), STR("99")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IF(0, 99)"), buf, sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IF(0, 1/0, 42)"), buf, sizeof(buf)), STR("42")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IF(1, 42, 1/0)"), buf, sizeof(buf)), STR("42")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IFERROR(1/0, 99)"), buf, sizeof(buf)), STR("99")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IFERROR(SQRT(-1), 7)"), buf, sizeof(buf)), STR("7")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=IFERROR(10/2, 99)"), buf, sizeof(buf)), STR("5")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=AND(1, 2, 3)"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=AND(1, 0, 3)"), buf, sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=OR(0, 0, 5)"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=OR(0, 0)"), buf, sizeof(buf)), STR("0")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=NOT(0)"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=NOT(5)"), buf, sizeof(buf)), STR("0")));

    /* Conditional aggregates: COUNTIF & SUMIF (numeric, text, separate sum_range, chained formula) */
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=COUNTIF(B2:B5, \">15\")"), buf, sizeof(buf)), STR("3")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=COUNTIF(B2:B5, \"<=20\")"), buf, sizeof(buf)), STR("2")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=COUNTIF(A2:A5, \"paid\")"), buf, sizeof(buf)), STR("3")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=COUNTIF(A2:A5, \"<>Paid\")"), buf, sizeof(buf)), STR("1")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=SUMIF(B2:B5, \">=20\")"), buf, sizeof(buf)), STR("90")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=SUMIF(A2:A5, \"Paid\", B2:B5)"), buf, sizeof(buf)), STR("80")));
    CHECK(str_eq(note_sheet_eval_cell_pub(&doc, ',', STR("=SUMIF(C5:C5, \"=15\")"), buf, sizeof(buf)), STR("15")));
    doc_free(&doc);

    /* 3. Auto-generated help://spreadsheet + context-aware F1 + CMD_SPREADSHEET_HELP */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init_opts(app, 0, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);

    /* Plain tab: F1 opens Keyboard Shortcuts (help_sheet_tab == 0) */
    CHECK(note_cmd_exec(app, CMD_OPEN_HELP, 1.0));
    CHECK(app->popover == POP_HELP && app->help_sheet_tab == 0);
    /* CMD_SPREADSHEET_HELP switches/opens Spreadsheet Cheatsheet Card */
    CHECK(note_cmd_exec(app, CMD_SPREADSHEET_HELP, 1.1));
    CHECK(app->popover == POP_HELP && app->help_sheet_tab == 1);
    /* Calling CMD_SPREADSHEET_HELP again toggles it closed */
    CHECK(note_cmd_exec(app, CMD_SPREADSHEET_HELP, 1.2));
    CHECK(app->popover == POP_NONE);

    /* CSV table tab: F1 opens Spreadsheet Cheatsheet Card automatically */
    tab->lang = SYN_LANG_CSV;
    tab->view_id = VIEW_TABLE;
    CHECK(note_cmd_exec(app, CMD_OPEN_HELP, 1.3));
    CHECK(app->popover == POP_HELP && app->help_sheet_tab == 1);
    note_app_close_popover(app, 0);

    /* Auto-generated help://spreadsheet virtual tab contains cell syntax, formulas & commands */
    CHECK(note_help_open_uri(app, STR("help://spreadsheet"), 0));
    NoteTab *htab = note_app_active_tab(app);
    CHECK(htab != 0 && htab->is_virtual_doc);
    CHECK(str_eq(str_from_cstr(htab->virtual_uri), STR("help://spreadsheet")));
    ArenaTemp scratch = scratch_begin(0, 0);
    i64 hlen = htab->doc.total_bytes;
    CHECK(hlen > 0);
    u8 *hbuf = arena_push_raw(scratch.arena, u8, (isize)hlen + 1);
    i64 hgot = doc_read_bytes(&htab->doc, 0, hbuf, hlen);
    Str htxt = str_make(hbuf, (isize)hgot);
    CHECK(str_find(htxt, STR("Cell & Range Syntax")) >= 0);
    CHECK(str_find(htxt, STR("A1:C10")) >= 0);
    CHECK(str_find(htxt, STR("SUMIF")) >= 0);
    CHECK(str_find(htxt, STR("MEDIAN")) >= 0);
    CHECK(str_find(htxt, STR("Toggle Sticky Header Row")) >= 0);
    scratch_end(scratch);

    /* Formula columns auto-size to their evaluated value width, not the raw formula text */
    NoteDoc fdoc;
    doc_init(&fdoc);
    doc_set_text_mem(&fdoc, STR("Item,Val,Formula\nA,10,\"=IF(B2>=5, SUMIF(B2:B2, \"\">0\"\", B2:B2)*2, 0)\"\n"));
    NoteTableState *fts = (NoteTableState *)os_mem_calloc(1, sizeof(NoteTableState));
    CHECK(fts != 0);
    fts->has_header = 1;
    note_tbl_measure_layout(&fdoc, ',', fts, 14, 1.0f);
    CHECK(fts->col_count == 3);
    CHECK(fts->col_widths[2] < 200);
    os_mem_free(fts);
    doc_free(&fdoc);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_vis_ext_tests(void) {
    test_sheet_formula_chain();
    test_sheet_formulas_and_help();
    test_sheet_dates_google_sheets();
    test_svg_bugs_and_view();
    test_3d_objects_pick_focus();
}
