#ifndef NOTEDESK_PLUGIN_H
#define NOTEDESK_PLUGIN_H

/*
 * NoteDesk Public Plugin C-FFI, Guest RPC & Draw/Widget Command Stream Contract (C11).
 *
 * Works both inside NoteDesk's freestanding kit (after base/base.h) and standalone
 * in external native (.so/.dll) or WebAssembly (.wasm) plugins.
 */

#if !defined(BASE_STATIC_ASSERT)
#include <stdint.h>
typedef uint8_t  u8;
typedef int32_t  i32;
typedef uint32_t u32;
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#define ND_EXPORT __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#define ND_EXPORT __attribute__((visibility("default")))
#else
#define ND_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define ND_PLUGIN_API_VERSION 1u

/* ---- Status Codes ---- */

enum {
    ND_OK               = 0,
    ND_ERR_GENERIC      = -1,
    ND_ERR_UNKNOWN_OP   = -2,
    ND_ERR_INVALID_ARG  = -3,
    ND_ERR_OVERFLOW     = -4,
    ND_ERR_NOT_LOADED   = -5,
    ND_ERR_LOAD_FAIL    = -6,
    ND_ERR_API_MISMATCH = -7,
    ND_ERR_CRASHED      = -8,
    ND_ERR_TIMEOUT      = -9,
};

/* ---- Framed Guest Subprocess RPC Protocol (notedesk <-> notedesk-guest) ---- */

enum {
    NDG_MAGIC      = 0x4E444750u, /* "NDGP" */
    NDG_REQ_PING   = 1,
    NDG_REQ_LOAD   = 2, /* name = plugin_name, body = path_utf8 */
    NDG_REQ_UNLOAD = 3, /* name = plugin_name */
    NDG_REQ_CALL   = 4, /* name = plugin_name, op = op_name, body = payload */
    NDG_REQ_QUIT   = 5,
    NDG_MAX_MSG    = 16 * 1024 * 1024,
};

typedef struct {
    u32 magic;
    u32 req_id;
    u32 kind;
    u32 name_len;
    u32 op_len;
    u32 body_len;
} NdgReqHdr;

typedef struct {
    u32 magic;
    u32 req_id;
    i32 status;
    u32 body_len;
    u32 err_len;
} NdgRespHdr;

/* ---- Draw & Widget Command Stream (custom plugin views / panels / modes) ---- */

enum {
    ND_DRAW_MAGIC     = 0x4E444453u, /* "NDDS" */
    ND_DRAW_RECT      = 1, /* i32 x,y,w,h; u32 rgba */
    ND_DRAW_OUTLINE   = 2, /* i32 x,y,w,h,thick; u32 rgba */
    ND_DRAW_TEXT      = 3, /* i32 x,y,fpx; u32 rgba,flags,text_len; u8 text[] */
    ND_DRAW_BUTTON    = 4, /* i32 x,y,w,h; u32 id,label_len; u8 label[] */
    ND_DRAW_CLIP_PUSH = 5, /* i32 x,y,w,h */
    ND_DRAW_CLIP_POP  = 6,
};

enum {
    ND_TEXT_NORMAL = 0u,
    ND_TEXT_BOLD   = 1u << 0,
    ND_TEXT_MONO   = 1u << 1,
};

typedef struct {
    u32 magic;     /* ND_DRAW_MAGIC ("NDDS") */
    u32 version;   /* ND_PLUGIN_API_VERSION */
    u32 cmd_count; /* Number of draw commands following header */
    u32 byte_len;  /* Byte length of command payload following header */
} NdDrawStreamHdr;

typedef struct {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
    u32 rgba;
} NdDrawRectCmd;

typedef struct {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
    i32 thick;
    u32 rgba;
} NdDrawOutlineCmd;

typedef struct {
    i32 x;
    i32 y;
    i32 fpx;
    u32 rgba;
    u32 flags;
    u32 text_len;
} NdDrawTextCmd;

typedef struct {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
    u32 id;
    u32 label_len;
} NdDrawButtonCmd;

typedef struct {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
} NdDrawClipCmd;

/* ---- Native Shared-Library Plugin Exported C-FFI Signatures ----
 *
 * Required exports:
 *   ND_EXPORT uint32_t nd_plugin_api_version(void);
 *   ND_EXPORT int32_t  nd_plugin_call(const char *op,
 *                                     const uint8_t *in_data, uint32_t in_len,
 *                                     uint8_t *out_data, uint32_t out_cap, uint32_t *out_len,
 *                                     char *err_buf, uint32_t err_cap);
 *
 * Optional exports:
 *   ND_EXPORT int32_t  nd_plugin_info(char *out_ini, uint32_t out_cap);
 *   ND_EXPORT void     nd_plugin_shutdown(void);
 */

typedef u32 (*NdPluginApiVersionFn)(void);
typedef i32 (*NdPluginInfoFn)(char *out_ini, u32 out_cap);
typedef i32 (*NdPluginCallFn)(const char *op,
                              const u8 *in_data, u32 in_len,
                              u8 *out_data, u32 out_cap, u32 *out_len,
                              char *err_buf, u32 err_cap);
typedef void (*NdPluginShutdownFn)(void);

/* ---- Zero-Dependency Draw Command Stream Builder Helpers ---- */

typedef struct {
    u8 *buf;
    u32 cap;
    u32 pos;
    u32 cmd_count;
    i32 overflow;
} NdDrawWriter;

static inline void nd_draw_put_u32_at(u8 *dst, u32 v) {
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8) & 0xFFu);
    dst[2] = (u8)((v >> 16) & 0xFFu);
    dst[3] = (u8)((v >> 24) & 0xFFu);
}

static inline u32 nd_draw_get_u32_at(const u8 *src) {
    return (u32)src[0] | ((u32)src[1] << 8) | ((u32)src[2] << 16) | ((u32)src[3] << 24);
}

static inline void nd_draw_put_u32(NdDrawWriter *w, u32 v) {
    if (!w || w->overflow || w->pos + 4u > w->cap) {
        if (w) w->overflow = 1;
        return;
    }
    nd_draw_put_u32_at(w->buf + w->pos, v);
    w->pos += 4u;
}

static inline void nd_draw_put_i32(NdDrawWriter *w, i32 v) {
    nd_draw_put_u32(w, (u32)v);
}

static inline void nd_draw_put_bytes(NdDrawWriter *w, const void *src, u32 len) {
    if (!w || w->overflow) return;
    if (len == 0u) return;
    if (!src || w->pos > w->cap || len > w->cap - w->pos) {
        w->overflow = 1;
        return;
    }
    const u8 *s = (const u8 *)src;
    for (u32 i = 0; i < len; ++i) w->buf[w->pos + i] = s[i];
    w->pos += len;
}

static inline void nd_draw_begin(NdDrawWriter *w, u8 *buf, u32 cap) {
    if (!w) return;
    w->buf = buf;
    w->cap = cap;
    w->pos = 0u;
    w->cmd_count = 0u;
    w->overflow = (!buf || cap < 16u) ? 1 : 0;
    if (!w->overflow) w->pos = 16u; /* Reserve space for NdDrawStreamHdr */
}

static inline void nd_draw_rect(NdDrawWriter *w, i32 x, i32 y, i32 w_px, i32 h_px, u32 rgba) {
    nd_draw_put_u32(w, (u32)ND_DRAW_RECT);
    nd_draw_put_i32(w, x);
    nd_draw_put_i32(w, y);
    nd_draw_put_i32(w, w_px);
    nd_draw_put_i32(w, h_px);
    nd_draw_put_u32(w, rgba);
    if (w && !w->overflow) w->cmd_count++;
}

static inline void nd_draw_outline(NdDrawWriter *w, i32 x, i32 y, i32 w_px, i32 h_px,
                                   i32 thick, u32 rgba) {
    nd_draw_put_u32(w, (u32)ND_DRAW_OUTLINE);
    nd_draw_put_i32(w, x);
    nd_draw_put_i32(w, y);
    nd_draw_put_i32(w, w_px);
    nd_draw_put_i32(w, h_px);
    nd_draw_put_i32(w, thick);
    nd_draw_put_u32(w, rgba);
    if (w && !w->overflow) w->cmd_count++;
}

static inline void nd_draw_text(NdDrawWriter *w, i32 x, i32 y, i32 fpx, u32 rgba,
                                u32 flags, const char *text, u32 text_len) {
    nd_draw_put_u32(w, (u32)ND_DRAW_TEXT);
    nd_draw_put_i32(w, x);
    nd_draw_put_i32(w, y);
    nd_draw_put_i32(w, fpx);
    nd_draw_put_u32(w, rgba);
    nd_draw_put_u32(w, flags);
    nd_draw_put_u32(w, text_len);
    nd_draw_put_bytes(w, text, text_len);
    if (w && !w->overflow) w->cmd_count++;
}

static inline void nd_draw_button(NdDrawWriter *w, i32 x, i32 y, i32 w_px, i32 h_px,
                                  u32 id, const char *label, u32 label_len) {
    nd_draw_put_u32(w, (u32)ND_DRAW_BUTTON);
    nd_draw_put_i32(w, x);
    nd_draw_put_i32(w, y);
    nd_draw_put_i32(w, w_px);
    nd_draw_put_i32(w, h_px);
    nd_draw_put_u32(w, id);
    nd_draw_put_u32(w, label_len);
    nd_draw_put_bytes(w, label, label_len);
    if (w && !w->overflow) w->cmd_count++;
}

static inline void nd_draw_clip_push(NdDrawWriter *w, i32 x, i32 y, i32 w_px, i32 h_px) {
    nd_draw_put_u32(w, (u32)ND_DRAW_CLIP_PUSH);
    nd_draw_put_i32(w, x);
    nd_draw_put_i32(w, y);
    nd_draw_put_i32(w, w_px);
    nd_draw_put_i32(w, h_px);
    if (w && !w->overflow) w->cmd_count++;
}

static inline void nd_draw_clip_pop(NdDrawWriter *w) {
    nd_draw_put_u32(w, (u32)ND_DRAW_CLIP_POP);
    if (w && !w->overflow) w->cmd_count++;
}

static inline u32 nd_draw_finish(NdDrawWriter *w) {
    if (!w || w->overflow || w->pos < 16u) return 0u;
    nd_draw_put_u32_at(w->buf + 0u, (u32)ND_DRAW_MAGIC);
    nd_draw_put_u32_at(w->buf + 4u, (u32)ND_PLUGIN_API_VERSION);
    nd_draw_put_u32_at(w->buf + 8u, w->cmd_count);
    nd_draw_put_u32_at(w->buf + 12u, w->pos - 16u);
    return w->pos;
}

#ifdef __cplusplus
}
#endif

#endif /* NOTEDESK_PLUGIN_H */
