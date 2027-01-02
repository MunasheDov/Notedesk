#pragma once

/*
 * Dynamic WinHTTP Loader (Zero Static WINHTTP.dll PE Import).
 * Included by platform/os_win32_net.c. Loads winhttp.dll lazily via LoadLibraryA +
 * GetProcAddress so binaries start cleanly on Win95/98/ME/2000 where winhttp.dll
 * does not exist, returning a clear error when HTTP is requested.
 *
 * Pure C11, 100% CRT-free, zero app-domain references.
 */

#include <winhttp.h>

#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#endif
#ifndef WINHTTP_DECOMPRESSION_FLAG_ALL
#define WINHTTP_DECOMPRESSION_FLAG_ALL 0x00000003
#endif
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL
#define WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL 133
#endif
#ifndef WINHTTP_PROTOCOL_FLAG_HTTP2
#define WINHTTP_PROTOCOL_FLAG_HTTP2 0x1
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY
#define WINHTTP_OPTION_REDIRECT_POLICY 88
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP
#define WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP 1
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY_NEVER
#define WINHTTP_OPTION_REDIRECT_POLICY_NEVER 0
#endif
#ifndef WINHTTP_OPTION_MAX_CONNS_PER_SERVER
#define WINHTTP_OPTION_MAX_CONNS_PER_SERVER 73
#endif
#ifndef WINHTTP_OPTION_MAX_CONNS_PER_1_0_SERVER
#define WINHTTP_OPTION_MAX_CONNS_PER_1_0_SERVER 74
#endif

typedef HINTERNET (WINAPI *WinHttpOpenFn)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
typedef BOOL      (WINAPI *WinHttpSetOptionFn)(HINTERNET, DWORD, LPVOID, DWORD);
typedef BOOL      (WINAPI *WinHttpSetTimeoutsFn)(HINTERNET, int, int, int, int);
typedef BOOL      (WINAPI *WinHttpCrackUrlFn)(LPCWSTR, DWORD, DWORD, LPURL_COMPONENTS);
typedef HINTERNET (WINAPI *WinHttpConnectFn)(HINTERNET, LPCWSTR, INTERNET_PORT, DWORD);
typedef HINTERNET (WINAPI *WinHttpOpenRequestFn)(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR,
                                                 LPCWSTR, LPCWSTR *, DWORD);
typedef BOOL      (WINAPI *WinHttpAddReqHdrsFn)(HINTERNET, LPCWSTR, DWORD, DWORD);
typedef BOOL      (WINAPI *WinHttpSendReqFn)(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR);
typedef BOOL      (WINAPI *WinHttpRecvRespFn)(HINTERNET, LPVOID);
typedef BOOL      (WINAPI *WinHttpQueryHdrsFn)(HINTERNET, DWORD, LPCWSTR, LPVOID, LPDWORD, LPDWORD);
typedef BOOL      (WINAPI *WinHttpQueryAvailFn)(HINTERNET, LPDWORD);
typedef BOOL      (WINAPI *WinHttpReadDataFn)(HINTERNET, LPVOID, DWORD, LPDWORD);
typedef BOOL      (WINAPI *WinHttpCloseHandleFn)(HINTERNET);

typedef struct {
    HMODULE              dll;
    b32                  tried;
    b32                  ok;
    WinHttpOpenFn        open;
    WinHttpSetOptionFn   set_option;
    WinHttpSetTimeoutsFn set_timeouts;
    WinHttpCrackUrlFn    crack_url;
    WinHttpConnectFn     connect;
    WinHttpOpenRequestFn open_request;
    WinHttpAddReqHdrsFn  add_req_headers;
    WinHttpSendReqFn     send_request;
    WinHttpRecvRespFn    receive_response;
    WinHttpQueryHdrsFn   query_headers;
    WinHttpQueryAvailFn  query_data_avail;
    WinHttpReadDataFn    read_data;
    WinHttpCloseHandleFn close_handle;
} Win32HttpApi;

static Win32HttpApi g_winhttp_api = {0};

static b32 win32_http_dl_load_locked(void) {
    if (g_winhttp_api.tried) return g_winhttp_api.ok;
    g_winhttp_api.tried = 1;
    g_winhttp_api.dll = LoadLibraryA("winhttp.dll");
    if (!g_winhttp_api.dll) return 0;

    g_winhttp_api.open             = (WinHttpOpenFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpOpen");
    g_winhttp_api.set_option       = (WinHttpSetOptionFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpSetOption");
    g_winhttp_api.set_timeouts     = (WinHttpSetTimeoutsFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpSetTimeouts");
    g_winhttp_api.crack_url        = (WinHttpCrackUrlFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpCrackUrl");
    g_winhttp_api.connect          = (WinHttpConnectFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpConnect");
    g_winhttp_api.open_request     = (WinHttpOpenRequestFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpOpenRequest");
    g_winhttp_api.add_req_headers  = (WinHttpAddReqHdrsFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpAddRequestHeaders");
    g_winhttp_api.send_request     = (WinHttpSendReqFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpSendRequest");
    g_winhttp_api.receive_response = (WinHttpRecvRespFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpReceiveResponse");
    g_winhttp_api.query_headers    = (WinHttpQueryHdrsFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpQueryHeaders");
    g_winhttp_api.query_data_avail = (WinHttpQueryAvailFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpQueryDataAvailable");
    g_winhttp_api.read_data        = (WinHttpReadDataFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpReadData");
    g_winhttp_api.close_handle     = (WinHttpCloseHandleFn)(void *)GetProcAddress(g_winhttp_api.dll, "WinHttpCloseHandle");

    if (!g_winhttp_api.open || !g_winhttp_api.set_option || !g_winhttp_api.set_timeouts ||
        !g_winhttp_api.crack_url || !g_winhttp_api.connect || !g_winhttp_api.open_request ||
        !g_winhttp_api.add_req_headers || !g_winhttp_api.send_request ||
        !g_winhttp_api.receive_response || !g_winhttp_api.query_headers ||
        !g_winhttp_api.query_data_avail || !g_winhttp_api.read_data ||
        !g_winhttp_api.close_handle) {
        FreeLibrary(g_winhttp_api.dll);
        mem_zero(&g_winhttp_api, sizeof(g_winhttp_api));
        g_winhttp_api.tried = 1;
        return 0;
    }
    g_winhttp_api.ok = 1;
    return 1;
}

static void win32_http_dl_unload_locked(void) {
    if (g_winhttp_api.dll) {
        FreeLibrary(g_winhttp_api.dll);
    }
    mem_zero(&g_winhttp_api, sizeof(g_winhttp_api));
}
