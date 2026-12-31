#pragma once

/*
 * platform/os_win32_dnd_src.h — CRT-Free Win64 COM OLE Drag-and-Drop (Pure C11).
 * Implements IDataObject + IEnumFORMATETC + IDropSource (outgoing copy drag of UTF-16 text
 * and CF_HDROP files/images) and IDropTarget (incoming drop of files & text).
 * Zero msvcrt.dll, zero -luuid (IIDs defined locally).
 */

#include <ole2.h>
#include <shlobj.h>

static const GUID kWin32IidIUnknown      = { 0x00000000u, 0x0000u, 0x0000u, { 0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u } };
static const GUID kWin32IidIEnumFormatEtc = { 0x00000103u, 0x0000u, 0x0000u, { 0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u } };
static const GUID kWin32IidIDataObject   = { 0x0000010Eu, 0x0000u, 0x0000u, { 0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u } };
static const GUID kWin32IidIDropSource   = { 0x00000121u, 0x0000u, 0x0000u, { 0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u } };
static const GUID kWin32IidIDropTarget   = { 0x00000122u, 0x0000u, 0x0000u, { 0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u } };

static b32 win32_guid_eq(REFIID a, const GUID *b) {
    return (a && b && mem_eq(a, b, sizeof(GUID))) ? 1 : 0;
}

/* ---- IEnumFORMATETC ---- */

typedef struct {
    IEnumFORMATETC iface;
    LONG           ref_count;
    FORMATETC      fmt;
    ULONG          idx;
} Win32EnumFormatEtc;

static IEnumFORMATETC *win32_enum_fmt_create(const FORMATETC *fmt, ULONG idx);

static HRESULT STDMETHODCALLTYPE win32_enum_qi(IEnumFORMATETC *This, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (win32_guid_eq(riid, &kWin32IidIUnknown) || win32_guid_eq(riid, &kWin32IidIEnumFormatEtc)) {
        *ppv = This;
        IEnumFORMATETC_AddRef(This);
        return S_OK;
    }
    *ppv = 0;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE win32_enum_addref(IEnumFORMATETC *This) {
    return (ULONG)InterlockedIncrement(&((Win32EnumFormatEtc *)This)->ref_count);
}

static ULONG STDMETHODCALLTYPE win32_enum_release(IEnumFORMATETC *This) {
    Win32EnumFormatEtc *self = (Win32EnumFormatEtc *)This;
    ULONG r = (ULONG)InterlockedDecrement(&self->ref_count);
    if (r == 0u) os_mem_free(self);
    return r;
}

static HRESULT STDMETHODCALLTYPE win32_enum_next(IEnumFORMATETC *This, ULONG celt,
                                                 FORMATETC *rgelt, ULONG *pceltFetched) {
    Win32EnumFormatEtc *self = (Win32EnumFormatEtc *)This;
    if (!rgelt || (celt > 1u && !pceltFetched)) return E_INVALIDARG;
    ULONG fetched = 0u;
    if (celt > 0u && self->idx == 0u) {
        rgelt[0] = self->fmt;
        self->idx = 1u;
        fetched = 1u;
    }
    if (pceltFetched) *pceltFetched = fetched;
    return (fetched == celt) ? S_OK : S_FALSE;
}

static HRESULT STDMETHODCALLTYPE win32_enum_skip(IEnumFORMATETC *This, ULONG celt) {
    Win32EnumFormatEtc *self = (Win32EnumFormatEtc *)This;
    if (celt == 0u) return S_OK;
    b32 ok = (self->idx == 0u && celt == 1u) ? 1 : 0;
    self->idx = 1u;
    return ok ? S_OK : S_FALSE;
}

static HRESULT STDMETHODCALLTYPE win32_enum_reset(IEnumFORMATETC *This) {
    ((Win32EnumFormatEtc *)This)->idx = 0u;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win32_enum_clone(IEnumFORMATETC *This, IEnumFORMATETC **ppenum) {
    Win32EnumFormatEtc *self = (Win32EnumFormatEtc *)This;
    if (!ppenum) return E_POINTER;
    *ppenum = win32_enum_fmt_create(&self->fmt, self->idx);
    return (*ppenum) ? S_OK : E_OUTOFMEMORY;
}

static IEnumFORMATETCVtbl kWin32EnumFmtVtbl = {
    win32_enum_qi, win32_enum_addref, win32_enum_release,
    win32_enum_next, win32_enum_skip, win32_enum_reset, win32_enum_clone,
};

static IEnumFORMATETC *win32_enum_fmt_create(const FORMATETC *fmt, ULONG idx) {
    Win32EnumFormatEtc *obj = (Win32EnumFormatEtc *)os_mem_alloc(sizeof(Win32EnumFormatEtc));
    if (!obj) return 0;
    obj->iface.lpVtbl = &kWin32EnumFmtVtbl;
    obj->ref_count = 1;
    obj->fmt = *fmt;
    obj->idx = idx;
    return &obj->iface;
}

/* ---- IDataObject ---- */

typedef struct {
    IDataObject iface;
    LONG        ref_count;
    FORMATETC   fmt;
    u8         *payload;
    usize       payload_len;
} Win32DataObject;

static HRESULT STDMETHODCALLTYPE win32_data_qi(IDataObject *This, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (win32_guid_eq(riid, &kWin32IidIUnknown) || win32_guid_eq(riid, &kWin32IidIDataObject)) {
        *ppv = This;
        IDataObject_AddRef(This);
        return S_OK;
    }
    *ppv = 0;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE win32_data_addref(IDataObject *This) {
    return (ULONG)InterlockedIncrement(&((Win32DataObject *)This)->ref_count);
}

static ULONG STDMETHODCALLTYPE win32_data_release(IDataObject *This) {
    Win32DataObject *self = (Win32DataObject *)This;
    ULONG r = (ULONG)InterlockedDecrement(&self->ref_count);
    if (r == 0u) {
        os_mem_free(self->payload);
        os_mem_free(self);
    }
    return r;
}

static b32 win32_data_matches(const Win32DataObject *self, const FORMATETC *pfmt) {
    if (!pfmt || pfmt->cfFormat != self->fmt.cfFormat) return 0;
    if ((pfmt->dwAspect & DVASPECT_CONTENT) == 0 || (pfmt->tymed & TYMED_HGLOBAL) == 0) return 0;
    return (pfmt->lindex == -1 || pfmt->lindex == 0) ? 1 : 0;
}

static HRESULT STDMETHODCALLTYPE win32_data_get_data(IDataObject *This, FORMATETC *pfmt,
                                                     STGMEDIUM *pmed) {
    Win32DataObject *self = (Win32DataObject *)This;
    if (!pfmt || !pmed) return E_INVALIDARG;
    if (!win32_data_matches(self, pfmt)) return DV_E_FORMATETC;
    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, self->payload_len);
    if (!hmem) return E_OUTOFMEMORY;
    void *dst = GlobalLock(hmem);
    if (!dst) {
        GlobalFree(hmem);
        return E_OUTOFMEMORY;
    }
    mem_copy(dst, self->payload, self->payload_len);
    GlobalUnlock(hmem);
    pmed->tymed = TYMED_HGLOBAL;
    pmed->hGlobal = hmem;
    pmed->pUnkForRelease = 0;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win32_data_get_data_here(IDataObject *This, FORMATETC *pfmt,
                                                          STGMEDIUM *pmed) {
    (void)This;
    (void)pfmt;
    (void)pmed;
    return DATA_E_FORMATETC;
}

static HRESULT STDMETHODCALLTYPE win32_data_query_get_data(IDataObject *This, FORMATETC *pfmt) {
    return win32_data_matches((const Win32DataObject *)This, pfmt) ? S_OK : DV_E_FORMATETC;
}

static HRESULT STDMETHODCALLTYPE win32_data_get_canonical(IDataObject *This, FORMATETC *pfmt_in,
                                                          FORMATETC *pfmt_out) {
    (void)This;
    (void)pfmt_in;
    if (!pfmt_out) return E_INVALIDARG;
    pfmt_out->ptd = 0;
    return DATA_S_SAMEFORMATETC;
}

static HRESULT STDMETHODCALLTYPE win32_data_set_data(IDataObject *This, FORMATETC *pfmt,
                                                     STGMEDIUM *pmed, BOOL fRelease) {
    (void)This;
    (void)pfmt;
    (void)pmed;
    (void)fRelease;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE win32_data_enum_fmt(IDataObject *This, DWORD dwDirection,
                                                     IEnumFORMATETC **ppenum) {
    Win32DataObject *self = (Win32DataObject *)This;
    if (!ppenum) return E_POINTER;
    if (dwDirection == DATADIR_GET) {
        *ppenum = win32_enum_fmt_create(&self->fmt, 0u);
        return (*ppenum) ? S_OK : E_OUTOFMEMORY;
    }
    *ppenum = 0;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE win32_data_dadvise(IDataObject *This, FORMATETC *pfmt,
                                                    DWORD advf, IAdviseSink *pSink, DWORD *pConn) {
    (void)This;
    (void)pfmt;
    (void)advf;
    (void)pSink;
    (void)pConn;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE win32_data_dunadvise(IDataObject *This, DWORD dwConn) {
    (void)This;
    (void)dwConn;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE win32_data_enum_dadvise(IDataObject *This, IEnumSTATDATA **ppenum) {
    (void)This;
    if (ppenum) *ppenum = 0;
    return OLE_E_ADVISENOTSUPPORTED;
}

static IDataObjectVtbl kWin32DataObjVtbl = {
    win32_data_qi, win32_data_addref, win32_data_release,
    win32_data_get_data, win32_data_get_data_here, win32_data_query_get_data,
    win32_data_get_canonical, win32_data_set_data, win32_data_enum_fmt,
    win32_data_dadvise, win32_data_dunadvise, win32_data_enum_dadvise,
};

/* ---- IDropSource ---- */

typedef struct {
    IDropSource iface;
    LONG        ref_count;
} Win32DropSource;

static HRESULT STDMETHODCALLTYPE win32_src_qi(IDropSource *This, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (win32_guid_eq(riid, &kWin32IidIUnknown) || win32_guid_eq(riid, &kWin32IidIDropSource)) {
        *ppv = This;
        IDropSource_AddRef(This);
        return S_OK;
    }
    *ppv = 0;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE win32_src_addref(IDropSource *This) {
    return (ULONG)InterlockedIncrement(&((Win32DropSource *)This)->ref_count);
}

static ULONG STDMETHODCALLTYPE win32_src_release(IDropSource *This) {
    Win32DropSource *self = (Win32DropSource *)This;
    ULONG r = (ULONG)InterlockedDecrement(&self->ref_count);
    if (r == 0u) os_mem_free(self);
    return r;
}

static HRESULT STDMETHODCALLTYPE win32_src_query_continue(IDropSource *This, BOOL fEscapePressed,
                                                          DWORD grfKeyState) {
    (void)This;
    if (fEscapePressed) return DRAGDROP_S_CANCEL;
    if ((grfKeyState & (MK_LBUTTON | MK_RBUTTON)) == 0) return DRAGDROP_S_DROP;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win32_src_give_feedback(IDropSource *This, DWORD dwEffect) {
    (void)This;
    (void)dwEffect;
    return DRAGDROP_S_USEDEFAULTCURSORS;
}

static IDropSourceVtbl kWin32DropSrcVtbl = {
    win32_src_qi, win32_src_addref, win32_src_release,
    win32_src_query_continue, win32_src_give_feedback,
};

/* ---- IDropTarget ---- */

typedef struct {
    IDropTarget iface;
    LONG        ref_count;
    b32         can_accept;
} Win32DropTarget;

static b32 win32_dataobj_has_cf(IDataObject *obj, CLIPFORMAT cf) {
    if (!obj) return 0;
    FORMATETC fmt = { cf, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    return (IDataObject_QueryGetData(obj, &fmt) == S_OK) ? 1 : 0;
}

static HRESULT STDMETHODCALLTYPE win32_tgt_qi(IDropTarget *This, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (win32_guid_eq(riid, &kWin32IidIUnknown) || win32_guid_eq(riid, &kWin32IidIDropTarget)) {
        *ppv = This;
        IDropTarget_AddRef(This);
        return S_OK;
    }
    *ppv = 0;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE win32_tgt_addref(IDropTarget *This) {
    return (ULONG)InterlockedIncrement(&((Win32DropTarget *)This)->ref_count);
}

static ULONG STDMETHODCALLTYPE win32_tgt_release(IDropTarget *This) {
    return (ULONG)InterlockedDecrement(&((Win32DropTarget *)This)->ref_count);
}

static HRESULT STDMETHODCALLTYPE win32_tgt_drag_enter(IDropTarget *This, IDataObject *pDataObj,
                                                      DWORD grfKeyState, POINTL pt, DWORD *pdwEffect) {
    (void)grfKeyState;
    (void)pt;
    Win32DropTarget *self = (Win32DropTarget *)This;
    b32 ok = (win32_dataobj_has_cf(pDataObj, CF_HDROP) ||
              win32_dataobj_has_cf(pDataObj, CF_UNICODETEXT)) ? 1 : 0;
    self->can_accept = ok;
    g_win_dnd.hovering = ok;
    if (pdwEffect) *pdwEffect = ok ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    g_win.exposed = 1;
    os_wake_event_loop();
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win32_tgt_drag_over(IDropTarget *This, DWORD grfKeyState,
                                                     POINTL pt, DWORD *pdwEffect) {
    (void)grfKeyState;
    (void)pt;
    b32 ok = ((Win32DropTarget *)This)->can_accept;
    g_win_dnd.hovering = ok;
    if (pdwEffect) *pdwEffect = ok ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    g_win.exposed = 1;
    os_wake_event_loop();
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win32_tgt_drag_leave(IDropTarget *This) {
    ((Win32DropTarget *)This)->can_accept = 0;
    g_win_dnd.hovering = 0;
    g_win.exposed = 1;
    os_wake_event_loop();
    return S_OK;
}

static b32 win32_tgt_extract_text(IDataObject *pDataObj) {
    FORMATETC fmt = { CF_UNICODETEXT, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM med = {0};
    if (FAILED(IDataObject_GetData(pDataObj, &fmt, &med))) return 0;
    b32 ok = 0;
    if (med.tymed == TYMED_HGLOBAL && med.hGlobal) {
        usize max_wc = (usize)GlobalSize(med.hGlobal) / sizeof(wchar_t);
        const wchar_t *ws = (const wchar_t *)GlobalLock(med.hGlobal);
        if (ws) {
            usize wlen = 0;
            while (wlen < max_wc && ws[wlen] != 0) ++wlen;
            if (wlen > 0 && wlen <= (usize)WIN32_CLIP_MAX_WCHARS) {
                int need = WideCharToMultiByte(CP_UTF8, 0, ws, (int)wlen, 0, 0, 0, 0);
                if (need > 0) {
                    char *ubuf = (char *)os_mem_alloc((usize)need + 1u);
                    if (ubuf) {
                        int wrote = WideCharToMultiByte(CP_UTF8, 0, ws, (int)wlen, ubuf, need, 0, 0);
                        if (wrote > 0) {
                            ubuf[wrote] = 0;
                            win32_dnd_free_text();
                            g_win_dnd.dropped_text = ubuf;
                            g_win_dnd.dropped_text_len = (isize)wrote;
                            ok = 1;
                        } else {
                            os_mem_free(ubuf);
                        }
                    }
                }
            }
            GlobalUnlock(med.hGlobal);
        }
    }
    ReleaseStgMedium(&med);
    return ok;
}

static HRESULT STDMETHODCALLTYPE win32_tgt_drop(IDropTarget *This, IDataObject *pDataObj,
                                                DWORD grfKeyState, POINTL pt, DWORD *pdwEffect) {
    (void)grfKeyState;
    (void)pt;
    ((Win32DropTarget *)This)->can_accept = 0;
    g_win_dnd.hovering = 0;
    b32 dropped = 0;

    if (pDataObj) {
        FORMATETC fmt_drop = { CF_HDROP, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM med = {0};
        if (SUCCEEDED(IDataObject_GetData(pDataObj, &fmt_drop, &med))) {
            if (med.tymed == TYMED_HGLOBAL && med.hGlobal) {
                win32_dnd_ingest_hdrop((HDROP)med.hGlobal, 0);
                dropped = 1;
            }
            ReleaseStgMedium(&med);
        }
        if (!dropped) dropped = win32_tgt_extract_text(pDataObj);
    }
    if (pdwEffect) *pdwEffect = dropped ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    g_win.exposed = 1;
    os_wake_event_loop();
    return S_OK;
}

static IDropTargetVtbl kWin32DropTargetVtbl = {
    win32_tgt_qi, win32_tgt_addref, win32_tgt_release,
    win32_tgt_drag_enter, win32_tgt_drag_over, win32_tgt_drag_leave, win32_tgt_drop,
};

static Win32DropTarget g_win_drop_target = { { &kWin32DropTargetVtbl }, 1, 0 };

/* ---- Outgoing Drag Helpers & Public API ---- */

static b32 win32_dnd_ensure_ole(void) {
    if (!g_win_dnd.ole_init && SUCCEEDED(OleInitialize(0))) {
        g_win_dnd.ole_init = 1;
    }
    return g_win_dnd.ole_init;
}

static void win32_dnd_register_target(HWND hwnd) {
    if (!hwnd) return;
    if (win32_dnd_ensure_ole() && SUCCEEDED(RegisterDragDrop(hwnd, &g_win_drop_target.iface))) {
        g_win_dnd.drop_registered = 1;
    } else {
        DragAcceptFiles(hwnd, TRUE);
    }
}

static void win32_dnd_revoke(HWND hwnd) {
    if (g_win_dnd.drop_registered && hwnd) {
        RevokeDragDrop(hwnd);
        g_win_dnd.drop_registered = 0;
    }
}

static void win32_dnd_uninit_ole(void) {
    if (g_win_dnd.ole_init) {
        OleUninitialize();
        g_win_dnd.ole_init = 0;
    }
}

static b32 win32_dnd_run_drag(CLIPFORMAT cf, u8 *payload, usize payload_len) {
    if (!payload || payload_len == 0u || !win32_dnd_ensure_ole()) {
        os_mem_free(payload);
        return 0;
    }
    Win32DataObject *obj = (Win32DataObject *)os_mem_alloc(sizeof(Win32DataObject));
    Win32DropSource *src = (Win32DropSource *)os_mem_alloc(sizeof(Win32DropSource));
    if (!obj || !src) {
        os_mem_free(obj);
        os_mem_free(src);
        os_mem_free(payload);
        return 0;
    }
    obj->iface.lpVtbl = &kWin32DataObjVtbl;
    obj->ref_count = 1;
    obj->fmt = (FORMATETC){ cf, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    obj->payload = payload;
    obj->payload_len = payload_len;

    src->iface.lpVtbl = &kWin32DropSrcVtbl;
    src->ref_count = 1;

    if (g_win.hwnd && GetCapture() == g_win.hwnd) ReleaseCapture();
    DWORD eff = DROPEFFECT_NONE;
    HRESULT hr = DoDragDrop(&obj->iface, &src->iface, DROPEFFECT_COPY, &eff);
    IDataObject_Release(&obj->iface);
    IDropSource_Release(&src->iface);
    return (hr == DRAGDROP_S_DROP && eff != DROPEFFECT_NONE) ? 1 : 0;
}

b32 os_window_begin_drag_text(Str utf8_text) {
    if (!utf8_text.data || utf8_text.len <= 0) return 0;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, (const char *)utf8_text.data, (int)utf8_text.len, 0, 0);
    if (wlen <= 0) return 0;
    usize bytes = ((usize)wlen + 1u) * sizeof(wchar_t);
    wchar_t *wbuf = (wchar_t *)os_mem_alloc(bytes);
    if (!wbuf) return 0;
    MultiByteToWideChar(CP_UTF8, 0, (const char *)utf8_text.data, (int)utf8_text.len, wbuf, wlen);
    wbuf[wlen] = 0;
    return win32_dnd_run_drag(CF_UNICODETEXT, (u8 *)wbuf, bytes);
}

b32 os_window_begin_drag_file(const char *abs_path) {
    if (!abs_path || !abs_path[0]) return 0;
    isize plen = cstr_len(abs_path);
    int wlen = MultiByteToWideChar(CP_UTF8, 0, abs_path, (int)plen, 0, 0);
    if (wlen <= 0) return 0;
    usize total = sizeof(DROPFILES) + ((usize)wlen + 2u) * sizeof(wchar_t);
    u8 *buf = (u8 *)os_mem_calloc(1u, total);
    if (!buf) return 0;
    DROPFILES *df = (DROPFILES *)buf;
    df->pFiles = (DWORD)sizeof(DROPFILES);
    df->fWide = TRUE;
    wchar_t *dst = (wchar_t *)(buf + sizeof(DROPFILES));
    MultiByteToWideChar(CP_UTF8, 0, abs_path, (int)plen, dst, wlen);
    for (int i = 0; i < wlen; ++i) {
        if (dst[i] == L'/') dst[i] = L'\\';
    }
    dst[wlen] = 0;
    dst[wlen + 1] = 0;
    return win32_dnd_run_drag(CF_HDROP, buf, total);
}
