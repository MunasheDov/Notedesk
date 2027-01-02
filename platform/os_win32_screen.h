#pragma once

/*
 * os_win32_screen.h — Win32 Monitor / DirectWrite Pixel Geometry / Registry EDID
 *                     Detection for Subpixel Font Rendering Mode Classification.
 *
 * Pure C11 (-DCOBJMACROS), 100% CRT-free, uses scratch arena for large structs.
 */

#include "os_win32_internal.h"
#include "os_display_edid.h"
#include <dwrite.h>

enum {
    WIN_EDID_BUF_CAP                    = 256,
    WIN_DEV_NAME_CAP                    = 128,
    WIN_REG_READ_FLAGS                  = 0x20019u,
    WIN_EDD_DEV_IFACE_NAME              = 0x00000001u,
    WIN_SPI_GET_SMOOTHING               = 0x004Au,
    WIN_SPI_GET_SMOOTHING_TYPE          = 0x200Au,
    WIN_SPI_GET_SMOOTHING_ORIENT        = 0x2012u,
    WIN_FE_SMOOTHING_CLEARTYPE          = 0x0002u,
    WIN_FE_ORIENT_BGR                   = 0x0000u,
    WIN_FE_ORIENT_RGB                   = 0x0001u,
    WIN_DMDO_90_VAL                     = 1u,
    WIN_DMDO_180_VAL                    = 2u,
    WIN_DMDO_270_VAL                    = 3u,
    WIN_ROT_90                          = 90,
    WIN_ROT_180                         = 180,
    WIN_ROT_270                         = 270,
};

typedef LONG (WINAPI *WinRegOpenKeyExWFn)(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY);
typedef LONG (WINAPI *WinRegQueryValueExWFn)(HKEY, LPCWSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
typedef LONG (WINAPI *WinRegCloseKeyFn)(HKEY);

static b32 win_read_edid_from_iface_id(const wchar_t *iface_id, u8 *out_edid, DWORD *out_len,
                                       Arena *scratch) {
    if (win_is_win9x() || !iface_id || !iface_id[0] || !out_edid || !out_len) return 0;
    *out_len = 0;

    /* Find "DISPLAY#" inside "\\?\DISPLAY#<HardwareID>#<Instance>#{guid}" */
    const wchar_t *p = iface_id;
    static const isize kDispPrefixLen = 8;
    const wchar_t *prefix = L"DISPLAY#";
    isize plen = kDispPrefixLen;
    const wchar_t *found = 0;
    while (*p) {
        b32 match = 1;
        for (isize i = 0; i < plen; ++i) {
            wchar_t ca = p[i];
            wchar_t cb = prefix[i];
            if (ca >= L'a' && ca <= L'z') ca = (wchar_t)(ca - (L'a' - L'A'));
            if (ca != cb) {
                match = 0;
                break;
            }
        }
        if (match) {
            found = p + plen;
            break;
        }
        p++;
    }
    if (!found) return 0;

    const wchar_t *hw_start = found;
    const wchar_t *sep1 = hw_start;
    while (*sep1 && *sep1 != L'#') sep1++;
    if (*sep1 != L'#' || sep1 == hw_start) return 0;

    const wchar_t *inst_start = sep1 + 1;
    const wchar_t *sep2 = inst_start;
    while (*sep2 && *sep2 != L'#') sep2++;
    if (*sep2 != L'#' || sep2 == inst_start) return 0;

    wchar_t *subkey = arena_push(scratch, wchar_t, WIN32_PATH_CAP);
    isize pos = 0;
    const wchar_t *base = L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY\\";
    for (isize i = 0; base[i] && pos < WIN32_PATH_CAP - 1; ++i) subkey[pos++] = base[i];
    for (const wchar_t *q = hw_start; q < sep1 && pos < WIN32_PATH_CAP - 1; ++q) subkey[pos++] = *q;
    if (pos < WIN32_PATH_CAP - 1) subkey[pos++] = L'\\';
    for (const wchar_t *q = inst_start; q < sep2 && pos < WIN32_PATH_CAP - 1; ++q) subkey[pos++] = *q;
    const wchar_t *tail = L"\\Device Parameters";
    for (isize i = 0; tail[i] && pos < WIN32_PATH_CAP - 1; ++i) subkey[pos++] = tail[i];
    subkey[pos] = 0;

    HMODULE adv = LoadLibraryA("advapi32.dll");
    if (!adv) return 0;
    WinRegOpenKeyExWFn    fn_open  = (WinRegOpenKeyExWFn)(void *)GetProcAddress(adv, "RegOpenKeyExW");
    WinRegQueryValueExWFn fn_query = (WinRegQueryValueExWFn)(void *)GetProcAddress(adv, "RegQueryValueExW");
    WinRegCloseKeyFn      fn_close = (WinRegCloseKeyFn)(void *)GetProcAddress(adv, "RegCloseKey");

    b32 ok = 0;
    if (fn_open && fn_query && fn_close) {
        HKEY hk = 0;
        if (fn_open(HKEY_LOCAL_MACHINE, subkey, 0, WIN_REG_READ_FLAGS, &hk) == ERROR_SUCCESS && hk) {
            DWORD type = 0;
            DWORD cb = WIN_EDID_BUF_CAP;
            if (fn_query(hk, L"EDID", 0, &type, out_edid, &cb) == ERROR_SUCCESS &&
                type == REG_BINARY && cb >= OS_EDID_MIN_LEN) {
                *out_len = cb;
                ok = 1;
            }
            fn_close(hk);
        }
    }
    FreeLibrary(adv);
    return ok;
}

static OS_ScreenFontInfo win_detect_screen_info(IDWriteFactory *dw_factory) {
    ArenaTemp scratch = scratch_begin(0, 0);

    HMONITOR hmon = 0;
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD fg_pid = 0;
        GetWindowThreadProcessId(fg, &fg_pid);
        if (fg_pid == GetCurrentProcessId()) {
            hmon = win32_monitor_from_window(fg, MONITOR_DEFAULTTOPRIMARY);
        }
    }
    if (!hmon) {
        POINT pt = { 0, 0 };
        hmon = win32_monitor_from_point(pt, MONITOR_DEFAULTTOPRIMARY);
    }

    MONITORINFOEXW *mi = arena_push(scratch.arena, MONITORINFOEXW, 1);
    mi->cbSize = sizeof(*mi);
    i32 pix_w = 0;
    i32 pix_h = 0;
    i32 rotation_deg = 0;
    char *dev_name = arena_push(scratch.arena, char, WIN_DEV_NAME_CAP);
    u8 *edid_buf = arena_push(scratch.arena, u8, WIN_EDID_BUF_CAP);
    DWORD edid_len = 0;

    if (hmon && win32_get_monitor_info_w(hmon, (LPMONITORINFO)mi)) {
        DEVMODEW *dm = arena_push(scratch.arena, DEVMODEW, 1);
        dm->dmSize = sizeof(*dm);
        if (win32_enum_display_settings_w(mi->szDevice[0] ? mi->szDevice : 0, ENUM_CURRENT_SETTINGS, dm)) {
            pix_w = (i32)dm->dmPelsWidth;
            pix_h = (i32)dm->dmPelsHeight;
            if (dm->dmDisplayOrientation == WIN_DMDO_90_VAL)       rotation_deg = WIN_ROT_90;
            else if (dm->dmDisplayOrientation == WIN_DMDO_180_VAL) rotation_deg = WIN_ROT_180;
            else if (dm->dmDisplayOrientation == WIN_DMDO_270_VAL) rotation_deg = WIN_ROT_270;
        }

        DISPLAY_DEVICEW *dd = arena_push(scratch.arena, DISPLAY_DEVICEW, 1);
        dd->cb = sizeof(*dd);
        if (mi->szDevice[0] && win32_enum_display_devices_w(mi->szDevice, 0, dd, 0)) {
            win32_wide_to_utf8(dd->DeviceString, -1, dev_name, WIN_DEV_NAME_CAP);
        }
        mem_zero(dd, sizeof(*dd));
        dd->cb = sizeof(*dd);
        if (mi->szDevice[0] && win32_enum_display_devices_w(mi->szDevice, 0, dd, WIN_EDD_DEV_IFACE_NAME)) {
            (void)win_read_edid_from_iface_id(dd->DeviceID, edid_buf, &edid_len, scratch.arena);
        }
    }

    OS_OsSubpxPref os_pref = OS_SUBPX_PREF_UNKNOWN;
    if (dw_factory) {
        IDWriteRenderingParams *params = 0;
        HRESULT hr = hmon
            ? IDWriteFactory_CreateMonitorRenderingParams(dw_factory, hmon, &params)
            : E_FAIL;
        if (FAILED(hr) || !params) {
            hr = IDWriteFactory_CreateRenderingParams(dw_factory, &params);
        }
        if (SUCCEEDED(hr) && params) {
            DWRITE_PIXEL_GEOMETRY geom = IDWriteRenderingParams_GetPixelGeometry(params);
            if (geom == DWRITE_PIXEL_GEOMETRY_FLAT)     os_pref = OS_SUBPX_PREF_NONE;
            else if (geom == DWRITE_PIXEL_GEOMETRY_RGB) os_pref = OS_SUBPX_PREF_RGB;
            else if (geom == DWRITE_PIXEL_GEOMETRY_BGR) os_pref = OS_SUBPX_PREF_BGR;
            IDWriteRenderingParams_Release(params);
        }
    }

    if (os_pref == OS_SUBPX_PREF_UNKNOWN) {
        BOOL smoothing = FALSE;
        UINT sm_type = 0;
        UINT sm_orient = WIN_FE_ORIENT_RGB;
        if (win32_system_parameters_info_w(WIN_SPI_GET_SMOOTHING, 0, &smoothing, 0)) {
            if (!smoothing) {
                os_pref = OS_SUBPX_PREF_NONE;
            } else if (win32_system_parameters_info_w(WIN_SPI_GET_SMOOTHING_TYPE, 0, &sm_type, 0) &&
                       sm_type == WIN_FE_SMOOTHING_CLEARTYPE) {
                if (win32_system_parameters_info_w(WIN_SPI_GET_SMOOTHING_ORIENT, 0, &sm_orient, 0)) {
                    os_pref = (sm_orient == WIN_FE_ORIENT_BGR) ? OS_SUBPX_PREF_BGR : OS_SUBPX_PREF_RGB;
                }
            }
        }
    }

    OS_ScreenFontInfo info = os_screen_decide_render_mode(
        os_detect_dpi_scale(), pix_w, pix_h, rotation_deg, os_pref,
        edid_buf, (isize)edid_len, dev_name);
    scratch_end(scratch);
    return info;
}
