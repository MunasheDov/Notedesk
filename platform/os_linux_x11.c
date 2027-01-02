/*
 * Linux X11 + Double-Buffered MIT-SHM + Xdbe Window, Input & Multi-Format Clipboard (Pure C11).
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "platform/os_linux_internal.h"
#include "base/base_prof.h"

#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xdbe.h>

#include "platform/os_linux_x11_dl.h"
#include "platform/os_linux_a11y.h"

typedef u32 ClipFmt;
enum {
    CLIP_PNG = 0,
    CLIP_BMP = 1,
    CLIP_GIF = 2,
    CLIP_JPEG = 3,
    CLIP_FMT_COUNT = 4,
};

typedef u8 X11ClipMode;
enum {
    X11_CLIP_NONE  = 0,
    X11_CLIP_TEXT  = 1,
    X11_CLIP_MEDIA = 2,
};

typedef u8 X11IncrState;
enum {
    X11_INCR_IDLE    = 0,
    X11_INCR_SENDING = 1,
};

typedef struct {
    u8   *data;
    isize len;
} ClipBlob;

typedef struct {
    XImage         *ximg;
    XShmSegmentInfo shm_info;
    b32             using_shm;
    b32             in_flight;
    u32            *pixels;
    usize           cap_bytes;
    i32             img_w;
    i32             img_h;
} X11FrameBuf;

static volatile sig_atomic_t g_sig_quit = 0;
static volatile sig_atomic_t g_wake_write_fd = -1;

static struct {
    Display        *dpy;
    int             screen;
    Window          win;
    GC              gc;
    XIM             xim;
    XIC             xic;
    b32             xim_tried, xic_has_spot, has_ime_spot;
    i32             ime_x, ime_y, ime_w, ime_h;
    Atom            wm_delete, atom_net_wm_name, atom_net_wm_icon_name, atom_clipboard;
    Atom            atom_utf8, atom_text_plain_utf8, atom_targets, atom_timestamp, atom_incr;
    Atom            atom_image_png, atom_image_bmp, atom_image_xbmp, atom_image_msbmp;
    Atom            atom_image_gif, atom_image_jpeg, atom_image_jpg, atom_prop;
    Atom            atom_net_wm_state, atom_net_wm_state_hidden, atom_net_wm_icon;
    Atom            atom_net_wm_max_h, atom_net_wm_max_v, atom_net_wm_fs, atom_net_frame_ext;
    Atom            atom_motif_wm_hints, atom_net_wm_moveresize, atom_net_active_window;

    Cursor          cursors[X11_CURSOR_COUNT];
    Cursor          resize_cursors[X11_RESIZE_DIR_COUNT];
    i32             resize_cursor_dir;
    OS_Cursor       cur_cursor;
    char            pending_title[X11_TITLE_CAP];

    b32             use_dbe;
    XdbeBackBuffer  dbe_back;
    b32             has_shm_ext;
    int             shm_completion_type;

    X11FrameBuf     fb[2];
    b32             fb1_tried, fb_dirty_full, fb_last_was_full, title_applied;
    i32             fb_cur;
    i32             fb_last_presented;
    u32            *fb_pixels;
    i32             fb_w;
    i32             fb_h;
    u32             bg_fill_xrgb;
    void          (*resize_cb)(void *ctx);
    void           *resize_ctx;

    int                wake_pipe[2];
    int                extra_wait_fd;
    b32                extra_wait_write;
    u32                key_down_bits[X11_KEY_BITS_WORDS];
    b32                running, focused, mouse_in_window, mapped, minimized, occluded, exposed;
    b32                maximized, fullscreen, custom_chrome, shown, init_use_pos, init_want_max;
    i32                init_req_x, init_req_y, init_req_w, init_req_h;
    i32                cap_x, cap_y, cap_w, cap_h;
    Time               last_cap_click_time;
    i32                last_cap_click_x, last_cap_click_y;
    OS_WindowPlacement normal_geom;
    f32                refresh_hz;
    f64             last_hz_query_t;
    f64             frame_start_mono;
    f64             last_frame_mono;
    f64             vsync_next_mono;

    X11ClipMode     clip_mode;
    Time            last_event_time;
    Time            clip_time;
    char           *clip_owned;
    isize           clip_owned_len;
    b32             clear_btn_down;
    ClipBlob        clip[CLIP_FMT_COUNT];

    X11IncrState    incr_state;
    Window          incr_requestor;
    Atom            incr_property;
    Atom            incr_target;
    u8             *incr_data;
    isize           incr_len;
    isize           incr_offset;
    isize           incr_chunk_size;
    f64             incr_last_sec;
} g_win = {
    .fb_last_presented = IDX_NONE,
    .wake_pipe = { -1, -1 },
    .extra_wait_fd = -1,
    .resize_cursor_dir = IDX_NONE,
};

static OS_WindowPlacement g_init_placement = {0};
static b32                g_has_init_placement = 0;
static b32                g_want_custom_chrome = 0;
static b32                g_start_hidden = 0;

static pthread_mutex_t g_clip_mu = PTHREAD_MUTEX_INITIALIZER;
static struct {
    b32      has_media;
    ClipBlob clip[CLIP_FMT_COUNT];
} g_pending_clip;

#include "platform/os_linux_clip.h"

static void x11_handle_term_signal(int sig) {
    (void)sig;
    int saved_errno = errno;
    g_sig_quit = 1;
    int fd = (int)g_wake_write_fd;
    if (fd >= 0) {
        u8 b = 1;
        isize wr = (isize)write(fd, &b, 1);
        (void)wr;
    }
    errno = saved_errno;
}

f32 os_detect_dpi_scale(void) {
    static const isize XFT_DPI_KEY_LEN = 8; /* sizeof("Xft.dpi:") - 1 */
    static const f32   XFT_DPI_MIN     = 16.0f;
    static const f32   XFT_DPI_MAX     = 1000.0f;
    static const f32   XFT_DPI_BASE    = 96.0f;
    static const f32   DPI_SCALE_MIN   = 0.5f;
    static const f32   DPI_SCALE_MAX   = 2.5f;
    static const f32   DPI_QUANT_STEP  = 10.0f;
    f32 scale = 1.0f;
    if (x11_load_symbols() && g_x11.resource_manager_string) {
        b32 own_dpy = 0;
        Display *dpy = g_win.dpy;
        if (!dpy && g_x11.open_display && g_x11.close_display) {
            dpy = g_x11.open_display(0);
            own_dpy = (dpy != 0);
        }
        if (dpy) {
            const char *rms = g_x11.resource_manager_string(dpy);
            if (rms && rms[0]) {
                Str rem = str_from_cstr(rms);
                while (rem.len > 0) {
                    Cut lc = str_cut(rem, '\n');
                    Str line = str_trim(lc.head);
                    rem = lc.ok ? lc.tail : STR_EMPTY;
                    if (str_starts_with(line, STR("Xft.dpi:"))) {
                        Str val = str_trim(str_slice(line, XFT_DPI_KEY_LEN, line.len));
                        f32 dpi = 0.0f;
                        if (str_parse_f32(val, &dpi) && dpi > XFT_DPI_MIN && dpi < XFT_DPI_MAX) {
                            scale = dpi / XFT_DPI_BASE;
                            break;
                        }
                    }
                }
            }
            if (own_dpy) g_x11.close_display(dpy);
        }
    }
    scale = f32_clamp(DPI_SCALE_MIN, scale, DPI_SCALE_MAX);
    return f32_floor(scale * DPI_QUANT_STEP + DPI_SCALE_MIN) / DPI_QUANT_STEP;
}

static void x11_set_wm_class(const char *title) {
    const char *src = (title && title[0]) ? title : "App";
    char inst[X11_WM_CLASS_BUF];
    char cls[X11_WM_CLASS_BUF];
    isize ni = 0;
    isize nc = 0;
    for (isize i = 0; src[i] && nc < X11_WM_CLASS_MAX; ++i) {
        u8 c = (u8)src[i];
        if (ascii_is_alnum(c) || c == '-' || c == '_') {
            inst[ni++] = (char)ascii_lower(c);
            cls[nc++] = (char)c;
        }
    }
    if (ni == 0) {
        ni = cstr_copy_cstr(inst, (isize)sizeof(inst), "app");
        nc = cstr_copy_cstr(cls, (isize)sizeof(cls), "App");
    }
    inst[ni] = 0;
    cls[nc] = 0;
    char prop[X11_WM_CLASS_PROP_CAP];
    mem_copy(prop, inst, (usize)ni + 1u);
    mem_copy(prop + ni + 1, cls, (usize)nc + 1u);
    g_x11.change_property(g_win.dpy, g_win.win, XA_WM_CLASS, XA_STRING, X11_PROP_FMT_8,
                          PropModeReplace, (const unsigned char *)prop, (int)(ni + nc + 2));
}

static void x11_sync_wm_state(void) {
    if (!g_win.dpy || !g_win.win) return;
    b32 hid = 0;
    b32 maxd = 0;
    b32 fs = 0;
    x11_query_wm_state(g_win.dpy, g_win.win, g_win.atom_net_wm_state,
                       g_win.atom_net_wm_state_hidden, g_win.atom_net_wm_max_h,
                       g_win.atom_net_wm_max_v, g_win.atom_net_wm_fs,
                       &hid, &maxd, &fs);
    b32 state_chg = (g_win.maximized != maxd || g_win.fullscreen != fs);
    if ((g_win.minimized && !hid) || state_chg) {
        g_win.exposed = 1;
        if (state_chg) g_win.fb_dirty_full = 1;
    }
    g_win.minimized = hid;
    g_win.maximized = maxd;
    g_win.fullscreen = fs;
}

static void x11_capture_normal_geom(void) {
    if (!g_win.dpy || !g_win.win || !g_win.mapped ||
        g_win.maximized || g_win.fullscreen || g_win.minimized ||
        g_win.fb_w <= 0 || g_win.fb_h <= 0) {
        return;
    }
    i32 nx = g_win.normal_geom.x;
    i32 ny = g_win.normal_geom.y;
    b32 got_pos = g_win.normal_geom.has_pos;
    if (g_x11.translate_coords) {
        int rx = 0;
        int ry = 0;
        Window child = None;
        if (g_x11.translate_coords(g_win.dpy, g_win.win, RootWindow(g_win.dpy, g_win.screen),
                                   0, 0, &rx, &ry, &child)) {
            i32 fl = 0;
            i32 ft = 0;
            x11_query_frame_extents(g_win.dpy, g_win.win, g_win.atom_net_frame_ext, &fl, &ft);
            nx = (i32)rx - fl;
            ny = (i32)ry - ft;
            got_pos = 1;
        }
    }
    if (nx != g_win.normal_geom.x || ny != g_win.normal_geom.y ||
        g_win.fb_w != g_win.normal_geom.w || g_win.fb_h != g_win.normal_geom.h ||
        got_pos != g_win.normal_geom.has_pos) {
        g_win.normal_geom.x = nx;
        g_win.normal_geom.y = ny;
        g_win.normal_geom.w = g_win.fb_w;
        g_win.normal_geom.h = g_win.fb_h;
        g_win.normal_geom.has_pos = got_pos;
    }
}

void os_window_set_initial_placement(const OS_WindowPlacement *placement) {
    if (placement) {
        g_init_placement = *placement;
        g_has_init_placement = 1;
    } else {
        mem_zero(&g_init_placement, sizeof(g_init_placement));
        g_has_init_placement = 0;
    }
}

void os_window_toggle_fullscreen(void) {
    if (!g_win.dpy || !g_win.win ||
        g_win.atom_net_wm_state == None || g_win.atom_net_wm_fs == None) {
        return;
    }
    x11_capture_normal_geom();
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = g_win.win;
    ev.xclient.message_type = g_win.atom_net_wm_state;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = X11_EWMH_STATE_TOGGLE;
    ev.xclient.data.l[1] = (long)g_win.atom_net_wm_fs;
    ev.xclient.data.l[2] = 0;
    ev.xclient.data.l[X11_EWMH_IDX_SRC] = X11_EWMH_SRC_APP;
    g_x11.send_event(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), False,
                     SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    g_x11.flush(g_win.dpy);
}

b32 os_window_is_fullscreen(void) {
    return g_win.fullscreen ? 1 : 0;
}

#include "platform/os_linux_chrome.h"
#include "platform/os_linux_xdnd.h"
#include "platform/os_linux_x11_drag.h"

b32 os_window_init(i32 w, i32 h, const char *title) {
    setlocale(LC_CTYPE, "");
    PROF_BEGIN("x11_dlopen_dpy");
    b32 syms_ok = x11_load_symbols();
    if (syms_ok) {
        g_sig_quit = 0;
        if (g_x11.set_error_handler) g_x11.set_error_handler(x11_nonfatal_error_handler);
        g_win.dpy = g_x11.open_display(0);
    }
    PROF_END();
    if (!syms_ok || !g_win.dpy) return 0;
    g_win.screen = DefaultScreen(g_win.dpy);
    Window root = RootWindow(g_win.dpy, g_win.screen);

    i32 req_w = i32_max(X11_WIN_MIN_W, w);
    i32 req_h = i32_max(X11_WIN_MIN_H, h);
    b32 use_pos = (g_has_init_placement && g_init_placement.has_pos) ? 1 : 0;
    i32 req_x = use_pos ? g_init_placement.x : 0;
    i32 req_y = use_pos ? g_init_placement.y : 0;
    b32 want_max = (g_has_init_placement && g_init_placement.maximized) ? 1 : 0;

    PROF_BEGIN("x11_create_atoms");
    u32 bg_rgb = (g_win.bg_fill_xrgb ? g_win.bg_fill_xrgb : X11_BG_FILL_DEFAULT) & X11_XRGB_RGB_MASK;
    g_win.win = g_x11.create_simple_window(g_win.dpy, root, (int)req_x, (int)req_y,
                                           (unsigned int)req_w, (unsigned int)req_h, 0, 0, (unsigned long)bg_rgb);
    if (!g_win.win) {
        g_x11.close_display(g_win.dpy);
        g_win.dpy = 0;
        PROF_END();
        return 0;
    }
    if (g_x11.change_window_attributes) {
        XSetWindowAttributes swa = {0};
        swa.background_pixel = (unsigned long)bg_rgb;
        swa.bit_gravity = NorthWestGravity;
        g_x11.change_window_attributes(g_win.dpy, g_win.win, CWBackPixel | CWBitGravity, &swa);
    }
    long mask = ExposureMask | StructureNotifyMask | VisibilityChangeMask | PropertyChangeMask |
                KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                PointerMotionMask | EnterWindowMask | LeaveWindowMask | FocusChangeMask;
    g_x11.select_input(g_win.dpy, g_win.win, mask);

    static char *const kAtomNames[X11_ATOM_COUNT] = {
        "WM_DELETE_WINDOW", "_NET_WM_NAME", "_NET_WM_ICON_NAME", "CLIPBOARD", "UTF8_STRING",
        "text/plain;charset=utf-8", "TARGETS", "TIMESTAMP", "INCR", "image/png", "image/bmp",
        "image/x-bmp", "image/x-MS-bmp", "image/gif", "image/jpeg", "image/jpg", "OS_CLIP_PROP",
        "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN", "_NET_WM_ICON",
        "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_MAXIMIZED_VERT",
        "_NET_WM_STATE_FULLSCREEN", "_NET_FRAME_EXTENTS",
        "_MOTIF_WM_HINTS", "_NET_WM_MOVERESIZE", "_NET_ACTIVE_WINDOW",
    };
    Atom atoms[X11_ATOM_COUNT] = {0};
    if (g_x11.intern_atoms) {
        g_x11.intern_atoms(g_win.dpy, (char **)kAtomNames, X11_ATOM_COUNT, False, atoms);
    } else {
        for (int i = 0; i < X11_ATOM_COUNT; ++i) {
            atoms[i] = g_x11.intern_atom(g_win.dpy, kAtomNames[i], False);
        }
    }
    Atom *const atom_dst[X11_ATOM_COUNT] = {
        &g_win.wm_delete, &g_win.atom_net_wm_name, &g_win.atom_net_wm_icon_name, &g_win.atom_clipboard,
        &g_win.atom_utf8, &g_win.atom_text_plain_utf8, &g_win.atom_targets, &g_win.atom_timestamp,
        &g_win.atom_incr, &g_win.atom_image_png, &g_win.atom_image_bmp, &g_win.atom_image_xbmp,
        &g_win.atom_image_msbmp, &g_win.atom_image_gif, &g_win.atom_image_jpeg, &g_win.atom_image_jpg,
        &g_win.atom_prop, &g_win.atom_net_wm_state, &g_win.atom_net_wm_state_hidden, &g_win.atom_net_wm_icon,
        &g_win.atom_net_wm_max_h, &g_win.atom_net_wm_max_v, &g_win.atom_net_wm_fs, &g_win.atom_net_frame_ext,
        &g_win.atom_motif_wm_hints, &g_win.atom_net_wm_moveresize, &g_win.atom_net_active_window,
    };
    for (int i = 0; i < X11_ATOM_COUNT; ++i) *atom_dst[i] = atoms[i];
    g_x11.set_wm_protocols(g_win.dpy, g_win.win, &g_win.wm_delete, 1);
    x11_xdnd_init();
    x11_drag_set_wm_pid();

    x11_set_wm_class(title);
    XGCValues gcv = {0};
    gcv.graphics_exposures = False;
    g_win.gc = g_x11.create_gc(g_win.dpy, g_win.win, GCGraphicsExposures, &gcv);
    if (!g_win.gc) {
        g_x11.destroy_window(g_win.dpy, g_win.win);
        g_x11.close_display(g_win.dpy);
        g_win.win = 0;
        g_win.dpy = 0;
        PROF_END();
        return 0;
    }
    g_win.has_shm_ext = (g_x11.has_shm && g_x11.shm_query(g_win.dpy)) ? 1 : 0;
    g_win.shm_completion_type = 0;
    if (g_win.has_shm_ext && g_x11.shm_get_event_base) {
        int ev_base = g_x11.shm_get_event_base(g_win.dpy);
        if (ev_base > 0) g_win.shm_completion_type = ev_base + ShmCompletion;
    }
    g_win.dbe_back = 0;
    g_win.use_dbe = x11_alloc_dbe_if_needed(g_win.dpy, g_win.screen, g_win.win, &g_win.dbe_back);
    g_win.cur_cursor = OS_CURSOR_ARROW;
    PROF_END();
    if (pipe(g_win.wake_pipe) == 0) {
        fcntl(g_win.wake_pipe[0], F_SETFD, FD_CLOEXEC);
        fcntl(g_win.wake_pipe[1], F_SETFD, FD_CLOEXEC);
        fcntl(g_win.wake_pipe[0], F_SETFL, O_NONBLOCK);
        fcntl(g_win.wake_pipe[1], F_SETFL, O_NONBLOCK);
        g_wake_write_fd = g_win.wake_pipe[1];
    } else {
        g_win.wake_pipe[0] = -1;
        g_win.wake_pipe[1] = -1;
        g_wake_write_fd = -1;
    }
    signal(SIGINT, x11_handle_term_signal);
    signal(SIGTERM, x11_handle_term_signal);
    os_set_window_title(g_win.pending_title[0] ? g_win.pending_title : (title ? title : "App"));
    g_win.normal_geom = (OS_WindowPlacement){ req_x, req_y, req_w, req_h, use_pos, want_max };
    g_win.maximized = want_max;
    g_win.fullscreen = 0;
    g_win.custom_chrome = g_want_custom_chrome ? 1 : 0;
    g_win.resize_cursor_dir = IDX_NONE;
    if (g_win.custom_chrome) x11_apply_motif_borderless();
    if (use_pos && g_x11.set_wm_normal_hints) {
        XSizeHints hints = {0};
        hints.flags = USPosition | PPosition | USSize | PSize | PWinGravity;
        hints.x = (int)req_x;
        hints.y = (int)req_y;
        hints.width = (int)req_w;
        hints.height = (int)req_h;
        hints.win_gravity = NorthWestGravity;
        g_x11.set_wm_normal_hints(g_win.dpy, g_win.win, &hints);
    }
    if (want_max && g_win.atom_net_wm_state != None &&
        g_win.atom_net_wm_max_h != None && g_win.atom_net_wm_max_v != None) {
        Atom init_states[2] = { g_win.atom_net_wm_max_h, g_win.atom_net_wm_max_v };
        g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_state, XA_ATOM, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)init_states, 2);
    }
    x11_init_fb_and_show(req_x, req_y, req_w, req_h, use_pos, want_max);
    g_win.running = 1;
    g_win.focused = 1;
    g_win.mouse_in_window = 0;
    g_win.mapped = g_win.shown ? 1 : 0;
    g_win.minimized = 0;
    g_win.occluded = 0;
    g_win.exposed = 1;
    g_win.refresh_hz = 0.0f;
    g_win.last_hz_query_t = os_now_sec();
    g_win.extra_wait_fd = -1;
    g_win.extra_wait_write = 0;
    mem_zero(g_win.key_down_bits, sizeof(g_win.key_down_bits));
    return 1;
}

void os_window_shutdown(void) {
    x11_fb_destroy();
    if (g_win.dpy) {
        if (g_win.xic && g_x11.destroy_ic) g_x11.destroy_ic(g_win.xic);
        if (g_win.xim && g_x11.close_im) g_x11.close_im(g_win.xim);
        g_win.xic = 0;
        g_win.xim = 0;
        g_win.xim_tried = 0;
        g_win.xic_has_spot = 0;
        g_win.has_ime_spot = 0;
        for (i32 i = 0; i < X11_CURSOR_COUNT; ++i) {
            if (g_win.cursors[i]) g_x11.free_cursor(g_win.dpy, g_win.cursors[i]);
            g_win.cursors[i] = 0;
        }
        for (i32 i = 0; i < X11_RESIZE_DIR_COUNT; ++i) {
            if (g_win.resize_cursors[i]) g_x11.free_cursor(g_win.dpy, g_win.resize_cursors[i]);
            g_win.resize_cursors[i] = 0;
        }
        if (g_win.use_dbe && g_win.dbe_back && g_x11.dbe_dealloc) {
            g_x11.dbe_dealloc(g_win.dpy, g_win.dbe_back);
        }
        g_win.dbe_back = 0;
        g_win.use_dbe = 0;
        if (g_win.gc) g_x11.free_gc(g_win.dpy, g_win.gc);
        if (g_win.win) g_x11.destroy_window(g_win.dpy, g_win.win);
        g_x11.close_display(g_win.dpy);
        g_win.gc = 0;
        g_win.win = 0;
        g_win.dpy = 0;
    }
    signal(SIGINT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    g_wake_write_fd = -1;
    for (i32 i = 0; i < 2; ++i) {
        if (g_win.wake_pipe[i] >= 0) close(g_win.wake_pipe[i]);
        g_win.wake_pipe[i] = -1;
    }
    g_win.extra_wait_fd = -1;
    g_win.extra_wait_write = 0;
    mem_zero(g_win.key_down_bits, sizeof(g_win.key_down_bits));
    x11_clipboard_free_owned();
    x11_incr_reset();
    x11_clipboard_clear_pending();
    x11_xdnd_shutdown();
    x11_drag_preview_shutdown();
    linux_a11y_shutdown();
    g_win.running = 0;
}

b32 os_window_should_close(void) {
    return (!g_win.running || g_sig_quit) ? 1 : 0;
}

void os_window_hide(void) {
    if (!g_win.dpy || !g_win.win) return;
    if (g_x11.unmap_window) g_x11.unmap_window(g_win.dpy, g_win.win);
    g_x11.flush(g_win.dpy);
    g_win.shown = 0;
    g_win.mapped = 0;
}

void os_window_focus(void) {
    if (!g_win.dpy || !g_win.win) return;
    os_window_show();
    if (g_x11.map_raised) {
        g_x11.map_raised(g_win.dpy, g_win.win);
    } else if (g_x11.raise_window) {
        g_x11.raise_window(g_win.dpy, g_win.win);
    }
    if (g_win.atom_net_active_window != None && g_x11.send_event) {
        XEvent ev = {0};
        ev.xclient.type = ClientMessage;
        ev.xclient.window = g_win.win;
        ev.xclient.message_type = g_win.atom_net_active_window;
        ev.xclient.format = X11_PROP_FMT_32;
        ev.xclient.data.l[0] = X11_EWMH_SRC_APP;
        ev.xclient.data.l[1] = (long)g_win.last_event_time;
        ev.xclient.data.l[2] = 0;
        g_x11.send_event(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), False,
                         SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    }
    g_x11.flush(g_win.dpy);
}

b32 os_window_get_screen_rect(i32 *out_x, i32 *out_y, i32 *out_w, i32 *out_h) {
    if (!g_win.dpy || !g_win.win ||
        !g_x11.get_window_attributes || !g_x11.translate_coords) {
        return 0;
    }
    XWindowAttributes attr = {0};
    if (!g_x11.get_window_attributes(g_win.dpy, g_win.win, &attr)) return 0;
    int rx = 0;
    int ry = 0;
    Window child = None;
    if (!g_x11.translate_coords(g_win.dpy, g_win.win, RootWindow(g_win.dpy, g_win.screen),
                                0, 0, &rx, &ry, &child)) {
        return 0;
    }
    if (out_x) *out_x = (i32)rx;
    if (out_y) *out_y = (i32)ry;
    if (out_w) *out_w = (i32)attr.width;
    if (out_h) *out_h = (i32)attr.height;
    return 1;
}

b32 os_cursor_screen_pos(i32 *out_x, i32 *out_y) {
    if (!g_win.dpy || !g_x11.query_pointer) return 0;
    Window rwin = None;
    Window cwin = None;
    int rx = 0;
    int ry = 0;
    int wx = 0;
    int wy = 0;
    unsigned int mask = 0;
    if (!g_x11.query_pointer(g_win.dpy, RootWindow(g_win.dpy, g_win.screen),
                             &rwin, &cwin, &rx, &ry, &wx, &wy, &mask)) {
        return 0;
    }
    if (out_x) *out_x = (i32)rx;
    if (out_y) *out_y = (i32)ry;
    return 1;
}

void os_window_request_quit(void) {
    g_win.running = 0;
    os_wake_event_loop();
}

void os_wake_event_loop(void) {
    int fd = (int)g_wake_write_fd;
    if (fd >= 0) {
        u8 b = 1;
        isize r = (isize)write(fd, &b, 1);
        (void)r;
    }
}

void os_set_window_title(const char *title) {
    if (!title) return;
    if (g_win.dpy && g_win.win && g_win.title_applied && cstr_eq(g_win.pending_title, title)) return;
    isize tlen = cstr_copy(g_win.pending_title, (isize)sizeof(g_win.pending_title),
                           str_from_cstr(title));
    linux_a11y_set_window_info(g_win.normal_geom.x, g_win.normal_geom.y,
                               g_win.fb_w, g_win.fb_h, g_win.pending_title);
    if (!g_win.dpy || !g_win.win) return;
    g_win.title_applied = 1;

    if (g_win.atom_net_wm_name != None && g_win.atom_utf8 != None) {
        g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_name, g_win.atom_utf8, X11_PROP_FMT_8,
                              PropModeReplace, (const unsigned char *)g_win.pending_title, (int)tlen);
    }
    if (g_win.atom_net_wm_icon_name != None && g_win.atom_utf8 != None) {
        g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_icon_name, g_win.atom_utf8, X11_PROP_FMT_8,
                              PropModeReplace, (const unsigned char *)g_win.pending_title, (int)tlen);
    }

    char ascii[X11_TITLE_CAP];
    isize alen = 0;
    const u8 *p = (const u8 *)g_win.pending_title;
    const u8 *end = p + tlen;
    while (p < end && alen + 1 < (isize)sizeof(ascii)) {
        u32 cp = utf8_next(&p, end);
        if (cp >= ASCII_SPACE && cp < ASCII_DEL) ascii[alen++] = (char)cp;
        else if (cp == X11_CP_EM_DASH || cp == X11_CP_EN_DASH) ascii[alen++] = '-';
        else if (cp == X11_CP_LSQUOTE || cp == X11_CP_RSQUOTE) ascii[alen++] = '\'';
        else if (cp == X11_CP_LDQUOTE || cp == X11_CP_RDQUOTE) ascii[alen++] = '"';
        else if (cp == '\t' || cp == '\n' || cp == '\r') ascii[alen++] = ' ';
        else if (cp == X11_CP_ELLIPSIS && alen + X11_ELLIPSIS_LEN < (isize)sizeof(ascii)) {
            ascii[alen++] = '.';
            ascii[alen++] = '.';
            ascii[alen++] = '.';
        }
    }
    ascii[alen] = 0;
    g_x11.store_name(g_win.dpy, g_win.win, alen > 0 ? ascii : "App");
    g_x11.flush(g_win.dpy);
}

void os_set_window_icon(const OS_IconImage *icons, isize count) {
    if (!g_win.dpy || !g_win.win || g_win.atom_net_wm_icon == None || !icons || count <= 0) return;
    usize total = 0u;
    for (isize i = 0; i < count; ++i) {
        if (!icons[i].argb || icons[i].w <= 0 || icons[i].h <= 0) continue;
        total += 2u + (usize)icons[i].w * (usize)icons[i].h;
    }
    if (total == 0u) return;
    unsigned long *prop = (unsigned long *)os_mem_alloc(total * sizeof(unsigned long));
    if (!prop) return;
    usize pos = 0u;
    for (isize i = 0; i < count; ++i) {
        if (!icons[i].argb || icons[i].w <= 0 || icons[i].h <= 0) continue;
        usize npix = (usize)icons[i].w * (usize)icons[i].h;
        prop[pos++] = (unsigned long)(u32)icons[i].w;
        prop[pos++] = (unsigned long)(u32)icons[i].h;
        for (usize p = 0; p < npix; ++p) prop[pos++] = (unsigned long)icons[i].argb[p];
    }
    g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_icon, XA_CARDINAL, X11_PROP_FMT_32,
                          PropModeReplace, (const unsigned char *)prop, (int)pos);
    g_x11.flush(g_win.dpy);
    os_mem_free(prop);
}

void os_set_cursor(OS_Cursor cursor) {
    if (!g_win.dpy || !g_win.win || cursor > OS_CURSOR_SCROLL_DOWN || cursor == g_win.cur_cursor) return;
    if (!g_win.cursors[cursor]) {
        g_win.cursors[cursor] = g_x11.create_font_cursor(g_win.dpy, x11_cursor_shape(cursor));
    }
    g_win.cur_cursor = cursor;
    if (g_win.resize_cursor_dir < 0) {
        g_x11.define_cursor(g_win.dpy, g_win.win, g_win.cursors[cursor]);
    }
}

void os_window_set_extra_wait_handle(void *handle) {
    (void)handle;
}

void os_window_wait_event(i32 timeout_ms) {
    enum { X11_PACE_COALESCE_MAX_MS = 25 };
    static const f64 kMsPerSec = 1000.0;
    static const f64 kPaceEpsSec = 0.0002;
    if (!g_win.dpy || timeout_ms == 0) return;
    if (timeout_ms > 0 && timeout_ms <= X11_PACE_COALESCE_MAX_MS &&
        g_x11.check_typed_event && g_x11.put_back_event) {
        f64 deadline = x11_mono_sec() + (f64)timeout_ms / kMsPerSec;
        b32 has_motion = 0;
        XEvent last_motion = {0};
        for (;;) {
            if (x11_vsync_drain_events(g_win.dpy, x11_drain_shm_completions, 0,
                                       &has_motion, &last_motion)) break;
            f64 rem = deadline - x11_mono_sec();
            if (rem <= kPaceEpsSec) break;
            struct pollfd fds[X11_WAIT_FD_CAP];
            nfds_t nfds = x11_build_wait_fds(fds);
            i32 ms = i32_max(1, (i32)(rem * kMsPerSec + 0.5));
            if (poll(fds, nfds, (int)ms) <= 0) break;
            if (x11_vsync_poll_has_input(g_win.dpy, fds, nfds, x11_drain_shm_completions, 0,
                                         &has_motion, &last_motion)) break;
        }
        x11_vsync_restore_motion(g_win.dpy, has_motion, &last_motion);
        return;
    }
    if (g_x11.pending(g_win.dpy) == 0) {
        struct pollfd fds[X11_WAIT_FD_CAP];
        nfds_t nfds = x11_build_wait_fds(fds);
        poll(fds, nfds, timeout_ms < 0 ? -1 : (int)timeout_ms);
    }
}

f32 os_window_refresh_hz(void) {
    return (g_win.refresh_hz > 1.0f) ? g_win.refresh_hz : X11_DEFAULT_REFRESH_HZ;
}

b32 os_window_wait_vsync(void) {
    if (!g_win.dpy) return 0;
    PROF_BEGIN("x11_wait_vsync");
    f64 anchor = (g_win.frame_start_mono > 0.0) ? g_win.frame_start_mono : g_win.last_frame_mono;
    b32 ok = x11_wait_vsync_pace(g_win.dpy, g_win.wake_pipe[0], os_window_refresh_hz(),
                                 anchor, &g_win.vsync_next_mono, &g_sig_quit,
                                 x11_drain_shm_completions, 0);
    PROF_END();
    return ok;
}

void os_window_poll(OS_Input *inp) {
    if (!inp) return;
    PROF_BEGIN("x11_poll");
    mem_zero(inp->btn_pressed, sizeof(inp->btn_pressed));
    mem_zero(inp->btn_released, sizeof(inp->btn_released));
    if (g_win.clear_btn_down) {
        g_win.clear_btn_down = 0;
        mem_zero(inp->btn_down, sizeof(inp->btn_down));
    }
    inp->scroll_x = 0.0f;
    inp->scroll_y = 0.0f;
    inp->scroll_is_smooth = 0;
    inp->key_count = 0;
    inp->text_len = 0;
    inp->ime_len = 0;
    inp->ime_cursor = 0;
    inp->ime_target_start = 0;
    inp->ime_target_end = 0;
    inp->ime_active = 0;
    inp->ime_changed = 0;
    inp->exposed = 0;
    if (g_win.wake_pipe[0] >= 0) {
        u8 drain[X11_WAKE_DRAIN_CAP];
        while (read(g_win.wake_pipe[0], drain, sizeof(drain)) > 0) { }
    }
    if (!g_win.dpy) {
        PROF_END();
        return;
    }
    x11_clipboard_apply_pending();
    b32 got_cfg = 0;
    i32 cfg_w = 0;
    i32 cfg_h = 0;

    while (g_x11.pending(g_win.dpy) > 0) {
        XEvent ev;
        g_x11.next_event(g_win.dpy, &ev);
        if (g_win.xim && g_x11.filter_event && g_x11.filter_event(&ev, None)) continue;

        if (g_win.shm_completion_type > 0 && ev.type == g_win.shm_completion_type) {
            x11_mark_shm_complete((const XShmCompletionEvent *)&ev);
            continue;
        }

        switch (ev.type) {
            case ClientMessage:
                if (x11_xdnd_handle_client_msg(&ev.xclient)) break;
                if ((Atom)ev.xclient.data.l[0] == g_win.wm_delete) g_win.running = 0;
                break;
            case Expose:
                if (ev.xany.window != g_win.win) break;
                if (g_win.mapped && !g_win.minimized) g_win.occluded = 0;
                if (ev.xexpose.count == 0) {
                    i32 lp = g_win.fb_last_presented;
                    if (lp >= 0 && !g_win.fb_dirty_full &&
                        g_win.fb[lp].ximg && g_win.fb[lp].pixels &&
                        g_win.fb[lp].img_w == g_win.fb_w && g_win.fb[lp].img_h == g_win.fb_h) {
                        x11_blit_fb_full(&g_win.fb[lp]);
                    } else {
                        g_win.exposed = 1;
                    }
                }
                break;
            case MapNotify:
                if (ev.xany.window != g_win.win) break;
                g_win.mapped = 1;
                g_win.minimized = 0;
                g_win.occluded = 0;
                g_win.exposed = 1;
                break;
            case UnmapNotify:
                if (ev.xany.window != g_win.win) break;
                g_win.mapped = 0;
                g_win.minimized = 1;
                break;
            case VisibilityNotify:
                if (ev.xany.window != g_win.win) break;
                g_win.occluded = (ev.xvisibility.state == VisibilityFullyObscured) ? 1 : 0;
                if (!g_win.occluded) g_win.exposed = 1;
                break;
            case ConfigureNotify:
                if (ev.xany.window != g_win.win) break;
                got_cfg = 1;
                cfg_w = (i32)ev.xconfigure.width;
                cfg_h = (i32)ev.xconfigure.height;
                break;
            case MotionNotify:
                if (g_win.mapped && !g_win.minimized) g_win.occluded = 0;
                if (!ev.xmotion.send_event && ev.xmotion.time != CurrentTime) {
                    g_win.last_event_time = ev.xmotion.time;
                }
                inp->mouse_x = ev.xmotion.x;
                inp->mouse_y = ev.xmotion.y;
                inp->mods = x11_mods(ev.xmotion.state);
                inp->btn_down[OS_MBTN_LEFT] = (ev.xmotion.state & Button1Mask) != 0 ? 1 : 0;
                g_win.mouse_in_window = 1;
                if (g_win.custom_chrome) x11_chrome_update_cursor(ev.xmotion.x, ev.xmotion.y);
                break;
            case EnterNotify:
                inp->mouse_x = ev.xcrossing.x;
                inp->mouse_y = ev.xcrossing.y;
                g_win.mouse_in_window = 1;
                break;
            case LeaveNotify:
                g_win.mouse_in_window = 0;
                break;
            case FocusIn:
                g_win.focused = 1;
                if (g_win.mapped && !g_win.minimized) g_win.occluded = 0;
                if (g_win.xic && g_x11.set_ic_focus) g_x11.set_ic_focus(g_win.xic);
                break;
            case FocusOut:
                g_win.focused = 0;
                mem_zero(g_win.key_down_bits, sizeof(g_win.key_down_bits));
                if (ev.xfocus.mode != NotifyGrab && ev.xfocus.mode != NotifyUngrab) mem_zero(inp->btn_down, sizeof(inp->btn_down));
                if (g_win.xic && g_x11.unset_ic_focus) g_x11.unset_ic_focus(g_win.xic);
                break;
            case ButtonPress: {
                if (g_win.mapped && !g_win.minimized) g_win.occluded = 0;
                if (!ev.xbutton.send_event && ev.xbutton.time != CurrentTime) {
                    g_win.last_event_time = ev.xbutton.time;
                }
                inp->mouse_x = ev.xbutton.x;
                inp->mouse_y = ev.xbutton.y;
                inp->mods = x11_mods(ev.xbutton.state);
                if (x11_chrome_handle_button_press(&ev.xbutton)) break;
                unsigned int b = ev.xbutton.button;
                i32 mb = x11_map_button(b);
                if (mb >= 0) {
                    inp->btn_down[mb] = 1;
                    inp->btn_pressed[mb] = 1;
                } else if (b == X11_BTN_SCROLL_UP) {
                    inp->scroll_y -= 1.0f;
                } else if (b == X11_BTN_SCROLL_DOWN) {
                    inp->scroll_y += 1.0f;
                } else if (b == X11_BTN_SCROLL_LEFT) {
                    inp->scroll_x -= 1.0f;
                } else if (b == X11_BTN_SCROLL_RIGHT) {
                    inp->scroll_x += 1.0f;
                }
                break;
            }
            case ButtonRelease: {
                if (!ev.xbutton.send_event && ev.xbutton.time != CurrentTime) {
                    g_win.last_event_time = ev.xbutton.time;
                }
                inp->mouse_x = ev.xbutton.x;
                inp->mouse_y = ev.xbutton.y;
                inp->mods = x11_mods(ev.xbutton.state);
                i32 mb = x11_map_button(ev.xbutton.button);
                if (mb >= 0) {
                    inp->btn_down[mb] = 0;
                    inp->btn_released[mb] = 1;
                }
                break;
            }
            case KeyRelease: {
                if (!ev.xkey.send_event && ev.xkey.time != CurrentTime) {
                    g_win.last_event_time = ev.xkey.time;
                }
                b32 is_auto_repeat = 0;
                if (g_x11.pending(g_win.dpy) > 0) {
                    XEvent next_ev = {0};
                    b32 got_next = 0;
                    if (g_x11.peek_event) {
                        g_x11.peek_event(g_win.dpy, &next_ev);
                        got_next = 1;
                    } else if (g_x11.put_back_event) {
                        g_x11.next_event(g_win.dpy, &next_ev);
                        g_x11.put_back_event(g_win.dpy, &next_ev);
                        got_next = 1;
                    }
                    if (got_next && next_ev.type == KeyPress &&
                        next_ev.xkey.keycode == ev.xkey.keycode &&
                        next_ev.xkey.time == ev.xkey.time) {
                        is_auto_repeat = 1;
                    }
                }
                if (!is_auto_repeat) {
                    u32 kc = (u32)ev.xkey.keycode & (u32)X11_KEYCODE_MASK;
                    g_win.key_down_bits[kc >> X11_KEY_BITS_SHIFT] &= ~(1u << (kc & X11_KEY_BITS_MASK));
                }
                break;
            }
            case KeyPress: {
                if (g_win.mapped && !g_win.minimized) g_win.occluded = 0;
                if (!ev.xkey.send_event && ev.xkey.time != CurrentTime) {
                    g_win.last_event_time = ev.xkey.time;
                }
                u32 kc = (u32)ev.xkey.keycode & (u32)X11_KEYCODE_MASK;
                u32 kword = kc >> X11_KEY_BITS_SHIFT;
                u32 kbit = 1u << (kc & X11_KEY_BITS_MASK);
                b32 is_repeat = (g_win.key_down_bits[kword] & kbit) ? 1 : 0;
                g_win.key_down_bits[kword] |= kbit;
                u32 mods = x11_mods(ev.xkey.state);
                inp->mods = mods;
                KeySym ks = g_x11.lookup_keysym(&ev.xkey, 0);
                OS_Key k = x11_translate_key(ks);
                if (k != OS_KEY_NONE && inp->key_count < countof(inp->keys)) {
                    inp->keys[inp->key_count++] = (OS_KeyEvent){ k, mods, is_repeat };
                }
                if (!(mods & (OS_MOD_CTRL | OS_MOD_ALT))) {
                    x11_handle_key_text(&ev.xkey, inp);
                }
                break;
            }
            case SelectionClear:
                if (ev.xselectionclear.selection == g_win.atom_clipboard) x11_clipboard_free_owned();
                x11_xdnd_handle_selection_clear(&ev.xselectionclear);
                break;
            case SelectionRequest:
                if (!x11_xdnd_handle_selection_request(&ev.xselectionrequest)) {
                    x11_handle_selection_request(&ev.xselectionrequest);
                }
                break;
            case SelectionNotify:
                x11_xdnd_handle_selection_notify(&ev.xselection);
                break;
            case PropertyNotify:
                if (ev.xproperty.window == g_win.win && ev.xproperty.atom == g_win.atom_net_wm_state) {
                    x11_sync_wm_state();
                }
                x11_incr_on_property_delete(&ev.xproperty);
                break;
            case DestroyNotify:
                if (g_win.incr_state == X11_INCR_SENDING && ev.xdestroywindow.window == g_win.incr_requestor) {
                    x11_incr_reset();
                }
                break;
            default:
                break;
        }
    }
    if (got_cfg) x11_apply_configure(cfg_w, cfg_h);
    x11_incr_tick_timeout();

    inp->win_w = g_win.fb_w;
    inp->win_h = g_win.fb_h;
    inp->focused = g_win.focused;
    inp->mouse_in_window = g_win.mouse_in_window;
    inp->minimized = g_win.minimized;
    inp->visible = (g_win.mapped && !g_win.minimized && !g_win.occluded) ? 1 : 0;
    inp->exposed = g_win.exposed;
    inp->refresh_hz = os_window_refresh_hz();
    x11_xdnd_fill_input(inp);
    linux_a11y_set_window_info(g_win.normal_geom.x, g_win.normal_geom.y,
                               g_win.fb_w, g_win.fb_h, g_win.pending_title);
    linux_a11y_poll();
    g_win.exposed = 0;
    PROF_END();
}
