#pragma once

/*
 * platform/os_linux_xdnd_src.h — Linux X11 Xdnd v5 Drag Source (Text + File/Image, Copy-only).
 * Included from platform/os_linux_xdnd.h after g_xdnd, g_win, g_x11, and x11_clip_send_payload.
 */

enum {
    X11_XDND_SRC_MAX_TYPES   = 6,
    X11_XDND_SRC_INLINE_MAX  = 3,
    X11_XDND_SRC_TARGETS_CAP = 8,
    X11_XDND_MAX_TREE_DEPTH  = 32,
    X11_XDND_MAX_IMG_BYTES   = 32 * 1024 * 1024,
    X11_XDND_VER_SHIFT       = 24,
    X11_XDND_COORD_SHIFT     = 16,
    X11_XDND_COORD_MASK      = 0xFFFF,
    X11_XDND_POLL_MS         = 20,
    X11_XDND_URI_OVERHEAD    = 16,
    X11_XDND_URI_EXPANSION   = 3,
    X11_XDND_HEX_MASK        = 0x0F,
    X11_XDND_IDX_L2          = 2,
    X11_XDND_IDX_L3          = 3,
    X11_XDND_IDX_L4          = 4,
};

static const f64 X11_XDND_DROP_TIMEOUT_SEC = 1.5;

typedef u8 X11XdndSrcKind;
enum { X11_XDND_SRC_NONE = 0, X11_XDND_SRC_TEXT = 1, X11_XDND_SRC_FILE = 2 };

typedef int  (*X11GrabPointerFn)(Display *, Window, Bool, unsigned int, int, int, Window, Cursor, Time);
typedef Bool (*X11QueryPointerFn)(Display *, Window, Window *, Window *,
                                  int *, int *, int *, int *, unsigned int *);

static struct {
    X11GrabPointerFn  grab_pointer;
    X11QueryPointerFn query_pointer;
    b32               syms_tried;
    struct {
        X11XdndSrcKind kind;
        u8            *text_data;
        isize          text_len;
        u8            *uri_data;
        isize          uri_len;
        u8            *img_data;
        isize          img_len;
        Atom           img_atom;
        Atom           types[X11_XDND_SRC_MAX_TYPES];
        i32            type_count;
    } cur;
} g_xdnd_src;

static void x11_xdnd_src_free(void) {
    os_mem_free(g_xdnd_src.cur.text_data);
    os_mem_free(g_xdnd_src.cur.uri_data);
    os_mem_free(g_xdnd_src.cur.img_data);
    mem_zero(&g_xdnd_src.cur, sizeof(g_xdnd_src.cur));
}

static b32 x11_xdnd_src_load_syms(void) {
    if (!g_xdnd_src.syms_tried && g_x11.lib) {
        g_xdnd_src.syms_tried = 1;
        const DlSym kSrcSyms[] = {
            DL_OPT_ENTRY(g_xdnd_src.grab_pointer,  "XGrabPointer"),
            DL_OPT_ENTRY(g_xdnd_src.query_pointer, "XQueryPointer"),
        };
        dl_load_syms(g_x11.lib, kSrcSyms, countof(kSrcSyms));
    }
    return (g_xdnd_src.grab_pointer && g_x11.translate_coords && g_x11.ungrab_pointer) ? 1 : 0;
}

static void x11_xdnd_src_add_type(Atom a) {
    if (a == None || g_xdnd_src.cur.type_count >= X11_XDND_SRC_MAX_TYPES) return;
    for (i32 i = 0; i < g_xdnd_src.cur.type_count; ++i) {
        if (g_xdnd_src.cur.types[i] == a) return;
    }
    g_xdnd_src.cur.types[g_xdnd_src.cur.type_count++] = a;
}

static void x11_xdnd_handle_selection_clear(const XSelectionClearEvent *ev) {
    if (ev && g_xdnd.atom_selection != None && ev->selection == g_xdnd.atom_selection) {
        x11_xdnd_src_free();
    }
}

static b32 x11_xdnd_handle_selection_request(const XSelectionRequestEvent *req) {
    if (!req || g_xdnd.atom_selection == None || req->selection != g_xdnd.atom_selection) return 0;

    XSelectionEvent resp = {
        .type = SelectionNotify, .display = req->display, .requestor = req->requestor,
        .selection = req->selection, .target = req->target, .time = req->time, .property = None,
    };
    Atom prop = (req->property != None) ? req->property : req->target;
    const u8 *src = 0;
    isize slen = 0;

    if (req->target == g_win.atom_targets && g_xdnd_src.cur.kind != X11_XDND_SRC_NONE) {
        Atom targets[X11_XDND_SRC_TARGETS_CAP];
        int nt = 0;
        targets[nt++] = g_win.atom_targets;
        for (i32 i = 0; i < g_xdnd_src.cur.type_count && nt < X11_XDND_SRC_TARGETS_CAP; ++i) {
            targets[nt++] = g_xdnd_src.cur.types[i];
        }
        g_x11.change_property(g_win.dpy, req->requestor, prop, XA_ATOM, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)targets, nt);
        resp.property = prop;
    } else if (g_xdnd.atom_uri_list != None && req->target == g_xdnd.atom_uri_list) {
        src = g_xdnd_src.cur.uri_data;
        slen = g_xdnd_src.cur.uri_len;
    } else if (g_xdnd_src.cur.img_atom != None &&
               (req->target == g_xdnd_src.cur.img_atom ||
                (g_xdnd_src.cur.img_atom == g_xdnd.atom_image_jpeg &&
                 g_win.atom_image_jpg != None && req->target == g_win.atom_image_jpg))) {
        src = g_xdnd_src.cur.img_data;
        slen = g_xdnd_src.cur.img_len;
    } else if ((g_xdnd.atom_utf8_string != None && req->target == g_xdnd.atom_utf8_string) ||
               (g_xdnd.atom_text_plain_utf8 != None && req->target == g_xdnd.atom_text_plain_utf8) ||
               (g_xdnd.atom_text_plain != None && req->target == g_xdnd.atom_text_plain) ||
               req->target == XA_STRING) {
        src = g_xdnd_src.cur.text_data;
        slen = g_xdnd_src.cur.text_len;
    }
    if (src && slen > 0 && x11_clip_send_payload(req, prop, src, slen)) resp.property = prop;

    g_x11.send_event(g_win.dpy, req->requestor, False, 0, (XEvent *)&resp);
    g_x11.flush(g_win.dpy);
    return 1;
}

static i32 x11_xdnd_query_aware_ver(Window w) {
    if (!g_win.dpy || w == None || g_xdnd.atom_aware == None) return 0;
    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, after = 0;
    unsigned char *data = 0;
    i32 ver = 0;
    g_x11_last_err = 0;
    if (g_x11.get_window_property(g_win.dpy, w, g_xdnd.atom_aware, 0, 1, False, AnyPropertyType,
                                  &actual_type, &actual_fmt, &nitems, &after, &data) == Success && data) {
        if (actual_fmt == X11_PROP_FMT_32 && nitems >= 1) {
            unsigned long v = *(const unsigned long *)data;
            if (v > 0) ver = (v > (unsigned long)X11_XDND_VERSION) ? X11_XDND_VERSION : (i32)v;
        }
        g_x11.xfree(data);
    }
    return ver;
}

static Window x11_xdnd_find_target(i32 rx, i32 ry, i32 *out_ver) {
    if (out_ver) *out_ver = 0;
    if (!g_win.dpy || !g_x11.translate_coords) return None;
    Window root = RootWindow(g_win.dpy, g_win.screen);
    Window cur = root, best = None;
    i32 best_ver = 0;
    for (i32 depth = 0; depth < X11_XDND_MAX_TREE_DEPTH; ++depth) {
        int dx = 0, dy = 0;
        Window child = None;
        g_x11_last_err = 0;
        if (!g_x11.translate_coords(g_win.dpy, root, cur, (int)rx, (int)ry, &dx, &dy, &child) ||
            child == None || g_x11_last_err != 0) {
            break;
        }
        if (child == g_win.win) {
            best = None;
            best_ver = 0;
            break;
        }
        i32 ver = x11_xdnd_query_aware_ver(child);
        if (ver > 0) {
            best = child;
            best_ver = ver;
        }
        cur = child;
    }
    if (out_ver) *out_ver = best_ver;
    return best;
}

static void x11_xdnd_send_msg(Window target, Atom msg_type, long l1, long l2, long l3, long l4) {
    if (!g_win.dpy || target == None || msg_type == None) return;
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = target;
    ev.xclient.message_type = msg_type;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = (long)g_win.win;
    ev.xclient.data.l[1] = l1;
    ev.xclient.data.l[X11_XDND_IDX_L2] = l2;
    ev.xclient.data.l[X11_XDND_IDX_L3] = l3;
    ev.xclient.data.l[X11_XDND_IDX_L4] = l4;
    g_x11.send_event(g_win.dpy, target, False, NoEventMask, &ev);
    g_x11.flush(g_win.dpy);
}

static void x11_xdnd_send_enter(Window target, i32 ver) {
    i32 use_ver = (ver > 0 && ver < X11_XDND_VERSION) ? ver : X11_XDND_VERSION;
    long flags = ((long)use_ver << X11_XDND_VER_SHIFT) |
                 (g_xdnd_src.cur.type_count > X11_XDND_SRC_INLINE_MAX ? 1L : 0L);
    long t0 = g_xdnd_src.cur.type_count > 0 ? (long)g_xdnd_src.cur.types[0] : (long)None;
    long t1 = g_xdnd_src.cur.type_count > 1 ? (long)g_xdnd_src.cur.types[1] : (long)None;
    long t2 = g_xdnd_src.cur.type_count > X11_XDND_IDX_L2 ? (long)g_xdnd_src.cur.types[X11_XDND_IDX_L2] : (long)None;
    x11_xdnd_send_msg(target, g_xdnd.atom_enter, flags, t0, t1, t2);
}

static void x11_xdnd_send_position(Window target, i32 rx, i32 ry, Time ts) {
    long xy = (((long)((u32)rx & (u32)X11_XDND_COORD_MASK)) << X11_XDND_COORD_SHIFT) |
              ((long)((u32)ry & (u32)X11_XDND_COORD_MASK));
    x11_xdnd_send_msg(target, g_xdnd.atom_position, 0L, xy,
                      (long)(ts ? ts : CurrentTime), (long)g_xdnd.atom_action_copy);
}

static void x11_xdnd_poll_wait(void) {
    struct pollfd pfd;
    pfd.fd = g_x11.connection_number(g_win.dpy);
    pfd.events = POLLIN;
    pfd.revents = 0;
    poll(&pfd, 1u, X11_XDND_POLL_MS);
}

static void x11_xdnd_dispatch_aux(const XEvent *ev) {
    if (ev->type == SelectionRequest) {
        if (!x11_xdnd_handle_selection_request(&ev->xselectionrequest)) {
            x11_handle_selection_request(&ev->xselectionrequest);
        }
    } else if (ev->type == PropertyNotify) {
        x11_incr_on_property_delete(&ev->xproperty);
    } else if (ev->type == Expose) {
        g_win.exposed = 1;
    }
}

static b32 x11_xdnd_pump_finished(Window target) {
    f64 deadline = os_now_sec() + X11_XDND_DROP_TIMEOUT_SEC;
    b32 finished = 0;
    while (!finished && !g_sig_quit && os_now_sec() < deadline) {
        while (g_x11.pending(g_win.dpy) > 0) {
            XEvent ev;
            g_x11.next_event(g_win.dpy, &ev);
            if (ev.type == ClientMessage &&
                ev.xclient.message_type == g_xdnd.atom_finished &&
                (Window)ev.xclient.data.l[0] == target) {
                finished = 1;
                break;
            }
            x11_xdnd_dispatch_aux(&ev);
        }
        if (!finished) x11_xdnd_poll_wait();
    }
    return 1;
}

static b32 x11_xdnd_run_drag(void) {
    if (!g_win.dpy || !g_win.win || g_xdnd.atom_selection == None ||
        g_xdnd_src.cur.type_count <= 0 || !x11_xdnd_src_load_syms()) {
        return 0;
    }

    if (g_xdnd.atom_type_list != None && g_xdnd_src.cur.type_count > X11_XDND_SRC_INLINE_MAX) {
        g_x11.change_property(g_win.dpy, g_win.win, g_xdnd.atom_type_list, XA_ATOM, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)g_xdnd_src.cur.types,
                              (int)g_xdnd_src.cur.type_count);
    }

    Time own_time = g_win.last_event_time ? g_win.last_event_time : CurrentTime;
    g_x11.set_selection_owner(g_win.dpy, g_xdnd.atom_selection, g_win.win, own_time);
    g_x11.flush(g_win.dpy);

    if (!g_win.cursors[OS_CURSOR_HAND]) {
        g_win.cursors[OS_CURSOR_HAND] = g_x11.create_font_cursor(g_win.dpy, XC_hand2);
    }
    int gr = g_xdnd_src.grab_pointer(g_win.dpy, g_win.win, False,
                                     ButtonReleaseMask | PointerMotionMask,
                                     GrabModeAsync, GrabModeAsync, None,
                                     g_win.cursors[OS_CURSOR_HAND], CurrentTime);
    if (gr != GrabSuccess) return 0;

    Window cur_target = None;
    b32 target_accepted = 0, released = 0, canceled = 0;
    Time drop_time = CurrentTime;

    if (g_xdnd_src.query_pointer) {
        Window rr = None, cr = None;
        int rx = 0, ry = 0, wx = 0, wy = 0;
        unsigned int pmask = 0;
        if (g_xdnd_src.query_pointer(g_win.dpy, RootWindow(g_win.dpy, g_win.screen),
                                     &rr, &cr, &rx, &ry, &wx, &wy, &pmask) &&
            (pmask & Button1Mask) == 0) {
            canceled = 1;
        }
    }

    while (!released && !canceled && !g_sig_quit) {
        b32 have_motion = 0;
        i32 last_rx = 0, last_ry = 0;
        Time last_mt = CurrentTime;

        while (g_x11.pending(g_win.dpy) > 0) {
            XEvent ev;
            g_x11.next_event(g_win.dpy, &ev);
            if (ev.type == MotionNotify) {
                if (!ev.xmotion.send_event && ev.xmotion.time != CurrentTime) g_win.last_event_time = ev.xmotion.time;
                last_rx = (i32)ev.xmotion.x_root;
                last_ry = (i32)ev.xmotion.y_root;
                last_mt = ev.xmotion.time;
                have_motion = 1;
            } else if (ev.type == ButtonRelease) {
                if (!ev.xbutton.send_event && ev.xbutton.time != CurrentTime) g_win.last_event_time = ev.xbutton.time;
                if (ev.xbutton.button == Button1) {
                    drop_time = ev.xbutton.time;
                    released = 1;
                    break;
                }
            } else if (ev.type == KeyPress && g_x11.lookup_keysym(&ev.xkey, 0) == XK_Escape) {
                canceled = 1;
                break;
            } else if (ev.type == ClientMessage) {
                if (ev.xclient.message_type == g_xdnd.atom_status &&
                    (Window)ev.xclient.data.l[0] == cur_target) {
                    target_accepted = ((ev.xclient.data.l[1] & 1L) != 0) ? 1 : 0;
                } else if ((Atom)ev.xclient.data.l[0] == g_win.wm_delete) {
                    g_win.running = 0;
                    canceled = 1;
                    break;
                }
            } else {
                x11_xdnd_dispatch_aux(&ev);
            }
        }

        if (have_motion && !released && !canceled) {
            i32 tver = 0;
            Window tgt = x11_xdnd_find_target(last_rx, last_ry, &tver);
            if (tgt != cur_target) {
                if (cur_target != None) x11_xdnd_send_msg(cur_target, g_xdnd.atom_leave, 0L, 0L, 0L, 0L);
                cur_target = tgt;
                target_accepted = 0;
                if (cur_target != None) x11_xdnd_send_enter(cur_target, tver);
            }
            if (cur_target != None) x11_xdnd_send_position(cur_target, last_rx, last_ry, last_mt);
        }

        if (!released && !canceled && g_x11.pending(g_win.dpy) == 0) x11_xdnd_poll_wait();
    }

    g_x11.ungrab_pointer(g_win.dpy, CurrentTime);
    g_x11.flush(g_win.dpy);
    g_win.clear_btn_down = 1;

    if (released && cur_target != None && target_accepted) {
        x11_xdnd_send_msg(cur_target, g_xdnd.atom_drop, 0L, (long)(drop_time ? drop_time : CurrentTime), 0L, 0L);
        return x11_xdnd_pump_finished(cur_target);
    }
    if (cur_target != None) x11_xdnd_send_msg(cur_target, g_xdnd.atom_leave, 0L, 0L, 0L, 0L);
    return 0;
}

static u8 *x11_xdnd_encode_file_uri(const char *abs_path, isize *out_len) {
    static const char kHexDigits[] = "0123456789ABCDEF";
    static const char kScheme[] = "file://";
    isize plen = cstr_len(abs_path);
    if (plen <= 0) return 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)X11_XDND_URI_OVERHEAD + (usize)plen * (usize)X11_XDND_URI_EXPANSION);
    if (!buf) return 0;
    isize n = X11_XDND_FILE_SCHEME_LEN;
    mem_copy(buf, kScheme, (usize)X11_XDND_FILE_SCHEME_LEN);
    for (isize i = 0; i < plen; ++i) {
        u8 c = (u8)abs_path[i];
        if (ascii_is_alnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
            buf[n++] = c;
        } else {
            buf[n++] = '%';
            buf[n++] = (u8)kHexDigits[(c >> X11_XDND_HEX_SHIFT) & X11_XDND_HEX_MASK];
            buf[n++] = (u8)kHexDigits[c & X11_XDND_HEX_MASK];
        }
    }
    buf[n++] = '\r';
    buf[n++] = '\n';
    buf[n] = 0;
    if (out_len) *out_len = n;
    return buf;
}

b32 os_window_begin_drag_text(Str utf8_text) {
    if (!g_win.dpy || !g_win.win || !utf8_text.data || utf8_text.len <= 0) return 0;
    x11_xdnd_src_free();
    u8 *copy = (u8 *)os_mem_alloc((usize)utf8_text.len + 1u);
    if (!copy) return 0;
    mem_copy(copy, utf8_text.data, (usize)utf8_text.len);
    copy[utf8_text.len] = 0;

    g_xdnd_src.cur.kind = X11_XDND_SRC_TEXT;
    g_xdnd_src.cur.text_data = copy;
    g_xdnd_src.cur.text_len = utf8_text.len;
    x11_xdnd_src_add_type(g_xdnd.atom_utf8_string);
    x11_xdnd_src_add_type(g_xdnd.atom_text_plain_utf8);
    x11_xdnd_src_add_type(g_xdnd.atom_text_plain);
    x11_xdnd_src_add_type(XA_STRING);
    return x11_xdnd_run_drag();
}

b32 os_window_begin_drag_file(const char *abs_path) {
    if (!g_win.dpy || !g_win.win || !abs_path || !abs_path[0]) return 0;
    isize plen = cstr_len(abs_path);
    x11_xdnd_src_free();

    isize ulen = 0;
    u8 *uri = x11_xdnd_encode_file_uri(abs_path, &ulen);
    u8 *path_copy = (u8 *)os_mem_alloc((usize)plen + 1u);
    if (!uri || ulen <= 0 || !path_copy) {
        os_mem_free(uri);
        os_mem_free(path_copy);
        return 0;
    }
    mem_copy(path_copy, abs_path, (usize)plen);
    path_copy[plen] = 0;

    g_xdnd_src.cur.kind = X11_XDND_SRC_FILE;
    g_xdnd_src.cur.uri_data = uri;
    g_xdnd_src.cur.uri_len = ulen;
    g_xdnd_src.cur.text_data = path_copy;
    g_xdnd_src.cur.text_len = plen;
    x11_xdnd_src_add_type(g_xdnd.atom_uri_list);

    Str pstr = str_make(abs_path, plen);
    Atom want_img = None;
    if (str_ends_with_nocase(pstr, STR(".png"))) want_img = g_xdnd.atom_image_png;
    else if (str_ends_with_nocase(pstr, STR(".jpg")) || str_ends_with_nocase(pstr, STR(".jpeg"))) {
        want_img = g_xdnd.atom_image_jpeg;
    }
    if (want_img != None) {
        u8 *raw = 0;
        isize raw_len = 0;
        if (os_fs_read_file(abs_path, X11_XDND_MAX_IMG_BYTES, &raw, &raw_len) && raw && raw_len > 0) {
            g_xdnd_src.cur.img_data = raw;
            g_xdnd_src.cur.img_len = raw_len;
            g_xdnd_src.cur.img_atom = want_img;
            x11_xdnd_src_add_type(want_img);
        } else {
            os_mem_free(raw);
        }
    }
    x11_xdnd_src_add_type(g_xdnd.atom_utf8_string);
    return x11_xdnd_run_drag();
}
