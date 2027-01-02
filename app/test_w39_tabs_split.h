#pragma once

/*
 * app/test_w39_tabs_split.h — Unit Tests for Wave 39 Lane 5A:
 *   1. Overlays remap on tab close, tab reorder, and clear on reuse
 *   2. TabH fields (ctx_tab, tab_hover, autoscroll.tab, save_toast.tab) remap on close/reorder
 *   3. Per-tab wrap_ovr updates note_tab_effective_word_wrap
 *   4. note_split_set_secondary_tab seeds secondary tab state
 *
 * Pure C11, zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

extern void note_overlays_clear_tab(NoteApp *app, i32 tab_idx);
extern void note_overlays_on_tab_closed(NoteApp *app, i32 closed_idx);
extern void note_overlays_on_tab_reordered(NoteApp *app, i32 from_idx, i32 to_idx);

static void w39_test_overlays_tab_remap(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    note_app_new_scratch_tab(app, 1);
    note_app_new_scratch_tab(app, 1);
    note_app_new_scratch_tab(app, 1);
    CHECK(app->tab_count >= 3);

    note_overlays_clear(app);
    if (!app->overlays) {
        app->overlays = arena_push(&app->perm, NoteOverlay, 8);
    }
    mem_zero(&app->overlays[0], sizeof(NoteOverlay));
    app->overlays[0].tab = tab_h_from_idx0(0);
    mem_zero(&app->overlays[1], sizeof(NoteOverlay));
    app->overlays[1].tab = tab_h_from_idx0(1);
    mem_zero(&app->overlays[2], sizeof(NoteOverlay));
    app->overlays[2].tab = tab_h_from_idx0(2);
    app->overlay_count = 3;
    CHECK(app->overlay_count == 3);

    app->ctx_tab = tab_h_from_idx0(2);
    app->tab_hover = tab_h_from_idx0(1);
    app->autoscroll.tab = tab_h_from_idx0(0);
    app->save_toast.tab = tab_h_from_idx0(2);

    /* Close tab 1: tab 1 overlay removed, tab 2 decremented to 1 */
    note_overlays_on_tab_closed(app, 1);
    CHECK(app->overlay_count == 2);
    CHECK(tab_h_to_idx0(app->overlays[0].tab) == 0);
    CHECK(tab_h_to_idx0(app->overlays[1].tab) == 1);
    CHECK(tab_h_to_idx0(app->ctx_tab) == 1);
    CHECK(!tab_h_is_valid(app->tab_hover));
    CHECK(tab_h_to_idx0(app->autoscroll.tab) == 0);
    CHECK(tab_h_to_idx0(app->save_toast.tab) == 1);

    /* Reorder tab 0 -> 1: overlays swap indices */
    note_overlays_on_tab_reordered(app, 0, 1);
    CHECK(tab_h_to_idx0(app->overlays[0].tab) == 1);
    CHECK(tab_h_to_idx0(app->overlays[1].tab) == 0);
    CHECK(tab_h_to_idx0(app->ctx_tab) == 0);
    CHECK(tab_h_to_idx0(app->autoscroll.tab) == 1);

    /* Clear tab 1: removes only tab 1 overlay */
    note_overlays_clear_tab(app, 1);
    CHECK(app->overlay_count == 1);
    CHECK(tab_h_to_idx0(app->overlays[0].tab) == 0);

    w15_app_free(app);
}

static void w39_test_wrap_ovr_and_split_seed(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    note_app_new_scratch_tab(app, 1);
    note_app_new_scratch_tab(app, 1);
    NoteTabV3Ext *ext = note_tab_v3_ensure(&app->tabs[0]);
    CHECK(ext != 0);
    if (ext) {
        app->word_wrap = 0;
        ext->wrap_ovr = 0;
        CHECK(note_tab_effective_word_wrap(app, &app->tabs[0]) == 0);
        ext->wrap_ovr = 2; /* force on */
        CHECK(note_tab_effective_word_wrap(app, &app->tabs[0]) == 1);
        app->word_wrap = 1;
        ext->wrap_ovr = 1; /* force off */
        CHECK(note_tab_effective_word_wrap(app, &app->tabs[0]) == 0);
    }

    app->active_tab = 0;
    app->tabs[1].top_line = 7;
    note_split_set_secondary_tab(app, 1);
    CHECK(app->split_active == 1);
    CHECK(tab_h_to_idx0(app->split_tab) == 1);
    CHECK(app->split_top_line == 7);

    w15_app_free(app);
}

static void run_w39_tabs_split_tests(void) {
    w39_test_overlays_tab_remap();
    w39_test_wrap_ovr_and_split_seed();
}
