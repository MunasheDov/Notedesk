/*
 * plugins/sample_wasm/word_stats.c — Reference Fuel-Metered WASM Plugin (Zero-Libc C11).
 *
 * Build with clang:
 *   clang --target=wasm32 -nostdlib -O2 -Iinclude \
 *         -Wl,--no-entry -Wl,--export-all -o word_stats.wasm plugins/sample_wasm/word_stats.c
 *
 * Demonstrates the NoteDesk portable WASM plugin ABI:
 *   - nd_plugin_api_version() -> ND_PLUGIN_API_VERSION (1)
 *   - nd_alloc(size)          -> bump allocator inside linear memory
 *   - nd_plugin_info(out,cap) -> INI metadata describing exposed ops
 *   - nd_plugin_call(op,op_len,in,in_len,out,out_cap) -> counts bytes/lines/words/chars
 */

#include "notedesk_plugin.h"

enum {
    WS_HEAP_CAP = 131072u,
};

static u8  g_heap[WS_HEAP_CAP];
static u32 g_heap_pos = 0u;

ND_EXPORT u32 nd_plugin_api_version(void) {
    return ND_PLUGIN_API_VERSION;
}

ND_EXPORT u32 nd_alloc(u32 size) {
    u32 aligned = (g_heap_pos + 7u) & ~7u;
    if (size > WS_HEAP_CAP || aligned > WS_HEAP_CAP - size) return 0u;
    g_heap_pos = aligned + size;
    return (u32)(uintptr_t)(g_heap + aligned);
}

ND_EXPORT void nd_reset(void) {
    g_heap_pos = 0u;
}

static u32 ws_copy(u8 *dst, u32 pos, u32 cap, const char *s) {
    while (*s && pos < cap) dst[pos++] = (u8)*s++;
    return pos;
}

static u32 ws_put_u32(u8 *dst, u32 pos, u32 cap, u32 v) {
    char tmp[16];
    u32 n = 0u;
    if (v == 0u) {
        tmp[n++] = '0';
    } else {
        while (v > 0u && n < 16u) {
            tmp[n++] = (char)('0' + (v % 10u));
            v /= 10u;
        }
    }
    while (n > 0u && pos < cap) dst[pos++] = (u8)tmp[--n];
    return pos;
}

static int ws_is_space(u8 c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

ND_EXPORT i32 nd_plugin_info(u8 *out_ini, u32 out_cap) {
    static const char kInfo[] =
        "name = word_stats\n"
        "version = 1.0.0\n"
        "runtime = wasm\n"
        "ops = stats,count\n";
    if (!out_ini || out_cap == 0u) return ND_ERR_INVALID_ARG;
    u32 n = ws_copy(out_ini, 0u, out_cap, kInfo);
    return (i32)n;
}

ND_EXPORT i32 nd_plugin_call(const u8 *op, u32 op_len,
                             const u8 *in_data, u32 in_len,
                             u8 *out_data, u32 out_cap) {
    (void)op;
    (void)op_len;
    if (!out_data || out_cap == 0u) return ND_ERR_INVALID_ARG;

    u32 lines = (in_len > 0u) ? 1u : 0u;
    u32 words = 0u;
    u32 chars = 0u;
    int in_word = 0;

    for (u32 i = 0u; i < in_len; ++i) {
        u8 c = in_data[i];
        if ((c & 0xC0u) != 0x80u) chars++; /* UTF-8 codepoint lead byte */
        if (c == '\n') lines++;
        if (ws_is_space(c)) {
            in_word = 0;
        } else if (!in_word) {
            in_word = 1;
            words++;
        }
    }

    u32 pos = 0u;
    pos = ws_copy(out_data, pos, out_cap, "bytes = ");
    pos = ws_put_u32(out_data, pos, out_cap, in_len);
    pos = ws_copy(out_data, pos, out_cap, "\nchars = ");
    pos = ws_put_u32(out_data, pos, out_cap, chars);
    pos = ws_copy(out_data, pos, out_cap, "\nwords = ");
    pos = ws_put_u32(out_data, pos, out_cap, words);
    pos = ws_copy(out_data, pos, out_cap, "\nlines = ");
    pos = ws_put_u32(out_data, pos, out_cap, lines);
    pos = ws_copy(out_data, pos, out_cap, "\n");
    return (i32)pos;
}
