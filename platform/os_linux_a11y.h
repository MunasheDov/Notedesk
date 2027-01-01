#pragma once

/*
 * Linux AT-SPI2 over D-Bus Accessibility Backend (Pure C11, zero static libdbus link).
 *
 * Dynamically loads libdbus-1.so.3 via base/base_dl.h ONLY when an active screen reader is
 * detected (org.a11y.Status.ScreenReaderEnabled on session bus). Under OS_HEADLESS_NO_DESKTOP
 * or when no screen reader is running, os_a11y_is_active() returns 0 with 0% overhead.
 */

#include "base/base_a11y.h"

void linux_a11y_poll(void);
void linux_a11y_shutdown(void);
void linux_a11y_set_window_info(i32 x, i32 y, i32 w, i32 h, const char *title);

#ifdef OS_LINUX_A11Y_IMPL

#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP

b32  os_a11y_is_active(void) { return 0; }
void os_a11y_publish(const void *ax_tree) { (void)ax_tree; }
void os_a11y_announce(Str text, b32 polite) {
    (void)text;
    (void)polite;
}
void linux_a11y_poll(void) {}
void linux_a11y_shutdown(void) {}
void linux_a11y_set_window_info(i32 x, i32 y, i32 w, i32 h, const char *title) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)title;
}

#else

#include "base/base_dl.h"

/* ---- Minimal libdbus-1.so.3 ABI (zero <dbus/dbus.h> dependency) ---- */

typedef struct LinuxDBusConn LinuxDBusConn;
typedef struct LinuxDBusMsg  LinuxDBusMsg;
typedef u32                  LinuxDBusBool;

typedef struct {
    const char *name;
    const char *message;
    u32         dummy_bits;
    void       *padding1;
} LinuxDBusError;

typedef struct {
    void *dummy1;
    void *dummy2;
    u32   dummy3;
    i32   dummy4;
    i32   dummy5;
    i32   dummy6;
    i32   dummy7;
    i32   dummy8;
    i32   dummy9;
    i32   dummy10;
    i32   dummy11;
    i32   pad1;
    void *pad2;
    void *pad3;
} LinuxDBusIter;

typedef i32 (*LinuxDBusMsgHandlerFn)(LinuxDBusConn *conn, LinuxDBusMsg *msg, void *user_data);
typedef void (*LinuxDBusUnregFn)(LinuxDBusConn *conn, void *user_data);

typedef struct {
    LinuxDBusUnregFn      unregister_fn;
    LinuxDBusMsgHandlerFn message_fn;
    void (*pad1)(void *);
    void (*pad2)(void *);
    void (*pad3)(void *);
    void (*pad4)(void *);
} LinuxDBusVTable;

enum {
    LDBUS_BUS_SESSION        = 0,
    LDBUS_HANDLER_HANDLED    = 0,
    LDBUS_HANDLER_NOT_YET    = 1,
    LDBUS_TYPE_INVALID       = 0,
    LDBUS_TYPE_BOOLEAN       = (i32)'b',
    LDBUS_TYPE_INT32         = (i32)'i',
    LDBUS_TYPE_UINT32        = (i32)'u',
    LDBUS_TYPE_STRING        = (i32)'s',
    LDBUS_TYPE_OBJECT_PATH   = (i32)'o',
    LDBUS_TYPE_ARRAY         = (i32)'a',
    LDBUS_TYPE_VARIANT       = (i32)'v',
    LDBUS_TYPE_STRUCT        = (i32)'r',
    LDBUS_PROBE_TIMEOUT_MS   = 150,
    LDBUS_POLL_MAX_STEPS     = 16,
    LDBUS_PATH_CAP           = 96,
    LDBUS_ROLE_CAP           = 64,
    LDBUS_STR_CAP            = 2048,
    LDBUS_TITLE_CAP          = 256,
    LDBUS_STATE_WORD_BITS    = 32,
    ATSPI_COORD_SCREEN       = 0,
    ATSPI_LIVE_POLITE        = 1,
    ATSPI_LIVE_ASSERTIVE     = 2,
    /* AT-SPI2 State enum bit positions */
    ATSPI_ST_ACTIVE          = 1,
    ATSPI_ST_CHECKED         = 4,
    ATSPI_ST_EDITABLE        = 8,
    ATSPI_ST_ENABLED         = 9,
    ATSPI_ST_EXPANDED        = 11,
    ATSPI_ST_FOCUSABLE       = 12,
    ATSPI_ST_FOCUSED         = 13,
    ATSPI_ST_MODAL           = 17,
    ATSPI_ST_SELECTED        = 23,
    ATSPI_ST_SENSITIVE       = 24,
    ATSPI_ST_SHOWING         = 25,
    ATSPI_ST_VISIBLE         = 29,
    /* AT-SPI2 Role enum values */
    ATSPI_ROLE_INVALID       = 0,
    ATSPI_ROLE_CHECKBOX      = 7,
    ATSPI_ROLE_COMBO_BOX     = 11,
    ATSPI_ROLE_DIALOG        = 16,
    ATSPI_ROLE_FRAME         = 23,
    ATSPI_ROLE_ICON          = 26,
    ATSPI_ROLE_LABEL         = 29,
    ATSPI_ROLE_LIST_ITEM     = 32,
    ATSPI_ROLE_MENU          = 33,
    ATSPI_ROLE_MENU_BAR      = 34,
    ATSPI_ROLE_MENU_ITEM     = 35,
    ATSPI_ROLE_PAGE_TAB      = 37,
    ATSPI_ROLE_PAGE_TAB_LIST = 38,
    ATSPI_ROLE_PUSH_BUTTON   = 43,
    ATSPI_ROLE_SLIDER        = 51,
    ATSPI_ROLE_STATUS_BAR    = 54,
    ATSPI_ROLE_TEXT          = 61,
    ATSPI_ROLE_APPLICATION   = 75,
    ATSPI_ROLE_DOCUMENT_TEXT = 82,
    ATSPI_ROLE_TREE_ITEM     = 90,
};

typedef struct {
    void *lib;
    b32   tried;
    b32   ok;
    void          (*error_init)(LinuxDBusError *err);
    void          (*error_free)(LinuxDBusError *err);
    LinuxDBusBool (*error_is_set)(const LinuxDBusError *err);
    LinuxDBusConn *(*bus_get)(i32 type, LinuxDBusError *err);
    LinuxDBusConn *(*conn_open_priv)(const char *addr, LinuxDBusError *err);
    LinuxDBusBool (*bus_register)(LinuxDBusConn *conn, LinuxDBusError *err);
    const char   *(*bus_unique_name)(LinuxDBusConn *conn);
    void          (*conn_close)(LinuxDBusConn *conn);
    void          (*conn_unref)(LinuxDBusConn *conn);
    void          (*conn_flush)(LinuxDBusConn *conn);
    LinuxDBusBool (*conn_send)(LinuxDBusConn *conn, LinuxDBusMsg *msg, u32 *serial);
    LinuxDBusMsg *(*conn_send_reply)(LinuxDBusConn *conn, LinuxDBusMsg *msg, i32 timeout_ms, LinuxDBusError *err);
    LinuxDBusBool (*conn_rw_dispatch)(LinuxDBusConn *conn, i32 timeout_ms);
    LinuxDBusBool (*conn_reg_fallback)(LinuxDBusConn *conn, const char *path,
                                       const LinuxDBusVTable *vtable, void *user_data);
    LinuxDBusMsg *(*msg_new_call)(const char *dest, const char *path, const char *iface, const char *method);
    LinuxDBusMsg *(*msg_new_signal)(const char *path, const char *iface, const char *name);
    LinuxDBusMsg *(*msg_new_return)(LinuxDBusMsg *call);
    void          (*msg_unref)(LinuxDBusMsg *msg);
    const char   *(*msg_get_path)(LinuxDBusMsg *msg);
    const char   *(*msg_get_iface)(LinuxDBusMsg *msg);
    const char   *(*msg_get_member)(LinuxDBusMsg *msg);
    LinuxDBusBool (*iter_init)(LinuxDBusMsg *msg, LinuxDBusIter *iter);
    i32           (*iter_get_type)(LinuxDBusIter *iter);
    void          (*iter_get_basic)(LinuxDBusIter *iter, void *value);
    void          (*iter_recurse)(LinuxDBusIter *iter, LinuxDBusIter *sub);
    LinuxDBusBool (*iter_next)(LinuxDBusIter *iter);
    void          (*iter_init_append)(LinuxDBusMsg *msg, LinuxDBusIter *iter);
    LinuxDBusBool (*iter_append_basic)(LinuxDBusIter *iter, i32 type, const void *value);
    LinuxDBusBool (*iter_open_cont)(LinuxDBusIter *iter, i32 type, const char *sig, LinuxDBusIter *sub);
    LinuxDBusBool (*iter_close_cont)(LinuxDBusIter *iter, LinuxDBusIter *sub);
} LinuxDBusApi;

static LinuxDBusApi g_ldbus = {0};

static struct {
    b32               probed;
    b32               active;
    LinuxDBusConn    *a11y_conn;
    const BaseAxTree *published_tree;
    i32               win_x;
    i32               win_y;
    i32               win_w;
    i32               win_h;
    char              win_title[LDBUS_TITLE_CAP];
} g_lin_a11y = {0};

static b32 linux_dbus_load(void) {
    if (g_ldbus.tried) return g_ldbus.ok;
    g_ldbus.tried = 1;
    static const char *const kLibs[] = { "libdbus-1.so.3", "libdbus-1.so" };
    g_ldbus.lib = dl_open_any(kLibs, countof(kLibs));
    if (!g_ldbus.lib) return 0;

    const DlSym syms[] = {
        DL_REQ_ENTRY(g_ldbus.error_init,        "dbus_error_init"),
        DL_REQ_ENTRY(g_ldbus.error_free,        "dbus_error_free"),
        DL_REQ_ENTRY(g_ldbus.error_is_set,      "dbus_error_is_set"),
        DL_REQ_ENTRY(g_ldbus.bus_get,           "dbus_bus_get"),
        DL_REQ_ENTRY(g_ldbus.conn_open_priv,    "dbus_connection_open_private"),
        DL_REQ_ENTRY(g_ldbus.bus_register,      "dbus_bus_register"),
        DL_REQ_ENTRY(g_ldbus.bus_unique_name,   "dbus_bus_get_unique_name"),
        DL_REQ_ENTRY(g_ldbus.conn_close,        "dbus_connection_close"),
        DL_REQ_ENTRY(g_ldbus.conn_unref,        "dbus_connection_unref"),
        DL_REQ_ENTRY(g_ldbus.conn_flush,        "dbus_connection_flush"),
        DL_REQ_ENTRY(g_ldbus.conn_send,         "dbus_connection_send"),
        DL_REQ_ENTRY(g_ldbus.conn_send_reply,   "dbus_connection_send_with_reply_and_block"),
        DL_REQ_ENTRY(g_ldbus.conn_rw_dispatch,  "dbus_connection_read_write_dispatch"),
        DL_REQ_ENTRY(g_ldbus.conn_reg_fallback, "dbus_connection_register_fallback"),
        DL_REQ_ENTRY(g_ldbus.msg_new_call,      "dbus_message_new_method_call"),
        DL_REQ_ENTRY(g_ldbus.msg_new_signal,    "dbus_message_new_signal"),
        DL_REQ_ENTRY(g_ldbus.msg_new_return,    "dbus_message_new_method_return"),
        DL_REQ_ENTRY(g_ldbus.msg_unref,         "dbus_message_unref"),
        DL_REQ_ENTRY(g_ldbus.msg_get_path,      "dbus_message_get_path"),
        DL_REQ_ENTRY(g_ldbus.msg_get_iface,     "dbus_message_get_interface"),
        DL_REQ_ENTRY(g_ldbus.msg_get_member,    "dbus_message_get_member"),
        DL_REQ_ENTRY(g_ldbus.iter_init,         "dbus_message_iter_init"),
        DL_REQ_ENTRY(g_ldbus.iter_get_type,     "dbus_message_iter_get_arg_type"),
        DL_REQ_ENTRY(g_ldbus.iter_get_basic,    "dbus_message_iter_get_basic"),
        DL_REQ_ENTRY(g_ldbus.iter_recurse,      "dbus_message_iter_recurse"),
        DL_REQ_ENTRY(g_ldbus.iter_next,         "dbus_message_iter_next"),
        DL_REQ_ENTRY(g_ldbus.iter_init_append,  "dbus_message_iter_init_append"),
        DL_REQ_ENTRY(g_ldbus.iter_append_basic, "dbus_message_iter_append_basic"),
        DL_REQ_ENTRY(g_ldbus.iter_open_cont,    "dbus_message_iter_open_container"),
        DL_REQ_ENTRY(g_ldbus.iter_close_cont,   "dbus_message_iter_close_container"),
    };
    g_ldbus.ok = dl_load_syms(g_ldbus.lib, syms, countof(syms));
    if (!g_ldbus.ok) {
        dlclose(g_ldbus.lib);
        g_ldbus.lib = 0;
    }
    return g_ldbus.ok;
}

static u32 linux_a11y_role_to_atspi(BaseAxRole role, b32 is_root) {
    if (is_root) return ATSPI_ROLE_APPLICATION;
    switch (role) {
        case AX_ROLE_WINDOW:    return ATSPI_ROLE_FRAME;
        case AX_ROLE_MENUBAR:   return ATSPI_ROLE_MENU_BAR;
        case AX_ROLE_MENU:      return ATSPI_ROLE_MENU;
        case AX_ROLE_MENUITEM:  return ATSPI_ROLE_MENU_ITEM;
        case AX_ROLE_TABLIST:   return ATSPI_ROLE_PAGE_TAB_LIST;
        case AX_ROLE_TAB:       return ATSPI_ROLE_PAGE_TAB;
        case AX_ROLE_BUTTON:    return ATSPI_ROLE_PUSH_BUTTON;
        case AX_ROLE_CHECKBOX:  return ATSPI_ROLE_CHECKBOX;
        case AX_ROLE_SLIDER:    return ATSPI_ROLE_SLIDER;
        case AX_ROLE_COMBO:     return ATSPI_ROLE_COMBO_BOX;
        case AX_ROLE_TEXTFIELD: return ATSPI_ROLE_TEXT;
        case AX_ROLE_DOCUMENT:  return ATSPI_ROLE_DOCUMENT_TEXT;
        case AX_ROLE_LISTITEM:  return ATSPI_ROLE_LIST_ITEM;
        case AX_ROLE_TREEITEM:  return ATSPI_ROLE_TREE_ITEM;
        case AX_ROLE_DIALOG:    return ATSPI_ROLE_DIALOG;
        case AX_ROLE_STATUSBAR: return ATSPI_ROLE_STATUS_BAR;
        case AX_ROLE_TEXT:      return ATSPI_ROLE_LABEL;
        case AX_ROLE_IMAGE:     return ATSPI_ROLE_ICON;
        default:                return ATSPI_ROLE_INVALID;
    }
}

static void linux_a11y_node_path(u32 id, b32 is_root, char *out, isize cap) {
    if (is_root || id == BASE_AX_ROOT_ID) {
        cstr_copy_cstr(out, cap, "/org/a11y/atspi/accessible/root");
    } else {
        cstr_fmt(out, cap, "/org/a11y/atspi/accessible/%u", id);
    }
}

static void linux_a11y_append_ref(LinuxDBusIter *it, const char *bus_name, const char *path) {
    LinuxDBusIter st = {0};
    const char *bn = bus_name ? bus_name : "";
    const char *pt = path ? path : "/org/a11y/atspi/null";
    g_ldbus.iter_open_cont(it, LDBUS_TYPE_STRUCT, 0, &st);
    g_ldbus.iter_append_basic(&st, LDBUS_TYPE_STRING, &bn);
    g_ldbus.iter_append_basic(&st, LDBUS_TYPE_OBJECT_PATH, &pt);
    g_ldbus.iter_close_cont(it, &st);
}

static i32 linux_a11y_parse_path_idx(const BaseAxBuf *b, const char *path) {
    if (!b || b->count <= 0 || !path) return IDX_NONE;
    Str p = str_from_cstr(path);
    if (str_eq(p, STR("/org/a11y/atspi/accessible/root"))) return 0;
    Str pfx = STR("/org/a11y/atspi/accessible/");
    if (!str_starts_with(p, pfx)) return IDX_NONE;
    Str tail = str_slice(p, pfx.len, p.len);
    i64 v = 0;
    if (!str_parse_i64(tail, &v) || v <= 0) return IDX_NONE;
    return base_ax_buf_find_by_id(b, (u32)v);
}

static i32 linux_a11y_child_count(const BaseAxBuf *b, i32 idx) {
    if (!b || idx < 0 || idx >= b->count) return 0;
    i32 cnt = 0;
    for (i32 c = b->nodes[idx].first_child; c >= 0; c = b->nodes[c].next_sibling) cnt++;
    return cnt;
}

static i32 linux_a11y_nth_child(const BaseAxBuf *b, i32 idx, i32 want) {
    if (!b || idx < 0 || idx >= b->count || want < 0) return IDX_NONE;
    i32 k = 0;
    for (i32 c = b->nodes[idx].first_child; c >= 0; c = b->nodes[c].next_sibling) {
        if (k == want) return c;
        k++;
    }
    return IDX_NONE;
}

static i32 linux_a11y_index_in_parent(const BaseAxBuf *b, i32 idx) {
    if (!b || idx <= 0 || idx >= b->count) return 0;
    i32 par = b->nodes[idx].parent;
    if (par < 0 || par >= b->count) return 0;
    i32 k = 0;
    for (i32 c = b->nodes[par].first_child; c >= 0; c = b->nodes[c].next_sibling) {
        if (c == idx) return k;
        k++;
    }
    return 0;
}

static Str linux_a11y_node_text(const BaseAxBuf *b, i32 idx) {
    if (!b || idx < 0 || idx >= b->count) return STR_EMPTY;
    const BaseAxNode *n = &b->nodes[idx];
    if (n->role == AX_ROLE_DOCUMENT && b->has_doc && b->doc.cur_line.len > 0) {
        return b->doc.cur_line;
    }
    return n->value;
}

static void linux_a11y_reply_prop_get(LinuxDBusMsg *reply, const BaseAxBuf *b, i32 idx,
                                      const char *iface, const char *prop) {
    LinuxDBusIter it = {0};
    LinuxDBusIter var = {0};
    g_ldbus.iter_init_append(reply, &it);
    const BaseAxNode *n = (b && idx >= 0 && idx < b->count) ? &b->nodes[idx] : 0;
    const char *uniq = g_ldbus.bus_unique_name(g_lin_a11y.a11y_conn);

    if (cstr_eq(iface, "org.a11y.atspi.Application")) {
        if (cstr_eq(prop, "ToolkitName")) {
            const char *s = "BaseUI";
            g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "s", &var);
            g_ldbus.iter_append_basic(&var, LDBUS_TYPE_STRING, &s);
            g_ldbus.iter_close_cont(&it, &var);
            return;
        }
        if (cstr_eq(prop, "Version") || cstr_eq(prop, "AtspiVersion")) {
            const char *s = cstr_eq(prop, "Version") ? "1.0" : "2.1";
            g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "s", &var);
            g_ldbus.iter_append_basic(&var, LDBUS_TYPE_STRING, &s);
            g_ldbus.iter_close_cont(&it, &var);
            return;
        }
        if (cstr_eq(prop, "Id")) {
            i32 pid_val = (i32)getpid();
            g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "i", &var);
            g_ldbus.iter_append_basic(&var, LDBUS_TYPE_INT32, &pid_val);
            g_ldbus.iter_close_cont(&it, &var);
            return;
        }
    }

    if (cstr_eq(iface, "org.a11y.atspi.Text")) {
        Str txt = linux_a11y_node_text(b, idx);
        i32 val = (cstr_eq(prop, "CaretOffset") && b && b->has_doc)
                      ? (i32)b->doc.col_num
                      : (i32)txt.len;
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "i", &var);
        g_ldbus.iter_append_basic(&var, LDBUS_TYPE_INT32, &val);
        g_ldbus.iter_close_cont(&it, &var);
        return;
    }

    if (cstr_eq(prop, "ChildCount")) {
        i32 cnt = linux_a11y_child_count(b, idx);
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "i", &var);
        g_ldbus.iter_append_basic(&var, LDBUS_TYPE_INT32, &cnt);
        g_ldbus.iter_close_cont(&it, &var);
        return;
    }
    if (cstr_eq(prop, "Parent")) {
        char ppath[LDBUS_PATH_CAP];
        const char *pbus = "";
        cstr_copy_cstr(ppath, (isize)sizeof(ppath), "/org/a11y/atspi/null");
        if (n && n->parent >= 0 && n->parent < b->count) {
            pbus = uniq ? uniq : "";
            linux_a11y_node_path(b->nodes[n->parent].id, n->parent == 0, ppath, (isize)sizeof(ppath));
        }
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "(so)", &var);
        linux_a11y_append_ref(&var, pbus, ppath);
        g_ldbus.iter_close_cont(&it, &var);
        return;
    }

    char sbuf[LDBUS_STR_CAP];
    sbuf[0] = 0;
    if (cstr_eq(prop, "Name")) {
        if (n && n->name.len > 0) cstr_copy(sbuf, (isize)sizeof(sbuf), n->name);
        else if (idx == 0 && g_lin_a11y.win_title[0]) cstr_copy_cstr(sbuf, (isize)sizeof(sbuf), g_lin_a11y.win_title);
    } else if (cstr_eq(prop, "Description") && n && n->help.len > 0) {
        cstr_copy(sbuf, (isize)sizeof(sbuf), n->help);
    }
    const char *sp = sbuf;
    g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "s", &var);
    g_ldbus.iter_append_basic(&var, LDBUS_TYPE_STRING, &sp);
    g_ldbus.iter_close_cont(&it, &var);
}

static void linux_a11y_reply_accessible(LinuxDBusMsg *msg, LinuxDBusMsg *reply,
                                        const BaseAxBuf *b, i32 idx, const char *member) {
    LinuxDBusIter it = {0};
    g_ldbus.iter_init_append(reply, &it);
    const BaseAxNode *n = (b && idx >= 0 && idx < b->count) ? &b->nodes[idx] : 0;
    const char *uniq = g_ldbus.bus_unique_name(g_lin_a11y.a11y_conn);

    if (cstr_eq(member, "GetChildAtIndex")) {
        i32 ci = 0;
        LinuxDBusIter r = {0};
        if (g_ldbus.iter_init(msg, &r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_INT32) {
            g_ldbus.iter_get_basic(&r, &ci);
        }
        i32 ch = linux_a11y_nth_child(b, idx, ci);
        char cpath[LDBUS_PATH_CAP];
        if (ch >= 0) {
            linux_a11y_node_path(b->nodes[ch].id, ch == 0, cpath, (isize)sizeof(cpath));
            linux_a11y_append_ref(&it, uniq, cpath);
        } else {
            linux_a11y_append_ref(&it, "", "/org/a11y/atspi/null");
        }
    } else if (cstr_eq(member, "GetIndexInParent")) {
        i32 pos = linux_a11y_index_in_parent(b, idx);
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_INT32, &pos);
    } else if (cstr_eq(member, "GetRole")) {
        u32 role = linux_a11y_role_to_atspi(n ? n->role : (BaseAxRole)AX_ROLE_WINDOW, idx == 0);
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_UINT32, &role);
    } else if (cstr_eq(member, "GetRoleName")) {
        Str rn = (idx == 0) ? STR("application") : base_ax_role_name(n ? n->role : (BaseAxRole)AX_ROLE_NONE);
        char rbuf[LDBUS_ROLE_CAP];
        cstr_copy(rbuf, (isize)sizeof(rbuf), rn);
        const char *rp = rbuf;
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_STRING, &rp);
    } else if (cstr_eq(member, "GetState")) {
        u32 w0 = (1u << ATSPI_ST_VISIBLE) | (1u << ATSPI_ST_SHOWING);
        u32 w1 = 0u;
        u32 st = n ? n->state : 0u;
        if ((st & AX_ST_DISABLED) == 0u) w0 |= (1u << ATSPI_ST_ENABLED) | (1u << ATSPI_ST_SENSITIVE) | (1u << ATSPI_ST_FOCUSABLE);
        if ((st & AX_ST_FOCUSED) != 0u)  w0 |= (1u << ATSPI_ST_FOCUSED);
        if ((st & AX_ST_CHECKED) != 0u)  w0 |= (1u << ATSPI_ST_CHECKED);
        if ((st & AX_ST_EXPANDED) != 0u) w0 |= (1u << ATSPI_ST_EXPANDED);
        if ((st & AX_ST_SELECTED) != 0u) w0 |= (1u << ATSPI_ST_SELECTED);
        if ((st & AX_ST_MODAL) != 0u)    w0 |= (1u << ATSPI_ST_MODAL);
        if (idx == 0)                    w0 |= (1u << ATSPI_ST_ACTIVE);
        if (n && (n->role == AX_ROLE_DOCUMENT || n->role == AX_ROLE_TEXTFIELD) && (st & AX_ST_READONLY) == 0u) {
            w0 |= (1u << ATSPI_ST_EDITABLE);
        }
        LinuxDBusIter arr = {0};
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_ARRAY, "u", &arr);
        g_ldbus.iter_append_basic(&arr, LDBUS_TYPE_UINT32, &w0);
        g_ldbus.iter_append_basic(&arr, LDBUS_TYPE_UINT32, &w1);
        g_ldbus.iter_close_cont(&it, &arr);
    } else if (cstr_eq(member, "GetInterfaces")) {
        LinuxDBusIter arr = {0};
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_ARRAY, "s", &arr);
        const char *i0 = "org.a11y.atspi.Accessible";
        const char *i1 = "org.a11y.atspi.Component";
        g_ldbus.iter_append_basic(&arr, LDBUS_TYPE_STRING, &i0);
        g_ldbus.iter_append_basic(&arr, LDBUS_TYPE_STRING, &i1);
        if (idx == 0) {
            const char *ia = "org.a11y.atspi.Application";
            g_ldbus.iter_append_basic(&arr, LDBUS_TYPE_STRING, &ia);
        }
        if (n && (n->role == AX_ROLE_DOCUMENT || n->role == AX_ROLE_TEXTFIELD)) {
            const char *itx = "org.a11y.atspi.Text";
            g_ldbus.iter_append_basic(&arr, LDBUS_TYPE_STRING, &itx);
        }
        g_ldbus.iter_close_cont(&it, &arr);
    } else if (cstr_eq(member, "GetApplication")) {
        linux_a11y_append_ref(&it, uniq, "/org/a11y/atspi/accessible/root");
    }
}

static void linux_a11y_reply_component(LinuxDBusMsg *msg, LinuxDBusMsg *reply,
                                       const BaseAxBuf *b, i32 idx, const char *member) {
    LinuxDBusIter it = {0};
    g_ldbus.iter_init_append(reply, &it);
    const BaseAxNode *n = (b && idx >= 0 && idx < b->count) ? &b->nodes[idx] : 0;
    Rect rc = n ? n->rect : rect_make(0, 0, g_lin_a11y.win_w, g_lin_a11y.win_h);

    if (cstr_eq(member, "GetExtents")) {
        u32 coord = ATSPI_COORD_SCREEN;
        LinuxDBusIter r = {0};
        if (g_ldbus.iter_init(msg, &r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_UINT32) {
            g_ldbus.iter_get_basic(&r, &coord);
        }
        i32 rx = rc.x + ((coord == ATSPI_COORD_SCREEN) ? g_lin_a11y.win_x : 0);
        i32 ry = rc.y + ((coord == ATSPI_COORD_SCREEN) ? g_lin_a11y.win_y : 0);
        LinuxDBusIter st = {0};
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_STRUCT, 0, &st);
        g_ldbus.iter_append_basic(&st, LDBUS_TYPE_INT32, &rx);
        g_ldbus.iter_append_basic(&st, LDBUS_TYPE_INT32, &ry);
        g_ldbus.iter_append_basic(&st, LDBUS_TYPE_INT32, &rc.w);
        g_ldbus.iter_append_basic(&st, LDBUS_TYPE_INT32, &rc.h);
        g_ldbus.iter_close_cont(&it, &st);
    } else if (cstr_eq(member, "Contains") || cstr_eq(member, "GetAccessibleAtPoint")) {
        i32 px = 0;
        i32 py = 0;
        u32 coord = ATSPI_COORD_SCREEN;
        LinuxDBusIter r = {0};
        if (g_ldbus.iter_init(msg, &r)) {
            if (g_ldbus.iter_get_type(&r) == LDBUS_TYPE_INT32) g_ldbus.iter_get_basic(&r, &px);
            if (g_ldbus.iter_next(&r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_INT32) g_ldbus.iter_get_basic(&r, &py);
            if (g_ldbus.iter_next(&r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_UINT32) g_ldbus.iter_get_basic(&r, &coord);
        }
        if (coord == ATSPI_COORD_SCREEN) {
            px -= g_lin_a11y.win_x;
            py -= g_lin_a11y.win_y;
        }
        if (cstr_eq(member, "Contains")) {
            LinuxDBusBool ok = ui_region_contains(rc, px, py) ? 1u : 0u;
            g_ldbus.iter_append_basic(&it, LDBUS_TYPE_BOOLEAN, &ok);
        } else {
            i32 hit = base_ax_hit_test(g_lin_a11y.published_tree, px, py);
            const char *uniq = g_ldbus.bus_unique_name(g_lin_a11y.a11y_conn);
            if (hit >= 0 && b && hit < b->count) {
                char hpath[LDBUS_PATH_CAP];
                linux_a11y_node_path(b->nodes[hit].id, hit == 0, hpath, (isize)sizeof(hpath));
                linux_a11y_append_ref(&it, uniq, hpath);
            } else {
                linux_a11y_append_ref(&it, "", "/org/a11y/atspi/null");
            }
        }
    } else if (cstr_eq(member, "GrabFocus")) {
        LinuxDBusBool ok = 0u;
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_BOOLEAN, &ok);
    }
}

static void linux_a11y_reply_text(LinuxDBusMsg *msg, LinuxDBusMsg *reply,
                                  const BaseAxBuf *b, i32 idx, const char *member) {
    LinuxDBusIter it = {0};
    g_ldbus.iter_init_append(reply, &it);
    Str txt = linux_a11y_node_text(b, idx);

    if (cstr_eq(member, "GetText")) {
        i32 s0 = 0;
        i32 s1 = IDX_NONE;
        LinuxDBusIter r = {0};
        if (g_ldbus.iter_init(msg, &r)) {
            if (g_ldbus.iter_get_type(&r) == LDBUS_TYPE_INT32) g_ldbus.iter_get_basic(&r, &s0);
            if (g_ldbus.iter_next(&r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_INT32) g_ldbus.iter_get_basic(&r, &s1);
        }
        isize a = (s0 < 0) ? 0 : (isize)s0;
        isize e = (s1 < 0 || (isize)s1 > txt.len) ? txt.len : (isize)s1;
        if (a > e) a = e;
        char tbuf[LDBUS_STR_CAP];
        cstr_copy(tbuf, (isize)sizeof(tbuf), str_slice(txt, a, e));
        const char *tp = tbuf;
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_STRING, &tp);
    } else if (cstr_eq(member, "GetNSelections")) {
        i32 nsel = (b && b->has_doc && b->doc.has_sel) ? 1 : 0;
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_INT32, &nsel);
    } else if (cstr_eq(member, "GetSelection")) {
        i32 lo = 0;
        i32 hi = (b && b->has_doc && b->doc.has_sel) ? (i32)b->doc.sel_text.len : 0;
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_INT32, &lo);
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_INT32, &hi);
    }
}

static i32 linux_a11y_handle_msg(LinuxDBusConn *conn, LinuxDBusMsg *msg, void *user_data) {
    (void)user_data;
    const char *path = g_ldbus.msg_get_path(msg);
    const char *iface = g_ldbus.msg_get_iface(msg);
    const char *member = g_ldbus.msg_get_member(msg);
    if (!path || !iface || !member) return LDBUS_HANDLER_NOT_YET;

    const BaseAxBuf *b = base_ax_active(g_lin_a11y.published_tree);
    i32 idx = linux_a11y_parse_path_idx(b, path);
    if (idx < 0 && cstr_eq(path, "/org/a11y/atspi/accessible/root")) idx = 0;

    LinuxDBusMsg *reply = g_ldbus.msg_new_return(msg);
    if (!reply) return LDBUS_HANDLER_HANDLED;

    if (cstr_eq(iface, "org.freedesktop.DBus.Introspectable") && cstr_eq(member, "Introspect")) {
        static const char kXml[] =
            "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\"\n"
            " \"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
            "<node>\n"
            "  <interface name=\"org.freedesktop.DBus.Introspectable\"/>\n"
            "  <interface name=\"org.freedesktop.DBus.Properties\"/>\n"
            "  <interface name=\"org.a11y.atspi.Accessible\"/>\n"
            "  <interface name=\"org.a11y.atspi.Application\"/>\n"
            "  <interface name=\"org.a11y.atspi.Component\"/>\n"
            "  <interface name=\"org.a11y.atspi.Text\"/>\n"
            "</node>\n";
        const char *xp = kXml;
        LinuxDBusIter it = {0};
        g_ldbus.iter_init_append(reply, &it);
        g_ldbus.iter_append_basic(&it, LDBUS_TYPE_STRING, &xp);
    } else if (cstr_eq(iface, "org.freedesktop.DBus.Properties") && cstr_eq(member, "Get")) {
        const char *pi = "";
        const char *pn = "";
        LinuxDBusIter r = {0};
        if (g_ldbus.iter_init(msg, &r)) {
            if (g_ldbus.iter_get_type(&r) == LDBUS_TYPE_STRING) g_ldbus.iter_get_basic(&r, &pi);
            if (g_ldbus.iter_next(&r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_STRING) {
                g_ldbus.iter_get_basic(&r, &pn);
            }
        }
        linux_a11y_reply_prop_get(reply, b, idx, pi, pn);
    } else if (cstr_eq(iface, "org.freedesktop.DBus.Properties") && cstr_eq(member, "GetAll")) {
        LinuxDBusIter it = {0};
        LinuxDBusIter dict = {0};
        g_ldbus.iter_init_append(reply, &it);
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_ARRAY, "{sv}", &dict);
        g_ldbus.iter_close_cont(&it, &dict);
    } else if (cstr_eq(iface, "org.a11y.atspi.Accessible")) {
        linux_a11y_reply_accessible(msg, reply, b, idx, member);
    } else if (cstr_eq(iface, "org.a11y.atspi.Component")) {
        linux_a11y_reply_component(msg, reply, b, idx, member);
    } else if (cstr_eq(iface, "org.a11y.atspi.Text")) {
        linux_a11y_reply_text(msg, reply, b, idx, member);
    } else {
        g_ldbus.msg_unref(reply);
        return LDBUS_HANDLER_NOT_YET;
    }

    g_ldbus.conn_send(conn, reply, 0);
    g_ldbus.msg_unref(reply);
    return LDBUS_HANDLER_HANDLED;
}

static void linux_a11y_emit_signal(const char *path, const char *sig_name, const char *detail,
                                   i32 detail1, i32 detail2, const char *text_val) {
    if (!g_lin_a11y.active || !g_lin_a11y.a11y_conn) return;
    LinuxDBusMsg *sig = g_ldbus.msg_new_signal(path, "org.a11y.atspi.Event.Object", sig_name);
    if (!sig) return;
    LinuxDBusIter it = {0};
    LinuxDBusIter var = {0};
    LinuxDBusIter dict = {0};
    const char *det = detail ? detail : "";
    g_ldbus.iter_init_append(sig, &it);
    g_ldbus.iter_append_basic(&it, LDBUS_TYPE_STRING, &det);
    g_ldbus.iter_append_basic(&it, LDBUS_TYPE_INT32, &detail1);
    g_ldbus.iter_append_basic(&it, LDBUS_TYPE_INT32, &detail2);
    if (text_val) {
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "s", &var);
        g_ldbus.iter_append_basic(&var, LDBUS_TYPE_STRING, &text_val);
        g_ldbus.iter_close_cont(&it, &var);
    } else {
        i32 zero = 0;
        g_ldbus.iter_open_cont(&it, LDBUS_TYPE_VARIANT, "i", &var);
        g_ldbus.iter_append_basic(&var, LDBUS_TYPE_INT32, &zero);
        g_ldbus.iter_close_cont(&it, &var);
    }
    g_ldbus.iter_open_cont(&it, LDBUS_TYPE_ARRAY, "{sv}", &dict);
    g_ldbus.iter_close_cont(&it, &dict);
    g_ldbus.conn_send(g_lin_a11y.a11y_conn, sig, 0);
    g_ldbus.msg_unref(sig);
}

static b32 linux_a11y_query_screen_reader(LinuxDBusConn *sess) {
    LinuxDBusMsg *call = g_ldbus.msg_new_call("org.a11y.Bus", "/org/a11y/bus",
                                              "org.freedesktop.DBus.Properties", "Get");
    if (!call) return 0;
    const char *iface = "org.a11y.Status";
    const char *prop = "ScreenReaderEnabled";
    LinuxDBusIter it = {0};
    g_ldbus.iter_init_append(call, &it);
    g_ldbus.iter_append_basic(&it, LDBUS_TYPE_STRING, &iface);
    g_ldbus.iter_append_basic(&it, LDBUS_TYPE_STRING, &prop);

    LinuxDBusError err = {0};
    g_ldbus.error_init(&err);
    LinuxDBusMsg *rep = g_ldbus.conn_send_reply(sess, call, LDBUS_PROBE_TIMEOUT_MS, &err);
    g_ldbus.msg_unref(call);
    g_ldbus.error_free(&err);
    if (!rep) return 0;

    LinuxDBusBool enabled = 0u;
    LinuxDBusIter r = {0};
    if (g_ldbus.iter_init(rep, &r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_VARIANT) {
        LinuxDBusIter sub = {0};
        g_ldbus.iter_recurse(&r, &sub);
        if (g_ldbus.iter_get_type(&sub) == LDBUS_TYPE_BOOLEAN) {
            g_ldbus.iter_get_basic(&sub, &enabled);
        }
    }
    g_ldbus.msg_unref(rep);
    return enabled ? 1 : 0;
}

static b32 linux_a11y_query_bus_addr(LinuxDBusConn *sess, char *out_addr, isize cap) {
    const char *env_addr = getenv("AT_SPI_BUS_ADDRESS");
    if (env_addr && env_addr[0]) {
        cstr_copy_cstr(out_addr, cap, env_addr);
        return 1;
    }
    LinuxDBusMsg *call = g_ldbus.msg_new_call("org.a11y.Bus", "/org/a11y/bus",
                                              "org.a11y.Bus", "GetAddress");
    if (!call) return 0;
    LinuxDBusError err = {0};
    g_ldbus.error_init(&err);
    LinuxDBusMsg *rep = g_ldbus.conn_send_reply(sess, call, LDBUS_PROBE_TIMEOUT_MS, &err);
    g_ldbus.msg_unref(call);
    g_ldbus.error_free(&err);
    if (!rep) return 0;

    b32 ok = 0;
    LinuxDBusIter r = {0};
    if (g_ldbus.iter_init(rep, &r) && g_ldbus.iter_get_type(&r) == LDBUS_TYPE_STRING) {
        const char *addr = 0;
        g_ldbus.iter_get_basic(&r, &addr);
        if (addr && addr[0]) {
            cstr_copy_cstr(out_addr, cap, addr);
            ok = 1;
        }
    }
    g_ldbus.msg_unref(rep);
    return ok;
}

static void linux_a11y_embed_root(LinuxDBusConn *a11y) {
    const char *uniq = g_ldbus.bus_unique_name(a11y);
    if (!uniq || !uniq[0]) return;
    LinuxDBusMsg *call = g_ldbus.msg_new_call("org.a11y.atspi.Registry",
                                              "/org/a11y/atspi/accessible/root",
                                              "org.a11y.atspi.Socket", "Embed");
    if (!call) return;
    LinuxDBusIter it = {0};
    g_ldbus.iter_init_append(call, &it);
    linux_a11y_append_ref(&it, uniq, "/org/a11y/atspi/accessible/root");
    g_ldbus.conn_send(a11y, call, 0);
    g_ldbus.msg_unref(call);
    g_ldbus.conn_flush(a11y);
}

static void linux_a11y_probe_once(void) {
    g_lin_a11y.probed = 1;
    const char *no_at = getenv("NO_AT_BRIDGE");
    if (no_at && no_at[0] == '1') return;

    const char *sess_env = getenv("DBUS_SESSION_BUS_ADDRESS");
    const char *atspi_env = getenv("AT_SPI_BUS_ADDRESS");
    if ((!sess_env || !sess_env[0]) && (!atspi_env || !atspi_env[0])) return;
    if (!linux_dbus_load()) return;

    char addr[PATH_CAP];
    addr[0] = 0;
    LinuxDBusError err = {0};
    g_ldbus.error_init(&err);
    LinuxDBusConn *sess = g_ldbus.bus_get(LDBUS_BUS_SESSION, &err);
    g_ldbus.error_free(&err);
    if (!sess) return;

    b32 sr_enabled = linux_a11y_query_screen_reader(sess);
    if (!sr_enabled) {
        g_ldbus.conn_unref(sess);
        return;
    }
    b32 got_addr = linux_a11y_query_bus_addr(sess, addr, (isize)sizeof(addr));
    g_ldbus.conn_unref(sess);
    if (!got_addr || !addr[0]) return;

    g_ldbus.error_init(&err);
    LinuxDBusConn *a11y = g_ldbus.conn_open_priv(addr, &err);
    if (!a11y || g_ldbus.error_is_set(&err)) {
        g_ldbus.error_free(&err);
        if (a11y) {
            g_ldbus.conn_close(a11y);
            g_ldbus.conn_unref(a11y);
        }
        return;
    }
    g_ldbus.error_free(&err);
    g_ldbus.error_init(&err);
    if (!g_ldbus.bus_register(a11y, &err)) {
        g_ldbus.error_free(&err);
        g_ldbus.conn_close(a11y);
        g_ldbus.conn_unref(a11y);
        return;
    }
    g_ldbus.error_free(&err);

    static const LinuxDBusVTable kVtbl = { 0, linux_a11y_handle_msg, 0, 0, 0, 0 };
    if (!g_ldbus.conn_reg_fallback(a11y, "/org/a11y/atspi/accessible", &kVtbl, 0)) {
        g_ldbus.conn_close(a11y);
        g_ldbus.conn_unref(a11y);
        return;
    }

    g_lin_a11y.a11y_conn = a11y;
    g_lin_a11y.active = 1;
    linux_a11y_embed_root(a11y);
}

b32 os_a11y_is_active(void) {
    if (!g_lin_a11y.probed) linux_a11y_probe_once();
    return g_lin_a11y.active ? 1 : 0;
}

void os_a11y_publish(const void *ax_tree) {
    g_lin_a11y.published_tree = (const BaseAxTree *)ax_tree;
    if (!g_lin_a11y.active || !ax_tree) return;
    const BaseAxTree *tree = (const BaseAxTree *)ax_tree;
    const BaseAxBuf *b = base_ax_active(tree);
    if (!b) return;

    i32 ev_cnt = 0;
    const BaseAxEvent *evs = base_ax_events(tree, &ev_cnt);
    char npath[LDBUS_PATH_CAP];
    for (i32 i = 0; i < ev_cnt; ++i) {
        const BaseAxEvent *ev = &evs[i];
        linux_a11y_node_path(ev->node_id, ev->node_id == BASE_AX_ROOT_ID, npath, (isize)sizeof(npath));
        if (ev->kind == AX_EV_FOCUS) {
            linux_a11y_emit_signal(npath, "StateChanged", "focused", 1, 0, 0);
        } else if (ev->kind == AX_EV_STATE) {
            u32 chg = ev->old_state ^ ev->new_state;
            if (chg & AX_ST_CHECKED) {
                linux_a11y_emit_signal(npath, "StateChanged", "checked",
                                       (ev->new_state & AX_ST_CHECKED) ? 1 : 0, 0, 0);
            }
            if (chg & AX_ST_EXPANDED) {
                linux_a11y_emit_signal(npath, "StateChanged", "expanded",
                                       (ev->new_state & AX_ST_EXPANDED) ? 1 : 0, 0, 0);
            }
            if (chg & AX_ST_SELECTED) {
                linux_a11y_emit_signal(npath, "StateChanged", "selected",
                                       (ev->new_state & AX_ST_SELECTED) ? 1 : 0, 0, 0);
            }
        } else if (ev->kind == AX_EV_DOC_CARET && b->has_doc) {
            linux_a11y_emit_signal(npath, "TextCaretMoved", "", (i32)b->doc.col_num, 0, 0);
        } else if (ev->kind == AX_EV_DOC_SEL) {
            linux_a11y_emit_signal(npath, "TextSelectionChanged", "", 0, 0, 0);
        } else if (ev->kind == AX_EV_NAME && ev->node_idx >= 0 && ev->node_idx < b->count) {
            char vbuf[LDBUS_STR_CAP];
            cstr_copy(vbuf, (isize)sizeof(vbuf), b->nodes[ev->node_idx].name);
            linux_a11y_emit_signal(npath, "PropertyChange", "accessible-name", 0, 0, vbuf);
        } else if (ev->kind == AX_EV_VALUE && ev->node_idx >= 0 && ev->node_idx < b->count) {
            char vbuf[LDBUS_STR_CAP];
            cstr_copy(vbuf, (isize)sizeof(vbuf), b->nodes[ev->node_idx].value);
            linux_a11y_emit_signal(npath, "PropertyChange", "accessible-value", 0, 0, vbuf);
        }
    }
    if (ev_cnt > 0 && g_lin_a11y.a11y_conn) {
        g_ldbus.conn_flush(g_lin_a11y.a11y_conn);
    }
}

void os_a11y_announce(Str text, b32 polite) {
    if (!g_lin_a11y.active || !g_lin_a11y.a11y_conn || text.len <= 0) return;
    char tbuf[LDBUS_STR_CAP];
    cstr_copy(tbuf, (isize)sizeof(tbuf), text);
    i32 level = polite ? ATSPI_LIVE_POLITE : ATSPI_LIVE_ASSERTIVE;
    linux_a11y_emit_signal("/org/a11y/atspi/accessible/root", "Announcement", "", level, 0, tbuf);
    g_ldbus.conn_flush(g_lin_a11y.a11y_conn);
}

void linux_a11y_poll(void) {
    if (!g_lin_a11y.active || !g_lin_a11y.a11y_conn) return;
    for (i32 i = 0; i < LDBUS_POLL_MAX_STEPS; ++i) {
        if (!g_ldbus.conn_rw_dispatch(g_lin_a11y.a11y_conn, 0)) break;
    }
}

void linux_a11y_set_window_info(i32 x, i32 y, i32 w, i32 h, const char *title) {
    g_lin_a11y.win_x = x;
    g_lin_a11y.win_y = y;
    g_lin_a11y.win_w = w;
    g_lin_a11y.win_h = h;
    if (title && title[0]) {
        cstr_copy_cstr(g_lin_a11y.win_title, (isize)sizeof(g_lin_a11y.win_title), title);
    }
}

void linux_a11y_shutdown(void) {
    if (g_lin_a11y.a11y_conn) {
        g_ldbus.conn_close(g_lin_a11y.a11y_conn);
        g_ldbus.conn_unref(g_lin_a11y.a11y_conn);
        g_lin_a11y.a11y_conn = 0;
    }
    g_lin_a11y.active = 0;
    g_lin_a11y.published_tree = 0;
}

#endif /* OS_HEADLESS_NO_DESKTOP */
#endif /* OS_LINUX_A11Y_IMPL */
