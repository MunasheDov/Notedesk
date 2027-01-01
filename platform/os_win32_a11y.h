#pragma once

/*
 * Windows UI Automation (UIA) Accessibility Backend (Pure C11, CRT-free, -Wstack-usage=4096 safe).
 *
 * Dynamically loads uiautomationcore.dll & oleaut32.dll ONLY after WM_GETOBJECT (OBJID_CLIENT)
 * or UiaClientsAreListening() indicates an active assistive client -> 0% CPU and 0 bytes overhead
 * when no screen reader is running. Included by platform/os_win32_window.c.
 */

#include "base/base_a11y.h"

enum {
    WIN32_OBJID_CLIENT              = -4,
    UIA_PROV_OPT_SERVER_SIDE        = 0x0002,
    UIA_PROV_OPT_USE_COM_THREADING  = 0x0020,
    UIA_APPEND_RUNTIME_ID           = 3,
    UIA_NAV_PARENT                  = 0,
    UIA_NAV_NEXT_SIBLING            = 1,
    UIA_NAV_PREV_SIBLING            = 2,
    UIA_NAV_FIRST_CHILD             = 3,
    UIA_NAV_LAST_CHILD              = 4,
    UIA_PATTERN_VALUE               = 10002,
    UIA_EV_TEXT_SELECTION_CHANGED   = 20014,
    UIA_EV_FOCUS_CHANGED            = 20005,
    UIA_EV_LIVE_REGION_CHANGED      = 20024,
    UIA_PROP_CONTROL_TYPE           = 30003,
    UIA_PROP_NAME                   = 30005,
    UIA_PROP_HAS_KB_FOCUS           = 30008,
    UIA_PROP_IS_KB_FOCUSABLE        = 30009,
    UIA_PROP_IS_ENABLED             = 30010,
    UIA_PROP_HELP_TEXT              = 30013,
    UIA_PROP_IS_CONTROL_ELEM        = 30016,
    UIA_PROP_IS_CONTENT_ELEM        = 30017,
    UIA_PROP_VALUE_VALUE            = 30045,
    UIA_PROP_VALUE_READONLY         = 30046,
    UIA_PROP_LIVE_SETTING           = 30135,
    UIA_LIVE_POLITE                 = 1,
    UIA_LIVE_ASSERTIVE              = 2,
    UIA_CT_BUTTON                   = 50000,
    UIA_CT_CHECKBOX                 = 50002,
    UIA_CT_COMBOBOX                 = 50003,
    UIA_CT_EDIT                     = 50004,
    UIA_CT_IMAGE                    = 50006,
    UIA_CT_LISTITEM                 = 50007,
    UIA_CT_MENU                     = 50009,
    UIA_CT_MENUBAR                  = 50010,
    UIA_CT_MENUITEM                 = 50011,
    UIA_CT_SLIDER                   = 50015,
    UIA_CT_STATUSBAR                = 50017,
    UIA_CT_TAB                      = 50018,
    UIA_CT_TABITEM                  = 50019,
    UIA_CT_TEXT                     = 50020,
    UIA_CT_TREEITEM                 = 50024,
    UIA_CT_DOCUMENT                 = 50030,
    UIA_CT_WINDOW                   = 50032,
    WIN32_UIA_LIVE_NODE_ID          = 0x7FFFFFFEu,
    WIN32_UIA_LIVE_CAP              = 512,
    WIN32_UIA_WBUF_CAP              = 1024,
    WIN32_UIA_RUNTIME_ID_LEN        = 2,
};

typedef struct {
    f64 left;
    f64 top;
    f64 width;
    f64 height;
} WinUiaRect;

/* ---- Official UIA COM Interface GUIDs (zero -luuid dependency) ---- */

static const GUID WIN32_IID_IUNKNOWN = {
    0x00000000u, 0x0000u, 0x0000u, { 0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u }
};
static const GUID WIN32_IID_UIA_SIMPLE = {
    0xD6DD68D1u, 0x86FDu, 0x4332u, { 0x86u, 0x66u, 0x9Au, 0xBEu, 0xDEu, 0xA2u, 0xD2u, 0x4Cu }
};
static const GUID WIN32_IID_UIA_FRAGMENT = {
    0xF7063DA8u, 0x8359u, 0x439Cu, { 0x92u, 0x97u, 0xBBu, 0xC5u, 0x29u, 0x9Au, 0x7Du, 0x87u }
};
static const GUID WIN32_IID_UIA_FRAG_ROOT = {
    0x620CE2A5u, 0xAB8Fu, 0x40A9u, { 0x86u, 0xCBu, 0xDEu, 0x3Cu, 0x75u, 0x59u, 0x9Bu, 0x58u }
};
static const GUID WIN32_IID_UIA_VALUE = {
    0xC7935180u, 0x6FB3u, 0x4201u, { 0xB1u, 0x74u, 0x7Du, 0xF7u, 0x3Au, 0xDBu, 0xF6u, 0x4Au }
};

/* ---- Pure-C UIA COM VTables ---- */

typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *self, REFIID riid, void **out);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *self);
    ULONG   (STDMETHODCALLTYPE *Release)(void *self);
    HRESULT (STDMETHODCALLTYPE *get_ProviderOptions)(void *self, i32 *out_opts);
    HRESULT (STDMETHODCALLTYPE *GetPatternProvider)(void *self, i32 pattern_id, void **out_pat);
    HRESULT (STDMETHODCALLTYPE *GetPropertyValue)(void *self, i32 prop_id, VARIANT *out_val);
    HRESULT (STDMETHODCALLTYPE *get_HostRawElementProvider)(void *self, void **out_host);
} WinUiaSimpleVtbl;

typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *self, REFIID riid, void **out);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *self);
    ULONG   (STDMETHODCALLTYPE *Release)(void *self);
    HRESULT (STDMETHODCALLTYPE *Navigate)(void *self, i32 dir, void **out_frag);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeId)(void *self, SAFEARRAY **out_rid);
    HRESULT (STDMETHODCALLTYPE *get_BoundingRectangle)(void *self, WinUiaRect *out_rect);
    HRESULT (STDMETHODCALLTYPE *GetEmbeddedFragmentRoots)(void *self, SAFEARRAY **out_roots);
    HRESULT (STDMETHODCALLTYPE *SetFocus)(void *self);
    HRESULT (STDMETHODCALLTYPE *get_FragmentRoot)(void *self, void **out_root);
} WinUiaFragmentVtbl;

typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *self, REFIID riid, void **out);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *self);
    ULONG   (STDMETHODCALLTYPE *Release)(void *self);
    HRESULT (STDMETHODCALLTYPE *ElementProviderFromPoint)(void *self, f64 x, f64 y, void **out_frag);
    HRESULT (STDMETHODCALLTYPE *GetFocus)(void *self, void **out_frag);
} WinUiaFragRootVtbl;

typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *self, REFIID riid, void **out);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *self);
    ULONG   (STDMETHODCALLTYPE *Release)(void *self);
    HRESULT (STDMETHODCALLTYPE *SetValue)(void *self, LPCWSTR val);
    HRESULT (STDMETHODCALLTYPE *get_Value)(void *self, BSTR *out_val);
    HRESULT (STDMETHODCALLTYPE *get_IsReadOnly)(void *self, BOOL *out_ro);
} WinUiaValueVtbl;

typedef struct WinUiaProvider WinUiaProvider;
struct WinUiaProvider {
    const WinUiaSimpleVtbl   *simple_vtbl;
    const WinUiaFragmentVtbl *frag_vtbl;
    const WinUiaFragRootVtbl *root_vtbl;
    const WinUiaValueVtbl    *value_vtbl;
    volatile LONG             refs;
    u32                       node_id;
    b32                       is_root;
    b32                       is_live;
};

/* ---- Dynamic uiautomationcore.dll & oleaut32.dll Function Pointers ---- */

typedef LRESULT (WINAPI *WinUiaReturnRawFn)(HWND, WPARAM, LPARAM, void *);
typedef HRESULT (WINAPI *WinUiaRaiseEventFn)(void *, i32);
typedef HRESULT (WINAPI *WinUiaRaisePropFn)(void *, i32, VARIANT, VARIANT);
typedef BOOL    (WINAPI *WinUiaClientsListeningFn)(void);
typedef HRESULT (WINAPI *WinUiaHostFromHwndFn)(HWND, void **);
typedef HRESULT (WINAPI *WinUiaDisconnectAllFn)(void);
typedef BSTR    (WINAPI *WinOleSysAllocLenFn)(const OLECHAR *, UINT);
typedef void    (WINAPI *WinOleSysFreeFn)(BSTR);
typedef SAFEARRAY *(WINAPI *WinOleSaCreateVecFn)(VARTYPE, LONG, ULONG);
typedef HRESULT (WINAPI *WinOleSaAccessFn)(SAFEARRAY *, void **);
typedef HRESULT (WINAPI *WinOleSaUnaccessFn)(SAFEARRAY *);
typedef HRESULT (WINAPI *WinOleSaDestroyFn)(SAFEARRAY *);

static struct {
    b32                      wm_getobject_seen;
    b32                      load_tried;
    b32                      loaded;
    HMODULE                  uia_dll;
    HMODULE                  ole_dll;
    WinUiaReturnRawFn        return_raw;
    WinUiaRaiseEventFn       raise_event;
    WinUiaRaisePropFn        raise_prop;
    WinUiaClientsListeningFn clients_listening;
    WinUiaHostFromHwndFn     host_from_hwnd;
    WinUiaDisconnectAllFn    disconnect_all;
    WinOleSysAllocLenFn      sys_alloc_len;
    WinOleSysFreeFn          sys_free;
    WinOleSaCreateVecFn      sa_create_vec;
    WinOleSaAccessFn         sa_access;
    WinOleSaUnaccessFn       sa_unaccess;
    WinOleSaDestroyFn        sa_destroy;
    WinUiaProvider          *root_prov;
    WinUiaProvider          *live_prov;
    const BaseAxTree        *published_tree;
    char                     live_text[WIN32_UIA_LIVE_CAP];
    i32                      live_setting;
} g_uia = {0};

static WinUiaProvider *win32_uia_create_prov(u32 node_id, b32 is_root, b32 is_live);

static b32 win32_uia_guid_eq(REFIID a, const GUID *b) {
    return (a && b && mem_eq(a, b, sizeof(GUID))) ? 1 : 0;
}

static b32 win32_uia_load(void) {
    if (g_uia.load_tried) return g_uia.loaded;
    g_uia.load_tried = 1;
    g_uia.uia_dll = LoadLibraryA("uiautomationcore.dll");
    g_uia.ole_dll = LoadLibraryA("oleaut32.dll");
    if (!g_uia.uia_dll || !g_uia.ole_dll) {
        if (g_uia.uia_dll) FreeLibrary(g_uia.uia_dll);
        if (g_uia.ole_dll) FreeLibrary(g_uia.ole_dll);
        g_uia.uia_dll = 0;
        g_uia.ole_dll = 0;
        return 0;
    }
    g_uia.return_raw        = (WinUiaReturnRawFn)(void *)GetProcAddress(g_uia.uia_dll, "UiaReturnRawElementProvider");
    g_uia.raise_event       = (WinUiaRaiseEventFn)(void *)GetProcAddress(g_uia.uia_dll, "UiaRaiseAutomationEvent");
    g_uia.raise_prop        = (WinUiaRaisePropFn)(void *)GetProcAddress(g_uia.uia_dll, "UiaRaiseAutomationPropertyChangedEvent");
    g_uia.clients_listening = (WinUiaClientsListeningFn)(void *)GetProcAddress(g_uia.uia_dll, "UiaClientsAreListening");
    g_uia.host_from_hwnd    = (WinUiaHostFromHwndFn)(void *)GetProcAddress(g_uia.uia_dll, "UiaHostProviderFromHwnd");
    g_uia.disconnect_all    = (WinUiaDisconnectAllFn)(void *)GetProcAddress(g_uia.uia_dll, "UiaDisconnectAllProviders");
    g_uia.sys_alloc_len     = (WinOleSysAllocLenFn)(void *)GetProcAddress(g_uia.ole_dll, "SysAllocStringLen");
    g_uia.sys_free          = (WinOleSysFreeFn)(void *)GetProcAddress(g_uia.ole_dll, "SysFreeString");
    g_uia.sa_create_vec     = (WinOleSaCreateVecFn)(void *)GetProcAddress(g_uia.ole_dll, "SafeArrayCreateVector");
    g_uia.sa_access         = (WinOleSaAccessFn)(void *)GetProcAddress(g_uia.ole_dll, "SafeArrayAccessData");
    g_uia.sa_unaccess       = (WinOleSaUnaccessFn)(void *)GetProcAddress(g_uia.ole_dll, "SafeArrayUnaccessData");
    g_uia.sa_destroy        = (WinOleSaDestroyFn)(void *)GetProcAddress(g_uia.ole_dll, "SafeArrayDestroy");

    if (!g_uia.return_raw || !g_uia.raise_event || !g_uia.raise_prop ||
        !g_uia.clients_listening || !g_uia.host_from_hwnd ||
        !g_uia.sys_alloc_len || !g_uia.sys_free) {
        FreeLibrary(g_uia.uia_dll);
        FreeLibrary(g_uia.ole_dll);
        g_uia.uia_dll = 0;
        g_uia.ole_dll = 0;
        return 0;
    }
    g_uia.loaded = 1;
    return 1;
}

static BSTR win32_uia_bstr_from_str(Str s) {
    if (!g_uia.sys_alloc_len || s.len <= 0) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wbuf = arena_push(scratch.arena, wchar_t, WIN32_UIA_WBUF_CAP);
    i32 n = (i32)win32_utf8_to_wide((const char *)s.data, s.len, wbuf, WIN32_UIA_WBUF_CAP);
    BSTR out = (n > 0) ? g_uia.sys_alloc_len(wbuf, (UINT)n) : 0;
    scratch_end(scratch);
    return out;
}

static i32 win32_uia_role_to_ct(BaseAxRole role) {
    switch (role) {
        case AX_ROLE_BUTTON:    return UIA_CT_BUTTON;
        case AX_ROLE_CHECKBOX:  return UIA_CT_CHECKBOX;
        case AX_ROLE_COMBO:     return UIA_CT_COMBOBOX;
        case AX_ROLE_TEXTFIELD: return UIA_CT_EDIT;
        case AX_ROLE_IMAGE:     return UIA_CT_IMAGE;
        case AX_ROLE_LISTITEM:  return UIA_CT_LISTITEM;
        case AX_ROLE_MENU:      return UIA_CT_MENU;
        case AX_ROLE_MENUBAR:   return UIA_CT_MENUBAR;
        case AX_ROLE_MENUITEM:  return UIA_CT_MENUITEM;
        case AX_ROLE_SLIDER:    return UIA_CT_SLIDER;
        case AX_ROLE_STATUSBAR: return UIA_CT_STATUSBAR;
        case AX_ROLE_TABLIST:   return UIA_CT_TAB;
        case AX_ROLE_TAB:       return UIA_CT_TABITEM;
        case AX_ROLE_TEXT:      return UIA_CT_TEXT;
        case AX_ROLE_TREEITEM:  return UIA_CT_TREEITEM;
        case AX_ROLE_DOCUMENT:  return UIA_CT_DOCUMENT;
        case AX_ROLE_DIALOG:
        case AX_ROLE_WINDOW:
        default:                return UIA_CT_WINDOW;
    }
}

static const BaseAxNode *win32_uia_find_node(u32 id, const BaseAxBuf **out_buf, i32 *out_idx) {
    const BaseAxBuf *b = base_ax_active(g_uia.published_tree);
    if (out_buf) *out_buf = b;
    if (!b || b->count <= 0) {
        if (out_idx) *out_idx = IDX_NONE;
        return 0;
    }
    i32 idx = base_ax_buf_find_by_id(b, id);
    if (out_idx) *out_idx = idx;
    return (idx >= 0 && idx < b->count) ? &b->nodes[idx] : 0;
}

static Str win32_uia_node_value(const BaseAxBuf *b, const BaseAxNode *n) {
    if (!n) return STR_EMPTY;
    if (n->value.len > 0) return n->value;
    if (n->role == AX_ROLE_DOCUMENT && b && b->has_doc) {
        if (b->doc.has_sel && b->doc.sel_text.len > 0) return b->doc.sel_text;
        return b->doc.cur_line;
    }
    return STR_EMPTY;
}

static HRESULT win32_uia_qi_impl(WinUiaProvider *p, REFIID riid, void **out) {
    if (!out) return E_POINTER;
    *out = 0;
    if (win32_uia_guid_eq(riid, &WIN32_IID_IUNKNOWN) ||
        win32_uia_guid_eq(riid, &WIN32_IID_UIA_SIMPLE)) {
        *out = (void *)&p->simple_vtbl;
    } else if (win32_uia_guid_eq(riid, &WIN32_IID_UIA_FRAGMENT)) {
        *out = (void *)&p->frag_vtbl;
    } else if (p->is_root && win32_uia_guid_eq(riid, &WIN32_IID_UIA_FRAG_ROOT)) {
        *out = (void *)&p->root_vtbl;
    } else if (win32_uia_guid_eq(riid, &WIN32_IID_UIA_VALUE)) {
        *out = (void *)&p->value_vtbl;
    } else {
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&p->refs);
    return S_OK;
}

static ULONG win32_uia_addref_impl(WinUiaProvider *p) {
    return (ULONG)InterlockedIncrement(&p->refs);
}

static ULONG win32_uia_release_impl(WinUiaProvider *p) {
    LONG r = InterlockedDecrement(&p->refs);
    if (r == 0) os_mem_free(p);
    return (ULONG)r;
}

/* ---- IRawElementProviderSimple ---- */

static HRESULT STDMETHODCALLTYPE uia_simple_qi(void *self, REFIID riid, void **out) {
    WinUiaProvider *p = (WinUiaProvider *)self;
    return win32_uia_qi_impl(p, riid, out);
}
static ULONG STDMETHODCALLTYPE uia_simple_addref(void *self) {
    return win32_uia_addref_impl((WinUiaProvider *)self);
}
static ULONG STDMETHODCALLTYPE uia_simple_release(void *self) {
    return win32_uia_release_impl((WinUiaProvider *)self);
}
static HRESULT STDMETHODCALLTYPE uia_simple_opts(void *self, i32 *out_opts) {
    (void)self;
    if (!out_opts) return E_POINTER;
    *out_opts = UIA_PROV_OPT_SERVER_SIDE | UIA_PROV_OPT_USE_COM_THREADING;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_simple_pattern(void *self, i32 pattern_id, void **out_pat) {
    if (!out_pat) return E_POINTER;
    *out_pat = 0;
    WinUiaProvider *p = (WinUiaProvider *)self;
    if (pattern_id == UIA_PATTERN_VALUE && !p->is_live) {
        const BaseAxBuf *b = 0;
        const BaseAxNode *n = win32_uia_find_node(p->node_id, &b, 0);
        if (n && (n->role == AX_ROLE_DOCUMENT || n->role == AX_ROLE_TEXTFIELD ||
                  n->role == AX_ROLE_COMBO || n->role == AX_ROLE_SLIDER || n->value.len > 0)) {
            InterlockedIncrement(&p->refs);
            *out_pat = (void *)&p->value_vtbl;
        }
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_simple_prop(void *self, i32 prop_id, VARIANT *out_val) {
    if (!out_val) return E_POINTER;
    mem_zero(out_val, sizeof(*out_val));
    WinUiaProvider *p = (WinUiaProvider *)self;
    if (p->is_live) {
        if (prop_id == UIA_PROP_CONTROL_TYPE) {
            out_val->vt = VT_I4;
            out_val->lVal = UIA_CT_TEXT;
        } else if (prop_id == UIA_PROP_NAME) {
            out_val->vt = VT_BSTR;
            out_val->bstrVal = win32_uia_bstr_from_str(str_from_cstr(g_uia.live_text));
        } else if (prop_id == UIA_PROP_LIVE_SETTING) {
            out_val->vt = VT_I4;
            out_val->lVal = g_uia.live_setting ? g_uia.live_setting : UIA_LIVE_POLITE;
        } else if (prop_id == UIA_PROP_IS_CONTROL_ELEM || prop_id == UIA_PROP_IS_CONTENT_ELEM) {
            out_val->vt = VT_BOOL;
            out_val->boolVal = VARIANT_TRUE;
        }
        return S_OK;
    }

    const BaseAxBuf *b = 0;
    const BaseAxNode *n = win32_uia_find_node(p->node_id, &b, 0);
    if (prop_id == UIA_PROP_CONTROL_TYPE) {
        out_val->vt = VT_I4;
        out_val->lVal = n ? win32_uia_role_to_ct(n->role) : UIA_CT_WINDOW;
    } else if (prop_id == UIA_PROP_NAME) {
        Str nm = (n && n->name.len > 0) ? n->name
                                        : (p->is_root ? str_from_cstr(g_win.pending_title) : STR_EMPTY);
        if (nm.len > 0) {
            out_val->vt = VT_BSTR;
            out_val->bstrVal = win32_uia_bstr_from_str(nm);
        }
    } else if (prop_id == UIA_PROP_HELP_TEXT) {
        if (n && n->help.len > 0) {
            out_val->vt = VT_BSTR;
            out_val->bstrVal = win32_uia_bstr_from_str(n->help);
        }
    } else if (prop_id == UIA_PROP_IS_ENABLED) {
        b32 dis = (n && (n->state & AX_ST_DISABLED)) ? 1 : 0;
        out_val->vt = VT_BOOL;
        out_val->boolVal = dis ? VARIANT_FALSE : VARIANT_TRUE;
    } else if (prop_id == UIA_PROP_HAS_KB_FOCUS) {
        b32 foc = (n && (n->state & AX_ST_FOCUSED)) ? 1 : 0;
        out_val->vt = VT_BOOL;
        out_val->boolVal = foc ? VARIANT_TRUE : VARIANT_FALSE;
    } else if (prop_id == UIA_PROP_IS_KB_FOCUSABLE) {
        b32 dis = (n && (n->state & AX_ST_DISABLED)) ? 1 : 0;
        out_val->vt = VT_BOOL;
        out_val->boolVal = dis ? VARIANT_FALSE : VARIANT_TRUE;
    } else if (prop_id == UIA_PROP_IS_CONTROL_ELEM || prop_id == UIA_PROP_IS_CONTENT_ELEM) {
        out_val->vt = VT_BOOL;
        out_val->boolVal = VARIANT_TRUE;
    } else if (prop_id == UIA_PROP_VALUE_VALUE) {
        Str val = win32_uia_node_value(b, n);
        if (val.len > 0) {
            out_val->vt = VT_BSTR;
            out_val->bstrVal = win32_uia_bstr_from_str(val);
        }
    } else if (prop_id == UIA_PROP_VALUE_READONLY) {
        b32 ro = (n && (n->state & AX_ST_READONLY)) ? 1 : 0;
        out_val->vt = VT_BOOL;
        out_val->boolVal = ro ? VARIANT_TRUE : VARIANT_FALSE;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_simple_host(void *self, void **out_host) {
    if (!out_host) return E_POINTER;
    *out_host = 0;
    WinUiaProvider *p = (WinUiaProvider *)self;
    if (p->is_root && g_win.hwnd && g_uia.host_from_hwnd) {
        return g_uia.host_from_hwnd(g_win.hwnd, out_host);
    }
    return S_OK;
}

/* ---- IRawElementProviderFragment ---- */

static WinUiaProvider *uia_from_frag(void *self) {
    return (WinUiaProvider *)((u8 *)self - __builtin_offsetof(WinUiaProvider, frag_vtbl));
}
static HRESULT STDMETHODCALLTYPE uia_frag_qi(void *self, REFIID riid, void **out) {
    return win32_uia_qi_impl(uia_from_frag(self), riid, out);
}
static ULONG STDMETHODCALLTYPE uia_frag_addref(void *self) {
    return win32_uia_addref_impl(uia_from_frag(self));
}
static ULONG STDMETHODCALLTYPE uia_frag_release(void *self) {
    return win32_uia_release_impl(uia_from_frag(self));
}
static HRESULT STDMETHODCALLTYPE uia_frag_navigate(void *self, i32 dir, void **out_frag) {
    if (!out_frag) return E_POINTER;
    *out_frag = 0;
    WinUiaProvider *p = uia_from_frag(self);
    if (p->is_live) {
        if (dir == UIA_NAV_PARENT && g_uia.root_prov) {
            InterlockedIncrement(&g_uia.root_prov->refs);
            *out_frag = (void *)&g_uia.root_prov->frag_vtbl;
        }
        return S_OK;
    }
    const BaseAxBuf *b = 0;
    i32 idx = IDX_NONE;
    const BaseAxNode *n = win32_uia_find_node(p->node_id, &b, &idx);
    if (!n || !b) return S_OK;

    i32 target = IDX_NONE;
    if (dir == UIA_NAV_PARENT) {
        target = n->parent;
    } else if (dir == UIA_NAV_FIRST_CHILD) {
        target = n->first_child;
    } else if (dir == UIA_NAV_NEXT_SIBLING) {
        target = n->next_sibling;
    } else if (dir == UIA_NAV_LAST_CHILD) {
        i32 c = n->first_child;
        while (c >= 0 && b->nodes[c].next_sibling >= 0) c = b->nodes[c].next_sibling;
        target = c;
    } else if (dir == UIA_NAV_PREV_SIBLING && n->parent >= 0) {
        i32 c = b->nodes[n->parent].first_child;
        while (c >= 0 && b->nodes[c].next_sibling != idx) c = b->nodes[c].next_sibling;
        if (c >= 0 && b->nodes[c].next_sibling == idx) target = c;
    }

    if (target >= 0 && target < b->count) {
        if (target == 0 && g_uia.root_prov) {
            InterlockedIncrement(&g_uia.root_prov->refs);
            *out_frag = (void *)&g_uia.root_prov->frag_vtbl;
        } else {
            WinUiaProvider *np = win32_uia_create_prov(b->nodes[target].id, target == 0, 0);
            if (np) *out_frag = (void *)&np->frag_vtbl;
        }
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_frag_runtime_id(void *self, SAFEARRAY **out_rid) {
    if (!out_rid) return E_POINTER;
    *out_rid = 0;
    WinUiaProvider *p = uia_from_frag(self);
    if (p->is_root || !g_uia.sa_create_vec || !g_uia.sa_access || !g_uia.sa_unaccess) {
        return S_OK;
    }
    SAFEARRAY *sa = g_uia.sa_create_vec(VT_I4, 0, WIN32_UIA_RUNTIME_ID_LEN);
    if (!sa) return E_OUTOFMEMORY;
    i32 *data = 0;
    if (SUCCEEDED(g_uia.sa_access(sa, (void **)&data)) && data) {
        data[0] = UIA_APPEND_RUNTIME_ID;
        data[1] = (i32)p->node_id;
        g_uia.sa_unaccess(sa);
    }
    *out_rid = sa;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_frag_bounds(void *self, WinUiaRect *out_rect) {
    if (!out_rect) return E_POINTER;
    mem_zero(out_rect, sizeof(*out_rect));
    WinUiaProvider *p = uia_from_frag(self);
    const BaseAxNode *n = p->is_live ? 0 : win32_uia_find_node(p->node_id, 0, 0);
    if (n && g_win.hwnd) {
        POINT pt = { n->rect.x, n->rect.y };
        ClientToScreen(g_win.hwnd, &pt);
        out_rect->left = (f64)pt.x;
        out_rect->top = (f64)pt.y;
        out_rect->width = (f64)n->rect.w;
        out_rect->height = (f64)n->rect.h;
    } else if (g_win.hwnd) {
        RECT wr = {0};
        if (GetWindowRect(g_win.hwnd, &wr)) {
            out_rect->left = (f64)wr.left;
            out_rect->top = (f64)wr.top;
            out_rect->width = (f64)(wr.right - wr.left);
            out_rect->height = (f64)(wr.bottom - wr.top);
        }
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_frag_embedded(void *self, SAFEARRAY **out_roots) {
    (void)self;
    if (!out_roots) return E_POINTER;
    *out_roots = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_frag_set_focus(void *self) {
    (void)self;
    if (g_win.hwnd) SetFocus(g_win.hwnd);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_frag_get_root(void *self, void **out_root) {
    (void)self;
    if (!out_root) return E_POINTER;
    *out_root = 0;
    if (g_uia.root_prov) {
        InterlockedIncrement(&g_uia.root_prov->refs);
        *out_root = (void *)&g_uia.root_prov->root_vtbl;
    }
    return S_OK;
}

/* ---- IRawElementProviderFragmentRoot ---- */

static WinUiaProvider *uia_from_root(void *self) {
    return (WinUiaProvider *)((u8 *)self - __builtin_offsetof(WinUiaProvider, root_vtbl));
}
static HRESULT STDMETHODCALLTYPE uia_root_qi(void *self, REFIID riid, void **out) {
    return win32_uia_qi_impl(uia_from_root(self), riid, out);
}
static ULONG STDMETHODCALLTYPE uia_root_addref(void *self) {
    return win32_uia_addref_impl(uia_from_root(self));
}
static ULONG STDMETHODCALLTYPE uia_root_release(void *self) {
    return win32_uia_release_impl(uia_from_root(self));
}
static HRESULT STDMETHODCALLTYPE uia_root_from_point(void *self, f64 x, f64 y, void **out_frag) {
    (void)self;
    if (!out_frag) return E_POINTER;
    *out_frag = 0;
    if (!g_win.hwnd) return S_OK;
    POINT pt = { (LONG)x, (LONG)y };
    ScreenToClient(g_win.hwnd, &pt);
    const BaseAxBuf *b = base_ax_active(g_uia.published_tree);
    i32 hit = base_ax_hit_test(g_uia.published_tree, (i32)pt.x, (i32)pt.y);
    if (hit > 0 && b && hit < b->count) {
        WinUiaProvider *np = win32_uia_create_prov(b->nodes[hit].id, 0, 0);
        if (np) *out_frag = (void *)&np->frag_vtbl;
    } else if (g_uia.root_prov) {
        InterlockedIncrement(&g_uia.root_prov->refs);
        *out_frag = (void *)&g_uia.root_prov->frag_vtbl;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_root_get_focus(void *self, void **out_frag) {
    (void)self;
    if (!out_frag) return E_POINTER;
    *out_frag = 0;
    const BaseAxBuf *b = base_ax_active(g_uia.published_tree);
    if (b && b->focus_idx > 0 && b->focus_idx < b->count) {
        WinUiaProvider *np = win32_uia_create_prov(b->nodes[b->focus_idx].id, 0, 0);
        if (np) *out_frag = (void *)&np->frag_vtbl;
    } else if (g_uia.root_prov) {
        InterlockedIncrement(&g_uia.root_prov->refs);
        *out_frag = (void *)&g_uia.root_prov->frag_vtbl;
    }
    return S_OK;
}

/* ---- IValueProvider ---- */

static WinUiaProvider *uia_from_val(void *self) {
    return (WinUiaProvider *)((u8 *)self - __builtin_offsetof(WinUiaProvider, value_vtbl));
}
static HRESULT STDMETHODCALLTYPE uia_val_qi(void *self, REFIID riid, void **out) {
    return win32_uia_qi_impl(uia_from_val(self), riid, out);
}
static ULONG STDMETHODCALLTYPE uia_val_addref(void *self) {
    return win32_uia_addref_impl(uia_from_val(self));
}
static ULONG STDMETHODCALLTYPE uia_val_release(void *self) {
    return win32_uia_release_impl(uia_from_val(self));
}
static HRESULT STDMETHODCALLTYPE uia_val_set(void *self, LPCWSTR val) {
    (void)self;
    (void)val;
    return E_NOTIMPL;
}
static HRESULT STDMETHODCALLTYPE uia_val_get(void *self, BSTR *out_val) {
    if (!out_val) return E_POINTER;
    *out_val = 0;
    WinUiaProvider *p = uia_from_val(self);
    const BaseAxBuf *b = 0;
    const BaseAxNode *n = win32_uia_find_node(p->node_id, &b, 0);
    Str v = win32_uia_node_value(b, n);
    if (v.len > 0) *out_val = win32_uia_bstr_from_str(v);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE uia_val_readonly(void *self, BOOL *out_ro) {
    if (!out_ro) return E_POINTER;
    WinUiaProvider *p = uia_from_val(self);
    const BaseAxNode *n = win32_uia_find_node(p->node_id, 0, 0);
    *out_ro = (n && (n->state & AX_ST_READONLY)) ? TRUE : FALSE;
    return S_OK;
}

static const WinUiaSimpleVtbl g_uia_simple_vtbl = {
    uia_simple_qi, uia_simple_addref, uia_simple_release,
    uia_simple_opts, uia_simple_pattern, uia_simple_prop, uia_simple_host,
};
static const WinUiaFragmentVtbl g_uia_frag_vtbl = {
    uia_frag_qi, uia_frag_addref, uia_frag_release,
    uia_frag_navigate, uia_frag_runtime_id, uia_frag_bounds,
    uia_frag_embedded, uia_frag_set_focus, uia_frag_get_root,
};
static const WinUiaFragRootVtbl g_uia_root_vtbl = {
    uia_root_qi, uia_root_addref, uia_root_release,
    uia_root_from_point, uia_root_get_focus,
};
static const WinUiaValueVtbl g_uia_val_vtbl = {
    uia_val_qi, uia_val_addref, uia_val_release,
    uia_val_set, uia_val_get, uia_val_readonly,
};

static WinUiaProvider *win32_uia_create_prov(u32 node_id, b32 is_root, b32 is_live) {
    WinUiaProvider *p = (WinUiaProvider *)os_mem_calloc(1u, sizeof(WinUiaProvider));
    if (!p) return 0;
    p->simple_vtbl = &g_uia_simple_vtbl;
    p->frag_vtbl = &g_uia_frag_vtbl;
    p->root_vtbl = &g_uia_root_vtbl;
    p->value_vtbl = &g_uia_val_vtbl;
    p->refs = 1;
    p->node_id = node_id;
    p->is_root = is_root ? 1 : 0;
    p->is_live = is_live ? 1 : 0;
    return p;
}

static LRESULT win32_a11y_handle_getobject(HWND hwnd, WPARAM wp, LPARAM lp) {
    g_uia.wm_getobject_seen = 1;
    if (!win32_uia_load()) return DefWindowProcW(hwnd, WM_GETOBJECT, wp, lp);
    if (!g_uia.root_prov) {
        g_uia.root_prov = win32_uia_create_prov(BASE_AX_ROOT_ID, 1, 0);
    }
    if (!g_uia.root_prov) return 0;
    return g_uia.return_raw(hwnd, wp, lp, (void *)&g_uia.root_prov->simple_vtbl);
}

b32 os_a11y_is_active(void) {
    if (g_uia.wm_getobject_seen) return 1;
    if (g_uia.clients_listening) return g_uia.clients_listening() ? 1 : 0;
    HMODULE mod = GetModuleHandleA("uiautomationcore.dll");
    if (mod && win32_uia_load() && g_uia.clients_listening) {
        return g_uia.clients_listening() ? 1 : 0;
    }
    return 0;
}

void os_a11y_publish(const void *ax_tree) {
    g_uia.published_tree = (const BaseAxTree *)ax_tree;
    if (!os_a11y_is_active() || !ax_tree || !win32_uia_load()) return;
    const BaseAxTree *tree = (const BaseAxTree *)ax_tree;
    const BaseAxBuf *b = base_ax_active(tree);
    if (!b) return;

    i32 ev_cnt = 0;
    const BaseAxEvent *evs = base_ax_events(tree, &ev_cnt);
    for (i32 i = 0; i < ev_cnt; ++i) {
        const BaseAxEvent *ev = &evs[i];
        WinUiaProvider *prov = (ev->node_id == BASE_AX_ROOT_ID && g_uia.root_prov)
                                   ? g_uia.root_prov
                                   : win32_uia_create_prov(ev->node_id, ev->node_id == BASE_AX_ROOT_ID, 0);
        if (!prov) continue;
        b32 owned = (prov != g_uia.root_prov) ? 1 : 0;

        if (ev->kind == AX_EV_FOCUS) {
            g_uia.raise_event((void *)&prov->simple_vtbl, UIA_EV_FOCUS_CHANGED);
        } else if (ev->kind == AX_EV_VALUE && ev->node_idx >= 0 && ev->node_idx < b->count) {
            VARIANT ov = {0};
            VARIANT nv = {0};
            nv.vt = VT_BSTR;
            nv.bstrVal = win32_uia_bstr_from_str(b->nodes[ev->node_idx].value);
            g_uia.raise_prop((void *)&prov->simple_vtbl, UIA_PROP_VALUE_VALUE, ov, nv);
            if (nv.bstrVal) g_uia.sys_free(nv.bstrVal);
        } else if (ev->kind == AX_EV_DOC_CARET || ev->kind == AX_EV_DOC_SEL) {
            g_uia.raise_event((void *)&prov->simple_vtbl, UIA_EV_TEXT_SELECTION_CHANGED);
        }
        if (owned) win32_uia_release_impl(prov);
    }
}

void os_a11y_announce(Str text, b32 polite) {
    if (!os_a11y_is_active() || text.len <= 0 || !win32_uia_load()) return;
    cstr_copy(g_uia.live_text, (isize)sizeof(g_uia.live_text), text);
    g_uia.live_setting = polite ? UIA_LIVE_POLITE : UIA_LIVE_ASSERTIVE;
    if (!g_uia.live_prov) {
        g_uia.live_prov = win32_uia_create_prov(WIN32_UIA_LIVE_NODE_ID, 0, 1);
    }
    if (g_uia.live_prov) {
        g_uia.raise_event((void *)&g_uia.live_prov->simple_vtbl, UIA_EV_LIVE_REGION_CHANGED);
    }
}

static void win32_a11y_shutdown(void) {
    if (g_uia.loaded && g_uia.disconnect_all) g_uia.disconnect_all();
    if (g_uia.live_prov) {
        win32_uia_release_impl(g_uia.live_prov);
        g_uia.live_prov = 0;
    }
    if (g_uia.root_prov) {
        win32_uia_release_impl(g_uia.root_prov);
        g_uia.root_prov = 0;
    }
    if (g_uia.uia_dll) FreeLibrary(g_uia.uia_dll);
    if (g_uia.ole_dll) FreeLibrary(g_uia.ole_dll);
    mem_zero(&g_uia, sizeof(g_uia));
}
