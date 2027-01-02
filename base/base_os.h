#pragma once

/*
 * Generic Cross-Platform OS Boundary (Zero app-domain types, Zero OS headers).
 * Drop-in contract implemented by platform/os_linux_*.c and platform/os_win32_*.c.
 */

#include "base_str.h"

/* ---- Key & Input Types ---- */

typedef u32 OS_Key;
enum {
    OS_KEY_NONE = 0,
    OS_KEY_BACKSPACE,
    OS_KEY_DELETE,
    OS_KEY_RETURN,
    OS_KEY_ESCAPE,
    OS_KEY_TAB,
    OS_KEY_SPACE,
    OS_KEY_LEFT,
    OS_KEY_RIGHT,
    OS_KEY_UP,
    OS_KEY_DOWN,
    OS_KEY_HOME,
    OS_KEY_END,
    OS_KEY_PAGE_UP,
    OS_KEY_PAGE_DOWN,
    OS_KEY_F1,
    OS_KEY_F2,
    OS_KEY_F3,
    OS_KEY_F5,
    OS_KEY_F7,
    OS_KEY_F10,
    OS_KEY_F11,
    OS_KEY_F12,
    OS_KEY_PLUS,
    OS_KEY_MINUS,
    OS_KEY_ZERO,
    OS_KEY_1,
    OS_KEY_2,
    OS_KEY_3,
    OS_KEY_4,
    OS_KEY_5,
    OS_KEY_6,
    OS_KEY_7,
    OS_KEY_8,
    OS_KEY_9,
    OS_KEY_SLASH,
    OS_KEY_BACKSLASH,
    OS_KEY_COMMA,
    OS_KEY_PERIOD,
    OS_KEY_LBRACKET,
    OS_KEY_RBRACKET,
    OS_KEY_A,
    OS_KEY_B,
    OS_KEY_C,
    OS_KEY_D,
    OS_KEY_E,
    OS_KEY_F,
    OS_KEY_G,
    OS_KEY_H,
    OS_KEY_I,
    OS_KEY_J,
    OS_KEY_K,
    OS_KEY_L,
    OS_KEY_M,
    OS_KEY_N,
    OS_KEY_O,
    OS_KEY_P,
    OS_KEY_Q,
    OS_KEY_R,
    OS_KEY_S,
    OS_KEY_T,
    OS_KEY_U,
    OS_KEY_V,
    OS_KEY_W,
    OS_KEY_X,
    OS_KEY_Y,
    OS_KEY_Z,
    OS_KEY_BACK_NAV,
    OS_KEY_FWD_NAV,
};

typedef u32 OS_Mod;
enum {
    OS_MOD_SHIFT = 1u << 0,
    OS_MOD_CTRL  = 1u << 1,
    OS_MOD_ALT   = 1u << 2,
};

typedef u32 OS_Cursor;
enum {
    OS_CURSOR_ARROW = 0,
    OS_CURSOR_HAND,
    OS_CURSOR_IBEAM,
    OS_CURSOR_NS,
    OS_CURSOR_EW,
    OS_CURSOR_SCROLL_UP,
    OS_CURSOR_SCROLL_DOWN,
};

typedef u32 OS_MouseBtn;
enum {
    OS_MBTN_LEFT   = 0,
    OS_MBTN_MIDDLE = 1,
    OS_MBTN_RIGHT  = 2,
    OS_MBTN_BACK   = 3,
    OS_MBTN_FWD    = 4,
    OS_MBTN_COUNT  = 5,
};

typedef struct {
    OS_Key key;
    u32    mods;
    b32    is_repeat;
} OS_KeyEvent;

enum {
    OS_INPUT_KEY_CAP   = 32,
    OS_INPUT_TEXT_CAP  = 128,
    OS_IME_TEXT_CAP    = 256,
    OS_ASCII_GLYPH_CAP = 96,
    OS_DIR_NAME_CAP    = 256,
};

typedef struct {
    i32 mouse_x;
    i32 mouse_y;
    i32 win_w;
    i32 win_h;
    b32 mouse_in_window;
    b32 focused;
    b32 visible;
    b32 minimized;
    b32 exposed;
    f32 refresh_hz;

    b32 btn_down[OS_MBTN_COUNT];
    b32 btn_pressed[OS_MBTN_COUNT];
    b32 btn_released[OS_MBTN_COUNT];
    u32 mods;

    f32 scroll_x;
    f32 scroll_y;
    b32 scroll_is_smooth;

    OS_KeyEvent keys[OS_INPUT_KEY_CAP];
    isize       key_count;

    u8    text_utf8[OS_INPUT_TEXT_CAP];
    isize text_len;

    u8    ime_preedit[OS_IME_TEXT_CAP];
    isize ime_len;
    isize ime_cursor;
    isize ime_target_start;
    isize ime_target_end;
    b32   ime_active;
    b32   ime_changed;

    b32   drag_hovering;
    b32   has_dropped_files;
    b32   has_dropped_text;
} OS_Input;

/* ---- Font & Glyph Atlas Interface ---- */

typedef u32 OS_FontStyle;
enum {
    OS_FONT_REGULAR     = 0,
    OS_FONT_BOLD        = 1,
    OS_FONT_MONO        = 2,
    OS_FONT_CODE        = 3,
    OS_FONT_ITALIC      = 4,
    OS_FONT_BOLD_ITALIC = 5,
    OS_FONT_COUNT       = 6,
    OS_FONT_NAME_CAP    = 64,
};

typedef struct {
    char name[OS_FONT_NAME_CAP];
} OS_FontFamily;

typedef u32 OS_FontRenderMode;
enum {
    OS_FONT_RENDER_AUTO      = 0,
    OS_FONT_RENDER_RGB       = 1,
    OS_FONT_RENDER_BGR       = 2,
    OS_FONT_RENDER_GRAYSCALE = 3,
    OS_FONT_RENDER_COUNT     = 4,
};

typedef u32 OS_ScreenReason;
enum {
    OS_SCREEN_REASON_DEFAULT  = 0,
    OS_SCREEN_REASON_OS_PREF  = 1,
    OS_SCREEN_REASON_HIDPI    = 2,
    OS_SCREEN_REASON_OLED     = 3,
    OS_SCREEN_REASON_ROTATED  = 4,
    OS_SCREEN_REASON_VERTICAL = 5,
    OS_SCREEN_REASON_FLAT     = 6,
};

typedef struct {
    OS_FontRenderMode detected_mode; /* Resolved mode: RGB, BGR, or GRAYSCALE */
    OS_ScreenReason   reason;
    i32               ppi;           /* Physical PPI from EDID if known, else 0 */
    b32               is_oled;
    b32               is_rotated;
} OS_ScreenFontInfo;

typedef u8 OS_GlyphFormat;
enum {
    OS_GLYPH_GRAY      = 0, /* 1 byte/px linear coverage (stride = w) */
    OS_GLYPH_SUBPX_RGB = 1, /* 3 bytes/px physical left->right [R,G,B] linear coverage (stride = w * 3) */
    OS_GLYPH_SUBPX_BGR = 2, /* 3 bytes/px physical left->right [B,G,R] linear coverage (stride = w * 3) */
};

enum {
    OS_FONT_SUBPX_PHASES = 4,  /* 0.00, 0.25, 0.50, 0.75 px horizontal phases */
    OS_FONT_ADV_SHIFT    = 6,  /* 26.6 fixed-point (1 px = 64) */
    OS_FONT_ADV_UNIT     = 64,
    OS_FONT_ADV_HALF     = 32,
    OS_FONT_PHASE_SHIFT  = 4,  /* 1/4 px = 16 in 26.6 */
    OS_FONT_PHASE_HALF   = 8,  /* 1/8 px rounding bias for nearest phase */
    OS_FONT_PHASE_MASK   = 3,
    OS_FONT_SUBPX_CH     = 3,
};

typedef struct {
    const u8 *alpha;    // linear coverage: 1 B/px (GRAY) or 3 B/px [R,G,B] (SUBPX_RGB)
    i32       w;        // width in whole pixels
    i32       h;        // height in pixels
    i32       left;     // horizontal bearing in pixels
    i32       top;      // vertical bearing in pixels
    i32       advance;  // rounded integer advance (backward-compatible)
    i32       adv_26_6; // exact 26.6 fixed-point horizontal advance (1 px = 64)
    u8        format;   // OS_GLYPH_GRAY or OS_GLYPH_SUBPX_RGB
} OS_Glyph;

typedef struct {
    i32 ascent;
    i32 descent;
    i32 line_height;
} OS_FontMetrics;

typedef struct {
    OS_FontMetrics metrics;
    i16            ascii_adv[OS_ASCII_GLYPH_CAP];
    i16            ascii_adv_26_6[OS_ASCII_GLYPH_CAP];
    i16            ascii_kern_26_6[OS_ASCII_GLYPH_CAP][OS_ASCII_GLYPH_CAP];
    OS_Glyph       ascii_glyph[OS_ASCII_GLYPH_CAP];
    OS_Glyph       ascii_subpx[OS_FONT_SUBPX_PHASES][OS_ASCII_GLYPH_CAP];
    u8             ascii_subpx_ready[OS_FONT_SUBPX_PHASES][OS_ASCII_GLYPH_CAP];
} OS_FontPage;

/* ---- Decoded Images, Clipboard Media & Video Handles ---- */

typedef struct {
    u32  *pixels;      // frame_count * w * h (0xAARRGGBB)
    i32  *delays_ms;   // frame_count delays (non-null if animated)
    i32   w;
    i32   h;
    i32   frame_count;
} OS_DecodedImage;

typedef u32 OS_MediaMime;
enum {
    OS_MIME_NONE = 0,
    OS_MIME_PNG  = 1,
    OS_MIME_JPEG = 2,
    OS_MIME_GIF  = 3,
    OS_MIME_BMP  = 4,
};

typedef struct {
    u32 id;
} OS_VideoHandle;

typedef struct {
    const u32 *pixels;     // 0xAARRGGBB
    i32        w;
    i32        h;
    f64        pos_sec;
    f64        dur_sec;
    b32        has_audio;
    b32        playing;
    b32        ready;
    b32        failed;
    i32        http_status;
    i32        retry_after_sec;
} OS_VideoFrame;

/* ---- Filesystem & App Directories ---- */

typedef u32 OS_DirKind;
enum {
    OS_DIR_CONFIG    = 0,
    OS_DIR_CACHE     = 1,
    OS_DIR_DOWNLOADS = 2,
    OS_DIR_EXE       = 3,
};

typedef struct {
    char name[OS_DIR_NAME_CAP];
    i64  size;
    i64  mtime_sec;
    b32  is_dir;
    b32  is_symlink;
} OS_DirEntry;

/* ---- Threading Primitives (opaque handles) ---- */

typedef struct { void *h; } OS_Mutex;
typedef struct { void *h; } OS_Cond;
typedef struct { void *h; } OS_Thread;
typedef void (*OS_ThreadFn)(void *arg);

OS_Mutex  os_mutex_create(void);
void      os_mutex_destroy(OS_Mutex m);
void      os_mutex_lock(OS_Mutex m);
void      os_mutex_unlock(OS_Mutex m);

OS_Cond   os_cond_create(void);
void      os_cond_destroy(OS_Cond c);
void      os_cond_wait(OS_Cond c, OS_Mutex m);
void      os_cond_signal(OS_Cond c);
void      os_cond_broadcast(OS_Cond c);

OS_Thread os_thread_spawn(OS_ThreadFn fn, void *arg);
void      os_thread_join(OS_Thread t);

/* ---- Isolated Subprocess Pipe Primitive (for shared plugin guest host) ---- */

typedef struct {
    void *h_proc;
    void *h_in;
    void *h_out;
    i64   pid;
    b32   alive;
} OS_Subproc;

b32   os_subproc_spawn(const char *exe_path, const char *const *argv, OS_Subproc *out);
b32   os_subproc_spawn_ex(const char *exe_path, const char *const *argv,
                          const char *cwd, OS_Subproc *out);
b32   os_subproc_write_all(OS_Subproc *p, const u8 *data, isize len, i32 timeout_ms);
isize os_subproc_read_exact(OS_Subproc *p, u8 *dst, isize len, i32 timeout_ms);
isize os_subproc_read_avail(OS_Subproc *p, u8 *dst, isize cap, i32 timeout_ms);
void  os_subproc_close_stdin(OS_Subproc *p);
b32   os_subproc_is_alive(OS_Subproc *p, i32 *out_exit_code);
void  os_subproc_kill(OS_Subproc *p);

/* ---- System, Time, Files & Directories ---- */

f64   os_now_sec(void);
u64   os_now_ns(void);
i64   os_unix_time_sec(void);
i32   os_utc_offset_sec(void);
typedef struct {
    u64 rss_bytes;
    u64 private_bytes;
    u64 shared_bytes;
    u64 peak_rss_bytes;
    b32 has_split;
} OS_MemInfo;

f64   os_rss_mb(void);
b32   os_mem_info(OS_MemInfo *out);
void  os_mem_trim(void);
f32   os_detect_scroll_multiplier(void);
f32   os_detect_dpi_scale(void);
void  os_open_url(const char *url);
void  os_open_folder(const char *dir_path);
void  os_open_path(const char *path);
b32   os_query_default_app_name(const char *target, char *out_name, isize out_cap);
b32   os_get_home_dir(char *out, isize cap);
b32   os_dialog_open_file(const char *title, const char *initial_dir,
                          char *out_path, isize out_cap);
b32   os_dialog_save_file(const char *title, const char *initial_dir, const char *default_name,
                          char *out_path, isize out_cap);
void  os_get_app_dir(OS_DirKind kind, const char *app_name, char *out, isize cap);
b32   os_get_exe_path(char *out, isize cap);
b32   os_self_replace_and_restart(const char *staged_path);
b32   os_register_open_with(const char *app_name, const char *exe_path,
                            const char *const *exts, isize ext_count,
                            const u8 *icon_png, isize icon_png_len);
b32   os_register_default_apps(const char *app_name, const char *exe_path,
                               const char *const *exts, isize ext_count,
                               b32 add_context_menu,
                               const u8 *icon_png, isize icon_png_len);
void  os_open_default_apps_ui(void);
void  os_sync_shell_icons(const char *app_name, b32 force_notify);
b32   os_unregister_open_with(const char *app_name, const char *const *exts, isize ext_count);
b32   os_print_document(const char *title, const char *file_path, const char *pdf_path);
void  os_attach_parent_console(void);
u32   os_get_pid(void);
b32   os_pid_alive(u32 pid);
b32   os_fs_abs_path(const char *path, char *out, isize cap);
void  os_allow_focus_handoff(void);
b32   os_spawn_detached(const char *exe_path, const char *const *argv, isize argc);
b32   os_detect_ui_locale(char *out_code, isize out_cap);
b32   os_a11y_is_active(void);
void  os_a11y_publish(const void *ax_tree);
void  os_a11y_announce(Str text, b32 polite);

typedef struct {
    const u8 *data;
    i64       size;
    void     *h1;
    void     *h2;
    b32       mapped;
} OS_FileMap;

typedef struct {
    void *h;
    char  dst_path[PATH_CAP];
    char  tmp_path[PATH_CAP];
    b32   open;
    b32   failed;
} OS_FileWriter;

void  os_fs_mkdir_p(const char *path);
b32   os_fs_read_file(const char *path, isize max_bytes, u8 **out_data, isize *out_len);
b32   os_fs_write_file_atomic(const char *path, const u8 *data, isize len);
b32   os_fs_write_file_atomic_fast(const char *path, const u8 *data, isize len);
b32   os_fs_mmap_ro(const char *path, OS_FileMap *out);
void  os_fs_munmap(OS_FileMap *m);
void  os_fs_mmap_prefetch(const OS_FileMap *m, i64 offset, i64 len);
b32   os_fs_writer_open(OS_FileWriter *w, const char *dst_path);
b32   os_fs_writer_write(OS_FileWriter *w, const u8 *data, isize len);
b32   os_fs_writer_commit(OS_FileWriter *w);
void  os_fs_writer_abort(OS_FileWriter *w);

/* Multi-instance presence lock (kernel-released on exit or crash).
 * Returns 1 if this is the first active instance holding lock_path, 0 if another instance is alive. */
typedef struct {
    void *h;
    b32   held;
} OS_InstanceLock;

b32   os_instance_acquire(const char *lock_path, OS_InstanceLock *out_lock);
void  os_instance_release(OS_InstanceLock *lock);
b32   os_fs_remove(const char *path);
b32   os_fs_rename(const char *old_path, const char *new_path);
b32   os_fs_touch(const char *path);
i64   os_fs_mtime_sec(const char *path);
b32   os_fs_stat(const char *path, i64 *out_size, i64 *out_mtime, b32 *out_is_dir);
isize os_fs_list_dir(const char *dir, OS_DirEntry *out_entries, isize max_entries);
isize os_get_cli_args(Arena *a, Str *out_args, isize max_args);
isize os_stdio_read(u8 *dst, isize max_len);
b32   os_stdio_write(const u8 *src, isize len);

typedef struct {
    void *impl;
    char  endpoint[PATH_CAP];
    b32   active;
} OS_IpcServer;

b32   os_ipc_listen(OS_IpcServer *srv, const char *endpoint);
void  os_ipc_close(OS_IpcServer *srv);
isize os_ipc_poll_req(OS_IpcServer *srv, u8 *out_buf, isize cap);
b32   os_ipc_poll_req_view(OS_IpcServer *srv, const u8 **out_data, isize *out_len);
b32   os_ipc_reply(OS_IpcServer *srv, const u8 *data, isize len);
void  os_ipc_abort_client(OS_IpcServer *srv, const u8 *data, isize len);
b32   os_ipc_is_alive(const OS_IpcServer *srv);
i32   os_ipc_wait_fd(const OS_IpcServer *srv);
void *os_ipc_wait_handle(const OS_IpcServer *srv);
b32   os_ipc_want_write(const OS_IpcServer *srv);
b32   os_ipc_tick_tx(OS_IpcServer *srv, f64 now_sec);
b32   os_ipc_connect_send(const char *endpoint, const u8 *req, isize req_len,
                          u8 **out_resp, isize *out_resp_len);

enum {
    OS_IPC_LIT_MAX  = 16 * 1024 * 1024,
    OS_IPC_END_LEN  = 3,
    OS_IPC_DEC_BASE = 10,
    OS_IPC_Q_NONE   = 0,
    OS_IPC_Q_DBL    = 1,
    OS_IPC_Q_SINGLE = 2,
    OS_IPC_Q_RAW    = 3,
};

static inline b32 os_ipc_batch_complete(const u8 *buf, isize len) {
    if (!buf || len <= 0) return 0;
    isize pos = 0;
    while (pos < len) {
        while (pos < len && (buf[pos] == ';' || ascii_is_space(buf[pos]))) pos++;
        if (pos >= len) break;
        isize start = pos;
        i32 qmode = OS_IPC_Q_NONE;
        b32 at_tok = 1;
        while (pos < len) {
            u8 ch = buf[pos];
            if (qmode == OS_IPC_Q_DBL) {
                if (ch == '\\' && pos + 1 < len) {
                    pos += 2;
                    continue;
                }
                if (ch == '"') qmode = OS_IPC_Q_NONE;
                pos++;
                continue;
            }
            if (qmode == OS_IPC_Q_SINGLE) {
                if (ch == '\'') {
                    if (pos + 1 < len && buf[pos + 1] == '\'') {
                        pos += 2;
                        continue;
                    }
                    qmode = OS_IPC_Q_NONE;
                }
                pos++;
                continue;
            }
            if (qmode == OS_IPC_Q_RAW) {
                if (ch == '"') qmode = OS_IPC_Q_NONE;
                pos++;
                continue;
            }
            if (at_tok && (ch == 'r' || ch == 'R') && pos + 1 < len && buf[pos + 1] == '"') {
                qmode = OS_IPC_Q_RAW;
                at_tok = 0;
                pos += 2;
                continue;
            }
            if (at_tok && ch == '\'') {
                qmode = OS_IPC_Q_SINGLE;
                at_tok = 0;
                pos++;
                continue;
            }
            if (ch == '"') {
                qmode = OS_IPC_Q_DBL;
                at_tok = 0;
                pos++;
                continue;
            }
            if (ch == ';' || ch == '\n' || ch == '\r') break;
            if (at_tok && ch == '@') {
                isize dp = pos + 1;
                i64 lit_n = 0;
                b32 ok_n = 1;
                while (dp < len && ascii_is_digit(buf[dp])) {
                    lit_n = lit_n * (i64)OS_IPC_DEC_BASE + (i64)(buf[dp] - '0');
                    if (lit_n > (i64)OS_IPC_LIT_MAX) ok_n = 0;
                    dp++;
                }
                if (dp > pos + 1 && ok_n) {
                    if (dp == len || (dp + 1 == len && buf[dp] == '\r')) return 0;
                    isize doff = IDX_NONE;
                    if (buf[dp] == '\n') doff = dp + 1;
                    else if (buf[dp] == '\r' && dp + 1 < len && buf[dp + 1] == '\n') doff = dp + 2;
                    if (doff >= 0) {
                        if ((i64)doff + lit_n > (i64)len) return 0;
                        pos = doff + (isize)lit_n;
                        at_tok = 0;
                        continue;
                    }
                }
            }
            at_tok = ascii_is_space(ch);
            pos++;
        }
        if (qmode != OS_IPC_Q_NONE) return 0;
        isize end = pos;
        while (end > start && (buf[end - 1] == ' ' || buf[end - 1] == '\t')) end--;
        if (end - start == (isize)OS_IPC_END_LEN &&
            (buf[start] == 'E' || buf[start] == 'e') &&
            (buf[start + 1] == 'N' || buf[start + 1] == 'n') &&
            (buf[start + 2] == 'D' || buf[start + 2] == 'd')) {
            return 1;
        }
        if (pos < len && (buf[pos] == ';' || buf[pos] == '\n' || buf[pos] == '\r')) pos++;
    }
    return 0;
}

/* ---- Windowing, Clipboard & Event Loop ---- */

typedef struct {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
    b32 has_pos;
    b32 maximized;
} OS_WindowPlacement;

void  os_window_set_initial_placement(const OS_WindowPlacement *placement);
b32   os_window_get_placement(OS_WindowPlacement *out);
void  os_window_set_custom_chrome(b32 enabled);
b32   os_window_has_custom_chrome(void);
void  os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h);
void  os_window_set_ime_spot(i32 x, i32 y, i32 w, i32 h);
void  os_window_ime_commit(void);
void  os_window_set_frame_theme(b32 is_dark, u32 border_rgb);
void  os_window_set_bg_color(u32 bg_rgb);
void  os_window_set_resize_cb(void (*cb)(void *ctx), void *ctx);
void  os_font_set_embedded_cjk(const u8 *data, usize len);
void  os_window_minimize(void);
void  os_window_set_start_hidden(b32 hidden);
void  os_window_show(void);
void  os_window_hide(void);
void  os_window_focus(void);
void  os_window_set_pos(i32 screen_x, i32 screen_y);
b32   os_window_get_screen_rect(i32 *out_x, i32 *out_y, i32 *out_w, i32 *out_h);
b32   os_cursor_screen_pos(i32 *out_x, i32 *out_y);
u32   os_window_other_pid_at_screen_pos(i32 screen_x, i32 screen_y);
b32   os_drag_preview_show(i32 screen_x, i32 screen_y, i32 w, i32 h, const u32 *bgra_pixels);
void  os_drag_preview_move(i32 screen_x, i32 screen_y);
void  os_drag_preview_hide(void);
void  os_window_toggle_maximize(void);
b32   os_window_is_maximized(void);
b32   os_window_init(i32 w, i32 h, const char *title);
void  os_window_shutdown(void);
void  os_fast_exit(i32 code);
b32   os_window_should_close(void);
void  os_window_request_quit(void);
void  os_window_toggle_fullscreen(void);
b32   os_window_is_fullscreen(void);
void  os_window_poll(OS_Input *inp);
/* timeout_ms: <0 = infinite 0-wakeup sleep, 0 = no wait, >0 = wait up to timeout_ms */
void  os_window_wait_event(i32 timeout_ms);
void  os_window_set_extra_wait_fd(i32 fd);
void  os_window_set_extra_wait_fd_ex(i32 fd, b32 want_write);
void  os_window_set_extra_wait_handle(void *handle);

static inline b32 os_rect_clamp_fb(i32 rx, i32 ry, i32 rw, i32 rh, i32 fb_w, i32 fb_h,
                                   i32 *ox, i32 *oy, i32 *ow, i32 *oh) {
    if (rw <= 0 || rh <= 0 || fb_w <= 0 || fb_h <= 0) return 0;
    i32 x0 = i32_max(0, rx);
    i32 y0 = i32_max(0, ry);
    i32 x1 = i32_min(fb_w, rx + rw);
    i32 y1 = i32_min(fb_h, ry + rh);
    if (x1 <= x0 || y1 <= y0) return 0;
    *ox = x0;
    *oy = y0;
    *ow = x1 - x0;
    *oh = y1 - y0;
    return 1;
}
f32   os_window_refresh_hz(void);
b32   os_window_wait_vsync(void);
u32  *os_window_pixels(i32 *out_w, i32 *out_h);
u64   os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h);
typedef struct {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
} OS_Rect;

void  os_window_prewarm(void);
b32   os_window_fb_preserved(void);
void  os_window_present(void);
void  os_window_present_rects(const OS_Rect *rects, isize count);
typedef struct {
    const u32 *argb; /* 0xAARRGGBB */
    i32        w;
    i32        h;
} OS_IconImage;

void  os_set_window_title(const char *title);
void  os_set_window_icon(const OS_IconImage *icons, isize count);
void  os_set_cursor(OS_Cursor cursor);
void  os_wake_event_loop(void);
isize os_window_take_dropped_files(Arena *a, Str *out_paths, isize max_paths);
Str   os_window_take_dropped_text(Arena *a);
b32   os_window_begin_drag_text(Str utf8_text);
b32   os_window_begin_drag_file(const char *abs_path);

/* ---- Configurable Platform Frame Loop (VSync + Visibility Pause + 0-Wakeup Idle) ---- */

typedef u32 OS_LoopMode;
enum {
    OS_LOOP_REACTIVE   = 0, /* Desktop default: VSync when animating, infinite sleep when idle */
    OS_LOOP_CONTINUOUS = 1, /* Games / real-time sims: render every VSync tick while active */
    OS_LOOP_UNCAPPED   = 2, /* Benchmarks / unlocked FPS: no VSync wait */
};

typedef u32 OS_BackgroundPolicy;
enum {
    OS_BG_PAUSE_HIDDEN    = 0, /* Visibility-based default: 0% CPU when minimized/occluded */
    OS_BG_PAUSE_UNFOCUSED = 1, /* Strict power saver: also pause animations when unfocused */
    OS_BG_ALWAYS_RUN      = 2, /* Games / live monitors: keep running in background */
};

typedef u32 OS_StepAction;
enum {
    OS_STEP_NONE       = 0, /* Idle or paused in background (do nothing) */
    OS_STEP_TIMER_ONLY = 1, /* Hidden/paused timer deadline fired (flush timers, skip render) */
    OS_STEP_RENDER     = 2, /* Render frame and call os_window_present() */
};

typedef struct {
    OS_LoopMode         mode;        /* 0 = OS_LOOP_REACTIVE */
    OS_BackgroundPolicy bg_policy;   /* 0 = OS_BG_PAUSE_HIDDEN (visibility-based) */
    f32                 target_hz;   /* 0 = auto-detect display refresh rate */
    b32                 no_vsync;    /* 0 = sync animated frames to display VSync */
    i32                 max_wait_ms; /* <=0 = infinite 0-wakeup sleep when idle */
} OS_LoopConfig;

typedef struct {
    b32 initialized;
    b32 dirty;
    b32 immediate;
    b32 animating;
    f64 last_present_t;
    i32 prev_mouse_x;
    i32 prev_mouse_y;
    i32 prev_win_w;
    i32 prev_win_h;
    b32 prev_mouse_in;
    b32 prev_focused;
    b32 prev_visible;
    b32 prev_drag_hover;
    u32 prev_mods;
    f32 accum_scroll_x;
    f32 accum_scroll_y;
    b32 accum_scroll_smooth;
} OS_Loop;

static inline b32 os_loop_is_paused(const OS_LoopConfig *cfg, const OS_Input *inp) {
    if (cfg->bg_policy == OS_BG_ALWAYS_RUN) return 0;
    if (!inp->visible || inp->minimized) return 1;
    if (cfg->bg_policy == OS_BG_PAUSE_UNFOCUSED && !inp->focused) return 1;
    return 0;
}

static const f32 OS_SCROLL_EPS      = 0.001f;
static const f32 OS_HZ_MIN_USER     = 10.0f;
static const f32 OS_HZ_MIN_AUTO     = 24.0f;
static const f32 OS_HZ_DEFAULT      = 60.0f;
static const f32 OS_HZ_MAX          = 480.0f;
static const f64 OS_SLEEP_MIN_SEC   = 0.0005;
static const f64 OS_MS_PER_SEC      = 1000.0;
static const f64 OS_MS_CEIL_BIAS    = 0.999;
static const f64 OS_PACE_FRAC       = 0.90;
static const f64 OS_ANIM_PACE_FRAC  = 0.97;

static inline b32 os_loop_input_changed(const OS_Loop *lp, const OS_Input *inp) {
    if (inp->exposed || inp->key_count > 0 || inp->text_len > 0 ||
        inp->ime_changed || inp->has_dropped_files || inp->has_dropped_text) return 1;
    if (f32_abs(inp->scroll_y) > OS_SCROLL_EPS || f32_abs(inp->scroll_x) > OS_SCROLL_EPS) return 1;
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        if (inp->btn_pressed[i] || inp->btn_released[i]) return 1;
    }
    if (inp->mouse_x != lp->prev_mouse_x || inp->mouse_y != lp->prev_mouse_y) return 1;
    if (inp->win_w != lp->prev_win_w || inp->win_h != lp->prev_win_h) return 1;
    if (inp->focused != lp->prev_focused || inp->mouse_in_window != lp->prev_mouse_in) return 1;
    if (inp->visible != lp->prev_visible || inp->drag_hovering != lp->prev_drag_hover ||
        inp->mods != lp->prev_mods) return 1;
    return 0;
}

static inline void os_loop_snap(OS_Loop *lp, const OS_Input *inp) {
    lp->prev_mouse_x  = inp->mouse_x;
    lp->prev_mouse_y  = inp->mouse_y;
    lp->prev_win_w    = inp->win_w;
    lp->prev_win_h    = inp->win_h;
    lp->prev_mouse_in = inp->mouse_in_window;
    lp->prev_focused  = inp->focused;
    lp->prev_visible    = inp->visible;
    lp->prev_drag_hover = inp->drag_hovering;
    lp->prev_mods       = inp->mods;
}

static inline f32 os_loop_effective_hz(const OS_LoopConfig *cfg, const OS_Input *inp) {
    if (cfg->target_hz > 1.0f) return f32_clamp(OS_HZ_MIN_USER, cfg->target_hz, OS_HZ_MAX);
    f32 hz = (inp->refresh_hz > 1.0f) ? inp->refresh_hz : os_window_refresh_hz();
    return f32_clamp(OS_HZ_MIN_AUTO, hz > 1.0f ? hz : OS_HZ_DEFAULT, OS_HZ_MAX);
}

static inline OS_StepAction os_loop_step(OS_Loop *lp, const OS_LoopConfig *cfg, OS_Input *inp,
                                         b32 external_wakeup, f64 next_timer_sec, f64 *out_now) {
    f32 hz = os_loop_effective_hz(cfg, inp);
    f64 frame_dt = 1.0 / (f64)hz;
    b32 paused = lp->initialized ? os_loop_is_paused(cfg, inp) : 0;
    b32 want_anim = !paused && (cfg->mode != OS_LOOP_REACTIVE || lp->animating);
    b32 want_imm = !paused && lp->immediate;
    b32 waited_vsync = 0;

    if (lp->initialized && (!external_wakeup || want_anim) && !want_imm && cfg->mode != OS_LOOP_UNCAPPED) {
        b32 timer_ready = (next_timer_sec > 0.0 && os_now_sec() >= next_timer_sec);
        if (want_anim || ((lp->dirty || timer_ready) && !paused)) {
            if (want_anim && !cfg->no_vsync && cfg->target_hz <= 0.0f) {
                waited_vsync = os_window_wait_vsync();
            } else if (!timer_ready) {
                f64 rem = (lp->last_present_t + frame_dt) - os_now_sec();
                if (rem > OS_SLEEP_MIN_SEC) {
                    os_window_wait_event((i32)(rem * OS_MS_PER_SEC + 0.5));
                }
            }
        } else {
            i32 wait_ms = (cfg->max_wait_ms > 0) ? cfg->max_wait_ms : IDX_NONE;
            if (next_timer_sec > 0.0) {
                f64 rem = next_timer_sec - os_now_sec();
                i32 rem_ms = (rem <= 0.0) ? 0 : (i32)(rem * OS_MS_PER_SEC + OS_MS_CEIL_BIAS);
                if (wait_ms < 0 || rem_ms < wait_ms) wait_ms = rem_ms;
            }
            if (wait_ms != 0) {
                os_window_wait_event(wait_ms);
            }
        }
    }

    os_window_poll(inp);
    f64 now = os_now_sec();
    if (out_now) *out_now = now;

    if (external_wakeup || !lp->initialized || os_loop_input_changed(lp, inp)) {
        lp->dirty = 1;
    }
    os_loop_snap(lp, inp);

    paused = os_loop_is_paused(cfg, inp);
    b32 hidden = (!inp->visible || inp->minimized) && cfg->bg_policy != OS_BG_ALWAYS_RUN;
    b32 timer_due = (next_timer_sec > 0.0 && now >= next_timer_sec);
    if (hidden) {
        lp->initialized = 1;
        return (timer_due || external_wakeup) ? OS_STEP_TIMER_ONLY : OS_STEP_NONE;
    }

    want_anim = !paused && (cfg->mode != OS_LOOP_REACTIVE || lp->animating);
    b32 has_scroll = (f32_abs(inp->scroll_y) > OS_SCROLL_EPS || f32_abs(inp->scroll_x) > OS_SCROLL_EPS);
    b32 urgent = !lp->initialized || inp->exposed ||
                 inp->has_dropped_files || inp->has_dropped_text ||
                 inp->key_count > 0 || inp->text_len > 0 ||
                 (!want_anim && has_scroll) ||
                 inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE] ||
                 inp->btn_pressed[OS_MBTN_RIGHT] || inp->btn_pressed[OS_MBTN_BACK] ||
                 inp->btn_pressed[OS_MBTN_FWD] || inp->btn_released[OS_MBTN_LEFT];

    hz = os_loop_effective_hz(cfg, inp);
    frame_dt = 1.0 / (f64)hz;
    f64 pace_frac = want_anim ? OS_ANIM_PACE_FRAC : OS_PACE_FRAC;
    b32 pace_ok = urgent || lp->immediate || external_wakeup || waited_vsync ||
                  (cfg->mode == OS_LOOP_UNCAPPED) ||
                  (now - lp->last_present_t >= frame_dt * pace_frac);

    if ((lp->dirty || lp->immediate || want_anim || timer_due) && pace_ok) {
        inp->scroll_x += lp->accum_scroll_x;
        inp->scroll_y += lp->accum_scroll_y;
        if (lp->accum_scroll_smooth) inp->scroll_is_smooth = 1;
        lp->accum_scroll_x = 0.0f;
        lp->accum_scroll_y = 0.0f;
        lp->accum_scroll_smooth = 0;
        lp->initialized = 1;
        lp->dirty = 0;
        lp->immediate = 0;
        lp->last_present_t = now;
        return OS_STEP_RENDER;
    }
    if (has_scroll) {
        lp->accum_scroll_x += inp->scroll_x;
        lp->accum_scroll_y += inp->scroll_y;
        if (inp->scroll_is_smooth) lp->accum_scroll_smooth = 1;
    }
    lp->initialized = 1;
    return OS_STEP_NONE;
}

void  os_clipboard_set(Str text);
Str   os_clipboard_get(Arena *scratch);
void  os_clipboard_set_media(u8 *png, isize png_len, u8 *bmp, isize bmp_len,
                             u8 *orig, isize orig_len, OS_MediaMime orig_mime);

/* ---- Fonts ---- */

void               os_font_init(const char *exe_dir);
void               os_font_shutdown(void);
b32                os_font_set_family(const char *family_name);
b32                os_font_set_mono_family(const char *family_name);
b32                os_font_set_code_family(const char *family_name);
isize              os_font_list_families(OS_FontFamily *out_families, isize max_families);
void               os_font_set_render_mode(OS_FontRenderMode mode);
OS_FontRenderMode  os_font_get_render_mode(void);
OS_FontRenderMode  os_font_effective_render_mode(void);
OS_ScreenFontInfo  os_font_screen_info(void);
void               os_font_refresh_screen_info(void);
OS_FontMetrics     os_font_metrics(OS_FontStyle style, i32 px);
OS_Glyph           os_font_glyph(OS_FontStyle style, i32 px, u32 codepoint);
OS_Glyph           os_font_glyph_subpx(OS_FontStyle style, i32 px, u32 codepoint, i32 phase);
i32                os_font_kerning_26_6(OS_FontStyle style, i32 px, u32 prev_cp, u32 next_cp);
typedef struct {
    OS_FontStyle style;
    i32          px;
    u64          bytes_cap;
    u64          bytes_used;
} OS_FontAtlasStat;

const OS_FontPage *os_font_page(OS_FontStyle style, i32 px);
b32                os_font_prewarm_step(OS_FontStyle style, i32 px, i32 max_glyphs);
isize              os_font_atlas_stats(OS_FontAtlasStat *out, isize cap);
i32                os_text_width(OS_FontStyle style, i32 px, Str text);

/* ---- Synchronous & Multiplexed HTTP, Hardened Image Codec & Video Playback ---- */

typedef struct {
    char  url[URL_CAP];
    isize max_bytes;
    u64   user_id;
} OS_HttpBatchReq;

typedef b32  (*OS_HttpBatchPullFn)(OS_HttpBatchReq *out_req, void *ctx);
typedef void (*OS_HttpBatchDoneFn)(u64 user_id, b32 ok, i32 status_code,
                                   u8 *body, isize len, void *ctx);
typedef b32  (*OS_HttpStreamChunkFn)(const u8 *chunk, isize len, isize content_length, void *ctx);

enum { OS_HTTP_DEFERRED = -2, OS_HTTP_DENIED = -3, OS_HTTP_CANCELED = -4 };
typedef struct { void *token; } OS_HttpPermit;
typedef struct {
    i32  (*begin)(OS_HttpPermit *permit, const char *url, b32 urgent);
    void (*headers)(OS_HttpPermit *permit, i32 status, i32 retry_sec);
    void (*finish)(OS_HttpPermit *permit, i32 status, b32 ok);
    b32  (*direct)(const char *url);
} OS_HttpGate;
/* Install once before starting network workers. */
void os_http_set_gate(OS_HttpGate gate);
void os_delay_ms(i32 ms);

b32  os_http_get_sync(const char *url, const char *if_modified_since, isize max_bytes,
                      u8 **out_body, isize *out_len, i32 *out_status,
                      char out_lm[LM_CAP], char out_err[ERR_CAP]);
b32  os_http_get_stream(const char *url, isize max_bytes,
                        OS_HttpStreamChunkFn on_chunk, void *ctx,
                        i32 *out_status, char out_err[ERR_CAP]);
void os_http_preconnect(const char *origin_url);
void os_http_get_batch(OS_HttpBatchPullFn pull_fn, OS_HttpBatchDoneFn done_fn, void *ctx);
void os_http_batch_wake(void);

b32  os_decode_image(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out);
void os_decoded_image_free(OS_DecodedImage *img);
b32  os_encode_png(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len);

void           os_video_prewarm(void);
void           os_video_set_cache_dir(const char *dir);
b32            os_video_is_cached(const char *url);
OS_VideoHandle os_video_open(const char *url, f32 volume, b32 loop);
OS_VideoFrame  os_video_poll(OS_VideoHandle h, b32 *out_new_frame);
void           os_video_set_playing(OS_VideoHandle h, b32 playing);
void           os_video_set_volume(OS_VideoHandle h, f32 volume, b32 muted);
void           os_video_set_loop(OS_VideoHandle h, b32 loop);
void           os_video_seek(OS_VideoHandle h, f64 seconds, b32 accurate);
void           os_video_close(OS_VideoHandle h);
u64            os_video_ram_bytes(i32 *out_active_count);

/* ---- Rich Filesystem Metadata, Errors & Crash/Fatal Dialogs ---- */
typedef u32 OS_FsErr;
enum {
    OS_FS_OK = 0, OS_FS_NOT_FOUND = 1, OS_FS_ACCESS_DENIED = 2, OS_FS_IS_DIR = 3,
    OS_FS_READONLY = 4, OS_FS_DISK_FULL = 5, OS_FS_SHARING_VIOLATION = 6,
    OS_FS_NAME_TOO_LONG = 7, OS_FS_TOO_LARGE = 8, OS_FS_IO_ERROR = 9,
};
typedef struct {
    i64 size;
    i64 mtime_sec;
    i32 mtime_nsec;
    u64 dev_id;
    u64 file_id;
    u32 posix_mode;
    b32 is_dir;
    b32 is_symlink;
    b32 is_readonly;
    b32 is_regular;
} OS_FileInfo;
static inline const char *os_fs_err_str(OS_FsErr err) {
    switch (err) {
        case OS_FS_NOT_FOUND:         return "File not found";
        case OS_FS_ACCESS_DENIED:     return "Permission denied";
        case OS_FS_IS_DIR:            return "Path is a directory";
        case OS_FS_READONLY:          return "File or filesystem is read-only";
        case OS_FS_DISK_FULL:         return "Disk is full";
        case OS_FS_SHARING_VIOLATION: return "File is in use by another program";
        case OS_FS_NAME_TOO_LONG:     return "Path or filename is too long";
        case OS_FS_TOO_LARGE:         return "File is too large";
        case OS_FS_IO_ERROR:          return "I/O error";
        default:                      return "Unknown error";
    }
}
b32      os_fs_stat_ex(const char *path, OS_FileInfo *out);
OS_FsErr os_fs_last_error(void);
b32      os_fs_find_by_id(const char *dir_path, u64 dev_id, u64 file_id, char *out_path, isize out_cap);
b32      os_font_is_ready(void);
void     os_crash_init(const char *app_name, const char *version, const char *crash_dir);
void     os_crash_set_context(const char *context_utf8);
b32      os_crash_maybe_run_viewer(int argc, char **argv);
void     os_show_fatal_dialog(const char *title, const char *summary, const char *details, const char *log_path);
void     os_reveal_in_file_manager(const char *file_path);

typedef struct {
    const char *id;
    const char *label;
    const char *args;
} OS_TaskbarAction;
b32      os_set_taskbar_actions(const char *app_name, const char *exe_path,
                                const char *category_title,
                                const OS_TaskbarAction *actions, isize action_count);
