/*
 * app/bench_gate.c — Automated Timing & Keystroke-Delay Regression Gate (Pure C11, Headless).
 *
 * Layer A (100% Deterministic, Never Flaky):
 *   - Fast-paint activation & <10% dirty-area budget across Plaintext, 10k-line C syntax,
 *     raw Markdown, Backspace, Delete, Left/Right navigation, and caret blink.
 *   - 0-pixel-diff Fast-Paint vs. Full-Paint oracle across all 1920x1080 pixels.
 * Layer B (Hardware-Normalized Timing Matrix):
 *   - Calibrates T_sol (1920x1080 semi-transparent alpha-blend fill) and measures P50/P95/Max
 *     across 51 warmed runs for 12 latency-critical benchmarks, gated by both T/T_sol and
 *     generous CI hard ceilings.
 */

#define _POSIX_C_SOURCE 200809L

#include "base/base.h"
#include "app/note_ui.h"
#include "app/note_jobs.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum {
    BG_WIN_W          = 1920,
    BG_WIN_H          = 1080,
    BG_TTU_W          = 1280,
    BG_TTU_H          = 720,
    BG_WARM_RUNS      = 5,
    BG_TIMED_RUNS     = 51,
    BG_BENCH_COUNT    = 16,
    BG_C_LINES        = 10000,
    BG_C_TARGET_LINE  = 5000,
    BG_MD_TARGET_LINE = 19,
    BG_FIVE_MB_TARGET = 5 * 1024 * 1024 + 65536,
    BG_LIVE_RUNS      = 3,
    BG_LIVE_MAX_MS    = 250,
    BG_ASYNC_WAIT_MS  = 500,
    BG_WAIT_STEP_NS   = 1000000,
};

/* ---- Headless Framebuffer & Instrumented Present State ---- */

static u32  *g_live_fb = 0;
static u32  *g_present_buf = 0;
static u32  *g_ref_fb = 0;
static i32   g_win_w = BG_WIN_W;
static i32   g_win_h = BG_WIN_H;
static i32   g_last_present_rects = 0;
static i64   g_last_dirty_pixels = 0;
static b32   g_last_full_present = 0;
static b32   g_bg_chrome = 1;
static b32   g_bg_quit = 0;
static b32   g_bg_max = 0;
static b32   g_bg_full = 0;
static char  g_bg_clip[512];

/* ---- Minimal Headless Window, Image, Clipboard & Job Stubs ---- */

f32 os_detect_dpi_scale(void) { return 1.0f; }
void os_window_set_initial_placement(const OS_WindowPlacement *p) {}
b32 os_window_get_placement(OS_WindowPlacement *out) {
    if (out) mem_zero(out, sizeof(*out));
    return 0;
}
void os_window_set_custom_chrome(b32 en) { g_bg_chrome = en ? 1 : 0; }
b32 os_window_has_custom_chrome(void) { return g_bg_chrome; }
void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {}
void os_window_set_ime_spot(i32 x, i32 y, i32 w, i32 h) {}
void os_window_ime_commit(void) {}
void os_window_set_frame_theme(b32 dark, u32 brd) {}
void os_window_set_bg_color(u32 bg) {}
void os_window_set_resize_cb(void (*cb)(void *), void *ctx) {}
void os_window_minimize(void) {}
void os_window_toggle_maximize(void) { g_bg_max = !g_bg_max; }
b32 os_window_is_maximized(void) { return g_bg_max && !g_bg_full; }
b32 os_window_init(i32 w, i32 h, const char *title) { return 1; }
void os_window_shutdown(void) {}
b32 os_window_should_close(void) { return g_bg_quit; }
void os_window_request_quit(void) { g_bg_quit = 1; }
void os_window_toggle_fullscreen(void) { g_bg_full = !g_bg_full; }
b32 os_window_is_fullscreen(void) { return g_bg_full; }
void os_window_set_start_hidden(b32 h) {}
void os_window_show(void) {}
void os_window_hide(void) {}
void os_window_focus(void) {}
void os_window_set_pos(i32 screen_x, i32 screen_y) {}
b32 os_window_get_screen_rect(i32 *out_x, i32 *out_y, i32 *out_w, i32 *out_h) {
    if (out_x) *out_x = 0;
    if (out_y) *out_y = 0;
    if (out_w) *out_w = g_win_w;
    if (out_h) *out_h = g_win_h;
    return 1;
}
b32 os_cursor_screen_pos(i32 *out_x, i32 *out_y) {
    if (out_x) *out_x = 0;
    if (out_y) *out_y = 0;
    return 0;
}
u32 os_window_other_pid_at_screen_pos(i32 screen_x, i32 screen_y) { return 0u; }
b32 os_drag_preview_show(i32 screen_x, i32 screen_y, i32 w, i32 h, const u32 *bgra_pixels) { return 1; }
void os_drag_preview_move(i32 screen_x, i32 screen_y) {}
void os_drag_preview_hide(void) {}
void os_window_poll(OS_Input *inp) {}
void os_window_wait_event(i32 ms) {}
void os_window_set_extra_wait_fd(i32 fd) {}
void os_window_set_extra_wait_fd_ex(i32 fd, b32 ww) {}
void os_window_set_extra_wait_handle(void *h) {}
f32 os_window_refresh_hz(void) { return 60.0f; }
b32 os_window_wait_vsync(void) { return 0; }
void os_window_prewarm(void) {}
void os_set_window_title(const char *t) {}
void os_set_window_icon(const OS_IconImage *ic, isize n) {}
void os_set_cursor(OS_Cursor cur) {}
void os_wake_event_loop(void) {}
isize os_window_take_dropped_files(Arena *a, Str *out, isize max_n) { return 0; }
Str os_window_take_dropped_text(Arena *a) { return STR_EMPTY; }
b32 os_window_begin_drag_text(Str t) { return t.len > 0 ? 1 : 0; }
b32 os_window_begin_drag_file(const char *p) { return (p && p[0]) ? 1 : 0; }
b32 os_window_fb_preserved(void) { return 1; }
u32 *os_window_pixels(i32 *out_w, i32 *out_h) {
    if (out_w) *out_w = g_win_w;
    if (out_h) *out_h = g_win_h;
    return g_live_fb;
}
u64 os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    if (out_buf_count) *out_buf_count = 2;
    if (out_w) *out_w = g_win_w;
    if (out_h) *out_h = g_win_h;
    return (u64)g_win_w * (u64)g_win_h * 4u;
}
void os_window_present(void) {
    g_last_present_rects = 0;
    g_last_full_present = 1;
    g_last_dirty_pixels = (i64)g_win_w * (i64)g_win_h;
    if (g_live_fb && g_present_buf && g_win_w > 0 && g_win_h > 0) {
        mem_copy(g_present_buf, g_live_fb, (usize)g_win_w * (usize)g_win_h * sizeof(u32));
    }
}
void os_window_present_rects(const OS_Rect *rects, isize count) {
    g_last_present_rects = (i32)count;
    g_last_full_present = 0;
    g_last_dirty_pixels = 0;
    if (!g_live_fb || !g_present_buf || !rects || count <= 0) return;
    for (isize i = 0; i < count; ++i) {
        i32 x0 = i32_clamp(0, rects[i].x, g_win_w);
        i32 y0 = i32_clamp(0, rects[i].y, g_win_h);
        i32 x1 = i32_clamp(x0, rects[i].x + rects[i].w, g_win_w);
        i32 y1 = i32_clamp(y0, rects[i].y + rects[i].h, g_win_h);
        i32 rw = x1 - x0;
        if (rw <= 0 || y1 <= y0) continue;
        for (i32 y = y0; y < y1; ++y) {
            usize off = (usize)y * (usize)g_win_w + (usize)x0;
            mem_copy(g_present_buf + off, g_live_fb + off, (usize)rw * sizeof(u32));
        }
        g_last_dirty_pixels += (i64)rw * (i64)(y1 - y0);
    }
}
void os_clipboard_set(Str text) { cstr_copy(g_bg_clip, (isize)sizeof(g_bg_clip), text); }
Str os_clipboard_get(Arena *s) { return g_bg_clip[0] ? str_clone(s, str_from_cstr(g_bg_clip)) : STR_EMPTY; }
void os_clipboard_set_media(u8 *a, isize b, u8 *c, isize d, u8 *e, isize f, OS_MediaMime g) {}
b32 os_encode_png(const u32 *px, i32 w, i32 h, u8 **out, isize *len) { return 0; }
b32 os_decode_image(const u8 *d, isize n, i32 mw, i32 mh, OS_DecodedImage *out) {
    if (out) mem_zero(out, sizeof(*out));
    return 0;
}
void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    os_mem_free(img->pixels);
    mem_zero(img, sizeof(*img));
}
void note_jobs_init(void) {}
void note_jobs_shutdown(void) {}
b32 note_jobs_take_wakeup(void) { return 0; }
void note_updater_set_check_opts(const char *a, const char *b, const char *c) {}
void note_updater_get_check_opts(char *a, isize ac, char *b, isize bc, char *c, isize cc) {
    if (a && ac > 0) a[0] = 0;
    if (b && bc > 0) b[0] = 0;
    if (c && cc > 0) c[0] = 0;
}
void note_updater_check_async(const char *u) {}
void note_updater_download_async(const char *u, const char *s, i64 sz, const char *d) {}
b32 note_updater_poll(UpdaterInfo *out) { return 0; }
b32 note_jobs_open_dialog_async(const char *d) { return 0; }
b32 note_jobs_save_dialog_async(i32 t, const char *d, const char *n) { return 0; }
b32 note_jobs_poll_dialog(b32 *s, i32 *t, b32 *a, char *p, isize c) { return 0; }
void note_jobs_list_fonts_async(void) {}
b32 note_jobs_poll_fonts(OS_FontFamily *f, isize cap, isize *cnt) { return 0; }
void note_jobs_prune_undo_async(const char *d) {}
b32 note_jobs_save_undo_async(const NoteDoc *d, const char *p) { return 0; }
b32 note_jobs_undo_save_busy(void) { return 0; }
void note_jobs_wait_undo_save(void) {}
b32 note_jobs_write_file_async(const char *p, const u8 *d, isize n, b32 fa) {
    return os_fs_write_file_atomic(p, d, n);
}
void note_jobs_prune_scratches_async(const char *d, const char *const *k, isize n) {}
b32 note_jobs_decode_img_async(const char *p, i32 mw, i32 mh, u64 id) { return 0; }
b32 note_jobs_poll_img(u64 *id, b32 *ok, OS_DecodedImage *img, i64 *mt, i64 *sz) { return 0; }
void note_jobs_flush_io(void) {}

/* ---- Filesystem Cleanup, Input & Render Helpers ---- */

static void bg_rm_rf(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        DIR *dir = opendir(path);
        if (dir) {
            struct dirent *de = 0;
            while ((de = readdir(dir)) != 0) {
                if (cstr_eq(de->d_name, ".") || cstr_eq(de->d_name, "..")) continue;
                char child[PATH_CAP];
                isize n = cstr_fmt(child, (isize)sizeof(child), "%s/%s", path, de->d_name);
                if (n > 0 && n < (isize)sizeof(child)) bg_rm_rf(child);
            }
            closedir(dir);
        }
        (void)rmdir(path);
    } else {
        (void)unlink(path);
    }
}

static OS_Input bg_base_input(i32 w, i32 h) {
    OS_Input inp = { .win_w = w, .win_h = h, .focused = 1, .visible = 1,
                     .mouse_x = IDX_NONE, .mouse_y = IDX_NONE, .refresh_hz = OS_HZ_DEFAULT };
    return inp;
}

static OS_Input bg_text_input(i32 w, i32 h, const char *utf8) {
    OS_Input inp = bg_base_input(w, h);
    isize len = isize_min(cstr_len(utf8), (isize)OS_INPUT_TEXT_CAP);
    if (len > 0) mem_copy(inp.text_utf8, utf8, (usize)len);
    inp.text_len = len;
    return inp;
}

static OS_Input bg_key_input(i32 w, i32 h, OS_Key key, u32 mods) {
    OS_Input inp = bg_base_input(w, h);
    inp.keys[0].key = key;
    inp.keys[0].mods = mods;
    inp.key_count = 1;
    inp.mods = mods;
    return inp;
}

static void bg_render_present(NoteApp *app, const OS_Input *inp, SwCanvas *cv, f64 now_sec) {
    app->skip_bg_in_render = 1;
    (void)note_app_update_and_render(app, inp, cv, now_sec);
    app->skip_bg_in_render = 0;
    if (app->present_rect_count > 0) {
        os_window_present_rects(app->present_rects, app->present_rect_count);
    } else {
        os_window_present();
    }
}

static void bg_sort_f64(f64 *a, i32 n) {
    for (i32 i = 1; i < n; ++i) {
        f64 v = a[i];
        i32 j = i - 1;
        while (j >= 0 && a[j] > v) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = v;
    }
}

static NoteApp *bg_new_app(SwCanvas *out_cv, i32 w, i32 h) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return 0;
    note_app_init_opts(app, 0, 1);
    app->theme_id = THEME_DARK;
    app->zoom = 1.0f;
    app->dpi_scale = 1.0f;
    app->editor_font_size = NOTE_FONT_SIZE_DEF;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->syntax_highlight = 1;
    app->scroll_smooth = 0;
    app->auto_indent = 1;
    app->focus = FOCUS_EDITOR;
    app->status_msg[0] = 0;
    if (out_cv) {
        canvas_init(out_cv, g_live_fb, w, h);
        out_cv->img_cache = app->img_scale_cache;
    }
    return app;
}

static void bg_free_app(NoteApp *app) {
    if (!app) return;
    note_app_shutdown(app);
    os_mem_free(app);
}

static void bg_setup_tab(NoteApp *app, i32 idx, const char *title, SynLang lang,
                         b32 md_wy, Str text, i64 target_line) {
    NoteTab *t = &app->tabs[idx];
    t->is_scratch = 0;
    cstr_fmt(t->path, (isize)sizeof(t->path), "/tmp/notedesk_bench_mem/%s", title);
    cstr_copy_cstr(t->display_title, (isize)sizeof(t->display_title), title);
    doc_set_text_mem(&t->doc, text);
    t->lang = lang;
    t->lang_manual = 1;
    t->md_wysiwyg = md_wy ? 1 : 0;
    i64 ln = i64_clamp(0, target_line, i64_max(0, doc_total_lines(&t->doc) - 1));
    i64 ls = 0;
    i64 le = 0;
    i64 lnext = 0;
    doc_line_bounds(&t->doc, ln, &ls, &le, &lnext);
    doc_move_cursor(&t->doc, le, 0);
    t->top_line = i64_max(0, ln - 10);
    t->top_subrow = 0;
    t->scroll_x = 0;
    t->scroll_px_off = 0.0f;
    t->scroll_rem_px = 0.0f;
    t->scroll_vel_px = 0.0f;
    app->active_tab = idx;
    app->fast_paint.valid = 0;
}

static void bg_prime_fast(NoteApp *app, SwCanvas *cv, f64 *io_t, const char *seed) {
    OS_Input idle = bg_base_input(cv->w, cv->h);
    OS_Input warm = bg_text_input(cv->w, cv->h, seed);
    bg_render_present(app, &idle, cv, *io_t);
    *io_t += 0.016;
    bg_render_present(app, &warm, cv, *io_t);
    *io_t += 0.016;
    app->fast_paint.valid = 0;
    bg_render_present(app, &idle, cv, *io_t);
    *io_t += 0.016;
}

/* ---- Fixture Builders ---- */

static char *bg_build_c_buf(i32 min_lines, isize min_bytes, i32 period,
                            b32 has_target, isize *out_len) {
    usize cap = (usize)isize_max((isize)min_lines * 72, min_bytes) + 4096u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) return 0;
    StrBuf sb = sb_from_buf(buf, (isize)cap);
    for (i32 i = 0; i < min_lines || sb.len < min_bytes; ++i) {
        if (has_target && i == BG_C_TARGET_LINE) {
            sb_cstr(&sb, "    i32 acc = total + delta; // bench target\n");
        } else if ((i % period) == 0) {
            sb_fmt(&sb, "static i32 compute_checksum(i32 x_%d, i32 y_%d) {\n", i, i);
        } else if ((i % period) == period - 1) {
            sb_cstr(&sb, "    return acc;\n}\n");
        } else {
            sb_fmt(&sb, "    i32 tmp_%d = (acc * 33 + %d) ^ 0x1337;\n", i % period, i);
        }
    }
    *out_len = sb.len;
    return buf;
}

static char *bg_build_md_text(isize *out_len) {
    usize cap = 65536u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) return 0;
    StrBuf sb = sb_from_buf(buf, (isize)cap);
    sb_cstr(&sb,
        "# NoteDesk Benchmark Document\n\n"
        "A paragraph with **bold emphasis**, *italic notes*, and clean prose.\n\n"
        "## Checklist & Structure\n"
        "- [x] Software canvas fast-paint active\n"
        "- [ ] Measure Markdown WYSIWYG vs raw latency\n"
        "- Plain bullet item for wrap and layout testing\n\n"
        "```c\n"
        "static i32 add_pair(i32 x, i32 y) {\n"
        "    return x + y;\n"
        "}\n"
        "```\n\n"
        "| Metric | Target | Notes |\n"
        "| --- | --- | --- |\n"
        "| Typing | <1ms | Fast-paint partial present |\n"
        "| Scroll | <16ms | Smooth spring frame |\n\n"
        "Notes on fast typing latency in raw markdown mode\n\n");
    for (i32 i = 0; i < 60; ++i) {
        sb_fmt(&sb, "### Section %d\nParagraph %d with **strong words** and *italics*.\n\n",
               i + 1, i + 1);
    }
    *out_len = sb.len;
    return buf;
}

static b32 bg_write_5mb_file(const char *path) {
    isize len = 0;
    char *buf = bg_build_c_buf(0, BG_FIVE_MB_TARGET, 40, 0, &len);
    if (!buf) return 0;
    b32 ok = os_fs_write_file_atomic(path, (const u8 *)buf, len);
    os_mem_free(buf);
    return ok;
}

/* ---- Layer A: 100% Deterministic Fast-Paint & 0-Pixel-Diff Oracle ---- */

static b32 bg_fast_hit_ok(const NoteApp *app, i32 w, i32 h) {
    return (!g_last_full_present &&
            app->present_rect_count >= 1 && app->present_rect_count <= 2 &&
            g_last_present_rects == app->present_rect_count &&
            g_last_dirty_pixels > 0 &&
            g_last_dirty_pixels * 10 < (i64)w * (i64)h) ? 1 : 0;
}

static b32 bg_assert_fast(const char *label, const NoteApp *app, i32 w, i32 h) {
    b32 ok = bg_fast_hit_ok(app, w, h);
    f64 pct = 100.0 * (f64)g_last_dirty_pixels / (f64)((i64)w * (i64)h);
    printf("  [LAYER-A] %-24s rects=%d dirty=%.2f%% %s\n",
           label, app->present_rect_count, pct, ok ? "PASS" : "FAIL");
    return ok;
}

static b32 bg_step_fast(NoteApp *app, SwCanvas *cv, const OS_Input *inp, f64 *io_t, const char *label) {
    bg_render_present(app, inp, cv, *io_t);
    *io_t += 0.016;
    return bg_assert_fast(label, app, cv->w, cv->h);
}

static b32 bg_check_zero_diff_oracle(const char *label, NoteApp *app, SwCanvas *live_cv,
                                     const OS_Input *key_inp, f64 t_key) {
    bg_render_present(app, key_inp, live_cv, t_key);
    if (!bg_assert_fast(label, app, live_cv->w, live_cv->h)) return 0;

    i32 w = live_cv->w;
    i32 h = live_cv->h;
    u32 npx = (u32)w * (u32)h;
    mem_set(g_ref_fb, 0xCC, (usize)npx * sizeof(u32));
    SwCanvas ref_cv = {0};
    canvas_init(&ref_cv, g_ref_fb, w, h);
    ref_cv.img_cache = app->img_scale_cache;

    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
    OS_Input idle = bg_base_input(w, h);
    app->skip_bg_in_render = 1;
    (void)note_app_update_and_render(app, &idle, &ref_cv, t_key);
    app->skip_bg_in_render = 0;

    u32 diff_live = 0;
    u32 diff_pres = 0;
    i32 fx = -1;
    i32 fy = -1;
    u32 fgot = 0;
    u32 fexp = 0;
    for (u32 i = 0; i < npx; ++i) {
        b32 dl = (g_live_fb[i] != g_ref_fb[i]);
        b32 dp = (g_present_buf[i] != g_ref_fb[i]);
        if ((dl || dp) && fx < 0) {
            fx = (i32)(i % (u32)w);
            fy = (i32)(i / (u32)w);
            fgot = dl ? g_live_fb[i] : g_present_buf[i];
            fexp = g_ref_fb[i];
        }
        diff_live += dl ? 1u : 0u;
        diff_pres += dp ? 1u : 0u;
    }
    b32 ok = (diff_live == 0 && diff_pres == 0);
    if (ok) {
        printf("  [ORACLE ] %-24s 0/%u differing pixels (live & present) PASS\n", label, npx);
    } else {
        printf("  [ORACLE ] %-24s FAIL live_diff=%u pres_diff=%u first=(%d,%d) got=0x%08X exp=0x%08X\n",
               label, diff_live, diff_pres, fx, fy, fgot, fexp);
    }
    return ok;
}

static i32 bg_run_layer_a(Str c_10k, Str md_doc) {
    printf("=== Layer A: Deterministic Fast-Paint & 0-Pixel-Diff Gates (%dx%d) ===\n",
           BG_WIN_W, BG_WIN_H);
    i32 fails = 0;
    f64 t = 10.0;
    SwCanvas cv = {0};
    NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
    if (!app) return 1;

    static const char kPlain[] =
        "Line 0: NoteDesk plaintext benchmark header\n"
        "Line 1: Second line with plenty of horizontal room for typing tests\n"
        "Line 2: Trailing line to keep viewport populated\n";
    bg_setup_tab(app, 0, "plain.txt", SYN_LANG_PLAIN, 0, STR(kPlain), 1);
    bg_prime_fast(app, &cv, &t, "ww");

    OS_Input k_plain = bg_text_input(BG_WIN_W, BG_WIN_H, "a");
    if (!bg_check_zero_diff_oracle("plain_typing", app, &cv, &k_plain, t)) fails++;
    t += 0.016;

    bg_prime_fast(app, &cv, &t, "zz");
    OS_Input k_bs = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_BACKSPACE, 0);
    OS_Input k_left = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_LEFT, 0);
    OS_Input k_right = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_RIGHT, 0);
    OS_Input k_del = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_DELETE, 0);
    if (!bg_step_fast(app, &cv, &k_bs, &t, "backspace")) fails++;
    if (!bg_step_fast(app, &cv, &k_left, &t, "arrow_left")) fails++;
    if (!bg_step_fast(app, &cv, &k_right, &t, "arrow_right")) fails++;
    bg_render_present(app, &k_left, &cv, t);
    t += 0.016;
    if (!bg_step_fast(app, &cv, &k_del, &t, "delete_key")) fails++;

    t += app->tw.caret_blink_sec + 0.05;
    OS_Input k_idle = bg_base_input(BG_WIN_W, BG_WIN_H);
    if (!bg_step_fast(app, &cv, &k_idle, &t, "caret_blink")) fails++;

    bg_setup_tab(app, 0, "big.c", SYN_LANG_C, 0, c_10k, BG_C_TARGET_LINE);
    bg_prime_fast(app, &cv, &t, "w");
    OS_Input k_c = bg_text_input(BG_WIN_W, BG_WIN_H, "x");
    if (!bg_check_zero_diff_oracle("c_10k_syntax_typing", app, &cv, &k_c, t)) fails++;
    t += 0.016;

    bg_setup_tab(app, 0, "notes.md", SYN_LANG_MARKDOWN, 0, md_doc, BG_MD_TARGET_LINE);
    bg_prime_fast(app, &cv, &t, "w");
    OS_Input k_md = bg_text_input(BG_WIN_W, BG_WIN_H, "m");
    if (!bg_step_fast(app, &cv, &k_md, &t, "md_raw_typing")) fails++;

    bg_free_app(app);
    return fails;
}

/* ---- Layer B: Hardware-Normalized Timing Matrix ---- */

typedef struct {
    const char *name;
    f64         p50_ms;
    f64         p95_ms;
    f64         max_ms;
    f64         sol_ratio;
    f64         hard_ms;
    f64         max_ratio;
    b32         passed;
} BenchResult;

static void bg_record(BenchResult *out, const char *name, f64 *samples,
                      f64 t_sol, f64 hard_ms, f64 max_ratio, b32 extra_ok) {
    bg_sort_f64(samples, BG_TIMED_RUNS);
    out->name = name;
    out->p50_ms = samples[BG_TIMED_RUNS / 2];
    out->p95_ms = samples[(BG_TIMED_RUNS * 95) / 100];
    out->max_ms = samples[BG_TIMED_RUNS - 1];
    out->sol_ratio = out->p50_ms / t_sol;
    out->hard_ms = hard_ms;
    out->max_ratio = max_ratio;
    out->passed = (extra_ok && out->p50_ms <= hard_ms && out->sol_ratio <= max_ratio) ? 1 : 0;
}

static f64 bg_calibrate_t_sol(void) {
    SwCanvas cv = {0};
    canvas_init(&cv, g_live_fb, BG_WIN_W, BG_WIN_H);
    Rect full = rect_make(0, 0, BG_WIN_W, BG_WIN_H);
    Color col = rgba(0x3A, 0x6E, 0xA5, 0x80);
    f64 samples[BG_TIMED_RUNS];
    for (i32 i = 0; i < BG_WARM_RUNS + BG_TIMED_RUNS; ++i) {
        u64 t0 = os_now_ns();
        draw_rect_fill(&cv, full, col);
        u64 t1 = os_now_ns();
        if (i >= BG_WARM_RUNS) samples[i - BG_WARM_RUNS] = (f64)(t1 - t0) * 1e-6;
    }
    bg_sort_f64(samples, BG_TIMED_RUNS);
    return samples[BG_TIMED_RUNS / 2] > 0.05 ? samples[BG_TIMED_RUNS / 2] : 0.05;
}

static b32 bg_time_loop(NoteApp *app, SwCanvas *cv, const OS_Input *inp,
                        f64 *io_now, b32 expect_fast, f64 samples[BG_TIMED_RUNS]) {
    b32 ok = 1;
    for (i32 i = 0; i < BG_WARM_RUNS + BG_TIMED_RUNS; ++i) {
        u64 t0 = os_now_ns();
        bg_render_present(app, inp, cv, *io_now);
        u64 t1 = os_now_ns();
        if (i >= BG_WARM_RUNS) {
            samples[i - BG_WARM_RUNS] = (f64)(t1 - t0) * 1e-6;
            if (expect_fast && !bg_fast_hit_ok(app, cv->w, cv->h)) ok = 0;
        }
        *io_now += 0.016;
    }
    return ok;
}

static void bg_bench_simple(BenchResult *res, const char *name, const char *title,
                            SynLang lang, b32 md_wy, Str text, i64 line, const char *prime_seed,
                            const OS_Input *inp, b32 expect_fast, b32 smooth,
                            f64 t_sol, f64 hard_ms, f64 max_ratio) {
    SwCanvas cv = {0};
    NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
    app->scroll_smooth = smooth ? 1 : 0;
    f64 now = 100.0;
    bg_setup_tab(app, 0, title, lang, md_wy, text, line);
    if (prime_seed) {
        bg_prime_fast(app, &cv, &now, prime_seed);
    } else {
        OS_Input idle = bg_base_input(BG_WIN_W, BG_WIN_H);
        bg_render_present(app, &idle, &cv, now);
        now += 0.016;
    }
    f64 samples[BG_TIMED_RUNS];
    b32 ok = bg_time_loop(app, &cv, inp, &now, expect_fast, samples);
    bg_record(res, name, samples, t_sol, hard_ms, max_ratio, ok);
    bg_free_app(app);
}

#include "app/bench_gate_ext.h"
#include "app/bench_gate_ram.h"

static void bg_run_layer_b(Str c_10k, Str md_doc, const char *path_5mb,
                           f64 *out_t_sol, BenchResult results[BG_BENCH_COUNT]) {
    f64 t_sol = bg_calibrate_t_sol();
    *out_t_sol = t_sol;
    f64 samples[BG_TIMED_RUNS];
    i32 bi = 0;

    static const char kPlain[] =
        "NoteDesk fast typing latency line 0\nTarget typing line: \nTrailing context line\n";
    OS_Input k_ch = bg_text_input(BG_WIN_W, BG_WIN_H, "a");
    OS_Input k_bs = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_BACKSPACE, 0);
    OS_Input k_ret = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_RETURN, 0);
    OS_Input k_sc = bg_base_input(BG_WIN_W, BG_WIN_H);
    k_sc.mouse_in_window = 1;
    k_sc.mouse_x = BG_WIN_W / 2;
    k_sc.mouse_y = BG_WIN_H / 2;
    k_sc.scroll_y = 3.0f;
    k_sc.scroll_is_smooth = 1;

    /* 1-6: typing (plain, 10k C, raw MD), backspace, MD WYSIWYG, Enter newline */
    bg_bench_simple(&results[bi++], "keystroke_fast_plain", "plain.txt", SYN_LANG_PLAIN, 0,
                    STR(kPlain), 1, "w", &k_ch, 1, 0, t_sol, 2.5, 2.0);
    bg_bench_simple(&results[bi++], "keystroke_fast_c_syn", "big.c", SYN_LANG_C, 0,
                    c_10k, BG_C_TARGET_LINE, "w", &k_ch, 1, 0, t_sol, 3.0, 2.5);
    bg_bench_simple(&results[bi++], "keystroke_fast_md_raw", "notes.md", SYN_LANG_MARKDOWN, 0,
                    md_doc, BG_MD_TARGET_LINE, "w", &k_ch, 1, 0, t_sol, 3.0, 2.5);
    bg_bench_simple(&results[bi++], "cmd_backspace_fast", "bs.txt", SYN_LANG_PLAIN, 0, STR(kPlain),
                    1, "zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz",
                    &k_bs, 1, 0, t_sol, 2.5, 2.0);
    bg_bench_simple(&results[bi++], "keystroke_full_md_wy", "wy.md", SYN_LANG_MARKDOWN, 1,
                    md_doc, BG_MD_TARGET_LINE, "w", &k_ch, 0, 0, t_sol, 35.0, 25.0);
    bg_bench_simple(&results[bi++], "cmd_enter_newline", "enter.c", SYN_LANG_C, 0,
                    c_10k, BG_C_TARGET_LINE, 0, &k_ret, 0, 0, t_sol, 30.0, 25.0);

    /* 7. cmd_undo_redo_10k */
    {
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        f64 now = 400.0;
        bg_setup_tab(app, 0, "undo.c", SYN_LANG_C, 0, c_10k, BG_C_TARGET_LINE);
        OS_Input k_ins = bg_text_input(BG_WIN_W, BG_WIN_H, "/*edit*/");
        bg_render_present(app, &k_ins, &cv, now);
        note_undo_break_coalesce(&app->tabs[0].doc);
        now += 0.016;
        OS_Input k_u = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_Z, OS_MOD_CTRL);
        OS_Input k_r = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_Y, OS_MOD_CTRL);
        for (i32 i = 0; i < BG_WARM_RUNS + BG_TIMED_RUNS; ++i) {
            u64 t0 = os_now_ns();
            bg_render_present(app, &k_u, &cv, now);
            now += 0.016;
            bg_render_present(app, &k_r, &cv, now);
            u64 t1 = os_now_ns();
            now += 0.016;
            if (i >= BG_WARM_RUNS) samples[i - BG_WARM_RUNS] = (f64)(t1 - t0) * 1e-6;
        }
        bg_record(&results[bi++], "cmd_undo_redo_10k", samples, t_sol, 55.0, 45.0, 1);
        bg_free_app(app);
    }

    /* 8. cmd_scroll_wheel_10k */
    bg_bench_simple(&results[bi++], "cmd_scroll_wheel_10k", "scroll.c", SYN_LANG_C, 0,
                    c_10k, 1000, 0, &k_sc, 0, 1, t_sol, 30.0, 25.0);

    /* 9. cmd_tab_switch */
    {
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        f64 now = 600.0;
        bg_setup_tab(app, 0, "tab_a.c", SYN_LANG_C, 0, c_10k, 2000);
        i32 t2 = note_app_new_scratch_tab(app, 1);
        bg_setup_tab(app, t2, "tab_b.c", SYN_LANG_C, 0, c_10k, 6000);
        OS_Input k_sw = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_TAB, OS_MOD_CTRL);
        (void)bg_time_loop(app, &cv, &k_sw, &now, 0, samples);
        bg_record(&results[bi++], "cmd_tab_switch", samples, t_sol, 30.0, 25.0, 1);
        bg_free_app(app);
    }

    /* 10. cmd_find_5mb */
    {
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        f64 now = 700.0;
        char err[ERR_CAP];
        (void)doc_open_file(&app->tabs[0].doc, path_5mb, err, ERR_CAP);
        app->tabs[0].lang = SYN_LANG_C;
        app->tabs[0].is_scratch = 0;
        cstr_copy_cstr(app->tabs[0].display_title, (isize)sizeof(app->tabs[0].display_title), "bench_5mb.c");
        textbox_set(&app->find_box, STR("compute_checksum"));
        OS_Input k_f = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_F, OS_MOD_CTRL);
        b32 found_any = 0;
        for (i32 i = 0; i < BG_WARM_RUNS + BG_TIMED_RUNS; ++i) {
            app->find_open = 0;
            app->focus = FOCUS_EDITOR;
            app->find_query_hash = 0;
            app->find_count_gen = 0;
            u64 t0 = os_now_ns();
            bg_render_present(app, &k_f, &cv, now);
            u64 t1 = os_now_ns();
            now += 0.016;
            if (app->find_match_count > 0) found_any = 1;
            if (i >= BG_WARM_RUNS) samples[i - BG_WARM_RUNS] = (f64)(t1 - t0) * 1e-6;
        }
        struct timespec ts = {0, BG_WAIT_STEP_NS};
        for (i32 w = 0; !found_any && w < BG_ASYNC_WAIT_MS; ++w) {
            (void)note_async_find_poll(app);
            if (app->find_match_count > 0) {
                found_any = 1;
                break;
            }
            nanosleep(&ts, 0);
        }
        bg_record(&results[bi++], "cmd_find_5mb", samples, t_sol, 120.0, 100.0, found_any);
        bg_free_app(app);
    }

    /* 11. open_5mb_jump_eof */
    {
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        f64 now = 800.0;
        char err[ERR_CAP];
        OS_Input k_eof = bg_key_input(BG_WIN_W, BG_WIN_H, OS_KEY_END, OS_MOD_CTRL);
        b32 eof_ok = 1;
        for (i32 i = 0; i < BG_WARM_RUNS + BG_TIMED_RUNS; ++i) {
            doc_free(&app->tabs[0].doc);
            doc_init(&app->tabs[0].doc);
            app->tabs[0].top_line = 0;
            app->tabs[0].scroll_x = 0;
            app->fast_paint.valid = 0;
            u64 t0 = os_now_ns();
            b32 opened = doc_open_file(&app->tabs[0].doc, path_5mb, err, ERR_CAP);
            app->tabs[0].lang = SYN_LANG_C;
            bg_render_present(app, &k_eof, &cv, now);
            u64 t1 = os_now_ns();
            now += 0.016;
            if (i >= BG_WARM_RUNS) {
                samples[i - BG_WARM_RUNS] = (f64)(t1 - t0) * 1e-6;
                if (!opened || app->tabs[0].doc.cursor != app->tabs[0].doc.total_bytes ||
                    app->tabs[0].doc.total_bytes < BG_FIVE_MB_TARGET) {
                    eof_ok = 0;
                }
            }
        }
        bg_record(&results[bi++], "open_5mb_jump_eof", samples, t_sol, 50.0, 35.0, eof_ok);
        bg_free_app(app);
    }

    /* 12. startup_headless_ttu */
    {
        g_win_w = BG_TTU_W;
        g_win_h = BG_TTU_H;
        OS_Input inp = bg_base_input(BG_TTU_W, BG_TTU_H);
        f64 now = 900.0;
        for (i32 i = 0; i < BG_WARM_RUNS + BG_TIMED_RUNS; ++i) {
            u64 t0 = os_now_ns();
            NoteApp *a = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
            note_app_init_opts(a, 0, 1);
            SwCanvas cv = {0};
            canvas_init(&cv, g_live_fb, BG_TTU_W, BG_TTU_H);
            cv.img_cache = a->img_scale_cache;
            bg_render_present(a, &inp, &cv, now);
            u64 t1 = os_now_ns();
            bg_free_app(a);
            now += 0.016;
            if (i >= BG_WARM_RUNS) samples[i - BG_WARM_RUNS] = (f64)(t1 - t0) * 1e-6;
        }
        g_win_w = BG_WIN_W;
        g_win_h = BG_WIN_H;
        bg_record(&results[bi++], "startup_headless_ttu", samples, t_sol, 30.0, 20.0, 1);
    }

    bg_run_layer_b_ext(t_sol, results, &bi);
}

/* ---- Baseline Save / Compare & Optional Live TTU ---- */

static b32 bg_save_baseline(const char *path, f64 t_sol, const BenchResult *res, i32 count) {
    FILE *fp = fopen(path, "w");
    if (!fp) {
        fprintf(stderr, "ERR cannot write baseline '%s'\n", path);
        return 0;
    }
    fprintf(fp, "# NoteDesk bench_gate baseline (1920x1080, T_sol=%.3f ms)\n", t_sol);
    for (i32 i = 0; i < count; ++i) {
        fprintf(fp, "%s = %.4f %.4f\n", res[i].name, res[i].p50_ms, res[i].sol_ratio);
    }
    fclose(fp);
    printf("[BASELINE] Saved %d entries to %s\n", count, path);
    return 1;
}

static i32 bg_compare_baseline(const char *path, const BenchResult *res, i32 count) {
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, MB(1), &data, &len) || !data) {
        fprintf(stderr, "ERR cannot read baseline '%s'\n", path);
        return 1;
    }
    i32 regressions = 0;
    i32 matched = 0;
    Str rem = str_make(data, len);
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str line = str_trim(ln.head);
        if (line.len <= 0 || line.data[0] == '#') continue;
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        Str key = str_trim(kv.head);
        Cut parts = str_cut(str_trim(kv.tail), ' ');
        f64 base_ms = 0.0;
        f64 base_ratio = 0.0;
        if (!parts.ok || !str_parse_f64(str_trim(parts.head), &base_ms) ||
            !str_parse_f64(str_trim(parts.tail), &base_ratio)) {
            continue;
        }
        for (i32 i = 0; i < count; ++i) {
            if (!str_eq(key, str_from_cstr(res[i].name))) continue;
            matched++;
            f64 delta_ms = res[i].p50_ms - base_ms;
            if (res[i].sol_ratio > base_ratio * 1.25 && delta_ms > 0.05) {
                printf("  [COMPARE] %-22s REGRESS p50=%.3fms (base %.3fms, %+.3fms) ratio=%.2fx (base %.2fx)\n",
                       res[i].name, res[i].p50_ms, base_ms, delta_ms, res[i].sol_ratio, base_ratio);
                regressions++;
            }
            break;
        }
    }
    os_mem_free(data);
    printf("[COMPARE] Checked %d/%d baseline entries: %d regressions\n", matched, count, regressions);
    return regressions;
}

static i32 bg_run_live_ttu(const char *tmp_root) {
    const char *disp = getenv("DISPLAY");
    if (!disp || !disp[0] || access("./bin/notedesk", X_OK) != 0) {
        printf("[LIVE] skipped (%s)\n",
               (!disp || !disp[0]) ? "DISPLAY not set" : "./bin/notedesk not found");
        return 0;
    }
    f64 runs[BG_LIVE_RUNS];
    for (i32 r = 0; r < BG_LIVE_RUNS; ++r) {
        char out_path[PATH_CAP];
        char arg_buf[PATH_CAP + 32];
        cstr_fmt(out_path, (isize)sizeof(out_path), "%s/live_ttu_%d.txt", tmp_root, r);
        cstr_fmt(arg_buf, (isize)sizeof(arg_buf), "--bench-startup=%s", out_path);
        (void)unlink(out_path);
        pid_t pid = fork();
        if (pid == 0) {
            char *argv_exec[3] = { "./bin/notedesk", arg_buf, 0 };
            execv("./bin/notedesk", argv_exec);
            _exit(127);
        }
        if (pid < 0) return 1;
        i32 status = 0;
        (void)waitpid(pid, &status, 0);
        u8 *raw = 0;
        isize rlen = 0;
        if (!os_fs_read_file(out_path, 4096, &raw, &rlen) || !raw) return 1;
        Str txt = str_make(raw, rlen);
        isize pos = str_find(txt, STR("total="));
        f64 ms = -1.0;
        if (pos >= 0) {
            Cut tok = str_cut(str_slice(txt, pos + 6, txt.len), ' ');
            (void)str_parse_f64(str_trim(tok.head), &ms);
        }
        os_mem_free(raw);
        if (ms < 0.0) return 1;
        runs[r] = ms;
    }
    bg_sort_f64(runs, BG_LIVE_RUNS);
    f64 med = runs[BG_LIVE_RUNS / 2];
    b32 ok = (med <= (f64)BG_LIVE_MAX_MS) ? 1 : 0;
    printf("[LIVE] ./bin/notedesk TTU runs: %.2f, %.2f, %.2f ms -> median=%.2f ms (limit %d ms) %s\n",
           runs[0], runs[1], runs[2], med, BG_LIVE_MAX_MS, ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    BenchCliArgs cli;
    if (!bgr_parse_cli(argc, argv, &cli)) return 2;
    if (cli.show_help) {
        printf("Usage: %s [--save-baseline <p>] [--compare <p>] [--live] [--ram] [--ram-only] [--save-ram <p>] [--compare-ram <p>]\n", argv[0]);
        return 0;
    }
    const char *save_path = cli.save_path;
    const char *cmp_path = cli.cmp_path;
    const char *save_ram = cli.save_ram;
    const char *cmp_ram = cli.cmp_ram;
    b32 run_live = cli.run_live;
    b32 run_ram = cli.run_ram;
    b32 ram_only = cli.ram_only;

    char tmp_root[128];
    char cfg_dir[160];
    char cache_dir[160];
    char file_dir[160];
    char path_5mb[200];
    cstr_fmt(tmp_root, (isize)sizeof(tmp_root), "/tmp/notedesk_bench_%d", (i32)getpid());
    cstr_fmt(cfg_dir, (isize)sizeof(cfg_dir), "%s/cfg", tmp_root);
    cstr_fmt(cache_dir, (isize)sizeof(cache_dir), "%s/cache", tmp_root);
    cstr_fmt(file_dir, (isize)sizeof(file_dir), "%s/files", tmp_root);
    cstr_fmt(path_5mb, (isize)sizeof(path_5mb), "%s/bench_5mb.c", file_dir);
    os_fs_mkdir_p(cfg_dir);
    os_fs_mkdir_p(cache_dir);
    os_fs_mkdir_p(file_dir);
    setenv("XDG_CONFIG_HOME", cfg_dir, 1);
    setenv("XDG_CACHE_HOME", cache_dir, 1);

    char exe_dir[PATH_CAP];
    exe_dir[0] = 0;
    os_get_app_dir(OS_DIR_EXE, "notedesk", exe_dir, (isize)sizeof(exe_dir));
    os_font_init(exe_dir);
    (void)os_font_set_mono_family(NOTE_DEFAULT_EDITOR_FONT);
    (void)os_font_set_code_family(NOTE_DEFAULT_EDITOR_FONT);
    os_font_set_render_mode(OS_FONT_RENDER_AUTO);

    usize fb_px = (usize)BG_WIN_W * (usize)BG_WIN_H;
    g_live_fb = (u32 *)os_mem_calloc(fb_px, sizeof(u32));
    g_present_buf = (u32 *)os_mem_calloc(fb_px, sizeof(u32));
    g_ref_fb = (u32 *)os_mem_calloc(fb_px, sizeof(u32));
    isize c_len = 0;
    isize md_len = 0;
    char *c_buf = bg_build_c_buf(BG_C_LINES, 0, 20, 1, &c_len);
    char *md_buf = bg_build_md_text(&md_len);
    b32 wrote_5mb = bg_write_5mb_file(path_5mb);
    if (!g_live_fb || !g_present_buf || !g_ref_fb || !c_buf || !md_buf || !wrote_5mb) {
        fprintf(stderr, "ERR failed to initialize benchmark buffers/fixtures\n");
        bg_rm_rf(tmp_root);
        return 1;
    }

    i32 total_fails = 0;
    if (!ram_only) {
        total_fails += bg_run_layer_a(str_make(c_buf, c_len), str_make(md_buf, md_len));

        f64 t_sol = 1.0;
        BenchResult results[BG_BENCH_COUNT];
        mem_zero(results, sizeof(results));
        bg_run_layer_b(str_make(c_buf, c_len), str_make(md_buf, md_len), path_5mb, &t_sol, results);

        printf("\n=== Layer B: Hardware-Normalized Timing Matrix (T_sol = %.3f ms, N = %d) ===\n",
               t_sol, BG_TIMED_RUNS);
        printf("%-22s | %7s | %7s | %7s | %7s | %16s | %s\n",
               "name", "P50 ms", "P95 ms", "Max ms", "T/T_sol", "limit", "status");
        printf("-----------------------+---------+---------+---------+---------+------------------+-------\n");
        for (i32 i = 0; i < BG_BENCH_COUNT; ++i) {
            const BenchResult *r = &results[i];
            char lim[32];
            cstr_fmt(lim, (isize)sizeof(lim), "<=%.1fms/%.1fx", r->hard_ms, r->max_ratio);
            printf("%-22s | %7.3f | %7.3f | %7.3f | %6.2fx | %16s | %s\n",
                   r->name, r->p50_ms, r->p95_ms, r->max_ms, r->sol_ratio, lim,
                   r->passed ? "PASS" : "FAIL");
            if (!r->passed) total_fails++;
        }

        if (save_path && !bg_save_baseline(save_path, t_sol, results, BG_BENCH_COUNT)) total_fails++;
        if (cmp_path) total_fails += bg_compare_baseline(cmp_path, results, BG_BENCH_COUNT);
        if (run_live) total_fails += bg_run_live_ttu(tmp_root);
    }
    if (run_ram) total_fails += bg_run_ram_sweeps(tmp_root, file_dir, path_5mb, run_live, save_ram, cmp_ram);

    printf("\nBENCH_GATE_SUMMARY failures=%d status=%s\n",
           total_fails, total_fails == 0 ? "PASS" : "FAIL");

    os_mem_free(c_buf);
    os_mem_free(md_buf);
    os_mem_free(g_live_fb);
    os_mem_free(g_present_buf);
    os_mem_free(g_ref_fb);
    os_font_shutdown();
    os_scratch_release();
    bg_rm_rf(tmp_root);
    return total_fails == 0 ? 0 : 1;
}
