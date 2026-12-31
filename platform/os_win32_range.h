#pragma once

/*
 * WinHTTP HTTP Range GET helper for non-faststart MP4 tail-moov streaming.
 * Included directly from platform/os_win32_net.c. Pure C11, CRT-free.
 */

b32 win32_http_get_range(const char *url, i64 range_start, i64 range_end, isize max_bytes,
                         u8 **out_body, isize *out_len, i32 *out_status) {
    enum { WINHTTP_RANGE_HDR_CAP = 80 };
    if (out_body) *out_body = 0;
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (!url || !url[0] || !str_url_is_http(url) || range_start < 0 || range_end < range_start) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *gate_key = arena_push(scratch.arena, char, URL_CAP);
    cstr_fmt(gate_key, URL_CAP, "%s?__r=%lld", url, range_start);
    OS_HttpPermit p = {0};
    i32 local_status = 0;
    if (!out_status) out_status = &local_status;
    if (!os_gate_begin_ex(&p, gate_key, 1, out_status)) {
        scratch_end(scratch);
        return 0;
    }
    scratch_end(scratch);

    HINTERNET conn = 0;
    HINTERNET req = 0;
    if (!winhttp_begin_get(url, &conn, &req, 0)) {
        os_gate_finish(&p, 0, 0);
        return 0;
    }

    char rhdr[WINHTTP_RANGE_HDR_CAP];
    cstr_fmt(rhdr, (isize)sizeof(rhdr), "Range: bytes=%lld-%lld\r\n", range_start, range_end);
    wchar_t wrhdr[WINHTTP_RANGE_HDR_CAP];
    win32_utf8_to_wide(rhdr, cstr_len(rhdr), wrhdr, WINHTTP_RANGE_HDR_CAP);
    WinHttpAddRequestHeaders(req, wrhdr, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    b32 ok = 0;
    u8 *buf = 0;
    isize len = 0;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, 0)) {
        winhttp_headers(req, &p, out_status);
        if (*out_status == HTTP_PARTIAL_CONTENT) {
            isize cap = 0;
            isize limit = max_bytes > 0 ? max_bytes : MB(WINHTTP_MAX_BODY_DEF_MB);
            b32 failed = 0;
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(req, &avail)) {
                    failed = 1;
                    break;
                }
                if (avail == 0) break;
                if (len >= limit || (isize)avail > limit - len) {
                    failed = 1;
                    break;
                }
                isize need = len + (isize)avail + 1;
                if (need > cap) {
                    isize ncap = cap > 0 ? cap * 2 : WINHTTP_BUF_INIT_CAP;
                    while (ncap < need && ncap < limit + 1) ncap *= 2;
                    if (ncap > limit + 1) ncap = limit + 1;
                    u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap);
                    if (!nb) {
                        failed = 1;
                        break;
                    }
                    buf = nb;
                    cap = ncap;
                }
                DWORD got = 0;
                if (!WinHttpReadData(req, buf + len, avail, &got)) {
                    failed = 1;
                    break;
                }
                if (got == 0) break;
                len += (isize)got;
            }
            if (!failed && buf && len > 0) {
                buf[len] = 0;
                ok = 1;
            }
        }
    }
    os_gate_finish(&p, *out_status, ok);
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    if (!ok) {
        os_mem_free(buf);
        return 0;
    }
    if (out_body) *out_body = buf;
    else os_mem_free(buf);
    if (out_len) *out_len = len;
    return 1;
}
