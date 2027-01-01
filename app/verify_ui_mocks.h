#pragma once

/*
 * app/verify_ui_mocks.h — Headless Window, Clipboard & Updater Stubs for app/verify_ui.c.
 * Real memory, filesystem, and bundled FreeType2 fonts come from
 * platform/os_linux_sys.c and platform/os_linux_font.c (zero X11 required).
 */

static b32                g_vui_custom_chrome = 1;
static b32                g_vui_maximized = 0;
static b32                g_vui_fullscreen = 0;
static b32                g_vui_should_close = 0;
static f32                g_vui_dpi_scale = 1.0f;
static OS_WindowPlacement g_vui_placement = {0};
static char               g_vui_clip[1024];

f32  os_detect_dpi_scale(void) { return g_vui_dpi_scale; }
void os_window_set_initial_placement(const OS_WindowPlacement *p) { if (p) g_vui_placement = *p; }
b32  os_window_get_placement(OS_WindowPlacement *out) {
    if (out) *out = g_vui_placement;
    return 0;
}
void os_window_set_custom_chrome(b32 enabled) { g_vui_custom_chrome = enabled ? 1 : 0; }
b32  os_window_has_custom_chrome(void) { return g_vui_custom_chrome; }
void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) { (void)(x + y + w + h); }
void os_window_set_ime_spot(i32 x, i32 y, i32 w, i32 h) { (void)(x + y + w + h); }
void os_window_ime_commit(void) {}
void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) { (void)(is_dark + (i32)border_rgb); }
void os_window_set_bg_color(u32 bg_rgb) { (void)bg_rgb; }
void os_window_set_resize_cb(void (*cb)(void *ctx), void *ctx) {
    (void)cb;
    (void)ctx;
}
void os_window_minimize(void) {}
void os_window_toggle_maximize(void) { g_vui_maximized = !g_vui_maximized; }
b32  os_window_is_maximized(void) { return g_vui_maximized && !g_vui_fullscreen; }
b32  os_window_init(i32 w, i32 h, const char *title) {
    (void)(w + h);
    (void)title;
    return 1;
}
void os_window_shutdown(void) {}
b32  os_window_should_close(void) { return g_vui_should_close; }
void os_window_request_quit(void) { g_vui_should_close = 1; }
void os_window_toggle_fullscreen(void) { g_vui_fullscreen = !g_vui_fullscreen; }
b32  os_window_is_fullscreen(void) { return g_vui_fullscreen; }
void os_window_poll(OS_Input *inp) { (void)inp; }
void os_window_wait_event(i32 timeout_ms) { (void)timeout_ms; }
void os_window_set_extra_wait_fd(i32 fd) { (void)fd; }
void os_window_set_extra_wait_fd_ex(i32 fd, b32 want_write) { (void)(fd + want_write); }
void os_window_set_extra_wait_handle(void *handle) { (void)handle; }
f32  os_window_refresh_hz(void) { return 60.0f; }
b32  os_window_wait_vsync(void) { return 0; }
void os_window_prewarm(void) {}
b32  os_window_fb_preserved(void) { return 0; }
void os_window_present(void) {}
void os_window_present_rects(const OS_Rect *rects, isize count) {
    (void)rects;
    (void)count;
}
void os_set_window_title(const char *title) { (void)title; }
void os_set_window_icon(const OS_IconImage *icons, isize count) {
    (void)icons;
    (void)count;
}
void os_set_cursor(OS_Cursor cursor) { (void)cursor; }
void os_wake_event_loop(void) {}
void os_window_set_start_hidden(b32 hidden) { (void)hidden; }
void os_window_show(void) {}
void os_window_hide(void) {}
void os_window_focus(void) {}
void os_window_set_pos(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
}
b32  os_window_get_screen_rect(i32 *out_x, i32 *out_y, i32 *out_w, i32 *out_h) {
    if (out_x) *out_x = 0;
    if (out_y) *out_y = 0;
    if (out_w) *out_w = 1280;
    if (out_h) *out_h = 720;
    return 1;
}
b32  os_cursor_screen_pos(i32 *out_x, i32 *out_y) {
    if (out_x) *out_x = 0;
    if (out_y) *out_y = 0;
    return 1;
}
u32  os_window_other_pid_at_screen_pos(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
    return 0u;
}
b32  os_drag_preview_show(i32 screen_x, i32 screen_y, i32 w, i32 h, const u32 *bgra_pixels) {
    (void)screen_x;
    (void)screen_y;
    (void)w;
    (void)h;
    (void)bgra_pixels;
    return 1;
}
void os_drag_preview_move(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
}
void os_drag_preview_hide(void) {}
b32  os_window_begin_drag_text(Str utf8_text) { return utf8_text.len > 0 ? 1 : 0; }
b32  os_window_begin_drag_file(const char *abs_path) { return (abs_path && abs_path[0]) ? 1 : 0; }

u32 *os_window_pixels(i32 *out_w, i32 *out_h) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    return 0;
}

u64 os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    if (out_buf_count) *out_buf_count = 1;
    if (out_w) *out_w = 1280;
    if (out_h) *out_h = 720;
    return 1280u * 720u * 4u;
}

isize os_window_take_dropped_files(Arena *a, Str *out_paths, isize max_paths) {
    (void)a;
    (void)out_paths;
    (void)max_paths;
    return 0;
}

Str os_window_take_dropped_text(Arena *a) {
    (void)a;
    return STR_EMPTY;
}

b32 os_encode_png(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    if (!pixels || w <= 0 || h <= 0 || !out_data || !out_len) return 0;
    Str sig = STR("\x89PNG\r\n\x1A\n");
    u8 *p = (u8 *)os_mem_alloc((usize)sig.len);
    if (!p) return 0;
    mem_copy(p, sig.data, (usize)sig.len);
    *out_data = p;
    *out_len = sig.len;
    return 1;
}

void os_clipboard_set(Str text) { cstr_copy(g_vui_clip, (isize)sizeof(g_vui_clip), text); }
Str  os_clipboard_get(Arena *s) { return g_vui_clip[0] ? str_clone(s, str_from_cstr(g_vui_clip)) : STR_EMPTY; }

void os_clipboard_set_media(u8 *png, isize png_len, u8 *bmp, isize bmp_len,
                            u8 *orig, isize orig_len, OS_MediaMime orig_mime) {
    (void)png;
    (void)png_len;
    (void)bmp;
    (void)bmp_len;
    (void)orig;
    (void)orig_len;
    (void)orig_mime;
}

/* ---- Background Job & Updater Mocks ---- */

void note_jobs_init(void) {}
void note_jobs_shutdown(void) {}
b32  note_jobs_take_wakeup(void) { return 0; }
void note_updater_set_check_opts(const char *fb, const char *pk, const char *cd) {
    (void)fb;
    (void)pk;
    (void)cd;
}
void note_updater_check_async(const char *url) { (void)url; }
void note_updater_download_async(const char *u, const char *sha, i64 sz, const char *cd) {
    (void)u;
    (void)sha;
    (void)sz;
    (void)cd;
}
b32  note_updater_poll(UpdaterInfo *out_info) {
    (void)out_info;
    return 0;
}
b32  note_jobs_open_dialog_async(const char *initial_dir) {
    (void)initial_dir;
    return 0;
}
b32  note_jobs_save_dialog_async(i32 ti, const char *id, const char *dn) {
    (void)ti;
    (void)id;
    (void)dn;
    return 0;
}
void note_jobs_list_fonts_async(void) {}
b32  note_jobs_poll_fonts(OS_FontFamily *f, isize cap, isize *cnt) {
    (void)f;
    (void)cap;
    (void)cnt;
    return 0;
}
void note_jobs_prune_undo_async(const char *cache_dir) { (void)cache_dir; }
b32  note_jobs_save_undo_async(const NoteDoc *d, const char *path) {
    (void)d;
    (void)path;
    return 0;
}
b32  note_jobs_undo_save_busy(void) { return 0; }
void note_jobs_wait_undo_save(void) {}
b32  note_jobs_write_file_async(const char *path, const u8 *data, isize len, b32 fast_atomic) {
    (void)fast_atomic;
    return os_fs_write_file_atomic(path, data, len);
}
void note_jobs_prune_scratches_async(const char *sd, const char *const *kp, isize kc) {
    (void)sd;
    (void)kp;
    (void)kc;
}
b32  note_jobs_decode_img_async(const char *p, i32 mw, i32 mh, u64 req) {
    (void)p;
    (void)(mw + mh);
    (void)req;
    return 0;
}
void note_jobs_flush_io(void) {}

void note_updater_get_check_opts(char *out_fallback, isize fb_cap, char *out_pubkey, isize pk_cap,
                                 char *out_cache_dir, isize cd_cap) {
    if (out_fallback && fb_cap > 0) out_fallback[0] = 0;
    if (out_pubkey && pk_cap > 0) out_pubkey[0] = 0;
    if (out_cache_dir && cd_cap > 0) out_cache_dir[0] = 0;
}

b32 note_jobs_poll_dialog(b32 *out_is_save, i32 *out_tab_idx, b32 *out_accepted,
                          char *out_path, isize out_cap) {
    (void)out_is_save;
    (void)out_tab_idx;
    (void)out_accepted;
    (void)out_path;
    (void)out_cap;
    return 0;
}

b32 note_jobs_poll_img(u64 *out_req_id, b32 *out_ok, OS_DecodedImage *out_img,
                       i64 *out_mtime, i64 *out_fsize) {
    (void)out_req_id;
    (void)out_ok;
    (void)out_img;
    (void)out_mtime;
    (void)out_fsize;
    return 0;
}

b32 os_decode_image(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!data || len < 8 || !out) return 0;
    mem_zero(out, sizeof(*out));
    if (data[0] != 0x89u || data[1] != 'P' || data[2] != 'N' || data[3] != 'G') return 0;
    i32 w = i32_min(max_w > 0 ? max_w : 160, 160);
    i32 h = i32_min(max_h > 0 ? max_h : 96, 96);
    u32 *px = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
    if (!px) return 0;
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            u8 r = (u8)(40 + (x * 160) / w);
            u8 g = (u8)(80 + (y * 120) / h);
            px[y * w + x] = 0xFF000000u | ((u32)r << 16) | ((u32)g << 8) | 180u;
        }
    }
    out->pixels = px;
    out->w = w;
    out->h = h;
    return 1;
}

void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    if (img->pixels) os_mem_free(img->pixels);
    mem_zero(img, sizeof(*img));
}
