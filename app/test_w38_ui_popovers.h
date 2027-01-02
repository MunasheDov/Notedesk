#pragma once

/*
 * app/test_w38_ui_popovers.h — Wave 38 Gauntlet #3 Lane 3 Regression Tests (Pure C11).
 *
 * Covers:
 *  1. Address bar autocomplete dismissal on popover open & allow_input==0 guard + last_pop_rect
 *  2. help_float same-frame suppression when POP_INDENT closes mid-frame
 *  3. Directory Browser filter recursively scanning collapsed subdirs + last_sidebar_rect
 *  4. Theme Studio All Tokens row label click selection + color picker reticle/tabs
 *  5. Command Palette ? Files hint bar, non-duplicated placeholder & compact match height
 *  6. Updater no auto-check on open & inline code pill selection highlight visibility
 */

#include "widgets/w_address_bar.h"
#include "widgets/w_color_picker.h"

extern Str  note_palette_hint_str(void);
extern Str  note_palette_placeholder_str(void);
extern i32  note_theme_studio_sel_token_pub(const NoteApp *app);
extern void note_theme_studio_set_expanded_pub(NoteApp *app, b32 expanded);

enum {
    W38_WIN_W       = 1024,
    W38_WIN_H       = 640,
    W38_MINI_W      = 320,
    W38_MINI_H      = 300,
    W38_HELP_X      = 100,
    W38_HELP_Y      = 100,
    W38_HELP_W      = 420,
    W38_HELP_H      = 260,
    W38_HELP_PROBE  = 24,
    W38_ROW_X       = 10,
    W38_ROW_Y       = 10,
    W38_ROW_W       = 220,
    W38_ROW_H       = 24,
    W38_SW_CLICK_X  = 20,
    W38_LBL_CLICK_X = 150,
    W38_ROW_CLICK_Y = 22,
    W38_PICK_X      = 10,
    W38_PICK_Y      = 10,
    W38_PICK_W      = 260,
    W38_PICK_H      = 260,
    W38_TAB_CLICK_Y = 28,
    W38_IND_OFF     = 14,
    W38_TS_DEF_TOK  = 13,
    W38_RGB_R       = 220,
    W38_RGB_G       = 80,
    W38_RGB_B       = 60,
    W38_RGB_DEF_R   = 40,
    W38_RGB_DEF_G   = 90,
    W38_RGB_DEF_B   = 180,
    W38_PATH_CAP    = 256,
};

static const f64 W38_T0         = 100.0;
static const f64 W38_DT         = 0.05;
static const f32 W38_SAT_MAX    = 1.0f;
static const f32 W38_LIGHT_MID  = 0.5f;
static const f32 W38_FRAME_DT   = 0.016f;

static UiStyle w38_make_style(const ThemePalette *th) {
    UiStyle st = {0};
    st.text = th->text;
    st.muted = th->muted_text;
    st.panel_bg = th->bar_bg;
    st.panel_border = th->bar_border;
    st.hover_bg = th->hover_bg;
    st.active_bg = th->active_bg;
    st.active_border = th->accent_bg;
    st.accent_bg = th->accent_bg;
    st.accent_fg = th->accent_fg;
    st.highlight = th->sel_bg;
    st.input_bg = th->input_bg;
    st.input_border = th->input_border;
    st.scroll_track = th->scroll_track;
    st.scroll_thumb = th->scroll_thumb;
    st.scroll_thumb_hot = th->scroll_thumb_hot;
    return st;
}

/* ---- 1. Address bar autocomplete dismissal on popover open & last_pop_rect ---- */

static void test_w38_addr_bar_dismiss_and_pop_rect(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/w38/doc.txt", (const u8 *)"hello world\n", 12));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W38_WIN_W, W38_WIN_H, W38_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/w38/doc.txt", 0) >= 0);
    w24_step(app, &fr, 0);

    app->focus = FOCUS_ADDRESS;
    w24_step(app, &fr, 0);
    WAddrBar *bar = (WAddrBar *)app->addr_bar;
    CHECK(bar != 0);
    if (bar) {
        bar->focused = 1;
        bar->dropdown_open = 1;
        bar->sugg_count = 1;
        cstr_copy_cstr(bar->suggs[0].label, WADDR_TEXT_CAP, "doc.txt");
        cstr_copy_cstr(bar->suggs[0].value, WADDR_TEXT_CAP, "/w38/doc.txt");

        /* Opening any popover dismisses address bar autocomplete and clears FOCUS_ADDRESS */
        note_app_toggle_popover(app, POP_SETTINGS);
        CHECK(app->popover == POP_SETTINGS);
        CHECK(bar->dropdown_open == 0);
        CHECK(bar->focused == 0);
        CHECK(app->focus != FOCUS_ADDRESS);

        w24_step(app, &fr, 0);
        const NoteAppV3State *v3 = note_app_v3_get(app);
        CHECK(v3 != 0 && v3->last_pop_rect.w > 0 && v3->last_pop_rect.h > 0);

        /* Direct dropdown guard: allow_input == 0 must suppress & close dropdown */
        bar->dropdown_open = 1;
        bar->sugg_count = 1;
        UiStyle st = w38_make_style(note_app_theme(app));
        OS_Input inp = {0};
        b32 rd = 0;
        SwCanvas c;
        canvas_init(&c, fr.px, fr.w, fr.h);
        UiFrame uf = {
            .c = &c, .inp = &inp, .style = &st, .scale = 1.0f,
            .dt = W38_FRAME_DT, .allow_input = 0, .cursor = 0, .needs_redraw = &rd,
        };
        char out_buf[W38_PATH_CAP];
        b32 picked = 0;
        w_addr_bar_draw_dropdown(&uf, &st, bar, app->addr_bar_rect, out_buf, W38_PATH_CAP, &picked);
        CHECK(bar->dropdown_open == 0);
        CHECK(picked == 0);

        note_app_close_popover(app, 0);
        CHECK(v3 != 0 && v3->last_pop_rect.w == 0 && v3->last_pop_rect.h == 0);
    }

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 2. help_float same-frame suppression when POP_INDENT closes mid-frame ---- */

static void test_w38_help_float_same_frame_suppression(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/w38/code.c", (const u8 *)"int main(void) {\n    return 0;\n}\n", 33));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W38_WIN_W, W38_WIN_H, W38_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/w38/code.c", 0) >= 0);
    w24_step(app, &fr, 0);

    /* Open floating Help window at a known rect in the editor area */
    note_help_float_set_open(app, 1, 0);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    CHECK(v3 != 0);
    if (v3) {
        v3->help_win.rect = rect_make(W38_HELP_X, W38_HELP_Y, W38_HELP_W, W38_HELP_H);
        v3->help_win.has_rect = 1;
    }
    w24_step(app, &fr, 0);
    CHECK(note_help_float_is_open(app) == 1);

    /* Open POP_INDENT over it */
    note_app_toggle_popover(app, POP_INDENT);
    CHECK(app->popover == POP_INDENT);
    w24_step(app, &fr, 0);
    CHECK(v3 != 0 && v3->last_pop_rect.w > 0 && v3->last_pop_rect.h > 0);
    Rect ind_r = v3 ? v3->last_pop_rect : rect_make(0, 0, 0, 0);

    /* Click first row inside POP_INDENT so it closes mid-frame */
    OS_Input clk = {0};
    clk.win_w = W38_WIN_W;
    clk.win_h = W38_WIN_H;
    clk.visible = 1;
    clk.focused = 1;
    clk.mouse_in_window = 1;
    clk.mouse_x = ind_r.x + W38_IND_OFF;
    clk.mouse_y = ind_r.y + W38_IND_OFF;
    clk.btn_pressed[OS_MBTN_LEFT] = 1;
    clk.btn_down[OS_MBTN_LEFT] = 1;
    clk.refresh_hz = OS_HZ_DEFAULT;
    SwCanvas c;
    canvas_init(&c, fr.px, fr.w, fr.h);
    fr.now_sec += W38_DT;
    (void)note_app_update_and_render(app, &clk, &c, fr.now_sec);

    /* POP_INDENT closed, help_float stayed open, suppressed this frame, and queued next-frame redraw */
    CHECK(app->popover == POP_NONE);
    CHECK(note_help_float_is_open(app) == 1);
    CHECK(app->immediate_redraw == 1);
    CHECK(v3 != 0 && v3->had_modal_popover_frame == 0);

    /* Probe pixel inside help_float rect: must NOT be bar_bg on closing frame, MUST be after next frame */
    i32 px_x = W38_HELP_X + W38_HELP_W - W38_HELP_PROBE;
    i32 px_y = W38_HELP_Y + W38_HELP_H - W38_HELP_PROBE;
    const ThemePalette *th = note_app_theme(app);
    u32 col_close_frame = fr.px[(usize)px_y * (usize)W38_WIN_W + (usize)px_x];
    u32 bar_xrgb = color_pack_xrgb(th->bar_bg);
    CHECK(col_close_frame != bar_xrgb);

    w24_step(app, &fr, 0);
    u32 col_next_frame = fr.px[(usize)px_y * (usize)W38_WIN_W + (usize)px_x];
    CHECK(col_next_frame == bar_xrgb);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 3. Directory Browser filter scans collapsed subdirs + last_sidebar_rect ---- */

static void test_w38_dir_browser_filter_collapsed(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/ws38/README.md", (const u8 *)"# root\n", 7));
    CHECK(mock_vfs_put("/ws38/data/items.csv", (const u8 *)"a,b\n1,2\n", 8));
    CHECK(mock_vfs_put("/ws38/node_modules/dep.csv", (const u8 *)"skip\n", 5));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W38_WIN_W, W38_WIN_H, W38_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path_ex(app, "/ws38/README.md", 0, 1) >= 0);
    note_dir_browser_sync_root(app);

    /* Add collapsed, unloaded subdir node "data" (mock os_fs_list_dir lists files only) */
    CHECK(note_dir_browser_op_create_folder(app, "/ws38", "data") == 1);
    CHECK(w32_sb_vis_contains(app, "data") == 1);
    CHECK(w32_sb_vis_contains(app, "items.csv") == 0);

    /* Typing "csv" lazily scans collapsed subdirectories and finds data/items.csv */
    note_dir_browser_set_filter(app, STR("csv"));
    CHECK(w32_sb_vis_contains(app, "data") == 1);
    CHECK(w32_sb_vis_contains(app, "items.csv") == 1);
    CHECK(w32_sb_vis_contains(app, "README.md") == 0);

    /* Noise dirs like node_modules are skipped even when present in tree */
    note_dir_browser_set_filter(app, STR_EMPTY);
    CHECK(note_dir_browser_op_create_folder(app, "/ws38", "node_modules") == 1);
    note_dir_browser_set_filter(app, STR("dep"));
    CHECK(w32_sb_vis_contains(app, "dep.csv") == 0);

    /* Sidebar rect is recorded when shown and zeroed when hidden */
    app->show_dir_browser = 1;
    w24_step(app, &fr, 0);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->last_sidebar_rect.w > 0 && v3->last_sidebar_rect.h > 0);

    app->show_dir_browser = 0;
    w24_step(app, &fr, 0);
    CHECK(v3 != 0 && v3->last_sidebar_rect.w == 0 && v3->last_sidebar_rect.h == 0);

    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 4. Theme Studio token label click selection & color picker reticle/tabs ---- */

static void test_w38_theme_studio_and_picker(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    u32 *px = (u32 *)os_mem_calloc((usize)W38_MINI_W * (usize)W38_MINI_H, sizeof(u32));
    WColorPicker *cp = (WColorPicker *)os_mem_calloc(1, sizeof(WColorPicker));
    CHECK(px != 0 && cp != 0);
    if (px && cp) {
        SwCanvas c;
        canvas_init(&c, px, W38_MINI_W, W38_MINI_H);
        UiStyle st = w38_make_style(note_app_theme(app));
        Rect row_r = rect_make(W38_ROW_X, W38_ROW_Y, W38_ROW_W, W38_ROW_H);
        Color cur = rgba(W38_RGB_R, W38_RGB_G, W38_RGB_B, RGBA_MAX);
        Color def = rgba(W38_RGB_DEF_R, W38_RGB_DEF_G, W38_RGB_DEF_B, RGBA_MAX);

        /* Clicking on the token label text (far right of swatch box) selects the row */
        OS_Input inp = {0};
        inp.mouse_x = W38_LBL_CLICK_X;
        inp.mouse_y = W38_ROW_CLICK_Y;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        inp.btn_down[OS_MBTN_LEFT] = 1;
        b32 rd = 0;
        UiFrame uf = {
            .c = &c, .inp = &inp, .style = &st, .scale = 1.0f,
            .dt = W38_FRAME_DT, .allow_input = 1, .cursor = 0, .needs_redraw = &rd,
        };
        b32 rev = 0;
        b32 clk_lbl = w_color_swatch_row(&uf, &st, row_r, STR("Primary Text"), cur, def, &rev);
        CHECK(clk_lbl == 1);
        CHECK(rev == 0);

        /* Clicking directly on the swatch square also selects the row */
        inp.mouse_x = W38_SW_CLICK_X;
        b32 clk_sw = w_color_swatch_row(&uf, &st, row_r, STR("Primary Text"), cur, def, &rev);
        CHECK(clk_sw == 1);
        CHECK(rev == 0);

        /* Color picker draws cleanly at max saturation and switches tabs on click */
        w_color_picker_set(cp, cur, def, 1, 0);
        cp->s = W38_SAT_MAX;
        cp->l = W38_LIGHT_MID;
        CHECK(cp->mode == WCP_OKHSL);
        Rect pick_r = rect_make(W38_PICK_X, W38_PICK_Y, W38_PICK_W, W38_PICK_H);
        inp.mouse_x = W38_PICK_X + W38_PICK_W / 2;
        inp.mouse_y = W38_TAB_CLICK_Y;
        (void)w_color_picker_draw(&uf, &st, cp, pick_r, &app->frame, &rev);
        CHECK(cp->mode == WCP_OKHSV);
    }
    os_mem_free(cp);
    os_mem_free(px);

    /* Verify Theme Studio opens with default token and expands All Tokens cleanly */
    W24Frame fr;
    CHECK(w24_frame_init(&fr, W38_WIN_W, W38_WIN_H, W38_T0));
    if (fr.px) {
        note_app_toggle_popover(app, POP_THEME_STUDIO);
        note_theme_studio_set_expanded_pub(app, 1);
        w24_step(app, &fr, 0);
        CHECK(note_theme_studio_sel_token_pub(app) == W38_TS_DEF_TOK);
        note_app_close_popover(app, 0);
        w24_frame_free(&fr);
    }

    w15_app_free(app);
}

/* ---- 5. Command Palette ? Files hint bar & compact height ---- */

static void test_w38_palette_hint_and_compact_height(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/w38/pal.txt", (const u8 *)"line1\nline2\nline3\n", 18));

    Str hint = note_palette_hint_str();
    Str ph = note_palette_placeholder_str();
    CHECK(str_find(hint, STR("? Files")) >= 0);
    CHECK(str_find(hint, STR("> Commands")) >= 0);
    CHECK(str_find(hint, STR("@ Symbols")) >= 0);
    CHECK(str_find(hint, STR(": Line")) >= 0);
    CHECK(!str_eq(hint, ph));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W38_WIN_W, W38_WIN_H, W38_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    CHECK(note_app_open_path(app, "/w38/pal.txt", 0) >= 0);
    w24_step(app, &fr, 0);

    note_app_open_palette(app);
    w24_step(app, &fr, 0);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0);
    i32 full_h = v3 ? v3->last_pop_rect.h : 0;

    textbox_set(&app->palette_box, STR(":2"));
    w24_step(app, &fr, 0);
    i32 compact_h = v3 ? v3->last_pop_rect.h : 0;
    CHECK(full_h > 0 && compact_h > 0 && compact_h < full_h);

    note_app_close_popover(app, 0);
    w24_frame_free(&fr);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 6. Updater no auto-check on open & inline code pill selection visibility ---- */

static void test_w38_updater_open_and_code_pill_sel(void) {
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    W24Frame fr;
    CHECK(w24_frame_init(&fr, W38_WIN_W, W38_WIN_H, W38_T0));
    if (!fr.px) {
        w15_app_free(app);
        return;
    }

    w24_step(app, &fr, 0);

    /* Opening POP_UPDATER must NOT auto-start network I/O */
    CHECK(app->updater.stage == UPD_STAGE_IDLE);
    note_app_toggle_popover(app, POP_UPDATER);
    CHECK(app->popover == POP_UPDATER);
    CHECK(app->updater.stage == UPD_STAGE_IDLE);

    /* Render changelog with inline code pill before and after Ctrl+A selection */
    cstr_copy_cstr(app->updater.changelog, (isize)sizeof(app->updater.changelog),
                   "# Changelog\n\n## 0.4.4\n- Press `Ctrl+P` for palette\n");
    w24_step(app, &fr, 0);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->last_pop_rect.w > 0 && v3->last_pop_rect.h > 0);
    Rect ur = v3 ? v3->last_pop_rect : rect_make(0, 0, 0, 0);

    u32 hover_xrgb = color_pack_xrgb(note_app_theme(app)->hover_bg);
    i32 hover_before = 0;
    for (i32 y = ur.y; y < ur.y + ur.h && y < W38_WIN_H; ++y) {
        for (i32 x = ur.x; x < ur.x + ur.w && x < W38_WIN_W; ++x) {
            if (fr.px[(usize)y * (usize)W38_WIN_W + (usize)x] == hover_xrgb) hover_before++;
        }
    }
    CHECK(hover_before > 0);

    /* Select all with Ctrl+A: inline code pill gets blended sel_bg tint instead of plain hover_bg */
    w24_send_key(app, &fr, OS_KEY_A, OS_MOD_CTRL);
    i32 hover_after = 0;
    for (i32 y = ur.y; y < ur.y + ur.h && y < W38_WIN_H; ++y) {
        for (i32 x = ur.x; x < ur.x + ur.w && x < W38_WIN_W; ++x) {
            if (fr.px[(usize)y * (usize)W38_WIN_W + (usize)x] == hover_xrgb) hover_after++;
        }
    }
    CHECK(hover_after < hover_before);

    note_app_close_popover(app, 0);
    w24_frame_free(&fr);
    w15_app_free(app);
}

static void run_w38_ui_popovers_tests(void) {
    test_w38_addr_bar_dismiss_and_pop_rect();
    test_w38_help_float_same_frame_suppression();
    test_w38_dir_browser_filter_collapsed();
    test_w38_theme_studio_and_picker();
    test_w38_palette_hint_and_compact_height();
    test_w38_updater_open_and_code_pill_sel();
}
