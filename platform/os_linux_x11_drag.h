#pragma once

/*
 * Linux X11 Window Positioning, Z-Order Hit-Test & Translucent Drag Preview (Pure C11, dlopen-only).
 * Included by platform/os_linux_x11.c.
 */

enum {
    X11_DRAG_MAX_DIM       = 1024,
    X11_DRAG_CLIENT_MAX    = 1024,
    X11_DRAG_OPACITY_92PCT = 0xEB851EB8u,
};

typedef struct {
    Window  win;
    GC      gc;
    u32    *buf;
    i32     buf_cap;
    i32     w;
    i32     h;
    b32     visible;
    Atom    atom_wm_pid;
    Atom    atom_client_stack;
    Atom    atom_win_opacity;
    Atom    atom_win_type;
    Atom    atom_win_type_dnd;
} X11DragState;

static X11DragState g_x11_drag = {0};

static void x11_drag_ensure_atoms(void) {
    if (!g_win.dpy || g_x11_drag.atom_wm_pid != None) return;
    g_x11_drag.atom_wm_pid       = g_x11.intern_atom(g_win.dpy, "_NET_WM_PID", False);
    g_x11_drag.atom_client_stack = g_x11.intern_atom(g_win.dpy, "_NET_CLIENT_LIST_STACKING", False);
    g_x11_drag.atom_win_opacity  = g_x11.intern_atom(g_win.dpy, "_NET_WM_WINDOW_OPACITY", False);
    g_x11_drag.atom_win_type     = g_x11.intern_atom(g_win.dpy, "_NET_WM_WINDOW_TYPE", False);
    g_x11_drag.atom_win_type_dnd = g_x11.intern_atom(g_win.dpy, "_NET_WM_WINDOW_TYPE_DND", False);
}

static void x11_drag_set_wm_pid(void) {
    if (!g_win.dpy || !g_win.win) return;
    x11_drag_ensure_atoms();
    if (g_x11_drag.atom_wm_pid == None) return;
    unsigned long pid_v = (unsigned long)getpid();
    g_x11.change_property(g_win.dpy, g_win.win, g_x11_drag.atom_wm_pid, XA_CARDINAL,
                          X11_PROP_FMT_32, PropModeReplace, (const unsigned char *)&pid_v, 1);
}

static void x11_drag_preview_shutdown(void) {
    if (g_win.dpy) {
        if (g_x11_drag.gc) g_x11.free_gc(g_win.dpy, g_x11_drag.gc);
        if (g_x11_drag.win) g_x11.destroy_window(g_win.dpy, g_x11_drag.win);
    }
    os_mem_free(g_x11_drag.buf);
    mem_zero(&g_x11_drag, sizeof(g_x11_drag));
}

void os_window_set_pos(i32 screen_x, i32 screen_y) {
    if (!g_win.dpy || !g_win.win || !g_x11.move_resize_window) return;
    if (os_window_is_maximized()) os_window_toggle_maximize();
    i32 cur_w = i32_max(X11_WIN_MIN_W, g_win.fb_w);
    i32 cur_h = i32_max(X11_WIN_MIN_H, g_win.fb_h);
    g_x11.move_resize_window(g_win.dpy, g_win.win, (int)screen_x, (int)screen_y,
                             (unsigned int)cur_w, (unsigned int)cur_h);
    g_x11.flush(g_win.dpy);
}

static u32 x11_drag_query_win_pid(Window w) {
    if (!g_win.dpy || !w || g_x11_drag.atom_wm_pid == None) return 0u;
    Atom actual = None;
    int fmt = 0;
    unsigned long nitems = 0;
    unsigned long bytes_after = 0;
    unsigned char *prop = 0;
    u32 pid = 0u;
    if (g_x11.get_window_property(g_win.dpy, w, g_x11_drag.atom_wm_pid, 0, 1, False, XA_CARDINAL,
                                  &actual, &fmt, &nitems, &bytes_after, &prop) == Success &&
        prop && fmt == X11_PROP_FMT_32 && nitems >= 1) {
        pid = (u32)(*(const unsigned long *)prop);
    }
    if (prop) g_x11.xfree(prop);
    return pid;
}

static void x11_drag_query_frame_ext(Window w, i32 *ol, i32 *or_, i32 *ot, i32 *ob) {
    *ol = 0;
    *or_ = 0;
    *ot = 0;
    *ob = 0;
    if (!g_win.dpy || !w || g_win.atom_net_frame_ext == None) return;
    Atom actual = None;
    int fmt = 0;
    unsigned long nitems = 0;
    unsigned long bytes_after = 0;
    unsigned char *prop = 0;
    if (g_x11.get_window_property(g_win.dpy, w, g_win.atom_net_frame_ext, 0, X11_FRAME_EXTENTS_LEN,
                                  False, XA_CARDINAL, &actual, &fmt, &nitems, &bytes_after,
                                  &prop) == Success &&
        prop && fmt == X11_PROP_FMT_32 && nitems >= (unsigned long)X11_FRAME_EXTENTS_LEN) {
        const unsigned long *e = (const unsigned long *)prop;
        *ol = (i32)e[0];
        *or_ = (i32)e[1];
        *ot = (i32)e[2];
        *ob = (i32)e[X11_EWMH_IDX_SRC];
    }
    if (prop) g_x11.xfree(prop);
}

u32 os_window_other_pid_at_screen_pos(i32 screen_x, i32 screen_y) {
    if (!g_win.dpy || !g_x11.get_window_attributes || !g_x11.translate_coords) return 0u;
    x11_drag_ensure_atoms();
    if (g_x11_drag.atom_client_stack == None) return 0u;

    Window root = RootWindow(g_win.dpy, g_win.screen);
    Atom actual = None;
    int fmt = 0;
    unsigned long nitems = 0;
    unsigned long bytes_after = 0;
    unsigned char *prop = 0;
    if (g_x11.get_window_property(g_win.dpy, root, g_x11_drag.atom_client_stack, 0,
                                  X11_DRAG_CLIENT_MAX, False, XA_WINDOW, &actual, &fmt, &nitems,
                                  &bytes_after, &prop) != Success || !prop || fmt != X11_PROP_FMT_32) {
        if (prop) g_x11.xfree(prop);
        return 0u;
    }

    const Window *wins = (const Window *)prop;
    u32 hit_pid = 0u;
    for (isize i = (isize)nitems - 1; i >= 0; --i) {
        Window w = wins[i];
        if (!w || w == g_win.win || w == g_x11_drag.win) continue;
        XWindowAttributes attr = {0};
        if (!g_x11.get_window_attributes(g_win.dpy, w, &attr) || attr.map_state != IsViewable) continue;
        int rx = 0;
        int ry = 0;
        Window child = None;
        if (!g_x11.translate_coords(g_win.dpy, w, root, 0, 0, &rx, &ry, &child)) continue;
        i32 fl = 0;
        i32 fr = 0;
        i32 ft = 0;
        i32 fb = 0;
        x11_drag_query_frame_ext(w, &fl, &fr, &ft, &fb);
        i32 wx0 = (i32)rx - fl;
        i32 wy0 = (i32)ry - ft;
        i32 wx1 = (i32)rx + (i32)attr.width + fr;
        i32 wy1 = (i32)ry + (i32)attr.height + fb;
        if (screen_x >= wx0 && screen_x < wx1 && screen_y >= wy0 && screen_y < wy1) {
            hit_pid = x11_drag_query_win_pid(w);
            break;
        }
    }
    g_x11.xfree(prop);
    return hit_pid;
}

b32 os_drag_preview_show(i32 screen_x, i32 screen_y, i32 w, i32 h, const u32 *bgra_pixels) {
    if (!g_win.dpy || !bgra_pixels || w <= 0 || h <= 0 ||
        w > X11_DRAG_MAX_DIM || h > X11_DRAG_MAX_DIM) {
        return 0;
    }
    x11_drag_ensure_atoms();
    Window root = RootWindow(g_win.dpy, g_win.screen);
    if (!g_x11_drag.win) {
        g_x11_drag.win = g_x11.create_simple_window(g_win.dpy, root, (int)screen_x, (int)screen_y,
                                                    (unsigned int)w, (unsigned int)h, 0, 0, 0);
        if (!g_x11_drag.win) return 0;
        if (g_x11.change_window_attributes) {
            XSetWindowAttributes swa = {0};
            swa.override_redirect = True;
            swa.save_under = True;
            g_x11.change_window_attributes(g_win.dpy, g_x11_drag.win,
                                           CWOverrideRedirect | CWSaveUnder, &swa);
        }
        if (g_x11_drag.atom_win_opacity != None) {
            unsigned long op = (unsigned long)X11_DRAG_OPACITY_92PCT;
            g_x11.change_property(g_win.dpy, g_x11_drag.win, g_x11_drag.atom_win_opacity,
                                  XA_CARDINAL, X11_PROP_FMT_32, PropModeReplace,
                                  (const unsigned char *)&op, 1);
        }
        if (g_x11_drag.atom_win_type != None && g_x11_drag.atom_win_type_dnd != None) {
            g_x11.change_property(g_win.dpy, g_x11_drag.win, g_x11_drag.atom_win_type,
                                  XA_ATOM, X11_PROP_FMT_32, PropModeReplace,
                                  (const unsigned char *)&g_x11_drag.atom_win_type_dnd, 1);
        }
        XGCValues gcv = {0};
        gcv.graphics_exposures = False;
        g_x11_drag.gc = g_x11.create_gc(g_win.dpy, g_x11_drag.win, GCGraphicsExposures, &gcv);
    }

    i32 need = w * h;
    if (need > g_x11_drag.buf_cap) {
        u32 *nb = (u32 *)os_mem_alloc((usize)need * sizeof(u32));
        if (!nb) return 0;
        os_mem_free(g_x11_drag.buf);
        g_x11_drag.buf = nb;
        g_x11_drag.buf_cap = need;
    }
    for (i32 i = 0; i < need; ++i) {
        g_x11_drag.buf[i] = (bgra_pixels[i] & X11_XRGB_RGB_MASK) | X11_XRGB_ALPHA_MASK;
    }

    g_x11_drag.w = w;
    g_x11_drag.h = h;
    if (g_x11.move_resize_window) {
        g_x11.move_resize_window(g_win.dpy, g_x11_drag.win, (int)screen_x, (int)screen_y,
                                 (unsigned int)w, (unsigned int)h);
    }
    if (!g_x11_drag.visible) {
        if (g_x11.map_raised) g_x11.map_raised(g_win.dpy, g_x11_drag.win);
        else g_x11.map_window(g_win.dpy, g_x11_drag.win);
        g_x11_drag.visible = 1;
    } else if (g_x11.raise_window) {
        g_x11.raise_window(g_win.dpy, g_x11_drag.win);
    }

    Visual *vis = DefaultVisual(g_win.dpy, g_win.screen);
    unsigned int depth = (unsigned int)DefaultDepth(g_win.dpy, g_win.screen);
    XImage *img = g_x11.create_image(g_win.dpy, vis, depth, ZPixmap, 0, (char *)g_x11_drag.buf,
                                     (unsigned int)w, (unsigned int)h, X11_IMAGE_BPP, 0);
    if (img && g_x11_drag.gc) {
        g_x11.put_image(g_win.dpy, g_x11_drag.win, g_x11_drag.gc, img, 0, 0, 0, 0,
                        (unsigned int)w, (unsigned int)h);
        img->data = 0;
        XDestroyImage(img);
    }
    g_x11.flush(g_win.dpy);
    return 1;
}

void os_drag_preview_move(i32 screen_x, i32 screen_y) {
    if (!g_win.dpy || !g_x11_drag.win || !g_x11_drag.visible || !g_x11.move_resize_window) return;
    g_x11.move_resize_window(g_win.dpy, g_x11_drag.win, (int)screen_x, (int)screen_y,
                             (unsigned int)g_x11_drag.w, (unsigned int)g_x11_drag.h);
    g_x11.flush(g_win.dpy);
}

void os_drag_preview_hide(void) {
    if (!g_win.dpy || !g_x11_drag.win || !g_x11_drag.visible) return;
    if (g_x11.unmap_window) g_x11.unmap_window(g_win.dpy, g_x11_drag.win);
    g_x11_drag.visible = 0;
    g_x11.flush(g_win.dpy);
}
