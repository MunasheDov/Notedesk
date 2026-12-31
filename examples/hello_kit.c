/*
 * examples/hello_kit.c — Minimal Copy-Out Kit & Standalone Widgets Showcase (Pure C11, zero app/, zero libc).
 *
 * Demonstrates:
 *   - OS_LoopConfig reactive VSync loop (0% idle CPU, instant wakeup on input)
 *   - SwCanvas + base/base_ui.h + all 4 decoupled widgets/w_*.h headers:
 *       * widgets/w_color_picker.h (Björn Ottosson Okhsl / Okhsv / OKLCH)
 *       * widgets/w_address_bar.h  (Editable URI/Path Bar + Autocomplete Dropdown)
 *       * widgets/w_grid.h         (Virtualized Data Grid with Sort/Edit/NULL/Dirty)
 *       * widgets/w_tree.h         (Virtualized Collapsible Tree View)
 *   - Dual Linux main() and CRT-free Win32 WinMainCRTStartup() entrypoints
 */

#include "base/base_ui.h"
#include "widgets/w_color_picker.h"
#include "widgets/w_address_bar.h"
#include "widgets/w_grid.h"
#include "widgets/w_tree.h"

#ifdef _WIN32
void __stdcall ExitProcess(unsigned int code);
#endif

enum {
    HK_WIN_W       = 960,
    HK_WIN_H       = 620,
    HK_PAD         = 14,
    HK_GAP         = 10,
    HK_BAR_H       = 30,
    HK_SWATCH_H    = 28,
    HK_LEFT_W      = 300,
    HK_GRID_ROWS   = 6,
    HK_GRID_COLS   = 3,
    HK_TREE_NODES  = 5,
    HK_CELL_CAP    = 64,
    HK_URI_CAP     = 256,
    HK_SUGG_SAMPLE = 3,
    HK_PICKER_H    = 320,
};

static const f32 HK_MIN_SCALE   = 0.75f;
static const f32 HK_BAR_H_DP    = 30.0f;
static const u32 HK_COL_BG      = 0x16181Du;
static const u32 HK_COL_PANEL   = 0x1F232Bu;
static const u32 HK_COL_BORDER  = 0x333945u;
static const u32 HK_COL_TEXT    = 0xE6E9EFu;
static const u32 HK_COL_MUTED   = 0x9AA3B2u;
static const u32 HK_COL_ACCENT  = 0x4C8BF5u;
static const u32 HK_COL_ACC_FG  = 0xFFFFFFu;
static const u32 HK_COL_HOVER   = 0x2B313Cu;
static const u32 HK_COL_ACTIVE  = 0x354155u;
static const u32 HK_COL_INPUT   = 0x121419u;
static const u32 HK_COL_TRACK   = 0x1A1D24u;
static const u32 HK_COL_THUMB   = 0x3D4452u;
static const u32 HK_COL_THUMB_H = 0x555E70u;

typedef struct {
    WColorPicker picker;
    WAddrBar     addr;
    WGridState   grid_st;
    WTreeState   tree_st;
    char         uri[HK_URI_CAP];
    char         cells[HK_GRID_ROWS][HK_GRID_COLS][HK_CELL_CAP];
    b32          dirty[HK_GRID_ROWS][HK_GRID_COLS];
    b32          tree_open;
    i32          sort_col;
    b32          sort_desc;
} HkState;

static void hk_suggest(void *ctx, Str query, WAddrSuggestion *out, i32 max_out, i32 *out_count) {
    (void)ctx;
    static const char *const kUrls[HK_SUGG_SAMPLE] = {
        "kit://widgets/overview",
        "kit://theme/okhsl-studio",
        "file:///workspace/sample.csv",
    };
    static const char *const kBadges[HK_SUGG_SAMPLE] = { "KIT", "THEME", "FILE" };
    i32 n = 0;
    for (i32 i = 0; i < HK_SUGG_SAMPLE && n < max_out; ++i) {
        Str u = str_from_cstr(kUrls[i]);
        if (query.len == 0 || str_contains_nocase(u, query)) {
            cstr_copy(out[n].label, (isize)sizeof(out[n].label), u);
            cstr_copy(out[n].value, (isize)sizeof(out[n].value), u);
            cstr_copy_cstr(out[n].badge, (isize)sizeof(out[n].badge), kBadges[i]);
            n++;
        }
    }
    if (out_count) *out_count = n;
}

static i64 hk_grid_rows(void *ctx) {
    (void)ctx;
    return HK_GRID_ROWS;
}
static i32 hk_grid_cols(void *ctx) {
    (void)ctx;
    return HK_GRID_COLS;
}
static b32 hk_grid_is_pk(void *ctx, i32 col) {
    (void)ctx;
    return (col == 0) ? 1 : 0;
}
static Str hk_grid_col_name(void *ctx, i32 col, Arena *a) {
    (void)ctx;
    (void)a;
    static const char *const kCols[HK_GRID_COLS] = { "ID", "Widget", "Status" };
    return (col >= 0 && col < HK_GRID_COLS) ? str_from_cstr(kCols[col]) : STR_EMPTY;
}
static Str hk_grid_cell(void *ctx, i64 row, i32 col, Arena *a, b32 *is_null, b32 *is_dirty) {
    (void)a;
    HkState *s = (HkState *)ctx;
    if (row < 0 || row >= HK_GRID_ROWS || col < 0 || col >= HK_GRID_COLS) return STR_EMPTY;
    if (s->cells[row][col][0] == 0) {
        *is_null = 1;
        return STR_EMPTY;
    }
    *is_dirty = s->dirty[row][col];
    return str_from_cstr(s->cells[row][col]);
}
static b32 hk_grid_commit(void *ctx, i64 row, i32 col, Str val) {
    HkState *s = (HkState *)ctx;
    if (row < 0 || row >= HK_GRID_ROWS || col < 0 || col >= HK_GRID_COLS) return 0;
    cstr_copy(s->cells[row][col], HK_CELL_CAP, val);
    s->dirty[row][col] = 1;
    return 1;
}
static void hk_grid_sort(void *ctx, i32 col, b32 desc) {
    HkState *s = (HkState *)ctx;
    s->sort_col = col;
    s->sort_desc = desc;
}

static i32 hk_tree_count(void *ctx) {
    const HkState *s = (const HkState *)ctx;
    return s->tree_open ? HK_TREE_NODES : 1;
}
static b32 hk_tree_info(void *ctx, i32 row, Arena *a, WTreeRow *out) {
    (void)a;
    const HkState *s = (const HkState *)ctx;
    if (row == 0) {
        out->depth = 0;
        out->has_children = 1;
        out->expanded = s->tree_open;
        out->key = STR("widgets");
        out->badge = STR("{4}");
        return 1;
    }
    static const char *const kKeys[HK_TREE_NODES - 1] = {
        "w_color_picker.h", "w_address_bar.h", "w_grid.h", "w_tree.h",
    };
    static const char *const kVals[HK_TREE_NODES - 1] = {
        "Okhsl / Okhsv / OKLCH", "URI + Autocomplete", "Virtualized Data Grid", "Collapsible Tree",
    };
    i32 idx = row - 1;
    if (idx < 0 || idx >= HK_TREE_NODES - 1) return 0;
    out->depth = 1;
    out->key = str_from_cstr(kKeys[idx]);
    out->value = str_from_cstr(kVals[idx]);
    return 1;
}
static b32 hk_tree_toggle(void *ctx, i32 row, b32 expand) {
    HkState *s = (HkState *)ctx;
    if (row != 0) return 0;
    s->tree_open = expand ? 1 : 0;
    return 1;
}
static i32 hk_tree_parent(void *ctx, i32 row) {
    (void)ctx;
    return (row > 0) ? 0 : IDX_NONE;
}

static void hk_init_state(HkState *s) {
    cstr_copy_cstr(s->uri, (isize)sizeof(s->uri), "kit://widgets/overview");
    Color accent = rgb_hex(HK_COL_ACCENT);
    w_color_picker_set(&s->picker, accent, accent, 1, 1);
    w_grid_state_init(&s->grid_st);
    w_tree_state_init(&s->tree_st);
    s->tree_open = 1;
    static const char *const kInit[HK_GRID_ROWS][HK_GRID_COLS] = {
        { "1", "w_color_picker.h", "Okhsl/Okhsv/OKLCH" },
        { "2", "w_address_bar.h",  "Autocomplete" },
        { "3", "w_grid.h",         "Virtualized" },
        { "4", "w_tree.h",         "Collapsible" },
        { "5", "nullable_demo",    "" },
        { "6", "dirty_demo",       "Modified" },
    };
    for (i32 r = 0; r < HK_GRID_ROWS; ++r) {
        for (i32 c = 0; c < HK_GRID_COLS; ++c) {
            cstr_copy_cstr(s->cells[r][c], HK_CELL_CAP, kInit[r][c]);
        }
    }
    s->dirty[HK_GRID_ROWS - 1][HK_GRID_COLS - 1] = 1;
}

static i32 hk_app_main(void) {
    char exe_dir[PATH_CAP];
    os_get_app_dir(OS_DIR_EXE, "hello_kit", exe_dir, (isize)sizeof(exe_dir));
    os_font_init(exe_dir);

    f32 scale = os_detect_dpi_scale();
    if (scale < HK_MIN_SCALE) scale = 1.0f;

    i32 init_w = ui_sc(scale, (f32)HK_WIN_W, HK_WIN_W);
    i32 init_h = ui_sc(scale, (f32)HK_WIN_H, HK_WIN_H);
    if (!os_window_init(init_w, init_h, "Hello Kit — Standalone Widgets")) {
        os_font_shutdown();
        return 1;
    }

    HkState *s = (HkState *)os_mem_calloc(1, sizeof(HkState));
    if (!s) {
        os_window_shutdown();
        os_font_shutdown();
        return 1;
    }
    hk_init_state(s);

    UiStyle st = {0};
    st.text             = rgb_hex(HK_COL_TEXT);
    st.muted            = rgb_hex(HK_COL_MUTED);
    st.panel_bg         = rgb_hex(HK_COL_PANEL);
    st.panel_border     = rgb_hex(HK_COL_BORDER);
    st.hover_bg         = rgb_hex(HK_COL_HOVER);
    st.active_bg        = rgb_hex(HK_COL_ACTIVE);
    st.active_border    = rgb_hex(HK_COL_ACCENT);
    st.accent_bg        = rgb_hex(HK_COL_ACCENT);
    st.accent_fg        = rgb_hex(HK_COL_ACC_FG);
    st.highlight        = rgb_hex(HK_COL_ACCENT);
    st.input_bg         = rgb_hex(HK_COL_INPUT);
    st.input_border     = rgb_hex(HK_COL_BORDER);
    st.scroll_track     = rgb_hex(HK_COL_TRACK);
    st.scroll_thumb     = rgb_hex(HK_COL_THUMB);
    st.scroll_thumb_hot = rgb_hex(HK_COL_THUMB_H);

    WGridModel gm = {
        .ctx            = s,
        .row_count      = hk_grid_rows,
        .col_count      = hk_grid_cols,
        .col_name       = hk_grid_col_name,
        .col_is_pk      = hk_grid_is_pk,
        .cell_text      = hk_grid_cell,
        .on_commit_edit = hk_grid_commit,
        .on_sort_col    = hk_grid_sort,
    };
    WTreeModel tm = {
        .ctx        = s,
        .row_count  = hk_tree_count,
        .row_info   = hk_tree_info,
        .on_toggle  = hk_tree_toggle,
        .parent_row = hk_tree_parent,
    };

    OS_LoopConfig loop_cfg = {0};
    loop_cfg.mode = OS_LOOP_REACTIVE;
    loop_cfg.bg_policy = OS_BG_PAUSE_HIDDEN;
    OS_Loop lp = {0};
    OS_Input inp = {0};

    while (!os_window_should_close()) {
        f64 now = 0.0;
        OS_StepAction act = os_loop_step(&lp, &loop_cfg, &inp, 0, 0.0, &now);
        for (isize i = 0; i < inp.key_count; ++i) {
            if (inp.keys[i].key == OS_KEY_ESCAPE && !s->addr.focused && !s->grid_st.editing) {
                os_window_request_quit();
            }
        }
        if (act != OS_STEP_RENDER) continue;

        i32 w = 0;
        i32 h = 0;
        u32 *pixels = os_window_pixels(&w, &h);
        if (!pixels || w <= 0 || h <= 0) continue;

        SwCanvas c;
        canvas_init(&c, pixels, w, h);
        OS_Cursor cursor = OS_CURSOR_ARROW;
        b32 needs_redraw = 0;
        UiFrame uf = { .c = &c, .inp = &inp, .style = &st, .scale = scale, .allow_input = 1,
                       .cursor = &cursor, .needs_redraw = &needs_redraw };
        ArenaTemp scratch = scratch_begin(0, 0);

        if (!s->addr.focused && !s->picker.hex_focused) {
            (void)w_grid_handle_keys(&gm, &s->grid_st, &inp, scratch.arena, &needs_redraw);
            (void)w_tree_handle_keys(&tm, &s->tree_st, &inp, &needs_redraw);
        }

        draw_rect_fill(&c, rect_make(0, 0, w, h), rgb_hex(HK_COL_BG));
        i32 pad = ui_sc(scale, (f32)HK_PAD, HK_PAD);
        i32 gap = ui_sc(scale, (f32)HK_GAP, HK_GAP);
        Rect body = rect_pad(rect_make(0, 0, w, h), pad);

        Rect addr_r = rect_cut_top(&body, ui_sc(scale, HK_BAR_H_DP, HK_BAR_H));
        (void)rect_cut_top(&body, gap);
        char sub_buf[HK_URI_CAP];
        if (w_addr_bar_draw(&uf, &st, &s->addr, addr_r, str_from_cstr(s->uri),
                            STR("Enter URI or path..."), hk_suggest, s, sub_buf, (isize)sizeof(sub_buf))) {
            cstr_copy_cstr(s->uri, (isize)sizeof(s->uri), sub_buf);
        }

        Rect left_r = rect_cut_left(&body, ui_sc(scale, (f32)HK_LEFT_W, HK_LEFT_W));
        (void)rect_cut_left(&body, gap);
        Rect sw_r = rect_cut_top(&left_r, ui_sc(scale, (f32)HK_SWATCH_H, HK_SWATCH_H));
        (void)rect_cut_top(&left_r, gap);
        b32 sw_rev = 0;
        (void)w_color_swatch_row(&uf, &st, sw_r, STR("Accent Color"), s->picker.color, s->picker.default_color, &sw_rev);
        if (sw_rev) {
            w_color_picker_set(&s->picker, s->picker.default_color, s->picker.default_color, 1, 1);
            st.accent_bg = s->picker.color;
        }
        Rect pk_r = rect_cut_top(&left_r, i32_min(left_r.h, ui_sc(scale, (f32)HK_PICKER_H, HK_PICKER_H)));
        b32 pk_rev = 0;
        if (w_color_picker_draw(&uf, &st, &s->picker, pk_r, scratch.arena, &pk_rev)) {
            st.accent_bg = s->picker.color;
            st.active_border = s->picker.color;
        }

        Rect grid_r = rect_cut_top(&body, body.h / 2);
        (void)rect_cut_top(&body, gap);
        w_grid_draw(&uf, &st, &gm, &s->grid_st, grid_r, scratch.arena);
        w_tree_draw(&uf, &st, &tm, &s->tree_st, body, scratch.arena);

        b32 picked = 0;
        w_addr_bar_draw_dropdown(&uf, &st, &s->addr, addr_r, sub_buf, (isize)sizeof(sub_buf), &picked);
        if (picked) cstr_copy_cstr(s->uri, (isize)sizeof(s->uri), sub_buf);

        scratch_end(scratch);
        os_set_cursor(cursor);
        os_window_present();
    }

    os_mem_free(s);
    os_window_shutdown();
    os_font_shutdown();
    return 0;
}

#ifdef _WIN32
void WinMainCRTStartup(void) {
    i32 rc = hk_app_main();
    ExitProcess((unsigned int)rc);
}
#else
int main(void) {
    return hk_app_main();
}
#endif
