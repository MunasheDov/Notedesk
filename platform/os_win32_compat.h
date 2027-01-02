#pragma once

/*
 * Dynamic Compatibility Table & Win95/98/ME/2000/XP Fallbacks (Pure C11, CRT-Free).
 *
 * Eliminates all static PE imports introduced after Windows 95 RTM:
 *   - Win7:  K32GetProcessMemoryInfo (and PSAPI.dll)
 *   - Vista: SetThreadStackGuarantee
 *   - XP:    AttachConsole, GetModuleHandleExW
 *   - 2000/98/NT: GetFileSizeEx, CreateJobObjectW, SetInformationJobObject,
 *                 AssignProcessToJobObject, TerminateJobObject, UpdateLayeredWindow,
 *                 MonitorFrom*, GetMonitorInfoW, EnumDisplayDevicesW, TrackMouseEvent,
 *                 AddFontMemResourceEx, RemoveFontMemResourceEx, GetGlyphIndicesW,
 *                 GetCharABCWidthsI, CoInitializeEx, CreateNamedPipeA, ConnectNamedPipe,
 *                 DisconnectNamedPipe, WaitNamedPipeA, CancelIo, LockFileEx, UnlockFileEx,
 *                 GetFileAttributesExW, MoveFileExW.
 *
 * Zero app-domain references. -Wstack-usage=4096 safe.
 */

#include <objbase.h>

enum {
    WIN32_COMPAT_U32_SHIFT    = 32,
    WIN32_COMPAT_DEV_NAME_CAP = 32,
    WIN32_COMPAT_DEV_STR_CAP  = 128,
    WIN32_COMPAT_ASCII_MAX    = 127,
    WIN32_COMPAT_MON_SYNTH    = 1,
    WIN32_COMPAT_BMP_MAX      = 0xFFFFu,
    WIN32_COMPAT_GID_MISSING  = 0xFFFFu,
};

typedef struct {
    DWORD  cb;
    DWORD  PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
    SIZE_T PrivateUsage;
} Win32ProcMemCountersEx;

typedef BOOL    (WINAPI *Win32GetProcMemFn)(HANDLE, void *, DWORD);
typedef BOOL    (WINAPI *Win32SetStackGuarFn)(PULONG);
typedef BOOL    (WINAPI *Win32AttachConsoleFn)(DWORD);
typedef BOOL    (WINAPI *Win32GetModHandleExWFn)(DWORD, LPCWSTR, HMODULE *);
typedef HANDLE  (WINAPI *Win32CreateJobWFn)(LPSECURITY_ATTRIBUTES, LPCWSTR);
typedef BOOL    (WINAPI *Win32SetJobInfoFn)(HANDLE, JOBOBJECTINFOCLASS, LPVOID, DWORD);
typedef BOOL    (WINAPI *Win32AssignJobFn)(HANDLE, HANDLE);
typedef BOOL    (WINAPI *Win32TermJobFn)(HANDLE, UINT);
typedef BOOL    (WINAPI *Win32UpdateLayeredFn)(HWND, HDC, POINT *, SIZE *, HDC, POINT *,
                                               COLORREF, BLENDFUNCTION *, DWORD);
typedef HMONITOR (WINAPI *Win32MonFromPtFn)(POINT, DWORD);
typedef HMONITOR (WINAPI *Win32MonFromRectFn)(LPCRECT, DWORD);
typedef HMONITOR (WINAPI *Win32MonFromWinFn)(HWND, DWORD);
typedef BOOL    (WINAPI *Win32GetMonInfoWFn)(HMONITOR, LPMONITORINFO);
typedef BOOL    (WINAPI *Win32GetMonInfoAFn)(HMONITOR, LPMONITORINFO);
typedef BOOL    (WINAPI *Win32EnumDispDevWFn)(LPCWSTR, DWORD, PDISPLAY_DEVICEW, DWORD);
typedef BOOL    (WINAPI *Win32EnumDispDevAFn)(LPCSTR, DWORD, PDISPLAY_DEVICEA, DWORD);
typedef BOOL    (WINAPI *Win32TrackMouseFn)(LPTRACKMOUSEEVENT);
typedef HANDLE  (WINAPI *Win32AddFontMemFn)(PVOID, DWORD, PVOID, DWORD *);
typedef BOOL    (WINAPI *Win32RemFontMemFn)(HANDLE);
typedef DWORD   (WINAPI *Win32GetGlyphIdxWFn)(HDC, LPCWSTR, int, LPWORD, DWORD);
typedef BOOL    (WINAPI *Win32GetCharAbcIFn)(HDC, UINT, UINT, LPWORD, LPABC);
typedef HRESULT (WINAPI *Win32CoInitExFn)(LPVOID, DWORD);
typedef HANDLE  (WINAPI *Win32CreatePipeAFn)(LPCSTR, DWORD, DWORD, DWORD, DWORD, DWORD,
                                             DWORD, LPSECURITY_ATTRIBUTES);
typedef BOOL    (WINAPI *Win32ConnectPipeFn)(HANDLE, LPOVERLAPPED);
typedef BOOL    (WINAPI *Win32DisconnPipeFn)(HANDLE);
typedef BOOL    (WINAPI *Win32WaitPipeAFn)(LPCSTR, DWORD);
typedef BOOL    (WINAPI *Win32CancelIoFn)(HANDLE);
typedef BOOL    (WINAPI *Win32LockFileExFn)(HANDLE, DWORD, DWORD, DWORD, DWORD, LPOVERLAPPED);
typedef BOOL    (WINAPI *Win32UnlockFileExFn)(HANDLE, DWORD, DWORD, DWORD, LPOVERLAPPED);
typedef BOOL    (WINAPI *Win32GetFileAttrExWFn)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
typedef BOOL    (WINAPI *Win32GetFileAttrExAFn)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
typedef BOOL    (WINAPI *Win32MoveFileExWFn)(LPCWSTR, LPCWSTR, DWORD);

typedef struct {
    volatile LONG          ready;
    volatile LONG          init_lock;
    HMODULE                psapi_dll;
    Win32GetProcMemFn      get_proc_mem;
    Win32SetStackGuarFn    set_stack_guar;
    Win32AttachConsoleFn   attach_console;
    Win32GetModHandleExWFn get_mod_ex_w;
    Win32CreateJobWFn      create_job_w;
    Win32SetJobInfoFn      set_job_info;
    Win32AssignJobFn       assign_job;
    Win32TermJobFn         term_job;
    Win32UpdateLayeredFn   update_layered;
    Win32MonFromPtFn       mon_from_pt;
    Win32MonFromRectFn     mon_from_rect;
    Win32MonFromWinFn      mon_from_win;
    Win32GetMonInfoWFn     get_mon_info_w;
    Win32GetMonInfoAFn     get_mon_info_a;
    Win32EnumDispDevWFn    enum_disp_dev_w;
    Win32EnumDispDevAFn    enum_disp_dev_a;
    Win32TrackMouseFn      track_mouse;
    Win32AddFontMemFn      add_font_mem;
    Win32RemFontMemFn      rem_font_mem;
    Win32GetGlyphIdxWFn    get_glyph_idx_w;
    Win32GetCharAbcIFn     get_char_abc_i;
    Win32CoInitExFn        co_init_ex;
    Win32CreatePipeAFn     create_pipe_a;
    Win32ConnectPipeFn     connect_pipe;
    Win32DisconnPipeFn     disconn_pipe;
    Win32WaitPipeAFn       wait_pipe_a;
    Win32CancelIoFn        cancel_io;
    Win32LockFileExFn      lock_file_ex;
    Win32UnlockFileExFn    unlock_file_ex;
    Win32GetFileAttrExWFn  get_file_attr_ex_w;
    Win32GetFileAttrExAFn  get_file_attr_ex_a;
    Win32MoveFileExWFn     move_file_ex_w;
} Win32CompatApi;

static inline const Win32CompatApi *win32_compat(void) {
    static Win32CompatApi s_api = {0};
    if (__atomic_load_n(&s_api.ready, __ATOMIC_ACQUIRE)) return &s_api;
    while (InterlockedExchange(&s_api.init_lock, 1) != 0) {
        Sleep(0);
    }
    if (!s_api.ready) {
        HMODULE k32 = GetModuleHandleA("kernel32.dll");
        if (k32) {
            s_api.get_proc_mem       = (Win32GetProcMemFn)(void *)GetProcAddress(k32, "K32GetProcessMemoryInfo");
            s_api.set_stack_guar     = (Win32SetStackGuarFn)(void *)GetProcAddress(k32, "SetThreadStackGuarantee");
            s_api.attach_console     = (Win32AttachConsoleFn)(void *)GetProcAddress(k32, "AttachConsole");
            s_api.get_mod_ex_w       = (Win32GetModHandleExWFn)(void *)GetProcAddress(k32, "GetModuleHandleExW");
            s_api.create_job_w       = (Win32CreateJobWFn)(void *)GetProcAddress(k32, "CreateJobObjectW");
            s_api.set_job_info       = (Win32SetJobInfoFn)(void *)GetProcAddress(k32, "SetInformationJobObject");
            s_api.assign_job         = (Win32AssignJobFn)(void *)GetProcAddress(k32, "AssignProcessToJobObject");
            s_api.term_job           = (Win32TermJobFn)(void *)GetProcAddress(k32, "TerminateJobObject");
            s_api.create_pipe_a      = (Win32CreatePipeAFn)(void *)GetProcAddress(k32, "CreateNamedPipeA");
            s_api.connect_pipe       = (Win32ConnectPipeFn)(void *)GetProcAddress(k32, "ConnectNamedPipe");
            s_api.disconn_pipe       = (Win32DisconnPipeFn)(void *)GetProcAddress(k32, "DisconnectNamedPipe");
            s_api.wait_pipe_a        = (Win32WaitPipeAFn)(void *)GetProcAddress(k32, "WaitNamedPipeA");
            s_api.cancel_io          = (Win32CancelIoFn)(void *)GetProcAddress(k32, "CancelIo");
            s_api.lock_file_ex       = (Win32LockFileExFn)(void *)GetProcAddress(k32, "LockFileEx");
            s_api.unlock_file_ex     = (Win32UnlockFileExFn)(void *)GetProcAddress(k32, "UnlockFileEx");
            s_api.get_file_attr_ex_w = (Win32GetFileAttrExWFn)(void *)GetProcAddress(k32, "GetFileAttributesExW");
            s_api.get_file_attr_ex_a = (Win32GetFileAttrExAFn)(void *)GetProcAddress(k32, "GetFileAttributesExA");
            s_api.move_file_ex_w     = (Win32MoveFileExWFn)(void *)GetProcAddress(k32, "MoveFileExW");
        }
        if (!s_api.get_proc_mem && !win_is_win9x()) {
            s_api.psapi_dll = LoadLibraryA("psapi.dll");
            if (s_api.psapi_dll) {
                s_api.get_proc_mem = (Win32GetProcMemFn)(void *)GetProcAddress(s_api.psapi_dll, "GetProcessMemoryInfo");
            }
        }
        HMODULE u32 = GetModuleHandleA("user32.dll");
        if (u32) {
            s_api.update_layered  = (Win32UpdateLayeredFn)(void *)GetProcAddress(u32, "UpdateLayeredWindow");
            s_api.mon_from_pt     = (Win32MonFromPtFn)(void *)GetProcAddress(u32, "MonitorFromPoint");
            s_api.mon_from_rect   = (Win32MonFromRectFn)(void *)GetProcAddress(u32, "MonitorFromRect");
            s_api.mon_from_win    = (Win32MonFromWinFn)(void *)GetProcAddress(u32, "MonitorFromWindow");
            s_api.get_mon_info_w  = (Win32GetMonInfoWFn)(void *)GetProcAddress(u32, "GetMonitorInfoW");
            s_api.get_mon_info_a  = (Win32GetMonInfoAFn)(void *)GetProcAddress(u32, "GetMonitorInfoA");
            s_api.enum_disp_dev_w = (Win32EnumDispDevWFn)(void *)GetProcAddress(u32, "EnumDisplayDevicesW");
            s_api.enum_disp_dev_a = (Win32EnumDispDevAFn)(void *)GetProcAddress(u32, "EnumDisplayDevicesA");
            s_api.track_mouse     = (Win32TrackMouseFn)(void *)GetProcAddress(u32, "TrackMouseEvent");
        }
        HMODULE g32 = GetModuleHandleA("gdi32.dll");
        if (g32) {
            s_api.add_font_mem    = (Win32AddFontMemFn)(void *)GetProcAddress(g32, "AddFontMemResourceEx");
            s_api.rem_font_mem    = (Win32RemFontMemFn)(void *)GetProcAddress(g32, "RemoveFontMemResourceEx");
            s_api.get_glyph_idx_w = (Win32GetGlyphIdxWFn)(void *)GetProcAddress(g32, "GetGlyphIndicesW");
            s_api.get_char_abc_i  = (Win32GetCharAbcIFn)(void *)GetProcAddress(g32, "GetCharABCWidthsI");
        }
        HMODULE ole = GetModuleHandleA("ole32.dll");
        if (ole) {
            s_api.co_init_ex = (Win32CoInitExFn)(void *)GetProcAddress(ole, "CoInitializeEx");
        }
        __atomic_store_n(&s_api.ready, 1, __ATOMIC_RELEASE);
    }
    InterlockedExchange(&s_api.init_lock, 0);
    return &s_api;
}

/* ---- File Size (Win95+ GetFileSize replacing Win2000+ GetFileSizeEx) ---- */

static inline b32 win32_get_file_size(HANDLE h, i64 *out_size) {
    if (out_size) *out_size = 0;
    DWORD hi = 0;
    SetLastError(ERROR_SUCCESS);
    DWORD lo = GetFileSize(h, &hi);
    if (lo == INVALID_FILE_SIZE && GetLastError() != ERROR_SUCCESS) return 0;
    if (out_size) *out_size = (i64)(((u64)hi << WIN32_COMPAT_U32_SHIFT) | (u64)lo);
    return 1;
}

/* ---- Process Memory Info (Win7 K32 / NT psapi.dll / Win9x no-op) ---- */

static inline b32 win32_get_process_memory_info(HANDLE proc, Win32ProcMemCountersEx *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    const Win32CompatApi *c = win32_compat();
    if (!c->get_proc_mem) return 0;
    out->cb = (DWORD)sizeof(*out);
    if (c->get_proc_mem(proc, out, (DWORD)sizeof(*out))) return 1;
    /* Older NT4/2000 psapi.dll only knows the smaller PROCESS_MEMORY_COUNTERS struct */
    out->cb = (DWORD)(sizeof(*out) - sizeof(SIZE_T));
    return c->get_proc_mem(proc, out, out->cb) ? 1 : 0;
}

/* ---- Thread Stack Guarantee / Console / Module Address ---- */

static inline void win32_set_thread_stack_guarantee(ULONG *bytes) {
    const Win32CompatApi *c = win32_compat();
    if (c->set_stack_guar && bytes) (void)c->set_stack_guar(bytes);
}

static inline b32 win32_attach_console(DWORD pid) {
    const Win32CompatApi *c = win32_compat();
    return (c->attach_console && c->attach_console(pid)) ? 1 : 0;
}

static inline b32 win32_module_from_addr(const void *addr, HMODULE *out_mod) {
    if (out_mod) *out_mod = 0;
    if (!addr || !out_mod) return 0;
    const Win32CompatApi *c = win32_compat();
    if (!win_is_win9x() && c->get_mod_ex_w) {
        DWORD fl = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
        if (c->get_mod_ex_w(fl, (LPCWSTR)addr, out_mod) && *out_mod) return 1;
    }
    MEMORY_BASIC_INFORMATION mbi;
    mem_zero(&mbi, sizeof(mbi));
    if (VirtualQuery(addr, &mbi, sizeof(mbi)) && mbi.AllocationBase) {
        *out_mod = (HMODULE)mbi.AllocationBase;
        return 1;
    }
    return 0;
}

/* ---- COM Initialization (CoInitializeEx dynamic, CoInitialize Win95 fallback) ---- */

static inline HRESULT win32_co_init(DWORD coinit) {
    const Win32CompatApi *c = win32_compat();
    if (c->co_init_ex) return c->co_init_ex(0, coinit);
    return CoInitialize(0);
}

/* ---- Job Objects (Win2000+, graceful no-op on Win95/98/ME) ---- */

static inline HANDLE win32_create_job_object_w(void) {
    const Win32CompatApi *c = win32_compat();
    if (win_is_win9x() || !c->create_job_w || !c->set_job_info || !c->assign_job) return 0;
    return c->create_job_w(0, 0);
}

static inline b32 win32_set_job_kill_on_close(HANDLE job) {
    const Win32CompatApi *c = win32_compat();
    if (!job || !c->set_job_info) return 0;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli;
    mem_zero(&jeli, sizeof(jeli));
    jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    return c->set_job_info(job, JobObjectExtendedLimitInformation, &jeli, (DWORD)sizeof(jeli)) ? 1 : 0;
}

static inline b32 win32_assign_process_to_job(HANDLE job, HANDLE proc) {
    const Win32CompatApi *c = win32_compat();
    return (job && proc && c->assign_job && c->assign_job(job, proc)) ? 1 : 0;
}

static inline void win32_terminate_job_object(HANDLE job, UINT code) {
    const Win32CompatApi *c = win32_compat();
    if (job && c->term_job) (void)c->term_job(job, code);
}

/* ---- Layered Windows & Mouse Tracking ---- */

static inline b32 win32_has_update_layered_window(void) {
    return (!win_is_win9x() && win32_compat()->update_layered != 0) ? 1 : 0;
}

static inline BOOL win32_update_layered_window(HWND hwnd, HDC dst_dc, POINT *pt_dst, SIZE *sz,
                                               HDC src_dc, POINT *pt_src, COLORREF cr,
                                               BLENDFUNCTION *bf, DWORD flags) {
    const Win32CompatApi *c = win32_compat();
    if (!c->update_layered) return FALSE;
    return c->update_layered(hwnd, dst_dc, pt_dst, sz, src_dc, pt_src, cr, bf, flags);
}

static inline void win32_track_mouse_leave(HWND hwnd) {
    const Win32CompatApi *c = win32_compat();
    if (!c->track_mouse) return;
    TRACKMOUSEEVENT tme;
    mem_zero(&tme, sizeof(tme));
    tme.cbSize = (DWORD)sizeof(tme);
    tme.dwFlags = TME_LEAVE;
    tme.hwndTrack = hwnd;
    (void)c->track_mouse(&tme);
}

/* ---- Multi-Monitor & Display Devices (Win95 Single-Monitor Fallback) ---- */

static inline HMONITOR win32_monitor_from_point(POINT pt, DWORD flags) {
    const Win32CompatApi *c = win32_compat();
    if (c->mon_from_pt) return c->mon_from_pt(pt, flags);
    return (HMONITOR)(uptr)WIN32_COMPAT_MON_SYNTH;
}

static inline HMONITOR win32_monitor_from_rect(const RECT *r, DWORD flags) {
    const Win32CompatApi *c = win32_compat();
    if (c->mon_from_rect) return c->mon_from_rect(r, flags);
    return (HMONITOR)(uptr)WIN32_COMPAT_MON_SYNTH;
}

static inline HMONITOR win32_monitor_from_window(HWND hwnd, DWORD flags) {
    const Win32CompatApi *c = win32_compat();
    if (c->mon_from_win) return c->mon_from_win(hwnd, flags);
    return (HMONITOR)(uptr)WIN32_COMPAT_MON_SYNTH;
}

static inline b32 win32_get_monitor_info_w(HMONITOR mon, MONITORINFO *mi) {
    if (!mon || !mi) return 0;
    const Win32CompatApi *c = win32_compat();
    if (!win_is_win9x() && c->get_mon_info_w) {
        return c->get_mon_info_w(mon, mi) ? 1 : 0;
    }
    if (c->get_mon_info_a) {
        if (mi->cbSize >= (DWORD)sizeof(MONITORINFOEXW)) {
            MONITORINFOEXA mia;
            mem_zero(&mia, sizeof(mia));
            mia.cbSize = (DWORD)sizeof(mia);
            if (!c->get_mon_info_a(mon, (LPMONITORINFO)&mia)) return 0;
            MONITORINFOEXW *miw = (MONITORINFOEXW *)mi;
            miw->rcMonitor = mia.rcMonitor;
            miw->rcWork = mia.rcWork;
            miw->dwFlags = mia.dwFlags;
            win32_acp_to_w(mia.szDevice, miw->szDevice, CCHDEVICENAME);
            return 1;
        }
        return c->get_mon_info_a(mon, mi) ? 1 : 0;
    }
    /* Win95 RTM single-monitor fallback */
    mi->rcMonitor.left = 0;
    mi->rcMonitor.top = 0;
    mi->rcMonitor.right = GetSystemMetrics(SM_CXSCREEN);
    mi->rcMonitor.bottom = GetSystemMetrics(SM_CYSCREEN);
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, &mi->rcWork, 0)) {
        mi->rcWork = mi->rcMonitor;
    }
    mi->dwFlags = MONITORINFOF_PRIMARY;
    if (mi->cbSize >= (DWORD)sizeof(MONITORINFOEXW)) {
        ((MONITORINFOEXW *)mi)->szDevice[0] = 0;
    }
    return 1;
}

static inline b32 win32_enum_display_devices_w(const wchar_t *dev, DWORD dev_num,
                                               DISPLAY_DEVICEW *dd, DWORD flags) {
    if (!dd) return 0;
    const Win32CompatApi *c = win32_compat();
    if (!win_is_win9x() && c->enum_disp_dev_w) {
        return c->enum_disp_dev_w(dev, dev_num, dd, flags) ? 1 : 0;
    }
    if (c->enum_disp_dev_a) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *dev_a = 0;
        if (dev && dev[0]) {
            dev_a = arena_push(sc.arena, char, WIN32_COMPAT_DEV_STR_CAP);
            win32_w_to_acp(dev, dev_a, WIN32_COMPAT_DEV_STR_CAP);
        }
        DISPLAY_DEVICEA *dda = arena_new(sc.arena, DISPLAY_DEVICEA);
        dda->cb = (DWORD)sizeof(*dda);
        b32 ok = c->enum_disp_dev_a(dev_a, dev_num, dda, flags) ? 1 : 0;
        if (ok) {
            dd->StateFlags = dda->StateFlags;
            win32_acp_to_w(dda->DeviceName, dd->DeviceName, WIN32_COMPAT_DEV_NAME_CAP);
            win32_acp_to_w(dda->DeviceString, dd->DeviceString, WIN32_COMPAT_DEV_STR_CAP);
            win32_acp_to_w(dda->DeviceID, dd->DeviceID, WIN32_COMPAT_DEV_STR_CAP);
            win32_acp_to_w(dda->DeviceKey, dd->DeviceKey, WIN32_COMPAT_DEV_STR_CAP);
        }
        scratch_end(sc);
        return ok;
    }
    return 0;
}

/* ---- Dynamic Font APIs (Win2000+ with Win95/98/ME GDI Fallbacks) ---- */

static inline HANDLE win32_add_font_mem_resource(void *data, DWORD len, DWORD *out_installed) {
    const Win32CompatApi *c = win32_compat();
    if (win_is_win9x() || !c->add_font_mem) return 0;
    return c->add_font_mem(data, len, 0, out_installed);
}

static inline void win32_remove_font_mem_resource(HANDLE fh) {
    const Win32CompatApi *c = win32_compat();
    if (fh && c->rem_font_mem) (void)c->rem_font_mem(fh);
}

static inline b32 win32_has_glyph_indices(void) {
    return (!win_is_win9x() && win32_compat()->get_glyph_idx_w != 0) ? 1 : 0;
}

static inline b32 win32_get_glyph_index_w(HDC dc, u32 cp, WORD *out_gid, b32 *out_is_gid) {
    if (out_gid) *out_gid = 0;
    if (out_is_gid) *out_is_gid = 0;
    const Win32CompatApi *c = win32_compat();
    if (!win_is_win9x() && c->get_glyph_idx_w) {
        WCHAR wc = (WCHAR)cp;
        WORD gid = (WORD)WIN32_COMPAT_GID_MISSING;
        if (c->get_glyph_idx_w(dc, &wc, 1, &gid, GGI_MARK_NONEXISTING_GLYPHS) == 1 &&
            gid != (WORD)WIN32_COMPAT_GID_MISSING) {
            if (out_gid) *out_gid = gid;
            if (out_is_gid) *out_is_gid = 1;
            return 1;
        }
        return 0;
    }
    /* Win95/98/ME fallback: pass character code directly without GGO_GLYPH_INDEX */
    if (cp <= (u32)WIN32_COMPAT_BMP_MAX) {
        if (out_gid) *out_gid = (WORD)cp;
        if (out_is_gid) *out_is_gid = 0;
        return 1;
    }
    return 0;
}

static inline b32 win32_get_char_advance(HDC dc, UINT glyph_or_cp, b32 is_gid, i32 *out_adv) {
    const Win32CompatApi *c = win32_compat();
    ABC abc;
    mem_zero(&abc, sizeof(abc));
    if (is_gid && c->get_char_abc_i) {
        if (c->get_char_abc_i(dc, glyph_or_cp, 1, 0, &abc)) {
            if (out_adv) *out_adv = i32_max(1, (i32)abc.abcA + (i32)abc.abcB + (i32)abc.abcC);
            return 1;
        }
    }
    if (!is_gid && glyph_or_cp <= (UINT)WIN32_COMPAT_ASCII_MAX) {
        if (GetCharABCWidthsA(dc, glyph_or_cp, glyph_or_cp, &abc)) {
            if (out_adv) *out_adv = i32_max(1, (i32)abc.abcA + (i32)abc.abcB + (i32)abc.abcC);
            return 1;
        }
        INT w = 0;
        if (GetCharWidth32A(dc, glyph_or_cp, glyph_or_cp, &w) && w > 0) {
            if (out_adv) *out_adv = (i32)w;
            return 1;
        }
    }
    return 0;
}

static inline void win32_gdi_fill_ascii_adv(HDC dc, OS_FontPage *pg, i32 px) {
    if (!dc || !pg) return;
    INT widths[OS_ASCII_GLYPH_CAP];
    mem_zero(widths, sizeof(widths));
    BOOL got_w = GetCharWidth32A(dc, (UINT)ASCII_SPACE,
                                 (UINT)(ASCII_SPACE + OS_ASCII_GLYPH_CAP - 1), widths);
    i32 def_adv = i32_max(1, px / 2);
    for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
        i32 adv = (got_w && widths[i] > 0) ? (i32)widths[i] : def_adv;
        pg->ascii_adv[i]      = (i16)adv;
        pg->ascii_adv_26_6[i] = (i16)(adv << OS_FONT_ADV_SHIFT);
    }
}

static inline void win32_gdi_fill_kern_table(HDC dc, OS_FontPage *pg, i32 px) {
    if (!dc || !pg) return;
    DWORD n_pairs = win32_get_kerning_pairs_w(dc, 0, 0);
    if (n_pairs == 0) return;
    KERNINGPAIR *pairs = (KERNINGPAIR *)os_mem_alloc((usize)n_pairs * sizeof(KERNINGPAIR));
    if (!pairs) return;
    DWORD got = win32_get_kerning_pairs_w(dc, n_pairs, pairs);
    i32 lim = i32_max(1, px / 2);
    u32 ascii_last = (u32)(ASCII_SPACE + OS_ASCII_GLYPH_CAP - 1);
    for (DWORD i = 0; i < got; ++i) {
        u32 c1 = (u32)pairs[i].wFirst;
        u32 c2 = (u32)pairs[i].wSecond;
        if (c1 >= ASCII_SPACE && c1 <= ascii_last &&
            c2 >= ASCII_SPACE && c2 <= ascii_last) {
            i32 ka = (i32)pairs[i].iKernAmount;
            if (ka >= -lim && ka <= lim) {
                pg->ascii_kern_26_6[c1 - ASCII_SPACE][c2 - ASCII_SPACE] =
                    (i16)(ka << OS_FONT_ADV_SHIFT);
            }
        }
    }
    os_mem_free(pairs);
}

/* ---- Named Pipes, CancelIo & File Locking (NT-Only, Graceful Fallback on Win9x) ---- */

static inline HANDLE win32_create_named_pipe_a(LPCSTR name, DWORD open_mode, DWORD pipe_mode,
                                               DWORD max_inst, DWORD out_buf, DWORD in_buf) {
    const Win32CompatApi *c = win32_compat();
    if (win_is_win9x() || !c->create_pipe_a || !c->connect_pipe || !c->disconn_pipe) {
        return INVALID_HANDLE_VALUE;
    }
    return c->create_pipe_a(name, open_mode, pipe_mode, max_inst, out_buf, in_buf, 0, 0);
}

static inline BOOL win32_connect_named_pipe(HANDLE h, LPOVERLAPPED ov) {
    const Win32CompatApi *c = win32_compat();
    return c->connect_pipe ? c->connect_pipe(h, ov) : FALSE;
}

static inline BOOL win32_disconnect_named_pipe(HANDLE h) {
    const Win32CompatApi *c = win32_compat();
    return c->disconn_pipe ? c->disconn_pipe(h) : FALSE;
}

static inline BOOL win32_wait_named_pipe_a(LPCSTR name, DWORD timeout_ms) {
    const Win32CompatApi *c = win32_compat();
    return c->wait_pipe_a ? c->wait_pipe_a(name, timeout_ms) : FALSE;
}

static inline BOOL win32_cancel_io(HANDLE h) {
    const Win32CompatApi *c = win32_compat();
    return c->cancel_io ? c->cancel_io(h) : FALSE;
}

static inline b32 win32_has_lock_file_ex(void) {
    const Win32CompatApi *c = win32_compat();
    return (!win_is_win9x() && c->lock_file_ex && c->unlock_file_ex) ? 1 : 0;
}

static inline BOOL win32_lock_file_ex(HANDLE h, DWORD flags, DWORD len_lo, DWORD len_hi, LPOVERLAPPED ov) {
    const Win32CompatApi *c = win32_compat();
    return c->lock_file_ex ? c->lock_file_ex(h, flags, 0, len_lo, len_hi, ov) : FALSE;
}

static inline BOOL win32_unlock_file_ex(HANDLE h, DWORD len_lo, DWORD len_hi, LPOVERLAPPED ov) {
    const Win32CompatApi *c = win32_compat();
    return c->unlock_file_ex ? c->unlock_file_ex(h, 0, len_lo, len_hi, ov) : FALSE;
}

/* ---- GetFileAttributesEx & MoveFileEx (Win95 RTM Fallbacks) ---- */

static inline b32 win32_get_file_attributes_ex_w(const wchar_t *wpath, WIN32_FILE_ATTRIBUTE_DATA *out) {
    if (!wpath || !wpath[0] || !out) return 0;
    mem_zero(out, sizeof(*out));
    const Win32CompatApi *c = win32_compat();
    if (!win_is_win9x() && c->get_file_attr_ex_w) {
        return c->get_file_attr_ex_w(wpath, GetFileExInfoStandard, out) ? 1 : 0;
    }
    if (c->get_file_attr_ex_a) {
        ArenaTemp sc = scratch_begin(0, 0);
        char *pa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
        win32_w_to_acp(wpath, pa, WIN32_W9X_ACP_CAP);
        b32 ok = c->get_file_attr_ex_a(pa, GetFileExInfoStandard, out) ? 1 : 0;
        scratch_end(sc);
        return ok;
    }
    /* Win95 RTM fallback: FindFirstFile + GetFileAttributes for root dirs */
    ArenaTemp sc = scratch_begin(0, 0);
    WIN32_FIND_DATAW *fd = arena_new(sc.arena, WIN32_FIND_DATAW);
    HANDLE hf = win32_find_first_file_w(wpath, fd);
    if (hf != INVALID_HANDLE_VALUE) {
        FindClose(hf);
        out->dwFileAttributes = fd->dwFileAttributes;
        out->ftCreationTime = fd->ftCreationTime;
        out->ftLastAccessTime = fd->ftLastAccessTime;
        out->ftLastWriteTime = fd->ftLastWriteTime;
        out->nFileSizeHigh = fd->nFileSizeHigh;
        out->nFileSizeLow = fd->nFileSizeLow;
        scratch_end(sc);
        return 1;
    }
    scratch_end(sc);
    DWORD attr = win32_get_file_attributes_w(wpath);
    if (attr == INVALID_FILE_ATTRIBUTES) return 0;
    out->dwFileAttributes = attr;
    return 1;
}

static inline b32 win32_move_file_ex_w(const wchar_t *wsrc, const wchar_t *wdst, DWORD flags) {
    if (!wsrc || !wdst) return 0;
    const Win32CompatApi *c = win32_compat();
    if (!win_is_win9x() && c->move_file_ex_w) {
        return c->move_file_ex_w(wsrc, wdst, flags) ? 1 : 0;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    char *sa = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    char *da = arena_push(sc.arena, char, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(wsrc, sa, WIN32_W9X_ACP_CAP);
    win32_w_to_acp(wdst, da, WIN32_W9X_ACP_CAP);
    if ((flags & MOVEFILE_REPLACE_EXISTING) != 0u) {
        (void)DeleteFileA(da);
    }
    b32 ok = MoveFileA(sa, da) ? 1 : 0;
    scratch_end(sc);
    return ok;
}
