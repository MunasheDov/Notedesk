#pragma once
#include "base/base_http_retry.h"

/* Included by the network backend, not individual request producers. */
static OS_HttpGate g_http_gate;
void os_http_set_gate(OS_HttpGate gate) {
    g_http_gate = gate;
}

static b32 os_gate_enabled(void) {
    return g_http_gate.begin != 0;
}

static b32 os_gate_direct(const char *url) {
    return g_http_gate.direct && g_http_gate.direct(url);
}

static b32 os_gate_begin_ex(OS_HttpPermit *p, const char *url, b32 urgent, i32 *out_status) {
    if (!os_gate_enabled()) return 1;
    i32 result = g_http_gate.begin(p, url, urgent);
    if (out_status) *out_status = result;
    return result == 0;
}

static b32 os_gate_begin(OS_HttpPermit *p, const char *url, i32 *out_status) {
    return os_gate_begin_ex(p, url, 0, out_status);
}

static b32 os_gate_stream_begin(OS_HttpPermit *p, const char *url, i32 *out_status,
                                OS_HttpStreamChunkFn on_chunk, void *ctx) {
    enum { kStreamPollMs = 10 };
    i32 status = 0;
    if (!out_status) out_status = &status;
    /* Stream downloads have their own thread and preempt background thumbnails. */
    while (on_chunk(0, 0, -1, ctx)) {
        if (os_gate_begin_ex(p, url, 1, out_status)) return 1;
        if (*out_status != OS_HTTP_DEFERRED) return 0;
        os_delay_ms(kStreamPollMs);
    }
    *out_status = OS_HTTP_CANCELED;
    return 0;
}

static void os_gate_headers(OS_HttpPermit *p, i32 status, i32 retry_sec) {
    if (p->token) g_http_gate.headers(p, status, retry_sec);
}

static void os_gate_finish(OS_HttpPermit *p, i32 status, b32 ok) {
    if (p->token) g_http_gate.finish(p, status, ok);
    p->token = 0;
}
