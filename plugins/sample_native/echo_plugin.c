/*
 * plugins/sample_native/echo_plugin.c — Reference Native C-FFI Plugin for NoteDesk.
 *
 * Build (Linux):
 *   gcc -std=c11 -O2 -shared -fPIC -Iinclude -o echo_plugin.so plugins/sample_native/echo_plugin.c
 * Build (Win64):
 *   x86_64-w64-mingw32-gcc -std=c11 -O2 -shared -Iinclude -o echo_plugin.dll plugins/sample_native/echo_plugin.c
 *
 * Supported ops:
 *   - echo       : returns input bytes unchanged
 *   - upper      : converts ASCII a..z to A..Z
 *   - stats      : reports bytes, lines, and words
 *   - draw_demo  : emits a Draw & Widget Command Stream (NDDS) demonstrating custom views
 *   - crash_test : deliberately triggers SIGSEGV/SEH to verify notedesk-guest crash isolation
 */

#include "notedesk_plugin.h"

#include <stdio.h>
#include <string.h>

static uint32_t g_call_count = 0u;

static void set_err(char *err_buf, uint32_t err_cap, const char *msg) {
    if (!err_buf || err_cap == 0u || !msg) return;
    snprintf(err_buf, (size_t)err_cap, "%s", msg);
}

ND_EXPORT uint32_t nd_plugin_api_version(void) {
    return ND_PLUGIN_API_VERSION;
}

ND_EXPORT int32_t nd_plugin_info(char *out_ini, uint32_t out_cap) {
    static const char kInfo[] =
        "name = echo_plugin\n"
        "version = 1.0.0\n"
        "runtime = native\n"
        "ops = echo,upper,stats,draw_demo,crash_test\n";
    if (!out_ini || out_cap == 0u) return ND_ERR_INVALID_ARG;
    int n = snprintf(out_ini, (size_t)out_cap, "%s", kInfo);
    if (n < 0) return ND_ERR_GENERIC;
    return (uint32_t)n < out_cap ? (int32_t)n : (int32_t)(out_cap - 1u);
}

ND_EXPORT int32_t nd_plugin_call(const char *op,
                                 const uint8_t *in_data, uint32_t in_len,
                                 uint8_t *out_data, uint32_t out_cap, uint32_t *out_len,
                                 char *err_buf, uint32_t err_cap) {
    if (out_len) *out_len = 0u;
    if (!op || !out_len) {
        set_err(err_buf, err_cap, "invalid arguments");
        return ND_ERR_INVALID_ARG;
    }
    g_call_count++;

    if (strcmp(op, "echo") == 0) {
        if (in_len > out_cap) {
            set_err(err_buf, err_cap, "output buffer too small");
            return ND_ERR_OVERFLOW;
        }
        if (in_len > 0u && in_data && out_data) memcpy(out_data, in_data, (size_t)in_len);
        *out_len = in_len;
        return ND_OK;
    }

    if (strcmp(op, "upper") == 0) {
        if (in_len > out_cap) {
            set_err(err_buf, err_cap, "output buffer too small");
            return ND_ERR_OVERFLOW;
        }
        for (uint32_t i = 0u; i < in_len; ++i) {
            uint8_t c = in_data ? in_data[i] : 0u;
            if (c >= 'a' && c <= 'z') c = (uint8_t)(c - ('a' - 'A'));
            out_data[i] = c;
        }
        *out_len = in_len;
        return ND_OK;
    }

    if (strcmp(op, "stats") == 0) {
        uint32_t lines = (in_len > 0u) ? 1u : 0u;
        uint32_t words = 0u;
        int in_word = 0;
        for (uint32_t i = 0u; i < in_len; ++i) {
            uint8_t c = in_data ? in_data[i] : 0u;
            if (c == '\n') lines++;
            int sp = (c == ' ' || c == '\t' || c == '\n' || c == '\r');
            if (sp) {
                in_word = 0;
            } else if (!in_word) {
                in_word = 1;
                words++;
            }
        }
        int n = snprintf((char *)out_data, (size_t)out_cap,
                         "bytes = %u\nlines = %u\nwords = %u\ncalls = %u\n",
                         in_len, lines, words, g_call_count);
        if (n < 0 || (uint32_t)n >= out_cap) {
            set_err(err_buf, err_cap, "stats output overflow");
            return ND_ERR_OVERFLOW;
        }
        *out_len = (uint32_t)n;
        return ND_OK;
    }

    if (strcmp(op, "draw_demo") == 0) {
        NdDrawWriter w;
        nd_draw_begin(&w, out_data, out_cap);
        nd_draw_clip_push(&w, 0, 0, 480, 220);
        nd_draw_rect(&w, 8, 8, 464, 204, 0xFF1E1E2Eu);
        nd_draw_outline(&w, 8, 8, 464, 204, 2, 0xFF89B4FAu);
        const char *title = "NoteDesk Plugin Draw Stream Demo";
        nd_draw_text(&w, 24, 24, 18, 0xFFCDD6F4u, ND_TEXT_BOLD, title, (uint32_t)strlen(title));

        char sub[128];
        int sn = snprintf(sub, sizeof(sub), "Payload: %u bytes | Calls: %u", in_len, g_call_count);
        if (sn > 0) {
            nd_draw_text(&w, 24, 58, 14, 0xFFA6E3A1u, ND_TEXT_MONO, sub, (uint32_t)sn);
        }
        nd_draw_button(&w, 24, 100, 128, 32, 1u, "Refresh", 7u);
        nd_draw_button(&w, 168, 100, 128, 32, 2u, "Apply", 5u);
        nd_draw_clip_pop(&w);

        uint32_t total = nd_draw_finish(&w);
        if (total == 0u) {
            set_err(err_buf, err_cap, "draw stream overflow");
            return ND_ERR_OVERFLOW;
        }
        *out_len = total;
        return ND_OK;
    }

    if (strcmp(op, "crash_test") == 0) {
        volatile int *bad_ptr = (volatile int *)0;
        *bad_ptr = 0xDEAD;
        return ND_OK;
    }

    set_err(err_buf, err_cap, "unknown plugin op");
    return ND_ERR_UNKNOWN_OP;
}

ND_EXPORT void nd_plugin_shutdown(void) {
    g_call_count = 0u;
}
