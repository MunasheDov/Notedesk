/*
 * examples/hello_kit.c — Minimal Copy-Out Kit Starter App (Pure C11, zero app/, zero libc).
 *
 * Demonstrates:
 *   - OS_LoopConfig reactive VSync loop (0% idle CPU, instant wakeup on input)
 *   - SwCanvas + draw_rect_fill + draw_text + ui_button
 *   - os_detect_dpi_scale() HiDPI scaling
 *   - Clean exit on Esc or window close
 *   - Dual Linux main() and CRT-free Win32 WinMainCRTStartup() entrypoints
 */

#include "base/base_ui.h"

#ifdef _WIN32
void __stdcall ExitProcess(unsigned int code);
#endif

static const i32 HK_WIN_W        = 640;
static const i32 HK_WIN_H        = 360;
static const i32 HK_PAD          = 24;
static const i32 HK_BTN_W        = 160;
static const i32 HK_BTN_H        = 38;
static const i32 HK_BTN_GAP      = 12;
static const i32 HK_INFO_CAP     = 128;
static const i32 HK_TITLE_MIN_DY = 34;
static const i32 HK_BODY_MIN_DY  = 38;
static const f32 HK_TITLE_PAD_Y  = 12.0f;
static const f32 HK_BODY_PAD_Y   = 24.0f;
static const f32 HK_MIN_SCALE    = 0.75f;
static const f32 HK_TITLE_PX     = 22.0f;
static const f32 HK_BODY_PX      = 14.0f;
static const u32 HK_COL_BG       = 0x16181Du;
static const u32 HK_COL_PANEL    = 0x1F232Bu;
static const u32 HK_COL_BORDER   = 0x333945u;
static const u32 HK_COL_TEXT     = 0xE6E9EFu;
static const u32 HK_COL_MUTED    = 0x9AA3B2u;
static const u32 HK_COL_ACCENT   = 0x4C8BF5u;
static const u32 HK_COL_ACC_FG   = 0xFFFFFFu;
static const u32 HK_COL_HOVER    = 0x2B313Cu;
static const u32 HK_COL_ACTIVE   = 0x354155u;

static void hk_render(SwCanvas *c, const OS_Input *inp, const UiStyle *st, f32 scale,
                      i32 clicks, OS_Cursor *cursor) {
    i32 pad = ui_sc(scale, (f32)HK_PAD, HK_PAD);
    i32 title_px = ui_font_px(scale, HK_TITLE_PX);
    i32 body_px = ui_font_px(scale, HK_BODY_PX);
    i32 btn_w = ui_sc(scale, (f32)HK_BTN_W, HK_BTN_W);
    i32 btn_h = ui_sc(scale, (f32)HK_BTN_H, HK_BTN_H);
    i32 btn_gap = ui_sc(scale, (f32)HK_BTN_GAP, HK_BTN_GAP);

    Rect screen = rect_make(0, 0, c->w, c->h);
    draw_rect_fill(c, screen, rgb_hex(HK_COL_BG));

    Rect card = rect_pad(screen, pad);
    draw_rect_fill(c, card, st->panel_bg);
    draw_rect_outline(c, card, st->panel_border, 1);

    Rect body = rect_pad(card, pad);
    Rect title_r = rect_cut_top(&body, ui_sc(scale, HK_TITLE_PX + HK_TITLE_PAD_Y, HK_TITLE_MIN_DY));
    draw_text(c, OS_FONT_BOLD, title_px, title_r.x, title_r.y, STR("Hello from the C11 Copy-Out Kit"), st->text);

    char info[HK_INFO_CAP];
    cstr_fmt(info, (isize)sizeof(info), "DPI scale: %.2fx   Clicks: %d   Press Esc to quit",
             (f64)scale, clicks);
    Rect info_r = rect_cut_top(&body, ui_sc(scale, HK_BODY_PX + HK_BODY_PAD_Y, HK_BODY_MIN_DY));
    draw_text(c, OS_FONT_REGULAR, body_px, info_r.x, info_r.y, str_from_cstr(info), st->muted);

    UiFrame ui = {0};
    ui.c = c;
    ui.inp = inp;
    ui.style = st;
    ui.scale = scale;
    ui.allow_input = 1;
    ui.cursor = cursor;

    Rect btn_row = rect_cut_top(&body, btn_h);
    Rect btn_r = rect_cut_left(&btn_row, btn_w);
    (void)ui_button(&ui, btn_r, STR("Count Click"), body_px, 1, 0, 1, 0);

    (void)rect_cut_left(&btn_row, btn_gap);
    Rect quit_r = rect_cut_left(&btn_row, btn_w / 2);
    (void)ui_button(&ui, quit_r, STR("Quit"), body_px, 1, 0, 0, 0);
}

static i32 hk_app_main(void) {
    char exe_dir[PATH_CAP];
    os_get_app_dir(OS_DIR_EXE, "hello_kit", exe_dir, (isize)sizeof(exe_dir));
    os_font_init(exe_dir);

    f32 scale = os_detect_dpi_scale();
    if (scale < HK_MIN_SCALE) scale = 1.0f;

    i32 init_w = ui_sc(scale, (f32)HK_WIN_W, HK_WIN_W);
    i32 init_h = ui_sc(scale, (f32)HK_WIN_H, HK_WIN_H);
    if (!os_window_init(init_w, init_h, "Hello Kit")) {
        os_font_shutdown();
        return 1;
    }

    UiStyle st = {0};
    st.text          = rgb_hex(HK_COL_TEXT);
    st.muted         = rgb_hex(HK_COL_MUTED);
    st.panel_bg      = rgb_hex(HK_COL_PANEL);
    st.panel_border  = rgb_hex(HK_COL_BORDER);
    st.hover_bg      = rgb_hex(HK_COL_HOVER);
    st.active_bg     = rgb_hex(HK_COL_ACTIVE);
    st.active_border = rgb_hex(HK_COL_ACCENT);
    st.accent_bg     = rgb_hex(HK_COL_ACCENT);
    st.accent_fg     = rgb_hex(HK_COL_ACC_FG);

    OS_LoopConfig loop_cfg = {0};
    loop_cfg.mode      = OS_LOOP_REACTIVE;
    loop_cfg.bg_policy = OS_BG_PAUSE_HIDDEN;

    OS_Loop lp = {0};
    OS_Input inp = {0};
    i32 clicks = 0;

    while (!os_window_should_close()) {
        f64 now = 0.0;
        OS_StepAction act = os_loop_step(&lp, &loop_cfg, &inp, 0, 0.0, &now);

        for (isize i = 0; i < inp.key_count; ++i) {
            if (inp.keys[i].key == OS_KEY_ESCAPE) {
                os_window_request_quit();
            }
        }

        if (act == OS_STEP_RENDER) {
            i32 w = 0, h = 0;
            u32 *pixels = os_window_pixels(&w, &h);
            if (pixels && w > 0 && h > 0) {
                SwCanvas c;
                canvas_init(&c, pixels, w, h);
                OS_Cursor cursor = OS_CURSOR_ARROW;

                i32 pad = ui_sc(scale, (f32)HK_PAD, HK_PAD);
                i32 tx = pad + pad;
                i32 ty = pad + pad + ui_sc(scale, HK_TITLE_PX + HK_TITLE_PAD_Y, HK_TITLE_MIN_DY) +
                         ui_sc(scale, HK_BODY_PX + HK_BODY_PAD_Y, HK_BODY_MIN_DY);
                i32 btn_w = ui_sc(scale, (f32)HK_BTN_W, HK_BTN_W);
                i32 btn_h = ui_sc(scale, (f32)HK_BTN_H, HK_BTN_H);
                i32 btn_gap = ui_sc(scale, (f32)HK_BTN_GAP, HK_BTN_GAP);

                if (inp.btn_pressed[OS_MBTN_LEFT]) {
                    if (rect_contains(rect_make(tx, ty, btn_w, btn_h), inp.mouse_x, inp.mouse_y)) {
                        clicks++;
                    } else if (rect_contains(rect_make(tx + btn_w + btn_gap, ty, btn_w / 2, btn_h),
                                             inp.mouse_x, inp.mouse_y)) {
                        os_window_request_quit();
                    }
                }

                hk_render(&c, &inp, &st, scale, clicks, &cursor);
                os_set_cursor(cursor);
                os_window_present();
            }
        }
    }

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
