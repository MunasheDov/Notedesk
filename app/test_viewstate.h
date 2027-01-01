#pragma once

/*
 * app/test_viewstate.h — Unit Tests for Recent File Pinning & Per-File ViewState Persistence.
 *
 * Included by app/test_core.c. Zero libc/POSIX headers, kit scalar types only, Win64 small-stack safe.
 */

#include "app/note_table_common.h"
#include "app/note_v3_ext.h"

enum {
    TVS_LINES_COUNT   = 220,
    TVS_OVERFLOW_ADD  = 40,
    TVS_TOP_LINE      = 125,
    TVS_TOP_SUBROW    = 2,
    TVS_SCROLL_X      = 48,
    TVS_HEX_ROW       = 7,
    TVS_HEX_SEL       = 119,
    TVS_TBL_SCROLL_R  = 14,
    TVS_TBL_SCROLL_X  = 90,
    TVS_TBL_CUR_R     = 18,
    TVS_TBL_CUR_C     = 2,
    TVS_TBL_SORT_COL  = 1,
    TVS_BIN_TAB       = 2,
    TVS_BIN_SCROLL    = 64,
    TVS_BIN_SEL       = 5,
    TVS_JSON_SCROLL   = 4,
    TVS_JSON_SEL      = 3,
    TVS_SVG_BG_RGB    = 0x224466u,
    TVS_SVG_BG_CUSTOM = 4,
    TVS_SHADE_NORM    = 2,
    TVS_CTRL_MAYA     = 1,
    TVS_SEL_OBJ       = 1,
    TVS_SCRATCH_LINE  = 42,
};

static b32 tvs_f32_near(f32 a, f32 b) {
    return (f32_abs(a - b) < 0.002f) ? 1 : 0;
}

static void tvs_write_multiline(const char *path, i32 lines) {
    ArenaTemp sc = scratch_begin(0, 0);
    isize cap = (isize)lines * 64 + 64;
    char *buf = arena_push(sc.arena, char, cap);
    StrBuf sb = sb_from_buf(buf, cap);
    for (i32 i = 0; i < lines; ++i) {
        sb_fmt(&sb, "Line %04d: sample content for per-file viewstate persistence test.\n", i + 1);
    }
    (void)os_fs_write_file_atomic(path, (const u8 *)sb.buf, sb.len);
    scratch_end(sc);
}

static void test_recent_pinning_and_lru(void) {
    mock_vfs_reset();
    g_mock_now_sec = 500.0;
    g_mock_unix_time = 1767005000;
    g_mock_dialog_save_path[0] = 0;
    g_mock_dialog_open_path[0] = 0;

    tvs_write_multiline("/docs/alpha.txt", 20);
    tvs_write_multiline("/docs/beta.txt", 20);
    tvs_write_multiline("/docs/gamma.txt", 20);

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    app->restore_session = 0;

    CHECK(note_app_open_path_ex(app, "/docs/alpha.txt", 0, 1) >= 0);
    CHECK(note_app_open_path_ex(app, "/docs/beta.txt", 0, 1) >= 0);
    CHECK(note_app_open_path_ex(app, "/docs/gamma.txt", 0, 1) >= 0);
    CHECK(app->recent_count == 3);
    CHECK(cstr_eq(app->recent[0].path, "/docs/gamma.txt"));
    CHECK(cstr_eq(app->recent[2].path, "/docs/alpha.txt"));

    /* Pin bottom item (/docs/alpha.txt) -> moves to index 0 with pinned=1 */
    note_app_toggle_recent_pin(app, 2);
    CHECK(app->recent[0].pinned == 1);
    CHECK(cstr_eq(app->recent[0].path, "/docs/alpha.txt"));
    CHECK(app->recent[1].pinned == 0);
    CHECK(app->recent[2].pinned == 0);

    /* Pin /docs/beta.txt (now at index 2) -> stays in pinned block at top */
    note_app_toggle_recent_pin(app, 2);
    CHECK(app->recent[0].pinned == 1);
    CHECK(app->recent[1].pinned == 1);
    CHECK(app->recent[2].pinned == 0);

    /* Opening > NOTE_MAX_RECENT unpinned files must NEVER evict pinned entries */
    for (i32 i = 0; i < TVS_OVERFLOW_ADD; ++i) {
        char p[64];
        cstr_fmt(p, (isize)sizeof(p), "/docs/bulk_%02d.txt", i);
        (void)os_fs_write_file_atomic(p, (const u8 *)"bulk\n", 5);
        CHECK(note_app_open_path_ex(app, p, 0, 1) >= 0);
    }
    CHECK(app->recent_count == NOTE_MAX_RECENT);
    CHECK(app->recent[0].pinned == 1);
    CHECK(app->recent[1].pinned == 1);
    CHECK(app->recent[2].pinned == 0);
    b32 found_alpha = (cstr_eq(app->recent[0].path, "/docs/alpha.txt") ||
                       cstr_eq(app->recent[1].path, "/docs/alpha.txt")) ? 1 : 0;
    b32 found_beta = (cstr_eq(app->recent[0].path, "/docs/beta.txt") ||
                      cstr_eq(app->recent[1].path, "/docs/beta.txt")) ? 1 : 0;
    CHECK(found_alpha && found_beta);

    /* Unpin index 0 -> moves below remaining pinned item */
    char unpinned_path[PATH_CAP];
    cstr_copy_cstr(unpinned_path, PATH_CAP, app->recent[0].path);
    note_app_toggle_recent_pin(app, 0);
    CHECK(app->recent[0].pinned == 1);
    CHECK(app->recent[1].pinned == 0);
    CHECK(cstr_eq(app->recent[1].path, unpinned_path));

    /* Save config & reload into a fresh NoteApp -> FP tag round-trips */
    CHECK(note_app_save_config(app));
    note_app_shutdown(app);
    os_mem_free(app);

    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init(app2);
    CHECK(app2->recent_count == NOTE_MAX_RECENT);
    CHECK(app2->recent[0].pinned == 1);
    CHECK(app2->recent[1].pinned == 0);
    note_app_shutdown(app2);
    os_mem_free(app2);

    /* Save-As on a pinned scratch preserves pinned=1 */
    NoteApp *app3 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app3 != 0);
    note_app_init(app3);
    NoteTab *st = note_app_active_tab(app3);
    CHECK(st != 0 && st->is_scratch == 1);
    CHECK(doc_insert_text(&st->doc, STR("Pinned scratch note\n"), 510.0, 0));
    note_app_flush_scratches_and_undo(app3, 515.0, 1);
    CHECK(st->scratch_has_file == 1);
    i32 sc_idx = IDX_NONE;
    for (i32 i = 0; i < app3->recent_count; ++i) {
        if (cstr_eq(app3->recent[i].path, st->path)) {
            sc_idx = i;
            break;
        }
    }
    CHECK(sc_idx >= 0);
    note_app_toggle_recent_pin(app3, sc_idx);
    CHECK(app3->recent[0].pinned == 1 && cstr_eq(app3->recent[0].path, st->path));
    cstr_copy_cstr(g_mock_dialog_save_path, PATH_CAP, "/docs/saved_pinned.txt");
    CHECK(note_app_save_tab(app3, app3->active_tab, 1));
    CHECK(app3->recent[0].pinned == 1 && cstr_eq(app3->recent[0].path, "/docs/saved_pinned.txt"));
    note_app_shutdown(app3);
    os_mem_free(app3);

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_viewstate_scroll_and_viewers(void) {
    mock_vfs_reset();
    g_mock_now_sec = 600.0;
    g_mock_unix_time = 1767006000;
    g_mock_dialog_save_path[0] = 0;

    tvs_write_multiline("/vs/notes.md", TVS_LINES_COUNT);
    tvs_write_multiline("/vs/other.txt", TVS_LINES_COUNT);

    static const char kObj[] =
        "o CubeA\n"
        "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\n"
        "f 1 2 3 4\n"
        "o CubeB\n"
        "v 2 -1 -1\nv 4 -1 -1\nv 4 1 -1\nv 2 1 -1\n"
        "f 5 6 7 8\n";
    (void)os_fs_write_file_atomic("/vs/model.obj", (const u8 *)kObj, (isize)sizeof(kObj) - 1);

    static const char kSvg[] =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\">"
        "<rect width=\"80\" height=\"80\" fill=\"#336699\"/></svg>\n";
    (void)os_fs_write_file_atomic("/vs/icon.svg", (const u8 *)kSvg, (isize)sizeof(kSvg) - 1);

    {
        ArenaTemp sc = scratch_begin(0, 0);
        char *cbuf = arena_push(sc.arena, char, 4096);
        StrBuf sb = sb_from_buf(cbuf, 4096);
        sb_cstr(&sb, "ColA,ColB,ColC\n");
        for (i32 r = 0; r < 40; ++r) sb_fmt(&sb, "r%d,%d,val_%d\n", r, r * 3, r);
        (void)os_fs_write_file_atomic("/vs/data.csv", (const u8 *)sb.buf, sb.len);
        scratch_end(sc);
    }

    static const char kJson[] =
        "{\"app\":\"notedesk\",\"items\":[{\"id\":1,\"ok\":true},{\"id\":2,\"ok\":false}],\"n\":42}\n";
    (void)os_fs_write_file_atomic("/vs/tree.json", (const u8 *)kJson, (isize)sizeof(kJson) - 1);

    u8 bin_bytes[256];
    for (i32 i = 0; i < 256; ++i) bin_bytes[i] = (u8)i;
    bin_bytes[0] = 0x7Fu;
    bin_bytes[1] = 'E';
    bin_bytes[2] = 'L';
    bin_bytes[3] = 'F';
    (void)os_fs_write_file_atomic("/vs/raw.bin", bin_bytes, 256);

    /* Session 1: configure scroll & viewer states across all file types */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    app->restore_session = 0;

    /* 1. Markdown scroll + cursor + selection + raw mode */
    CHECK(note_app_open_path_ex(app, "/vs/notes.md", 0, 1) >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);
    t->md_wysiwyg = 0;
    note_tab_sync_view_id(t);
    t->top_line = TVS_TOP_LINE;
    t->top_subrow = TVS_TOP_SUBROW;
    t->scroll_px_off = 6.25f;
    t->scroll_x = TVS_SCROLL_X;
    t->doc.cursor = 520;
    t->doc.sel_anchor = 480;
    t->doc.has_sel = 1;

    /* Replace current tab with other.txt -> captures notes.md viewstate automatically */
    CHECK(note_app_open_path_ex(app, "/vs/other.txt", 0, 1) >= 0);
    /* Reopen notes.md immediately in same session -> scroll/cursor/selection restored */
    CHECK(note_app_open_path_ex(app, "/vs/notes.md", 0, 1) >= 0);
    t = note_app_active_tab(app);
    CHECK(t->top_line == TVS_TOP_LINE);
    CHECK(t->top_subrow == TVS_TOP_SUBROW);
    CHECK(tvs_f32_near(t->scroll_px_off, 6.25f));
    CHECK(t->scroll_x == TVS_SCROLL_X);
    CHECK(t->doc.cursor == 520 && t->doc.sel_anchor == 480 && t->doc.has_sel == 1);
    CHECK(t->md_wysiwyg == 0);

    /* 2. 3D viewer state on .obj */
    CHECK(note_app_open_path_ex(app, "/vs/model.obj", 0, 0) >= 0);
    t = note_app_active_tab(app);
    CHECK(note_tab_set_view(app, t, VIEW_VISUAL_PREVIEW));
    NoteVisViewSnap vs3d = {0};
    vs3d.yaw = 1.25f;
    vs3d.pitch = -0.45f;
    vs3d.dist = 4.75f;
    vs3d.pan_x = 0.35f;
    vs3d.pan_y = -0.20f;
    vs3d.target_x = 1.5f;
    vs3d.target_y = 0.25f;
    vs3d.target_z = -0.75f;
    vs3d.selected_obj = TVS_SEL_OBJ;
    vs3d.shade_mode = TVS_SHADE_NORM;
    vs3d.ctrl_preset = TVS_CTRL_MAYA;
    vs3d.show_grid = 0;
    vs3d.spin_active = 1;
    vs3d.preview_focused = 1;
    note_vis_preview_set_snap(t, &vs3d);

    /* 3. SVG viewer state on .svg */
    CHECK(note_app_open_path_ex(app, "/vs/icon.svg", 0, 0) >= 0);
    t = note_app_active_tab(app);
    CHECK(note_tab_set_view(app, t, VIEW_VISUAL_PREVIEW));
    NoteVisViewSnap vssvg = {0};
    vssvg.svg_zoom = 2.5f;
    vssvg.svg_pan_x = -36.0f;
    vssvg.svg_pan_y = 24.5f;
    vssvg.svg_bg_mode = TVS_SVG_BG_CUSTOM;
    vssvg.svg_custom_bg_rgb = TVS_SVG_BG_RGB;
    note_vis_preview_set_snap(t, &vssvg);

    /* 4. CSV spreadsheet state */
    CHECK(note_app_open_path_ex(app, "/vs/data.csv", 0, 0) >= 0);
    t = note_app_active_tab(app);
    CHECK(note_tab_set_view(app, t, VIEW_TABLE));
    NoteTableState *ts = note_tab_ensure_table_state(t);
    CHECK(ts != 0);
    ts->has_header = 0;
    ts->scroll_row = TVS_TBL_SCROLL_R;
    ts->scroll_x = TVS_TBL_SCROLL_X;
    ts->cur_row = TVS_TBL_CUR_R;
    ts->cur_col = TVS_TBL_CUR_C;
    ts->sort_col = table_col_h_from_idx0(TVS_TBL_SORT_COL);
    ts->sort_desc = 1;

    /* 5. JSON tree state */
    CHECK(note_app_open_path_ex(app, "/vs/tree.json", 0, 0) >= 0);
    t = note_app_active_tab(app);
    CHECK(note_tab_set_view(app, t, VIEW_JSON_TREE));
    note_viewstate_capture_tab(app, t);
    /* Re-capture with explicit JSON tree state via shutdown */

    /* 6. Hex + Binary Inspector state on raw.bin */
    CHECK(note_app_open_path_ex(app, "/vs/raw.bin", 0, 0) >= 0);
    t = note_app_active_tab(app);
    CHECK(note_tab_set_view(app, t, VIEW_HEX));
    t->hex_scroll_row = TVS_HEX_ROW;
    t->hex_sel_off = TVS_HEX_SEL;
    NoteBinViewSnap bsnap = { .active_tab = TVS_BIN_TAB, .scroll_y = TVS_BIN_SCROLL, .sel_row = TVS_BIN_SEL };
    note_bin_view_set_snap(t, &bsnap);

    /* Save config + shutdown (flushes viewstate.ndbin) */
    CHECK(note_app_save_config(app));
    note_app_shutdown(app);
    os_mem_free(app);

    /* Session 2 (fresh restart, restore_session = 0): reopen each file from Recent */
    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init(app2);
    CHECK(app2->tab_count == 1 && app2->tabs[0].is_scratch == 1);

    CHECK(note_app_open_path_ex(app2, "/vs/notes.md", 0, 1) >= 0);
    t = note_app_active_tab(app2);
    CHECK(t->top_line == TVS_TOP_LINE && t->top_subrow == TVS_TOP_SUBROW);
    CHECK(tvs_f32_near(t->scroll_px_off, 6.25f) && t->scroll_x == TVS_SCROLL_X);
    CHECK(t->doc.cursor == 520 && t->doc.sel_anchor == 480 && t->doc.has_sel == 1);

    CHECK(note_app_open_path_ex(app2, "/vs/model.obj", 0, 1) >= 0);
    t = note_app_active_tab(app2);
    CHECK(t->view_id == VIEW_VISUAL_PREVIEW);
    NoteVisViewSnap got3d = {0};
    CHECK(note_vis_preview_get_snap(t, &got3d));
    CHECK(tvs_f32_near(got3d.yaw, 1.25f) && tvs_f32_near(got3d.pitch, -0.45f));
    CHECK(tvs_f32_near(got3d.dist, 4.75f));
    CHECK(tvs_f32_near(got3d.pan_x, 0.35f) && tvs_f32_near(got3d.pan_y, -0.20f));
    CHECK(tvs_f32_near(got3d.target_x, 1.5f) && tvs_f32_near(got3d.target_y, 0.25f) &&
          tvs_f32_near(got3d.target_z, -0.75f));
    CHECK(got3d.selected_obj == TVS_SEL_OBJ);
    CHECK(got3d.shade_mode == TVS_SHADE_NORM && got3d.ctrl_preset == TVS_CTRL_MAYA);
    CHECK(got3d.show_grid == 0 && got3d.spin_active == 1 && got3d.preview_focused == 1);

    CHECK(note_app_open_path_ex(app2, "/vs/icon.svg", 0, 1) >= 0);
    t = note_app_active_tab(app2);
    CHECK(t->view_id == VIEW_VISUAL_PREVIEW);
    NoteVisViewSnap gotsvg = {0};
    CHECK(note_vis_preview_get_snap(t, &gotsvg));
    CHECK(tvs_f32_near(gotsvg.svg_zoom, 2.5f));
    CHECK(tvs_f32_near(gotsvg.svg_pan_x, -36.0f) && tvs_f32_near(gotsvg.svg_pan_y, 24.5f));
    CHECK(gotsvg.svg_bg_mode == TVS_SVG_BG_CUSTOM && gotsvg.svg_custom_bg_rgb == TVS_SVG_BG_RGB);

    CHECK(note_app_open_path_ex(app2, "/vs/data.csv", 0, 1) >= 0);
    t = note_app_active_tab(app2);
    CHECK(t->view_id == VIEW_TABLE && t->table != 0);
    CHECK(t->table->has_header == 0);
    CHECK(t->table->scroll_row == TVS_TBL_SCROLL_R && t->table->scroll_x == TVS_TBL_SCROLL_X);
    CHECK(t->table->cur_row == TVS_TBL_CUR_R && t->table->cur_col == TVS_TBL_CUR_C);
    CHECK(table_col_h_to_idx0(t->table->sort_col) == TVS_TBL_SORT_COL && t->table->sort_desc == 1);

    CHECK(note_app_open_path_ex(app2, "/vs/tree.json", 0, 1) >= 0);
    t = note_app_active_tab(app2);
    CHECK(t->view_id == VIEW_JSON_TREE);

    CHECK(note_app_open_path_ex(app2, "/vs/raw.bin", 0, 1) >= 0);
    t = note_app_active_tab(app2);
    CHECK(t->view_id == VIEW_HEX);
    CHECK(t->hex_scroll_row == TVS_HEX_ROW && t->hex_sel_off == TVS_HEX_SEL);
    NoteBinViewSnap gotbin = {0};
    CHECK(note_bin_view_get_snap(t, &gotbin));
    CHECK(gotbin.active_tab == TVS_BIN_TAB && gotbin.scroll_y == TVS_BIN_SCROLL &&
          gotbin.sel_row == TVS_BIN_SEL);

    /* Save-As viewstate transfer on a scratch file */
    CHECK(note_app_new_scratch_tab(app2, 1) >= 0);
    t = note_app_active_tab(app2);
    {
        ArenaTemp sc = scratch_begin(0, 0);
        char *buf = arena_push(sc.arena, char, 4096);
        StrBuf sb = sb_from_buf(buf, 4096);
        for (i32 i = 0; i < 80; ++i) sb_fmt(&sb, "scratch line %d\n", i);
        CHECK(doc_insert_text(&t->doc, str_make(sb.buf, sb.len), 610.0, 0));
        scratch_end(sc);
    }
    note_app_flush_scratches_and_undo(app2, 615.0, 1);
    t->top_line = TVS_SCRATCH_LINE;
    cstr_copy_cstr(g_mock_dialog_save_path, PATH_CAP, "/vs/promoted_scroll.txt");
    CHECK(note_app_save_tab(app2, app2->active_tab, 1));
    CHECK(note_app_open_path_ex(app2, "/vs/other.txt", 0, 1) >= 0);
    CHECK(note_app_open_path_ex(app2, "/vs/promoted_scroll.txt", 0, 1) >= 0);
    t = note_app_active_tab(app2);
    CHECK(t->top_line == TVS_SCRATCH_LINE);
    note_app_shutdown(app2);
    os_mem_free(app2);

    /* Secondary instance disk merge preserves primary entries while adding its own */
    NoteApp *sec = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(sec != 0);
    note_app_init_ex(sec, 1);
    CHECK(note_app_open_path_ex(sec, "/vs/other.txt", 0, 1) >= 0);
    t = note_app_active_tab(sec);
    t->top_line = 77;
    note_app_shutdown(sec);
    os_mem_free(sec);

    NoteApp *app3 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app3 != 0);
    note_app_init(app3);
    CHECK(note_app_open_path_ex(app3, "/vs/notes.md", 0, 1) >= 0);
    CHECK(note_app_active_tab(app3)->top_line == TVS_TOP_LINE);
    CHECK(note_app_open_path_ex(app3, "/vs/other.txt", 0, 1) >= 0);
    CHECK(note_app_active_tab(app3)->top_line == 77);
    note_app_shutdown(app3);
    os_mem_free(app3);

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_viewstate_multicursor_and_sessions(void) {
    mock_vfs_reset();
    g_mock_now_sec = 700.0;
    g_mock_unix_time = 1767007000;
    g_mock_dialog_save_path[0] = 0;

    tvs_write_multiline("/ns/clean.c", TVS_LINES_COUNT);
    tvs_write_multiline("/ns/dirty.txt", 40);

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    app->restore_session = 0;

    /* Tab 0: clean.c with scroll + primary selection + 3 secondary multi-cursors */
    CHECK(note_app_open_path_ex(app, "/ns/clean.c", 0, 1) >= 0);
    NoteTab *t0 = note_app_active_tab(app);
    CHECK(t0 != 0);
    t0->top_line = 88;
    t0->doc.cursor = 140;
    t0->doc.sel_anchor = 120;
    t0->doc.has_sel = 1;
    NoteTabV3Ext *ext = note_tab_v3_ensure(t0);
    CHECK(ext != 0);
    ext->mc.count = 3;
    ext->mc.mc_edit_gen = t0->doc.edit_gen;
    ext->mc.curs[0] = (NoteSubCursor){ 240, 220, 1 };
    ext->mc.curs[1] = (NoteSubCursor){ 360, 360, 0 };
    ext->mc.curs[2] = (NoteSubCursor){ 490, 460, 1 };

    /* Switch away and back -> multi-cursors persist via viewstate.ndbin! */
    CHECK(note_app_open_path_ex(app, "/ns/dirty.txt", 0, 1) >= 0);
    CHECK(note_app_open_path_ex(app, "/ns/clean.c", 0, 1) >= 0);
    t0 = note_app_active_tab(app);
    const NoteTabV3Ext *ext_r = note_tab_v3_get(t0);
    CHECK(t0->top_line == 88 && t0->doc.cursor == 140 && t0->doc.sel_anchor == 120 && t0->doc.has_sel == 1);
    CHECK(ext_r != 0 && ext_r->mc.count == 3 && ext_r->mc.mc_edit_gen == t0->doc.edit_gen);
    CHECK(ext_r->mc.curs[0].cur == 240 && ext_r->mc.curs[0].anc == 220 && ext_r->mc.curs[0].has_sel == 1);
    CHECK(ext_r->mc.curs[1].cur == 360 && ext_r->mc.curs[1].has_sel == 0);
    CHECK(ext_r->mc.curs[2].cur == 490 && ext_r->mc.curs[2].anc == 460 && ext_r->mc.curs[2].has_sel == 1);

    /* Tab 1: dirty.txt with unsaved edits */
    CHECK(note_app_open_path_ex(app, "/ns/dirty.txt", 0, 0) >= 0);
    NoteTab *t1 = note_app_active_tab(app);
    CHECK(t1 != 0);
    CHECK(doc_insert_text(&t1->doc, STR("UNSAVED_MARKER "), 701.0, 0));
    CHECK(t1->doc.dirty == 1);

    /* Tab 2: scratch tab with unsaved text */
    CHECK(note_app_new_scratch_tab(app, 1) >= 0);
    NoteTab *t2 = note_app_active_tab(app);
    CHECK(t2 != 0 && t2->is_scratch == 1);
    CHECK(doc_insert_text(&t2->doc, STR("Session scratch ideas\nLine 2\n"), 702.0, 0));
    app->active_tab = 1;
    app->word_wrap = 0;
    app->show_whitespace = 1;

    /* Save Named Session */
    CHECK(note_named_sess_save(app, STR("work_sprint")));
    NoteNamedSessInfo *list = (NoteNamedSessInfo *)os_mem_calloc(8, sizeof(NoteNamedSessInfo));
    CHECK(list != 0);
    i32 cnt = note_named_sess_list(app, list, 8);
    CHECK(cnt == 1);
    CHECK(cstr_eq(list[0].name, "work_sprint"));
    CHECK(list[0].tab_count == 3);
    CHECK(list[0].preview[0] != 0);
    os_mem_free(list);

    /* Shut down & start a brand new instance, then load the named session */
    note_app_shutdown(app);
    os_mem_free(app);

    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init(app2);
    app2->word_wrap = 1;
    app2->show_whitespace = 0;
    CHECK(note_named_sess_load(app2, STR("work_sprint")));
    CHECK(app2->tab_count == 3);
    CHECK(app2->active_tab == 1);
    CHECK(app2->word_wrap == 0 && app2->show_whitespace == 1);

    /* Verify Tab 0 restored path, scroll, selection, and all 3 multi-cursors */
    NoteTab *rt0 = &app2->tabs[0];
    const NoteTabV3Ext *rext = note_tab_v3_get(rt0);
    CHECK(cstr_eq(rt0->path, "/ns/clean.c"));
    CHECK(rt0->top_line == 88 && rt0->doc.cursor == 140 && rt0->doc.has_sel == 1);
    CHECK(rext != 0 && rext->mc.count == 3 && rext->mc.curs[0].cur == 240 && rext->mc.curs[2].cur == 490);

    /* Verify Tab 1 restored dirty unsaved buffer content */
    NoteTab *rt1 = &app2->tabs[1];
    CHECK(cstr_eq(rt1->path, "/ns/dirty.txt") && rt1->doc.dirty == 1);
    {
        u8 head[32] = {0};
        i64 n = doc_read_bytes(&rt1->doc, 0, head, 15);
        CHECK(n == 15 && str_eq(str_make(head, n), STR("UNSAVED_MARKER ")));
    }

    /* Verify Tab 2 restored scratch content */
    NoteTab *rt2 = &app2->tabs[2];
    CHECK(rt2->is_scratch == 1);
    {
        u8 head[64] = {0};
        i64 n = doc_read_bytes(&rt2->doc, 0, head, 21);
        CHECK(n == 21 && str_eq(str_make(head, n), STR("Session scratch ideas")));
    }

    /* Delete session and verify list is empty */
    CHECK(note_named_sess_delete(app2, STR("work_sprint")));
    NoteNamedSessInfo one = {0};
    CHECK(note_named_sess_list(app2, &one, 1) == 0);
    note_app_shutdown(app2);
    os_mem_free(app2);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_svg_tspan_and_text_layout(void) {
    static const char kSvgText[] =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 400 200\">"
        "<text x=\"20\" y=\"30\" font-size=\"16\" fill=\"#111111\">"
        "  <tspan x=\"20\" dy=\"0\">First line</tspan>"
        "  <tspan x=\"20\" dy=\"1.5em\">Second line</tspan>"
        "</text>"
        "<text x=\"20\" y=\"100\" font-size=\"14\" fill=\"#222222\">Hello "
        "  <tspan fill=\"#cc0000\" font-weight=\"bold\">World</tspan>"
        "</text>"
        "<text x=\"200\" y=\"140\" font-size=\"14\" text-anchor=\"middle\" dominant-baseline=\"central\">"
        "  <tspan>Left </tspan><tspan font-style=\"italic\">Right</tspan>"
        "</text>"
        "<text x=\"10\" y=\"180\" fill=\"none\">HiddenFillNone</text>"
        "</svg>";

    NoteSvgDoc *doc = note_svg_doc_parse(str_from_cstr(kSvgText));
    CHECK(doc != 0);
    /* Expect 6 visible text spans (HiddenFillNone must be skipped since fill="none") */
    CHECK(doc->text_count == 6);
    if (doc->text_count >= 6) {
        /* Multi-line <tspan x dy="1.5em"> must NOT stack at same Y */
        CHECK(str_eq(doc->texts[0].text, STR("First line")));
        CHECK(str_eq(doc->texts[1].text, STR("Second line")));
        CHECK(tvs_f32_near(doc->texts[0].y, 30.0f));
        CHECK(tvs_f32_near(doc->texts[1].y, 54.0f));

        /* Inline <tspan> must advance X past "Hello " */
        CHECK(doc->texts[3].x > doc->texts[2].x + 10.0f);
        CHECK(tvs_f32_near(doc->texts[3].y, doc->texts[2].y));
        CHECK(doc->texts[3].font_style == (u8)OS_FONT_BOLD);

        /* Centered multi-tspan chunk must be separated horizontally (non-overlapping) */
        CHECK(doc->texts[5].x > doc->texts[4].x + 10.0f);
        CHECK(doc->texts[4].anchor == SVG_TEXT_ANCH_START);
        CHECK(doc->texts[5].anchor == SVG_TEXT_ANCH_START);
        CHECK(doc->texts[4].baseline == SVG_TEXT_BASE_MID);
        CHECK(doc->texts[5].font_style == (u8)OS_FONT_ITALIC);
    }
    note_svg_doc_free(doc);
}

static void test_tab_switch_chords_and_direct(void) {
    mock_vfs_reset();
    g_mock_now_sec = 800.0;
    g_mock_unix_time = 1767008000;

    /* Command key matching: Ctrl+PageDown/PageUp, Ctrl+Tab/Shift+Tab, Ctrl+1..8, Ctrl+9 */
    CHECK(note_cmd_match_key(OS_KEY_TAB, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_NEXT_TAB);
    CHECK(note_cmd_match_key(OS_KEY_TAB, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_PREV_TAB);
    CHECK(note_cmd_match_key(OS_KEY_PAGE_DOWN, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_NEXT_TAB);
    CHECK(note_cmd_match_key(OS_KEY_PAGE_UP, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_PREV_TAB);
    CHECK(note_cmd_match_key(OS_KEY_PAGE_DOWN, 0, FOCUS_EDITOR) == CMD_NONE);
    CHECK(note_cmd_match_key(OS_KEY_PAGE_UP, 0, FOCUS_EDITOR) == CMD_NONE);
    for (i32 d = 0; d < 8; ++d) {
        CHECK(note_cmd_match_key((OS_Key)(OS_KEY_1 + d), OS_MOD_CTRL, FOCUS_EDITOR) ==
              (NoteCmdId)(CMD_TAB_1 + d));
    }
    CHECK(note_cmd_match_key(OS_KEY_9, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_TAB_LAST);

    /* Execution across 10 open tabs */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    for (i32 i = 1; i < 10; ++i) CHECK(note_app_new_scratch_tab(app, 0) == i);
    CHECK(app->tab_count == 10 && app->active_tab == 0);

    CHECK(note_cmd_exec(app, CMD_TAB_4, 801.0) && app->active_tab == 3);
    CHECK(note_cmd_exec(app, CMD_NEXT_TAB, 801.0) && app->active_tab == 4);
    CHECK(note_cmd_exec(app, CMD_PREV_TAB, 801.0) && app->active_tab == 3);
    CHECK(note_cmd_exec(app, CMD_TAB_LAST, 801.0) && app->active_tab == 9);
    /* Wrap around right from last -> tab 0, and left from tab 0 -> last */
    CHECK(note_cmd_exec(app, CMD_NEXT_TAB, 801.0) && app->active_tab == 0);
    CHECK(note_cmd_exec(app, CMD_PREV_TAB, 801.0) && app->active_tab == 9);
    CHECK(note_cmd_exec(app, CMD_TAB_1, 801.0) && app->active_tab == 0);
    CHECK(note_cmd_exec(app, CMD_TAB_8, 801.0) && app->active_tab == 7);

    /* Out-of-range Ctrl+8 on 3 tabs is a clean no-op, while Ctrl+9 jumps to tab 2 (last) */
    while (app->tab_count > 3) note_app_close_tab(app, app->tab_count - 1, 1);
    app->active_tab = 0;
    CHECK(!note_cmd_exec(app, CMD_TAB_8, 802.0) && app->active_tab == 0);
    CHECK(note_cmd_exec(app, CMD_TAB_LAST, 802.0) && app->active_tab == 2);

    note_app_shutdown(app);
    os_mem_free(app);
    mock_vfs_reset();
}

static void test_session_reload_and_self_heal(void) {
    mock_vfs_reset();
    g_mock_now_sec = 900.0;
    g_mock_unix_time = 1767009000;

    static const u8 kBinBytes[] = { 0x7Fu, 'E', 'L', 'F', 0x02u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u };
    Str s_alpha = STR("int alpha(void) {\n    return 42;\n}\n");
    Str s_beta = STR("line 0\nline 1\nline 2\nline 3\nline 4\n");
    (void)os_fs_write_file_atomic("/sh/alpha.c", s_alpha.data, s_alpha.len);
    (void)os_fs_write_file_atomic("/sh/beta.txt", s_beta.data, s_beta.len);
    (void)os_fs_write_file_atomic("/sh/prog.bin", kBinBytes, (isize)sizeof(kBinBytes));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    /* Open 3 real files + 1 scratch (tab 0 is a real disk file, NOT empty scratch!) */
    CHECK(note_app_open_path_ex(app, "/sh/alpha.c", 0, 1) == 0);
    CHECK(note_app_open_path_ex(app, "/sh/beta.txt", 0, 0) == 1);
    CHECK(note_app_open_path_ex(app, "/sh/prog.bin", 0, 0) == 2);
    CHECK(note_app_new_scratch_tab(app, 0) == 3);
    CHECK(doc_insert_text(&app->tabs[3].doc, STR("scratch memo"), 901.0, 0));
    app->tabs[1].top_line = 2;
    app->tabs[1].doc.cursor = 14;
    app->active_tab = 1;

    /* Save session and reload the EXACT SAME currently-open session twice (must NEVER quit/crash!) */
    CHECK(note_named_sess_save(app, STR("same_reload")));
    CHECK(cstr_eq(app->active_session_name, "same_reload"));
    for (i32 rep = 0; rep < 2; ++rep) {
        CHECK(note_named_sess_load(app, STR("same_reload")));
        CHECK(!app->quit_requested && !app->confirm_quit_after);
        CHECK(app->tab_count == 4 && app->active_tab == 1);
        CHECK(cstr_eq(app->tabs[0].path, "/sh/alpha.c"));
        CHECK(cstr_eq(app->tabs[1].path, "/sh/beta.txt"));
        CHECK(cstr_eq(app->tabs[2].path, "/sh/prog.bin"));
        CHECK(app->tabs[3].is_scratch == 1);
        CHECK(app->tabs[1].top_line == 2 && app->tabs[1].doc.cursor == 14);
        CHECK(cstr_eq(app->active_session_name, "same_reload"));
    }

    /* Delete /sh/beta.txt -> inspect reports missing_count == 1 and marks tab[1].is_missing */
    CHECK(os_fs_remove("/sh/beta.txt"));
    NoteNamedSessInfo info = {0};
    CHECK(note_named_sess_list(app, &info, 1) == 1);
    CHECK(info.tab_count == 4 && info.missing_count == 1 && info.scratch_count == 1);
    NoteNamedSessDetail *det = (NoteNamedSessDetail *)os_mem_calloc(1, sizeof(*det));
    CHECK(det != 0 && note_named_sess_inspect(app, STR("same_reload"), det));
    CHECK(det->valid && det->count == 4 && det->tabs[1].is_missing == 1 && det->tabs[0].is_missing == 0);
    os_mem_free(det);

    /* Load session with missing file -> warning tab describes expected path, never quits */
    CHECK(note_named_sess_load(app, STR("same_reload")));
    CHECK(!app->quit_requested && app->tab_count == 4 && app->active_tab == 1);
    CHECK(app->tabs[1].missing_file == 1 && app->tabs[1].doc.dirty == 0);
    CHECK(cstr_eq(app->tabs[1].path, "/sh/beta.txt"));
    {
        u8 nbuf[512] = {0};
        i64 rn = doc_read_bytes(&app->tabs[1].doc, 0, nbuf, (i64)sizeof(nbuf) - 1);
        Str body = str_make(nbuf, (isize)rn);
        CHECK(str_contains_nocase(body, STR("/sh/beta.txt")));
        CHECK(str_contains_nocase(body, STR("same_reload")));
    }

    /* Ctrl+S on unedited missing notice must NOT overwrite /sh/beta.txt on disk */
    CHECK(!note_app_save_tab(app, 1, 0));
    CHECK(!mock_vfs_exists("/sh/beta.txt"));

    /* Re-saving session while file is missing preserves path & viewstate without embedding notice */
    CHECK(note_named_sess_save(app, STR("same_reload")));
    CHECK(note_named_sess_load(app, STR("same_reload")));
    CHECK(app->tabs[1].missing_file == 1 && app->tabs[1].doc.dirty == 0);

    /* Restore /sh/beta.txt on disk -> watcher auto-heals tab and restores saved scroll/cursor! */
    Str s_restored = STR("line 0\nline 1\nline 2\nline 3\nline 4\nrestored!\n");
    (void)os_fs_write_file_atomic("/sh/beta.txt", s_restored.data, s_restored.len);
    note_app_check_external_changes(app, 910.0);
    CHECK(app->tabs[1].missing_file == 0);
    CHECK(app->tabs[1].top_line == 2 && app->tabs[1].doc.cursor == 14);
    {
        u8 rbuf[64] = {0};
        i64 rn = doc_read_bytes(&app->tabs[1].doc, 0, rbuf, 6);
        CHECK(rn == 6 && str_eq(str_make(rbuf, 6), STR("line 0")));
    }

    CHECK(note_named_sess_delete(app, STR("same_reload")));
    CHECK(app->active_session_name[0] == 0);
    note_app_shutdown(app);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

static void test_svg_text_zoom_scaling(void) {
    /* Verify bilinear upscaling (fs > SVG_FONT_MAX_PX) and box downscaling (fs < SVG_FONT_OS_MIN_PX)
     * track exact target screen coordinates instead of clamping at 72px or dropping long strings. */
    u8 g_alpha[16];
    for (i32 i = 0; i < 16; ++i) g_alpha[i] = 255u;
    OS_Glyph g = { g_alpha, 4, 4, 0, 4, 4, 4 << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };

    const i32 cw = 128;
    const i32 ch = 128;
    u32 *px = (u32 *)os_mem_calloc((usize)cw * (usize)ch, sizeof(u32));
    CHECK(px != 0);
    SwCanvas c;
    canvas_init(&c, px, cw, ch);
    Color fg = rgba(255, 80, 40, 255);
    u32 solid = color_pack_xrgb(fg);

    /* Upscale 4x4 glyph by 4.0 -> spans [20..36) x [30..46) with solid core [22..34) x [32..44) and AA fringe */
    svg_blit_glyph_up(&c, &g, 20.0f, 30.0f, 4.0f, fg, solid);
    CHECK(px[38 * cw + 28] == solid);
    CHECK(px[32 * cw + 22] == solid);
    CHECK(px[43 * cw + 33] == solid);
    CHECK(px[44 * cw + 34] != 0u);
    CHECK(px[28 * cw + 28] == 0u);
    CHECK(px[38 * cw + 38] == 0u);

    /* Offscreen-anchored huge glyph (gx0 = -18000, ratio = 4520 -> spans [-18000..+80]) stays visible! */
    mem_zero(px, (usize)cw * (usize)ch * sizeof(u32));
    svg_blit_glyph_up(&c, &g, -18000.0f, 10.0f, 4520.0f, fg, solid);
    CHECK(px[64 * cw + 40] != 0u);
    CHECK(px[64 * cw + 100] == 0u);
    mem_zero(px, (usize)cw * (usize)ch * sizeof(u32));
    svg_blit_glyph_up(&c, &g, -15000.0f, -5000.0f, 5000.0f, fg, solid);
    CHECK(px[64 * cw + 40] == solid);

    /* Downscale 4x4 glyph by 0.5 -> should fill [10..12) x [14..16) */
    mem_zero(px, (usize)cw * (usize)ch * sizeof(u32));
    svg_blit_glyph_down(&c, &g, 10.0f, 14.0f, 0.5f, fg, solid);
    CHECK(px[14 * cw + 10] == solid);
    CHECK(px[15 * cw + 11] == solid);
    CHECK(px[14 * cw + 13] == 0u);

    /* Subpixel RGB glyph averaging works identically in svg_glyph_sample */
    u8 rgb_a[12] = { 255u, 255u, 255u, 0u, 0u, 0u, 120u, 120u, 120u, 240u, 240u, 240u };
    OS_Glyph grgb = { rgb_a, 2, 2, 0, 2, 2, 2 << OS_FONT_ADV_SHIFT, OS_GLYPH_SUBPX_RGB };
    CHECK(svg_glyph_sample(&grgb, 0, 0) == 255u);
    CHECK(svg_glyph_sample(&grgb, 1, 0) == 0u);
    CHECK(svg_glyph_sample(&grgb, 0, 1) == 120u);
    CHECK(svg_glyph_sample(&grgb, 1, 1) == 240u);
    CHECK(svg_glyph_sample(&grgb, -1, 0) == 0u);
    CHECK(svg_glyph_sample(&grgb, 2, 0) == 0u);

    /* Full render at extreme zoom (12x -> fs > 200) and zoom-out (0.1x -> fs < 4) must not crash or reject */
    static const char kSvgZoom[] =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 60\">"
        "<rect x=\"10\" y=\"10\" width=\"80\" height=\"40\" fill=\"#223344\"/>"
        "<text x=\"50\" y=\"30\" font-size=\"18\" fill=\"#ffffff\" text-anchor=\"middle\">ZoomMe</text>"
        "</svg>";
    NoteSvgDoc *doc = note_svg_doc_parse(str_from_cstr(kSvgZoom));
    CHECK(doc != 0 && doc->text_count == 1);
    NoteSvgViewOpts opt = { .zoom = 12.0f, .pan_x = -40.0f, .pan_y = 15.0f, .bg_mode = SVG_BG_DARK, .dark_theme = 1 };
    NoteSvgStats st = {0};
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(st.shape_count == 1);
    opt.zoom = 0.25f;
    note_svg_doc_render(doc, &c, &opt, &st);
    CHECK(st.shape_count == 1);
    note_svg_doc_free(doc);
    os_mem_free(px);
}

static void run_viewstate_and_pin_tests(void) {
    test_recent_pinning_and_lru();
    test_viewstate_scroll_and_viewers();
    test_viewstate_multicursor_and_sessions();
    test_svg_tspan_and_text_layout();
    test_svg_text_zoom_scaling();
    test_tab_switch_chords_and_direct();
    test_session_reload_and_self_heal();
}
