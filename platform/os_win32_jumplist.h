#pragma once

/*
 * platform/os_win32_jumplist.h — CRT-Free Win64 Taskbar Jump List Integration (Pure C11).
 *
 * Included by platform/os_win32_assoc.h.
 * Uses dynamic LoadLibraryA("ole32.dll") and manual COM vtables for ICustomDestinationList,
 * IObjectCollection, IShellLinkW, and IPropertyStore (zero extra link flags, zero libc/CRT,
 * -Wstack-usage=4096 safe via scratch arena). Zero app-domain references.
 */

enum {
    WIN32_JL_MAX_ACTIONS        = 12,
    WIN32_JL_CLSCTX_INPROC      = 1u,
    WIN32_JL_COINIT_APARTMENT   = 2u,
    WIN32_JL_COINIT_NO_OLE1DDE  = 8u,
    WIN32_JL_VT_LPWSTR          = 31u,
    WIN32_JL_PKEY_TITLE_PID     = 2u,
    WIN32_JL_RPC_E_CHANGED_MODE = 0x80010106u,
    WIN32_JL_TEXT_CAP           = 512,
    WIN32_JL_GUID_D4_LEN        = 8,
};

typedef struct {
    u32 d1;
    u16 d2;
    u16 d3;
    u8  d4[WIN32_JL_GUID_D4_LEN];
} Win32JlGuid;

typedef struct {
    Win32JlGuid fmtid;
    u32         pid;
} Win32JlPropKey;

typedef struct {
    u16            vt;
    u16            res1;
    u16            res2;
    u16            res3;
    const wchar_t *pwsz_val;
    u64            pad;
} Win32JlPropVar;

typedef struct Win32JlIUnk       Win32JlIUnk;
typedef struct Win32JlIDestList  Win32JlIDestList;
typedef struct Win32JlIObjColl   Win32JlIObjColl;
typedef struct Win32JlIShellLink Win32JlIShellLink;
typedef struct Win32JlIPropStore Win32JlIPropStore;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(Win32JlIUnk *, const Win32JlGuid *, void **);
    ULONG   (WINAPI *AddRef)(Win32JlIUnk *);
    ULONG   (WINAPI *Release)(Win32JlIUnk *);
} Win32JlIUnkVtbl;
struct Win32JlIUnk { const Win32JlIUnkVtbl *v; };

typedef struct {
    HRESULT (WINAPI *QueryInterface)(Win32JlIDestList *, const Win32JlGuid *, void **);
    ULONG   (WINAPI *AddRef)(Win32JlIDestList *);
    ULONG   (WINAPI *Release)(Win32JlIDestList *);
    HRESULT (WINAPI *SetAppID)(Win32JlIDestList *, LPCWSTR);
    HRESULT (WINAPI *BeginList)(Win32JlIDestList *, UINT *, const Win32JlGuid *, void **);
    HRESULT (WINAPI *AppendCategory)(Win32JlIDestList *, LPCWSTR, void *);
    HRESULT (WINAPI *AppendKnownCategory)(Win32JlIDestList *, int);
    HRESULT (WINAPI *AddUserTasks)(Win32JlIDestList *, void *);
    HRESULT (WINAPI *CommitList)(Win32JlIDestList *);
    HRESULT (WINAPI *GetRemovedDestinations)(Win32JlIDestList *, const Win32JlGuid *, void **);
    HRESULT (WINAPI *DeleteList)(Win32JlIDestList *, LPCWSTR);
    HRESULT (WINAPI *AbortList)(Win32JlIDestList *);
} Win32JlIDestListVtbl;
struct Win32JlIDestList { const Win32JlIDestListVtbl *v; };

typedef struct {
    HRESULT (WINAPI *QueryInterface)(Win32JlIObjColl *, const Win32JlGuid *, void **);
    ULONG   (WINAPI *AddRef)(Win32JlIObjColl *);
    ULONG   (WINAPI *Release)(Win32JlIObjColl *);
    HRESULT (WINAPI *GetCount)(Win32JlIObjColl *, UINT *);
    HRESULT (WINAPI *GetAt)(Win32JlIObjColl *, UINT, const Win32JlGuid *, void **);
    HRESULT (WINAPI *AddObject)(Win32JlIObjColl *, void *);
    HRESULT (WINAPI *AddFromArray)(Win32JlIObjColl *, void *);
    HRESULT (WINAPI *RemoveObjectAt)(Win32JlIObjColl *, UINT);
    HRESULT (WINAPI *Clear)(Win32JlIObjColl *);
} Win32JlIObjCollVtbl;
struct Win32JlIObjColl { const Win32JlIObjCollVtbl *v; };

typedef struct {
    HRESULT (WINAPI *QueryInterface)(Win32JlIShellLink *, const Win32JlGuid *, void **);
    ULONG   (WINAPI *AddRef)(Win32JlIShellLink *);
    ULONG   (WINAPI *Release)(Win32JlIShellLink *);
    void   *GetPath;
    void   *GetIDList;
    void   *SetIDList;
    void   *GetDescription;
    HRESULT (WINAPI *SetDescription)(Win32JlIShellLink *, LPCWSTR);
    void   *GetWorkingDirectory;
    void   *SetWorkingDirectory;
    void   *GetArguments;
    HRESULT (WINAPI *SetArguments)(Win32JlIShellLink *, LPCWSTR);
    void   *GetHotkey;
    void   *SetHotkey;
    void   *GetShowCmd;
    void   *SetShowCmd;
    void   *GetIconLocation;
    HRESULT (WINAPI *SetIconLocation)(Win32JlIShellLink *, LPCWSTR, int);
    void   *SetRelativePath;
    void   *Resolve;
    HRESULT (WINAPI *SetPath)(Win32JlIShellLink *, LPCWSTR);
} Win32JlIShellLinkVtbl;
struct Win32JlIShellLink { const Win32JlIShellLinkVtbl *v; };

typedef struct {
    HRESULT (WINAPI *QueryInterface)(Win32JlIPropStore *, const Win32JlGuid *, void **);
    ULONG   (WINAPI *AddRef)(Win32JlIPropStore *);
    ULONG   (WINAPI *Release)(Win32JlIPropStore *);
    void   *GetCount;
    void   *GetAt;
    void   *GetValue;
    HRESULT (WINAPI *SetValue)(Win32JlIPropStore *, const Win32JlPropKey *, const Win32JlPropVar *);
    HRESULT (WINAPI *Commit)(Win32JlIPropStore *);
} Win32JlIPropStoreVtbl;
struct Win32JlIPropStore { const Win32JlIPropStoreVtbl *v; };

typedef HRESULT (WINAPI *Win32JlCoInitExFn)(void *, DWORD);
typedef void    (WINAPI *Win32JlCoUninitFn)(void);
typedef HRESULT (WINAPI *Win32JlCoCreateFn)(const Win32JlGuid *, void *, DWORD,
                                            const Win32JlGuid *, void **);

static const Win32JlGuid kWin32ClsidDestList = {
    0x77f10cf0u, 0x3db5u, 0x4966u, { 0xb5u, 0x20u, 0xb7u, 0xc5u, 0x4fu, 0xd3u, 0x5eu, 0xd6u }
};
static const Win32JlGuid kWin32IidDestList = {
    0x6332debfu, 0x87b5u, 0x4670u, { 0x90u, 0xc0u, 0x5eu, 0x57u, 0xb4u, 0x08u, 0xa4u, 0x9eu }
};
static const Win32JlGuid kWin32ClsidObjColl = {
    0x2d3468c1u, 0x36a7u, 0x43b6u, { 0xacu, 0x24u, 0xd3u, 0xf0u, 0x2fu, 0xd9u, 0x60u, 0x7au }
};
static const Win32JlGuid kWin32IidObjColl = {
    0x5632b1a4u, 0xe38au, 0x400au, { 0x92u, 0x8au, 0xd4u, 0xcdu, 0x63u, 0x23u, 0x02u, 0x95u }
};
static const Win32JlGuid kWin32IidObjArray = {
    0x92ca9dcdu, 0x5622u, 0x4bbau, { 0xa8u, 0x05u, 0x5eu, 0x9fu, 0x54u, 0x1bu, 0xd8u, 0xc9u }
};
static const Win32JlGuid kWin32ClsidShellLink = {
    0x00021401u, 0x0000u, 0x0000u, { 0xc0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u }
};
static const Win32JlGuid kWin32IidShellLinkW = {
    0x000214f9u, 0x0000u, 0x0000u, { 0xc0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u }
};
static const Win32JlGuid kWin32IidPropStore = {
    0x886d8eebu, 0x8cf2u, 0x4446u, { 0x8du, 0x02u, 0xcdu, 0xbau, 0x1du, 0xbdu, 0xcfu, 0x99u }
};
static const Win32JlPropKey kWin32PkeyTitle = {
    { 0xf29f85e0u, 0x4ff9u, 0x1068u, { 0xabu, 0x91u, 0x08u, 0x00u, 0x2bu, 0x27u, 0xb3u, 0xd9u } },
    WIN32_JL_PKEY_TITLE_PID
};

static b32 win32_jl_make_link(Win32JlCoCreateFn co_create, const wchar_t *wexe,
                              const wchar_t *wlabel, const wchar_t *wargs,
                              const wchar_t *wdesc, Win32JlIShellLink **out_link) {
    *out_link = 0;
    Win32JlIShellLink *sl = 0;
    HRESULT hr = co_create(&kWin32ClsidShellLink, 0, WIN32_JL_CLSCTX_INPROC,
                           &kWin32IidShellLinkW, (void **)&sl);
    if (hr < 0 || !sl) return 0;

    b32 ok = 1;
    if (sl->v->SetPath(sl, wexe) < 0) ok = 0;
    if (ok && wargs && wargs[0] && sl->v->SetArguments(sl, wargs) < 0) ok = 0;
    if (ok) (void)sl->v->SetIconLocation(sl, wexe, 0);
    if (ok && wdesc && wdesc[0]) (void)sl->v->SetDescription(sl, wdesc);

    if (ok) {
        Win32JlIPropStore *ps = 0;
        if (sl->v->QueryInterface(sl, &kWin32IidPropStore, (void **)&ps) >= 0 && ps) {
            Win32JlPropVar pv;
            mem_zero(&pv, sizeof(pv));
            pv.vt = (u16)WIN32_JL_VT_LPWSTR;
            pv.pwsz_val = wlabel;
            if (ps->v->SetValue(ps, &kWin32PkeyTitle, &pv) < 0 || ps->v->Commit(ps) < 0) {
                ok = 0;
            }
            ps->v->Release(ps);
        } else {
            ok = 0;
        }
    }

    if (!ok) {
        sl->v->Release(sl);
        return 0;
    }
    *out_link = sl;
    return 1;
}

b32 os_set_taskbar_actions(const char *app_name, const char *exe_path,
                           const char *category_title,
                           const OS_TaskbarAction *actions, isize action_count) {
    (void)app_name;
    if (win_is_win9x()) return 0;

    HMODULE ole = LoadLibraryA("ole32.dll");
    if (!ole) return 0;
    Win32JlCoInitExFn co_init = (Win32JlCoInitExFn)(void *)GetProcAddress(ole, "CoInitializeEx");
    Win32JlCoUninitFn co_uninit = (Win32JlCoUninitFn)(void *)GetProcAddress(ole, "CoUninitialize");
    Win32JlCoCreateFn co_create = (Win32JlCoCreateFn)(void *)GetProcAddress(ole, "CoCreateInstance");
    if (!co_init || !co_uninit || !co_create) {
        FreeLibrary(ole);
        return 0;
    }

    HRESULT init_hr = co_init(0, WIN32_JL_COINIT_APARTMENT | WIN32_JL_COINIT_NO_OLE1DDE);
    b32 need_uninit = (init_hr >= 0) ? 1 : 0;
    if (init_hr < 0 && (u32)init_hr != (u32)WIN32_JL_RPC_E_CHANGED_MODE) {
        FreeLibrary(ole);
        return 0;
    }

    b32 ok = 0;
    Win32JlIDestList *cdl = 0;
    if (co_create(&kWin32ClsidDestList, 0, WIN32_JL_CLSCTX_INPROC,
                  &kWin32IidDestList, (void **)&cdl) >= 0 && cdl) {
        i32 n_act = (actions && action_count > 0)
                        ? (i32)isize_min(action_count, (isize)WIN32_JL_MAX_ACTIONS)
                        : 0;
        if (n_act <= 0) {
            ok = (cdl->v->DeleteList(cdl, 0) >= 0) ? 1 : 0;
        } else {
            ArenaTemp sc = scratch_begin(0, 0);
            wchar_t *wexe = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
            wchar_t *wlbl = arena_push(sc.arena, wchar_t, WIN32_JL_TEXT_CAP);
            wchar_t *wargs = arena_push(sc.arena, wchar_t, WIN32_JL_TEXT_CAP);
            wchar_t *wdesc = arena_push(sc.arena, wchar_t, WIN32_JL_TEXT_CAP);
            wexe[0] = 0;
            if (exe_path && exe_path[0]) {
                win32_utf8_to_wide(exe_path, cstr_len(exe_path), wexe, WIN32_PATH_CAP);
            } else {
                win32_get_module_file_name_w(0, wexe, WIN32_PATH_CAP);
            }
            wdesc[0] = 0;
            if (category_title && category_title[0]) {
                win32_utf8_to_wide(category_title, cstr_len(category_title), wdesc, WIN32_JL_TEXT_CAP);
            }

            UINT min_slots = 0u;
            Win32JlIUnk *removed = 0;
            if (wexe[0] &&
                cdl->v->BeginList(cdl, &min_slots, &kWin32IidObjArray, (void **)&removed) >= 0) {
                if (removed) removed->v->Release(removed);
                Win32JlIObjColl *coll = 0;
                if (co_create(&kWin32ClsidObjColl, 0, WIN32_JL_CLSCTX_INPROC,
                              &kWin32IidObjColl, (void **)&coll) >= 0 && coll) {
                    i32 added = 0;
                    for (i32 i = 0; i < n_act; ++i) {
                        if (!actions[i].label || !actions[i].label[0]) continue;
                        win32_utf8_to_wide(actions[i].label, cstr_len(actions[i].label), wlbl, WIN32_JL_TEXT_CAP);
                        wargs[0] = 0;
                        if (actions[i].args && actions[i].args[0]) {
                            win32_utf8_to_wide(actions[i].args, cstr_len(actions[i].args), wargs, WIN32_JL_TEXT_CAP);
                        }
                        Win32JlIShellLink *sl = 0;
                        if (win32_jl_make_link(co_create, wexe, wlbl, wargs, wdesc, &sl) && sl) {
                            if (coll->v->AddObject(coll, sl) >= 0) added++;
                            sl->v->Release(sl);
                        }
                    }
                    if (added > 0) {
                        Win32JlIUnk *arr = 0;
                        if (coll->v->QueryInterface(coll, &kWin32IidObjArray, (void **)&arr) >= 0 && arr) {
                            if (cdl->v->AddUserTasks(cdl, arr) >= 0 &&
                                cdl->v->CommitList(cdl) >= 0) {
                                ok = 1;
                            }
                            arr->v->Release(arr);
                        }
                    } else {
                        ok = (cdl->v->CommitList(cdl) >= 0) ? 1 : 0;
                    }
                    coll->v->Release(coll);
                }
                if (!ok) (void)cdl->v->AbortList(cdl);
            }
            scratch_end(sc);
        }
        cdl->v->Release(cdl);
    }

    if (need_uninit) co_uninit();
    FreeLibrary(ole);
    return ok;
}
