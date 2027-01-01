#pragma once

/*
 * Dynamic libX11.so.6, libXext.so.6 (MIT-SHM + Xdbe), and libXrandr.so.2 loader (Pure C11).
 */

#include "base/base_dl.h"

enum {
    X11_PROP_LEN_32           = 32,
    X11_PROP_FMT_8            = 8,
    X11_PROP_FMT_32           = 32,
    X11_KEYSYM_BACK           = 0x1008FF26,
    X11_KEYSYM_FWD            = 0x1008FF27,
    X11_BTN_RIGHT             = 3,
    X11_BTN_SCROLL_UP         = 4,
    X11_BTN_SCROLL_DOWN       = 5,
    X11_BTN_SCROLL_LEFT       = 6,
    X11_BTN_SCROLL_RIGHT      = 7,
    X11_BTN_BACK              = 8,
    X11_BTN_FWD               = 9,
    X11_CURSOR_COUNT          = 7,
    X11_RESIZE_DIR_COUNT      = 8,
    X11_TITLE_CAP             = 256,
    X11_SHM_MODE              = 0600,
    X11_SHM_BUCKET_MASK       = 255,
    X11_IMAGE_BPP             = 32,
    X11_FB_MAX_DIM            = 8192,
    X11_WM_CLASS_BUF          = 60,
    X11_WM_CLASS_MAX          = 58,
    X11_WM_CLASS_PROP_CAP     = 128,
    X11_WIN_MIN_W             = 320,
    X11_WIN_MIN_H             = 240,
    X11_WIN_BG_COLOR          = 0x1D1F21u,
    X11_ATOM_COUNT            = 27,
    X11_EWMH_STATE_TOGGLE     = 2,
    X11_EWMH_SRC_APP          = 1,
    X11_EWMH_IDX_SRC          = 3,
    X11_FRAME_EXTENTS_LEN     = 4,
    X11_CLIP_MODE_TEXT        = 1,
    X11_CLIP_MODE_MEDIA       = 2,
    X11_CLIP_TARGETS_CAP      = 12,
    X11_CLIP_MAX_TEXT         = 4 * 1024 * 1024,
    X11_CLIP_DEFAULT_MAX_REQ  = 65536,
    X11_CLIP_REQ_MARGIN       = 4096,
    X11_CLIP_SINGLE_MAX       = 15 * 1024 * 1024,
    X11_CLIP_INCR_CHUNK       = 256 * 1024,
    X11_CLIP_GET_SLEEP_NS     = 2000000L,
    X11_CLIP_GET_LEN          = 65536,
    X11_CLIP_GET_MAX_BYTES    = 16 * 1024 * 1024,
    X11_CLIP_PUTBACK_INIT     = 16,
    X11_CLIP_PUTBACK_MAX      = 1024,
    X11_WAKE_DRAIN_CAP        = 64,
    X11_KEY_BUF_CAP           = 32,
    X11_DWORD_BYTES           = 4,
    X11_CP_EM_DASH            = 0x2014u,
    X11_CP_EN_DASH            = 0x2013u,
    X11_CP_LSQUOTE            = 0x2018u,
    X11_CP_RSQUOTE            = 0x2019u,
    X11_CP_LDQUOTE            = 0x201Cu,
    X11_CP_RDQUOTE            = 0x201Du,
    X11_CP_ELLIPSIS           = 0x2026u,
    X11_ELLIPSIS_LEN          = 3,
    X11_ATOM_WM_DELETE        = 0,
    X11_ATOM_NET_WM_NAME      = 1,
    X11_ATOM_NET_WM_ICON_NAME = 2,
    X11_ATOM_CLIPBOARD        = 3,
    X11_ATOM_UTF8             = 4,
    X11_ATOM_TEXT_PLAIN_UTF8  = 5,
    X11_ATOM_TARGETS          = 6,
    X11_ATOM_TIMESTAMP        = 7,
    X11_ATOM_INCR             = 8,
    X11_ATOM_IMAGE_PNG        = 9,
    X11_ATOM_IMAGE_BMP        = 10,
    X11_ATOM_IMAGE_XBMP       = 11,
    X11_ATOM_IMAGE_MSBMP      = 12,
    X11_ATOM_IMAGE_GIF        = 13,
    X11_ATOM_IMAGE_JPEG       = 14,
    X11_ATOM_IMAGE_JPG        = 15,
    X11_ATOM_PROP             = 16,
    X11_ATOM_NET_WM_STATE     = 17,
    X11_ATOM_NET_WM_STATE_HID = 18,
    X11_ATOM_NET_WM_ICON      = 19,
    X11_ATOM_NET_WM_MAX_H     = 20,
    X11_ATOM_NET_WM_MAX_V     = 21,
    X11_ATOM_NET_WM_FS        = 22,
    X11_ATOM_NET_FRAME_EXT    = 23,
    X11_ATOM_MOTIF_WM_HINTS   = 24,
    X11_ATOM_NET_WM_MOVERESIZE = 25,
    X11_ATOM_NET_ACTIVE_WIN   = 26,
    X11_CM_ATOM_CAP           = 32,
    X11_KEY_BITS_WORDS        = 8,
    X11_KEY_BITS_SHIFT        = 5,
    X11_KEY_BITS_MASK         = 31,
    X11_KEYCODE_MASK          = 255,
};

static const f32 X11_DEFAULT_REFRESH_HZ    = 60.0f;
static const f64 X11_MIN_REFRESH_HZ        = 24.0;
static const f64 X11_MAX_REFRESH_HZ        = 480.0;
static const f64 X11_CLIP_GET_TIMEOUT_SEC  = 0.12;
static const f64 X11_CLIP_INCR_TIMEOUT_SEC = 15.0;
static const u32 X11_BG_FILL_DEFAULT       = 0xFF16191Fu;
static const u32 X11_XRGB_ALPHA_MASK       = 0xFF000000u;
static const u32 X11_XRGB_RGB_MASK         = 0x00FFFFFFu;

typedef XID            X11_RRMode;
typedef XID            X11_RRCrtc;
typedef XID            X11_RROutput;
typedef unsigned short X11_Rotation;

typedef struct {
    X11_RRMode    id;
    unsigned int  width;
    unsigned int  height;
    unsigned long dotClock;
    unsigned int  hSyncStart;
    unsigned int  hSyncEnd;
    unsigned int  hTotal;
    unsigned int  hSkew;
    unsigned int  vSyncStart;
    unsigned int  vSyncEnd;
    unsigned int  vTotal;
    char         *name;
    unsigned int  nameLength;
    unsigned long modeFlags;
} X11_RRModeInfo;

typedef struct {
    Time            timestamp;
    Time            configTimestamp;
    int             ncrtc;
    X11_RRCrtc     *crtcs;
    int             noutput;
    X11_RROutput   *outputs;
    int             nmode;
    X11_RRModeInfo *modes;
} X11_RRScreenResources;

typedef struct {
    Time          timestamp;
    int           x, y;
    unsigned int  width, height;
    X11_RRMode    mode;
    X11_Rotation  rotation;
    int           noutput;
    X11_RROutput *outputs;
    X11_Rotation  rotations;
    int           npossible;
    X11_RROutput *possible;
} X11_RRCrtcInfo;

static struct {
    void *lib;
    void *ext_lib;
    void *randr_lib;
    b32   ok;
    b32   has_shm;
    b32   has_dbe;
    b32   has_randr;
    b32   randr_tried;

    Display *(*open_display)(const char *);
    int      (*close_display)(Display *);
    Window   (*create_simple_window)(Display *, Window, int, int, unsigned int, unsigned int,
                                     unsigned int, unsigned long, unsigned long);
    int      (*change_window_attributes)(Display *, Window, unsigned long, XSetWindowAttributes *);
    int      (*select_input)(Display *, Window, long);
    int      (*map_window)(Display *, Window);
    int      (*map_raised)(Display *, Window);
    int      (*raise_window)(Display *, Window);
    int      (*unmap_window)(Display *, Window);
    int      (*destroy_window)(Display *, Window);
    int      (*store_name)(Display *, Window, const char *);
    Atom     (*intern_atom)(Display *, const char *, Bool);
    Status   (*intern_atoms)(Display *, char **, int, Bool, Atom *);
    Status   (*set_wm_protocols)(Display *, Window, Atom *, int);
    int      (*pending)(Display *);
    int      (*next_event)(Display *, XEvent *);
    int      (*peek_event)(Display *, XEvent *);
    Bool     (*check_typed_event)(Display *, int, XEvent *);
    int      (*flush)(Display *);
    int      (*sync)(Display *, Bool);
    GC       (*create_gc)(Display *, Drawable, unsigned long, XGCValues *);
    int      (*free_gc)(Display *, GC);
    XImage  *(*create_image)(Display *, Visual *, unsigned int, int, int, char *,
                             unsigned int, unsigned int, int, int);
    int      (*put_image)(Display *, Drawable, GC, XImage *, int, int, int, int,
                          unsigned int, unsigned int);
    int      (*xfree)(void *);
    Cursor   (*create_font_cursor)(Display *, unsigned int);
    int      (*define_cursor)(Display *, Window, Cursor);
    int      (*free_cursor)(Display *, Cursor);
    KeySym   (*lookup_keysym)(XKeyEvent *, int);
    int      (*lookup_string)(XKeyEvent *, char *, int, KeySym *, XComposeStatus *);
    int      (*set_selection_owner)(Display *, Atom, Window, Time);
    Window   (*get_selection_owner)(Display *, Atom);
    int      (*convert_selection)(Display *, Atom, Atom, Atom, Window, Time);
    int      (*change_property)(Display *, Window, Atom, Atom, int, int,
                                const unsigned char *, int);
    int      (*get_window_property)(Display *, Window, Atom, long, long, Bool, Atom,
                                    Atom *, int *, unsigned long *, unsigned long *,
                                    unsigned char **);
    Status   (*send_event)(Display *, Window, Bool, long, XEvent *);
    int      (*connection_number)(Display *);
    long     (*max_request_size)(Display *);
    long     (*extended_max_request_size)(Display *);
    XIM           (*open_im)(Display *, void *, char *, char *);
    XIC           (*create_ic)(XIM, ...);
    char         *(*set_ic_values)(XIC, ...);
    XVaNestedList (*va_create_nested_list)(int, ...);
    void          (*set_ic_focus)(XIC);
    void          (*unset_ic_focus)(XIC);
    char         *(*utf8_reset_ic)(XIC);
    void          (*destroy_ic)(XIC);
    int      (*close_im)(XIM);
    Bool     (*filter_event)(XEvent *, Window);
    int      (*utf8_lookup_string)(XIC, XKeyPressedEvent *, char *, int, KeySym *, Status *);
    Bool     (*translate_coords)(Display *, Window, Window, int, int, int *, int *, Window *);
    Status   (*get_window_attributes)(Display *, Window, XWindowAttributes *);
    Bool     (*query_pointer)(Display *, Window, Window *, Window *,
                              int *, int *, int *, int *, unsigned int *);
    char    *(*resource_manager_string)(Display *);
    int      (*move_resize_window)(Display *, Window, int, int, unsigned int, unsigned int);
    void     (*set_wm_normal_hints)(Display *, Window, XSizeHints *);
    Status   (*iconify_window)(Display *, Window, int);
    int      (*ungrab_pointer)(Display *, Time);
    XErrorHandler (*set_error_handler)(XErrorHandler);
    int           (*put_back_event)(Display *, XEvent *);
    int           (*delete_property)(Display *, Window, Atom);

    /* XShm */
    Bool     (*shm_query)(Display *);
    int      (*shm_get_event_base)(Display *);
    XImage  *(*shm_create_image)(Display *, Visual *, unsigned int, int, char *,
                                 XShmSegmentInfo *, unsigned int, unsigned int);
    Status   (*shm_attach)(Display *, XShmSegmentInfo *);
    Status   (*shm_detach)(Display *, XShmSegmentInfo *);
    Status   (*shm_put_image)(Display *, Drawable, GC, XImage *, int, int, int, int,
                              unsigned int, unsigned int, Bool);

    /* Xdbe (atomic double-buffer swap to eliminate flicker/tearing) */
    Status         (*dbe_query)(Display *, int *, int *);
    XdbeBackBuffer (*dbe_alloc)(Display *, Window, XdbeSwapAction);
    Status         (*dbe_dealloc)(Display *, XdbeBackBuffer);
    Status         (*dbe_swap)(Display *, XdbeSwapInfo *, int);

    /* XRandR (display VSync refresh rate) */
    X11_RRScreenResources *(*rr_get_res_cur)(Display *, Window);
    X11_RRScreenResources *(*rr_get_res)(Display *, Window);
    void                   (*rr_free_res)(X11_RRScreenResources *);
    X11_RRCrtcInfo        *(*rr_get_crtc)(Display *, X11_RRScreenResources *, X11_RRCrtc);
    void                   (*rr_free_crtc)(X11_RRCrtcInfo *);
} g_x11;

static int g_x11_last_err = 0;

static int x11_nonfatal_error_handler(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    g_x11_last_err = ev ? (int)ev->error_code : 1;
    return 0;
}

static b32 x11_load_symbols(void) {
    if (g_x11.lib) {
        return g_x11.ok;
    }

    static const char *const kX11Names[] = {
        "libX11.so.6",
        "libX11.so",
    };
    g_x11.lib = dl_open_any(kX11Names, countof(kX11Names));
    if (!g_x11.lib) {
        return 0;
    }

    const DlSym kX11Syms[] = {
        DL_REQ_ENTRY(g_x11.open_display,              "XOpenDisplay"),
        DL_REQ_ENTRY(g_x11.close_display,             "XCloseDisplay"),
        DL_REQ_ENTRY(g_x11.create_simple_window,      "XCreateSimpleWindow"),
        DL_OPT_ENTRY(g_x11.change_window_attributes,  "XChangeWindowAttributes"),
        DL_REQ_ENTRY(g_x11.select_input,              "XSelectInput"),
        DL_REQ_ENTRY(g_x11.map_window,                "XMapWindow"),
        DL_OPT_ENTRY(g_x11.map_raised,                "XMapRaised"),
        DL_OPT_ENTRY(g_x11.raise_window,              "XRaiseWindow"),
        DL_OPT_ENTRY(g_x11.unmap_window,              "XUnmapWindow"),
        DL_REQ_ENTRY(g_x11.destroy_window,            "XDestroyWindow"),
        DL_REQ_ENTRY(g_x11.store_name,                "XStoreName"),
        DL_REQ_ENTRY(g_x11.intern_atom,               "XInternAtom"),
        DL_OPT_ENTRY(g_x11.intern_atoms,              "XInternAtoms"),
        DL_REQ_ENTRY(g_x11.set_wm_protocols,          "XSetWMProtocols"),
        DL_REQ_ENTRY(g_x11.pending,                   "XPending"),
        DL_REQ_ENTRY(g_x11.next_event,                "XNextEvent"),
        DL_OPT_ENTRY(g_x11.peek_event,                "XPeekEvent"),
        DL_OPT_ENTRY(g_x11.check_typed_event,         "XCheckTypedEvent"),
        DL_REQ_ENTRY(g_x11.flush,                     "XFlush"),
        DL_REQ_ENTRY(g_x11.sync,                      "XSync"),
        DL_REQ_ENTRY(g_x11.create_gc,                 "XCreateGC"),
        DL_REQ_ENTRY(g_x11.free_gc,                   "XFreeGC"),
        DL_REQ_ENTRY(g_x11.create_image,              "XCreateImage"),
        DL_REQ_ENTRY(g_x11.put_image,                 "XPutImage"),
        DL_REQ_ENTRY(g_x11.xfree,                     "XFree"),
        DL_REQ_ENTRY(g_x11.create_font_cursor,        "XCreateFontCursor"),
        DL_REQ_ENTRY(g_x11.define_cursor,             "XDefineCursor"),
        DL_REQ_ENTRY(g_x11.free_cursor,               "XFreeCursor"),
        DL_REQ_ENTRY(g_x11.lookup_keysym,             "XLookupKeysym"),
        DL_REQ_ENTRY(g_x11.lookup_string,             "XLookupString"),
        DL_REQ_ENTRY(g_x11.set_selection_owner,       "XSetSelectionOwner"),
        DL_OPT_ENTRY(g_x11.get_selection_owner,       "XGetSelectionOwner"),
        DL_REQ_ENTRY(g_x11.convert_selection,         "XConvertSelection"),
        DL_REQ_ENTRY(g_x11.change_property,           "XChangeProperty"),
        DL_REQ_ENTRY(g_x11.get_window_property,       "XGetWindowProperty"),
        DL_REQ_ENTRY(g_x11.send_event,                "XSendEvent"),
        DL_REQ_ENTRY(g_x11.connection_number,         "XConnectionNumber"),
        DL_OPT_ENTRY(g_x11.max_request_size,          "XMaxRequestSize"),
        DL_OPT_ENTRY(g_x11.extended_max_request_size, "XExtendedMaxRequestSize"),
        DL_OPT_ENTRY(g_x11.open_im,                   "XOpenIM"),
        DL_OPT_ENTRY(g_x11.create_ic,                 "XCreateIC"),
        DL_OPT_ENTRY(g_x11.set_ic_values,             "XSetICValues"),
        DL_OPT_ENTRY(g_x11.va_create_nested_list,     "XVaCreateNestedList"),
        DL_OPT_ENTRY(g_x11.set_ic_focus,              "XSetICFocus"),
        DL_OPT_ENTRY(g_x11.unset_ic_focus,            "XUnsetICFocus"),
        DL_OPT_ENTRY(g_x11.utf8_reset_ic,             "Xutf8ResetIC"),
        DL_OPT_ENTRY(g_x11.destroy_ic,                "XDestroyIC"),
        DL_OPT_ENTRY(g_x11.close_im,                  "XCloseIM"),
        DL_OPT_ENTRY(g_x11.filter_event,              "XFilterEvent"),
        DL_OPT_ENTRY(g_x11.utf8_lookup_string,        "Xutf8LookupString"),
        DL_OPT_ENTRY(g_x11.translate_coords,          "XTranslateCoordinates"),
        DL_OPT_ENTRY(g_x11.get_window_attributes,     "XGetWindowAttributes"),
        DL_OPT_ENTRY(g_x11.query_pointer,             "XQueryPointer"),
        DL_OPT_ENTRY(g_x11.resource_manager_string,   "XResourceManagerString"),
        DL_OPT_ENTRY(g_x11.move_resize_window,        "XMoveResizeWindow"),
        DL_OPT_ENTRY(g_x11.set_wm_normal_hints,       "XSetWMNormalHints"),
        DL_OPT_ENTRY(g_x11.iconify_window,            "XIconifyWindow"),
        DL_OPT_ENTRY(g_x11.ungrab_pointer,            "XUngrabPointer"),
        DL_OPT_ENTRY(g_x11.set_error_handler,         "XSetErrorHandler"),
        DL_OPT_ENTRY(g_x11.put_back_event,            "XPutBackEvent"),
        DL_OPT_ENTRY(g_x11.delete_property,           "XDeleteProperty"),
    };
    g_x11.ok = dl_load_syms(g_x11.lib, kX11Syms, countof(kX11Syms));

    static const char *const kXextNames[] = {
        "libXext.so.6",
    };
    g_x11.ext_lib = dl_open_any(kXextNames, countof(kXextNames));
    if (g_x11.ext_lib) {
        const DlSym kShmSyms[] = {
            DL_REQ_ENTRY(g_x11.shm_query,          "XShmQueryExtension"),
            DL_OPT_ENTRY(g_x11.shm_get_event_base, "XShmGetEventBase"),
            DL_REQ_ENTRY(g_x11.shm_create_image,   "XShmCreateImage"),
            DL_REQ_ENTRY(g_x11.shm_attach,         "XShmAttach"),
            DL_REQ_ENTRY(g_x11.shm_detach,         "XShmDetach"),
            DL_REQ_ENTRY(g_x11.shm_put_image,      "XShmPutImage"),
        };
        g_x11.has_shm = dl_load_syms(g_x11.ext_lib, kShmSyms, countof(kShmSyms));

        const DlSym kDbeSyms[] = {
            DL_REQ_ENTRY(g_x11.dbe_query,   "XdbeQueryExtension"),
            DL_REQ_ENTRY(g_x11.dbe_alloc,   "XdbeAllocateBackBufferName"),
            DL_REQ_ENTRY(g_x11.dbe_dealloc, "XdbeDeallocateBackBufferName"),
            DL_REQ_ENTRY(g_x11.dbe_swap,    "XdbeSwapBuffers"),
        };
        g_x11.has_dbe = dl_load_syms(g_x11.ext_lib, kDbeSyms, countof(kDbeSyms));
    }

    return g_x11.ok;
}

static b32 x11_ensure_randr_loaded(void) {
    if (g_x11.randr_tried) {
        return g_x11.has_randr;
    }
    g_x11.randr_tried = 1;
    static const char *const kRandrNames[] = { "libXrandr.so.2", "libXrandr.so" };
    g_x11.randr_lib = dl_open_any(kRandrNames, countof(kRandrNames));
    if (g_x11.randr_lib) {
        const DlSym kRrSyms[] = {
            DL_OPT_ENTRY(g_x11.rr_get_res_cur, "XRRGetScreenResourcesCurrent"),
            DL_OPT_ENTRY(g_x11.rr_get_res,     "XRRGetScreenResources"),
            DL_REQ_ENTRY(g_x11.rr_free_res,    "XRRFreeScreenResources"),
            DL_REQ_ENTRY(g_x11.rr_get_crtc,    "XRRGetCrtcInfo"),
            DL_REQ_ENTRY(g_x11.rr_free_crtc,   "XRRFreeCrtcInfo"),
        };
        g_x11.has_randr = dl_load_syms(g_x11.randr_lib, kRrSyms, countof(kRrSyms)) &&
                          (g_x11.rr_get_res_cur != 0 || g_x11.rr_get_res != 0);
    }
    return g_x11.has_randr;
}

static f32 x11_query_refresh_hz(Display *dpy, Window root, Window win, i32 w, i32 h) {
    if (!dpy || !x11_ensure_randr_loaded()) return X11_DEFAULT_REFRESH_HZ;
    int rx = 0;
    int ry = 0;
    Window child = None;
    if (g_x11.translate_coords && win != None) {
        g_x11.translate_coords(dpy, win, root, (int)(w / 2), (int)(h / 2), &rx, &ry, &child);
    }
    X11_RRScreenResources *res = g_x11.rr_get_res_cur
        ? g_x11.rr_get_res_cur(dpy, root)
        : g_x11.rr_get_res(dpy, root);
    if (!res) return X11_DEFAULT_REFRESH_HZ;

    f32 best_hz = 0.0f;
    f32 fallback_hz = 0.0f;
    for (int ci = 0; ci < res->ncrtc; ++ci) {
        X11_RRCrtcInfo *ci_info = g_x11.rr_get_crtc(dpy, res, res->crtcs[ci]);
        if (!ci_info) continue;
        if (ci_info->mode != None && ci_info->width > 0 && ci_info->height > 0) {
            f32 hz = 0.0f;
            for (int mi = 0; mi < res->nmode; ++mi) {
                if (res->modes[mi].id == ci_info->mode) {
                    u64 denom = (u64)res->modes[mi].hTotal * (u64)res->modes[mi].vTotal;
                    if (denom > 0 && res->modes[mi].dotClock > 0) {
                        f64 r = (f64)res->modes[mi].dotClock / (f64)denom;
                        if (r >= X11_MIN_REFRESH_HZ && r <= X11_MAX_REFRESH_HZ) hz = (f32)r;
                    }
                    break;
                }
            }
            if (hz > 0.0f) {
                if (fallback_hz <= 0.0f) fallback_hz = hz;
                if (rx >= ci_info->x && rx < ci_info->x + (int)ci_info->width &&
                    ry >= ci_info->y && ry < ci_info->y + (int)ci_info->height) {
                    best_hz = hz;
                }
            }
        }
        g_x11.rr_free_crtc(ci_info);
        if (best_hz > 0.0f) break;
    }
    g_x11.rr_free_res(res);
    return best_hz > 0.0f ? best_hz : (fallback_hz > 0.0f ? fallback_hz : X11_DEFAULT_REFRESH_HZ);
}

static void x11_query_wm_state(Display *dpy, Window win, Atom atom_state,
                               Atom atom_hidden, Atom atom_max_h, Atom atom_max_v, Atom atom_fs,
                               b32 *out_hidden, b32 *out_maximized, b32 *out_fullscreen) {
    if (out_hidden) *out_hidden = 0;
    if (out_maximized) *out_maximized = 0;
    if (out_fullscreen) *out_fullscreen = 0;
    if (!dpy || win == None || atom_state == None) return;
    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0;
    unsigned long after = 0;
    unsigned char *data = 0;
    if (g_x11.get_window_property(dpy, win, atom_state, 0, X11_PROP_LEN_32, False, XA_ATOM,
                                  &actual_type, &actual_fmt, &nitems, &after, &data) != Success || !data) {
        return;
    }
    b32 max_h = 0;
    b32 max_v = 0;
    if (actual_fmt == X11_PROP_FMT_32) {
        const Atom *atoms = (const Atom *)data;
        for (unsigned long i = 0; i < nitems; ++i) {
            if (atom_hidden != None && atoms[i] == atom_hidden && out_hidden) *out_hidden = 1;
            if (atom_max_h != None && atoms[i] == atom_max_h) max_h = 1;
            if (atom_max_v != None && atoms[i] == atom_max_v) max_v = 1;
            if (atom_fs != None && atoms[i] == atom_fs && out_fullscreen) *out_fullscreen = 1;
        }
    }
    if (out_maximized) *out_maximized = (max_h && max_v) ? 1 : 0;
    g_x11.xfree(data);
}

static void x11_query_frame_extents(Display *dpy, Window win, Atom atom_ext,
                                    i32 *out_left, i32 *out_top) {
    if (out_left) *out_left = 0;
    if (out_top) *out_top = 0;
    if (!dpy || win == None || atom_ext == None) return;
    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0;
    unsigned long after = 0;
    unsigned char *data = 0;
    if (g_x11.get_window_property(dpy, win, atom_ext, 0, X11_FRAME_EXTENTS_LEN, False, XA_CARDINAL,
                                  &actual_type, &actual_fmt, &nitems, &after, &data) != Success || !data) {
        return;
    }
    if (actual_fmt == X11_PROP_FMT_32 && nitems >= X11_FRAME_EXTENTS_LEN) {
        const unsigned long *ext = (const unsigned long *)data;
        if (out_left) *out_left = (i32)ext[0];
        if (out_top)  *out_top  = (i32)ext[2];
    }
    g_x11.xfree(data);
}

static inline unsigned int x11_cursor_shape(OS_Cursor cursor) {
    if (cursor == OS_CURSOR_HAND) return XC_hand2;
    if (cursor == OS_CURSOR_IBEAM) return XC_xterm;
    if (cursor == OS_CURSOR_NS) return XC_sb_v_double_arrow;
    if (cursor == OS_CURSOR_EW) return XC_sb_h_double_arrow;
    if (cursor == OS_CURSOR_SCROLL_UP) return XC_sb_up_arrow;
    if (cursor == OS_CURSOR_SCROLL_DOWN) return XC_sb_down_arrow;
    return XC_left_ptr;
}

static inline OS_Key x11_translate_key(KeySym ks) {
    switch (ks) {
        case XK_BackSpace:                       return OS_KEY_BACKSPACE;
        case XK_Delete:    case XK_KP_Delete:    return OS_KEY_DELETE;
        case XK_Return:    case XK_KP_Enter:     return OS_KEY_RETURN;
        case XK_Escape:                          return OS_KEY_ESCAPE;
        case XK_Tab:       case XK_ISO_Left_Tab: return OS_KEY_TAB;
        case XK_space:                           return OS_KEY_SPACE;
        case XK_Left:      case XK_KP_Left:      return OS_KEY_LEFT;
        case XK_Right:     case XK_KP_Right:     return OS_KEY_RIGHT;
        case XK_Up:        case XK_KP_Up:        return OS_KEY_UP;
        case XK_Down:      case XK_KP_Down:      return OS_KEY_DOWN;
        case XK_Home:      case XK_KP_Home:      return OS_KEY_HOME;
        case XK_End:       case XK_KP_End:       return OS_KEY_END;
        case XK_Page_Up:   case XK_KP_Page_Up:   return OS_KEY_PAGE_UP;
        case XK_Page_Down: case XK_KP_Page_Down: return OS_KEY_PAGE_DOWN;
        case XK_F1:                              return OS_KEY_F1;
        case XK_F2:                              return OS_KEY_F2;
        case XK_F3:                              return OS_KEY_F3;
        case XK_F5:                              return OS_KEY_F5;
        case XK_F7:                              return OS_KEY_F7;
        case XK_F10:                             return OS_KEY_F10;
        case XK_F11:                             return OS_KEY_F11;
        case XK_F12:                             return OS_KEY_F12;
        case XK_plus:  case XK_equal:      case XK_KP_Add:      return OS_KEY_PLUS;
        case XK_minus: case XK_underscore: case XK_KP_Subtract: return OS_KEY_MINUS;
        case XK_0: case XK_KP_0: return OS_KEY_ZERO;
        case XK_1: case XK_KP_1: return OS_KEY_1;
        case XK_2: case XK_KP_2: return OS_KEY_2;
        case XK_3: case XK_KP_3: return OS_KEY_3;
        case XK_4: case XK_KP_4: return OS_KEY_4;
        case XK_5: case XK_KP_5: return OS_KEY_5;
        case XK_6: case XK_KP_6: return OS_KEY_6;
        case XK_7: case XK_KP_7: return OS_KEY_7;
        case XK_8: case XK_KP_8: return OS_KEY_8;
        case XK_9: case XK_KP_9: return OS_KEY_9;
        case XK_slash: case XK_question: case XK_KP_Divide: return OS_KEY_SLASH;
        case XK_backslash: case XK_bar:                     return OS_KEY_BACKSLASH;
        case XK_comma: case XK_less:                        return OS_KEY_COMMA;
        case XK_period: case XK_greater: case XK_KP_Decimal: return OS_KEY_PERIOD;
        case XK_bracketleft:  case XK_braceleft:  return OS_KEY_LBRACKET;
        case XK_bracketright: case XK_braceright: return OS_KEY_RBRACKET;
        case XK_a: case XK_A:    return OS_KEY_A;
        case XK_b: case XK_B:    return OS_KEY_B;
        case XK_c: case XK_C:    return OS_KEY_C;
        case XK_d: case XK_D:    return OS_KEY_D;
        case XK_e: case XK_E:    return OS_KEY_E;
        case XK_f: case XK_F:    return OS_KEY_F;
        case XK_g: case XK_G:    return OS_KEY_G;
        case XK_h: case XK_H:    return OS_KEY_H;
        case XK_i: case XK_I:    return OS_KEY_I;
        case XK_j: case XK_J:    return OS_KEY_J;
        case XK_k: case XK_K:    return OS_KEY_K;
        case XK_l: case XK_L:    return OS_KEY_L;
        case XK_m: case XK_M:    return OS_KEY_M;
        case XK_n: case XK_N:    return OS_KEY_N;
        case XK_o: case XK_O:    return OS_KEY_O;
        case XK_p: case XK_P:    return OS_KEY_P;
        case XK_q: case XK_Q:    return OS_KEY_Q;
        case XK_r: case XK_R:    return OS_KEY_R;
        case XK_s: case XK_S:    return OS_KEY_S;
        case XK_t: case XK_T:    return OS_KEY_T;
        case XK_u: case XK_U:    return OS_KEY_U;
        case XK_v: case XK_V:    return OS_KEY_V;
        case XK_w: case XK_W:    return OS_KEY_W;
        case XK_x: case XK_X:    return OS_KEY_X;
        case XK_y: case XK_Y:    return OS_KEY_Y;
        case XK_z: case XK_Z:    return OS_KEY_Z;
        case X11_KEYSYM_BACK:    return OS_KEY_BACK_NAV;
        case X11_KEYSYM_FWD:     return OS_KEY_FWD_NAV;
        default:                 return OS_KEY_NONE;
    }
}

static inline u32 x11_mods(unsigned int state) {
    u32 m = 0;
    if (state & ShiftMask)   m |= OS_MOD_SHIFT;
    if (state & ControlMask) m |= OS_MOD_CTRL;
    if (state & Mod1Mask)    m |= OS_MOD_ALT;
    return m;
}

static inline i32 x11_map_button(unsigned int b) {
    if (b == 1) return OS_MBTN_LEFT;
    if (b == 2) return OS_MBTN_MIDDLE;
    if (b == X11_BTN_RIGHT) return OS_MBTN_RIGHT;
    if (b == X11_BTN_BACK)  return OS_MBTN_BACK;
    if (b == X11_BTN_FWD)   return OS_MBTN_FWD;
    return -1;
}

static const f64 X11_NSEC_PER_SEC      = 1000000000.0;
static const f64 X11_SEC_PER_NSEC      = 1e-9;
static const f64 X11_MS_PER_SEC        = 1000.0;
static const f64 X11_POLL_MIN_SEC      = 0.001;
static const f64 X11_NANO_MIN_SEC      = 0.00025;
static const f64 X11_VSYNC_MAX_LEAD    = 2.0;
static const f64 X11_VSYNC_RESYNC_FRAC = 0.15;

static inline f64 x11_mono_sec(void) {
    struct timespec ts = {0};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (f64)ts.tv_sec + (f64)ts.tv_nsec * X11_SEC_PER_NSEC;
}

static inline b32 x11_has_compositor(Display *dpy, int screen) {
    if (!dpy || !g_x11.get_selection_owner) return 0;
    char cname[X11_CM_ATOM_CAP];
    cstr_fmt(cname, (isize)sizeof(cname), "_NET_WM_CM_S%d", screen);
    Atom cm = g_x11.intern_atom(dpy, cname, False);
    if (cm == None) return 0;
    return g_x11.get_selection_owner(dpy, cm) != None ? 1 : 0;
}

static inline b32 x11_alloc_dbe_if_needed(Display *dpy, int screen, Window win, XdbeBackBuffer *out_bb) {
    if (!dpy || !out_bb || !g_x11.has_dbe || x11_has_compositor(dpy, screen)) return 0;
    int maj = 0;
    int minv = 0;
    if (!g_x11.dbe_query(dpy, &maj, &minv)) return 0;
    XdbeBackBuffer bb = g_x11.dbe_alloc(dpy, win, XdbeUndefined);
    if (!bb) return 0;
    *out_bb = bb;
    return 1;
}

typedef void (*X11DrainShmFn)(void *ctx);

static inline b32 x11_vsync_drain_events(Display *dpy, X11DrainShmFn drain_shm, void *drain_ctx,
                                         b32 *io_has_motion, XEvent *io_last_motion) {
    if (drain_shm) drain_shm(drain_ctx);
    if (io_has_motion && io_last_motion && g_x11.check_typed_event && g_x11.put_back_event) {
        XEvent mev;
        while (g_x11.check_typed_event(dpy, MotionNotify, &mev)) {
            *io_last_motion = mev;
            *io_has_motion = 1;
        }
        if (drain_shm) drain_shm(drain_ctx);
    }
    return g_x11.pending(dpy) > 0 ? 1 : 0;
}

static inline b32 x11_vsync_poll_has_input(Display *dpy, const struct pollfd *fds, nfds_t nfds,
                                           X11DrainShmFn drain_shm, void *drain_ctx,
                                           b32 *io_has_motion, XEvent *io_last_motion) {
    if (nfds > 1u && fds[1].revents != 0) return 1;
    if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) return 1;
    if (fds[0].revents & POLLIN) {
        if (x11_vsync_drain_events(dpy, drain_shm, drain_ctx, io_has_motion, io_last_motion)) return 1;
    }
    return 0;
}

static inline void x11_vsync_restore_motion(Display *dpy, b32 has_motion, XEvent *last_motion) {
    if (has_motion && last_motion && g_x11.put_back_event) {
        g_x11.put_back_event(dpy, last_motion);
    }
}

static inline b32 x11_wait_vsync_pace(Display *dpy, int wake_fd, f32 hz, f64 frame_anchor_mono,
                                      f64 *io_next_mono, const volatile sig_atomic_t *quit_flag,
                                      X11DrainShmFn drain_shm, void *drain_ctx) {
    if (!dpy || hz <= 1.0f || !io_next_mono) return 0;
    b32 has_motion = 0;
    XEvent last_motion = {0};
    if (x11_vsync_drain_events(dpy, drain_shm, drain_ctx, &has_motion, &last_motion)) {
        x11_vsync_restore_motion(dpy, has_motion, &last_motion);
        return 0;
    }

    struct pollfd fds[2];
    fds[0].fd = g_x11.connection_number(dpy);
    fds[0].events = POLLIN;
    fds[0].revents = 0;
    fds[1].fd = wake_fd;
    fds[1].events = POLLIN;
    fds[1].revents = 0;
    nfds_t nfds = (wake_fd >= 0) ? 2u : 1u;
    if (poll(fds, nfds, 0) > 0 &&
        x11_vsync_poll_has_input(dpy, fds, nfds, drain_shm, drain_ctx, &has_motion, &last_motion)) {
        x11_vsync_restore_motion(dpy, has_motion, &last_motion);
        return 0;
    }

    f64 period = 1.0 / (f64)hz;
    f64 now = x11_mono_sec();
    f64 target = *io_next_mono;
    if (target <= 0.0 ||
        (frame_anchor_mono > 0.0 && target <= frame_anchor_mono) ||
        now - target > period ||
        target - now > period * X11_VSYNC_MAX_LEAD) {
        if (frame_anchor_mono > 0.0 && now >= frame_anchor_mono && (now - frame_anchor_mono) < period) {
            target = frame_anchor_mono + period;
        } else {
            target = now + period;
        }
    }
    *io_next_mono = target;

    while (target > now) {
        if (quit_flag && *quit_flag) {
            x11_vsync_restore_motion(dpy, has_motion, &last_motion);
            return 0;
        }
        f64 rem = target - now;
        if (rem >= X11_POLL_MIN_SEC) {
            int ms = (int)(rem * X11_MS_PER_SEC);
            if (ms < 1) ms = 1;
            int pr = poll(fds, nfds, ms);
            if (pr > 0) {
                if (x11_vsync_poll_has_input(dpy, fds, nfds, drain_shm, drain_ctx,
                                             &has_motion, &last_motion)) {
                    x11_vsync_restore_motion(dpy, has_motion, &last_motion);
                    return 0;
                }
            } else if (pr < 0 && errno != EINTR) {
                break;
            }
            now = x11_mono_sec();
        } else {
            if (poll(fds, nfds, 0) > 0 &&
                x11_vsync_poll_has_input(dpy, fds, nfds, drain_shm, drain_ctx,
                                         &has_motion, &last_motion)) {
                x11_vsync_restore_motion(dpy, has_motion, &last_motion);
                return 0;
            }
            if (rem > X11_NANO_MIN_SEC) {
                time_t sec = (time_t)target;
                long nsec = (long)((target - (f64)sec) * X11_NSEC_PER_SEC);
                if (nsec < 0) nsec = 0;
                if (nsec >= (long)X11_NSEC_PER_SEC) {
                    sec++;
                    nsec -= (long)X11_NSEC_PER_SEC;
                }
                struct timespec abs_ts = { .tv_sec = sec, .tv_nsec = nsec };
                (void)clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &abs_ts, 0);
            }
            now = x11_mono_sec();
            break;
        }
    }
    x11_vsync_restore_motion(dpy, has_motion, &last_motion);
    if (now - target >= period * X11_VSYNC_RESYNC_FRAC) {
        target = now;
    }
    *io_next_mono = target + period;
    return 1;
}
