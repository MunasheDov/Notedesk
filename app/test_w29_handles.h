#pragma once

/*
 * app/test_w29_handles.h — Unit tests for Typed Handles + Zero-Is-Empty invariants,
 * struct compaction budgets, slot-0 dummy safety, and external ±1 index translation.
 */

static void test_w29_handle_primitives_and_sizes(void) {
    /* 1. Handle storage widths */
    CHECK(sizeof(TabH) == 1 && sizeof(RecentH) == 1 && sizeof(SheetH) == 1);
    CHECK(sizeof(TableColH) == 1 && sizeof(NavHistH) == 1 && sizeof(DragSibH) == 1);
    CHECK(sizeof(N3dMatH) == 1 && sizeof(N3dObjH) == 1);
    CHECK(sizeof(SvgGradH) == 1 && sizeof(SvgDefH) == 1 && sizeof(DotNodeH) == 1);

    CHECK(sizeof(JsonNodeH) == 2 && sizeof(NpsFileH) == 2 && sizeof(AnsiStyleH) == 2);
    CHECK(sizeof(SheetStyleH) == 2 && sizeof(N3dVertH) == 2 && sizeof(N3djNodeH) == 2);
    CHECK(sizeof(NdbNodeH) == 2 && sizeof(DiffFoldH) == 2 && sizeof(FoldH) == 2);
    CHECK(sizeof(OverlayH) == 2 && sizeof(SqlObjH) == 2);

    CHECK(sizeof(DiffHunkH) == 4 && sizeof(DiffLineH) == 4);
    CHECK(sizeof(UndoStateH) == 4 && sizeof(PieceH) == 4);

    /* 2. Zero-is-empty & external 0-based round-trip */
    TabH t_nil = BASE_HANDLE_NIL(TabH);
    CHECK(tab_h_is_nil(t_nil) && !tab_h_is_valid(t_nil) && tab_h_raw(t_nil) == 0);
    CHECK(tab_h_to_idx0(t_nil) == IDX_NONE);
    CHECK(tab_h_is_nil(tab_h_from_idx0(IDX_NONE)));

    TabH t0 = tab_h_from_idx0(0);
    TabH t3 = tab_h_from_idx0(3);
    CHECK(tab_h_is_valid(t0) && tab_h_raw(t0) == 1 && tab_h_to_idx0(t0) == 0);
    CHECK(tab_h_is_valid(t3) && tab_h_raw(t3) == 4 && tab_h_to_idx0(t3) == 3);
    CHECK(!tab_h_eq(t0, t3) && tab_h_eq(t3, tab_h_make(4)));

    /* 3. Slot-0-is-empty macro safety (nil and OOB both fall back to slot 0) */
    i32 pool[4] = { 0, 100, 200, 300 };
    CHECK(BASE_HANDLE_AT(pool, tab_h_nil(), 3) == 0);
    CHECK(BASE_HANDLE_AT(pool, tab_h_make(1), 3) == 100);
    CHECK(BASE_HANDLE_AT(pool, tab_h_make(3), 3) == 300);
    CHECK(BASE_HANDLE_AT(pool, tab_h_make(9), 3) == 0);
    CHECK(!BASE_HANDLE_VALID_IN(tab_h_nil(), 3));
    CHECK(BASE_HANDLE_VALID_IN(tab_h_make(2), 3));
    CHECK(!BASE_HANDLE_VALID_IN(tab_h_make(4), 3));

    /* 4. Compact struct size budgets (view-private structs also enforced by BASE_STATIC_ASSERT) */
    CHECK(sizeof(NoteCellStyleSlot) == 8);
    CHECK(sizeof(Note3dTri) == 8);
    CHECK(sizeof(Note3dVert) <= 28);
    CHECK(sizeof(SvgShape) <= 36);
    CHECK(sizeof(NoteDiffVisRow) <= 24);
    CHECK(sizeof(NoteOverlay) <= 344);
}

static void test_w29_zero_init_and_pools(void) {
    /* Zero-initialized structs start in valid nil/empty state with no -1 boilerplate */
    NoteOverlay ov = {0};
    CHECK(tab_h_is_nil(ov.tab)); /* 0 = wildcard active tab */

    NoteTableState ts = {0};
    CHECK(table_col_h_is_nil(ts.sort_col));
    CHECK(table_col_h_is_nil(ts.ctx_col));
    CHECK(table_col_h_is_nil(ts.resize_col));
    CHECK(table_col_h_is_nil(ts.col_selected));

    NoteAppV3State v3 = {0};
    CHECK(drag_sib_h_is_nil(v3.tab_drag_hover_sib));
    CHECK(tab_h_is_nil(v3.tab_drag_orig));

    NoteSaveToast toast = {0};
    CHECK(tab_h_is_nil(toast.tab));

    NoteAutoScrollState asc = {0};
    CHECK(tab_h_is_nil(asc.tab));

    NoteSheetBook sb = {0};
    CHECK(sheet_h_is_nil(sb.active_sheet));

    NoteDiffView dv = {0};
    CHECK(diff_hunk_h_is_nil(dv.cur_hunk));
    CHECK(DIFF_ROW_NONE == 0);

    /* App-init zero-is-empty verification for TabH/OverlayH/RecentH + ANSI style spans */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (app) {
        note_app_init_opts(app, 0, 1);
        CHECK(overlay_h_is_nil(app->overlay_cur));
        CHECK(overlay_h_is_nil(app->ctx_ovl_idx));
        CHECK(recent_h_is_nil(app->recent_hover));
        CHECK(tab_h_is_nil(app->split_tab));
        CHECK(tab_h_is_nil(app->confirm_close_tab));
        CHECK(tab_h_is_nil(app->tab_hover));
        CHECK(tab_h_is_nil(app->dragging_tab));
        CHECK(tab_h_is_nil(app->drag_tab_target));
        CHECK(tab_h_is_nil(app->ctx_tab));

        Str ansi = STR("\x1b[31merr1\x1b[0m ok \x1b[31merr2\x1b[0m ok \x1b[31merr3\x1b[0m\n");
        note_console_record_run(app, STR("test"), STR("."), ansi, 0, 0, 1, 0, 0, 0.0);
        CHECK(note_console_span_count(app) == 4); /* dim header + 3 red spans */

        note_app_shutdown(app);
        os_mem_free(app);
    }
}

static void run_w29_handle_tests(void) {
    test_w29_handle_primitives_and_sizes();
    test_w29_zero_init_and_pools();
}
