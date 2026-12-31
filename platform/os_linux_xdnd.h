#pragma once

/*
 * platform/os_linux_xdnd.h — Linux X11 Xdnd v5 File Drag-and-Drop (Pure C11).
 * Included directly from platform/os_linux_x11.c after g_win and g_x11 definitions.
 */

enum {
    X11_XDND_VERSION         = 5,
    X11_XDND_ATOM_COUNT      = 12,
    X11_XDND_MAX_PATHS       = 16,
    X11_XDND_TYPE_LIST_MAX   = 256,
    X11_XDND_PROP_WORDS      = 65536,
    X11_XDND_ENTER_TYPE0     = 2,
    X11_XDND_ENTER_TYPE2     = 4,
    X11_XDND_IDX_DROP_TIME   = 2,
    X11_XDND_IDX_STATUS_ACT  = 4,
    X11_XDND_IDX_FIN_ACT     = 2,
    X11_XDND_FILE_SCHEME_LEN = 7,
    X11_XDND_LOCALHOST_LEN   = 9,
    X11_XDND_HEX_SHIFT       = 4,
    X11_XDND_HEX_ALPHA       = 10,
    X11_XDND_PCT_LEN         = 2,
};

typedef struct {
    char *data;
    isize len;
} X11XdndPath;

static struct {
    Atom        atom_aware;
    Atom        atom_enter;
    Atom        atom_position;
    Atom        atom_status;
    Atom        atom_leave;
    Atom        atom_drop;
    Atom        atom_finished;
    Atom        atom_selection;
    Atom        atom_action_copy;
    Atom        atom_type_list;
    Atom        atom_uri_list;
    Atom        atom_prop;
    Window      src_win;
    b32         has_uri_list;
    b32         hovering;
    X11XdndPath paths[X11_XDND_MAX_PATHS];
    isize       count;
} g_xdnd;

static void x11_xdnd_free_paths(void) {
    for (isize i = 0; i < g_xdnd.count; ++i) {
        os_mem_free(g_xdnd.paths[i].data);
        g_xdnd.paths[i].data = 0;
        g_xdnd.paths[i].len = 0;
    }
    g_xdnd.count = 0;
}

static void x11_xdnd_shutdown(void) {
    x11_xdnd_free_paths();
    mem_zero(&g_xdnd, sizeof(g_xdnd));
}

static void x11_xdnd_init(void) {
    x11_xdnd_shutdown();
    if (!g_win.dpy || !g_win.win) return;

    static char *const kXdndNames[X11_XDND_ATOM_COUNT] = {
        "XdndAware", "XdndEnter", "XdndPosition", "XdndStatus",
        "XdndLeave", "XdndDrop", "XdndFinished", "XdndSelection",
        "XdndActionCopy", "XdndTypeList", "text/uri-list", "OS_XDND_PROP",
    };
    Atom atoms[X11_XDND_ATOM_COUNT] = {0};
    if (g_x11.intern_atoms) {
        g_x11.intern_atoms(g_win.dpy, (char **)kXdndNames, X11_XDND_ATOM_COUNT, False, atoms);
    } else {
        for (i32 i = 0; i < X11_XDND_ATOM_COUNT; ++i) {
            atoms[i] = g_x11.intern_atom(g_win.dpy, kXdndNames[i], False);
        }
    }
    Atom *const dst[X11_XDND_ATOM_COUNT] = {
        &g_xdnd.atom_aware, &g_xdnd.atom_enter, &g_xdnd.atom_position, &g_xdnd.atom_status,
        &g_xdnd.atom_leave, &g_xdnd.atom_drop, &g_xdnd.atom_finished, &g_xdnd.atom_selection,
        &g_xdnd.atom_action_copy, &g_xdnd.atom_type_list, &g_xdnd.atom_uri_list, &g_xdnd.atom_prop,
    };
    for (i32 i = 0; i < X11_XDND_ATOM_COUNT; ++i) *dst[i] = atoms[i];

    if (g_xdnd.atom_aware != None) {
        unsigned long ver = X11_XDND_VERSION;
        g_x11.change_property(g_win.dpy, g_win.win, g_xdnd.atom_aware, XA_ATOM, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)&ver, 1);
    }
}

static void x11_xdnd_send_reply(Window src, Atom msg_type, b32 accept, i32 act_idx) {
    if (!g_win.dpy || !g_win.win || src == None || msg_type == None) return;
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = src;
    ev.xclient.message_type = msg_type;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = (long)g_win.win;
    ev.xclient.data.l[1] = accept ? 1L : 0L;
    ev.xclient.data.l[act_idx] = accept ? (long)g_xdnd.atom_action_copy : (long)None;
    g_x11.send_event(g_win.dpy, src, False, NoEventMask, &ev);
    g_x11.flush(g_win.dpy);
}

static b32 x11_xdnd_src_has_uri_list(Window src, const XClientMessageEvent *cm) {
    if (g_xdnd.atom_uri_list == None) return 0;
    if ((cm->data.l[1] & 1L) != 0 && src != None && g_xdnd.atom_type_list != None) {
        Atom actual_type = None;
        int actual_fmt = 0;
        unsigned long nitems = 0;
        unsigned long after = 0;
        unsigned char *data = 0;
        if (g_x11.get_window_property(g_win.dpy, src, g_xdnd.atom_type_list, 0,
                                      X11_XDND_TYPE_LIST_MAX, False, XA_ATOM,
                                      &actual_type, &actual_fmt, &nitems, &after, &data) == Success && data) {
            b32 found = 0;
            if (actual_fmt == X11_PROP_FMT_32) {
                const Atom *atoms = (const Atom *)data;
                for (unsigned long i = 0; i < nitems; ++i) {
                    if (atoms[i] == g_xdnd.atom_uri_list) {
                        found = 1;
                        break;
                    }
                }
            }
            g_x11.xfree(data);
            return found;
        }
    }
    for (i32 i = X11_XDND_ENTER_TYPE0; i <= X11_XDND_ENTER_TYPE2; ++i) {
        if ((Atom)cm->data.l[i] == g_xdnd.atom_uri_list) return 1;
    }
    return 0;
}

static b32 x11_xdnd_handle_client_msg(const XClientMessageEvent *cm) {
    if (!cm || !g_win.dpy || !g_win.win) return 0;
    if (g_xdnd.atom_enter != None && cm->message_type == g_xdnd.atom_enter) {
        Window src = (Window)cm->data.l[0];
        g_xdnd.src_win = src;
        g_xdnd.has_uri_list = x11_xdnd_src_has_uri_list(src, cm);
        return 1;
    }
    if (g_xdnd.atom_position != None && cm->message_type == g_xdnd.atom_position) {
        Window src = (Window)cm->data.l[0];
        g_xdnd.src_win = src;
        g_xdnd.hovering = g_xdnd.has_uri_list ? 1 : 0;
        x11_xdnd_send_reply(src, g_xdnd.atom_status, g_xdnd.has_uri_list, X11_XDND_IDX_STATUS_ACT);
        return 1;
    }
    if (g_xdnd.atom_leave != None && cm->message_type == g_xdnd.atom_leave) {
        g_xdnd.hovering = 0;
        g_xdnd.has_uri_list = 0;
        g_xdnd.src_win = None;
        return 1;
    }
    if (g_xdnd.atom_drop != None && cm->message_type == g_xdnd.atom_drop) {
        Window src = (Window)cm->data.l[0];
        Time ts = (Time)cm->data.l[X11_XDND_IDX_DROP_TIME];
        g_xdnd.hovering = 0;
        g_xdnd.src_win = src;
        if (g_xdnd.has_uri_list && g_xdnd.atom_selection != None &&
            g_xdnd.atom_uri_list != None && g_xdnd.atom_prop != None) {
            g_x11.convert_selection(g_win.dpy, g_xdnd.atom_selection, g_xdnd.atom_uri_list,
                                    g_xdnd.atom_prop, g_win.win, ts ? ts : CurrentTime);
            g_x11.flush(g_win.dpy);
        } else {
            x11_xdnd_send_reply(src, g_xdnd.atom_finished, 0, X11_XDND_IDX_FIN_ACT);
            g_xdnd.src_win = None;
            g_xdnd.has_uri_list = 0;
        }
        return 1;
    }
    return 0;
}

static i32 x11_xdnd_hex_val(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + X11_XDND_HEX_ALPHA;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + X11_XDND_HEX_ALPHA;
    return IDX_NONE;
}

static void x11_xdnd_push_uri_line(Str line) {
    if (g_xdnd.count >= X11_XDND_MAX_PATHS) return;
    line = str_trim(line);
    if (line.len <= 0 || line.data[0] == '#') return;
    if (!str_starts_with_nocase(line, STR("file://"))) return;

    Str rest = str_slice(line, X11_XDND_FILE_SCHEME_LEN, line.len);
    if (str_starts_with_nocase(rest, STR("localhost/"))) {
        rest = str_slice(rest, X11_XDND_LOCALHOST_LEN, rest.len);
    }
    if (rest.len <= 0 || rest.data[0] != '/') return;

    char *buf = (char *)os_mem_alloc((usize)rest.len + 1u);
    if (!buf) return;
    isize n = 0;
    for (isize i = 0; i < rest.len; ++i) {
        u8 ch = rest.data[i];
        if (ch == '%' && i + X11_XDND_PCT_LEN < rest.len) {
            i32 hi = x11_xdnd_hex_val(rest.data[i + 1]);
            i32 lo = x11_xdnd_hex_val(rest.data[i + X11_XDND_PCT_LEN]);
            if (hi >= 0 && lo >= 0) {
                u8 dec = (u8)((hi << X11_XDND_HEX_SHIFT) | lo);
                if (dec == 0) {
                    os_mem_free(buf);
                    return;
                }
                buf[n++] = (char)dec;
                i += X11_XDND_PCT_LEN;
                continue;
            }
        }
        buf[n++] = (char)ch;
    }
    buf[n] = 0;
    if (n > 0) {
        g_xdnd.paths[g_xdnd.count].data = buf;
        g_xdnd.paths[g_xdnd.count].len = n;
        g_xdnd.count++;
    } else {
        os_mem_free(buf);
    }
}

static void x11_xdnd_parse_uri_list(Str raw) {
    Str rem = raw;
    while (rem.len > 0 && g_xdnd.count < X11_XDND_MAX_PATHS) {
        Cut lc = str_cut(rem, '\n');
        x11_xdnd_push_uri_line(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
    }
}

static void x11_xdnd_handle_selection_notify(const XSelectionEvent *sel) {
    if (!sel || g_xdnd.atom_selection == None || sel->selection != g_xdnd.atom_selection) return;
    b32 accepted = 0;
    if (sel->property != None && g_win.dpy && g_win.win) {
        Atom actual_type = None;
        int actual_fmt = 0;
        unsigned long nitems = 0;
        unsigned long after = 0;
        unsigned char *data = 0;
        if (g_x11.get_window_property(g_win.dpy, g_win.win, sel->property, 0,
                                      X11_XDND_PROP_WORDS, True, AnyPropertyType,
                                      &actual_type, &actual_fmt, &nitems, &after, &data) == Success && data) {
            if (actual_fmt == X11_PROP_FMT_8 && nitems > 0) {
                isize before = g_xdnd.count;
                x11_xdnd_parse_uri_list(str_make(data, (isize)nitems));
                if (g_xdnd.count > before) {
                    accepted = 1;
                    g_win.exposed = 1;
                }
            }
            g_x11.xfree(data);
        }
        if (after > 0 && g_x11.delete_property) {
            g_x11.delete_property(g_win.dpy, g_win.win, sel->property);
        }
    }
    x11_xdnd_send_reply(g_xdnd.src_win, g_xdnd.atom_finished, accepted, X11_XDND_IDX_FIN_ACT);
    g_xdnd.src_win = None;
    g_xdnd.has_uri_list = 0;
    g_xdnd.hovering = 0;
}

static void x11_xdnd_fill_input(OS_Input *inp) {
    inp->drag_hovering = g_xdnd.hovering;
    inp->has_dropped_files = (g_xdnd.count > 0) ? 1 : 0;
}

isize os_window_take_dropped_files(Arena *a, Str *out_paths, isize max_paths) {
    isize n = 0;
    for (isize i = 0; i < g_xdnd.count && a && out_paths && n < max_paths; ++i) {
        if (g_xdnd.paths[i].data && g_xdnd.paths[i].len > 0) {
            out_paths[n++] = str_clone(a, str_make(g_xdnd.paths[i].data, g_xdnd.paths[i].len));
        }
    }
    x11_xdnd_free_paths();
    return n;
}
