/*
 * Linux Synchronous HTTP GET Backend via dlopen libcurl.so.4 (Pure C11).
 * Thread-local persistent Keep-Alive handles + automatic gzip/deflate + IMS + Last-Modified.
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "platform/os_linux_internal.h"
#include "base/base_dl.h"
#include "base/base_http_gate.h"
#include "base/base_prof.h"

#include <pthread.h>

enum {
    OS_CURLOPT_WRITEDATA         = 10001,
    OS_CURLOPT_URL               = 10002,
    OS_CURLOPT_RANGE             = 10007,
    OS_CURLOPT_USERAGENT         = 10018,
    OS_CURLOPT_HTTPHEADER        = 10023,
    OS_CURLOPT_HEADERDATA        = 10029,
    OS_CURLOPT_SHARE             = 10100,
    OS_CURLOPT_ACCEPT_ENCODING   = 10102,
    OS_CURLOPT_WRITEFUNCTION     = 20011,
    OS_CURLOPT_HEADERFUNCTION    = 20079,
    OS_CURLOPT_LOW_SPEED_LIMIT   = 19,
    OS_CURLOPT_LOW_SPEED_TIME    = 20,
    OS_CURLOPT_FOLLOWLOCATION    = 52,
    OS_CURLOPT_NOPROGRESS        = 43,
    OS_CURLOPT_XFERINFODATA      = 10057,
    OS_CURLOPT_XFERINFOFUNCTION  = 20219,
    OS_CURLOPT_MAXREDIRS         = 68,
    OS_CURLOPT_NOBODY            = 44,
    OS_CURLOPT_HTTP_VERSION      = 84,
    OS_CURLOPT_BUFFERSIZE        = 98,
    OS_CURLOPT_NOSIGNAL          = 99,
    OS_CURLOPT_TIMEOUT_MS        = 155,
    OS_CURLOPT_CONNECTTIMEOUT_MS = 156,
    OS_CURLOPT_PROTOCOLS         = 181,
    OS_CURLOPT_REDIR_PROTOCOLS   = 182,
    OS_CURLPROTO_HTTPS           = 2L,
    OS_CURLPROTO_HTTP_HTTPS      = 3L,
    OS_CURLOPT_PRIVATE           = 10103,
    OS_CURLOPT_TCP_KEEPALIVE     = 213,
    OS_CURLOPT_PIPEWAIT          = 237,
    OS_CURLOPT_SUPPRESS_CONNECT_HEADERS = 265,
    OS_CURLINFO_RESPONSE_CODE    = 0x200002,
    OS_CURL_HTTP_VERSION_2TLS    = 4,
    OS_CURLMOPT_PIPELINING       = 3,
    OS_CURLMOPT_MAX_HOST_CONNECTIONS  = 7,
    OS_CURLMOPT_MAX_TOTAL_CONNECTIONS = 13,
    OS_CURLPIPE_MULTIPLEX        = 2,
    OS_CURLMSG_DONE              = 1,
    OS_CURLSHOPT_SHARE           = 1,
    OS_CURLSHOPT_LOCKFUNC        = 3,
    OS_CURLSHOPT_UNLOCKFUNC      = 4,
    OS_CURL_LOCK_DATA_DNS        = 3,
    OS_CURL_LOCK_DATA_SSL_SESS   = 4,
    OS_CURL_SHARE_MU_COUNT       = 8,
    OS_CURL_SHARE_MU_MASK        = 7u,
    OS_CURL_GLOBAL_DEFAULT       = 3L,
    OS_CURL_MAX_BODY_MB          = 64,
    OS_CURL_PREALLOC_MAX_MB      = 8,
    OS_CURL_INIT_BUF_CAP         = 16384,
    OS_CURL_HDR_LM_LEN           = 14, /* sizeof("last-modified:") - 1 */
    OS_CURL_HDR_CL_LEN           = 15, /* sizeof("content-length:") - 1 */
    OS_CURL_HDR_RA_LEN           = 12, /* sizeof("retry-after:") - 1 */
    OS_CURL_MAX_REDIRS           = 5L,
    OS_CURL_IMS_CAP              = 140,
    OS_CURL_SYNC_BUFSIZE         = 131072L,
    OS_CURL_BATCH_BUFSIZE        = 65536L,
    OS_CURL_CONN_TIMEOUT_MS      = 8000L,
    OS_CURL_TOTAL_TIMEOUT_MS     = 25000L,
    OS_CURL_LOW_SPEED_BPS        = 1024L,
    OS_CURL_LOW_SPEED_SEC        = 25L,
    OS_CURL_PRECONN_TIMEOUT_MS   = 6000L,
    OS_CURL_PRECONN_TOTAL_MS     = 8000L,
    OS_CURL_MAX_HOST_CONNS       = 2L,
    OS_CURL_MAX_TOTAL_CONNS      = 8L,
    OS_CURL_POLL_MS              = 50,
    OS_CURL_STREAM_POOL_CAP      = 4,
    OS_CURL_BATCH_MULTI_CAP      = 8,
};

typedef struct {
    i32   msg;
    void *easy_handle;
    union {
        void *whatever;
        i32   result;
    } data;
} OsCurlMsg;

static struct {
    void *lib;
    b32   tried;
    b32   ok;
    b32   has_tls_key;
    pthread_key_t tls_key;
    void *share;

    i32         (*global_init)(long);
    void       *(*easy_init)(void);
    void        (*easy_cleanup)(void *);
    void        (*easy_reset)(void *);
    i32         (*easy_setopt)(void *, i32, ...);
    i32         (*easy_perform)(void *);
    i32         (*easy_getinfo)(void *, i32, ...);
    const char *(*easy_strerror)(i32);
    void       *(*slist_append)(void *, const char *);
    void        (*slist_free_all)(void *);
    void       *(*share_init)(void);
    i32         (*share_setopt)(void *, i32, ...);
    void       *(*multi_init)(void);
    i32         (*multi_cleanup)(void *);
    i32         (*multi_setopt)(void *, i32, ...);
    i32         (*multi_add_handle)(void *, void *);
    i32         (*multi_remove_handle)(void *, void *);
    i32         (*multi_perform)(void *, i32 *);
    i32         (*multi_poll)(void *, void *, u32, i32, i32 *);
    i32         (*multi_wakeup)(void *);
    OsCurlMsg  *(*multi_info_read)(void *, i32 *);
} g_curl;

static pthread_mutex_t g_h2_mu = PTHREAD_MUTEX_INITIALIZER;
static void *g_batch_multis[OS_CURL_BATCH_MULTI_CAP];

static pthread_mutex_t g_stream_pool_mu = PTHREAD_MUTEX_INITIALIZER;
static void *g_stream_pool[OS_CURL_STREAM_POOL_CAP];
static i32 g_stream_pool_count = 0;

static pthread_mutex_t g_curl_init_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_curl_share_mu[OS_CURL_SHARE_MU_COUNT] = {
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
};

static void curl_share_lock_cb(void *handle, i32 data, i32 access, void *userptr) {
    (void)handle;
    (void)access;
    (void)userptr;
    pthread_mutex_lock(&g_curl_share_mu[(u32)data & OS_CURL_SHARE_MU_MASK]);
}

static void curl_share_unlock_cb(void *handle, i32 data, void *userptr) {
    (void)handle;
    (void)userptr;
    pthread_mutex_unlock(&g_curl_share_mu[(u32)data & OS_CURL_SHARE_MU_MASK]);
}

static void curl_tls_destructor(void *handle) {
    if (handle && g_curl.easy_cleanup) {
        g_curl.easy_cleanup(handle);
    }
}

static b32 curl_ensure_loaded(void) {
    pthread_mutex_lock(&g_curl_init_mu);
    if (!g_curl.tried) {
        g_curl.tried = 1;
        static const char *const kNames[] = {
            "libcurl.so.4",
            "libcurl.so",
        };
        void *h = dl_open_any(kNames, countof(kNames));
        if (h) {
            const DlSym kSyms[] = {
                DL_OPT_ENTRY(g_curl.global_init,    "curl_global_init"),
                DL_REQ_ENTRY(g_curl.easy_init,      "curl_easy_init"),
                DL_REQ_ENTRY(g_curl.easy_cleanup,   "curl_easy_cleanup"),
                DL_OPT_ENTRY(g_curl.easy_reset,     "curl_easy_reset"),
                DL_REQ_ENTRY(g_curl.easy_setopt,    "curl_easy_setopt"),
                DL_REQ_ENTRY(g_curl.easy_perform,   "curl_easy_perform"),
                DL_REQ_ENTRY(g_curl.easy_getinfo,   "curl_easy_getinfo"),
                DL_OPT_ENTRY(g_curl.easy_strerror,  "curl_easy_strerror"),
                DL_OPT_ENTRY(g_curl.slist_append,   "curl_slist_append"),
                DL_OPT_ENTRY(g_curl.slist_free_all, "curl_slist_free_all"),
                DL_OPT_ENTRY(g_curl.share_init,     "curl_share_init"),
                DL_OPT_ENTRY(g_curl.share_setopt,   "curl_share_setopt"),
                DL_OPT_ENTRY(g_curl.multi_init,          "curl_multi_init"),
                DL_OPT_ENTRY(g_curl.multi_cleanup,       "curl_multi_cleanup"),
                DL_OPT_ENTRY(g_curl.multi_setopt,        "curl_multi_setopt"),
                DL_OPT_ENTRY(g_curl.multi_add_handle,    "curl_multi_add_handle"),
                DL_OPT_ENTRY(g_curl.multi_remove_handle, "curl_multi_remove_handle"),
                DL_OPT_ENTRY(g_curl.multi_perform,       "curl_multi_perform"),
                DL_OPT_ENTRY(g_curl.multi_poll,          "curl_multi_poll"),
                DL_OPT_ENTRY(g_curl.multi_wakeup,        "curl_multi_wakeup"),
                DL_OPT_ENTRY(g_curl.multi_info_read,     "curl_multi_info_read"),
            };
            if (dl_load_syms(h, kSyms, countof(kSyms))) {
                if (g_curl.global_init) {
                    g_curl.global_init(OS_CURL_GLOBAL_DEFAULT);
                }
                if (g_curl.share_init && g_curl.share_setopt) {
                    g_curl.share = g_curl.share_init();
                    if (g_curl.share) {
                        g_curl.share_setopt(g_curl.share, OS_CURLSHOPT_LOCKFUNC, curl_share_lock_cb);
                        g_curl.share_setopt(g_curl.share, OS_CURLSHOPT_UNLOCKFUNC, curl_share_unlock_cb);
                        g_curl.share_setopt(g_curl.share, OS_CURLSHOPT_SHARE, OS_CURL_LOCK_DATA_DNS);
                        g_curl.share_setopt(g_curl.share, OS_CURLSHOPT_SHARE, OS_CURL_LOCK_DATA_SSL_SESS);
                    }
                }
                if (pthread_key_create(&g_curl.tls_key, curl_tls_destructor) == 0) {
                    g_curl.has_tls_key = 1;
                }
                g_curl.lib = h;
                g_curl.ok = 1;
            } else {
                dlclose(h);
            }
        }
    }
    b32 ok = g_curl.ok;
    pthread_mutex_unlock(&g_curl_init_mu);
    return ok;
}

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    isize max_bytes;
    b32   oom;
} CurlBuf;

static b32 curl_exceeds_limit(isize cur, usize add, isize max_bytes) {
    isize limit = max_bytes > 0 ? max_bytes : MB(OS_CURL_MAX_BODY_MB);
    return (cur >= limit || add > (usize)(limit - cur)) ? 1 : 0;
}

static usize curl_write_cb(char *ptr, usize size, usize nmemb, void *userdata) {
    CurlBuf *b = (CurlBuf *)userdata;
    if (size > 0 && nmemb > ((usize)~(usize)0) / size) {
        b->oom = 1;
        return 0;
    }
    usize n = size * nmemb;
    if (n == 0) {
        return 0;
    }
    if (curl_exceeds_limit(b->len, n, b->max_bytes)) {
        b->oom = 1;
        return 0;
    }
    isize limit = b->max_bytes > 0 ? b->max_bytes : MB(OS_CURL_MAX_BODY_MB);
    isize need = b->len + (isize)n + 1;
    if (need > b->cap) {
        isize ncap = b->cap > 0 ? b->cap * 2 : OS_CURL_INIT_BUF_CAP;
        while (ncap < need && ncap < limit + 1) {
            ncap *= 2;
        }
        if (ncap > limit + 1) {
            ncap = limit + 1;
        }
        u8 *nd = (u8 *)os_mem_realloc(b->data, (usize)ncap);
        if (!nd) {
            b->oom = 1;
            return 0;
        }
        b->data = nd;
        b->cap = ncap;
    }
    mem_copy(b->data + b->len, ptr, n);
    b->len += (isize)n;
    b->data[b->len] = 0;
    return n;
}

typedef struct {
    char     last_modified[LM_CAP];
    CurlBuf *buf;
    OS_HttpPermit permit;
    isize    content_length;
    i32      http_status;
    i32      retry_after_sec;
    b32      in_headers;
} CurlHdrCapture;

static usize curl_header_cb(char *ptr, usize size, usize nmemb, void *userdata) {
    if (size > 0 && nmemb > ((usize)~(usize)0) / size) {
        return 0;
    }
    usize n = size * nmemb;
    CurlHdrCapture *cap = (CurlHdrCapture *)userdata;
    Str line = str_trim(str_make(ptr, (isize)n));
    if (str_starts_with_nocase(line, STR("http/"))) {
        cap->content_length = -1;
        cap->http_status = 0;
        cap->retry_after_sec = 0;
        isize sp = str_find(line, STR(" "));
        if (sp >= 0 && sp + 1 < line.len) {
            Str rest = str_trim(str_slice(line, sp + 1, line.len));
            isize sp2 = str_find(rest, STR(" "));
            Str code_s = (sp2 >= 0) ? str_slice(rest, 0, sp2) : rest;
            i64 code = 0;
            if (str_parse_i64(code_s, &code) && code > 0) cap->http_status = (i32)code;
        }
        cap->in_headers = 1;
        cap->last_modified[0] = 0;
    } else if (!line.len && cap->in_headers) {
        cap->in_headers = 0;
        if (cap->http_status >= HTTP_OK) {
            os_gate_headers(&cap->permit, cap->http_status, cap->retry_after_sec);
        }
    } else if (str_starts_with_nocase(line, STR("retry-after:"))) {
        cap->retry_after_sec = os_http_retry_seconds(str_slice(line, OS_CURL_HDR_RA_LEN, line.len));
    } else if (str_starts_with_nocase(line, STR("last-modified:"))) {
        Str val = str_trim(str_slice(line, OS_CURL_HDR_LM_LEN, line.len));
        cstr_copy(cap->last_modified, (isize)sizeof(cap->last_modified), val);
    } else if (str_starts_with_nocase(line, STR("content-length:"))) {
        i64 cl = 0;
        if (!str_parse_i64(str_trim(str_slice(line, OS_CURL_HDR_CL_LEN, line.len)), &cl) || cl < 0) {
            return n;
        }
        cap->content_length = (isize)cl;
        if (!cap->buf || cap->buf->cap != 0) return n;
        isize pre_cap = isize_min(cap->buf->max_bytes > 0 ? cap->buf->max_bytes : MB(OS_CURL_PREALLOC_MAX_MB), MB(OS_CURL_PREALLOC_MAX_MB));
        if (cl > 0 && cl <= pre_cap) {
            isize want = (isize)cl + 1;
            u8 *pre = (u8 *)os_mem_alloc((usize)want);
            if (pre) {
                cap->buf->data = pre;
                cap->buf->cap = want;
            }
        }
    }
    return n;
}

static void curl_apply_common_opts(void *eh, const char *url, long buf_sz, long conn_ms, long total_ms) {
    g_curl.easy_setopt(eh, OS_CURLOPT_URL, url);
    g_curl.easy_setopt(eh, OS_CURLOPT_USERAGENT, "NativeClient/1.0 (Linux C11)");
    g_curl.easy_setopt(eh, OS_CURLOPT_ACCEPT_ENCODING, "");
    g_curl.easy_setopt(eh, OS_CURLOPT_FOLLOWLOCATION, os_gate_direct(url) ? 0L : 1L);
    g_curl.easy_setopt(eh, OS_CURLOPT_SUPPRESS_CONNECT_HEADERS, 1L);
    g_curl.easy_setopt(eh, OS_CURLOPT_MAXREDIRS, OS_CURL_MAX_REDIRS);
    g_curl.easy_setopt(eh, OS_CURLOPT_PROTOCOLS, OS_CURLPROTO_HTTP_HTTPS);
    long redir_protos = str_starts_with_nocase(str_from_cstr(url), STR("https://"))
                      ? OS_CURLPROTO_HTTPS : OS_CURLPROTO_HTTP_HTTPS;
    g_curl.easy_setopt(eh, OS_CURLOPT_REDIR_PROTOCOLS, redir_protos);
    g_curl.easy_setopt(eh, OS_CURLOPT_NOSIGNAL, 1L);
    g_curl.easy_setopt(eh, OS_CURLOPT_HTTP_VERSION, (long)OS_CURL_HTTP_VERSION_2TLS);
    g_curl.easy_setopt(eh, OS_CURLOPT_TCP_KEEPALIVE, 1L);
    if (buf_sz > 0) {
        g_curl.easy_setopt(eh, OS_CURLOPT_BUFFERSIZE, buf_sz);
    }
    g_curl.easy_setopt(eh, OS_CURLOPT_CONNECTTIMEOUT_MS, conn_ms);
    if (total_ms > 0) {
        g_curl.easy_setopt(eh, OS_CURLOPT_TIMEOUT_MS, total_ms);
    } else {
        g_curl.easy_setopt(eh, OS_CURLOPT_LOW_SPEED_LIMIT, OS_CURL_LOW_SPEED_BPS);
        g_curl.easy_setopt(eh, OS_CURLOPT_LOW_SPEED_TIME, OS_CURL_LOW_SPEED_SEC);
    }
    if (g_curl.share) {
        g_curl.easy_setopt(eh, OS_CURLOPT_SHARE, g_curl.share);
    }
}

static void *curl_get_thread_handle(b32 *out_owned_temp) {
    *out_owned_temp = 0;
    if (g_curl.has_tls_key) {
        void *eh = pthread_getspecific(g_curl.tls_key);
        if (!eh) {
            eh = g_curl.easy_init();
            if (eh) {
                pthread_setspecific(g_curl.tls_key, eh);
            }
        }
        return eh;
    }
    *out_owned_temp = 1;
    return g_curl.easy_init();
}

static b32 curl_header_val_safe(const char *s) {
    if (!s || !s[0]) return 0;
    for (const u8 *p = (const u8 *)s; *p; ++p) {
        if (*p < ASCII_SPACE || *p == ASCII_DEL) return 0;
    }
    return 1;
}

b32 os_http_get_sync(const char *url, const char *if_modified_since, isize max_bytes,
                     u8 **out_body, isize *out_len, i32 *out_status,
                     char out_lm[LM_CAP], char out_err[ERR_CAP]) {
    if (out_body) {
        *out_body = 0;
    }
    if (out_len) {
        *out_len = 0;
    }
    if (out_status) {
        *out_status = 0;
    }
    if (out_lm) {
        out_lm[0] = 0;
    }
    if (out_err) {
        out_err[0] = 0;
    }
    if (!str_url_is_http(url)) {
        if (out_err) {
            cstr_copy_cstr(out_err, ERR_CAP, "unsupported url scheme");
        }
        return 0;
    }
    if (if_modified_since && if_modified_since[0] && !curl_header_val_safe(if_modified_since)) {
        if (out_err) {
            cstr_copy_cstr(out_err, ERR_CAP, "invalid header value");
        }
        return 0;
    }
    if (!curl_ensure_loaded()) {
        if (out_err) {
            cstr_copy_cstr(out_err, ERR_CAP, "libcurl.so.4 unavailable");
        }
        return 0;
    }

    b32 temp_handle = 0;
    void *eh = curl_get_thread_handle(&temp_handle);
    if (!eh) {
        if (out_err) {
            cstr_copy_cstr(out_err, ERR_CAP, "curl_easy_init failed");
        }
        return 0;
    }
    if (g_curl.easy_reset) {
        g_curl.easy_reset(eh);
    }

    CurlBuf buf = { 0, 0, 0, max_bytes, 0 };
    CurlHdrCapture hcap = {0};
    hcap.buf = &buf;
    void *slist = 0;
    if (if_modified_since && if_modified_since[0] && g_curl.slist_append) {
        char ims[OS_CURL_IMS_CAP];
        cstr_fmt(ims, (isize)sizeof(ims), "If-Modified-Since: %s", if_modified_since);
        slist = g_curl.slist_append(slist, ims);
    }

    long total_ms = (max_bytes > MB(OS_CURL_MAX_BODY_MB)) ? 0L : OS_CURL_TOTAL_TIMEOUT_MS;
    curl_apply_common_opts(eh, url, OS_CURL_SYNC_BUFSIZE, OS_CURL_CONN_TIMEOUT_MS, total_ms);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEFUNCTION, curl_write_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEDATA, &buf);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERFUNCTION, curl_header_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERDATA, &hcap);
    if (slist) {
        g_curl.easy_setopt(eh, OS_CURLOPT_HTTPHEADER, slist);
    }

    b32 admitted = os_gate_begin(&hcap.permit, url, out_status);
    i32 rc = admitted ? g_curl.easy_perform(eh) : 0;
    if (slist && g_curl.slist_free_all) {
        g_curl.slist_free_all(slist);
    }

    long http_code = 0;
    if (admitted) {
        g_curl.easy_getinfo(eh, OS_CURLINFO_RESPONSE_CODE, &http_code);
        os_gate_finish(&hcap.permit, (i32)http_code, rc == 0);
    }
    if (temp_handle && g_curl.easy_cleanup) {
        g_curl.easy_cleanup(eh);
    }

    if (!admitted) {
        if (out_err && out_status && *out_status == OS_HTTP_DENIED) {
            cstr_copy_cstr(out_err, ERR_CAP, "Request blocked after repeated errors");
        }
        return 0;
    }
    if (out_status) {
        *out_status = (i32)http_code;
    }
    if (out_lm && hcap.last_modified[0]) {
        cstr_fmt(out_lm, LM_CAP, "%s", hcap.last_modified);
    }

    if (rc != 0) {
        os_mem_free(buf.data);
        if (out_err) {
            const char *msg = g_curl.easy_strerror ? g_curl.easy_strerror(rc) : "curl error";
            cstr_fmt(out_err, ERR_CAP, "%s", msg ? msg : "curl error");
        }
        return 0;
    }

    if (out_body) {
        *out_body = buf.data;
    } else {
        os_mem_free(buf.data);
    }
    if (out_len) {
        *out_len = buf.len;
    }
    return 1;
}

typedef struct {
    OS_HttpStreamChunkFn on_chunk;
    void                *ctx;
    isize                max_bytes;
    isize                received;
    CurlHdrCapture       hcap;
    b32                  aborted;
    b32                  oom;
    b32                  got_first_byte;
} CurlStreamCtx;

static void *curl_acquire_stream_handle(void) {
    pthread_mutex_lock(&g_stream_pool_mu);
    void *eh = 0;
    if (g_stream_pool_count > 0) {
        eh = g_stream_pool[--g_stream_pool_count];
    }
    pthread_mutex_unlock(&g_stream_pool_mu);
    if (!eh) {
        eh = g_curl.easy_init();
    }
    return eh;
}

static void curl_release_stream_handle(void *eh, b32 keep_warm) {
    if (!eh) return;
    if (keep_warm && g_curl.easy_reset) {
        pthread_mutex_lock(&g_stream_pool_mu);
        if (g_stream_pool_count < OS_CURL_STREAM_POOL_CAP) {
            g_curl.easy_reset(eh);
            g_stream_pool[g_stream_pool_count++] = eh;
            eh = 0;
        }
        pthread_mutex_unlock(&g_stream_pool_mu);
    }
    if (eh && g_curl.easy_cleanup) {
        g_curl.easy_cleanup(eh);
    }
}

static usize curl_stream_write_cb(char *ptr, usize size, usize nmemb, void *userdata) {
    if (size > 0 && nmemb > ((usize)~(usize)0) / size) {
        return 0;
    }
    usize n = size * nmemb;
    if (n == 0) {
        return 0;
    }
    CurlStreamCtx *s = (CurlStreamCtx *)userdata;
    if (s->hcap.http_status >= HTTP_BAD_REQUEST) {
        s->aborted = 1;
        return 0;
    }
    if (curl_exceeds_limit(s->received, n, s->max_bytes)) {
        s->oom = 1;
        return 0;
    }
    if (!s->got_first_byte) {
        s->got_first_byte = 1;
        PROF_END(); /* http_stream_ttfb */
    }
    if (!s->on_chunk((const u8 *)ptr, (isize)n, s->hcap.content_length, s->ctx)) {
        s->aborted = 1;
        return 0;
    }
    s->received += (isize)n;
    return n;
}

static int curl_stream_xfer_cb(void *clientp, i64 dltotal, i64 dlnow, i64 ultotal, i64 ulnow) {
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    CurlStreamCtx *s = (CurlStreamCtx *)clientp;
    if (!s->on_chunk(0, 0, s->hcap.content_length, s->ctx)) {
        s->aborted = 1;
        return 1;
    }
    return 0;
}

b32 os_http_get_stream(const char *url, isize max_bytes,
                       OS_HttpStreamChunkFn on_chunk, void *ctx,
                       i32 *out_status, char out_err[ERR_CAP]) {
    if (out_status) *out_status = 0;
    if (out_err) out_err[0] = 0;
    if (!on_chunk || !str_url_is_http(url)) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "invalid stream args");
        return 0;
    }
    if (!curl_ensure_loaded()) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "libcurl.so.4 unavailable");
        return 0;
    }
    CurlStreamCtx s = { 0 };
    s.on_chunk = on_chunk;
    s.ctx = ctx;
    s.max_bytes = max_bytes;
    s.hcap.content_length = -1;

    if (!os_gate_stream_begin(&s.hcap.permit, url, out_status, on_chunk, ctx)) {
        if (out_status && *out_status == OS_HTTP_DENIED && out_err) {
            cstr_copy_cstr(out_err, ERR_CAP, "Request blocked after repeated errors");
        }
        return 0;
    }

    void *eh = curl_acquire_stream_handle();
    if (!eh) {
        os_gate_finish(&s.hcap.permit, 0, 0);
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "curl_easy_init failed");
        return 0;
    }
    if (g_curl.easy_reset) {
        g_curl.easy_reset(eh);
    }

    curl_apply_common_opts(eh, url, OS_CURL_BATCH_BUFSIZE, OS_CURL_CONN_TIMEOUT_MS, 0L);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEFUNCTION, curl_stream_write_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEDATA, &s);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERFUNCTION, curl_header_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERDATA, &s.hcap);
    g_curl.easy_setopt(eh, OS_CURLOPT_NOPROGRESS, 0L);
    g_curl.easy_setopt(eh, OS_CURLOPT_XFERINFOFUNCTION, curl_stream_xfer_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_XFERINFODATA, &s);
    PROF_BEGIN("http_stream_perform");
    PROF_BEGIN("http_stream_ttfb");
    i32 rc = g_curl.easy_perform(eh);
    if (!s.got_first_byte) {
        PROF_END(); /* http_stream_ttfb */
    }
    PROF_END(); /* http_stream_perform */
    long http_code = 0;
    g_curl.easy_getinfo(eh, OS_CURLINFO_RESPONSE_CODE, &http_code);
    /* A canceled hover is not a failed resource. Still report server errors. */
    b32 canceled = s.aborted && http_code < HTTP_BAD_REQUEST;
    os_gate_finish(&s.hcap.permit, canceled ? OS_HTTP_CANCELED : (i32)http_code, rc == 0);
    curl_release_stream_handle(eh, rc == 0);

    if (out_status) *out_status = (i32)http_code;
    if (http_code >= HTTP_BAD_REQUEST) {
        if (out_err) {
            if (s.hcap.retry_after_sec > 0) {
                cstr_fmt(out_err, ERR_CAP, "HTTP %d retry-after=%d", (i32)http_code, s.hcap.retry_after_sec);
            } else {
                cstr_fmt(out_err, ERR_CAP, "HTTP %d", (i32)http_code);
            }
        }
        return 0;
    }
    if (rc != 0) {
        if (out_err) {
            const char *msg = s.aborted ? "aborted"
                            : s.oom     ? "response exceeded size limit"
                            : (g_curl.easy_strerror ? g_curl.easy_strerror(rc) : "curl error");
            cstr_fmt(out_err, ERR_CAP, "%s", msg ? msg : "curl error");
        }
        return 0;
    }
    return 1;
}

b32 linux_http_get_range(const char *url, i64 range_start, i64 range_end, isize max_bytes,
                         u8 **out_body, isize *out_len, i32 *out_status) {
    enum { OS_CURL_RANGE_CAP = 64 };
    if (out_body) *out_body = 0;
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (!str_url_is_http(url) || range_start < 0 || range_end < range_start || !curl_ensure_loaded()) return 0;

    CurlBuf buf = { 0, 0, 0, max_bytes, 0 };
    CurlHdrCapture hcap = {0};
    hcap.buf = &buf;
    hcap.content_length = -1;
    char gate_key[URL_CAP];
    cstr_fmt(gate_key, (isize)sizeof(gate_key), "%s?__r=%lld", url, range_start);
    if (!os_gate_begin_ex(&hcap.permit, gate_key, 1, out_status)) return 0;

    void *eh = curl_acquire_stream_handle();
    if (!eh) {
        os_gate_finish(&hcap.permit, 0, 0);
        return 0;
    }
    if (g_curl.easy_reset) g_curl.easy_reset(eh);

    char range_hdr[OS_CURL_RANGE_CAP];
    cstr_fmt(range_hdr, (isize)sizeof(range_hdr), "%lld-%lld", range_start, range_end);
    curl_apply_common_opts(eh, url, OS_CURL_BATCH_BUFSIZE, OS_CURL_CONN_TIMEOUT_MS, OS_CURL_TOTAL_TIMEOUT_MS);
    g_curl.easy_setopt(eh, OS_CURLOPT_RANGE, range_hdr);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEFUNCTION, curl_write_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEDATA, &buf);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERFUNCTION, curl_header_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERDATA, &hcap);

    i32 rc = g_curl.easy_perform(eh);
    long http_code = 0;
    g_curl.easy_getinfo(eh, OS_CURLINFO_RESPONSE_CODE, &http_code);
    os_gate_finish(&hcap.permit, (i32)http_code, rc == 0);
    curl_release_stream_handle(eh, rc == 0);

    if (out_status) *out_status = (i32)http_code;
    if (rc != 0 || http_code != HTTP_PARTIAL_CONTENT || !buf.data || buf.len <= 0) {
        os_mem_free(buf.data);
        return 0;
    }
    if (out_body) *out_body = buf.data;
    else os_mem_free(buf.data);
    if (out_len) *out_len = buf.len;
    return 1;
}

static void *curl_create_batch_multi(void) {
    if (!g_curl.multi_init ||
        !g_curl.multi_cleanup ||
        !g_curl.multi_setopt ||
        !g_curl.multi_add_handle ||
        !g_curl.multi_remove_handle ||
        !g_curl.multi_perform ||
        !g_curl.multi_poll ||
        !g_curl.multi_info_read) {
        return 0;
    }
    void *m = g_curl.multi_init();
    if (m) {
        g_curl.multi_setopt(m, OS_CURLMOPT_PIPELINING, (long)OS_CURLPIPE_MULTIPLEX);
        g_curl.multi_setopt(m, OS_CURLMOPT_MAX_HOST_CONNECTIONS, OS_CURL_MAX_HOST_CONNS);
        g_curl.multi_setopt(m, OS_CURLMOPT_MAX_TOTAL_CONNECTIONS, OS_CURL_MAX_TOTAL_CONNS);
    }
    return m;
}

static void curl_register_batch_multi(void *m) {
    pthread_mutex_lock(&g_h2_mu);
    for (i32 i = 0; i < OS_CURL_BATCH_MULTI_CAP; ++i) {
        if (!g_batch_multis[i]) {
            g_batch_multis[i] = m;
            break;
        }
    }
    pthread_mutex_unlock(&g_h2_mu);
}

static void curl_unregister_batch_multi(void *m) {
    pthread_mutex_lock(&g_h2_mu);
    for (i32 i = 0; i < OS_CURL_BATCH_MULTI_CAP; ++i) {
        if (g_batch_multis[i] == m) {
            g_batch_multis[i] = 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_h2_mu);
}

void os_http_preconnect(const char *origin_url) {
    if (os_gate_enabled() || !str_url_is_http(origin_url)) {
        return;
    }
    if (!curl_ensure_loaded()) {
        return;
    }
    /* Pre-warm DNS + TLS session in g_curl.share and keep-alive handle in stream pool */
    void *seh = curl_acquire_stream_handle();
    if (seh) {
        if (g_curl.easy_reset) {
            g_curl.easy_reset(seh);
        }
        curl_apply_common_opts(seh, origin_url, 0, OS_CURL_PRECONN_TIMEOUT_MS, OS_CURL_PRECONN_TOTAL_MS);
        g_curl.easy_setopt(seh, OS_CURLOPT_NOBODY, 1L);
        i32 src = g_curl.easy_perform(seh);
        curl_release_stream_handle(seh, src == 0);
    }
}

enum {
    OS_HTTP_BATCH_MAX_INFLIGHT = 12,
};

typedef struct {
    void           *eh;
    u64             user_id;
    CurlBuf         buf;
    CurlHdrCapture  hcap;
    b32             active;
} OsHttpBatchSlot;

static void curl_batch_complete(void *m, OsHttpBatchSlot *slot, b32 ok, OS_HttpBatchDoneFn done_fn, void *ctx) {
    long http_code = 0;
    g_curl.easy_getinfo(slot->eh, OS_CURLINFO_RESPONSE_CODE, &http_code);
    g_curl.multi_remove_handle(m, slot->eh);
    g_curl.easy_cleanup(slot->eh);
    os_gate_finish(&slot->hcap.permit, (i32)http_code, ok);
    if (!ok) os_mem_free(slot->buf.data);
    done_fn(slot->user_id, ok, (i32)http_code, ok ? slot->buf.data : 0, ok ? slot->buf.len : 0, ctx);
    mem_zero(slot, sizeof(*slot));
}

void os_http_get_batch(OS_HttpBatchPullFn pull_fn, OS_HttpBatchDoneFn done_fn, void *ctx) {
    if (!pull_fn || !done_fn) {
        return;
    }
    if (!curl_ensure_loaded()) {
        OS_HttpBatchReq req;
        while (pull_fn(&req, ctx)) {
            done_fn(req.user_id, 0, 0, 0, 0, ctx);
        }
        return;
    }

    void *m = curl_create_batch_multi();
    if (!m) {
        OS_HttpBatchReq req;
        while (pull_fn(&req, ctx)) {
            u8 *body = 0;
            isize len = 0;
            i32 status = 0;
            char lm[LM_CAP];
            char err[ERR_CAP];
            b32 ok = os_http_get_sync(req.url, 0, req.max_bytes, &body, &len, &status, lm, err);
            done_fn(req.user_id, ok, status, ok ? body : 0, ok ? len : 0, ctx);
            if (status == OS_HTTP_DEFERRED) break;
        }
        return;
    }

    curl_register_batch_multi(m);
    OsHttpBatchSlot slots[OS_HTTP_BATCH_MAX_INFLIGHT];
    mem_zero(slots, sizeof(slots));
    i32 active_count = 0;

    for (;;) {
        OS_HttpBatchReq req;
        while (active_count < OS_HTTP_BATCH_MAX_INFLIGHT && pull_fn(&req, ctx)) {
            i32 idx = -1;
            for (i32 i = 0; i < OS_HTTP_BATCH_MAX_INFLIGHT; i++) {
                if (!slots[i].active) {
                    idx = i;
                    break;
                }
            }
            if (idx < 0) {
                break;
            }
            if (!str_url_is_http(req.url)) {
                done_fn(req.user_id, 0, 0, 0, 0, ctx);
                continue;
            }
            void *eh = g_curl.easy_init();
            if (!eh) {
                done_fn(req.user_id, 0, 0, 0, 0, ctx);
                continue;
            }
            OsHttpBatchSlot *slot = &slots[idx];
            mem_zero(slot, sizeof(*slot));
            slot->eh = eh;
            slot->user_id = req.user_id;
            slot->buf.max_bytes = req.max_bytes;
            slot->hcap.buf = &slot->buf;

            curl_apply_common_opts(eh, req.url, OS_CURL_BATCH_BUFSIZE, OS_CURL_CONN_TIMEOUT_MS, OS_CURL_TOTAL_TIMEOUT_MS);
            g_curl.easy_setopt(eh, OS_CURLOPT_PIPEWAIT, 1L);
            g_curl.easy_setopt(eh, OS_CURLOPT_WRITEFUNCTION, curl_write_cb);
            g_curl.easy_setopt(eh, OS_CURLOPT_WRITEDATA, &slot->buf);
            g_curl.easy_setopt(eh, OS_CURLOPT_HEADERFUNCTION, curl_header_cb);
            g_curl.easy_setopt(eh, OS_CURLOPT_HEADERDATA, &slot->hcap);
            g_curl.easy_setopt(eh, OS_CURLOPT_PRIVATE, slot);

            i32 status = 0;
            if (!os_gate_begin(&slot->hcap.permit, req.url, &status)) {
                g_curl.easy_cleanup(eh);
                mem_zero(slot, sizeof(*slot));
                done_fn(req.user_id, 0, status, 0, 0, ctx);
                if (status == OS_HTTP_DEFERRED) break;
                continue;
            }
            if (g_curl.multi_add_handle(m, eh) != 0) {
                os_gate_finish(&slot->hcap.permit, 0, 0);
                g_curl.easy_cleanup(eh);
                mem_zero(slot, sizeof(*slot));
                done_fn(req.user_id, 0, 0, 0, 0, ctx);
                continue;
            }
            slot->active = 1;
            active_count++;
        }

        if (active_count == 0) {
            break;
        }

        i32 still_running = 0;
        if (g_curl.multi_perform(m, &still_running) != 0) break;

        i32 msgs_left = 0;
        OsCurlMsg *msg = 0;
        while ((msg = g_curl.multi_info_read(m, &msgs_left)) != 0) {
            if (msg->msg != OS_CURLMSG_DONE) {
                continue;
            }
            OsHttpBatchSlot *slot = 0;
            for (i32 i = 0; i < OS_HTTP_BATCH_MAX_INFLIGHT; i++) {
                if (slots[i].active && slots[i].eh == msg->easy_handle) {
                    slot = &slots[i];
                    break;
                }
            }
            if (!slot) {
                continue;
            }
            curl_batch_complete(m, slot, msg->data.result == 0, done_fn, ctx);
            active_count--;
        }

        if (active_count > 0 && still_running > 0) {
            i32 numfds = 0;
            if (g_curl.multi_poll(m, 0, 0, OS_CURL_POLL_MS, &numfds) != 0) break;
        }
    }
    for (i32 i = 0; i < OS_HTTP_BATCH_MAX_INFLIGHT; i++) {
        if (slots[i].active) curl_batch_complete(m, &slots[i], 0, done_fn, ctx);
    }
    curl_unregister_batch_multi(m);
    g_curl.multi_cleanup(m);
}

void os_http_batch_wake(void) {
    pthread_mutex_lock(&g_h2_mu);
    i32 (*wake)(void *) = g_curl.multi_wakeup;
    if (wake) {
        for (i32 i = 0; i < OS_CURL_BATCH_MULTI_CAP; ++i) {
            if (g_batch_multis[i]) {
                wake(g_batch_multis[i]);
            }
        }
    }
    pthread_mutex_unlock(&g_h2_mu);
}
