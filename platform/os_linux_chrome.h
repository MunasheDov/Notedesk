#pragma once

/*
 * platform/os_linux_chrome.h — Linux X11 Client-Side Decorations (_MOTIF_WM_HINTS + _NET_WM_MOVERESIZE).
 * Included by platform/os_linux_x11.c so each file stays cleanly under 1,000 LOC.
 */

enum {
    X11_RESIZE_EDGE       = 5,
    X11_RESIZE_CORNER     = 12,
    X11_MR_TOPLEFT        = 0,
    X11_MR_TOP            = 1,
    X11_MR_TOPRIGHT       = 2,
    X11_MR_RIGHT          = 3,
    X11_MR_BOTTOMRIGHT    = 4,
    X11_MR_BOTTOM         = 5,
    X11_MR_BOTTOMLEFT     = 6,
    X11_MR_LEFT           = 7,
    X11_MOVERESIZE_MOVE   = 8,
    X11_MWM_HINTS_LEN     = 5,
    X11_MWM_HINTS_DECOR   = 2,
    X11_DBLCLK_MS         = 400,
    X11_DBLCLK_DIST       = 6,
    X11_MR_IDX_DIR        = 2,
    X11_MR_IDX_BTN        = 3,
    X11_MR_IDX_SRC        = 4,
    X11_WAIT_FD_CAP       = 3,
    X11_WA_PROP_WORDS     = 4,
    X11_WA_IDX_W          = 2,
    X11_WA_IDX_H          = 3,
    X11_WA_MAX_W          = 2560,
    X11_WA_MAX_H          = 1600,
    X11_WA_ASPECT_NUM     = 9,
    X11_WA_ASPECT_DEN     = 22,
};

void os_window_set_extra_wait_fd_ex(i32 fd, b32 want_write) {
    g_win.extra_wait_fd = (fd >= 0) ? (int)fd : -1;
    g_win.extra_wait_write = (fd >= 0 && want_write) ? 1 : 0;
}

void os_window_set_extra_wait_fd(i32 fd) {
    os_window_set_extra_wait_fd_ex(fd, 0);
}

static nfds_t x11_build_wait_fds(struct pollfd fds[X11_WAIT_FD_CAP]) {
    nfds_t n = 0;
    fds[n].fd = g_x11.connection_number(g_win.dpy);
    fds[n].events = POLLIN;
    fds[n].revents = 0;
    n++;
    if (g_win.wake_pipe[0] >= 0) {
        fds[n].fd = g_win.wake_pipe[0];
        fds[n].events = POLLIN;
        fds[n].revents = 0;
        n++;
    }
    if (g_win.extra_wait_fd >= 0) {
        fds[n].fd = g_win.extra_wait_fd;
        fds[n].events = (short)(POLLIN | (g_win.extra_wait_write ? POLLOUT : 0));
        fds[n].revents = 0;
        n++;
    }
    return n;
}

static void x11_mark_shm_complete(const XShmCompletionEvent *sev) {
    for (i32 i = 0; i < 2; ++i) {
        if (g_win.fb[i].using_shm && g_win.fb[i].shm_info.shmseg == sev->shmseg) {
            g_win.fb[i].in_flight = 0;
        }
    }
}

static void x11_drain_shm_completions(void *ctx) {
    (void)ctx;
    if (!g_win.dpy || g_win.shm_completion_type <= 0 || !g_x11.check_typed_event) return;
    XEvent ev;
    while (g_x11.check_typed_event(g_win.dpy, g_win.shm_completion_type, &ev)) {
        x11_mark_shm_complete((const XShmCompletionEvent *)&ev);
    }
}

static void x11_apply_motif_borderless(void) {
    if (!g_win.dpy || !g_win.win || g_win.atom_motif_wm_hints == None) return;
    unsigned long hints[X11_MWM_HINTS_LEN] = { X11_MWM_HINTS_DECOR, 0, 0, 0, 0 };
    g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_motif_wm_hints,
                          g_win.atom_motif_wm_hints, X11_PROP_FMT_32,
                          PropModeReplace, (const unsigned char *)hints, X11_MWM_HINTS_LEN);
}

static i32 x11_hit_resize_edge(i32 x, i32 y) {
    if (!g_win.custom_chrome || g_win.maximized || g_win.fullscreen) return IDX_NONE;
    if (g_win.fb_w <= 0 || g_win.fb_h <= 0) return IDX_NONE;
    b32 left   = (x >= 0 && x < X11_RESIZE_EDGE);
    b32 right  = (x < g_win.fb_w && x >= g_win.fb_w - X11_RESIZE_EDGE);
    b32 top    = (y >= 0 && y < X11_RESIZE_EDGE);
    b32 bottom = (y < g_win.fb_h && y >= g_win.fb_h - X11_RESIZE_EDGE);
    if (!left && !right && !top && !bottom) return IDX_NONE;

    b32 c_left   = (x < X11_RESIZE_CORNER);
    b32 c_right  = (x >= g_win.fb_w - X11_RESIZE_CORNER);
    b32 c_top    = (y < X11_RESIZE_CORNER);
    b32 c_bottom = (y >= g_win.fb_h - X11_RESIZE_CORNER);
    if ((top && c_left) || (left && c_top)) return X11_MR_TOPLEFT;
    if ((top && c_right) || (right && c_top)) return X11_MR_TOPRIGHT;
    if ((bottom && c_right) || (right && c_bottom)) return X11_MR_BOTTOMRIGHT;
    if ((bottom && c_left) || (left && c_bottom)) return X11_MR_BOTTOMLEFT;
    if (top) return X11_MR_TOP;
    if (right) return X11_MR_RIGHT;
    if (bottom) return X11_MR_BOTTOM;
    return X11_MR_LEFT;
}

static void x11_chrome_update_cursor(i32 x, i32 y) {
    static const unsigned int kResizeShapes[X11_RESIZE_DIR_COUNT] = {
        XC_top_left_corner, XC_top_side, XC_top_right_corner, XC_right_side,
        XC_bottom_right_corner, XC_bottom_side, XC_bottom_left_corner, XC_left_side,
    };
    if (!g_win.dpy || !g_win.win) return;
    i32 dir = x11_hit_resize_edge(x, y);
    if (dir == g_win.resize_cursor_dir) return;
    g_win.resize_cursor_dir = dir;
    if (dir >= 0 && dir < X11_RESIZE_DIR_COUNT) {
        if (!g_win.resize_cursors[dir]) {
            g_win.resize_cursors[dir] = g_x11.create_font_cursor(g_win.dpy, kResizeShapes[dir]);
        }
        g_x11.define_cursor(g_win.dpy, g_win.win, g_win.resize_cursors[dir]);
    } else {
        if (!g_win.cursors[g_win.cur_cursor]) {
            g_win.cursors[g_win.cur_cursor] = g_x11.create_font_cursor(g_win.dpy, x11_cursor_shape(g_win.cur_cursor));
        }
        g_x11.define_cursor(g_win.dpy, g_win.win, g_win.cursors[g_win.cur_cursor]);
    }
}

static void x11_send_moveresize(int x_root, int y_root, long dir) {
    if (!g_win.dpy || !g_win.win || g_win.atom_net_wm_moveresize == None) return;
    if (g_x11.ungrab_pointer) g_x11.ungrab_pointer(g_win.dpy, CurrentTime);
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = g_win.win;
    ev.xclient.message_type = g_win.atom_net_wm_moveresize;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = (long)x_root;
    ev.xclient.data.l[1] = (long)y_root;
    ev.xclient.data.l[X11_MR_IDX_DIR] = dir;
    ev.xclient.data.l[X11_MR_IDX_BTN] = Button1;
    ev.xclient.data.l[X11_MR_IDX_SRC] = X11_EWMH_SRC_APP;
    g_x11.send_event(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), False,
                     SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    g_x11.flush(g_win.dpy);
}

static b32 x11_chrome_handle_button_press(const XButtonEvent *bev) {
    if (!g_win.custom_chrome || g_win.fullscreen || bev->button != Button1) return 0;
    i32 dir = x11_hit_resize_edge(bev->x, bev->y);
    if (dir >= 0) {
        x11_send_moveresize(bev->x_root, bev->y_root, (long)dir);
        return 1;
    }
    if (g_win.cap_w > 0 && g_win.cap_h > 0 &&
        bev->x >= g_win.cap_x && bev->x < g_win.cap_x + g_win.cap_w &&
        bev->y >= g_win.cap_y && bev->y < g_win.cap_y + g_win.cap_h) {
        Time dt = (bev->time >= g_win.last_cap_click_time) ? (bev->time - g_win.last_cap_click_time) : (X11_DBLCLK_MS + 1);
        b32 is_dbl = (g_win.last_cap_click_time != 0 && dt <= X11_DBLCLK_MS &&
                      i32_abs(bev->x - g_win.last_cap_click_x) <= X11_DBLCLK_DIST &&
                      i32_abs(bev->y - g_win.last_cap_click_y) <= X11_DBLCLK_DIST);
        if (is_dbl) {
            g_win.last_cap_click_time = 0;
            os_window_toggle_maximize();
        } else {
            g_win.last_cap_click_time = bev->time;
            g_win.last_cap_click_x = bev->x;
            g_win.last_cap_click_y = bev->y;
            x11_send_moveresize(bev->x_root, bev->y_root, X11_MOVERESIZE_MOVE);
        }
        return 1;
    }
    return 0;
}

void os_window_set_custom_chrome(b32 enabled) {
    g_want_custom_chrome = enabled ? 1 : 0;
}

b32 os_window_has_custom_chrome(void) {
    return (g_win.dpy ? g_win.custom_chrome : g_want_custom_chrome) ? 1 : 0;
}

void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    g_win.cap_x = x;
    g_win.cap_y = y;
    g_win.cap_w = i32_max(0, w);
    g_win.cap_h = i32_max(0, h);
}

static void x11_ensure_xim(void) {
    if (g_win.xim_tried || !g_win.dpy || !g_win.win) return;
    g_win.xim_tried = 1;
    if (!g_x11.open_im || !g_x11.create_ic) return;
    g_win.xim = g_x11.open_im(g_win.dpy, 0, 0, 0);
    if (!g_win.xim) return;
    if (g_x11.va_create_nested_list) {
        XPoint spot = {
            (short)(g_win.has_ime_spot ? g_win.ime_x : 0),
            (short)(g_win.has_ime_spot ? (g_win.ime_y + g_win.ime_h) : 0),
        };
        XVaNestedList preedit = g_x11.va_create_nested_list(0, XNSpotLocation, &spot, (void *)0);
        if (preedit) {
            g_win.xic = g_x11.create_ic(
                g_win.xim,
                XNInputStyle, XIMPreeditPosition | XIMStatusNothing,
                XNClientWindow, g_win.win,
                XNFocusWindow, g_win.win,
                XNPreeditAttributes, preedit,
                (void *)0);
            g_x11.xfree(preedit);
            if (g_win.xic) {
                g_win.xic_has_spot = 1;
            }
        }
    }
    if (!g_win.xic) {
        g_win.xic_has_spot = 0;
        g_win.xic = g_x11.create_ic(
            g_win.xim,
            XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
            XNClientWindow, g_win.win,
            XNFocusWindow, g_win.win,
            (void *)0);
    }
    if (g_win.xic && g_win.focused && g_x11.set_ic_focus) {
        g_x11.set_ic_focus(g_win.xic);
    }
}

void os_window_set_ime_spot(i32 x, i32 y, i32 w, i32 h) {
    if (g_win.has_ime_spot &&
        g_win.ime_x == x && g_win.ime_y == y &&
        g_win.ime_w == w && g_win.ime_h == h) {
        return;
    }
    g_win.ime_x = x;
    g_win.ime_y = y;
    g_win.ime_w = w;
    g_win.ime_h = h;
    g_win.has_ime_spot = 1;
    if (g_win.xic && g_win.xic_has_spot && g_x11.set_ic_values && g_x11.va_create_nested_list) {
        XPoint spot = { (short)x, (short)(y + h) };
        XVaNestedList preedit = g_x11.va_create_nested_list(0, XNSpotLocation, &spot, (void *)0);
        if (preedit) {
            (void)g_x11.set_ic_values(g_win.xic, XNPreeditAttributes, preedit, (void *)0);
            g_x11.xfree(preedit);
        }
    }
}

void os_window_ime_commit(void) {
    if (g_win.xic && g_x11.utf8_reset_ic) {
        char *r = g_x11.utf8_reset_ic(g_win.xic);
        if (r && g_x11.xfree) g_x11.xfree(r);
    }
}

void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    (void)is_dark;
    (void)border_rgb;
}

void os_window_set_bg_color(u32 bg_rgb) {
    g_win.bg_fill_xrgb = X11_XRGB_ALPHA_MASK | (bg_rgb & X11_XRGB_RGB_MASK);
    if (g_win.dpy && g_win.win && g_x11.change_window_attributes) {
        XSetWindowAttributes swa = {0};
        swa.background_pixel = (unsigned long)(g_win.bg_fill_xrgb & X11_XRGB_RGB_MASK);
        g_x11.change_window_attributes(g_win.dpy, g_win.win, CWBackPixel, &swa);
    }
}

void os_window_set_resize_cb(void (*cb)(void *ctx), void *ctx) {
    g_win.resize_cb = cb;
    g_win.resize_ctx = ctx;
}

static b32 x11_query_workarea(i32 *out_w, i32 *out_h) {
    if (!g_win.dpy || !g_x11.get_window_property || !g_x11.intern_atom) return 0;
    Atom wa = g_x11.intern_atom(g_win.dpy, "_NET_WORKAREA", True);
    if (wa == None) return 0;
    Atom act_t = None;
    int act_f = 0;
    unsigned long n = 0;
    unsigned long after = 0;
    unsigned char *prop = 0;
    b32 ok = 0;
    if (g_x11.get_window_property(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), wa, 0,
                                  X11_WA_PROP_WORDS, False, XA_CARDINAL,
                                  &act_t, &act_f, &n, &after, &prop) == Success && prop) {
        if (act_f == X11_PROP_FMT_32 && n >= X11_WA_PROP_WORDS) {
            const long *vals = (const long *)prop;
            i32 ww = (i32)vals[X11_WA_IDX_W];
            i32 wh = (i32)vals[X11_WA_IDX_H];
            if (ww >= X11_WIN_MIN_W && wh >= X11_WIN_MIN_H &&
                ww <= X11_WA_MAX_W && wh <= X11_WA_MAX_H &&
                (i64)ww * X11_WA_ASPECT_NUM <= (i64)wh * X11_WA_ASPECT_DEN) {
                if (out_w) *out_w = ww;
                if (out_h) *out_h = wh;
                ok = 1;
            }
        }
        g_x11.xfree(prop);
    }
    return ok;
}

void os_window_set_start_hidden(b32 hidden) {
    g_start_hidden = hidden ? 1 : 0;
}

b32 os_window_get_placement(OS_WindowPlacement *out) {
    if (!out || !g_win.dpy || !g_win.win) return 0;
    x11_sync_wm_state();
    if (!g_win.maximized && !g_win.fullscreen && !g_win.minimized) {
        x11_capture_normal_geom();
    }
    *out = g_win.normal_geom;
    out->maximized = g_win.maximized ? 1 : 0;
    if (g_win.maximized && !g_win.fullscreen && g_win.mapped && !g_win.minimized &&
        g_x11.translate_coords && g_win.fb_w > 0 && g_win.fb_h > 0) {
        int rx = 0;
        int ry = 0;
        Window child = None;
        if (g_x11.translate_coords(g_win.dpy, g_win.win, RootWindow(g_win.dpy, g_win.screen),
                                   0, 0, &rx, &ry, &child)) {
            i32 fl = 0;
            i32 ft = 0;
            x11_query_frame_extents(g_win.dpy, g_win.win, g_win.atom_net_frame_ext, &fl, &ft);
            i32 cw_live = g_win.fb_w;
            i32 ch_live = g_win.fb_h;
            if (g_x11.get_window_attributes) {
                XWindowAttributes attr = {0};
                if (g_x11.get_window_attributes(g_win.dpy, g_win.win, &attr) &&
                    attr.width > 0 && attr.height > 0) {
                    cw_live = (i32)attr.width;
                    ch_live = (i32)attr.height;
                }
            }
            i32 mx = (i32)rx - fl;
            i32 my = (i32)ry - ft;
            i32 mw = cw_live + fl;
            i32 mh = ch_live + ft;
            i32 nw = (out->w > 0) ? out->w : cw_live;
            i32 nh = (out->h > 0) ? out->h : ch_live;
            i32 cx = out->x + nw / 2;
            i32 cy = out->y + nh / 2;
            b32 inside = (out->has_pos &&
                          cx >= mx && cx < mx + mw &&
                          cy >= my && cy < my + mh) ? 1 : 0;
            if (!inside) {
                i32 cw = i32_clamp(X11_WIN_MIN_W, nw, i32_max(X11_WIN_MIN_W, mw));
                i32 ch = i32_clamp(X11_WIN_MIN_H, nh, i32_max(X11_WIN_MIN_H, mh));
                out->x = mx + i32_max(0, (mw - cw) / 2);
                out->y = my + i32_max(0, (mh - ch) / 2);
                out->w = cw;
                out->h = ch;
                out->has_pos = 1;
            }
        }
    }
    return (out->w > 0 && out->h > 0) ? 1 : 0;
}

void os_window_show(void) {
    if (!g_win.dpy || !g_win.win || g_win.shown) return;
    g_win.shown = 1;
    if (g_win.init_use_pos && g_x11.move_resize_window) {
        g_x11.move_resize_window(g_win.dpy, g_win.win, (int)g_win.init_req_x, (int)g_win.init_req_y,
                                 (unsigned int)g_win.init_req_w, (unsigned int)g_win.init_req_h);
    }
    g_x11.map_window(g_win.dpy, g_win.win);
    if (g_win.init_use_pos && !g_win.init_want_max && g_x11.move_resize_window) {
        g_x11.move_resize_window(g_win.dpy, g_win.win, (int)g_win.init_req_x, (int)g_win.init_req_y,
                                 (unsigned int)g_win.init_req_w, (unsigned int)g_win.init_req_h);
    }
    g_win.init_use_pos = 0;
    g_win.init_want_max = 0;
    g_x11.flush(g_win.dpy);
    g_win.mapped = 1;
}

static void x11_fb_destroy_one(X11FrameBuf *b) {
    if (!b || !b->ximg) return;
    if (b->using_shm) {
        if (b->in_flight && g_win.dpy) g_x11.sync(g_win.dpy, False);
        g_x11.shm_detach(g_win.dpy, &b->shm_info);
        b->ximg->data = 0;
        XDestroyImage(b->ximg);
        if (b->shm_info.shmaddr && b->shm_info.shmaddr != (char *)-1) {
            shmdt(b->shm_info.shmaddr);
        }
        if (b->shm_info.shmid >= 0) shmctl(b->shm_info.shmid, IPC_RMID, 0);
    } else {
        XDestroyImage(b->ximg);
    }
    X11FrameBuf z = {0};
    *b = z;
}

static void x11_fb_destroy(void) {
    b32 any_shm = 0;
    for (i32 i = 0; i < 2; ++i) {
        if (g_win.fb[i].ximg && g_win.fb[i].using_shm) any_shm = 1;
    }
    if (any_shm && g_win.dpy) g_x11.sync(g_win.dpy, False);
    for (i32 i = 0; i < 2; ++i) {
        g_win.fb[i].in_flight = 0;
        x11_fb_destroy_one(&g_win.fb[i]);
    }
    g_win.fb_cur = 0;
    g_win.fb_last_presented = IDX_NONE;
    g_win.fb_pixels = 0;
    g_win.fb_w = 0;
    g_win.fb_h = 0;
    g_win.fb1_tried = 0;
}

static b32 x11_fb_alloc_one(X11FrameBuf *b, Visual *vis, unsigned int depth,
                            i32 w, i32 h, b32 try_shm) {
    X11FrameBuf z = {0};
    *b = z;
    if (try_shm) {
        b->shm_info.shmid = -1;
        XImage *img = g_x11.shm_create_image(g_win.dpy, vis, depth, ZPixmap, 0,
                                             &b->shm_info, (unsigned int)w, (unsigned int)h);
        if (img) {
            i32 cap_w = i32_min(X11_FB_MAX_DIM, (w + X11_SHM_BUCKET_MASK) & ~X11_SHM_BUCKET_MASK);
            i32 cap_h = i32_min(X11_FB_MAX_DIM, (h + X11_SHM_BUCKET_MASK) & ~X11_SHM_BUCKET_MASK);
            usize img_bytes = (usize)img->bytes_per_line * (usize)h;
            usize bkt_bytes = (usize)cap_w * (usize)cap_h * (usize)sizeof(u32);
            usize bytes = (bkt_bytes > img_bytes) ? bkt_bytes : img_bytes;
            int shmid = shmget(IPC_PRIVATE, bytes, IPC_CREAT | X11_SHM_MODE);
            if (shmid >= 0) {
                char *addr = (char *)shmat(shmid, 0, 0);
                if (addr && addr != (char *)-1) {
                    b->shm_info.shmid = shmid;
                    b->shm_info.shmaddr = addr;
                    b->shm_info.readOnly = False;
                    img->data = addr;
                    g_x11_last_err = 0;
                    if (g_x11.shm_attach(g_win.dpy, &b->shm_info)) {
                        g_x11.sync(g_win.dpy, False);
                        if (g_x11_last_err == 0) {
                            shmctl(shmid, IPC_RMID, 0);
                            b->shm_info.shmid = -1;
                            b->ximg = img;
                            b->pixels = (u32 *)addr;
                            b->using_shm = 1;
                            b->cap_bytes = bytes;
                            b->img_w = w;
                            b->img_h = h;
                            return 1;
                        }
                        g_win.has_shm_ext = 0;
                    }
                    shmdt(addr);
                }
                shmctl(shmid, IPC_RMID, 0);
            }
            img->data = 0;
            XDestroyImage(img);
        }
    }

    usize mem_bytes = (usize)w * (usize)h * (usize)sizeof(u32);
    u32 *mem = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
    if (!mem) return 0;
    XImage *img = g_x11.create_image(g_win.dpy, vis, depth, ZPixmap, 0, (char *)mem,
                                     (unsigned int)w, (unsigned int)h, X11_IMAGE_BPP, 0);
    if (!img) {
        os_mem_free(mem);
        return 0;
    }
    b->ximg = img;
    b->pixels = mem;
    b->using_shm = 0;
    b->cap_bytes = mem_bytes;
    b->img_w = w;
    b->img_h = h;
    return 1;
}

static b32 x11_fb_rebind_shm(X11FrameBuf *b, Visual *vis, unsigned int depth, i32 w, i32 h) {
    if (!b || !b->using_shm || !b->shm_info.shmaddr || !b->pixels) return 0;
    usize need = (usize)w * (usize)h * (usize)sizeof(u32);
    if (need > b->cap_bytes) return 0;
    if (b->ximg && b->img_w == w && b->img_h == h) return 1;
    XImage *img = g_x11.shm_create_image(g_win.dpy, vis, depth, ZPixmap, 0,
                                         &b->shm_info, (unsigned int)w, (unsigned int)h);
    if (!img) return 0;
    usize img_bytes = (usize)img->bytes_per_line * (usize)h;
    if (img_bytes > b->cap_bytes) {
        img->data = 0;
        XDestroyImage(img);
        return 0;
    }
    img->data = b->shm_info.shmaddr;
    if (b->ximg) {
        b->ximg->data = 0;
        XDestroyImage(b->ximg);
    }
    b->ximg = img;
    b->img_w = w;
    b->img_h = h;
    return 1;
}

static void x11_fb_ensure(i32 w, i32 h) {
    w = i32_clamp(1, w, X11_FB_MAX_DIM);
    h = i32_clamp(1, h, X11_FB_MAX_DIM);
    if ((g_win.fb[0].ximg || g_win.fb[1].ximg) && g_win.fb_w == w && g_win.fb_h == h) return;

    Visual *vis = DefaultVisual(g_win.dpy, g_win.screen);
    unsigned int depth = (unsigned int)DefaultDepth(g_win.dpy, g_win.screen);
    usize need = (usize)w * (usize)h * (usize)sizeof(u32);
    x11_drain_shm_completions(0);

    i32 pick = IDX_NONE;
    for (i32 i = 0; i < 2; ++i) {
        X11FrameBuf *b = &g_win.fb[i];
        if (b->using_shm && b->pixels && b->cap_bytes >= need && !b->in_flight) {
            pick = i;
            break;
        }
    }
    if (pick < 0) {
        for (i32 i = 0; i < 2; ++i) {
            X11FrameBuf *b = &g_win.fb[i];
            if (b->using_shm && b->pixels && b->cap_bytes >= need) {
                g_x11.sync(g_win.dpy, False);
                g_win.fb[0].in_flight = 0;
                g_win.fb[1].in_flight = 0;
                pick = i;
                break;
            }
        }
    }
    if (pick >= 0 && x11_fb_rebind_shm(&g_win.fb[pick], vis, depth, w, h)) {
        i32 other = 1 - pick;
        if (g_win.fb[other].using_shm && g_win.fb[other].pixels &&
            !g_win.fb[other].in_flight && g_win.fb[other].cap_bytes >= need) {
            (void)x11_fb_rebind_shm(&g_win.fb[other], vis, depth, w, h);
        }
        g_win.fb_cur = pick;
        g_win.fb_last_presented = IDX_NONE;
        g_win.fb_pixels = g_win.fb[pick].pixels;
        g_win.fb_w = w;
        g_win.fb_h = h;
        g_win.fb_dirty_full = 1;
        return;
    }

    X11FrameBuf new_fb = {0};
    if (!x11_fb_alloc_one(&new_fb, vis, depth, w, h, g_win.has_shm_ext)) return;
    x11_fb_destroy();

    g_win.fb[0] = new_fb;
    g_win.fb_cur = 0;
    g_win.fb_last_presented = IDX_NONE;
    g_win.fb_pixels = g_win.fb[0].pixels;
    g_win.fb_w = w;
    g_win.fb_h = h;
    g_win.fb1_tried = 0;
    g_win.fb_dirty_full = 1;
}

static void x11_blit_fb_full(X11FrameBuf *b) {
    if (!g_win.dpy || !b || !b->ximg || !b->pixels || g_win.fb_w <= 0 || g_win.fb_h <= 0) return;
    Drawable target = g_win.use_dbe ? g_win.dbe_back : g_win.win;
    if (b->using_shm) {
        Bool send_ev = (g_win.shm_completion_type > 0) ? True : False;
        g_x11.shm_put_image(g_win.dpy, target, g_win.gc, b->ximg, 0, 0, 0, 0,
                            (unsigned int)g_win.fb_w, (unsigned int)g_win.fb_h, send_ev);
        b->in_flight = 1;
    } else {
        g_x11.put_image(g_win.dpy, target, g_win.gc, b->ximg, 0, 0, 0, 0,
                        (unsigned int)g_win.fb_w, (unsigned int)g_win.fb_h);
    }
    if (g_win.use_dbe) {
        XdbeSwapInfo si = { g_win.win, XdbeUndefined };
        g_x11.dbe_swap(g_win.dpy, &si, 1);
    }
    if (b->using_shm && g_win.shm_completion_type <= 0) {
        g_x11.sync(g_win.dpy, False);
        b->in_flight = 0;
    } else {
        g_x11.flush(g_win.dpy);
    }
}

u32 *os_window_pixels(i32 *out_w, i32 *out_h) {
    if (out_w) *out_w = g_win.fb_w;
    if (out_h) *out_h = g_win.fb_h;
    if (!g_win.dpy) return 0;

    x11_drain_shm_completions(0);
    i32 last = g_win.fb_last_presented;
    if (last >= 0 && g_win.fb[last].ximg && g_win.fb[last].using_shm &&
        g_win.fb[last].in_flight && !g_win.fb_last_was_full) {
        struct pollfd pfd;
        pfd.fd = g_x11.connection_number(g_win.dpy);
        pfd.events = POLLIN;
        pfd.revents = 0;
        if (poll(&pfd, 1, 2) > 0) x11_drain_shm_completions(0);
    }
    if (last >= 0 && g_win.fb[last].ximg &&
        g_win.fb[last].img_w == g_win.fb_w && g_win.fb[last].img_h == g_win.fb_h &&
        (!g_win.fb[last].using_shm || !g_win.fb[last].in_flight)) {
        g_win.fb_cur = last;
    } else if (g_win.fb[0].ximg && g_win.fb[0].in_flight && !g_win.fb[1].ximg && !g_win.fb1_tried) {
        g_win.fb1_tried = 1;
        Visual *vis = DefaultVisual(g_win.dpy, g_win.screen);
        unsigned int depth = (unsigned int)DefaultDepth(g_win.dpy, g_win.screen);
        if (x11_fb_alloc_one(&g_win.fb[1], vis, depth, g_win.fb_w, g_win.fb_h, g_win.fb[0].using_shm)) {
            g_win.fb_cur = 1;
        }
    }

    i32 idx = g_win.fb[1].ximg ? g_win.fb_cur : 0;
    X11FrameBuf *b = &g_win.fb[idx];
    if (b->using_shm && b->in_flight) {
        PROF_BEGIN("x11_shm_wait");
        g_x11.sync(g_win.dpy, False);
        g_win.fb[0].in_flight = 0;
        g_win.fb[1].in_flight = 0;
        PROF_END();
    }
    if (b->img_w != g_win.fb_w || b->img_h != g_win.fb_h) {
        Visual *vis = DefaultVisual(g_win.dpy, g_win.screen);
        unsigned int depth = (unsigned int)DefaultDepth(g_win.dpy, g_win.screen);
        if (!x11_fb_rebind_shm(b, vis, depth, g_win.fb_w, g_win.fb_h)) {
            X11FrameBuf repl = {0};
            if (x11_fb_alloc_one(&repl, vis, depth, g_win.fb_w, g_win.fb_h, g_win.has_shm_ext)) {
                x11_fb_destroy_one(b);
                *b = repl;
            } else {
                idx = 1 - idx;
                g_win.fb_cur = idx;
                b = &g_win.fb[idx];
                if (b->using_shm && b->in_flight) {
                    g_x11.sync(g_win.dpy, False);
                    g_win.fb[0].in_flight = 0;
                    g_win.fb[1].in_flight = 0;
                }
            }
        }
        g_win.fb_dirty_full = 1;
    }
    g_win.frame_start_mono = x11_mono_sec();
    g_win.fb_pixels = b->pixels;
    return b->pixels;
}

u64 os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    i32 n = (g_win.fb[0].ximg ? 1 : 0) + (g_win.fb[1].ximg ? 1 : 0);
    if (out_buf_count) *out_buf_count = n;
    if (out_w) *out_w = g_win.fb_w;
    if (out_h) *out_h = g_win.fb_h;
    u64 total = 0;
    for (i32 i = 0; i < 2; ++i) {
        if (g_win.fb[i].ximg) total += (u64)g_win.fb[i].cap_bytes;
    }
    return total;
}

void os_window_present(void) {
    os_window_present_rects(0, 0);
}

static void x11_init_fb_and_show(i32 req_x, i32 req_y, i32 req_w, i32 req_h, b32 use_pos, b32 want_max) {
    i32 fb_w = req_w;
    i32 fb_h = req_h;
    if (want_max && !use_pos && x11_query_workarea(&fb_w, &fb_h) && g_x11.move_resize_window) {
        g_x11.move_resize_window(g_win.dpy, g_win.win, 0, 0, (unsigned int)fb_w, (unsigned int)fb_h);
    } else if (use_pos && g_x11.move_resize_window) {
        g_x11.move_resize_window(g_win.dpy, g_win.win, (int)req_x, (int)req_y,
                                 (unsigned int)req_w, (unsigned int)req_h);
    }
    g_win.shown = 0;
    g_win.init_use_pos = use_pos;
    g_win.init_want_max = want_max;
    g_win.init_req_x = req_x;
    g_win.init_req_y = req_y;
    g_win.init_req_w = req_w;
    g_win.init_req_h = req_h;
    PROF_BEGIN("x11_fb_shm_alloc");
    x11_fb_ensure(fb_w, fb_h);
    PROF_END();
    if (!g_start_hidden) os_window_show();
}

static void x11_apply_configure(i32 cfg_w, i32 cfg_h) {
    if (cfg_w > 0 && cfg_h > 0 && (cfg_w != g_win.fb_w || cfg_h != g_win.fb_h)) {
        x11_fb_ensure(cfg_w, cfg_h);
        g_win.exposed = 1;
    }
    x11_sync_wm_state();
    if (g_win.mapped && !g_win.minimized) g_win.occluded = 0;
    x11_capture_normal_geom();
    if (os_now_sec() - g_win.last_hz_query_t >= 0.5) {
        g_win.refresh_hz = x11_query_refresh_hz(g_win.dpy, RootWindow(g_win.dpy, g_win.screen),
                                                g_win.win, g_win.fb_w, g_win.fb_h);
        g_win.last_hz_query_t = os_now_sec();
    }
}

void os_window_minimize(void) {
    if (!g_win.dpy || !g_win.win || !g_x11.iconify_window) return;
    g_x11.iconify_window(g_win.dpy, g_win.win, g_win.screen);
    g_x11.flush(g_win.dpy);
}

void os_window_toggle_maximize(void) {
    if (!g_win.dpy || !g_win.win) return;
    if (g_win.fullscreen) {
        os_window_toggle_fullscreen();
        return;
    }
    if (g_win.atom_net_wm_state == None ||
        g_win.atom_net_wm_max_h == None || g_win.atom_net_wm_max_v == None) {
        return;
    }
    x11_capture_normal_geom();
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = g_win.win;
    ev.xclient.message_type = g_win.atom_net_wm_state;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = X11_EWMH_STATE_TOGGLE;
    ev.xclient.data.l[1] = (long)g_win.atom_net_wm_max_h;
    ev.xclient.data.l[2] = (long)g_win.atom_net_wm_max_v;
    ev.xclient.data.l[X11_EWMH_IDX_SRC] = X11_EWMH_SRC_APP;
    g_x11.send_event(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), False,
                     SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    g_x11.flush(g_win.dpy);
}

b32 os_window_is_maximized(void) {
    return (g_win.maximized && !g_win.fullscreen) ? 1 : 0;
}

void os_window_prewarm(void) {
    if (!g_win.dpy || !g_win.win) return;
    x11_ensure_xim();
    if (g_win.refresh_hz <= 1.0f) {
        g_win.refresh_hz = x11_query_refresh_hz(g_win.dpy, RootWindow(g_win.dpy, g_win.screen),
                                                g_win.win, g_win.fb_w, g_win.fb_h);
    }
    if (g_win.fb[0].ximg && g_win.fb[0].using_shm && !g_win.fb[1].ximg && !g_win.fb1_tried) {
        g_win.fb1_tried = 1;
        Visual *vis = DefaultVisual(g_win.dpy, g_win.screen);
        unsigned int depth = (unsigned int)DefaultDepth(g_win.dpy, g_win.screen);
        (void)x11_fb_alloc_one(&g_win.fb[1], vis, depth, g_win.fb_w, g_win.fb_h, 1);
    }
}

b32 os_window_fb_preserved(void) {
    if (!g_win.dpy || g_win.use_dbe || g_win.fb_dirty_full) return 0;
    i32 idx = g_win.fb[1].ximg ? g_win.fb_cur : 0;
    if (!g_win.fb[idx].ximg || g_win.fb[idx].img_w != g_win.fb_w || g_win.fb[idx].img_h != g_win.fb_h) {
        return 0;
    }
    return (g_win.fb_last_presented >= 0 && idx == g_win.fb_last_presented) ? 1 : 0;
}

void os_window_present_rects(const OS_Rect *rects, isize count) {
    if (!g_win.dpy) return;
    PROF_BEGIN("x11_present");
    i32 idx = g_win.fb[1].ximg ? g_win.fb_cur : 0;
    X11FrameBuf *b = &g_win.fb[idx];
    if (!b->ximg || g_win.fb_w <= 0 || g_win.fb_h <= 0 ||
        b->img_w != g_win.fb_w || b->img_h != g_win.fb_h) {
        PROF_END();
        return;
    }

    Drawable target = g_win.use_dbe ? g_win.dbe_back : g_win.win;
    b32 full = (!rects || count <= 0 || g_win.use_dbe || g_win.fb_dirty_full) ? 1 : 0;
    OS_Rect full_r = { 0, 0, g_win.fb_w, g_win.fb_h };
    const OS_Rect *src = full ? &full_r : rects;
    isize n = full ? 1 : count;

    i32 last_valid = IDX_NONE;
    for (isize i = 0; i < n; ++i) {
        i32 rx = 0;
        i32 ry = 0;
        i32 rw = 0;
        i32 rh = 0;
        if (os_rect_clamp_fb(src[i].x, src[i].y, src[i].w, src[i].h,
                             g_win.fb_w, g_win.fb_h, &rx, &ry, &rw, &rh)) {
            last_valid = (i32)i;
        }
    }
    if (last_valid < 0) {
        PROF_END();
        return;
    }

    for (isize i = 0; i < n; ++i) {
        i32 rx = 0;
        i32 ry = 0;
        i32 rw = 0;
        i32 rh = 0;
        if (!os_rect_clamp_fb(src[i].x, src[i].y, src[i].w, src[i].h,
                              g_win.fb_w, g_win.fb_h, &rx, &ry, &rw, &rh)) {
            continue;
        }
        if (b->using_shm) {
            Bool send_ev = (i == (isize)last_valid && g_win.shm_completion_type > 0) ? True : False;
            g_x11.shm_put_image(g_win.dpy, target, g_win.gc, b->ximg, (int)rx, (int)ry,
                                (int)rx, (int)ry, (unsigned int)rw, (unsigned int)rh, send_ev);
            b->in_flight = 1;
        } else {
            g_x11.put_image(g_win.dpy, target, g_win.gc, b->ximg, (int)rx, (int)ry,
                            (int)rx, (int)ry, (unsigned int)rw, (unsigned int)rh);
        }
    }
    if (g_win.use_dbe) {
        XdbeSwapInfo si = { g_win.win, XdbeUndefined };
        g_x11.dbe_swap(g_win.dpy, &si, 1);
    }
    if (b->using_shm && g_win.shm_completion_type <= 0) {
        g_x11.sync(g_win.dpy, False);
        b->in_flight = 0;
    } else {
        g_x11.flush(g_win.dpy);
    }
    if (full) g_win.fb_dirty_full = 0;
    g_win.fb_last_was_full = full;
    g_win.fb_last_presented = idx;
    if (g_win.fb[1].ximg) g_win.fb_cur = 1 - idx;
    g_win.last_frame_mono = x11_mono_sec();
    PROF_END();
}

static void x11_handle_key_text(XKeyEvent *kev, OS_Input *inp) {
    x11_ensure_xim();
    char buf[X11_KEY_BUF_CAP];
    char *dyn = 0;
    const char *src = buf;
    int n = 0;
    if (g_win.xic && g_x11.utf8_lookup_string) {
        Status st = 0;
        KeySym dummy = 0;
        n = g_x11.utf8_lookup_string(g_win.xic, kev, buf, (int)sizeof(buf), &dummy, &st);
        if (st == XBufferOverflow && n > 0) {
            if (n <= OS_INPUT_TEXT_CAP) {
                dyn = (char *)os_mem_alloc((usize)n);
                if (dyn) {
                    int cap = n;
                    st = 0;
                    dummy = 0;
                    n = g_x11.utf8_lookup_string(g_win.xic, kev, dyn, cap, &dummy, &st);
                    if ((st == XLookupChars || st == XLookupBoth) && n > 0 && n <= cap) {
                        src = dyn;
                    } else {
                        n = 0;
                    }
                } else {
                    n = 0;
                }
            } else {
                n = 0;
            }
        } else if (!((st == XLookupChars || st == XLookupBoth) && n > 0 && n <= (int)sizeof(buf))) {
            n = 0;
        }
    } else {
        n = g_x11.lookup_string(kev, buf, (int)sizeof(buf), 0, 0);
        if (n < 0 || n > (int)sizeof(buf)) {
            n = 0;
        }
    }
    if (n > 0 && (u8)src[0] >= ASCII_SPACE && src[0] != ASCII_DEL &&
        inp->text_len + (isize)n <= (isize)sizeof(inp->text_utf8)) {
        mem_copy(inp->text_utf8 + inp->text_len, src, (usize)n);
        inp->text_len += (isize)n;
    }
    os_mem_free(dyn);
}
