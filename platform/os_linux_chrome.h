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
    if (!g_win.fb[idx].ximg) return 0;
    return (idx == g_win.fb_last_presented) ? 1 : 0;
}

void os_window_present_rects(const OS_Rect *rects, isize count) {
    if (!g_win.dpy) return;
    PROF_BEGIN("x11_present");
    i32 idx = g_win.fb[1].ximg ? g_win.fb_cur : 0;
    X11FrameBuf *b = &g_win.fb[idx];
    if (!b->ximg || g_win.fb_w <= 0 || g_win.fb_h <= 0) {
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
        i32 x0 = i32_clamp(0, src[i].x, g_win.fb_w);
        i32 y0 = i32_clamp(0, src[i].y, g_win.fb_h);
        i32 x1 = i32_clamp(x0, src[i].x + src[i].w, g_win.fb_w);
        i32 y1 = i32_clamp(y0, src[i].y + src[i].h, g_win.fb_h);
        if (x1 > x0 && y1 > y0) last_valid = (i32)i;
    }
    if (last_valid < 0) {
        PROF_END();
        return;
    }

    for (isize i = 0; i < n; ++i) {
        i32 x0 = i32_clamp(0, src[i].x, g_win.fb_w);
        i32 y0 = i32_clamp(0, src[i].y, g_win.fb_h);
        i32 x1 = i32_clamp(x0, src[i].x + src[i].w, g_win.fb_w);
        i32 y1 = i32_clamp(y0, src[i].y + src[i].h, g_win.fb_h);
        if (x1 <= x0 || y1 <= y0) continue;
        if (b->using_shm) {
            Bool send_ev = (i == (isize)last_valid && g_win.shm_completion_type > 0) ? True : False;
            g_x11.shm_put_image(g_win.dpy, target, g_win.gc, b->ximg, (int)x0, (int)y0,
                                (int)x0, (int)y0, (unsigned int)(x1 - x0), (unsigned int)(y1 - y0), send_ev);
            b->in_flight = 1;
        } else {
            g_x11.put_image(g_win.dpy, target, g_win.gc, b->ximg, (int)x0, (int)y0,
                            (int)x0, (int)y0, (unsigned int)(x1 - x0), (unsigned int)(y1 - y0));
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
